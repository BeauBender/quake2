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
 * This file implements all system dependent generic functions.
 *
 * =======================================================================
 */

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/select.h> /* for fd_set */
#ifndef FNDELAY
#define FNDELAY O_NDELAY
#endif

#if defined(__linux__) && defined(__has_include)
#if __has_include(<sys/random.h>)
#include <sys/random.h>
#define HAVE_GETRANDOM 1
#endif
#endif

#ifdef __APPLE__
#include <mach/clock.h>
#include <mach/mach.h>
#include <TargetConditionals.h>
#endif

#include "../../common/header/common.h"
#include "../../common/header/glob.h"

// Pointer to game library
static void *game_library;

// Evil hack to determine if stdin is available
qboolean stdin_active = true;

// Terminal supports colors
static qboolean color_active = false;

// Console logfile
extern FILE	*logfile;

// Config dir name
char cfgdir[MAX_OSPATH] = CFGDIRNAME;
static qboolean user_cfgdir = false;

#if defined(USE_SANITIZER) && defined(__APPLE__)
/*
 * The sanitizers' defaults. To name the frames of a report their runtime
 * starts atos on this process, which waits for ever where Developer mode
 * is off, the default on a Mac. ASAN_OPTIONS=symbolize=1 asks for it
 * (UBSAN_OPTIONS=symbolize=1 in a build with UBSAN=1 alone).
 * The runtime is a library, so it finds them only when they are exported.
 */
__attribute__((visibility("default"))) const char *__asan_default_options(void);
__attribute__((visibility("default"))) const char *__ubsan_default_options(void);

const char *
__asan_default_options(void)
{
	return "symbolize=0";
}

const char *
__ubsan_default_options(void)
{
	return "symbolize=0";
}
#endif

/* ================================================================ */

void setCustomCfgDir(const char* dir)
{
	Q_strlcpy(cfgdir, dir, MAX_OSPATH);
	user_cfgdir = true;
}

void
Sys_Error(const char *error, ...)
{
	va_list argptr;
	char string[1024];

	/* change stdin to blocking */
	if (fcntl(fileno(stdin), F_SETFL, fcntl(0, F_GETFL, 0) & ~FNDELAY))
	{
		Com_Printf("%s: change stdin to blocking %s\n",
			__func__, strerror(errno));
	}


#ifndef DEDICATED_ONLY
	CL_Shutdown();
#endif
	Qcommon_Shutdown();

	va_start(argptr, error);
	vsnprintf(string, 1024, error, argptr);
	va_end(argptr);
	fprintf(stderr, "Error: %s\n", string);

	exit(1);
}

void
Sys_Quit(void)
{
#ifndef DEDICATED_ONLY
	CL_Shutdown();
#endif

	if (logfile)
	{
		fclose(logfile);
		logfile = NULL;
	}

	Qcommon_Shutdown();
	if (fcntl(fileno(stdin), F_SETFL, fcntl(0, F_GETFL, 0) & ~FNDELAY))
	{
		Com_Printf("%s: change stdin to blocking %s\n",
			__func__, strerror(errno));
	}

	printf("------------------------------------\n");

	exit(0);
}

void
Sys_Init(void)
{
	char *envvar;

	envvar = getenv("TERM");
	if (envvar && strstr(envvar, "color"))
	{
		char buf[256];

		color_active = true;

		snprintf(buf, sizeof(buf),
			"\2Terminal supports colors: TERM='%s'\n", envvar);

		Sys_ConsoleOutput(buf);
		return;
	}

	envvar = getenv("COLORTERM");
	if (envvar && strlen(envvar))
	{
		char buf[256];
		color_active = true;

		snprintf(buf, sizeof(buf),
			"\2Terminal supports colors: COLORTERM='%s'\n", envvar);

		Sys_ConsoleOutput(buf);
		return;
	}

	Sys_ConsoleOutput("Terminal has no colors support.\n");

}

/* ================================================================ */

char *
Sys_ConsoleInput(void)
{
	static char text[256];
	int len;
	fd_set fdset;
	struct timeval timeout;

	if (!dedicated || !dedicated->value)
	{
		return NULL;
	}

	if (!stdin_active)
	{
		return NULL;
	}

	FD_ZERO(&fdset);
	FD_SET(0, &fdset); /* stdin */
	timeout.tv_sec = 0;
	timeout.tv_usec = 0;

	if ((select(1, &fdset, NULL, NULL, &timeout) == -1) || !FD_ISSET(0, &fdset))
	{
		return NULL;
	}

	len = read(0, text, sizeof(text));

	if (len == 0)   /* eof! */
	{
		stdin_active = false;
		return NULL;
	}

	if (len < 1)
	{
		return NULL;
	}

	text[len - 1] = 0; /* rip off the /n and terminate */

	return text;
}

void
Sys_ConsoleOutput(char *string)
{
	if ((string[0] == 0x01) || (string[0] == 0x02))
	{
		if (color_active)
		{
			if (string[0] == 0x01)
			{
				/* red */
				fputs("\033[31;1m", stdout);
			}
			else
			{
				/* green */
				fputs("\033[32;1m", stdout);
			}

			fputs(string + 1, stdout);

			/* reset to default terminal settings */
			fputs("\033[0m", stdout);
			return;
		}
	}

	fputs(string, stdout);
}

/* ================================================================ */

/*
 * Last resort entropy: time, pid and a stack address
 * mixed through a small LCG. Not secure, but different
 * for every process start.
 */
#if !(defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__))
static void
Sys_RandomFallback(void *buf, size_t len)
{
	static uint64_t fallback_state;
	static uint64_t counter;
	static qboolean warned;
	unsigned char *out = buf;
	size_t i;

	if (!fallback_state)
	{
		int stackvar = 0;

		fallback_state = (uint64_t)time(NULL) ^ ((uint64_t)(uint64_t)getpid() << 32)
				^ ((uint64_t)clock() << 16) ^ (uint64_t)(uintptr_t)&stackvar;
		fallback_state |= 1;
	}

	counter++;

	if (!warned)
	{
		warned = true;
		Com_Printf("WARNING: No OS random source, falling back to weak seed.\n");
	}

	fallback_state ^= counter * 0x9E3779B97F4A7C15ULL;
	fallback_state ^= (uint64_t)Sys_Microseconds();

	for (i = 0; i < len; i++)
	{
		fallback_state = fallback_state * 6364136223846793005ULL + 1442695040888963407ULL;
		out[i] = (unsigned char)(fallback_state >> 56);
	}
}
#endif

/*
 * Fills buf with len bytes from the OS random source.
 */
void
Sys_GetRandomBytes(void *buf, size_t len)
{
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
	arc4random_buf(buf, len);
#else
	unsigned char *out = buf;
	size_t done = 0;
	FILE *f;

#ifdef HAVE_GETRANDOM
	while (done < len)
	{
		ssize_t r = getrandom(out + done, len - done, 0);

		if (r < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}

			break;
		}

		done += (size_t)r;
	}

	if (done == len)
	{
		return;
	}
#endif

	f = fopen("/dev/urandom", "rb");

	if (f != NULL)
	{
		done += fread(out + done, 1, len - done, f);
		fclose(f);
	}

	if (done != len)
	{
		Sys_RandomFallback(out + done, len - done);
	}
#endif
}

long long
Sys_Microseconds(void)
{
#ifdef __APPLE__
	// OSX didn't have clock_gettime() until recently, so use Mach's clock_get_time()
	// instead. fortunately its mach_timespec_t seems identical to POSIX struct timespec
	// so lots of code can be shared
	clock_serv_t cclock;
	mach_timespec_t now;
	static mach_timespec_t first;

	host_get_clock_service(mach_host_self(), SYSTEM_CLOCK, &cclock);
	clock_get_time(cclock, &now);
	mach_port_deallocate(mach_task_self(), cclock);

#else // not __APPLE__ - other Unix-likes will hopefully support clock_gettime()

	struct timespec now;
	static struct timespec first;
#ifdef _POSIX_MONOTONIC_CLOCK
	clock_gettime(CLOCK_MONOTONIC, &now);
#else
	clock_gettime(CLOCK_REALTIME, &now);
#endif

#endif // not __APPLE__

	if(first.tv_sec == 0)
	{
		long long nsec = now.tv_nsec;
		long long sec = now.tv_sec;
		// set back first by 1ms so neither this function nor Sys_Milliseconds()
		// (which calls this) will ever return 0
		nsec -= 1000000;
		if(nsec < 0)
		{
			nsec += 1000000000ll; // 1s in ns => definitely positive now
			--sec;
		}

		first.tv_sec = sec;
		first.tv_nsec = nsec;
	}

	long long sec = now.tv_sec - first.tv_sec;
	long long nsec = now.tv_nsec - first.tv_nsec;

	if(nsec < 0)
	{
		nsec += 1000000000ll; // 1s in ns
		--sec;
	}

	return sec*1000000ll + nsec/1000ll;
}

int
Sys_Milliseconds(void)
{
	return (int)(Sys_Microseconds()/1000ll);
}

void
Sys_Nanosleep(int nanosec)
{
	struct timespec t = {0, nanosec};
	nanosleep(&t, NULL);
}

/* ================================================================ */

/* The musthave and canhave arguments are unused in YQ2. We
   can't remove them since Sys_FindFirst() and Sys_FindNext()
   are defined in shared.h and may be used in custom game DLLs. */

static char findbase[MAX_OSPATH];
static char findpath[MAX_OSPATH];
static char findpattern[MAX_OSPATH];
static DIR *fdir;

char *
Sys_FindFirst(const char *path, unsigned musthave, unsigned canhave)
{
	struct dirent *d;
	char *p;

	if (fdir)
	{
		Sys_Error("Sys_BeginFind without close");
	}

	Q_strlcpy(findbase, path, sizeof(findbase));

	if ((p = strrchr(findbase, '/')) != NULL)
	{
		*p = 0;
		Q_strlcpy(findpattern, p + 1, sizeof(findpattern));
	}
	else
	{
		strcpy(findpattern, "*");
	}

	if (strcmp(findpattern, "*.*") == 0)
	{
		strcpy(findpattern, "*");
	}

	if ((fdir = opendir(findbase)) == NULL)
	{
		return NULL;
	}

	errno = 0; /* and it stays so if no name matches */

	while ((d = readdir(fdir)) != NULL)
	{
		if (!*findpattern || glob_match(findpattern, d->d_name))
		{
			if ((strcmp(d->d_name, ".") != 0) && (strcmp(d->d_name, "..") != 0))
			{
				Com_sprintf(findpath, sizeof(findpath), "%s/%s", findbase,
					d->d_name);
				return findpath;
			}
		}
	}

	return NULL;
}

char *
Sys_FindNext(unsigned musthave, unsigned canhave)
{
	struct dirent *d;

	if (fdir == NULL)
	{
		return NULL;
	}

	while ((d = readdir(fdir)) != NULL)
	{
		if (!*findpattern || glob_match(findpattern, d->d_name))
		{
			if ((strcmp(d->d_name, ".") != 0) && (strcmp(d->d_name, "..") != 0))
			{
				Com_sprintf(findpath, sizeof(findpath), "%s/%s", findbase, d->d_name);
				return findpath;
			}
		}
	}

	return NULL;
}

void
Sys_FindClose(void)
{
	if (fdir != NULL)
	{
		closedir(fdir);
	}

	fdir = NULL;
}

/* ================================================================ */

void
Sys_UnloadGame(void)
{
#ifndef STATIC_MODULES
	if (game_library)
	{
		dlclose(game_library);
	}
#endif

	game_library = NULL;
}

#ifdef STATIC_MODULES
/*
 * Static build (Makefile STATIC_MODULES=1): the game module is linked
 * into the executable and GetGameAPI is resolved at link time. No
 * library is searched for or opened, in any game directory. The game
 * cvar still selects data directories; a game library of a mod is
 * not loaded in this build.
 */
void *GetGameAPI(const void *import);

void *
Sys_GetGameAPI(void *parms)
{
	Com_Printf("Game module: linked into the executable\n");

	return GetGameAPI(parms);
}
#else
void *
Sys_GetGameAPI(void *parms)
{
	typedef void *(*fnAPI)(const void *);
	fnAPI GetGameAPI;

	char name[MAX_OSPATH];
	const char *path, *str_p;
	const char *gamename = GAMELIBNAME;

	if (game_library)
	{
		Com_Error(ERR_FATAL, "%s without Sys_UnloadingGame", __func__);
		return NULL;
	}

	Com_Printf("Loading library: %s\n", gamename);

	/* now run through the search paths */
	path = NULL;

	while (1)
	{
		struct stat st;
		FILE *fp;

		path = FS_NextPath(path);

		if (!path)
		{
			return NULL;     /* couldn't find one anywhere */
		}

		/* FS_NextPath starts with the write directory, which is in
		   the search path as well: look into it once */
		if ((path != FS_Gamedir()) && !strcmp(path, FS_Gamedir()))
		{
			continue;
		}

		snprintf(name, MAX_OSPATH, "%s/%s", path, gamename);

		/* only a regular file, or a link to one, can be the library:
		   fopen() takes a directory and waits on a fifo (FIX264) */
		if ((stat(name, &st) == 0) && !S_ISREG(st.st_mode))
		{
			Com_Printf("Skipping %s: not a regular file\n", name);
			continue;
		}

		/* skip it if it just doesn't exist */
		fp = fopen(name, "rb");

		if (fp == NULL)
		{
			continue;
		}

		fclose(fp);

#ifdef USE_SANITIZER
		game_library = dlopen(name, RTLD_NOW | RTLD_NODELETE);
#else
		game_library = dlopen(name, RTLD_NOW);
#endif

		if (game_library)
		{
			Com_MDPrintf("Loading library: %s\n", name);
			break;
		}
		else
		{
			Com_Printf("Loading library: %s\n: ", name);

			path = (char *)dlerror();
			str_p = strchr(path, ':');   /* skip the path (already shown) */

			if (str_p == NULL)
			{
				str_p = path;
			}
			else
			{
				str_p++;
			}

			Com_Printf("%s\n", str_p);

			return NULL;
		}
	}

	GetGameAPI = (fnAPI)dlsym(game_library, "GetGameAPI");

	if (!GetGameAPI)
	{
		Sys_UnloadGame();
		return NULL;
	}

	return GetGameAPI(parms);
}
#endif

/* ================================================================ */

void
Sys_Mkdir(const char *path)
{
	if (!Sys_IsDir(path))
	{
		if (mkdir(path, 0755) != 0)
		{
			Com_Error(ERR_FATAL, "Couldn't create dir %s\n", path);
		}
	}
}

qboolean
Sys_IsDir(const char *path)
{
	struct stat sb;

	if (stat(path, &sb) != -1)
	{
		if (S_ISDIR(sb.st_mode))
		{
			return true;
		}
	}

	return false;
}

qboolean
Sys_IsFile(const char *path)
{
	struct stat sb;

	if (stat(path, &sb) != -1)
	{
		if (S_ISREG(sb.st_mode))
		{
			return true;
		}
	}

	return false;
}

/*
 * Composes the home directory of a sandboxed app: <home>/Documents/. On
 * iOS that is the only folder the Files app shows and the user can put
 * files into. It takes no platform condition, so the unit tests run it
 * on macOS. Returns false, with out empty, for a NULL or empty home or
 * a result that does not fit.
 */
qboolean
Sys_SandboxHomeDir(const char *home, char *out, size_t len)
{
	int n;

	if (out == NULL || len == 0)
	{
		return false;
	}

	out[0] = '\0';

	if (home == NULL || home[0] == '\0')
	{
		return false;
	}

	n = snprintf(out, len, "%s/Documents/", home);

	if (n < 0 || (size_t)n >= len)
	{
		out[0] = '\0';
		return false;
	}

	return true;
}

/*
 * True when the home directory is the app's Documents folder. Fixed at
 * compile time for iOS, tvOS and visionOS; a variable only so that the
 * unit tests can switch it.
 */
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
qboolean sys_sandbox_home = true;
#else
qboolean sys_sandbox_home = false;
#endif

/*
 * Looks in dir for a pak whose name differs from a numbered pak
 * ("pak0.pak") only in case, like "PAK0.PAK". The engine opens numbered
 * paks as pak%d.pak and a device volume is case sensitive. Copies the
 * first such name into out and returns true; a correct name does not
 * count.
 */
qboolean
Sys_PakCaseMismatch(const char *dir, char *out, size_t len)
{
	struct dirent *file;
	DIR *directory;
	qboolean found = false;

	if (dir == NULL || out == NULL || len == 0)
	{
		return false;
	}

	out[0] = '\0';
	directory = opendir(dir);

	if (directory == NULL)
	{
		return false;
	}

	while ((file = readdir(directory)) != NULL)
	{
		const char *n = file->d_name;
		size_t l = strlen(n);
		size_t i;

		/* "pak" + one or two digits + ".pak" */
		if (l < 8 || l > 9 || Q_strncasecmp(n, "pak", 3) != 0 ||
			Q_strcasecmp(n + l - 4, ".pak") != 0)
		{
			continue;
		}

		for (i = 3; i < l - 4; i++)
		{
			if (n[i] < '0' || n[i] > '9')
			{
				break;
			}
		}

		if (i != l - 4)
		{
			continue;
		}

		/* The digits are as they are; only "pak" and ".pak" may differ. */
		if (strncmp(n, "pak", 3) != 0 || strcmp(n + l - 4, ".pak") != 0)
		{
			Q_strlcpy(out, n, len);
			found = true;
			break;
		}
	}

	closedir(directory);
	return found;
}

/*
 * Builds the text shown when the game data is missing: where to put it
 * and which file. dir is the data directory, the baseq2 folder of the
 * home directory. When it holds a pak named in the wrong case the text
 * says to rename it.
 */
void
Sys_MissingDataMessage(const char *dir, char *out, size_t len)
{
	char wrong[MAX_OSPATH];

#if defined(__APPLE__) && defined(TARGET_OS_VISION) && TARGET_OS_VISION
	/* The Files app of visionOS names the place after the device. */
	Com_sprintf(out, len,
		"Quake II needs its game data. Copy pak0.pak from the baseq2 "
		"folder of Quake II into Files > On My Apple Vision Pro > "
		"Quake II > baseq2, then start the game again.");
#elif defined(__APPLE__) && defined(TARGET_OS_TV) && TARGET_OS_TV
	/* An Apple TV has no Files app (docs/runbook/TASK23.md, game data on tvOS). */
	Com_sprintf(out, len,
		"Quake II needs its game data, and an Apple TV has no Files app. "
		"The way to put the game data on an Apple TV is not settled "
		"yet. On the tvOS simulator, copy pak0.pak from the baseq2 "
		"folder of Quake II into the Documents/baseq2 folder of this "
		"app with simctl, then start the game again.");
#else
	if (sys_sandbox_home)
	{
		Com_sprintf(out, len,
			"Quake II needs its game data. Copy pak0.pak from the baseq2 "
			"folder of Quake II into Files > On My iPhone (or iPad) > "
			"Quake II > baseq2, then start the game again.");
	}
	else
	{
		/* macOS, where the player chooses a folder (VID_AskDataDir). */
		Com_sprintf(out, len,
			DISPLAYNAME " needs the game data of Quake II, from your own "
			"copy: the file pak0.pak in a folder named baseq2.\n\n"
			"Choose the folder that baseq2 is in. Choose a folder that holds only Quake II, because the game "
			"can load any folder in it as a mod, and a mod runs code.");
	}
#endif

	if (Sys_PakCaseMismatch(dir, wrong, sizeof(wrong)))
	{
		Q_strlcat(out, va(" The file %s must be renamed with lower case "
			"letters, for example pak0.pak.", wrong), len);
	}
}

/* Sys_GetHomeDir builds the directory once; the environment is read
   at that first call only. */
static char home_dir_cache[MAX_OSPATH];

#ifdef YQ2_UNIT_TESTS
/*
 * Clears the cache so the next Sys_GetHomeDir builds the directory
 * again. Only tests/unit calls this: the engine never does, so it is
 * built only into the unit-test objects (the Makefile's TEST_CFLAGS
 * define YQ2_UNIT_TESTS), never into a shipped quake2 or q2ded.
 */
void
Sys_ForgetHomeDir(void)
{
	home_dir_cache[0] = '\0';
}
#endif

char *
Sys_GetHomeDir()
{
	char *dir = home_dir_cache;

	if (!dir[0])
	{
		const char* home = getenv("HOME");

		if (!home) {
			// uh-oh
			return NULL;
		}

		if (sys_sandbox_home)
		{
			// the app's Documents; -cfgdir does nothing here
			if (!Sys_SandboxHomeDir(home, dir, sizeof(home_dir_cache)))
			{
				return NULL;
			}

			Sys_Mkdir(dir);
			return dir;
		}

#ifdef __HAIKU__
		Com_sprintf(dir, MAX_OSPATH, "%s/config/settings/%s/", home, cfgdir);
#else
		if (user_cfgdir) {
			// custom cfgdir was set by the user: ~/{cfgdir}
			Com_sprintf(dir, MAX_OSPATH, "%s/%s/", home, cfgdir);
			Sys_Mkdir(dir);
			return dir;
		}

#ifdef __APPLE__
		/* The place macOS has for it. A new home directory may lack the
		   two above it. Sys_Mkdir below makes the last directory only,
		   and says so when one above it is missing. */
		Com_sprintf(dir, MAX_OSPATH, "%s/Library", home);
		(void)mkdir(dir, 0700);
		Com_sprintf(dir, MAX_OSPATH, "%s/Library/Application Support", home);
		(void)mkdir(dir, 0700);
		Com_sprintf(dir, MAX_OSPATH, "%s/Library/Application Support/%s/", home, cfgdir);
#elif defined(USE_XDG)
		// XDG dir: XDG_DATA_HOME/{cfgdir}
		const char* datahome = getenv("XDG_DATA_HOME");
		if (datahome) {
			Com_sprintf(dir, MAX_OSPATH, "%s/%s/", datahome, cfgdir);
		} else {
			Com_sprintf(dir, MAX_OSPATH, "%s/.local/share/%s/", home, cfgdir);
		}
#else
		// hidden dir: ~/.{cfgdir}
		Com_sprintf(dir, MAX_OSPATH, "%s/.%s/", home, cfgdir);
#endif
#endif

	}

	Sys_Mkdir(dir);
	return dir;
}

void
Sys_Remove(const char *path)
{
	if (remove(path) == -1 && errno != ENOENT)
	{
		const int err = errno;

		Com_Printf("%s: remove %s: %s\n",
			__func__, path, strerror(err));
		errno = err; /* for the caller */
	}
}

int
Sys_Rename(const char *from, const char *to)
{
	return rename(from, to);
}

/*
 * Takes a directory for this program, until Sys_UnlockDir or the end of the
 * program. False if another one has it, which has to be unlocked too. Where
 * the volume knows no locks, or no directory is there, every program gets it.
 */
qboolean
Sys_LockDir(const char *path, int *lock)
{
	*lock = open(path, O_RDONLY | O_CLOEXEC | O_DIRECTORY);

	return (*lock < 0) || !flock(*lock, LOCK_EX | LOCK_NB) || (errno != EWOULDBLOCK);
}

void
Sys_UnlockDir(int lock)
{
	if (lock >= 0)
	{
		close(lock);
	}
}

/*
 * What the system calls an open file, by any of its names: no other file is
 * called so while this one is there. False if the system does not say.
 */
qboolean
Sys_FileId(FILE *f, unsigned long long id[2])
{
	struct stat st;

	if (fstat(fileno(f), &st))
	{
		return false;
	}

	id[0] = st.st_dev;
	id[1] = st.st_ino;

	return true;
}

void
Sys_RemoveDir(const char *path)
{
	char filepath[MAX_OSPATH];
	struct dirent *file;
	DIR *directory;

	if (Sys_IsDir(path))
	{
		directory = opendir(path);
		if (directory)
		{
			while ((file = readdir(directory)) != NULL)
			{
				if (!strcmp(file->d_name, ".") || !strcmp(file->d_name, ".."))
				{
					continue;
				}

				snprintf(filepath, MAX_OSPATH, "%s/%s", path, file->d_name);
				Sys_Remove(filepath);
			}

			closedir(directory);
			Sys_Remove(path);
		}
	}
}

qboolean
Sys_Realpath(const char *in, char *out, size_t size)
{
	char *converted = realpath(in, NULL);

	if (converted == NULL)
	{
		Com_Printf("Couldn't get realpath for %s\n", in);
		return false;
	}

	Q_strlcpy(out, converted, size);
	free(converted);

	return true;
}

/* ================================================================ */

void *
Sys_GetProcAddress(void *handle, const char *sym)
{
	if (handle == NULL)
	{
#ifdef RTLD_DEFAULT
		return dlsym(RTLD_DEFAULT, sym);
#else
		/* POSIX suggests that this is a portable equivalent */
		static void *global_namespace = NULL;

		if (global_namespace == NULL)
			global_namespace = dlopen(NULL, RTLD_GLOBAL|RTLD_LAZY);

		return dlsym(global_namespace, sym);
#endif
	}
	return dlsym(handle, sym);
}

#ifndef STATIC_MODULES
void
Sys_FreeLibrary(void *handle)
{
	if (handle && dlclose(handle))
	{
		Com_Error(ERR_FATAL, "dlclose failed on %p: %s", handle, dlerror());
	}
}

void *
Sys_LoadLibrary(const char *path, const char *sym, void **handle)
{
	void *module, *entry;

	*handle = NULL;

#ifdef USE_SANITIZER
	module = dlopen(path, RTLD_LAZY | RTLD_NODELETE);
#else
	module = dlopen(path, RTLD_LAZY);
#endif

	if (!module)
	{
		Com_Printf("%s failed: %s\n", __func__, dlerror());
		return NULL;
	}

	if (sym)
	{
		entry = dlsym(module, sym);

		if (!entry)
		{
			Com_Printf("%s failed: %s\n", __func__, dlerror());
			dlclose(module);
			return NULL;
		}
	}
	else
	{
		entry = NULL;
	}

	Com_DPrintf("%s succeeded: %s\n", __func__, path);

	*handle = module;

	return entry;
}
#endif /* !STATIC_MODULES: no module is ever opened */

/* ================================================================ */

void
Sys_GetWorkDir(char *buffer, size_t len)
{
	if (getcwd(buffer, len) != 0)
	{
		return;
	}

	buffer[0] = '\0';
}

qboolean
Sys_SetWorkDir(char *path)
{
	if (chdir(path) == 0)
	{
		return true;
	}

	return false;
}
