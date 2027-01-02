/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * TASK427: the pure part of the Metal renderer's shot marks,
 * src/client/refresh/metal/rm_marks.c: the arguments of r_mark, the face
 * that takes a mark, the mark cut to its face, the ring with the oldest
 * fading first, a frame's vertices and the picture.
 *
 * =======================================================================
 */

#include <float.h>
#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_marks.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_marks_math.h"
#include "../../src/client/refresh/metal/common/mtl_detail_math.h"
#include "../../src/client/refresh/metal/common/mtl_gbuf_math.h"   /* TASK449: a screen's glass */

static rm_marks_t ring;
static rm_mark_vert_t verts[RM_MARK_MAX * RM_MARK_VERTS];
static unsigned char pic[2][RM_MARK_TEX_W * RM_MARK_TEX_H * 4];

/* a square face of side 100 on the floor, its corner at the origin, facing up */
static const float floor_face[4][3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 100, 0 }, { 0, 100, 0 } };
static const float up[3] = { 0, 0, 1 };

static rm_mark_hit_t
t_hit(int kind, float x, float y, float z)
{
	rm_mark_hit_t h;

	memset(&h, 0, sizeof(h));
	h.origin[0] = x;
	h.origin[1] = y;
	h.origin[2] = z;
	h.normal[2] = 1.0f;
	h.scale = 1.0f;
	h.kind = kind;
	return h;
}

static int
t_parse(const char *a0, const char *a1, const char *a2, const char *a3, const char *a4, const char *a5,
		const char *a6, const char *a7, rm_mark_hit_t *h)
{
	const char *argv[RM_MARK_ARGS] = { a0, a1, a2, a3, a4, a5, a6, a7 };

	return rm_mark_parse(RM_MARK_ARGS, argv, h);
}

TEST(rm_marks_parse_takes_a_hit)
{
	rm_mark_hit_t h;

	T_REQUIRE(t_parse("3", "10.5", "-20", "30", "0", "0", "2", "0.5", &h));
	T_CHECK(h.kind == RM_MARK_RAIL);
	T_CHECK(h.origin[0] == 10.5f && h.origin[1] == -20.0f && h.origin[2] == 30.0f);
	T_CHECK(h.normal[0] == 0.0f && h.normal[1] == 0.0f && fabsf(h.normal[2] - 1.0f) < 1e-6f);
	T_CHECK(h.scale == 0.5f);

	/* the size is held to its range */
	T_REQUIRE(t_parse("0", "0", "0", "0", "1", "0", "0", "900", &h));
	T_CHECK(h.scale == RM_MARK_MAX_SCALE);
	T_REQUIRE(t_parse("0", "0", "0", "0", "1", "0", "0", "-3", &h));
	T_CHECK(h.scale == RM_MARK_MIN_SCALE);
}

/* TASK436: the way the shot flew may follow; one that is no direction is no way, and the hit stays */
TEST(rm_marks_parse_takes_the_way)
{
	const char *argv[RM_MARK_ARGS_WAY] = { "0", "1", "2", "3", "0", "0", "1", "1", "0.9", "0", "-1.2" };
	rm_mark_hit_t h;

	T_REQUIRE(rm_mark_parse(RM_MARK_ARGS_WAY, argv, &h));
	T_CHECK(fabsf(h.way[0] - 0.6f) < 1e-6f && h.way[1] == 0.0f && fabsf(h.way[2] + 0.8f) < 1e-6f && h.origin[2] == 3.0f);
	T_REQUIRE(rm_mark_parse(RM_MARK_ARGS, argv, &h));
	T_CHECK(h.way[0] == 0.0f && h.way[1] == 0.0f && h.way[2] == 0.0f);
	argv[8] = "0.1";
	argv[10] = "0";
	T_REQUIRE(rm_mark_parse(RM_MARK_ARGS_WAY, argv, &h));
	T_CHECK(h.way[0] == 0.0f && h.way[2] == 0.0f);
	argv[9] = "nan";
	T_CHECK(!rm_mark_parse(RM_MARK_ARGS_WAY, argv, &h) && !rm_mark_parse(RM_MARK_ARGS_WAY - 1, argv, &h));
	T_CHECK(!rm_mark_parse(RM_MARK_ARGS + 1, argv, &h));
}

TEST(rm_marks_parse_refuses_what_is_no_hit)
{
	rm_mark_hit_t h, was;
	const char *seven[7] = { "0", "0", "0", "0", "0", "0", "1" };
	const char *nine[9] = { "0", "0", "0", "0", "0", "0", "1", "1", "1" };
	int i;

	memset(&h, 0x5a, sizeof(h));
	was = h;
	T_CHECK(!rm_mark_parse(7, seven, &h));
	T_CHECK(!rm_mark_parse(9, nine, &h));
	T_CHECK(!rm_mark_parse(RM_MARK_ARGS, NULL, &h));
	T_CHECK(!t_parse("6", "0", "0", "0", "0", "0", "1", "1", &h));       /* no such kind */
	T_CHECK(!t_parse("-1", "0", "0", "0", "0", "0", "1", "1", &h));
	T_CHECK(!t_parse("1e30", "0", "0", "0", "0", "0", "1", "1", &h));
	T_CHECK(!t_parse("0", "nan", "0", "0", "0", "0", "1", "1", &h));
	T_CHECK(!t_parse("0", "0", "inf", "0", "0", "0", "1", "1", &h));
	T_CHECK(!t_parse("0", "0", "0", "1e999", "0", "0", "1", "1", &h));
	T_CHECK(!t_parse("0", "0", "0", "70000", "0", "0", "1", "1", &h));   /* outside any map */
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "0", "1", &h));       /* no normal */
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "9", "1", &h));
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "1", "nan", &h));
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "1", "", &h));
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "1x", "1", &h));      /* not one number */
	T_CHECK(!t_parse("0", "0", "0", "0", "0", "0", "1", NULL, &h));
	T_CHECK(!memcmp(&h, &was, sizeof(h)));

	for (i = 0; i < RM_MARK_KINDS; i++)
	{
		T_CHECK(rm_mark_radius(i) > 0.0f);
	}

	T_CHECK(rm_mark_radius(-1) == 0.0f && rm_mark_radius(RM_MARK_KINDS) == 0.0f);
}

TEST(rm_marks_face_of_the_hit_alone)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_BULLET, 50, 50, 0.5f);
	const float wall[3] = { 1, 0, 0 }, down[3] = { 0, 0, -1 }, slope[3] = { 0.5f, 0, 0.8660254f };

	T_CHECK(rm_mark_face_ok(&h, up, 0.0f));
	T_CHECK(!rm_mark_face_ok(&h, wall, 50.0f));     /* round the corner */
	T_CHECK(!rm_mark_face_ok(&h, down, -0.5f));     /* the other side of a thin wall */
	T_CHECK(!rm_mark_face_ok(&h, slope, 43.0f));    /* 30 degrees off */
	T_CHECK(!rm_mark_face_ok(&h, up, -8.0f));       /* a step below */
	T_CHECK(!rm_mark_face_ok(&h, up, 8.0f));
}

/* 1 when p lies in the floor face and in the hit's square, a little room given */
static int
t_inside(const rm_mark_hit_t *h, float angle, const float *p)
{
	float r[3], u[3], d[3], s, t;
	const float rad = rm_mark_radius(h->kind) * h->scale, eps = 0.01f;

	rm_mark_basis(h->normal, angle, r, u);
	d[0] = p[0] - h->origin[0];
	d[1] = p[1] - h->origin[1];
	d[2] = p[2] - h->origin[2];
	s = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
	t = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];

	return (p[0] >= -eps) && (p[0] <= 100.0f + eps) && (p[1] >= -eps) && (p[1] <= 100.0f + eps) &&
		(fabsf(s) <= rad + eps) && (fabsf(t) <= rad + eps);
}

TEST(rm_marks_clip_whole_on_a_face)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_BULLET, 50, 50, 0);
	rm_mark_t m;
	float r[3], u[3];
	int i;

	memset(&m, 0, sizeof(m));
	T_CHECK(rm_mark_clip(&h, 0.7f, &floor_face[0][0], 3, 4, up, &m, 1) == 6);
	T_REQUIRE(m.nv == 6);

	for (i = 0; i < m.nv; i++)
	{
		T_CHECK(t_inside(&h, 0.7f, m.xyz[i]));
		T_CHECK(fabsf(m.xyz[i][2] - RM_MARK_LIFT) < 1e-5f);
		/* a bullet's tiles are the first row, of the upper half */
		T_CHECK(m.uv[i][0] >= 0.0f && m.uv[i][0] <= 1.0f && m.uv[i][1] >= 0.0f && m.uv[i][1] <= 0.125f);
	}

	rm_mark_basis(up, 0.7f, r, u);
	T_CHECK(fabsf(r[0] * u[0] + r[1] * u[1] + r[2] * u[2]) < 1e-5f);
	T_CHECK(fabsf(r[2]) < 1e-5f && fabsf(u[2]) < 1e-5f);
	T_CHECK(fabsf(r[0] * r[0] + r[1] * r[1] - 1.0f) < 1e-5f);
}

/* every kind, at every place along and over the face's edges and corners, turned every way: nothing hangs over */
TEST(rm_marks_clip_never_over_an_edge)
{
	int kind, ix, iy, ia, i, cut = 0, whole = 0, none = 0;

	for (kind = 0; kind < RM_MARK_KINDS; kind++)
	{
		for (ix = -6; ix <= 106; ix += 4)
		{
			for (iy = -6; iy <= 106; iy += 7)
			{
				for (ia = 0; ia < 8; ia++)
				{
					const rm_mark_hit_t h = t_hit(kind, (float)ix + 0.3f, (float)iy + 0.1f, 0.2f);
					const float angle = (float)ia * 0.41f;
					rm_mark_t m;
					int n;

					memset(&m, 0, sizeof(m));
					n = rm_mark_clip(&h, angle, &floor_face[0][0], 3, 4, up, &m, 1);
					T_REQUIRE(n == m.nv && n >= 0 && n <= RM_MARK_VERTS && (n % 3) == 0);

					for (i = 0; i < n; i++)
					{
						if (!t_inside(&h, angle, m.xyz[i]))
						{
							t_fail(__FILE__, __LINE__, "kind %d at %d %d angle %d: vertex %d at %g %g is outside", kind,
									ix, iy, ia, i, (double)m.xyz[i][0], (double)m.xyz[i][1]);
							return;
						}
					}

					none += (n == 0);
					whole += (n == 6);
					cut += (n > 0 && n != 6);
				}
			}
		}
	}

	/* the walk met all three: a mark off the face, one whole on it, one cut by an edge */
	T_CHECK(none > 0 && whole > 0 && cut > 0);
}

/* the area of the triangles of a mark's entries */
static double
t_area(const rm_mark_t *m, int parts)
{
	double sum = 0.0;
	int i, j;

	for (i = 0; i < parts; i++)
	{
		for (j = 0; j + 2 < m[i].nv; j += 3)
		{
			const double ax = (double)m[i].xyz[j + 1][0] - (double)m[i].xyz[j][0];
			const double ay = (double)m[i].xyz[j + 1][1] - (double)m[i].xyz[j][1];
			const double bx = (double)m[i].xyz[j + 2][0] - (double)m[i].xyz[j][0];
			const double by = (double)m[i].xyz[j + 2][1] - (double)m[i].xyz[j][1];

			sum += 0.5 * fabs(ax * by - ay * bx);
		}
	}

	return sum;
}

/* a blast on a floor of small faces: 16 and 32 are squares of that side, 64 and 80 are laid as bricks, each row half a face
   aside, so that each long side has the corner of two neighbours in its middle. Wherever it is and however it is turned,
   every face under the mark has its part: the areas add up to the square's */
TEST(rm_marks_blast_over_small_faces_is_whole)
{
	static const int sides[] = { 16, 32, 64, 80 };
	int s, kind, ix, iy, ia, most = 0;

	for (s = 0; s < 4; s++)
	{
		const float a = (float)sides[s];
		const int brick = sides[s] >= 64;

		for (kind = RM_MARK_ROCKET; kind <= RM_MARK_GRENADE; kind++)
		{
			for (ix = 0; ix < 9; ix++)
			{
				for (iy = 0; iy < 9; iy++)
				{
					for (ia = 0; ia < 18; ia++)
					{
						/* a brick's pattern comes again after two rows */
						const rm_mark_hit_t h = t_hit(kind, a * (float)ix / 8.0f, a * (float)(brick ? 2 : 1) * (float)iy / 8.0f, 0);
						const double want = 4.0 * (double)rm_mark_radius(kind) * (double)rm_mark_radius(kind);
						const float angle = 6.2831853f * (float)ia / 18.0f;
						const int span = (int)(rm_mark_radius(kind) * 1.4143f / a) + 3;
						rm_mark_t m[RM_MARK_PARTS];
						int x, y, n = 0;
						double got;

						memset(m, 0, sizeof(m));

						for (y = -span; y <= span; y++)
						{
							for (x = -span; x <= span; x++)
							{
								const float l = (float)x * a + ((brick && (y & 1)) ? a * 0.5f : 0.0f), b = (float)y * a;
								const float four[4][3] = { { l, b, 0 }, { l + a, b, 0 }, { l + a, b + a, 0 }, { l, b + a, 0 } };
								const float six[6][3] = { { l, b, 0 }, { l + a * 0.5f, b, 0 }, { l + a, b, 0 },
									{ l + a, b + a, 0 }, { l + a * 0.5f, b + a, 0 }, { l, b + a, 0 } };

								rm_mark_clip(&h, angle, brick ? &six[0][0] : &four[0][0], 3, brick ? 6 : 4, up, m, RM_MARK_PARTS);
							}
						}

						while ((n < RM_MARK_PARTS) && m[n].nv)
						{
							n++;
						}

						most = (n > most) ? n : most;
						got = t_area(m, RM_MARK_PARTS);

						if (fabs(got - want) > want * 1e-4)
						{
							t_fail(__FILE__, __LINE__, "faces of %d, kind %d at %g %g, turn %d: the mark has %g of %g", sides[s], kind,
									(double)h.origin[0], (double)h.origin[1], ia, got, want);
							return;
						}
					}
				}
			}
		}
	}

	/* the walk used more than one entry, and it did not come to the last */
	T_CHECK(most > 1 && most < RM_MARK_PARTS);
}

/* a face of a map file can have a dent: a fan of it would cover what is not of the face, so it takes no mark at all */
TEST(rm_marks_clip_refuses_a_dent)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_ROCKET, 50, 50, 0);
	float ell[6][3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 40, 0 }, { 40, 40, 0 }, { 40, 100, 0 }, { 0, 100, 0 } };
	float side[5][3] = { { 0, 0, 0 }, { 50, 0, 0 }, { 100, 0, 0 }, { 100, 100, 0 }, { 0, 100, 0 } };
	float back[6][3];
	rm_mark_t m[RM_MARK_PARTS];
	int i;

	for (i = 0; i < 6; i++)
	{
		memcpy(back[i], ell[5 - i], sizeof(back[i]));
	}

	memset(m, 0, sizeof(m));
	T_CHECK(rm_mark_clip(&h, 0.3f, &ell[0][0], 3, 6, up, m, RM_MARK_PARTS) == 0);
	T_CHECK(rm_mark_clip(&h, 0.3f, &back[0][0], 3, 6, up, m, RM_MARK_PARTS) == 0);   /* the other way round */
	T_CHECK(m[0].nv == 0);

	/* a corner in the middle of a side, on it, or off it by what a map's compiler rounds: no dent */
	for (i = -1; i <= 1; i++)
	{
		side[1][1] = 0.1f * (float)i;
		memset(m, 0, sizeof(m));
		T_CHECK(rm_mark_clip(&h, 0.3f, &side[0][0], 3, 5, up, m, RM_MARK_PARTS) > 0);
	}

	side[1][1] = 1.0f;
	memset(m, 0, sizeof(m));
	T_CHECK(rm_mark_clip(&h, 0.3f, &side[0][0], 3, 5, up, m, RM_MARK_PARTS) == 0);
}

/* a star whose sides cross each other turns one way at every corner, so it has no dent, and each side of the mark crosses
   nearly all of its sides: the cut ends before its buffer does (ASAN=1 names a write past it) */
TEST(rm_marks_clip_of_a_star_stays_in_its_buffers)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_ROCKET, 0, 0, 0);
	float face[63][3];
	rm_mark_t m[RM_MARK_PARTS];
	int i, j, refused = 0;

	for (j = 0; j < 16; j++)
	{
		for (i = 0; i < 63; i++)
		{
			const float at = 6.2831853f * (float)((i * 31) % 63) / 63.0f;

			face[i][0] = 300.0f * cosf(at) + 12.0f * (float)(j % 4);
			face[i][1] = 300.0f * sinf(at) + 12.0f * (float)(j / 4);
			face[i][2] = 0.0f;
		}

		memset(m, 0, sizeof(m));
		refused += (rm_mark_clip(&h, 0.3f, &face[0][0], 3, 63, up, m, RM_MARK_PARTS) == 0) && !m[0].nv;
	}

	T_EQ_INT(refused, 16);
}

/* a map file can hold a face that is not convex: its corners cross a side of the mark by turns, and a cut makes up to
   three points of two (ASAN=1 names a write past the cutter's buffers; without it the stack's guard ends the test) */
TEST(rm_marks_clip_of_a_zigzag_stays_in_its_buffers)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_ROCKET, 0, 0, 0);
	const float rad = rm_mark_radius(h.kind) * h.scale;
	float face[64][3], r[3], u[3];
	int n, side, i, k;

	rm_mark_basis(h.normal, 0.3f, r, u);

	for (n = 46; n <= 64; n++)
	{
		for (side = 0; side < 4; side++)
		{
			rm_mark_t m, was;

			for (i = 0; i < n; i++)
			{
				const float over = ((side & 1) ? -1.0f : 1.0f) * ((i & 1) ? 1.1f : 0.9f);
				const float along = -0.8f + 1.6f * (float)i / (float)n;
				const float s = (side & 2) ? along : over, w = (side & 2) ? over : along;

				for (k = 0; k < 3; k++)
				{
					face[i][k] = (s * r[k] + w * u[k]) * rad;
				}
			}

			memset(&m, 0, sizeof(m));
			was = m;
			T_CHECK(rm_mark_clip(&h, 0.3f, &face[0][0], 3, n, up, &m, 1) == 0);
			T_CHECK(!memcmp(&m, &was, sizeof(m)));
		}
	}
}

TEST(rm_marks_clip_refusals)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_ROCKET, 50, 50, 0), far = t_hit(RM_MARK_BULLET, 500, 50, 0);
	rm_mark_t m, was, two[2];

	memset(&m, 0, sizeof(m));
	T_CHECK(rm_mark_clip(&far, 0.0f, &floor_face[0][0], 3, 4, up, &m, 1) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 2, up, &m, 1) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 65, up, &m, 1) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, NULL, 3, 4, up, &m, 1) == 0);
	T_CHECK(m.nv == 0);

	/* no room for all of it: none of it */
	m.nv = RM_MARK_VERTS - 3;
	was = m;
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, &m, 1) == 0);
	T_CHECK(!memcmp(&m, &was, sizeof(m)));

	/* a second face's triangles come after the first's */
	m.nv = 6;
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, &m, 1) == 6);
	T_CHECK(m.nv == 12);

	/* the next entry takes what the first has no room for, with the same axes */
	memset(two, 0, sizeof(two));
	two[0].nv = RM_MARK_VERTS - 3;
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, two, 2) == 6);
	T_CHECK(two[0].nv == RM_MARK_VERTS && two[1].nv == 3);
	T_CHECK(!memcmp(two[0].right, two[1].right, sizeof(float) * 9) && two[1].normal[2] == 1.0f);
}

static void
t_fill(int n, float t0, float dt)
{
	rm_mark_t m;
	int i;

	memset(&m, 0, sizeof(m));
	m.nv = 3;

	for (i = 0; i < n; i++)
	{
		m.time = t0 + dt * (float)i;
		m.kind = i % RM_MARK_KINDS;
		m.xyz[0][0] = (float)i;   /* its name */
		T_REQUIRE(rm_marks_add(&ring, &m, 1));
	}
}

TEST(rm_marks_ring_holds_the_newest)
{
	rm_mark_t none;

	rm_marks_clear(&ring);
	memset(&none, 0, sizeof(none));
	T_CHECK(!rm_marks_add(&ring, &none, 1));
	T_CHECK(ring.count == 0);

	t_fill(RM_MARK_MAX + 10, 0.0f, 0.001f);
	T_CHECK(ring.count == RM_MARK_MAX);
	T_CHECK(ring.m[ring.first].xyz[0][0] == 10.0f);
	T_CHECK(ring.m[(ring.first + RM_MARK_MAX - 1) % RM_MARK_MAX].xyz[0][0] == (float)(RM_MARK_MAX + 9));

	rm_marks_clear(&ring);
	T_CHECK(ring.count == 0);
}

/* a mark of several entries comes, fades and goes as one */
TEST(rm_marks_a_mark_of_several_entries_is_one)
{
	static rm_mark_t m[RM_MARK_PARTS + 1];
	int i, n, last;

	memset(m, 0, sizeof(m));

	for (i = 0; i <= RM_MARK_PARTS; i++)
	{
		m[i].nv = 3;
		m[i].time = 10.0f;
		m[i].xyz[0][0] = 1000.0f + (float)i;
	}

	/* up to the first entry without a triangle, and never more than RM_MARK_PARTS */
	rm_marks_clear(&ring);
	T_CHECK(rm_marks_add(&ring, m, RM_MARK_PARTS + 1) == RM_MARK_PARTS);
	m[5].nv = 0;
	rm_marks_clear(&ring);
	T_REQUIRE(rm_marks_add(&ring, m, RM_MARK_PARTS) == 5);

	/* every length of it in front of a ring that fills: at each count its entries show the same, and less than before */
	for (n = 1; n <= RM_MARK_PARTS; n++)
	{
		float prev = 1.0f;

		for (i = 0; i < RM_MARK_PARTS; i++)
		{
			m[i].nv = (i < n) ? 3 : 0;
		}

		rm_marks_clear(&ring);
		T_REQUIRE(rm_marks_add(&ring, m, RM_MARK_PARTS) == n);

		while (ring.count < RM_MARK_MAX)
		{
			const float f = rm_marks_fade(&ring, 0, 10.0f);

			T_CHECK(f <= prev);
			prev = f;

			for (i = 1; i < n; i++)
			{
				T_CHECK(rm_marks_fade(&ring, i, 10.0f) == f);
			}

			t_fill(1, 10.0f, 0.0f);
		}

		/* full: it shows nothing, and the next shot takes all of it away */
		T_CHECK(rm_marks_fade(&ring, n - 1, 10.0f) == 0.0f);
		t_fill(1, 10.0f, 0.0f);
		T_CHECK(ring.count == RM_MARK_MAX - n + 1);
		T_CHECK(ring.m[ring.first].part == 0 && ring.m[ring.first].xyz[0][0] < 1000.0f);
	}

	/* blasts of five entries alone: the ring holds whole ones, within its bound, and what a blast of any length takes away
	   showed nothing before */
	m[5].nv = 0;
	m[4].nv = 3;
	rm_marks_clear(&ring);

	for (n = 0; n < 300; n++)
	{
		T_REQUIRE(rm_marks_add(&ring, m, RM_MARK_PARTS) == 5);
		T_CHECK(ring.count <= RM_MARK_MAX && (ring.count % 5) == 0);

		for (i = 0; i < ring.count; i++)
		{
			T_CHECK(ring.m[(ring.first + i) % RM_MARK_MAX].part == i % 5);
		}
	}

	T_EQ_INT(ring.count, 102 * 5);

	for (i = 0; i < ring.count; i++)
	{
		if (i - i % 5 + RM_MARK_MAX - ring.count < RM_MARK_PARTS)   /* a mark of RM_MARK_PARTS entries takes its place */
		{
			T_CHECK(rm_marks_fade(&ring, i, 10.0f) == 0.0f);
		}
	}

	/* its time is over for all of it at once */
	last = ring.count;
	T_CHECK(rm_marks_expire(&ring, 10.0f + RM_MARK_LIFE - 0.5f) == last);
	T_CHECK(rm_marks_expire(&ring, 10.0f + RM_MARK_LIFE) == 0);
}

TEST(rm_marks_oldest_fade_first)
{
	int i;
	float prev = 0.0f;

	/* a full ring, all made in the same second: the rank alone fades */
	rm_marks_clear(&ring);
	t_fill(RM_MARK_MAX, 10.0f, 0.0f);
	T_CHECK(rm_marks_fade(&ring, RM_MARK_PARTS - 1, 10.0f) == 0.0f);   /* what the next mark can replace */
	T_CHECK(rm_marks_fade(&ring, RM_MARK_PARTS, 10.0f) > 0.0f && rm_marks_fade(&ring, RM_MARK_PARTS, 10.0f) < 0.05f);

	for (i = 0; i < RM_MARK_MAX; i++)
	{
		const float f = rm_marks_fade(&ring, i, 10.0f);

		T_CHECK(f >= prev && f <= 1.0f);
		prev = f;
	}

	T_CHECK(rm_marks_fade(&ring, RM_MARK_CROWD, 10.0f) == 1.0f);
	T_CHECK(rm_marks_fade(&ring, RM_MARK_MAX - 1, 10.0f) == 1.0f);
	T_CHECK(rm_marks_fade(&ring, -1, 10.0f) == 0.0f && rm_marks_fade(&ring, RM_MARK_MAX, 10.0f) == 0.0f);

	/* a ring with room: no mark fades by its rank */
	rm_marks_clear(&ring);
	t_fill(RM_MARK_MAX - RM_MARK_CROWD, 10.0f, 0.0f);
	T_CHECK(rm_marks_fade(&ring, 0, 10.0f) == 1.0f);

	/* its time: whole until the last RM_MARK_FADE seconds, half in their middle, gone at the end */
	T_CHECK(rm_marks_fade(&ring, 0, 10.0f + RM_MARK_LIFE - RM_MARK_FADE) == 1.0f);
	T_CHECK(fabsf(rm_marks_fade(&ring, 0, 10.0f + RM_MARK_LIFE - RM_MARK_FADE * 0.5f) - 0.5f) < 1e-3f);
	T_CHECK(rm_marks_fade(&ring, 0, 10.0f + RM_MARK_LIFE) == 0.0f);
	T_CHECK(rm_marks_fade(&ring, 0, 9.5f) == 1.0f);
}

TEST(rm_marks_expire_and_time_that_runs_back)
{
	rm_marks_clear(&ring);
	t_fill(100, 0.0f, 1.0f);   /* made at 0 to 99 */
	T_CHECK(rm_marks_expire(&ring, 99.0f) == 100);
	T_CHECK(rm_marks_expire(&ring, RM_MARK_LIFE + 9.5f) == 90);
	T_CHECK(ring.m[ring.first].xyz[0][0] == 10.0f);
	T_CHECK(rm_marks_expire(&ring, 98.5f) == 90);            /* within a second of the newest: kept */
	T_CHECK(rm_marks_expire(&ring, 50.0f) == 0);             /* the demo started again */
	t_fill(3, 5.0f, 0.0f);
	T_CHECK(rm_marks_expire(&ring, 5.0f + RM_MARK_LIFE + 1.0f) == 0);
}

TEST(rm_marks_emit_a_frame)
{
	long n;
	int i;

	rm_marks_clear(&ring);
	T_CHECK(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) == 0);
	t_fill(RM_MARK_MAX, 10.0f, 0.0f);
	n = rm_marks_emit(&ring, 10.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS);
	T_REQUIRE(n == (RM_MARK_MAX - RM_MARK_PARTS) * 3);   /* the oldest show nothing: the next mark can take their place */

	/* the oldest first, each vertex with its mark's share */
	for (i = 0; i < RM_MARK_MAX - RM_MARK_PARTS; i++)
	{
		T_CHECK(verts[i * 3].pos[0] == ring.m[(ring.first + RM_MARK_PARTS + i) % RM_MARK_MAX].xyz[0][0]);
		T_CHECK(verts[i * 3].view[0] == 0.0f && verts[i * 3].view[1] == 0.0f && verts[i * 3].view[2] == 1.0f);
		T_CHECK(verts[i * 3 + 2].fade == rm_marks_fade(&ring, RM_MARK_PARTS + i, 10.0f));
	}

	/* no room for a mark: it and the later ones are left out, none is cut */
	T_CHECK(rm_marks_emit(&ring, 10.0f, NULL, verts, 8) == 6);
	T_CHECK(rm_marks_emit(&ring, 10.0f, NULL, verts, 2) == 0);
	T_CHECK(rm_marks_emit(&ring, 10.0f, NULL, NULL, 100) == 0);

	/* a mark that shows nothing is not drawn */
	T_CHECK(rm_marks_emit(&ring, 10.0f + RM_MARK_LIFE, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) == 0);
}

static const unsigned char *
t_texel(int which, int kind, int x, int y)
{
	const int tx = (kind % RM_MARK_COLS) * RM_MARK_TILE + x, ty = (kind / RM_MARK_COLS) * RM_MARK_TILE + y;

	return &pic[which][(ty * RM_MARK_TEX_W + tx) * 4];
}

/* 1 for the tiles of a bullet's and a pellet's dent, the grazes too */
static int
t_dent(int tile)
{
	return (tile < 2 * RM_MARK_VARIANTS) || (tile >= RM_MARK_TILES - 2 * RM_MARK_GRAZES);
}

/* the way to the map's light in the axes of a mark on a wall that looks along +x, turned by angle */
static void
t_wall_light(float angle, float *light)
{
	static const float nx[3] = { 1, 0, 0 };
	float r[3], u[3];

	rm_mark_basis(nx, angle, r, u);
	light[0] = RM_MARK_LIGHT_X * r[0] + RM_MARK_LIGHT_Y * r[1] + RM_MARK_LIGHT_Z * r[2];
	light[1] = RM_MARK_LIGHT_X * u[0] + RM_MARK_LIGHT_Y * u[1] + RM_MARK_LIGHT_Z * u[2];
}

/* a grey wall's albedo after a mark's texel, as rm_marks.metal's fragment works it out (no shift by the view, no fade):
   a dent's where dent is above 0, a blaster's and a blast's where it is 0 */
static float
t_frag(int tile, int x, int y, float wall, const float *light, float lighter, float dent)
{
	const unsigned char *t = t_texel(0, tile, x, y), *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);
	const float lit = mtl_mark_lit(((float)r[0] / 255.0f - MTL_MARK_LEVEL) * MTL_MARK_RELIEF,
			((float)r[1] / 255.0f - MTL_MARK_LEVEL) * MTL_MARK_RELIEF, light[0], light[1]);
	const float m = (float)(t[0] + t[1] + t[2]) / 765.0f;

	if (!(dent > 0.0f))
	{
		const float shade = fminf(fmaxf(lit, MTL_MARK_SHADE_MIN), MTL_MARK_SHADE_MAX);

		return wall + (mtl_mark_tone(m * shade, m * shade, wall, lighter) - wall) * (float)t[3] / 255.0f * mtl_mark_solid(wall, wall, wall);
	}

	return mtl_mark_dented(wall, mtl_mark_bare(m, wall, wall, lighter), (float)t[3] / 255.0f,
			mtl_mark_dent(lit, (float)r[3] / 255.0f, dent), mtl_mark_solid(wall, wall, wall));
}

/*
 * TASK436: a bullet's dent in armour plate. Its colour is bare metal, never darker than the paint by more than a
 * seventh; it is dark only by its form, down to half the wall (the share of a wall's light that comes from all
 * sides), and along a thin burnt edge, down to 0.275; its floor is lit as the wall; it has a lit and a shadowed side.
 */
TEST(rm_marks_a_dent_is_no_black_dot)
{
	static const float walls[] = { 0.12f, 0.3f, 0.6f };
	float light[2];
	int tile, x, y, a;
	size_t w;

	rm_mark_texture(pic[0]);
	/* the form's shade: level 1, turned away no less than a half, turned to the light no more than 1.5, worn away 1 */
	T_CHECK(mtl_mark_dent(1.0f, 0.0f, 1.0f) == 1.0f && mtl_mark_dent(-3.0f, 0.0f, 1.0f) == 0.5f);
	T_CHECK(mtl_mark_dent(9.0f, 0.0f, 1.0f) == 1.5f && mtl_mark_dent(-3.0f, 1.0f, 0.0f) == 1.0f);
	T_CHECK(fabsf(mtl_mark_dent(-3.0f, 1.0f, 1.0f) - 0.275f) < 1e-6f && fabsf(mtl_mark_dent(0.0f, 0.0f, 0.5f) - 0.75f) < 1e-6f);

	for (tile = 0; tile < RM_MARK_TILES; tile++)
	{
		long covered = 0, burnt = 0, deepest = 0;

		if (!t_dent(tile))
		{
			continue;
		}

		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				const unsigned char *t = t_texel(0, tile, x, y), *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);

				covered += (t[3] > 128);
				burnt += (r[3] > 64);
				deepest = (r[2] > deepest) ? r[2] : deepest;

				/* bare metal: the paint's own brightness or a little more, on a dark wall and on a light one */
				for (w = 0; t[3] && (w < sizeof(walls) / sizeof(walls[0])); w++)
				{
					T_CHECK(mtl_mark_bare((float)t[0] / 255.0f, walls[w], walls[w], 1.35f) >= 0.86f * walls[w]);
					T_CHECK(mtl_mark_bare((float)t[0] / 255.0f, walls[w], walls[w], 1.0f) >= 0.86f * walls[w]);
				}

				T_CHECK(abs((int)t[0] - (int)t[1]) <= 12 && abs((int)t[1] - (int)t[2]) <= 12);   /* grey */
			}
		}

		/* a shallow bowl, and the burnt edge is thin: less than a sixth of the mark */
		T_CHECK(covered > 400 && deepest >= 60 && deepest <= 160);
		T_CHECK(burnt > 20 && burnt * 6 < covered);

		for (a = 0; a < 8; a++)
		{
			long dark = 0, lit = 0;

			t_wall_light((float)a * 0.785f, light);

			for (y = 0; y < RM_MARK_TILE; y++)
			{
				for (x = 0; x < RM_MARK_TILE; x++)
				{
					const unsigned char *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);
					const float c = t_frag(tile, x, y, 0.3f, light, 1.0f, 1.0f) / 0.3f;

					/* no place is darker than the form and the burnt edge explain, and the floor is not dark */
					T_CHECK(c >= 0.275f * 0.86f && c <= 1.5f && t_frag(tile, x, y, 0.3f, light, 1.35f, 1.0f) <= 0.3f * 1.5f * 1.36f);
					T_CHECK(r[3] || c >= 0.5f * 0.86f);
					/* (a graze's floor slopes along its length) */
					T_CHECK((r[2] * 10 < deepest * 9) || (!r[3] && (c > ((tile < 2 * RM_MARK_VARIANTS) ? 0.7f : 0.6f))));
					dark += (c < 0.75f);
					lit += (c > 1.2f);
				}
			}

			/* it is seen by its form: a shadowed side and a lit one, each less than an eighth of the square */
			T_CHECK(dark > 100 && lit > 100 && dark * 8 < RM_MARK_TILE * RM_MARK_TILE && lit * 8 < RM_MARK_TILE * RM_MARK_TILE);
		}
	}
}

/* so many hits of a burst on the wall x = 0, within spread units of one place, as rm_marksscene.c adds them; then the
   darkest and the brightest the wall (a grey one of that albedo) gets under them, as shares of it: at a point (lo,
   hi) and over a patch of two units by two (plo, phi) */
static void
t_burst(int shots, float spread, float wall, float *lo, float *hi, float *plo, float *phi)
{
	static const float face[4][3] = { { 0, 0, 0 }, { 0, 100, 0 }, { 0, 100, 100 }, { 0, 0, 100 } }, nx[3] = { 1, 0, 0 };
	static float patch[15][15], dent[RM_MARK_MAX];
	float y, z;
	long n = 0;
	int i, k;

	rm_marks_clear(&ring);

	for (i = 0; i < shots; i++)
	{
		rm_mark_hit_t h = { { 0, 0, 0 }, { 1, 0, 0 }, 1.0f, RM_MARK_BULLET };
		rm_mark_t m;

		h.origin[1] = 50.0f + spread * sinf((float)i * 2.4f) * (float)(i % 7) / 6.0f;
		h.origin[2] = 50.0f + spread * cosf((float)i * 2.4f) * (float)(i % 5) / 4.0f;
		memset(&m, 0, sizeof(m));
		m.kind = h.kind;
		m.half = rm_mark_radius(h.kind);
		m.under = rm_marks_under(&ring, &h, m.half);
		memcpy(m.origin, h.origin, sizeof(m.origin));
		T_REQUIRE(rm_mark_clip(&h, rm_mark_angle(h.origin), &face[0][0], 3, 4, nx, &m, 1) > 0);
		rm_marks_wear(&ring, &h, m.half);
		T_REQUIRE(rm_marks_add(&ring, &m, 1) == 1);
	}

	/* how much of each dent is left is what the renderer hands to the fragment */
	T_REQUIRE(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) > 0);

	for (i = 0; i < ring.count; i++)
	{
		dent[i] = verts[n].dent;
		n += ring.m[i].nv;
	}

	*lo = *hi = *plo = *phi = 1.0f;
	memset(patch, 0, sizeof(patch));

	for (y = 35.0f; y < 65.0f; y += 0.125f)
	{
		for (z = 35.0f; z < 65.0f; z += 0.125f)
		{
			float c = wall;

			for (i = 0; i < ring.count; i++)
			{
				const rm_mark_t *m = &ring.m[i];
				const float d[3] = { 0.0f, y - m->origin[1], z - m->origin[2] };
				float st[2], light[2];

				for (k = 0; k < 2; k++)
				{
					const float *ax = k ? m->up : m->right;

					st[k] = (d[1] * ax[1] + d[2] * ax[2]) / m->half;
					light[k] = RM_MARK_LIGHT_X * ax[0] + RM_MARK_LIGHT_Y * ax[1] + RM_MARK_LIGHT_Z * ax[2];
				}

				if ((fabsf(st[0]) < 1.0f) && (fabsf(st[1]) < 1.0f))
				{
					c = t_frag(rm_mark_tile(m->kind, m->origin), (int)((st[0] * 0.5f + 0.5f) * 127.0f + 0.5f),
							(int)((0.5f - st[1] * 0.5f) * 127.0f + 0.5f), c, light, rm_mark_lighter(m->under),
							dent[i]);
				}
			}

			*lo = (c / wall < *lo) ? c / wall : *lo;
			*hi = (c / wall > *hi) ? c / wall : *hi;
			patch[(int)((y - 35.0f) / 2.0f)][(int)((z - 35.0f) / 2.0f)] += c / wall / 256.0f;
		}
	}

	for (i = 0; i < 15 * 15; i++)
	{
		*plo = (patch[i / 15][i % 15] < *plo) ? patch[i / 15][i % 15] : *plo;
		*phi = (patch[i / 15][i % 15] > *phi) ? patch[i / 15][i % 15] : *phi;
	}
}

/* TASK436: a burst of 30 in one place stays dented metal, on a dark wall and on a light one: no black patch, no white */
TEST(rm_marks_a_burst_stays_dented_metal)
{
	static const float spreads[] = { 0.0f, 1.0f, 4.0f, 9.0f }, walls[] = { 0.12f, 0.6f };
	static const rm_mark_hit_t at = { { 0, 0, 0 }, { 0, 0, 1 }, 1.0f, RM_MARK_BULLET }, rocket = { { 0, 0, 0 }, { 0, 0, 1 }, 1.0f, RM_MARK_ROCKET };
	static rm_mark_t m[2];
	float lo, hi, plo, phi;
	size_t s, w;

	rm_mark_texture(pic[0]);

	for (s = 0; s < sizeof(spreads) / sizeof(spreads[0]); s++)
	{
		for (w = 0; w < sizeof(walls) / sizeof(walls[0]); w++)
		{
			t_burst(30, spreads[s], walls[w], &lo, &hi, &plo, &phi);
			/* dented: a shadowed and a lit place. Metal: no patch of it is darker than 0.55 of the wall or lighter
			   than 1.75, and no point, in a burnt edge's shadow or on a lip, than 0.2 and 2.5 */
			T_CHECK(lo < 0.8f && hi > 1.15f);
			T_CHECK(plo > 0.55f && phi < 1.75f && lo > 0.2f && hi < 2.5f);
		}
	}

	/* a dent wears the ones it lies on by how near it is, a mark's entries as one, and no mark beside it or of a blast's */
	rm_marks_clear(&ring);
	memset(m, 0, sizeof(m));
	m[0].nv = m[1].nv = 3;
	m[0].half = m[1].half = 5.0f;
	m[0].normal[2] = 1.0f;
	T_REQUIRE(rm_marks_add(&ring, m, 2) == 2);
	m[0].origin[0] = 2.75f;
	T_REQUIRE(rm_marks_add(&ring, m, 1) == 1);
	m[0].origin[0] = 5.6f;
	T_REQUIRE(rm_marks_add(&ring, m, 1) == 1);
	rm_marks_wear(&ring, &rocket, 5.0f);
	T_CHECK(ring.m[0].worn == 0.0f);
	rm_marks_wear(&ring, &at, 5.0f);
	T_CHECK(ring.m[0].worn == 1.0f && ring.m[1].worn == 1.0f && fabsf(ring.m[2].worn - 0.5f) < 1e-6f && ring.m[3].worn == 0.0f);
	T_REQUIRE(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_VERTS) == 12);
	T_CHECK(verts[0].dent == 0.25f && verts[3].dent == 0.25f && fabsf(verts[6].dent - 0.5f) < 1e-6f && verts[9].dent == 1.0f);
	ring.m[3].kind = RM_MARK_ROCKET;
	T_REQUIRE(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_VERTS) == 12);
	T_CHECK(verts[9].dent == 0.0f);
}

/* TASK436: a dent stays a dent however many lie on it: worn by 200, and 200 hits in one place, whose oldest is worn by
   199. What is emitted is what the fragment asks (dent above 0), or it draws a blaster's mark there */
TEST(rm_marks_a_worn_out_dent_is_no_burn)
{
	static const float spreads[] = { 0.0f, 1.0f, 4.0f }, walls[] = { 0.12f, 0.6f };
	static const int kinds[] = { RM_MARK_BULLET, RM_MARK_SHELL };
	static rm_mark_t m[1];
	float lo, hi, plo, phi;
	size_t s, w;

	for (s = 0; s < sizeof(kinds) / sizeof(kinds[0]); s++)
	{
		rm_marks_clear(&ring);
		memset(m, 0, sizeof(m));
		m[0].nv = 3;
		m[0].kind = kinds[s];
		m[0].worn = 200.0f;
		T_REQUIRE(rm_marks_add(&ring, m, 1) == 1);
		T_REQUIRE(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_VERTS) == 3);
		T_CHECK(verts[0].dent >= FLT_MIN && verts[0].dent < 1e-4f);
	}

	rm_mark_texture(pic[0]);

	for (s = 0; s < sizeof(spreads) / sizeof(spreads[0]); s++)
	{
		for (w = 0; w < sizeof(walls) / sizeof(walls[0]); w++)
		{
			t_burst(200, spreads[s], walls[w], &lo, &hi, &plo, &phi);
			T_CHECK(plo > 0.55f && lo > 0.2f);
		}
	}
}

/* TASK436: a shot at a slant leaves a mark drawn out along the way it flew; a straight one is as wide as long */
TEST(rm_marks_a_slanted_shot_is_drawn_out)
{
	static const float face[4][3] = { { 0, 0, 0 }, { 0, 100, 0 }, { 0, 100, 100 }, { 0, 0, 100 } }, nx[3] = { 1, 0, 0 };
	rm_mark_hit_t h = { { 0, 50, 50 }, { 1, 0, 0 }, 1.0f, RM_MARK_BULLET, { -0.5f, 0.0f, 0.8660254f } };
	float angle = 0.3f, right[3], upv[3], along = 0.0f, across = 0.0f, light[2];
	long ahead = 0, behind = 0, wide = 0;
	rm_mark_t m;
	int i, k, x, y, tile;

	/* 30 degrees to the wall: twice as long, and the picture's s lies along the way on the wall, here up */
	T_CHECK(fabsf(rm_mark_slant(&h, &angle) - 2.0f) < 1e-5f);
	rm_mark_basis(h.normal, angle, right, upv);
	T_CHECK(fabsf(right[2] - 1.0f) < 1e-5f && fabsf(right[0]) < 1e-5f);
	memset(&m, 0, sizeof(m));
	m.kind = h.kind;
	T_REQUIRE(rm_mark_clip(&h, 0.3f, &face[0][0], 3, 4, nx, &m, 1) == 6);

	for (i = 0; i < m.nv; i++)
	{
		along = fmaxf(along, fabsf(m.xyz[i][2] - 50.0f));
		across = fmaxf(across, fabsf(m.xyz[i][1] - 50.0f));
	}

	T_CHECK(fabsf(along - 2.0f * rm_mark_radius(h.kind)) < 1e-3f && fabsf(across - rm_mark_radius(h.kind)) < 1e-3f);
	T_CHECK(m.stretch == 2.0f);
	/* its picture is a graze's, and its form is lit as one that is twice as flat along its length */
	tile = rm_mark_graze_tile(h.kind, h.origin);
	T_CHECK(tile >= RM_MARK_TILES - 2 * RM_MARK_GRAZES && tile < RM_MARK_TILES - RM_MARK_GRAZES);
	T_CHECK((int)(m.uv[0][0] * RM_MARK_TEX_W) / RM_MARK_TILE == tile % RM_MARK_COLS);
	T_CHECK((int)(m.uv[0][1] * RM_MARK_TEX_H) / RM_MARK_TILE == tile / RM_MARK_COLS);
	T_CHECK(rm_mark_graze_tile(RM_MARK_SHELL, h.origin) >= RM_MARK_TILES - RM_MARK_GRAZES);
	T_CHECK(rm_mark_graze_tile(RM_MARK_RAIL, h.origin) == rm_mark_tile(RM_MARK_RAIL, h.origin));
	rm_marks_clear(&ring);
	T_REQUIRE(rm_marks_add(&ring, &m, 1) == 1);
	T_REQUIRE(rm_marks_emit(&ring, 0.0f, NULL, verts, RM_MARK_VERTS) == 6);
	T_CHECK(fabsf(verts[0].light[0] - RM_MARK_LIGHT_Z / 2.0f) < 1e-5f);

	/* the most, along the wall; straight, from behind, with no way and for a blaster's bolt: as it was */
	h.way[0] = -0.1f;
	h.way[2] = 0.99498744f;
	T_CHECK(rm_mark_slant(&h, &angle) == RM_MARK_STRETCH);

	for (k = 0; k < 4; k++)
	{
		h.way[0] = (k == 0) ? -0.9f : (k == 1) ? 0.5f : (k == 2) ? 0.0f : -0.5f;
		h.way[2] = (k == 0) ? 0.43588989f : (k == 2) ? 0.0f : 0.8660254f;
		h.kind = (k == 3) ? RM_MARK_BLASTER : RM_MARK_BULLET;
		angle = 0.3f;
		T_CHECK(rm_mark_slant(&h, &angle) == 1.0f && angle == 0.3f);
	}

	/* the graze itself: longer than wide, and deeper and burnt ahead, where the bullet dug in, than behind */
	rm_mark_texture(pic[0]);
	t_wall_light(0.0f, light);

	for (tile = RM_MARK_TILES - 2 * RM_MARK_GRAZES; tile < RM_MARK_TILES; tile++)
	{
		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				const unsigned char *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);

				ahead += (x >= RM_MARK_TILE / 2) ? r[2] : 0;
				behind += (x < RM_MARK_TILE / 2) ? r[2] : 0;
				wide += (r[2] > 20) && (abs(y - RM_MARK_TILE / 2) > RM_MARK_TILE / 5);
			}
		}

		T_CHECK(t_texel(0, tile + RM_MARK_COLS * 4, RM_MARK_TILE / 6, RM_MARK_TILE / 2)[2] > 4);
	}

	T_CHECK(ahead > 2 * behind && behind > 0 && wide == 0);
}

TEST(rm_marks_picture_is_drawn_here)
{
	int kind, other, i;
	float uv[2];

	memset(pic[0], 0x11, sizeof(pic[0]));
	memset(pic[1], 0xee, sizeof(pic[1]));
	rm_mark_texture(pic[0]);
	rm_mark_texture(pic[1]);
	T_CHECK(!memcmp(pic[0], pic[1], sizeof(pic[0])));

	for (kind = 0; kind < RM_MARK_TILES; kind++)
	{
		long sum = 0;

		/* something in the middle, nothing along the edge */
		T_CHECK(t_texel(0, kind, RM_MARK_TILE / 2, RM_MARK_TILE / 2)[3] > 128);

		for (i = 0; i < RM_MARK_TILE; i++)
		{
			T_CHECK(t_texel(0, kind, i, 0)[3] == 0 && t_texel(0, kind, i, RM_MARK_TILE - 1)[3] == 0);
			T_CHECK(t_texel(0, kind, 0, i)[3] == 0 && t_texel(0, kind, RM_MARK_TILE - 1, i)[3] == 0);
		}

		/* each tile is its own: every kind, and every variant of a bullet and of a pellet */
		for (other = 0; other < kind; other++)
		{
			long diff = 0;
			int x, y;

			for (y = 0; y < RM_MARK_TILE; y++)
			{
				for (x = 0; x < RM_MARK_TILE; x++)
				{
					diff += labs((long)t_texel(0, kind, x, y)[3] - (long)t_texel(0, other, x, y)[3]);
				}
			}

			T_CHECK(diff > RM_MARK_TILE * RM_MARK_TILE);
		}

		for (i = 0; i < RM_MARK_TILE * RM_MARK_TILE; i++)
		{
			sum += t_texel(0, kind, i % RM_MARK_TILE, i / RM_MARK_TILE)[3];
		}

		T_CHECK(sum > 0);

		/* the mark's corners and middle lie in its own tile */
		rm_mark_uv(kind, -1.0f, -1.0f, uv);
		T_CHECK((int)(uv[0] * RM_MARK_TEX_W) / RM_MARK_TILE == kind % RM_MARK_COLS);
		T_CHECK((int)(uv[1] * RM_MARK_TEX_H) / RM_MARK_TILE == kind / RM_MARK_COLS);
		rm_mark_uv(kind, 1.0f, 1.0f, uv);
		T_CHECK((int)(uv[0] * RM_MARK_TEX_W) / RM_MARK_TILE == kind % RM_MARK_COLS);
		T_CHECK((int)(uv[1] * RM_MARK_TEX_H) / RM_MARK_TILE == kind / RM_MARK_COLS);
	}

	/* the tiles no mark has are empty */
	for (kind = RM_MARK_TILES; kind < RM_MARK_COLS * 4; kind++)
	{
		for (i = 0; i < RM_MARK_TILE * RM_MARK_TILE; i++)
		{
			T_CHECK(t_texel(0, kind, i % RM_MARK_TILE, i / RM_MARK_TILE)[3] == 0);
		}
	}
}

/* the relief under each tile: level along its edge, deep somewhere, and the dark middle is the smaller part */
TEST(rm_marks_picture_has_a_relief)
{
	int tile, x, y;

	rm_mark_texture(pic[0]);

	for (tile = 0; tile < RM_MARK_TILES; tile++)
	{
		long sloped = 0, dark = 0, covered = 0;

		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				const unsigned char *c = t_texel(0, tile, x, y), *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);

				if (!x || !y || (x == RM_MARK_TILE - 1) || (y == RM_MARK_TILE - 1))
				{
					T_CHECK(r[0] == 128 && r[1] == 128 && r[2] == 0 && r[3] == 0);
				}

				sloped += (abs((int)r[0] - 128) > 12) || (abs((int)r[1] - 128) > 12);
				covered += (c[3] > 128);
				dark += (c[3] > 128) && (c[0] < 40);
				/* only a blaster's burn glows; a dent's alpha is its burnt edge */
				T_CHECK((tile == 2 * RM_MARK_VARIANTS) || t_dent(tile) || (r[3] == 0));
			}
		}

		T_CHECK(sloped > 100);

		/* a bullet's and a pellet's dent has no dark place at all (rm_marks_a_dent_is_no_black_dot) */
		T_CHECK(!t_dent(tile) || (covered > 0 && dark == 0));
	}

	/* the tiles no mark has are level */
	for (tile = RM_MARK_TILES; tile < RM_MARK_COLS * 4; tile++)
	{
		const unsigned char *r = t_texel(0, tile + RM_MARK_COLS * 4, 5, 77);

		T_CHECK(r[0] == 128 && r[1] == 128 && r[2] == 0 && r[3] == 0);
	}
}

/* neighbouring bullets differ: the tile follows from the place, every variant is met, the same place gives the same */
TEST(rm_marks_tile_by_the_place)
{
	int seen[RM_MARK_TILES] = { 0 }, kind, i;

	for (kind = 0; kind < RM_MARK_KINDS; kind++)
	{
		for (i = 0; i < 400; i++)
		{
			const float o[3] = { 100.0f + 1.7f * (float)i, -40.0f + 0.9f * (float)(i % 13), 64.0f };
			const int tile = rm_mark_tile(kind, o);

			T_REQUIRE(tile >= 0 && tile < RM_MARK_TILES);
			T_CHECK(tile == rm_mark_tile(kind, o));
			T_CHECK((kind > RM_MARK_SHELL) ? (tile == 2 * RM_MARK_VARIANTS + kind - 2) : (tile / RM_MARK_VARIANTS == kind));
			seen[tile]++;
			seen[rm_mark_graze_tile(kind, o)] += (kind <= RM_MARK_SHELL);   /* a graze's tiles, by the place as well */
		}
	}

	for (i = 0; i < RM_MARK_TILES; i++)
	{
		T_CHECK(seen[i] >= 40);
	}

	T_CHECK(rm_mark_tile(-1, NULL) == -1 && rm_mark_tile(RM_MARK_KINDS, NULL) == -1);
}

/* a wall's own dark holes take no mark, and what a mark shows is the wall's colour and grain, lighter or darker */
TEST(rm_marks_take_the_wall)
{
	int i;
	float last = 0.0f;

	T_CHECK(mtl_mark_solid(0.0f, 0.0f, 0.0f) == 0.0f);
	T_CHECK(mtl_mark_solid(0.02f, 0.03f, 0.01f) == 0.0f);
	T_CHECK(mtl_mark_solid(0.2f, 0.1f, 0.05f) == 1.0f);
	T_CHECK(mtl_mark_solid(0.0f, 0.0f, 0.5f) == 1.0f);      /* a dark blue wall is no hole */

	for (i = 0; i <= 40; i++)
	{
		const float s = mtl_mark_solid((float)i / 200.0f, 0.0f, 0.0f);

		T_CHECK(s >= last && s <= 1.0f);
		last = s;
	}

	/* two texels of the wall stay as far apart, in their share, under one colour of the mark */
	T_CHECK(mtl_mark_tone(0.3f, 0.3f, 0.4f, 1.35f) > mtl_mark_tone(0.3f, 0.3f, 0.2f, 1.35f) + 0.05f);
	/* a bright place of the mark lightens the wall's part, a dark one darkens it */
	T_CHECK(mtl_mark_tone(0.6f, 0.6f, 0.3f, 1.35f) > 0.3f && mtl_mark_tone(0.05f, 0.05f, 0.3f, 1.35f) < 0.1f);
	T_CHECK(mtl_mark_tone(1.0f, 1.0f, 1.0f, 1.35f) == 1.0f);

	/* the brightest metal in the best light stands out from the wall, but is no white spot on a dark one */
	for (i = 1; i <= 20; i++)
	{
		const float wall = (float)i / 40.0f, c = mtl_mark_tone(1.0f, 1.0f, wall, 1.35f);

		T_CHECK(c > 1.2f * wall && c <= 1.35f * wall + 0.0051f);
	}

	/* ten hits in one place of a dark wall: lighter than the wall, and no white patch */
	last = 0.15f;

	for (i = 0; i < 10; i++)
	{
		last = mtl_mark_tone(1.0f, 1.0f, last, rm_mark_lighter(i));
		T_CHECK(last > 0.2f && last <= 0.15f * 1.35f + 0.0051f);
	}

	/* 12.8 texels a unit are read as if there were 1.5, a rocket's 1.45 as they are */
	T_CHECK(fabsf(12.8f / mtl_mark_soft(12.8f) - 1.5f) < 0.001f);
	T_CHECK(mtl_mark_soft(1.45f) == 1.0f && mtl_mark_soft(0.0f) == 1.0f);
}

/* a mark counts the marks it lies over: middle near middle on its own plane, one of several entries once */
TEST(rm_marks_under_counts_what_lies_below)
{
	static rm_marks_t ring;
	static rm_mark_t m[3];
	rm_mark_hit_t hit = { { 0, 0, 0 }, { 0, 0, 1 }, 1.0f, RM_MARK_BULLET };
	int i;

	rm_marks_clear(&ring);
	memset(m, 0, sizeof(m));

	for (i = 0; i < 3; i++)
	{
		m[i].nv = 3;
		m[i].half = 2.0f;
		m[i].normal[2] = 1.0f;
	}

	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 0);
	T_REQUIRE(rm_marks_add(&ring, m, 3) == 3);
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 1);
	T_REQUIRE(rm_marks_add(&ring, m, 1) == 1);
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 2);

	hit.origin[0] = 3.1f;
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 2);
	hit.origin[0] = 3.3f;   /* side by side */
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 0);
	hit.origin[0] = 0.0f;
	hit.origin[2] = 1.6f;   /* a step above */
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 0);
	hit.origin[2] = 0.0f;
	hit.normal[0] = 1.0f;   /* round a corner */
	hit.normal[2] = 0.0f;
	T_CHECK(rm_marks_under(&ring, &hit, 2.0f) == 0);
}

/* the shade of a slope (rm_marks.metal): a crater's side towards the light is dark, its far side bright */
TEST(rm_marks_shade_by_the_slope)
{
	/* the light from +s; at the side towards it the depth falls along s, at the far side it rises */
	const float near_side = mtl_mark_shade(1.0f, 0.0f, -0.6f, 0.0f), far_side = mtl_mark_shade(1.0f, 0.0f, 0.6f, 0.0f);
	float a;

	T_CHECK(fabsf(mtl_mark_shade(0.0f, 0.0f, 0.6f, 0.3f) - 1.0f) < 1e-6f);
	T_CHECK(mtl_mark_shade(-1.0f, 0.0f, 0.6f, 0.0f) < 0.6f);
	T_CHECK(near_side < 0.6f && far_side > 1.2f);
	T_CHECK(mtl_mark_shade(0.0f, 1.0f, 0.0f, 0.6f) > 1.2f && mtl_mark_shade(0.0f, -1.0f, 0.0f, 0.6f) < 0.6f);
	/* never darker or brighter than its limits, whatever the slope, and with the light behind the wall */
	T_CHECK(mtl_mark_shade(50.0f, 0.0f, -0.99f, 0.0f) == MTL_MARK_SHADE_MIN);
	T_CHECK(mtl_mark_shade(3.0f, 0.0f, 0.99f, 0.0f) == MTL_MARK_SHADE_MAX);
	T_CHECK(mtl_mark_shade(0.0f, 0.0f, 0.9f, 0.9f) == 1.0f);

	/* it does not turn with the mark: slope and light turned together, the same shade */
	for (a = 0.0f; a < 6.0f; a += 0.37f)
	{
		const float c = cosf(a), s = sinf(a);

		T_CHECK(fabsf(mtl_mark_shade(0.8f * c - 0.3f * s, 0.8f * s + 0.3f * c, 0.5f * c - 0.2f * s, 0.5f * s + 0.2f * c) -
					mtl_mark_shade(0.8f, 0.3f, 0.5f, 0.2f)) < 1e-5f);
	}

	/* the picture read aside: nothing straight on or where it is level, against the eye's side where it is deep */
	T_CHECK(mtl_mark_parallax(0.0f, 0.0f, 5.0f, 1.0f, 0) == 0.0f);
	T_CHECK(mtl_mark_parallax(3.0f, 0.0f, 4.0f, 0.0f, 0) == 0.0f);
	T_CHECK(fabsf(mtl_mark_parallax(3.0f, 0.0f, 4.0f, 1.0f, 0) + 0.75f * MTL_MARK_PARALLAX) < 1e-6f);
	T_CHECK(mtl_mark_parallax(3.0f, 0.0f, 4.0f, 1.0f, 1) == 0.0f);
	T_CHECK(mtl_mark_parallax(0.0f, -3.0f, 4.0f, 0.5f, 1) > 0.0f);
	T_CHECK(mtl_mark_parallax(3.0f, 0.0f, -4.0f, 1.0f, 0) == 0.0f && mtl_mark_parallax(0.0f, 0.0f, 0.0f, 1.0f, 0) == 0.0f);
	/* a grazing view shifts no more than the limit */
	T_CHECK(fabsf(mtl_mark_parallax(100.0f, 0.0f, 0.01f, 1.0f, 0)) <= MTL_MARK_PARALLAX / 0.3f + 1e-6f);
}

/* a frame's vertices carry the light and the eye in the mark's own axes, and a blaster's glow that cools */
TEST(rm_marks_emit_light_view_glow)
{
	static const float up[3] = { 0, 0, 1 }, eye[3] = { 30.0f, -20.0f, 50.0f };
	rm_mark_hit_t h = { { 3.0f, 4.0f, 0.0f }, { 0, 0, 1 }, 1.0f, RM_MARK_BLASTER };
	rm_mark_t m;
	float right[3], upv[3];
	int i;

	for (i = 0; i < 2; i++)
	{
		const float angle = i ? 2.1f : 0.0f;
		const rm_mark_vert_t *v = verts;

		h.kind = i ? RM_MARK_BULLET : RM_MARK_BLASTER;
		memset(&m, 0, sizeof(m));
		m.time = 10.0f;
		m.kind = h.kind;
		T_REQUIRE(rm_mark_clip(&h, angle, &floor_face[0][0], 3, 4, up, &m, 1) > 0);
		rm_marks_clear(&ring);
		T_REQUIRE(rm_marks_add(&ring, &m, 1));
		rm_mark_basis(h.normal, angle, right, upv);
		T_REQUIRE(rm_marks_emit(&ring, 10.0f + RM_MARK_GLOW / 4.0f, eye, verts, RM_MARK_VERTS) == m.nv);
		/* the light of the map along the mark's axes, whatever its turn */
		T_CHECK(fabsf(v->light[0] - (RM_MARK_LIGHT_X * right[0] + RM_MARK_LIGHT_Y * right[1] + RM_MARK_LIGHT_Z * right[2])) < 1e-6f);
		T_CHECK(fabsf(v->light[1] - (RM_MARK_LIGHT_X * upv[0] + RM_MARK_LIGHT_Y * upv[1] + RM_MARK_LIGHT_Z * upv[2])) < 1e-6f);
		T_CHECK(fabsf(v->light[0] * v->light[0] + v->light[1] * v->light[1] -
					(RM_MARK_LIGHT_X * RM_MARK_LIGHT_X + RM_MARK_LIGHT_Y * RM_MARK_LIGHT_Y)) < 1e-5f);
		/* from the vertex to the eye */
		T_CHECK(fabsf(v->view[2] - (eye[2] - v->pos[2])) < 1e-5f);
		T_CHECK(fabsf(v->view[0] * right[0] + v->view[1] * upv[0] - (eye[0] - v->pos[0])) < 1e-4f);
		T_CHECK(i ? (v->glow == 0.0f) : (fabsf(v->glow - 0.75f) < 1e-5f));
		T_REQUIRE(rm_marks_emit(&ring, 10.0f + RM_MARK_GLOW + 0.1f, eye, verts, RM_MARK_VERTS) == m.nv);
		T_CHECK(v->glow == 0.0f);
	}

	T_CHECK(fabsf(RM_MARK_LIGHT_X * RM_MARK_LIGHT_X + RM_MARK_LIGHT_Y * RM_MARK_LIGHT_Y + RM_MARK_LIGHT_Z * RM_MARK_LIGHT_Z - 1.0f) < 1e-3f);
}

/* the fragment's arithmetic (rm_marks.metal): the picture's colour, its alpha times the mark's share */
TEST(rm_marks_fragment_blend)
{
	mtl_rgba_t t = { 0.1f, 0.2f, 0.3f, 0.8f }, c;

	c = mtl_mark_color(t, 0.5f);
	T_CHECK(c.r == 0.1f && c.g == 0.2f && c.b == 0.3f && fabsf(c.a - 0.4f) < 1e-6f);
	c = mtl_mark_color(t, 0.0f);
	T_CHECK(c.a == 0.0f);
	c = mtl_mark_color(t, 7.0f);
	T_CHECK(c.a == 0.8f);
	c = mtl_mark_color(t, -1.0f);
	T_CHECK(c.a == 0.0f);

	/* the wall's colour under a mark: what the blend leaves */
	T_CHECK(fabsf(mtl_mark_under(0.6f, 0.1f, 0.5f) - 0.35f) < 1e-6f);
	T_CHECK(mtl_mark_under(0.6f, 0.1f, 0.0f) == 0.6f);
}

/* the picture's depth at a texel of a dent's tile, 0 to 1, and the one light there on a wall (mtl_mark_lit) */
static float
t_depth(int tile, int x, int y)
{
	return (float)t_texel(0, tile + RM_MARK_COLS * 4, x, y)[2] / 255.0f;
}

static float
t_lit_at(int tile, int x, int y, const float *light)
{
	const unsigned char *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);

	return mtl_mark_lit(((float)r[0] / 255.0f - MTL_MARK_LEVEL) * MTL_MARK_RELIEF,
			((float)r[1] / 255.0f - MTL_MARK_LEVEL) * MTL_MARK_RELIEF, light[0], light[1]);
}

/* a texel's place in its tile's own measure, -1 to 1, as rm_marks.metal's rm_mark_at has it */
static float
t_u(int x)
{
	return ((float)x + 0.5f) / (float)RM_MARK_TILE * 2.0f - 1.0f;
}

static float
t_v(int y)
{
	return 1.0f - ((float)y + 0.5f) / (float)RM_MARK_TILE * 2.0f;
}

/*
 * TASK436: on a wall that shows its material (r_detail) a dent is the plate bent, and what stands out is the light
 * and dark of its slope: MTL_MARK_BEND times as strong as on a plain wall, within its bounds, and each bowl of the
 * picture has a side at half the wall or darker and one at half as bright again or more.
 */
TEST(rm_marks_a_dent_on_a_wall_with_detail_bends_the_plate)
{
	static const float lits[] = { -5.0f, 0.0f, 0.4f, 1.0f, 1.3f, 2.0f, 9.0f };
	float light[2], last = 0.0f;
	int tile, x, y;
	size_t i;

	rm_mark_texture(pic[0]);
	/* a level place and a dent worn away are the wall */
	T_CHECK(mtl_mark_bend(1.0f, 1.0f, MTL_MARK_BEND) == 1.0f && mtl_mark_bend(0.2f, 0.0f, MTL_MARK_BEND) == 1.0f);
	/* the slope's light, MTL_MARK_BEND times a plain wall's (mtl_mark_dent without its burnt edge), by what is left of the dent */
	T_CHECK(MTL_MARK_BEND >= 2.0f);
	T_CHECK(fabsf((mtl_mark_bend(1.3f, 1.0f, MTL_MARK_BEND) - 1.0f) -
				MTL_MARK_BEND * (mtl_mark_dent(1.3f, 0.0f, 1.0f) - 1.0f)) < 1e-6f);
	T_CHECK(fabsf((mtl_mark_bend(0.8f, 0.5f, MTL_MARK_BEND) - 1.0f) -
				0.5f * MTL_MARK_BEND * (mtl_mark_dent(0.8f, 0.0f, 1.0f) - 1.0f)) < 1e-6f);

	/* darker towards the light and lighter away from it, within its bounds whatever the slope */
	for (i = 0; i < sizeof(lits) / sizeof(lits[0]); i++)
	{
		const float b = mtl_mark_bend(lits[i], 1.0f, MTL_MARK_BEND);

		T_CHECK((b >= MTL_MARK_BEND_MIN) && (b <= MTL_MARK_BEND_MAX) && (b >= last));
		last = b;
	}

	T_CHECK(mtl_mark_bend(-5.0f, 1.0f, MTL_MARK_BEND) == MTL_MARK_BEND_MIN);
	T_CHECK(mtl_mark_bend(9.0f, 1.0f, MTL_MARK_BEND) == MTL_MARK_BEND_MAX);
	T_CHECK(mtl_mark_bend(NAN, 1.0f, MTL_MARK_BEND) == MTL_MARK_BEND_MIN);
	T_CHECK((MTL_MARK_BEND_MIN >= 0.3f) && (MTL_MARK_BEND_MAX <= 2.0f));   /* no black side, no white one */
	/* a graze bends the plate less, and so does a dent where the trace lights its tilt */
	T_CHECK(fabsf((mtl_mark_bend(0.5f, 1.0f, MTL_MARK_BEND * MTL_MARK_BEND_GRAZE) - 1.0f) -
				MTL_MARK_BEND_GRAZE * (mtl_mark_bend(0.5f, 1.0f, MTL_MARK_BEND) - 1.0f)) < 1e-6f);
	T_CHECK((MTL_MARK_BEND_GRAZE < 0.5f) && (MTL_MARK_BEND_TRACED <= 0.5f) && (MTL_MARK_BEND_TRACED > 0.0f));

	/* the scraped metal's highlight is narrow: all of it at one angle of the slope to the light, none a little beside */
	T_CHECK(mtl_mark_glint(1.2f) == 1.0f && mtl_mark_glint(1.0f) == 0.0f && mtl_mark_glint(1.4f) == 0.0f && mtl_mark_glint(NAN) == 0.0f);
	T_CHECK(fabsf(mtl_mark_glint(1.245f) - 0.5f) < 1e-4f && fabsf(mtl_mark_glint(1.155f) - 0.5f) < 1e-4f);

	t_wall_light(0.0f, light);

	for (tile = 0; tile < 2 * RM_MARK_VARIANTS; tile++)
	{
		float lo = 9.0f, hi = 0.0f;

		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				if (t_depth(tile, x, y) > 0.0f)
				{
					const float b = mtl_mark_bend(t_lit_at(tile, x, y, light), 1.0f, MTL_MARK_BEND);

					lo = fminf(lo, b);
					hi = fmaxf(hi, b);
				}
			}
		}

		T_CHECK((lo <= 0.5f) && (hi >= 1.5f));
	}
}

/*
 * The wall's own fine relief in the bowl keeps a third of what it is: a highlight and a clean scratch of what they
 * are lighter than the plate's band, a bump's shadow of what it is darker. Rust and a hole are dark by what they are
 * and stay; within the band nothing changes, so a dent has no ring and no disc of another colour.
 */
TEST(rm_marks_a_dent_calms_the_walls_relief_in_its_bowl)
{
	const float ref = 0.9f, lo = 1.0f / MTL_MARK_BAND;
	float x, last = 0.0f;

	/* within the band: the wall as it is, to the last bit */
	T_CHECK(mtl_mark_calm(ref, ref, 0.0f, 1.0f) == 1.0f && mtl_mark_calm(ref * 1.29f, ref, 0.0f, 1.0f) == 1.0f);
	T_CHECK(mtl_mark_calm(ref * 0.78f, ref, 0.0f, 1.0f) == 1.0f);
	T_CHECK(fabsf(MTL_MARK_CALM - 1.0f / 3.0f) < 1e-6f);
	/* a highlight three times the plate: a third of what it has over the band is left */
	T_CHECK(fabsf(mtl_mark_calm(ref * 3.0f, ref, 0.0f, 1.0f) * 3.0f - (MTL_MARK_BAND + (3.0f - MTL_MARK_BAND) * MTL_MARK_CALM)) < 1e-5f);
	/* a bump's shadow on the metal, and the same on rust, which stays */
	T_CHECK(fabsf(mtl_mark_calm(ref * 0.4f, ref, 0.0f, 1.0f) * 0.4f - (lo - (lo - 0.4f) * MTL_MARK_CALM)) < 1e-5f);
	T_CHECK(mtl_mark_calm(ref * 0.4f, ref, 1.0f, 1.0f) == 1.0f);
	/* a hole has no metal to show, and a place outside the bowl is the wall */
	T_CHECK(mtl_mark_calm(ref * 0.1f, ref, 0.0f, 1.0f) == 1.0f && mtl_mark_calm(0.0f, ref, 0.0f, 1.0f) == 1.0f);
	T_CHECK(mtl_mark_calm(ref * 3.0f, ref, 0.0f, 0.0f) == 1.0f && mtl_mark_calm(ref * 0.4f, ref, 0.0f, 0.0f) == 1.0f);
	T_CHECK(fabsf(mtl_mark_calm(ref * 3.0f, ref, 0.0f, 0.5f) - 0.5f * (1.0f + mtl_mark_calm(ref * 3.0f, ref, 0.0f, 1.0f))) < 1e-6f);
	/* no plate: nothing is divided by nothing */
	T_CHECK(isfinite(mtl_mark_calm(0.5f, 0.0f, 0.0f, 1.0f)) && isfinite(mtl_mark_calm(0.0f, 0.0f, 0.0f, 1.0f)));

	/* what is lighter on the wall stays lighter in the bowl, without a step */
	for (x = 0.02f; x < 4.0f; x += 0.01f)
	{
		const float y = x * mtl_mark_calm(ref * x, ref, 0.0f, 1.0f);

		T_CHECK(y > last);
		T_CHECK(y - last < 0.04f);
		last = y;
	}

	/* rust is redder than the plate by more than a panel's own warmth; grey metal, a warmer panel and a highlight are not */
	T_CHECK(mtl_mark_rusty(0.5f, 0.15f, 0.95f, 0.3f, 0.3f, 0.9f) == 1.0f);
	T_CHECK(mtl_mark_rusty(0.3f, 0.3f, 0.9f, 0.3f, 0.3f, 0.9f) == 0.0f && mtl_mark_rusty(0.9f, 0.9f, 2.7f, 0.3f, 0.3f, 0.9f) == 0.0f);
	T_CHECK(mtl_mark_rusty(0.324f, 0.276f, 0.9f, 0.3f, 0.3f, 0.9f) == 0.0f);
	T_CHECK(mtl_mark_rusty(0.33f, 0.27f, 0.9f, 0.33f, 0.27f, 0.9f) == 0.0f);   /* a plate that is brown itself */
	T_CHECK(mtl_mark_rusty(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) == 0.0f);
}

/*
 * Bare plate is only where the bullet touched: the deepest part of the bowl, a third of it or less by area, with an
 * edge that the grain breaks. Measured on the picture's own bowls, for marks of several numbers.
 */
TEST(rm_marks_a_dent_is_scraped_bare_only_in_its_middle)
{
	static const float seeds[] = { 0.0f, 3.7f, 9.1f, 15.9f };
	int tile, x, y;
	size_t k;

	rm_mark_texture(pic[0]);
	/* at the grain's mean the edge is at MTL_MARK_CORE of the bowl's depth; the grain moves it by half of MTL_MARK_RAGGED */
	T_CHECK(fabsf(mtl_mark_scraped(MTL_MARK_CORE * MTL_MARK_DEEP, 0.5f)) < 1e-6f);
	T_CHECK(fabsf(mtl_mark_scraped(MTL_MARK_CORE * MTL_MARK_DEEP, 1.0f) - 0.5f * MTL_MARK_RAGGED) < 1e-6f);
	/* the rim is never bare, the deepest place always */
	T_CHECK(mtl_mark_scraped(0.0f, 1.0f) < 0.0f && mtl_mark_scraped(MTL_MARK_DEEP, 0.0f) > 0.0f);
	T_CHECK((MTL_MARK_CORE >= 2.0f / 3.0f) && (MTL_MARK_RAGGED < MTL_MARK_CORE));

	/* the grain: 0 to 1, the grid's own value at its points, no step between them */
	for (k = 0; k < 400; k++)
	{
		const float gx = (float)k * 0.173f - 20.0f, gy = (float)k * 0.031f + 2.0f;
		const float g = mtl_mark_grain(gx, gy), r = mtl_mark_ragged(gx * 0.05f, gy * 0.05f, 5.0f);

		T_CHECK((g >= 0.0f) && (g <= 1.0f) && (r >= 0.0f) && (r <= 1.0f));
		T_CHECK(fabsf(mtl_mark_grain(gx + 0.001f, gy) - g) < 0.01f);
	}

	T_CHECK(mtl_mark_grain(3.0f, -7.0f) == mtl_mark_hash(3.0f, -7.0f));
	T_CHECK(fabsf(mtl_mark_grain(3.5f, -7.0f) - 0.5f * (mtl_mark_hash(3.0f, -7.0f) + mtl_mark_hash(4.0f, -7.0f))) < 1e-5f);
	T_CHECK(fabsf(mtl_mark_grain(3.0f, -6.5f) - 0.5f * (mtl_mark_hash(3.0f, -7.0f) + mtl_mark_hash(3.0f, -6.0f))) < 1e-5f);
	T_CHECK(mtl_mark_hash(3.0f, -7.0f) != mtl_mark_hash(4.0f, -7.0f));

	for (tile = 0; tile < 2 * RM_MARK_VARIANTS; tile++)
	{
		for (k = 0; k < sizeof(seeds) / sizeof(seeds[0]); k++)
		{
			long bowl = 0, bare = 0, edge = 0;

			for (y = 0; y < RM_MARK_TILE; y++)
			{
				for (x = 0; x < RM_MARK_TILE; x++)
				{
					const float d = t_depth(tile, x, y);
					const int in = mtl_mark_scraped(d, mtl_mark_ragged(t_u(x), t_v(y), seeds[k])) > 0.0f;

					bowl += d > 0.0f;
					bare += in;
					/* only the deep part, and broken: beside a bare texel there are others that are not */
					T_CHECK(!in || (d >= (MTL_MARK_CORE - 0.5f * MTL_MARK_RAGGED) * MTL_MARK_DEEP));
					edge += in && (x > 0) && !(mtl_mark_scraped(t_depth(tile, x - 1, y),
								mtl_mark_ragged(t_u(x - 1), t_v(y), seeds[k])) > 0.0f);
				}
			}

			T_CHECK((bowl > 400) && (bare * 3 <= bowl) && (bare * 12 >= bowl) && (edge >= 8));
		}
	}
}

/*
 * A graze on such a wall is a narrow scratch of bare plate with a thin dark edge, thin where the bullet touched down
 * and three times as wide where it left: a small part of what the picture's groove covers.
 */
TEST(rm_marks_a_graze_on_a_wall_with_detail_is_a_narrow_scratch)
{
	const int tile = RM_MARK_TILES - 2 * RM_MARK_GRAZES;   /* a bullet's first graze */
	const mtl_rgba_t wall = { 0.3f, 0.3f, 0.3f, 1.0f }, plate = { 0.3f, 0.3f, 0.3f, 1.0f };
	mtl_rgba_t c;
	long inside = 0, groove = 0;
	float u;
	int x, y;

	rm_mark_texture(pic[0]);

	/* along its middle line it is bare, from where the bullet touched down to where it left */
	for (u = -0.7f; u <= 0.34f; u += 0.01f)
	{
		T_CHECK(mtl_mark_scratch(u, 0.0f, 0.5f) < 0.0f && mtl_mark_scratch(u, 0.0f, 0.0f) < 0.0f);
		T_CHECK(mtl_mark_scratch(u, 0.07f, 1.0f) > 0.0f && mtl_mark_scratch(u, -0.07f, 1.0f) > 0.0f);   /* narrow */
	}

	/* its half width, at the grain's mean: three times as much at the end as at the start; and it ends */
	T_CHECK(fabsf(mtl_mark_scratch(-0.7f, 0.0f, 0.5f) + 0.018f) < 1e-6f && fabsf(mtl_mark_scratch(0.3f, 0.0f, 0.5f) + 0.053f) < 1e-6f);
	T_CHECK(mtl_mark_scratch(0.42f, 0.0f, 1.0f) > 0.0f && mtl_mark_scratch(-0.74f, 0.0f, 1.0f) > 0.0f);
	T_CHECK(mtl_mark_scratch(NAN, 0.0f, 0.5f) != 0.0f);

	for (y = 0; y < RM_MARK_TILE; y++)
	{
		for (x = 0; x < RM_MARK_TILE; x++)
		{
			inside += mtl_mark_scratch(t_u(x), t_v(y), mtl_mark_grain(t_u(x) * 11.0f, 0.0f)) < 0.0f;
			groove += t_texel(0, tile, x, y)[3] > 127;
		}
	}

	T_CHECK((inside > 40) && (inside * 4 <= groove));

	/* a short scratch beside a dent: how far a place is from it */
	T_CHECK(mtl_mark_stroke(0.2f, 0.0f, 1.0f, 0.0f, 0.1f, 0.4f) == 0.0f);
	T_CHECK(fabsf(mtl_mark_stroke(0.2f, 0.03f, 1.0f, 0.0f, 0.1f, 0.4f) - 0.03f) < 1e-6f);
	T_CHECK(fabsf(mtl_mark_stroke(0.7f, 0.4f, 1.0f, 0.0f, 0.1f, 0.4f) - 0.5f) < 1e-6f);    /* beyond its end */
	T_CHECK(fabsf(mtl_mark_stroke(0.0f, 0.0f, 0.0f, 1.0f, 0.1f, 0.4f) - 0.1f) < 1e-6f);    /* before its start */
	T_CHECK(MTL_MARK_HAIR < 0.02f);

	/* the scratch is the plate's fresh metal, and its edge is darker than the wall by MTL_MARK_EDGE */
	c = mtl_mark_plated(wall, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.3f * MTL_MARK_FRESH) < 1e-6f && c.r == c.g && c.g == c.b && c.a == 1.0f);
	c = mtl_mark_plated(wall, plate, MTL_MARK_GREY, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.3f * (1.0f - MTL_MARK_EDGE)) < 1e-6f && (MTL_MARK_EDGE <= 0.5f));
}

/*
 * The scraped middle is no flat patch with a cut edge: the wall's own brushed metal shows through it, its scratches
 * and its brightness, without the rust and with half of the dark film; it is as bright as the plate, a third darker
 * than the first look's; and its edge breaks up over two to three texels of the wall's detail.
 */
TEST(rm_marks_the_scraped_middle_is_the_walls_brushed_metal)
{
	const mtl_rgba_t plate = { 0.3f, 0.3f, 0.3f, 1.0f }, scratch = { 0.45f, 0.45f, 0.45f, 1.0f }, film = { 0.24f, 0.24f, 0.24f, 1.0f };
	const mtl_rgba_t rust = { 0.5f, 0.3f, 0.15f, 1.0f };
	const float band = 0.025f;
	mtl_rgba_t c;
	float d, last = 0.0f;

	T_CHECK(mtl_mark_brushed(1.0f, 0.0f) == 1.0f && mtl_mark_brushed(1.4f, 0.0f) == 1.4f);
	T_CHECK(fabsf(mtl_mark_brushed(0.6f, 0.0f) - (1.0f - 0.4f * MTL_MARK_FILM)) < 1e-6f && (MTL_MARK_FILM <= 0.5f));
	T_CHECK(mtl_mark_brushed(0.5f, 1.0f) == 1.0f && mtl_mark_brushed(1.4f, 1.0f) == 1.0f);
	T_CHECK(MTL_MARK_FRESH <= 1.5f * 0.7f);

	/* a clean scratch of the wall under the scraped metal is as much lighter there; the film half as much darker */
	c = mtl_mark_plated(scratch, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.45f * MTL_MARK_FRESH) < 1e-6f && c.r == c.g && c.g == c.b);
	c = mtl_mark_plated(film, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.27f * MTL_MARK_FRESH) < 1e-6f);
	/* rust: the plate's own colour and brightness, no rust left */
	c = mtl_mark_plated(rust, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.3f * MTL_MARK_FRESH) < 1e-6f && c.r == c.g && c.g == c.b);
	/* where the trace lights the place, the scratch makes the scraped metal no lighter than the plate; the film darkens it still */
	c = mtl_mark_plated(scratch, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH_TRACED);
	T_CHECK(fabsf(c.r - 0.3f * MTL_MARK_FRESH) < 1e-6f);
	c = mtl_mark_plated(film, plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH_TRACED);
	T_CHECK(fabsf(c.r - 0.27f * MTL_MARK_FRESH) < 1e-6f);
	/* and half scraped, half of each */
	c = mtl_mark_plated(rust, plate, MTL_MARK_GREY, 0.0f, 0.5f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.5f * (0.5f + 0.3f * MTL_MARK_FRESH)) < 1e-6f && fabsf(c.b - 0.5f * (0.15f + 0.3f * MTL_MARK_FRESH)) < 1e-6f);

	/* the edge: at it the grain decides, half of the places at the grain's mean; well inside all is bare, well outside none */
	T_CHECK(mtl_mark_broken(0.0f, band, 0.5f) == 0.5f && mtl_mark_broken(0.0f, band, 1.0f) == 1.0f && mtl_mark_broken(0.0f, band, 0.0f) == 0.0f);
	T_CHECK(mtl_mark_broken(1.31f * band, band, 0.0f) == 1.0f && mtl_mark_broken(1.29f * band, band, 0.0f) < 1.0f);
	T_CHECK(mtl_mark_broken(-1.31f * band, band, 1.0f) == 0.0f && mtl_mark_broken(-1.29f * band, band, 1.0f) > 0.0f);
	/* so with a band of one texel the grain breaks the edge up over 2 to 3 of them */
	T_CHECK((1.0f + MTL_MARK_BREAK >= 2.0f) && (1.0f + MTL_MARK_BREAK <= 3.0f));
	T_CHECK(isfinite(mtl_mark_broken(0.1f, 0.0f, 0.5f)) && mtl_mark_broken(NAN, band, 0.5f) == 0.0f);

	for (d = -0.05f; d < 0.05f; d += 0.001f)
	{
		const float x = mtl_mark_broken(d, band, 0.3f);

		T_CHECK((x >= last) && (x - last < 0.05f));
		last = x;
	}
}

/*
 * The place keeps the wall's colour: rust stays rust in the bowl. And it is neither a black dot nor a white patch,
 * however many dents lie on one another: never darker than MTL_MARK_PLATE_DARK times the plate, never lighter than
 * MTL_MARK_PLATE_LIGHT times it, unless the wall itself was.
 */
TEST(rm_marks_dents_on_a_wall_with_detail_are_neither_black_nor_white)
{
	static const mtl_rgba_t walls[] = { { 0.5f, 0.3f, 0.15f, 1.0f }, { 0.3f, 0.3f, 0.3f, 1.0f }, { 0.02f, 0.02f, 0.02f, 1.0f },
		{ 1.0f, 1.0f, 0.9f, 1.0f }, { 0.12f, 0.07f, 0.04f, 1.0f } };
	const mtl_rgba_t plate = { 0.33f, 0.3f, 0.27f, 1.0f };
	const float ps = 0.9f;
	mtl_rgba_t c;
	size_t w;
	int i, how;

	/* the bounds themselves */
	T_CHECK(fabsf(mtl_mark_held(0.01f, 0.9f, ps) * 0.01f - MTL_MARK_PLATE_DARK * ps) < 1e-6f);
	T_CHECK(fabsf(mtl_mark_held(9.0f, 0.9f, ps) * 9.0f - MTL_MARK_PLATE_LIGHT * ps) < 1e-5f);
	T_CHECK(mtl_mark_held(0.9f, 0.9f, ps) == 1.0f && mtl_mark_held(0.5f, 0.9f, ps) == 1.0f);
	T_CHECK(fabsf(mtl_mark_held(0.01f, 0.06f, ps) * 0.01f - 0.06f) < 1e-6f);   /* a place that was darker: as dark as it was */
	T_CHECK(fabsf(mtl_mark_held(9.0f, 2.8f, ps) * 9.0f - 2.8f) < 1e-5f);       /* and one that was lighter */
	T_CHECK(isfinite(mtl_mark_held(0.0f, 0.0f, 0.0f)));
	T_CHECK((MTL_MARK_PLATE_DARK >= 0.2f) && (MTL_MARK_PLATE_LIGHT * MTL_MARK_PLATE_DARK < 0.5f));

	/* rust in a bowl, on a level place of it: the wall's own colour, to the last bit */
	c = mtl_mark_plated(walls[0], plate, MTL_MARK_GREY, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(c.r == walls[0].r && c.g == walls[0].g && c.b == walls[0].b);
	/* and on its slopes darker and lighter, in the same colour */
	c = mtl_mark_plated(walls[0], plate, MTL_MARK_GREY, 1.0f, 0.0f, 0.0f, 0.5f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - 0.25f) < 1e-6f && fabsf(c.g - 0.15f) < 1e-6f && fabsf(c.b - 0.075f) < 1e-6f);
	/* a highlight of the wall in the bowl: calmed, so the bowl's own light shows */
	c = mtl_mark_plated(walls[3], plate, MTL_MARK_GREY, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
	T_CHECK(fabsf(c.r - (MTL_MARK_BAND + (2.9f / ps - MTL_MARK_BAND) * MTL_MARK_CALM) * ps / 2.9f) < 1e-5f && (c.r < 0.65f));

	/* 30 dents on one place, each at the darkest and at the lightest its slope, its scraped middle and its highlight make */
	for (w = 0; w < sizeof(walls) / sizeof(walls[0]); w++)
	{
		const float ws = walls[w].r + walls[w].g + walls[w].b;

		for (how = 0; how < 4; how++)
		{
			c = walls[w];

			for (i = 0; i < 30; i++)
			{
				c = mtl_mark_plated(c, plate, (how & 2) ? 0.42f : 0.34f, 1.0f, (how & 2) ? 1.0f : 0.0f, (how & 1) ? 0.0f : 1.0f,
						(how & 1) ? MTL_MARK_BEND_MAX : MTL_MARK_BEND_MIN, (how & 1) ? 1.0f : 0.0f, MTL_MARK_BRUSH);
				T_CHECK(c.r + c.g + c.b >= fminf(MTL_MARK_PLATE_DARK * ps, ws) - 1e-5f);
				T_CHECK(c.r + c.g + c.b <= fmaxf(MTL_MARK_PLATE_LIGHT * ps, ws) + 1e-5f);
				T_CHECK((c.r <= 1.0f) && (c.g <= 1.0f) && (c.b <= 1.0f) && (c.r >= 0.0f) && (c.b >= 0.0f));
			}
		}
	}
}

/*
 * TASK436 on TASK429's grates: a wall with detail can have holes. The gap between two slats, which the wall's picture
 * paints nearly black, keeps its pixel under a dent, whose scraped metal would hang in the air there; the slat beside
 * it takes the dent whole, and a place between the two takes its share (mtl_mark_solid).
 */
TEST(rm_marks_a_dent_on_a_wall_with_detail_leaves_a_hole_alone)
{
	const mtl_rgba_t plate = { 0.42f, 0.40f, 0.38f, 1.0f }, slat = { 0.30f, 0.26f, 0.22f, 1.0f };
	const mtl_rgba_t gap = { 0.02f, 0.03f, 0.01f, 1.0f }, rim = { 0.07f, 0.06f, 0.05f, 1.0f };
	const mtl_rgba_t walls[3] = { gap, rim, slat };
	int i, k;

	for (i = 0; i < 3; i++)
	{
		const float solid = mtl_mark_solid(walls[i].r, walls[i].g, walls[i].b);
		/* scraped bare, and bent by the bowl: both in the gap are what the fault drew */
		const mtl_rgba_t bare = mtl_mark_plated(walls[i], plate, MTL_MARK_GREY, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, MTL_MARK_BRUSH);
		const mtl_rgba_t bent = mtl_mark_plated(walls[i], plate, MTL_MARK_GREY, 1.0f, 0.0f, 0.0f, 2.0f, 0.0f, MTL_MARK_BRUSH);
		const mtl_rgba_t dents[2] = { bare, bent };

		T_CHECK(solid == ((i == 0) ? 0.0f : ((i == 2) ? 1.0f : solid)) && ((i != 1) || ((solid > 0.1f) && (solid < 0.9f))));
		T_CHECK(bare.r > walls[i].r);   /* the control: the dent's colour is another than the wall's */

		for (k = 0; k < 2; k++)
		{
			const mtl_rgba_t c = mtl_mark_laid(walls[i], dents[k], 1.0f), half = mtl_mark_laid(walls[i], dents[k], 0.5f);
			const mtl_rgba_t out = mtl_mark_laid(walls[i], dents[k], 0.0f);

			T_CHECK(fabsf(c.r - (walls[i].r + (dents[k].r - walls[i].r) * solid)) < 1e-6f);
			T_CHECK(fabsf(c.g - (walls[i].g + (dents[k].g - walls[i].g) * solid)) < 1e-6f);
			T_CHECK(fabsf(c.b - (walls[i].b + (dents[k].b - walls[i].b) * solid)) < 1e-6f);
			T_CHECK(fabsf(half.r - 0.5f * (walls[i].r + c.r)) < 1e-6f);
			T_CHECK((out.r == walls[i].r) && (out.g == walls[i].g) && (out.b == walls[i].b) && (c.a == 1.0f));

			if (i == 0)
			{
				T_CHECK((c.r == gap.r) && (c.g == gap.g) && (c.b == gap.b));   /* the gap, to the bit */
			}

			if (i == 2)
			{
				T_CHECK((c.r == dents[k].r) && (c.g == dents[k].g) && (c.b == dents[k].b));
			}
		}
	}
}

/* ---- TASK449: a mark on a screen's glass -------------------------------------------------- */

static const mtl_rgba_t t_glass = { MTL_GB_SCREEN_GLASS_R, MTL_GB_SCREEN_GLASS_G, MTL_GB_SCREEN_GLASS_B, 1.0f };

/* a texel of a screen's picture as its glass has it */
static mtl_rgba_t
t_screen(float r, float g, float b)
{
	const mtl_rgba_t t = { r, g, b, 1.0f };

	return mtl_gb_screen(t);
}

/*
 * No bare metal and no glow: under a mark the display only loses light. In the dead spot it is out, to the glass that
 * nothing lights; soot dims it; and no part of a mark makes a lit place lighter, whatever the three are.
 */
TEST(rm_marks_on_glass_the_display_only_loses_light)
{
	static const float lit[][3] = { { 1, 1, 1 }, { 0.9f, 0.1f, 0.05f }, { 0.1f, 0.8f, 0.2f }, { 0.45f, 0.45f, 0.5f }, { 0.2f, 0.5f, 1.0f },
		{ 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };   /* and signs of one colour, whose other two are darker than the unlit glass */
	size_t i;
	int a, b, c;

	for (i = 0; i < sizeof(lit) / sizeof(lit[0]); i++)
	{
		const mtl_rgba_t w = t_screen(lit[i][0], lit[i][1], lit[i][2]);
		const mtl_rgba_t out = mtl_mark_glass(w, t_glass, 1.0f, 0.0f, 0.0f), soot = mtl_mark_glass(w, t_glass, 0.0f, 0.0f, 1.0f);
		const mtl_rgba_t same = mtl_mark_glass(w, t_glass, 0.0f, 0.0f, 0.0f);

		T_CHECK(w.r + w.g + w.b > 0.5f);   /* the control: it is lit */
		T_CHECK((same.r == w.r) && (same.g == w.g) && (same.b == w.b));
		T_CHECK((out.r <= t_glass.r) && (out.g <= t_glass.g) && (out.b <= t_glass.b));
		T_CHECK(fabsf(soot.r + soot.g + soot.b - (1.0f - MTL_MARK_GLASS_SOOT) * (w.r + w.g + w.b)) < 0.03f);

		for (a = 0; a <= 4; a++)
		{
			for (b = 0; b <= 4; b++)
			{
				for (c = 0; c <= 4; c++)
				{
					const mtl_rgba_t m = mtl_mark_glass(w, t_glass, (float)a / 4.0f, (float)b / 4.0f, (float)c / 4.0f);
					/* a channel that the picture leaves dark is the unlit glass, and a crack's edge there is as pale as on black glass */
					const float top[3] = { fmaxf(w.r, t_glass.r * MTL_MARK_CRACK_PALE), fmaxf(w.g, t_glass.g * MTL_MARK_CRACK_PALE),
						fmaxf(w.b, t_glass.b * MTL_MARK_CRACK_PALE) };

					T_CHECK((m.r <= top[0]) && (m.g <= top[1]) && (m.b <= top[2]) && (m.r >= 0.0f) && (m.g >= 0.0f) && (m.b >= 0.0f));
					T_CHECK(m.r + m.g + m.b <= w.r + w.g + w.b + 1e-6f);   /* never more light than the display had there */

					if (b == 0)
					{
						T_CHECK((m.r <= w.r) && (m.g <= w.g) && (m.b <= w.b));   /* and beside a crack, no colour more than it had */
					}
				}
			}
		}
	}
}

/*
 * It is seen on black glass and on a lit sign. A crack on a lit sign is a dark line, and the dead spot a dark place;
 * on black glass the dead spot cannot be seen, darker than black is nothing, so there a crack is its pale broken
 * edge: lighter than the glass round it, and far below any part of a display that is lit.
 */
TEST(rm_marks_on_glass_a_crack_shows_on_black_glass_and_on_a_lit_sign)
{
	const mtl_rgba_t sign = t_screen(0.9f, 0.75f, 0.2f), dim = t_screen(MTL_GB_SCREEN_HI, MTL_GB_SCREEN_HI, MTL_GB_SCREEN_HI);
	const mtl_rgba_t black = t_screen(0.0f, 0.0f, 0.0f), dark = t_screen(0.08f, 0.08f, 0.08f);
	const mtl_rgba_t blacks[2] = { black, dark };
	mtl_rgba_t c;
	int i;

	c = mtl_mark_glass(sign, t_glass, 0.0f, 1.0f, 0.0f);
	T_CHECK(c.r + c.g + c.b < 0.2f * (sign.r + sign.g + sign.b));
	c = mtl_mark_glass(sign, t_glass, 1.0f, 0.0f, 0.0f);
	T_CHECK(c.r + c.g + c.b < 0.05f * (sign.r + sign.g + sign.b));

	for (i = 0; i < 2; i++)
	{
		const float was = blacks[i].r + blacks[i].g + blacks[i].b;

		T_CHECK(was < 0.12f);   /* the control: nothing is lit there */
		c = mtl_mark_glass(blacks[i], t_glass, 1.0f, 0.0f, 0.0f);
		T_CHECK((c.r + c.g + c.b <= was) && (was - (c.r + c.g + c.b) < 0.07f));   /* the dead spot alone: next to nothing */
		c = mtl_mark_glass(blacks[i], t_glass, 1.0f, 1.0f, 0.0f);
		T_CHECK(c.r + c.g + c.b > 2.5f * was);                                    /* the crack in it: seen */
		T_CHECK(c.r + c.g + c.b < 0.4f * (dim.r + dim.g + dim.b));                /* and below the dimmest place that is lit */
		T_CHECK((c.b > c.r) && (c.r > 0.0f));                                     /* the glass's cool grey, no metal */
	}
}

/* how many cracks a walk round the middle crosses, at the distance rad from it */
static int
t_cracks(float seed, float reach, float rad)
{
	int i, n = 0, in, was = mtl_mark_crack(rad, 0.0f, seed, reach) < MTL_MARK_CRACK_WIDE;

	for (i = 1; i <= 7200; i++)
	{
		const float a = 6.2831853f * (float)i / 7200.0f;

		in = mtl_mark_crack(rad * cosf(a), rad * sinf(a), seed, reach) < MTL_MARK_CRACK_WIDE;
		n += in && !was;
		was = in;
	}

	return n;
}

/*
 * The shape: MTL_MARK_CRACKS cracks from the middle, apart from each other, each mark's at its own angles; a bullet's
 * end inside its tile, a blast's run on to the tile's edge. The dead spot is a star and no dot: along a crack it
 * reaches more than three times as far as between two.
 */
TEST(rm_marks_on_glass_the_cracks_are_a_star_and_no_dot)
{
	float seed, rad, along, between;
	int i, k;

	for (i = 0; i < 64; i++)
	{
		float longest = 0.0f, d0;

		seed = 0.25f * (float)i;
		T_EQ_INT(t_cracks(seed, MTL_MARK_CRACK_REACH, 0.3f), MTL_MARK_CRACKS);
		T_EQ_INT(t_cracks(seed, MTL_MARK_CRACK_REACH, 0.95f), 0);   /* a bullet's are its own tile's */
		T_EQ_INT(t_cracks(seed, 1.0f, 0.4f), MTL_MARK_CRACKS);
		T_CHECK(mtl_mark_crack(0.0f, 0.0f, seed, 1.0f) == 0.0f);

		for (rad = 0.0f; rad < 1.0f; rad += 0.01f)
		{
			longest = t_cracks(seed, 1.0f, rad) ? rad : longest;
		}

		T_CHECK(longest > 0.7f);   /* a blast's longest runs on over the glass */

		/* the dead spot: how far it reaches along a crack, and how far at the angle that is farthest from every crack */
		along = between = 1.0f;

		for (k = 0; k < 720; k++)
		{
			const float a = 6.2831853f * (float)k / 720.0f;
			float far = 0.0f;

			for (rad = 0.0f; rad < 0.6f; rad += 0.002f)
			{
				d0 = mtl_mark_crack(rad * cosf(a), rad * sinf(a), seed, MTL_MARK_CRACK_REACH);

				if (!(mtl_mark_star(d0, rad, 1.0f) > 0.0f))
				{
					break;
				}

				far = rad;
			}

			along = (k == 0) ? far : fmaxf(along, far);
			between = (k == 0) ? far : fminf(between, far);
		}

		T_CHECK((along > 0.9f * MTL_MARK_STAR) && (along <= MTL_MARK_STAR) && (between > 0.0f) && (along > 3.0f * between));
		/* a blast's is half as large, of a tile that is many times a bullet's */
		T_CHECK(mtl_mark_star(0.0f, 0.4f * MTL_MARK_STAR, 0.5f) > 0.0f);
		T_CHECK(!(mtl_mark_star(0.0f, 0.6f * MTL_MARK_STAR, 0.5f) > 0.0f));
	}

	T_CHECK(mtl_mark_crack(0.3f, 0.0f, 1.0f, 1.0f) != mtl_mark_crack(0.3f, 0.0f, 2.0f, 1.0f));   /* each mark's own */
}

/*
 * Ray traced lights such a wall by a tilt in two alphas, along two axes of the world. A dent writes its bowl's tilt
 * there: what the trace reads back is the wall's direction leaned by the bowl's slope, along the picture's axes as
 * rm_marks_emit gives them, on a wall, a floor and a slope, however the mark is turned.
 */
TEST(rm_marks_a_dent_tilts_what_the_trace_lights)
{
	static const float normals[][3] = { { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0.6f, 0, 0.8f }, { -0.48f, 0.64f, 0.6f } };
	static const float slopes[][2] = { { 0.3f, 0.0f }, { 0.0f, -0.25f }, { -0.2f, 0.35f }, { 0.0f, 0.0f } };
	size_t i, k;
	int a;

	for (i = 0; i < sizeof(normals) / sizeof(normals[0]); i++)
	{
		for (a = 0; a < 5; a++)
		{
			const mtl_detail_v3 n = MTL_DETAIL_V3(normals[i][0], normals[i][1], normals[i][2]), axis = mtl_detail_axis(n);
			float right[3], top[3], c, s;

			rm_mark_basis(normals[i], (float)a * 1.3f, right, top);
			c = right[0] * axis.x + right[1] * axis.y + right[2] * axis.z;
			s = top[0] * axis.x + top[1] * axis.y + top[2] * axis.z;

			for (k = 0; k < sizeof(slopes) / sizeof(slopes[0]); k++)
			{
				const float sx = slopes[k][0], sy = slopes[k][1], g = MTL_MARK_TILT;
				/* the bowl's surface there: the wall's direction leaned along the picture's right and up (mtl_mark_lit) */
				const mtl_detail_v3 want = MTL_DETAIL_UNIT(MTL_DETAIL_V3(n.x + g * (sx * right[0] + sy * top[0]),
							n.y + g * (sx * right[1] + sy * top[1]), n.z + g * (sx * right[2] + sy * top[2])));
				const mtl_detail_v3 got = mtl_detail_untilt(n, mtl_detail_pack(mtl_mark_tilt(sx, sy, c, s, 0), 0),
						mtl_detail_pack(mtl_mark_tilt(sx, sy, c, s, 1), 1));

				/* to a step of the packing, a 62nd along each axis */
				T_CHECK(fabsf(got.x - want.x) < 0.02f && fabsf(got.y - want.y) < 0.02f && fabsf(got.z - want.z) < 0.02f);
			}
		}
	}

	/* the wall's own bumps keep a third of their tilt in the bowl, all of it beside it, and a mark that has faded leaves them */
	T_CHECK(fabsf(mtl_mark_tilted(0.6f, 0.2f, 1.0f, 1.0f) - (0.6f * MTL_MARK_CALM + 0.2f)) < 1e-6f);
	T_CHECK(fabsf(mtl_mark_tilted(0.6f, 0.2f, 0.0f, 1.0f) - 0.8f) < 1e-6f);
	T_CHECK(mtl_mark_tilted(0.6f, 0.2f, 1.0f, 0.0f) == 0.6f);
	T_CHECK(fabsf(mtl_mark_tilted(0.6f, 0.2f, 1.0f, 0.5f) - 0.5f * (0.6f + 0.6f * MTL_MARK_CALM + 0.2f)) < 1e-6f);
	/* where the trace lights the scraped middle it is hardly lighter than the plate: no white patch in the lamp */
	T_CHECK(mtl_mark_metal(MTL_MARK_GREY * MTL_MARK_TRACED, 0.3f) <= 0.3f * 1.2f && mtl_mark_metal(MTL_MARK_GREY * MTL_MARK_TRACED, 0.3f) >= 0.3f);
}

/* a vertex has the plate of the wall its face was cut on, as the view to be drawn has it: the hit's wall at the cut,
   the ring's metal at the draw */
TEST(rm_marks_a_vertex_has_its_walls_plate)
{
	static const float other_face[4][3] = { { 100, 0, 0 }, { 200, 0, 0 }, { 200, 100, 0 }, { 100, 100, 0 } };
	rm_mark_hit_t h = t_hit(RM_MARK_BULLET, 100, 50, 0);   /* on the edge of two faces */
	rm_mark_t m;
	long n, i;
	int first;

	memset(&m, 0, sizeof(m));
	h.wall = 2;
	first = rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, &m, 1);
	h.wall = 0;
	T_REQUIRE((first >= 3) && (rm_mark_clip(&h, 0.0f, &other_face[0][0], 3, 4, up, &m, 1) >= 3));
	h.wall = RM_MARK_WALLS + 1;   /* no such wall: none */
	T_REQUIRE(rm_mark_clip(&h, 0.0f, &other_face[0][0], 3, 4, up, &m, 1) >= 3);

	for (i = 0; i < m.nv; i++)
	{
		T_CHECK(m.wall[i] == ((i < first) ? 2 : 0));
	}

	rm_marks_clear(&ring);
	memset(ring.metal, 0, sizeof(ring.metal));
	ring.metal[1][0] = 0.3f;
	ring.metal[1][1] = 0.31f;
	ring.metal[1][2] = 0.33f;
	ring.metal[0][0] = 0.9f;   /* another wall's */
	m.time = 1.0f;
	T_REQUIRE(rm_marks_add(&ring, &m, 1));
	n = rm_marks_emit(&ring, 1.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS);
	T_REQUIRE(n == m.nv);

	for (i = 0; i < n; i++)
	{
		T_CHECK(verts[i].metal[0] == ((i < first) ? 0.3f : 0.0f) && verts[i].metal[1] == ((i < first) ? 0.31f : 0.0f) &&
			verts[i].metal[2] == ((i < first) ? 0.33f : 0.0f));
	}

	/* the next view draws the wall without detail: the same vertices, no plate */
	memset(ring.metal, 0, sizeof(ring.metal));
	T_REQUIRE(rm_marks_emit(&ring, 1.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) == n);
	T_CHECK(verts[0].metal[0] == 0.0f && verts[0].metal[1] == 0.0f && verts[0].metal[2] == 0.0f);

	/* and each vertex has the first axis of the wall's packed tilt in the picture's axes (a floor's is -y, which is
	   the right of a mark that is not turned), and how far the mark is drawn out */
	for (i = 0; i < n; i++)
	{
		T_CHECK(fabsf(verts[i].turn[0] - 1.0f) < 1e-6f && fabsf(verts[i].turn[1]) < 1e-6f && verts[i].graze == 1.0f);
	}

	rm_marks_clear(&ring);
	m.stretch = 2.0f;
	rm_mark_basis(up, 0.5f, m.right, m.up);
	T_REQUIRE(rm_marks_add(&ring, &m, 1) && (rm_marks_emit(&ring, 1.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) == n));
	T_CHECK(fabsf(verts[0].turn[0] - cosf(0.5f)) < 1e-6f && fabsf(verts[0].turn[1] + sinf(0.5f)) < 1e-6f && verts[n - 1].graze == 2.0f);
	/* a mark without a normal has an axis all the same */
	rm_marks_clear(&ring);
	memset(m.normal, 0, sizeof(m.normal));
	T_REQUIRE(rm_marks_add(&ring, &m, 1) && (rm_marks_emit(&ring, 1.0f, NULL, verts, RM_MARK_MAX * RM_MARK_VERTS) == n));
	T_CHECK(verts[0].turn[0] == 1.0f && verts[0].turn[1] == 0.0f);
}
