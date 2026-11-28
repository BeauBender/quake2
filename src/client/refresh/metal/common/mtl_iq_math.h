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
 * The image-quality program's development outputs (TASK110 slice 3a,
 * docs/runbook/TASK110.md; docs/plans/metal-raytracing-design.md,
 * section 2, "Regions"), shared by rm_gbuf.metal's views and the host
 * test (tests/metal/rm_iqout_test.c):
 *
 * - the region view (r_rt_gbuffer_show 7): a pixel's region from the
 *   G-buffer's material id and the forward pass's mark in the stencil's
 *   high bits, drawn as the region's id times 40 in every channel;
 * - the linear depth view (r_rt_gbuffer_show 8): the distance from the
 *   eye in 1/16 units as a 24-bit code, its bytes in red, green, blue.
 *
 * Plain C99 and Metal Shading Language alike, as common/mtl_gbuf_math.h.
 * Every float guard is an integer test of the pattern (FIX219).
 *
 * =======================================================================
 */

#ifndef MTL_IQ_MATH_H
#define MTL_IQ_MATH_H

#include "mtl_rtp_math.h"   /* mtl_rtp_below1, mtl_rtt_nonneg, mtl_rtt_below, MTL_GB_MAT_* */

/*
 * The forward pass's marks: a code in the stencil's high four bits. The
 * low four are gl1's stencil shadows' (their test reads bit 1 and their
 * increment never leaves the low bits), so a mark leaves them alone.
 */
#define MTL_IQ_FWD_SHIFT 4u
#define MTL_IQ_FWD_MASK 0xf0u
#define MTL_IQ_FWD_NONE 0u      /* no forward draw, a stencil shadow, the screen blend */
#define MTL_IQ_FWD_OTHER 1u     /* particles, sprites, beams, flash blobs, translucent entities and surfaces */
#define MTL_IQ_FWD_WEAPON 2u    /* the RF_WEAPONMODEL entity */
#define MTL_IQ_FWD_WATER 3u     /* a translucent warped surface (water, slime, lava) */

/* the regions, each drawn as its id times MTL_IQ_LEVEL_STEP; 1 to 4 are the material ids */
#define MTL_IQ_REGION_NONE 0u
#define MTL_IQ_REGION_WORLD 1u
#define MTL_IQ_REGION_ALIAS 2u
#define MTL_IQ_REGION_WATER 3u
#define MTL_IQ_REGION_SKY 4u
#define MTL_IQ_REGION_FORWARD 5u
#define MTL_IQ_REGION_WEAPON 6u
#define MTL_IQ_LEVEL_STEP 40u

static inline unsigned
mtl_iq_region(unsigned material, unsigned stencil)
{
	(void)material;
	(void)stencil;
	return 0u;
}

static inline unsigned
mtl_iq_level(unsigned region)
{
	(void)region;
	return 0u;
}

#define MTL_IQ_DEPTH_UNIT 16.0f
#define MTL_IQ_DEPTH_NONE 0xffffffu
#define MTL_IQ_DEPTH_MAX 0xfffffeu

static inline unsigned
mtl_iq_depth_code(float d, float a, float b)
{
	(void)d;
	(void)a;
	(void)b;
	return 0u;
}

static inline unsigned
mtl_iq_depth_byte(unsigned code, int k)
{
	(void)code;
	(void)k;
	return 0u;
}

static inline double
mtl_iq_depth_units(unsigned code)
{
	(void)code;
	return 0.0;
}

#endif /* MTL_IQ_MATH_H */
