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
 * Serverside savegame code.
 *
 * =======================================================================
 */

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "header/server.h"

qboolean CM_ReadPortalState(FILE *f);

/*
 * True if the start of a game leaves the game directory in use: it ends the
 * connection (SV_InitGame), and a server had named that one. The save/current
 * there is the player's last game in it, and not the new one's (FIX482).
 */
qboolean
SV_StartLeavesGame(void)
{
#ifndef DEDICATED_ONLY
	return !svs.initialized && CL_DropChangesGame();
#else
	return false;
#endif
}

/*
 * Delete save/<XXX>/
 */
void
SV_WipeSavegame(char *savename)
{
	char name[MAX_OSPATH];
	char *s;

	Com_DPrintf("SV_WipeSaveGame(%s)\n", savename);

	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv",
				FS_Gamedir(), savename);

	Sys_Remove(name);

	Com_sprintf(name, sizeof(name), "%s/save/%s/game.ssv",
				FS_Gamedir(), savename);

	Sys_Remove(name);

	Com_sprintf(name, sizeof(name), "%s/save/%s/*.sav", FS_Gamedir(), savename);
	s = Sys_FindFirst(name, 0, 0);

	while (s)
	{
		Sys_Remove(s);
		s = Sys_FindNext(0, 0);
	}

	Sys_FindClose();
	Com_sprintf(name, sizeof(name), "%s/save/%s/*.sv2", FS_Gamedir(), savename);
	s = Sys_FindFirst(name, 0, 0);

	while (s)
	{
		Sys_Remove(s);
		s = Sys_FindNext(0, 0);
	}

	Sys_FindClose();
}

static void
CopyFile(char *src, char *dst)
{
	FILE *f1, *f2;
	size_t l;
	byte buffer[65536];

	Com_DPrintf("CopyFile (%s, %s)\n", src, dst);

	f1 = Q_fopen(src, "rb");

	if (!f1)
	{
		return;
	}

	f2 = Q_fopen(dst, "wb");

	if (!f2)
	{
		fclose(f1);
		return;
	}

	while (1)
	{
		l = fread(buffer, 1, sizeof(buffer), f1);

		if (!l)
		{
			break;
		}

		fwrite(buffer, 1, l, f2);
	}

	fclose(f1);
	fclose(f2);
}

/*
 * True when save/<a> and save/<b> are the same slot. Identical names are
 * (a fast path). Otherwise it is what the filesystem says, not how the
 * names are spelled: both directories exist and have the same device and
 * inode, so `Current` is `current` on a volume that folds case and is not
 * on one that does not, and a link names a slot a third way. A destination
 * that does not exist yet is not the same slot (FIX271).
 *
 * Windows is not a built platform (record 0008): there the case-folding
 * comparison stays.
 */
static qboolean
SV_SameSaveSlot(const char *a, const char *b)
{
#ifndef _WIN32
	char pa[MAX_OSPATH], pb[MAX_OSPATH];
	struct stat sa, sb;
#endif

	if (strcmp(a, b) == 0)
	{
		return true;
	}

#ifdef _WIN32
	return Q_stricmp(a, b) == 0;
#else
	Com_sprintf(pa, sizeof(pa), "%s/save/%s", FS_Gamedir(), a);
	Com_sprintf(pb, sizeof(pb), "%s/save/%s", FS_Gamedir(), b);

	if (stat(pa, &sa) != 0 || stat(pb, &sb) != 0)
	{
		return false;
	}

	return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
}

/* False, with a line, when dst's directory cannot be made (a file is
   where it goes): nothing has been copied then. */
qboolean
SV_CopySaveGame(char *src, char *dst)
{
	char name[MAX_OSPATH], name2[MAX_OSPATH];
	size_t l, len;
	char *found;

	Com_DPrintf("SV_CopySaveGame(%s, %s)\n", src, dst);

	/* the same slot: the wipe below would delete the source before it is
	   copied, and `load current` would find nothing to read (FIX271) */
	if (SV_SameSaveSlot(src, dst))
	{
		return true;
	}

	SV_WipeSavegame(dst);

	/* copy the savegame over */
	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv", FS_Gamedir(), src);
	Com_sprintf(name2, sizeof(name2), "%s/save/%s/server.ssv", FS_Gamedir(), dst);

	if (!FS_CreatePathTry(name2))
	{
		Com_Printf("Couldn't make the savegame directory for %s\n", dst);
		return false;
	}

	CopyFile(name, name2);

	Com_sprintf(name, sizeof(name), "%s/save/%s/game.ssv", FS_Gamedir(), src);
	Com_sprintf(name2, sizeof(name2), "%s/save/%s/game.ssv", FS_Gamedir(), dst);
	CopyFile(name, name2);

	Com_sprintf(name, sizeof(name), "%s/save/%s/", FS_Gamedir(), src);
	len = strlen(name);
	Com_sprintf(name, sizeof(name), "%s/save/%s/*.sav", FS_Gamedir(), src);
	found = Sys_FindFirst(name, 0, 0);

	while (found)
	{
		strcpy(name + len, found + len);

		Com_sprintf(name2, sizeof(name2), "%s/save/%s/%s",
					FS_Gamedir(), dst, found + len);
		CopyFile(name, name2);

		/* change sav to sv2 */
		l = strlen(name);
		strcpy(name + l - 3, "sv2");
		l = strlen(name2);
		strcpy(name2 + l - 3, "sv2");
		CopyFile(name, name2);

		found = Sys_FindNext(0, 0);
	}

	Sys_FindClose();

	return true;
}

void
SV_WriteLevelFile(void)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];
	FILE *f;

	Com_DPrintf("SV_WriteLevelFile()\n");

	Com_sprintf(name, sizeof(name), "%s/save/current/%s.sv2",
				FS_Gamedir(), sv.name);
	f = Q_fopen(name, "wb");

	if (!f)
	{
		Com_Printf("Failed to open %s\n", name);
		return;
	}

	fwrite(sv.configstrings, sizeof(sv.configstrings), 1, f);
	CM_WritePortalState(f);
	fclose(f);

	Com_sprintf(name, sizeof(name), "%s/save/current", FS_Gamedir());
	Sys_GetWorkDir(workdir, sizeof(workdir));
	Sys_Mkdir(name);

	if (!Sys_SetWorkDir(name))
	{
		Com_Printf("Couldn't change to %s\n", name);
		Sys_SetWorkDir(workdir);
		return;
	}

	Com_sprintf(name, sizeof(name), "%s.sav", sv.name);
	ge->WriteLevel(name);

	Sys_SetWorkDir(workdir);
}

static void
SV_ReadConfigStrings(FILE *f)
{
	int i;

	/* a file that ends here has no portal states either, which
	   CM_ReadPortalState finds */
	fread(sv.configstrings, 1, sizeof(sv.configstrings), f);

	/* ensure the configstrings are null terminated */
	for (i = 0; i < MAX_CONFIGSTRINGS; i++)
	{
		/* only null terminate the last index of the statusbar code section */
		if ((i < CS_STATUSBAR) || (i >= (CS_STATUSBAR_END - 1)))
		{
			sv.configstrings[i][sizeof(sv.configstrings[i]) - 1] = '\0';
		}
	}
}

void
SV_ReadLevelFile(void)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];
	const char *bad = "missing";
	FILE *f;

	Com_DPrintf("SV_ReadLevelFile()\n");

	/* opened as it is written: FS_FOpenFile refuses the path of a level
	   with a long name */
	Com_sprintf(name, sizeof(name), "%s/save/current/%s.sv2",
				FS_Gamedir(), sv.name);
	f = Q_fopen(name, "rb");

	if (f)
	{
		SV_ReadConfigStrings(f);
		bad = CM_ReadPortalState(f) ? NULL : "damaged";
		fclose(f);
	}

	/* the level is half loaded: the game ends, not the engine (FIX434) */
	if (bad)
	{
		Com_Error(ERR_DROP, "Can't load the level: save/current/%s.sv2 is %s",
				sv.name, bad);
	}

	Com_sprintf(name, sizeof(name), "%s/save/current", FS_Gamedir());
	Sys_GetWorkDir(workdir, sizeof(workdir));

	if (!Sys_SetWorkDir(name))
	{
		Com_Printf("Couldn't change to %s\n", name);
		Sys_SetWorkDir(workdir);
		return;
	}

	Com_sprintf(name, sizeof(name), "%s.sav", sv.name);
	ge->ReadLevel(name);

	Sys_SetWorkDir(workdir);
}

void
SV_WriteServerFile(qboolean autosave)
{
	FILE *f;
	cvar_t *var;
	char name[MAX_OSPATH], string[128];
	char workdir[MAX_OSPATH];
	char comment[SAVE_COMMENT_CHARS];
	time_t aclock;
	struct tm *newtime;

	Com_DPrintf("SV_WriteServerFile(%s)\n", autosave ? "true" : "false");

	Com_sprintf(name, sizeof(name), "%s/save/current/server.ssv", FS_Gamedir());
	f = Q_fopen(name, "wb");

	if (!f)
	{
		Com_Printf("Couldn't write %s\n", name);
		return;
	}

	/* write the comment field */
	memset(comment, 0, sizeof(comment));

	if (!autosave)
	{
		time(&aclock);
		newtime = localtime(&aclock);
		Com_sprintf(comment, sizeof(comment), "%2i:%i%i %2i/%2i  ",
				newtime->tm_hour, newtime->tm_min / 10,
				newtime->tm_min % 10, newtime->tm_mon + 1,
				newtime->tm_mday);
		Q_strlcat(comment, sv.configstrings[CS_NAME], sizeof(comment));
	}
	else
	{
		/* autosaved */
		Com_sprintf(comment, sizeof(comment), "ENTERING %s",
				sv.configstrings[CS_NAME]);
	}

	fwrite(comment, 1, sizeof(comment), f);

	/* write the mapcmd */
	fwrite(svs.mapcmd, 1, sizeof(svs.mapcmd), f);

	/* write all CVAR_LATCH cvars
	   these will be things like coop,
	   skill, deathmatch, etc */
	for (var = cvar_vars; var; var = var->next)
	{
		char cvarname[LATCH_CVAR_SAVELENGTH] = {0};
		if (!(var->flags & CVAR_LATCH))
		{
			continue;
		}

		if ((strlen(var->name) >= sizeof(cvarname) - 1) ||
			(strlen(var->string) >= sizeof(string) - 1))
		{
			Com_Printf("Cvar too long: %s = %s\n", var->name, var->string);
			continue;
		}

		memset(string, 0, sizeof(string));
		strcpy(cvarname, var->name);
		strcpy(string, var->string);
		fwrite(cvarname, 1, sizeof(cvarname), f);
		fwrite(string, 1, sizeof(string), f);
	}

	fclose(f);

	/* write game state */
	Com_sprintf(name, sizeof(name), "%s/save/current", FS_Gamedir());
	Sys_GetWorkDir(workdir, sizeof(workdir));
	Sys_Mkdir(name);

	if (!Sys_SetWorkDir(name))
	{
		Com_Printf("Couldn't change to %s\n", name);
		Sys_SetWorkDir(workdir);
		return;
	}

	ge->WriteGame("game.ssv", autosave);

	Sys_SetWorkDir(workdir);
}

/*
 * More latched cvars than a game has: the engine and the stock game have
 * 12, a file of 3232 bytes. It bounds what a slot costs the menus and
 * `load`, whatever the size of its file (FIX434).
 */
#define MAX_SAVE_CVARS 1024

/* the last server.ssv read, as SV_WriteServerFile lays it out */
static struct
{
	char comment[SAVE_COMMENT_CHARS];
	char mapcmd[MAX_SAVE_TOKEN_CHARS];
	struct
	{
		char name[LATCH_CVAR_SAVELENGTH];
		char value[128];
	} cvars[MAX_SAVE_CVARS];
} serverfile;

static int num_serverfile_cvars;

#define SV_ENDS(field) (memchr((field), 0, sizeof(field)) != NULL)

/*
 * Reads a slot's server.ssv into serverfile, once, and changes nothing
 * else. It is damaged if SV_WriteServerFile does not write such a file or
 * if SV_Map would refuse its map command.
 */
static savestate_t
SV_ReadServerFile(const char *slot)
{
	const size_t head = sizeof(serverfile) - sizeof(serverfile.cvars);
	char name[MAX_OSPATH];
	size_t size;
	FILE *f;
	int i;

	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv", FS_Gamedir(), slot);
	f = Q_fopen(name, "rb");

	if (!f)
	{
		return SAVE_EMPTY;
	}

	size = fread(&serverfile, 1, sizeof(serverfile), f);
	fclose(f);

	/* one that fills the buffer can be longer still */
	if ((size < head) || (size == sizeof(serverfile)) ||
		((size - head) % sizeof(serverfile.cvars[0])) ||
		!SV_ENDS(serverfile.comment) || !SV_ENDS(serverfile.mapcmd) ||
		SV_LevelNameRefusal(serverfile.mapcmd))
	{
		return SAVE_DAMAGED;
	}

	num_serverfile_cvars = (size - head) / sizeof(serverfile.cvars[0]);

	for (i = 0; i < num_serverfile_cvars; i++)
	{
		if (!serverfile.cvars[i].name[0] || !SV_ENDS(serverfile.cvars[i].name) ||
			!SV_ENDS(serverfile.cvars[i].value))
		{
			return SAVE_DAMAGED;
		}
	}

	return SAVE_GOOD;
}

/*
 * What `load <slot>` would find, so that a menu marks the save it would
 * refuse. comment gets the slot's line: that of the save, or a mark.
 */
savestate_t
SV_SaveSlotState(const char *slot, char comment[SAVE_COMMENT_CHARS])
{
	const savestate_t state = SV_ReadServerFile(slot);

	Q_strlcpy(comment, (state == SAVE_GOOD) ? serverfile.comment :
		(state == SAVE_DAMAGED) ? "<damaged>" : "<empty>", SAVE_COMMENT_CHARS);

	return state;
}

static void
SV_StartSavedGame(qboolean oneclient)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];

	Cvar_SavedApply();

	/* start a new game fresh with new cvars */
	SV_InitGame(oneclient);

	/* read game state */
	Com_sprintf(name, sizeof(name), "%s/save/current", FS_Gamedir());
	Sys_GetWorkDir(workdir, sizeof(workdir));

	if (!Sys_SetWorkDir(name))
	{
		Com_Printf("Couldn't change to %s\n", name);
		Sys_SetWorkDir(workdir);
		return;
	}

	ge->ReadGame("game.ssv");

	Sys_SetWorkDir(workdir);
}

/*
 * What `save` takes: letters, digits, '_' and '-', fewer than MAX_QPATH.
 * Earlier versions took more, and `load` still does (FIX1).
 */
static qboolean
SV_SaveNameValid(const char *name)
{
	size_t i;

	if (!name[0])
	{
		return false;
	}

	for (i = 0; name[i]; i++)
	{
		const char c = name[i];

		if (i >= MAX_QPATH - 1)
		{
			return false;
		}

		if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
			  ((c >= '0') && (c <= '9')) || (c == '_') || (c == '-')))
		{
			return false;
		}
	}

	return true;
}

void
SV_Loadgame_f(void)
{
	char mapcmd[MAX_SAVE_TOKEN_CHARS];
	savestate_t state;
	char *dir;
	qboolean isautosave;
	double count = 0;
	int i;

	if (Cmd_Argc() != 2)
	{
		Com_Printf("USAGE: loadgame <directory>\n");
		return;
	}

	dir = Cmd_Argv(1);

	if (strstr(dir, "..") || strstr(dir, "/") || strstr(dir, "\\"))
	{
		Com_Printf("Bad savedir.\n");
		return;
	}

	/* the copy below would be made in the directory that goes */
	if (SV_StartLeavesGame())
	{
		Com_Printf("Not loaded: this server plays in another game directory "
				"than yours. Disconnect first.\n");
		return;
	}

	Com_Printf("Loading game...\n");

	/* make sure the server.ssv file exists */
	state = SV_ReadServerFile(dir);

	if (state == SAVE_EMPTY)
	{
		Com_Printf("No such savegame: %s/save/%s/server.ssv\n", FS_Gamedir(), dir);
		return;
	}

	Com_Printf("Savegame: %s\n", Cmd_Argv(1));

	if (strcmp(Cmd_Argv(1), "save0") == 0 ||
		strcmp(Cmd_Argv(1), "current") == 0)
	{
		isautosave = true;
	}
	else
	{
		isautosave = false;
	}

	/* refused before the copy, which replaces save/current; what still
	   waits for the running game goes only when that game does */
	if (state == SAVE_DAMAGED)
	{
		Com_Printf("Can't load the savegame: its server.ssv is damaged.\n");
		return;
	}

	if (!SV_CopySaveGame(dir, "current"))
	{
		return;
	}

	/* set all CVAR_LATCH cvars
	   these will be things like
	   coop, skill, deathmatch, etc */
	Cvar_SavedDrop();

	for (i = 0; i < num_serverfile_cvars; i++)
	{
		Com_DPrintf("Set %s = %s\n", serverfile.cvars[i].name, serverfile.cvars[i].value);
		Cvar_SavedAdd(serverfile.cvars[i].name, serverfile.cvars[i].value);

		if (!strcmp(serverfile.cvars[i].name, "maxclients"))
		{
			count = strtod(serverfile.cvars[i].value, NULL);
		}
	}

	/* the last use of serverfile: the start of the game can change `game`,
	   which runs configs, and one of them can read another slot */
	Q_strlcpy(mapcmd, serverfile.mapcmd, sizeof(mapcmd));

	SV_StartSavedGame((count >= 1) && (count < 2));

	/* go to the map */
	Q_strlcpy(svs.mapcmd, mapcmd, sizeof(svs.mapcmd));
	sv.state = ss_dead; /* don't save current level when changing */
	SV_Map(false, svs.mapcmd, true, isautosave);

	/* a mod can register a cvar later still, so these wait */
	Cvar_SavedReport();
}

void
SV_Savegame_f(void)
{
	char *dir;

	if (sv.state != ss_game)
	{
		Com_Printf("You must be in a game to save.\n");
		return;
	}

	if (Cmd_Argc() != 2)
	{
		Com_Printf("USAGE: savegame <directory>\n");
		return;
	}

	if (Cvar_VariableValue("deathmatch"))
	{
		Com_Printf("Can't savegame in a deathmatch\n");
		return;
	}

	/* in any case: where the volume ignores it, that is the same slot,
	   which the next level writes over (FIX1) */
	if (!Q_stricmp(Cmd_Argv(1), "current"))
	{
		Com_Printf("Can't save to 'current'\n");
		return;
	}

	if ((maxclients->value == 1) &&
		(CL_EDICT(&svs.clients[0])->client->ps.stats[STAT_HEALTH] <= 0))
	{
		Com_Printf("\nCan't savegame while dead!\n");
		return;
	}

	dir = Cmd_Argv(1);

	if (!SV_SaveNameValid(dir))
	{
		Com_Printf("Not saved: a save's name has only letters, digits, "
				"'_' and '-', at most %i.\n", MAX_QPATH - 1);
		return;
	}

	Com_Printf("Saving game...\n");

	/* archive current level, including all client edicts.
	   when the level is reloaded, they will be shells awaiting
	   a connecting client */
	SV_WriteLevelFile();

	/* save server state */
	SV_WriteServerFile(false);

	/* copy it off */
	if (!SV_CopySaveGame("current", dir))
	{
		Com_Printf("The save was not made.\n");
		return;
	}

	Com_Printf("Done.\n");
}

