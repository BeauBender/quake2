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
 * The player's own body in the traced scene (TASK448, r_rt_body): the
 * host's part of common/mtl_rtbody_math.h. The client hands the body and
 * its weapon over as the last entities of the list, with its own mark
 * (RM_RTBODY_RF_BODY) beside RF_VIEWERMODEL, after it has sorted the
 * others (CL_AddViewerBody). The
 * renderer takes them off the list before anything reads it
 * (RM_RT_BodyTake), so every draw, every count and the light level see
 * the list that they saw before; the traced scene alone takes them back.
 *
 * =======================================================================
 */

#ifndef RM_RTBODY_H
#define RM_RTBODY_H

#include <stddef.h>
#include <string.h>

#include "../common/mtl_rtbody_math.h"

/* shared.h's RF_VIEWERMODEL (rm_rtaoscene.c checks rm_rt.h's copy; this is the same number) */
#define RM_RTBODY_RF_VIEWERMODEL 0x2

/*
 * The client's mark on the body and its weapon (client.h's
 * CL_RF_VIEWERBODY, the same number): a server's render effects never
 * carry it, so an entity that a server flags RF_VIEWERMODEL is no body.
 */
#define RM_RTBODY_RF_BODY 0x40000000

/*
 * How many entities at the end of a list of n are the viewer's own: the
 * last ones that carry the client's mark, at most MTL_RTBODY_MAX. flags is the
 * first entity's flags, stride an entity's bytes. One further up the
 * list, behind another entity, is not counted: it is not the client's
 * tail, and no draw and no ray takes it (rm_alias_drawn's caller,
 * rm_rt_instances).
 */
static inline int
rm_rtbody_tail(const int *flags, size_t stride, long n)
{
	int k = 0;

	if (!flags || (stride < sizeof(int)))
	{
		return 0;
	}

	while ((k < MTL_RTBODY_MAX) && (n - k > 0) &&
		(*(const int *)(const void *)((const char *)flags + (size_t)(n - k - 1) * stride) & RM_RTBODY_RF_BODY))
	{
		k++;
	}

	return k;
}

/* the body's box, grown by MTL_RTBODY_REACH each way: the light of its own shot is one it carries (rm_rts_carried) */
static inline void
rm_rtbody_reach(float *mins, float *maxs)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		mins[i] -= MTL_RTBODY_REACH;
		maxs[i] += MTL_RTBODY_REACH;
	}
}

#endif /* RM_RTBODY_H */
