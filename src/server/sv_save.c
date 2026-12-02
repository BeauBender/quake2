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

#include "header/server.h"

void CM_ReadPortalState(fileHandle_t f);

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
 * Copies the savegame in save/<src>/ to save/<dst>/. False, with a
 * message, when save/<src>/server.ssv cannot be opened or save/<dst>/
 * cannot be made (a file in its place, say): nothing is copied or
 * wiped then, and the engine goes on (FIX269). The slot may
 * have a '.' in its name: a directory under save/ stands in for no file
 * the engine opens by name, and `save my.game` has always worked.
 */
qboolean
SV_CopySaveGame(char *src, char *dst)
{
	char name[MAX_OSPATH], name2[MAX_OSPATH];
	size_t l, len;
	char *found;
	FILE *f;

	Com_DPrintf("SV_CopySaveGame(%s, %s)\n", src, dst);

	/* copy the savegame over */
	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv", FS_Gamedir(), src);
	Com_sprintf(name2, sizeof(name2), "%s/save/%s", FS_Gamedir(), dst);
	len = strlen(name2);
	Com_sprintf(name2, sizeof(name2), "%s/save/%s/server.ssv", FS_Gamedir(), dst);

	/* the source and the destination are checked before the destination
	   is wiped: a copy that cannot happen leaves the slot as it was
	   (FIX269) */
	f = Q_fopen(name, "rb");

	if (!f)
	{
		Com_Printf("savegame: couldn't open %s; save/%s is left as it is.\n",
				name, dst);
		return false;
	}

	fclose(f);

	/* the base is save/<dst> itself, so its name is not held to the
	   no-dot rule; the ".." rule still holds */
	if (!FS_CreateCommandPath("savegame", name2, len))
	{
		return false;
	}

	SV_WipeSavegame(dst);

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
	Sys_TryMkdir(name);  /* there: a file was just written into it */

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
SV_ReadConfigStrings(fileHandle_t f)
{
	int i;

	FS_Read(sv.configstrings, sizeof(sv.configstrings), f);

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
	fileHandle_t f;

	Com_DPrintf("SV_ReadLevelFile()\n");

	Com_sprintf(name, sizeof(name), "save/current/%s.sv2", sv.name);
	FS_FOpenFile(name, &f, true);

	if (!f)
	{
		Com_Printf("Failed to open %s\n", name);
		return;
	}

	SV_ReadConfigStrings(f);
	CM_ReadPortalState(f);
	FS_FCloseFile(f);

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
	char comment[32];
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
	Sys_TryMkdir(name);  /* there: a file was just written into it */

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
 * The sizes in server.ssv as SV_WriteServerFile writes it: a header of
 * the comment and the mapcmd, then one record per CVAR_LATCH cvar, a
 * name and a value. A file longer than SV_SSV_MAX holds more records
 * than any game has latched cvars and is refused unread (FIX273).
 */
#define SV_SSV_HEADER (32 + MAX_SAVE_TOKEN_CHARS)
#define SV_SSV_RECORD (LATCH_CVAR_SAVELENGTH + 128)
#define SV_SSV_MAX (SV_SSV_HEADER + 4096 * SV_SSV_RECORD)

/*
 * One fixed-size field of server.ssv, at *pos of the len bytes in data,
 * into buf (size bytes), and *pos moved past it. Returns 1 for a field
 * that ends in a NUL inside its bytes, as SV_WriteServerFile writes
 * every field, 0 for the end of the file before the field, and -1 for a
 * field that is not one: cut short by the end of the file, or with no
 * NUL in its bytes (FIX273). buf always ends in a NUL.
 */
static int
SV_ReadServerField(const byte *data, int len, int *pos, char *buf, int size,
		const char *what)
{
	int r;

	memset(buf, 0, size);

	if (*pos >= len)
	{
		return 0;
	}

	r = (len - *pos < size) ? len - *pos : size;
	memcpy(buf, data + *pos, r);
	*pos += r;

	if ((r != size) || !memchr(buf, '\0', size))
	{
		buf[size - 1] = '\0';
		Com_Printf("SV_ReadServerFile: refused server.ssv: its %s field %s.\n",
				what, (r != size) ? "is cut short" : "has no end");
		return -1;
	}

	return 1;
}

/*
 * Goes through the len bytes of server.ssv in data: the comment, the
 * mapcmd and the CVAR_LATCH cvars. With apply false it only checks every
 * field, so that a file that is refused changes nothing; with apply true
 * it sets the cvars and copies the mapcmd into mapcmd
 * (MAX_SAVE_TOKEN_CHARS bytes). Both passes read the same bytes, read
 * from the file once (FIX273).
 */
static qboolean
SV_ScanServerFile(qboolean apply, const byte *data, int len, char *mapcmd)
{
	char string[128];
	char comment[32];
	const char *reason;
	int pos = 0;

	/* the comment field, then the mapcmd; neither may be missing */
	if ((SV_ReadServerField(data, len, &pos, comment, sizeof(comment),
				"comment") != 1) ||
		(SV_ReadServerField(data, len, &pos, mapcmd, MAX_SAVE_TOKEN_CHARS,
				"map") != 1))
	{
		Com_Printf("SV_ReadServerFile: refused server.ssv: it is not a whole savegame header.\n");
		return false;
	}

	/* SV_Map refuses these too, but only after the cvars are set and
	   SV_InitGame has run; a save with them is refused before either
	   (FIX273) */
	if (strpbrk(mapcmd, "\"\n"))
	{
		Com_Printf("SV_ReadServerFile: refused server.ssv: its map has a quote or a line break.\n");
		return false;
	}

	/* read all CVAR_LATCH cvars
	   these will be things like
	   coop, skill, deathmatch, etc */
	while (1)
	{
		char cvarname[LATCH_CVAR_SAVELENGTH];
		int r = SV_ReadServerField(data, len, &pos, cvarname,
				sizeof(cvarname), "cvar name");

		if (r == 0)
		{
			return true;
		}

		if ((r < 0) ||
			(SV_ReadServerField(data, len, &pos, string, sizeof(string),
				"cvar value") != 1))
		{
			return false;
		}

		/* no cvar that holds console text (nextserver, nextdemo).
		   Asked in the checking pass alone, before anything is set
		   (FIX273). */
		reason = apply ? NULL : Cvar_SavegameRefusal(cvarname);

		if (reason)
		{
			Com_Printf("SV_ReadServerFile: refused server.ssv: its cvar %s %s.\n",
					cvarname, reason);
			return false;
		}

		if (apply)
		{
			Com_DPrintf("Set %s = %s\n", cvarname, string);
			Cvar_ForceSet(cvarname, string);
		}
	}
}

/*
 * <gamedir>/save/<slot>/server.ssv, the file SV_CopySaveGame copies,
 * read whole into *data (len bytes, freed with Z_Free). Returns the
 * length, or -1, with nothing allocated, for a file that is missing,
 * longer than SV_SSV_MAX, or not read to its length. It was read
 * through the search path, where a pak in the write directory comes
 * before the file the copy wrote (FIX274).
 */
static int
SV_LoadServerFile(const char *slot, byte **data)
{
	char name[MAX_OSPATH];
	FILE *f;
	long len;

	*data = NULL;
	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv", FS_Gamedir(), slot);
	f = Q_fopen(name, "rb");

	if (!f)
	{
		Com_Printf("Couldn't read %s\n", name);
		return -1;
	}

	if (fseek(f, 0, SEEK_END) != 0)
	{
		len = -1;
	}
	else
	{
		len = ftell(f);
	}

	if ((len < 0) || (len > SV_SSV_MAX) || (fseek(f, 0, SEEK_SET) != 0))
	{
		Com_Printf("SV_ReadServerFile: refused server.ssv: its length %ld is not one of a savegame.\n",
				len);
		fclose(f);
		return -1;
	}

	*data = Z_Malloc((int)len + 1);

	if ((len > 0) && (fread(*data, 1, len, f) != (size_t)len))
	{
		Com_Printf("SV_ReadServerFile: refused server.ssv: it could not be read whole.\n");
		Z_Free(*data);
		*data = NULL;
		fclose(f);
		return -1;
	}

	fclose(f);

	return (int)len;
}

/*
 * The checking pass of SV_ReadServerFile over save/<slot>/server.ssv,
 * before load copies the slot over save/current: a refused file leaves
 * save/current as it was (FIX274). Sets nothing.
 */
static qboolean
SV_CheckServerFile(const char *slot)
{
	char mapcmd[MAX_SAVE_TOKEN_CHARS];
	byte *data;
	int len;
	qboolean ok;

	len = SV_LoadServerFile(slot, &data);

	if (len < 0)
	{
		return false;
	}

	ok = SV_ScanServerFile(false, data, len, mapcmd);
	Z_Free(data);

	return ok;
}

/*
 * Returns false, with nothing changed, when server.ssv cannot be read or
 * a field in it is refused; the load then stops before SV_Map.
 */
static qboolean
SV_ReadServerFile(void)
{
	char name[MAX_OSPATH];
	char workdir[MAX_OSPATH];
	char mapcmd[MAX_SAVE_TOKEN_CHARS];
	byte *data;
	int len;
	qboolean ok;

	Com_DPrintf("SV_ReadServerFile()\n");

	/* the file is read once, and the whole of it is checked before a
	   cvar is set (FIX273) */
	len = SV_LoadServerFile("current", &data);

	if (len < 0)
	{
		return false;
	}

	ok = SV_ScanServerFile(false, data, len, mapcmd) &&
		SV_ScanServerFile(true, data, len, mapcmd);
	Z_Free(data);

	if (!ok)
	{
		return false;
	}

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
		return true;
	}

	ge->ReadGame("game.ssv");

	Sys_SetWorkDir(workdir);

	return true;
}

void
SV_Loadgame_f(void)
{
	char name[MAX_OSPATH];
	FILE *f;
	char *dir;
	qboolean isautosave;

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
	Com_sprintf(name, sizeof(name), "%s/save/%s/server.ssv",
				FS_Gamedir(), Cmd_Argv(1));
	f = Q_fopen(name, "rb");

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

	fclose(f);

	/* a slot whose server.ssv is refused is not copied over
	   save/current, so its level files never reach the running game
	   (FIX274); the copy is read again below, so that what is set is
	   what was copied */
	if (!SV_CheckServerFile(Cmd_Argv(1)))
	{
		return;
	}

	/* the failure was reported; the running game is left as it is */
	if (!SV_CopySaveGame(Cmd_Argv(1), "current"))
	{
		return;
	}

	/* a server.ssv that cannot be read or is refused was reported, and
	   the running game is left as it is (FIX273) */
	if (!SV_ReadServerFile())
	{
		return;
	}

	/* go to the map */
	sv.state = ss_dead; /* don't save current level when changing */
	SV_Map(false, svs.mapcmd, true, isautosave);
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

	/* copy it off; when the files above could not be written into
	   save/current, the copy finds no server.ssv there and leaves the
	   slot as it was (FIX269) */
	if (!SV_CopySaveGame("current", dir))
	{
		Com_Printf("The game was not saved.\n");
		return;
	}

	Com_Printf("Done.\n");
}

