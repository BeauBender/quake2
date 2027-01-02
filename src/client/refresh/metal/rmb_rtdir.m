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
 * The Metal back end of RT-primary's direct light (TASK188, PM6 slices 1 to 3;
 * header/rm_rtdir.h): the kernel's pipeline and the development view's,
 * the map's lights in a buffer, the outputs at the render size (the
 * visibility, RGBA8Unorm, and the light the resolve reads, rm_hdr_light_format's),
 * the dispatch on the frame's command buffer first among the effects'
 * kernels (rmb_gbuf_resolve's trace walk), the frame's counts and the
 * pass's GPU time, read once the frame completed, in the sun's shape
 * (rmb_rtsun.m). The exposure is the view's: r_rt_direct_exposure's or the
 * map's fit at its load (rm_rtdirscene.c, slice 3c). TASK189 adds the sky
 * ray's blue-noise tile (rm_rtao_bluenoise, made again for this pass) and
 * the sky's and the sun's counts. TASK190 slice 1 (PM8) adds the light's
 * temporal accumulation, rm_rtp_temporal (rm_rtptemporal.metal), after the
 * trace in an encoder of its own with its own GPU time, its histories made
 * only while r_rt_temporal is above 0; slice 2 adds its 5 x 5 filter,
 * rm_rtp_denoise (rm_rtpdenoise.metal), in the same encoder. Every object is counted in the
 * ledger as RM_OBJ_RT.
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
#include "header/rm_rtdir.h"
#include "header/rm_rtao.h"
#include "header/rm_rthit.h"   /* TASK442: rmb_rt_bind_hits */
#include "header/rm_gloss.h"
#include "header/rm_caustic.h"
#include "header/rm_metalfx.h"   /* TASK450: rmb_fx_set_glass */
#include "header/rmb_internal.h"
#include "header/rm_burst.h"     /* TASK459: rm_burst_list_t */

#if !__has_feature(objc_arc)
#error "rmb_rtdir.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

#define RMB_RTDIR_GROUP 8       /* the kernel's threadgroup side */
/*
 * world, in range, rays, lit (their low words), the fit's lightmap and raw sums and samples, the three high words,
 * capped; TASK189's sky rays, sky hits, sun rays and sun hits; slice 2's bounce rays and shaded hits; TASK246 slice 2's
 * world pixels whose history rm_rtp_temporal rejected (r_rt_stats 2 only, rm_rtptemporal.metal)
 */
#define RMB_RTDIR_COUNTS 18
#define RMB_RTDIR_C_REJECTED 17

_Static_assert(sizeof(rm_rtdir_view_t) == 192, "the view is rm_rtdir.metal's 192 bytes");
/* rm_rtptemporal.metal's rm_rtp_dirview is the view's start, with these offsets asserted there (TASK288) */
_Static_assert(offsetof(rm_rtdir_view_t, inv) == 0, "rm_rtp_dirview's inv");
_Static_assert(offsetof(rm_rtdir_view_t, vp) == 64, "rm_rtp_dirview's vp");
_Static_assert(offsetof(rm_rtdir_view_t, eye) == 80, "rm_rtp_dirview's eye");
_Static_assert(sizeof(rm_rtdir_light_t) == 48, "a light is rm_rtdir.metal's 48 bytes");
_Static_assert(sizeof(rm_rtdir_dlight_t) == 48, "a dynamic light is rm_rtdir.metal's 48 bytes");
/* the frame's dynamic lights go by setBytes, inside its 4 KB */
_Static_assert(MTL_RTDIR_MAX_DLIGHTS * sizeof(rm_rtdir_dlight_t) <= 4096, "the dynamic lights fit in setBytes");

static int dir_open;
static id<MTLComputePipelineState> trace_pipe;
static id<MTLComputePipelineState> detail_pipe;  /* TASK432: rm_rtdir_trace_detail, made at the first view that r_detail tilts */
static int detail_refused;
static id<MTLRenderPipelineState> show_pipe;
static id<MTLTexture> t_vis;            /* the visibility, RGBA8Unorm at the render size */
static id<MTLTexture> t_light;          /* the light the resolve reads, rm_hdr_light_format's at the render size */
static id<MTLBuffer> lights;            /* the map's lights, at least one record long */
static unsigned long nlights;
static unsigned long nroom;             /* TASK455: the first of them that are the room's own (rmb_rtdir_set_room) */
static float glass_part[2];             /* TASK450: how much a monitor's glass mirrors and how bright the room is shown (rmb_rtdir_set_glass); 0: nothing */
static id<MTLComputePipelineState> glass_pipe;   /* rm_rtdir_glass_trace, made at the first view whose glass mirrors */
static int glass_refused;
static id<MTLComputePipelineState> relit_pipe;   /* TASK459: rm_rtdir_relight, made at the first frame with a mirrored model */
static id<MTLBuffer> relit_buf;                  /* its table, one for each frame in flight */
static int relit_refused;
static id<MTLBuffer> grid;              /* TASK414: the lights by world cell (rm_rtdir_grid_build), made with them */
static id<MTLBuffer> counts;            /* RMB_FRAMES_IN_FLIGHT slots of RMB_RTDIR_COUNTS */
static id<MTLBuffer> selftab;           /* the map's per-triangle own light (TASK188 slice 3b), at least one word long */
static id<MTLBuffer> tile;              /* TASK189: the sky ray's blue-noise ranks, MTL_RTAO_TILE_N ushorts */
static unsigned long nself;
static id<MTLBuffer> brec;              /* slice 2: the map's per-triangle bounce records, at least one word long */
static unsigned long nbrec;
static int brec_lmtex;                  /* the world's lightmap array the bounce reads, 0 for none */
static id<MTLBuffer> gloss_map;         /* TASK430: the map's table of r_rt_gloss (rm_gloss_map), nil without one */
static unsigned gloss_ntris, gloss_nspots;
static id<MTLTexture> white_arr;        /* a 1 x 1 x 1 array bound when the world has no lightmap array */
static rm_rtdir_dlight_t dlights[MTL_RTDIR_MAX_DLIGHTS];   /* the frame's dynamic lights, all of them bound */
static unsigned ndlights;
static id<MTLCounterSampleBuffer> samples;

/* per slot: the frame whose pass completed (set by its handler), the frame whose counts are awaited */
static atomic_ulong slot_done[RMB_FRAMES_IN_FLIGHT];
static int slot_pending[RMB_FRAMES_IN_FLIGHT];
static int slot_timed[RMB_FRAMES_IN_FLIGHT];
static unsigned long slot_frame[RMB_FRAMES_IN_FLIGHT], slot_pixels[RMB_FRAMES_IN_FLIGHT];
static float slot_exposure[RMB_FRAMES_IN_FLIGHT];
static rm_rtdir_stats_t done[RMB_FRAMES_IN_FLIGHT];
static int ndone;

/* the view and styles the next G-buffer view traces with, and whether this one traced */
static rm_rtdir_view_t view;
static float styles[3 * RM_RTL_STYLES];
static int view_set, traced;
static int lent;                        /* TASK426: the view is there for the air alone and is not traced */

/*
 * TASK190 slice 1 (PM8): the accumulation of the light, made only while
 * r_rt_temporal is above 0 (rmb_rtdir_temporal): rm_rtp_temporal's
 * pipeline and timestamps, at the first view that accumulates, and at
 * the render size the two histories of the light with its count
 * (RGBA16Float) and of the key (the distance's bits and the material id,
 * RG32Uint), read and written in turn, and the light the resolve reads
 * (t_light's format).
 */
static id<MTLComputePipelineState> tmp_pipe;
static id<MTLComputePipelineState> dn_pipe;  /* slice 2: the 5 x 5 filter (rm_rtp_denoise), made with the accumulation */
static int dn_refused;                  /* its pipeline could not be made: the light is accumulated alone */
static id<MTLCounterSampleBuffer> tsamples;
static id<MTLTexture> t_hist[2];
static id<MTLTexture> t_key[2];
static id<MTLTexture> t_acc;
static int hist_cur;                    /* the history this view reads; the other is written */
static rm_rtt_hist_t thist;             /* the last view encoded into it: a skipped one resets the next */
static int tmp_refused;                 /* the pipeline could not be made: not tried again until the pass is closed */
static unsigned long tmp_bad_w, tmp_bad_h;  /* a render size whose histories could not be made: not tried again */
static rm_rtt_view_t tview;
static rm_rtt_view_t tbound;            /* TASK191 slice 4: the view as the last accumulation bound it, for the model pass */
static int tview_set;
static int acc_view;                    /* this view's light was accumulated into t_acc: the development view shows it */
static unsigned tshow;                  /* the r_rt_direct_show of the last view accumulated */
static int thead;                       /* TASK433: whether that view's light was traced with the head room */
static unsigned long slot_acc[RMB_FRAMES_IN_FLIGHT];   /* per slot: the frame that accumulated in it */
static int slot_ttimed[RMB_FRAMES_IN_FLIGHT];
static unsigned long slot_counted[RMB_FRAMES_IN_FLIGHT];   /* TASK246 slice 2: the frame whose RT7 rejections were counted */

/*
 * TASK433: the live returned light (rmb_rtdir_set_live), its pipeline made
 * at the first view that asks for it, and the trace's light with it, at
 * t_light's size and format.
 */
static id<MTLComputePipelineState> live_pipe, live_add_pipe;
static id<MTLTexture> t_live, t_returned;   /* the light with the returned light in it, and that alone */
static int live_refused;
static mtl_rtlive_t live;
static int live_set;                    /* this view asks for it */
static float live_bounce;               /* the view's own bounce scale, which the models' pass still takes */
static int live_view;                   /* this view's light is in t_live */

/* TASK433: rm_rtexp_tone's pipeline, its output (RGBA16Float, above 1), and this view's contrast, 0 for no such pass */
static id<MTLComputePipelineState> tone_pipe;
static id<MTLTexture> t_tone;
static int tone_refused;
static float tone_contrast;
/* TASK433: rmb_rtdir_set_plain's, and the air's light of the last frame for the meter (rmb_rtdir_set_air) */
static int plain_set;
static float plain_exposure, plain_sun[3], plain_bright;
static id<MTLTexture> air_light;
static float air_strength;
static int toned;                       /* this view's light is in t_tone */
static id<MTLTexture> shown;           /* TASK440: the light the resolve reads, with the ripples under water where it has some: one of the textures above or rmb_rtcaustic.m's, held so that a new size cannot free it under rmb_rtdir_frame */

/*
 * TASK433: the mean log light of the view (rmb_rtdir_meter), made at the
 * first view that asks for it: two words a slot, the sum and the pixels.
 */
static id<MTLComputePipelineState> meter_pipe;
static id<MTLBuffer> meter_sums;
static int meter_refused;
static float meter_k;                   /* this view's brightness, 0 when it is not measured */
static unsigned long slot_metered[RMB_FRAMES_IN_FLIGHT];   /* per slot: the frame measured in it, read once; 0 none */

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_RTDIR_SET(slot, obj) \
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
rmb_rtdir_open(char *err, size_t errlen)
{
	if (dir_open)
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
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtdir_trace"];
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
		id<MTLCounterSet> ts = nil;

		d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_fullscreen"];
		d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_rtdir_show"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

		if (!k || !d.vertexFunction || !d.fragmentFunction)
		{
			snprintf(err, errlen, "the shader library has no rm_rtdir_trace or rm_fragment_rtdir_show");
			return 0;
		}

		RMB_RTDIR_SET(trace_pipe, [rmb_device newComputePipelineStateWithFunction:k error:&e]);
		RMB_RTDIR_SET(show_pipe, trace_pipe ? rmb_new_render_pipe(d, &e) : nil);
		RMB_RTDIR_SET(counts, [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * RMB_RTDIR_COUNTS * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);

		/* TASK189: the sky ray's tile, made in code as the AO's (rm_rtao_bluenoise) */
		{
			unsigned short *ranks = malloc(MTL_RTAO_TILE_N * sizeof(*ranks));

			if (ranks && rm_rtao_bluenoise(ranks))
			{
				RMB_RTDIR_SET(tile, [rmb_device newBufferWithBytes:ranks length:MTL_RTAO_TILE_N * sizeof(*ranks)
						options:MTLResourceStorageModeShared]);
			}

			free(ranks);
		}

		/* slice 2: bound at the bounce's lightmap index when the world has none (the kernel then reads none: view.nbrec 0) */
		{
			MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
					width:1 height:1 mipmapped:NO];

			td.textureType = MTLTextureType2DArray;
			td.arrayLength = 1;
			td.usage = MTLTextureUsageShaderRead;
			RMB_RTDIR_SET(white_arr, [rmb_device newTextureWithDescriptor:td]);
		}

		if (trace_pipe && show_pipe && counts && (!tile || !white_arr))
		{
			snprintf(err, errlen, "cannot make the sky ray's blue-noise tile or the bounce's empty lightmap");
			rmb_rtdir_close();
			return 0;
		}

		if (!trace_pipe || !show_pipe || !counts || !tile || !white_arr)
		{
			snprintf(err, errlen, "cannot build the direct light's pipelines%s%s", e ? ": " : "",
					e ? e.localizedDescription.UTF8String : "");
			rmb_rtdir_close();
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
			RMB_RTDIR_SET(samples, [rmb_device newCounterSampleBufferWithDescriptor:sd error:&e]);
		}
	}

	for (int i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
	{
		atomic_store(&slot_done[i], ~0UL);   /* no frame */
		slot_pending[i] = 0;
		slot_frame[i] = 0;
		slot_acc[i] = ~0UL;
	}

	ndone = 0;
	nlights = 0;
	nself = 0;
	nbrec = 0;
	brec_lmtex = 0;
	ndlights = 0;
	view_set = traced = 0;
	dir_open = 1;
	return 1;
}

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_rtdir_close(void)
{
	@autoreleasepool
	{
		RMB_RTDIR_SET(trace_pipe, nil);
		RMB_RTDIR_SET(detail_pipe, nil);
		RMB_RTDIR_SET(glass_pipe, nil);
		RMB_RTDIR_SET(relit_pipe, nil);
		RMB_RTDIR_SET(relit_buf, nil);
		RMB_RTDIR_SET(show_pipe, nil);
		RMB_RTDIR_SET(t_vis, nil);
		RMB_RTDIR_SET(t_light, nil);
		RMB_RTDIR_SET(lights, nil);
		RMB_RTDIR_SET(grid, nil);
		RMB_RTDIR_SET(selftab, nil);
		RMB_RTDIR_SET(brec, nil);
		RMB_RTDIR_SET(gloss_map, nil);   /* TASK430 */
		RMB_RTDIR_SET(white_arr, nil);
		RMB_RTDIR_SET(tile, nil);
		RMB_RTDIR_SET(counts, nil);
		RMB_RTDIR_SET(samples, nil);
		RMB_RTDIR_SET(tmp_pipe, nil);
		RMB_RTDIR_SET(dn_pipe, nil);
		RMB_RTDIR_SET(tsamples, nil);
		RMB_RTDIR_SET(live_pipe, nil);
		RMB_RTDIR_SET(live_add_pipe, nil);
		RMB_RTDIR_SET(t_live, nil);
		RMB_RTDIR_SET(t_returned, nil);
		RMB_RTDIR_SET(tone_pipe, nil);
		RMB_RTDIR_SET(t_tone, nil);
		RMB_RTDIR_SET(meter_pipe, nil);
		RMB_RTDIR_SET(meter_sums, nil);
		RMB_RTDIR_SET(t_hist[0], nil);
		RMB_RTDIR_SET(t_hist[1], nil);
		RMB_RTDIR_SET(t_key[0], nil);
		RMB_RTDIR_SET(t_key[1], nil);
		RMB_RTDIR_SET(t_acc, nil);
	}

	rm_rtt_hist_reset(&thist);
	tview_set = hist_cur = tmp_refused = dn_refused = detail_refused = glass_refused = relit_refused = acc_view = 0;
	tmp_bad_w = tmp_bad_h = 0;
	tshow = 0;
	thead = 0;
	live_refused = live_set = live_view = 0;
	tone_refused = toned = 0;
	tone_contrast = 0;
	rmb_rtdir_set_air(nil, 0);
	rmb_caustic_close();
	shown = nil;
	plain_set = 0;
	meter_refused = 0;
	meter_k = 0;
	memset(slot_metered, 0, sizeof(slot_metered));
	dir_open = 0;
	nlights = 0;
	nself = 0;
	nbrec = 0;
	brec_lmtex = 0;
	ndlights = 0;
	view_set = traced = 0;
	ndone = 0;
}

int
rmb_rtdir_set_lights(const rm_rtdir_light_t *l, long n)
{
	const size_t one = sizeof(rm_rtdir_light_t);

	nlights = 0;
	memset(slot_metered, 0, sizeof(slot_metered));   /* TASK433: no view of the last map tells this one's brightness */

	/* the map's lights and its emissive faces (TASK188 slice 2) */
	if (!dir_open || (n < 0) || (n > RM_RTDIR_MAX_UPLOAD) || ((n > 0) && !l))
	{
		return 0;
	}

	@autoreleasepool
	{
		/* a new buffer a map: a frame in flight keeps the old one; one record at least, so index 9 is bound */
		RMB_RTDIR_SET(lights, [rmb_device newBufferWithLength:(n > 0 ? (size_t)n : 1) * one
				options:MTLResourceStorageModeShared]);

		if (!lights)
		{
			return 0;
		}

		memset(lights.contents, 0, one);

		if (n > 0)
		{
			memcpy(lights.contents, l, (size_t)n * one);
		}

		/* TASK414: their lists by world cell, or no lights at all */
		{
			unsigned long words = 0;
			unsigned *g = rm_rtdir_grid_build(l, n, &words);

			RMB_RTDIR_SET(grid, g ? [rmb_device newBufferWithBytes:g length:words * sizeof(*g)
					options:MTLResourceStorageModeShared] : nil);
			free(g);

			if (!grid)
			{
				RMB_RTDIR_SET(lights, nil);
				return 0;
			}
		}
	}

	nlights = nroom = (unsigned long)n;
	return 1;
}

void
rmb_rtdir_set_room(unsigned long n)
{
	nroom = (n < nlights) ? n : nlights;
}

void
rmb_rtdir_set_glass(float strength, float bright)
{
	glass_part[0] = (strength > 0.0f) ? strength : 0.0f;
	glass_part[1] = (bright > 0.0f) ? bright : 1.0f;
}

/* a view for the passes that read the room's own lights alone */
static void
rmb_rtdir_room(rm_rtdir_view_t *v)
{
	v->nlights = (v->nlights < nroom) ? v->nlights : (unsigned)nroom;
}

int
rmb_rtdir_set_self(const unsigned *t, unsigned long n)
{
	nself = 0;

	if (!dir_open || ((n > 0) && !t) || (n > 0xffffffffUL))
	{
		return 0;
	}

	@autoreleasepool
	{
		/* a new buffer a map: a frame in flight keeps the old one; one word at least, so index 11 is bound */
		RMB_RTDIR_SET(selftab, [rmb_device newBufferWithLength:(n > 0 ? (size_t)n : 1) * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);

		if (!selftab)
		{
			return 0;
		}

		memset(selftab.contents, 0, sizeof(uint32_t));

		if (n > 0)
		{
			memcpy(selftab.contents, t, (size_t)n * sizeof(uint32_t));
		}
	}

	nself = n;
	return 1;
}

int
rmb_rtdir_set_bounce(const unsigned *t, unsigned long n, int lmtex)
{
	nbrec = 0;
	brec_lmtex = 0;

	if (!dir_open || ((n > 0) && !t) || (n > 0xffffffffUL))
	{
		return 0;
	}

	@autoreleasepool
	{
		/* a new buffer a map, as the own-light table's: one word at least, so index 16 is bound */
		RMB_RTDIR_SET(brec, [rmb_device newBufferWithLength:(n > 0 ? (size_t)n : 1) * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);

		if (!brec)
		{
			return 0;
		}

		memset(brec.contents, 0, sizeof(uint32_t));

		if (n > 0)
		{
			memcpy(brec.contents, t, (size_t)n * sizeof(uint32_t));
		}
	}

	nbrec = n;
	brec_lmtex = lmtex;
	return 1;
}

void
rmb_rtdir_set_dlights(const rm_rtdir_dlight_t *d, int n)
{
	ndlights = 0;
	memset(dlights, 0, sizeof(dlights));

	if (!d || (n < 1))
	{
		return;
	}

	n = (n > MTL_RTDIR_MAX_DLIGHTS) ? MTL_RTDIR_MAX_DLIGHTS : n;
	memcpy(dlights, d, (size_t)n * sizeof(*d));
	ndlights = (unsigned)n;
}

int
rmb_rtdir_prepare(unsigned long w, unsigned long h)
{
	const MTLPixelFormat lf = (MTLPixelFormat)rm_hdr_light_format(rmb_hdr_on());

	if (!dir_open || !trace_pipe || !counts || !lights || (w < 1) || (h < 1) || (w > 0xffffffffUL) ||
		(h > 0xffffffffUL))
	{
		return 0;
	}

	/* the outputs at the render size, made again when it changes, and when r_hdr changes the light's format (HD6) */
	if (t_vis && t_light && (t_vis.width == w) && (t_vis.height == h) && (t_light.pixelFormat == lf))
	{
		return 1;
	}

	@autoreleasepool
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
				width:w height:h mipmapped:NO];

		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
		RMB_RTDIR_SET(t_vis, [rmb_device newTextureWithDescriptor:d]);
		d.pixelFormat = lf;
		RMB_RTDIR_SET(t_light, [rmb_device newTextureWithDescriptor:d]);

		if (!t_vis || !t_light)
		{
			RMB_RTDIR_SET(t_vis, nil);
			RMB_RTDIR_SET(t_light, nil);
			return 0;
		}

		fprintf(stderr, "ref_metal: rt direct %lux%lu: %lu bytes allocated\n", w, h,
				(unsigned long)(t_vis.allocatedSize + t_light.allocatedSize));
	}

	return 1;
}

/* the histories and the accumulated light released: the next view that accumulates resets (FIRST) */
static void
rmb_rtdir_temporal_free(void)
{
	@autoreleasepool
	{
		RMB_RTDIR_SET(t_hist[0], nil);
		RMB_RTDIR_SET(t_hist[1], nil);
		RMB_RTDIR_SET(t_key[0], nil);
		RMB_RTDIR_SET(t_key[1], nil);
		RMB_RTDIR_SET(t_acc, nil);
	}

	rm_rtt_hist_reset(&thist);
	hist_cur = 0;
}

/* a timestamp pair a slot at the encoders' boundaries, or nil where the device samples none there */
static id<MTLCounterSampleBuffer>
rmb_rtdir_new_samples(void)
{
	MTLCounterSampleBufferDescriptor *sd;
	id<MTLCounterSet> ts = nil;
	NSError *e = nil;

	for (id<MTLCounterSet> cs in rmb_device.counterSets)
	{
		if ([cs.name isEqualToString:MTLCommonCounterSetTimestamp])
		{
			ts = cs;
		}
	}

	if (!ts || ![rmb_device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
	{
		return nil;
	}

	sd = [MTLCounterSampleBufferDescriptor new];
	sd.counterSet = ts;
	sd.storageMode = MTLStorageModeShared;
	sd.sampleCount = RMB_FRAMES_IN_FLIGHT * 2;
	return [rmb_device newCounterSampleBufferWithDescriptor:sd error:&e];
}

int
rmb_rtdir_temporal(const rm_rtt_view_t *t, unsigned long w, unsigned long h)
{
	const MTLPixelFormat lf = (MTLPixelFormat)rm_hdr_light_format(rmb_hdr_on());

	tview_set = 0;

	/* off: no history is kept, and the trace's light is the resolve's */
	if (!t || !(t->alpha > 0.0f) || !dir_open || (w < 1) || (h < 1) || (w > 0xffffffffUL) || (h > 0xffffffffUL))
	{
		if (t_hist[0] || t_hist[1] || t_key[0] || t_key[1] || t_acc)
		{
			rmb_rtdir_temporal_free();
		}

		rm_rtt_hist_reset(&thist);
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
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtp_temporal"];

			RMB_RTDIR_SET(tmp_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!tmp_pipe)
			{
				tmp_refused = 1;
				fprintf(stderr, "ref_metal: rt temporal: no direct-light accumulation pipeline\n");
				return 0;
			}

			RMB_RTDIR_SET(tsamples, rmb_rtdir_new_samples());
		}

		/* TASK190 slice 2: the 5 x 5 filter; without it the light is accumulated alone */
		if (!dn_pipe && !dn_refused)
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtp_denoise"];

			RMB_RTDIR_SET(dn_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!dn_pipe)
			{
				dn_refused = 1;
				fprintf(stderr, "ref_metal: rt temporal: no direct-light denoise pipeline\n");
			}
		}

		/* made again when the render size or the light's format (r_hdr, HD6) changes, the old ones released first */
		if (!t_acc || (t_acc.width != w) || (t_acc.height != h) || (t_acc.pixelFormat != lf))
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
					width:w height:h mipmapped:NO];

			rmb_rtdir_temporal_free();
			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTDIR_SET(t_hist[0], [rmb_device newTextureWithDescriptor:d]);
			RMB_RTDIR_SET(t_hist[1], [rmb_device newTextureWithDescriptor:d]);
			d.pixelFormat = MTLPixelFormatRG32Uint;
			RMB_RTDIR_SET(t_key[0], [rmb_device newTextureWithDescriptor:d]);
			RMB_RTDIR_SET(t_key[1], [rmb_device newTextureWithDescriptor:d]);
			d.pixelFormat = lf;
			RMB_RTDIR_SET(t_acc, [rmb_device newTextureWithDescriptor:d]);

			if (!t_hist[0] || !t_hist[1] || !t_key[0] || !t_key[1] || !t_acc)
			{
				rmb_rtdir_temporal_free();
				tmp_bad_w = w;
				tmp_bad_h = h;
				fprintf(stderr, "ref_metal: rt temporal %lux%lu: the direct light's histories cannot be made\n", w, h);
				return 0;
			}

			fprintf(stderr, "ref_metal: rt temporal direct %lux%lu: %lu bytes allocated\n", w, h,
					(unsigned long)(t_hist[0].allocatedSize + t_hist[1].allocatedSize + t_key[0].allocatedSize +
					t_key[1].allocatedSize + t_acc.allocatedSize));
		}
	}

	tview = *t;
	tview_set = 1;
	return 1;
}

void
rmb_rtdir_set_view(const rm_rtdir_view_t *v, const float *st)
{
	view_set = lent = plain_set = 0;
	live_set = live_view = toned = 0;
	tone_contrast = 0;
	meter_k = 0;
	tview_set = 0;          /* rmb_rtdir_temporal, after this, hands the view's accumulation over */

	if (!dir_open || !v || !st)
	{
		return;
	}

	view = *v;
	view.sun[3] = rm_hdr_light_max(rmb_hdr_on());   /* HD6: the light's limit, t_light's format's */

	/* the kernel reads no light past the buffer */
	if (view.nlights > nlights)
	{
		view.nlights = (unsigned)nlights;
	}

	/* nor a dynamic light past the frame's (TASK188 slice 3b) */
	view.ndlights = ndlights;

	memcpy(styles, st, sizeof(styles));
	view_set = 1;
}

/* TASK459: what the detail unit's mirrors are told besides the table of the models (R_BurstMirror); zeroes: nothing */
static rm_burst_list_t mirror_u;

void
rmb_rtdir_mirror(const rm_burst_list_t *l)
{
	memset(&mirror_u, 0, sizeof(mirror_u));

	if (l)
	{
		mirror_u = *l;
	}
}

/*
 * TASK459: one light for each model of the frame (rm_rtdir_relight), for the water's pass, which has no lights to
 * trace: the scene's places, the table of each frame in flight in one buffer, and the kernel, made at the first frame
 * that has a place.
 */
#define RMB_RTDIR_RELIT_BYTES ((MTL_RELIT_HEAD + (size_t)RM_RT_MAX_INSTANCES * MTL_RELIT_STRIDE) * sizeof(uint32_t))

static float relit_say[RM_RT_MAX_INSTANCES][5];
static int relit_n;

void
rmb_rtdir_relit(const float *places, int n)
{
	relit_n = 0;

	if (places && (n > 0) && (n <= RM_RT_MAX_INSTANCES))
	{
		memcpy(relit_say, places, (size_t)n * sizeof(relit_say[0]));
		relit_n = n;
	}
}

int
rmb_rtdir_relit_bind(id<MTLComputeCommandEncoder> ce, unsigned long fno, int at)
{
	if (!ce || !relit_buf)
	{
		return 0;
	}

	[ce setBuffer:relit_buf offset:(NSUInteger)(fno % RMB_FRAMES_IN_FLIGHT) * RMB_RTDIR_RELIT_BYTES atIndex:(NSUInteger)at];
	return 1;
}

/*
 * On the trace's encoder after the trace, with its bindings: the frame's table is written (its head names the frame,
 * so a pass that reads an older one knows it) and the kernel lights each model. The view is the trace's without the
 * own light of a face: a model is no emissive face (as rm_rtm_trace's view).
 */
static void
rmb_rtdir_relight(id<MTLComputeCommandEncoder> ce, unsigned long fno, const rm_rtdir_view_t *view)
{
	if (relit_n <= 0)
	{
		return;
	}

	if (!relit_pipe && !relit_refused)
	{
		@autoreleasepool
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtdir_relight"];

			RMB_RTDIR_SET(relit_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);
			RMB_RTDIR_SET(relit_buf, relit_pipe ? [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * RMB_RTDIR_RELIT_BYTES
					options:MTLResourceStorageModeShared] : nil);

			if (!relit_pipe || !relit_buf)
			{
				RMB_RTDIR_SET(relit_pipe, nil);
				RMB_RTDIR_SET(relit_buf, nil);
				relit_refused = 1;
				fprintf(stderr, "ref_metal: mirrored models keep their stock light in water: %s\n",
						e ? e.localizedDescription.UTF8String : "the kernel or its table is missing");
			}
		}
	}

	if (relit_pipe && relit_buf)
	{
		const NSUInteger off = (NSUInteger)(fno % RMB_FRAMES_IN_FLIGHT) * RMB_RTDIR_RELIT_BYTES;
		uint32_t *w = (uint32_t *)((unsigned char *)relit_buf.contents + off);
		rm_rtdir_view_t own = *view;
		int i;

		w[0] = (uint32_t)fno;
		w[1] = (uint32_t)relit_n;

		for (i = 0; i < relit_n; i++)
		{
			float *f = (float *)(w + MTL_RELIT_HEAD + (size_t)i * MTL_RELIT_STRIDE);

			memset(f, 0, MTL_RELIT_STRIDE * sizeof(float));
			memcpy(f, relit_say[i], sizeof(relit_say[i]));
		}

		own.nself = 0;
		[ce setComputePipelineState:relit_pipe];
		[ce setBytes:&own length:sizeof(own) atIndex:0];
		[ce setBuffer:relit_buf offset:off atIndex:24];
		[ce dispatchThreads:MTLSizeMake((NSUInteger)relit_n, 1, 1)
				threadsPerThreadgroup:MTLSizeMake(relit_pipe.threadExecutionWidth, 1, 1)];
	}
}

/* TASK430: floors and metal that answer the lamps (r_rt_gloss), for the detail unit's kernel; a strength of 0: none */
static rm_gloss_t gloss_view;

void
rmb_rtdir_set_gloss(const rm_gloss_t *g)
{
	memset(&gloss_view, 0, sizeof(gloss_view));

	/* nothing mirrors without the map's table */
	if (g && (g->strength > 0.0f) && gloss_map && (gloss_ntris > 0))
	{
		gloss_view = *g;
		gloss_view.ntris = gloss_ntris;
		gloss_view.nspots = gloss_nspots;
	}
}

int
rmb_rtdir_set_gloss_map(const unsigned *words, unsigned long n)
{
	gloss_ntris = gloss_nspots = 0;
	memset(&gloss_view, 0, sizeof(gloss_view));

	@autoreleasepool
	{
		/* a new buffer a map: a frame in flight keeps the old one */
		RMB_RTDIR_SET(gloss_map, nil);

		/* the table's own counts are held to its length */
		if (!dir_open || !words || (n < MTL_GLOSS_HEAD) || (n > 0xffffffffUL) || (words[0] > n - MTL_GLOSS_HEAD) ||
			(words[1] > MTL_GLOSS_SPOTS))
		{
			return 0;
		}

		RMB_RTDIR_SET(gloss_map, [rmb_device newBufferWithBytes:words length:(size_t)n * sizeof(uint32_t)
				options:MTLResourceStorageModeShared]);
	}

	if (!gloss_map)
	{
		return 0;
	}

	gloss_ntris = words[0];
	gloss_nspots = words[1];
	return 1;
}

void
rmb_rtdir_set_plain(float exposure, const float *sun, float bright)
{
	plain_set = view_set;
	plain_exposure = exposure;
	memcpy(plain_sun, sun, sizeof(plain_sun));
	plain_bright = bright;
}

void
rmb_rtdir_set_air(id<MTLTexture> air, float strength)
{
	@autoreleasepool
	{
		air_light = (dir_open && traced && meter_pipe && (strength > 0.0f)) ? air : nil;
		air_strength = air_light ? strength : 0.0f;
	}
}

void
rmb_rtdir_lend(void)
{
	lent = view_set;
	view_set = 0;
}

int
rmb_rtdir_set_live(const mtl_rtlive_t *k, unsigned long w, unsigned long h)
{
	const MTLPixelFormat lf = (MTLPixelFormat)rm_hdr_light_format(rmb_hdr_on());

	live_set = live_view = 0;

	if (!k && t_live)
	{
		@autoreleasepool
		{
			RMB_RTDIR_SET(t_live, nil);
			RMB_RTDIR_SET(t_returned, nil);
		}
	}

	if (!k || !dir_open || !view_set || live_refused || (w < 1) || (h < 1))
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!live_pipe)
		{
			NSError *e = nil;
			id<MTLFunction> f = [rmb_library() newFunctionWithName:@"rm_rtlive_trace"];

			RMB_RTDIR_SET(live_pipe, f ? [rmb_device newComputePipelineStateWithFunction:f error:&e] : nil);
			f = [rmb_library() newFunctionWithName:@"rm_rtlive_add"];
			RMB_RTDIR_SET(live_add_pipe, f ? [rmb_device newComputePipelineStateWithFunction:f error:&e] : nil);
		}

		if (!t_live || (t_live.width != w) || (t_live.height != h) || (t_live.pixelFormat != lf))
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:lf
					width:w height:h mipmapped:NO];

			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTDIR_SET(t_live, [rmb_device newTextureWithDescriptor:d]);
			d.pixelFormat = MTLPixelFormatRGBA16Float;
			RMB_RTDIR_SET(t_returned, [rmb_device newTextureWithDescriptor:d]);
		}
	}

	if (!live_pipe || !live_add_pipe || !t_live || !t_returned)
	{
		live_refused = 1;
		fprintf(stderr, "ref_metal: rt direct: no live returned light; the bounce stays\n");
		return 0;
	}

	live = *k;
	live_bounce = view.bounce[0];
	view.bounce[0] = 0;     /* the trace leaves the bounce to rm_rtlive_trace */
	live_set = 1;
	return 1;
}

int
rmb_rtdir_set_tone(float contrast, unsigned long w, unsigned long h)
{
	tone_contrast = 0;
	toned = 0;

	if (!(contrast > 0.0f) && t_tone)
	{
		@autoreleasepool
		{
			RMB_RTDIR_SET(t_tone, nil);
		}
	}

	if (!(contrast > 0.0f) || !dir_open || tone_refused || (w < 1) || (h < 1))
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!tone_pipe)
		{
			NSError *e = nil;
			id<MTLFunction> f = [rmb_library() newFunctionWithName:@"rm_rtexp_tone"];

			RMB_RTDIR_SET(tone_pipe, f ? [rmb_device newComputePipelineStateWithFunction:f error:&e] : nil);
		}

		if (!t_tone || (t_tone.width != w) || (t_tone.height != h))
		{
			MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
					width:w height:h mipmapped:NO];

			d.storageMode = MTLStorageModePrivate;
			d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			RMB_RTDIR_SET(t_tone, [rmb_device newTextureWithDescriptor:d]);
		}
	}

	if (!tone_pipe || !t_tone)
	{
		tone_refused = 1;
		fprintf(stderr, "ref_metal: rt direct: no tone pass; r_rt_adapt and r_rt_live do nothing\n");
		return 0;
	}

	tone_contrast = contrast;
	return 1;
}

/* rm_rtexp_tone over the view's light, the trace's or the accumulation's; in itself when the view asks for none */
static id<MTLTexture>
rmb_rtdir_tone(id<MTLTexture> in, id<MTLTexture> material)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;

	if (!(tone_contrast > 0.0f) || !tone_pipe || !t_tone || (t_tone.width != in.width) || (t_tone.height != in.height) ||
		!(cmd = rmb_frame_compute(&fno)) || !(ce = [cmd computeCommandEncoder]))
	{
		return in;
	}

	[ce setComputePipelineState:tone_pipe];
	[ce setTexture:in atIndex:0];
	[ce setTexture:material atIndex:1];
	[ce setTexture:t_tone atIndex:2];
	[ce setBytes:&tone_contrast length:sizeof(tone_contrast) atIndex:0];
	[ce dispatchThreads:MTLSizeMake(in.width, in.height, 1)
			threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
	[ce endEncoding];
	toned = 1;
	return t_tone;
}

int
rmb_rtdir_meter(float k, float *mean)
{
	unsigned long newest = 0;
	int i, at = -1;

	meter_k = 0;

	if (!(k > 0.0f))
	{
		/* a measure of before the switch went off is none once it is on again */
		memset(slot_metered, 0, sizeof(slot_metered));
		return 0;
	}

	if (!dir_open || !view_set || meter_refused)
	{
		return 0;
	}

	@autoreleasepool
	{
		if (!meter_pipe || !meter_sums)
		{
			NSError *e = nil;
			id<MTLFunction> f = [rmb_library() newFunctionWithName:@"rm_rtexp_meter"];

			RMB_RTDIR_SET(meter_pipe, f ? [rmb_device newComputePipelineStateWithFunction:f error:&e] : nil);
			RMB_RTDIR_SET(meter_sums, [rmb_device newBufferWithLength:RMB_FRAMES_IN_FLIGHT * 2 * sizeof(uint32_t)
					options:MTLResourceStorageModeShared]);

			if (!meter_pipe || !meter_sums)
			{
				meter_refused = 1;
				fprintf(stderr, "ref_metal: rt direct: the view's light cannot be measured; r_rt_adapt keeps its head room and its contrast, at a brightness of 1\n");
				return 0;
			}
		}
	}

	meter_k = k;

	/* of the views completed and not read yet, the newest */
	for (i = 0; i < RMB_FRAMES_IN_FLIGHT; i++)
	{
		if (slot_metered[i] && (atomic_load(&slot_done[i]) == slot_metered[i]))
		{
			if (slot_metered[i] > newest)
			{
				newest = slot_metered[i];
				at = i;
			}

			slot_metered[i] = 0;
		}
	}

	if (at < 0)
	{
		return 0;
	}

	{
		const uint32_t *s = (const uint32_t *)meter_sums.contents + 2 * at;

		*mean = mtl_rtexp_mean(s[0], s[1]);
		return s[1] != 0;
	}
}

/* the meter on the trace's command buffer, after it: light, what the trace wrote; slot, the trace's */
static void
rmb_rtdir_meter_encode(id<MTLTexture> light, id<MTLTexture> material)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	int slot;

	if (!(meter_k > 0.0f) || !meter_pipe || !meter_sums || !(cmd = rmb_frame_compute(&fno)) ||
		!(ce = [cmd computeCommandEncoder]))
	{
		return;
	}

	slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
	memset((uint32_t *)meter_sums.contents + 2 * slot, 0, 2 * sizeof(uint32_t));
	[ce setComputePipelineState:meter_pipe];
	[ce setTexture:light atIndex:0];
	[ce setTexture:material atIndex:1];
	[ce setTexture:air_light ? air_light : light atIndex:2];
	[ce setBytes:&meter_k length:sizeof(meter_k) atIndex:0];
	[ce setBytes:&air_strength length:sizeof(air_strength) atIndex:2];
	[ce setBuffer:meter_sums offset:(NSUInteger)slot * 2 * sizeof(uint32_t) atIndex:1];
	[ce dispatchThreads:MTLSizeMake((light.width + MTL_RTEXP_STEP - 1) / MTL_RTEXP_STEP,
			(light.height + MTL_RTEXP_STEP - 1) / MTL_RTEXP_STEP, 1)
			threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
	[ce endEncoding];
	slot_metered[slot] = fno;
	meter_k = 0;
}

/* the counts and times of the slots whose frames completed since the last read */
static void
rmb_rtdir_read(void)
{
	int k;

	for (k = 0; k < RMB_FRAMES_IN_FLIGHT; k++)
	{
		const uint32_t *c;
		rm_rtdir_stats_t *s;

		if (!slot_pending[k] || (atomic_load(&slot_done[k]) != slot_frame[k]))
		{
			continue;
		}

		slot_pending[k] = 0;

		if (ndone >= RMB_FRAMES_IN_FLIGHT)
		{
			continue;
		}

		c = (const uint32_t *)counts.contents + k * RMB_RTDIR_COUNTS;
		s = &done[ndone++];
		memset(s, 0, sizeof(*s));
		s->frame = slot_frame[k];
		s->pixels = slot_pixels[k];
		s->world = c[0];
		s->inrange = (uint64_t)c[1] | ((uint64_t)c[7] << 32);
		s->rays = (uint64_t)c[2] | ((uint64_t)c[8] << 32);
		s->lit = (uint64_t)c[3] | ((uint64_t)c[9] << 32);
		s->fit_lm = c[4];
		s->fit_raw = c[5];
		s->fit_n = c[6];
		s->capped = c[10];
		s->sky_rays = c[11];
		s->sky_hits = c[12];
		s->sun_rays = c[13];
		s->sun_lit = c[14];
		s->bounce_rays = c[15];
		s->bounce_hits = c[16];
		s->exposure = slot_exposure[k];
		s->ms = -1;
		s->accumulated = (slot_acc[k] == slot_frame[k]);
		s->tms = -1;
		s->counted = s->accumulated && (slot_counted[k] == slot_frame[k]);
		s->rejected = s->counted ? c[RMB_RTDIR_C_REJECTED] : 0;

		/* TASK190 slice 1: the accumulation's own encoder, timed apart */
		if (s->accumulated && slot_ttimed[k] && tsamples)
		{
			NSData *d = [tsamples resolveCounterRange:NSMakeRange((NSUInteger)k * 2, 2)];
			const MTLCounterResultTimestamp *t = d ? (const MTLCounterResultTimestamp *)d.bytes : NULL;

			if (t && (d.length >= 2 * sizeof(*t)) && (t[0].timestamp != MTLCounterErrorValue) &&
				(t[1].timestamp != MTLCounterErrorValue) && (t[1].timestamp >= t[0].timestamp))
			{
				s->tms = rmb_rt_gpu_ms(t[1].timestamp - t[0].timestamp);
			}
		}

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
rmb_rtdir_stats(rm_rtdir_stats_t *s, int cap)
{
	int i, n;

	if (!dir_open)
	{
		return 0;
	}

	rmb_rtdir_read();
	n = (ndone < cap) ? ndone : cap;

	for (i = 0; i < n; i++)
	{
		s[i] = done[i];
	}

	ndone = 0;
	return n;
}

/* TASK432: 1 when the trace that reads the walls' tilts is there; failed once, not tried again until the pass is closed */
static int
rmb_rtdir_detail(void)
{
	if (!detail_pipe && !detail_refused)
	{
		@autoreleasepool
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtdir_trace_detail"];

			RMB_RTDIR_SET(detail_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!detail_pipe)
			{
				detail_refused = 1;
				fprintf(stderr, "ref_metal: r_detail is off for the traced light: %s\n",
						e ? e.localizedDescription.UTF8String : "the function is missing");
			}
		}
	}

	return detail_pipe != nil;
}

/*
 * TASK450: the pass of the monitors' glass (rm_rtdir_glass_trace) on the
 * trace's encoder, after its dispatch and with all that it bound: the
 * frame's table of models at 18 and 19 and the strength at 20 are added.
 * Nothing while the strength is 0, and nothing where the kernel or the
 * table cannot be had: the glass then mirrors nothing, as with 0. Failed
 * once, the kernel is not tried again until the pass is closed.
 */
static void
rmb_rtdir_glass(id<MTLComputeCommandEncoder> ce, unsigned long fno, NSUInteger w, NSUInteger h, id<MTLTexture> material)
{
	rmb_fx_set_glass(nil);

	if (!(glass_part[0] > 0.0f))
	{
		return;
	}

	if (!glass_pipe && !glass_refused)
	{
		@autoreleasepool
		{
			NSError *e = nil;
			id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_rtdir_glass_trace"];

			RMB_RTDIR_SET(glass_pipe, k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil);

			if (!glass_pipe)
			{
				glass_refused = 1;
				fprintf(stderr, "ref_metal: r_rt_glass is off: %s\n", e ? e.localizedDescription.UTF8String : "the function is missing");
			}
		}
	}

	if (glass_pipe && rmb_rt_bind_hits(ce, fno, 18, 19))
	{
		[ce setComputePipelineState:glass_pipe];
		[ce setBytes:glass_part length:sizeof(glass_part) atIndex:22];   /* 20 and 21 stay the gloss's */
		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
		rmb_fx_set_glass(material);   /* the MetalFX denoiser is told the glass's whole colour (rm_fx_dn_inputs_glass) */
	}
}

/*
 * The kernel on the frame's command buffer over the render-size depth,
 * normal and material attachments, the raster's light (lm, read for the
 * view's fit sums on the r_rt_stats 2 line only) and the light the
 * resolve would read (base, kept on
 * every pixel that is not a traced world pixel); out, the light with the
 * world's lightmap replaced by the direct light, or nil when nothing was
 * traced.
 */
static id<MTLTexture>
rmb_rtdir_trace(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> lm,
		id<MTLTexture> base, id<MTLTexture> albedo)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	const NSUInteger w = depth.width, h = depth.height;
	int slot, timed;

	traced = 0;

	if (!dir_open || !view_set || !depth || !normal || !material || !lm || !base || !lights)
	{
		return nil;
	}

	view_set = 0;
	rmb_rtdir_read();

	/* the outputs, made by rmb_rtdir_prepare before the raster at this size */
	if (!t_vis || !t_light || (t_vis.width != w) || (t_vis.height != h) || (lm.width != w) || (lm.height != h) ||
		(base.width != w) || (base.height != h))
	{
		return nil;
	}

	@autoreleasepool
	{
		/* ends the raster (or the kernel before this one): the kernel reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return nil;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		timed = (samples != nil);

		/* the frame that used this slot before has completed on the GPU (the frame semaphore); see rmb_rtsun.m */
		memset((uint32_t *)counts.contents + slot * RMB_RTDIR_COUNTS, 0, RMB_RTDIR_COUNTS * sizeof(uint32_t));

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

		/*
		 * TASK430: the detail unit's kernel has r_rt_gloss too, which needs no wall's detail packed. TASK442: its mirrors
		 * read the frame's table of its models and their skins, at 18 and 19
		 */
		if ((rmb_gbuf_detail_packed() || ((gloss_view.strength > 0.0f) && albedo)) && rmb_rtdir_detail() &&
			rmb_rt_bind_hits(ce, fno, 18, 19))
		{
			[ce setComputePipelineState:detail_pipe];
			const float shine = rmb_gbuf_detail_packed() ? rmb_gbuf_detail_shine() : 0.0f;

			[ce setTexture:albedo atIndex:8];
			[ce setBytes:&shine length:sizeof(shine) atIndex:17];
			[ce setBytes:&gloss_view length:sizeof(gloss_view) atIndex:20];   /* TASK430 */
			[ce setBuffer:(gloss_map ? gloss_map : counts) offset:0 atIndex:21];
			[ce setBytes:&mirror_u length:sizeof(mirror_u) atIndex:23];   /* TASK459; 22 is the glass's */
		}
		else
		{
			[ce setComputePipelineState:trace_pipe];
		}

		/* the scene; its transmission and count go to slots 7 and 8, which the kernel does not read */
		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 7, 8))
		{
			[ce endEncoding];
			return nil;
		}

		/* the map's material ids; without them (0 triangles) every map triangle shadows */
		if (!rmb_rt_bind_materials(ce, 4, 5))
		{
			const uint32_t none = 0;

			[ce setBuffer:counts offset:0 atIndex:4];
			[ce setBytes:&none length:sizeof(none) atIndex:5];
		}

		[ce setTexture:depth atIndex:0];
		[ce setTexture:normal atIndex:1];
		[ce setTexture:material atIndex:2];
		[ce setTexture:lm atIndex:3];
		[ce setTexture:base atIndex:4];
		[ce setTexture:t_vis atIndex:5];
		[ce setTexture:t_light atIndex:6];

		/*
		 * slice 2: the bounce's lightmap array (the one the stock draw samples, marked used by this frame), the map's
		 * buffers and the bounce records; without any of them the kernel reads no record (view.nbrec 0)
		 */
		{
			id<MTLTexture> atlas = brec_lmtex ? rmb_texture_for_draw(brec_lmtex) : nil;
			const int lm_ok = atlas && (atlas.textureType == MTLTextureType2DArray);
			const int geom_ok = rmb_rt_bind_geometry(ce, 13, 14, 15);

			if (!geom_ok)
			{
				const uint32_t g0[4] = { 0, 0, 0, 0xffffffffu };

				[ce setBuffer:counts offset:0 atIndex:13];
				[ce setBuffer:counts offset:0 atIndex:14];
				[ce setBytes:g0 length:sizeof(g0) atIndex:15];
			}

			[ce setTexture:(lm_ok ? atlas : white_arr) atIndex:7];
			view.nbrec = (brec && lm_ok && geom_ok) ? (unsigned)nbrec : 0u;
			[ce setBuffer:(brec ? brec : counts) offset:0 atIndex:16];
		}

		/* nor a triangle past the table bound at index 11, its count taken here with it (TASK188 slice 3c) */
		view.nself = selftab ? (unsigned)nself : 0u;
		[ce setBytes:&view length:sizeof(view) atIndex:0];
		[ce setBytes:styles length:sizeof(styles) atIndex:1];
		[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTDIR_COUNTS * sizeof(uint32_t) atIndex:6];
		[ce setBuffer:grid offset:0 atIndex:7];
		[ce setBuffer:lights offset:0 atIndex:9];
		[ce setBytes:dlights length:sizeof(dlights) atIndex:10];
		/* the own-light table, or (none made) a word the kernel does not read: view.nself is then 0 */
		[ce setBuffer:(selftab ? selftab : counts) offset:0 atIndex:11];
		/* TASK189: the sky ray's noise */
		[ce setBuffer:tile offset:0 atIndex:12];
		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
		rmb_rtdir_glass(ce, fno, w, h, material);   /* TASK450 */
		rmb_rtdir_relight(ce, fno, &view);          /* TASK459 */
		[ce endEncoding];

		slot_pending[slot] = 1;
		slot_timed[slot] = timed;
		slot_frame[slot] = fno;
		slot_pixels[slot] = (unsigned long)(w * h);
		slot_exposure[slot] = view.exposure * ((tone_contrast > 0.0f) ? MTL_RTEXP_HEAD : 1.0f);
		[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
			(void)b;
			atomic_store(&slot_done[slot], fno);
		}];
	}

	traced = 1;
	return t_light;
}

/*
 * TASK433: rm_rtlive_trace after the trace, in an encoder of its own: in,
 * the trace's light; the light with the returned light added, or in when
 * the view asks for none. It binds what the trace bound.
 */
static id<MTLTexture>
rmb_rtdir_live(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> in)
{
	id<MTLTexture> atlas = brec_lmtex ? rmb_texture_for_draw(brec_lmtex) : nil;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	rm_rtdir_view_t lv = view;
	unsigned long fno = 0;
	const int asked = live_set;

	live_set = 0;

	if (!asked || !live_pipe || !live_add_pipe || !t_live || !t_returned || !atlas || (atlas.textureType != MTLTextureType2DArray) || !brec || !selftab ||
		(t_live.width != in.width) || (t_live.height != in.height) || !(cmd = rmb_frame_compute(&fno)) ||
		!(ce = [cmd computeCommandEncoder]))
	{
		return in;
	}

	if (!rmb_rt_bind_scene(ce, fno, 2, 3, 20, 21) || !rmb_rt_bind_materials(ce, 4, 5) || !rmb_rt_bind_geometry(ce, 13, 14, 15))
	{
		[ce endEncoding];
		return in;
	}

	lv.nself = (unsigned)nself;
	lv.nbrec = (unsigned)nbrec;
	rmb_rtdir_room(&lv);   /* TASK455 */
	[ce setComputePipelineState:live_pipe];
	[ce setTexture:depth atIndex:0];
	[ce setTexture:normal atIndex:1];
	[ce setTexture:material atIndex:2];
	[ce setTexture:t_returned atIndex:6];
	[ce setTexture:atlas atIndex:7];
	[ce setBytes:&lv length:sizeof(lv) atIndex:0];
	[ce setBytes:styles length:sizeof(styles) atIndex:1];
	[ce setBytes:&live length:sizeof(live) atIndex:6];
	[ce setBuffer:grid offset:0 atIndex:7];
	[ce setBuffer:lights offset:0 atIndex:9];
	[ce setBytes:dlights length:sizeof(dlights) atIndex:10];
	[ce setBuffer:selftab offset:0 atIndex:11];
	[ce setBuffer:tile offset:0 atIndex:12];
	[ce setBuffer:brec offset:0 atIndex:16];
	[ce dispatchThreads:MTLSizeMake(in.width, in.height, 1)
			threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
	[ce setComputePipelineState:live_add_pipe];
	[ce setTexture:in atIndex:3];
	[ce setTexture:t_returned atIndex:4];
	[ce setTexture:t_live atIndex:5];
	[ce dispatchThreads:MTLSizeMake(in.width, in.height, 1)
			threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
	[ce endEncoding];
	live_view = 1;
	return t_live;
}

/* in the resolve's pass after the resolve: r_rt_direct_show's view, when the frame traced and it is on */
static int
rmb_rtdir_show(id<MTLRenderCommandEncoder> enc)
{
	const int did = traced && t_vis && t_light;

	traced = 0;

	if (!dir_open || !enc || !show_pipe || !did || !view.show)
	{
		return 0;
	}

	if (!rmb_fmt_bind(enc, show_pipe))
	{
		return 0;
	}

	[enc setFragmentBytes:&view length:sizeof(view) atIndex:0];
	[enc setFragmentTexture:t_vis atIndex:0];
	/* TASK190 slice 1: the term as the resolve reads it, accumulated where the view accumulated */
	[enc setFragmentTexture:(toned ? t_tone : (acc_view && t_acc) ? t_acc : (live_view && t_live) ? t_live : t_light) atIndex:1];
	[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	rmb_counts.draws++;
	return 1;
}

/*
 * TASK190 slice 1 (PM8): after the trace, in an encoder of its own (its
 * own timestamp pair), the traced light (the trace's out) accumulated
 * over the views by rm_rtp_temporal into t_acc, which the resolve then
 * reads; nil, and the trace's light read as it is, when the view does not
 * accumulate (r_rt_temporal 0, the histories not made, no motion vectors
 * at the render size).
 */
static id<MTLTexture>
rmb_rtdir_accumulate(id<MTLTexture> depth, id<MTLTexture> normal, id<MTLTexture> material, id<MTLTexture> light)
{
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	id<MTLTexture> mv = rmb_gbuf_motion();
	const NSUInteger w = light.width, h = light.height;
	rm_rtt_view_t tv;
	int slot, timed;

	acc_view = 0;

	if (!tview_set)
	{
		return nil;
	}

	tview_set = 0;

	if (!dir_open || !tmp_pipe || !t_hist[0] || !t_hist[1] || !t_key[0] || !t_key[1] || !t_acc || (t_acc.width != w) ||
		(t_acc.height != h) || !mv || (mv.width != w) || (mv.height != h) || (depth.width != w) || (depth.height != h) ||
		(normal.width != w) || (normal.height != h) || (material.width != w) || (material.height != h))
	{
		return nil;
	}

	@autoreleasepool
	{
		/* ends the trace's encoder: this one reads what it wrote */
		cmd = rmb_frame_compute(&fno);

		if (!cmd)
		{
			return nil;
		}

		slot = (int)(fno % RMB_FRAMES_IN_FLIGHT);
		timed = (tsamples != nil);

		if (timed)
		{
			MTLComputePassDescriptor *cp = [MTLComputePassDescriptor computePassDescriptor];

			cp.sampleBufferAttachments[0].sampleBuffer = tsamples;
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

		/* the view is encoded into the history here, and only here */
		tv = tview;
		tv.reset = rm_rtt_hist_take(&thist, &tview);

		/* another r_rt_direct_show changes what the light holds, and the head room its scale: the history starts again */
		if ((view.show != tshow) || ((tone_contrast > 0.0f) != thead))
		{
			tv.reset |= RM_RTT_RESET_FIRST;
		}

		tshow = view.show;
		thead = tone_contrast > 0.0f;
		[ce setComputePipelineState:tmp_pipe];
		[ce setTexture:depth atIndex:0];
		[ce setTexture:normal atIndex:1];
		[ce setTexture:material atIndex:2];
		[ce setTexture:mv atIndex:3];
		[ce setTexture:light atIndex:4];
		[ce setTexture:t_hist[hist_cur] atIndex:5];
		[ce setTexture:t_key[hist_cur] atIndex:6];
		[ce setTexture:t_acc atIndex:7];
		[ce setTexture:t_hist[1 - hist_cur] atIndex:8];
		[ce setTexture:t_key[1 - hist_cur] atIndex:9];
		/* the whole view: the kernel reads its start (the inverse, the rectangle, the eye) */
		[ce setBytes:&view length:sizeof(view) atIndex:0];
		[ce setBytes:&tv length:sizeof(tv) atIndex:1];

		/* TASK246 slice 2: RT7's rejections into the trace's slot of the counts, under r_rt_stats 2 only */
		{
			const uint32_t on = rmb_rtt_count_on() ? 1u : 0u;

			[ce setBuffer:counts offset:(NSUInteger)slot * RMB_RTDIR_COUNTS * sizeof(uint32_t) atIndex:2];
			[ce setBytes:&on length:sizeof(on) atIndex:3];
			/* HD6: the light's limit, for this kernel and the filter */
			[ce setBytes:&view.sun[3] length:sizeof(view.sun[3]) atIndex:4];
			slot_counted[slot] = on ? fno : 0;
		}

		[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];

		/*
		 * TASK190 slice 2: the 5 x 5 filter of the history and key just
		 * written (still at 8 and 9), t_acc written again from it on the
		 * world pixels whose count leaves a strength; the history keeps
		 * the accumulation alone. Same bindings, in this encoder and its
		 * timestamp pair.
		 */
		if (dn_pipe && rmb_rtt_denoise_on())
		{
			[ce memoryBarrierWithScope:MTLBarrierScopeTextures];
			[ce setComputePipelineState:dn_pipe];
			[ce dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(RMB_RTDIR_GROUP, RMB_RTDIR_GROUP, 1)];
		}

		[ce endEncoding];
		hist_cur = 1 - hist_cur;
		tbound = tv;
		slot_acc[slot] = fno;
		slot_ttimed[slot] = timed;
		acc_view = 1;
	}

	return t_acc;
}

/* ---- TASK179: the effect table's rows (rm_rtfx.c) ---------------------------------- */

/* the direct light in the lightmap's place on the world, first of the traces: the others start from it */
void
rmb_rtdir_fx_trace(rmb_rtfx_io_t *io)
{
	id<MTLTexture> dl = rmb_rtdir_trace(io->depth, io->normal, io->material, io->lightmap, io->light, io->albedo);

	shown = nil;

	if (dl)
	{
		@autoreleasepool
		{
			/* TASK433: the live returned light, and the light measured */
			dl = rmb_rtdir_live(io->depth, io->normal, io->material, dl);
			rmb_rtdir_meter_encode(dl, io->material);
			rmb_rtdir_set_air(nil, 0);
		}

		/* TASK190 slice 1: accumulated over the views where r_rt_temporal is above 0, else the trace's as it is */
		id<MTLTexture> acc = rmb_rtdir_accumulate(io->depth, io->normal, io->material, dl);

		io->light = acc ? acc : dl;

		@autoreleasepool
		{
			const id<MTLTexture> was = io->light;

			io->light = rmb_rtdir_tone(io->light, io->material);   /* TASK433 */
			io->light = shown = rmb_caustic_light(io, was, io->light, toned);   /* TASK440: the ripples under water */
			io->light_max = toned ? MTL_RTEXP_WHITE : 0.0f;
		}
	}
}

void
rmb_rtdir_fx_show(rmb_rtfx_io_t *io)
{
	rmb_rtdir_show(io->enc);
}

/* TASK191 slice 2: the frame's trace, read for the model pass (rmb_rtmodel.m); it binds nothing */
int
rmb_rtdir_frame(rmb_rtdir_frame_t *f)
{
	id<MTLTexture> atlas = (dir_open && brec_lmtex) ? rmb_texture_for_draw(brec_lmtex) : nil;

	if (!dir_open || !(lent || (traced && t_vis)) || !lights || !tile || !white_arr || !f)
	{
		return 0;
	}

	f->view = view;

	/* TASK433: a model keeps its bounce, the live returned light is the world's alone */
	if (live_view)
	{
		f->view.bounce[0] = live_bounce;
	}

	/* nor does it take the head room, which rm_rtexp_tone took out of the world's light before */
	if (toned)
	{
		rm_rtdir_view_adapt(&f->view, MTL_RTEXP_HEAD);
	}

	/* and the air takes the view without what the brightness and the live light changed */
	f->plain = f->view;
	rmb_rtdir_room(&f->plain);   /* TASK455 */
	f->bright = 1.0f;

	if (plain_set)
	{
		f->plain.exposure = plain_exposure;
		memcpy(f->plain.sun, plain_sun, sizeof(plain_sun));
		f->bright = plain_bright;
	}

	f->styles = styles;
	f->dlights = dlights;
	f->vis = t_vis;
	f->atlas = (atlas && (atlas.textureType == MTLTextureType2DArray)) ? atlas : white_arr;
	f->lights = lights;
	f->grid = grid;
	f->selftab = selftab;
	f->tile = tile;
	f->brec = brec;

	/*
	 * TASK191 slice 4: this view's accumulation, after its swap (hist_cur is
	 * the history it wrote), set by rmb_rtdir_accumulate on every view that
	 * traced (rmb_rtdir_fx_trace)
	 */
	{
		const int acc = acc_view && t_acc && t_hist[0] && t_hist[1] && t_key[0] && t_key[1];

		f->hist_in = acc ? t_hist[1 - hist_cur] : nil;
		f->key_in = acc ? t_key[1 - hist_cur] : nil;
		f->hist_out = acc ? t_hist[hist_cur] : nil;
		f->key_out = acc ? t_key[hist_cur] : nil;
		f->acc = acc ? (shown ? shown : (toned ? t_tone : t_acc)) : nil;   /* the light the resolve reads */
		f->tview = tbound;
	}

	return 1;
}
