/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * The matrix arithmetic of ref_metal, moved here from the OpenGL-subset
 * shim (src/client/refresh/gl1/metal/, removed by TASK382), its
 * mgl_raster.c (mgl_mat_mul) and mgl_state.c (glRotatef, glTranslatef,
 * glScalef, glOrtho, glFrustum) by TASK85
 * (docs/plans/ref-metal-native.md, section 8). Column-major 4x4 as GL
 * keeps them. The product is a float sum per element; the rotation is
 * built in double and stored as float, as are the frustum and ortho
 * matrices from their double parameters; translate and scale are float.
 * The position and depth values of a frame depend on this rounding.
 *
 * =======================================================================
 */

#ifndef MTL_MATRIX_H
#define MTL_MATRIX_H

#include <math.h>   /* TASK439: mtl_mat_invert's fabs and isfinite */

/* m = the identity */
void mtl_mat_identity(float *m);

/* out = a * b; out may be a or b. */
void mtl_mat_mul(float *out, const float *a, const float *b);

/*
 * m = the rotation by angle degrees about (x, y, z) (GL 1.4, section
 * 2.11.2). 0 and m untouched for the zero vector, which GL leaves
 * undefined (the shim then leaves its matrix as it is).
 */
int mtl_mat_rotate(float *m, float angle, float x, float y, float z);

/* m = the translation by (x, y, z), and the scale by (x, y, z). */
void mtl_mat_translate(float *m, float x, float y, float z);
void mtl_mat_scale(float *m, float x, float y, float z);

/*
 * m = the orthographic and the perspective projection (GL 1.4, section
 * 2.11.2). 0 and m untouched for the arguments GL refuses with
 * GL_INVALID_VALUE.
 */
int mtl_mat_ortho(float *m, double left, double right, double bottom, double top,
		double zNear, double zFar);
int mtl_mat_frustum(float *m, double left, double right, double bottom, double top,
		double zNear, double zFar);

/*
 * out = the inverse of m, and 1 (TASK439: a view's matrix, from clip
 * coordinates back to the world). 0, and out the identity, for a matrix
 * that has none or that holds no number. By elimination, in double, the
 * row with the largest entry of each column first.
 */
#define MTL_MAT_TINY 1.0e-12

static inline int
mtl_mat_invert(const float *m, float *out)
{
	double a[4][8];
	int i, j, k;

	for (i = 0; i < 16; i++)
	{
		out[i] = (i % 5 == 0) ? 1.0f : 0.0f;
	}

	for (i = 0; i < 4; i++)
	{
		for (j = 0; j < 4; j++)
		{
			a[i][j] = (double)m[j * 4 + i];
			a[i][j + 4] = (i == j) ? 1.0 : 0.0;

			if (!isfinite(a[i][j]))
			{
				return 0;
			}
		}
	}

	for (k = 0; k < 4; k++)
	{
		double best = fabs(a[k][k]), s;
		int p = k;

		for (i = k + 1; i < 4; i++)
		{
			if (fabs(a[i][k]) > best)
			{
				best = fabs(a[i][k]);
				p = i;
			}
		}

		if (!(best > MTL_MAT_TINY))
		{
			return 0;
		}

		for (j = 0; j < 8; j++)
		{
			s = a[k][j];
			a[k][j] = a[p][j];
			a[p][j] = s;
		}

		s = 1.0 / a[k][k];

		for (j = 0; j < 8; j++)
		{
			a[k][j] *= s;
		}

		for (i = 0; i < 4; i++)
		{
			if (i != k)
			{
				s = a[i][k];

				for (j = 0; j < 8; j++)
				{
					a[i][j] -= s * a[k][j];
				}
			}
		}
	}

	for (i = 0; i < 4; i++)
	{
		for (j = 0; j < 4; j++)
		{
			out[j * 4 + i] = (float)a[i][j + 4];
		}
	}

	return 1;
}

#endif /* MTL_MATRIX_H */
