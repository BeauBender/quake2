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
 * and FB_FACES equal faces, 16 x 16 units, so 2 x 2 light samples of 3
 * bytes, 12 bytes a style. A bad value must be an ERR_DROP refusal. With
 * that many faces a hunk sized without them is too small, and the load
 * would end the program (Sys_Error) in place of refusing the map.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_FACEBOUNDS_H
#define YQ2_TESTS_UNIT_FACEBOUNDS_H

#include <limits.h>

enum { FB_FACES = 64, FB_SURFEDGES = 128, FB_LIGHT = 64 };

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

/* the map: its faces have numedges edges, nstyles styles and lightofs, its lighting lump lightlen bytes */
static void
fb_build(int texflags, int numedges, int nstyles, int lightofs, int lightlen)
{
	static const dvertex_t verts[4] = {{{0, 0, 0}}, {{16, 0, 0}}, {{16, 16, 0}}, {{0, 16, 0}}};
	static const dedge_t edges[5] = {{{0, 0}}, {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}}};
	static const dplane_t plane = {{0, 0, 1}, 0, PLANE_Z};
	static const byte light[FB_LIGHT];
	texinfo_t tex = {{{1, 0, 0, 0}, {0, 1, 0, 0}}, texflags, 0, "fb", -1};
	dnode_t node = {0, {-1, -2}, {0}, {0}, 0, FB_FACES};
	dmodel_t model = {{0}, {0}, {0}, 0, 0, FB_FACES};
	dleaf_t leafs[2];
	dface_t faces[FB_FACES];
	int surfedges[FB_SURFEDGES];
	int i;

	memset(fb_map, 0, sizeof(fb_map));
	((dheader_t *)fb_map)->ident = IDBSPHEADER;
	((dheader_t *)fb_map)->version = BSPVERSION;
	fb_len = sizeof(dheader_t);

	memset(leafs, 0, sizeof(leafs));
	leafs[0].cluster = leafs[1].cluster = -1;
	memset(faces, 0, sizeof(faces));

	for (i = 0; i < FB_FACES; i++)
	{
		faces[i].numedges = numedges;
		faces[i].lightofs = lightofs;
		memset(faces[i].styles, 255, sizeof(faces[i].styles));
		memset(faces[i].styles, 0, nstyles);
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
	fb_lump(LUMP_TEXINFO, &tex, sizeof(tex));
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

/* the map loads, and its faces' samples are at lightofs (-1: they have none) */
static void
fb_loads(int texflags, int numedges, int nstyles, int lightofs, int lightlen, int samples)
{
	fb_build(texflags, numedges, nstyles, lightofs, lightlen);
	Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
	Hunk_End();
	T_EQ_INT(mod_known[0].numsurfaces, FB_FACES);
	T_CHECK(mod_known[0].surfaces[FB_FACES - 1].samples ==
		(samples < 0 ? NULL : mod_known[0].lightdata + samples));
	fb_free();
}

/* the map is refused, for the reason that has the text why */
static void
fb_refused(int texflags, int numedges, int nstyles, int lightofs, int lightlen, const char *why)
{
	fb_build(texflags, numedges, nstyles, lightofs, lightlen);
	T_EXPECT_DROP(Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len));
	T_CONSOLE_HAS(why);
	fb_free();
}

/* D12: every style's samples lie inside the lighting lump */
static void
fb_light_cases(void)
{
	static const char why[] = "light samples";

	fb_loads(0, 4, 1, -1, 12, -1);
	fb_loads(0, 4, 1, -1, 0, -1);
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
	fb_refused(0, 4, 1, 0, 0, why);
	fb_refused(0, 4, 2, 0, 23, why);
	fb_refused(0, 4, MAXLIGHTMAPS, 0, 47, why);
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
