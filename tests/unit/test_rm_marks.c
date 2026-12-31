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
	T_CHECK(rm_mark_clip(&h, 0.7f, &floor_face[0][0], 3, 4, up, &m) == 6);
	T_REQUIRE(m.nv == 6);

	for (i = 0; i < m.nv; i++)
	{
		T_CHECK(t_inside(&h, 0.7f, m.xyz[i]));
		T_CHECK(fabsf(m.xyz[i][2] - RM_MARK_LIFT) < 1e-5f);
		/* the bullet's tile is the first */
		T_CHECK(m.uv[i][0] >= 0.0f && m.uv[i][0] <= 1.0f / RM_MARK_COLS && m.uv[i][1] >= 0.0f && m.uv[i][1] <= 0.5f);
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
					n = rm_mark_clip(&h, angle, &floor_face[0][0], 3, 4, up, &m);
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

TEST(rm_marks_clip_refusals)
{
	const rm_mark_hit_t h = t_hit(RM_MARK_ROCKET, 50, 50, 0), far = t_hit(RM_MARK_BULLET, 500, 50, 0);
	rm_mark_t m, was;

	memset(&m, 0, sizeof(m));
	T_CHECK(rm_mark_clip(&far, 0.0f, &floor_face[0][0], 3, 4, up, &m) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 2, up, &m) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 65, up, &m) == 0);
	T_CHECK(rm_mark_clip(&h, 0.0f, NULL, 3, 4, up, &m) == 0);
	T_CHECK(m.nv == 0);

	/* no room for all of it: none of it */
	m.nv = RM_MARK_VERTS - 3;
	was = m;
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, &m) == 0);
	T_CHECK(!memcmp(&m, &was, sizeof(m)));

	/* a second face's triangles come after the first's */
	m.nv = 6;
	T_CHECK(rm_mark_clip(&h, 0.0f, &floor_face[0][0], 3, 4, up, &m) == 6);
	T_CHECK(m.nv == 12);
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
		T_REQUIRE(rm_marks_add(&ring, &m));
	}
}

TEST(rm_marks_ring_holds_the_newest)
{
	rm_mark_t none;

	rm_marks_clear(&ring);
	memset(&none, 0, sizeof(none));
	T_CHECK(!rm_marks_add(&ring, &none));
	T_CHECK(ring.count == 0);

	t_fill(RM_MARK_MAX + 10, 0.0f, 0.001f);
	T_CHECK(ring.count == RM_MARK_MAX);
	T_CHECK(ring.m[ring.first].xyz[0][0] == 10.0f);
	T_CHECK(ring.m[(ring.first + RM_MARK_MAX - 1) % RM_MARK_MAX].xyz[0][0] == (float)(RM_MARK_MAX + 9));

	rm_marks_clear(&ring);
	T_CHECK(ring.count == 0);
}

TEST(rm_marks_oldest_fade_first)
{
	int i;
	float prev = 0.0f;

	/* a full ring, all made in the same second: the rank alone fades */
	rm_marks_clear(&ring);
	t_fill(RM_MARK_MAX, 10.0f, 0.0f);
	T_CHECK(rm_marks_fade(&ring, 0, 10.0f) > 0.0f && rm_marks_fade(&ring, 0, 10.0f) < 0.05f);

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
	T_CHECK(rm_marks_emit(&ring, 0.0f, verts, RM_MARK_MAX * RM_MARK_VERTS) == 0);
	t_fill(RM_MARK_MAX, 10.0f, 0.0f);
	n = rm_marks_emit(&ring, 10.0f, verts, RM_MARK_MAX * RM_MARK_VERTS);
	T_REQUIRE(n == RM_MARK_MAX * 3);

	/* the oldest first, each vertex with its mark's share */
	for (i = 0; i < RM_MARK_MAX; i++)
	{
		T_CHECK(verts[i * 3].pos[0] == ring.m[(ring.first + i) % RM_MARK_MAX].xyz[0][0]);
		T_CHECK(verts[i * 3].pos[3] == 1.0f);
		T_CHECK(verts[i * 3 + 2].fade == rm_marks_fade(&ring, i, 10.0f));
	}

	/* no room for a mark: it and the later ones are left out, none is cut */
	T_CHECK(rm_marks_emit(&ring, 10.0f, verts, 8) == 6);
	T_CHECK(rm_marks_emit(&ring, 10.0f, verts, 2) == 0);
	T_CHECK(rm_marks_emit(&ring, 10.0f, NULL, 100) == 0);

	/* a mark that shows nothing is not drawn */
	T_CHECK(rm_marks_emit(&ring, 10.0f + RM_MARK_LIFE, verts, RM_MARK_MAX * RM_MARK_VERTS) == 0);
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

	for (kind = 0; kind < RM_MARK_KINDS; kind++)
	{
		long sum = 0;

		/* something in the middle, nothing along the edge */
		T_CHECK(t_texel(0, kind, RM_MARK_TILE / 2, RM_MARK_TILE / 2)[3] > 128);

		for (i = 0; i < RM_MARK_TILE; i++)
		{
			T_CHECK(t_texel(0, kind, i, 0)[3] == 0 && t_texel(0, kind, i, RM_MARK_TILE - 1)[3] == 0);
			T_CHECK(t_texel(0, kind, 0, i)[3] == 0 && t_texel(0, kind, RM_MARK_TILE - 1, i)[3] == 0);
		}

		/* each kind has its own */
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

	/* the tiles no kind has are empty */
	for (kind = RM_MARK_KINDS; kind < RM_MARK_COLS * 2; kind++)
	{
		for (i = 0; i < RM_MARK_TILE * RM_MARK_TILE; i++)
		{
			T_CHECK(t_texel(0, kind, i % RM_MARK_TILE, i / RM_MARK_TILE)[3] == 0);
		}
	}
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
