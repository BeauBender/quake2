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
 * Frame generation (TASK416, r_metalfx_interp): a picture between the
 * frame before and this one, made by MTLFXFrameInterpolator and shown
 * half a frame before this frame's own.
 *
 * The interpolator costs by the size of its pictures (15 to 19 ms of GPU
 * time at 5120x2880 on an M6, 4.6 to 7.5 at 2560x1440), so it works at half
 * the frame's size each way, and one pass makes the generated picture of
 * the frame's size from it:
 *
 *   - at the view's end (rmb_fg_view, before any 2D is drawn) the world's
 *     picture is copied whole (fg_world) and at half size (fg_small), and
 *     the interpolator makes the half-size picture between the last
 *     frame's half-size copy and this one's (fg_mid), from the view's
 *     depth and motion;
 *   - at the frame's end (rmb_fg_join) each pixel of the generated
 *     picture is: the frame's own, where the frame differs from the copy
 *     of the world (2D was drawn there: text, the status bar, the
 *     crosshair, a menu; it is never interpolated and cannot smear); else
 *     the enlarged picture between, plus the fine detail that the half
 *     size cannot hold, which is the world's copy minus its half-size
 *     copy, taken from half the pixel's motion back.
 *
 * The two pictures go to two drawables of the layer, the generated one
 * first. A layer has three drawables at most (maximumDrawableCount,
 * rmb_attach), and a frame that took two when it was encoded held them
 * for all its time on the GPU: the next frame then waited for the display
 * before it could even be committed, and a look of 31 frames a second drew
 * 12 (measured, TASK416). So while pictures are generated a frame takes no
 * drawable: its two pictures are drawn into a pair of textures of its own
 * (fg_out), and once the GPU has drawn the frame a block on a serial queue
 * (fg_order, so in frame order) takes a drawable for each, copies the
 * picture into it and presents it, on the present queue of rmb_device.m:
 * the generated one at once, the frame's own after it (a refresh later;
 * where half a frame is more than a refresh, after the generated one has
 * been shown for the pace's bound, rm_fg_pace_hold,
 * presentDrawable:afterMinimumDuration:, "the minimum time that previous
 * frame should be displayed", MTLCommandBuffer.h). The wait for a drawable
 * is that block's, not the frame's. There are RMB_FG_PAIRS pairs: a frame
 * waits for a free one (fg_slots), so the game is never more than that
 * many frames ahead of the display. Every frame with a world view goes
 * this way while generation is on, with or without a generated picture,
 * so the pictures stay in order; a frame that goes the plain way waits for
 * the block of the frame before first (rmb_fg_flush).
 *
 * Only with display sync on, on the 8-bit path, and when the frame is the
 * drawable's size. The interpolator's first two pictures after a reset of
 * its history are copies of the frame (measured, TASK416): they are not
 * shown.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <TargetConditionals.h>

/* the simulator SDKs have no MetalFX: there nothing is generated */
#if __has_include(<MetalFX/MetalFX.h>)
#define RMB_HAVE_METALFX 1
#import <MetalFX/MetalFX.h>
#endif

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rm_fgfit.h"
#include "header/rm_gbuf.h"
#include "header/rm_metalfx.h"
#include "header/rm_fgpace.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_framegen.m is written for ARC: compile it with -fobjc-arc"
#endif

extern id<MTLDevice> rmb_device;
extern CAMetalLayer *rmb_layer;

#define RMB_FG_PAIRS 2      /* the frames whose pictures wait for the display */
#define RMB_FG_WAIT_MS 5000 /* as rmb_device.m's RMB_GPU_WAIT_MS: a frame still on the GPU after it is not presented */
#define RMB_FG_WARM 2       /* the interpolator's pictures after a reset that are copies of the frame */
extern rmb_stats_t rmb_counts;

/* the frame being drawn, counted from 1: rmb_counts.frames goes up once at each frame's end */
#define RMB_FG_FRAME (rmb_counts.frames + 1)

static unsigned long fg_generated, fg_asked;

void
rmb_fg_counts(unsigned long *generated, unsigned long *asked)
{
	*generated = fg_generated;
	*asked = fg_asked;
}

#ifdef RMB_HAVE_METALFX

/* a measuring build names here what tells it when picture i (0 generated, 1 the frame's own) of drawable d was shown */
#ifndef RMB_FG_SHOWN
#define RMB_FG_SHOWN(d, i) rmb_fl_shown_at(fl_i, !(i), (d))   /* MEASURING ONLY */
#endif

/* MEASURING ONLY: MTL_FG_NEAREST=1 takes the block's first pixel, plain nearest */
#define RMB_FG_FIT_SPAN(u) do { if (getenv("MTL_FG_NEAREST")) { (u).span[0] = (u).span[1] = 0; } } while (0)

#define RMB_FG_COLOR MTLPixelFormatBGRA8Unorm
#define RMB_FG_DEPTH MTLPixelFormatDepth32Float
#define RMB_FG_MOTION MTLPixelFormatRG16Float

/* macOS 26's type for a lower deployment target, as rmb_metalfx.m's denoised scaler (FIX356): made behind @available alone */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
static id<MTLFXFrameInterpolator> fg_fx;
#pragma clang diagnostic pop
static id<MTLTexture> fg_world;       /* the world's picture of this frame, the frame's size, before the 2D */
static id<MTLTexture> fg_small[2];    /* the same at half size: this frame's and the last one's */
static id<MTLTexture> fg_mid;         /* the half-size picture between them */
static id<MTLTexture> fg_motion;      /* the motion the interpolator got, for the join of this frame */
static id<MTLTexture> fg_fit_depth, fg_fit_motion;   /* the view's depth and motion at the picture's size, when they are larger (header/rm_fgfit.h) */
static id<MTLRenderPipelineState> fg_small_pipe, fg_join_pipe, fg_fit_pipe;
static id<MTLDepthStencilState> fg_fit_ds;   /* writes every depth */
static int fg_bad;                    /* something could not be made: not tried again until rmb_fg_release */
static int fg_fw, fg_fh, fg_iw, fg_ih;   /* the frame's and the motion's size the objects were made for */
static dispatch_semaphore_t fg_glass[2];   /* MEASURING ONLY (MTL_FG_GLASS=1): signalled when the own picture of the frame before, and of this one, is on the display */
static dispatch_semaphore_t fg_done[2];   /* signalled when the frame before this one, and this one, left the GPU (rmb_fg_settle) */
static int fg_cur;                    /* fg_small[fg_cur] is this frame's */
static unsigned long fg_small_frame;  /* the frame (RMB_FG_FRAME) fg_small[fg_cur] was made in, 0 for none */
static unsigned long fg_mid_frame;    /* the frame fg_mid was made in */
static double fg_half;                /* the pace's half frame for it */
static double fg_refresh;             /* the display's seconds a picture when it was made, 0 when not known */
static unsigned long fg_view_frame;   /* the frame whose view rmb_fg_view took: its pictures are presented apart */
static unsigned long fg_fx_frame;     /* the frame the interpolator last ran in */
static int fg_warm;                   /* its runs since its history was reset */
static id<MTLTexture> fg_out[RMB_FG_PAIRS][2];   /* a frame's pictures until they are presented: [0] generated, [1] its own */
static dispatch_semaphore_t fg_slots; /* RMB_FG_PAIRS: a pair is free; never released (a semaphore below its first value cannot be) */
static dispatch_queue_t fg_order;     /* serial: presents each frame's pictures once the GPU has drawn it */
static dispatch_group_t fg_live;      /* the blocks on fg_order and their presents, until they are done */
static unsigned long fg_seq;          /* the frames presented apart: the next one's pair is fg_seq % RMB_FG_PAIRS */
static rm_fg_pace_t fg_pace;
static int fg_pairs_now = RMB_FG_PAIRS;   /* MEASURING ONLY: MTL_FG_PAIRS=1 lets one frame wait for the display, not two */
static _Atomic double fg_work;        /* the GPU's seconds for the last frame that completed */

/* what the engine asked for the view being drawn (rmb_fg_ask) */
static struct
{
	int on, cut;
	float dt, fov, znear, zfar, refresh;
} fg_ask;

void
rmb_fg_ask(int on, int cut, float dt, float fov, float znear, float zfar, float refresh)
{
	fg_ask.on = on;
	fg_ask.cut = cut;
	fg_ask.dt = dt;
	fg_ask.fov = fov;
	fg_ask.znear = znear;
	fg_ask.zfar = zfar;
	fg_ask.refresh = refresh;
}

#define RMB_FG_DROP(o, kind) \
	do \
	{ \
		if (o) \
		{ \
			(o) = nil; \
			rmb_ledger_note((kind), 0); \
		} \
	} while (0)

static void
rmb_fg_free(void)
{
	@autoreleasepool
	{
		RMB_FG_DROP(fg_fx, RM_OBJ_FX);
		RMB_FG_DROP(fg_world, RM_OBJ_FX);
		RMB_FG_DROP(fg_small[0], RM_OBJ_FX);
		RMB_FG_DROP(fg_small[1], RM_OBJ_FX);
		RMB_FG_DROP(fg_mid, RM_OBJ_FX);
		RMB_FG_DROP(fg_fit_depth, RM_OBJ_FX);
		RMB_FG_DROP(fg_fit_motion, RM_OBJ_FX);
		fg_motion = nil;

		/* a present on its way keeps its own pictures (its block holds them) */
		for (int i = 0; i < RMB_FG_PAIRS; i++)
		{
			RMB_FG_DROP(fg_out[i][0], RM_OBJ_FX);
			RMB_FG_DROP(fg_out[i][1], RM_OBJ_FX);
		}
	}

	fg_fw = fg_fh = fg_iw = fg_ih = 0;
	fg_small_frame = fg_mid_frame = fg_view_frame = fg_fx_frame = 0;
	fg_warm = 0;
}

/* waits (bounded) until every picture handed to the display's queue has been presented or given up */
void
rmb_fg_flush(void)
{
	if (fg_order)
	{
		dispatch_sync(fg_order, ^{
		});
	}

	if (fg_live)
	{
		dispatch_group_wait(fg_live, rmb_deadline(RMB_FG_WAIT_MS));
	}
}

void
rmb_fg_release(void)
{
	rmb_fg_flush();
	rmb_fg_free();
	RMB_FG_DROP(fg_small_pipe, RM_OBJ_STATE);
	RMB_FG_DROP(fg_join_pipe, RM_OBJ_STATE);
	RMB_FG_DROP(fg_fit_pipe, RM_OBJ_STATE);
	RMB_FG_DROP(fg_fit_ds, RM_OBJ_STATE);
	fg_bad = 0;
	rm_fg_pace_reset(&fg_pace);
	atomic_store(&fg_work, 0.0);
	memset(&fg_ask, 0, sizeof(fg_ask));
}

static id<MTLTexture>
rmb_fg_tex_of(MTLPixelFormat format, int w, int h, MTLTextureUsage usage)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:(NSUInteger)w
			height:(NSUInteger)h mipmapped:NO];
	id<MTLTexture> t;

	d.storageMode = MTLStorageModePrivate;
	d.usage = usage | MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
	t = [rmb_device newTextureWithDescriptor:d];

	if (t)
	{
		rmb_ledger_note(RM_OBJ_FX, 1);
	}

	return t;
}

static id<MTLTexture>
rmb_fg_tex(int w, int h, MTLTextureUsage usage)
{
	return rmb_fg_tex_of(RMB_FG_COLOR, w, h, usage);
}

/* fit: the pipeline of rm_fragment_fg_fit, which writes a motion and a depth */
static id<MTLRenderPipelineState>
rmb_fg_pipe_of(NSString *fragment, int fit)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	id<MTLLibrary> lib = rmb_library();
	NSError *e = nil;
	id<MTLRenderPipelineState> p = nil;

	d.vertexFunction = [lib newFunctionWithName:@"rm_vertex_alpha"];
	d.fragmentFunction = [lib newFunctionWithName:fragment];
	d.colorAttachments[0].pixelFormat = fit ? RMB_FG_MOTION : RMB_FG_COLOR;

	if (fit)
	{
		d.depthAttachmentPixelFormat = RMB_FG_DEPTH;
	}

	if (d.vertexFunction && d.fragmentFunction)
	{
		/* only ever bound on the 8-bit path, so not one of rmb_new_render_pipe's, which rmb_fmt_bind remakes for float16 */
		p = [rmb_device newRenderPipelineStateWithDescriptor:d error:&e];
	}

	if (p)
	{
		rmb_ledger_note(RM_OBJ_STATE, 1);
	}

	if (!p)
	{
		fprintf(stderr, "ref_metal: frame generation is off: its pipeline %s was not built%s%s\n", fragment.UTF8String,
				e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
	}

	return p;
}

static id<MTLRenderPipelineState>
rmb_fg_pipe(NSString *fragment)
{
	return rmb_fg_pipe_of(fragment, 0);
}

/* the interpolator and its pictures for a frame of fw x fh with depth and motion of iw x ih; 0 when one cannot be made */
static int
rmb_fg_make(int fw, int fh, int iw, int ih)
{
	int sw, sh, gw, gh, fit;

	/*
	 * THE SIZES (header/rm_fgfit.h has the rule and how it was measured): the picture that is interpolated is half
	 * the frame each way, and the depth and motion the interpolator gets are never larger than that picture. The
	 * view's own go in when they are no larger (a scaler at 0.5 or less); larger ones are brought to the picture's
	 * size first (rmb_fg_view's fit pass).
	 */
	rm_fg_picture(fw, fh, &sw, &sh);
	rm_fg_input(iw, ih, sw, sh, &gw, &gh);
	fit = !rm_fg_fits(iw, ih, sw, sh);

	if (fg_bad)
	{
		return 0;
	}

	if (fg_fx && (fw == fg_fw) && (fh == fg_fh) && (iw == fg_iw) && (ih == fg_ih))
	{
		return 1;
	}

	rmb_fg_free();

	@autoreleasepool
	{
		if (!fg_small_pipe)
		{
			fg_small_pipe = rmb_fg_pipe(@"rm_fragment_fg_small");
		}

		if (!fg_join_pipe)
		{
			fg_join_pipe = rmb_fg_pipe(@"rm_fragment_fg_join");
		}

		if (fit && !fg_fit_pipe)
		{
			fg_fit_pipe = rmb_fg_pipe_of(@"rm_fragment_fg_fit", 1);
		}

		if (fit && !fg_fit_ds)
		{
			MTLDepthStencilDescriptor *ds = [MTLDepthStencilDescriptor new];

			ds.depthCompareFunction = MTLCompareFunctionAlways;
			ds.depthWriteEnabled = YES;
			fg_fit_ds = [rmb_device newDepthStencilStateWithDescriptor:ds];

			if (fg_fit_ds)
			{
				rmb_ledger_note(RM_OBJ_STATE, 1);
			}
		}

		if (@available(macOS 26.0, iOS 26.0, tvOS 27.2, *))
		{
			if (fg_small_pipe && fg_join_pipe && (!fit || (fg_fit_pipe && fg_fit_ds)) && [MTLFXFrameInterpolatorDescriptor class] &&
				[MTLFXFrameInterpolatorDescriptor supportsDevice:rmb_device])
			{
				MTLFXFrameInterpolatorDescriptor *d = [MTLFXFrameInterpolatorDescriptor new];

				d.colorTextureFormat = RMB_FG_COLOR;
				d.outputTextureFormat = RMB_FG_COLOR;
				d.depthTextureFormat = RMB_FG_DEPTH;
				d.motionTextureFormat = RMB_FG_MOTION;
				d.inputWidth = (NSUInteger)gw;
				d.inputHeight = (NSUInteger)gh;
				d.outputWidth = (NSUInteger)sw;
				d.outputHeight = (NSUInteger)sh;
				fg_fx = [d newFrameInterpolatorWithDevice:rmb_device];

				if (fg_fx)
				{
					rmb_ledger_note(RM_OBJ_FX, 1);
					fg_small[0] = rmb_fg_tex(sw, sh, fg_fx.colorTextureUsage);
					fg_small[1] = rmb_fg_tex(sw, sh, fg_fx.colorTextureUsage);
					fg_mid = rmb_fg_tex(sw, sh, fg_fx.outputTextureUsage);
					fg_world = rmb_fg_tex(fw, fh, 0);

					if (fit)
					{
						fg_fit_depth = rmb_fg_tex_of(RMB_FG_DEPTH, gw, gh, fg_fx.depthTextureUsage);
						fg_fit_motion = rmb_fg_tex_of(RMB_FG_MOTION, gw, gh, fg_fx.motionTextureUsage);
					}

					for (int i = 0; i < RMB_FG_PAIRS; i++)
					{
						fg_out[i][0] = rmb_fg_tex(fw, fh, 0);
						fg_out[i][1] = rmb_fg_tex(fw, fh, 0);
					}
				}
			}
		}
	}

	if (!fg_fx || !fg_small[0] || !fg_small[1] || !fg_mid || !fg_world || !fg_out[0][0] || !fg_out[0][1] ||
		!fg_out[RMB_FG_PAIRS - 1][0] || !fg_out[RMB_FG_PAIRS - 1][1] || (fit && (!fg_fit_depth || !fg_fit_motion)))
	{
		rmb_fg_free();
		fg_bad = 1;
		fprintf(stderr, "ref_metal: frame generation is off: no interpolator for a %dx%d frame with %dx%d depth and motion\n",
				fw, fh, iw, ih);
		return 0;
	}

	fg_fw = fw;
	fg_fh = fh;
	fg_iw = iw;
	fg_ih = ih;
	return 1;
}

/*
 * The view's end, the world's picture whole in the frame's colour target
 * and no 2D drawn yet: copies it, and makes the picture between when the
 * pace gives this frame one. depth and motion are the view's, of the
 * render size, the motion in pixels of that size from this picture to the
 * previous one (the G-buffer contract, as the temporal scaler's).
 */
void
rmb_fg_view(id<MTLTexture> depth, id<MTLTexture> motion)
{
	id<MTLTexture> color = rmb_frame_color();
	id<MTLCommandBuffer> cmd;
	unsigned long serial = 0;
	rm_fg_step_t step;
	const int asked = fg_ask.on;
	const int cut = fg_ask.cut;

	fg_ask.on = 0;   /* for this view alone */

	if (!asked)
	{
		return;
	}

	fg_asked++;

	/* display sync on, the 8-bit path, and the view's own depth and motion */
	if (!rmb_vsync() || rmb_hdr_on() || !color || (color.pixelFormat != RMB_FG_COLOR) || !depth || !motion ||
		(depth.pixelFormat != RMB_FG_DEPTH) || (motion.pixelFormat != RMB_FG_MOTION) || (depth.width != motion.width) ||
		(depth.height != motion.height) || !rmb_fg_make((int)color.width, (int)color.height, (int)motion.width, (int)motion.height))
	{
		return;
	}

	fg_view_frame = RMB_FG_FRAME;
	fg_refresh = (double)fg_ask.refresh;
	step = rm_fg_pace(&fg_pace, CACurrentMediaTime(), atomic_load(&fg_work), fg_refresh, cut || !(fg_ask.dt > 0));
	cmd = rmb_frame_compute(&serial);

	if (!cmd)
	{
		return;
	}

	@autoreleasepool
	{
		id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		id<MTLRenderCommandEncoder> enc;
		const int had = fg_small_frame && (fg_small_frame + 1 == RMB_FG_FRAME);
		float inv[2];

		[blit copyFromTexture:color toTexture:fg_world];
		[blit endEncoding];

		fg_cur = !fg_cur;
		inv[0] = 1.0f / (float)fg_small[fg_cur].width;
		inv[1] = 1.0f / (float)fg_small[fg_cur].height;
		rp.colorAttachments[0].texture = fg_small[fg_cur];
		rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		enc = [cmd renderCommandEncoderWithDescriptor:rp];

		[enc setRenderPipelineState:fg_small_pipe];
		[enc setFragmentTexture:fg_world atIndex:0];
		[enc setFragmentBytes:inv length:sizeof(inv) atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		[enc endEncoding];
		fg_small_frame = RMB_FG_FRAME;

		/* the last frame's half-size copy is of the frame just before, and the pace gives this frame a picture */
		if (!had || !step.generate)
		{
			return;
		}

		if (@available(macOS 26.0, iOS 26.0, tvOS 27.2, *))
		{
			/* depth and motion larger than the picture: both at its size first (header/rm_fgfit.h) */
			if (fg_fit_depth)
			{
				MTLRenderPassDescriptor *fp = [MTLRenderPassDescriptor renderPassDescriptor];
				id<MTLRenderCommandEncoder> fe;
				rm_fg_fit_t u;

				rm_fg_fit((int)motion.width, (int)motion.height, (int)fg_fit_motion.width, (int)fg_fit_motion.height, &u);
				RMB_FG_FIT_SPAN(u);
				fp.colorAttachments[0].texture = fg_fit_motion;
				fp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
				fp.colorAttachments[0].storeAction = MTLStoreActionStore;
				fp.depthAttachment.texture = fg_fit_depth;
				fp.depthAttachment.loadAction = MTLLoadActionDontCare;
				fp.depthAttachment.storeAction = MTLStoreActionStore;
				fe = [cmd renderCommandEncoderWithDescriptor:fp];
				[fe setRenderPipelineState:fg_fit_pipe];
				[fe setDepthStencilState:fg_fit_ds];
				[fe setFragmentTexture:depth atIndex:0];
				[fe setFragmentTexture:motion atIndex:1];
				[fe setFragmentBytes:&u length:sizeof(u) atIndex:0];
				[fe drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
				[fe endEncoding];
				depth = fg_fit_depth;
				motion = fg_fit_motion;
			}

			fg_fx.colorTexture = fg_small[fg_cur];
			fg_fx.prevColorTexture = fg_small[!fg_cur];
			fg_fx.depthTexture = depth;
			fg_fx.motionTexture = motion;
			fg_fx.outputTexture = fg_mid;
			/* the G-buffer contract: pixels of its own size, previous minus current, +y down; depth not reversed */
			fg_fx.motionVectorScaleX = 1.0f;
			fg_fx.motionVectorScaleY = 1.0f;
			fg_fx.depthReversed = NO;
			fg_fx.deltaTime = fg_ask.dt;
			fg_fx.nearPlane = fg_ask.znear;
			fg_fx.farPlane = fg_ask.zfar;
			fg_fx.fieldOfView = fg_ask.fov;
			fg_fx.aspectRatio = (float)color.width / (float)color.height;
			fg_fx.jitterOffsetX = 0.0f;
			fg_fx.jitterOffsetY = 0.0f;
			/* its history is of the frame before, or it starts anew */
			fg_warm = (fg_fx_frame && (fg_fx_frame + 1 == RMB_FG_FRAME)) ? fg_warm + 1 : 0;
			fg_fx.shouldResetHistory = fg_warm ? NO : YES;
			[fg_fx encodeToCommandBuffer:cmd];
			fg_fx_frame = RMB_FG_FRAME;

			/* its first pictures after a reset are copies of this frame: not shown */
			if (fg_warm >= RMB_FG_WARM)
			{
				fg_warm = RMB_FG_WARM;
				fg_motion = motion;
				fg_mid_frame = RMB_FG_FRAME;
				fg_half = step.half;
			}
		}
	}
}

/* MEASURING ONLY (TASK416): MTL_FG_SHOT=<dir> MTL_FG_SHOT_AT=<game times> writes a frame's two pictures as they go to the display */
double rmb_fg_shot_time;

static void
fg_shot(id<MTLCommandQueue> queue, id<MTLTexture> t, double time, const char *what)
{
	const NSUInteger w = t.width, h = t.height;
	id<MTLBuffer> b = [t.device newBufferWithLength:w * h * 4 options:MTLResourceStorageModeShared];
	id<MTLCommandBuffer> c = [queue commandBuffer];
	id<MTLBlitCommandEncoder> e = [c blitCommandEncoder];
	char name[1024];
	FILE *f;

	[e copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1)
			toBuffer:b destinationOffset:0 destinationBytesPerRow:w * 4 destinationBytesPerImage:w * h * 4];
	[e endEncoding];
	[c commit];
	[c waitUntilCompleted];
	snprintf(name, sizeof(name), "%s/t%07.3f-%s-%lux%lu.bgra", getenv("MTL_FG_SHOT"), time, what, (unsigned long)w, (unsigned long)h);

	if ((f = fopen(name, "wb")) != NULL)
	{
		fwrite(b.contents, 1, w * h * 4, f);
		fclose(f);
	}
}

static int
fg_shot_due(void)
{
	static double at[32];
	static int n = -1, next, run, left;   /* MTL_FG_SHOT_RUN=<n>: the n frames after each moment too */

	if (n < 0)
	{
		const char *e = getenv("MTL_FG_SHOT") ? getenv("MTL_FG_SHOT_AT") : NULL;

		run = getenv("MTL_FG_SHOT_RUN") ? atoi(getenv("MTL_FG_SHOT_RUN")) : 0;

		for (n = 0; e && *e && (n < 32); n++)
		{
			at[n] = atof(e);
			e = strchr(e, ',');
			e = e ? e + 1 : NULL;
		}
	}

	if ((next < n) && (rmb_fg_shot_time >= at[next]))
	{
		next++;
		left = run;
		return 1;
	}

	if (left > 0)
	{
		left--;
		return 1;
	}

	return 0;
}

/* the generated picture into dst, one pass of cmd */
static void
rmb_fg_join(id<MTLCommandBuffer> cmd, id<MTLTexture> frame, id<MTLTexture> dst)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLRenderCommandEncoder> enc;
	struct { float inv[2], half_mv[2]; } u;

	u.inv[0] = 1.0f / (float)dst.width;
	u.inv[1] = 1.0f / (float)dst.height;
	u.half_mv[0] = 0.5f / (float)fg_motion.width;
	u.half_mv[1] = 0.5f / (float)fg_motion.height;
	rp.colorAttachments[0].texture = dst;
	rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = [cmd renderCommandEncoderWithDescriptor:rp];
	[enc setRenderPipelineState:fg_join_pipe];
	[enc setFragmentTexture:frame atIndex:0];
	[enc setFragmentTexture:fg_world atIndex:1];
	[enc setFragmentTexture:fg_mid atIndex:2];
	[enc setFragmentTexture:fg_small[fg_cur] atIndex:3];
	[enc setFragmentTexture:fg_motion atIndex:4];
	[enc setFragmentTexture:fg_small[!fg_cur] atIndex:5];   /* the last frame's, for the screen's edge */
	[enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[enc endEncoding];
}

/*
 * The frame's end, before it takes a drawable: 1 when rmb_fg_view took
 * this frame's view and its pictures are presented apart (the header of
 * this file): cmd, the frame's command buffer, then draws them into a free
 * pair, and the frame takes no drawable. 0: the frame presents itself as
 * every frame does without frame generation (no world view in it, another
 * size or format than the layer's, or no pair came free in time).
 */
int
rmb_fg_present(id<MTLCommandBuffer> cmd, id<MTLTexture> frame)
{
	id<MTLCommandQueue> queue = rmb_present_queue_get();
	CAMetalLayer *layer = rmb_layer;
	const int gen = fg_mid_frame && (fg_mid_frame == RMB_FG_FRAME) && fg_motion;
	id<MTLTexture> pg, pt;
	dispatch_semaphore_t done, slots;
	dispatch_group_t live;
	double hold;

	if (!fg_view_frame || (fg_view_frame != RMB_FG_FRAME) || !cmd || !frame || !layer || !queue || !fg_world ||
		(frame.pixelFormat != RMB_FG_COLOR) || (layer.pixelFormat != RMB_FG_COLOR) || (frame.width != fg_world.width) ||
		(frame.height != fg_world.height) || ((NSUInteger)layer.drawableSize.width != frame.width) ||
		((NSUInteger)layer.drawableSize.height != frame.height))
	{
		return 0;
	}

	if (!fg_slots)
	{
		fg_pairs_now = (getenv("MTL_FG_PAIRS") && (atoi(getenv("MTL_FG_PAIRS")) == 1)) ? 1 : RMB_FG_PAIRS;   /* MEASURING ONLY */
		fg_slots = dispatch_semaphore_create(fg_pairs_now);
		fg_order = dispatch_queue_create("ref_metal.framegen", DISPATCH_QUEUE_SERIAL);
		fg_live = dispatch_group_create();
	}

	if (!fg_slots || !fg_order || !fg_live || (dispatch_semaphore_wait(fg_slots, rmb_deadline(rmb_frame_wait_ms())) != 0))
	{
		return 0;
	}

	@autoreleasepool
	{
		id<MTLBlitCommandEncoder> blit;

		pg = gen ? fg_out[fg_seq % (unsigned long)fg_pairs_now][0] : nil;
		pt = fg_out[fg_seq % (unsigned long)fg_pairs_now][1];
		fg_seq++;

		if (pg)
		{
			rmb_fg_join(cmd, frame, pg);
			fg_generated++;
		}

		fg_motion = nil;
		blit = [cmd blitCommandEncoder];
		[blit copyFromTexture:frame toTexture:pt];
		[blit endEncoding];
	}

	const int fl_i = rmb_fl_index();   /* MEASURING ONLY */
	const int shot = pg && fg_shot_due();   /* MEASURING ONLY */
	const double shot_time = rmb_fg_shot_time;

	dispatch_semaphore_t glass = dispatch_semaphore_create(0);   /* MEASURING ONLY */

	fg_glass[0] = fg_glass[1];
	fg_glass[1] = glass;
	done = dispatch_semaphore_create(0);
	slots = fg_slots;
	live = fg_live;
	hold = rm_fg_pace_hold(fg_half, fg_refresh);
	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		(void)b;
		dispatch_semaphore_signal(done);
	}];
	dispatch_group_enter(live);
	dispatch_async(fg_order, ^{
		int owed = 0;   /* the pair is free once its last present has completed */

		@autoreleasepool
		{
			id<MTLTexture> pic[2] = { pg, pt };
			id<MTLCommandBuffer> last = nil;
			int i, shown_gen = 0;

			/* a frame still on the GPU at the bound is not presented */
			const int drawn = dispatch_semaphore_wait(done, rmb_deadline(RMB_FG_WAIT_MS)) == 0;

			if (drawn && shot)   /* MEASURING ONLY */
			{
				fg_shot(queue, pg, shot_time, "gen");
				fg_shot(queue, pt, shot_time, "true");
			}

			for (i = 0; i < 2; i++)
			{
				id<CAMetalDrawable> d;
				id<MTLCommandBuffer> pc;
				id<MTLBlitCommandEncoder> blit;

				if (!drawn || !pic[i])
				{
					continue;
				}

				d = [layer nextDrawable];   /* waits for one, a second at most (allowsNextDrawableTimeout, rmb_attach) */

				if (!d || (d.texture.width != pic[i].width) || (d.texture.height != pic[i].height) ||
					(d.texture.pixelFormat != pic[i].pixelFormat) || ((pc = [queue commandBuffer]) == nil))
				{
					continue;
				}

				blit = [pc blitCommandEncoder];
				[blit copyFromTexture:pic[i] toTexture:d.texture];
				[blit endEncoding];
				RMB_FG_SHOWN(d, i);

				if (i && shown_gen && (hold > 0))
				{
					[pc presentDrawable:d afterMinimumDuration:hold];
				}
				else
				{
					[pc presentDrawable:d];
				}

				shown_gen = !i;
				dispatch_group_enter(live);
				[pc addCompletedHandler:^(id<MTLCommandBuffer> b) {
					(void)b;
					dispatch_group_leave(live);
				}];
				last = pc;

				if (i)
				{
					[d addPresentedHandler:^(id<MTLDrawable> x) {   /* MEASURING ONLY */
						(void)x;
						dispatch_semaphore_signal(glass);
					}];
					owed = 1;
					[pc addCompletedHandler:^(id<MTLCommandBuffer> b) {
						(void)b;
						dispatch_semaphore_signal(slots);
					}];
				}

				[pc commit];
			}

			/* the frame's own picture was not presented: the generated one's present, if any, has to be over first */
			if (!owed)
			{
				dispatch_semaphore_signal(glass);   /* MEASURING ONLY */
				[last waitUntilCompleted];
				dispatch_semaphore_signal(slots);
			}
		}

		dispatch_group_leave(live);
	});
	return 1;
}

/*
 * The GPU's time for a frame, for the pace: from the frame's command
 * buffer once it has completed. And the frame's end for rmb_fg_settle.
 */
void
rmb_fg_watch(id<MTLCommandBuffer> cmd)
{
	dispatch_semaphore_t done = dispatch_semaphore_create(0);

	fg_done[0] = fg_done[1];
	fg_done[1] = done;
	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		if (b.status == MTLCommandBufferStatusCompleted)
		{
			atomic_store(&fg_work, b.GPUEndTime - b.GPUStartTime);
		}

		dispatch_semaphore_signal(done);
	}];
}

/*
 * TWO FRAMES IN FLIGHT WHILE PICTURES ARE GENERATED. Without frame
 * generation three frames may be with the GPU at once
 * (RMB_FRAMES_IN_FLIGHT), and where the GPU is the limit a frame waits
 * for two others before its own work starts. With it a frame's own
 * picture is already held back for the generated one, and the third
 * frame in flight buys no speed: the pace is the GPU's either way. So a
 * frame whose pictures are presented apart (apart, rmb_fg_present's
 * answer) ends only when the frame before it has left the GPU: the next
 * one begins, and the game reads its input for it, that much later. The
 * layer keeps its three drawables. The wait is bounded as a frame slot's
 * is; a frame that presents itself (apart 0) never waits here.
 */
void
rmb_fg_settle(int apart)
{
	dispatch_semaphore_t before = fg_done[0];

	fg_done[0] = nil;

	if (apart && before)
	{
		dispatch_semaphore_wait(before, rmb_deadline(rmb_frame_wait_ms()));
	}

	/*
	 * And it ends only when a pair of pictures is free for the next frame.
	 * Where the GPU is faster than the display takes pictures, every frame
	 * waited for a pair in rmb_fg_present, with its input read and its
	 * drawing encoded: about one frame of delay that bought nothing. The
	 * same wait here comes before the next frame's input. The pair is
	 * given back at once: only this thread takes one.
	 */
	if (apart && fg_glass[0] && getenv("MTL_FG_GLASS"))   /* MEASURING ONLY: the next frame begins when the own picture of the frame before this one is on the display */
	{
		dispatch_semaphore_wait(fg_glass[0], rmb_deadline(100));
	}

	if (apart && fg_slots && (dispatch_semaphore_wait(fg_slots, rmb_deadline(rmb_frame_wait_ms())) == 0))
	{
		dispatch_semaphore_signal(fg_slots);
	}
}

#else /* RMB_HAVE_METALFX */

void
rmb_fg_ask(int on, int cut, float dt, float fov, float znear, float zfar, float refresh)
{
	(void)on;
	(void)cut;
	(void)dt;
	(void)fov;
	(void)znear;
	(void)zfar;
	(void)refresh;
}

void
rmb_fg_release(void)
{
}

void
rmb_fg_view(id<MTLTexture> depth, id<MTLTexture> motion)
{
	(void)depth;
	(void)motion;
}

int
rmb_fg_present(id<MTLCommandBuffer> cmd, id<MTLTexture> frame)
{
	(void)cmd;
	(void)frame;
	return 0;
}

void
rmb_fg_flush(void)
{
}

void
rmb_fg_watch(id<MTLCommandBuffer> cmd)
{
	(void)cmd;
}

void
rmb_fg_settle(int apart)
{
	(void)apart;
}

#endif /* RMB_HAVE_METALFX */
