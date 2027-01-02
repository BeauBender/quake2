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
 * FIX517: what the player chooses on the page for loading or for saving is
 * done to the game that the page shows, and to no other, also when the game
 * directory changes. The pages are the real ones (menu.c, in
 * test_menu_saved.c), opened by their commands and worked with keys; the
 * command buffer, `load`, `save`, `game` and the saved games on the disk are
 * the engine's own. Two directories hold other games under the same slots.
 * FIX523: a page of the menu that a server's line brought up takes no key
 * before it has been on the screen for a quarter of a second.
 *
 * Each test runs in a forked child, which keeps the server and the menu to
 * itself.
 *
 * =======================================================================
 */

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/input.h"
#include "../../src/client/menu/header/qmenu.h"
/* both headers name a client_state_t, of which this file uses client.h's */
#define client_state_t sv_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t

#ifdef __APPLE__
#define SL_LIB "game.dylib"
#else
#define SL_LIB "game.so"
#endif

/* the path that dlopen answers with this binary, and the game that its
   GetGameAPI gives (test_sv_levelname.c) */
extern char t273_lib[MAX_OSPATH];
extern game_export_t *t273_ge;
int t272_build_map(byte *buf, const char *ents, int axis);

extern sizebuf_t cmd_text;  /* src/common/cmdparser.c */
extern int cmd_wait;

/* menu.c's, by the names that test_menu_saved.c gives them */
void tm_Init(void);
void tm_Draw(void);
void tm_Covered(void);
/* what all the pages of the menu need to open, and its end */
void tm_setup(void);
void tm_teardown(void);
/* the page on top is on the screen for long enough (FIX523) */
void tm_see(void);

/* what a frame of the menu asks sdl3.c */
const touch_t *
IN_TouchState(qboolean frame)
{
	static const touch_t none;

	return &none;
}

/* the player's own directory and a mod's */
static const char *const sl_dirs[2] = {"", "t517mod"};

static const char *const sl_slots[] = {"save0", "save1", "save2", "quick", "current"};
#define SL_SLOTS ((int)ARRLEN(sl_slots))
#define SL_CURRENT (SL_SLOTS - 1)

/* rows of both pages: the quick save is the first, then save0, save1, ... */
#define SL_QUICK 0
#define SL_SAVE1 2

/* the row of the game page that opens the page for loading; the next opens the other */
#define SL_GAMEPAGE 5

static char sl_root[MAX_OSPATH];
static char *sl_was[2][SL_SLOTS];

static const char *
sl_path(int d, const char *slot)
{
	static char path[MAX_OSPATH];

	snprintf(path, sizeof(path), "%s/%s/save/%s", sl_root,
		sl_dirs[d][0] ? sl_dirs[d] : BASEDIRNAME, slot);

	return path;
}

/* the directory in use */
static int
sl_dir(void)
{
	return !strcmp(strrchr(FS_Gamedir(), '/') + 1, sl_dirs[1]);
}

/* each file of a slot, by name, with all its bytes */
static char *
sl_read(int d, int slot)
{
	t_text_t t = {0};
	struct dirent **list;
	char dir[MAX_OSPATH], path[MAX_OSPATH + 256];
	static byte data[1 << 18]; /* a level holds all the strings of its server */
	const int n = scandir(strcpy(dir, sl_path(d, sl_slots[slot])), &list, NULL, alphasort);

	t_text_printf(&t, "%s\n", n < 0 ? "no slot" : "slot");

	for (int i = 0; i < n; i++)
	{
		FILE *f;

		snprintf(path, sizeof(path), "%s/%s", dir, list[i]->d_name);

		if (list[i]->d_name[0] != '.' && (f = fopen(path, "rb")) != NULL)
		{
			const size_t len = fread(data, 1, sizeof(data), f);

			T_REQUIRE(len < sizeof(data));
			t_text_printf(&t, "%s:\n", list[i]->d_name);
			t_text_hex(&t, data, len);
			fclose(f);
		}

		free(list[i]);
	}

	if (n >= 0)
	{
		free(list);
	}

	return t.data;
}

/* what the slots hold now is what sl_changed compares with */
static void
sl_note(void)
{
	for (int i = 0; i < 2 * SL_SLOTS; i++)
	{
		free(sl_was[i / SL_SLOTS][i % SL_SLOTS]);
		sl_was[i / SL_SLOTS][i % SL_SLOTS] = sl_read(i / SL_SLOTS, i % SL_SLOTS);
	}
}

/* the slots of one directory that are not as sl_note found them */
static const char *
sl_changed(int d)
{
	static char names[2][128];

	names[d][0] = '\0';

	for (int i = 0; i < SL_SLOTS; i++)
	{
		char *now = sl_read(d, i);

		if (strcmp(now, sl_was[d][i]))
		{
			Q_strlcat(names[d], sl_slots[i], sizeof(names[d]));
			Q_strlcat(names[d], " ", sizeof(names[d]));
		}

		free(now);
	}

	return names[d];
}

static qboolean
sl_same(int d, const char *a, const char *b)
{
	char *text[2] = {NULL, NULL};
	qboolean same;

	for (int i = 0; i < SL_SLOTS; i++)
	{
		if (!strcmp(sl_slots[i], a) || !strcmp(sl_slots[i], b))
		{
			text[strcmp(sl_slots[i], a) != 0] = sl_read(d, i);
		}
	}

	same = !strcmp(text[0], text[1]);
	free(text[0]);
	free(text[1]);

	return same;
}

/* every slot of both directories anew: a game that can be loaded, with a
   name, files and a level of its own; save2 is the mod's alone */
static void
sl_make(void)
{
	static const char *const files[] = {"server.ssv", "game.ssv", "old.sav", "old.sv2"};

	for (int i = 0; i < 2 * SL_SLOTS; i++)
	{
		const int d = i / SL_SLOTS;
		const char *slot = sl_slots[i % SL_SLOTS];

		for (char *old = Sys_FindFirst(va("%s/*.s*", sl_path(d, slot)), 0, 0); old; old = Sys_FindNext(0, 0))
		{
			Sys_Remove(old);
		}

		Sys_FindClose();

		for (size_t k = 0; k < ARRLEN(files) && (d || strcmp(slot, "save2")); k++)
		{
			char path[MAX_OSPATH], text[32 + MAX_SAVE_TOKEN_CHARS] = {0};
			FILE *f;

			/* server.ssv: a name and a level (SV_WriteServerFile) */
			snprintf(text, 32, "12:00 12/23  %s %s", d ? "mod" : "own", slot);
			snprintf(text + 32, MAX_SAVE_TOKEN_CHARS, "t517%s%s.pcx", d ? "mod" : "own", slot);
			snprintf(path, sizeof(path), "%s/%s", sl_path(d, slot), files[k]);
			FS_CreatePath(path);
			f = fopen(path, "wb");
			T_REQUIRE(f != NULL);
			fwrite(text, 1, k ? 32 + k : sizeof(text), f);
			fclose(f);
		}
	}

	sl_note();
}

/* A game module that spawns nothing and saves the name of a file, and a live player. */
static void sl_spawn(const char *mapname, char *entities, const char *spawnpoint) { }
static void sl_void(void) { }
static void sl_file(const char *filename) { }

static void
sl_write_level(const char *filename)
{
	FILE *f = fopen(filename, "wb");

	T_REQUIRE(f != NULL);
	fputs("level\n", f);
	fclose(f);
}

static void sl_write_game(const char *filename, qboolean autosave) { sl_write_level(filename); }

static void
sl_module(void)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	static gclient_t player;
	static game_export_t api;

	player.ps.stats[STAT_HEALTH] = 100;
	edicts[1].client = &player;
	api.apiversion = GAME_API_VERSION;
	api.Init = api.Shutdown = api.RunFrame = sl_void;
	api.SpawnEntities = sl_spawn;
	api.WriteGame = sl_write_game;
	api.WriteLevel = sl_write_level;
	api.ReadGame = api.ReadLevel = sl_file;
	api.edicts = edicts;
	api.edict_size = sizeof(edict_t);
	api.num_edicts = api.max_edicts = MAX_CLIENTS + 1;
	t273_ge = &api;
	snprintf(t273_lib, sizeof(t273_lib), "%s/" SL_LIB, FS_Gamedir());
}

/* what waits runs, as a frame runs it: also what waited for a level to begin */
static void
sl_run(void)
{
	for (int i = 0; i < 2; i++)
	{
		/* what a server's text may start is counted for each frame (FIX507) */
		Cbuf_NewFrame();

		if (YQ2_SETJMP(abortframe) == 0)
		{
			cmd_wait = 0;
			Cbuf_Execute();
			Cbuf_InsertFromDefer();
		}

		t_rearm_abortframe();
	}
}

static void
sl_line(const char *text)
{
	Cbuf_AddText(text);
	sl_run();
}

void kbd_Key_Event(int key, qboolean down, qboolean special);   /* cl_keyboard.c's, in test_cbuf_lines.c */
void kbd_Char_Event(int key);
extern void (*kbd_menu_key)(int key);

/* whether sl_key goes through Key_Event, with the character of a letter behind it or without (FIX580) */
static enum { SL_STRAIGHT, SL_KEY, SL_KEY_AND_CHAR } sl_input;

/* a key as IN_KeyEvent hands it on */
static void
sl_key(int key)
{
	const cbufline_t line = Cbuf_BeginKey();

	if (sl_input == SL_STRAIGHT)
	{
		M_Keydown(key);
	}
	else
	{
		const qboolean letter = key > 32 && key < 127;

		kbd_menu_key = M_Keydown;
		kbd_Key_Event(key, true, !letter);

		if (letter && sl_input == SL_KEY_AND_CHAR)
		{
			kbd_Char_Event(key);
		}

		kbd_Key_Event(key, false, !letter);
	}

	Cbuf_EndKey(line);
}

typedef enum { SL_DELETE, SL_LOAD, SL_SAVE, SL_ACTS } sl_act_t;

static const char *const sl_acts[] = {"a delete", "a load", "a save"};

/* the ways in which the game directory changes under an open menu */
typedef enum
{
	SL_PLAYER,   /* a line of the player's, a function key's say, with no connection */
	SL_SERVER,   /* `game` in a line of the server that the client is connected to */
	SL_MESSAGE,  /* the connect message of that server */
	SL_END,      /* the end of that connection, which brings the player's own back */
	SL_LEVEL,    /* `game` and `map`, as rcon runs them, in the player's own game */
	SL_WAYS
} sl_way_t;

static const char *const sl_ways[] = {
	"the player's line", "a server's line", "a server's message", "the end of a connection", "a level's start"
};

typedef enum { SL_FIRST, SL_ASKED, SL_QUEUED, SL_WHENS } sl_when_t;

static const char *const sl_whens[] = {"in front of the choice", "in front of the \"yes\"", "behind the choice"};

/* the client, the server and the directory as they are when the page opens */
static void
sl_begin(sl_way_t way, int from)
{
	const qboolean server = way == SL_SERVER || way == SL_MESSAGE || way == SL_END;
	const int now = cls.realtime;

	M_ForceMenuOff();
	Cbuf_InsertFromDefer();
	SZ_Clear(&cmd_text);
	SV_Shutdown("", false);
	sv.state = ss_dead;
	Com_SetServerState(ss_dead);
	stub_client_connect();
	cls.realtime = now + 16;
	cls.state = ca_disconnected;
	sl_line(va("game \"%s\"\n", sl_dirs[server ? !from : from]));

	if (server)
	{
		cls.state = ca_connected;
		Cvar_SetByServer("game", sl_dirs[from]);
	}
	else if (way == SL_LEVEL)
	{
		sl_line("map t517m\n");
		T_EQ_INT(Com_ServerState(), ss_game);
	}

	T_EQ_INT(sl_dir(), from);
	sl_make();
}

/* The change, but for a line, which is only queued: true for that. With text
   nothing else is done. */
static qboolean
sl_change(sl_way_t way, int to, qboolean text)
{
	static byte buf[256];

	switch (way)
	{
		case SL_PLAYER:
			Cbuf_AddText(va("game \"%s\"\n", sl_dirs[to]));
			return true;

		case SL_SERVER:
			Cbuf_AddServerText(va("game \"%s\"\n", sl_dirs[to]));
			return true;

		case SL_MESSAGE:
			if (!text)
			{
				SZ_Init(&net_message, buf, sizeof(buf));
				MSG_WriteByte(&net_message, svc_serverdata);
				MSG_WriteLong(&net_message, PROTOCOL_VERSION);
				MSG_WriteLong(&net_message, 1);
				MSG_WriteByte(&net_message, 0);
				MSG_WriteString(&net_message, sl_dirs[to]);
				MSG_WriteShort(&net_message, 0);
				MSG_WriteString(&net_message, "level");
				MSG_BeginReading(&net_message);
				CL_ParseServerMessage();
			}

			return false;

		case SL_LEVEL:
			if (!text)
			{
				/* the first waits for the game that the second starts */
				Cmd_ExecuteServerString(va("game \"%s\"", sl_dirs[to]));
				Cmd_ExecuteServerString("map t517m");
			}

			return false;

		default:
			if (!text)
			{
				CL_Disconnect();
			}

			return false;
	}
}

/* what the page has on the screen: the saves of a directory, and no question */
static qboolean
sl_shows(int d)
{
	const menuframework_s *m = M_GetActiveMenu();

	return m && m->nitems > SL_SAVE1 && !strstr(m->statusbar, "delete") &&
		strstr(((const menucommon_s *)m->items[SL_SAVE1])->name, d ? "mod save1" : "own save1");
}

static void
sl_open(const char *page, int row)
{
	sl_line(va("%s\n", page));
	T_REQUIRE(M_GetActiveMenu() != NULL);
	tm_Draw();
	T_CHECK(sl_shows(sl_dir()));
	M_GetActiveMenu()->cursor = row;
}

/* the player's keys for it on the current row */
static void
sl_act(sl_act_t act)
{
	if (act == SL_DELETE)
	{
		sl_key(K_DEL);
		sl_key('y');
	}
	else
	{
		sl_key(K_ENTER);
	}
}

/* what it does to the slots of its directory, and to no other */
static const char *const sl_does[] = {"save1 ", "current ", "save1 current "};

static void
sl_done(int line, sl_act_t act, int d, const char *what)
{
	const char *other = sl_changed(!d), *mine = sl_changed(d);

	if (strcmp(mine, sl_does[act]) || other[0] ||
		(act == SL_LOAD && Com_ServerState() != ss_pic) ||
		(act != SL_DELETE && !sl_same(d, "save1", "current")))
	{
		t_fail(__FILE__, line, "%s: changed \"%s\" there and \"%s\" in the other directory, state %d",
			what, mine, other, Com_ServerState());
	}
}

/* One change of the directory at one moment of one choice on a page. With
   again its command comes twice behind the change, which closes the page and
   opens it in the other directory: a server's text can do that. */
static void
sl_case(const char *page, sl_act_t act, sl_way_t way, sl_when_t when, int from, qboolean again)
{
	const int to = !from;
	char what[256];
	server_state_t state;

	if (way == SL_MESSAGE && !sl_dirs[to][0])
	{
		/* a server that plays in baseq2 leaves the client's directory as it is (CL_ParseServerData) */
		return;
	}

	snprintf(what, sizeof(what), "%s, %s %s (%s to %s)", page, sl_ways[way], sl_whens[when],
		from ? "mod" : "own", to ? "mod" : "own");
	snprintf(what + strlen(what), sizeof(what) - strlen(what), ", %s%s", sl_acts[act],
		again ? ", the page opened again" : "");
	sl_begin(way, from);
	sl_open(page, SL_SAVE1);
	state = Com_ServerState();

	if (when == SL_QUEUED)
	{
		/* a line of the change stands in front of the choice; anything
		   else comes while a `wait` holds the choice back */
		if (!sl_change(way, to, true))
		{
			Cbuf_AddText("wait\n");
			Cbuf_Execute();
		}

		sl_act(act);

		if (!cmd_wait)
		{
			Cbuf_Execute();
			sl_run();
		}
		else
		{
			Cbuf_Execute();
			sl_change(way, to, false);
			sl_run();
		}
	}
	else
	{
		if (when == SL_ASKED)
		{
			sl_key(K_DEL);
		}

		sl_change(way, to, false);

		if (again && (way == SL_SERVER || way == SL_MESSAGE))
		{
			Cbuf_AddServerText(va("%s\n%s\n", page, page));
		}
		else if (again)
		{
			Cbuf_AddText(va("%s\n%s\n", page, page));
		}

		sl_run();
		T_CHECK(way == SL_END || M_GetActiveMenu() != NULL);
	}

	if (sl_dir() != to)
	{
		t_fail(__FILE__, __LINE__, "%s: the directory did not change", what);
		return;
	}

	/* The level's start empties save/current, which holds no game that the
	   player saved, in the new directory and not in the other one (FIX482).
	   What the choice puts there is not empty. */
	if (way == SL_LEVEL)
	{
		char *now = sl_read(to, SL_CURRENT);

		if (!strcmp(now, "slot\n"))
		{
			free(sl_was[to][SL_CURRENT]);
			sl_was[to][SL_CURRENT] = now;
		}
		else
		{
			free(now);
		}
	}

	if (when != SL_QUEUED)
	{
		/* no frame has shown the other saves yet */
		if (when == SL_ASKED)
		{
			/* the "yes", and a choice where no question is open */
			sl_key(K_ENTER);
		}
		else
		{
			sl_act(act);
			sl_act(act);
		}

		sl_run();
	}

	if (sl_changed(0)[0] || sl_changed(1)[0] || Com_ServerState() != state)
	{
		t_fail(__FILE__, __LINE__, "%s: changed \"%s\" and \"%s\", state %d to %d", what,
			sl_changed(0), sl_changed(1), state, Com_ServerState());
		return;
	}

	if (when == SL_QUEUED || way == SL_END)
	{
		T_CHECK(M_GetActiveMenu() == NULL);
		return;
	}

	/* the next frame shows them, with no question left, and then the same keys act on one of them */
	tm_Draw();

	if (!sl_shows(to))
	{
		t_fail(__FILE__, __LINE__, "%s: the page shows \"%s\", \"%s\"", what,
			((menucommon_s *)M_GetActiveMenu()->items[SL_SAVE1])->name, M_GetActiveMenu()->statusbar);
		return;
	}

	T_EQ_INT(M_GetActiveMenu()->cursor, SL_SAVE1);

	if (again && (way == SL_SERVER || way == SL_MESSAGE))
	{
		/* and a page that a server's line opened is on the screen for a while first (FIX523) */
		tm_see();
	}

	sl_act(act);
	sl_run();
	sl_done(__LINE__, act, to, what);
}

static void
sl_start(void)
{
	tm_Init();
	stub_client_cvars();
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("coop", "0");
	Cvar_ForceSet("singleplayer", "1");
	snprintf(sl_root, sizeof(sl_root), "%s", FS_Gamedir());
	*strrchr(sl_root, '/') = '\0';
	sl_module();
	cls.realtime = 100000;
}

static void
sl_changes_child(void *arg)
{
	sl_start();

	/* the first page of all opens in another directory than that of the start */
	sl_begin(SL_PLAYER, 1);
	sl_line("menu_loadgame\n");
	T_REQUIRE(M_GetActiveMenu() != NULL);
	M_GetActiveMenu()->cursor = SL_SAVE1;
	sl_act(SL_DELETE);
	sl_act(SL_LOAD);
	sl_run();
	T_EQ_STR(sl_changed(0), "");
	T_EQ_STR(sl_changed(1), "");
	tm_Draw();
	sl_act(SL_DELETE);
	sl_done(__LINE__, SL_DELETE, 1, "the first page, after a frame");

	for (int i = 0; i < 2 * SL_WHENS * SL_WAYS * 2; i++)
	{
		const sl_when_t when = i / (SL_WAYS * 2) % SL_WHENS;
		const sl_way_t way = i / 2 % SL_WAYS;
		const qboolean again = i >= SL_WHENS * SL_WAYS * 2;

		if (again && (when == SL_QUEUED || way == SL_END))
		{
			/* no page is open then */
			continue;
		}

		if (when != SL_QUEUED)
		{
			/* the delete is done with the key, so nothing of it waits */
			sl_case("menu_loadgame", SL_DELETE, way, when, i & 1, again);
		}

		if (when != SL_ASKED)
		{
			sl_case("menu_loadgame", SL_LOAD, way, when, i & 1, again);
		}

		if (way == SL_LEVEL)
		{
			/* the page for saving opens in a game of the player's alone */
			if (when != SL_QUEUED)
			{
				sl_case("menu_savegame", SL_DELETE, way, when, i & 1, again);
			}

			if (when != SL_ASKED)
			{
				sl_case("menu_savegame", SL_SAVE, way, when, i & 1, again);
			}
		}
	}

	/* a "no" and the way out wait for no frame */
	sl_begin(SL_PLAYER, 0);
	sl_open("menu_loadgame", SL_SAVE1);
	sl_key(K_DEL);
	sl_change(SL_PLAYER, 1, false);
	sl_run();
	sl_key(K_ESCAPE);
	T_CHECK(sl_shows(0));
	sl_key(K_ESCAPE);
	T_CHECK(M_GetActiveMenu() == NULL);
	T_EQ_STR(sl_changed(0), "");
	T_EQ_STR(sl_changed(1), "");
	printf("slots end\n");
}

static const char *
sl_test(void (*fn)(void *))
{
	static byte map[4096];
	static char out[1 << 18];
	const int len = t272_build_map(map, "{\n\"classname\" \"worldspawn\"\n}\n", 0);

	t_write_file("data/baseq2/maps/t517m.bsp", map, len);
	t_write_file("data/baseq2/" SL_LIB, "x", 1);
	T_EQ_INT(t_expect_exit(fn, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "slots end") != NULL);
	Sys_Remove(va("%s/data/baseq2/" SL_LIB, t_tmpdir()));

	return out;
}

/* The directory changes with the page open, in each way that there is, in
   front of the choice, between the question and the "yes", and before the
   queued line of the choice has run, and the page can be closed and opened
   again behind the change, or be the first to open: nothing is deleted, loaded or written
   over in either directory. The next frame shows the games of the new one,
   and there the same keys work. */
TEST(menu_slots_of_another_directory_are_left_alone)
{
	sl_test(sl_changes_child);
}

/* the page opens and its keys come with no frame in between, as from a player who is quicker than one */
static void
sl_at_once(int line, const char *page, sl_act_t act, int d)
{
	sl_line(va("%s\n", page));
	T_REQUIRE(M_GetActiveMenu() != NULL);
	M_GetActiveMenu()->cursor = SL_SAVE1;
	sl_act(act);
	sl_run();
	sl_done(line, act, d, page);
	M_ForceMenuOff();
	sl_make();
}

static void
sl_no_change_child(void *arg)
{
	sl_start();

	/* before the first frame of either page */
	sl_begin(SL_PLAYER, 0);
	sl_at_once(__LINE__, "menu_loadgame", SL_DELETE, 0);
	sl_at_once(__LINE__, "menu_loadgame", SL_LOAD, 0);
	sl_begin(SL_LEVEL, 0);
	sl_at_once(__LINE__, "menu_savegame", SL_DELETE, 0);
	sl_at_once(__LINE__, "menu_savegame", SL_SAVE, 0);

	/* also from the game page, and over a page that a server's line opened, which had them open too, all with no
	   frame (FIX523) */
	for (int save = 0; save < 2; save++)
	{
		const char *page = save ? "menu_savegame" : "menu_loadgame";

		sl_begin(SL_LEVEL, 0);
		Cbuf_AddServerText(va("%s\n%s\nmenu_main\n", page, page));
		sl_run();
		sl_at_once(__LINE__, page, SL_DELETE, 0);
		sl_line("menu_game\n");
		M_GetActiveMenu()->cursor = SL_GAMEPAGE + save;
		sl_key(K_ENTER);
		M_GetActiveMenu()->cursor = SL_SAVE1;
		sl_act(save ? SL_SAVE : SL_LOAD);
		sl_run();
		sl_done(__LINE__, save ? SL_SAVE : SL_LOAD, 0, page);
	}

	for (int d = 0; d < 2; d++)
	{
		for (int save = 0; save < 2; save++)
		{
			const char *page = save ? "menu_savegame" : "menu_loadgame";
			const sl_act_t act = save ? SL_SAVE : SL_LOAD;

			sl_begin(save ? SL_LEVEL : SL_PLAYER, d);
			sl_open(page, SL_SAVE1);

			/* any other key is a "no", and Esc leaves the page */
			sl_key(K_DEL);
			T_CHECK(!sl_shows(d));
			sl_key('n');
			T_CHECK(sl_shows(d));
			sl_key(K_DEL);
			sl_key(K_ESCAPE);
			T_CHECK(sl_shows(d));
			sl_key(K_ESCAPE);
			T_CHECK(M_GetActiveMenu() == NULL);
			sl_run();
			T_EQ_STR(sl_changed(0), "");
			T_EQ_STR(sl_changed(1), "");

			/* the delete is done with the key */
			sl_open(page, SL_SAVE1);
			sl_act(SL_DELETE);
			sl_done(__LINE__, SL_DELETE, d, page);
			T_CHECK(!sl_shows(d) && M_GetActiveMenu() != NULL);
			sl_make();
			M_ForceMenuOff();
			sl_open(page, SL_QUICK);
			sl_act(SL_DELETE);
			T_EQ_STR(sl_changed(d), "quick ");
			T_EQ_STR(sl_changed(!d), "");

			/* and the other choice with the line that it queues */
			sl_make();
			M_ForceMenuOff();
			sl_open(page, SL_SAVE1);
			sl_act(act);
			T_CHECK(M_GetActiveMenu() == NULL);
			T_EQ_STR(sl_changed(d), "");
			sl_run();
			sl_done(__LINE__, act, d, page);

			/* one that was on the screen before */
			sl_begin(save ? SL_LEVEL : SL_PLAYER, d);
			sl_at_once(__LINE__, page, SL_DELETE, d);
			sl_at_once(__LINE__, page, act, d);
			T_EQ_INT(sl_dir(), d);
		}
	}

	printf("slots end\n");
}

/* Without a change of the directory a delete, a load and a save do what they
   did, in the player's own directory and in a mod. */
TEST(menu_slots_work_without_a_change)
{
	sl_test(sl_no_change_child);
}

/* A server's text that brings a page of saved games up with no frame after it.
   %1$s is the page's command, %2$s that of the other page. The player's line
   comes first, and a frame shows what it opened. */
static const struct { const char *name, *first, *text; int key; } sl_unseen[] = {
	{"a server's line opens it", NULL, "%1$s\n", 0},
	{"one opens it anew over a question", "%1$s\n", "%1$s\n%1$s\n", K_DEL},
	{"one closes the page over it", "%1$s\n%2$s\n", "%2$s\n", 0},
	{"one opens it under a page that a frame shows", NULL, "%1$s\nmenu_main\n", K_ESCAPE},
};

/* The looks at a page that are not enough for a key, one after the other, and what brings the next one. */
static const char *const sl_looks[] = {"no frame", "one frame", "a frame after a turn that took a second",
	"a frame 250 ms after that", "the loading picture", "the first frame after it", "the second one"};

/* Goes on to the look i, true for one of those; then to the one that is enough. */
static qboolean
sl_look(int i)
{
	switch (i)
	{
		case 2:
			cls.realtime += 1000;
			break;
		case 3:
			cls.realtime += 250;
			break;
		case 4:
			/* SCR_BeginLoadingPlaque's frame, and what it says behind it; the picture then stands for a while */
			tm_Draw();
			tm_Covered();
			cls.realtime += 5000;
			break;
		case 6:
			cls.realtime += 5000;
			break;
		case 7:
			cls.realtime += 251;
			break;
	}

	if (i && i != 4)
	{
		tm_Draw();
	}

	return i < (int)ARRLEN(sl_looks);
}

/* act deletes, saves or loads nothing on the page on top, and leaves it open, before the player has seen it */
static qboolean
sl_waits(int line, const char *what, sl_act_t act)
{
	const int cursor = M_GetActiveMenu()->cursor;
	qboolean ok = true;

	for (int i = 0; sl_look(i); i++)
	{
		if (!ok)
		{
			continue;
		}

		sl_act(act);
		sl_run();
		ok = !sl_changed(0)[0] && !sl_changed(1)[0] && M_GetActiveMenu() && M_GetActiveMenu()->cursor == cursor;

		if (!ok)
		{
			t_fail(__FILE__, line, "%s: %s, and changed \"%s\" and \"%s\"%s", what, sl_looks[i],
				sl_changed(0), sl_changed(1), M_GetActiveMenu() ? "" : ", the page is gone");
		}
	}

	return ok;
}

static void
sl_unseen_child(void *arg)
{
	static const char *const rows[] = {"quick ", "save0 ", "save1 ", "save2 "};

	sl_start();

	/* the first page of all opens in the mod, and a server brings the directory of the start back */
	sl_begin(SL_SERVER, 1);
	sl_line("menu_loadgame\n");
	sl_change(SL_SERVER, 0, false);
	sl_run();
	T_EQ_INT(sl_dir(), 0);
	M_GetActiveMenu()->cursor = SL_SAVE1;
	sl_act(SL_DELETE);
	T_EQ_STR(sl_changed(0), "");
	T_EQ_STR(sl_changed(1), "");
	tm_Draw();
	sl_act(SL_DELETE);
	sl_done(__LINE__, SL_DELETE, 0, "the first page, after a frame");

	for (int i = 0; i < 4 * (int)ARRLEN(sl_unseen); i++)
	{
		const char *pages[] = {"menu_loadgame", "menu_savegame"}, *page = pages[i & 1], *other = pages[!(i & 1)];
		const char *first = sl_unseen[i / 4].first, *text = sl_unseen[i / 4].text;
		const int key = sl_unseen[i / 4].key;
		const sl_act_t act = (i & 2) ? SL_DELETE : (i & 1) ? SL_SAVE : SL_LOAD;
		char what[128];

		/* the page for saving needs a game here; for the other the server is on another computer */
		const qboolean here = (i & 1) || (first && strstr(first, "%2"));

		snprintf(what, sizeof(what), "%s, %s, %s", page, sl_unseen[i / 4].name, sl_acts[act]);
		sl_begin(here ? SL_LEVEL : SL_PLAYER, 0);
		cls.state = here ? cls.state : ca_connected;

		if (first)
		{
			sl_line(va(first, page, other));
			tm_Draw();
			M_GetActiveMenu()->cursor = SL_SAVE1;
		}

		if (key == K_DEL)
		{
			sl_key(K_DEL);
		}

		Cbuf_AddServerText(va(text, page, other));
		sl_run();
		T_REQUIRE(M_GetActiveMenu() != NULL);

		if (key == K_ESCAPE)
		{
			/* however long the other page was there, this one was not */
			tm_see();
			sl_key(K_ESCAPE);
		}

		M_GetActiveMenu()->cursor = SL_SAVE1;

		if (sl_waits(__LINE__, what, act))
		{
			T_CHECK(sl_shows(0));
			sl_act(act);
			sl_run();
			sl_done(__LINE__, act, 0, what);
		}
	}

	/* a config file of the player's that a server's change of the directory runs again */
	sl_begin(SL_PLAYER, 1);
	sl_open("menu_loadgame", SL_SAVE1);
	sl_begin(SL_SERVER, 0);
	t_write_file("data/t517mod/config.cfg", "menu_loadgame\n", 14);
	sl_change(SL_SERVER, 1, false);
	sl_run();
	Sys_Remove(va("%s/config.cfg", FS_Gamedir()));
	T_EQ_INT(sl_dir(), 1);
	sl_waits(__LINE__, "a config file", SL_DELETE);

	/* the directory changes there and back: with the page left open, or opened
	   anew by the player, which waits for a frame, or by the server, which waits as above */
	for (int i = 0; i < 2 * 3 * 2 * (int)ARRLEN(rows); i++)
	{
		const int d = i & 1, who = i / 2 % 3, save = i / 6 % 2, row = i / 12;
		const char *page = save ? "menu_savegame" : "menu_loadgame";

		sl_begin(save ? SL_LEVEL : SL_PLAYER, d);
		sl_open(page, row);
		cls.state = (save || who == 1) ? cls.state : ca_connected;

		for (int back = 0; back < 2; back++)
		{
			sl_change(save ? SL_LEVEL : who == 1 ? SL_PLAYER : SL_SERVER, back ? d : !d, false);

			if (who && !back)
			{
				(who == 1 ? Cbuf_AddText : Cbuf_AddServerText)(va("%s\n%s\n", page, page));
			}

			sl_run();
			T_EQ_INT(sl_dir(), back ? d : !d);
		}

		if (save)
		{
			/* what the levels' starts did */
			sl_note();
		}

		if (who == 1)
		{
			sl_act(SL_DELETE);
			T_EQ_STR(sl_changed(d), "");
			T_EQ_STR(sl_changed(!d), "");
			tm_Draw();
		}
		else if (who && !sl_waits(__LINE__, va("%s, there and back to %d, row %d", page, d, row), SL_DELETE))
		{
			continue;
		}

		sl_act(SL_DELETE);
		T_EQ_STR(sl_changed(d), (d || row < 3) ? rows[row] : "");
		T_EQ_STR(sl_changed(!d), "");
	}

	printf("slots end\n");
}

/* A page of saved games that a server's line brought up, and one that opened
   in another directory than the last frame showed, deletes, loads and saves
   nothing before the player has seen it, and then it does (FIX523). */
TEST(menu_slots_wait_until_they_are_seen)
{
	sl_test(sl_unseen_child);
}

/* what holds the client up in a turn, behind the server's text and before the frame */
enum { SL_NOTHING, SL_SOUND, SL_RENDERER };

/* The page for loading, opened by a server's line in turn 0, with Backspace
   and Enter in each turn: how long a picture of it had been on the screen
   when the turn before the one that deletes read the keys, for a key that
   acts was pressed after that. The real time goes on in a turn, and
   cls.realtime is what it was when the turn began (CL_Frame). A turn may
   draw two frames (eyes). */
static int
sl_turns(int what, int held_turn, int ms, int eyes)
{
	int now = cls.realtime, shown = -1, before = 0;

	sl_begin(SL_PLAYER, 0);
	cls.state = ca_connected;

	for (int turn = 0; turn < 100; turn++)
	{
		cls.realtime = now;

		if (turn)
		{
			M_GetActiveMenu()->cursor = SL_SAVE1;
			sl_key(K_BACKSPACE);
			sl_key(K_ENTER);

			if (sl_changed(0)[0])
			{
				return before - shown;
			}
		}
		else
		{
			Cbuf_AddServerText("menu_loadgame\n");
			sl_run();
		}

		before = now;

		if (what && turn == held_turn)
		{
			now += ms;

			if (what == SL_RENDERER)
			{
				tm_Covered();	/* VID_CheckChanges */
				shown = -1;
			}
		}

		for (int eye = 0; eye < eyes; eye++)
		{
			tm_Draw();
		}

		shown = (shown < 0) ? now : shown;
		now += 16;
	}

	return -1;
}

static void
sl_turns_child(void *arg)
{
	static const char *const names[] = {"nothing", "snd_restart", "vid_restart"};

	sl_start();

	for (int what = SL_NOTHING; what <= SL_RENDERER; what++)
	{
		for (int i = 0; i < 2 * 12; i++)
		{
			const int turn = i / 2, ms = sl_turns(what, turn, 1000, 1 + i % 2);

			/* with nothing in the way it is not much longer; while the sound starts the page is on the screen */
			if (ms <= 250 || (ms > 300 && (what != SL_SOUND || !turn)))
			{
				t_fail(__FILE__, __LINE__, "%s in turn %d: deleted by a key that may be from %d ms after the first picture",
					names[what], turn, ms);
			}
		}
	}

	printf("slots end\n");
}

/* A server's text can hold the client up between the page and its first
   frame, or between two frames: only the time counts in which the page was
   on the screen (FIX523). */
TEST(menu_slots_wait_is_time_on_the_screen)
{
	sl_test(sl_turns_child);
}

/* what a page gets, in place of its own function for keys */
static int sl_spied, sl_spied_key;

static const char *
sl_spy(menuframework_s *m, int key)
{
	sl_spied++;
	sl_spied_key = key;

	return NULL;
}

static char sl_names[1 << 16];
static void sl_flush(int target, char *text) { Q_strlcat(sl_names, text, sizeof(sl_names)); }

static void
sl_pages_child(void *arg)
{
	/* its command, the player's alias for that, and a cvar with it */
	static const char *const ways[] = {"%s\n", "t523\n", "vstr t523v\n"};
	static const int keys[] = {K_ENTER, K_MOUSE1, K_BTN_SOUTH, K_BACKSPACE, K_DOWNARROW, K_F13, 'y'};
	char some[1024];
	int pages = 0;

	tm_setup();
	sl_start();
	sl_begin(SL_LEVEL, 0);

	/* every command that opens a page, as the engine has them registered */
	some[0] = '\0';
	Com_BeginRedirect(1, some, sizeof(some), sl_flush);
	Cmd_ExecuteString("cmdlist");
	Com_EndRedirect();

	for (char *name = strtok(sl_names, "\n"); name; name = strtok(NULL, "\n"))
	{
		if (strncmp(name, "menu_", 5))
		{
			continue;
		}

		pages++;

		for (size_t way = 0; way < ARRLEN(ways); way++)
		{
			menuframework_s *m;

			M_ForceMenuOff();
			sl_line(va("alias t523 %s; set t523v %s\n", name, name));
			Cbuf_AddServerText(va(ways[way], name));
			sl_run();
			m = M_GetActiveMenu();

			if (!m)
			{
				t_fail(__FILE__, __LINE__, "%s opens no page here", name);
				break;
			}

			m->key = sl_spy;
			sl_spied = 0;

			for (int look = 0; sl_look(look); look++)
			{
				for (size_t i = 0; i < ARRLEN(keys); i++)
				{
					sl_key(keys[i]);
				}

				if (sl_spied)
				{
					t_fail(__FILE__, __LINE__, "%s, %s: %d keys with %s", name, ways[way], sl_spied, sl_looks[look]);
					sl_spied = 0;
				}
			}

			sl_key(K_ENTER);
			T_EQ_INT(sl_spied, 1);
			T_EQ_INT(sl_spied_key, K_ENTER);
		}

		/* the way out, with the page's own function, needs no frame; the search for servers has a message box to
		   close first */
		M_ForceMenuOff();
		Cbuf_AddServerText(va("%s\n", name));
		sl_run();
		T_CHECK(M_GetActiveMenu() != NULL);
		sl_key(K_BTN_EAST);

		if (!strcmp(name, "menu_joinserver"))
		{
			sl_key(K_BTN_EAST);
		}

		T_CHECK(M_GetActiveMenu() == NULL);
	}

	/* as many as M_Init registers, or more: with fewer the list is not read as a whole */
	T_CHECK(pages >= 23);

	/* the clock stands still, as in a server's line that draws frames, also in the next turn; then it goes on, goes
	   past the end of an int, or is set back: the wait ends each time */
	for (int i = 0; i < 3; i++)
	{
		M_ForceMenuOff();
		cls.realtime = (i == 1) ? INT_MAX - 100 : 100000;
		Cbuf_AddServerText("menu_main\n");
		sl_run();
		M_GetActiveMenu()->key = sl_spy;
		sl_spied = 0;

		for (int frame = 0; frame < 20; frame++)
		{
			cls.realtime += (frame == 10) ? 16 : 0;
			tm_Draw();
			sl_key(K_ENTER);
		}

		T_EQ_INT(sl_spied, 0);
		cls.realtime = (i == 0) ? cls.realtime + 251 : (i == 1) ? INT_MIN + 200 : 1000;
		tm_Draw();
		sl_key(K_ENTER);
		T_EQ_INT(sl_spied, 1);
	}

	cls.realtime = 100000;

	/* a wait for a button, which a server's line covers and uncovers: that ended it (FIX524), and the way out, which
	   is not bound, leaves the page */
	M_ForceMenuOff();
	sl_line("menu_buttons\n");
	tm_Draw();
	sl_key(K_ENTER);
	Cbuf_AddServerText("menu_main\nmenu_main\n");
	sl_run();
	T_CHECK(M_GetActiveMenu() != NULL);
	sl_key(K_BTN_EAST);
	T_EQ_INT(cmd_text.cursize, 0);
	T_CHECK(M_GetActiveMenu() == NULL);

	/* a tap beside the question before a delete is a "no", but not to one that is not on the screen */
	sl_open("menu_loadgame", SL_SAVE1);
	sl_key(K_DEL);
	Cbuf_AddServerText("menu_main\nmenu_main\n");
	sl_run();

	for (int look = 0; sl_look(look); look++)
	{
		M_Tap(-1, -1);
		T_CHECK(!sl_shows(0));
	}

	M_Tap(-1, -1);
	T_CHECK(sl_shows(0));

	/* what one Enter costs on the game page: the connection, and the autosave for a new game's, which a
	   client writes */
	Cvar_ForceSet("dedicated", "0");
	sl_begin(SL_PLAYER, 0);
	cls.state = ca_connected;
	sl_line("alias newgame map t517m\n");
	Cbuf_AddServerText("menu_game\n");
	sl_run();
	M_GetActiveMenu()->cursor = 0;

	if (sl_waits(__LINE__, "the game page", SL_LOAD))
	{
		T_EQ_INT(Com_ServerState(), 0);
		T_EQ_INT(cls.state, ca_connected);
		sl_key(K_ENTER);
		sl_run();
		T_EQ_STR(sl_changed(0), "save0 current ");
		T_EQ_INT(Com_ServerState(), ss_game);
	}

	M_ForceMenuOff();
	tm_teardown();
	printf("slots end\n");
}

/* No page of the menu that a server's line brought up takes a key but Esc
   before the player has seen it, and then it does (FIX523). */
TEST(menu_pages_wait_until_they_are_seen)
{
	sl_test(sl_pages_child);
}

/* as a `load` that ends a connection does: it queues, and the directory changes while it runs */
static void
sl_go(void)
{
	Cbuf_AddText("set t517_d 1\n");
	Cbuf_ExecuteText(EXEC_NOW, va("game \"%s\"", sl_dirs[1]));
}

static void
sl_buffer_child(void *arg)
{
	cbufline_t line;

	sl_start();

	/* A load that waits for a level to begin, and the directory changes in that
	   time, or once the level has begun; with other text around it. The one in
	   front is the longer, so that no half of the marks is enough. */
	for (int i = 0; i < 2; i++)
	{
		sl_begin(SL_PLAYER, 0);
		sl_open("menu_loadgame", SL_SAVE1);
		Cbuf_AddText(i ? "set t517_a a_second_word_that_is_longer_than_all_the_rest\n" :
			"set t517_a a_first_word_that_is_longer_than_all_the_rest\n");
		sl_act(SL_LOAD);
		Cbuf_AddText(i ? "set t517_b 2\n" : "set t517_b 1\n");

		Cbuf_CopyToDefer();

		if (i)
		{
			Cbuf_InsertFromDefer();
			Cbuf_InsertText(va("game \"%s\"\n", sl_dirs[1]));
		}
		else
		{
			Cbuf_AddText(va("game \"%s\"\n", sl_dirs[1]));
		}

		sl_run();
		T_EQ_INT(sl_dir(), 1);
		T_EQ_STR(sl_changed(0), "");
		T_EQ_STR(sl_changed(1), "");
		T_CHECK(!strncmp(Cvar_VariableString("t517_a"), i ? "a_second_" : "a_first_", 8));
		T_EQ_STR(Cvar_VariableString("t517_b"), i ? "2" : "1");
	}

	/* the mark is the line's, not that of what it queues */
	sl_begin(SL_PLAYER, 0);
	Cmd_AddCommand("t517_go", sl_go);
	line = Cbuf_BeginSlots();
	Cbuf_AddText("t517_go\n");
	Cbuf_EndKey(line);
	sl_run();
	T_EQ_INT(sl_dir(), 1);
	T_EQ_STR(Cvar_VariableString("t517_d"), "1");

	/* nor is it on the text after the key */
	Cbuf_AddText("set t517_e 1\n");
	Cbuf_DropSlots();
	sl_run();
	T_EQ_STR(Cvar_VariableString("t517_e"), "1");
	printf("slots end\n");
}

/* A change of the directory takes the choice of a game out of what waits, in
   both buffers, and nothing else. */
TEST(menu_slots_leave_the_other_lines)
{
	sl_test(sl_buffer_child);
}

/* the player's keys for a load, in the middle of a line: the client reads them in a server's "precache" */
static void
sl_keys(void)
{
	sl_act(SL_LOAD);
}

static void
sl_error(void)
{
	Com_Error(ERR_DROP, "t517");
}

/* how a load gets into the buffer, and what then happens to the run */
static const struct { const char *name, *text; qboolean server; } sl_runs[] = {
	{"a key in a server's line", "t517_keys\n", true},
	{"a key in the player's line", "t517_keys\n", false},
	{"a run that is stopped", "t517_keys; t517_loop\n", false},
	{"a run that ends in an error", "t517_keys; t517_error\n", false},
	{"a server's line that ends in an error", "t517_keys; t517_error\n", true},
};

static void
sl_runs_child(void *arg)
{
	sl_start();
	Cmd_AddCommand("t517_keys", sl_keys);
	Cmd_AddCommand("t517_error", sl_error);
	sl_line("alias t517_loop t517_loop\n");

	for (int i = 0; i < 2 * (int)ARRLEN(sl_runs); i++)
	{
		char what[128];

		snprintf(what, sizeof(what), "%s, %s", sl_runs[i / 2].name,
			(i & 1) ? "then another directory" : "and no change");
		sl_begin(SL_PLAYER, 0);
		sl_open("menu_loadgame", SL_SAVE1);
		Cbuf_NewFrame();

		if (sl_runs[i / 2].server)
		{
			Cbuf_AddServerText(sl_runs[i / 2].text);
		}
		else
		{
			Cbuf_AddText(sl_runs[i / 2].text);
		}

		/* the line alone: a `wait` holds back what the key queued */
		Cbuf_AddText("wait\n");

		if (YQ2_SETJMP(abortframe) == 0)
		{
			Cbuf_Execute();
		}

		t_rearm_abortframe();
		T_CHECK(M_GetActiveMenu() == NULL);

		if (sl_changed(0)[0])
		{
			t_fail(__FILE__, __LINE__, "%s: the load did not wait", what);
		}

		/* in front of the load */
		if (i & 1)
		{
			Cbuf_InsertText(va("game \"%s\"\n", sl_dirs[1]));
		}

		sl_run();
		T_EQ_INT(sl_dir(), i & 1);

		if (!(i & 1))
		{
			sl_done(__LINE__, SL_LOAD, 0, what);
		}
		else if (sl_changed(0)[0] || sl_changed(1)[0])
		{
			t_fail(__FILE__, __LINE__, "%s: changed \"%s\" and \"%s\"", what, sl_changed(0), sl_changed(1));
		}
	}

	/* an error in the key itself: the next text has no mark of it */
	sl_begin(SL_PLAYER, 0);

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cbuf_BeginSlots();
		sl_error();
	}

	t_rearm_abortframe();
	sl_line(va("game \"%s\"; set t517_f 1\n", sl_dirs[1]));
	T_EQ_INT(sl_dir(), 1);
	Cbuf_AddText("set t517_g 1\n");
	Cbuf_DropSlots();
	sl_run();
	T_EQ_STR(Cvar_VariableString("t517_f"), "1");
	T_EQ_STR(Cvar_VariableString("t517_g"), "1");
	printf("slots end\n");
}

/* What a key on the page queues is the player's, whatever line runs then, and
   is no text that this line started (FIX507): it is done if the run is
   stopped or ends in an error, but not in another directory. */
TEST(menu_slots_of_a_key_in_a_line)
{
	const char *out = sl_test(sl_runs_child);

	T_CHECK(strstr(out, "Stopped at \"t517_loop\"") != NULL);
	T_CHECK(strstr(out, "ERROR: t517") != NULL);
}

/* a load of the player's from the page, which waits */
static void
sl_load_waits(void)
{
	static const char own[] = "set t517_c 1\nwait\nset t517_c 2\n", mod[] = "set t517_m 1\n";

	sl_begin(SL_PLAYER, 0);
	t_write_file("data/baseq2/config.cfg", own, sizeof(own) - 1);
	t_write_file("data/t517mod/config.cfg", mod, sizeof(mod) - 1);
	sl_line("exec config.cfg\n");
	T_CHECK(Qcommon_ConfigMayBeWritten());
	sl_open("menu_loadgame", SL_SAVE1);
	Cbuf_AddText("set t517_h 1\n");
	sl_act(SL_LOAD);
}

static void
sl_config_child(void *arg)
{
	cbufline_t line;

	sl_start();

	/* the line of the page runs: what was loaded stays loaded, and what was not does not become it */
	for (int i = 0; i < 2; i++)
	{
		sl_load_waits();

		if (i)
		{
			Qcommon_ConfigNotLoaded();
		}

		sl_run();
		sl_done(__LINE__, SL_LOAD, 0, "a load behind a config.cfg");
		T_EQ_INT(Qcommon_ConfigMayBeWritten(), !i);
	}

	/* the file is loaded again in front of it: what waits before the line is none of a load's */
	sl_load_waits();
	Cbuf_InsertText("exec config.cfg\n");
	sl_run();
	sl_done(__LINE__, SL_LOAD, 0, "a config.cfg in front of a load");
	T_CHECK(Qcommon_ConfigMayBeWritten());

	/* a level began, so the line is in front of the rest of a file, which is
	   loaded again; and then the directory changes */
	sl_load_waits();
	Cbuf_CopyToDefer();
	Cbuf_AddText("exec config.cfg\n");
	cmd_wait = 0;
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("t517_c"), "1");
	Cbuf_InsertFromDefer();
	Cbuf_InsertText(va("exec config.cfg; game \"%s\"\n", sl_dirs[1]));
	sl_run();
	T_EQ_INT(sl_dir(), 1);
	T_EQ_STR(sl_changed(0), "");
	T_EQ_STR(sl_changed(1), "");

	/* a line of a page is in front of the end of a config.cfg, and the file is
	   loaded again in front of both: the line does not make it "not loaded" */
	sl_begin(SL_PLAYER, 0);
	t_write_file("data/baseq2/config.cfg", "wait\nset t517_c 2\n", 18);
	Cbuf_AddText("exec config.cfg\n");
	Cbuf_Execute();
	line = Cbuf_BeginSlots();
	Cbuf_InsertText("wait\n");
	Cbuf_EndKey(line);
	t_write_file("data/baseq2/config.cfg", "set t517_c 3\n", 13);
	Cbuf_InsertText("exec config.cfg\n");
	cmd_wait = 0;
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("t517_c"), "3");
	T_CHECK(Qcommon_ConfigMayBeWritten());
	sl_run();
	T_EQ_STR(Cvar_VariableString("t517_c"), "2");

	/* another file is loaded in front of the rest of this one, which has the
	   mark of a load then; the directory changes, and the rest still runs */
	sl_load_waits();
	Cbuf_InsertText("exec config.cfg\n");
	cmd_wait = 0;
	Cbuf_Execute();
	T_EQ_STR(Cvar_VariableString("t517_c"), "1");
	t_write_file("data/baseq2/config.cfg", "set t517_c 3\n", 13);
	Cbuf_InsertText(va("exec config.cfg; game \"%s\"\n", sl_dirs[1]));
	sl_run();
	T_EQ_INT(sl_dir(), 1);
	T_EQ_STR(Cvar_VariableString("t517_c"), "2");
	T_EQ_STR(Cvar_VariableString("t517_m"), "1");
	T_EQ_STR(sl_changed(0), "");
	T_EQ_STR(sl_changed(1), "");

	Sys_Remove(va("%s/config.cfg", FS_Gamedir()));
	Sys_Remove(va("%s/%s/config.cfg", sl_root, BASEDIRNAME));
	printf("slots end\n");
}

/* The mark of the page's line stands beside the two of a config.cfg's load
   (CBUF_SLOT). Neither is taken for the other: such a line loads and forgets
   no config.cfg, and a line of a load is not dropped with it (FIX491). */
TEST(menu_slots_are_no_config)
{
	sl_test(sl_config_child);
}

/* FIX580: "y" deletes the save that the page asks about and "n" keeps it, by one press, with text input on and off */
static void
sl_letters_child(void *arg)
{
	sl_start();

	for (int input = SL_KEY; input <= SL_KEY_AND_CHAR; input++)
	{
		for (int page = 0; page < 2; page++)
		{
			sl_input = input;
			sl_begin(page ? SL_LEVEL : SL_PLAYER, 0);
			sl_open(page ? "menu_savegame" : "menu_loadgame", SL_SAVE1);
			sl_key(K_DEL);
			T_CHECK(!sl_shows(0));
			sl_key('n');
			T_CHECK(sl_shows(0));
			T_EQ_STR(sl_changed(0), "");
			sl_key('y');
			T_CHECK(sl_shows(0));
			T_EQ_STR(sl_changed(0), "");
			sl_key(K_DEL);
			sl_key('y');
			T_EQ_STR(sl_changed(0), "save1 ");
			T_EQ_STR(sl_changed(1), "");
		}
	}

	printf("slots end\n");
}

TEST(menu_slots_a_letter_answers_with_and_without_text_input)
{
	sl_test(sl_letters_child);
}
