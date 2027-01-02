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
 * The frame of ref_metal's back end (docs/plans/ref-metal-native.md,
 * section 3): the offscreen colour target (bgra8Unorm) and its
 * depth32Float_stencil8 attachment, the 3D and 2D passes, the readback
 * blit and the present blit. Everything is drawn offscreen, so readback
 * does not depend on the drawable; at the end of the frame the target is
 * blitted to the drawable when one comes within its timeout, and the
 * frame is complete (and counted) without one. Readback follows the
 * shim's mgl_layer_read: end the pass, blit into a shared buffer, commit
 * and wait (bounded), go on with a new command buffer whose next pass
 * loads the target.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <mach/mach_time.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "header/rmb.h"
#include "header/rm_gbuf.h"
#include "header/rm_metalfx.h"
#include "header/rmb_internal.h"
#include "common/mtl_ring.h"
#include "common/mtl_retro_math.h"
#include "common/mtl_bloom_math.h"

#if !__has_feature(objc_arc)
#error "rmb_encode.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern id<MTLCommandQueue> rmb_queue;
extern CAMetalLayer *rmb_layer;
extern dispatch_semaphore_t rmb_frame_sem;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

/* the frame ring of 2D vertices and indices (RMB_RING_BYTES): one shared buffer per frame in flight */
static id<MTLBuffer> ring_buf[RMB_FRAMES_IN_FLIGHT];
static mtl_ring_t ring;
static size_t ring_held;        /* taken off ring.size for draws to come (rmb_ring_hold) */
static unsigned long frames_begun;

/*
 * Changes with every frame command buffer (a split makes a new one), and
 * when the frame ends: a texture whose last draw carries the current value
 * was drawn by the open command buffer (rmb_resource.m).
 */
unsigned long rmb_frame_serial = 1;

/* kept across frames, rebuilt when the size changes */
static id<MTLTexture> color;     /* the frame's: own, or with display sync off a present slot's (FIX51) */
static id<MTLTexture> own;       /* the frame's own colour target, private */
static id<MTLTexture> depth;     /* depth32Float_stencil8, private */
static id<MTLTexture> retro_src; /* TASK184: the scratch target of the Retro pass over the frame (TASK201) and the tone map's copy, made at its first use */
static id<MTLTexture> retro_view_src; /* TASK185: the Retro pass's scratch target over a view's render-size target at its seat in the view */
static id<MTLTexture> keep;      /* FIX533: the last view behind an open menu, private; made at its first use */
static id<MTLBuffer> readbuf;    /* shared, for rmb_read */
static id<MTLTexture> hdr_read;  /* TASK196: rmb_read's 8-bit copy of a float16 frame, made at its first use */
static int color_defined;        /* a pass has written color since it was made */

/* the open frame */
static int frame_open, frame_skipped, frame_passes, frame_depth;
static int frame_stencil;   /* the open pass has a stencil attachment (every stock pass with depth has) */
static int frame_keep;      /* its depth is stored whether or not a split reopens it (rmb_gbuf.m's passes) */
/* the last clear of the frame's colour: how, and the passes and draws of the frame by then (rmb_pass, TASK360) */
static MTLClearColor clear_color;
static int clear_passes;
static unsigned long clear_draws;
static id<MTLBuffer> frame_ring;
static id<MTLCommandBuffer> frame_cmd;
static id<MTLRenderCommandEncoder> frame_enc;

static void
rmb_set_texture(__strong id<MTLTexture> *slot, id<MTLTexture> t)
{
	if (*slot)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_TEXTURE);
	}

	*slot = t;

	if (t)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_TEXTURE);
	}
}

static id<MTLTexture>
rmb_new_target(MTLPixelFormat format, int w, int h, MTLTextureUsage usage)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
			width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];

	d.storageMode = MTLStorageModePrivate;
	d.usage = usage;
	return [rmb_device newTextureWithDescriptor:d];
}

/*
 * Ends the open pass. A 3D pass's depth and stencil are opened with an
 * unknown store action and stored only when keep is set (the split that
 * reopens the 3D pass, rm_split_reopen); otherwise they are dropped, as
 * every pass did before N5.
 */
static void
rmb_end_encoder_keep(int keep)
{
	if (frame_enc)
	{
		if (frame_depth)
		{
			MTLStoreAction a = keep ? MTLStoreActionStore : MTLStoreActionDontCare;

			[frame_enc setDepthStoreAction:frame_keep ? MTLStoreActionStore : a];

			if (frame_stencil)
			{
				[frame_enc setStencilStoreAction:a];
			}
		}

		[frame_enc endEncoding];
		frame_enc = nil;
	}

	rmb_msaa_ended();
}

static void
rmb_end_encoder(void)
{
	rmb_end_encoder_keep(0);
}

static void
rmb_frame_reset(void)
{
	frame_open = frame_skipped = frame_passes = frame_depth = 0;
	frame_stencil = frame_keep = 0;
	rmb_gbuf_frame_reset();
	frame_cmd = nil;
	frame_enc = nil;
	frame_ring = nil;
	rmb_frame_serial++;
}

/* Commits the frame command buffer so far, after the uploads before it. */
static void
rmb_commit_partial(void)
{
	rmb_end_encoder();
	rmb_upload_flush();
	rmb_watch(frame_cmd);
	[frame_cmd commit];
}

static int rmb_pass(const float *clear_rgba, int with_depth);

/* the stencil the next 3D pass clears to (rmb_pass_3d): gl1's glClearStencil */
static unsigned pass_stencil;

int
rmb_frame_begin(int w, int h, int dw, int dh, const float *clear_rgba)
{
	static int once_skip;

	if (frame_open)
	{
		return !frame_skipped;
	}

	if (!rmb_device || !rmb_layer || !rmb_frame_sem || (w <= 0) || (h <= 0))
	{
		return 0;
	}

	frame_open = 1;

	if (dispatch_semaphore_wait(rmb_frame_sem, rmb_deadline(rmb_frame_wait_ms())) != 0)
	{
		frame_skipped = 1;
		rmb_counts.skipped++;

		if (!once_skip)
		{
			once_skip = 1;
			fprintf(stderr, "ref_metal: the GPU still holds every frame slot after %ld ms, skipping a frame\n",
					rmb_frame_wait_ms());
		}

		return 0;
	}

	@autoreleasepool
	{
		MTLTextureUsage rt = MTLTextureUsageRenderTarget;
		/* the colour targets' format: RGBA16Float on r_hdr's float16 path (TASK196), BGRA8Unorm otherwise */
		const MTLPixelFormat fmt = (MTLPixelFormat)rm_hdr_format(rmb_hdr_on());
		/* with display sync off the frame is drawn into a present slot's target, which its present reads (FIX51) */
		id<MTLTexture> slot = rmb_present_take(w, h);
		id<MTLTexture> target;
		rm_frame_held_t held;
		unsigned make;

		/* a format change drops the own target, which is then made again as a missing one is */
		if (own && (own.pixelFormat != fmt))
		{
			rmb_set_texture(&own, nil);
		}

		target = slot ? slot : own;

		/* without the window's pixels the drawable is the frame's size */
		if ((dw <= 0) || (dh <= 0))
		{
			dw = w;
			dh = h;
		}

		held.color = target != nil;
		held.depth = depth != nil;
		held.cw = target ? (int)target.width : 0;
		held.ch = target ? (int)target.height : 0;
		held.zw = depth ? (int)depth.width : 0;
		held.zh = depth ? (int)depth.height : 0;
		held.lw = (int)rmb_layer.drawableSize.width;
		held.lh = (int)rmb_layer.drawableSize.height;
		make = rm_frame_remake(&held, w, h, dw, dh);

		/* a target that failed to allocate is tried again on the next frame */
		if (make & RM_REMAKE_COLOR)
		{
			color_defined = 0;

			if (!slot)
			{
				rmb_set_texture(&own, rmb_new_target(fmt, w, h, rt | MTLTextureUsageShaderRead));
				target = own;
			}
		}

		/*
		 * A present slot's target is already the frame's size
		 * (rmb_present_take), so a new size need not remake the colour
		 * target: rm_frame_remake then names the depth target alone (FIX51,
		 * FIX69).
		 */
		if (make & RM_REMAKE_DEPTH)
		{
			rmb_set_texture(&depth, rmb_new_target(MTLPixelFormatDepth32Float_Stencil8, w, h, rt));
		}

		/* another frame's contents: the first pass clears it (rm_color_load) */
		if (color != target)
		{
			color_defined = 0;
			color = target;
		}

		if (make & RM_REMAKE_DRAWABLE)
		{
			rmb_layer.drawableSize = CGSizeMake(dw, dh);
		}

		frame_cmd = [rmb_queue commandBuffer];
		rmb_frame_serial++;

		/* the frame slot guarantees the frame that last used this ring buffer has completed */
		frame_ring = ring_buf[frames_begun % RMB_FRAMES_IN_FLIGHT];

		if (!frame_ring)
		{
			frame_ring = [rmb_device newBufferWithLength:RMB_RING_BYTES options:MTLResourceStorageModeShared];

			if (frame_ring)
			{
				ring_buf[frames_begun % RMB_FRAMES_IN_FLIGHT] = frame_ring;
				rm_ledger_create(&rmb_ledger, RM_OBJ_BUFFER);
			}
		}

		frames_begun++;
		ring.size = RMB_RING_BYTES;
		ring.used = 0;
		ring_held = 0;

		if (!color || !depth || !frame_cmd || !frame_ring)
		{
			frame_cmd = nil;
			frame_skipped = 1;
			rmb_counts.skipped++;
			rmb_present_commit();   /* nothing to present: the present slot comes back */
			dispatch_semaphore_signal(rmb_frame_sem);
			return 0;
		}
	}

	/* gl1's R_Clear: the frame's first pass, colour cleared with r_clear */
	return rmb_pass(clear_rgba, 0);
}

/*
 * A pass on the colour target, colour as rm_color_load says; depth and
 * stencil only for the 3D pass: with_depth 1 clears them (the view's
 * pass), 2 loads them (the 3D pass a split reopens).
 */
static int
rmb_pass(const float *clear_rgba, int with_depth)
{
	if (!frame_open || frame_skipped || !frame_cmd)
	{
		return 0;
	}

	/* a split inside a pass of a MOTION or GBUFFER view reopens that pass (rmb_gbuf.m) */
	if ((with_depth == 2) && rmb_gbuf_pass_kind())
	{
		return rmb_gbuf_reopen();
	}

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		int ms;

		rmb_end_encoder();

		rp.colorAttachments[0].texture = color;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;

		switch (rm_color_load(clear_rgba != NULL, color_defined, frame_passes == 0))
		{
			case RM_LOAD_CLEAR:
				rp.colorAttachments[0].loadAction = MTLLoadActionClear;
				rp.colorAttachments[0].clearColor = MTLClearColorMake(clear_rgba[0], clear_rgba[1],
						clear_rgba[2], clear_rgba[3]);
				break;
			case RM_LOAD_BLACK:
				/* the frame's first pass, or a new target's undefined contents: black, as the shim's */
				rp.colorAttachments[0].loadAction = MTLLoadActionClear;
				rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
				break;
			default:
				rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
				break;
		}

		if (with_depth)
		{
			MTLLoadAction load = (with_depth == 2) ? MTLLoadActionLoad : MTLLoadActionClear;

			/* the store action is chosen when the pass ends (rmb_end_encoder_keep) */
			rp.depthAttachment.texture = depth;
			rp.depthAttachment.loadAction = load;
			rp.depthAttachment.clearDepth = 1.0;
			rp.depthAttachment.storeAction = MTLStoreActionUnknown;
			rp.stencilAttachment.texture = depth;
			rp.stencilAttachment.loadAction = load;
			rp.stencilAttachment.clearStencil = pass_stencil;
			rp.stencilAttachment.storeAction = MTLStoreActionUnknown;
		}

		if (rp.colorAttachments[0].loadAction == MTLLoadActionClear)
		{
			clear_color = rp.colorAttachments[0].clearColor;
			clear_passes = frame_passes + 1;
			clear_draws = rmb_counts.draws;
		}

		/* the view's pass: with r_msaa_samples in the multisampled targets, resolved into the frame's (TASK360) */
		ms = (with_depth == 1) && rmb_msaa_attach(rp, frame_cmd,
				((clear_passes == frame_passes) && (clear_draws == rmb_counts.draws)) ? &clear_color : NULL);
		frame_enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

		if (!frame_enc)
		{
			return 0;
		}

		if (ms)
		{
			rmb_msaa_begun(frame_enc);
		}

		frame_passes++;
		frame_depth = with_depth != 0;
		frame_stencil = frame_depth;
		frame_keep = 0;
		color_defined = 1;
	}

	return 1;
}

int
rmb_pass_3d(int stencil)
{
	pass_stencil = (stencil > 0) ? (unsigned)(stencil & 0xff) : 0;
	return rmb_pass(NULL, 1);
}

int
rmb_pass_2d(void)
{
	return rmb_pass(NULL, 0);
}

/*
 * MTL_RETRO_TIME set in the environment (a measuring aid, TASK201): one
 * line on stderr for each Retro pass, "ref_metal: retro_ms <ms>", its GPU
 * time from the start of its first encoder to the end of its last, read
 * from timestamps sampled at the encoders' stage boundaries; nothing on a
 * device that samples none there. A pass's two samples are a slot of a
 * ring that the frames in flight never wrap at a view or two a frame.
 * "timerefresh 1" draws 128 views in one frame: its lines repeat the last
 * 32 passes' times.
 */
#define RMB_RETRO_TIME_SLOTS 32

static int retro_timing = -1;   /* -1 not asked yet, 0 off, 1 on */
static id<MTLCounterSampleBuffer> retro_samples;
static MTLTimestamp retro_cal_cpu, retro_cal_gpu;
static uint64_t retro_cal_ns, retro_cal_mach;
static unsigned retro_slot;

/* the slot of this pass's samples (indices 2 slot and 2 slot + 1), -1 when not timing */
static int
rmb_retro_time_slot(void)
{
	if (retro_timing < 0)
	{
		id<MTLCounterSet> ts = nil;

		retro_timing = 0;

		if (!getenv("MTL_RETRO_TIME") || !rmb_device)
		{
			return -1;
		}

		for (id<MTLCounterSet> cs in rmb_device.counterSets)
		{
			if ([cs.name isEqualToString:MTLCommonCounterSetTimestamp])
			{
				ts = cs;
			}
		}

		if (ts && [rmb_device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
		{
			MTLCounterSampleBufferDescriptor *d = [MTLCounterSampleBufferDescriptor new];

			d.counterSet = ts;
			d.storageMode = MTLStorageModeShared;
			d.sampleCount = RMB_RETRO_TIME_SLOTS * 2;
			retro_samples = [rmb_device newCounterSampleBufferWithDescriptor:d error:NULL];
			[rmb_device sampleTimestamps:&retro_cal_cpu gpuTimestamp:&retro_cal_gpu];
			retro_cal_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
			retro_cal_mach = mach_absolute_time();
		}

		retro_timing = retro_samples ? 1 : 0;

		if (retro_timing)
		{
			rm_ledger_create(&rmb_ledger, RM_OBJ_BUFFER);
		}
		else
		{
			fprintf(stderr, "ref_metal: MTL_RETRO_TIME: this device samples no timestamps at the stage boundaries\n");
		}
	}

	return retro_timing ? (int)(retro_slot++ % RMB_RETRO_TIME_SLOTS) : -1;
}

/* GPU ticks in milliseconds, against the correlation taken at the first slot (rmb_rt.m's rmb_rt_ticks_ms) */
static double
rmb_retro_ticks_ms(uint64_t ticks)
{
	static mach_timebase_info_data_t tb;
	MTLTimestamp cpu = 0, gpu = 0;
	double ns_per_tick = 1.0;

	if (tb.denom == 0)
	{
		mach_timebase_info(&tb);
	}

	[rmb_device sampleTimestamps:&cpu gpuTimestamp:&gpu];

	/* no device by now (nil messages leave both at 0): no line for this pass */
	if (!cpu && !gpu)
	{
		return -1.0;
	}

	if ((gpu > retro_cal_gpu) && (cpu > retro_cal_cpu))
	{
		const double dcpu = (double)(cpu - retro_cal_cpu);
		const double dns = (double)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - retro_cal_ns);
		const double dmach = (double)(mach_absolute_time() - retro_cal_mach);
		const double cpu_ns = (fabs(dcpu - dns) <= fabs(dcpu - dmach)) ? dcpu : dcpu * tb.numer / tb.denom;

		ns_per_tick = cpu_ns / (double)(gpu - retro_cal_gpu);
	}

	return (double)ticks * ns_per_tick / 1.0e6;
}

/* a render pass of the slot: its first encoder samples at the start of its vertex stage, its last at the end of its fragment stage */
static void
rmb_retro_time_render(MTLRenderPassDescriptor *rp, int slot, int first, int last)
{
	if (slot < 0)
	{
		return;
	}

	rp.sampleBufferAttachments[0].sampleBuffer = retro_samples;
	rp.sampleBufferAttachments[0].startOfVertexSampleIndex = first ? (NSUInteger)slot * 2 : MTLCounterDontSample;
	rp.sampleBufferAttachments[0].endOfVertexSampleIndex = MTLCounterDontSample;
	rp.sampleBufferAttachments[0].startOfFragmentSampleIndex = MTLCounterDontSample;
	rp.sampleBufferAttachments[0].endOfFragmentSampleIndex = last ? (NSUInteger)slot * 2 + 1 : MTLCounterDontSample;
}

/* the line of the slot, once the command buffer cmd that holds its encoders has completed */
static void
rmb_retro_time_done(id<MTLCommandBuffer> cmd, int slot)
{
	id<MTLCounterSampleBuffer> sb = retro_samples;

	if ((slot < 0) || !sb)
	{
		return;
	}

	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		NSData *d;
		const MTLCounterResultTimestamp *t;

		if (b.status != MTLCommandBufferStatusCompleted)
		{
			return;
		}

		d = [sb resolveCounterRange:NSMakeRange((NSUInteger)slot * 2, 2)];
		t = d ? (const MTLCounterResultTimestamp *)d.bytes : NULL;

		if (t && (d.length >= 2 * sizeof(*t)) && (t[0].timestamp != MTLCounterErrorValue) &&
			(t[1].timestamp != MTLCounterErrorValue) && (t[1].timestamp >= t[0].timestamp))
		{
			const double ms = rmb_retro_ticks_ms(t[1].timestamp - t[0].timestamp);

			if (ms >= 0.0)
			{
				fprintf(stderr, "ref_metal: retro_ms %.4f\n", ms);
			}
		}
	}];
}

/* the second texture of rmb_post_pass's draw, at the fragment's texture 1 (TASK425, the bloom's mix through a copy); nil for none */
static id<MTLTexture> post_tex1;

/*
 * The post-process seat of TASK196's tone map (and, until TASK201, of
 * TASK184's Retro pass, rmb_retro_pass_on below): the
 * open pass ends, the rectangle (clipped to the target) is copied, and
 * one pass of the pipeline pipe() gives writes it back, with bytes at the
 * fragment's buffer 0. 0, the target untouched, outside a frame, for an
 * empty rectangle or when the pipeline did not build. tgt is the frame's
 * colour target or (TASK185, PM3) a view's render-size one; scratch is the
 * copy's slot, made at the first use and again at a new size or format.
 */
static int
rmb_post_pass(id<MTLTexture> tgt, __strong id<MTLTexture> *scratch, id<MTLRenderPipelineState> (*pipe)(void),
		int x, int y, int w, int h, const void *bytes, size_t len)
{
	id<MTLRenderPipelineState> pso;
	int tw, th;

	if (!frame_open || frame_skipped || !frame_cmd || !tgt)
	{
		return 0;
	}

	tw = (int)tgt.width;
	th = (int)tgt.height;

	/* clipped to the target */
	if (x < 0)
	{
		w += x;
		x = 0;
	}

	if (y < 0)
	{
		h += y;
		y = 0;
	}

	w = (x + w > tw) ? tw - x : w;
	h = (y + h > th) ? th - y : h;

	if ((w <= 0) || (h <= 0) || !(pso = pipe()))
	{
		return 0;
	}

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp;
		id<MTLBlitCommandEncoder> blit;
		id<MTLRenderCommandEncoder> enc;
		MTLViewport vp = { (double)x, (double)y, (double)w, (double)h, 0.0, 1.0 };
		MTLScissorRect sc = { (NSUInteger)x, (NSUInteger)y, (NSUInteger)w, (NSUInteger)h };

		if (!*scratch || ((*scratch).width != tgt.width) || ((*scratch).height != tgt.height)
			|| ((*scratch).pixelFormat != tgt.pixelFormat))
		{
			rmb_set_texture(scratch, rmb_new_target(tgt.pixelFormat, tw, th, MTLTextureUsageShaderRead));

			if (!*scratch)
			{
				return 0;
			}
		}

		rmb_end_encoder();
		blit = [frame_cmd blitCommandEncoder];
		[blit copyFromTexture:tgt sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake((NSUInteger)x, (NSUInteger)y, 0)
				sourceSize:MTLSizeMake((NSUInteger)w, (NSUInteger)h, 1) toTexture:*scratch destinationSlice:0
				destinationLevel:0 destinationOrigin:MTLOriginMake((NSUInteger)x, (NSUInteger)y, 0)];
		[blit endEncoding];

		rp = [MTLRenderPassDescriptor renderPassDescriptor];
		rp.colorAttachments[0].texture = tgt;
		rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

		if (!enc)
		{
			return 0;
		}

		if (!rmb_fmt_bind(enc, pso))
		{
			[enc endEncoding];
			return 0;
		}

		[enc setViewport:vp];
		[enc setScissorRect:sc];
		[enc setFragmentTexture:*scratch atIndex:0];

		if (post_tex1)
		{
			[enc setFragmentTexture:post_tex1 atIndex:1];
		}

		[enc setFragmentBytes:bytes length:len atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		[enc endEncoding];
	}

	return 1;
}

/* the passes the last Retro pass took, as said (FIX362); 0 before the first and once the targets are released */
static int retro_said;

/*
 * The Retro pass over the rectangle of the target tgt (clipped to it) at
 * the post-process seat, with no copy of it (TASK201; rm_shaders.metal's
 * rm_fragment_retro_*): the open pass ends; with the filter off, where the
 * device reads its framebuffer (RMB_RETRO_FETCH), one pass writes each
 * pixel in place from its own value; otherwise each pixel is quantized
 * once into the slot scratch (tgt's size and format, made at the first
 * use and again at a new size or format) and a second pass writes the
 * board's average (or, with the filter off, its own bytes) from there into
 * tgt. 0, tgt untouched, outside a frame, for an empty rectangle or when
 * a pipeline did not build. Once drawn, one line says which of the two it
 * was, at the first and when that changes.
 */
static int
rmb_retro_pass_on(id<MTLTexture> tgt, __strong id<MTLTexture> *scratch, int x, int y, int w, int h, int board, float expo)
{
	id<MTLRenderPipelineState> one = nil, quant = nil, box = nil;
	mtl_retro_args_t p;
	int tw, th, slot;

	if (!frame_open || frame_skipped || !frame_cmd || !tgt)
	{
		return 0;
	}

	tw = (int)tgt.width;
	th = (int)tgt.height;

	/* clipped to the target; the output filter holds to the far corner of that rectangle */
	if (x < 0)
	{
		w += x;
		x = 0;
	}

	if (y < 0)
	{
		h += y;
		y = 0;
	}

	w = (x + w > tw) ? tw - x : w;
	h = (y + h > th) ? th - y : h;

	if ((w <= 0) || (h <= 0))
	{
		return 0;
	}

	p.x = x;
	p.y = y;
	p.w = w;
	p.h = h;
	p.board = board;
	p.expo = expo;

	if (board == MTL_RETRO_NO_FILTER)
	{
		one = rmb_retro_pipe(RMB_RETRO_FETCH);
	}

	if (!one && (!(quant = rmb_retro_pipe(RMB_RETRO_QUANT)) || !(box = rmb_retro_pipe(RMB_RETRO_BOX))))
	{
		return 0;
	}

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp;
		id<MTLRenderCommandEncoder> enc;
		MTLViewport vp = { (double)x, (double)y, (double)w, (double)h, 0.0, 1.0 };
		MTLScissorRect sc = { (NSUInteger)x, (NSUInteger)y, (NSUInteger)w, (NSUInteger)h };

		if (!one && (!*scratch || ((*scratch).width != tgt.width) || ((*scratch).height != tgt.height)
			|| ((*scratch).pixelFormat != tgt.pixelFormat)
			|| ((*scratch).usage & (MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead))
			!= (MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead)))
		{
			rmb_set_texture(scratch, rmb_new_target(tgt.pixelFormat, tw, th,
					MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead));

			if (!*scratch)
			{
				return 0;
			}
		}

		rmb_end_encoder();
		slot = rmb_retro_time_slot();

		/* the first of the two passes: the rectangle of tgt quantized into scratch, which holds nothing else that is read */
		if (!one)
		{
			rp = [MTLRenderPassDescriptor renderPassDescriptor];
			rp.colorAttachments[0].texture = *scratch;
			rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
			rp.colorAttachments[0].storeAction = MTLStoreActionStore;
			rmb_retro_time_render(rp, slot, 1, 0);
			enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

			if (!enc)
			{
				return 0;
			}

			if (!rmb_fmt_bind(enc, quant))
			{
				[enc endEncoding];
				return 0;
			}

			[enc setViewport:vp];
			[enc setScissorRect:sc];
			[enc setFragmentTexture:tgt atIndex:0];
			[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
			[enc endEncoding];
		}

		/* the pass into tgt: in place through framebuffer fetch, or the box from scratch */
		rp = [MTLRenderPassDescriptor renderPassDescriptor];
		rp.colorAttachments[0].texture = tgt;
		rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		rmb_retro_time_render(rp, slot, one != nil, 1);
		enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

		if (!enc)
		{
			return 0;
		}

		if (!rmb_fmt_bind(enc, one ? one : box))
		{
			[enc endEncoding];
			return 0;
		}

		rmb_retro_time_done(frame_cmd, slot);
		[enc setViewport:vp];
		[enc setScissorRect:sc];

		if (!one)
		{
			[enc setFragmentTexture:*scratch atIndex:0];
		}

		[enc setFragmentBytes:&p length:sizeof(p) atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		[enc endEncoding];
	}

	if (retro_said != (one ? 1 : 2))
	{
		retro_said = one ? 1 : 2;
		fprintf(stderr, "ref_metal: retro: drawn in %s\n", one ? "one pass, through framebuffer fetch" :
				"two passes, through a scratch target");
	}

	return 1;
}

int
rmb_retro_pass(int x, int y, int w, int h, int board, float expo)
{
	return rmb_retro_pass_on(color, &retro_src, x, y, w, h, board, expo);
}

/* TASK185 (PM3): the same pass over a view's render-size target t, with a scratch target of its own (rmb_gbuf_view_end's seat) */
int
rmb_retro_pass_view(id<MTLTexture> t, int x, int y, int w, int h, int board, float expo)
{
	return rmb_retro_pass_on(t, &retro_view_src, x, y, w, h, board, expo);
}

int
rmb_ripple_pass(int x, int y, int w, int h, float time)
{
	const float r[8] = { x, y, w, h, time };

	return rmb_post_pass(color, &retro_src, rmb_ripple_pipe, x, y, w, h, r, sizeof(r));
}

/* TASK446: said once, when the first view got its mood */
static int mood_said;

int
rmb_mood_pass(int x, int y, int w, int h, float strength)
{
	const float r[4] = { strength, 0, 0, 0 };
	const int ok = rmb_post_pass(color, &retro_src, rmb_mood_pipe, x, y, w, h, r, sizeof(r));

	if (ok && !mood_said)
	{
		mood_said = 1;
		fprintf(stderr, "ref_metal: mood: drawn over the view, through a copy\n");
	}

	return ok;
}

/*
 * TASK425: the bloom's pictures, the largest first, and the shares as they
 * are read from the sources' picture, the size of the first; made at the
 * first pass and again when the view's size changes. bloom_said holds the
 * ways to the frame (1 in place, 2 through a copy) that were said: one
 * line each until the renderer ends, not one for each size or each switch
 * of r_bloom, which a server can change every frame.
 */
static id<MTLTexture> bloom_tex[MTL_BLOOM_LEVELS], bloom_read;
static int bloom_said;

/*
 * The picture of what gives light in the view (rmb_glow_begin), at the size
 * the view is drawn at and in the frame's format, and the copy of the view's
 * depth it is drawn against, from before anything translucent
 * (rmb_glow_keep); its view's rectangle and jitter; whether the depth was
 * kept and the picture drawn since the last one; whether its draws are
 * covers; what is taken off the ring for the 2D layer; and while the stock
 * path draws it, the frame's target and depth, whose place the two have.
 */
static id<MTLTexture> glow_tex, glow_depth, glow_frame, glow_frame_depth;
static rm_viewport_t glow_vp;
static float glow_jitter[2];
static int glow_on, glow_kept, glow_drawn, glow_cover;
static size_t glow_ring;

static void
rmb_bloom_release(void)
{
	int l;

	for (l = 0; l < MTL_BLOOM_LEVELS; l++)
	{
		rmb_set_texture(&bloom_tex[l], nil);
	}

	rmb_set_texture(&bloom_read, nil);
	rmb_set_texture(&glow_tex, nil);
	rmb_set_texture(&glow_depth, nil);
	glow_kept = glow_drawn = 0;
	bloom_said = 0;
}

void
rmb_bloom_drop(void)
{
	const int said = bloom_said;

	if (glow_tex || glow_depth)
	{
		rmb_bloom_release();
		bloom_said = said;   /* a server can switch the bloom every frame: still one line */
	}
}

int
rmb_glow_keep(void)
{
	const id<MTLTexture> from = rmb_gbuf_pass_kind() ? rmb_gbuf_depth() : depth;

	glow_kept = 0;

	/* inside the view's pass alone */
	if (glow_on || !frame_open || frame_skipped || !frame_cmd || !frame_enc || !frame_depth || !from)
	{
		return 0;
	}

	@autoreleasepool
	{
		id<MTLBlitCommandEncoder> blit;

		if (!glow_depth || (glow_depth.width != from.width) || (glow_depth.height != from.height) ||
			(glow_depth.pixelFormat != from.pixelFormat))
		{
			rmb_set_texture(&glow_depth, rmb_new_target(from.pixelFormat, (int)from.width, (int)from.height,
					MTLTextureUsageRenderTarget));
		}

		if (!glow_depth)
		{
			return 0;
		}

		/* the view's pass is closed for the copy and opened again with all that it had, as a split does it */
		rmb_end_encoder_keep(1);
		blit = [frame_cmd blitCommandEncoder];
		[blit copyFromTexture:from toTexture:glow_depth];
		[blit endEncoding];
		glow_kept = rmb_pass(NULL, 2) && (blit != nil);
	}

	return glow_kept;
}

int
rmb_glow_begin(const rm_viewport_t *vp, const float *jitter)
{
	static const float black[4] = { 0, 0, 0, 0 };
	const int gb = rmb_gbuf_pass_kind(), kept = glow_kept;
	const MTLPixelFormat fmt = (MTLPixelFormat)rm_hdr_format(rmb_hdr_on());
	int w, h, ok;

	glow_kept = glow_drawn = 0;   /* each view's depth is for its own sources */

	if (glow_on || !kept || !glow_depth || !frame_open || frame_skipped || !frame_cmd || !frame_enc || !frame_depth || !color)
	{
		return 0;
	}

	w = (int)glow_depth.width;
	h = (int)glow_depth.height;

	@autoreleasepool
	{
		if (!glow_tex || ((int)glow_tex.width != w) || ((int)glow_tex.height != h) || (glow_tex.pixelFormat != fmt))
		{
			rmb_set_texture(&glow_tex, rmb_new_target(fmt, w, h, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead));
		}

		if (!glow_tex)
		{
			return 0;
		}

		rmb_end_encoder();

		if (gb)
		{
			ok = rmb_gbuf_glow_open(glow_tex, glow_depth);
		}
		else
		{
			glow_frame = color;
			glow_frame_depth = depth;
			color = glow_tex;
			depth = glow_depth;
			ok = rmb_pass(black, 2);
		}
	}

	glow_vp = *vp;
	glow_jitter[0] = jitter[0];
	glow_jitter[1] = jitter[1];
	glow_on = 1;
	glow_ring = ring.size - ring.used;
	glow_ring = (glow_ring < RMB_RING_2D) ? glow_ring : RMB_RING_2D;
	ring.size -= glow_ring;

	if (!ok)
	{
		rmb_glow_end();
		glow_drawn = 0;
		return 0;
	}

	return 1;
}

void
rmb_glow_end(void)
{
	if (!glow_on)
	{
		return;
	}

	rmb_end_encoder();
	rmb_gbuf_glow_close();

	if (glow_frame)
	{
		color = glow_frame;
		depth = glow_frame_depth;
		glow_frame = glow_frame_depth = nil;
	}

	ring.size += glow_ring;
	glow_on = glow_cover = 0;
	glow_drawn = 1;
}

void
rmb_glow_cover(int on)
{
	glow_cover = glow_on && on;
}

/* makes *t a picture of w x h pixels unless it is one; 0 when it cannot be made */
static int
rmb_bloom_picture(__strong id<MTLTexture> *t, int w, int h)
{
	if (!*t || ((int)(*t).width != w) || ((int)(*t).height != h))
	{
		rmb_set_texture(t, rmb_new_target(MTLPixelFormatRG11B10Float, w, h, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead));
	}

	return *t != nil;
}

/* one pass of pso over the whole of the picture to, reading from, with b at the fragment's buffer 0 */
static int
rmb_bloom_draw(id<MTLRenderPipelineState> pso, id<MTLTexture> to, id<MTLTexture> from, MTLLoadAction load, const float *b)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLRenderCommandEncoder> enc;

	rp.colorAttachments[0].texture = to;
	rp.colorAttachments[0].loadAction = load;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

	if (!enc)
	{
		return 0;
	}

	[enc setRenderPipelineState:pso];
	[enc setFragmentTexture:from atIndex:0];
	[enc setFragmentBytes:b length:8 * sizeof(float) atIndex:0];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[enc endEncoding];
	return 1;
}

static id<MTLRenderPipelineState>
rmb_bloom_mix_pipe(void)
{
	return rmb_bloom_pipe(RMB_BLOOM_MIX);
}

int
rmb_bloom_pass(int x, int y, int w, int h, float strength)
{
	id<MTLRenderPipelineState> first, down, up, fetch;
	float b[8] = { 0 };
	const int drawn = glow_drawn;
	int tw, th, n, l, ok = 1;
	int gx, gy, gw, gh;   /* the view's rectangle in the sources' picture */
	double fw, fh;
	float cx, cy;

	glow_drawn = 0;   /* each view's sources are read once */

	if (!drawn || !glow_tex || !frame_open || frame_skipped || !frame_cmd || !color || !(strength > 0.0f))
	{
		return 0;
	}

	tw = (int)color.width;
	th = (int)color.height;
	fw = w;
	fh = h;
	gx = (int)glow_vp.x;
	gy = (int)glow_vp.y;
	gw = (int)glow_vp.w;
	gh = (int)glow_vp.h;

	if ((w < 1) || (h < 1) || (gx < 0) || (gy < 0) || (gw < 1) || (gh < 1) ||
		(gx + gw > (int)glow_tex.width) || (gy + gh > (int)glow_tex.height))
	{
		return 0;
	}

	/* clipped to the target; the first picture stays the whole view's, from its corner on */
	cx = (float)x;
	cy = (float)y;

	if (x < 0)
	{
		w += x;
		x = 0;
	}

	if (y < 0)
	{
		h += y;
		y = 0;
	}

	w = (x + w > tw) ? tw - x : w;
	h = (y + h > th) ? th - y : h;
	n = mtl_bloom_levels(gw, gh);

	if ((n <= 0) || (w < 1) || (h < 1))
	{
		return 0;
	}

	first = rmb_bloom_pipe(RMB_BLOOM_FIRST);
	down = rmb_bloom_pipe(RMB_BLOOM_DOWN);
	up = rmb_bloom_pipe(RMB_BLOOM_UP);
	fetch = rmb_bloom_pipe(RMB_BLOOM_FETCH);

	if (!first || !down || !up || (!fetch && !rmb_bloom_mix_pipe()))
	{
		return 0;
	}

	@autoreleasepool
	{
		for (l = 0; l < MTL_BLOOM_LEVELS; l++)
		{
			if (l >= n)
			{
				rmb_set_texture(&bloom_tex[l], nil);
			}
			else if (!rmb_bloom_picture(&bloom_tex[l], mtl_bloom_side(gw, l), mtl_bloom_side(gh, l)))
			{
				return 0;
			}
		}

		if (!rmb_bloom_picture(&bloom_read, mtl_bloom_side(gw, 0), mtl_bloom_side(gh, 0)))
		{
			return 0;
		}

		rmb_end_encoder();

		/* the sources' shares, smoothed into the first picture, then each picture from the one above it */
		b[0] = (float)gx;
		b[1] = (float)gy;
		b[2] = (float)gw;
		b[3] = (float)gh;
		ok = rmb_bloom_draw(first, bloom_read, glow_tex, MTLLoadActionDontCare, b);
		b[0] = b[1] = 0.0f;
		b[2] = (float)bloom_read.width;
		b[3] = (float)bloom_read.height;
		b[4] = 1.0f;
		ok = ok && rmb_bloom_draw(up, bloom_tex[0], bloom_read, MTLLoadActionClear, b);

		for (l = 1; ok && (l < n); l++)
		{
			b[2] = (float)bloom_tex[l].width;
			b[3] = (float)bloom_tex[l].height;
			ok = rmb_bloom_draw(down, bloom_tex[l], bloom_tex[l - 1], MTLLoadActionDontCare, b);
		}

		/* back up, the smallest first, each added into the one above it */
		for (l = n - 2; ok && (l >= 0); l--)
		{
			b[2] = (float)bloom_tex[l].width;
			b[3] = (float)bloom_tex[l].height;
			b[4] = mtl_bloom_step(l, n);
			ok = rmb_bloom_draw(up, bloom_tex[l], bloom_tex[l + 1], MTLLoadActionLoad, b);
		}

		if (!ok)
		{
			return 0;   /* the frame itself is not written yet */
		}

		b[0] = cx;
		b[1] = cy;
		b[2] = glow_jitter[0] / MTL_BLOOM_FIRST;
		b[3] = glow_jitter[1] / MTL_BLOOM_FIRST;
		b[4] = strength * mtl_bloom_weight(0, n);
		b[5] = (float)(gw / (fw * MTL_BLOOM_FIRST));
		b[6] = (float)(gh / (fh * MTL_BLOOM_FIRST));
		b[7] = 0;

		if (fetch)
		{
			MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
			id<MTLRenderCommandEncoder> enc;
			MTLViewport vp = { (double)x, (double)y, (double)w, (double)h, 0.0, 1.0 };
			MTLScissorRect sc = { (NSUInteger)x, (NSUInteger)y, (NSUInteger)w, (NSUInteger)h };

			rp.colorAttachments[0].texture = color;
			rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
			rp.colorAttachments[0].storeAction = MTLStoreActionStore;
			enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

			if (!enc)
			{
				return 0;
			}

			if (!rmb_fmt_bind(enc, fetch))
			{
				[enc endEncoding];
				return 0;
			}

			[enc setViewport:vp];
			[enc setScissorRect:sc];
			[enc setFragmentTexture:bloom_tex[0] atIndex:1];
			[enc setFragmentBytes:b length:sizeof(b) atIndex:0];
			[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
			[enc endEncoding];
		}
		else
		{
			post_tex1 = bloom_tex[0];
			ok = rmb_post_pass(color, &retro_src, rmb_bloom_mix_pipe, x, y, w, h, b, sizeof(b));
			post_tex1 = nil;

			if (!ok)
			{
				return 0;
			}
		}
	}

	if (!(bloom_said & (fetch ? 1 : 2)))
	{
		bloom_said |= fetch ? 1 : 2;
		fprintf(stderr, "ref_metal: bloom: %d pictures from %dx%d down, %u bytes, the frame %s\n", n,
				mtl_bloom_side(gw, 0), mtl_bloom_side(gh, 0), mtl_bloom_bytes(gw, gh), fetch ? "in place" : "through a copy");
	}

	return 1;
}

/* the peak in force under r_hdr 1 (TASK196, HD3), set each frame by rmb_hdr_peak_set: the tone map's and the present's */
static float rmb_hdr_peak = 1.0f;

void
rmb_hdr_peak_set(float peak)
{
	rmb_hdr_peak = (peak > 1.0f) ? peak : 1.0f;
}

int
rmb_tonemap_pass(int x, int y, int w, int h)
{
	const float peak = rmb_hdr_peak;

	/* the float16 path's target only: a stock frame, or one drawn before a switch, is never mapped */
	if (!rmb_hdr_on() || !color || (color.pixelFormat != MTLPixelFormatRGBA16Float))
	{
		return 0;
	}

	return rmb_post_pass(color, &retro_src, rmb_tonemap_pipe, x, y, w, h, &peak, sizeof(peak));
}

/*
 * FIX533: the view kept for an open menu. A scene that the GPU did not
 * finish (an app that left the screen may not draw) leaves nothing to
 * show, so each kept view has a number, and its completion marks it as
 * done or as failed; the completion of an earlier one says nothing of it.
 */
static unsigned keep_n;                 /* the number of the kept view */
static atomic_uint keep_done;           /* the last one the GPU is through with */
static atomic_uint keep_failed;         /* the last one it did not draw */

/* the whole of from into to, in the frame's command buffer; the next draw opens a pass that loads the target */
static void
rmb_keep_copy(id<MTLTexture> from, id<MTLTexture> to)
{
	@autoreleasepool
	{
		id<MTLBlitCommandEncoder> blit;

		rmb_end_encoder();
		blit = [frame_cmd blitCommandEncoder];
		[blit copyFromTexture:from sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
				sourceSize:MTLSizeMake(from.width, from.height, 1) toTexture:to destinationSlice:0
				destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
		[blit endEncoding];
	}
}

static int
rmb_keep_fits(void)
{
	return keep && color && (keep.width == color.width) && (keep.height == color.height) &&
		(keep.pixelFormat == color.pixelFormat);
}

int
rmb_keep_take(void)
{
	unsigned n;

	if (!rmb_frame_drawing() || !color || !color_defined)
	{
		return 0;
	}

	if (!rmb_keep_fits())
	{
		rmb_set_texture(&keep, nil);
		rmb_set_texture(&keep, rmb_new_target(color.pixelFormat, (int)color.width, (int)color.height,
				MTLTextureUsageShaderRead));

		if (!keep)
		{
			return 0;
		}
	}

	rmb_keep_copy(color, keep);
	n = ++keep_n;
	[frame_cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		if (b.status != MTLCommandBufferStatusCompleted)
		{
			atomic_store(&keep_failed, n);
		}

		atomic_store(&keep_done, n);
	}];
	return 1;
}

int
rmb_keep_show(void)
{
	if (!rmb_frame_drawing() || !rmb_keep_held())
	{
		return 0;
	}

	rmb_keep_copy(keep, color);
	return 1;
}

int
rmb_keep_held(void)
{
	return rmb_keep_fits() && (atomic_load(&keep_failed) != keep_n);
}

int
rmb_keep_busy(void)
{
	return keep && (atomic_load(&keep_done) != keep_n);
}

void
rmb_keep_drop(void)
{
	rmb_set_texture(&keep, nil);
	keep_n++;   /* what is still in flight is of no kept view */
}

/*
 * metal_hdr_probe (TASK196, HD3): one pixel of the drawable, read after
 * the present has written it and before it is presented, into probe_buf.
 * probe_word holds the probe's generation and state together
 * (rm_probe_word: RM_PROBE_IDLE, _ASKED, _COPYING, _READ once the copy's
 * command buffer completed), and every change is a compare-and-swap of
 * the whole word. A new ask or a cancel from the main thread moves the
 * generation on, so a completion from before it, whose expected word
 * names the old generation, swaps nothing: a re-ask and a new copy
 * between a copy and its completion leave the new probe's word unmatched.
 */
static id<MTLBuffer> probe_buf;
static int probe_x, probe_y, probe_fmt;
static atomic_uint probe_word;

void
rmb_hdr_probe_ask(int x, int y)
{
	const int arm = (x >= 0) && (y >= 0);
	unsigned w = atomic_load(&probe_word);

	if (arm)
	{
		probe_x = x;
		probe_y = y;
	}

	/* the next generation; a completion that swapped in between is overwritten, as a re-ask must */
	while (!atomic_compare_exchange_weak(&probe_word, &w, rm_probe_ask_word(w, arm)))
	{
	}
}

int
rmb_hdr_probe_take(int *fmt, int *x, int *y, unsigned char px[8])
{
	unsigned w = atomic_load(&probe_word);

	if ((rm_probe_state(w) != RM_PROBE_READ) || !probe_buf)
	{
		return 0;
	}

	*fmt = probe_fmt;
	*x = probe_x;
	*y = probe_y;
	memcpy(px, probe_buf.contents, 8);

	/* idle in the same generation (only the main thread leaves RM_PROBE_READ, so this matches) */
	atomic_compare_exchange_strong(&probe_word, &w, rm_probe_word(rm_probe_gen(w), RM_PROBE_IDLE));
	return 1;
}

/* at the present, the drawable written: the asked pixel (held to the drawable) copied out by cmd */
static void
rmb_hdr_probe_copy(id<MTLCommandBuffer> cmd, id<MTLTexture> dst)
{
	const int f16 = (dst.pixelFormat == MTLPixelFormatRGBA16Float);
	const NSUInteger bpp = f16 ? 8 : 4;
	unsigned w = atomic_load(&probe_word);
	unsigned word;

	if ((rm_probe_state(w) != RM_PROBE_ASKED) || !dst.width || !dst.height)
	{
		return;
	}

	if (!probe_buf)
	{
		probe_buf = [rmb_device newBufferWithLength:16 options:MTLResourceStorageModeShared];

		if (!probe_buf)
		{
			return;
		}
	}

	/* this generation's copy: the word its completion expects */
	word = rm_probe_word(rm_probe_gen(w), RM_PROBE_COPYING);

	if (!atomic_compare_exchange_strong(&probe_word, &w, word))
	{
		return;
	}

	probe_x = ((NSUInteger)probe_x < dst.width) ? probe_x : (int)dst.width - 1;
	probe_y = ((NSUInteger)probe_y < dst.height) ? probe_y : (int)dst.height - 1;
	probe_fmt = (int)dst.pixelFormat;
	memset(probe_buf.contents, 0, 16);

	if (f16 || (dst.pixelFormat == MTLPixelFormatBGRA8Unorm))
	{
		id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];

		[blit copyFromTexture:dst sourceSlice:0 sourceLevel:0
				sourceOrigin:MTLOriginMake((NSUInteger)probe_x, (NSUInteger)probe_y, 0) sourceSize:MTLSizeMake(1, 1, 1)
				toBuffer:probe_buf destinationOffset:0 destinationBytesPerRow:bpp destinationBytesPerImage:bpp];
		[blit endEncoding];
	}

	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		unsigned want = word;

		(void)b;

		/* RM_PROBE_READ only while the word is still this generation's copy */
		atomic_compare_exchange_strong(&probe_word, &want, rm_probe_word(rm_probe_gen(word), RM_PROBE_READ));
	}];
}

void
rmb_target_size(int *w, int *h)
{
	*w = color ? (int)color.width : 0;
	*h = color ? (int)color.height : 0;
}

int
rmb_read(unsigned char *bgra, size_t len)
{
	int ok, own;

	/* a target no pass has written holds undefined contents: never read it */
	if (!color || !color_defined || (frame_open && (frame_skipped || !frame_cmd)))
	{
		return 0;
	}

	@autoreleasepool
	{
		NSUInteger w = color.width, h = color.height, row = w * 4, need = row * h;
		id<MTLCommandBuffer> cmd;
		id<MTLBlitCommandEncoder> blit;
		/* r_hdr's float16 path (TASK196): its SDR fallback, made by rm_fragment_hdr_read into an 8-bit copy */
		const int hdr = color.pixelFormat != MTLPixelFormatBGRA8Unorm;
		id<MTLRenderPipelineState> hdr_pso = hdr ? rmb_hdr_read_pipe() : nil;
		id<MTLTexture> src = color;

		if ((len < need) || (hdr && !hdr_pso))
		{
			return 0;
		}

		if (hdr && (!hdr_read || (hdr_read.width != w) || (hdr_read.height != h)))
		{
			rmb_set_texture(&hdr_read, rmb_new_target(MTLPixelFormatBGRA8Unorm, (int)w, (int)h,
					MTLTextureUsageRenderTarget));

			if (!hdr_read)
			{
				return 0;
			}
		}

		/* inside a frame: what was drawn so far (the first pass opens in rmb_frame_begin) */
		if (frame_open && (frame_passes == 0) && !rmb_pass(NULL, 0))
		{
			return 0;
		}

		rmb_end_encoder();
		rmb_upload_flush();     /* the frame reads what was written before it */
		own = !frame_open;
		cmd = own ? [rmb_queue commandBuffer] : frame_cmd;

		if (!cmd)
		{
			return 0;
		}

		if (!readbuf || readbuf.length < need)
		{
			if (readbuf)
			{
				rm_ledger_destroy(&rmb_ledger, RM_OBJ_BUFFER);
			}

			readbuf = [rmb_device newBufferWithLength:need options:MTLResourceStorageModeShared];

			if (!readbuf)
			{
				return 0;
			}

			rm_ledger_create(&rmb_ledger, RM_OBJ_BUFFER);
		}

		if (hdr)
		{
			MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
			id<MTLRenderCommandEncoder> enc;

			rp.colorAttachments[0].texture = hdr_read;
			rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
			rp.colorAttachments[0].storeAction = MTLStoreActionStore;
			enc = [cmd renderCommandEncoderWithDescriptor:rp];
			[enc setRenderPipelineState:hdr_pso];
			[enc setFragmentTexture:color atIndex:0];
			[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
			[enc endEncoding];
			src = hdr_read;
		}

		blit = [cmd blitCommandEncoder];
		[blit copyFromTexture:src
				sourceSlice:0
				sourceLevel:0
				sourceOrigin:MTLOriginMake(0, 0, 0)
				sourceSize:MTLSizeMake(w, h, 1)
				toBuffer:readbuf
				destinationOffset:0
				destinationBytesPerRow:row
				destinationBytesPerImage:need];
		[blit endEncoding];

		ok = rmb_commit_wait(cmd);

		if (!own)
		{
			/* the rest of the frame goes on a new command buffer; its next pass loads */
			frame_cmd = [rmb_queue commandBuffer];
			rmb_frame_serial++;
		}

		if (!ok)
		{
			/* the GPU may still write it; the command buffer keeps it alive */
			readbuf = nil;
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_BUFFER);
			return 0;
		}

		memcpy(bgra, readbuf.contents, need);
	}

	rmb_counts.readbacks++;
	return 1;
}

/* MTL_GPU_TIME is set (rmb_device.m's rmb_watch prints the GPU time of each command buffer) */
static int
rmb_frame_timing(void)
{
	static int timing = -1;

	if (timing < 0)
	{
		timing = getenv("MTL_GPU_TIME") != NULL;
	}

	return timing;
}

/*
 * FIX53: a layer that is not opaque (r_vsync 0) is blended with what is
 * behind the window, so every drawable pixel needs alpha 1. The frame's
 * blended draws leave alpha below 1 and the copy brings it over: this
 * pass writes alpha 1, and only alpha, over the drawable after it. Its
 * pipeline is built with the others (rmb_resources_open) and is nil when
 * that failed: the frames are then presented without the pass, and one
 * line says so. FIX51 folds the copy and this pass into one
 * (rmb_present_pass); this pass is left for when that pass's pipeline
 * was not built.
 */
static int rmb_alpha_reported;

/* Alpha 1 over the whole of tex, colour untouched. */
static void
rmb_force_alpha(id<MTLCommandBuffer> cmd, id<MTLTexture> tex)
{
	id<MTLRenderPipelineState> pso = rmb_alpha_pipe();
	MTLRenderPassDescriptor *rp;
	id<MTLRenderCommandEncoder> enc;

	if (!pso)
	{
		if (!rmb_alpha_reported)
		{
			rmb_alpha_reported = 1;
			fprintf(stderr, "ref_metal: no alpha pass (its pipeline was not built): "
					"the window shows the frame's own alpha\n");
		}

		return;
	}

	rp = [MTLRenderPassDescriptor renderPassDescriptor];
	rp.colorAttachments[0].texture = tex;
	rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = [cmd renderCommandEncoderWithDescriptor:rp];

	if (rmb_fmt_bind(enc, pso))
	{
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	}

	[enc endEncoding];
}

/* the safe rectangle's insets of the present (rmb_present_inset_set), 0 for the whole drawable */
static rm_inset_t rmb_inset;

void
rmb_present_inset_set(const rm_inset_t *in)
{
	rm_inset_t v = { 0, 0, 0, 0 };

	if (in)
	{
		v.left = (in->left > 0) ? in->left : 0;
		v.top = (in->top > 0) ? in->top : 0;
		v.right = (in->right > 0) ? in->right : 0;
		v.bottom = (in->bottom > 0) ? in->bottom : 0;
	}

	rmb_inset = v;
}

/*
 * FIX51: the frame onto the drawable of a layer that is not opaque, in one
 * pass: the frame's rows of r with alpha 1 (rm_fragment_present), the rest
 * of the drawable black, as the copy and FIX53's alpha pass leave it.
 * Returns 0 when pso could not be bound (rmb_fmt_bind): nothing was drawn,
 * and the drawable is not presented (FIX133).
 */
static int
rmb_present_pass(id<MTLCommandBuffer> cmd, id<MTLRenderPipelineState> pso, id<MTLTexture> dst, const rm_present_t *r)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLRenderCommandEncoder> enc;
	MTLViewport vp = { (double)r->dst_x, (double)r->dst_y, (double)r->w, (double)r->h, 0.0, 1.0 };
	int ofs[2] = { -r->dst_x, r->src_y - r->dst_y };   /* the frame's pixel of a drawable pixel */
	int whole = ((NSUInteger)r->w == dst.width) && ((NSUInteger)r->h == dst.height);

	rp.colorAttachments[0].texture = dst;
	rp.colorAttachments[0].loadAction = whole ? MTLLoadActionDontCare : MTLLoadActionClear;
	rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = [cmd renderCommandEncoderWithDescriptor:rp];

	if (!rmb_fmt_bind(enc, pso))
	{
		[enc endEncoding];
		return 0;
	}

	[enc setViewport:vp];
	[enc setFragmentTexture:color atIndex:0];
	[enc setFragmentBytes:ofs length:sizeof(ofs) atIndex:0];

	/* r_hdr's present (TASK196, HD3) holds each channel to the peak in force */
	if (rmb_hdr_on())
	{
		[enc setFragmentBytes:&rmb_hdr_peak length:sizeof(rmb_hdr_peak) atIndex:1];
	}

	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[enc endEncoding];
	return 1;
}

void
rmb_frame_end(void)
{
	if (!frame_open)
	{
		return;
	}

	if (frame_skipped || !frame_cmd)
	{
		if (!frame_skipped)
		{
			rmb_present_commit();   /* nothing to present: the present slot comes back */
			dispatch_semaphore_signal(rmb_frame_sem);
		}

		rmb_frame_reset();
		return;
	}

	@autoreleasepool
	{
		dispatch_semaphore_t sem = rmb_frame_sem;
		id<CAMetalDrawable> drawable;

		if (frame_passes == 0)
		{
			rmb_pass(NULL, 0);
		}

		rmb_end_encoder();

		/*
		 * MTL_GPU_TIME (a measuring aid, TASK54): the frame's drawing is
		 * committed on its own, named, before the copy to the drawable, so
		 * its GPU time leaves out the wait for a drawable the display holds.
		 * So it is while the GPU's time is measured (TASK374), which waits
		 * for nothing below
		 */
		if (rmb_frame_timing() || rmb_busy_on())
		{
			frame_cmd.label = @"ref_metal frame";
			rmb_upload_flush();
			rmb_watch(frame_cmd);
			[frame_cmd commit];
			frame_cmd = [rmb_queue commandBuffer];
			frame_cmd.label = @"ref_metal present";
		}

		drawable = rmb_next_drawable();   /* with display sync off, nil when none is ready (FIX51) */

		if (drawable)
		{
			id<MTLTexture> dst = drawable.texture;
			/* the frame's command buffer, or with display sync off the present queue's, which reads color (FIX51) */
			id<MTLCommandBuffer> pcmd = rmb_present_begin(frame_cmd);
			/* r_hdr's float16 path (TASK196): always the pass, which decodes the frame to linear light once */
			const int hdr = rmb_hdr_on();
			id<MTLRenderPipelineState> pso = hdr ? rmb_present_hdr_pipe() : rmb_layer.opaque ? nil : rmb_present_pipe();
			rm_present_t r;
			/* at gl1's place: the frame's bottom-left corner on the drawable's (FIX45) */
			int region = rm_present_region_in((int)color.width, (int)color.height, (int)dst.width, (int)dst.height, &rmb_inset, &r);

			/*
			 * a drawable or a frame of the other format (r_hdr switched while it was held) is not presented,
			 * nor a float16 frame without its present pipeline or with a draw skipped (rmb_fmt_bind, FIX133)
			 */
			region = rmb_present_region(region, dst.pixelFormat == color.pixelFormat, hdr, pso != nil);

			if (region && pso)
			{
				/* a layer that is not opaque: the copy and the alpha 1 of FIX53 in one pass (FIX51) */
				if (!rmb_present_pass(pcmd, pso, dst, &r))
				{
					region = 0;   /* nothing written: not presented */
				}
			}
			else if (region)
			{
				id<MTLBlitCommandEncoder> blit;

				/* a smaller frame: the rest of the drawable black, as the shim's whole-window clear */
				if (((NSUInteger)r.w < dst.width) || ((NSUInteger)r.h < dst.height))
				{
					MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

					rp.colorAttachments[0].texture = dst;
					rp.colorAttachments[0].loadAction = MTLLoadActionClear;
					rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
					rp.colorAttachments[0].storeAction = MTLStoreActionStore;
					[[pcmd renderCommandEncoderWithDescriptor:rp] endEncoding];
				}

				blit = [pcmd blitCommandEncoder];

				[blit copyFromTexture:color sourceSlice:0 sourceLevel:0
						sourceOrigin:MTLOriginMake(0, (NSUInteger)r.src_y, 0)
						sourceSize:MTLSizeMake((NSUInteger)r.w, (NSUInteger)r.h, 1)
						toTexture:dst destinationSlice:0 destinationLevel:0
						destinationOrigin:MTLOriginMake((NSUInteger)r.dst_x, (NSUInteger)r.dst_y, 0)];
				[blit endEncoding];

				if (!rmb_layer.opaque)
				{
					rmb_force_alpha(pcmd, dst);
				}
			}

			/* metal_hdr_probe (TASK196): the pixel as presented, after the present wrote it */
			if (region)
			{
				rmb_hdr_probe_copy(pcmd, dst);
			}

			/* a drawable nothing wrote is not presented (FIX133) */
			rmb_present_written(pcmd, drawable, region);
		}
		else
		{
			rmb_counts.no_drawable++;
		}

		rmb_upload_flush();     /* committed ahead of the frame that reads it */
		rmb_watch(frame_cmd);   /* first: it counts before the slot is given back */
		[frame_cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
			(void)b;
			dispatch_semaphore_signal(sem);
		}];

		/*
		 * MTL_GPU_TIME: the next frame starts on an idle GPU (bounded), so
		 * its drawing's time holds no wait on this frame's present (TASK54)
		 */
		if (rmb_frame_timing())
		{
			dispatch_semaphore_t idle = dispatch_semaphore_create(0);

			[frame_cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
				(void)b;
				dispatch_semaphore_signal(idle);
			}];
			[frame_cmd commit];
			dispatch_semaphore_wait(idle, rmb_deadline(rmb_frame_wait_ms()));
		}
		else
		{
			[frame_cmd commit];
		}

		rmb_present_commit();   /* after the frame it copies (FIX51) */
	}

	rmb_counts.frames++;
	rmb_frame_reset();
}

/* Commits an open frame without presenting it; its slot comes back when it completes. */
void
rmb_encode_abandon(void)
{
	if (frame_open && !frame_skipped && frame_cmd)
	{
		@autoreleasepool
		{
			dispatch_semaphore_t sem = rmb_frame_sem;

			rmb_end_encoder();
			rmb_upload_flush();
			rmb_watch(frame_cmd);
			[frame_cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
				(void)b;
				dispatch_semaphore_signal(sem);
			}];
			[frame_cmd commit];
			rmb_present_commit();   /* nothing presented: the present slot comes back (FIX51) */
		}
	}

	rmb_frame_reset();
}

/* Releases the targets; one that is still alive afterwards is counted as unreleased. */
void
rmb_encode_release(void)
{
	__weak id<MTLTexture> wc, wd;
	__weak id<MTLBuffer> wb;
	int i;

	@autoreleasepool
	{
		wc = own;
		wd = depth;
		wb = readbuf;

		for (i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
		{
			if (ring_buf[i])
			{
				ring_buf[i] = nil;
				rm_ledger_destroy(&rmb_ledger, RM_OBJ_BUFFER);
			}
		}

		rmb_alpha_reported = 0;

		color_defined = 0;
		color = nil;   /* own, or a present slot's, which rmb_device.m dropped */
		rmb_set_texture(&own, nil);
		rmb_set_texture(&depth, nil);
		rmb_set_texture(&retro_src, nil);
		rmb_set_texture(&retro_view_src, nil);
		rmb_set_texture(&hdr_read, nil);
		rmb_bloom_release();
		rmb_keep_drop();
		rmb_msaa_drop();

		/* MTL_RETRO_TIME's, asked again on the next device */
		if (retro_samples)
		{
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_BUFFER);
			retro_samples = nil;
		}

		retro_timing = -1;
		retro_said = 0;

		/* metal_hdr_probe: its buffer, and the word idle in the next generation, so no completion still in flight matches a later probe */
		probe_buf = nil;
		probe_x = probe_y = probe_fmt = 0;
		atomic_store(&probe_word, rm_probe_ask_word(atomic_load(&probe_word), 0));

		rmb_gbuf_release();
		rmb_fx_release();

		if (readbuf)
		{
			readbuf = nil;
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_BUFFER);
		}
	}

	rmb_ledger.unreleased += (wc ? 1 : 0) + (wd ? 1 : 0) + (wb ? 1 : 0);
}

/*
 * The in-frame reuse split (section 3): the draws so far are committed
 * (after the uploads before them) and the frame goes on with a new
 * command buffer, whose next pass loads the target.
 */
void
rmb_encode_split(void)
{
	rm_reopen_t reopen;

	if (!frame_open || frame_skipped || !frame_cmd)
	{
		return;
	}

	reopen = rm_split_reopen(frame_enc != nil, frame_depth);

	@autoreleasepool
	{
		/* a 3D pass keeps its depth and stencil for the pass that goes on after the write */
		rmb_end_encoder_keep(reopen == RM_REOPEN_3D_KEEP);
		rmb_commit_partial();
		frame_cmd = [rmb_queue commandBuffer];
		rmb_frame_serial++;
	}

	rmb_counts.splits++;

	if (reopen == RM_REOPEN_3D_KEEP)
	{
		rmb_pass(NULL, 2);
	}
}

/* where viddef lies in the frame (rmb_2d_place_set), 0 for the whole frame */
static rm_inset_t rmb_2d_place;

void
rmb_2d_place_set(const rm_inset_t *place)
{
	static const rm_inset_t none;

	rmb_2d_place = place ? *place : none;
}

static float rmb_2d_bright = 1.0f;

void
rmb_2d_bright_set(float scale)
{
	rmb_2d_bright = scale;
}

void
rmb_clear(const float *rgba)
{
	rmb_pass(rgba, 0);
}

_Static_assert(sizeof(rmb_vert2d_t) == 48, "rm_shaders.metal's rm_vertex2d, 48 bytes");
_Static_assert(sizeof(rm_avert_t) == 48, "rm_avert's 48 bytes (rm_shaders.metal, rm_gbuf.metal)");

/* one indexed draw of n vertices with count indices (rm_fan_indices or rm_quad_indices made them) */
static int
rmb_draw_2d_idx(int pipe, int tex, int smp, int sharp, const rmb_vert2d_t *v, int n,
		const unsigned short *idx, int count, const float *mvp)
{
	size_t vbytes = (size_t)(n > 0 ? n : 0) * sizeof(rmb_vert2d_t);
	long vat, iat;

	if (!frame_open || frame_skipped || !frame_cmd || !count)
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	@autoreleasepool
	{
		id<MTLRenderPipelineState> ps = rmb_pipe(pipe);
		id<MTLTexture> t = tex ? rmb_texture_for_draw(tex) : nil;
		id<MTLSamplerState> ss = rmb_sampler(smp);

		int textured = rm_pipe_2d_textured(pipe);

		/* a textured pipeline without a texture is a skip, never a draw on whatever was bound */
		if (!ps || (textured && !t) || (t && !ss))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		/* the 2D pipelines have no depth: a draw after the 3D pass opens the 2D pass */
		if ((!frame_enc || frame_depth) && !rmb_pass(NULL, 0))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		vat = mtl_ring_alloc(&ring, vbytes);
		iat = vat < 0 ? -1 : mtl_ring_alloc(&ring, (size_t)count * sizeof(idx[0]));

		if (iat < 0)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy((unsigned char *)frame_ring.contents + vat, v, vbytes);
		memcpy((unsigned char *)frame_ring.contents + iat, idx, (size_t)count * sizeof(idx[0]));

		if (!rmb_fmt_bind(frame_enc, ps))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		{
			rm_viewport_t r;

			/* the scissor cuts what the client draws past viddef's edges (the tiles, the console's background) */
			rm_2d_rect((int)color.width, (int)color.height, &rmb_2d_place, &r);
			[frame_enc setViewport:(MTLViewport){ r.x, r.y, r.w, r.h, r.znear, r.zfar }];
			[frame_enc setScissorRect:(MTLScissorRect){ (NSUInteger)r.x, (NSUInteger)r.y, (NSUInteger)r.w, (NSUInteger)r.h }];
		}

		[frame_enc setVertexBuffer:frame_ring offset:(NSUInteger)vat atIndex:0];
		[frame_enc setVertexBytes:mvp length:16 * sizeof(float) atIndex:1];

		{
			/* rm_params2d: the sharp-bilinear switch (metal_2d_sharp), the brightness (r_2d_brightness), padding */
			const float params[4] = { sharp ? 1.0f : 0.0f, rmb_2d_bright, 0, 0 };

			[frame_enc setFragmentBytes:params length:sizeof(params) atIndex:0];
		}

		if (t)
		{
			[frame_enc setFragmentTexture:t atIndex:0];
			[frame_enc setFragmentSamplerState:ss atIndex:0];
		}

		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)count
				indexType:MTLIndexTypeUInt16
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)iat];
	}

	rmb_counts.draws++;
	return 1;
}


int
rmb_draw_2d(int pipe, int tex, int smp, int sharp, const rmb_vert2d_t *v, int n, const float *mvp)
{
	unsigned short idx[3 * 62];
	int count = rm_fan_indices(n, idx, (int)(sizeof(idx) / sizeof(idx[0])));

	return rmb_draw_2d_idx(pipe, tex, smp, sharp, v, n, idx, count, mvp);
}

int
rmb_draw_2d_quads(int pipe, int tex, int smp, int sharp, const rmb_vert2d_t *v, int nquads, const float *mvp)
{
	unsigned short idx[6 * RM_BATCH_QUADS];
	int count = ((nquads >= 1) && (nquads <= RM_BATCH_QUADS))
			? rm_quad_indices(nquads, idx, (int)(sizeof(idx) / sizeof(idx[0]))) : 0;

	return rmb_draw_2d_idx(pipe, tex, smp, sharp, v, count ? nquads * 4 : 0, idx, count, mvp);
}

/* ---- the 3D pass (N4) ----------------------------------------------------------- */

/* rm_shaders.metal's rm_uniforms3d: mvp and the colour */
typedef struct
{
	float mvp[16];
	float color[4];
} rmb_uniforms3d_t;

_Static_assert(sizeof(rmb_uniforms3d_t) == 80, "rm_uniforms3d's 80 bytes (rm_shaders.metal, rm_gbuf.metal)");

/* TASK110 slice 3a: set while a marked draw's non-zero stencil reference is the encoder's */
static int rmb_ref_marked;

/* after a marked draw the reference goes back to 0, so no later state inherits the mark; nothing at default */
static void
rmb_draw_3d_unmark(void)
{
	if (rmb_ref_marked)
	{
		rmb_ref_marked = 0;
		[frame_enc setStencilReferenceValue:0];
	}
}

/* r_pixel_dlights (TASK382) */
static rm_plights_t rmb_lights;

_Static_assert(sizeof(rm_plights_t) == 1056, "rm_plights's 1056 bytes (common/mtl_pixel_lights.h)");

void
rmb_draw_lights(const rm_plights_t *l)
{
	if (l && (l->count > 0.0f))
	{
		rmb_lights = *l;
	}
	else
	{
		rmb_lights.count = 0.0f;
	}
}

/* the lightmapped draw's pipeline, and what the one with lights reads beside the stock one */
static int
rmb_lm_pipe(void)
{
	return (rmb_lights.count > 0.0f) ? RM_PIPE_WORLD_LIT : RM_PIPE_WORLD_LM;
}

static void
rmb_bind_lights(void)
{
	if (rmb_lights.count > 0.0f)
	{
		[frame_enc setVertexBytes:&rmb_lights length:sizeof(rmb_lights) atIndex:5];
		[frame_enc setFragmentBytes:&rmb_lights length:sizeof(rmb_lights) atIndex:5];
	}
}

static int rmb_offset;   /* gl_zfix, for the draws of a brush entity */

void
rmb_depth_offset(int on)
{
	rmb_offset = on;
}

/*
 * The state of a 3D draw: the shim's mgl_layer_draw sets the depth state,
 * GL's counter-clockwise front faces and the cull mode, and the viewport
 * of mgl_compute_raster on every draw.
 */
static int
rmb_draw_3d_state(int pipe, int ds, const float *mvp, const float *rgba, const rm_viewport_t *vp, int cull)
{
	id<MTLRenderPipelineState> ps = rmb_gbuf_pipe3d(pipe);   /* the stock one outside rmb_gbuf.m's passes */
	unsigned rref = 0;

	rmb_draw_3d_unmark();   /* a draw that returned before drawing */
	/* TASK110 slice 3a: the stock state, but a forward draw's marking one in the region view */
	id<MTLDepthStencilState> dss = rmb_gbuf_region_ds(ds, rmb_depth_state(ds), &rref);
	rmb_uniforms3d_t u;

	/* only inside the 3D pass, whose depth the draws test */
	if (!frame_open || frame_skipped || !frame_cmd || !frame_enc || !frame_depth || !ps || !dss)
	{
		return 0;
	}

	memset(&u, 0, sizeof(u));
	memcpy(u.mvp, mvp, sizeof(u.mvp));
	memcpy(u.color, rgba, sizeof(u.color));

	if (glow_cover)
	{
		u.color[0] = u.color[1] = u.color[2] = 0.0f;
		u.color[3] = mtl_bloom_cover(u.color[3]);
	}

	if (!rmb_fmt_bind(frame_enc, ps))
	{
		return 0;
	}

	[frame_enc setDepthStencilState:dss];

	if (rref)
	{
		[frame_enc setStencilReferenceValue:rref];
		rmb_ref_marked = 1;
	}

	/* TASK425: a source lies on its own depth of the view, written by another pipeline: a hair in front of it */
	[frame_enc setDepthBias:(rmb_offset ? 1.0f : 0.0f) - (glow_on ? 2.0f : 0.0f)
			slopeScale:(rmb_offset ? 0.05f : 0.0f) - (glow_on ? 0.05f : 0.0f) clamp:0.0f];
	[frame_enc setFrontFacingWinding:MTLWindingCounterClockwise];
	[frame_enc setCullMode:(cull == RMB_CULL_BACK) ? MTLCullModeBack : (cull ? MTLCullModeFront : MTLCullModeNone)];
	[frame_enc setViewport:(MTLViewport){ vp->x, vp->y, vp->w, vp->h, vp->znear, vp->zfar }];
	[frame_enc setVertexBytes:&u length:sizeof(u) atIndex:1];
	rmb_gbuf_bind_motion(frame_enc, mvp, vp);   /* nothing outside rmb_gbuf.m's passes */
	return 1;
}

int
rmb_draw_world(int vbuf, const unsigned *idx, unsigned long count, int tex, int smp,
		const float *mvp, const rm_viewport_t *vp, int cull)
{
	static const float white[4] = { 1, 1, 1, 1 };
	long iat;

	if (!count || (count > RM_WORLD_MAX_INDICES))
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	@autoreleasepool
	{
		id<MTLBuffer> vb = rmb_static_buffer(vbuf);
		id<MTLTexture> t = rmb_texture_for_draw(tex);
		id<MTLSamplerState> ss = rmb_sampler(smp);

		if (!vb || !t || !ss || !rmb_draw_3d_state(RM_PIPE_WORLD_TEX, RMB_DS_LEQUAL_WRITE, mvp, white, vp, cull) ||
			!rmb_gbuf_bind_world(frame_enc, 0, 0))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		iat = mtl_ring_alloc(&ring, (size_t)count * sizeof(idx[0]));

		if (iat < 0)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy((unsigned char *)frame_ring.contents + iat, idx, (size_t)count * sizeof(idx[0]));
		[frame_enc setVertexBuffer:vb offset:0 atIndex:0];
		[frame_enc setFragmentTexture:t atIndex:0];
		[frame_enc setFragmentSamplerState:ss atIndex:0];
		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)count
				indexType:MTLIndexTypeUInt32
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)iat];
	}

	rmb_draw_3d_unmark();
	rmb_counts.draws++;
	return 1;
}

/* rm_shaders.metal's rm_uniforms_lm: gl1's lightmap unit and the slice; flat only rm_gbuf.metal's raster reads */
typedef struct
{
	int env;
	float scale;
	unsigned slice;
	unsigned filter;
	float flat;             /* TASK173: rmb_gbuf_flatlight, 0 the lightmap sample */
} rmb_uniforms_lm_t;

_Static_assert(sizeof(rmb_uniforms_lm_t) == 20, "rm_gbuf.metal's rm_uniforms_lm, 20 bytes");
_Static_assert(offsetof(rmb_uniforms_lm_t, flat) == 16, "rm_shaders.metal's rm_uniforms_lm stops before flat");

int
rmb_draw_world_lm(int vbuf, const unsigned *idx, unsigned long count, const rmb_lm_draw_t *d,
		const float *mvp, const rm_viewport_t *vp, int cull)
{
	static const float white[4] = { 1, 1, 1, 1 };
	long iat;

	if (!d || !count || (count > RM_WORLD_MAX_INDICES))
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	@autoreleasepool
	{
		id<MTLBuffer> vb = rmb_static_buffer(vbuf);
		id<MTLTexture> t = rmb_texture_for_draw(d->tex);
		id<MTLTexture> lm = rmb_texture_for_draw(d->lmtex);
		id<MTLSamplerState> ss = rmb_sampler(d->smp);
		id<MTLSamplerState> ls = rmb_sampler(RMB_SAMPLER(RMB_SMP_LIGHTMAP, 0));
		rmb_uniforms_lm_t u;

		/* the slice must be one of the array's: a draw outside it is a skip */
		if (!vb || !t || !lm || !ss || !ls || (lm.textureType != MTLTextureType2DArray) || (d->slice < 0) ||
			((NSUInteger)d->slice >= lm.arrayLength) ||
			!rmb_draw_3d_state(rmb_lm_pipe(), RMB_DS_LEQUAL_WRITE, mvp, white, vp, cull) ||
			!rmb_gbuf_bind_world(frame_enc, 0, 0))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		iat = mtl_ring_alloc(&ring, (size_t)count * sizeof(idx[0]));

		if (iat < 0)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memset(&u, 0, sizeof(u));
		u.env = d->env;
		u.scale = d->scale;
		u.slice = (unsigned)d->slice;
		u.filter = (unsigned)(d->filter == 1);
		u.flat = rmb_gbuf_flatlight();

		memcpy((unsigned char *)frame_ring.contents + iat, idx, (size_t)count * sizeof(idx[0]));
		[frame_enc setVertexBuffer:vb offset:0 atIndex:0];
		[frame_enc setFragmentTexture:t atIndex:0];
		[frame_enc setFragmentSamplerState:ss atIndex:0];
		[frame_enc setFragmentTexture:lm atIndex:1];
		[frame_enc setFragmentSamplerState:ls atIndex:1];
		[frame_enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
		rmb_bind_lights();
		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)count
				indexType:MTLIndexTypeUInt32
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)iat];
	}

	rmb_draw_3d_unmark();
	rmb_counts.draws++;
	return 1;
}

int
rmb_draw_world_dyn(const rm_wvert_t *v, unsigned nv, const unsigned *idx, unsigned long ni,
		const rmb_dyn_t *d, const float *mvp, const rm_viewport_t *vp, int cull)
{
	static const float white[4] = { 1, 1, 1, 1 };
	static const int pipes[RM_DYNS] = { RM_PIPE_WORLD_TEX, RM_PIPE_WORLD_TEXC, RM_PIPE_WORLD_TEXC_BLEND,
		RM_PIPE_WORLD_LM };
	unsigned long i;
	long vat, iat;

	if (!v || !idx || !d || !nv || !ni || (nv > RM_DYN_MAX_VERTS) || (ni > RM_DYN_MAX_INDICES) ||
		(d->kind < 0) || (d->kind >= RM_DYNS))
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	/* an index outside the vertices would read the rest of the ring */
	for (i = 0; i < ni; i++)
	{
		if (idx[i] >= nv)
		{
			rmb_counts.draw_skips++;
			return 0;
		}
	}

	@autoreleasepool
	{
		const int lm = (d->kind == RM_DYN_LM);
		id<MTLTexture> t = rmb_texture_for_draw(d->tex);
		id<MTLSamplerState> ss = rmb_sampler(d->smp);
		id<MTLTexture> lmt = lm ? rmb_texture_for_draw(d->lm.lmtex) : nil;
		id<MTLSamplerState> ls = lm ? rmb_sampler(RMB_SAMPLER(RMB_SMP_LIGHTMAP, 0)) : nil;
		rmb_uniforms_lm_t u;

		if (!t || !ss || (lm && (!lmt || !ls || (lmt.textureType != MTLTextureType2DArray) || (d->lm.slice < 0) ||
			((NSUInteger)d->lm.slice >= lmt.arrayLength))) ||
			!rmb_draw_3d_state(lm ? rmb_lm_pipe() : pipes[d->kind], d->nowrite ? RMB_DS_LEQUAL : RMB_DS_LEQUAL_WRITE, mvp, (d->kind == RM_DYN_TEXC) ||
				(d->kind == RM_DYN_TEXC_BLEND) ? d->color : white, vp, cull) ||
			!rmb_gbuf_bind_world(frame_enc, 1, nv))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		/* TASK439: a see-through face that bends what is behind it, where the view has the picture's copy; else the stock pipeline stays */
		if (d->refract)
		{
			(void)rmb_gbuf_refract_bind(frame_enc, pipes[d->kind], d->refract);
		}

		vat = mtl_ring_alloc(&ring, (size_t)nv * sizeof(*v));
		iat = vat < 0 ? -1 : mtl_ring_alloc(&ring, (size_t)ni * sizeof(idx[0]));

		if (iat < 0)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy((unsigned char *)frame_ring.contents + vat, v, (size_t)nv * sizeof(*v));
		memcpy((unsigned char *)frame_ring.contents + iat, idx, (size_t)ni * sizeof(idx[0]));
		[frame_enc setVertexBuffer:frame_ring offset:(NSUInteger)vat atIndex:0];
		[frame_enc setFragmentTexture:t atIndex:0];
		[frame_enc setFragmentSamplerState:ss atIndex:0];

		if (lm)
		{
			memset(&u, 0, sizeof(u));
			u.env = d->lm.env;
			u.scale = d->lm.scale;
			u.slice = (unsigned)d->lm.slice;
			u.flat = rmb_gbuf_flatlight();
			[frame_enc setFragmentTexture:lmt atIndex:1];
			[frame_enc setFragmentSamplerState:ls atIndex:1];
			[frame_enc setFragmentBytes:&u length:sizeof(u) atIndex:1];
			rmb_bind_lights();
		}

		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)ni
				indexType:MTLIndexTypeUInt32
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)iat];
	}

	rmb_draw_3d_unmark();
	rmb_counts.draws++;
	return 1;
}

int
rmb_draw_color(const float *xyz, int n, const float *rgba, const float *mvp,
		const rm_viewport_t *vp, int cull)
{
	unsigned short idx[3 * 62];
	float pos[64][4];
	int count = rm_fan_indices(n, idx, (int)(sizeof(idx) / sizeof(idx[0]))), i;
	size_t vbytes = (size_t)(count ? n : 0) * sizeof(pos[0]);
	long vat, iat;

	if (!count || (n > 64))
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	/* the shim's vertices: (x, y, z, 1), read by the vertex function as one float4 */
	for (i = 0; i < n; i++)
	{
		pos[i][0] = xyz[i * 3];
		pos[i][1] = xyz[i * 3 + 1];
		pos[i][2] = xyz[i * 3 + 2];
		pos[i][3] = 1.0f;
	}

	@autoreleasepool
	{
		if (!rmb_draw_3d_state(RM_PIPE_COLOR_BLEND, RMB_DS_NONE, mvp, rgba, vp, cull))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		vat = mtl_ring_alloc(&ring, vbytes);
		iat = vat < 0 ? -1 : mtl_ring_alloc(&ring, (size_t)count * sizeof(idx[0]));

		if (iat < 0)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy((unsigned char *)frame_ring.contents + vat, pos, vbytes);
		memcpy((unsigned char *)frame_ring.contents + iat, idx, (size_t)count * sizeof(idx[0]));
		[frame_enc setVertexBuffer:frame_ring offset:(NSUInteger)vat atIndex:0];
		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)count
				indexType:MTLIndexTypeUInt16
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)iat];
	}

	rmb_draw_3d_unmark();
	rmb_counts.draws++;
	return 1;
}

/*
 * One alias entity (N7): its vertices and indices go into one region of
 * the frame ring (rm_alias_region: the fixed layout RT1 refits from),
 * drawn as gl1's R_ApplyGLBuffer draws buf_alias: GL_MODULATE of the
 * vertex colour and the skin (untextured for a shell), blended with
 * RF_TRANSLUCENT, depth LEQUAL with or without writes, the cull and the
 * depth range of the entity. N8 draws its sprites (alpha-tested when
 * opaque), beams, null models, shadows (with the stencil test of
 * gl1_stencilshadow) and flash blobs (GL_ONE, GL_ONE) the same way.
 */
/* TASK424: a glow's draw, nearer than its model by this much (setDepthBias: units of the depth's smallest step, and of its slope) */
#define RMB_GLOW_DEPTH_BIAS (-8.0f)
#define RMB_GLOW_DEPTH_SLOPE (-1.0f)

int
rmb_draw_alias(const rm_avert_t *v, unsigned nv, const unsigned short *idx, unsigned long ni,
		const rmb_alias_draw_t *d, const float *mvp, const rm_viewport_t *vp)
{
	static const float white[4] = { 1, 1, 1, 1 };
	unsigned long i;
	rm_region_t r;
	rm_viewport_t dvp;
	int pipe, ds;

	if (!v || !idx || !d || !vp || (nv > RM_ALIAS_MAX_VERTS) || (ni > RM_ALIAS_MAX_INDICES))
	{
		rmb_counts.draw_skips++;
		return 0;
	}

	/* an index outside the vertices would read the rest of the ring */
	for (i = 0; i < ni; i++)
	{
		if (idx[i] >= nv)
		{
			rmb_counts.draw_skips++;
			return 0;
		}
	}

	if (d->point)
	{
		/* N9: the quads of gl1's points (rm_point_quads), untextured: the caller names no texture */
		pipe = RM_PIPE_PARTICLE;
	}
	else if (d->tex)
	{
		pipe = d->glow ? RM_PIPE_ALIAS_GLOW :
			(d->blend ? RM_PIPE_ALIAS_BLEND : (d->atest ? RM_PIPE_ALIAS_ATEST : RM_PIPE_ALIAS));
	}
	else
	{
		pipe = d->add ? RM_PIPE_ALIAS_SHELL_ADD : (d->blend ? RM_PIPE_ALIAS_SHELL_BLEND : RM_PIPE_ALIAS_SHELL);
	}

	ds = d->stencil ? RMB_DS_STENCIL_SHADOW : (d->depth_write ? RMB_DS_LEQUAL_WRITE : RMB_DS_LEQUAL);
	dvp = *vp;
	dvp.znear = d->znear;
	dvp.zfar = d->zfar;

	@autoreleasepool
	{
		id<MTLTexture> t = d->tex ? rmb_texture_for_draw(d->tex) : nil;
		id<MTLSamplerState> ss = d->tex ? rmb_sampler(d->smp) : nil;
		int ready;

		rmb_gbuf_set_skin(d);   /* TASK437: before the pipeline is chosen */
		ready = (!d->tex || (t && ss)) && rmb_draw_3d_state(pipe, ds, mvp, white, &dvp, d->cull) &&
			rmb_gbuf_bind_alias(frame_enc, pipe, v, nv);
		rmb_gbuf_set_skin(NULL);   /* d is the caller's: no pointer to it is kept past its draw */

		if (!ready)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		if (d->stencil)
		{
			[frame_enc setStencilReferenceValue:RM_SHADOW_STENCIL_REF];   /* glStencilFunc(GL_EQUAL, 1, 2) */
		}

		/* TASK428: a blended draw that fades where it meets the level, where the view has its depth; else the stock pipeline stays */
		if (d->soft > 0.0f)
		{
			(void)rmb_gbuf_soft_bind(frame_enc, pipe, d->soft);
		}

		/* r_burst: the burst's own pipeline over the stock state; where it cannot be bound the caller draws the model (0) */
		if (d->burst && !rmb_burst_bind(frame_enc, d->burst == 2))
		{
			return 0;
		}

		if (!rm_alias_region(&ring, (long)nv, (long)ni, &r))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy((unsigned char *)frame_ring.contents + r.voff, v, r.vbytes);

		if (glow_cover)
		{
			rm_avert_t *c = (rm_avert_t *)((unsigned char *)frame_ring.contents + r.voff);

			for (i = 0; i < nv; i++)
			{
				c[i].color[0] = c[i].color[1] = c[i].color[2] = 0.0f;
				c[i].color[3] = mtl_bloom_cover(v[i].color[3]);
			}
		}

		memcpy((unsigned char *)frame_ring.contents + r.ioff, idx, r.ibytes);
		[frame_enc setVertexBuffer:frame_ring offset:(NSUInteger)r.voff atIndex:0];

		if (t)
		{
			[frame_enc setFragmentTexture:t atIndex:0];
			[frame_enc setFragmentSamplerState:ss atIndex:0];
		}

		/*
		 * TASK424: the glow lies on the model that another vertex function may have drawn (the G-buffer's), whose
		 * depth can differ in the last bit: a few of the depth's smallest steps nearer, so LEQUAL passes
		 */
		if (pipe == RM_PIPE_ALIAS_GLOW)
		{
			[frame_enc setDepthBias:RMB_GLOW_DEPTH_BIAS slopeScale:RMB_GLOW_DEPTH_SLOPE clamp:0.0f];
		}

		[frame_enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
				indexCount:(NSUInteger)ni
				indexType:MTLIndexTypeUInt16
				indexBuffer:frame_ring
				indexBufferOffset:(NSUInteger)r.ioff];

		/* the next draw's rmb_draw_3d_state sets its own bias; none is left for a draw that sets none */
		if (pipe == RM_PIPE_ALIAS_GLOW)
		{
			[frame_enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
		}
	}

	rmb_draw_3d_unmark();
	rmb_counts.draws++;
	return 1;
}

int
rmb_ring_open(void)
{
	return frame_open && !frame_skipped && (frame_ring != nil);
}

int
rmb_ring_hold(size_t n)
{
	return rmb_ring_open() && rm_ring_hold(&ring, &ring_held, n, RMB_RING_KEEP);
}

void
rmb_ring_release(size_t n)
{
	rm_ring_release(&ring, &ring_held, n);
}

/*
 * For rmb_rt.m (TASK53): the open frame's command buffer with no encoder
 * open, for the compute and acceleration-structure work of design section
 * 3, step 1, which goes before the 3D pass; *frame is the frame's number
 * (its ring and semaphore slot is (frame - 1) % RMB_FRAMES_IN_FLIGHT,
 * since frames_begun counts up after the slot is picked). The pass opened next loads
 * the colour target as after any other pass, so the frame draws the same.
 * nil outside a frame or in a skipped one.
 */
/*
 * For rmb_gbuf.m (TASK54): ends the open pass and opens rp's on the frame's
 * command buffer, as rmb_pass opens the stock ones: with_depth when rp has
 * a depth attachment (its store chosen when the pass ends; keep: always
 * stored), stencil when it has a stencil one. nil outside a frame.
 */
id<MTLRenderCommandEncoder>
rmb_frame_open_pass(MTLRenderPassDescriptor *rp, int with_depth, int stencil, int keep)
{
	if (!frame_open || frame_skipped || !frame_cmd)
	{
		return nil;
	}

	rmb_end_encoder();
	frame_enc = [frame_cmd renderCommandEncoderWithDescriptor:rp];

	if (!frame_enc)
	{
		return nil;
	}

	frame_passes++;
	frame_depth = with_depth != 0;
	frame_stencil = frame_depth && stencil;
	frame_keep = frame_depth && keep;
	return frame_enc;
}

/* ends the open pass (rmb_gbuf.m) */
void
rmb_frame_close_pass(void)
{
	rmb_end_encoder();
}

void
rmb_frame_close_pass_keep(void)
{
	rmb_end_encoder_keep(1);
}

/* the frame's colour target (rmb_gbuf.m), nil before the first frame */
id<MTLTexture>
rmb_frame_color(void)
{
	return color;
}

/*
 * For rmb_metalfx.m (TASK111, metal_stats): commits the frame's command
 * buffer so far, after the uploads before it, and goes on with a new one,
 * so a pass committed in between runs in a command buffer of its own; 0,
 * with the frame's buffer kept, outside a frame or when none is made.
 */
int
rmb_frame_cut(void)
{
	id<MTLCommandBuffer> next;

	if (!frame_open || frame_skipped || !frame_cmd)
	{
		return 0;
	}

	next = [rmb_queue commandBuffer];

	if (!next)
	{
		return 0;
	}

	rmb_commit_partial();
	frame_cmd = next;
	rmb_frame_serial++;
	return 1;
}

/*
 * TASK61 slice 4, round 2 (review N1): the frame's command buffer as it
 * stands, the open pass kept open: the one a draw encoded now runs in
 * (rmb_frame_cut may have replaced the one rmb_frame_compute gave out
 * earlier in the frame); nil outside a frame or in a skipped one.
 */
id<MTLCommandBuffer>
rmb_frame_cmd(void)
{
	return (frame_open && !frame_skipped) ? frame_cmd : nil;
}

int
rmb_frame_drawing(void)
{
	return frame_open && !frame_skipped && (frame_cmd != nil);
}

unsigned long
rmb_frame_next(void)
{
	return (frame_open && !frame_skipped && frame_cmd) ? frames_begun : frames_begun + 1;
}

id<MTLCommandBuffer>
rmb_frame_compute(unsigned long *frame)
{
	if (!frame_open || frame_skipped || !frame_cmd)
	{
		return nil;
	}

	rmb_end_encoder();
	*frame = frames_begun;
	return frame_cmd;
}

/*
 * For rmb_rt.m: n bytes of the frame ring for the GPU to read in this
 * frame (the frame slot keeps them until the frame completes): their CPU
 * address, with the ring's buffer and the offset; NULL when the ring is
 * full or there is no frame.
 */
void *
rmb_frame_ring_take(size_t n, __strong id<MTLBuffer> *buf, size_t *ofs)
{
	long at;

	if (!frame_open || frame_skipped || !frame_ring)
	{
		return NULL;
	}

	at = mtl_ring_alloc(&ring, n);

	if (at < 0)
	{
		return NULL;
	}

	*buf = frame_ring;
	*ofs = (size_t)at;
	return (unsigned char *)frame_ring.contents + at;
}
