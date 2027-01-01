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

#include <math.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_marks.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "../../src/client/refresh/metal/common/mtl_marks_math.h"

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
		long deep = 0, sloped = 0, dark = 0, covered = 0, light = 0;

		for (y = 0; y < RM_MARK_TILE; y++)
		{
			for (x = 0; x < RM_MARK_TILE; x++)
			{
				const unsigned char *c = t_texel(0, tile, x, y), *r = t_texel(0, tile + RM_MARK_COLS * 4, x, y);

				if (!x || !y || (x == RM_MARK_TILE - 1) || (y == RM_MARK_TILE - 1))
				{
					T_CHECK(r[0] == 128 && r[1] == 128 && r[2] == 0 && r[3] == 0);
				}

				deep += (r[2] > 200);
				sloped += (abs((int)r[0] - 128) > 12) || (abs((int)r[1] - 128) > 12);
				covered += (c[3] > 128);
				dark += (c[3] > 128) && (c[0] < 40);
				light += (c[3] > 128) && (c[0] > 110);
				/* only a blaster's burn glows */
				T_CHECK((tile == 2 * RM_MARK_VARIANTS) || (r[3] == 0));
			}
		}

		T_CHECK(sloped > 100);

		if (tile < 2 * RM_MARK_VARIANTS)
		{
			/* a bullet's and a pellet's: a deep, dark middle that is less than a quarter of the mark, and more
			   of lighter, broken material round it than of the dark */
			T_CHECK(deep > 20);
			T_CHECK(dark * 4 < covered);
			T_CHECK(light > dark);
		}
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
