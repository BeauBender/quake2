/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * import_md5 (TASK269, src/client/cl_md5import.c): the allowlist of
 * names, the checks of a pak's header and directory, and runs on small
 * paks this file writes into the suite's scratch directory: the
 * allowlisted entries copied with their bytes, every refused and skipped
 * name left out, a malformed pak (an entry past the end, overflowing
 * arithmetic, data over the directory or the header, a directory past
 * the end or over the header, a bad ident or count) copying nothing, a
 * second run leaving the files unchanged, a changed file replaced, a
 * link or a directory at a final name left as it is, the git check, a
 * pak path that is not a regular file, the summary line and the
 * command's usage and refusal. Every file is written below
 * <t_tmpdir()>/md5imp/.
 *
 * =======================================================================
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/header/upscale.h"
#include "../../src/client/header/md5import.h"

/* ---- the pak writer ---- */

typedef struct
{
	const char *name;	/* copied into the 56 byte field */
	size_t namelen;		/* bytes of name copied; 0: strlen + 1 */
	const char *data;
	size_t len;		/* bytes of data; 0 with data: strlen */
	int setpos, pos;	/* setpos: pos replaces the real offset */
	int setlen, flen;	/* setlen: flen replaces the real length */
} t_md5ent_t;

typedef struct
{
	const char *ident;	/* NULL: "PACK" */
	int setdirofs, dirofs;
	int setdirlen, dirlen;
	size_t truncate;	/* when not 0, the file is cut to this size */
} t_md5hdr_t;

static void
md5_le32(unsigned char *p, int v)
{
	unsigned u = (unsigned)v;

	p[0] = u & 255;
	p[1] = (u >> 8) & 255;
	p[2] = (u >> 16) & 255;
	p[3] = (u >> 24) & 255;
}

static size_t
md5_datalen(const t_md5ent_t *e)
{
	if (!e->data)
	{
		return 0;
	}

	return e->len ? e->len : strlen(e->data);
}

/* writes the pak to <t_tmpdir()>/md5imp/<rel>; its full path into path */
static void
md5_pak(const char *rel, const t_md5ent_t *e, int n, const t_md5hdr_t *h,
		char *path, size_t pathsize)
{
	unsigned char *buf;
	char relpath[MAX_OSPATH];
	size_t size = MD5IMPORT_HEADER_SIZE, ofs, dirofs;
	int i;

	for (i = 0; i < n; i++)
	{
		size += md5_datalen(&e[i]) + MD5IMPORT_ENTRY_SIZE;
	}

	buf = calloc(1, size);
	T_REQUIRE(buf != NULL);
	ofs = MD5IMPORT_HEADER_SIZE;

	for (i = 0; i < n; i++)
	{
		memcpy(buf + ofs, e[i].data ? e[i].data : "", md5_datalen(&e[i]));
		ofs += md5_datalen(&e[i]);
	}

	dirofs = ofs;
	ofs = MD5IMPORT_HEADER_SIZE;

	for (i = 0; i < n; i++)
	{
		unsigned char *d = buf + dirofs + (size_t)i * MD5IMPORT_ENTRY_SIZE;
		size_t nl = e[i].namelen ? e[i].namelen : strlen(e[i].name) + 1;

		memcpy(d, e[i].name, nl > MD5IMPORT_NAME_SIZE ? MD5IMPORT_NAME_SIZE : nl);
		md5_le32(d + 56, e[i].setpos ? e[i].pos : (int)ofs);
		md5_le32(d + 60, e[i].setlen ? e[i].flen : (int)md5_datalen(&e[i]));
		ofs += md5_datalen(&e[i]);
	}

	memcpy(buf, (h && h->ident) ? h->ident : "PACK", 4);
	md5_le32(buf + 4, (h && h->setdirofs) ? h->dirofs : (int)dirofs);
	md5_le32(buf + 8, (h && h->setdirlen) ? h->dirlen :
		n * MD5IMPORT_ENTRY_SIZE);

	snprintf(relpath, sizeof(relpath), "md5imp/%s", rel);
	t_write_file(relpath, buf, (h && h->truncate) ? h->truncate : size);
	free(buf);
	snprintf(path, pathsize, "%s/%s", t_tmpdir(), relpath);
}

/* the game directory <t_tmpdir()>/md5imp/<rel>, made */
static void
md5_gamedir(const char *rel, char *out, size_t outsize)
{
	char keep[MAX_OSPATH];

	snprintf(keep, sizeof(keep), "md5imp/%s/.keep", rel);
	t_write_file(keep, "", 0);
	snprintf(out, outsize, "%s/md5imp/%s", t_tmpdir(), rel);
}

/* the git check for a scratch directory: outside, whatever holds it.
   It is asked about a directory that is there, before any is made. */
static int
md5_git_outside(void *ctx, const char *path)
{
	struct stat st;

	T_CHECK((stat(path, &st) == 0) && S_ISDIR(st.st_mode));

	if (ctx)
	{
		(*(int *)ctx)++;
	}

	return UPSCALE_GIT_OUTSIDE;
}

static int
md5_git_inside(void *ctx, const char *path)
{
	(void)ctx;
	(void)path;

	return UPSCALE_GIT_INSIDE;
}

/* the bytes of dir/name into buf: their count, or -1 when there is none */
static long
md5_read(const char *dir, const char *name, char *buf, size_t size)
{
	char path[MAX_OSPATH];
	FILE *f;
	long n;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	f = fopen(path, "rb");

	if (!f)
	{
		return -1;
	}

	n = (long)fread(buf, 1, size, f);
	fclose(f);

	return n;
}

static int
md5_exists(const char *dir, const char *name)
{
	char path[MAX_OSPATH];
	struct stat st;

	snprintf(path, sizeof(path), "%s/%s", dir, name);

	return lstat(path, &st) == 0;
}

/* the regular files below dir, at most 8 levels down */
static int
md5_count_files(const char *dir, int depth)
{
	char path[MAX_OSPATH];
	struct dirent *d;
	struct stat st;
	DIR *dp;
	int n = 0;

	if ((depth > 8) || !(dp = opendir(dir)))
	{
		return 0;
	}

	while ((d = readdir(dp)) != NULL)
	{
		if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, ".."))
		{
			continue;
		}

		snprintf(path, sizeof(path), "%s/%s", dir, d->d_name);

		if (lstat(path, &st) != 0)
		{
			continue;
		}

		if (S_ISDIR(st.st_mode))
		{
			n += md5_count_files(path, depth + 1);
		}
		else if (S_ISREG(st.st_mode))
		{
			n++;
		}
	}

	closedir(dp);

	return n;
}

/* ---- names ---- */

/* a name in a zeroed 56 byte field, as a pak holds it */
static md5import_class_t
md5_class(const char *name)
{
	char field[MD5IMPORT_NAME_SIZE];

	memset(field, 0, sizeof(field));
	memcpy(field, name, strlen(name) < sizeof(field) ? strlen(name) : sizeof(field));

	return CL_MD5ImportClassify(field);
}

TEST(md5import_classify_copies_the_allowlist)
{
	T_EQ_INT(md5_class("models/monsters/soldier/md5/tris.md5mesh"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/monsters/soldier/md5/tris.md5anim"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/monsters/soldier/md5/tris.md5scale"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/monsters/soldier/md5/skin.png"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/monsters/soldier/md5/skin_glow.png"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/items/x/md5/skin.tga"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/items/x/md5/skin.pcx"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/items/x/md5/skin.jpg"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/items/x/md5/SKIN.PNG"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/a/b/c/md5/w.MD5MESH"), MD5IMPORT_COPY);
	T_EQ_INT(md5_class("models/md5/x.md5anim"), MD5IMPORT_COPY);
}

TEST(md5import_classify_skips_the_rest)
{
	/* the 1997 paths and the re-release's maps, textures and md2s */
	T_EQ_INT(md5_class("models/monsters/soldier/tris.md2"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/monsters/soldier/skin.pcx"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("maps/base1.bsp"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("textures/e1u1/floor1_1.wal"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("mapdb.json"), MD5IMPORT_SKIP);
	/* not models/, not in an md5 directory, or another extension */
	T_EQ_INT(md5_class("players/male/md5/tris.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("Models/x/md5/tris.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/sub/tris.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5x/tris.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/amd5/tris.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("players/male/md5/flag1.md5scale"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/tris.md5scale"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/tris.md2"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/notes.txt"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/md5.md5mesh"), MD5IMPORT_SKIP);
	T_EQ_INT(md5_class("models/x/md5/a.png.txt"), MD5IMPORT_SKIP);
}

TEST(md5import_classify_refuses)
{
	char field[MD5IMPORT_NAME_SIZE];

	/* FS_SafeRelativeName */
	T_EQ_INT(md5_class(""), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/../x/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("../models/x/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/..md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("/models/x/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class(".models/x/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x:y/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models\\x\\md5\\a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("maps/../../x.bsp"), MD5IMPORT_REFUSE);
	/* scripts, containers, libraries and temporary names, anywhere */
	T_EQ_INT(md5_class("default.cfg"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/autoexec.cfg"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/AUTOEXEC.CFG"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/pak9.pak"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/pak9.pak.1"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.dylib"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.so"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.so.2.0"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.dll"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.lib"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/game.a"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/a.png.123.tmp"), MD5IMPORT_REFUSE);
	/* the allowlist's shape, but a name CL_UpscaleNameOk refuses */
	T_EQ_INT(md5_class("models/x y/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models//md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/.x/md5/a.md5mesh"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/.a.png"), MD5IMPORT_REFUSE);
	T_EQ_INT(md5_class("models/x/md5/\xc3\xa9.png"), MD5IMPORT_REFUSE);

	/* 56 bytes and no NUL: not terminated */
	memset(field, 'a', sizeof(field));
	memcpy(field, "models/x/md5/", 13);
	memcpy(field + sizeof(field) - 8, ".md5mesh", 8);
	T_EQ_INT(CL_MD5ImportClassify(field), MD5IMPORT_REFUSE);

	/* 55 bytes and the NUL: the longest name, copied */
	field[sizeof(field) - 1] = '\0';
	memcpy(field + sizeof(field) - 9, ".md5anim", 8);
	T_EQ_INT(strlen(field), 55);
	T_EQ_INT(CL_MD5ImportClassify(field), MD5IMPORT_COPY);
}

/* ---- the header and directory checks ---- */

static void
md5_hdr(unsigned char *h, const char *ident, int dirofs, int dirlen)
{
	memcpy(h, ident, 4);
	md5_le32(h + 4, dirofs);
	md5_le32(h + 8, dirlen);
}

static void
md5_dirent(unsigned char *d, const char *name, int pos, int len)
{
	memset(d, 0, MD5IMPORT_ENTRY_SIZE);
	memcpy(d, name, strlen(name));
	md5_le32(d + 56, pos);
	md5_le32(d + 60, len);
}

/* the header check, then the directory check, with why's text */
static int
md5_check(const unsigned char *h, const unsigned char *dir, long long size,
		char *why, size_t whysize)
{
	long long dirofs = -1;
	int count = -1;

	why[0] = '\0';

	if (!CL_MD5ImportCheck(h, NULL, size, &dirofs, &count, why, whysize))
	{
		return 0;
	}

	return CL_MD5ImportCheck(h, dir, size, &dirofs, &count, why, whysize);
}

TEST(md5import_check_header)
{
	unsigned char h[MD5IMPORT_HEADER_SIZE], dir[2 * MD5IMPORT_ENTRY_SIZE];
	char why[256];
	long long dirofs = 0;
	int count = 0;

	md5_dirent(dir, "a", 12, 4);
	md5_dirent(dir + 64, "b", 16, 4);

	/* a good one: 12 + 8 bytes of data, then the directory */
	md5_hdr(h, "PACK", 20, 128);
	T_EQ_INT(CL_MD5ImportCheck(h, NULL, 148, &dirofs, &count, why, sizeof(why)), 1);
	T_EQ_INT((int)dirofs, 20);
	T_EQ_INT(count, 2);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 1);
	/* an empty pak is a pak */
	md5_hdr(h, "PACK", 12, 0);
	T_EQ_INT(md5_check(h, dir, 12, why, sizeof(why)), 1);

	md5_hdr(h, "PACK", 20, 128);
	T_EQ_INT(md5_check(h, dir, 11, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "shorter than a pak header") != NULL);

	md5_hdr(h, "PAKC", 20, 128);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "not a pak") != NULL);

	md5_hdr(h, "PACK", 20, -64);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory length") != NULL);

	md5_hdr(h, "PACK", 20, 100);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory length") != NULL);

	md5_hdr(h, "PACK", 20, (MD5IMPORT_MAX_ENTRIES + 1) * 64);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "entries, more than") != NULL);

	/* the directory over the header, or past the end of the file */
	md5_hdr(h, "PACK", 4, 128);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory overlaps the header") != NULL);
	md5_hdr(h, "PACK", -8, 128);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory overlaps the header") != NULL);
	md5_hdr(h, "PACK", 21, 128);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory past the end") != NULL);
	md5_hdr(h, "PACK", 0x7fffffff, 128);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "directory past the end") != NULL);
}

TEST(md5import_check_entries)
{
	unsigned char h[MD5IMPORT_HEADER_SIZE], dir[2 * MD5IMPORT_ENTRY_SIZE];
	char why[256];

	md5_hdr(h, "PACK", 20, 128);

	/* past the end of the file */
	md5_dirent(dir, "a", 12, 4);
	md5_dirent(dir + 64, "b", 140, 9);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "entry 1 (b) lies past the end") != NULL);
	md5_dirent(dir + 64, "b", 149, 0);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "past the end") != NULL);
	/* filepos + filelen overflows 32 bits */
	md5_dirent(dir + 64, "b", 0x7fffffff, 0x7fffffff);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "past the end") != NULL);
	md5_dirent(dir + 64, "b", 16, 0x7fffffff);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "past the end") != NULL);
	/* negative */
	md5_dirent(dir + 64, "b", -4, 4);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "negative") != NULL);
	md5_dirent(dir + 64, "b", 16, -1);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "negative") != NULL);
	/* over the directory, at either end of it, or over the header */
	md5_dirent(dir + 64, "b", 16, 8);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "entry 1 (b) overlaps the directory") != NULL);
	md5_dirent(dir + 64, "b", 147, 1);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "overlaps the directory") != NULL);
	md5_dirent(dir + 64, "b", 8, 4);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "overlaps the header") != NULL);
	/* empty entries overlap nothing; data right before the directory is fine */
	md5_dirent(dir + 64, "b", 20, 0);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 1);
	md5_dirent(dir + 64, "b", 0, 0);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 1);
	md5_dirent(dir + 64, "b", 16, 4);
	T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 1);
	/* the name in why is cut at its field, terminated or not */
	{
		char zs[MD5IMPORT_NAME_SIZE + 3];

		memset(dir + 64, 'z', MD5IMPORT_NAME_SIZE);
		md5_le32(dir + 64 + 56, 140);
		md5_le32(dir + 64 + 60, 9);
		T_EQ_INT(md5_check(h, dir, 148, why, sizeof(why)), 0);
		memset(zs, 'z', MD5IMPORT_NAME_SIZE);
		zs[MD5IMPORT_NAME_SIZE] = ')';
		zs[MD5IMPORT_NAME_SIZE + 1] = '\0';
		T_CHECK(strstr(why, zs) != NULL);
		zs[MD5IMPORT_NAME_SIZE] = 'z';
		T_CHECK(strstr(why, zs) == NULL);
	}
}

/* entries that share bytes: one region copied many times over would
   write far more than the pak holds */
TEST(md5import_check_overlap)
{
	unsigned char h[MD5IMPORT_HEADER_SIZE], dir[3 * MD5IMPORT_ENTRY_SIZE];
	char why[256];

	/* 12 bytes of data at 12, then three entries at 24: 216 bytes */
	md5_hdr(h, "PACK", 24, 192);
	md5_dirent(dir, "a", 12, 8);
	md5_dirent(dir + 64, "b", 20, 4);

	/* the same region twice */
	md5_dirent(dir + 128, "c", 12, 8);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "share bytes") != NULL);
	T_CHECK(strstr(why, "(a)") != NULL);
	T_CHECK(strstr(why, "(c)") != NULL);
	/* inside another, and not its neighbour in the directory */
	md5_dirent(dir + 128, "c", 14, 2);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "entries 0 (a) and 2 (c) share bytes") != NULL);
	/* one byte over the next */
	md5_dirent(dir, "a", 12, 9);
	md5_dirent(dir + 128, "c", 12, 0);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "entries 0 (a) and 1 (b) share bytes") != NULL);

	/* adjacent entries share nothing, in either order */
	md5_dirent(dir, "a", 12, 8);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 1);
	md5_dirent(dir, "a", 20, 4);
	md5_dirent(dir + 64, "b", 12, 8);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 1);
	/* nor does an empty entry, wherever it points */
	md5_dirent(dir + 128, "c", 14, 0);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 1);
	md5_dirent(dir + 128, "c", 20, 0);
	T_EQ_INT(md5_check(h, dir, 216, why, sizeof(why)), 1);
}

/* ---- runs ---- */

static const char md5_mesh[] = "MD5Version 10\nnumMeshes 1\nmesh {\n\tshader \"skin\"\n}\n";
static const char md5_anim[] = "MD5Version 10\nnumFrames 2\n";
static const char md5_png[] = "\x89PNG\r\n\x1a\n\0\0\0\rIHDR binary";

/* the allowlisted entries and one of every refused and skipped kind */
static const t_md5ent_t md5_mixed[] = {
	{ "models/monsters/m/md5/tris.md5mesh", 0, md5_mesh },
	{ "models/monsters/m/md5/tris.md5anim", 0, md5_anim },
	{ "models/monsters/m/md5/tris.md5scale", 0, "{}" },
	{ "models/monsters/m/md5/skin.png", 0, md5_png, sizeof(md5_png) - 1 },
	{ "models/monsters/m/md5/skin_glow.tga", 0, "tga!" },
	{ "models/items/empty/md5/skin.png", 0, NULL },
	/* skipped */
	{ "models/monsters/m/tris.md2", 0, "IDP2" },
	{ "models/monsters/m/skin.pcx", 0, "pcx" },
	{ "models/monsters/m/md5/tris.md5skin", 0, "other" },
	{ "players/male/md5/tris.md5mesh", 0, md5_mesh },
	{ "maps/base1.bsp", 0, "IBSP" },
	{ "textures/e1u1/floor.wal", 0, "wal" },
	/* refused */
	{ "models/../evil/md5/x.md5mesh", 0, "dotdot" },
	{ "/tmp/md5/x.md5mesh", 0, "absolute" },
	{ "models/monsters/m/md5/autoexec.cfg", 0, "bind x quit" },
	{ "default.cfg", 0, "bind x quit" },
	{ "models/monsters/m/md5/pak1.pak", 0, "PACK" },
	{ "models/monsters/m/md5/game.dylib", 0, "lib" },
	{ "models/monsters/m/md5/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.md5mesh", 56, "unterminated" },
};

#define MD5_MIXED (int)(sizeof(md5_mixed) / sizeof(md5_mixed[0]))

TEST(md5import_copies_the_allowlist)
{
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256], buf[256], line[512];
	md5import_count_t n;
	int gits = 0;

	/* the last name is longer than its field: no NUL in the pak */
	T_CHECK(strlen(md5_mixed[MD5_MIXED - 1].name) > MD5IMPORT_NAME_SIZE);
	md5_pak("copy/pak0.pak", md5_mixed, MD5_MIXED, NULL, pak, sizeof(pak));
	md5_gamedir("copy/baseq2", game, sizeof(game));

	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, &gits, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 6);
	T_EQ_INT(n.unchanged, 0);
	T_EQ_INT(n.skipped, 6);
	T_EQ_INT(n.refused, 7);
	T_EQ_INT(n.failed, 0);
	T_EQ_INT((int)n.copiedbytes, (int)(strlen(md5_mesh) + strlen(md5_anim) +
		sizeof(md5_png) - 1 + 2 + 4));
	T_EQ_INT((int)n.unchangedbytes, 0);
	T_EQ_INT(gits, 6);

	/* the bytes, intact */
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/tris.md5mesh", buf, sizeof(buf)),
		(long)strlen(md5_mesh));
	T_EQ_MEM(buf, md5_mesh, strlen(md5_mesh));
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/tris.md5anim", buf, sizeof(buf)),
		(long)strlen(md5_anim));
	T_EQ_MEM(buf, md5_anim, strlen(md5_anim));
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/tris.md5scale", buf, sizeof(buf)), 2);
	T_EQ_MEM(buf, "{}", 2);
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/skin.png", buf, sizeof(buf)),
		(long)sizeof(md5_png) - 1);
	T_EQ_MEM(buf, md5_png, sizeof(md5_png) - 1);
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/skin_glow.tga", buf, sizeof(buf)), 4);
	T_EQ_INT(md5_read(game, "models/items/empty/md5/skin.png", buf, sizeof(buf)), 0);

	/* nothing else */
	T_CHECK(!md5_exists(game, "models/monsters/m/tris.md2"));
	T_CHECK(!md5_exists(game, "models/monsters/m/skin.pcx"));
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/tris.md5skin"));
	T_CHECK(!md5_exists(game, "players"));
	T_CHECK(!md5_exists(game, "maps"));
	T_CHECK(!md5_exists(game, "textures"));
	T_CHECK(!md5_exists(game, "evil"));
	T_CHECK(!md5_exists(game, "models/evil"));
	T_CHECK(!md5_exists(game, "../evil"));
	T_CHECK(!md5_exists(game, "tmp"));
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/autoexec.cfg"));
	T_CHECK(!md5_exists(game, "default.cfg"));
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/pak1.pak"));
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/game.dylib"));

	/* and no temporary file left: the six and the .keep */
	T_EQ_INT(md5_count_files(game, 0), 7);

	CL_MD5ImportSummary(&n, game, line, sizeof(line));
	T_REQUIRE(strlen(line) > 0);
	T_CHECK(strstr(line, "import_md5: copied 6 files (") != NULL);
	T_CHECK(strstr(line, ", unchanged 0 (0 bytes), skipped 6, refused 7, failed 0, into ") != NULL);
	T_CHECK(line[strlen(line) - 1] == '\n');
}

TEST(md5import_second_run_unchanged)
{
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256], buf[256], path[MAX_OSPATH];
	md5import_count_t n;
	struct stat before, after;
	FILE *f;

	md5_pak("again/pak0.pak", md5_mixed, MD5_MIXED, NULL, pak, sizeof(pak));
	md5_gamedir("again/baseq2", game, sizeof(game));

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 6);

	snprintf(path, sizeof(path), "%s/models/monsters/m/md5/tris.md5mesh", game);
	T_REQUIRE(stat(path, &before) == 0);

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.unchanged, 6);
	T_EQ_INT(n.skipped, 6);
	T_EQ_INT(n.refused, 7);
	T_EQ_INT(n.failed, 0);
	T_EQ_INT((int)n.copiedbytes, 0);
	T_EQ_INT((int)n.unchangedbytes, (int)(strlen(md5_mesh) + strlen(md5_anim) +
		sizeof(md5_png) - 1 + 2 + 4));
	/* left alone: the same file, not one written again */
	T_REQUIRE(stat(path, &after) == 0);
	T_EQ_INT((int)(after.st_ino == before.st_ino), 1);

	/* a file with other bytes, same size or not, is replaced */
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fwrite(md5_mesh, 1, strlen(md5_mesh), f);
	fclose(f);
	f = fopen(path, "r+b");
	T_REQUIRE(f != NULL);
	fputc('X', f);
	fclose(f);
	snprintf(path, sizeof(path), "%s/models/monsters/m/md5/skin.png", game);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs("short", f);
	fclose(f);

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 2);
	T_EQ_INT(n.unchanged, 4);
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/tris.md5mesh", buf, sizeof(buf)),
		(long)strlen(md5_mesh));
	T_EQ_MEM(buf, md5_mesh, strlen(md5_mesh));
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/skin.png", buf, sizeof(buf)),
		(long)sizeof(md5_png) - 1);
	T_EQ_MEM(buf, md5_png, sizeof(md5_png) - 1);
}

TEST(md5import_link_or_directory_left)
{
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256], buf[64], path[MAX_OSPATH],
		target[MAX_OSPATH];
	md5import_count_t n;
	struct stat st;

	md5_pak("link/pak0.pak", md5_mixed, 4, NULL, pak, sizeof(pak));
	md5_gamedir("link/baseq2", game, sizeof(game));
	t_write_file("md5imp/link/outside.txt", "outside", 7);
	t_write_file("md5imp/link/baseq2/models/monsters/m/md5/tris.md5anim/.keep", "", 0);

	snprintf(target, sizeof(target), "%s/md5imp/link/outside.txt", t_tmpdir());
	snprintf(path, sizeof(path), "%s/models/monsters/m/md5/tris.md5mesh", game);
	T_REQUIRE(symlink(target, path) == 0);

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 2);
	T_EQ_INT(n.refused, 2);
	/* the link is still a link, and what it points at is untouched */
	T_REQUIRE(lstat(path, &st) == 0);
	T_CHECK(S_ISLNK(st.st_mode));
	T_EQ_INT(md5_read(t_tmpdir(), "md5imp/link/outside.txt", buf, sizeof(buf)), 7);
	T_EQ_MEM(buf, "outside", 7);
	snprintf(path, sizeof(path), "%s/models/monsters/m/md5/tris.md5anim", game);
	T_REQUIRE(lstat(path, &st) == 0);
	T_CHECK(S_ISDIR(st.st_mode));
}

TEST(md5import_git_refused)
{
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256];
	md5import_count_t n;

	md5_pak("git/pak0.pak", md5_mixed, MD5_MIXED, NULL, pak, sizeof(pak));
	md5_gamedir("git/baseq2", game, sizeof(game));

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_inside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.refused, 13);
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/tris.md5mesh"));
	/* asked before any directory is made: none is left behind */
	T_CHECK(!md5_exists(game, "models"));
}

/* ---- something other than a directory where one is made (review
   round 2): the entry fails, the run goes on, and the engine does not
   quit, as Sys_Mkdir's fatal error would make it ---- */

static const t_md5ent_t md5_one_png[] = {
	{ "models/monsters/m/md5/a.png", 0, "png!" },
};

/* a run of md5_one_png into <rel>/baseq2: 1, and the one entry failed */
static void
md5_one_fails(const char *rel, const char *game)
{
	char pak[MAX_OSPATH], relpak[MAX_OSPATH], why[256];
	md5import_count_t n;

	snprintf(relpak, sizeof(relpak), "%s/pak0.pak", rel);
	md5_pak(relpak, md5_one_png, 1, NULL, pak, sizeof(pak));

	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.unchanged, 0);
	T_EQ_INT(n.refused, 0);
	T_EQ_INT(n.failed, 1);
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/a.png"));
}

/* a regular file at the entry's own md5 directory: a server's download
   can leave one there (models/monsters/tank/md5 has a '/' and no
   extension) */
TEST(md5import_file_at_md5_dir_fails)
{
	char game[MAX_OSPATH], buf[8], path[MAX_OSPATH];
	struct stat st;

	md5_gamedir("rvf/baseq2", game, sizeof(game));
	t_write_file("md5imp/rvf/baseq2/models/monsters/m/md5", "x", 1);

	md5_one_fails("rvf", game);

	/* the file is left as it was */
	snprintf(path, sizeof(path), "%s/models/monsters/m/md5", game);
	T_REQUIRE(lstat(path, &st) == 0);
	T_CHECK(S_ISREG(st.st_mode));
	T_EQ_INT(md5_read(game, "models/monsters/m/md5", buf, sizeof(buf)), 1);
	T_EQ_MEM(buf, "x", 1);
}

/* a directory of the path is a link to nothing: not climbed past, and
   nothing is made where it points */
TEST(md5import_dangling_link_dir_fails)
{
	char game[MAX_OSPATH], path[MAX_OSPATH], target[MAX_OSPATH];
	struct stat st;

	md5_gamedir("rvl/baseq2", game, sizeof(game));
	t_write_file("md5imp/rvl/baseq2/models/.keep", "", 0);
	snprintf(target, sizeof(target), "%s/md5imp/rvl/missing", t_tmpdir());
	snprintf(path, sizeof(path), "%s/models/monsters", game);
	T_REQUIRE(symlink(target, path) == 0);

	md5_one_fails("rvl", game);

	T_REQUIRE(lstat(path, &st) == 0);
	T_CHECK(S_ISLNK(st.st_mode));
	T_CHECK(lstat(target, &st) != 0);
}

/* a directory of the path is a link to one elsewhere: nothing is written
   there (FIX257) */
TEST(md5import_link_to_dir_fails)
{
	char game[MAX_OSPATH], path[MAX_OSPATH], target[MAX_OSPATH];

	md5_gamedir("rvd/baseq2", game, sizeof(game));
	t_write_file("md5imp/rvd/baseq2/models/.keep", "", 0);
	snprintf(target, sizeof(target), "%s/md5imp/rvd/elsewhere", t_tmpdir());
	T_REQUIRE(mkdir(target, 0755) == 0);
	snprintf(path, sizeof(path), "%s/models/monsters", game);
	T_REQUIRE(symlink(target, path) == 0);

	md5_one_fails("rvd", game);

	/* rmdir takes only an empty directory */
	T_EQ_INT(rmdir(target), 0);
}

/* a game directory such that the path of models/monsters/m/md5/a.png
   in it is total bytes long */
static void
md5_long_gamedir(const char *rel, size_t total, char *out, size_t outsize)
{
	char dir[MAX_OSPATH];
	size_t want = total - strlen("/models/monsters/m/md5/a.png");
	size_t head = strlen(t_tmpdir()) + strlen("/md5imp/");
	size_t len;

	Q_strlcpy(dir, rel, sizeof(dir));
	len = strlen(dir);
	T_REQUIRE(head + len + 2 < want);

	/* components of 100 bytes or fewer, none of them empty */
	while (head + len < want)
	{
		size_t n = want - head - len - 1;

		if (n > 100)
		{
			n = (n == 101) ? 50 : 100;
		}

		dir[len++] = '/';
		memset(dir + len, 'n', n);
		len += n;
		dir[len] = '\0';
	}

	md5_gamedir(dir, out, outsize);
	T_EQ_INT((int)strlen(out), (int)want);
}

/* the write fails after the directories were made: the path fits the
   system, its temporary name, which is longer, does not (FIX257) */
TEST(md5import_write_fails_leaves_no_dirs)
{
	char game[MAX_OSPATH];

	md5_long_gamedir("rvw", PATH_MAX - 2, game, sizeof(game));
	Cvar_Set("developer", "1");
	t_console_reset();
	md5_one_fails("rvw", game);
	Cvar_Set("developer", "0");
	T_CONSOLE_HAS(UPSCALE_SAY_WRITE);
	T_CHECK(!md5_exists(game, "models"));
}

/* what is at the name cannot be told, after the directories were made:
   they fit the system, the file's own path does not (FIX257). Where
   PATH_MAX is MAX_OSPATH the path is refused before that. */
TEST(md5import_unknown_entry_leaves_no_dirs)
{
	char game[MAX_OSPATH], pak[MAX_OSPATH], why[256];
	md5import_count_t n;

	md5_long_gamedir("rvu", PATH_MAX, game, sizeof(game));
	md5_pak("rvu/pak0.pak", md5_one_png, 1, NULL, pak, sizeof(pak));
	Cvar_Set("developer", "1");
	t_console_reset();
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	Cvar_Set("developer", "0");
	T_EQ_INT(n.refused, 1);
	T_EQ_INT(n.copied + n.unchanged + n.failed, 0);
#if PATH_MAX < MAX_OSPATH
	T_CONSOLE_HAS(UPSCALE_SAY_UNKNOWN);
#endif
	T_CHECK(!md5_exists(game, "models"));
}

/* the control: a regular file at a directory above the md5 one */
TEST(md5import_file_at_mid_dir_fails)
{
	char game[MAX_OSPATH], path[MAX_OSPATH];
	struct stat st;

	md5_gamedir("rvm/baseq2", game, sizeof(game));
	t_write_file("md5imp/rvm/baseq2/models/monsters", "x", 1);

	md5_one_fails("rvm", game);

	snprintf(path, sizeof(path), "%s/models/monsters", game);
	T_REQUIRE(lstat(path, &st) == 0);
	T_CHECK(S_ISREG(st.st_mode));
}

/* a directory that cannot be written: the mkdir below it fails */
TEST(md5import_unwritable_dir_fails)
{
	char game[MAX_OSPATH], path[MAX_OSPATH];

	md5_gamedir("rvw/baseq2", game, sizeof(game));
	t_write_file("md5imp/rvw/baseq2/models/.keep", "", 0);
	snprintf(path, sizeof(path), "%s/models", game);
	T_REQUIRE(chmod(path, 0555) == 0);

	if (access(path, W_OK) == 0)
	{
		/* a user no mode bit stops (root): nothing to show */
		T_REQUIRE(chmod(path, 0755) == 0);
		return;
	}

	md5_one_fails("rvw", game);

	T_CHECK(!md5_exists(game, "models/monsters"));
	/* the suite's scratch directory is removed after the run */
	T_REQUIRE(chmod(path, 0755) == 0);
}

/* a later entry below an earlier one that was copied as a file */
TEST(md5import_nested_under_copied_file_fails)
{
	static const t_md5ent_t nested[] = {
		{ "models/monsters/m/md5/x.png", 0, "png!" },
		{ "models/monsters/m/md5/x.png/md5/y.png", 0, "png?" },
	};
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256], buf[8];
	md5import_count_t n;

	md5_pak("rvn/pak0.pak", nested, 2, NULL, pak, sizeof(pak));
	md5_gamedir("rvn/baseq2", game, sizeof(game));

	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 1);
	T_EQ_INT(n.refused, 0);
	T_EQ_INT(n.failed, 1);
	T_EQ_INT(md5_read(game, "models/monsters/m/md5/x.png", buf, sizeof(buf)), 4);
	T_EQ_MEM(buf, "png!", 4);
}

/* a malformed pak: 0, why, and nothing below the game directory */
static void
md5_malformed(const char *name, const t_md5ent_t *e, int n,
		const t_md5hdr_t *h, const char *expect)
{
	char rel[MAX_OSPATH], pak[MAX_OSPATH], game[MAX_OSPATH], why[256];
	md5import_count_t c;

	snprintf(rel, sizeof(rel), "bad/%s.pak", name);
	md5_pak(rel, e, n, h, pak, sizeof(pak));
	snprintf(rel, sizeof(rel), "bad/%s", name);
	md5_gamedir(rel, game, sizeof(game));

	why[0] = '\0';
	memset(&c, 0, sizeof(c));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &c, why, sizeof(why)), 0);

	if (!strstr(why, expect))
	{
		T_EQ_STR(why, expect);
	}

	T_EQ_INT(c.copied, 0);
	T_CHECK(!md5_exists(game, "models"));
}

TEST(md5import_malformed_copies_nothing)
{
	/* a good entry first, so that a write would show */
	t_md5ent_t e[3] = {
		{ "models/monsters/m/md5/tris.md5mesh", 0, md5_mesh },
		{ "models/monsters/m/md5/tris.md5anim", 0, md5_anim },
		{ "models/monsters/m/md5/skin.png", 0, "png!" },
	};
	t_md5hdr_t h;
	size_t datalen = strlen(md5_mesh) + strlen(md5_anim) + 4;
	int dirofs = MD5IMPORT_HEADER_SIZE + (int)datalen;

	/* an entry past the end of the file */
	e[2].setpos = 1;
	e[2].pos = dirofs + 3 * 64 - 2;
	md5_malformed("pastend", e, 3, NULL, "entry 2 (models/monsters/m/md5/skin.png) lies past the end");
	e[2].setpos = 0;
	e[2].setlen = 1;
	e[2].flen = 0x7fffffff;
	md5_malformed("toolong", e, 3, NULL, "lies past the end");
	e[2].setpos = 1;
	e[2].pos = 0x7fffffff;
	md5_malformed("overflow", e, 3, NULL, "lies past the end");
	e[2].pos = -1;
	e[2].flen = 4;
	md5_malformed("negative", e, 3, NULL, "negative");

	/* an entry over the directory, or over the header */
	e[2].pos = dirofs - 2;
	md5_malformed("overdir", e, 3, NULL, "entry 2 (models/monsters/m/md5/skin.png) overlaps the directory");
	e[2].pos = 4;
	md5_malformed("overhdr", e, 3, NULL, "overlaps the header");

	/* an entry over another: the mesh's bytes, as a png */
	e[2].pos = MD5IMPORT_HEADER_SIZE;
	md5_malformed("shared", e, 3, NULL,
		"entries 0 (models/monsters/m/md5/tris.md5mesh) and 2 (models/monsters/m/md5/skin.png) share bytes");
	e[2].pos = MD5IMPORT_HEADER_SIZE + (int)strlen(md5_mesh) - 1;
	md5_malformed("shared1", e, 3, NULL, "share bytes");
	e[2].setpos = 0;
	e[2].setlen = 0;

	/* the directory over the header, or past the end */
	memset(&h, 0, sizeof(h));
	h.setdirofs = 1;
	h.dirofs = 8;
	md5_malformed("dirhdr", e, 3, &h, "directory overlaps the header");
	h.dirofs = dirofs + 1;
	md5_malformed("dirpast", e, 3, &h, "directory past the end");

	memset(&h, 0, sizeof(h));
	h.ident = "IDPK";
	md5_malformed("ident", e, 3, &h, "not a pak");
	memset(&h, 0, sizeof(h));
	h.setdirlen = 1;
	h.dirlen = 3 * 64 - 1;
	md5_malformed("dirlen", e, 3, &h, "directory length");
	h.dirlen = (MD5IMPORT_MAX_ENTRIES + 1) * 64;
	md5_malformed("count", e, 3, &h, "entries, more than 65536");
	memset(&h, 0, sizeof(h));
	h.truncate = 10;
	md5_malformed("short", e, 3, &h, "shorter than a pak header");
	h.truncate = (size_t)dirofs + 3 * 64 - 1;
	md5_malformed("cut", e, 3, &h, "directory past the end");
}

/* one allowlisted entry one byte over MD5IMPORT_MAX_FILE: a sparse
   pak, its data a hole (ftruncate), only the header and directory
   written */
TEST(md5import_entry_over_the_size_cap_refused)
{
	unsigned char hdr[MD5IMPORT_HEADER_SIZE], ent[MD5IMPORT_ENTRY_SIZE];
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256];
	const long long len = (long long)MD5IMPORT_MAX_FILE + 1;
	const long long dirofs = MD5IMPORT_HEADER_SIZE + len;
	md5import_count_t n;
	int fd;

	t_write_file("md5imp/big/pak0.pak", "", 0);
	snprintf(pak, sizeof(pak), "%s/md5imp/big/pak0.pak", t_tmpdir());
	md5_gamedir("big/baseq2", game, sizeof(game));

	md5_hdr(hdr, "PACK", (int)dirofs, MD5IMPORT_ENTRY_SIZE);
	md5_dirent(ent, "models/monsters/m/md5/huge.png", MD5IMPORT_HEADER_SIZE, (int)len);
	fd = open(pak, O_WRONLY);
	T_REQUIRE(fd >= 0);
	T_REQUIRE(ftruncate(fd, (off_t)(dirofs + MD5IMPORT_ENTRY_SIZE)) == 0);
	T_REQUIRE(pwrite(fd, hdr, sizeof(hdr), 0) == (ssize_t)sizeof(hdr));
	T_REQUIRE(pwrite(fd, ent, sizeof(ent), (off_t)dirofs) == (ssize_t)sizeof(ent));
	close(fd);

	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.failed, 0);
	T_EQ_INT((int)n.copiedbytes, 0);
	T_CHECK(!md5_exists(game, "models/monsters/m/md5/huge.png"));

	T_REQUIRE(unlink(pak) == 0);
}

/* the write directory plus the name one byte too long for MAX_OSPATH
   is refused; one byte shorter passes that check, then fails: the
   system takes no path that long (ENAMETOOLONG), so no directory of it
   can be looked at */
TEST(md5import_path_too_long_refused)
{
	static const t_md5ent_t one[] = {
		{ "models/monsters/m/md5/a.png", 0, "png!" },
	};
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256];
	size_t want, len, k;
	md5import_count_t n;

	md5_pak("long/pak0.pak", one, 1, NULL, pak, sizeof(pak));

	/* <t_tmpdir()>/md5imp/long/aaa.../aaa..., cut to want bytes */
	want = MAX_OSPATH - 1 - strlen(one[0].name);
	snprintf(game, sizeof(game), "%s/md5imp/long", t_tmpdir());
	len = strlen(game);
	T_REQUIRE(len + 2 < want);

	/* components of 199 bytes, each led by its '/' */
	for (k = 0; len < want; k++)
	{
		game[len++] = ((k % 200) == 0) ? '/' : 'a';
	}

	game[len] = '\0';

	if (game[len - 1] == '/')
	{
		game[len - 1] = 'b';
	}

	/* gamedir + '/' + name == MAX_OSPATH: refused */
	T_EQ_INT(strlen(game) + 1 + strlen(one[0].name), MAX_OSPATH);
	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.failed, 0);

	/* one byte shorter: past the length check */
	game[len - 1] = '\0';

	if (game[len - 2] == '/')
	{
		game[len - 2] = 'b';
	}

	memset(&n, 0x55, sizeof(n));
	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 0);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.failed, 1);
}

TEST(md5import_pak_path_refused)
{
	char game[MAX_OSPATH], path[MAX_OSPATH], why[256];
	md5import_count_t n;

	md5_gamedir("path/baseq2", game, sizeof(game));

	/* a directory */
	snprintf(path, sizeof(path), "%s/md5imp/path", t_tmpdir());
	T_EQ_INT(CL_MD5ImportPak(path, game, md5_git_outside, NULL, &n, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "not a regular file") != NULL);
	/* nothing there */
	snprintf(path, sizeof(path), "%s/md5imp/path/missing.pak", t_tmpdir());
	T_EQ_INT(CL_MD5ImportPak(path, game, md5_git_outside, NULL, &n, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "cannot be opened") != NULL);
	/* a FIFO is refused without blocking on its open */
	snprintf(path, sizeof(path), "%s/md5imp/path/fifo.pak", t_tmpdir());
	T_REQUIRE(mkfifo(path, 0600) == 0);
	T_EQ_INT(CL_MD5ImportPak(path, game, md5_git_outside, NULL, &n, why, sizeof(why)), 0);
	T_CHECK(strstr(why, "not a regular file") != NULL);
	T_CHECK(!md5_exists(game, "models"));
}

TEST(md5import_pak_untouched)
{
	char pak[MAX_OSPATH], game[MAX_OSPATH], why[256];
	md5import_count_t n;
	struct stat before, after;

	md5_pak("ro/pak0.pak", md5_mixed, MD5_MIXED, NULL, pak, sizeof(pak));
	md5_gamedir("ro/baseq2", game, sizeof(game));
	/* read-only, as the player's copy is */
	T_REQUIRE(chmod(pak, 0444) == 0);
	T_REQUIRE(stat(pak, &before) == 0);

	T_EQ_INT(CL_MD5ImportPak(pak, game, md5_git_outside, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 6);
	T_REQUIRE(stat(pak, &after) == 0);
	T_EQ_INT((int)(after.st_size == before.st_size), 1);
	T_EQ_INT((int)(after.st_mtime == before.st_mtime), 1);
	/* and not mounted: no name of it reaches the search path */
	T_EQ_INT(FS_LoadFile("maps/base1.bsp", NULL), -1);
	T_EQ_INT(FS_LoadFile("models/monsters/m/md5/tris.md5mesh", NULL), -1);
}

/* the command's line, as the console runs it */
static void
md5_run(const char *line)
{
	char text[256];

	Q_strlcpy(text, line, sizeof(text));
	Cmd_TokenizeString(text, false);
	t_console_reset();
	CL_MD5Import_f();
}

TEST(md5import_command)
{
	stub_client_cvars();
	cls.state = ca_disconnected;
	cl.attractloop = false;

	md5_run("import_md5");
	T_CONSOLE_HAS("usage: import_md5 <path");
	md5_run("import_md5 a b");
	T_CONSOLE_HAS("usage: import_md5 <path");

	/* refused while a demo plays */
	cl.attractloop = true;
	md5_run("import_md5 /nonexistent/pak0.pak");
	T_CONSOLE_HAS("import_md5: refused from a server's or a demo's text");
	cl.attractloop = false;

	/* a pak that is not there: one line, and why (or the git refusal of
	   the suite's own game directory, when the scratch directory is in
	   a work tree) */
	md5_run("import_md5 /nonexistent/pak0.pak");

	if (CL_UpscaleDirInGitTree(FS_Gamedir()))
	{
		T_CONSOLE_HAS("import_md5: refusing to write: ");
	}
	else
	{
		T_CONSOLE_HAS("import_md5: /nonexistent/pak0.pak: cannot be opened");
		T_CONSOLE_HAS(", nothing written\n");
	}
}

/* the command's own git check (CL_MD5ImportGit), on a real pak: a work
   tree that starts below the write directory, at the deepest directory
   of the entry's path that is there, refuses the entry. The write
   directory itself is outside any work tree, or the command refuses
   before it reads the pak (CL_UpscaleDirInGitTree). The check looks
   only for a .git entry, so a .git directory made here is a work tree
   to it. Asked about that directory's parent instead (as
   CL_UpscalePathInGitTree would ask), it would copy the file. */
TEST(md5import_command_git_check_of_the_deepest_dir)
{
	static const t_md5ent_t one[] = {
		{ "models/gitcb/m/md5/a.png", 0, "png!" },
	};
	char pak[MAX_OSPATH], line[256], models[MAX_OSPATH], top[MAX_OSPATH],
		gitdir[MAX_OSPATH], path[MAX_OSPATH];
	const char *game;

	stub_client_cvars();
	cls.state = ca_disconnected;
	cl.attractloop = false;
	game = FS_Gamedir();

	if (CL_UpscaleDirInGitTree(game))
	{
		/* the suite's scratch directory is in a work tree: the command
		   refuses before the check this test is about */
		md5_run("import_md5 /nonexistent/pak0.pak");
		T_CONSOLE_HAS("import_md5: refusing to write: ");
		return;
	}

	md5_pak("gitcb/pak0.pak", one, 1, NULL, pak, sizeof(pak));
	snprintf(models, sizeof(models), "%s/models", game);
	T_REQUIRE((mkdir(models, 0755) == 0) || (errno == EEXIST));
	snprintf(top, sizeof(top), "%s/models/gitcb", game);
	T_REQUIRE(mkdir(top, 0755) == 0);
	snprintf(gitdir, sizeof(gitdir), "%s/.git", top);
	T_REQUIRE(mkdir(gitdir, 0755) == 0);

	T_REQUIRE(snprintf(line, sizeof(line), "import_md5 %s", pak) < (int)sizeof(line));
	md5_run(line);
	T_CONSOLE_HAS("import_md5: copied 0 files (0 bytes), unchanged 0 (0 bytes), "
		"skipped 0, refused 1, failed 0, into ");
	T_CHECK(!md5_exists(game, "models/gitcb/m"));

	/* the write directory is on the search path: leave nothing there
	   (a.png and its directories only when the check let it through) */
	snprintf(path, sizeof(path), "%s/m/md5/a.png", top);
	unlink(path);
	snprintf(path, sizeof(path), "%s/m/md5", top);
	rmdir(path);
	snprintf(path, sizeof(path), "%s/m", top);
	rmdir(path);
	T_CHECK(rmdir(gitdir) == 0);
	T_CHECK(rmdir(top) == 0);
	rmdir(models);
}

extern sizebuf_t cmd_text;	/* src/common/cmdparser.c */

#define MD5_REFUSAL "import_md5: refused from a server's or a demo's text"

/* the other two legs of CL_UpscaleAllowed at this call site: a line a
   server sent, and a connection to a remote server */
TEST(md5import_command_refused_from_server_text_and_remote)
{
	stub_client_cvars();
	cls.state = ca_disconnected;
	cl.attractloop = false;

	if (!Cmd_Exists("import_md5"))
	{
		/* as CL_InitLocal registers it (TASK284) */
		Cmd_AddPlayerCommand("import_md5", CL_MD5Import_f,
			MD5IMPORT_SERVER_REFUSAL);
	}

	/* the server's text, run by the real command buffer */
	SZ_Clear(&cmd_text);
	t_console_reset();
	Cbuf_AddServerText("import_md5 /nonexistent/pak0.pak\n");
	Cbuf_Execute();
	T_CONSOLE_HAS(MD5_REFUSAL);
	T_CHECK(!strstr(t_console(), "cannot be opened"));
	T_CHECK(!strstr(t_console(), "refusing to write"));

	/* the player's own line, the same state: not refused */
	SZ_Clear(&cmd_text);
	t_console_reset();
	Cbuf_AddText("import_md5 /nonexistent/pak0.pak\n");
	Cbuf_Execute();
	T_CHECK(!strstr(t_console(), MD5_REFUSAL));

	/* connected to a server that is not this machine */
	cls.state = ca_active;
	memset(&cls.netchan.remote_address, 0, sizeof(cls.netchan.remote_address));
	cls.netchan.remote_address.type = NA_IP;
	cls.netchan.remote_address.ip[0] = 192;
	cls.netchan.remote_address.ip[2] = 2;
	cls.netchan.remote_address.ip[3] = 1;
	cls.netchan.remote_address.port = BigShort(PORT_SERVER);
	T_CHECK(!NET_IsLocalAddress(cls.netchan.remote_address));
	md5_run("import_md5 /nonexistent/pak0.pak");
	T_CONSOLE_HAS(MD5_REFUSAL);
	T_CHECK(!strstr(t_console(), "cannot be opened"));

	cls.state = ca_disconnected;
	memset(&cls.netchan.remote_address, 0, sizeof(cls.netchan.remote_address));
	SZ_Clear(&cmd_text);
}
