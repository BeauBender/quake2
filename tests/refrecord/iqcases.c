/*
 * tests/refrecord/iqcases.c -- the image-quality program's case reader
 * (TASK110 slice 2), built by tests/check-iqcases.sh against the real
 * src/client/vid/refrecord.c, as charscan.c is.
 *
 * Reads a pin run's trace.q2r (the renderer-API record format) and names
 * the frames of each case of docs/runbook/TASK110.md, "Slice 2: the cases,
 * picked from the traces". A demo frame is a REC_RENDERFRAME, numbered
 * from 0 in file order; the loading console's frames draw no 3D view and
 * are not demo frames. Each case is listed three times: at the trace's own
 * demo frames (rate=trace), and at the replay frames of a replay that
 * feeds the refdef at steps of 1/60 s (rate=60) and 1/120 s (rate=120)
 * from the first demo frame's time.
 *
 * Replay frame k at rate R lies at k / R s after the first demo frame. The
 * one path that feeds the refdef at cl.time steps of 1/R s is the client
 * playing the demo, and it gives two models, one for the view and one for
 * the events:
 *
 *   the view    the client interpolates the view between two demo frames
 *               (CL_CalcViewValues in cl_entities.c: LerpAngle on the view
 *               angles and the origin's lerp, both by cl.lerpfrac, which
 *               CL_AddEntities sets from cl.time; in a demo pm_type is
 *               PM_FREEZE, cl_parse.c), so a step from demo frame i - 1 to
 *               i is seen in every replay frame strictly after i - 1's time
 *               up to and including i's: the turn case; the still case
 *               takes one replay frame, the first at or after the still
 *               demo frame's time, which at a demo frame a whole number of
 *               replay steps in shows that demo frame itself
 *   an event    a parsed muzzle flash or a lightstyle step appears at the
 *               first replay frame at or after its demo frame's time, and a
 *               demo frame whose time no replay frame reaches before the
 *               next demo frame's (two demo frames inside one step) is seen
 *               by no replay frame: the flash and the lightstyle cases
 *
 * A replay ends at its last whole step, the last replay frame at or before
 * the last demo frame's time, so an event on the last demo frame whose
 * time falls between two replay frames is in no replay frame.
 *
 *   still       the demo frame with the smallest view change from the
 *               frame before (the origin's distance plus the three angles'
 *               changes, each across 180 / -180), the first such one from
 *               demo frame IQC_STILL_FROM; at a rate, the first replay
 *               frame at or after its time (the case repeats that frame)
 *   moving      every frame: the demo as recorded
 *   turn        the frames whose view yaw turns by more than IQC_TURN_DEG
 *               degrees a 1/60 s, so a step of the demo of dt ms is fast
 *               when |yaw change| > IQC_TURN_DEG * 60 * dt / 1000; at a
 *               rate, the replay frames inside a fast step (the step per
 *               replay frame is then over IQC_TURN_DEG * 60 / R degrees)
 *   flash       the frames with a dlight within IQC_FLASH_UNITS of the
 *               view origin (at that distance too) that the frame before
 *               did not have, a dlight being the same one only at the same
 *               origin in the same colour at the same radius (the refdef
 *               carries no kind; a muzzle flash keeps its radius for the
 *               frames it lasts, and the next shot from the same place
 *               takes a new random one)
 *   lightstyle  the frames where a lightstyle's red, green, blue or white
 *               differs from the frame before after it held one value for
 *               at least IQC_STYLE_HELD_MS ms of demo time, from the first
 *               demo frame that showed the value to the one that changes
 *               it: a switched light, not one of the animated styles
 *               (flicker, pulse), which change on nearly every frame
 *   disocclusion  named only: the frames whose r_rt_stats 1 line shows
 *               RT7 rejecting more than IQC_DISOCC_PCT % of the pixels
 *               need an engine run, which slice 3 makes
 *
 *   iqcases <trace>   prints, for a trace read to its end,
 *     iqcases: <trace>: <n> demo frames, <first>..<last> ms
 *     iqcases thresholds still-from=30 turn-deg-per-60th=5 flash-units=64 style-held-ms=1000 disocclusion-reject-pct=10
 *     then per rate, trace, 60 and 120: for 60 and 120 first
 *     iqcases rate=<R> replay-frames=<n> turn-deg-per-frame=<deg>
 *     and one line per case
 *     iqcases rate=<rate> case=<case> count=<n> frames=<a,b..c,...|empty>
 *     (disocclusion: count=pending frames=slice3). A case with no frame
 *     is "count=0 frames=empty", never padded.
 *
 * A trace is refused, exit 1 with one line on stderr, when it cannot be
 * read, has a bad header or layout (an unfinished trace), has
 * REFREC_FLAG_TRUNCATED set (the recorder stopped at its limit, as replay
 * refuses it), holds a record the format's reader refuses, holds a view,
 * time, dlight or lightstyle that is not finite (a time also when it lies
 * outside 0 .. REFREC_REPLAY_MAX_TIME), or a demo frame whose time is before
 * the frame's before it. Exit 2 on usage.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#include "../../src/client/vid/header/refrecord.h"

#define IQC_STILL_FROM	30	/* the first demo frame the still case may take: section 8's start level */
#define IQC_TURN_DEG	5	/* a fast turn: more than this many degrees of yaw a 1/60 s */
#define IQC_FLASH_UNITS	64	/* a muzzle flash: a new dlight this near the view */
#define IQC_STYLE_HELD_MS	1000	/* a lightstyle change: after the style held its value this many ms */
#define IQC_DISOCC_PCT	10	/* slice 3: RT7 rejecting more than this share of the pixels */

typedef struct
{
	int64_t ms;	/* refdef time, milliseconds */
	double change;	/* the view's change from the frame before */
	unsigned char turn, flash, style;	/* the step to this frame is a fast turn; a new near dlight; a lightstyle change */
} iqc_frame_t;

/* ascending, disjoint ranges of frame numbers */
typedef struct
{
	int64_t *a, *b;
	size_t n, cap;
	int bad;
} iqc_list_t;

static void
IQC_Add(iqc_list_t *l, int64_t a, int64_t b)
{
	if (l->n && l->b[l->n - 1] + 1 >= a)
	{
		if (b > l->b[l->n - 1])
		{
			l->b[l->n - 1] = b;
		}

		return;
	}

	if (l->n == l->cap)
	{
		size_t cap = l->cap ? l->cap * 2 : 64;
		int64_t *na = realloc(l->a, cap * sizeof(*na));
		int64_t *nb = na ? realloc(l->b, cap * sizeof(*nb)) : NULL;

		if (na)
		{
			l->a = na;
		}

		if (!nb)
		{
			l->bad = 1;
			return;
		}

		l->b = nb;
		l->cap = cap;
	}

	l->a[l->n] = a;
	l->b[l->n++] = b;
}

static void
IQC_Print(FILE *out, const char *rate, const char *name, iqc_list_t *l)
{
	int64_t count = 0;
	size_t i;

	for (i = 0; i < l->n; i++)
	{
		count += l->b[i] - l->a[i] + 1;
	}

	fprintf(out, "iqcases rate=%s case=%s count=%lld frames=", rate, name, (long long)count);

	if (!l->n)
	{
		fprintf(out, "empty");
	}

	for (i = 0; i < l->n; i++)
	{
		if (l->a[i] == l->b[i])
		{
			fprintf(out, "%s%lld", i ? "," : "", (long long)l->a[i]);
		}
		else
		{
			fprintf(out, "%s%lld..%lld", i ? "," : "", (long long)l->a[i], (long long)l->b[i]);
		}
	}

	fprintf(out, "\n");
	l->n = 0;
}

/* an angle's change, across 180 / -180 */
static double
IQC_Wrap(double d)
{
	d = fmod(d, 360.0);

	if (d > 180)
	{
		d -= 360;
	}
	else if (d < -180)
	{
		d += 360;
	}

	return d;
}

static int
IQC_Finite3(const float *v)
{
	return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

/* the same dlight: the same origin in the same colour at the same radius */
static int
IQC_Present(const dlight_t *prev, int nprev, const dlight_t *d)
{
	int j;

	for (j = 0; j < nprev; j++)
	{
		if (!memcmp(prev[j].origin, d->origin, sizeof(d->origin)) &&
				!memcmp(prev[j].color, d->color, sizeof(d->color)) &&
				prev[j].intensity == d->intensity)
		{
			return 1;
		}
	}

	return 0;
}

/* one lightstyle's red, green, blue or white differs */
static int
IQC_StyleDiffers(const lightstyle_t *a, const lightstyle_t *b)
{
	int k;

	for (k = 0; k < 3; k++)
	{
		if (a->rgb[k] != b->rgb[k])
		{
			return 1;
		}
	}

	return a->white != b->white;
}

/* the first replay frame at or after demo frame i's offset (unit 1000), or
   -1 when the next demo frame comes first or the replay has ended */
static int64_t
IQC_Held(const int64_t *off, size_t n, size_t i, int64_t last)
{
	int64_t k = (off[i] + 999) / 1000;

	if (k <= last && (i + 1 == n || k * 1000 < off[i + 1]))
	{
		return k;
	}

	return -1;
}

static const char *iqc_case[] = { "still", "moving", "turn", "flash", "lightstyle" };

/* the report; false when it ran out of memory */
static int
IQC_Report(FILE *out, const iqc_frame_t *fr, size_t n, int64_t still)
{
	static const int rates[] = { 0, 60, 120 };
	iqc_list_t l = { 0 };
	int64_t *off = NULL, last = -1, k;
	size_t i;
	int r, c;
	char rate[16];

	fprintf(out, "iqcases thresholds still-from=%d turn-deg-per-60th=%d flash-units=%d style-held-ms=%d disocclusion-reject-pct=%d\n",
			IQC_STILL_FROM, IQC_TURN_DEG, IQC_FLASH_UNITS, IQC_STYLE_HELD_MS, IQC_DISOCC_PCT);

	if (n && !(off = malloc(n * sizeof(*off))))
	{
		return 0;
	}

	for (r = 0; r < 3; r++)
	{
		int rt = rates[r];

		if (rt)
		{
			snprintf(rate, sizeof(rate), "%d", rt);

			/* demo frame i lies at off[i] / 1000 replay frames from the first */
			for (i = 0; i < n; i++)
			{
				off[i] = (fr[i].ms - fr[0].ms) * rt;
			}

			last = n ? off[n - 1] / 1000 : -1;
			fprintf(out, "iqcases rate=%d replay-frames=%lld turn-deg-per-frame=%.3f\n",
					rt, (long long)(last + 1), IQC_TURN_DEG * 60.0 / rt);
		}
		else
		{
			snprintf(rate, sizeof(rate), "trace");
		}

		for (c = 0; c < 5; c++)
		{
			if (c == 0 && still >= 0)
			{
				k = rt ? IQC_Held(off, n, (size_t)still, last) : still;

				if (k >= 0)
				{
					IQC_Add(&l, k, k);
				}
			}
			else if (c == 1 && n)
			{
				IQC_Add(&l, 0, rt ? last : (int64_t)n - 1);
			}

			/* the turns: at a rate, the replay frames inside the step */
			for (i = 1; c == 2 && i < n; i++)
			{
				if (!fr[i].turn)
				{
					continue;
				}

				if (!rt)
				{
					IQC_Add(&l, (int64_t)i, (int64_t)i);
				}
				else if (off[i - 1] / 1000 + 1 <= off[i] / 1000)
				{
					IQC_Add(&l, off[i - 1] / 1000 + 1, off[i] / 1000);
				}
			}

			/* the events: at a rate, the first replay frame at or after each */
			for (i = 1; c >= 3 && i < n; i++)
			{
				if (!(c == 3 ? fr[i].flash : fr[i].style))
				{
					continue;
				}

				k = rt ? IQC_Held(off, n, i, last) : (int64_t)i;

				if (k >= 0)
				{
					IQC_Add(&l, k, k);
				}
			}

			IQC_Print(out, rate, iqc_case[c], &l);
		}

		fprintf(out, "iqcases rate=%s case=disocclusion count=pending frames=slice3\n", rate);
	}

	free(l.a);
	free(l.b);
	free(off);

	return !l.bad;
}

int
IQC_Scan(const char *path, FILE *out, FILE *err)
{
	static refrec_frame_t frame;
	static refrec_call_t call;
	static dlight_t prevdl[MAX_DLIGHTS];
	static lightstyle_t prevls[MAX_LIGHTSTYLES];
	static int64_t from[MAX_LIGHTSTYLES];	/* the time of the first demo frame that showed each style's value */
	refrec_reader_t r, rec, cvars;
	refrec_header_t h;
	refrec_type_t type;
	uint32_t ncvars;
	iqc_frame_t *fr = NULL, *f;
	size_t n = 0, cap = 0;
	int64_t still = -1;
	double best = 0;
	float prevorg[3] = { 0 }, prevang[3] = { 0 };
	int nprevdl = 0, j, s, status = 1;
	uint8_t *buf = NULL;
	long len;
	FILE *fp = fopen(path, "rb");

	if (!fp || fseek(fp, 0, SEEK_END) != 0 || (len = ftell(fp)) < 0 || fseek(fp, 0, SEEK_SET) != 0 ||
			(uint64_t)len >= 0xffffffffull)
	{
		fprintf(err, "iqcases: cannot open %s\n", path);

		if (fp)
		{
			fclose(fp);
		}

		return 1;
	}

	buf = malloc(len ? len : 1);

	if (!buf || fread(buf, 1, len, fp) != (size_t)len)
	{
		fprintf(err, "iqcases: cannot read %s\n", path);
		fclose(fp);
		free(buf);
		return 1;
	}

	fclose(fp);
	RefRec_ReaderInit(&r, buf, (uint32_t)len);

	if (!RefRec_ReadHeader(&r, &h) || !RefRec_CheckLayout(&h, len, NULL))
	{
		fprintf(err, "iqcases: %s: bad header, or an unfinished trace\n", path);
		goto done;
	}

	if (h.flags & REFREC_FLAG_TRUNCATED)
	{
		fprintf(err, "iqcases: %s: the recorder stopped at its limit (REFREC_FLAG_TRUNCATED), the trace is not whole\n", path);
		goto done;
	}

	RefRec_ReaderInit(&rec, buf, h.string_table_offset);
	rec.pos = REFREC_HEADER_SIZE;

	while (rec.pos < rec.size)
	{
		const refrec_refdef_t *rd = &frame.refdef;
		double t, dx, dy, dz;
		int64_t dt;

		if (!RefRec_ReadRecord(&rec, &type, &call, &frame, &cvars, &ncvars))
		{
			fprintf(err, "iqcases: %s: bad record at offset %u\n", path, rec.pos);
			goto done;
		}

		if (type != REC_RENDERFRAME)
		{
			continue;
		}

		t = rd->time;

		if (!(t >= 0 && t <= REFREC_REPLAY_MAX_TIME) || !IQC_Finite3(rd->vieworg) ||
				!IQC_Finite3(rd->viewangles) || rd->num_dlights < 0 || rd->num_dlights > MAX_DLIGHTS)
		{
			fprintf(err, "iqcases: %s: a view or time value is not finite or out of range at demo frame %zu\n", path, n);
			goto done;
		}

		for (j = 0; j < rd->num_dlights; j++)
		{
			if (!IQC_Finite3(frame.dlights[j].origin) || !IQC_Finite3(frame.dlights[j].color))
			{
				fprintf(err, "iqcases: %s: a dlight is not finite at demo frame %zu\n", path, n);
				goto done;
			}
		}

		for (j = 0; j < MAX_LIGHTSTYLES; j++)
		{
			if (!IQC_Finite3(rd->lightstyles[j].rgb) || !isfinite(rd->lightstyles[j].white))
			{
				fprintf(err, "iqcases: %s: a lightstyle is not finite at demo frame %zu\n", path, n);
				goto done;
			}
		}

		if (n == cap)
		{
			iqc_frame_t *nf;

			cap = cap ? cap * 2 : 1024;

			if (!(nf = realloc(fr, cap * sizeof(*fr))))
			{
				fprintf(err, "iqcases: out of memory\n");
				goto done;
			}

			fr = nf;
		}

		f = &fr[n];
		memset(f, 0, sizeof(*f));
		f->ms = llround(t * 1000.0);

		if (n)
		{
			double dyaw = IQC_Wrap((double)rd->viewangles[1] - prevang[1]);

			dt = f->ms - fr[n - 1].ms;

			if (dt < 0)
			{
				fprintf(err, "iqcases: %s: the demo's clock runs backwards at demo frame %zu (%lld ms after %lld)\n",
						path, n, (long long)f->ms, (long long)fr[n - 1].ms);
				goto done;
			}

			f->turn = fabs(dyaw) * 1000 > IQC_TURN_DEG * 60.0 * dt;

			dx = (double)rd->vieworg[0] - prevorg[0];
			dy = (double)rd->vieworg[1] - prevorg[1];
			dz = (double)rd->vieworg[2] - prevorg[2];
			f->change = sqrt(dx * dx + dy * dy + dz * dz) +
				fabs(IQC_Wrap((double)rd->viewangles[0] - prevang[0])) + fabs(dyaw) +
				fabs(IQC_Wrap((double)rd->viewangles[2] - prevang[2]));

			for (j = 0; j < rd->num_dlights; j++)
			{
				const dlight_t *d = &frame.dlights[j];
				double lx = (double)d->origin[0] - rd->vieworg[0];
				double ly = (double)d->origin[1] - rd->vieworg[1];
				double lz = (double)d->origin[2] - rd->vieworg[2];

				if (lx * lx + ly * ly + lz * lz <= IQC_FLASH_UNITS * IQC_FLASH_UNITS &&
						!IQC_Present(prevdl, nprevdl, d))
				{
					f->flash = 1;
				}
			}

			/* a switched light, not a flicker: the style held one value
			   for IQC_STYLE_HELD_MS of demo time and then changes */
			for (s = 0; s < MAX_LIGHTSTYLES; s++)
			{
				if (IQC_StyleDiffers(&rd->lightstyles[s], &prevls[s]))
				{
					if (f->ms - from[s] >= IQC_STYLE_HELD_MS)
					{
						f->style = 1;
					}

					from[s] = f->ms;
				}
			}

			if (n >= IQC_STILL_FROM && (still < 0 || f->change < best))
			{
				still = (int64_t)n;
				best = f->change;
			}
		}
		else
		{
			for (j = 0; j < MAX_LIGHTSTYLES; j++)
			{
				from[j] = f->ms;
			}
		}

		memcpy(prevorg, rd->vieworg, sizeof(prevorg));
		memcpy(prevang, rd->viewangles, sizeof(prevang));
		memcpy(prevdl, frame.dlights, sizeof(dlight_t) * rd->num_dlights);
		nprevdl = rd->num_dlights;
		memcpy(prevls, rd->lightstyles, sizeof(prevls));
		n++;
	}

	if (n)
	{
		fprintf(out, "iqcases: %s: %zu demo frames, %lld..%lld ms\n", path, n,
				(long long)fr[0].ms, (long long)fr[n - 1].ms);
	}
	else
	{
		fprintf(out, "iqcases: %s: 0 demo frames\n", path);
	}

	if (!IQC_Report(out, fr, n, still))
	{
		fprintf(err, "iqcases: out of memory\n");
		goto done;
	}

	status = 0;

done:
	free(fr);
	free(buf);

	return status;
}

#ifndef IQCASES_NO_MAIN
int
main(int argc, char **argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: iqcases <trace>\n");
		return 2;
	}

	return IQC_Scan(argv[1], stdout, stderr);
}
#endif
