/*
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
 * The RT-primary presentation's direct light in ref_metal (TASK188, PM6
 * slice 1; docs/plans/presentation-modes.md, section 4.1). Under
 * r_presentation 3 only, a compute pass after the G-buffer raster gives
 * every lightmapped world pixel the light of the map's point and spot
 * lights (TASK187's light entities) in place of its lightmap: for each
 * light in range, qrad3's linear falloff times N.L times the light's
 * colour and lightstyle, with one shadow ray through the frame's
 * acceleration structure. The sum is in the lightmap's units (a byte of
 * 255 reads 1) and is scaled by one exposure, the fit of rm_rtdir_fit
 * or a fixed r_rt_direct_exposure.
 *
 * The rm_rtdir_* functions are plain C with neither SDL nor Metal
 * (rm_rtdir.c), host-tested by tests/metal/rm_rtdir_test.c with the
 * per-pixel arithmetic of common/mtl_rtdir_math.h; the rmb_rtdir_*
 * functions are the back end's (rmb_rtdir.m).
 *
 * =======================================================================
 */

#ifndef RM_RTDIR_H
#define RM_RTDIR_H

#include <stddef.h>

#include "rmb.h"
#include "rm_rtfx.h"
#include "../common/rm_gun_reader.h"
#include "rm_rtlights.h"
#include "rm_rttemporal.h"
#include "../common/mtl_shader_math.h"
#include "../common/mtl_rts_math.h"
#include "../common/mtl_rtdir_math.h"
#include "../common/mtl_rtmove_math.h"
#include "../common/mtl_rtsun_math.h"
#include "../common/mtl_rtsky_math.h"
#include "../common/mtl_rtexp_math.h"
#include "../common/mtl_rtlive_math.h"

/* ---- rm_rtdir.c: no SDL, no Metal ----------------------------------------------------- */

/* the fit's bounds: the exposure never leaves them, so a frame is neither black nor blown out by it */
#define RM_RTDIR_FIT_MIN 0.25f
#define RM_RTDIR_FIT_MAX 16.0f

/* r_rt_direct_exposure's upper bound; 0 (the default) takes the fit */
#define RM_RTDIR_EXPOSURE_MAX 64.0f

/*
 * r_rt_direct_show (development): 0 the picture, 1 the direct term alone
 * (the light the resolve reads, as grey on white albedo), 2 the shadow
 * visibility (each world pixel's share of the lights in range whose ray
 * reached them: white all, black none; dark blue no light in range), 3
 * the direct term alone with no shadow ray traced (every light in range
 * counts as seen), 4 the dynamic lights' term alone, with their shadow
 * rays (TASK188 slice 3b), 5 the sky light's term alone and 6 the sun's
 * term alone, each with its ray (TASK189). Only the picture adds the
 * sky's and the sun's terms: views 1 to 4 trace neither ray, so 1 is the
 * direct term alone and 3 differs from it by its shadows only
 * (mtl_rtsky_traces). 7 is the bounce's term alone (TASK189 slice 2),
 * which only the picture adds besides (mtl_rtsky_bounces). v clamped to 0
 * to RM_RTDIR_SHOW_MAX before it is cut to an int; 0 for a value that is
 * not finite.
 */
#define RM_RTDIR_SHOW_MAX 7
#define RM_RTDIR_SHOW_DIRECT 1
#define RM_RTDIR_SHOW_VIS 2
#define RM_RTDIR_SHOW_NOSHADOW 3
#define RM_RTDIR_SHOW_DLIGHTS 4
#define RM_RTDIR_SHOW_SKY ((int)MTL_RTSKY_SHOW_SKY)
#define RM_RTDIR_SHOW_SUN ((int)MTL_RTSKY_SHOW_SUN)
#define RM_RTDIR_SHOW_BOUNCE ((int)MTL_RTSKY_SHOW_BOUNCE)
int rm_rtdir_show(float v);

/* a dynamic light as the kernel reads it (rm_rtdir.metal's rm_rtdir_dlight, 48 bytes; TASK188 slice 3b) */
typedef struct
{
	float pos[4];       /* origin, intensity */
	float color[4];     /* the refdef's rgb; the radius of a ball of fire (TASK453), a laser's glow below 0 (TASK454), 0 for any other light */
	float end[4];       /* a laser's other end, 0; zero for any other light */
} rm_rtdir_dlight_t;

/*
 * One dynamic light in the kernel's form: 1 with *out written, 0 when
 * rm_dlight_ok refuses it (a value not finite or past its bound; the
 * renderer's checked copy, R_TakeDlights, has none such, so the engine
 * side's light i is RT3's and rm_rts_carried's light i too).
 */
int rm_rtdir_dlight(const float *origin, const float *color, float intensity, rm_rtdir_dlight_t *out);

/* a light as the kernel reads it (rm_rtdir.metal's rm_rtdir_light, 48 bytes) */
typedef struct
{
	float pos[4];       /* origin, intensity */
	float color[4];     /* the normalized _color, the style (0 to 255, as a float) */
	float spot[4];      /* a spotlight's unit direction, the cosine of its cone (MTL_RTDIR_NOSPOT for a point light) */
} rm_rtdir_light_t;

/* what rm_rtdir_pack left out */
typedef struct
{
	long kept;
	long dark;          /* intensity at most 0: lights nothing under the linear falloff */
	long untargeted;    /* a spotlight whose target is missing: qrad3 leaves its normal at zero, so it lights nothing */
	long over;          /* past cap */
	long clamped;       /* kept, with the intensity held to RM_RTDIR_MAX_INTENSITY */
} rm_rtdir_pack_t;

/*
 * The intensity a light is packed with, at most. qrad3 bounds no light
 * value (rm_rtlights.c takes any finite one, as CreateDirectLights does),
 * and its falloff is linear, (intensity - dist): a light reaches as far
 * as its intensity. The +-4096 units on each axis are the stock tools'
 * and the network's bound (the protocol's coordinate, MSG_WriteCoord in
 * src/common/movemsg.c, a short of 1/8 units), not the BSP's: neither the
 * BSP loader nor collision.c holds a vertex to it. Within it no two points
 * are farther apart than 8192 x sqrt(3), about 14189, so a light of 16384
 * reaches every point of such a map already. Above 16384 a light is
 * dimmer than qrad3's wherever it reaches, (16384 - dist) against
 * (intensity - dist), not only shorter-reaching; holding it here keeps
 * the sum of RM_RTL_MAX_LIGHTS lights finite.
 * qrad3's default is 300 (RM_RTL_DEFAULT_LIGHT).
 */
#define RM_RTDIR_MAX_INTENSITY 16384.0f

/*
 * The lights of l in the kernel's form, at most cap of them, in l's
 * order: a point light's spot[3] is MTL_RTDIR_NOSPOT, a spotlight's is
 * cos(cone) (degrees) and its direction is l's; the intensity at most
 * RM_RTDIR_MAX_INTENSITY. A light of intensity at most 0 or not finite,
 * and a spotlight with a missing target, are left out (counted in *why,
 * which may be NULL). Returns the number kept.
 */
long rm_rtdir_pack(const rm_rtl_lights_t *l, rm_rtdir_light_t *out, long cap, rm_rtdir_pack_t *why);

/* ---- the lights by world cell (TASK414) ------------------------------------------------- */

#define RM_RTDIR_GRID_CELL 64.0       /* a cell's edge in units, doubled until the grid is within the bounds below */
#define RM_RTDIR_GRID_AXIS 256u       /* cells along one axis, at most */
#define RM_RTDIR_GRID_CELLS 1048576UL /* cells in all, at most */
#define RM_RTDIR_GRID_REFS 4194304UL  /* lights listed over all cells, at most */
#define RM_RTDIR_GRID_BOUND 8192.0    /* the grid lies within this far of the origin on each axis; a point outside it reads every light */

/*
 * The n lights of l by world cell, in mtl_rtdir_math.h's layout: a cell
 * lists, ascending, every light the kernel's test (mtl_rtdir_reach) can
 * pass at a point that mtl_rtdir_grid_cell puts in it, and the cell after
 * the last lists all n, so the kernel that walks a point's cell meets the
 * lights that reach the point in the order of the whole buffer. A light's
 * reach is its intensity (an emissive face's the square root of it) with a
 * margin for the kernel's float arithmetic. Returns the words, malloc'ed,
 * their count in *words; NULL without memory. n 0 is one empty cell.
 */
unsigned *rm_rtdir_grid_build(const rm_rtdir_light_t *l, long n, unsigned long *words);

/* the cells the last rm_rtdir_grid_build tried against a light, over its passes: the bound of its work, for the host test */
extern unsigned long rm_rtdir_grid_tested;

/* ---- the emissive faces as area lights (TASK188 slice 2) ------------------------------- */

/*
 * The emissive faces packed at most (qrad3 has no cap), after the map's
 * lights in the buffer; past it an emitter is counted, not kept. The
 * buffer holds at most RM_RTDIR_MAX_UPLOAD records.
 */
#define RM_RTDIR_MAX_EMITTERS 2048
#define RM_RTDIR_MAX_UPLOAD (RM_RTL_MAX_LIGHTS + RM_RTDIR_MAX_EMITTERS)

/*
 * An emissive face's intensity, at most: its range is
 * sqrt(intensity / MTL_RTDIR_EMIT_CUT), so 16384^2 reaches as far as the
 * strongest point light (RM_RTDIR_MAX_INTENSITY) and the sum stays finite.
 */
#define RM_RTDIR_MAX_EMIT_INTENSITY (16384.0f * 16384.0f)

/* qrad3's: a surface light's intensity is its patch's light times its area times this (direct_scale, -direct) */
#define RM_RTDIR_DIRECT_SCALE 0.4f

/* qrad3's: a patch whose light is below this in every channel sends no direct light (DIRECT_LIGHT) */
#define RM_RTDIR_DIRECT_LIGHT 3.0f

/* qrad3's: a patch's light sits a unit in front of its face (MakePatchForFace) */
#define RM_RTDIR_EMIT_OFFSET 1.0f

/*
 * The emitted colour, the choice TASK187 left open (docs/runbook/TASK188.md).
 * 1: qrad3's reflectivity (CalcTextureReflectivity), the texel mean,
 * doubled when its largest channel is under 0.5; 0: TASK187's raw texel
 * mean. An unread texture reads RM_RTDIR_EMIT_UNREAD: qrad3's 0 (it lights
 * nothing); TASK187's grey is RM_RTL_UNREAD_GREY.
 */
#define RM_RTDIR_EMIT_QRAD3_COLOUR 1
#define RM_RTDIR_EMIT_UNREAD 0.0f

/* the most points of a face's polygon read; a face with more is counted shapeless */
#define RM_RTDIR_EMIT_MAXPTS 64

/*
 * The reflectivity of an emitter's texture (RM_RTDIR_EMIT_QRAD3_COLOUR):
 * mean (0 to 1 a channel, rm_rtl_tex_t's) when read is not 0, else
 * RM_RTDIR_EMIT_UNREAD in each channel. A value that is not finite or
 * below 0 reads 0.
 */
void rm_rtdir_reflectivity(const float *mean, int read, float *out);

/*
 * qrad3's patch light of an emissive face (BaseLightForFace's refl x value,
 * times the normalized reflectivity, MakePatchForFace) in rgb, in the
 * lightmap's units: value x refl x refl / max(refl). Returns 1 when it is
 * at least RM_RTDIR_DIRECT_LIGHT in some channel (qrad3's DIRECT_LIGHT,
 * which both the face's direct light and its own full-bright light take),
 * else 0. A value that is not finite or below 0 reads 0.
 */
int rm_rtdir_patch_light(int value, const float *refl, float *rgb);

/* an emissive face's polygon, as the engine side reads it from the world */
typedef struct
{
	const float *pts;   /* the first point's x, y, z; stride floats from one point to the next */
	int stride;
	int n;              /* its points */
	float normal[3];    /* the face's plane normal, flipped for SURF_PLANEBACK */
} rm_rtdir_face_t;

/* why rm_rtdir_emitter kept a face or not */
enum
{
	RM_RTDIR_EMIT_KEPT = 0,
	RM_RTDIR_EMIT_SHAPELESS,    /* fewer than 3 or more than RM_RTDIR_EMIT_MAXPTS points, no area, a bad normal or a value not finite */
	RM_RTDIR_EMIT_DIM           /* below RM_RTDIR_DIRECT_LIGHT in every channel: qrad3 sends no direct light */
};

/*
 * One emissive face as an area light, qrad3's emit_surface of its patch
 * (CreateDirectLights), the face taken whole as one patch: the patch's
 * light is value x refl x refl / max(refl) (BaseLightForFace, then times
 * the normalized reflectivity), its colour that light normalized, its
 * intensity the light's largest channel times the polygon's area times
 * RM_RTDIR_DIRECT_SCALE, at most RM_RTDIR_MAX_EMIT_INTENSITY (*clamped set
 * to 1 then), at the points' mean (WindingCenter) plus
 * RM_RTDIR_EMIT_OFFSET along the normal; style 0 (qrad3's surface lights
 * have no style); spot the normal and MTL_RTDIR_EMITTER. Returns
 * RM_RTDIR_EMIT_KEPT with *out written, else why it was left out.
 */
int rm_rtdir_emitter(const rm_rtdir_face_t *f, int value, const float *refl, rm_rtdir_light_t *out, int *clamped);

/* what rm_rtdir_pack_emitters left out */
typedef struct
{
	long kept;
	long bmodel;        /* not a world face: qrad3 lets only the world's faces emit (MakePatchForFace) */
	long shapeless;     /* RM_RTDIR_EMIT_SHAPELESS */
	long dim;           /* RM_RTDIR_EMIT_DIM, an unread texture's among them */
	long unread;        /* kept or not, the emitters whose texture was not read (or past the texture cap) */
	long over;          /* past cap */
	long clamped;       /* kept, with the intensity held to RM_RTDIR_MAX_EMIT_INTENSITY */
} rm_rtdir_emitpack_t;

/* the polygon of face index face of the faces lump: 1 with *out written, 0 when it is not a world face */
typedef int (*rm_rtdir_face_fn)(void *ctx, long face, rm_rtdir_face_t *out);

/*
 * The emissive faces of e in the kernel's form (rm_rtdir_emitter), in e's
 * order, at most cap of them; face gives each one's polygon. Each one's
 * reflectivity is its texture's (rm_rtdir_reflectivity; a texture past
 * the cap is unread). Counted in *why, which may be NULL. Returns the
 * number kept.
 */
long rm_rtdir_pack_emitters(const rm_rtl_emitters_t *e, rm_rtdir_face_fn face, void *ctx, rm_rtdir_light_t *out,
		long cap, rm_rtdir_emitpack_t *why);

/*
 * TASK188 slice 3b: an emissive face drawn at its own light. qrad3 adds a
 * face's patch light to its own lightmap ("the texture itself should still
 * be full bright", BuildFacelights); under RT-primary the kernel adds it to
 * the traced light of a pixel on that face, from this per-triangle table:
 * out[t] the triangle's word (mtl_rtdir_self_pack of
 * rm_rtdir_patch_light), 0 for a triangle of no emissive face. The
 * triangles are the map's index buffer's (rm_rt_materials' walk: surface
 * record s, which is face s, covers its num_indices / 3 triangles from
 * first_index / 3), ntris of them, out zeroed first. A face of e is marked
 * when face says it is a world face and its patch light reaches
 * RM_RTDIR_DIRECT_LIGHT; a record outside the buffer marks nothing.
 * Returns the faces marked, or -1 for no table (out NULL or ntris 0).
 */
long rm_rtdir_self_table(const rm_rtl_emitters_t *e, rm_rtdir_face_fn face, void *ctx, const rm_surfrec_t *recs,
		long nrecs, unsigned *out, unsigned long ntris);

/* the emitters' line of the map, once uploaded: 1 when it fits in len; 0 with buf empty otherwise */
int rm_rtdir_emit_format(const char *map, const rm_rtdir_emitpack_t *p, char *buf, size_t len);

/*
 * The per-frame style table: style s's rgb (refdef lightstyles, 0 to
 * RM_RTL_STYLES - 1) times modulate (r_modulate, as the lightmap takes
 * it), in out[3 * s]. styles may be NULL (every style 1). n is the number
 * of styles given; the rest read 1. A value that is not finite reads 0.
 */
void rm_rtdir_styles(const float (*styles)[3], int n, float modulate, float *out);

/*
 * The exposure fit's ratio: the lightmap's sum to the traced light's sum
 * over the same samples (TASK188 slice 3c: a map's luxels,
 * rm_rtdir_fit_map), so the traced map's mean light is the stock map's;
 * clamped to RM_RTDIR_FIT_MIN to RM_RTDIR_FIT_MAX. prev when there is no
 * sample or the traced sum is 0 (no light reaches a sample).
 */
float rm_rtdir_fit(unsigned long lm_sum, unsigned long raw_sum, unsigned long samples, float prev);

/*
 * The exposure a frame uses: r_rt_direct_exposure when above 0 (at most
 * RM_RTDIR_EXPOSURE_MAX), else fit. *fixed set to 1 for the cvar's.
 */
float rm_rtdir_exposure(float cvar, float fit, int *fixed);

/* the view of the kernel (rm_rtdir.metal's rm_rtdir_view, 192 bytes) */
typedef struct
{
	float inv[16];      /* GL clip coordinates to world, as rm_rts_view */
	float vp[4];        /* the view's viewport at the render size */
	float eye[4];       /* the view's origin */
	float bias_k;       /* mtl_rtao_bias's k */
	float exposure;     /* r_rt_direct_exposure's, else the map's fit (rm_rtdir_fit_map) */
	unsigned nlights;   /* the lights in the buffer */
	unsigned show;      /* rm_rtdir_show */
	unsigned ndlights;  /* the frame's dynamic lights (the back end's, rmb_rtdir_set_dlights), 0 from rm_rtdir_view */
	unsigned nself;     /* the per-triangle table's entries (the back end's, rmb_rtdir_set_self), 0 from rm_rtdir_view */
	unsigned frame;     /* TASK189: the sky ray's noise frame (rm_rtao_frame of r_rt_direct_seed), 0 from rm_rtdir_view */
	unsigned nbrec;     /* slice 2: the bounce records' entries (the back end's, rmb_rtdir_set_bounce), 0 from rm_rtdir_view */
	float sun_dir[4];   /* TASK189: the unit direction toward the sun; the tangent of half its width (rm_rtdir_view_soft); 0 from rm_rtdir_view */
	float sun[4];       /* TASK189: sky_color x r_rt_sunscale a channel; 0 from rm_rtdir_view (no sun ray); the light's limit, the back end's (HD6) */
	float sky[4];       /* TASK189: the sky's mean colour x r_rt_direct_sky a channel, 0; 0 from rm_rtdir_view (no sky ray) */
	float bounce[4];    /* slice 2: r_rt_direct_bounce (rm_rtdir_bounce_scale), 0 from rm_rtdir_view (no bounce ray); TASK433: the exposure the light is shown at, 0 where it is exposure, and what a stored or fixed level is traced at, 0 for 1 (rm_rtdir_view_head); 0 */
} rm_rtdir_view_t;

/*
 * The view of a G-buffer view, as rm_rtsun_view: 0 when the product
 * cannot be inverted or znear is not above 0.
 */
int rm_rtdir_view(const float *proj, const float *world, const rm_viewport_t *vp, const float *eye, float znear,
		float exposure, unsigned nlights, unsigned show, rm_rtdir_view_t *out);

/* TASK189: r_rt_direct_sky as the pass takes it: 0 to MTL_RTSKY_SCALE_MAX, 0 for a value that is not finite */
float rm_rtdir_sky_scale(float v);

/*
 * TASK189: the sky light and the sun of RT-primary's light model into a
 * view made by rm_rtdir_view. sky the sky's mean colour (rm_rtl_sky_mean,
 * NULL when the map has no sky image: no sky ray) times sky_scale
 * (rm_rtdir_sky_scale's); sun_dir the unit direction toward the sun
 * (rm_rtsun_dir of TASK56's angles) and sun its colour, sky_color times
 * r_rt_sunscale (rm_rtsun_sky_color, rm_rtsun_scale), as RT2's view takes
 * them (NULL: no sun ray); frame the sky ray's noise frame (rm_rtao_frame).
 * A channel that is not finite or below 0 reads 0, and so does a
 * direction that is not finite.
 */
void rm_rtdir_view_open(rm_rtdir_view_t *v, const float *sky, float sky_scale, const float *sun_dir, const float *sun,
		unsigned frame);

/*
 * TASK447: the sun's width across in degrees (r_rt_sun_soft) into a view
 * after rm_rtdir_view_open, which sets it to 0: at most
 * MTL_RTDIR_SUN_WIDTH_MAX, and 0, one ray as before, for a value that is
 * not above 0 or not finite.
 */
void rm_rtdir_view_soft(rm_rtdir_view_t *v, float degrees);

/* TASK189 slice 2: the bounce's scale (rm_rtdir_bounce_scale of r_rt_direct_bounce) into a view made by rm_rtdir_view */
void rm_rtdir_view_bounce(rm_rtdir_view_t *v, float scale);

/*
 * TASK433: the whole light of a view made by rm_rtdir_view, rm_rtdir_view_open
 * and rm_rtdir_view_bounce times k (above 0, at most MTL_RTEXP_HEAD): the
 * exposure, the sky's and the sun's colours and the bounce's scale. At
 * exactly 1, or for no such k, the view is left as it is, bit for bit.
 */
void rm_rtdir_view_adapt(rm_rtdir_view_t *v, float k);

/*
 * TASK433: a view whose light is shown at brightness k (1 for a k outside
 * the limits) and traced with MTL_RTEXP_HEAD of head room: rm_rtdir_view_adapt
 * by k / MTL_RTEXP_HEAD, which it returns, and in bounce[1] the exposure the
 * light is shown at. TASK419's rule of what the picture cannot show goes by
 * that one: by the traced exposure it would leave out 16 times as much.
 * In bounce[2] the returned factor again, for the light that the kernel
 * takes from elsewhere than this view: the mirror's lightmap and its cap.
 */
float rm_rtdir_view_head(rm_rtdir_view_t *v, float k);

/*
 * TASK433: the live returned light's parameters for a view with the bounce
 * scale bounce (rm_rtdir_bounce_scale's) whose light is traced at k times
 * its size, from r_rt_live_scale, r_rt_live_lightmap, r_rt_live_rays and r_rt_live_smooth,
 * each held to its range. 0, out untouched, when show traces no bounce or
 * nothing would be added.
 */
int rm_rtdir_live(unsigned show, float bounce, float k, float scale, float lightmap, float rays, float smooth, mtl_rtlive_t *out);

/*
 * TASK433: a moving light of the frame as r_rt_live gives it out: its
 * reach times reach (1 to MTL_RTLIVE_REACH_MAX) for one as large as an
 * explosion's and less for a smaller one (a rocket's), its colour times strength
 * (0 to MTL_RTLIVE_SCALE_MAX), and a red to yellow one (an explosion's, a
 * muzzle flash's) turned toward orange. A light of any other colour, or of
 * a negative one, keeps its hue.
 */
void rm_rtdir_live_dlight(rm_rtdir_dlight_t *d, float reach, float strength);

/*
 * TASK453: the same for an explosion's light, told by its strength and
 * colour (mtl_rtfire_age): 1 with d made the ball of fire of its age at the
 * view's time, and in lift the way from the explosion to the ball's middle,
 * which the caller adds as far as there is room. 0, d and lift untouched,
 * for any other light, which is rm_rtdir_live_dlight's.
 */
int rm_rtdir_live_fire(rm_rtdir_dlight_t *d, float reach, float strength, float time, float *lift);

/*
 * TASK454: a beam of the refdef from from to to, width units wide and of
 * colour index (gl1 draws it with d_8to24table, pal here), as a moving
 * light of r_rt_live. The client takes one of four colours for each
 * picture, so the light has the mean of the four, with its strongest
 * channel at strength. 0, out untouched, for a beam without a length (a
 * welding spark) or with a place that is none.
 */
int rm_rtdir_live_beam(const float *from, const float *to, int width, const unsigned *pal, int index, float strength,
		rm_rtdir_dlight_t *out);

/*
 * TASK454: of the n beams, those nearest to the eye put behind the k lights
 * of d, up to max in all: no light gives its place to a beam. The lights
 * in d now; the order of beams is not kept.
 */
int rm_rtdir_live_beams(rm_rtdir_dlight_t *d, int k, int max, rm_rtdir_dlight_t *beams, int n, const float *eye);

/* TASK453: whether an entity of these flags is an explosion's model (cl_tempentities.c: fullbright and without a shadow) */
int rm_rtdir_fire_model(int flags);

/*
 * TASK433: the sun's colour (r_rt_sunscale's, sun[3]) as r_rt_live gives it
 * out: strength (0 to MTL_RTLIVE_SCALE_MAX) in its strongest channel, in a
 * hue half the sky's and half a warm white. Untouched where the map has no
 * sun, or for a strength not above 0.
 */
void rm_rtdir_live_sun(float *sun, float strength);

/* TASK189 slice 2: r_rt_direct_bounce as the pass takes it: 0 to MTL_RTSKY_BOUNCE_MAX, 0 for a value that is not finite */
float rm_rtdir_bounce_scale(float v);

/*
 * Slice 2: the per-triangle bounce records of the world's index buffer
 * (mtl_rtsky_brec_pack), ntris of them into out, as rm_rtdir_self_table
 * walks the records (surface record s covers its num_indices / 3
 * triangles from first_index / 3). Record s's face has albedo albedo[s]
 * (0 to 1 a channel, its texture's mean; a value not finite or below 0
 * reads 0, above 1 reads 1) and its lightmap slice lm_slice, unless its
 * texture is the sky, warped or translucent (RM_TEX_SKY, RM_TEX_WARP,
 * RM_TEX_TRANS33, RM_TEX_TRANS66: the stock draw gives them no lightmap)
 * or the slice is outside 0 to MTL_RTSKY_NOLM - 1: then MTL_RTSKY_NOLM.
 * A triangle of no record, or of a record outside the buffer, is 0 with
 * slice MTL_RTSKY_NOLM. Returns the triangles given a lightmap, or -1 for
 * no table (out NULL or ntris 0).
 */
long rm_rtdir_bounce_table(const rm_surfrec_t *recs, long nrecs, const float (*albedo)[3], unsigned *out,
		unsigned long ntris);

/*
 * FIX197: 1 when what RM_RTDir_Lights uploaded is still the current
 * world's, so it returns early: the world it was built for (last, its
 * model name last_name and its lightmap array's texture id last_lmtex,
 * rm_world_t.lmtex) is the world, the name and the array of now. A new
 * world, a new name or a new array is 0: the lights, the emissive faces
 * and the bounce records are built again. A world freed and made again
 * at the same address on a same-name reload (flushmap 1) has a new
 * array, so the bounce never keeps a freed id; one whose new array took
 * the old id back names a live array, the current world's. Two arrays of
 * 0 (none made) are the same; an array gone to 0 is a new one. A NULL
 * name is never current.
 */
int rm_rtdir_lights_current(const void *last, const char *last_name, int last_lmtex, const void *world, const char *name,
		int lmtex);

/* One frame's direct-light pass, for the r_rt_stats 2 line (counted on the GPU, read once the frame completed). */
typedef struct
{
	unsigned long frame;
	unsigned long pixels;       /* pixels the kernel ran on */
	unsigned long world;        /* lightmapped world pixels with a depth and a normal */
	unsigned long long inrange; /* lights in range and facing, summed over those pixels (64-bit on the GPU too) */
	unsigned long long rays;    /* shadow rays traced: one each candidate a pixel tries (0 under r_rt_direct_show 3) */
	unsigned long long lit;     /* rays that reached their light */
	unsigned long capped;       /* pixels past the bound (mtl_rtdir_capped): the walk went to its end, fewer lights seen than the cap, more in range */
	unsigned long fit_lm;       /* the fit's sums and samples (rm_rtdir_fit) */
	unsigned long fit_raw;
	unsigned long fit_n;
	unsigned long sky_rays;     /* TASK189: the sky rays traced (one a world pixel at most, MTL_RTSKY_RAYS) */
	unsigned long sky_hits;     /* the ones that reached the sky */
	unsigned long sun_rays;     /* the sun rays traced (one a world pixel facing the sun, MTL_RTSKY_SUN_RAYS where it has a width) */
	unsigned long sun_lit;      /* the ones that reached the sky toward the sun */
	unsigned long bounce_rays;  /* slice 2: the bounce rays traced (one a world pixel at most, MTL_RTSKY_BOUNCE_RAYS) */
	unsigned long bounce_hits;  /* the ones that read a lightmap at their hit */
	float exposure;             /* the exposure the frame used */
	double ms;                  /* the pass's GPU time; below 0 when not measured */
	int accumulated;            /* TASK190 slice 1: the frame's light was accumulated (rm_rtp_temporal ran) */
	double tms;                 /* the accumulation's GPU time, its own encoder's; below 0 when not measured or not run */

	/*
	 * TASK246 slice 2: RT7's rejections in rm_rtp_temporal, counted only
	 * under r_rt_stats 2 on a frame that accumulated (rmb_rtt_count_on): the
	 * world pixels whose history mtl_rtp_reject threw away, of the world
	 * pixels (world above, the pixels the accumulation judges).
	 */
	int counted;
	unsigned long rejected;
} rm_rtdir_stats_t;

/*
 * TASK188 slice 3c: the exposure fit at map load, from a sample of
 * luxels (docs/plans/presentation-modes.md section 4.1). A sample is a
 * point on a world face, its unit normal, and the face's lightmap there:
 * its maps summed with every style at 1, as qrad3 baked them, in the
 * lightmap's bytes. It enters the fit only when that lightmap is neither
 * near black (its brightest channel under RM_RTDIR_FIT_DARK) nor clipped
 * (a channel of the summed maps at RM_RTDIR_FIT_CLIP or more, the sum the
 * stock renderer holds to 255 (R_BuildLightMap), so two styles of 130 count as clipped): a dark
 * room that a bright fixture's traced light reaches would pull the ratio
 * down and crush the map, and a clipped luxel holds less than its light. The map's
 * exposure is rm_rtdir_fit of the entered samples' sums (mtl_rtdir_q of
 * the lightmap and of the traced light, both over 255), from 1.
 */
#define RM_RTDIR_FIT_DARK 16.0f
#define RM_RTDIR_FIT_CLIP 255.0f

/* the samples a map's fit takes, at most; the faces it takes them from, about (every n-th face past this) */
#define RM_RTDIR_FIT_POINTS 8192
#define RM_RTDIR_FIT_FACES 1024

/* a sample's start is this far off its face along the normal; its ray stops a unit short of the light, as the kernel's */
#define RM_RTDIR_FIT_BIAS 1.0f

typedef struct
{
	float pos[3];
	float normal[3];    /* unit, toward the side the face is seen from */
	float lm[3];        /* the lightmap there, every style at 1, in bytes */
} rm_rtdir_fitpt_t;

/* 1 when nothing solid lies between a and b (a world line test) */
typedef int (*rm_rtdir_clear_fn)(void *ctx, const float *a, const float *b);

typedef struct
{
	unsigned long lm, raw;  /* the entered samples' sums (mtl_rtdir_q) */
	unsigned long n;        /* the samples entered */
	unsigned long dark;     /* left out: near black */
	unsigned long clipped;  /* left out: clipped */
	unsigned long rays;     /* the lines tested */
	unsigned long visits;   /* rm_rtdir_fit_tree's: the tree's nodes those lines visited */
	int over;               /* rm_rtdir_fit_tree's: past RM_RTDIR_FIT_VISITS, the exposure 1 */
	float exposure;
} rm_rtdir_mapfit_t;

/* 1 when a sample of lightmap lm (3 bytes' worth, every style at 1) enters the fit; 0 near black, clipped or not a number */
int rm_rtdir_fit_enters(const float *lm);

/*
 * The traced light at p (unit normal n), every style at 1, in the
 * lightmap's units, into out[3], on the host: the MTL_RTDIR_MAX_RAYS
 * strongest candidates traced strongest first, the first
 * MTL_RTDIR_MAX_TRACED that clear reaches summed, with clear as the shadow
 * ray. Two things are not the kernel's (rm_rtdir_direct, TASK419): the
 * last lights do not fade out here (mtl_rtdir_weight), so the exposure is
 * fitted to at most the kernel's limit more light than a pixel is written
 * with, and a light is kept by its contribution before its colour. No dynamic light (none at map load) and no
 * own light (a fixture's faces take no sample). Its rays added to *rays.
 */
void rm_rtdir_fit_light(const rm_rtdir_light_t *l, long n, const float *p, const float *nrm, rm_rtdir_clear_fn clear,
		void *ctx, float *out, unsigned long *rays);

/* the map's exposure over npts samples (rm_rtdir_fit_enters, rm_rtdir_fit_light); 1 with none entered; out may be NULL */
float rm_rtdir_fit_map(const rm_rtdir_light_t *l, long n, const rm_rtdir_fitpt_t *pts, long npts, rm_rtdir_clear_fn clear,
		void *ctx, rm_rtdir_mapfit_t *out);

/*
 * A face's lightmap at the luxel nearest the texture coordinates (s, t)
 * (its texturemins taken off, in luxels of 16 units), its nummaps maps of
 * smax by tmax luxels summed into out[3]: the luxel held to the face.
 */
void rm_rtdir_fit_luxel(const unsigned char *samples, int nummaps, int smax, int tmax, float s, float t, float *out);

/*
 * A sample's texture coordinates on its face, for rm_rtdir_fit_luxel:
 * pos on the texinfo's axes vecs (four floats each, the offset last),
 * less the face's texturemins, in luxels of 16 units, into st[2].
 */
void rm_rtdir_fit_st(const float *pos, const float vecs[2][4], const short *texturemins, float *st);

/* the texinfo flags (the engine's SURF_*) whose faces take no sample: a fixture, translucent, the sky, a warp */
#define RM_RTDIR_SURF_LIGHT 0x1
#define RM_RTDIR_SURF_SKY 0x4
#define RM_RTDIR_SURF_WARP 0x8
#define RM_RTDIR_SURF_TRANS33 0x10
#define RM_RTDIR_SURF_TRANS66 0x20

/* 1 when a face of texinfo flags (has_samples: a lightmap) takes samples: a lightmap, and none of those five flags */
int rm_rtdir_fit_face_ok(int flags, int has_samples);

/*
 * The fit's sample stride over the total candidate points of the faces
 * it walks: every k-th point is taken, k the least that keeps them at
 * cap or fewer (1 while total is at most cap), so a map past the cap is
 * sampled across its whole face list, not its first faces alone.
 */
long rm_rtdir_fit_every(long total, long cap);

/* the deepest the fit's line test walks a map's tree; past it a line counts as blocked */
#define RM_RTDIR_FIT_DEPTH 1024

/*
 * The node visits the fit's line tests make in one map, at most: past it
 * every line counts as blocked and the map's exposure is 1, so a crafted
 * tree cannot stall the map's first RT-primary frame (r_rt_stats prints
 * a map's count on its fit line).
 */
#define RM_RTDIR_FIT_VISITS (1UL << 26)

/* the engine's CONTENTS_SOLID: a leaf with it blocks the fit's line */
#define RM_RTDIR_CONTENTS_SOLID 1

/* one node of the caller's tree, as rm_rtdir_tree_t's read gives it */
typedef struct
{
	int leaf;           /* 1 for a leaf */
	int contents;       /* a leaf's contents (RM_RTDIR_CONTENTS_SOLID blocks) */
	float normal[3];    /* a node's plane: normal . p - dist is in front at 0 or more */
	float dist;
	const void *child[2]; /* a node's children: in front, behind */
} rm_rtdir_node_t;

typedef struct
{
	const void *root;
	void (*read)(const void *node, rm_rtdir_node_t *out);
	unsigned long visits;   /* the nodes visited so far */
	unsigned long cap;      /* RM_RTDIR_FIT_VISITS, or a test's */
	int over;               /* a line wanted more than cap: every line since reads blocked */
} rm_rtdir_tree_t;

/*
 * The fit's line test (an rm_rtdir_clear_fn, ctx an rm_rtdir_tree_t):
 * 1 when the segment a to b crosses no solid leaf of the tree, as
 * R_RecursiveLightPoint walks it (a point at 0 is in front; a segment
 * crossing a plane is split there, each half walked down its side). 0
 * past RM_RTDIR_FIT_DEPTH, for a missing child, and past the visit cap.
 */
int rm_rtdir_tree_clear(void *ctx, const float *a, const float *b);

/* rm_rtdir_fit_map with rm_rtdir_tree_clear over tree; 1 (and out->over set) when the walk passed its visit cap */
float rm_rtdir_fit_tree(const rm_rtdir_light_t *l, long n, const rm_rtdir_fitpt_t *pts, long npts, rm_rtdir_tree_t *tree,
		rm_rtdir_mapfit_t *out);

/* the r_rt_stats 2 line of a frame's pass, without a newline: 1 when it fits in len; 0 with buf empty otherwise */
int rm_rtdir_stats_format(const rm_rtdir_stats_t *s, int nlights, int fixed, char *buf, size_t len);

/*
 * TASK189: the r_rt_stats 2 line of a frame's sky light and sun, without
 * a newline: 1 when it fits in len; 0 with buf empty otherwise
 */
int rm_rtdir_open_format(const rm_rtdir_stats_t *s, char *buf, size_t len);

/*
 * TASK190 slice 1: the r_rt_stats 2 line of a frame that accumulated, the
 * accumulation's own GPU time ("-" when not measured), without a newline;
 * TASK246 slice 2: when counted, it ends with ", rejected N of W (S %)",
 * W the world pixels, S the share to three places (none when W is 0). 1
 * when it fits in len; 0 with buf empty otherwise.
 */
int rm_rtdir_temporal_format(const rm_rtdir_stats_t *s, char *buf, size_t len);

/* the map's line, once the lights are uploaded: 1 when it fits in len; 0 with buf empty otherwise */
int rm_rtdir_map_format(const char *map, const rm_rtdir_pack_t *p, char *buf, size_t len);

/* ---- rmb_rtdir.m: the Metal back end --------------------------------------------------- */

/* the kernel's and the development view's pipelines: 1, or 0 with err set; counted as RM_OBJ_RT */
int rmb_rtdir_open(char *err, size_t errlen);

/* releases the pipelines, the outputs, the lights and the counters */
void rmb_rtdir_close(void);

/* the map's lights (copied into a buffer the frames read); 1, or 0 when it cannot be made (n 0 keeps none) */
int rmb_rtdir_set_lights(const rm_rtdir_light_t *l, long n);

/*
 * TASK455: of the lights, the first n are the room's own (the map's), and the
 * light in the air and the live returned light read only those. All of them
 * until it is called, and again after rmb_rtdir_set_lights.
 */
void rmb_rtdir_set_room(unsigned long n);

/*
 * TASK450: how much the glass of a monitor mirrors in the views from here
 * on (r_rt_glass; mtl_rtdir_glass's strength), 0 for nothing: the trace then
 * is the one it was. bright is the brightness the room is shown at
 * (r_rt_adapt's, 1 without it), which the stock light's share on a model in
 * the glass takes; the rest has it from the view.
 */
void rmb_rtdir_set_glass(float strength, float bright);

/* TASK450: 1 once when the glass's pass was encoded for the view being drawn (the denoised scaler's inputs ask, rmb_gbuf.m) */
int rmb_rtdir_glass_ran(void);

/* TASK188 slice 3b: the map's per-triangle table (rm_rtdir_self_table); 1, or 0 when it cannot be made (n 0 keeps none) */
int rmb_rtdir_set_self(const unsigned *t, unsigned long n);

/*
 * TASK189 slice 2: the map's bounce records (rm_rtdir_bounce_table) and
 * its lightmap array's texture id (rm_world_t.lmtex, 0 for none); 1, or 0
 * when it cannot be made (n 0 keeps none: the kernel then reads none)
 */
int rmb_rtdir_set_bounce(const unsigned *t, unsigned long n, int lmtex);

/* TASK188 slice 3b: the frame's dynamic lights (rm_rtdir_dlights), at most MTL_RTDIR_MAX_DLIGHTS; before rmb_rtdir_set_view */
void rmb_rtdir_set_dlights(const rm_rtdir_dlight_t *d, int n);

/* before the raster: the outputs at the render size; 1 when the view can trace */
int rmb_rtdir_prepare(unsigned long w, unsigned long h);

/* the view and the style table (3 x RM_RTL_STYLES floats) the next G-buffer view traces with; NULL turns it off */
void rmb_rtdir_set_view(const rm_rtdir_view_t *v, const float *styles);

/*
 * TASK190 slice 1 (PM8): the next traced view accumulates its light with t
 * (copied), at the render size w x h, through rm_rtp_temporal after the
 * trace; its pipeline and the histories (two of the light with its count,
 * RGBA16Float, two of the key, RG32Uint), and the light the resolve then
 * reads (rm_hdr_light_format), are made at the first such view, a failure latched.
 * NULL, or t's alpha 0, releases them and accumulates nothing: the trace's
 * light is the resolve's, bit for bit. 1 when the view accumulates.
 */
int rmb_rtdir_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h);

/*
 * TASK433: the live returned light of this view (rm_rtlive.metal) with the
 * parameters k, in the place of the world's bounce, or none for NULL. After
 * rmb_rtdir_set_view. 0 when it cannot be made: the view keeps its bounce.
 */
int rmb_rtdir_set_live(const mtl_rtlive_t *k, unsigned long w, unsigned long h);

/*
 * TASK433: while r_rt_adapt or r_rt_live is on, contrast above 0: the
 * view's light is traced with MTL_RTEXP_HEAD of head room and brought back
 * by rm_rtexp_tone after the accumulation. After rmb_rtdir_set_view. 0 when
 * it cannot be made; the view is then to be handed over without head room.
 */
int rmb_rtdir_set_tone(float contrast, unsigned long w, unsigned long h);

/*
 * TASK433: what the light in the air (TASK426) takes in the view's place,
 * so that it is the same in Ray traced as in Enhanced: the exposure and
 * the sun (three channels) that r_rt_adapt and r_rt_live did not change,
 * and bright, the view's brightness. After the last rmb_rtdir_set_view,
 * without which the air takes the view's own.
 */
void rmb_rtdir_set_plain(float exposure, const float *sun, float bright);

/*
 * TASK433: the mean log light of the views traced (rm_rtexp.metal), for
 * r_rt_adapt. After rmb_rtdir_set_view: k above 0 measures this view, whose
 * light is drawn at brightness k; else nothing is made or run, and the
 * measures not read yet are dropped, as rmb_rtdir_set_lights drops them. Returns 1
 * with the newest completed view's mean in *mean (mtl_rtexp_mean, k taken
 * out), 0 when none completed since the last call.
 */
int rmb_rtdir_meter(float k, float *mean);

/* the stats of the frames whose pass completed since the last call, at most cap, in slot order; their number */
int rmb_rtdir_stats(rm_rtdir_stats_t *s, int cap);

/* TASK426: the view just set is not traced: it is there for the air to read alone (rmb_rtdir_frame), to the next set_view */
void rmb_rtdir_lend(void);

/* TASK179: the effect table's backend rows (rm_rtfx.c): the trace, its light in io's place, and the view */
void rmb_rtdir_fx_trace(rmb_rtfx_io_t *io);
void rmb_rtdir_fx_show(rmb_rtfx_io_t *io);

#ifdef __OBJC__
#import <Metal/Metal.h>

/*
 * TASK191 slice 2: what the model pass (rmb_rtmodel.m) reads of the
 * frame's direct-light trace, read-only: the view as the trace bound it
 * (its nself and nbrec the trace's), the lightstyles, the dynamic lights,
 * the trace's visibility output, the map's buffers and the bounce's
 * lightmap array (or the empty one). Every object is the pass's own and
 * lives until rmb_rtdir_close; none is bound here.
 */
typedef struct
{
	rm_rtdir_view_t view;
	rm_rtdir_view_t plain;                      /* TASK433: the view as the air takes it (rmb_rtdir_set_plain) */
	float bright;                               /* and how bright the view is drawn, 1 where nothing follows */
	const float *styles;                        /* 3 x RM_RTL_STYLES */
	const rm_rtdir_dlight_t *dlights;           /* MTL_RTDIR_MAX_DLIGHTS, all of them bound */
	__unsafe_unretained id<MTLTexture> vis;     /* the trace's visibility (RGBA8Unorm) */
	__unsafe_unretained id<MTLTexture> atlas;   /* the bounce's lightmap array, or the empty array */
	__unsafe_unretained id<MTLBuffer> lights, grid, selftab, tile, brec;   /* selftab and brec nil when none was made */
	/*
	 * TASK191 slice 4: this view's accumulation, every texture nil when the
	 * view accumulated nothing: the history and key it read (in) and wrote
	 * (out), the light it wrote (acc, the resolve's), and the temporal view
	 * as it bound it (its reset taken).
	 */
	__unsafe_unretained id<MTLTexture> hist_in, key_in, hist_out, key_out, acc;
	rm_rtt_view_t tview;
} rmb_rtdir_frame_t;

/*
 * TASK433: the air's light as the frame kept it and the strength it is
 * drawn with, for the next frame's measure; nil for none. Kept for one
 * trace, and only while the view is measured.
 */
void rmb_rtdir_set_air(id<MTLTexture> air, float strength);

/* 1 with f filled when this frame's trace was encoded (rmb_rtdir_fx_trace), until the show, or its view was lent; else 0 */
int rmb_rtdir_frame(rmb_rtdir_frame_t *f);
#endif

#endif /* RM_RTDIR_H */
