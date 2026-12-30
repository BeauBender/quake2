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
 * FIX554: a save is made whole or not at all. `save`, the save at the start
 * of a level and `load`, while the making of a file, its first or its last
 * write fails, for each kind of file in each place, while a file cannot be
 * moved, while the program is ended in front of any step that changes the
 * disk, and while another program saves in the same folder. The commands and the
 * files are the engine's own. The game module here writes files of one byte
 * repeated, the mark, by which a file, its save and a cut one are known;
 * the stock module is in test_savegame.c. No volume is filled: the suite's
 * own fopen, rename, remove, mkdir, nanosleep and flock stand in front of the
 * system's.
 *
 * =======================================================================
 */

#ifdef __APPLE__ /* funopen, and the fopen and rename of test_config_kept.c */

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"

extern FILE *(*t_fopen_hook)(FILE *(*real)(const char *, const char *), const char *path, const char *mode);
extern int (*t_rename_hook)(int (*real)(const char *, const char *), const char *from, const char *to);
extern qboolean (*t_mkdir_hook)(const char *path);
extern char t273_lib[MAX_OSPATH]; /* test_sv_levelname.c, as the next three */
extern game_export_t *t273_ge;
int t272_build_map(byte *buf, const char *ents, int axis);
void t272_client_buffer(void);

#define SW_SAV 5000
#define SW_GAME 3000

static int sw_mark;                /* of what is written now */
static int sw_game_read, sw_level_read; /* the marks that the last load and the last return to a level read */
static qboolean sw_other;          /* a module that ends the game when it cannot write */
static const char *sw_bad;         /* or that finds a file damaged, this one, or NULL */
static char sw_said[1 << 16];      /* by the last line */

/* ---- the disk ---- */

static qboolean sw_armed;          /* what is below is in force */
static const char *sw_slot, *sw_file; /* the file that fails, or NULL */
static int sw_at;                  /* 0: to be made, 1: at its first write, 2: at its last one, 3: as it is read */
static long sw_full;               /* its size */
static qboolean sw_hit;            /* it did */
static int sw_steps, sw_left;      /* the steps so far, and until the program ends (0: it does not) */
static jmp_buf sw_end;

static void
sw_step(void)
{
	if (sw_armed)
	{
		sw_steps++;

		if (sw_left && !--sw_left)
		{
			sw_armed = false;
			longjmp(sw_end, 1);
		}
	}
}

/* A step of a kind of sw_kinds fails, the one with the number sw_deny (0: none),
   and with sw_denies all behind it. 1: a rename, 2: a remove, 4: a new folder,
   8: a folder is not opened to be listed, 16: its listing ends too early. */
static int sw_kinds, sw_moves, sw_deny;
static qboolean sw_denies;
static int sw_denial, sw_denials;  /* the kind of that one, and of all that failed */

/* a moment of a save in sw_slot at which another program saves too, or 0 */
static int sw_moment;
static int sw_kept_out;            /* what the other program found, see sw_meets */
static void sw_meets(int moment, const char *path);

static const char *sw_stop;        /* another program stands still as it reads ("r") or moves ("m") this, or NULL */
static void sw_stands(char how, const char *path);

static int sw_gone;                /* a file is taken out of save/current while it is copied: 1 game.ssv, 2 a level */
static void sw_goes(const char *file);

/* the step with something that is there fails */
static qboolean
sw_denied(int kind, const char *path)
{
	struct stat st;

	if (!sw_deny || !(sw_kinds & kind) || lstat(path, &st))
	{
		return false;
	}

	sw_moves++;

	if ((sw_moves < sw_deny) || ((sw_moves > sw_deny) && !sw_denies))
	{
		return false;
	}

	sw_denial = (sw_moves == sw_deny) ? kind : sw_denial;
	sw_denials |= kind;
	errno = ENOSPC;
	return true;
}

typedef struct { FILE *f; long left; qboolean limited; } sw_open_t;

static int
sw_write(void *cookie, const char *buf, int n)
{
	sw_open_t *o = cookie;
	const int fits = (o->limited && (n > o->left)) ? (int)o->left : n;

	/* one write is two here, with the end of the program between them */
	sw_step();
	fwrite(buf, 1, fits / 2, o->f);
	fflush(o->f);
	sw_step();
	fwrite(buf + fits / 2, 1, fits - fits / 2, o->f);
	fflush(o->f);
	o->left -= fits;

	if (fits < n)
	{
		sw_hit = true;
		errno = ENOSPC;
		return -1;
	}

	return n;
}

static int
sw_read(void *cookie, char *buf, int n)
{
	sw_hit = true;
	errno = EIO;
	return -1;
}

static int
sw_close(void *cookie)
{
	sw_open_t *o = cookie;
	const int r = fclose(o->f);

	free(o);
	return r;
}

static FILE *
sw_open(FILE *(*real)(const char *, const char *), const char *path, const char *mode)
{
	const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
	const qboolean writes = mode[0] == 'w';
	qboolean fails;
	sw_open_t *o;

	if (writes && strstr(path, "/.saving/"))
	{
		sw_meets(1, path);
	}

	sw_stands(mode[0], path);

	if (sw_gone && !writes && strstr(path, "/save/current/"))
	{
		sw_goes(base);
	}

	/* the module writes by a bare name */
	if (!sw_armed || ((base != path) && !strstr(path, "/save/")))
	{
		return real(path, mode);
	}

	fails = sw_file && !strcmp(base, sw_file) && (writes == (sw_at != 3)) &&
		((base == path) ? !strcmp(sw_slot, "current") : (strstr(path, va("/save/%s/", sw_slot)) != NULL));

	if (writes)
	{
		sw_step();
	}

	if (fails && !sw_at)
	{
		sw_hit = true;
		errno = ENOSPC;
		return NULL;
	}

	if (!writes && !fails)
	{
		return real(path, mode);
	}

	o = calloc(1, sizeof(*o));
	T_REQUIRE(o != NULL);
	o->f = real(path, mode);
	o->limited = fails;
	o->left = (sw_at == 1) ? 0 : sw_full - 1;
	T_REQUIRE(o->f != NULL);
	return funopen(o, writes ? NULL : sw_read, writes ? sw_write : NULL, NULL, sw_close);
}

static int
sw_rename(int (*real)(const char *, const char *), const char *from, const char *to)
{
	sw_step();
	sw_stands('m', to);
	sw_meets(strstr(from, "/.saved/") ? 5 : strstr(to, "/.saved") ? 4 : strstr(to, "/.before/") ? 3 : 0, to);
	return sw_denied(1, from) ? -1 : real(from, to);
}

/* this one and the next for the whole suite; unarmed they only pass on */
__attribute__((visibility("default"))) int
remove(const char *path)
{
	static int (*real)(const char *);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, "remove");
	}

	sw_step();
	return sw_denied(2, path) ? -1 : real(path);
}

/* A volume that knows no locks says so to each program that asks. */
static qboolean sw_lockless;
static int sw_asked;               /* so often */

__attribute__((visibility("default"))) int
flock(int fd, int operation)
{
	static int (*real)(int, int);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, "flock");
	}

	if (sw_lockless)
	{
		sw_asked++;
		errno = ENOTSUP;
		return -1;
	}

	return real(fd, operation);
}

/* A test with many steps has three children, each with a time limit of its
   own, and each takes a third of them. */
static int sw_part;

/* the names that opendir and readdir have for this layout of dirent */
#ifdef __x86_64__
#define SW_DIRENT(NAME) NAME "$INODE64"
#else
#define SW_DIRENT(NAME) NAME
#endif

static DIR *sw_cut;                /* the listing that ends too early, behind "." and ".." and a name */
static int sw_cut_left;

__attribute__((visibility("default"))) DIR *
opendir(const char *path)
{
	static DIR *(*real)(const char *);
	DIR *d;

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, SW_DIRENT("opendir"));
	}

	if (strstr(path, "/save/") && sw_denied(8, path))
	{
		return NULL;
	}

	d = real(path);
	sw_cut = (strstr(path, "/save/") && sw_denied(16, path)) ? d : NULL;
	sw_cut_left = 3;

	return d;
}

__attribute__((visibility("default"))) struct dirent *
readdir(DIR *d)
{
	static struct dirent *(*real)(DIR *);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, SW_DIRENT("readdir"));
	}

	if (d && (d == sw_cut) && !sw_cut_left--)
	{
		sw_cut = NULL;
		errno = EIO;
		return NULL;
	}

	return real(d);
}

/* The waits for another program take no time here (1), or it goes on at the
   first of them (2). */
static int sw_waits;
static long sw_waited;             /* in nanoseconds, asked for */
static void sw_goes_on(void);

__attribute__((visibility("default"))) int
nanosleep(const struct timespec *t, struct timespec *left)
{
	static int (*real)(const struct timespec *, struct timespec *);

	if (!real)
	{
		*(void **)&real = dlsym(RTLD_NEXT, "nanosleep");
	}

	if (sw_waits)
	{
		sw_waited += t->tv_sec * 1000000000L + t->tv_nsec;
	}

	if (sw_waits == 1)
	{
		return 0;
	}

	if (sw_waits == 2)
	{
		sw_goes_on();
	}

	return real(t, left);
}

static char *sw_path(const char *slot, const char *file);

static qboolean
sw_mkdir(const char *path)
{
	struct stat st;

	sw_step();

	/* the next folder after the last of the new files */
	if (sw_moment && !access(sw_path(sw_slot, ".saving/server.ssv"), F_OK))
	{
		sw_meets(2, sw_path(sw_slot, ""));
	}

	/* one that is there does not have to be made */
	return !lstat(path, &st) || !sw_denied(4, "/");
}

/* in one of four buffers */
static char *
sw_path(const char *slot, const char *file)
{
	static char path[4][MAX_OSPATH];
	static int n;

	n = (n + 1) % 4;
	Com_sprintf(path[n], sizeof(path[n]), "%s/save/%s/%s", FS_Gamedir(), slot, file);
	return path[n];
}

static int
sw_cmp(const void *a, const void *b)
{
	return strcmp(a, b);
}

/* What is in a slot: each file with its mark and size, and each directory. A
   file of this module's that is not one byte repeated has the mark '?'. */
static const char *
sw_state(const char *slot)
{
	static char text[4][2048];
	static int n;
	char names[32][64];
	int count = 0;
	struct dirent *e;
	DIR *d = opendir(sw_path(slot, ""));

	n = (n + 1) % 4;
	text[n][0] = '\0';

	while (d && (count < 32) && ((e = readdir(d)) != NULL))
	{
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
		{
			Q_strlcpy(names[count++], e->d_name, sizeof(names[0]));
		}
	}

	if (d)
	{
		closedir(d);
	}

	qsort(names, count, sizeof(names[0]), sw_cmp);

	for (int i = 0; i < count; i++)
	{
		static char data[1 << 18];
		const char *path = sw_path(slot, names[i]);
		const char *ext = strrchr(names[i], '.');
		char mark = '-';
		struct stat st;
		int size;
		FILE *f;

		if (!stat(path, &st) && S_ISDIR(st.st_mode))
		{
			Q_strlcat(text[n], va("%s/ ", names[i]), sizeof(text[0]));
			continue;
		}

		f = fopen(path, "rb");
		size = f ? (int)fread(data, 1, sizeof(data) - 1, f) : -1;
		data[size > 0 ? size : 0] = '\0';

		if (f)
		{
			fclose(f);
		}

		if (!strcmp(names[i], "server.ssv") || (ext && !strcmp(ext, ".sv2")))
		{
			const char *at = strstr(data, "mark ");

			mark = at ? at[5] : '?';
		}
		else if (size > 0)
		{
			mark = data[0];

			for (int k = 1; k < size; k++)
			{
				mark = (data[k] == data[0]) ? mark : '?';
			}
		}

		Q_strlcat(text[n], va("%s=%c:%d ", names[i], mark, size), sizeof(text[0]));
	}

	return text[n];
}

/* the same with what is in its three directories */
static const char *
sw_deep(const char *slot)
{
	static const char *const dirs[] = {"", "/.saving", "/.saved", "/.before"};
	static char text[4][8192];
	static int n;

	n = (n + 1) % 4;
	text[n][0] = '\0';

	for (size_t i = 0; i < ARRLEN(dirs); i++)
	{
		char dir[64];

		snprintf(dir, sizeof(dir), "%s%s", slot, dirs[i]);
		Q_strlcat(text[n], va("%s: ", dirs[i]), sizeof(text[0]));
		Q_strlcat(text[n], sw_state(dir), sizeof(text[0]));
	}

	return text[n];
}

/* The mark of the save that a menu shows for a slot, 0 for no whole one. The
   menu changes nothing. */
static int
sw_shown(const char *slot)
{
	char comment[SAVE_COMMENT_CHARS], before[8192];
	const char *mark;
	savestate_t state;

	Q_strlcpy(before, sw_deep(slot), sizeof(before));
	state = SV_SaveSlotState(slot, comment);
	T_EQ_STR(sw_deep(slot), before);
	mark = strstr(comment, "mark ");
	return ((state == SAVE_GOOD) && mark) ? mark[5] - '0' : 0;
}

/* ---- the game ---- */

static void sw_void(void) { }
static void sw_client(edict_t *ent) { }

static void
sw_name(void)
{
	Com_sprintf(sv.configstrings[CS_NAME], sizeof(sv.configstrings[0]), "mark %d", sw_mark);
}

static qboolean sw_two;            /* another program has the saves now */

/* if not, they are free for one */
static void
sw_free(void)
{
	const int lock = open(va("%s/save", FS_Gamedir()), O_RDONLY | O_DIRECTORY);

	T_CHECK(sw_two || sw_lockless || (lock < 0) || !flock(lock, LOCK_EX | LOCK_NB));
	close(lock);
}

static void
sw_spawn(const char *mapname, char *entities, const char *spawnpoint)
{
	sw_free(); /* a level that starts keeps nobody waiting */
	sw_name();
}

static void
sw_put(const char *filename, int size)
{
	FILE *f = fopen(filename, "wb");
	qboolean ok = f != NULL;

	for (int i = 0; ok && (i < size); i++)
	{
		ok = fputc('0' + sw_mark, f) != EOF;
	}

	ok = (!f || !fclose(f)) && ok;

	if (!ok && sw_other)
	{
		/* gi.error of a module of others */
		Com_Error(ERR_DROP, "Game Error: Error writing 4 bytes to save file");
	}
	else if (!ok)
	{
		remove(filename);
	}
}

static void sw_write_game(const char *filename, qboolean autosave) { sw_put(filename, SW_GAME); }
static void sw_write_level(const char *filename) { sw_put(filename, SW_SAV); }

static int
sw_get(const char *filename)
{
	FILE *f = fopen(filename, "rb");
	const int mark = f ? fgetc(f) - '0' : -1;

	if (f)
	{
		fclose(f);
	}
	else if (sw_other)
	{
		Com_Error(ERR_DROP, "Game Error: Couldn't open %s", filename);
	}

	if (sw_bad && !strcmp(filename, sw_bad))
	{
		Com_Error(ERR_DROP, "Game Error: %s is damaged", filename);
	}

	return mark;
}

static void sw_read_game(const char *filename) { sw_game_read = sw_get(filename); }
static void sw_read_level(const char *filename) { sw_level_read = sw_get(filename); }

/* One line of the player's. False if the program ended in it. */
static qboolean
sw_line(const char *text)
{
	static char line[1024];
	char back[MAX_OSPATH], now[MAX_OSPATH] = "";
	qboolean over = false;

	Q_strlcpy(line, text, sizeof(line));
	T_REQUIRE(getcwd(back, sizeof(back)) != NULL);
	t_console_rearm();
	t_console_reset();

	if (setjmp(sw_end))
	{
		over = true;
	}
	else if (YQ2_SETJMP(abortframe) == 0)
	{
		Cmd_ExecuteString(line);
	}

	sw_armed = false;
	t_rearm_abortframe();
	Q_strlcpy(sw_said, t_console(), sizeof(sw_said));
	Com_EndRedirect();

	/* the end inside a call of the module's: the next program starts where
	   this one did. One that goes on stands there itself, whatever ended
	   the game. */
	if (over)
	{
		SV_CloseSaves(); /* as the system does it then */
		T_REQUIRE(chdir(back) == 0);
	}
	else
	{
		sw_free();
		T_CHECK(getcwd(now, sizeof(now)) != NULL);
		T_EQ_STR(now, back);
	}

	return !over;
}

static qboolean
sw_says(const char *text)
{
	return strstr(sw_said, text) != NULL;
}

/* each .sv2 has one size here, and so has each server.ssv */
static long sw_sv2, sw_ssv;

/* A game in the second level of a hub: t554b, reached from `left`. */
static void
sw_hub(const char *left, int mark)
{
	struct stat st;

	sw_mark = mark;
	sw_line(va("map %s", left));
	sw_line("gamemap t554b");
	T_REQUIRE((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554b"));
	T_REQUIRE(!stat(sw_path("save0", "server.ssv"), &st));
	sw_ssv = (long)st.st_size;
	T_REQUIRE(!stat(sw_path("save0", va("%s.sv2", left)), &st));
	sw_sv2 = (long)st.st_size;
}

/* the file `file` of `slot` fails in the next line */
static void
sw_fail(const char *slot, const char *file, int at)
{
	sw_slot = slot;
	sw_file = file;
	sw_at = at;
	sw_hit = false;
	sw_left = 0;
	sw_full = !strcmp(file, "server.ssv") ? sw_ssv : !strcmp(file, "game.ssv") ? SW_GAME :
		strstr(file, ".sv2") ? sw_sv2 : SW_SAV;
	T_REQUIRE(sw_full > 1);
	sw_armed = true;
}

static void
sw_mend(void)
{
	T_CHECK(sw_hit);
	sw_armed = false;
	sw_file = NULL;
}

static void
sw_start(void)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	static gclient_t player;
	static game_export_t api;
	const struct rlimit files = {4096, 4096}; /* the end of the program leaves its files open here */

	setrlimit(RLIMIT_NOFILE, &files);
	Cvar_Get("singleplayer", "1", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_ForceSet("singleplayer", "1");
	Cvar_ForceSet("dedicated", "0"); /* a dedicated server writes no autosave */
	player.ps.stats[STAT_HEALTH] = 100;
	edicts[1].client = &player;
	api.apiversion = GAME_API_VERSION;
	api.Init = api.Shutdown = api.RunFrame = sw_void;
	api.SpawnEntities = sw_spawn;
	api.WriteGame = sw_write_game;
	api.WriteLevel = sw_write_level;
	api.ReadGame = sw_read_game;
	api.ReadLevel = sw_read_level;
	api.ClientBegin = sw_client;
	api.edicts = edicts;
	api.edict_size = sizeof(edict_t);
	api.num_edicts = api.max_edicts = MAX_CLIENTS + 1;
	t273_ge = &api;
	snprintf(t273_lib, sizeof(t273_lib), "%s/game.dylib", FS_Gamedir());
	t_fopen_hook = sw_open;
	t_rename_hook = sw_rename;
	t_mkdir_hook = sw_mkdir;
}

/* fn in a child, in a game directory that no other test has written to */
static void
sw_run(void (*fn)(void *))
{
	static byte map[4096];
	static char out[1 << 17], game[16];
	static int runs;
	const int len = t272_build_map(map, "{\n\"classname\" \"worldspawn\"\n}\n", 0);
	const unsigned timeout = t_child_timeout;

	snprintf(game, sizeof(game), "t554-%d", ++runs);

	for (char c = 'a'; c <= 'c'; c++)
	{
		t_write_file(va("data/%s/maps/t554%c.bsp", game, c), map, len);
	}

	t_write_file(va("data/%s/game.dylib", game), "x", 1);
	FS_BuildGameSpecificSearchPath(game);
	t_child_timeout = 60;

	if (t_expect_exit(fn, NULL, out, sizeof(out)) != 0)
	{
		t_fail(__FILE__, __LINE__, "the child failed; it said:\n%.4000s", out);
	}

	t_child_timeout = timeout;
	FS_BuildGameSpecificSearchPath("");
}

static void
sw_run_parts(void (*fn)(void *))
{
	for (sw_part = 0; sw_part < 3; sw_part++)
	{
		sw_run(fn);
	}
}

static const char *const sw_ats[] = {"cannot be made", "fails at its first write", "fails at its last write", "cannot be read"};

/* ---- a file that fails ---- */

typedef struct { const char *slot, *file; } sw_row_t;

static void
sw_save_child(void *arg)
{
	static const sw_row_t rows[] = {
		{"current", "t554b.sv2"}, {"current", "t554b.sav"}, {"current", "server.ssv"}, {"current", "game.ssv"},
		{"t554s", "server.ssv"}, {"t554s", "game.ssv"}, {"t554s", "t554a.sav"}, {"t554s", "t554a.sv2"},
		{"t554s", "t554b.sav"}, {"t554s", "t554b.sv2"},
	};
	char older[2048], current[2048];

	sw_start();
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	Q_strlcpy(older, sw_state("t554s"), sizeof(older));
	sw_hub("t554a", 2);

	for (int i = 0; i < 3 * (int)ARRLEN(rows); i++)
	{
		const sw_row_t *r = &rows[i / 3];
		const int fails = t_failures();

		Q_strlcpy(current, sw_state("current"), sizeof(current));
		sw_fail(r->slot, r->file, i % 3);
		sw_line("save t554s");
		sw_mend();
		T_CHECK(!sw_says("Done."));
		T_CHECK(sw_says(va("The save was not made: %s: ", r->file)));
		T_EQ_STR(sw_state("t554s"), older);

		if (!strcmp(r->slot, "current"))
		{
			T_EQ_STR(sw_state("current"), current);
		}
		else
		{
			T_CHECK(sw_says(va("%s: No space left on device", r->file)));
			T_CHECK(!strchr(sw_state("current"), '/') && !strchr(sw_state("current"), '?'));
		}

		/* the game goes on, and the older save loads */
		T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554b"));
		sw_game_read = sw_level_read = 0;
		sw_line("load t554s");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
		sw_hub("t554a", 2);

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was save/%s/%s, which %s", r->slot, r->file, sw_ats[i % 3]);
		}
	}

	/* and one that is made has these files and no others, those of
	   save/current */
	T_CHECK(sw_line("save t554s") && sw_says("Done.") && !sw_says("not made"));
	T_CHECK(strcmp(sw_state("t554s"), older) != 0);
	T_EQ_STR(sw_state("t554s"), sw_state("current"));
	T_CHECK(!strstr(sw_state("t554s"), "t554c") && strstr(sw_state("t554s"), "t554a.sav=2:5000 "));
}

TEST(save_that_fails_keeps_the_older)
{
	sw_run(sw_save_child);
}

/* A player enters the level and is told, or not, what the console says. */
static void
sw_begins(int line, netadrtype_t from, qboolean want)
{
	sizebuf_t *msg = &svs.clients[0].netchan.message;
	static const char text[] = "The console says why.";
	qboolean told = false;

	t272_client_buffer();
	svs.clients[0].state = cs_connected;
	svs.clients[0].netchan.remote_address.type = from;
	sv_client = &svs.clients[0];
	SV_ExecuteUserCommand(va("begin %d", svs.spawncount));
	T_EQ_INT(svs.clients[0].state, cs_spawned);

	for (int i = 1; i + (int)sizeof(text) <= msg->cursize; i++)
	{
		told = told || !memcmp(msg->data + i, text, sizeof(text));
	}

	if ((told != want) || (told && (msg->data[0] != svc_centerprint)))
	{
		t_fail(__FILE__, line, "a player from %d is told: %d", from, told);
	}

	svs.clients[0].state = cs_free; /* there is no netchan to send to */
}

/* one from elsewhere has another console, and nobody is told twice */
static void
sw_told(qboolean want)
{
	sw_begins(__LINE__, NA_IP, false);
	sw_begins(__LINE__, NA_LOOPBACK, want);
	sw_begins(__LINE__, NA_LOOPBACK, false);
}

static void
sw_autosave_child(void *arg)
{
	static const sw_row_t rows[] = {
		{"current", "t554a.sv2"}, {"current", "t554a.sav"}, {"current", "server.ssv"}, {"current", "game.ssv"},
		{"save0", "server.ssv"}, {"save0", "game.ssv"}, {"save0", "t554a.sav"}, {"save0", "t554a.sv2"},
	};
	char older[2048];

	sw_start();
	sw_hub("t554a", 1);
	sw_told(false);

	for (int i = 0; i < 3 * (int)ARRLEN(rows); i++)
	{
		const sw_row_t *r = &rows[i / 3];
		const int fails = t_failures();
		const qboolean level = i < 6;

		sw_mark = 1;
		sw_line("map t554a");
		sw_mark = 2;
		sw_name();
		Q_strlcpy(older, sw_state("save0"), sizeof(older));
		T_CHECK(!strncmp(older, "game.ssv=1:3000 server.ssv=1:", 29));
		sw_fail(r->slot, r->file, i % 3);
		sw_line("gamemap t554b");
		sw_mend();

		/* the level starts, and the player reads that something is wrong */
		T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554b"));
		sw_told(true);
		T_CHECK(!strchr(sw_state("current"), '/') && !strchr(sw_state("current"), '?'));

		if (level)
		{
			T_CHECK(sw_says(va("The level t554a was not kept: %s: ", r->file)));
			T_CHECK(!sw_says("not made") && !strstr(sw_state("save0"), "t554a"));
		}
		else
		{
			T_CHECK(sw_says(va("The save at the start of the level was not made: %s: ", r->file)));
			T_CHECK(!sw_says("not kept"));
			T_EQ_STR(sw_state("save0"), older);
		}

		/* the way back: into the level as it was left, or anew */
		sw_level_read = 0;
		sw_line("gamemap t554a");
		T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554a"));
		T_EQ_INT(sw_level_read, level ? 0 : 2);
		sw_told(false);

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was save/%s/%s, which %s", r->slot, r->file, sw_ats[i % 3]);
		}
	}

	/* in a deathmatch, with no way back, the console alone says it */
	sw_mark = 2;
	Cvar_ForceSet("singleplayer", "0");
	Cvar_ForceSet("deathmatch", "1");
	sw_line("map t554a");
	sw_fail("current", "t554a.sav", 0);
	sw_line("gamemap t554b");
	sw_mend();
	T_CHECK(sw_says("The level t554a was not kept: "));
	sw_told(false);
	sw_line("killserver");
	Cvar_ForceSet("singleplayer", "1");
	Cvar_ForceSet("deathmatch", "0");

	/* a level that was visited before is as after that visit */
	sw_mark = 1;
	sw_line("map t554a");
	sw_line("gamemap t554b");
	sw_line("gamemap t554a");
	sw_mark = 2;
	sw_name();
	sw_fail("current", "t554a.sav", 2);
	sw_line("gamemap t554b");
	sw_mend();
	sw_level_read = 0;
	sw_line("gamemap t554a");
	T_EQ_INT(sw_level_read, 1);
	sw_told(false);

	/* the older save of a failed one loads */
	sw_mark = 3;
	sw_line("map t554a");
	sw_mark = 4;
	sw_fail("save0", "game.ssv", 1);
	sw_line("gamemap t554b");
	sw_mend();
	sw_line("load save0");
	T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 3) && !strcmp(sv.name, "t554a"));
}

TEST(save_at_the_start_of_a_level_that_fails)
{
	sw_run(sw_autosave_child);
}

static void
sw_load_child(void *arg)
{
	static const char *const files[] = {"server.ssv", "game.ssv", "t554b.sav", "t554b.sv2", "t554c.sav", "t554c.sv2"};
	char current[2048];

	sw_start();
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	sw_hub("t554a", 2);
	Q_strlcpy(current, sw_state("current"), sizeof(current));
	sw_game_read = 0;

	for (int i = 0; i < 4 * (int)ARRLEN(files); i++)
	{
		const int fails = t_failures();

		sw_fail((i % 4 == 3) ? "t554s" : "current", files[i / 4], i % 4);

		if (i == 3)
		{
			/* the server.ssv of the slot is read twice; a load that cannot
			   read it the first time finds it damaged, as before */
			sw_armed = false;
			sw_hit = true;
		}
		else
		{
			sw_line("load t554s");
			T_CHECK(sw_says(va("The game was not loaded: %s: %s", files[i / 4],
				(i % 4 == 3) ? "Input/output error" : "No space left on device")));
		}

		sw_mend();
		T_EQ_STR(sw_state("current"), current);
		T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554b") && !sw_game_read);

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was %s, which %s", files[i / 4], sw_ats[i % 4]);
		}
	}

	/* the level that the running game had left is still there */
	sw_level_read = 0;
	sw_line("gamemap t554a");
	T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554a") && (sw_level_read == 2));

	sw_line("load t554s");
	T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
	T_EQ_STR(sw_state("current"), sw_state("t554s"));
}

TEST(load_that_fails_loads_nothing)
{
	sw_run(sw_load_child);
}

/* A module that ends the game by its own error, as add-ons do, in the middle
   of a file: the next command, whatever it is, does its work. */
static void
sw_other_child(void *arg)
{
	static const char *const files[] = {"t554b.sav", "game.ssv"};
	char older[2048];

	sw_start();
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	Q_strlcpy(older, sw_state("t554s"), sizeof(older));
	sw_other = true;

	for (int i = 0; i < 3 * (int)ARRLEN(files); i++)
	{
		sw_hub("t554a", 2);
		sw_fail("current", files[i / 3], i % 3);
		sw_line("save t554s");
		sw_mend();
		T_CHECK(sw_says("Game Error: Error writing") && !sw_says("Done."));
		T_CHECK(Com_ServerState() == ss_dead);
		T_EQ_STR(sw_state("t554s"), older);

		/* what it left is not taken for a level or a save */
		sw_level_read = 0;
		sw_line("load current");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 2) && !sw_level_read);
		T_CHECK(!strchr(sw_state("current"), '/') && !strchr(sw_state("current"), '?'));
		sw_line("load t554s");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));

		/* the same, and then a new game, its way to a level, and a save */
		sw_hub("t554a", 2);
		sw_fail("current", files[i / 3], i % 3);
		sw_line("save t554s");
		sw_mend();
		T_CHECK(Com_ServerState() == ss_dead);
		T_EQ_STR(sw_state("t554s"), older);

		sw_hub("t554c", 3);
		T_CHECK(sw_line("save t554o") && sw_says("Done."));
		sw_line("load t554o");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 3) && (sw_level_read == 3));

		/* or as the level is left, by the way out of it */
		sw_fail("current", files[i / 3], i % 3);
		sw_line("gamemap t554a");
		sw_mend();
		T_CHECK(sw_says("Game Error: Error writing") && (Com_ServerState() == ss_dead));
		sw_line("load t554s");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
	}

	/* or as it reads its file */
	for (int i = 0; i < (int)ARRLEN(files); i++)
	{
		sw_bad = files[i];
		sw_line("load t554s");
		sw_bad = NULL;
		T_CHECK(sw_says("is damaged") && (Com_ServerState() == ss_dead));
		sw_line("load t554s");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
		T_CHECK(sw_line("save t554o") && sw_says("Done."));
	}
}

TEST(save_of_a_module_that_ends_the_game)
{
	sw_run(sw_other_child);
}

/* ---- what else can be in the place of a slot, or in it ---- */

static int
sw_kind(const char *path)
{
	struct stat st;

	return lstat(path, &st) ? '-' : S_ISLNK(st.st_mode) ? 'l' : S_ISDIR(st.st_mode) ? 'd' : 'f';
}

/* `save slot` is refused with that line, and the slot is as it was */
static void
sw_refused(int line, const char *slot, const char *why)
{
	char older[2048], says[128];

	snprintf(says, sizeof(says), "The save was not made: %s.\n", why); /* why can be va()'s */
	Q_strlcpy(older, sw_state(slot), sizeof(older));
	sw_line(va("save %s", slot));

	if (!sw_says(says) || sw_says("Done.") || strcmp(sw_state(slot), older) ||
		(Com_ServerState() != ss_game))
	{
		t_fail(__FILE__, line, "save %s: it is %s, was %s, state %d, said:\n%s", slot, sw_state(slot), older,
			Com_ServerState(), sw_said);
	}
}

/* `save slot` is made with the mark, once a try that fails in the slot has
   left the older one, and loads */
static void
sw_made(int line, const char *slot, int mark)
{
	const int before = sw_mark;

	sw_mark = mark;
	sw_name();
	sw_fail(slot, "game.ssv", 2);
	sw_refused(line, slot, "game.ssv: No space left on device");
	sw_mend();
	sw_line(va("save %s", slot));

	if (!sw_says("Done.") || sw_says("Sys_Remove") || !strstr(sw_state(slot), va("game.ssv=%d:3000", mark)))
	{
		t_fail(__FILE__, line, "save %s: it is %s, said:\n%s", slot, sw_state(slot), sw_said);
	}

	sw_line(va("load %s", slot));

	if ((Com_ServerState() != ss_game) || (sw_game_read != mark))
	{
		t_fail(__FILE__, line, "load %s: state %d, mark %d of %d", slot, Com_ServerState(), sw_game_read, mark);
	}

	sw_mark = before;
}

static void
sw_touch(const char *path)
{
	FILE *f = fopen(path, "wb");

	T_REQUIRE(f != NULL);
	fputs("mine", f);
	fclose(f);
}

/* a slot as a program leaves it that ends while the files of that level step
   aside */
static void
sw_cut_off(const char *slot, const char *level)
{
	T_EQ_INT(mkdir(sw_path(slot, ".saving"), 0755), 0);
	T_EQ_INT(mkdir(sw_path(slot, ".before"), 0755), 0);
	T_EQ_INT(rename(sw_path(slot, va("%s.sav", level)), sw_path(slot, va(".before/%s.sav", level))), 0);
	T_EQ_INT(rename(sw_path(slot, va("%s.sv2", level)), sw_path(slot, va(".before/%s.sv2", level))), 0);
}

static const char *const sw_three[] = {".saving", ".saved", ".before"};

static void
sw_odd_child(void *arg)
{
	char away[MAX_OSPATH], current[MAX_OSPATH], path[MAX_OSPATH], now[2048], comment[SAVE_COMMENT_CHARS];

	sw_start();
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));

	/* a slot that is a link stays one, and one to nothing is refused */
	snprintf(away, sizeof(away), "%s/t554away", t_tmpdir());
	T_EQ_INT(mkdir(away, 0755), 0);
	snprintf(path, sizeof(path), "%s/save/t554l", FS_Gamedir());
	T_EQ_INT(symlink(away, path), 0);
	T_CHECK(sw_line("save t554l") && sw_says("Done."));
	sw_made(__LINE__, "t554l", 3);
	T_EQ_INT(sw_kind(path), 'l');
	T_EQ_INT(sw_kind(va("%s/game.ssv", away)), 'f');
	T_EQ_INT(unlink(path), 0);
	T_EQ_INT(symlink("nowhere", path), 0);
	sw_refused(__LINE__, "t554l", "save/t554l: File exists");
	T_EQ_INT(sw_kind(path), 'l');
	SV_DeleteSave("t554l");
	T_EQ_INT(sw_kind(path), '-');

	/* the same slot in capitals, on a volume that ignores case; another one
	   on a volume that does not */
	T_CHECK(sw_line("save T554S") && sw_says("Done."));
	sw_made(__LINE__, "T554S", 4);
	sw_made(__LINE__, "t554s", 5);

	/* the player's own files stay, in the slot and in a folder of it */
	sw_touch(sw_path("t554s", "notes.txt"));
	T_EQ_INT(mkdir(sw_path("t554s", "old"), 0755), 0);
	sw_touch(sw_path("t554s", "old/game.ssv"));
	sw_made(__LINE__, "t554s", 6);
	T_CHECK(strstr(sw_state("t554s"), "notes.txt=?:4 old/ ") != NULL);
	T_EQ_INT(sw_kind(sw_path("t554s", "old/game.ssv")), 'f');

	/* a file that is locked in the Finder, the last one that steps aside */
	T_EQ_INT(chflags(sw_path("t554s", "t554c.sv2"), UF_IMMUTABLE), 0);
	sw_refused(__LINE__, "t554s", "t554c.sv2: Operation not permitted");
	T_EQ_INT(chflags(sw_path("t554s", "t554c.sv2"), 0), 0);

	/* one in capitals: the new file would not get past it */
	if (!access(sw_path("t554s", "T554C.SAV"), F_OK))
	{
		T_EQ_INT(rename(sw_path("t554s", "t554c.sav"), sw_path("t554s", "T554C.SAV")), 0);
		T_EQ_INT(chflags(sw_path("t554s", "T554C.SAV"), UF_IMMUTABLE), 0);
		sw_refused(__LINE__, "t554s", "t554c.sav: Operation not permitted");
		T_EQ_INT(chflags(sw_path("t554s", "T554C.SAV"), 0), 0);
		sw_made(__LINE__, "t554s", 6);
	}

	/* a file where the three folders go: it is not ours */
	for (size_t i = 0; i < ARRLEN(sw_three); i++)
	{
		sw_touch(sw_path("t554s", sw_three[i]));
		sw_refused(__LINE__, "t554s", va("%s: File exists", sw_three[i]));
		T_EQ_INT(sw_shown("t554s"), 6);
		sw_line("load t554s");
		T_CHECK(sw_says(va("The game was not loaded: %s: File exists.", sw_three[i])) && (Com_ServerState() == ss_game));
		T_EQ_INT(sw_kind(sw_path("t554s", sw_three[i])), 'f');
		T_EQ_INT(unlink(sw_path("t554s", sw_three[i])), 0);
	}

	/* in place of the older files, somebody's folder goes where they go; one
	   that stays with the new files keeps the slot as it is */
	T_CHECK(!mkdir(sw_path("t554s", ".before"), 0755) && !mkdir(sw_path("t554s", ".before/x"), 0755));
	sw_touch(sw_path("t554s", ".before/x/y"));
	sw_line("load t554s");
	T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 6));
	sw_made(__LINE__, "t554s", 7);
	T_EQ_INT(sw_kind(sw_path("t554s", "x/y")), 'f');
	T_CHECK(!mkdir(sw_path("t554s", ".saving"), 0755) && !mkdir(sw_path("t554s", ".saving/x"), 0755));
	sw_touch(sw_path("t554s", ".saving/x/y"));
	sw_refused(__LINE__, "t554s", ".saving: File exists");
	T_EQ_INT(sw_shown("t554s"), 7);
	T_CHECK(!unlink(sw_path("t554s", ".saving/x/y")) && !rmdir(sw_path("t554s", ".saving/x")) &&
		!rmdir(sw_path("t554s", ".saving")));
	sw_made(__LINE__, "t554s", 7);

	/* a file there that the engine's listings leave out is not deleted */
	T_EQ_INT(mkdir(sw_path("t554s", ".before"), 0755), 0);
	sw_touch(sw_path("t554s", ".before/note."));
	sw_refused(__LINE__, "t554s", ".before: File exists");
	T_EQ_INT(sw_kind(sw_path("t554s", ".before/note.")), 'f');
	T_CHECK(!unlink(sw_path("t554s", ".before/note.")) && !rmdir(sw_path("t554s", ".before")));

	/* the same in save/current, whose files the new ones replace one by one */
	Q_strlcpy(now, sw_state("current"), sizeof(now));
	T_EQ_INT(chflags(sw_path("current", "server.ssv"), UF_IMMUTABLE), 0);
	sw_mark = 8;
	sw_refused(__LINE__, "t554s", "server.ssv: Operation not permitted");
	T_EQ_STR(sw_state("current"), now);
	T_EQ_INT(chflags(sw_path("current", "server.ssv"), 0), 0);

	/* a file of the slot that the player may not read is no missing one */
	T_EQ_INT(chmod(sw_path("t554s", "t554c.sav"), 0), 0);
	sw_line("load t554s");
	T_CHECK(sw_says("The game was not loaded: t554c.sav: Permission denied.") && (Com_ServerState() == ss_game));
	T_EQ_STR(sw_state("current"), now);
	T_EQ_INT(chmod(sw_path("t554s", "t554c.sav"), 0644), 0);

	/* a file where save/current goes; nothing is lost there either */
	Com_sprintf(current, sizeof(current), "%s/save/current", FS_Gamedir());
	T_EQ_INT(rename(current, va("%s.away", current)), 0);
	sw_touch(current);
	sw_refused(__LINE__, "t554s", "save/current: File exists");
	T_EQ_INT(unlink(current), 0);
	T_EQ_INT(rename(va("%s.away", current), current), 0);

	/* the first save of a slot, cut off: there is none */
	T_EQ_INT(mkdir(sw_path("t554n", ""), 0755), 0);
	T_EQ_INT(mkdir(sw_path("t554n", ".saving"), 0755), 0);
	sw_touch(sw_path("t554n", ".saving/server.ssv"));
	T_EQ_INT(SV_SaveSlotState("t554n", comment), SAVE_EMPTY);
	sw_line("load t554n");
	T_CHECK(sw_says("No such savegame: ") && (Com_ServerState() == ss_game));
	T_CHECK(sw_line("save t554n") && sw_says("Done."));

	/* a menu deletes one that was cut off with all that is left of it */
	sw_cut_off("t554n", "t554b");
	SV_DeleteSave("t554n");
	sw_free();
	T_EQ_INT(sw_kind(va("%s/save/t554n", FS_Gamedir())), '-');

	/* and one whose folders have no place, which a new game empties as well */
	for (size_t i = 0; i < ARRLEN(sw_three); i++)
	{
		T_CHECK(sw_line("save t554n") && sw_says("Done."));
		sw_touch(sw_path("t554n", sw_three[i]));
		SV_DeleteSave("t554n");
		T_EQ_INT(sw_kind(va("%s/save/t554n", FS_Gamedir())), '-');
	}

	/* one that is a link: the folder that it leads to keeps the other files */
	T_EQ_INT(unlink(va("%s/game.ssv", away)), 0);
	sw_touch(va("%s/letter.txt", away));
	snprintf(path, sizeof(path), "%s/save/t554l", FS_Gamedir());
	T_EQ_INT(symlink(away, path), 0);
	T_CHECK(sw_line("save t554l") && sw_says("Done."));
	sw_cut_off("t554l", "t554b");
	SV_DeleteSave("t554l");
	sw_free();
	T_EQ_INT(sw_kind(path), '-');
	T_EQ_INT(symlink(away, path), 0);
	T_EQ_STR(sw_state("t554l"), "letter.txt=?:4 ");
	T_EQ_INT(unlink(path), 0);

	/* a new game takes nothing of a save that was cut off in save/current.
	   One whose start changes the game directory (FIX482) finds that of the
	   new directory with nothing but this call in front of it. */
	sw_cut_off("current", "t554b");
	SV_WipeSavegame("current");
	T_EQ_STR(sw_state("current"), "");
	sw_hub("t554b", 8);
	sw_touch(sw_path("current", ".saving"));
	SV_WipeSavegame("current");
	T_EQ_STR(sw_state("current"), ".saving=?:4 ");
	T_EQ_INT(unlink(sw_path("current", ".saving")), 0);
	sw_hub("t554b", 8);
	sw_cut_off("current", "t554b");
	sw_line("map t554b");
	T_CHECK(!strncmp(sw_state("current"), "game.ssv=8:3000 server.ssv=8:", 29) && !strstr(sw_state("current"), "t554"));

	/* and `gamemap` in a program that has just started finds the level */
	sw_line("gamemap t554a");
	sw_cut_off("current", "t554b");
	sw_line("killserver");
	sw_level_read = 0;
	sw_line("gamemap t554b");
	T_EQ_INT(sw_level_read, 8);

	/* A save of an older version without a file: it loads, up to what is
	   missing, and its game can be saved again. */
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554o") && sw_says("Done."));
	T_EQ_INT(unlink(sw_path("t554o", "t554c.sv2")), 0);
	sw_line("load t554o");
	T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
	T_CHECK(sw_line("save t554o") && sw_says("Done."));
	T_CHECK(strstr(sw_state("t554o"), "t554c.sav=1:5000 ") && !strstr(sw_state("t554o"), "t554c.sv2"));
	T_EQ_INT(unlink(sw_path("t554o", "game.ssv")), 0);
	sw_line("load t554o");
	T_CHECK(!sw_says("not loaded") && (sw_game_read == -1));
	T_CHECK(!strstr(sw_state("current"), "game.ssv"));
	sw_line("gamemap t554c");
	T_CHECK(sw_says("Can't load the level: save/current/t554c.sv2 is missing") && (Com_ServerState() == ss_dead));

	/* a pipe called save is no folder, and nothing waits for its other end */
	sw_line("map t554a");
	snprintf(path, sizeof(path), "%s/save", FS_Gamedir());
	T_EQ_INT(rename(path, va("%s.away", path)), 0);
	T_EQ_INT(mkfifo(path, 0644), 0);
	sw_line("save t554s");
	T_CHECK(sw_says("The save was not made: save/current: File exists."));
	sw_line("load t554s");
	T_CHECK(sw_says("No such savegame: "));
	SV_DeleteSave("t554s");
	sw_line("gamemap t554b");
	T_CHECK(sw_says(": cannot make the save directory") && (Com_ServerState() == ss_game));
	T_EQ_INT(unlink(path), 0);
	T_EQ_INT(rename(va("%s.away", path), path), 0);

	/* one that is gone while a save is copied is no save */
	for (int i = 1; i <= 2; i++)
	{
		sw_hub("t554a", 2);
		sw_gone = i;
		sw_line("save t554s");
		T_EQ_INT(sw_gone, 0);
		T_CHECK(sw_says("The save was not made: ") && sw_says(".s") && sw_says(": No such file or directory.") &&
			!sw_says("Done."));
		T_EQ_INT(sw_shown("t554s"), 7);
	}
}

TEST(save_in_an_odd_slot)
{
	sw_run(sw_odd_child);
}

static void
sw_goes(const char *file)
{
	const char *gone = NULL;

	if ((sw_gone == 1) && !strcmp(file, "server.ssv"))
	{
		gone = "game.ssv";
	}
	else if ((sw_gone == 2) && strstr(file, ".sav"))
	{
		gone = !strcmp(file, "t554a.sav") ? "t554b.sav" : "t554a.sav";
	}

	if (gone)
	{
		sw_gone = 0;
		T_EQ_INT(unlink(sw_path("current", gone)), 0);
	}
}

/* ---- folders in the way ---- */

static qboolean sw_folder;         /* the module makes one beside each level it writes */

static void
sw_write_folder(const char *filename)
{
	if (sw_folder)
	{
		mkdir("bots", 0755);
	}

	sw_put(filename, SW_SAV);
}

static void
sw_folder_child(void *arg)
{
	/* that is a new file, too, on a volume that ignores case */
	static const char *const names[] = {"game.ssv", "t554b.sav", "T554B.SV2", "Server.ssv"};
	char now[2048];

	sw_start();
	(*t273_ge).WriteLevel = sw_write_folder;
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	sw_hub("t554a", 2);

	/* one with a name that no new file has stays, in the slot and in
	   save/current, and so does what is in it */
	T_EQ_INT(mkdir(sw_path("t554s", "x.sav"), 0755), 0);
	sw_touch(sw_path("t554s", "x.sav/y"));
	T_EQ_INT(mkdir(sw_path("current", "z.sav"), 0755), 0);
	sw_touch(sw_path("current", "z.sav/y"));
	sw_made(__LINE__, "t554s", 3);
	T_EQ_INT(sw_kind(sw_path("t554s", "x.sav/y")), 'f');
	T_EQ_INT(sw_kind(sw_path("current", "z.sav/y")), 'f');
	T_CHECK(!strstr(sw_state("t554s"), "z.sav") && !strstr(sw_state("current"), "x.sav"));

	/* one in the place of a new file: seen before the older ones are gone */
	for (int i = 0; i < 2 * (int)ARRLEN(names); i++)
	{
		const char *name = names[i / 2], *slot = (i % 2) ? "current" : "t554s";
		char lower[16];

		Q_strlcpy(lower, name, sizeof(lower));
		Q_strlwr(lower);

		if (strcmp(lower, name) && access(sw_path("t554s", "GAME.SSV"), F_OK))
		{
			continue; /* another name on this volume */
		}

		/* the slot has no such file, or `load` would not find the save */
		T_EQ_INT(rename(sw_path(slot, lower), va("%s.away", sw_path(slot, ""))), 0);
		T_EQ_INT(mkdir(sw_path(slot, name), 0755), 0);
		Q_strlcpy(now, sw_state(slot), sizeof(now));
		sw_refused(__LINE__, "t554s", va("%s: it is not a file", lower));
		T_EQ_STR(sw_state(slot), now);
		T_EQ_INT(rmdir(sw_path(slot, name)), 0);
		T_EQ_INT(rename(va("%s.away", sw_path(slot, "")), sw_path(slot, lower)), 0);
		sw_line("load t554s");
		T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 3));
	}

	/* one that the module makes among its files: no save, but nothing that
	   is there is lost, and nothing stays in the way */
	Q_strlcpy(now, sw_state("t554s"), sizeof(now));
	sw_folder = true;
	sw_refused(__LINE__, "t554s", "bots: it is not a file");
	sw_refused(__LINE__, "t554s", "bots: it is not a file");
	sw_line("gamemap t554a");
	T_CHECK(sw_says("The level t554b was not kept: bots: it is not a file.") && (Com_ServerState() == ss_game));
	sw_line("load t554s");
	T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 3));
	T_EQ_STR(sw_state("t554s"), now);
	sw_folder = false;
	sw_made(__LINE__, "t554s", 4);
}

TEST(save_with_a_folder_in_the_way)
{
	sw_run(sw_folder_child);
}

/* ---- links in a slot from somebody else ---- */

static void
sw_link_child(void *arg)
{
	static const char *const files[] = {"id", "server.ssv", "t554b.sav", "sub/id"};
	static const char *const lines[] = {"", "load t554s", "save t554s", "map t554a", "gamemap t554a", "delete"};
	char out[MAX_OSPATH], older[2048];

	sw_start();
	snprintf(out, sizeof(out), "%s/t554out", t_tmpdir());
	T_CHECK(!mkdir(out, 0755) && !mkdir(va("%s/sub", out), 0755));

	for (size_t i = 0; i < ARRLEN(files); i++)
	{
		sw_touch(va("%s/%s", out, files[i]));
	}

	for (int i = 0; i < 2 * 2 * 3 * (int)ARRLEN(lines); i++)
	{
		const char *line = lines[i / 12], *slot = (i % 2) ? "current" : "t554s", *name = sw_three[i % 12 / 4];
		const qboolean in = i & 2; /* the name is a folder, and in it is the link */
		const int fails = t_failures();
		char path[MAX_OSPATH];

		sw_hub("t554c", 1);
		T_CHECK(sw_line("save t554s") && sw_says("Done."));
		Q_strlcpy(older, sw_state("t554s"), sizeof(older));
		sw_hub("t554b", 2);
		Q_strlcpy(path, sw_path(slot, name), sizeof(path));

		if (in)
		{
			T_EQ_INT(mkdir(path, 0755), 0);
			Q_strlcat(path, "/zlink", sizeof(path));
		}

		T_EQ_INT(symlink(out, path), 0);
		sw_game_read = sw_level_read = 0;

		if (!line[0])
		{
			T_EQ_INT(sw_shown("t554s"), 1);
			T_EQ_INT(sw_kind(path), 'l');
		}
		else if (!strcmp(line, "delete"))
		{
			SV_DeleteSave("t554s");
			T_EQ_INT(sw_kind(va("%s/save/t554s", FS_Gamedir())), '-');
		}
		else
		{
			sw_line(line);
			T_CHECK((Com_ServerState() == ss_game) && !sw_says(" not "));
			T_CHECK(strcmp(line, "load t554s") || ((sw_game_read == 1) && (sw_level_read == 1)));
			T_CHECK(strcmp(line, "save t554s") || (sw_shown("t554s") == 2));

			/* save/current has none of the three now */
			T_EQ_INT(sw_kind(sw_path("current", name)), '-');
		}

		for (size_t k = 0; k < ARRLEN(files); k++)
		{
			T_EQ_INT(sw_kind(va("%s/%s", out, files[k])), 'f');
		}

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was \"%s\" with a link %s save/%s/%s; it said:\n%s", line,
				in ? "in" : "called", slot, name, sw_said);
			return;
		}

		SV_DeleteSave("t554s");
		SV_WipeSavegame("current");
		unlink(sw_path("current", "zlink"));
	}
}

TEST(save_with_a_link_out_of_the_slot)
{
	sw_run(sw_link_child);
}

/* ---- a file that cannot be moved, a folder that cannot be listed ---- */

static const char *const sw_modes[] = {" fails", " fails and each one behind it", " is a listing that ends too early"};

static void
sw_deny_child(void *arg)
{
	static const char *const lines[] = {"save t554s", "load t554s", "gamemap t554c"};
	static const char *const says[] = {"The save was not made: ", "The game was not loaded: ",
		"The save at the start of the level was not made: "};

	int told = 0;

	sw_start();

	for (int i = 3 * sw_part; i < 3 * sw_part + 3; i++)
	{
		const int what = i / 3, mode = i % 3;
		int kept = 0, made = 0, moves = 1;

		for (int k = 1; k <= moves; k++)
		{
			const int fails = t_failures();
			const char *slot = (what == 2) ? "save0" : "t554s";
			char older[2048], current[2048];
			qboolean no, left;

			sw_other = false;
			sw_hub("t554c", 1);
			T_CHECK(sw_line("save t554s") && sw_says("Done."));
			sw_hub("t554a", 2);
			Q_strlcpy(older, sw_state(slot), sizeof(older));
			Q_strlcpy(current, sw_state("current"), sizeof(current));
			sw_other = true; /* as the stock module it ends the game if it finds no file */
			sw_mark = 3;
			sw_name();
			sw_game_read = sw_level_read = sw_moves = 0;
			sw_denies = mode == 1;
			sw_kinds = (mode == 2) ? 16 : 15;
			sw_deny = k;
			sw_line(lines[what]);
			sw_deny = 0;
			moves = (k == 1) ? 1000 : moves;

			if (sw_moves < k)
			{
				break; /* it has fewer */
			}

			no = sw_says(says[what]);
			left = sw_says("The level t554b was not kept: ");
			kept += no;
			made += !no;

			/* the reason is the system's */
			if ((mode == 0) && (sw_denial == 4) && (no || left))
			{
				T_CHECK(sw_says("save/current: No space left on device.") || sw_says(va("save/%s: No space left on device.", slot)));
				told |= left ? 8 : 1 << what;
			}

			if ((sw_denial >= 8) && !sw_denies && (no || left))
			{
				T_CHECK(sw_says((mode == 2) ? ": Input/output error." : ": No space left on device.") || sw_says(": File exists."));
			}

			/* what the console says is what the slot has, for a menu, and
			   once the next one has moved the rest */
			if (what != 1)
			{
				T_EQ_INT(sw_shown(slot), no ? older[strlen("game.ssv=")] - '0' : 3);
				T_CHECK((what == 2) || (sw_says("Done.") == !no));
				T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, what ? "t554c" : "t554b"));
				SV_OpenSlot(slot);
				SV_CloseSaves();
				T_CHECK((strcmp(sw_state(slot), older) == 0) == no);
				T_CHECK(no || !strncmp(sw_state(slot), "game.ssv=3:3000 server.ssv=3:", 29));
				T_CHECK(!strchr(sw_state(slot), '/'));
			}

			/* one that is not loaded leaves the running game and its levels;
			   one that is, is loaded, unless its files still cannot be
			   moved: then the game ends, with the reason */
			if (what == 1)
			{
				const qboolean ends = sw_says("Can't start the loaded game: ");

				T_CHECK(!ends || (sw_denies && !no));
				T_EQ_INT(Com_ServerState(), ends ? ss_dead : ss_game);
				T_EQ_INT(sw_game_read, (no || ends) ? 0 : 1);
				T_EQ_INT(sw_level_read, sw_game_read);
				SV_OpenSlot("current");
				SV_CloseSaves();
				T_EQ_STR(sw_state("current"), no ? current : older);
				T_EQ_STR(sw_state("t554s"), older);
				sw_line("load t554s");
				T_CHECK((Com_ServerState() == ss_game) && (sw_game_read == 1) && (sw_level_read == 1));
			}

			if (what == 2)
			{
				sw_line("gamemap t554b");
				T_EQ_INT(sw_level_read, left ? 0 : 3);
			}

			if (t_failures() != fails)
			{
				t_fail(__FILE__, __LINE__, "that was \"%s\", whose step %d%s; it said:\n%s", lines[what], k,
					sw_modes[mode], sw_said);
				return;
			}
		}

		T_CHECK((mode == 2) ? (kept && made) : ((kept > 5) && (made > 5)));
		printf("\"%s\", one step of %d%s: not made %d times, made %d times\n", lines[what], kept + made,
			sw_modes[mode], kept, made);
	}

	T_EQ_INT(sw_denials, 31);
	T_EQ_INT(told, (sw_part == 2) ? 12 : 1 << sw_part);
}

TEST(save_whose_files_cannot_be_moved)
{
	sw_run_parts(sw_deny_child);
}

/* ---- two programs ---- */

static const char *const sw_moments[] = {"", "its folder is made", "its files are whole", "the older files step aside",
	"they are aside", "it is made"};
static qboolean sw_taken;          /* or it only takes the new files away, on a volume without locks */

#define SW_BUSY "another program saves or loads"

/* Another program, of the same home folder, saves and loads now, and opens
   the menu. sw_kept_out gets 1 if its save was refused, 2 if its load was, 4
   if each has waited for about two seconds, and 8 times the mark of the
   save that the menu shows. */
static void
sw_meets(int moment, const char *path)
{
	char slot[64];
	int status;
	pid_t pid;

	snprintf(slot, sizeof(slot), "/save/%s/", sw_moment ? sw_slot : "");

	if (!moment || (sw_moment != moment) || !strstr(path, slot))
	{
		return;
	}

	sw_moment = 0;

	if (sw_taken)
	{
		Sys_RemoveDir(sw_path(sw_slot, ".saving"));
		return;
	}

	pid = fork();
	T_REQUIRE(pid >= 0);

	if (!pid)
	{
		int found = 8 * sw_shown("t554s");

		sw_two = true;
		sw_waits = 1;
		sw_mark = 3;
		sw_name();
		sw_line("save t554s");
		found |= sw_says("The save was not made: " SW_BUSY ".") ? 1 : 0;
		sw_line("load t554s");
		found |= sw_says("The game was not loaded: " SW_BUSY ".") ? 2 : 0;
		found |= ((sw_waited > 3000000000L) && (sw_waited < 6000000000L)) ? 4 : 0;
		_exit(found);
	}

	T_REQUIRE((waitpid(pid, &status, 0) == pid) && WIFEXITED(status));
	sw_kept_out = WEXITSTATUS(status);
}

static void
sw_two_child(void *arg)
{
	static const char *const slots[] = {"current", "t554s"};

	sw_start();

	for (int i = 0; i < 5 * (int)ARRLEN(slots); i++)
	{
		const int fails = t_failures();
		const char *state;

		sw_hub("t554c", 1);
		T_CHECK(sw_line("save t554s") && sw_says("Done."));
		sw_hub("t554a", 2);
		sw_slot = slots[i / 5];
		sw_moment = i % 5 + 1;
		sw_line("save t554s");
		T_EQ_INT(sw_moment, 0);
		T_EQ_INT(sw_kept_out, 7 + 8 * ((i == 9) ? 2 : 1));
		T_CHECK(sw_says("Done."));

		/* its own whole save is there, and nothing beside it */
		state = sw_state("t554s");
		T_CHECK(!strchr(state, '/') && !strchr(state, '?'));
		T_CHECK(strstr(state, "game.ssv=2") && strstr(state, "server.ssv=2") && strstr(state, "t554b.sav=2") &&
			strstr(state, "t554b.sv2=2"));

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "another program in save/%s, when %s, finds %d and leaves %s; this one said:\n%s",
				sw_slot, sw_moments[i % 5 + 1], sw_kept_out, state, sw_said);
		}
	}

	sw_taken = true;

	for (int i = 0; i < 3 * (int)ARRLEN(slots); i++)
	{
		char older[2048];

		sw_hub("t554a", 2);
		Q_strlcpy(older, sw_state(slots[i / 3]), sizeof(older));
		sw_slot = slots[i / 3];
		sw_moment = i % 3 + 2;
		sw_line("save t554s");
		T_EQ_INT(sw_moment, 0);
		T_CHECK(sw_says("The save was not made: ") && !sw_says("Done."));
		T_EQ_STR(sw_state(sw_slot), older);
	}
}

TEST(save_of_two_programs_at_a_time)
{
	sw_run(sw_two_child);
}

static void
sw_lockless_child(void *arg)
{
	sw_start();
	sw_lockless = true;
	sw_mark = 1;
	sw_line("map t554c");
	T_CHECK(!sw_says(SW_BUSY));
	sw_line("gamemap t554b");
	T_CHECK(!sw_says(SW_BUSY));
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	sw_mark = 2;
	sw_line("map t554a");
	sw_line("load t554s");
	T_CHECK(!sw_says(SW_BUSY));
	T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554b"));
	T_CHECK((sw_game_read == 1) && (sw_level_read == 1));
	T_CHECK(sw_asked > 0);
}

/* TASK407: a network folder, say. There the saves have no lock, and work. */
TEST(save_on_a_volume_without_locks)
{
	sw_run(sw_lockless_child);
}

/* The other way round: the other program is in the middle of its save, and
   this one has to wait. */
static int sw_ready[2], sw_go[2];

static void
sw_stands(char how, const char *path)
{
	char c;

	if (sw_stop && (how == sw_stop[0]) && strstr(path, sw_stop + 1))
	{
		sw_stop = NULL;
		T_REQUIRE((write(sw_ready[1], "x", 1) == 1) && (read(sw_go[0], &c, 1) == 1));
	}
}

static void
sw_goes_on(void)
{
	if (sw_two)
	{
		sw_two = false;
		T_REQUIRE(write(sw_go[1], "x", 1) == 1);
	}
}

static void
sw_wait_child(void *arg)
{
	/* its save in save/current is made, is on the way to its place, is
	   copied, and is made in its slot; and, for `map` alone, its level is
	   written, and each file of the copy */
	static const char *const stops[] = {"m/save/current/./.saved", "m/save/current/./server.ssv",
		"r/save/current/./server.ssv", "m/save/t554o/./.saved", "wt554b.sav", "w/save/t554o/.saving/server.ssv",
		"w/save/t554o/.saving/game.ssv", "w/save/t554o/.saving/t554a.sav", "w/save/t554o/.saving/t554a.sv2",
		"w/save/t554o/.saving/t554b.sav", "w/save/t554o/.saving/t554b.sv2"};
	static const char *const lines[] = {"save t554s", "load t554s", "gamemap t554a", "map t554a"};

	sw_start();

	/* it goes on as soon as this one waits, or not before this one is done */
	for (int i = 0; i < 2 * (3 * 4 + (int)ARRLEN(stops)); i++)
	{
		const int what = (i < 24) ? i / 8 : 3, at = (i < 24) ? i / 2 % 4 : (i - 24) / 2;
		const char *stop = stops[at], *line = lines[what], *state;
		const qboolean waits = i % 2;
		const int fails = t_failures();
		char older[2048], c;
		int status;
		pid_t pid;

		sw_hub("t554c", 1);
		T_CHECK(sw_line("save t554s") && sw_says("Done."));
		T_CHECK(sw_line("save t554o") && sw_says("Done."));
		Q_strlcpy(older, sw_state("t554s"), sizeof(older));
		sw_hub("t554a", 2);
		T_REQUIRE(!pipe(sw_ready) && !pipe(sw_go));
		pid = fork();
		T_REQUIRE(pid >= 0);

		if (!pid)
		{
			sw_two = true;
			sw_mark = 3;
			sw_name();
			sw_stop = stop;
			sw_line("save t554o");
			_exit(sw_says("Done.") ? 1 : sw_says("The save was not made: ") ? 2 : 0);
		}

		T_REQUIRE(read(sw_ready[0], &c, 1) == 1);
		sw_two = true;
		sw_waits = waits ? 2 : 1;
		sw_waited = 0;
		sw_game_read = sw_level_read = 0;
		sw_line(line);
		T_CHECK((sw_waited > 0) && (sw_waited <= 6000000000L)); /* three times for a level change */
		T_CHECK((Com_ServerState() == ss_game) && (sw_says(SW_BUSY) == !waits));

		if (!strcmp(line, "save t554s"))
		{
			/* its own save, whole, or the older one */
			state = sw_state("t554s");
			T_CHECK(waits ? (sw_says("Done.") && strstr(state, "game.ssv=2") && strstr(state, "server.ssv=2") &&
				strstr(state, "t554a.sav=2") && strstr(state, "t554a.sv2=2") && strstr(state, "t554b.sav=2") &&
				strstr(state, "t554b.sv2=2")) : (sw_says("The save was not made: ") && !strcmp(state, older)));
		}
		else if (!strcmp(line, "load t554s"))
		{
			T_CHECK(waits ? ((sw_game_read == 1) && (sw_level_read == 1)) :
				(sw_says("The game was not loaded: ") && !sw_game_read && !strcmp(sv.name, "t554b")));
		}
		else
		{
			/* the level starts, and the one that was left is there or the player knows */
			T_EQ_STR(sv.name, "t554a");
			T_EQ_INT(sw_says("The level t554b was not kept: "), !waits && (what == 2));
			T_EQ_INT(sw_says("The save at the start of the level was not made: "), !waits);
			sw_told(!waits);
		}

		sw_waits = 2;
		sw_goes_on();
		sw_waits = 0;
		T_REQUIRE((waitpid(pid, &status, 0) == pid) && WIFEXITED(status));

		/* the save of the other one is made and whole, or, if `map` took its
		   files away before all were copied, its older one */
		state = sw_state("t554o");
		T_EQ_INT(WEXITSTATUS(status), (!waits && (what == 3) && (at != 3)) ? 2 : 1);
		T_CHECK((WEXITSTATUS(status) == 2) ? !strcmp(state, older) : (strstr(state, "game.ssv=3") &&
			strstr(state, "server.ssv=3") && strstr(state, "t554a.sav=") && strstr(state, "t554a.sv2=") &&
			strstr(state, "t554b.sav=3") && strstr(state, "t554b.sv2=3")));

		if (waits && (what == 2))
		{
			sw_line("gamemap t554b");
			T_CHECK((sw_level_read == 2) || (sw_level_read == 3)); /* they share save/current */
		}

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was \"%s\", as another program stands before %s%s; save/t554o is %s; it said:\n%s",
				line, stop + 1, waits ? " until this one waits" : "", state, sw_said);
			return;
		}

		close(sw_ready[0]);
		close(sw_ready[1]);
		close(sw_go[0]);
		close(sw_go[1]);
	}
}

TEST(save_waits_for_another_program)
{
	sw_run(sw_wait_child);
}

/* ---- the program ends ---- */

#define SW_FILES 12

typedef struct { char name[SW_FILES][32]; byte *data[SW_FILES]; int size[SW_FILES], n; } sw_copy_t;

static void
sw_keep(const char *slot, sw_copy_t *c)
{
	struct dirent *e;
	DIR *d = opendir(sw_path(slot, ""));

	T_REQUIRE(d != NULL);
	c->n = 0;

	while ((e = readdir(d)) != NULL)
	{
		if (e->d_name[0] != '.')
		{
			FILE *f = fopen(sw_path(slot, e->d_name), "rb");

			T_REQUIRE(f && (c->n < SW_FILES));
			Q_strlcpy(c->name[c->n], e->d_name, sizeof(c->name[0]));
			c->data[c->n] = malloc(1 << 18);
			c->size[c->n] = (int)fread(c->data[c->n], 1, 1 << 18, f);
			c->n++;
			fclose(f);
		}
	}

	closedir(d);
}

/* the slot as it was, and nothing else in it */
static void
sw_back(const char *slot, const sw_copy_t *c)
{
	for (size_t i = 0; i < ARRLEN(sw_three); i++)
	{
		Sys_RemoveDir(sw_path(slot, sw_three[i]));
	}

	Sys_RemoveDir(sw_path(slot, ""));

	mkdir(sw_path(slot, ""), 0755);

	for (int i = 0; i < c->n; i++)
	{
		FILE *f = fopen(sw_path(slot, c->name[i]), "wb");

		T_REQUIRE(f != NULL);
		fwrite(c->data[i], 1, c->size[i], f);
		fclose(f);
	}
}

/* what the next start of the program makes of a slot when it uses it */
static void
sw_settle(const char *slot)
{
	if (!setjmp(sw_end))
	{
		SV_OpenSlot(slot);
	}

	sw_armed = false;
	SV_CloseSaves();
}

/* the save that a menu shows for a slot that was cut off is the one that the
   next use of the slot leaves there */
static void
sw_look(const char *slot)
{
	const int shown = sw_shown(slot);
	const char *ssv;

	sw_settle(slot);
	ssv = strstr(sw_state(slot), "server.ssv=");
	T_EQ_INT(shown, ssv ? ssv[strlen("server.ssv=")] - '0' : 0);
}

/* each file of the slot is whole, and those of one time go together */
static void
sw_whole(const char *slot)
{
	static const char *const pairs[] = {"game.ssv=", "server.ssv=", "t554a.sav=", "t554a.sv2=", "t554b.sav=", "t554b.sv2="};
	const char *state = sw_state(slot);

	T_CHECK(!strchr(state, '/') && !strchr(state, '?'));

	for (size_t i = 0; i < ARRLEN(pairs); i += 2)
	{
		const char *a = strstr(state, pairs[i]), *b = strstr(state, pairs[i + 1]);

		if (!a != !b || (a && (a[strlen(pairs[i])] != b[strlen(pairs[i + 1])])))
		{
			t_fail(__FILE__, __LINE__, "%s%s do not go together in save/%s: %s", pairs[i], pairs[i + 1], slot, state);
		}
	}
}

/* The line, ended in front of each of its steps, and each of these ends with
   the next start ended in front of each of its steps too. */
static void
sw_ended(const char *line, const char *slot)
{
	static sw_copy_t slot1, current1;
	char older[2048], newer[2048];
	int kept = 0, made = 0, n, m;

	sw_keep(slot, &slot1);
	sw_keep("current", &current1);
	Q_strlcpy(older, sw_state(slot), sizeof(older));
	T_REQUIRE(sw_line(line));
	Q_strlcpy(newer, sw_state(slot), sizeof(newer));
	T_REQUIRE(strcmp(older, newer) != 0);

	for (n = 1 + sw_part; n < 1000; n += 3)
	{
		qboolean over = true;

		for (m = 0; over; m++)
		{
			sw_back(slot, &slot1);
			sw_back("current", &current1);
			sw_mark = 2;
			sw_name();
			sw_steps = 0;
			sw_left = n;
			sw_armed = true;
			over = !sw_line(line);

			if (m)
			{
				sw_left = m;
				sw_armed = true;
				sw_settle(slot);

				/* it came to its end: the last one of these */
				if (sw_left)
				{
					over = false;
				}
			}

			sw_left = 0;
			sw_look(slot);
			sw_look("current");
			sw_whole("current");

			if (!strcmp(sw_state(slot), older))
			{
				kept++;
			}
			else if (!strcmp(sw_state(slot), newer))
			{
				made++;
			}
			else
			{
				t_fail(__FILE__, __LINE__, "\"%s\" ended in front of step %d, the next start of %d: save/%s is %s",
					line, n, m, slot, sw_state(slot));
				return;
			}
		}

		if (m == 1)
		{
			break; /* the line came to its end */
		}
	}

	T_CHECK(kept && made && (n > 20) && (n < 1000));
	printf("\"%s\" has up to %d steps: %d times the older save, %d times the new one\n", line, n - 1, kept, made);
}

static void
sw_ended_child(void *arg)
{
	sw_start();
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	sw_hub("t554a", 2);
	sw_ended("save t554s", "t554s");

	/* the same directory is the running game's here */
	sw_hub("t554c", 1);
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	sw_hub("t554a", 2);
	sw_ended("load t554s", "current");
}

/* A level change: the level that is left, and the save at the start of the
   next one. */
static void
sw_change_child(void *arg)
{
	int kept = 0, made = 0, n;
	qboolean over = true;

	sw_start();

	for (n = 1 + sw_part; over && (n < 1000); n += 3)
	{
		const int fails = t_failures();
		char older[2048];
		const char *state;

		sw_mark = 1;
		sw_line("map t554a");
		sw_line("gamemap t554b");
		sw_line("gamemap t554a");
		Q_strlcpy(older, sw_state("save0"), sizeof(older));
		T_CHECK(!strncmp(older, "game.ssv=1:3000 server.ssv=1:", 29));
		sw_mark = 2;
		sw_name();
		sw_left = n;
		sw_armed = true;
		over = !sw_line("gamemap t554c");
		sw_left = 0;
		sw_look("save0");
		sw_look("current");
		sw_whole("save0");
		sw_whole("current");
		state = sw_state("save0");

		if (!strcmp(state, older))
		{
			kept++;
		}
		else
		{
			made++;
			T_CHECK(strstr(state, "server.ssv=2") && strstr(state, "game.ssv=2") && strstr(state, "t554a.sav=2") &&
				strstr(state, "t554b.sav=1"));
		}

		sw_line("load save0");
		T_CHECK((Com_ServerState() == ss_game) && !sw_says(" not "));

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "a level change ended in front of step %d: save0 is %s", n, state);
			return;
		}
	}

	T_CHECK((kept > 20) && made && (n < 1000));
	printf("\"gamemap\" has up to %d steps: %d times the older save, %d times the new one\n", n - 4, kept, made);
}

/* A slot of a program that ended as the older files came back, or, with made,
   as the new ones took their places. The whole save there is the one that the
   slot had; the rest has the mark 9. */
static void
sw_half(const char *slot, const char *level, qboolean made)
{
	const char *names[] = {"game.ssv", "server.ssv", va("%s.sav", level)};
	char dir[64], sv2[32];
	const int mark = sw_mark;

	snprintf(sv2, sizeof(sv2), "%s.sv2", level);
	snprintf(dir, sizeof(dir), "%s/%s", slot, made ? ".saved" : ".before");
	T_EQ_INT(mkdir(sw_path(dir, ""), 0755), 0);

	for (size_t i = made ? 2 : 0; i < ARRLEN(names); i++)
	{
		T_EQ_INT(rename(sw_path(slot, names[i]), sw_path(dir, names[i])), 0);
	}

	T_EQ_INT(rename(sw_path(slot, sv2), sw_path(dir, sv2)), 0);
	snprintf(dir, sizeof(dir), "%s/%s", slot, made ? ".before" : ".saving");
	T_EQ_INT(mkdir(sw_path(dir, ""), 0755), 0);
	sw_mark = 9;

	for (size_t i = 0; i < ARRLEN(names); i++)
	{
		sw_put(sw_path(dir, names[i]), 100);
	}

	sw_mark = mark;
}

static void
sw_delete_f(void)
{
	SV_DeleteSave(Cmd_Argv(1));
}

/* The next use of a slot, also one that was cut off, as the system does not
   list one of the folders, or not to its end, or as the program ends. */
static void
sw_next_child(void *arg)
{
	static const struct { const char *line, *slot; } rows[] = {
		{"map t554a", "current"}, {"sw_delete t554s", "t554s"}, {"save t554s", "t554s"}, {"load t554s", "t554s"},
		{"map t554a", "t554s"}, {"save t554s", "current"}, {"load t554s", "current"}, {"gamemap t554c", "current"},
		{"gamemap t554c", "save0"},
	};
	static const char *const hows[] = {"before the new save was made", "behind it", "not at all"};
	static const char *const modes[] = {"is not listed", "is not listed to its end", "is the last"};
	static sw_copy_t slot1, current1;
	char older[2048];

	sw_start();
	Cmd_AddCommand("sw_delete", sw_delete_f);

	for (int i = 0; i < 9 * (int)ARRLEN(rows); i++)
	{
		const char *line = rows[i / 9].line, *slot = rows[i / 9].slot;
		const int how = i % 9 / 3, mode = i % 3;
		const qboolean map = !strncmp(line, "map", 3), save = !strncmp(line, "save", 4), load = !strncmp(line, "load", 4);
		qboolean more = true;

		/* the line itself is ended and denied in other tests, but for the first two */
		if ((i / 9 % 3 != sw_part) || (((how == 2) || (mode == 2)) && (i >= 18)))
		{
			continue;
		}

		for (int k = 1; more; k++)
		{
			const int fails = t_failures();
			const char *state;

			if (k == 1)
			{
				sw_hub("t554c", 1);
				T_CHECK(sw_line("save t554s") && sw_says("Done."));
				Q_strlcpy(older, sw_state("t554s"), sizeof(older));
				sw_hub("t554a", 2);
				sw_keep("t554s", &slot1);
				sw_keep("current", &current1);
			}
			else if (!strncmp(line, "gamemap", 7))
			{
				sw_hub("t554a", 2);
			}

			sw_back("t554s", &slot1);
			sw_back("current", &current1);

			if (how < 2)
			{
				sw_half(slot, strcmp(slot, "t554s") ? "t554a" : "t554b", how);
			}

			sw_mark = 3;
			sw_name();
			sw_moves = sw_steps = sw_game_read = 0;
			sw_denies = false;
			sw_kinds = 8 << mode;
			sw_deny = (mode < 2) ? k : 0;
			sw_left = (mode < 2) ? 0 : k;
			sw_armed = mode == 2;
			more = !sw_line(line) || (sw_deny && (sw_moves >= k));
			sw_deny = sw_left = 0;

			/* a deleted save is one no more, or it is whole */
			if (!strncmp(line, "sw_delete", 9))
			{
				const int shown = sw_shown("t554s");

				sw_settle("t554s");
				state = sw_state("t554s");
				T_CHECK(shown ? !strcmp(state, older) : !strstr(state, "server.ssv"));
			}
			else
			{
				sw_settle("t554s");
				state = sw_state("t554s");
				sw_whole("t554s");
				T_CHECK((save && sw_says("Done.")) ? (!strncmp(state, "game.ssv=3", 10) && strstr(state, "t554a.sav=2") &&
					strstr(state, "t554b.sav=3")) : !strcmp(state, older));
			}

			sw_settle("save0");
			sw_whole("save0");
			sw_settle("current");
			state = sw_state("current");

			if (!map || strstr(state, "server.ssv"))
			{
				sw_whole("current");
			}

			/* no level of an older game is left for the new one; else none is lost */
			if (map)
			{
				T_CHECK(!strstr(state, "t554a.sav") || (mode == 2));
				T_CHECK(!strstr(state, "server.ssv=2") || strstr(state, "t554a.sav=2"));
			}
			else if (load && sw_game_read)
			{
				T_EQ_STR(state, older);
			}
			else
			{
				T_CHECK(strstr(state, "t554a.sav=2") && strstr(state, "server.ssv="));
			}

			if (t_failures() != fails)
			{
				t_fail(__FILE__, __LINE__, "that was \"%s\", save/%s cut off %s, where step %d %s: %s; it said:\n%s",
					line, slot, hows[how], k, modes[mode], state, sw_said);
				return;
			}

			if (!more)
			{
				T_CHECK((k > 2) && (k < 1000));
			}
		}
	}

	/* none is listed: a slot keeps its save, and a new game says what is left */
	for (int i = 0; i < 2; i++)
	{
		sw_moves = 0;
		sw_kinds = 8;
		sw_denies = true;
		sw_deny = 1;
		sw_line(i ? "map t554a" : "sw_delete t554s");
		sw_deny = 0;
		T_CHECK(sw_shown("t554s") == 1);
		T_CHECK(i || sw_says("The files in save/t554s were not all deleted: save/t554s: No space left on device."));
	}

	T_CHECK((Com_ServerState() == ss_game) &&
		sw_says("The older files in save/current were not all deleted: save/current: No space left on device."));

	/* older files that cannot come back now: none of the save is deleted */
	Q_strlcpy(older, sw_state("t554s"), sizeof(older));
	sw_half("t554s", "t554b", false);
	T_EQ_INT(chflags(sw_path("t554s/.before", "server.ssv"), UF_IMMUTABLE), 0);
	sw_line("sw_delete t554s");
	T_EQ_INT(chflags(sw_path("t554s/.before", "server.ssv"), 0), 0);
	sw_settle("t554s");
	T_EQ_STR(sw_state("t554s"), older);
}

TEST(save_that_is_cut_off_survives_a_listing_that_fails)
{
	sw_run_parts(sw_next_child);
}

/* Leftovers that cannot be settled: a deletion keeps the save whole and says
   why, and `map` starts anew all the same. */
static void
sw_stuck_child(void *arg)
{
	static const struct { const char *dir, *file; qboolean folder, map, gone; } rows[] = {
		{".before", "a.", false, true, false},   /* a name that the listings leave out */
		{".saved", "note", false, false, false}, /* may not be changed */
		{".saved", "x", true, true, false},      /* a folder x is in its place */
		{".saving", "x", true, true, true},      /* a folder in it */
	};
	char older[2048], path[MAX_OSPATH];

	sw_start();
	Cmd_AddCommand("sw_delete", sw_delete_f);

	for (int i = 0; i < 2 * (int)ARRLEN(rows); i++)
	{
		const int r = i / 2;
		const char *slot = (i % 2) ? "t554s" : "current";
		const qboolean in = !strcmp(rows[r].dir, ".saving"), locked = !strcmp(rows[r].file, "note");
		const int fails = t_failures();

		sw_hub("t554a", 7);
		T_CHECK(sw_line("save t554s") && sw_says("Done."));
		Q_strlcpy(older, sw_state(slot), sizeof(older));
		snprintf(path, sizeof(path), "%s/%s", rows[r].dir, rows[r].file);
		T_EQ_INT(mkdir(sw_path(slot, rows[r].dir), 0755), 0);

		if (rows[r].folder)
		{
			T_EQ_INT(mkdir(sw_path(slot, in ? path : rows[r].file), 0755), 0);
			sw_touch(sw_path(slot, va("%s/y", in ? path : rows[r].file)));
		}

		if (!in)
		{
			sw_touch(sw_path(slot, path));
		}

		T_EQ_INT(chmod(sw_path(slot, rows[r].dir), locked ? 0555 : 0755), 0);
		sw_mark = 2;
		sw_level_read = 0;
		sw_line((i % 2) ? "sw_delete t554s" : "map t554a");

		if (i % 2)
		{
			T_EQ_INT(sw_shown("t554s"), rows[r].gone ? 0 : 7);
			T_EQ_INT(sw_says("The files in save/t554s were not all deleted: "), !rows[r].gone);
		}
		else
		{
			T_CHECK((Com_ServerState() == ss_game) && !strcmp(sv.name, "t554a"));
			T_EQ_INT(sw_level_read, 0);
			T_EQ_INT(sw_says("The older files in save/current were not all deleted: .saved: "), !rows[r].map);
			T_CHECK(!strstr(sw_state("current"), "=7"));
		}

		/* by hand: what is left of it */
		chmod(sw_path(slot, rows[r].dir), 0755);
		unlink(sw_path(slot, va("%s/y", in ? path : rows[r].file)));
		rmdir(sw_path(slot, in ? path : rows[r].file));
		unlink(sw_path(slot, path));
		rmdir(sw_path(slot, rows[r].dir));

		if ((i % 2) && !rows[r].gone)
		{
			T_EQ_STR(sw_state(slot), older);
		}

		if (t_failures() != fails)
		{
			t_fail(__FILE__, __LINE__, "that was save/%s with %s; it said:\n%s", slot, path, sw_said);
		}
	}

	/* a file that is locked in the Finder: with server.ssv all of the save
	   stays, any other one is alone then and no save; and both are told */
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	Q_strlcpy(older, sw_state("t554s"), sizeof(older));
	T_EQ_INT(chflags(sw_path("t554s", "server.ssv"), UF_IMMUTABLE), 0);
	sw_line("sw_delete t554s");
	T_CHECK(sw_says("The files in save/t554s were not all deleted: server.ssv: Operation not permitted."));
	T_EQ_STR(sw_state("t554s"), older);
	T_EQ_INT(chflags(sw_path("t554s", "server.ssv"), 0), 0);
	T_EQ_INT(chflags(sw_path("t554s", "t554a.sav"), UF_IMMUTABLE), 0);
	sw_line("sw_delete t554s");
	T_CHECK(sw_says("The files in save/t554s were not all deleted: t554a.sav: Operation not permitted."));
	T_CHECK(!strncmp(sw_state("t554s"), "t554a.sav=", 10) && !strchr(sw_state("t554s"), ' ')[1]);
	T_EQ_INT(chflags(sw_path("t554s", "t554a.sav"), 0), 0);

	/* a folder with the name of such a file is not of the save */
	T_CHECK(sw_line("save t554s") && sw_says("Done."));
	T_EQ_INT(mkdir(sw_path("t554s", "x.sav"), 0755), 0);
	sw_touch(sw_path("t554s", "x.sav/y"));
	sw_line("sw_delete t554s");
	T_CHECK(!sw_says("not all deleted"));
	T_EQ_STR(sw_state("t554s"), "x.sav/ ");
	T_CHECK(!unlink(sw_path("t554s", "x.sav/y")) && !rmdir(sw_path("t554s", "x.sav")));
	sw_line("gamemap t554b");
	T_EQ_INT(chflags(sw_path("current", "t554a.sav"), UF_IMMUTABLE), 0);
	sw_line("map t554c");
	T_CHECK(sw_says("The older files in save/current were not all deleted: t554a.sav: Operation not permitted."));
	T_CHECK((Com_ServerState() == ss_game) && !strstr(sw_state("current"), "t554b"));
	sw_line("map t554a");
	T_CHECK(sw_says("Can't load the level: save/current/t554a.sv2 is missing") && (Com_ServerState() == ss_dead));
	T_EQ_INT(chflags(sw_path("current", "t554a.sav"), 0), 0);
}

TEST(save_with_leftovers_that_stay)
{
	sw_run(sw_stuck_child);
}

TEST(save_that_is_ended_is_the_older_or_the_new)
{
	sw_run_parts(sw_ended_child);
	sw_run_parts(sw_change_child);
}

#endif
