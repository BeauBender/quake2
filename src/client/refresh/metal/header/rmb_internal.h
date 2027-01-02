/*
 * ref_metal's backend files (rmb_*.m) call each other through this header and
 * nowhere else (FIX119, AR-18): a function one rmb_*.m file defines and another
 * calls is declared here once, the defining file includes it (so the compiler
 * checks the definition against it, -Wmissing-prototypes as an error), and no
 * .m file declares a function by hand (tests/check-ref-metal.sh). A copy of a
 * prototype drifts: under ARC an "id *" parameter is __autoreleasing unless
 * written otherwise, so a copy of rmb_frame_ring_take that dropped its __strong
 * would still compile and then mishandle ownership.
 *
 * The functions the C side calls (the rm_*.c files) are in rmb.h and the
 * rm_*.h headers; this header is Objective-C only.
 */

#ifndef RMB_INTERNAL_H
#define RMB_INTERNAL_H

#include "rmb.h"
#include "rm_rtfx.h"

#ifdef __OBJC__

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

/* ---- rmb_device.m: the device, the frame's present and the command buffer watch ---- */

dispatch_time_t rmb_deadline(long ms);
long rmb_frame_wait_ms(void);

/* the target of a present slot, and the frame's present (FIX51) */
id<MTLTexture> rmb_present_take(int w, int h);
int rmb_present_region(int region, int same_format, int hdr, int have_pso);
int rmb_present_written(id<MTLCommandBuffer> cmd, id<CAMetalDrawable> drawable, int region);
id<CAMetalDrawable> rmb_next_drawable(void);
id<MTLCommandBuffer> rmb_present_begin(id<MTLCommandBuffer> frame);
void rmb_present_commit(void);

void rmb_watch(id<MTLCommandBuffer> cmd);
int rmb_commit_wait(id<MTLCommandBuffer> cmd);

/* ---- rmb_resource.m: textures, pipelines, samplers, buffers and the library ---- */

void rmb_upload_flush(void);
id<MTLTexture> rmb_texture_for_draw(int tid);
id<MTLRenderPipelineState> rmb_pipe(int i);
id<MTLRenderPipelineState> rmb_alpha_pipe(void);
id<MTLRenderPipelineState> rmb_present_pipe(void);
/* TASK201: the Retro pass's pipelines, rmb_retro_pipe's which */
#define RMB_RETRO_FETCH 0   /* the filter off, one pass through framebuffer fetch */
#define RMB_RETRO_QUANT 1   /* the two passes': each pixel quantized once into the scratch target */
#define RMB_RETRO_BOX   2   /* and the output filter (or, with it off, the pixel) from there into the view */
#define RMB_RETRO_PIPES 3

/* TASK425: the bloom's pipelines (rmb_bloom_pipe) */
#define RMB_BLOOM_FIRST 0   /* the bright shares of the frame into the first picture */
#define RMB_BLOOM_DOWN  1   /* a picture from the one above it */
#define RMB_BLOOM_UP    2   /* the picture below added into one, and the first picture smoothed */
#define RMB_BLOOM_FETCH 3   /* the halo added to the frame in place, through framebuffer fetch */
#define RMB_BLOOM_MIX   4   /* the same from a copy of the frame */
#define RMB_BLOOM_PIPES 5
/* a test seam: tests/metal/rmb_look_probe.m sets it to refuse RMB_BLOOM_FETCH, as a device that reads no framebuffer does */
extern int rmb_bloom_fetch_refuse;
id<MTLRenderPipelineState> rmb_retro_pipe(int which);
id<MTLSamplerState> rmb_sampler(int i);
id<MTLRenderPipelineState> rmb_pipe3d(int i);
id<MTLDepthStencilState> rmb_depth_state(int i);
id<MTLBuffer> rmb_static_buffer(int bid);
id<MTLLibrary> rmb_library(void);

/* ---- rmb_encode.m: the frame's command buffers, passes and ring ---- */

void rmb_encode_abandon(void);
void rmb_encode_release(void);
void rmb_encode_split(void);
id<MTLRenderCommandEncoder> rmb_frame_open_pass(MTLRenderPassDescriptor *rp, int with_depth, int stencil, int keep);
void rmb_frame_close_pass(void);
/* TASK110 slice 3a: the same, the depth and stencil stored (the region view reads the forward pass's stencil) */
void rmb_frame_close_pass_keep(void);
/*
 * TASK110 slice 3a (rmb_gbuf.m): the depth-stencil state of a 3D draw whose
 * stock state is ds (stock): the region view's marking one, with *ref its
 * stencil reference (rm_gb_region_ref), or stock with *ref 0.
 */
id<MTLDepthStencilState> rmb_gbuf_region_ds(int ds, id<MTLDepthStencilState> stock, unsigned *ref);
id<MTLTexture> rmb_frame_color(void);
/* TASK185 (PM3): the Retro pass (rmb_retro_pass's) over the rectangle of a view's render-size target t, with a scratch target of its own */
int rmb_retro_pass_view(id<MTLTexture> t, int x, int y, int w, int h, int board, float expo);
int rmb_frame_cut(void);
id<MTLCommandBuffer> rmb_frame_compute(unsigned long *frame);
/* TASK61 slice 4, round 2: the frame's command buffer now, the open pass kept (a draw's, for its completed handler) */
id<MTLCommandBuffer> rmb_frame_cmd(void);
/* __strong is part of the type: a caller's "__strong id<MTLBuffer> buf" passes &buf as is */
void *rmb_frame_ring_take(size_t n, __strong id<MTLBuffer> *buf, size_t *ofs);

/* ---- rmb_msaa.m (TASK360): the 3D pass of a multisampled view ---- */

/*
 * For rmb_pass: rp, the view's pass over the frame's targets, over the
 * multisampled ones, resolved into the frame's colour; cmd has no encoder
 * open. cleared: the frame holds this colour alone; NULL: something was drawn
 * into it. 1 when it is so, until rmb_msaa_ended; 0, rp as it was, for a pass
 * without samples. rmb_msaa_begun: the encoder of such a pass is open.
 */
int rmb_msaa_attach(MTLRenderPassDescriptor *rp, id<MTLCommandBuffer> cmd, const MTLClearColor *cleared);
void rmb_msaa_begun(id<MTLRenderCommandEncoder> enc);
void rmb_msaa_ended(void);
/* the samples of the open pass, 0 for every other one */
int rmb_msaa_pass(void);
/* the 3D pipeline i for it */
id<MTLRenderPipelineState> rmb_msaa_pipe(int i);
/* rmb_resource.m: the pipeline ps, made by rmb_new_render_pipe, again for a pass of so many samples; nil with *e */
id<MTLRenderPipelineState> rmb_pipe_samples(id<MTLRenderPipelineState> ps, int samples, NSError **e);
/* a test seam (tests/metal/rmb_msaa_probe.m): no target in the tiles alone, or none at all */
#define RMB_MSAA_REFUSE_TILES 1
#define RMB_MSAA_REFUSE_ALL   2
extern int rmb_msaa_refuse;

/* ---- rmb_gbuf.m (TASK54, TASK162): the passes of a MOTION or GBUFFER view, their draws' pipelines and bindings ---- */

void rmb_gbuf_raster_formats(MTLRenderPipelineDescriptor *d, int surf);
/* TASK427 (rmb_marks.m): the raster's encoder while its pass is open, *surf its surface attachment; nil outside it */
id<MTLRenderCommandEncoder> rmb_gbuf_raster_enc(int *surf);
int rmb_gbuf_reopen(void);
id<MTLRenderPipelineState> rmb_gbuf_pipe3d(int pipe);
void rmb_gbuf_bind_motion(id<MTLRenderCommandEncoder> enc, const float *mvp, const rm_viewport_t *vp);
int rmb_gbuf_bind_world(id<MTLRenderCommandEncoder> enc, int dynamic, unsigned nv);
int rmb_gbuf_bind_alias(id<MTLRenderCommandEncoder> enc, int pipe, const rm_avert_t *v, unsigned nv);
/* TASK428: after the stock state of a draw with soft above 0: its fading pipeline and the level's depth; 0 and nothing bound where the view has none */
int rmb_gbuf_soft_bind(id<MTLRenderCommandEncoder> enc, int pipe, float range);
/* TASK439: after the stock state of a draw with refract set: its bending pipeline, the picture's copy and its depth; 0 and nothing bound where the view has none */
int rmb_gbuf_refract_bind(id<MTLRenderCommandEncoder> enc, int pipe, int kind);
/* r_burst: that copy of the depth while the forward pass of a G-buffer view that made it is open, else nil */
id<MTLTexture> rmb_gbuf_soft_depth(void);
/* r_burst (rmb_burst.m): after the stock state of an alias draw with burst set, its pipeline (the depth's with depth_only), values and the level's depth; 0 and nothing bound where it cannot */
int rmb_burst_bind(id<MTLRenderCommandEncoder> enc, int depth_only);
void rmb_gbuf_frame_reset(void);
void rmb_gbuf_release(void);

/*
 * TASK179: what rmb_gbuf.m hands the ray-traced effects through the
 * table's walks (header/rm_rtfx.h, which sees only the name). Each field
 * is set for the walks that read it; the rest are nil or 0.
 */
struct rmb_rtfx_io_s
{
	id<MTLRenderCommandEncoder> raster;   /* mark: the raster's encoder, before its pass ends */
	int surf;                             /* mark, trace: the raster has the surface attachment (TASK131) */
	id<MTLTexture> depth, normal, material, albedo;   /* the G-buffer's attachments */
	id<MTLTexture> surface;               /* trace: the surface attachment, nil without one */
	id<MTLTexture> lightmap;              /* the raster's light attachment */
	id<MTLTexture> light;                 /* the light the resolve reads: lightmap, or a trace's in its place */
	float light_max;                      /* trace: what that light goes up to, where it is more than the path's limit (TASK433); 0: the path's */
	id<MTLTexture> target;                /* post: the view's colour target, the resolve's lit result in it */
	id<MTLRenderCommandEncoder> enc;      /* resolve, show: the resolve's pass; bind: the forward pass; post: open's */
	const void *resolve;                  /* resolve: the stock resolve's uniforms */
	size_t resolve_len;
	int (*open)(rmb_rtfx_io_t *io);       /* post: a pass over target into enc; 0 when none opened */
	int (*open_albedo)(rmb_rtfx_io_t *io);   /* post: a pass over the albedo into enc, for what is drawn into both (TASK426); 0 when none opened */
	id<MTLRenderPipelineState> pipe;      /* forward: the pipeline put there */
};

/* ---- rmb_rtwater.m (TASK162): the water's marks, the raster's last draw at r_rt_water_hits 1 ---- */

int rmb_rtw_mark(id<MTLRenderCommandEncoder> enc, int surf);

/*
 * ---- rmb_rt.m (FIX364): the render stage of a ray-traced effect (r_rt_stage 1) ----
 *
 * The one rule of the shadows, the AO, the sun and the water: where a
 * render-stage pass cannot be made, bound or encoded, the compute dispatch
 * runs in the same frame, one line on stderr says why, and the effect stays
 * on compute until its pass is closed (vid_restart, its switch at 0). A
 * frame in which the dispatch cannot run either (a skipped one, or one
 * without a scene) draws no effect, says nothing and refuses nothing.
 */
#define RMB_RTSTAGE_PIPES 3

typedef struct
{
	const char *fx;                                  /* the effect's name in its line */
	NSString *fs[RMB_RTSTAGE_PIPES];                 /* each pipeline's fragment function */
	MTLPixelFormat fmt[RMB_RTSTAGE_PIPES][2];        /* and its outputs' formats (MTLPixelFormatInvalid: none) */
	id<MTLRenderPipelineState> pipe[RMB_RTSTAGE_PIPES];   /* each made at the first view that asks for it */
	int refused;                                     /* until the pass is closed */
	int want;                                        /* the next trace's, taken by it (rmb_rt_stage_begin) */
	int ran;                                         /* the stage this view's queries ran on, RM_RTG_STAGE_NONE so far */
} rmb_rtstage_t;

/* a view's request: render, the rule's answer; open, the effect's pass is; mask, the pipelines it needs. An RM_RTG_STAGE_READY_* */
int rmb_rt_stage_set(rmb_rtstage_t *s, int render, int open, unsigned mask);
/* HD6: output k of pipeline i is of format f from here on; a pipeline made for another is released, and made again by the next request */
void rmb_rt_stage_format(rmb_rtstage_t *s, int i, int k, MTLPixelFormat f);
/* the trace takes the request: 1 when this view is asked of the render stage */
int rmb_rt_stage_begin(rmb_rtstage_t *s);
/* 1 when the lighting resolve can take the view's queries: it has the scene of frame fno (FIX379: and no forced refusal) */
int rmb_rt_stage_scene(const rmb_rtstage_t *s, unsigned long fno);
/*
 * The pass of pipeline i over out0 (and out1, or nil) on cmd, the scene of
 * frame fno bound at 2, 3, trans_at and trans_at + 1, the fragment stage's
 * start and end sampled into smp (nil: untimed); nil, with no encoder
 * open, when it cannot be.
 */
id<MTLRenderCommandEncoder> rmb_rt_stage_pass(const rmb_rtstage_t *s, int i, id<MTLCommandBuffer> cmd,
		unsigned long fno, id<MTLTexture> out0, id<MTLTexture> out1, id<MTLCounterSampleBuffer> smp, NSUInteger start,
		NSUInteger end, int trans_at);
/* the encoder of the upsample after a pass, its end sampled into smp; nil when there is none */
id<MTLComputeCommandEncoder> rmb_rt_stage_up(id<MTLCommandBuffer> cmd, id<MTLCounterSampleBuffer> smp, NSUInteger end);
/*
 * A pass that was drawn and whose upsample has no encoder: the slot of counts
 * it added to (len bytes at ofs of buf) zeroed on the GPU, behind the pass,
 * before the dispatch that takes its place adds its own; 0 when it cannot be.
 */
int rmb_rt_stage_undo(id<MTLCommandBuffer> cmd, id<MTLBuffer> buf, NSUInteger ofs, NSUInteger len);
/* the view's compute dispatch is encoded; asked: in place of a pass that could not be, which is refused */
void rmb_rt_stage_dispatched(rmb_rtstage_t *s, int asked);
/* the effect's pass closes: the pipelines released, a refusal forgotten */
void rmb_rt_stage_close(rmb_rtstage_t *s);

/* ---- rmb_rt.m (TASK158): the water raster's bindings ---- */

unsigned long rmb_rt_bind_water_raster(id<MTLRenderCommandEncoder> enc, int list_at, int idx_at, int vert_at,
		int geom_at);

#endif /* __OBJC__ */

/* rm_shaders.metal's rm_uniforms3d: mvp and the colour */
typedef struct
{
	float mvp[16];
	float color[4];
} rmb_uniforms3d_t;

#endif /* RMB_INTERNAL_H */
