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
 * The game side of test_gamemap.c (FIX274): the game's own EndDMLevel
 * and ExitLevel, from src/game/g_main.c included whole, driven by
 * t274_game_exit below. The game's headers and the engine's cannot share
 * a file (edict_t and the svc_ numbers differ), so the engine side is in
 * test_gamemap.c and hands its functions over as the game's imports.
 * Every name g_main.c defines or calls is given a t274_ prefix here, so
 * that it stands apart from the engine's (and from test_ipfilter.c's
 * g_svcmds.c); the functions it calls in other game files are the stubs
 * below.
 *
 * =======================================================================
 */

/* what g_main.c defines */
#define CheckDMRules t274_CheckDMRules
#define Com_Printf t274_Com_Printf
#define EndDMLevel t274_EndDMLevel
#define GetGameAPI t274_GetGameAPI
#define Sys_Error t274_Sys_Error
#define Sys_GetRandomBytes t274_Sys_GetRandomBytes
#define aimfix t274_aimfix
#define bob_pitch t274_bob_pitch
#define bob_roll t274_bob_roll
#define bob_up t274_bob_up
#define coop t274_coop
#define coop_elevator_delay t274_coop_elevator_delay
#define coop_pickup_weapons t274_coop_pickup_weapons
#define deathmatch t274_deathmatch
#define dedicated t274_dedicated
#define dmflags t274_dmflags
#define filterban t274_filterban
#define flood_msgs t274_flood_msgs
#define flood_persecond t274_flood_persecond
#define flood_waitdelay t274_flood_waitdelay
#define fraglimit t274_fraglimit
#define g_commanderbody_nogod t274_g_commanderbody_nogod
#define g_edicts t274_g_edicts
#define g_fix_triggered t274_g_fix_triggered
#define g_footsteps t274_g_footsteps
#define g_machinegun_norecoil t274_g_machinegun_norecoil
#define g_monsterfootsteps t274_g_monsterfootsteps
#define g_quick_weap t274_g_quick_weap
#define g_select_empty t274_g_select_empty
#define g_swap_speed t274_g_swap_speed
#define game t274_game
#define gi t274_gi
#define gib_on t274_gib_on
#define globals t274_globals
#define gun_x t274_gun_x
#define gun_y t274_gun_y
#define gun_z t274_gun_z
#define level t274_level
#define maxclients t274_maxclients
#define maxentities t274_maxentities
#define maxspectators t274_maxspectators
#define meansOfDeath t274_meansOfDeath
#define needpass t274_needpass
#define password t274_password
#define run_pitch t274_run_pitch
#define run_roll t274_run_roll
#define skill t274_skill
#define sm_meat_index t274_sm_meat_index
#define snd_fry t274_snd_fry
#define spectator_password t274_spectator_password
#define st t274_st
#define sv_cheats t274_sv_cheats
#define sv_gravity t274_sv_gravity
#define sv_maplist t274_sv_maplist
#define sv_maxvelocity t274_sv_maxvelocity
#define sv_rollangle t274_sv_rollangle
#define sv_rollspeed t274_sv_rollspeed
#define timelimit t274_timelimit

/* what g_main.c calls in other game files */
#define AI_SetSightClient t274_AI_SetSightClient
#define BeginIntermission t274_BeginIntermission
#define ClientBegin t274_ClientBegin
#define ClientBeginServerFrame t274_ClientBeginServerFrame
#define ClientCommand t274_ClientCommand
#define ClientConnect t274_ClientConnect
#define ClientDisconnect t274_ClientDisconnect
#define ClientEndServerFrame t274_ClientEndServerFrame
#define ClientThink t274_ClientThink
#define ClientUserinfoChanged t274_ClientUserinfoChanged
#define G_Find t274_G_Find
#define G_RunEntity t274_G_RunEntity
#define G_Spawn t274_G_Spawn
#define InitGame t274_InitGame
#define M_CheckGround t274_M_CheckGround
#define ReadGame t274_ReadGame
#define ReadLevel t274_ReadLevel
#define ServerCommand t274_ServerCommand
#define SpawnEntities t274_SpawnEntities
#define WriteGame t274_WriteGame
#define WriteLevel t274_WriteLevel
#define debristhisframe t274_debristhisframe
#define gibsthisframe t274_gibsthisframe

#include "../../src/game/g_main.c"

int debristhisframe;
int gibsthisframe;

void AI_SetSightClient(void) {}
void ClientBegin(edict_t *ent) { (void)ent; }
void ClientBeginServerFrame(edict_t *ent) { (void)ent; }
void ClientCommand(edict_t *ent) { (void)ent; }
qboolean ClientConnect(edict_t *ent, char *userinfo) { (void)ent; (void)userinfo; return false; }
void ClientDisconnect(edict_t *ent) { (void)ent; }
void ClientEndServerFrame(edict_t *ent) { (void)ent; }
void ClientThink(edict_t *ent, usercmd_t *cmd) { (void)ent; (void)cmd; }
void ClientUserinfoChanged(edict_t *ent, char *userinfo) { (void)ent; (void)userinfo; }
void G_RunEntity(edict_t *ent) { (void)ent; }
void InitGame(void) {}
void M_CheckGround(edict_t *ent) { (void)ent; }
void ReadGame(const char *filename) { (void)filename; }
void ReadLevel(const char *filename) { (void)filename; }
void ServerCommand(void) {}
void SpawnEntities(const char *mapname, char *entities, const char *spawnpoint) { (void)mapname; (void)entities; (void)spawnpoint; }
void WriteGame(const char *filename, qboolean autosave) { (void)filename; (void)autosave; }
void WriteLevel(const char *filename) { (void)filename; }

/* no changelevel entity in the level */
edict_t *
G_Find(edict_t *from, int fieldofs, const char *match)
{
	(void)from;
	(void)fieldofs;
	(void)match;
	return NULL;
}

static edict_t t274_spawned;

edict_t *
G_Spawn(void)
{
	memset(&t274_spawned, 0, sizeof(t274_spawned));
	return &t274_spawned;
}

/* the part of player/hud.c's BeginIntermission that ExitLevel reads */
void
BeginIntermission(const edict_t *targ)
{
	if (!targ || level.intermissiontime)
	{
		return;
	}

	level.intermissiontime = 1;
	level.changemap = targ->map;
}

static void
t274_dprintf(const char *fmt, ...)
{
	(void)fmt;
}

/*
 * One level end, as the game runs it: with a map list, EndDMLevel picks
 * the entry after mapname (sv_maplist is read through gi.cvar, as
 * InitGame reads it); without one, level.changemap is changemap, as a
 * level .sav or an entity map field gives it. Then ExitLevel queues the
 * gamemap through gi.AddCommandString, which is add.
 */
void
t274_game_exit(const char *maplist, const char *mapname,
		const char *changemap, void (*add)(const char *),
		cvar_t *(*cvar)(const char *, const char *, int))
{
	static cvar_t flags, clients;

	memset(&gi, 0, sizeof(gi));
	gi.AddCommandString = add;
	gi.cvar = cvar;
	gi.dprintf = t274_dprintf;
	memset(&level, 0, sizeof(level));
	memset(&flags, 0, sizeof(flags));
	memset(&clients, 0, sizeof(clients));
	dmflags = &flags;
	maxclients = &clients;

	if (maplist)
	{
		sv_maplist = gi.cvar("sv_maplist", "", 0);
		Q_strlcpy(level.mapname, mapname, sizeof(level.mapname));
		EndDMLevel();
	}
	else
	{
		level.changemap = changemap;
	}

	ExitLevel();
}
