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
 * Multisampling of the 3D pass (r_msaa_samples, TASK360): the pass's
 * pipelines again for the count, made as the renderer starts, and its
 * colour and depth targets, made at the first view that is drawn with
 * them. Both targets live in the GPU's tiles alone where it has such
 * storage: when the pass ends, the colour is resolved into the frame's
 * target and the samples are gone. So nothing ends such a pass and opens it
 * again: a texture rewritten in the middle of it is made anew instead of
 * splitting the command buffer (rmb_resource.m), and a view with the bloom
 * or the G-buffer, which do end it, is none of these (rm_msaa_samples).
 * With r_msaa_samples 0 nothing here makes anything.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <TargetConditionals.h>
#include <stdio.h>

#include "header/rmb.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_msaa.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

int rmb_msaa_refuse;

static id<MTLRenderPipelineState> ms_pipes[RM_PIPE_3D_COUNT];   /* the 3D pass's, for the count */
static id<MTLRenderPipelineState> ms_load;                      /* ms_under into every sample */
static id<MTLTexture> ms_color, ms_depth;
static id<MTLTexture> ms_under;   /* what the frame held before the view, in a frame that drew something before it */
static int ms_count;              /* the samples the pipelines are for, 0 without them */
static int ms_next;               /* those of the next 3D pass, which takes them */
static int ms_samples;            /* those of the open pass, 0 when it has none */
static int ms_bring;              /* the open pass begins with ms_under */
static int ms_failed;

static void
rmb_msaa_texture(__strong id<MTLTexture> *slot, id<MTLTexture> t)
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

static void
rmb_msaa_pipe_set(__strong id<MTLRenderPipelineState> *slot, id<MTLRenderPipelineState> p)
{
	if (*slot)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_STATE);
	}

	*slot = p;

	if (p)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_STATE);
		rmb_counts.pipelines++;
	}
}

unsigned
rmb_msaa_counts(void)
{
	unsigned have = 0;
	int n;

	for (n = 2; rmb_device && (n < 32); n++)
	{
		have |= [rmb_device supportsTextureSampleCount:(NSUInteger)n] ? 1u << n : 0;
	}

	return have;
}

void
rmb_msaa_close(void)
{
	int i;

	for (i = 0; i < RM_PIPE_3D_COUNT; i++)
	{
		rmb_msaa_pipe_set(&ms_pipes[i], nil);
	}

	rmb_msaa_pipe_set(&ms_load, nil);
	rmb_msaa_drop();
	ms_count = ms_next = ms_samples = ms_bring = ms_failed = 0;
}

int
rmb_msaa_open(int samples)
{
	rmb_msaa_close();

	@autoreleasepool
	{
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
		NSError *e = nil;
		int i, ok = 1;

		for (i = 0; ok && (i < RM_PIPE_3D_COUNT); i++)
		{
			rmb_msaa_pipe_set(&ms_pipes[i], rmb_pipe_samples(rmb_pipe3d(i), samples, &e));
			ok = ms_pipes[i] != nil;
		}

		/* each pixel of a picture as it is, which is what rm_fragment_hdr_read does with one of 8 bits */
		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_alpha"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_hdr_read"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
		d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
		d.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
		d.rasterSampleCount = (NSUInteger)samples;

		if (ok && d.vertexFunction && d.fragmentFunction)
		{
			rmb_msaa_pipe_set(&ms_load, [rmb_device newRenderPipelineStateWithDescriptor:d error:&e]);
		}

		if (!ms_load)
		{
			fprintf(stderr, "ref_metal: a pipeline of %d samples was not built%s%s\n", samples, e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_msaa_close();
			ms_failed = 1;
			return 0;
		}
	}

	ms_count = samples;
	return 1;
}

int
rmb_msaa_failed(void)
{
	return ms_failed;
}

void
rmb_msaa_drop(void)
{
	rmb_msaa_texture(&ms_color, nil);
	rmb_msaa_texture(&ms_depth, nil);
	rmb_msaa_texture(&ms_under, nil);
}

void
rmb_msaa_next(int samples)
{
	ms_next = samples;
}

int
rmb_msaa_pass(void)
{
	return ms_samples;
}

/* *slot a target of samples for a pass over frame, in the tiles alone where the GPU has such storage */
static int
rmb_msaa_target(__strong id<MTLTexture> *slot, MTLPixelFormat format, id<MTLTexture> frame, int samples)
{
	MTLTextureDescriptor *d;
	id<MTLTexture> t = nil;

	if (*slot && ((*slot).width == frame.width) && ((*slot).height == frame.height) &&
		((*slot).sampleCount == (NSUInteger)samples))
	{
		return 1;
	}

	rmb_msaa_texture(slot, nil);   /* before the new one is made */
	d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:frame.width height:frame.height mipmapped:NO];
	d.textureType = MTLTextureType2DMultisample;
	d.sampleCount = (NSUInteger)samples;
	d.usage = MTLTextureUsageRenderTarget;
#if !TARGET_OS_SIMULATOR
	if (!rmb_msaa_refuse && [rmb_device supportsFamily:MTLGPUFamilyApple1])
	{
		d.storageMode = MTLStorageModeMemoryless;
		t = [rmb_device newTextureWithDescriptor:d];
	}
#endif

	if (!t && (rmb_msaa_refuse != RMB_MSAA_REFUSE_ALL))
	{
		d.storageMode = MTLStorageModePrivate;
		t = [rmb_device newTextureWithDescriptor:d];
	}

	rmb_msaa_texture(slot, t);
	return t != nil;
}

/* ms_under a copy of frame; cmd has no encoder open */
static int
rmb_msaa_copy(id<MTLTexture> frame, id<MTLCommandBuffer> cmd)
{
	id<MTLBlitCommandEncoder> blit;

	if (!ms_under || (ms_under.width != frame.width) || (ms_under.height != frame.height))
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:frame.pixelFormat
				width:frame.width height:frame.height mipmapped:NO];

		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead;
		rmb_msaa_texture(&ms_under, (rmb_msaa_refuse == RMB_MSAA_REFUSE_ALL) ? nil : [rmb_device newTextureWithDescriptor:d]);
	}

	if (!ms_under || !(blit = [cmd blitCommandEncoder]))
	{
		return 0;
	}

	[blit copyFromTexture:frame toTexture:ms_under];
	[blit endEncoding];
	return 1;
}

int
rmb_msaa_attach(MTLRenderPassDescriptor *rp, id<MTLCommandBuffer> cmd, const MTLClearColor *cleared)
{
	MTLRenderPassColorAttachmentDescriptor *c = rp.colorAttachments[0];
	id<MTLTexture> frame = c.texture;
	const int samples = ms_next, bring = (c.loadAction == MTLLoadActionLoad) && !cleared;

	ms_next = 0;

	/* only with the pipelines for it, which draw into the 8-bit target */
	if (!samples || (samples != ms_count) || (frame.pixelFormat != MTLPixelFormatBGRA8Unorm))
	{
		return 0;
	}

	if (!rmb_msaa_target(&ms_color, frame.pixelFormat, frame, samples) ||
		!rmb_msaa_target(&ms_depth, rp.depthAttachment.texture.pixelFormat, frame, samples) ||
		(bring && !rmb_msaa_copy(frame, cmd)))
	{
		rmb_msaa_drop();
		ms_failed = 1;
		return 0;
	}

	/*
	 * The resolve writes the whole frame, so the pass begins with what the
	 * frame holds: its clear colour when nothing was drawn since, else a
	 * copy (the tiles round a view that is not the whole screen).
	 */
	if (c.loadAction == MTLLoadActionLoad)
	{
		c.loadAction = MTLLoadActionClear;
		c.clearColor = bring ? MTLClearColorMake(0, 0, 0, 1) : *cleared;
	}

	c.texture = ms_color;
	c.resolveTexture = frame;
	c.storeAction = MTLStoreActionMultisampleResolve;
	rp.depthAttachment.texture = ms_depth;
	rp.stencilAttachment.texture = ms_depth;
	ms_samples = samples;
	ms_bring = bring;
	return 1;
}

void
rmb_msaa_begun(id<MTLRenderCommandEncoder> enc)
{
	if (ms_samples && ms_bring)
	{
		[enc setRenderPipelineState:ms_load];
		[enc setDepthStencilState:rmb_depth_state(RMB_DS_NONE)];
		[enc setFragmentTexture:ms_under atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	}
}

void
rmb_msaa_ended(void)
{
	ms_samples = ms_bring = 0;
}

id<MTLRenderPipelineState>
rmb_msaa_pipe(int i)
{
	return ms_pipes[i];
}
