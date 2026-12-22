/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The face cases test_gl1_model.c, test_gl3_model.c and test_sw_model.c
 * share (FIX17, defects D10 and D12 of docs/audits/asset-loaders.md).
 * Each includes its renderer's loader whole and then this file, which
 * hands the real Mod_LoadBrushModel a map built in memory: one room node
 * and FB_FACES faces, all of one kind or of a few kinds in turn. A kind
 * is 16 x 16 units unless it says otherwise, so 2 x 2 light samples of 3
 * bytes, 12 bytes a style. A bad value must be an ERR_DROP refusal, and a
 * map that a compiler writes must load. With that many faces a hunk sized
 * without them is too small, and the load would end the program
 * (Sys_Error) in place of refusing the map.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_FACEBOUNDS_H
#define YQ2_TESTS_UNIT_FACEBOUNDS_H

#include <limits.h>

enum { FB_FACES = 64, FB_SURFEDGES = 128, FB_LIGHT = 512, FB_KINDS = 4 };

/* a kind of face */
typedef struct
{
	int texflags;
	int numedges;
	int nstyles;  /* that many styles 0, then 255 */
	int lightofs;
	int samples;  /* where its samples must be once it is loaded, -1 for none */
	float s, t;   /* its size on the texture's axes, in units; 0, 0 is 16 x 16 */
} fb_kind_t;

static _Alignas(8) byte fb_map[16384];
static int fb_len;

static void
fb_lump(int lump, const void *data, int len)
{
	dheader_t *h = (dheader_t *)fb_map;

	T_REQUIRE(fb_len + len <= (int)sizeof(fb_map));
	h->lumps[lump].fileofs = fb_len;
	h->lumps[lump].filelen = len;
	memcpy(fb_map + fb_len, data, len);
	fb_len += (len + 3) & ~3;
}

/* the map: face i is of kind i % numkinds, the lighting lump is lightlen bytes, none of them 0 */
static void
fb_build(const fb_kind_t *kinds, int numkinds, int lightlen)
{
	static const dvertex_t verts[4] = {{{0, 0, 0}}, {{16, 0, 0}}, {{16, 16, 0}}, {{0, 16, 0}}};
	static const dedge_t edges[5] = {{{0, 0}}, {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}}};
	static const dplane_t plane = {{0, 0, 1}, 0, PLANE_Z};
	byte light[FB_LIGHT];
	texinfo_t tex[FB_KINDS];
	dnode_t node = {0, {-1, -2}, {0}, {0}, 0, FB_FACES};
	dmodel_t model = {{0}, {0}, {0}, 0, 0, FB_FACES};
	dleaf_t leafs[2];
	dface_t faces[FB_FACES];
	int surfedges[FB_SURFEDGES];
	int i;

	T_REQUIRE(numkinds <= FB_KINDS && lightlen <= FB_LIGHT);

	memset(fb_map, 0, sizeof(fb_map));
	((dheader_t *)fb_map)->ident = IDBSPHEADER;
	((dheader_t *)fb_map)->version = BSPVERSION;
	fb_len = sizeof(dheader_t);

	memset(light, 0xaa, sizeof(light));
	memset(leafs, 0, sizeof(leafs));
	leafs[0].cluster = leafs[1].cluster = -1;
	memset(faces, 0, sizeof(faces));
	memset(tex, 0, sizeof(tex));

	for (i = 0; i < numkinds; i++)
	{
		int sized = kinds[i].s || kinds[i].t;

		tex[i].vecs[0][0] = sized ? kinds[i].s / 16 : 1;
		tex[i].vecs[1][1] = sized ? kinds[i].t / 16 : 1;
		tex[i].flags = kinds[i].texflags;
		strcpy(tex[i].texture, "fb");
		tex[i].nexttexinfo = -1;
	}

	for (i = 0; i < FB_FACES; i++)
	{
		const fb_kind_t *kind = &kinds[i % numkinds];

		faces[i].texinfo = i % numkinds;
		faces[i].numedges = kind->numedges;
		faces[i].lightofs = kind->lightofs;
		memset(faces[i].styles, 255, sizeof(faces[i].styles));
		memset(faces[i].styles, 0, kind->nstyles);
	}

	for (i = 0; i < FB_SURFEDGES; i++)
	{
		surfedges[i] = 1 + (i % 4);
	}

	fb_lump(LUMP_VERTEXES, verts, sizeof(verts));
	fb_lump(LUMP_EDGES, edges, sizeof(edges));
	fb_lump(LUMP_SURFEDGES, surfedges, sizeof(surfedges));
	fb_lump(LUMP_LIGHTING, light, lightlen);
	fb_lump(LUMP_PLANES, &plane, sizeof(plane));
	fb_lump(LUMP_TEXINFO, tex, numkinds * sizeof(tex[0]));
	fb_lump(LUMP_FACES, faces, sizeof(faces));
	fb_lump(LUMP_LEAFS, leafs, sizeof(leafs));
	fb_lump(LUMP_NODES, &node, sizeof(node));
	fb_lump(LUMP_MODELS, &model, sizeof(model));
}

/* the slot is the world's, the only one a brush model may take; it is left empty */
static void
fb_free(void)
{
	if (mod_known[0].extradata)
	{
		Hunk_Free(mod_known[0].extradata);
	}

	memset(&mod_known[0], 0, sizeof(mod_known[0]));
}

/*
 * what a renderer reads of a face with samples, one sample more than the
 * extents for each axis, is the lighting lump and, behind it, zeroes up
 * to the planes, the next thing on the hunk
 */
static void
fb_reads_only_light(const msurface_t *surf)
{
	const byte *planes = (const byte *)mod_known[0].planes;
	const byte *end = surf->samples + 3 * ((surf->extents[0] >> 4) + 1) * ((surf->extents[1] >> 4) + 1) *
		Mod_LightStyles(surf->styles, MAXLIGHTMAPS);
	const byte *p;

	T_CHECK(end <= planes);

	for (p = mod_known[0].lightdata + mod_known[0].lightlen; p < end && p < planes; p++)
	{
		T_EQ_INT(*p, 0);
	}
}

/* the map loads, and the samples of its faces are where their kind says */
static void
fb_loads_kinds(const fb_kind_t *kinds, int numkinds, int lightlen)
{
	int i;

	fb_build(kinds, numkinds, lightlen);
	Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
	Hunk_End();
	T_EQ_INT(mod_known[0].numsurfaces, FB_FACES);

	for (i = 0; i < numkinds; i++)
	{
		const msurface_t *surf = &mod_known[0].surfaces[FB_FACES - numkinds + i];
		const fb_kind_t *kind = &kinds[surf->texinfo - mod_known[0].texinfo];

		if (kind->samples < 0)
		{
			T_CHECK(surf->samples == NULL);
			continue;
		}

		T_CHECK(surf->samples != NULL);

		if (surf->samples)
		{
			T_CHECK(surf->samples == mod_known[0].lightdata + kind->samples);
			fb_reads_only_light(surf);
		}
	}

	fb_free();
}

/* the same for a map of one kind of 16 x 16 units */
static void
fb_loads(int texflags, int numedges, int nstyles, int lightofs, int lightlen, int samples)
{
	const fb_kind_t kind = {texflags, numedges, nstyles, lightofs, samples};

	fb_loads_kinds(&kind, 1, lightlen);
}

/* the map is refused, for the reason that has the text why */
static void
fb_refused_kinds(const fb_kind_t *kinds, int numkinds, int lightlen, const char *why)
{
	fb_build(kinds, numkinds, lightlen);
	T_EXPECT_DROP(Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len));
	T_CONSOLE_HAS(why);
	fb_free();
}

static void
fb_refused(int texflags, int numedges, int nstyles, int lightofs, int lightlen, const char *why)
{
	const fb_kind_t kind = {texflags, numedges, nstyles, lightofs, -1};

	fb_refused_kinds(&kind, 1, lightlen, why);
}

/* D12: every style's samples lie inside the lighting lump */
static void
fb_light_cases(void)
{
	static const char why[] = "light samples";
	/* 256 x 0 units: 17 samples a style, 51 bytes */
	static const fb_kind_t narrow = {0, 4, 4, 1, -1, 256, 0};

	fb_loads(0, 4, 1, -1, 12, -1);
	fb_loads(0, 4, 1, 0, 12, 0);
	fb_loads(0, 4, 1, 12, 24, 12);
	fb_loads(0, 4, 2, 0, 24, 0);
	fb_loads(0, 4, MAXLIGHTMAPS, 0, 48, 0);
	/* a face with no style reads nothing */
	fb_loads(0, 4, 0, 12, 12, 12);
	/* a warped face's samples are never read */
	fb_loads(SURF_WARP, 4, 1, 0x40000000, 12, -1);

	fb_refused(0, 4, 1, 1, 12, why);
	fb_refused(0, 4, 1, 13, 12, why);
	fb_refused(0, 4, 1, INT_MAX, 12, why);
	fb_refused(0, 4, 1, -2, 12, why);
	fb_refused(0, 4, 1, INT_MIN, 12, why);
	fb_refused(0, 4, 1, 0, 11, why);
	fb_refused(0, 4, 2, 0, 23, why);
	fb_refused(0, 4, MAXLIGHTMAPS, 0, 47, why);
	fb_refused(SURF_NODRAW, 4, 1, 0, 11, why);
	fb_refused_kinds(&narrow, 1, 204, why);
}

/* a map no light tool has seen: no lighting lump, and qbsp3 leaves offset 0 and four styles 0 */
static void
fb_unlit_map_cases(void)
{
	fb_loads(0, 4, MAXLIGHTMAPS, 0, 0, -1);
	fb_loads(0, 4, 0, -1, 0, -1);
	/* the offset says nothing without a lump */
	fb_loads(0, 4, 1, 500, 0, -1);
	fb_loads(0, 4, 1, -2, 0, -1);
	fb_loads(0, 4, 0, 0, 0, -1);
}

/*
 * qrad3 leaves a sky face as qbsp3 wrote it, and qbsp3 cuts no sky face;
 * the light tool of ericw-tools lights it. onerow is where a sky face of
 * one row has its samples, when the lump holds that row and no more: 0,
 * or -1 in a renderer that would read two rows.
 */
static void
fb_sky_cases(int onerow)
{
	/* the lit face's 12 bytes are the lump; four styles of 65 x 65 samples are not there */
	static const fb_kind_t unlit[] = {
		{0, 4, 1, 0, 0},
		{SURF_SKY, 4, MAXLIGHTMAPS, 0, -1, 1024, 1024},
	};
	/* a lit one keeps its samples: the light point reads them */
	static const fb_kind_t lit[] = {
		{0, 4, 1, 0, 0},
		{SURF_SKY, 4, 1, 12, 12},
	};
	const fb_kind_t narrow = {SURF_SKY, 4, 1, 0, onerow, 2048, 0};

	fb_loads_kinds(unlit, 2, 12);
	fb_loads_kinds(lit, 2, 24);
	fb_loads_kinds(&narrow, 1, 3 * 129);
	fb_loads(SURF_SKY, 4, 1, 1, 12, -1);
	fb_loads(SURF_SKY, 4, 1, -2, 12, -1);
	fb_loads(SURF_SKY, 4, 1, INT_MAX, 12, -1);
}

/* a face of extent 0 has one row of samples; soft raises the extent to 16 and reads two */
static void
fb_narrow_cases(void)
{
	static const fb_kind_t s0[] = {{0, 4, 1, 0, 0}, {0, 4, MAXLIGHTMAPS, 12, 12, 0, 256}};
	static const fb_kind_t t0[] = {{0, 4, 1, 0, 0}, {0, 4, MAXLIGHTMAPS, 12, 12, 256, 0}};

	fb_loads_kinds(s0, 2, 12 + 204);
	fb_loads_kinds(t0, 2, 12 + 204);
}

/* all of it in one map, before the light tool ran */
static void
fb_mixed_unlit_cases(void)
{
	static const fb_kind_t unlit[] = {
		{0, 4, MAXLIGHTMAPS, 0, -1},
		{SURF_SKY, 4, MAXLIGHTMAPS, 0, -1, 1024, 1024},
		{SURF_WARP, 4, MAXLIGHTMAPS, 0, -1},
		{0, 4, MAXLIGHTMAPS, 0, -1, 256, 0},
	};

	fb_loads_kinds(unlit, 4, 0);
}

/* and after it */
static void
fb_mixed_lit_cases(void)
{
	static const fb_kind_t lit[] = {
		{0, 4, 1, 0, 0},
		{SURF_SKY, 4, MAXLIGHTMAPS, 0, -1, 1024, 1024},
		{SURF_WARP, 4, MAXLIGHTMAPS, 0, -1},
		{0, 4, MAXLIGHTMAPS, 12, 12, 256, 0},
	};

	fb_loads_kinds(lit, 4, 12 + 204);
}

/* D10: gl1 and gl3 cut a warped face of 60 edges at most, and copy them into an array of 64 first */
static inline void
fb_warp_cases(void)
{
	static const char why[] = "warp face with";

	fb_loads(SURF_WARP, 4, 1, -1, 0, -1);
	fb_loads(SURF_WARP, 60, 1, -1, 0, -1);
	fb_refused(SURF_WARP, 61, 1, -1, 0, why);
	fb_refused(SURF_WARP, FB_SURFEDGES, 1, -1, 0, why);
}

#endif
