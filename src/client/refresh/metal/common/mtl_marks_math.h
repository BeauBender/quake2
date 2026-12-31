/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The arithmetic of ref_metal's shot marks (TASK427) that the shader
 * (rm_marks.metal) and the unit test (tests/unit/test_rm_marks.c) share.
 * Plain C99 and Metal Shading Language alike, as
 * common/mtl_shader_math.h, which it needs first.
 *
 * =======================================================================
 */

#ifndef MTL_MARKS_MATH_H
#define MTL_MARKS_MATH_H

/*
 * What a mark's fragment gives the blend: the picture's texel t, its
 * alpha times the mark's share fade (0 to 1, held to it). The G-buffer's
 * albedo takes it as source alpha over the wall's texel, so the light of
 * the resolve falls on the mark as on the wall.
 */
static inline mtl_rgba_t
mtl_mark_color(mtl_rgba_t t, float fade)
{
	mtl_rgba_t c = t;
	float f = fade;

	if (!(f > 0.0f))
	{
		f = 0.0f;
	}

	if (f > 1.0f)
	{
		f = 1.0f;
	}

	c.a = t.a * f;
	return c;
}

/* one channel of the wall's albedo after that blend: the mark's colour by a, the wall's by the rest */
static inline float
mtl_mark_under(float wall, float mark, float a)
{
	return mark * a + wall * (1.0f - a);
}

#endif /* MTL_MARKS_MATH_H */
