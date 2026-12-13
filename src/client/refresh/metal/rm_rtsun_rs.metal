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
 * The sun and sky shadow's render-stage path (TASK25 slice 2; design
 * section 4): the rays in a fragment shader instead of rm_rtsun.metal's
 * compute kernels, on a device whose gate says render-stage (apple9 with
 * supportsRaytracingFromRender), only with the development cvar
 * r_rt_stage 1 and while RT7 does not accumulate the sun
 * (rm_rtg_stage_sun); everywhere else the compute path runs as before.
 *
 * A pass of its own before the lighting resolve, where the dispatch is: a
 * full-screen triangle over the two textures the kernel writes. At
 * r_rt_sun_scale 1 those are the class and the light the resolve reads,
 * made from the light it would have read (the AO's, where the AO made
 * one): another texture, so the pass reads none it writes. Below 1 they
 * are the traced size's class and visibility, and rm_rtsun_up runs after
 * the pass as it does after the kernel.
 *
 * A translation unit of its own, linked into ref_metal.metallib beside
 * rm_rtsun.metal and rm_rtsun_lo.metal: that file compiled again with the
 * lo unit's macro and without its kernels (RM_RTSUN_RS_TU). The trace, the
 * light and the counts are its shared functions (rm_rtsun_px_trace,
 * rm_rtsun_px_light, rm_rtsun_px_count), which the kernels call too, and
 * the bindings are the kernels'.
 *
 * =======================================================================
 */

/* the stock shaders' helpers go unused here */
#pragma clang diagnostic ignored "-Wunused-function"

#define RM_RTSUN_LO_TU 1
#define RM_RTSUN_RS_TU 1
#include "rm_rtsun.metal"

/* r_rt_sun_scale 1: rmb_rtsun.m's t_class and t_light */
struct rm_rtsun_rs_out
{
	uint cls [[color(0)]];
	float4 light [[color(1)]];
};

/* below it: t_cls_lo and t_vis_lo */
struct rm_rtsun_lo_rs_out
{
	uint cls [[color(0)]];
	float vis [[color(1)]];
};

/*
 * A fragment's counts. A SIMD group may hold helper lanes (a quad's pixels
 * past the target's edge), whose device writes are dropped: such a lane
 * counts nothing, and the first lane that is not one adds the group's sums.
 */
RM_RTSUN_SHARED void
rm_rtsun_rs_count(uint cls, device atomic_uint *counts)
{
	const bool live = !simd_is_helper_thread();
	const bool first = (simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live;

	rm_rtsun_px_count(live ? cls : MTL_RTSUN_C_NONE, first, counts);
}

/* every pixel of the render size */
fragment rm_rtsun_rs_out
rm_fragment_rtsun_rs(rm_fs_varying in [[stage_in]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lm [[texture(3)]],
		texture2d<float, access::read> base [[texture(4)]],
		constant rm_rtsun_view &v [[buffer(0)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]])
{
	const uint2 px = uint2(in.position.xy);
	const rm_rtsun_px s = rm_rtsun_px_trace(true, px, depth, normal, mat, lm, v, ias, inst, tmat, ntris);
	rm_rtsun_rs_out out;

	rm_rtsun_rs_count(s.cls, counts);
	out.cls = s.cls;
	out.light = rm_rtsun_px_light(s, base.read(px), v);
	return out;
}

/* every pixel of the traced size, its sample at its source pixel */
fragment rm_rtsun_lo_rs_out
rm_fragment_rtsun_lo_rs(rm_fs_varying in [[stage_in]],
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lm [[texture(3)]],
		constant rm_rtsun_view &v [[buffer(0)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device atomic_uint *counts [[buffer(6)]])
{
	const uint2 sp = rm_rtsun_lo_src(uint2(in.position.xy), v.div, depth.get_width(), depth.get_height());
	const rm_rtsun_px s = rm_rtsun_px_trace(true, sp, depth, normal, mat, lm, v, ias, inst, tmat, ntris);
	rm_rtsun_lo_rs_out out;

	rm_rtsun_rs_count(s.cls, counts);
	out.cls = s.cls;
	out.vis = s.vis;
	return out;
}
