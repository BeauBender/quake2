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
 *
 * =======================================================================
 *
 * The Metal back end of the dust in the air (r_rt_dust, TASK443;
 * header/rm_dust.h): the two pipelines of rm_dust.metal and the buffer of
 * the specks' light. It has no pass of its own: the light in the air's
 * back end (rmb_rtair.m) calls it on its compute encoder and on the pass
 * it draws in. The specks go to the GPU in the frame ring. Every object is
 * counted in the ledger as RM_OBJ_RT.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <stdio.h>
#include <string.h>

#include "header/rm_gbuf.h"
#include "header/rm_metalfx.h"
#include "header/rm_rt.h"
#include "header/rm_rtdir.h"
#include "header/rm_dust.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_dust.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

static int dust_open, dust_refused;
static id<MTLComputePipelineState> light_pipe;
static id<MTLRenderPipelineState> draw_pipe;
static id<MTLBuffer> lit;                   /* each speck's light, MTL_DUST_MAX of them */
static mtl_dust_view_t view;
static mtl_dust_mote_t motes[MTL_DUST_MAX]; /* the next traced view's */
static unsigned count;
static id<MTLBuffer> ring;                  /* where this frame has them, once their light is asked */
static size_t ring_ofs;
static unsigned lit_count;                  /* the specks whose light this view asked: what the draw may read */
static unsigned late_count;                 /* those that wait for the scaler (rmb_dust_fx_late) */
static rm_rtdir_view_t late_dv;             /* the view they were lit for */

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_DUST_SET(slot, obj) \
	do \
	{ \
		if (slot) \
		{ \
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_RT); \
		} \
		(slot) = (obj); \
		if (slot) \
		{ \
			rm_ledger_create(&rmb_ledger, RM_OBJ_RT); \
		} \
	} while (0)

/* the pipelines and the buffer, made at the first view with a speck; 0 when they cannot be, said once */
static int
rmb_dust_open(void)
{
	if (dust_open || dust_refused)
	{
		return dust_open;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		id<MTLFunction> k = rmb_library() ? [rmb_library() newFunctionWithName:@"rm_dust_light"] : nil;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = k ? [rmb_library() newFunctionWithName:@"rm_vertex_dust"] : nil;
		d.fragmentFunction = k ? [rmb_library() newFunctionWithName:@"rm_fragment_dust"] : nil;
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
		d.colorAttachments[0].blendingEnabled = YES;
		d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
		d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOne;
		d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorZero;
		d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;

		if (rmb_device && k && d.vertexFunction && d.fragmentFunction)
		{
			RMB_DUST_SET(light_pipe, [rmb_device newComputePipelineStateWithFunction:k error:&e]);
			RMB_DUST_SET(draw_pipe, light_pipe ? rmb_new_render_pipe(d, &e) : nil);
			RMB_DUST_SET(lit, draw_pipe ? [rmb_device newBufferWithLength:MTL_DUST_MAX * 4 * sizeof(float)
					options:MTLResourceStorageModePrivate] : nil);
		}

		if (!lit)
		{
			fprintf(stderr, "ref_metal: rt dust: cannot build its pipelines%s%s; no dust in the air\n", e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_dust_close();
			dust_refused = 1;
			return 0;
		}
	}

	dust_open = 1;
	return 1;
}

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_dust_close(void)
{
	@autoreleasepool
	{
		RMB_DUST_SET(light_pipe, nil);
		RMB_DUST_SET(draw_pipe, nil);
		RMB_DUST_SET(lit, nil);
		ring = nil;
	}

	dust_open = dust_refused = 0;
	count = lit_count = late_count = 0;
}

void
rmb_dust_set_view(const mtl_dust_view_t *d, const mtl_dust_mote_t *m, unsigned n)
{
	count = lit_count = late_count = 0;

	if (!d || !m || !n)
	{
		return;
	}

	count = (n < MTL_DUST_MAX) ? n : MTL_DUST_MAX;
	view = *d;
	view.count = count;
	memcpy(motes, m, count * sizeof(motes[0]));
}

void
rmb_dust_fx_light(id<MTLComputeCommandEncoder> ce)
{
	const unsigned n = count;
	void *at;

	/* a view's specks are lit once: a second view of the frame sets its own */
	count = lit_count = late_count = 0;
	ring = nil;

	if (!n || !ce || !rmb_dust_open())
	{
		return;
	}

	at = rmb_frame_ring_take(n * sizeof(motes[0]), &ring, &ring_ofs);

	if (!at)
	{
		ring = nil;
		return;
	}

	memcpy(at, motes, n * sizeof(motes[0]));
	[ce setComputePipelineState:light_pipe];
	[ce setBuffer:ring offset:ring_ofs atIndex:12];
	[ce setBuffer:lit offset:0 atIndex:13];
	[ce setBytes:&view length:sizeof(view) atIndex:14];
	[ce dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
	lit_count = n;
}

/* the specks n into enc, whose target is tw by th, hidden by what depth shows; dv the view, view the specks' own */
static void
rmb_dust_draw(id<MTLRenderCommandEncoder> enc, id<MTLTexture> depth, const rm_rtdir_view_t *dv, unsigned n, NSUInteger tw, NSUInteger th)
{
	if (!rmb_fmt_bind(enc, draw_pipe))
	{
		return;
	}

	view.target[0] = (float)tw;
	view.target[1] = (float)th;
	[enc setVertexBytes:dv length:sizeof(*dv) atIndex:0];
	[enc setVertexBytes:&view length:sizeof(view) atIndex:1];
	[enc setVertexBuffer:ring offset:ring_ofs atIndex:2];
	[enc setVertexBuffer:lit offset:0 atIndex:3];
	[enc setFragmentBytes:dv length:sizeof(*dv) atIndex:0];
	[enc setFragmentBytes:&view length:sizeof(view) atIndex:1];
	[enc setFragmentTexture:depth atIndex:0];
	[enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:n];
	rmb_counts.draws++;
}

void
rmb_dust_fx_draw(rmb_rtfx_io_t *io, const void *dv)
{
	const unsigned n = lit_count;

	lit_count = 0;
	late_count = 0;   /* those of an older view that no scaler and no stretch has asked for */

	if (!n || !dust_open || !ring || !dv || !io || !io->enc || !io->depth || !io->target)
	{
		return;
	}

	/* MetalFX's denoiser takes a fine bright speck for noise and puts it out: under it they are drawn after it */
	if (rmb_fx_ready() && (rmb_fx_held() == RM_FX_DENOISED))
	{
		memcpy(&late_dv, dv, sizeof(late_dv));
		late_count = n;
		return;
	}

	rmb_dust_draw(io->enc, io->depth, dv, n, io->target.width, io->target.height);
}

void
rmb_dust_fx_late(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect, float jx, float jy)
{
	const unsigned n = late_count;
	MTLRenderPassDescriptor *rp;
	id<MTLRenderCommandEncoder> enc;

	late_count = 0;

	if (!n || !dust_open || !ring || !frame || !depth || !mtl_dust_late(&view, late_dv.vp, rect, jx, jy))
	{
		return;
	}

	rp = [MTLRenderPassDescriptor renderPassDescriptor];
	rp.colorAttachments[0].texture = frame;
	rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	enc = rmb_frame_open_pass(rp, 0, 0, 0);

	if (enc)
	{
		rmb_dust_draw(enc, depth, &late_dv, n, frame.width, frame.height);
		rmb_frame_close_pass();
	}
}
