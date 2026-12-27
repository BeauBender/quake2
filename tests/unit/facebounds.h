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
 * The face cases of test_rm_model.c (FIX17, defects D10 and D12 of
 * docs/audits/asset-loaders.md), which each renderer's test shared while
 * there were several. It includes the loader whole and then this file, which
 * hands the real Mod_LoadBrushModel a map built in memory: one room node
 * and FB_FACES faces, all of one kind or of a few kinds in turn. A kind
 * is 16 x 16 units unless it says otherwise, so 2 x 2 light samples of 3
 * bytes, 12 bytes a style. A bad value must be an ERR_DROP refusal, and a
 * map that a compiler writes must load. The light point has its cases here
 * too: over a face without samples, and with a coordinate no face can
 * have. With that many faces a hunk sized without them is too small, and
 * the load would end the program (Sys_Error) in place of refusing the map.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_FACEBOUNDS_H
#define YQ2_TESTS_UNIT_FACEBOUNDS_H

#include <limits.h>
#include <math.h>

#define PM_WORLD
#include "placedmap.h"

/*
 * What a loader does where the renderers differ. FB_RANGE_WHY: it refuses a
 * face without a finite range, with this text; undefined: it loads the face
 * and gives it no size. FB_WARP_WHY: the text that refuses a warped face of
 * too many edges, or of too many in a half. FB_WARP_CUTS: a count of the
 * faces that were copied and handed on to be cut, which tells the two apart.
 */

enum { FB_FACES = 64, FB_SURFEDGES = 160, FB_LIGHT = 512, FB_KINDS = 4 };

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
extern size_t maxhunksize;	/* of hunk.c: what the last Hunk_Begin reserved */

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

/* the map just built gets another face for its one kind, with these corners and texture axes */
static void
fb_shape(const float corners[4][3], const float vecs[2][4])
{
	const dheader_t *h = (const dheader_t *)fb_map;

	memcpy(fb_map + h->lumps[LUMP_VERTEXES].fileofs, corners, 4 * sizeof(corners[0]));
	memcpy(((texinfo_t *)(fb_map + h->lumps[LUMP_TEXINFO].fileofs))->vecs, vecs, 2 * sizeof(vecs[0]));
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
 * blocks of its extents on each axis, is the lighting lump and, behind
 * it, the MOD_LIGHT_ROOM zeroes before the planes, the next thing on the
 * hunk
 */
static void
fb_reads_only_light(const msurface_t *surf)
{
	const byte *planes = (const byte *)mod_known[0].planes;
	const byte *end = surf->samples + 3 * ((surf->extents[0] >> 4) + 1) * ((surf->extents[1] >> 4) + 1) *
		Mod_LightStyles(surf->styles, MAXLIGHTMAPS);
	const byte *p;

	T_CHECK(end <= planes);
	p = mod_known[0].lightdata + mod_known[0].lightlen;
	T_CHECK(planes - p >= MOD_LIGHT_ROOM);

	while (p < planes && *p == 0)
	{
		p++;
	}

	T_CHECK(p == planes);
}

/* the map just built loads, and the samples of its faces are where their kind says */
static void
fb_built_loads(const fb_kind_t *kinds, int numkinds)
{
	int i;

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

static void
fb_loads_kinds(const fb_kind_t *kinds, int numkinds, int lightlen)
{
	fb_build(kinds, numkinds, lightlen);
	fb_built_loads(kinds, numkinds);
}

/* the same for a map of one kind of 16 x 16 units */
static void
fb_loads(int texflags, int numedges, int nstyles, int lightofs, int lightlen, int samples)
{
	const fb_kind_t kind = {texflags, numedges, nstyles, lightofs, samples};

	fb_loads_kinds(&kind, 1, lightlen);
}

/* the map just built is refused, for the reason that has the text why */
static void
fb_built_refused(const char *why)
{
	T_EXPECT_DROP(Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len));
	T_CONSOLE_HAS(why);
	fb_free();
}

static void
fb_refused_kinds(const fb_kind_t *kinds, int numkinds, int lightlen, const char *why)
{
	fb_build(kinds, numkinds, lightlen);
	fb_built_refused(why);
}

static void
fb_refused(int texflags, int numedges, int nstyles, int lightofs, int lightlen, const char *why)
{
	const fb_kind_t kind = {texflags, numedges, nstyles, lightofs, -1};

	fb_refused_kinds(&kind, 1, lightlen, why);
}

/*
 * A map whose lumps start at any remainder of 4 loads, gives the world of
 * the same map with every lump at a multiple of 4, and takes as much of the
 * hunk for it (FIX496)
 */
static void
fb_placed_cases(void)
{
	static char want[PM_TEXT], got[PM_TEXT];
	int step, len;

	for (step = 0; step < PM_STEPS; step++)
	{
		byte *map = pm_map(step, &len);
		const char *line;

		Mod_LoadBrushModel(&mod_known[0], map, len);
		mod_known[0].extradatasize = Hunk_End();
		free(map);
		pm_world(step ? got : want, &mod_known[0]);
		fb_free();
		line = step ? pm_differs(got, want) : NULL;

		if (line)
		{
			t_fail(__FILE__, __LINE__, "step %d gives \"%s\"", step, line);
			return;
		}
	}
}

/*
 * D12: the samples are read inside the lighting lump and the room behind
 * it. A light tool may have taken each extent for up to 32 units less, so
 * a 16 x 16 face is refused where not even 1 sample a style is left.
 */
static void
fb_light_cases(void)
{
	static const char why[] = "light samples";
	/* 64 x 64 units: 5 x 5 samples, written as 3 x 3 at least */
	static const fb_kind_t square = {0, 4, 1, 0, 0, 64, 64};
	/* 256 x 0 units: 17 x 1 samples, written as 15 x 1 at least */
	static const fb_kind_t narrow = {0, 4, MAXLIGHTMAPS, 0, 0, 256, 0};

	fb_loads(0, 4, 1, -1, 12, -1);
	fb_loads(0, 4, 1, 0, 12, 0);
	fb_loads(0, 4, 1, 12, 24, 12);
	fb_loads(0, 4, 2, 0, 24, 0);
	fb_loads(0, 4, MAXLIGHTMAPS, 0, 48, 0);
	/* a face with no style reads nothing */
	fb_loads(0, 4, 0, 12, 12, 12);
	/* a warped face's samples are never read */
	fb_loads(SURF_WARP, 4, 1, 0x40000000, 12, -1);

	/* the last run that is taken, and the first that is not */
	fb_loads(0, 4, 1, 9, 12, 9);
	fb_refused(0, 4, 1, 10, 12, why);
	fb_loads(0, 4, 1, 0, 3, 0);
	fb_refused(0, 4, 1, 0, 2, why);
	fb_loads(0, 4, 2, 0, 6, 0);
	fb_refused(0, 4, 2, 0, 5, why);
	fb_loads(0, 4, MAXLIGHTMAPS, 0, 12, 0);
	fb_refused(0, 4, MAXLIGHTMAPS, 0, 11, why);
	fb_loads_kinds(&square, 1, 27);
	fb_refused_kinds(&square, 1, 26, why);
	fb_loads_kinds(&narrow, 1, 180);
	fb_refused_kinds(&narrow, 1, 179, why);
	fb_refused(SURF_NODRAW, 4, 1, 0, 2, why);

	fb_refused(0, 4, 1, 13, 12, why);
	fb_refused(0, 4, 1, INT_MAX, 12, why);
	fb_refused(0, 4, 1, -2, 12, why);
	fb_refused(0, 4, 1, INT_MIN, 12, why);
}

/*
 * Turned faces with the texture along their edges, from a rotated brush.
 * Each is the last lit face of a lump that a light tool wrote with a wider
 * sum rounded once to float, as q2tools-220 and ericw-tools do; the
 * loaders' sum, id's float (Mod_TexRange), gives it larger extents.
 */
static void
fb_turned_cases(void)
{
	/* 64 x 48 units turned by 20 degrees: the tool has 5 x 4 samples, the loader 5 x 5 */
	static const float turned[4][3] = {
		{-480, 904, 0}, {-419.85968f, 925.889282f, 0}, {-436.276642f, 970.994507f, 0}, {-496.416962f, 949.105225f, 0}
	};
	static const float turnedvecs[2][4] = {
		{0.939692616f, 0.342020154f, 0, 253.866241f}, {-0.342020154f, 0.939692616f, 0, -981.651794f}
	};
	/* the first axis is larger at both ends: the tool has 5 x 10 samples, the loader 7 x 10 */
	static const float bothends[4][3] = {
		{304, -216, 0}, {353.737335f, -175.723495f, 0}, {273.184326f, -76.2488098f, 0}, {223.446991f, -116.525314f, 0}
	};
	static const float bothvecs[2][4] = {
		{0.777145982f, 0.629320383f, 0, -100.319176f}, {-0.629320383f, 0.777145982f, 0, 359.176941f}
	};
	static const fb_kind_t one = {0, 4, 1, 0, 0};
	static const fb_kind_t three = {0, 4, 3, 0, 0};

	fb_build(&one, 1, 3 * 5 * 4);
	fb_shape(turned, turnedvecs);
	fb_built_loads(&one, 1);

	/* a run of 7 x 10 fits only with 32 units less, so half the slack refuses the map */
	fb_build(&three, 1, 3 * 3 * 5 * 10);
	fb_shape(bothends, bothvecs);
	fb_built_loads(&three, 1);
}

/*
 * A face's light map has no size in the file: the light tool computes it,
 * and the loader has to come to the same one (FIX475). id's qrad3 summed
 * in float and rounded each product and each sum, and every stock map is
 * lit that way. In each of these faces a corner lies on a sample line, so
 * another way of rounding gives another size.
 */
static void
fb_size_cases(void)
{
	static const struct
	{
		float corners[4][3];
		float vecs[2][4];
		short mins[2], extents[2];
	} faces[] = {
		/* turned by 60 degrees, 5 x 5 samples: 5 x 6 when the sum is fused, 6 x 6 in double */
		{
			{{488, 920, 0}, {520, 975.425598f, 0}, {478.430786f, 999.425598f, 0}, {446.430786f, 944, 0}},
			{{0.5f, 0.866025388f, 0, -16.743372f}, {0.866025388f, -0.5f, 0, 37.3796043f}},
			{1024, -64}, {64, 64}
		},
		/* an upright wall, its texture turned by 45 degrees, 5 x 4: a row more before the first when fused */
		{
			{{64, -504, 440}, {64, -472, 440}, {64, -472, 472}, {64, -504, 472}},
			{{0, 0.707106769f, -0.707106769f, 0}, {0, -0.707106769f, -0.707106769f, 0}},
			{-704, 0}, {64, 48}
		},
		/* turned by 20 degrees, 5 x 5: 5 x 4 when fused, in double and in double rounded to float */
		{
			{{-480, 904, 0}, {-419.85968f, 925.889282f, 0}, {-436.276642f, 970.994507f, 0}, {-496.416962f, 949.105225f, 0}},
			{{0.939692616f, 0.342020154f, 0, 253.866241f}, {-0.342020154f, 0.939692616f, 0, -981.651794f}},
			{112, 32}, {64, 64}
		},
	};
	static const fb_kind_t one = {0, 4, 1, 0, 0};
	int i;

	for (i = 0; i < (int)ARRLEN(faces); i++)
	{
		const msurface_t *surf;

		fb_build(&one, 1, 3 * 6 * 6);
		fb_shape(faces[i].corners, faces[i].vecs);
		Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
		Hunk_End();
		surf = &mod_known[0].surfaces[0];
		T_EQ_INT(surf->extents[0], faces[i].extents[0]);
		T_EQ_INT(surf->extents[1], faces[i].extents[1]);
		T_EQ_INT(surf->texturemins[0], faces[i].mins[0]);
		T_EQ_INT(surf->texturemins[1], faces[i].mins[1]);
		fb_free();
	}
}

/*
 * A wall that the map tool cut to 240 by 64 units, turned by 35 degrees,
 * with an edge that lies on a sample line in the tool and not quite in the
 * renderer. Its light map is 18 by 6 samples, 272 by 80 units (FIX475,
 * FIX480). Sample s, t of it has the grey fb_turned_wall_light: no two in
 * a row or a column that are next to each other are alike.
 */
static inline int
fb_turned_wall_light(int s, int t)
{
	return 8 * ((s * 5 + t * 7) % 20);
}

static inline void
fb_build_turned_wall(void)
{
	static const float corners[4][3] = {{1096, -912, 0}, {1292.59644f, -774.341675f, 0},
		{1255.88757f, -721.915955f, 0}, {1059.29114f, -859.57428f, 0}};
	static const float vecs[2][4] = {{0.819152057f, 0.57357645f, 0, -374.688934f},
		{-0.57357645f, 0.819152057f, 0, 1375.70642f}};
	static const fb_kind_t one = {0, 4, 1, 0, 0};
	byte *light;
	int i;

	fb_build(&one, 1, 3 * 18 * 6);
	fb_shape(corners, vecs);
	light = fb_map + ((const dheader_t *)fb_map)->lumps[LUMP_LIGHTING].fileofs;

	for (i = 0; i < 3 * 18 * 6; i++)
	{
		light[i] = fb_turned_wall_light(i / 3 % 18, i / 3 / 18);
	}
}

/*
 * A face with no range on an axis that a light map can have: NaN and
 * infinity, and a coordinate that is finite and beyond what the loader
 * computes with. No tool writes one, and a map from a server can hold
 * one. It gets no size on that axis, and its size
 * on the other axis is the one it has. The Metal renderer refuses the map
 * instead (FB_RANGE_WHY).
 */
static void
fb_endless_cases(void)
{
	static const float corners[4][3] = {{0, 0, 0}, {64, 0, 0}, {64, 64, 0}, {0, 64, 0}};
	static const float offsets[] = {NAN, INFINITY, -INFINITY, 2147483520, -2147483520};
	static const fb_kind_t one = {0, 4, 1, 0, 0};
	int i, axis;

	for (i = 0; i < (int)ARRLEN(offsets); i++)
	{
		for (axis = 0; axis < 2; axis++)
		{
			float vecs[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}};
#ifndef FB_RANGE_WHY
			const msurface_t *surf;
#endif

			vecs[axis][3] = offsets[i];
			fb_build(&one, 1, 3 * 5 * 5);
			fb_shape(corners, vecs);
#ifdef FB_RANGE_WHY
			fb_built_refused(FB_RANGE_WHY);
#else
			Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
			Hunk_End();
			surf = &mod_known[0].surfaces[0];
			T_CHECK(surf->extents[axis] == 0 || surf->extents[axis] == 16);
			T_EQ_INT(surf->texturemins[axis], 0);
			T_EQ_INT(surf->extents[1 - axis], 64);
			T_EQ_INT(surf->texturemins[1 - axis], 0);
			fb_free();
#endif
		}
	}
}

/*
 * The rule and the room behind the lump go together: with the shortest
 * lump that Mod_LightRun takes, no face reads more than MOD_LIGHT_ROOM
 * past it, and the largest one reads all of it.
 */
static inline void
fb_room_cases(void)
{
	static const byte styles[4];
	static const int others[] = {0, 16, 32, 48, 256, 272, 32752};
	int e0, i, bad = 0, most = 0;

	for (e0 = 0; e0 <= 32752; e0 += 16)
	{
		for (i = 0; i < (int)ARRLEN(others); i++)
		{
			int n = e0 / 16 + 1, m = others[i] / 16 + 1;
			int least = 12 * (n > 3 ? n - 2 : 1) * (m > 3 ? m - 2 : 1);
			int past = 12 * n * m - least;

			bad += Mod_LightRun(0, 0, e0, others[i], styles, 4, least) != MOD_LIGHT_SAMPLES;
			bad += Mod_LightRun(0, 0, e0, others[i], styles, 4, least - 1) != MOD_LIGHT_OUTSIDE;
			most = past > most ? past : most;
		}
	}

	T_EQ_INT(bad, 0);
	T_EQ_INT(most, MOD_LIGHT_ROOM);

	/* an extent that left the short is no extent */
	T_EQ_INT(Mod_LightRun(0, 0, -16, 16, styles, 4, 48), MOD_LIGHT_OUTSIDE);
	T_EQ_INT(Mod_LightRun(0, 0, 16, -16, styles, 4, 48), MOD_LIGHT_OUTSIDE);
}

/* a coordinate is on the face where its truncation to int is, and one that no int holds is on no face */
static inline void
fb_light_coords_cases(void)
{
	static const short mins[2] = {-32, -16}, extents[2] = {48, 32};
	static const double none[] = {2147483647, 2147483648.0, -2147483648.0, -2147483649.0, 1e30, -1e30,
		INFINITY, -INFINITY, NAN};
	int i, ds, dt, bad = 0;

	/* in quarters of a unit, from below the face to above it */
	for (i = -400; i <= 400; i++)
	{
		double c = i / 4.0;
		int n = (int)c;

		ds = dt = -1;
		bad += Mod_LightCoords(c, 0, mins, extents, &ds, &dt) != (n >= -32 && n <= 16);
		bad += (n >= -32 && n <= 16) ? (ds != n + 32 || dt != 16) : (ds != -1 || dt != -1);
		ds = dt = -1;
		bad += Mod_LightCoords(0, c, mins, extents, &ds, &dt) != (n >= -16 && n <= 16);
		bad += (n >= -16 && n <= 16) ? (ds != 32 || dt != n + 16) : (ds != -1 || dt != -1);
	}

	for (i = 0; i < (int)ARRLEN(none); i++)
	{
		bad += Mod_LightCoords(none[i], 0, mins, extents, &ds, &dt);
		bad += Mod_LightCoords(0, none[i], mins, extents, &ds, &dt);
	}

	T_EQ_INT(bad, 0);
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
 * the light tool of ericw-tools lights it.
 */
static void
fb_sky_cases(void)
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
	/* 2048 x 0 units: 129 samples, written as 127 at least */
	static const fb_kind_t narrow = {SURF_SKY, 4, 1, 0, 0, 2048, 0};
	static const fb_kind_t narrowunlit = {SURF_SKY, 4, 1, 0, -1, 2048, 0};

	fb_loads_kinds(unlit, 2, 12);
	fb_loads_kinds(lit, 2, 24);
	fb_loads_kinds(&narrow, 1, 3 * 129);
	fb_loads_kinds(&narrow, 1, 3 * 127);
	fb_loads_kinds(&narrowunlit, 1, 3 * 127 - 1);
	fb_loads(SURF_SKY, 4, 1, 9, 12, 9);
	fb_loads(SURF_SKY, 4, 1, 10, 12, -1);
	fb_loads(SURF_SKY, 4, 1, -2, 12, -1);
	fb_loads(SURF_SKY, 4, 1, INT_MAX, 12, -1);
}

/* a face of extent 0 has one row of samples; a renderer that raises the extent to 16 reads two */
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

/*
 * FB_WORLD and FB_LIGHTPOINT are the renderer's r_worldmodel and
 * R_LightPoint, and its light file is included too.
 */
#ifdef FB_LIGHTPOINT
static entity_t fb_ent;

/* the map just built is loaded and is the world, with every light style at 1 */
static void
fb_light_world(void)
{
	/* the engine's table is as long (cl_view.c) */
	static lightstyle_t white[MAX_LIGHTSTYLES];
	static cvar_t one = {.value = 1};

	for (int i = 0; i < MAX_LIGHTSTYLES; i++)
	{
		white[i] = (lightstyle_t){{1, 1, 1}, 3};
	}

	r_newrefdef.lightstyles = white;
	r_newrefdef.num_dlights = 0;
	r_modulate = &one;

	Mod_LoadBrushModel(&mod_known[0], fb_map, fb_len);
	Hunk_End();
	FB_WORLD = &mod_known[0];
}

/*
 * A light point over the lit faces of a map, and then over the same faces
 * without samples: it is black there and not the colour of the point
 * before it.
 */
static void
fb_light_point_cases(void)
{
	static const fb_kind_t lit = {0, 4, 1, 0, 0};
	vec3_t p = {8, 8, 8}, color;
	int i;

	fb_build(&lit, 1, 12);
	fb_light_world();

	FB_LIGHTPOINT(&fb_ent, p, color);
	T_CHECK(color[0] > 0.6f && color[1] > 0.6f && color[2] > 0.6f);

	for (i = 0; i < FB_FACES; i++)
	{
		mod_known[0].surfaces[i].samples = NULL;
	}

	FB_LIGHTPOINT(&fb_ent, p, color);
	T_CHECK(color[0] == 0 && color[1] == 0 && color[2] == 0);

	FB_WORLD = NULL;
	fb_free();
}

/* a light point at the corner 16, 16 of a lit square with these texture axes: it is lit, or black */
static void
fb_light_point_corner(const float vecs[2][4], int lit)
{
	static const fb_kind_t kind = {0, 4, 1, 0, 0};
	static const float square[4][3] = {{0, 0, 0}, {16, 0, 0}, {16, 16, 0}, {0, 16, 0}};
	vec3_t p = {16, 16, 8}, color;

	fb_build(&kind, 1, 12);
	fb_shape(square, vecs);
#ifdef FB_RANGE_WHY
	if (!lit)
	{
		/* no light point can reach a face that the map is refused for */
		fb_built_refused(FB_RANGE_WHY);
		return;
	}
#endif
	fb_light_world();

	FB_LIGHTPOINT(&fb_ent, p, color);
	T_CHECK((color[0] > 0.6f) == lit);

	FB_WORLD = NULL;
	fb_free();
}

/*
 * The texture coordinate of the point is 2^31 - 32768, and the face's
 * texturemins, a short, came out as -32768: the difference of the two is
 * no int. The point is not on the face then, and reads no sample.
 */
static void
fb_light_point_far_cases(void)
{
	static const float plain[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}};
	static const float s[2][4] = {{134213632, 0, 0, 32768}, {0, 1, 0, 0}};
	static const float t[2][4] = {{1, 0, 0, 0}, {0, 134213632, 0, 32768}};

	fb_light_point_corner(plain, 1);
	fb_light_point_corner(s, 0);
	fb_light_point_corner(t, 0);
}

/*
 * The same coordinates over a face that loads, for it is 2^-24 units wide:
 * the first is past an int, the second fits one, but its distance from the
 * face's texturemins does not. The point is not on that face, so it has the
 * light of the one below. The upper face has no samples: a light point that
 * took it for a hit would be black, and would read nothing outside the map.
 */
static void
fb_light_point_past_cases(void)
{
	static const fb_kind_t kinds[] = {{0, 4, 1, -1, -1}, {0, 4, 1, 0, 0}};
	static const float far[2][2] = {{268435456, -16}, {134219760, -32768}};
	int i;

	for (i = 0; i < 4; i++)
	{
		const int axis = i & 1;
		const float *f = far[i / 2];
		float corners[4][3] = {{0}}, vecs[2][4] = {{0}};
		vec3_t p = {8, 8, 8}, color;
		cplane_t plane;
		mnode_t below, *top;

		/* a strip along the other axis */
		corners[1][axis] = corners[2][axis] = 1.0f / (1 << 24);
		corners[2][!axis] = corners[3][!axis] = 16;
		vecs[axis][axis] = f[0];
		vecs[axis][3] = f[1];
		vecs[!axis][!axis] = 1;
		p[axis] = 16;

		fb_build(kinds, 2, 12);
		fb_shape(corners, vecs);
		fb_light_world();

		/* face 0 is the far one, face 1 lies 64 units under it */
		top = mod_known[0].nodes;
		below = *top;
		plane = *top->plane;
		plane.dist -= 64;
		below.plane = &plane;
		below.firstsurface = 1;
		top->numsurfaces = below.numsurfaces = 1;
		top->children[1] = &below;

		T_CHECK(mod_known[0].surfaces[0].samples == NULL);
		T_EQ_INT(mod_known[0].surfaces[0].texturemins[axis], (int)f[1]);
		FB_LIGHTPOINT(&fb_ent, p, color);
		T_CHECK(color[0] > 0.6f);

		/* and on the far face the walk ends, in the dark */
		p[axis] = 0;
		FB_LIGHTPOINT(&fb_ent, p, color);
		T_CHECK(color[0] == 0);

		FB_WORLD = NULL;
		fb_free();
	}
}
#endif

/*
 * D14: a map of FB_FACES faces, one node and two leafs, with a submodel of
 * these faces under this head: a node, or -1 - leaf for a submodel that is
 * one leaf (qbsp3 writes them without a face, base2 has one).
 */
static void
fb_submodel(int headnode, int firstface, int numfaces, int ok)
{
	static const fb_kind_t kind = {0, 4, 1, -1, -1};
	dmodel_t models[2] = {{{0}, {0}, {0}, 0, 0, FB_FACES}, {{0}, {0}, {0}, headnode, firstface, numfaces}};

	fb_build(&kind, 1, 0);
	fb_lump(LUMP_MODELS, models, sizeof(models));

	if (ok)
	{
		fb_built_loads(&kind, 1);
	}
	else
	{
		fb_built_refused("submodel 1 ");
	}
}

static void
fb_submodel_cases(void)
{
	fb_submodel(0, 0, FB_FACES, 1);
	fb_submodel(0, FB_FACES - 1, 1, 1);
	fb_submodel(0, FB_FACES, 0, 1);
	fb_submodel(0, FB_FACES, 1, 0);
	fb_submodel(0, 0, FB_FACES + 1, 0);
	fb_submodel(0, FB_FACES + 1, 0, 0);
	fb_submodel(0, -1, 1, 0);
	fb_submodel(0, 1, -1, 0);
	fb_submodel(0, INT_MAX, INT_MAX, 0);

	fb_submodel(1, 0, 1, 0);
	fb_submodel(INT_MAX, 0, 0, 0);
	fb_submodel(-1, 0, 0, 1);
	fb_submodel(-2, FB_FACES, 0, 1);
	fb_submodel(-3, 0, 0, 0);
	fb_submodel(INT_MIN, 0, 0, 0);
	/* no compiler writes a face under a leaf, and it does no harm: no lights are marked from there */
	fb_submodel(-1, 0, 1, 1);
}

/*
 * A map of numfaces faces that share their edges: each has numedges of
 * them, and the last face has lastedges. It loads, or is refused for the
 * reason why. A last face that is broken names an edge the map has not.
 */
static void
fb_shared(int numfaces, int numedges, int lastedges, int broken, const char *why)
{
	static const fb_kind_t kind = {SURF_SKY, 4, 0, -1, -1};
	const int numsurfedges = numedges + lastedges;
	const int facelen = numfaces * sizeof(dface_t), edgelen = numsurfedges * sizeof(int);
	byte *map = calloc(1, sizeof(fb_map) + facelen + edgelen);
	dheader_t *h = (dheader_t *)map;
	dface_t *faces;
	int *surfedges;
	int i;

	T_REQUIRE(map != NULL);
	fb_build(&kind, 1, 0);
	memcpy(map, fb_map, fb_len);
	faces = (dface_t *)(map + fb_len);
	surfedges = (int *)(map + fb_len + facelen);

	for (i = 0; i < numfaces; i++)
	{
		faces[i] = *(const dface_t *)(fb_map + h->lumps[LUMP_FACES].fileofs);
		faces[i].numedges = numedges;
	}

	faces[numfaces - 1].firstedge = numedges;
	faces[numfaces - 1].numedges = lastedges;

	for (i = 0; i < numsurfedges; i++)
	{
		surfedges[i] = 1 + (i % 4);
	}

	surfedges[numsurfedges - 1] = broken ? 5 : 1;
	h->lumps[LUMP_FACES].fileofs = fb_len;
	h->lumps[LUMP_FACES].filelen = facelen;
	h->lumps[LUMP_SURFEDGES].fileofs = fb_len + facelen;
	h->lumps[LUMP_SURFEDGES].filelen = edgelen;

	if (why)
	{
		T_EXPECT_DROP(Mod_LoadBrushModel(&mod_known[0], map, fb_len + facelen + edgelen));
		T_CONSOLE_HAS(why);
	}
	else
	{
		Mod_LoadBrushModel(&mod_known[0], map, fb_len + facelen + edgelen);
		Hunk_End();
		T_EQ_INT(mod_known[0].numsurfaces, numfaces);
		T_EQ_INT(mod_known[0].surfaces[numfaces - 1].numedges, lastedges);
	}

	fb_free();
	free(map);
}

/*
 * The faces, and the edges of all of them together, are held to their
 * limits while the edges are walked, so a map past one is refused at once.
 * There the last face names an edge the map has not, and the reason tells
 * that the walk did not come to it.
 */
static void
fb_shared_cases(void)
{
	_Static_assert(FB_FACES * 4000 == MAX_MAP_SURFEDGES, "the faces of the cases below are at the limit");

	/* the faces at their limit, and one more */
	fb_shared(MAX_MAP_FACES, 3, 3, 0, NULL);
	fb_shared(MAX_MAP_FACES + 1, 3, 3, 1, "65537 faces, more than 65536");

	/* their edges at the limit, and one more */
	fb_shared(FB_FACES, 4000, 4000, 0, NULL);
	fb_shared(FB_FACES, 4000, 4000, 1, "face 63 names edge 5");
	fb_shared(FB_FACES, 4000, 4001, 1, "the first 64 faces have 256001 edges, more than 256000");

	/* the walk ends at the face that passes the limit, not at the last one */
	fb_shared(MAX_MAP_FACES, 32767, 3, 1, "the first 8 faces have 262136 edges, more than 256000");
}

/*
 * The memory a map takes is counted before any of it is asked for. The models
 * lump is one that no earlier check bounds: with as many models as fit into
 * the bound the map is refused for their number, with one more for the
 * memory, and with so many that an int cannot hold the sum for that too.
 */
static void
fb_hunk_cases(void)
{
	static const fb_kind_t kind = {0, 4, 1, -1, -1};
	lump_t models = {0, sizeof(dmodel_t)};
	long long rest;
	int i, most;

	/* what the bound leaves for the models: they are counted as the loader counts them, in whole blocks */
	fb_build(&kind, 1, 0);
	fb_built_loads(&kind, 1);
	rest = MOD_MAX_HUNK - (long long)(maxhunksize - sizeof(size_t) - 32) +
		Mod_CalcLumpHunkSize(&models, sizeof(dmodel_t), sizeof(model_t), 0);
	most = rest / sizeof(model_t);
	models.filelen = most * sizeof(dmodel_t);

	if (Mod_CalcLumpHunkSize(&models, sizeof(dmodel_t), sizeof(model_t), 0) > rest)
	{
		most--;
	}

	for (i = 0; i < 3; i++)
	{
		const int counts[] = {most, most + 1, INT_MAX / (int)sizeof(model_t) + 1};
		const int size = counts[i] * sizeof(dmodel_t);
		byte *map = calloc(1, sizeof(fb_map) + size);
		dheader_t *h = (dheader_t *)map;

		T_REQUIRE(map != NULL);
		fb_build(&kind, 1, 0);
		memcpy(map, fb_map, fb_len);
		h->lumps[LUMP_MODELS].fileofs = fb_len;
		h->lumps[LUMP_MODELS].filelen = size;
		T_EXPECT_DROP(Mod_LoadBrushModel(&mod_known[0], map, fb_len + size));
		T_CONSOLE_HAS(i ? "bytes of memory, more than" : "models, more than");
		fb_free();
		free(map);
	}
}

/* a face whose texinfo the map has not */
static void
fb_texinfo_cases(void)
{
	static const fb_kind_t kind = {0, 4, 1, -1, -1};
	static const short bad[] = {1, 32767, -1, -32768};
	int i;

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		fb_build(&kind, 1, 0);
		((dface_t *)(fb_map + ((dheader_t *)fb_map)->lumps[LUMP_FACES].fileofs))[FB_FACES - 1].texinfo = bad[i];
		fb_built_refused("bad texinfo number");
	}
}

/*
 * D10: a renderer that cuts a warped face cuts one of 60 edges at most, and
 * copies them into an array of 60 first: one with more is refused before
 * that. A half that a cut leaves has 60 at most too.
 */
static void
fb_warp_cases(void)
{
	static const char why[] = FB_WARP_WHY;
	/* the corners are on both sides of the cut in turn, so each half gets 3 for every 2 of them */
	static const float zigzag[4][3] = {{0, 0, 0}, {128, 0, 0}, {0, 16, 0}, {128, 16, 0}};
	static const float vecs[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}};
	static const fb_kind_t taken = {SURF_WARP, 40, 1, -1, -1};
	static const fb_kind_t refused[] = {{SURF_WARP, 44, 1, -1, -1}, {SURF_WARP, 60, 1, -1, -1}};
	/* more than 9999 units from the origin on each axis */
	static const float far[2][4][3] = {
		{{20000, 20000, 20000}, {20064, 20000, 20000}, {20064, 20064, 20000}, {20000, 20064, 20000}},
		{{-20000, -20000, -20000}, {-20064, -20000, -20000}, {-20064, -20064, -20000}, {-20000, -20064, -20000}},
	};
	static const fb_kind_t square = {SURF_WARP, 4, 1, -1, -1};
	int i;

	fb_loads(SURF_WARP, 4, 1, -1, 0, -1);
	fb_loads(SURF_WARP, 60, 1, -1, 0, -1);
	FB_WARP_CUTS = 0;
	fb_refused(SURF_WARP, 61, 1, -1, 0, why);
	fb_refused(SURF_WARP, FB_SURFEDGES, 1, -1, 0, why);
	T_EQ_INT(FB_WARP_CUTS, 0);

	fb_build(&taken, 1, 0);
	fb_shape(zigzag, vecs);
	fb_built_loads(&taken, 1);

	for (i = 0; i < (int)ARRLEN(refused); i++)
	{
		fb_build(&refused[i], 1, 0);
		fb_shape(zigzag, vecs);
		FB_WARP_CUTS = 0;
		fb_built_refused(why);
		T_EQ_INT(FB_WARP_CUTS, 1);
	}

	for (i = 0; i < (int)ARRLEN(far); i++)
	{
		fb_build(&square, 1, 0);
		fb_shape(far[i], vecs);
		fb_built_loads(&square, 1);
	}
}

#endif
