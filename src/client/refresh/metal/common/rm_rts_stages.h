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
 * The dlight shadows' pieces that both of their stages run (TASK262,
 * architecture review AR-18): one definition each, called by the
 * compute kernels and by the render stage's fragments (TASK61), so the
 * two stages cannot drift apart. rm_rts_lo_src: rm_rtshadow.metal's
 * rm_rts_trace_lo, rm_rts_temporal_lo and rm_rts_up, and
 * rm_rtshadow_rs.metal's rm_fragment_rts_lo_rs. rm_rts_px_words:
 * rm_rts_finish, rm_rts_lo_finish (which rm_rts_trace_lo and
 * rm_rts_temporal_lo call) and rm_rts_up, and the three fragments
 * (rm_fragment_resolve_rts_rs, rm_fragment_rts_lo_rs,
 * rm_fragment_resolve_rts_ao_rs). rm_rts_px_term: rm_rts_finish and
 * rm_rts_up, and the two resolve fragments. rm_rts_stage_px: the
 * fragments. Metal Shading Language only: it reads rm_rts_px,
 * rm_rts_light and rm_rts_shade, and rm_rtshadow.metal includes it behind
 * RM_RTS_TEMPORAL_TU, after rm_rts_shade, so the stock trace's unit
 * (rm_rts_trace and its resolve) holds none of it and its code is
 * main's. Each function keeps the arithmetic, and its order, of the
 * kernel it came from: the shaders build with fast math, and a reordered
 * sum can change a frame's bits.
 *
 * =======================================================================
 */

#ifndef RM_RTS_STAGES_H
#define RM_RTS_STAGES_H

#include "mtl_rtup_math.h"

/* rmb_rtshadow.m's rmb_rts_lo_t: the view's divisor (the view itself has no word to spare) */
struct rm_rts_lo
{
	uint div;
	uint pad[3];
};

static_assert(sizeof(rm_rts_lo) == 16, "rmb_rts_lo_t's 16 bytes");

/*
 * A fragment's pixel: the fragment position is the pixel centre, so its
 * truncation is the pixel a kernel's thread_position_in_grid names.
 */
static inline __attribute__((always_inline)) uint2
rm_rts_stage_px(float4 position)
{
	return uint2(position.xy);
}

/* the render-size pixel traced pixel px takes its G-buffer sample from (TASK157's layout) */
static inline __attribute__((always_inline)) uint2
rm_rts_lo_src(uint2 px, uint div, uint fw, uint fh)
{
	return uint2(mtl_rtup_src(px.x, div, fw), mtl_rtup_src(px.y, div, fh));
}

/*
 * A traced pixel's packed words (RT3's layout): x the four visibilities at
 * 8 bits each, y the light indices and the flags.
 */
static inline __attribute__((always_inline)) uint4
rm_rts_px_words(thread const rm_rts_px &s)
{
	const uint pidx = mtl_rts_pack_idx(s.top, s.flags), pvis = mtl_rts_pack_vis(s.vis[0], s.vis[1], s.vis[2], s.vis[3]);

	return uint4(pvis, pidx, 0, 0);
}

/*
 * A traced pixel's term from its packed words w (rm_rts_px_words): each
 * light's add, times its visibility where traced (1 past the four).
 * rm_rts_trace makes the stock term the same way (tests/check-ref-metal.sh
 * holds rm_rts_shade, this and rm_rts_finish to the stock kernel's code,
 * in its order).
 */
static inline __attribute__((always_inline)) float3
rm_rts_px_term(thread const rm_rts_px &s, uint4 w, constant rm_rts_light *lights)
{
	const uint pidx = w.y, pvis = w.x;
	float3 t = float3(0.0f);

	for (uint i = 0; i < s.nl; i++)
	{
		if (s.adds[i] > 0.0f)
		{
			t += mtl_rts_light_vis(pidx, pvis, i) * s.adds[i] * lights[i].color.rgb;
		}
	}

	return t;
}

#endif
