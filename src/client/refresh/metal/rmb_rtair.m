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
 * The Metal back end of the light seen in the air (r_rt_air, TASK426;
 * header/rm_rtair.h): the three pipelines of rm_rtair.metal, the traced
 * picture and the two it is kept in from view to view, at one pixel in
 * MTL_RTA_DIV on each axis, and their passes on the frame's command
 * buffer. Every object is counted in the ledger as RM_OBJ_RT.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "header/rm_gbuf.h"
#include "header/rm_rt.h"
#include "header/rm_rtdir.h"
#include "header/rm_rtair.h"
#include "header/rmb_internal.h"
#include "common/mtl_rtexp_math.h"

#if !__has_feature(objc_arc)
#error "rmb_rtair.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

/* the history's share of a view that follows the last one */
#define RMB_RTA_KEEP 0.93f

static int air_open;
static id<MTLComputePipelineState> trace_pipe, gather_pipe;
static id<MTLRenderPipelineState> over_pipe, sky_pipe, guide_pipe;   /* over the walls; over the sky, in the picture and in the albedo */
static id<MTLTexture> t_now, t_kept[2];   /* the traced light; the gathered one of this view and the last, in turn */
static int kept;                          /* the one the last view wrote */
static mtl_rta_view_t view;
static rm_rtdir_view_t dview;             /* the direct light's view as the trace bound it */
static int view_set, traced;
static struct { int valid; float mvp[16], vp[4], eye[3]; } last, now;

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_RTA_SET(slot, obj) \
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

/*
 * The sky's pipeline into a target of format f: of the air's light and of
 * what is there the brighter, channel by channel, so haze before a bright
 * sky adds nothing to it and shows before a dark one. The alpha stays.
 */
static id<MTLRenderPipelineState>
rmb_rtair_sky_pipe(MTLPixelFormat f, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rta_sky"];
	d.colorAttachments[0].pixelFormat = f;
	d.colorAttachments[0].blendingEnabled = YES;
	d.colorAttachments[0].rgbBlendOperation = MTLBlendOperationMax;
	d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
	d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOne;
	d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorZero;
	d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;
	return (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, e) : nil;
}

int
rmb_rtair_open(char *err, size_t errlen)
{
	if (air_open)
	{
		return 1;
	}

	if (!rmb_device || !rmb_device.supportsRaytracing || !rmb_library())
	{
		snprintf(err, errlen, "no device with ray tracing, or no shader library");
		return 0;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rta_trace"];
		id<MTLFunction> g = [rmb_library() newFunctionWithName:@"rm_rta_gather"];
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rta"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
		d.colorAttachments[0].blendingEnabled = YES;
		d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
		d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
		d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorZero;
		d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;

		if (k && g && d.vertexFunction && d.fragmentFunction)
		{
			RMB_RTA_SET(trace_pipe, [rmb_device newComputePipelineStateWithFunction:k error:&e]);
			RMB_RTA_SET(gather_pipe, trace_pipe ? [rmb_device newComputePipelineStateWithFunction:g error:&e] : nil);
			RMB_RTA_SET(over_pipe, gather_pipe ? rmb_new_render_pipe(d, &e) : nil);
			RMB_RTA_SET(sky_pipe, over_pipe ? rmb_rtair_sky_pipe(MTLPixelFormatBGRA8Unorm, &e) : nil);
			RMB_RTA_SET(guide_pipe, sky_pipe ? rmb_rtair_sky_pipe(MTLPixelFormatRGBA8Unorm, &e) : nil);
		}

		if (!guide_pipe)
		{
			snprintf(err, errlen, "cannot build its pipelines%s%s", e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_rtair_close();
			return 0;
		}
	}

	air_open = 1;
	return 1;
}

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_rtair_close(void)
{
	@autoreleasepool
	{
		RMB_RTA_SET(trace_pipe, nil);
		RMB_RTA_SET(gather_pipe, nil);
		RMB_RTA_SET(over_pipe, nil);
		RMB_RTA_SET(sky_pipe, nil);
		RMB_RTA_SET(guide_pipe, nil);
		RMB_RTA_SET(t_now, nil);
		RMB_RTA_SET(t_kept[0], nil);
		RMB_RTA_SET(t_kept[1], nil);
	}

	rmb_rtdir_set_air(nil, 0);
	air_open = view_set = traced = last.valid = 0;
}

void
rmb_rtair_set_view(const mtl_rta_view_t *a, const float *mvp, const float *vp, const float *eye)
{
	/* a view that was set and never traced breaks the row */
	if (view_set)
	{
		last.valid = 0;
	}

	view_set = traced = 0;

	if (!air_open || !a || !mvp || !vp || !eye)
	{
		return;
	}

	view = *a;
	memcpy(now.mvp, mvp, sizeof(now.mvp));
	memcpy(now.vp, vp, sizeof(now.vp));
	memcpy(now.eye, eye, sizeof(now.eye));
	view_set = 1;
}

/* the three pictures at w x h, made again when the view's size changes */
static int
rmb_rtair_textures(NSUInteger w, NSUInteger h)
{
	MTLTextureDescriptor *d;

	if (t_now && t_kept[0] && t_kept[1] && (t_now.width == w) && (t_now.height == h))
	{
		return 1;
	}

	last.valid = 0;
	d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:w height:h mipmapped:NO];
	d.storageMode = MTLStorageModePrivate;
	d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
	RMB_RTA_SET(t_now, [rmb_device newTextureWithDescriptor:d]);
	RMB_RTA_SET(t_kept[0], [rmb_device newTextureWithDescriptor:d]);
	RMB_RTA_SET(t_kept[1], [rmb_device newTextureWithDescriptor:d]);
	return t_now && t_kept[0] && t_kept[1];
}

void
rmb_rtair_fx_trace(rmb_rtfx_io_t *io)
{
	const MTLSize group = MTLSizeMake(8, 8, 1);
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	rmb_rtdir_frame_t f;
	MTLSize size;

	if (!view_set)
	{
		last.valid = 0;
		return;
	}

	view_set = 0;

	if (!air_open || !io->depth || !rmb_rtdir_frame(&f))
	{
		last.valid = 0;
		return;
	}

	@autoreleasepool
	{
		size = MTLSizeMake((io->depth.width + MTL_RTA_DIV - 1) / MTL_RTA_DIV, (io->depth.height + MTL_RTA_DIV - 1) / MTL_RTA_DIV, 1);
		cmd = rmb_rtair_textures(size.width, size.height) ? rmb_frame_compute(&fno) : nil;
		ce = cmd ? [cmd computeCommandEncoder] : nil;

		if (!ce)
		{
			last.valid = 0;
			return;
		}

		/* the scene; its transmission and count go to slots 7 and 8, which the kernel does not read */
		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 7, 8))
		{
			[ce endEncoding];
			last.valid = 0;
			return;
		}

		/* the map's material ids; without them (0 triangles) every map triangle shadows */
		if (!rmb_rt_bind_materials(ce, 4, 5))
		{
			const uint32_t none = 0;

			[ce setBuffer:f.lights offset:0 atIndex:4];
			[ce setBytes:&none length:sizeof(none) atIndex:5];
		}

		/* where the last view saw the same air, unless the player was moved */
		view.keep = (last.valid && (fabsf(now.eye[0] - last.eye[0]) + fabsf(now.eye[1] - last.eye[1]) +
				fabsf(now.eye[2] - last.eye[2]) < 128.0f)) ? RMB_RTA_KEEP : 0.0f;
		memcpy(view.prev, last.mvp, sizeof(view.prev));
		memcpy(view.vp, last.vp, sizeof(view.vp));
		/* in Ray traced too the light as it is before its brightness follows, drawn darker where the view is */
		dview = f.plain;

		[ce setComputePipelineState:trace_pipe];
		[ce setTexture:io->depth atIndex:0];
		[ce setTexture:t_now atIndex:1];
		[ce setBytes:&dview length:sizeof(dview) atIndex:0];
		[ce setBytes:f.styles length:3 * RM_RTL_STYLES * sizeof(float) atIndex:1];
		[ce setBuffer:f.grid offset:0 atIndex:6];
		[ce setBuffer:f.lights offset:0 atIndex:9];
		[ce setBuffer:f.tile offset:0 atIndex:10];
		[ce setBytes:&view length:sizeof(view) atIndex:11];
		[ce dispatchThreads:size threadsPerThreadgroup:group];
		[ce memoryBarrierWithScope:MTLBarrierScopeTextures];

		[ce setComputePipelineState:gather_pipe];
		[ce setTexture:t_kept[kept] atIndex:2];
		[ce setTexture:t_kept[1 - kept] atIndex:3];
		[ce dispatchThreads:size threadsPerThreadgroup:group];
		[ce endEncoding];
	}

	kept = 1 - kept;
	rmb_rtdir_set_air(t_kept[kept], view.strength);   /* before the brightness: the measure takes it out of the walls' too */
	view.strength *= mtl_rtexp_air(f.bright);
	last = now;
	last.valid = 1;
	traced = 1;
}

/* one of the three draws of the air's light: the view, the air's picture, the depth and the material bound, the triangle drawn */
static void
rmb_rtair_draw(id<MTLRenderCommandEncoder> enc, const rmb_rtfx_io_t *io)
{
	[enc setFragmentBytes:&dview length:sizeof(dview) atIndex:0];
	[enc setFragmentBytes:&view length:sizeof(view) atIndex:11];
	[enc setFragmentTexture:io->depth atIndex:0];
	[enc setFragmentTexture:t_kept[kept] atIndex:1];
	[enc setFragmentTexture:io->material atIndex:2];   /* which pixels show the sky */
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
}

void
rmb_rtair_fx_post(rmb_rtfx_io_t *io)
{
	const int did = traced;

	traced = 0;

	if (!did || dview.show || !io->open || !io->open(io))
	{
		return;
	}

	/* over the walls it is added, and what is behind loses a little */
	if (rmb_fmt_bind(io->enc, over_pipe))
	{
		rmb_rtair_draw(io->enc, io);
	}

	/* before the sky it is not added: the brighter of the two stays */
	if (!rmb_fmt_bind(io->enc, sky_pipe))
	{
		return;
	}

	rmb_rtair_draw(io->enc, io);

	/*
	 * The sky's picture is its albedo, so what was done to the one is done
	 * to the other: MetalFX's denoiser (rmb_metalfx.m) works on the picture
	 * divided by the albedo, and the air's light over a sky whose albedo is
	 * next to 0 in a channel came out of that many times too bright, in
	 * blots (an orange sky went purple).
	 */
	if (io->albedo)
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

		rp.colorAttachments[0].texture = io->albedo;
		rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		io->enc = rmb_frame_open_pass(rp, 0, 0, 0);

		if (io->enc)
		{
			[io->enc setRenderPipelineState:guide_pipe];
			rmb_rtair_draw(io->enc, io);
		}
	}
}
