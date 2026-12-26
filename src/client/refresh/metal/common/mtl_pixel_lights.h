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
 * =======================================================================
 *
 * r_pixel_dlights (TASK382) for rm_shaders.metal and rm_gbuf.metal: the
 * dynamic lights of a draw and their light on a wall, for each pixel. The
 * arithmetic is mtl_pixel_light's (mtl_shader_math.h, host-tested).
 *
 * =======================================================================
 */

#ifndef MTL_PIXEL_LIGHTS_H
#define MTL_PIXEL_LIGHTS_H

/* rm_plights_t (rmb.h) */
struct rm_plights
{
	float4 eye;         /* the eye, in the draw's own space, as the lights are */
	float count;
	float gamma;
	float2 pad;
	float4 light[32];   /* the place from the eye, and the intensity */
	float4 color[32];
};

static_assert(sizeof(rm_plights) == 1056, "rm_plights_t's 1056 bytes");

/*
 * The lightmap's texel with the lights on it. p is the pixel's place from
 * the eye: small near the eye, so its derivatives give the plane's normal
 * exactly enough, and always the side that is seen.
 */
static float4
rm_pixel_lights(float4 lm, float3 p, constant rm_plights &l)
{
	const float3 n = normalize(cross(dfdy(p), dfdx(p)));
	float3 add = float3(0.0f);

	for (int i = 0; i < int(l.count); i++)
	{
		const float3 t = l.light[i].xyz - p;

		add += l.color[i].rgb * mtl_pixel_light(t.x, t.y, t.z, n.x, n.y, n.z, l.light[i].w);
	}

	if (any(add != 0.0f))
	{
		lm.r = mtl_pixel_light_add(lm.r, add.r, l.gamma);
		lm.g = mtl_pixel_light_add(lm.g, add.g, l.gamma);
		lm.b = mtl_pixel_light_add(lm.b, add.b, l.gamma);
	}

	return lm;
}

#endif /* MTL_PIXEL_LIGHTS_H */
