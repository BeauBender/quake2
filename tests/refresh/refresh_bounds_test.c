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
 * Host test of the face bounds of the gl1, gl3 and software renderers
 * (FIX17, defects D10 and D12 of docs/audits/asset-loaders.md). The real
 * loader of the renderer named by -DT_GL1, -DT_GL3 or -DT_SOFT is
 * compiled whole (gl1_model.c with gl1_warp.c, gl3_model.c with
 * gl3_warp.c, sw_model.c), and its Mod_LoadFaces, which calls the real
 * warp subdivision, is fed a crafted face lump. A bad value must come
 * back as a Com_Error(ERR_DROP) (a longjmp here); an out-of-bounds read
 * or a stack overflow is an AddressSanitizer report, so the test is
 * built with it. tests/check-refresh-bounds.sh builds and runs the three.
 *
 * =======================================================================
 */

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/files/surfbounds.h"

#if defined(T_GL1)
 #include "../../src/client/refresh/gl1/gl1_model.c"
 #include "../../src/client/refresh/gl1/gl1_warp.c"
 #define MODEL_T model_t
#elif defined(T_GL3)
 #include "../../src/client/refresh/gl3/gl3_model.c"
 #include "../../src/client/refresh/gl3/gl3_warp.c"
 #define MODEL_T gl3model_t
#elif defined(T_SOFT)
 #include "../../src/client/refresh/soft/sw_model.c"
 #define MODEL_T model_t
#else
 #error define T_GL1, T_GL3 or T_SOFT
#endif

static jmp_buf refused;
static char refusal[256];
static int failed, checks;

/* the engine's error: the loader's refusal comes back here */
void
Com_Error(int code, const char *fmt, ...)
{
	va_list ap;

	(void)code;
	va_start(ap, fmt);
	vsnprintf(refusal, sizeof(refusal), fmt, ap);
	va_end(ap);
	longjmp(refused, 1);
}

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void *Hunk_Alloc(int size) { return calloc(1, size > 0 ? size : 1); }

static cvar_t fixsurfsky;
cvar_t *r_fixsurfsky = &fixsurfsky;
refimport_t ri;
cvar_t *r_farsee;

#if defined(T_GL1)
void LM_BeginBuildingLightmaps(model_t *m) { (void)m; }
void LM_CreateSurfaceLightmap(msurface_t *s) { (void)s; }
void LM_BuildPolygonFromSurface(model_t *m, msurface_t *s) { (void)m; (void)s; }
void LM_EndBuildingLightmaps(void) { }
image_t *r_notexture;
void R_SetBufferIndices(GLenum p, GLuint n) { (void)p; (void)n; }
image_t *R_FindImage(const char *n, imagetype_t t) { (void)n; (void)t; return NULL; }
#elif defined(T_GL3)
void GL3_LM_BeginBuildingLightmaps(gl3model_t *m) { (void)m; }
void GL3_LM_CreateSurfaceLightmap(msurface_t *s) { (void)s; }
void GL3_LM_BuildPolygonFromSurface(gl3model_t *m, msurface_t *s) { (void)m; (void)s; }
void GL3_LM_EndBuildingLightmaps(void) { }
#endif

#define CHECK(cond) do { checks++; if (!(cond)) { failed++; \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

enum { NVERT = 4, MAXEDGES = 100 };

/* a model of one square (16 x 16 units: 2 x 2 lightmap samples, 12 bytes a style) */
static MODEL_T mdl;
static mvertex_t verts[NVERT];
static medge_t edges[5];
static int surfedges[MAXEDGES];
static cplane_t plane;
static mtexinfo_t tex;
static byte lightdata[64];

static void
setup(int texflags, int lightlen)
{
	int i;

	memset(&mdl, 0, sizeof(mdl));
	memset(verts, 0, sizeof(verts));
	memset(edges, 0, sizeof(edges));
	memset(&tex, 0, sizeof(tex));
	memset(&plane, 0, sizeof(plane));
	memset(lightdata, 0x55, sizeof(lightdata));

	verts[1].position[0] = 16;
	verts[2].position[0] = 16;
	verts[2].position[1] = 16;
	verts[3].position[1] = 16;

	for (i = 1; i <= 4; i++)
	{
		edges[i].v[0] = (unsigned short)(i - 1);
		edges[i].v[1] = (unsigned short)(i % 4);
	}

	for (i = 0; i < MAXEDGES; i++)
	{
		surfedges[i] = 1 + (i % 4);
	}

	plane.normal[2] = 1;
	tex.vecs[0][0] = 1;
	tex.vecs[1][1] = 1;
	tex.flags = texflags;
#if defined(T_SOFT) || defined(T_GL1)
	tex.image = (image_t *)&tex;
#endif

	mdl.vertexes = verts;
	mdl.numvertexes = NVERT;
	mdl.edges = edges;
	mdl.numedges = 5;
	mdl.surfedges = surfedges;
	mdl.numsurfedges = MAXEDGES;
	mdl.planes = &plane;
	mdl.numplanes = 1;
	mdl.texinfo = &tex;
	mdl.numtexinfo = 1;
	mdl.lightdata = lightlen ? lightdata : NULL;
	mdl.lightlen = lightlen;
	strcpy(mdl.name, "maps/crafted.bsp");
}

/* 1 when the face loads, 0 when it was refused (refusal holds the text) */
static int nstyles = 1;

static int
load_face(int numedges, int lightofs)
{
	static dface_t face;
	lump_t lump;

	memset(&face, 0, sizeof(face));
	face.numedges = (short)numedges;
	face.styles[0] = 0;
	face.styles[1] = nstyles > 1 ? 1 : 255;
	face.styles[2] = 255;
	face.styles[3] = 255;
	face.lightofs = lightofs;
	lump.fileofs = 0;
	lump.filelen = sizeof(face);
	refusal[0] = 0;

	if (setjmp(refused))
	{
		return 0;
	}

	Mod_LoadFaces(&mdl, (byte *)&face, &lump);
	return 1;
}

int
main(void)
{
	Swap_Init();

	/* D12: the samples a face reads lie inside the lighting lump (12 bytes a style, one style) */
	setup(0, 12);
	CHECK(load_face(4, -1));
	CHECK(mdl.surfaces[0].samples == NULL);
	setup(0, 12);
	CHECK(load_face(4, 0));
	CHECK(mdl.surfaces[0].samples == lightdata);
	setup(0, 24);
	CHECK(load_face(4, 12));
	setup(0, 12);
	CHECK(!load_face(4, 1));      /* one byte too far */
	setup(0, 12);
	CHECK(!load_face(4, 13));     /* past the lump */
	setup(0, 12);
	CHECK(!load_face(4, 0x40000000));
	setup(0, 12);
	CHECK(!load_face(4, -2));     /* only -1 is no light */
	setup(0, 12);
	CHECK(!load_face(4, (int)0x80000000));
	setup(0, 11);
	CHECK(!load_face(4, 0));      /* the lump is a byte short for the run */
	setup(0, 0);
	CHECK(!load_face(4, 0));      /* no lighting lump at all */
	setup(0, 0);
	CHECK(load_face(4, -1));
	/* a warped face reads no lightmap: its offset is never used */
	setup(SURF_WARP, 12);
	CHECK(load_face(4, 0x40000000));

	/* D10: the warp subdivision bounds the edge count before it copies the vertices */
#if !defined(T_SOFT)
	setup(SURF_WARP, 0);
	CHECK(load_face(4, -1));
	setup(SURF_WARP, 0);
	CHECK(load_face(MOD_MAX_WARP_EDGES, -1));
	setup(SURF_WARP, 0);
	CHECK(!load_face(MOD_MAX_WARP_EDGES + 1, -1));
	CHECK(strstr(refusal, "edges") != NULL);
	setup(SURF_WARP, 0);
	CHECK(!load_face(MAXEDGES, -1));
#endif

	/* several styles: each one is its own run of samples */
	nstyles = 2;
	setup(0, 23);
	CHECK(!load_face(4, 0));      /* one byte short of two runs */
	setup(0, 24);
	CHECK(load_face(4, 0));
	nstyles = 1;

	printf("refresh_bounds_test: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
