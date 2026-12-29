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

#include <errno.h>

#include <sys/stat.h>

#ifdef _WIN32
#define lstat stat /* no links there */
#define S_IFLNK 0xA000
#endif

#include "header/server.h"

qboolean CM_ReadPortalState(FILE *f);

/*
 * A save is made whole or not at all (FIX554). Its files are written to
 * SAVE_NEW, a directory in the slot. When they are all there, the older
 * ones step aside into SAVE_OLD, and SAVE_NEW gets the name SAVE_DONE.
 * That one rename makes the save: from then on the slot has the new one,
 * before it the older one, whenever the program ends. What is left to do
 * the names say (SV_LeftIn). docs/runbook/FIX554.md has the steps.
 */
#define SAVE_NEW ".saving"
#define SAVE_DONE ".saved"
#define SAVE_OLD ".before"

/* the files of a save */
static const char *const savefiles[] = {"server.ssv", "game.ssv", "*.sav", "*.sv2"};

/* why the last save or load was not made */
static char savefault[MAX_QPATH + 256];

/* Notes what failed, with the system's reason if it gives one. Always false. */
static qboolean
SV_SaveFault(const char *what)
{
	Com_sprintf(savefault, sizeof(savefault), "%.100s: %s", what,
			errno ? strerror(errno) : "it is not a file");

	return false;
}

/* a file or a directory of a slot; where is "." for the slot itself */
static void
SV_SlotPath(char path[MAX_OSPATH], const char *slot, const char *where, const char *file)
{
	Com_sprintf(path, MAX_OSPATH, "%s/save/%s/%s/%s", FS_Gamedir(), slot, where, file);
}

/* what is in a slot under that name: S_IFREG and the like, 0 for nothing. A
   link is not followed. */
static int
SV_FileType(const char *slot, const char *where, const char *file)
{
	char path[MAX_OSPATH];
	struct stat st;

	SV_SlotPath(path, slot, where, file);

	return lstat(path, &st) ? 0 : (st.st_mode & S_IFMT);
}

/* The files of a directory of a slot that match a pattern, for StrList_Free.
   False if the system did not list all of them; a directory that is not there
   has none. */
static qboolean
SV_ListFiles(strlist_t *found, const char *slot, const char *where, const char *pattern)
{
	char path[MAX_OSPATH];

	SV_SlotPath(path, slot, where, pattern);
	*found = FS_ListFiles(path, 0, 0);

	return !errno || (errno == ENOENT) || SV_SaveFault(va("save/%s", slot));
}

/*
 * Moves the files in where that match a pattern, by their names, from one
 * directory of a slot to another; from one to the same it only looks. One that
 * is not there has nothing to move.
 */
static qboolean
SV_MoveFiles(const char *slot, const char *where, const char *pattern,
		const char *from, const char *to)
{
	char src[MAX_OSPATH], dst[MAX_OSPATH];
	qboolean bad, ok;
	strlist_t found;
	int i;

	/* all names first: a rename can change what a search still finds */
	ok = SV_ListFiles(&found, slot, where, pattern);

	for (i = 0; ok && (i < found.num); i++)
	{
		const char *name = strrchr(found.data[i], '/') + 1;
		const int type = SV_FileType(slot, where, name);

		/* a folder in the slot is not of its save, and stays */
		if ((type == S_IFDIR) && !strcmp(where, "."))
		{
			continue;
		}

		/* a new file has to be one, and to find no folder in its place */
		bad = strcmp(where, from) && ((type != S_IFREG) || (SV_FileType(slot, from, name) == S_IFDIR));
		SV_SlotPath(src, slot, from, name);
		SV_SlotPath(dst, slot, to, name);
		errno = 0;

		if (bad || (strcmp(from, to) && (Sys_Rename(src, dst) != 0) && (errno != ENOENT)))
		{
			ok = SV_SaveFault(name);
		}
	}

	StrList_Free(&found);

	return ok;
}

/* on the folder of the saves: two programs can have one home folder */
static int savelock = -1;

/* Waits for another program, about two seconds: a level change, unlike a
   save, cannot be asked for again. SV_CloseSaves follows. */
static qboolean
SV_LockSaves(void)
{
	char path[MAX_OSPATH];
	int i;

	Com_sprintf(path, sizeof(path), "%s/save", FS_Gamedir());

	for (i = 0; i < 200; i++)
	{
		SV_CloseSaves();

		if (Sys_LockDir(path, &savelock))
		{
			return true;
		}

		Sys_Nanosleep(10000000);
	}

	Q_strlcpy(savefault, "another program saves or loads", sizeof(savefault));

	return false;
}

/*
 * Where files of a slot's save still are, if it was cut off: SAVE_DONE has the
 * rest of the new one, SAVE_OLD without it the older ones that stepped aside.
 * With neither it is the slot itself.
 */
static const char *
SV_LeftIn(const char *slot)
{
	return (SV_FileType(slot, ".", SAVE_DONE) == S_IFDIR) ? SAVE_DONE :
		(SV_FileType(slot, ".", SAVE_OLD) == S_IFDIR) ? SAVE_OLD : ".";
}

/* Removes the three directories of a save. The one whose files were moved
   stays if there is still one in it. */
static qboolean
SV_RemoveDirs(const char *slot, const char *moved)
{
	/* SAVE_DONE last: without it the files in SAVE_OLD would come back */
	static const char *const dirs[] = {SAVE_OLD, SAVE_NEW, SAVE_DONE};
	char path[MAX_OSPATH];
	qboolean ok = true;
	int i;

	for (i = 0; ok && (i < ARRLEN(dirs)); i++)
	{
		const int type = SV_FileType(slot, ".", dirs[i]);

		SV_SlotPath(path, slot, ".", dirs[i]);

		if ((type == S_IFDIR) && strcmp(dirs[i], moved))
		{
			Sys_RemoveDir(path);
		}
		else if ((type == S_IFDIR) || (type == S_IFLNK))
		{
			Sys_Remove(path); /* not what a link names: a slot can be somebody else's */
		}

		errno = EEXIST;
		ok = !SV_FileType(slot, ".", dirs[i]) || SV_SaveFault(dirs[i]);
	}

	return ok;
}

/*
 * Ends what a save has begun in a slot, or what one left that was cut off
 * with the program: the slot gets its older save back, or the rest of the new
 * one. False if that cannot be done yet.
 */
static qboolean
SV_Settle(const char *slot)
{
	const char *left = SV_LeftIn(slot);

	return (!strcmp(left, ".") || SV_MoveFiles(slot, left, "*", left, ".")) && SV_RemoveDirs(slot, left);
}

/* A slot, to be read; SV_CloseSaves follows. If another program has it for
   too long, it is taken as it is. */
void
SV_OpenSlot(const char *slot)
{
	if (SV_LockSaves())
	{
		SV_Settle(slot);
	}
}

static qboolean
SV_MakeDir(const char *slot, const char *dir)
{
	char path[MAX_OSPATH];

	SV_SlotPath(path, slot, dir, "");
	errno = 0;

	return FS_CreatePathTry(path) || SV_SaveFault(va("save/%s", slot));
}

/* Makes the empty directory for the files of a new save. SV_EndSave follows,
   whatever this returns. */
static qboolean
SV_BeginSave(const char *slot)
{
	return SV_Settle(slot) && SV_MakeDir(slot, SAVE_NEW);
}

/*
 * The new files take their places, if all of them are there (ok): instead of
 * the slot's save, or beside its other files. If not, or if one of them has no
 * place, the slot keeps what it had. True if the save is made, and then it
 * is: a file that does not reach its place now, the next SV_Settle moves.
 */
static qboolean
SV_EndSave(const char *slot, qboolean instead, qboolean ok)
{
	char path[MAX_OSPATH], done[MAX_OSPATH];
	int i;

	ok = ok && SV_MakeDir(slot, SAVE_OLD);

	for (i = 0; ok && instead && (i < ARRLEN(savefiles)); i++)
	{
		ok = SV_MoveFiles(slot, ".", savefiles[i], ".", SAVE_OLD);
	}

	/* and by the new names: one can stand there in other letter case */
	ok = ok && SV_MoveFiles(slot, SAVE_NEW, "*", ".", SAVE_OLD);
	SV_SlotPath(path, slot, ".", SAVE_NEW);
	SV_SlotPath(done, slot, ".", SAVE_DONE);
	ok = ok && (!Sys_Rename(path, done) || SV_SaveFault(SAVE_DONE));
	SV_Settle(slot);

	return ok;
}

/* Closes a file that was written. True if all of it is in the file. */
static qboolean
SV_CloseWritten(FILE *f)
{
	const qboolean ok = !ferror(f);
	const int err = errno;

	/* the last write is this one's */
	if (fclose(f) != 0)
	{
		return false;
	}

	errno = err;

	return ok;
}

/*
 * Removes the files of a save from a slot, with what is left of one that was
 * cut off, and what a program that has the slot for too long has begun there.
 * server.ssv goes first: the rest is no save, whatever stays of it, and
 * SV_CopySaveFiles of that program looks for it last. If it cannot go, or if
 * files that are left elsewhere would come back and be half a save, the rest
 * stays too, but not with all. False if a file stays. SV_CloseSaves follows.
 */
static qboolean
SV_RemoveSave(const char *slot, qboolean all)
{
	strlist_t found;
	qboolean ok;
	int i, k;

	if (!SV_LockSaves() || (!SV_Settle(slot) && all))
	{
		SV_RemoveDirs(slot, ".");
	}

	ok = !strcmp(SV_LeftIn(slot), ".");

	for (i = 0; (i < ARRLEN(savefiles)) && (ok || all || (i > 1)); i++)
	{
		ok = SV_ListFiles(&found, slot, ".", savefiles[i]) && ok;

		for (k = 0; k < found.num; k++)
		{
			const char *name = strrchr(found.data[k], '/') + 1;
			int type;

			Sys_Remove(found.data[k]);
			type = SV_FileType(slot, ".", name);

			/* a folder with such a name is not of the save */
			if (type && (type != S_IFDIR))
			{
				ok = SV_SaveFault(name);
			}
		}

		StrList_Free(&found);
	}

	return ok;
}

/*
 * Delete save/<XXX>/
 */
void
SV_WipeSavegame(char *savename)
{
	Com_DPrintf("SV_WipeSaveGame(%s)\n", savename);

	/* twice: a new game would go on in the levels that stay */
	if (!SV_RemoveSave(savename, true) && !SV_RemoveSave(savename, true))
	{
		Com_Printf("The older files in save/%s were not all deleted: %s.\n", savename, savefault);
	}

	SV_CloseSaves();
}

/* for the menus: a save, with the slot. One that is a link leads to a folder
   that can hold more than a save. */
void
SV_DeleteSave(const char *slot)
{
	const qboolean link = SV_FileType(".", ".", slot) == S_IFLNK;
	char name[MAX_OSPATH];

	SV_SlotPath(name, ".", ".", slot);

	if (!SV_RemoveSave(slot, false))
	{
		Com_Printf("The files in save/%s were not all deleted: %s.\n", slot, savefault);
	}
	else if (link)
	{
		Sys_Remove(name);
	}
	else
	{
		Sys_RemoveDir(name);
	}

	SV_CloseSaves();
}

/* False if dst is not all of src. */
static qboolean
CopyFile(char *src, char *dst)
{
	FILE *f1, *f2;
	size_t l;
	byte buffer[65536];
	qboolean ok;

	Com_DPrintf("CopyFile (%s, %s)\n", src, dst);

	errno = 0;
	f1 = Q_fopen(src, "rb");

	if (!f1)
	{
		return false;
	}

	f2 = Q_fopen(dst, "wb");

	if (!f2)
	{
		fclose(f1);
		return false;
	}

	do
	{
		l = fread(buffer, 1, sizeof(buffer), f1);
	}
	while (l && (fwrite(buffer, 1, l, f2) == l));

	ok = !ferror(f1);
	fclose(f1);

	return SV_CloseWritten(f2) && ok;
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

/* one file of a save, from its slot to the new files of another; with lacks
   it can be missing */
static qboolean
SV_CopySaveFile(const char *src, const char *dst, const char *file, qboolean lacks)
{
	char name[MAX_OSPATH], name2[MAX_OSPATH];

	SV_SlotPath(name, src, ".", file);
	SV_SlotPath(name2, dst, SAVE_NEW, file);

	return (lacks && !Sys_IsFile(name)) || CopyFile(name, name2) || SV_SaveFault(file);
}

/*
 * A save of an older version can lack game.ssv, or the .sv2 of a level, which
 * is said when that is read. The game that was loaded from it goes on, so one
 * that it saves lacks the .sv2 too.
 */
static qboolean
SV_CopySaveFiles(const char *src, const char *dst)
{
	char name[MAX_OSPATH];
	strlist_t found;
	qboolean ok;
	int i;

	ok = SV_CopySaveFile(src, dst, "server.ssv", false) &&
		SV_CopySaveFile(src, dst, "game.ssv", !strcmp(dst, "current"));

	ok = SV_ListFiles(&found, src, ".", "*.sav") && ok;

	for (i = 0; ok && (i < found.num); i++)
	{
		if (Sys_IsDir(found.data[i]))
		{
			continue;
		}

		Q_strlcpy(name, strrchr(found.data[i], '/') + 1, sizeof(name));
		ok = SV_CopySaveFile(src, dst, name, false);

		/* change sav to sv2 */
		strcpy(name + strlen(name) - 3, "sv2");
		ok = ok && SV_CopySaveFile(src, dst, name, true);
	}

	StrList_Free(&found);

	/* a program that did not wait any longer can have emptied it by now */
	return ok && (SV_FileType(src, ".", "server.ssv") || SV_SaveFault("server.ssv"));
}

/* The save of src in place of that of dst. False if it cannot be made, for
   the reason in savefault, and dst is as it was. */
qboolean
SV_CopySaveGame(char *src, char *dst)
{
	Com_DPrintf("SV_CopySaveGame(%s, %s)\n", src, dst);

	if (!SV_Settle(src))
	{
		return false;
	}

	/* the same slot: its files would step aside before they are copied,
	   and `load current` would find nothing to read (FIX271) */
	if (SV_SameSaveSlot(src, dst))
	{
		return true;
	}

	return SV_EndSave(dst, true, SV_BeginSave(dst) && SV_CopySaveFiles(src, dst));
}

/* where the program stood when the game module got a directory to work in */
static char workdir[MAX_OSPATH];

/* The module finds its files in the working directory, by the bare name. */
static qboolean
SV_EnterSaveDir(char *dir)
{
	Sys_GetWorkDir(workdir, sizeof(workdir));

	if (Sys_SetWorkDir(dir))
	{
		return true;
	}

	workdir[0] = '\0';

	return false;
}

/* back to where the program stood */
static void
SV_LeaveSaveDir(void)
{
	if (workdir[0])
	{
		Sys_SetWorkDir(workdir);
		workdir[0] = '\0';
	}
}

/* The end of what SV_LockSaves began. SV_Shutdown calls it too: a module can
   end the game by its own error in the middle of a file. */
void
SV_CloseSaves(void)
{
	SV_LeaveSaveDir();
	Sys_UnlockDir(savelock);
	savelock = -1;
}

/*
 * The game module writes a file of its own among the new ones of save/current.
 * The stock module leaves no file when it could not write it whole.
 */
static qboolean
SV_WriteGameFile(char *file, qboolean level, qboolean autosave)
{
	char name[MAX_OSPATH];

	SV_SlotPath(name, "current", ".", SAVE_NEW);
	errno = 0;

	if (!SV_EnterSaveDir(name))
	{
		return SV_SaveFault("save/current");
	}

	if (level)
	{
		ge->WriteLevel(file);
	}
	else
	{
		ge->WriteGame(file, autosave);
	}

	SV_LeaveSaveDir();
	SV_SlotPath(name, "current", SAVE_NEW, file);

	if (!Sys_IsFile(name))
	{
		Com_sprintf(savefault, sizeof(savefault), "%s: the game did not write it", file);
		return false;
	}

	return true;
}

/* the level that runs, among the new files of save/current */
static qboolean
SV_WriteLevelFile(void)
{
	char name[MAX_OSPATH], file[MAX_QPATH + 4];
	FILE *f;

	Com_DPrintf("SV_WriteLevelFile()\n");

	/* no save ever had the files of such a level, and there is no
	   directory for them: it starts anew (FIX272) */
	if (strchr(sv.name, '/'))
	{
		Com_Printf("The state of level %s is not saved: its map is in a folder below maps.\n", sv.name);
		return true;
	}

	Com_sprintf(file, sizeof(file), "%s.sv2", sv.name);
	SV_SlotPath(name, "current", SAVE_NEW, file);
	errno = 0;
	f = Q_fopen(name, "wb");

	if (!f)
	{
		return SV_SaveFault(file);
	}

	fwrite(sv.configstrings, sizeof(sv.configstrings), 1, f);
	CM_WritePortalState(f);

	if (!SV_CloseWritten(f))
	{
		return SV_SaveFault(file);
	}

	Com_sprintf(file, sizeof(file), "%s.sav", sv.name);

	return SV_WriteGameFile(file, true, false);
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

	if (!SV_EnterSaveDir(name))
	{
		Com_Printf("Couldn't change to %s\n", name);
		return;
	}

	Com_sprintf(name, sizeof(name), "%s.sav", sv.name);
	ge->ReadLevel(name);

	SV_LeaveSaveDir();
}

/* the game that runs, among the new files of save/current */
static qboolean
SV_WriteServerFile(qboolean autosave)
{
	FILE *f;
	cvar_t *var;
	char name[MAX_OSPATH], string[128];
	char comment[SAVE_COMMENT_CHARS];
	time_t aclock;
	struct tm *newtime;

	Com_DPrintf("SV_WriteServerFile(%s)\n", autosave ? "true" : "false");

	SV_SlotPath(name, "current", SAVE_NEW, "server.ssv");
	errno = 0;
	f = Q_fopen(name, "wb");

	if (!f)
	{
		return SV_SaveFault("server.ssv");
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

	if (!SV_CloseWritten(f))
	{
		return SV_SaveFault("server.ssv");
	}

	/* write game state */
	return SV_WriteGameFile("game.ssv", false, autosave);
}

/*
 * Keeps the level that the player leaves in save/current, for the way back.
 * One that cannot be kept is there as an earlier visit left it, or not at
 * all, and starts anew.
 */
qboolean
SV_KeepLevel(void)
{
	const qboolean ok = SV_LockSaves() &&
		SV_EndSave("current", false, SV_BeginSave("current") && SV_WriteLevelFile());

	SV_CloseSaves();

	if (ok)
	{
		return true;
	}

	Com_Printf("The level %s was not kept: %s.\n", sv.name, savefault);

	return false;
}

/*
 * Brings save/current up to the running game, and copies it to a slot. The
 * save at the start of a level is one too, of a level that has no state yet.
 */
qboolean
SV_SaveGame(char *slot, qboolean autosave)
{
	const qboolean ok = SV_LockSaves() &&
		SV_EndSave("current", false, SV_BeginSave("current") &&
			(autosave || SV_WriteLevelFile()) && SV_WriteServerFile(autosave)) &&
		SV_CopySaveGame("current", slot);

	SV_CloseSaves();

	if (ok)
	{
		return true;
	}

	Com_Printf("The save%s was not made: %s.\n",
			autosave ? " at the start of the level" : "", savefault);

	return false;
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
 * else: of a save that was cut off, the one that SV_Settle would leave. It
 * is damaged if SV_WriteServerFile does not write such a file or if SV_Map
 * would refuse its map command.
 */
static savestate_t
SV_ReadServerFile(const char *slot)
{
	const size_t head = sizeof(serverfile) - sizeof(serverfile.cvars);
	const char *left = SV_LeftIn(slot);
	char name[MAX_OSPATH];
	size_t size;
	FILE *f;
	int i;

	SV_SlotPath(name, slot, SV_FileType(slot, left, "server.ssv") ? left : ".", "server.ssv");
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

	Cvar_SavedApply();

	/* start a new game fresh with new cvars */
	SV_InitGame(oneclient);

	/* read game state */
	Com_sprintf(name, sizeof(name), "%s/save/current", FS_Gamedir());

	/* the files are all there, and the disk still lets none of them move */
	if (SV_LockSaves() && !SV_Settle("current"))
	{
		Com_Error(ERR_DROP, "Can't start the loaded game: %s", savefault);
	}

	if (SV_EnterSaveDir(name))
	{
		ge->ReadGame("game.ssv");
	}
	else
	{
		Com_Printf("Couldn't change to %s\n", name);
	}

	SV_CloseSaves();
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
	qboolean isautosave, copied;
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

#ifndef DEDICATED_ONLY
	/* the start of the game ends the connection (SV_InitGame), and with it
	   goes the directory that the copy below would be made in */
	if (!svs.initialized && CL_DropChangesGame())
	{
		Com_Printf("Not loaded: the game directory changes back when this "
				"connection ends. Disconnect first.\n");
		return;
	}
#endif

	Com_Printf("Loading game...\n");

	/* one that is damaged replaces nothing in save/current */
	copied = SV_LockSaves();
	state = SV_ReadServerFile(dir);
	copied = copied && (state == SAVE_GOOD) && SV_CopySaveGame(dir, "current");
	SV_CloseSaves();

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

	/* what still waits for the running game goes only when that game does */
	if (state == SAVE_DAMAGED)
	{
		Com_Printf("Can't load the savegame: its server.ssv is damaged.\n");
		return;
	}

	if (!copied)
	{
		Com_Printf("The game was not loaded: %s.\n", savefault);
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
	   a connecting client. Then the server state, and copy it off */
	if (SV_SaveGame(dir, false))
	{
		Com_Printf("Done.\n");
	}
}

