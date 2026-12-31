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
 * The two pictures go to two drawables of the layer: the generated one is
 * presented first, this frame's own after it has been shown for the pace's
 * half frame (header/rm_fgpace.h; presentDrawable:afterMinimumDuration:,
 * "the minimum time that previous frame should be displayed",
 * MTLCommandBuffer.h). Only with display sync on, where a frame writes its
 * drawable itself (rmb_device.m), on the 8-bit path, and when the frame is
 * the drawable's size.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <TargetConditionals.h>

#if TARGET_OS_OSX
#import <CoreGraphics/CoreGraphics.h>
#endif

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
#include "header/rm_gbuf.h"
#include "header/rm_metalfx.h"
#include "header/rm_fgpace.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_framegen.m is written for ARC: compile it with -fobjc-arc"
#endif

extern id<MTLDevice> rmb_device;
extern CAMetalLayer *rmb_layer;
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
static id<MTLTexture> fg_motion;      /* the view's motion, for the join of this frame */
static id<MTLRenderPipelineState> fg_small_pipe, fg_join_pipe;
static int fg_bad;                    /* something could not be made: not tried again until rmb_fg_release */
static int fg_fw, fg_fh, fg_iw, fg_ih;   /* the frame's and the motion's size the objects were made for */
static int fg_cur;                    /* fg_small[fg_cur] is this frame's */
static unsigned long fg_small_frame;  /* the frame (RMB_FG_FRAME) fg_small[fg_cur] was made in, 0 for none */
static unsigned long fg_mid_frame;    /* the frame fg_mid was made in */
static double fg_half;                /* the pace's half frame for it */
static rm_fg_pace_t fg_pace;
static _Atomic double fg_work;        /* the GPU's seconds for the last frame that completed */

/* what the engine asked for the view being drawn (rmb_fg_ask) */
static struct
{
	int on, cut;
	float dt, fov, znear, zfar;
} fg_ask;

void
rmb_fg_ask(int on, int cut, float dt, float fov, float znear, float zfar)
{
	fg_ask.on = on;
	fg_ask.cut = cut;
	fg_ask.dt = dt;
	fg_ask.fov = fov;
	fg_ask.znear = znear;
	fg_ask.zfar = zfar;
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
		fg_motion = nil;
	}

	fg_fw = fg_fh = fg_iw = fg_ih = 0;
	fg_small_frame = fg_mid_frame = 0;
}

void
rmb_fg_release(void)
{
	rmb_fg_free();
	RMB_FG_DROP(fg_small_pipe, RM_OBJ_STATE);
	RMB_FG_DROP(fg_join_pipe, RM_OBJ_STATE);
	fg_bad = 0;
	rm_fg_pace_reset(&fg_pace);
	atomic_store(&fg_work, 0.0);
	memset(&fg_ask, 0, sizeof(fg_ask));
}

static id<MTLTexture>
rmb_fg_tex(int w, int h, MTLTextureUsage usage)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:RMB_FG_COLOR width:(NSUInteger)w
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

static id<MTLRenderPipelineState>
rmb_fg_pipe(NSString *fragment)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	id<MTLLibrary> lib = rmb_library();
	NSError *e = nil;
	id<MTLRenderPipelineState> p = nil;

	d.vertexFunction = [lib newFunctionWithName:@"rm_vertex_alpha"];
	d.fragmentFunction = [lib newFunctionWithName:fragment];
	d.colorAttachments[0].pixelFormat = RMB_FG_COLOR;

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

/* the interpolator and its pictures for a frame of fw x fh with depth and motion of iw x ih; 0 when one cannot be made */
static int
rmb_fg_make(int fw, int fh, int iw, int ih)
{
	const int sw = (fw + 1) / 2, sh = (fh + 1) / 2;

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

		if (@available(macOS 26.0, iOS 26.0, tvOS 27.2, *))
		{
			if (fg_small_pipe && fg_join_pipe && [MTLFXFrameInterpolatorDescriptor class] &&
				[MTLFXFrameInterpolatorDescriptor supportsDevice:rmb_device])
			{
				MTLFXFrameInterpolatorDescriptor *d = [MTLFXFrameInterpolatorDescriptor new];

				d.colorTextureFormat = RMB_FG_COLOR;
				d.outputTextureFormat = RMB_FG_COLOR;
				d.depthTextureFormat = RMB_FG_DEPTH;
				d.motionTextureFormat = RMB_FG_MOTION;
				d.inputWidth = (NSUInteger)iw;
				d.inputHeight = (NSUInteger)ih;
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
				}
			}
		}
	}

	if (!fg_fx || !fg_small[0] || !fg_small[1] || !fg_mid || !fg_world)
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

/* the display's seconds a picture, 0 when it is not known */
static double
rmb_fg_refresh(void)
{
#if TARGET_OS_OSX
	CGDisplayModeRef m = CGDisplayCopyDisplayMode(CGMainDisplayID());
	double hz = m ? CGDisplayModeGetRefreshRate(m) : 0;

	CGDisplayModeRelease(m);
	return (hz > 1) ? 1.0 / hz : 0;
#else
	return 0;
#endif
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

	step = rm_fg_pace(&fg_pace, CACurrentMediaTime(), atomic_load(&fg_work), rmb_fg_refresh(), cut || !(fg_ask.dt > 0));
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
			fg_fx.colorTexture = fg_small[fg_cur];
			fg_fx.prevColorTexture = fg_small[!fg_cur];
			fg_fx.depthTexture = depth;
			fg_fx.motionTexture = motion;
			fg_fx.outputTexture = fg_mid;
			/* the G-buffer contract: pixels of the render size, previous minus current, +y down; depth not reversed */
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
			fg_fx.shouldResetHistory = NO;
			[fg_fx encodeToCommandBuffer:cmd];
			fg_motion = motion;
			fg_mid_frame = RMB_FG_FRAME;
			fg_half = step.half;
		}
	}
}

/*
 * The frame's end: 1 when this frame has a picture between (rmb_fg_view
 * made one in it) and dst, a drawable's texture, can take it: the
 * frame's size and format. *half is then the pace's half frame.
 */
int
rmb_fg_ready(id<MTLTexture> frame, id<MTLTexture> dst, double *half)
{
	if (!fg_mid_frame || (fg_mid_frame != RMB_FG_FRAME) || !fg_fx || !frame || !dst || !fg_motion ||
		(dst.pixelFormat != RMB_FG_COLOR) || (frame.pixelFormat != RMB_FG_COLOR) || (dst.width != frame.width) ||
		(dst.height != frame.height) || (frame.width != fg_world.width) || (frame.height != fg_world.height))
	{
		return 0;
	}

	*half = fg_half;
	return 1;
}

/* the generated picture into dst, one pass of cmd; 0 when nothing was drawn */
int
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
	[enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[enc endEncoding];
	fg_motion = nil;
	fg_generated++;
	return 1;
}

/* the GPU's time for a frame, for the pace: from the frame's command buffer once it has completed */
void
rmb_fg_watch(id<MTLCommandBuffer> cmd)
{
	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		if (b.status == MTLCommandBufferStatusCompleted)
		{
			atomic_store(&fg_work, b.GPUEndTime - b.GPUStartTime);
		}
	}];
}

#else /* RMB_HAVE_METALFX */

void
rmb_fg_ask(int on, int cut, float dt, float fov, float znear, float zfar)
{
	(void)on;
	(void)cut;
	(void)dt;
	(void)fov;
	(void)znear;
	(void)zfar;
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
rmb_fg_ready(id<MTLTexture> frame, id<MTLTexture> dst, double *half)
{
	(void)frame;
	(void)dst;
	(void)half;
	return 0;
}

int
rmb_fg_join(id<MTLCommandBuffer> cmd, id<MTLTexture> frame, id<MTLTexture> dst)
{
	(void)cmd;
	(void)frame;
	(void)dst;
	return 0;
}

void
rmb_fg_watch(id<MTLCommandBuffer> cmd)
{
	(void)cmd;
}

#endif /* RMB_HAVE_METALFX */
