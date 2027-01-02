/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The back end of ref_metal's shot marks (TASK427): one draw on the
 * G-buffer raster's encoder (rmb_gbuf_raster_enc, rmb_gbuf.m), with the
 * shaders of rm_marks.metal. header/rm_gbuf.h says what rmb_gbuf_marks
 * does. The pipelines are made at the first draw and freed by
 * rmb_marks_close; with r_marks 0 nothing here runs.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <string.h>

#include "header/rmb.h"
#include "header/rm_gbuf.h"
#include "header/rm_marks.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_marks.m must be built with -fobjc-arc"
#endif

/* rmb_device.m */
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

static id<MTLRenderPipelineState> mark_pipes[4];   /* without and with the raster's surface attachment; then the two that level a tilt */
static int mark_pipes_state;                        /* 0 not asked for, 1 made, -1 refused */

/* a pipeline into its slot, counted in the ledger as the others are */
static void
rmb_marks_set(__strong id<MTLRenderPipelineState> *slot, id<MTLRenderPipelineState> p)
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

void
rmb_marks_close(void)
{
	rmb_marks_set(&mark_pipes[0], nil);
	rmb_marks_set(&mark_pipes[1], nil);
	rmb_marks_set(&mark_pipes[2], nil);
	rmb_marks_set(&mark_pipes[3], nil);
	mark_pipes_state = 0;
}

/*
 * TASK427: the shot marks' pipeline in the raster (surf: with the surface
 * attachment): only the albedo's colour is written, the fragment's over
 * the wall's by its alpha; the albedo's alpha and every other attachment
 * stay as the raster wrote them.
 *
 * TASK436, level: the pipeline of the second draw, rm_fragment_mark_level,
 * which writes the alphas of the albedo and of the light alone, as the
 * fragment gives them: the tilt and the polish of a wall with detail, which
 * the trace of Ray traced reads there.
 */
static id<MTLRenderPipelineState>
rmb_marks_new(int surf, int level, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	int i;

	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_mark"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:level ? @"rm_fragment_mark_level" : @"rm_fragment_mark"];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	rmb_gbuf_raster_formats(d, surf);

	for (i = 0; i < 6; i++)
	{
		d.colorAttachments[i].writeMask = MTLColorWriteMaskNone;
	}

	if (level)
	{
		d.colorAttachments[0].writeMask = MTLColorWriteMaskAlpha;
		d.colorAttachments[4].writeMask = MTLColorWriteMaskAlpha;
		return rmb_new_render_pipe(d, e);
	}

	d.colorAttachments[0].writeMask = MTLColorWriteMaskRed | MTLColorWriteMaskGreen | MTLColorWriteMaskBlue;
	/* TASK450: on a screen's glass the light's alpha says how whole the glass is; every other pixel gets back what it has */
	d.colorAttachments[4].writeMask = MTLColorWriteMaskAlpha;
	d.colorAttachments[0].blendingEnabled = YES;
	d.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
	d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
	d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	d.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
	d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorZero;
	d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;
	return rmb_new_render_pipe(d, e);
}

_Static_assert(sizeof(rm_mark_vert_t) == 80, "rm_marks.metal's rm_mark_vert is 80 bytes");
_Static_assert((RM_MARK_TILE == 128) && (RM_MARK_TEX_W == 512) && (RM_MARK_TEX_H == 1024), "rm_marks.metal's RM_MARK_UV_S and RM_MARK_UV_T");

int
rmb_gbuf_marks(const void *verts, unsigned long nv, int tex, int smp, const float *mvp, const rm_viewport_t *vp)
{
	int surf = 0;
	id<MTLRenderCommandEncoder> enc = rmb_gbuf_raster_enc(&surf);

	if (!enc || !verts || !nv || (nv % 3) || !mvp || !vp ||
		(nv > (unsigned long)RM_MARK_MAX * RM_MARK_VERTS))
	{
		return 0;
	}

	@autoreleasepool
	{
		id<MTLTexture> t = rmb_texture_for_draw(tex);
		id<MTLSamplerState> ss = rmb_sampler(smp);
		id<MTLDepthStencilState> ds = rmb_depth_state(RMB_DS_LEQUAL);
		__strong id<MTLBuffer> buf = nil;
		size_t ofs = 0;
		void *p;

		if (!mark_pipes_state)
		{
			NSError *e = nil;

			rmb_marks_set(&mark_pipes[0], rmb_marks_new(0, 0, &e));
			rmb_marks_set(&mark_pipes[1], mark_pipes[0] ? rmb_marks_new(1, 0, &e) : nil);
			rmb_marks_set(&mark_pipes[2], mark_pipes[1] ? rmb_marks_new(0, 1, &e) : nil);
			rmb_marks_set(&mark_pipes[3], mark_pipes[2] ? rmb_marks_new(1, 1, &e) : nil);
			mark_pipes_state = (mark_pipes[0] && mark_pipes[1] && mark_pipes[2] && mark_pipes[3]) ? 1 : -1;

			if (mark_pipes_state < 0)
			{
				NSLog(@"ref_metal: cannot build the shot marks' pipelines, so none is drawn%s%@", e ? ": " : "",
						e ? e.localizedDescription : @"");
			}
		}

		if ((mark_pipes_state < 0) || !t || !ss || !ds)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		if (!rmb_fmt_bind(enc, mark_pipes[surf ? 1 : 0]))
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		p = rmb_frame_ring_take((size_t)nv * sizeof(rm_mark_vert_t), &buf, &ofs);

		/* no room: the pipeline that was bound draws nothing, and the next draw binds its own */
		if (!p)
		{
			rmb_counts.draw_skips++;
			return 0;
		}

		memcpy(p, verts, (size_t)nv * sizeof(rm_mark_vert_t));
		[enc setDepthStencilState:ds];
		/* towards the eye: the triangles lie RM_MARK_LIFT in front of their faces, and a slope gets more */
		[enc setDepthBias:-1.0f slopeScale:-1.0f clamp:0.0f];
		[enc setCullMode:MTLCullModeNone];
		[enc setViewport:(MTLViewport){ vp->x, vp->y, vp->w, vp->h, vp->znear, vp->zfar }];
		[enc setVertexBuffer:buf offset:ofs atIndex:0];
		[enc setVertexBytes:mvp length:16 * sizeof(float) atIndex:1];
		[enc setFragmentTexture:t atIndex:0];
		[enc setFragmentSamplerState:ss atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)nv];
		rmb_counts.draws++;

		/* TASK436: the view's walls with detail have their tilt in the two alphas, for the trace: a dent adds its bowl's */
		if (rmb_gbuf_detail_packed())
		{
			if (rmb_fmt_bind(enc, mark_pipes[surf ? 3 : 2]))
			{
				[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)nv];
				rmb_counts.draws++;
			}
			else
			{
				rmb_counts.draw_skips++;
			}
		}

		[enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
	}

	return 1;
}
