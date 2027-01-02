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
 * The light seen in the air (r_rt_air, TASK426): its row in the effect
 * table (rm_rtfx.c), the scene's side in rm_rtairscene.c and the Metal
 * back end's in rmb_rtair.m, with the arithmetic in
 * common/mtl_rtair_math.h. It has no lights of its own: it reads the
 * direct light's (rmb_rtdir_frame), which under Enhanced are lent without
 * that pass tracing (RM_RTDir_Lend).
 *
 * =======================================================================
 */

#ifndef RM_RTAIR_H
#define RM_RTAIR_H

#include "rm_rtfx.h"
#include "../common/mtl_rtair_math.h"

#ifdef RM_LOCAL_H
void RM_RTAir_Init(const rmb_caps_t *caps);
void RM_RTAir_Shutdown(void);
int RM_RTAir_Wanted(void);
int RM_RTAir_Will(const refdef_t *fd);
void RM_RTAir_Frame(const refdef_t *fd, int scene_ready);
int RM_RTAir_Active(void);
int RM_RTAir_ShowOnly(void);    /* 0: it has no view of its own */
int RM_RTAir_ShowAsked(void);   /* 0, as ShowOnly */
void RM_RTAir_View(const rm_view_t *view);
#endif

/* the pipelines; 0 with err filled when they cannot be made */
int rmb_rtair_open(char *err, size_t errlen);
void rmb_rtair_close(void);

/*
 * The view the next G-buffer view's air is traced with, NULL for none. mvp
 * is this view's world to clip coordinates, vp its rectangle and eye its
 * place; the last one's are kept here and put in a, with keep 0 when the
 * picture starts anew (the first view, a view left out, a jump).
 */
void rmb_rtair_set_view(const mtl_rta_view_t *a, const float *mvp, const float *vp, const float *eye);

/* the table's rows: the trace after the models', and the light over the lit picture after the water's */
void rmb_rtair_fx_trace(rmb_rtfx_io_t *io);
void rmb_rtair_fx_post(rmb_rtfx_io_t *io);

#endif /* RM_RTAIR_H */
