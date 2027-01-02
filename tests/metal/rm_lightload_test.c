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
 * The light data of a map from the file to the light maps and the light
 * under an entity (FIX473, FIX477): src/client/refresh/metal/rm_model.c,
 * included whole, with rm_light.c, rm_lightmap.c, rm_pure.c, rm_rtdir.c
 * and the shared loaders as they ship. The maps are made here: square
 * faces side by side on the plane z = 0, or one face of any shape, one
 * node, two leaves. The engine, the images and the back end are stubs, and
 * every Hunk_Alloc is an allocation of its own, so that the address
 * sanitizer sees a read outside the light data and the room behind it. And
 * a map whose lumps start anywhere in the file (FIX496). Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <setjmp.h>
#include <stdarg.h>
#include <sanitizer/asan_interface.h>

#include "../../src/client/refresh/metal/rm_model.c"
#include "../../src/client/refresh/metal/header/rm_rtdir.h"
#include "../../src/client/refresh/metal/common/rm_pres_table.h"
#define PM_WORLD
#include "../unit/placedmap.h"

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

/* ---- the engine and the back end ---- */

refimport_t ri;
refdef_t r_newrefdef;
image_t gltextures[MAX_GLTEXTURES];
image_t *r_notexture = gltextures;
int registration_sequence, r_framecount;
byte gammatable[256];
vec3_t vup, vpn, vright;

static cvar_t t_zero, t_modulate, t_fixsky, t_level, t_colorlight = { .value = 1 }, t_drawents = { .value = 1 };
cvar_t *metal_stats = &t_zero, *gl1_flashblend = &t_zero, *gl1_minlight = &t_zero;
cvar_t *r_modulate = &t_modulate, *r_fixsurfsky = &t_fixsky, *r_lightlevel = &t_level;
cvar_t *gl3_colorlight = &t_colorlight, *r_drawentities = &t_drawents;
static cvar_t t_pixel = { .name = "r_pixel_dlights" }, t_dynamic = { .value = 1 };
cvar_t *r_pixel_dlights = &t_pixel, *gl1_dynamic = &t_dynamic;
float rm_sw_gamma = 1;

static byte t_file[3 << 20];
static int t_len;
static jmp_buf t_drop;
static char t_why[512];

static void *t_hunk[64];
static int t_hunksize[64];
static int t_nhunk, t_hunkleft;

static void __attribute__((noreturn)) t_error(int level, const char *fmt, ...);

void *
Hunk_Begin(int maxsize)
{
	t_nhunk = 0;
	t_hunkleft = maxsize;
	return t_hunk;
}

/*
 * The hunk's bytes are 0 and one allocation follows the other. The room
 * behind the light data is the one thing that is read past the end of the
 * allocation before it: here it is the end of that allocation, without the
 * up to 31 bytes that the hunk rounds up. Until the loader asks for it,
 * nothing may touch it.
 */
void *
Hunk_Alloc(int size)
{
	byte *p;

	if (((size + 31) & ~31) > t_hunkleft)
	{
		t_error(ERR_FATAL, "Hunk_Alloc: overflow");
	}

	t_hunkleft -= (size + 31) & ~31;

	if ((size == MOD_LIGHT_ROOM) && t_nhunk)
	{
		p = (byte *)t_hunk[t_nhunk - 1] + t_hunksize[t_nhunk - 1];
		ASAN_UNPOISON_MEMORY_REGION(p, size);
		return p;
	}

	if (t_nhunk == 64)
	{
		abort();
	}

	p = calloc(1, size + MOD_LIGHT_ROOM);
	ASAN_POISON_MEMORY_REGION(p + size, MOD_LIGHT_ROOM);
	t_hunksize[t_nhunk] = size;
	t_hunk[t_nhunk++] = p;
	return p;
}

int
Hunk_End(void)
{
	return 0;
}

void
Hunk_Free(void *base)
{
	(void)base;

	while (t_nhunk)
	{
		free(t_hunk[--t_nhunk]);
	}
}

static void
t_error(int level, const char *fmt, ...)
{
	va_list ap;

	(void)level;
	va_start(ap, fmt);
	vsnprintf(t_why, sizeof(t_why), fmt, ap);
	va_end(ap);
	longjmp(t_drop, 1);
}

static int
t_load(const char *name, void **buf)
{
	(void)name;
	*buf = malloc(t_len);
	memcpy(*buf, t_file, t_len);
	return t_len;
}

static void
t_free(void *buf)
{
	free(buf);
}

static cvar_t *
t_cvar(const char *name, const char *value, int flags)
{
	(void)name;
	(void)value;
	(void)flags;
	return &t_zero;
}

void Com_Printf(const char *msg, ...) { (void)msg; }
void Com_Error(int code, const char *fmt, ...) { (void)code; (void)fmt; abort(); }
void R_Printf(int level, const char *msg, ...) { (void)level; (void)msg; }
struct image_s *GetTexImage(const char *n, findimage_t f) { (void)n; (void)f; return gltextures; }
image_t *R_FindImage(const char *n, imagetype_t t) { (void)n; (void)t; return gltextures; }
void R_BeginImageRegistration(void) { registration_sequence++; }
qboolean R_ImageHasFreeSpace(void) { return true; }
void R_FreeUnusedImages(void) { }
int RM_SubdivideSurface(model_t *m, rm_world_t *w, msurface_t *fa) { (void)m; (void)w; (void)fa; return 1; }
void RM_FX_Reset(void) { }
void RM_FX_MapLoaded(void) { }
void RM_Detail_MapLoaded(void) { }
void RM_GB_Reset(void) { }
int RM_RT_MapLoaded(void) { return 0; }
void RM_RT_ModelFree(const struct model_s *m) { (void)m; }
void RM_RTD_MapLoaded(void) { }
void RM_RTD_BrushLoaded(const char *n, const byte *b, const dheader_t *h) { (void)n; (void)b; (void)h; }
void RM_MD5_Load(model_t *m, const void *file, int filelen) { (void)m; (void)file; (void)filelen; }
void RM_Skin_MD2(const model_t *m, const void *file, int len) { (void)m; (void)file; (void)len; }
void RM_MD5_Free(struct rm_md5_s *m) { (void)m; }
void RM_MD5_Map(void) { }
void rmb_keep_drop(void) { }
void RM_Marks_NewMap(void) { }
int R_BurstFile(const char *name, const void *file, int len) { (void)name; (void)file; (void)len; return 0; }   /* TASK457: no model here is an explosion's */
void RM_MD5_Register(const model_t *m) { (void)m; }
int rmb_buffer_static(const void *data, size_t size) { (void)data; (void)size; return 1; }
void rmb_buffer_free(int id) { (void)id; }
int rmb_texture_array(int slices) { (void)slices; return 1; }
void rmb_texture_free(int id) { (void)id; }

static rm_plights_t t_lights;   /* the last that the front end sent; a count of 0 is none */

void
rmb_draw_lights(const rm_plights_t *l)
{
	memset(&t_lights, 0, sizeof(t_lights));

	if (l)
	{
		t_lights = *l;
	}
}

int
rmb_texture_region(int id, int slice, int x, int y, int w, int h, const unsigned char *rgba, long stride)
{
	(void)id;
	(void)slice;
	(void)x;
	(void)y;
	(void)w;
	(void)h;
	(void)rgba;
	(void)stride;
	return 1;
}

int
rmb_draw_alias(const rm_avert_t *v, unsigned nv, const unsigned short *idx, unsigned long ni, const rmb_alias_draw_t *d,
		const float *mvp, const rm_viewport_t *vp)
{
	(void)v;
	(void)nv;
	(void)idx;
	(void)ni;
	(void)d;
	(void)mvp;
	(void)vp;
	return 1;
}

static int t_pres = RM_PRES_STOCK;

float
RM_Effect(const cvar_t *cv)
{
	float v;

	return rm_pres_row(t_pres, cv->name ? cv->name : "", &v) ? v : cv->value;
}

/* ---- a map ---- */

/* a face of size by size units: (size / 16 + 1) luxels a side */
typedef struct
{
	int flags, size, ofs;
	byte styles[MAXLIGHTMAPS];
} t_face_t;

static void *
t_lump(int lump, int size)
{
	dheader_t *h = (dheader_t *)t_file;

	h->lumps[lump].fileofs = t_len;
	h->lumps[lump].filelen = size;
	t_len += (size + 3) & ~3;

	if (t_len > (int)sizeof(t_file))
	{
		abort();
	}

	return t_file + h->lumps[lump].fileofs;
}

/* the corners and the texture vectors of a turned face */
typedef struct
{
	float corners[4][3], vecs[2][4];
} t_shape_t;

static const t_shape_t *t_shape;   /* the first face's, when not NULL */

/* the light data's byte i, never 0 or 255 */
static byte
t_light(int i)
{
	return (byte)(1 + i % 253);
}

/* loads a map of the n faces with lightlen bytes of light data: 1, or 0 when it is refused (t_why) */
static int
t_map(const char *name, const t_face_t *f, int n, int lightlen)
{
	dheader_t *h = (dheader_t *)t_file;
	dvertex_t *v;
	dedge_t *e;
	int *se, i, k, x = 0;
	texinfo_t *t;
	dface_t *df;
	dnode_t *node;
	dleaf_t *leaf;
	byte *light;

	memset(t_file, 0, sizeof(t_file));
	t_len = sizeof(dheader_t);
	h->ident = IDBSPHEADER;
	h->version = BSPVERSION;

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		t_lump(i, 0);
	}

	((dplane_t *)t_lump(LUMP_PLANES, sizeof(dplane_t)))->normal[2] = 1;
	v = t_lump(LUMP_VERTEXES, n * 4 * sizeof(*v));
	e = t_lump(LUMP_EDGES, (n * 4 + 1) * sizeof(*e));
	se = t_lump(LUMP_SURFEDGES, n * 4 * sizeof(*se));
	t = t_lump(LUMP_TEXINFO, n * sizeof(*t));
	df = t_lump(LUMP_FACES, n * sizeof(*df));

	for (i = 0; i < n; x += f[i].size, i++)
	{
		for (k = 0; k < 4; k++)
		{
			v[i * 4 + k].point[0] = x + (((k == 1) || (k == 2)) ? f[i].size : 0);
			v[i * 4 + k].point[1] = (k >= 2) ? f[i].size : 0;
			e[i * 4 + k + 1].v[0] = i * 4 + k;
			e[i * 4 + k + 1].v[1] = i * 4 + (k + 1) % 4;
			se[i * 4 + k] = i * 4 + k + 1;
		}

		t[i].vecs[0][0] = t[i].vecs[1][1] = 1;

		if (t_shape && !i)
		{
			memcpy(v, t_shape->corners, sizeof(t_shape->corners));
			memcpy(t[i].vecs, t_shape->vecs, sizeof(t[i].vecs));
		}

		t[i].flags = f[i].flags;
		t[i].nexttexinfo = -1;
		df[i].firstedge = i * 4;
		df[i].numedges = 4;
		df[i].texinfo = i;
		df[i].lightofs = f[i].ofs;
		memcpy(df[i].styles, f[i].styles, sizeof(df[i].styles));
	}

	node = t_lump(LUMP_NODES, sizeof(*node));
	node->children[0] = -1;
	node->children[1] = -2;
	node->numfaces = n;
	leaf = t_lump(LUMP_LEAFS, 2 * sizeof(*leaf));
	leaf[1].contents = CONTENTS_SOLID;
	leaf[0].cluster = leaf[1].cluster = -1;
	((dmodel_t *)t_lump(LUMP_MODELS, sizeof(dmodel_t)))->numfaces = n;
	light = t_lump(LUMP_LIGHTING, lightlen);

	for (i = 0; i < lightlen; i++)
	{
		light[i] = t_light(i);
	}

	t_why[0] = 0;

	if (setjmp(t_drop))
	{
		return 0;
	}

	RI_BeginRegistration(name);
	RI_EndRegistration();
	return 1;
}

/* 1 when the world's light data and its length say the same, for the world and its model 0 */
static int
t_data(int len)
{
	const model_t *w = r_worldmodel, *m = w->submodels;

	return (w->lightlen == len) && ((w->lightdata != NULL) == (len > 0)) &&
		(m->lightlen == w->lightlen) && (m->lightdata == w->lightdata);
}

/* 1 when face i's rectangle of the light map is full bright, as gl1 stores it: 255 through the gamma table, alpha 255 */
static int
t_bright(int i)
{
	const msurface_t *fa = &r_worldmodel->surfaces[i];
	const byte *b = LM_SliceBuffer(fa->lightmaptexturenum), *p;
	int smax, tmax, s, t;

	if (!b || !rm_lm_size(fa->extents[0], fa->extents[1], &smax, &tmax))
	{
		return 0;
	}

	for (t = 0; t < tmax; t++)
	{
		for (s = 0; s < smax; s++)
		{
			p = b + ((fa->light_t + t) * RM_LM_WIDTH + fa->light_s + s) * RM_LM_BYTES;

			if ((p[0] != gammatable[255]) || (p[1] != p[0]) || (p[2] != p[0]) || (p[3] != 255))
			{
				return 0;
			}
		}
	}

	return 1;
}

/* the light data's byte i as a face reads it: 0 in the room behind the len bytes */
static int
t_byte(int i, int len)
{
	return (i < len) ? t_light(i) : 0;
}

/*
 * 1 when face i, with samples at ofs of len bytes of light data and one
 * style, is drawn as gl1 draws it (R_BuildLightMap): its luxels are the
 * samples in turn, row by row with its own width, and black past the data
 */
static int
t_drawn(int i, int ofs, int len)
{
	const msurface_t *fa = &r_worldmodel->surfaces[i];
	const byte *b = LM_SliceBuffer(fa->lightmaptexturenum), *p;
	int smax, tmax, k, c;

	if (!b || !rm_lm_size(fa->extents[0], fa->extents[1], &smax, &tmax))
	{
		return 0;
	}

	for (k = 0; k < smax * tmax; k++)
	{
		p = b + ((fa->light_t + k / smax) * RM_LM_WIDTH + fa->light_s + k % smax) * RM_LM_BYTES;

		for (c = 0; c < 3; c++)
		{
			if (p[c] != gammatable[t_byte(ofs + k * 3 + c, len)])
			{
				return 0;
			}
		}
	}

	return 1;
}

/* the light under an entity above luxel s, t of face i, whose texture vectors lie in the plane z = 0 */
static void
t_point(int i, int s, int t, vec3_t color)
{
	const msurface_t *fa = &r_worldmodel->surfaces[i];
	const float (*a)[4] = (const float (*)[4])fa->texinfo->vecs;
	float det = a[0][0] * a[1][1] - a[0][1] * a[1][0], c[2];
	entity_t e;
	int k;

	/* half a unit further from 0 than the luxel: the truncation takes that away, and no rounding matters */
	c[0] = fa->texturemins[0] + s * 16;
	c[1] = fa->texturemins[1] + t * 16;

	for (k = 0; k < 2; k++)
	{
		c[k] += ((c[k] < 0) ? -0.5f : 0.5f) - a[k][3];
	}

	memset(&e, 0, sizeof(e));
	e.origin[0] = (c[0] * a[1][1] - c[1] * a[0][1]) / det;
	e.origin[1] = (c[1] * a[0][0] - c[0] * a[1][0]) / det;
	e.origin[2] = 24;
	R_LightPoint(&e, e.origin, color);
}

static int
t_is(const vec3_t c, float r, float g, float b)
{
	return (fabsf(c[0] - r) < 1e-5f) && (fabsf(c[1] - g) < 1e-5f) && (fabsf(c[2] - b) < 1e-5f);
}

/* ---- the tests ---- */

/*
 * A map without light data loads whatever its offsets say, and is drawn as
 * gl1 draws it: every luxel 255 whatever r_modulate is and whatever
 * dynamic light touches it, and an entity lit by 1. Its mutant:
 * Mod_LightRun without its "no light data" refuses the map.
 */
static void
test_no_light(void)
{
	static const t_face_t f[] = {
		{ 0, 64, 0, { 0, 0, 0, 0 } },
		{ 0, 224, 0, { 0, 0, 0, 0 } },
		{ 0, 64, -1, { 255, 255, 255, 255 } },
		{ 0, 64, 12345, { 0, 5, 255, 255 } },
		{ 0, 64, -7, { 0, 255, 255, 255 } },
		{ SURF_TRANS33, 64, 0, { 0, 0, 0, 0 } },
		{ SURF_SKY, 1024, 0, { 0, 0, 0, 0 } },
		{ SURF_WARP, 64, 0, { 0, 0, 0, 0 } },
	};
	const int n = sizeof(f) / sizeof(f[0]);
	dlight_t dl;
	vec3_t c;
	int i;

	t_modulate.value = 0.5f;   /* below 1: above it the store scales a luxel back to 255 */
	CHECK(t_map("nolight", f, n, 0));

	if (!r_worldmodel)
	{
		printf("refused: %s\n", t_why);
		t_modulate.value = 1;
		return;
	}

	CHECK(t_data(0));

	memset(&dl, 0, sizeof(dl));
	dl.origin[2] = 8;
	dl.intensity = 4000;
	dl.color[0] = 1;
	r_newrefdef.dlights = &dl;
	r_newrefdef.num_dlights = 1;

	for (i = 0; i < n; i++)
	{
		msurface_t *fa = &r_worldmodel->surfaces[i];

		CHECK(!fa->samples);
		t_point(i, 1, 1, c);
		CHECK(t_is(c, 1, 1, 1));

		if (fa->texinfo->flags)
		{
			CHECK(fa->lightmaptexturenum == -1);
			continue;
		}

		CHECK(t_bright(i));
		fa->dlightframe = r_framecount;
		fa->dlightbits = 1;
		CHECK(R_BuildLightMap(fa, LM_SliceBuffer(fa->lightmaptexturenum) +
				(fa->light_t * RM_LM_WIDTH + fa->light_s) * RM_LM_BYTES, RM_LM_WIDTH * RM_LM_BYTES));
		CHECK(t_bright(i));
	}

	r_newrefdef.num_dlights = 0;
	t_modulate.value = 1;
}

/*
 * A lit map loads with a sky face whose run, which the light tool never
 * writes, passes the light data: the sky has no samples and the lit face
 * keeps its own. Its mutant: Mod_LightRun without its sky case refuses the
 * map. A sky face whose run fits, with 32 units less on each axis at the
 * most, keeps its samples (its mutant: no samples for any sky face), and
 * the light under an entity on its last luxel stays in the room.
 */
static void
test_sky(void)
{
	static const t_face_t f[] = {
		{ SURF_SKY, 1024, 0, { 0, 0, 0, 0 } },
		{ 0, 224, 0, { 0, 255, 255, 255 } },
	};
	const int fits = 65 * 65 * 3 * 4, least = 63 * 63 * 3 * 4;
	const msurface_t *fa;
	vec3_t c;
	int fix;

	for (fix = 0; fix < 2; fix++)
	{
		t_fixsky.value = fix;
		CHECK(t_map("sky", f, 2, 43263));

		if (!r_worldmodel)
		{
			printf("refused: %s\n", t_why);
			continue;
		}

		CHECK(t_data(43263));
		fa = r_worldmodel->surfaces;
		CHECK(!fa[0].samples && (fa[1].samples == r_worldmodel->lightdata));
		CHECK(!t_bright(1));

		/* the entity over the lit face has its light; over the sky's last luxel nothing outside the data is read */
		t_point(1, 14, 14, c);
		CHECK(t_is(c, t_light(672) / 255.0f, t_light(673) / 255.0f, t_light(674) / 255.0f));

		/* gl3_colorlight 0 (TASK382): the same light without its colour, under a model and in the lightmap */
		{
			const float grey = (t_light(672) + t_light(673) + t_light(674)) / 3.0f / 255.0f;
			const byte *lm = LM_SliceBuffer(fa[1].lightmaptexturenum) +
				(fa[1].light_t * RM_LM_WIDTH + fa[1].light_s) * RM_LM_BYTES;

			CHECK((lm[0] != lm[1]) || (lm[1] != lm[2]));
			t_colorlight.value = 0;
			t_point(1, 14, 14, c);
			CHECK(t_is(c, grey, grey, grey));
			r_worldmodel->surfaces[1].dirty_lightmap = false;
			R_LightColorChanged();
			CHECK(fa[1].dirty_lightmap);
			CHECK(R_BuildLightMap(&r_worldmodel->surfaces[1], (byte *)lm, RM_LM_WIDTH * RM_LM_BYTES));
			CHECK((lm[0] == lm[1]) && (lm[1] == lm[2]));
			t_colorlight.value = 1;
		}
		t_point(0, 64, 64, c);

		CHECK(t_map("skyfit", f, 2, fits) && t_data(fits));
		CHECK(r_worldmodel && (r_worldmodel->surfaces[0].samples == r_worldmodel->lightdata));
		CHECK(t_map("skyleast", f, 2, least) && t_data(least));
		CHECK(r_worldmodel && (r_worldmodel->surfaces[0].samples == r_worldmodel->lightdata));
		t_point(0, 64, 64, c);
		CHECK(t_map("skyshort", f, 2, least - 1) && !r_worldmodel->surfaces[0].samples);
	}

	t_fixsky.value = 0;
}

/*
 * A face that is lit, or translucent (the light under an entity reads
 * it), whose samples lie further out than a light tool's rounding explains
 * refuses the map; one whose run ends with the data loads, and the light
 * under an entity on its last luxel reads the last byte of every style and
 * none after it. The least run is 3 by 3 luxels of the 5 by 5: it loads,
 * and one byte less does not. Its mutants: Mod_LightRun that gives such a
 * face no samples, or reads it, and 48 units of slack for 32.
 */
static void
test_refused(void)
{
	/* 5 by 5 luxels of three styles: 225 bytes */
	static const t_face_t f[] = {
		{ 0, 64, 100, { 0, 1, 2, 255 } },
		{ SURF_TRANS66, 64, 100, { 0, 1, 2, 255 } },
	};
	t_face_t bad;
	vec3_t c;
	int i;

	for (i = 0; i < 2; i++)
	{
		CHECK(t_map("exact", &f[i], 1, 325) && t_data(325));

		if (r_worldmodel)
		{
			CHECK(r_worldmodel->surfaces[0].samples == r_worldmodel->lightdata + 100);
			t_point(0, 4, 4, c);
			CHECK(t_is(c, (t_light(172) + t_light(247) + t_light(322)) / 255.0f,
					(t_light(173) + t_light(248) + t_light(323)) / 255.0f,
					(t_light(174) + t_light(249) + t_light(324)) / 255.0f));
		}

		CHECK(t_map("least", &f[i], 1, 181) && t_data(181));
		CHECK(!t_map("short", &f[i], 1, 180) && !r_worldmodel);
		CHECK(strstr(t_why, "surface 0 has its light samples at 100, outside the 180 bytes of light data"));

		bad = f[i];
		bad.ofs = 1000000;
		CHECK(!t_map("past", &bad, 1, 325) && strstr(t_why, "at 1000000, outside"));
		bad.ofs = -7;
		CHECK(!t_map("before", &bad, 1, 325) && strstr(t_why, "at -7, outside"));
	}
}

/*
 * A map whose last lit face is turned. It gets the size that id's light
 * tool gives it, as in the other renderers (Mod_TexRange, FIX475). A tool
 * that sums otherwise wrote a shorter run for some: the map loads, its
 * light map is what gl1 draws, and every reader of the samples stays in
 * the data and the room behind it (the address sanitizer): the light map,
 * the light under an entity and the exposure fit of the ray-traced direct
 * light, at every luxel. The shapes are those of the unit suite's
 * fb_size_cases and fb_turned_cases; the upright face at the end is
 * written with 3 by 3 luxels where every loader has 5 by 5. Its mutants:
 * no slack or half of it, no room or less than a face reads, and the sum
 * as one expression.
 */
static void
test_turned(void)
{
	/* 64 by 48 units turned by 60 degrees, lit by id's tool: 5 by 5 luxels in both; 5 by 6 if the sum is fused */
	static const t_shape_t turned60 = {
		{{488, 920, 0}, {520, 975.425598f, 0}, {478.430786f, 999.425598f, 0}, {446.430786f, 944, 0}},
		{{0.5f, 0.866025388f, 0, -16.743372f}, {0.866025388f, -0.5f, 0, 37.3796043f}}
	};
	/* larger at both ends of an axis: 5 by 10 from ericw-tools or q2tools-220, 7 by 10 here */
	static const t_shape_t both = {
		{{304, -216, 0}, {353.737335f, -175.723495f, 0}, {273.184326f, -76.2488098f, 0}, {223.446991f, -116.525314f, 0}},
		{{0.777145982f, 0.629320383f, 0, -100.319176f}, {-0.629320383f, 0.777145982f, 0, 359.176941f}}
	};
	/* turned by 20 degrees: 5 by 4 from those two tools, 5 by 5 here */
	static const t_shape_t turned20 = {
		{{-480, 904, 0}, {-419.85968f, 925.889282f, 0}, {-436.276642f, 970.994507f, 0}, {-496.416962f, 949.105225f, 0}},
		{{0.939692616f, 0.342020154f, 0, 253.866241f}, {-0.342020154f, 0.939692616f, 0, -981.651794f}}
	};
	static const struct
	{
		const t_shape_t *shape;
		int lightlen;
		int smax, tmax;   /* the loader's size, in luxels */
		t_face_t f;
	} maps[] = {
		{ &turned60, 3 * 5 * 5, 5, 5, { 0, 64, 0, { 0, 255, 255, 255 } } },
		{ &both, 3 * 3 * 5 * 10, 7, 10, { 0, 64, 0, { 0, 1, 2, 255 } } },
		{ &turned20, 3 * 5 * 4, 5, 5, { 0, 64, 0, { 0, 255, 255, 255 } } },
		{ NULL, 3 * 3 * 3, 5, 5, { 0, 64, 0, { 0, 255, 255, 255 } } },
		{ NULL, 4 * 3 * 3 * 3, 5, 5, { 0, 64, 0, { 0, 1, 2, 3 } } },
	};
	int i;

	for (i = 0; i < (int)(sizeof(maps) / sizeof(maps[0])); i++)
	{
		const int len = maps[i].lightlen;
		const msurface_t *fa;
		int smax, tmax, maps_n, size, s, t, m, k, ok = 1;
		char name[16];

		t_shape = maps[i].shape;
		snprintf(name, sizeof(name), "turned%d", i);   /* a map of the same name would not be loaded again */
		CHECK(t_map(name, &maps[i].f, 1, len));
		t_shape = NULL;

		if (!r_worldmodel)
		{
			printf("map %d refused: %s\n", i, t_why);
			continue;
		}

		fa = r_worldmodel->surfaces;
		maps_n = rm_lm_nummaps(fa->styles);
		CHECK(t_data(len) && (fa->samples == r_worldmodel->lightdata));
		CHECK(rm_lm_size(fa->extents[0], fa->extents[1], &smax, &tmax));
		CHECK((smax == maps[i].smax) && (tmax == maps[i].tmax));
		size = smax * tmax * 3;
		CHECK((maps_n > 1) || t_drawn(0, 0, len));

		for (k = 0; k < smax * tmax; k++)
		{
			float want[3] = { 0, 0, 0 }, fit[3];
			vec3_t c;

			s = k % smax;
			t = k / smax;

			for (m = 0; m < maps_n * 3; m++)
			{
				want[m % 3] += t_byte(m / 3 * size + k * 3 + m % 3, len);
			}

			t_point(0, s, t, c);
			ok = ok && t_is(c, want[0] / 255, want[1] / 255, want[2] / 255);
			rm_rtdir_fit_luxel(fa->samples, maps_n, smax, tmax, s, t, fit);
			ok = ok && !memcmp(fit, want, sizeof(fit));
		}

		CHECK(ok);

		/* the whole room is there, and 0 */
		for (k = 0; (k < MOD_LIGHT_ROOM) && !fa->samples[len + k]; k++)
		{
		}

		CHECK(k == MOD_LIGHT_ROOM);
	}
}

/* the reader whose room test_largest cuts short, from the command line: the address sanitizer must end the test there */
static int t_short;

/* takes the last 3 bytes of the run that ends at end, and all behind them, out of the room before the reader n */
static void
t_cut(int n, const byte *end)
{
	if (t_short == n)
	{
		ASAN_POISON_MEMORY_REGION(end - 3, r_worldmodel->lightdata + r_worldmodel->lightlen + MOD_LIGHT_ROOM - (end - 3));
	}
}

/*
 * The faces that are read furthest past the light data, with the least
 * light data that the loader takes for them: of the lit ones 6 by 128
 * luxels written as 4 by 126, the most that rm_lm_size lets a light map
 * and the exposure fit read, at every luxel; of the translucent and sky
 * ones 2048 by 87 luxels written as 2046 by 85, the most that fits in the
 * light data a map may have (MAX_MAP_LIGHTING), at the last luxel of the
 * light point. Both bounds are computed here from every size there is. One
 * byte less light is not taken. The control: with 1 to 5 on the command
 * line the room ends 3 bytes before the end of what that reader reads.
 */
static void
test_largest(void)
{
	static const t_shape_t lit = {
		{{0, 0, 0}, {80, 0, 0}, {80, 2032, 0}, {0, 2032, 0}}, {{1, 0, 0, 0}, {0, 1, 0, 0}}
	};
	static const t_shape_t large = {
		{{0, 0, 0}, {32752, 0, 0}, {32752, 1376, 0}, {0, 1376, 0}}, {{1, 0, 0, 0}, {0, 1, 0, 0}}
	};
	static const struct
	{
		const t_shape_t *shape;
		int smax, tmax, reader;
		t_face_t f;
	} faces[] = {
		{ &lit, 6, 128, 2, { 0, 64, 0, { 0, 1, 2, 3 } } },
		{ &large, 2048, 87, 4, { SURF_TRANS33, 64, 0, { 0, 1, 2, 3 } } },
		{ &large, 2048, 87, 5, { SURF_SKY, 64, 0, { 0, 1, 2, 3 } } },
	};
	static byte want[RM_LM_HEIGHT * 6 * RM_LM_BYTES];
	static float bl[RM_LM_MAX_LUXELS * 3];
	float rgb[MAXLIGHTMAPS][3];
	int i, n, m, k, c, most[2] = { 0, 0 };

	for (n = 1; n <= 2048; n++)
	{
		for (m = 1; m <= 2048; m++)
		{
			int least = (n > 2 ? n - 2 : 1) * (m > 2 ? m - 2 : 1) * 3 * MAXLIGHTMAPS, past, s, t;

			if (least > MAX_MAP_LIGHTING)
			{
				break;
			}

			past = n * m * 3 * MAXLIGHTMAPS - least;
			most[1] = (past > most[1]) ? past : most[1];

			if ((past > most[0]) && rm_lm_size((n - 1) * 16, (m - 1) * 16, &s, &t))
			{
				most[0] = past;
			}
		}
	}

	CHECK((most[0] == 3168) && (most[1] == 51192) && (most[1] <= MOD_LIGHT_ROOM));

	for (i = 0; i < 3; i++)
	{
		const int smax = faces[i].smax, tmax = faces[i].tmax, size = smax * tmax * 3;
		const int len = (smax - 2) * (tmax - 2) * 3 * MAXLIGHTMAPS;
		msurface_t *fa;
		const byte *end;
		byte *data, *dest;
		int loaded, ok = 1;

		t_shape = faces[i].shape;
		loaded = t_map("largeshort", &faces[i].f, 1, len - 1);
		CHECK((i == 2) ? (loaded && !r_worldmodel->surfaces[0].samples) : !loaded);
		CHECK(t_map("large", &faces[i].f, 1, len));
		t_shape = NULL;

		if (!r_worldmodel)
		{
			printf("face %d refused: %s\n", i, t_why);
			continue;
		}

		fa = r_worldmodel->surfaces;
		end = fa->samples + size * MAXLIGHTMAPS;
		CHECK(t_data(len) && (fa->samples == r_worldmodel->lightdata));
		CHECK((fa->extents[0] == (smax - 1) * 16) && (fa->extents[1] == (tmax - 1) * 16));
		CHECK(size * MAXLIGHTMAPS - len == most[i > 0]);

		for (k = i ? smax * tmax - 1 : 0; k < smax * tmax; k++)
		{
			float sum[3] = { 0, 0, 0 }, fit[3];
			vec3_t col;

			for (m = 0; m < MAXLIGHTMAPS * 3; m++)
			{
				sum[m % 3] += t_byte(m / 3 * size + k * 3 + m % 3, len);
			}

			t_cut(faces[i].reader, end);
			t_point(0, k % smax, k / smax, col);
			ok = ok && t_is(col, sum[0] / 255, sum[1] / 255, sum[2] / 255);

			if (!i)
			{
				/* after the last light point, or that would be the one that is refused */
				t_cut((k == smax * tmax - 1) ? 3 : -1, end);
				rm_rtdir_fit_luxel(fa->samples, MAXLIGHTMAPS, smax, tmax, k % smax, k / smax, fit);
				ok = ok && !memcmp(fit, sum, sizeof(fit));
			}
		}

		CHECK(ok);

		if (i)
		{
			CHECK(fa->lightmaptexturenum == -1);   /* no light map, and rm_lm_size keeps it from the fit */
			CHECK(!rm_lm_size(fa->extents[0], fa->extents[1], &n, &m));
			continue;
		}

		/* the light map, built again, is the one of the same data with 0 behind it */
		data = calloc(1, size * MAXLIGHTMAPS);
		memcpy(data, fa->samples, len);

		for (m = 0; m < MAXLIGHTMAPS; m++)
		{
			for (c = 0; c < 3; c++)
			{
				rgb[m][c] = r_newrefdef.lightstyles[m].rgb[c];
			}
		}

		CHECK(rm_lm_build(data, smax, tmax, MAXLIGHTMAPS, (const float (*)[3])rgb, r_modulate->value, NULL, gammatable,
				want, smax * RM_LM_BYTES, bl));
		free(data);
		dest = LM_SliceBuffer(fa->lightmaptexturenum) + (fa->light_t * RM_LM_WIDTH + fa->light_s) * RM_LM_BYTES;

		for (m = 0; m < tmax; m++)
		{
			memset(dest + m * RM_LM_WIDTH * RM_LM_BYTES, 0x55, smax * RM_LM_BYTES);
		}

		t_cut(1, end);
		CHECK(R_BuildLightMap(fa, dest, RM_LM_WIDTH * RM_LM_BYTES));

		for (m = 0; m < tmax; m++)
		{
			ok = ok && !memcmp(dest + m * RM_LM_WIDTH * RM_LM_BYTES, want + m * smax * RM_LM_BYTES, smax * RM_LM_BYTES);
		}

		CHECK(ok);
	}
}

/*
 * The light under an entity over a face without samples is black, and the
 * dynamic lights are added to that; it is not the light of the point
 * before it. Over a warped face the walk goes on, here to nothing, which is
 * black too. Its mutant: R_LightPoint without its black start.
 */
static void
test_point(void)
{
	static const t_face_t f[] = {
		{ 0, 64, 0, { 0, 255, 255, 255 } },
		{ 0, 64, -1, { 0, 255, 255, 255 } },
		{ SURF_SKY, 1024, 0, { 0, 0, 0, 0 } },
		{ SURF_WARP, 64, 1000000, { 0, 0, 0, 0 } },
	};
	dlight_t dl;
	vec3_t c;
	int i;

	CHECK(t_map("point", f, 4, 75) && t_data(75));

	if (!r_worldmodel)
	{
		printf("refused: %s\n", t_why);
		return;
	}

	memset(&dl, 0, sizeof(dl));
	dl.intensity = 256;
	dl.color[1] = 0.5f;
	r_newrefdef.dlights = &dl;

	for (i = 1; i < 4; i++)
	{
		CHECK(!r_worldmodel->surfaces[i].samples);
		t_point(0, 1, 1, c);
		CHECK(t_is(c, t_light(18) / 255.0f, t_light(19) / 255.0f, t_light(20) / 255.0f));

		/* the warped face's extents are not its own: a point over its middle */
		dl.origin[0] = (i == 3) ? 1184 : r_worldmodel->surfaces[i].texturemins[0] + 16;
		dl.origin[1] = 16;
		dl.origin[2] = 24;

		for (r_newrefdef.num_dlights = 0; r_newrefdef.num_dlights < 2; r_newrefdef.num_dlights++)
		{
			entity_t e;

			memset(&e, 0, sizeof(e));
			VectorCopy(dl.origin, e.origin);
			R_LightPoint(&e, e.origin, c);
			CHECK(t_is(c, 0, r_newrefdef.num_dlights * 0.5f, 0));
		}

		r_newrefdef.num_dlights = 0;
	}
}

/* the light data and its length agree after every load: lit, without light, refused, and the same map again */
static void
test_again(void)
{
	static const t_face_t f = { 0, 64, 0, { 0, 255, 255, 255 } };

	CHECK(t_map("lit", &f, 1, 75) && t_data(75) && !t_bright(0));
	CHECK(t_map("nolight", &f, 1, 0) && t_data(0) && t_bright(0));
	CHECK(t_map("nolight", &f, 1, 0) && t_data(0) && t_bright(0));
	CHECK(t_map("lit", &f, 1, 75) && t_data(75) && !t_bright(0));
	CHECK(!t_map("short", &f, 1, 26));
	CHECK(t_map("nolight", &f, 1, 0) && t_data(0) && t_bright(0));
}

/*
 * A map whose lumps start at any remainder of 4 loads, and gives the world
 * of the same map with every lump at a multiple of 4 (FIX496)
 */
static void
test_placed(void)
{
	static char want[PM_TEXT], got[PM_TEXT];
	int step;

	for (step = 0; step < PM_STEPS; step++)
	{
		byte *map = pm_map(step, &t_len);
		const char *line;
		char name[16];

		memcpy(t_file, map, t_len);
		free(map);
		snprintf(name, sizeof(name), "placed%d", step);

		if (setjmp(t_drop))
		{
			printf("step %d refused: %s\n", step, t_why);
			CHECK(!"a map whose lumps start anywhere loads");
			return;
		}

		RI_BeginRegistration(name);
		RI_EndRegistration();
		pm_world(step ? got : want, r_worldmodel);
		line = step ? pm_differs(got, want) : NULL;

		if (line)
		{
			printf("step %d gives \"%s\"\n", step, line);
		}

		CHECK(!line);
	}
}

/* loads t_file as it is now: 1, or 0 when it is refused for this */
static int
t_loads(const char *why)
{
	static int serial;
	char name[32];

	snprintf(name, sizeof(name), "damaged%d", serial++);
	t_why[0] = 0;

	if (setjmp(t_drop))
	{
		CHECK(strstr(t_why, why));
		return 0;
	}

	RI_BeginRegistration(name);
	RI_EndRegistration();
	return 1;
}

/*
 * FIX17: a submodel outside the map's faces, nodes and leafs, and a face
 * with a texinfo that the map has not, are refused before the number is an
 * index: here the address sanitizer sees a read past either array.
 */
static void
test_damaged(void)
{
	static const t_face_t f = { 0, 64, 100, { 0, 1, 2, 255 } };
	static const struct { int head, first, num, ok; } subs[] = {
		{ 0, 0, 1, 1 }, { 0, 1, 0, 1 }, { 0, 1, 1, 0 }, { 0, 0, 2, 0 }, { 0, -1, 1, 0 }, { 0, 0, -1, 0 },
		{ 1, 0, 1, 0 }, { -2, 0, 0, 1 }, { -3, 0, 0, 0 },
	};
	static const short tex[] = { 1, 32767, -1, -32768 };
	dmodel_t *m;
	int i;

	for (i = 0; i < (int)(sizeof(subs) / sizeof(subs[0])); i++)
	{
		CHECK(t_map("whole", &f, 1, 325));
		m = t_lump(LUMP_MODELS, 2 * sizeof(*m));
		m[0].numfaces = 1;
		m[1].headnode = subs[i].head;
		m[1].firstface = subs[i].first;
		m[1].numfaces = subs[i].num;
		CHECK(t_loads("submodel 1 ") == subs[i].ok);
	}

	for (i = 0; i < (int)(sizeof(tex) / sizeof(tex[0])); i++)
	{
		CHECK(t_map("whole", &f, 1, 325));
		((dface_t *)(t_file + ((dheader_t *)t_file)->lumps[LUMP_FACES].fileofs))->texinfo = tex[i];
		CHECK(!t_loads("bad texinfo number"));
	}
}

/* TASK382, r_pixel_dlights: the lights go to the draws, in a turned door's own space for the door, and into no lightmap */
static void
test_pixel_lights(void)
{
	static dlight_t dl[MAX_DLIGHTS + 8];
	entity_t door;
	int i;

	for (i = 0; i < MAX_DLIGHTS + 8; i++)
	{
		dl[i].origin[0] = 100;
		dl[i].origin[1] = 50 + i;
		dl[i].intensity = 200;
		dl[i].color[1] = 0.5f;
	}

	memset(&door, 0, sizeof(door));
	door.origin[0] = 100;
	door.angles[1] = 90;   /* its x axis is the world's y */
	r_newrefdef.dlights = dl;
	r_newrefdef.num_dlights = 1;
	r_newrefdef.vieworg[0] = 100;
	r_newrefdef.vieworg[1] = 20;

	R_PixelLightsView(1);
	R_PixelLights(NULL);
	CHECK(t_lights.count == 0);   /* off */

	t_pixel.value = 1;
	R_PixelLightsView(0);
	R_PixelLights(NULL);
	CHECK(t_lights.count == 0);   /* a resolve lights the walls */

	R_PixelLightsView(1);
	R_PixelLights(NULL);
	CHECK((t_lights.count == 1) && (t_lights.eye[0] == 100) && (t_lights.eye[1] == 20));
	CHECK((t_lights.light[0][0] == 0) && (t_lights.light[0][1] == 30) && (t_lights.light[0][3] == 200));
	CHECK((t_lights.color[0][0] == 0) && (t_lights.color[0][1] == 0.5f) && (t_lights.gamma == rm_sw_gamma));

	t_pres = RM_PRES_RETRO;   /* Retro reads the setting as 0 */
	R_PixelLightsView(1);
	R_PixelLights(NULL);
	CHECK(t_lights.count == 0);
	t_pres = RM_PRES_STOCK;
	R_PixelLightsView(1);

	R_PixelLights(&door);
	CHECK((fabsf(t_lights.eye[0] - 20) < 0.001f) && (fabsf(t_lights.eye[1]) < 0.001f));
	CHECK((fabsf(t_lights.light[0][0] - 30) < 0.001f) && (fabsf(t_lights.light[0][1]) < 0.001f));

	r_newrefdef.num_dlights = MAX_DLIGHTS + 8;
	R_PixelLights(NULL);
	CHECK((t_lights.count == RM_PLIGHTS) && (t_lights.light[RM_PLIGHTS - 1][1] == 30 + RM_PLIGHTS - 1));

	t_dynamic.value = 0;
	R_PixelLightsView(1);
	R_PixelLights(NULL);
	CHECK(t_lights.count == 0);
	t_dynamic.value = 1;
	t_pixel.value = 0;
	R_PixelLightsView(1);
	r_newrefdef.num_dlights = 0;
	VectorClear(r_newrefdef.vieworg);
}

/* TASK382: with r_pixel_dlights 1 no surface is marked for a light, of the world or of a door, so no lightmap has it too */
static void
test_pixel_marks(void)
{
	static const t_face_t f = { 0, 64, 0, { 0, 255, 255, 255 } };
	static dlight_t dl = { .origin = { 32, 32, 20 }, .color = { 1, 0.5f, 0 }, .intensity = 200 };
	model_t door;
	int on, i;

	CHECK(t_map("marks", &f, 1, 75));
	door = *r_worldmodel;   /* its nodes are the world's, as a door's are */
	r_newrefdef.dlights = &dl;
	r_newrefdef.num_dlights = 1;

	for (on = 0; on < 2; on++)
	{
		msurface_t *s = r_worldmodel->surfaces;

		t_pixel.value = on;
		R_PixelLightsView(1);
		r_framecount += 10;
		s->dlightframe = 0;
		R_PushDlights();
		CHECK((s->dlightframe == r_framecount + 1) == !on);
		CHECK(on || s->dlightbits);
		s->dlightframe = 0;
		R_MarkBrushLights(&door);
		CHECK((s->dlightframe != 0) == !on);
	}

	t_pixel.value = 0;
	R_PixelLightsView(1);

	/* gl3_colorlight 0: a light has no colour either, where it is taken for the frame, and the client's own stays */
	for (on = 0; on < 2; on++)
	{
		const float *c;

		t_colorlight.value = on;
		r_newrefdef.dlights = &dl;
		r_newrefdef.num_dlights = 1;
		R_TakeDlights();
		CHECK(r_newrefdef.num_dlights == 1);
		c = r_newrefdef.dlights[0].color;
		CHECK(on ? ((c[0] == 1) && (c[1] == 0.5f) && (c[2] == 0)) : ((c[0] > 0) && (c[0] == c[1]) && (c[1] == c[2])));

		for (i = 0; i < 3; i++)
		{
			CHECK(dl.color[i] == 1 - 0.5f * i);
		}
	}

	r_newrefdef.dlights = NULL;
	r_newrefdef.num_dlights = 0;
}

/* the level at view, with r_lightlevel at 77 before, which no case here gives */
static float
t_level_at(float x, float y)
{
	VectorSet(r_newrefdef.vieworg, x, y, 24);
	t_level.value = 77;
	R_SetLightLevel();
	return t_level.value;
}

/* 1 when level is what the software renderer's rule gives for the luxel at byte i: 150 times its greatest part */
static int
t_level_is(float level, int i)
{
	const byte r = t_light(i), g = t_light(i + 1), b = t_light(i + 2);
	const byte most = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);

	return fabsf(level - 150 * (most / 255.0f)) < 1e-3f;
}

/*
 * The light level that the client sends with each move (r_lightlevel,
 * FIX538) follows the light at the player's place: over the dark and the
 * lit end of one face, with the gun, without an entity, and with the gun
 * and an entity elsewhere. The dynamic lights count where the last entity
 * is, as in gl1, and at the view without one. The client sends one byte, so
 * the level stays between 0 and 255. No light data, no world and
 * r_drawentities 0 are full light. The shadows' point stays the scene's.
 */
static void
test_level(void)
{
	static const t_face_t f = { 0, 64, 0, { 0, 255, 255, 255 } };
	entity_t ents[2];
	dlight_t dl;
	vec3_t c, spot;
	float dark, lit;
	int n;

	CHECK(t_map("level", &f, 1, 75));

	if (!r_worldmodel)
	{
		printf("refused: %s\n", t_why);
		return;
	}

	memset(ents, 0, sizeof(ents));
	ents[0].flags = RF_WEAPONMODEL;
	VectorSet(ents[1].origin, 4096, 0, 0);
	r_newrefdef.entities = ents;
	t_point(0, 2, 2, c);
	VectorCopy(R_LightSpot(), spot);

	for (n = 0; n <= 2; n++)
	{
		r_newrefdef.num_entities = n;
		dark = t_level_at(0.5f, 0.5f);
		lit = t_level_at(63.5f, 63.5f);
		CHECK(t_level_is(dark, 0) && (dark <= 5));      /* no monster notices the player here */
		CHECK(t_level_is(lit, 54) && (lit > 30));
	}

	CHECK(VectorCompare(R_LightSpot(), spot));

	/* half of a light's reach away: 0.5 of its colour */
	memset(&dl, 0, sizeof(dl));
	dl.intensity = 256;
	dl.color[1] = 1;
	VectorSet(dl.origin, 4096 - 128, 0, 0);
	r_newrefdef.dlights = &dl;
	r_newrefdef.num_dlights = 1;
	CHECK(fabsf(t_level_at(0.5f, 0.5f) - 150 * (0.5f + t_light(1) / 255.0f)) < 1e-3f);
	r_newrefdef.num_entities = 1;
	CHECK(t_level_is(t_level_at(0.5f, 0.5f), 0));
	r_newrefdef.num_entities = 0;
	VectorSet(dl.origin, 0.5f - 128, 0.5f, 24);
	CHECK(fabsf(t_level_at(0.5f, 0.5f) - 150 * (0.5f + t_light(1) / 255.0f)) < 1e-3f);

	/* a light that takes light away, and a bright one, both at the view */
	VectorSet(dl.origin, 0.5f, 0.5f, 24);
	VectorSet(dl.color, -1, -1, -1);
	CHECK(t_level_at(0.5f, 0.5f) == 0);
	VectorSet(dl.color, 2, 2, 2);
	CHECK(t_level_at(0.5f, 0.5f) == 255);
	r_newrefdef.num_dlights = 0;
	r_newrefdef.dlights = NULL;

	t_drawents.value = 0;
	CHECK(t_level_at(0.5f, 0.5f) == 150);
	t_drawents.value = 1;

	r_newrefdef.rdflags = RDF_NOWORLDMODEL;
	CHECK(t_level_at(0.5f, 0.5f) == 150);
	r_newrefdef.rdflags = 0;

	CHECK(t_map("nolight", &f, 1, 0));
	CHECK(t_level_at(0.5f, 0.5f) == 150);

	r_newrefdef.num_entities = 0;
	r_newrefdef.entities = NULL;
	VectorClear(r_newrefdef.vieworg);
}

int
main(int argc, char **argv)
{
	int i;

	setvbuf(stdout, NULL, _IONBF, 0);   /* a failed check shows before the address sanitizer ends the test */

	for (i = 0; i < 256; i++)
	{
		gammatable[i] = (byte)(i - i / 32);   /* not the identity, so a value stored without the table shows */
	}

	Swap_Init();
	gltextures[0].width = gltextures[0].height = 64;
	t_modulate.value = 1;
	ri.Sys_Error = t_error;
	ri.FS_LoadFile = t_load;
	ri.FS_FreeFile = t_free;
	ri.Cvar_Get = t_cvar;

	if (argc > 1)
	{
		t_short = atoi(argv[1]);
		test_largest();
		printf("rm_lightload_test: reader %d read nothing outside its room\n", t_short);
		return 0;
	}

	test_no_light();
	test_sky();
	test_refused();
	test_turned();
	test_largest();
	test_point();
	test_again();
	test_placed();
	test_damaged();
	test_pixel_lights();
	test_pixel_marks();
	test_level();
	Mod_FreeAll();

	printf("rm_lightload_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
