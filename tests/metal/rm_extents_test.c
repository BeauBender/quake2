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
 * The size of a face's light map in ref_metal (FIX475): the one the light
 * tool wrote, for faces where another way of rounding gives another. The
 * faces are those of fb_size_cases (tests/unit/facebounds.h, where the
 * loaders of ref_metal and ref_soft run them). tests/check-ref-metal.sh copies the real text of
 * Mod_CalcSurfaceExtents of rm_model.c into extents_body.c, which this
 * file includes; the whole loader, with two of these faces, is in
 * rm_lightload_test.c (test_turned).
 *
 * =======================================================================
 */

#include "../../src/client/refresh/ref_shared.h"
#include "../../src/client/refresh/files/surfbounds.h"
#include "../../src/client/refresh/metal/header/rmb.h"

/* the fields of the two types that the copied text reads */
typedef struct
{
	int firstedge, numedges;
	short texturemins[2], extents[2];
	mtexinfo_t *texinfo;
} msurface_t;

typedef struct
{
	int *surfedges;
	medge_t *edges;
	mvertex_t *vertexes;
	msurface_t *surfaces;
} model_t;

static int refused;

/* what shared.c prints with */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

static void
RM_Refuse(model_t *mod, const char *fmt, ...)
{
	(void)mod;
	(void)fmt;
	refused++;
}

#include "extents_body.c"

static const struct
{
	mvertex_t corners[4];
	float vecs[2][4];
	short mins[2], extents[2];
} faces[] = {
	/* turned by 60 degrees, 5 x 5 samples: 5 x 6 when the sum is fused, 6 x 6 in double */
	{
		{{{488, 920, 0}}, {{520, 975.425598f, 0}}, {{478.430786f, 999.425598f, 0}}, {{446.430786f, 944, 0}}},
		{{0.5f, 0.866025388f, 0, -16.743372f}, {0.866025388f, -0.5f, 0, 37.3796043f}},
		{1024, -64}, {64, 64}
	},
	/* an upright wall, its texture turned by 45 degrees, 5 x 4: a row more before the first when fused */
	{
		{{{64, -504, 440}}, {{64, -472, 440}}, {{64, -472, 472}}, {{64, -504, 472}}},
		{{0, 0.707106769f, -0.707106769f, 0}, {0, -0.707106769f, -0.707106769f, 0}},
		{-704, 0}, {64, 48}
	},
	/* turned by 20 degrees, 5 x 5: 5 x 4 when fused, in double and in double rounded to float */
	{
		{{{-480, 904, 0}}, {{-419.85968f, 925.889282f, 0}}, {{-436.276642f, 970.994507f, 0}}, {{-496.416962f, 949.105225f, 0}}},
		{{0.939692616f, 0.342020154f, 0, 253.866241f}, {-0.342020154f, 0.939692616f, 0, -981.651794f}},
		{112, 32}, {64, 64}
	},
};

int
main(void)
{
	/* the third edge is stored the other way round, as a face's neighbour has it */
	static int surfedges[4] = {1, 2, -3, 4};
	static medge_t edges[5] = {{{0, 0}, 0}, {{0, 1}, 0}, {{1, 2}, 0}, {{3, 2}, 0}, {{3, 0}, 0}};
	int i, checks = 0, failures = 0;

	for (i = 0; i < (int)(sizeof(faces) / sizeof(faces[0])); i++)
	{
		mvertex_t vertexes[4];
		mtexinfo_t tex;
		msurface_t surf;
		model_t mod = {surfedges, edges, vertexes, &surf};

		memset(&tex, 0, sizeof(tex));
		memset(&surf, 0, sizeof(surf));
		memcpy(vertexes, faces[i].corners, sizeof(vertexes));
		memcpy(tex.vecs, faces[i].vecs, sizeof(tex.vecs));
		surf.numedges = 4;
		surf.texinfo = &tex;

		Mod_CalcSurfaceExtents(&mod, &surf);
		checks++;

		if (refused || memcmp(surf.texturemins, faces[i].mins, sizeof(surf.texturemins)) ||
			memcmp(surf.extents, faces[i].extents, sizeof(surf.extents)))
		{
			failures++;
			printf("FAIL face %d: extents %d %d from %d %d, want %d %d from %d %d\n", i,
				surf.extents[0], surf.extents[1], surf.texturemins[0], surf.texturemins[1],
				faces[i].extents[0], faces[i].extents[1], faces[i].mins[0], faces[i].mins[1]);
		}
	}

	printf("rm_extents_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
