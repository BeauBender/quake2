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
 * import_md5 <pak>: copies the MD5 models of the player's own re-release
 * pak into the write directory, FS_Gamedir(), where r_md5 finds them
 * (docs/plans/high-resolution.md, P3, TASK269). The pak also holds
 * re-compiled maps, new textures and its own MD2s, so it is never
 * mounted: its directory is read here, bounded, and only the allowlist
 * (CL_MD5ImportClassify: models/<...>/md5/ meshes, animations and
 * images) is copied, under the same names, none of which a 1997 file
 * has.
 *
 * The pak is opened read-only, must be a regular file, and its header
 * and whole directory are checked against its size before anything is
 * written (CL_MD5ImportCheck). Each file is written through a temporary
 * name in its own directory and renamed into place
 * (CL_UpscaleWriteFile), so a partial copy never stands under the
 * final name. The command shares the texture upscaler's refusals: not
 * from a server's or a demo's text, not while a demo plays or while
 * connected to a remote server (CL_UpscaleAllowed), and not into a git
 * work tree (CL_UpscaleDirInGitTree, then CL_UpscaleDirGit on the
 * deepest existing directory of each file's path, before any directory
 * is made).
 *
 * The unit tests (tests/unit/test_md5import.c) run all of this file.
 *
 * =======================================================================
 */

#include <errno.h>
#include <sys/stat.h>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#include "header/client.h"
#include "header/upscale.h"
#include "header/md5import.h"

/* extensions never written, a trailing ".<digits>" run ignored: a
   library, a script the engine runs, a container it mounts, and the
   temporary names of downloads and of this command's writes */
static const char *const md5import_denied[] = {
	".dll", ".dylib", ".lib", ".so", ".a", ".cfg", ".pak", ".tmp", NULL
};

/* the extensions copied from an md5 directory: the meshes, the
   animations and the images their skins and glow maps are */
static const char *const md5import_allowed[] = {
	".md5mesh", ".md5anim", ".png", ".tga", ".pcx", ".jpg", NULL
};

static int
CL_MD5ImportEndsWith(const char *name, size_t len, const char *ext)
{
	size_t extlen = strlen(ext);

	return (len >= extlen) &&
		(Q_strncasecmp(name + len - extlen, ext, (int)extlen) == 0);
}

/* the extension test of CL_DownloadFilter: ".<digits>" groups dropped */
static int
CL_MD5ImportDenied(const char *name)
{
	size_t len = strlen(name);
	int k;

	for (;;)
	{
		size_t i = len;

		while ((i > 0) && (name[i - 1] >= '0') && (name[i - 1] <= '9'))
		{
			i--;
		}

		if ((i == len) || (i == 0) || (name[i - 1] != '.'))
		{
			break;
		}

		len = i - 1;
	}

	for (k = 0; md5import_denied[k]; k++)
	{
		if (CL_MD5ImportEndsWith(name, len, md5import_denied[k]))
		{
			return 1;
		}
	}

	return 0;
}

/* a name has no NUL in its field (refused) or at most
   MD5IMPORT_NAME_SIZE - 1 bytes: it always fits a game path, so no
   length of its own is checked */
YQ2_STATIC_ASSERT(MD5IMPORT_NAME_SIZE <= MAX_QPATH,
	"a pak entry's name fits MAX_QPATH");

md5import_class_t
CL_MD5ImportClassify(const char *field)
{
	const char *name = field, *slash;
	size_t len;
	int k, allowed = 0;

	if (!field || !memchr(field, '\0', MD5IMPORT_NAME_SIZE))
	{
		return MD5IMPORT_REFUSE;
	}

	if (!FS_SafeRelativeName(name) || CL_MD5ImportDenied(name))
	{
		return MD5IMPORT_REFUSE;
	}

	if (strncmp(name, "models/", 7) != 0)
	{
		return MD5IMPORT_SKIP;
	}

	/* the directory the file is in is "md5": ".../md5/<file>" */
	slash = strrchr(name, '/');

	if (((slash - name) < 10) || (strncmp(slash - 4, "/md5", 4) != 0))
	{
		return MD5IMPORT_SKIP;
	}

	len = strlen(name);

	for (k = 0; md5import_allowed[k]; k++)
	{
		if (CL_MD5ImportEndsWith(name, len, md5import_allowed[k]))
		{
			allowed = 1;
		}
	}

	if (!allowed)
	{
		return MD5IMPORT_SKIP;
	}

	if (!CL_UpscaleNameOk(name))
	{
		return MD5IMPORT_REFUSE;
	}

	return MD5IMPORT_COPY;
}

/* a little-endian 32-bit field */
static int
CL_MD5ImportLong(const unsigned char *p)
{
	unsigned u = (unsigned)p[0] | ((unsigned)p[1] << 8) |
		((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
	int v;

	memcpy(&v, &u, sizeof(v));

	return v;
}

/* the name field of an entry, printable and cut at its NUL or its end */
static void
CL_MD5ImportShowName(const unsigned char *field, char *out, size_t outsize)
{
	size_t i;

	for (i = 0; (i < MD5IMPORT_NAME_SIZE) && (i + 1 < outsize) && field[i]; i++)
	{
		out[i] = ((field[i] >= 32) && (field[i] < 127)) ? (char)field[i] : '?';
	}

	out[i] = '\0';
}

/* the bytes of one non-empty entry, for the overlap check */
typedef struct
{
	long long pos, len;
	int index;
} md5import_span_t;

static int
CL_MD5ImportSpanOrder(const void *a, const void *b)
{
	const md5import_span_t *x = a, *y = b;

	if (x->pos != y->pos)
	{
		return (x->pos < y->pos) ? -1 : 1;
	}

	return (x->index < y->index) ? -1 : (x->index > y->index);
}

/* 1 when no two non-empty entries of dir share a byte: a copy of their
   ranges sorted by offset, each compared with the next. Two entries
   that overlap anywhere make some pair of neighbours overlap. */
static int
CL_MD5ImportNoOverlap(const unsigned char *dir, int n, char *why,
		size_t whysize)
{
	md5import_span_t *span;
	int i, m = 0, ok = 1;

	if (n < 2)
	{
		return 1;
	}

	span = malloc((size_t)n * sizeof(*span));

	if (!span)
	{
		Q_strlcpy(why, "out of memory for its directory check", whysize);
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		const unsigned char *d = dir + (size_t)i * MD5IMPORT_ENTRY_SIZE;
		long long len = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4);

		if (len > 0)
		{
			span[m].pos = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE);
			span[m].len = len;
			span[m].index = i;
			m++;
		}
	}

	qsort(span, (size_t)m, sizeof(*span), CL_MD5ImportSpanOrder);

	for (i = 1; i < m; i++)
	{
		/* both inside the file, checked: no overflow */
		if (span[i - 1].pos + span[i - 1].len > span[i].pos)
		{
			char a[MD5IMPORT_NAME_SIZE + 1], b[MD5IMPORT_NAME_SIZE + 1];

			CL_MD5ImportShowName(dir + (size_t)span[i - 1].index *
				MD5IMPORT_ENTRY_SIZE, a, sizeof(a));
			CL_MD5ImportShowName(dir + (size_t)span[i].index *
				MD5IMPORT_ENTRY_SIZE, b, sizeof(b));
			Com_sprintf(why, (int)whysize, "entries %d (%s) and %d (%s) share bytes",
				span[i - 1].index, a, span[i].index, b);
			ok = 0;
			break;
		}
	}

	free(span);

	return ok;
}

int
CL_MD5ImportCheck(const unsigned char *hdr, const unsigned char *dir,
		long long size, long long *dirofs, int *count, char *why,
		size_t whysize)
{
	long long dofs, dlen;
	int i, n;

	if (size < MD5IMPORT_HEADER_SIZE)
	{
		Com_sprintf(why, (int)whysize, "shorter than a pak header (%lld bytes)",
			size);
		return 0;
	}

	if (memcmp(hdr, "PACK", 4) != 0)
	{
		Q_strlcpy(why, "not a pak (no PACK ident)", whysize);
		return 0;
	}

	dofs = CL_MD5ImportLong(hdr + 4);
	dlen = CL_MD5ImportLong(hdr + 8);

	if ((dlen < 0) || ((dlen % MD5IMPORT_ENTRY_SIZE) != 0))
	{
		Com_sprintf(why, (int)whysize, "bad directory length %lld", dlen);
		return 0;
	}

	if (dlen / MD5IMPORT_ENTRY_SIZE > MD5IMPORT_MAX_ENTRIES)
	{
		Com_sprintf(why, (int)whysize, "%lld entries, more than %d",
			dlen / MD5IMPORT_ENTRY_SIZE, MD5IMPORT_MAX_ENTRIES);
		return 0;
	}

	n = (int)(dlen / MD5IMPORT_ENTRY_SIZE);

	if (dofs < MD5IMPORT_HEADER_SIZE)
	{
		Com_sprintf(why, (int)whysize,
			"the directory overlaps the header (offset %lld)", dofs);
		return 0;
	}

	/* size - dofs cannot overflow: both are at least 0 here */
	if ((dofs > size) || (dlen > size - dofs))
	{
		Com_sprintf(why, (int)whysize,
			"the directory past the end of the file (%lld + %lld > %lld)",
			dofs, dlen, size);
		return 0;
	}

	if (dirofs)
	{
		*dirofs = dofs;
	}

	if (count)
	{
		*count = n;
	}

	if (!dir)
	{
		return 1;
	}

	for (i = 0; i < n; i++)
	{
		const unsigned char *d = dir + (size_t)i * MD5IMPORT_ENTRY_SIZE;
		long long pos = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE);
		long long len = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4);
		char name[MD5IMPORT_NAME_SIZE + 1];
		const char *bad = NULL;

		if ((pos < 0) || (len < 0))
		{
			bad = "has a negative offset or length";
		}
		/* 64-bit, from 31-bit values: size - pos cannot overflow */
		else if ((pos > size) || (len > size - pos))
		{
			bad = "lies past the end of the file";
		}
		else if ((len > 0) && (pos < MD5IMPORT_HEADER_SIZE))
		{
			bad = "overlaps the header";
		}
		else if ((len > 0) && (dlen > 0) && (pos < dofs + dlen) &&
			(dofs < pos + len))
		{
			bad = "overlaps the directory";
		}

		if (bad)
		{
			CL_MD5ImportShowName(d, name, sizeof(name));
			Com_sprintf(why, (int)whysize, "entry %d (%s) %s", i, name, bad);
			return 0;
		}
	}

	return CL_MD5ImportNoOverlap(dir, n, why, whysize);
}

#ifndef _WIN32

/* exactly len bytes at off of fd into buf: 1, else 0 */
static int
CL_MD5ImportReadAt(int fd, unsigned char *buf, size_t len, long long off)
{
	size_t done = 0;

	while (done < len)
	{
		ssize_t r = pread(fd, buf + done, len - done, (off_t)(off + (long long)done));

		if ((r < 0) && (errno == EINTR))
		{
			continue;
		}

		if (r <= 0)
		{
			return 0;
		}

		done += (size_t)r;
	}

	return 1;
}

/* 1 when path is a regular file (a link not followed) of exactly the
   len bytes data */
static int
CL_MD5ImportSame(const char *path, const unsigned char *data, size_t len)
{
	unsigned char chunk[65536];
	struct stat st;
	size_t done = 0;
	int fd, same = 0;

	fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);

	if (fd < 0)
	{
		return 0;
	}

	if ((fstat(fd, &st) == 0) && S_ISREG(st.st_mode) &&
		((unsigned long long)st.st_size == (unsigned long long)len))
	{
		same = 1;

		while (same && (done < len))
		{
			size_t want = len - done < sizeof(chunk) ? len - done : sizeof(chunk);

			if (!CL_MD5ImportReadAt(fd, chunk, want, (long long)done) ||
				(memcmp(chunk, data + done, want) != 0))
			{
				same = 0;
			}

			done += want;
		}
	}

	close(fd);

	return same;
}

/* git(ctx, dir) on the deepest directory above the file path that is
   there, its length into *baselen; UPSCALE_GIT_UNKNOWN when no part of
   it can be looked at, or the deepest thing there is not a directory */
static int
CL_MD5ImportGitAbove(const char *path, md5import_git_t git, void *ctx,
		size_t *baselen)
{
	char dir[MAX_OSPATH];
	struct stat st;

	if (!CL_UpscaleParentDir(path, dir, sizeof(dir)))
	{
		return UPSCALE_GIT_UNKNOWN;
	}

	while (stat(dir, &st) != 0)
	{
		char *cut = strrchr(dir, '/');

		/* only "not there" moves up: any other error is no answer,
		   and so is a name that is there as a link to nothing */
		if ((errno != ENOENT) || (lstat(dir, &st) == 0) || !cut ||
			(cut == dir))
		{
			return UPSCALE_GIT_UNKNOWN;
		}

		*cut = '\0';
	}

	/* a file (or a link to one) where a directory goes */
	if (!S_ISDIR(st.st_mode))
	{
		return UPSCALE_GIT_UNKNOWN;
	}

	*baselen = strlen(dir);

	return git(ctx, dir);
}

/* one directory: made, or one that is already there and is a directory
   itself, not a link */
static int
CL_MD5ImportMkdir(const char *dir)
{
	struct stat st;

	if (mkdir(dir, 0755) == 0)
	{
		return 1;
	}

	return (errno == EEXIST) && (lstat(dir, &st) == 0) && S_ISDIR(st.st_mode);
}

/* the directories of the file path below its first baselen bytes (the
   deepest directory that is there, CL_MD5ImportGitAbove), one at a time.
   0 when one cannot be made: unlike FS_CreatePath, whose Sys_Mkdir
   quits the engine on a failure, this only fails the entry. */
static int
CL_MD5ImportMakeDirs(const char *path, size_t baselen)
{
	char dir[MAX_OSPATH];
	size_t i, len;

	if (!CL_UpscaleParentDir(path, dir, sizeof(dir)))
	{
		return 0;
	}

	len = strlen(dir);

	if (baselen > len)
	{
		return 0;
	}

	/* dir[baselen] is the '/' after the base, or the end */
	for (i = baselen + 1; i <= len; i++)
	{
		if ((dir[i] == '/') || (dir[i] == '\0'))
		{
			char c = dir[i];
			int made;

			dir[i] = '\0';
			made = CL_MD5ImportMkdir(dir);
			dir[i] = c;

			if (!made)
			{
				return 0;
			}
		}
	}

	return 1;
}

typedef enum
{
	MD5IMPORT_COPIED,
	MD5IMPORT_UNCHANGED,
	MD5IMPORT_REFUSED,
	MD5IMPORT_FAILED
} md5import_outcome_t;

/* one allowlisted entry of len bytes at pos into gamedir/name */
static md5import_outcome_t
CL_MD5ImportOne(int fd, const char *name, long long pos, long long len,
		const char *gamedir, md5import_git_t git, void *ctx,
		unsigned char **buf, size_t *bufsize)
{
	char path[MAX_OSPATH];
	upscale_entry_t entry;
	size_t baselen = 0;
	int where;

	if (len > MD5IMPORT_MAX_FILE)
	{
		Com_DPrintf("import_md5: %s: %lld bytes, more than %d, refused\n",
			name, len, MD5IMPORT_MAX_FILE);
		return MD5IMPORT_REFUSED;
	}

	if (strlen(gamedir) + 1 + strlen(name) >= sizeof(path))
	{
		Com_DPrintf("import_md5: %s: the path is too long, refused\n", name);
		return MD5IMPORT_REFUSED;
	}

	Com_sprintf(path, sizeof(path), "%s/%s", gamedir, name);

	if (*bufsize < (size_t)len + 1)
	{
		unsigned char *grown = realloc(*buf, (size_t)len + 1);

		if (!grown)
		{
			return MD5IMPORT_FAILED;
		}

		*buf = grown;
		*bufsize = (size_t)len + 1;
	}

	if (!CL_MD5ImportReadAt(fd, *buf, (size_t)len, pos))
	{
		Com_DPrintf("import_md5: %s: cannot be read from the pak\n", name);
		return MD5IMPORT_FAILED;
	}

	/* the git check before any directory is made, on the deepest one of
	   the path that is there: those made below it are new and empty */
	where = CL_MD5ImportGitAbove(path, git, ctx, &baselen);

	if (where == UPSCALE_GIT_INSIDE)
	{
		Com_DPrintf("import_md5: %s: %s\n", path, UPSCALE_SAY_GIT);
		return MD5IMPORT_REFUSED;
	}

	if (where != UPSCALE_GIT_OUTSIDE)
	{
		Com_DPrintf("import_md5: %s: a directory of its path is something else, or has no real path, nothing written\n",
			path);
		return MD5IMPORT_FAILED;
	}

	/* the name passed FS_SafeRelativeName: no "..", so the directories
	   made are below the base */
	if (!CL_MD5ImportMakeDirs(path, baselen))
	{
		Com_DPrintf("import_md5: %s: %s\n", path, UPSCALE_SAY_NO_DIR);
		return MD5IMPORT_FAILED;
	}

	entry = CL_UpscaleEntryKind(path);

	if ((entry == UPSCALE_ENTRY_FILE) &&
		CL_MD5ImportSame(path, *buf, (size_t)len))
	{
		return MD5IMPORT_UNCHANGED;
	}

	if (entry == UPSCALE_ENTRY_OTHER)
	{
		Com_DPrintf("import_md5: %s: %s\n", path, UPSCALE_SAY_NOT_FILE);
		return MD5IMPORT_REFUSED;
	}

	if (entry == UPSCALE_ENTRY_UNKNOWN)
	{
		Com_DPrintf("import_md5: %s: %s\n", path, UPSCALE_SAY_UNKNOWN);
		return MD5IMPORT_REFUSED;
	}

	if (!CL_UpscaleWriteFile(path, *buf, (size_t)len))
	{
		Com_DPrintf("import_md5: %s: %s\n", path, UPSCALE_SAY_WRITE);
		return MD5IMPORT_FAILED;
	}

	return MD5IMPORT_COPIED;
}

#endif /* !_WIN32 */

int
CL_MD5ImportPak(const char *pakpath, const char *gamedir,
		md5import_git_t git, void *ctx, md5import_count_t *n, char *why,
		size_t whysize)
{
#ifdef _WIN32
	memset(n, 0, sizeof(*n));
	(void)pakpath;
	(void)gamedir;
	(void)git;
	(void)ctx;
	Q_strlcpy(why, "not supported on this platform", whysize);

	return 0;
#else
	unsigned char hdr[MD5IMPORT_HEADER_SIZE], *dir = NULL, *buf = NULL;
	size_t bufsize = 0;
	long long size, budget, dirofs = 0;
	struct stat st;
	int fd, count = 0, i;

	memset(n, 0, sizeof(*n));
	Q_strlcpy(why, "", whysize);

	if (!pakpath || !gamedir || !git)
	{
		Q_strlcpy(why, "no pak or no game directory", whysize);
		return 0;
	}

	/* read-only; O_NONBLOCK so that a FIFO cannot hold the open */
	fd = open(pakpath, O_RDONLY | O_NONBLOCK);

	if (fd < 0)
	{
		Com_sprintf(why, (int)whysize, "cannot be opened (%s)", strerror(errno));
		return 0;
	}

	if ((fstat(fd, &st) != 0) || !S_ISREG(st.st_mode))
	{
		Q_strlcpy(why, "not a regular file", whysize);
		close(fd);
		return 0;
	}

	size = (long long)st.st_size;
	budget = size;

	if ((size >= MD5IMPORT_HEADER_SIZE) &&
		!CL_MD5ImportReadAt(fd, hdr, sizeof(hdr), 0))
	{
		Q_strlcpy(why, "its header cannot be read", whysize);
		close(fd);
		return 0;
	}

	if (!CL_MD5ImportCheck(hdr, NULL, size, &dirofs, &count, why, whysize))
	{
		close(fd);
		return 0;
	}

	/* at most MD5IMPORT_MAX_ENTRIES entries: 4 MB */
	dir = malloc((size_t)count * MD5IMPORT_ENTRY_SIZE + 1);

	if (!dir)
	{
		Q_strlcpy(why, "out of memory for its directory", whysize);
		close(fd);
		return 0;
	}

	if (!CL_MD5ImportReadAt(fd, dir, (size_t)count * MD5IMPORT_ENTRY_SIZE, dirofs))
	{
		Q_strlcpy(why, "its directory cannot be read", whysize);
		free(dir);
		close(fd);
		return 0;
	}

	/* every entry checked before the first write */
	if (!CL_MD5ImportCheck(hdr, dir, size, NULL, NULL, why, whysize))
	{
		free(dir);
		close(fd);
		return 0;
	}

	for (i = 0; i < count; i++)
	{
		const unsigned char *d = dir + (size_t)i * MD5IMPORT_ENTRY_SIZE;
		const char *name = (const char *)d;
		md5import_class_t cls_ = CL_MD5ImportClassify(name);
		long long len;

		if (cls_ == MD5IMPORT_SKIP)
		{
			n->skipped++;
			continue;
		}

		if (cls_ == MD5IMPORT_REFUSE)
		{
			char show[MD5IMPORT_NAME_SIZE + 1];

			CL_MD5ImportShowName(d, show, sizeof(show));
			Com_DPrintf("import_md5: entry %d (%s): name refused\n", i, show);
			n->refused++;
			continue;
		}

		len = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4);

		/* a second bound beside the overlap check: a run reads no
		   more bytes to copy than the pak holds */
		if (len > budget)
		{
			Com_DPrintf("import_md5: entry %d: more bytes than the pak holds, refused\n", i);
			n->refused++;
			continue;
		}

		budget -= len;

		switch (CL_MD5ImportOne(fd, name, CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE),
			len, gamedir, git, ctx, &buf, &bufsize))
		{
			case MD5IMPORT_COPIED:
				n->copied++;
				n->copiedbytes += (unsigned long long)len;
				break;
			case MD5IMPORT_UNCHANGED:
				n->unchanged++;
				n->unchangedbytes += (unsigned long long)len;
				break;
			case MD5IMPORT_REFUSED:
				n->refused++;
				break;
			default:
				n->failed++;
				break;
		}
	}

	free(buf);
	free(dir);
	close(fd);

	return 1;
#endif
}

void
CL_MD5ImportSummary(const md5import_count_t *n, const char *gamedir,
		char *out, size_t outsize)
{
	Com_sprintf(out, (int)outsize,
		"import_md5: copied %d files (%llu bytes), unchanged %d (%llu bytes), "
		"skipped %d, refused %d, failed %d, into %s\n",
		n->copied, n->copiedbytes, n->unchanged, n->unchangedbytes,
		n->skipped, n->refused, n->failed, gamedir);
}

/* the git check of a directory, cached as the upscaler caches it */
static int
CL_MD5ImportGit(void *ctx, const char *dir)
{
	return CL_UpscaleCachedInGitTree((upscale_gitcache_t *)ctx, dir,
		CL_UpscaleDirGit);
}

void
CL_MD5Import_f(void)
{
	char why[256], line[MAX_OSPATH + 256];
	const char *gamedir;
	upscale_gitcache_t git;
	md5import_count_t n;

	if (Cmd_Argc() != 2)
	{
		Com_Printf("%s", MD5IMPORT_USAGE);
		return;
	}

	if (!CL_UpscaleAllowed(cls.state >= ca_connected,
		NET_IsLocalAddress(cls.netchan.remote_address), cl.attractloop))
	{
		Com_Printf("import_md5: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n");
		return;
	}

	gamedir = FS_Gamedir();

	if (CL_UpscaleDirInGitTree(gamedir))
	{
		Com_Printf("import_md5: refusing to write: %s is inside a git work tree, or its real path is unknown\n",
			gamedir);
		return;
	}

	memset(&git, 0, sizeof(git));

	if (!CL_MD5ImportPak(Cmd_Argv(1), gamedir, CL_MD5ImportGit, &git, &n,
		why, sizeof(why)))
	{
		Com_Printf("import_md5: %s: %s, nothing written\n", Cmd_Argv(1), why);
		return;
	}

	CL_MD5ImportSummary(&n, gamedir, line, sizeof(line));
	Com_Printf("%s", line);
}
