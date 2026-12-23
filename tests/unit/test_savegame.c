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
 * in the same process. Each load runs in a forked child. The next seven
 * tests are about values that are each in range and do not fit together,
 * out of a save, a map or a link that leads to nothing, about those of a
 * long game, which are as they were, about an error in the middle of a use
 * and about where the players of a coop game start (FIX472).
 *
 * And the names of a savegame (FIX1), in the same game: what `save` and `load`
 * take.
 *
 * =======================================================================
 */

#include <ctype.h>
#include <dlfcn.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#include "test.h"
#include "../../src/game/header/local.h"
#include "../../src/game/savegame/savegame.h"

extern game_export_t *ge; /* sv_game.c */
qboolean SV_CopySaveGame(char *src, char *dst); /* sv_save.c */
void SV_WipeSavegame(char *savename); /* the same */
void SV_LinkEdict(edict_t *ent); /* sv_world.c */
void SV_UnlinkEdict(edict_t *ent);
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

/* The turret fires in the next frame, and each part of it hits the player. */
static void
t472_turret(edict_t *player)
{
	int i;

	for (i = 1; i < ge->num_edicts; i++)
	{
		edict_t *ent = &ge->edicts[i];

		if (ent->inuse && ent->classname && (strncmp(ent->classname, "turret_b", 8) == 0))
		{
			ent->spawnflags |= 65536;
			ent->blocked(ent, player);
		}
	}
}

/* What holds for the values of every game (FIX472): an entity is where the
   server can say it is, what is on a team, a door and a part of a turret have
   a master, and the two noises of a player are their own. */
static void
t472_fits(void)
{
	const edict_t *ent = ge->edicts, *noise = ge->edicts[1].mynoise;
	int i, j;

	for (i = 0; i < ge->num_edicts; i++, ent++)
	{
		for (j = 0; ent->inuse && (j < 3); j++)
		{
			T_CHECK(fabs(ent->s.origin[j]) <= (1 << 30));
			T_CHECK(fabs(ent->s.angles[j]) <= 2147483648.0);
			T_CHECK(fabs(ent->move_origin[j]) <= (1 << 30));
			T_CHECK(fabs(ent->movedir[j]) <= (1 << 30));
		}

		if (ent->inuse && !ent->teammaster)
		{
			T_CHECK(!ent->team && (strncmp(ent->classname, "turret_b", 8) != 0) &&
				(strncmp(ent->classname, "func_door", 9) != 0));
		}
		else if (ent->inuse)
		{
			T_CHECK(ent->teammaster->teammaster == ent->teammaster);
		}
	}

	T_CHECK(!noise || ((noise->owner == &ge->edicts[1]) &&
		(strcmp(noise->classname, "player_noise") == 0)));
	T_CHECK(!noise || (noise != ge->edicts[1].mynoise2));
}

/* The player plays a second, dies, and plays on where they respawn, and uses
   the inventory and talks in both lives. */
static void
t450_play(void)
{
	edict_t *ent = &ge->edicts[1];
	usercmd_t cmd = {0};
	int i;

	t472_turret(ent);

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

	t472_fits();
}

/* A coop game on the map. */
static void
t450_start(void)
{
	Cvar_FullSet("maxclients", "2", CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_ForceSet("coop", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("singleplayer", "0");
	t450_exec("map t450");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
}

static void
t450_save_child(void *arg)
{
	t450_start();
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

/* Where the .sav has the entity of a targetname. */
static int
t472_name(const char *name)
{
	int at = t450_next(0);

	while ((t450_int(at + sizeof(int) + (int)FOFS(targetname)) <= 0) ||
			strcmp((char *)t450_buf + t450_text(at, FOFS(targetname)), name))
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

static void
t450_map(const char *ents)
{
	static byte buf[16384];
	const int len = t272_build_map(buf, ents, 2);

	T_REQUIRE(len <= (int)sizeof(buf));
	t_write_file("data/baseq2/maps/t450.bsp", buf, len);
}

/* The map, and the save every case starts from. */
static void
t450_save(const char *more)
{
	static char ents[8192], out[16384];
	char text[MAX_TOKEN_CHARS];

	/* the longest text a map can give an entity */
	memset(text, 'x', sizeof(text) - 1);
	text[sizeof(text) - 1] = '\0';
	snprintf(ents, sizeof(ents), "%s%s{\n\"classname\" \"info_notnull\"\n\"message\" \"%s\"\n}\n",
		t450_ents, more, text);
	t450_map(ents);
	t450_module();
	T_EQ_INT(t_expect_exit(t450_save_child, NULL, out, sizeof(out)), 0);
	T_REQUIRE(strstr(out, "t450 end") != NULL);
}

#define T450_CLIENT(field) ((int)(sizeof(savegameHeader_t) + sizeof(game_locals_t) + offsetof(gclient_t, field)))

/* Each value of the two files that is a length, a count or an index, out of
   its range. */
TEST(savegame_changed_value_refused)
{
	const int lvl = sizeof(int), two = 2;
	int door;
	int first, second, last, item;

	t450_save("");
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

	/* the second door leads to itself, so the first one's way does not come back to it */
	for (door = t450_next(0); t450_int(door) !=
			t450_int(t450_with(FOFS(teamchain)) + lvl + (int)FOFS(teamchain)); )
	{
		door = t450_next(door);
	}

	SAV("a ring behind the first", door + lvl + (int)FOFS(teamchain), t450_int(door), "has no end");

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

/* a turret with its driver, something to be hurt by the blast of the wall,
   and a weapon that stays in a coop game, where the player is */
#define T472_TURRET \
	"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n\"team\" \"t\"\n\"targetname\" \"b\"\n\"target\" \"m\"\n}\n" \
	"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n\"team\" \"t\"\n}\n" \
	"{\n\"classname\" \"info_notnull\"\n\"origin\" \"0 0 60\"\n\"targetname\" \"m\"\n}\n"
#define T472_DRIVER \
	"{\n\"classname\" \"turret_driver\"\n\"origin\" \"-200 -200 32\"\n\"target\" \"b\"\n}\n"

/* the same, and a door, none of them on a team */
#define T472_LONE \
	"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n\"targetname\" \"b\"\n\"target\" \"m\"\n}\n" \
	"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n}\n" T472_DRIVER \
	"{\n\"classname\" \"func_door_rotating\"\n\"model\" \"*1\"\n\"distance\" \"90\"\n}\n"

static const char t472_ents[] = T472_TURRET T472_DRIVER
	"{\n\"classname\" \"trigger_always\"\n\"target\" \"x\"\n\"delay\" \"4\"\n}\n"
	"{\n\"classname\" \"func_explosive\"\n\"model\" \"*1\"\n\"targetname\" \"x\"\n\"dmg\" \"200\"\n}\n"
	"{\n\"classname\" \"item_adrenaline\"\n\"origin\" \"-60 60 32\"\n}\n"
	"{\n\"classname\" \"weapon_machinegun\"\n\"origin\" \"24 0 32\"\n}\n";

/* the bits of a float, for a field of a save */
static int
t472_bits(float f)
{
	int v;

	memcpy(&v, &f, sizeof(v));
	return v;
}

/* The whole save in the slot t450bad, but the entity at `at` thinks with the
   function of this name next. */
static void
t472_think(int at, const char *name)
{
	const int field = at + (int)sizeof(int) + (int)FOFS(think);
	const int text = t450_text(at, FOFS(think));
	const int whole = t450_int(field), rest = text + whole;
	const int len = (int)strlen(name) + 1;
	FILE *f;

	T_REQUIRE(whole > 0);
	T_REQUIRE(SV_CopySaveGame("t450ok", "t450bad"));
	f = fopen(t450_path("t450bad", "t450.sav"), "wb");
	T_REQUIRE(f != NULL);
	memcpy(t450_buf + field, &len, sizeof(len));
	T_CHECK(fwrite(t450_buf, text, 1, f) == 1);
	T_CHECK(fwrite(name, len, 1, f) == 1);
	T_CHECK(fwrite(t450_buf + rest, t450_size - rest, 1, f) == 1);
	memcpy(t450_buf + field, &whole, sizeof(whole));
	fclose(f);
}

/* Values of a save that are each in range. */
TEST(savegame_values_that_do_not_fit)
{
	const int lvl = sizeof(int);
	const float bad[] = {1e30f, -INFINITY, NAN}, one = 1;
	int i, impact;

	t450_save(t472_ents);
	t450_read("t450.sav");

#define ENT(name, field, value, what) \
	do { const int to_ = (value); \
		t450_change("t450.sav", t450_class(name) + lvl + (int)offsetof(edict_t, field), to_); \
		t450_load(name " " #field, to_, (what)); } while (0)
#define NUMBER(name) t450_int(t450_class(name))

	/* it can be hurt and cannot die */
	ENT("item_adrenaline", takedamage, DAMAGE_YES, NULL);

	/* the noise of a player that is something else, or not theirs */
	ENT("player", mynoise, 0, NULL);
	ENT("player", mynoise, NUMBER("item_adrenaline"), NULL);
	ENT("player_noise", owner, -1, NULL);

	/* the second noise of a player is gone, or is the first one, too */
	for (impact = t450_class("player_noise"); t450_int(impact) !=
			t450_int(t450_class("player") + lvl + (int)FOFS(mynoise2)); )
	{
		impact = t450_next(impact);
	}

	t450_change("t450.sav", impact + lvl + (int)FOFS(owner), -1);
	t450_load("the second player_noise's owner", -1, NULL);
	ENT("player", mynoise2, t450_int(t450_class("player") + lvl + (int)FOFS(mynoise)), NULL);
	ENT("player", mynoise, t450_int(impact), NULL);

	/* a team that goes on in something else, or in nothing */
	ENT("func_door", teamchain, 1000, NULL);
	ENT("func_door", teammaster, 1000, NULL);
	ENT("func_door", teammaster, NUMBER("light"), NULL);
	ENT("turret_breach", teammaster, -1, NULL);
	ENT("item_health", teammaster, -1, NULL);

	/* the two links of an item that drops to the floor become one */
	ENT("item_health", teamchain, t450_int(t450_with(FOFS(chain)) + lvl + (int)FOFS(chain)),
		"a teamchain and a chain");
	ENT("weapon_shotgun", teamchain, NUMBER("item_health"), "has no end");

	/* an item of no kind */
	ENT("weapon_machinegun", item, -1, NULL);

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		const int v = t472_bits(bad[i]);

		ENT("turret_breach", s.angles[YAW], v, NULL);
		ENT("turret_breach", move_angles[YAW], v, NULL);
		ENT("turret_breach", avelocity[YAW], v, NULL);
		ENT("item_adrenaline", s.origin[0], v, NULL);
		ENT("turret_driver", s.old_origin[2], v, NULL);
		ENT("turret_driver", move_origin[0], v, NULL);
		ENT("light", movedir[2], v, NULL);
		ENT("light", s.angles[ROLL], v, NULL);
		ENT("monster_soldier", ideal_yaw, v, NULL);
		ENT("monster_soldier", yaw_speed, v, NULL);
		ENT("player", s.origin[1], v, NULL);
		ENT("player", maxs[2], v, NULL);
		ENT("player", velocity[2], v, NULL);
	}

	/* a little more than an old game can give an item */
	ENT("light", s.angles[ROLL], t472_bits(3e9f), NULL);
#undef NUMBER

	/* what the player sees; only a sanitizer minds these */
	memcpy(t450_buf + lvl + offsetof(level_locals_t, intermissiontime), &one, sizeof(one));

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		t450_change("t450.sav", lvl + (int)offsetof(level_locals_t, intermission_origin), t472_bits(bad[i]));
		t450_load("intermission_origin", t472_bits(bad[i]), NULL);
		t450_change("t450.sav", lvl + (int)offsetof(level_locals_t, intermission_angle), t472_bits(bad[i]));
		t450_load("intermission_angle", t472_bits(bad[i]), NULL);
	}

	t450_read("game.ssv");

#define CLIENT(field, value) \
	do { t450_change("game.ssv", T450_CLIENT(field), t472_bits(value)); \
		t450_load(#field, t472_bits(value), NULL); } while (0)

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		CLIENT(ps.viewangles, bad[i]);
		CLIENT(ps.blend, bad[i]);
		CLIENT(kick_angles, bad[i]);
		CLIENT(v_angle, bad[i]);
		CLIENT(bobtime, bad[i]);
		CLIENT(enviro_framenum, bad[i]);
	}
#undef CLIENT

	/* a train goes to where a monster would, and stops there: in a corner
	   with a wait, in the last one, and in a point of combat */
	t450_save("{\n\"classname\" \"func_train\"\n\"model\" \"*1\"\n\"target\" \"v\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"v\"\n\"target\" \"w\"\n\"origin\" \"0 0 500\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"w\"\n\"target\" \"v\"\n\"origin\" \"0 0 600\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"wait\"\n\"wait\" \"1\"\n\"origin\" \"9 9 550\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"last\"\n\"origin\" \"9 9 550\"\n}\n"
		"{\n\"classname\" \"point_combat\"\n\"targetname\" \"hold\"\n\"spawnflags\" \"1\"\n\"origin\" \"9 9 550\"\n}\n");
	t450_read("t450.sav");
	ENT("func_train", movetarget, t450_int(t472_name("wait")), NULL);
	ENT("func_train", movetarget, t450_int(t472_name("last")), NULL);
	ENT("func_train", movetarget, t450_int(t472_name("hold")), NULL);

	/* what is on no team is its own master; and an item that was dropped
	   less than a second before the save, which has an owner and the bit
	   that a turret shoots at */
	t450_save(T472_LONE
		"{\n\"classname\" \"misc_insane\"\n\"origin\" \"-200 200 32\"\n\"spawnflags\" \"16\"\n"
		"\"item\" \"item_silencer\"\n}\n"
		"{\n\"classname\" \"target_explosion\"\n\"origin\" \"-200 200 40\"\n\"targetname\" \"k\"\n"
		"\"dmg\" \"200\"\n}\n"
		"{\n\"classname\" \"trigger_always\"\n\"target\" \"k\"\n\"delay\" \"2.6\"\n}\n");
	t450_read("t450.sav");
	ENT("turret_breach", teammaster, -1, NULL);
	ENT("turret_base", teammaster, -1, NULL);
	ENT("func_door_rotating", teammaster, -1, NULL);
	t472_think(t450_class("item_silencer"), "turret_breach_finish_init");
	t450_load("item_silencer's think", 0, NULL);
#undef ENT

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* Each driver of a turret still thinks, and is on one team. */
static void
t472_drivers(void)
{
	const edict_t *ent, *part;
	float next;
	int i;

	for (i = 1; i < ge->num_edicts; i++)
	{
		ent = &ge->edicts[i];

		if (!ent->inuse || !ent->classname || strcmp(ent->classname, "turret_driver") || (ent->health <= 0))
		{
			continue;
		}

		for (part = ent->teammaster; part && (part != ent); part = part->teamchain)
		{
		}

		T_CHECK(part == ent);
		next = ent->nextthink;
		ge->RunFrame();
		T_CHECK(ent->nextthink > next);
	}
}

static edict_t *
t472_named(const char *name)
{
	int i;

	for (i = 1; i < ge->num_edicts; i++)
	{
		edict_t *ent = &ge->edicts[i];

		if (ent->inuse && ent->targetname && (strcmp(ent->targetname, name) == 0))
		{
			return ent;
		}
	}

	return NULL;
}

/* The team of a turret is these, in this order, and the first one leads. */
static qboolean
t472_team(const char *breach, const char *want)
{
	const edict_t *first = t472_named(breach)->teammaster, *ent;
	char is[256] = "";

	for (ent = first; ent && (strlen(is) < 200); ent = ent->teamchain)
	{
		T_CHECK(ent->teammaster == first);
		T_CHECK(!(ent->flags & FL_TEAMSLAVE) == (ent == first));
		snprintf(is + strlen(is), sizeof(is) - strlen(is), "%s ", ent->inuse ? ent->classname : "free");
	}

	T_EQ_STR(is, want);
	return strcmp(is, want) == 0;
}

/* Two turrets, b and c, each with a driver. That of b dies: the other one
   thinks and shoots on, and stays where it is, as the player does. */
static void
t472_two_drivers_child(void *arg)
{
	edict_t *player, *ent, *driver[2] = {NULL, NULL};
	int i, frame, shots = 0;
	vec3_t at;

	t450_start();
	player = &ge->edicts[1];
	player->flags |= FL_GODMODE;
	player->light_level = 128;

	for (frame = 0; frame < 50; frame++)
	{
		ge->RunFrame();
	}

	for (i = 1; i < ge->num_edicts; i++)
	{
		ent = &ge->edicts[i];

		if (ent->inuse && (strcmp(ent->classname, "turret_driver") == 0))
		{
			driver[strcmp(ent->target, "b") != 0] = ent;
		}
	}

	T_REQUIRE(driver[0] && driver[1]);
	t472_team("b", "turret_breach turret_base turret_driver ");
	t472_team("c", "turret_breach turret_base turret_driver ");
	T_CHECK(driver[0]->teammaster == t472_named("b")->teammaster);
	T_CHECK(driver[1]->teammaster == t472_named("c")->teammaster);
	VectorCopy(driver[1]->s.origin, at);
	driver[0]->health = 0;
	driver[0]->die(driver[0], player, player, 200, driver[0]->s.origin);

	/* the head of the dead one is gone after 20 seconds at most */
	for (frame = 0; (frame < 300) && t472_team("b", "turret_breach turret_base ") &&
			t472_team("c", "turret_breach turret_base turret_driver "); frame++)
	{
		const float next = driver[1]->nextthink;

		ge->RunFrame();
		T_CHECK(driver[1]->nextthink > next);
		T_CHECK(VectorCompare(driver[1]->s.origin, at));

		for (i = 1; i < ge->num_edicts; i++)
		{
			ent = &ge->edicts[i];
			shots += ent->inuse && (ent->owner == driver[1]) && (strcmp(ent->classname, "rocket") == 0);
		}
	}

	T_CHECK(!driver[0]->inuse || (driver[0]->health <= 0));
	T_CHECK(shots > 0);
	printf("t450 end\n");
}

static void
t472_map_child(void *arg)
{
	t450_start();
	t450_play();
	t472_drivers();
	printf("t450 end\n");
}

static char t472_out[65536];

static int
t472_count(const char *words)
{
	const char *at = t472_out;
	int n = 0;

	while ((at = strstr(at, words)) != NULL)
	{
		at += strlen(words);
		n++;
	}

	return n;
}

/* Runs child on a map of these entities. The game says what, or, when what
   is NULL, nothing about a circle or a range. */
static void
t472_run(const char *name, const char *ents, const char *what, void (*child)(void *))
{
	static char text[8192];
	const char *out = t472_out;
	int status;

	snprintf(text, sizeof(text), "{\n\"classname\" \"worldspawn\"\n}\n"
		"%s%s", strstr(ents, "info_player_start") ? "" :
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n", ents);
	t450_map(text);
	status = t_expect_exit(child, (void *)name, t472_out, sizeof(t472_out));

	if ((status != 0) || !strstr(out, "t450 end") || (what ? !strstr(out, what) :
		(strstr(out, "without an end") || strstr(out, "out of range"))))
	{
		t_fail(__FILE__, __LINE__, "%s: exit status %d, %s: %s", name, status,
			strstr(out, "t450 end") ? "played, with other words" : "not played",
			(strlen(out) > 300) ? out + strlen(out) - 300 : out);
	}
}

static void
t472_map(const char *name, const char *ents, const char *what)
{
	t472_run(name, ents, what, t472_map_child);
}

/* a turret and a driver for it, each on a team */
#define T472_GUN(team, name) \
	"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n\"team\" \"" team "\"\n" \
	"\"targetname\" \"" name "\"\n\"target\" \"m" name "\"\n}\n" \
	"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n\"team\" \"" team "\"\n}\n" \
	"{\n\"classname\" \"info_notnull\"\n\"origin\" \"0 0 60\"\n\"targetname\" \"m" name "\"\n}\n"
#define T472_SEAT(origin, target, team) \
	"{\n\"classname\" \"turret_driver\"\n\"origin\" \"" origin "\"\n\"target\" \"" target "\"\n" \
	"\"team\" \"" team "\"\n}\n"

#define T472_FIRE(target, delay) \
	"{\n\"classname\" \"trigger_always\"\n\"target\" \"" target "\"\n\"delay\" \"" delay "\"\n}\n"
#define T472_RELAY(name, target) \
	"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"" name "\"\n\"target\" \"" target "\"\n}\n"

/* The same out of a map, which the save's reader does not see. */
TEST(map_values_that_do_not_fit)
{
	static char ents[8192];
	int i, len;

	t450_module();

	/* and what is used after it does what it did */
	t472_map("a circle", T472_FIRE("a", "1") T472_RELAY("a", "b") T472_RELAY("b", "a")
		T472_FIRE("c", "2") T472_RELAY("c", "c"), "without an end");
	T_CHECK(t472_count("used itself") == 1);

	/* what is said in the circle does not fill the console */
	t472_map("a circle that speaks", T472_FIRE("a", "1") T472_RELAY("a", "a")
		T472_RELAY("a", "b") T472_RELAY("b", "a"), "without an end");
	T_CHECK(t472_count("without an end") == 1);
	T_CHECK((t472_count("used itself") > 0) && (t472_count("used itself") < 20));

	/* 2^30 uses and no circle */
	len = snprintf(ents, sizeof(ents), "%s", T472_FIRE("a0", "1"));

	for (i = 0; i < 60; i++)
	{
		len += snprintf(ents + len, sizeof(ents) - len, "{\n\"classname\" \"trigger_relay\"\n"
				"\"targetname\" \"a%d\"\n\"target\" \"a%d\"\n}\n", i / 2, i / 2 + 1);
	}

	t472_map("too many ways", ents, "without an end");

	/* these come back: the counter ends one, a delay the other */
	t472_map("a circle with a counter", T472_FIRE("a", "1") T472_FIRE("a", "2") T472_RELAY("a", "b")
		"{\n\"classname\" \"trigger_counter\"\n\"targetname\" \"b\"\n\"target\" \"a\"\n}\n", NULL);
	t472_map("a circle with a delay", T472_FIRE("a", "1") T472_RELAY("a", "b")
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"b\"\n\"target\" \"a\"\n\"delay\" \"0.2\"\n}\n",
		NULL);

	/* its deathtarget hurts it again, before it is dead */
	t472_map("a circle over a death", T472_FIRE("k", "1")
		"{\n\"classname\" \"monster_infantry\"\n\"origin\" \"-200 0 32\"\n\"deathtarget\" \"k\"\n}\n"
		"{\n\"classname\" \"target_explosion\"\n\"origin\" \"-200 0 40\"\n\"targetname\" \"k\"\n"
		"\"dmg\" \"900\"\n}\n", "without an end");

	t472_map("a turret", T472_TURRET T472_DRIVER, NULL);
	t472_map("a driver with a place to go to", T472_TURRET
		"{\n\"classname\" \"turret_driver\"\n\"origin\" \"-200 -200 32\"\n\"target\" \"b\"\n"
		"\"combattarget\" \"m\"\n}\n{\n\"classname\" \"info_notnull\"\n\"targetname\" \"m\"\n}\n", NULL);
	t472_map("the angle of a turret", "{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n"
		"\"team\" \"t\"\n\"angles\" \"0 1e30 0\"\n}\n", "out of range");
	t472_map("a turret of one part, and nothing at its muzzle",
		T472_LONE, NULL);
	t472_map("a driver on the team of the turret", T472_TURRET
		"{\n\"classname\" \"turret_driver\"\n\"origin\" \"-200 -200 32\"\n\"target\" \"b\"\n\"team\" \"t\"\n}\n",
		NULL);
	t472_map("a driver in front of the turret on its team",
		"{\n\"classname\" \"turret_driver\"\n\"origin\" \"-200 -200 32\"\n\"target\" \"b\"\n\"team\" \"t\"\n}\n"
		T472_TURRET, NULL);
	t472_map("a driver on a team of its own", T472_TURRET
		"{\n\"classname\" \"turret_driver\"\n\"origin\" \"-200 -200 32\"\n\"target\" \"b\"\n\"team\" \"x\"\n}\n",
		NULL);
	t472_map("two drivers, each on the team of the other's turret",
		T472_GUN("t", "b") T472_SEAT("-200 -200 32", "c", "t")
		T472_GUN("u", "c") T472_SEAT("-200 200 32", "b", "u"), NULL);
	t472_run("the same, and one of them dies",
		T472_GUN("t", "b") T472_SEAT("-200 -200 32", "c", "t")
		T472_GUN("u", "c") T472_SEAT("-200 200 32", "b", "u"), NULL, t472_two_drivers_child);
	t472_run("two drivers on a team of their own, and the first one dies",
		T472_GUN("t", "b") T472_SEAT("-200 -200 32", "b", "x")
		T472_GUN("u", "c") T472_SEAT("-200 200 32", "c", "x"), NULL, t472_two_drivers_child);
	t472_run("two drivers on a team of their own, and the second one dies",
		T472_GUN("t", "b") T472_SEAT("-200 -200 32", "c", "x")
		T472_GUN("u", "c") T472_SEAT("-200 200 32", "b", "x"), NULL, t472_two_drivers_child);
	/* what stood between a driver and its turret is gone before they are
	   linked: the muzzle of a breach in front of them, or a part that a
	   timer removes, in the first frame, or the driver is linked already */
	t472_map("a driver whose team lost a muzzle",
		"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n\"team\" \"x\"\n\"target\" \"n\"\n}\n"
		T472_SEAT("-200 -200 32", "b", "t")
		"{\n\"classname\" \"info_notnull\"\n\"targetname\" \"n\"\n\"team\" \"t\"\n}\n" T472_TURRET, NULL);
	t472_map("a driver whose team lost a base",
		"{\n\"classname\" \"func_timer\"\n\"spawnflags\" \"1\"\n\"pausetime\" \"-1\"\n\"wait\" \"0.1\"\n"
		"\"killtarget\" \"k\"\n}\n" T472_SEAT("-200 -200 32", "b", "t")
		"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n\"team\" \"t\"\n\"targetname\" \"k\"\n}\n"
		T472_TURRET, NULL);
	t472_map("a breach that is its own muzzle",
		"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n\"team\" \"t\"\n"
		"\"targetname\" \"b\"\n\"target\" \"b\"\n}\n"
		"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n\"team\" \"t\"\n}\n" T472_DRIVER, NULL);
	t472_map("a bomb without its ship", T472_FIRE("a", "1")
		"{\n\"classname\" \"misc_viper_bomb\"\n\"origin\" \"-300 0 100\"\n\"targetname\" \"a\"\n}\n", NULL);
	t472_map("a driver of itself",
		"{\n\"classname\" \"turret_driver\"\n\"targetname\" \"b\"\n\"target\" \"b\"\n\"team\" \"x\"\n}\n",
		"needs a turret_breach");
	t472_map("a driver of nothing", T472_DRIVER, "needs a turret_breach");
	t472_map("a driver of something else", T472_DRIVER
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"b\"\n}\n", "needs a turret_breach");

	t472_map("positions", "{\n\"classname\" \"item_health\"\n\"origin\" \"nan 1e30 -inf\"\n}\n"
		"{\n\"classname\" \"info_player_coop\"\n\"origin\" \"1e30 0 32\"\n\"angle\" \"1e30\"\n}\n",
		"out of range");
	t472_map("the start", "{\n\"classname\" \"info_player_start\"\n\"origin\" \"1e30 0 32\"\n}\n",
		"out of range");
	t472_map("a volume", "{\n\"classname\" \"target_speaker\"\n\"noise\" \"a\"\n\"volume\" \"nan\"\n"
		"\"attenuation\" \"nan\"\n\"targetname\" \"a\"\n}\n" T472_FIRE("a", "1"), NULL);
	t472_map("a speed", "{\n\"classname\" \"func_rotating\"\n\"model\" \"*1\"\n\"speed\" \"1e30\"\n"
		"\"spawnflags\" \"1\"\n}\n", NULL);

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* What is called "s" was there, and its own targets remove it, or those of
   what it touches or kills. Nothing goes on with the free slot: it has no
   work, and what comes into it has nothing of what was there before. */
static void
t472_gone_child(void *arg)
{
	edict_t *player, *ent;
	usercmd_t cmd = {0};
	int i, frame, next = 0;

	t450_start();
	player = &ge->edicts[1];
	player->flags |= FL_GODMODE | FL_NOTARGET;
	T_CHECK(t472_named("s") != NULL);
	cmd.msec = 100;

	for (frame = 0; frame < 100; frame++)
	{
		ge->ClientThink(player, &cmd);
		ge->RunFrame();

		/* the first dead of an infight dies by one hit */
		if ((frame == 5) && ((ent = t472_named("victim")) != NULL) && t472_named("s"))
		{
			ent->health = 1;
			t472_named("s")->enemy = t472_named("s")->goalentity = ent;
			t472_named("s")->monsterinfo.run(t472_named("s"));
		}

		/* it moves as it looks around, and does not wait for that here */
		if ((frame == 20) && ((ent = t472_named("s")) != NULL) && (strcmp(ent->classname, "monster_infantry") == 0))
		{
			ent->monsterinfo.idle(ent);
		}

		for (i = 3; i < ge->num_edicts; i++)
		{
			ent = &ge->edicts[i];
			T_CHECK(ent->inuse || (!ent->think && !ent->touch && !ent->use && !ent->nextthink));
			T_CHECK(ent->inuse || (!ent->gravity && !ent->movetarget && !ent->monsterinfo.pausetime));

			if (ent->inuse && (strcmp(ent->classname, "info_notnull") == 0))
			{
				T_CHECK(!ent->target && !ent->delay && !ent->spawnflags && !ent->think);
				next++;
			}
		}
	}

	if (t472_named("s") || (t472_named("n") && !next))
	{
		t_fail(__FILE__, __LINE__, "%s: %s", (const char *)arg,
			t472_named("s") ? "it is still there" : "nothing came after it");
	}

	T_CHECK(!t472_named("walker") || t472_named("walker")->movetarget);

	printf("t450 end\n");
}

/* fires once, and removes or uses what is named */
#define T472_KILLER(name, kills) \
	"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"" name "\"\n\"killtarget\" \"" kills "\"\n}\n"
/* what is of this class and removes itself as it uses its targets */
#define T472_SELF(class, more) \
	"{\n\"classname\" \"" class "\"\n\"targetname\" \"s\"\n\"killtarget\" \"s\"\n" more "}\n"
/* something comes into the lowest free slot after 3 seconds */
#define T472_NEXT T472_FIRE("n", "3") \
	"{\n\"classname\" \"target_spawner\"\n\"targetname\" \"n\"\n\"target\" \"info_notnull\"\n}\n"
#define T472_CORNER(name, origin, more) \
	"{\n\"classname\" \"path_corner\"\n\"targetname\" \"" name "\"\n\"origin\" \"" origin "\"\n" more "}\n"
#define T472_WALKER(class) \
	"{\n\"classname\" \"" class "\"\n\"targetname\" \"s\"\n\"target\" \"p\"\n\"origin\" \"-256 0 32\"\n}\n"
#define T472_TRAIN(more) \
	"{\n\"classname\" \"func_train\"\n\"model\" \"*1\"\n\"target\" \"v\"\n" more "}\n"

/* Targets that remove what uses them, or who set them off (FIX472). */
TEST(map_targets_that_remove_their_user)
{
	const char *cut = "entity was removed while using";

	t450_module();

	/* who comes to a corner is gone: at its last one, where it waits, and by a blast */
	t472_run("the last corner removes a soldier", T472_WALKER("monster_soldier")
		T472_CORNER("p", "-216 0 32", "\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n"), NULL, t472_gone_child);
	t472_run("a corner to wait at removes a soldier", T472_WALKER("monster_soldier")
		T472_CORNER("p", "-216 0 32", "\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n\"target\" \"q\"\n\"wait\" \"1\"\n")
		T472_CORNER("q", "-216 200 32", "\"target\" \"p\"\n"), NULL, t472_gone_child);
	t472_run("a corner blows up a flyer", T472_WALKER("monster_flyer")
		T472_CORNER("p", "-216 0 32", "\"pathtarget\" \"x\"\n")
		"{\n\"classname\" \"target_explosion\"\n\"targetname\" \"x\"\n\"dmg\" \"900\"\n"
		"\"origin\" \"-216 0 32\"\n}\n", NULL, t472_gone_child);

	/* it is in these triggers, too, whichever comes first */
#define T472_LIGHT "{\n\"classname\" \"trigger_gravity\"\n\"model\" \"*1\"\n\"origin\" \"-216 0 32\"\n\"gravity\" \"2\"\n}\n"
	t472_run("a corner between two triggers", T472_LIGHT T472_WALKER("monster_soldier")
		T472_CORNER("p", "-216 0 32", "\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n") T472_LIGHT,
		NULL, t472_gone_child);
#undef T472_LIGHT

	/* a monster that stands takes a small step into a trigger */
	t472_run("a trigger removes an infantry that stands",
		"{\n\"classname\" \"monster_infantry\"\n\"targetname\" \"s\"\n\"origin\" \"-256 0 32\"\n}\n"
		"{\n\"classname\" \"trigger_multiple\"\n\"model\" \"*1\"\n\"origin\" \"-256 0 32\"\n\"spawnflags\" \"5\"\n"
		"\"targetname\" \"on\"\n\"killtarget\" \"s\"\n}\n" T472_FIRE("on", "1"), NULL, t472_gone_child);

	/* whom a berserker kills takes the berserker away */
	t472_run("the death of the victim removes the berserker",
		"{\n\"classname\" \"monster_berserk\"\n\"targetname\" \"s\"\n\"origin\" \"-256 0 32\"\n}\n"
		"{\n\"classname\" \"monster_gunner\"\n\"targetname\" \"victim\"\n\"origin\" \"-206 0 32\"\n"
		"\"deathtarget\" \"r\"\n}\n" T472_KILLER("r", "s"), NULL, t472_gone_child);

	/* an item, in a coop game, by itself and by another; and something comes into its place at once */
#define T472_ITEM(more) "{\n\"classname\" \"item_adrenaline\"\n\"targetname\" \"s\"\n\"origin\" \"0 0 32\"\n" more "}\n"
	t472_run("an item that removes itself", T472_ITEM("\"killtarget\" \"s\"\n"), cut, t472_gone_child);
	t472_run("an item that a relay removes", T472_ITEM("\"target\" \"r\"\n") T472_KILLER("r", "s"),
		cut, t472_gone_child);
	t472_run("an item in whose place something comes", T472_ITEM("\"target\" \"r\"\n")
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n\"killtarget\" \"s\"\n\"target\" \"n\"\n}\n"
		"{\n\"classname\" \"target_spawner\"\n\"targetname\" \"n\"\n\"target\" \"info_notnull\"\n}\n",
		NULL, t472_gone_child);
#undef T472_ITEM

	/* what goes on with itself after the use */
	t472_run("a button", T472_FIRE("s", "1") T472_SELF("func_button", "\"model\" \"*1\"\n"),
		cut, t472_gone_child);
	t472_run("a trigger", T472_FIRE("s", "1") T472_SELF("trigger_multiple", "\"model\" \"*1\"\n\"spawnflags\" \"2\"\n"),
		cut, t472_gone_child);
	t472_run("a timer", T472_SELF("func_timer", "\"spawnflags\" \"1\"\n"), cut, t472_gone_child);
	t472_run("a clock",
		T472_SELF("func_clock", "\"target\" \"c\"\n\"spawnflags\" \"2\"\n\"count\" \"1\"\n\"pathtarget\" \"x\"\n")
		"{\n\"classname\" \"target_string\"\n\"team\" \"s\"\n\"targetname\" \"c\"\n\"message\" \"0\"\n}\n",
		cut, t472_gone_child);
	t472_run("a bomb", T472_FIRE("s", "1") T472_SELF("misc_viper_bomb", "\"origin\" \"-300 0 100\"\n")
		"{\n\"classname\" \"misc_viper\"\n\"target\" \"v\"\n\"targetname\" \"viper\"\n}\n"
		T472_CORNER("v", "0 0 500", ""), cut, t472_gone_child);

	/* what only frees itself then */
	t472_run("a secret", T472_FIRE("s", "1") T472_SELF("target_secret", ""), cut, t472_gone_child);
	t472_run("a wall that goes up", T472_FIRE("s", "1") T472_SELF("func_explosive", "\"model\" \"*1\"\n\"dmg\" \"9\"\n"),
		cut, t472_gone_child);

	/* what comes into the free slot finds nothing in it; and a soldier goes on */
	t472_run("the corner of a soldier", T472_CORNER("s", "-216 0 32",
		"\"target\" \"q\"\n\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n")
		"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"walker\"\n\"target\" \"s\"\n\"origin\" \"-256 0 32\"\n}\n"
		T472_CORNER("q", "-216 200 32", "\"target\" \"r\"\n") T472_CORNER("r", "-216 0 32", "\"target\" \"q\"\n")
		T472_NEXT, cut, t472_gone_child);
	t472_run("a blast", T472_SELF("target_explosion", "\"delay\" \"0.5\"\n") T472_FIRE("s", "1") T472_NEXT,
		cut, t472_gone_child);
	t472_run("the corner of a train", T472_CORNER("s", "0 0 -600",
		"\"target\" \"v\"\n\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n")
		T472_CORNER("v", "0 0 -500", "\"target\" \"s\"\n") T472_TRAIN("") T472_NEXT, cut, t472_gone_child);
	t472_run("a train with two corners in one place", T472_TRAIN("\"targetname\" \"s\"\n\"spawnflags\" \"1\"\n")
		T472_CORNER("v", "0 0 -500", "\"target\" \"u\"\n") T472_CORNER("u", "0 0 -600", "\"target\" \"w\"\n")
		T472_CORNER("w", "0 0 -600", "\"target\" \"v\"\n\"pathtarget\" \"x\"\n\"killtarget\" \"s\"\n") T472_NEXT,
		NULL, t472_gone_child);

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

static edict_t *
t472_find(const char *name)
{
	int i;

	/* what a failure ended after */
	fprintf(stderr, "t472 %s\n", name);

	for (i = 1; i < ge->num_edicts; i++)
	{
		edict_t *ent = &ge->edicts[i];

		if (ent->inuse && ent->classname && (strcmp(ent->classname, name) == 0))
		{
			return ent;
		}
	}

	exit(4);
}

/* The blade turns as if nothing bounded its angle, bit for bit, and the light
   stays where it is. */
static void
t472_turn(int frames)
{
	const edict_t *blade = t472_find("func_rotating"), *light = t472_find("light");
	const float at = light->s.origin[2];
	float angle = blade->s.angles[YAW];

	while (frames--)
	{
		ge->RunFrame();
		angle += blade->speed * 0.1f;
		T_CHECK(memcmp(&blade->s.angles[YAW], &angle, sizeof(angle)) == 0);
		T_CHECK(memcmp(&light->s.origin[2], &at, sizeof(at)) == 0);
	}
}

static void
t472_day_child(void *arg)
{
	/* as fast as something falls, and the fastest blade of a stock map */
	const float fell = -2080.0f * 86400, turned = 600.0f * 86400, most = 1 << 30;
	/* randk() * 45, the yaw of an item that a monster dropped before 2020 */
	const float dropped = -2147483648.0f;

	t450_start();
	t472_find("item_health")->s.angles[YAW] = dropped;
	t472_find("light")->s.origin[2] = fell;
	t472_find("func_rotating")->s.angles[YAW] = turned;
	t472_turn(10);

	t450_exec("save t450ok");
	t450_exec("load t450ok");
	t450_join();
	T_CHECK(t472_find("light")->s.origin[2] == fell);
	T_CHECK(t472_find("item_health")->s.angles[YAW] == dropped);
	T_CHECK(t472_find("func_rotating")->s.angles[YAW] > turned);
	t472_turn(10);

	/* for the longest time: a float this large has no room for the step */
	t472_find("func_rotating")->s.angles[YAW] = most - 128;
	t472_turn(10);
	T_CHECK(t472_find("func_rotating")->s.angles[YAW] == most);
	t472_find("func_rotating")->s.angles[YAW] = -most;
	t472_turn(1);
	T_CHECK(t472_find("item_health")->s.angles[YAW] == dropped);
	printf("t450 end\n");
}

/* A level that is open for a day and more, and the largest angle that a save
   of an older module holds (FIX472). */
TEST(game_open_for_days)
{
	static char out[16384];

	t450_map("{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n"
		"{\n\"classname\" \"light\"\n\"targetname\" \"l\"\n\"style\" \"33\"\n}\n"
		"{\n\"classname\" \"item_health\"\n\"origin\" \"128 0 32\"\n}\n"
		"{\n\"classname\" \"func_rotating\"\n\"model\" \"*1\"\n\"origin\" \"0 0 -2000\"\n"
		"\"speed\" \"600\"\n\"spawnflags\" \"1\"\n}\n");
	t450_module();

	if ((t_expect_exit(t472_day_child, NULL, out, sizeof(out)) != 0) || !strstr(out, "t450 end"))
	{
		t_fail(__FILE__, __LINE__, "%s", (strlen(out) > 400) ? out + strlen(out) - 400 : out);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* What G_FreeEdict does to a monster in the middle of its frame. */
static void
t472_take(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	if (other->svflags & SVF_MONSTER)
	{
		SV_UnlinkEdict(other);
		memset(other, 0, sizeof(*other));
	}
}

static void
t472_take_step(edict_t *self, float dist)
{
	t472_take(NULL, self, NULL, NULL);
}

static int t472_after;

static void
t472_count_after(edict_t *self)
{
	t472_after++;
}

/* Each link that a save can take away, and what the game does with it then. */
static void
t472_links_child(void *arg)
{
	static mframe_t frames[] = {{t472_take_step, 0, t472_count_after}};
	static mmove_t gone = {0, 0, frames, NULL};
	edict_t *player, *ent, *noise, *monster;
	usercmd_t cmd = {0};
	int i;

	t450_start();
	player = &ge->edicts[1];

	/* a barrel that says it is a monster: it has no run and no pain */
	ent = t472_find("misc_explobox");
	ent->svflags |= SVF_MONSTER;
	ent->health = ent->max_health = 1000;
	t472_find("turret_breach")->owner = player;
	t472_find("turret_breach")->blocked(t472_find("turret_breach"), ent);
	T_CHECK(ent->health < 1000);

	/* the parts of a turret without a team, too, can be blocked */
	for (i = 1; i < ge->num_edicts; i++)
	{
		if (ge->edicts[i].inuse && ge->edicts[i].blocked)
		{
			ent->health = 1000;
			ge->edicts[i].blocked(&ge->edicts[i], ent);
		}
	}

	/* it can be hurt, by a door, and cannot die */
	ent->die = NULL;
	ent->health = 1;
	t472_find("func_door")->blocked(t472_find("func_door"), ent);

	/* something takes a monster away while it runs to the player */
	monster = t472_find("monster_infantry");
	ent = t472_find("weapon_machinegun");

	for (i = 0; i < 5; i++)
	{
		ge->RunFrame();
	}

	VectorSet(ent->mins, -999, -999, -999);
	VectorSet(ent->maxs, 999, 999, 999);
	ent->touch = t472_take;
	SV_LinkEdict(ent);

	for (i = 0; monster->inuse && (i < 50); i++)
	{
		monster->enemy = player;
		monster->monsterinfo.aiflags = 0;
		monster->monsterinfo.run(monster);
		monster->think(monster);
	}

	T_CHECK(!monster->inuse);
	ent->touch = NULL;

	/* a monster hears a noise whose owner a medic took */
	cmd.msec = 100;
	cmd.buttons = BUTTON_ATTACK;

	for (i = 0; i < 20; i++)
	{
		ge->ClientThink(player, &cmd);
		ge->RunFrame();
	}

	monster = t472_find("monster_soldier");
	noise = t472_find("player_noise");

	for (i = 0; i < 10; i++)
	{
		noise->owner = NULL;
		player->mynoise2->owner = NULL;
		monster->monsterinfo.stand(monster);
		monster->enemy = NULL;
		monster->think(monster);
		cmd.buttons ^= BUTTON_ATTACK;
		ge->ClientThink(player, &cmd);
		ge->RunFrame();
	}

	/* a monster that something takes away in its step: it hears and sees
	   nothing more, and the rest of its frame does not come */
	monster->monsterinfo.stand(monster);
	monster->enemy = NULL;
	VectorCopy(player->s.origin, monster->s.origin);
	monster->s.origin[0] += 40;
	player->light_level = 128;
	player->health = 100;
	monster->inuse = false;
	monster->think(monster);
	T_CHECK(monster->enemy == NULL);
	monster->inuse = true;
	monster->monsterinfo.currentmove = &gone;
	monster->think(monster);
	T_CHECK(!monster->inuse && !t472_after);

	/* the noises of a player are the world, and something of theirs */
	ent = t472_find("light");
	ent->owner = player;
	player->mynoise = ge->edicts;
	player->mynoise2 = ent;

	for (i = 0; i < 20; i++)
	{
		cmd.buttons ^= BUTTON_ATTACK;
		ge->ClientThink(player, &cmd);
		ge->RunFrame();
	}

	t472_fits();
	T_CHECK(player->mynoise2 != ent);

	/* the first one becomes another's: the second does not take its place,
	   not even for the one noise of a jump */
	player->mynoise->owner = ent;
	cmd.buttons = 0;

	for (i = 0; (player->mynoise->owner != player) && (i < 100); i++)
	{
		cmd.upmove = (i & 1) ? 300 : 0;
		ge->ClientThink(player, &cmd);
		T_CHECK(player->mynoise != player->mynoise2);
		ge->RunFrame();
	}

	T_CHECK(player->mynoise->owner == player);
	cmd.upmove = 0;

	/* the driver of no turret */
	ent = t472_find("turret_driver");
	ent->target_ent = NULL;
	ent->think(ent);
	ent->die(ent, player, player, 10, vec3_origin);

	/* the trigger of a plat, for a living player */
	player->health = 100;

	for (ent = ge->edicts; ent->enemy != t472_find("func_plat"); ent++)
	{
	}

	ent->enemy = NULL;
	ent->touch(ent, player, NULL, NULL);

	for (ent = ge->edicts; ent->owner != t472_find("misc_teleporter"); ent++)
	{
	}

	ent->owner = NULL;
	ent->touch(ent, player, NULL, NULL);

	ent = t472_find("target_lightramp");
	ent->use(ent, player, player);
	ent->enemy = NULL;
	ent->think(ent);

	ent = t472_find("func_train");
	ent->target_ent = NULL;
	ent->moveinfo.endfunc(ent);

	ent = t472_find("item_health_mega");
	ent->touch(ent, player, NULL, NULL);
	ent->owner = NULL;
	ent->think(ent);

	ent = t472_find("item_adrenaline");
	ent->item = NULL;
	ent->touch(ent, player, NULL, NULL);

	/* no item is selected, and the player has none */
	memset(player->client->pers.inventory, 0, sizeof(player->client->pers.inventory));
	player->client->pers.selected_item = -1;
	Cmd_TokenizeString("invprev", false);
	ge->ClientCommand(player);
	T_EQ_INT(player->client->pers.selected_item, -1);

	/* the way to no level */
	ent = t472_find("target_changelevel");
	ent->map = NULL;
	ent->use(ent, player, player);
	ge->RunFrame();
	printf("t450 end\n");
}

TEST(game_links_to_nothing)
{
	static char ents[8192], out[16384];

	snprintf(ents, sizeof(ents), "%s%s"
		"{\n\"classname\" \"turret_breach\"\n\"model\" \"*1\"\n}\n"
		"{\n\"classname\" \"turret_base\"\n\"model\" \"*1\"\n}\n"
		"{\n\"classname\" \"func_plat\"\n\"model\" \"*1\"\n}\n"
		"{\n\"classname\" \"misc_teleporter\"\n\"target\" \"d\"\n\"origin\" \"300 300 32\"\n}\n"
		"{\n\"classname\" \"misc_teleporter_dest\"\n\"targetname\" \"d\"\n\"origin\" \"-300 300 32\"\n}\n"
		"{\n\"classname\" \"target_lightramp\"\n\"message\" \"az\"\n\"speed\" \"5\"\n\"target\" \"l\"\n"
		"\"targetname\" \"q\"\n}\n"
		"{\n\"classname\" \"func_train\"\n\"model\" \"*1\"\n\"target\" \"v\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"v\"\n\"target\" \"w\"\n\"origin\" \"0 0 -500\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"w\"\n\"target\" \"v\"\n\"origin\" \"0 0 -999\"\n}\n"
		"{\n\"classname\" \"item_health_mega\"\n\"origin\" \"-60 200 32\"\n}\n"
		"{\n\"classname\" \"target_changelevel\"\n\"map\" \"t450\"\n\"targetname\" \"e\"\n}\n",
		t450_ents, t472_ents);
	t450_map(ents);
	t450_module();

	if ((t_expect_exit(t472_links_child, NULL, out, sizeof(out)) != 0) || !strstr(out, "t450 end"))
	{
		t_fail(__FILE__, __LINE__, "ended after: %s",
			(strlen(out) > 400) ? out + strlen(out) - 400 : out);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* a use that ends the game, as gi.error does from inside one */
static void
t472_drop(edict_t *self, edict_t *other, edict_t *activator)
{
	Com_Error(ERR_DROP, "t472");
}

static void
t472_fire(edict_t *relay)
{
	if (YQ2_SETJMP(abortframe) == 0)
	{
		relay->use(relay, &ge->edicts[1], &ge->edicts[1]);
	}

	t_rearm_abortframe();
}

static void
t472_uses_child(void *arg)
{
	edict_t *relay;
	int i;

	/* the module stays in memory, as it does where it is a part of the engine */
	T_CHECK(dlopen(va("%s/%s", FS_Gamedir(), T450_LIB), RTLD_NOW) != NULL);

	for (i = 0; i < 3; i++)
	{
		t450_start();
		t472_find("target_explosion")->use = t472_drop;
		t472_fire(t472_find("trigger_relay"));
		T_EQ_INT(Com_ServerState(), 0);
	}

	/* more uses than one may hold, each on its own */
	t450_start();
	relay = t472_find("trigger_relay");

	for (i = 0; i < 1100; i++)
	{
		t472_fire(relay);
	}

	T_EQ_INT(Com_ServerState(), T450_RUNS);
	printf("t450 end\n");
}

/* An error inside a use ends the game, and the next one counts from zero. */
TEST(game_after_an_error_in_a_use)
{
	static char out[65536];

	t450_map("{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n"
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"a\"\n\"target\" \"b\"\n}\n"
		"{\n\"classname\" \"target_explosion\"\n\"targetname\" \"b\"\n\"origin\" \"500 0 32\"\n}\n");
	t450_module();

	if ((t_expect_exit(t472_uses_child, NULL, out, sizeof(out)) != 0) || !strstr(out, "t450 end") ||
		strstr(out, "without an end"))
	{
		t_fail(__FILE__, __LINE__, "%s", (strlen(out) > 400) ? out + strlen(out) - 400 : out);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The way into the map of t472_coop, "" from the console. */
static const char *t472_way = "";

/* The player of t472_coop who joins when the others have played, or 0. */
static int t494_late;

static void
t494_join(int player, char *starts, size_t size)
{
	char userinfo[MAX_INFO_STRING] = "\\name\\t450\\skin\\male/grunt";
	edict_t *ent = &ge->edicts[player];

	T_CHECK(ge->ClientConnect(ent, userinfo));
	ge->ClientBegin(ent);
	Q_strlcat(starts, va("%s%.0f", *starts ? ", " : "", ent->s.origin[0]), size);
}

/* Those who have joined play ten frames. */
static void
t494_play(int players)
{
	usercmd_t cmd = {0};
	int i;

	cmd.msec = 100;

	for (i = 0; i < 10 * players; i++)
	{
		edict_t *ent = &ge->edicts[1 + i % players];

		if (ent->inuse)
		{
			ge->ClientThink(ent, &cmd);
		}

		if ((i % players) == 0)
		{
			ge->RunFrame();
		}
	}
}

static void
t472_coop_child(void *arg)
{
	const int *players = arg;
	char starts[64] = "";
	int i;

	Cvar_FullSet("maxclients", va("%d", *players), CVAR_SERVERINFO | CVAR_LATCH);
	Cvar_ForceSet("coop", "1");
	Cvar_ForceSet("deathmatch", "0");
	Cvar_ForceSet("singleplayer", "0");
	t450_exec(va("map \"t450%s\"", t472_way));
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t272_client_buffer();

	for (i = 1; i <= *players; i++)
	{
		if (i != t494_late)
		{
			t494_join(i, starts, sizeof(starts));
		}
	}

	if (t494_late)
	{
		t494_play(*players);
		t494_join(t494_late, starts, sizeof(starts));
	}

	printf("t472 starts %s.\n", starts);
	t494_play(*players);
	printf("t450 end\n");
}

/* Where the players of a coop game start, by x, in the order in which they join. */
static void
t472_coop(const char *name, int players, const char *ents, const char *want)
{
	static char text[4096], out[16384];
	int status;

	snprintf(text, sizeof(text), "{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n%s", ents);
	t450_map(text);
	status = t_expect_exit(t472_coop_child, &players, out, sizeof(out));

	if ((status != 0) || !strstr(out, "t450 end") || !strstr(out, va("t472 starts %s.\n", want)))
	{
		const char *line = strstr(out, "t472 starts");

		t_fail(__FILE__, __LINE__, "%s, %d players: exit status %d, %.60s", name, players,
			status, line ? line : "no starts");
	}
}

#define T472_START(name, x) \
	"{\n\"classname\" \"info_player_coop\"\n\"targetname\" \"" name "\"\n\"origin\" \"" x " 0 32\"\n}\n"

#define T494_PLAYER_B \
	"{\n\"classname\" \"info_player_start\"\n\"targetname\" \"b\"\n\"origin\" \"0 0 32\"\n}\n"

/* Three starts within 550 units, and one that is too far in between. */
#define T494_NEAR T472_START("a", "500") T472_START("a", "600") T472_START("a", "400") T472_START("a", "300")

/* The starts of a coop game whose names do not fit the way into the level: a map
   from the console, or a way in that no start has. Each player has a near one of
   their own (FIX494), as long as there are enough; one that is too far does not
   keep the server. */
TEST(game_coop_starts)
{
	t450_module();

	t472_coop("the names fit", 4, T472_START("", "700") T472_START("", "-700") T472_START("", "300")
		T472_START("", "100"), "0, 700, -700, 300");
	t472_coop("a near one", 2, T472_START("a", "500") T472_START("a", "400"), "0, 500");
	t472_coop("a near one", 4, T472_START("a", "500") T472_START("a", "400"), "0, 500, 400, 0");
	t472_coop("one that is far", 2, T472_START("a", "600"), "0, 0");
	t472_coop("one that is far", 4, T472_START("a", "600"), "0, 0, 0, 0");
	t472_coop("a near one after one that is far", 2, T472_START("a", "600") T472_START("a", "500")
		T472_START("a", "400"), "0, 500");
	t472_coop("a near one after one that is far", 4, T472_START("a", "600") T472_START("a", "500")
		T472_START("a", "400"), "0, 500, 400, 0");
	t472_coop("none", 4, "", "0, 0, 0, 0");

	t472_coop("one of their own", 2, T494_NEAR, "0, 500");
	t472_coop("one of their own", 3, T494_NEAR, "0, 500, 400");
	t472_coop("one of their own", 4, T494_NEAR, "0, 500, 400, 300");

	/* the names of some fit: those are given out first, and not again */
	t472_coop("the first name fits", 4, T472_START("", "500") T472_START("a", "400")
		T472_START("a", "300"), "0, 500, 400, 300");
	t472_coop("the second name fits", 4, T472_START("a", "500") T472_START("", "400")
		T472_START("a", "300"), "0, 400, 500, 300");
	t472_coop("the third name fits", 4, T472_START("a", "500") T472_START("a", "400")
		T472_START("", "300"), "0, 300, 500, 400");
	t472_coop("two names fit", 4, T472_START("a", "500") T472_START("", "400")
		T472_START("", "300"), "0, 400, 300, 500");
	t472_coop("a far name fits", 4, T472_START("", "700") T472_START("a", "500")
		T472_START("a", "400"), "0, 700, 500, 400");
	t494_late = 3;
	t472_coop("the third player joins last", 4, T472_START("a", "500") T472_START("", "400")
		T472_START("a", "300"), "0, 400, 300, 500");
	t494_late = 0;

	t472_way = "$b";
	t472_coop("the names fit the way in", 4, T494_PLAYER_B T494_NEAR T472_START("b", "700")
		T472_START("b", "200") T472_START("b", "-300"), "0, 700, 200, -300");
	t472_coop("one name fits the way in", 4, T494_PLAYER_B T472_START("a", "500")
		T472_START("b", "400") T472_START("a", "300"), "0, 400, 500, 300");
	t472_coop("a way in that no start has", 2, T494_PLAYER_B T494_NEAR, "0, 500");
	t472_coop("a way in that no start has", 3, T494_PLAYER_B T494_NEAR, "0, 500, 400");
	t472_coop("a way in that no start has", 4, T494_PLAYER_B T494_NEAR, "0, 500, 400, 300");
	t472_way = "";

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

	t450_save("");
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

	t450_save("");
	T_EQ_INT(t_expect_exit(t1_load_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t1 end") != NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}
