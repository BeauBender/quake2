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
 * The brightness of the Ray traced look that follows the light in view
 * (TASK433, docs/runbook/TASK433.md): what a measured pixel adds to the
 * frame's mean log light, the brightness that mean asks for, and the step
 * toward it by time. Shared by rm_rtexp.metal and the host test
 * (tests/metal/rm_rtexp_test.c); plain C that the Metal shading language
 * compiles too. The brightness is a factor on the traced light, 1 where
 * nothing is changed; the light is measured before it, so the factor never
 * measures itself.
 *
 * =======================================================================
 */

#ifndef MTL_RTEXP_MATH_H
#define MTL_RTEXP_MATH_H

#ifdef __METAL_VERSION__
#define MTL_RTEXP_LOG2 log2
#define MTL_RTEXP_EXP2 exp2
#else
#include <math.h>
#define MTL_RTEXP_LOG2 log2f
#define MTL_RTEXP_EXP2 exp2f
#endif

/* every MTL_RTEXP_STEP-th pixel a row and a column is measured */
#define MTL_RTEXP_STEP 8u

/* the log2 of the light is held to this many stops under 1 and to 2 above, in steps of 1 / MTL_RTEXP_Q */
#define MTL_RTEXP_FLOOR 6.0f
#define MTL_RTEXP_TOP 2.0f
#define MTL_RTEXP_Q 64.0f

/* the two limits of the brightness lie in these, whatever the cvars say: two stops down and two up */
#define MTL_RTEXP_MIN 0.25f
#define MTL_RTEXP_MAX 4.0f

/* the time in which the distance to the goal falls to 1 / e, in seconds, and the stops a second it moves at most */
#define MTL_RTEXP_TAU 0.35f
#define MTL_RTEXP_RATE 3.0f

/* 1 for a number between lo and hi; written so that a value that is not a number fails */
static inline int
mtl_rtexp_in(float v, float lo, float hi)
{
	return ((v >= lo) && (v <= hi)) ? 1 : 0;
}

/*
 * A pixel's light (r, g, b), drawn at brightness k, as a whole number of
 * steps of its log2 above the floor: 0 to 512, so the sum over an 8K view
 * stays inside 32 bits. Black, and a value that is not a number, are the
 * floor.
 */
static inline unsigned
mtl_rtexp_q(float r, float g, float b, float k)
{
	const float l = (k > 0.0f) ? ((0.2126f * r + 0.7152f * g + 0.0722f * b) / k) : 0.0f;
	float s;

	if (!(l > 0.0f))
	{
		return 0u;
	}

	s = MTL_RTEXP_LOG2((l < 4.0f) ? l : 4.0f) + MTL_RTEXP_FLOOR;
	return (s > 0.0f) ? (unsigned)(s * MTL_RTEXP_Q + 0.5f) : 0u;
}

/* the mean log light of n measured pixels of sum sum, as a light: 2 to the mean; 0 with none measured */
static inline float
mtl_rtexp_mean(unsigned sum, unsigned n)
{
	return n ? MTL_RTEXP_EXP2((float)sum / ((float)n * MTL_RTEXP_Q) - MTL_RTEXP_FLOOR) : 0.0f;
}

/*
 * The brightness a mean light asks for: (want / mean) to the power amount,
 * within lo and hi. amount 1 brings every view to the same mean, 0 none;
 * between, a dark room stays darker than a bright one. 0, no goal, for a
 * mean, want or amount that is not a number or not above 0.
 */
static inline float
mtl_rtexp_goal(float mean, float want, float amount, float lo, float hi)
{
	float g;

	if (!mtl_rtexp_in(mean, 1e-6f, 1e6f) || !mtl_rtexp_in(want, 1e-6f, 1e6f) || !mtl_rtexp_in(amount, 0.0f, 1.0f))
	{
		return 0.0f;
	}

	lo = mtl_rtexp_in(lo, MTL_RTEXP_MIN, 1.0f) ? lo : MTL_RTEXP_MIN;
	hi = mtl_rtexp_in(hi, 1.0f, MTL_RTEXP_MAX) ? hi : MTL_RTEXP_MAX;
	g = MTL_RTEXP_EXP2(amount * MTL_RTEXP_LOG2(want / mean));
	return (g < lo) ? lo : (g > hi) ? hi : g;
}

/*
 * The brightness dt seconds after it was cur, on its way to goal: in
 * stops, it moves at MTL_RTEXP_RATE while the exponential approach of
 * MTL_RTEXP_TAU would be faster, then by that approach. This is the exact
 * answer over dt, so cutting the time into more frames changes nothing.
 * From limit to limit (4 stops) it is within a twentieth of a stop after
 * two seconds. cur where the goal, or the time, is not a number or not
 * above 0; 1 where cur is not in the limits.
 */
static inline float
mtl_rtexp_step(float cur, float goal, float dt)
{
	const float knee = MTL_RTEXP_RATE * MTL_RTEXP_TAU;
	float d, a, fast;

	cur = mtl_rtexp_in(cur, MTL_RTEXP_MIN, MTL_RTEXP_MAX) ? cur : 1.0f;

	if (!mtl_rtexp_in(goal, MTL_RTEXP_MIN, MTL_RTEXP_MAX) || !mtl_rtexp_in(dt, 1e-6f, 1e6f))
	{
		return cur;
	}

	d = MTL_RTEXP_LOG2(cur / goal);
	a = (d < 0.0f) ? -d : d;

	if (a > knee)
	{
		fast = (a - knee) / MTL_RTEXP_RATE;
		fast = (fast < dt) ? fast : dt;
		a -= MTL_RTEXP_RATE * fast;
		dt -= fast;
	}

	a *= MTL_RTEXP_EXP2(-1.442695f * dt / MTL_RTEXP_TAU);
	return goal * MTL_RTEXP_EXP2((d < 0.0f) ? -a : a);
}

#endif
