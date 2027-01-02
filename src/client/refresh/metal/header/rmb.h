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
 * The back end of ref_metal in C: the only door to Metal
 * (docs/plans/ref-metal-native.md, sections 2 and 3). The rmb_*
 * functions are implemented in Objective-C (rmb_device.m, rmb_encode.m);
 * the rm_* functions below them are plain C with neither SDL nor Metal
 * (rm_pure.c) and are host-tested by tests/metal/rm_host_test.c. No
 * Objective-C type and no system header beyond the C library appears
 * here.
 *
 * =======================================================================
 */

#ifndef RM_RMB_H
#define RM_RMB_H

#include <stddef.h>

#include "../common/mtl_ring.h"
#include "../common/rm_safe_area.h"

/* ---- capabilities ----------------------------------------------------------- */

/* The bit of Apple GPU family n (1 to 11) in rmb_caps_t.families. */
#define RMB_FAMILY_BIT(n) (1u << ((n) - 1))
#define RMB_FAMILY_FIRST 1
#define RMB_FAMILY_LAST 11
/* ref_metal refuses a device below this family (Init fails). */
#define RMB_FAMILY_FLOOR 5

typedef struct
{
	char device[128];
	unsigned families;          /* RMB_FAMILY_BIT(n) for every apple n the device supports */
	int raytracing;             /* supportsRaytracing */
	int raytracing_render;      /* supportsRaytracingFromRender (macOS 14) */
} rmb_caps_t;

/* ---- the object ledger and the counters ------------------------------------- */

typedef enum
{
	RM_OBJ_DEVICE,
	RM_OBJ_QUEUE,
	RM_OBJ_VIEW,
	RM_OBJ_TEXTURE,
	RM_OBJ_BUFFER,
	RM_OBJ_STATE,       /* the shader library, pipeline states, depth-stencil states, samplers (N10) */
	RM_OBJ_RT,          /* ray tracing: acceleration structures, their buffers, the lerp pipeline (RT1, TASK53) */
	RM_OBJ_FX,          /* MetalFX: the scalers and their output targets (TASK111) */
	RM_OBJ_KINDS
} rm_obj_kind_t;

typedef struct
{
	unsigned long created[RM_OBJ_KINDS];
	unsigned long destroyed[RM_OBJ_KINDS];
	unsigned long unmatched;    /* destroys without a create: a bookkeeping bug */
	unsigned long unreleased;   /* released by ref_metal but still alive afterwards (weak check) */
} rm_ledger_t;

typedef struct
{
	unsigned long frames;       /* frames ended by rmb_frame_end */
	unsigned long no_drawable;  /* of those, frames without a drawable (not presented) */
	unsigned long skipped;      /* frames skipped: no frame slot within the wait */
	unsigned long failed;       /* command buffers that ended in error */
	unsigned long readbacks;    /* successful rmb_read calls */
	unsigned long noop_calls;   /* calls to entry points not implemented yet (front end) */
	unsigned long draws;        /* draws encoded */
	unsigned long uploads;      /* texture uploads blitted */
	unsigned long upload_skips; /* uploads refused by the size check or a failed allocation */
	unsigned long draw_skips;   /* draws refused: no texture, no pipeline, no ring space */
	unsigned long splits;       /* frame command buffers split for a rewritten texture (section 3) */
	unsigned long pipelines;    /* pipeline states built in InitContext */
	unsigned long late_pipelines;   /* pipeline states built after InitContext: must stay 0 */
	/* the surfaces of the last 3D view whose draw was refused, by class (front end; N4 and N5 counted the classes N6 draws) */
	unsigned long sky_skips, warp_skips, trans_skips, flow_skips;
	/* the dynamic lights of the last 3D view left out: a float not finite or past its bound (rm_dlight_ok, N8) */
	unsigned long dlight_skips;
	/* the particles of the last 3D view not drawn: a field out of its bound (rm_particle_ok) or past the ring (N9) */
	unsigned long particle_skips;
	/*
	 * the entities of the last 3D view not drawn, by class: sprites, beams
	 * and null models whose draw was refused (N8: a float that is not
	 * finite, a sprite frame count, a frame-ring region, a texture),
	 * translucent brush entities (no stock content has one; left out, see
	 * design section 22), and alias and brush entities whose draw was
	 * refused (N7)
	 */
	unsigned long sprite_skips, beam_skips, null_skips, bmodel_trans_skips, ent_skips;
	unsigned long presents;              /* presents handed to the present queue, display sync off (FIX51) */
	unsigned long present_drains_late;   /* waits for every present to be done that ended at their bound: must stay 0 (FIX69) */
	unsigned long present_held;          /* frames, display sync off, that found every present slot held (TASK161) */
} rmb_stats_t;

/* A buffer of this size holds every metal_stats line (rm_stats_format, rm_world_format, host-tested). */
#define RM_STATS_LINE 1024

/* ---- rm_pure.c: no SDL, no Metal --------------------------------------------- */

/* 1 when the families include RMB_FAMILY_FLOOR or a later one. */
int rm_caps_floor_ok(unsigned families);

/*
 * Writes the names of the families 5 to 11 the mask holds ("apple5
 * apple7"), or "none", NUL-terminated. Returns 1 when it fits in len,
 * 0 when it was truncated (or len is 0).
 */
int rm_caps_family_list(unsigned families, char *buf, size_t len);

/*
 * The list as the start-up report prints it (FIX251): the same names, and
 * when the list was cut short (a buffer too small for the families up to
 * RMB_FAMILY_LAST) its last three characters are "..." so that no line
 * passes a cut name for a whole one. Returns what rm_caps_family_list
 * returns; the caller says so when it is 0.
 */
int rm_caps_family_report(unsigned families, char *buf, size_t len);

/*
 * BGRA rows top down (Metal's texture origin), src_stride bytes apart,
 * to tightly packed RGB rows top down: what gl1's R_ScreenShot hands to
 * ri.Vid_WriteScreenshot after its row swap.
 */
void rm_bgra_to_rgb(const unsigned char *bgra, size_t src_stride, int w, int h, unsigned char *rgb);

void rm_ledger_create(rm_ledger_t *l, rm_obj_kind_t kind);
void rm_ledger_destroy(rm_ledger_t *l, rm_obj_kind_t kind);
unsigned long rm_ledger_live(const rm_ledger_t *l);

/* The objects of one kind still live (created less destroyed); 0 for a kind out of range. */
unsigned long rm_ledger_kind_live(const rm_ledger_t *l, rm_obj_kind_t kind);

/*
 * 1 when no object of any kind is live, none released is still alive and
 * no destroy went unmatched: a clean teardown (N10).
 */
int rm_ledger_clean(const rm_ledger_t *l);

/* The teardown line, without a newline. Returns 1 when it fits, 0 when truncated. */
int rm_ledger_format(const rm_ledger_t *l, char *buf, size_t len);

/* The metal_stats line, without a newline. Returns 1 when it fits, 0 when truncated. */
int rm_stats_format(const rmb_stats_t *s, const rm_ledger_t *l, char *buf, size_t len);

/*
 * The teardown's line on the presents apart (FIX69): how many there were,
 * and how many waits for all of them to be done ended at their bound (0
 * in a clean teardown). Without a newline; 1 when it fits, 0 when
 * truncated.
 */
int rm_presents_format(const rmb_stats_t *s, char *buf, size_t len);

typedef enum
{
	RM_LOAD_CLEAR,   /* cleared to the pass's clear colour */
	RM_LOAD_KEEP,    /* loaded: what the target holds */
	RM_LOAD_BLACK    /* cleared to black: the frame's first pass, or no pass has written the target yet */
} rm_load_t;

/*
 * The colour load of a pass: clear is 1 when the pass clears (r_clear at
 * the start of the frame), defined is 1 when a pass has written the
 * colour target since it was made, first is 1 for the frame's first
 * pass. A frame gl1 does not clear starts black, as the shim's does
 * (mgl_layer_pass: "so a frame is reproducible"), not on the last frame:
 * the world's cracks show what is under them (design section 19).
 */
rm_load_t rm_color_load(int clear, int defined, int first);

/*
 * 1 when rmb_frame_begin must (re)make the colour and depth targets for
 * a w by h frame: either is missing (a failed allocation is retried on
 * the next frame) or the colour target is cw by ch, another size.
 */
int rm_targets_rebuild(int have_color, int have_depth, int cw, int ch, int w, int h);

/*
 * The size of a frame (FIX45): the mode's, vid_w by vid_h, which is gl1's
 * viewport and what its R_ScreenShot reads, not the window's pixels, which
 * differ from it in fullscreen when the display has no mode of that size
 * (and are the drawable's size, rm_present_region). R_SetMode makes the
 * two equal on a HighDPI window, as gl1's does. 1 with *w and *h set when
 * both sides are positive and neither is above RMB_MAX_TEXTURE_SIDE; 0
 * with both 0 otherwise (no frame is drawn).
 */
int rm_frame_size(int vid_w, int vid_h, int *w, int *h);

/* What rmb_frame_begin holds from the frames before (rm_frame_remake). */
typedef struct
{
	int color, depth;   /* 1 when the colour and the depth-stencil target exist */
	int cw, ch;         /* the colour target's size */
	int zw, zh;         /* the depth-stencil target's size (FIX69) */
	int lw, lh;         /* the layer's drawableSize */
} rm_frame_held_t;

#define RM_REMAKE_COLOR 1u      /* the colour target is made again */
#define RM_REMAKE_DEPTH 2u      /* the depth-stencil target is made again */
#define RM_REMAKE_DRAWABLE 4u   /* the layer's drawableSize is set */

/*
 * What rmb_frame_begin makes again for a frame of w by h (rm_frame_size)
 * on a window of dw by dh pixels: both targets when either is missing or
 * the colour target is not of the frame's size (rm_targets_rebuild), the
 * depth target alone when only it is not (with display sync off the
 * colour target is a present slot's, made for the frame's size by
 * rmb_present_take, FIX69), the drawable's size when the window's
 * changed, and nothing else: the frame rings, the readback buffer, the
 * textures, the pipelines and the samplers are kept through a size
 * change. rmb_frame_begin follows this verdict alone; the colour target
 * it makes again is its own, never a present slot's.
 */
unsigned rm_frame_remake(const rm_frame_held_t *held, int w, int h, int dw, int dh);

/* rm_present_t and rm_inset_t, with the rule that fills them: common/rm_safe_area.h (FIX293, shared with the touch overlay) */

/*
 * The blit of a tw by th frame to a dw by dh drawable, at gl1's place: GL
 * draws a viewport of the frame's size from the bottom-left corner of the
 * window's framebuffer, so the frame's bottom row lands on the drawable's
 * bottom row (rows counted from the top, Metal's origin), left aligned,
 * and only the overlap is copied. Equal sizes copy the whole frame at 0 0.
 * 1 with *out set when the overlap is not empty, 0 with it zeroed.
 */
int rm_present_region(int tw, int th, int dw, int dh, rm_present_t *out);

/*
 * The same into the safe rectangle of the drawable (TASK147): the frame's
 * bottom-left corner on the rectangle's, which is the drawable less the
 * insets, and only the overlap with the rectangle copied. 0 with *out
 * zeroed when an inset is negative, is missing, or leaves no width or no
 * height. rm_present_region is this with no inset.
 */
int rm_present_region_in(int tw, int th, int dw, int dh, const rm_inset_t *in, rm_present_t *out);

/*
 * Whether the layer presents in step with the display: always where the
 * platform has no other way (iOS, TASK147: r_vsync has no effect there),
 * else as r_vsync (wanted) says. 1 or 0.
 */
int rm_display_sync(int always, int wanted);

/*
 * The insets in pixels of a drawable of pw by ph pixels from SDL's safe
 * rectangle (x, y, w, h in the window's points) and the pixel density
 * (pixels per point): each edge rounded to the nearest pixel and kept in
 * the drawable. 1 with *out set when the rectangle leaves some width and
 * some height, else 0 with *out all 0 (a bad density, size or rectangle:
 * the caller uses no inset).
 */
int rm_safe_insets(float x, float y, float w, float h, float density, int pw, int ph, rm_inset_t *out);

/* The two sizes of a window with a safe rectangle (rm_window_sizes). */
typedef struct
{
	int vw, vh;   /* viddef and the HUD, the safe rectangle */
	int lw, lh;   /* the layer's drawable: the window's whole pixels */
} rm_sizes_t;

/*
 * The sizes of a window of pw by ph pixels with the insets in of its safe
 * rectangle (TASK147): the view is the rectangle, the window less the
 * insets, and the layer's drawable is the whole window, so viddef lies
 * unscaled at the rectangle's place in it, put there by rm_frame_layout
 * or by the present (rm_present_region_in, with the same insets). 1 with *out set when the
 * insets are not negative and leave some width and some height; else 0
 * with both sizes the whole window (no inset), or all 0 when the window
 * has no size.
 */
int rm_window_sizes(int pw, int ph, const rm_inset_t *in, rm_sizes_t *out);

/* What a frame draws into and how it is presented (rm_frame_layout, TASK352). */
typedef struct
{
	int w, h;             /* the colour and depth targets */
	rm_inset_t place;     /* where viddef lies in the targets: the pixels around it */
	rm_inset_t present;   /* where the present puts the targets in the drawable */
} rm_layout_t;

/*
 * The layout of a frame of viddef vid_w by vid_h on a drawable of dw by dh
 * pixels whose safe rectangle's insets are in. With extend (iPhone and
 * iPad), when viddef is that rectangle, the targets are the whole drawable
 * and viddef lies at the rectangle's place in them. Else (no extend, no
 * inset, another viddef) the targets are viddef and the present puts them
 * into the rectangle. rm_frame_size's answer for the targets.
 */
int rm_frame_layout(int vid_w, int vid_h, int dw, int dh, const rm_inset_t *in, int extend, rm_layout_t *out);

/* ---- images, the 2D draws (rm_pure.c) ------------------------------------------- */

/*
 * The bytes of a w by h rgba8 upload. 1 with *bytes set when w and h are
 * positive, neither is above RMB_MAX_TEXTURE_SIDE and w * h * 4 fits in
 * cap (the staging ring, RMB_STAGING_BYTES), 0 otherwise: no upload of
 * that size is staged. The product is checked for overflow before it is
 * formed.
 */
int rm_upload_bytes(long w, long h, size_t cap, size_t *bytes);

/*
 * gl1's RDraw_StretchRaw, 8-bit frame (non-power-of-two path): each of
 * cols * rows palette indices becomes its rgba8 entry of palette (r_rawpalette,
 * gl1's byte order: r, g, b, 255 in memory), at the frame's own size, into
 * out, which holds out_len bytes. 0 and nothing written when cols or rows is
 * not positive or out cannot hold cols * rows * 4 bytes.
 */
int rm_raw8_to_rgba(const unsigned char *data, int cols, int rows, const unsigned *palette,
		unsigned char *out, size_t out_len);

/*
 * The triangles of a fan of n vertices (GL_TRIANGLE_FAN, the shim's order:
 * 0, i, i + 1 for i from 1 to n - 2) into idx, which holds cap entries.
 * Returns the number of indices, 0 when n < 3 or they do not fit.
 */
int rm_fan_indices(int n, unsigned short *idx, int cap);

/* What a 2D draw does with its texture (the shim's texture environments). */
typedef enum
{
	RM_TEXENV_REPLACE,
	RM_TEXENV_MODULATE,
	RM_TEXENV_UNTEXTURED,   /* the vertex colour only */
	RM_TEXENVS
} rm_texenv_t;

/*
 * The index of a 2D pipeline in the table InitContext builds: texture
 * environment, gl1's alpha test (GL_GREATER 0.666) on or off, blending
 * (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA) on or off. -1 when the texenv is
 * out of range.
 */
#define RM_PIPE_2D_COUNT (RM_TEXENVS * 2 * 2)
int rm_pipe_2d(rm_texenv_t env, int alpha_test, int blend);

/*
 * 1 when the 2D pipeline (an index rm_pipe_2d answers) samples a texture,
 * so a draw on it without one is refused; 0 for the untextured ones and
 * for an index outside the table.
 */
int rm_pipe_2d_textured(int pipe);

/*
 * The scale of a 2D picture's colour for r_2d_brightness v (TASK382): the
 * OpenGL 3.2 renderer has the picture times v and the gamma after it; here
 * the picture has its gamma already, so v gets the same. v is held to 0 to
 * RM_2D_BRIGHT_MAX; one that is not a number is 1. gamma is vid_gamma.
 */
#define RM_2D_BRIGHT_MAX 10.0f
float rm_2d_bright(float v, float gamma);

/*
 * gl_texturemode (gl1's names, R_TextureMode in gl1_image.c) to the
 * minifying filter (0 to 5: GL_NEAREST, GL_LINEAR, then the four mipmap
 * filters in GL's enum order) and the magnifying one (0 nearest, 1
 * linear). 0 for a name gl1 does not know (nothing written).
 */
int rm_texture_mode(const char *name, int *min, int *mag_linear);

/*
 * The directory part of path ("." for a bare name) into dir, which holds
 * len bytes. 1 when it fits; 0, with dir empty when len > 0, otherwise.
 */
int rm_dir_of(const char *path, char *dir, size_t len);

/* ---- the scrap, pics and characters (rm_pure.c) ---------------------------------- */

/* gl1's scrap: four atlases of 256 by 256 texels, the first two without filtering */
#define RM_SCRAP_WIDTH 256
#define RM_SCRAP_HEIGHT 256
#define RM_MAX_SCRAPS 4
#define RM_MAX_SCRAPS_NOLERP 2

/*
 * gl1's CommonAllocBlock: a w by h block (the border already added) in an
 * atlas whose column heights are allocated[aw]. 1 with *x, *y the block's
 * corner and the columns raised; 0 and nothing written when it does not fit
 * or is larger than the atlas (gl1 computes aw - w unsigned there; a width
 * above aw is refused here). The spots are gl1's: the rightmost column
 * start is aw - w - 1.
 */
int rm_scrap_alloc(int *allocated, int aw, int ah, int w, int h, int *x, int *y);

/*
 * Copies a w by h block of texels (rows tight) to (x, y) of an atlas of
 * aw by ah texels. 0 and nothing written when the block is not inside it.
 */
int rm_scrap_copy(unsigned *texels, int aw, int ah, int x, int y, int w, int h, const unsigned *pic);

/*
 * Whether Scrap_Update writes an atlas: 1 when it is dirty, whether its
 * texture tex exists or not (a failed upload freed it; the update makes it
 * again with id 0, so a transient failure heals on a later draw).
 */
int rm_scrap_needs_upload(int dirty, int tex);

/*
 * The texture of atlas n in tex[count], 0 for an index outside it. A scrap
 * image keeps its atlas index and looks its texture up at each draw, so
 * an id freed by a failed upload, and taken by another texture, is never
 * drawn for it.
 */
int rm_scrap_texture(const int *tex, int count, int n);

/*
 * gl1's Scrap_Update filter of atlas n: nearest for the first
 * RM_MAX_SCRAPS_NOLERP atlases and for all under r_2D_unfiltered
 * (unfiltered), filtered without mipmaps otherwise and for an index
 * outside the table.
 */
int rm_scrap_sampler(int n, int unfiltered);

/* One 2D quad: corners and the texture coordinates of the corners (up left, down right). */
typedef struct
{
	float x0, y0, x1, y1;
	float s0, t0, s1, t1;
} rm_quad_t;

/*
 * gl1's RDraw_CharScaled: the cell of character num of a 16 by 16 sheet
 * whose image holds the coordinates st (sl, tl, sh, th). 0 for a space
 * and for a character wholly above the screen (y <= -8): nothing drawn.
 */
int rm_char_quad(rm_quad_t *q, int x, int y, int num, float scale, const float *st);

/* gl1's RDraw_PicScaled, RDraw_StretchPic: a pic of w by h at (x, y), scaled by factor. */
void rm_pic_quad(rm_quad_t *q, int x, int y, int w, int h, float factor, const float *st);

/*
 * gl1's RDraw_TileClear: the tile at offset (x2, y2) of an iw by ih pic
 * repeated over the box (x, y, w, h), the last column and row clipped to
 * the box with the texture coordinates cut in proportion. 0 when iw or ih
 * is not positive or the offset is outside the box.
 */
int rm_tile_quad(rm_quad_t *q, int x, int y, int w, int h, int iw, int ih,
		long x2, long y2, const float *st);

/*
 * Whether add more quads fit in a batch of cap with count in it: 1, or 0
 * for a negative or zero add, a count outside 0..cap, or a sum above cap
 * (checked without forming an overflowing sum).
 */
int rm_batch_fits(long count, long add, long cap);

/*
 * The indices of n quads of 4 vertices each (gl1's R_Buffer2DQuad: 0 1 2,
 * 0 2 3 of each quad) into idx, which holds cap entries. The number of
 * indices, 0 when n < 1, they do not fit or a vertex index would pass 65535.
 */
int rm_quad_indices(int n, unsigned short *idx, int cap);

/* gl1's glColor4f(r, g, b, 1) of RDraw_PicScaledCol, which modulates the texel. */
void rm_tint_color(float *rgba, const float *rgb);

/* ---- the world: BSP bounds, retained buffers, view (rm_pure.c, N4) ---------------- */

/* q_shared.h's texinfo flags (SURF_*), which this header does not include; the host test holds them equal */
#define RM_TEX_SKY 0x4
#define RM_TEX_WARP 0x8
#define RM_TEX_TRANS33 0x10
#define RM_TEX_TRANS66 0x20
#define RM_TEX_FLOWING 0x40

/* The loader limits of files.h the retained buffers are sized by (the host test holds them equal). */
#define RM_MAX_MAP_FACES 65536        /* MAX_MAP_FACES: surfaces and surface records */
#define RM_MAX_MAP_SURFEDGES 256000   /* MAX_MAP_SURFEDGES: the vertices of all polygons together */
#define RM_MAX_MAP_LEAFS 65536        /* MAX_MAP_LEAFS: clusters */
#define RM_MAX_MAP_AREAS 256          /* MAX_MAP_AREAS */
#define RM_WORLD_MAX_VERTS RM_MAX_MAP_SURFEDGES
#define RM_WORLD_MAX_INDICES (3ul * RM_MAX_MAP_SURFEDGES)
/* The largest static buffer the back end makes (rmb_buffer_static). */
#define RMB_STATIC_MAX_BYTES (32u << 20)

/*
 * The material class of a surface for the record and for what N4 draws:
 * sky, then translucent, then warped (water), then flowing, as gl1's
 * world walk and texture chains decide them (R_RecursiveWorldNode,
 * R_DrawTextureChains); everything else is world.
 */
typedef enum
{
	RM_MAT_WORLD,
	RM_MAT_SKY,
	RM_MAT_TRANSLUCENT,
	RM_MAT_WATER,
	RM_MAT_FLOWING,
	RM_MATS
} rm_material_t;

rm_material_t rm_material(int texflags);

/*
 * One vertex of the retained world buffer: the float3 position at offset
 * 0 (what an acceleration structure reads, with this stride) and w = 1
 * after it, then the diffuse and the lightmap coordinates, then (TASK120)
 * the face's lightmap rectangle; one stride of 48 bytes (static asserts
 * in rm_pure.c, a runtime check in the host test). The rectangle is
 * left, top, right, bottom in luxels of the face's slice, all four 0 for a
 * vertex without a lightmap, and the fragment function of
 * metal_lightmap_filter 1 clamps its taps to it. (The flowing surfaces'
 * vertices copy the rectangle of the face whole; they stay bilinear
 * because the dynamic draw's uniforms have filter 0.) The w is stored,
 * not packed away, because the vertex function then reads one float4 as the shim's does, and only that gives the
 * shim's clip coordinates to the bit (design section 19).
 */
typedef struct
{
	float pos[4];
	float uv[2];
	float lmuv[2];
	float lmrect[4];
} rm_wvert_t;

#define RM_WVERT_STRIDE 48

/*
 * One record of the per-surface buffer (design section 9): the plane
 * normal, flipped for SURF_PLANEBACK; the material class; the texinfo
 * flags; the image (its slot in gltextures); the lightmap slice (-1 until
 * N5) and rectangle; the styles; the surface's range of the index buffer.
 */
typedef struct
{
	float normal[3];
	unsigned material;
	unsigned texflags;
	int image;
	int lm_slice;
	short lm_rect[4];
	unsigned char styles[4];
	unsigned first_index;
	unsigned num_indices;
} rm_surfrec_t;

/* The normal of a surface on plane normal pn: pn, or -pn with planeback. */
void rm_surf_normal(const float *pn, int planeback, float *out);

/* The counts of the three retained buffers while a map is built. */
typedef struct
{
	unsigned long surfs, verts, indices;
} rm_world_size_t;

/*
 * Adds one polygon of n vertices (a surface) to s: 1, or 0 and s unchanged
 * when n < 3 or a total would pass its limit (RM_MAX_MAP_FACES surfaces,
 * RM_WORLD_MAX_VERTS vertices, RM_WORLD_MAX_INDICES indices).
 */
int rm_world_add(rm_world_size_t *s, long n);

/*
 * The bytes of the vertex, index (uint32) and record buffers of s: 1, or 0
 * with all three 0 when a count passes its limit or a product would pass
 * cap (checked by division before it is formed, so it cannot overflow).
 */
int rm_world_bytes(const rm_world_size_t *s, size_t cap, size_t *vbytes, size_t *ibytes, size_t *sbytes);

/*
 * gl1's R_SetBufferIndices for GL_TRIANGLE_FAN on a polygon whose n
 * vertices start at base: base, base + i + 1, base + i + 2 for i from 0 to
 * n - 3, into idx, which holds cap entries. The number of indices; 0 and
 * nothing written when n < 3, they do not fit or a vertex index would
 * pass 32 bits.
 */
long rm_world_fan(unsigned long base, long n, unsigned *idx, unsigned long cap);

/*
 * A leaf's cluster and area: the cluster -1 or below numclusters when the
 * map has visibility (R_MarkLeaves indexes the PVS row by it), the area
 * inside the client's areabits (R_AreaVisible). The cluster half is a second
 * line of defence behind Mod_CheckLeafs, which runs first in rm_model.c;
 * without vis it accepts what Mod_CheckLeafs already refused, so the area
 * bound is the only part unique to this check.
 */
int rm_leaf_ok(long cluster, long area, long numclusters, int has_vis);

/*
 * A leaf's contents: anything but CONTENTS_NODE (-1), which files/models.c
 * (Mod_SetParent, Mod_PointInLeaf) and the draw take for a node, reading
 * the leaf's marksurface fields as children.
 */
int rm_leaf_contents_ok(long contents);

/*
 * What a model slot holds, from its name, its loaded flag and whether it
 * holds memory (a hunk or the world's buffers). A load sets the name first
 * and the flag only after every loader and check has returned; the shared
 * loaders drop to the console with a longjmp past Mod_ForName, which
 * leaves the name set and the flag clear. Only a loaded slot is handed
 * out; an unfinished one is freed completely before anything is loaded.
 */
typedef enum
{
	RM_SLOT_EMPTY,       /* no name, no flag, no memory: free for a load */
	RM_SLOT_UNFINISHED,  /* any other mix: a load that did not finish */
	RM_SLOT_LOADED       /* named and flagged */
} rm_slot_t;

rm_slot_t rm_slot_state(int named, int loaded, int holds);

/*
 * gl1's Mod_DecompressVis, bounded: the run-length row at in, which has
 * in_len bytes, into out (row bytes; out_cap at least row). A zero run is
 * cut at the end of the row. 0, with out all set (visible), when the
 * input ends first; 0 and nothing written when out_cap is below row.
 */
int rm_decompress_vis(const unsigned char *in, size_t in_len, size_t row, unsigned char *out, size_t out_cap);

/*
 * The per-map line of metal_stats: the map's name and the counts and bytes
 * of its three retained buffers, without a newline. 1 when it fits; 0,
 * with buf empty, when it does not or the counts pass their limits.
 */
int rm_world_format(const char *map, const rm_world_size_t *s, char *buf, size_t len);

/* A viewport of Metal (top-left origin) and its depth range. */
typedef struct
{
	double x, y, w, h, znear, zfar;
} rm_viewport_t;

/*
 * gl1's R_SetupGL viewport of the refdef rectangle (rx, ry, rw, rh) on a
 * vid_w by vid_h screen, as the shim's mgl_compute_raster gives it on a
 * target th pixels high: x, th - y2 - h, w, h, depth 0 to 1. viddef lies
 * place pixels inside the target, and a view that goes on past it
 * (rm_view_ext) is the whole target (TASK352).
 */
void rm_view_rect(int rx, int ry, int rw, int rh, int vid_w, int vid_h, const rm_inset_t *place, int rdflags,
		int th, rm_viewport_t *out);

/*
 * How far a view goes on past viddef (TASK352): by place, the pixels of the
 * target around viddef, on each side when the rectangle is the whole of
 * viddef and the view has a world; 0 on every side for any other view.
 */
void rm_view_ext(int rx, int ry, int rw, int rh, int vid_w, int vid_h, const rm_inset_t *place, int rdflags,
		rm_inset_t *ext);

/*
 * viddef's rectangle in a target of tw by th: the 2D layer's viewport and
 * scissor (TASK352). The whole target when the rectangle is empty or does not
 * fit it, as on a target left from a smaller window (FIX421).
 */
void rm_2d_rect(int tw, int th, const rm_inset_t *place, rm_viewport_t *out);

/*
 * The projection m of a view of w by h pixels, gone on by ext pixels on
 * each side: what m puts on a pixel of the view stays on that pixel of the
 * larger viewport. It is glFrustum with each side moved out in proportion,
 * made on the clip coordinates, so a mirrored weapon projection goes on to
 * the right side too. m is untouched when ext is 0 on every side.
 */
void rm_proj_extend(float *m, int w, int h, const rm_inset_t *ext);

/*
 * The four culling planes (left, right, bottom, top, the normals inwards)
 * of a view gone on by ext, from its projection times its world matrix and
 * its origin. 0 with the planes untouched when ext is 0 on every side.
 */
int rm_extend_planes(const float *mvp, const float *org, const rm_inset_t *ext, float normal[4][3], float *dist);

/*
 * gl1's R_SetupGL modelview through common/mtl_matrix.c, as the shim
 * builds it: the identity times the rotations by -90 about x, 90 about z,
 * -angles[2] about x, -angles[0] about y, -angles[1] about z, then the
 * translation by -org, each product taken on the right (m = m * r).
 */
void rm_view_matrix(float *m, const float *angles, const float *org);

/* gl1's R_PolyBlend modelview: the identity, -90 about x, 90 about z. */
void rm_blend_matrix(float *m);

/*
 * gl1's R_SetPerspective (glFrustum on the identity): fovy in degrees, the
 * refdef's width and height, gl_znear (at least 0.1), r_farsee, and the
 * under-water wobble (gl1_waterwarp, RDF_UNDERWATER, the refdef's time).
 * 0 when glFrustum would refuse the values (m untouched).
 */
int rm_projection(float *m, float fovy, int width, int height, float znear, int farsee,
		int underwater, float time, float waterwarp);

/*
 * gl1's R_PolyBlend decision and colour (R_SetupFrame's v_blend): 1 with
 * rgba the refdef's blend, its colour times sw_gamma, when gl_polyblend is
 * on and the alpha is not 0; 0 (no quad) otherwise.
 */
int rm_polyblend(const float *blend, float sw_gamma, float polyblend, float *rgba);

/* ---- the lightmaps (rm_pure.c, N5) ------------------------------------------------ */

/* gl1's lightmap block (BLOCK_WIDTH, BLOCK_HEIGHT, LIGHTMAP_BYTES): one slice of the array texture */
#define RM_LM_WIDTH 128
#define RM_LM_HEIGHT 128
#define RM_LM_BYTES 4
/*
 * The slices a map may fill. gl1 numbers its blocks from 1 (0 is the
 * classic path's dynamic block) and drops with "MAX_LIGHTMAPS exceeded"
 * when the upload of a full block, or the last one, raises the number to
 * MAX_LIGHTMAPS (128): it fills blocks 1 to 126 at most.
 */
#define RM_LM_MAX_SLICES 126
/*
 * The luxels of one surface: gl1's R_BuildLightMap drops when smax * tmax
 * passes sizeof(s_blocklights) >> 4 (34 * 34 * 3 floats, 867), and its
 * LM_AllocBlock never places a block wider than BLOCK_WIDTH - 1.
 */
#define RM_LM_MAX_LUXELS 867
/* MAXLIGHTMAPS of the BSP format: the styles of a surface */
#define RM_LM_STYLES 4
/* the end of a surface's styles */
#define RM_LM_STYLE_END 255

/*
 * Mod_SurfaceExtents (files/surfbounds.h) for one axis, bounded: the texture
 * coordinate range [mins, maxs] of a surface to texturemins (floor(mins
 * / 16) * 16) and extents ((ceil(maxs / 16) - floor(mins / 16)) * 16),
 * both short in msurface_t. 1, or 0 and nothing written when either
 * value is not finite, maxs is below mins, or a result does not fit a
 * short (gl1 converts the float to int unchecked).
 */
int rm_surface_extents(float mins, float maxs, short *texturemin, short *extent);

/*
 * The lightmap size of a surface from its extents (gl1: smax = (extents[0]
 * >> 4) + 1, tmax likewise): 1 with *smax, *tmax set when both extents are
 * not negative, smax is at most RM_LM_WIDTH - 1, tmax at most RM_LM_HEIGHT
 * and smax * tmax at most RM_LM_MAX_LUXELS (gl1's checks); 0 and nothing
 * written otherwise (the map is refused).
 */
int rm_lm_size(long extent0, long extent1, int *smax, int *tmax);

/*
 * The lightmap rectangle of a face in its slice (TASK120), as the
 * vertices of a lit face carry it: left, top, right, bottom in luxels, the
 * half-open [light_s, light_s + smax) by [light_t, light_t + tmax). out[4]
 * is all 0 when smax or tmax is below 1 (no lightmap).
 */
void rm_lm_face_rect(int light_s, int light_t, int smax, int tmax, float *out);

/* The styles of a surface before the first RM_LM_STYLE_END, at most RM_LM_STYLES. */
int rm_lm_nummaps(const unsigned char *styles);

/* MAX_DLIGHTS of ref.h, which this header does not include (rm_light.c and the host test hold them equal) */
#define RM_MAX_DLIGHTS 32

/*
 * The dynamic lights of a frame the renderer walks: the refdef's
 * num_dlights clamped to 0 .. RM_MAX_DLIGHTS (the client caps it, the
 * renderer does not rely on that).
 */
int rm_dlight_count(long n);

/* The mark bit of dynamic light i, unsigned: 1u << i for i in 0 .. RM_MAX_DLIGHTS - 1, else 0. */
unsigned rm_dlight_bit(int i);

/*
 * gl1's LM_AllocBlock on a block whose RM_LM_WIDTH column heights are
 * allocated: a w by h rectangle, the same spots as gl1's (the rightmost
 * start is RM_LM_WIDTH - w - 1). 1 with *x, *y set and the columns
 * raised; 0 and nothing written when it does not fit (the next slice is
 * begun) or w, h are outside 1 .. RM_LM_WIDTH, 1 .. RM_LM_HEIGHT.
 */
int rm_lm_alloc(int *allocated, int w, int h, int *x, int *y);

/* The slices of a map: 1 to RM_LM_MAX_SLICES, checked before the array texture is made. */
int rm_lm_slices_ok(long n);

/*
 * gl1's LM_CreateSurfaceLightmap placement: a w by h lightmap in slice
 * *slice (allocated its column heights) or, when that is full, at the
 * top of the next slice (gl1's LM_UploadBlock and LM_InitBlock: the
 * columns cleared, *slice raised). 1 with *x, *y and *slice set; 2 when
 * the slice changed; 0 and nothing changed when w, h do not fit an empty
 * slice or the next slice would be RM_LM_MAX_SLICES or more (the map is
 * refused before the array is sized: gl1's "MAX_LIGHTMAPS exceeded").
 */
int rm_lm_place(int *allocated, int *slice, int w, int h, int *x, int *y);

/*
 * A w by h region at (x, y) of slice slice in an array of nslices slices
 * of RM_LM_WIDTH by RM_LM_HEIGHT: 1 when it lies inside (w and h at least
 * 1, no overflow), checked before a region is built or uploaded.
 */
int rm_lm_region_ok(long slice, long nslices, long x, long y, long w, long h);

/* gl1's lmrect_t: [left, right) by [top, bottom) of one slice */
typedef struct
{
	int left, right, top, bottom;
} rm_lmrect_t;

/* gl1's R_JoinAreas: obj grows to hold adding as well. */
void rm_lm_join(const rm_lmrect_t *adding, rm_lmrect_t *obj);

/*
 * gl1's R_RegenAllLightmaps after it rebuilt a surface's lightmap:
 * *dirty, the surface is rebuilt next frame whatever its styles, when a
 * dynamic light touched it this frame (dlit) or its slice's region did
 * not reach the texture (uploaded 0); returns 1 when its styles' values
 * are to be recorded as built (R_SetCacheState): not dirty and one style
 * is 0 or 32 and above (cacheable), the only styles gl1 records. A
 * refused upload records nothing, so the next frame retries it.
 */
int rm_lm_regen_mark(int uploaded, int dlit, int cacheable, int *dirty);

/*
 * gl1's minlight table (R_InitImages, gl1_image.c) for gl1_minlight m:
 * the identity for m 0 (returns 0, gl_state.minlight_set off), otherwise
 * (255 - m) * i / 255 + m (returns 1). m is clamped to 0 .. 255 first.
 */
int rm_minlight_table(float m, unsigned char *table);

/*
 * gl1's R_BuildLightMap without the dynamic-light step (R_AddDynamicLights
 * is N8's, a step of its own between the styles and the store): the
 * smax by tmax samples of nummaps styles, each style's rgb scaled by
 * modulate (r_modulate), summed in float, truncated, negative values to 0,
 * all three scaled down when the brightest passes 255, through minlight
 * (NULL when gl1_minlight is 0) and gamma (gl1's gammatable), alpha the
 * brightest; rows of smax * 4 bytes, stride bytes apart, at dest. samples
 * NULL is gl1's "no light data": every luxel 255 before the tables.
 * blocklights is scratch of RM_LM_MAX_LUXELS * 3 floats. 0 and nothing
 * written when rm_lm_size refuses smax and tmax as extents would, nummaps
 * is outside 0 .. RM_LM_STYLES or stride is below smax * 4.
 */
int rm_lm_build(const unsigned char *samples, int smax, int tmax, int nummaps, const float (*rgb)[3],
		float modulate, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char *dest, long stride, float *blocklights);

/*
 * The two halves of rm_lm_build, with gl1's dynamic-light step
 * (rm_lm_dlight, N8) between them: rm_lm_styles sums the styles into
 * blocklights (or 255 everywhere without samples) and returns 2 when
 * there are samples (gl1 adds the dynamic lights only then), 1 without,
 * 0 when refused as rm_lm_build refuses (nothing written); rm_lm_store
 * writes blocklights through the tables to dest, 1, or 0 when refused.
 * rm_lm_build is the one followed by the other.
 */
int rm_lm_styles(const unsigned char *samples, int smax, int tmax, int nummaps, const float (*rgb)[3],
		float modulate, float *blocklights);
/* n colours without their colour, as gl3_colorlight 0 shows light: the average of the three (TASK382) */
void rm_light_grey(float *rgb, int n);
int rm_lm_store(int smax, int tmax, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char *dest, long stride, const float *blocklights);

/* gl1's DLIGHT_CUTOFF (ref_shared.h), which this header does not include (the host test holds them equal) */
#define RM_DLIGHT_CUTOFF 64

/* the bounds of a dynamic light the renderer takes (rm_dlight_ok): far past any the client makes */
#define RM_DLIGHT_MAX_COORD 1e9f
#define RM_DLIGHT_MAX_INTENSITY 1e9f
#define RM_DLIGHT_MAX_COLOR 1e6f

/*
 * A dynamic light of the refdef as the renderer takes it: 1 when its
 * origin, colour and intensity are finite, each origin coordinate and the
 * intensity at most RM_DLIGHT_MAX_COORD and RM_DLIGHT_MAX_INTENSITY in
 * size and each colour channel at most RM_DLIGHT_MAX_COLOR (gl1 converts
 * the intensity and the flash blob's colour times 51 to int, undefined
 * past them); 0 otherwise: the light is left out of the frame (counted).
 */
int rm_dlight_ok(const float *origin, const float *color, float intensity);

/*
 * gl1's R_AddDynamicLights for one light of a surface whose lightmap is
 * smax by tmax luxels (rm_lm_size's limits): the light at origin with
 * intensity and color, the surface's plane (normal, dist), texture
 * vectors vecs0 and vecs1 (four floats each) and texturemins, added to
 * blocklights (3 floats per luxel) as gl1 adds it. 1 when the light was
 * taken (added, or below DLIGHT_CUTOFF on the plane: nothing to add); 0
 * with nothing added when the size is refused, or a value gl1 converts
 * to int would not fit one (the light's distance to the plane or its
 * point on the surface in texture space not finite or past 2^30: gl1's
 * conversions are undefined there).
 */
int rm_lm_dlight(float *blocklights, int smax, int tmax, const float *normal, float dist, const float *vecs0,
		const float *vecs1, int texturemin0, int texturemin1, const float *origin, float intensity,
		const float *color);

/*
 * The head node gl1's R_DrawInlineBModel and R_GetBrushesLighting mark a
 * brush entity's dynamic lights from (nodes + firstnode): firstnode when
 * it is a node of the world (0 .. numnodes - 1); -1 otherwise (a
 * negative firstnode is a leaf, -1 - leaf, which maps hold for submodels
 * without faces: nothing is marked).
 */
long rm_bmodel_headnode(long firstnode, long numnodes);

/* gl1_overbrightbits as gl1's RI_BeginFrame clamps it: 0, 1, 2 or 4 (3 is 2, the rest clamped to 0 .. 4). */
int rm_overbright(float v);

/*
 * The texture environment of gl1's lightmap unit (TMU 1) on the
 * multitexture path: GL_COMBINE with GL_RGB_SCALE overbright when
 * gl1_overbrightbits is set (gl1 sets it after R_EnableMultitexture, so
 * it wins over r_lightmap), else GL_REPLACE with r_lightmap, else
 * GL_MODULATE (common/mtl_shader_math.h, MTL_LM_*).
 */
int rm_lm_env(int overbright, int lightmap_only);

/* The lightmap line of metal_stats at registration, without a newline; 1 when it fits, 0 with buf empty. */
int rm_lm_format(const char *map, long slices, char *buf, size_t len);

/* ---- sky, warped water, flowing and translucent surfaces (rm_pure.c, N6) ------------ */

/*
 * gl1's warp subdivision (R_SubdivideSurface, R_SubdividePolygon of
 * gl1_warp.c), bounded. A warped surface is cut along the 64 unit grid
 * planes of each axis (RM_WARP_SIZE) and each piece becomes a fan: its
 * centre, its vertices, and its first vertex again, every vertex five
 * floats (x, y, z and the s, t of the texture vectors, not divided by the
 * image: the water's turbulence divides by 64).
 */
#define RM_WARP_SIZE 64
/* gl1's MAX_SUBDIVIDE_VERTS: a polygon, or a piece of one, of more vertices is refused (gl1 drops the map) */
#define RM_WARP_MAX_VERTS 60
/* 2^24: up to it a float holds every whole unit, so a cut on the grid makes a piece smaller; beyond it refused */
#define RM_WARP_COORD_MAX 16777216.0f
/* the pieces and the vertices (with the centre and the closing one) of one surface, and of one map */
#define RM_WARP_MAX_POLYS 20000
#define RM_WARP_MAX_OUT 262144ul
#define RM_WARP_MAP_MAX_OUT 1048576ul
#define RM_WARP_FLOATS 5
/* the longest cut chain, and the calls one surface may make: a bound on the recursion */
#define RM_WARP_MAX_DEPTH 64
#define RM_WARP_MAX_CALLS 100000

/*
 * Cuts the polygon verts (numverts vertices of x, y, z) with the texture
 * vectors vec0 and vec1 (their first three floats). The pieces go to out,
 * which holds out_cap vertices of RM_WARP_FLOATS floats, in gl1's order of
 * emission (gl1 chains them last first); polylen[k] is the vertex count of
 * piece k, at most poly_cap pieces. Returns 1 with *npolys pieces and
 * *nverts vertices, 0 when numverts is below 3 or above RM_WARP_MAX_VERTS,
 * a coordinate is not finite or outside RM_WARP_COORD_MAX, a piece has too
 * many vertices, a count would pass a cap or the recursion its bound;
 * *npolys and *nverts are then 0.
 */
int rm_warp_subdivide(const float *verts, int numverts, const float *vec0, const float *vec1,
		float *out, unsigned long out_cap, unsigned *polylen, unsigned poly_cap,
		unsigned *npolys, unsigned long *nverts);

/* the turbulence table of gl1 (r_turbsin as its RI_Init halves it) and the scale that indexes it, 256 / (2 pi) */
#define RM_TURB_SIZE 256
float rm_turb_sin(int i);

/*
 * gl1's index into it, (int)((c * 0.125 + time) * TURBSCALE) & 255: a
 * value outside the range of an int (gl1 converts it unchecked) is taken
 * modulo 256 first, a NaN is 0.
 */
int rm_warp_index(float c, float time);

/* the water's scroll: gl1's -64 * (t / 2 - (int)(t / 2)) on a SURF_FLOWING surface, 0 otherwise */
float rm_warp_scroll(float time, int flowing);

/*
 * The scroll of a flowing surface's polygon (R_RenderLightmappedPoly,
 * R_DrawGLPoly): -64 * (t / 40 - (int)(t / 40)), -64 where that is 0.
 */
float rm_flow_scroll(float time);

/*
 * gl1's R_EmitWaterPolys for one vertex (os, ot): s = os + turb(ot) +
 * scroll, t = ot + turb(os), each times 1 / 64.
 */
void rm_warp_st(float os, float ot, float time, float scroll, float *s, float *t);

/* the sky box: the six faces' visible bounds, gl1's skymins and skymaxs */
#define RM_SKY_FACES 6
/* gl1's MAX_CLIP_VERTS; a polygon of more than RM_SKY_MAX_VERTS - 2 vertices is refused (gl1 drops the map) */
#define RM_SKY_MAX_VERTS 64

typedef struct
{
	float mins[2][RM_SKY_FACES], maxs[2][RM_SKY_FACES];
} rm_skybounds_t;

/* gl1's R_ClearSkyBox */
void rm_sky_clear(rm_skybounds_t *b);

/*
 * gl1's R_ClipSkyPolygon: the polygon of nump vertices (x, y, z relative
 * to the view origin) clipped against the six box planes and the
 * projection of each piece on its face added to the bounds. 1 when done;
 * 0 when nump is below 0 or above RM_SKY_MAX_VERTS - 2 or a piece would
 * pass the buffers (a polygon that is not convex can), with the bounds
 * perhaps grown by the pieces done before: the surface counts as not drawn.
 */
int rm_sky_clip(rm_skybounds_t *b, int nump, const float *vecs);

/*
 * gl1's R_DrawSkyBox before the faces: with a rotating sky (rotate not 0),
 * 0 when no face is visible (nothing is drawn), else every face is set
 * to the whole -1 .. 1 square; 1 otherwise.
 */
int rm_sky_prepare(rm_skybounds_t *b, float rotate);

/* gl1's test of a face: it is drawn unless a side of its bounds is empty (or not a number to compare) */
int rm_sky_face_visible(const rm_skybounds_t *b, int face);

/* gl1's skytexorder: the sky image (suffix order rt bk lf ft up dn) of a face; -1 outside 0 .. 5 */
int rm_sky_image_of_face(int face);

/*
 * gl1's R_MakeSkyVec: the corner (s, t) of a face as a position v (xyz)
 * on the box of 2300 units, 4096 with farsee, and its texture
 * coordinates st clamped to 1 / 512 and 511 / 512, t flipped. 0 and
 * nothing written when face is outside 0 .. 5.
 */
int rm_sky_vec(float s, float t, int face, int farsee, float *v, float *st);

/*
 * gl1's sky modelview: the world matrix times the translation to the
 * view origin times the rotation by time * rotate about axis (the
 * shim's glTranslatef and glRotatef, a zero axis leaving it).
 */
void rm_sky_matrix(float *out, const float *world, const float *origin, float time, float rotate,
		const float *axis);

/* the longest sky name (gl1 pastes it into "env/<name>rt.tga" and "pics/Skies/<name>rt.m32") */
#define RM_SKY_NAME_MAX 40

/*
 * A sky name the server may send: 1 to RM_SKY_NAME_MAX characters of
 * letters, digits, '_', '-' and '.', neither beginning with a '.' nor
 * holding "..": no path, no drive and no control character gets into the
 * image names. 0 otherwise: the sky has no images, as gl1's when none loads.
 */
int rm_sky_name_ok(const char *name);

/* the rotation and axis the server sends: 1 when all four values are finite */
int rm_sky_params_ok(float rotate, const float *axis);

/*
 * The alpha of a translucent surface by its texinfo flags: 0.33 for
 * SURF_TRANS33, else 0.66 for SURF_TRANS66, else 1 (gl1's R_DrawAlphaSurfaces).
 */
float rm_trans_alpha(int texflags);

/* gl1's glColor4f(inverse_intensity x3, alpha) of the alpha chain (GL_MODULATE) */
void rm_trans_color(float inverse_intensity, float alpha, float *rgba);
void rm_trans_bmodel_color(float inverse_intensity, float *rgba);

/* gl1_state.inverse_intensity: gl1's R_InitImages divides the gamma by the intensity */
float rm_inverse_intensity(float gamma, float intensity);

/*
 * What gl1 does with an opaque warped surface's texture environment
 * (R_ApplyGLBuffer, SURF_DRAWTURB): with gl1_overbrightbits, GL_COMBINE
 * at scale 1 on the current colour (white), which gives the texel (returns
 * 0); without, GL_MODULATE with glColor4f(inverse_intensity x3, 1)
 * (returns 1, rgba set).
 */
int rm_warp_color(int overbright, float inverse_intensity, float *rgba);

/* the world's texture animation frame, (int)(time * 2) of R_DrawWorld, saturated (gl1's cast is undefined past an int) */
int rm_world_frame(float time);

/*
 * gl1's R_UpdateGLBuffer test for the alpha chain: the batch is drawn
 * before this surface when it holds something (count above 0) and its
 * texture or its alpha is not the surface's.
 */
int rm_alpha_break(long count, int cur_tex, float cur_alpha, int tex, float alpha);

/* ---- alias models, the view weapon and brush entities (rm_pure.c, N7) ------------ */

/* shared.h's entity flags (RF_*) and refdef flags (RDF_*), which this header does not include; the host test holds them equal */
#define RM_RF_MINLIGHT 0x1
#define RM_RF_WEAPONMODEL 0x4
#define RM_RF_FULLBRIGHT 0x8
#define RM_RF_DEPTHHACK 0x10
#define RM_RF_TRANSLUCENT 0x20
#define RM_RF_GLOW 0x200
#define RM_RF_SHELL_RED 0x400
#define RM_RF_SHELL_GREEN 0x800
#define RM_RF_SHELL_BLUE 0x1000
#define RM_RF_IR_VISIBLE 0x8000
#define RM_RF_BEAM 0x80
#define RM_RF_NOSHADOW 0x2000
#define RM_RF_SHELL_DOUBLE 0x10000
#define RM_RF_SHELL_HALF_DAM 0x20000
/* the shells gl1's R_DrawAliasModel lights, and the three R_DrawAliasFrameLerp draws untextured */
#define RM_RF_SHELLS (RM_RF_SHELL_RED | RM_RF_SHELL_GREEN | RM_RF_SHELL_BLUE | RM_RF_SHELL_DOUBLE | RM_RF_SHELL_HALF_DAM)
#define RM_RF_SHELLS_RGB (RM_RF_SHELL_RED | RM_RF_SHELL_GREEN | RM_RF_SHELL_BLUE)
#define RM_RDF_NOWORLDMODEL 0x2
#define RM_RDF_IRGOGGLES 0x4

/* files.h's MD2 and SP2 layout and limits (the host test holds them equal to sizeof and the macros) */
#define RM_MD2_IDENT (('2' << 24) + ('P' << 16) + ('D' << 8) + 'I')
#define RM_MD2_VERSION 8
#define RM_MD2_HEADER 68            /* dmdl_t: 17 ints */
#define RM_MD2_FRAME_HEADER 40      /* daliasframe_t up to verts: scale, translate, name[16] */
#define RM_MD2_MAX_VERTS 2048       /* MAX_VERTS */
#define RM_MD2_MAX_SKINS 32         /* MAX_MD2SKINS */
#define RM_MD2_SKINNAME 64          /* MAX_SKINNAME */
#define RM_MD2_MAX_SKINHEIGHT 480   /* MAX_LBM_HEIGHT */
#define RM_SP2_IDENT (('2' << 24) + ('S' << 16) + ('D' << 8) + 'I')
#define RM_SP2_VERSION 2
#define RM_SP2_HEADER 12            /* dsprite_t up to frames */
#define RM_SP2_FRAME 80             /* dsprframe_t */
/* the normals of anorms.h and the rows of anormtab.h */
#define RM_NUMVERTEXNORMALS 162
#define RM_SHADEDOT_QUANT 16
#define RM_POWERSUIT_SCALE 4.0F     /* ref.h's POWERSUIT_SCALE */

/*
 * The per-entity region of the frame ring (design sections 2 and 9): the
 * command stream's vertices, expanded as gl1's GLBUFFER_VERTEX writes
 * them, 48 bytes each (the shim's position, texture coordinate and
 * colour), then 3 * (n - 2) 16-bit indices per strip or fan. A model
 * whose stream needs more than RM_ALIAS_MAX_VERTS vertices (gl1's
 * MAX_VERTICES, the size of its own buffer) is refused at load.
 */
#define RM_ALIAS_MAX_VERTS 16384
#define RM_ALIAS_MAX_INDICES (3l * RM_ALIAS_MAX_VERTS)

typedef struct
{
	float pos[4];       /* x, y, z, 1 */
	float uv[2];
	float pad[2];
	float color[4];     /* gl1's colour bytes as the shim reads them: b / 255.0f */
} rm_avert_t;

#define RM_AVERT_STRIDE 48

/* One entity's region of the frame ring: its vertices at voff, its indices at ioff. */
typedef struct
{
	long voff, ioff;
	unsigned long nverts, nindices;
	size_t vbytes, ibytes;
} rm_region_t;

/*
 * Takes the region of nv vertices and ni indices from ring: 1 with r
 * filled; 0, the ring as it was and r zeroed, when nv is outside 3 to
 * RM_ALIAS_MAX_VERTS, ni outside 3 to RM_ALIAS_MAX_INDICES or not a
 * multiple of 3, or the rest of the ring cannot hold both.
 */
int rm_alias_region(mtl_ring_t *ring, long nv, long ni, rm_region_t *r);

/*
 * Room of the ring for a draw to come (FIX357). rm_ring_hold takes n bytes,
 * rounded up to MTL_RING_ALIGN, off the end of ring, so no other allocation
 * finds them, and adds them to *held: 1; or 0, with nothing changed, when n
 * is 0 or less than n and keep are left after the next region's start.
 * rm_ring_release gives n back, at most what is held, just before the draw
 * takes them by rm_alias_region. n is the sum of the draw's regions, each
 * rounded up the same way.
 */
int rm_ring_hold(mtl_ring_t *ring, size_t *held, size_t n, size_t keep);
void rm_ring_release(mtl_ring_t *ring, size_t *held, size_t n);

/*
 * The n regions of a file that a loader copies into its hunk at their own
 * offsets, region i bytes[i] long at ofs[i]: 1 when every one starts at
 * header or later (an empty one too) and no two share a byte (an empty one
 * shares none); 0 as well for a negative length.
 */
int rm_regions_apart(const long *ofs, const long *bytes, int n, long header);

/* What rm_md2_check learnt of a model: the counts the draw uses. */
typedef struct
{
	int num_xyz, num_frames, num_skins, framesize, ofs_frames, ofs_glcmds, num_glcmds;
	long verts, indices;    /* of the command stream, expanded (one draw of the model) */
} rm_md2_info_t;

/*
 * The check of an MD2 file of len bytes before the shared loader
 * (files/models.c, Mod_LoadMD2) is given it: every condition on which
 * the loader fails (every refusal after Hunk_Begin frees that hunk and
 * returns NULL, so the caller holds none; since FIX3 that includes a
 * triangle's vertex or st index out of range and a command stream it
 * cannot walk, below), and what the loader
 * leaves unchecked and gl1's draw trusts: the
 * command stream (counts of at least 3, the vertices inside the stream,
 * a terminating 0 inside it, each vertex index below num_xyz, finite
 * texture coordinates, at most RM_ALIAS_MAX_VERTS vertices in all), the
 * frames' light normal indices (below RM_NUMVERTEXNORMALS) and finite
 * scale and translate, the skin names terminated inside their 64 bytes,
 * the frame and command offsets and the frame size 4-byte aligned and the
 * st and triangle offsets 2-byte aligned (the loader reads them in place),
 * and the five regions (skins, st, tris, frames, commands) past the
 * 68-byte header and apart (rm_regions_apart: the loader copies each one
 * into its hunk at its own offset, over the header it has clamped).
 * 1 with info filled; 0 when the model is refused.
 */
int rm_md2_check(const unsigned char *buf, long len, rm_md2_info_t *info);

/*
 * The same for an SP2 file (Mod_LoadSP2, which reads the frame records
 * without a size check and fails on the version after taking its hunk):
 * the header inside len, the version, 1 to RM_MD2_MAX_SKINS frames kept
 * (the loader keeps at most that many; N8's draw divides by the count),
 * every kept frame record inside len and past the 12-byte header (the
 * format puts them there; rm_regions_apart states it) and its name
 * terminated. 1 when accepted.
 */
int rm_sp2_check(const unsigned char *buf, long len);

/*
 * gl1's bounds of an entity's frame and oldframe against a model of
 * numframes frames: R_CullAliasModel sets each one outside 0 ..
 * numframes - 1 to 0 on its own (cull 1); R_DrawAliasModel sets both to
 * 0 when either is outside (cull 0). gl1 runs the first, then the second,
 * except for the view weapon, which it does not cull.
 */
void rm_alias_frames(int *frame, int *oldframe, int numframes, int cull);

/*
 * gl1's choice of skin index: skinnum when it is below RM_MD2_MAX_SKINS
 * and skins[skinnum] is set, else 0. A negative skinnum, which gl1 reads
 * before the array, is 0 here.
 */
int rm_alias_skin(int skinnum, const void *const *skins);

/*
 * gl1's R_DrawAliasFrameLerp before the vertices: move, frontv and backv
 * from the two frames' scale and translate, backlerp, the delta from
 * origin to oldorigin and the entity's AngleVectors.
 */
void rm_alias_lerp_setup(const float *fscale, const float *ftranslate, const float *oscale, const float *otranslate,
		float backlerp, const float *delta, const float *forward, const float *right, const float *up,
		float *move, float *frontv, float *backv);

/*
 * gl1's R_LerpVerts: n vertices of the frame (v) and the old frame (ov),
 * 4 bytes each (x, y, z, light normal index), into out (4 floats each);
 * a shell is pushed out along the frame's normal by RM_POWERSUIT_SCALE.
 */
void rm_alias_lerp(int n, const unsigned char *v, const unsigned char *ov, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4]);

/*
 * gl1's R_DrawAliasModel light before the draw: the shell colours, or 1
 * with RF_FULLBRIGHT, or point (R_LightPoint's colour: the caller asks
 * for it when rm_alias_lit says so), then RF_MINLIGHT, RF_GLOW at time,
 * gl1_overbrightbits and the IR goggles.
 */
int rm_alias_lit(int flags);

/*
 * TASK424: how strongly a model drawn from its MD5 shows its skin's glow
 * picture, 0 to 1; 0 is no draw. look is 1 in a look that draws it
 * (R_BloomLook), value the switch r_md5_glow (0, a negative and no
 * number are off, above 1 is 1). None under a shell, on a full-bright
 * model (it is as bright as its picture already), on a see-through one
 * and on a model the IR goggles draw red.
 */
float rm_alias_glow(int flags, int rdflags, int look, float value);

/*
 * The first nv vertices of a model's draw as its glow's draw takes them:
 * the colour (strength, strength, strength, 1), which the glow picture is
 * multiplied by (a traced model's tag in the alpha goes with it), the
 * rest kept.
 */
void rm_alias_glow_verts(rm_avert_t *v, long nv, float strength);
void rm_alias_shade(int flags, int rdflags, const float *point, float time, float overbright, float *shadelight);

/* gl1's light level for the server from a colour (R_SetLightLevel, R_DrawAliasModel's weapon): 150 times the largest, 0 to 255 */
float rm_light_level(const float *shadelight);

/* gl1's shadedots row of a yaw (saturated where gl1's cast is undefined), 0 to 15, and one of its 256 dots */
int rm_shadedot_row(float yaw);
float rm_shadedot(int row, int normal);

/* gl1's GLBUFFER_COLOR alpha byte: alpha times 255 with RF_TRANSLUCENT, else 255; saturated outside 0 to 255 */
unsigned char rm_alias_alpha(int flags, float alpha);

/*
 * gl1's colour of one vertex (R_DrawAliasFrameLerp, GLBUFFER_COLOR): l
 * times shadelight times 255 (shadelight alone for a shell), truncated
 * (saturated where the cast is undefined) and clamped to 0 .. 255, the
 * minlight table when there is one, the gamma table, and the alpha
 * byte; as the shim reads the bytes (b / 255.0f) into rgba.
 */
void rm_alias_color(float l, const float *shadelight, int shell, const unsigned char *minlight,
		const unsigned char *gamma, unsigned char alpha, float *rgba);

/*
 * gl1's R_DrawAliasFrameLerp after the lerp: walks the command stream
 * (norder ints at order) and writes each vertex (the lerped position of
 * its index, its texture coordinate, its colour from the shadedots row
 * and shadelight) to out and the strips' and fans' triangles, in gl1's
 * R_SetBufferIndices order, to idx. The number of vertices, with *nidx
 * the indices; -1 (out and idx may hold part of the stream) when a count
 * is below 3, a vertex lies past the stream, an index is not below
 * num_xyz, the stream has no terminating 0, or vcap or icap is reached.
 */
long rm_alias_emit(const int *order, long norder, const float (*lerped)[4], const unsigned char *verts, int num_xyz,
		int row, const float *shadelight, int shell, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char alpha, rm_avert_t *out, long vcap, unsigned short *idx, long icap, long *nidx);

/*
 * gl1's R_CullAliasModel after the frame bounds: the box of the frame
 * (and the old frame, unless same), turned by the AngleVectors of the
 * angles with the yaw negated and moved to origin, against the four
 * frustum planes (normal[4][3], dist[4]). 1 when every corner is behind
 * one plane (culled).
 */
int rm_alias_culled(const float *fscale, const float *ftranslate, const float *oscale, const float *otranslate,
		int same, const float *origin, const float *forward, const float *right, const float *up,
		const float (*normal)[3], const float *dist);

/*
 * gl1's R_RotateForEntity on the modelview world as the shim computes
 * it (glTranslatef, then glRotatef about z, y and x: m = m * r each):
 * out = world * T(origin) * Rz(a[1]) * Ry(-a[0]) * Rx(-a[2]). a is the
 * entity's angles as gl1 passes them (R_DrawAliasModel negates the
 * pitch, R_DrawBrushModel the pitch and the roll, around the call).
 */
void rm_entity_matrix(float *out, const float *world, const float *origin, const float *a);

/*
 * gl1's projection of the view weapon (R_ApplyGLBuffer): the identity,
 * glScalef(-1, 1, 1) when hand is 1, then R_SetPerspective of gunfov (of
 * fovy when gunfov is negative), as rm_projection takes its arguments.
 * 0 when glFrustum refuses (m is then the identity or the mirror, as the
 * shim leaves its matrix).
 */
int rm_weapon_projection(float *m, float fovy, float gunfov, float hand, int width, int height, float znear,
		int farsee, int underwater, float time, float waterwarp);

/* gl1's glDepthRange of an alias draw: 0 to 1, 0 to 0.3 with RF_DEPTHHACK (gldepthmin 0, gldepthmax 1) */
void rm_alias_depth(int flags, double *znear, double *zfar);

/* the cull mode (RMB_CULL_*) of an alias draw: none without r_cull, GL's back faces for the weapon with hand 1 */
int rm_alias_cull_mode(int cull, int flags, float hand);

/* whether gl1 draws the entity's alias model at all: not the view weapon with hand 2 */
int rm_alias_drawn(int flags, float hand);

/*
 * gl1's R_DrawBrushModel box: origin plus and minus the radius when the
 * entity is turned (1 returned), else origin plus the model's mins and
 * maxs (0 returned).
 */
int rm_brush_bounds(const float *origin, const float *angles, const float *mins, const float *maxs, float radius,
		float *bmins, float *bmaxs);

/* gl1's modelorg of a brush entity: vieworg less origin, turned into the entity's axes when rotated */
void rm_brush_modelorg(const float *vieworg, const float *origin, int rotated, const float *forward,
		const float *right, const float *up, float *modelorg);

/* gl1's facing test of a brush entity's surface (BACKFACE_EPSILON 0.01) */
int rm_brush_face_visible(const float *modelorg, const float *normal, float dist, int planeback);

/* MAX_ENTITIES of ref.h, which this header does not include (the host test holds them equal) */
#define RM_MAX_ENTITIES 128

/* the refdef's entity count as the loops take it: 0 to RM_MAX_ENTITIES (the client never hands more) */
int rm_entity_count(long n);

/*
 * The per-frame fields of an entity this renderer uses that are floats:
 * origin, oldorigin and angles (3 each), backlerp and alpha. 1 when all
 * are finite; an entity with one that is not is not drawn (counted).
 */
int rm_entity_floats_ok(const float *origin, const float *oldorigin, const float *angles, float backlerp,
		float alpha);

/* ---- sprites, beams, null models, shadows, flash blobs (rm_pure.c, N8) -------------- */

/*
 * The shim's indices of a GL_TRIANGLE_FAN (strip 0) or GL_TRIANGLE_STRIP
 * (strip 1) of n vertices drawn by glDrawArrays (mgl_triangle_indices:
 * every odd triangle of a strip swaps its first two vertices; gl1's
 * R_SetBufferIndices gives a fan the same order), each plus base, into
 * idx: the number written, 0 (nothing written) when n is below 3, base
 * is negative, base + n passes 65536 or 3 * (n - 2) passes cap.
 */
int rm_prim_indices(int strip, int n, int base, unsigned short *idx, int cap);

/* gl1's R_DrawSpriteModel frame: a negative frame is 0, else frame modulo numframes; -1 when numframes is outside 1 .. RM_MD2_MAX_SKINS */
int rm_sprite_frame(int frame, int numframes);

/*
 * gl1's sprite alpha (R_DrawSpriteModel): the entity's alpha with
 * RF_TRANSLUCENT, else 1; *blend when it is not 1 (gl1 enables
 * GL_BLEND), *atest when it is (GL_ALPHA_TEST).
 */
float rm_sprite_alpha(int flags, float alpha, int *blend, int *atest);

/*
 * gl1's sprite quad (R_DrawSpriteModel): the four corners, in gl1's
 * order and with VectorMA's arithmetic, from origin, the frame's width,
 * height, origin_x and origin_y and the view's up and right vectors. The
 * differences of the frame's ints are taken in 64 bits (gl1's int
 * arithmetic overflows only on a hostile file). 1 when every corner is
 * finite, 0 otherwise (not drawn).
 */
int rm_sprite_quad(const float *origin, int width, int height, int origin_x, int origin_y, const float *up,
		const float *right, float (*point)[3]);

/* gl1's NUM_BEAM_SEGS, and a beam's vertices: one GL_TRIANGLE_STRIP of four per segment */
#define RM_BEAM_SEGS 6
#define RM_BEAM_VERTS (4 * RM_BEAM_SEGS)

/*
 * gl1's R_DrawBeam geometry: the strip of RM_BEAM_VERTS vertices from
 * origin to oldorigin, frame / 2 wide (PerpendicularVector and
 * RotatePointAroundVector of shared.c, gl1's own): 1; 0 (gl1 draws
 * nothing and returns before its glDepthMask) when the direction has no
 * length; -1 (not drawn) when a vertex is not finite.
 */
int rm_beam_points(const float *origin, const float *oldorigin, int frame, float (*vtx)[3]);

/*
 * gl1's R_DrawBeam colour: the palette entry of skinnum & 0xff (its bytes
 * r, g, b, LittleLong being the identity on the hosts Metal runs on)
 * through the gamma table, and alpha * 255 converted to int and given to
 * glColor4ub, which keeps its low byte (saturated where the conversion is
 * undefined); as the shim stores glColor4ub: b / 255.0f into rgba.
 */
void rm_beam_color(const unsigned *palette, const unsigned char *gamma, int skinnum, float alpha, float *rgba);

/* gl1's R_DrawNullModel: its two fans of 6 vertices (vtxA, then vtxB) */
#define RM_NULL_VERTS 12
void rm_null_model(float (*vtx)[3]);

/* whether gl1 draws an alias model's shadow (r_shadows and none of RF_TRANSLUCENT, RF_WEAPONMODEL, RF_NOSHADOW) */
int rm_shadow_drawn(int flags, float shadows);

/* gl1's shadevector of R_DrawAliasModel from the entity's yaw (normalized by shared.c's VectorNormalize) */
void rm_shadevector(float yaw, float *shadevector);

/*
 * gl1's R_DrawAliasShadow vertex: the lerped point p (s_lerped) pushed
 * along shadevector by its height above the light spot (lheight, the
 * entity's height over it) and put on the plane -lheight + 0.1.
 */
void rm_shadow_point(const float *p, const float *shadevector, float lheight, float *out);

/* gl1's shadow matrix: world * T(origin) * Rz(yaw), as the shim computes glTranslatef and glRotatef */
void rm_shadow_matrix(float *out, const float *world, const float *origin, float yaw);

/* gl1's flash blob (R_RenderDlight): a GL_TRIANGLE_FAN of RM_FLASH_VERTS vertices */
#define RM_FLASH_VERTS 18

/*
 * gl1's R_RenderDlight: the fan's vertices, the centre towards the viewer
 * (vpn) in the light's colour times 51 through the gamma table, the rim
 * black, alpha 255, each colour as the shim reads gl1's bytes; the gamma
 * index is clamped to 0 .. 255 (gl1 reads outside its table for a colour
 * outside 0 .. 5, a dark light's -1 among them). The light is one
 * rm_dlight_ok accepts.
 */
void rm_flash_blob(const float *origin, float intensity, const float *color, const float *vpn, const float *vright,
		const float *vup, const unsigned char *gamma, rm_avert_t *out);

/* ---- particles (rm_pure.c, N9) ------------------------------------------------------ */

/* ref.h's MAX_PARTICLES: the client's ring, so the most one view holds (the host test holds them equal) */
#define RM_MAX_PARTICLES 4096

/*
 * The particles a view draws of n: 0 to RM_MAX_PARTICLES; *refused is
 * what lies past the ring (the client never sends more) and a negative n
 * is none.
 */
int rm_particle_count(long n, long *refused);

/* the largest magnitude of a particle origin coordinate taken: far past any map (a map is 8192 across) */
#define RM_PARTICLE_BOUND 1e9f

/*
 * Whether a particle is drawn: its origin finite and within RM_PARTICLE_BOUND on every
 * axis, its colour an index into the palette (0 to 255), its alpha 0 to 1
 * (the client clamps it there). gl1 reads the colour table with the
 * index it is given.
 */
int rm_particle_ok(const float *origin, int color, float alpha);

/*
 * r_particle_fade (TASK382): the q quads of rm_point_quads at v get the soft
 * edge (rm_fragment_particle), when fade is above 0 and at most
 * RM_FADE_MAX (more is that) and the point is a smooth one.
 */
#define RM_FADE_MAX 100.0f
#define RM_POINT_SOFT 2.0f   /* a quad's pad[1]: 0 a square point, 1 a smooth one, from here on one with a soft edge (rm_shaders.metal) */
void rm_point_fade(rm_avert_t *v, long q, float fade);

/*
 * r_particle_soft (TASK428, docs/runbook/TASK428.md), 0 by default: blended
 * sprites fade where they meet the level, and smoke, dust and blood take
 * the light of their place. On with a value other than 0 where look is
 * set: R_BloomLook's answer, which is Ray traced, and Enhanced whether it is
 * written as r_presentation 1 or, as the menu and the presets do, as 0 with
 * a ray-traced layer on. Stock without one and Retro never have it.
 */
int rm_soft_on(int look, float value);

/*
 * Whether a particle of palette index color takes the light of its place:
 * the greys (0 to 15: smoke, the dust of a shot, bubbles, flies) and the
 * blood reds (232 to 239). Every other index glows by itself (sparks and
 * the blaster's 0xe0, fire's 0xdc, the BFG's 0xd0, the railgun's 0x74)
 * and is drawn as it comes. The client hands over nothing but the index.
 */
int rm_particle_lit(int color);

/* rgba's colour times light (R_LightPoint's, each part held to 0..1, no number as 0); the alpha stays */
void rm_particle_light(float *rgba, const float *light);

/*
 * The light of the lit particles' places, looked up once for each cell of
 * RM_PLIGHT_CELL units a view and at most RM_PLIGHT_MAX times a view,
 * which bounds what 4,096 particles cost. rm_plight_begin starts a view.
 * rm_plight_cell gives the three floats of the cell of origin (a particle
 * rm_particle_ok accepts): with *fresh 1 the caller writes the light there;
 * with 0 they hold it, the last one found once the view's lookups are used
 * up. Two cells that share a slot replace each other (a lookup each time).
 */
#define RM_PLIGHT_CELL 32.0f
#define RM_PLIGHT_CELLS 1024   /* a power of two */
#define RM_PLIGHT_MAX 256

typedef struct
{
	int key[3];
	unsigned stamp;   /* the view that filled it, 0: never */
	float rgb[3];
} rm_plight_cell_t;

typedef struct
{
	rm_plight_cell_t cell[RM_PLIGHT_CELLS];
	unsigned stamp;
	int fresh;        /* this view's lookups */
	int last;         /* the cell of the last one */
} rm_plight_t;

void rm_plight_begin(rm_plight_t *c);
float *rm_plight_cell(rm_plight_t *c, const float *origin, int *fresh);

/* the range a blended sprite of width x height fades over: a quarter of its smaller side, 2 to RM_SOFT_SPRITE_MAX units */
#define RM_SOFT_SPRITE_MAX 16.0f
float rm_sprite_soft(float width, float height);

/*
 * r_refract (TASK439, docs/runbook/TASK439.md), 0 by default: water and
 * glass bend what is behind them, in Enhanced and Ray traced. What a
 * view's see-through faces read (common/mtl_refract_math.h's mtl_rfr_view,
 * member for member): the view's matrix and its inverse, the eye and the
 * time, the view's rectangle in its target, and in set the draw's kind
 * (the back end writes it from rmb_dyn_t.refract), 1 with the eye under
 * water, and 1 where water mirrors by the angle (Ray traced).
 */
typedef struct
{
	float inv[16];
	float mvp[16];
	float eye[4];
	float rect[4];
	float set[4];
} rm_refract_view_t;

/*
 * Before the translucent surfaces of a GBUFFER view's forward pass: copies
 * the picture and its depth as they stand, the weapon in the hand and the
 * particles in them, for the faces that bend what is behind them. 1 when
 * the copies were made: then a draw with rmb_dyn_t.refract set reads them
 * until the view ends. 0, and every draw the stock one, in any other pass,
 * on a GPU without framebuffer fetch, or when a copy cannot be made.
 */
int rmb_gbuf_set_refract(const rm_refract_view_t *v);

/*
 * gl1's colour of a particle (R_DrawParticles, R_DrawParticles2):
 * gammatable of the palette entry's bytes and p->alpha * 255 as a byte,
 * each as the shim reads a colour byte (b / 255.0f). The particle is one
 * rm_particle_ok accepts.
 */
void rm_particle_color(const unsigned *palette, const unsigned char *gamma, int color, float alpha, float *rgba);

/* GL's point sizes: the shim's MGL_POINT_ALIASED_MAX, _SMOOTH_MIN and _SMOOTH_MAX (the host test holds them equal) */
#define RM_POINT_ALIASED_MAX 8191.0f
#define RM_POINT_SMOOTH_MIN 0.1f
#define RM_POINT_SMOOTH_MAX 256.0f

/*
 * The point state of gl1's draw (glPointSize, glPointParameterf and
 * glPointParameterfv of the shim, R_SetDefaultState and R_DrawParticles)
 * and the GL viewport the quads are snapped in: x, y of its bottom-left
 * corner, w, h.
 */
typedef struct
{
	float size, min, max, att[3];
	int smooth;             /* GL_POINT_SMOOTH: gl1_particle_square 0 */
	double vx, vy, vw, vh;
} rm_points_t;

/*
 * The largest particle size (metal_particle_cap, TASK122): max, gl1's
 * gl1_particle_max_size, when mode is not 1, or when height (the view's
 * height in pixels) is not above 0 or max is not finite; with mode 1 max
 * times height / 480, the scale R_DrawParticles gives the size, never above
 * RM_POINT_ALIASED_MAX. At height 480 both are max.
 */
float rm_particle_cap(float max, float height, int mode);

/* GL's initial state: size 1, the range 0 to RM_POINT_ALIASED_MAX, attenuation 1, 0, 0, not smooth */
void rm_point_state_init(rm_points_t *s);

/* the shim's glPointSize: a size not above 0 (NaN too) is refused, the old one kept */
void rm_point_set_size(rm_points_t *s, float size);

/* the shim's glPointParameterf of GL_POINT_SIZE_MIN and _MAX: a value below 0 is refused, the old one kept */
void rm_point_set_range(rm_points_t *s, float min, float max);

/*
 * The shim's mgl_point_size: the width of a point at eye coordinates eye
 * (4 floats): size over the square root of a + b d + c d d (d the distance
 * from the eye; a denominator not above 0 leaves the size), kept to the
 * range, then GL's: a smooth point 0.1 to 256, an aliased one a whole
 * width of at least 1 and at most RM_POINT_ALIASED_MAX; a size that is
 * not finite is 1.
 */
float rm_point_size(const rm_points_t *s, const float *eye);

/*
 * The shim's mgl_point_quads: the n points of in (the position and the
 * colour; w = 1) become quads in clip coordinates for the identity
 * matrix: mv is the modelview and mvp the product with the projection, a
 * point outside the clip volume is dropped, a square (not smooth) point
 * is snapped to the pixels as GL 1.4 section 3.3.1 has it and a smooth one
 * is a disc about its centre (section 3.3.2: the quad's corners are
 * (radius + 1/2) from the centre, and the fragment function covers the
 * disc). The corners carry the offset from the centre in pixels (uv), the radius
 * and the smooth flag (pad). The quads' vertices go to out (vcap of
 * them) and their indices to idx (icap): quad k is 4k + (0 1 2 0 2 3).
 * The number of quads written; -1, nothing written, when n is outside 0
 * to RM_MAX_PARTICLES or out or idx cannot hold 4n vertices and 6n
 * indices; 0 for a viewport with no area.
 */
long rm_point_quads(const rm_points_t *s, const float *mv, const float *mvp, const rm_avert_t *in, long n,
		rm_avert_t *out, long vcap, unsigned short *idx, long icap);

/*
 * gl1's textured particle (R_DrawParticles2, gl1_pointparameters 0): the
 * three vertices of the triangle of a particle at origin seen from eye
 * along vpn with the view's vup and vright. 1; 0 when a vertex is not
 * finite (not drawn). rm_particle_tex gives their texture coordinates.
 */
int rm_particle_tri(const float *origin, const float *eye, const float *vpn, const float *vup, const float *vright,
		float (*vtx)[3]);
void rm_particle_tex(float (*tex)[2]);

/* gl1's R_InitParticleTexture: the 16 by 16 rgba texels of the dot (square 0) or the square (square 1) */
void rm_particle_texture(int square, unsigned char (*data)[16][4]);

/* ---- rmb_device.m and rmb_encode.m ------------------------------------------- */

/*
 * Frames in flight: the drawable count and frame semaphore of rmb_device.m
 * and the per-frame vertex rings of rmb_encode.m, one constant for both.
 */
#define RMB_FRAMES_IN_FLIGHT 3

/*
 * The frame ring of 2D vertices and indices (rmb_encode.m), one per frame
 * in flight. A draw that does not fit in what is left of it is skipped and
 * counted (draws skipped in metal_stats); the host test holds the size
 * against the most characters one frame can queue, a full console.
 */
#define RMB_RING_BYTES (8u << 20)

/*
 * What the MD5 models (FIX357) leave of it for the rest of the frame: the
 * world's indices, the MD2s, the effects and the 2D drawing.
 */
#define RMB_RING_KEEP (2u << 20)

/* what the sources' pass of the bloom (TASK425), which draws before it, leaves of it for the 2D layer: what does not fit is left out there */
#define RMB_RING_2D (1u << 20)

/* The device and the queue, and the capabilities. 0 with err filled on failure. */
int rmb_open(rmb_caps_t *caps, char *err, size_t errlen);

/*
 * Takes the CAMetalLayer of the SDL Metal view (SDL_Metal_GetLayer, made
 * by rm_sdl.c, which owns the view; the back end includes no SDL).
 * 0 with err on failure.
 */
int rmb_attach(void *metal_layer, int vsync, char *err, size_t errlen);

/*
 * metal_colorspace (TASK121): 0 leaves the layer's own colour space (the
 * system gives it kCGColorSpaceSRGB for BGRA8Unorm on macOS), 1 tags it
 * kCGColorSpaceSRGB. Going back to 0 restores the layer's own value. Kept across a detach and applied at the next attach;
 * with a layer attached it applies now. The colour-space object is counted
 * in the ledger (RM_OBJ_STATE) and released at detach or when set back to 0.
 */
void rmb_colorspace_set(int mode);

/*
 * metal_hud (TASK334): Apple's Metal performance HUD on the layer
 * (CAMetalLayer.developerHUDProperties, mode "default") or off (mode
 * "disabled"). Kept across a detach and applied at the next attach; with a
 * layer attached it applies now. A layer it never turned on is left as
 * found, so the HUD of MTL_HUD_ENABLED=1 stays; one it turned on is turned
 * off at detach.
 */
void rmb_hud_set(int on);

/*
 * r_hdr (TASK196, HD2): the float16 path on (1) or off, applied to the
 * layer between frames and at rmb_attach; the frame's colour targets,
 * the present slots and the pipelines follow at the next frame. While
 * it is on metal_colorspace leaves the layer's colour space alone.
 */
void rmb_hdr_set(int active);

/*
 * A pipeline of the float16 path could not be built (rmb_fmt_pipe, the
 * present's): r_hdr is off until the next renderer start (vid_restart),
 * which tries it again (FIX133), said once on stderr by the
 * caller. It takes effect through the next rmb_hdr_set, between frames,
 * the way a live r_hdr 0 does; the frame that failed is not presented.
 */
void rmb_hdr_fail(void);

/* rmb_hdr_fail was called: rmb_hdr_set(1) then leaves the path off */
int rmb_hdr_failed(void);

/*
 * Clears rmb_hdr_fail's flag. Only rmb_resources_close calls it, after it
 * has emptied the caches that remember the failure, so the flag and the
 * caches reset together (FIX133); a detach and an attach keep both.
 */
void rmb_hdr_retry(void);

/* the float16 path is in force on the layer (the colour targets are RM_FMT_RGBA16F) */
int rmb_hdr_on(void);

/* metal_hdr_info's line (rm_hdr_info_format), from the layer's state now; 1 when it fits */
int rmb_hdr_info(char *buf, size_t len);

/*
 * TASK196 (HD1): the display's headroom now and its potential, read from
 * the screen the window is on (macOS, iOS and iPadOS 16), each below 0
 * when it is unavailable (no screen yet; always on tvOS and visionOS).
 */
void rmb_hdr_headroom(float *now, float *potential);

/* the peak in force (mtl_hdr_peak; below 1.0 is 1.0) for the tone map and the present, from the next pass that uses it */
void rmb_hdr_peak_set(float peak);

/*
 * The tone map (rm_fragment_tonemap, common/mtl_hdr_math.h) over the
 * rectangle (x, y, w, h) of the float16 frame target, in pixels from its
 * top left, in place at the Retro pass's seat (rmb_retro_pass): the end of
 * the 3D view, before the 2D layer. 0, the frame untouched, off the
 * float16 path, outside a frame, for an empty rectangle or when the
 * pipeline did not build (rmb_hdr_fail).
 */
int rmb_tonemap_pass(int x, int y, int w, int h);

/*
 * FIX533: a copy of the frame as it is now, the finished view with no 2D
 * over it, for the frames of an open menu (rm_hold.h). _take makes it, and
 * is 0 when it could not; _show puts it into this frame; _held is 1 while
 * there is one of this frame's size and format whose scene the GPU has not
 * failed to draw; _busy while the GPU has not finished that scene; _drop
 * frees it.
 */
int rmb_keep_take(void);
int rmb_keep_show(void);
int rmb_keep_held(void);
int rmb_keep_busy(void);
void rmb_keep_drop(void);

/*
 * metal_hdr_probe: asks for the pixel (x, y) of the next drawable that is
 * presented (held to its size), read after the present wrote it; a
 * negative x or y cancels. rmb_hdr_probe_take gives it once read: 1 with
 * the drawable's pixel format (fmt), the pixel read and its 8 bytes (an
 * RGBA16Float pixel; the first 4 of a BGRA8Unorm one), 0 while there is none.
 */
void rmb_hdr_probe_ask(int x, int y);
int rmb_hdr_probe_take(int *fmt, int *x, int *y, unsigned char px[8]);

#ifdef __OBJC__
#import <Metal/Metal.h>

/*
 * The pipeline to draw with into a colour target of the format in force:
 * ps itself on the stock path; on the float16 path its variant with every
 * BGRA8Unorm colour attachment made RGBA16Float, built at its first use
 * from the descriptor rmb_new_render_pipe kept (rmb_resource.m). When the
 * variant cannot be built it says so once, turns the float16 path off
 * (rmb_hdr_fail) and returns nil, never ps (a BGRA8Unorm pipeline is never
 * bound to an RGBA16Float target, FIX133), for every later ask of that
 * frame too: the draw is skipped, that frame is not presented, and the
 * next frame is stock. nil for a nil ps.
 */
id<MTLRenderPipelineState> rmb_fmt_pipe(id<MTLRenderPipelineState> ps);

/*
 * rmb_fmt_pipe(ps) bound to enc: 1, or 0 with nothing bound (no enc, no
 * ps, or its float16 variant was not built), when the caller skips the
 * draw. Every draw of a rmb_new_render_pipe pipeline binds it through here
 * (tests/check-ref-metal.sh).
 */
int rmb_fmt_bind(id<MTLRenderCommandEncoder> enc, id<MTLRenderPipelineState> ps);

/* newRenderPipelineStateWithDescriptor:error:, keeping a copy of d for rmb_fmt_pipe when it draws into BGRA8Unorm */
id<MTLRenderPipelineState> rmb_new_render_pipe(MTLRenderPipelineDescriptor *d, NSError **e);

/* the float16 path's present (rm_fragment_present_hdr) and SDR readback (rm_fragment_hdr_read), built at first use */
id<MTLRenderPipelineState> rmb_present_hdr_pipe(void);
id<MTLRenderPipelineState> rmb_hdr_read_pipe(void);

/* the tone map's pipeline (rm_fragment_tonemap into RGBA16Float, HD3), built at first use */
id<MTLRenderPipelineState> rmb_tonemap_pipe(void);
/* r_water_ripple (TASK382), built at its first use */
id<MTLRenderPipelineState> rmb_ripple_pipe(void);
/* r_rt_mood (TASK446), built at its first use */
id<MTLRenderPipelineState> rmb_mood_pipe(void);
/* r_bloom (TASK425): one of RMB_BLOOM_* (rmb_internal.h), built at its first use */
id<MTLRenderPipelineState> rmb_bloom_pipe(int which);
#endif

/* Waits (bounded) for the frames on the GPU and releases the layer and the targets. */
void rmb_detach(void);

/* Counts an object the front end makes or releases (the SDL Metal view). */
void rmb_ledger_note(rm_obj_kind_t kind, int created);

/* Detaches, releases the device and the queue; fills the final counters. */
void rmb_close(rmb_stats_t *stats, rm_ledger_t *ledger);

/* Sets the layer's displaySyncEnabled (r_vsync), or keeps it for the next layer. */
void rmb_set_vsync(int on);
/* The layer's displaySyncEnabled read back, or the value kept without a layer (IsVSyncActive). */
int rmb_vsync(void);

/* The counters so far. */
void rmb_stats(rmb_stats_t *stats, rm_ledger_t *ledger);

/* Only the frames ended and the frames among them without a drawable: the presented-rate sample (TASK161). */
void rmb_rate_counts(unsigned long *frames, unsigned long *no_drawable);

/*
 * The GPU's own time for the frames drawn (TASK374, "optimize speed"): the
 * time in which at least one of the renderer's command buffers was on the
 * GPU, by Metal's GPUStartTime and GPUEndTime. Buffers of one frame and of
 * the next overlap there, so it is the union of their times and not the sum.
 * rm_busy_add takes them as they complete; frame: it was a frame's last one
 * for its drawing, and at is busy as it was then, so frames and at go
 * together. Seconds.
 */
typedef struct
{
	double busy, last;      /* the time so far, and the latest end */
	double at;
	unsigned long frames;
} rm_busy_t;

void rm_busy_add(rm_busy_t *b, double start, double end, int frame);

/*
 * While on, each frame's drawing is committed apart from its copy to the
 * drawable, whose time can hold a wait for the display, and only the
 * drawing and what it needs is counted. Turned on, the count starts from 0.
 */
void rmb_busy_set(int on);
int rmb_busy_on(void);
void rmb_busy_read(unsigned long *frames, double *ms);

/*
 * Takes a frame slot and a command buffer, sizes the targets to w by h
 * (the mode's size, rm_frame_size) and the layer's drawable to dw by dh
 * (the window's pixels; w by h when either is not positive), making again
 * only what rm_frame_remake names, and opens the frame's first pass,
 * colour only: cleared to clear_rgba, or to black when it is NULL
 * (rm_color_load). This is gl1's R_Clear at the end of RI_BeginFrame,
 * with the shim's black for a frame gl1 does not clear. 0 when the frame
 * is skipped.
 */
int rmb_frame_begin(int w, int h, int dw, int dh, const float *clear_rgba);

/*
 * The insets of the drawable's safe rectangle (tvOS and visionOS, TASK147),
 * read by the present of each frame: the frame is blitted into the
 * rectangle and the rest of the drawable is cleared black. All 0 (the
 * default) is the whole drawable; a negative value is taken as 0.
 */
void rmb_present_inset_set(const rm_inset_t *in);

/*
 * Where viddef lies in the frame (rm_layout_t's place, TASK352): each 2D
 * draw from here on has that rectangle for its viewport and its scissor.
 * NULL or all 0 (the default) is the whole frame.
 */
void rmb_2d_place_set(const rm_inset_t *place);

/* r_2d_brightness (TASK382): the colour of each 2D draw from here on times scale (rm_2d_bright), 1 the default */
void rmb_2d_bright_set(float scale);

/*
 * Ends the open pass and opens the 3D pass on the colour target and its
 * depth32Float_stencil8 attachment: colour loaded, depth cleared to 1,
 * stencil to stencil (gl1's R_Clear: 1 with stencil shadows, N8; else
 * 0). 0 when there is no open frame.
 */
int rmb_pass_3d(int stencil);

/*
 * Multisampling (rmb_msaa.m, TASK360). rmb_msaa_counts: the sample counts of
 * the GPU, bit n for n. rmb_msaa_open, as the renderer starts: the 3D pass's
 * pipelines for so many samples; 0 when one was not built, said on stderr.
 * rmb_msaa_next: the 3D pass opened next has so many samples (0: none), and is
 * resolved into the frame when it ends. Its targets are made there and kept
 * until rmb_msaa_drop; one that cannot be made leaves the pass as without
 * samples. rmb_msaa_failed: 1 after either of the two failed.
 */
unsigned rmb_msaa_counts(void);
int rmb_msaa_open(int samples);
void rmb_msaa_close(void);
void rmb_msaa_next(int samples);
void rmb_msaa_drop(void);
int rmb_msaa_failed(void);

/* Ends the 3D pass and opens the 2D pass: colour loaded, no depth. */
int rmb_pass_2d(void);

/*
 * TASK184 (PM2): the Retro post-process over the rectangle (x, y, w, h)
 * of the frame's colour target, in pixels from its top left: the open
 * pass ends and the rectangle is written back quantized to RGB565 with
 * the 4 x 4 dither, through the output filter of the board (MTL_RETRO_*;
 * common/mtl_retro_math.h) and to the power expo (1: none), with no copy
 * of it (TASK201): in place through framebuffer fetch with the filter
 * off, else in two passes through a scratch target. The rectangle is
 * clipped to the target. 0, the frame untouched, outside a frame, for an
 * empty rectangle or when a pipeline did not build.
 */
int rmb_retro_pass(int x, int y, int w, int h, int board, float expo);

/*
 * r_water_ripple (TASK382): the rectangle of the frame rippled in place
 * (rm_fragment_ripple) at time seconds, through a copy of it. 0, the frame
 * untouched, as rmb_retro_pass.
 */
int rmb_ripple_pass(int x, int y, int w, int h, float time);

/*
 * r_rt_mood (TASK446; common/mtl_mood_math.h): the rectangle of the frame
 * with the mood (rm_fragment_mood), each pixel from itself through a copy
 * of the rectangle. 0, the frame untouched, as rmb_retro_pass.
 */
int rmb_mood_pass(int x, int y, int w, int h, float strength);

/*
 * r_bloom (TASK425; common/mtl_bloom_math.h), what gives light in the view.
 * rmb_glow_keep, with what is opaque in the view drawn and nothing that is
 * translucent: keeps a copy of the view's depth; the view's pass goes on.
 * rmb_glow_begin, with every draw of the view made and its pass still open,
 * closes it and opens one into a picture of the view's size, black, over
 * that copy. The 3D draws from there to rmb_glow_end are the sources and
 * what lies over them, in the view's order; they test and write the copy as
 * the view's draws did the view's depth, which is not touched. vp is the
 * rectangle the view is drawn in and jitter the pixels a scaler's jitter
 * moved it by. 0, nothing opened, outside a view's pass, without the memory,
 * or with no depth kept since the last one.
 */
int rmb_glow_keep(void);
int rmb_glow_begin(const rm_viewport_t *vp, const float *jitter);
void rmb_glow_end(void);

/* while on, a draw of the sources' pass is a cover: black, with its own blend and its alpha (mtl_bloom_cover), so it takes of the light behind it what it hides */
void rmb_glow_cover(int on);

/* the halo of the last rmb_glow_begin's sources, in the rectangle of the
 * frame the view is shown in, strength (mtl_bloom_strength) times: their
 * shares go into a pyramid of small pictures (a quarter of the view and
 * down), come back up added, and the sum is added to the frame in linear
 * light, in place where the device reads its framebuffer and through a copy
 * elsewhere. A pixel that gets no light keeps its value. 0, the frame
 * untouched, as rmb_retro_pass, and with no sources drawn since the last
 * one, for a view too small for one picture or a strength of 0.
 */
int rmb_bloom_pass(int x, int y, int w, int h, float strength);

/* the bloom's pictures given back, when the player has it off */
void rmb_bloom_drop(void);

/*
 * Reads the colour target into bgra (rows top down, w * 4 bytes each,
 * w and h from rmb_target_size); len is the size of bgra. Inside a frame
 * it reads what was drawn so far, outside one the last frame. Returns 0
 * (nothing written) when the frame is skipped, there is no target, no
 * pass has written the target since it was made, bgra is too small or
 * the GPU did not finish within its wait.
 */
int rmb_read(unsigned char *bgra, size_t len);

/* The size of the colour target, 0 0 without one. */
void rmb_target_size(int *w, int *h);

/*
 * FIX521: 1 from rmb_frame_begin to rmb_frame_end of a frame that is
 * drawn; 0 in one that is skipped (rmb_frame_begin gave 0) and outside a
 * frame.
 */
int rmb_frame_drawing(void);

/*
 * TASK126 slice 6, review round 1: the smallest frame number a frame
 * that hands out its compute command buffer from now on can carry
 * (rmb_frame_compute's): the open frame's while it can still hand it
 * out, else the next frame's. Every frame numbered below it was encoded
 * before the call.
 */
unsigned long rmb_frame_next(void);

/*
 * Blits the frame to the drawable when there is one (at rm_present_region,
 * the rest of a larger drawable cleared to black), presents and commits.
 */
void rmb_frame_end(void);

/*
 * gl1's mid-frame colour clear (RI_SetPalette clears to 0, 0, 0, 0): the
 * open pass is ended and a colour-only pass cleared to rgba opened.
 */
void rmb_clear(const float *rgba);

/* ---- rmb_resource.m: textures, samplers, pipelines ---------------------------- */

/* The staging ring all texture uploads go through (section 3). */
#define RMB_STAGING_BYTES (64u << 20)
/*
 * The longest texture side an upload may have. Metal aborts the process
 * (a failed descriptor assertion, not an error) on a side above the
 * device's maximum, which is 16384 on every family from the apple5 floor
 * on; gl1 on real GL answers GL_INVALID_VALUE instead. 16384 and not the
 * shim's 8192: it is the device's own limit, so nothing a GL driver on
 * this hardware takes is refused, and the staging ring bounds the other
 * side (16384 by 1024 is the whole ring).
 */
#define RMB_MAX_TEXTURE_SIDE 16384
/* Texture ids run from 1 to RMB_MAX_TEXTURES - 1; 0 is none. */
#define RMB_MAX_TEXTURES 4096

/* The sampler classes of gl1's images, each in a repeat and a clamp form. */
typedef enum
{
	RMB_SMP_MIP,        /* mipmapped: gl_texturemode's min and mag filter, r_anisotropic */
	RMB_SMP_FLAT,       /* no mipmaps: gl_texturemode's mag filter for both */
	RMB_SMP_NEAREST,    /* r_nolerp_list, r_2D_unfiltered, r_videos_unfiltered */
	RMB_SMP_LIGHTMAP,   /* gl1's lightmaps: GL_LINEAR for both whatever gl_texturemode says (LM_UploadBlock), no mipmaps */
	RMB_SMP_CLASSES
} rmb_smp_t;

#define RMB_SAMPLER(cls, clamp) ((cls) * 2 + ((clamp) ? 1 : 0))

/*
 * gl1's filter state of one image as a sampler (repeat form): at load
 * (R_LoadPic) an image on r_nolerp_list, or a pic under r_2D_unfiltered,
 * is GL_NEAREST, mipmapped or not; after a mode change (R_TextureMode,
 * mode_change 1) a mipmapped image takes the mode whatever the lists
 * say, and only one without mipmaps stays GL_NEAREST.
 */
int rm_image_sampler(int mipmapped, int nolerp, int mode_change);

/*
 * r_scale8bittextures, as gl1 takes it (R_LoadPic): the factor an 8-bit
 * image that is not in the scrap is scaled up by with scale2x or scale3x,
 * 1 when the cvar is off, else 2, or 3 for a lerped image on a target at
 * least 720 pixels high. rm_scale8_dims answers 1 with the scaled sides
 * when w and h are positive, the scale is 2 or 3 and w * h * scale * scale
 * fits an int (gl1's own check, ERR_DROP there), else 0 with both sides 0.
 */
int rm_scale8_factor(int enabled, int nolerp, int height);
int rm_scale8_dims(int w, int h, int scale, int *ow, int *oh);

/*
 * The decision R_LoadPic takes for an 8-bit image outside the scrap:
 * RM_SCALE8_DROP (the scaled sides overflow an int; both sides 0),
 * RM_SCALE8_UNSCALED (the cvar is off, or the scaled picture passes
 * staging_limit bytes: sides w and h) or RM_SCALE8_SCALED (sides sw and sh,
 * the scale is sw / w).
 */
#define RM_SCALE8_DROP 0
#define RM_SCALE8_UNSCALED 1
#define RM_SCALE8_SCALED 2
int rm_scale8_plan(int enabled, int nolerp, int height, int w, int h,
		size_t staging_limit, int *sw, int *sh);

/*
 * metal_2d_sharp: 1 when a 2D picture drawn with sampler smp takes the
 * sharp-bilinear coordinate (mtl_sharp_coord), that is when the cvar is
 * exactly 1 and the sampler is the unmipmapped filtered class, flat_linear
 * saying gl_texturemode's magnification filter is linear. A nearest
 * sampler, a mipmapped one and an index outside the table take 0.
 */
int rm_2d_sharp(float cvar, int smp, int flat_linear);

/*
 * metal_colorspace (TASK121): 1 when the layer is tagged sRGB, that is when
 * the cvar is exactly 1; 0 (untagged) for every other value, a value that
 * is not finite included.
 */
int rm_colorspace_mode(float cvar);

/*
 * r_hdr (TASK196, HD2; docs/plans/hdr-output.md): 1 when the cvar is
 * exactly 1; 0 for every other value, a value that is not finite included.
 */
int rm_hdr_mode(float cvar);

/* metal_hud (TASK334): 1 when the cvar is exactly 1; 0 for every other value, a value that is not finite included */
int rm_hud_mode(float cvar);

/* the float16 path is taken: r_hdr's mode on, and not under Retro, a 16-bit SDR look (the plan's H5) */
int rm_hdr_active(int mode, int retro);

/* the colour targets' pixel format: RM_FMT_RGBA16F on the float16 path, RM_FMT_BGRA8 (stock) otherwise */
#define RM_FMT_BGRA8 80     /* MTLPixelFormatBGRA8Unorm */
#define RM_FMT_RGBA16F 115  /* MTLPixelFormatRGBA16Float */
#define RM_FMT_RGBA16 110   /* MTLPixelFormatRGBA16Unorm */
int rm_hdr_format(int active);

/*
 * A ray-traced light's texture and the limit of its channels (TASK196,
 * HD6; mtl_light_clamp): RM_FMT_RGBA16 and exactly 1 on the stock path,
 * RM_FMT_RGBA16F and RM_HDR_LIGHT_MAX on the float16 path. The light is an
 * encoded value, as the lightmap is: 16 decodes to some 690 times SDR
 * white, past any peak (r_hdr_peak's 16), and keeps the additive passes
 * over it far from float16's infinity. Exact in float16.
 */
#define RM_HDR_LIGHT_MAX 16.0f
int rm_hdr_light_format(int active);
float rm_hdr_light_max(int active);

/*
 * A present slot's target (FIX51) is kept for the next frame only at the
 * frame's size and the colour format in force: a size or a format change
 * drops every slot, so a live switch back to r_hdr 0 draws into BGRA8 again.
 */
int rm_hdr_slot_keep(int fmt, int w, int h, int want_fmt, int want_w, int want_h);

/*
 * the note of a MetalFX scaler the GPU will not make in colour format fmt (HD4):
 * RM_FX_NOTE_HDR for RM_FMT_RGBA16F (MetalFX is off under r_hdr 1), RM_FX_NOTE_UNMADE otherwise
 */
int rm_hdr_fx_note(int fmt);

/*
 * metal_hdr_info's line (without a newline): the layer's pixel format
 * (fmt, an RM_FMT_* or another MTLPixelFormat by number), its colour
 * space's name (cs, NULL for none), the EDR property, and the display's
 * headroom now and its potential, each "unavailable" when below 0 or not
 * finite, then its reference headroom (HD1), "unavailable" as those and
 * "none" below 1.0 (no reference mode). 1 when it fits; 0, with buf
 * empty, when it does not.
 */
int rm_hdr_info_format(int fmt, const char *cs, int edr, float now, float potential, float reference,
		char *buf, size_t len);

/*
 * TASK196 (HD1): the screen's headroom readings as rmb_hdr_read takes
 * them from NSScreen or UIScreen (screen 0 when the window's screen was
 * not found; the values as the screen gave them otherwise). Each is -1,
 * unavailable, when there is no screen or the value is not finite or is
 * below 0. The headroom now and its potential are at least 1.0 (SDR
 * white: below it is 1.0, and a potential of 1.0 is no extended range);
 * the reference is 0, none, below 1.0 (the screen has no reference mode).
 * Each is held to RM_HDR_HEADROOM_MAX, and the headroom now to the
 * potential when the potential is read.
 */
#define RM_HDR_HEADROOM_MAX 1024.0f
void rm_hdr_headroom_take(int screen, double now, double potential, double reference,
		float *out_now, float *out_potential, float *out_reference);

/*
 * TASK196 (HD3): the report line printed on a live change of r_hdr or
 * r_hdr_peak (without a newline): "off"; "on, shown at SDR" with the
 * reason when the headroom now is unavailable, or is not above 1.0 on a
 * display whose potential is not read above 1.0 (HD1: macOS raises the
 * headroom now only once an EDR layer is on screen); else
 * "on" with the peak in force (mtl_hdr_peak of cvar and now), the cvar
 * and the headroom now and its potential. 1 when it fits; 0, with buf
 * empty, when it does not.
 */
int rm_hdr_report(int active, float cvar, float now, float potential, char *buf, size_t len);

/* 1 where r_hdr 1 shows above SDR white, by the headroom now and the potential: rm_hdr_report's "on" with a peak (FIX558) */
int rm_hdr_range(float now, float potential);

/* metal_hdr_info's second line: the peak in force, r_hdr_peak and the headroom now; as rm_hdr_report */
int rm_hdr_peak_line(float cvar, float now, char *buf, size_t len);

/*
 * FIX259: the display's potential headroom as r_hdr_headroom holds it: the reading when it is finite and
 * not below 0 (1.0 is "no extended range", above 1.0 is what the menu turns HDR on for), else -1 for no
 * reading. _text is that value as the cvar's string; 1 when it fits, 0, with buf empty, when it does not.
 */
float rm_hdr_headroom_value(float potential);
int rm_hdr_headroom_text(float potential, char *buf, size_t len);

/* a float16 (IEEE 754 binary16) from its bits, the subnormals, infinities and NaN included */
float rm_hdr_half(unsigned short h);

/*
 * metal_hdr_probe's line: the pixel (x, y) of the drawable, its format
 * (RM_FMT_RGBA16F: px is 8 bytes, four little-endian float16; RM_FMT_BGRA8:
 * 4 bytes, b g r a; any other: not read) and its four values, and whether
 * a colour component is above SDR white (1.0). As rm_hdr_report.
 */
int rm_hdr_probe_format(int fmt, int x, int y, const unsigned char *px, char *buf, size_t len);

/*
 * metal_hdr_probe's two arguments: 1 with x and y each a whole decimal
 * number held to [0, INT_MAX] (a negative one is 0, a huge one INT_MAX,
 * which the probe then holds to the drawable's size); 0, x and y left
 * as they are, when either is missing or not a whole number.
 */
int rm_hdr_probe_args(const char *xs, const char *ys, int *x, int *y);

/*
 * A pending metal_hdr_probe wait (a frame count, 0 for none) is ended, as the
 * renderer is shut down: 1 when one was pending, 0 otherwise; *wait is 0 after.
 */
int rm_hdr_probe_cancel(int *wait);

/*
 * The probe's generation and state in one word (rmb_encode.m keeps it in
 * one atomic and compares and swaps the whole word), so a completion
 * from before a re-ask never matches the new probe's word: state in the
 * low 2 bits, generation (30 bits, wrapping) above.
 */
#define RM_PROBE_IDLE 0      /* nothing asked */
#define RM_PROBE_ASKED 1     /* asked, waiting for a present */
#define RM_PROBE_COPYING 2   /* its copy on the GPU */
#define RM_PROBE_READ 3      /* the copy's command buffer completed */

static inline unsigned
rm_probe_word(unsigned gen, int state)
{
	return ((gen & 0x3fffffffu) << 2) | ((unsigned)state & 3u);
}

static inline unsigned
rm_probe_gen(unsigned w)
{
	return w >> 2;
}

static inline int
rm_probe_state(unsigned w)
{
	return (int)(w & 3u);
}

/* a new ask (arm) or a cancel: the next generation, asked or idle */
static inline unsigned
rm_probe_ask_word(unsigned w, int arm)
{
	return rm_probe_word(rm_probe_gen(w) + 1u, arm ? RM_PROBE_ASKED : RM_PROBE_IDLE);
}

/*
 * Loads ref_metal.metallib from dir and builds the 2D pipeline table and
 * the samplers. 0 with err filled on failure.
 */
int rmb_resources_open(const char *dir, char *err, size_t errlen);
void rmb_resources_close(void);

/* Rebuilds the sampler table between frames: min 0 to 5, mag_linear, anisotropy 0 (off) or 1 to 16. */
void rmb_samplers_set(int min, int mag_linear, int aniso);

/*
 * Writes w by h rgba8 texels (rows top down, tightly packed) into
 * texture id, making it (or making it again at another size) first;
 * with mipmapped the mip chain is generated. id 0 takes a free id.
 * Returns the id, 0 when the size check refuses the upload or an
 * allocation fails (counted as an upload skip; nothing is written).
 * Every 0 also frees the id passed in (its texture is gone), so on 0
 * the caller forgets its id and no id is lost.
 * opaque forces alpha 255 (gl1's solid internal format on the shim).
 */
int rmb_texture_upload(int id, const unsigned char *rgba, int w, int h, int mipmapped, int opaque);
void rmb_texture_free(int id);

/* Counts an upload the front end refused by rm_upload_bytes before converting it. */
void rmb_upload_refused(void);

/* One 2D vertex: the shim's layout (float4 position, float2 uv, float4 colour). */
typedef struct
{
	float pos[4];
	float uv[2];
	float pad[2];
	float color[4];
} rmb_vert2d_t;

/*
 * Draws a fan of n vertices (gl1's GL_TRIANGLE_FAN quads) with 2D
 * pipeline pipe, texture tex (0 for the untextured pipelines) and
 * sampler smp, in the open pass, at the full-target viewport, with mvp
 * (column-major) on every vertex. 0 when the draw is skipped (counted).
 * sharp 1 samples the texture with the sharp-bilinear coordinate
 * (mtl_sharp_coord, metal_2d_sharp); the caller decides it per picture
 * with rm_2d_sharp, and 0 is the plain sampler.
 */
int rmb_draw_2d(int pipe, int tex, int smp, int sharp, const rmb_vert2d_t *v, int n, const float *mvp);

/*
 * The same for nquads quads of 4 vertices each (a batch of gl1's
 * R_Buffer2DQuad, one draw). 0 when the draw is skipped (counted), or
 * nquads is outside 1 to RM_BATCH_QUADS.
 */
#define RM_BATCH_QUADS 1024
int rmb_draw_2d_quads(int pipe, int tex, int smp, int sharp, const rmb_vert2d_t *v, int nquads, const float *mvp);

/* ---- the 3D pass (rmb_resource.m, rmb_encode.m, N4) ------------------------------ */

/* The 3D pipeline states InitContext builds beside the 2D table (section 4). */
typedef enum
{
	RM_PIPE_WORLD_TEX,      /* world_tex: the diffuse texel alone (r_fullbright, gl1's GL_REPLACE) */
	RM_PIPE_COLOR_BLEND,    /* color: an untextured colour, blended (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA) */
	RM_PIPE_WORLD_LM,       /* world_lm: the diffuse texel times the lightmap slice's (gl1's two units, N5) */
	RM_PIPE_WORLD_TEXC,     /* world_tex with a colour: GL_MODULATE of the colour and the texel (warped water, N6) */
	RM_PIPE_WORLD_TEXC_BLEND,   /* the same blended (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA): translucent surfaces */
	RM_PIPE_ALIAS,          /* alias: the vertex colour times the skin texel (gl1's GL_MODULATE, N7) */
	RM_PIPE_ALIAS_BLEND,    /* the same blended: RF_TRANSLUCENT */
	RM_PIPE_ALIAS_SHELL,    /* alias, untextured: the vertex colour alone (RF_SHELL_*) */
	RM_PIPE_ALIAS_SHELL_BLEND,  /* the same blended */
	RM_PIPE_ALIAS_ATEST,    /* alias with gl1's alpha test (GL_GREATER 0.666): a sprite of alpha 1 (N8) */
	RM_PIPE_ALIAS_SHELL_ADD,    /* alias, untextured, blended GL_ONE, GL_ONE: the flash blobs (gl1_flashblend, N8) */
	RM_PIPE_PARTICLE,       /* particle: the vertex colour, a smooth point's coverage on its alpha, blended (N9) */
	RM_PIPE_WORLD_LIT,      /* world_lm with the dynamic lights for each pixel (r_pixel_dlights, TASK382) */
	RM_PIPE_ALIAS_GLOW,     /* alias, the colour times the glow picture's texel, added by its alpha (GL_SRC_ALPHA, GL_ONE; TASK424) */
	RM_PIPE_3D_COUNT
} rm_pipe3d_t;

/* The depth-stencil states of the 3D pass built beside them. */
typedef enum
{
	RMB_DS_NONE,            /* no depth test, no writes (R_PolyBlend's glDisable(GL_DEPTH_TEST)) */
	RMB_DS_LEQUAL_WRITE,    /* gl1's glDepthFunc(GL_LEQUAL), glDepthMask(GL_TRUE) */
	RMB_DS_LEQUAL,          /* the same without writes: gl1's glDepthMask(GL_FALSE) for the translucent entities (N7) */
	/*
	 * LEQUAL with writes and gl1's stencil shadow test (N8):
	 * glStencilFunc(GL_EQUAL, 1, 2), glStencilOp(GL_KEEP, GL_KEEP, GL_INCR),
	 * the write mask GL's default; the reference 1 is set with the draw
	 */
	RMB_DS_STENCIL_SHADOW,
	RMB_DS_COUNT
} rmb_ds_t;

/* RMB_DS_STENCIL_SHADOW's reference and masks: gl1's glStencilFunc(GL_EQUAL, 1, 2) and GL's write mask */
#define RM_SHADOW_STENCIL_REF 1u
#define RM_SHADOW_STENCIL_READ_MASK 2u
#define RM_SHADOW_STENCIL_WRITE_MASK 0xffu

/* Static buffer ids run from 1 to RMB_MAX_BUFFERS - 1; 0 is none. */
#define RMB_MAX_BUFFERS 16

/*
 * A private buffer holding the bytes of data (1 to RMB_STATIC_MAX_BYTES),
 * written through the upload command buffer, so the next frame reads it.
 * Its id, 0 when the size is refused or an allocation fails.
 */
int rmb_buffer_static(const void *data, size_t bytes);
void rmb_buffer_free(int id);

/*
 * Draws count indices of the static vertex buffer vbuf (rm_wvert_t), the
 * indices copied into the frame ring, as triangles with the world_tex
 * pipeline, depth LEQUAL with writes, texture tex and sampler smp, mvp
 * (column-major) on every vertex, in viewport vp, culling GL's front
 * faces when cull is set (gl1's glCullFace(GL_FRONT)). Only inside the 3D
 * pass. 0 when the draw is skipped (counted).
 */
int rmb_draw_world(int vbuf, const unsigned *idx, unsigned long count, int tex, int smp,
		const float *mvp, const rm_viewport_t *vp, int cull);

/*
 * Draws a fan of n float3 positions (xyz) in one colour rgba with the
 * blended color pipeline and no depth test, as gl1's R_PolyBlend does;
 * the rest as rmb_draw_world. 0 when the draw is skipped (counted).
 */
int rmb_draw_color(const float *xyz, int n, const float *rgba, const float *mvp,
		const rm_viewport_t *vp, int cull);

/* ---- the lightmap array (rmb_resource.m, rmb_encode.m, N5) ------------------------ */

/*
 * A new texture2d_array of slices slices of RM_LM_WIDTH by RM_LM_HEIGHT
 * rgba8 texels (private, no mipmaps), its contents undefined until
 * rmb_texture_region writes them. Its id, 0 (nothing taken) when
 * rm_lm_slices_ok refuses the count or an allocation fails.
 */
int rmb_texture_array(int slices);

/*
 * Writes the w by h texels at rgba (rows stride bytes apart) to (x, y) of
 * slice slice of the array texture id, through the staging ring and the
 * upload command buffer, so the next draw reads them; a frame command
 * buffer that already drew with id is split first, its pass reopened (a
 * 3D pass with its depth and stencil kept), or in a multisampled pass the
 * texture is made anew, under the same id. 0 when the region is not
 * inside the texture (rm_region_ok), stride is below w * 4 or the ring
 * has no room: counted as an upload skip, nothing written, the texture
 * and its id kept (the region holds what it held).
 */
int rmb_texture_region(int id, int slice, int x, int y, int w, int h, const unsigned char *rgba, long stride);

/*
 * A region of a texture of tw by th texels and tslices slices: slice
 * below tslices, w and h at least 1, inside the texture (no overflow).
 * The back end's own check, against the texture it writes.
 */
int rm_region_ok(long tw, long th, long tslices, long slice, long x, long y, long w, long h);

/*
 * How the in-frame split reopens the pass it ended (rmb_encode_split):
 * after a 3D pass, at once, a 3D pass with colour, depth and stencil
 * loaded (the ended pass stores them), so the draws after the write test
 * the depth the draws before it wrote; otherwise nothing, and the next
 * 2D draw opens a 2D pass that loads the colour (N2's behaviour).
 */
typedef enum
{
	RM_REOPEN_NONE,
	RM_REOPEN_3D_KEEP
} rm_reopen_t;

rm_reopen_t rm_split_reopen(int pass_open, int pass_depth);

/*
 * The world_lm draw: as rmb_draw_world, with the lightmap array lmtex,
 * the slice of every surface of the draw, and gl1's lightmap unit:
 * env (rm_lm_env) and the GL_RGB_SCALE of GL_COMBINE.
 */
typedef struct
{
	int tex, smp;           /* the diffuse texture and its sampler */
	int lmtex, slice;       /* the lightmap array and the slice */
	int env;                /* MTL_LM_MODULATE, MTL_LM_REPLACE, MTL_LM_COMBINE */
	float scale;            /* GL_RGB_SCALE of GL_COMBINE: 1, 2 or 4 */
	int filter;             /* metal_lightmap_filter: 0 bilinear, 1 bicubic (the static draw only; 0 for the batched) */
} rmb_lm_draw_t;

int rmb_draw_world_lm(int vbuf, const unsigned *idx, unsigned long count, const rmb_lm_draw_t *d,
		const float *mvp, const rm_viewport_t *vp, int cull);

/* ---- vertices made per frame (rmb_encode.m, N6) ------------------------------------- */

/* What a frame-made world draw does with its texture. */
typedef enum
{
	RM_DYN_TEX,         /* world_tex: the texel alone (GL_REPLACE: sky, r_fullbright flowing surfaces) */
	RM_DYN_TEXC,        /* the texel times a colour (GL_MODULATE: opaque warped water) */
	RM_DYN_TEXC_BLEND,  /* the same, blended over the target (translucent surfaces) */
	RM_DYN_LM,          /* world_lm: the lightmapped flowing surfaces (lm fields of rmb_lm_draw_t) */
	RM_DYNS
} rm_dyn_t;

/*
 * The vertices and indices of one frame-made draw go to the frame ring, so
 * a batch is bounded: at most RM_DYN_MAX_VERTS vertices and RM_DYN_MAX_INDICES
 * indices (a fan of n vertices is 3 * (n - 2) of them).
 */
#define RM_DYN_MAX_VERTS 4096
#define RM_DYN_MAX_INDICES (3 * RM_DYN_MAX_VERTS)

typedef struct
{
	int kind;               /* rm_dyn_t */
	int tex, smp;           /* the diffuse texture and its sampler */
	float color[4];         /* RM_DYN_TEXC, RM_DYN_TEXC_BLEND */
	int nowrite;            /* tests the depth and does not write it (a translucent brush entity) */
	int refract;            /* r_refract (TASK439), RM_DYN_TEXC_BLEND: MTL_RFR_GLASS, _WATER or _FLOW where the face bends what is
	                           behind it, in a view whose copies were made (rmb_gbuf_set_refract); else and with 0 the stock draw */
	rmb_lm_draw_t lm;       /* RM_DYN_LM: lmtex, slice, env and scale are used; the diffuse is tex and smp above */
} rmb_dyn_t;

/* the dynamic lights of the lightmapped draws from here on (r_pixel_dlights, TASK382), in the draws' own space */
#define RM_PLIGHTS 32

typedef struct rm_plights_s
{
	float eye[4];
	float count, gamma, pad[2];     /* gamma: vid_gamma, which the lightmaps have */
	float light[RM_PLIGHTS][4];     /* the place from the eye, and the intensity */
	float color[RM_PLIGHTS][4];
} rm_plights_t;

/* NULL or a count of 0: none, and the stock pipeline. Never in the G-buffer's raster, whose light is resolved later */
void rmb_draw_lights(const rm_plights_t *l);

/* gl_zfix, GL's polygon offset 0.05, 1: 1 for the 3D draws from here on, 0 for none */
void rmb_depth_offset(int on);

/*
 * Draws nv vertices and ni indices (into them) made this frame, as
 * triangles with depth LEQUAL and writes, in viewport vp with mvp (as
 * rmb_draw_world); the blended kind has gl1's glBlendFunc. 0 when the
 * draw is skipped (counted): no vertex, nv or ni above their bounds, an
 * index not below nv, a kind outside rm_dyn_t, a texture missing, or no
 * room in the frame ring.
 */
int rmb_draw_world_dyn(const rm_wvert_t *v, unsigned nv, const unsigned *idx, unsigned long ni,
		const rmb_dyn_t *d, const float *mvp, const rm_viewport_t *vp, int cull);

/* ---- alias models and the view weapon (rmb_encode.m, N7) ---------------------------- */

/*
 * The cull modes a 3D draw takes (the cull argument of the draws above):
 * none (r_cull 0), GL's front faces (gl1's glCullFace(GL_FRONT)) and its
 * back faces (the mirrored view weapon, glCullFace(GL_BACK)).
 */
#define RMB_CULL_NONE 0
#define RMB_CULL_FRONT 1
#define RMB_CULL_BACK 2

/* how an alias draw is made: the skin (tex 0 for a shell), the blend, the depth writes, the cull and the depth range */
typedef struct
{
	int tex, smp;           /* the skin and its sampler; tex 0: untextured (RF_SHELL_*) */
	int blend;              /* RF_TRANSLUCENT: gl1's glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA) */
	int depth_write;        /* 0 in gl1's translucent pass (glDepthMask(GL_FALSE)) */
	int cull;               /* RMB_CULL_* */
	double znear, zfar;     /* glDepthRange: 0 to 1, 0 to 0.3 with RF_DEPTHHACK (rm_alias_depth) */
	int atest;              /* textured and not blended: gl1's alpha test, GL_GREATER 0.666 (a sprite, N8) */
	int add;                /* untextured: blended GL_ONE, GL_ONE instead (the flash blobs, N8) */
	int stencil;            /* depth writes and gl1's stencil shadow test (RMB_DS_STENCIL_SHADOW, N8) */
	int point;              /* untextured: the quads of gl1's GL_POINTS (rm_point_quads), blended, the particle pipeline (N9) */
	int glow;               /* textured: added to what is there by the texel's alpha, no depth writes, drawn a little nearer (TASK424) */
	float soft;             /* r_particle_soft (TASK428), blended and textured (a sprite): above 0 the range in units over which it
	                           fades where it meets the level; only where the view has the level's depth (rmb_gbuf_set_soft),
	                           else and with 0 the stock draw */
	/* TASK437: a skin with detail (rm_skin.c), 0 for none: the textures of its darkest and lightest colours, and rm_skin_u */
	int skin_lo, skin_hi;
	float skin[12];         /* to the light and to the eye from the model's origin, in its own space; the strength, and the row's grain, even and shine, its relief after the light (TASK460) */
	int burst;              /* r_burst: the far faces of a burst's box, drawn with rm_burst.metal and the values of rmb_burst_set; 1 the fire, 2 its depth */
} rmb_alias_draw_t;

/* TASK437: the alias draw that comes next, for the pipelines of a skin with detail (rmb_gbuf.m) */
void rmb_gbuf_set_skin(const rmb_alias_draw_t *d);

/*
 * Draws one alias entity (or, from N8, one sprite, beam, null model,
 * shadow or the frame's flash blobs, made of the same vertices): its nv
 * vertices (rm_avert_t, lerped and lit on the CPU) and ni 16-bit indices
 * go into one region of the frame ring
 * (rm_alias_region: the vertices first, 48 bytes each, then the indices),
 * as triangles with the alias pipeline d selects, mvp on every vertex, in
 * viewport vp with d's depth range. 0 when the draw is skipped (counted):
 * the counts outside rm_alias_region's bounds, an index not below nv, a
 * texture missing, or no room in the frame ring (nothing is written).
 */
int rmb_draw_alias(const rm_avert_t *v, unsigned nv, const unsigned short *idx, unsigned long ni,
		const rmb_alias_draw_t *d, const float *mvp, const rm_viewport_t *vp);

/*
 * n bytes of the open frame's ring held for a later rmb_draw_alias, with
 * RMB_RING_KEEP left beside them (rm_ring_hold): 0 when there is no such
 * room or no open frame. rmb_ring_release gives them back, the most that is
 * held, just before that draw. A new frame holds nothing. rmb_ring_open
 * tells the two zeros apart: 0 in no frame and in a skipped one, which
 * draws nothing, so there a refusal says nothing of the ring's room.
 */
int rmb_ring_open(void);
int rmb_ring_hold(size_t n);
void rmb_ring_release(size_t n);

#endif /* RM_RMB_H */
