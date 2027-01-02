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
 * rm_rtexp_meter (TASK433), run only while r_rt_adapt is on: the mean log
 * light of a frame of the Ray traced look, from every MTL_RTEXP_STEP-th
 * world pixel of the traced light (common/mtl_rtexp_math.h) and the light
 * that the air before it had a frame ago (r_rt_air), into two
 * words that the host reads once the frame completed; it changes no
 * picture. And rm_rtexp_tone, run while r_rt_adapt or r_rt_live is on,
 * after the accumulation: the world's light brought back from its head
 * room, with the contrast and the soft end of mtl_rtexp_tone; every other
 * pixel as it was.
 *
 * =======================================================================
 */

#include <metal_stdlib>

using namespace metal;

#include "common/mtl_shader_math.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_rtexp_math.h"
#include "common/mtl_rtair_math.h"

kernel void
rm_rtexp_meter(texture2d<float, access::read> light [[texture(0)]],
		texture2d<uint, access::read> mat [[texture(1)]],
		texture2d<float, access::read> air [[texture(2)]],
		constant float &k [[buffer(0)]],
		device atomic_uint *sums [[buffer(1)]],
		constant float &strength [[buffer(2)]],
		uint2 at [[thread_position_in_grid]])
{
	const uint2 px = at * MTL_RTEXP_STEP + MTL_RTEXP_STEP / 2u;
	uint q = 0u, n = 0u;

	if ((px.x < light.get_width()) && (px.y < light.get_height()) && (mat.read(px).r == MTL_GB_MAT_WORLD))
	{
		const float4 c = light.read(px);

		float a = 0.0f;

		/* strength 0: no air was traced, and another picture is bound in its place */
		if (strength > 0.0f)
		{
			const float3 l = strength * air.read(min(px / MTL_RTA_DIV, uint2(air.get_width() - 1u, air.get_height() - 1u))).rgb;

			a = mtl_rta_tone(max(l.r, max(l.g, l.b)));
		}

		q = mtl_rtexp_q(c.r, c.g, c.b, k, a);
		n = 1u;
	}

	q = simd_sum(q);
	n = simd_sum(n);

	if (simd_is_first())
	{
		atomic_fetch_add_explicit(&sums[0], q, memory_order_relaxed);
		atomic_fetch_add_explicit(&sums[1], n, memory_order_relaxed);
	}
}

kernel void
rm_rtexp_tone(texture2d<float, access::read> light [[texture(0)]],
		texture2d<uint, access::read> mat [[texture(1)]],
		texture2d<float, access::write> out [[texture(2)]],
		constant float &contrast [[buffer(0)]],
		uint2 px [[thread_position_in_grid]])
{
	float4 c;

	if ((px.x >= out.get_width()) || (px.y >= out.get_height()))
	{
		return;
	}

	c = light.read(px);

	if (mat.read(px).r == MTL_GB_MAT_WORLD)
	{
		c.rgb *= mtl_rtexp_tone(max(c.r, max(c.g, c.b)), contrast);
	}

	out.write(c, px);
}
