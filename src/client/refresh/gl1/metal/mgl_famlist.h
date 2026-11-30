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
 * The append of mgl_layer.m's GPU family list (FIX251), apart from Metal
 * so that the host test (tests/metal/mgl_host_test.c) reaches it. It adds
 * one name, with its separating space, only if the whole name and the
 * terminator fit in the buffer, and otherwise leaves the list as it is:
 * the running length never passes len - 1, so a table that grows past the
 * buffer drops its last names and never writes out of bounds.
 *
 * =======================================================================
 */

#ifndef MGL_FAMLIST_H
#define MGL_FAMLIST_H

#include <stddef.h>
#include <string.h>

/* Returns 1 if the name was added, 0 if it did not fit. The list stays terminated. */
static inline int
mgl_famlist_add(char *list, size_t len, size_t *n, const char *name)
{
	size_t nlen = strlen(name);
	size_t need = nlen + (*n ? 1 : 0);

	if ((len == 0) || (*n >= len) || (need >= len - *n))
	{
		return 0;
	}

	if (*n)
	{
		list[(*n)++] = ' ';
	}

	memcpy(list + *n, name, nlen + 1);
	*n += nlen;
	return 1;
}

/*
 * FIX258: the append that remembers a refusal. *cut is set when the name did
 * not fit, so the list can say so (mgl_famlist_end) and a name dropped for
 * room is never taken for a family the device lacks.
 */
static inline void
mgl_famlist_push(char *list, size_t len, size_t *n, const char *name, int *cut)
{
	if (!mgl_famlist_add(list, len, n, name))
	{
		*cut = 1;
	}
}

/*
 * A cut list ends in "..." as ref_metal's does (rm_caps_family_report in
 * src/client/refresh/metal/rm_pure.c), so that no line passes a list with
 * names missing for a whole one. ref_metal's list fills its buffer when it
 * is cut; this one stops at whole names, so the marker goes after the last
 * name (n is the list's length), or over the buffer's last characters when
 * there is no room for it. Returns 1 when the list is whole, 0 when cut.
 */
static inline int
mgl_famlist_end(char *list, size_t len, size_t n, int cut)
{
	size_t at;

	if (!cut || (len < 4))
	{
		return !cut;
	}

	at = n ? n + 1 : 0;

	if (at + 4 > len)
	{
		at = len - 4;
	}
	else if (n)
	{
		list[n] = ' ';
	}

	memcpy(list + at, "...", 4);
	return 0;
}

/*
 * The bytes a list of the families first to last takes (appleN, N of one or
 * two digits): the names, a space between each pair and the terminator.
 */
#define MGL_FAMLIST_BYTES(first, last) \
	((((last) - (first)) + 1) * (sizeof("apple") - 1 + 2) + ((last) - (first)) + 1)

#endif
