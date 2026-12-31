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
 * from a server's or a demo's text (both are registered player-only,
 * Cmd_AddPlayerCommand), not while a demo plays or while
 * connected to a remote server (CL_UpscaleAllowed), and not into a git
 * work tree (CL_UpscaleDirInGitTree, then CL_UpscaleDirGit on the
 * deepest existing directory of each file's path, before any directory
 * is made).
 *
 * A start does the same by itself for a player whose game folder has the
 * re-release in it (CL_MD5AutoBegin, CL_MD5AutoCopy, TASK422): the
 * checks of the pak, the names, the sizes and the git tree are these. It
 * is no command, so no text can ask for it.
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
   animations, the joints' scales (TASK270) and the images their skins
   and glow maps are */
static const char *const md5import_allowed[] = {
	".md5mesh", ".md5anim", ".md5scale", ".png", ".tga", ".pcx", ".jpg", NULL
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
   there; UPSCALE_GIT_UNKNOWN when no part of it can be looked at, or the
   deepest thing there is not a directory */
static int
CL_MD5ImportGitAbove(const char *path, md5import_git_t git, void *ctx)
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

	return git(ctx, dir);
}

typedef enum
{
	MD5IMPORT_COPIED,
	MD5IMPORT_UNCHANGED,
	MD5IMPORT_REFUSED,
	MD5IMPORT_FAILED
} md5import_outcome_t;

/* what a run keeps from one entry to the next */
typedef struct
{
	int fd;			/* the pak */
	const char *gamedir;
	md5import_git_t git;
	void *ctx;
	long long budget;	/* the bytes of the pak that are not copied yet */
	unsigned char *buf;
	size_t bufsize;
	size_t there;		/* of the path of the last entry written: the bytes
				   that named a directory before */
	char say[160];		/* why the last entry was not written */
} md5import_run_t;

/* the allowlisted entry d of the directory into gamedir */
static md5import_outcome_t
CL_MD5ImportOne(md5import_run_t *run, const unsigned char *d)
{
	const char *name = (const char *)d;
	const long long pos = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE);
	const long long len = CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4);
	const char *gamedir = run->gamedir;
	char path[MAX_OSPATH];
	upscale_entry_t entry;
	size_t there = 0;
	int where;

	run->say[0] = '\0';

	/* a second bound beside the overlap check: a run reads no more
	   bytes to copy than the pak holds */
	if (len > run->budget)
	{
		Q_strlcpy(run->say, "more bytes than the pak holds, refused", sizeof(run->say));
		return MD5IMPORT_REFUSED;
	}

	run->budget -= len;

	if (len > MD5IMPORT_MAX_FILE)
	{
		Com_sprintf(run->say, sizeof(run->say), "%lld bytes, more than %d, refused",
			len, MD5IMPORT_MAX_FILE);
		return MD5IMPORT_REFUSED;
	}

	if (strlen(gamedir) + 1 + strlen(name) >= sizeof(path))
	{
		Q_strlcpy(run->say, "the path is too long, refused", sizeof(run->say));
		return MD5IMPORT_REFUSED;
	}

	Com_sprintf(path, sizeof(path), "%s/%s", gamedir, name);

	if (run->bufsize < (size_t)len + 1)
	{
		unsigned char *grown = realloc(run->buf, (size_t)len + 1);

		if (!grown)
		{
			Q_strlcpy(run->say, "out of memory", sizeof(run->say));
			return MD5IMPORT_FAILED;
		}

		run->buf = grown;
		run->bufsize = (size_t)len + 1;
	}

	if (!CL_MD5ImportReadAt(run->fd, run->buf, (size_t)len, pos))
	{
		Q_strlcpy(run->say, "cannot be read from the pak", sizeof(run->say));
		return MD5IMPORT_FAILED;
	}

	/* the git check before any directory is made, on the deepest one of
	   the path that is there: those made below it are new and empty */
	where = CL_MD5ImportGitAbove(path, run->git, run->ctx);

	if (where == UPSCALE_GIT_INSIDE)
	{
		Q_strlcpy(run->say, UPSCALE_SAY_GIT, sizeof(run->say));
		return MD5IMPORT_REFUSED;
	}

	if (where != UPSCALE_GIT_OUTSIDE)
	{
		Q_strlcpy(run->say, "a directory of its path is something else, or has no real path, nothing written",
			sizeof(run->say));
		return MD5IMPORT_FAILED;
	}

	if (!FS_CreatePathChecked(path, strlen(gamedir), &there))
	{
		Q_strlcpy(run->say, UPSCALE_SAY_NO_DIR, sizeof(run->say));
		return MD5IMPORT_FAILED;
	}

	entry = CL_UpscaleEntryKind(path);

	if ((entry == UPSCALE_ENTRY_FILE) &&
		CL_MD5ImportSame(path, run->buf, (size_t)len))
	{
		return MD5IMPORT_UNCHANGED;
	}

	if (entry == UPSCALE_ENTRY_OTHER)
	{
		/* nothing to undo: its directory holds it, so is not empty */
		Q_strlcpy(run->say, UPSCALE_SAY_NOT_FILE, sizeof(run->say));
		return MD5IMPORT_REFUSED;
	}

	if (entry == UPSCALE_ENTRY_UNKNOWN)
	{
		Q_strlcpy(run->say, UPSCALE_SAY_UNKNOWN, sizeof(run->say));
		FS_RemoveCreatedPath(path, there);
		return MD5IMPORT_REFUSED;
	}

	errno = 0;

	if (!CL_UpscaleWriteFile(path, run->buf, (size_t)len))
	{
		/* the step that failed is the last one that set it */
		Com_sprintf(run->say, sizeof(run->say), "%s (%s)", UPSCALE_SAY_WRITE,
			errno ? strerror(errno) : "no reason given");
		FS_RemoveCreatedPath(path, there);
		return MD5IMPORT_FAILED;
	}

	run->there = there;

	return MD5IMPORT_COPIED;
}

/*
 * Opens the pak at pakpath and reads its directory, both checked. The
 * file, with *dir the *count entries (malloc) and *size its bytes; -1
 * and why when it is not read.
 */
static int
CL_MD5ImportOpen(const char *pakpath, unsigned char **dir, int *count,
		long long *size, char *why, size_t whysize)
{
	unsigned char hdr[MD5IMPORT_HEADER_SIZE];
	long long dirofs = 0;
	struct stat st;
	int fd;

	/* read-only; O_NONBLOCK so that a FIFO cannot hold the open */
	fd = open(pakpath, O_RDONLY | O_NONBLOCK);

	if (fd < 0)
	{
		Com_sprintf(why, (int)whysize, "cannot be opened (%s)", strerror(errno));
		return -1;
	}

	if ((fstat(fd, &st) != 0) || !S_ISREG(st.st_mode))
	{
		Q_strlcpy(why, "not a regular file", whysize);
		close(fd);
		return -1;
	}

	*size = (long long)st.st_size;

	if ((*size >= MD5IMPORT_HEADER_SIZE) &&
		!CL_MD5ImportReadAt(fd, hdr, sizeof(hdr), 0))
	{
		Q_strlcpy(why, "its header cannot be read", whysize);
		close(fd);
		return -1;
	}

	if (!CL_MD5ImportCheck(hdr, NULL, *size, &dirofs, count, why, whysize))
	{
		close(fd);
		return -1;
	}

	/* at most MD5IMPORT_MAX_ENTRIES entries: 4 MB */
	*dir = malloc((size_t)*count * MD5IMPORT_ENTRY_SIZE + 1);

	if (!*dir)
	{
		Q_strlcpy(why, "out of memory for its directory", whysize);
		close(fd);
		return -1;
	}

	if (!CL_MD5ImportReadAt(fd, *dir, (size_t)*count * MD5IMPORT_ENTRY_SIZE, dirofs))
	{
		Q_strlcpy(why, "its directory cannot be read", whysize);
		free(*dir);
		close(fd);
		return -1;
	}

	/* every entry checked before the first write */
	if (!CL_MD5ImportCheck(hdr, *dir, *size, NULL, NULL, why, whysize))
	{
		free(*dir);
		close(fd);
		return -1;
	}

	return fd;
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
	md5import_run_t run = { .gamedir = gamedir, .git = git, .ctx = ctx };
	unsigned char *dir = NULL;
	int count = 0, i;

	memset(n, 0, sizeof(*n));
	Q_strlcpy(why, "", whysize);

	if (!pakpath || !gamedir || !git)
	{
		Q_strlcpy(why, "no pak or no game directory", whysize);
		return 0;
	}

	run.fd = CL_MD5ImportOpen(pakpath, &dir, &count, &run.budget, why, whysize);

	if (run.fd < 0)
	{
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

		switch (CL_MD5ImportOne(&run, d))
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

		if (run.say[0])
		{
			Com_DPrintf("import_md5: %s: %s\n", name, run.say);
		}
	}

	free(run.buf);
	free(dir);
	close(run.fd);

	return 1;
#endif
}

#ifndef _WIN32

/* why the entry d cannot become a new file in gamedir, into say: 1, or 0
   when nothing speaks against it. Only looks: nothing is made */
static int
CL_MD5ImportObstacle(const md5import_run_t *run, const unsigned char *d,
		char *say, size_t saysize)
{
	const char *name = (const char *)d;
	const size_t base = strlen(run->gamedir) + 1;
	char path[MAX_OSPATH], dir[MAX_OSPATH];
	upscale_entry_t entry;
	struct stat st;
	char *cut;
	int where;

	if (CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4) > MD5IMPORT_MAX_FILE)
	{
		Com_sprintf(say, (int)saysize, "%s is too large", name);
		return 1;
	}

	if (base + strlen(name) >= sizeof(path))
	{
		Com_sprintf(say, (int)saysize, "the path of %s is too long", name);
		return 1;
	}

	/* dir: the deepest directory of the path that is there. A link to one
	   is none, as in FS_CreatePathChecked */
	Com_sprintf(path, sizeof(path), "%s/%s", run->gamedir, name);
	Q_strlcpy(dir, run->gamedir, sizeof(dir));

	for (cut = strchr(path + base, '/'); cut; cut = strchr(cut + 1, '/'))
	{
		qboolean there;

		*cut = '\0';
		there = (lstat(path, &st) == 0);

		if (there ? !S_ISDIR(st.st_mode) : (errno != ENOENT))
		{
			Com_sprintf(say, (int)saysize, "%s %s", path + base,
				there ? "is not a directory" : "cannot be looked at");
			return 1;
		}

		if (there)
		{
			Q_strlcpy(dir, path, sizeof(dir));
		}

		*cut = '/';
	}

	/* the game does not find it: a file without the right to read it, a
	   directory, a link to nothing */
	entry = CL_UpscaleEntryKind(path);

	if (entry != UPSCALE_ENTRY_NONE)
	{
		Com_sprintf(say, (int)saysize, "%s %s", name, (entry == UPSCALE_ENTRY_UNKNOWN) ?
			"cannot be looked at" : "is there already, and the game cannot read it");
		return 1;
	}

	where = run->git(run->ctx, dir);

	if (where != UPSCALE_GIT_OUTSIDE)
	{
		Com_sprintf(say, (int)saysize, "%s would be %s", name, (where == UPSCALE_GIT_INSIDE) ?
			"inside a git work tree" : "in a directory with no real path");
		return 1;
	}

	if (access(dir, W_OK | X_OK) != 0)
	{
		Com_sprintf(say, (int)saysize, "%s has no directory that can be written (%s)",
			name, strerror(errno));
		return 1;
	}

	return 0;
}

/* 1 when the entries a and b are files of the same directory */
static int
CL_MD5ImportSameDir(const char *a, const char *b)
{
	const size_t len = strrchr(a, '/') + 1 - a;

	return !strncmp(a, b, len) && !strchr(b + len, '/');
}

/*
 * Which of the count entries of dir are to be copied, into todo: those that
 * the game does not find, but for each model with something in the way of one
 * of them. A model is a directory, all of it or nothing. The first such thing
 * into why.
 */
static void
CL_MD5ImportSurvey(const md5import_run_t *run, const unsigned char *dir,
		int count, char *todo, md5import_count_t *n, char *why, size_t whysize)
{
	int i, k;

	for (i = 0; i < count; i++)
	{
		const char *name = (const char *)dir + (size_t)i * MD5IMPORT_ENTRY_SIZE;

		if (CL_MD5ImportClassify(name) == MD5IMPORT_COPY)
		{
			todo[i] = !FS_FileExists(name);
			n->unchanged += !todo[i];
		}
	}

	for (i = 0; i < count; i++)
	{
		const unsigned char *d = dir + (size_t)i * MD5IMPORT_ENTRY_SIZE;
		char say[MAX_OSPATH];

		if (!todo[i] || !CL_MD5ImportObstacle(run, d, say, sizeof(say)))
		{
			continue;
		}

		if (!why[0])
		{
			Q_strlcpy(why, say, whysize);
		}

		for (k = 0; k < count; k++)
		{
			if (todo[k] && CL_MD5ImportSameDir((const char *)d,
				(const char *)dir + (size_t)k * MD5IMPORT_ENTRY_SIZE))
			{
				todo[k] = 0;
				n->refused++;
			}
		}
	}
}

#endif /* !_WIN32 */

int
CL_MD5ImportMissing(const char *pakpath, const char *gamedir,
		md5import_git_t git, void *ctx, void (*tick)(void),
		md5import_count_t *n, char *why, size_t whysize)
{
#ifdef _WIN32
	memset(n, 0, sizeof(*n));
	(void)pakpath;
	(void)gamedir;
	(void)git;
	(void)ctx;
	(void)tick;
	Q_strlcpy(why, "not supported on this platform", whysize);

	return 0;
#else
	md5import_run_t run = { .gamedir = gamedir, .git = git, .ctx = ctx };
	unsigned char *dir = NULL;
	char path[MAX_OSPATH];
	char *todo;
	size_t *there;
	int count = 0, ok = 1, i;

	memset(n, 0, sizeof(*n));
	Q_strlcpy(why, "", whysize);

	if (!pakpath || !gamedir || !git)
	{
		Q_strlcpy(why, "no pak or no game directory", whysize);
		return 0;
	}

	run.fd = CL_MD5ImportOpen(pakpath, &dir, &count, &run.budget, why, whysize);

	if (run.fd < 0)
	{
		return 0;
	}

	/* there: for each step below that wrote a file, the run->there of it */
	todo = calloc((size_t)count + 1, 1);
	there = calloc(2 * (size_t)count + 1, sizeof(*there));

	if (todo && there)
	{
		CL_MD5ImportSurvey(&run, dir, count, todo, n, why, whysize);
	}
	else
	{
		Q_strlcpy(why, "out of memory", whysize);
		ok = 0;
	}

	/* the meshes in a second round: a model without its mesh is drawn from
	   its MD2, so wherever a killed run ends, none is there in part */
	for (i = 0; ok && (i < 2 * count); i++)
	{
		const unsigned char *d = dir + (size_t)(i % count) * MD5IMPORT_ENTRY_SIZE;
		const char *name = (const char *)d;

		if (!todo[i % count] ||
			(CL_MD5ImportEndsWith(name, strlen(name), ".md5mesh") != (i >= count)))
		{
			continue;
		}

		/* there since the survey: this run wrote it, under a name of the pak
		   that is the same to the volume. It fits, as the survey found */
		Com_sprintf(path, sizeof(path), "%s/%s", gamedir, name);

		if (CL_UpscaleEntryKind(path) == UPSCALE_ENTRY_FILE)
		{
			n->unchanged++;
			continue;
		}

		if (tick)
		{
			tick();
		}

		if (CL_MD5ImportOne(&run, d) == MD5IMPORT_COPIED)
		{
			there[i] = run.there;
			n->copied++;
			n->copiedbytes += (unsigned long long)CL_MD5ImportLong(d + MD5IMPORT_NAME_SIZE + 4);
		}
		else
		{
			Com_sprintf(why, (int)whysize, "%s: %s", name, run.say);
			ok = 0;
		}
	}

	/* all of them or none: the models are those of before, and a full disk
	   has the room again that this run took. The last file first, so that a
	   directory is empty when the file comes that it was made for */
	for (i = 2 * count; !ok && there && (i-- > 0); )
	{
		if (there[i])
		{
			Com_sprintf(path, sizeof(path), "%s/%s", gamedir,
				(const char *)dir + (size_t)(i % count) * MD5IMPORT_ENTRY_SIZE);
			unlink(path);
			FS_RemoveCreatedPath(path, there[i]);
		}
	}

	free(there);
	free(todo);
	free(run.buf);
	free(dir);
	close(run.fd);

	return ok;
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
		Com_Printf("%s", MD5IMPORT_SERVER_REFUSAL);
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

/* ---- by itself, at the start of the game (TASK422) ---- */

static qboolean md5auto_due;	/* CL_MD5AutoCopy has something to look at */
static char md5auto_pak[MAX_OSPATH];
static int md5auto_began, md5auto_patience;	/* milliseconds */
static qboolean md5auto_said;

void
CL_MD5AutoBegin(void)
{
	/* at each start: a cvar that is not registered is not saved again */
	const qboolean given = Cvar_Get("cl_md5_given", "0", CVAR_ARCHIVE)->value != 0;
	const char *raw, *next;

	md5auto_due = false;

	/* -portable keeps to its own folder. The files of a mod can switch
	   r_md5 on, so a start with one never copies */
	if (is_portable || Cvar_VariableString("game")[0])
	{
		return;
	}

	/* but the last one, where the game writes: a server's download can make
	   a name there that a case-folding volume takes for pak0.pak */
	for (raw = FS_GetNextRawPath(NULL); (next = FS_GetNextRawPath(raw)) != NULL; raw = next)
	{
		if ((snprintf(md5auto_pak, sizeof(md5auto_pak), "%s/rerelease/%s/pak0.pak",
			raw, BASEDIRNAME) < (int)sizeof(md5auto_pak)) && Sys_IsFile(md5auto_pak))
		{
			break;
		}
	}

	if (!next)
	{
		return;
	}

	/* Once, the player gets the models. A 0 in the configuration tells no
	   choice: 1.0.0 saved it for each player who never touched the setting.
	   One of the command line is a choice. From now on r_md5 is the player's. */
	if (!given)
	{
		if (!Cvar_VariableValue("r_md5") && (!Cvar_Exists("r_md5") || Cvar_LoadWrote("r_md5")))
		{
			Cvar_SetByNobody("r_md5", "1");
		}

		Cvar_SetByNobody("cl_md5_given", "1");
	}

	md5auto_due = (Cvar_VariableValue("r_md5") != 0);
}

/* before each file: a copy that takes long says so, once */
static void
CL_MD5AutoTick(void)
{
	if (md5auto_said || (Sys_Milliseconds() - md5auto_began < md5auto_patience))
	{
		return;
	}

	md5auto_said = true;
	Com_Printf("Copying the detailed models of the re-release. This is done once.\n");

	/* CL_Init keeps the screen dark up to the first level */
	cls.disable_screen = false;
	SCR_UpdateScreen();
	cls.disable_screen = true;
}

void
CL_MD5AutoCopy(int patience)
{
	char why[256];
	upscale_gitcache_t git;
	md5import_count_t n;
	int copied;

	if (!md5auto_due)
	{
		return;
	}

	memset(&git, 0, sizeof(git));
	md5auto_began = Sys_Milliseconds();
	md5auto_patience = patience;
	md5auto_said = false;
	md5auto_due = false;

	copied = CL_MD5ImportMissing(md5auto_pak, FS_Gamedir(), CL_MD5ImportGit, &git,
		CL_MD5AutoTick, &n, why, sizeof(why));

	if (copied && !(n.copied + n.unchanged + n.refused))
	{
		Q_strlcpy(why, "it has no such models", sizeof(why));
		copied = 0;
	}

	if (!copied)
	{
		Com_Printf("The detailed models of the re-release were not copied from %s: %s. "
			"The next start tries again.\n", md5auto_pak, why);
		return;
	}

	if (n.copied)
	{
		Com_Printf("Copied the detailed models of the re-release from %s: %d files, %.1f MB, in %.2f seconds.\n",
			md5auto_pak, n.copied, n.copiedbytes / 1e6,
			(Sys_Milliseconds() - md5auto_began) / 1000.0);
	}

	if (n.refused)
	{
		Com_Printf("%d files of the detailed models of the re-release were left out: %s, in %s. "
			"The next start tries again.\n", n.refused, why, FS_Gamedir());
	}
}
