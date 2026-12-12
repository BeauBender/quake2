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
 * The AO's pieces that both of its stages run (TASK262, architecture
 * review AR-18): one definition each, called by the compute kernels
 * (rm_rtao.metal's rm_rtao_trace, rm_rtao_trace1 and rm_rtao_trace_lo)
 * and by the render stage's fragments (rm_rtao_rs.metal, TASK61), so the
 * two stages cannot drift apart. Metal Shading Language only: it reads
 * rm_rtao_view, rm_rtao_position, rm_rtao_hit and rm_rtao_rays, and
 * rm_rtao.metal includes it after them, outside RM_RTAO_RS_TU, so both
 * units hold it. Each function keeps the arithmetic, and its order, of
 * the kernel it came from: the shaders build with fast math, and a
 * reordered sum can change a frame's bits.
 *
 * =======================================================================
 */

#ifndef RM_RTAO_STAGES_H
#define RM_RTAO_STAGES_H

/* the 8-bit AO (the R8Unorm AO texture's value), which the factor is taken from as the stored value */
static inline __attribute__((always_inline)) float
rm_rtao_q8(float ao)
{
	return rint(ao * 255.0f) / 255.0f;
}

/*
 * TASK57's two rays (r_rt_ao_rays 2, rm_rtao_trace's arithmetic): from o
 * about the unit normal n, the numbers of pixel px of the tile; the AO of
 * the two, the rays and hits added to rays and hits.
 */
static inline __attribute__((always_inline)) float
rm_rtao_rays2(constant rm_rtao_view &v, uint2 px, float3 o, float3 n, device const ushort *tile,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		thread uint &rays, thread uint &hits)
{
	float occ[MTL_RTAO_RAYS];

	for (uint k = 0; k < MTL_RTAO_RAYS; k++)
	{
		const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2 * k)], v.frame, 2 * k);
		const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2 * k + 1)], v.frame, 2 * k + 1);
		const mtl_rtao_v3_t dd = mtl_rtao_dir(mtl_rtao_v3(n.x, n.y, n.z), k, u, w);
		const float t = rm_rtao_hit(ray(o, float3(dd.x, dd.y, dd.z), 0.0f, v.range), ias, inst, tmat, ntris);

		occ[k] = mtl_rtao_occlusion(t >= 0.0f, t, v.range);
		rays++;
		hits += (t >= 0.0f) ? 1u : 0u;
	}

	return mtl_rtao_ao(occ[0], occ[1]);
}

/*
 * The AO of a world pixel's rays, before its 8-bit rounding: from the
 * G-buffer sample at sp, a surface with a depth short of the far plane and
 * a written normal (mtl_rtp_below1, mtl_rtp_above_half), its position and
 * unit normal, and the rays from it offset along the normal
 * (mtl_rtao_bias), with the numbers of pixel px of the tile: two by
 * rm_rtao_rays2 or, with two false, v.rays by rm_rtao_rays. 1 where the
 * sample is not such a surface. traced is set to 1 where it is, and up
 * to whether its normal points up.
 */
static inline __attribute__((always_inline)) float
rm_rtao_px(constant rm_rtao_view &v, uint2 px, uint2 sp, bool two, depth2d<float, access::read> depth,
		texture2d<float, access::read> normal, device const ushort *tile, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, thread uint &traced, thread uint &up,
		thread uint &rays, thread uint &hits)
{
	const float d = depth.read(sp);
	const float4 nn = normal.read(sp);
	float ao = 1.0f;

	if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
	{
		const float3 n = normalize(nn.xyz * 2.0f - 1.0f);
		const float3 p = rm_rtao_position(v, sp, d);
		const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);

		traced = 1;
		up = (n.z > 0.99f) ? 1u : 0u;
		ao = two ? rm_rtao_rays2(v, px, o, n, tile, ias, inst, tmat, ntris, rays, hits) :
			rm_rtao_rays(v, px, o, n, tile, ias, inst, tmat, ntris, rays, hits);
	}

	return ao;
}

/*
 * The 8-bit AO of render-size pixel px of material m (the AO at the drawn
 * size, r_rt_ao_scale 1): its rays where it is a world pixel, 1 elsewhere.
 */
static inline __attribute__((always_inline)) float
rm_rtao_world_ao(constant rm_rtao_view &v, uint2 px, uint m, bool two, depth2d<float, access::read> depth,
		texture2d<float, access::read> normal, device const ushort *tile, instance_acceleration_structure ias,
		device const uint *inst, device const uchar *tmat, uint ntris, thread uint &traced, thread uint &up,
		thread uint &rays, thread uint &hits)
{
	float ao = 1.0f;

	if (m == MTL_GB_MAT_WORLD)
	{
		ao = rm_rtao_px(v, px, px, two, depth, normal, tile, ias, inst, tmat, ntris, traced, up, rays, hits);
	}

	return rm_rtao_q8(ao);
}

/*
 * The 8-bit AO of traced pixel px below r_rt_ao_scale 1 (TASK157): the
 * rays (v.rays) from the render-size pixel mtl_rtao_lo_src gives where it
 * is a world pixel, 1 elsewhere.
 */
static inline __attribute__((always_inline)) float
rm_rtao_lo_ao(constant rm_rtao_view &v, uint2 px, depth2d<float, access::read> depth,
		texture2d<float, access::read> normal, texture2d<uint, access::read> mat, device const ushort *tile,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		thread uint &rays, thread uint &hits)
{
	const uint2 sp = uint2(mtl_rtao_lo_src(px.x, v.div, depth.get_width()),
			mtl_rtao_lo_src(px.y, v.div, depth.get_height()));
	uint traced = 0, up = 0;
	float ao = 1.0f;

	if (mat.read(sp).r == MTL_GB_MAT_WORLD)
	{
		ao = rm_rtao_px(v, px, sp, false, depth, normal, tile, ias, inst, tmat, ntris, traced, up, rays, hits);
	}

	return rm_rtao_q8(ao);
}

#endif
