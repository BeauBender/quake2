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
 * This file implements the game media download from the server
 *
 * =======================================================================
 */

#include "header/client.h"

extern cvar_t *allow_download;
extern cvar_t *allow_download_players;
extern cvar_t *allow_download_models;
extern cvar_t *allow_download_sounds;
extern cvar_t *allow_download_maps;

extern int precache_check;
extern int precache_spawncount;
extern int precache_tex;
extern int precache_model_skin;

extern byte *precache_model;

/* The names this precache has asked for. Each is asked for once, whatever
   ends its download. */
typedef struct asked_s
{
	struct asked_s *next;
	char name[];
} asked_t;

static asked_t *precache_asked;

/* CL_Download_f has said its line about a setting on this connection */
static qboolean download_off_told;

/* the length of precache_model */
static int precache_model_len;

/* a level goes on after so long without an answer */
#define DOWNLOAD_WAIT_MS 10000

static qboolean CL_CheckOrDownload(const char *filename, qboolean allowed);

static const char *env_suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};

#define PLAYER_MULT 5

/* ENV_CNT is map load, ENV_CNT+1 is first env map */
#define ENV_CNT (CS_PLAYERSKINS + MAX_CLIENTS * PLAYER_MULT)
#define TEXTURE_CNT (ENV_CNT + 13)

/*
 * The one place that sends a request, "download" or "nextdl". While its
 * answer is out no other is sent: the callers ask cls.downloadout first.
 */
static void
CL_SendDownload(const char *request)
{
	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, request);
	cls.downloadout = true;
	cls.downloadqueued = true;
	cls.downloadsent = cls.realtime;
}

/*
 * Called after each packet. Netchan_Transmit takes all of the queue along
 * or nothing.
 */
void
CL_DownloadSent(void)
{
	if (!cls.netchan.message.cursize)
	{
		cls.downloadqueued = false;
	}
}

static void
CL_SendHeldRequest(void)
{
	if (cl.held_request[0])
	{
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, cl.held_request);
		cl.held_request[0] = '\0';
		cl.strings_asked = cl.precache_due;
	}
}

/*
 * The answer came, or none will. What was held for it is sent. A precache
 * that waits for it goes on with CL_RequestNextDownload, which the caller
 * calls when it is done with the answer.
 */
void
CL_DownloadAnswered(void)
{
	cls.downloadout = false;
	cls.downloadqueued = false;
	CL_SendHeldRequest();
}

/*
 * The download goes no further. What there is of its file stays, for the
 * next request of that name to resume. An answer that is still out finds
 * no name, and goes nowhere.
 */
void
CL_StopDownload(void)
{
	if (cls.download)
	{
		fclose(cls.download);
		cls.download = NULL;
	}

	cls.downloadname[0] = '\0';
	cls.downloadpercent = 0;
}

/*
 * A new connection. What was asked for went with the one before, and so did
 * the level that was on its way: svc_reconnect leaves cl as it was.
 */
void
CL_DownloadConnected(void)
{
	precache_check = 0;
	cl.precache_due = false;
	cl.precache_waits = false;
	cl.strings_asked = false;
	cl.held_request[0] = '\0';
	download_off_told = false;
	CL_StopDownload();
	CL_DownloadAnswered();
}

qboolean
CL_DownloadSilent(void)
{
	return cls.downloadout && (cls.realtime - cls.downloadsent >= DOWNLOAD_WAIT_MS);
}

/*
 * True while the server's "changing" and "reconnect" are left out, so that
 * a file of the level is not stopped: a precache runs or is due, and it asks
 * for the level when it is done. Its "begin", or the request for the strings
 * before it, has the old level's number, which the server answers with the
 * new level. With no precache nothing would ask, so the commands run, and
 * the serverdata stops the download.
 */
qboolean
CL_DownloadKeepsLevel(void)
{
	return cls.download && !CL_DownloadSilent() &&
		(cls.state == ca_connected) && (precache_check || cl.precache_due);
}

/*
 * A serverdata was read, and the queue erased. A request that was in it is
 * taken back. One that was sent is still answered.
 */
void
CL_DownloadServerData(void)
{
	if (cls.downloadqueued)
	{
		Com_Printf("Stopped downloading %s: the files of this level go first.\n",
				cls.downloadname);
		CL_StopDownload();
		CL_DownloadAnswered();
	}
}

static void
CL_GiveUpDownload(void)
{
	Com_Printf("The server does not answer for a download. Going on without it.\n");
	CL_StopDownload();
}

/*
 * True when the request, which the server's text wants sent, has to wait.
 * The server writes the level's configstrings behind what it has queued,
 * and leaves out for good one that finds no room there. So they are not
 * asked for while a chunk can be in that queue.
 */
qboolean
CL_HoldRequest(const char *request)
{
	if (strncmp(request, "configstrings ", 14) || !cl.precache_due ||
		cl.strings_asked || cl.held_request[0])
	{
		return false;
	}

	if (cls.downloadout && !CL_DownloadSilent())
	{
		Q_strlcpy(cl.held_request, request, sizeof(cl.held_request));
		return true;
	}

	if (cls.downloadout)
	{
		CL_GiveUpDownload();
	}

	cl.strings_asked = true;
	return false;
}

/*
 * Called when the packets were read. A level does not wait for ever on a
 * server that does not answer. The answer may still come, so nothing more is
 * asked for until it does, or cannot any more (CL_StartPrecache).
 */
void
CL_CheckDownloadWait(void)
{
	if ((cl.precache_waits || cl.held_request[0]) &&
		(cls.state >= ca_connected) && CL_DownloadSilent())
	{
		CL_GiveUpDownload();
		CL_SendHeldRequest();
		CL_RequestNextDownload();
	}
}

/*
 * The one place that says which setting a file falls under, by its first
 * directory (FIX531): a server's "download" line and the files that a level
 * needs go by it. NULL is a name of no kind, which allow_download alone
 * decides. The letter case does not count, as on the volume, and a backslash
 * ends a directory as in CL_DownloadIntoSave.
 */
static cvar_t *
CL_DownloadSetting(const char *filename)
{
	const struct
	{
		const char *dir;
		cvar_t *setting;
	} kinds[] = {
		{"maps", allow_download_maps},
		{"env", allow_download_maps},
		{"textures", allow_download_maps},
		{"models", allow_download_models},
		{"sprites", allow_download_models},
		{"players", allow_download_players},
		{"sound", allow_download_sounds},
	};
	size_t i, len = strcspn(filename, "/\\");

	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
	{
		if ((strlen(kinds[i].dir) == len) &&
			!Q_strncasecmp(filename, kinds[i].dir, len))
		{
			return kinds[i].setting;
		}
	}

	return NULL;
}

/*
 * The setting that keeps the file from being asked for, NULL if none does.
 * What the player types does not ask this.
 */
static const cvar_t *
CL_DownloadOff(const char *filename)
{
	const cvar_t *setting = CL_DownloadSetting(filename);

	if (!allow_download->value)
	{
		return allow_download;
	}

	return (setting && !setting->value) ? setting : NULL;
}

/* back to the models, with no model kept for its skins */
static void
CL_RewindPrecache(void)
{
	precache_check = CS_MODELS;
	precache_model_skin = 0;
	cl.precache_waits = false;

	if (precache_model)
	{
		FS_FreeFile(precache_model);
		precache_model = 0;
	}
}

/* A precache starts at the models, with nothing left of the one before: no
   name it asked for, nor a model kept for its skins */
void
CL_StartPrecache(void)
{
	CL_RewindPrecache();

	/* The server reads what it is sent in order, and answers in that order.
	   A request that is out when the strings are asked for was given up, and
	   it was sent before them. The precache ends their exchange, so what has
	   no answer now never gets one. */
	if (cl.strings_asked)
	{
		cl.strings_asked = false;
		CL_DownloadAnswered();
	}

	while (precache_asked)
	{
		asked_t *next = precache_asked->next;

		Z_Free(precache_asked);
		precache_asked = next;
	}
}

/*
 * CL_CheckOrDownloadFile for the list of a level's models and the skins that
 * they name. A players/ name there goes by the setting for models, which the
 * caller asked: mods list models of their own there, a flag that a player
 * carries, and allow_download_players is off by default.
 */
static qboolean
CL_CheckOrDownloadModel(const char *filename)
{
	return CL_CheckOrDownload(filename,
			CL_DownloadSetting(filename) == allow_download_players);
}

void
CL_RequestNextDownload(void)
{
	unsigned int map_checksum; /* for detecting cheater maps */
	char fn[MAX_OSPATH];
	dmdl_t *pheader;
	int num_skins, ofs_skins;

	/* precache_check is 0 when no precache runs: before the first of a level
	   (CL_ClearState), and once "begin" was sent */
	if ((cls.state != ca_connected) || !precache_check)
	{
		/* it is over for a player who is in, or not connected any more */
		precache_check = 0;
		cl.precache_waits = false;
		return;
	}

	/* the stages went past the file they could not ask for */
	if (cl.precache_waits)
	{
		CL_RewindPrecache();
	}

	if (!allow_download->value && (precache_check < ENV_CNT))
	{
		precache_check = ENV_CNT;
	}

	if (precache_check == CS_MODELS)
	{
		precache_check = CS_MODELS + 2;

		if (allow_download_maps->value)
		{
			if (!CL_CheckOrDownloadFile(cl.configstrings[CS_MODELS + 1]))
			{
				return; /* started a download */
			}
		}
	}

	if ((precache_check >= CS_MODELS) &&
		(precache_check < CS_MODELS + MAX_MODELS))
	{
		if (allow_download_models->value)
		{
			while (precache_check < CS_MODELS + MAX_MODELS &&
				   cl.configstrings[precache_check][0])
			{
				if ((cl.configstrings[precache_check][0] == '*') ||
					(cl.configstrings[precache_check][0] == '#'))
				{
					precache_check++;
					continue;
				}

				if (precache_model_skin == 0)
				{
					if (!CL_CheckOrDownloadModel(cl.configstrings[precache_check]))
					{
						precache_model_skin = 1;
						return; /* started a download */
					}

					precache_model_skin = 1;
				}

				/* checking for skins in the model */
				if (!precache_model)
				{
					precache_model_len = FS_LoadFile(cl.configstrings[precache_check],
							(void **)&precache_model);

					if (!precache_model)
					{
						precache_model_skin = 0;
						precache_check++;
						continue; /* couldn't load it */
					}
				}

				pheader = (dmdl_t *)precache_model;
				num_skins = 0;
				ofs_skins = 0;

				/* the header, and then the skin names, must lie
				   inside the file; anything else has no skins */
				if ((precache_model_len >= (int)sizeof(dmdl_t)) &&
					(LittleLong(pheader->ident) == IDALIASHEADER) &&
					(LittleLong(pheader->version) == ALIAS_VERSION))
				{
					num_skins = LittleLong(pheader->num_skins);
					ofs_skins = LittleLong(pheader->ofs_skins);

					/* divided, so that nothing can overflow */
					if ((ofs_skins < 0) ||
						(num_skins > (precache_model_len - ofs_skins) / MAX_SKINNAME))
					{
						num_skins = 0;
					}
				}

				while (precache_model_skin - 1 < num_skins)
				{
					/* a copy: the download step normalises the name in place */
					memcpy(fn, precache_model + ofs_skins +
							(precache_model_skin - 1) * MAX_SKINNAME, MAX_SKINNAME);
					precache_model_skin++;

					if (memchr(fn, '\0', MAX_SKINNAME) && !CL_CheckOrDownloadModel(fn))
					{
						return; /* started a download */
					}
				}

				if (precache_model)
				{
					FS_FreeFile(precache_model);
					precache_model = 0;
				}

				precache_model_skin = 0;

				precache_check++;
			}
		}

		precache_check = CS_SOUNDS;
	}

	if ((precache_check >= CS_SOUNDS) &&
		(precache_check < CS_SOUNDS + MAX_SOUNDS))
	{
		if (allow_download_sounds->value)
		{
			if (precache_check == CS_SOUNDS)
			{
				precache_check++;
			}

			while (precache_check < CS_SOUNDS + MAX_SOUNDS &&
				   cl.configstrings[precache_check][0])
			{
				if (cl.configstrings[precache_check][0] == '*')
				{
					precache_check++;
					continue;
				}

				Com_sprintf(fn, sizeof(fn), "sound/%s",
						cl.configstrings[precache_check++]);

				if (!CL_CheckOrDownloadFile(fn))
				{
					return; /* started a download */
				}
			}
		}

		precache_check = CS_IMAGES;
	}

	if ((precache_check >= CS_IMAGES) &&
		(precache_check < CS_IMAGES + MAX_IMAGES))
	{
		if (precache_check == CS_IMAGES)
		{
			precache_check++;
		}

		while (precache_check < CS_IMAGES + MAX_IMAGES &&
			   cl.configstrings[precache_check][0])
		{
			Com_sprintf(fn, sizeof(fn), "pics/%s.pcx",
					cl.configstrings[precache_check++]);

			if (!CL_CheckOrDownloadFile(fn))
			{
				return; /* started a download */
			}
		}

		precache_check = CS_PLAYERSKINS;
	}

	/* skins are special, since a player has three
	   things to download:  model, weapon model and
	   skin so precache_check is now *3 */
	if ((precache_check >= CS_PLAYERSKINS) &&
		(precache_check < CS_PLAYERSKINS + MAX_CLIENTS * PLAYER_MULT))
	{
		if (allow_download_players->value)
		{
			while (precache_check < CS_PLAYERSKINS + MAX_CLIENTS * PLAYER_MULT)
			{
				int i, n;
				char model[MAX_QPATH], skin[MAX_QPATH], *p;

				i = (precache_check - CS_PLAYERSKINS) / PLAYER_MULT;
				n = (precache_check - CS_PLAYERSKINS) % PLAYER_MULT;

				if (!cl.configstrings[CS_PLAYERSKINS + i][0])
				{
					precache_check = CS_PLAYERSKINS + (i + 1) * PLAYER_MULT;
					continue;
				}

				if ((p = strchr(cl.configstrings[CS_PLAYERSKINS + i], '\\')) != NULL)
				{
					p++;
				}
				else
				{
					p = cl.configstrings[CS_PLAYERSKINS + i];
				}

				strcpy(model, p);

				p = strchr(model, '/');

				if (!p)
				{
					p = strchr(model, '\\');
				}

				if (p)
				{
					*p++ = 0;
					strcpy(skin, p);
				}

				else
				{
					*skin = 0;
				}

				switch (n)
				{
					case 0: /* model */
						Com_sprintf(fn, sizeof(fn), "players/%s/tris.md2", model);

						if (!CL_CheckOrDownloadFile(fn))
						{
							precache_check = CS_PLAYERSKINS + i * PLAYER_MULT + 1;
							return;
						}

						n++;
						/* fall through */

					case 1: /* weapon model */
						Com_sprintf(fn, sizeof(fn), "players/%s/weapon.md2", model);

						if (!CL_CheckOrDownloadFile(fn))
						{
							precache_check = CS_PLAYERSKINS + i * PLAYER_MULT + 2;
							return;
						}

						n++;
						/* fall through */

					case 2: /* weapon skin */
						Com_sprintf(fn, sizeof(fn), "players/%s/weapon.pcx", model);

						if (!CL_CheckOrDownloadFile(fn))
						{
							precache_check = CS_PLAYERSKINS + i * PLAYER_MULT + 3;
							return;
						}

						n++;
						/* fall through */

					case 3: /* skin */
						Com_sprintf(fn, sizeof(fn), "players/%s/%s.pcx", model, skin);

						if (!CL_CheckOrDownloadFile(fn))
						{
							precache_check = CS_PLAYERSKINS + i * PLAYER_MULT + 4;
							return;
						}

						n++;
						/* fall through */

					case 4: /* skin_i */
						Com_sprintf(fn, sizeof(fn), "players/%s/%s_i.pcx", model, skin);

						if (!CL_CheckOrDownloadFile(fn))
						{
							precache_check = CS_PLAYERSKINS + i * PLAYER_MULT + 5;
							return; /* started a download */
						}

						/* move on to next model */
						precache_check = CS_PLAYERSKINS + (i + 1) * PLAYER_MULT;
				}
			}
		}
	}


	/* precache phase completed; the last player slot ends at ENV_CNT, and
	   the stages below go on where the last call left them */
	if (precache_check <= ENV_CNT)
	{
		precache_check = ENV_CNT + 1;
	}

	CM_LoadMap(cl.configstrings[CS_MODELS + 1], true, &map_checksum);

	if (map_checksum != (int)strtol(cl.configstrings[CS_MAPCHECKSUM], (char **)NULL, 10))
	{
		Com_Error(ERR_DROP, "Local map version differs from server: %i != '%s'\n",
				map_checksum, cl.configstrings[CS_MAPCHECKSUM]);
		return;
	}

	if ((precache_check > ENV_CNT) && (precache_check < TEXTURE_CNT))
	{
		if (allow_download->value && allow_download_maps->value)
		{
			while (precache_check < TEXTURE_CNT)
			{
				int n = precache_check++ - ENV_CNT - 1;

				if (n & 1)
				{
					Com_sprintf(fn, sizeof(fn), "env/%s%s.pcx",
							cl.configstrings[CS_SKY], env_suf[n / 2]);
				}
				else
				{
					Com_sprintf(fn, sizeof(fn), "env/%s%s.tga",
							cl.configstrings[CS_SKY], env_suf[n / 2]);
				}

				if (!CL_CheckOrDownloadFile(fn))
				{
					return;
				}
			}
		}

		precache_check = TEXTURE_CNT;
	}

	if (precache_check == TEXTURE_CNT)
	{
		precache_check = TEXTURE_CNT + 1;
		precache_tex = 0;
	}

	/* confirm existance of textures, download any that don't exist */
	if (precache_check == TEXTURE_CNT + 1)
	{
		extern int numtexinfo;
		extern mapsurface_t map_surfaces[];

		if (allow_download->value && allow_download_maps->value)
		{
			while (precache_tex < numtexinfo)
			{
				char fn[MAX_OSPATH];

				sprintf(fn, "textures/%s.wal",
						map_surfaces[precache_tex++].rname);

				if (!CL_CheckOrDownloadFile(fn))
				{
					return; /* started a download */
				}
			}
		}

	}

	precache_check = 0;

	CL_RegisterSounds();
	CL_PrepRefresh();

	/* ensure ClientUserinfoChanged is called on reconnect
	   and player skin config string gets broadcasted */
	userinfo_modified = true;

	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, va("begin %i\n", precache_spawncount));
	cls.forcePacket = true;
}

/*
 * Builds the path a download is written to. Every name goes under
 * the write directory (FS_Gamedir()), so it is covered by the same
 * existence check (FS_FileExists) and found by the search path.
 *
 * The original id code wrote "players*" names to BASEDIRNAME/players
 * relative to the working directory, to share skins across mods.
 * That path is outside the write directory (and outside the
 * existence check) unless the working directory happens to be the
 * game directory, so it is not used any more.
 *
 * Fails closed: if the path does not fit in destlen, dest is set to
 * the empty string (a truncated path could name another file) and
 * the callers refuse the download.
 */
void
CL_DownloadFileName(char *dest, int destlen, char *fn)
{
	const char *gamedir = FS_Gamedir();

	if (destlen <= 0)
	{
		return;
	}

	if (strlen(gamedir) + 1 + strlen(fn) >= (size_t)destlen)
	{
		dest[0] = '\0';
		return;
	}

	Com_sprintf(dest, destlen, "%s/%s", gamedir, fn);
}

/*
 * Returns true if the name ends with the extension, ignoring case
 * and any trailing numeric version groups (".so.1", ".so.1.2").
 */
static qboolean
CL_DownloadHasExtension(const char *filename, const char *ext)
{
	size_t len = strlen(filename);
	size_t extlen = strlen(ext);

	/* drop trailing ".<digits>" groups */
	for (;;)
	{
		size_t i = len;

		while (i > 0 && filename[i - 1] >= '0' && filename[i - 1] <= '9')
		{
			i--;
		}

		if (i == len || i == 0 || filename[i - 1] != '.')
		{
			break;
		}

		len = i - 1;
	}

	return (len >= extlen) && (Q_strncasecmp(filename + len - extlen, ext, extlen) == 0);
}

/*
 * True if the name's first directory is save/, where the savegames are.
 * A volume that folds case opens it by any spelling that folds to it, one
 * with U+017F (LATIN SMALL LETTER LONG S) included, so a first directory
 * with a byte outside ASCII counts too: no stock directory has one.
 * CL_Download_f leaves a backslash in the name, so one ends it as well.
 */
static qboolean
CL_DownloadIntoSave(const char *filename)
{
	size_t i, len = strcspn(filename, "/\\");

	for (i = 0; i < len; i++)
	{
		if ((unsigned char)filename[i] >= 0x80)
		{
			return true;
		}
	}

	return (len == 4) && (Q_strncasecmp(filename, "save", 4) == 0);
}

/*
 * Returns true if a file is filtered and
 * should not be downloaded, false otherwise.
 */
static qboolean
CL_DownloadFilter(const char *filename)
{
	size_t i;
	static const char *extensions[] = {
		".dll",
		".dylib",
		".lib",
		".so",
		".a",
		/* a script that the engine runs by itself (config.cfg and
		   autoexec.cfg, at startup and when game changes), or that a
		   server's exec may name. A text with another ending runs as
		   the server's words, by the player's exec alone (FIX514) */
		".cfg",
		/* a container the filesystem mounts (fs_packtypes): its
		   autoexec.cfg or config.cfg would be run as commands */
		".pak",
		/* the temp name of a download is its name plus ".tmp": no
		   final name may collide with one */
		".tmp",
		NULL,
	};

	/* The start-server menu puts a map's name into a command, so no name
	   holds a ';', a quote or a line break, which could end or split it.
	   Other control characters and DEL are refused with them: no file name
	   needs one, and the console would print it (FIX435). Asked first, so
	   that no line below prints one, and this one ends before it. */
	i = strcspn(filename, "\x7f");
	i = Q_min(i, Cmd_NameSpan(filename));

	if (filename[i])
	{
		Com_Printf("Refusing to download a name with a ';', a quote or a control character after: %.*s\n",
				(int)i, filename);
		return true;
	}

	if ((*filename == '.') || (*filename == '/') || (*filename == '\\') ||
		strchr(filename, ':') || strstr(filename, ".."))
	{
		Com_Printf("Refusing to download a path containing '..' or ':' or starting with '.', '/' or '\\': %s\n", filename);
		return true;
	}

	/* A name with no '/' is a file at the top of a game directory, the
	   only place the filesystem mounts a container from (fs_packtypes)
	   and the startup configs live. A case-folding volume resolves more
	   than one spelling to such a file (KELVIN SIGN for the k in a
	   "pakN.pak"), which the extension rules below compare bytewise and
	   cannot see. A stock server never sends such a name. */
	if (!strchr(filename, '/'))
	{
		Com_Printf("Refusing to download a file at the top of a game directory: %s\n", filename);
		return true;
	}

	/* a file there would be offered as the player's savegame, and a load
	   sets cvars from it */
	if (CL_DownloadIntoSave(filename))
	{
		Com_Printf("Refusing to download into the savegame directory: %s\n", filename);
		return true;
	}

	for (i = 0; extensions[i]; i++)
	{
		if (CL_DownloadHasExtension(filename, extensions[i]))
		{
			Com_Printf("Refusing to download a path ending in '%s': %s\n", extensions[i], filename);
			return true;
		}
	}

	char *nodownload = strdup(cl_nodownload_list->string);
	char *nodownload_token = strtok(nodownload, " ");
	while (nodownload_token != NULL)
	{
		Com_Printf("Token: %s\n", nodownload_token);
		if (Q_strcasestr(filename, nodownload_token))
		{
			Com_Printf("Filename is filtered by cl_nodownload_list: %s\n", filename);
			free(nodownload);
			return true;
		}
		nodownload_token = strtok(NULL, " ");
	}
	free(nodownload);

	if (FS_FileExists(filename))
	{
		/* it exists, no need to download */
		return true;
	}

	return false;
}

/*
 * Takes the name as the one that is downloaded, with path the file it is
 * written to: a temporary one, and only renamed to the real name when done,
 * so if interrupted a runt file wont be left. It is the whole name plus
 * ".tmp", so no two names share one. False, with a message, when that does
 * not fit; the names in cls are then left as they were, and so they are while
 * an answer is out, which is for them.
 */
static qboolean
CL_SetDownloadName(const char *filename, char *path, int pathlen)
{
	char temp[MAX_OSPATH];

	path[0] = '\0';
	Q_strlcpy(temp, filename, sizeof(temp));

	if (Q_strlcat(temp, ".tmp", sizeof(temp)) < sizeof(temp))
	{
		CL_DownloadFileName(path, pathlen, temp);
	}

	if (!path[0])
	{
		Com_Printf("Refusing to download a name that is too long: %s\n", filename);
		return false;
	}

	if (!cls.downloadout)
	{
		Q_strlcpy(cls.downloadname, filename, sizeof(cls.downloadname));
		Q_strlcpy(cls.downloadtempname, temp, sizeof(cls.downloadtempname));
		Q_strlcpy(cls.downloaddir, FS_Gamedir(), sizeof(cls.downloaddir));
	}

	return true;
}

/*
 * Returns true if the file exists, if a setting keeps it from being
 * asked for, or if this precache has asked for it before, otherwise it
 * attempts to start a download from the server, or has the precache wait
 * until it can. With allowed, the caller has asked the setting.
 */
static qboolean
CL_CheckOrDownload(const char *filename, qboolean allowed)
{
	FILE *fp;
	char name[MAX_OSPATH];
	char *ptr;
	asked_t *asked;

	/* fix backslashes - this is mostly für UNIX comaptiblity */
	while ((ptr = (char *)strchr(filename, '\\')))
	{
		*ptr = '/';
	}

	if (!allowed && CL_DownloadOff(filename))
	{
		return true;
	}

	if (CL_DownloadFilter(filename))
	{
		return true;
	}

	for (asked = precache_asked; asked; asked = asked->next)
	{
		if (!strcmp(asked->name, filename))
		{
			return true;
		}
	}

	if (!CL_SetDownloadName(filename, name, sizeof(name)))
	{
		return true;
	}

	if (cls.downloadout)
	{
		cl.precache_waits = !CL_DownloadSilent();
		return !cl.precache_waits;
	}

	asked = Z_Malloc(sizeof(*asked) + strlen(filename) + 1);
	strcpy(asked->name, filename);
	asked->next = precache_asked;
	precache_asked = asked;

	/* check to see if we already have a tmp for this
	   file, if so, try to resume and open the file if
	   not opened yet */
	fp = Q_fopen(name, "r+b");

	if (fp)
	{
		/* it exists */
		int len;
		fseek(fp, 0, SEEK_END);
		len = ftell(fp);

		cls.download = fp;

		/* give the server an offset to start the download */
		Com_Printf("Resuming %s\n", cls.downloadname);
		CL_SendDownload(va("download %s %i", cls.downloadname, len));
	}
	else
	{
		Com_Printf("Downloading %s\n", cls.downloadname);
		CL_SendDownload(va("download %s", cls.downloadname));
	}

	cls.downloadnumber++;
	cls.forcePacket = true;

	return false;
}

qboolean
CL_CheckOrDownloadFile(const char *filename)
{
	return CL_CheckOrDownload(filename, false);
}

/*
 * Request a download from the server. A line of the player's asks whatever
 * the settings say. One that a server sent goes by them, and the refusal is
 * printed once for a connection. It does not hold the name, which no filter
 * has seen yet.
 */
void
CL_Download_f(void)
{
	const cvar_t *off;
	char filename[MAX_OSPATH];
	char name[MAX_OSPATH];

	if (Cmd_Argc() != 2)
	{
		Com_Printf("Usage: download <filename>\n");
		return;
	}

	if (Cmd_SendRefused(Cmd_Argv(0)))
	{
		return;
	}

	Com_sprintf(filename, sizeof(filename), "%s", Cmd_Argv(1));

	if (Cbuf_ExecutingServerText() && (off = CL_DownloadOff(filename)) != NULL)
	{
		if (!download_off_told)
		{
			download_off_told = true;
			Com_Printf("%s is off: the server asked for a file and was refused. Others are not named.\n",
					off->name);
		}

		return;
	}

	if (CL_DownloadFilter(filename))
	{
		return;
	}

	if (cl.precache_due)
	{
		Com_Printf("Refusing to download %s: the level is not there yet.\n",
				filename);
		return;
	}

	if (CL_DownloadSilent())
	{
		Com_Printf("Refusing to download %s: the server has not answered for "
				"the download before it. \"reconnect\" ends that one.\n",
				filename);
		return;
	}

	if (cls.downloadout)
	{
		Com_Printf("Refusing to download %s: the download before it has not ended.\n",
				filename);
		return;
	}

	/* last: a name is there only with its request */
	if (!CL_SetDownloadName(filename, name, sizeof(name)))
	{
		return;
	}

	Com_Printf("Downloading %s\n", cls.downloadname);
	CL_SendDownload(va("download %s", cls.downloadname));

	cls.downloadnumber++;
}

/*
 * A download message has been received from the server
 */
void
CL_ParseDownload(void)
{
	char name[MAX_OSPATH], final[MAX_OSPATH];
	int r, percent, size;

	/* read the data */
	size = MSG_ReadShort(&net_message);
	percent = MSG_ReadByte(&net_message);

	/* a header cut short reads as -1, and is no answer (FIX1) */
	if (net_message.readcount > net_message.cursize)
	{
		Com_Error(ERR_DROP, "%s: truncated download header", __func__);
		return;
	}

	CL_DownloadAnswered();

	if (size == -1)
	{
		Com_Printf("Server does not have this file.\n");
		CL_StopDownload();
		CL_RequestNextDownload();
		return;
	}

	/* the chunk must lie inside the received message */
	if ((size < 0) || (size > net_message.cursize - net_message.readcount))
	{
		Com_Printf("Bad download chunk size %i, only %i bytes in message.\n",
				size, net_message.cursize - net_message.readcount);
		Com_Error(ERR_DROP, "CL_ParseDownload: bad download chunk size");
		return;
	}

	/* It goes where it was asked for or nowhere: the look for a file that is
	   there already was made for that directory (FIX514) */
	if (cls.downloadname[0] && strcmp(cls.downloaddir, FS_Gamedir()))
	{
		Com_Printf("Stopped downloading %s: the game directory changed.\n",
				cls.downloadname);
		CL_StopDownload();
	}

	/* nothing is asked for, or no longer */
	if (!cls.downloadname[0])
	{
		net_message.readcount += size;
		CL_RequestNextDownload();
		return;
	}

	CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

	/* open the file if not opened yet */
	if (!cls.download)
	{
		size_t there = 0;
		qboolean made;
		FILE *fp;

		/* a directory that cannot be made fails the download, as an
		   open that cannot be done does; either leaves no directory
		   made for it */
		made = name[0] && FS_CreatePathTryNamed(name, &there);
		fp = made ? Q_fopen(name, "wb") : NULL;

		if (!fp)
		{
			net_message.readcount += size;

			if (made)
			{
				FS_RemoveCreatedPath(name, there);
				Com_Printf("Failed to open %s\n", cls.downloadtempname);
			}
			else if (name[0])
			{
				Com_Printf("Could not make the directory for %s, download refused.\n",
						cls.downloadtempname);
			}
			else
			{
				Com_Printf("Failed to open %s\n", cls.downloadtempname);
			}

			CL_StopDownload();
			CL_RequestNextDownload();
			return;
		}

		cls.download = fp;
	}

	fwrite(net_message.data + net_message.readcount, 1, size, cls.download);
	fflush(cls.download);
	net_message.readcount += size;

	/* Each part, so the half file too, and before it gets its own name (FIX514).
	   Behind the flush: on exFAT and FAT all empty files have the same number. */
	if (!FS_ServerFile(cls.download, SENT_MARK))
	{
		Com_Printf("Stopped downloading %s: the system does not tell its file from others.\n",
				cls.downloadname);
		CL_StopDownload();
		Sys_Remove(name);
		CL_RequestNextDownload();
	}
	else if ((percent != 100) && (cl.precache_waits || cl.precache_due))
	{
		/* what came stays, as after a disconnect */
		Com_Printf("Stopped downloading %s: the files of this level go first.\n",
				cls.downloadname);
		CL_StopDownload();
		CL_RequestNextDownload();
	}
	else if (percent != 100)
	{
		/* request next block */
		cls.downloadpercent = percent;

		CL_SendDownload("nextdl");
		cls.forcePacket = true;
	}
	else
	{
		FILE *fp;

		fclose(cls.download);
		cls.download = NULL;

		/* rename the temp file to its final name */
		CL_DownloadFileName(final, sizeof(final), cls.downloadname);

		if (!final[0])
		{
			Com_Printf("failed to rename: name too long.\n");
			Sys_Remove(name);
			fp = NULL;
			r = 1;
		}
		else
		{
			/* never replace an existing file */
			fp = Q_fopen(final, "rb");
			r = 0;
		}

		if (r)
		{
			/* nothing to do, reported above */
		}
		else if (fp)
		{
			fclose(fp);
			Com_Printf("%s already exists, not replacing it.\n", cls.downloadname);
			Sys_Remove(name);
		}
		else
		{
			r = Sys_Rename(name, final);

			if (r)
			{
				Com_Printf("failed to rename.\n");
				Sys_Remove(name);
			}
		}

		CL_StopDownload();

		/* get another file if needed */
		CL_RequestNextDownload();
	}
}

