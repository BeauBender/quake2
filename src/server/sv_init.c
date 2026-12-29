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
 * Server startup.
 *
 * =======================================================================
 */

#include "header/server.h"
#include <limits.h>

/* initialize the entities array to at least this many entities */
#define ALLOC_ENTITIES_MIN 32
#define MAX_SV_ENTNUM SHRT_MAX

void SV_ClearBaselines(void);

server_static_t svs; /* persistant server info */
server_t sv; /* local server */

static entity_state_t *
SV_AllocBaseline(int entnum)
{
	int nextpow2;

	if ((entnum < 0) || (entnum > MAX_SV_ENTNUM))
	{
		return NULL;
	}

	if (entnum >= sv.numbaselines)
	{
		nextpow2 = (sv.numbaselines || (entnum >= ALLOC_ENTITIES_MIN)) ?
			(int)NextPow2gt(entnum) : ALLOC_ENTITIES_MIN;

		sv.baselines = Z_Realloc(sv.baselines, nextpow2 * sizeof(entity_state_t));
		sv.numbaselines = nextpow2;
	}

	return &sv.baselines[entnum];
}

static int
SV_FindIndex(const char *name, int start, int max, qboolean create)
{
	size_t len, space;
	int i;

	if (!name || !name[0])
	{
		return 0;
	}

	for (i = 1; i < max && sv.configstrings[start + i][0]; i++)
	{
		if (!strcmp(sv.configstrings[start + i], name))
		{
			return i;
		}
	}

	if (!create)
	{
		return 0;
	}

	if (i == max)
	{
		if (!StringList_IsInList(&sv.configstrings_overflow, name))
		{
			if (sv.state != ss_loading)
			{
				Com_Printf("Failed to load %s: configstrings overflowed\n", name);
			}

			StringList_Add(&sv.configstrings_overflow, name);
		}

		return 0;
	}

	space = sizeof(sv.configstrings[start + i]);
	len = Q_strlcpy(sv.configstrings[start + i], name, space);

	if (len >= space)
	{
		sv.configstrings[start + i][0] = '\0';

		if (!StringList_IsInList(&sv.configstrings_overflow, name))
		{
			if (sv.state != ss_loading)
			{
				Com_Printf("Failed to load %s: configstring too long: " YQ2_COM_PRIdS " > " YQ2_COM_PRIdS "\n",
					name, len, space - 1);
			}

			StringList_Add(&sv.configstrings_overflow, name);
		}

		return 0;
	}

	if (sv.state != ss_loading)
	{
		/* send the update to everyone */
		MSG_WriteChar(&sv.multicast, svc_configstring);
		MSG_WriteConfigString(&sv.multicast, start + i, name);
		SV_Multicast(vec3_origin, MULTICAST_ALL_R);
	}

	return i;
}

int
SV_ModelIndex(const char *name)
{
	return SV_FindIndex(name, CS_MODELS, MAX_MODELS, true);
}

int
SV_SoundIndex(const char *name)
{
	return SV_FindIndex(name, CS_SOUNDS, MAX_SOUNDS, true);
}

int
SV_ImageIndex(const char *name)
{
	return SV_FindIndex(name, CS_IMAGES, MAX_IMAGES, true);
}

/*
 * Entity baselines are used to compress the update messages
 * to the clients -- only the fields that differ from the
 * baseline will be transmitted
 */
static void
SV_CreateBaseline(void)
{
	entity_state_t *es;
	edict_t *svent;
	int entnum;

	for (entnum = 1; entnum < ge->num_edicts; entnum++)
	{
		svent = EDICT_NUM(entnum);

		if (!svent->inuse)
		{
			continue;
		}

		if (!svent->s.modelindex && !svent->s.sound && !svent->s.effects)
		{
			continue;
		}

		svent->s.number = entnum;

		/* take current state as baseline */
		VectorCopy(svent->s.origin, svent->s.old_origin);

		es = SV_AllocBaseline(entnum);
		if (es)
		{
			*es = svent->s;
		}
	}
}

static void
SV_CheckForSavegame(qboolean isautosave)
{
	char name[MAX_OSPATH];
	FILE *f;
	int i;

	if (sv_noreload->value)
	{
		return;
	}

	if (Cvar_VariableValue("deathmatch"))
	{
		return;
	}

	Com_sprintf(name, sizeof(name), "%s/save/current/%s.sav",
			FS_Gamedir(), sv.name);
	SV_OpenSlot("current");
	f = Q_fopen(name, "rb");

	if (!f)
	{
		SV_CloseSaves();
		return; /* no savegame */
	}

	fclose(f);

	SV_ClearWorld();

	/* get configstrings and areaportals */
	SV_ReadLevelFile();
	SV_CloseSaves();

	if (!sv.loadgame || (sv.loadgame && isautosave))
	{
		/* coming back to a level after being in a different
		   level, so run it for ten seconds */
		server_state_t previousState;

		previousState = sv.state;
		sv.state = ss_loading;

		for (i = 0; i < 100; i++)
		{
			ge->RunFrame();
		}

		sv.state = previousState;
	}
}

/*
 * Change the server to a new map, taking all connected
 * clients along with it.
 */
static void
SV_SpawnServer(char *server, char *spawnpoint, server_state_t serverstate,
		qboolean attractloop, qboolean loadgame, qboolean isautosave, qboolean anew)
{
	int i;
	unsigned checksum;

	if (attractloop)
	{
		Cvar_Set("paused", "0");
	}

	Com_Printf("------- server initialization ------\n");
	Com_DPrintf("SpawnServer: %s\n", server);

	if (sv.demofile)
	{
		FS_FCloseFile(sv.demofile);
	}

	svs.spawncount++; /* any partially connected client will be restarted */
	sv.state = ss_dead;
	Com_SetServerState(sv.state);

	/* wipe the entire per-level structure */
	SV_ClearBaselines();
	memset(&sv, 0, sizeof(sv));
	svs.realtime = 0;
	sv.loadgame = loadgame;
	sv.attractloop = attractloop;

	/* save name for levels that don't set message */
	strcpy(sv.configstrings[CS_NAME], server);

	if (Cvar_VariableValue("deathmatch"))
	{
		sprintf(sv.configstrings[CS_AIRACCEL], "%g", sv_airaccelerate->value);
		pm_airaccelerate = sv_airaccelerate->value;
	}
	else
	{
		strcpy(sv.configstrings[CS_AIRACCEL], "0");
		pm_airaccelerate = 0;
	}

	SZ_Init(&sv.multicast, sv.multicast_buf, sizeof(sv.multicast_buf));

	strcpy(sv.name, server);

	/* leave slots at start for clients only */
	for (i = 0; i < maxclients->value; i++)
	{
		/* needs to reconnect */
		if (svs.clients[i].state > cs_connected)
		{
			svs.clients[i].state = cs_connected;
		}

		svs.clients[i].lastframe = -1;
	}

	sv.time = 1000;

	strcpy(sv.name, server);
	strcpy(sv.configstrings[CS_NAME], server);

	if (serverstate != ss_game)
	{
		sv.models[1] = CM_LoadMap("", false, &checksum); /* no real map */
	}
	else
	{
		Com_sprintf(sv.configstrings[CS_MODELS + 1],
				sizeof(sv.configstrings[CS_MODELS + 1]), "maps/%s.bsp", server);
		sv.models[1] = CM_LoadMap(sv.configstrings[CS_MODELS + 1],
				false, &checksum);
	}

	Com_sprintf(sv.configstrings[CS_MAPCHECKSUM],
			sizeof(sv.configstrings[CS_MAPCHECKSUM]),
			"%i", checksum);

	/* clear physics interaction links */
	SV_ClearWorld();

	for (i = 1; i < CM_NumInlineModels(); i++)
	{
		Com_sprintf(sv.configstrings[CS_MODELS + 1 + i],
				sizeof(sv.configstrings[CS_MODELS + 1 + i]),
				"*%i", i);
		sv.models[i + 1] = CM_InlineModel(sv.configstrings[CS_MODELS + 1 + i]);
	}

	/* spawn the rest of the entities on the map */
	sv.state = ss_loading;
	Com_SetServerState(sv.state);

	/* load and spawn all other entities */
	ge->SpawnEntities(sv.name, CM_EntityString(), spawnpoint);

	/* run two frames to allow everything to settle */
	ge->RunFrame();
	ge->RunFrame();

	/* verify game didn't clobber important stuff */
	if ((int)checksum !=
		(int)strtol(sv.configstrings[CS_MAPCHECKSUM], (char **)NULL, 10))
	{
		Com_Error(ERR_DROP, "Game DLL corrupted server configstrings");
	}

	/* all precaches are complete */
	sv.state = serverstate;
	Com_SetServerState(sv.state);

	/* create a baseline for more efficient communications */
	SV_CreateBaseline();

	/* what an older game left in save/current goes only now: the level
	   has loaded, in the directory that the game runs in. A start that
	   failed before this has changed no file (FIX482). A demo that is
	   not there would end it only as the client joins. */
	if (anew)
	{
		if ((serverstate == ss_demo) && !FS_FileExists(va("demos/%s", sv.name)))
		{
			Com_Error(ERR_DROP, "Couldn't open demos/%s\n", sv.name);
		}

		if (FS_CreatePathTry(va("%s/save/current/", FS_Gamedir())))
		{
			SV_WipeSavegame("current");
		}
		else
		{
			Com_Printf("Cannot make the save directory: nothing is saved.\n");
		}
	}

	/* check for a savegame */
	SV_CheckForSavegame(isautosave);

	/* set serverinfo variable */
	Cvar_FullSet("mapname", sv.name, CVAR_SERVERINFO | CVAR_NOSET);

	Com_Printf("------------------------------------\n\n");
}

/*
 * A brand new game has been started
 */
static void
SV_ClearGamemodeCvar(char *name, char *msg, int flags)
{
	Cvar_FullSet(name, "0", flags);

	strcat(msg, name);
	strcat(msg, " ");
}

static int
SV_ChooseGamemode(void)
{
	char msg[32], *choice;
	int gamemode;

	*msg = 0;

	if (Cvar_VariableValue("deathmatch"))
	{
		if (Cvar_VariableValue("coop"))
		{
			SV_ClearGamemodeCvar("coop", msg, CVAR_SERVERINFO | CVAR_LATCH);
		}

		if (Cvar_VariableValue("singleplayer"))
		{
			SV_ClearGamemodeCvar("singleplayer", msg, CVAR_LATCH);
		}

		choice = "deathmatch";
		gamemode = GAMEMODE_DM;
	}
	else if (Cvar_VariableValue("coop"))
	{
		if (Cvar_VariableValue("singleplayer"))
		{
			SV_ClearGamemodeCvar("singleplayer", msg, CVAR_LATCH);
		}

		choice = "coop";
		gamemode = GAMEMODE_COOP;
	}
	else
	{
		if (dedicated->value && !Cvar_VariableValue("singleplayer"))
		{
			Cvar_FullSet("deathmatch", "1", CVAR_SERVERINFO | CVAR_LATCH);

			choice = "deathmatch";
			gamemode = GAMEMODE_DM;
		}
		else
		{
			Cvar_FullSet("singleplayer", "1", CVAR_SERVERINFO | CVAR_LATCH);

			choice = "singleplayer";
			gamemode = GAMEMODE_SP;
		}
	}

	if (*msg)
	{
		Com_Printf("Gamemode ambiguity: Chose: %s, ignored: %s\n", choice, msg);
	}

	return gamemode;
}

/*
 * oneclient: this is the game of a save that names one client. Every other
 * coop game or deathmatch has 2 clients or more, but older engines took 1.5:
 * the save of such a game holds one client, which has to be read as one, and
 * so does the next save of that game (FIX434).
 */
void
SV_InitGame(qboolean oneclient)
{
	const int fewest = oneclient ? 1 : 2;
	int i, gamemode;
	char idmaster[32];

	if (svs.initialized)
	{
		/* cause any connected clients to reconnect */
		SV_Shutdown("Server restarted\n", true);
	}

#ifndef DEDICATED_ONLY
	else
	{
		/* make sure the client is down */
		CL_Drop();
		SCR_BeginLoadingPlaque();
	}
#endif

	/* get any latched variable changes (maxclients, etc) */
	Cvar_GetLatchedVars();

	svs.initialized = true;

	gamemode = SV_ChooseGamemode();

	/* the clients are allocated for the value and the loops compare an
	   index with it, so it is whole before either: 3.5 is 3, as the game
	   module reads it, and what is below 1, nan too, is 0 (FIX434) */
	if (maxclients->value != floorf(maxclients->value))
	{
		Cvar_FullSet("maxclients", va("%i", (maxclients->value > 1) ?
			(int)maxclients->value : 0), CVAR_SERVERINFO | CVAR_LATCH);
	}

	/* init clients */
	if (gamemode == GAMEMODE_DM)
	{
		if (maxclients->value < fewest)
		{
			Cvar_FullSet("maxclients", "8", CVAR_SERVERINFO | CVAR_LATCH);
		}
		else if (maxclients->value > MAX_CLIENTS)
		{
			Cvar_FullSet("maxclients", va("%i", MAX_CLIENTS), CVAR_SERVERINFO | CVAR_LATCH);
		}
	}
	else if (gamemode == GAMEMODE_COOP)
	{
		if ((maxclients->value < fewest) || (maxclients->value > 4))
		{
			Cvar_FullSet("maxclients", "4", CVAR_SERVERINFO | CVAR_LATCH);
		}
	}
	else /* non-deathmatch, non-coop is one player */
	{
		Cvar_FullSet("maxclients", "1", CVAR_SERVERINFO | CVAR_LATCH);
	}

	svs.gamemode = gamemode;
	svs.spawncount = randk();
	svs.clients = Z_Malloc(sizeof(client_t) * maxclients->value);
	svs.num_client_entities = maxclients->value * UPDATE_BACKUP * 64;
	svs.client_entities = Z_Malloc( sizeof(entity_state_t) * svs.num_client_entities);

	/* init network stuff */
	if (dedicated->value || (gamemode != GAMEMODE_SP))
	{
		NET_Config(true);
	}
	else
	{
		SV_CloseSockets();
	}

	/* heartbeats will always be sent to the id master */
	svs.last_heartbeat = -99999; /* send immediately */
	Com_sprintf(idmaster, sizeof(idmaster), "192.246.40.37:%i", PORT_MASTER);
	NET_StringToAdr(idmaster, &master_adr[0]);

	/* init game */
	SV_InitGameProgs();

	for (i = 0; i < maxclients->value; i++)
	{
		CLNUM_EDICT(i)->s.number = i + 1;
		memset(&svs.clients[i].lastcmd, 0, sizeof(svs.clients[i].lastcmd));
	}
}

/*
 * True if a level string has a ".." component: separated by '/' or '\\',
 * or by the '+', '$' and leading '*' that SV_Map cuts off. The level
 * name is joined onto save/current for the level files (FIX272).
 */
static qboolean
SV_LevelNameEscapes(const char *name)
{
	const char *c;

	for (c = name; *c; c++)
	{
		/* strchr also matches the terminator, which ends a component */
		if ((c[0] == '.') && (c[1] == '.') &&
			((c == name) || strchr("/\\+$*", c[-1])) &&
			strchr("/\\+$", c[2]))
		{
			return true;
		}
	}

	return false;
}

/*
 * What SV_Map refuses in a level string before anything changes, as a map
 * that does not load is refused, or NULL. `load` and the menus ask it of
 * a save's map command too (FIX434).
 */
const char *
SV_LevelNameRefusal(const char *levelstring)
{
	/* strchr also matches the terminator: nothing, or nothing before the
	   '$' or '+' */
	if (strchr("$+", levelstring[levelstring[0] == '*']))
	{
		return "a level with no name";
	}

	/* a name that does not fit or would leave save/current (FIX272) */
	if (strlen(levelstring) >= MAX_QPATH)
	{
		return va("a level name of %d characters: too long",
			(int)strlen(levelstring));
	}

	if (SV_LevelNameEscapes(levelstring))
	{
		return va("level %s: it has a .. component", levelstring);
	}

	/* what follows a '+' is queued as gamemap "<it>" (nextserver): a
	   quote would end the name there and a line break the line, and the
	   rest would run as a command. A ';' inside the quotes does not
	   split (Cbuf_Execute) (FIX273) */
	if (strpbrk(levelstring, "\"\n"))
	{
		return "a level name with a quote or a line break";
	}

	return NULL;
}

/*
 * the full syntax is:
 *
 * map [*]<map>$<startspot>+<nextserver>
 *
 * command from the console or progs.
 * Map can also be a.cin, .pcx, or .dm2 file
 * Nextserver is used to allow a cinematic to play, then proceed to
 * another level:
 *
 *  map tram.cin+jail_e3
 *
 * With anew the level finds nothing of an older one in save/current.
 */
static void
SV_StartMap(qboolean attractloop, char *levelstring, qboolean loadgame, qboolean isautosave,
		qboolean anew)
{
	char level[MAX_QPATH];
	char *ch;
	size_t l;
	char spawnpoint[MAX_QPATH];
	const char *ext, *refusal;

	/* every route (map, gamemap, demomap, load) ends here */
	refusal = SV_LevelNameRefusal(levelstring);

	if (refusal)
	{
		Com_Error(ERR_DROP, "SV_Map: refused %s", refusal);
	}

	/* before SV_InitGame, whose configs may run commands: demomap's
	   name is the argument of a command, which the next one frees
	   (FIX453) */
	strcpy(level, levelstring);

	/* a demo's text (its svc_stufftext) ends with the demo, as a
	   server's ends with its connection: it must not reach a game
	   that is not a demo through Cbuf_CopyToDefer (FIX148). When
	   this fires inside a demo's own line, the rest of that line
	   stays the demo's: the drop does not change the running line's
	   source, so the `+` suffix below is still refused (FIX153).
	   A demo started by `map x.dm2` has attractloop 0, so the server's
	   state says it is a demo too (FIX151). That is Com_ServerState(),
	   not sv.state: SV_Map_f sets sv.state to ss_dead before
	   SV_GameMap_f, so only Com_ServerState() still shows the demo on
	   the map path. */
	if ((sv.attractloop || (Com_ServerState() == ss_demo)) && !attractloop)
	{
		Cbuf_DropServerText();
	}

	sv.loadgame = loadgame;
	sv.attractloop = attractloop;

	if ((sv.state == ss_dead) && !sv.loadgame)
	{
		char dir[MAX_OSPATH];

		Q_strlcpy(dir, FS_Gamedir(), sizeof(dir));
		Cvar_SavedDrop(); /* what waits is the old game's */
		SV_InitGame(false); /* the game is just starting */

		/* The start changed the directory: it ended the connection to a
		   server that had named it, or took a `game` that waited. What
		   is in save/current of this one is an older game's (FIX482). */
		if (!attractloop && strcmp(dir, FS_Gamedir()))
		{
			anew = true;
		}
	}

	/* if there is a + in the map, set nextserver to the remainder */
	ch = strstr(level, "+");

	if (ch)
	{
		*ch = 0;
		Cvar_Set("nextserver", va("gamemap \"%s\"", ch + 1));
	}
	else
	{
		// use next demo command if list of map commands as empty
		Cvar_Set("nextserver", (char*)Cvar_VariableString("nextdemo"));
		// and cleanup nextdemo
		Cvar_Set("nextdemo", "");
	}

	/* hack for end game screen in coop mode */
	if (Cvar_VariableValue("coop") && !Q_stricmp(level, "victory.pcx"))
	{
		Cvar_Set("nextserver", "gamemap \"*base1\"");
	}

	/* if there is a $, use the remainder as a spawnpoint */
	ch = strstr(level, "$");

	if (ch)
	{
		*ch = 0;
		strcpy(spawnpoint, ch + 1);
	}
	else
	{
		spawnpoint[0] = 0;
	}

	/* skip the end-of-unit flag if necessary */
	l = strlen(level);

	if (level[0] == '*')
	{
		memmove(level, level + 1, l);
		--l;
	}

	ext = (l <= 4) ? NULL : level + l - 4;

	if (ext && !strcmp(ext, ".cin"))
	{
#ifndef DEDICATED_ONLY
		SCR_BeginLoadingPlaque(); /* for local system */
#endif
		SV_BroadcastCommand("changing\n");
		SV_SpawnServer(level, spawnpoint, ss_cinematic, attractloop, loadgame, isautosave, anew);
	}
	else if (ext && !strcmp(ext, ".dm2"))
	{
#ifndef DEDICATED_ONLY
		SCR_BeginLoadingPlaque(); /* for local system */
#endif
		SV_BroadcastCommand("changing\n");
		SV_SpawnServer(level, spawnpoint, ss_demo, attractloop, loadgame, isautosave, anew);
	}
	else if (ext && (!strcmp(ext, ".pcx") ||
					!strcmp(ext, ".tga") ||
					!strcmp(ext, ".jpg") ||
					!strcmp(ext, ".png")))
	{
#ifndef DEDICATED_ONLY
		SCR_BeginLoadingPlaque(); /* for local system */
#endif
		SV_BroadcastCommand("changing\n");
		SV_SpawnServer(level, spawnpoint, ss_pic, attractloop, loadgame, isautosave, anew);
	}
	else
	{
#ifndef DEDICATED_ONLY
		SCR_BeginLoadingPlaque(); /* for local system */
#endif
		SV_BroadcastCommand("changing\n");

		/* for some reason calling send messages here causes a lengthy reconnect delay.
		   A demo that still plays would send its next part, and the client
		   would read it as the new game's (FIX455) */
		if (!(SV_Optimizations() & OPTIMIZE_RECONNECT) && (sv.state != ss_demo))
		{
			SV_SendClientMessages();
			SV_SendPrepClientMessages();
		}

		SV_SpawnServer(level, spawnpoint, ss_game, attractloop, loadgame, isautosave, anew);
		Cbuf_CopyToDefer();
	}

	SV_BroadcastCommand("reconnect\n");
}

void
SV_Map(qboolean attractloop, char *levelstring, qboolean loadgame, qboolean isautosave)
{
	SV_StartMap(attractloop, levelstring, loadgame, isautosave, false);
}

/* for `map`, and for `gamemap *`, the start of a new unit */
void
SV_MapAnew(char *levelstring)
{
	SV_StartMap(false, levelstring, false, false, true);
}

