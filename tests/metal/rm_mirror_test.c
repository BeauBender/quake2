/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * TASK442: what a ray finds where it meets a model, on the host: the
 * table of common/mtl_rthit_math.h as header/rm_rthit.h writes it and as
 * the shaders read it. A skin of two halves gives two colours; a triangle
 * with no area and places outside the skin give a colour; no index,
 * triangle number or weight reads outside the table (every table here is
 * an allocation of exactly its size, and the address sanitizer watches);
 * an MD2 whose ranges or indices do not fit its length has no triangles;
 * and the two shaders call the one function where they passed a model
 * over. The texel itself is read by the GPU: the case of the mirror in
 * tests/metal/rmb_light_probe.m shows a model's skin in polished metal.
 *
 * Usage: rm_mirror_test <the directory of rm_rtdir.metal and rm_rtwater.metal>.
 * Run by tests/check-ref-metal.sh, which gives it mutants of both and of
 * the two headers.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_rthit.h"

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

/* a named failure, for a mutant's line */
#define NAMED(cond, why) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("mirror: %s\n", why); \
		} \
	} while (0)

/* the skin of two halves, 4 by 2: the left two columns red, the right two green */
#define SKIN_W 4
#define SKIN_H 2
static const unsigned char skin_red[3] = { 200, 10, 10 }, skin_green[3] = { 10, 200, 10 };

/* the texel of that skin at s, t, as a sampler that holds to the edge takes the nearest: never outside it */
static const unsigned char *
texel(float s, float t)
{
	int x = (int)floorf(s * SKIN_W), y = (int)floorf(t * SKIN_H);

	x = (x < 0) ? 0 : (x >= SKIN_W) ? SKIN_W - 1 : x;
	y = (y < 0) ? 0 : (y >= SKIN_H) ? SKIN_H - 1 : y;
	(void)y;
	return (x < SKIN_W / 2) ? skin_red : skin_green;
}

static void
put_int(unsigned char *mdl, int i, int v)
{
	memcpy(mdl + 4 * i, &v, sizeof(v));
}

static void
put_short(unsigned char *p, int v)
{
	const short s = (short)v;

	memcpy(p, &s, sizeof(s));
}

/*
 * An MD2 of the skin above with nst places and ntris triangles, as the
 * loader leaves one: the header, then the places, then the triangles, in
 * an allocation of exactly that length (*len). The caller frees it.
 */
static unsigned char *
md2(int nst, const short (*st)[2], int ntris, const short (*tri)[3], long *len)
{
	const long ofs_st = RM_RTHIT_MD2_HEADER, ofs_tris = ofs_st + 4l * nst;
	unsigned char *m;
	int i, k;

	*len = ofs_tris + 12l * ntris;
	m = calloc(1, (size_t)*len);

	if (!m)
	{
		exit(2);
	}

	put_int(m, 2, SKIN_W);
	put_int(m, 3, SKIN_H);
	put_int(m, 7, nst);
	put_int(m, 8, ntris);
	put_int(m, 12, (int)ofs_st);
	put_int(m, 13, (int)ofs_tris);
	put_int(m, 16, (int)*len);

	for (i = 0; i < nst; i++)
	{
		put_short(m + ofs_st + 4 * i, st[i][0]);
		put_short(m + ofs_st + 4 * i + 2, st[i][1]);
	}

	for (i = 0; i < ntris; i++)
	{
		for (k = 0; k < 3; k++)
		{
			put_short(m + ofs_tris + 12 * i + 6 + 2 * k, tri[i][k]);
		}
	}

	return m;
}

/* the model of the cases: a triangle in the red half, one in the green, one with no area, one with places outside the skin */
static const short model_st[][2] = {
	{ 0, 0 }, { 1, 0 }, { 0, 1 },          /* 0 to 2: the left half */
	{ 2, 0 }, { 3, 0 }, { 3, 1 },          /* 3 to 5: the right half */
	{ 3, 1 },                              /* 6: a point of the right half */
	{ -50, -7 }, { 5000, 900 }, { 2, 1 }   /* 7 to 9: two of them outside */
};
static const short model_tri[][3] = { { 0, 1, 2 }, { 3, 4, 5 }, { 6, 6, 6 }, { 7, 8, 9 } };
#define MODEL_NST 10
#define MODEL_NTRIS 4

/* a table of three rows, the second the model's: in an allocation of exactly its words */
static unsigned *
table(unsigned *words, int skin, const float *light, float alpha)
{
	unsigned st[MTL_RTHIT_TRI * MODEL_NTRIS], at;
	const unsigned cap = MTL_RTHIT_HEAD + 3 * MTL_RTHIT_ROW + MTL_RTHIT_TRI * MODEL_NTRIS;
	unsigned *w = malloc(cap * sizeof(unsigned));
	rm_rthit_table_t t;
	long len;
	unsigned char *m = md2(MODEL_NST, model_st, MODEL_NTRIS, model_tri, &len);

	if (!w)
	{
		exit(2);
	}

	CHECK(rm_rthit_md2(m, len, st, MTL_RTHIT_TRI * MODEL_NTRIS) == MODEL_NTRIS);
	free(m);
	CHECK(rm_rthit_begin(&t, w, cap, 3));
	at = rm_rthit_tris(&t, st, MODEL_NTRIS);
	CHECK(at == MTL_RTHIT_HEAD + 3 * MTL_RTHIT_ROW);
	rm_rthit_row(&t, 1, at, MODEL_NTRIS, skin, light, alpha);
	*words = rm_rthit_end(&t);
	CHECK(*words == cap);
	return w;
}

static const float white[3] = { 1, 1, 1 };

/* the colour at a hit on a model is the texel of its skin there */
static void
test_two_halves(void)
{
	unsigned n, *w = table(&n, 5, white, 1);
	const mtl_rthit_at_t a = mtl_rthit_at(w, 1, 0, 0.25f, 0.25f), b = mtl_rthit_at(w, 1, 1, 0.25f, 0.25f);

	NAMED(a.known && b.known && (a.skin == 5) && (b.skin == 5), "a hit on a model with a row is not known");
	NAMED(a.known && b.known && (texel(a.s, a.t) == skin_red) && (texel(b.s, b.t) == skin_green),
			"a skin of two halves does not give two colours");

	/* each corner is the middle of its texel: the first of the red triangle, then its second by the weight u, its third by v */
	NAMED((fabsf(a.s - 0.1875f) < 0.001f) && (fabsf(a.t - 0.375f) < 0.001f), "a hit is not at its weights' place in the skin");
	{
		const mtl_rthit_at_t c0 = mtl_rthit_at(w, 1, 0, 0, 0), c1 = mtl_rthit_at(w, 1, 0, 1, 0), c2 = mtl_rthit_at(w, 1, 0, 0, 1);

		NAMED((fabsf(c0.s - 0.125f) < 0.001f) && (fabsf(c0.t - 0.25f) < 0.001f) && (fabsf(c1.s - 0.375f) < 0.001f) &&
				(fabsf(c1.t - 0.25f) < 0.001f) && (fabsf(c2.s - 0.125f) < 0.001f) && (fabsf(c2.t - 0.75f) < 0.001f),
				"a corner is not the middle of its texel");
	}

	free(w);
}

/* a triangle with no area and places outside the skin give a colour */
static void
test_edges(void)
{
	static const float weights[][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0.3f, 0.3f }, { -4, 9 }, { 1e30f, -1e30f },
		{ 2, 2 }, { NAN, 0.5f }, { 0.5f, NAN }, { INFINITY, -INFINITY }, { NAN, NAN } };
	unsigned n, *w = table(&n, 0, white, 1);
	int inside = 1, flat = 1;
	size_t i;

	for (i = 0; i < sizeof(weights) / sizeof(weights[0]); i++)
	{
		const mtl_rthit_at_t p = mtl_rthit_at(w, 1, 2, weights[i][0], weights[i][1]);
		const mtl_rthit_at_t o = mtl_rthit_at(w, 1, 3, weights[i][0], weights[i][1]);
		unsigned k;

		flat = flat && p.known && (texel(p.s, p.t) == skin_green) && (fabsf(p.s - 0.875f) < 0.001f) && (fabsf(p.t - 0.75f) < 0.001f);
		inside = inside && o.known && (o.s >= 0.0f) && (o.s <= 1.0f) && (o.t >= 0.0f) && (o.t <= 1.0f);

		for (k = 0; k < 2; k++)
		{
			const mtl_rthit_at_t q = mtl_rthit_at(w, 1, k, weights[i][0], weights[i][1]);

			inside = inside && q.known && (q.s >= 0.0f) && (q.s <= 1.0f) && (q.t >= 0.0f) && (q.t <= 1.0f);
		}
	}

	NAMED(flat, "a triangle with no area gives no colour");
	NAMED(inside, "a place or a weight outside leaves the skin");

	/* the places outside were held to the skin's edge when they were written */
	{
		const mtl_rthit_at_t c0 = mtl_rthit_at(w, 1, 3, 0, 0), c1 = mtl_rthit_at(w, 1, 3, 1, 0);

		NAMED((c0.s == 0.0f) && (c0.t == 0.0f) && (c1.s == 1.0f) && (c1.t == 1.0f), "a place outside the skin is not held to its edge");
	}

	CHECK(mtl_rthit_corner(NAN, NAN) == 0u);
	CHECK(mtl_rthit_corner(2.0f, -1.0f) == 0xffffu);
	free(w);
}

/* every index and triangle number is checked before a read */
static void
test_bounds(void)
{
	unsigned n, *w = table(&n, 0, white, 1), *c;
	unsigned i;
	int none = 1;

	/* the instances without a row, and those past the rows */
	NAMED(!mtl_rthit_at(w, 0, 0, 0, 0).known && !mtl_rthit_at(w, 2, 0, 0, 0).known, "an instance without a row is known");

	for (i = 3; i < 40; i++)
	{
		none = none && !mtl_rthit_at(w, i, 0, 0, 0).known;
	}

	none = none && !mtl_rthit_at(w, 0xffffffffu, 0, 0, 0).known && !mtl_rthit_at(w, 0x80000000u, 0, 0, 0).known;
	NAMED(none, "an instance past the rows is read");

	/* the triangles past the model's */
	none = 1;

	for (i = MODEL_NTRIS; i < MODEL_NTRIS + 40; i++)
	{
		none = none && !mtl_rthit_at(w, 1, i, 0, 0).known;
	}

	none = none && !mtl_rthit_at(w, 1, 0xffffffffu, 0, 0).known && !mtl_rthit_at(w, 1, 0x55555556u, 0, 0).known;
	NAMED(none, "a triangle past the model's is read");

	/* a row that says more than the table holds: each of its words in turn, in a copy of exactly the table's size */
	c = malloc(n * sizeof(unsigned));

	if (!c)
	{
		exit(2);
	}

	memcpy(c, w, n * sizeof(unsigned));
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW + 1] = MODEL_NTRIS + 1;
	NAMED(!mtl_rthit_at(c, 1, MODEL_NTRIS, 0, 0).known && !mtl_rthit_at(c, 1, 0, 0, 0).known, "a row with more triangles than the table holds is read");
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW + 1] = 0xffffffffu;
	NAMED(!mtl_rthit_at(c, 1, 0x7fffffffu, 0, 0).known, "a row with more triangles than the table holds is read");
	memcpy(c, w, n * sizeof(unsigned));
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW] = n - 2;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a row whose triangles start past the table's end is read");
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW] = 0xfffffff0u;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a row whose triangles start past the table's end is read");
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW] = MTL_RTHIT_HEAD;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a row whose triangles start inside the rows is read");
	memcpy(c, w, n * sizeof(unsigned));
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW + 2] = MTL_RTHIT_SKINS;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a skin past the frame's skins is named");
	c[MTL_RTHIT_HEAD + MTL_RTHIT_ROW + 2] = MTL_RTHIT_SKINS - 1;
	CHECK(mtl_rthit_at(c, 1, 0, 0, 0).known && (mtl_rthit_at(c, 1, 0, 0, 0).skin == MTL_RTHIT_SKINS - 1));

	/* a table whose two counts do not fit each other, or the most a table may be */
	memcpy(c, w, n * sizeof(unsigned));
	c[0] = 0x40000000u;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known && !mtl_rthit_at(c, 0x3fffffffu, 0, 0, 0).known, "more rows than the table's words hold are read");
	memcpy(c, w, n * sizeof(unsigned));
	c[1] = MTL_RTHIT_MAX_WORDS + 1;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a table past the most it may be is read");
	c[1] = 1;
	NAMED(!mtl_rthit_at(c, 1, 0, 0, 0).known, "a table shorter than its own counts is read");
	free(c);
	free(w);

	/* the table of no rows, which is bound while the setting is off: two words */
	c = malloc(MTL_RTHIT_HEAD * sizeof(unsigned));

	if (!c)
	{
		exit(2);
	}

	{
		rm_rthit_table_t t;

		CHECK(rm_rthit_begin(&t, c, MTL_RTHIT_HEAD, 0) && (rm_rthit_end(&t) == MTL_RTHIT_HEAD) && (c[0] == 0) && (c[1] == MTL_RTHIT_HEAD));
	}

	none = 1;

	for (i = 0; i < 8; i++)
	{
		none = none && !mtl_rthit_at(c, i, i, 0.5f, 0.5f).known;
	}

	NAMED(none, "the table of no rows knows a hit");
	free(c);
}

/* the light and how solid, as the row holds them */
static void
test_light(void)
{
	static const float dim[3] = { 0.125f, 0.5f, 2.0f }, bad[3] = { -3.0f, NAN, 1e9f };
	unsigned n, *w = table(&n, 0, dim, 0.25f);
	mtl_rthit_at_t a = mtl_rthit_at(w, 1, 0, 0, 0);

	NAMED(a.known && (a.r == 0.125f) && (a.g == 0.5f) && (a.b == 2.0f), "a model's light is not its row's");
	NAMED(a.known && (fabsf(a.a - 0.25f) < 0.0001f), "a see-through model is solid");
	free(w);
	w = table(&n, 0, bad, 7.0f);
	a = mtl_rthit_at(w, 1, 0, 0, 0);
	NAMED(a.known && (a.r == 0.0f) && (a.g == 0.0f) && (a.b > 255.0f) && (a.b < 256.0f) && (a.a == 1.0f), "a light that is no number or below none is not held");
	free(w);
	w = table(&n, 0, white, NAN);
	NAMED(mtl_rthit_at(w, 1, 0, 0, 0).a == 0.0f, "a light that is no number or below none is not held");
	free(w);
}

/* the writer refuses what does not fit */
static void
test_writer(void)
{
	unsigned w[MTL_RTHIT_HEAD + 2 * MTL_RTHIT_ROW + 2 * MTL_RTHIT_TRI], st[2 * MTL_RTHIT_TRI] = { 1, 2, 3, 4, 5, 6 }, at;
	const unsigned cap = sizeof(w) / sizeof(w[0]);
	rm_rthit_table_t t;

	NAMED(!rm_rthit_begin(&t, w, MTL_RTHIT_HEAD + 2 * MTL_RTHIT_ROW - 1, 2) && !rm_rthit_begin(&t, w, 1, 0) &&
			!rm_rthit_begin(&t, NULL, cap, 0) && !rm_rthit_begin(&t, w, MTL_RTHIT_MAX_WORDS + 1, 0), "a table starts without room for its rows");
	NAMED(!rm_rthit_tris(&t, st, 1) && (rm_rthit_end(&t) == 0), "a table that did not start takes triangles");
	CHECK(rm_rthit_begin(&t, w, cap, 2));
	NAMED(!rm_rthit_tris(&t, st, 3) && !rm_rthit_tris(&t, st, 0xffffffffu) && !rm_rthit_tris(&t, st, 0) && !rm_rthit_tris(&t, NULL, 1),
			"triangles are written past the table's room");
	at = rm_rthit_tris(&t, st, 2);
	CHECK(at == MTL_RTHIT_HEAD + 2 * MTL_RTHIT_ROW);
	NAMED(!rm_rthit_tris(&t, st, 1), "triangles are written past the table's room");

	/* rows that name what is not there stay rows that say nothing */
	rm_rthit_row(&t, 2, at, 2, 0, white, 1);
	rm_rthit_row(&t, 0, at, 3, 0, white, 1);
	rm_rthit_row(&t, 0, at + 1, 2, 0, white, 1);
	rm_rthit_row(&t, 0, 0, 2, 0, white, 1);
	rm_rthit_row(&t, 0, at, 2, -1, white, 1);
	rm_rthit_row(&t, 0, at, 2, (int)MTL_RTHIT_SKINS, white, 1);
	rm_rthit_row(&t, 0, at, 0, 0, white, 1);
	NAMED(!mtl_rthit_at(w, 0, 0, 0, 0).known && !mtl_rthit_at(w, 1, 0, 0, 0).known && !mtl_rthit_at(w, 2, 0, 0, 0).known,
			"a row is written for what the table does not hold");
	rm_rthit_row(&t, 1, at, 2, 3, white, 1);
	CHECK(mtl_rthit_at(w, 1, 1, 0, 0).known && !mtl_rthit_at(w, 1, 2, 0, 0).known && (w[1] == cap));
}

/* an MD2 whose header, ranges or indices do not fit its length has no triangles, and nothing past its length is read */
static void
test_md2(void)
{
	unsigned st[MTL_RTHIT_TRI * MODEL_NTRIS + 3];
	long len, cut;
	unsigned char *m = md2(MODEL_NST, model_st, MODEL_NTRIS, model_tri, &len);
	int refused = 1;

	CHECK(rm_rthit_md2(m, len, st, MTL_RTHIT_TRI * MODEL_NTRIS) == MODEL_NTRIS);
	NAMED(!rm_rthit_md2(m, len, st, MTL_RTHIT_TRI * MODEL_NTRIS - 1) && !rm_rthit_md2(m, len, st, -1) && !rm_rthit_md2(m, len, NULL, 99) &&
			!rm_rthit_md2(NULL, len, st, 99), "a model's triangles are written without room for them");

	/* every shorter length, each in an allocation of its own size */
	for (cut = 0; cut < len; cut++)
	{
		unsigned char *c = malloc(cut ? (size_t)cut : 1);

		if (!c)
		{
			exit(2);
		}

		memcpy(c, m, (size_t)cut);
		refused = refused && !rm_rthit_md2(c, cut, st, MTL_RTHIT_TRI * MODEL_NTRIS);
		free(c);
	}

	NAMED(refused, "a model cut short has triangles");

	/* each count and offset that a file could say */
	{
		static const struct { int field, value; } lies[] = {
			{ 2, 0 }, { 2, -4 }, { 2, 70000 }, { 3, 0 }, { 3, -1 }, { 3, 70000 }, { 7, 0 }, { 7, -1 }, { 7, MODEL_NST + 100 },
			{ 7, 0x40000000 }, { 8, 0 }, { 8, -1 }, { 8, MODEL_NTRIS + 1 }, { 8, 0x7fffffff }, { 12, -4 }, { 12, 0 }, { 12, 64 },
			{ 12, 0x7ffffff0 }, { 13, -12 }, { 13, 0 }, { 13, 60 }, { 13, 0x7ffffff0 }
		};
		size_t i;

		refused = 1;

		for (i = 0; i < sizeof(lies) / sizeof(lies[0]); i++)
		{
			unsigned char *c = malloc((size_t)len);

			if (!c)
			{
				exit(2);
			}

			memcpy(c, m, (size_t)len);
			put_int(c, lies[i].field, lies[i].value);

			if (rm_rthit_md2(c, len, st, MTL_RTHIT_TRI * MODEL_NTRIS))
			{
				refused = 0;
				printf("md2: field %d at %d is taken\n", lies[i].field, lies[i].value);
			}

			free(c);
		}

		NAMED(refused, "a model whose counts or offsets do not fit its length has triangles");
	}

	/* a triangle's place outside the model's places */
	{
		static const short off[] = { -1, MODEL_NST, 32767, -32768 };
		size_t i;

		refused = 1;

		for (i = 0; i < sizeof(off) / sizeof(off[0]); i++)
		{
			put_short(m + RM_RTHIT_MD2_HEADER + 4 * MODEL_NST + 12 * (MODEL_NTRIS - 1) + 6 + 2 * 2, off[i]);
			refused = refused && !rm_rthit_md2(m, len, st, MTL_RTHIT_TRI * MODEL_NTRIS);
		}

		NAMED(refused, "a triangle's place outside the model's places is read");
	}

	free(m);
}

/* a detailed model's triangles, from its vertices' own places */
static void
test_uv(void)
{
	static const float uv[4][2] = { { 0.25f, 0.5f }, { 0.75f, 0.5f }, { -2.0f, 9.0f }, { 1.0f, 0.0f } };
	static const unsigned short idx[6] = { 0, 1, 2, 1, 3, 0 }, past[6] = { 0, 1, 2, 1, 4, 0 };
	unsigned st[6];

	CHECK(rm_rthit_uv(uv, 4, idx, 2, st, 6) == 2);
	CHECK((st[0] == mtl_rthit_corner(0.25f, 0.5f)) && (st[2] == mtl_rthit_corner(0, 1)) && (st[4] == mtl_rthit_corner(1, 0)));
	NAMED(!rm_rthit_uv(uv, 4, past, 2, st, 6) && !rm_rthit_uv(uv, 3, idx, 2, st, 6), "a vertex outside the model's is read");
	NAMED(!rm_rthit_uv(uv, 4, idx, 2, st, 5) && !rm_rthit_uv(uv, 4, idx, 0, st, 6) && !rm_rthit_uv(NULL, 4, idx, 2, st, 6) &&
			!rm_rthit_uv(uv, 4, NULL, 2, st, 6) && !rm_rthit_uv(uv, 0, idx, 2, st, 6), "a model's triangles are written without room for them");
}

/* the frame's skins: the same image the same place, and none past the most there can be */
static void
test_skins(void)
{
	int tids[MTL_RTHIT_SKINS], n = 0, i, ok = 1;

	CHECK((rm_rthit_skin(tids, &n, 0) == -1) && (rm_rthit_skin(tids, &n, -5) == -1) && (n == 0));

	for (i = 0; i < (int)MTL_RTHIT_SKINS; i++)
	{
		ok = ok && (rm_rthit_skin(tids, &n, 1000 + i) == i);
	}

	ok = ok && (n == (int)MTL_RTHIT_SKINS);

	for (i = 0; i < (int)MTL_RTHIT_SKINS; i++)
	{
		ok = ok && (rm_rthit_skin(tids, &n, 1000 + i) == i);
	}

	NAMED(ok && (n == (int)MTL_RTHIT_SKINS), "the same skin has two places among the frame's");
	NAMED((rm_rthit_skin(tids, &n, 5000) == -1) && (n == (int)MTL_RTHIT_SKINS), "a skin past the most a frame has gets a place");
}

/* the mip level: none close by, a level a doubling, never past the last or for no number */
static void
test_lod(void)
{
	CHECK((mtl_rthit_lod(0.0f, 256.0f) == 0.0f) && (mtl_rthit_lod(0.25f, 256.0f) == 0.0f) && (mtl_rthit_lod(NAN, 256.0f) == 0.0f));
	CHECK((fabsf(mtl_rthit_lod(1.0f, 256.0f) - 2.0f) < 0.001f) && (fabsf(mtl_rthit_lod(2.0f, 256.0f) - 3.0f) < 0.001f));
	CHECK((mtl_rthit_lod(1e30f, 256.0f) == 12.0f) && (mtl_rthit_lod(INFINITY, 256.0f) == 12.0f));
}

/* the whole of a file, NUL-ended; NULL when it cannot be read */
static char *
slurp(const char *dir, const char *name)
{
	char path[1024];
	FILE *f;
	long n;
	char *s;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	f = fopen(path, "rb");

	if (!f)
	{
		return NULL;
	}

	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	s = malloc((size_t)n + 1);

	if (!s || (fread(s, 1, (size_t)n, f) != (size_t)n))
	{
		exit(2);
	}

	s[n] = 0;
	fclose(f);
	return s;
}

/* what the two shaders do where a ray meets a model, each line once */
static const struct
{
	const char *file, *line, *why;
} pins[] = {
	{ "rm_rtdir.metal", "const uint mask = (hits[0] != 0u) ? MTL_RTW_MASK : MTL_RTAO_MASK;",
		"the mirror's ray does not meet what the water's meets" },
	{ "rm_rtdir.metal", "if (rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, hit.triangle_barycentric_coord,",
		"the mirror on metal does not ask the table at a model" },
	{ "rm_rtdir.metal", "if (rm_rthit_done(acc))\n\t\t\t\t{\n\t\t\t\t\treturn acc.rgb;\n\t\t\t\t}",
		"the mirror goes on behind a solid model" },
	{ "rm_rtdir.metal", "return (acc.a < 1.0f) ? acc.rgb + acc.a * c : c;", "the mirror drops the wall behind a see-through model" },
	{ "rm_rtwater.metal", "if ((from == MTL_RTW_MISS) && (kind == 2) && (b == 0xffffffffu) &&",
		"the water asks the table for a model the picture shows" },
	{ "rm_rtwater.metal", "rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, hit.triangle_barycentric_coord,",
		"the water does not ask the table at a model" },
	{ "rm_rtwater.metal", "if (rm_rthit_done(acc))\n\t\t\t\t\t{\n\t\t\t\t\t\tbreak;\n\t\t\t\t\t}", "the water goes on behind a solid model" },
	{ "rm_rtwater.metal", "rc = acc.rgb + acc.a * rc;", "the water drops what is behind a see-through model" }
};

static void
test_pins(const char *dir)
{
	size_t i;

	for (i = 0; i < sizeof(pins) / sizeof(pins[0]); i++)
	{
		char *s = slurp(dir, pins[i].file);
		const char *p = s ? strstr(s, pins[i].line) : NULL;

		NAMED(p && !strstr(p + 1, pins[i].line), pins[i].why);
		free(s);
	}
}

int
main(int argc, char **argv)
{
	if (argc != 2)
	{
		printf("usage: rm_mirror_test <the directory of rm_rtdir.metal>\n");
		return 2;
	}

	test_two_halves();
	test_edges();
	test_bounds();
	test_light();
	test_writer();
	test_md2();
	test_uv();
	test_skins();
	test_lod();
	test_pins(argv[1]);
	printf("rm_mirror_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
