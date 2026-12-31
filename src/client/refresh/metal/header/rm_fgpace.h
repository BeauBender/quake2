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
 * The pace of frame generation (TASK416, r_metalfx_interp): which frames
 * get a generated picture, and how long after it the frame's true picture
 * is shown. Pure: no Metal, no engine, no clock of its own; the back end
 * (rmb_framegen.m) gives the times. tests/metal/rm_fgpace_test.c walks it.
 *
 * A frame that gets a generated picture shows that one first, the
 * picture between the frame before and this one, and its true picture
 * `half` seconds later: half of what the frames lately took, so the
 * pictures on the display are even when the frames are. The frame time
 * is the median of the last three intervals, which one long frame does
 * not move and which follows a game that gets faster or slower one frame
 * late.
 *
 * No generated picture, and the true one at once:
 *   - for the first frame, and the first after a pause (RM_FG_PACE_PAUSE)
 *     or after a time that did not go forward: there is no pace yet;
 *   - at a cut (the caller says so: a teleport, a new map, a view that was
 *     not drawn before): the two pictures have nothing between them;
 *   - for a frame longer than RM_FG_PACE_LONG, or half as long again as
 *     the frames lately: a picture between two that far apart comes too
 *     late to be the middle of anything;
 *   - while the GPU's own time for a frame (the median of the last three
 *     that are known) fits into one refresh of the display with a tenth
 *     to spare: the game then fills the display by itself, and a second
 *     picture for each frame would halve what it draws. The interval
 *     cannot say that, since the display holds a generating game at two
 *     refreshes a frame.
 *
 * rm_fg_pace_hold: what the present of the frame's own picture waits for.
 *
 * =======================================================================
 */

#ifndef RM_FGPACE_H
#define RM_FGPACE_H

#define RM_FG_PACE_KEEP 3
#define RM_FG_PACE_LONG 0.100    /* seconds: under 10 frames a second nothing is generated */
#define RM_FG_PACE_PAUSE 0.250   /* seconds: a longer gap is a pause, and the pace of before it is forgotten */

typedef struct
{
	int have;                       /* a frame was seen: last is its time */
	double last;
	double dt[RM_FG_PACE_KEEP];     /* the last intervals, newest first */
	int n;
	double work[RM_FG_PACE_KEEP];   /* the last known GPU times, newest first */
	int nwork;
} rm_fg_pace_t;

typedef struct
{
	int generate;   /* this frame shows a generated picture first */
	double half;    /* and its true picture this many seconds after it; 0 without one */
} rm_fg_step_t;

static inline void
rm_fg_pace_reset(rm_fg_pace_t *p)
{
	p->have = 0;
	p->last = 0;
	p->n = 0;
	p->nwork = 0;
}

static inline void
rm_fg_pace_push(double *v, int *n, double x)
{
	int i;

	for (i = RM_FG_PACE_KEEP - 1; i > 0; i--)
	{
		v[i] = v[i - 1];
	}

	v[0] = x;

	if (*n < RM_FG_PACE_KEEP)
	{
		(*n)++;
	}
}

/* of one value itself, of two the smaller, of three the middle one; 0 of none */
static inline double
rm_fg_pace_mid(const double *v, int n)
{
	if (n <= 0)
	{
		return 0;
	}

	if (n == 1)
	{
		return v[0];
	}

	if (n == 2)
	{
		return (v[0] < v[1]) ? v[0] : v[1];
	}

	if (v[0] < v[1])
	{
		return (v[1] < v[2]) ? v[1] : ((v[0] < v[2]) ? v[2] : v[0]);
	}

	return (v[0] < v[2]) ? v[0] : ((v[1] < v[2]) ? v[2] : v[1]);
}

/*
 * The frame that is ready at now (seconds, any steady clock): work is
 * the GPU's time for a frame as last known (0: not known), refresh the
 * display's seconds a picture (0: not known), cut nonzero at a cut.
 */
static inline rm_fg_step_t
rm_fg_pace(rm_fg_pace_t *p, double now, double work, double refresh, int cut)
{
	rm_fg_step_t none = { 0, 0 }, s;
	double d, mid, w;

	if (work > 0)
	{
		rm_fg_pace_push(p->work, &p->nwork, work);
	}

	if (!p->have || !(now > p->last) || (now - p->last > RM_FG_PACE_PAUSE))
	{
		p->have = 1;
		p->last = now;
		p->n = 0;
		return none;
	}

	d = now - p->last;
	p->last = now;
	rm_fg_pace_push(p->dt, &p->n, d);
	mid = rm_fg_pace_mid(p->dt, p->n);
	w = rm_fg_pace_mid(p->work, p->nwork);

	if (cut || (d > RM_FG_PACE_LONG) || (d > 1.5 * mid) || ((refresh > 0) && (w > 0) && (w < 0.9 * refresh)))
	{
		return none;
	}

	s.generate = 1;
	s.half = mid / 2;
	return s;
}

/*
 * How long the generated picture is shown at least before the frame's own
 * takes its place, for a present that waits for that: 0 for none, the
 * frame's own picture at the next refresh after it. That is the pace where
 * half a frame is no more than a refresh and a half (30 frames a second on
 * a display of 60), and all that can be done where the display's rate is
 * not known. On a faster display (half of 16.7 ms at 120 a second) it is
 * the half frame less half a refresh: the display shows a picture for
 * whole refreshes, and a bound just under two of them is two.
 */
static inline double
rm_fg_pace_hold(double half, double refresh)
{
	if (!(refresh > 0) || !(half > 1.5 * refresh))
	{
		return 0;
	}

	return half - 0.5 * refresh;
}

#endif /* RM_FGPACE_H */
