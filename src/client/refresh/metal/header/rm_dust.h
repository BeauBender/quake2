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
 * The dust in the air (r_rt_dust, TASK443): specks that drift in the light
 * in the air (r_rt_air, TASK426), and that air a little uneven. It has no
 * row in the effect table: it is a part of the air, which calls it, and is
 * nothing without it. The scene's side is rm_dust.c, the Metal back end's
 * rmb_dust.m, the shaders rm_dust.metal, and the arithmetic
 * common/mtl_dust_math.h.
 *
 * =======================================================================
 */

#ifndef RM_DUST_H
#define RM_DUST_H

#include "rm_rtfx.h"
#include "../common/mtl_rtair_math.h"
#include "../common/mtl_dust_math.h"

#ifdef RM_LOCAL_H
void RM_Dust_Init(void);

/*
 * For the view whose air is a: with r_rt_dust on, how uneven that air is
 * and at what time (a's haze and time), and the view's specks to the back
 * end; with it off a is left as it is and the back end has none.
 */
void RM_Dust_View(const rm_view_t *view, mtl_rta_view_t *a);
#endif

/* the specks of the next traced view (copied), NULL or 0 for none */
void rmb_dust_set_view(const mtl_dust_view_t *d, const mtl_dust_mote_t *motes, unsigned n);
void rmb_dust_close(void);

#ifdef __OBJC__
/* each speck's light, on the air's compute encoder with the scene, the lights and the view bound as rm_rta_trace reads them */
void rmb_dust_fx_light(id<MTLComputeCommandEncoder> ce);
/* the specks over the air's light, on the pass the air drew in; dv the view the air was traced with (rm_rtdir_view_t) */
void rmb_dust_fx_draw(rmb_rtfx_io_t *io, const void *dv);
/*
 * The same specks where that draw left them for after MetalFX's denoiser:
 * over the frame, whose rectangle rect the scaler has just written, hidden
 * by the small view's depth; (jx, jy) the scaler's jitter. Nothing when
 * none wait.
 */
void rmb_dust_fx_late(id<MTLTexture> frame, id<MTLTexture> depth, const float *rect, float jx, float jy);
#endif

#endif /* RM_DUST_H */
