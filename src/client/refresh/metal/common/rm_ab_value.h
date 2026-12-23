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
 * The one parser of the A/B harness's B side (TASK195, FIX270): r_rt_ab is
 * empty for A or "<label>|name=value;name=value;..." for B (the client's
 * rt_ab writes it, rtpreset.c). ref_metal (rm_rtgate.c: rm_ab_value, which
 * RM_Effect in rm_main.c reads) and the client's video menu
 * (src/client/menu/vidrules.c: VidRules_AOOn, which greys the AO trace-size
 * and rays lists) both read it here. Header-only: static inline code
 * compiled into each module on its own, so neither links a symbol of the
 * other and no module API changes. No Metal, no SDL, no engine state.
 * tests/metal/rm_rtgate_test.c holds rm_ab_value to this copy,
 * tests/metal/rm_reader_parity_test.c the menu to the renderer, and
 * tests/check-ref-metal.sh refuses the usual splits by hand under
 * src/client/menu/ (FIX419; its segment 10.291 names them).
 *
 * =======================================================================
 */

#ifndef RM_AB_VALUE_H
#define RM_AB_VALUE_H

#include <stddef.h>
#include <string.h>

/* the longest B value a reader takes is RM_AB_MAXVALUE - 1 characters; a longer one leaves the user's value */
#define RM_AB_MAXVALUE 64

/* FIX419: the '|' that ends spec's label, before its pairs; NULL is A: no spec, an empty one or one without a '|' */
static inline const char *
rm_ab_bar(const char *spec)
{
	return spec ? strchr(spec, '|') : NULL;
}

/*
 * Copies the B value of the cvar name into out and returns 1 when spec is
 * a B side that holds it and the value fits in len (with its '\0'), else 0
 * and the user's value stands. A spec with no '|', a pair without its '='
 * or its ';', or a name that only begins like name, gives 0.
 */
static inline int
rm_ab_lookup(const char *spec, const char *name, char *out, size_t len)
{
	const char *p = rm_ab_bar(spec);
	const size_t nlen = name ? strlen(name) : 0;

	if (!p || !nlen || !out || !len)
	{
		return 0;
	}

	for (p++; *p; )
	{
		const char *eq = strchr(p, '=');
		const char *end = strchr(p, ';');

		if (!eq || !end || eq > end)
		{
			return 0;   /* not a B side the harness wrote */
		}

		if (((size_t)(eq - p) == nlen) && !strncmp(p, name, nlen))
		{
			const size_t vlen = (size_t)(end - eq - 1);

			if (vlen >= len)
			{
				return 0;
			}

			memcpy(out, eq + 1, vlen);
			out[vlen] = '\0';

			return 1;
		}

		p = end + 1;
	}

	return 0;
}

#endif
