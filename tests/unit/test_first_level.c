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
 * FIX525: a level of the player's runs, the game directory changes to one in
 * which nobody has played, and a new game starts there. The autosave of its
 * first level is in the new directory and loads, and so does a save that the
 * player makes in that level; the game before is as it was. The menu, the
 * command buffer, `game`, `map`, `gamemap`, `save`, `load` and the files on
 * the disk are the engine's own; the game module only numbers its files.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/menu/header/qmenu.h"
/* both headers name a client_state_t, of which this file uses client.h's */
#define client_state_t sv_client_state_t
#include "../../src/server/header/server.h"
#undef client_state_t

#ifdef __APPLE__
#define FL_LIB "game.dylib"
#else
#define FL_LIB "game.so"
#endif

/* the path that dlopen answers with this binary, and the game that its
   GetGameAPI gives (test_sv_levelname.c) */
extern char t273_lib[MAX_OSPATH];
extern game_export_t *t273_ge;
int t272_build_map(byte *buf, const char *ents, int axis);

extern int cmd_wait;  /* src/common/cmdparser.c */
void tm_Init(void);   /* menu.c's, in test_menu_saved.c */

typedef struct
{
	const char *lines;  /* the player's, behind `game`; NULL: "apply" on the page of mods, then a new game */
	const char *file;   /* a file there, where the directory of the saves goes, or NULL */
} fl_row_t;

static const fl_row_t fl_rows[] = {
	{"map t525m\n", NULL},
	{"map *t525.cin+t525m\n", NULL},
	{"killserver\ngamemap t525m\n", NULL},
	{"killserver\ngamemap *t525m\n", NULL},
	{NULL, NULL},
	{"map t525m\n", "save"},
	{"map t525m\n", "save/current"},
	{"killserver\ngamemap t525m\n", "save"},
};
#define FL_ROWS ((int)ARRLEN(fl_rows))

/* the game before, in baseq2: its last level and its autosave */
static const char *const fl_before[] = {
	"save/current/server.ssv", "save/current/game.ssv", "save/current/old.sav", "save/current/old.sv2",
	"save/save0/server.ssv", "save/save0/game.ssv", "save/save0/old.sav", "save/save0/old.sv2"
};

/* each game.ssv has a number, by which a load is known */
static int fl_written, fl_loaded, fl_levels;

static void fl_void(void) { }
static void fl_spawn(const char *mapname, char *entities, const char *spawnpoint) { }
static void fl_read_level(const char *filename) { fl_levels++; }

static void
fl_write_game(const char *filename, qboolean autosave)
{
	FILE *f = fopen(filename, "wb");

	T_REQUIRE(f != NULL);
	fprintf(f, "%d", ++fl_written);
	fclose(f);
}

static void
fl_write_level(const char *filename)
{
	fl_write_game(filename, false);
	fl_written--;
}

static void
fl_read_game(const char *filename)
{
	FILE *f = fopen(filename, "rb");

	T_REQUIRE(f != NULL);
	T_EQ_INT(fscanf(f, "%d", &fl_loaded), 1);
	fclose(f);
}

static void
fl_start(void)
{
	static edict_t edicts[MAX_CLIENTS + 1];
	static gclient_t player;
	static game_export_t api;

	tm_Init();
	stub_client_cvars();
	Cvar_ForceSet("dedicated", "0"); /* a dedicated server writes no autosave */
	Cvar_ForceSet("singleplayer", "1");
	player.ps.stats[STAT_HEALTH] = 100;
	edicts[1].client = &player;
	api.apiversion = GAME_API_VERSION;
	api.Init = api.Shutdown = api.RunFrame = fl_void;
	api.SpawnEntities = fl_spawn;
	api.WriteGame = fl_write_game;
	api.WriteLevel = fl_write_level;
	api.ReadGame = fl_read_game;
	api.ReadLevel = fl_read_level;
	api.edicts = edicts;
	api.edict_size = sizeof(edict_t);
	api.num_edicts = api.max_edicts = MAX_CLIENTS + 1;
	t273_ge = &api;
	snprintf(t273_lib, sizeof(t273_lib), "%s/" FL_LIB, FS_Gamedir());
}

/* what waits runs, as two frames run it */
static void
fl_line(const char *text)
{
	Cbuf_AddText(text);

	for (int i = 0; i < 2; i++)
	{
		if (YQ2_SETJMP(abortframe) == 0)
		{
			cmd_wait = 0;
			Cbuf_Execute();
			Cbuf_InsertFromDefer();
		}

		t_rearm_abortframe();
	}
}

/* "apply" on the page of mods, and "easy" on the page of a new game */
static void
fl_new_game(const char *mod)
{
	const menulist_s *list;

	fl_line("menu_mods\n");
	T_REQUIRE(M_GetActiveMenu() != NULL);
	list = M_GetActiveMenu()->items[0];

	for (int i = 0; i < 64 && !strstr(list->itemnames[list->curvalue], mod); i++)
	{
		M_Keydown(K_RIGHTARROW);
	}

	M_Keydown(K_DOWNARROW);
	M_Keydown(K_ENTER);
	fl_line("menu_game\n");
	T_EQ_INT(Com_ServerState(), ss_dead);
	M_Keydown(K_ENTER);
	fl_line("");
}

/* The level is up in the mod's directory, no file of the game before has
   changed, and the last load read this game.ssv and so many levels. */
static void
fl_up(int line, int row, const char *mod, int game, int levels)
{
	const char *changed = "nothing";

	for (size_t i = 0; i < ARRLEN(fl_before); i++)
	{
		char path[MAX_OSPATH], text[8] = {0};
		FILE *f;

		snprintf(path, sizeof(path), "%s/data/baseq2/%s", t_tmpdir(), fl_before[i]);
		f = fopen(path, "rb");

		if (!f || fread(text, 1, sizeof(text) - 1, f) != 6 || strcmp(text, "before"))
		{
			changed = fl_before[i];
		}

		if (f)
		{
			fclose(f);
		}
	}

	if (Com_ServerState() != ss_game || strcmp(sv.name, "t525m") || strcmp(changed, "nothing") ||
		strcmp(strrchr(FS_Gamedir(), '/') + 1, mod) || fl_loaded != game || fl_levels != levels)
	{
		t_fail(__FILE__, line, "row %d: state %d, level \"%s\" in %s, changed: %s, game.ssv %d of %d, %d levels of %d",
			row, Com_ServerState(), sv.name, FS_Gamedir(), changed, fl_loaded, game, fl_levels, levels);
	}
}

static void
fl_child(void *arg)
{
	/* the page lists a directory with a pak, which has a file */
	static const struct { dpackheader_t head; dpackfile_t file; } pak = {
		{IDPAKHEADER, sizeof(dpackheader_t), sizeof(dpackfile_t)}, {"t525.txt", 0, 1}
	};

	fl_start();
	fl_line("alias newgame \"map *t525.cin+t525m\"\n");

	for (int row = 0; row < FL_ROWS; row++)
	{
		const fl_row_t *r = &fl_rows[row];
		char mod[16];
		int autosave;

		snprintf(mod, sizeof(mod), "t525mod%d", row);
		t_write_file(va("data/%s/t525.pak", mod), &pak, sizeof(pak));

		if (r->file)
		{
			t_write_file(va("data/%s/%s", mod, r->file), "", 0);

			/* an older game's autosave there */
			if (strcmp(r->file, "save"))
			{
				t_write_file(va("data/%s/save/save0/server.ssv", mod), "older", 5);
			}
		}

		fl_line("killserver\n");
		fl_line("game \"\"\n");
		fl_line("map t525m\n");
		T_EQ_INT(Com_ServerState(), ss_game);

		for (size_t i = 0; i < ARRLEN(fl_before); i++)
		{
			t_write_file(va("data/baseq2/%s", fl_before[i]), "before", 6);
		}

		fl_written = fl_loaded = fl_levels = 0;
		printf("row %d\n", row);

		if (r->lines)
		{
			fl_line(va("game %s\n%s", mod, r->lines));
		}
		else
		{
			fl_new_game(mod);
		}

		if (Com_ServerState() == ss_cinematic)
		{
			SV_Nextserver();
			fl_line("");
		}

		autosave = fl_written;
		fl_up(__LINE__, row, mod, 0, 0);

		if (r->file)
		{
			/* none in the place of an older one, which stays (FIX554) */
			struct stat st;
			const int size = stat(va("%s/save/save0/server.ssv", FS_Gamedir()), &st) ? -1 : (int)st.st_size;

			T_EQ_INT(size, strcmp(r->file, "save") ? 5 : -1);
			continue;
		}

		/* the autosave, and a save of the player's in that level */
		T_CHECK(autosave > 0);
		fl_line("save t525\n");
		fl_line("load save0\n");
		fl_up(__LINE__, row, mod, autosave, 0);
		fl_line("load t525\n");
		fl_up(__LINE__, row, mod, autosave + 1, 1);
	}

	printf("row %d\n", FL_ROWS);
}

TEST(first_level_in_a_new_directory_is_saved)
{
	static byte map[4096];
	static char out[1 << 17];
	const int len = t272_build_map(map, "{\n\"classname\" \"worldspawn\"\n}\n", 0);

	t_write_file("data/baseq2/maps/t525m.bsp", map, len);
	t_write_file("data/baseq2/" FL_LIB, "x", 1);
	T_EQ_INT(t_expect_exit(fl_child, NULL, out, sizeof(out)), 0);
	Sys_Remove(va("%s/data/baseq2/" FL_LIB, t_tmpdir()));

	for (int row = 0; row < FL_ROWS; row++)
	{
		const char *from = strstr(out, va("row %d\n", row)), *to = strstr(out, va("row %d\n", row + 1));
		const char *said = from ? strstr(from, "Cannot make the save directory: nothing is saved.") : NULL;

		T_REQUIRE(from && to);

		if ((said && said < to) != (fl_rows[row].file != NULL))
		{
			t_fail(__FILE__, __LINE__, "row %d: %s", row, said && said < to ? "it says that nothing is saved" : "nothing is said");
		}
	}
}

/* The page of mods: one whose game library is for another system stays in the
   list, with the reason under it, and "apply" starts nothing (FIX542). */
static void
fl_mods_child(void *arg)
{
	static const struct { dpackheader_t head; dpackfile_t file; } pak = {
		{IDPAKHEADER, sizeof(dpackheader_t), sizeof(dpackfile_t)}, {"t542.txt", 0, 1}
	};
	static const struct { const char *name, *library; qboolean starts; } mods[] = {
		{"t542dll", "gamex86.dll", false}, {"t542data", NULL, true}, {"t542lib", FL_LIB, true}
	};

	for (int i = 0; i < ARRLEN(mods); i++)
	{
		t_write_file(va("t542/%s/a.pak", mods[i].name), &pak, sizeof(pak));

		if (mods[i].library)
		{
			t_write_file(va("t542/%s/%s", mods[i].name, mods[i].library), "", 0);
		}
	}

	/* data of their own: the page lists 32 mods, and the suite makes more */
	FS_ShutdownFilesystem();
	Com_sprintf(datadir, sizeof(datadir), "%s/t542", t_tmpdir());
	FS_InitFilesystem();
	fl_start();

	for (int i = 0; i < ARRLEN(mods); i++)
	{
		const char *reason = mods[i].starts ? "" : "needs a game library this download lacks";
		const menuframework_s *menu;
		const menulist_s *list;
		const menucommon_s *apply;

		fl_line("game \"\"\n");
		M_ForceMenuOff();	/* the page of the row before; opened twice it closes */
		fl_line("menu_mods\n");
		menu = M_GetActiveMenu();
		T_REQUIRE(menu != NULL);
		list = menu->items[0];
		apply = menu->items[1];

		if (menu->cursor)
		{
			M_Keydown(K_UPARROW);	/* where the row before left it */
		}

		for (int k = 0; k < 64 && !strstr(list->itemnames[list->curvalue], mods[i].name); k++)
		{
			M_Keydown(K_RIGHTARROW);
		}

		T_CHECK(strstr(list->itemnames[list->curvalue], mods[i].name) != NULL);
		T_EQ_STR(menu->statusbar, reason);
		T_EQ_INT((apply->flags & QMF_GRAYED) != 0, !mods[i].starts);
		M_Keydown(K_DOWNARROW);
		M_Keydown(K_ENTER);
		fl_line("");
		T_EQ_STR(Cvar_VariableString("game"), mods[i].starts ? mods[i].name : "");
		T_EQ_INT(M_GetActiveMenu() == menu, !mods[i].starts);
	}

	/* the console's command is as it was */
	fl_line("game t542dll\n");
	T_EQ_STR(Cvar_VariableString("game"), "t542dll");
}

TEST(mods_page_names_a_missing_library)
{
	char out[8192];

	if (t_expect_exit(fl_mods_child, NULL, out, sizeof(out)) != 0)
	{
		t_fail(__FILE__, __LINE__, "%s", out);
	}
}
