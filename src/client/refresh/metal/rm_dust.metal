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
 *
 * =======================================================================
 *
 * The dust in the air (r_rt_dust, TASK443; rmb_dust.m), in a translation
 * unit of its own: it includes rm_rtair.metal for the air's light at a
 * place, every entry point of that file and of the direct light's renamed.
 *
 * - rm_dust_light, once a speck: the light that the air at the speck's
 *   place throws toward the eye, asked the way the air's own trace asks
 *   (rm_rta_at: the lights in reach with a shadow ray, and the sun), so a
 *   speck is lit exactly where the air about it is: bright in a shaft or
 *   by a lamp, dark in the dark and in a wall's shadow. The numbers it
 *   asks with are the speck's own and do not change from frame to frame,
 *   so it does not flicker.
 * - rm_vertex_dust, rm_fragment_dust: a speck as a small soft disc over
 *   the lit picture, a few pixels wide at the most, the near ones wider
 *   and fainter (out of focus), added to what is there and hidden by what
 *   the G-buffer shows before it.
 *
 * =======================================================================
 */

#define rm_rta_unused_trace rm_dust_unused_dir_trace
#define rm_rta_unused_show rm_dust_unused_dir_show
#define rm_rta_trace rm_dust_unused_trace
#define rm_rta_gather rm_dust_unused_gather
#define rm_fragment_rta rm_dust_unused_over
#define rm_fragment_rta_sky rm_dust_unused_sky
#include "rm_rtair.metal"
#include "common/mtl_dust_math.h"

kernel void
rm_dust_light(constant rm_rtdir_view &v [[buffer(0)]],
		constant packed_float3 *styles [[buffer(1)]],
		instance_acceleration_structure ias [[buffer(2)]],
		device const uint *inst [[buffer(3)]],
		device const uchar *tmat [[buffer(4)]],
		constant uint &ntris [[buffer(5)]],
		device const uint *grid [[buffer(6)]],
		device const rm_rtdir_light *lights [[buffer(9)]],
		device const mtl_dust_mote_t *motes [[buffer(12)]],
		device float4 *lit [[buffer(13)]],
		constant mtl_dust_view_t &d [[buffer(14)]],
		uint i [[thread_position_in_grid]])
{
	if (i >= min(d.count, MTL_DUST_MAX))
	{
		return;
	}

	const mtl_dust_mote_t m = motes[i];
	const float3 p = float3(m.x, m.y, m.z);
	const float3 to = p - v.eye.xyz;
	const float3 dir = to / max(length(to), 0.001f);
	/* with the mood as cold as the air's: a speck is not warmer than the shaft it hangs in */
	const float3 sun = rm_rta_mood(MTL_RTA_SUN * mtl_rta_phase(dot(v.sun_dir.xyz, dir)) *
			mix(v.sun.rgb, max(v.sun.r, max(v.sun.g, v.sun.b)) * float3(1.0f, 0.86f, 0.66f), MTL_RTA_PALE), d.cool);
	float3 sum = float3(0.0f);
	float shaft = 0.0f;

	for (uint k = 0u; k < MTL_DUST_ASKS; k++)
	{
		float2 sunlit = float2(0.0f);

		sum += rm_rta_at(v, p, dir, fract(m.seed * 91.7f + (float(k) + 0.5f) / float(MTL_DUST_ASKS)),
				fract(float2(m.seed * 37.3f, m.seed * 53.9f) + float(k) * float2(0.7548777f, 0.5698403f)), sunlit, styles, ias, inst, tmat,
				ntris, lights, grid);
		/* the sun's light only within walls and a roof: under the open sky a speck before the sky would be a star */
		shaft += sunlit.x * max(sunlit.y - MTL_RTA_YARD, 0.0f) / (1.0f - MTL_RTA_YARD);
	}

	lit[i] = float4((sum + MTL_DUST_SUN * shaft * sun) / float(MTL_DUST_ASKS), 1.0f);
}

struct rm_dust_varying
{
	float4 position [[position]];
	float2 at;                      /* from the speck's middle, in pixels */
	float3 color [[flat]];
	float half_width [[flat]];
	float dist [[flat]];
};

vertex rm_dust_varying
rm_vertex_dust(uint vid [[vertex_id]],
		uint iid [[instance_id]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_dust_view_t &d [[buffer(1)]],
		device const mtl_dust_mote_t *motes [[buffer(2)]],
		device const float4 *lit [[buffer(3)]])
{
	const mtl_dust_mote_t m = motes[iid];
	const float3 p = float3(m.x, m.y, m.z);
	const float4x4 mvp = float4x4(float4(d.mvp[0], d.mvp[1], d.mvp[2], d.mvp[3]), float4(d.mvp[4], d.mvp[5], d.mvp[6], d.mvp[7]),
			float4(d.mvp[8], d.mvp[9], d.mvp[10], d.mvp[11]), float4(d.mvp[12], d.mvp[13], d.mvp[14], d.mvp[15]));
	const float4 h = mvp * float4(p, 1.0f);
	const float dist = length(p - v.eye.xyz);
	const float level = floor(m.seed), seed = m.seed - level;
	const float r = mtl_dust_radius(seed);
	/* its width in the picture's pixels, and in this view's, which a scaler makes fewer */
	const float wide = mtl_dust_width(r, dist, d.focal, d.height), width = mtl_dust_drawn(wide, d.scale);
	/* the air's light at its place, held below white, and paler than the lamp it comes from */
	const float3 air = lit[iid].rgb;
	const float top = max(air.r, max(air.g, air.b)), held = mtl_dust_tone(top);
	const float3 pale = mix(air * (held / max(top, 1.0e-6f)), float3(held), MTL_DUST_PALE);
	/* and of that the speck's own share: its size, its turn, how far it is, and how much out of focus */
	const float3 light = min(pale * (d.strength * mtl_dust_fade(dist, mtl_dust_far((unsigned)level)) * mtl_dust_dim(dist) *
			mtl_dust_energy(mtl_dust_sharp(r, dist, d.focal), wide, mtl_dust_fine(d.height)) * mtl_dust_spread(wide, d.scale, width) * mtl_dust_catch(seed) *
			mtl_dust_glint(seed, d.time)), float3(1.0f));
	const float most = max(light.r, max(light.g, light.b));
	const float2 corner = float2(float(vid & 1u), float(vid >> 1u)) * 2.0f - 1.0f;
	const float reach = 0.5f * width + 1.0f;
	rm_dust_varying o;

	o.at = corner * reach;
	o.half_width = 0.5f * width;
	o.dist = dist;
	o.color = light;

	/* one that shows nothing, or is not before the eye, is no triangle at all */
	if (!(h.w > 0.0f) || !(most > 1.0f / 512.0f))
	{
		o.position = float4(2.0f, 2.0f, 2.0f, 1.0f);
	}
	else
	{
		const float2 n = h.xy / h.w;
		const float2 px = float2(v.vp.x + (n.x * 0.5f + 0.5f) * v.vp.z, v.vp.y + (0.5f - n.y * 0.5f) * v.vp.w) + o.at + float2(d.off[0], d.off[1]);

		o.position = float4(px.x / d.target[0] * 2.0f - 1.0f, 1.0f - px.y / d.target[1] * 2.0f, 0.5f, 1.0f);
	}

	return o;
}

fragment float4
rm_fragment_dust(rm_dust_varying in [[stage_in]],
		constant rm_rtdir_view &v [[buffer(0)]],
		constant mtl_dust_view_t &d [[buffer(1)]],
		depth2d<float, access::read> depth [[texture(0)]])
{
	const float2 f = in.position.xy;
	float3 dir;

	/* the view's own rectangle, and no pixel beside it */
	if ((f.x < v.vp.x) || (f.y < v.vp.y) || (f.x >= v.vp.x + v.vp.z) || (f.y >= v.vp.y + v.vp.w))
	{
		discard_fragment();
	}

	/* after the scaler the depth is the small view's */
	const uint2 px = min((d.deep > 0.0f) ? uint2(max(float2(d.from[0], d.from[1]) + (f - v.vp.xy) * d.deep, 0.0f)) : uint2(f),
			uint2(depth.get_width() - 1u, depth.get_height() - 1u));
	const float len = rm_rta_ray(v, (d.deep > 0.0f) ? uint2(f) : px, depth.read(px), 1.0e6f, dir);
	/* soft at its rim: a disc where it is wide, a dot where it is fine */
	const float a = 1.0f - smoothstep(max(in.half_width - 1.0f, 0.0f), in.half_width + 1.0f, length(in.at));

	/* added to the picture, and less so just before what the picture shows: it does not cut into a wall */
	return float4(in.color * (a * mtl_dust_01((len - in.dist) / MTL_DUST_SOFT)), 0.0f);
}
