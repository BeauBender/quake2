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
 * The dlight shadows' render-stage path (TASK61 slice 1, RT9; design
 * section 4): the shadow queries in the lighting resolve's fragment
 * shader, at the resolve's size, in place of rm_rts_trace's dispatch
 * before it, on a device whose gate says render-stage (apple9 with
 * supportsRaytracingFromRender) and only with the development cvar
 * r_rt_stage 1, at r_rt_shadows_scale 1, without RT7's accumulation and
 * without a development view (rm_rtg_stage); everywhere else the compute
 * path runs as before.
 *
 * A translation unit of its own, linked into ref_metal.metallib beside
 * rm_rtshadow.metal, rm_rtshadow_temporal.metal and rm_rtshadow_lo.metal:
 * that file's helpers and the trace's copy (rm_rts_shade, which
 * tests/check-ref-metal.sh pins line for line to rm_rts_trace's body),
 * without rm_rts_trace and the stock resolve (RM_RTS_TEMPORAL_TU) and
 * without the temporal and reduced-size kernels (RM_RTS_RS_TU). The stock
 * units hold no new caller of their helpers, so the compute path's frames
 * stay byte-identical (TASK59 slice 1b's arrangement).
 *
 * rm_fragment_resolve_rts_rs is rm_fragment_resolve_rts with
 * r_rt_shadows_show 0: the stock product of rm_fragment_resolve
 * (mtl_gb_resolve), with a world pixel's light raised by the term
 * (mtl_rts_light), the term now made here from rm_rts_shade's lights and
 * visibilities as rm_rts_finish makes it, and rounded to half precision
 * as the compute path's RGBA16Float term texture stores it. Slice 4: a
 * world pixel's counts are taken as rm_rts_finish takes them
 * (rm_rtshadow_rs_count.h), into the frame's slot at buffer 16, so
 * r_rt_stats 2 prints the shadows' line for such a view.
 *
 * =======================================================================
 */

/* the compute kernels' helpers (rm_rts_finish, rm_rts_rgba's callers) go unused here */
#pragma clang diagnostic ignored "-Wunused-function"

#define RM_RTS_TEMPORAL_TU 1
#define RM_RTS_RS_TU 1
#include "rm_rtshadow.metal"
#include "rm_rtshadow_rs_count.h"

/*
 * The bindings: the stock resolve's uniforms at buffer 0 and its albedo,
 * light and material at textures 0 to 2; the shadows' view and lights at
 * buffers 1 and 2; the frame's scene (rmb_rt_bind_scene_fragment) at 3 to
 * 6; the map's tables at 7 to 10 and the frame's entity table at 11, as
 * the compute kernel's 7 to 11; the G-buffer's depth, normal and surface
 * attachment at textures 3 to 5 (the material in the surface's place,
 * unread, with v.gsurf 0); slice 4: the frame's counts at buffer 16.
 */
fragment float4
rm_fragment_resolve_rts_rs(rm_fs_varying in [[stage_in]],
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
		device atomic_uint *counts [[buffer(16)]],
		texture2d<float> albedo [[texture(0)]],
		texture2d<float> light [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		depth2d<float, access::read> depth [[texture(3)]],
		texture2d<float, access::read> normal [[texture(4)]],
		texture2d<uint, access::read> gsurf [[texture(5)]])
{
	const uint2 px = uint2(in.position.xy);
	const uint m = mat.read(px).r;
	mtl_rgba_t l;

	if (m == MTL_GB_MAT_NONE)
	{
		discard_fragment();
	}

	l = rm_rts_rgba(light.read(px));

	if (m == MTL_GB_MAT_WORLD)
	{
		const rm_rts_px s = rm_rts_shade(true, px, depth, normal, mat, v, lights, ias, inst, transmit, ntris, tri_surf,
				vecs, mapn, gsurf, vert_surf, ents);
		const uint pidx = mtl_rts_pack_idx(s.top, s.flags), pvis = mtl_rts_pack_vis(s.vis[0], s.vis[1], s.vis[2], s.vis[3]);
		float3 t = float3(0.0f);

		/* the term: each light's add, times its visibility where traced (1 past the four), as rm_rts_finish */
		for (uint i = 0; i < s.nl; i++)
		{
			if (s.adds[i] > 0.0f)
			{
				t += mtl_rts_light_vis(pidx, pvis, i) * s.adds[i] * lights[i].color.rgb;
			}
		}

		/* the compute path's term passes through an RGBA16Float texture: the same rounding here */
		t = float3(half3(t));
		l = mtl_rts_light(l, t.r, t.g, t.b);
		/* slice 4: the pixel's counts, as the kernel's */
		rm_rts_rs_count(s, counts);
	}

	{
		const mtl_rgba_t c = mtl_gb_resolve(rm_rts_rgba(albedo.read(px)), l, m, r.env, r.scale);

		return float4(c.r, c.g, c.b, c.a);
	}
}

/*
 * TASK61 slice 3 (option E): below r_rt_shadows_scale 1 the queries go to
 * a fragment pass of their own at the traced size, a full-screen triangle
 * over the traced size's packed words (an RG32Uint colour attachment,
 * rmb_rtshadow.m's t_out_lo), which writes what rm_rts_trace_lo writes:
 * each traced pixel's packed words, from the G-buffer sample of its source
 * pixel (TASK157's layout). rm_rts_up then builds the two render-size
 * outputs the stock resolve reads, unchanged. Slice 4: each pixel's counts
 * are taken as rm_rts_lo_finish takes them (rm_rtshadow_rs_count.h), into
 * the frame's slot at buffer 6, as the kernel's; rm_rts_up adds its own.
 * tests/check-ref-metal.sh pins the lines below to rm_rts_trace_lo's and
 * rm_rts_lo_finish's, which RM_RTS_RS_TU leaves out of this unit with the
 * kernels: so the struct and the source pixel's helper are copied here.
 */

#include "common/mtl_rtup_math.h"

/* rm_rtshadow.metal's rm_rts_lo (rmb_rtshadow.m's rmb_rts_lo_t): the view's divisor */
struct rm_rts_lo
{
	uint div;
	uint pad[3];
};

/* the render-size pixel traced pixel px takes its G-buffer sample from, as rm_rtshadow.metal's */
static uint2
rm_rts_lo_src(uint2 px, uint div, uint fw, uint fh)
{
	return uint2(mtl_rtup_src(px.x, div, fw), mtl_rtup_src(px.y, div, fh));
}

/*
 * The bindings are rm_rts_trace_lo's without the packed words (texture 11,
 * the colour attachment here): the counts at buffer 6 (slice 4), the view and
 * lights at buffers 0 and 1, the frame's scene at 2 to 5
 * (rmb_rt_bind_scene_fragment), the map's tables at 7 to 10, the frame's
 * entity table at 11, the divisor at 13; the G-buffer's depth, normal,
 * material and surface attachment at textures 0, 1, 2 and 5.
 */
fragment uint4
rm_fragment_rts_lo_rs(rm_fs_varying in [[stage_in]],
		constant rm_rts_view &v [[buffer(0)]],
		constant rm_rts_light *lights [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *transmit [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]],
		device const uint *tri_surf [[buffer(7)]],
		device const float4 *vecs [[buffer(8)]],
		constant rm_rts_mapn &mapn [[buffer(9)]],
		device const uint *vert_surf [[buffer(10)]],
		device const float4 *ents [[buffer(11)]],
		constant rm_rts_lo &lo [[buffer(13)]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<uint, access::read> gsurf [[texture(5)]])
{
	const uint2 px = uint2(in.position.xy);
	const uint2 sp = rm_rts_lo_src(px, lo.div, depth.get_width(), depth.get_height());
	const rm_rts_px s = rm_rts_shade(true, sp, depth, normal, mat, v, lights, ias, inst, transmit, ntris, tri_surf, vecs,
			mapn, gsurf, vert_surf, ents);

	/* slice 4: every pixel's counts, as rm_rts_lo_finish's */
	rm_rts_rs_count(s, counts);

	/* every pixel of the target is a traced pixel: the compute kernel's inside */
	return uint4(mtl_rts_pack_vis(s.vis[0], s.vis[1], s.vis[2], s.vis[3]), mtl_rts_pack_idx(s.top, s.flags), 0, 0);
}
