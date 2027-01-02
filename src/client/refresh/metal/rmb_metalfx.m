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
 * The MetalFX scalers of ref_metal's 3D view (TASK111; decision 0011;
 * header/rm_metalfx.h). MetalFX is weak-linked: where its classes are
 * missing every mode reads as unsupported. The scaler runs at the seam
 * of the G-buffer contract (rmb_gbuf_view_end): after the 3D view, drawn
 * at the input size into the render-size colour target, and in place of
 * the bilinear stretch into the frame. Its output goes to a target of
 * the world view's rectangle, copied into the frame at that rectangle.
 * Nothing here is made while every mode is off. On r_hdr's float16 path
 * (TASK196, HD4) the colour in, the output and its target are
 * RGBA16Float, as the view and the frame are, and the spatial scaler
 * takes its hdr mode; a scaler the GPU will not make in that format
 * leaves MetalFX off with a note (RM_FX_NOTE_HDR), and a toggle of
 * r_hdr remakes the scaler in the new format.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#include <TargetConditionals.h>

/* the iOS, tvOS and visionOS simulator SDKs have no MetalFX: there the back end is stubs (end of file) */
#if __has_include(<MetalFX/MetalFX.h>)
#define RMB_HAVE_METALFX 1
#import <MetalFX/MetalFX.h>
#endif

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rm_metalfx.h"
#include "header/rm_dust.h"
#include "header/rm_burst.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_metalfx.m is written for ARC: compile it with -fobjc-arc"
#endif

#ifdef RMB_HAVE_METALFX

extern id<MTLDevice> rmb_device;
extern id<MTLCommandQueue> rmb_queue;
extern rmb_stats_t rmb_counts;

/* the formats of the G-buffer contract: the render-size colour target and the frame (stock), the depth and motion */
#define RMB_FX_COLOR MTLPixelFormatBGRA8Unorm
#define RMB_FX_DEPTH MTLPixelFormatDepth32Float
#define RMB_FX_MOTION MTLPixelFormatRG16Float
/* TASK113 slice 2: the denoised scaler's normal, diffuse and specular albedo and roughness, made from the G-buffer's each view */
#define RMB_FX_DN_RGBA MTLPixelFormatRGBA16Float
#define RMB_FX_DN_ROUGH MTLPixelFormatR16Float

static id<MTLFXSpatialScaler> fx_spatial;
static id<MTLFXTemporalScaler> fx_temporal;
/* macOS 26's type, for a lower deployment target (FIX356): a protocol named as a type needs no symbol of the system,
 * and the scaler is made behind rmb_fx_make's @available alone, so this is nil on an older system, as every use tests */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
static id<MTLFXTemporalDenoisedScaler> fx_denoised;
#pragma clang diagnostic pop
static id<MTLTexture> fx_out;       /* the output, the world view's rectangle */
/* the denoised scaler's inputs at the render size, written by rm_fx_dn_inputs (rm_gbuf.metal) before each encode */
static id<MTLTexture> fx_dn_normal, fx_dn_albedo, fx_dn_rough, fx_dn_spec;
static id<MTLComputePipelineState> fx_dn_pipe;
static int fx_dn_pipe_bad;          /* the kernel could not be made: not tried again until rmb_fx_release */
static float fx_world[16], fx_proj[16];   /* the view's modelview and unjittered projection (rmb_fx_set_camera) */
static int fx_cam;
static id<MTLTexture> fx_gb_normal, fx_gb_albedo;   /* the view's G-buffer (rmb_fx_set_gbuffer), dropped after the encode */
/* TASK450: the materials of a view whose monitors' glass mirrors (rmb_fx_set_glass), dropped after the encode */
static id<MTLTexture> fx_gb_glass;
static id<MTLComputePipelineState> fx_dn_glass_pipe;   /* rm_fx_dn_inputs_glass, made at the first such view */
static int fx_dn_glass_bad;
/* FIX584: the screen's blend of the view being drawn, which waits for the denoised scaler, and its draw over the frame */
static float fx_blend[4];
static int fx_blend_waits;
static id<MTLRenderPipelineState> fx_blend_pipe;
static int fx_blend_bad;            /* the pipeline could not be made: not tried again until rmb_fx_release */
static int fx_mode;                 /* the mode of the scaler made, 0 for none */
static MTLPixelFormat fx_fmt;       /* its colour and output format, the view's and the frame's (rmb_fx_color) */
static MTLPixelFormat fx_asked_fmt; /* the format of the last rmb_fx_prepare: a change forgets the refusals */
static rm_fx_size_t fx_size;
static int fx_ready;                /* prepared for the view being drawn */
static rm_fx_refusal_t fx_refusal;  /* the last scaler that could not be made */
static int fx_note;                 /* RM_FX_NOTE_* for the engine to print (rmb_fx_note) */
static int fx_note_mode;
static rm_fx_size_t fx_note_size;
static float fx_jx, fx_jy;
static int fx_reset;
static int fx_timing;
static _Atomic double fx_ms = -1.0;
/* a test seam (TASK196 HD4): tests/metal/rmb_cs_probe.m, which includes this file, sets it to refuse every scaler */
static int fx_refuse;

/* the colour format of the 3D view's target and of the frame: RGBA16Float on r_hdr's float16 path */
static MTLPixelFormat
rmb_fx_color(void)
{
	return (MTLPixelFormat)rm_hdr_format(rmb_hdr_on());
}

unsigned
rmb_fx_support(void)
{
	unsigned has = RM_FX_HAS(RM_FX_OFF);

	if (!rmb_device)
	{
		return has;
	}

	if (@available(macOS 13.0, iOS 16.0, tvOS 27.1, *))
	{
		if ([MTLFXSpatialScalerDescriptor class] && [MTLFXSpatialScalerDescriptor supportsDevice:rmb_device])
		{
			has |= RM_FX_HAS(RM_FX_SPATIAL);
		}

		if ([MTLFXTemporalScalerDescriptor class] && [MTLFXTemporalScalerDescriptor supportsDevice:rmb_device])
		{
			has |= RM_FX_HAS(RM_FX_TEMPORAL);
		}
	}

	if (@available(macOS 26.0, iOS 26.0, tvOS 27.1, *))
	{
		if ([MTLFXTemporalDenoisedScalerDescriptor class] &&
			[MTLFXTemporalDenoisedScalerDescriptor supportsDevice:rmb_device])
		{
			has |= RM_FX_HAS(RM_FX_DENOISED);
		}

		if ([MTLFXFrameInterpolatorDescriptor class] && [MTLFXFrameInterpolatorDescriptor supportsDevice:rmb_device])
		{
			has |= RM_FX_HAS_INTERP;
		}
	}

	return has;
}

float
rmb_fx_max_ratio(int mode)
{
	if (!rmb_device)
	{
		return RM_FX_RATIO_MAX;
	}

	if (mode == RM_FX_TEMPORAL)
	{
		if (@available(macOS 14.0, iOS 17.0, tvOS 27.1, *))
		{
			if ([MTLFXTemporalScalerDescriptor class])
			{
				return [MTLFXTemporalScalerDescriptor supportedInputContentMaxScaleForDevice:rmb_device];
			}
		}
	}

	if (mode == RM_FX_DENOISED)
	{
		if (@available(macOS 26.0, iOS 26.0, tvOS 27.1, *))
		{
			if ([MTLFXTemporalDenoisedScalerDescriptor class])
			{
				return [MTLFXTemporalDenoisedScalerDescriptor supportedInputContentMaxScaleForDevice:rmb_device];
			}
		}
	}

	return RM_FX_RATIO_MAX;
}

/* the engine prints it: once for each mode and size, as the callers see to */
static void
rmb_fx_tell(int note, int mode, const rm_fx_size_t *s)
{
	fx_note = note;
	fx_note_mode = mode;
	fx_note_size = *s;
}

int
rmb_fx_note(int *mode, rm_fx_size_t *s)
{
	const int note = fx_note;

	*mode = fx_note_mode;
	*s = fx_note_size;
	fx_note = RM_FX_NOTE_NONE;
	return note;
}

/* the denoised scaler's four input targets */
static void
rmb_fx_dn_free(void)
{
	__strong id<MTLTexture> *slots[4] = { &fx_dn_normal, &fx_dn_albedo, &fx_dn_rough, &fx_dn_spec };
	int i;

	for (i = 0; i < 4; i++)
	{
		if (*slots[i])
		{
			*slots[i] = nil;
			rmb_ledger_note(RM_OBJ_FX, 0);
		}
	}
}

/* a render-size input target of the denoised scaler: private, with the usage the scaler asks and the kernel's write */
static id<MTLTexture>
rmb_fx_dn_tex(MTLPixelFormat f, MTLTextureUsage usage, const rm_fx_size_t *s)
{
	MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
			width:(NSUInteger)s->iw height:(NSUInteger)s->ih mipmapped:NO];
	id<MTLTexture> tex;

	t.storageMode = MTLStorageModePrivate;
	t.usage = usage | MTLTextureUsageShaderWrite;
	tex = [rmb_device newTextureWithDescriptor:t];

	if (tex)
	{
		rmb_ledger_note(RM_OBJ_FX, 1);
	}

	return tex;
}

/* frees the scaler and its output target; the refusal memo is kept */
static void
rmb_fx_free(void)
{
	@autoreleasepool
	{
		if (fx_spatial)
		{
			fx_spatial = nil;
			rmb_ledger_note(RM_OBJ_FX, 0);
		}

		if (fx_temporal)
		{
			fx_temporal = nil;
			rmb_ledger_note(RM_OBJ_FX, 0);
		}

		if (fx_denoised)
		{
			fx_denoised = nil;
			rmb_ledger_note(RM_OBJ_FX, 0);
		}

		rmb_fx_dn_free();

		if (fx_out)
		{
			fx_out = nil;
			rmb_ledger_note(RM_OBJ_FX, 0);
		}
	}

	fx_mode = 0;
	fx_fmt = MTLPixelFormatInvalid;
	fx_ready = 0;
	memset(&fx_size, 0, sizeof(fx_size));
}

void
rmb_fx_set_camera(const float *world, const float *proj)
{
	int c;

	memcpy(fx_world, world, sizeof(fx_world));
	memcpy(fx_proj, proj, sizeof(fx_proj));

	/* the depth attachment holds clip z in 0 to 1 (mtl_gl_clip_z): row 2 of the projection becomes (row 2 + row 3) / 2 */
	for (c = 0; c < 4; c++)
	{
		fx_proj[c * 4 + 2] = 0.5f * (fx_proj[c * 4 + 2] + fx_proj[c * 4 + 3]);
	}

	fx_cam = 1;
}

void
rmb_fx_set_gbuffer(id<MTLTexture> normal, id<MTLTexture> albedo)
{
	fx_gb_normal = normal;
	fx_gb_albedo = albedo;
}

void
rmb_fx_set_glass(id<MTLTexture> material)
{
	fx_gb_glass = material;
}

void
rmb_fx_release(void)
{
	rmb_fx_free();
	fx_dn_pipe = nil;
	fx_dn_pipe_bad = 0;
	fx_dn_glass_pipe = nil;
	fx_dn_glass_bad = 0;
	fx_gb_normal = fx_gb_albedo = nil;
	fx_gb_glass = nil;
	fx_blend_waits = 0;

	if (fx_blend_pipe)
	{
		fx_blend_pipe = nil;
		rmb_ledger_note(RM_OBJ_STATE, 0);
	}

	fx_blend_bad = 0;
	rm_fx_refusal_clear(&fx_refusal);
	fx_note = RM_FX_NOTE_NONE;
}

/* the blend of R_PolyBlend's draw (RM_PIPE_COLOR_BLEND), over the frame alone: no depth, no motion */
static int
rmb_fx_blend_made(void)
{
	if (!fx_blend_pipe && !fx_blend_bad)
	{
		@autoreleasepool
		{
			MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
			NSError *e = nil;

			d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_color"];
			d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_color"];
			d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
			d.colorAttachments[0].blendingEnabled = YES;
			d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
			d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorSourceAlpha;
			d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
			d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
			fx_blend_pipe = (d.vertexFunction && d.fragmentFunction) ? rmb_new_render_pipe(d, &e) : nil;

			if (fx_blend_pipe)
			{
				rmb_ledger_note(RM_OBJ_STATE, 1);
				rmb_counts.pipelines++;
			}
			else
			{
				fx_blend_bad = 1;
				fprintf(stderr, "ref_metal: metalfx: a hit's colour stays in the small view, where the denoiser spoils it: its pipeline was not built\n");
			}
		}
	}

	return fx_blend_pipe != nil;
}

int
rmb_fx_blend_late(const float *rgba)
{
	if (!fx_ready || (fx_mode != RM_FX_DENOISED) || !rmb_fx_blend_made())
	{
		return 0;
	}

	memcpy(fx_blend, rgba, sizeof(fx_blend));
	fx_blend_waits = 1;
	return 1;
}

/* the blend that waits, over rect of the frame and nothing beside it */
static void
rmb_fx_blend_draw(id<MTLTexture> frame, const float *rect)
{
	static const float corner[4][4] = { { -1, -1, 0, 1 }, { 1, -1, 0, 1 }, { -1, 1, 0, 1 }, { 1, 1, 0, 1 } };
	struct { float mvp[16], color[4]; } u;   /* rm_shaders.metal's rm_uniforms3d */
	MTLRenderPassDescriptor *rp;
	id<MTLRenderCommandEncoder> enc;
	int i;

	if (!fx_blend_waits)
	{
		return;
	}

	fx_blend_waits = 0;
	memset(&u, 0, sizeof(u));

	for (i = 0; i < 4; i++)
	{
		u.mvp[i * 5] = 1.0f;
		u.color[i] = fx_blend[i];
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

	if (rmb_fmt_bind(enc, fx_blend_pipe))
	{
		[enc setViewport:(MTLViewport){ rect[0], rect[1], rect[2], rect[3], 0.0, 1.0 }];
		[enc setVertexBytes:corner length:sizeof(corner) atIndex:0];
		[enc setVertexBytes:&u length:sizeof(u) atIndex:1];
		[enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
		rmb_counts.draws++;
	}

	rmb_frame_close_pass();
}

/* the scaler of mode at s with colour format f, and its output target; 0, with nothing kept, when one cannot be made */
static int
rmb_fx_make(int mode, const rm_fx_size_t *s, MTLPixelFormat f)
{
	MTLTextureUsage out_usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;

	if (mode == RM_FX_SPATIAL)
	{
		if (@available(macOS 13.0, iOS 16.0, tvOS 27.1, *))
		{
			MTLFXSpatialScalerDescriptor *d = [MTLFXSpatialScalerDescriptor new];

			d.colorTextureFormat = f;
			d.outputTextureFormat = f;
			d.inputWidth = (NSUInteger)s->iw;
			d.inputHeight = (NSUInteger)s->ih;
			d.outputWidth = (NSUInteger)s->ow;
			d.outputHeight = (NSUInteger)s->oh;
			/* the stock 8-bit colour is display-referred; float16's is linear and goes above white (plan 2.7) */
			d.colorProcessingMode = (f == RMB_FX_COLOR) ? MTLFXSpatialScalerColorProcessingModePerceptual :
				MTLFXSpatialScalerColorProcessingModeHDR;
			fx_spatial = fx_refuse ? nil : [d newSpatialScalerWithDevice:rmb_device];

			if (fx_spatial)
			{
				rmb_ledger_note(RM_OBJ_FX, 1);
				out_usage |= fx_spatial.outputTextureUsage;
			}
		}
	}
	else if (mode == RM_FX_TEMPORAL)
	{
		if (@available(macOS 13.0, iOS 16.0, tvOS 27.1, *))
		{
			MTLFXTemporalScalerDescriptor *d = [MTLFXTemporalScalerDescriptor new];

			d.colorTextureFormat = f;
			d.depthTextureFormat = RMB_FX_DEPTH;
			d.motionTextureFormat = RMB_FX_MOTION;
			d.outputTextureFormat = f;   /* the temporal output follows the frame */
			d.inputWidth = (NSUInteger)s->iw;
			d.inputHeight = (NSUInteger)s->ih;
			d.outputWidth = (NSUInteger)s->ow;
			d.outputHeight = (NSUInteger)s->oh;
			/* fixed exposure (design section 2), under r_hdr 1 too: the view is not exposure-scaled (plan 2.7) */
			d.autoExposureEnabled = NO;
			fx_temporal = fx_refuse ? nil : [d newTemporalScalerWithDevice:rmb_device];

			if (fx_temporal)
			{
				rmb_ledger_note(RM_OBJ_FX, 1);
				out_usage |= fx_temporal.outputTextureUsage;
			}
		}
	}

	else if (mode == RM_FX_DENOISED)
	{
		if (@available(macOS 26.0, iOS 26.0, tvOS 27.1, *))
		{
			MTLFXTemporalDenoisedScalerDescriptor *d = [MTLFXTemporalDenoisedScalerDescriptor new];

			d.colorTextureFormat = f;
			d.depthTextureFormat = RMB_FX_DEPTH;
			d.motionTextureFormat = RMB_FX_MOTION;
			d.diffuseAlbedoTextureFormat = RMB_FX_DN_RGBA;
			d.specularAlbedoTextureFormat = RMB_FX_DN_RGBA;
			d.normalTextureFormat = RMB_FX_DN_RGBA;
			d.roughnessTextureFormat = RMB_FX_DN_ROUGH;
			d.outputTextureFormat = f;
			d.inputWidth = (NSUInteger)s->iw;
			d.inputHeight = (NSUInteger)s->ih;
			d.outputWidth = (NSUInteger)s->ow;
			d.outputHeight = (NSUInteger)s->oh;
			d.autoExposureEnabled = NO;   /* fixed exposure, as the temporal scaler */
			fx_denoised = fx_refuse ? nil : [d newTemporalDenoisedScalerWithDevice:rmb_device];

			if (fx_denoised)
			{
				rmb_ledger_note(RM_OBJ_FX, 1);
				out_usage |= fx_denoised.outputTextureUsage;
				fx_dn_normal = rmb_fx_dn_tex(RMB_FX_DN_RGBA, fx_denoised.normalTextureUsage, s);
				fx_dn_albedo = rmb_fx_dn_tex(RMB_FX_DN_RGBA, fx_denoised.diffuseAlbedoTextureUsage, s);
				fx_dn_rough = rmb_fx_dn_tex(RMB_FX_DN_ROUGH, fx_denoised.roughnessTextureUsage, s);
				fx_dn_spec = rmb_fx_dn_tex(RMB_FX_DN_RGBA, fx_denoised.specularAlbedoTextureUsage, s);

				if (!fx_dn_normal || !fx_dn_albedo || !fx_dn_rough || !fx_dn_spec)
				{
					rmb_fx_free();
					return 0;
				}
			}
		}
	}

	if (!fx_spatial && !fx_temporal && !fx_denoised)
	{
		return 0;
	}

	{
		MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
				width:(NSUInteger)s->ow height:(NSUInteger)s->oh mipmapped:NO];

		t.storageMode = MTLStorageModePrivate;
		t.usage = out_usage;
		fx_out = [rmb_device newTextureWithDescriptor:t];
	}

	if (!fx_out)
	{
		rmb_fx_free();
		return 0;
	}

	rmb_ledger_note(RM_OBJ_FX, 1);
	fx_mode = mode;
	fx_fmt = f;
	fx_size = *s;
	return 1;
}

int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	const MTLPixelFormat f = rmb_fx_color();

	fx_ready = 0;

	/* r_hdr toggled (TASK196 HD4): a scaler refused in the other format is tried again in this one */
	if (f != fx_asked_fmt)
	{
		fx_asked_fmt = f;
		rm_fx_refusal_clear(&fx_refusal);
	}

	if ((mode != RM_FX_SPATIAL) && (mode != RM_FX_TEMPORAL) && (mode != RM_FX_DENOISED))
	{
		if (fx_mode)
		{
			rmb_fx_free();
		}

		/* a mode turned off: the next one is tried again */
		rm_fx_refusal_clear(&fx_refusal);
		return 0;
	}

	/* a scaler of the other format is never kept: its output is not the frame's format (r_hdr toggled) */
	if ((mode != fx_mode) || !rm_fx_same_size(s, &fx_size) || (f != fx_fmt))
	{
		/* a scaler refused before in this mode and at these sizes is not tried again */
		const int was_refused = rm_fx_refused(&fx_refusal, mode, s);

		rmb_fx_free();

		if (was_refused)
		{
			return 0;
		}

		@autoreleasepool
		{
			if (!rmb_fx_make(mode, s, f))
			{
				/* told once for each mode, size and format; the view is stretched as without a scaler */
				rm_fx_refuse(&fx_refusal, mode, s);
				rmb_fx_tell(rm_hdr_fx_note((int)f), mode, s);
				return 0;
			}
		}

		/* a scaler made anew has no history */
		reset = 1;
	}

	fx_jx = jx;
	fx_jy = jy;
	fx_reset = reset != 0;
	fx_ready = 1;
	return 1;
}

int
rmb_fx_ready(void)
{
	return fx_ready;
}

void
rmb_fx_unready(void)
{
	fx_ready = 0;
	fx_blend_waits = 0;   /* FIX584: none is left from an earlier view, whose end never came */
}

int
rmb_fx_held(void)
{
	return fx_mode;
}

void
rmb_fx_set_timing(int on)
{
	fx_timing = on != 0;
}

double
rmb_fx_gpu_ms(void)
{
	return atomic_load(&fx_ms);
}

/* the texture has the usage the scaler needs and is at least w x h of format f */
static int
rmb_fx_fits(id<MTLTexture> t, MTLTextureUsage need, MTLPixelFormat f, int w, int h)
{
	return t && ((t.usage & need) == need) && (t.pixelFormat == f) && (t.width >= (NSUInteger)w) &&
		(t.height >= (NSUInteger)h);
}

/* the denoised scaler's kernel (rm_fx_dn_inputs, rm_gbuf.metal), made once; 0 when it cannot be */
static int
rmb_fx_dn_kernel(void)
{
	if (fx_dn_pipe)
	{
		return 1;
	}

	if (fx_dn_pipe_bad || !rmb_library())
	{
		return 0;
	}

	{
		NSError *e = nil;
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_fx_dn_inputs"];

		fx_dn_pipe = k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil;
	}

	if (!fx_dn_pipe)
	{
		fx_dn_pipe_bad = 1;
		fprintf(stderr, "ref_metal: metalfx: no denoised scaler input kernel\n");
	}

	return fx_dn_pipe != nil;
}

/* the texture is exactly w x h (the denoised scaler has no content size: its inputs are the render size) */
static int
rmb_fx_exact(id<MTLTexture> t, MTLTextureUsage need, MTLPixelFormat f, int w, int h)
{
	return rmb_fx_fits(t, need, f, w, h) && (t.width == (NSUInteger)w) && (t.height == (NSUInteger)h);
}

/*
 * TASK450: the kernel for a view whose monitors' glass mirrors (rm_fx_dn_inputs_glass), or nil: no such view, textures
 * that it cannot read at the render size, or a kernel that could not be made (told once; the plain kernel then runs)
 */
static id<MTLComputePipelineState>
rmb_fx_dn_glass(const rm_fx_size_t *s, id<MTLTexture> color)
{
	if (!fx_gb_glass || !color || !rmb_fx_exact(fx_gb_glass, MTLTextureUsageShaderRead, MTLPixelFormatR8Uint, s->iw, s->ih) ||
		!rmb_fx_exact(color, MTLTextureUsageShaderRead, color.pixelFormat, s->iw, s->ih))
	{
		return nil;
	}

	if (!fx_dn_glass_pipe && !fx_dn_glass_bad)
	{
		NSError *e = nil;
		id<MTLFunction> k = [rmb_library() newFunctionWithName:@"rm_fx_dn_inputs_glass"];

		fx_dn_glass_pipe = k ? [rmb_device newComputePipelineStateWithFunction:k error:&e] : nil;

		if (!fx_dn_glass_pipe)
		{
			fx_dn_glass_bad = 1;
			fprintf(stderr, "ref_metal: r_rt_glass: the denoised scaler has no kernel for the glass: the signs in it may be tinted\n");
		}
	}

	return fx_dn_glass_pipe;
}

/* the kernel: the G-buffer's normal and albedo, and the view's colour where something see-through lies over them, into the scaler's four inputs, with the constant roughness and specular albedo */
static void
rmb_fx_dn_encode(id<MTLCommandBuffer> cmd, const rm_fx_size_t *s, id<MTLTexture> color)
{
	id<MTLComputeCommandEncoder> ce = [cmd computeCommandEncoder];
	id<MTLComputePipelineState> glass = rmb_fx_dn_glass(s, color);
	id<MTLComputePipelineState> pipe = glass ? glass : fx_dn_pipe;
	const NSUInteger tw = pipe.threadExecutionWidth;
	const NSUInteger th = pipe.maxTotalThreadsPerThreadgroup / tw;

	[ce setComputePipelineState:pipe];

	if (glass)
	{
		[ce setTexture:fx_gb_glass atIndex:6];
	}

	[ce setTexture:color atIndex:7];

	fx_gb_glass = nil;
	[ce setTexture:fx_gb_normal atIndex:0];
	[ce setTexture:fx_gb_albedo atIndex:1];
	[ce setTexture:fx_dn_normal atIndex:2];
	[ce setTexture:fx_dn_albedo atIndex:3];
	[ce setTexture:fx_dn_rough atIndex:4];
	[ce setTexture:fx_dn_spec atIndex:5];
	[ce dispatchThreads:MTLSizeMake((NSUInteger)s->iw, (NSUInteger)s->ih, 1) threadsPerThreadgroup:MTLSizeMake(tw, th, 1)];
	[ce endEncoding];
}

int
rmb_fx_upscale(id<MTLTexture> color, id<MTLTexture> depth, id<MTLTexture> motion, id<MTLTexture> frame)
{
	unsigned long serial = 0;
	id<MTLCommandBuffer> cmd, fcmd;
	const rm_fx_size_t *s = &fx_size;
	int ok = 0;

	if (!fx_ready)
	{
		return 0;
	}

	fx_ready = 0;

	/* the scaler's format is the path's, the frame's and the view's, or nothing is bound (a toggle of r_hdr between) */
	if (!frame || (fx_fmt != rmb_fx_color()) || (frame.pixelFormat != fx_fmt) || ((NSUInteger)(s->ox + s->ow) > frame.width) ||
		((NSUInteger)(s->oy + s->oh) > frame.height))
	{
		return 0;
	}

	@autoreleasepool
	{
		if (fx_spatial)
		{
			ok = rmb_fx_fits(color, fx_spatial.colorTextureUsage, fx_fmt, s->iw, s->ih);
		}
		else if (fx_temporal)
		{
			ok = rmb_fx_fits(color, fx_temporal.colorTextureUsage, fx_fmt, s->iw, s->ih) &&
				rmb_fx_fits(depth, fx_temporal.depthTextureUsage, RMB_FX_DEPTH, s->iw, s->ih) &&
				rmb_fx_fits(motion, fx_temporal.motionTextureUsage, RMB_FX_MOTION, s->iw, s->ih);
		}
		else if (fx_denoised)
		{
			/* the G-buffer's normal (rgb10a2) and albedo (rgba8) are of the render size: a view without them is refused */
			ok = rmb_fx_exact(color, fx_denoised.colorTextureUsage, fx_fmt, s->iw, s->ih) &&
				rmb_fx_exact(depth, fx_denoised.depthTextureUsage, RMB_FX_DEPTH, s->iw, s->ih) &&
				rmb_fx_exact(motion, fx_denoised.motionTextureUsage, RMB_FX_MOTION, s->iw, s->ih) &&
				rmb_fx_exact(fx_gb_normal, MTLTextureUsageShaderRead, MTLPixelFormatRGB10A2Unorm, s->iw, s->ih) &&
				rmb_fx_exact(fx_gb_albedo, MTLTextureUsageShaderRead, MTLPixelFormatRGBA8Unorm, s->iw, s->ih) &&
				fx_cam && rmb_fx_dn_kernel();
		}

		if (!ok)
		{
			/* told once for each mode and size: the scaler is dropped and refused at them */
			rmb_fx_tell(RM_FX_NOTE_UNFIT, fx_mode, s);
			rm_fx_refuse(&fx_refusal, fx_mode, s);
			rmb_fx_free();
			return 0;
		}

		/* timed (metal_stats): the scaler alone in a command buffer, between the frame's two parts */
		cmd = nil;

		if (fx_timing && rmb_frame_cut())
		{
			cmd = [rmb_queue commandBuffer];
		}

		fcmd = rmb_frame_compute(&serial);

		if (!fcmd)
		{
			return 0;
		}

		if (!cmd)
		{
			cmd = fcmd;
		}

		if (fx_denoised)
		{
			rmb_fx_dn_encode(cmd, s, color);   /* the view: FIX584, and TASK450 for the glass's pixels */
		}

		if (fx_spatial)
		{
			fx_spatial.colorTexture = color;
			fx_spatial.outputTexture = fx_out;
			fx_spatial.inputContentWidth = (NSUInteger)s->iw;
			fx_spatial.inputContentHeight = (NSUInteger)s->ih;
			[fx_spatial encodeToCommandBuffer:cmd];
		}
		else if (fx_denoised)
		{
			simd_float4x4 w, p;
			int c, r;

			for (c = 0; c < 4; c++)
			{
				for (r = 0; r < 4; r++)
				{
					w.columns[c][r] = fx_world[c * 4 + r];
					p.columns[c][r] = fx_proj[c * 4 + r];
				}
			}

			fx_denoised.colorTexture = color;
			fx_denoised.depthTexture = depth;
			fx_denoised.motionTexture = motion;
			fx_denoised.normalTexture = fx_dn_normal;
			fx_denoised.diffuseAlbedoTexture = fx_dn_albedo;
			fx_denoised.specularAlbedoTexture = fx_dn_spec;
			fx_denoised.roughnessTexture = fx_dn_rough;
			fx_denoised.outputTexture = fx_out;
			fx_denoised.jitterOffsetX = fx_jx;
			fx_denoised.jitterOffsetY = fx_jy;
			/* the G-buffer contract: render-size pixels, previous minus current, +y down; depth not reversed */
			fx_denoised.motionVectorScaleX = 1.0f;
			fx_denoised.motionVectorScaleY = 1.0f;
			fx_denoised.depthReversed = NO;
			fx_denoised.preExposure = 1.0f;
			fx_denoised.worldToViewMatrix = w;
			fx_denoised.viewToClipMatrix = p;
			fx_denoised.shouldResetHistory = fx_reset ? YES : NO;
			[fx_denoised encodeToCommandBuffer:cmd];
		}
		else
		{
			fx_temporal.colorTexture = color;
			fx_temporal.depthTexture = depth;
			fx_temporal.motionTexture = motion;
			fx_temporal.outputTexture = fx_out;
			fx_temporal.inputContentWidth = (NSUInteger)s->iw;
			fx_temporal.inputContentHeight = (NSUInteger)s->ih;
			fx_temporal.jitterOffsetX = fx_jx;
			fx_temporal.jitterOffsetY = fx_jy;
			/* the G-buffer contract: render-size pixels, previous minus current, +y down; depth not reversed */
			fx_temporal.motionVectorScaleX = 1.0f;
			fx_temporal.motionVectorScaleY = 1.0f;
			fx_temporal.depthReversed = NO;
			fx_temporal.preExposure = 1.0f;   /* the view is not exposure-scaled, under r_hdr 1 too */
			fx_temporal.reset = fx_reset ? YES : NO;
			[fx_temporal encodeToCommandBuffer:cmd];
		}

		if (cmd != fcmd)
		{
			cmd.label = @"ref_metal metalfx";
			rmb_watch(cmd);
			[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
				if (b.status == MTLCommandBufferStatusCompleted)
				{
					atomic_store(&fx_ms, (b.GPUEndTime - b.GPUStartTime) * 1000.0);
				}
			}];
			[cmd commit];
		}

		/* the output into the frame at the world view's rectangle */
		{
			id<MTLBlitCommandEncoder> blit = [fcmd blitCommandEncoder];

			if (!blit)
			{
				return 0;
			}

			[blit copyFromTexture:fx_out sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
					sourceSize:MTLSizeMake((NSUInteger)s->ow, (NSUInteger)s->oh, 1)
					toTexture:frame destinationSlice:0 destinationLevel:0
					destinationOrigin:MTLOriginMake((NSUInteger)s->ox, (NSUInteger)s->oy, 0)];
			[blit endEncoding];
		}

		/* TASK443: the dust that the denoiser would have put out */
		if (fx_denoised)
		{
			const float rect[4] = { (float)s->ox, (float)s->oy, (float)s->ow, (float)s->oh };

			rmb_dust_fx_late(frame, depth, rect, fx_jx, fx_jy);
			/* FIX584: and the screen's blend, which it would have taken for a light that the surfaces send back */
			rmb_fx_blend_draw(frame, rect);
			/* TASK457: and the fire, which it would have taken for the wall's light; over the blend, which its colour holds (rm_burst.c) */
			rmb_burst_fx_late(frame, depth, rect, fx_jx, fx_jy);
		}
	}

	return 1;
}

/*
 * I2 of the last review of TASK457: rmb_fx_upscale gave 0 for a view whose
 * specks, blend and fire were handed on to it (its format changed, its inputs did
 * not fit, no command buffer), and the caller stretched the view into rect
 * of the frame in the scaler's place. They are drawn over that, the fire
 * over the specks as in the view, and no jitter is taken out: the stretched
 * view has it. Where the fire cannot be drawn the model is, and where the
 * scaler cannot the fire still is: never nothing (rm_burst.c). Nothing
 * waits, and nothing is drawn, where no scaler was ready for the view.
 */
void
rmb_fx_unscaled(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect)
{
	@autoreleasepool
	{
		rmb_dust_fx_late(frame, depth, rect, 0.0f, 0.0f);
		rmb_fx_blend_draw(frame, rect);   /* FIX584 */
		rmb_burst_fx_late(frame, depth, rect, 0.0f, 0.0f);
	}
}

#else /* no MetalFX in this SDK: every mode reads as unsupported, as on a Mac without MetalFX (decision 0011) */

unsigned
rmb_fx_support(void)
{
	return RM_FX_HAS(RM_FX_OFF);
}

float
rmb_fx_max_ratio(int mode)
{
	(void)mode;
	return RM_FX_RATIO_MAX;
}

int
rmb_fx_prepare(int mode, const rm_fx_size_t *s, float jx, float jy, int reset)
{
	(void)mode;
	(void)s;
	(void)jx;
	(void)jy;
	(void)reset;
	return 0;
}

int
rmb_fx_ready(void)
{
	return 0;
}

void
rmb_fx_unready(void)
{
}

int
rmb_fx_blend_late(const float *rgba)
{
	(void)rgba;
	return 0;
}

int
rmb_fx_held(void)
{
	return 0;
}

int
rmb_fx_note(int *mode, rm_fx_size_t *s)
{
	*mode = RM_FX_OFF;
	memset(s, 0, sizeof(*s));
	return RM_FX_NOTE_NONE;
}

void
rmb_fx_set_timing(int on)
{
	(void)on;
}

double
rmb_fx_gpu_ms(void)
{
	return -1.0;
}

void
rmb_fx_release(void)
{
}

void
rmb_fx_set_camera(const float *world, const float *proj)
{
	(void)world;
	(void)proj;
}

void
rmb_fx_set_gbuffer(id<MTLTexture> normal, id<MTLTexture> albedo)
{
	(void)normal;
	(void)albedo;
}

void
rmb_fx_set_glass(id<MTLTexture> material)
{
	(void)material;
}

int
rmb_fx_upscale(id<MTLTexture> color, id<MTLTexture> depth, id<MTLTexture> motion, id<MTLTexture> frame)
{
	(void)color;
	(void)depth;
	(void)motion;
	(void)frame;
	return 0;
}

void
rmb_fx_unscaled(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect)
{
	(void)frame;
	(void)depth;
	(void)rect;
}

#endif /* RMB_HAVE_METALFX */
