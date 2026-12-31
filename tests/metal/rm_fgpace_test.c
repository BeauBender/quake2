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
 * The host test of the pace of frame generation (TASK416): the rule of
 * header/rm_fgpace.h over sequences of frame times. A frame that gets a
 * generated picture shows it first and its true picture half a frame
 * later; a frame after a cut, a pause or one long frame, and the first
 * one, shows its true picture at once.
 */

#include <math.h>
#include <stdio.h>

#include "../../src/client/refresh/metal/header/rm_fgpace.h"
#include "../../src/client/refresh/metal/header/rm_fgfit.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

#define NEAR(a, b) (fabs((a) - (b)) < 1e-9)

static rm_fg_pace_t p;
static double now;

/* a frame dt seconds after the last one, of work seconds on the GPU, on a display of 60 pictures a second */
static rm_fg_step_t
frame(double dt, double work, int cut)
{
	now += dt;
	return rm_fg_pace(&p, now, work, 1.0 / 60, cut);
}

int
main(void)
{
	rm_fg_step_t s;
	int i;

	/* the first frame has no picture before it; the second has one interval to go by */
	rm_fg_pace_reset(&p);
	now = 100;
	s = frame(0, 0.030, 0);
	CHECK(!s.generate && (s.half == 0));
	s = frame(0.033, 0.030, 0);
	CHECK(s.generate && NEAR(s.half, 0.0165));

	/* even: every frame gets one, half a frame ahead of its true picture */
	for (i = 0; i < 20; i++)
	{
		s = frame(0.033, 0.030, 0);
		CHECK(s.generate && NEAR(s.half, 0.0165));
	}

	/* falling frame times (the game gets faster): the half follows, one frame late at most, and is never longer than the last one */
	{
		double dt = 0.040, last = 1;

		rm_fg_pace_reset(&p);
		frame(0, 0.03, 0);

		for (i = 0; i < 12; i++, dt -= 0.001)
		{
			s = frame(dt, dt * 0.9, 0);
			CHECK(s.generate && (s.half <= last + 1e-12) && (s.half >= dt / 2 - 1e-12) && (s.half <= (dt + 0.001) / 2 + 1e-12));
			last = s.half;
		}
	}

	/* rising frame times (the game gets slower): the same, from below */
	{
		double dt = 0.028, last = 0;

		rm_fg_pace_reset(&p);
		frame(0, 0.03, 0);

		for (i = 0; i < 12; i++, dt += 0.001)
		{
			s = frame(dt, dt * 0.9, 0);
			CHECK(s.generate && (s.half >= last - 1e-12) && (s.half <= dt / 2 + 1e-12) && (s.half >= (dt - 0.001) / 2 - 1e-12));
			last = s.half;
		}
	}

	/* one long frame: it gets no generated picture, and the frames after it keep the pace of before it */
	rm_fg_pace_reset(&p);
	frame(0, 0.03, 0);

	for (i = 0; i < 6; i++)
	{
		s = frame(0.033, 0.030, 0);
	}

	s = frame(0.090, 0.085, 0);
	CHECK(!s.generate && (s.half == 0));
	s = frame(0.033, 0.030, 0);
	CHECK(s.generate && NEAR(s.half, 0.0165));
	s = frame(0.033, 0.030, 0);
	CHECK(s.generate && NEAR(s.half, 0.0165));

	/* a frame over the bound gets none even when every frame is that long: under 10 a second nothing is generated */
	rm_fg_pace_reset(&p);
	frame(0, 0.03, 0);

	for (i = 0; i < 8; i++)
	{
		s = frame(RM_FG_PACE_LONG + 0.005, 0.1, 0);
		CHECK(!s.generate);
	}

	/* a game that slows down for good (33 to 60 ms) generates again after two frames at the new pace */
	rm_fg_pace_reset(&p);
	frame(0, 0.03, 0);

	for (i = 0; i < 6; i++)
	{
		frame(0.033, 0.030, 0);
	}

	s = frame(0.070, 0.065, 0);
	CHECK(!s.generate);
	s = frame(0.070, 0.065, 0);
	CHECK(s.generate && NEAR(s.half, 0.035));

	/* a pause: the frame after it is a first frame again, and the pause is in no later half */
	for (i = 0; i < 6; i++)
	{
		frame(0.033, 0.030, 0);
	}

	s = frame(2.5, 0.030, 0);
	CHECK(!s.generate && (s.half == 0));
	s = frame(0.033, 0.030, 0);
	CHECK(s.generate && NEAR(s.half, 0.0165));

	/* a cut (a teleport, a new map): no generated picture for that frame, the pace is kept */
	s = frame(0.033, 0.030, 1);
	CHECK(!s.generate && (s.half == 0));
	s = frame(0.033, 0.030, 0);
	CHECK(s.generate && NEAR(s.half, 0.0165));

	/* a game that draws as fast as the display shows gets none: its GPU time fits one refresh */
	rm_fg_pace_reset(&p);
	frame(0, 0.012, 0);

	for (i = 0; i < 8; i++)
	{
		s = frame(0.0167, 0.012, 0);
		CHECK(!s.generate);
	}

	/* and while pictures are generated the display holds it at two refreshes a frame: the GPU time decides, not the interval */
	for (i = 0; i < 8; i++)
	{
		s = frame(0.0333, 0.030, 0);
	}

	CHECK(s.generate);

	for (i = 0; i < 3; i++)
	{
		s = frame(0.0333, 0.012, 0);
	}

	CHECK(!s.generate);

	/* an unknown GPU time (0) or display rate (0) refuses nothing */
	rm_fg_pace_reset(&p);
	now += 10;
	rm_fg_pace(&p, now, 0, 0, 0);
	now += 0.0167;
	s = rm_fg_pace(&p, now, 0, 0, 0);
	CHECK(s.generate && NEAR(s.half, 0.00835));

	/* time that runs backwards or stands still is a first frame */
	s = rm_fg_pace(&p, now, 0.03, 1.0 / 60, 0);
	CHECK(!s.generate);
	s = rm_fg_pace(&p, now - 1, 0.03, 1.0 / 60, 0);
	CHECK(!s.generate);

	/* the bound of the frame's own picture: none at 30 frames on a display of 60, a refresh and a half at 30 on one of 120 */
	CHECK(rm_fg_pace_hold(0.0165, 1.0 / 60) == 0);
	CHECK(rm_fg_pace_hold(0.0200, 1.0 / 60) == 0);
	CHECK(NEAR(rm_fg_pace_hold(0.0167, 1.0 / 120), 0.0167 - 0.5 / 120));
	CHECK(NEAR(rm_fg_pace_hold(0.0300, 1.0 / 60), 0.0300 - 0.5 / 60));
	CHECK(rm_fg_pace_hold(0.0165, 0) == 0);
	CHECK(rm_fg_pace_hold(0, 1.0 / 60) == 0);

	/*
	 * the sizes (header/rm_fgfit.h): the interpolator's depth and motion are never larger than its picture. A frame of
	 * 5120x2880 has a picture of 2560x1440; depth and motion of the frame's size (no scaler) and of 3840x2160 (a
	 * scaler at 0.75) are brought to it, those of 2560x1440 (0.5) and 1844x1037 (0.36) go in as they are
	 */
	{
		static const struct { int fw, fh, iw, ih, gw, gh, fits; } z[] = {
			{ 5120, 2880, 5120, 2880, 2560, 1440, 0 }, { 5120, 2880, 3840, 2160, 2560, 1440, 0 },
			{ 5120, 2880, 2560, 1440, 2560, 1440, 1 }, { 5120, 2880, 1844, 1037, 1844, 1037, 1 },
			{ 5120, 2880, 2561, 1440, 2560, 1440, 0 }, { 5120, 2880, 2560, 1441, 2560, 1440, 0 },
			{ 1279, 719, 1279, 719, 640, 360, 0 }, { 1279, 719, 640, 360, 640, 360, 1 }, { 2, 2, 1, 1, 1, 1, 1 },
		};
		unsigned i;

		for (i = 0; i < sizeof(z) / sizeof(z[0]); i++)
		{
			int pw, ph, gw, gh;

			rm_fg_picture(z[i].fw, z[i].fh, &pw, &ph);
			rm_fg_input(z[i].iw, z[i].ih, pw, ph, &gw, &gh);
			CHECK(rm_fg_fits(z[i].iw, z[i].ih, pw, ph) == z[i].fits);
			CHECK((gw == z[i].gw) && (gh == z[i].gh));
			CHECK((gw <= pw) && (gh <= ph));
		}
	}

	/* the block a target pixel covers: whole twos at 2x, the two it touches at 1.5x, every source pixel in a block, none past the last */
	{
		static const struct { int src, dst; } z[] = { { 5120, 2560 }, { 3840, 2560 }, { 1279, 640 }, { 9, 2 }, { 7, 7 }, { 100, 3 } };
		unsigned i;

		for (i = 0; i < sizeof(z) / sizeof(z[0]); i++)
		{
			const float ratio = (float)z[i].src / (float)z[i].dst;
			int q, next = 0, ok = 1, gaps = 0;

			for (q = 0; q < z[i].dst; q++)
			{
				int a, b;

				rm_fg_fit_block(q, ratio, z[i].src - 1, RM_FG_FIT_SPAN, &a, &b);
				ok = ok && (a <= b) && (b < z[i].src) && (b - a <= RM_FG_FIT_SPAN);
				gaps += (a > next);
				next = b + 1;
			}

			CHECK(ok);
			/* a ratio above the span + 1 leaves pixels out, by design; below it none */
			CHECK((gaps == 0) || (ratio > RM_FG_FIT_SPAN + 1));
			CHECK((next == z[i].src) || (ratio > RM_FG_FIT_SPAN + 1));
		}
	}

	{
		int a, b;

		rm_fg_fit_block(5, 2.0f, 99, RM_FG_FIT_SPAN, &a, &b);
		CHECK((a == 10) && (b == 11));
		rm_fg_fit_block(1, 1.5f, 99, RM_FG_FIT_SPAN, &a, &b);
		CHECK((a == 1) && (b == 2));
		rm_fg_fit_block(2, 1.5f, 99, RM_FG_FIT_SPAN, &a, &b);
		CHECK((a == 3) && (b == 4));
		rm_fg_fit_block(5, 2.0f, 99, 0, &a, &b);
		CHECK((a == 10) && (b == 10));
	}

	printf("rm_fgpace_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
