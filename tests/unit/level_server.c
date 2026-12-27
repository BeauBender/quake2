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
 * The server of level_server.h. Client and server of a test share one file
 * system, so the server's files are in their place only while it reads its
 * packets: it loads a download whole at the request.
 *
 * =======================================================================
 */

#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
#include "../../src/server/header/server.h"
#include "level_server.h"

void SV_ClearBaselines(void);

#define LS_BASELINES 100

const char *const ls_names[LS_FILES] = {LS_DIR "/a.wav", LS_DIR "/b.wav"};
const int ls_sizes[LS_FILES] = {60000, 3000};

static edict_t ls_edicts[4];
static game_export_t ls_ge;
static client_t *ls_client;
static int ls_quiet; /* ls_send calls since the client asked for the level */
static qboolean ls_told; /* "changing" went out, and the level is not loaded yet */

static server_t saved_sv;
static client_t *saved_clients, *saved_client;
static game_export_t *saved_ge;
static int saved_spawncount, saved_gamemode;
static float saved_maxclients;
static char saved_optimize[16];

static void ls_client_begin(edict_t *ent) { }
static void ls_client_think(edict_t *ent, usercmd_t *cmd) { }
static void ls_client_userinfo(edict_t *ent, char *userinfo) { }
static void ls_client_command(edict_t *ent) { }
static void ls_shutdown(void) { }

int
ls_byte(int file, int at)
{
	return (byte)(file ? at * 13 + 5 : at * 7 + 1);
}

static void
ls_swap(const char *from, const char *to)
{
	char a[MAX_OSPATH], b[MAX_OSPATH];

	Com_sprintf(a, sizeof(a), "%s/%s", FS_Gamedir(), from);
	Com_sprintf(b, sizeof(b), "%s/%s", FS_Gamedir(), to);
	rename(a, b);
}

void
ls_start(int optimize)
{
	static byte data[60000];
	netadr_t from;
	int i, k;

	for (i = 0; i < LS_FILES; i++)
	{
		for (k = 0; k < ls_sizes[i]; k++)
		{
			data[k] = ls_byte(i, k);
		}

		t_write_file(va("data/baseq2/f267sv/%s", strrchr(ls_names[i], '/') + 1),
			data, ls_sizes[i]);
	}

	t_write_file("data/baseq2/sound/f267x", "", 0);

	saved_sv = sv;
	saved_clients = svs.clients;
	saved_client = sv_client;
	saved_ge = ge;
	saved_spawncount = svs.spawncount;
	saved_gamemode = svs.gamemode;
	saved_maxclients = maxclients->value;
	Q_strlcpy(saved_optimize, Cvar_VariableString("sv_optimize_mp_loadtime"),
		sizeof(saved_optimize));

	memset(&sv, 0, sizeof(sv));
	ls_client = Z_Malloc(sizeof(*ls_client)); /* an error frees it (SV_Shutdown) */
	memset(&ls_ge, 0, sizeof(ls_ge));
	ls_ge.edicts = ls_edicts;
	ls_ge.edict_size = sizeof(ls_edicts[0]);
	ls_ge.ClientBegin = ls_client_begin;
	ls_ge.ClientThink = ls_client_think;
	ls_ge.ClientUserinfoChanged = ls_client_userinfo;
	ls_ge.ClientCommand = ls_client_command;
	ls_ge.Shutdown = ls_shutdown;
	ge = &ls_ge;
	svs.clients = ls_client;
	svs.spawncount = 7;
	svs.gamemode = GAMEMODE_DM;
	maxclients->value = 1;
	Cvar_Set("sv_optimize_mp_loadtime", va("%d", optimize));

	memset(&from, 0, sizeof(from));
	from.type = NA_LOOPBACK;
	Netchan_Setup(NS_SERVER, &ls_client->netchan, from, 0);
	SZ_Init(&ls_client->datagram, ls_client->datagram_buf, sizeof(ls_client->datagram_buf));
	SZ_Init(&sv.multicast, sv.multicast_buf, sizeof(sv.multicast_buf));
	sv.state = ss_game;
	ls_client->state = cs_spawned;
	ls_told = false;
	ls_quiet = 0;
}

void
ls_stop(void)
{
	int i;

	if (ls_client->download)
	{
		FS_FreeFile(ls_client->download);
	}

	Z_Free(ls_client);

	SV_ClearBaselines();
	sv = saved_sv;
	svs.clients = saved_clients;
	sv_client = saved_client;
	ge = saved_ge;
	svs.spawncount = saved_spawncount;
	svs.gamemode = saved_gamemode;
	maxclients->value = saved_maxclients;
	Cvar_Set("sv_optimize_mp_loadtime", saved_optimize);

	for (i = 0; i < LS_FILES; i++)
	{
		remove(va("%s/f267sv/%s", FS_Gamedir(), strrchr(ls_names[i], '/') + 1));
	}

	remove(va("%s/f267sv", FS_Gamedir()));
	remove(va("%s/sound/f267x", FS_Gamedir()));
}

int
ls_gives(const char *name)
{
	static client_t client;
	static byte buf[MAX_MSGLEN];
	client_t *was_clients = svs.clients, *was_client = sv_client;
	game_export_t *was_ge = ge;
	char line[MAX_OSPATH + 16];
	int size;

	memset(&client, 0, sizeof(client));
	SZ_Init(&client.netchan.message, buf, sizeof(buf));
	ls_ge.edicts = ls_edicts;
	ls_ge.edict_size = sizeof(ls_edicts[0]);
	ge = &ls_ge;
	svs.clients = sv_client = &client;

	Com_sprintf(line, sizeof(line), "download \"%s\"", name);
	SV_ExecuteUserCommand(line);

	MSG_BeginReading(&client.netchan.message);
	T_EQ_INT(MSG_ReadByte(&client.netchan.message), svc_download);
	size = MSG_ReadShort(&client.netchan.message);

	if (client.download)
	{
		FS_FreeFile(client.download);
	}

	ge = was_ge;
	svs.clients = was_clients;
	sv_client = was_client;
	return size >= 0;
}

void
ls_changing(void)
{
	if (!ls_told)
	{
		ls_told = true;
		SV_BroadcastCommand("changing\n");
	}
}

void
ls_level(void)
{
	char *bar = (char *)sv.configstrings + CS_STATUSBAR * MAX_QPATH;
	unsigned checksum;
	int i;

	ls_quiet = 0;
	svs.spawncount++;
	memset(sv.configstrings, 0, sizeof(sv.configstrings));
	SV_ClearBaselines();

	/* it goes on over the strings behind its first */
	for (i = 0; i < 382; i++)
	{
		bar[i] = "yb -24 xv 0 hnum "[i % 17];
	}

	strcpy(sv.configstrings[CS_NAME], va("level %d", svs.spawncount));
	strcpy(sv.configstrings[CS_SKY], "unit1_");
	strcpy(sv.configstrings[CS_MAXCLIENTS], "8");
	CM_LoadMap("", true, &checksum);
	strcpy(sv.configstrings[CS_MAPCHECKSUM], va("%i", (int)checksum));

	/* a '*' in front: the precache asks for none of these */
	for (i = 1; i < 60; i++)
	{
		strcpy(sv.configstrings[CS_MODELS + 1 + i],
			va("*models/monsters/level%d/%d.md2", svs.spawncount, i));
	}

	for (i = 1; i < 119; i++)
	{
		strcpy(sv.configstrings[CS_SOUNDS + i],
			va("*world/level%d/%d.wav", svs.spawncount, i));
	}

	/* and one it does */
	strcpy(sv.configstrings[CS_SOUNDS + i], strchr(ls_names[1], '/') + 1);

	sv.numbaselines = LS_BASELINES + 1;
	sv.baselines = Z_Malloc(sv.numbaselines * sizeof(*sv.baselines));

	for (i = 1; i < sv.numbaselines; i++)
	{
		sv.baselines[i].number = i;
		sv.baselines[i].modelindex = i;
		sv.baselines[i].skinnum = svs.spawncount;
		sv.baselines[i].origin[0] = i * 8;
	}

	ls_client->state = cs_connected;
	ls_client->lastframe = -1;
	ls_changing();
	ls_told = false;
	SV_BroadcastCommand("reconnect\n");
}

static qboolean
ls_holds(const char *text)
{
	int i, len = (int)strlen(text);

	for (i = 0; i + len <= net_message.cursize; i++)
	{
		if (!memcmp(net_message.data + i, text, len))
		{
			return true;
		}
	}

	return false;
}

void
ls_read(void)
{
	while (NET_GetPacket(NS_SERVER, &net_from, &net_message))
	{
		qboolean files = ls_holds("download ");

		if (ls_holds("new") || ls_holds("configstrings ") || ls_holds("baselines "))
		{
			ls_quiet = 0;
		}

		if (files)
		{
			/* the client may not have the directory */
			ls_swap(LS_DIR, "f267cl");
			ls_swap("f267sv", LS_DIR);
		}

		if (Netchan_Process(&ls_client->netchan, &net_message))
		{
			SV_ExecuteClientMessage(ls_client);
		}

		if (files)
		{
			ls_swap(LS_DIR, "f267sv");
			ls_swap("f267cl", LS_DIR);
		}
	}

	T_CHECK(ls_client->state != cs_zombie);
}

void
ls_send(void)
{
	T_CHECK(!ls_client->netchan.message.overflowed);
	ls_quiet++;

	if (ls_begun())
	{
		/* its frames are left out, so it stays on what "begin" left */
		Netchan_Transmit(&ls_client->netchan, 0, NULL);
	}
	else
	{
		SV_SendPrepClientMessages();
	}
}

int
ls_begun(void)
{
	return ls_client->state == cs_spawned;
}

int
ls_ignored(void)
{
	return ls_quiet > 1000;
}

int
ls_has_open(void)
{
	return ls_client->download != NULL;
}

const char *
ls_string(int i)
{
	return sv.configstrings[i];
}

const entity_state_t *
ls_baseline(int i)
{
	return (i < sv.numbaselines) ? &sv.baselines[i] : NULL;
}
