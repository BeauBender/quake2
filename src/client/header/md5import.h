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
 * import_md5 <pak>: copies the MD5 models of the player's re-release pak
 * (models/<...>/md5/ meshes, animations and images) into the write
 * directory, without mounting the pak (src/client/cl_md5import.c,
 * docs/plans/high-resolution.md, P3, TASK269).
 *
 * =======================================================================
 */

#ifndef CL_HEADER_MD5IMPORT_H
#define CL_HEADER_MD5IMPORT_H

/* after header/client.h: MAX_QPATH */
#include <stddef.h>

/* the size of a pak's header and of one directory entry, on disk */
#define MD5IMPORT_HEADER_SIZE 12
#define MD5IMPORT_ENTRY_SIZE 64
#define MD5IMPORT_NAME_SIZE 56

/* the most directory entries read (the re-release pak holds 14,663) */
#define MD5IMPORT_MAX_ENTRIES 65536

/* the largest entry copied, in bytes (the largest MD5 file is under 2 MB) */
#define MD5IMPORT_MAX_FILE (64 * 1024 * 1024)

#define MD5IMPORT_USAGE "usage: import_md5 <path to the re-release pak0.pak>\n"

/* what is done with one directory entry, by its name alone */
typedef enum
{
	MD5IMPORT_SKIP,		/* not on the allowlist: left in the pak */
	MD5IMPORT_COPY,		/* on the allowlist: copied */
	MD5IMPORT_REFUSE	/* a name that is never written (see below) */
} md5import_class_t;

/*
 * The class of the 56 bytes of a directory entry's name field:
 *
 * REFUSE when the field holds no NUL; when the name fails
 * FS_SafeRelativeName (empty, "..", a leading '/' or '.', ':', '\');
 * or when its last extension, a trailing ".<digits>" run ignored and
 * case ignored, is a library (.dll, .dylib, .lib, .so, .a), a script
 * (.cfg), a container (.pak) or a temporary name (.tmp).
 *
 * COPY when, besides, it begins with "models/", the directory it is
 * in is named "md5" ("models/<...>/md5/<file>"), it ends in .md5mesh,
 * .md5anim, .md5scale, .png, .tga, .pcx or .jpg (case ignored), it passes
 * CL_UpscaleNameOk (letters, digits, '_', '-', '+', '.', '/', no empty
 * component and none that begins with '.'). A name of that shape that
 * fails CL_UpscaleNameOk is REFUSE. A name is at most
 * MD5IMPORT_NAME_SIZE - 1 bytes, so it always fits MAX_QPATH.
 *
 * SKIP for everything else.
 */
md5import_class_t CL_MD5ImportClassify(const char *field);

/* the counts of a run */
typedef struct
{
	int copied;		/* written: new, or replacing a different file */
	int unchanged;		/* a file with the same bytes was there */
	int skipped;		/* not on the allowlist */
	int refused;		/* a refused name, or an allowlisted entry not written */
	int failed;		/* could not be read or written */
	unsigned long long copiedbytes;
	unsigned long long unchangedbytes;
} md5import_count_t;

/*
 * The pak's header and directory checked against size, the file's size
 * in bytes. hdr is the first MD5IMPORT_HEADER_SIZE bytes of the file;
 * dir is NULL for the header check alone, else the dirlen bytes at
 * dirofs. 1 when they pass, with *dirofs and *count set (when not
 * NULL); else 0 and why says which check failed:
 *
 * the header: size at least MD5IMPORT_HEADER_SIZE, the ident "PACK",
 * dirlen not negative and a whole number of entries, at most
 * MD5IMPORT_MAX_ENTRIES of them, dirofs not inside the header, and the
 * directory inside the file.
 *
 * each entry: filepos and filelen not negative, the data inside the
 * file, and a non-empty entry neither inside the header nor
 * overlapping the directory. Then no two non-empty entries share a
 * byte (their ranges sorted by offset, each compared with the next),
 * so a run never copies more bytes than the pak holds. The arithmetic
 * is in 64 bits, from values of at most 31, and never overflows.
 */
int CL_MD5ImportCheck(const unsigned char *hdr, const unsigned char *dir,
		long long size, long long *dirofs, int *count, char *why,
		size_t whysize);

/*
 * The git check of a directory that is there (the deepest one of a
 * file's path, before the rest is made), answering as CL_UpscaleDirGit:
 * the file is written only on UPSCALE_GIT_OUTSIDE.
 */
typedef int (*md5import_git_t)(void *ctx, const char *path);

/*
 * Copies the allowlisted entries of the pak at pakpath into gamedir.
 * The pak is opened read-only and must be a regular file; it is never
 * written and never mounted. Its header and whole directory are checked
 * (CL_MD5ImportCheck) before anything is written: a pak that fails
 * copies nothing, and why says what failed.
 *
 * Each COPY entry is written to "gamedir/<name>": first the git check
 * (git(ctx, dir) on the deepest directory of that path that is there,
 * refused unless outside a work tree, so a refused file leaves no
 * directory behind), then the missing directories made one at a time
 * below gamedir (FS_CreatePathChecked); something other than a
 * directory where one goes (a file, a link), or one that cannot be
 * made, fails that entry alone and the run goes on. Then
 * what is there: nothing, or a regular file
 * with other bytes, is (re)written through a temporary file in the same
 * directory renamed into place (CL_UpscaleWriteFile), so a partial copy
 * never stands under the final name; a regular file with the same bytes
 * is left alone (unchanged); anything else (a link, a directory) is
 * left as it is and counted refused. 1 when the pak was read, with n
 * the counts; 0 when nothing was done, with why.
 */
int CL_MD5ImportPak(const char *pakpath, const char *gamedir,
		md5import_git_t git, void *ctx, md5import_count_t *n, char *why,
		size_t whysize);

/*
 * As CL_MD5ImportPak, with the same checks, for a copy that nobody asked
 * for. gamedir is on the search path.
 *
 * What is there is never written and never removed, whatever it is. An entry
 * that the game finds, wherever that is, is neither read nor compared
 * (unchanged). Before the first write the path of each other one is looked at:
 * a file or a link where a directory goes, a directory that cannot be written
 * or is in a git work tree, something under the entry's own name that the game
 * does not find. Such a thing is in the way of its whole model, a directory
 * models/<...>/md5: the missing files of that one are left out (refused), and
 * why says what the first such thing is. The other models are copied.
 *
 * tick, when not NULL, is called before each file that is written. The
 * .md5mesh files come last, so a run that is killed leaves no model in part.
 * 1 when the rest is there now; 0 with why when the pak was not read or one of
 * the files could not be written, and then the files and the directories that
 * this run made are removed again, and no others.
 */
int CL_MD5ImportMissing(const char *pakpath, const char *gamedir,
		md5import_git_t git, void *ctx, void (*tick)(void),
		md5import_count_t *n, char *why, size_t whysize);

/* the summary line of a run, with its newline */
void CL_MD5ImportSummary(const md5import_count_t *n, const char *gamedir,
		char *out, size_t outsize);

/* import_md5's refusal, printed by the command for the states
   CL_UpscaleAllowed refuses and by the player-only registry for a line
   a server or a demo sent (Cmd_AddPlayerCommand, TASK284) */
#define MD5IMPORT_SERVER_REFUSAL "import_md5: refused from a server's or a demo's text, while a demo plays or while connected to a remote server\n"

/* the import_md5 console command, registered player-only */
void CL_MD5Import_f(void);

/*
 * The copy by itself (TASK422), for CL_Init alone: no command and no cvar
 * starts it later. CL_MD5AutoBegin runs once the configuration is loaded and
 * before the renderer registers r_md5. It looks for
 * rerelease/baseq2/pak0.pak in each directory that the game searches for
 * baseq2, but the one that it writes in. The first start that finds one
 * switches r_md5 on, over a 0 that the configuration has saved but not over one
 * of the command line, and marks that in cl_md5_given, which is saved. After
 * that r_md5 is as the player left it. Not with -portable, and not with a mod.
 *
 * CL_MD5AutoCopy runs once there is a window, and before the first level. With
 * r_md5 on it copies what is missing from that pak into the write directory
 * (CL_MD5ImportMissing). It prints one line when it copied, one when something
 * is in the way of a model, one when it failed, and nothing else; a copy that
 * takes longer than patience milliseconds is announced on the screen.
 */
void CL_MD5AutoBegin(void);
void CL_MD5AutoCopy(int patience);

#endif /* CL_HEADER_MD5IMPORT_H */
