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
 * The player's own body in the traced scene of the Ray traced look
 * (TASK448, r_rt_body; docs/runbook/TASK448.md): which rays meet it. The
 * kernels (rm_rtdir.metal, rm_rtmodel.metal, rm_rtwater.metal), the back
 * end (rmb_rt.m) and the host test (tests/metal/rm_rtbody_test.c) share
 * it. Plain C99 and Metal Shading Language alike.
 *
 * The eye stands inside the body, so a ray that starts at the eye, or
 * that shades what the eye holds, must never meet it. The body's instance
 * therefore carries none of the bits of the other instances
 * (MTL_RTS_MASK_OTHER and _CARRIER, MTL_RTAO_MASK, MTL_RTW_MASK and
 * _MASK_MAP): every ray of before passes it. It carries two bits of its
 * own, and a ray meets it only when it asks for one of them:
 *
 * - MTL_RTBODY_MASK_MIRROR, from level 1: the rays of a mirror (the
 *   water's reflection, polished metal);
 * - MTL_RTBODY_MASK_SHADOW, from level 2: the shadow rays of the lamps
 *   and the sun at a pixel of the world or of another model.
 *
 * With the level 0 there is no such instance, and a ray that asks for a
 * bit no instance carries meets what it met without the bit.
 *
 * =======================================================================
 */

#ifndef MTL_RTBODY_MATH_H
#define MTL_RTBODY_MATH_H

#define MTL_RTBODY_MASK_MIRROR 0x40u
#define MTL_RTBODY_MASK_SHADOW 0x80u

/* the body and the weapon it carries: the most instances of the viewer's own */
#define MTL_RTBODY_MAX 2

/*
 * A moving light this near the body's box is the body's own (the flash
 * of its shot stands 18 units before and 16 beside the player's place,
 * and the server's place lags the eye's by up to a frame's run): its rays
 * pass the body, as they pass any model that carries a light.
 */
#define MTL_RTBODY_REACH 40.0f

/* r_rt_body's level: 0 none, 1 in mirrors, 2 its shadow too; rt 1 under the Ray traced look alone. Not a number: 0 */
static inline unsigned
mtl_rtbody_level(float v, unsigned rt)
{
	return (rt && (v >= 1.0f)) ? ((v >= 2.0f) ? 2u : 1u) : 0u;
}

/* the mask of the body's instance at a level: no bit of any other instance */
static inline unsigned
mtl_rtbody_inst_mask(unsigned level)
{
	return (level >= 2u) ? (MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW) :
		((level == 1u) ? MTL_RTBODY_MASK_MIRROR : 0u);
}

/*
 * The mask of a mirror's walk in a frame whose table of hits has rows
 * (mask, then what the water's rays meet): models 1 when the models have
 * rows (r_rt_mirror_models). With rows for the body alone it is what the
 * walk met before the body had one (narrow): a model without a row is met
 * or passed as it was, so an explosion's ball is passed and is no black
 * shape in the mirror.
 */
static inline unsigned
mtl_rtbody_walk(unsigned mask, unsigned models, unsigned narrow)
{
	return models ? mask : narrow;
}

/* a mirror's ray: what it met before (mask), and the body */
static inline unsigned
mtl_rtbody_mirror_ray(unsigned mask)
{
	return mask | MTL_RTBODY_MASK_MIRROR;
}

/* a shadow ray: what it met before, and the body; own 1 at a pixel of the weapon in the hand, which the body never shades */
static inline unsigned
mtl_rtbody_shadow_ray(unsigned mask, unsigned own)
{
	return own ? mask : (mask | MTL_RTBODY_MASK_SHADOW);
}

#endif /* MTL_RTBODY_MATH_H */
