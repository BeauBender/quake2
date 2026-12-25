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
 * The software renderer's Mod_ForName against a name its slot cannot
 * hold (FIX40, src/client/refresh/soft/sw_model.c): the name was copied
 * with strcpy() into a char[MAX_QPATH] slot, so a name of MAX_QPATH
 * characters or more ran past it. It is now refused with ERR_DROP before
 * it is looked up, and takes no slot.
 *
 * And its Mod_LoadBrushModel against a face whose light samples leave the
 * lighting lump, its R_LightPoint over a face without samples and far from
 * a face's texturemins, and its R_DrawAlphaSurfaces with a translucent
 * face of many edges (FIX17).
 *
 * And a turned wall of 240 units in its surface cache, and the faces of an
 * entity's model: sky faces of any size, and one of too many edges (FIX480).
 *
 * The file is included whole, and with it what draws a face: sw_light.c,
 * sw_poly.c, sw_surf.c, sw_bsp.c, sw_rast.c, sw_edge.c and sw_scan.c. The
 * renderer symbols they use are stubbed below. They draw into a small view.
 *
 * =======================================================================
 */

#include "test.h"
/* test_rm_md5load.c, test_sw_draw.c and test_gl1_model.c have one of their own */
#define R_FindImage t_swm_FindImage
#define vid_buffer_width t_swm_buffer_width
#define r_origin t_swm_origin
#define vup t_swm_vup
#define vpn t_swm_vpn
#define vright t_swm_vright
/* a map gets its sky box in the test that looks at it only: it adds six faces to the count */
#define R_InitSkyBox t_swm_InitSkyBox
#include "../../src/client/refresh/soft/sw_model.c"
#undef R_InitSkyBox
#include "../../src/client/refresh/soft/sw_light.c"
#include "../../src/client/refresh/soft/sw_poly.c"
#include "../../src/client/refresh/soft/sw_surf.c"
#include "../../src/client/refresh/soft/sw_bsp.c"
#include "../../src/client/refresh/soft/sw_rast.c"
#include "../../src/client/refresh/soft/sw_edge.c"
#include "../../src/client/refresh/soft/sw_scan.c"
#define FB_WORLD r_worldmodel
#define FB_LIGHTPOINT R_LightPoint
#include "facebounds.h"

/* the renderer symbols sw_model.c links against; none is reached on the
   paths tested */
static cvar_t t_fixsurfsky;
cvar_t *r_fixsurfsky = &t_fixsurfsky;
static image_t t_notexture;
image_t *r_notexture_mip = &t_notexture;
model_t *r_worldmodel;
int r_viewcluster, r_oldviewcluster;

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return NULL;
}

void R_FreeUnusedImages(void) {}
qboolean R_ImageHasFreeSpace(void) { return false; }
void t_swm_InitSkyBox(model_t *loadmodel) { (void)loadmodel; }
void R_NewMap(void) {}

/* and sw_light.c (r_newrefdef and r_modulate are test_gl1_model.c's) */
cvar_t *r_fullbright, *r_colorlight;
int r_framecount;
qboolean r_outoflights;

/* and what draws the faces: a view of T_VIEW by T_VIEW pixels, one to a unit of the plane z = 0 */
enum { T_VIEW = 32 };
static byte t_texels[64 * 64];
static pixel_t t_view[T_VIEW * T_VIEW], t_alphamap[256 * 256];
static zvalue_t t_viewz[T_VIEW * T_VIEW];
static espan_t t_spans[T_VIEW + 2]; /* the last one is not the renderer's */
static int t_turb[2 * CYCLE];
static cvar_t t_stipplealpha;
cvar_t *sw_stipplealpha = &t_stipplealpha;
pixel_t *d_viewbuffer = t_view, *vid_alphamap = t_alphamap, *cacheblock;
zvalue_t *d_pzbuffer = t_viewz;
espan_t *vid_polygon_spans = t_spans;
int vid_buffer_width = T_VIEW, cachewidth, sadjust, tadjust, bbextents, bbextentt;
int *sintable = t_turb, *blanktable = t_turb;
float d_sdivzstepu, d_sdivzstepv, d_sdivzorigin, d_tdivzstepu, d_tdivzstepv, d_tdivzorigin;
float xcenter = 16, ycenter = 16, xscale = 16, yscale = 16, xscaleinv = 1.0f / 16, yscaleinv = 1.0f / 16;
vec3_t r_origin = {8, 8, -16}, modelorg;
oldrefdef_t r_refdef = {.vrect = {0, 0, T_VIEW, T_VIEW}, .vrectright = T_VIEW, .vrectbottom = T_VIEW,
	.vrect_x_adj_shift20 = (1 << 19) - 1, .vrectright_adj_shift20 = (T_VIEW << 20) + (1 << 19) - 1,
	.fvrectx_adj = -0.5f, .fvrecty_adj = -0.5f, .fvrectright_adj = T_VIEW - 0.5f, .fvrectbottom_adj = T_VIEW - 0.5f};

void TransformVector(const vec3_t in, vec3_t out) { VectorCopy(in, out); }
void VID_DamageZBuffer(int u, int v) { (void)u; (void)v; }
/* a grey light and a colour map that is 0 for texel 0 of the darkest light: the pixel is the light's level */
static pixel_t t_colormap[VID_GRADES * 256];
pixel_t *vid_colormap = t_colormap;
pixel_t R_ApplyLight(pixel_t pix, const light3_t light) { return t_colormap[pix + (light[0] & LIGHTMASK)]; }

enum { T_EDGES = 1200, T_SURFS = 16 };
static surf_t t_surfs[T_SURFS];
static edge_t t_edges[T_EDGES], *t_newedges[T_VIEW], *t_removeedges[T_VIEW];
static espan_t t_edgespans[T_VIEW * T_VIEW];
static light_t t_lights[1024]; /* MAXLIGHTS of sw_main.c, what it starts with */
static cvar_t t_zero;
cvar_t *r_cull = &t_zero, *r_drawworld = &t_zero, *sw_clearcolor = &t_zero, *sw_drawflat = &t_zero;
cvar_t *sw_draworder = &t_zero, *sw_surfcacheoverride = &t_zero, *sw_texture_filtering = &t_zero;
char shift_size = 20;
int c_surf, r_clipflags, r_drawnpolycount, r_polycount, r_visframecount, d_minmip;
int *pfrustum_indexes[4];
float d_scalemip[NUM_MIPS - 1];
cplane_t frustum[4];
qboolean fastmoving, r_outedgebasespans, r_outofedges, r_outofsurfaces;
vec3_t vup, base_vup, vpn, base_vpn, vright, base_vright;
mvertex_t *r_pcurrentvertbase;
pixel_t *r_warpbuffer;
void R_TransformFrustum(void) {}
qboolean VID_CheckDamageZBuffer(int u, int v, int ucount, int vcount)
{
	(void)u; (void)v; (void)ucount; (void)vcount;

	return true;
}

/* the map just built is the world, and a frame begins: nothing is in the view, the edge list or the surface cache */
static void
t_begin_frame(void)
{
	int i;

	if (!sc_base)
	{
		r_farsee = &t_zero;
		R_InitCaches();
	}

	blocklights = t_lights;
	blocklight_max = t_lights + ARRLEN(t_lights);
	r_colorlight = r_fullbright = &t_zero;
	r_outoflights = false;

	for (i = 0; i < (int)ARRLEN(t_colormap); i++)
	{
		t_colormap[i] = (i >> 8) + (i & 0xFF);
	}

	fb_light_world();
	r_pcurrentvertbase = r_worldmodel->vertexes;
	VectorCopy(r_origin, modelorg);
	memset(t_view, 0, sizeof(t_view));
	memset(t_viewz, 0, sizeof(t_viewz));

	surfaces = t_surfs;
	surface_p = &t_surfs[2];
	surf_max = t_surfs + T_SURFS;
	r_edges = edge_p = t_edges;
	edge_max = t_edges + T_EDGES;
	newedges = t_newedges;
	removeedges = t_removeedges;
	edge_basespans = t_edgespans;
	max_span_p = t_edgespans + ARRLEN(t_edgespans);
	r_framecount++;
	R_BeginEdgeFrame();
}

/* the map goes, and the cached surfaces of its faces */
static void
t_end_map(void)
{
	D_FlushCaches();
	r_worldmodel = NULL;
	fb_free();
}

/* no file is found: the name is past the length check, nothing more */
static int
t_loadfile(const char *name, void **buf)
{
	(void)name;
	*buf = NULL;

	return -1;
}

static void
t_freefile(void *buf)
{
	(void)buf;
}

/* the slot's name is MAX_QPATH wide */
#define T_LONG (sizeof(mod_known[0].name))

static void
t_name(char *out, size_t len)
{
	memset(out, 'a', len);
	out[len] = 0;
}

TEST(sw_model_forname_refuses_a_name_the_slot_cannot_hold)
{
	char name[2 * MAX_QPATH + 1];
	int before = mod_numknown;
	size_t lens[] = {T_LONG, T_LONG + 1, T_LONG + 64};
	size_t i;

	for (i = 0; i < sizeof(lens) / sizeof(lens[0]); i++)
	{
		t_name(name, lens[i]);
		T_EXPECT_DROP(Mod_ForName(name, NULL, true));
		T_CHECK(strstr(t_console(), "too long") != NULL);
		T_EQ_INT(mod_numknown, before);
	}
}

TEST(sw_model_forname_accepts_a_name_one_shorter_than_the_slot)
{
	char name[MAX_QPATH + 1];
	int before = mod_numknown;
	model_t *mod;
	int (*load)(const char *, void **) = ri.FS_LoadFile;
	void (*release)(void *) = ri.FS_FreeFile;

	ri.FS_LoadFile = t_loadfile;
	ri.FS_FreeFile = t_freefile;

	/* past the length check: no file, crash off, so it is not found
	   and is not refused */
	t_console_reset();
	t_name(name, T_LONG - 1);
	mod = Mod_ForName(name, NULL, false);
	T_CHECK(mod == NULL);
	T_CHECK(strstr(t_console(), "too long") == NULL);
	/* the slot was taken (and left empty by the failed load): the name
	   got past the check */
	T_EQ_INT(mod_numknown, before + 1);

	ri.FS_LoadFile = load;
	ri.FS_FreeFile = release;
}

TEST(sw_model_loads_a_map_whose_lumps_start_anywhere)
{
	fb_placed_cases();
}

TEST(sw_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(sw_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(sw_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(sw_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(sw_model_gives_a_face_without_a_finite_range_no_size)
{
	fb_endless_cases();
}

TEST(sw_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

/*
 * A translucent face with numedges corners is drawn: these four in turn,
 * or the first three once and then the fourth again and again. The view
 * keeps all of it (0), or with its first plane what is left (-1) or right
 * (1) of x = 8. Returns the number of pixels drawn; the face is refused
 * with why, unless that is NULL.
 */
static int
t_draw_translucent(int flags, int numedges, const float corners[4][3], qboolean inturn, int keep, const char *why)
{
	static const float vecs[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}};
	const fb_kind_t kind = {flags, numedges, 1, -1, -1};
	int *surfedges;
	int i, n = 0;

	fb_build(&kind, 1, 0);
	fb_shape(corners, vecs);
	surfedges = (int *)(fb_map + ((const dheader_t *)fb_map)->lumps[LUMP_SURFEDGES].fileofs);

	for (i = 3; i < FB_SURFEDGES && !inturn; i++)
	{
		surfedges[i] = 4;
	}

	for (i = 0; i < 4; i++)
	{
		VectorSet(view_clipplanes[i].normal, (i == 0) ? keep : 0, 0, 0);
		view_clipplanes[i].dist = (i == 0 && keep) ? 8 * keep : -1;
	}

	t_notexture.pixels[0] = t_texels;
	t_notexture.width = t_notexture.height = 64;
	memset(t_view, 0, sizeof(t_view));
	memset(t_alphamap, 1, sizeof(t_alphamap));
	t_spans[T_VIEW + 1].count = 17;

	t_begin_frame();
	r_alpha_surfaces = mod_known[0].surfaces;

	if (why)
	{
		T_EXPECT_DROP(R_DrawAlphaSurfaces(NULL));
		T_CONSOLE_HAS(why);
	}
	else
	{
		R_DrawAlphaSurfaces(NULL);
	}

	/* the faces go with the map, so the next frame must not find them */
	T_CHECK(r_alpha_surfaces == NULL);
	T_EQ_INT(t_spans[T_VIEW + 1].count, 17);
	t_end_map();

	for (i = 0; i < T_VIEW * T_VIEW; i++)
	{
		n += t_view[i];
	}

	return n;
}

TEST(sw_poly_draws_a_translucent_face_inside_its_arrays)
{
	static const int flags[] = {SURF_TRANS33, SURF_TRANS33 | SURF_WARP, SURF_TRANS66 | SURF_FLOWING};
	static const float square[4][3] = {{0, 0, 0}, {0, 16, 0}, {16, 16, 0}, {16, 0, 0}};
	/* on both sides of x = 8 in turn */
	static const float sides[4][3] = {{0, 0, 0}, {16, 0, 0}, {0, 16, 0}, {16, 16, 0}};
	/* at the bottom and the top in turn, and at the top and the bottom */
	static const float up[4][3] = {{0, 0, 0}, {4, 16, 0}, {8, 0, 0}, {12, 16, 0}};
	static const float down[4][3] = {{0, 16, 0}, {4, 0, 0}, {8, 16, 0}, {12, 0, 0}};
	int i, f;

	for (i = 0; i < (int)ARRLEN(flags); i++)
	{
		f = flags[i];

		/* 68 is the most that a plane may leave, and 128 the most that may be there before */
		T_EQ_INT(t_draw_translucent(f, 4, square, false, 0, NULL), 16 * 16);
		T_EQ_INT(t_draw_translucent(f, 68, square, false, 0, NULL), 16 * 16);
		t_draw_translucent(f, 69, square, false, 0, "too many points: 69");
		T_EQ_INT(t_draw_translucent(f, 70, square, false, -1, NULL), 8 * 16);
		T_EQ_INT(t_draw_translucent(f, 128, square, false, -1, NULL), 8 * 16);
		t_draw_translucent(f, 128, square, false, 0, "too many points: 128");
		t_draw_translucent(f, 129, square, false, -1, "face with 129 edges, at most 128");

		/* the plane makes 3 points of every 2 */
		t_draw_translucent(f, 44, sides, true, 1, NULL);
		t_draw_translucent(f, 64, sides, true, 1, "too many points: 96");
		t_draw_translucent(f, 128, sides, true, 1, "too many points: 192");

		/*
		 * One edge of the polygon comes down the view 34 times, and the
		 * other one once, so 16 rows are drawn: row n is n / 2 wide, or
		 * empty where the left edge is on the right.
		 */
		T_EQ_INT(t_draw_translucent(f, 68, up, true, 0, NULL), 60);
		T_EQ_INT(t_draw_translucent(f, 68, down, true, 0, NULL), 0);
	}
}

TEST(sw_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(sw_light_point_reads_no_sample_when_the_coordinate_is_out_of_reach)
{
	/* soft takes a coordinate that is 2^31 - 128 all over the face, texturemins -128 */
	static const float s[2][4] = {{1, 0, 0, 2147483520.0f}, {0, 1, 0, 0}};
	static const float t[2][4] = {{1, 0, 0, 0}, {0, 1, 0, 2147483520.0f}};

	fb_light_point_far_cases();
	fb_light_point_corner(s, 0);
	fb_light_point_corner(t, 0);
}

TEST(sw_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(sw_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(sw_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

/*
 * A wall of 240 units that is turned covers up to 17 blocks of 16 units
 * (FIX480). The surface cache holds the light that OpenGL's light map
 * holds for it: each sample is the first texel of the block below it and
 * the last one of the block on its left. Red with a limit of 256 units.
 */
TEST(sw_surface_cache_holds_the_light_of_a_turned_wall_of_240_units)
{
	static const entity_t world;
	const surfcache_t *cache;
	int s, t;

	fb_build_turned_wall();
	t_notexture.pixels[0] = t_texels;
	t_notexture.width = t_notexture.height = 64;
	memset(t_texels, 0, sizeof(t_texels));
	t_begin_frame();
	T_EQ_INT(r_worldmodel->surfaces[0].extents[0], 272);
	T_EQ_INT(r_worldmodel->surfaces[0].extents[1], 80);

	cache = D_CacheSurface(&world, &r_worldmodel->surfaces[0], 0);
	T_EQ_INT(r_outoflights, false);
	T_EQ_INT(cache->width, 272);
	T_CHECK(cache->size >= 272 * 80);

	for (t = 0; t < 5; t++)
	{
		for (s = 1; s < 18; s++)
		{
			/* what R_BuildLightMap makes of a sample: a style's white of 3 is 384 of 256 */
			int light = (255 * 256 - fb_turned_wall_light(s, t) * 384) >> (8 - VID_CBITS);

			T_EQ_INT(cache->data[t * 16 * 272 + s * 16 - 1], light >> 8);
		}
	}

	t_end_map();
}

/*
 * 272 units on each axis is the most a face may have, and it fits the
 * cache; more drops the map. The last mip level is left out: a face of 34
 * by 34 texels, like one of 2 by 2, puts the next block of the cache on a
 * multiple of 4 and not of 8, which UBSan reports for the pointers in it.
 */
TEST(sw_surface_cache_and_loader_bound_a_face_at_272_units)
{
	static const entity_t world;
	fb_kind_t kind = {0, 4, 1, -1, -1, 272, 272};
	msurface_t large;
	int i;

	fb_loads_kinds(&kind, 1, 0);
	kind.s = 273;
	fb_refused_kinds(&kind, 1, 0, "Bad surface extents");
	kind.s = 272;
	kind.t = 273;
	fb_refused_kinds(&kind, 1, 0, "Bad surface extents");

	kind.t = 272;
	fb_build(&kind, 1, 0);
	t_notexture.pixels[0] = t_notexture.pixels[1] = t_notexture.pixels[2] = t_texels;
	t_notexture.width = t_notexture.height = 64;
	t_begin_frame();

	for (i = 0; i < NUM_MIPS - 1; i++)
	{
		T_EQ_INT(D_CacheSurface(&world, &r_worldmodel->surfaces[0], i)->width, 272 >> i);
		T_EQ_INT(r_outoflights, false);
	}

	/* and the cache itself drops what would not fit, whatever the loader let through */
	large = r_worldmodel->surfaces[1];
	large.extents[0] = 288;
	large.extents[1] = 16;
	T_EXPECT_DROP(D_CacheSurface(&world, &large, 0));
	T_CONSOLE_HAS("bad cache width 288");
	large.extents[0] = 16;
	large.extents[1] = 32752;
	T_EXPECT_DROP(D_CacheSurface(&world, &large, 0));
	T_CONSOLE_HAS("bad cache size 524032");
	t_end_map();
}

/*
 * A sky face of an entity's model is drawn (FIX480): from a to b units on
 * both axes, with a sky's texture of width by height texels, whose texel
 * number offset (a multiple of 64) lies on the origin. The model is
 * clipped to the world's tree, or lies in one leaf.
 * Every pixel of the view must have the texel that OpenGL gives it: the
 * texture laid out again and again, without light. An opaque face shows the
 * second picture of an animated texture, as the entity's frame says.
 */
static void
t_draw_model_sky(int texflags, float a, float b, float offset, int width, int height, qboolean clipped)
{
	const fb_kind_t kind = {SURF_SKY | texflags, 4, 1, -1, -1};
	const float corners[4][3] = {{a, a, 0}, {a, b, 0}, {b, b, 0}, {b, a, 0}};
	const float vecs[2][4] = {{1, 0, 0, offset + 0.5f}, {0, 1, 0, offset + 0.5f}};
	/* the view: x from -8 to 24, y from -8 to 24 */
	static const float planes[4][4] = {{1, 0, 0, -8}, {-1, 0, 0, -24}, {0, 1, 0, -8}, {0, -1, 0, -24}};
	pixel_t *texels;
	static image_t first = {.width = 1, .height = 1, .pixels = {t_colormap}};
	mtexinfo_t second;
	entity_t ent = {0};
	model_t model;
	int i, u, v, wrong = 0;

	/* on the heap and no larger than the renderer makes it, for the address sanitizer */
	texels = malloc(width * height);
	T_REQUIRE(texels != NULL);

	for (i = 0; i < width * height; i++)
	{
		texels[i] = 1 + i % 251;
	}

	t_notexture.pixels[0] = texels;
	t_notexture.width = width;
	t_notexture.height = height;

	for (i = 0; i < 256 * 256; i++)
	{
		/* a translucent texel over an empty pixel is itself, whichever of the two is the row */
		t_alphamap[i] = (i >> 8) ? i >> 8 : i & 0xFF;
	}

	for (i = 0; i < 4; i++)
	{
		VectorCopy(planes[i], view_clipplanes[i].normal);
		view_clipplanes[i].dist = planes[i][3];
	}

	fb_build(&kind, 1, 0);
	fb_shape(corners, vecs);
	t_begin_frame();
	r_alpha_surfaces = NULL;
	model = *r_worldmodel;
	model.firstmodelsurface = 0;
	model.nummodelsurfaces = 1;
	model.surfaces[0].flags |= SURF_PLANEBACK; /* it faces the view */

	if (!texflags)
	{
		second = model.texinfo[0];
		model.texinfo[0].image = &first;
		model.texinfo[0].next = &second;
		model.texinfo[0].numframes = 2;
		ent.frame = 1;
	}

	R_RotateBmodel(&ent);

	if (clipped)
	{
		R_DrawSolidClippedSubmodelPolygons(&ent, &model, r_worldmodel->nodes);
	}
	else
	{
		R_DrawSubmodelPolygons(&ent, &model, 0, (mnode_t *)&r_worldmodel->leafs[0]);
	}

	R_ScanEdges(&ent, surface_p);
	R_DrawAlphaSurfaces(&ent);

	for (v = 0; v < T_VIEW; v++)
	{
		for (u = 0; u < T_VIEW; u++)
		{
			int x = u - 8, y = 24 - v;
			int want = texels[(y & (height - 1)) * width + (x & (width - 1))];

			if (x < a || x > b || y < a || y > b)
			{
				want = 0;
			}

			wrong += t_view[v * T_VIEW + u] != want;
		}
	}

	T_EQ_INT(wrong, 0);
	t_end_map();
	free(texels);
	t_notexture.pixels[0] = t_texels;
}

TEST(sw_draws_a_wide_sky_face_of_a_model)
{
	t_draw_model_sky(0, -256, 256, 0, 32, 32, true);
	t_draw_model_sky(0, -256, 256, 0, 64, 64, false);
	t_draw_model_sky(0, -8192, 8192, 0, 32, 32, true);
}

TEST(sw_draws_a_wide_translucent_sky_face_of_a_model)
{
	t_draw_model_sky(SURF_TRANS33, -256, 256, 0, 32, 32, true);
	t_draw_model_sky(SURF_TRANS66, -256, 256, 0, 64, 64, false);
}

TEST(sw_draws_a_small_sky_face_of_a_model_as_a_wide_one)
{
	t_draw_model_sky(0, -7.5f, 7.5f, 0, 32, 32, true);
	t_draw_model_sky(0, -7.5f, 7.5f, 0, 32, 32, false);
	t_draw_model_sky(SURF_TRANS33, -7.5f, 7.5f, 0, 32, 32, false);
}

/* a door far from the origin, or with small texels: the texture of its face starts anywhere a short can say */
TEST(sw_draws_a_sky_face_of_a_model_whose_texture_starts_far_out)
{
	t_draw_model_sky(0, -248, 256, -14336, 32, 32, true);
	t_draw_model_sky(0, -216, 256, 14336, 64, 64, false);
	t_draw_model_sky(0, -32000, 600, 16000, 32, 32, true);
	t_draw_model_sky(SURF_TRANS33, -248, 256, -14336, 32, 32, true);
	t_draw_model_sky(SURF_TRANS33, -248, 256, 14336, 32, 32, false);
}

/* r_fixsurfsky is about the light under an entity, and marks the face as one of the sky box */
TEST(sw_draws_a_sky_face_of_a_model_with_r_fixsurfsky)
{
	t_fixsurfsky.value = 1;
	t_draw_model_sky(0, -256, 256, 0, 32, 32, true);
	t_draw_model_sky(0, -256, 256, 0, 32, 32, false);
	t_draw_model_sky(SURF_TRANS33, -256, 256, 0, 32, 32, true);
	t_fixsurfsky.value = 0;
}

/* a sky face of the world is the sky, translucent or not, as in OpenGL: the box is drawn and the face is not */
TEST(sw_draws_the_sky_box_for_a_translucent_sky_face_of_the_world)
{
	static const int flags[] = {SURF_SKY, SURF_SKY | SURF_TRANS33, SURF_SKY | SURF_TRANS66};
	int i;

	for (i = 0; i < (int)ARRLEN(flags); i++)
	{
		const fb_kind_t kind = {flags[i], 4, 1, -1, -1, 512, 512};
		entity_t ent = {0};
		surf_t *s;

		fb_build(&kind, 1, 0);
		t_begin_frame();
		R_InitSkyBox(r_worldmodel);
		memset(view_clipplanes, 0, sizeof(view_clipplanes)); /* they cut nothing off */
		r_alpha_surfaces = NULL;
		R_RenderFace(&ent, r_worldmodel, &r_worldmodel->surfaces[0], 0, false);
		R_DrawAlphaSurfaces(&ent); /* where a translucent one of this size ended the program */
		T_CHECK(surface_p > &surfaces[2]);

		for (s = &surfaces[2]; s < surface_p; s++)
		{
			T_CHECK(s->flags & SURF_DRAWSKY);
		}

		t_end_map();
	}
}

/*
 * The edges of a model's face are counted before they are copied
 * (FIX480). One edge more than the 1000 there is room for and the face is
 * not drawn, with the message that a face cut into too many pieces has.
 */
TEST(sw_counts_the_edges_of_a_model_face_before_it_copies_them)
{
	static const int counts[] = {1000, 1001, 32767};
	static int surfedges[32767];
	int i;

	/* one of no edges never gets so far (Mod_CheckFaceEdges) */
	fb_refused(0, 0, 1, -1, 0, "face 0 has 0 edges");

	for (i = 0; i < (int)ARRLEN(surfedges); i++)
	{
		surfedges[i] = 1 + (i % 4);
	}

	for (i = 0; i < (int)ARRLEN(counts); i++)
	{
		const fb_kind_t kind = {0, 4, 1, -1, -1};
		entity_t ent = {0};
		model_t model;

		fb_build(&kind, 1, 0);
		t_begin_frame();
		model = *r_worldmodel;
		model.firstmodelsurface = 0;
		model.nummodelsurfaces = 2; /* the one with the edges, and one that is drawn whatever comes before it */
		model.surfedges = surfedges;
		model.surfaces[0].firstedge = 0;
		model.surfaces[0].numedges = counts[i];
		model.surfaces[0].flags |= SURF_PLANEBACK;
		model.surfaces[1].flags |= SURF_PLANEBACK;
		t_console_reset();
		R_RotateBmodel(&ent);
		R_DrawSolidClippedSubmodelPolygons(&ent, &model, r_worldmodel->nodes);
		T_EQ_INT(surface_p - &surfaces[2], (counts[i] == 1000) ? 2 : 1);
		T_EQ_INT(strstr(t_console(), "Out of edges for bmodel") != NULL, counts[i] != 1000);
		t_end_map();
	}
}

/* the rules are the same for the three renderers, so these are run once */
TEST(light_run_never_reads_past_the_room_behind_the_lump)
{
	fb_room_cases();
}

TEST(light_coords_are_on_the_face_or_on_none)
{
	fb_light_coords_cases();
}

TEST(sw_model_refuses_a_file_without_a_whole_file_id)
{
	fb_short_file_cases();
}

TEST(sw_model_refuses_a_submodel_outside_the_faces_and_nodes)
{
	fb_submodel_cases();
}

TEST(sw_model_refuses_a_map_that_takes_too_much_memory)
{
	fb_hunk_cases();
}

TEST(sw_model_refuses_a_face_without_a_texinfo)
{
	fb_texinfo_cases();
}
