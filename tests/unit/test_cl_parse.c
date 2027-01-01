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
 * How many entities a frame may carry (FIX11), and what the server message
 * parser does with a bad configstring index or text:
 *
 * - CL_DeltaEntity in src/client/cl_parse.c refuses an entity once the
 *   frame already holds MAX_EDICTS of them. It is static; the tests
 *   reach it through CL_ParseServerMessage with a real svc_frame
 *   message, as a server sends it.
 * - S_BuildSoundList in src/client/sound/sound.c never writes more than
 *   maxsounds entries, however many entities the frame has. The array in
 *   the test is exactly maxsounds long, so a write past it is an
 *   out-of-bounds write the address sanitizer reports.
 *
 * =======================================================================
 */

#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/sound/header/local.h"
#include "stub_client.h"

extern qboolean s_active;

static byte msgbuf[65536];

/* The message a server sends for one frame carrying the entities 1..count,
   each as an unchanged delta from the baseline. */
static void
build_frame(int count)
{
	int n;

	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_frame);
	MSG_WriteLong(&net_message, 1);      /* server frame */
	MSG_WriteLong(&net_message, -1);     /* no delta frame: from scratch */
	MSG_WriteByte(&net_message, 0);      /* suppress count */
	MSG_WriteByte(&net_message, 0);      /* no area bits */
	MSG_WriteByte(&net_message, svc_playerinfo);
	MSG_WriteShort(&net_message, 0);     /* no player state fields */
	MSG_WriteLong(&net_message, 0);      /* no stats */
	MSG_WriteByte(&net_message, svc_packetentities);

	for (n = 1; n <= count; n++)
	{
		if (n < 256)
		{
			MSG_WriteByte(&net_message, 0);
			MSG_WriteByte(&net_message, n);
		}
		else
		{
			MSG_WriteByte(&net_message, U_MOREBITS1);
			MSG_WriteByte(&net_message, U_NUMBER16 >> 8);
			MSG_WriteShort(&net_message, n);
		}
	}

	MSG_WriteByte(&net_message, 0);      /* entity 0 ends the list */
	MSG_WriteByte(&net_message, 0);
}

static void
reset_client(void)
{
	stub_client_cvars();
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	SZ_Init(&cls.netchan.message, msgbuf, sizeof(msgbuf));
	cls.state = ca_connected;
	cls.serverProtocol = PROTOCOL_VERSION;
}

/* A frame with exactly MAX_EDICTS entities is a full frame, and is taken. */
TEST(cl_frame_with_max_entities_accepted)
{
	reset_client();
	build_frame(MAX_EDICTS);
	MSG_BeginReading(&net_message);

	CL_ParseServerMessage();

	T_EQ_INT(cl.frame.num_entities, MAX_EDICTS);
	T_CHECK(cl.frame.valid);
	T_EQ_INT(cls.state, ca_active);
	T_EQ_STR(t_console(), "");
}

/* One entity more than that is refused as a protocol error. */
TEST(cl_frame_one_past_max_entities_refused)
{
	reset_client();
	build_frame(MAX_EDICTS + 1);
	MSG_BeginReading(&net_message);

	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("too many entities in frame");
	T_CHECK(cl.frame.num_entities <= MAX_EDICTS);
	T_CHECK(cls.state != ca_active);
}

/* A frame far past the limit is refused at the same point. */
TEST(cl_frame_far_past_max_entities_refused)
{
	reset_client();
	build_frame(4000);
	MSG_BeginReading(&net_message);

	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("too many entities in frame");
	T_CHECK(cl.frame.num_entities <= MAX_EDICTS);
}

/* The sound list for a frame of the given size, in an array exactly
   maxsounds long. Returns how many entries were written (non-zero). */
static int
build_sound_list(int num_entities, int maxsounds)
{
	int *sounds = malloc(maxsounds * sizeof(*sounds));
	int i, written = 0;

	T_REQUIRE(sounds != NULL);
	memset(&cl, 0, sizeof(cl));
	s_ambient = Cvar_Get("s_ambient", "1", 0);
	Cvar_Set("s_ambient", "1");

	for (i = 0; i < MAX_PARSE_ENTITIES; i++)
	{
		memset(&cl_parse_entities[i], 0, sizeof(cl_parse_entities[i]));
		cl_parse_entities[i].sound = i + 1;
	}

	for (i = 0; i < maxsounds; i++)
	{
		sounds[i] = -1;
	}

	cl.frame.num_entities = num_entities;
	cl.frame.parse_entities = 0;
	S_BuildSoundList(sounds, maxsounds);

	for (i = 0; i < maxsounds; i++)
	{
		if (sounds[i] != -1)
		{
			written++;
		}
	}

	free(sounds);
	return written;
}

/* A frame that exactly fills the list fills all of it. */
TEST(sound_list_frame_fills_list)
{
	T_EQ_INT(build_sound_list(MAX_EDICTS, MAX_EDICTS), MAX_EDICTS);
	T_EQ_INT(build_sound_list(1, MAX_EDICTS), 1);
	T_EQ_INT(build_sound_list(0, MAX_EDICTS), 0);
}

/* A frame with more entities than the list has room for is cut at the list. */
TEST(sound_list_frame_past_list_is_cut)
{
	T_EQ_INT(build_sound_list(MAX_EDICTS + 1, MAX_EDICTS), MAX_EDICTS);
	T_EQ_INT(build_sound_list(100000, MAX_EDICTS), MAX_EDICTS);
	T_EQ_INT(build_sound_list(MAX_EDICTS, 10), 10);
	T_EQ_INT(build_sound_list(11, 10), 10);
}

/* A configstring message: svc_configstring, index, text. */
static void
send_configstring(int index, const char *text)
{
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_configstring);
	MSG_WriteShort(&net_message, index);
	MSG_WriteString(&net_message, text);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
}

/* The text of a message that prints, lays out and stuffs, and the
   configstring indexes at and past the end of the table. */
TEST(cl_server_messages_and_configstring_bounds)
{
	char longtext[MAX_QPATH + 8];

	reset_client();

	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_nop);
	MSG_WriteByte(&net_message, svc_print);
	MSG_WriteByte(&net_message, PRINT_HIGH);
	MSG_WriteString(&net_message, "hello from the server\n");
	MSG_WriteByte(&net_message, svc_layout);
	MSG_WriteString(&net_message, "xv 0 yv 0");
	MSG_WriteByte(&net_message, svc_centerprint);
	MSG_WriteString(&net_message, "centered");
	MSG_BeginReading(&net_message);
	t_console_reset();
	CL_ParseServerMessage();
	T_CONSOLE_HAS("hello from the server");
	T_EQ_STR(cl.layout, "xv 0 yv 0");

	/* The last index of the table is taken, the one after it is not. */
	send_configstring(MAX_CONFIGSTRINGS - 1, "last");
	T_EQ_STR(cl.configstrings[MAX_CONFIGSTRINGS - 1], "last");

	t_console_reset();
	send_configstring(MAX_CONFIGSTRINGS, "past");
	T_CONSOLE_HAS("bad index");
	t_console_reset();
	send_configstring(-1, "before");
	T_CONSOLE_HAS("bad index");

	/* A string that fills its entry is taken, one byte longer is not. */
	memset(longtext, 'x', sizeof(longtext));
	longtext[MAX_QPATH - 1] = 0;
	send_configstring(CS_NAME, longtext);
	T_EQ_STR(cl.configstrings[CS_NAME], longtext);

	longtext[MAX_QPATH - 1] = 'x';
	longtext[MAX_QPATH] = 0;
	t_console_reset();
	send_configstring(CS_NAME + 1, longtext);
	T_CONSOLE_HAS("string too long");
	T_EQ_STR(cl.configstrings[CS_NAME + 1], "");
}

/* ---- FIX35: a frame with no old frame, and entity removal ---- */

/* A frame carrying the given records as the entity list. A record is a
   bits byte and an entity number byte. deltaframe is the server frame it
   is coded against, -1 for none. */
static void
build_records(int serverframe, int deltaframe, const int *rec, int nrec)
{
	int i;

	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_frame);
	MSG_WriteLong(&net_message, serverframe);
	MSG_WriteLong(&net_message, deltaframe);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, svc_playerinfo);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteLong(&net_message, 0);
	MSG_WriteByte(&net_message, svc_packetentities);

	for (i = 0; i < nrec; i++)
	{
		MSG_WriteByte(&net_message, rec[i * 2]);
		MSG_WriteByte(&net_message, rec[i * 2 + 1]);
	}

	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_BeginReading(&net_message);
}

static int
frame_entity(int index)
{
	return cl_parse_entities[(cl.frame.parse_entities + index) &
		(MAX_PARSE_ENTITIES - 1)].number;
}

/* A removal record in a frame that has no old frame drops the connection,
   whether it comes after other records or first. */
TEST(cl_removal_without_old_frame_refused)
{
	static const int rec[] = { 0, 3, U_REMOVE, 5, 0, 7 };

	reset_client();
	build_records(1, -1, rec, 3);

	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("removal without an old frame");
	T_CHECK(cls.state != ca_active);
}

TEST(cl_leading_removal_without_old_frame_refused)
{
	static const int rec[] = { U_REMOVE, 1 };

	reset_client();
	build_records(1, -1, rec, 1);

	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("removal without an old frame");
}

/* The other uses of oldframe (the unchanged run before a record, the delta
   from the old entity, the copy of the remainder) are not entered without
   an old frame: every record is taken from the baseline, in order. */
TEST(cl_records_without_old_frame_come_from_baseline)
{
	static const int rec[] = { 0, 3, 0, 4, 0, 200 };

	reset_client();
	build_records(1, -1, rec, 3);

	CL_ParseServerMessage();

	T_EQ_INT(cl.frame.num_entities, 3);
	T_EQ_INT(frame_entity(0), 3);
	T_EQ_INT(frame_entity(2), 200);
}

/* With an old frame, a removal drops that entity and the unchanged ones
   around it are carried over. */
TEST(cl_removal_with_old_frame_removes_entity)
{
	static const int first[] = { 0, 3, 0, 4, 0, 5 };
	static const int second[] = { U_REMOVE, 4 };

	reset_client();
	build_records(1, -1, first, 3);
	CL_ParseServerMessage();
	T_EQ_INT(cl.frame.num_entities, 3);

	build_records(2, 1, second, 1);
	CL_ParseServerMessage();

	T_CHECK(cl.frame.valid);
	T_EQ_INT(cl.frame.num_entities, 2);
	T_EQ_INT(frame_entity(0), 3);
	T_EQ_INT(frame_entity(1), 5);
}

/* ---- FIX12: the player number in svc_serverdata ---- */

static void
build_serverdata(int playernum)
{
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, "");
	MSG_WriteShort(&net_message, playernum);
	MSG_WriteString(&net_message, "level");
	MSG_BeginReading(&net_message);
}

/* ---- FIX169: the game directory in svc_serverdata ---- */

static void
build_serverdata_game(const char *game)
{
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_serverdata);
	MSG_WriteLong(&net_message, PROTOCOL_VERSION);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteString(&net_message, game);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteString(&net_message, "level");
	MSG_BeginReading(&net_message);
}

/* The directory from before the test, as the player's own again: after a plain
   Cvar_Set the name would still count as the server's (Cvar_ServerWrote). */
static void
put_game_back(const char *old)
{
	Cvar_SetByPlayer("game", old);
	T_EQ_INT(Cvar_ServerWrote("game"), TEXT_PLAYER);
}

static void
refused_game(const char *game)
{
	extern cvar_t *fs_gamedirvar;
	char old[MAX_QPATH];

	reset_client();
	Q_strlcpy(old, fs_gamedirvar->string, sizeof(old));
	build_serverdata_game(game);
	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("invalid game directory");
	T_EQ_STR(fs_gamedirvar->string, old);
	T_EQ_STR(cl.gamedir, "");
}

TEST(cl_gamedir_control_byte_refused)
{
	refused_game("x\ny");
}

TEST(cl_gamedir_slash_refused)
{
	refused_game("a/b");
}

TEST(cl_gamedir_dotdot_refused)
{
	refused_game("..");
}

TEST(cl_gamedir_colon_refused)
{
	refused_game("a:b");
}

TEST(cl_gamedir_backslash_refused)
{
	refused_game("a\\b");
}

TEST(cl_gamedir_del_refused)
{
	refused_game("a\x7f" "b");
}

TEST(cl_gamedir_lone_dot_refused)
{
	refused_game(".");
}

TEST(cl_gamedir_empty_accepted)
{
	extern cvar_t *fs_gamedirvar;
	char old[MAX_QPATH];

	reset_client();
	Q_strlcpy(old, fs_gamedirvar->string, sizeof(old));
	build_serverdata_game("");
	CL_ParseServerMessage();
	T_EQ_STR(fs_gamedirvar->string, "");
	T_EQ_STR(cl.gamedir, "");
	put_game_back(old);
}

TEST(fs_gamedirvalid_table)
{
	T_CHECK(FS_GameDirValid(""));
	T_CHECK(FS_GameDirValid("ctf"));
	T_CHECK(!FS_GameDirValid("a:b"));
	T_CHECK(!FS_GameDirValid("a\\b"));
	T_CHECK(!FS_GameDirValid("a\x7f" "b"));
	T_CHECK(!FS_GameDirValid("."));
	T_CHECK(!FS_GameDirValid(".."));
	T_CHECK(!FS_GameDirValid("a/b"));
	T_CHECK(!FS_GameDirValid("x\ny"));
	T_CHECK(!FS_GameDirValid("$x")); /* has a meaning in a line of command text (FIX454) */

	/* the MAX_QPATH cap: 63 bytes are accepted, 64 refused */
	T_CHECK(FS_GameDirValid(
		"012345678901234567890123456789012345678901234567890123456789012"));
	T_CHECK(!FS_GameDirValid(
		"0123456789012345678901234567890123456789012345678901234567890123"));
}

TEST(cl_gamedir_plain_accepted)
{
	extern cvar_t *fs_gamedirvar;
	char old[MAX_QPATH];

	reset_client();
	Q_strlcpy(old, fs_gamedirvar->string, sizeof(old));
	build_serverdata_game("ctf");
	CL_ParseServerMessage();
	T_EQ_STR(fs_gamedirvar->string, "ctf");
	T_EQ_STR(cl.gamedir, "ctf");
	put_game_back(old);
}

/*
 * FIX266: a server whose mod has a '.' in its name, not installed here.
 * The serverdata packet switches to it, its directory is made beside
 * baseq2, and a missing map is asked for and downloaded into it, as on
 * main before the card. The directory, the map and the scrnshot made
 * here are removed again: the suite leaves no file it wrote in the
 * binary's directory.
 */
void CL_ParseDownload(void);

static byte f266_out[1024];
static byte f266_in[64];

TEST(cl_gamedir_dotted_mod_connects_and_downloads)
{
	extern cvar_t *fs_gamedirvar;
	char old[MAX_QPATH];
	char dir[MAX_OSPATH];
	char path[MAX_OSPATH];
	struct stat st;
	void *buf;
	int len;

	reset_client();
	SZ_Init(&cls.netchan.message, f266_out, sizeof(f266_out));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);
	Cvar_Set("cl_nodownload_list", "");
	Q_strlcpy(old, fs_gamedirvar->string, sizeof(old));

	build_serverdata_game("f266.mod");
	t_console_reset();
	CL_ParseServerMessage();
	T_EQ_STR(fs_gamedirvar->string, "f266.mod");
	T_EQ_STR(cl.gamedir, "f266.mod");
	T_CHECK(strstr(t_console(), "Couldn't make") == NULL);

	Q_strlcpy(dir, FS_Gamedir(), sizeof(dir));
	T_CHECK(strlen(dir) > 9 && !strcmp(dir + strlen(dir) - 9, "/f266.mod"));
	T_CHECK(stat(dir, &st) == 0 && S_ISDIR(st.st_mode));

	/* the client asks for the missing map, as on connect */
	T_EQ_INT(FS_LoadFile("maps/f266.bsp", NULL), -1);
	T_CHECK(!CL_CheckOrDownloadFile("maps/f266.bsp"));
	T_EQ_STR(cls.downloadname, "maps/f266.bsp");
	MSG_BeginReading(&cls.netchan.message);
	T_EQ_INT(MSG_ReadByte(&cls.netchan.message), clc_stringcmd);
	T_EQ_STR(MSG_ReadString(&cls.netchan.message), "download maps/f266.bsp");

	/* the server sends it in one chunk. The precache that a connected
	   client goes on with afterwards (CL_RequestNextDownload loads the
	   map's collision model) is not followed here: it would leave the
	   collision state changed for later tests. */
	cls.state = ca_disconnected;
	SZ_Init(&net_message, f266_in, sizeof(f266_in));
	MSG_WriteShort(&net_message, 4);
	MSG_WriteByte(&net_message, 100);
	SZ_Write(&net_message, "IBSP", 4);
	MSG_BeginReading(&net_message);
	CL_ParseDownload();
	T_CHECK(cls.download == NULL);

	len = FS_LoadFile("maps/f266.bsp", &buf);
	T_EQ_INT(len, 4);

	if (len == 4)
	{
		T_EQ_MEM(buf, "IBSP", 4);
		FS_FreeFile(buf);
	}

	snprintf(path, sizeof(path), "%s/maps/f266.bsp", dir);
	T_CHECK(stat(path, &st) == 0 && S_ISREG(st.st_mode));

	put_game_back(old);
	unlink(path);
	snprintf(path, sizeof(path), "%s/maps", dir);
	rmdir(path);
	snprintf(path, sizeof(path), "%s/scrnshot", dir);
	rmdir(path);
	T_EQ_INT(rmdir(dir), 0);
}

TEST(cl_playernum_minus_two_refused)
{
	reset_client();
	build_serverdata(-2);
	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("playernum");
}

TEST(cl_playernum_minus_one_is_cinematic)
{
	reset_client();
	build_serverdata(-1);
	CL_ParseServerMessage();
	T_EQ_INT(cl.playernum, -1);
	T_EQ_STR(t_console(), "");
}

TEST(cl_playernum_zero_joins)
{
	reset_client();
	build_serverdata(0);
	CL_ParseServerMessage();
	T_EQ_INT(cl.playernum, 0);
	T_CONSOLE_HAS("level");
}

/* TASK207: each serverdata parsed counts once. "optimize speed" tells the old game's frames from its demo's by it. */
TEST(cl_serverdata_count_goes_up_by_one)
{
	int before;

	reset_client();
	before = cl_serverdata_count;

	for (int i = 1; i <= 3; i++)
	{
		build_serverdata(0);
		CL_ParseServerMessage();
		T_EQ_INT(cl_serverdata_count, before + i);
	}
}

/* TASK207: the loading plaque of a map change ends at the first frame after the new game's serverdata, also
   when that serverdata repeats the old one's servercount (the attract loop's demo, played again: a demo
   carries the servercount it was recorded with). A frame with no new serverdata leaves it up. */
void CL_Changing_f(void);   /* src/client/cl_network.c */

static void
plaque_case(int old_servercount)
{
	reset_client();
	cls.state = ca_active;
	cl.servercount = old_servercount;
	SCR_BeginLoadingPlaque();
	T_REQUIRE(cls.disable_screen != 0);

	CL_Changing_f();            /* the server's "changing", then one more frame of the old demo */
	T_EQ_INT(cls.state, ca_connected);
	cl.refresh_prepped = true;
	build_frame(1);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cls.state, ca_active);
	T_CHECK(cls.disable_screen != 0);

	build_serverdata(0);        /* its servercount is 1 */
	CL_ParseServerMessage();
	T_EQ_INT(cl.servercount, 1);
	T_CHECK(cls.disable_screen != 0);
	cl.refresh_prepped = true;
	build_frame(1);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();
	T_EQ_INT(cls.state, ca_active);
	T_CHECK(cls.disable_screen == 0);
}

TEST(cl_plaque_ends_after_serverdata_of_another_servercount)
{
	plaque_case(7);
}

TEST(cl_plaque_ends_after_serverdata_of_the_same_servercount)
{
	plaque_case(1);
}

/* the menu's StartGame sets servercount -1 at the initial game start: that plaque ends at the same frame */
TEST(cl_plaque_ends_after_the_initial_game_start)
{
	plaque_case(-1);
}

TEST(cl_playernum_last_client_joins)
{
	reset_client();
	build_serverdata(MAX_CLIENTS - 1);
	CL_ParseServerMessage();
	T_EQ_INT(cl.playernum, MAX_CLIENTS - 1);
	T_CONSOLE_HAS("level");
}

TEST(cl_playernum_max_clients_refused)
{
	reset_client();
	build_serverdata(MAX_CLIENTS);
	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("playernum");
}

/* ---- the client time (FIX39) ---- */

/* One frame with the given number and nothing in it. */
static void
build_numbered_frame(int serverframe)
{
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_frame);
	MSG_WriteLong(&net_message, serverframe);
	MSG_WriteLong(&net_message, -1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, svc_playerinfo);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteLong(&net_message, 0);
	MSG_WriteByte(&net_message, svc_packetentities);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_BeginReading(&net_message);
}

/* The distance from the client time up to the server time. */
static int
time_behind(void)
{
	return (int)((unsigned)cl.frame.servertime - (unsigned)cl.time);
}

/* The frame is taken, its time is the wrapped product, and the client
   time sits in the window just behind it. */
static void
check_frame_number(int serverframe)
{
	reset_client();
	build_numbered_frame(serverframe);
	CL_ParseServerMessage();
	T_EQ_INT(cl.frame.serverframe, serverframe);
	T_EQ_INT(cl.frame.servertime, (int)((unsigned)serverframe * 100u));
	T_CHECK(cl.frame.valid);
	T_CHECK(time_behind() >= 0);
	T_CHECK(time_behind() <= 100);
}

static void
check_frame_number_refused(int serverframe)
{
	reset_client();
	build_numbered_frame(serverframe);
	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("bad frame number");
}

TEST(cl_frame_number_zero)
{
	check_frame_number(0);
	T_EQ_INT(cl.frame.servertime, 0);
}

TEST(cl_frame_number_one)
{
	check_frame_number(1);
	T_EQ_INT(cl.frame.servertime, 100);
}

TEST(cl_frame_number_minus_one_refused)
{
	check_frame_number_refused(-1);
}

TEST(cl_frame_number_int_min_refused)
{
	check_frame_number_refused(INT_MIN);
}

/* The largest number whose product with 100 fits an int. */
TEST(cl_frame_number_last_without_overflow)
{
	check_frame_number(INT_MAX / 100);
	T_EQ_INT(cl.frame.servertime, (INT_MAX / 100) * 100);
	T_EQ_INT(cl.time, cl.frame.servertime - 100);
}

/* One more wraps: the time goes through the edge and the clamp follows. */
TEST(cl_frame_number_first_with_wrap)
{
	check_frame_number(INT_MAX / 100 + 1);
	T_CHECK(cl.frame.servertime < 0);
}

TEST(cl_frame_number_int_max)
{
	check_frame_number(INT_MAX);
}

/* A client time already near the top follows a wrapped server time: it
   is 93 behind modulo 2^32, inside the window, so it is kept. A signed
   comparison would see it far ahead and pull it to the server time. */
TEST(cl_time_follows_server_time_across_wrap)
{
	reset_client();
	cl.time = INT_MAX - 40;
	build_numbered_frame(INT_MAX / 100 + 1);
	CL_ParseServerMessage();
	T_CHECK(cl.frame.servertime < 0);
	T_CHECK(time_behind() >= 0);
	T_CHECK(time_behind() <= 100);
	T_EQ_INT(cl.time, INT_MAX - 40);
}

/* The client time after a frame numbered 10 (server time 1000), from
   the given time before it. */
static int
time_after_frame_ten(int before)
{
	reset_client();
	cl.time = before;
	build_numbered_frame(10);
	CL_ParseServerMessage();
	return cl.time;
}

/* The window edges: 1000 and 900 stay, one step outside is pulled in. */
TEST(cl_time_clamp_edges)
{
	T_EQ_INT(time_after_frame_ten(1000), 1000);
	T_EQ_INT(time_after_frame_ten(1001), 1000);
	T_EQ_INT(time_after_frame_ten(900), 900);
	T_EQ_INT(time_after_frame_ten(899), 900);
	T_EQ_INT(time_after_frame_ten(950), 950);
	T_EQ_INT(time_after_frame_ten(-5), 900);
}

/* A start-sound for entity ent with SND_POS, then an svc_print. The server
   sends entity numbers up to 4095 when maxentities is raised (sv_send.c
   SND_MAX_ENTNUM, upstream 474b2d8d2), and the sound sinks bound them by
   cl_numentities, so the parser must read the whole record. Returns what
   the parser printed. */
static const char *
start_sound_then_print(int ent)
{
	static int fake_sfx;
	vec3_t p = {100, 200, 300};

	reset_client();
	cl.sound_precache[1] = (struct sfx_s *)&fake_sfx;

	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_sound);
	MSG_WriteByte(&net_message, SND_ENT | SND_POS);
	MSG_WriteByte(&net_message, 1);
	MSG_WriteShort(&net_message, (ent << 3) | 1);
	MSG_WritePos(&net_message, p);
	MSG_WriteByte(&net_message, svc_print);
	MSG_WriteByte(&net_message, PRINT_HIGH);
	MSG_WriteString(&net_message, "after the sound\n");
	MSG_BeginReading(&net_message);

	t_console_reset();
	CL_ParseServerMessage();

	return t_console();
}

/* FIX28 H3 declined: entity numbers MAX_EDICTS and 4095 are not refused,
   the message after the sound stays readable and nothing is dropped. */
TEST(cl_sound_large_entity_keeps_stream)
{
	T_CHECK(strstr(start_sound_then_print(MAX_EDICTS - 1), "after the sound") != NULL);
	T_CHECK(strstr(start_sound_then_print(MAX_EDICTS), "after the sound") != NULL);
	T_CHECK(strstr(start_sound_then_print(4095), "after the sound") != NULL);
}

/* A truncated svc_sound (the message ends where the sound number would
   be) is a dropped connection, not a read of cl.sound_precache[-1]
   (FIX283). An earlier check already catches it; this pins it. */
TEST(cl_sound_truncated_packet_dropped)
{
	reset_client();
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_sound);
	MSG_WriteByte(&net_message, 0);
	MSG_BeginReading(&net_message);

	T_EXPECT_DROP(CL_ParseServerMessage());
	T_CONSOLE_HAS("unexpected message end");
}

/* A refused entity still consumes the packet's position (SND_POS): the
   svc_layout that follows is read as the next command (FIX283). */
TEST(cl_sound_refused_entity_reads_whole_packet)
{
	/* A started sound system and a precached sound, so that without
	   the refusal S_StartSound reaches S_LoadSound, which says it
	   could not load the file under developer. */
	static sfx_t fake_sfx;
	sndstarted_t saved_started = sound_started;
	qboolean saved_active = s_active;
	float saved_developer = developer->value;

	reset_client();
	memset(&fake_sfx, 0, sizeof(fake_sfx));
	strcpy(fake_sfx.name, "fix283refused.wav");
	cl.sound_precache[1] = &fake_sfx;
	sound_started = SS_SDL;
	s_active = true;
	developer->value = 1;
	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_sound);
	MSG_WriteByte(&net_message, SND_ENT | SND_POS);
	MSG_WriteByte(&net_message, 1);
	MSG_WriteShort(&net_message, -8);
	MSG_WriteShort(&net_message, 100);
	MSG_WriteShort(&net_message, 200);
	MSG_WriteShort(&net_message, 300);
	MSG_WriteByte(&net_message, svc_layout);
	MSG_WriteString(&net_message, "after");
	MSG_BeginReading(&net_message);

	t_console_reset();
	CL_ParseServerMessage();
	sound_started = saved_started;
	s_active = saved_active;
	developer->value = saved_developer;
	T_CONSOLE_HAS("incorrect channel");
	T_CHECK(strstr(t_console(), "fix283refused") == NULL);
	T_CHECK(strcmp(cl.layout, "after") == 0);
}

/*
 * A server can make the client active without a map: its frame names none, so
 * CL_ParseFrame loads none. What is solid in that frame is then asked for a
 * box hull, which only a map sets up (FIX576). With no map since the program
 * started, and after one that was refused, the player moves as in an empty
 * world.
 */
TEST(cl_solid_entity_without_a_map_is_predicted)
{
	entity_state_t none, box;
	unsigned checksum;

	if (!t_alone())
	{
		T_EXPECT_DROP(CM_LoadMap("maps/t_missing.bsp", true, &checksum));
	}

	reset_client();
	memset(&none, 0, sizeof(none));
	memset(&box, 0, sizeof(box));
	box.number = 2; /* the player is 1 */
	box.solid = 2 | (3 << 5) | (8 << 10); /* -16 -16 -24 to 16 16 32 */
	box.origin[0] = 120;

	SZ_Init(&net_message, msgbuf, sizeof(msgbuf));
	MSG_WriteByte(&net_message, svc_frame);
	MSG_WriteLong(&net_message, 1);
	MSG_WriteLong(&net_message, -1);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, 0);
	MSG_WriteByte(&net_message, svc_playerinfo);
	MSG_WriteShort(&net_message, PS_M_ORIGIN);
	MSG_WriteShort(&net_message, 100 * 8);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteShort(&net_message, 0);
	MSG_WriteLong(&net_message, 0);
	MSG_WriteByte(&net_message, svc_packetentities);
	MSG_WriteDeltaEntity(&none, &box, &net_message, true, true);
	MSG_WriteShort(&net_message, 0);
	MSG_BeginReading(&net_message);
	CL_ParseServerMessage();

	T_EQ_INT(cls.state, ca_active);
	T_EQ_INT(cl.frame.num_entities, 1);
	T_EQ_INT(cl_parse_entities[cl.frame.parse_entities & (MAX_PARSE_ENTITIES - 1)].solid, box.solid);

	cl_predict->value = 1;
	cl_paused->value = 0;
	cls.netchan.incoming_acknowledged = 11;
	cls.netchan.outgoing_sequence = 12;
	cl.cmds[12].msec = 100;
	cl.cmds[12].forwardmove = 400;
	CL_PredictMovement();

	/* PM_Accelerate: 30 units a second, for a tenth of one */
	T_EQ_FLT(cl.predicted_origin[0], 103);
	T_EQ_FLT(cl.predicted_origin[1], 0);
	T_EQ_FLT(cl.predicted_origin[2], 0);
}
