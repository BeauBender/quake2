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
 * The Metal back end of ref_metal's ray-traced ambient occlusion (RT5,
 * TASK57; header/rm_rtao.h): the kernel's and r_rt_ao_show's pipelines,
 * the blue-noise tile, the kernel's outputs at the render size (the AO
 * and the light the resolve reads), the dispatch on the frame's command
 * buffer between the G-buffer raster and the resolve (rmb_gbuf_resolve's
 * hook) over the frame's instance structure (rmb_rt_bind_scene) and the
 * map's per-triangle materials (rmb_rt_bind_materials), and the counts
 * and GPU time of each frame's pass for the r_rt_stats 2 line. Every
 * object is counted in the ledger as RM_OBJ_RT.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_gbuf.h"
#include "header/rm_rt.h"
#include "common/mtl_rtd_math.h"
#include "header/rm_rtao.h"
#include "header/rm_rtshadow.h"     /* FIX364: rmb_rts_ran */
#include "header/rm_rtgate.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_rtao.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

#define RMB_RTAO_GROUP 8        /* the kernel's threadgroup side */
/*
 * TASK417: the reach of the AO's denoiser at the traced size, in traced
 * pixels: 1 (3 x 3) covers at divisor 2 what the render size's 5 x 5 did
 */
#define RMB_RTAO_DN_LO_RADIUS 1u
#define RMB_RTAO_COUNTS 9       /* traced, occluded, at the floor, up, up and occluded, rays, hits, fallbacks, RT7's rejected (rm_rtao.metal) */

_Static_assert(sizeof(rm_rtao_view_t) == 128, "the view is rm_rtao.metal's 128 bytes");

static int ao_open;
static id<MTLComputePipelineState> trace_pipe;
static id<MTLComputePipelineState> one_pipe;    /* r_rt_ao_rays 1 at scale 1 (TASK157) */
static id<MTLComputePipelineState> lo_pipe;     /* r_rt_ao_scale below 1 (TASK157): the reduced-size rays */
static id<MTLComputePipelineState> up_pipe;     /* and their upsample to the render size */
static id<MTLRenderPipelineState> show_pipe;
static id<MTLBuffer> tile;              /* the blue-noise ranks, MTL_RTAO_TILE_N ushorts */
static id<MTLTexture> t_ao;             /* the AO, R8Unorm at the render size */
static id<MTLTexture> t_light;          /* the light the resolve reads, rm_hdr_light_format's at the render size */
static id<MTLTexture> t_ao_lo;          /* the traced AO at the reduced size, R8Unorm (TASK157); nil at div 1 */
static id<MTLBuffer> counts;            /* RMB_FRAMES_IN_FLIGHT slots of RMB_RTAO_COUNTS */
static id<MTLCounterSampleBuffer> samples;

/*
 * RT7's accumulation (TASK59 slice 1), made only while r_rt_temporal is
 * above 0: its pipeline, at the first view that accumulates, and the two
 * histories, RGBA32Float at the render size, read and written in turn.
 */
static id<MTLComputePipelineState> tmp_pipe;
static id<MTLComputePipelineState> tlo_pipe;    /* TASK417: RT7 at the traced size (rm_rtao_temporal_lo) */
static id<MTLComputePipelineState> dlo_pipe;    /* and its denoiser there (rm_rtao_denoise_lo); without it the accumulation alone */
static id<MTLTexture> t_acc_lo;                 /* the accumulated AO at the traced size, R16Float; made with the histories below scale 1 */
static unsigned long slot_judged[RMB_FRAMES_IN_FLIGHT]; /* the pixels RT7 judged: the traced size's below scale 1 */
static id<MTLComputePipelineState> uptmp_pipe;  /* TASK417: the upsample and the accumulation in one pass; without it the two */
static id<MTLTexture> t_hist[2];
static int hist_cur;                    /* the history this view reads; the other is written */
static rm_rtt_hist_t thist;             /* the last view encoded into it (slice 1b): a skipped one resets the next */
static int tmp_refused;                 /* the pipeline could not be made: not tried again until the AO is closed */
static id<MTLComputePipelineState> dn_pipe;  /* the denoiser (TASK59 slice 2), made with the accumulation */
static int dn_refused;                  /* the denoiser's pipeline could not be made: the frames are accumulated alone */
static int dn_allowed = 1;              /* TASK110 slice 3a: rmb_rtt_set_denoise, 0 under r_rt_temporal_reference */
static int rej_count;                   /* TASK246 slice 2: rmb_rtt_set_count, 1 under r_rt_stats 2: RT7's rejections counted */
static unsigned long tmp_bad_w, tmp_bad_h;  /* a render size whose histories could not be made: not tried again */
static rm_rtt_view_t tview;
static int tview_set;

/* per slot: the frame whose pass completed (set by its handler), the frame whose counts are awaited */
static atomic_ulong slot_done[RMB_FRAMES_IN_FLIGHT];
static int slot_pending[RMB_FRAMES_IN_FLIGHT];
static int slot_timed[RMB_FRAMES_IN_FLIGHT];
static unsigned long slot_frame[RMB_FRAMES_IN_FLIGHT], slot_pixels[RMB_FRAMES_IN_FLIGHT];
static unsigned slot_div[RMB_FRAMES_IN_FLIGHT];                 /* TASK126 slice 6: the view's divisor */
static unsigned long slot_tw[RMB_FRAMES_IN_FLIGHT], slot_th[RMB_FRAMES_IN_FLIGHT];  /* its traced size */
static unsigned long slot_w[RMB_FRAMES_IN_FLIGHT], slot_h[RMB_FRAMES_IN_FLIGHT];    /* the drawn size */
static int slot_counted[RMB_FRAMES_IN_FLIGHT];  /* TASK246 slice 2: the view's RT7 rejections were counted */
static rm_rtao_stats_t done[RMB_FRAMES_IN_FLIGHT];
static int ndone;

/* the view the next G-buffer view traces with, and whether this one traced */
static rm_rtao_view_t view;
static int view_set, traced;

/*
 * TASK61: the render stage (rm_rtao_rs.metal; FIX364: rmb_rt.m's rule). Its
 * pipelines: the resolve with the AO's queries, alone and with the
 * shadows' (slice 2), and below r_rt_ao_scale 1 the pass at the reduced
 * size into t_ao_lo (slice 3, option E). For the view whose trace gave its
 * queries to the resolve: its frame (the scene the resolve binds), until a
 * resolve draws it.
 */
static rmb_rtstage_t stage = {
	.fx = "ao",
	.fs = { @"rm_fragment_resolve_ao_rs", @"rm_fragment_resolve_rts_ao_rs", @"rm_fragment_rtao_lo_rs" },
	.fmt = { { MTLPixelFormatBGRA8Unorm }, { MTLPixelFormatBGRA8Unorm }, { MTLPixelFormatR8Unorm } }
};
static int rs_traced;
static unsigned long rs_fno;

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_RTAO_SET(slot, obj) \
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

int
rmb_rtao_open(char *err, size_t errlen)
{
	if (ao_open)
	{
		return 1;
	}

	if (!rmb_device || !rmb_device.supportsRaytracing || !rmb_library())
	{
		snprintf(err, errlen, "%s", !rmb_device ? "no Metal device" :
				!rmb_library() ? "no shader library" : "the device has no ray tracing");
		return 0;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtao_trace"];
		id<MTLFunction> k1 = [rmb_library() newFunctionWithName:@"rm_rtao_trace1"];
		id<MTLFunction> klo = [rmb_library() newFunctionWithName:@"rm_rtao_trace_lo"];
		id<MTLFunction> kup = [rmb_library() newFunctionWithName:@"rm_rtao_upsample"];
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
		id<MTLCounterSet> ts = nil;
		unsigned short *ranks = malloc(MTL_RTAO_TILE_N * sizeof(*ranks));

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rtao_show"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

		if (!k || !k1 || !klo || !kup || !d.vertexFunction || !d.fragmentFunction)
		{
			free(ranks);
			snprintf(err, errlen, "the shader library has no rm_rtao_trace, rm_rtao_trace1, rm_rtao_trace_lo, rm_rtao_upsample or rm_fragment_rtao_show");
			return 0;
		}

		/* the tile, made in code (rm_rtao_bluenoise) */
		if (!ranks || !rm_rtao_bluenoise(ranks))
		{
			free(ranks);
			snprintf(err, errlen, "cannot make the blue-noise tile");
			return 0;
		}

		RMB_RTAO_SET(tile, [rmb_device newBufferWithBytes:ranks length:MTL_RTAO_TILE_N * sizeof(*ranks)
				options:MTLResourceStorageModeShared]);
		free(ranks);
		RMB_RTAO_SET(trace_pipe, [rmb_device newComputePipelineStateWithFunction:k error:&e]);
		RMB_RTAO_SET(one_pipe, trace_pipe ? [rmb_device newComputePipelineStateWithFunction:k1 error:&e] : nil);
		RMB_RTAO_SET(lo_pipe, one_pipe ? [rmb_device newComputePipelineStateWithFunction:klo error:&e] : nil);
		RMB_RTAO_SET(up_pipe, lo_pipe ? [rmb_device newComputePipelineStateWithFunction:kup error:&e] : nil);
		RMB_RTAO_SET(show_pipe, up_pipe ? rmb_new_render_pipe(d, &e) : nil);
		RMB_RTAO_SET(counts, [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * RMB_RTAO_COUNTS * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);

		if (!tile || !trace_pipe || !one_pipe || !lo_pipe || !up_pipe || !show_pipe || !counts)
		{
			snprintf(err, errlen, "cannot build the AO pipelines%s%s", e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_rtao_close();
			return 0;
		}

		/* the pass's GPU time, where the device samples timestamps at the encoders' boundaries */
		for (id<MTLCounterSet> cs in rmb_device.counterSets)
		{
			if ([cs.name isEqualToString:MTLCommonCounterSetTimestamp])
			{
				ts = cs;
			}
		}

		if (ts && [rmb_device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
		{
			MTLCounterSampleBufferDescriptor *sd = [MTLCounterSampleBufferDescriptor new];

			sd.counterSet = ts;
			sd.storageMode = MTLStorageModeShared;
			sd.sampleCount = RMB_FRAMES_IN_FLIGHT * 2;
			RMB_RTAO_SET(samples, [rmb_device newCounterSampleBufferWithDescriptor:sd error:&e]);
		}
	}

	for (int i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
	{
		atomic_store(&slot_done[i], ~0UL);   /* no frame */
		slot_pending[i] = 0;
	}

	ndone = 0;
	view_set = traced = 0;
	ao_open = 1;
	return 1;
}

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_rtao_close(void)
{
	@autoreleasepool
	{
		RMB_RTAO_SET(trace_pipe, nil);
		RMB_RTAO_SET(one_pipe, nil);
		RMB_RTAO_SET(lo_pipe, nil);
		RMB_RTAO_SET(up_pipe, nil);
		RMB_RTAO_SET(show_pipe, nil);
		RMB_RTAO_SET(tile, nil);
		RMB_RTAO_SET(t_ao, nil);
		RMB_RTAO_SET(t_light, nil);
		RMB_RTAO_SET(t_ao_lo, nil);
		RMB_RTAO_SET(counts, nil);
		RMB_RTAO_SET(samples, nil);
		RMB_RTAO_SET(tmp_pipe, nil);
		RMB_RTAO_SET(uptmp_pipe, nil);
		RMB_RTAO_SET(tlo_pipe, nil);
		RMB_RTAO_SET(dlo_pipe, nil);
		RMB_RTAO_SET(t_acc_lo, nil);
		RMB_RTAO_SET(dn_pipe, nil);
		RMB_RTAO_SET(t_hist[0], nil);
		RMB_RTAO_SET(t_hist[1], nil);
	}

	rmb_rt_stage_close(&stage);
	ao_open = 0;
	view_set = traced = rs_traced = 0;
	rs_fno = 0;
	tview_set = hist_cur = tmp_refused = dn_refused = 0;
	tmp_bad_w = tmp_bad_h = 0;
	rm_rtt_hist_reset(&thist);
	ndone = 0;
}

/* the traced AO at the reduced size of div (TASK157): made again when that size changes, released at div 1 */
static int
rmb_rtao_prepare_lo(unsigned long w, unsigned long h, unsigned div)
{
	const unsigned long lw = mtl_rtao_lo_size((unsigned)w, div), lh = mtl_rtao_lo_size((unsigned)h, div);

	if (div <= 1)
	{
		RMB_RTAO_SET(t_ao_lo, nil);
		return 1;
	}

	if (t_ao_lo && (t_ao_lo.width == lw) && (t_ao_lo.height == lh))
	{
		return 1;
	}

	@autoreleasepool
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
				width:lw height:lh mipmapped:NO];

		/* TASK61 slice 3: and the render stage's pass at this size draws into it */
		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite | MTLTextureUsageRenderTarget;
		RMB_RTAO_SET(t_ao_lo, [rmb_device newTextureWithDescriptor:d]);

		if (!t_ao_lo)
		{
			return 0;
		}

		fprintf(stderr, "ref_metal: rt ao traced at %lux%lu (1/%u): %lu bytes allocated\n", lw, lh, div,
				(unsigned long)t_ao_lo.allocatedSize);
	}

	return 1;
}

int
rmb_rtao_prepare(unsigned long w, unsigned long h, unsigned div)
{
	const MTLPixelFormat lf = (MTLPixelFormat)rm_hdr_light_format(rmb_hdr_on());

	if (!ao_open || !trace_pipe || !one_pipe || !lo_pipe || !up_pipe || !counts || (w < 1) || (h < 1) || (w > 0xffffffffUL) ||
		(h > 0xffffffffUL) || (div < 1) || (div > MTL_RTAO_DIV_MAX))
	{
		return 0;
	}

	if (!rmb_rtao_prepare_lo(w, h, div))
	{
		return 0;
	}

	/* HD6: a live r_hdr switch remakes the light and restarts the history */
	if (t_light && (t_light.pixelFormat != lf))
	{
		RMB_RTAO_SET(t_light, nil);
		rm_rtt_hist_reset(&thist);
	}

	/* the outputs at the render size, made again when it changes */
	if (t_ao && t_light && (t_ao.width == w) && (t_ao.height == h))
	{
		return 1;
	}

	@autoreleasepool
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
				width:w height:h mipmapped:NO];

		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
		RMB_RTAO_SET(t_ao, [rmb_device newTextureWithDescriptor:d]);
		d.pixelFormat = lf;
		RMB_RTAO_SET(t_light, [rmb_device newTextureWithDescriptor:d]);

		if (!t_ao || !t_light)
		{
			RMB_RTAO_SET(t_ao, nil);
			RMB_RTAO_SET(t_light, nil);
			return 0;
		}

		fprintf(stderr, "ref_metal: rt ao %lux%lu: %lu bytes allocated\n", w, h,
				(unsigned long)(t_ao.allocatedSize + t_light.allocatedSize));
	}

	return 1;
}

int
rmb_rtao_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h)
{
	tview_set = 0;

	/* off: no history is kept, nor the denoiser's pipeline (slice 2b, review note N3; made again with the accumulation) */
	if (!t || !(t->alpha > 0.0f) || !ao_open || (w < 1) || (h < 1) || (w > 0xffffffffUL) || (h > 0xffffffffUL))
	{
		if (t_hist[0] || t_hist[1] || dn_pipe)
		{
			RMB_RTAO_SET(t_hist[0], nil);
			RMB_RTAO_SET(t_hist[1], nil);
			RMB_RTAO_SET(dn_pipe, nil);
			RMB_RTAO_SET(dlo_pipe, nil);
			RMB_RTAO_SET(t_acc_lo, nil);
		}

		rm_rtt_hist_reset(&thist);
		return 0;
	}

	/* a failure is latched (review note N1): the pipeline until the AO is closed, the histories for that size */
	if (tmp_refused || ((w == tmp_bad_w) && (h == tmp_bad_h)))
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!tmp_pipe)
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtao_temporal"];

			RMB_RTAO_SET(tmp_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!tmp_pipe)
			{
				tmp_refused = 1;
				fprintf(stderr, "ref_metal: rt temporal: no AO accumulation pipeline\n");
				return 0;
			}

			/* TASK417: the traced size's, made with it and tried once; without it nothing accumulates below scale 1 */
			k = [rmb_library() newFunctionWithName:@"rm_rtao_temporal_lo"];
			RMB_RTAO_SET(tlo_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			/* TASK417: made with it and tried once; without it the two kernels run as before */
			k = [rmb_library() newFunctionWithName:@"rm_rtao_upsample_temporal"];
			RMB_RTAO_SET(uptmp_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);
		}

		/* TASK59 slice 2: the denoiser; without it the frames are accumulated alone */
		if (!dn_pipe && !dn_refused)
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtao_denoise"];

			RMB_RTAO_SET(dn_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!dn_pipe)
			{
				dn_refused = 1;
				fprintf(stderr, "ref_metal: rt temporal: no AO denoise pipeline\n");
			}
			else
			{
				/* TASK417: the traced size's with it */
				k = [rmb_library() newFunctionWithName:@"rm_rtao_denoise_lo"];
				RMB_RTAO_SET(dlo_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);
			}
		}

		if (!t_hist[0] || !t_hist[1] || (t_hist[0].width != w) || (t_hist[0].height != h))
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float
					width:w height:h mipmapped:NO];

			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTAO_SET(t_hist[0], [rmb_device newTextureWithDescriptor:d]);
			RMB_RTAO_SET(t_hist[1], [rmb_device newTextureWithDescriptor:d]);

			rm_rtt_hist_reset(&thist);

			if (!t_hist[0] || !t_hist[1])
			{
				RMB_RTAO_SET(t_hist[0], nil);
				RMB_RTAO_SET(t_hist[1], nil);
				tmp_bad_w = w;
				tmp_bad_h = h;
				fprintf(stderr, "ref_metal: rt temporal %lux%lu: the AO's histories cannot be made\n", w, h);
				return 0;
			}

			hist_cur = 0;
			fprintf(stderr, "ref_metal: rt temporal %lux%lu: %lu bytes allocated\n", w, h,
					(unsigned long)(t_hist[0].allocatedSize + t_hist[1].allocatedSize));
		}
	}

	/*
	 * TASK417: below scale 1 (the caller gives the traced size) the
	 * accumulated AO that the upsample reads, at the histories' size;
	 * without it nothing accumulates there
	 */
	if (!view_set || (view.div <= 1))
	{
		RMB_RTAO_SET(t_acc_lo, nil);
	}
	else if (!t_acc_lo || (t_acc_lo.width != w) || (t_acc_lo.height != h))
	{
		@autoreleasepool
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR16Float
					width:w height:h mipmapped:NO];

			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTAO_SET(t_acc_lo, [rmb_device newTextureWithDescriptor:d]);
		}

		if (!t_acc_lo || !tlo_pipe)
		{
			return 0;
		}
	}

	tview = *t;
	tview_set = 1;
	return 1;
}

int
rmb_rtao_denoises(void)
{
	return (tview_set && dn_pipe && dn_allowed) ? 1 : 0;
}

void
rmb_rtt_set_denoise(int on)
{
	dn_allowed = (on != 0);
}

int
rmb_rtt_denoise_on(void)
{
	return dn_allowed;
}

void
rmb_rtt_set_count(int on)
{
	rej_count = (on != 0);
}

int
rmb_rtt_count_on(void)
{
	return rej_count;
}

/* slice 3: below scale 1 (the view's divisor, set before) the AO's light is in its texture before any resolve, so none joins it */
int
rmb_rtao_set_stage(int render, int with_rts)
{
	return rmb_rt_stage_set(&stage, render, ao_open, (view.div > 1) ? 4u : with_rts ? 3u : 1u);
}

int
rmb_rtao_ran(void)
{
	return stage.ran;
}

/* TASK61 slice 2: the AO's view, tile and material ids (or none) for a fragment function at at to at + 3 */
static void
rmb_rtao_rs_bind(id<MTLRenderCommandEncoder> enc, int at)
{
	[enc setFragmentBytes:&view length:sizeof(view) atIndex:(NSUInteger)at];
	[enc setFragmentBuffer:tile offset:0 atIndex:(NSUInteger)(at + 1)];

	/* without them (0 triangles) every map triangle occludes, as the kernel's */
	if (!rmb_rt_bind_materials_fragment(enc, at + 2, at + 3))
	{
		const uint32_t none = 0;

		[enc setFragmentBuffer:tile offset:0 atIndex:(NSUInteger)(at + 2)];
		[enc setFragmentBytes:&none length:sizeof(none) atIndex:(NSUInteger)(at + 3)];
	}
}

id<MTLRenderPipelineState>
rmb_rtao_rs_join(id<MTLRenderCommandEncoder> enc, int at, unsigned long fno)
{
	/* round 2: the AO's view only for the frame the shadows bound the scene for */
	if (!rs_traced || (rs_fno != fno) || !ao_open || !stage.pipe[1] || !enc || !tile)
	{
		return nil;
	}

	rmb_rtao_rs_bind(enc, at);
	rs_traced = 0;
	return stage.pipe[1];
}

void
rmb_rtao_rs_joined(void)
{
	stage.ran = RM_RTG_STAGE_RENDER;
}

void
rmb_rtao_set_view(const rm_rtao_view_t *v)
{
	view_set = 0;

	if (!ao_open || !v)
	{
		return;
	}

	view = *v;
	view_set = 1;
}

/* the counts and times of the slots whose frames completed since the last read */
static void
rmb_rtao_read(void)
{
	int k;

	for (k = 0; k < RMB_FRAMES_IN_FLIGHT; k++)
	{
		const uint32_t *c;
		rm_rtao_stats_t *s;

		if (!slot_pending[k] || (atomic_load(&slot_done[k]) != slot_frame[k]))
		{
			continue;
		}

		slot_pending[k] = 0;

		if (ndone >= RMB_FRAMES_IN_FLIGHT)
		{
			continue;
		}

		c = (const uint32_t *)counts.contents + k * RMB_RTAO_COUNTS;
		s = &done[ndone++];
		memset(s, 0, sizeof(*s));
		s->frame = slot_frame[k];
		s->pixels = slot_pixels[k];
		s->traced = c[0];
		s->occluded = c[1];
		s->floored = c[2];
		s->up = c[3];
		s->up_occluded = c[4];
		s->rays = c[5];
		s->hits = c[6];
		s->fallbacks = c[7];
		s->counted = slot_counted[k];
		s->rejected = slot_counted[k] ? c[8] : 0;
		s->judged = slot_counted[k] ? slot_judged[k] : 0;
		s->div = slot_div[k];
		s->tw = slot_tw[k];
		s->th = slot_th[k];
		s->w = slot_w[k];
		s->h = slot_h[k];
		s->ms = -1;

		if (slot_timed[k] && samples)
		{
			NSData *d = [samples resolveCounterRange:NSMakeRange((NSUInteger)k * 2, 2)];
			const MTLCounterResultTimestamp *t = d ? (const MTLCounterResultTimestamp *)d.bytes : NULL;

			if (t && (d.length >= 2 * sizeof(*t)) && (t[0].timestamp != MTLCounterErrorValue) &&
				(t[1].timestamp != MTLCounterErrorValue) && (t[1].timestamp >= t[0].timestamp))
			{
				s->ms = rmb_rt_gpu_ms(t[1].timestamp - t[0].timestamp);
			}
		}
	}
}

int
rmb_rtao_stats(rm_rtao_stats_t *s, int cap)
{
	int i, n;

	if (!ao_open)
	{
		return 0;
	}

	rmb_rtao_read();
	n = (ndone < cap) ? ndone : cap;

	for (i = 0; i < n; i++)
	{
		s[i] = done[i];
	}

	ndone = 0;
	return n;
}

/* the kernels' textures, view, tile and slot on ce, the scene and the material ids apart; below divisor 1 the reduced size's AO with them */
static void
rmb_rtao_bind(id<MTLComputeCommandEncoder> ce, int slot, id<MTLTexture> depth, id<MTLTexture> normal,
		id<MTLTexture> material, id<MTLTexture> light)
{
	[ce setTexture:depth atIndex:0];
	[ce setTexture:normal atIndex:1];
	[ce setTexture:material atIndex:2];
	[ce setTexture:light atIndex:3];
	[ce setTexture:t_ao atIndex:4];
	[ce setTexture:t_light atIndex:5];
	[ce setBytes:&view length:sizeof(view) atIndex:0];
	[ce setBuffer:tile offset:0 atIndex:1];
	[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTAO_COUNTS * sizeof(uint32_t) atIndex:6];

	if (view.div > 1)
	{
		[ce setTexture:t_ao_lo atIndex:6];
	}
}

/*
 * TASK61 slice 3 (option E): the view's AO queries in the render stage's
 * pass at the reduced size: a full-screen triangle over t_ao_lo
 * (rm_fragment_rtao_lo_rs, the AO rm_rtao_trace_lo writes), then
 * rm_rtao_upsample at the render size as the compute path dispatches it,
 * behind the pass: the AO and the light the resolve reads. The view takes
 * no counts (the slot's are zeroed for the upsample and not read) and no
 * time. 0 when either could not be encoded.
 */
static int
rmb_rtao_trace_rs_lo(id<MTLCommandBuffer> cmd, unsigned long fno, int slot, id<MTLTexture> depth, id<MTLTexture> normal,
		id<MTLTexture> material, id<MTLTexture> light)
{
	id<MTLComputeCommandEncoder> ce;
	/* the scene's transmission and count go to slots 7 and 8, which the pass does not read */
	id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, 2, cmd, fno, t_ao_lo, nil, nil, 0, 0, 7);

	if (!re)
	{
		return 0;
	}

	/* the map's material ids; without them (0 triangles) every map triangle occludes */
	if (!rmb_rt_bind_materials_fragment(re, 4, 5))
	{
		const uint32_t none = 0;

		[re setFragmentBuffer:tile offset:0 atIndex:4];
		[re setFragmentBytes:&none length:sizeof(none) atIndex:5];
	}

	[re setFragmentBytes:&view length:sizeof(view) atIndex:0];
	[re setFragmentBuffer:tile offset:0 atIndex:1];
	[re setFragmentTexture:depth atIndex:0];
	[re setFragmentTexture:normal atIndex:1];
	[re setFragmentTexture:material atIndex:2];
	[re drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	[re endEncoding];

	ce = rmb_rt_stage_up(cmd, nil, 0);

	if (!ce)
	{
		return 0;
	}

	[ce setComputePipelineState:up_pipe];
	rmb_rtao_bind(ce, slot, depth, normal, material, light);
	[ce dispatchThreads:MTLSizeMake(depth.width, depth.height, 1)
			threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
	[ce endEncoding];
	stage.ran = RM_RTG_STAGE_RENDER;
	traced = 1;
	return 1;
}

id<MTLTexture>
rmb_rtao_trace(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> light)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	const NSUInteger w = depth.width, h = depth.height;
	int asked = rmb_rt_stage_begin(&stage);   /* TASK61: the view's queries on the render stage (rm_rtg_stage_ao) */
	int slot, timed;
	/* RT7's accumulation runs after the trace (the test of TASK59 slice 1), and where its motion vectors are (TASK417) */
	const int temporal = tview_set && tmp_pipe && t_hist[0] && t_hist[1] && (t_hist[0].width == w) && (t_hist[0].height == h);
	id<MTLTexture> mv = temporal ? rmb_gbuf_motion() : nil;
	int fused;

	traced = 0;
	rs_traced = 0;

	if (!ao_open || !view_set || !depth || !normal || !material || !light)
	{
		return nil;
	}

	view_set = 0;
	rmb_rtao_read();

	/* the outputs, made by rmb_rtao_prepare before the raster at this size (and the reduced one) */
	if (!t_ao || !t_light || (t_ao.width != w) || (t_ao.height != h) || (light.width != w) || (light.height != h))
	{
		return nil;
	}

	if ((view.div > 1) && (!t_ao_lo || (t_ao_lo.width != mtl_rtao_lo_size((unsigned)w, view.div)) ||
		(t_ao_lo.height != mtl_rtao_lo_size((unsigned)h, view.div))))
	{
		return nil;
	}

	/*
	 * FIX364: at scale 1 the AO goes to the shadows' resolve or its own; where
	 * the shadows' dispatch ran in their pass's place, their compute resolve
	 * reads the AO's light, so the AO's dispatch makes it (nothing is refused:
	 * the next view's rule keeps the AO on compute, RM_RTG_STAGE_WHY_SHADOWS)
	 */
	if ((view.div <= 1) && (rmb_rts_ran() == RM_RTG_STAGE_COMPUTE))
	{
		asked = 0;
	}

	@autoreleasepool
	{
		/* ends the raster (or RT3's kernel): the kernel reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return nil;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		timed = (samples != nil);

		/*
		 * The frame that used this slot before has completed on the GPU (the
		 * frame semaphore), though its handler may not have run yet: its
		 * counts are dropped, and its handler, naming its own frame, does not
		 * mark this one done.
		 */
		memset((uint32_t *)counts.contents + slot * RMB_RTAO_COUNTS, 0, RMB_RTAO_COUNTS * sizeof(uint32_t));
		slot_pending[slot] = slot_counted[slot] = 0;

		if (asked && (view.div > 1) && rmb_rtao_trace_rs_lo(cmd, fno, slot, depth, normal, material, light))
		{
			return t_light;
		}

		/* TASK61 slice 2: no dispatch, the resolve makes the light; only with a scene, the one thing it could refuse (FIX364) */
		if (asked && (view.div <= 1) && rmb_rt_stage_scene(&stage, fno))
		{
			rs_fno = fno;
			rs_traced = 1;
			return nil;
		}

		if (timed)
		{
			MTLComputePassDescriptor *cp = [MTLComputePassDescriptor computePassDescriptor];

			cp.sampleBufferAttachments[0].sampleBuffer = samples;
			cp.sampleBufferAttachments[0].startOfEncoderSampleIndex = (NSUInteger)slot * 2;
			cp.sampleBufferAttachments[0].endOfEncoderSampleIndex = (NSUInteger)slot * 2 + 1;
			ce = [cmd computeCommandEncoderWithDescriptor:cp];
		}
		else
		{
			ce = [cmd computeCommandEncoder];
		}

		if (!ce)
		{
			return nil;
		}

		/* every pixel traced (TASK57's kernel, or one ray a pixel), or the rays at the reduced size first (TASK157) */
		[ce setComputePipelineState:(view.div > 1) ? lo_pipe : (view.rays < 2) ? one_pipe : trace_pipe];

		/* the scene; its transmission and count go to slots 7 and 8, which the kernel does not read */
		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 7, 8))
		{
			[ce endEncoding];
			return nil;
		}

		/* the map's material ids; without them (0 triangles) every map triangle occludes */
		if (!rmb_rt_bind_materials(ce, 4, 5))
		{
			const uint32_t none = 0;

			[ce setBuffer:counts offset:0 atIndex:4];
			[ce setBytes:&none length:sizeof(none) atIndex:5];
		}

		rmb_rtao_bind(ce, slot, depth, normal, material, light);

		if (view.div > 1)
		{
			/*
			 * TASK157: the rays at the reduced size, then their upsample at the
			 * render size, which reads what they wrote: a serial encoder runs
			 * its dispatches in order.
			 */
			[ce dispatchThreads:MTLSizeMake(t_ao_lo.width, t_ao_lo.height, 1)
					threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
			[ce memoryBarrierWithScope:MTLBarrierScopeTextures];

			/*
			 * TASK417: RT7 at the traced size, as the sun's (rmb_rtsun_encode_lo):
			 * the accumulation, its denoiser, and the upsample reads their AO in
			 * the traced one's place. Only while the histories are at that size
			 * and the motion vectors at the render size.
			 */
			if (tview_set && tlo_pipe && t_acc_lo && t_hist[0] && t_hist[1] && (t_hist[0].width == t_ao_lo.width) &&
				(t_hist[0].height == t_ao_lo.height) && (t_acc_lo.width == t_ao_lo.width) &&
				(t_acc_lo.height == t_ao_lo.height))
			{
				id<MTLTexture> lmv = rmb_gbuf_motion();

				if (lmv && (lmv.width == w) && (lmv.height == h))
				{
					rm_rtt_view_t tv = tview;
					const uint32_t count = rej_count ? 1u : 0u;
					const MTLSize los = MTLSizeMake(t_ao_lo.width, t_ao_lo.height, 1);
					const MTLSize g = MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1);

					/* the view is encoded into the history here, and only here, at the view's divisor */
					tv.reset = rm_rtt_hist_take_at(&thist, &tview, view.div);
					[ce setComputePipelineState:tlo_pipe];
					[ce setBytes:&count length:sizeof(count) atIndex:11];
					slot_counted[slot] = (int)count;
					slot_judged[slot] = (unsigned long)(t_ao_lo.width * t_ao_lo.height);
					[ce setTexture:lmv atIndex:7];
					[ce setTexture:t_hist[hist_cur] atIndex:8];
					[ce setTexture:t_hist[1 - hist_cur] atIndex:9];
					[ce setTexture:t_acc_lo atIndex:10];
					[ce setBytes:&tv length:sizeof(tv) atIndex:9];
					[ce dispatchThreads:los threadsPerThreadgroup:g];
					hist_cur = 1 - hist_cur;

					if (dlo_pipe && dn_allowed)
					{
						const uint32_t dlo[2] = { view.div, RMB_RTAO_DN_LO_RADIUS };

						[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
						[ce setComputePipelineState:dlo_pipe];
						[ce setTexture:t_hist[hist_cur] atIndex:8];
						[ce setBytes:dlo length:sizeof(dlo) atIndex:10];
						[ce dispatchThreads:los threadsPerThreadgroup:g];
					}

					[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
					[ce setTexture:t_acc_lo atIndex:6];
				}
			}

			[ce setComputePipelineState:up_pipe];
		}

		/* TASK417: below scale 1 with the accumulation, the upsample is its kernel's first half (rm_rtao_upsample_temporal) */
		if (!(fused = (view.div > 1) && uptmp_pipe && temporal && mv && (mv.width == w) && (mv.height == h)))
		{
			[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
		}

		/*
		 * RT7 (TASK59 slice 1): the AO accumulated over the views, the light
		 * written again from it. Only while r_rt_temporal is above 0 and the
		 * histories and the motion vectors are at the render size; otherwise
		 * nothing below runs and the frame is the trace's alone.
		 */
		if (temporal)
		{
			if (mv && (mv.width == w) && (mv.height == h))
			{
				rm_rtt_view_t tv = tview;
				/*
				 * TASK246 slice 2: RT7's rejections into the slot's counts (bound at 6 above), under r_rt_stats 2 only;
				 * TASK417: 2 tells the one-pass kernel that the denoiser runs next (rm_rtao_temporal reads all as its count)
				 */
				const uint32_t count = (rej_count ? 1u : 0u) | ((fused && dn_pipe && dn_allowed) ? 2u : 0u);

				/* the view is encoded into the history here, and only here (slice 1b) */
				tv.reset = rm_rtt_hist_take(&thist, &tview);

				if (fused)
				{
					[ce setComputePipelineState:uptmp_pipe];
				}
				else
				{
					[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
					[ce setComputePipelineState:tmp_pipe];
				}

				[ce setBytes:&count length:sizeof(count) atIndex:11];
				slot_counted[slot] = rej_count ? 1 : 0;
				slot_judged[slot] = (unsigned long)(w * h);
				[ce setTexture:t_ao atIndex:4];
				[ce setTexture:mv atIndex:7];
				[ce setTexture:t_hist[hist_cur] atIndex:8];
				[ce setTexture:t_hist[1 - hist_cur] atIndex:9];
				[ce setBytes:&tv length:sizeof(tv) atIndex:9];
				[ce dispatchThreads:MTLSizeMake(w, h, 1)
						threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
				hist_cur = 1 - hist_cur;

				/*
				 * TASK59 slice 2: the 5 x 5 bilateral denoiser of the history just
				 * written (now t_hist[hist_cur]), the light written again from it;
				 * the history itself keeps the accumulation alone.
				 */
				if (dn_pipe && dn_allowed)
				{
					mtl_rtd_view_t dv;

					memset(&dv, 0, sizeof(dv));
					dv.floor_ = view.floor_;
					[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
					[ce setComputePipelineState:dn_pipe];
					[ce setTexture:t_hist[hist_cur] atIndex:8];
					[ce setBytes:&dv length:sizeof(dv) atIndex:10];
					[ce dispatchThreads:MTLSizeMake(w, h, 1)
							threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
				}
			}
		}

		tview_set = 0;
		[ce endEncoding];

		slot_pending[slot] = 1;
		slot_timed[slot] = timed;
		slot_frame[slot] = fno;
		slot_pixels[slot] = (unsigned long)(w * h);
		slot_div[slot] = (view.div > 1) ? view.div : 1u;
		slot_tw[slot] = (view.div > 1) ? (unsigned long)t_ao_lo.width : (unsigned long)w;
		slot_th[slot] = (view.div > 1) ? (unsigned long)t_ao_lo.height : (unsigned long)h;
		slot_w[slot] = (unsigned long)w;
		slot_h[slot] = (unsigned long)h;
		[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
			(void)b;
			atomic_store(&slot_done[slot], fno);
		}];
		rmb_rt_stage_dispatched(&stage, asked);
	}

	traced = 1;
	return t_light;
}

int
rmb_rtao_show(id<MTLRenderCommandEncoder> enc, id<MTLTexture> material)
{
	const int did = traced && t_ao;

	traced = 0;

	if (!ao_open || !enc || !show_pipe || !did || !view.show || !material)
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, show_pipe))
	{
		return 0;
	}

	[enc setFragmentBytes:&view length:sizeof(view) atIndex:0];
	[enc setFragmentTexture:t_ao atIndex:0];
	[enc setFragmentTexture:material atIndex:1];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	return 1;
}

/* ---- TASK179: the effect table's rows (rm_rtfx.c) ---------------------------------- */

/* the AO scales the raster's lightmap term: its light, when it traced, is the one the resolve reads */
void
rmb_rtao_fx_trace(rmb_rtfx_io_t *io)
{
	id<MTLTexture> lt;

	/*
	 * TASK61 slice 2: the render-stage resolve reads the lightmap. Here
	 * io->light is io->lightmap whenever the AO traces (round 2): the one
	 * row before it that replaces the light is RT-primary's direct light
	 * (the models run only under it), which runs only under RT-primary
	 * (rm_rtdir_on), and RT-primary reads r_rt_ao as 0, so the AO is off
	 * there (tests/metal/rm_rtstage_test.c's test_ao_light_unreplaced). No
	 * guard here, so the view's line and the dispatch cannot disagree.
	 */
	lt = rmb_rtao_trace(io->depth, io->normal, io->material, io->lightmap);

	if (lt)
	{
		io->light = lt;
	}
}

/*
 * TASK61 slice 2: the resolve of a view whose AO queries run in it
 * (rm_fragment_resolve_ao_rs, the stock resolve with the lightmap x AO
 * made in the fragment), where the shadows' resolve drew none; 0 when the
 * view's AO is not on the render stage or its scene cannot be bound (the
 * stock resolve then).
 */
int
rmb_rtao_fx_resolve(rmb_rtfx_io_t *io)
{
	const int rs = rs_traced;
	id<MTLRenderCommandEncoder> enc = io->enc;

	rs_traced = 0;

	if (!rs || !ao_open || !enc || !tile || !io->depth || !io->normal ||
		!rmb_rt_bind_scene_fragment(enc, rs_fno, 3, 4, 5, 6))
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, stage.pipe[0]))
	{
		return 1;   /* its float16 variant was not built: no resolve, the frame is not presented */
	}

	[enc setFragmentBytes:io->resolve length:io->resolve_len atIndex:0];
	rmb_rtao_rs_bind(enc, 7);
	[enc setFragmentTexture:io->albedo atIndex:0];
	[enc setFragmentTexture:io->light atIndex:1];
	[enc setFragmentTexture:io->material atIndex:2];
	[enc setFragmentTexture:io->depth atIndex:3];
	[enc setFragmentTexture:io->normal atIndex:4];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	rmb_rtao_rs_joined();
	return 1;
}

void
rmb_rtao_fx_show(rmb_rtfx_io_t *io)
{
	rmb_rtao_show(io->enc, io->material);
}
