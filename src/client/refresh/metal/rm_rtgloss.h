/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * TASK430: the blurred mirror of the room on worn metal and floors
 * (r_rt_gloss), the shader's side. No unit of its own: rm_rtdir.metal
 * includes it in its detail unit (RM_RTDIR_DETAIL_TU), after the view, the
 * lightmap's read and the noise that it uses, and the stock unit never
 * sees it. The arithmetic is common/mtl_gloss_math.h.
 *
 * =======================================================================
 */

/* rm_gloss_t (header/rm_gloss.h), 16 bytes */
struct rm_rtgloss_u
{
	float strength;   /* r_rt_gloss as it is used; 0: off, and the kernel is what it was */
	float alone;      /* above 0 while r_material is off: the polish is packed for the mirror alone, and no class has a highlight of TASK451's */
	float head;       /* what the view's light is traced at: TASK433's head room, 1 without it */
	float packed;     /* the strength the walls packed their polish with (mtl_gloss_packs) */
};

static_assert(sizeof(rm_rtgloss_u) == 16, "rm_gloss_t's 16 bytes");

/*
 * A place's polish for the mirror: its own and four places' about it, a
 * few pixels away, of those that are walls by their class. A worn floor's
 * texels are polished and dull by turns, and a mirror in every second one
 * is specks and no picture of the room.
 */
static float
rm_rtgloss_polish(texture2d<float, access::read> albedo, texture2d<float, access::read> lm, uint2 px, float packed)
{
	const int2 tap[5] = { int2(0, 0), int2(-3, -1), int2(1, -3), int2(3, 1), int2(-1, 3) };
	const int2 size = int2(int(albedo.get_width()), int(albedo.get_height()));
	float sum = 0.0f, n = 0.0f;

	for (int i = 0; i < 5; i++)
	{
		const uint2 at = uint2(clamp(int2(px) + tap[i], int2(0), size - 1));

		if (mtl_material_width(lm.read(at).a) >= 0)
		{
			sum += mtl_gloss_polish(mtl_material_unpack(albedo.read(at).a), packed);
			n += 1.0f;
		}
	}

	return (n > 0.0f) ? sum / n : 0.0f;
}

/*
 * A place's own picture, for mtl_gloss_lift. With the polish above, these
 * are the mirror's reads of the G-buffer: the albedo's colour at the place,
 * and the two alphas at the five places of the polish. The kernel's own
 * text (rm_rtdir.metal) still reads the two alphas at its pixel and no
 * more; tests/metal/rm_gloss_test.c holds the reads of this file.
 */
static float3
rm_rtgloss_own(texture2d<float, access::read> albedo, uint2 px)
{
	return albedo.read(px).rgb;
}

/* how light a place's own picture is */
static float
rm_rtgloss_lum(float3 own)
{
	return dot(own, float3(0.2126f, 0.7152f, 0.0722f));
}

/*
 * What a place sees in its mirror, in the light attachment's units as the
 * view is traced: one ray from the eye's mirror direction about a facet
 * that leans from the face by the roughness, on the tile's numbers. At its
 * end the face as the bounce shades it (the lightmap times the face's mean
 * colour), a lamp's own light, or the sky. A model that is no part of the
 * map (a monster, a thing) is in the structure without a picture: it is a
 * dark shape. Held to what one ray may bring (mtl_gloss_hold).
 */
static float3
rm_rtgloss_ray(constant rm_rtdir_view &v, constant rm_rtgloss_u &gl, uint2 px, float3 p, float3 n, float rough,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat,
		uint ntris, device const uint *self, device const ushort *tile, texture2d_array<float> atlas, device const float4 *verts,
		device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec)
{
	intersector<triangle_data, instancing> isect;
	const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);
	const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 3u)], v.frame, 3u);
	const float lean = mtl_gloss_lean(rough, w), turn = 6.2831853f * u;
	const float3 t0 = normalize(cross((abs(n.z) < 0.9f) ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f), n));
	const float3 facet = normalize(n + lean * (cos(turn) * t0 + sin(turn) * cross(n, t0)));
	float3 dir = reflect(normalize(p - v.eye.xyz), facet);
	const float in = dot(dir, n);

	/* never into the wall */
	dir = (in < 0.02f) ? normalize(dir + n * (0.02f - in)) : dir;
	isect.assume_geometry_type(geometry_type::triangle);

	ray way = ray(p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k), dir, 0.0f, MTL_RTSUN_RANGE);

	for (int face = 0; face <= MTL_RTDIR_LAYERS; face++)
	{
		const intersection_result<triangle_data, instancing> hit = isect.intersect(way, ias, MTL_RTAO_MASK);

		if ((hit.type == intersection_type::none) || (inst[2 * hit.instance_id] == 0xffffffffu))
		{
			return float3(0.0f);
		}

		const uint tri = inst[2 * hit.instance_id] + hit.primitive_id;
		const uint m = (tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD;
		const uint at = mtl_rtsky_bounce_at(m, face);

		if (at == MTL_RTSKY_BOUNCE_PASS)
		{
			way.min_distance = hit.distance + 0.01f;
			continue;
		}

		float3 c;

		if (mtl_rtsky_at(m, face) == MTL_RTSUN_AT_LIT)
		{
			c = v.sky.rgb;
		}
		else
		{
			const mtl_rgba_t lamp = mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u);
			float2 st;

			c = float3(lamp.r, lamp.g, lamp.b) * float3(styles[0]) * (MTL_RTDIR_UNIT * v.exposure);

			if ((at == MTL_RTSKY_BOUNCE_SHADE) && (tri < v.nbrec))
			{
				const uint rec = brec[tri], slice = mtl_rtsky_brec_slice(rec);

				if ((slice != MTL_RTSKY_NOLM) && (slice < atlas.get_array_size()) &&
					rm_rtdir_tri_lm(verts, idx, g, tri, hit.triangle_barycentric_coord, st))
				{
					/* the lightmap is as the map has it: it takes the head room here (TASK433) */
					c += atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb * gl.head *
						float3(mtl_rtsky_brec_albedo(rec, 0u), mtl_rtsky_brec_albedo(rec, 1u), mtl_rtsky_brec_albedo(rec, 2u));
				}
			}
		}

		return c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.head);
	}

	return float3(0.0f);
}

/*
 * What the mirror adds to a place's light: the ray's light times the
 * place's share, and no more than brings the place to the top of a wall by
 * its class, as a whole, so that it keeps its colour. dull is the place's
 * light without it, share mtl_gloss_share's, own the place's picture (the
 * albedo, mtl_gloss_lift), lim the light's limit.
 */
static float3
rm_rtgloss_add(constant rm_rtgloss_u &gl, float3 seen, float share, float3 own, float3 dull, float lim)
{
	const float3 add = seen * (share * mtl_gloss_lift(rm_rtgloss_lum(own)));
	const float3 room = max(float3(mtl_material_top(1, lim) * gl.head) - dull, 0.0f) / max(add, 0.0001f);

	return add * min(1.0f, min(room.r, min(room.g, room.b)));
}
