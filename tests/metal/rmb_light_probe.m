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
 * =======================================================================
 *
 * Offscreen GPU probe of the ray-traced light's path (TASK196, HD6): the
 * real back ends (rmb_gbuf.m, included here for its attachments, with
 * rmb_rt.m, rmb_rtsun.m, rmb_rtao.m, rmb_rtdir.m, rmb_rtshadow.m and
 * rmb_rtwater.m linked) over the renderer's shader library, on an 8 x 8 view of a floor
 * under a sky triangle, with no window and no layer. Each case traces, resolves through
 * rmb_gbuf_resolve into a target of the path's format and reads one sunlit
 * pixel back: above 1 under r_hdr 1 (the value the arithmetic gives), at
 * most 1 at r_hdr 0. Each runs the sequence 0, 1, 0, 1 of a live switch, and
 * the light every trace hands on and the pipeline of the sun's render-stage
 * pass must be of the format in force at every step.
 *
 * Then the shadows' dynamic light (dlights): over a lightmap bright enough
 * to pass white, a view with a light that does not reach the pixel gives
 * the value of the view without one, a faint one a value just above it,
 * and a strong one a value above white under r_hdr 1 alone, for each
 * resolve that adds the term and with the AO or the sun in view.
 *
 * Then the render stage's fallback (fallback, FIX379): MTL_RT_STAGE_FAIL
 * makes the pass of the shadows, the AO, the sun and the water refuse, and
 * the compute dispatch must draw that same view, every byte of it.
 *
 * Then the tiles (tiles, TASK420): the sun accumulated and filtered over
 * views of 24 x 24 pixels, nine tiles, with traced and untraced parts that
 * change and a shadow edge on and off the tiles' borders, from the library
 * and from a second one, the same shaders with the tiles' skips taken out
 * of common/mtl_rtd_math.h: every byte of every view's light is the same.
 *
 * Usage: rmb_light_probe <ref_metal.metallib> <the one without skips>.
 * Run by tests/check-ref-metal.sh, with mutants of the back ends it must fail. It
 * skips, saying so, without a Metal device or ray tracing.
 *
 * =======================================================================
 */

#include "rmb_gbuf.m"

#include "header/rm_rt.h"
#include "header/rm_rtao.h"
#include "header/rm_rtdir.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtshadow.h"
#include "header/rm_rtsun.h"
#include "header/rm_rtwater.h"
#include "common/mtl_shader_math.h"

/* a probe built where the Metal compiler is not installed names another source of the library here */
#ifndef RMB_PROBE_LIBRARY
#define RMB_PROBE_LIBRARY(path) \
	[rmb_device newLibraryWithURL:[NSURL fileURLWithPath:@(path)] error:nil]
#endif

#define SIDE 8
#define STYLES 256

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s (%s, step %d, r_hdr %d)\n", __FILE__, __LINE__, #cond, what, step, hdr); \
		} \
	} while (0)

/* the case in force: its name, its step of 0, 1, 0, 1 and r_hdr */
static const char *what = "open";
static int step, hdr;

/* ---- what the linked back ends take from the rest of the renderer --------------------- */

id<MTLDevice> rmb_device;
id<MTLCommandQueue> rmb_queue;
rm_ledger_t rmb_ledger;
rmb_stats_t rmb_counts;

static id<MTLLibrary> lib;
static id<MTLBuffer> verts, tris, ring;
static size_t ring_at;
static id<MTLTexture> target;
static id<MTLCommandBuffer> cmdbuf;
static id<MTLRenderCommandEncoder> pass_enc;
static unsigned long frame_no;
static int passes;
static int fx_water;       /* the reflections are on */
static NSMapTable *descs;   /* a pipeline's descriptor, for its variant (rmb_fmt_bind) and its light's format */

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

int
rmb_hdr_on(void)
{
	return hdr;
}

id<MTLLibrary>
rmb_library(void)
{
	return lib;
}

id<MTLRenderPipelineState>
rmb_new_render_pipe(MTLRenderPipelineDescriptor *d, NSError **e)
{
	id<MTLRenderPipelineState> ps = [rmb_device newRenderPipelineStateWithDescriptor:d error:e];

	if (ps)
	{
		[descs setObject:[d copy] forKey:ps];
	}

	return ps;
}

/*
 * As rmb_resource.m's: a pipeline for a BGRA8Unorm target is bound as its
 * RGBA16Float variant under r_hdr 1. One that draws a light must be of the
 * light's format, or it is not bound (a draw with it has no defined result).
 */
int
rmb_fmt_bind(id<MTLRenderCommandEncoder> enc, id<MTLRenderPipelineState> ps)
{
	MTLRenderPipelineDescriptor *d = ps ? [[descs objectForKey:ps] copy] : nil;
	const MTLPixelFormat light = d ? d.colorAttachments[1].pixelFormat : MTLPixelFormatInvalid;

	if (!enc || !d)
	{
		return 0;
	}

	if ((light == MTLPixelFormatRGBA16Unorm) || (light == MTLPixelFormatRGBA16Float))
	{
		CHECK(light == (hdr ? MTLPixelFormatRGBA16Float : MTLPixelFormatRGBA16Unorm));

		if (light != (hdr ? MTLPixelFormatRGBA16Float : MTLPixelFormatRGBA16Unorm))
		{
			return 0;
		}
	}

	if (hdr && (d.colorAttachments[0].pixelFormat == MTLPixelFormatBGRA8Unorm))
	{
		d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
		ps = [rmb_device newRenderPipelineStateWithDescriptor:d error:nil];
	}

	[enc setRenderPipelineState:ps];
	return ps != nil;
}

id<MTLCommandBuffer>
rmb_frame_cmd(void)
{
	return cmdbuf;
}

unsigned long
rmb_frame_next(void)
{
	return frame_no;
}

void
rmb_frame_close_pass(void)
{
	[pass_enc endEncoding];
	pass_enc = nil;
}

void
rmb_frame_close_pass_keep(void)
{
	rmb_frame_close_pass();
}

id<MTLCommandBuffer>
rmb_frame_compute(unsigned long *frame)
{
	rmb_frame_close_pass();
	*frame = frame_no;
	return cmdbuf;
}

/* the resolve's pass alone: the forward pass after it draws nothing here */
id<MTLRenderCommandEncoder>
rmb_frame_open_pass(MTLRenderPassDescriptor *rp, int with_depth, int stencil, int keep)
{
	(void)with_depth;
	(void)stencil;
	(void)keep;
	rmb_frame_close_pass();

	/* and the reflections' blend */
	if (passes++ > fx_water)
	{
		return nil;
	}

	pass_enc = [cmdbuf renderCommandEncoderWithDescriptor:rp];
	return pass_enc;
}

id<MTLTexture>
rmb_frame_color(void)
{
	return target;
}

void *
rmb_frame_ring_take(size_t n, __strong id<MTLBuffer> *buf, size_t *ofs)
{
	const size_t at = (ring_at + 255) & ~(size_t)255;

	if (at + n > ring.length)
	{
		return NULL;
	}

	ring_at = at + n;
	*buf = ring;
	*ofs = at;
	return (char *)ring.contents + at;
}

int
rmb_commit_wait(id<MTLCommandBuffer> cmd)
{
	[cmd commit];
	[cmd waitUntilCompleted];
	return cmd.status == MTLCommandBufferStatusCompleted;
}

id<MTLBuffer>
rmb_static_buffer(int bid)
{
	return (bid == 1) ? verts : tris;
}

void rmb_upload_flush(void) {}
id<MTLTexture> rmb_texture_for_draw(int tid) { (void)tid; return nil; }
id<MTLRenderPipelineState> rmb_pipe3d(int i) { (void)i; return nil; }
int rmb_retro_pass_view(id<MTLTexture> t, int x, int y, int w, int h, int board, float expo)
{ (void)t; (void)x; (void)y; (void)w; (void)h; (void)board; (void)expo; return 0; }
int rmb_fx_ready(void) { return 0; }
void rmb_fx_set_gbuffer(id<MTLTexture> normal, id<MTLTexture> albedo) { (void)normal; (void)albedo; }
int rmb_fx_upscale(id<MTLTexture> color, id<MTLTexture> depth, id<MTLTexture> motion, id<MTLTexture> frame)
{ (void)color; (void)depth; (void)motion; (void)frame; return 0; }

/* ---- the effects' table, as the case wants it ------------------------------------------ */

static int fx_ao, fx_sun, fx_dir;   /* fx_dir 2: a dynamic light in the sun's place */
static int fx_rts;         /* the shadows are on */
static float dlight;       /* the intensity of the view's dynamic light, 50 units above the floor; 0: none in the view */
static float dcolor;       /* its colour, each channel */
static int ao_resolve;    /* the AO makes its light in the resolve, on the render stage: it hands none on */
static int own_resolve;   /* an effect resolves the view itself: the AO there, or the shadows where they traced */
static MTLPixelFormat light_fmt;   /* the last light a trace handed on */

static int ceiling;        /* the fallback's scene: half the view under a ceiling, one raster whatever the effect; 2: its floor is opaque water */
static int refuse;         /* MTL_RT_STAGE_FAIL names the effect in view: 1 its pass is refused in this view, 2 it was before */
static int ready;          /* the back end's last answer to the stage asked for (RM_RTG_STAGE_READY_*) */
static unsigned char frame[SIDE * SIDE * 8];   /* the last view's target */

int rm_rtfx_is_switch(const char *name) { (void)name; return 0; }   /* rm_rtgate.c's gate, not asked here */
int rm_rtfx_pipe(int pass, int pipe, int surf, int (*forward)(rmb_rtfx_io_t *io), rmb_rtfx_io_t *io)
{ (void)pass; (void)pipe; (void)surf; (void)forward; (void)io; return 0; }
void rm_rtfx_mark(rmb_rtfx_io_t *io) { if (fx_water) { rmb_rtw_fx_mark(io); } }
void rm_rtfx_show(rmb_rtfx_io_t *io) { (void)io; }
void rm_rtfx_post(rmb_rtfx_io_t *io) { if (fx_water) { rmb_rtw_fx_post(io); } }
int rm_rtfx_forward(rmb_rtfx_io_t *io) { (void)io; return 0; }
void rm_rtfx_bind(rmb_rtfx_io_t *io) { (void)io; }
void rm_rtfx_view_end(void) {}

/* the light a trace handed on: there, and of the format in force */
static void
light_check(rmb_rtfx_io_t *io)
{
	const MTLPixelFormat want = hdr ? MTLPixelFormatRGBA16Float : MTLPixelFormatRGBA16Unorm;

	light_fmt = io->light.pixelFormat;
	CHECK(io->light != io->lightmap);
	CHECK(light_fmt == want);
}

int
rm_rtfx_resolve(rmb_rtfx_io_t *io)
{
	const int drew = (fx_rts && rmb_rts_fx_resolve(io)) || (fx_ao && rmb_rtao_fx_resolve(io));

	CHECK(drew == own_resolve);
	return drew;
}

void
rm_rtfx_trace(rmb_rtfx_io_t *io)
{
	if (fx_dir)
	{
		rmb_rtdir_fx_trace(io);
		light_check(io);
	}

	if (fx_rts)
	{
		rmb_rts_fx_trace(io);
	}

	if (fx_ao)
	{
		rmb_rtao_fx_trace(io);

		if (!ao_resolve)
		{
			light_check(io);
		}
	}

	if (fx_sun)
	{
		rmb_rtsun_fx_trace(io);
		light_check(io);
	}
}

/* ---- the view -------------------------------------------------------------------------- */

/* the G-buffer of a floor facing +z, the world's or opaque water: depth 0.5, light v, albedo a, no motion, in the raster's order; its pass is left open for the marks */
static void
gbuffer(double v, double al)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	const struct
	{
		id<MTLTexture> t;
		MTLClearColor c;
	} a[5] = {
		{ t_albedo, MTLClearColorMake(al, al, al, 1) },
		{ t_normal, MTLClearColorMake(0.5, 0.5, 1, 1) },
		{ t_material, MTLClearColorMake((ceiling == 2) ? MTL_GB_MAT_WATER : MTL_GB_MAT_WORLD, 0, 0, 0) },
		{ t_motion, MTLClearColorMake(0, 0, 0, 0) },
		{ t_light, MTLClearColorMake(v, v, v, 1) }
	};
	int i;

	for (i = 0; i < 5; i++)
	{
		rp.colorAttachments[i].texture = a[i].t;
		rp.colorAttachments[i].loadAction = MTLLoadActionClear;
		rp.colorAttachments[i].clearColor = a[i].c;
		rp.colorAttachments[i].storeAction = MTLStoreActionStore;
	}

	rp.depthAttachment.texture = t_depth;
	rp.depthAttachment.loadAction = MTLLoadActionClear;
	rp.depthAttachment.clearDepth = 0.5;
	rp.depthAttachment.storeAction = MTLStoreActionStore;
	raster_enc = pass_enc = [cmdbuf renderCommandEncoderWithDescriptor:rp];
}

/* the back end's answer to a view asked of the render stage or not */
static void
ready_check(int got, int stage)
{
	ready = got;
	CHECK(got == ((stage && (refuse < 2)) ? RM_RTG_STAGE_READY_YES : RM_RTG_STAGE_READY_NO));
}

/*
 * One view: the scene, the effects of the case, the resolve (GL_COMBINE at
 * scale 2, so light 3 on albedo 0.5 is 3; without an effect, and
 * where the AO resolves the view itself, 1 on 1, which is 2; with the
 * shadows 0.8 on 0.9, 1.44), the pixel read back. lit: the sun's ray meets the sky triangle, else
 * it passes it; stage: the effect asked
 * of the render stage; div: its divisor; acc:
 * the accumulation, 1 with the denoisers, 2 without.
 */
static void
view_draw(int lit, int stage, unsigned div, int acc, float px[4])
{
	static const float inv[16] = { 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static float styles[3 * STYLES];
	static unsigned seq;
	/* 400 less the 50 units to the floor, in the lightmap's 255ths, is 1.37 */
	const rm_rtdir_dlight_t above = { { 0, 0, 50, 400 }, { 1, 1, 1, 0 } };
	const rm_gb_resolve_t r = { .env = MTL_LM_COMBINE, .scale = 2.0f };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rt_frame_stats_t fs;
	rm_rtt_view_t tv;
	id<MTLBuffer> out = [rmb_device newBufferWithLength:SIDE * 256 options:MTLResourceStorageModeShared];
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
			(MTLPixelFormat)rm_hdr_format(hdr) width:SIDE height:SIDE mipmapped:NO];
	id<MTLBlitCommandEncoder> be;
	int i;

	memset(&fs, 0, sizeof(fs));
	memset(&tv, 0, sizeof(tv));
	tv.seq = ++seq;
	tv.alpha = 0.25f;
	rmb_rtt_set_denoise(acc == 1);
	td.storageMode = MTLStorageModePrivate;
	td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	target = [rmb_device newTextureWithDescriptor:td];
	frame_no++;
	ring_at = 0;
	passes = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));
	ao_resolve = fx_ao && stage && !refuse && (div == 1);
	own_resolve = ao_resolve || (fx_rts && (dlight > 0));

	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);

	if (fx_dir)
	{
		rm_rtdir_view_t v;

		memset(&v, 0, sizeof(v));
		memcpy(v.inv, inv, sizeof(inv));
		v.vp[2] = v.vp[3] = SIDE;
		v.exposure = 2;   /* of the dynamic light: the sun is added after it */
		v.sun_dir[0] = lit ? 0 : 0.8f;
		v.sun_dir[2] = lit ? 1 : 0.6f;
		v.sun[0] = v.sun[1] = v.sun[2] = (fx_dir == 1) ? 3.0f : 0.0f;
		CHECK(rmb_rtdir_prepare(SIDE, SIDE));
		rmb_rtdir_set_dlights(&above, (fx_dir == 2) ? 1 : 0);
		rmb_rtdir_set_view(&v, styles);
		CHECK(rmb_rtdir_temporal(acc ? &tv : NULL, SIDE, SIDE) == !!acc);
	}

	if (fx_rts)
	{
		const rm_rts_light_t l = { { 0, 0, 50, dlight }, { dcolor, dcolor, dcolor, 0 } };
		rm_rts_view_t v;

		/* as RM_RTS_View: without a light nothing is prepared and nothing traced */
		memset(&v, 0, sizeof(v));
		memcpy(v.inv, inv, sizeof(inv));
		v.vp[2] = v.vp[3] = SIDE;

		if (dlight > 0)
		{
			CHECK(rmb_rts_prepare(SIDE, SIDE, div));
			rmb_rts_set_view(&v, &l, 1);
			ready_check(rmb_rts_set_stage(stage), stage);
		}
		else
		{
			rmb_rts_set_view(&v, NULL, 0);
		}
	}

	if (fx_ao)
	{
		rm_rtao_view_t v;

		memset(&v, 0, sizeof(v));
		memcpy(v.inv, inv, sizeof(inv));
		v.vp[2] = v.vp[3] = SIDE;
		v.range = ceiling ? 16 : 1;   /* at 1 nothing is this near: the light is the lightmap's */
		v.div = div;
		v.rays = 1;
		CHECK(rmb_rtao_prepare(SIDE, SIDE, div));
		rmb_rtao_set_view(&v);
		{
			const int was = refuse;

			/* at scale 1 the AO follows refused shadows to compute: its own pass is never refused */
			refuse = (fx_rts && (div == 1)) ? 0 : was;
			ready_check(rmb_rtao_set_stage(stage, stage && fx_rts && (dlight > 0)), stage);
			refuse = was;
		}
		CHECK(rmb_rtao_temporal(acc ? &tv : NULL, SIDE, SIDE) == !!acc);
	}

	if (fx_sun)
	{
		rm_rtsun_view_t v;

		memset(&v, 0, sizeof(v));
		memcpy(v.inv, inv, sizeof(inv));
		v.vp[2] = v.vp[3] = SIDE;
		v.dir[0] = lit ? 0 : 0.8f;
		v.dir[2] = lit ? 1 : 0.6f;
		v.sun[0] = v.sun[1] = v.sun[2] = 2.5f;   /* over the lightmap's 0.5 */
		v.floor_ = 1;                            /* no lightmap is too bright for the sun */
		v.div = div;
		CHECK(rmb_rtsun_prepare(SIDE, SIDE, div));
		rmb_rtsun_set_view(&v);
		CHECK(rmb_rtsun_temporal(acc ? &tv : NULL, (SIDE + div - 1) / div, (SIDE + div - 1) / div) == !!acc);
		ready_check(rmb_rtsun_set_stage(stage), stage);
	}

	if (fx_water)
	{
		rm_rtw_view_t v;

		/* r_rt_water_hits 1, the default: what a reflection meets, the picture does not show, is shaded where it is */
		memset(&v, 0, sizeof(v));
		memcpy(v.inv, inv, sizeof(inv));
		v.vp[2] = v.vp[3] = SIDE;
		v.eye[2] = 50;
		v.amp = 0.08f;
		v.reflect = 0.5f;
		v.scale = 1;
		CHECK(rmb_rtw_prepare(SIDE, SIDE, 1, div));
		rmb_rtw_set_view(&v);
		ready_check(rmb_rtw_set_stage(stage), stage);
	}

	/* the raster, as in a frame behind the scene and the effects' views */
	if (fx_rts && !ceiling)
	{
		gbuffer(0.8, 0.9);
	}
	else
	{
		const double v = (fx_dir || fx_sun || ceiling || (fx_ao && !ao_resolve)) ? 0.5 : 1;

		gbuffer(v, v);
	}

	view_scaled = view_surf = 0;
	pass_kind = RMB_GB_PASS_RASTER;
	(void)rmb_gbuf_resolve(&r);   /* 0: the forward pass is not opened here */
	CHECK(passes == 2 + fx_water);
	rmb_frame_close_pass();

	if (fx_sun)
	{
		CHECK(rmb_rtsun_ran() == ((stage && !refuse) ? RM_RTG_STAGE_RENDER : RM_RTG_STAGE_COMPUTE));
	}

	be = [cmdbuf blitCommandEncoder];
	[be copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
			sourceSize:MTLSizeMake(SIDE, SIDE, 1) toBuffer:out destinationOffset:0 destinationBytesPerRow:256
			destinationBytesPerImage:SIDE * 256];
	[be endEncoding];
	CHECK(rmb_commit_wait(cmdbuf));

	for (i = 0; i < SIDE; i++)
	{
		memcpy(frame + i * SIDE * 8, (const char *)out.contents + i * 256, SIDE * 8);
	}

	for (i = 0; i < 4; i++)
	{
		const char *row = (const char *)out.contents + (SIDE / 2) * 256;

		px[i] = hdr ? (float)((const __fp16 *)row)[(SIDE / 2) * 4 + i] :
			((const unsigned char *)row)[(SIDE / 2) * 4 + i] / 255.0f;
	}
}

/*
 * The live switch 0, 1, 0, 1, two views a step: the pixel is want under
 * r_hdr 1 and want held to 1 at r_hdr 0. Accumulated, the step's second
 * view is in shadow: its pixel still holds some of the first's light, so
 * the history is in use, and the next step's first is want again, so the
 * switch restarted it.
 */
static void
sequence(const char *name, int dir, int ao, int sun, int stage, unsigned div, int acc, float want)
{
	float px[4], lit = 0;
	int i;

	what = name;
	fx_dir = dir;
	fx_ao = ao;
	fx_sun = sun;
	light_fmt = 0;

	for (step = 0; step < 4; step++)
	{
		hdr = step & 1;

		for (i = 0; i < 2; i++)
		{
			const int shadow = acc && i;

			@autoreleasepool
			{
				view_draw(!shadow, stage, div, acc, px);
			}

			if (shadow)
			{
				CHECK((px[0] > (dir ? 0.1f : 0.6f)) && (!hdr || (px[0] < want - 0.1f)));   /* in shadow alone: 0, the lightmap's 0.5 */
				continue;
			}

			lit = px[0];
			CHECK(hdr ? ((lit > 1.0f) == (want > 1.0f)) : (lit <= 1.0f));
			CHECK(fabsf(lit - (hdr ? want : ((want < 1.0f) ? want : 1.0f))) < 0.02f);
		}

		/*
		 * TASK420: the sun's denoiser writes only where the samples about a
		 * pixel differ or lie between 0 and 1. The lit view holds 1
		 * everywhere and the shadowed one after it is below 1 in any case, so
		 * a third view, lit again, reads the denoiser's limit: the history
		 * holds a part of the shadow still, and the light is above 1 only
		 * under r_hdr 1. The next step changes the format, which restarts it.
		 */
		if (sun && !ao && !dir && (acc == 1) && (div == 1) && !stage)
		{
			@autoreleasepool
			{
				view_draw(1, stage, div, acc, px);
			}

			CHECK(px[0] < want - 0.1f);
			CHECK(hdr ? (px[0] > 1.3f) : (px[0] <= 1.0f));
		}

		printf("rmb_light_probe: %s, r_hdr %d: pixel %.4f, light format %lu\n", what, hdr, lit,
				(unsigned long)light_fmt);
	}

	step = 0;
}

/*
 * The shadows' dynamic light (I1 of the slice's review): the limit of a
 * pixel does not depend on a light being in the view, and its value is
 * continuous in the light's term. still is the value under r_hdr 1 with
 * no light: 1 where the raster's light is the resolve's, its raw product
 * where an effect wrote it.
 */
static void
dlights(const char *name, int ao, int sun, int stage, float still)
{
	float none[4], far[4], dim[4], lit[4];
	int i;

	what = name;
	fx_dir = 0;
	fx_ao = ao;
	fx_sun = sun;
	fx_rts = 1;

	for (step = 0; step < 4; step++)
	{
		hdr = step & 1;

		@autoreleasepool
		{
			dlight = 0;
			dcolor = 1;
			view_draw(1, stage, 1, 0, none);
			dlight = 40;    /* 10 units short of the floor */
			view_draw(1, stage, 1, 0, far);
			dlight = 305;   /* near 1 on it, which is 1.8 of the pixel */
			view_draw(1, stage, 1, 0, lit);
			dcolor = 1 / 255.0f;   /* and near 1/255, 0.007 of the pixel */
			view_draw(1, stage, 1, 0, dim);
		}

		CHECK(fabsf(none[0] - (hdr ? still : 1.0f)) < 0.02f);

		for (i = 0; i < 4; i++)
		{
			CHECK(far[i] == none[i]);
			/* the stock store's alpha is the brightest channel with the term, not the lightmap's */
			CHECK(((i == 3) && !hdr) || ((dim[i] >= none[i]) && (dim[i] < none[i] + 0.01f)));
		}

		CHECK(hdr ? (dim[0] > none[0]) : (lit[0] <= 1.0f));
		CHECK(!hdr || ((lit[0] > none[0] + 1.6f) && (lit[0] < none[0] + 1.9f)));
		printf("rmb_light_probe: %s, r_hdr %d: no light %.4f, out of reach %.4f, faint %.4f, near %.4f\n", what, hdr,
				none[0], far[0], dim[0], lit[0]);
	}

	step = fx_rts = 0;
	dlight = 0;
}

/*
 * The scene of ntris triangles and the effects opened anew, as
 * vid_restart does: a refusal is forgotten, and MTL_RT_STAGE_FAIL, set to
 * fail or not at all, is read again.
 */
static int
reopen(const char *fail, unsigned long ntris, char *err, size_t errlen)
{
	const unsigned char mat[2] = { MTL_GB_MAT_SKY, MTL_GB_MAT_WORLD };
	const unsigned shade[2] = { mtl_rtw_shade_pack(MTL_RTW_SHADE_NOTEX, MTL_RTW_SHADE_NOLM, MTL_RTW_SF_SKY),
		mtl_rtw_shade_pack(0, MTL_RTW_SHADE_NOLM, 0) };
	const rmb_rt_range_t range = { 0, ntris };
	const int white = 1;   /* no such texture: shaded white */
	rm_rt_map_stats_t ms;

	rmb_rts_close();
	rmb_rtao_close();
	rmb_rtsun_close();
	rmb_rtw_close();
	rmb_rt_close();

	if (fail ? setenv("MTL_RT_STAGE_FAIL", fail, 1) : unsetenv("MTL_RT_STAGE_FAIL"))
	{
		return 0;
	}

	if (!rmb_rt_open(err, errlen) || !rmb_rt_build_map(1, 2, &range, 1, mat, ntris, &ms) ||
		!rmb_rtsun_open(err, errlen) || !rmb_rtao_open(err, errlen) || !rmb_rts_open(err, errlen) ||
		!rmb_rtw_open(err, errlen) || !rmb_rtw_ws_ok(err, errlen))
	{
		return 0;
	}

	rmb_rtw_set_shade(shade, ntris);
	rmb_rtw_set_textures(&white, 1, 0, NULL);
	return 1;
}

/* the effects of the render stage: the switch's name of each, what turns it on and what its queries ran on */
static const struct
{
	const char *name;
	int *on;
	int (*ran)(void);
} fx[4] = {
	{ "shadows", &fx_rts, rmb_rts_ran },
	{ "ao", &fx_ao, rmb_rtao_ran },
	{ "sun", &fx_sun, rmb_rtsun_ran },
	{ "water", &fx_water, rmb_rtw_ran }
};

/* one view of effect k alone (on 0: of the scene without it), asked of the render stage or not: its bytes in out */
static void
shot(int k, int on, int stage, unsigned div, unsigned char *out)
{
	float px[4];

	*fx[k].on = on;

	@autoreleasepool
	{
		view_draw(1, stage, div, 0, px);
	}

	*fx[k].on = 0;
	memcpy(out, frame, sizeof(frame));
}

/* the rule's answer for effect k with r_rt_stage 1, and the console's line of a view (rm_rt*scene.c) */
static int
rule(int k, unsigned div, int *why)
{
	return (k == 0) ? rm_rtg_stage(1, RM_RTG_RENDER, div, 0, why) :
		(k == 1) ? rm_rtg_stage_ao(1, RM_RTG_RENDER, div, 0, 0, 0, 0, 0, why) :
		(k == 2) ? rm_rtg_stage_sun(1, RM_RTG_RENDER, div, 0, why) : rm_rtg_stage_water(1, RM_RTG_RENDER, div, why);
}

static int
line(int k, unsigned div, int stage, int why, char *buf, size_t len)
{
	return (k == 0) ? rm_rtg_stage_format(stage, why, div, buf, len) :
		(k == 1) ? rm_rtg_stage_ao_format(stage, why, div, buf, len) :
		(k == 2) ? rm_rtg_stage_sun_format(stage, why, buf, len) : rm_rtg_stage_water_format(stage, why, buf, len);
}

/*
 * FIX379: effect k with its render-stage pass refused by MTL_RT_STAGE_FAIL
 * (its name, or all), half the view under a ceiling 4 units above the
 * floor. The view that is refused and the next one, which asks no more, are
 * the compute dispatch's to the byte and not the scene's without the
 * effect; the dispatch is what ran; the first prints nothing, the second
 * that it was the compute dispatch. With another effect named, the pass runs.
 */
static void
fallback(int k, unsigned div, const char *fail)
{
	unsigned char compute[sizeof(frame)], none[sizeof(frame)], got[sizeof(frame)];
	char err[256] = "", buf[256] = "", want[256];
	int view, differ = 0, said = -1;
	size_t i;

	what = fx[k].name;
	ceiling = (k == 3) ? 2 : 1;
	step = (int)div;
	hdr = 1;
	CHECK(reopen(NULL, 2, err, sizeof(err)));
	shot(k, 0, 0, div, none);
	shot(k, 1, 0, div, compute);

	for (i = 0; i < sizeof(frame); i += 8)
	{
		differ += memcmp(compute + i, none + i, 8) != 0;
	}

	CHECK(differ > 0);
	CHECK(reopen(fail, 2, err, sizeof(err)));

	for (view = 0; view < 2; view++)
	{
		int why = RM_RTG_STAGE_WHY_OFF, stage, key;

		CHECK(rule(k, div, &why) == RM_RTG_STAGE_RENDER);
		refuse = 1 + view;
		shot(k, 1, 1, div, got);
		CHECK(!memcmp(got, compute, sizeof(got)));
		CHECK(fx[k].ran() == RM_RTG_STAGE_COMPUTE);
		stage = rm_rtg_stage_taken(RM_RTG_STAGE_RENDER, ready, &why);
		key = rm_rtg_stage_key(stage, why, div);
		CHECK(rm_rtg_stage_due(stage, fx[k].ran(), key, said) == view);
		CHECK(line(k, div, stage, why, buf, sizeof(buf)));
	}

	snprintf(want, sizeof(want), "ref_metal: rt %s: compute dispatch (r_rt_stage 1: the render stage's pass was refused; "
			"the reason is on stderr)", what);
	CHECK(!strcmp(buf, want));
	printf("rmb_light_probe: fallback, MTL_RT_STAGE_FAIL=%s, divisor %u: %d of %d pixels are the effect's; %s\n", fail, div,
			differ, SIDE * SIDE, buf);

	refuse = 0;
	CHECK(reopen(fx[(k + 1) % 4].name, 2, err, sizeof(err)));
	shot(k, 1, 1, div, got);
	CHECK(fx[k].ran() == RM_RTG_STAGE_RENDER);
	step = 0;
}

/*
 * FIX379: the shadows and the AO together, both refused: at both divisors the
 * view and the next are the compute path's to the byte, and it holds both.
 */
static void
fallback_two(unsigned div)
{
	unsigned char compute[sizeof(frame)], shadows[sizeof(frame)], ao[sizeof(frame)], got[sizeof(frame)];
	char err[256] = "";
	int view;

	what = "shadows and ao";
	ceiling = 1;
	step = (int)div;
	hdr = 1;
	CHECK(reopen(NULL, 2, err, sizeof(err)));
	shot(0, 1, 0, div, shadows);
	shot(1, 1, 0, div, ao);
	fx_ao = 1;
	shot(0, 1, 0, div, compute);
	CHECK(memcmp(compute, shadows, sizeof(compute)));
	CHECK(memcmp(compute, ao, sizeof(compute)));
	CHECK(reopen("all", 2, err, sizeof(err)));

	for (view = 0; view < 2; view++)
	{
		refuse = 1 + view;
		fx_ao = 1;
		shot(0, 1, 1, div, got);
		CHECK(!memcmp(got, compute, sizeof(got)));
		CHECK(rmb_rts_ran() == RM_RTG_STAGE_COMPUTE);
		CHECK(rmb_rtao_ran() == RM_RTG_STAGE_COMPUTE);
	}

	printf("rmb_light_probe: fallback of two, MTL_RT_STAGE_FAIL=all, divisor %u: the shadows and the AO\n", div);
	refuse = fx_ao = 0;
	step = 0;
}

/*
 * FIX379: the switch takes a name with blanks after it and nothing else:
 * any other text refuses nothing, so the sun's pass runs.
 */
static void
switch_values(void)
{
	const char *odd[] = { "sunny", "allx", "sun,water", "SUN", "1", " sun", "sun sun sun sun sun sun" };
	unsigned char got[sizeof(frame)];
	char err[256] = "";
	size_t i;

	ceiling = 1;
	step = 1;
	hdr = 1;

	for (i = 0; i < sizeof(odd) / sizeof(odd[0]); i++)
	{
		what = odd[i];
		CHECK(reopen(odd[i], 2, err, sizeof(err)));
		shot(2, 1, 1, 1, got);
		CHECK(rmb_rtsun_ran() == RM_RTG_STAGE_RENDER);
	}

	/* more blanks than a name is long */
	what = "sun and many blanks";
	CHECK(reopen("sun \t                    ", 2, err, sizeof(err)));
	refuse = 1;
	shot(2, 1, 1, 1, got);
	CHECK(rmb_rtsun_ran() == RM_RTG_STAGE_COMPUTE);
	refuse = 0;
	step = 0;
}

/*
 * TASK420: what the tiles leave out changes nothing. The steps are run
 * twice, from the library and from the one without skips (off), which also
 * casts the rays the first is told to leave out (dir[3], where no ray of
 * the view meets the sky). The ceiling's edge throws the shadow: with the
 * sun at slant s it falls on column 12.75 - 6 s. The parts by tile: a
 * tile is traced whole, not at all (too bright, or facing away) or pixel
 * by pixel, by a fixed sequence of numbers, or the whole view is one.
 * Two steps draw 48 x 48 at half the size, whose histories are the same
 * 24 x 24 textures and which writes no tile words.
 */
#define TILES_SIDE 24
#define TILES_LONG (2 * TILES_SIDE)
#define TILES_STEPS (sizeof(tiles_steps) / sizeof(tiles_steps[0]))
#define TILES_NONE 9.0f                 /* the slant of a sun no ray reaches */

static const struct
{
	char part;                      /* 'm' mixed by tile, 'a' all traced, 'n' none */
	unsigned div;
	float slant;
} tiles_steps[] = {
	/* the edge between two tiles (16, 8), then within one */
	{ 'a', 1, -0.55f }, { 'a', 1, -0.55f }, { 'a', 1, 0.8f }, { 'm', 1, 0.8f }, { 'm', 1, -0.55f }, { 'm', 1, -0.55f },
	{ 'm', 1, 0.1f }, { 'm', 1, 0.8f }, { 'm', 1, TILES_NONE }, { 'm', 1, TILES_NONE }, { 'a', 1, TILES_NONE },
	{ 'm', 1, -0.55f }, { 'm', 1, 0.3f }, { 'n', 1, 0.3f }, { 'm', 1, 0.3f }, { 'a', 1, 0.3f },
	/* the words say "no sample" of both histories, the half size writes samples into both, and the words are asked again */
	{ 'n', 1, 0.1f }, { 'n', 1, 0.1f }, { 'n', 1, 0.1f }, { 'n', 1, 0.1f }, { 'a', 2, 0.1f }, { 'a', 2, 0.1f },
	{ 'n', 1, 0.1f }, { 'a', 1, TILES_NONE }, { 'a', 1, TILES_NONE }, { 'm', 1, 0.1f }, { 'm', 1, -0.55f }
};

static unsigned char tiles_light[2][TILES_STEPS][TILES_LONG * TILES_LONG * 8];

static id<MTLTexture>
tiles_texture(MTLPixelFormat f, unsigned side, const void *px, NSUInteger bpp)
{
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:side height:side mipmapped:NO];
	id<MTLTexture> t;

	td.storageMode = MTLStorageModeShared;
	td.usage = MTLTextureUsageShaderRead;
	t = [rmb_device newTextureWithDescriptor:td];
	[t replaceRegion:MTLRegionMake2D(0, 0, side, side) mipmapLevel:0 withBytes:px bytesPerRow:side * bpp];
	return t;
}

/* one step's view: its light in out; every view of both runs has the same parts */
static void
tiles_view(unsigned k, int off, unsigned *rnd, unsigned char *out)
{
	static const float inv[16] = { 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static unsigned char n[TILES_LONG * TILES_LONG][4], m[TILES_LONG * TILES_LONG], l[TILES_LONG * TILES_LONG][4];
	const unsigned div = tiles_steps[k].div, side = TILES_SIDE * div;
	const float s = tiles_steps[k].slant, len = sqrtf(1 + s * s);
	unsigned tile[(TILES_LONG / 8) * (TILES_LONG / 8)], x, y;
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rt_frame_stats_t fs;
	rm_rtt_view_t tv;
	rm_rtsun_view_t v;
	id<MTLBuffer> buf = [rmb_device newBufferWithLength:TILES_LONG * 512 options:MTLResourceStorageModeShared];
	id<MTLTexture> tn, tm, tl, light;
	id<MTLBlitCommandEncoder> be;

	for (x = 0; x < sizeof(tile) / sizeof(tile[0]); x++)
	{
		*rnd = *rnd * 1103515245u + 12345u;
		tile[x] = (*rnd >> 16) % 4;
	}

	for (y = 0; y < side; y++)
	{
		for (x = 0; x < side; x++)
		{
			const unsigned i = y * side + x;
			unsigned kind = tile[(y / 8) * (side / 8) + x / 8];   /* 0, 1 traced; 2 not; 3 by pixel */

			*rnd = *rnd * 1103515245u + 12345u;
			kind = (kind == 3) ? ((*rnd >> 16) & 2) : kind;
			kind = (tiles_steps[k].part == 'a') ? 0 : (tiles_steps[k].part == 'n') ? 2 : kind;
			n[i][0] = n[i][1] = 128;
			n[i][2] = ((kind == 2) && (x & 1)) ? 0 : 255;   /* facing away */
			n[i][3] = 255;
			m[i] = MTL_GB_MAT_WORLD;
			l[i][0] = l[i][1] = l[i][2] = (kind == 2) ? 200 : 64;   /* at the floor and above: too bright */
			l[i][3] = 255;
		}
	}

	memset(&fs, 0, sizeof(fs));
	memset(&tv, 0, sizeof(tv));
	tv.seq = k + 1;
	tv.alpha = 0.25f;
	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_gbuf_textures(RM_GB_PATH_GBUFFER, (int)side, (int)side, 0, 0, 0));
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);

	memset(&v, 0, sizeof(v));
	memcpy(v.inv, inv, sizeof(inv));
	v.vp[2] = v.vp[3] = (float)side;
	v.dir[0] = (s == TILES_NONE) ? 0.99f : s / len;
	v.dir[2] = (s == TILES_NONE) ? 0.141f : 1 / len;
	v.dir[3] = ((s == TILES_NONE) && !off) ? 1 : 0;
	v.sun[0] = v.sun[1] = v.sun[2] = 0.5f;
	v.floor_ = 0.5f;
	v.div = div;
	CHECK(rmb_rtsun_prepare(side, side, div));
	rmb_rtsun_set_view(&v);
	CHECK(rmb_rtsun_temporal(&tv, TILES_SIDE, TILES_SIDE) == 1);
	(void)rmb_rtsun_set_stage(0);
	gbuffer(0.5, 0.5);

	tn = tiles_texture(MTLPixelFormatRGBA8Unorm, side, n, 4);
	tm = tiles_texture(MTLPixelFormatR8Uint, side, m, 1);
	tl = tiles_texture(MTLPixelFormatRGBA8Unorm, side, l, 4);
	light = rmb_rtsun_trace(t_depth, tn, tm, tl, tl);
	CHECK(light != nil);

	if (!light)
	{
		return;
	}

	be = [cmdbuf blitCommandEncoder];
	[be copyFromTexture:light sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
			sourceSize:MTLSizeMake(side, side, 1) toBuffer:buf destinationOffset:0 destinationBytesPerRow:512
			destinationBytesPerImage:side * 512];
	[be endEncoding];
	CHECK(rmb_commit_wait(cmdbuf));

	for (y = 0; y < side; y++)
	{
		memcpy(out + y * side * 8, (const char *)buf.contents + y * 512, side * 8);
	}
}

static void
tiles(const char *off_path)
{
	id<MTLLibrary> with = lib, without = off_path ? RMB_PROBE_LIBRARY(off_path) : nil;
	unsigned k, i, lit = 0, part = 0;
	char err[256] = "";
	int run, differ = 0;

	what = "the tiles";
	hdr = 0;
	CHECK(without != nil);

	if (!without)
	{
		return;
	}

	rmb_rtt_set_denoise(1);

	for (run = 0; run < 2; run++)
	{
		unsigned rnd = 420;

		lib = run ? without : with;
		CHECK(reopen(NULL, 2, err, sizeof(err)));

		for (k = 0; k < TILES_STEPS; k++)
		{
			step = (int)k;

			@autoreleasepool
			{
				tiles_view(k, run, &rnd, tiles_light[run][k]);
			}
		}
	}

	lib = with;

	for (k = 0; k < TILES_STEPS; k++)
	{
		const unsigned px = TILES_SIDE * TILES_SIDE * tiles_steps[k].div * tiles_steps[k].div;
		unsigned bad = 0;

		step = (int)k;

		for (i = 0; i < px; i++)
		{
			const unsigned short *a = (const unsigned short *)tiles_light[1][k] + 4 * i;

			bad += memcmp(tiles_light[0][k] + 8 * i, a, 8) != 0;
			/* of the steps' traced pixels, 64 of 255 without the sun */
			lit += (a[0] > 30000) && (a[0] < 51000);
			part += (a[0] > 17000) && (a[0] < 30000);
		}

		CHECK(bad == 0);
		differ += bad != 0;

		if (bad)
		{
			printf("rmb_light_probe: the tiles: %u of %u pixels of view %u are not those without the skips\n", bad, px, k);
		}
	}

	/* the views hold what they are for: the sun's light, and light between it and the shadow */
	CHECK(lit > 500);
	CHECK(part > 200);
	step = 0;
	printf("rmb_light_probe: the tiles: %u views, %d differ from those without the skips; %u pixels lit, %u in part\n",
			(unsigned)TILES_STEPS, differ, lit, part);
}

int
main(int argc, char **argv)
{
	@autoreleasepool
	{
		/* a sky triangle above the view (material 4), wound either way: the instances cull nothing; the fallback's ceiling, x from 0.5 */
		const float p[6][3] = { { -100, -100, 100 }, { 100, -100, 100 }, { 0, 200, 100 }, { 0.5f, -200, 4 },
			{ 0.5f, 200, 4 }, { 200, 0, 4 } };
		const uint32_t idx[6] = { 0, 1, 2, 3, 4, 5 };
		const rm_rtdir_light_t none = { 0 };
		float v[6][RM_WVERT_STRIDE / sizeof(float)];
		char err[256] = "";
		int i, ok;

		setvbuf(stdout, NULL, _IOLBF, 0);   /* whole lines, between the back ends' on stderr */
		rmb_device = MTLCreateSystemDefaultDevice();

		if (!rmb_device || !rmb_device.supportsRaytracing)
		{
			printf("rmb_light_probe: skipped: no Metal device%s\n", rmb_device ? " with ray tracing" : "");
			return 0;
		}

		memset(v, 0, sizeof(v));

		for (i = 0; i < 6; i++)
		{
			memcpy(v[i], p[i], sizeof(p[i]));
		}

		rmb_queue = [rmb_device newCommandQueue];
		descs = [NSMapTable weakToStrongObjectsMapTable];
		verts = [rmb_device newBufferWithBytes:v length:sizeof(v) options:MTLResourceStorageModeShared];
		tris = [rmb_device newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
		ring = [rmb_device newBufferWithLength:1 << 16 options:MTLResourceStorageModeShared];
		lib = (argc > 1) ? RMB_PROBE_LIBRARY(argv[1]) : nil;
		resolve_pipe = lib ? rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_resolve", NULL) : nil;
		ok = resolve_pipe && reopen(NULL, 1, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&none, 1);
		CHECK(ok);

		if (ok)
		{
			sequence("no effect", 0, 0, 0, 0, 1, 0, 1.0f);   /* the raster's own light keeps the forward pass's clamp */
			sequence("the sun", 0, 0, 1, 0, 1, 0, 3.0f);
			sequence("the sun accumulated and filtered", 0, 0, 1, 0, 1, 1, 3.0f);
			sequence("the sun accumulated", 0, 0, 1, 0, 1, 2, 3.0f);
			sequence("the sun at half size", 0, 0, 1, 0, 2, 0, 3.0f);
			sequence("the AO", 0, 1, 0, 0, 1, 0, 0.5f);
			sequence("the AO under the sun", 0, 1, 1, 0, 1, 1, 3.0f);
			sequence("RT-primary", 1, 0, 0, 0, 1, 0, 3.0f);
			sequence("RT-primary under a dynamic light", 2, 0, 0, 0, 1, 0, 2.756f);
			sequence("RT-primary accumulated", 1, 0, 0, 0, 1, 2, 3.0f);
			sequence("RT-primary accumulated and filtered", 1, 0, 0, 0, 1, 1, 3.0f);

			tiles((argc > 2) ? argv[2] : NULL);
			CHECK(reopen(NULL, 1, err, sizeof(err)));

			dlights("the shadows", 0, 0, 0, 1.0f);
			dlights("the shadows and the AO", 1, 0, 0, 1.44f);
			dlights("the shadows and the sun", 0, 1, 0, 5.92f);

			if (rmb_device.supportsRaytracingFromRender)
			{
				dlights("the shadows on the render stage", 0, 0, 1, 1.0f);
				dlights("the shadows and the AO on the render stage", 1, 0, 1, 1.44f);
				sequence("the sun on the render stage", 0, 0, 1, 1, 1, 0, 3.0f);
				sequence("the AO's own resolve", 0, 1, 0, 1, 1, 0, 2.0f);
				sequence("the sun on the render stage at half size", 0, 0, 1, 1, 2, 0, 3.0f);

				/* the console's setenv ends its value with a blank */
				fx_ao = fx_sun = 0;
				dlight = 305;

				for (i = 0; i < 4; i++)
				{
					char fail[16];

					snprintf(fail, sizeof(fail), "%s ", fx[i].name);
					fallback(i, 1, fail);
					fallback(i, 2, "all");
				}

				fallback_two(1);
				fallback_two(2);
				switch_values();
			}
			else
			{
				printf("rmb_light_probe: the render stage skipped, with its fallback for the shadows, the AO, the sun and the water: "
						"no supportsRaytracingFromRender\n");
			}
		}
		else
		{
			printf("rmb_light_probe: not opened: %s\n", err);
		}
	}

	printf("rmb_light_probe: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
