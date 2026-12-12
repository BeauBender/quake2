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
 * The Metal back end of ref_metal's ray-traced dynamic-light shadows (RT3,
 * TASK55; header/rm_rtshadow.h): the kernel's and the resolve's
 * pipelines, the kernel's output (an RG32Uint at the render size), the
 * dispatch between the G-buffer raster and the resolve on the frame's
 * command buffer (rmb_gbuf_resolve calls rmb_rts_trace and
 * rmb_rts_resolve), and per frame slot the GPU counts and the pass's
 * timestamps, read once the frame completed. Nothing here is made before
 * the effect is first on (rmb_rts_open); every object is counted in the
 * ledger as RM_OBJ_RT.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "header/rm_gbuf.h"
#include "header/rm_rt.h"
#include "header/rm_rtshadow.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtao.h"
#include "common/mtl_rtup_math.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_rtshadow.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

#define RMB_RTS_GROUP 8         /* the kernel's threadgroup side */
#define RMB_RTS_COUNTS 6        /* in range, traced, shadowed, rays, the upsample's fallbacks, RT7's rejected (rm_rtshadow.metal) */

/* rm_rtshadow.metal's rm_rts_lo (TASK126 slice 4): the view's divisor, beside the view, which keeps its 128 bytes */
typedef struct
{
	uint32_t div;
	uint32_t pad[3];
} rmb_rts_lo_t;

_Static_assert(sizeof(rm_rts_light_t) == 32, "a light is rm_rtshadow.metal's 32 bytes");
_Static_assert(sizeof(rm_rts_view_t) == 128, "the view is rm_rtshadow.metal's 128 bytes");
_Static_assert(sizeof(rmb_rts_lo_t) == 16, "the divisor's block is rm_rtshadow.metal's 16 bytes");

static int rts_open;
static id<MTLComputePipelineState> trace_pipe;
static id<MTLRenderPipelineState> resolve_pipe;
static id<MTLTexture> t_out;
static id<MTLTexture> t_term;           /* the term, RGBA16Float at the render size */
static id<MTLBuffer> m_tri, m_vecs;     /* the map's triangle-to-surface table and surfaces' texture axes */
static id<MTLBuffer> m_vert;            /* its vertex-to-surface table (TASK131), nil without one */
static uint32_t m_n[4];                 /* their triangles, surfaces and vertices (rm_rtshadow.metal's rm_rts_mapn) */
static id<MTLBuffer> m_ents;            /* RMB_FRAMES_IN_FLIGHT slots of the entity table (TASK131) */
static float ents[MTL_RTS_GB_ENTS * RM_RTS_ROW_FLOATS];
static int nents;
static id<MTLBuffer> counts;            /* RMB_FRAMES_IN_FLIGHT slots of RMB_RTS_COUNTS */
static id<MTLCounterSampleBuffer> samples;

/* per slot: the frame whose pass completed (set by its handler), the frame whose counts are awaited */
static atomic_ulong slot_done[RMB_FRAMES_IN_FLIGHT];
static int slot_pending[RMB_FRAMES_IN_FLIGHT];
static int slot_timed[RMB_FRAMES_IN_FLIGHT];
static unsigned long slot_frame[RMB_FRAMES_IN_FLIGHT], slot_pixels[RMB_FRAMES_IN_FLIGHT];
static unsigned slot_div[RMB_FRAMES_IN_FLIGHT];                 /* TASK126: the view's divisor */
static unsigned long slot_tw[RMB_FRAMES_IN_FLIGHT], slot_th[RMB_FRAMES_IN_FLIGHT];  /* its traced size */
static unsigned long slot_w[RMB_FRAMES_IN_FLIGHT], slot_h[RMB_FRAMES_IN_FLIGHT];    /* TASK126 slice 6: the drawn size */
static int slot_counted[RMB_FRAMES_IN_FLIGHT];  /* TASK246 slice 2: the view's RT7 rejections were counted (r_rt_stats 2) */
static rm_rts_stats_t done[RMB_FRAMES_IN_FLIGHT];
static int ndone;

/* the view the next G-buffer view traces with, whether this one traced, and its r_rt_shadows_show */
static rm_rts_view_t view;
static rm_rts_light_t lights[MTL_RTS_MAX_LIGHTS];
static int view_set, traced;
static unsigned view_show;

/*
 * RT7's accumulation (TASK59 slice 1b), made only while r_rt_temporal is
 * above 0: rm_rts_temporal's pipeline, at the first view that accumulates,
 * and the two histories at the render size, read and written in turn,
 * each a record (RGBA32Uint: the light set, the distance, the material,
 * the count) and the four visibilities (RGBA16Float).
 */
static id<MTLComputePipelineState> tmp_pipe;
static id<MTLTexture> t_rec[2], t_vis[2];
static int hist_cur;                    /* the history this view reads; the other is written */
static rm_rtt_hist_t thist;             /* the last view encoded into it: a skipped one resets the next */
static int tmp_refused;                 /* the pipeline could not be made: not tried again until the pass is closed */
static unsigned long tmp_bad_w, tmp_bad_h;  /* a render size whose histories could not be made: not tried again */
static rm_rtt_view_t tview;
static int tview_set;

/*
 * TASK126 slice 4: r_rt_shadows_scale below 1. The divisor rmb_rts_prepare
 * was last given; the traced size's packed words (RG32Uint), made by it and
 * released at divisor 1; the three pipelines of rm_rtshadow_lo.metal, made
 * at the first such view, a failure latched until the pass is closed; and
 * the latch of a view whose histories reset for the scale.
 */
static unsigned prep_div = 1;
static id<MTLTexture> t_out_lo;
static id<MTLComputePipelineState> lo_pipe, tlo_pipe, up_pipe;
static int lo_refused;
static int scale_reset;

/*
 * TASK61 slice 1: the render stage (rm_rtshadow_rs.metal). What the next
 * view takes (rmb_rts_set_stage, read and cleared by rmb_rts_trace);
 * the resolve's pipeline with the queries, made at the first view that
 * asks for it, a failure latched until the pass is closed; and, for the view
 * whose trace chose it, its frame and slot (the scene and the entity
 * table's ring slot the resolve binds) and its surface attachment (nil
 * without one).
 */
static int stage_want;
static id<MTLRenderPipelineState> rs_pipe;
static int rs_refused;
static int rs_traced;
static int rs_drew;             /* FIX362: the view's fragments were drawn (rmb_rts_drew_rs) */
static unsigned long rs_fno;
static int rs_slot;
static id<MTLTexture> rs_surface;

/*
 * TASK61 slice 3 (option E): below r_rt_shadows_scale 1, the render
 * stage's pass at the traced size (rm_rtshadow_rs.metal's
 * rm_fragment_rts_lo_rs into t_out_lo), its pipeline made at the first
 * view that asks for it, a failure latched until the pass is closed.
 */
static id<MTLRenderPipelineState> rs_lo_pipe;
static int rs_lo_refused;

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_RTS_SET(slot, obj) \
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
rmb_rts_open(char *err, size_t errlen)
{
	if (rts_open)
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
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rts_trace"];
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
		id<MTLCounterSet> ts = nil;

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_resolve_rts"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

		if (!k || !d.vertexFunction || !d.fragmentFunction)
		{
			snprintf(err, errlen, "the shader library has no rm_rts_trace or rm_fragment_resolve_rts");
			return 0;
		}

		RMB_RTS_SET(trace_pipe, [rmb_device newComputePipelineStateWithFunction:k error:&e]);
		RMB_RTS_SET(resolve_pipe, trace_pipe ? rmb_new_render_pipe(d, &e) : nil);
		RMB_RTS_SET(counts, [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * RMB_RTS_COUNTS * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);
		RMB_RTS_SET(m_ents, [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * sizeof(ents)
				options:MTLResourceStorageModeShared]);

		if (!trace_pipe || !resolve_pipe || !counts || !m_ents)
		{
			snprintf(err, errlen, "cannot build the shadow pipelines%s%s", e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_rts_close();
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
			RMB_RTS_SET(samples, [rmb_device newCounterSampleBufferWithDescriptor:sd error:&e]);
		}
	}

	for (int i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
	{
		atomic_store(&slot_done[i], ~0UL);   /* no frame */
		slot_pending[i] = 0;
	}

	ndone = 0;
	view_set = traced = 0;
	view_show = 0;
	rts_open = 1;
	return 1;
}

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_rts_close(void)
{
	@autoreleasepool
	{
		RMB_RTS_SET(trace_pipe, nil);
		RMB_RTS_SET(resolve_pipe, nil);
		RMB_RTS_SET(t_out, nil);
		RMB_RTS_SET(t_term, nil);
		RMB_RTS_SET(m_tri, nil);
		RMB_RTS_SET(m_vecs, nil);
		RMB_RTS_SET(m_vert, nil);
		RMB_RTS_SET(m_ents, nil);
		RMB_RTS_SET(counts, nil);
		RMB_RTS_SET(samples, nil);
		RMB_RTS_SET(tmp_pipe, nil);
		RMB_RTS_SET(t_rec[0], nil);
		RMB_RTS_SET(t_rec[1], nil);
		RMB_RTS_SET(t_vis[0], nil);
		RMB_RTS_SET(t_vis[1], nil);
		RMB_RTS_SET(t_out_lo, nil);
		RMB_RTS_SET(lo_pipe, nil);
		RMB_RTS_SET(tlo_pipe, nil);
		RMB_RTS_SET(up_pipe, nil);
		RMB_RTS_SET(rs_pipe, nil);
		RMB_RTS_SET(rs_lo_pipe, nil);
		rs_surface = nil;
	}

	stage_want = rs_refused = rs_traced = rs_lo_refused = 0;
	rs_fno = 0;
	rs_slot = 0;
	lo_refused = scale_reset = 0;
	prep_div = 1;
	tview_set = hist_cur = tmp_refused = 0;
	tmp_bad_w = tmp_bad_h = 0;
	rm_rtt_hist_reset(&thist);
	rts_open = 0;
	view_set = traced = 0;
	view_show = 0;
	ndone = 0;
	nents = 0;
	m_n[0] = m_n[1] = m_n[2] = m_n[3] = 0;
}

/*
 * TASK126 slice 4: for divisor div above 1, the traced size's packed
 * words at mtl_rtup_size of the render size w x h, and the three
 * pipelines; 1 when they are there. At divisor 1 the texture is released
 * and nothing else is needed: the stock kernels run.
 */
static int
rmb_rts_prepare_lo(unsigned long w, unsigned long h, unsigned div)
{
	const unsigned long tw = mtl_rtup_size((unsigned)w, div), th = mtl_rtup_size((unsigned)h, div);

	prep_div = (div > 1) ? div : 1;

	if (div <= 1)
	{
		if (t_out_lo)
		{
			RMB_RTS_SET(t_out_lo, nil);
		}

		return 1;
	}

	if (lo_refused)
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!lo_pipe || !tlo_pipe || !up_pipe)
		{
			NSError *e = nil;
			id<MTLFunction> k0 = [rmb_library() newFunctionWithName:@"rm_rts_trace_lo"];
			id<MTLFunction> k1 = [rmb_library() newFunctionWithName:@"rm_rts_temporal_lo"];
			id<MTLFunction> k2 = [rmb_library() newFunctionWithName:@"rm_rts_up"];

			RMB_RTS_SET(lo_pipe, k0 ? [rmb_device newComputePipelineStateWithFunction:k0 error:&e] : nil);
			RMB_RTS_SET(tlo_pipe, k1 ? [rmb_device newComputePipelineStateWithFunction:k1 error:&e] : nil);
			RMB_RTS_SET(up_pipe, k2 ? [rmb_device newComputePipelineStateWithFunction:k2 error:&e] : nil);

			if (!lo_pipe || !tlo_pipe || !up_pipe)
			{
				RMB_RTS_SET(lo_pipe, nil);
				RMB_RTS_SET(tlo_pipe, nil);
				RMB_RTS_SET(up_pipe, nil);
				lo_refused = 1;
				fprintf(stderr, "ref_metal: rt shadows: no pipelines for r_rt_shadows_scale below 1%s%s; "
						"the dynamic lights stay in the lightmaps\n", e ? ": " : "",
						e ? e.localizedDescription.UTF8String : "");
				return 0;
			}
		}

		if (t_out_lo && (t_out_lo.width == tw) && (t_out_lo.height == th))
		{
			return 1;
		}

		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Uint
					width:tw height:th mipmapped:NO];

			/* TASK61 slice 3: and the render stage's pass at this size draws into it */
			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite | MTLTextureUsageRenderTarget;
			RMB_RTS_SET(t_out_lo, [rmb_device newTextureWithDescriptor:d]);

			if (!t_out_lo)
			{
				return 0;
			}

			fprintf(stderr, "ref_metal: rt shadows %lux%lu traced at %lux%lu: %lu bytes allocated\n", w, h, tw, th,
					(unsigned long)t_out_lo.allocatedSize);
		}
	}

	return 1;
}

int
rmb_rts_scale_reset(void)
{
	const int r = scale_reset;

	scale_reset = 0;
	return r;
}

int
rmb_rts_prepare(unsigned long w, unsigned long h, unsigned div)
{
	if (!rts_open || !trace_pipe || !resolve_pipe || !counts || (w < 1) || (h < 1) || (w > 0xffffffffUL) ||
		(h > 0xffffffffUL))
	{
		return 0;
	}

	/* the outputs at the render size, made again when it changes */
	if (t_out && t_term && (t_out.width == w) && (t_out.height == h))
	{
		return rmb_rts_prepare_lo(w, h, div);
	}

	@autoreleasepool
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Uint
				width:w height:h mipmapped:NO];

		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
		RMB_RTS_SET(t_out, [rmb_device newTextureWithDescriptor:d]);
		d.pixelFormat = MTLPixelFormatRGBA16Float;
		RMB_RTS_SET(t_term, [rmb_device newTextureWithDescriptor:d]);

		if (!t_out || !t_term)
		{
			RMB_RTS_SET(t_out, nil);
			RMB_RTS_SET(t_term, nil);
			return 0;
		}

		fprintf(stderr, "ref_metal: rt shadows %lux%lu: %lu bytes allocated\n", w, h,
				(unsigned long)(t_out.allocatedSize + t_term.allocatedSize));
	}

	return rmb_rts_prepare_lo(w, h, div);
}

/* releases the histories: the next made are not a history */
static void
rmb_rts_hist_release(void)
{
	if (t_rec[0] || t_rec[1] || t_vis[0] || t_vis[1])
	{
		RMB_RTS_SET(t_rec[0], nil);
		RMB_RTS_SET(t_rec[1], nil);
		RMB_RTS_SET(t_vis[0], nil);
		RMB_RTS_SET(t_vis[1], nil);
	}

	rm_rtt_hist_reset(&thist);
}

int
rmb_rts_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h)
{
	tview_set = 0;

	/* off: no history is kept */
	if (!t || !(t->alpha > 0.0f) || !rts_open || (w < 1) || (h < 1) || (w > 0xffffffffUL) || (h > 0xffffffffUL))
	{
		rmb_rts_hist_release();
		return 0;
	}

	/* a failure is latched: the pipeline until the pass is closed, the histories for that size */
	if (tmp_refused || ((w == tmp_bad_w) && (h == tmp_bad_h)))
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!tmp_pipe)
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rts_temporal"];

			RMB_RTS_SET(tmp_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!tmp_pipe)
			{
				tmp_refused = 1;
				fprintf(stderr, "ref_metal: rt temporal: no shadow accumulation pipeline\n");
				return 0;
			}
		}

		if (!t_rec[0] || !t_rec[1] || !t_vis[0] || !t_vis[1] || (t_rec[0].width != w) || (t_rec[0].height != h))
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Uint
					width:w height:h mipmapped:NO];

			rmb_rts_hist_release();
			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTS_SET(t_rec[0], [rmb_device newTextureWithDescriptor:d]);
			RMB_RTS_SET(t_rec[1], [rmb_device newTextureWithDescriptor:d]);
			d.pixelFormat = MTLPixelFormatRGBA16Float;
			RMB_RTS_SET(t_vis[0], [rmb_device newTextureWithDescriptor:d]);
			RMB_RTS_SET(t_vis[1], [rmb_device newTextureWithDescriptor:d]);

			if (!t_rec[0] || !t_rec[1] || !t_vis[0] || !t_vis[1])
			{
				rmb_rts_hist_release();
				tmp_bad_w = w;
				tmp_bad_h = h;
				fprintf(stderr, "ref_metal: rt temporal %lux%lu: the shadows' histories cannot be made\n", w, h);
				return 0;
			}

			hist_cur = 0;
			fprintf(stderr, "ref_metal: rt temporal shadows %lux%lu: %lu bytes allocated\n", w, h,
					(unsigned long)(t_rec[0].allocatedSize + t_rec[1].allocatedSize + t_vis[0].allocatedSize +
					t_vis[1].allocatedSize));
		}
	}

	tview = *t;
	tview_set = 1;
	return 1;
}

int
rmb_rts_set_map(const unsigned *tri_surf, unsigned long ntris, const unsigned *vert_surf, unsigned long nverts,
		const float *vecs, unsigned long nsurf)
{
	@autoreleasepool
	{
		RMB_RTS_SET(m_tri, nil);
		RMB_RTS_SET(m_vecs, nil);
		RMB_RTS_SET(m_vert, nil);
		m_n[0] = m_n[1] = m_n[2] = m_n[3] = 0;

		if (!rts_open || !tri_surf || !vecs || !ntris || !nsurf || (ntris > 0xffffffffu) || (nsurf > 0xffffffffu))
		{
			return 0;
		}

		RMB_RTS_SET(m_tri, [rmb_device newBufferWithBytes:tri_surf length:ntris * sizeof(unsigned)
				options:MTLResourceStorageModeShared]);
		RMB_RTS_SET(m_vecs, [rmb_device newBufferWithBytes:vecs length:nsurf * 12 * sizeof(float)
				options:MTLResourceStorageModeShared]);

		if (!m_tri || !m_vecs)
		{
			RMB_RTS_SET(m_tri, nil);
			RMB_RTS_SET(m_vecs, nil);
			return 0;
		}

		m_n[0] = (uint32_t)ntris;
		m_n[1] = (uint32_t)nsurf;

		/* the G-buffer's lookup (TASK131); without its table every pixel takes the eye ray */
		if (vert_surf && nverts && (nverts <= MTL_RTS_GB_VMAX))
		{
			RMB_RTS_SET(m_vert, [rmb_device newBufferWithBytes:vert_surf length:nverts * sizeof(unsigned)
					options:MTLResourceStorageModeShared]);
			m_n[2] = m_vert ? (uint32_t)nverts : 0;
		}
	}

	return 1;
}

void
rmb_rts_set_ents(const float *rows, int n)
{
	nents = 0;

	if (!rows || (n <= 0))
	{
		return;
	}

	if (n > (int)MTL_RTS_GB_ENTS)
	{
		n = (int)MTL_RTS_GB_ENTS;
	}

	memcpy(ents, rows, (size_t)n * RM_RTS_ROW_FLOATS * sizeof(float));
	nents = n;
}

void
rmb_rts_set_view(const rm_rts_view_t *v, const rm_rts_light_t *l, int n)
{
	view_set = 0;
	view_show = (rts_open && v) ? v->show : 0;

	if (!rts_open || !v || !l || (n <= 0))
	{
		return;
	}

	if (n > MTL_RTS_MAX_LIGHTS)
	{
		n = MTL_RTS_MAX_LIGHTS;
	}

	view = *v;
	view.nlights = (unsigned)n;
	memcpy(lights, l, (size_t)n * sizeof(lights[0]));
	view_set = 1;
}

/* TASK61 slice 1: the render stage's resolve pipeline, made once; 0 when it cannot be (latched, said once) */
static int
rmb_rts_rs_ready(void)
{
	if (rs_pipe)
	{
		return 1;
	}

	if (rs_refused)
	{
		return 0;
	}

	if (!rmb_device || !rmb_device.supportsRaytracingFromRender || !rmb_library())
	{
		rs_refused = 1;
		fprintf(stderr, "ref_metal: rt shadows: no render-stage resolve: %s; the compute dispatch runs\n",
				!rmb_device ? "no Metal device" : !rmb_library() ? "no shader library" :
				"the device has no supportsRaytracingFromRender");
		return 0;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_resolve_rts_rs"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
		RMB_RTS_SET(rs_pipe, (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, &e) : nil);

		if (!rs_pipe)
		{
			rs_refused = 1;
			fprintf(stderr, "ref_metal: rt shadows: no render-stage resolve%s%s; the compute dispatch runs\n",
					e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
			return 0;
		}
	}

	return 1;
}

/* TASK61 slice 3: the render stage's pass at the traced size, made once; 0 when it cannot be (latched, said once) */
static int
rmb_rts_rs_lo_ready(void)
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
		fprintf(stderr, "ref_metal: rt shadows: no render-stage pass at the effect size: %s; the compute dispatch runs\n",
				!rmb_device ? "no Metal device" : !rmb_library() ? "no shader library" :
				!up_pipe ? "no upsample pipeline" : "the device has no supportsRaytracingFromRender");
		return 0;
	}

	@autoreleasepool
	{
		NSError *e = nil;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rts_lo_rs"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatRG32Uint;
		RMB_RTS_SET(rs_lo_pipe, (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, &e) : nil);

		if (!rs_lo_pipe)
		{
			rs_lo_refused = 1;
			fprintf(stderr, "ref_metal: rt shadows: no render-stage pass at the effect size%s%s; the compute dispatch runs\n",
					e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
			return 0;
		}
	}

	return 1;
}

/*
 * TASK61 slice 1: what the back end takes, not only what the rule asked:
 * the render stage only with the pass open and its resolve's pipeline
 * made (a refusal said once on stderr, latched); its answer is the
 * view's line (rm_rtg_stage_taken). Slice 2: a closed pass is its own
 * answer (RM_RTG_STAGE_READY_CLOSED), not the pipeline's. Slice 3: below
 * scale 1 (rmb_rts_prepare's divisor, given before) the pass at the
 * traced size's pipeline instead, its own answer when it is not made
 * (RM_RTG_STAGE_READY_PASS).
 */
int
rmb_rts_set_stage(int render)
{
	stage_want = rs_drew = 0;

	if (!render)
	{
		return RM_RTG_STAGE_READY_NO;
	}

	if (!rts_open)
	{
		return RM_RTG_STAGE_READY_CLOSED;
	}

	if (prep_div > 1)
	{
		if (!rmb_rts_rs_lo_ready())
		{
			return RM_RTG_STAGE_READY_PASS;
		}
	}
	else
	{
		if (!rmb_rts_rs_ready())
		{
			return RM_RTG_STAGE_READY_NO;
		}
	}

	stage_want = 1;
	return RM_RTG_STAGE_READY_YES;
}

int
rmb_rts_drew_rs(void)
{
	return rs_drew;
}

/*
 * TASK61 slice 4: a render-stage view's slot, read as the compute path's
 * (rmb_rts_read): the frame whose counts are awaited, whether its two
 * timestamps were taken, and the sizes, as rmb_rts_trace sets them after
 * its dispatch. Its command buffer's handler marks the frame done.
 */
static void
rmb_rts_slot_take(int slot, unsigned long fno, int timed, unsigned long w, unsigned long h, unsigned div,
		unsigned long tw, unsigned long th)
{
	slot_pending[slot] = 1;
	slot_timed[slot] = timed;
	slot_frame[slot] = fno;
	slot_pixels[slot] = w * h;
	slot_div[slot] = div;
	slot_tw[slot] = tw;
	slot_th[slot] = th;
	slot_w[slot] = w;
	slot_h[slot] = h;
	slot_counted[slot] = 0;
}

static void
rmb_rts_slot_done(id<MTLCommandBuffer> cmd, int slot, unsigned long fno)
{
	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		(void)b;
		atomic_store(&slot_done[slot], fno);
	}];
}

/*
 * TASK61 slice 3 (option E): the view's queries in the render stage's pass
 * at the traced size: the raster ended as the compute path ends it, the
 * frame's entity table put in its slot as rmb_rts_trace puts it, a
 * full-screen triangle over t_out_lo (rm_fragment_rts_lo_rs, the packed
 * words rm_rts_trace_lo writes), then rm_rts_up at the render size as
 * the compute path dispatches it, behind the pass: the two outputs the
 * stock resolve reads. Slice 4: the pass and rm_rts_up add their counts to
 * the frame's slot as the kernels do, and where the device samples
 * timestamps the pass's start and the upsample's end bracket the two, as
 * the compute path's encoder brackets its trace and upsample; the slot is
 * then read as the compute path's.
 */
static int
rmb_rts_trace_rs_lo(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> surface)
{
	unsigned long fno = 0;
	const NSUInteger w = depth.width, h = depth.height;
	const rmb_rts_lo_t lov = { prep_div, { 0, 0, 0 } };
	id<MTLCommandBuffer> cmd;
	int slot, timed;

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		MTLComputePassDescriptor *cp = [MTLComputePassDescriptor computePassDescriptor];
		id<MTLRenderCommandEncoder> re;
		id<MTLComputeCommandEncoder> ce;

		/* ends the raster: the pass reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return 0;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		memset((uint32_t *)counts.contents + slot * RMB_RTS_COUNTS, 0, RMB_RTS_COUNTS * sizeof(uint32_t));
		slot_pending[slot] = 0;
		view.gsurf = (surface && (surface.width == w) && (surface.height == h) &&
			(surface.pixelFormat == MTLPixelFormatR32Uint)) ? 1u : 0u;
		view.nents = (unsigned)nents;
		memcpy((unsigned char *)m_ents.contents + (size_t)slot * sizeof(ents), ents,
				(size_t)nents * RM_RTS_ROW_FLOATS * sizeof(float));

		rp.colorAttachments[0].texture = t_out_lo;
		rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
		rp.colorAttachments[0].storeAction = MTLStoreActionStore;
		timed = (samples != nil);

		/* slice 4: the fragment stage's start (rmb_rtsun.m says why) and, below, the upsample's end, in the slot's two samples */
		if (timed)
		{
			rp.sampleBufferAttachments[0].sampleBuffer = samples;
			rp.sampleBufferAttachments[0].startOfVertexSampleIndex = MTLCounterDontSample;
			rp.sampleBufferAttachments[0].endOfVertexSampleIndex = MTLCounterDontSample;
			rp.sampleBufferAttachments[0].startOfFragmentSampleIndex = (NSUInteger)slot * 2;
			rp.sampleBufferAttachments[0].endOfFragmentSampleIndex = MTLCounterDontSample;
			cp.sampleBufferAttachments[0].sampleBuffer = samples;
			cp.sampleBufferAttachments[0].startOfEncoderSampleIndex = MTLCounterDontSample;
			cp.sampleBufferAttachments[0].endOfEncoderSampleIndex = (NSUInteger)slot * 2 + 1;
		}

		re = [cmd renderCommandEncoderWithDescriptor:rp];

		if (!re)
		{
			return 0;
		}

		if (!rmb_fmt_bind(re, rs_lo_pipe) || !rmb_rt_bind_scene_fragment(re, fno, 2, 3, 4, 5))
		{
			[re endEncoding];
			return 0;
		}

		[re setFragmentBytes:&view length:sizeof(view) atIndex:0];
		[re setFragmentBytes:lights length:sizeof(lights) atIndex:1];
		[re setFragmentBuffer:counts offset:(NSUInteger)slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:6];
		[re setFragmentBuffer:(m_tri ? m_tri : counts) offset:0 atIndex:7];
		[re setFragmentBuffer:(m_vecs ? m_vecs : counts) offset:0 atIndex:8];
		[re setFragmentBytes:m_n length:sizeof(m_n) atIndex:9];
		[re setFragmentBuffer:(m_vert ? m_vert : counts) offset:0 atIndex:10];
		[re setFragmentBuffer:m_ents offset:(NSUInteger)slot * sizeof(ents) atIndex:11];
		[re setFragmentBytes:&lov length:sizeof(lov) atIndex:13];
		[re setFragmentTexture:depth atIndex:0];
		[re setFragmentTexture:normal atIndex:1];
		[re setFragmentTexture:material atIndex:2];
		[re setFragmentTexture:(view.gsurf ? surface : material) atIndex:5];
		[re drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		rmb_counts.draws++;
		[re endEncoding];

		/* rm_rts_up, bound as rmb_rts_trace binds it below scale 1 */
		ce = timed ? [cmd computeCommandEncoderWithDescriptor:cp] : [cmd computeCommandEncoder];

		if (!ce)
		{
			return 0;
		}

		[ce setComputePipelineState:up_pipe];

		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 4, 5))
		{
			[ce endEncoding];
			return 0;
		}

		[ce setTexture:depth atIndex:0];
		[ce setTexture:normal atIndex:1];
		[ce setTexture:material atIndex:2];
		[ce setTexture:t_out atIndex:3];
		[ce setTexture:t_term atIndex:4];
		[ce setTexture:(view.gsurf ? surface : material) atIndex:5];
		[ce setTexture:t_out_lo atIndex:11];
		[ce setBytes:&view length:sizeof(view) atIndex:0];
		[ce setBytes:lights length:sizeof(lights) atIndex:1];
		[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:6];
		[ce setBuffer:(m_tri ? m_tri : counts) offset:0 atIndex:7];
		[ce setBuffer:(m_vecs ? m_vecs : counts) offset:0 atIndex:8];
		[ce setBytes:m_n length:sizeof(m_n) atIndex:9];
		[ce setBuffer:(m_vert ? m_vert : counts) offset:0 atIndex:10];
		[ce setBuffer:m_ents offset:(NSUInteger)slot * sizeof(ents) atIndex:11];
		[ce setBytes:&lov length:sizeof(lov) atIndex:13];
		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTS_GROUP, RMB_RTS_GROUP, 1)];
		[ce endEncoding];
		/* slice 4: the slot read as the compute path's below scale 1 */
		rmb_rts_slot_take(slot, fno, timed, (unsigned long)w, (unsigned long)h, prep_div, (unsigned long)t_out_lo.width,
				(unsigned long)t_out_lo.height);
		rmb_rts_slot_done(cmd, slot, fno);
	}

	rs_drew = traced = 1;
	return 1;
}

/*
 * TASK61 slice 1: the view's queries go to the resolve. The raster is
 * ended here as the compute path ends it, and the frame's entity table
 * goes into its slot of the ring as rmb_rts_trace puts it; no dispatch.
 * Slice 4: the slot's counts zeroed as rmb_rts_trace zeroes them, for the
 * resolve's fragments to add to; the resolve takes the slot when it
 * draws, and the handler of the command buffer holding that draw marks it
 * done (rmb_rts_resolve_rs, round 2).
 */
static int
rmb_rts_trace_rs(NSUInteger w, NSUInteger h, id<MTLTexture> surface)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd = rmb_frame_compute(&fno);

	if (!cmd)
	{
		return 0;
	}

	rs_fno = fno;
	rs_slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
	memset((uint32_t *)counts.contents + rs_slot * RMB_RTS_COUNTS, 0, RMB_RTS_COUNTS * sizeof(uint32_t));
	slot_pending[rs_slot] = 0;
	view.gsurf = (surface && (surface.width == w) && (surface.height == h) &&
		(surface.pixelFormat == MTLPixelFormatR32Uint)) ? 1u : 0u;
	view.nents = (unsigned)nents;
	memcpy((unsigned char *)m_ents.contents + (size_t)rs_slot * sizeof(ents), ents,
			(size_t)nents * RM_RTS_ROW_FLOATS * sizeof(float));
	rs_surface = view.gsurf ? surface : nil;
	rs_traced = 1;
	return 1;
}

/* TASK61 slice 1: rm_fragment_resolve_rts_rs with its bindings; 0 when the frame has no scene (the stock resolve then) */
static int
rmb_rts_resolve_rs(id<MTLRenderCommandEncoder> enc, const void *resolve, size_t resolve_len, id<MTLTexture> albedo,
		id<MTLTexture> light, id<MTLTexture> material, id<MTLTexture> depth, id<MTLTexture> normal)
{
	id<MTLTexture> surface = rs_surface;
	int ao = 0;

	rs_surface = nil;

	if (!rs_pipe || !enc || !depth || !normal || !rmb_rt_bind_scene_fragment(enc, rs_fno, 3, 4, 5, 6))
	{
		return 0;
	}

	/*
	 * TASK61 slice 2: with the AO on the render stage too, one resolve
	 * draws both (rm_rtao_rs.metal's rm_fragment_resolve_rts_ao_rs, the
	 * AO's view, tile and materials bound by the AO at 12 to 15)
	 */
	{
		id<MTLRenderPipelineState> ao_pipe = rmb_rtao_rs_join(enc, 12, rs_fno);

		if (!rmb_fmt_bind(enc, ao_pipe ? ao_pipe : rs_pipe))
		{
			return 1;   /* its float16 variant was not built: no resolve, the frame is not presented */
		}

		ao = (ao_pipe != nil);
	}

	[enc setFragmentBytes:resolve length:resolve_len atIndex:0];
	[enc setFragmentBytes:&view length:sizeof(view) atIndex:1];
	[enc setFragmentBytes:lights length:sizeof(lights) atIndex:2];
	[enc setFragmentBuffer:(m_tri ? m_tri : counts) offset:0 atIndex:7];
	[enc setFragmentBuffer:(m_vecs ? m_vecs : counts) offset:0 atIndex:8];
	[enc setFragmentBytes:m_n length:sizeof(m_n) atIndex:9];
	[enc setFragmentBuffer:(m_vert ? m_vert : counts) offset:0 atIndex:10];
	[enc setFragmentBuffer:m_ents offset:(NSUInteger)rs_slot * sizeof(ents) atIndex:11];
	[enc setFragmentBuffer:counts offset:(NSUInteger)rs_slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:16];
	[enc setFragmentTexture:albedo atIndex:0];
	[enc setFragmentTexture:light atIndex:1];
	[enc setFragmentTexture:material atIndex:2];
	[enc setFragmentTexture:depth atIndex:3];
	[enc setFragmentTexture:normal atIndex:4];
	[enc setFragmentTexture:(surface ? surface : material) atIndex:5];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	rs_drew = 1;

	if (ao)
	{
		rmb_rtao_rs_joined();
	}

	/*
	 * slice 4: the counts the fragments add, read as the compute path's; no
	 * time: the resolve's encoder is the G-buffer back end's and draws the
	 * stock product too, so a stage-boundary sample cannot bracket the queries.
	 * Round 2 (review N1): the frame's handler goes on the command buffer
	 * that holds this draw, whose fragments make the adds, not on the one
	 * the trace took at the raster's end (rmb_frame_cut may change it).
	 */
	{
		id<MTLCommandBuffer> rcmd = rmb_frame_cmd();

		if (rcmd)
		{
			rmb_rts_slot_take(rs_slot, rs_fno, 0, (unsigned long)depth.width, (unsigned long)depth.height, 1u,
					(unsigned long)depth.width, (unsigned long)depth.height);
			rmb_rts_slot_done(rcmd, rs_slot, rs_fno);
		}
	}
	return 1;
}

/* the counts and times of the slots whose frames completed since the last read */
static void
rmb_rts_read(void)
{
	int k;

	for (k = 0; k < RMB_FRAMES_IN_FLIGHT; k++)
	{
		const uint32_t *c;
		rm_rts_stats_t *s;

		if (!slot_pending[k] || (atomic_load(&slot_done[k]) != slot_frame[k]))
		{
			continue;
		}

		slot_pending[k] = 0;

		if (ndone >= RMB_FRAMES_IN_FLIGHT)
		{
			continue;
		}

		c = (const uint32_t *)counts.contents + k * RMB_RTS_COUNTS;
		s = &done[ndone++];
		memset(s, 0, sizeof(*s));
		s->frame = slot_frame[k];
		s->pixels = slot_pixels[k];
		s->inrange = c[0];
		s->traced = c[1];
		s->shadowed = c[2];
		s->rays = c[3];
		s->fallbacks = c[4];
		s->counted = slot_counted[k];
		s->rejected = slot_counted[k] ? c[5] : 0;
		s->judged = slot_counted[k] ? slot_tw[k] * slot_th[k] : 0;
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
rmb_rts_stats(rm_rts_stats_t *s, int cap)
{
	int i, n;

	if (!rts_open)
	{
		return 0;
	}

	rmb_rts_read();
	n = (ndone < cap) ? ndone : cap;

	for (i = 0; i < n; i++)
	{
		s[i] = done[i];
	}

	ndone = 0;
	return n;
}

int
rmb_rts_trace(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> surface)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	const NSUInteger w = depth.width, h = depth.height;
	const int acc_set = tview_set;  /* RT7: this view accumulates, when everything it needs is at this size */
	const int rs_want = stage_want; /* TASK61: the view asked for the render stage (rm_rtg_stage) */
	int slot, timed, acc, lo, count = 0;

	traced = 0;
	tview_set = 0;
	stage_want = 0;
	rs_traced = 0;
	rs_surface = nil;

	if (!rts_open || !view_set || !depth || !normal || !material)
	{
		return 0;
	}

	view_set = 0;
	rmb_rts_read();

	/* the outputs, made by rmb_rts_prepare before the raster at this size */
	if (!t_out || !t_term || (t_out.width != w) || (t_out.height != h))
	{
		return 0;
	}

	/* TASK126: below the render size, the traced size's texture and pipelines made by rmb_rts_prepare at this size */
	lo = (prep_div > 1);

	if (lo && (!lo_pipe || !tlo_pipe || !up_pipe || !t_out_lo ||
		(t_out_lo.width != mtl_rtup_size((unsigned)w, prep_div)) || (t_out_lo.height != mtl_rtup_size((unsigned)h, prep_div))))
	{
		return 0;
	}

	/*
	 * TASK61 slice 1: the render stage, at the render size and without RT7
	 * (slice 4: the scene gives no RT7 view on it, rm_rtg_stage_hist; checked again here), when
	 * rmb_rts_set_stage took it with its pipeline made; otherwise the
	 * compute dispatch below.
	 */
	if (rs_want && !lo && !acc_set && rmb_rts_rs_ready())
	{
		return rmb_rts_trace_rs(w, h, surface);
	}

	/* slice 3: below the render size, the render stage's pass at the traced size, then the stock upsample */
	if (rs_want && lo && !acc_set && rs_lo_pipe)
	{
		return rmb_rts_trace_rs_lo(depth, normal, material, surface);
	}

	@autoreleasepool
	{
		/* ends the raster: the kernel reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return 0;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		timed = (samples != nil);

		/*
		 * The frame that used this slot before has completed on the GPU (the
		 * frame semaphore), though its handler may not have run yet: its
		 * counts are dropped, and its handler, naming its own frame, does not
		 * mark this one done.
		 */
		memset((uint32_t *)counts.contents + slot * RMB_RTS_COUNTS, 0, RMB_RTS_COUNTS * sizeof(uint32_t));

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
			return 0;
		}

		/*
		 * RT7 (TASK59 slice 1b): rm_rts_temporal in rm_rts_trace's place, only
		 * while r_rt_temporal is above 0 and the histories and the motion
		 * vectors are at the render size; otherwise the stock trace alone.
		 * TASK126: below the render size the histories are at the traced size
		 * (the motion vectors stay at the render size), and rm_rts_temporal_lo
		 * stands in rm_rts_trace_lo's place.
		 */
		{
			id<MTLTexture> mv = acc_set ? rmb_gbuf_motion() : nil;
			const NSUInteger aw = lo ? t_out_lo.width : w, ah = lo ? t_out_lo.height : h;

			acc = acc_set && tmp_pipe && t_rec[0] && t_rec[1] && t_vis[0] && t_vis[1] && (t_rec[0].width == aw) &&
				(t_rec[0].height == ah) && mv && (mv.width == w) && (mv.height == h);

			if (acc)
			{
				[ce setTexture:mv atIndex:6];
			}
		}

		if (lo)
		{
			[ce setComputePipelineState:(acc ? tlo_pipe : lo_pipe)];
		}
		else
		{
			[ce setComputePipelineState:(acc ? tmp_pipe : trace_pipe)];
		}

		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 4, 5))
		{
			[ce endEncoding];
			return 0;
		}

		/*
		 * TASK131: the surface attachment at the same size, and the frame's
		 * entity table in this slot of the ring (the frame that used the slot
		 * before has completed, as for the counts). Without the attachment
		 * the material stands in for it, of the same type, unread (gsurf 0).
		 */
		view.gsurf = (surface && (surface.width == w) && (surface.height == h) &&
			(surface.pixelFormat == MTLPixelFormatR32Uint)) ? 1u : 0u;
		view.nents = (unsigned)nents;
		memcpy((unsigned char *)m_ents.contents + (size_t)slot * sizeof(ents), ents,
				(size_t)nents * RM_RTS_ROW_FLOATS * sizeof(float));

		[ce setTexture:depth atIndex:0];
		[ce setTexture:normal atIndex:1];
		[ce setTexture:material atIndex:2];
		[ce setTexture:t_out atIndex:3];
		[ce setTexture:t_term atIndex:4];
		[ce setTexture:(view.gsurf ? surface : material) atIndex:5];
		[ce setBytes:&view length:sizeof(view) atIndex:0];
		[ce setBytes:lights length:sizeof(lights) atIndex:1];
		[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:6];

		/* the map's tables; without them (0 surfaces) the kernel takes the base axes and reads neither */
		[ce setBuffer:(m_tri ? m_tri : counts) offset:0 atIndex:7];
		[ce setBuffer:(m_vecs ? m_vecs : counts) offset:0 atIndex:8];
		[ce setBytes:m_n length:sizeof(m_n) atIndex:9];
		[ce setBuffer:(m_vert ? m_vert : counts) offset:0 atIndex:10];
		[ce setBuffer:m_ents offset:(NSUInteger)slot * sizeof(ents) atIndex:11];

		if (acc)
		{
			rm_rtt_view_t tv = tview;

			/*
			 * The view is encoded into the history here, and only here: below
			 * the render size at its divisor (TASK126), so that a change of
			 * r_rt_shadows_scale either way resets the histories for it.
			 */
			if (lo)
			{
				tv.reset = rm_rtt_hist_take_at(&thist, &tview, prep_div);
			}
			else
			{
				tv.reset = rm_rtt_hist_take(&thist, &tview);
			}

			scale_reset |= (tv.reset & RM_RTT_RESET_SCALE) != 0;

			/* TASK246 slice 2: RT7's rejections into the slot's counts (bound at 6), under r_rt_stats 2 only */
			{
				const uint32_t on = rmb_rtt_count_on() ? 1u : 0u;

				[ce setBytes:&on length:sizeof(on) atIndex:14];
				count = (int)on;
			}

			[ce setTexture:t_rec[hist_cur] atIndex:7];
			[ce setTexture:t_vis[hist_cur] atIndex:8];
			[ce setTexture:t_rec[1 - hist_cur] atIndex:9];
			[ce setTexture:t_vis[1 - hist_cur] atIndex:10];
			[ce setBytes:&tv length:sizeof(tv) atIndex:12];
		}

		if (lo)
		{
			/*
			 * TASK126: the rays (with RT7 fused, when the view accumulates) at
			 * the traced size, then rm_rts_up at the render size, which reads
			 * the packed words they wrote and writes the two outputs the
			 * resolve reads: a serial encoder runs its dispatches in order,
			 * the second behind a barrier.
			 */
			const rmb_rts_lo_t lov = { prep_div, { 0, 0, 0 } };
			const MTLSize g = MTLSizeMake(RMB_RTS_GROUP, RMB_RTS_GROUP, 1);

			[ce setTexture:t_out_lo atIndex:11];
			[ce setBytes:&lov length:sizeof(lov) atIndex:13];
			[ce dispatchThreads:MTLSizeMake(t_out_lo.width, t_out_lo.height, 1) threadsPerThreadgroup:g];
			[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
			[ce setComputePipelineState:up_pipe];
			[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:g];
		}
		else
		{
			[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTS_GROUP, RMB_RTS_GROUP, 1)];
		}

		[ce endEncoding];

		if (acc)
		{
			hist_cur = 1 - hist_cur;
		}

		slot_pending[slot] = 1;
		slot_timed[slot] = timed;
		slot_frame[slot] = fno;
		slot_pixels[slot] = (unsigned long)(w * h);
		slot_div[slot] = lo ? prep_div : 1u;
		slot_tw[slot] = lo ? (unsigned long)t_out_lo.width : (unsigned long)w;
		slot_th[slot] = lo ? (unsigned long)t_out_lo.height : (unsigned long)h;
		slot_w[slot] = (unsigned long)w;
		slot_h[slot] = (unsigned long)h;
		slot_counted[slot] = count;
		[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
			(void)b;
			atomic_store(&slot_done[slot], fno);
		}];
	}

	traced = 1;
	return 1;
}

int
rmb_rts_resolve(id<MTLRenderCommandEncoder> enc, const void *resolve, size_t resolve_len,
		id<MTLTexture> albedo, id<MTLTexture> light, id<MTLTexture> material, id<MTLTexture> depth,
		id<MTLTexture> normal)
{
	const int did = traced && t_out && t_term;
	const int rs = rs_traced;
	const unsigned show = view_show;
	rm_rts_view_t none;

	traced = 0;
	rs_traced = 0;
	view_show = 0;

	/* TASK61 slice 1: the view's queries run here, in the resolve (rm_rtshadow_rs.metal) */
	if (rs)
	{
		return rts_open && rmb_rts_resolve_rs(enc, resolve, resolve_len, albedo, light, material, depth, normal);
	}

	/* nothing traced and no development view asked for: the stock resolve */
	if (!rts_open || !enc || !resolve_pipe || (!did && !show))
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, resolve_pipe))
	{
		return 1;   /* its float16 variant was not built: no resolve, the frame is not presented */
	}

	[enc setFragmentBytes:resolve length:resolve_len atIndex:0];
	[enc setFragmentTexture:albedo atIndex:0];
	[enc setFragmentTexture:light atIndex:1];
	[enc setFragmentTexture:material atIndex:2];

	if (did)
	{
		[enc setFragmentBytes:&view length:sizeof(view) atIndex:1];
		[enc setFragmentTexture:t_out atIndex:5];
		[enc setFragmentTexture:t_term atIndex:6];
	}
	else
	{
		/*
		 * r_rt_shadows_show on a view that traced nothing (no light, or the
		 * view could not be inverted): its view with no light, so no pixel
		 * is in range (the shader reads no slot then); the material and the
		 * light stand in for the two outputs, of the same types, unread.
		 */
		memset(&none, 0, sizeof(none));
		none.show = show;
		[enc setFragmentBytes:&none length:sizeof(none) atIndex:1];
		[enc setFragmentTexture:material atIndex:5];
		[enc setFragmentTexture:light atIndex:6];
	}

	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	return 1;
}

/* ---- TASK179: the effect table's rows (rm_rtfx.c) ---------------------------------- */

void
rmb_rts_fx_trace(rmb_rtfx_io_t *io)
{
	rmb_rts_trace(io->depth, io->normal, io->material, io->surf ? io->surface : nil);
}

int
rmb_rts_fx_resolve(rmb_rtfx_io_t *io)
{
	return rmb_rts_resolve(io->enc, io->resolve, io->resolve_len, io->albedo, io->light, io->material, io->depth,
			io->normal);
}
