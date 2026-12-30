/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 *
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
 * The Quake II file system, implements generic file system operations
 * as well as the .pak file format.
 *
 * =======================================================================
 */

#include <errno.h>

#ifndef _MSC_VER
#include <libgen.h>
#endif

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "header/common.h"
#include "header/glob.h"

#include "../client/sound/header/vorbis.h"

#define MAX_HANDLES 512
#define MAX_MODS 32
#define MAX_PAKS 100

/* The folder the player chose for the game data (TASK361): the macOS
   client, and the unit tests, which build no client. */
#if defined(YQ2_UNIT_TESTS) || \
	(!defined(DEDICATED_ONLY) && defined(TARGET_OS_OSX) && TARGET_OS_OSX)
#define FS_CHOSEN_DATADIR
#endif

#ifdef SYSTEMWIDE
 #ifndef SYSTEMDIR
  #define SYSTEMDIR "/usr/share/games/quake2"
 #endif
#endif

typedef struct
{
	char name[MAX_QPATH];
	fsMode_t mode;
	FILE *file;
} fsHandle_t;

typedef struct fsLink_s
{
	char *from;
	char *to;
	int length;
	struct fsLink_s *next;
} fsLink_t;

typedef struct
{
	char name[MAX_QPATH];
	int size;
	int offset;
} fsPackFile_t;

typedef struct
{
	char name[MAX_OSPATH];
	int numFiles;
	FILE *pak;
	qboolean isProtectedPak;
	fsPackFile_t *files;
} fsPack_t;

typedef struct fsSearchPath_s
{
	char path[MAX_OSPATH]; /* Only one used. */
	fsPack_t *pack; /* (path or pack) */
	struct fsSearchPath_s *next;
} fsSearchPath_t;

typedef enum
{
	PAK
} fsPackFormat_t;

typedef struct
{
	char *suffix;
	fsPackFormat_t format;
} fsPackTypes_t;

fsHandle_t fs_handles[MAX_HANDLES];
fsLink_t *fs_links = NULL;
fsSearchPath_t *fs_searchPaths = NULL;
fsSearchPath_t *fs_baseSearchPaths = NULL;

/* FS_InitFilesystem has returned: from now on a game directory that
   cannot be made is a message, no longer the end of the engine (FIX266) */
static qboolean fs_started = false;

/* The folder the player chose is being tried (TASK361): a broken pak is
   left out, not fatal. */
static qboolean fs_tryingDataDir = false;

/* Pack formats / suffixes. */
fsPackTypes_t fs_packtypes[] = {
	{"pak", PAK}
};

char datadir[MAX_OSPATH];
char fs_gamedir[MAX_OSPATH];
qboolean file_from_protected_pak;
qboolean file_from_server;

cvar_t *fs_basedir;
cvar_t *fs_cddir;
cvar_t *fs_gamedirvar;
cvar_t *fs_debug;

fsHandle_t *FS_GetFileByHandle(fileHandle_t f);

// --------

// Raw search path, the actual search
// bath is build from this one.
typedef struct fsRawPath_s {
	char path[MAX_OSPATH];
	qboolean create;
	struct fsRawPath_s *next;
} fsRawPath_t;

fsRawPath_t *fs_rawPath;

// --------

// --------

/*
 * All of Quake's data access is through a hierchal file system, but the
 * contents of the file system can be transparently merged from several
 * sources.
 *
 * The "base directory" is the path to the directory holding the quake.exe and
 * all game directories.  The sys_* files pass this to host_init in
 * quakeparms_t->basedir.  This can be overridden with the "-basedir" command
 * line parm to allow code debugging in a different directory.  The base
 * directory is only used during filesystem initialization.
 *
 * The "game directory" is the first tree on the search path and directory that
 * all generated files (savegames, screenshots, demos, config files) will be
 * saved to.  This can be overridden with the "-game" command line parameter.
 * The game directory can never be changed while quake is executing.  This is
 * a precacution against having a malicious server instruct clients to write
 * files over areas they shouldn't.
 *
 */

static int
FS_FileLength(FILE *f)
{
	int pos; /* Current position. */
	int end; /* End of file. */

	pos = ftell(f);
	if (pos < 0)
	{
		Com_Printf("%s: refusing to ftell\n", __func__);
		return -1;
	}

	if (fseek(f, 0, SEEK_END))
	{
		Com_Printf("%s: seek failed", __func__);
		return -1;
	}

	end = ftell(f);

	if (fseek(f, pos, SEEK_SET))
	{
		Com_Printf("%s: seek failed", __func__);
		return -1;
	}

	return end;
}

/*
 * Returns true if a console argument may be used as a name below the
 * game directory: not empty, no "..", no leading '/' or '.', no ':' and
 * no backslash. FS_CreatePathTry refuses a ".." component, but Q_fopen
 * does not, so commands that write a file named by an argument check it
 * here first.
 */
qboolean
FS_SafeRelativeName(const char *name)
{
	if (!name || !*name || *name == '/' || *name == '.' ||
			strchr(name, ':') || strchr(name, '\\') || strstr(name, ".."))
	{
		return false;
	}

	return true;
}

/*
 * Returns true if a name has a ".." component, separated by '/' or '\\'.
 * Such a name would leave the search paths when joined onto one. "a..b"
 * and "..foo" are ordinary names, not escapes.
 */
static qboolean
FS_NameEscapes(const char *name)
{
	const char *c = name;

	while (*c)
	{
		if (c[0] == '.' && c[1] == '.' && (c == name || c[-1] == '/' || c[-1] == '\\')
				&& (c[2] == '\0' || c[2] == '/' || c[2] == '\\'))
		{
			return true;
		}

		c++;
	}

	return false;
}

#ifndef _WIN32
/* a directory, or with nolink unset also a link to one */
static qboolean
FS_IsDirectory(const char *path, qboolean nolink)
{
	struct stat st;

	return ((nolink ? lstat(path, &st) : stat(path, &st)) == 0) &&
		S_ISDIR(st.st_mode);
}
#endif

/*
 * The one walker of the creators below: makes every directory of dir that
 * ends after its byte from, the last component (the file's name) left out.
 * False at the first one that is not there and cannot be made; dir is then
 * cut after it. With nolink a link to a directory is not a directory. kept,
 * when not NULL, gets the length of the part of dir that was there before
 * the call, or that someone else made in between.
 */
static qboolean
FS_MakeDirs(char *dir, size_t from, qboolean nolink, size_t *kept)
{
	char *old = dir + from; /* Old '/'. */
	char *cur; /* Current '/'. */
#ifndef _WIN32
	qboolean there;
	int err;
#endif

	if (*old == '\0')
	{
		return true;
	}

	for ( ; (cur = strchr(old + 1, '/')) != NULL; old = cur)
	{
		/* an empty component and a "." name no directory of their own */
		if (((cur - old) == 1) || !strncmp(old, "/./", 3))
		{
			continue;
		}

		*cur = '\0';

#ifdef _WIN32
		(void)nolink;
		(void)kept;
		Sys_Mkdir(dir);
#else
		there = FS_IsDirectory(dir, nolink);

		if (!there && (mkdir(dir, 0755) != 0))
		{
			/* someone else made it since the look: as if it had been
			   there, and not this call's to remove */
			err = errno;
			there = FS_IsDirectory(dir, nolink);

			if (!there)
			{
				errno = err; /* the reason, for the caller */
				return false;
			}
		}

		if (there && kept)
		{
			*kept = (size_t)(cur - dir);
		}
#endif

		*cur = '/';
	}

	return true;
}

/*
 * Creates the directories needed to store the given filename, for a caller
 * a player or a server can reach: a directory that cannot be made (a file
 * or a dangling link is where it goes, the disk is full or read only) is an
 * answer, false, never Com_Error(ERR_FATAL). That holds on Apple and Unix;
 * on Windows, which is not a target (record 0008), the walker calls the
 * fatal Sys_Mkdir. A path that does not fit in MAX_OSPATH is false too.
 *
 * The ".." rule of FS_CreatePath and FS_CreatePathTry is FS_NameEscapes: a
 * path with a ".." component is refused with a warning, and "Quake II..v8"
 * is a name. FS_CreatePathChecked takes fewer names, see there.
 *
 * Nothing is removed again: the directories made so far are empty and the
 * caller's own file is not made. A caller says what failed and carries on
 * (tests/check-create-path-callers.sh). FS_CreatePathTryKept is the same
 * for a caller that removes what it made.
 */
qboolean
FS_CreatePathTry(const char *path)
{
	return FS_CreatePathTryKept(path, NULL);
}

/*
 * FS_CreatePathTry, with there not NULL: on false the directories this call
 * made are removed again, and on true there gets the length of the part
 * of path that was there, for FS_RemoveCreatedPath when the caller's own
 * file cannot be made (the shape of FS_CreatePathChecked). A link to a
 * directory is a directory here, as in FS_CreatePathTry.
 */
qboolean
FS_CreatePathTryKept(const char *path, size_t *there)
{
	char dir_path[MAX_OSPATH];
	size_t kept = 0;

	if (path == NULL)
	{
		return false;
	}

	FS_DPrintf("%s(%s)\n", __func__, path);

	if (FS_NameEscapes(path))
	{
		Com_Printf("WARNING: refusing to create relative path '%s'.\n", path);
		return false;
	}

	if (Q_strlcpy(dir_path, path, sizeof(dir_path)) >= sizeof(dir_path))
	{
		return false;
	}

	if (!there)
	{
		return FS_MakeDirs(dir_path, 0, false, NULL);
	}

	if (!FS_MakeDirs(dir_path, 0, false, &kept))
	{
		/* dir_path ends at the component that failed, which was not
		   made: it stands where the file's name would */
		FS_RemoveCreatedPath(dir_path, kept);
		return false;
	}

	*there = kept;
	return true;
}

/*
 * FS_CreatePathTry for a path below the write directory that a console
 * argument names: condump, and record, which a server's text runs too.
 * The one place of the rule (FIX264) that a directory which is not there
 * yet may not have a '.' in its name: it could stand where the engine looks
 * for a file, the game library for one. Every directory is looked at before
 * any is made, so a refusal, a message that names the directory, makes
 * nothing. A "." alone names no new directory. The write directory's own path
 * is not looked at; a path that is not below it is false. A download, whose
 * name is the server's, asks with there (see FS_CreatePathTryKept).
 */
qboolean
FS_CreatePathTryNamed(const char *path, size_t *there)
{
	char dir[MAX_OSPATH];
	char *name; /* The component looked at. */
	char *cur; /* Its '/'. */
	size_t base = strlen(fs_gamedir);

	if ((path == NULL) || (strncmp(path, fs_gamedir, base) != 0) ||
		(path[base] != '/'))
	{
		return false;
	}

	/* FS_CreatePathTry refuses a path that does not fit */
	Q_strlcpy(dir, path, sizeof(dir));

	for (name = dir + base + 1; (cur = strchr(name, '/')) != NULL; name = cur + 1)
	{
		*cur = '\0';

		if (strchr(name, '.') && strcmp(name, ".") && !Sys_IsDir(dir))
		{
			Com_Printf("Refused: there is no directory %s, and a new one may not have a '.' in its name.\n",
				dir);
			return false;
		}

		*cur = '/';
	}

	return FS_CreatePathTryKept(path, there);
}

/*
 * FS_CreatePathTry for the build of the search path, at the start and again
 * when the game cvar changes, which a server can do (FS_GameDirValid checks
 * the name first). After start-up a game directory that cannot be made takes
 * the FS_CreatePathTry branch in FS_BuildGameSpecificSearchPath; the fatal
 * call remains only for a write root that has vanished. A refused ".."
 * component is the warning alone.
 */
void
FS_CreatePath(const char *path)
{
	if (!FS_CreatePathTry(path) && !FS_NameEscapes(path))
	{
		Com_Error(ERR_FATAL, "Couldn't create dirs for %s\n", path);
	}
}

/*
 * The directories FS_CreatePathChecked or FS_CreatePathTryKept made for
 * path: those below its
 * first there bytes, deepest first, each only while it is empty.
 */
void
FS_RemoveCreatedPath(const char *path, size_t there)
{
#ifdef _WIN32
	(void)path;
	(void)there;
#else
	char dir[MAX_OSPATH];
	char *cut;

	if (Q_strlcpy(dir, path, sizeof(dir)) >= sizeof(dir))
	{
		return;
	}

	/* the file's own name, then the directories */
	while ((cut = strrchr(dir, '/')) != NULL)
	{
		const char *last;

		*cut = '\0';

		if ((size_t)(cut - dir) <= there)
		{
			return;
		}

		/* as in FS_MakeDirs: rmdir refuses "a/." */
		last = strrchr(dir, '/');

		if (last && (!strcmp(last, "/") || !strcmp(last, "/.")))
		{
			continue;
		}

		if (rmdir(dir) != 0)
		{
			return;
		}
	}
#endif
}

/*
 * Creates the directories needed to store the file path below its first
 * baselen bytes, the directory the caller writes into. Unlike
 * FS_CreatePath it never ends in Com_Error: true only when the base is a
 * directory (it may be a link to one) and every component below it is a
 * directory itself, there before or made here. False for a link or a
 * file where a directory goes, for a directory that cannot be made, for
 * a path that does not fit, and for a name below the base that is not a
 * FS_SafeRelativeName or has an empty or "." component (so "a..b" is
 * refused here alone: these names come out of game data); then every
 * directory this call made is removed again. there, when not NULL, gets
 * the length of the part of path that was there, for
 * FS_RemoveCreatedPath when a later step of the caller fails.
 */
qboolean
FS_CreatePathChecked(const char *path, size_t baselen, size_t *there)
{
#ifdef _WIN32
	/* its callers, upscale_textures and import_md5, write nothing there */
	(void)path;
	(void)baselen;
	(void)there;

	return false;
#else
	char dir[MAX_OSPATH];
	size_t kept = baselen;
	char *cur;

	if (!path || (baselen == 0) ||
		(Q_strlcpy(dir, path, sizeof(dir)) >= sizeof(dir)) ||
		(baselen >= strlen(dir)) || (dir[baselen] != '/') ||
		!FS_SafeRelativeName(dir + baselen + 1) ||
		strstr(dir + baselen, "//") || strstr(dir + baselen, "/./"))
	{
		return false;
	}

	/* the last component, the file's own name */
	cur = strrchr(dir, '/') + 1;

	if (!*cur || !strcmp(cur, "."))
	{
		return false;
	}

	dir[baselen] = '\0';

	if (!FS_IsDirectory(dir, false))
	{
		return false;
	}

	dir[baselen] = '/';

	if (!FS_MakeDirs(dir, baselen, true, &kept))
	{
		/* dir ends at the component that failed, which was not made:
		   it stands where the file's name would */
		FS_RemoveCreatedPath(dir, kept);
		return false;
	}

	if (there)
	{
		*there = kept;
	}

	return true;
#endif
}

void
FS_DPrintf(const char *format, ...)
{
	char msg[1024];
	va_list argPtr;

	if (fs_debug->value != 1)
	{
		return;
	}

	va_start(argPtr, format);
	vsnprintf(msg, sizeof(msg), format, argPtr);
	va_end(argPtr);

	Com_Printf("%s", msg);
}

const char *
FS_Gamedir(void)
{
	return fs_gamedir;
}

/*
 * Finds a free fileHandle_t.
 */
static fsHandle_t *
FS_HandleForFile(const char *path, fileHandle_t *f)
{
	int i;
	fsHandle_t *handle;

	handle = fs_handles;

	for (i = 0; i < MAX_HANDLES; i++, handle++)
	{
		if (handle->file == NULL)
		{
			Q_strlcpy(handle->name, path, sizeof(handle->name));
			*f = i + 1;
			return handle;
		}
	}

	/* Failed. */
	Com_Error(ERR_DROP, "%s: none free", __func__);

	return NULL;
}

/*
 * Returns a fsHandle_t * for the given fileHandle_t.
 */
fsHandle_t *
FS_GetFileByHandle(fileHandle_t f)
{
	if ((f < 0) || (f > MAX_HANDLES))
	{
		Com_Error(ERR_DROP, "%s: out of range", __func__);
		return NULL;
	}

	if (f == 0)
	{
		f++;
	}

	return &fs_handles[f - 1];
}

/*
 * Other dll's can't just call fclose() on files returned by FS_FOpenFile.
 */
void
FS_FCloseFile(fileHandle_t f)
{
	fsHandle_t *handle;

	handle = FS_GetFileByHandle(f);

	if (handle->file)
	{
		fclose(handle->file);
	}

	memset(handle, 0, sizeof(*handle));
}

static int
FS_SortPackCompare(const void *p1, const void *p2)
{
	fsPackFile_t *file1, *file2;

	file1 = (fsPackFile_t*)p1;
	file2 = (fsPackFile_t*)p2;
	return Q_stricmp(file1->name, file2->name);
}

static void
FS_SortPack(fsPack_t *pak)
{
	qsort(pak->files, pak->numFiles, sizeof(fsPackFile_t), FS_SortPackCompare);
}

static int
FS_PackQuickSearch(const fsPack_t *pak, const char *name)
{
	int start, end;

	start = 0;
	end = pak->numFiles - 1;

	while (start <= end)
	{
		int i, res;

		i = start + (end - start) / 2;

		res = Q_stricmp(pak->files[i].name, name);
		if (res == 0)
		{
			return i;
		}
		else if (res < 0)
		{
			start = i + 1;
		}
		else
		{
			end = i - 1;
		}
	}

	return -1;
}

/*
 * Returns true if a track name from the server (CS_CDTRACK) is a bare
 * file name that may be joined onto "<path>/music/". Anything with a
 * path separator, and "." and "..", is refused.
 */
qboolean
FS_TrackNameValid(const char *track)
{
	if (track == NULL || track[0] == '\0')
	{
		return false;
	}

	if (strchr(track, '/') != NULL || strchr(track, '\\') != NULL)
	{
		return false;
	}

	if (strcmp(track, ".") == 0 || strcmp(track, "..") == 0)
	{
		return false;
	}

	return true;
}

/*
 * Whether a server sent what the open file holds, since the program started
 * (FIX514): exec runs its lines as a server's then. SENT_MARK: it does so now.
 * What counts is the file, by what the system calls it (Sys_FileId), and no
 * name. One record for each such file is kept until the program ends. Where
 * the system does not say which file it is, none is marked, which is false,
 * and none is the player's once another one was.
 * SENT_CLEAR is for a file that the engine has just written anew for the
 * player: FAT32 gives it the number of a file that a server sent and that is
 * gone. One that is still there has its number to itself, and stays marked.
 */
qboolean
FS_ServerFile(FILE *f, sentfile_t what)
{
	static struct serverfile_s
	{
		struct serverfile_s *next;
		unsigned long long id[2];
	} *files;
	struct serverfile_s *file;
	unsigned long long id[2];

	if (!Sys_FileId(f, id))
	{
		return what == SENT_ASK && files;
	}

	for (file = files; file; file = file->next)
	{
		if (!memcmp(file->id, id, sizeof(id)))
		{
			if (what == SENT_CLEAR)
			{
				memset(file->id, 0, sizeof(file->id)); /* no file's */
			}

			return true;
		}
	}

	if (what == SENT_MARK)
	{
		file = Z_Malloc(sizeof(*file));
		memcpy(file->id, id, sizeof(id));
		file->next = files;
		files = file;
	}

	return what == SENT_MARK;
}

/*
 * The one place that says which kind of file a name is, by its first
 * directory: the client asks it before a download (FIX531) and the server
 * before it gives a file out (FIX537). It holds for every name by which
 * FS_FOpenFile finds the file, so a change of what that function takes needs
 * one here. A first directory with a byte outside ASCII is DL_UNSURE, since
 * only the volume knows which one it is; no stock directory has one. It is
 * DL_SAVE when the rest of it spells the savegames' (FIX539): volumes fold
 * U+017F (LATIN SMALL LETTER LONG S) to the "s", no other character to a
 * letter of that name, and some leave characters out. A backslash ends a
 * directory too: CL_Download_f leaves it in the name.
 */
dlkind_t
FS_DownloadKind(const char *name)
{
	static const struct
	{
		const char *dir;
		dlkind_t kind;
	} kinds[] = {
		{"maps", DL_MAP},
		{"env", DL_MAPART},
		{"textures", DL_MAPART},
		{"models", DL_MODEL},
		{"sprites", DL_MODEL},
		{"players", DL_PLAYER},
		{"sound", DL_SOUND},
		{"save", DL_SAVE},
	};
	char ascii[6] = {0}; /* room for a letter more than "save" has */
	size_t i, len, n = 0;

	while ((name[0] == '/') || ((name[0] == '.') && (name[1] == '/')))
	{
		name++;
	}

	len = strcspn(name, "/\\");

	for (i = 0; i < len; i++)
	{
		if ((unsigned char)name[i] < 0x80)
		{
			if (n < sizeof(ascii) - 1)
			{
				ascii[n] = name[i];
			}

			n++;
		}
	}

	if (n < len)
	{
		return (!Q_stricmp(ascii, "save") || !Q_stricmp(ascii, "ave")) ?
			DL_SAVE : DL_UNSURE;
	}

	for (i = 0; i < ARRLEN(kinds); i++)
	{
		if ((strlen(kinds[i].dir) == len) &&
			!Q_strncasecmp(name, kinds[i].dir, len))
		{
			return kinds[i].kind;
		}
	}

	return DL_OTHER;
}

/*
 * The name of the setting that keeps the file from being downloaded, NULL
 * if none does. A file whose kind is not sure needs all of them. A savegame
 * is no matter of a setting: both sides refuse it by its kind.
 */
const char *
FS_DownloadOff(const char *name)
{
	static const struct
	{
		const char *setting;
		dlkind_t kind;
	} settings[] = {
		{"allow_download_maps", DL_MAP},
		{"allow_download_maps", DL_MAPART},
		{"allow_download_models", DL_MODEL},
		{"allow_download_players", DL_PLAYER},
		{"allow_download_sounds", DL_SOUND},
	};
	const dlkind_t kind = FS_DownloadKind(name);
	size_t i;

	if (!Cvar_VariableValue("allow_download"))
	{
		return "allow_download";
	}

	for (i = 0; i < ARRLEN(settings); i++)
	{
		if (((kind == settings[i].kind) || (kind == DL_UNSURE)) &&
			!Cvar_VariableValue(settings[i].setting))
		{
			return settings[i].setting;
		}
	}

	return NULL;
}

/*
 * Finds the file in the search path. Returns filesize and an open FILE *. Used
 * for streaming data out of either a pak file or a seperate file.
 */
int
FS_FOpenFile(const char *rawname, fileHandle_t *f, qboolean gamedir_only)
{
	char path[MAX_OSPATH], lwrName[MAX_OSPATH];
	fsHandle_t *handle;
	fsPack_t *pack;
	fsSearchPath_t *search;
	int input, output;

	*f = 0;

	// Remove self references and empty dirs from the requested path.
	// PAKs don't support them, but they may be hardcoded in
	// some custom maps or models.
	char name[MAX_OSPATH] = {0};
	size_t namelen = strlen(rawname);
	if (namelen > sizeof(name) - 1)
	{
		Com_Printf("%s: used unexpectly long name: %s\n", __func__, rawname);
		return -1;
	}

	for (input = 0, output = 0; input < namelen; input++)
	{
		// Remove self reference.
		if (rawname[input] == '.')
		{
			if (output > 0)
			{
				// Inside the path.
				if (name[output - 1] == '/' && rawname[input + 1] == '/')
				{
					input++;
					continue;
				}
			}
			else
			{
				// At the beginning. Note: This is save because the Quake II
				// VFS doesn't have a current working dir. Paths are always
				// absolute.
				if (rawname[input + 1] == '/')
				{
					continue;
				}
			}
		}

		// Empty dir.
		if (rawname[input] == '/')
		{
			if (rawname[input + 1] == '/')
			{
				continue;
			}
		}

		// Paths starting with a /. I'm not sure if this is
		// a problem. It shouldn't hurt to remove the leading
		// slash, though.
		if (rawname[input] == '/' && output == 0)
		{
			continue;
		}

		name[output] = rawname[input];
		output++;
	}

	// Never leave the search paths: a ".." component is refused as if
	// the file were missing. Checked after the clean-up above, so
	// ".//../x" is caught too. Below models/ such a name may still be an
	// entry of a pak: the game's own data names the tank commander's
	// skins "models/monsters/tank/../ctank/...". Then only the paks are
	// searched, and the name is never joined onto a directory.
	const qboolean pak_only = FS_NameEscapes(name);

	if (pak_only && Q_strncasecmp(name, "models/", 7) != 0)
	{
		Com_DPrintf("%s: refusing name with '..' component: %.64s\n",
				__func__, name);
		return -1;
	}

#ifdef FS_CHOSEN_DATADIR
	/* The remembered data folder is the player's: it lies in no game
	   directory, but a server's `game` can name a directory above it. */
	{
		const char *base = strrchr(name, '/');

		if (Q_stricmp(base ? base + 1 : name, DATADIR_FILE) == 0)
		{
			return -1;
		}
	}
#endif

	// handle->name holds MAX_QPATH bytes and is what gets joined onto the
	// search paths. A longer name is truncated there, after the check
	// above, and could never match a pak entry or a real asset anyway.
	if (strlen(name) >= MAX_QPATH)
	{
		Com_DPrintf("%s: refusing overlong name: %.64s\n", __func__, name);
		return -1;
	}

	file_from_protected_pak = false;
	file_from_server = false;
	handle = FS_HandleForFile(name, f);
	Q_strlcpy(handle->name, name, sizeof(handle->name));
	handle->mode = FS_READ;

	/* Search through the path, one element at a time. */
	for (search = fs_searchPaths; search; search = search->next)
	{
		if (gamedir_only)
		{
			if (strstr(search->path, FS_Gamedir()) == NULL)
			{
				continue;
			}
		}

		// Evil hack for maps.lst and players/
		// TODO: A flag to ignore paks would be better
		if ((strcmp(fs_gamedirvar->string, "") == 0) && search->pack)
		{
			if ((!strcmp(name, "maps.lst")) || (!strncmp(name, "players/", 8)))
			{
				if (FS_FileInGamedir(name))
				{
					continue;
				}
			}
		}

		/* Search inside a pack file. */
		if (search->pack)
		{
			int i;

			pack = search->pack;
			i = FS_PackQuickSearch(pack, handle->name);

			if (i >= 0)
			{
				/* Found it! */
				if (fs_debug->value)
				{
					Com_Printf("%s: '%s' (found in '%s').\n",
						__func__, handle->name, pack->name);
				}

				// save the name with *correct case* in the handle
				// (relevant for savegames, when starting map with wrong case but it's still found
				//  because it's from pak, but save/bla/MAPname.sav/sv2 will have wrong case and can't be found then)
				Q_strlcpy(handle->name, pack->files[i].name, sizeof(handle->name));

				if (pack->pak)
				{
					/* PAK */
					if (pack->isProtectedPak)
					{
						file_from_protected_pak = true;
					}

					handle->file = Q_fopen(pack->name, "rb");

					if (handle->file)
					{
						fseek(handle->file, pack->files[i].offset, SEEK_SET);
						return pack->files[i].size;
					}
				}

				Com_Error(ERR_FATAL, "Couldn't reopen '%s'", pack->name);
				return 0;
			}
		}
		else if (!pak_only)
		{
			/* Search in a directory tree. */
			Com_sprintf(path, sizeof(path), "%s/%s", search->path, handle->name);

			handle->file = Q_fopen(path, "rb");

			if (!handle->file)
			{
				Com_sprintf(lwrName, sizeof(lwrName), "%s", handle->name);
				Q_strlwr(lwrName);
				Com_sprintf(path, sizeof(path), "%s/%s", search->path, lwrName);
				handle->file = Q_fopen(path, "rb");
			}

			if (handle->file)
			{
				if (fs_debug->value)
				{
					Com_Printf("%s: '%s' (found in '%s').\n",
						__func__, handle->name, search->path);
				}

				file_from_server = FS_ServerFile(handle->file, SENT_ASK);

				return FS_FileLength(handle->file);
			}
		}
	}
	if (fs_debug->value)
	{
		Com_Printf("%s: couldn't find '%s'.\n", __func__, handle->name);
	}

	/* Couldn't open, so free the handle. */
	memset(handle, 0, sizeof(*handle));
	*f = 0;
	return -1;
}

/*
 * Properly handles partial reads.
 */
int
FS_Read(void *buffer, int size, fileHandle_t f)
{
	qboolean tried = false;    /* Tried to read from a CD. */
	byte *buf;        /* Buffer. */
	int r;         /* Number of bytes read. */
	int remaining;        /* Remaining bytes. */
	fsHandle_t *handle;  /* File handle. */

	handle = FS_GetFileByHandle(f);

	/* Read. */
	remaining = size;
	buf = (byte *)buffer;

	while (remaining)
	{
		if (handle->file)
		{
			r = fread(buf, 1, remaining, handle->file);
		}
		else
		{
			return 0;
		}

		if (r == 0)
		{
			if (!tried)
			{
				/* Might tried to read from a CD. */
				tried = true;
			}
			else
			{
				/* Already tried once. */
				Com_Error(ERR_FATAL, "%s: 0 bytes read from '%s'",
					__func__, handle->name);
				return size - remaining;
			}
		}
		else if (r == -1)
		{
			Com_Error(ERR_FATAL, "%s: -1 bytes read from '%s'",
				__func__, handle->name);
		}

		remaining -= r;
		buf += r;
	}

	return size;
}

/*
 * Properly handles partial reads of size up to count times. No error if it
 * can't read.
 */
int
FS_FRead(void *buffer, int size, int count, fileHandle_t f)
{
	qboolean tried = false;    /* Tried to read from a CD. */
	byte *buf;        /* Buffer. */
	int loops;         /* Loop indicator. */
	int r;         /* Number of bytes read. */
	int remaining;         /* Remaining bytes. */
	fsHandle_t *handle;  /* File handle. */

	handle = FS_GetFileByHandle(f);

	/* Read. */
	loops = count;
	buf = (byte *)buffer;

	while (loops)
	{
		/* Read in chunks. */
		remaining = size;

		while (remaining)
		{
			if (handle->file)
			{
				r = fread(buf, 1, remaining, handle->file);
			}
			else
			{
				return 0;
			}

			if (r == 0)
			{
				if (!tried)
				{
					/* Might tried to read from a CD. */
					tried = true;
				}
				else
				{
					/* Already tried once. */
					return size - remaining;
				}
			}
			else if (r == -1)
			{
				Com_Error(ERR_FATAL,
						"%s: -1 bytes read from '%s'",
						__func__, handle->name);
				return 0;
			}

			remaining -= r;
			buf += r;
		}

		loops--;
	}

	return size;
}

/*
 * Filename is reletive to the quake search path
 * A null buffer will just return the file length
 * pad adds bytes at the end of the buffer
 * The buffer must be freed by the caller with FS_FreeFile
 */
int
FS_LoadFile2(const char *path, void **buffer, int pad)
{
	fileHandle_t f;
	int size;

	size = FS_FOpenFile(path, &f, false);

	if (size <= 0)
	{
		if (!size)
		{
			FS_FCloseFile(f);
		}

		if (buffer)
		{
			*buffer = NULL;
		}

		return size;
	}

	if (buffer)
	{
		*buffer = Z_Malloc(size + (pad < 0 ? 0 : pad));
		FS_Read(*buffer, size, f);
	}

	FS_FCloseFile(f);

	return size;
}

int
FS_LoadFile(const char *path, void **buffer)
{
	return FS_LoadFile2(path, buffer, 1); /* safety null byte */
}

void
FS_FreeFile(void *buffer)
{
	if (buffer == NULL)
	{
		FS_DPrintf("FS_FreeFile: NULL buffer.\n");
		return;
	}

	Z_Free(buffer);
}

static fsRawPath_t *
FS_FreeRawPaths(fsRawPath_t *start, fsRawPath_t *end)
{
	fsRawPath_t *cur = start;
	fsRawPath_t *next;

	while (cur != end)
	{
		next = cur->next;
		Z_Free(cur);
		cur = next;
	}

	return cur;
}

static fsSearchPath_t *
FS_FreeSearchPaths(fsSearchPath_t *start, fsSearchPath_t *end)
{
	fsSearchPath_t *cur = start;
	fsSearchPath_t *next;

	while (cur != end)
	{
		if (cur->pack)
		{
			if (cur->pack->pak)
			{
				fclose(cur->pack->pak);
			}

			Z_Free(cur->pack->files);
			Z_Free(cur->pack);
		}

		next = cur->next;
		Z_Free(cur);
		cur = next;
	}

	return cur;
}

/*
 * The bounds of a pak, as pure functions of the size of the file.
 * Each returns true when the values are acceptable.
 */

/*
 * The directory (offset and length from the header) must lie inside
 * the file and hold a whole number of entries. That bounds the entry
 * count by the file size; a pak with more than MAX_FILES_IN_PACK entries
 * still loads, with a warning, as before. Written without a sum that can
 * wrap.
 */
qboolean
FS_PakDirectoryInBounds(long long packSize, int dirofs, int dirlen)
{
	if ((packSize < 0) || (dirofs < 0) || (dirlen <= 0))
	{
		return false;
	}

	if ((dirlen % sizeof(dpackfile_t)) != 0)
	{
		return false;
	}

	if (dirofs > packSize)
	{
		return false;
	}

	return dirlen <= packSize - dirofs;
}

/*
 * An entry (position and length) must lie inside the pack.
 */
qboolean
FS_PakEntryInBounds(long long packSize, int offset, int size)
{
	if ((packSize < 0) || (offset < 0) || (size < 0))
	{
		return false;
	}

	if (offset > packSize)
	{
		return false;
	}

	return size <= packSize - offset;
}

/*
 * The name of a directory entry must hold a terminator inside its field.
 */
qboolean
FS_PakNameTerminated(const char *name, size_t fieldSize)
{
	return memchr(name, '\0', fieldSize) != NULL;
}

/*
 * A file with the name of a pak that is none ends the engine. The one
 * exception is baseq2 of the folder the player chose, while that folder is
 * tried: it would end every later start as well. In a mod of that folder
 * it ends the engine, as at any other place.
 */
static void
FS_PakBroken(const char *packPath, const char *what)
{
	if (fs_tryingDataDir)
	{
		Com_Printf("Skipping '%s': it %s\n", packPath, what);
		return;
	}

	Com_Error(ERR_FATAL, "FS_LoadPAK: '%s' %s", packPath, what);
}

/*
 * Takes an explicit (not game tree related) path to a pak file.
 *
 * Loads the header and directory, adding the files at the beginning of the
 * list so they override previous pack files.
 *
 * A pak whose header is cut short or whose directory is empty is a fatal
 * error, with the one exception of FS_PakBroken. A pak whose directory or
 * entries do not fit the file is reported on the console, its handle
 * closed, and NULL returned so the caller skips it.
 */
static fsPack_t *
FS_LoadPAK(const char *packPath)
{
	int i; /* Loop counter. */
	int numFiles; /* Number of files in PAK. */
	long long packSize; /* Size of the PAK file. */
	FILE *handle; /* File handle. */
	fsPackFile_t *files; /* List of files in PAK. */
	fsPack_t *pack; /* PAK file. */
	dpackheader_t header; /* PAK file header. */
	dpackfile_t *info = NULL; /* PAK info. */

	handle = Q_fopen(packPath, "rb");

	if (handle == NULL)
	{
		return NULL;
	}

	if (fread(&header, 1, sizeof(dpackheader_t), handle) != sizeof(dpackheader_t))
	{
		fclose(handle);
		FS_PakBroken(packPath, "is too short.");
		return NULL;
	}

	if (LittleLong(header.ident) != IDPAKHEADER)
	{
		fclose(handle);
		FS_PakBroken(packPath, "is not a pack file");
		return NULL;
	}

	header.dirofs = LittleLong(header.dirofs);
	header.dirlen = LittleLong(header.dirlen);

	numFiles = header.dirlen / sizeof(dpackfile_t);

	if ((numFiles == 0) || (header.dirlen < 0) || (header.dirofs < 0))
	{
		fclose(handle);
		FS_PakBroken(packPath, "is too short.");
		return NULL;
	}

	if ((fseek(handle, 0, SEEK_END) != 0) || ((packSize = ftell(handle)) < 0))
	{
		fclose(handle);
		Com_Printf("%s: '%s' cannot be sized, skipped\n", __func__, packPath);
		return NULL;
	}

	if (!FS_PakDirectoryInBounds(packSize, header.dirofs, header.dirlen))
	{
		fclose(handle);
		Com_Printf("%s: '%s' has a bad directory (offset %i, length %i, "
				"file size %lld), skipped\n",
				__func__, packPath, header.dirofs, header.dirlen, packSize);
		return NULL;
	}

	if (numFiles > MAX_FILES_IN_PACK)
	{
		Com_Printf("%s: '%s' has %i > %i files\n",
			__func__, packPath, numFiles, MAX_FILES_IN_PACK);
	}

	info = malloc(header.dirlen);
	if (!info)
	{
		fclose(handle);
		Com_Error(ERR_FATAL, "%s: '%s' is to big for read %d",
				__func__, packPath, header.dirlen);
		return NULL;
	}

	if ((fseek(handle, header.dirofs, SEEK_SET) != 0) ||
		(fread(info, 1, header.dirlen, handle) != (size_t)header.dirlen))
	{
		free(info);
		fclose(handle);
		Com_Printf("%s: '%s' directory cannot be read, skipped\n",
			__func__, packPath);
		return NULL;
	}

	/* Check every entry before anything is kept. */
	for (i = 0; i < numFiles; i++)
	{
		if (!FS_PakNameTerminated(info[i].name, sizeof(info[i].name)) ||
			!FS_PakEntryInBounds(packSize, LittleLong(info[i].filepos),
				LittleLong(info[i].filelen)))
		{
			free(info);
			fclose(handle);
			Com_Printf("%s: '%s' entry %i is out of bounds, skipped\n",
				__func__, packPath, i);
			return NULL;
		}
	}

	files = Z_Malloc(numFiles * sizeof(fsPackFile_t));

	/* Parse the directory. */
	for (i = 0; i < numFiles; i++)
	{
		Q_strlcpy(files[i].name, info[i].name, sizeof(info[i].name));
		files[i].offset = LittleLong(info[i].filepos);
		files[i].size = LittleLong(info[i].filelen);
	}
	free(info);

	pack = Z_Malloc(sizeof(fsPack_t));
	Q_strlcpy(pack->name, packPath, sizeof(pack->name));
	pack->pak = handle;
	pack->numFiles = numFiles;
	pack->files = files;

	Com_Printf("Added packfile '%s' (%i files).\n", pack->name, numFiles);

	return pack;
}

/*
 * Allows enumerating all of the directories in the search path.
 */
const char *
FS_NextPath(const char *prevPath)
{
	char *prev;
	fsSearchPath_t *search;

	if (prevPath == NULL)
	{
		return fs_gamedir;
	}

	prev = fs_gamedir;

	for (search = fs_searchPaths; search; search = search->next)
	{
		if (search->pack != NULL)
		{
			continue;
		}

		if (prevPath == prev)
		{
			return search->path;
		}

		prev = search->path;
	}

	return NULL;
}

static void
FS_Path_f(void)
{
	int i;
	int totalFiles = 0;
	fsSearchPath_t *search;
	fsHandle_t *handle;
	fsLink_t *link;

	Com_Printf("Current search path:\n");

	for (search = fs_searchPaths; search; search = search->next)
	{
		if (search->pack != NULL)
		{
			Com_Printf("%s (%i files)\n", search->pack->name,
					search->pack->numFiles);
			totalFiles += search->pack->numFiles;
		}
		else
		{
			Com_Printf("%s\n", search->path);
		}
	}

	Com_Printf("\n");

	Com_Printf("Raw search paths:\n");
	for (fsRawPath_t* raw = fs_rawPath; raw != NULL; raw = raw->next)
	{
		Com_Printf("%s\n", raw->path);
	}

	Com_Printf("\n");

	for (i = 0, handle = fs_handles; i < MAX_HANDLES; i++, handle++)
	{
		if (handle->file != NULL)
		{
			Com_Printf("Handle %i: '%s'.\n", i + 1, handle->name);
		}
	}

	for (i = 0, link = fs_links; link; i++, link = link->next)
	{
		Com_Printf("Link %i: '%s' -> '%s'.\n", i, link->from, link->to);
	}

	Com_Printf("----------------------\n");

	Com_Printf("%i files in PAK files.\n", totalFiles);
}

/*
 * Creates a filelink_t.
 */
static void
FS_Link_f(void)
{
	fsLink_t *l, **prev;

	if (Cmd_Argc() != 3)
	{
		Com_Printf("USAGE: link <from> <to>\n");
		return;
	}

	/* See if the link already exists. */
	prev = &fs_links;

	for (l = fs_links; l != NULL; l = l->next)
	{
		if (strcmp(l->from, Cmd_Argv(1)) == 0)
		{
			Z_Free(l->to);

			if (strlen(Cmd_Argv(2)) == 0)
			{
				/* Delete it. */
				*prev = l->next;
				Z_Free(l->from);
				Z_Free(l);
				return;
			}

			l->to = CopyString(Cmd_Argv(2));
			return;
		}

		prev = &l->next;
	}

	/* Create a new link. */
	l = Z_Malloc(sizeof(*l));
	l->next = fs_links;
	fs_links = l;
	l->from = CopyString(Cmd_Argv(1));
	l->length = strlen(l->from);
	l->to = CopyString(Cmd_Argv(2));
}

/*
 * Create a list of files that match a criteria. If the system could not list
 * all of the directory, the reason is in errno, else that is 0; ENOENT is for
 * a directory that is not there.
 */
strlist_t
FS_ListFiles(const char *findname,
		unsigned musthave, unsigned canthave)
{
	strlist_t list;
	const char *s;
	int err;

	StrList_Init(&list, 0);

	s = Sys_FindFirst(findname, musthave, canthave);

	while (s)
	{
		if (s[strlen(s) - 1] != '.')
		{
			StrList_Append(&list, s);
		}

		errno = 0; /* and it stays so if all names were listed */
		s = Sys_FindNext(musthave, canthave);
	}

	err = errno;
	Sys_FindClose();
	errno = err;

	return list;
}

/*
 * Compare file attributes (musthave and canthave) in packed files. If
 * "output" is not NULL, "size" is greater than zero and the file matches the
 * attributes then a copy of the matching string will be placed there (with
 * SFF_SUBDIR it changes).
 */
static qboolean
ComparePackFiles(const char *findname, const char *name, unsigned musthave,
		unsigned canthave, char *output, int size)
{
	qboolean retval;
	char *ptr;
	char buffer[MAX_OSPATH];

	Q_strlcpy(buffer, name, sizeof(buffer));

	if ((canthave & SFF_SUBDIR) && (name[strlen(name) - 1] == '/'))
	{
		return false;
	}

	if (musthave & SFF_SUBDIR)
	{
		if ((ptr = strrchr(buffer, '/')) != NULL)
		{
			*ptr = '\0';
		}
		else
		{
			return false;
		}
	}

	if ((musthave & SFF_HIDDEN) || (canthave & SFF_HIDDEN))
	{
		if ((ptr = strrchr(buffer, '/')) == NULL)
		{
			ptr = buffer;
		}

		if (((musthave & SFF_HIDDEN) && (ptr[1] != '.')) ||
			((canthave & SFF_HIDDEN) && (ptr[1] == '.')))
		{
			return false;
		}
	}

	if (canthave & SFF_RDONLY)
	{
		return false;
	}

	retval = glob_match((char *)findname, buffer);

	if (retval && (output != NULL))
	{
		Q_strlcpy(output, buffer, size);
	}

	return retval;
}

/*
 * Create a list of files that match a criteria.
 * Searchs are relative to the game directory and use all the search paths
 * including .pak files.
 */
strlist_t
FS_ListFiles2(const char *findname,
		unsigned musthave, unsigned canthave)
{
	strlist_t list;
	fsSearchPath_t *search;

	StrList_Init(&list, 0);

	for (search = fs_searchPaths; search != NULL; search = search->next)
	{
		strlist_t tmplist;
		char path[MAX_OSPATH];
		size_t splen;
		int i;

		if (search->pack)
		{
			if (canthave & SFF_INPACK)
			{
				continue;
			}

			for (i = 0; i < search->pack->numFiles; i++)
			{
				if (ComparePackFiles(findname, search->pack->files[i].name,
							musthave, canthave, path, sizeof(path)))
				{
					if (!StrList_Contains(&list, path))
					{
						StrList_Append(&list, path);
					}
				}
			}
		}

		if ((musthave & SFF_INPACK) ||
			(*search->path == '\0'))
		{
			continue;
		}

		/* files from host filesystem */
		Com_sprintf(path, sizeof(path), "%s/%s", search->path, findname);
		tmplist = FS_ListFiles(path, musthave, canthave);

		splen = strlen(search->path);

		for (i = 0; i < tmplist.num; i++)
		{
			const char *s = tmplist.data[i] + splen + 1;

			if (!StrList_Contains(&list, s))
			{
				StrList_Append(&list, s);
			}
		}

		StrList_Free(&tmplist);
	}

	return list;
}

/*
 * Whether a file of a pak that is searched has a name that wanted takes. It
 * ends at the first, where FS_ListFiles2 lists them all.
 */
qboolean
FS_AnyInPacks(int (*wanted)(const char *name))
{
	const fsSearchPath_t *search;
	int i;

	for (search = fs_searchPaths; search; search = search->next)
	{
		for (i = 0; search->pack && (i < search->pack->numFiles); i++)
		{
			if (wanted(search->pack->files[i].name))
			{
				return true;
			}
		}
	}

	return false;
}

/*
 * Comparator for mod sorting
 */
static int
Q_sort_modcmp(const void *p1, const void *p2)
{
	static const char *first_mods[] = {BASEDIRNAME, "xatrix", "rogue", "ctf"};
	static const unsigned short int first_mods_qty = ARRLEN(first_mods);

	const char * s1 = * (char * const *)p1;
	const char * s2 = * (char * const *)p2;

	for (unsigned short int i = 0; i < first_mods_qty; i++)
	{
		if (!Q_stricmp(first_mods[i], s1))
		{
			return -1;
		}
		if (!Q_stricmp(first_mods[i], s2))
		{
			return 1;
		}
	}
	return Q_stricmp(s1, s2);
}

/*
 * Combs all Raw search paths to find game dirs containing PAK files.
 * Returns an alphabetized array of unique relative dir names.
 */
static qboolean
HasValidPack(const char *dir)
{
	const fsPackTypes_t *pkt;

	// iterate over supported pack types
	for (pkt = fs_packtypes; pkt < ARREND(fs_packtypes); pkt++)
	{
		strlist_t packs;
		char findnamepattern[MAX_OSPATH];
		int i, npacks = 0;

		Com_sprintf(findnamepattern, sizeof(findnamepattern), "%s/*.%s",
			dir, pkt->suffix);

		packs = FS_ListFiles(findnamepattern, 0, 0);

		/* a directory is no pak: a server's condump could make one of
		   any name (FIX435) */
		for (i = 0; i < packs.num; i++)
		{
			npacks += Sys_IsFile(packs.data[i]);
		}

		StrList_Free(&packs);

		if (npacks)
		{
			return true;
		}
	}

	return false;
}

strlist_t
FS_ListMods(void)
{
	strlist_t list;

	StrList_Init(&list, 0);

	for (fsRawPath_t *search = fs_rawPath; search; search = search->next)
	{
		strlist_t dirchildren;
		const char *path;
		char searchpath[MAX_OSPATH];
		size_t splen;
		int i;

		splen = strlen(search->path);
		if (!splen)
		{
			continue;
		}

		// make sure this Raw path ends with a '/' otherwise FS_ListFiles will open its parent dir
		if (search->path[splen - 1] != '/')
		{
			Com_sprintf(searchpath, sizeof(searchpath), "%s/*", search->path);
			path = searchpath;
		}
		else
		{
			path = search->path;
		}

		dirchildren = FS_ListFiles(path, 0, 0);

		// iterate over the children of this Raw path (unless we've already got enough mods)
		for (i = 0; i < dirchildren.num && list.num < MAX_MODS; i++)
		{
			const char *modname;

			if (!HasValidPack(dirchildren.data[i]))
			{
				continue;
			}

			modname = strrchr(dirchildren.data[i], '/');
			if (!modname)
			{
				continue;
			}

			modname++;

			if (!StrList_Contains(&list, modname))
			{
				StrList_Append(&list, modname);
			}
		}

		StrList_Free(&dirchildren);
	}

	if (list.num > 1)
	{
		qsort(list.data, list.num, sizeof(char *), Q_sort_modcmp);
	}

	return list;
}

/* gamex86.dll, game_x64.dll, gamei386.so, kmq2gamex86.dll: a game library
   by its name, for whichever system. */
static qboolean
FS_IsGameLibrary(const char *path)
{
	const char *name = strrchr(path, '/') + 1;
	const char *ext = strrchr(name, '.');

	if (!Q_strncasecmp(name, "kmq2", 4))
	{
		name += 4;
	}

	return ext && !Q_strncasecmp(name, "game", 4) &&
		(!Q_stricmp(ext, ".dll") || !Q_stricmp(ext, ".so") || !Q_stricmp(ext, ".dylib")) &&
		Sys_IsFile(path);
}

/*
 * True for a mod whose directories hold a game library, and none that this
 * program would load (Sys_GetGameAPI): it would run with the library of the
 * base game, without its own monsters and items (FIX542).
 */
qboolean
FS_ModNeedsLibrary(const char *name)
{
	qboolean other = false;
	char path[MAX_OSPATH];

	/* the base game's library comes with the program */
	if (!Q_stricmp(name, BASEDIRNAME))
	{
		return false;
	}

	for (fsRawPath_t *search = fs_rawPath; search; search = search->next)
	{
		strlist_t files;

#ifndef STATIC_MODULES /* which loads no library */
		Com_sprintf(path, sizeof(path), "%s/%s/%s", search->path, name, GAMELIBNAME);

		if (Sys_IsFile(path))
		{
			return false;
		}
#endif

		Com_sprintf(path, sizeof(path), "%s/%s/*", search->path, name);
		files = FS_ListFiles(path, 0, 0);

		for (int i = 0; i < files.num && !other; i++)
		{
			other = FS_IsGameLibrary(files.data[i]);
		}

		StrList_Free(&files);
	}

	return other;
}

/*
 * Directory listing.
 */
static void
FS_Dir_f(void)
{
	const char *path, *wildcard;

	wildcard = (Cmd_Argc() > 1) ? Cmd_Argv(1) : "*.*";

	/* a server's line may give dir: like FS_FOpenFile it stays below
	   the search paths, whoever asks (FIX456) */
	if (FS_NameEscapes(wildcard))
	{
		Com_Printf("dir: refusing a name with a '..' component.\n");
		return;
	}

	for (path = FS_NextPath(NULL); path; path = FS_NextPath(path))
	{
		strlist_t dirs;
		char findname[MAX_OSPATH];
		int i;

		Com_sprintf(findname, sizeof(findname), "%s/%s", path, wildcard);

		Com_Printf("Directory of '%s'.\n", findname);
		Com_Printf("----\n");

		dirs = FS_ListFiles(findname, 0, 0);

		for (i = 0; i < dirs.num; i++)
		{
			const char *lastsep;

			lastsep = strrchr(dirs.data[i], '/');

			Com_Printf("%s\n",
				lastsep ? lastsep + 1 : dirs.data[i]);
		}

		StrList_Free(&dirs);

		Com_Printf("\n");
	}
}

// --------

/*
 * This function returns true if a real file (e.g. not something
 * in a pak, something in the file system itself) exists in the
 * current gamedir.
 */
qboolean
FS_FileInGamedir(const char *file)
{
	const char *path;

	/* now run through the search paths */
	path = NULL;

	while (1)
	{
		char name[MAX_OSPATH];
		FILE *fd;

		path = FS_NextPath(path);

		if (!path)
		{
			return false;     /* couldn't find one anywhere */
		}

		Com_sprintf(name, MAX_OSPATH, "%s/%s", path, file);

		if ((fd = Q_fopen(name, "rb")) != NULL)
		{
			fclose(fd);
			return true;
		}
	}

	return false;
}

/*
 * This function loads the given .pak file from the
 * fs_gamedir. There's no need to load from other dirs since
 * fs_gamedir is the only dir written to at runtime.
 */
qboolean
FS_AddPAKFromGamedir(const char *pak)
{
	char path[MAX_OSPATH];

	Com_sprintf(path, sizeof(path), "%s/%s", fs_gamedir, pak);

	// Check of the file really exists.
	FILE *fd;

	if ((fd = Q_fopen(path, "rb")) == NULL)
	{
		assert(fd && "FS_AddPAKfromGamedir() called with nonexisting file");;
	}
	else
	{
		fclose(fd);
	}

	// Depending on filetype we must load it as .pak.
	for (int i = 0; i < ARRLEN(fs_packtypes); i++)
	{
		// Not the current filetype, next one please.
		if (strncmp(pak + strlen(pak) - strlen(fs_packtypes[i].suffix), fs_packtypes[i].suffix, strlen(fs_packtypes[i].suffix)))
		{
			continue;
		}

		fsPack_t *pakfile = NULL;

		switch (fs_packtypes[i].format)
		{
			case PAK:
				pakfile = FS_LoadPAK(path);
				break;
		}

		if (pakfile == NULL)
		{
			// Couldn't load it.
			return false;
		}
		else
		{
			fsSearchPath_t *search;

			FS_SortPack(pakfile);

			// Add it.
			search = Z_Malloc(sizeof(fsSearchPath_t));
			search->pack = pakfile;
			search->next = fs_searchPaths;
			fs_searchPaths = search;

			return true;
		}
	}

	// Apparently we didn't load anything.
	return false;
}

const char*
FS_GetNextRawPath(const char* lastRawPath)
{
	assert(fs_rawPath != NULL && "Don't call this if before FS_InitFilesystem()");

	if (lastRawPath == NULL)
	{
		return fs_rawPath->path;
	}

	for (fsRawPath_t* rp = fs_rawPath; rp != NULL; rp = rp->next)
	{
		if (rp->path == lastRawPath)
		{
			return (rp->next != NULL) ? rp->next->path : NULL;
		}
	}

	return NULL;
}

#ifdef _MSC_VER // looks like MSVC/the Windows CRT doesn't have basename()
// returns the last part of the given pathname, after last (back)slash
// if the last character is a (back)slash, it's removed (set to '\0')
static char* basename( char* n )
{
	size_t l = strlen(n);
	while (n[l - 1] == '\\' || n[l - 1] == '/') // cut off trailing (back)slashes, if any
	{
		--l;
		n[l] = '\0';
	}
	char* r1 = strrchr(n, '\\');
	char* r2 = strrchr(n, '/');
	if (r1 != NULL)
		return (r2 == NULL || r1 > r2) ? (r1 + 1) : (r2 + 1);
	return (r2 != NULL) ? (r2 + 1) : n;
}
#endif // _MSC_VER

static void
FS_AddDirToSearchPath(char *dir, qboolean create)
{
	char *file;
	char path[MAX_OSPATH];
	char *tmp;
	int i, j, k;
	fsPack_t *pack = NULL;
	fsSearchPath_t *search;
	qboolean nextpak;
	size_t len = strlen(dir);

	// The directory must not end with an /. It would
	// f*ck up the logic in other parts of the game...
	if (dir[len - 1] == '/' || dir[len - 1] == '\\')
	{
		dir[len - 1] = '\0';
	}

	// Set the current directory as game directory. This
	// is somewhat fragile since the game directory MUST
	// be the last directory added to the search path.
	Q_strlcpy(fs_gamedir, dir, sizeof(fs_gamedir));

	if (create)
	{
		/* Fatal on purpose: this runs while the search path is built, at
		   start-up and from FS_BuildGameSpecificSearchPath, with the
		   previous path already torn down, so a caller cannot be handed
		   back a half built one. The game cvar's check leaves only a
		   single name below the write directory, which a player would
		   have to have made a file himself. */
		FS_CreatePath(fs_gamedir);
	}

	// Add the directory itself.
	search = Z_Malloc(sizeof(fsSearchPath_t));
	Q_strlcpy(search->path, dir, sizeof(search->path));
	search->next = fs_searchPaths;
	fs_searchPaths = search;

	// Numbered paks contain the official game data, they
	// need to be added first and are marked protected.
	// Files from protected paks are never offered for
	// download.
	for (i = 0; i < ARRLEN(fs_packtypes); i++)
	{
		for (j = 0; j < MAX_PAKS; j++)
		{
			Com_sprintf(path, sizeof(path), "%s/pak%d.%s", dir, j, fs_packtypes[i].suffix);

			switch (fs_packtypes[i].format)
			{
				case PAK:
					pack = FS_LoadPAK(path);

					if (pack)
					{
						pack->isProtectedPak = true;
					}

					break;
			}

			if (pack == NULL)
			{
				continue;
			}

			FS_SortPack(pack);

			search = Z_Malloc(sizeof(fsSearchPath_t));
			search->pack = pack;
			search->next = fs_searchPaths;
			fs_searchPaths = search;
		}
	}

	// All other pak files are added after the numbered paks.
	// They aren't sorted in any way, but added in the same
	// sequence as they're returned by FS_ListFiles. This is
	// fragile and file system dependend. We cannot change
	// this, since it might break existing installations.
	for (i = 0; i < ARRLEN(fs_packtypes); i++)
	{
		strlist_t list;

		Com_sprintf(path, sizeof(path), "%s/*.%s", dir, fs_packtypes[i].suffix);

		list = FS_ListFiles(path, 0, 0);

		for (j = 0; j < list.num; j++)
		{
			// Sort out numbered paks. This is as inefficient as
			// it can be, but it doesn't matter. This is done only
			// once at client or game startup.
			nextpak = false;

			for (k = 0; k < MAX_PAKS; k++)
			{
				// basename() may alter the given string.
				// We need to work around that...
				tmp = strdup(list.data[j]);
				file = basename(tmp);

				Com_sprintf(path, sizeof(path), "pak%d.%s", k, fs_packtypes[i].suffix);

				if (Q_strcasecmp(path, file) == 0)
				{
					nextpak = true;
					free(tmp);
					break;
				}

				free(tmp);
			}

			if (nextpak)
			{
				continue;
			}

			switch (fs_packtypes[i].format)
			{
				case PAK:
					pack = FS_LoadPAK(list.data[j]);
					break;
			}

			if (pack == NULL)
			{
				continue;
			}

			FS_SortPack(pack);

			pack->isProtectedPak = false;

			search = Z_Malloc(sizeof(fsSearchPath_t));
			search->pack = pack;
			search->next = fs_searchPaths;
			fs_searchPaths = search;
		}

		StrList_Free(&list);
	}
}

static void
FS_BuildGenericSearchPath(void)
{
	// We may not use the va() function from shared.c
	// since its buffersize is 1024 while most OS have
	// a maximum path size of 4096...
	char path[MAX_OSPATH];

	fsRawPath_t *search = fs_rawPath;

	while (search != NULL) {
		Com_sprintf(path, sizeof(path), "%s/%s", search->path, BASEDIRNAME);
		FS_AddDirToSearchPath(path, search->create);

		search = search->next;
	}

	// Until here we've added the generic directories to the
	// search path. Save the current head node so we can
	// distinguish generic and specialized directories.
	fs_baseSearchPaths = fs_searchPaths;

	// We need to create the game directory.
	Sys_Mkdir(fs_gamedir);

	// We need to create the screenshot directory since the
	// render dll doesn't link the filesystem stuff.
	Com_sprintf(path, sizeof(path), "%s/scrnshot", fs_gamedir);
	Sys_Mkdir(path);
}

// filesystem.c is used by the client and the server,
// it includes common.h only. Not the client not the
// server header. The game reset logic messes with
// client state, so we need some forwar declarations
// here.
// The unit tests save the config as the client does.
#if !defined(DEDICATED_ONLY) || defined(YQ2_UNIT_TESTS)
qboolean CL_WriteConfiguration(void);
#endif

#ifndef DEDICATED_ONLY
// Variables
extern qboolean menu_startdemoloop;

// Functions
void CL_ConfigNotice(void);
#endif

/*
 * Returns true if name can be a game directory: a single file
 * name, without path separators, ':', '..', '$' or control bytes, and
 * shorter than MAX_QPATH, the size of the buffers it is kept in
 * (userGivenGame, cl.gamedir). The empty string is valid and means
 * baseq2.
 */
qboolean
FS_GameDirValid(const char *name)
{
	const unsigned char *c;

	if (!strcmp(name, ".") || strstr(name, "..") ||
		strlen(name) >= MAX_QPATH)
	{
		return false;
	}

	for (c = (const unsigned char *)name; *c; c++)
	{
		/* a '$' has a meaning in a line of command text, and a server
		   gives the name (FIX454) */
		if (*c < ' ' || *c == 0x7f || *c == '/' || *c == '\\' || *c == ':' || *c == '$')
		{
			return false;
		}
	}

#ifdef FS_CHOSEN_DATADIR
	/* a directory of that name would keep the choice from being saved */
	if (Q_stricmp(name, DATADIR_FILE) == 0)
	{
		return false;
	}
#endif

	return true;
}

void
FS_BuildGameSpecificSearchPath(const char *dir)
{
	// We may not use the va() function from shared.c
	// since its buffersize is 1024 while most OS have
	// a maximum path size of 4096...
	char path[MAX_OSPATH] = {0};
	int i;
	fsRawPath_t *search;

#if !defined(DEDICATED_ONLY) || defined(YQ2_UNIT_TESTS)
	// Write the config. Otherwise changes made by the
	// current mod are lost.
	CL_WriteConfiguration();
#endif

	// empty string means baseq2
	if(dir[0] == '\0')
	{
		dir = BASEDIRNAME;
	}

	// This is against PEBCAK. The user may give us paths like
	// xatrix/ or even /home/stupid/quake2/xatrix.
	if (!FS_GameDirValid(dir))
	{
		Com_Printf("Gamedir should be a single filename, not a path.\n");
		return;
	}

	// We may already have specialised directories in our search
	// path. This can happen if the server changes the mod. Let's
	// remove them.
	fs_searchPaths = FS_FreeSearchPaths(fs_searchPaths, fs_baseSearchPaths);

	/* Close open files for game dir. */
	for (i = 0; i < MAX_HANDLES; i++)
	{
		if (strstr(fs_handles[i].name, dir) && (fs_handles[i].file != NULL))
		{
			FS_FCloseFile(i);
		}
	}

	// Enforce a renderer and sound backend restart to
	// purge all internal caches. This is rather hacky
	// but Quake II doesn't have a better mechanism...
	if ((dedicated != NULL) && (dedicated->value != 1))
	{
		Cbuf_AddKeptText("vid_restart\nsnd_restart\n");
	}

	Cvar_GameChanges(Q_stricmp(dir, BASEDIRNAME) == 0);

	// The game was reset to baseq2. Nothing to do here.
	if (Q_stricmp(dir, BASEDIRNAME) == 0) {
		Cvar_FullSet("gamedir", "", CVAR_SERVERINFO | CVAR_NOSET);
		Cvar_FullSet("game", "", CVAR_LATCH | CVAR_SERVERINFO);

		// fs_gamedir must be reset to the last
		// dir of the generic search path: the engine
		// wrote there at its start, and the next start
		// reads it first (FIX491).
		search = fs_rawPath;

		while (search->next != NULL)
		{
			search = search->next;
		}

		Com_sprintf(path, sizeof(path), "%s/%s", search->path, BASEDIRNAME);
		Q_strlcpy(fs_gamedir, path, sizeof(fs_gamedir));
	} else {
		Cvar_FullSet("gamedir", dir, CVAR_SERVERINFO | CVAR_NOSET);
		search = fs_rawPath;

		while (search != NULL) {
			Com_sprintf(path, sizeof(path), "%s/%s", search->path, dir);
			FS_AddDirToSearchPath(path, search->create);

			search = search->next;
		}
	}

	// Create the game directory and, since the render dll
	// doesn't link the filesystem stuff, its screenshot directory.
	if (!fs_started)
	{
		/* start-up (+set game x): a failure ends the engine, as it
		   always did */
		Sys_Mkdir(fs_gamedir);

		Com_sprintf(path, sizeof(path), "%s/scrnshot", fs_gamedir);
		Sys_Mkdir(path);
	}
	else
	{
		/* After start-up the name comes from the game cvar, which
		   server text and the serverdata packet set, and the write
		   root may hold a file of that name (the executable, a
		   renderer library, the console history) or not be
		   writable (FIX266). A failure is reported and the switch
		   goes on: the game stays in force and fs_gamedir stays
		   <root>/<game>, where nothing can be written, so each
		   writer there reports its own failure. What the other
		   search paths hold for the game is read as usual. */
		Com_sprintf(path, sizeof(path), "%s/scrnshot/", fs_gamedir);

		if (!FS_CreatePathTry(path))
		{
			Com_Printf("Couldn't make the game directory %s: a file of that name is there or it cannot be written.\n",
				fs_gamedir);
		}
	}

	// a saved game that was chosen in the old gamedir is another one here
	Cbuf_DropSlots();

	// the gamedir has changed, so read in the corresponding configs
	Qcommon_ExecConfigs(false);

#ifndef DEDICATED_ONLY
	CL_ConfigNotice();

	// This function is called whenever the game cvar changes =>
	// the player wants to switch to another mod. In that case the
	// list of music tracks needs to be loaded again (=> tracks
	// are possibly from the new mod dir)
	OGG_InitTrackList();

	// ...and the current list of maps in the "start network server" menu is
	// cleared so that it will be re-initialized when the menu is accessed
	CleanCachedMapsList();

	// Start the demoloop, if requested. This is kind of hacky: Normaly the
	// demo loop would be started by the menu, after changeing the 'game'
	// cvar. However, the demo loop is implemented by aliases. Since the
	// game isn't changed right after the cvar is set (but when the control
	// flow enters this function) the aliases evaulate to the wrong game.
	// Work around that by injection the demo loop into the command buffer
	// here, right after the game was changed. Do it only when the game was
	// changed though the menu, otherwise we might break into the demo loop
	// after we've received a latched cvar from the server.
	if (menu_startdemoloop)
	{
		Cbuf_AddText("d1\n");
		menu_startdemoloop = false;
	}
#endif
}

// returns the filename used to open f, but (if opened from pack) in correct case
// returns NULL if f is no valid handle
const char* FS_GetFilenameForHandle(fileHandle_t f)
{
	fsHandle_t* fsh = FS_GetFileByHandle(f);
	if(fsh)
	{
		return fsh->name;
	}
	return NULL;
}

// --------

static void FS_AddDirToRawPath (const char *rawdir, qboolean create, qboolean required) {
	char dir[MAX_OSPATH] = {0};

	// Get the realpath.
	if (!Sys_Realpath(rawdir, dir, sizeof(dir)))
	{
		if (required)
		{
			Com_Error(ERR_FATAL, "Couldn't add required directory %s to search path\n", rawdir);
		}

		return;
	}

	// Convert backslashes to forward slashes.
	Q_replacebackslash(dir);

	// Make sure that the dir doesn't end with a slash.
	for (size_t s = strlen(dir) - 1; s > 0; s--)
	{
		if (dir[s] == '/')
		{
			dir[s] = '\0';
		}
		else
		{
			break;
		}
	}

	// Bail out if the dir was already added.
	for (fsRawPath_t *search = fs_rawPath; search; search = search->next)
	{
		if (strcmp(search->path, dir) == 0)
		{
			return;
		}
	}

	// Add the directory.
	fsRawPath_t *search = Z_Malloc(sizeof(fsRawPath_t));
	Q_strlcpy(search->path, dir, sizeof(search->path));
	search->create = create;
	search->next = fs_rawPath;
	fs_rawPath = search;
}


static void
FS_BuildRawPath(void)
{
	// Add homedir, MUST be the last dir! Required,
	// otherwise the config cannot be written.
	if (!is_portable) {
		const char *homedir = Sys_GetHomeDir();

		if (homedir != NULL) {
			FS_AddDirToRawPath(homedir, true, true);
		}
	}

	// Add binary dir. Required, because the renderer
	// libraries are loaded from it.
	const char *binarydir = Sys_GetBinaryDir();

	if(binarydir[0] != '\0')
	{
		FS_AddDirToRawPath(binarydir, false, true);
	}

	// Add data dir. Required, when the user gives us
	// a data dir he expects it in a working state.
	FS_AddDirToRawPath(datadir[0] != '\0' ? datadir : ".", false, true);

	// Add SYSTEMDIR. Optional, the user may have a
	// binary compiled with SYSTEMWIDE (installed from
	// packages), but no systemwide game data.
#ifdef SYSTEMWIDE
	FS_AddDirToRawPath(SYSTEMDIR, false, false);
#endif

	// The CD must be the last directory of the path,
	// otherwise we cannot be sure that the game won't
	// stream the videos from the CD. Required, if the
	// user sets a CD path, he expects data getting
	// read from the CD.
	if (fs_cddir->string[0] != '\0') {
		FS_AddDirToRawPath(fs_cddir->string, false, true);
	}
}

// --------

#ifdef FS_CHOSEN_DATADIR

/*
 * The game data folder a player chose (TASK361). It is remembered in one
 * file, DATADIR_FILE in the home directory, beside the game directories
 * and in none of them: one line with the absolute path. It is used only
 * when no other place has the data.
 */

/* Only an absolute path without control characters is taken. */
static qboolean
FS_DataDirValid(const char *dir)
{
	const unsigned char *c;

	if (dir[0] != '/')
	{
		return false;
	}

	for (c = (const unsigned char *)dir; *c; c++)
	{
		if (*c < ' ' || *c == 0x7f)
		{
			return false;
		}
	}

	return true;
}

/* The path of DATADIR_FILE. False without a home directory. */
static qboolean
FS_DataDirFile(char *path, size_t len)
{
	const char *home = Sys_GetHomeDir();
	int n;

	if (home == NULL)
	{
		return false;
	}

	n = snprintf(path, len, "%s%s", home, DATADIR_FILE);

	return n > 0 && (size_t)n < len;
}

/*
 * Reads the remembered folder. False when there is none, or when the file
 * holds anything but one valid path that fits in dir; nothing is cut. len
 * is MAX_OSPATH at most.
 */
qboolean
FS_ReadDataDir(char *dir, size_t len)
{
	char path[MAX_OSPATH];
	char text[MAX_OSPATH + 1]; /* a longer file never fits in dir */
	size_t n;
	FILE *f;

	if (!FS_DataDirFile(path, sizeof(path)) || (f = Q_fopen(path, "rb")) == NULL)
	{
		return false;
	}

	n = fread(text, 1, sizeof(text), f);

	if (ferror(f))
	{
		n = 0;
	}

	fclose(f);

	if (n > 0 && text[n - 1] == '\n')
	{
		n--;
	}

	if (n == 0 || n >= len || memchr(text, '\0', n) != NULL)
	{
		return false;
	}

	memcpy(dir, text, n);
	dir[n] = '\0';

	return FS_DataDirValid(dir);
}

/* Remembers dir. False, and no half written file, when it cannot. */
qboolean
FS_WriteDataDir(const char *dir)
{
	char path[MAX_OSPATH];
	qboolean ok;
	FILE *f;

	if (!FS_DataDirValid(dir) || strlen(dir) >= MAX_OSPATH ||
		!FS_DataDirFile(path, sizeof(path)) || (f = Q_fopen(path, "wb")) == NULL)
	{
		return false;
	}

	ok = fprintf(f, "%s\n", dir) > 0;

	if (fclose(f) != 0 || !ok)
	{
		Sys_Remove(path);
		return false;
	}

	return true;
}

static qboolean
FS_HasGameData(void)
{
	return FS_FileExists("pics/colormap.pcx");
}

static void
FS_RebuildGenericSearchPath(void)
{
	fs_searchPaths = FS_FreeSearchPaths(fs_searchPaths, NULL);
	fs_baseSearchPaths = NULL;
	FS_BuildGenericSearchPath();
}

/*
 * True when baseq2/pak0.pak of dir is on the search path as a pack: a file
 * of that name that is no pack file was left out (FS_LoadPAK).
 */
static qboolean
FS_DataDirMounted(const char *dir)
{
	char real[MAX_OSPATH], pak[MAX_OSPATH];
	fsSearchPath_t *search;

	/* a raw path is kept with its links resolved (FS_AddDirToRawPath) */
	if (!Sys_Realpath(dir, real, sizeof(real)))
	{
		return false;
	}

	Com_sprintf(pak, sizeof(pak), "%s/%s/pak0.pak", real, BASEDIRNAME);

	for (search = fs_searchPaths; search; search = search->next)
	{
		if (search->pack && strcmp(search->pack->name, pak) == 0)
		{
			return true;
		}
	}

	return false;
}

/*
 * True for the folder of the 2023 edition, whose levels this game cannot
 * load. It is known by its files, since a folder can be renamed: the
 * edition's own archive, or its game library without the one that every
 * original game for Windows has beside pak0.pak (FIX542).
 */
static qboolean
FS_Is2023Edition(const char *dir)
{
	char path[MAX_OSPATH + 32];

	Com_sprintf(path, sizeof(path), "%s/Q2Game.kpf", dir);

	if (Sys_IsFile(path))
	{
		return true;
	}

	Com_sprintf(path, sizeof(path), "%s/%s/game_x64.dll", dir, BASEDIRNAME);

	if (!Sys_IsFile(path))
	{
		return false;
	}

	Com_sprintf(path, sizeof(path), "%s/%s/gamex86.dll", dir, BASEDIRNAME);

	return !Sys_IsFile(path);
}

/* The line in the console about a folder that is not used, or should not be.
   which says where its name is from. */
static void
FS_PrintWrongDataDir(const char *dir, const char *which)
{
	Com_Printf(FS_Is2023Edition(dir) ?
		"The 2023 edition of Quake II is in '%s'%s. This game cannot load its "
		"levels: use the folder of the original game.\n" :
		"The game data is not in '%s'%s.\n", dir, which);
}

/*
 * Puts dir on the search path, behind every other directory, when its
 * baseq2/pak0.pak is a pack file and the game's data is found with it. Else
 * the search path is what it was.
 */
static qboolean
FS_UseDataDir(const char *dir)
{
	fsRawPath_t *before = fs_rawPath;
	char pak[MAX_OSPATH];
	qboolean found;
	FILE *f;
	int n;

	n = snprintf(pak, sizeof(pak), "%s/%s/pak0.pak", dir, BASEDIRNAME);

	if (!FS_DataDirValid(dir) || n < 0 || (size_t)n >= sizeof(pak) ||
		FS_Is2023Edition(dir) || !Sys_IsFile(pak) || (f = Q_fopen(pak, "rb")) == NULL)
	{
		return false;
	}

	fclose(f);

	fs_tryingDataDir = true;
	FS_AddDirToRawPath(dir, false, false);
	FS_RebuildGenericSearchPath();
	found = FS_DataDirMounted(dir) && FS_HasGameData();

	if (!found)
	{
		fs_rawPath = FS_FreeRawPaths(fs_rawPath, before);
		FS_RebuildGenericSearchPath();
	}

	fs_tryingDataDir = false;

	return found;
}

/*
 * Called once the search path is built. A start that has the game's data is
 * left as it is, and so is one that never uses the remembered folder: with
 * a data directory on the command line (-datadir or basedir; datadir is
 * empty without one), -portable, or a dedicated server. Else the
 * remembered folder is tried. Returns true when the data is still missing
 * and the player may be asked for it: not when the start has arguments,
 * which a double click never passes.
 */
qboolean
FS_FindGameData(void)
{
	char dir[MAX_OSPATH];

	/* used all the same: who types a folder may know why */
	if (datadir[0] != '\0' && FS_Is2023Edition(datadir))
	{
		FS_PrintWrongDataDir(datadir, ", given on the command line");
	}

	if (datadir[0] != '\0' || is_portable || Cvar_VariableValue("dedicated") || FS_HasGameData())
	{
		return false;
	}

	if (FS_ReadDataDir(dir, sizeof(dir)))
	{
		if (FS_UseDataDir(dir))
		{
			Com_Printf("Using the game data in '%s', the folder chosen before.\n", dir);
			return false;
		}

		FS_PrintWrongDataDir(dir, ", the folder chosen before");
	}

	return COM_Argc() == 1;
}

/*
 * What to say about a folder that cannot be used, before the player chooses
 * again. dir is empty when its path was too long.
 */
static void
FS_WrongDataDirText(const char *dir, char *text, size_t len)
{
	static const char again[] = "Choose the folder that baseq2 is in. "
		"Choose a folder that holds only Quake II, because the game can "
		"load any folder in it as a mod, and a mod runs code.";
	char pak[MAX_OSPATH + 32], up[MAX_OSPATH + 4], shown[320];
	const char *end = dir;

	if (!FS_DataDirValid(dir))
	{
		Com_sprintf(text, len, "The path of that folder cannot be used. Move the "
			"folder to another place, or give it a shorter name.\n\n%s", again);
		return;
	}

	/* of a path too long for the window its end, from a whole letter on */
	if (strlen(dir) >= sizeof(shown))
	{
		end += strlen(dir) - sizeof(shown) + 4;

		while ((*end & 0xc0) == 0x80)
		{
			end++;
		}
	}

	Com_sprintf(shown, sizeof(shown), "%s%s", (end == dir) ? "" : "...", end);

	Com_sprintf(pak, sizeof(pak), "%s/pak0.pak", dir);
	Com_sprintf(up, sizeof(up), "%s/..", dir);

	/* or its folder baseq2: the one a step up would be refused next */
	if (FS_Is2023Edition(dir) || (Sys_IsFile(pak) && FS_Is2023Edition(up)))
	{
		Com_sprintf(text, len, "This is the 2023 edition of Quake II, whose levels "
			"this game cannot load:\n%s\n\nChoose the folder of the original "
			"game. In Steam's copy it is the one that the folder rerelease is "
			"in. %s", shown, strstr(again, "Choose a "));
		return;
	}

	Com_sprintf(pak, sizeof(pak), "%s/%s/pak0.pak", dir, BASEDIRNAME);

	if (Sys_IsFile(pak))
	{
		Com_sprintf(text, len, "The file baseq2/pak0.pak in this folder is damaged, "
			"cannot be read, or is not from Quake II:\n%s\n\n%s", shown, again);
		return;
	}

	Com_sprintf(pak, sizeof(pak), "%s/pak0.pak", dir);

	if (Sys_IsFile(pak))
	{
		Com_sprintf(text, len, "This is the folder with pak0.pak itself:\n%s\n\n"
			"It must be named baseq2. Choose the folder that it is in, one "
			"step up. %s", shown, strstr(again, "Choose a "));
		return;
	}

	Com_sprintf(text, len, "The game data is not in this folder:\n%s\n\n"
		"It has no file baseq2/pak0.pak. %s", shown, again);
}

/*
 * Asks for the folder until one with the data is chosen, which is then used
 * and remembered. After a folder that cannot be used the window says what
 * is wrong with it. Else returns why there is none: the player declined, or
 * the window failed.
 */
dataDirAnswer_t
FS_AskGameData(fsAskDataDir_t ask)
{
	char dir[MAX_OSPATH];
	char text[1024];
	dataDirAnswer_t answer;

	/* a folder chosen before that was refused as the 2023 edition: say so */
	if (FS_ReadDataDir(dir, sizeof(dir)) && FS_Is2023Edition(dir))
	{
		FS_WrongDataDirText(dir, text, sizeof(text));
	}
	else
	{
		Sys_MissingDataMessage(NULL, text, sizeof(text));
	}

	Com_Printf("%s\n", text);

	while ((answer = ask(text, dir, sizeof(dir))) == DATADIR_CHOSEN)
	{
		if (FS_UseDataDir(dir))
		{
			Com_Printf("Using the game data in '%s'.\n", dir);

			if (!FS_WriteDataDir(dir))
			{
				Com_Printf("The folder could not be saved for the next start.\n");
			}

			return answer;
		}

		FS_PrintWrongDataDir(dir, "");
		FS_WrongDataDirText(dir, text, sizeof(text));
	}

	return answer;
}

/*
 * All that a start does about missing game data. The caller supplies the
 * two parts that need the system: opened, whether the player opened the app
 * with a double click, and ask, the window. No window opens for any other
 * start. When the window fails, the start goes on without the data.
 */
void
FS_ChooseGameData(qboolean (*opened)(void), fsAskDataDir_t ask)
{
	if (FS_FindGameData() && opened() && FS_AskGameData(ask) == DATADIR_DECLINED)
	{
		/* The player declined. Not Sys_Quit: it writes the console
		   history, which is not read yet, and would empty it. */
		exit(0);
	}
}

/*
 * Ends a start that has no game data and opened no window for it, with an
 * error that says what is missing (FIX543). Called right before the
 * renderer loads, which ends without this very file: whatever has it, a mod
 * or loose files too, starts.
 */
void
FS_RequireGameData(void)
{
	char text[1000]; /* Sys_Error cuts at 1024 */

	if (FS_HasGameData())
	{
		return;
	}

	Q_strlcpy(text, "The files of Quake II are missing or cannot be read.\n"
		"The game needs the file pak0.pak in a folder named baseq2, from your own copy.\n"
		"Name the folder that baseq2 is in, for example: -datadir /path/to/quake2-files\n"
		"The game looked for baseq2 in these folders:", sizeof(text));

	for (fsRawPath_t *raw = fs_rawPath; raw != NULL; raw = raw->next)
	{
		Q_strlcat(text, "\n  ", sizeof(text));

		if (Q_strlcat(text, raw->path, sizeof(text)) >= sizeof(text))
		{
			/* too long: cut before a whole letter */
			char *end = text + sizeof(text) - sizeof("...");

			while ((*end & 0xc0) == 0x80)
			{
				end--;
			}

			strcpy(end, "...");
			break;
		}
	}

	Com_Error(ERR_FATAL, "%s", text);
}

#endif // FS_CHOSEN_DATADIR

// --------

void
FS_InitFilesystem(void)
{
	// Register FS commands.
	Cmd_AddCommand("path", FS_Path_f);
	Cmd_AddCommand("link", FS_Link_f);
	Cmd_AddCommand("dir", FS_Dir_f);

	// Register cvars
	fs_basedir = Cvar_Get("basedir", ".", CVAR_NOSET);
	fs_cddir = Cvar_Get("cddir", "", CVAR_NOSET);
	fs_gamedirvar = Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
	/* the engine's copy of game (FS_BuildGameSpecificSearchPath): without
	   a mod too it is there from the start, so no line can make it one of
	   its own, whose value would count as game's (Cvar_ServerWrote,
	   FIX454). Empty, it is in no info string. */
	Cvar_Get("gamedir", "", CVAR_SERVERINFO | CVAR_NOSET);
	fs_debug = Cvar_Get("fs_debug", "0", 0);

	// Deprecation warning, can be removed at a later time.
	if (strcmp(fs_basedir->string, ".") != 0)
	{
		Com_Printf("+set basedir is deprecated, use -datadir instead\n");
		Q_strlcpy(datadir, fs_basedir->string, sizeof(datadir));
	}

	// Build search path
	FS_BuildRawPath();
	FS_BuildGenericSearchPath();

#if defined(FS_CHOSEN_DATADIR) && !defined(DEDICATED_ONLY)
	FS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir);
#endif

	if (fs_gamedirvar->string[0] != '\0')
	{
		FS_BuildGameSpecificSearchPath(fs_gamedirvar->string);
	}
#ifndef DEDICATED_ONLY
	else
	{
		// no mod, but we still need to get the list of OGG tracks for background music
		OGG_InitTrackList();
	}
#endif

	// Debug output
	Com_Printf("Using '%s' for writing.\n", fs_gamedir);

	fs_started = true;
}


void
FS_ShutdownFilesystem(void)
{
	fs_searchPaths = FS_FreeSearchPaths(fs_searchPaths, NULL);
	fs_rawPath = FS_FreeRawPaths(fs_rawPath, NULL);

	fs_baseSearchPaths = NULL;
	fs_started = false;
}
