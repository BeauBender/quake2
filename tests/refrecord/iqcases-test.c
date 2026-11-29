/*
 * tests/refrecord/iqcases-test.c -- host test of tests/refrecord/iqcases.c
 * (TASK110 slice 2), on traces written here through the real recorder,
 * src/client/vid/refrecord.c, with known answers worked out by hand below.
 * Built by tests/check-iqcases.sh as
 *
 *   cc -c -o refrecord.o src/client/vid/refrecord.c
 *   cc -DIQCASES_NO_MAIN -include tests/refrecord/iqcases.c \
 *       tests/refrecord/iqcases-test.c refrecord.o -lm
 *
 * (both with -std=gnu99 -DYQ2OSTYPE='"test"' -DYQ2ARCH='"test"')
 *
 * and run as "iqcases-test DIR" (DIR a scratch directory for the traces).
 * Prints "ok <case>" or "FAIL <case>: <why>" per case and exits 1 when any
 * case fails. The check's mutants each name the case that must refuse them.
 *
 * Every trace starts with two console frames (no 3D view, so no demo
 * frame) and then has its demo frames 100 ms apart from 1000 ms, a server
 * frame each, as a pin run's timedemo records them. So trace frame i is at
 * 1000 + 100 i ms, which is replay frame 6 i at 60 Hz and 12 i at 120 Hz:
 * an event there is listed at that replay frame, and a fast step from
 * trace frame i - 1 to i covers replay frames 6 (i - 1) + 1 .. 6 i (the
 * replay models are in iqcases.c's header).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int failures;
static const char *dir;

typedef struct
{
	double ms;
	float org[3], ang[3];
	int ndl;
	dlight_t dl[4];
	lightstyle_t ls[MAX_LIGHTSTYLES];
} tf_t;

static tf_t tf[64];

static void
check(const char *name, int ok, const char *why)
{
	if (ok)
	{
		printf("ok %s\n", name);
	}
	else
	{
		printf("FAIL %s: %s\n", name, why);
		failures++;
	}
}

/* n frames 100 ms apart from 1000 ms, the view still at (100, 50, 0) */
static void
T_Reset(int n)
{
	int i;

	memset(tf, 0, sizeof(tf));

	for (i = 0; i < n; i++)
	{
		tf[i].ms = 1000 + 100 * i;
		tf[i].org[0] = 100;
		tf[i].org[1] = 50;
	}
}

static void
T_Console(void)
{
	int a[3] = { 0, 0, 'a' };
	float scale = 1;

	RefRec_Control(REC_BEGINFRAME, 0);
	RefRec_Draw(REC_CHARSCALED, a, 3, &scale, 1, NULL, NULL, 0);
	RefRec_Control(REC_ENDFRAME, 0);
}

static void
T_Frame(const tf_t *f)
{
	static refdef_t fd;

	memset(&fd, 0, sizeof(fd));
	fd.width = 640;
	fd.height = 480;
	fd.fov_x = 90;
	fd.fov_y = 73.74f;
	memcpy(fd.vieworg, f->org, sizeof(fd.vieworg));
	memcpy(fd.viewangles, f->ang, sizeof(fd.viewangles));
	fd.time = (float)(f->ms / 1000.0);
	fd.lightstyles = (lightstyle_t *)f->ls;
	fd.num_dlights = f->ndl;
	fd.dlights = (dlight_t *)f->dl;

	RefRec_Control(REC_BEGINFRAME, 0);
	RefRec_RenderFrame(&fd);
	RefRec_Control(REC_ENDFRAME, 0);
}

/* writes DIR/<name>.q2r with the first n frames of tf and returns its path */
static const char *
T_Write(const char *name, int n)
{
	static char path[1024];
	int i;

	snprintf(path, sizeof(path), "%s/%s.q2r", dir, name);
	remove(path);
	RefRec_StartRecord(path, 640, 480, 30);
	T_Console();
	T_Console();

	for (i = 0; i < n; i++)
	{
		T_Frame(&tf[i]);
	}

	RefRec_StopRecord();

	return path;
}

static char out[1 << 16];
static int status;

/* runs the reader on path; out holds what it printed, status its result */
static void
T_Scan(const char *path)
{
	FILE *o = tmpfile(), *e = tmpfile();
	size_t n;

	if (!o || !e)
	{
		fprintf(stderr, "iqcases-test: no temporary file\n");
		exit(2);
	}

	status = IQC_Scan(path, o, e);
	rewind(o);
	out[0] = '\n';
	n = fread(out + 1, 1, sizeof(out) - 2, o);
	out[n + 1] = '\0';
	fclose(o);
	fclose(e);
}

/* the refusal message of a scan, from its error stream */
static char err[4096];

static void
T_ScanErr(const char *path)
{
	FILE *o = tmpfile(), *e = tmpfile();
	size_t n;

	if (!o || !e)
	{
		exit(2);
	}

	status = IQC_Scan(path, o, e);
	rewind(e);
	n = fread(err, 1, sizeof(err) - 1, e);
	err[n] = '\0';
	fclose(o);
	fclose(e);
}

/* true when out holds the whole line l */
static int
has(const char *l)
{
	char want[512];

	snprintf(want, sizeof(want), "\n%s\n", l);

	return strstr(out, want) != NULL;
}

static char why[1024];

/* every line of a NULL-ended list in out, and a status of 0 */
static int
all(const char *const *lines)
{
	int i;

	if (status != 0)
	{
		snprintf(why, sizeof(why), "the scan was refused (status %d)", status);
		return 0;
	}

	for (i = 0; lines[i]; i++)
	{
		if (!has(lines[i]))
		{
			snprintf(why, sizeof(why), "no line \"%s\" in:%s", lines[i], out);
			return 0;
		}
	}

	return 1;
}

/*
 * still: trace frames 29, 30 and 31 do not move the view, every other one
 * turns it by 1 degree. Frame 29 is inside the first 30 frames, so the
 * still frame is 30, the first of the two after it with no change.
 */
static void
C_Still(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=still count=1 frames=30",
		"iqcases rate=60 case=still count=1 frames=180",
		"iqcases rate=120 case=still count=1 frames=360",
		NULL
	};
	int i;

	T_Reset(35);

	for (i = 1; i < 35; i++)
	{
		tf[i].ang[1] = tf[i - 1].ang[1] + ((i >= 29 && i <= 31) ? 0 : 1);
	}

	T_Scan(T_Write("still", 35));
	check("still-frame30", all(want), why);
}

/*
 * still, the origin: every frame turns by 1 degree but frame 31, which
 * moves the view 2 units without turning (a change of 2), and frame 33,
 * which turns by 0.5 (a change of 0.5, the smallest).
 */
static void
C_StillOrigin(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=still count=1 frames=33",
		"iqcases rate=60 case=still count=1 frames=198",
		NULL
	};
	int i;

	T_Reset(35);

	for (i = 1; i < 35; i++)
	{
		tf[i].ang[1] = tf[i - 1].ang[1] + (i == 31 ? 0 : i == 33 ? 0.5f : 1);
		tf[i].org[1] = tf[i - 1].org[1] + (i == 31 ? 2 : 0);
	}

	T_Scan(T_Write("still-origin", 35));
	check("still-origin", all(want), why);
}

/*
 * moving: 35 frames from 1000 to 4400 ms are 3400 ms, 204 steps of 1/60 s
 * and 408 of 1/120 s, so 205 and 409 replay frames.
 */
static void
C_Moving(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=moving count=35 frames=0..34",
		"iqcases rate=60 case=moving count=205 frames=0..204",
		"iqcases rate=120 case=moving count=409 frames=0..408",
		NULL
	};

	T_Reset(35);
	T_Scan(T_Write("moving", 35));
	check("moving", all(want), why);
}

/*
 * turns: yaw 0, 30, 61, 31, 0, 0. A step of exactly 30 degrees in 100 ms
 * is 5 degrees per 1/60 s, not more, so only steps 2 (+31) and 4 (-31) are
 * fast turns. At a rate the turn is every replay frame inside the fast
 * step, as the client interpolates the view across it: strictly after
 * trace frame 1's time (replay frame 6 at 60 Hz) up to and including trace
 * frame 2's (12), so 7 to 12 and 19 to 24 at 60 Hz, 13 to 24 and 37 to 48
 * at 120 Hz.
 */
static void
C_Turn(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=turn count=2 frames=2,4",
		"iqcases rate=60 case=turn count=12 frames=7..12,19..24",
		"iqcases rate=120 case=turn count=24 frames=13..24,37..48",
		NULL
	};
	static const float yaw[] = { 0, 30, 61, 31, 0, 0 };
	int i;

	T_Reset(6);

	for (i = 0; i < 6; i++)
	{
		tf[i].ang[1] = yaw[i];
	}

	T_Scan(T_Write("turn", 6));
	check("turn-boundary", all(want), why);
}

/* the yaw across 180 / -180: 170 to -160 and back are 30 degrees, -159 is 31 */
static void
C_Wrap(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=turn count=1 frames=3",
		"iqcases rate=60 case=turn count=6 frames=13..18",
		"iqcases rate=120 case=turn count=12 frames=25..36",
		NULL
	};
	static const float yaw[] = { 170, -160, 170, -159 };
	int i;

	T_Reset(4);

	for (i = 0; i < 4; i++)
	{
		tf[i].ang[1] = yaw[i];
	}

	T_Scan(T_Write("wrap", 4));
	check("turn-wrap", all(want), why);
}

/*
 * muzzle flashes, the view at (100, 50, 0): frame 1 a new light exactly
 * 64 units away along x; frame 2 the same light, not new; frame 4 a new
 * light 65 units away, too far (frame 3 has one 100 units above, too
 * far); frame 5 a new light exactly 64 units below;
 * frame 6 that light in another colour, so a new one; frame 7 a light at
 * frame 6's origin in its colour with another radius, so a new one too:
 * the next shot of a weapon that fires every server frame from a view that
 * stands still (the same light keeps its radius, as a muzzle flash does
 * for the two frames it lasts).
 */
static void
C_Flash(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=flash count=4 frames=1,5..7",
		"iqcases rate=60 case=flash count=4 frames=6,30,36,42",
		"iqcases rate=120 case=flash count=4 frames=12,60,72,84",
		NULL
	};
	int i;

	T_Reset(8);

	for (i = 1; i <= 2; i++)
	{
		tf[i].ndl = 1;
		tf[i].dl[0].origin[0] = 164;
		tf[i].dl[0].origin[1] = 50;
		tf[i].dl[0].color[0] = 1;
		tf[i].dl[0].intensity = 200;
	}

	tf[3].ndl = 1;
	tf[3].dl[0].origin[0] = 100;
	tf[3].dl[0].origin[1] = 50;
	tf[3].dl[0].origin[2] = 100;
	tf[3].dl[0].color[0] = 1;
	tf[3].dl[0].intensity = 200;

	tf[4].ndl = 1;
	tf[4].dl[0].origin[0] = 165;
	tf[4].dl[0].origin[1] = 50;
	tf[4].dl[0].color[0] = 1;
	tf[4].dl[0].intensity = 200;

	for (i = 5; i <= 7; i++)
	{
		tf[i].ndl = 1;
		tf[i].dl[0].origin[0] = 100;
		tf[i].dl[0].origin[1] = 50;
		tf[i].dl[0].origin[2] = -64;
		tf[i].dl[0].color[0] = 1;
		tf[i].dl[0].color[1] = i >= 6 ? 1 : 0;
		tf[i].dl[0].intensity = i == 7 ? 217 : 200;
	}

	T_Scan(T_Write("flash", 8));
	check("flash-boundary", all(want), why);
}

/* every lightstyle of frames 0 .. n - 1 at one value */
static void
T_Styles(int n)
{
	int i, s;

	for (i = 0; i < n; i++)
	{
		for (s = 0; s < MAX_LIGHTSTYLES; s++)
		{
			tf[i].ls[s].rgb[0] = tf[i].ls[s].rgb[1] = tf[i].ls[s].rgb[2] = 1;
			tf[i].ls[s].white = 3;
		}
	}
}

/*
 * lightstyles, each channel: every style holds one value from frame 0, and
 * one channel of one style changes, after at least 10 frames of it: style
 * 5's red alone at frame 10, style 0's white alone at 22, the last style's
 * blue alone at 30 and style 9's green alone at 35.
 */
static void
C_Lightstyle(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=lightstyle count=4 frames=10,22,30,35",
		"iqcases rate=60 case=lightstyle count=4 frames=60,132,180,210",
		"iqcases rate=120 case=lightstyle count=4 frames=120,264,360,420",
		NULL
	};
	int i;

	T_Reset(40);
	T_Styles(40);

	for (i = 0; i < 40; i++)
	{
		if (i >= 10)
		{
			tf[i].ls[5].rgb[0] = 1.5f;
		}

		if (i >= 22)
		{
			tf[i].ls[0].white = 2;
		}

		if (i >= 30)
		{
			tf[i].ls[MAX_LIGHTSTYLES - 1].rgb[2] = 0.5f;
		}

		if (i >= 35)
		{
			tf[i].ls[9].rgb[1] = 0.25f;
		}
	}

	T_Scan(T_Write("lightstyle", 40));
	check("lightstyle", all(want), why);
}

/*
 * lightstyles, the hold: a change counts only after the style held its
 * value for IQC_STYLE_HELD_MS (1000) ms of demo time. Style 20 holds frames
 * 0..8 (900 ms to frame 9) and changes at 9: no. Style 21 holds 0..9 (1000
 * ms) and changes at 10: yes. Style 22 changes on every frame, as a flicker
 * does: never. Style 23 changes on every frame to 10, holds 10..19 (1000
 * ms) and changes at 20: yes. Style 24 changes on every frame to 14, holds
 * 14..22 (900 ms) and changes at 23: no.
 */
static void
C_LightstyleHeld(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=lightstyle count=2 frames=10,20",
		"iqcases rate=60 case=lightstyle count=2 frames=60,120",
		"iqcases rate=120 case=lightstyle count=2 frames=120,240",
		NULL
	};
	int i;

	T_Reset(30);
	T_Styles(30);

	for (i = 0; i < 30; i++)
	{
		tf[i].ls[20].white = i >= 9 ? 1 : 3;
		tf[i].ls[21].white = i >= 10 ? 1 : 3;
		tf[i].ls[22].white = i % 2 ? 1 : 3;
		tf[i].ls[23].white = i >= 20 ? 2 : (i < 10 ? i : 10) % 2 ? 1 : 3;
		tf[i].ls[24].white = i >= 23 ? 2 : (i < 14 ? i : 14) % 2 ? 1 : 3;
	}

	T_Scan(T_Write("lightstyle-held", 30));
	check("lightstyle-held", all(want), why);
}

/*
 * lightstyles, the hold in time, not in demo frames: frame 0 at 1000 ms,
 * frames 1 to 11 50 ms apart (to 1550), then 1999, 2000, 3000 and 3100 ms.
 * Style 30 holds frames 0..11, twelve demo frames, and changes at 12, 999
 * ms after frame 0: no. Style 31 holds 0..12 and changes at 13, 1000 ms
 * after: yes. Style 33 changes at 13 too, then again at 14, after one demo
 * frame of 1000 ms: yes. So 13 and 14, which is 60 and 120 at 60 Hz.
 */
static void
C_LightstyleHeldMs(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=lightstyle count=2 frames=13..14",
		"iqcases rate=60 case=lightstyle count=2 frames=60,120",
		"iqcases rate=120 case=lightstyle count=2 frames=120,240",
		NULL
	};
	static const double ms[] = { 1999, 2000, 3000, 3100 };
	int i;

	T_Reset(16);
	T_Styles(16);

	for (i = 1; i < 16; i++)
	{
		tf[i].ms = i <= 11 ? 1000 + 50 * i : ms[i - 12];
		tf[i].ls[30].white = i >= 12 ? 1 : 3;
		tf[i].ls[31].white = i >= 13 ? 1 : 3;
		tf[i].ls[33].white = i >= 14 ? 2 : i >= 13 ? 1 : 3;
	}

	T_Scan(T_Write("lightstyle-held-ms", 16));
	check("lightstyle-held-ms", all(want), why);
}

/*
 * which replay frame holds a demo frame: frames 0 to 10 at 1000 .. 2000 ms,
 * then 2101, 2102 and 2200 ms. Frame 11 (a flash) lies 66.06 replay
 * frames after frame 0 at 60 Hz and 132.12 at 120 Hz, and frame 12 already
 * holds replay frame 67 and 133, so no replay frame shows frame 11's
 * flash. Frame 12 (a lightstyle change, after frames 0 to 11 held the
 * style) is first held at replay frame 67 (66.12 rounded up) and 133
 * (132.24 rounded up).
 */
static void
C_Held(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=flash count=1 frames=11",
		"iqcases rate=60 case=flash count=0 frames=empty",
		"iqcases rate=120 case=flash count=0 frames=empty",
		"iqcases rate=trace case=lightstyle count=1 frames=12",
		"iqcases rate=60 case=lightstyle count=1 frames=67",
		"iqcases rate=120 case=lightstyle count=1 frames=133",
		NULL
	};

	T_Reset(14);
	tf[11].ms = 2101;
	tf[12].ms = 2102;
	tf[13].ms = 2200;
	tf[11].ndl = 1;
	tf[11].dl[0].origin[0] = 110;
	tf[11].dl[0].origin[1] = 50;
	tf[11].dl[0].color[0] = 1;
	tf[12].ls[7].white = 1;
	tf[13].ls[7].white = 1;
	T_Scan(T_Write("held", 14));
	check("replay-held", all(want), why);
}

/*
 * an event on the last demo frame, between two replay frames: frames 0 to
 * 3 at 1000 .. 1300 ms, frame 4 at 1405. A replay ends at its last whole
 * step, 24 at 60 Hz (24.3 steps in) and 48 at 120 Hz (48.6), which holds
 * frame 3; frame 4 is first reached at 25 and 49, past the end, so its
 * flash is in no replay frame. Frame 3's flash is at 18 and 36.
 */
static void
C_HeldLast(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=flash count=2 frames=3..4",
		"iqcases rate=60 case=flash count=1 frames=18",
		"iqcases rate=120 case=flash count=1 frames=36",
		"iqcases rate=60 case=moving count=25 frames=0..24",
		"iqcases rate=120 case=moving count=49 frames=0..48",
		NULL
	};
	int i;

	T_Reset(5);
	tf[4].ms = 1405;

	for (i = 3; i <= 4; i++)
	{
		tf[i].ndl = 1;
		tf[i].dl[0].origin[0] = 110;
		tf[i].dl[0].origin[1] = 50;
		tf[i].dl[0].color[0] = 1;
		tf[i].dl[0].intensity = 200 + i;
	}

	T_Scan(T_Write("held-last", 5));
	check("replay-last", all(want), why);
}

/* a short still trace: no frame after the first 30, no turn, flash or style */
static void
C_Empty(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=still count=0 frames=empty",
		"iqcases rate=60 case=still count=0 frames=empty",
		"iqcases rate=120 case=turn count=0 frames=empty",
		"iqcases rate=60 case=flash count=0 frames=empty",
		"iqcases rate=120 case=lightstyle count=0 frames=empty",
		"iqcases rate=60 case=moving count=55 frames=0..54",
		NULL
	};

	T_Reset(10);
	T_Scan(T_Write("empty-cases", 10));
	check("empty-case", all(want), why);
}

/* the thresholds, and the replay frames and the turn step at each rate:
   5 degrees a 1/60 s */
static void
C_Thresholds(void)
{
	static const char *const want[] = {
		"iqcases rate=60 replay-frames=55 turn-deg-per-frame=5.000",
		"iqcases rate=120 replay-frames=109 turn-deg-per-frame=2.500",
		"iqcases thresholds still-from=30 turn-deg-per-60th=5 flash-units=64 style-held-ms=1000 disocclusion-reject-pct=10",
		"iqcases rate=60 case=disocclusion count=pending frames=slice3",
		"iqcases rate=120 case=disocclusion count=pending frames=slice3",
		NULL
	};

	T_Reset(10);
	T_Scan(T_Write("thresholds", 10));
	check("thresholds", all(want), why);
}

/* a finished trace with no demo frame: every case empty, at every rate */
static void
C_EmptyTrace(void)
{
	static const char *const want[] = {
		"iqcases rate=trace case=moving count=0 frames=empty",
		"iqcases rate=60 case=moving count=0 frames=empty",
		"iqcases rate=120 case=moving count=0 frames=empty",
		"iqcases rate=120 case=still count=0 frames=empty",
		"iqcases rate=60 case=turn count=0 frames=empty",
		NULL
	};

	T_Reset(0);
	T_Scan(T_Write("empty-trace", 0));
	check("empty-trace", all(want), why);
}

/* refused <case> <message>: the last scan was refused with that message */
static void
refused(const char *name, const char *msg)
{
	char w[4200];

	snprintf(w, sizeof(w), "status %d, message: %s", status, err);
	check(name, status == 1 && strstr(err, msg) != NULL, w);
}

static void
C_Refused(void)
{
	char path[1024], half[1024];
	FILE *f;
	long len;
	char *buf;
	int i;

	/* the recorder stopped at its limit */
	T_Reset(10);
	RefRec_SetFrameLimit(4);
	T_ScanErr(T_Write("truncated", 10));
	RefRec_SetFrameLimit(0);
	refused("refuse-truncated", "REFREC_FLAG_TRUNCATED");

	/* no trace at all */
	snprintf(path, sizeof(path), "%s/junk.q2r", dir);
	f = fopen(path, "wb");

	for (i = 0; f && i < 200; i++)
	{
		fputc('j', f);
	}

	if (f)
	{
		fclose(f);
	}

	T_ScanErr(path);
	refused("refuse-junk", "bad header");

	/* the first half of a whole trace */
	T_Reset(10);
	snprintf(path, sizeof(path), "%s", T_Write("whole", 10));
	snprintf(half, sizeof(half), "%s/half.q2r", dir);
	f = fopen(path, "rb");
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	rewind(f);
	buf = malloc(len);
	fread(buf, 1, len, f);
	fclose(f);
	f = fopen(half, "wb");
	fwrite(buf, 1, len / 2, f);
	fclose(f);
	free(buf);
	T_ScanErr(half);
	refused("refuse-half", "bad header");

	/* the demo's clock runs backwards */
	T_Reset(5);
	tf[3].ms = 1150;
	T_ScanErr(T_Write("backwards", 5));
	refused("refuse-backwards", "runs backwards");

	/* a view that is not a number */
	T_Reset(5);
	tf[2].org[1] = NAN;
	T_ScanErr(T_Write("nan", 5));
	refused("refuse-nonfinite", "not finite");

	/* a view angle that is not a number */
	T_Reset(5);
	tf[2].ang[0] = NAN;
	T_ScanErr(T_Write("nan-angle", 5));
	refused("refuse-nonfinite-angle", "a view or time value is not finite");

	/* a dlight whose origin is not a number, then one whose colour is not */
	T_Reset(5);
	tf[2].ndl = 1;
	tf[2].dl[0].origin[0] = NAN;
	tf[2].dl[0].color[0] = 1;
	T_ScanErr(T_Write("nan-dlight-origin", 5));
	refused("refuse-nonfinite-dlight-origin", "a dlight is not finite");

	T_Reset(5);
	tf[2].ndl = 1;
	tf[2].dl[0].origin[0] = 120;
	tf[2].dl[0].color[1] = NAN;
	T_ScanErr(T_Write("nan-dlight-colour", 5));
	refused("refuse-nonfinite-dlight-colour", "a dlight is not finite");

	/* a time before 0, in the first frame so no later frame runs backwards */
	T_Reset(5);
	tf[0].ms = -100;
	T_ScanErr(T_Write("negative-time", 5));
	refused("refuse-negative-time", "out of range");

	/* a time after REFREC_REPLAY_MAX_TIME, in the last frame */
	T_Reset(5);
	tf[4].ms = 2.0 * REFREC_REPLAY_MAX_TIME * 1000.0;
	T_ScanErr(T_Write("late-time", 5));
	refused("refuse-late-time", "out of range");

	/* a lightstyle that is not a number, in frames 2 to 4: each such frame
	   would compare unequal to the one before */
	T_Reset(5);

	for (i = 2; i <= 4; i++)
	{
		tf[i].ls[3].white = NAN;
	}

	T_ScanErr(T_Write("nan-style", 5));
	refused("refuse-nonfinite-style", "a lightstyle is not finite");

	/* a lightstyle whose green is not a number, its white a number */
	T_Reset(5);

	for (i = 2; i <= 4; i++)
	{
		tf[i].ls[3].rgb[1] = NAN;
	}

	T_ScanErr(T_Write("nan-style-rgb", 5));
	refused("refuse-nonfinite-style-rgb", "a lightstyle is not finite");

	/* no such file */
	snprintf(path, sizeof(path), "%s/absent.q2r", dir);
	remove(path);
	T_ScanErr(path);
	refused("refuse-absent", "cannot open");
}

/* the recorder's notes (the truncation) are expected here, not printed */
static void
T_Quiet(const char *fmt, ...)
{
	(void)fmt;
}

int
main(int argc, char **argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: iqcases-test DIR\n");
		return 2;
	}

	dir = argv[1];
	RefRec_SetPrint(T_Quiet);
	C_Still();
	C_StillOrigin();
	C_Moving();
	C_Turn();
	C_Wrap();
	C_Flash();
	C_Lightstyle();
	C_LightstyleHeld();
	C_LightstyleHeldMs();
	C_Held();
	C_HeldLast();
	C_Empty();
	C_Thresholds();
	C_EmptyTrace();
	C_Refused();

	return failures ? 1 : 0;
}
