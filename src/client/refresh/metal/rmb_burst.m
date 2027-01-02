/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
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
 * =======================================================================
 *
 * The back end of r_burst (header/rm_burst.h, docs/runbook/TASK457.md): the
 * pipeline of rm_burst.metal, made at the first burst and freed by
 * rmb_burst_close, and its bind over the stock state of an alias draw
 * (rmb_draw_alias, burst set). The level's depth is TASK428's copy, which
 * rmb_gbuf.m hands out while the forward pass of a G-buffer view is open
 * (rmb_gbuf_soft_depth). With r_burst 0 nothing here runs.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <string.h>

#include "header/rmb.h"
#include "header/rm_burst.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_burst.m must be built with -fobjc-arc"
#endif

/* rmb_device.m */
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

static id<MTLRenderPipelineState> burst_pipe;
static int burst_state;   /* 0 not asked for, 1 made, -1 refused */
static rm_burst_u_t burst_u;

_Static_assert(sizeof(rm_burst_u_t) == 112, "rm_burst.metal's rm_burst_u is 112 bytes");

static void
rmb_burst_keep(id<MTLRenderPipelineState> p)
{
	if (burst_pipe)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_STATE);
	}

	burst_pipe = p;

	if (p)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_STATE);
		rmb_counts.pipelines++;
	}
}

void
rmb_burst_close(void)
{
	rmb_burst_keep(nil);
	burst_state = 0;
}

/* the forward pass's attachments; what the fragment adds, and one minus its alpha of what is there */
static id<MTLRenderPipelineState>
rmb_burst_new(NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_burst"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_burst"];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	d.colorAttachments[0].blendingEnabled = YES;
	d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
	d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
	d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	d.colorAttachments[1].pixelFormat = MTLPixelFormatRG16Float;
	d.colorAttachments[1].writeMask = MTLColorWriteMaskNone;
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
	d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
	return rmb_new_render_pipe(d, e);
}

int
rmb_burst_ready(void)
{
	if (!rmb_gbuf_soft_depth())
	{
		return 0;
	}

	if (!burst_state)
	{
		@autoreleasepool
		{
			NSError *e = nil;

			rmb_burst_keep(rmb_burst_new(&e));
			burst_state = burst_pipe ? 1 : -1;

			if (burst_state < 0)
			{
				NSLog(@"ref_metal: r_burst is off: its pipeline was not built%s%@", e ? ": " : "",
						e ? e.localizedDescription : @"");
			}
		}
	}

	return burst_state > 0;
}

void
rmb_burst_set(const rm_burst_u_t *u)
{
	burst_u = *u;
}

int
rmb_burst_bind(id<MTLRenderCommandEncoder> enc)
{
	id<MTLTexture> depth = rmb_gbuf_soft_depth();

	if (!enc || !depth || (burst_state <= 0))
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, burst_pipe))
	{
		return 0;
	}

	[enc setFragmentBytes:&burst_u length:sizeof(burst_u) atIndex:8];
	[enc setFragmentTexture:depth atIndex:8];
	return 1;
}
