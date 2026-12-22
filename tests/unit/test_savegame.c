/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The stock game module's savegame reader (src/game/savegame/savegame.c)
 * on a save with changed values (FIX450). The engine loads the module that
 * ships (TEST_GAME, from the Makefile), plays a coop game on a small map
 * and saves it. Each case changes one value of that save: `load` refuses it
 * with a line, the game ends in the console, and the whole save loads next
 * in the same process. Each load runs in a forked child.
 *
 * And the names of a savegame (FIX1), in the same game: what `save` and `load`
 * take.
 *
 * =======================================================================
 */

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#include "test.h"
#include "../../src/game/header/local.h"
#include "../../src/game/savegame/savegame.h"

extern game_export_t *ge; /* sv_game.c */
qboolean SV_CopySaveGame(char *src, char *dst); /* sv_save.c */
void SV_WipeSavegame(char *savename); /* the same */
int t272_build_map(byte *buf, const char *ents, int axis); /* test_sv_levelname.c */
void t272_client_buffer(void); /* the same */

#define T450_RUNS 2 /* ss_game of server.h */

#ifdef __APPLE__
#define T450_LIB "game.dylib"
#else
#define T450_LIB "game.so"
#endif

/* a world, a player, and what the values below belong to: a team of doors,
   a team of items, texts, a light style, monsters and a wall that goes up
   after the save */
static const char t450_ents[] =
	"{\n\"classname\" \"worldspawn\"\n\"message\" \"t450\"\n\"nextmap\" \"t450\"\n}\n"
	"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n"
	"{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n\"team\" \"d\"\n\"spawnflags\" \"32\"\n}\n"
	"{\n\"classname\" \"func_door\"\n\"model\" \"*1\"\n\"team\" \"d\"\n}\n"
	"{\n\"classname\" \"item_health\"\n\"origin\" \"128 0 32\"\n\"team\" \"i\"\n}\n"
	"{\n\"classname\" \"weapon_shotgun\"\n\"origin\" \"128 64 32\"\n\"team\" \"i\"\n}\n"
	"{\n\"classname\" \"item_quad\"\n\"origin\" \"24 0 32\"\n}\n"
	"{\n\"classname\" \"monster_soldier\"\n\"origin\" \"-256 0 32\"\n\"target\" \"p\"\n}\n"
	"{\n\"classname\" \"monster_infantry\"\n\"origin\" \"-256 128 32\"\n\"deathtarget\" \"r\"\n}\n"
	"{\n\"classname\" \"path_corner\"\n\"origin\" \"-512 0 32\"\n\"targetname\" \"p\"\n}\n"
	"{\n\"classname\" \"light\"\n\"targetname\" \"l\"\n\"style\" \"33\"\n}\n"
	"{\n\"classname\" \"trigger_always\"\n\"target\" \"l\"\n\"delay\" \"1\"\n}\n"
	"{\n\"classname\" \"func_explosive\"\n\"model\" \"*1\"\n\"targetname\" \"r\"\n\"mass\" \"200\"\n}\n"
	"{\n\"classname\" \"trigger_always\"\n\"target\" \"r\"\n\"delay\" \"4\"\n}\n"
	"{\n\"classname\" \"target_string\"\n\"team\" \"s\"\n\"targetname\" \"c\"\n\"message\" \"12:34\"\n}\n"
	"{\n\"classname\" \"target_character\"\n\"model\" \"*1\"\n\"team\" \"s\"\n\"count\" \"2\"\n}\n"
	"{\n\"classname\" \"func_clock\"\n\"target\" \"c\"\n\"spawnflags\" \"1\"\n\"count\" \"60\"\n}\n"
	"{\n\"classname\" \"misc_explobox\"\n\"origin\" \"256 0 32\"\n}\n";

static const field_t t450_fields[] = {
	#include "../../src/game/savegame/tables/entfields.h"
};

/* Runs a console line as Qcommon_Frame does: a dropped game ends the line. */
static void
t450_exec(const char *cmd)
{
	static char line[512];

	Q_strlcpy(line, cmd, sizeof(line));

	if (YQ2_SETJMP(abortframe) == 0)
	{
		Cmd_ExecuteString(line);
	}

	t_rearm_abortframe();
}

/* A player connects and enters the level. */
static void
t450_join(void)
{
	char userinfo[MAX_INFO_STRING] = "\\name\\t450\\skin\\male/grunt";
	edict_t *ent = &ge->edicts[1];

	t272_client_buffer();
	T_CHECK(ge->ClientConnect(ent, userinfo));
	ge->ClientBegin(ent);
}

/* The next level, to which the player takes what they have. It is the same
   map, so the game also reads the level it has just left. */
static void
t450_next_level(void)
{
	t450_exec("gamemap t450");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	ge->ClientBegin(&ge->edicts[1]);
}

/* The player plays a second, dies, and plays on where they respawn, and uses
   the inventory and talks in both lives. */
static void
t450_play(void)
{
	edict_t *ent = &ge->edicts[1];
	usercmd_t cmd = {0};
	int i;

	for (i = 0; i < 30; i++)
	{
		if (i == 10)
		{
			ent->health = 0;
			ent->deadflag = DEAD_DEAD;
		}

		if ((i % 10) == 5)
		{
			Cmd_TokenizeString("invnext", false);
			ge->ClientCommand(ent);
			Cmd_TokenizeString("invuse", false);
			ge->ClientCommand(ent);
			Cmd_TokenizeString("say hi", false);
			ge->ClientCommand(ent);
		}

		cmd.msec = 100;
		cmd.buttons = (i & 1) ? BUTTON_ATTACK : 0;
		ge->ClientThink(ent, &cmd);
		ge->RunFrame();
	}
}

static void
t450_save_child(void *arg)
{
	Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_ForceSet("coop", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("singleplayer", "0");
	t450_exec("map t450");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
	t450_play();
	t450_exec("save t450ok");
	printf("t450 end\n");
}

/* `load t450bad`, then the whole save */
static void
t450_load_child(void *arg)
{
	t450_exec("load t450bad");
	printf("t450 state %d\n", Com_ServerState());

	if (Com_ServerState() == T450_RUNS)
	{
		/* whether a pointer of another process ends the game
		   depends on where the entities are */
		T_CHECK(ge->edicts[1].client->chase_target == NULL);
		t450_join();
		t450_play();
		t450_next_level();
		t450_play();

		/* a respawn replaces what the player had, so
		   go to the next level without one too */
		t450_exec("load t450bad");
		t450_join();
		t450_next_level();
		t450_play();
		printf("t450 played\n");
	}

	t450_exec("load t450ok");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
	t450_play();
	printf("t450 end\n");
}

/* The file being changed, as it is in the whole save. */
static byte *t450_buf;
static int t450_size;

static char *
t450_path(const char *slot, const char *file)
{
	return va("%s/save/%s/%s", FS_Gamedir(), slot, file);
}

static void
t450_read(const char *file)
{
	FILE *f = fopen(t450_path("t450ok", file), "rb");

	T_REQUIRE(f != NULL);
	fseek(f, 0, SEEK_END);
	t450_size = (int)ftell(f);
	rewind(f);
	t450_buf = realloc(t450_buf, t450_size);
	T_REQUIRE(t450_buf && (fread(t450_buf, t450_size, 1, f) == 1));
	fclose(f);
}

static int
t450_int(int at)
{
	int v;

	T_REQUIRE((at >= 0) && (at + (int)sizeof(v) <= t450_size));
	memcpy(&v, t450_buf + at, sizeof(v));
	return v;
}

/* Where the text of the field ofs of the entity at `at` is in the .sav, or
   the end of its texts, if it has no such field. */
static int
t450_text(int at, size_t ofs)
{
	int end = at + sizeof(int) + sizeof(edict_t);
	size_t i;

	for (i = 0; (i < ARRLEN(t450_fields)) && (t450_fields[i].ofs != ofs); i++)
	{
		const fieldtype_t type = t450_fields[i].type;

		if ((type == F_LSTRING) || (type == F_FUNCTION) || (type == F_MMOVE))
		{
			end += t450_int(at + sizeof(int) + (int)t450_fields[i].ofs);
		}
	}

	return end;
}

/* the entity after the one at `at`; 0 asks for the first one, the world */
static int
t450_next(int at)
{
	if (!at)
	{
		return sizeof(int) + sizeof(level_locals_t) +
			t450_int(sizeof(int) + LLOFS(changemap));
	}

	T_REQUIRE(t450_int(at) != -1);
	return t450_text(at, SIZE_MAX);
}

/* Where the .sav has the first entity whose field ofs, a link, an item or a
   text, is set. An entity starts with its number, -1 ends the file. */
static int
t450_with(size_t ofs)
{
	int at = t450_next(0);

	while (t450_int(at + sizeof(int) + ofs) <= 0)
	{
		at = t450_next(at);
	}

	return at;
}

/* Where the .sav has the first entity of a class. */
static int
t450_class(const char *name)
{
	int at = t450_next(0);

	while (strcmp((char *)t450_buf + t450_text(at, FOFS(classname)), name) != 0)
	{
		at = t450_next(at);
	}

	return at;
}

/* The number of the last item: the game gives the engine the name of each,
   and the engine saves its config strings in front of the .sv2. */
static int
t450_last_item(void)
{
	int i = MAX_ITEMS - 1;

	t450_read("t450.sv2");
	T_REQUIRE(t450_size > (CS_ITEMS + MAX_ITEMS) * MAX_QPATH);

	while ((i > 0) && !t450_buf[(CS_ITEMS + i) * MAX_QPATH])
	{
		i--;
	}

	return i;
}

/* the whole save with one int of a file changed, in the slot t450bad */
static void
t450_change(const char *file, int at, int value)
{
	const int whole = t450_int(at);
	FILE *f;

	T_REQUIRE(SV_CopySaveGame("t450ok", "t450bad"));
	f = fopen(t450_path("t450bad", file), "wb");
	T_REQUIRE(f != NULL);
	memcpy(t450_buf + at, &value, sizeof(value));
	T_CHECK(fwrite(t450_buf, t450_size, 1, f) == 1);
	memcpy(t450_buf + at, &whole, sizeof(whole));
	fclose(f);
}

/* Loads the changed save: refused with a line about what, or, when what is
   NULL, played as any other. The whole save then loads and plays. */
static void
t450_load(const char *name, int value, const char *what)
{
	char out[16384];
	const int status = t_expect_exit(t450_load_child, NULL, out, sizeof(out));
	const char *line = strstr(out, "Damaged savegame: ");
	const qboolean ok = what ? (line && strstr(line, what)) : !line;

	if ((status != 0) || !ok || !strstr(out, "t450 end") ||
		(!what != (strstr(out, "t450 played") != NULL)))
	{
		t_fail(__FILE__, __LINE__, "%s %d: exit status %d, %s, %s", name, value,
			status, line ? va("\"%.60s\"", line) : "not refused",
			strstr(out, "t450 end") ? "the whole save loads" :
			strstr(out, "t450 played") ? "ended after it" : "ended in it");
	}
}

/* The module, where the engine looks for it. A copy and not a link: another
   test writes a file of its own to that path. */
static void
t450_module(void)
{
	static byte buf[65536];
	FILE *in = fopen(TEST_GAME, "rb");
	FILE *out = fopen(va("%s/%s", FS_Gamedir(), T450_LIB), "wb");
	size_t n;

	T_REQUIRE((in != NULL) && (out != NULL));

	while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
	{
		T_CHECK(fwrite(buf, 1, n, out) == n);
	}

	fclose(in);
	T_CHECK(fclose(out) == 0);
}

/* The map, and the save every case starts from. */
static void
t450_save(void)
{
	static byte buf[8192];
	static char ents[4096], out[16384];
	char text[MAX_TOKEN_CHARS];
	int len;

	/* the longest text a map can give an entity */
	memset(text, 'x', sizeof(text) - 1);
	text[sizeof(text) - 1] = '\0';
	snprintf(ents, sizeof(ents), "%s{\n\"classname\" \"info_notnull\"\n\"message\" \"%s\"\n}\n",
		t450_ents, text);
	len = t272_build_map(buf, ents, 2);
	T_REQUIRE(len <= (int)sizeof(buf));
	t_write_file("data/baseq2/maps/t450.bsp", buf, len);

	t450_module();
	T_EQ_INT(t_expect_exit(t450_save_child, NULL, out, sizeof(out)), 0);
	T_REQUIRE(strstr(out, "t450 end") != NULL);
}

#define T450_CLIENT(field) ((int)(sizeof(savegameHeader_t) + sizeof(game_locals_t) + CLOFS(field)))

/* Each value of the two files that is a length, a count or an index, out of
   its range. */
TEST(savegame_changed_value_refused)
{
	const int lvl = sizeof(int), two = 2;
	int first, second, last, item;

	t450_save();
	item = t450_last_item();
	t450_read("game.ssv");

#define CLIENT(name, field, value, what) \
	do { t450_change("game.ssv", T450_CLIENT(field), (value)); \
		t450_load((name), (value), (what)); } while (0)

	CLIENT("pers.weapon", pers.weapon, item + 1, "pers.weapon");
	CLIENT("pers.weapon", pers.weapon, -2, "pers.weapon");
	CLIENT("selected_item", pers.selected_item, item + 1, "selected item");
	CLIENT("selected_item", pers.selected_item, -2, "selected item");
	CLIENT("coop selected_item", resp.coop_respawn.selected_item, item + 1, "selected item");
	CLIENT("coop selected_item", resp.coop_respawn.selected_item, -2, "selected item");

	/* these load and are played; the reader sets the last three again */
	CLIENT("pers.weapon", pers.weapon, -1, NULL);
	CLIENT("not a weapon", pers.weapon, item, NULL);
	CLIENT("coop weapon", resp.coop_respawn.weapon, -1, NULL);
	CLIENT("selected_item", pers.selected_item, -1, NULL);
	CLIENT("coop selected_item", resp.coop_respawn.selected_item, -1, NULL);
	CLIENT("chase_target", chase_target, 0x1000, NULL);
	CLIENT("flood_whenhead", flood_whenhead, -2000000000, NULL);
	CLIENT("ammo_index", ammo_index, -2000000000, NULL);
#undef CLIENT

	t450_read("t450.sav");

#define SAV(name, at, value, what) \
	do { t450_change("t450.sav", (at), (value)); \
		t450_load((name), (value), (what)); } while (0)

	SAV("level text", lvl + LLOFS(changemap), INT_MAX, "text length");
	SAV("level text", lvl + LLOFS(changemap), -1, "text length");
	SAV("sight_client", lvl + LLOFS(sight_client), 0, "sight_client");
	SAV("sight_client", lvl + LLOFS(sight_client), 3, "sight_client");
	SAV("sight_client", lvl + LLOFS(sight_client), -1, NULL);
	SAV("sound_entity", lvl + LLOFS(sound_entity), 1024, "sound_entity");
	SAV("body_que", lvl + LLOFS(body_que), -1, "body queue");
	SAV("body_que", lvl + LLOFS(body_que), 8, "body queue");
	SAV("body_que", lvl + LLOFS(body_que), 7, NULL);

#define ENT(name, field, value, what) \
	SAV(name, t450_with(FOFS(field)) + lvl + (int)FOFS(field), value, what)

	ENT("text", message, INT_MAX, "text length");
	ENT("text", message, MAX_TOKEN_CHARS + 1, "text length");
	ENT("function", think, 128, "name length");
	ENT("mmove", monsterinfo.currentmove, -1, "name length");
	ENT("link", teammaster, 1024, "teammaster");
	ENT("link", teammaster, -2, "teammaster");
	ENT("item", item, item + 1, "item");
	ENT("item", item, -2, "item");
	ENT("a ring", teamchain, t450_int(t450_with(FOFS(teamchain))), "teamchain");
	ENT("a ring", chain, t450_int(t450_with(FOFS(chain))), "chain");
#undef ENT

	/* a map may have these */
	SAV("mass", t450_class("func_explosive") + lvl + FOFS(mass), -100, NULL);
	SAV("sight_entity_framenum", lvl + LLOFS(sight_entity_framenum), INT_MAX, NULL);

	/* four letters of a name; the game does without a sight */
#define NAME(name, field, what) \
	SAV(name, t450_text(t450_with(FOFS(field)), FOFS(field)), 0x656e6f67, what)

	NAME("function", think, "not found in think");
	NAME("function", monsterinfo.run, "not found in mi_run");
	NAME("function", monsterinfo.sight, NULL);
	NAME("mmove", monsterinfo.currentmove, "mmove");
#undef NAME

	first = t450_next(0);
	second = t450_next(first);

	for (last = second; t450_int(t450_next(last)) != -1; )
	{
		last = t450_next(last);
	}

	SAV("no world", first, -1, "entity number");
	SAV("an entity twice", t450_next(second), t450_int(second), "entity number");
	SAV("entity number", last, 1024, "entity number");

	/* the player as entity 2, which nobody plays, so that 1 is free */
	T_REQUIRE(t450_int(t450_next(second)) > two);
	memcpy(t450_buf + second, &two, sizeof(two));
	SAV("no world", first, 1, "entity number");
#undef SAV

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* a name of n letters */
static const char *
t1_long(int n)
{
	static char name[256];

	memset(name, 'a', n);
	name[n] = '\0';
	return name;
}

static int
t1_count(const char *out, const char *what)
{
	int n;

	for (n = 0; (out = strstr(out, what)) != NULL; n++)
	{
		out += strlen(what);
	}

	return n;
}

/* names a new save can have; the longest is below */
static const char *const t1_new[] = {
	"quick", "my-save_1", "save7", "-", "_", "current1",
	"abcdefghijklmnopqrstuvwxyz0123456789",
	"ABCDEFGHIJKLMNOPQRSTUVWXYZ"
};

/* the ones it cannot: save/ itself, others that are no slot, what follows
   and what comes before the letters, the digits, '-' and '_' */
static const char *const t1_bad[] = {
	"", ".", "..", "../t1", "t1/b", "t1\\b", "t1..b", "t1 b", "t1.b", "\xc3\xa9",
	"@", "[", "`", "{", "/", ":", ",", "^", "t1 ", " t1"
};

/* names an earlier version let `save` write */
static const char *const t1_old[] = {
	"before boss", "\xc3\xa9t\xc3\xa9 1", "t1.b", ".t1", " ", "100% *?[a]:'", "$t1;x"
};

static void
t1_save(const char *name, qboolean taken)
{
	char path[MAX_OSPATH];

	Q_strlcpy(path, t450_path(name, "server.ssv"), sizeof(path));
	unlink(path);
	t450_exec(va("save \"%s\"", name));

	if ((access(path, F_OK) == 0) != taken)
	{
		t_fail(__FILE__, __LINE__, "save \"%s\": %s", name, taken ? "no save" : "written");
	}
}

/* spelling i of T1_SPELLINGS: a letter is a capital where i has its bit */
#define T1_SPELLINGS (1 << 7)

static const char *
t1_current(int i)
{
	static char name[] = "current";
	int k;

	for (k = 0; k < 7; k++)
	{
		name[k] = (i & (1 << k)) ? toupper(name[k]) : tolower(name[k]);
	}

	return name;
}

static void
t1_save_child(void *arg)
{
	size_t i;

	(void)arg;
	t450_exec("load t450ok");
	T_EQ_INT(Com_ServerState(), T450_RUNS);

	for (i = 0; i < ARRLEN(t1_new); i++)
	{
		t1_save(t1_new[i], true);
	}

	for (i = 0; i < ARRLEN(t1_bad); i++)
	{
		t1_save(t1_bad[i], false);
	}

	for (i = 0; i < T1_SPELLINGS; i++)
	{
		t1_save(t1_current(i), false);
	}

	t1_save(t1_long(MAX_QPATH - 1), true);
	t1_save(t1_long(MAX_QPATH), false);
	printf("t1 end\n");
}

/* `save` takes letters, digits, '_' and '-', and fewer than MAX_QPATH of
   them. It refuses any other name before it writes anything, and `current` in
   every spelling with a line of its own: where the volume ignores case, each
   is the slot that the next level writes over. */
TEST(savegame_new_name)
{
	static char out[65536];

	t450_save();
	T_EQ_INT(t_expect_exit(t1_save_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t1 end") != NULL);
	T_EQ_INT(t1_count(out, "Saving game..."), ARRLEN(t1_new) + 1);
	T_EQ_INT(t1_count(out, "Done."), ARRLEN(t1_new) + 1);
	T_EQ_INT(t1_count(out, "Not saved: a save's name has only letters, digits, "
		"'_' and '-', at most 63.\n"), ARRLEN(t1_bad) + 1);
	T_EQ_INT(t1_count(out, "Can't save to 'current'"), T1_SPELLINGS);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

static void
t1_load(const char *name)
{
	t450_exec("killserver");
	T_EQ_INT(Com_ServerState(), 0);
	t450_exec(va("load \"%s\"", name));

	if (Com_ServerState() != T450_RUNS)
	{
		t_fail(__FILE__, __LINE__, "load \"%s\": no game", name);
	}
}

/* an earlier version's `save`, whose last step was this copy, and a load */
static void
t1_old_save(const char *name)
{
	char slot[MAX_QPATH * 4];

	Q_strlcpy(slot, name, sizeof(slot));
	T_CHECK(SV_CopySaveGame("t450ok", slot));
	t1_load(slot);
}

static void
t1_load_child(void *arg)
{
	size_t i;

	(void)arg;

	/* one save in save/ itself, which has two names and is still there
	   after it was loaded */
	t1_old_save("");
	t1_load(".");
	t1_load("");
	SV_WipeSavegame("");

	for (i = 0; i < ARRLEN(t1_old); i++)
	{
		t1_old_save(t1_old[i]);
	}

	t1_old_save(t1_long(MAX_QPATH));
	t1_old_save(t1_long(255));

	if (Com_ServerState() == T450_RUNS)
	{
		t450_join();
		t450_play();
		printf("t1 end\n");
	}
}

/* A save that an earlier version made loads, also under a name that a new
   save cannot have. */
TEST(savegame_old_name)
{
	static char out[65536];

	t450_save();
	T_EQ_INT(t_expect_exit(t1_load_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t1 end") != NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}
