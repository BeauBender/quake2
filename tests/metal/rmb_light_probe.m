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
 * rmb_rt.m, rmb_rtsun.m, rmb_rtao.m, rmb_rtdir.m, rmb_rtshadow.m,
 * rmb_rtwater.m and rmb_rtair.m linked) over the renderer's shader library, on an 8 x 8 view of a floor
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
 * Then the light in the air (air, TASK426): a lamp, and then the sun, over
 * a view with a roof above its right half: light in the air on the left and
 * none on the right, and what a view keeps of the one before it; a view
 * of the sky alone, where the air's light is not added to a sky brighter
 * than itself and the albedo is made what the picture is; and the gather
 * alone over a picture that stands still, whose edge and whose thin shaft
 * stay where a view with nothing kept has them.
 *
 * Then the Ray traced look's brightness and its returned light (rooms,
 * TASK433): the small map of the counts traced with the head room and
 * brought back is the picture traced without it, the light is measured
 * before its brightness, and a floor under a lit ceiling gets light back
 * from it while its lamp is on and none when it is off.
 *
 * Then a wall with r_detail in the Ray traced look (tilted, FIX582): the
 * wall is drawn through the detail's pipeline, which packs its bumps, and
 * the trace lights a bump that faces the lamp more than one that faces away.
 *
 * Then the work that is left out (counts, TASK435), which no picture can
 * show: counted in the numbers the kernels write, in the threads each
 * kernel is given, and in those of a third library, whose kernels count
 * what the shipped ones do not.
 *
 * Usage: rmb_light_probe [-counts] <ref_metal.metallib> <the one without
 * skips> [<the one that counts>]; without the third the work is not
 * counted, and -counts runs that part alone. Run by tests/check-ref-metal.sh,
 * with mutants of the back ends it must fail. It skips, saying so, without
 * a Metal device or ray tracing.
 *
 * =======================================================================
 */

#import <objc/runtime.h>

#include "rmb_gbuf.m"

#include "header/rm_rt.h"
#include "header/rm_rtao.h"
#include "header/rm_rtdir.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtshadow.h"
#include "header/rm_rtsun.h"
#include "header/rm_rtwater.h"
#include "header/rm_rtair.h"
#include "common/mtl_shader_math.h"
#include "header/rm_gloss.h"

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
static id<MTLTexture> room_atlas;   /* the small room's lightmap (TASK433) */
static id<MTLTexture> wall_tex[3];  /* a wall's detail (FIX582): 10 the fine pictures, 11 the shapes, 12 the plain picture */
id<MTLTexture> rmb_texture_for_draw(int tid) { return (tid == 9) ? room_atlas : (((tid >= 10) && (tid < 13)) ? wall_tex[tid - 10] : nil); }
id<MTLRenderPipelineState> rmb_pipe3d(int i) { (void)i; return nil; }
int rmb_retro_pass_view(id<MTLTexture> t, int x, int y, int w, int h, int board, float expo)
{ (void)t; (void)x; (void)y; (void)w; (void)h; (void)board; (void)expo; return 0; }
int rmb_fx_ready(void) { return 0; }
int rmb_fx_held(void) { return 0; }
void rmb_fx_set_gbuffer(id<MTLTexture> normal, id<MTLTexture> albedo) { (void)normal; (void)albedo; }
void rmb_fx_set_glass(id<MTLTexture> material) { (void)material; }   /* TASK450 */
void rmb_fx_unscaled(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect) { (void)frame; (void)depth; (void)rect; }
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
static int wall_on;        /* FIX582: the floor is drawn as a wall with its detail's tilt packed: 1 with detail, 2 by the same pipeline without */
static float aside;        /* how far beside the pixel the view's dynamic light is */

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

/* FIX582: the floor again, through the pipeline of a wall with detail, which packs its tilt into the two alphas that the trace reads */
static void
wall_draw(void)
{
	static const float corner[6][2] = { { -8, -8 }, { 8, -8 }, { 8, 8 }, { -8, -8 }, { 8, 8 }, { -8, 8 } };
	static const float up[6][4] = { { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 } };
	const struct { float mvp[16], color[4]; } u = { { 0.125f, 0, 0, 0, 0, 0.125f, 0, 0, 0, 0, 0.125f, 0, 0, 0, 0, 1 }, { 1, 1, 1, 1 } };
	const struct { int env; float scale; unsigned slice, filter; float flat; } lm = { .scale = 1, .flat = 0.5f };
	const rm_viewport_t vp = { .w = SIDE, .h = SIDE, .zfar = 1 };
	id<MTLRenderPipelineState> ps;
	MTLTextureDescriptor *td = [MTLTextureDescriptor new];
	id<MTLTexture> none;
	rm_wvert_t v[6];
	rm_plights_t l;
	rm_detail_t w;
	rm_gb_uniforms_t m;
	int i;

	memset(v, 0, sizeof(v));
	memset(&l, 0, sizeof(l));
	memset(&m, 0, sizeof(m));
	memset(&w, 0, sizeof(w));

	for (i = 0; i < 6; i++)
	{
		v[i].pos[0] = corner[i][0];
		v[i].pos[1] = corner[i][1];
		v[i].pos[3] = 1;
		v[i].uv[0] = (corner[i][0] + 8) / 16;
		v[i].uv[1] = (corner[i][1] + 8) / 16;
	}

	l.eye[2] = 50;
	w.color = w.bump = w.shape = 1;
	w.tile[0] = w.tile[1] = 0.005f;   /* a texel of it is a pixel or more */
	w.on = wall_on == 1;
	w.pack = 1;
	w.size[0] = w.size[1] = 128;
	w.ratio[0] = w.ratio[1] = w.ratio[2] = 1;
	td.textureType = MTLTextureType2DArray;
	td.pixelFormat = MTLPixelFormatRGBA8Unorm;
	td.width = td.height = 1;
	td.usage = MTLTextureUsageShaderRead;
	none = [rmb_device newTextureWithDescriptor:td];
	rmb_gbuf_set_detail(10, 10, 1, 0);
	rmb_gbuf_set_detail_lights(&l);
	rmb_gbuf_set_detail_wall(&w, 11, 12);
	rmb_gbuf_set_dyn_normals(up, 6);
	memcpy(m.cur, u.mvp, sizeof(m.cur));
	memcpy(m.prev, u.mvp, sizeof(m.prev));
	m.nrm[0] = m.nrm[5] = m.nrm[10] = m.nrm[15] = 1;
	m.material = MTL_GB_MAT_WORLD;
	rmb_gbuf_set_motion(&m);
	view_detail = rmb_gbuf_detail_pipes();
	view_surf = 0;
	pass_kind = RMB_GB_PASS_RASTER;
	CHECK(view_detail && gbd_pipes[0] && gbd_pipes[1]);
	ps = rmb_gbuf_pipe3d(RM_PIPE_WORLD_LM);
	CHECK(ps && (ps == gbd_pipes[0]));

	if (!ps)
	{
		return;
	}

	[raster_enc setRenderPipelineState:ps];
	[raster_enc setVertexBytes:v length:sizeof(v) atIndex:0];
	[raster_enc setVertexBytes:&u length:sizeof(u) atIndex:1];
	[raster_enc setFragmentBytes:&lm length:sizeof(lm) atIndex:1];
	[raster_enc setFragmentTexture:wall_tex[2] atIndex:0];
	[raster_enc setFragmentTexture:none atIndex:1];
	[raster_enc setFragmentSamplerState:[rmb_device newSamplerStateWithDescriptor:[MTLSamplerDescriptor new]] atIndex:0];
	[raster_enc setFragmentSamplerState:[rmb_device newSamplerStateWithDescriptor:[MTLSamplerDescriptor new]] atIndex:1];
	rmb_gbuf_bind_motion(raster_enc, u.mvp, &vp);
	CHECK(rmb_gbuf_bind_world(raster_enc, 1, 6));
	[raster_enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
}

static double tilt_a = 1, tilt_l = 1;   /* the two alphas that hold a pixel's tilt and polish (TASK430), 1 for none */
static double sky_at = -1;   /* 0 and more: the view shows nothing but the sky, at a depth of 0.9, this bright in the picture (TASK426) */
static int no_view;   /* the pixels are outside a view smaller than the picture: no material (TASK426) */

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
		{ t_albedo, MTLClearColorMake(al, al, al, tilt_a) },
		{ t_normal, MTLClearColorMake(0.5, 0.5, 1, 1) },
		{ t_material, MTLClearColorMake(no_view ? MTL_GB_MAT_NONE : (sky_at >= 0) ? MTL_GB_MAT_SKY : (ceiling == 2) ? MTL_GB_MAT_WATER : MTL_GB_MAT_WORLD, 0, 0, 0) },
		{ t_motion, MTLClearColorMake(0, 0, 0, 0) },
		{ t_light, MTLClearColorMake(v, v, v, tilt_l) }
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
	rp.depthAttachment.clearDepth = (sky_at >= 0) ? 0.9 : 0.5;
	rp.depthAttachment.storeAction = MTLStoreActionStore;
	raster_enc = pass_enc = [cmdbuf renderCommandEncoderWithDescriptor:rp];

	if (wall_on)
	{
		wall_draw();
	}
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
	const rm_rtdir_dlight_t above = { { 0, aside, 50, 400 }, { 1, 1, 1, 0 }, { 0 } };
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
		CHECK(rmb_rtao_temporal(acc ? &tv : NULL, (SIDE + div - 1) / div, (SIDE + div - 1) / div) == !!acc);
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

/* the frame's end: the light (side x side) copied out, 8 bytes a pixel, once the GPU is done */
static void
light_read(id<MTLTexture> light, unsigned side, unsigned char *out)
{
	id<MTLBuffer> buf = [rmb_device newBufferWithLength:TILES_LONG * 512 options:MTLResourceStorageModeShared];
	id<MTLBlitCommandEncoder> be;
	unsigned y;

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

/* a view of the sun at slant s, its parts as tiles_steps', seq its number in the history, nosky 1: told to cast no ray */
static void
tiles_view(char part, unsigned div, float s, unsigned seq, int nosky, unsigned *rnd, unsigned char *out)
{
	static const float inv[16] = { 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static unsigned char n[TILES_LONG * TILES_LONG][4], m[TILES_LONG * TILES_LONG], l[TILES_LONG * TILES_LONG][4];
	const unsigned side = TILES_SIDE * div;
	const float len = sqrtf(1 + s * s);
	unsigned tile[(TILES_LONG / 8) * (TILES_LONG / 8)], x, y;
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rt_frame_stats_t fs;
	rm_rtt_view_t tv;
	rm_rtsun_view_t v;
	id<MTLTexture> tn, tm, tl;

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
			kind = (part == 'a') ? 0 : (part == 'n') ? 2 : kind;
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
	tv.seq = seq;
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
	v.dir[3] = nosky ? 1 : 0;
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
	light_read(rmb_rtsun_trace(t_depth, tn, tm, tl, tl), side, out);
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
				tiles_view(tiles_steps[k].part, tiles_steps[k].div, tiles_steps[k].slant, k + 1,
						!run && (tiles_steps[k].slant == TILES_NONE), &rnd, tiles_light[run][k]);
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

/*
 * TASK435: the work that TASK414, 417, 419 and 420 taught the looks to
 * leave out. Done again it gives the same picture, so it is counted:
 * where the kernels count it, their numbers (r_rt_stats'); where a
 * dispatch is left out or smaller, the threads each kernel is given;
 * and else the numbers of the library made with its counts
 * (check-ref-metal.sh's hl_count). what names the saving that is lost.
 */
static NSMapTable *kernels;             /* a compute pipeline's kernel */
static NSString *bound;                 /* the kernel of the pipeline set last */
static NSMutableDictionary<NSString *, NSNumber *> *threads;   /* the threads dispatched to each kernel */

typedef id (*new_pipe_t)(id, SEL, id, NSError *__autoreleasing *) NS_RETURNS_RETAINED;
typedef void (*set_pipe_t)(id, SEL, id);
typedef void (*dispatch_t)(id, SEL, MTLSize, MTLSize);
static new_pipe_t new_pipe_was;
static set_pipe_t set_pipe_was;
static dispatch_t dispatch_was;

static id NS_RETURNS_RETAINED
new_pipe(id self, SEL sel, id<MTLFunction> f, NSError *__autoreleasing *e)
{
	id ps = new_pipe_was(self, sel, f, e);

	if (ps)
	{
		[kernels setObject:f.name forKey:ps];
	}

	return ps;
}

static void
set_pipe(id self, SEL sel, id ps)
{
	bound = [kernels objectForKey:ps];
	set_pipe_was(self, sel, ps);
}

static void
dispatch(id self, SEL sel, MTLSize n, MTLSize group)
{
	NSString *k = bound ? bound : @"?";

	threads[k] = @(threads[k].unsignedLongValue + n.width * n.height * n.depth);
	dispatch_was(self, sel, n, group);
}

/* the three methods of the device and of its compute encoder that say what runs, passed through the functions above */
static void
threads_open(void)
{
	id<MTLCommandBuffer> cmd = [rmb_queue commandBuffer];
	id<MTLComputeCommandEncoder> ce = [cmd computeCommandEncoder];
	Method m;

	kernels = [NSMapTable weakToStrongObjectsMapTable];
	threads = [NSMutableDictionary new];
	m = class_getInstanceMethod(object_getClass(rmb_device), @selector(newComputePipelineStateWithFunction:error:));
	new_pipe_was = (new_pipe_t)method_setImplementation(m, (IMP)new_pipe);
	m = class_getInstanceMethod(object_getClass(ce), @selector(setComputePipelineState:));
	set_pipe_was = (set_pipe_t)method_setImplementation(m, (IMP)set_pipe);
	m = class_getInstanceMethod(object_getClass(ce), @selector(dispatchThreads:threadsPerThreadgroup:));
	dispatch_was = (dispatch_t)method_setImplementation(m, (IMP)dispatch);
	[ce endEncoding];
}

static unsigned long
threads_of(NSString *kernel)
{
	return threads[kernel].unsignedLongValue;
}

/*
 * One sun view, and in n what the library that counts says of it: the
 * histories written, the pixels whose history the denoiser read, and
 * those it filtered (the fields of r_rt_stats it counts them in).
 */
static void
sun_view(char part, float slant, unsigned seq, unsigned long n[3])
{
	static unsigned char out[TILES_SIDE * TILES_SIDE * 8];
	rm_rtsun_stats_t st[8] = { { 0 } };
	unsigned rnd = 435;

	@autoreleasepool
	{
		tiles_view(part, 1, slant, seq, 0, &rnd, out);
	}

	CHECK(rmb_rtsun_stats(st, 8) == 1);
	n[0] = st[0].fallbacks;
	n[1] = st[0].facing;
	n[2] = st[0].bright;
	printf("rmb_light_probe: counts: the sun, view %u of %d pixels: %lu histories written, %lu read by the denoiser, %lu filtered\n",
			seq, TILES_SIDE * TILES_SIDE, n[0], n[1], n[2]);
}

static void
counts_sun(void)
{
	static unsigned char out[TILES_SIDE * TILES_SIDE * 8];
	const unsigned long px = TILES_SIDE * TILES_SIDE;
	unsigned long n[5][3];
	unsigned rnd = 435, i, lit[2];
	char err[256] = "";
	int k;

	hdr = 0;
	what = "the sun's views";
	CHECK(reopen(NULL, 2, err, sizeof(err)));
	rmb_rtt_set_denoise(1);

	/* in shadow; the sun on columns 0 to 15, which are two tiles; then three views with no pixel to trace */
	sun_view('a', TILES_NONE, 1, n[0]);
	sun_view('a', -0.55f, 2, n[1]);
	sun_view('n', 0.1f, 3, n[2]);
	sun_view('n', 0.1f, 4, n[3]);
	sun_view('n', 0.1f, 5, n[4]);

	/* the counts are there: each pixel of the first two views, and the filter on the lit tiles and the two columns beside them */
	CHECK((n[0][0] == px) && (n[1][0] == px) && (n[0][1] == px) && (n[1][1] == px) && (n[2][0] == px) && (n[3][0] == px));
	CHECK(n[1][2] >= 18 * TILES_SIDE);
	what = "the sun's tiles with nothing to filter";
	CHECK((n[2][1] == 0) && (n[3][1] == 0) && (n[4][1] == 0));
	what = "the sun's tiles of one value";
	CHECK((n[0][2] == 0) && (n[1][2] <= 18 * TILES_SIDE));
	what = "the sun's tiles without a sample";
	CHECK(n[4][0] == 0);

	/* the sun in reach of the sky, and a view that is told that it is not: a ray would find it */
	what = "the sun's rays";
	CHECK(reopen(NULL, 2, err, sizeof(err)));
	[threads removeAllObjects];

	for (k = 0; k < 2; k++)
	{
		@autoreleasepool
		{
			tiles_view('a', 1, 0.1f, 1, !k, &rnd, out);
		}

		for (i = 0, lit[k] = 0; i < px; i++)
		{
			lit[k] += ((const unsigned short *)out)[4 * i] > 17000;
		}
	}

	CHECK((lit[1] > 0) && (lit[0] == 0));
	what = "the sun's one pass";
	CHECK(threads_of(@"rm_rtsun_temporal") == 2 * px);
	CHECK(threads_of(@"rm_rtsun_trace") == 0);
}

/* the threads of the water's search and blur over views that may show water and that can show none, and the AO's steps at half the size */
static void
counts_threads(void)
{
	static const int none[5] = { 0, 1, 1, 1, 0 };
	const unsigned long px = SIDE * SIDE;
	unsigned long search[5], blur[5], lo[3];
	char err[256] = "";
	float p[4];
	int i;

	what = "the water's views";
	hdr = ceiling = fx_dir = fx_ao = fx_sun = fx_rts = 0;
	CHECK(reopen(NULL, 2, err, sizeof(err)));
	rmb_rtt_set_denoise(1);
	rmb_rtw_set_blur(1);
	fx_water = 1;

	for (i = 0; i < 5; i++)
	{
		[threads removeAllObjects];
		rmb_rtw_set_nowater(none[i]);

		@autoreleasepool
		{
			view_draw(1, 0, 1, 1, p);
		}

		search[i] = threads_of(@"rm_rtw_compact");
		blur[i] = threads_of(@"rm_rtw_denoise");
	}

	fx_water = 0;
	rmb_rtw_set_nowater(0);
	rmb_rtw_set_blur(0);

	/* a view that may show water does both, and so does the first that cannot, for its zeros */
	CHECK((search[0] == px) && (search[1] == px) && (search[4] == px) && (blur[0] == px) && (blur[1] == px) && (blur[4] == px));
	what = "the water's search";
	CHECK((search[2] == 0) && (search[3] == 0));
	what = "the water's blur";
	CHECK((blur[2] == 0) && (blur[3] == 0));

	what = "the AO at its traced size";
	[threads removeAllObjects];
	fx_ao = 1;

	@autoreleasepool
	{
		view_draw(1, 0, 2, 1, p);
	}

	fx_ao = 0;
	lo[0] = threads_of(@"rm_rtao_trace_lo");
	lo[1] = threads_of(@"rm_rtao_temporal");
	lo[2] = threads_of(@"rm_rtao_denoise_lo");
	CHECK((lo[0] == px / 4) && (lo[1] == px / 4) && (lo[2] == px / 4) && (threads_of(@"rm_rtao_denoise") == 0));
	printf("rmb_light_probe: counts: of %lu pixels, the water's search %lu %lu %lu %lu %lu and blur %lu %lu %lu %lu %lu; the AO's trace, "
			"accumulation and denoiser %lu %lu %lu\n", px, search[0], search[1], search[2], search[3], search[4], blur[0], blur[1],
			blur[2], blur[3], blur[4], lo[0], lo[1], lo[2]);
}

/* ---- the light in the air (TASK426) ---------------------------------------------------- */

static float air_albedo[2];   /* the albedo after a view of the sky, as mean[] of air_view */

/* the pass over the lit picture, black here or the sky's own: what the air adds is what is read */
static int
air_open(rmb_rtfx_io_t *io)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	const double sky = (sky_at > 0) ? sky_at : 0;

	rp.colorAttachments[0].texture = io->target;
	rp.colorAttachments[0].loadAction = MTLLoadActionClear;
	rp.colorAttachments[0].clearColor = MTLClearColorMake(sky, sky, sky, 1);
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	rmb_frame_close_pass();
	io->enc = pass_enc = [cmdbuf renderCommandEncoderWithDescriptor:rp];
	return io->enc != nil;
}

/* the pass over the albedo, as the G-buffer has it after the raster */
static int
air_open_albedo(rmb_rtfx_io_t *io)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];

	rp.colorAttachments[0].texture = t_albedo;
	rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	rmb_frame_close_pass();
	io->enc = pass_enc = [cmdbuf renderCommandEncoderWithDescriptor:rp];
	return io->enc != nil;
}

/*
 * A view from 2 units over the floor, 200 units wide, with the roof over
 * all of its right half; a lamp over the middle, above the roof. mean[0] is
 * the air's light over the left half, mean[1] over the right. lamp: how
 * bright it is; sun: the sun's colour, straight above; x: the eye's place as
 * the history is told of it; show: r_rt_direct_show.
 */
static void
air_view(float lamp, float sun, float x, unsigned show, float mean[2])
{
	static const float inv[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static const float mvp[16] = { 0.01f, 0, 0, 0, 0, 0.01f, 0, 0, 0, 0, 0.125f, 0, 0, 0, 0, 1 };
	static const float vp[4] = { 0, 0, SIDE, SIDE };
	static unsigned seq;
	const float eye[3] = { x, 0, 2 }, style[3] = { lamp, lamp, lamp };
	float styles[3 * STYLES] = { 0 };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .eye = { 0, 0, 2, 0 }, .exposure = 1, .nlights = 1, .show = show,
		.frame = seq++, .sun_dir = { 0, 0, 1, 0 }, .sun = { sun, sun, sun, 0 } };
	const mtl_rta_view_t a = { .sigma = mtl_rta_sigma(1), .strength = 1, .reach = 1024 };
	static unsigned char out[SIDE * SIDE * 8];
	rm_rt_frame_stats_t fs = { 0 };
	rmb_rtfx_io_t io = { 0 };
	int i;

	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	memcpy(styles, style, sizeof(style));
	rmb_rtdir_set_dlights(NULL, 0);
	rmb_rtdir_set_view(&v, styles);
	rmb_rtdir_lend();
	rmb_rtair_set_view(&a, mvp, vp, eye);
	gbuffer(0.5, (sky_at >= 0) ? sky_at : 0.5);
	rmb_frame_close_pass();
	io.depth = t_depth;
	io.material = t_material;
	io.target = target;
	io.open = air_open;
	io.open_albedo = air_open_albedo;
	rmb_rtair_fx_trace(&io);
	rmb_rtair_fx_post(&io);

	if (!io.enc)
	{
		(void)air_open(&io);   /* nothing was drawn: black */
	}

	rmb_frame_close_pass();
	air_albedo[0] = air_albedo[1] = 0;

	if (sky_at >= 0)
	{
		id<MTLBuffer> buf = [rmb_device newBufferWithLength:SIDE * SIDE * 4 options:MTLResourceStorageModeShared];
		id<MTLBlitCommandEncoder> be = [cmdbuf blitCommandEncoder];

		[be copyFromTexture:t_albedo sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
				sourceSize:MTLSizeMake(SIDE, SIDE, 1) toBuffer:buf destinationOffset:0 destinationBytesPerRow:SIDE * 4
				destinationBytesPerImage:SIDE * SIDE * 4];
		[be endEncoding];
		light_read(target, SIDE, out);

		for (i = 0; i < SIDE * SIDE; i++)
		{
			if (((i % SIDE) < SIDE / 2 - 1) || ((i % SIDE) > SIDE / 2))
			{
				air_albedo[(i % SIDE) >= SIDE / 2] += (float)((const unsigned char *)buf.contents)[4 * i] / (255.0f * SIDE * (SIDE / 2 - 1));
			}
		}
	}
	else
	{
		light_read(target, SIDE, out);
	}

	mean[0] = mean[1] = 0;

	for (i = 0; i < SIDE * SIDE; i++)
	{
		/* not the two columns in the middle, where the roof's edge is */
		if (((i % SIDE) < SIDE / 2 - 1) || ((i % SIDE) > SIDE / 2))
		{
			mean[(i % SIDE) >= SIDE / 2] += (float)((const __fp16 *)out)[4 * i] / (SIDE * (SIDE / 2 - 1));
		}
	}
}

/*
 * The air's picture kept from view to view (rm_rta_gather alone), over a
 * traced picture of KEPT x KEPT that is the same in every view, of a wall
 * 200 units away that stands still: shaft 0 an edge in the middle, 1 a
 * shaft three traced pixels wide there. at[0]: where the light is half of
 * its most (the edge) or has its middle (the shaft), in traced pixels;
 * at[1]: its most.
 */
#define KEPT 32

static void
air_kept(int shaft, float keep, float at[2])
{
	static __fp16 px[KEPT * KEPT][4];
	static unsigned char out[KEPT * KEPT * 8];
	const float n = 4, f = 4096, z = 200, p = -(f + n) / (f - n), r = -2 * f * n / (f - n);
	const float mvp[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, p, -1, 0, 0, r, 0 };
	rm_rtdir_view_t v = { .vp = { 0, 0, 2 * KEPT, 2 * KEPT } };
	mtl_rta_view_t a = { .vp = { 0, 0, 2 * KEPT, 2 * KEPT }, .sigma = mtl_rta_sigma(1), .strength = 1, .reach = 1024 };
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:2 * KEPT
		height:2 * KEPT mipmapped:NO];
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLFunction> fn = [lib newFunctionWithName:@"rm_rta_gather"];
	id<MTLComputePipelineState> pipe = fn ? [rmb_device newComputePipelineStateWithFunction:fn error:nil] : nil;
	id<MTLTexture> depth, now, kept[2];
	float sum = 0, mid = 0;
	int i, x;

	at[0] = at[1] = 0;
	CHECK(pipe != nil);

	if (!pipe)
	{
		return;
	}

	v.inv[0] = v.inv[5] = 1;
	v.inv[11] = 1 / r;
	v.inv[14] = -1;
	v.inv[15] = p / r;
	memcpy(a.prev, mvp, sizeof(mvp));

	for (i = 0; i < KEPT * KEPT; i++)
	{
		const float d = (float)(i % KEPT - KEPT / 2);
		const float l = 0.05f + 0.5f * (shaft ? expf(-0.5f * d * d / 9) : (float)(d >= 0));

		px[i][0] = px[i][1] = px[i][2] = (__fp16)l;
		px[i][3] = (__fp16)z;
	}

	td.storageMode = MTLStorageModePrivate;
	td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	depth = [rmb_device newTextureWithDescriptor:td];
	td.pixelFormat = MTLPixelFormatRGBA16Float;
	td.width = td.height = KEPT;
	td.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
	kept[0] = [rmb_device newTextureWithDescriptor:td];
	kept[1] = [rmb_device newTextureWithDescriptor:td];
	now = tiles_texture(MTLPixelFormatRGBA16Float, KEPT, px, 8);
	rp.depthAttachment.texture = depth;
	rp.depthAttachment.loadAction = MTLLoadActionClear;
	rp.depthAttachment.clearDepth = 0.5 * (p * -z + r) / z + 0.5;
	rp.depthAttachment.storeAction = MTLStoreActionStore;
	cmdbuf = [rmb_queue commandBuffer];
	[[cmdbuf renderCommandEncoderWithDescriptor:rp] endEncoding];

	/* the first view has nothing kept; 60 more are enough for what is kept to settle */
	for (i = 0; i <= 60; i++)
	{
		id<MTLComputeCommandEncoder> ce = [cmdbuf computeCommandEncoder];

		a.keep = i ? keep : 0;
		[ce setComputePipelineState:pipe];
		[ce setTexture:depth atIndex:0];
		[ce setTexture:now atIndex:1];
		[ce setTexture:kept[i & 1] atIndex:2];
		[ce setTexture:kept[1 - (i & 1)] atIndex:3];
		[ce setBytes:&v length:sizeof(v) atIndex:0];
		[ce setBytes:&a length:sizeof(a) atIndex:11];
		[ce dispatchThreads:MTLSizeMake(KEPT, KEPT, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
		[ce endEncoding];
	}

	light_read(kept[0], KEPT, out);

	/* the row in the middle */
	for (x = 0; x < KEPT; x++)
	{
		const float l = (float)((const __fp16 *)out)[4 * (KEPT * (KEPT / 2) + x)] - 0.05f;
		const float was = x ? (float)((const __fp16 *)out)[4 * (KEPT * (KEPT / 2) + x - 1)] - 0.05f : 0;

		at[1] = (at[1] < l) ? l : at[1];
		sum += l;
		mid += l * (float)x;

		if (!shaft && (was < 0.25f) && (l >= 0.25f))
		{
			at[0] = (float)(x - 1) + (0.25f - was) / (l - was);
		}
	}

	if (shaft)
	{
		at[0] = mid / sum;
	}
}

static void
air(void)
{
	static const rm_rtdir_light_t lamp = { { 0, 0, 30, 6000 }, { 1, 1, 1, 0 }, { 0, 0, 0, MTL_RTDIR_NOSPOT } };
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:SIDE
		height:SIDE mipmapped:NO];
	float lit[2], dark[2], after[2], jumped[2], sun[2], near[2], shown[2], haze[2], sky[2], edge[2][2], shaft[2][2], guide;
	char err[256] = "";

	what = "the light in the air";
	step = 0;
	hdr = 1;
	td.storageMode = MTLStorageModePrivate;
	td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	target = [rmb_device newTextureWithDescriptor:td];
	rmb_rtdir_close();
	CHECK(reopen(NULL, 2, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&lamp, 1) &&
			rmb_rtair_open(err, sizeof(err)) && rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));

	/* in the dark none; of a lamp, where nothing is between; of the sun too, and the roof is over the right half */
	air_view(0, 0, 0, 0, dark);
	CHECK((dark[0] == 0) && (dark[1] == 0));
	air_view(1, 0, 0, 0, lit);
	CHECK((lit[0] > 0.002f) && (lit[1] < 0.25f * lit[0]));   /* the smoothing brings a little under the roof */
	air_view(1, 0, 0, 2, shown);
	CHECK((shown[0] == 0) && (shown[1] == 0));   /* a view of the direct light is shown as it is */
	air_view(1, 0, 0, 0, lit);

	/* the lamp goes out: a trace of the view before is left, and none once the player was moved */
	air_view(0, 0, 0, 0, after);
	CHECK((after[0] > 0.0005f) && (after[0] < 0.5f * lit[0]));
	air_view(1, 0, 0, 0, lit);
	air_view(0, 0, 500, 0, jumped);
	CHECK((jumped[0] == 0) && (jumped[1] == 0));

	/* the air within 100 units of the eye, sunlit: next to none of a sun of 1, and its roof's edge by a very bright one */
	air_view(0, 1, 0, 0, near);
	CHECK((near[0] > 0) && (near[0] < 0.005f));
	air_view(0, 400, 0, 0, sun);
	CHECK((sun[0] > 0.01f) && (sun[1] < 0.25f * sun[0]));
	printf("rmb_light_probe: the light in the air: a lamp %.4f, behind the roof %.4f, gone out %.4f, after a jump %.4f; the sun %.4f and %.4f, a sun of 1 %.5f\n",
			lit[0], lit[1], after[0], jumped[0], sun[0], sun[1], near[0]);

	/* outside the view the air adds nothing, neither as over a wall nor as before the sky */
	no_view = 1;
	air_view(4, 0, 2000, 0, haze);
	CHECK((haze[0] == 0) && (haze[1] == 0));
	no_view = 0;

	/*
	 * The sky behind the air: before a black sky the air's light is what is seen, and the
	 * albedo is made the same as the picture; a sky brighter than the air's light stays as it is, in both.
	 */
	sky_at = 0;
	air_view(4, 0, 1000, 0, haze);
	CHECK((haze[0] > 0.02f) && (haze[0] < 0.6f) && (fabsf(air_albedo[0] - haze[0]) < 0.005f) && (fabsf(air_albedo[1] - haze[1]) < 0.005f));
	guide = air_albedo[0];
	sky_at = 0.75;
	air_view(4, 0, 1000, 0, sky);
	CHECK((fabsf(sky[0] - 0.75f) < 0.002f) && (fabsf(sky[1] - 0.75f) < 0.002f) && (fabsf(air_albedo[0] - 0.75f) < 0.005f) &&
			(fabsf(air_albedo[1] - 0.75f) < 0.005f));
	sky_at = -1;
	printf("rmb_light_probe: the sky behind the air: the air's light %.4f before a black sky, its albedo then %.4f; a sky of 0.75 is %.4f, its albedo %.4f\n",
			haze[0], guide, sky[0], air_albedo[0]);

	/* what is kept of a still view lies where the view itself has it: an edge, and a thin shaft that keeps its light */
	air_kept(0, 0, edge[0]);
	air_kept(0, 0.93f, edge[1]);
	air_kept(1, 0, shaft[0]);
	air_kept(1, 0.93f, shaft[1]);
	CHECK((edge[0][0] > 14) && (edge[0][0] < 17) && (fabsf(edge[1][0] - edge[0][0]) < 0.1f));
	CHECK((shaft[0][1] > 0.3f) && (fabsf(shaft[1][0] - shaft[0][0]) < 0.1f) && (shaft[1][1] > 0.97f * shaft[0][1]));
	printf("rmb_light_probe: the air's picture kept: an edge at %.2f with nothing kept and at %.2f in a still view; a shaft at %.2f and %.2f, its most %.3f and %.3f\n",
			edge[0][0], edge[1][0], shaft[0][0], shaft[1][0], shaft[0][1], shaft[1][1]);
	rmb_rtair_close();
	rmb_rtdir_close();
	target = nil;
	hdr = 0;
	CHECK(rmb_rtdir_open(err, sizeof(err)));
}

#define LIGHTS 48
#define LIGHTS_READ 480ull          /* the lights that the 64 pixels read from their cells' lists, at most: 462 on an M6, of 3072 */
#define LIGHTS_RAYS 64ull           /* their shadow rays, at most: 58 on an M6, of 360 lights in range */

/*
 * The small map: a floor of 1024 units, lights 30 units above it, 12
 * bright and 36 too dim to show beside them, points, spots and emissive
 * faces among both. One view from library l, its light in out: as it is
 * traced for head 0, else at brightness head with the head room, and brought
 * back (TASK433), in half floats.
 */
static void
lights_view(id<MTLLibrary> l, unsigned show, float head, unsigned char *out, rm_rtdir_stats_t *s)
{
	static const float inv[16] = { 512, 0, 0, 0, 0, 512, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static const float styles[3 * STYLES] = { 1, 1, 1 };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rtdir_light_t a[LIGHTS] = { { { 0 }, { 0 }, { 0 } } };
	rm_rt_frame_stats_t fs = { 0 };
	rm_rtdir_stats_t st[8] = { { 0 } };
	rmb_rtfx_io_t io = { 0 };
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .exposure = 1, .nlights = LIGHTS, .show = show };
	char err[256] = "";
	int i;

	for (i = 0; i < LIGHTS; i++)
	{
		const int dim = (i % 4) != 0, face = (i % 3) == 2;

		a[i].pos[0] = (float)(i % 8) * 110 - 385;
		a[i].pos[1] = (float)(i / 8) * 140 - 350;
		a[i].pos[2] = 30;
		a[i].pos[3] = face ? 40000 : 200;   /* an emissive face reaches to the root of it */
		a[i].color[0] = a[i].color[1] = a[i].color[2] = dim ? 0.002f : 1.0f;
		a[i].spot[2] = -1;
		a[i].spot[3] = face ? MTL_RTDIR_EMITTER : ((i % 3) == 1) ? 0.1f : MTL_RTDIR_NOSPOT;
	}

	lib = l;
	rmb_rtdir_close();
	CHECK(reopen(NULL, 2, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(a, LIGHTS));
	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	CHECK(rmb_rtdir_prepare(SIDE, SIDE));
	rmb_rtdir_set_dlights(NULL, 0);

	if (head > 0)
	{
		(void)rm_rtdir_view_head(&v, head);
	}

	rmb_rtdir_set_view(&v, styles);
	CHECK(rmb_rtdir_set_tone((head > 0) ? 1.0f : 0.0f, SIDE, SIDE) == (head > 0));
	(void)rmb_rtdir_temporal(NULL, SIDE, SIDE);
	gbuffer(0.5, 0.5);
	io.depth = t_depth;
	io.normal = t_normal;
	io.material = t_material;
	io.lightmap = io.light = t_light;
	rmb_rtdir_fx_trace(&io);
	light_read((io.light != io.lightmap) ? io.light : nil, SIDE, out);
	CHECK((rmb_rtdir_stats(st, 8) == 1) && (st[0].world == SIDE * SIDE));
	*s = st[0];
}

static void
counts_lights(id<MTLLibrary> with, id<MTLLibrary> without, id<MTLLibrary> counting)
{
	static unsigned char cell[3][SIDE * SIDE * 8], all[3][SIDE * SIDE * 8], out[SIDE * SIDE * 8];
	rm_rtdir_stats_t sc[3], sa[3], read;
	unsigned show, i, lit = 0;

	hdr = 0;

	for (show = 0; show < 3; show += 2)
	{
		what = "the lights of a cell";
		step = (int)show;
		lights_view(with, show, 0, cell[show], &sc[show]);
		lights_view(without, show, 0, all[show], &sa[show]);
		CHECK(!memcmp(cell[show], all[show], sizeof(cell[show])));
		CHECK((sc[show].inrange == sa[show].inrange) && (sc[show].rays == sa[show].rays));
	}

	for (i = 0; i < SIDE * SIDE; i++)
	{
		lit += ((const unsigned short *)cell[0])[4 * i] > 655;   /* a hundredth */
	}

	CHECK(lit > SIDE * SIDE / 2);
	step = 0;
	what = "the lights a pixel reads";
	lights_view(counting, 0, 0, out, &read);
	CHECK(read.inrange >= sc[0].inrange);
	CHECK(read.inrange <= LIGHTS_READ);
	what = "the shadow rays of light that cannot show";
	CHECK(sc[2].rays > LIGHTS_RAYS * 2);
	CHECK((read.rays > 0) && (read.rays <= LIGHTS_RAYS));
	printf("rmb_light_probe: counts: %d lights, %d pixels, %u of them lit: %llu lights read, %llu in range, %llu shadow rays, "
			"%llu with every light whole; the light is that of a walk over all lights\n", LIGHTS, SIDE * SIDE, lit, read.inrange,
			sc[0].inrange, read.rays, sc[2].rays);
}

/* ---- the Ray traced look's brightness and returned light (TASK433) --------------------- */

/*
 * A floor 200 units wide with a ceiling 4 units over its right half and a
 * lamp of style lamp between them, by the returned light alone
 * (r_rt_direct_show 7): mean[0] over the left half, mean[1] over the right.
 * live 0: the stock bounce, which reads the lightmap.
 * k: the brightness the view is measured at, 0 not at all; *measured the
 * newest measure, 0 for none. Without room_smooth the returned light is not
 * smoothed, so it lies where its rays met the ceiling.
 */
static int room_smooth;
static float room_air;   /* the strength of the air before the view, 0 for none; its sun is 400, as the floor is near the eye */

static void
room_view(float lamp, int live, float lightmap, unsigned show, float k, float mean[2], float *measured)
{
	static const float inv[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	const float style[3] = { lamp, lamp, lamp };
	float styles[3 * STYLES] = { 0 };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .eye = { 0, 0, 100, 0 }, .exposure = 1, .nlights = 1, .show = show,
		.bounce = { 1, 0, 0, 0 }, .sun_dir = { 0, 0, 1, 0 } };
	static const float mvp[16] = { 0.01f, 0, 0, 0, 0, 0.01f, 0, 0, 0, 0, 0.125f, 0, 0, 0, 0, 1 }, sky[3] = { 400, 400, 400 };
	const mtl_rta_view_t a = { .sigma = mtl_rta_sigma(1), .strength = room_air, .reach = 1024 };
	static unsigned char out[SIDE * SIDE * 8];
	rm_rt_frame_stats_t fs = { 0 };
	rmb_rtfx_io_t io = { 0 };
	rmb_rtdir_frame_t f;
	mtl_rtlive_t p;
	float traced;
	int i;

	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	memcpy(styles, style, sizeof(style));
	CHECK(rmb_rtdir_prepare(SIDE, SIDE));
	rmb_rtdir_set_dlights(NULL, 0);
	traced = rm_rtdir_view_head(&v, (k > 0) ? k : 1);
	rmb_rtdir_set_view(&v, styles);
	CHECK(rmb_rtdir_set_tone(1, SIDE, SIDE));
	*measured = 0;
	(void)rmb_rtdir_meter((k > 0) ? traced : 0, measured);
	CHECK(rm_rtdir_live(show, 1, traced, 4, lightmap, 8, room_smooth, &p));
	CHECK(rmb_rtdir_set_live(live ? &p : NULL, SIDE, SIDE) == live);
	(void)rmb_rtdir_temporal(NULL, SIDE, SIDE);
	rmb_rtdir_set_plain(1, sky, (k > 0) ? k : 1);
	rmb_rtair_set_view((room_air > 0) ? &a : NULL, mvp, v.vp, v.eye);
	gbuffer(0.5, 0.5);
	io.depth = t_depth;
	io.normal = t_normal;
	io.material = t_material;
	io.lightmap = io.light = t_light;
	rmb_rtdir_fx_trace(&io);

	/* the models take the view as it is shown, with their own bounce; the resolve lets the light past 1 */
	CHECK(rmb_rtdir_frame(&f) && (f.view.exposure == ((k > 0) ? k : 1)) && (f.view.bounce[0] == ((k > 0) ? k : 1)));
	CHECK(io.light_max == MTL_RTEXP_WHITE);

	if (room_air > 0)
	{
		io.target = target;
		io.open = air_open;
		rmb_rtair_fx_trace(&io);
		rmb_rtair_fx_post(&io);
		CHECK(io.enc != nil);
		rmb_frame_close_pass();
	}

	light_read(io.light, SIDE, out);
	mean[0] = mean[1] = 0;

	for (i = 0; i < SIDE * SIDE; i++)
	{
		/* not the two columns in the middle, where the ceiling ends */
		if (((i % SIDE) < SIDE / 2 - 1) || ((i % SIDE) > SIDE / 2))
		{
			mean[(i % SIDE) >= SIDE / 2] += (float)((const __fp16 *)out)[4 * i] / (SIDE * (SIDE / 2 - 1));
		}
	}
}

/* the air's light in the picture of a view drawn at brightness k */
static float
room_air_read(float k)
{
	static unsigned char out[SIDE * SIDE * 8];
	float scrap[2], m, sum = 0;
	int i;

	room_view(1, 1, 0, 0, k, scrap, &m);
	cmdbuf = [rmb_queue commandBuffer];
	light_read(target, SIDE, out);

	for (i = 0; i < SIDE * SIDE; i++)
	{
		sum += (float)((const __fp16 *)out)[4 * i] / (SIDE * SIDE);
	}

	return sum;
}

#define GRID_SIDE 48

/*
 * The returned light's smoothing (rm_rtlive_add) alone, over a floor whose
 * returned light is a regular pattern of every second row (1), column (2) or
 * both (3), between 0 and 1: near the middle what is left is its mean. With
 * taps that are all an even number of pixels away the whole pattern is left.
 * The most that a pixel is off the mean, of 0.5.
 */
static float
smooth_grid(int way)
{
	static const float inv[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static float in[GRID_SIDE * GRID_SIDE * 4], none[GRID_SIDE * GRID_SIDE * 4];
	static unsigned char out[GRID_SIDE * GRID_SIDE * 8];
	rm_rtdir_view_t v = { .vp = { 0, 0, GRID_SIDE, GRID_SIDE }, .eye = { 0, 0, 100, 0 }, .exposure = 1, .sun = { 0, 0, 0, 4 } };
	const mtl_rtlive_t k = { 1, 0, 1, 1, 0, 0, 0, 0 };   /* TASK446: no mood */
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
			width:GRID_SIDE height:GRID_SIDE mipmapped:NO];
	id<MTLFunction> f = [rmb_library() newFunctionWithName:@"rm_rtlive_add"];
	id<MTLComputePipelineState> pipe = f ? [rmb_device newComputePipelineStateWithFunction:f error:nil] : nil;
	id<MTLComputeCommandEncoder> ce;
	id<MTLTexture> done;
	float most = 0;
	int i, x, y;

	CHECK(pipe && rmb_gbuf_textures(RM_GB_PATH_GBUFFER, GRID_SIDE, GRID_SIDE, 0, 0, 0));

	if (!pipe)
	{
		return 1;
	}

	memcpy(v.inv, inv, sizeof(inv));

	for (i = 0; i < GRID_SIDE * GRID_SIDE; i++)
	{
		in[4 * i] = in[4 * i + 1] = in[4 * i + 2] =
			(float)(((way & 1) * (i / GRID_SIDE) + (way >> 1) * (i % GRID_SIDE)) & 1);
		in[4 * i + 3] = none[4 * i + 3] = 1;
	}

	td.storageMode = MTLStorageModePrivate;
	td.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
	done = [rmb_device newTextureWithDescriptor:td];
	cmdbuf = [rmb_queue commandBuffer];
	gbuffer(0, 0);
	[raster_enc endEncoding];
	raster_enc = pass_enc = nil;
	ce = [cmdbuf computeCommandEncoder];
	[ce setComputePipelineState:pipe];
	[ce setTexture:t_depth atIndex:0];
	[ce setTexture:t_normal atIndex:1];
	[ce setTexture:tiles_texture(MTLPixelFormatRGBA32Float, GRID_SIDE, none, 16) atIndex:3];
	[ce setTexture:tiles_texture(MTLPixelFormatRGBA32Float, GRID_SIDE, in, 16) atIndex:4];
	[ce setTexture:done atIndex:5];
	[ce setBytes:&v length:sizeof(v) atIndex:0];
	[ce setBytes:&k length:sizeof(k) atIndex:6];
	[ce dispatchThreads:MTLSizeMake(GRID_SIDE, GRID_SIDE, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
	[ce endEncoding];
	light_read(done, GRID_SIDE, out);

	/* the pixels whose taps are all in the view */
	for (y = 8; y < GRID_SIDE - 8; y++)
	{
		for (x = 8; x < GRID_SIDE - 8; x++)
		{
			most = fmaxf(most, fabsf((float)((const __fp16 *)out)[4 * (y * GRID_SIDE + x)] - 0.5f));
		}
	}

	return most;
}

static void
rooms(void)
{
	static unsigned char plain[SIDE * SIDE * 8], back[SIDE * SIDE * 8];
	static const unsigned short black[4] = { 0, 0, 0, 65535 }, grey[4] = { 32768, 32768, 32768, 65535 };
	const rm_rtdir_light_t lamp = { { 50, 0, 2, 300 }, { 1, 1, 1, 0 }, { 0, 0, 0, MTL_RTDIR_NOSPOT } };
	/* the sky, and a white ceiling with slice 0 of the lightmap */
	const unsigned rec[2] = { mtl_rtsky_brec_pack(0, 0, 0, MTL_RTSKY_NOLM), mtl_rtsky_brec_pack(255, 255, 255, 0) };
	const unsigned own[2] = { 0, mtl_rtdir_self_pack(60, 60, 60) };
	MTLTextureDescriptor *td = [MTLTextureDescriptor new];
	float on[2], even[2], off[2], stock[2], share[2], glow[2], dark[2], scrap[2], m[3], air_at[3];
	rm_rtdir_stats_t s;
	float most = 0, tone = 0, grid = 0;
	char err[256] = "";
	int i, n = 0;

	hdr = 0;
	what = "the head room";
	step = 0;
	lights_view(lib, 0, 0, plain, &s);
	lights_view(lib, 0, 1, back, &s);

	for (i = 0; i < SIDE * SIDE; i++)
	{
		const float a = ((const unsigned short *)plain)[4 * i] / 65535.0f, b = (float)((const __fp16 *)back)[4 * i];

		if (a < MTL_RTEXP_KNEE - 0.01f)
		{
			most = fmaxf(most, fabsf(a - b));
			n++;
		}
		else
		{
			tone = fmaxf(tone, b);
		}
	}

	/* the same light up to the knee, and past white where the other ends at 1 */
	CHECK((n > SIDE * SIDE / 2) && (most < 0.5f / 255));
	CHECK((tone == 0) || (tone <= MTL_RTEXP_WHITE + 0.01f));

	/* the smoothing leaves no regular pattern, where MetalFX's denoiser takes the light with no filter after it */
	what = "the returned light's smoothing";

	for (i = 1; i < 4; i++)
	{
		const float left = smooth_grid(i);

		CHECK(left < 0.125f);
		grid = fmaxf(grid, 2 * left);
	}

	CHECK(rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));
	td.textureType = MTLTextureType2DArray;
	td.pixelFormat = MTLPixelFormatRGBA16Unorm;
	td.width = td.height = td.arrayLength = 1;
	td.storageMode = MTLStorageModeShared;
	td.usage = MTLTextureUsageShaderRead;
	room_atlas = [rmb_device newTextureWithDescriptor:td];
	[room_atlas replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:0 withBytes:black bytesPerRow:8 bytesPerImage:8];
	rmb_rtdir_close();
	what = "the returned light";
	CHECK(reopen(NULL, 2, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&lamp, 1) &&
			rmb_rtdir_set_bounce(rec, 2, 9) && rmb_rtdir_set_self(NULL, 0) && rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));
	room_view(1, 1, 0, 7, 0, on, m);
	room_smooth = 1;
	room_view(1, 1, 0, 7, 0, even, m);
	room_smooth = 0;
	room_view(0, 1, 0, 7, 0, off, m);
	room_view(1, 0, 0, 7, 0, stock, m);
	CHECK((on[1] > 0.02f) && (on[1] < MTL_RTEXP_WHITE) && (on[0] < 0.2f * on[1]));
	/* the smoothing, over most of this small view, moves it to the left half and adds none */
	CHECK((even[0] > 0.2f * even[1]) && (fabsf(even[0] + even[1] - on[0] - on[1]) < 0.3f * (on[0] + on[1])));
	CHECK((off[0] == 0) && (off[1] == 0));       /* the lamp is off, and so is its light on the ceiling */
	CHECK((stock[0] == 0) && (stock[1] == 0));   /* the stock bounce reads the lightmap, which is black */

	/* a face that glows of itself goes out with its style too */
	CHECK(rmb_rtdir_set_self(own, 2));
	room_view(1, 1, 0, 7, 0, glow, m);
	room_view(0, 1, 0, 7, 0, dark, m);
	CHECK((glow[1] > on[1] * 1.1f) && (dark[1] == 0));
	CHECK(rmb_rtdir_set_self(NULL, 0));

	/* the share of the lightmap, for the light's later turns: a quarter of a half, four times strong */
	[room_atlas replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:0 withBytes:grey bytesPerRow:8 bytesPerImage:8];
	room_view(0, 1, 0.05f, 7, 0, share, m);
	CHECK((share[1] > 0.07f) && (share[1] < 0.101f));

	/* the measure: the same of a view drawn twice as bright */
	what = "the light measured";
	room_view(1, 1, 0, 0, 1, scrap, &m[0]);
	room_view(1, 1, 0, 0, 2, scrap, &m[1]);
	room_view(1, 1, 0, 0, 1, scrap, &m[2]);
	CHECK((m[0] == 0) && (m[1] > 0.1f) && (m[1] < 2) && (fabsf(m[2] - m[1]) < 0.1f * m[1]));
	printf("rmb_light_probe: the head room: %d pixels within %.5f, the brightest past the knee %.3f; the returned light %.4f beside %.4f, smoothed %.4f beside %.4f, %.3f of a grid left by that, "
			"lamp off %.4f, the stock bounce %.4f, a glowing ceiling %.4f, the lightmap's share %.4f; measured %.4f and %.4f\n", n,
			most, tone, on[1], on[0], even[1], even[0], grid, off[1], stock[1], glow[1], share[1], m[1], m[2]);

	/*
	 * the light in the air before the view: counted in the measure a frame later, which the frame after reads; the
	 * same in the picture at brightness 1 and 4, and less at a half
	 */
	what = "the air measured";
	td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:SIDE height:SIDE mipmapped:NO];
	td.storageMode = MTLStorageModePrivate;
	td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	target = [rmb_device newTextureWithDescriptor:td];
	hdr = 1;
	CHECK(rmb_rtair_open(err, sizeof(err)));
	room_air = 4;

	for (i = 0; i < 4; i++)
	{
		room_view(1, 1, 0, 0, 1, scrap, &m[2]);
	}

	air_at[0] = room_air_read(1);
	air_at[1] = room_air_read(4);
	air_at[2] = room_air_read(0.5f);
	CHECK((m[2] > 1.2f * m[1]) && (air_at[0] > 0.01f) && (fabsf(air_at[1] - air_at[0]) < 0.1f * air_at[0]) &&
			(air_at[2] < 0.8f * air_at[0]) && (air_at[2] > 0.4f * air_at[0]));
	printf("rmb_light_probe: the air measured: %.4f with it and %.4f without; its light in the picture %.4f, %.4f at brightness 4, %.4f at a half\n",
			m[2], m[1], air_at[0], air_at[1], air_at[2]);
	room_air = 0;
	rmb_rtair_close();
	target = nil;
	hdr = 0;
	rmb_rtdir_close();
	room_atlas = nil;
	CHECK(rmb_rtdir_open(err, sizeof(err)));
}

/*
 * FIX582: the wall with detail as Ray traced has it. Its fine picture is one slope, up the wall or down it, so the whole
 * wall leans towards the lamp beside it or away; all else of the picture is the same. The pipeline without detail on
 * the same wall, and no slope, are the light of the flat wall. tilt: the picture's blue.
 */
static float
tilt_view(int on, int tilt)
{
	const unsigned char c[3][4] = { { 128, 128, (unsigned char)tilt, 128 }, { 128, 128, 0, 0 }, { 128, 128, 128, 0 } };
	MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
			width:1 height:1 mipmapped:NO];
	float px[4] = { 0 };
	int i;

	td.usage = MTLTextureUsageShaderRead;
	td.storageMode = MTLStorageModeShared;

	for (i = 0; i < 3; i++)
	{
		wall_tex[i] = [rmb_device newTextureWithDescriptor:td];
		[wall_tex[i] replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:c[i] bytesPerRow:4];
	}

	wall_on = on;
	view_draw(1, 0, 1, 0, px);
	wall_on = 0;
	return px[0];
}

static void
tilted(void)
{
	float off, flat, a, b;

	what = "the wall with detail";
	step = 0;
	hdr = 1;
	fx_ao = fx_sun = fx_rts = ceiling = 0;
	fx_dir = 2;
	aside = 60;

	@autoreleasepool
	{
		off = tilt_view(2, 128);
		flat = tilt_view(1, 128);
		a = tilt_view(1, 255);
		b = tilt_view(1, 0);
	}

	rmb_gbuf_set_detail(0, 0, 0, 0);
	rmb_gbuf_set_motion(NULL);
	view_detail = detail_bound = 0;
	aside = 0;
	CHECK((off > 0.2f) && (flat > 0.1f));
	CHECK((fmaxf(a, b) > 1.1f * flat) && (fminf(a, b) < 0.9f * flat));   /* one leans to the lamp and one away */
	printf("rmb_light_probe: the detailed wall, traced: %.4f without, %.4f flat, %.4f and %.4f leaning\n", off, flat, a, b);
	fx_dir = hdr = 0;
}

/*
 * The mean light of the small map's lamp, accumulated, one more view of it. head 0: as it is; else shown at brightness
 * head with the head room (TASK433). *measured: the newest measure, -1 for none; asked for with the head room alone.
 */
static float
seam_view(float head, float *measured)
{
	static const float inv[16] = { 512, 0, 0, 0, 0, 512, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 };
	static const float styles[3 * STYLES] = { 1, 1, 1 };
	static unsigned seq = 1000;
	static unsigned char out[SIDE * SIDE * 8];
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rt_frame_stats_t fs = { 0 };
	rmb_rtfx_io_t io = { 0 };
	rm_rtt_view_t tv;
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .exposure = 1, .nlights = 1 };
	float traced = 0, sum = 0;
	int i;

	memset(&tv, 0, sizeof(tv));
	tv.seq = ++seq;
	tv.alpha = 0.9f;
	rmb_rtt_set_denoise(0);
	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	CHECK(rmb_rtdir_prepare(SIDE, SIDE));
	rmb_rtdir_set_dlights(NULL, 0);

	if (head > 0)
	{
		traced = rm_rtdir_view_head(&v, head);
	}

	rmb_rtdir_set_view(&v, styles);
	CHECK(rmb_rtdir_set_tone((head > 0) ? 1 : 0, SIDE, SIDE) == (head > 0));
	*measured = -1;
	(void)rmb_rtdir_meter(traced, measured);
	CHECK(rmb_rtdir_temporal(&tv, SIDE, SIDE));
	gbuffer(0.5, 0.5);
	io.depth = t_depth;
	io.normal = t_normal;
	io.material = t_material;
	io.lightmap = io.light = t_light;
	rmb_rtdir_fx_trace(&io);
	light_read(io.light, SIDE, out);

	for (i = 0; i < SIDE * SIDE; i++)
	{
		sum += (head > 0) ? (float)((const __fp16 *)out)[4 * i] : ((const unsigned short *)out)[4 * i] / 65535.0f;
	}

	return sum / (SIDE * SIDE);
}

/* the floor of a wall with detail and a polish of a third, under a ceiling of lightmap lm, no lamp lit: what it mirrors, the right half's mean */
static float
mirror_view(float lm, float head)
{
	static const float inv[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 }, styles[3 * STYLES] = { 0 };
	static unsigned char out[SIDE * SIDE * 8];
	const unsigned short g = (unsigned short)(lm * 65535), px[4] = { g, g, g, 65535 };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .eye = { 50, 0, 100, 0 }, .exposure = 1, .nlights = 1 };
	rm_rt_frame_stats_t fs = { 0 };
	rmb_rtfx_io_t io = { 0 };
	float sum = 0;
	int i;

	[room_atlas replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:0 withBytes:px bytesPerRow:8 bytesPerImage:8];
	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	CHECK(rmb_rtdir_prepare(SIDE, SIDE));
	rmb_rtdir_set_dlights(NULL, 0);

	if (head > 0)
	{
		(void)rm_rtdir_view_head(&v, head);
	}

	rmb_rtdir_set_view(&v, styles);
	CHECK(rmb_rtdir_set_tone((head > 0) ? 1 : 0, SIDE, SIDE) == (head > 0));
	(void)rmb_rtdir_temporal(NULL, SIDE, SIDE);
	view_detail = detail_pack = 1;
	detail_shine = 1;
	CHECK(rmb_gbuf_detail_packed());
	tilt_a = 129.0 / 255;
	tilt_l = 128.0 / 255;
	gbuffer(0.5, 0.5);
	tilt_a = tilt_l = 1;
	io.depth = t_depth;
	io.normal = t_normal;
	io.material = t_material;
	io.albedo = t_albedo;
	io.lightmap = io.light = t_light;
	rmb_rtdir_fx_trace(&io);
	light_read(io.light, SIDE, out);
	view_detail = detail_pack = 0;

	for (i = 0; i < SIDE * SIDE; i++)
	{
		if ((i % SIDE) >= SIDE / 2)
		{
			sum += ((head > 0) ? (float)((const __fp16 *)out)[4 * i] : ((const unsigned short *)out)[4 * i] / 65535.0f) / (SIDE * SIDE / 2);
		}
	}

	return sum;
}

/*
 * TASK430: a lit wall of no class with r_rt_gloss on or off and no wall's detail in the frame. Its lightmap's alpha is the
 * map's own and no tilt: the light is the same to the byte. into: the light as it is stored.
 */
static void
unpacked_view(int gloss, float alpha, unsigned short *into)
{
	static const float inv[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1 }, styles[3 * STYLES] = { 1, 1, 1 };
	static unsigned words[MTL_GLOSS_HEAD + 64];   /* 64 triangles, none of a class that mirrors */
	const rm_gloss_t g = { .strength = 1, .head = 1, .top = 1 };
	rm_rt_inst_t world = { .kind = RM_RT_INST_WORLD, .ent = -1, .xform = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 } };
	rm_rtdir_view_t v = { .vp = { 0, 0, SIDE, SIDE }, .eye = { 50, 0, 100, 0 }, .exposure = 1, .nlights = 1 };
	rm_rt_frame_stats_t fs = { 0 };
	rmb_rtfx_io_t io = { 0 };

	words[0] = 64;
	CHECK(rmb_rtdir_set_gloss_map(words, MTL_GLOSS_HEAD + 64));
	frame_no++;
	ring_at = 0;
	cmdbuf = [rmb_queue commandBuffer];
	CHECK(rmb_rt_frame(&world, 1, NULL, 0, 1, &fs) == 1);
	memcpy(v.inv, inv, sizeof(inv));
	CHECK(rmb_rtdir_prepare(SIDE, SIDE));
	rmb_rtdir_set_dlights(NULL, 0);
	rmb_rtdir_set_view(&v, styles);
	rmb_rtdir_set_gloss(gloss ? &g : NULL);
	(void)rmb_rtdir_set_tone(0, SIDE, SIDE);
	(void)rmb_rtdir_temporal(NULL, SIDE, SIDE);
	CHECK(!rmb_gbuf_detail_packed());
	tilt_l = alpha;
	gbuffer(0.5, 0.5);
	tilt_l = 1;
	io.depth = t_depth;
	io.normal = t_normal;
	io.material = t_material;
	io.albedo = t_albedo;
	io.lightmap = io.light = t_light;
	rmb_rtdir_fx_trace(&io);
	light_read(io.light, SIDE, (unsigned char *)into);
	rmb_rtdir_set_gloss(NULL);
}

/* TASK433: the head room where it meets what was there before: a history and a measure of another view, and a stored light */
static void
seams(void)
{
	rm_rtdir_light_t a = { { 0, 0, 60, 900 }, { 0.1f, 0.1f, 0.1f, 0 }, { 0, 0, 0, MTL_RTDIR_NOSPOT } }, b = a;
	const unsigned rec[2] = { mtl_rtsky_brec_pack(0, 0, 0, MTL_RTSKY_NOLM), mtl_rtsky_brec_pack(255, 255, 255, 0) };
	MTLTextureDescriptor *td = [MTLTextureDescriptor new];
	char err[256] = "";
	float m = 0, old, first, off, on, back, lit[3], at[3][2];
	int i;

	what = "the switches in the middle of a map";
	hdr = 0;
	step = 0;
	rmb_rtdir_close();
	CHECK(reopen(NULL, 1, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&a, 1));
	CHECK(rmb_gbuf_textures(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, 0, 0));

	for (i = 0, off = 0; i < 8; i++)
	{
		off = seam_view(0, &m);
	}

	/* the first view on, and the first off again, are as bright as the last before */
	on = seam_view(1, &m);

	for (i = 0; i < 8; i++)
	{
		(void)seam_view(1, &m);
	}

	back = seam_view(0, &m);
	CHECK((off > 0.02f) && (fabsf(on - off) < 0.05f * off) && (fabsf(back - off) < 0.05f * off));

	/* a measure of before is none after the switch was off, nor in a new map */
	what = "a measure of before";
	(void)seam_view(1, &m);
	(void)seam_view(1, &m);
	old = m;
	(void)seam_view(0, &m);
	(void)seam_view(1, &first);
	CHECK((old > 0) && (first == -1));
	(void)seam_view(1, &m);
	CHECK(fabsf(m - old) < 0.05f * old);
	rmb_rtdir_set_view(NULL, NULL);
	b.color[0] = b.color[1] = b.color[2] = 0.005f;
	CHECK(rmb_rtdir_set_lights(&b, 1));
	(void)seam_view(1, &first);
	CHECK(first == -1);
	(void)seam_view(1, &m);
	CHECK((m > 0) && (m < 0.2f * old));

	/* polished metal mirrors the same with the head room: a dark lightmap, and one that the cap holds; twice at brightness 2 */
	what = "the mirrored lightmap";
	td.textureType = MTLTextureType2DArray;
	td.pixelFormat = MTLPixelFormatRGBA16Unorm;
	td.width = td.height = td.arrayLength = 1;
	td.storageMode = MTLStorageModeShared;
	td.usage = MTLTextureUsageShaderRead;
	room_atlas = [rmb_device newTextureWithDescriptor:td];
	rmb_rtdir_close();
	CHECK(reopen(NULL, 2, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&a, 1) &&
			rmb_rtdir_set_bounce(rec, 2, 9) && rmb_rtdir_set_self(NULL, 0));

	for (i = 0; i < 3; i++)
	{
		static const float lm[3] = { 0.02f, 0.1f, 1 };

		lit[i] = mirror_view(lm[i], 0);
		at[i][0] = mirror_view(lm[i], 1);
		at[i][1] = mirror_view(lm[i], 2);
		CHECK((lit[i] > 0.01f) && (fabsf(at[i][0] - lit[i]) < 0.03f * lit[i]));
		CHECK((2 * lit[i] > MTL_RTEXP_KNEE) || (fabsf(at[i][1] - 2 * lit[i]) < 0.06f * lit[i]));
	}

	CHECK((fabsf(lit[1] - 5 * lit[0]) < 0.1f * lit[1]) && (lit[2] < 8 * lit[1]));
	printf("rmb_light_probe: the head room's seams: off %.4f, the first view on %.4f, the first off %.4f; measured %.4f, in a darker map %.4f; "
			"a mirrored lightmap %.4f, %.4f, %.4f, with the head room %.4f, %.4f, %.4f, at brightness 2 %.4f, %.4f, %.4f\n", off, on, back,
			old, m, lit[0], lit[1], lit[2], at[0][0], at[1][0], at[2][0], at[0][1], at[1][1], at[2][1]);

	what = "r_rt_gloss without a wall's detail";

	for (i = 0; i < 3; i++)
	{
		static const float alpha[3] = { 0.2f, 0.6f, 1 };
		static unsigned short plain[4 * SIDE * SIDE], gloss[4 * SIDE * SIDE];
		unsigned most = 0, apart = 0;
		int j;

		unpacked_view(0, alpha[i], plain);
		unpacked_view(1, alpha[i], gloss);

		for (j = 0; j < 4 * SIDE * SIDE; j++)
		{
			most = ((j % 4 < 3) && (plain[j] > most)) ? plain[j] : most;
			apart += plain[j] != gloss[j];
		}

		CHECK((most > 3000) && (apart == 0));
		printf("rmb_light_probe: no detail, the lightmap's alpha %.1f: %u values differ with r_rt_gloss, the brightest %u\n", alpha[i], apart, most);
	}

	rmb_rtdir_close();
	room_atlas = nil;
	CHECK(rmb_rtdir_open(err, sizeof(err)));
}

static void
counts(const char *off_path, const char *count_path)
{
	id<MTLLibrary> with = lib, without = off_path ? RMB_PROBE_LIBRARY(off_path) : nil;
	id<MTLLibrary> counting = count_path ? RMB_PROBE_LIBRARY(count_path) : nil;

	what = "the counts";
	step = 0;
	CHECK(without && counting);

	if (without && counting)
	{
		lib = counting;
		counts_sun();
		lib = with;
		counts_threads();
		counts_lights(with, without, counting);
	}

	lib = with;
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
		int i, ok, alone = (argc > 1) && !strcmp(argv[1], "-counts");

		argc -= alone;
		argv += alone;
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
		threads_open();
		verts = [rmb_device newBufferWithBytes:v length:sizeof(v) options:MTLResourceStorageModeShared];
		tris = [rmb_device newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
		ring = [rmb_device newBufferWithLength:1 << 16 options:MTLResourceStorageModeShared];
		lib = (argc > 1) ? RMB_PROBE_LIBRARY(argv[1]) : nil;
		resolve_pipe = lib ? rmb_gbuf_new_simple(@"rm_vertex_fullscreen", @"rm_fragment_resolve", NULL) : nil;
		ok = resolve_pipe && reopen(NULL, 1, err, sizeof(err)) && rmb_rtdir_open(err, sizeof(err)) && rmb_rtdir_set_lights(&none, 1);
		CHECK(ok);

		if (ok && alone)
		{
			counts((argc > 2) ? argv[2] : NULL, (argc > 3) ? argv[3] : NULL);
		}
		else if (ok)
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
			tilted();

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

			air();
			rooms();
			seams();

			/* the check holds that the counts ran; it leaves them out for the mutants that the views above refuse */
			if ((argc > 3) && argv[3][0])
			{
				fx_rts = dlight = 0;
				counts(argv[2], argv[3]);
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
