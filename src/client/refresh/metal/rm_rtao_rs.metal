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
 * The AO's render-stage path (TASK61 slice 2, RT9; design section 4):
 * the AO's queries in the lighting resolve's fragment shader, at the
 * resolve's size, in place of rm_rtao_trace's dispatch before it, on a
 * device whose gate says render-stage (apple9 with
 * supportsRaytracingFromRender) and only with the development cvar
 * r_rt_stage 1, at r_rt_ao_scale 1, without the AO's denoiser and RT7's
 * accumulation, without r_rt_ao_show, without the sun and with the
 * shadows off or on the render stage too (rm_rtg_stage_ao); everywhere
 * else the compute path runs as before.
 *
 * A translation unit of its own, linked into ref_metal.metallib beside
 * rm_rtao.metal and rm_rtshadow_rs.metal: rm_rtshadow.metal's helpers,
 * the shadows' trace's body (rm_rts_shade) and the pieces both of their
 * stages call (common/rm_rts_stages.h), taken the way rm_rtshadow_rs.metal
 * takes them (RM_RTS_TEMPORAL_TU, RM_RTS_RS_TU), and rm_rtao.metal's
 * helpers with the pieces both of the AO's stages call
 * (common/rm_rtao_stages.h, TASK262), without its kernels and its
 * development view (RM_RTAO_RS_TU). The stock units hold no new caller of
 * their helpers, so the compute path's frames stay byte-identical (TASK59
 * slice 1b's arrangement).
 *
 * rm_rtao_rs_light makes a pixel's light the way the AO's compute pass
 * writes it: the 8-bit AO of its rays (rm_rtao_world_ao, the function
 * rm_rtao_trace and, at r_rt_ao_rays 1, rm_rtao_trace1 call), the
 * lightmap sample times the factor, and the light texture's
 * rounding. Its two callers:
 *
 * - rm_fragment_resolve_ao_rs, the stock resolve (rm_fragment_resolve)
 *   with that light, where the shadows' resolve draws none;
 * - rm_fragment_resolve_rts_ao_rs, rm_fragment_resolve_rts_rs with that
 *   light, the shadows' term added to it the way rm_fragment_resolve_rts
 *   adds it to the AO's light texture: one resolve for both effects on
 *   the render stage (the shadows' back end draws it, rmb_rtao_rs_join).
 *
 * No counts are taken (r_rt_stats 2 prints no AO line for such a view).
 *
 * =======================================================================
 */

/* the compute kernels' helpers (rm_rts_finish, rm_rtao_store's callers) go unused here */
#pragma clang diagnostic ignored "-Wunused-function"

#define RM_RTS_TEMPORAL_TU 1
#define RM_RTS_RS_TU 1
#include "rm_rtshadow.metal"
#include "rm_rtshadow_rs_count.h"

#define RM_RTAO_RS_TU 1
#include "rm_rtao.metal"

/* a value as the light's texel stores it (rm_rtao_trace's light_out): RGBA16Unorm, RGBA16Float where lim is above 1 (HD6) */
static float
rm_rtao_rs_texel(float x, float lim)
{
	return (lim > 1.0f) ? float(half(x)) : rint(saturate(x) * 65535.0f) / 65535.0f;
}

/*
 * The light of pixel px of material m whose light attachment holds l, the
 * way the AO's compute pass writes it: a lightmapped world pixel's
 * lightmap sample times the factor of its 8-bit AO (rm_rtao_world_ao:
 * rm_rtao_trace's two rays, or with r_rt_ao_rays 1 rm_rtao_trace1's one,
 * the back end's choice of kernel), every other pixel's as it was, each
 * rounded as the light texture stores it (lim the light's limit).
 */
static mtl_rgba_t
rm_rtao_rs_light(constant rm_rtao_view &v, uint2 px, uint m, mtl_rgba_t l, depth2d<float, access::read> depth,
		texture2d<float, access::read> normal, device const ushort *tile, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, float lim)
{
	uint traced = 0, up = 0, rays = 0, hits = 0;
	const float ao = rm_rtao_world_ao(v, px, m, v.rays >= 2u, depth, normal, tile, ias, inst, tmat, ntris, traced, up,
			rays, hits);

	l = mtl_rtao_light(l, m, mtl_rtao_factor(ao, v.floor_));
	l.r = rm_rtao_rs_texel(l.r, lim);
	l.g = rm_rtao_rs_texel(l.g, lim);
	l.b = rm_rtao_rs_texel(l.b, lim);
	l.a = rm_rtao_rs_texel(l.a, lim);
	return l;
}

/*
 * The AO alone. The bindings: the stock resolve's uniforms at buffer 0
 * and its albedo, light (the lightmap) and material at textures 0 to 2;
 * the frame's scene (rmb_rt_bind_scene_fragment) at 3 to 6, of which the
 * AO reads the instance structure and the instances' words; the AO's
 * view, tile, material ids and their count at 7 to 10 (rmb_rtao_rs_bind);
 * the G-buffer's depth and normal at textures 3 and 4.
 */
fragment float4
rm_fragment_resolve_ao_rs(rm_fs_varying in [[stage_in]],
		constant rm_uniforms_resolve &r [[buffer(0)]],
		instance_acceleration_structure ias [[buffer(3)]],
		device const uint *inst [[buffer(4)]],
		constant rm_rtao_view &av [[buffer(7)]],
		device const ushort *tile [[buffer(8)]],
		device const uchar *tmat [[buffer(9)]],
		constant uint &tn [[buffer(10)]],
		texture2d<float> albedo [[texture(0)]],
		texture2d<float> light [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		depth2d<float, access::read> depth [[texture(3)]],
		texture2d<float, access::read> normal [[texture(4)]])
{
	const uint2 px = rm_rts_stage_px(in.position);
	const uint m = mat.read(px).r;
	mtl_rgba_t l;

	if (m == MTL_GB_MAT_NONE)
	{
		discard_fragment();
	}

	l = rm_rtao_rs_light(av, px, m, rm_rts_rgba(light.read(px)), depth, normal, tile, ias, inst, tmat, tn, r.lim);

	{
		const mtl_rgba_t c = mtl_gb_resolve(rm_rts_rgba(albedo.read(px)), l, m, r.env, r.scale, r.lim);

		return float4(c.r, c.g, c.b, c.a);
	}
}

/*
 * The shadows and the AO. The bindings: rm_fragment_resolve_rts_rs's (0
 * to 11 and textures 0 to 5, rmb_rtshadow.m's rmb_rts_resolve_rs), and
 * the AO's view, tile, material ids and their count at 12 to 15
 * (rmb_rtao_rs_join); the AO's rays meet the same instance structure.
 */
fragment float4
rm_fragment_resolve_rts_ao_rs(rm_fs_varying in [[stage_in]],
		constant rm_uniforms_resolve &r [[buffer(0)]],
		constant rm_rts_view &v [[buffer(1)]],
		constant rm_rts_light *lights [[buffer(2)]],
		instance_acceleration_structure ias [[buffer(3)]],
		device const uint *inst [[buffer(4)]],
		device const uchar *transmit [[buffer(5)]],
		constant uint &ntris [[buffer(6)]],
		device const uint *tri_surf [[buffer(7)]],
		device const float4 *vecs [[buffer(8)]],
		constant rm_rts_mapn &mapn [[buffer(9)]],
		device const uint *vert_surf [[buffer(10)]],
		device const float4 *ents [[buffer(11)]],
		constant rm_rtao_view &av [[buffer(12)]],
		device const ushort *tile [[buffer(13)]],
		device const uchar *tmat [[buffer(14)]],
		constant uint &tn [[buffer(15)]],
		device atomic_uint *counts [[buffer(16)]],
		texture2d<float> albedo [[texture(0)]],
		texture2d<float> light [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		depth2d<float, access::read> depth [[texture(3)]],
		texture2d<float, access::read> normal [[texture(4)]],
		texture2d<uint, access::read> gsurf [[texture(5)]])
{
	const uint2 px = rm_rts_stage_px(in.position);
	const uint m = mat.read(px).r;
	mtl_rgba_t l;

	if (m == MTL_GB_MAT_NONE)
	{
		discard_fragment();
	}

	/* the AO's light first: the shadows' compute resolve adds its term to the AO's light texture */
	l = rm_rtao_rs_light(av, px, m, rm_rts_rgba(light.read(px)), depth, normal, tile, ias, inst, tmat, tn, r.lim);

	if (m == MTL_GB_MAT_WORLD)
	{
		const rm_rts_px s = rm_rts_shade(true, px, depth, normal, mat, v, lights, ias, inst, transmit, ntris, tri_surf,
				vecs, mapn, gsurf, vert_surf, ents);
		/* the term (rm_rts_px_term, rm_rts_finish's); the compute path's passes through an RGBA16Float texture: its rounding */
		const float3 t = float3(half3(rm_rts_px_term(s, rm_rts_px_words(s), lights)));

		l = mtl_rts_light(l, t.r, t.g, t.b, r.lim);
		/* slice 4: the shadows' counts of the pixel, at buffer 16 as the shadows' own resolve takes them */
		rm_rts_rs_count(s, counts);
	}

	{
		const mtl_rgba_t c = mtl_gb_resolve(rm_rts_rgba(albedo.read(px)), l, m, r.env, r.scale, r.lim);

		return float4(c.r, c.g, c.b, c.a);
	}
}

/*
 * TASK61 slice 3 (option E): below r_rt_ao_scale 1 the AO's queries go to
 * a fragment pass of their own at the reduced size, a full-screen
 * triangle over the reduced-size AO (an R8Unorm colour attachment,
 * rmb_rtao.m's t_ao_lo), which writes what rm_rtao_trace_lo writes: the
 * 8-bit AO of each traced pixel's rays, from the G-buffer sample of its
 * source pixel (rm_rtao_lo_ao, the function that kernel calls), 1 where
 * that is not a world pixel that traces. rm_rtao_upsample then writes the
 * render-size AO and light unchanged. No counts are taken. The bindings
 * are that kernel's without the counts (buffer 6) and the reduced-size AO
 * (texture 6, the colour attachment here).
 */
fragment float4
rm_fragment_rtao_lo_rs(rm_fs_varying in [[stage_in]],
		constant rm_rtao_view &v [[buffer(0)]],
		device const ushort *tile [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]])
{
	const uint2 px = rm_rts_stage_px(in.position);
	uint rays = 0, hits = 0;

	/* every pixel of the target is a traced pixel: the compute kernel's inside */
	return float4(rm_rtao_lo_ao(v, px, depth, normal, mat, tile, ias, inst, tmat, ntris, rays, hits), 0.0f, 0.0f, 1.0f);
}
