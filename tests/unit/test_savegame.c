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
 * The stock game module's savegame reader (src/game/savegame/savegame.c)
 * on a save with changed values (FIX450). The engine loads the module that
 * ships (TEST_GAME, from the Makefile), plays a coop game on a small map
 * and saves it. Each case changes one value of that save: `load` refuses it
 * with a line, the game ends in the console, and the whole save loads next
 * in the same process. Each load runs in a forked child. The next seven
 * tests are about values that are each in range and do not fit together,
 * out of a save, a map or a link that leads to nothing, about those of a
 * long game, which are as they were, about an error in the middle of a use
 * and about where the players of a coop game start (FIX472). Behind them are
 * those of FIX488: trains, beams and light ramps of a map that had no end or
 * no range, a monster of a save without a function, a function of something
 * else in a save, a monster without an enemy, what is removed in its own
 * frame and has something new in its slot, and saves of every monster in every
 * state, none of which is refused.
 *
 * And the names of a savegame (FIX1), in the same game: what `save` and `load`
 * take, and a save that the module cannot write (FIX554).
 *
 * =======================================================================
 */

#include <ctype.h>
#include <dlfcn.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <unistd.h>

#ifdef __APPLE__
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#endif

#include "test.h"
#include "../../src/game/header/local.h"
#include "../../src/game/savegame/savegame.h"
#include "level_server.h"

extern game_export_t *ge; /* sv_game.c */
qboolean SV_CopySaveGame(char *src, char *dst); /* sv_save.c */
void SV_WipeSavegame(char *savename); /* the same */
void SV_LinkEdict(edict_t *ent); /* sv_world.c */
void SV_UnlinkEdict(edict_t *ent);
int t272_build_map(byte *buf, const char *ents, int axis); /* test_sv_levelname.c */
extern int t272_contents;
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

/* The module takes a random seed when it starts, and every run would play
   another game. So it gets this one, with which t488_discover finds the most
   moves, 279. Its function for that is not exported, but the module's own table
   of names has it.

   T488_MOVES is the least that game_monsters_without_an_enemy may find in
   all classes together. 100 other seeds found 277 to 279, and a change that
   draws one random number more or less, or another compiler, plays another
   game as another seed does. So the floor leaves room on purpose, and a
   class that the search lost whole is seen by its own check. A red with a
   number a little below T488_MOVES: read "Tests" in the runbook of FIX488
   before the number is lowered. */
#define T488_SEED 4
#define T488_MOVES 270

static void
t488_seed(void)
{
#ifdef __APPLE__
	const struct mach_header_64 *head;
	const struct load_command *cmd;
	const struct symtab_command *names = NULL;
	const struct segment_command_64 *seg, *text = NULL, *link = NULL;
	const struct nlist_64 *name;
	const char *base;
	void (*seed)(unsigned) = NULL;
	Dl_info info;
	uint32_t i;

	T_REQUIRE(dladdr((const void *)ge->RunFrame, &info) != 0);
	head = info.dli_fbase;
	cmd = (const struct load_command *)(head + 1);

	for (i = 0; i < head->ncmds; i++)
	{
		seg = (const struct segment_command_64 *)cmd;

		if (cmd->cmd == LC_SYMTAB)
		{
			names = (const struct symtab_command *)cmd;
		}
		else if ((cmd->cmd == LC_SEGMENT_64) && (strcmp(seg->segname, SEG_TEXT) == 0))
		{
			text = seg;
		}
		else if ((cmd->cmd == LC_SEGMENT_64) && (strcmp(seg->segname, SEG_LINKEDIT) == 0))
		{
			link = seg;
		}

		cmd = (const struct load_command *)((const char *)cmd + cmd->cmdsize);
	}

	T_REQUIRE(names && text && link);
	base = (const char *)head - text->vmaddr;
	name = (const struct nlist_64 *)(base + link->vmaddr - link->fileoff + names->symoff);

	for (i = 0; i < names->nsyms; i++)
	{
		if (!(name[i].n_type & N_STAB) && (strcmp(base + link->vmaddr - link->fileoff + names->stroff +
			name[i].n_un.n_strx, "_randk_seed_fixed") == 0))
		{
			*(const void **)&seed = base + name[i].n_value;
		}
	}

	T_REQUIRE(seed != NULL);
	seed(T488_SEED);
#endif
}

/* The same game in each run. The level starts once more, because a monster
   starts in a random frame. */
static void
t488_start(void)
{
	t450_start();
	t488_seed();
	t450_exec("gamemap *t450");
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
t450_read_from(const char *slot, const char *file)
{
	FILE *f = fopen(t450_path(slot, file), "rb");

	T_REQUIRE(f != NULL);
	fseek(f, 0, SEEK_END);
	t450_size = (int)ftell(f);
	rewind(f);
	t450_buf = realloc(t450_buf, t450_size);
	T_REQUIRE(t450_buf && (fread(t450_buf, t450_size, 1, f) == 1));
	fclose(f);
}

static void
t450_read(const char *file)
{
	t450_read_from("t450ok", file);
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
	T_CHECK(t472_named("s") || t472_named("n")); /* it can go in its first frame */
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
				if (!next && (ent->target || ent->delay || ent->spawnflags || ent->think || ent->nextthink ||
					ent->solid || ent->viewheight || (ent->gravity != 1)))
				{
					t_fail(__FILE__, __LINE__, "%s: something is done with what came after it", (const char *)arg);
				}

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

	printf("t488 %d came\nt450 end\n", next > 0);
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
		cut, t472_gone_child);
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

/* takes "s" away, and something of this class comes into its slot in the same use */
#define T488_SWAP(class) \
	"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n\"killtarget\" \"s\"\n\"target\" \"n\"\n}\n" \
	"{\n\"classname\" \"target_spawner\"\n\"targetname\" \"n\"\n\"target\" \"" class "\"\n" \
	"\"origin\" \"300 -300 60\"\n}\n"
#define T488_NAMED(class, more) "{\n\"classname\" \"" class "\"\n\"targetname\" \"s\"\n" more "}\n"

static const char *t488_what; /* the class of what comes */

/* What comes into the slot of "s" goes on with its own work. A zero that is
   written there does not show in an info_notnull, but here it does. */
static void
t488_slot_child(void *arg)
{
	edict_t *slot, *ent, *new = NULL;
	int i, frame, at = 0, moves = 0;

	t450_start();
	ge->edicts[1].flags |= FL_GODMODE | FL_NOTARGET;
	slot = t472_named("s"); /* or it went in its first frame */

	for (frame = 0; frame < 40; frame++)
	{
		ge->RunFrame();

		for (i = 3; !new && (i < ge->num_edicts); i++)
		{
			ent = &ge->edicts[i];

			if (ent->inuse && !ent->targetname && (strcmp(ent->classname, t488_what) == 0) &&
				(slot ? (ent == slot) : (ent->s.origin[0] == 300)))
			{
				new = ent;
			}
		}

		if (new && (!new->inuse || (strcmp(new->classname, t488_what) != 0) || !new->think || (new->nextthink <= 0) ||
			((new->svflags & SVF_MONSTER) && (!new->use || new->target || (new->health != new->max_health) ||
			 (new->s.origin[0] != 300) || (new->s.origin[1] != -300)))))
		{
			t_fail(__FILE__, __LINE__, "%s: something is done with the %s after it", (const char *)arg, t488_what);
			break;
		}

		moves += new && (new->s.frame != at);
		at = new ? new->s.frame : 0;
	}

	T_CHECK(!t472_named("s"));
	T_CHECK(!new || !(new->svflags & SVF_MONSTER) || (moves > 10));
	printf("t488 %d came\nt450 end\n", new != NULL);
}

/* What goes on after a use asks whether it was removed, and not whether
   something is there (FIX488). */
TEST(map_something_new_in_the_slot_at_once)
{
	static const struct
	{
		const char *name, *ents;
	} maps[] = {
		{"a button", T488_NAMED("func_button", "\"model\" \"*1\"\n\"target\" \"r\"\n\"speed\" \"9999\"\n")
			T472_FIRE("s", "0.5")},
		{"a trigger", T488_NAMED("trigger_multiple", "\"model\" \"*1\"\n\"spawnflags\" \"2\"\n\"target\" \"r\"\n")
			T472_FIRE("s", "1")},
		{"a timer", T488_NAMED("func_timer", "\"spawnflags\" \"1\"\n\"target\" \"r\"\n\"wait\" \"0.3\"\n")},
		{"the corner of a train", T472_TRAIN("") T472_CORNER("v", "0 0 -500", "\"target\" \"s\"\n")
			T472_CORNER("s", "0 0 -500", "\"target\" \"v\"\n\"pathtarget\" \"r\"\n")},
		{"a train", T472_TRAIN("\"targetname\" \"s\"\n\"spawnflags\" \"1\"\n")
			T472_CORNER("v", "0 0 -500", "\"target\" \"u\"\n")
			T472_CORNER("u", "0 0 -500", "\"target\" \"v\"\n\"pathtarget\" \"r\"\n")},
		{"a train that stops one corner before", T472_TRAIN("\"targetname\" \"s\"\n\"spawnflags\" \"3\"\n")
			T472_CORNER("v", "0 0 -500", "\"target\" \"w\"\n")
			T472_CORNER("w", "0 0 -500", "\"target\" \"u\"\n\"wait\" \"-1\"\n")
			T472_CORNER("u", "0 0 -500", "\"target\" \"v\"\n\"pathtarget\" \"r\"\n")},
		{"a crosslevel trigger", T488_NAMED("target_crosslevel_trigger", "\"target\" \"r\"\n\"spawnflags\" \"1\"\n")
			T472_FIRE("s", "1")},
		{"a laser that kills", T488_NAMED("target_laser", "\"origin\" \"100 0 40\"\n\"spawnflags\" \"1\"\n"
			"\"dmg\" \"999\"\n")
			"{\n\"classname\" \"monster_soldier\"\n\"origin\" \"200 0 32\"\n\"deathtarget\" \"r\"\n}\n"},
		{"a soldier that dies", T488_NAMED("monster_soldier", "\"origin\" \"200 0 32\"\n\"deathtarget\" \"r\"\n")
			"{\n\"classname\" \"target_laser\"\n\"origin\" \"100 0 40\"\n\"spawnflags\" \"1\"\n\"dmg\" \"999\"\n}\n"},
#define T488_THERE(class, more) T488_NAMED(class, "\"origin\" \"-256 0 24.1\"\n" more) \
	"{\n\"classname\" \"trigger_multiple\"\n\"model\" \"*1\"\n\"origin\" \"-256 0 32\"\n\"spawnflags\" \"1\"\n" \
	"\"target\" \"r\"\n}\n"
#define T488_HEAVY "{\n\"classname\" \"trigger_gravity\"\n\"model\" \"*1\"\n\"origin\" \"-256 0 32\"\n\"gravity\" \"2\"\n}\n"
		{"a soldier that starts in a trigger", T488_THERE("monster_soldier", "")},
		{"a flyer that starts in a trigger", T488_THERE("monster_flyer", "")},
		{"a flyer between two others", T488_HEAVY T488_THERE("monster_flyer", "") T488_HEAVY},
		{"a soldier who is let out into another",
			T488_NAMED("monster_soldier", "\"origin\" \"-256 0 32\"\n\"spawnflags\" \"2\"\n") T472_FIRE("s", "0.5")
			"{\n\"classname\" \"monster_soldier\"\n\"origin\" \"-256 0 32\"\n\"deathtarget\" \"r\"\n}\n"},
	};
	int i;

	t450_module();

	for (i = 0; i < (int)ARRLEN(maps); i++)
	{
		t472_run(maps[i].name, va("%s%s", maps[i].ents, T488_SWAP("info_notnull")), NULL, t472_gone_child);
		T_CHECK(t472_count("t488 1 came") == 1);
		t488_what = "monster_soldier";
		t472_run(maps[i].name, va("%s%s", maps[i].ents, T488_SWAP("monster_soldier")), NULL, t488_slot_child);
		T_CHECK(t472_count("t488 1 came") == 1);
	}

	/* what comes for a door has a target, too, and its areaportal stays shut until
	   the delay is over: there is none of this number, and to open it ends the level */
	t488_what = "DelayedUse";
	t472_run("a door", T488_NAMED("func_door", "\"model\" \"*1\"\n\"target\" \"r\"\n") T472_FIRE("s", "1")
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n\"killtarget\" \"s\"\n\"target\" \"d\"\n}\n"
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"d\"\n\"target\" \"p\"\n\"delay\" \"900\"\n}\n"
		"{\n\"classname\" \"func_areaportal\"\n\"targetname\" \"p\"\n\"style\" \"999\"\n}\n", NULL, t488_slot_child);
	T_CHECK(t472_count("t488 1 came") == 1);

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

/* A kick far out of every range, and the view that the server sends after the
   frame (FIX472). */
static void
t380_view_child(void *arg)
{
	static const float kicks[] = {1e10f, -1e10f, 3e38f, -3e38f};
	gclient_t *client;
	int i, j;

	t450_start();
	client = ge->edicts[1].client;

	for (i = 0; i < (int)ARRLEN(kicks); i++)
	{
		for (j = 0; j < 3; j++)
		{
			client->kick_angles[j] = kicks[i];
		}

		ge->RunFrame();

		/* the frame has used the kick up */
		T_CHECK(client->kick_angles[PITCH] == 0);

		for (j = 0; j < 3; j++)
		{
			T_CHECK(fabs(client->ps.kick_angles[j]) <= (1 << 20));
		}
	}

	/* a kick of a gun stays what it is */
	client->kick_angles[PITCH] = -2;
	ge->RunFrame();
	T_CHECK(fabs(client->ps.kick_angles[PITCH] + 2) < 0.5);
	printf("t450 end\n");
}

/* Kills: G_BoundView not called at the end of a player's frame. */
TEST(game_view_that_is_sent_is_in_range)
{
	static char out[16384];

	/* no monsters: a hit would kick the view, too */
	t450_map("{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n");
	t450_module();

	if ((t_expect_exit(t380_view_child, NULL, out, sizeof(out)) != 0) || !strstr(out, "t450 end"))
	{
		t_fail(__FILE__, __LINE__, "%s", (strlen(out) > 400) ? out + strlen(out) - 400 : out);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

static edict_t *
t488_class(const char *class)
{
	edict_t *ent = ge->edicts;

	while (!ent->inuse || (strcmp(ent->classname, class) != 0))
	{
		ent++;
		T_REQUIRE(ent < &ge->edicts[ge->num_edicts]);
	}

	return ent;
}

/* The killtarget of the map's trigger_relay removes it. */
static void
t488_free(edict_t *ent)
{
	edict_t *relay = t488_class("trigger_relay");

	relay->target = NULL;
	relay->killtarget = "gone";
	ent->targetname = "gone";
	relay->use(relay, relay, relay);
	T_CHECK(!ent->inuse);
}

/* A monster goes in the middle of its frame. */
static void
t472_take(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	if (other->svflags & SVF_MONSTER)
	{
		t488_free(other);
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
		"{\n\"classname\" \"target_changelevel\"\n\"map\" \"t450\"\n\"targetname\" \"e\"\n}\n"
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"none\"\n}\n",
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

/* Whether the train "s" goes on from where it starts (FIX488). */
static void
t488_train_child(void *arg)
{
	const edict_t *train;
	float at = 0;
	int frame, moved = 0;

	t450_start();
	train = t472_named("s");

	for (frame = 0; frame < 100; frame++)
	{
		ge->RunFrame();
		at = (frame <= 5) ? train->s.origin[2] : at;
		moved |= (train->s.origin[2] != at);
	}

	T_CHECK(train->inuse);
	printf("t488 %s\nt450 end\n", moved ? "moved" : "stayed");
}

#define T488_TRAIN(flags) T472_TRAIN("\"targetname\" \"s\"\n\"spawnflags\" \"" flags "\"\n")
#define T488_PLACE "0 0 -500"

/* A train whose corners lie in one place goes on within itself (FIX488). */
TEST(map_trains_that_go_nowhere)
{
	static const struct
	{
		const char *name, *ents;
		qboolean goes;
	} maps[] = {
		{"two corners in one place", T488_TRAIN("1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"w\"\n") T472_CORNER("w", T488_PLACE, "\"target\" \"v\"\n")},
		{"a corner that leads to itself", T488_TRAIN("1") T472_CORNER("v", T488_PLACE, "\"target\" \"v\"\n")},
		{"corners to wait at until a use", T488_TRAIN("3")
			T472_CORNER("v", T488_PLACE, "\"target\" \"w\"\n\"wait\" \"-1\"\n")
			T472_CORNER("w", T488_PLACE, "\"target\" \"v\"\n\"wait\" \"-1\"\n")},
		{"a corner to jump to", T488_TRAIN("1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"w\"\n\"spawnflags\" \"1\"\n")
			T472_CORNER("w", T488_PLACE, "\"target\" \"v\"\n")},
		{"a train that is used", T488_TRAIN("0") T472_FIRE("s", "1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"v\"\n")},
		{"a corner that uses its train", T488_TRAIN("1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"v\"\n\"pathtarget\" \"s\"\n")},

		/* these go on, as they did */
		{"a delay in one of them", T488_TRAIN("1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"w\"\n") T472_CORNER("w", T488_PLACE, "\"target\" \"x\"\n")
			T472_CORNER("x", T488_PLACE, "\"target\" \"y\"\n\"wait\" \"0.2\"\n")
			T472_CORNER("y", "0 0 -600", "\"target\" \"v\"\n"), true},
		{"a corner to jump to elsewhere", T488_TRAIN("1")
			T472_CORNER("v", T488_PLACE, "\"target\" \"w\"\n\"spawnflags\" \"1\"\n")
			T472_CORNER("w", "0 0 -600", "\"target\" \"v\"\n"), true},
	};
	static char ents[8192];
	int i, len, named = 0;

	t450_module();

	for (i = 0; i < (int)ARRLEN(maps); i++)
	{
		t472_run(maps[i].name, maps[i].ents, maps[i].goes ? NULL : "without an end", t488_train_child);
		T_CHECK(t472_count("without an end") == !maps[i].goes);
		T_CHECK(t472_count("path_corner \"") == !maps[i].goes);
		named += t472_count("the corners of a train lead to each other");
		T_CHECK(t472_count(maps[i].goes ? "t488 moved" : "t488 stayed") == 1);
	}

	T_EQ_INT(named, 5); /* the last one uses its train, that is a circle of uses */

	/* a way out behind more corners than one may come back to */
	len = snprintf(ents, sizeof(ents), "%s%s%s", T488_TRAIN("1"),
		T472_CORNER("v", T488_PLACE, "\"target\" \"c0\"\n"), T472_CORNER("c60", "0 0 -600", "\"target\" \"v\"\n"));

	for (i = 0; i < 60; i++)
	{
		len += snprintf(ents + len, sizeof(ents) - len, "{\n\"classname\" \"path_corner\"\n\"targetname\" \"c%d\"\n"
				"\"target\" \"c%d\"\n\"origin\" \"" T488_PLACE "\"\n}\n", i, i + 1);
	}

	t472_run("sixty corners and a way out", ents, NULL, t488_train_child);
	T_CHECK(t472_count("t488 moved") == 1);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* Runs child on a map of these entities, and it comes to its end. */
static void
t488_run(const char *name, const char *ents, void (*child)(void *), void *arg)
{
	static char text[8192];
	int status;

	snprintf(text, sizeof(text), "{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n%s", ents);
	t450_map(text);
	status = t_expect_exit(child, arg, t472_out, sizeof(t472_out));

	if ((status != 0) || !strstr(t472_out, "t450 end"))
	{
		t_fail(__FILE__, __LINE__, "%s: exit status %d: %s", name, status,
			(strlen(t472_out) > 300) ? t472_out + strlen(t472_out) - 300 : t472_out);
	}
}

/* what a beam does to two that stand in one place */
typedef struct
{
	const char *name, *ents;
	enum {T488_HEAL, T488_KILL, T488_KILL_ONE, T488_NOTHING, T488_LAST, T488_FREE_ONE, T488_FREE_TWO} does;
	const char *weapon; /* the player's, or else it is a laser */
} t488_beam_t;

static int t488_gone;

static void t488_remove(edict_t *ent, const char *next);

static void
t488_die_gone(edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, const vec3_t point)
{
	t488_remove(self, "info_notnull");
	t488_gone++;
}

static void
t488_beam_child(void *arg)
{
	const t488_beam_t *map = arg;
	edict_t *player, *who[2], *behind;
	usercmd_t cmd = {0};
	int i, frame, health[2], health_behind = 0, ammo = 0, first = 0;

	Cvar_FullSet("cheats", "1", CVAR_SERVERINFO | CVAR_LATCH);
	t488_start();
	player = &ge->edicts[1];
	player->flags |= FL_NOTARGET;
	cmd.msec = 100;
	Cmd_TokenizeString("give all", false);
	ge->ClientCommand(player);

	for (i = 0; i < 2; i++)
	{
		who[i] = t472_named(i ? "two" : "one");

		if (!who[i])
		{
			who[i] = player;
			SV_UnlinkEdict(player);
			VectorSet(player->s.origin, 200, 0, 32);
			SV_LinkEdict(player);
		}

		who[i]->flags |= (map->does == T488_NOTHING && map->weapon) ? FL_GODMODE :
			((map->does == T488_KILL_ONE) && i) ? FL_IMMUNE_LASER : 0;
		who[i]->health = (map->does == T488_LAST) ? 0x7fffffff : who[i]->health;

		/* one is dead already, and the hit removes it; nothing hurts the other */
		if ((map->does == T488_FREE_ONE) || (map->does == T488_FREE_TWO))
		{
			if (i == (map->does == T488_FREE_TWO))
			{
				who[i]->health = -5;
				who[i]->deadflag = DEAD_DEAD;
				who[i]->die = t488_die_gone;
			}
			else
			{
				who[i]->flags |= FL_GODMODE;
			}
		}

		health[i] = who[i]->health;
	}

	if ((behind = t472_named("behind")) != NULL)
	{
		health_behind = behind->health;
	}

	if (map->weapon)
	{
		Cmd_TokenizeString(va("use %s", map->weapon), false);
		ge->ClientCommand(player);
		cmd.buttons = BUTTON_ATTACK;
	}

	/* the laser is on after a second, and kills in the frame it hits */
	for (frame = 0; frame < ((map->does == T488_KILL) || (map->does == T488_KILL_ONE) ? 15 : 100); frame++)
	{
		ge->ClientThink(player, &cmd);
		ge->RunFrame();
		ammo = (frame == 10) ? player->client->pers.inventory[player->client->ammo_index] : ammo;

		/* the shot that removes it hits the one behind, too */
		if (t488_gone)
		{
			T_CHECK(behind->health < health_behind);
			break;
		}

		/* a laser does it all in its first frame */
		if (!first && !map->weapon && ((who[0]->health != health[0]) || (who[1]->health != health[1])))
		{
			first = 1;

			for (i = 0; i < 2; i++)
			{
				T_CHECK((map->does != T488_KILL) || (who[i]->health == health[i]) ||
					(who[i]->health <= who[i]->gib_health + 1));
				T_CHECK((map->does != T488_LAST) || (who[i]->health > health[i] - 10000));
			}
		}
	}

	for (i = 0; i < 2; i++)
	{
		T_CHECK((map->does != T488_HEAL) || (who[i]->health > health[i] + 50));
		T_CHECK((map->does != T488_KILL) || (who[i]->health <= 0));
		T_CHECK((map->does != T488_KILL_ONE) || ((who[i]->health <= 0) == !i));
		T_CHECK((map->does != T488_NOTHING) || !map->weapon || (who[i]->health == health[i]));
		T_CHECK((map->does != T488_LAST) || (who[i]->health < health[i]));
	}

	T_EQ_INT(t488_gone, behind != NULL);
	T_CHECK(!map->weapon || (map->does != T488_NOTHING) ||
		(player->client->pers.inventory[player->client->ammo_index] < ammo));
	printf("t450 end\n");
}

#define T488_MONSTER(class, name) \
	"{\n\"classname\" \"" class "\"\n\"targetname\" \"" name "\"\n\"origin\" \"200 0 32\"\n}\n"
#define T488_TWO(class) T488_MONSTER(class, "one") T488_MONSTER(class, "two")
#define T488_LASER(dmg) \
	"{\n\"classname\" \"target_laser\"\n\"origin\" \"100 0 40\"\n\"spawnflags\" \"1\"\n\"dmg\" \"" dmg "\"\n}\n"

/* A beam passes over the last one it hit, and only that (FIX488). */
TEST(map_beams_through_two_in_one_place)
{
	static const t488_beam_t maps[] = {
		{"a laser that heals", T488_TWO("monster_soldier") T488_LASER("-1"), T488_HEAL},
		{"a laser that heals three", T488_MONSTER("monster_soldier", "three") T488_TWO("monster_soldier")
			T488_LASER("-1"), T488_NOTHING}, /* two of them go back and forth */
		{"the least damage", T488_TWO("monster_soldier") T488_LASER("-2147483648"), T488_NOTHING},
		{"the most damage", T488_TWO("monster_soldier") T488_LASER("2147483647"), T488_KILL},
		{"a laser that kills, as it did", T488_TWO("monster_soldier") T488_LASER("1"), T488_KILL},
		{"the two that take the most, as they did", T488_TWO("monster_makron") T488_LASER("1"), T488_KILL},
		{"two that a save gives all the health there is", T488_TWO("monster_soldier") T488_LASER("1"), T488_LAST},
		{"the same, beside one that no laser hurts", T488_TWO("monster_soldier") T488_LASER("1"), T488_KILL_ONE},
		{"two that no laser hurts", T488_TWO("monster_boss2") T488_LASER("1"), T488_NOTHING},
		{"the same, and the player's armor", T488_MONSTER("monster_soldier", "two") T488_LASER("1"), T488_KILL_ONE},
		{"the BFG and two that nothing hurts", T488_TWO("monster_infantry"), T488_NOTHING, "BFG10K"},
		{"a rail and two that nothing hurts", T488_TWO("monster_infantry"), T488_NOTHING, "Railgun"},
		{"a rail and two bodies of the commander", T488_TWO("monster_commander_body"), T488_NOTHING, "Railgun"},
		{"a rail and one of them alone, as it was", T488_MONSTER("monster_commander_body", "one")
			T488_MONSTER("info_notnull", "two"), T488_NOTHING, "Railgun"},
		{"a rail that kills, as it did", T488_TWO("monster_soldier"), T488_KILL, "Railgun"},
#define T488_BEHIND T472_RELAY("r", "x") T488_TWO("monster_soldier") \
	"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"behind\"\n\"origin\" \"400 0 32\"\n}\n" \
	"{\n\"classname\" \"target_spawner\"\n\"origin\" \"300 -300 60\"\n}\n"
		{"a rail that removes one of them", T488_BEHIND, T488_FREE_ONE, "Railgun"},
		{"a rail that removes the other one", T488_BEHIND, T488_FREE_TWO, "Railgun"},
	};
	int i;

	t450_module();

	for (i = 0; i < (int)ARRLEN(maps); i++)
	{
		t488_run(maps[i].name, maps[i].ents, t488_beam_child, (void *)&maps[i]);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The brightness of the light is from a to z, or the one below a: a ramp
   down to a has always come out there at its end. */
static void
t488_letter(const char *name)
{
	const char *is = ls_string(CS_LIGHTS + 33);

	if ((strlen(is) != 1) || (is[0] < 'a' - 1) || (is[0] > 'z'))
	{
		t_fail(__FILE__, __LINE__, "%s: \"%s\"", name, is);
	}
}

/* One ramp for each case, and one light. */
static void
t488_ramp_child(void *arg)
{
	static const float bad[] = {1e30f, -1e30f, INFINITY, -INFINITY, NAN, 300, -300};
	edict_t *ramp, *player;
	char sent[31] = "";
	int i, k, frame;

	t450_start();
	player = &ge->edicts[1];

	/* what a map can ask for */
	for (i = 0; (ramp = t472_named(va("r%d", i))) != NULL; i++)
	{
		for (k = 0; k < 2; k++)
		{
			ramp->use(ramp, player, player);

			for (frame = 0; frame < 30; frame++)
			{
				sent[frame] = ls_string(CS_LIGHTS + 33)[0];
				t488_letter(ramp->targetname);
				ge->RunFrame();
			}

			if (i == 0)
			{
				T_EQ_STR(sent, k ? "mlkkjiihhggfeeddcbbaa`````````" : "aabbcddeefgghhijjkklmmmmmmmmmm");
			}
		}
	}

	T_EQ_INT(i, 5);

	/* what a save can hold */
	ramp = t472_named("r0");

	for (i = 0; i < (int)ARRLEN(bad) * 4; i++)
	{
		ramp->movedir[0] = 3;
		ramp->movedir[1] = 9;
		ramp->movedir[2] = 0.3f;
		ramp->use(ramp, player, player);
		*((i % 4) == 3 ? &ramp->timestamp : &ramp->movedir[i % 4]) = bad[i / 4];

		for (frame = 0; frame < 30; frame++)
		{
			ge->RunFrame();
			t488_letter(va("%d", i));
		}
	}

	printf("t450 end\n");
}

#define T488_RAMP(name, letters, more) \
	"{\n\"classname\" \"target_lightramp\"\n\"targetname\" \"" name "\"\n\"target\" \"l\"\n" \
	"\"spawnflags\" \"1\"\n\"message\" \"" letters "\"\n" more "}\n"

/* What a ramp makes of its numbers is a letter (FIX488). */
TEST(map_ramps_of_a_light)
{
	t450_module();
	t488_run("ramps", "{\n\"classname\" \"light\"\n\"targetname\" \"l\"\n\"style\" \"33\"\n}\n"
		T488_RAMP("r0", "am", "\"speed\" \"2\"\n") T488_RAMP("r1", "bq", "")
		T488_RAMP("r2", "az", "\"speed\" \"0.25\"\n") T488_RAMP("r3", "za", "\"speed\" \"0.25\"\n")
		T488_RAMP("r4", "az", "\"speed\" \"-1\"\n"), t488_ramp_child, NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The save t450bad: the whole one, with another name for a function, or none. */
static void
t488_rename(int at, size_t ofs, const char *name)
{
	const int field = at + (int)sizeof(int) + (int)ofs, len = t450_int(field), text = t450_text(at, ofs);
	const int size = name ? (int)strlen(name) + 1 : 0;
	FILE *f;

	T_REQUIRE((len > 0) && SV_CopySaveGame("t450ok", "t450bad"));
	f = fopen(t450_path("t450bad", "t450.sav"), "wb");
	T_REQUIRE(f != NULL);
	fwrite(t450_buf, field, 1, f);
	fwrite(&size, sizeof(size), 1, f);
	fwrite(t450_buf + field + sizeof(size), text - field - sizeof(size), 1, f);
	fwrite(name, 1, size, f);
	fwrite(t450_buf + text + len, t450_size - text - len, 1, f);
	T_CHECK(fclose(f) == 0);
}

/* A monster of a save has all that its moves lead to (FIX488). The whole save,
   which each case loads too, has a driver of a turret: it has only a stand. */
TEST(savegame_monster_without_a_function)
{
	static const size_t needs[] = {
		FOFS(monsterinfo.stand), FOFS(monsterinfo.walk), FOFS(monsterinfo.run), FOFS(monsterinfo.checkattack)
	};
	int i;

	t450_save(t472_ents);
	t450_read("t450.sav");

	for (i = 0; i < (int)ARRLEN(needs); i++)
	{
		t488_rename(t450_class("monster_soldier"), needs[i], NULL);
		t450_load("a function left out of a soldier", i, "has no stand, walk, run or checkattack");
	}

	/* nobody needs these */
	t488_rename(t450_class("monster_soldier"), FOFS(monsterinfo.sight), NULL);
	t450_load("a soldier without a sight", 0, NULL);
	t488_rename(t450_class("monster_soldier"), FOFS(monsterinfo.dodge), NULL);
	t450_load("a soldier without a dodge", 0, NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The moves that the functions of a monster lead to, found by calling them. */
typedef struct
{
	edict_t *self, *player, *other, was_self, was_player, was_other;
	cvar_t *skill;
	const mmove_t *moves[64];
	int num_moves, num_edicts;
	const char *next; /* what comes into its slot at once, or NULL */
	edict_t now; /* the slot after that */
	vec3_t pushed;
	int removed, late;
} t488_t;

static t488_t t488;

static void t488_swap(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf);

/* The game removes something, and puts the next thing into its slot. */
static void
t488_remove(edict_t *ent, const char *next)
{
	edict_t *spawner, *lower;

	t488_free(ent);

	if (next)
	{
		/* the lowest slot that was freed in the first two seconds */
		for (lower = ge->edicts; lower < ent; lower++)
		{
			lower->freetime = lower->inuse ? lower->freetime : 1e9f;
		}

		ent->freetime = 0;
		spawner = t488_class("target_spawner");
		spawner->target = (char *)next;
		spawner->use(spawner, spawner, spawner);
		T_CHECK(ent->inuse && (strcmp(ent->classname, next) == 0));
	}
}

/* Something that was to come later in the frame. */
static void
t488_too_late(edict_t *self)
{
	t488.late++;
}

static void
t488_die(edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, const vec3_t point)
{
	edict_t *new = t488.self;

	t488_remove(new, t488.next);

	/* what is new has all that the rest of a frame could change */
	if (t488.next)
	{
		new->enemy = t488.player;
		new->target = "late";
		new->s.effects |= EF_COLOR_SHELL;
		new->groundentity = ge->edicts;
		new->monsterinfo.aiflags |= AI_HOLD_FRAME;
		new->monsterinfo.search_time = 1;
		new->wait = 1;
		new->touch = t488_swap;
		new->think = t488_too_late;
		new->nextthink = FRAMETIME;
		VectorSet(new->velocity, 1, 2, 3);
	}

	t488.now = *new;
	VectorCopy(t488.player->velocity, t488.pushed);
	t488.removed++;
}

static void
t488_swap(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	t488_die(NULL, NULL, NULL, 0, NULL);
}

/* The monster went at most once since then, and nothing touched its slot after that. */
static void
t488_over(const char *what, int move, int frame, int removed)
{
	if ((t488.removed != removed) &&
		((t488.removed != removed + 1) || t488.late || memcmp(t488.self, &t488.now, sizeof(t488.now)) ||
		 !VectorCompare(t488.player->velocity, t488.pushed)))
	{
		t_fail(__FILE__, __LINE__, "%s, %s, %s in its slot: the frame went on, frame %d of the move from %d%s",
			t488.was_self.classname, what, t488.next ? t488.next : "nothing", frame, move, t488.late ? ", with its function" : "");
	}

	t488.late = 0;
}

static void
t488_put(edict_t *ent, const edict_t *was)
{
	SV_UnlinkEdict(ent);
	*ent = *was;
	SV_LinkEdict(ent);
}

/* The level as it was, and this enemy so far in front of the monster. */
static void
t488_back(edict_t *enemy, float dist)
{
	int i;

	for (i = t488.num_edicts; i < ge->num_edicts; i++)
	{
		SV_UnlinkEdict(&ge->edicts[i]);
		memset(&ge->edicts[i], 0, sizeof(edict_t));
	}

	ge->num_edicts = t488.num_edicts;
	t488_put(t488.self, &t488.was_self);
	t488_put(t488.player, &t488.was_player);
	t488_put(t488.other, &t488.was_other);
	t488.self->enemy = enemy;

	if (enemy && dist)
	{
		SV_UnlinkEdict(enemy);
		VectorCopy(t488.self->s.origin, enemy->s.origin);
		enemy->s.origin[0] += dist;
		VectorCopy(enemy->s.origin, t488.self->pos1);
		SV_LinkEdict(enemy);

		/* and the player behind it */
		if (enemy == t488.other)
		{
			SV_UnlinkEdict(t488.player);
			VectorCopy(enemy->s.origin, t488.player->s.origin);
			t488.player->s.origin[0] += 60;
			SV_LinkEdict(t488.player);
		}
	}
}

/* Function f of the monster, by its number: all that the game calls but for
   the moves. False behind the last one. */
static qboolean
t488_call(int f)
{
	edict_t *self = t488.self;
	const monsterinfo_t *info = &self->monsterinfo;
	void (*const plain[])(edict_t *) = {info->stand, info->idle, info->search, info->walk,
		info->run, info->attack, info->melee};

	if (f < (int)ARRLEN(plain))
	{
		if (plain[f])
		{
			plain[f](self);
		}

		return true;
	}

	switch (f - (int)ARRLEN(plain))
	{
		case 0:
			if (info->dodge)
			{
				info->dodge(self, t488.player, 1);
			}

			return true;
		case 1:
			if (info->sight)
			{
				info->sight(self, self->enemy);
			}

			return true;
		case 2:
			info->checkattack(self);
			return true;
		case 3:
		case 4:
		case 5:
			self->pain_debounce_time = 0;
			self->pain(self, t488.player, 0, (f & 1) ? 100 : (f & 2) ? 30 : 5);
			return true;
		case 6:
			self->health = 0;
			self->die(self, t488.player, t488.player, 10, self->s.origin);
			return true;
		default:
			return false;
	}
}

static void
t488_found(void)
{
	const mmove_t *move = t488.self->monsterinfo.currentmove;
	int i;

	for (i = 0; (i < t488.num_moves) && (t488.moves[i] != move); i++)
	{
	}

	if (move && (i == t488.num_moves))
	{
		T_REQUIRE(i < (int)ARRLEN(t488.moves));
		t488.moves[t488.num_moves++] = move;
	}
}

/* Frame i of a move: what it does, or, behind the last one, its end. */
static void
t488_frame(const mmove_t *move, int i, edict_t *enemy)
{
	edict_t *self = t488.self;
	const int last = move->lastframe - move->firstframe;

	self->monsterinfo.currentmove = (mmove_t *)move;
	self->s.frame = move->firstframe + ((i > last) ? last : i);

	if (i > last)
	{
		if (move->endfunc)
		{
			move->endfunc(self);
		}
	}
	else if (move->frame[i].thinkfunc)
	{
		move->frame[i].thinkfunc(self);
	}
}

/* Every move of the monster, with a living player as its enemy. */
static void
t488_discover(void)
{
	static const float dists[] = {40, 200, 600};
	int f, i, k;

	t488_found();

	for (k = 0; k < 600; k++)
	{
		for (f = 0; ; f++)
		{
			t488.skill->value = k & 3;
			t488_back(t488.player, dists[k % 3]);
			t488.player->health = (k % 5) ? 100 : -10;
			t488.self->monsterinfo.aiflags |= (k & 8) ? AI_MEDIC : 0;
			t488.self->velocity[2] = (k & 16) ? 200 : 0;
			t488.self->monsterinfo.currentmove = (mmove_t *)t488.moves[k % t488.num_moves];

			if (!t488_call(f))
			{
				break;
			}

			t488_found();
		}
	}

	for (i = 0; i < t488.num_moves; i++)
	{
		for (k = 0; k < 60; k++)
		{
			for (f = 0; f <= t488.moves[i]->lastframe - t488.moves[i]->firstframe + 1; f++)
			{
				t488.skill->value = k & 3;
				t488_back(t488.player, dists[k % 3]);
				t488.player->health = 100;
				t488_frame(t488.moves[i], f, t488.player);
				t488_found();
			}
		}
	}

}

/* what comes into its slot: the second of its own class */
static const char *t488_comes[] = {NULL, NULL, "monster_berserk", "info_notnull"};

/* Every function of the monster, with this enemy at this distance. */
static void
t488_sweep(const char *what, edict_t *enemy, float dist)
{
	int f, i, k, removed;

	fprintf(stderr, "t488 %s\n", what);

	for (k = 0; k < 16; k++)
	{
		t488.skill->value = k & 3;
		t488.next = t488_comes[(k + k / 4) % ARRLEN(t488_comes)];

		for (f = 0; ; f++)
		{
			t488_back(enemy, dist);

			if (!t488_call(f))
			{
				break;
			}
		}

		for (i = 0; i < t488.num_moves; i++)
		{
			const mmove_t *move = t488.moves[i];

			for (f = 0; f <= move->lastframe - move->firstframe + 1; f++)
			{
				t488_back(enemy, dist);
				removed = t488.removed;
				t488_frame(move, f, enemy);

				/* what a jump lands on */
				if (t488.self->touch && (t488.removed == removed))
				{
					t488.self->touch(t488.self, t488.other, NULL, NULL);
				}

				t488_over(what, move->firstframe, f, removed);

				if ((f <= move->lastframe - move->firstframe) && move->frame[f].aifunc)
				{
					t488_back(enemy, dist);
					t488.self->monsterinfo.currentmove = (mmove_t *)move;
					t488.self->ideal_yaw = 33;
					move->frame[f].aifunc(t488.self, move->frame[f].dist);
					T_CHECK(enemy || (t488.self->ideal_yaw == 33)); /* it turns to nobody */
				}
			}
		}
	}
}

/* A step takes it away, in each frame of each move that has one, or what it
   runs into, and then something is in its slot. */
enum {T488_ENEMY = 1, T488_SOUND, T488_PUSH = 4, T488_SEARCH, T488_TRAIL, T488_FALL, T488_DRIFT, T488_WAYS};

static void
t488_step(void)
{
	static mframe_t frames[256];
	static mmove_t gone;
	edict_t *self = t488.self, *other = t488.other;
	const mmove_t *move;
	int i, f, k, n, way, removed, swapped[ARRLEN(t488_comes)] = {0};

	t488.was_player.light_level = 255;

	for (i = 0; i < t488.num_moves; i++)
	{
		move = t488.moves[i];
		gone = *move;
		gone.frame = frames;
		T_REQUIRE(move->lastframe - move->firstframe < (int)ARRLEN(frames));

		for (f = move->firstframe; f <= move->lastframe; f++)
		{
			frames[f - move->firstframe] = move->frame[f - move->firstframe];
			frames[f - move->firstframe].thinkfunc = t488_too_late;
		}

		for (f = move->firstframe; f <= move->lastframe; f++)
		{
			for (k = 0; k < T488_WAYS * (int)ARRLEN(t488_comes); k++)
			{
				way = k % T488_WAYS;
				n = k / T488_WAYS;
				t488.next = t488_comes[n];

				/* the player is there to be seen, or lost */
				t488.was_player.flags &= ~FL_NOTARGET;
				t488.was_player.flags |= ((way == T488_SEARCH) || (way == T488_TRAIL)) ? FL_NOTARGET : 0;

				/* what one of them saw in the last two frames counts */
				t488_back(NULL, 0);
				self->nextthink = 0;
				ge->RunFrame();
				ge->RunFrame();
				t488_back(t488.player, 200);
				self->enemy = ((way > T488_PUSH) || (way & T488_ENEMY)) ? t488.player : NULL;

				if (t488.was_player.flags & FL_NOTARGET)
				{
					SV_UnlinkEdict(t488.player);
					t488.player->s.origin[2] -= 500;
					SV_LinkEdict(t488.player);
					self->monsterinfo.search_time = (way == T488_SEARCH) ? -100 : 0;
				}

				if (way == T488_FALL)
				{
					self->s.origin[2] += 100;
					self->flags |= FL_PARTIALGROUND;
					self->groundentity = ge->edicts;
				}

				SV_UnlinkEdict(other);
				VectorCopy(self->s.origin, other->s.origin);
				VectorSet(other->mins, -99, -99, -99);
				VectorSet(other->maxs, 99, 99, 99);
				other->solid = SOLID_TRIGGER;
				other->touch = t488_swap;
				self->goalentity = t488.player;
				self->monsterinfo.aiflags |= ((way < T488_PUSH) && (way & T488_SOUND)) ? AI_SOUND_TARGET : 0;
				self->monsterinfo.currentmove = &gone;
				self->s.frame = f - 1;
				t488.late = 0;
				removed = t488.removed;

				if (way == T488_PUSH)
				{
					other->s.origin[0] += 150;
					other->solid = SOLID_BBOX;
					self->velocity[0] = 900;
					self->nextthink = 0;
					SV_LinkEdict(other);
					ge->RunFrame();
				}
				else if (way == T488_DRIFT)
				{
					self->velocity[0] = 100;
					self->nextthink = 0;
					SV_LinkEdict(other);
					ge->RunFrame();
				}
				else
				{
					SV_LinkEdict(other);
					self->think(self);
				}

				t488_over((way == T488_PUSH) ? "a push" : "a step", move->firstframe, f - move->firstframe, removed);
				swapped[n] += (t488.removed != removed);
			}
		}
	}

	for (n = 0; n < (int)ARRLEN(t488_comes); n++)
	{
		T_CHECK(swapped[n] > 0);
	}
}

/* Its enemy goes away in the middle of each move. It comes to the end of what
   it does, and then it stands or walks. */
static void
t488_alone(void)
{
	const mmove_t *move;
	void (*stand)(edict_t *, float), (*walk)(edict_t *, float);
	edict_t *self = t488.self;
	int i, k, frame;

	t488_back(NULL, 0);
	self->monsterinfo.stand(self);
	stand = self->monsterinfo.currentmove->frame[0].aifunc;
	self->monsterinfo.walk(self);
	walk = self->monsterinfo.currentmove->frame[0].aifunc;

	for (i = 0; i < t488.num_moves; i++)
	{
		for (k = 0; k < 2; k++)
		{
			t488.skill->value = 3 * k;
			t488_back(t488.player, 200);
			self->monsterinfo.pausetime = self->nextthink + 1; /* as a dodge does */
			self->monsterinfo.currentmove = (mmove_t *)t488.moves[i];
			self->s.frame = t488.moves[i]->firstframe;
			self->think = t488.was_self.think;

			/* some go on with a chance of 0.8 or 0.9, twelve frames each time */
			for (frame = 0; frame < 4000; frame++)
			{
				/* as late as in the middle of a burst */
				self->enemy = (frame < 3 * k) ? t488.player : NULL;
				self->oldenemy = NULL;
				ge->RunFrame();
				move = self->monsterinfo.currentmove;

				if (self->inuse && !move)
				{
					t_fail(__FILE__, __LINE__, "%s: a %s is in its slot, frame %d of move %d",
						t488.was_self.classname, self->classname, frame, i);
					return;
				}

				if (!self->inuse || (self->svflags & SVF_DEADMONSTER) || !self->nextthink ||
					(move->frame[0].aifunc == stand) || (move->frame[0].aifunc == walk))
				{
					break;
				}
			}

			if (frame == 4000)
			{
				t_fail(__FILE__, __LINE__, "%s: it never comes out of move %d, from frame %d",
					self->classname, i, t488.moves[i]->firstframe);
			}
		}
	}
}

static void
t488_monster_child(void *arg)
{
	edict_t player;
	int i;

	t488_start();

	for (i = 0; i < 10; i++)
	{
		ge->RunFrame();
	}

	/* the reader of a save takes each of them */
	t450_exec("save t450ok");
	t450_exec("load t450ok");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t488_seed();
	t450_join();
	t488.player = &ge->edicts[1];
	t488.player->flags |= FL_NOTARGET | FL_GODMODE;
	t488.self = t472_find(arg);

	if (t488.self->monsterinfo.checkattack)
	{
		t488.skill = Cvar_Get("skill", "1", 0);
		t488.other = t472_find("misc_explobox");
		t488.self->s.angles[YAW] = t488.self->ideal_yaw = 0;
		SV_UnlinkEdict(t488.self);
		SV_UnlinkEdict(t488.player);
		SV_UnlinkEdict(t488.other);
		t488.was_self = *t488.self;
		t488.was_player = player = *t488.player;
		t488.was_other = *t488.other;
		t488.num_edicts = ge->num_edicts;
		t488_comes[1] = arg;
		t488_comes[2] = strcmp(arg, "monster_berserk") ? "monster_berserk" : "monster_infantry";
		t488_discover();

		t488_sweep("none", NULL, 0);
		t488_sweep("a free slot", &ge->edicts[t488.num_edicts + 1], 0);
		t488_sweep("something else", t472_find("light"), 100);

		/* its own shot takes it away: another one of the same frame has no enemy */
		t488.was_other.die = t488_die;
		t488.was_other.health = 1;
		t488.was_other.svflags |= SVF_MONSTER;
		t488_sweep("one whose death removes it", t488.other, 60);
		t488.was_other.svflags &= ~SVF_MONSTER;
		t488_sweep("the same, at a distance", t488.other, 200);
		t488_step();

		/* what the sweeps left: the player as before, and nothing that a shot sets off */
		t488.next = NULL;
		t488.was_player = player;
		t488.was_other.solid = SOLID_NOT;
		t488.was_other.takedamage = DAMAGE_NO;
		t488.was_other.die = NULL;

		if (!(t488.was_self.monsterinfo.aiflags & AI_GOOD_GUY))
		{
			t488_alone();
		}
	}

	printf("t488 %d moves, %d removed\nt450 end\n", t488.num_moves, t488.removed);
}

/* A monster whose frame moves another one, whose step takes one of them away, or both. */
static edict_t *t488_nest[2];
static int t488_takes, t488_goes_on[2];

static void
t488_nest_step(edict_t *self, float dist)
{
	int i;

	if (self == t488_nest[0])
	{
		t488_nest[1]->think(t488_nest[1]);
		return;
	}

	for (i = 0; i < 2; i++)
	{
		if (t488_takes & (1 << i))
		{
			t488_remove(t488_nest[i], t488.next);
		}
	}
}

static void
t488_nest_late(edict_t *self)
{
	t488_goes_on[self == t488_nest[1]]++;
}

/* The end of a move takes the first one away. */
static void
t488_nest_end(edict_t *self)
{
	t488_remove(self, t488.next);
	t488.now = *self;
}

/* The one in whose place the first one appears: with its death that goes,
   and somebody else gets to where it was. */
static void
t488_nest_die(edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, const vec3_t point)
{
	edict_t *other = t472_named("three");

	self->solid = SOLID_NOT;
	SV_LinkEdict(self);
	t488_nest_end(t488_nest[0]);
	SV_UnlinkEdict(other);
	VectorCopy(t488_nest[0]->s.origin, other->s.origin);
	SV_LinkEdict(other);
	t488.now = *t488_nest[0]; /* the link is in the list of both */
}

/* The train is gone, and what comes after it goes to a corner, too. */
static void
t488_nest_use(edict_t *self, edict_t *other, edict_t *activator)
{
	t488_nest_end(t488_nest[0]);
	t488_nest[0]->target = (char *)other->targetname;
	t488.now = *t488_nest[0];
}

static void
t488_nest_child(void *arg)
{
	static mframe_t frames[] = {{t488_nest_step, 0, t488_nest_late}};
	static mmove_t move = {0, 0, frames, NULL}, ends = {0, 0, frames, t488_nest_end};
	static const char *const comes[] = {NULL, "info_notnull", "monster_berserk", "monster_soldier"};
	edict_t was[2], *ent, *other;
	int i, k, health;

	t488_start();

	/* the train is on its way */
	for (i = 0; i < 5; i++)
	{
		ge->RunFrame();
	}

	t488_nest[0] = t472_named("one");
	t488_nest[1] = t472_named("two");

	for (k = 0; k < 4 * (int)ARRLEN(comes); k++)
	{
		t488_takes = k & 3;
		t488.next = comes[k / 4];

		for (i = 0; i < 2; i++)
		{
			ent = t488_nest[i];
			was[i] = *ent;
			ent->monsterinfo.currentmove = &move;
			t488_goes_on[i] = 0;
		}

		t488_nest[0]->think(t488_nest[0]);

		for (i = 0; i < 2; i++)
		{
			T_EQ_INT(t488_goes_on[i], !(t488_takes & (1 << i)));
			SV_UnlinkEdict(t488_nest[i]);
			memset(&was[i].area, 0, sizeof(was[i].area));
			t488_put(t488_nest[i], &was[i]);
		}
	}

	for (k = 0; k < (int)ARRLEN(comes); k++)
	{
		t488.next = comes[k];
		ent = t488_nest[0];
		ent->monsterinfo.currentmove = &ends;
		ent->s.frame = 0;
		ent->think(ent);
		T_CHECK(memcmp(ent, &t488.now, sizeof(*ent)) == 0);
		t488_put(ent, &was[0]);
	}

	/* the hidden one is let out where the second one stands */
	t488_nest[1]->die = t488_nest_die;
	t488_nest[0] = ent = t472_named("hidden");
	other = t472_named("three");
	health = other->health;
	ent->use(ent, &ge->edicts[1], &ge->edicts[1]);
	ent->think(ent);
	T_CHECK(memcmp(ent, &t488.now, sizeof(*ent)) == 0);
	T_EQ_INT(other->health, health);

	/* a train comes to its corner */
	for (k = 0; k < (int)ARRLEN(comes); k++)
	{
		t488.next = comes[k];
		t488_nest[0] = ent = t472_find("func_train");
		was[0] = *ent;
		memset(&was[0].area, 0, sizeof(was[0].area));
		ent->target_ent = t472_named("corner");
		t472_named("last")->use = t488_nest_use;
		T_REQUIRE(ent->moveinfo.endfunc != NULL);
		ent->moveinfo.endfunc(ent);
		T_CHECK(!ent->moveinfo.endfunc && (memcmp(ent, &t488.now, sizeof(*ent)) == 0));
		t488_put(ent, &was[0]);
	}

	printf("t450 end\n");
}

/* What goes on after a use or a hit that removes the one it is played for:
   "s" goes, and the target "swap" or the death of "box" takes it away. */
static void
t488_use(edict_t *self, edict_t *other, edict_t *activator)
{
	t488_die(NULL, NULL, NULL, 0, NULL);
}

static void
t488_use_late(edict_t *self, edict_t *other, edict_t *activator)
{
	t488.late++;
}

static void
t488_touch_late(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	t488.late += (other == t488.self) && other->inuse;
}

static void
t488_think_gone(edict_t *self)
{
	t488_die(NULL, NULL, NULL, 0, NULL);
}

static void
t488_by_use(edict_t *self)
{
	self->use(self, t488.player, t488.player);
}

static void
t488_by_late_use(edict_t *self)
{
	self->use(self, t488.player, t488.player);
	self->think(self);
}

static void
t488_by_touch(edict_t *self)
{
	t488.player->movetarget = self;
	self->touch(self, t488.player, NULL, NULL);
}

/* The corner goes, and who came there goes on behind it, with no stop. */
static void
t488_by_corner(edict_t *self)
{
	t488_by_touch(self);
	T_CHECK(t488.player->movetarget == t472_named("late"));
	T_CHECK(t488.player->monsterinfo.pausetime == 0);
}

/* Who comes to a corner goes. */
static void
t488_by_arrival(edict_t *self)
{
	edict_t *corner = t472_named("corner");

	self->movetarget = corner;
	corner->touch(corner, self, NULL, NULL);
}

/* A bomb falls, and is there. */
static void
t488_by_bomb(edict_t *self)
{
	self->use(self, t488.player, t488.player);
	self->touch(self, ge->edicts, NULL, NULL);
}

static void
t488_by_barrel(edict_t *self)
{
	self->die(self, t488.player, t488.player, 10, self->s.origin);
	self->think(self);
}

/* The last second of a clock. */
static void
t488_by_clock(edict_t *self)
{
	self->health = self->count;
	self->think(self);
}

static void
t488_by_block(edict_t *self)
{
	edict_t *door = t472_named("door");

	self->die = t488_die;
	door->blocked(door, self);
}

static void
t488_by_think(edict_t *self)
{
	self->movetype = MOVETYPE_TOSS;
	self->think = t488_think_gone;
	self->nextthink = FRAMETIME;
	ge->RunFrame();
}

/* A trigger. */
static void
t488_trap(const vec3_t at, void (*touch)(edict_t *, edict_t *, const cplane_t *, const csurface_t *))
{
	edict_t *box = t472_named("box");

	SV_UnlinkEdict(box);
	VectorCopy(at, box->s.origin);
	box->solid = SOLID_TRIGGER;
	box->movetype = MOVETYPE_NONE;
	box->think = NULL;
	box->touch = touch;
	SV_LinkEdict(box);
}

/* It falls on the floor, and there is a trigger where the new one is. */
static void
t488_by_fall(edict_t *self)
{
	t488_trap(t488_class("target_spawner")->s.origin, t488_touch_late);
	self->movetype = MOVETYPE_TOSS;
	self->groundentity = NULL;
	self->think = NULL;
	self->touch = t488_swap;
	self->velocity[2] = -900;
	ge->RunFrame();
}

/* One flies at the other. */
static void
t488_fly(edict_t *ent, edict_t *at)
{
	SV_UnlinkEdict(ent);
	VectorCopy(at->s.origin, ent->s.origin);
	ent->s.origin[0] -= 50;
	ent->movetype = MOVETYPE_FLY;
	ent->groundentity = NULL;
	ent->clipmask = MASK_SHOT;
	ent->think = at->think = NULL;
	ent->touch = NULL;
	ent->velocity[0] = 900;
	SV_LinkEdict(ent);
}

/* It is in the way of something that flies. */
static void
t488_by_bump(edict_t *self)
{
	edict_t *box = t472_named("box");

	t488_fly(box, self);
	self->touch = t488_swap;
	ge->RunFrame();
	T_EQ_INT((int)(box->s.origin[0] + 350), 90); /* its whole way */
}

static void
t488_touch_both(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	t488_free(other);
	t488_die(NULL, NULL, NULL, 0, NULL);
}

/* It flies at something, and both are gone. */
static void
t488_by_crash(edict_t *self)
{
	edict_t *box = t472_named("box");

	t488_fly(self, box);
	self->touch = t488_touch_both;
	ge->RunFrame();
	T_CHECK(!box->inuse);
}

static void
t488_touch_empty(edict_t *self, edict_t *other, const cplane_t *plane, const csurface_t *surf)
{
	self->touch = NULL;
}

/* It is gone, and what it flew at is there. That is told of an empty slot, as
   a grenade is that a rocket hits, and of nothing new. */
static void
t488_by_arrow(edict_t *self)
{
	edict_t *box = t472_named("box");

	t488_fly(self, box);
	self->touch = t488_swap;
	box->touch = t488.next ? t488_touch_late : t488_touch_empty;
	ge->RunFrame();
	T_CHECK(t488.next || !box->touch);
}

/* It is hit by something that flies. */
static void
t488_by_shot(edict_t *self)
{
	edict_t *box = t472_named("box");

	t488_fly(box, self);
	box->touch = t488_swap;
	ge->RunFrame();
}

/* A player is in two triggers, and the first one takes the second one away. */
static void
t488_by_trigger(edict_t *self)
{
	usercmd_t cmd = {0};

	t488_trap(t488.player->s.origin, t488_swap);
	SV_UnlinkEdict(self);
	VectorCopy(t488.player->s.origin, self->s.origin);
	self->solid = SOLID_TRIGGER;
	self->touch = t488_touch_late;
	SV_LinkEdict(self);
	cmd.msec = 10;
	ge->ClientThink(t488.player, &cmd);
}

/* A player stands on something and runs into it, and what they stand on takes it away. */
static void
t488_by_run(edict_t *self)
{
	edict_t *box = t472_named("box"), *player = t488.player;
	usercmd_t cmd = {0};

	SV_UnlinkEdict(self);
	VectorCopy(box->s.origin, self->s.origin);
	self->s.origin[0] += 40;
	self->s.origin[2] += 40;
	self->touch = t488_touch_late;
	SV_LinkEdict(self);
	SV_UnlinkEdict(player);
	VectorCopy(box->s.origin, player->s.origin);
	player->s.origin[2] += 64.125f;
	SV_LinkEdict(player);
	box->touch = t488_swap;
	cmd.msec = 200;
	cmd.forwardmove = 400;
	ge->ClientThink(player, &cmd);
	VectorCopy(player->velocity, t488.pushed);
}

static void
t488_by_hurt(edict_t *self)
{
	static mframe_t frame = {NULL, 0, NULL};
	static mmove_t still = {0, 0, &frame, NULL};

	self->monsterinfo.currentmove = &still;
	self->air_finished = (t272_contents & (CONTENTS_LAVA | CONTENTS_SLIME)) ? 1e9f : -1;
	self->damage_debounce_time = 0;
	self->health = 1;
	self->die = t488_die;
	self->think(self);
}

/* What a spawner brings has its speed. */
static void
t488_by_spawn(edict_t *self)
{
	edict_t *ent = ge->edicts;

	t488_by_use(self);

	while (!ent->inuse || (strcmp(ent->classname, "info_notnull") != 0) || (ent->s.origin[0] != -300))
	{
		ent++;
		T_REQUIRE(ent < &ge->edicts[ge->num_edicts]);
	}

	T_EQ_INT((int)ent->velocity[0], 9);
}

/* It is the victim of a berserker. */
static void
t488_by_claw(edict_t *self)
{
	edict_t *claw = t472_named("door");
	const mmove_t *move;
	int i;

	self->die = t488_die;
	self->health = 1;
	claw->enemy = self;
	claw->monsterinfo.melee(claw);
	move = claw->monsterinfo.currentmove;

	for (i = 0; i <= move->lastframe - move->firstframe; i++)
	{
		if (move->frame[i].thinkfunc)
		{
			move->frame[i].thinkfunc(claw);
		}
	}
}

/* The first step of whom a medic wakes up. */
static void
t488_by_waking(edict_t *self)
{
	const mmove_t *move;

	self->enemy = t472_named("door");
	self->monsterinfo.aiflags |= AI_MEDIC;
	self->monsterinfo.attack(self);
	move = self->monsterinfo.currentmove;
	t488_trap(self->enemy->s.origin, t488_swap);
	self->s.frame = move->firstframe + 17;
	move->frame[17].thinkfunc(self);
	T_CHECK(!(t488.player->monsterinfo.aiflags & AI_RESURRECTING));
}

/* A door carries it into a trigger, and then the next door of the team is stopped. */
static void
t488_by_team(edict_t *self)
{
	edict_t *door = t472_named("door"), *next = t472_named("next"), *late = t472_named("late");

	SV_UnlinkEdict(late);
	VectorCopy(self->s.origin, late->s.origin);
	VectorSet(late->maxs, 9, 9, 9);
	late->solid = SOLID_TRIGGER;
	late->touch = t488_swap;
	SV_LinkEdict(late);
	self->think = NULL;
	self->groundentity = door;
	self->groundentity_linkcount = door->linkcount;
	door->teamchain = next;
	door->velocity[2] = 80;
	next->flags |= FL_TEAMSLAVE;
	next->movetype = MOVETYPE_STOP;
	next->velocity[2] = 80;
	next->blocked = NULL;
	ge->RunFrame();
	T_CHECK(door->velocity[2] == 80);
}

/* The same, and nothing stops them; there is a trigger where the new one is. */
static void
t488_by_free_team(edict_t *self)
{
	t488_trap(t488_class("target_spawner")->s.origin, t488_touch_late);
	t488_by_team(self);
}

typedef struct
{
	const char *name, *ents, *next; /* its own class, if that needs nothing of the map */
	void (*play)(edict_t *self);
	int contents;
} t488_gone_t;

static void
t488_gone_child(void *arg)
{
	const t488_gone_t *map = arg;
	edict_t *self, *box, *near;
	int i, health[2];

	t450_start();
	t488_seed();
	t488.player = &ge->edicts[1];
	t488.self = self = t472_named("s");

	for (i = 1; i < ge->num_edicts; i++)
	{
		ge->edicts[i].flags |= FL_GODMODE | FL_NOTARGET;
	}

	for (i = 0; i < 3; i++)
	{
		ge->RunFrame();
	}

	for (i = 1; i < ge->num_edicts; i++)
	{
		ge->edicts[i].flags &= ~FL_GODMODE;
	}

	for (i = 0; i < MAX_ITEMS; i++)
	{
		t488.player->client->pers.inventory[i] = 1;
	}

	t472_named("swap")->use = t488_use;
	t472_named("late")->use = t488_use_late;
	box = t472_named("box");
	near = t472_named("near");
	box->health = 1;
	box->die = t488_die;
	t488.was_self = *self;
	t488.next = t488_what;
	health[0] = near->health;
	health[1] = t488.player->health;
	map->play(self);
	T_EQ_INT(t488.removed, 1);
	t488_over(map->name, 0, 0, 0);
	T_EQ_INT(near->health, health[0]);
	T_CHECK(t488.player->health >= health[1]);
	printf("t450 end\n");
}

TEST(game_what_goes_on_after_a_use_or_a_hit)
{
#define T488_TARGETS(class, more) T488_NAMED(class, "\"target\" \"swap\"\n" more)
#define T488_BOX T488_NAMED("misc_explobox", "\"origin\" \"-300 -200 32\"\n")
#define T488_DOOR(class) T488_BOX "{\n\"classname\" \"" class "\"\n\"targetname\" \"door\"\n\"model\" \"*1\"\n}\n"
#define T488_SWIMS(class) T488_NAMED(class, "\"origin\" \"-300 -200 32\"\n")
#define T488_BRUSH(class, flags) \
	T488_NAMED(class, "\"model\" \"*1\"\n\"origin\" \"-300 200 90\"\n\"spawnflags\" \"" flags "\"\n")
	static const t488_gone_t maps[] = {
		{"a secret", T488_TARGETS("target_secret", ""), "target_secret", t488_by_use},
		{"a goal", T488_TARGETS("target_goal", ""), "target_goal", t488_by_use},
		{"an explosion", T488_TARGETS("target_explosion", "\"delay\" \"9\"\n"), "target_explosion", t488_by_late_use},
		{"the blast of an explosion", T488_NAMED("target_explosion", "\"origin\" \"-300 200 60\"\n\"dmg\" \"100\"\n"),
			"target_explosion", t488_by_use},
		{"a lock", T488_TARGETS("trigger_key", "\"item\" \"key_blue_key\"\n"), "trigger_key", t488_by_use},
		{"an item", T488_TARGETS("item_adrenaline", "\"origin\" \"-300 -200 32\"\n"), "item_adrenaline", t488_by_touch},
		{"a killbox", T488_NAMED("func_killbox", "\"model\" \"*1\"\n\"origin\" \"-300 200 90\"\n"), "monster_soldier", t488_by_use},
		{"in a door", T488_DOOR("func_door"), "misc_explobox", t488_by_block},
		{"in a plat", T488_DOOR("func_plat"), "misc_explobox", t488_by_block},
		{"in a train", T488_DOOR("func_train"), "misc_explobox", t488_by_block},
		{"in a secret door", T488_DOOR("func_door_secret"), "misc_explobox", t488_by_block},
		{"a thought in the air", T488_BOX, "misc_explobox", t488_by_think},
		{"a fall", T488_BOX, "misc_explobox", t488_by_fall},
		{"in the way", T488_BOX, "misc_explobox", t488_by_bump},
		{"a crash", T488_BOX, "misc_explobox", t488_by_crash},
		{"an arrow", T488_BOX, "misc_explobox", t488_by_arrow},
		{"a target", T488_BOX, "misc_explobox", t488_by_shot},
		{"the second trigger", T488_BOX, "misc_explobox", t488_by_trigger},
		{"what a player runs into", T488_BOX, "misc_explobox", t488_by_run},
		{"under water", T488_SWIMS("monster_soldier"), "monster_soldier", t488_by_hurt, CONTENTS_WATER},
		{"a fish on land", T488_SWIMS("monster_flipper"), "monster_flipper", t488_by_hurt},
		{"in lava", T488_SWIMS("monster_soldier"), "monster_soldier", t488_by_hurt, CONTENTS_LAVA},
		{"in slime", T488_SWIMS("monster_soldier"), "monster_soldier", t488_by_hurt, CONTENTS_SLIME},
		{"a corner", T488_NAMED("path_corner", "\"target\" \"late\"\n\"pathtarget\" \"swap\"\n\"wait\" \"5\"\n"),
			"monster_soldier", t488_by_corner},
		{"at a corner", T488_BOX "{\n\"classname\" \"path_corner\"\n\"targetname\" \"corner\"\n"
			"\"target\" \"late\"\n\"pathtarget\" \"swap\"\n}\n", "misc_explobox", t488_by_arrival},
		{"a point of combat", T488_NAMED("point_combat", "\"pathtarget\" \"swap\"\n"), "point_combat", t488_by_touch},
		{"a wall that appears", T488_BRUSH("func_wall", "1"), "monster_soldier", t488_by_use},
		{"something that falls", T488_BRUSH("func_object", "1"), "monster_soldier", t488_by_use},
		{"a wall to blow up", T488_BRUSH("func_explosive", "1"), "monster_soldier", t488_by_use},
		{"the blast of a wall", T488_BRUSH("func_explosive", "0\"\n\"dmg\" \"100"), "monster_soldier", t488_by_use},
		{"a wall that is blown up", T488_TARGETS("func_explosive", "\"model\" \"*1\"\n"), "monster_soldier", t488_by_use},
		{"a barrel", T488_NAMED("misc_explobox", "\"origin\" \"-300 100 32\"\n"), "misc_explobox", t488_by_barrel},
		{"a bomb", T488_TARGETS("misc_viper_bomb", ""), "misc_viper_bomb", t488_by_bomb},
		{"the blast of a bomb", T488_NAMED("misc_viper_bomb", "\"origin\" \"-300 200 90\"\n\"dmg\" \"100\"\n"),
			"misc_viper_bomb", t488_by_bomb},
		{"a clock", T488_NAMED("func_clock", "\"target\" \"late\"\n\"pathtarget\" \"swap\"\n"
			"\"spawnflags\" \"1\"\n\"count\" \"9\"\n"), "monster_soldier", t488_by_clock},
		{"a crosslevel trigger", T488_TARGETS("target_crosslevel_trigger", "\"spawnflags\" \"1\"\n"),
			"target_crosslevel_trigger", t488_by_use},
		{"a trigger that hurts", T488_BRUSH("trigger_hurt", "3\"\n\"dmg\" \"100"), "monster_soldier", t488_by_use},
		{"a spawner", T488_NAMED("target_spawner", "\"target\" \"info_notnull\"\n\"speed\" \"9\"\n"
			"\"origin\" \"-300 200 20\"\n"), "monster_soldier", t488_by_spawn},
		{"a victim", T488_SWIMS("monster_soldier") "{\n\"classname\" \"monster_berserk\"\n\"targetname\" \"door\"\n"
			"\"origin\" \"-300 -250 32\"\n}\n", "monster_soldier", t488_by_claw},
		{"a medic", T488_SWIMS("monster_medic") "{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"door\"\n"
			"\"origin\" \"-300 -100 32\"\n}\n", "monster_medic", t488_by_waking},
#define T488_TEAM T488_DOOR("func_door") "{\n\"classname\" \"func_door\"\n\"targetname\" \"next\"\n" \
	"\"model\" \"*1\"\n\"origin\" \"-300 200 90\"\n}\n"
		{"on a door of a team", T488_TEAM, "misc_explobox", t488_by_team},
		{"on a door of a team that opens", T488_TEAM, "misc_explobox", t488_by_free_team},
	};
	int i, k;

	t450_module();

	for (i = 0; i < (int)ARRLEN(maps); i++)
	{
		const char *const comes[] = {NULL, maps[i].next, "monster_berserk", "info_notnull"};

		for (k = 0; k < (int)ARRLEN(comes); k++)
		{
			t272_contents = maps[i].contents;
			t488_what = comes[k];
			t488_run(maps[i].name, va("%s%s", maps[i].ents,
				"{\n\"classname\" \"misc_explobox\"\n\"targetname\" \"box\"\n\"origin\" \"-300 200 32\"\n}\n"
				"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"near\"\n\"origin\" \"300 -240 60\"\n}\n"
				"{\n\"classname\" \"info_notnull\"\n\"targetname\" \"swap\"\n}\n"
				"{\n\"classname\" \"info_notnull\"\n\"targetname\" \"late\"\n}\n"
				"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n}\n"
				"{\n\"classname\" \"target_spawner\"\n\"origin\" \"300 -300 60\"\n}\n"), t488_gone_child, (void *)&maps[i]);
		}
	}

	t272_contents = 0;
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

TEST(game_monster_frame_in_the_frame_of_another)
{
	t450_module();
	t488_run("two soldiers", "{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"one\"\n\"origin\" \"-300 0 32\"\n}\n"
		"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"two\"\n\"origin\" \"-300 200 32\"\n}\n"
		"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"three\"\n\"origin\" \"-300 -200 32\"\n}\n"
		"{\n\"classname\" \"monster_soldier\"\n\"targetname\" \"hidden\"\n\"origin\" \"-300 200 32\"\n"
		"\"spawnflags\" \"2\"\n}\n"
		"{\n\"classname\" \"func_train\"\n\"model\" \"*1\"\n\"target\" \"corner\"\n\"speed\" \"9\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"corner\"\n\"origin\" \"200 200 80\"\n"
		"\"target\" \"end\"\n\"pathtarget\" \"last\"\n}\n"
		"{\n\"classname\" \"path_corner\"\n\"targetname\" \"end\"\n\"origin\" \"200 300 80\"\n}\n"
		"{\n\"classname\" \"info_notnull\"\n\"targetname\" \"last\"\n}\n"
		"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n}\n"
		"{\n\"classname\" \"target_spawner\"\n\"origin\" \"300 -300 60\"\n}\n", t488_nest_child, NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The enemy of a monster goes away at any time: there is none, its slot is free,
   or something else is in it. Every function of every monster is called with
   each of them (FIX488). */
TEST(game_monsters_without_an_enemy)
{
	static const char *const monsters[] = {
		"misc_insane", "monster_berserk", "monster_boss2", "monster_brain", "monster_chick", "monster_flipper",
		"monster_floater", "monster_flyer", "monster_gladiator", "monster_gunner", "monster_hover",
		"monster_infantry", "monster_jorg", "monster_makron", "monster_medic", "monster_mutant",
		"monster_parasite", "monster_soldier", "monster_soldier_light", "monster_soldier_ss",
		"monster_supertank", "monster_tank", "monster_tank_commander",
		"monster_boss3_stand", "monster_commander_body" /* no moves, only for the save */
	};
	const unsigned saved = t_child_timeout;
	const char *at;
	int i, n, moves = 0;

	t450_module();
	t_child_timeout = 60; /* a child plays every frame of every move: slow on a busy host */

	for (i = 0; i < (int)ARRLEN(monsters); i++)
	{
		t488_run(monsters[i], va("{\n\"classname\" \"%s\"\n\"origin\" \"-300 0 60\"\n}\n"
				"{\n\"classname\" \"misc_explobox\"\n\"origin\" \"300 300 32\"\n}\n"
				"{\n\"classname\" \"light\"\n\"targetname\" \"l\"\n\"origin\" \"300 0 32\"\n}\n"
				"{\n\"classname\" \"trigger_relay\"\n\"targetname\" \"r\"\n}\n"
				"{\n\"classname\" \"target_spawner\"\n\"origin\" \"300 -300 60\"\n}\n",
				monsters[i]), t488_monster_child, (void *)monsters[i]);
		T_CHECK((i >= (int)ARRLEN(monsters) - 2) || !strstr(t472_out, "t488 0 moves"));

		for (at = t472_out; (at = strstr(at, "t488 ")) != NULL; at += 5)
		{
			moves += (sscanf(at, "t488 %d moves,", &n) == 1) ? n : 0;
		}
	}

	t_child_timeout = saved;

	/* in all classes together; what a red means is said at T488_MOVES */
	if (moves < T488_MOVES)
	{
		t_fail(__FILE__, __LINE__, "the search found %d moves, at least %d expected",
			moves, T488_MOVES);
	}

	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* Saves and loads the level as it is: a refused save ends the server. */
static void
t488_again(const char *class, const char *when)
{
	static int saves;

	ge->edicts[0].count = ++saves;
	t450_exec("save t450ok");
	ge->edicts[0].count = 0;
	t450_exec("load t450ok");

	if ((Com_ServerState() != T450_RUNS) || (ge->edicts[0].count != saves))
	{
		t_fail(__FILE__, __LINE__, "%s, %s: not saved and loaded", class, when);
		exit(5);
	}

	t450_join();
}

static void
t488_frames(int frames)
{
	usercmd_t cmd = {0};

	cmd.msec = 100;
	cmd.lightlevel = 255;

	while (frames-- > 0)
	{
		ge->ClientThink(&ge->edicts[1], &cmd);
		ge->RunFrame();
	}
}

/* The next one of the class that is no corpse, behind this number, or 0. */
static int
t488_next(const char *class, int i)
{
	while (++i < ge->num_edicts)
	{
		const edict_t *ent = &ge->edicts[i];

		if (ent->inuse && ent->classname && (strcmp(ent->classname, class) == 0) && !ent->deadflag)
		{
			return i;
		}
	}

	return 0;
}

/* Every second monster of the class dies, or all of them and the corpses are
   blown to pieces. False if there is one that cannot. */
static qboolean
t488_all_die(const char *class, qboolean gib)
{
	edict_t *ent, *player = &ge->edicts[1];
	int i, n = 0;

	for (i = t488_next(class, 0); i; i = t488_next(class, i))
	{
		ent = &ge->edicts[i];

		if (!ent->die)
		{
			return false;
		}

		if (gib || (n++ & 1))
		{
			ent->enemy = player;
			ent->health = gib ? -9999 : 0;
			ent->die(ent, player, player, gib ? 9999 : 10, ent->s.origin);
		}
	}

	for (i = 2; gib && (i < ge->num_edicts); i++)
	{
		ent = &ge->edicts[i];

		if (ent->inuse && ent->die && ent->deadflag && (ent->svflags & SVF_MONSTER))
		{
			ent->health = -9999;
			ent->die(ent, player, player, 9999, ent->s.origin);
		}
	}

	return true;
}

static void
t488_states_child(void *arg)
{
	static const int frames[] = {0, 1, 9, 30, 100};
	const char *class = arg;
	edict_t *ent;
	int i, k, gib;

	Cvar_FullSet("skill", "1", CVAR_LATCH);
	t488_start();
	ge->edicts[1].flags |= FL_GODMODE | FL_NOTARGET;
	t488_again(class, "at the start");
	t488_frames(10);

	/* each of them has started, but for those that wait for a use */
	for (i = t488_next(class, 0); i; i = t488_next(class, i))
	{
		ent = &ge->edicts[i];
		T_CHECK(!ent->monsterinfo.run || ent->targetname || (ent->nextthink > 0));
	}

	t488_again(class, "standing");

	/* one that comes later, before its first think, and one that a use lets out */
	ent = t472_named("n");
	ent->use(ent, &ge->edicts[1], &ge->edicts[1]);
	t488_again(class, "just spawned");

	for (i = 0; (ent = t472_named("hidden")) != NULL; i++)
	{
		if (ent->use)
		{
			ent->use(ent, &ge->edicts[1], &ge->edicts[1]);
		}

		ent->targetname = NULL;
		t488_again(class, "just let out");
	}

	T_EQ_INT(i, 4);
	t488_frames(2);

	/* they fight */
	ge->edicts[1].flags &= ~FL_NOTARGET;

	for (i = t488_next(class, 0); i; i = t488_next(class, i))
	{
		ent = &ge->edicts[i];

		if (ent->monsterinfo.run && !(ent->monsterinfo.aiflags & AI_GOOD_GUY))
		{
			ent->enemy = &ge->edicts[1];
			ent->monsterinfo.run(ent);
		}
	}

	for (k = 0; k < 3; k++)
	{
		t488_frames(9);
		t488_again(class, "in a fight");
	}

	for (gib = 0; (gib < 2) && t488_all_die(class, gib); gib++)
	{
		for (k = 0; k < (int)ARRLEN(frames); k++)
		{
			t488_frames(frames[k]);
			t488_again(class, gib ? "gibbed" : "dying");
		}

		T_CHECK(strcmp(class, "monster_jorg") || t488_next("monster_makron", 0));
	}

	printf("t450 end\n");
}

/* A save of the game itself is never refused: each class, with each of its
   spawn flags, is saved and loaded in all that it comes to (FIX488). */
TEST(savegame_monsters_in_every_state)
{
	static const char *const monsters[] = {
		"misc_insane", "monster_berserk", "monster_boss2", "monster_brain", "monster_chick", "monster_flipper",
		"monster_floater", "monster_flyer", "monster_gladiator", "monster_gunner", "monster_hover",
		"monster_infantry", "monster_jorg", "monster_makron", "monster_medic", "monster_mutant",
		"monster_parasite", "monster_soldier", "monster_soldier_light", "monster_soldier_ss",
		"monster_supertank", "monster_tank", "monster_tank_commander",
		"monster_boss3_stand", "monster_commander_body", "turret_driver"
	};
	/* 1 waits, 2 is let out by a use, 4 sees at once; of misc_insane 4 crawls,
	   8 is crucified, 16 stands its ground and 32 always stands */
	static const int flags[] = {0, 1, 4, 5, 8, 16, 20, 32, 2, 3, 6, 10};
	static char ents[8192];
	const unsigned saved = t_child_timeout;
	int i, k, len;

	t450_module();
	t_child_timeout = 60; /* each child saves and loads 20 times: slow on a busy host */

	for (i = 0; i < (int)ARRLEN(monsters); i++)
	{
		len = snprintf(ents, sizeof(ents), T472_TURRET "{\n\"classname\" \"target_spawner\"\n"
				"\"targetname\" \"n\"\n\"target\" \"%s\"\n\"origin\" \"-200 -300 60\"\n}\n", monsters[i]);

		for (k = 0; k < (int)ARRLEN(flags); k++)
		{
			len += snprintf(ents + len, sizeof(ents) - len, "{\n\"classname\" \"%s\"\n\"spawnflags\" \"%d\"\n"
					"\"origin\" \"%d %d 60\"\n\"target\" \"b\"\n%s}\n", monsters[i], flags[k], (k / 4) * 150 - 350,
					(k % 4) * 150 - 200, (flags[k] & 2) ? "\"targetname\" \"hidden\"\n" : "");
		}

		t488_run(monsters[i], ents, t488_states_child, (void *)monsters[i]);
	}

	t_child_timeout = saved;
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

/* The soldier of the save t450bad dies. */
static void
t488_dies_child(void *arg)
{
	edict_t *ent;

	t450_exec("load t450bad");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
	ent = t472_find("monster_soldier");
	ent->health = 0;
	ent->die(ent, &ge->edicts[1], &ge->edicts[1], 10, ent->s.origin);
	t488_frames(30);
	printf("t450 end\n");
}

/* Two in one place that a laser hurts, whatever their death does. */
static void
t488_laser_child(void *arg)
{
	edict_t *gunner, *laser;
	int health;

	t450_exec("load t450bad");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
	gunner = t472_find("monster_gunner");
	health = gunner->health;
	laser = t472_named("z");
	laser->use(laser, laser, laser);
	T_CHECK((gunner->health < health) || !gunner->takedamage);
	t488_frames(5);
	printf("t450 end\n");
}

/* A save made by hand names a function of something else for a field (FIX488). */
TEST(savegame_function_of_something_else)
{
	static const char *const thinks[] = {
		"droptofloor", "walkmonster_start_go", "flymonster_start_go", "swimmonster_start_go",
		"monster_triggered_spawn"
	};
	static const char *const dies[] = {
		"player_die", "door_killed", "button_killed", "door_secret_die", "func_explosive_explode",
		"barrel_delay", "gib_die", "debris_die", "commander_body_die", "misc_deadsoldier_die",
		"body_die", "turret_driver_die", "makron_torso_die", "makron_die", "jorg_die", "boss2_die",
		"supertank_die", "tank_die", "gladiator_die", "berserk_die", "brain_die", "chick_die",
		"flipper_die", "floater_die", "flyer_die", "gunner_die", "hover_die", "infantry_die",
		"insane_die", "medic_die", "mutant_die", "parasite_die", "soldier_die"
	};
	char out[16384];
	int i, item;

	t450_save("{\n\"classname\" \"target_laser\"\n\"origin\" \"300 300 40\"\n\"angle\" \"-1\"\n"
		"\"spawnflags\" \"1\"\n\"health\" \"50\"\n}\n"
		"{\n\"classname\" \"monster_gunner\"\n\"origin\" \"200 -400 32\"\n}\n"
		"{\n\"classname\" \"monster_chick\"\n\"origin\" \"200 -400 32\"\n}\n"
		"{\n\"classname\" \"target_laser\"\n\"origin\" \"100 -400 40\"\n\"targetname\" \"z\"\n\"dmg\" \"1\"\n}\n");
	t450_read("game.ssv");
	item = t450_int(T450_CLIENT(pers.weapon));
	t450_read("t450.sav");

	for (i = 0; i < (int)ARRLEN(thinks); i++)
	{
		t488_rename(t450_class("target_laser"), FOFS(think), thinks[i]);
		t450_load(thinks[i], i, NULL);
	}

	/* the blaster, which the player holds, is an item without a model */
	i = t450_class("target_laser") + (int)sizeof(int) + (int)FOFS(item);
	memcpy(t450_buf + i, &item, sizeof(item));
	t488_rename(t450_class("target_laser"), FOFS(think), "droptofloor");
	t450_load("a laser that is a blaster", item, NULL);
	t450_read("t450.sav");

	t488_rename(t450_class("monster_soldier"), FOFS(die), "player_die");
	T_EQ_INT(t_expect_exit(t488_dies_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t450 end") != NULL);

	/* the death of anything, for two in one place in a laser of 1 */
	for (i = 0; i < (int)ARRLEN(dies); i++)
	{
		t450_read("t450.sav");
		t488_rename(t450_class("monster_gunner"), FOFS(die), dies[i]);
		t450_read_from("t450bad", "t450.sav");
		t488_rename(t450_class("monster_chick"), FOFS(die), dies[i]);

		if ((t_expect_exit(t488_laser_child, NULL, out, sizeof(out)) != 0) || !strstr(out, "t450 end"))
		{
			t_fail(__FILE__, __LINE__, "two that die as %s: %s", dies[i],
				(strlen(out) > 300) ? out + strlen(out) - 300 : out);
		}
	}
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}

static const struct
{
	const char *speed;
	int belt, bolt; /* what comes of it */
} t488_speeds[] = {
	{"200", 200, 200}, {"-150.7", -150, -150}, {"0", 100, 1000}, {"1e30", 1 << 20, 1 << 20},
	{"-1e30", -(1 << 20), -(1 << 20)}, {"inf", 1 << 20, 1 << 20}, {"-inf", -(1 << 20), -(1 << 20)}, {"nan", 100, 0}
};

/* A bolt of the blaster flies along x at this speed. */
static void
t488_bolt(const char *name, int speed)
{
	edict_t *bolt, *ent = t472_named(name);

	ent->use(ent, ent, ent);
	bolt = t472_find("bolt");

	if (bolt->velocity[0] != speed)
	{
		t_fail(__FILE__, __LINE__, "%s: a speed of %g, want %d", name, bolt->velocity[0], speed);
	}

	SV_UnlinkEdict(bolt);
	memset(bolt, 0, sizeof(*bolt));
}

static void
t488_speed_child(void *arg)
{
	static const float bad[] = {1e30f, -INFINITY, NAN};
	const edict_t *belt;
	int i;

	t450_start();

	for (i = 0; i < (int)ARRLEN(t488_speeds); i++)
	{
		belt = t472_named(va("belt%d", i));
		T_EQ_INT(belt->count, t488_speeds[i].belt);
		t488_bolt(va("bolt%d", i), t488_speeds[i].bolt);
	}

	/* what a save can hold */
	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		t472_named(va("bolt%d", i))->speed = bad[i];
	}

	t488_again("target_blaster", "with another speed");
	t488_bolt("bolt0", 1 << 20);
	t488_bolt("bolt1", -(1 << 20));
	t488_bolt("bolt2", 0);
	printf("t450 end\n");
}

/* The speed of a belt and of a bolt is a whole number, whatever the map says (FIX488). */
TEST(map_speeds_of_belts_and_bolts)
{
	static char ents[8192];
	int i, len = 0;

	t450_module();

	for (i = 0; i < (int)ARRLEN(t488_speeds); i++)
	{
		len += snprintf(ents + len, sizeof(ents) - len, "{\n\"classname\" \"func_conveyor\"\n\"model\" \"*1\"\n"
				"\"targetname\" \"belt%d\"\n\"speed\" \"%s\"\n}\n{\n\"classname\" \"target_blaster\"\n"
				"\"origin\" \"-300 0 100\"\n\"targetname\" \"bolt%d\"\n\"speed\" \"%s\"\n}\n",
				i, t488_speeds[i].speed, i, t488_speeds[i].speed);
	}

	t488_run("speeds", ents, t488_speed_child, NULL);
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

/* The stock module's writers, under a limit of the size of a file, or with no
   file left to open (-1): the system refuses it the write, as a full disk does. */
static void (*t554_level)(const char *filename);
static void (*t554_game)(const char *filename, qboolean autosave);
static const char *t554_fails; /* that file, or NULL */
static int t554_size;

static void
t554_write(const char *filename, qboolean autosave)
{
	struct rlimit size, files, low;
	const qboolean fails = t554_fails && !strcmp(filename, t554_fails);

	T_REQUIRE(!getrlimit(RLIMIT_FSIZE, &size) && !getrlimit(RLIMIT_NOFILE, &files));

	if (fails)
	{
		low = (t554_size < 0) ? files : size;
		low.rlim_cur = (t554_size < 0) ? 3 : t554_size;
		T_EQ_INT(setrlimit((t554_size < 0) ? RLIMIT_NOFILE : RLIMIT_FSIZE, &low), 0);
	}

	if (strstr(filename, ".sav"))
	{
		t554_level(filename);
	}
	else
	{
		t554_game(filename, autosave);
	}

	T_CHECK(!setrlimit(RLIMIT_FSIZE, &size) && !setrlimit(RLIMIT_NOFILE, &files));
	T_EQ_INT(access(filename, F_OK) != 0, fails);
}

static void
t554_write_level(const char *filename)
{
	t554_write(filename, false);
}

/* the four files of a slot, in one number */
static unsigned
t554_sum(const char *slot)
{
	static const char *const files[] = {"server.ssv", "game.ssv", "t450.sav", "t450.sv2"};
	unsigned sum = 0;
	size_t i;
	int k;

	for (i = 0; i < ARRLEN(files); i++)
	{
		t450_read_from(slot, files[i]);

		for (k = 0; k < t450_size; k++)
		{
			sum = sum * 31 + t450_buf[k];
		}
	}

	return sum;
}

static void
t554_child(void *arg)
{
	static const char *const files[] = {"t450.sav", "game.ssv"};
	unsigned older;
	int i;

	signal(SIGXFSZ, SIG_IGN);
	t450_start();
	t554_level = ge->WriteLevel;
	t554_game = ge->WriteGame;
	ge->WriteLevel = t554_write_level;
	ge->WriteGame = t554_write;
	t450_exec("save t554s");
	older = t554_sum("t554s");
	t450_play();
	t450_exec("save t554now"); /* 2 */

	for (i = 0; i < 2 * 3; i++)
	{
		/* no file; the first write; the last one, at the close */
		t450_read_from("t554now", files[i / 3]);
		t554_size = (i % 3 == 2) ? t450_size - 1 : (i % 3) - 1;
		t554_fails = files[i / 3];
		t450_exec("save t554s");
		T_EQ_INT(Com_ServerState(), T450_RUNS);
		T_CHECK(t554_sum("t554s") == older);
	}

	/* the game goes on, and into the next level, here the same one */
	t554_fails = files[0];
	t554_size = 0;
	t450_play();
	t450_next_level();
	t450_play();
	t554_fails = NULL;
	t450_exec("save t554now"); /* 3 */
	t450_exec("load t554s");
	T_EQ_INT(Com_ServerState(), T450_RUNS);
	t450_join();
	t450_play();
	printf("t554 end\n");
}

/* The stock module cannot make a file, or write its first or its last byte:
   it says so, the older save is byte for byte what it was, and the game goes
   on. Red before: the first two end the game, and the last one is said to be
   Done. */
TEST(savegame_that_cannot_be_written)
{
	static char out[65536];

	t450_save("");
	T_EQ_INT(t_expect_exit(t554_child, NULL, out, sizeof(out)), 0);
	T_CHECK(strstr(out, "t554 end") != NULL);
	T_EQ_INT(t1_count(out, "Done."), 3);
	T_EQ_INT(t1_count(out, "Couldn't write t450.sav: File too large\n"), 3);
	T_EQ_INT(t1_count(out, "Couldn't write game.ssv: File too large\n"), 2);
	T_EQ_INT(t1_count(out, ": Too many open files\n"), 2);
	T_EQ_INT(t1_count(out, "The save was not made: t450.sav: the game did not write it.\n"), 3);
	T_EQ_INT(t1_count(out, "The save was not made: game.ssv: the game did not write it.\n"), 3);
	T_EQ_INT(t1_count(out, "The level t450 was not kept: t450.sav: the game did not write it.\n"), 1);
	T_CHECK(strstr(out, "Game Error") == NULL);
	T_CHECK(unlink(va("%s/%s", FS_Gamedir(), T450_LIB)) == 0);
}
