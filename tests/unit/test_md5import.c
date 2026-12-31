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
 * command's usage and refusal. Then the copy that a start makes by itself
 * (TASK422): the first start and later ones, the starts that copy nothing,
 * what goes wrong, a kill before each file, the player's own models and the
 * line on the screen. Every file is written below <t_tmpdir()>/md5imp/.
 *
 * =======================================================================
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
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

	T_EQ_INT(CL_MD5ImportMissing(pak, game, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 1);
	T_EQ_INT(n.copied, 0);
	T_EQ_STR(why, "models/monsters/m/md5/huge.png is too large");
	T_CHECK(!md5_exists(game, "models"));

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
	T_EQ_INT(CL_MD5ImportMissing(pak, game, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 1);
	T_EQ_STR(why, "the path of models/monsters/m/md5/a.png is too long");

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
	T_EQ_INT(CL_MD5ImportMissing(pak, game, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.refused, 1);
	T_EQ_STR(why, "models cannot be looked at");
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

/* ---- by itself, at the start of the game (TASK422) ---- */

/* two models, their meshes first, as a pak may have them, and what is not copied */
static const t_md5ent_t md5_two[] = {
	{ "models/monsters/a/md5/tris.md5mesh", 0, md5_mesh },
	{ "models/monsters/a/md5/tris.md5anim", 0, md5_anim },
	{ "models/monsters/a/md5/skin.png", 0, md5_png, sizeof(md5_png) - 1 },
	{ "models/weapons/b/md5/tris.md5mesh", 0, md5_mesh },
	{ "models/weapons/b/md5/tris.md5anim", 0, md5_anim },
	{ "models/weapons/b/md5/tris.md5scale", 0, "{}" },
	/* skipped and refused */
	{ "maps/base1.bsp", 0, "IBSP" },
	{ "models/monsters/a/tris.md2", 0, "IDP2" },
	{ "default.cfg", 0, "bind x quit" },
	{ "models/../evil/md5/x.md5mesh", 0, "dotdot" },
};

#define MD5_TWO ((int)(sizeof(md5_two) / sizeof(md5_two[0])))
#define MD5_TWO_FILES 6

#define MD5_AUTO_DONE "Copied the detailed models of the re-release from "
#define MD5_AUTO_FAILED "The detailed models of the re-release were not copied from "
#define MD5_AUTO_LEFT " files of the detailed models of the re-release were left out: "

/* the re-release in the game folder md5imp/<data> */
static void
md5_rerelease(const char *data, const t_md5ent_t *e, int n, const t_md5hdr_t *h)
{
	char rel[MAX_OSPATH], pak[MAX_OSPATH];

	snprintf(rel, sizeof(rel), "%s/rerelease/baseq2/pak0.pak", data);
	md5_pak(rel, e, n, h, pak, sizeof(pak));
}

static qboolean md5_portable;	/* with -portable, which writes beside the test */
static char *md5_line;	/* what the command line has for r_md5, NULL for nothing */

static void
md5_forget(const char *name)
{
	cvar_t **v;

	for (v = &cvar_vars; *v; v = &(*v)->next)
	{
		if (!strcmp((*v)->name, name))
		{
			*v = (*v)->next;
			return;
		}
	}
}

/* A start of the client as far as CL_Init has it, in a child: the home
   directory and the game folder are md5imp/<home> and md5imp/<data>, and the
   configuration is the one in there (md5_config, md5_end), if any. */
static void
md5_start(const char *home, const char *data, int patience)
{
	char *argv[] = { "quake2", "+set", "r_md5", md5_line };
	char empty[MAX_QPATH], dir[MAX_OSPATH], folder[MAX_OSPATH];

	snprintf(empty, sizeof(empty), "%s/empty", home);
	md5_gamedir(empty, dir, sizeof(dir));
	T_REQUIRE(chdir(dir) == 0);
	*strrchr(dir, '/') = '\0';
	setenv("HOME", dir, 1);
	unsetenv("XDG_DATA_HOME");
	sys_sandbox_home = false;
	is_portable = md5_portable;
	Sys_ForgetHomeDir();
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);
	md5_forget("r_md5");
	md5_forget("cl_md5_given");

	/* as in Qcommon_Init */
	COM_InitArgv(md5_line ? 4 : 1, argv);
	Cbuf_AddEarlyCommands(false);
	Cbuf_Execute();
	md5_gamedir(data, folder, sizeof(folder));
	FS_ShutdownFilesystem();
	Q_strlcpy(datadir, folder, MAX_OSPATH);
	FS_InitFilesystem();
	Qcommon_ExecConfigs(true);

	stub_client_cvars();
	cls.disable_screen = true;
	t_console_rearm();
	t_console_reset();
	CL_MD5AutoBegin();
	Cvar_Get("r_md5", "0", CVAR_ARCHIVE);	/* the renderer's */
	CL_MD5AutoCopy(patience);
}

/* config.cfg of the last start's player, text and no more */
static void
md5_config(const char *text)
{
	char path[MAX_OSPATH];
	FILE *f;

	snprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs(text, f);
	fclose(f);
}

/* the last start's game ends, and saves its settings */
static void
md5_end(void)
{
	char path[MAX_OSPATH];
	FILE *f;

	snprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	Cvar_WriteVariables(f);
	fclose(f);
}

/* how often text is in the console */
static int
md5_said(const char *text)
{
	const char *at = t_console();
	int n = 0;

	while ((at = strstr(at, text)) != NULL)
	{
		at += strlen(text);
		n++;
	}

	return n;
}

static void
md5_child(void (*fn)(void *), void *arg)
{
	char out[8192];
	const int status = t_expect_exit(fn, arg, out, sizeof(out));

	if (status != 0)
	{
		t_fail(__FILE__, __LINE__, "child: status %d; it said:\n%s", status, out);
	}
}

static void
md5_auto_first_child(void *arg)
{
	char path[MAX_OSPATH], buf[256];
	struct stat before, after;
	int files;

	(void)arg;
	md5_rerelease("first/q2", md5_two, MD5_TWO, NULL);
	md5_start("first/home", "first/q2", 60000);

	/* on, and saved as the player's */
	T_EQ_STR(Cvar_VariableString("r_md5"), "1");
	T_CHECK(Cvar_FindVar("r_md5")->flags & CVAR_ARCHIVE);
	T_CHECK(!Cvar_ServerWrote("r_md5"));
	T_EQ_STR(Cvar_VariableString("cl_md5_given"), "1");

	/* the six files, found by the game, and one line about them */
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), MD5_TWO_FILES);
	T_EQ_INT(FS_LoadFile("models/monsters/a/md5/tris.md5mesh", NULL), (int)strlen(md5_mesh));
	T_EQ_INT(md5_read(FS_Gamedir(), "models/monsters/a/md5/skin.png", buf, sizeof(buf)),
		(long)sizeof(md5_png) - 1);
	T_EQ_MEM(buf, md5_png, sizeof(md5_png) - 1);
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_CONSOLE_HAS("q2/rerelease/baseq2/pak0.pak: 6 files, ");
	T_EQ_INT(md5_said("\n"), 1);

	/* nothing else of the pak, which is not mounted */
	T_EQ_INT(FS_LoadFile("maps/base1.bsp", NULL), -1);
	T_EQ_INT(FS_LoadFile("models/monsters/a/tris.md2", NULL), -1);
	T_EQ_INT(FS_LoadFile("default.cfg", NULL), -1);
	T_CHECK(!md5_exists(FS_Gamedir(), "evil"));

	/* a later start: not a file is written, and not a word is said */
	snprintf(path, sizeof(path), "%s/models/monsters/a/md5/tris.md5mesh", FS_Gamedir());
	T_REQUIRE(stat(path, &before) == 0);
	md5_end();
	files = md5_count_files(FS_Gamedir(), 0);
	md5_start("first/home", "first/q2", 0);
	T_REQUIRE(stat(path, &after) == 0);
	T_CHECK(after.st_ino == before.st_ino);
	T_EQ_INT(md5_count_files(FS_Gamedir(), 0), files);
	T_EQ_STR(t_console(), "");

	/* over with the start: another call finds nothing to do */
	T_REQUIRE(unlink(path) == 0);
	CL_MD5AutoCopy(0);
	T_CHECK(!md5_exists(FS_Gamedir(), "models/monsters/a/md5/tris.md5mesh"));

	/* and the next start brings back what is missing, that alone */
	md5_start("first/home", "first/q2", 60000);
	T_CHECK(md5_exists(FS_Gamedir(), "models/monsters/a/md5/tris.md5mesh"));
	T_CONSOLE_HAS(": 1 files, ");
}

TEST(md5auto_first_start_and_later_ones)
{
	md5_child(md5_auto_first_child, NULL);
}

/* the starts that copy nothing, say nothing and leave r_md5 as it is */
static const struct
{
	const char *what;
	int pak, portable;	/* the re-release is there (2: where the game writes), -portable */
	const char *mod;
	char *line;		/* r_md5 of the command line */
	const char *config;	/* what is saved */
	const char *r_md5, *given;	/* and what they are after the start */
} md5_not[] = {
	{ "no re-release", 0, 0, "", NULL, "", "0", "0" },
	{ "no re-release, fine models on", 0, 0, "", NULL, "set r_md5 1\n", "1", "0" },
	{ "no re-release any more", 0, 0, "", NULL, "set r_md5 0\nset cl_md5_given 1\n", "0", "1" },
	{ "fine models off since", 1, 0, "", NULL, "set r_md5 0\nset cl_md5_given 1\n", "0", "1" },
	{ "fine models off on the command line", 1, 0, "", "0", "", "0", "1" },
	{ "the same, and off in the file", 1, 0, "", "0", "set r_md5 0\n", "0", "1" },
	{ "the same, and on in the file", 1, 0, "", "0", "set r_md5 1\n", "0", "1" },
	{ "where a server's files go", 2, 0, "", NULL, "", "0", "0" },
	{ "-portable", 1, 1, "", NULL, "", "0", "0" },
	{ "a mod", 1, 0, "xatrix", NULL, "", "0", "0" },
	{ "a mod, for one who has them", 1, 0, "xatrix", NULL, "set r_md5 1\nset cl_md5_given 1\n", "1", "1" },
	{ "a mod that switches it on", 1, 0, "xatrix", NULL, "set r_md5 1\n", "1", "0" },
};

static void
md5_auto_not_child(void *arg)
{
	const int i = *(const int *)arg;
	char home[64], data[64], root[MAX_OSPATH], from[MAX_OSPATH];
	int files;

	snprintf(home, sizeof(home), "not%d/home", i);
	snprintf(data, sizeof(data), "not%d/q%d", i, md5_not[i].pak + 1);

	if (md5_not[i].pak)
	{
		md5_rerelease(data, md5_two, MD5_TWO, NULL);
	}

	/* what a start writes without any of this */
	md5_start(home, "nothing/q2", 0);
	md5_config(md5_not[i].config);

	if (md5_not[i].pak == 2)
	{
		Q_strlcpy(root, FS_Gamedir(), sizeof(root));
		Q_strlcpy(strrchr(root, '/'), "/rerelease", 11);
		snprintf(from, sizeof(from), "%s/md5imp/%s/rerelease", t_tmpdir(), data);
		T_REQUIRE(rename(from, root) == 0);
		T_CHECK(md5_exists(root, "baseq2/pak0.pak"));
	}

	snprintf(from, sizeof(from), "%s/md5imp/%s", t_tmpdir(), home);
	files = md5_count_files(from, 0);
	T_CHECK(files > 0);

	md5_portable = md5_not[i].portable;
	md5_line = md5_not[i].line;
	Cvar_FullSet("game", md5_not[i].mod, CVAR_LATCH | CVAR_SERVERINFO);
	md5_start(home, data, 0);
	T_EQ_INT(md5_said("re-release"), 0);
	T_EQ_STR(Cvar_VariableString("r_md5"), md5_not[i].r_md5);
	T_EQ_STR(Cvar_VariableString("cl_md5_given"), md5_not[i].given);
	T_CHECK(Cvar_FindVar("cl_md5_given")->flags & CVAR_ARCHIVE);
	T_EQ_INT(md5_count_files(from, 0), files);
	T_CHECK(!md5_exists(FS_Gamedir(), "models"));
}

TEST(md5auto_starts_that_copy_nothing)
{
	int i;

	for (i = 0; i < (int)(sizeof(md5_not) / sizeof(md5_not[0])); i++)
	{
		const int failures = t_failures();

		md5_child(md5_auto_not_child, &i);

		if (t_failures() != failures)
		{
			t_fail(__FILE__, __LINE__, "that was: %s", md5_not[i].what);
		}
	}
}

/* every version before this one saved r_md5 0 for everybody: the first start
   that finds the re-release switches it on over that, and no later one does */
static void
md5_auto_once_child(void *arg)
{
	const qboolean before = (arg != NULL);	/* a start without the folder comes first */
	const char *home = before ? "once2/home" : "once/home", *data = before ? "once2/q2" : "once/q2";
	char models[MAX_OSPATH];
	int i;

	md5_start(home, data, 0);
	T_EQ_STR(Cvar_VariableString("cl_md5_given"), "0");
	md5_config("set r_md5 \"0\"\n");

	if (before)
	{
		md5_start(home, data, 0);
		T_EQ_STR(t_console(), "");
		T_EQ_STR(Cvar_VariableString("r_md5"), "0");
		T_EQ_STR(Cvar_VariableString("cl_md5_given"), "0");
		md5_end();
	}

	/* the folder is there */
	md5_rerelease(data, md5_two, MD5_TWO, NULL);
	md5_start(home, data, 60000);
	T_EQ_STR(Cvar_VariableString("r_md5"), "1");
	T_EQ_STR(Cvar_VariableString("cl_md5_given"), "1");
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), MD5_TWO_FILES);

	/* the player switches it off, and removes the files */
	Cvar_Set("r_md5", "0");
	md5_end();
	snprintf(models, sizeof(models), "%s/models", FS_Gamedir());
	T_REQUIRE(rename(models, va("%s/away", FS_Gamedir())) == 0);

	for (i = 0; i < 3; i++)
	{
		md5_start(home, data, 0);
		T_EQ_STR(t_console(), "");
		T_EQ_STR(Cvar_VariableString("r_md5"), "0");
		T_CHECK(!md5_exists(FS_Gamedir(), "models"));

		if (i == 1)
		{
			/* the marker says what was done, and is no setting to reset */
			Cbuf_AddText("resetall\n");
			Cbuf_Execute();
			T_EQ_STR(Cvar_VariableString("cl_md5_given"), "1");
		}

		md5_end();
	}
}

TEST(md5auto_switched_on_once)
{
	int before = 1;

	md5_child(md5_auto_once_child, NULL);
	md5_child(md5_auto_once_child, &before);
}

/* a value of the player's that is on already stays as it is */
static void
md5_auto_two_child(void *arg)
{
	(void)arg;
	md5_start("two/home", "two/q2", 0);
	md5_config("set r_md5 \"2\"\n");
	md5_rerelease("two/q2", md5_two, MD5_TWO, NULL);
	md5_start("two/home", "two/q2", 60000);
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_EQ_STR(Cvar_VariableString("r_md5"), "2");
	T_EQ_STR(Cvar_VariableString("cl_md5_given"), "1");
}

TEST(md5auto_keeps_a_value_that_is_on)
{
	md5_child(md5_auto_two_child, NULL);
}

/* what keeps the models away, made and taken away again */
enum
{
	MD5_BAD_CUT, MD5_BAD_IDENT, MD5_BAD_EMPTY, MD5_BAD_RIGHTS, MD5_BAD_GIT,
	MD5_BAD_FILE, MD5_BAD_ROOM, MD5_BADS
};

static const char *const md5_bad_says[MD5_BADS] = {
	"the directory past the end of the file", "not a pak (no PACK ident)", "it has no such models",
	"has no directory that can be written (Permission denied)", "would be inside a git work tree",
	"models is not a directory", "cannot be written (File too large)"
};

static void
md5_auto_bad_child(void *arg)
{
	const int bad = *(const int *)arg;
	const t_md5hdr_t cut = { .truncate = 200 }, ident = { .ident = "KCAP" };
	char home[64], data[64], path[MAX_OSPATH];
	struct rlimit old, low;
	int files;

	snprintf(home, sizeof(home), "bad%d/home", bad);
	snprintf(data, sizeof(data), "bad%d/q2", bad);
	/* the write directory, before the re-release comes */
	md5_start(home, data, 0);
	md5_end();
	files = md5_count_files(FS_Gamedir(), 0);
	md5_rerelease(data, md5_two + ((bad == MD5_BAD_EMPTY) ? MD5_TWO_FILES : 0),
		MD5_TWO - ((bad == MD5_BAD_EMPTY) ? MD5_TWO_FILES : 0),
		(bad == MD5_BAD_CUT) ? &cut : (bad == MD5_BAD_IDENT) ? &ident : NULL);
	snprintf(path, sizeof(path), "%s/%s", FS_Gamedir(), (bad == MD5_BAD_GIT) ? ".git" : "models");

	if (bad == MD5_BAD_RIGHTS)
	{
		T_REQUIRE(chmod(FS_Gamedir(), 0555) == 0);

		if (access(FS_Gamedir(), W_OK) == 0)
		{
			/* a user no mode bit stops (root): nothing to show */
			return;
		}
	}
	else if (bad == MD5_BAD_GIT)
	{
		T_REQUIRE(mkdir(path, 0755) == 0);
	}
	else if (bad == MD5_BAD_FILE)
	{
		FILE *f = fopen(path, "wb");

		T_REQUIRE(f != NULL);
		fclose(f);
		files++;
	}

	/* no room for a mesh, and room for the four files that come before */
	T_REQUIRE(getrlimit(RLIMIT_FSIZE, &old) == 0);
	low = old;
	low.rlim_cur = strlen(md5_mesh) - 1;

	if (bad == MD5_BAD_ROOM)
	{
		T_CHECK(strlen(md5_anim) <= low.rlim_cur && sizeof(md5_png) - 1 <= low.rlim_cur);
		signal(SIGXFSZ, SIG_IGN);
		T_REQUIRE(setrlimit(RLIMIT_FSIZE, &low) == 0);
	}

	md5_start(home, data, 60000);
	T_REQUIRE(setrlimit(RLIMIT_FSIZE, &old) == 0);

	/* one line, no file, and the next start tries again. What is in the way
	   of every model fails nothing: all of them are left out */
	T_EQ_INT(md5_said((bad == MD5_BAD_RIGHTS || bad == MD5_BAD_GIT || bad == MD5_BAD_FILE) ?
		MD5_AUTO_LEFT : MD5_AUTO_FAILED), 1);
	T_EQ_INT(md5_said("\n"), 1);
	T_CONSOLE_HAS(md5_bad_says[bad]);
	T_CONSOLE_HAS("The next start tries again.\n");
	T_EQ_INT(md5_count_files(FS_Gamedir(), 0), files);
	T_CHECK((bad == MD5_BAD_FILE) || !md5_exists(FS_Gamedir(), "models"));
	T_EQ_STR(Cvar_VariableString("r_md5"), "1");

	if (bad == MD5_BAD_RIGHTS)
	{
		T_REQUIRE(chmod(FS_Gamedir(), 0755) == 0);
	}
	else if (bad == MD5_BAD_GIT || bad == MD5_BAD_FILE)
	{
		T_REQUIRE(remove(path) == 0);
	}

	md5_end();
	md5_rerelease(data, md5_two, MD5_TWO, NULL);
	md5_start(home, data, 60000);
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), MD5_TWO_FILES);
}

TEST(md5auto_failures_leave_nothing_and_are_tried_again)
{
	int i;

	for (i = 0; i < MD5_BADS; i++)
	{
		const int failures = t_failures();

		md5_child(md5_auto_bad_child, &i);

		if (t_failures() != failures)
		{
			t_fail(__FILE__, __LINE__, "that was: %s", md5_bad_says[i]);
		}
	}
}

/* what is in the way of the monster and not of the weapon */
enum { MD5_WAY_FILE, MD5_WAY_LINK, MD5_WAY_DIR, MD5_WAY_NOTHING, MD5_WAY_NO_READ, MD5_WAY_NO_WRITE, MD5_WAY_GIT };

static const struct
{
	const char *at;	/* below the write directory */
	int is;
	const char *says;
} md5_ways[] = {
	/* a server's download can have such a name */
	{ "models/monsters", MD5_WAY_FILE, "models/monsters is not a directory" },
	{ "models/monsters/a/md5", MD5_WAY_FILE, "models/monsters/a/md5 is not a directory" },
	{ "models/monsters/a/md5", MD5_WAY_LINK, "models/monsters/a/md5 is not a directory" },
	{ "models/monsters", MD5_WAY_NOTHING, "models/monsters is not a directory" },
	{ "models/monsters", MD5_WAY_NO_WRITE,
		"models/monsters/a/md5/tris.md5mesh has no directory that can be written (Permission denied)" },
	{ "models/monsters/a/.git", MD5_WAY_DIR, "models/monsters/a/md5/tris.md5mesh would be inside a git work tree" },
	{ "models/monsters/a/md5/skin.png", MD5_WAY_NO_READ,
		"models/monsters/a/md5/skin.png is there already, and the game cannot read it" },
	{ "models/monsters/a/md5/tris.md5mesh", MD5_WAY_DIR,
		"models/monsters/a/md5/tris.md5mesh is there already, and the game cannot read it" },
	{ "models/monsters/a/md5/tris.md5anim", MD5_WAY_NOTHING,
		"models/monsters/a/md5/tris.md5anim is there already, and the game cannot read it" },
};

static int
md5_git_real(void *ctx, const char *path)
{
	(void)ctx;

	return CL_UpscaleDirGit(path);
}

static int md5_ticks;

static void
md5_count_tick(void)
{
	md5_ticks++;
}

/* puts what is in the way there; 0 for a user that no mode bit stops */
static int
md5_put_in_the_way(const char *path, int is)
{
	struct stat st;
	FILE *f;

	FS_CreatePath(path);

	switch (is)
	{
		case MD5_WAY_LINK:
		case MD5_WAY_NOTHING:
			/* to a directory, or to nothing */
			T_REQUIRE(symlink((is == MD5_WAY_LINK) ? FS_Gamedir() : "nothing", path) == 0);
			break;
		case MD5_WAY_DIR:
		case MD5_WAY_NO_WRITE:
			T_REQUIRE(mkdir(path, (is == MD5_WAY_DIR) ? 0755 : 0555) == 0);
			break;
		default:
			f = fopen(path, "wb");
			T_REQUIRE(f != NULL);
			fputs("own", f);
			fclose(f);
			T_REQUIRE(chmod(path, (is == MD5_WAY_NO_READ) ? 0 : 0644) == 0);
			break;
	}

	T_REQUIRE(lstat(path, &st) == 0);

	return (is == MD5_WAY_NO_READ) ? (access(path, R_OK) != 0) :
		(is == MD5_WAY_NO_WRITE) ? (access(path, W_OK) != 0) : 1;
}

static void
md5_auto_way_child(void *arg)
{
	const int i = *(const int *)arg;
	char home[64], pak[MAX_OSPATH], path[MAX_OSPATH], mesh[MAX_OSPATH], why[256];
	struct stat before, after, first, second;
	md5import_count_t n;

	snprintf(home, sizeof(home), "way%d/home", i);
	md5_start(home, "nothing/q2", 0);
	md5_rerelease("way/q2", md5_two, MD5_TWO, NULL);
	snprintf(path, sizeof(path), "%s/%s", FS_Gamedir(), md5_ways[i].at);
	snprintf(mesh, sizeof(mesh), "%s/models/weapons/b/md5/tris.md5mesh", FS_Gamedir());

	if (!md5_put_in_the_way(path, md5_ways[i].is))
	{
		return;
	}

	T_REQUIRE(lstat(path, &before) == 0);

	/* the weapon is copied, no file of the monster is, and what was there is */
	md5_start(home, "way/q2", 60000);
	T_EQ_INT(md5_said("\n"), 2);
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_CONSOLE_HAS(": 3 files, ");
	T_CONSOLE_HAS(va("3" MD5_AUTO_LEFT "%s, in %s. ", md5_ways[i].says, FS_Gamedir()));
	T_EQ_INT(md5_count_files(va("%s/models/weapons", FS_Gamedir()), 0), 3);
	T_REQUIRE(lstat(path, &after) == 0);
	T_CHECK((after.st_ino == before.st_ino) && (after.st_mode == before.st_mode) &&
		(after.st_size == before.st_size));
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), 3 + (S_ISREG(before.st_mode) ? 1 : 0));

	/* each later start says so, and writes nothing */
	md5_end();
	T_REQUIRE(stat(mesh, &first) == 0);
	md5_start(home, "way/q2", 0);
	T_EQ_INT(md5_said("\n"), 1);
	T_EQ_INT(md5_said(MD5_AUTO_LEFT), 1);
	T_REQUIRE(stat(mesh, &second) == 0);
	T_CHECK(first.st_ino == second.st_ino);
	snprintf(pak, sizeof(pak), "%s/md5imp/way/q2/rerelease/baseq2/pak0.pak", t_tmpdir());
	md5_ticks = 0;
	T_EQ_INT(CL_MD5ImportMissing(pak, FS_Gamedir(), md5_git_real, NULL, md5_count_tick, &n, why,
		sizeof(why)), 1);
	T_EQ_INT(md5_ticks, 0);
	T_EQ_INT(n.copied, 0);
	T_EQ_INT(n.unchanged, 3);
	T_EQ_INT(n.refused, 3);

	/* and once it is gone, the monster comes */
	T_REQUIRE(remove(path) == 0);
	md5_start(home, "way/q2", 60000);
	T_EQ_INT(md5_said("\n"), 1);
	T_CONSOLE_HAS(": 3 files, ");
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), MD5_TWO_FILES);
}

TEST(md5auto_leaves_out_a_model_with_something_in_its_way)
{
	int i;

	for (i = 0; i < (int)(sizeof(md5_ways) / sizeof(md5_ways[0])); i++)
	{
		const int failures = t_failures();

		md5_child(md5_auto_way_child, &i);

		if (t_failures() != failures)
		{
			t_fail(__FILE__, __LINE__, "that was: %s", md5_ways[i].says);
		}
	}
}

/* a copy that fails after its first files takes back what it made, and that
   alone: not a file that the game cannot read, and not an empty directory */
static void
md5_auto_undo_child(void *arg)
{
	char own[MAX_OSPATH], empty[MAX_OSPATH];
	struct rlimit old, low;
	struct stat before, after;

	(void)arg;
	md5_start("undo/home", "nothing/q2", 0);
	md5_rerelease("undo/q2", md5_two, MD5_TWO, NULL);
	snprintf(own, sizeof(own), "%s/models/monsters/a/md5/tris.md5mesh", FS_Gamedir());
	snprintf(empty, sizeof(empty), "%s/models/weapons", FS_Gamedir());

	if (!md5_put_in_the_way(own, MD5_WAY_NO_READ))
	{
		return;
	}

	T_REQUIRE(mkdir(empty, 0755) == 0);
	T_REQUIRE(lstat(own, &before) == 0);

	/* room for the weapon's two small files, and not for its mesh */
	T_REQUIRE(getrlimit(RLIMIT_FSIZE, &old) == 0);
	low = old;
	low.rlim_cur = strlen(md5_mesh) - 1;
	signal(SIGXFSZ, SIG_IGN);
	T_REQUIRE(setrlimit(RLIMIT_FSIZE, &low) == 0);
	md5_start("undo/home", "undo/q2", 60000);
	T_REQUIRE(setrlimit(RLIMIT_FSIZE, &old) == 0);

	T_EQ_INT(md5_said(MD5_AUTO_FAILED), 1);
	T_CONSOLE_HAS("models/weapons/b/md5/tris.md5mesh: cannot be written (File too large)");
	T_REQUIRE(lstat(own, &after) == 0);
	T_CHECK((after.st_ino == before.st_ino) && (after.st_mode == before.st_mode) &&
		(after.st_size == before.st_size));
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), 1);
	T_CHECK(md5_exists(FS_Gamedir(), "models/weapons"));
	T_CHECK(!md5_exists(FS_Gamedir(), "models/weapons/b"));
}

TEST(md5auto_takes_back_only_what_it_made)
{
	md5_child(md5_auto_undo_child, NULL);
}

/* one name twice: the first of them stands, and is this run's own. The guard
   of the arguments, and no tick */
TEST(md5auto_missing_with_odd_arguments)
{
	static const t_md5ent_t twice[] = {
		{ "models/monsters/a/md5/tris.md5mesh", 0, md5_mesh },
		{ "models/monsters/a/md5/tris.md5anim", 0, md5_anim },
		{ "models/monsters/a/md5/tris.md5anim", 0, "other" },
	};
	char pak[MAX_OSPATH], game[MAX_OSPATH], buf[64], why[256];
	md5import_count_t n;

	md5_pak("odd/pak0.pak", twice, 3, NULL, pak, sizeof(pak));
	md5_gamedir("odd/baseq2", game, sizeof(game));
	T_EQ_INT(CL_MD5ImportMissing(NULL, game, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 0);
	T_EQ_STR(why, "no pak or no game directory");
	T_EQ_INT(CL_MD5ImportMissing(pak, NULL, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 0);
	T_EQ_INT(CL_MD5ImportMissing(pak, game, NULL, NULL, NULL, &n, why, sizeof(why)), 0);
	T_CHECK(!md5_exists(game, "models"));

	T_EQ_INT(CL_MD5ImportMissing(pak, game, md5_git_outside, NULL, NULL, &n, why, sizeof(why)), 1);
	T_EQ_INT(n.copied, 2);
	T_EQ_INT(n.unchanged, 1);
	T_EQ_INT(n.refused, 0);
	T_EQ_INT(md5_read(game, "models/monsters/a/md5/tris.md5anim", buf, sizeof(buf)), (long)strlen(md5_anim));
}

static int md5_kill_at;

static void
md5_kill_tick(void)
{
	if (--md5_kill_at == 0)
	{
		_exit(7);
	}
}

/* killed before file md5_kill_at of a copy */
static void
md5_auto_killed_child(void *arg)
{
	char home[64], pak[MAX_OSPATH], why[256];
	md5import_count_t n;

	md5_kill_at = *(const int *)arg;
	snprintf(home, sizeof(home), "kill%d/home", md5_kill_at);
	md5_start(home, "nothing/q2", 0);
	md5_pak("kill/q2/rerelease/baseq2/pak0.pak", md5_two, MD5_TWO, NULL, pak, sizeof(pak));
	CL_MD5ImportMissing(pak, FS_Gamedir(), md5_git_outside, NULL, md5_kill_tick, &n, why, sizeof(why));
}

/* the start after it */
static void
md5_auto_after_child(void *arg)
{
	const int at = *(const int *)arg;
	char home[64];
	int a, b;

	snprintf(home, sizeof(home), "kill%d/home", at);
	md5_start(home, "nothing/q2", 0);

	/* a mesh is there with all that belongs to it, or not at all */
	a = md5_exists(FS_Gamedir(), "models/monsters/a/md5/tris.md5mesh");
	b = md5_exists(FS_Gamedir(), "models/weapons/b/md5/tris.md5mesh");
	T_EQ_INT(a + b, (at > 4) ? at - 5 : 0);
	T_CHECK(!(a + b) || (md5_exists(FS_Gamedir(), "models/monsters/a/md5/tris.md5anim") &&
		md5_exists(FS_Gamedir(), "models/monsters/a/md5/skin.png") &&
		md5_exists(FS_Gamedir(), "models/weapons/b/md5/tris.md5anim") &&
		md5_exists(FS_Gamedir(), "models/weapons/b/md5/tris.md5scale")));

	md5_start(home, "kill/q2", 60000);
	T_CONSOLE_HAS(va(": %d files, ", MD5_TWO_FILES + 1 - at));
	T_EQ_INT(md5_count_files(va("%s/models", FS_Gamedir()), 0), MD5_TWO_FILES);
}

TEST(md5auto_killed_at_each_file)
{
	char out[8192];
	int at;

	for (at = 1; at <= MD5_TWO_FILES; at++)
	{
		T_EQ_INT(t_expect_exit(md5_auto_killed_child, &at, out, sizeof(out)), 7);
		md5_child(md5_auto_after_child, &at);
	}
}

/* models of the player's own, in the write directory and in the game folder,
   stay in force */
static void
md5_auto_own_child(void *arg)
{
	char buf[64], from[MAX_OSPATH], to[MAX_OSPATH];

	(void)arg;
	md5_start("own/home", "own/q2", 0);
	md5_rerelease("own/q2", md5_two, MD5_TWO, NULL);
	t_write_file("md5imp/own/q2/baseq2/models/monsters/a/md5/tris.md5mesh", "folder", 6);
	snprintf(from, sizeof(from), "%s/md5imp/own/q2/baseq2/models/monsters/a/md5/tris.md5mesh", t_tmpdir());
	snprintf(to, sizeof(to), "%s/models/weapons/b/md5/tris.md5mesh", FS_Gamedir());
	FS_CreatePath(to);
	T_REQUIRE(link(from, to) == 0);

	md5_start("own/home", "own/q2", 60000);
	T_CONSOLE_HAS(": 4 files, ");
	T_CHECK(!md5_exists(FS_Gamedir(), "models/monsters/a/md5/tris.md5mesh"));
	T_EQ_INT(FS_LoadFile("models/monsters/a/md5/tris.md5mesh", NULL), 6);
	T_EQ_INT(md5_read(FS_Gamedir(), "models/weapons/b/md5/tris.md5mesh", buf, sizeof(buf)), 6);
	T_EQ_MEM(buf, "folder", 6);
}

TEST(md5auto_leaves_what_the_game_finds)
{
	md5_child(md5_auto_own_child, NULL);
}

/* a copy that takes long is on the screen, once, and one that does not is not */
static void
md5_auto_slow_child(void *arg)
{
	static const char slow[] = "Copying the detailed models of the re-release.";

	(void)arg;
	md5_rerelease("slow/q2", md5_two, MD5_TWO, NULL);
	con.initialized = true;
	viddef.width = 640;
	viddef.height = 480;
	SCR_UpdateScreen();	/* the first one starts the stub's screen */
	memset(&stub_calls, 0, sizeof(stub_calls));
	md5_start("slow/home", "slow/q2", 0);
	T_EQ_INT(md5_said(slow), 1);
	T_EQ_INT(stub_calls.begins, 1);
	T_EQ_INT(stub_calls.ends, 1);
	T_CHECK(cls.disable_screen);

	memset(&stub_calls, 0, sizeof(stub_calls));
	md5_start("slow/home2", "slow/q2", 60000);
	T_EQ_INT(md5_said(slow), 0);
	T_EQ_INT(md5_said(MD5_AUTO_DONE), 1);
	T_EQ_INT(stub_calls.begins, 0);
}

TEST(md5auto_slow_copy_is_on_the_screen)
{
	md5_child(md5_auto_slow_child, NULL);
}
