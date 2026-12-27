/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The bounds the renderers apply to a face before they use what the map
 * says about it (FIX17, defects D10 and D12 of
 * docs/audits/asset-loaders.md): the edges of a warped face, its light
 * samples, and the sample a light point reads. All four use the last two
 * (FIX477); for the edges ref_metal has a check of its own, in rm_warp.c.
 *
 * And the size of a face's light map, which all four compute alike
 * (Mod_TexRange, FIX475).
 *
 * =======================================================================
 */

#ifndef REF_SURFBOUNDS_H
#define REF_SURFBOUNDS_H

/* the most edges a warped face may have, and the most vertices of a piece of it that R_SubdividePolygon takes */
#define MOD_MAX_WARP_EDGES 60

/*
 * The most vertices one side of a cut can get. A side gets the p vertices
 * that are on it, and one more where an edge crosses the cut. Each edge
 * that crosses ends on both sides, and a vertex has two edges, so of n
 * vertices at most 2 * min(p, n - p) edges cross. That is p = n / 2 and
 * n crossings at the most, when the corners are on the two sides in turn:
 * 3 vertices for every 2. A cut leaves a convex face with n + 1 at most.
 */
#define MOD_MAX_WARP_SPLIT (MOD_MAX_WARP_EDGES * 3 / 2)

/* 1 when a warped face of numedges edges may be copied and cut */
static inline int
Mod_WarpEdgesOk(int numedges)
{
	return (numedges >= 3) && (numedges <= MOD_MAX_WARP_EDGES);
}

/*
 * A point's coordinate on a texture axis, in units: float, with each
 * product and each sum rounded by itself, in this order. That is how id's
 * light tool computed it for the stock maps. A compiler may fuse a product
 * and a sum into one rounding (clang does so by default on arm64), and
 * that moves a corner that lies on a sample line to the other side of it.
 * The volatile stores forbid it, whatever the compiler's flags are.
 */
static inline float
Mod_TexCoord(const float *point, const float *axis)
{
	volatile float sum, product;

	sum = point[0] * axis[0];
	product = point[1] * axis[1];
	sum = sum + product;
	product = point[2] * axis[2];
	sum = sum + product;
	sum = sum + axis[3];

	return sum;
}

/*
 * The range of a face's corners on a texture axis. A map does not say how
 * many light samples a face has: the light tool and the renderer both
 * compute it from this range, and where they do not agree the renderer
 * reads the face's light from the wrong places.
 */
static inline void
Mod_TexRange(const int *surfedges, int numedges, const medge_t *edges,
	const mvertex_t *vertexes, const float *axis, float *min, float *max)
{
	int i;

	/* far outside of what a short can hold, and a block number times 16 fits an int */
	*min = 1000000000;
	*max = -1000000000;

	for (i = 0; i < numedges; i++)
	{
		int e = surfedges[i];
		float val = Mod_TexCoord(vertexes[(e >= 0) ? edges[e].v[0] : edges[-e].v[1]].position, axis);

		if (val < *min)
		{
			*min = val;
		}

		if (val > *max)
		{
			*max = val;
		}
	}
}

/* a face's texturemins and extents: its range on both axes, out to whole blocks of 16 units */
static inline void
Mod_SurfaceExtents(const int *surfedges, int numedges, const medge_t *edges,
	const mvertex_t *vertexes, const mtexinfo_t *tex, short *texturemins, short *extents)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		float min, max;
		int bmin, bmax;

		Mod_TexRange(surfedges, numedges, edges, vertexes, tex->vecs[i], &min, &max);

		/*
		 * No tool writes a face without a finite range, and a map from
		 * a server can hold one: NaN leaves the range empty, and
		 * infinity or a coordinate beyond the start values leaves it
		 * open or upside down. It gets no size. A made-up one would
		 * drop the map in soft and can end the program in a renderer's
		 * light maps, and the ints below need not hold it.
		 */
		if (!((-1000000000 <= min) && (min <= max) && (max <= 1000000000)))
		{
			min = max = 0;
		}

		bmin = floor(min / 16);
		bmax = ceil(max / 16);

		texturemins[i] = bmin * 16;
		extents[i] = (bmax - bmin) * 16;
	}
}

/* the number of light styles a face has: the run up to the first 255, at most maxstyles */
static inline int
Mod_LightStyles(const unsigned char *styles, int maxstyles)
{
	int n;

	for (n = 0; n < maxstyles && styles[n] != 255; n++)
	{
	}

	return n;
}

/*
 * 1 when a face's samples lie inside the lighting lump: from the byte
 * offset ofs, nstyles runs of 3 * smax * tmax bytes, smax and tmax from
 * the extents (the size R_BuildLightMap and R_LightPoint read). lightlen
 * is the lump's length.
 */
static inline int
Mod_LightSamplesOk(long ofs, long extent0, long extent1, int nstyles, long lightlen)
{
	long long per;

	if ((ofs < 0) || (extent0 < 0) || (extent1 < 0) || (extent0 > 32767) || (extent1 > 32767) ||
		(nstyles < 0) || (lightlen < 0) || (ofs > lightlen))
	{
		return 0;
	}

	/* at most 2048 * 2048 * 3 * 4 bytes: no overflow in long long */
	per = (long long)((extent0 >> 4) + 1) * (long long)((extent1 >> 4) + 1) * 3;

	return per * nstyles <= (long long)(lightlen - ofs);
}

/*
 * A light tool and a renderer compute a face's extents from the same
 * numbers, but they need not round alike: float with the sum fused (clang
 * does that by itself), plain float, double, x87. Two such values of one
 * corner are far less than a block of 16 units apart, so if a corner is
 * on the edge of a block, one of the two may count the block beyond that
 * edge. That can happen at both ends of an axis: the renderer's extent is
 * up to 32 units larger than the one the samples were written for.
 */
#define MOD_LIGHT_SLACK 32

/*
 * What a renderer keeps behind the light data, all of it 0, for the
 * samples of such a face that it reads past the lump's end. A side of n
 * samples was written with n - 2, or with 1 where that is less, so for a
 * face of n by m samples a style can lack
 *
 *   n * m - (n - 2) * (m - 2) = 2 * n + 2 * m - 4
 *
 * samples (less when n or m is under 3; an extent that soft raises from 0
 * to 16 is n = 2, written with 1). The extents are shorts, so n and m are
 * at most 2048. That is 8188 samples of 3 bytes for each of 4 styles, for
 * a sky face of any size; a face that a compiler cut to 240 units has
 * 18 by 18 samples for 16 by 16 at most, 816 bytes.
 */
#define MOD_LIGHT_ROOM ((2 * 2048 + 2 * 2048 - 4) * 3 * 4)

/* the smallest extent the samples of a face can have been written for; a negative one stays negative */
static inline long
Mod_LeastExtent(long extent)
{
	if (extent < 0)
	{
		return extent;
	}

	return (extent > MOD_LIGHT_SLACK) ? extent - MOD_LIGHT_SLACK : 0;
}

typedef enum
{
	MOD_LIGHT_NONE,    /* the face gets no samples */
	MOD_LIGHT_SAMPLES, /* its samples are at its offset */
	MOD_LIGHT_OUTSIDE  /* no light tool wrote them there: refuse the map */
} modlight_t;

/*
 * What a face's light offset ofs is worth, with the extents the renderer
 * keeps. A face has its samples when the smallest run that a light tool
 * can have written for it lies inside the lump; the run that the renderer
 * has for it is then inside the lump and the MOD_LIGHT_ROOM bytes behind
 * it. A light map reads that run, and a light point reads one sample a
 * style of it, which Mod_LightCoords finds.
 *
 * A compiler that does not light a face need not mark it with -1, so
 * these are no fault of the map:
 *
 * - a map without a light pass has no lump, and qbsp3 leaves the offset 0
 *   and four styles 0;
 * - qrad3 leaves a sky face like that in a lit map, and qbsp3 cuts no sky
 *   face, so its run can be longer than the lump. It is drawn as the sky,
 *   without its light. One whose run fits keeps its samples: some tools
 *   do light it, for the models above it, and the light point reads it;
 * - nothing reads a warped face's samples.
 */
static inline modlight_t
Mod_LightRun(long ofs, int texflags, long extent0, long extent1,
	const unsigned char *styles, int maxstyles, long lightlen)
{
	if ((lightlen == 0) || (ofs == -1) || (texflags & SURF_WARP))
	{
		return MOD_LIGHT_NONE;
	}

	if (Mod_LightSamplesOk(ofs, Mod_LeastExtent(extent0), Mod_LeastExtent(extent1),
			Mod_LightStyles(styles, maxstyles), lightlen))
	{
		return MOD_LIGHT_SAMPLES;
	}

	return (texflags & SURF_SKY) ? MOD_LIGHT_NONE : MOD_LIGHT_OUTSIDE;
}

/*
 * 1 when the texture coordinate s, t is on a face with these texturemins
 * and extents; *ds and *dt are then its distance from the texturemins,
 * 0 to extents[0] and 0 to extents[1]. The coordinate comes from the
 * map's own numbers, so it need not fit an int (one that does not, a NaN
 * or an infinity is on no face), and its distance from a texturemins
 * below 0 need not either.
 */
static inline int
Mod_LightCoords(double s, double t, const short *texturemins, const short *extents, int *ds, int *dt)
{
	long long ls, lt;

	/* the truncation to int is defined for -2^31 - 1 < s < 2^31 (C99 6.3.1.4) */
	if (!(s > -2147483649.0 && s < 2147483648.0) || !(t > -2147483649.0 && t < 2147483648.0))
	{
		return 0;
	}

	ls = (long long)s - texturemins[0];
	lt = (long long)t - texturemins[1];

	if ((ls < 0) || (lt < 0) || (ls > extents[0]) || (lt > extents[1]))
	{
		return 0;
	}

	*ds = (int)ls;
	*dt = (int)lt;

	return 1;
}

#endif
