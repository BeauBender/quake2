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
 * TASK61 slice 4: the dlight shadows' counts from the fragment stage, for
 * r_rt_stats 2 and the settings optimizer's hint of a render-stage view.
 * Included by rm_rtshadow_rs.metal and rm_rtao_rs.metal after
 * rm_rtshadow.metal (rm_rts_px); the stock units do not include it.
 *
 * rm_rts_rs_count adds a fragment's pixel to the frame's counts as
 * rm_rts_finish and rm_rts_lo_finish add a kernel's: in range, traced,
 * shadowed and rays (the shadow rays and the primary ones), one atomic
 * each per SIMD group. tests/check-ref-metal.sh pins its sums and adds to
 * rm_rts_finish's line for line. A fragment's SIMD group may hold helper
 * lanes (a quad's pixels past the target's edge), whose device writes are
 * dropped: such a lane counts 0 and never adds the group's sums, which
 * the first lane that is not one adds. A caller calls it where the kernel
 * counts a pixel (a world pixel of the resolve; every pixel of the pass at
 * the effect size), so a lane outside that branch, or one discarded,
 * takes no part.
 *
 * =======================================================================
 */

#ifndef RM_RTSHADOW_RS_COUNT_H
#define RM_RTSHADOW_RS_COUNT_H

static void
rm_rts_rs_count(thread const rm_rts_px &s, device atomic_uint *counts)
{
	const bool live = !simd_is_helper_thread();
	const uint before = simd_prefix_exclusive_sum(live ? 1u : 0u);
	const uint flags = live ? s.flags : 0u, rays = live ? s.rays : 0u, primary = live ? s.primary : 0u;

	/* the frame's counts, one atomic per SIMD group (rays: the shadow rays and the primary ones) */
	{
		const uint c_in = simd_sum((flags & MTL_RTS_IN_RANGE) ? 1u : 0u);
		const uint c_tr = simd_sum(rays ? 1u : 0u);
		const uint c_sh = simd_sum((flags & MTL_RTS_SHADOWED) ? 1u : 0u);
		const uint c_ry = simd_sum(rays + primary);

		if (live && (before == 0u))
		{
			atomic_fetch_add_explicit(&counts[0], c_in, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[1], c_tr, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[2], c_sh, memory_order_relaxed);
			atomic_fetch_add_explicit(&counts[3], c_ry, memory_order_relaxed);
		}
	}
}

#endif
