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
 * The arithmetic of the dust in the air (r_rt_dust, TASK443) that
 * rm_dust.c, rm_dust.metal, rm_rtair.metal, the back end (rmb_dust.m) and
 * tests/metal/rm_dust_test.c share: where the specks are, how wide and how
 * bright one is drawn, and how uneven the haze is.
 *
 * Nothing is stored and nothing is simulated. The world is a grid of
 * cells that drifts with a slow wind; each cell has one speck, whose
 * place is a hash of the cell and a slow wander by the time. So the same
 * place and time give the same specks, in a demo as in a game, and the
 * game module, the network and a savegame know nothing of them.
 *
 * Plain C99 and Metal Shading Language alike but for the list of a view
 * at the end, which takes pointers and is the host's alone.
 *
 * =======================================================================
 */

#ifndef MTL_DUST_MATH_H
#define MTL_DUST_MATH_H

#include "mtl_shader_math.h"   /* MTL_SQRT, MTL_FLOOR, MTL_SIN */
#include "mtl_detail_math.h"   /* mtl_detail_hash: the shaders hold one copy of it */

/*
 * The side of a cell of the grid, with one speck in it. There are two
 * grids, one within the other: a fine one about the eye, and a coarse one
 * that reaches across a room, so that a shaft at its far side has specks
 * too, fewer of them.
 */
#define MTL_DUST_CELL 16.0f
#define MTL_DUST_CELL_FAR 40.0f
#define MTL_DUST_LEVELS 2u

/* the cells looked at on each side of the eye's, on each axis */
#define MTL_DUST_HALF 12

/* the most specks of one view, whatever the view */
#define MTL_DUST_MAX 6144u

/* no speck is drawn nearer to the eye than this, and none further than that (the coarse grid's end: mtl_dust_far) */
#define MTL_DUST_NEAR 14.0f
#define MTL_DUST_FAR 440.0f

/* at this distance a speck has half of its light: the far ones are a shimmer, the near ones are seen one by one */
#define MTL_DUST_DIM 260.0f

/* an eye further than this from the world's middle has no dust: no map reaches there */
#define MTL_DUST_WORLD 65536.0f

/* the time starts anew here (more than eleven days), where a float no longer tells two frames apart */
#define MTL_DUST_TIME_MAX 1.0e6f

/* the wind the grid drifts with, units a second: sideways, and sinking a little */
#define MTL_DUST_WIND_X 0.9f
#define MTL_DUST_WIND_Y 0.5f
#define MTL_DUST_WIND_Z (-0.35f)

/* a speck's own wander about its place: two turns on each axis, a wide slow one and a small quicker one */
#define MTL_DUST_A1 5.0f
#define MTL_DUST_W1 0.12f
#define MTL_DUST_A2 0.8f
#define MTL_DUST_W2 0.8f

/* more than the wind and the wander together can come to, units a second */
#define MTL_DUST_SPEED 3.3f

/* a speck's radius in the world's units: from 0.4 of this to twice it, most of them small */
#define MTL_DUST_RADIUS 0.06f

/* the least width a speck is drawn with, in pixels, and the most, as a share of the picture's height (8 at 2880) */
#define MTL_DUST_FINE 1.5f
#define MTL_DUST_WIDE (1.0f / 360.0f)
/* the least width of a speck as a share of the picture's height: 1.5 pixels of 720 rows, 3 of 1440, 6 of 2880 */
#define MTL_DUST_THIN (1.0f / 480.0f)

/* nearer than this a speck is out of focus, and by how much for its nearness */
#define MTL_DUST_FOCUS 90.0f
#define MTL_DUST_LENS 0.14f

/* how much thicker and thinner than the even air the haze gets, and the sizes and the speed of its clouds */
#define MTL_DUST_HAZE 0.45f
#define MTL_DUST_CLOUD 170.0f
#define MTL_DUST_WISP 61.0f
#define MTL_DUST_FLOW 9.0f

/* a speck this near before a wall is drawn by half, and not at all in it */
#define MTL_DUST_SOFT 6.0f

/* how often a speck asks the air's light at its place, each time one light by its weight and the sun */
#define MTL_DUST_ASKS 4u

/*
 * The air's light at which a speck shows half of what it can, in the
 * lightmap's units, and what the sun's light in a shaft counts for beside
 * the lamps'. Below the knee a speck fades with the square of the light:
 * the faint light that fills a room shows next to none, a shaft all.
 */
#define MTL_DUST_KNEE 0.5f
#define MTL_DUST_SUN 0.1f

/* how far a speck's colour goes from its light's toward grey: dust is pale, and an orange one would be a spark */
#define MTL_DUST_PALE 0.55f

/* what the brightest speck shows of that light before r_rt_dust_strength: more than all of it, so that the common small one is seen */
#define MTL_DUST_SHOW 1.6f

/* r_rt_dust_strength's end */
#define MTL_DUST_STRENGTH_MAX 8.0f

/* a speck: where it is; seed is its grid (0 the fine one, 1 the coarse) and after the point a number of its own, which its size and its glint come from */
typedef struct
{
	float x, y, z, seed;
} mtl_dust_mote_t;

/* the view that rm_dust.metal reads, beside the direct light's own (rm_rtdir_view_t) */
typedef struct
{
	float mvp[16];      /* world to clip coordinates, column-major */
	float target[2];    /* the colour target's size in pixels */
	float focal;        /* the picture's focal length in its own pixels */
	float height;       /* the picture's height in its own pixels */
	float time;
	float strength;     /* r_rt_dust_strength, held, times MTL_DUST_SHOW: the host multiplies, see rm_dust.c */
	unsigned count;     /* the specks of this view */
	float scale;        /* the size the view is drawn at beside the picture's: 1, or less under a scaler */
	float cool;         /* mtl_rta_view_t's: the share of its warmth that the sun's light in the air loses (TASK446) */
	/* after the scaler (mtl_dust_late); all 0 where the specks are drawn into the view itself */
	float deep;         /* the depth's pixels to one of the target's */
	float from[2];      /* where the view's first pixel is in the depth */
	float off[2];       /* what puts a speck where it is without the scaler's jitter, in the target's pixels */
} mtl_dust_view_t;

#ifdef __METAL_VERSION__
static_assert(sizeof(mtl_dust_view_t) == 120, "mtl_dust_view_t's 120 bytes");
static_assert(sizeof(mtl_dust_mote_t) == 16, "mtl_dust_mote_t's 16 bytes");
#else
_Static_assert(sizeof(mtl_dust_view_t) == 120, "mtl_dust_view_t's 120 bytes");
_Static_assert(sizeof(mtl_dust_mote_t) == 16, "mtl_dust_mote_t's 16 bytes");
#endif

/* v between 0 and 1; 0 for a value that is not a number */
static inline float
mtl_dust_01(float v)
{
	return !(v > 0.0f) ? 0.0f : ((v < 1.0f) ? v : 1.0f);
}

/* r_rt_dust_strength as it is used */
static inline float
mtl_dust_strength(float v)
{
	return !(v > 0.0f) ? 0.0f : ((v < MTL_DUST_STRENGTH_MAX) ? v : MTL_DUST_STRENGTH_MAX);
}

/* an integer's hash: the wall detail's, so that the shaders hold one copy of it */
static inline unsigned
mtl_dust_hash(unsigned h)
{
	return mtl_detail_hash(h);
}

/* a cell's own number */
static inline unsigned
mtl_dust_cell(int x, int y, int z)
{
	return mtl_dust_hash((unsigned)x * 0x9e3779b1u ^ mtl_dust_hash((unsigned)y * 0x85ebca77u ^ mtl_dust_hash((unsigned)z * 0xc2b2ae3du + 0x27d4eb2fu)));
}

/* the k-th number in [0, 1) of a cell */
static inline float
mtl_dust_unit(unsigned h, unsigned k)
{
	return (float)(mtl_dust_hash(h + k * 0x9e3779b9u) >> 8) * (1.0f / 16777216.0f);
}

/* how far a cell's speck is from its place on one axis at a time */
static inline float
mtl_dust_wander(unsigned h, unsigned axis, float time)
{
	const float w1 = MTL_DUST_W1 * (0.35f + 0.65f * mtl_dust_unit(h, 3u + axis));
	const float w2 = MTL_DUST_W2 * (0.4f + 0.6f * mtl_dust_unit(h, 6u + axis));

	return MTL_DUST_A1 * MTL_SIN(w1 * time + 6.2831853f * mtl_dust_unit(h, 9u + axis)) +
		MTL_DUST_A2 * MTL_SIN(w2 * time + 6.2831853f * mtl_dust_unit(h, 12u + axis));
}

/*
 * The least width a speck is drawn with in a picture of this height, in
 * its pixels: its share of the picture, and never under MTL_DUST_FINE. A
 * least width in pixels alone makes the specks of a large picture too
 * fine to see: at 1440 rows a speck of 1.5 pixels has a quarter of the
 * light that it has at 720.
 */
static inline float
mtl_dust_fine(float height)
{
	const float f = MTL_DUST_THIN * height;

	return (f > MTL_DUST_FINE) ? f : MTL_DUST_FINE;
}

/* the side of a cell of a grid, and how far from the eye its specks are drawn */
static inline float
mtl_dust_side(unsigned level)
{
	return level ? MTL_DUST_CELL_FAR : MTL_DUST_CELL;
}

static inline float
mtl_dust_far(unsigned level)
{
	return mtl_dust_side(level) * (float)(MTL_DUST_HALF - 1);
}

/* the speck of a cell of a drifting grid at a time, in the world */
static inline mtl_dust_mote_t
mtl_dust_at(unsigned level, int cx, int cy, int cz, float time)
{
	const unsigned h = mtl_dust_hash(mtl_dust_cell(cx, cy, cz) + level * 0x68bc21ebu);
	const float side = mtl_dust_side(level);
	mtl_dust_mote_t m;

	m.x = ((float)cx + mtl_dust_unit(h, 0u)) * side + MTL_DUST_WIND_X * time + mtl_dust_wander(h, 0u, time);
	m.y = ((float)cy + mtl_dust_unit(h, 1u)) * side + MTL_DUST_WIND_Y * time + mtl_dust_wander(h, 1u, time);
	m.z = ((float)cz + mtl_dust_unit(h, 2u)) * side + MTL_DUST_WIND_Z * time + mtl_dust_wander(h, 2u, time);
	m.seed = (float)level + 0.999f * mtl_dust_unit(h, 15u);
	return m;
}

/*
 * How much of a speck at dist from the eye is drawn, far its grid's end
 * (mtl_dust_far): none up to MTL_DUST_NEAR and from far on, all of it
 * between, and no step anywhere, so that one that comes nearer, or leaves
 * the grid, does not pop.
 */
static inline float
mtl_dust_fade(float dist, float far)
{
	const float a = mtl_dust_01((dist - MTL_DUST_NEAR) / MTL_DUST_NEAR);
	const float b = mtl_dust_01((far - dist) / (0.3f * far));

	return a * a * (3.0f - 2.0f * a) * b * b * (3.0f - 2.0f * b);
}

/* the share of its light a speck at dist has left: all of it before the eye, half at MTL_DUST_DIM */
static inline float
mtl_dust_dim(float dist)
{
	const float k = dist / MTL_DUST_DIM;

	return 1.0f / (1.0f + k * k);
}

/* a speck's radius in the world from its number: most are small, a few large */
static inline float
mtl_dust_radius(float seed)
{
	const float s = mtl_dust_01(seed), q = mtl_dust_01(s * s);

	/*
	 * 0.4 to 2 of MTL_DUST_RADIUS by the fourth power of s. The square and
	 * the sum are each held to [0, 1] once more, which changes no value:
	 * the shader compiler takes a constant factor beside a sum into the sum
	 * itself (the 2 of mtl_dust_sharp into this one), and what it writes
	 * then is marked as knowing no NaN, which tests/check-ref-metal.sh
	 * refuses in the library. It takes nothing through a limit.
	 */
	return mtl_dust_01((MTL_DUST_RADIUS * 0.4f) + (q * q) * (MTL_DUST_RADIUS * 1.6f));
}

/* the width in pixels of a speck of radius r at dist in focus, focal the picture's focal length in pixels */
static inline float
mtl_dust_sharp(float r, float dist, float focal)
{
	return 2.0f * r * focal / dist;
}

/* by how many pixels a speck at dist is wider for being out of focus: 0 from MTL_DUST_FOCUS on */
static inline float
mtl_dust_blur(float dist, float focal)
{
	const float k = 1.0f / dist - 1.0f / MTL_DUST_FOCUS;

	return (k > 0.0f) ? MTL_DUST_LENS * focal * k : 0.0f;
}

/*
 * The width in pixels a speck is drawn with in a picture of this height:
 * never under mtl_dust_fine, and never over MTL_DUST_WIDE of the height,
 * so that none is taken for a shot, a spark or an item.
 */
static inline float
mtl_dust_width(float r, float dist, float focal, float height)
{
	const float d = mtl_dust_sharp(r, dist, focal) + mtl_dust_blur(dist, focal);
	const float wide = MTL_DUST_WIDE * height, fine = mtl_dust_fine(height);
	const float most = (wide > fine) ? wide : fine;
	const float e = (d > fine) ? d : fine;

	return (e > most) ? most : e;
}

/*
 * The share of its light that each pixel of a speck has. In focus it is a
 * glint, as bright as it is however small; out of focus its light is
 * spread over the width it is drawn with, so a near one is wide and faint.
 */
static inline float
mtl_dust_energy(float sharp, float width, float fine)
{
	const float k = mtl_dust_01(((sharp > fine) ? sharp : fine) / width);

	return k * MTL_SQRT(k);
}

/*
 * What a speck shows of the air's light at its place (its brightest
 * channel, in the lightmap's units), 0 to 1: a half at MTL_DUST_KNEE and
 * never past 1. From the knee up it is the curve of a beam and of a lamp's
 * glow, which show their specks. Below the knee it falls with the eighth
 * power of the light: the faint light that fills a room shows next to no
 * speck (a hundred-and-sixtieth of the knee's at half its light), or the
 * specks before a dark wall read as stars. Measured in base1: the dim air
 * of its hall has 0.25 to 0.5 at a speck, the beam of its window room 0.5
 * to 2, a dark room less than 0.25.
 * It is held before the speck's own share is taken, so that in the
 * brightest shaft they still differ and are no field of equal stars.
 */
static inline float
mtl_dust_tone(float v)
{
	const float q = (!(v > 0.0f) ? 0.0f : ((v < 1.0e6f) ? v : 1.0e6f)) / MTL_DUST_KNEE;
	const float q2 = q * q;
	const float g = (q2 < 1.0f) ? q2 : 1.0f;

	return q2 / (1.0f + q2) * (g * g * g);
}

/* what a speck's size gives it of light, from its number: a large one catches more */
static inline float
mtl_dust_catch(float seed)
{
	const float s = mtl_dust_01(seed);

	return 0.25f + 0.75f * s * s;
}

/*
 * The width a speck is drawn with in the pixels of a view that is drawn
 * at scale of the picture's size (MetalFX): the same share of the picture,
 * but never under MTL_DUST_FINE of the view's own pixels.
 */
static inline float
mtl_dust_drawn(float width, float scale)
{
	const float w = width * scale;

	return (w > MTL_DUST_FINE) ? w : MTL_DUST_FINE;
}

/*
 * The share of its light each pixel keeps where a speck is drawn wider
 * than it is, its light spread over that width: at half the size a fine
 * speck is twice as wide in the picture and has a quarter of the light in
 * each pixel. Without this a scaled view shows fat white specks: snow.
 */
static inline float
mtl_dust_spread(float width, float scale, float drawn)
{
	const float k = mtl_dust_01(width * scale / drawn);

	return k * k;
}

/* x without its whole part */
static inline float
mtl_dust_fract(float x)
{
	return x - MTL_FLOOR(x);
}

/* a speck glints as it turns: between 0.3 and 1 of its light, slowly, each in its own time */
static inline float
mtl_dust_glint(float seed, float time)
{
	return 0.65f + 0.35f * MTL_SIN(time * (0.6f + 1.4f * mtl_dust_fract(seed * 7.31f)) + 6.2831853f * mtl_dust_fract(seed * 13.7f));
}

/* a number in [0, 1) at a corner of the haze's grid */
static inline float
mtl_dust_corner(int x, int y, int z)
{
	return (float)(mtl_dust_hash((unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u) >> 8) * (1.0f / 16777216.0f);
}

/* a soft noise in [0, 1) with the mean a half, one cloud to a unit */
static inline float
mtl_dust_noise(float x, float y, float z)
{
	const float fx = MTL_FLOOR(x), fy = MTL_FLOOR(y), fz = MTL_FLOOR(z);
	const int ix = (int)fx, iy = (int)fy, iz = (int)fz;
	const float ax = x - fx, ay = y - fy, az = z - fz;
	const float tx = ax * ax * (3.0f - 2.0f * ax), ty = ay * ay * (3.0f - 2.0f * ay), tz = az * az * (3.0f - 2.0f * az);
	const float a = mtl_dust_corner(ix, iy, iz) + tx * (mtl_dust_corner(ix + 1, iy, iz) - mtl_dust_corner(ix, iy, iz));
	const float b = mtl_dust_corner(ix, iy + 1, iz) + tx * (mtl_dust_corner(ix + 1, iy + 1, iz) - mtl_dust_corner(ix, iy + 1, iz));
	const float c = mtl_dust_corner(ix, iy, iz + 1) + tx * (mtl_dust_corner(ix + 1, iy, iz + 1) - mtl_dust_corner(ix, iy, iz + 1));
	const float d = mtl_dust_corner(ix, iy + 1, iz + 1) + tx * (mtl_dust_corner(ix + 1, iy + 1, iz + 1) - mtl_dust_corner(ix, iy + 1, iz + 1));
	const float e = a + ty * (b - a), f = c + ty * (d - c);

	return e + tz * (f - e);
}

/*
 * How thick the air at a place is at a time beside the even air: between
 * 1 - amount and 1 + amount, 1 in the mean, so the haze is no brighter for
 * it; wide clouds and smaller wisps in them, which drift with the wind.
 * Exactly 1 at amount 0.
 */
static inline float
mtl_dust_haze(float x, float y, float z, float time, float amount)
{
	const float fx = x - MTL_DUST_FLOW * MTL_DUST_WIND_X * time, fy = y - MTL_DUST_FLOW * MTL_DUST_WIND_Y * time;
	const float fz = z - MTL_DUST_FLOW * MTL_DUST_WIND_Z * time;
	const float a = mtl_dust_noise(fx / MTL_DUST_CLOUD, fy / MTL_DUST_CLOUD, fz / MTL_DUST_CLOUD);
	const float b = mtl_dust_noise(fx / MTL_DUST_WISP + 31.7f, fy / MTL_DUST_WISP + 11.3f, fz / MTL_DUST_WISP + 5.9f);

	return 1.0f + amount * (1.3f * (a - 0.5f) + 0.7f * (b - 0.5f));
}

#ifndef __METAL_VERSION__

/*
 * d and vp, the rectangle of the view that the specks were lit for, made
 * ready to draw them after the scaler, over the picture at its own size:
 * rect is that picture's rectangle (x, y, width, height), (jx, jy) the
 * jitter the view was drawn with, in its pixels, +x right and +y down. The
 * depth stays the view's. 0, and nothing changed, for an empty rectangle.
 */
static inline int
mtl_dust_late(mtl_dust_view_t *d, float *vp, const float *rect, float jx, float jy)
{
	const float k = (rect[3] > 0.0f) ? vp[3] / rect[3] : 0.0f;
	int i;

	if (!(k > 0.0f))
	{
		return 0;
	}

	d->deep = k;
	d->from[0] = vp[0] + jx;
	d->from[1] = vp[1] + jy;
	d->off[0] = -jx / k;
	d->off[1] = -jy / k;
	d->scale /= k;

	for (i = 0; i < 4; i++)
	{
		vp[i] = rect[i];
	}

	return 1;
}

/* 1 where p (three floats) is no place for a speck: in a wall's solid, in water */
typedef int (*mtl_dust_solid_t)(const float *p, void *ctx);

/*
 * The specks of a view into out, at most max of them (the renderer's max
 * is MTL_DUST_MAX), and their number: those of the cells about the eye
 * that are between MTL_DUST_NEAR and MTL_DUST_FAR from it, within the cone
 * about fwd (a unit vector) whose half angle has the cosine cosang, and
 * not where solid says 1 (NULL: nowhere). The same eye, way and time give
 * the same list; a speck is where it is whoever looks, so a step or a turn
 * of the eye moves none. No speck for an eye that is nowhere.
 */
static inline unsigned
mtl_dust_list(const float *eye, const float *fwd, float cosang, float time, mtl_dust_solid_t solid, void *ctx,
		mtl_dust_mote_t *out, unsigned max)
{
	float wind[3];
	unsigned n = 0, level;
	int c[3], x, y, z, i;

	if (!(time >= 0.0f) || !(time < MTL_DUST_TIME_MAX))
	{
		time = 0.0f;
	}

	wind[0] = MTL_DUST_WIND_X * time;
	wind[1] = MTL_DUST_WIND_Y * time;
	wind[2] = MTL_DUST_WIND_Z * time;

	for (i = 0; i < 3; i++)
	{
		if (!(eye[i] > -MTL_DUST_WORLD) || !(eye[i] < MTL_DUST_WORLD))
		{
			return 0;
		}
	}

	/* the fine grid first: should the limit cut, it cuts the far specks */
	for (level = 0; level < MTL_DUST_LEVELS; level++)
	{
		const float side = mtl_dust_side(level), far = mtl_dust_far(level);
		/* a cell's middle is no further from its speck than this: half of its diagonal, and the wander */
		const float slack = 0.87f * side + 1.74f * (MTL_DUST_A1 + MTL_DUST_A2);

		for (i = 0; i < 3; i++)
		{
			c[i] = (int)MTL_FLOOR((eye[i] - wind[i]) / side);
		}

		for (z = c[2] - MTL_DUST_HALF; z <= c[2] + MTL_DUST_HALF; z++)
		{
			for (y = c[1] - MTL_DUST_HALF; y <= c[1] + MTL_DUST_HALF; y++)
			{
				for (x = c[0] - MTL_DUST_HALF; x <= c[0] + MTL_DUST_HALF; x++)
				{
					/* the cell's middle first: most cells are behind the eye or too far, and need no more */
					const float mx = ((float)x + 0.5f) * side + wind[0] - eye[0];
					const float my = ((float)y + 0.5f) * side + wind[1] - eye[1];
					const float mz = ((float)z + 0.5f) * side + wind[2] - eye[2];
					const float ml = MTL_SQRT(mx * mx + my * my + mz * mz);
					mtl_dust_mote_t m;
					float p[3], d[3], dist;

					if ((ml > far + slack) || (mx * fwd[0] + my * fwd[1] + mz * fwd[2] < cosang * ml - 2.0f * slack))
					{
						continue;
					}

					if (n >= max)
					{
						return n;
					}

					m = mtl_dust_at(level, x, y, z, time);
					p[0] = m.x;
					p[1] = m.y;
					p[2] = m.z;
					d[0] = p[0] - eye[0];
					d[1] = p[1] - eye[1];
					d[2] = p[2] - eye[2];
					dist = MTL_SQRT(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);

					if (!(dist > MTL_DUST_NEAR) || !(dist < far) || (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2] < cosang * dist))
					{
						continue;
					}

					if (solid && solid(p, ctx))
					{
						continue;
					}

					out[n++] = m;
				}
			}
		}
	}

	return n;
}

#endif /* !__METAL_VERSION__ */

#endif
