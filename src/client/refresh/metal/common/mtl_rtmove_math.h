/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The moving lights of the Ray traced look while r_rt_live is on
 * (TASK453, docs/runbook/TASK453.md): an explosion is a ball of fire. The
 * client gives its light one colour and a strength that falls by a
 * sixteenth each tenth of a second, so the strength tells the age, and a
 * fixed curve gives the colour, the power, how big the ball is and where
 * its middle stands. Its light falls off with the square of the distance
 * and with the angle it meets a face at, which gl1's rule has neither of.
 * A laser (TASK454, docs/runbook/TASK454.md) lights from the whole of its
 * line at once, summed in closed form, so there is no row of bulbs in it.
 * Shared with the host test (tests/metal/rm_rtmove_test.c); plain C that
 * the Metal shading language compiles too. Needs common/mtl_rtdir_math.h
 * first.
 *
 * =======================================================================
 */

#ifndef MTL_RTMOVE_MATH_H
#define MTL_RTMOVE_MATH_H

/* an explosion's light as the client gives it (cl_tempentities.c): 350 and its colour at once, a sixteenth less each step of 100 ms */
#define MTL_RTFIRE_LIGHT 350.0f
#define MTL_RTFIRE_STEPS 16
#define MTL_RTFIRE_STEP 0.1f
/* the steps after which a burst gives no more light: a rocket's is drawn for one more, and the kept light of the last pictures fades in it */
#define MTL_RTFIRE_END 13.0f

/* the light a face takes 100 units from a new ball of fire, straight before it, in the lightmap's units */
#define MTL_RTFIRE_POWER 1000.0f

/*
 * The share of a ball of fire's light that the walls give back: r_rt_live_scale
 * makes the returned light of lamps strong, and with the whole of a
 * burst's it filled every shadow the burst threw
 */
#define MTL_RTFIRE_RETURN 0.25f

/* in the place of a ball of fire's radius: a shot's light, whose end is soft (mtl_rtshot_add); far under the smallest ball */
#define MTL_RTSHOT 0.25f
/* what is left of a shot's strength from which it counts whole, in the lightmap's units: twice gl1's DLIGHT_CUTOFF */
#define MTL_RTSHOT_WHOLE 128.0f

#ifndef __METAL_VERSION__

/* one place of the curve */
typedef struct
{
	float r, g, b;          /* the light's colour times its power */
	float size;             /* the ball's radius */
	float rise;             /* how far its middle has risen */
} mtl_rtfire_t;

/*
 * How many steps old the burst is whose light has this strength and
 * colour, or -1 for any other light. into is how far the view's time is
 * into its tenth of a second (0 to 1): a burst begins with one.
 */
static inline float
mtl_rtfire_age(float light, float r, float g, float b, float into)
{
	const float left = light * ((float)MTL_RTFIRE_STEPS / MTL_RTFIRE_LIGHT);
	const float whole = (float)(int)((left > 0.0f) ? ((left < 17.0f) ? left + 0.5f : 17.0f) : 0.0f);
	const float off = left - whole;

	if ((r != 1.0f) || (g != 0.5f) || (b != 0.5f) || !(whole >= 1.0f) || !(whole <= (float)MTL_RTFIRE_STEPS) ||
		!(off > -0.01f) || !(off < 0.01f))
	{
		return -1.0f;
	}

	return (float)MTL_RTFIRE_STEPS - whole + ((into > 0.0f) ? ((into < 1.0f) ? into : 1.0f) : 0.0f);
}

/* from a to b as age goes from x to y */
static inline float
mtl_rtfire_mix(float age, float x, float y, float a, float b)
{
	return a + (b - a) * ((age - x) / (y - x));
}

/* the curve: white-hot for a tenth of a second, orange for most of its life, then a red that dies */
static inline mtl_rtfire_t
mtl_rtfire(float age)
{
	/* age, power, green and blue of red 1, radius, rise */
	static const float c[7][6] = {
		{ 0.0f, 1.0f, 0.90f, 0.72f, 16.0f, 0.0f },
		{ 1.0f, 0.92f, 0.80f, 0.48f, 24.0f, 2.0f },
		{ 2.5f, 0.70f, 0.56f, 0.18f, 32.0f, 6.0f },
		{ 5.0f, 0.45f, 0.40f, 0.07f, 40.0f, 12.0f },
		{ 8.5f, 0.22f, 0.26f, 0.03f, 48.0f, 20.0f },
		{ 11.0f, 0.06f, 0.14f, 0.015f, 52.0f, 25.0f },
		{ MTL_RTFIRE_END, 0.0f, 0.08f, 0.01f, 52.0f, 28.0f }
	};
	mtl_rtfire_t f = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	float v[6];
	int i = 0, k;

	if (!(age >= 0.0f) || !(age < MTL_RTFIRE_END))
	{
		return f;
	}

	while ((i < 5) && (age >= c[i + 1][0]))
	{
		i++;
	}

	for (k = 1; k < 6; k++)
	{
		v[k] = mtl_rtfire_mix(age, c[i][0], c[i + 1][0], c[i][k], c[i + 1][k]);
	}

	f.r = v[1];
	f.g = v[1] * v[2];
	f.b = v[1] * v[3];
	f.size = v[4];
	f.rise = v[5];
	return f;
}

/* a fire's unrest at a time in steps, -1 to 1 and smooth, another for each seed */
static inline float
mtl_rtfire_wave(float t, float seed)
{
	/* two waves of bows, 4u(1 - u), up and down by turns */
	float sum = 0.0f;
	int i;

	for (i = 0; i < 2; i++)
	{
		const float x = t * ((i == 0) ? 0.37f : 0.83f) + seed * ((i == 0) ? 0.731f : 1.377f);
		const int w = (int)x - ((x < 0.0f) ? 1 : 0);
		const float u = x - (float)w;
		const float bow = 4.0f * u * (1.0f - u);

		sum += ((w & 1) ? -bow : bow) * ((i == 0) ? 0.6f : 0.4f);
	}

	return sum;
}

#endif

/*
 * What a ball of fire of radius size at o gives the point p of unit normal
 * n, per unit of its colour, in the lightmap's units: the square of the
 * distance, softened inside the ball, the angle, which a ball meets a
 * little better than a point does, and an end at reach without an edge.
 */
static inline float
mtl_rtfire_add(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, float reach, float size)
{
	const mtl_rts_v3_t to = mtl_rts_v3(o.x - p.x, o.y - p.y, o.z - p.z);
	const float h = mtl_rts_dot(to, n), d2 = mtl_rts_dot(to, to);
	const float x = d2 / (reach * reach);
	const float soft = 0.25f * size;

	if (!(h > 0.0f) || !(x < 1.0f) || !(size > 0.0f))
	{
		return 0.0f;
	}

	return MTL_RTFIRE_POWER * 10000.0f / (d2 + size * size) * ((h + soft) / (MTL_RTS_SQRT(d2) + soft)) * (1.0f - x) * (1.0f - x);
}

/* a laser lights what is nearer than this; half of what an endless one without a glow gives a face 1 unit away */
#define MTL_RTBEAM_REACH 200.0f
#define MTL_RTBEAM_POWER 1500.0f
/* and it is a glow of this radius about the beam: the floor right under it is no brighter than a soldier beside it */
#define MTL_RTBEAM_GLOW 16.0f
/* a shadow ray goes to no point of the laser nearer to its ends than this: they stand in walls */
#define MTL_RTBEAM_END 6.0f

/* a part of a laser from a to b, seen from the point it lights; 0 in ok: none */
typedef struct
{
	mtl_rts_v3_t a, b;
	int ok;
} mtl_rtbeam_t;

static inline mtl_rts_v3_t
mtl_rtbeam_on(mtl_rts_v3_t a, mtl_rts_v3_t b, float t)
{
	return mtl_rts_v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
}

/* how far along from a to b (0 to 1) the line is nearest to the origin */
static inline float
mtl_rtbeam_near(mtl_rts_v3_t a, mtl_rts_v3_t b)
{
	const mtl_rts_v3_t u = mtl_rts_v3(b.x - a.x, b.y - a.y, b.z - a.z);
	const float l2 = mtl_rts_dot(u, u), t = (l2 > 0.0f) ? -mtl_rts_dot(a, u) / l2 : 0.0f;

	return (t > 0.0f) ? ((t < 1.0f) ? t : 1.0f) : 0.0f;
}

/* the part of the laser from o to e that stands before the face through p of unit normal n */
static inline mtl_rtbeam_t
mtl_rtbeam_before(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, mtl_rts_v3_t e)
{
	mtl_rtbeam_t s;
	float ha, hb;

	s.a = mtl_rts_v3(o.x - p.x, o.y - p.y, o.z - p.z);
	s.b = mtl_rts_v3(e.x - p.x, e.y - p.y, e.z - p.z);
	ha = mtl_rts_dot(s.a, n);
	hb = mtl_rts_dot(s.b, n);
	s.ok = ((ha > 0.0f) || (hb > 0.0f)) ? 1 : 0;

	if (s.ok && !(ha > 0.0f))
	{
		s.a = mtl_rtbeam_on(s.a, s.b, ha / (ha - hb));
	}
	else if (s.ok && !(hb > 0.0f))
	{
		s.b = mtl_rtbeam_on(s.b, s.a, hb / (hb - ha));
	}

	return s;
}

/*
 * What the laser from o to e, a glow of the radius thick, gives the point p of unit
 * normal n, per unit of its colour, in the lightmap's units: the sum over
 * every point x of its line of the angle by the square of the distance,
 * (n . x) / |x|^3, softened by the glow, which has a closed form; an end at reach without an edge.
 */
static inline float
mtl_rtbeam_add(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, mtl_rts_v3_t e, float reach, float thick)
{
	const mtl_rtbeam_t s = mtl_rtbeam_before(p, n, o, e);
	mtl_rts_v3_t u = mtl_rts_v3(s.b.x - s.a.x, s.b.y - s.a.y, s.b.z - s.a.z), q;
	const float len = MTL_RTS_SQRT(mtl_rts_dot(u, u));
	float from, to, h2, ra, rb, x, sum;

	if (!s.ok || !(len > 0.01f))
	{
		return 0.0f;
	}

	q = mtl_rtbeam_on(s.a, s.b, mtl_rtbeam_near(s.a, s.b));
	x = mtl_rts_dot(q, q) / (reach * reach);

	if (!(x < 1.0f))
	{
		return 0.0f;
	}

	/* along the line, from where it is nearest to the point */
	u = mtl_rts_v3(u.x / len, u.y / len, u.z / len);
	from = mtl_rts_dot(s.a, u);
	to = from + len;
	q = mtl_rts_v3(s.a.x - u.x * from, s.a.y - u.y * from, s.a.z - u.z * from);
	h2 = mtl_rts_dot(q, q) + thick * thick;
	ra = MTL_RTS_SQRT(h2 + from * from);
	rb = MTL_RTS_SQRT(h2 + to * to);
	sum = mtl_rts_dot(n, q) * (to / rb - from / ra) / h2 + mtl_rts_dot(n, u) * (1.0f / ra - 1.0f / rb);
	return (sum > 0.0f) ? MTL_RTBEAM_POWER * sum * (1.0f - x) * (1.0f - x) : 0.0f;
}

/*
 * A shot's light, or any other that is no ball of fire, while the
 * brightness follows the view or r_rt_live is on (TASK433): gl1's rule
 * stops at 64 of 255, along straight lines, which nobody saw beside the
 * stock light, and which stood as a patch with hard edges on a dark floor
 * once it was made brighter. Here the strength less the two distances
 * counts whole from 128 on and runs out to 0, half of gl1's last step
 * being where gl1's edge is, and the distance along the face is a circle's.
 */
static inline float
mtl_rtshot_add(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, float reach)
{
	const mtl_rts_v3_t q = mtl_rts_v3(o.x - p.x, o.y - p.y, o.z - p.z);
	const float h = mtl_rts_dot(q, n), along = mtl_rts_dot(q, q) - h * h;
	const float left = reach - h - MTL_RTS_SQRT((along > 0.0f) ? along : 0.0f);
	const float t = (left < MTL_RTSHOT_WHOLE) ? left / MTL_RTSHOT_WHOLE : 1.0f;

	return ((h >= 0.0f) && (left > 0.0f)) ? left * t * t * (3.0f - 2.0f * t) : 0.0f;
}

/* a moving light at a point: a laser's (size below 0, its glow), a ball of fire's (its radius), a shot's (MTL_RTSHOT), else (0) gl1's */
static inline float
mtl_rtmove_add(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, mtl_rts_v3_t e, float reach, float size)
{
	if (size < 0.0f)
	{
		return mtl_rtbeam_add(p, n, o, e, reach, -size);
	}

	if ((size > 0.0f) && (size <= MTL_RTSHOT))
	{
		return mtl_rtshot_add(p, n, o, reach);
	}

	return (size > 0.0f) ? mtl_rtfire_add(p, n, o, reach, size) : mtl_rtdir_dlight_add(p, n, o, reach);
}

/* where the shadow ray of a moving light goes from the point p: its middle, and for a laser the nearest place on it */
static inline mtl_rts_v3_t
mtl_rtmove_at(mtl_rts_v3_t p, mtl_rts_v3_t n, mtl_rts_v3_t o, mtl_rts_v3_t e, float size)
{
	mtl_rtbeam_t s;
	mtl_rts_v3_t u, q;
	float len, t, end;

	if (!(size < 0.0f))
	{
		return o;
	}

	s = mtl_rtbeam_before(p, n, o, e);
	q = mtl_rtbeam_on(s.a, s.b, mtl_rtbeam_near(s.a, s.b));
	/* and that place on the whole laser, kept off its ends */
	u = mtl_rts_v3(e.x - o.x, e.y - o.y, e.z - o.z);
	len = MTL_RTS_SQRT(mtl_rts_dot(u, u));
	end = (len > 2.0f * MTL_RTBEAM_END) ? MTL_RTBEAM_END / len : 0.5f;
	t = mtl_rts_dot(mtl_rts_v3(q.x + p.x - o.x, q.y + p.y - o.y, q.z + p.z - o.z), u) / (len * len);
	return mtl_rtbeam_on(o, e, (t > end) ? ((t < 1.0f - end) ? t : 1.0f - end) : end);
}

/* the share of a moving light's light that the walls give back */
static inline float
mtl_rtmove_return(float size)
{
	return (size > MTL_RTSHOT) ? MTL_RTFIRE_RETURN : 1.0f;
}

#endif
