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

#endif
