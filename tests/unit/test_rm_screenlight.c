/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * The light that the game's screens give the room before them (TASK455),
 * the pure part, rm_screenlight.c: how bright a display is, where the lights
 * of a pane are, what they reach by the trace's own rule
 * (common/mtl_rtdir_math.h), and how the light of a chain changes.
 * tests/check-ref-metal.sh builds this alone for its mutants.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_detail.h"
#include "../../src/client/refresh/metal/header/rm_screenlight.h"

#define T_EMBLEM "textures/e1u1/comp3_3.wal"      /* 64 x 64, its glass from (2, 8) up to (62, 55) */
#define T_TERMINAL "textures/e1u1/comp3_1.wal"    /* 64 x 64, its glass from (0, 3) up to (64, 37) */
#define T_MAP "textures/e1u1/basemap.wal"         /* 256 x 128, its glass from (2, 5) up to (190, 122) */

/* a palette: 0 black, 1 the brown of a console, 2 the glare in a tube, 3 a text's orange, 4 a sign's red, 5 white */
static const unsigned char t_pal[6][4] = {
	{ 0, 0, 0, 255 }, { 90, 60, 30, 255 }, { 31, 27, 19, 255 }, { 87, 40, 8, 255 }, { 128, 20, 8, 255 }, { 255, 255, 255, 255 }
};
static unsigned char t_pic[256 * 128];

static void
t_picture(int w, int h, unsigned char c)
{
	memset(t_pic, c, (size_t)w * (size_t)h);
}

/* a display's light is its own colour and how much of the glass it covers; the frame, dark glass and the glare in it give none */
TEST(rm_screenlight_glow_is_the_displays)
{
	const int row = rm_screen_row(T_TERMINAL);
	float c[3], half[3];
	int x, y;

	T_REQUIRE(row >= 0);

	/* white round the glass, black in it: nothing */
	t_picture(64, 64, 5);

	for (y = 3; y < 37; y++)
	{
		memset(&t_pic[y * 64], 0, 64);
	}

	T_CHECK(!rm_screenlight_glow(row, t_pic, (const unsigned *)t_pal, c));
	T_CHECK((c[0] == 0.0f) && (c[1] == 0.0f) && (c[2] == 0.0f));

	/* the glare alone: nothing */
	for (y = 3; y < 37; y++)
	{
		memset(&t_pic[y * 64], 2, 64);
	}

	T_CHECK(!rm_screenlight_glow(row, t_pic, (const unsigned *)t_pal, c));

	/* all of it text, then every other column: half the light in the same colour */
	for (y = 3; y < 37; y++)
	{
		memset(&t_pic[y * 64], 3, 64);
	}

	T_CHECK(rm_screenlight_glow(row, t_pic, (const unsigned *)t_pal, c));
	T_CHECK((c[0] > 2.0f * c[1]) && (c[1] > 2.0f * c[2]) && (c[0] <= 1.0f));

	for (y = 3; y < 37; y++)
	{
		for (x = 0; x < 64; x += 2)
		{
			t_pic[y * 64 + x] = 0;
		}
	}

	T_CHECK(rm_screenlight_glow(row, t_pic, (const unsigned *)t_pal, half));
	T_CHECK((fabsf(2.0f * half[0] - c[0]) < 1e-4f) && (fabsf(2.0f * half[1] - c[1]) < 1e-4f));

	/* no screen, no picture */
	T_CHECK(!rm_screenlight_glow(-1, t_pic, (const unsigned *)t_pal, c) && (c[0] == 0.0f));
	T_CHECK(!rm_screenlight_glow(rm_screen_count(), t_pic, (const unsigned *)t_pal, c));
	T_CHECK(!rm_screenlight_glow(row, NULL, (const unsigned *)t_pal, c));
}

/* the wall y = 0 whose front looks along -y, w units wide and h high from (0, 0, 0): its picture's s runs along x and t down from the top */
static float t_pts[RM_RTDIR_EMIT_MAXPTS + 1][3];
static float t_vecs[2][4];
static rm_rtdir_light_t t_l[RM_SCREENLIGHT_MAX];

static rm_rtdir_face_t
t_wall(float w, float h)
{
	const float p[4][3] = { { 0, 0, 0 }, { 0, 0, h }, { w, 0, h }, { w, 0, 0 } };
	const float v[2][4] = { { 1, 0, 0, 0 }, { 0, 0, -1, h } };
	rm_rtdir_face_t f;

	memcpy(t_pts, p, sizeof(p));
	memcpy(t_vecs, v, sizeof(v));
	memset(&f, 0, sizeof(f));
	f.pts = t_pts[0];
	f.stride = 3;
	f.n = 4;
	f.normal[1] = -1.0f;
	return f;
}

/* what the n lights give the point p of the unit normal nn before their style, 1 a full lightmap's, by the trace's rule */
static float
t_lit(long n, float px, float py, float pz, float nx, float ny, float nz)
{
	float sum = 0.0f;
	long i;

	for (i = 0; i < n; i++)
	{
		const float x = t_l[i].pos[0] - px, y = t_l[i].pos[1] - py, z = t_l[i].pos[2] - pz, d = sqrtf(x * x + y * y + z * z);

		if (mtl_rtdir_reach(t_l[i].pos[3], d, t_l[i].spot[3]))
		{
			sum += t_l[i].color[0] * MTL_RTDIR_UNIT * mtl_rtdir_contrib(t_l[i].pos[3], d, (nx * x + ny * y + nz * z) / d,
					-(x * t_l[i].spot[0] + y * t_l[i].spot[1] + z * t_l[i].spot[2]) / d, t_l[i].spot[3]);
		}
	}

	return sum;
}

/* every light stands before the glass of its pane, in its style, with a colour of no hue of its own */
TEST(rm_screenlight_lights_stand_before_the_glass)
{
	const int row = rm_screen_row(T_EMBLEM);
	const rm_rtdir_face_t f = t_wall(64, 64);
	const long n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 77, t_l, RM_SCREENLIGHT_MAX);
	float across = 0.0f, up = 0.0f;
	long i;

	T_CHECK((n >= 2) && (n <= 8));

	for (i = 0; i < n; i++)
	{
		across += t_l[i].pos[0] / (float)n;
		up += t_l[i].pos[2] / (float)n;
		T_CHECK((t_l[i].pos[0] > 2.0f) && (t_l[i].pos[0] < 62.0f));
		T_CHECK((t_l[i].pos[1] < -3.0f) && (t_l[i].pos[1] > -16.0f));
		T_CHECK((t_l[i].pos[2] > 64.0f - 55.0f) && (t_l[i].pos[2] < 64.0f - 8.0f));
		T_EQ_FLT(t_l[i].color[3], 77.0f);
		T_CHECK((t_l[i].color[0] > 0.0f) && (t_l[i].color[0] == t_l[i].color[1]) && (t_l[i].color[1] == t_l[i].color[2]));
		T_EQ_FLT(t_l[i].spot[3], MTL_RTDIR_NOSPOT);
	}

	/* and their middle is the glass's, not the picture's */
	T_CHECK((fabsf(across - 32.0f) < 0.01f) && (fabsf(up - (64.0f - 31.5f)) < 0.01f));
}

/*
 * What they reach, for a terminal whose foot is 40 units over the floor: its
 * own frame, the floor right before it and a man there, each with some light
 * and none with much, for a display whose mean light is an eighth; nothing
 * behind the wall, and nothing of it in the rest of the room.
 */
TEST(rm_screenlight_reaches_the_frame_the_floor_and_a_man_and_no_further)
{
	const int row = rm_screen_row(T_TERMINAL);
	const rm_rtdir_face_t f = t_wall(64, 64);
	const long n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX);
	const float frame = t_lit(n, 32, 0, 22, 0, -1, 0) / 8.0f;      /* five units under the glass */
	const float floor = t_lit(n, 32, -40, -40, 0, 0, 1) / 8.0f;
	const float man = t_lit(n, 32, -48, 40, 0, 1, 0) / 8.0f;       /* the front of one who looks at it */

	T_REQUIRE(n > 0);
	T_CHECK((frame > 0.2f) && (frame < 0.6f));
	T_CHECK((floor > 0.03f) && (floor < 0.3f));
	T_CHECK((man > 0.1f) && (man < 0.5f));
	T_CHECK(floor < frame);                                    /* brightest where it is nearest */
	T_EQ_FLT(t_lit(n, 32, -48, 40, 0, -1, 0), 0.0f);           /* not his back */
	T_EQ_FLT(t_lit(n, 32, 4, 40, 0, 1, 0), 0.0f);              /* nor the next room's side of the wall */
	T_EQ_FLT(t_lit(n, 32, -40, -100, 0, 0, 1), 0.0f);          /* the floor of a hall */
	T_EQ_FLT(t_lit(n, 32, -130, 40, 0, 1, 0), 0.0f);           /* the wall across the room */
	T_EQ_FLT(t_lit(n, 200, -40, -40, 0, 0, 1), 0.0f);          /* and the floor down the corridor */
}

/* a large pane is no lamp: its frame and a man before it get more than a small one's, but not in the measure of its area */
TEST(rm_screenlight_a_large_pane_is_no_lamp)
{
	rm_rtdir_face_t f = t_wall(64, 64);
	long n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, rm_screen_row(T_TERMINAL), 1, t_l, RM_SCREENLIGHT_MAX);
	const float small = t_lit(n, 32, -48, 44, 0, 1, 0);
	float large;

	f = t_wall(192, 128);
	n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, rm_screen_row(T_MAP), 1, t_l, RM_SCREENLIGHT_MAX);
	large = t_lit(n, 96, -48, 64, 0, 1, 0);
	T_CHECK(n <= 2 * 3 * 3);
	T_CHECK(small > 0.0f);
	T_CHECK((large > small) && (large < 2.5f * small));
}

/* the picture repeats, and each pane has its lights; what is not on the face has none */
TEST(rm_screenlight_follows_the_picture_on_the_face)
{
	const int row = rm_screen_row(T_EMBLEM);
	rm_rtdir_face_t f = t_wall(64, 64);
	const long one = rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX);
	const float lit = t_lit(one, 32, -48, 32, 0, 1, 0);
	long n, i;

	T_REQUIRE(one > 0);

	/* three in a row, and the picture moved by whole widths, back and forth */
	f = t_wall(192, 64);
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 3 * one);
	f = t_wall(64, 64);
	t_vecs[0][3] = -640.0f;
	t_vecs[1][3] += 1280.0f;
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), one);

	/* drawn at half the size: four on the wall */
	f = t_wall(64, 64);
	t_vecs[0][0] = 2.0f;
	t_vecs[1][2] = -2.0f;
	t_vecs[1][3] = 128.0f;
	n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX);
	T_CHECK((n >= 8) && !(n % 4));

	/* the left half of the wall: the pane's left half, less light, and no light beside it */
	f = t_wall(32, 64);
	n = rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX);
	T_CHECK(n > 0);
	T_CHECK(t_lit(n, 16, -48, 32, 0, 1, 0) < 0.75f * lit);

	for (i = 0; i < n; i++)
	{
		T_CHECK((t_l[i].pos[0] > 2.0f) && (t_l[i].pos[0] < 32.0f));
	}

	/* the lower strip, under the glass: a frame alone */
	f = t_wall(64, 8);
	t_vecs[1][3] = 64.0f;
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
}

/* a map from a server can hold anything: no light, and nothing written past cap */
TEST(rm_screenlight_face_of_any_map)
{
	static const float bad[] = { NAN, INFINITY, -INFINITY, 1.0e30f, 0.0f };
	const int row = rm_screen_row(T_EMBLEM);
	rm_rtdir_face_t f = t_wall(64, 64);
	size_t i;
	long n;
	int k;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		f = t_wall(64, 64);
		t_vecs[0][0] = bad[i];
		T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
	}

	for (i = 0; i < 4; i++)
	{
		f = t_wall(64, 64);
		t_vecs[1][3] = bad[i];
		T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
		f = t_wall(64, 64);
		t_pts[2][0] = bad[i];
		T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
	}

	/* a picture that repeats a thousand times across a wall */
	f = t_wall(64000, 64);
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);

	/* the most points a face can have, more, too few, and a wall without an area */
	f = t_wall(64, 64);

	for (k = 0; k <= RM_RTDIR_EMIT_MAXPTS; k++)
	{
		t_pts[k][0] = 32.0f - 32.0f * cosf((float)k * 6.2831853f / RM_RTDIR_EMIT_MAXPTS);
		t_pts[k][1] = 0.0f;
		t_pts[k][2] = 32.0f + 32.0f * sinf((float)k * 6.2831853f / RM_RTDIR_EMIT_MAXPTS);
	}

	f.n = RM_RTDIR_EMIT_MAXPTS;
	T_CHECK(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX) > 0);
	f.n = RM_RTDIR_EMIT_MAXPTS + 1;
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
	f = t_wall(64, 64);
	f.n = 2;
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
	f = t_wall(64, 0);
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, RM_SCREENLIGHT_MAX), 0);
	f = t_wall(64, 64);
	T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, -1, 1, t_l, RM_SCREENLIGHT_MAX), 0);

	/* room for some, for one and for none */
	f = t_wall(192, 64);

	for (n = 3; n >= 0; n--)
	{
		memset(t_l, 0x55, sizeof(t_l));
		T_EQ_INT(rm_screenlight_face(&f, (const float (*)[4])t_vecs, row, 1, t_l, n), n);
		T_EQ_MEM(&t_l[n], &t_l[n + 1], sizeof(t_l[0]));
	}
}

/* a screen's style is one that nothing of the map has: a server's light switched on and off moves no screen, and a screen no light */
TEST(rm_screenlight_style_is_no_lights)
{
	static rm_rtdir_light_t l[RM_RTL_STYLES];
	int i, s;

	memset(l, 0, sizeof(l));
	l[0].color[3] = 255.0f;
	l[1].color[3] = 254.0f;
	l[2].color[3] = 32.0f;
	s = rm_screenlight_style(l, 3, RM_RTL_STYLES);
	T_EQ_INT(s, 253);
	T_EQ_INT(rm_screenlight_style(l, 3, s), 252);
	T_EQ_INT(rm_screenlight_style(l, 3, 33), 31);
	T_EQ_INT(rm_screenlight_style(NULL, 0, RM_RTL_STYLES + 9), RM_RTL_STYLES - 1);

	/* style 0 is every other light's, and a map can have them all */
	T_EQ_INT(rm_screenlight_style(l, 3, 1), -1);

	for (i = 0; i < RM_RTL_STYLES; i++)
	{
		l[i].color[3] = (float)i;
	}

	T_EQ_INT(rm_screenlight_style(l, RM_RTL_STYLES, RM_RTL_STYLES), -1);
}

/* a screen that stands still has one light; a sign that blinks fades into its next picture, and no frame of the game jumps */
TEST(rm_screenlight_mix_follows_the_picture_and_never_jumps)
{
	static const float still[1][3] = { { 0.3f, 0.2f, 0.1f } }, sign[2][3] = { { 0.4f, 0.1f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
	float c[3], was = -1.0f;
	int i;

	for (i = 0; i < 100; i++)
	{
		rm_screenlight_mix(still, 1, (float)i * 0.37f, c);
		T_CHECK((fabsf(c[0] - 0.3f) < 1e-6f) && (fabsf(c[1] - 0.2f) < 1e-6f) && (fabsf(c[2] - 0.1f) < 1e-6f));
	}

	/* at the end of each half second the light is its picture's: lit from 0, dark from 0.5, lit from 1 */
	rm_screenlight_mix(sign, 2, 10.49f, c);
	T_CHECK(fabsf(c[0] - 0.4f) < 1e-3f);
	rm_screenlight_mix(sign, 2, 10.99f, c);
	T_CHECK(fabsf(c[0]) < 1e-3f);

	for (i = 0; i < 240; i++)
	{
		rm_screenlight_mix(sign, 2, 20.0f + (float)i / 60.0f, c);
		T_CHECK((c[0] >= 0.0f) && (c[0] <= 0.400001f) && (c[2] == 0.0f));
		T_CHECK((was < 0.0f) || (fabsf(c[0] - was) < 0.25f * 0.4f));
		was = c[0];
	}

	/* any time, and no picture */
	rm_screenlight_mix(sign, 2, -5.0f, c);
	T_CHECK(fabsf(c[0] - 0.4f) < 1e-6f);
	rm_screenlight_mix(sign, 2, NAN, c);
	T_CHECK(isfinite(c[0]));
	rm_screenlight_mix(sign, 2, 1.0e30f, c);
	T_CHECK(isfinite(c[0]));
	rm_screenlight_mix(sign, 0, 1.0f, c);
	T_CHECK((c[0] == 0.0f) && (c[1] == 0.0f) && (c[2] == 0.0f));
}
