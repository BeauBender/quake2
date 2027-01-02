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
static id<MTLRenderPipelineState> burst_zpipe;   /* the depth of the burst's opaque part, no colour */
static id<MTLRenderPipelineState> burst_lpipe;   /* the fire over the frame, after a scaler (rmb_burst_fx_late) */
static int burst_state;   /* 0 not asked for, 1 made, -1 refused */
static int burst_lstate;  /* the same for the late pipeline */
static rm_burst_u_t burst_u;

/* a burst that waits for the scaler: the corners of its box's faces, three to a triangle, and what rmb_burst_late_keep was given */
typedef struct
{
	rm_burst_u_t u;
	rm_avert_t v[RM_BURST_INDICES];
	int nv;
	float mvp[16], vp[4], blend[4];
} rmb_burst_late_t;

static rmb_burst_late_t burst_late[RM_BURST_MAX];
static int burst_late_n;

_Static_assert(sizeof(rm_burst_late_t) == 48, "rm_burst.metal's rm_burst_late is 48 bytes");
_Static_assert(sizeof(burst_late[0].v) <= 4096, "a burst's corners go to the draw as bytes");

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

static void
rmb_burst_zkeep(id<MTLRenderPipelineState> p)
{
	if (burst_zpipe)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_STATE);
	}

	burst_zpipe = p;

	if (p)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_STATE);
		rmb_counts.pipelines++;
	}
}

static void
rmb_burst_lkeep(id<MTLRenderPipelineState> p)
{
	if (burst_lpipe)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_STATE);
	}

	burst_lpipe = p;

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
	rmb_burst_zkeep(nil);
	rmb_burst_lkeep(nil);
	burst_state = burst_lstate = 0;
	burst_late_n = 0;
}

/*
 * The forward pass's attachments. The fire's: what the fragment adds, and
 * one minus its alpha of what is there. The depth's (depth 1): no colour
 * is written, the fragment gives the depth.
 */
static id<MTLRenderPipelineState>
rmb_burst_new(int depth, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_burst"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:depth ? @"rm_fragment_burst_depth" : @"rm_fragment_burst"];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

	if (depth)
	{
		d.colorAttachments[0].writeMask = MTLColorWriteMaskNone;
	}
	else
	{
		d.colorAttachments[0].blendingEnabled = YES;
		d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
		d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
		d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
		d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	}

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

			rmb_burst_keep(rmb_burst_new(0, &e));
			burst_state = burst_pipe ? 1 : -1;

			/* without the depth's pipeline the fire is drawn and its sparks are not hidden */
			if (burst_pipe)
			{
				rmb_burst_zkeep(rmb_burst_new(1, NULL));
			}

			if (burst_state < 0)
			{
				NSLog(@"ref_metal: r_burst is off: its pipeline was not built%s%@", e ? ": " : "",
						e ? e.localizedDescription : @"");
			}
		}
	}

	return burst_state > 0;
}

/* the frame alone, no depth: the fire's blend, and rm_fragment_burst_late reads the small view's depth */
static id<MTLRenderPipelineState>
rmb_burst_new_late(NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_burst"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_burst_late"];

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
	return rmb_new_render_pipe(d, e);
}

void
rmb_burst_late_drop(void)
{
	burst_late_n = 0;
}

int
rmb_burst_late_keep(const rm_burst_u_t *u, const rm_avert_t *v, const unsigned short *idx, int ni, const float *mvp,
		const float *vp, const float *blend)
{
	rmb_burst_late_t *l;
	int i;

	if (!u || !v || !idx || !mvp || !vp || (ni <= 0) || (ni > RM_BURST_INDICES) || (burst_late_n >= RM_BURST_MAX))
	{
		return 0;
	}

	if (!burst_lstate)
	{
		@autoreleasepool
		{
			NSError *e = nil;

			rmb_burst_lkeep(rmb_burst_new_late(&e));
			burst_lstate = burst_lpipe ? 1 : -1;

			/* the fire stays in the small view then, as before this mend; the pin harness knows the line as a fallback by its first words (scripts/pins.sh) */
			if (burst_lstate < 0)
			{
				NSLog(@"ref_metal: r_burst is off after the scaler, the fire stays in the small view: its pipeline was not built%s%@",
						e ? ": " : "", e ? e.localizedDescription : @"");
			}
		}
	}

	if (burst_lstate <= 0)
	{
		return 0;
	}

	l = &burst_late[burst_late_n++];
	l->u = *u;
	l->nv = ni;

	for (i = 0; i < ni; i++)
	{
		l->v[i] = v[idx[i]];
	}

	memcpy(l->mvp, mvp, sizeof(l->mvp));
	memcpy(l->vp, vp, sizeof(l->vp));
	memset(l->blend, 0, sizeof(l->blend));

	if (blend)
	{
		memcpy(l->blend, blend, sizeof(l->blend));
	}

	return 1;
}

void
rmb_burst_fx_late(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect, float jx, float jy)
{
	const int n = burst_late_n;
	MTLRenderPassDescriptor *rp;
	id<MTLRenderCommandEncoder> enc;
	int i;

	burst_late_n = 0;

	if (!n || !burst_lpipe || !frame || !depth || !rect || !(rect[2] > 0.0f) || !(rect[3] > 0.0f))
	{
		return;
	}

	rp = [MTLRenderPassDescriptor renderPassDescriptor];
	rp.colorAttachments[0].texture = frame;
	rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = rmb_frame_open_pass(rp, 0, 0, 0);

	if (!enc)
	{
		return;
	}

	if (rmb_fmt_bind(enc, burst_lpipe))
	{
		/* the view's rectangle of the frame, and nothing beside it */
		[enc setViewport:(MTLViewport){ rect[0], rect[1], rect[2], rect[3], 0.0, 1.0 }];
		[enc setScissorRect:(MTLScissorRect){ (NSUInteger)rect[0], (NSUInteger)rect[1], (NSUInteger)rect[2], (NSUInteger)rect[3] }];
		[enc setFragmentTexture:depth atIndex:8];

		for (i = 0; i < n; i++)
		{
			const rmb_burst_late_t *l = &burst_late[i];
			rm_burst_late_t lu;
			float mvp[16];

			memset(&lu, 0, sizeof(lu));
			memcpy(lu.blend, l->blend, sizeof(lu.blend));

			if (!rm_burst_late(l->vp, rect, jx, jy, l->mvp, &lu, mvp))
			{
				continue;
			}

			[enc setVertexBytes:l->v length:(NSUInteger)l->nv * sizeof(l->v[0]) atIndex:0];
			[enc setVertexBytes:mvp length:sizeof(mvp) atIndex:1];
			[enc setFragmentBytes:&l->u length:sizeof(l->u) atIndex:8];
			[enc setFragmentBytes:&lu length:sizeof(lu) atIndex:9];
			[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)l->nv];
			rmb_counts.draws++;
		}
	}

	rmb_frame_close_pass();
}

void
rmb_burst_set(const rm_burst_u_t *u)
{
	burst_u = *u;
}

int
rmb_burst_bind(id<MTLRenderCommandEncoder> enc, int depth_only)
{
	id<MTLTexture> depth = rmb_gbuf_soft_depth();

	if (!enc || !depth || (burst_state <= 0) || (depth_only && !burst_zpipe))
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, depth_only ? burst_zpipe : burst_pipe))
	{
		return 0;
	}

	[enc setFragmentBytes:&burst_u length:sizeof(burst_u) atIndex:8];
	[enc setFragmentTexture:depth atIndex:8];
	return 1;
}
