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
 * import_md5: not yet written (TASK269, the tests come first).
 *
 * =======================================================================
 */

#include "header/client.h"
#include "header/upscale.h"
#include "header/md5import.h"

md5import_class_t
CL_MD5ImportClassify(const char *field)
{
	(void)field;

	return MD5IMPORT_SKIP;
}

int
CL_MD5ImportCheck(const unsigned char *hdr, const unsigned char *dir,
		long long size, long long *dirofs, int *count, char *why,
		size_t whysize)
{
	(void)hdr;
	(void)dir;
	(void)size;
	(void)dirofs;
	(void)count;
	Q_strlcpy(why, "", whysize);

	return 0;
}

int
CL_MD5ImportPak(const char *pakpath, const char *gamedir,
		md5import_git_t git, void *ctx, md5import_count_t *n, char *why,
		size_t whysize)
{
	(void)pakpath;
	(void)gamedir;
	(void)git;
	(void)ctx;
	memset(n, 0, sizeof(*n));
	Q_strlcpy(why, "", whysize);

	return 0;
}

void
CL_MD5ImportSummary(const md5import_count_t *n, const char *gamedir,
		char *out, size_t outsize)
{
	(void)n;
	(void)gamedir;
	Q_strlcpy(out, "", outsize);
}

void
CL_MD5Import_f(void)
{
}
