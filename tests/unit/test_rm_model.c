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
 * The Metal renderer's Mod_ForName against a name its slot cannot hold
 * (FIX40), its Mod_LoadBrushModel against a face whose light samples leave
 * the lighting lump and a warped face of too many edges (FIX17), and its
 * R_LightPoint over a face without samples (FIX17): the cases of
 * facebounds.h. Until TASK382 they ran on the other renderers' loaders too.
 *
 * rm_model.c is included whole, with rm_light.c and rm_warp.c; the renderer
 * symbols they use are stubbed below (none of them matters on the paths
 * tested). tests/metal/rm_lightload_test.c has the light data from the file
 * to the light maps.
 *
 * =======================================================================
 */

#include "test.h"

/* the names rm shares with the stubs of other tests (test_rm_md5load.c)
   are renamed for this object, so that all link */
#define R_FindImage t_rm_FindImage
#define r_worldmodel t_rm_worldmodel
#define r_viewcluster t_rm_viewcluster
#define r_oldviewcluster t_rm_oldviewcluster
#define r_notexture t_rm_notexture
#define R_FreeUnusedImages t_rm_FreeUnusedImages
#define R_ImageHasFreeSpace t_rm_ImageHasFreeSpace
#define R_NewMap t_rm_NewMap
#define Mod_FreeAll t_rm_Mod_FreeAll
#define Mod_Init t_rm_Mod_Init
#define Mod_ClusterPVS t_rm_Mod_ClusterPVS
#define Mod_Modellist_f t_rm_Mod_Modellist_f
#define Mod_Free t_rm_Mod_Free
#define Mod_MD5Round t_rm_Mod_MD5Round
#define registration_sequence t_rm_registration_sequence
#define R_LightPoint t_rm_LightPoint
#define R_PushDlights t_rm_PushDlights
#define R_BuildLightMap t_rm_BuildLightMap
#define r_framecount t_rm_framecount
#define R_BeginImageRegistration t_rm_BeginImageRegistration
#define RM_MD5_Map t_rm_MD5_Map
#define RM_MD5_Rounded t_rm_MD5_Rounded
#define rmb_keep_drop t_rm_keep_drop
#define ri t_rm_ri

#include "../../src/client/refresh/metal/rm_model.c"
#include "../../src/client/refresh/files/pvs.c"

/* rm_warp.c cuts a face here, and the faces are counted */
static int t_cuts;

static int
t_warp_subdivide(const float *verts, int numverts, const float *vec0, const float *vec1, float *out,
		unsigned long out_cap, unsigned *polylen, unsigned poly_cap, unsigned *npolys, unsigned long *nverts)
{
	t_cuts++;
	return rm_warp_subdivide(verts, numverts, vec0, vec1, out, out_cap, polylen, poly_cap, npolys, nverts);
}

#define rm_warp_subdivide t_warp_subdivide
#include "../../src/client/refresh/metal/rm_warp.c"
#undef rm_warp_subdivide
#include "../../src/client/refresh/metal/rm_light.c"
#define FB_WORLD r_worldmodel
#define FB_LIGHTPOINT R_LightPoint
#define FB_RANGE_WHY "outside the lightmap's range"
#define FB_WARP_WHY "warped) cannot be subdivided within the limits"
#define FB_WARP_CUTS t_cuts
#include "facebounds.h"

/* what the three files link against and no other test defines */
refimport_t ri = {.Sys_Error = Com_Error};
model_t *r_worldmodel;
int r_viewcluster, r_oldviewcluster;
static image_t t_notexture = {.width = 64, .height = 64, .texnum = 1};
image_t *r_notexture = &t_notexture;
int registration_sequence;
int r_framecount;
cvar_t *r_modulate, *gl1_flashblend;

static qboolean t_find_drops;	/* a skin or texture that ends the level */

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)type;

	if (t_find_drops)
	{
		int i, unfinished = 0;

		/* the slot has the model's hunk by now: nothing else would free it (RM_SkinLater) */
		for (i = 0; i < mod_numknown; i++)
		{
			if (RM_SlotState(&mod_known[i]) == RM_SLOT_UNFINISHED)
			{
				unfinished++;
				T_CHECK(mod_known[i].extradata != NULL);
			}
		}

		T_EQ_INT(unfinished, 1);
		Com_Error(ERR_DROP, "no room for %s", name);
	}

	return NULL;
}

void R_BeginImageRegistration(void) {}
void RM_MD5_Map(void) {}

/* what Mod_MD5Round asks of each model, 1 for one whose shape changed, and what it has the ray-traced scene forget */
static int t_changed[MAX_MOD_KNOWN + 1], t_rounded[MAX_MOD_KNOWN + 1], t_forgot[MAX_MOD_KNOWN + 1];

int
RM_MD5_Rounded(model_t *m)
{
	const ptrdiff_t i = m - mod_known;

	T_CHECK((i >= 0) && (i < mod_numknown));
	t_rounded[(i >= 0) && (i < MAX_MOD_KNOWN) ? i : MAX_MOD_KNOWN]++;
	return t_changed[(i >= 0) && (i < MAX_MOD_KNOWN) ? i : MAX_MOD_KNOWN];
}

void rmb_keep_drop(void) {}

void R_FreeUnusedImages(void) {}
qboolean R_ImageHasFreeSpace(void) { return false; }
static cvar_t t_off;
cvar_t *metal_stats = &t_off, *r_farsee = &t_off, *r_fixsurfsky = &t_off;
static cvar_t t_colored = { .value = 1 };	/* its default */
cvar_t *gl3_colorlight = &t_colored;
refdef_t r_newrefdef;
image_t gltextures[MAX_GLTEXTURES];
qboolean LM_BeginBuildingLightmaps(void) { return true; }
qboolean LM_CreateSurfaceLightmap(msurface_t *surf) { (void)surf; return true; }
int LM_EndBuildingLightmaps(void) { return 1; }
void LM_FreeLightmapBuffers(void) {}
int LM_UploadSlices(int first) { (void)first; return 1; }
void
RM_RT_ModelFree(const struct model_s *m)
{
	const ptrdiff_t i = m - mod_known;

	t_forgot[(i >= 0) && (i < MAX_MOD_KNOWN) ? i : MAX_MOD_KNOWN]++;
}
void RM_RTD_BrushLoaded(const char *n, const byte *b, const dheader_t *h) { (void)n; (void)b; (void)h; }
int rmb_buffer_static(const void *data, size_t size) { (void)data; (void)size; return 1; }
void rmb_buffer_free(int id) { (void)id; }
void rmb_texture_free(int id) { (void)id; }

/* no file is found: the name is past the length check, nothing more */
static int t_asked;

static int
t_loadfile(const char *name, void **buf)
{
	(void)name;
	t_asked++;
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

TEST(rm_model_forname_refuses_a_name_the_slot_cannot_hold)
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
		/* a new slot may be counted, and it is empty: the next name takes it */
		T_CHECK(mod_numknown == before || (mod_numknown == before + 1 && !mod_known[before].name[0]));
	}
}

TEST(rm_model_forname_accepts_a_name_one_shorter_than_the_slot)
{
	char name[MAX_QPATH + 1];
	model_t *mod;
	int (*load)(const char *, void **) = ri.FS_LoadFile;
	void (*release)(void *) = ri.FS_FreeFile;

	ri.FS_LoadFile = t_loadfile;
	ri.FS_FreeFile = t_freefile;

	/* past the length check: no file, crash off, so it is not found
	   and is not refused */
	t_console_reset();
	t_name(name, T_LONG - 1);
	t_asked = 0;
	mod = Mod_ForName(name, NULL, false);
	T_CHECK(mod == NULL);
	T_CHECK(strstr(t_console(), "too long") == NULL);
	/* the file was asked for: the name got past the check. Whether a slot is
	   counted for it depends on the tests before, which may leave an empty one */
	T_EQ_INT(t_asked, 1);

	ri.FS_LoadFile = load;
	ri.FS_FreeFile = release;
}

/*
 * A load that is refused leaves nothing (FIX135, FIX140, and Metal's own
 * RM_FreeUnfinished since TASK382): a refusal jumps past the end of
 * Mod_ForName with the slot named, its hunk open and the file in memory. The
 * same name again is no loaded model but a file that is read again, and the
 * next load of anything takes back the slot and the file. The hunk goes with
 * the slot, if the slot has it: that R_FindImage, which can end a load, is
 * only called with the hunk in the slot is checked in the one above.
 */
static const void *t_file;	/* what is on the disk: NULL for nothing */
static int t_filelen, t_loads, t_held;	/* t_held: files in memory */

static int
t_servefile(const char *name, void **buf)
{
	(void)name;
	t_loads++;
	*buf = NULL;

	if (!t_file)
	{
		return -1;
	}

	*buf = malloc(t_filelen);
	memcpy(*buf, t_file, t_filelen);
	t_held++;

	return t_filelen;
}

static void
t_dropfile(void *buf)
{
	t_held--;
	free(buf);
}

static int
t_slots_in_use(void)
{
	int i, n = 0;

	for (i = 0; i < mod_numknown; i++)
	{
		n += (RM_SlotState(&mod_known[i]) != RM_SLOT_EMPTY) || (mod_known[i].extradata != NULL);
	}

	return n;
}

static void
t_refused_load(const char *name, const void *file, int len, const char *why)
{
	const int before = t_slots_in_use();
	int i;

	for (i = 0; i < 2; i++)
	{
		t_file = file;
		t_filelen = len;
		t_loads = 0;
		t_console_reset();
		T_EXPECT_DROP(Mod_ForName(name, NULL, true));
		T_CONSOLE_HAS(why);
		T_EQ_INT(t_loads, 1);
	}

	/* a file that is not there, asked for as an entity's model is */
	t_file = NULL;
	T_CHECK(Mod_ForName("models/none.md2", NULL, false) == NULL);
	T_EQ_INT(t_slots_in_use(), before);
	T_EQ_INT(t_held, 0);
	T_CHECK(mod_filebuf == NULL);
}

TEST(rm_model_a_refused_load_leaves_no_slot)
{
	static const int junk[4] = {0x12345678, 1, 2, 3};
	static struct { int ident, version, numframes; dsprframe_t frame; } sprite;
	static struct { dmdl_t head; char skin[MAX_SKINNAME]; dstvert_t st; dtriangle_t tri; daliasframe_t frame; int glcmds[11]; } md2;
	const fb_kind_t past_light = {0, 4, 1, 100000, -1};
	const int known = mod_numknown;
	int (*load)(const char *, void **) = ri.FS_LoadFile;
	void (*release)(void *) = ri.FS_FreeFile;
	int i;

	ri.FS_LoadFile = t_servefile;
	ri.FS_FreeFile = t_dropfile;

	/* no file, a file of no kind, one that is cut off */
	t_refused_load("maps/gone.bsp", NULL, 0, "not found");
	t_refused_load("maps/junk.bsp", junk, sizeof(junk), "unknown fileid");

	/* the kind of a file is its first 4 bytes (D7): one of fewer has none */
	for (i = 1; i < 4; i++)
	{
		t_refused_load("maps/short.bsp", junk, i, "too short");
	}

	t_refused_load("maps/four.bsp", junk, 4, "unknown fileid");

	/* a map that is refused inside its loader */
	fb_build(&past_light, 1, 32);
	t_refused_load("maps/light.bsp", fb_map, fb_len, "");

	/* a skin that ends the level, when the model's hunk is the slot's and still open */
	sprite.ident = LittleLong(IDSPRITEHEADER);
	sprite.version = LittleLong(SPRITE_VERSION);
	sprite.numframes = LittleLong(1);
	sprite.frame.width = sprite.frame.height = LittleLong(16);
	strcpy(sprite.frame.name, "sprites/s.pcx");
	t_find_drops = true;
	t_refused_load("sprites/s.sp2", &sprite, sizeof(sprite), "no room for sprites/s.pcx");

	md2.head = (dmdl_t){.ident = LittleLong(IDALIASHEADER), .version = LittleLong(ALIAS_VERSION),
		.skinwidth = LittleLong(16), .skinheight = LittleLong(16), .framesize = LittleLong(sizeof(md2.frame)),
		.num_skins = LittleLong(1), .num_xyz = LittleLong(1), .num_st = LittleLong(1), .num_tris = LittleLong(1),
		.num_glcmds = LittleLong(ARRLEN(md2.glcmds)), .num_frames = LittleLong(1), .ofs_skins = LittleLong(offsetof(__typeof__(md2), skin)),
		.ofs_st = LittleLong(offsetof(__typeof__(md2), st)), .ofs_tris = LittleLong(offsetof(__typeof__(md2), tri)),
		.ofs_frames = LittleLong(offsetof(__typeof__(md2), frame)),
		.ofs_glcmds = LittleLong(offsetof(__typeof__(md2), glcmds)), .ofs_end = LittleLong(sizeof(md2))};
	md2.glcmds[0] = LittleLong(3);	/* a strip of the one vertex three times, and the end */
	strcpy(md2.skin, "models/m/skin.pcx");
	t_refused_load("models/m/tris.md2", &md2, sizeof(md2), "no room for models/m/skin.pcx");
	t_find_drops = false;

	/* and the same file loads once nothing ends it: one slot, found again without a read */
	t_file = &sprite;
	t_filelen = sizeof(sprite);
	{
		model_t *const mod = Mod_ForName("sprites/s.sp2", NULL, true);

		T_CHECK(mod && RM_SlotState(mod) == RM_SLOT_LOADED);
		t_loads = 0;
		T_CHECK(Mod_ForName("sprites/s.sp2", NULL, true) == mod);
		T_EQ_INT(t_loads, 0);
		T_EQ_INT(t_held, 0);
		Mod_Free(mod);
	}

	mod_numknown = known;	/* the slots that these loads made are empty */
	ri.FS_LoadFile = load;
	ri.FS_FreeFile = release;
}

/* the level that was refused is asked for again, as a reconnect does: read again, and not the half of it that was left */
TEST(rm_model_a_refused_map_is_read_again)
{
	static const int junk[4] = {0x12345678, 1, 2, 3};
	int (*load)(const char *, void **) = ri.FS_LoadFile;
	void (*release)(void *) = ri.FS_FreeFile;
	cvar_t *(*get)(const char *, const char *, int) = ri.Cvar_Get;
	const int known = mod_numknown;
	int i;

	ri.FS_LoadFile = t_servefile;
	ri.FS_FreeFile = t_dropfile;
	ri.Cvar_Get = Cvar_Get;
	t_file = junk;
	t_filelen = sizeof(junk);

	for (i = 0; i < 2; i++)
	{
		t_loads = 0;
		T_EXPECT_DROP(RI_BeginRegistration("refused"));
		T_EQ_INT(t_loads, 1);
		T_CHECK(r_worldmodel == NULL);
	}

	/* and another level after it has the world's slot, the first one */
	t_file = NULL;
	T_EXPECT_DROP(RI_BeginRegistration("gone"));
	T_EQ_STR(mod_known[0].name, "maps/gone.bsp");
	T_EQ_INT(t_held, 0);
	RM_FreeUnfinished();
	T_CHECK(!mod_known[0].name[0]);

	mod_numknown = known;
	ri.FS_LoadFile = load;
	ri.FS_FreeFile = release;
	ri.Cvar_Get = get;
}

TEST(rm_model_loads_a_map_whose_lumps_start_anywhere)
{
	fb_placed_cases();
}

TEST(rm_model_refuses_light_samples_outside_the_lump)
{
	fb_light_cases();
}

TEST(rm_model_loads_a_map_that_was_never_lit)
{
	fb_unlit_map_cases();
}

TEST(rm_model_loads_a_sky_face_without_samples)
{
	fb_sky_cases();
}

TEST(rm_model_gives_a_face_the_light_map_size_of_the_light_tool)
{
	fb_size_cases();
}

TEST(rm_model_refuses_a_face_without_a_finite_range)
{
	fb_endless_cases();
}

TEST(rm_model_loads_turned_faces_a_light_tool_rounded_otherwise)
{
	fb_turned_cases();
}

TEST(rm_light_point_over_a_face_without_samples_is_black)
{
	fb_light_point_cases();
}

TEST(rm_model_refuses_a_face_whose_coordinate_no_light_point_can_reach)
{
	fb_light_point_far_cases();
}

TEST(rm_light_point_far_past_a_face_has_the_light_of_the_one_below)
{
	fb_light_point_past_cases();
}

TEST(rm_model_loads_a_narrow_face_at_the_end_of_the_lump)
{
	fb_narrow_cases();
}

TEST(rm_model_loads_all_unlit_faces_of_a_map_that_was_never_lit)
{
	fb_mixed_unlit_cases();
}

TEST(rm_model_loads_sky_and_narrow_faces_in_one_lit_map)
{
	fb_mixed_lit_cases();
}

TEST(rm_model_refuses_a_submodel_outside_the_faces_and_nodes)
{
	fb_submodel_cases();
}

/* the world's own faces, model 0 */
TEST(rm_model_refuses_a_world_outside_the_faces)
{
	static const fb_kind_t kind = {0, 4, 1, -1, -1};
	static const int bad[][2] = {{0, FB_FACES + 1}, {1, FB_FACES}, {-1, 1}, {0, -1}};
	int i;

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		const dmodel_t world = {{0}, {0}, {0}, 0, bad[i][0], bad[i][1]};

		fb_build(&kind, 1, 0);
		fb_lump(LUMP_MODELS, &world, sizeof(world));
		fb_built_refused("submodel 0 ");
	}
}

TEST(rm_model_holds_the_faces_and_their_edges_to_the_limits)
{
	fb_shared_cases();
}

TEST(rm_model_refuses_a_map_that_takes_too_much_memory)
{
	fb_hunk_cases();
}

TEST(rm_model_refuses_a_face_without_a_texinfo)
{
	fb_texinfo_cases();
}

TEST(rm_model_refuses_a_warped_face_of_too_many_edges)
{
	fb_warp_cases();
}

/* the light map of a turned wall, as the light tool wrote it (FIX480) */
TEST(rm_light_map_holds_the_light_of_a_turned_wall_of_240_units)
{
	byte dest[6][18][4];
	int s, t;

	fb_build_turned_wall();
	fb_light_world();
	T_EQ_INT(r_worldmodel->surfaces[0].extents[0], 272);
	T_EQ_INT(r_worldmodel->surfaces[0].extents[1], 80);
	R_BuildLightMap(&r_worldmodel->surfaces[0], dest[0][0], sizeof(dest[0]));

	for (t = 0; t < 6; t++)
	{
		for (s = 0; s < 18; s++)
		{
			/* the alpha is the brightest colour, before the gamma table */
			T_EQ_INT(dest[t][s][3], fb_turned_wall_light(s, t));
		}
	}

	r_worldmodel = NULL;
	fb_free();
}

/* the light rules of facebounds.h, which the loader and the light point share */
TEST(light_run_never_reads_past_the_room_behind_the_lump)
{
	fb_room_cases();
}

TEST(light_coords_are_on_the_face_or_on_none)
{
	fb_light_coords_cases();
}

/*
 * The cluster index is the map's (a leaf's signed short): Mod_ClusterPVS
 * gives the no-vis row for any cluster outside [0, numclusters) and for a
 * map without visibility, and reads bitofs only inside the checked table.
 */
TEST(rm_model_cluster_out_of_range_sees_everything)
{
	static const int outside[] = { -1, 2, -2, 32767, -32768 };
	/* two clusters: the count and offset pairs, then one byte of each row */
	static int lump[1 + 2 * 2 + 1];
	byte *rows = (byte *)&lump[5];
	model_t mod;

	lump[0] = 2;
	lump[1] = 20;
	lump[2] = 21;
	lump[3] = 22;
	lump[4] = 23;
	rows[0] = 0x01;
	rows[2] = 0x02;
	memset(&mod, 0, sizeof(mod));
	mod.vis = (dvis_t *)lump;
	mod.vislen = sizeof(lump);

	T_EQ_INT(Mod_ClusterPVS(0, &mod)[0], 0x01);
	T_EQ_INT(Mod_ClusterPVS(1, &mod)[0], 0x02);
	for (size_t i = 0; i < sizeof(outside) / sizeof(outside[0]); i++)
	{
		T_CHECK(Mod_ClusterPVS(outside[i], &mod) == mod_novis);
	}
	mod.vis = NULL;
	T_CHECK(Mod_ClusterPVS(0, &mod) == mod_novis);
}

/*
 * Another r_md5_round (TASK415): Mod_MD5Round asks every slot with a model
 * up to the last one, once, no empty one between them, and the ray-traced
 * scene forgets those alone whose shape changed.
 */
TEST(rm_model_every_loaded_model_is_rounded)
{
	static model_t was[MAX_MOD_KNOWN];
	static int hunk;
	const int had = mod_numknown;
	int i;

	memcpy(was, mod_known, sizeof(was));
	memset(mod_known, 0, sizeof(mod_known));
	memset(t_rounded, 0, sizeof(t_rounded));
	memset(t_forgot, 0, sizeof(t_forgot));
	mod_numknown = 7;

	for (i = 0; i < 9; i++)
	{
		t_changed[i] = i % 2;   /* 1, 3, 5 and 7 */

		if (i != 3)
		{
			mod_known[i].name[0] = 'm';
			mod_known[i].loaded = true;
			mod_known[i].extradata = &hunk;
		}
	}

	Mod_MD5Round();

	for (i = 0; i <= MAX_MOD_KNOWN; i++)
	{
		T_EQ_INT(t_rounded[i], (i < 7) && (i != 3));
		T_EQ_INT(t_forgot[i], (i == 1) || (i == 5));
	}

	memset(t_changed, 0, sizeof(t_changed));
	memcpy(mod_known, was, sizeof(was));
	mod_numknown = had;
}
