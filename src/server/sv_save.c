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

qboolean CM_ReadPortalState(fileHandle_t f);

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

/* False if the file ends before the configstrings do. */
static qboolean
SV_ReadConfigStrings(fileHandle_t f)
{
	int i;

	if (FS_FRead(sv.configstrings, sizeof(sv.configstrings), 1, f) !=
		sizeof(sv.configstrings))
	{
		return false;
	}

	/* ensure the configstrings are null terminated */
	for (i = 0; i < MAX_CONFIGSTRINGS; i++)
	{
		/* only null terminate the last index of the statusbar code section */
		if ((i < CS_STATUSBAR) || (i >= (CS_STATUSBAR_END - 1)))
		{
			sv.configstrings[i][sizeof(sv.configstrings[i]) - 1] = '\0';
		}
	}

	return true;
}

void
SV_ReadLevelFile(void)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];
	fileHandle_t f;
	qboolean isread;

	Com_DPrintf("SV_ReadLevelFile()\n");

	Com_sprintf(name, sizeof(name), "save/current/%s.sv2", sv.name);
	FS_FOpenFile(name, &f, true);

	if (!f)
	{
		Com_Printf("Failed to open %s\n", name);
		return;
	}

	isread = SV_ReadConfigStrings(f) && CM_ReadPortalState(f);
	FS_FCloseFile(f);

	/* the level is half loaded: the game ends, not the engine (FIX434) */
	if (!isread)
	{
		Com_Error(ERR_DROP, "Can't load the level: %s is damaged", name);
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
 * Reads one fixed-size field of server.ssv. False if the file ends
 * before the field does or if no NUL ends the string in it, neither of
 * which SV_WriteServerFile writes.
 */
static qboolean
SV_ReadServerField(FILE *f, char *field, size_t size)
{
	return (fread(field, 1, size, f) == size) && memchr(field, 0, size);
}

/*
 * Reads a slot's server.ssv, false if it is damaged: comment and mapcmd
 * get the menus' line and the map command, and with keep the cvars are
 * kept for SV_StartSavedGame. Without it nothing changes.
 */
static qboolean
SV_ReadServerFile(FILE *f, char comment[SAVE_COMMENT_CHARS],
		char mapcmd[MAX_SAVE_TOKEN_CHARS], qboolean keep)
{
	char cvarname[LATCH_CVAR_SAVELENGTH], string[128];
	qboolean ok;
	int c;

	rewind(f);
	ok = SV_ReadServerField(f, comment, SAVE_COMMENT_CHARS) &&
		SV_ReadServerField(f, mapcmd, MAX_SAVE_TOKEN_CHARS);

	/* read all CVAR_LATCH cvars
	   these will be things like
	   coop, skill, deathmatch, etc */
	while (ok && ((c = fgetc(f)) != EOF))
	{
		ungetc(c, f);
		ok = SV_ReadServerField(f, cvarname, sizeof(cvarname)) &&
			SV_ReadServerField(f, string, sizeof(string));

		if (ok && keep)
		{
			Com_DPrintf("Set %s = %s\n", cvarname, string);
			Cvar_SavedAdd(cvarname, string);
		}
	}

	return ok;
}

static FILE *
SV_OpenServerFile(const char *slot, char *name, size_t size)
{
	Com_sprintf(name, size, "%s/save/%s/server.ssv", FS_Gamedir(), slot);

	return Q_fopen(name, "rb");
}

/*
 * What `load <slot>` would find, so that a menu marks the save it would
 * refuse. comment gets the slot's line: that of the save, or a mark.
 */
savestate_t
SV_SaveSlotState(const char *slot, char comment[SAVE_COMMENT_CHARS])
{
	char name[MAX_OSPATH], mapcmd[MAX_SAVE_TOKEN_CHARS];
	FILE *f = SV_OpenServerFile(slot, name, sizeof(name));
	qboolean isread;

	if (!f)
	{
		Q_strlcpy(comment, "<empty>", SAVE_COMMENT_CHARS);
		return SAVE_EMPTY;
	}

	isread = SV_ReadServerFile(f, comment, mapcmd, false);
	fclose(f);

	if (!isread)
	{
		Q_strlcpy(comment, "<damaged>", SAVE_COMMENT_CHARS);
		return SAVE_DAMAGED;
	}

	return SAVE_GOOD;
}

static void
SV_StartSavedGame(const char *mapcmd)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];

	Cvar_SavedApply();

	/* start a new game fresh with new cvars */
	SV_InitGame();

	Q_strlcpy(svs.mapcmd, mapcmd, sizeof(svs.mapcmd));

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

void
SV_Loadgame_f(void)
{
	char name[MAX_OSPATH], mapcmd[MAX_SAVE_TOKEN_CHARS];
	char comment[SAVE_COMMENT_CHARS];
	FILE *f;
	char *dir;
	qboolean isautosave, isread, iscopied;

	if (Cmd_Argc() != 2)
	{
		Com_Printf("USAGE: loadgame <directory>\n");
		return;
	}

	Com_Printf("Loading game...\n");

	dir = Cmd_Argv(1);

	if (strstr(dir, "..") || strstr(dir, "/") || strstr(dir, "\\"))
	{
		Com_Printf("Bad savedir.\n");
		return;
	}

	/* make sure the server.ssv file exists */
	f = SV_OpenServerFile(Cmd_Argv(1), name, sizeof(name));

	if (!f)
	{
		Com_Printf("No such savegame: %s\n", name);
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

	/* checked before the copy, which replaces save/current; what still
	   waits for the running game goes only when that game does */
	isread = SV_ReadServerFile(f, comment, mapcmd, false);
	iscopied = isread && SV_CopySaveGame(Cmd_Argv(1), "current");

	if (iscopied)
	{
		Cvar_SavedDrop();
		isread = SV_ReadServerFile(f, comment, mapcmd, true);

		if (!isread)
		{
			/* what it kept is not for the game that runs on */
			Cvar_SavedDrop();
		}
	}

	fclose(f);

	if (!isread)
	{
		Com_Printf("Can't load the savegame: its server.ssv is damaged.\n");
	}

	if (!isread || !iscopied)
	{
		return;
	}

	SV_StartSavedGame(mapcmd);

	/* go to the map */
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

	if (!strcmp(Cmd_Argv(1), "current"))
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

	if (strstr(dir, "..") || strstr(dir, "/") || strstr(dir, "\\"))
	{
		Com_Printf("Bad savedir.\n");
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

