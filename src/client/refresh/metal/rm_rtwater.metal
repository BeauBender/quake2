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
 * The shaders of ref_metal's ray-traced water reflections (RT6, TASK58;
 * docs/plans/metal-raytracing-design.md, sections 2 and 3), linked into
 * ref_metal.metallib beside rm_gbuf.metal, rm_rtshadow.metal and
 * rm_rtao.metal:
 *
 * - rm_rtw_trace, the compute pass after the lighting resolve, the last
 *   of the ray passes: each pixel's water, the opaque water the raster
 *   drew (material 3: its point from the depth, its normal from the
 *   G-buffer) or, on another pixel of the view, translucent water a ray
 *   from the eye meets in front of the raster's surface (mtl_rtw_eye_step:
 *   it passes translucent faces and models, stops at the world and the
 *   sky brush; its normal from the triangle's vertices). From it one
 *   reflection ray (mtl_rtw_reflect) about the flat normal tilted by the
 *   stock warp's phase (mtl_rtw_normal, gl1's table at gl1's index), from
 *   the point moved off the water (mtl_rtao_bias), against the frame's
 *   instance structure with MTL_RTW_MASK (all but the view weapon and the
 *   viewer's own model); every face it meets stops it but an alias model
 *   or an inline brush model (a door, a plat, a lift: mtl_rtw_brush) the
 *   picture does not show, which it passes (mtl_rtw_ss_next, FIX81 and
 *   FIX92: no hole in the model's outline, within the bound of
 *   MTL_RTW_LAYERS faces, see the pass-over block). Its colour is the
 *   lit pixel (the resolve's) where the screen shows the hit, the sky
 *   pixel in its direction for the sky brush or nothing met, else none
 *   (mtl_rtw_choose). Out: the reflection and the pixel's class
 *   (RGBA8Unorm), the translucent water's distance (R32Float) and the
 *   frame's counts;
 * - rm_fragment_rtw_blend, the reflection over the opaque water in a pass
 *   after the kernel (r_rt_water_reflect, by the blend: the target's
 *   alpha kept), and rm_fragment_rtw_show, r_rt_water_show's two views;
 * - rm_fragment_rtw_trans, the forward pass's translucent faces:
 *   rm_fragment_world_color's colour, with the reflection blended in
 *   (mtl_rtw_blend, the alpha kept) where the face is the water the
 *   kernel found at that pixel.
 *
 * =======================================================================
 */

#include <metal_stdlib>
#include <metal_raytracing>

using namespace metal;
using namespace metal::raytracing;

#include "common/mtl_shader_math.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_rtp_math.h"   /* FIX219: the G-buffer depth and normal tests (mtl_rtp_below1, mtl_rtp_above_half) */
#include "common/mtl_rtao_math.h"
#include "common/mtl_rts_math.h"
#include "common/mtl_rtw_math.h"
#include "common/mtl_refract_math.h"   /* TASK439: rm_fragment_rtw_trans_refract */
#include "common/mtl_rthit_math.h"   /* TASK442: rm_rthit_over, the colour where a ray meets a model */
#include "common/mtl_rtdir_math.h"   /* TASK459: the table of the models' new light, mtl_rtdir_mirror_relit */
#include "rm_rtmirror.h"             /* TASK459: rm_mirror_u */

/*
 * TASK442: the frame's table of its models and their skins, for the two
 * kernels of r_rt_water_hits 1. The render stage's pass
 * (rm_rtwater_rs.metal) has neither and passes a hidden model over.
 */
#ifdef RM_RTW_RS_TU
#define RM_RTW_HITS_P
#define RM_RTW_HITS_A
#else
#define RM_RTW_HITS_P , device const uint *hits, constant rm_rthit_skins &skins, device const uint *relit, constant rm_mirror_u &mir
#define RM_RTW_HITS_A , hits, skins, relit, mir
#endif

/*
 * TASK448: the reflection ray of those two kernels meets the player's own
 * body too (its mask bit, common/mtl_rtbody_math.h), which the table
 * colours as any model the picture does not show. The render stage's pass
 * has no table and sends the ray of before.
 */
#include "common/mtl_rtbody_math.h"

#ifdef RM_RTW_RS_TU
#define RM_RTW_WS_MASK MTL_RTW_MASK
#else
#define RM_RTW_WS_MASK mtl_rtbody_mirror_ray(MTL_RTW_MASK)
#endif

/* rm_rtwater.h's rm_rtw_view_t */
struct rm_rtw_view
{
	float4x4 inv;
	float4x4 mvp;
	float4 vp;
	float4 eye;
	float bias_k;
	float time;
	float amp;
	float reflect;
	uint show;
	int env;
	float scale;
	float lod_k;
	float flow;
	uint nlights;
	uint fullbright;
	uint sky;
	float4 warp;
	float4 trans;
	float4 sky_rows[3];
};

static_assert(sizeof(rm_rtw_view) == 288, "rm_rtw_view_t's 288 bytes");

/* TASK158: the frame's texture table (rmb_rtwater.m's argument buffer): the world's images, then the sky box's six */
struct rm_rtw_texs
{
	array<texture2d<float>, MTL_RTW_TEX_COUNT> t [[id(0)]];
};

/* rm_rtshadow.h's rm_rts_light_t: the origin and intensity, the colour */
struct rm_rtw_light
{
	float4 origin;
	float4 color;
};

static_assert(sizeof(rm_rtw_light) == 32, "rm_rts_light_t's 32 bytes");

constexpr sampler rm_rtw_smp(filter::linear, mip_filter::linear, address::repeat);
constexpr sampler rm_rtw_csmp(filter::linear, address::clamp_to_edge);

/*
 * the map's buffers (rmb_rt_bind_geometry): vertices, triangles of the
 * index buffer, the vertex stride in float4s, and the world's instance's
 * first word (its first triangle, ~0 with no world structure: FIX92,
 * mtl_rtw_brush)
 */
struct rm_rtw_geom
{
	uint nverts;
	uint ntris;
	uint stride4;
	uint world;
};

/* rm_gbuf.metal's rm_fs_varying (rm_vertex_fullscreen's output) */
struct rm_fs_varying
{
	float4 position [[position]];
	float2 uv;
};

/* rm_shaders.metal's rm_varying3d (rm_vertex_world's output), member for member */
struct rm_varying3d
{
	float4 position [[position]];
	float2 uv;
	float2 lmuv;
	float4 color;
	float4 pt;
	float4 lmrect [[flat]];
};

static mtl_rgba_t
rm_rtw_rgba(float4 v)
{
	mtl_rgba_t c;

	c.r = v.r;
	c.g = v.g;
	c.b = v.b;
	c.a = v.a;
	return c;
}

static mtl_rtw_v3_t
rm_rtw_v(float3 v)
{
	return mtl_rtw_v3(v.x, v.y, v.z);
}

static float3
rm_rtw_f3(mtl_rtw_v3_t v)
{
	return float3(v.x, v.y, v.z);
}

/* the world point at pixel coordinates pc (a centre is n + 0.5) and depth, as rm_rts_unproject (TASK55) */
static float3
rm_rtw_unproject(constant rm_rtw_view &v, float2 pc, float depth)
{
	const float cx = (pc.x - v.vp.x) / v.vp.z * 2.0f - 1.0f;
	const float cy = 1.0f - (pc.y - v.vp.y) / v.vp.w * 2.0f;
	const float4 h = v.inv * float4(cx, cy, depth * 2.0f - 1.0f, 1.0f);

	return h.xyz / h.w;
}

/* the class byte the kernel wrote in the reflection's alpha */
static uint
rm_rtw_cls(float a)
{
	return uint(rint(a * 255.0f));
}

/* the map's material of an instance's primitive: an alias model's MTL_RTW_MAT_ALIAS, a face outside the table the world's */
static uint
rm_rtw_mat(uint b, uint prim, device const uchar *tmat, uint ntris)
{
	if (b == 0xffffffffu)
	{
		return MTL_RTW_MAT_ALIAS;
	}

	return (b + prim < ntris) ? (uint)tmat[b + prim] : (uint)MTL_GB_MAT_WORLD;
}

/* the unit normal of the map's triangle tri in world space; 0 when it is outside the buffers or has no area */
static bool
rm_rtw_tri_normal(device const float4 *verts, device const uint *idx, constant rm_rtw_geom &g, uint tri,
		float4x3 o2w, thread float3 &n)
{
	uint i0, i1, i2;
	float3 c;
	float l;

	if ((tri >= g.ntris) || (g.stride4 == 0))
	{
		return false;
	}

	i0 = idx[3 * tri];
	i1 = idx[3 * tri + 1];
	i2 = idx[3 * tri + 2];

	if ((i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts))
	{
		return false;
	}

	c = cross(verts[i1 * g.stride4].xyz - verts[i0 * g.stride4].xyz, verts[i2 * g.stride4].xyz - verts[i0 * g.stride4].xyz);
	c = o2w * float4(c, 0.0f);
	l = length(c);

	if (!(l > 0.0f))
	{
		return false;
	}

	n = c / l;
	return true;
}

/*
 * TASK126 slice 5, r_rt_water_scale below 1 (option E): rm_rtwater_lo.metal
 * compiles this file again with RM_RTW_LO_TU, and the three kernels that
 * find a pixel's water and trace it become rm_rtw_compact_lo,
 * rm_rtw_trace_lo and rm_rtw_trace_ws_lo: the same code at the traced
 * size. There px is a traced pixel, written into the traced size's outputs
 * (bound where the stock kernels' are); its G-buffer sample is read at its
 * source pixel (RM_RTW_AT: mtl_rtup_src at the view's divisor, the block
 * at buffer 17), and so are the marks' nine; the picture, where a hit is
 * looked for and the lit target is read, stays the render size, in its
 * own pixels (RM_RTW_PIC, the G-buffer's size); the outputs' bounds are
 * the traced size's (RM_RTW_OUT). In this file's own unit each macro is
 * the stock kernels' own token, so their code is the parent's.
 */
#ifndef RM_RTW_LO_TU
#define RM_RTW_PIC(out, gb) out
#define RM_RTW_OUT(pic, out) pic
#define RM_RTW_AT(p) p
#else
#include "common/mtl_rtd_math.h"
#include "common/mtl_rtup_math.h"

/* rmb_rtwater.m's rmb_rtw_lo_t: the view's divisor (the view itself has no word to spare) */
struct rm_rtw_lo
{
	uint div;
	uint pad[3];
};

static_assert(sizeof(rm_rtw_lo) == 16, "rmb_rtw_lo_t's 16 bytes");

/* the render-size pixel traced pixel p takes its G-buffer sample from, of a w x h picture */
static uint2
rm_rtw_lo_src(uint2 p, uint div, uint w, uint h)
{
	return uint2(mtl_rtup_src(p.x, div, w), mtl_rtup_src(p.y, div, h));
}

#define RM_RTW_PIC(out, gb) gb
#define RM_RTW_OUT(pic, out) out
#define RM_RTW_AT(p) rm_rtw_lo_src(p, lo.div, w, h)
#endif

/* the frame's counts (rmb_rtwater.m's RMB_RTW_COUNTS) */
#define RM_RTW_C_OPAQUE 0
#define RM_RTW_C_TRANS 1
#define RM_RTW_C_EYE 2
#define RM_RTW_C_LIT 3
#define RM_RTW_C_SKY 4
#define RM_RTW_C_MISS 5
#define RM_RTW_C_WORLD 6    /* TASK158: a face shaded in world space */
#define RM_RTW_C_SKYBOX 7   /* the sky box's texel in world space */
#define RM_RTW_C_FALLBACK 8 /* TASK126 slice 5: the upsample's fallbacks (rm_rtw_up) */
#define RM_RTW_C_LISTED 9  /* the compaction's list: its length, then the trace's threadgroups (x, y, z) */
#define RM_RTW_C_ARGS 10

/*
 * TASK25: what a pixel's trace gives, and the three functions the compute
 * kernels and the render stage's fragments (rm_rtwater_rs.metal) both
 * call: rm_rtw_px_listed (the world-space path's list), rm_rtw_ss_px and
 * rm_rtw_ws_px (the two traces); rm_rtw_px_count adds the counts. Each is
 * always inline: a kernel then compiles to what it was with the code in
 * its own body (TASK262). In the lo unit and the render stage's they take
 * the view's divisor first (RM_RTW_LO_P, given by RM_RTW_LO_A).
 */
#define RM_RTW_SHARED static inline __attribute__((always_inline))

#ifdef RM_RTW_LO_TU
#define RM_RTW_LO_P constant rm_rtw_lo &lo,
#define RM_RTW_LO_A lo,
#else
#define RM_RTW_LO_P
#define RM_RTW_LO_A
#endif

struct rm_rtw_px
{
	float4 refl;        /* the reflection and the pixel's class, as the RGBA8Unorm output stores them */
	float wd;           /* translucent water's distance from the eye, else 0 */
	uint water, trans, eyes, from;
};

RM_RTW_SHARED rm_rtw_px
rm_rtw_px_out(float3 rc, float wd, uint water, uint trans, uint eyes, uint from)
{
	rm_rtw_px s;

	s.refl = float4(rc, float(mtl_rtw_class(water != 0, trans != 0, from)) / 255.0f);
	s.wd = trans ? wd : 0.0f;
	s.water = water;
	s.trans = trans;
	s.eyes = eyes;
	s.from = from;
	return s;
}

/*
 * The pixel's share of the frame's counts, one atomic per SIMD group and
 * count: ws for the world-space path's two more. live is false on a
 * fragment's helper lane, which counts nothing; first is true on the one
 * lane that adds the group's sums.
 */
RM_RTW_SHARED void
rm_rtw_px_count(thread const rm_rtw_px &s, bool ws, bool live, bool first, device atomic_uint *counts)
{
	const uint water = live ? s.water : 0u, trans = live ? s.trans : 0u;
	const uint c_op = simd_sum((water && !trans) ? 1u : 0u), c_tr = simd_sum(trans);
	const uint c_ey = simd_sum(live ? s.eyes : 0u), c_li = simd_sum((water && (s.from == MTL_RTW_LIT)) ? 1u : 0u);
	const uint c_sk = simd_sum((water && (s.from == MTL_RTW_SKY)) ? 1u : 0u);
	const uint c_mi = simd_sum((water && (s.from == MTL_RTW_MISS)) ? 1u : 0u);
	uint c_wo = 0, c_sb = 0;

	if (ws)
	{
		c_wo = simd_sum((water && (s.from == (MTL_RTW_LIT | MTL_RTW_WS))) ? 1u : 0u);
		c_sb = simd_sum((water && (s.from == (MTL_RTW_SKY | MTL_RTW_WS))) ? 1u : 0u);
	}

	if (first)
	{
		if (ws)
		{
			atomic_fetch_add_explicit(&counts[RM_RTW_C_WORLD], c_wo, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[RM_RTW_C_SKYBOX], c_sb, memory_order_relaxed);
		}

		atomic_fetch_add_explicit(&counts[RM_RTW_C_OPAQUE], c_op, memory_order_relaxed);
		atomic_fetch_add_explicit(&counts[RM_RTW_C_TRANS], c_tr, memory_order_relaxed);
		atomic_fetch_add_explicit(&counts[RM_RTW_C_EYE], c_ey, memory_order_relaxed);
		atomic_fetch_add_explicit(&counts[RM_RTW_C_LIT], c_li, memory_order_relaxed);
		atomic_fetch_add_explicit(&counts[RM_RTW_C_SKY], c_sk, memory_order_relaxed);
		atomic_fetch_add_explicit(&counts[RM_RTW_C_MISS], c_mi, memory_order_relaxed);
	}
}

/* 1 when the pixel is inside the view's viewport and the target */
static bool
rm_rtw_in_view(constant rm_rtw_view &v, uint2 px, uint w, uint h)
{
	const float2 pc = float2(px) + 0.5f;

	return (px.x < w) && (px.y < h) && (pc.x >= v.vp.x) && (pc.x < v.vp.x + v.vp.z) && (pc.y >= v.vp.y) &&
		(pc.y < v.vp.y + v.vp.w);
}

/*
 * TASK158, TASK162: the water's marks, the G-buffer raster's last draw
 * (rmb_rtw_mark). Every water triangle of the map (the world's and the
 * inline models', where gl1 draws them: R_DrawAlphaSurfaces uses the
 * world's matrix) with the view's matrix, depth-tested against the
 * raster's depth and not writing it: a fragment marks its pixel in the
 * normal attachment's alpha (mtl_rtw_mark_blend), where water lies in
 * front of the raster's surface. The compaction lists the marked pixels
 * and their neighbours; nothing else is traced.
 */
struct rm_rtw_cand_v
{
	float4 position [[position]];
};

/* the stock unit's alone: the lo unit (RM_RTW_LO_TU) holds only the kernels it adds and the three it compiles again */
#ifndef RM_RTW_LO_TU
vertex rm_rtw_cand_v
rm_vertex_rtw_cand(uint vid [[vertex_id]],
		device const uint *wtris [[buffer(0)]],
		device const uint *idx [[buffer(1)]],
		device const float4 *verts [[buffer(2)]],
		constant uint4 &g [[buffer(3)]],
		constant rm_rtw_view &v [[buffer(4)]])
{
	rm_rtw_cand_v out;
	const uint tri = vid / 3, corner = vid % 3;
	uint t, i;
	float4 p;

	/* outside the buffers: a point at w 0, which no triangle covers */
	out.position = float4(0.0f);

	if (tri >= g.w)
	{
		return out;
	}

	t = wtris[tri];

	if (t >= g.y)
	{
		return out;
	}

	i = idx[3 * t + corner];

	if (i >= g.x)
	{
		return out;
	}

	p = v.mvp * float4(verts[i * g.z].xyz, 1.0f);
	p.z = mtl_gl_clip_z(p.z, p.w);
	out.position = p;
	return out;
}

/* the mark's alpha into the normal attachment (colour 1); rmb_rtw_mark's pipeline writes that alpha alone, blended */
struct rm_rtw_mark_out
{
	float4 normal [[color(1)]];
};

fragment rm_rtw_mark_out
rm_fragment_rtw_mark(rm_rtw_cand_v in [[stage_in]])
{
	rm_rtw_mark_out out;

	(void)in;
	out.normal = float4(0.0f, 0.0f, 0.0f, MTL_RTW_MARK_A);
	return out;
}
#endif /* RM_RTW_LO_TU */

/*
 * TASK158: the compaction, over every pixel of the target: a pixel of the
 * view is listed (mtl_rtw_listed) where the raster drew opaque water or
 * the G-buffer's marks (TASK162, mtl_rtw_marked) hold it or a pixel next
 * to it. The list's length is counted once per SIMD group; the trace runs
 * on the list alone and writes every listed pixel of the reflection
 * target, so the compaction writes the others 0 (no water).
 */
RM_RTW_SHARED bool
rm_rtw_px_listed(RM_RTW_LO_P uint2 px, uint w, uint h, texture2d<uint, access::read> mat,
		texture2d<float, access::read> normal, constant rm_rtw_view &v)
{
	bool listed = false;

	if (rm_rtw_in_view(v, RM_RTW_AT(px), w, h) && (RM_RTW_AT(px).x < mat.get_width()) &&
		(RM_RTW_AT(px).y < mat.get_height()) && (w <= normal.get_width()) && (h <= normal.get_height()))
	{
		uint marks = 0;

		for (int dy = -1; dy <= 1; dy++)
		{
			for (int dx = -1; dx <= 1; dx++)
			{
				const int qx = int(RM_RTW_AT(px).x) + dx, qy = int(RM_RTW_AT(px).y) + dy;

				if ((qx >= 0) && (qy >= 0) && (qx < int(w)) && (qy < int(h)))
				{
					marks += mtl_rtw_marked(normal.read(uint2(qx, qy)).a) ? 1u : 0u;
				}
			}
		}

		listed = mtl_rtw_listed(mat.read(RM_RTW_AT(px)).r, marks);
	}

	return listed;
}

#ifndef RM_RTW_RS_TU
#ifndef RM_RTW_LO_TU
kernel void
rm_rtw_compact(
#else
kernel void
rm_rtw_compact_lo(constant rm_rtw_lo &lo [[buffer(17)]],
#endif
		texture2d<uint, access::read> mat [[texture(0)]],
		texture2d<float, access::write> refl [[texture(1)]],
		texture2d<float, access::read> normal [[texture(2)]],
		constant rm_rtw_view &v [[buffer(0)]],
		device uint *list [[buffer(1)]],
		device atomic_uint *counts [[buffer(2)]],
		constant uint &cap [[buffer(3)]],
		uint2 px [[thread_position_in_grid]])
{
	const uint w = RM_RTW_PIC(refl, mat).get_width(), h = RM_RTW_PIC(refl, mat).get_height();
	const bool listed = rm_rtw_px_listed(RM_RTW_LO_A px, w, h, mat, normal, v);
	uint base = 0, k, total;

	k = simd_prefix_exclusive_sum(listed ? 1u : 0u);
	total = simd_sum(listed ? 1u : 0u);

	if (simd_is_first() && (total > 0))
	{
		base = atomic_fetch_add_explicit(&counts[RM_RTW_C_LISTED], total, memory_order_relaxed);
	}

	base = simd_broadcast_first(base);

	if (listed && (base + k < cap))
	{
		list[base + k] = mtl_rtw_list_pack(px.x, px.y);
	}
	else if ((px.x < RM_RTW_OUT(w, refl.get_width())) && (px.y < RM_RTW_OUT(h, refl.get_height())))
	{
		/* not traced: no water, as the cleared target of TASK158's raster read */
		refl.write(float4(0.0f), px);
	}
}
#endif /* RM_RTW_RS_TU */

#ifndef RM_RTW_LO_TU
/* TASK158: the list's length held to its size, and the trace's threadgroups for an indirect dispatch */
kernel void
rm_rtw_args(device uint *counts [[buffer(0)]],
		constant uint &cap [[buffer(1)]],
		uint tid [[thread_position_in_grid]])
{
	if (tid == 0)
	{
		const uint n = min(counts[RM_RTW_C_LISTED], cap);

		counts[RM_RTW_C_LISTED] = n;
		counts[RM_RTW_C_ARGS] = mtl_rtw_groups(n);
		counts[RM_RTW_C_ARGS + 1] = 1;
		counts[RM_RTW_C_ARGS + 2] = 1;
	}
}
#endif /* RM_RTW_LO_TU */

/*
 * TASK158: the attributes of a map triangle at a hit: its texture and
 * lightmap coordinates by the hit's barycentrics. 0 when the triangle or
 * a vertex is outside the buffers.
 */
static bool
rm_rtw_tri_uv(device const float4 *verts, device const uint *idx, constant rm_rtw_geom &g, uint tri, float2 bc,
		thread float4 &uvlm)
{
	uint i0, i1, i2;
	float4 a0, a1, a2;

	if ((tri >= g.ntris) || (g.stride4 < 2))
	{
		return false;
	}

	i0 = idx[3 * tri];
	i1 = idx[3 * tri + 1];
	i2 = idx[3 * tri + 2];

	if ((i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts))
	{
		return false;
	}

	a0 = verts[i0 * g.stride4 + 1];
	a1 = verts[i1 * g.stride4 + 1];
	a2 = verts[i2 * g.stride4 + 1];
	uvlm = float4(mtl_rtw_bary(a0.x, a1.x, a2.x, bc.x, bc.y), mtl_rtw_bary(a0.y, a1.y, a2.y, bc.x, bc.y),
			mtl_rtw_bary(a0.z, a1.z, a2.z, bc.x, bc.y), mtl_rtw_bary(a0.w, a1.w, a2.w, bc.x, bc.y));
	return true;
}

/*
 * TASK158: a face shaded in world space, as the stock draw shades it
 * (mtl_rtw_face_color): its texel at the hit's texture coordinates (the
 * flowing scroll added) at the mip level of the path's footprint
 * (mtl_rtw_lod), its lightmap's sample at the lightmap coordinates in its
 * slice (white without one), raised by each dynamic light the lightmaps
 * left out (RT3 traced: gl1's add at the hit on the face's side the ray
 * came from, unshadowed, mtl_rts_light).
 */
static float3
rm_rtw_shade_face(constant rm_rtw_view &v, constant rm_rtw_texs &texs, texture2d_array<float> lm,
		constant rm_rtw_light *lights, uint sh, float4 uvlm, float path, float3 hp, float3 hn)
{
	const uint flags = mtl_rtw_shade_flags(sh), slice = mtl_rtw_shade_slice(sh);
	float2 uv = uvlm.xy;
	float4 a, l = float4(1.0f);
	mtl_rgba_t c;

	if (flags & MTL_RTW_SF_FLOW)
	{
		uv.x += v.flow;
	}

	a = texs.t[mtl_rtw_shade_tex(sh)].sample(rm_rtw_smp, uv, level(mtl_rtw_lod(path, v.lod_k)));

	if ((slice != MTL_RTW_SHADE_NOLM) && (slice < lm.get_array_size()))
	{
		l = lm.sample(rm_rtw_csmp, uvlm.zw, slice, level(0.0f));

		if ((v.nlights > 0) && !(flags & (MTL_RTW_SF_WARP | MTL_RTW_SF_TRANS)))
		{
			float3 t = float3(0.0f);
			mtl_rgba_t lr;

			for (uint i = 0; i < min(v.nlights, (uint)MTL_RTS_MAX_LIGHTS); i++)
			{
				const float add = mtl_rts_add(mtl_rts_reach(mtl_rts_v3(hp.x, hp.y, hp.z), mtl_rts_v3(hn.x, hn.y, hn.z),
						mtl_rts_v3(lights[i].origin.x, lights[i].origin.y, lights[i].origin.z), lights[i].origin.w));

				t += add * lights[i].color.rgb;
			}

			lr = mtl_rts_light(rm_rtw_rgba(l), t.r, t.g, t.b);
			l = float4(lr.r, lr.g, lr.b, lr.a);
		}
	}

	c = mtl_rtw_face_color(rm_rtw_rgba(a), rm_rtw_rgba(l), flags, v.env, v.scale, rm_rtw_rgba(v.warp),
			rm_rtw_rgba(v.trans), v.fullbright != 0);
	return float3(c.r, c.g, c.b);
}

/* TASK158: the sky box's texel in world direction d (the box turned back by the sky's rotation) */
static float3
rm_rtw_shade_sky(constant rm_rtw_view &v, constant rm_rtw_texs &texs, float3 d)
{
	const mtl_rtw_sky_t k = mtl_rtw_sky_st(mtl_rtw_sky_dir(rm_rtw_v(d), rm_rtw_v(v.sky_rows[0].xyz),
			rm_rtw_v(v.sky_rows[1].xyz), rm_rtw_v(v.sky_rows[2].xyz)));

	if (!k.ok)
	{
		return float3(0.0f);
	}

	return texs.t[MTL_RTW_TEX_SKY + uint(k.face)].sample(rm_rtw_csmp, float2(k.s, k.t), level(0.0f)).rgb;
}

/*
 * FIX81: rm_rtw_trace's choice for a reflection ray's hit past a hidden
 * model, made as the kernel makes it for the first hit: met 0 for none, b
 * the hit's instance's first map triangle, prim and dist its primitive and
 * distance along r3 from o. Out: kind (0 nothing met, 1 the sky brush, 2 a
 * face), q the pixel the screen shows it at; the choice, mtl_rtw_choose's.
 */
static uint
rm_rtw_ss_at(constant rm_rtw_view &v, depth2d<float, access::read> depth, texture2d<uint, access::read> mat,
		device const uchar *tmat, uint ntris, float3 o, float3 r3, bool met, uint b, uint prim, float dist,
		uint w, uint h, thread int &kind, thread uint2 &q)
{
	uint qm = MTL_GB_MAT_NONE;
	int on = 0;
	float off = -1.0f, hd = 0.0f;
	float4 c;

	kind = met ? ((rm_rtw_mat(b, prim, tmat, ntris) == MTL_GB_MAT_SKY) ? 1 : 2) : 0;
	c = (kind == 2) ? (v.mvp * float4(o + r3 * dist, 1.0f)) : (v.mvp * float4(r3, 0.0f));

	if (c.w > 0.0f)
	{
		const float2 nd = c.xy / c.w;
		const float2 qp = float2(v.vp.x + (nd.x * 0.5f + 0.5f) * v.vp.z, v.vp.y + (0.5f - nd.y * 0.5f) * v.vp.w);

		if ((qp.x >= v.vp.x) && (qp.x < v.vp.x + v.vp.z) && (qp.y >= v.vp.y) && (qp.y < v.vp.y + v.vp.w) &&
			(qp.x >= 0.0f) && (qp.y >= 0.0f) && (qp.x < float(w)) && (qp.y < float(h)))
		{
			q = uint2(qp);
			on = 1;
		}
	}

	if (on)
	{
		qm = mat.read(q).r;

		if (kind == 2)
		{
			const float qd = depth.read(q);

			hd = distance(o + r3 * dist, v.eye.xyz);

			if (mtl_rtp_below1(qd))
			{
				off = fabs(distance(rm_rtw_unproject(v, float2(q) + 0.5f, qd), v.eye.xyz) - hd);
			}
		}
	}

	return mtl_rtw_choose(kind, on, qm, off, hd);
}

/*
 * r_rt_water_hits 0: TASK58's kernel (its frames and its cost are
 * TASK58's but where a ray met a hidden model): every pixel of the
 * target, a hit's colour the picture's where the screen shows it, else
 * none (mtl_rtw_choose); an alias model the picture does not show passed
 * over as at 1 (mtl_rtw_ss_next, FIX81), and an inline brush model it does
 * not show too (FIX92; at 1 that is shaded). r_rt_water_hits 1 is
 * rm_rtw_trace_ws below.
 */
RM_RTW_SHARED rm_rtw_px
rm_rtw_ss_px(RM_RTW_LO_P uint2 px, bool inside, uint w, uint h,
		depth2d<float, access::read> depth, texture2d<float, access::read> normal, texture2d<uint, access::read> mat,
		texture2d<float, access::read> lit, constant rm_rtw_view &v, constant float *turb,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, constant uint &ntris,
		device const float4 *verts, device const uint *idx, constant rm_rtw_geom &g)
{
	const float2 pc = float2(RM_RTW_AT(px)) + 0.5f;
	const bool in_view = inside && (pc.x >= v.vp.x) && (pc.x < v.vp.x + v.vp.z) && (pc.y >= v.vp.y) &&
		(pc.y < v.vp.y + v.vp.w);
	uint m = MTL_GB_MAT_NONE, water = 0, trans = 0, eyes = 0, from = MTL_RTW_MISS;
	float3 p = float3(0.0f), n = float3(0.0f), rc = float3(0.0f);
	float wd = 0.0f;

	if (in_view)
	{
		const float d = depth.read(RM_RTW_AT(px));

		m = mat.read(RM_RTW_AT(px)).r;

		if (mtl_rtw_is_water(m))
		{
			const float4 nn = normal.read(RM_RTW_AT(px));

			if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
			{
				n = normalize(nn.xyz * 2.0f - 1.0f);
				p = rm_rtw_unproject(v, pc, d);
				water = 1;
			}
		}
		else
		{
			/* translucent water in front of the raster's surface: a ray from the eye through the pixel */
			const bool surf = mtl_rtp_below1(d) && (m != MTL_GB_MAT_NONE) && (m != MTL_GB_MAT_SKY);
			const float3 dv = rm_rtw_unproject(v, pc, surf ? d : 0.5f) - v.eye.xyz;
			const float dl = length(dv);
			const float lim = mtl_rtw_eye_max(surf ? dl : 0.0f);

			if ((dl > 0.0f) && (lim > 0.0f))
			{
				const float3 dir = dv / dl;
				intersector<triangle_data, instancing, world_space_data> isect;
				ray r(v.eye.xyz, dir, 0.0f, lim);

				isect.assume_geometry_type(geometry_type::triangle);
				eyes = 1;

				for (int layer = 0; layer < MTL_RTW_LAYERS; layer++)
				{
					intersection_result<triangle_data, instancing, world_space_data> hit = isect.intersect(r, ias, MTL_RTW_MASK);
					uint b;
					int step;

					if (hit.type == intersection_type::none)
					{
						break;
					}

					b = inst[2 * hit.instance_id];
					step = mtl_rtw_eye_step(rm_rtw_mat(b, hit.primitive_id, tmat, ntris));

					if (step == MTL_RTW_EYE_STOP)
					{
						break;
					}

					if (step == MTL_RTW_EYE_WATER)
					{
						float3 tn;

						if (rm_rtw_tri_normal(verts, idx, g, b + hit.primitive_id, hit.object_to_world_transform, tn))
						{
							n = tn;
							p = v.eye.xyz + dir * hit.distance;
							wd = hit.distance;
							water = 1;
							trans = 1;
						}

						break;
					}

					r.min_distance = hit.distance + 0.01f;

					if (!(r.min_distance < r.max_distance))
					{
						break;
					}
				}
			}
		}
	}

	if (water)
	{
		const float3 dv = p - v.eye.xyz;
		const float dist = length(dv);

		if (dist > 0.0f)
		{
			const float3 dir = dv / dist;
			intersector<triangle_data, instancing> isect;
			intersection_result<triangle_data, instancing> hit;
			mtl_rtw_v3_t nf, rd;
			mtl_rtw_axes_t ax;
			float3 o, r3;
			float4 c;
			uint qm = MTL_GB_MAT_NONE;
			int kind = 0, on = 0;
			float off = -1.0f, hd = 0.0f;
			uint2 q = uint2(0);

			/* the flat normal facing the eye, tilted by the stock warp's phase at the point (s and t swapped, as gl1's) */
			if (dot(n, dir) > 0.0f)
			{
				n = -n;
			}

			nf = rm_rtw_v(n);
			ax = mtl_rtw_axes(nf);
			rd = mtl_rtw_reflect(rm_rtw_v(dir), mtl_rtw_normal(nf, ax,
					turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.t)), v.time)],
					turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.s)), v.time)], v.amp), nf);
			r3 = rm_rtw_f3(rd);
			o = p + n * mtl_rtao_bias(dist, v.bias_k);

			/* the first hit: every face stops it, the water and translucent faces too (design section 1); past an alias model the picture does not show it goes on, see FIX81 below */
			isect.assume_geometry_type(geometry_type::triangle);
			hit = isect.intersect(ray(o, r3, 0.0f, MTL_RTW_FAR), ias, MTL_RTW_MASK);

			if (hit.type != intersection_type::none)
			{
				kind = (rm_rtw_mat(inst[2 * hit.instance_id], hit.primitive_id, tmat, ntris) == MTL_GB_MAT_SKY) ? 1 : 2;
			}

			/* where the screen shows it: the hit, or for the sky the direction from the eye (the box is around it) */
			c = (kind == 2) ? (v.mvp * float4(o + r3 * hit.distance, 1.0f)) : (v.mvp * float4(r3, 0.0f));

			if (c.w > 0.0f)
			{
				const float2 nd = c.xy / c.w;
				const float2 qp = float2(v.vp.x + (nd.x * 0.5f + 0.5f) * v.vp.z, v.vp.y + (0.5f - nd.y * 0.5f) * v.vp.w);

				if ((qp.x >= v.vp.x) && (qp.x < v.vp.x + v.vp.z) && (qp.y >= v.vp.y) && (qp.y < v.vp.y + v.vp.w) &&
					(qp.x >= 0.0f) && (qp.y >= 0.0f) && (qp.x < float(w)) && (qp.y < float(h)))
				{
					q = uint2(qp);
					on = 1;
				}
			}

			if (on)
			{
				qm = mat.read(q).r;

				if (kind == 2)
				{
					const float qd = depth.read(q);

					hd = distance(o + r3 * hit.distance, v.eye.xyz);

					if (mtl_rtp_below1(qd))
					{
						off = fabs(distance(rm_rtw_unproject(v, float2(q) + 0.5f, qd), v.eye.xyz) - hd);
					}
				}
			}

			from = mtl_rtw_choose(kind, on, qm, off, hd);

			/*
			 * FIX81: but an alias model the picture does not show (off the
			 * screen or hidden) does not stop it: the ray goes on past it
			 * (mtl_rtw_ss_next, r_rt_water_hits 1's rule), after
			 * MTL_RTW_LAYERS model faces with the map's instances alone
			 * (MTL_RTW_MASK_MAP), so it ends where it would end without the
			 * models and a hidden model does not leave its outline as a hole
			 * in the reflection. The bound: past MTL_RTW_LAYERS (four) hidden
			 * model faces the ray is traced against the map alone, so a model
			 * the picture shows behind them is passed too and the reflection
			 * there shows what lies behind it (at 0, no reflection); one
			 * hidden player with its weapon is already four faces (the rays
			 * cull none). It keeps the cost at five casts per water pixel at
			 * most. It works per face: a face of a model the view does not
			 * show at that pixel is passed, so a shown model's unseen far
			 * side is passed too. The first hit's choice above is TASK58's
			 * code as it was, and this block runs only past a hidden model,
			 * so every other ray is cast once and gives TASK58's colour bit
			 * for bit (the compiler's arithmetic included).
			 *
			 * FIX92: an inline brush model (a door, a plat, a lift) the
			 * picture does not show is passed the same way: its instance's
			 * first word is neither an alias model's (~0) nor the world's
			 * (g.world, mtl_rtw_brush), and its faces count towards the same
			 * MTL_RTW_LAYERS. The last cast's mask, the map's, still holds
			 * the brush models, so past the bound one is met. A world face
			 * the picture does not show still stops the ray with none.
			 */
			{
				uint b = (hit.type != intersection_type::none) ? inst[2 * hit.instance_id] : 0u;
				uint qmask = MTL_RTW_MASK;
				int map = 0;
				int step = mtl_rtw_ss_next(kind, b == 0xffffffffu, mtl_rtw_brush(b, g.world), from, 0, map);

				for (int layer = 1; step != MTL_RTW_NEXT_STOP; layer++)
				{
					if (step == MTL_RTW_NEXT_MAP)
					{
						qmask = MTL_RTW_MASK_MAP;
						map = 1;
					}

					hit = isect.intersect(ray(o, r3, hit.distance + 0.01f, MTL_RTW_FAR), ias, qmask);
					b = (hit.type != intersection_type::none) ? inst[2 * hit.instance_id] : 0u;
					from = rm_rtw_ss_at(v, depth, mat, tmat, ntris, o, r3, hit.type != intersection_type::none, b,
						hit.primitive_id, hit.distance, w, h, kind, q);
					step = mtl_rtw_ss_next(kind, b == 0xffffffffu, mtl_rtw_brush(b, g.world), from, layer, map);
				}
			}

			if (from != MTL_RTW_MISS)
			{
				rc = lit.read(q).rgb;
			}
		}
	}

	return rm_rtw_px_out(rc, wd, water, trans, eyes, from);
}

#ifndef RM_RTW_RS_TU
#ifndef RM_RTW_LO_TU
kernel void
rm_rtw_trace(
#else
kernel void
rm_rtw_trace_lo(constant rm_rtw_lo &lo [[buffer(17)]],
#endif
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lit [[texture(3)]],
		texture2d<float, access::write> refl [[texture(4)]],
		texture2d<float, access::write> wdist [[texture(5)]],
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
		uint2 px [[thread_position_in_grid]])
{
	const uint w = RM_RTW_PIC(refl, depth).get_width(), h = RM_RTW_PIC(refl, depth).get_height();
	const bool inside = (px.x < RM_RTW_OUT(w, refl.get_width())) && (px.y < RM_RTW_OUT(h, refl.get_height()));
	const rm_rtw_px s = rm_rtw_ss_px(RM_RTW_LO_A px, inside, w, h, depth, normal, mat, lit, v, turb, ias, inst, tmat,
			ntris, verts, idx, g);

	if (inside)
	{
		refl.write(s.refl, px);
		wdist.write(float4(s.wd, 0.0f, 0.0f, 0.0f), px);
	}

	rm_rtw_px_count(s, false, true, simd_is_first(), counts);
}
#endif /* RM_RTW_RS_TU */

#ifndef RM_RTW_RS_TU
/*
 * TASK459 (r_rt_mirror_models): what the colour of a model that the picture
 * does not show is times, so that it stands in the light of the room and
 * not in the stock light of its row: the direct light that the trace of the
 * direct light found on the model's sides this frame (rm_rtdir_relight's
 * table), for a face that looks back along the ray (n), and the room's
 * share of the stock light for what the room returns
 * (mtl_rtdir_mirror_room). 1 where there is no such light: the setting off, no
 * table of this frame, a model with a light of its own.
 */
static float3
rm_rtw_relit(device const uint *hits, device const uint *relit, constant rm_mirror_u &mir, uint inst, uint prim, float2 bc,
		float3 n)
{
	if ((mir.models == 0u) || (mir.relit == 0u))
	{
		return float3(1.0f);
	}

	const uint at = mtl_relit_at(relit[0], relit[1], mir.frame, inst);
	const mtl_rthit_at_t row = mtl_rthit_at(hits, inst, prim, bc.x, bc.y);

	if ((at == 0u) || !row.known || (mtl_rtdir_glass_lit(row.r, row.g, row.b) == 0) ||
		!(as_type<float>(relit[at + MTL_RELIT_DONE]) > 0.5f))
	{
		return float3(1.0f);
	}

	float3 l = float3(mtl_rtdir_mirror_room(row.r, row.g, row.b));

	for (uint a = 0; a < MTL_RELIT_SIDES; a++)
	{
		l += mtl_relit_side(a, n.x, n.y, n.z) * float3(as_type<float>(relit[at + MTL_RELIT_LIGHT + 3u * a]),
				as_type<float>(relit[at + MTL_RELIT_LIGHT + 3u * a + 1u]), as_type<float>(relit[at + MTL_RELIT_LIGHT + 3u * a + 2u]));
	}

	const float top = max(l.r, max(l.g, l.b));

	return float3(mtl_rtdir_mirror_relit(row.r, l.r, top), mtl_rtdir_mirror_relit(row.g, l.g, top),
			mtl_rtdir_mirror_relit(row.b, l.b, top));
}

/*
 * TASK459 (r_burst): the fire of the view's bursts in moving water, at the
 * place p of the water whose flat normal is nf, seen along dir; o is where
 * the mirror's rays leave and end how far the room's went. The words are
 * mtl_rtw_fine's (common/mtl_rtw_math.h): MTL_RTW_FIRE_RAYS directions
 * about the warp's and the finer ripple's tilt, spread along the line in
 * which the eye looks over the water, each as bright as its ripple's angle
 * makes it. rgb is what the bursts add and a what they hide, as
 * rm_mirror_fire gives them. No ray is traced.
 */
static float4
rm_rtw_fire(constant rm_mirror_u &mir, constant rm_rtw_view &v, constant float *turb, float3 p, float3 o, float3 dir,
		mtl_rtw_v3_t nf, mtl_rtw_axes_t ax, float end, float grain)
{
	const float3 n = rm_rtw_f3(nf);
	const float ss = dot(p, rm_rtw_f3(ax.s)), tt = dot(p, rm_rtw_f3(ax.t));
	const float ps = turb[mtl_rtw_warp_index(tt, v.time)], pt = turb[mtl_rtw_warp_index(ss, v.time)];
	const mtl_rtw_slope_t fine = mtl_rtw_fine(ss, tt, v.time);
	const mtl_rtw_v3_t u = mtl_rtw_unit(rm_rtw_v(dir - n * dot(dir, n)));
	float4 all = float4(0.0f);

	for (int k = 0; k < MTL_RTW_FIRE_RAYS; k++)
	{
		const float x = mtl_rtw_fire_tilt(k, MTL_RTW_FIRE_RAYS, grain);
		const mtl_rtw_v3_t np = mtl_rtw_fire_normal(nf, ax, ps, pt, fine.s, fine.t, u, x, v.amp, MTL_RTW_FIRE_FINE, MTL_RTW_FIRE_SPREAD);
		const float4 f = rm_mirror_fire(mir, o, rm_rtw_f3(mtl_rtw_reflect(rm_rtw_v(dir), np, nf)), end,
				fract(grain + 0.61803399f * float(k)), MTL_RTW_FIRE_STEPS);

		/* no brighter than the picture can show the fire, in its own colour, then as bright as the ripple's angle makes it */
		all += float4(f.rgb * (mtl_rtw_fire_share(-dot(dir, rm_rtw_f3(np))) / max(1.0f, max(f.r, max(f.g, f.b)))), f.a) *
			(mtl_rtw_fire_soft(x) / float(MTL_RTW_FIRE_RAYS));
	}

	all.a = min(all.a, 1.0f);
	return all;
}
#endif

/*
 * r_rt_water_hits 1 (TASK158): TASK58's kernel on the compaction's list,
 * one pixel a thread, with world-space shading of a hit the picture does
 * not show (mtl_rtw_choose_ws): an alias model it does not show passed
 * over (mtl_rtw_ws_next), a hidden brush model shaded.
 */
RM_RTW_SHARED rm_rtw_px
rm_rtw_ws_px(RM_RTW_LO_P uint2 px, bool inside, uint w, uint h,
		depth2d<float, access::read> depth, texture2d<float, access::read> normal, texture2d<uint, access::read> mat,
		texture2d<float, access::read> lit, texture2d_array<float> lm, constant rm_rtw_view &v, constant float *turb,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, constant uint &ntris,
		device const float4 *verts, device const uint *idx, constant rm_rtw_geom &g,
		constant rm_rtw_texs &texs, constant rm_rtw_light *lights, device const uint *shade, constant uint &nshade
		RM_RTW_HITS_P)
{
	const float2 pc = float2(RM_RTW_AT(px)) + 0.5f;
	const bool in_view = inside && (pc.x >= v.vp.x) && (pc.x < v.vp.x + v.vp.z) && (pc.y >= v.vp.y) &&
		(pc.y < v.vp.y + v.vp.w);
	uint m = MTL_GB_MAT_NONE, water = 0, trans = 0, eyes = 0, from = MTL_RTW_MISS;
	uint glass = 0;   /* TASK462 (r_rt_windows): the pixel's water is a window's glass */
	float3 p = float3(0.0f), n = float3(0.0f), rc = float3(0.0f);
	float wd = 0.0f;

	if (in_view)
	{
		const float d = depth.read(RM_RTW_AT(px));

		m = mat.read(RM_RTW_AT(px)).r;

		if (mtl_rtw_is_water(m))
		{
			const float4 nn = normal.read(RM_RTW_AT(px));

			if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
			{
				n = normalize(nn.xyz * 2.0f - 1.0f);
				p = rm_rtw_unproject(v, pc, d);
				water = 1;
			}
		}
		else
		{
			/* translucent water in front of the raster's surface: a ray from the eye through the pixel */
			const bool surf = mtl_rtp_below1(d) && (m != MTL_GB_MAT_NONE) && (m != MTL_GB_MAT_SKY);
			const float3 dv = rm_rtw_unproject(v, pc, surf ? d : 0.5f) - v.eye.xyz;
			const float dl = length(dv);
			const float lim = mtl_rtw_eye_max(surf ? dl : 0.0f);

			if ((dl > 0.0f) && (lim > 0.0f))
			{
				const float3 dir = dv / dl;
				intersector<triangle_data, instancing, world_space_data> isect;
				ray r(v.eye.xyz, dir, 0.0f, lim);

				isect.assume_geometry_type(geometry_type::triangle);
				eyes = 1;

				for (int layer = 0; layer < MTL_RTW_LAYERS; layer++)
				{
					intersection_result<triangle_data, instancing, world_space_data> hit = isect.intersect(r, ias, MTL_RTW_MASK);
					uint b;
					int step;

					if (hit.type == intersection_type::none)
					{
						break;
					}

					b = inst[2 * hit.instance_id];
					/* TASK462: with the face's shading record, which says a window's glass while r_rt_windows is on */
					step = mtl_rtw_eye_step_at(rm_rtw_mat(b, hit.primitive_id, tmat, ntris),
							((b != 0xffffffffu) && (b + hit.primitive_id < nshade)) ? mtl_rtw_shade_flags(shade[b + hit.primitive_id]) : 0u);

					if (step == MTL_RTW_EYE_STOP)
					{
						break;
					}

					if ((step == MTL_RTW_EYE_WATER) || (step == MTL_RTW_EYE_GLASS))
					{
						float3 tn;

						if (rm_rtw_tri_normal(verts, idx, g, b + hit.primitive_id, hit.object_to_world_transform, tn))
						{
							n = tn;
							p = v.eye.xyz + dir * hit.distance;
							wd = hit.distance;
							water = 1;
							trans = 1;
							glass = (step == MTL_RTW_EYE_GLASS) ? 1u : 0u;
						}

						break;
					}

					r.min_distance = hit.distance + 0.01f;

					if (!(r.min_distance < r.max_distance))
					{
						break;
					}
				}
			}
		}
	}

	if (water)
	{
		const float3 dv = p - v.eye.xyz;
		const float dist = length(dv);

		if (dist > 0.0f)
		{
			const float3 dir = dv / dist;
			intersector<triangle_data, instancing, world_space_data> isect;
			intersection_result<triangle_data, instancing, world_space_data> hit;
			mtl_rtw_v3_t nf, rd;
			uint sh = 0, tri = 0;
			int face_ok = 0;
			float4 uvlm = float4(0.0f);
			mtl_rtw_axes_t ax;
			float3 o, r3;
			float4 c;
			uint qm = MTL_GB_MAT_NONE;
			int kind = 0, on = 0;
			float off = -1.0f, hd = 0.0f;
			uint2 q = uint2(0);

			/* the flat normal facing the eye, tilted by the stock warp's phase at the point (s and t swapped, as gl1's) */
			if (dot(n, dir) > 0.0f)
			{
				n = -n;
			}

			nf = rm_rtw_v(n);
			ax = mtl_rtw_axes(nf);
			rd = mtl_rtw_reflect(rm_rtw_v(dir), mtl_rtw_normal(nf, ax,
					turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.t)), v.time)],
					turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.s)), v.time)], glass ? 0.0f : v.amp), nf);   /* TASK462: a pane is still */
			r3 = rm_rtw_f3(rd);
			o = p + n * mtl_rtao_bias(dist, v.bias_k);

			/* the first hit: every face stops it, the water and translucent faces too (design section 1); past an alias model the picture does not show it goes on, see TASK158 below */
			isect.assume_geometry_type(geometry_type::triangle);
#ifndef RM_RTW_RS_TU
			/*
			 * TASK459 (r_rt_mirror_models): a figure in moving water. First the ray with a part of the ripple's
			 * tilt (mtl_rtw_figure): where a model is the first thing it meets, the pixel mirrors along it, so
			 * the figure keeps its outline. Else the ray with the whole tilt, which meets the map alone: the
			 * room ripples as it did, and no shard of a model stands beside the figure. One ray more for a
			 * pixel of water that shows no model; none with the setting off or in still water.
			 */
			bool room = false;

			if (!glass && (mir.models != 0u) && (v.amp > 0.0f))
			{
				const mtl_rtw_v3_t part = mtl_rtw_reflect(rm_rtw_v(dir), mtl_rtw_normal(nf, ax,
						turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.t)), v.time)],
						turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.s)), v.time)], mtl_rtw_figure(v.amp)), nf);

				hit = isect.intersect(ray(o, rm_rtw_f3(part), 0.0f, MTL_RTW_FAR), ias, RM_RTW_WS_MASK);

				if ((hit.type != intersection_type::none) && (inst[2 * hit.instance_id] == 0xffffffffu))
				{
					rd = part;
					r3 = rm_rtw_f3(rd);
				}
				else
				{
					room = true;
					hit = isect.intersect(ray(o, r3, 0.0f, MTL_RTW_FAR), ias, MTL_RTW_MASK_MAP);
				}
			}
			else
#endif
			hit = isect.intersect(ray(o, r3, 0.0f, MTL_RTW_FAR), ias, RM_RTW_WS_MASK);

			/*
			 * TASK158: what is passed over is exactly this: an alias model the
			 * picture does not show (off the screen or hidden). The ray goes on
			 * past it (mtl_rtw_ws_next), after MTL_RTW_LAYERS model faces with
			 * the map's instances alone (MTL_RTW_MASK_MAP), so it ends where it
			 * would end without the models, however many it crosses (but see
			 * the bound in mtl_rtw_ws_next: past MTL_RTW_LAYERS hidden faces a
			 * model the picture shows is passed too). A model is
			 * shaded only as the picture shows it, so a hidden one neither
			 * reflects nor leaves a hole in the world-space reflection behind
			 * it. A hidden brush model (a door, a plat) is not passed over: it
			 * is a map face and is shaded in world space where it stands.
			 */
			uint qmask = RM_RTW_WS_MASK;
			int map = 0;

#ifndef RM_RTW_RS_TU
			if (room)
			{
				qmask = MTL_RTW_MASK_MAP;   /* TASK459: the room's ray stays with the map */
				map = 1;
			}
#endif
			float4 acc = float4(0.0f, 0.0f, 0.0f, 1.0f);   /* TASK442: the models on the way, and what still gets through */
#ifndef RM_RTW_RS_TU
			float stop = MTL_RTW_FAR;   /* TASK459: how far the ray goes to the first model it met */
#endif

			for (int layer = 0; ; layer++)
			{
				int step;
				uint b = 0xffffffffu;

				kind = on = face_ok = 0;
				qm = MTL_GB_MAT_NONE;
				off = -1.0f;
				hd = 0.0f;

				if (hit.type != intersection_type::none)
				{
					b = inst[2 * hit.instance_id];
					kind = (rm_rtw_mat(b, hit.primitive_id, tmat, ntris) == MTL_GB_MAT_SKY) ? 1 : 2;

					/* a map triangle with a shading record and a texture can be shaded in world space */
					if ((kind == 2) && (b != 0xffffffffu) && (b + hit.primitive_id < nshade))
					{
						tri = b + hit.primitive_id;
						sh = shade[tri];
						face_ok = mtl_rtw_shade_ok(sh) &&
							rm_rtw_tri_uv(verts, idx, g, tri, hit.triangle_barycentric_coord, uvlm);
					}
				}

				/* where the screen shows it: the hit, or for the sky the direction from the eye (the box is around it) */
				c = (kind == 2) ? (v.mvp * float4(o + r3 * hit.distance, 1.0f)) : (v.mvp * float4(r3, 0.0f));

				if (c.w > 0.0f)
				{
					const float2 nd = c.xy / c.w;
					const float2 qp = float2(v.vp.x + (nd.x * 0.5f + 0.5f) * v.vp.z, v.vp.y + (0.5f - nd.y * 0.5f) * v.vp.w);

					if ((qp.x >= v.vp.x) && (qp.x < v.vp.x + v.vp.z) && (qp.y >= v.vp.y) && (qp.y < v.vp.y + v.vp.w) &&
						(qp.x >= 0.0f) && (qp.y >= 0.0f) && (qp.x < float(w)) && (qp.y < float(h)))
					{
						q = uint2(qp);
						on = 1;
					}
				}

				if (on)
				{
					qm = mat.read(q).r;

					if (kind == 2)
					{
						const float qd = depth.read(q);

						hd = distance(o + r3 * hit.distance, v.eye.xyz);

						if (mtl_rtp_below1(qd))
						{
							off = fabs(distance(rm_rtw_unproject(v, float2(q) + 0.5f, qd), v.eye.xyz) - hd);
						}
					}
				}

				/* the picture where it shows the hit (cheaper and exact), else world space */
				from = mtl_rtw_choose_ws(kind, on, qm, off, hd, face_ok, v.sky != 0);

#ifndef RM_RTW_RS_TU
				/*
				 * TASK442: a model the picture does not show is what the frame's table says of it, where it
				 * stands; the ray ends at a solid one and goes on behind a see-through one, as below. One the
				 * table knows nothing of (r_rt_mirror_models 0: no rows) is passed over as ever.
				 */
				const float4 was = acc;

				if ((from == MTL_RTW_MISS) && (kind == 2) && (b == 0xffffffffu) &&
					rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, hit.triangle_barycentric_coord,
						(dist + hit.distance) * v.lod_k, acc))
				{
					/* TASK459: in the light of the room, not in the stock light of its row */
					acc.rgb = was.rgb + (acc.rgb - was.rgb) * rm_rtw_relit(hits, relit, mir, hit.instance_id, hit.primitive_id,
							hit.triangle_barycentric_coord, -r3);
					stop = min(stop, hit.distance);

					if (rm_rthit_done(acc))
					{
						break;
					}
				}
#endif

				step = mtl_rtw_ws_next(kind, b == 0xffffffffu, from, layer, map);

				if (step == MTL_RTW_NEXT_STOP)
				{
					break;
				}

				if (step == MTL_RTW_NEXT_MAP)
				{
					qmask = MTL_RTW_MASK_MAP;
					map = 1;
				}

				hit = isect.intersect(ray(o, r3, hit.distance + 0.01f, MTL_RTW_FAR), ias, qmask);
			}

			if ((from == MTL_RTW_LIT) || (from == MTL_RTW_SKY))
			{
				rc = lit.read(q).rgb;
			}
			else if (from == (MTL_RTW_LIT | MTL_RTW_WS))
			{
				const float3 hp = o + r3 * hit.distance;
				float3 hn = float3(0.0f);

				/* the face's normal on the side the ray came from, for the dynamic lights */
				if ((v.nlights > 0) && rm_rtw_tri_normal(verts, idx, g, tri, hit.object_to_world_transform, hn) &&
					(dot(hn, r3) > 0.0f))
				{
					hn = -hn;
				}

				rc = rm_rtw_shade_face(v, texs, lm, lights, sh, uvlm, dist + hit.distance, hp, hn);
			}
			else if (from == (MTL_RTW_SKY | MTL_RTW_WS))
			{
				rc = rm_rtw_shade_sky(v, texs, r3);
			}

			/* TASK442: the models the ray met, over what it found behind them */
			if (acc.a < 1.0f)
			{
				rc = acc.rgb + acc.a * rc;
				from = (from == MTL_RTW_MISS) ? (MTL_RTW_LIT | MTL_RTW_WS) : from;
			}

#ifndef RM_RTW_RS_TU
			/*
			 * TASK459 (r_burst): the fire of the view's bursts on the ray's way to the first model or to where the ray
			 * ended, over what it found. The picture that the ray reads has no fire in it (the fire is drawn after
			 * the water has read it), so a burst is in the water once.
			 */
			if (mir.n != 0u)
			{
				const float end = min(stop, (hit.type != intersection_type::none) ? hit.distance : MTL_RTW_FAR);
				const float grain = rm_mirror_grain(float2(RM_RTW_AT(px)));
				float4 f;

				if (!glass && (v.amp > 0.0f))
				{
					/* the second round: in moving water streaks and patches of the fire, never its picture */
					f = rm_rtw_fire(mir, v, turb, p, o, dir, nf, ax, end, grain);
				}
				else
				{
					/* a still pool is a clean mirror: the room's own ray, and the fire as bright as the angle makes it */
					f = rm_mirror_fire(mir, o, r3, end, grain, MTL_BURST_MIRROR_STEPS);
					f.rgb *= mtl_rtw_fire_share(-dot(dir, n)) / max(1.0f, max(f.r, max(f.g, f.b)));
				}

				if (f.a > 0.0f)
				{
					rc = f.rgb + rc * (1.0f - f.a);
					from = (from == MTL_RTW_MISS) ? (MTL_RTW_LIT | MTL_RTW_WS) : from;
				}
			}
#endif
		}
	}

#ifndef RM_RTW_RS_TU
	/*
	 * TASK459: in a frame with a burst in it every reflection is stored at a part of itself and says so in its class
	 * (mtl_rtw_stored), so that the fire in the water can be brighter than the 1 that the 8 bits hold.
	 */
	if ((mir.n != 0u) && water)
	{
		rm_rtw_px s = rm_rtw_px_out(rc, wd, water, trans, eyes, from);

		s.refl = float4(rc * mtl_rtw_store(max(rc.r, max(rc.g, rc.b))),
				float(mtl_rtw_class(1, trans != 0, from | MTL_RTW_CLASS_FIRE | (glass ? MTL_RTW_CLASS_GLASS : 0u))) / 255.0f);
		return s;
	}
#endif

	/* TASK462: the class says a window's glass, for the shader that draws the face (rm_rtw_pane) */
	if (glass)
	{
		rm_rtw_px s = rm_rtw_px_out(rc, wd, water, trans, eyes, from);

		s.refl.a = float(mtl_rtw_class(1, 1, from | MTL_RTW_CLASS_GLASS)) / 255.0f;
		return s;
	}

	return rm_rtw_px_out(rc, wd, water, trans, eyes, from);
}

#ifndef RM_RTW_RS_TU
#ifndef RM_RTW_LO_TU
kernel void
rm_rtw_trace_ws(
#else
kernel void
rm_rtw_trace_ws_lo(constant rm_rtw_lo &lo [[buffer(17)]],
#endif
		depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::read> lit [[texture(3)]],
		texture2d<float, access::write> refl [[texture(4)]],
		texture2d<float, access::write> wdist [[texture(5)]],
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
		device const uint *list [[buffer(16)]],
		device const uint *hits [[buffer(18)]],           /* TASK442: the frame's table of its models (rmb_rt_bind_hits) */
		constant rm_rthit_skins &skins [[buffer(19)]],    /* and their skins */
		device const uint *relit [[buffer(20)]],          /* TASK459: the new light of each model (rmb_rtdir_relit_bind) */
		constant rm_mirror_u &mir [[buffer(21)]],         /* and what else the mirror is told */
		uint tid [[thread_position_in_grid]])
{
	const uint w = RM_RTW_PIC(refl, depth).get_width(), h = RM_RTW_PIC(refl, depth).get_height();
	const bool live = tid < atomic_load_explicit(&counts[RM_RTW_C_LISTED], memory_order_relaxed);
	const uint2 px = live ? uint2(list[tid] & 0xffffu, list[tid] >> 16) : uint2(0xffffu);
	const bool inside = live && (px.x < RM_RTW_OUT(w, refl.get_width())) && (px.y < RM_RTW_OUT(h, refl.get_height()));
	const rm_rtw_px s = rm_rtw_ws_px(RM_RTW_LO_A px, inside, w, h, depth, normal, mat, lit, lm, v, turb, ias, inst,
			tmat, ntris, verts, idx, g, texs, lights, shade, nshade RM_RTW_HITS_A);

	if (inside)
	{
		refl.write(s.refl, px);
		wdist.write(float4(s.wd, 0.0f, 0.0f, 0.0f), px);
	}

	rm_rtw_px_count(s, true, true, simd_is_first(), counts);
}
#endif /* RM_RTW_RS_TU */

#ifndef RM_RTW_LO_TU
/*
 * The reflection over the opaque water, drawn over the resolved target
 * with the blend (source alpha the weight, the target's alpha not
 * written): every other pixel is discarded, so it keeps its colour, as
 * is one outside the reflection or the material attachment (they are the
 * target's size today; the read is not left to it).
 */
fragment float4
rm_fragment_rtw_blend(rm_fs_varying in [[stage_in]],
		constant rm_rtw_view &v [[buffer(0)]],
		texture2d<float> refl [[texture(0)]],
		texture2d<uint> mat [[texture(1)]])
{
	const uint2 px = uint2(in.position.xy);
	float4 r;
	uint cls;
	const float k = mtl_rtw_weight(v.reflect);

	if ((px.x >= refl.get_width()) || (px.y >= refl.get_height()) || (px.x >= mat.get_width()) ||
		(px.y >= mat.get_height()))
	{
		discard_fragment();
		return float4(0.0f);
	}

	r = refl.read(px);
	cls = rm_rtw_cls(r.a);

	if (!(cls & MTL_RTW_CLASS_WATER) || (cls & MTL_RTW_CLASS_TRANS) || ((cls & MTL_RTW_CLASS_FROM) == MTL_RTW_MISS) ||
		!mtl_rtw_is_water(mat.read(px).r) || (k == 0.0f))
	{
		discard_fragment();
	}

	/* TASK459: a frame with a burst in it, whose fire in the water can be brighter than 1 */
	if (cls & MTL_RTW_CLASS_FIRE)
	{
		const float3 lit = r.rgb * mtl_rtw_stored(cls);
		const mtl_rgba_t c = mtl_rtw_carry(lit.r, lit.g, lit.b, k);

		return float4(c.r, c.g, c.b, c.a);
	}

	return float4(r.rgb, k);
}

/*
 * r_rt_water_show over every pixel of the target: show 1, the mask of the
 * pixels that must keep their colour (white where no water was found,
 * black on the water); show 2, the classes: black not water, green a
 * reflection from a lit pixel, blue from the sky, red none. A pixel
 * outside the reflection is shown as one without water.
 */
fragment float4
rm_fragment_rtw_show(rm_fs_varying in [[stage_in]],
		constant rm_rtw_view &v [[buffer(0)]],
		texture2d<float> refl [[texture(0)]])
{
	const uint2 px = uint2(in.position.xy);
	const uint cls = ((px.x < refl.get_width()) && (px.y < refl.get_height())) ? rm_rtw_cls(refl.read(px).a) : 0u;

	if (v.show == 1)
	{
		return (cls & MTL_RTW_CLASS_WATER) ? float4(0.0f, 0.0f, 0.0f, 1.0f) : float4(1.0f, 1.0f, 1.0f, 1.0f);
	}

	if (!(cls & MTL_RTW_CLASS_WATER))
	{
		return float4(0.0f, 0.0f, 0.0f, 1.0f);
	}

	/* TASK158: yellow a face shaded in world space, cyan the sky box's texel */
	switch (cls & (MTL_RTW_CLASS_FROM | MTL_RTW_CLASS_WS))
	{
		case MTL_RTW_LIT:
			return float4(0.0f, 1.0f, 0.0f, 1.0f);
		case MTL_RTW_SKY:
			return float4(0.0f, 0.0f, 1.0f, 1.0f);
		case MTL_RTW_LIT | MTL_RTW_WS:
			return float4(1.0f, 1.0f, 0.0f, 1.0f);
		case MTL_RTW_SKY | MTL_RTW_WS:
			return float4(0.0f, 1.0f, 1.0f, 1.0f);
		default:
			return float4(1.0f, 0.0f, 0.0f, 1.0f);
	}
}

/*
 * The forward pass's translucent faces while the view traced: the stock
 * rm_fragment_world_color (GL_MODULATE of the colour and the texel), and
 * where the face is the translucent water the kernel found at the pixel
 * (mtl_rtw_is_trans_water: within TASK55's tolerance of its distance)
 * its RGB mixed toward the reflection, the alpha kept, so the blend over
 * what lies behind is the stock one. Every other fragment is the stock
 * colour bit for bit.
 */
fragment float4
rm_fragment_rtw_trans(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		constant rm_rtw_view &v [[buffer(6)]],
		texture2d<float> refl [[texture(6)]],
		texture2d<float> wdist [[texture(7)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rtw_rgba(saturate(in.color)), rm_rtw_rgba(tex.sample(smp, in.uv)));
	const uint2 px = uint2(in.position.xy);

	if ((px.x < refl.get_width()) && (px.y < refl.get_height()))
	{
		const float4 r = refl.read(px);
		const uint cls = rm_rtw_cls(r.a);

		if ((cls & MTL_RTW_CLASS_TRANS) && ((cls & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS) &&
			mtl_rtw_is_trans_water(cls, wdist.read(px).r,
				distance(rm_rtw_unproject(v, in.position.xy, in.position.z), v.eye.xyz)))
		{
			/* TASK459: a frame with a burst in it, whose fire in the water can be brighter than 1 */
			if (cls & MTL_RTW_CLASS_FIRE)
			{
				const float3 lit = r.rgb * mtl_rtw_stored(cls);
				const mtl_rgba_t m = mtl_rtw_blend(c, lit.r, lit.g, lit.b, v.reflect, cls & MTL_RTW_CLASS_FROM);

				c = mtl_rtw_carry(m.r, m.g, m.b, m.a);
			}
			else
			{
				c = mtl_rtw_blend(c, r.r, r.g, r.b, v.reflect, cls & MTL_RTW_CLASS_FROM);
			}
		}
	}

	return float4(c.r, c.g, c.b, c.a);
}

/*
 * TASK462 (r_rt_windows): what the dirt on a window's pane leaves of its
 * mirror at a fragment (mtl_rtw_glass_clean): the face's own picture
 * there against the picture's smallest mip, its mean colour.
 */
static float
rm_rtw_pane_clean(texture2d<float> tex, sampler smp, float2 uv)
{
	const float3 lum = float3(0.3f, 0.59f, 0.11f);

	return mtl_rtw_glass_clean(dot(tex.sample(smp, uv).rgb, lum), dot(tex.sample(smp, uv, level(16.0f)).rgb, lum));
}

/*
 * TASK462 (r_rt_windows): rm_fragment_rtw_trans in a view whose map has a
 * window's glass and the setting on (rmb_rtw_forward_pipe). Where the
 * face is the glass that the kernel found at the pixel
 * (MTL_RTW_CLASS_GLASS) its colour and alpha are the pane's
 * (mtl_rtw_glass_mix): the stock blend then adds the mirror to the face
 * over what is behind it, each by the pane's part, and a burst's fire in
 * it may be brighter than 1 (mtl_rtw_carry). Water is rm_fragment_rtw_trans's,
 * and every other fragment the stock colour bit for bit. The pane's
 * normal is the face's own, from the place's slopes over the picture, as
 * r_refract has it.
 */
fragment float4
rm_fragment_rtw_trans_glass(rm_varying3d in [[stage_in]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		constant rm_rtw_view &v [[buffer(6)]],
		texture2d<float> refl [[texture(6)]],
		texture2d<float> wdist [[texture(7)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rtw_rgba(saturate(in.color)), rm_rtw_rgba(tex.sample(smp, in.uv)));
	const uint2 px = uint2(in.position.xy);
	const float3 wp = rm_rtw_unproject(v, in.position.xy, in.position.z);
	const float3 ng = normalize(cross(dfdx(wp), dfdy(wp)));
	const float part = mtl_rtw_glass_part(fabs(dot(ng, normalize(wp - v.eye.xyz))));   /* by the angle, Schlick's rule at the pane's two faces */
	const float clean = rm_rtw_pane_clean(tex, smp, in.uv);

	if ((px.x < refl.get_width()) && (px.y < refl.get_height()))
	{
		const float4 r = refl.read(px);
		const uint cls = rm_rtw_cls(r.a);

		if ((cls & MTL_RTW_CLASS_TRANS) && ((cls & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS) &&
			mtl_rtw_is_trans_water(cls, wdist.read(px).r, distance(wp, v.eye.xyz)))
		{
			const float3 lit = r.rgb * mtl_rtw_stored(cls);

			if (cls & MTL_RTW_CLASS_GLASS)
			{
				const mtl_rgba_t m = mtl_rtw_glass_mix(c, lit.r, lit.g, lit.b, mtl_rtw_glass_through(part), mtl_rtw_glass_mirror(part, clean));

				c = mtl_rtw_carry(m.r, m.g, m.b, m.a);
			}
			else if ((cls & MTL_RTW_CLASS_FIRE) != 0u)   /* water, as rm_fragment_rtw_trans has it */
			{
				const mtl_rgba_t m = mtl_rtw_blend(c, lit.r, lit.g, lit.b, v.reflect, cls & MTL_RTW_CLASS_FROM);

				c = mtl_rtw_carry(m.r, m.g, m.b, m.a);
			}
			else
			{
				c = mtl_rtw_blend(c, r.r, r.g, r.b, v.reflect, cls & MTL_RTW_CLASS_FROM);
			}
		}
	}

	return float4(c.r, c.g, c.b, c.a);
}

/*
 * r_refract (TASK439) while the view traced: rm_fragment_rtw_trans for a
 * face that bends what is behind it (rm_shaders.metal's
 * rm_fragment_world_color_refract has the words on the walk). In Enhanced
 * the mirror is the one of today, mixed into the face's colour by
 * r_rt_water_reflect before the walk, over the bent picture. Where rv.set.z
 * is set (Ray traced) and the eye is above the water, the water mirrors by
 * the angle in its place (mtl_rfr_mirror): next to nothing from above, so
 * that the bottom is seen, and all of it along the surface.
 */
fragment float4
rm_fragment_rtw_trans_refract(rm_varying3d in [[stage_in]],
		float4 dst [[color(0)]],
		texture2d<float> tex [[texture(0)]],
		sampler smp [[sampler(0)]],
		constant rm_rtw_view &v [[buffer(6)]],
		texture2d<float> refl [[texture(6)]],
		texture2d<float> wdist [[texture(7)]],
		constant mtl_rfr_view &rv [[buffer(9)]],
		texture2d<float> scene [[texture(9)]],
		depth2d<float> zcopy [[texture(10)]])
{
	mtl_rgba_t c = mtl_world_color(rm_rtw_rgba(saturate(in.color)), rm_rtw_rgba(tex.sample(smp, in.uv)));
	const uint2 px = uint2(in.position.xy);
	const bool angle = (rv.set.z > 0.5f) && !(rv.set.y > 0.5f);
	float3 mirror = float3(0.0f), glint = float3(0.0f);
	bool has = false, pane = false;   /* TASK462: pane, the face is a window's glass that the kernel found here */
	/* what the dirt of the face's picture leaves of a pane's mirror; sampled here, where every fragment passes */
	const float pane_clean = rm_rtw_pane_clean(tex, smp, in.uv);
	mtl_rfr_seen o;

	if ((px.x < refl.get_width()) && (px.y < refl.get_height()))
	{
		const float4 r = refl.read(px);
		const uint cls = rm_rtw_cls(r.a);

		if ((cls & MTL_RTW_CLASS_TRANS) && ((cls & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS) &&
			mtl_rtw_is_trans_water(cls, wdist.read(px).r,
				distance(rm_rtw_unproject(v, in.position.xy, in.position.z), v.eye.xyz)))
		{
			pane = (cls & MTL_RTW_CLASS_GLASS) != 0u;
			has = !pane;
			mirror = r.rgb * mtl_rtw_stored(cls);   /* TASK459: times 1, or what a frame with a burst in it stores it at */

			if (has)
			{
				/* what today's mirror makes of the face's colour */
				const mtl_rgba_t m = mtl_rtw_blend(c, mirror.r, mirror.g, mirror.b, v.reflect, cls & MTL_RTW_CLASS_FROM);

				/* the light that it adds to the pixel, at the face's stock share: the bend takes none of it away */
				glint = max(float3(m.r - c.r, m.g - c.g, m.b - c.b), 0.0f) * c.a;

				/* and where it mirrors what is dark the face is as dark as today's, in both looks: its foam is no lighter than it was */
				c.r = min(c.r, m.r);
				c.g = min(c.g, m.g);
				c.b = min(c.b, m.b);
			}
		}
	}

	o = mtl_rfr_look(rv, in.position, float4(c.r, c.g, c.b, c.a), dst.rgb, scene, zcopy);

	if (pane)
	{
		/* TASK462 (r_rt_windows): the pane's mirror over the bent picture, by the angle and the dirt of the face's picture */
		o.rgb = o.rgb * mtl_rtw_glass_through(mtl_rtw_glass_part(o.cosi)) + mirror * mtl_rtw_glass_mirror(mtl_rtw_glass_part(o.cosi), pane_clean);
	}
	else if (has && angle)
	{
		/* the mirror's picture where the waves move it to, if that pixel is the water's too */
		const uint2 mp = uint2(o.mirror);
		const float3 plain = o.rgb;

		if ((mp.x < refl.get_width()) && (mp.y < refl.get_height()))
		{
			const float4 r2 = refl.read(mp);
			const uint c2 = rm_rtw_cls(r2.a);

			if ((c2 & MTL_RTW_CLASS_WATER) && (c2 & MTL_RTW_CLASS_TRANS) && ((c2 & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS))
			{
				mirror = r2.rgb * mtl_rtw_stored(c2);
			}
		}

		/* by the angle, and what shines from every angle */
		o.rgb = mix(o.rgb, mirror, mtl_rfr_glint(mtl_rfr_mirror(o.cosi), mtl_rfr_luma(mirror.r, mirror.g, mirror.b)));
		/* and at a slant the mirror adds no less light than today's does */
		o.rgb = max(o.rgb, plain + glint * mtl_rfr_veil(o.cosi));
	}
	else if (has)
	{
		o.rgb += glint;
	}

	return float4(o.rgb, 1.0f);
}

#elif !defined(RM_RTW_RS_TU)

/*
 * r_rt_water_scale below 1 (TASK126 slice 5), the kernels the lo unit adds
 * to the three above: the 3 x 3 blur at the traced size, and the upsample
 * that writes the stock outputs at the render size from the traced ones.
 */

/* 1 when a traced pixel of class cn holds a reflection the one of class cc takes: rm_rtwdenoise.metal's rm_rtd_rok */
static int
rm_rtw_lo_rok(uint cc, uint cn)
{
	return (cn & MTL_RTW_CLASS_WATER) && ((cn & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS) &&
		((cn & MTL_RTW_CLASS_TRANS) == (cc & MTL_RTW_CLASS_TRANS));
}

/* the distance from the eye of traced pixel q's water: the traced one for translucent water, else its source pixel sq's depth */
static float
rm_rtw_lo_dist(constant rm_rtw_view &v, depth2d<float, access::read> depth, texture2d<float, access::read> wdist,
		uint2 q, uint2 sq, uint cls)
{
	if (cls & MTL_RTW_CLASS_TRANS)
	{
		return wdist.read(q).r;
	}

	return distance(rm_rtw_unproject(v, float2(sq) + 0.5f, depth.read(sq)), v.eye.xyz);
}

/*
 * RT7's blur of the reflections (rm_rtwdenoise.metal's rm_rtw_denoise) at
 * the traced size, while r_rt_temporal is above 0: each traced pixel with
 * a reflection takes the weighted mean of its 3 x 3 traced neighbours that
 * hold one (mtl_rtd_rweight), each one's distance from its source pixel;
 * the others are copied. No history: the water has none.
 */
kernel void
rm_rtw_denoise_lo(texture2d<float, access::read> refl [[texture(0)]],
		depth2d<float, access::read> depth [[texture(1)]],
		texture2d<float, access::read> wdist [[texture(2)]],
		texture2d<float, access::write> refl_out [[texture(3)]],
		constant rm_rtw_view &v [[buffer(0)]],
		constant rm_rtw_lo &lo [[buffer(17)]],
		uint2 px [[thread_position_in_grid]])
{
	const uint w = min(refl.get_width(), wdist.get_width()), h = min(refl.get_height(), wdist.get_height());
	const uint fw = depth.get_width(), fh = depth.get_height();
	mtl_rtd_acc_t ar = mtl_rtd_acc(), ag = mtl_rtd_acc(), ab = mtl_rtd_acc();
	float4 c;
	uint cc;
	float dc;

	if ((px.x >= refl_out.get_width()) || (px.y >= refl_out.get_height()) || (px.x >= refl.get_width()) ||
		(px.y >= refl.get_height()))
	{
		return;
	}

	c = refl.read(px);
	cc = rm_rtw_cls(c.a);

	if (!rm_rtw_lo_rok(cc, cc) || (px.x >= w) || (px.y >= h))
	{
		refl_out.write(c, px);
		return;
	}

	dc = rm_rtw_lo_dist(v, depth, wdist, px, rm_rtw_lo_src(px, lo.div, fw, fh), cc);

	for (int dy = -MTL_RTD_REFL_RADIUS; dy <= MTL_RTD_REFL_RADIUS; dy++)
	{
		for (int dx = -MTL_RTD_REFL_RADIUS; dx <= MTL_RTD_REFL_RADIUS; dx++)
		{
			const int2 q = int2(px) + int2(dx, dy);
			float4 n;
			uint cn;
			int ok;
			float dn, wt;

			if ((q.x < 0) || (q.y < 0) || (q.x >= int(w)) || (q.y >= int(h)))
			{
				continue;
			}

			n = refl.read(uint2(q));
			cn = rm_rtw_cls(n.a);
			ok = rm_rtw_lo_rok(cc, cn);
			dn = ok ? rm_rtw_lo_dist(v, depth, wdist, uint2(q), rm_rtw_lo_src(uint2(q), lo.div, fw, fh), cn) : dc;
			wt = mtl_rtd_rweight(dx, dy, dc, dn, ok);
			ar = mtl_rtd_add(ar, wt, n.r);
			ag = mtl_rtd_add(ag, wt, n.g);
			ab = mtl_rtd_add(ab, wt, n.b);
		}
	}

	refl_out.write(float4(mtl_rtd_rresult(ar, c.r), mtl_rtd_rresult(ag, c.g), mtl_rtd_rresult(ab, c.b), c.a), px);
}

/* a normal as the G-buffer stores it, as a unit vector */
static mtl_rtao_v3_t
rm_rtw_lo_normal(float4 nv)
{
	const float3 n = normalize(nv.xyz * 2.0f - 1.0f);

	return mtl_rtao_v3(n.x, n.y, n.z);
}

/*
 * The upsample at the render size: t_refl and t_wdist as the stock trace
 * writes them, so the blend and the forward pass read them unchanged.
 * A drawn pixel in the view with a depth and a normal (any other is
 * skipped before the rule and written as one without water, the stock
 * value) is of the water's layer the trace would find there: opaque
 * water where the raster drew it, else translucent water in front of its
 * surface. The four traced pixels about it are weighed by the rule
 * (mtl_rtup_weights: bilinear, RT7's depth and normal guides on the
 * G-buffer at the drawn pixel and at each tap's source pixel, the same
 * material), a tap holding a sample only where it found water of that
 * layer with a reflection (rm_rtw_lo_rok) at a source pixel with a depth
 * and a normal; where none matches, the one nearest in depth of those of
 * the pixel's own material (mtl_rtup_own), counted as a fallback, so a
 * pixel beside water traced over another surface (a pillar standing in
 * translucent water) takes no tap of it and is neither marked nor
 * counted. The reflection is the weighted colour, its class the
 * pixel's layer with the heaviest tap's choice, and translucent water's
 * distance the weighted distance. Where no tap holds a sample, opaque
 * water has no reflection (MTL_RTW_MISS, the stock water) and any other
 * pixel is one without water.
 */
kernel void
rm_rtw_up(depth2d<float, access::read> depth [[texture(0)]],
		texture2d<float, access::read> normal [[texture(1)]],
		texture2d<uint, access::read> mat [[texture(2)]],
		texture2d<float, access::write> refl [[texture(4)]],
		texture2d<float, access::write> wdist [[texture(5)]],
		texture2d<float, access::read> refl_lo [[texture(7)]],
		texture2d<float, access::read> wdist_lo [[texture(8)]],
		constant rm_rtw_view &v [[buffer(0)]],
		device atomic_uint *counts [[buffer(6)]],
		constant rm_rtw_lo &lo [[buffer(17)]],
		uint2 px [[thread_position_in_grid]])
{
	const uint fw = refl.get_width(), fh = refl.get_height();
	const bool inside = (px.x < fw) && (px.y < fh);
	const float2 pc = float2(px) + 0.5f;
	const bool in_view = inside && (pc.x >= v.vp.x) && (pc.x < v.vp.x + v.vp.z) && (pc.y >= v.vp.y) &&
		(pc.y < v.vp.y + v.vp.w);
	float4 r = float4(0.0f);
	float wd = 0.0f;
	uint fb = 0u;

	if (in_view)
	{
		const float d = depth.read(px);
		const float4 nn = normal.read(px);
		const uint m = mat.read(px).r;
		const uint own = mtl_rtw_is_water(m) ? MTL_RTW_CLASS_WATER : (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS);

		if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))
		{
			const uint lw = refl_lo.get_width(), lh = refl_lo.get_height();
			const mtl_rtao_pair_t qx = mtl_rtao_up_pair(px.x, lo.div, lw), qy = mtl_rtao_up_pair(px.y, lo.div, lh);
			const uint tx[MTL_RTUP_TAPS] = { qx.lo0, qx.lo1, qx.lo0, qx.lo1 };
			const uint ty[MTL_RTUP_TAPS] = { qy.lo0, qy.lo0, qy.lo1, qy.lo1 };
			float4 tv[MTL_RTUP_TAPS];
			float tw[MTL_RTUP_TAPS];
			mtl_rtup_in_t in;
			mtl_rtup_out_t o;

			in.d = distance(rm_rtw_unproject(v, pc, d), v.eye.xyz);
			in.n = rm_rtw_lo_normal(nn);
			in.m = m;
			in = mtl_rtup_bilinear(in, qx, qy);

			for (int i = 0; i < MTL_RTUP_TAPS; i++)
			{
				const uint2 tp = uint2(tx[i], ty[i]);
				const uint2 sp = rm_rtw_lo_src(tp, lo.div, fw, fh);
				const float ds = depth.read(sp);
				const float4 ns = normal.read(sp);

				tv[i] = refl_lo.read(tp);
				tw[i] = wdist_lo.read(tp).r;
				in.mn[i] = mat.read(sp).r;
				in.ok[i] = (rm_rtw_lo_rok(own, rm_rtw_cls(tv[i].a)) && mtl_rtp_below1(ds) && mtl_rtp_above_half(ns.a)) ? 1 : 0;
				in.dn[i] = mtl_rtp_below1(ds) ? distance(rm_rtw_unproject(v, float2(sp) + 0.5f, ds), v.eye.xyz) : 0.0f;
				in.nn[i] = rm_rtw_lo_normal(ns);
			}

			/* the fallback takes only a tap of the pixel's own material: a pixel beside water of another is empty */
			in = mtl_rtup_own(in);
			o = mtl_rtup_weights(in, lo.div);
			fb = o.fallback ? 1u : 0u;

			if (!o.empty)
			{
				int k = 0;

				/* the choice of the tap carrying the most weight, the first of equals */
				for (int i = 1; i < MTL_RTUP_TAPS; i++)
				{
					k = (o.w[i] > o.w[k]) ? i : k;
				}

				r = float4(mtl_rtup_value(o, tv[0].r, tv[1].r, tv[2].r, tv[3].r, 0.0f),
						mtl_rtup_value(o, tv[0].g, tv[1].g, tv[2].g, tv[3].g, 0.0f),
						mtl_rtup_value(o, tv[0].b, tv[1].b, tv[2].b, tv[3].b, 0.0f),
						float(mtl_rtw_class(1, (own & MTL_RTW_CLASS_TRANS) != 0, rm_rtw_cls(tv[k].a))) / 255.0f);
				wd = (own & MTL_RTW_CLASS_TRANS) ? mtl_rtup_value(o, tw[0], tw[1], tw[2], tw[3], 0.0f) : 0.0f;
			}
			else if (!(own & MTL_RTW_CLASS_TRANS))
			{
				r = float4(0.0f, 0.0f, 0.0f, float(mtl_rtw_class(1, 0, MTL_RTW_MISS)) / 255.0f);
			}
		}
	}

	if (inside)
	{
		refl.write(r, px);
		wdist.write(float4(wd, 0.0f, 0.0f, 0.0f), px);
	}

	{
		const uint c_fb = simd_sum(fb);

		if (simd_is_first())
		{
			atomic_fetch_add_explicit(&counts[RM_RTW_C_FALLBACK], c_fb, memory_order_relaxed);
		}
	}
}

#endif /* RM_RTW_LO_TU */
