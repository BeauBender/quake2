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
static id<MTLTexture> t_light;          /* the light the resolve reads, RGBA16Unorm at the render size */
static id<MTLTexture> t_ao_lo;          /* the traced AO at the reduced size, R8Unorm (TASK157); nil at div 1 */
static id<MTLBuffer> counts;            /* RMB_FRAMES_IN_FLIGHT slots of RMB_RTAO_COUNTS */
static id<MTLCounterSampleBuffer> samples;

/*
 * RT7's accumulation (TASK59 slice 1), made only while r_rt_temporal is
 * above 0: its pipeline, at the first view that accumulates, and the two
 * histories, RGBA32Float at the render size, read and written in turn.
 */
static id<MTLComputePipelineState> tmp_pipe;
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
 * TASK61 slice 2: the render stage (rm_rtao_rs.metal). What the next
 * view takes (rmb_rtao_set_stage, read and cleared by rmb_rtao_trace);
 * the resolve's pipelines with the AO's queries, alone and with the
 * shadows', each made at the first view that asks for it, a failure
 * latched until the pass is closed; and, for the view whose trace chose
 * it, its frame (the scene the resolve binds), until a resolve draws it.
 */
static int stage_want;
static int rs_drew;             /* FIX362: the view's fragments were drawn (rmb_rtao_drew_rs) */
static id<MTLRenderPipelineState> rs_pipe;      /* rm_fragment_resolve_ao_rs */
static id<MTLRenderPipelineState> rs_rts_pipe;  /* rm_fragment_resolve_rts_ao_rs */
static int rs_refused, rs_rts_refused;
static int rs_traced;
static unsigned long rs_fno;

/*
 * TASK61 slice 3 (option E): below r_rt_ao_scale 1, the render stage's
 * pass at the reduced size (rm_rtao_rs.metal's rm_fragment_rtao_lo_rs into
 * t_ao_lo), its pipeline made at the first view that asks for it, a
 * failure latched until the pass is closed.
 */
static id<MTLRenderPipelineState> rs_lo_pipe;
static int rs_lo_refused;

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
	stage_want = rs_traced = 0;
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
		RMB_RTAO_SET(dn_pipe, nil);
		RMB_RTAO_SET(t_hist[0], nil);
		RMB_RTAO_SET(t_hist[1], nil);
		RMB_RTAO_SET(rs_pipe, nil);
		RMB_RTAO_SET(rs_rts_pipe, nil);
		RMB_RTAO_SET(rs_lo_pipe, nil);
	}

	ao_open = 0;
	view_set = traced = 0;
	stage_want = rs_refused = rs_rts_refused = rs_traced = rs_lo_refused = 0;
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
	if (!ao_open || !trace_pipe || !one_pipe || !lo_pipe || !up_pipe || !counts || (w < 1) || (h < 1) || (w > 0xffffffffUL) ||
		(h > 0xffffffffUL) || (div < 1) || (div > MTL_RTAO_DIV_MAX))
	{
		return 0;
	}

	if (!rmb_rtao_prepare_lo(w, h, div))
	{
		return 0;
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
		d.pixelFormat = MTLPixelFormatRGBA16Unorm;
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

/* TASK61 slice 2: a render-stage resolve's pipeline over fn, or nil (said once on stderr; *refused latched) */
static id<MTLRenderPipelineState>
rmb_rtao_rs_make(NSString *fn, int *refused)
{
	id<MTLRenderPipelineState> p = nil;

	if (*refused)
	{
		return nil;
	}

	if (!rmb_device || !rmb_device.supportsRaytracingFromRender || !rmb_library())
	{
		*refused = 1;
		fprintf(stderr, "ref_metal: rt ao: no render-stage resolve (%s): %s; the compute dispatch runs\n", fn.UTF8String,
				!rmb_device ? "no Metal device" : !rmb_library() ? "no shader library" :
				"the device has no supportsRaytracingFromRender");
		return nil;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:fn];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
		p = (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, &e) : nil;

		if (!p)
		{
			*refused = 1;
			fprintf(stderr, "ref_metal: rt ao: no render-stage resolve (%s)%s%s; the compute dispatch runs\n", fn.UTF8String,
					e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
		}
	}

	return p;
}

/* TASK61 slice 2: the AO's resolve pipeline, and with with_rts the one with the shadows', made once; 0 when one cannot be */
static int
rmb_rtao_rs_ready(int with_rts)
{
	if (!rs_pipe)
	{
		RMB_RTAO_SET(rs_pipe, rmb_rtao_rs_make(@"rm_fragment_resolve_ao_rs", &rs_refused));
	}

	if (with_rts && !rs_rts_pipe)
	{
		RMB_RTAO_SET(rs_rts_pipe, rmb_rtao_rs_make(@"rm_fragment_resolve_rts_ao_rs", &rs_rts_refused));
	}

	return rs_pipe && (!with_rts || rs_rts_pipe);
}

/* TASK61 slice 3: the render stage's pass at the reduced size, made once; 0 when it cannot be (latched, said once) */
static int
rmb_rtao_rs_lo_ready(void)
{
	if (rs_lo_pipe)
	{
		return 1;
	}

	if (rs_lo_refused)
	{
		return 0;
	}

	if (!rmb_device || !rmb_device.supportsRaytracingFromRender || !rmb_library() || !up_pipe)
	{
		rs_lo_refused = 1;
		fprintf(stderr, "ref_metal: rt ao: no render-stage pass at the effect size: %s; the compute dispatch runs\n",
				!rmb_device ? "no Metal device" : !rmb_library() ? "no shader library" :
				!up_pipe ? "no upsample pipeline" : "the device has no supportsRaytracingFromRender");
		return 0;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rtao_lo_rs"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatR8Unorm;
		RMB_RTAO_SET(rs_lo_pipe, (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, &e) : nil);

		if (!rs_lo_pipe)
		{
			rs_lo_refused = 1;
			fprintf(stderr, "ref_metal: rt ao: no render-stage pass at the effect size%s%s; the compute dispatch runs\n",
					e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
			return 0;
		}
	}

	return 1;
}

/*
 * TASK61 slice 3: below scale 1 (the view's divisor, set before) the pass
 * at the reduced size's pipeline instead of the resolve's, its own answer
 * when it is not made (RM_RTG_STAGE_READY_PASS); with_rts is then unread:
 * the AO's light is in its texture before any resolve, so none joins it.
 */
int
rmb_rtao_set_stage(int render, int with_rts)
{
	stage_want = rs_drew = 0;

	if (!render)
	{
		return RM_RTG_STAGE_READY_NO;
	}

	if (!ao_open)
	{
		return RM_RTG_STAGE_READY_CLOSED;
	}

	if (view.div > 1)
	{
		if (!rmb_rtao_rs_lo_ready())
		{
			return RM_RTG_STAGE_READY_PASS;
		}
	}
	else
	{
		if (!rmb_rtao_rs_ready(with_rts))
		{
			return RM_RTG_STAGE_READY_NO;
		}
	}

	stage_want = 1;
	return RM_RTG_STAGE_READY_YES;
}

int
rmb_rtao_drew_rs(void)
{
	return rs_drew;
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
	if (!rs_traced || (rs_fno != fno) || !ao_open || !rs_rts_pipe || !enc || !tile)
	{
		return nil;
	}

	rmb_rtao_rs_bind(enc, at);
	rs_traced = 0;
	return rs_rts_pipe;
}

void
rmb_rtao_rs_joined(void)
{
	rs_drew = 1;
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
		s->judged = slot_counted[k] ? slot_pixels[k] : 0;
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

/*
 * TASK61 slice 3 (option E): the view's AO queries in the render stage's
 * pass at the reduced size: the raster ended as the compute path ends it,
 * a full-screen triangle over t_ao_lo (rm_fragment_rtao_lo_rs, the AO
 * rm_rtao_trace_lo writes), then rm_rtao_upsample at the render size as
 * the compute path dispatches it, behind the pass: the AO and the light
 * the resolve reads. The view takes no counts (the slot's are zeroed for
 * the upsample and not read) and no time.
 */
static id<MTLTexture>
rmb_rtao_trace_rs_lo(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> light)
{
	unsigned long fno = 0;
	const NSUInteger w = depth.width, h = depth.height;
	id<MTLCommandBuffer> cmd;
	int slot;

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		id<MTLRenderCommandEncoder> re;
		id<MTLComputeCommandEncoder> ce;

		/* ends the raster: the pass reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return nil;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		memset((uint32_t *)counts.contents + slot * RMB_RTAO_COUNTS, 0, RMB_RTAO_COUNTS * sizeof(uint32_t));
		slot_pending[slot] = 0;
		slot_counted[slot] = 0;

		rp.colorAttachments[0].texture = t_ao_lo;
		rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		re = [cmd renderCommandEncoderWithDescriptor:rp];

		if (!re)
		{
			return nil;
		}

		/* the scene; its transmission and count go to slots 7 and 8, which the pass does not read */
		if (!rmb_fmt_bind(re, rs_lo_pipe) || !rmb_rt_bind_scene_fragment(re, fno, 2, 3, 7, 8))
		{
			[re endEncoding];
			return nil;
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

		/* rm_rtao_upsample, bound as rmb_rtao_trace binds it below scale 1 */
		ce = [cmd computeCommandEncoder];

		if (!ce)
		{
			return nil;
		}

		[ce setComputePipelineState:up_pipe];
		[ce setTexture:depth atIndex:0];
		[ce setTexture:normal atIndex:1];
		[ce setTexture:material atIndex:2];
		[ce setTexture:light atIndex:3];
		[ce setTexture:t_ao atIndex:4];
		[ce setTexture:t_light atIndex:5];
		[ce setTexture:t_ao_lo atIndex:6];
		[ce setBytes:&view length:sizeof(view) atIndex:0];
		[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTAO_COUNTS * sizeof(uint32_t) atIndex:6];
		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
		[ce endEncoding];
	}

	rs_drew = traced = 1;
	return t_light;
}

id<MTLTexture>
rmb_rtao_trace(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> light)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	const NSUInteger w = depth.width, h = depth.height;
	const int rs_want = stage_want; /* TASK61 slice 2: the view asked for the render stage (rm_rtg_stage_ao) */
	int slot, timed;

	traced = 0;
	stage_want = 0;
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
	 * TASK61 slice 2: the render stage, at the render size and without RT7
	 * or its denoiser (rm_rtg_stage_ao asked for it only then; checked
	 * again here), when rmb_rtao_set_stage took it with its pipeline made:
	 * the raster ended as below, no dispatch, and the resolve makes the
	 * light (rmb_rtao_fx_resolve, or the shadows' with rmb_rtao_rs_join)
	 */
	if (rs_want && (view.div <= 1) && !tview_set && rs_pipe)
	{
		if (!rmb_frame_compute(&fno))
		{
			return nil;
		}

		rs_fno = fno;
		rs_traced = 1;
		return nil;
	}

	/* slice 3: below the render size, the render stage's pass at the reduced size, then the stock upsample */
	if (rs_want && (view.div > 1) && !tview_set && rs_lo_pipe)
	{
		return rmb_rtao_trace_rs_lo(depth, normal, material, light);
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
			/*
			 * TASK157: the rays at the reduced size, then their upsample at the
			 * render size, which reads what they wrote: a serial encoder runs
			 * its dispatches in order.
			 */
			[ce setTexture:t_ao_lo atIndex:6];
			[ce dispatchThreads:MTLSizeMake(t_ao_lo.width, t_ao_lo.height, 1)
					threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
			[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
			[ce setComputePipelineState:up_pipe];
		}

		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTAO_GROUP, RMB_RTAO_GROUP, 1)];
		slot_counted[slot] = 0;

		/*
		 * RT7 (TASK59 slice 1): the AO accumulated over the views, the light
		 * written again from it. Only while r_rt_temporal is above 0 and the
		 * histories and the motion vectors are at the render size; otherwise
		 * nothing below runs and the frame is the trace's alone.
		 */
		if (tview_set && tmp_pipe && t_hist[0] && t_hist[1] && (t_hist[0].width == w) && (t_hist[0].height == h))
		{
			id<MTLTexture> mv = rmb_gbuf_motion();

			if (mv && (mv.width == w) && (mv.height == h))
			{
				rm_rtt_view_t tv = tview;
				/* TASK246 slice 2: RT7's rejections into the slot's counts (bound at 6 above), under r_rt_stats 2 only */
				const uint32_t count = rej_count ? 1u : 0u;

				/* the view is encoded into the history here, and only here (slice 1b) */
				tv.reset = rm_rtt_hist_take(&thist, &tview);
				[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
				[ce setComputePipelineState:tmp_pipe];
				[ce setBytes:&count length:sizeof(count) atIndex:11];
				slot_counted[slot] = (int)count;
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

	if (!rs || !ao_open || !rs_pipe || !enc || !tile || !io->depth || !io->normal ||
		!rmb_rt_bind_scene_fragment(enc, rs_fno, 3, 4, 5, 6))
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, rs_pipe))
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
