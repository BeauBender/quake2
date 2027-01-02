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
 * The ripples of light on what lies under water (r_rt_caustics, TASK440),
 * in the Ray traced look: a pass over the direct light after it was
 * accumulated and smoothed and its brightness made (rmb_rtdir_fx_trace), so that the lines are
 * neither blurred nor leave a trail. The scene's side is rm_caustic.c, the
 * Metal back end's rmb_rtcaustic.m, the shader rm_rtcaustic.metal, and the
 * arithmetic common/mtl_caustic_math.h. It has no row in the effect table:
 * it is a part of the direct light, which calls it.
 *
 * =======================================================================
 */

#ifndef RM_CAUSTIC_H
#define RM_CAUSTIC_H

#include "rm_rtfx.h"
#include "../common/mtl_caustic_math.h"

#ifdef RM_LOCAL_H
void RM_Caustic_Init(void);

/* another map's buffers: the table of its water is made at the next view that asks for it */
void RM_Caustic_Map(void);

/* the view that the direct light traces next: with r_rt_caustics on and water in view its ripples to the back end, else none */
void RM_Caustic_View(const rm_view_t *view);
#endif

/* the map's water by triangle (mtl_ctc_word), n of them, copied; 0 when it cannot be kept, and then there is none */
int rmb_caustic_set_water(const unsigned *words, unsigned long n);

/* the next traced view's ripples (copied), NULL for none */
void rmb_caustic_set_view(const mtl_ctc_view_t *v);
void rmb_caustic_close(void);

#ifdef __OBJC__
/*
 * The light with the ripples in it, or light itself where this view has
 * none. was: the accumulated light, before its brightness was made; light:
 * the one that is shown (toned: rm_rtexp_tone's, else was itself).
 */
id<MTLTexture> rmb_caustic_light(rmb_rtfx_io_t *io, id<MTLTexture> was, id<MTLTexture> light, int toned);
#endif

#endif /* RM_CAUSTIC_H */
