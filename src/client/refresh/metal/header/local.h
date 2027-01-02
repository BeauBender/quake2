/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The front end of ref_metal: its globals and the functions its C files
 * share (docs/plans/ref-metal-native.md, section 2). No graphics API type
 * and no graphics API header; the back end is reached through rmb.h.
 *
 * =======================================================================
 */

#ifndef RM_LOCAL_H
#define RM_LOCAL_H

#include <stdio.h>
#include <stdlib.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <string.h>

#include "../../ref_shared.h"
#include "rmb.h"

#define REF_VERSION DISPLAYNAME " Metal Refresher"

/* the cvars, by gl1's names where gl1 has them */
extern cvar_t *r_clear;
extern cvar_t *r_mode;
extern cvar_t *r_customwidth;
extern cvar_t *r_customheight;
extern cvar_t *r_norefresh;
extern cvar_t *r_vsync;
extern cvar_t *vid_fullscreen;
extern cvar_t *metal_stats;
extern cvar_t *metal_lightmap_filter;

/* calls to entry points that do nothing yet (rm_main.c) */
extern unsigned long rm_noop_calls;

/* rm_sdl.c: the window seat */
extern qboolean IsHighDPIaware;
int RI_PrepareForWindow(void);
int RI_InitContext(void *win);
void RI_GetDrawableSize(int *width, int *height);
/*
 * The layer's drawable and the insets of its safe rectangle, where
 * viddef lies (rm_frame_layout): on iOS the window's whole pixels and the
 * rectangle (rm_sdl.c, TASK147); elsewhere the drawable's size, no inset.
 */
#if defined(__APPLE__) && TARGET_OS_IPHONE
void RI_GetLayer(int *width, int *height, rm_inset_t *in);
#else
#define RI_GetLayer(width, height, in) \
	do { RI_GetDrawableSize((width), (height)); memset((in), 0, sizeof(rm_inset_t)); } while (0)
#endif
void RI_ShutdownContext(void);
qboolean RI_IsVSyncActive(void);
int RI_GetSDLVersion(void);

extern cvar_t *gl_texturemode;
extern cvar_t *gl_anisotropic;
extern cvar_t *gl_nolerp_list;
extern cvar_t *r_lerp_list;
extern cvar_t *r_2D_unfiltered;
extern cvar_t *r_videos_unfiltered;
extern cvar_t *r_scale8bittextures;
extern cvar_t *metal_colorspace;
extern cvar_t *metal_hud;
extern cvar_t *metal_2d_sharp;
extern cvar_t *r_retexturing;
extern cvar_t *r_validation;
extern cvar_t *vid_gamma;

/* the world and the view (N4), by gl1's names */
extern cvar_t *r_drawworld;
extern cvar_t *r_novis;
extern cvar_t *r_lockpvs;
extern cvar_t *r_cull;
extern cvar_t *r_fullbright;
extern cvar_t *r_fixsurfsky;
extern cvar_t *r_farsee;
extern cvar_t *gl_znear;
extern cvar_t *gl_polyblend;
extern cvar_t *r_2d_brightness;   /* of the menu, the status bar and videos (TASK382) */
extern cvar_t *gl1_waterwarp;
extern cvar_t *r_water_ripple;     /* in place of gl1_waterwarp (TASK382) */

/* the lightmaps (N5), by gl1's names */
extern cvar_t *r_modulate;
extern cvar_t *gl1_minlight;
extern cvar_t *gl3_colorlight;
extern cvar_t *gl_zfix;
extern cvar_t *gl1_overbrightbits;
extern cvar_t *gl_lightmap;     /* r_lightmap */
extern cvar_t *gl1_dynamic;
extern cvar_t *r_pixel_dlights;    /* the dynamic lights for each pixel, not in the lightmaps (TASK382) */
extern cvar_t *gl1_flashblend;
extern cvar_t *r_lightlevel;

/* the entities (N7), by gl1's names */
extern cvar_t *r_drawentities;
extern cvar_t *r_lerpmodels;
extern cvar_t *gl_lefthand;     /* hand */
extern cvar_t *r_gunfov;

/* the shadows (N8), by gl1's names */
extern cvar_t *gl_shadows;      /* r_shadows */
extern cvar_t *gl1_stencilshadow;

/* the particles (N9), by gl1's names */
extern cvar_t *gl1_particle_min_size;
extern cvar_t *gl1_particle_max_size;
extern cvar_t *gl1_particle_size;
extern cvar_t *gl1_particle_att_a;
extern cvar_t *gl1_particle_att_b;
extern cvar_t *gl1_particle_att_c;
extern cvar_t *metal_particle_cap;
extern cvar_t *gl1_particle_square;
extern cvar_t *gl1_pointparameters;
extern cvar_t *r_particle_fade;  /* a soft edge, as the OpenGL 3.2 renderer had (TASK382) */
extern cvar_t *r_particle_soft;  /* TASK428, 0 by default: sprites fade at the level, smoke and blood take its light, in Enhanced and Ray traced */
extern cvar_t *r_refract;        /* TASK439, 0 by default: water and glass bend what is behind them, in Enhanced and Ray traced */
extern cvar_t *r_burst;          /* 0 by default: the explosions of rockets and grenades as fire and smoke, in Enhanced and Ray traced (docs/runbook/TASK457.md) */

/* from gl1's header/local.h, without the GL fields; a scrap image has no texture of its own (texnum RM_TEXNUM_SCRAP) */
#define MAX_GLTEXTURES 1024
#define RM_TEXNUM_SCRAP -1               /* a scrap image's texnum: the slot is used, its texture is the atlas's */

typedef struct image_s
{
	char name[MAX_QPATH];               /* game path, including extension */
	imagetype_t type;
	int width, height;                  /* source image */
	int upload_width, upload_height;    /* as uploaded: the source size; under Retro powers of two, at most 256, but for a 2D pic (TASK186) */
	int registration_sequence;          /* 0 = free */
	struct msurface_s *texturechain;    /* for sort-by-texture world drawing */
	int texnum;                         /* the back end's texture id, 0 = free slot, RM_TEXNUM_SCRAP for a scrap image */
	int sampler;                        /* RMB_SAMPLER(class, clamp) */
	float sl, tl, sh, th;               /* 0,0 - 1,1 unless part of the scrap */
	qboolean scrap;                     /* part of an atlas (rm_scrap.c), sl, tl, sh, th inside it */
	int scrapnum;                       /* the atlas index of a scrap image, its texture looked up at each draw */
	qboolean has_alpha;
	byte *detail_rgba;                  /* TASK432: a wall that can have detail: its picture as uploaded, until r_detail makes the next two; else NULL */
	int detail;                         /* the texture of its rivets, seams and rust (rm_detail_wall_t's shapes), 0 without */
	int detail_plain;                   /* and its picture without rivets and seams */
	float detail_tone[6];               /* rm_detail_wall_t's tone */
	float mean[3];                      /* TASK56: a sky image's mean colour as uploaded, 0 to 1 a channel (rm_rtsun_mean); 0 for the rest */
	struct image_s *skin_detail[2];     /* TASK437: a skin with detail: its darkest and lightest colours (rm_skin.c); NULL for the rest */
} image_t;

/* the lightmap block of gl1 (BLOCK_WIDTH, BLOCK_HEIGHT), which the lightmap coordinates are relative to */
#define RM_LM_BLOCK_WIDTH RM_LM_WIDTH
#define RM_LM_BLOCK_HEIGHT RM_LM_HEIGHT

#include "model.h"

extern image_t gltextures[MAX_GLTEXTURES];
extern image_t *r_notexture;
extern image_t *r_particletexture;  /* gl1's: the textured particles' dot (rm_misc.c makes it, N9) */
extern int registration_sequence;
extern float rm_sw_gamma;
extern float rm_2d_gamma;
extern float rm_inverse_intensity_value;
extern int numgltextures;
extern unsigned d_8to24table[256];
extern unsigned r_rawpalette[256];
extern byte gammatable[256];
extern byte gammatable2d[256];

/* rm_image.c */
void R_InitImages(void);
void R_ShutdownImages(void);
void R_FreeUnusedImages(void);
qboolean R_ImageHasFreeSpace(void);
void R_BeginImageRegistration(void);
void R_TextureMode(const char *string);
int rm_image_flat_linear(void);
/* TASK185: the Retro uploads since R_InitImages: textures kept as RGB565 and as ARGB4444, how many were resampled to other sides (TASK186), the largest side kept */
void RM_RetroImageCounts(int *rgb565, int *argb4444, int *resampled, int *maxside);
void R_ImageList_f(void);
void R_LightScaleTexture(unsigned *in, int inwidth, int inheight, qboolean only_gamma, const byte *gamma);
image_t *R_FindImage(const char *name, imagetype_t type);
image_t *R_LoadPic(const char *name, byte *pic, int width, int realwidth,
		int height, int realheight, size_t data_size, imagetype_t type, int bits);

/* rm_scrap.c */
void Scrap_Init(void);
void Scrap_Shutdown(void);
int Scrap_AllocBlock(unsigned w, unsigned h, int *x, int *y, const unsigned *pic, int scrap_offset);
int Scrap_Texture(int texnum);
int Scrap_Sampler(int texnum);
void Scrap_Update(void);

/* rm_draw.c */
void RM_InitDraw(void);
void RM_ShutdownDraw(void);
/* draws the batched 2D quads, as gl1's R_ApplyGLBuffer does where it is called */
void RM_Flush2D(void);
/* rm_main.c: ends a pending metal_hdr_probe, as the context is shut down (a restart keeps the statics) */
void RM_HdrProbeCancel(void);
/* rm_main.c, TASK443: the rows of the world view's rectangle in the frame, in pixels, whatever size a scaler draws it at */
int RM_ViewOutRows(void);
image_t *RDraw_FindPic(const char *name);
void RDraw_GetPicSize(int *w, int *h, const char *name);
void RDraw_PicScaled(int x, int y, const char *pic, float factor);
void RDraw_PicScaledCol(int x, int y, const char *pic, float factor, const float color[3]);
void RDraw_StretchPic(int x, int y, int w, int h, const char *pic);
void RDraw_CharScaled(int x, int y, int num, float scale);
void RDraw_TileClear(int x, int y, int w, int h, const char *pic);
void RDraw_Fill(int x, int y, int w, int h, int c);
void RDraw_FadeScreen(void);
void RDraw_StretchRaw(int x, int y, int w, int h, int cols, int rows, const byte *data, int bits);
void RI_SetPalette(const unsigned char *palette);

/* rm_surf.c: the world */
extern int r_framecount, r_visframecount;
extern cplane_t frustum[4];
extern vec3_t vup, vpn, vright, r_origin;
void R_MarkLeaves(void);
/* the view a frame's 3D draws share: gl1's world matrix and projection, their product, the viewport and the culling */
typedef struct
{
	float world[16], proj[16], mvp[16];
	rm_viewport_t vp;
	rm_inset_t ext;   /* how far the view goes on past viddef, in the frame's pixels (rm_view_ext) */
	int cull;
} rm_view_t;

/* rm_main.c: where viddef lies in the frame (rm_frame_layout); all 0 but on iPhone and iPad */
extern rm_inset_t rm_place;

/* draws the world (sky box included) in view */
void R_DrawWorld(const rm_view_t *view);
/* gl1's R_DrawAlphaSurfaces: the translucent surfaces of the walk, blended, last to first */
void R_DrawAlphaSurfaces(const rm_view_t *view);
/* TASK439: before them in a GBUFFER view's forward pass, tells the back end to copy the picture when they bend what is behind them */
void R_RefractView(const rm_view_t *view);
int R_RefractFaces(int on);   /* rm_surf.c: 1 when the view's translucent surfaces will bend what is behind them */

/* TASK425: whether the world drawn last has a light surface in view, those surfaces drawn again, and brush entities' while on is set */
int R_GlowWorldAny(void);
void R_GlowWorld(const rm_view_t *view);
void R_GlowBrushes(int on);
/* the translucent surfaces that R_DrawAlphaSurfaces drew last, again, as covers of the light behind them */
void R_GlowAlphaSurfaces(const rm_view_t *view);

/* rm_effects.c, TASK425: the sources of the bloom. R_GlowKeep between the view's opaque draws and its translucent ones, R_DrawGlow after the last */
void R_GlowKeep(void);
void R_DrawGlow(const rm_view_t *view);
/* rm_main.c's, for them */
float R_BloomStrength(const refdef_t *fd);
/* whether the look is one that has the bloom, the models' glow and the light of smoke and blood (mtl_bloom_look) */
int R_BloomLook(void);

/* TASK446: how much of its mood the Ray traced look has (r_rt_mood, r_rt_mood_strength), 0 to 1, for the light that is colder with it */
float R_MoodStrength(void);
void R_DrawEntity(const entity_t *currententity, int *depth_write);
void R_PolyBlend(void);
/* the surfaces of the last view R_DrawWorld skipped, by class, into s (metal_stats) */
void RM_WorldSkips(rmb_stats_t *s);
void RM_WorldSkipsClear(void);
/* the world's normals buffer for the G-buffer raster, made on the first call of a map (rm_model.c, TASK54); 0 without */
int RM_WorldNormals(void);
/* the entities of the last view not drawn, by class (rm_main.c, N7), into s (metal_stats) */
void RM_EntitySkips(rmb_stats_t *s);

/* rm_warp.c (gl1_warp.c): the sky box, the warped water and the batches of per-frame vertices */
void RM_SetSky(const char *name, float rotate, vec3_t axis);
void RM_SkyClear(void);
int RM_SkyBox(int *texnums, float *rotate, float *axis);   /* TASK158: the water reflections' world-space sky */
int RM_SkyMeans(float (*means)[3], int *have);   /* TASK56: each sky face's mean colour (image_t.mean), gl1's face order; 1 when every face has one */
int RM_AddSkySurface(const rm_world_t *w, const msurface_t *fa);
int RM_DrawSkyBox(const rm_view_t *view);
int RM_GlowSkyBox(const rm_view_t *view);   /* TASK425: the sky again, darker, as a source of the bloom; the number of its faces drawn */
int RM_SubdivideSurface(model_t *loadmodel, rm_world_t *w, msurface_t *fa);
int RM_EmitWaterPolys(const rm_world_t *w, const msurface_t *fa);
void RM_DynBegin(const rm_view_t *view, unsigned long *skips);
void RM_DynFlush(void);
void RM_DynState(const rmb_dyn_t *d);
void RM_DynSurface(void);
int RM_DynPoly(const rm_world_t *w, const msurface_t *fa, float scroll);

/* rm_lightmap.c: the lightmap slices of the world (gl1_lightmap.c) */
void LM_FreeLightmapBuffers(void);
qboolean LM_BeginBuildingLightmaps(void);
qboolean LM_CreateSurfaceLightmap(msurface_t *surf);
int LM_EndBuildingLightmaps(void);
int LM_UploadSlices(int slices);
byte *LM_SliceBuffer(int slice);

/* rm_main.c: prints why a step of the start failed, and keeps it for RI_Init's last line */
void RM_Why(const char *step, const char *why);

/* rm_light.c (gl1_light.c) */
void R_LightColorChanged(void);
void R_InitLight(void);
void R_SetCacheState(msurface_t *surf);
qboolean R_BuildLightMap(msurface_t *surf, byte *dest, int stride);
void R_MarkSurfaceLights(dlight_t *light, int bit, mnode_t *node, int lightframecount);
void R_PushDlights(void);
/* the frame's dynamic lights: the refdef's, copied and checked (rm_dlight_ok); r_newrefdef names the copy */
void R_TakeDlights(void);
void RM_DlightSkips(rmb_stats_t *s);
/* the dynamic-light step of R_BuildLightMap (N8, on): RT3 turns it off */
extern qboolean r_dlight_term;
/* marks the frame's dynamic lights on a brush entity's surfaces (gl1's R_GetBrushesLighting) */
void R_MarkBrushLights(const model_t *currentmodel);
/* r_pixel_dlights for the view that starts; forward: its walls are lit as they are drawn, not by a resolve */
void R_PixelLightsView(int forward);
/* its lights for the draws to come: the world's (NULL) or a brush entity's */
void R_PixelLights(const entity_t *e);
void R_LightsFor(const entity_t *e, struct rm_plights_s *l);

/*
 * TASK432, a wall's detail up close (rm_detailscene.c): the settings; the
 * view, before its first pass opens; the eye and the moving lights in the
 * space of the brush model e, the world's for NULL; and the next draws'
 * image, NULL for walls without detail. An image's part: whether the picture
 * data, which is about to be uploaded for it, is one of a wall that has detail;
 * then, once it is uploaded as data, its copy to make the detail from; and the end of both.
 */
void RM_Detail_Init(void);
void RM_Detail_Shutdown(void);
void RM_Detail_Begin(int gbuffer);
void RM_Detail_MapLoaded(void);
void RM_Detail_Lights(const entity_t *e);
void RM_Detail_Wall(const image_t *image);
int RM_Detail_Its(const image_t *image, const unsigned *data, int width, int height);
void RM_Detail_Keep(image_t *image, const unsigned *data, int width, int height);
void RM_Detail_Free(image_t *image);
/* TASK436: 1, with the plate's colour in rgb[3], for a wall that the view being drawn shows with detail; else 0 */
int RM_Detail_Metal(const image_t *image, float *rgb);

/* rm_detailscene.c: the screens of the game (TASK449) */
void RM_Screens_Its(const image_t *image, const unsigned *data, int width, int height);
int RM_Screens_Glows(const image_t *image);
int RM_Screens_Light(const image_t *image);
int RM_Screens_On(void);   /* TASK455 */
int RM_Screens_Glow(const image_t *image, float *glow);
/* gl1's lightspot: where the last R_LightPoint met a node (the alias shadows) */
const float *R_LightSpot(void);
void R_LightPoint(entity_t *currententity, vec3_t p, vec3_t color);
void R_LightPointAt(const vec3_t p, vec3_t color);   /* TASK428: a particle's, the shadows' light point kept */
void R_LightPointDynamic(const vec3_t origin, vec3_t color);   /* FIX585: the dynamic lights' part of R_LightPoint's colour */
/* TASK446, FIX585: a model's stock light with the mood (rm_mesh.c); shadelight is left as it is without it */
void R_MoodModelLight(int flags, int rdflags, float time, const vec3_t origin, const vec3_t point, vec3_t shadelight);
void R_SetLightLevel(void);
const byte *R_Minlight(void);

/*
 * rm_mesh.c (gl1_mesh.c) and rm_surf.c (gl1_surf.c): an alias and a brush
 * entity, in the pass whose depth writes are depth_write; 0 when a value
 * is refused or the draw is (the caller counts it), 1 when drawn or culled
 */
int R_DrawAliasModel(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view, int depth_write);

/*
 * What R_DrawAliasModel draws (TASK54): the model and its shadow (ALL, the
 * stock view), the model alone (MODEL, the G-buffer raster) or the shadow
 * alone (SHADOW, the forward pass after the resolve)
 */
#define RM_ALIAS_ALL 0
#define RM_ALIAS_MODEL 1
#define RM_ALIAS_SHADOW 2
#define RM_ALIAS_GLOW 3         /* the model as the forward pass draws it, without its shadow: a source of the bloom (TASK425) */
void R_AliasPassMode(int mode);
/* TASK424: 1 when the entity is an alias model whose MD5 has a glow picture and the glow is drawn now (the look, r_md5_glow, its flags) */
int R_AliasGlows(const entity_t *e);
int R_DrawBrushModel(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view,
		int depth_write);

/*
 * rm_light.c, gl1_flashblend's blobs (gl1_light.c), and rm_effects.c
 * (gl1_main.c), the sprites, beams and null models (N8), in the pass whose
 * depth writes are depth_write; 0 when a value or the draw is refused (the
 * caller counts it), 1 when drawn or nothing is to be drawn. R_DrawBeam
 * sets *drawn when gl1 reaches its glDepthMask(GL_TRUE).
 */
int R_RenderDlights(const rm_view_t *view);
int R_DrawSpriteModel(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view, int depth_write);
int R_DrawBeam(const entity_t *currententity, const rm_view_t *view, int *drawn);
int R_DrawNullModel(const entity_t *currententity, const rm_view_t *view, int depth_write);

/*
 * rm_effects.c, the particles (gl1_main.c, N9): gl1's point state from
 * the cvars at start-up (R_SetDefaultState; gl1_pointparameters is read
 * then), gl1_particle_square's change between frames, the view's
 * particles after the flash blobs (0 when the draw is refused) and the
 * particles of the last view not drawn (metal_stats)
 */
void R_InitParticles(void);
void R_ParticleSquare(void);
int R_DrawParticles(const rm_view_t *view);
int R_GlowParticles(const rm_view_t *view);   /* TASK425: drawn again, those that give no light black */
int R_GlowParticlesAny(void);
/* TASK428: before the resolve of a GBUFFER view, tells the back end whether the forward pass has draws that fade at the level */
void R_SoftView(const rm_view_t *view);
/*
 * rm_burst.c, r_burst (docs/runbook/TASK457.md), 0 by default: R_BurstTakes is 1 for an entity whose model the fire
 * stands in for (the forward pass's, R_EntitySplit); R_BurstView asks for the level's depth before the resolve of a
 * view that has one; R_BurstDraw draws it in the place of the model, 0 where it cannot (the model is drawn then);
 * R_BurstShutdown frees its pipeline.
 */
int R_BurstTakes(const entity_t *e);
int R_BurstFile(const char *name, const void *file, int len);   /* 1 for the game's own file of an explosion's model, asked when a model is read */
void R_BurstView(const rm_view_t *view);
void R_BurstMirror(const refdef_t *fd, int models);   /* TASK459: what the mirrors' passes are told of the view */
int R_BurstDraw(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view);
void R_BurstFlush(const rm_view_t *view, int side);   /* the view's bursts that wait, from far to near: 0 those behind a see-through face, before those faces; 1 the others, after them */
const msurface_t *R_AlphaSurfaceAfter(const msurface_t *s);   /* rm_surf.c: the see-through faces that are drawn next, one after another: the first for NULL, NULL after the last */
void R_BurstShutdown(void);
void RM_ParticleSkips(rmb_stats_t *s);

/* rm_misc.c */
void R_InitBuiltinTextures(void);
/* gl1's R_InitParticleTexture: r_particletexture, the dot or (gl1_particle_square) the square, made again */
void R_InitParticleTexture(void);
void R_ScreenShot(void);
void RM_PrintStats(void);
/* the directory of ref_metal.dylib, where ref_metal.metallib lies; 0 when unknown */
int RM_ModuleDir(char *dir, size_t len);
/* Keeps this image mapped after the engine's dlclose (RTLD_NODELETE): completion handlers run its code. */
int RM_KeepMapped(void);

/*
 * rm_main.c: the value an effect cvar has under the presentation mode
 * (TASK183, rm_pres_value): the mode's own for a cvar the mode decides,
 * else the cvar's. The scenes read their switches through it; no cvar is
 * written. TASK195: the user's value is first the tuning harness's B side
 * when r_rt_ab shows it (rm_ab_value), so the scenes read their tuning
 * cvars through it too; RM_EffectString is the same for a cvar read as a
 * string (r_rt_sun_angles), valid until the next call. RM_EffectOverlaid
 * is 1 when either overlay supplies the value, 0 when it is the user's own.
 */
float RM_Effect(const cvar_t *cv);
/* TASK113: the denoiser that runs (RM_DN_*), r_rt_denoiser as the device allows (rm_fxscene.c) */
int RM_FX_Denoiser(void);
/* the presentation mode this device runs (RM_PRES_*, rm_rtgate.h), as RI_Init read it: the image uploads and the 3D view's size follow it (TASK185) */
int RM_PresentationMode(void);

/*
 * rm_marksscene.c (TASK427): the shot marks. _Init registers r_marks and the command r_mark. _NewMap forgets
 * the marks and, with r_marks on, makes the picture when it is not there yet. _Draw draws them as the last draw
 * of a G-buffer view's raster before the resolve (none with r_marks 0, in Retro, or in a view of another path).
 */
void RM_Marks_Init(void);
void RM_Marks_Shutdown(void);
void RM_Marks_NewMap(void);
void RM_Marks_Draw(const rm_view_t *view, const refdef_t *fd);
/*
 * FIX245: fx (r_metalfx) as the first world view of the map just loaded will read it, in v, and that view's
 * rectangle, in out; 0 where the view cannot be told at the end of the registration. It leaves no state behind.
 */
int RM_PresFirstView(const cvar_t *fx, rm_viewport_t *out, float *v);
const char *RM_EffectString(const cvar_t *cv);
int RM_EffectOverlaid(const cvar_t *cv);

/* ---- rm_msaa.c ---- */

/*
 * Multisampling (r_msaa_samples, TASK360). What a view has that it does not
 * go with, or that is missing for it: such a view is drawn as at 0.
 */
#define RM_MSAA_MENU    1u     /* the player model of a menu is part of the menu, which is as at 0 */
#define RM_MSAA_FAILED  2u     /* its pipelines or its targets could not be made */
#define RM_MSAA_TRACED  4u     /* the Ray traced look */
#define RM_MSAA_RETRO   8u     /* the Retro look */
#define RM_MSAA_RT      16u    /* a ray-traced layer is switched on, as the menu writes Enhanced */
#define RM_MSAA_GBUFFER 32u    /* the view needs the G-buffer for anything else */
#define RM_MSAA_MOTION  64u    /* the view needs the motion: a MetalFX scaler, r_rt_motion */
#define RM_MSAA_BLOOM   128u   /* r_bloom draws in this look */
#define RM_MSAA_HDR     256u   /* the float16 path of r_hdr */
#define RM_MSAA_VIEW    511u   /* all of them */
/* and the two reasons that are no property of a view, *why alone */
#define RM_MSAA_LOWER   512u   /* the GPU lacks the count: the highest one it has below it */
#define RM_MSAA_ABSENT  1024u  /* the GPU has no count from 2 up to the one asked for */

/*
 * The samples a pixel of the view gets, 0 for a view without them: asked is
 * r_msaa_samples as it stands (any float), have the counts of the GPU (bit n
 * for n samples), view the RM_MSAA_* above that hold for the view. *why is 0
 * when it gets what was asked for, else the one reason to tell.
 */
int rm_msaa_samples(float asked, unsigned have, unsigned view, unsigned *why);

/* the words of a reason; NULL for 0 and for the menu, of which nothing is said */
const char *rm_msaa_why(unsigned why);

/* the cvar, and the pipelines for its count: as the renderer starts, with the window there */
void RM_MSAA_Init(void);
/* the samples of the view fd on path (RM_GB_PATH_*), for rmb_msaa_next */
int RM_MSAA_View(const refdef_t *fd, int path);

#endif /* RM_LOCAL_H */
