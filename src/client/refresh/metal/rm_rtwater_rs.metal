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
 * The water reflections' render-stage path (TASK25; design section 4):
 * the queries in a fragment shader instead of rm_rtwater.metal's compute
 * kernels, on a device whose gate says render-stage (apple9 with
 * supportsRaytracingFromRender) and only with the development cvar
 * r_rt_stage 1 (rm_rtg_stage_water); everywhere else the compute path runs
 * as before.
 *
 * The trace reads the resolved picture at any pixel (a hit the screen
 * shows takes its lit colour), so it cannot run in the lighting resolve:
 * it is a pass of its own after it, a full-screen triangle over the
 * trace's two outputs at the traced size, the render size at
 * r_rt_water_scale 1 and a share of it below. The blur, the upsample, the
 * blend and the forward pass then read those textures unchanged.
 *
 * A translation unit of its own, linked into ref_metal.metallib beside
 * rm_rtwater.metal and rm_rtwater_lo.metal: that file compiled again with
 * the lo unit's macros (RM_RTW_LO_TU: a traced pixel, its G-buffer sample
 * at its source pixel, which at divisor 1 is the pixel itself) and
 * without its kernels (RM_RTW_RS_TU). The trace, the list's test and the
 * counts are its shared functions (rm_rtw_ss_px, rm_rtw_ws_px,
 * rm_rtw_px_listed, rm_rtw_px_count), which the kernels call too. The
 * bindings are the kernels', the divisor at buffer 17.
 *
 * =======================================================================
 */

/* the stock shaders' helpers go unused here */
#pragma clang diagnostic ignored "-Wunused-function"

#define RM_RTW_LO_TU 1
#define RM_RTW_RS_TU 1
#include "rm_rtwater.metal"

/* the trace's outputs (rmb_rtwater.m's t_refl and t_wdist, or the traced size's) */
struct rm_rtw_rs_out
{
	float4 refl [[color(0)]];
	float wd [[color(1)]];
};

/*
 * The fragment's counts and outputs. A SIMD group may hold helper lanes (a
 * quad's pixels past the target's edge), whose device writes are dropped:
 * such a lane counts nothing, and the first lane that is not one adds the
 * group's sums. listed is counted for the world-space path, where the
 * compaction counts its list.
 */
RM_RTW_SHARED rm_rtw_rs_out
rm_rtw_rs_end(thread const rm_rtw_px &s, bool ws, bool listed, device atomic_uint *counts)
{
	const bool live = !simd_is_helper_thread();
	const bool first = (simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live;
	const uint c_ls = simd_sum((live && listed) ? 1u : 0u);
	rm_rtw_rs_out out;

	rm_rtw_px_count(s, ws, live, first, counts);

	if (ws && first)
	{
		atomic_fetch_add_explicit(&counts[RM_RTW_C_LISTED], c_ls, memory_order_relaxed);
	}

	out.refl = s.refl;
	out.wd = s.wd;
	return out;
}

/* r_rt_water_hits 0: every pixel of the traced size, as the kernel of that path */
fragment rm_rtw_rs_out
rm_fragment_rtw_trace_rs(rm_fs_varying in [[stage_in]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lit [[texture(3)]],
		constant rm_rtw_view &v [[buffer(0)]],
		constant float *turb [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]],
		device const float4 *verts [[buffer(7)]],
		device const uint *idx [[buffer(8)]],
		constant rm_rtw_geom &g [[buffer(9)]],
		constant rm_rtw_lo &lo [[buffer(17)]])
{
	const uint2 px = uint2(in.position.xy);
	const rm_rtw_px s = rm_rtw_ss_px(lo, px, true, depth.get_width(), depth.get_height(), depth, normal, mat, lit, v, turb,
			ias, inst, tmat, ntris, verts, idx, g);

	return rm_rtw_rs_end(s, false, true, counts);
}

/*
 * r_rt_water_hits 1: the pixels the compaction would list (the same test),
 * each traced here with no list between; every other one is written 0, no
 * water, as the compaction writes it.
 */
fragment rm_rtw_rs_out
rm_fragment_rtw_trace_ws_rs(rm_fs_varying in [[stage_in]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lit [[texture(3)]],
		texture2d_array<float> lm [[texture(6)]],
		constant rm_rtw_view &v [[buffer(0)]],
		constant float *turb [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]],
		device const float4 *verts [[buffer(7)]],
		device const uint *idx [[buffer(8)]],
		constant rm_rtw_geom &g [[buffer(9)]],
		constant rm_rtw_texs &texs [[buffer(12)]],
		constant rm_rtw_light *lights [[buffer(13)]],
		device const uint *shade [[buffer(14)]],
		constant uint &nshade [[buffer(15)]],
		constant rm_rtw_lo &lo [[buffer(17)]])
{
	const uint w = depth.get_width(), h = depth.get_height();
	const uint2 px = uint2(in.position.xy);
	const bool listed = rm_rtw_px_listed(lo, px, w, h, mat, normal, v);
	const rm_rtw_px s = rm_rtw_ws_px(lo, px, listed, w, h, depth, normal, mat, lit, lm, v, turb, ias, inst, tmat, ntris,
			verts, idx, g, texs, lights, shade, nshade);

	return rm_rtw_rs_end(s, true, listed, counts);
}
