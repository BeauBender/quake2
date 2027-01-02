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
 * TASK430: floors and metal that answer the room's lamps (r_rt_gloss), the
 * shader's side. No unit of its own: rm_rtdir.metal includes it in its
 * detail unit (RM_RTDIR_DETAIL_TU), after the view, the lights, the shadow
 * ray and the mirror's walk that it uses, and the stock unit never sees it.
 * The kernel calls rm_rtgloss_light behind its one test of the strength.
 * The arithmetic is common/mtl_gloss_math.h.
 *
 * =======================================================================
 */

/* rm_gloss_t (header/rm_gloss.h), 20 bytes */
struct rm_gloss
{
	float strength;   /* r_rt_gloss as it is used; 0: off, and the kernel writes what it wrote */
	float head;       /* what the view's light is traced at: TASK433's head room, 1 without it */
	uint ntris;       /* the triangles that the map's table has a word for; 0: no table, and nothing mirrors */
	uint nspots;      /* its damp places, MTL_GLOSS_SPOTS at most */
	float top;        /* the part of a wall's top that a traced value may reach: 1 over TASK433's head room, 1 without it */
};

static_assert(sizeof(rm_gloss) == 20, "rm_gloss_t's 20 bytes");

/* what a place is to the mirror */
struct rm_rtgloss_place
{
	float share;   /* of what stands in its mirror that it shows (mtl_gloss_share); 0: it is the picture it was */
	float blur;    /* the width of its facets' lean */
	float lift;    /* mtl_gloss_lift of its face's mean colour */
	float damp;    /* how damp it is, 0 to 1 */
};

/* how light a colour is */
static float
rm_rtgloss_lum(float3 c)
{
	return dot(c, float3(0.2126f, 0.7152f, 0.0722f));
}

/*
 * The map's triangle under a world pixel: one short ray back onto its face
 * from just above it. ~0 where that meets nothing or a model that is no
 * part of the map.
 */
static uint
rm_rtgloss_tri(constant rm_rtdir_view &v, float3 p, float3 n, instance_acceleration_structure ias, device const uint *inst)
{
	intersector<triangle_data, instancing> isect;
	const float off = mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);

	isect.assume_geometry_type(geometry_type::triangle);

	const intersection_result<triangle_data, instancing> hit = isect.intersect(ray(p + n * off, -n, 0.0f, 2.0f * off), ias, MTL_RTAO_MASK);
	const bool map = (hit.type != intersection_type::none) && (inst[2 * hit.instance_id] != 0xffffffffu);

	return map ? inst[2 * hit.instance_id] + hit.primitive_id : 0xffffffffu;
}

/* how near the point p is to the nearest of the map's damp places, 0 to 1 (mtl_gloss_near) */
static float
rm_rtgloss_near(constant rm_gloss &gl, device const uint *gmap, float3 p)
{
	float near = 0.0f;

	for (uint i = 0; (i < gl.nspots) && (i < MTL_GLOSS_SPOTS); i++)
	{
		const float3 at = float3(as_type<float>(gmap[2u + 4u * i]), as_type<float>(gmap[3u + 4u * i]), as_type<float>(gmap[4u + 4u * i]));

		near = max(near, mtl_gloss_near(distance(p, at), as_type<float>(gmap[5u + 4u * i])));
	}

	return near;
}

/*
 * What the place at p is: its class's polish and blur from the map's table
 * (one number for a whole plate), the texture's gentle part from its own
 * picture (own, the albedo) against its face's mean colour, and on a floor
 * the damp patches. A place outside the table, or of a class that is not
 * polished and not damp, has no share.
 */
static rm_rtgloss_place
rm_rtgloss_at(constant rm_rtdir_view &v, constant rm_gloss &gl, float3 p, float3 n, float3 own,
		instance_acceleration_structure ias, device const uint *inst, device const uint *gmap, device const uint *brec)
{
	rm_rtgloss_place at = { 0.0f, 1.0f, 1.0f, 0.0f };
	const uint tri = rm_rtgloss_tri(v, p, n, ias, inst);

	if (!(tri < gl.ntris))
	{
		return at;
	}

	const uint word = gmap[MTL_GLOSS_HEAD + tri];
	const uint rec = (tri < v.nbrec) ? brec[tri] : 0u;
	const float mean = (tri < v.nbrec) ? rm_rtgloss_lum(float3(mtl_rtsky_brec_albedo(rec, 0u), mtl_rtsky_brec_albedo(rec, 1u),
			mtl_rtsky_brec_albedo(rec, 2u))) : 0.5f;

	at.damp = (mtl_gloss_word_floor(word) && (n.z > 0.7f)) ? mtl_gloss_damp(p.x, p.y, rm_rtgloss_near(gl, gmap, p)) : 0.0f;
	at.blur = mtl_gloss_wet_blur(mtl_gloss_word_blur(word), at.damp);
	at.lift = mtl_gloss_lift(mean);
	at.share = mtl_gloss_share(gl.strength, mtl_gloss_wet_polish(mtl_gloss_word_polish(word), at.damp),
			mtl_gloss_worn(rm_rtgloss_lum(own) / max(mean, 0.02f), mtl_material_stained(own.r, own.g, own.b)) *
			mtl_gloss_stands(n.z), dot(n, normalize(v.eye.xyz - p)));
	return at;
}

/*
 * The lamps' streaks at the place p, in the light attachment's units before
 * the lift: each light of the point's cell that reaches it gives what it
 * gives the flat face (mtl_rtdir_contrib) times the streak's shape
 * (mtl_gloss_streak) and scale; one whose streak the picture can show gets
 * a shadow ray, MTL_GLOSS_LAMPS of them at most, in the buffer's order.
 */
static float3
rm_rtgloss_lamps(constant rm_rtdir_view &v, float3 p, float3 n, float blur, float scale, float faint, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const rm_rtdir_light *lights, device const uint *grid)
{
	const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k), eye = normalize(v.eye.xyz - p);
	const uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),
			as_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);
	const uint last = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];
	float3 sum = float3(0.0f);
	int rays = 0;

	for (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; (q < last) && (grid[q] < v.nlights) && (rays < MTL_GLOSS_LAMPS); q++)
	{
		const rm_rtdir_light l = lights[grid[q]];
		const float3 to = l.pos.xyz - p, way = l.pos.xyz - o;
		const float dist = length(to), len = length(way);
		const float nl = dot(n, to / max(dist, 0.001f));
		const float give = mtl_rtdir_reach(l.pos.w, dist, l.spot.w) ? mtl_rtdir_contrib(l.pos.w, dist, nl,
				-dot(to / max(dist, 0.001f), l.spot.xyz), l.spot.w) : 0.0f;
		const float fade = (l.spot.w == MTL_RTDIR_EMITTER) ? mtl_gloss_fade(l.pos.w / max(dist * dist, 1.0f)) : 1.0f;
		const float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]) * (scale * fade * max(give, 0.0f) *
				mtl_gloss_streak(dot(n, normalize(to / max(dist, 0.001f) + eye)), nl, dot(n, eye), blur));

		if (max(c.r, max(c.g, c.b)) > faint)
		{
			rays++;
			sum += ((len > 1.0f) && (rm_rtdir_seen(ray(o, way / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, 0u) < 0.5f)) ? float3(0.0f) : c;
		}
	}

	return sum;
}

/*
 * The room in the mirror at the place p (pixel px), in the light
 * attachment's units: the mean of MTL_GLOSS_RAYS rays, each from the eye's
 * mirror direction about a facet that leans from the face by the blur
 * (mtl_gloss_lean), on the tile's numbers, a quarter turn from the last.
 * At its end the face as the bounce shades it, a model as the frame's
 * table has it (r_rt_mirror_models; else a dark shape), or the sky
 * (rm_rtdir_mirror_walk); a lamp's own light is left out, which has its
 * streak. Each ray is held to what one may bring (mtl_gloss_hold).
 */
static float3
rm_rtgloss_room(constant rm_rtdir_view &v, constant rm_gloss &gl, uint2 px, float3 p, float3 n, float blur,
		constant packed_float3 *styles, instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat,
		uint ntris, device const uint *self, device const ushort *tile, texture2d_array<float> atlas, device const float4 *verts,
		device const uint *idx, constant rm_rtdir_geom &g, device const uint *brec, device const uint *hits,
		constant rm_rthit_skins &skins, device const rm_rtdir_light *lights, device const uint *grid,
		constant rm_rtdir_dlight *dl, constant rm_mirror_u &mir)
{
	const float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k), from = normalize(p - v.eye.xyz);
	rm_rtdir_relit relit = { float3(0.0f), 0u };   /* TASK459: one new light a pixel, for all of its rays */
	const float3 t0 = normalize(cross((abs(n.z) < 0.9f) ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f), n)), t1 = cross(n, t0);
	const float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);
	float3 sum = float3(0.0f);

	for (uint k = 0; k < uint(MTL_GLOSS_RAYS); k++)
	{
		const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x + 17u * k, px.y + 29u * k, 3u)], v.frame, 3u);
		const float lean = mtl_gloss_lean(blur, w), turn = 6.2831853f * (u + float(k) / float(MTL_GLOSS_RAYS));
		const float3 out = reflect(from, normalize(n + lean * (cos(turn) * t0 + sin(turn) * t1)));
		const float3 c = rm_rtdir_mirror_seen(v, px, ray(o, normalize(out + n * max(0.02f - dot(out, n), 0.0f)), 0.0f, MTL_RTSUN_RANGE),
				distance(p, v.eye.xyz), lean, gl.head, 0.0f, styles, ias, inst, tmat, ntris, self, tile, atlas, verts, idx, g, brec,
				hits, skins, lights, grid, dl, mir, relit);

		sum += c * mtl_gloss_hold(max(c.r, max(c.g, c.b)), gl.top);
	}

	return sum / float(MTL_GLOSS_RAYS);
}

/*
 * A world pixel's light with the mirror: was is its light without (rgb, and
 * the alpha that stays). A place with a share keeps less of that light
 * (mtl_gloss_keep) and takes its lamps' streaks and its share of the room,
 * lifted (mtl_gloss_lift), on top, fitted under the top of a wall by its
 * class as a whole (mtl_gloss_fit). A place without a share is what it was.
 */
static float4
rm_rtgloss_light(constant rm_rtdir_view &v, constant rm_gloss &gl, uint2 px, float3 p, float3 n, float4 was,
		texture2d<float, access::read> albedo, device const uint *gmap, constant packed_float3 *styles,
		instance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,
		device const rm_rtdir_light *lights, device const uint *grid, device const uint *self, device const ushort *tile,
		texture2d_array<float> atlas, device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g,
		device const uint *brec, device const uint *hits, constant rm_rthit_skins &skins, constant rm_rtdir_dlight *dl,
		constant rm_mirror_u &mir)
{
	const rm_rtgloss_place at = rm_rtgloss_at(v, gl, p, n, albedo.read(px).rgb, ias, inst, gmap, brec);

	if (!mtl_gloss_sends(at.share))
	{
		return was;
	}

	const float3 dull = was.rgb * mtl_gloss_keep(at.share, at.damp);
	const float3 add = (rm_rtgloss_lamps(v, p, n, at.blur, MTL_GLOSS_LAMP * at.share * (MTL_RTDIR_UNIT * v.exposure),
			MTL_GLOSS_FAINT * gl.top, styles, ias, inst,
			tmat, ntris, lights, grid) + rm_rtgloss_room(v, gl, px, p, n, at.blur, styles, ias, inst, tmat, ntris, self, tile, atlas,
			verts, idx, g, brec, hits, skins, lights, grid, dl, mir) * at.share) * at.lift;

	return float4(dull + add * mtl_gloss_fit(max(add.r, max(add.g, add.b)),
			mtl_gloss_room(mtl_material_top(1, v.sun.w) * gl.top, max(dull.r, max(dull.g, dull.b)))), was.a);
}
