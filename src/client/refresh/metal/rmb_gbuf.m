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
 * ref_metal's G-buffer (RT2, TASK54; docs/plans/metal-raytracing-design.md,
 * section 3): the attachments at the render size, the pipelines of the
 * raster and of the forward pass with a motion vector, the passes of a
 * MOTION or GBUFFER view (header/rm_gbuf.h), the lighting resolve and the
 * copy of a render-size view into the frame. The stock 3D pass and its
 * pipelines (rmb_encode.m, rmb_resource.m) are not changed: a draw asks
 * rmb_gbuf_pipe3d for its pipeline, which is the stock one outside these
 * passes, and rmb_gbuf_bind_* for the G-buffer's extra bindings.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rm_gbuf.h"
#include "header/rm_rtfx.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_rts_math.h"   /* mtl_rts_gb_tag: the surface attachment's names (TASK131) */
#include "common/mtl_iq_math.h"    /* TASK110 slice 3a: the forward marks of the region view */
#include "common/mtl_refract_math.h"   /* TASK439: the kinds of a face that bends */
#include "header/rm_metalfx.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_gbuf.m is written for ARC: compile it with -fobjc-arc"
#endif

_Static_assert(sizeof(rm_gb_avx_t) == 32, "rm_gbuf.metal's rm_gb_avx, 32 bytes");
_Static_assert(sizeof(rm_gb_uniforms_t) == 208, "rm_gbuf.metal's rm_uniforms_mv, 208 bytes");
_Static_assert(sizeof(rm_detail_t) == 352, "rm_gbuf.metal's rm_detail, 352 bytes");
_Static_assert(sizeof(rm_gb_resolve_t) == 16, "rm_uniforms_resolve's 16 bytes (rm_gbuf.metal, rm_rtshadow.metal)");

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;
extern rmb_stats_t rmb_counts;

/* the attachments, kept across frames and made again for another size or path */
static id<MTLTexture> t_depth, t_stencil, t_normal, t_material, t_motion, t_light, t_albedo, t_rcolor;
static id<MTLTexture> t_glow_mv;   /* TASK425: what the sources' pass writes its motion into, never read */
static __weak id<MTLTexture> glow_target, glow_z;   /* TASK425: the sources' picture and its depth while it is drawn */
static id<MTLTexture> t_surface;   /* TASK131: R32Uint, the raster's sixth attachment while the shadows trace */
static int t_w, t_h, t_path, t_scaled, t_surf;
static int t_region;   /* TASK110 slice 3a: t_stencil is readable, for the region view */

/* the pipelines, made at the first view that needs them; failed once, never again in the session */
static id<MTLRenderPipelineState> gb_pipes[RM_PIPE_3D_COUNT], mv_pipes[RM_PIPE_3D_COUNT], resolve_pipe, blit_pipe;
static id<MTLRenderPipelineState> show_mv_pipe, show_gb_pipe;   /* r_rt_gbuffer_show's */
static int show_what;
/*
 * TASK110 slice 3a: the region view's (r_rt_gbuffer_show 7) pipeline and
 * the forward pass's depth-stencil states that mark the stencil's high
 * bits, made at its first view (failed once, never again); the code of the
 * next forward draws (rmb_gbuf_set_forward); whether this view marks; and
 * the projection's depth row of the linear depth view (8)
 */
static id<MTLRenderPipelineState> show_rg_pipe;
static id<MTLDepthStencilState> rg_states[RMB_DS_COUNT];
static int rg_state;   /* 0 not made, 1 made, -1 failed */
static unsigned fwd_code;
static int view_region;
static float show_a, show_b;
static int pipes_state;   /* 0 not made, 1 made, -1 failed */
static id<MTLRenderPipelineState> gbs_pipes[RM_PIPE_3D_COUNT];  /* the raster's with the surface attachment (TASK131) */
/*
 * r_particle_soft (TASK428): the copy of the raster's depth that the
 * forward pass's fading draws read (the pass tests against t_depth
 * itself, so they cannot read that), made at the first view that wants
 * it; the pipeline of the blended alias draw (a sprite), made then
 * too (0 not tried, 1 made, -1 failed); whether the
 * view being resolved wants it and whether its copy was made; and what
 * the fragment functions read.
 */
static id<MTLTexture> t_sdepth;
static id<MTLRenderPipelineState> soft_pipe;
static int soft_pipes_state, soft_want, soft_made, soft_told;
static struct { float a, b, range, pad; } soft_u;
/*
 * r_refract (TASK439): the copies of the view's picture and of its depth
 * from before the translucent surfaces, which the faces that bend what is
 * behind them read, made at the first view that wants them; the two
 * pipelines of such a face, the stock blended one's and the one over the
 * water's reflection (0 not tried, 1 made, -1 failed); whether this
 * view's copies were made; and what the fragment functions read.
 */
static id<MTLTexture> t_fcolor, t_fdepth;
static id<MTLRenderPipelineState> refract_pipe, refract_mirror_pipe;
static int refract_pipes_state, refract_made, refract_told;
static rm_refract_view_t refract_u;
static int surf_pipes_state;   /* as pipes_state, made at the first view with the attachment */
static id<MTLRenderPipelineState> gbd_pipes[2];  /* TASK432: the lightmapped walls' with r_detail, without and with that attachment */
static int detail_pipes_state;   /* as pipes_state, made at the first view with r_detail */
static int detail_tex, detail_plate, detail_pack, detail_shapes, detail_plain, detail_bound, view_detail;
static rm_detail_t detail_wall;
static float detail_shine;     /* TASK430: r_detail_shine, for the trace */
static rm_plights_t detail_lights;
/* TASK437: a skin with detail: the forward pass's alias pipeline, its glow picture's, and the raster's without and with the surface */
static id<MTLRenderPipelineState> gbk_pipes[4];
static int skin_pipes_state;   /* as pipes_state, made at the first draw of such a skin */
static bool fn_skin;           /* the functions that are being made are theirs */
static const rmb_alias_draw_t *skin_d;   /* the alias draw that comes next, when its skin has detail */
static int skin_bound;         /* rmb_gbuf_pipe3d gave that draw one of the three */

/* the view */
static int pass_kind, view_path, view_scaled, view_cleared;
/* TASK185 (PM3): Retro's pass at the view's own size (rmb_gbuf_set_retro), and whether the last view end ran it */
static int retro_on, retro_board, retro_done;
static float retro_expo;

void
rmb_gbuf_set_retro(int on, int board, float expo)
{
	retro_on = on;
	retro_board = board;
	retro_expo = expo;
	retro_done = 0;
}

int
rmb_gbuf_retro_done(void)
{
	const int d = retro_done;

	retro_done = 0;
	return d;
}
static __weak id<MTLRenderCommandEncoder> raster_enc;   /* TASK162: the raster's encoder while it is open */
static int surf_want, view_surf;   /* the next view asks for the surface attachment; this one has it */
static float flat_level;           /* TASK173: r_rt_flatlight's level for the raster, 0 off */
static unsigned view_stencil;
static float view_clear[4];
static rm_gb_uniforms_t mv;
static int mv_set;
static int world_nbuf;
static const rm_gb_avx_t *alias_x;
static unsigned alias_nx;
static const float (*dyn_n)[4];
static unsigned dyn_nn;

/* the forward pass's query of the effects (rm_rtfx_forward, rm_rtfx_bind): only its pipe and enc are used, each cleared after */
static rmb_rtfx_io_t fx_fwd;

static void
rmb_gbuf_tex(__strong id<MTLTexture> *slot, id<MTLTexture> t)
{
	if (*slot)
	{
		rm_ledger_destroy(&rmb_ledger, RM_OBJ_TEXTURE);
	}

	*slot = t;

	if (t)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_TEXTURE);
	}
}

static void
rmb_gbuf_state(__strong id<MTLRenderPipelineState> *slot, id<MTLRenderPipelineState> p)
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

static id<MTLTexture>
rmb_gbuf_new(MTLPixelFormat f, int w, int h, MTLTextureUsage usage)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
			width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];

	d.storageMode = MTLStorageModePrivate;
	d.usage = usage;
	return [rmb_device newTextureWithDescriptor:d];
}

static void
rmb_gbuf_free_textures(void)
{
	rmb_gbuf_tex(&t_depth, nil);
	rmb_gbuf_tex(&t_stencil, nil);
	rmb_gbuf_tex(&t_normal, nil);
	rmb_gbuf_tex(&t_material, nil);
	rmb_gbuf_tex(&t_motion, nil);
	rmb_gbuf_tex(&t_light, nil);
	rmb_gbuf_tex(&t_albedo, nil);
	rmb_gbuf_tex(&t_rcolor, nil);
	rmb_gbuf_tex(&t_surface, nil);
	rmb_gbuf_tex(&t_glow_mv, nil);
	rmb_gbuf_tex(&t_sdepth, nil);
	soft_made = 0;
	rmb_gbuf_tex(&t_fcolor, nil);
	rmb_gbuf_tex(&t_fdepth, nil);
	refract_made = 0;
	t_w = t_h = t_path = t_scaled = t_surf = t_region = 0;
}

static size_t
rmb_gbuf_alloc(id<MTLTexture> t)
{
	return t ? (size_t)t.allocatedSize : 0;
}

/*
 * The attachments of path at w x h (and the render-size colour target
 * when scaled, the surface attachment when surf on the GBUFFER path, the
 * stencil readable when region); 0 when one is not made.
 */
static int
rmb_gbuf_textures(int path, int w, int h, int scaled, int surf, int region)
{
	const MTLTextureUsage rt = MTLTextureUsageRenderTarget, rd = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	rm_gb_bytes_t b;
	size_t alloc;

	surf = surf && (path == RM_GB_PATH_GBUFFER);

	/* t_rcolor is of the colour format in force (r_hdr, TASK196): a change remakes it, as a new size does */
	if ((t_w == w) && (t_h == h) && (t_path == path) && (t_scaled == scaled) && (t_surf == surf) &&
		(t_region == region) && t_depth &&
		(!t_rcolor || ((int)t_rcolor.pixelFormat == rm_hdr_format(rmb_hdr_on()))))
	{
		return 1;
	}

	rmb_gbuf_free_textures();

	rmb_gbuf_tex(&t_depth, rmb_gbuf_new(MTLPixelFormatDepth32Float, w, h, rd));
	rmb_gbuf_tex(&t_stencil, rmb_gbuf_new(MTLPixelFormatStencil8, w, h, region ? rd : rt));
	rmb_gbuf_tex(&t_motion, rmb_gbuf_new(MTLPixelFormatRG16Float, w, h, rd));

	if (path == RM_GB_PATH_GBUFFER)
	{
		rmb_gbuf_tex(&t_normal, rmb_gbuf_new(MTLPixelFormatRGB10A2Unorm, w, h, rd));
		rmb_gbuf_tex(&t_material, rmb_gbuf_new(MTLPixelFormatR8Uint, w, h, rd));
		rmb_gbuf_tex(&t_light, rmb_gbuf_new(MTLPixelFormatRGBA8Unorm, w, h, rd));
		rmb_gbuf_tex(&t_albedo, rmb_gbuf_new(MTLPixelFormatRGBA8Unorm, w, h, rd));
	}

	if (scaled)
	{
		rmb_gbuf_tex(&t_rcolor, rmb_gbuf_new((MTLPixelFormat)rm_hdr_format(rmb_hdr_on()), w, h, rd));
	}

	if (surf)
	{
		rmb_gbuf_tex(&t_surface, rmb_gbuf_new(MTLPixelFormatR32Uint, w, h, rd));
	}

	if (!t_depth || !t_stencil || !t_motion || (scaled && !t_rcolor) || (surf && !t_surface) ||
		((path == RM_GB_PATH_GBUFFER) && (!t_normal || !t_material || !t_light || !t_albedo)))
	{
		rmb_gbuf_free_textures();
		return 0;
	}

	t_w = w;
	t_h = h;
	t_path = path;
	t_scaled = scaled;
	t_surf = surf;
	t_region = region;

	/* the surface attachment's own line: the one below stays TASK54's measure of the off state */
	if (surf)
	{
		fprintf(stderr, "ref_metal: G-buffer surface attachment %dx%d: %zu bytes by the format, %zu allocated\n",
				w, h, (size_t)w * (size_t)h * 4, rmb_gbuf_alloc(t_surface));
	}

	/* the measure of the off state (TASK54): what the formats take and what Metal allocated */
	rm_gb_bytes(path, w, h, scaled, &b);
	alloc = rmb_gbuf_alloc(t_depth) + rmb_gbuf_alloc(t_stencil) + rmb_gbuf_alloc(t_motion) +
		rmb_gbuf_alloc(t_normal) + rmb_gbuf_alloc(t_material) + rmb_gbuf_alloc(t_light) +
		rmb_gbuf_alloc(t_albedo) + rmb_gbuf_alloc(t_rcolor);
	fprintf(stderr, "ref_metal: %s attachments %dx%d: %zu bytes by the formats, %zu allocated\n",
			(path == RM_GB_PATH_GBUFFER) ? "G-buffer" : "motion", w, h, b.total, alloc);
	return 1;
}

/* ---- the pipelines ----------------------------------------------------------------- */

static id<MTLFunction>
rmb_gbuf_fn(NSString *name, int kind, int normals, int atest, int surf, int detail, NSError **e)
{
	MTLFunctionConstantValues *fc = [MTLFunctionConstantValues new];
	bool n = normals != 0, a = atest != 0, s = surf != 0, dt = detail != 0;

	[fc setConstantValue:&kind type:MTLDataTypeInt atIndex:2];
	[fc setConstantValue:&n type:MTLDataTypeBool atIndex:3];
	[fc setConstantValue:&a type:MTLDataTypeBool atIndex:4];
	[fc setConstantValue:&s type:MTLDataTypeBool atIndex:5];
	[fc setConstantValue:&dt type:MTLDataTypeBool atIndex:6];
	[fc setConstantValue:&fn_skin type:MTLDataTypeBool atIndex:7];
	return [rmb_library() newFunctionWithName:name constantValues:fc error:e];
}

/* the stock functions of a 3D pipeline, as rmb_resource.m's rmb_new_pipe_3d names them */
static void
rmb_gbuf_stock_names(int which, NSString **vs, NSString **fs)
{
	switch (which)
	{
		case RM_PIPE_WORLD_TEX:
			*vs = @"rm_vertex_world";
			*fs = @"rm_fragment_world";
			break;
		case RM_PIPE_WORLD_LM:
			*vs = @"rm_vertex_world";
			*fs = @"rm_fragment_world_lm";
			break;
		case RM_PIPE_WORLD_LIT:
			*vs = @"rm_vertex_world_lit";
			*fs = @"rm_fragment_world_lit";
			break;
		case RM_PIPE_WORLD_TEXC:
		case RM_PIPE_WORLD_TEXC_BLEND:
			*vs = @"rm_vertex_world";
			*fs = @"rm_fragment_world_color";
			break;
		case RM_PIPE_ALIAS:
		case RM_PIPE_ALIAS_BLEND:
		case RM_PIPE_ALIAS_GLOW:
			*vs = @"rm_vertex_alias";
			*fs = @"rm_fragment_world_color";
			break;
		case RM_PIPE_ALIAS_ATEST:
			*vs = @"rm_vertex_alias";
			*fs = @"rm_fragment_world_color_at";
			break;
		case RM_PIPE_ALIAS_SHELL:
		case RM_PIPE_ALIAS_SHELL_BLEND:
		case RM_PIPE_ALIAS_SHELL_ADD:
			*vs = @"rm_vertex_alias";
			*fs = @"rm_fragment_color";
			break;
		case RM_PIPE_PARTICLE:
			*vs = @"rm_vertex_particle";
			*fs = @"rm_fragment_particle";
			break;
		default:
			*vs = @"rm_vertex_color";
			*fs = @"rm_fragment_color";
			break;
	}
}

/* the stock blend of a pipeline on colour attachment 0 (rmb_new_pipe_3d's); 1 when it blends */
static int
rmb_gbuf_blend(int which, MTLRenderPipelineColorAttachmentDescriptor *c)
{
	if ((which == RM_PIPE_COLOR_BLEND) || (which == RM_PIPE_WORLD_TEXC_BLEND) || (which == RM_PIPE_ALIAS_BLEND) ||
		(which == RM_PIPE_ALIAS_SHELL_BLEND) || (which == RM_PIPE_PARTICLE))
	{
		c.blendingEnabled = YES;
		c.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
		c.sourceAlphaBlendFactor = MTLBlendFactorSourceAlpha;
		c.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
		c.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
		return 1;
	}

	if (which == RM_PIPE_ALIAS_SHELL_ADD)
	{
		c.blendingEnabled = YES;
		c.sourceRGBBlendFactor = MTLBlendFactorOne;
		c.sourceAlphaBlendFactor = MTLBlendFactorOne;
		c.destinationRGBBlendFactor = MTLBlendFactorOne;
		c.destinationAlphaBlendFactor = MTLBlendFactorOne;
		return 1;
	}

	if (which == RM_PIPE_ALIAS_GLOW)
	{
		/* TASK424: as rmb_new_pipe_3d blends it */
		c.blendingEnabled = YES;
		c.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
		c.sourceAlphaBlendFactor = MTLBlendFactorZero;
		c.destinationRGBBlendFactor = MTLBlendFactorOne;
		c.destinationAlphaBlendFactor = MTLBlendFactorOne;
		return 1;
	}

	return 0;
}

/*
 * The G-buffer raster's attachment formats on d (surf: with the surface
 * attachment), for its pipelines and the water's marks (rmb_rtwater.m,
 * TASK162), which draw into the same pass.
 */
void
rmb_gbuf_raster_formats(MTLRenderPipelineDescriptor *d, int surf)
{
	d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;   /* albedo */
	d.colorAttachments[1].pixelFormat = MTLPixelFormatRGB10A2Unorm; /* normal */
	d.colorAttachments[2].pixelFormat = MTLPixelFormatR8Uint;       /* material id */
	d.colorAttachments[3].pixelFormat = MTLPixelFormatRG16Float;    /* motion vector */
	d.colorAttachments[4].pixelFormat = MTLPixelFormatRGBA8Unorm;   /* light */

	if (surf)
	{
		d.colorAttachments[5].pixelFormat = MTLPixelFormatR32Uint;   /* surface (TASK131) */
	}

	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
}

/* the G-buffer raster's variant of an opaque pipeline: the world's three, an alias model's; nil for the rest (surf: with the surface attachment; detail: TASK432) */
static id<MTLRenderPipelineState>
rmb_gbuf_new_raster(int which, int surf, int detail, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	int kind, world = 1;

	switch (which)
	{
		case RM_PIPE_WORLD_TEX:
			kind = 0;
			break;
		case RM_PIPE_WORLD_LM:
			kind = 1;
			break;
		case RM_PIPE_WORLD_TEXC:
			kind = 2;
			break;
		case RM_PIPE_ALIAS:
			kind = 2;
			world = 0;
			break;
		default:
			return nil;
	}

	d.vertexFunction = world ? rmb_gbuf_fn(@"rm_vertex_world_gb", kind, 1, 0, surf, detail, e) :
		rmb_gbuf_fn(@"rm_vertex_alias_gb", kind, 0, 0, surf, 0, e);
	d.fragmentFunction = rmb_gbuf_fn(@"rm_fragment_gbuf", kind, world, 0, surf, detail, e);

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	rmb_gbuf_raster_formats(d, surf);
	return rmb_new_render_pipe(d, e);
}

/* a forward pipeline with the motion attachment: the opaque ones write it, the blended ones leave it */
static id<MTLRenderPipelineState>
rmb_gbuf_new_motion(int which, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	int blend;

	blend = rmb_gbuf_blend(which, d.colorAttachments[0]);

	if (blend)
	{
		NSString *vs, *fs;

		rmb_gbuf_stock_names(which, &vs, &fs);
		d.vertexFunction = [rmb_library() newFunctionWithName:vs];
		d.fragmentFunction = [rmb_library() newFunctionWithName:fn_skin ? @"rm_fragment_glow_sharp" : fs];
		d.colorAttachments[1].writeMask = MTLColorWriteMaskNone;
	}
	else
	{
		int kind, world = 0, atest = 0;

		switch (which)
		{
			case RM_PIPE_WORLD_TEX:
				kind = 0;
				world = 1;
				break;
			case RM_PIPE_WORLD_LM:
				kind = 1;
				world = 1;
				break;
			case RM_PIPE_WORLD_LIT:
				kind = 4;
				world = 1;
				break;
			case RM_PIPE_WORLD_TEXC:
				kind = 2;
				world = 1;
				break;
			case RM_PIPE_ALIAS:
				kind = 2;
				break;
			case RM_PIPE_ALIAS_ATEST:
				kind = 2;
				atest = 1;
				break;
			default:   /* RM_PIPE_ALIAS_SHELL */
				kind = 3;
				break;
		}

		d.vertexFunction = world ? rmb_gbuf_fn(@"rm_vertex_world_gb", kind, 0, 0, 0, 0, e) :
			rmb_gbuf_fn(@"rm_vertex_alias_gb", kind, 0, 0, 0, 0, e);
		d.fragmentFunction = rmb_gbuf_fn(@"rm_fragment_mv", kind, 0, atest, 0, 0, e);
	}

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	d.colorAttachments[1].pixelFormat = MTLPixelFormatRG16Float;
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
	d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
	return rmb_new_render_pipe(d, e);
}

/* TASK428: the forward pass's blended alias pipeline with the fragment function that fades at the level */
static id<MTLRenderPipelineState>
rmb_gbuf_new_soft(NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	(void)rmb_gbuf_blend(RM_PIPE_ALIAS_BLEND, d.colorAttachments[0]);
	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_alias"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:@"rm_fragment_world_color_soft"];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	d.colorAttachments[1].pixelFormat = MTLPixelFormatRG16Float;
	d.colorAttachments[1].writeMask = MTLColorWriteMaskNone;
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
	d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
	return rmb_new_render_pipe(d, e);
}

/* says once, until the pipelines are released, why the sprites are drawn as before (scripts/pins.sh holds the line) */
static void
rmb_gbuf_soft_off(const char *why)
{
	if (!soft_told)
	{
		soft_told = 1;
		fprintf(stderr, "ref_metal: r_particle_soft is off: %s\n", why);
	}
}

/* made at the first view that wants it, tried once until the pipelines are released */
static int
rmb_gbuf_soft_pipes(void)
{
	NSError *e = nil;

	if (!soft_pipes_state)
	{
		soft_pipes_state = -1;
		rmb_gbuf_state(&soft_pipe, rmb_gbuf_new_soft(&e));

		if (soft_pipe)
		{
			soft_pipes_state = 1;
		}
		else
		{
			fprintf(stderr, "ref_metal: r_particle_soft: %s\n", e ? e.localizedDescription.UTF8String : "a function is missing");
			rmb_gbuf_soft_off("its pipeline was not built");
		}
	}

	return soft_pipes_state > 0;
}

/*
 * TASK428: between the resolve's passes and the forward pass, the
 * raster's depth copied for the view's fading draws; 1 when it was. The
 * copy holds the level and the raster's models, not the forward pass's
 * own (the view weapon), which the pass's depth test still hides behind.
 */
static int
rmb_gbuf_soft_copy(void)
{
	id<MTLCommandBuffer> cmd;
	id<MTLBlitCommandEncoder> blit;

	if (!soft_want || !t_depth || !rmb_gbuf_soft_pipes())
	{
		return 0;
	}

	if (!t_sdepth || (t_sdepth.width != t_depth.width) || (t_sdepth.height != t_depth.height))
	{
		rmb_gbuf_tex(&t_sdepth, rmb_gbuf_new(MTLPixelFormatDepth32Float, (int)t_depth.width, (int)t_depth.height,
				MTLTextureUsageShaderRead));

		if (!t_sdepth)
		{
			rmb_gbuf_soft_off("its copy of the depth was not made");
			return 0;
		}

		fprintf(stderr, "ref_metal: r_particle_soft's depth copy %dx%d: %zu bytes by the format, %zu allocated\n",
				(int)t_depth.width, (int)t_depth.height, (size_t)t_depth.width * (size_t)t_depth.height * 4,
				rmb_gbuf_alloc(t_sdepth));
	}

	rmb_frame_close_pass();
	cmd = rmb_frame_cmd();

	if (!cmd)
	{
		return 0;
	}

	blit = [cmd blitCommandEncoder];

	if (!blit)
	{
		return 0;
	}

	[blit copyFromTexture:t_depth sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
			sourceSize:MTLSizeMake(t_depth.width, t_depth.height, 1)
			toTexture:t_sdepth destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
	[blit endEncoding];
	return 1;
}

static id<MTLRenderPipelineState>
rmb_gbuf_new_simple(NSString *vs, NSString *fs, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	d.vertexFunction = [rmb_library() newFunctionWithName:vs];
	d.fragmentFunction = [rmb_library() newFunctionWithName:fs];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	return rmb_new_render_pipe(d, e);
}

static void
rmb_gbuf_free_pipes(void)
{
	int i;

	for (i = 0; i < RM_PIPE_3D_COUNT; i++)
	{
		rmb_gbuf_state(&gb_pipes[i], nil);
		rmb_gbuf_state(&mv_pipes[i], nil);
		rmb_gbuf_state(&gbs_pipes[i], nil);
	}

	rmb_gbuf_state(&resolve_pipe, nil);
	rmb_gbuf_state(&blit_pipe, nil);
	rmb_gbuf_state(&show_mv_pipe, nil);
	rmb_gbuf_state(&show_gb_pipe, nil);
	rmb_gbuf_state(&show_rg_pipe, nil);
	rmb_gbuf_state(&soft_pipe, nil);
	soft_pipes_state = soft_told = 0;
	rmb_gbuf_state(&refract_pipe, nil);
	rmb_gbuf_state(&refract_mirror_pipe, nil);
	refract_pipes_state = refract_told = 0;
	surf_pipes_state = 0;
	rmb_gbuf_state(&gbd_pipes[0], nil);
	rmb_gbuf_state(&gbd_pipes[1], nil);
	detail_pipes_state = 0;
	rmb_gbuf_state(&gbk_pipes[0], nil);
	rmb_gbuf_state(&gbk_pipes[1], nil);
	rmb_gbuf_state(&gbk_pipes[2], nil);
	rmb_gbuf_state(&gbk_pipes[3], nil);
	skin_pipes_state = 0;

	for (i = 0; i < RMB_DS_COUNT; i++)
	{
		if (rg_states[i])
		{
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_STATE);
			rg_states[i] = nil;
		}
	}

	rg_state = 0;
}

/*
 * TASK110 slice 3a: a forward depth-stencil state of the region view: the
 * stock one's depth test and writes (rmb_new_depth_states), with every
 * fragment that passes writing the draw's reference (rm_gb_region_ref)
 * into the stencil's high four bits, the shadows' low four kept.
 */
static id<MTLDepthStencilState>
rmb_gbuf_region_depth(MTLCompareFunction cmp, BOOL write)
{
	MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];
	MTLStencilDescriptor *st = [MTLStencilDescriptor new];
	id<MTLDepthStencilState> ds;

	st.stencilCompareFunction = MTLCompareFunctionAlways;
	st.stencilFailureOperation = MTLStencilOperationKeep;
	st.depthFailureOperation = MTLStencilOperationKeep;
	st.depthStencilPassOperation = MTLStencilOperationReplace;
	st.readMask = 0;
	st.writeMask = MTL_IQ_FWD_MASK;
	d.depthCompareFunction = cmp;
	d.depthWriteEnabled = write;
	d.frontFaceStencil = st;
	d.backFaceStencil = st;
	ds = [rmb_device newDepthStencilStateWithDescriptor:d];

	if (ds)
	{
		rm_ledger_create(&rmb_ledger, RM_OBJ_STATE);
	}

	return ds;
}

/* the region view's pipeline and states, made at its first view; 0 when they cannot be */
static int
rmb_gbuf_region_made(void)
{
	NSError *e = nil;

	if (rg_state)
	{
		return rg_state > 0;
	}

	if (!rmb_device || !rmb_library())
	{
		return 0;
	}

	@autoreleasepool
	{
		rg_state = -1;
		rmb_gbuf_state(&show_rg_pipe, rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_show_region", &e));
		rg_states[RMB_DS_NONE] = rmb_gbuf_region_depth(MTLCompareFunctionAlways, NO);
		rg_states[RMB_DS_LEQUAL_WRITE] = rmb_gbuf_region_depth(MTLCompareFunctionLessEqual, YES);
		rg_states[RMB_DS_LEQUAL] = rmb_gbuf_region_depth(MTLCompareFunctionLessEqual, NO);

		if (!show_rg_pipe || !rg_states[RMB_DS_NONE] || !rg_states[RMB_DS_LEQUAL_WRITE] || !rg_states[RMB_DS_LEQUAL])
		{
			fprintf(stderr, "ref_metal: the region view's pipeline cannot be made: %s\n",
					e ? e.localizedDescription.UTF8String : "a function is missing");
			return 0;
		}

		rg_state = 1;
	}

	return 1;
}

/*
 * The raster's pipelines with the surface attachment (TASK131), made at
 * the first view that asks for it; failed once, never again in the
 * session (a view then has no attachment, and the shadows find every
 * pixel's surface with the eye ray, as before).
 */
static int
rmb_gbuf_surf_pipes(void)
{
	NSError *e = nil;
	const int kinds[] = { RM_PIPE_WORLD_TEX, RM_PIPE_WORLD_LM, RM_PIPE_WORLD_TEXC, RM_PIPE_ALIAS };
	size_t i;

	if (surf_pipes_state)
	{
		return surf_pipes_state > 0;
	}

	@autoreleasepool
	{
		surf_pipes_state = -1;

		for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
		{
			rmb_gbuf_state(&gbs_pipes[kinds[i]], rmb_gbuf_new_raster(kinds[i], 1, 0, &e));

			if (!gbs_pipes[kinds[i]])
			{
				fprintf(stderr, "ref_metal: the G-buffer's surface pipelines cannot be made: %s\n",
						e ? e.localizedDescription.UTF8String : "a function is missing");

				for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
				{
					rmb_gbuf_state(&gbs_pipes[kinds[i]], nil);
				}

				return 0;
			}
		}

		surf_pipes_state = 1;
	}

	return 1;
}

/* TASK432: the lightmapped walls' pipelines with r_detail; failed once, never again in the session (the walls are then as without) */
static int
rmb_gbuf_detail_pipes(void)
{
	NSError *e = nil;

	if (detail_pipes_state)
	{
		return detail_pipes_state > 0;
	}

	@autoreleasepool
	{
		rmb_gbuf_state(&gbd_pipes[0], rmb_gbuf_new_raster(RM_PIPE_WORLD_LM, 0, 1, &e));
		rmb_gbuf_state(&gbd_pipes[1], rmb_gbuf_new_raster(RM_PIPE_WORLD_LM, 1, 1, &e));
		detail_pipes_state = (gbd_pipes[0] && gbd_pipes[1]) ? 1 : -1;

		if (detail_pipes_state < 0)
		{
			fprintf(stderr, "ref_metal: r_detail is off: its pipelines were not built: %s\n",
					e ? e.localizedDescription.UTF8String : "a function is missing");
		}
	}

	return detail_pipes_state > 0;
}

/* TASK437: the pipelines of a skin with detail; failed once, never again in the session (the skin is then drawn as without) */
static int
rmb_gbuf_skin_pipes(void)
{
	NSError *e = nil;

	if (skin_pipes_state)
	{
		return skin_pipes_state > 0;
	}

	@autoreleasepool
	{
		fn_skin = true;
		rmb_gbuf_state(&gbk_pipes[0], rmb_gbuf_new_motion(RM_PIPE_ALIAS, &e));
		rmb_gbuf_state(&gbk_pipes[1], rmb_gbuf_new_motion(RM_PIPE_ALIAS_GLOW, &e));
		rmb_gbuf_state(&gbk_pipes[2], rmb_gbuf_new_raster(RM_PIPE_ALIAS, 0, 0, &e));
		rmb_gbuf_state(&gbk_pipes[3], rmb_gbuf_new_raster(RM_PIPE_ALIAS, 1, 0, &e));
		fn_skin = false;
		skin_pipes_state = (gbk_pipes[0] && gbk_pipes[1] && gbk_pipes[2] && gbk_pipes[3]) ? 1 : -1;

		if (skin_pipes_state < 0)
		{
			fprintf(stderr, "ref_metal: r_skin_detail is off: its pipelines were not built: %s\n",
					e ? e.localizedDescription.UTF8String : "a function is missing");
		}
	}

	return skin_pipes_state > 0;
}

static int
rmb_gbuf_pipes(void)
{
	NSError *e = nil;
	int i;

	if (pipes_state)
	{
		return pipes_state > 0;
	}

	if (!rmb_device || !rmb_library())
	{
		return 0;
	}

	@autoreleasepool
	{
		pipes_state = -1;

		for (i = 0; i < RM_PIPE_3D_COUNT; i++)
		{
			rmb_gbuf_state(&gb_pipes[i], rmb_gbuf_new_raster(i, 0, 0, &e));
			rmb_gbuf_state(&mv_pipes[i], rmb_gbuf_new_motion(i, &e));

			if (!mv_pipes[i] || (!gb_pipes[i] && ((i == RM_PIPE_WORLD_TEX) || (i == RM_PIPE_WORLD_LM) ||
				(i == RM_PIPE_WORLD_TEXC) || (i == RM_PIPE_ALIAS))))
			{
				break;
			}
		}

		if (i == RM_PIPE_3D_COUNT)
		{
			rmb_gbuf_state(&resolve_pipe, rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_resolve", &e));
			rmb_gbuf_state(&blit_pipe, rmb_gbuf_new_simple(@"rm_vertex_blit", @"rm_fragment_blit", &e));
			rmb_gbuf_state(&show_mv_pipe, rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_show_motion", &e));
			rmb_gbuf_state(&show_gb_pipe, rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_show_gbuf", &e));
		}

		if (!resolve_pipe || !blit_pipe || !show_mv_pipe || !show_gb_pipe)
		{
			fprintf(stderr, "ref_metal: the G-buffer's pipelines cannot be made: %s\n",
					e ? e.localizedDescription.UTF8String : "a function is missing");
			rmb_gbuf_free_pipes();
			return 0;
		}

		pipes_state = 1;
	}

	return 1;
}

/* ---- the passes -------------------------------------------------------------------- */

static void
rmb_gbuf_att(MTLRenderPassDescriptor *rp, int i, id<MTLTexture> t, int clear)
{
	rp.colorAttachments[i].texture = t;
	rp.colorAttachments[i].loadAction = clear ? MTLLoadActionClear : MTLLoadActionLoad;
	rp.colorAttachments[i].clearColor = MTLClearColorMake(0, 0, 0, 0);
	rp.colorAttachments[i].storeAction = MTLStoreActionStore;
}

static id<MTLTexture>
rmb_gbuf_target(void)
{
	return view_scaled ? t_rcolor : rmb_frame_color();
}

/* the view's colour target as attachment 0: loaded, or the render-size one cleared the first time */
static void
rmb_gbuf_att_target(MTLRenderPassDescriptor *rp)
{
	rmb_gbuf_att(rp, 0, rmb_gbuf_target(), 0);

	if (view_scaled && !view_cleared)
	{
		rp.colorAttachments[0].loadAction = MTLLoadActionClear;
		rp.colorAttachments[0].clearColor = MTLClearColorMake(view_clear[0], view_clear[1], view_clear[2],
				view_clear[3]);
		view_cleared = 1;
	}
}

/* depth (and stencil) cleared or loaded; their store is chosen when the pass ends, the depth always kept */
static void
rmb_gbuf_att_depth(MTLRenderPassDescriptor *rp, int clear, int stencil, int stencil_clear)
{
	rp.depthAttachment.texture = glow_target ? glow_z : t_depth;
	rp.depthAttachment.loadAction = clear ? MTLLoadActionClear : MTLLoadActionLoad;
	rp.depthAttachment.clearDepth = 1.0;
	rp.depthAttachment.storeAction = MTLStoreActionUnknown;

	if (stencil)
	{
		rp.stencilAttachment.texture = t_stencil;
		rp.stencilAttachment.loadAction = stencil_clear ? MTLLoadActionClear : MTLLoadActionLoad;
		rp.stencilAttachment.clearStencil = view_stencil;
		rp.stencilAttachment.storeAction = MTLStoreActionUnknown;
	}
}

/* the raster: the five colour attachments (six with the surface, TASK131) and the depth, cleared (load 0: a split reopens it loaded) */
static int
rmb_gbuf_open_raster(int clear)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLRenderCommandEncoder> enc;

	rmb_gbuf_att(rp, 0, t_albedo, clear);
	rmb_gbuf_att(rp, 1, t_normal, clear);
	rmb_gbuf_att(rp, 2, t_material, clear);
	rmb_gbuf_att(rp, 3, t_motion, clear);
	rmb_gbuf_att(rp, 4, t_light, clear);

	if (view_surf)
	{
		rmb_gbuf_att(rp, 5, t_surface, clear);   /* 0 where no static world draw wrote */
	}

	rmb_gbuf_att_depth(rp, clear, 0, 0);
	enc = rmb_frame_open_pass(rp, 1, 0, 1);
	raster_enc = enc;

	if (!enc)
	{
		return 0;
	}

	pass_kind = RMB_GB_PASS_RASTER;
	return 1;
}

/* a forward pass with the motion attachment: MOTION's first (clear), GBUFFER's after the resolve, a split's reopening */
static int
rmb_gbuf_open_motion(int clear_motion, int clear_depth, int clear_stencil)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

	if (glow_target)
	{
		/* TASK425: the sources' picture; the view's motion is left as it is */
		rmb_gbuf_att(rp, 0, glow_target, clear_motion);
		rmb_gbuf_att(rp, 1, t_glow_mv, 0);
		rp.colorAttachments[1].loadAction = MTLLoadActionDontCare;
		rp.colorAttachments[1].storeAction = MTLStoreActionDontCare;
	}
	else
	{
		rmb_gbuf_att_target(rp);
		rmb_gbuf_att(rp, 1, t_motion, clear_motion);
	}

	rmb_gbuf_att_depth(rp, clear_depth, 1, clear_stencil);

	if (!rmb_frame_open_pass(rp, 1, 1, glow_target == nil))
	{
		return 0;
	}

	pass_kind = RMB_GB_PASS_MOTION;
	return 1;
}

int
rmb_gbuf_glow_open(id<MTLTexture> target, id<MTLTexture> z)
{
	if ((pass_kind != RMB_GB_PASS_MOTION) || !target || !z || !t_stencil)
	{
		return 0;
	}

	if (!t_glow_mv)
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG16Float
				width:(NSUInteger)t_w height:(NSUInteger)t_h mipmapped:NO];

		/* it lives in the tiles alone, without memory, where the GPU has them */
		d.storageMode = [rmb_device supportsFamily:MTLGPUFamilyApple1] ? MTLStorageModeMemoryless : MTLStorageModePrivate;
		d.usage = MTLTextureUsageRenderTarget;
		rmb_gbuf_tex(&t_glow_mv, [rmb_device newTextureWithDescriptor:d]);
	}

	if (!t_glow_mv)
	{
		return 0;
	}

	glow_target = target;
	glow_z = z;
	return rmb_gbuf_open_motion(1, 0, 1);
}

void
rmb_gbuf_glow_close(void)
{
	glow_target = glow_z = nil;
}

int
rmb_gbuf_view_begin(int path, int rw, int rh, int stencil, const float *clear_rgba)
{
	id<MTLTexture> color = rmb_frame_color();
	int ok;

	pass_kind = RMB_GB_PASS_NONE;
	mv_set = 0;
	alias_x = NULL;
	dyn_n = NULL;
	fwd_code = MTL_IQ_FWD_NONE;
	view_region = 0;
	soft_want = soft_made = 0;   /* TASK428: asked again before each view's resolve */
	refract_made = 0;            /* TASK439: asked again before each view's translucent surfaces */

	if (!color || ((path != RM_GB_PATH_MOTION) && (path != RM_GB_PATH_GBUFFER)) || (rw < 1) || (rh < 1) ||
		!rmb_gbuf_pipes())
	{
		return 0;
	}

	view_path = path;
	/* TASK131: the surface attachment, on the GBUFFER path while the shadows trace */
	view_surf = (path == RM_GB_PATH_GBUFFER) && surf_want && rmb_gbuf_surf_pipes();
	view_detail = (path == RM_GB_PATH_GBUFFER) && detail_tex && rmb_texture_for_draw(detail_tex) && rmb_gbuf_detail_pipes();
	/* TASK110 slice 3a: the region view, on the GBUFFER path, marks the forward pass's pixels in the stencil */
	view_region = (path == RM_GB_PATH_GBUFFER) && (show_what == RM_GB_SHOW_REGION) && rmb_gbuf_region_made();
	/* a MetalFX scaler (TASK111) reads the view from the render-size colour target, at any size */
	view_scaled = ((NSUInteger)rw != color.width) || ((NSUInteger)rh != color.height) || rmb_fx_ready();
	view_cleared = 0;
	view_stencil = (stencil > 0) ? (unsigned)(stencil & 0xff) : 0;

	if (clear_rgba)
	{
		memcpy(view_clear, clear_rgba, sizeof(view_clear));
	}
	else
	{
		view_clear[0] = view_clear[1] = view_clear[2] = 0;
		view_clear[3] = 1;
	}

	@autoreleasepool
	{
		if (!rmb_gbuf_textures(path, rw, rh, view_scaled, view_surf, view_region))
		{
			return 0;
		}

		ok = (path == RM_GB_PATH_GBUFFER) ? rmb_gbuf_open_raster(1) : rmb_gbuf_open_motion(1, 1, 1);
	}

	return ok;
}

/* TASK427 (rmb_marks.m): the raster's encoder while its pass is open, with *surf 1 when it has the surface attachment; nil outside it */
id<MTLRenderCommandEncoder>
rmb_gbuf_raster_enc(int *surf)
{
	*surf = view_surf;
	return (pass_kind == RMB_GB_PASS_RASTER) ? raster_enc : nil;
}

/* a split (rmb_encode_split) reopens the pass that was open, every attachment loaded */
int
rmb_gbuf_reopen(void)
{
	int ok = 0;

	@autoreleasepool
	{
		if (pass_kind == RMB_GB_PASS_RASTER)
		{
			ok = rmb_gbuf_open_raster(0);
		}
		else if (pass_kind == RMB_GB_PASS_MOTION)
		{
			ok = rmb_gbuf_open_motion(0, 0, 0);
		}
	}

	return ok;
}

/* the pass an effect's post walk asks for (rm_rtfx_post): over the view's colour target, loaded */
static int
rmb_gbuf_fx_open(rmb_rtfx_io_t *io)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

	rmb_gbuf_att_target(rp);
	io->enc = rmb_frame_open_pass(rp, 0, 0, 0);
	return io->enc != nil;
}

/* the pass of an effect that draws into the albedo what it drew into the picture (TASK426): over the albedo, loaded */
static int
rmb_gbuf_fx_open_albedo(rmb_rtfx_io_t *io)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

	rmb_gbuf_att(rp, 0, t_albedo, 0);
	io->enc = rmb_frame_open_pass(rp, 0, 0, 0);
	return io->enc != nil;
}

int
rmb_gbuf_resolve(const rm_gb_resolve_t *r)
{
	if (pass_kind != RMB_GB_PASS_RASTER)
	{
		return 0;
	}

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		id<MTLRenderCommandEncoder> enc;
		id<MTLTexture> lt;
		rmb_rtfx_io_t io = { 0 };
		rm_gb_resolve_t rv = *r;

		io.raster = raster_enc;
		io.surf = view_surf;
		io.depth = t_depth;
		io.normal = t_normal;
		io.material = t_material;
		io.albedo = t_albedo;
		io.surface = t_surface;
		io.lightmap = t_light;
		io.light = t_light;
		io.resolve = &rv;
		io.resolve_len = sizeof(rv);
		io.open = rmb_gbuf_fx_open;
		io.open_albedo = rmb_gbuf_fx_open_albedo;

		/*
		 * The ray-traced effects in the table's order (rm_rtfx.c, TASK179).
		 * Their marks first, on the raster's last draw (RT6, TASK162: at
		 * r_rt_water_hits 1 the pixels with water in front of its depth, in
		 * the normal's alpha, its "has a normal" kept for every reader below)
		 */
		rm_rtfx_mark(&io);
		io.raster = nil;
		raster_enc = nil;   /* FIX98: the marks were its only users; nothing may encode on it after the pass ends */

		/*
		 * Their rays between the raster and the resolve, each that replaces
		 * the light the resolve reads doing so in io (RT5's lightmap x AO,
		 * then RT4's sun term added to that)
		 */
		rm_rtfx_trace(&io);
		lt = io.light;
		rmb_gbuf_att_target(rp);
		enc = rmb_frame_open_pass(rp, 0, 0, 0);

		if (!enc)
		{
			pass_kind = RMB_GB_PASS_NONE;
			return 0;
		}

		pass_kind = RMB_GB_PASS_OTHER;

		/*
		 * HD6: the light's limit, above 1 only where an effect wrote the
		 * light, so the raster's own resolves as the forward pass whether or
		 * not a dynamic light is in the view; and the path's, for the light a
		 * resolve itself makes (the AO's) or adds (the shadows' term)
		 */
		rv.lim = rm_hdr_light_max(rmb_hdr_on() && (lt != t_light));
		rv.lim = (rv.lim < io.light_max) ? io.light_max : rv.lim;   /* TASK433 */
		rv.top = rm_hdr_light_max(rmb_hdr_on());

		/* an effect's resolve (RT3's adds the shadowed dynamic lights where they were traced), else the stock one */
		io.enc = enc;

		if (!rm_rtfx_resolve(&io))
		{
			if (rmb_fmt_bind(enc, resolve_pipe))
			{
				[enc setFragmentBytes:&rv length:sizeof(rv) atIndex:0];
				[enc setFragmentTexture:t_albedo atIndex:0];
				[enc setFragmentTexture:lt atIndex:1];
				[enc setFragmentTexture:t_material atIndex:2];
				[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
				rmb_counts.draws++;
			}
		}

		/* the effects' development views over the resolve (r_rt_ao_show, r_rt_sun_show), when the frame traced them */
		rm_rtfx_show(&io);

		/*
		 * The effects that work from the resolve's lit result, last (RT6,
		 * TASK58: the water reflections, their blend over the opaque water in
		 * a pass of its own, opened by rmb_gbuf_fx_open; the translucent water
		 * takes its own in the forward pass's draw)
		 */
		io.target = rmb_gbuf_target();
		rm_rtfx_post(&io);

		/* TASK428: the level's depth for the forward pass's fading draws, when the view has any */
		soft_made = rmb_gbuf_soft_copy();
		soft_want = 0;

		/* the forward pass over the resolved image: its depth and motion kept, the stencil cleared as the stock pass's */
		return rmb_gbuf_open_motion(0, 0, 1);
	}
}

void
rmb_gbuf_view_end(const rm_viewport_t *src, const rm_viewport_t *dst)
{
	id<MTLTexture> color = rmb_frame_color();
	int upscaled;

	/* the effects' view ended (RT6: the next forward pass's translucent draws are stock), on every path out (a pass that failed to open too) */
	rm_rtfx_view_end();

	if (pass_kind == RMB_GB_PASS_NONE)
	{
		return;
	}

	pass_kind = RMB_GB_PASS_NONE;
	mv_set = 0;

	/* TASK110 slice 3a: the region view reads the forward pass's marks, so its stencil is stored */
	if (view_region)
	{
		rmb_frame_close_pass_keep();
	}
	else
	{
		rmb_frame_close_pass();
	}

	/* the region view (7): each pixel's region (mtl_iq_region) as its level, from the material id and the marks */
	if (view_region && t_material && t_stencil)
	{
		@autoreleasepool
		{
			MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
			id<MTLRenderCommandEncoder> enc;

			rmb_gbuf_att(rp, 0, rmb_gbuf_target(), 0);
			enc = rmb_frame_open_pass(rp, 0, 0, 0);

			if (enc)
			{
				if (rmb_fmt_bind(enc, show_rg_pipe))
				{
					[enc setFragmentTexture:t_material atIndex:0];
					[enc setFragmentTexture:t_stencil atIndex:1];
					[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
				}

				rmb_frame_close_pass();
			}
		}
	}

	/* r_rt_gbuffer_show: an attachment over the view (the G-buffer's own only on its path; 8 the linear depth) */
	if ((show_what == 4) || (show_what == 6) || (show_what == RM_GB_SHOW_LINDEPTH) ||
		((view_path == RM_GB_PATH_GBUFFER) && (show_what >= 1) && (show_what <= 5)))
	{
		@autoreleasepool
		{
			MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
			id<MTLRenderCommandEncoder> enc;
			const int mvd = (show_what == 4) || (show_what == 6) || (show_what == RM_GB_SHOW_LINDEPTH);
			struct { int what; float scale; float a, b; } u = { show_what, 16.0f, show_a, show_b };

			rmb_gbuf_att(rp, 0, rmb_gbuf_target(), 0);
			enc = rmb_frame_open_pass(rp, 0, 0, 0);

			if (enc)
			{
				if (rmb_fmt_bind(enc, mvd ? show_mv_pipe : show_gb_pipe))
				{
					[enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
					[enc setFragmentTexture:mvd ? t_motion : t_albedo atIndex:0];
					[enc setFragmentTexture:mvd ? t_depth : t_normal atIndex:1];

					if (!mvd)
					{
						[enc setFragmentTexture:t_material atIndex:2];
						[enc setFragmentTexture:t_light atIndex:3];
					}

					[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
				}

				rmb_frame_close_pass();
			}
		}
	}

	if (!view_scaled || !t_rcolor || !color || !src || !dst)
	{
		return;
	}

	/* the seam of the G-buffer contract: a prepared MetalFX scaler (TASK111) writes the frame's rectangle */
	rmb_fx_set_gbuffer(t_normal, t_albedo);   /* TASK113: the denoised scaler's normals and diffuse albedo */
	upscaled = rmb_fx_upscale(t_rcolor, t_depth, t_motion, color);
	rmb_fx_set_gbuffer(nil, nil);

	if (upscaled)
	{
		rmb_counts.draws++;
		return;
	}

	/* TASK185: Retro's pass at the view's own lines, then the stretch below enlarges it (no scaler runs under Retro) */
	if (retro_on && rmb_retro_pass_view(t_rcolor, (int)src->x, (int)src->y, (int)src->w, (int)src->h, retro_board, retro_expo))
	{
		retro_done = 1;
	}

	@autoreleasepool
	{
		MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
		id<MTLRenderCommandEncoder> enc;
		const double fw = (double)color.width, fh = (double)color.height;
		const double rw = (double)t_rcolor.width, rh = (double)t_rcolor.height;
		float u[8];

		rmb_gbuf_att(rp, 0, color, 0);
		enc = rmb_frame_open_pass(rp, 0, 0, 0);

		if (!enc)
		{
			return;
		}

		/* dst in clip coordinates, top edge first; src in texture coordinates, top edge first */
		u[0] = (float)(dst->x / fw * 2.0 - 1.0);
		u[1] = (float)(1.0 - dst->y / fh * 2.0);
		u[2] = (float)((dst->x + dst->w) / fw * 2.0 - 1.0);
		u[3] = (float)(1.0 - (dst->y + dst->h) / fh * 2.0);
		u[4] = (float)(src->x / rw);
		u[5] = (float)(src->y / rh);
		u[6] = (float)((src->x + src->w) / rw);
		u[7] = (float)((src->y + src->h) / rh);

		if (!rmb_fmt_bind(enc, blit_pipe))
		{
			return;
		}

		[enc setViewport:(MTLViewport){ 0, 0, fw, fh, 0, 1 }];
		[enc setVertexBytes:u length:sizeof(u) atIndex:0];
		[enc setFragmentTexture:t_rcolor atIndex:0];
		[enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
		rmb_counts.draws++;
	}

	/* the scaler gave nothing: what the view handed on to it, the fire of an explosion, is drawn over the stretched view */
	rmb_fx_unscaled(color, t_depth, (const float[4]){ (float)dst->x, (float)dst->y, (float)dst->w, (float)dst->h });
}

/* ---- what the draws of rmb_encode.m ask -------------------------------------------- */

int
rmb_gbuf_pass_kind(void)
{
	return pass_kind;
}

/* the pipeline of a 3D draw in the open pass: the stock one outside the G-buffer's passes, nil where none fits */
id<MTLRenderPipelineState>
rmb_gbuf_pipe3d(int pipe)
{
	id<MTLRenderPipelineState> p;

	/* TASK432: a wall with detail; and where the tilt is packed every lightmapped wall, to say that it has none; not in the bloom's sources, which have one attachment */
	detail_bound = view_detail && !glow_target && (pass_kind == RMB_GB_PASS_RASTER) && (pipe == RM_PIPE_WORLD_LM) &&
		(detail_wall.on || detail_pack);

	if (detail_bound)
	{
		return gbd_pipes[view_surf ? 1 : 0];
	}

	/*
	 * TASK437: a skin with detail, in the forward pass with the motion (Enhanced draws the weapon in the hand there) or in
	 * the raster (Ray traced does, its models are traced), and its glow picture; not in the bloom's sources
	 */
	skin_bound = skin_d && !glow_target && (((pass_kind == RMB_GB_PASS_RASTER) && (pipe == RM_PIPE_ALIAS)) ||
		((pass_kind == RMB_GB_PASS_MOTION) && ((pipe == RM_PIPE_ALIAS) || (pipe == RM_PIPE_ALIAS_GLOW)))) &&
		rmb_gbuf_skin_pipes();

	if (skin_bound)
	{
		return gbk_pipes[(pass_kind == RMB_GB_PASS_RASTER) ? (view_surf ? 3 : 2) : (pipe == RM_PIPE_ALIAS_GLOW)];
	}

	/*
	 * the rule is rm_rtfx_pipe's (host-tested); an effect's forward pipeline comes back in fx_fwd. TASK425: none for the
	 * bloom's sources, where water is a cover and the reflection on it is no light of its own
	 */
	switch (rm_rtfx_pipe(pass_kind, pipe, view_surf, glow_target ? NULL : rm_rtfx_forward, &fx_fwd))
	{
		case RM_RTFX_PIPE_STOCK:
			return rmb_pipe3d(pipe);
		case RM_RTFX_PIPE_RASTER:
			return gb_pipes[pipe];
		case RM_RTFX_PIPE_RASTER_SURF:
			return gbs_pipes[pipe];
		case RM_RTFX_PIPE_MOTION:
			return mv_pipes[pipe];
		case RM_RTFX_PIPE_FORWARD:
			p = fx_fwd.pipe;
			fx_fwd.pipe = nil;
			return p;
		default:
			return nil;
	}
}

void
rmb_gbuf_set_motion(const rm_gb_uniforms_t *u)
{
	if (u)
	{
		mv = *u;
		mv_set = 1;
	}
	else
	{
		mv_set = 0;
	}
}

void
rmb_gbuf_set_soft(int want, float a, float b)
{
	soft_want = want != 0;
	soft_u.a = a;
	soft_u.b = b;
	soft_u.range = soft_u.pad = 0.0f;
}

int
rmb_gbuf_soft_bind(id<MTLRenderCommandEncoder> enc, int pipe, float range)
{
	id<MTLRenderPipelineState> ps = (pipe == RM_PIPE_ALIAS_BLEND) ? soft_pipe : nil;

	/* only the forward pass of a GBUFFER view whose resolve made the copy */
	if (!soft_made || (pass_kind != RMB_GB_PASS_MOTION) || (view_path != RM_GB_PATH_GBUFFER) || !t_sdepth || !ps ||
		!(range > 0.0f))
	{
		return 0;
	}

	/* a float16 variant that was not built: the stock pipeline stays bound, and the draw is the stock one */
	if (!rmb_fmt_bind(enc, ps))
	{
		return 0;
	}

	soft_u.range = range;
	[enc setFragmentBytes:&soft_u length:sizeof(soft_u) atIndex:8];
	[enc setFragmentTexture:t_sdepth atIndex:8];
	return 1;
}

/* ---- r_refract (TASK439): water and glass bend what is behind them ------------------- */

/* the forward pass's blended world pipeline with a fragment function that bends: the stock vertex function and blend, the motion not written */
static id<MTLRenderPipelineState>
rmb_gbuf_new_refract(NSString *fs, NSError **e)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];

	(void)rmb_gbuf_blend(RM_PIPE_WORLD_TEXC_BLEND, d.colorAttachments[0]);
	d.vertexFunction = [rmb_library() newFunctionWithName:@"rm_vertex_world"];
	d.fragmentFunction = [rmb_library() newFunctionWithName:fs];

	if (!d.vertexFunction || !d.fragmentFunction)
	{
		return nil;
	}

	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	d.colorAttachments[1].pixelFormat = MTLPixelFormatRG16Float;
	d.colorAttachments[1].writeMask = MTLColorWriteMaskNone;
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
	d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
	return rmb_new_render_pipe(d, e);
}

/* says once, until the pipelines are released, why water and glass are drawn as before */
static void
rmb_gbuf_refract_off(const char *why)
{
	if (!refract_told)
	{
		refract_told = 1;
		fprintf(stderr, "ref_metal: r_refract is off: %s\n", why);
	}
}

/* made at the first view that wants them, tried once until the pipelines are released */
static int
rmb_gbuf_refract_pipes(void)
{
	NSError *e = nil;

	if (!refract_pipes_state)
	{
		refract_pipes_state = -1;

		/* the fragment functions read the picture as it stands at their pixel */
		if (![rmb_device supportsFamily:MTLGPUFamilyApple1])
		{
			rmb_gbuf_refract_off("this GPU has no framebuffer fetch");
			return 0;
		}

		rmb_gbuf_state(&refract_pipe, rmb_gbuf_new_refract(@"rm_fragment_world_color_refract", &e));
		rmb_gbuf_state(&refract_mirror_pipe, refract_pipe ? rmb_gbuf_new_refract(@"rm_fragment_rtw_trans_refract", &e) : nil);

		if (refract_pipe && refract_mirror_pipe)
		{
			refract_pipes_state = 1;
		}
		else
		{
			fprintf(stderr, "ref_metal: r_refract: %s\n", e ? e.localizedDescription.UTF8String : "a function is missing");
			rmb_gbuf_refract_off("its pipelines were not built");
		}
	}

	return refract_pipes_state > 0;
}

/* one of the two copies, of what from is like; 0 when it is not made */
static int
rmb_gbuf_refract_tex(__strong id<MTLTexture> *slot, id<MTLTexture> from, const char *name)
{
	if (*slot && ((*slot).width == from.width) && ((*slot).height == from.height) && ((*slot).pixelFormat == from.pixelFormat))
	{
		return 1;
	}

	rmb_gbuf_tex(slot, rmb_gbuf_new(from.pixelFormat, (int)from.width, (int)from.height, MTLTextureUsageShaderRead));

	if (!*slot)
	{
		rmb_gbuf_refract_off("a copy of the picture was not made");
		return 0;
	}

	fprintf(stderr, "ref_metal: r_refract's copy of the %s %dx%d: %zu bytes allocated\n", name, (int)from.width,
			(int)from.height, rmb_gbuf_alloc(*slot));
	return 1;
}

int
rmb_gbuf_set_refract(const rm_refract_view_t *v)
{
	id<MTLTexture> target;
	id<MTLCommandBuffer> cmd;
	id<MTLBlitCommandEncoder> blit;

	refract_made = 0;

	/* only the forward pass of a GBUFFER view, and not the picture of the bloom's sources, where these faces are covers */
	if (!v || (pass_kind != RMB_GB_PASS_MOTION) || (view_path != RM_GB_PATH_GBUFFER) || glow_target || !t_depth ||
		!rmb_gbuf_refract_pipes())
	{
		return 0;
	}

	@autoreleasepool
	{
		target = rmb_gbuf_target();

		if (!target || (target.width != t_depth.width) || (target.height != t_depth.height) ||
			!rmb_gbuf_refract_tex(&t_fcolor, target, "picture") || !rmb_gbuf_refract_tex(&t_fdepth, t_depth, "depth"))
		{
			return 0;
		}

		/* the view's pass is closed for the copies, its depth and stencil kept, and opened again with all that it had */
		rmb_frame_close_pass_keep();
		cmd = rmb_frame_cmd();
		blit = cmd ? [cmd blitCommandEncoder] : nil;

		if (blit)
		{
			[blit copyFromTexture:target toTexture:t_fcolor];
			[blit copyFromTexture:t_depth toTexture:t_fdepth];
			[blit endEncoding];
		}

		if (!rmb_gbuf_open_motion(0, 0, 0) || !blit)
		{
			return 0;
		}
	}

	refract_u = *v;
	refract_made = 1;
	return 1;
}

int
rmb_gbuf_refract_bind(id<MTLRenderCommandEncoder> enc, int pipe, int kind)
{
	id<MTLRenderPipelineState> ps;
	rmb_rtfx_io_t io = { 0 };
	rm_refract_view_t u;

	if (!refract_made || (pass_kind != RMB_GB_PASS_MOTION) || (view_path != RM_GB_PATH_GBUFFER) || glow_target ||
		(pipe != RM_PIPE_WORLD_TEXC_BLEND) || (kind <= 0) || (kind >= MTL_RFR_KINDS) || !t_fcolor || !t_fdepth)
	{
		return 0;
	}

	/*
	 * which pipeline the stock state bound (rmb_gbuf_pipe3d's rule): the motion pass's own, or an effect's forward one,
	 * which for a translucent face is the water's reflection (rm_rtfx_pipe), whose picture and view are bound with it
	 */
	switch (rm_rtfx_pipe(pass_kind, pipe, view_surf, rm_rtfx_forward, &io))
	{
		case RM_RTFX_PIPE_MOTION:
			ps = refract_pipe;
			break;
		case RM_RTFX_PIPE_FORWARD:
			ps = refract_mirror_pipe;
			break;
		default:
			ps = nil;
			break;
	}

	io.pipe = nil;

	if (!ps)
	{
		return 0;
	}

	/* a float16 variant that was not built: the stock pipeline stays bound, and the draw is the stock one */
	if (!rmb_fmt_bind(enc, ps))
	{
		return 0;
	}

	u = refract_u;
	u.set[0] = (float)kind;
	[enc setFragmentBytes:&u length:sizeof(u) atIndex:9];
	[enc setFragmentTexture:t_fcolor atIndex:9];
	[enc setFragmentTexture:t_fdepth atIndex:10];
	return 1;
}

/* r_burst: TASK428's copy of the level's depth while the forward pass of a G-buffer view that made it is open, else nil */
id<MTLTexture>
rmb_gbuf_soft_depth(void)
{
	return (soft_made && (pass_kind == RMB_GB_PASS_MOTION) && (view_path == RM_GB_PATH_GBUFFER)) ? t_sdepth : nil;
}

void
rmb_gbuf_set_forward(unsigned code)
{
	fwd_code = code;
}

void
rmb_gbuf_set_show_proj(float a, float b)
{
	show_a = a;
	show_b = b;
}

id<MTLDepthStencilState>
rmb_gbuf_region_ds(int ds, id<MTLDepthStencilState> stock, unsigned *ref)
{
	/* the rule is rm_gb_region_ref's (host-tested); nothing marks outside the region view */
	*ref = view_region ? rm_gb_region_ref(show_what, view_path, pass_kind, ds == RMB_DS_STENCIL_SHADOW, fwd_code) : 0u;

	if (!*ref || (ds < 0) || (ds >= RMB_DS_COUNT) || !rg_states[ds])
	{
		*ref = 0u;
		return stock;
	}

	return rg_states[ds];
}

void
rmb_gbuf_set_show(int what)
{
	show_what = what;
}

void
rmb_gbuf_set_material(unsigned material)
{
	mv.material = material;
}

void
rmb_gbuf_set_alias_extra(const rm_gb_avx_t *x, unsigned n)
{
	alias_x = x;
	alias_nx = n;
}

void
rmb_gbuf_set_dyn_normals(const float (*n)[4], unsigned nv)
{
	dyn_n = n;
	dyn_nn = nv;
}

void
rmb_gbuf_set_world_normals(int nbuf)
{
	world_nbuf = nbuf;
}

void
rmb_gbuf_set_surface(int on)
{
	surf_want = on != 0;
}

void
rmb_gbuf_set_detail(int picture, int plate, int pack, float shine)
{
	detail_shine = shine;
	detail_tex = picture;
	detail_plate = plate;
	detail_pack = pack;
	memset(&detail_wall, 0, sizeof(detail_wall));
	detail_wall.pack = pack;
	detail_shapes = detail_plain = 0;
}

void
rmb_gbuf_set_detail_lights(const rm_plights_t *l)
{
	detail_lights = *l;
}

void
rmb_gbuf_set_detail_wall(const rm_detail_t *d, int shapes, int plain)
{
	detail_wall = *d;
	detail_shapes = shapes;
	detail_plain = plain;
}

float
rmb_gbuf_detail_shine(void)
{
	return detail_shine;
}

int
rmb_gbuf_detail_packed(void)
{
	return view_detail && detail_pack;
}

void
rmb_gbuf_set_skin(const rmb_alias_draw_t *d)
{
	skin_d = (d && d->skin_lo && d->skin_hi) ? d : NULL;
}

void
rmb_gbuf_set_flatlight(float level)
{
	flat_level = level;
}

float
rmb_gbuf_flatlight(void)
{
	return (pass_kind == RMB_GB_PASS_RASTER) ? flat_level : 0.0f;
}

/* the motion uniforms at vertex and fragment buffer 3: the set ones, or the draw's matrix twice (no motion) */
void
rmb_gbuf_bind_motion(id<MTLRenderCommandEncoder> enc, const float *mvp, const rm_viewport_t *vp)
{
	rm_gb_uniforms_t u;

	if ((pass_kind != RMB_GB_PASS_RASTER) && (pass_kind != RMB_GB_PASS_MOTION))
	{
		return;
	}

	if (mv_set)
	{
		u = mv;
	}
	else
	{
		memset(&u, 0, sizeof(u));
		memcpy(u.cur, mvp, sizeof(u.cur));
		memcpy(u.prev, mvp, sizeof(u.prev));
		u.nrm[0] = u.nrm[5] = u.nrm[10] = u.nrm[15] = 1;
	}

	u.half_vp[0] = (float)(vp->w * 0.5);
	u.half_vp[1] = (float)(vp->h * 0.5);
	[enc setVertexBytes:&u length:sizeof(u) atIndex:3];
	[enc setFragmentBytes:&u length:sizeof(u) atIndex:3];

	/* what the effects' forward pipelines read (RT6, TASK58: the reflection's), while the view traced */
	if (pass_kind == RMB_GB_PASS_MOTION)
	{
		fx_fwd.enc = enc;
		rm_rtfx_bind(&fx_fwd);
		fx_fwd.enc = nil;
	}
}

/* n bytes of the frame ring at vertex buffer 2, filled by the caller; 0 when the ring is full */
static void *
rmb_gbuf_ring2(id<MTLRenderCommandEncoder> enc, size_t n)
{
	__strong id<MTLBuffer> buf = nil;
	size_t ofs = 0;
	void *p = rmb_frame_ring_take(n, &buf, &ofs);

	if (p)
	{
		[enc setVertexBuffer:buf offset:ofs atIndex:2];
	}

	return p;
}

/* a world draw in the raster: its normals at buffer 2 (the static ones, or a dynamic draw's nv); 0 when it cannot be made */
int
rmb_gbuf_bind_world(id<MTLRenderCommandEncoder> enc, int dynamic, unsigned nv)
{
	if (pass_kind != RMB_GB_PASS_RASTER)
	{
		return 1;
	}

	/* TASK432: what the detail's pipeline reads, when rmb_gbuf_pipe3d gave this draw that one */
	if (detail_bound)
	{
		id<MTLTexture> dt = rmb_texture_for_draw(detail_tex);
		id<MTLTexture> pt = rmb_texture_for_draw(detail_plate);
		id<MTLTexture> st = detail_shapes ? rmb_texture_for_draw(detail_shapes) : dt;
		id<MTLTexture> wt = detail_plain ? rmb_texture_for_draw(detail_plain) : dt;

		if (!dt || !st || !pt || !wt)
		{
			return 0;
		}

		[enc setVertexBytes:&detail_lights length:sizeof(detail_lights) atIndex:5];
		[enc setFragmentBytes:&detail_lights length:sizeof(detail_lights) atIndex:5];
		[enc setFragmentBytes:&detail_wall length:sizeof(detail_wall) atIndex:6];
		[enc setFragmentTexture:dt atIndex:2];
		[enc setFragmentTexture:st atIndex:3];
		[enc setFragmentTexture:pt atIndex:4];
		[enc setFragmentTexture:wt atIndex:5];
	}

	/*
	 * TASK131: the surface attachment's tag at buffer 4, the draw's entity
	 * (the motion uniforms', RM_GB_EntityMotion) for a draw from the world's
	 * vertex buffer; 0 for a dynamic draw, whose vertices are not that buffer's.
	 */
	if (view_surf)
	{
		const uint32_t tag = dynamic ? 0u : mtl_rts_gb_tag(mv_set ? mv.ent : 0u);

		[enc setVertexBytes:&tag length:sizeof(tag) atIndex:4];
	}

	if (!dynamic)
	{
		id<MTLBuffer> nb = world_nbuf ? rmb_static_buffer(world_nbuf) : nil;

		if (!nb)
		{
			return 0;
		}

		[enc setVertexBuffer:nb offset:0 atIndex:2];
		return 1;
	}

	{
		float (*n)[4] = rmb_gbuf_ring2(enc, (size_t)nv * sizeof(float[4]));

		if (!n)
		{
			dyn_n = NULL;
			return 0;
		}

		if (dyn_n && (dyn_nn == nv))
		{
			memcpy(n, dyn_n, (size_t)nv * sizeof(float[4]));
		}
		else
		{
			memset(n, 0, (size_t)nv * sizeof(float[4]));
		}
	}

	dyn_n = NULL;
	return 1;
}

/*
 * An alias draw whose vertex function is rm_vertex_alias_gb (the raster's,
 * and the opaque ones of a motion pass): the per-vertex data at buffer 2,
 * the set data when it has nv entries, else each vertex's own position
 * (no motion of its own) and no normal. 0 when the ring is full.
 */
int
rmb_gbuf_bind_alias(id<MTLRenderCommandEncoder> enc, int pipe, const rm_avert_t *v, unsigned nv)
{
	rm_gb_avx_t *x;
	unsigned i;
	const int opaque = (pipe == RM_PIPE_ALIAS) || (pipe == RM_PIPE_ALIAS_ATEST) || (pipe == RM_PIPE_ALIAS_SHELL);

	/* TASK437: what the pipeline of a skin with detail reads, when rmb_gbuf_pipe3d gave this draw one */
	if (skin_bound)
	{
		id<MTLTexture> lo = rmb_texture_for_draw(skin_d->skin_lo), hi = rmb_texture_for_draw(skin_d->skin_hi);

		if (!lo || !hi)
		{
			return 0;
		}

		[enc setFragmentTexture:lo atIndex:6];
		[enc setFragmentTexture:hi atIndex:7];
		[enc setFragmentBytes:skin_d->skin length:sizeof(skin_d->skin) atIndex:7];
	}

	if (!((pass_kind == RMB_GB_PASS_RASTER) || ((pass_kind == RMB_GB_PASS_MOTION) && opaque)))
	{
		alias_x = NULL;
		return 1;
	}

	x = rmb_gbuf_ring2(enc, (size_t)(nv ? nv : 1) * sizeof(rm_gb_avx_t));

	if (!x)
	{
		alias_x = NULL;
		return 0;
	}

	if (alias_x && (alias_nx == nv))
	{
		memcpy(x, alias_x, (size_t)nv * sizeof(rm_gb_avx_t));
	}
	else
	{
		for (i = 0; i < nv; i++)
		{
			memcpy(x[i].prev, v[i].pos, sizeof(x[i].prev));
			memset(x[i].normal, 0, sizeof(x[i].normal));
		}
	}

	alias_x = NULL;
	return 1;
}

/* the frame ended: no pass of a view is open */
void
rmb_gbuf_frame_reset(void)
{
	pass_kind = RMB_GB_PASS_NONE;
	rm_rtfx_view_end();
	mv_set = 0;
	alias_x = NULL;
	dyn_n = NULL;
}

/* the attachments and pipelines, released with the frame's targets (rmb_encode_release) */
void
rmb_gbuf_release(void)
{
	@autoreleasepool
	{
		rmb_gbuf_free_textures();
		rmb_gbuf_free_pipes();
		pipes_state = 0;
	}

	rmb_gbuf_frame_reset();
}

int
rmb_gbuf_size(int *w, int *h)
{
	*w = t_w;
	*h = t_h;
	return t_depth != nil;
}

id<MTLTexture>
rmb_gbuf_depth(void)
{
	return t_depth;
}

id<MTLTexture>
rmb_gbuf_motion(void)
{
	return t_motion;
}
