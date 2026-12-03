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

/* Another quirk: Don't restart texture downloading from the beginning,
   instead continue after the last requested texture. This is used to
   skip over a texture missing on the server. */
static qboolean dont_restart_texture_stage;

void CL_DownloadFileName(char *dest, int destlen, char *fn);

/* Two "-1" answers in a row set it. */
static qboolean download_second_try;

/* The files whose download went wrong in this precache. One is not asked
   for again at DOWNLOAD_TRIES: at once when the end of its download failed
   or its file cannot be found again, after as many "-1" answers otherwise.
   Without the count a server that answers with a chunk between two "-1"
   answers has the texture stage start over without an end. */
#define DOWNLOAD_TRIES 8

typedef struct dlgiven_s
{
	struct dlgiven_s *next;
	int tries;
	char name[1];
} dlgiven_t;

static dlgiven_t *download_given_up;
static int download_num_given_up;

/* What cls.download was opened for, the file it was opened on, where that
   goes at the end, and how much of its path was there before: the names in
   cls, and the write directory, can be changed under a download. */
static char download_name[MAX_OSPATH];
static char download_path[MAX_OSPATH];
static char download_final[MAX_OSPATH];
static size_t download_there;

/* A download is in flight while cls.download is open or a request was sent
   whose download has not ended: an answer carries no name, so no other
   request is sent until then (CL_CheckOrDownloadFile and CL_Download_f
   check it; "nextdl" asks for more of the same one). A precache that could
   not ask waits for that end, and then starts over; a typed download is
   refused. */
static qboolean download_asked;
static qboolean download_waiting;
static int download_heard;

/* The bound below gave up on an answer that may still come: from then on
   the answers cannot be told apart, so until the connection is cleared
   nothing more is asked for and every answer is dropped unwritten. */
static qboolean download_unsynced;

/* The last request (FIX276): whether it was written on a live connection
   whose channel has not been set up again since (download_req_live), the
   channel's reliable_sequence when it was written (download_req_rel),
   whether the channel has moved it out of cls.netchan.message since
   (download_req_sent), and whether a serverdata found it sent and
   unanswered (download_owed). */
static qboolean download_req_live;
static int download_req_rel;
static qboolean download_req_sent;
static qboolean download_owed;

/* The answer kept in flight across a serverdata has been carried over one
   already (FIX285): a later serverdata keeps it but does not restart its
   bound. */
static qboolean download_carried;

/* a server that drops a download at a precache sends no end: after so long
   without an answer the precache goes on */
#define DOWNLOAD_WAIT_MS 10000

/* The skin names of precache_model, checked to lie inside the file. Set
   when it is loaded, they go with it. */
static int precache_num_skins;
static int precache_ofs_skins;

static const char *env_suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};

#define PLAYER_MULT 5

/* ENV_CNT is map load, ENV_CNT+1 is first env map */
#define ENV_CNT (CS_PLAYERSKINS + MAX_CLIENTS * PLAYER_MULT)
#define TEXTURE_CNT (ENV_CNT + 13)

/* every file a precache names, the skins in models aside: past it the
   rest of the precache asks for nothing */
#define DOWNLOAD_MAX_GIVEN_UP (TEXTURE_CNT + MAX_MAP_TEXINFO)

static dlgiven_t *
CL_FindGivenUp(const char *name)
{
	dlgiven_t *given;

	for (given = download_given_up; given; given = given->next)
	{
		if (!strcmp(given->name, name))
		{
			break;
		}
	}

	return given;
}

static qboolean
CL_DownloadGivenUp(const char *name)
{
	const dlgiven_t *given;

	if (download_num_given_up >= DOWNLOAD_MAX_GIVEN_UP)
	{
		return true;
	}

	given = CL_FindGivenUp(name);

	return given && (given->tries >= DOWNLOAD_TRIES);
}

static void
CL_GiveUpDownload(const char *name, int tries)
{
	dlgiven_t *given = CL_FindGivenUp(name);

	/* a server can answer without a request: each name once */
	if (!given)
	{
		size_t len = strlen(name);

		if (download_num_given_up >= DOWNLOAD_MAX_GIVEN_UP)
		{
			return;
		}

		if (++download_num_given_up == DOWNLOAD_MAX_GIVEN_UP)
		{
			Com_Printf("Too many failed downloads, asking for no more.\n");
		}

		given = Z_Malloc((int)(sizeof(*given) + len));
		memcpy(given->name, name, len + 1);
		given->next = download_given_up;
		download_given_up = given;
	}

	if (given->tries < DOWNLOAD_TRIES)
	{
		given->tries += tries;
	}
}

static void
CL_ForgetGivenUp(void)
{
	while (download_given_up)
	{
		dlgiven_t *next = download_given_up->next;

		Z_Free(download_given_up);
		download_given_up = next;
	}

	download_num_given_up = 0;
}

/*
 * cls.download was opened on path, for the name in cls.
 */
static void
CL_DownloadOpened(const char *path, size_t there)
{
	Q_strlcpy(download_name, cls.downloadname, sizeof(download_name));
	Q_strlcpy(download_path, path, sizeof(download_path));
	CL_DownloadFileName(download_final, sizeof(download_final), cls.downloadname);
	download_there = there;
}

static void
CL_FreePrecacheModel(void)
{
	if (precache_model)
	{
		FS_FreeFile(precache_model);
		precache_model = NULL;
	}

	precache_num_skins = 0;
	precache_ofs_skins = 0;
}

static qboolean
CL_DownloadInFlight(void)
{
	return cls.download || download_asked;
}

/* a request was written into cls.netchan.message */
static void
CL_DownloadAsked(void)
{
	download_asked = true;
	download_heard = cls.realtime;

	/* one written with no connection is erased unsent by the next
	   connection's Netchan_Setup */
	download_req_live = (cls.state >= ca_connected);
	download_req_rel = cls.netchan.reliable_sequence;
	download_req_sent = false;
	download_carried = false;
}

/*
 * A packet from the server was accepted by Netchan_Process, and is about to
 * be read. Netchan_Process and Netchan_Setup (see
 * CL_DownloadNetchanSetup) are the only places that clear
 * cls.netchan.reliable_length.
 * Netchan_Transmit moves cls.netchan.message out, the request with it, only
 * while reliable_length is 0, and flips reliable_sequence when it does. So
 * between two such packets the message is moved out at most once, and a
 * reliable_sequence that differs here from the one at the ask means the
 * request has been moved out: it was sent.
 */
void
CL_DownloadPacket(void)
{
	if (download_req_live &&
		(cls.netchan.reliable_sequence != download_req_rel))
	{
		download_req_sent = true;
	}
}

/*
 * client_connect set the channel up again (Netchan_Setup): a request
 * still in the old channel's message is erased unsent, and the new
 * channel's state says nothing about it.
 */
void
CL_DownloadNetchanSetup(void)
{
	download_req_live = false;
	download_req_sent = false;
}

/*
 * A svc_serverdata, before its CL_ClearState: a request asked and not
 * answered that the channel has sent can still be answered after the
 * serverdata (the server answers in order). One still in the message is
 * erased unsent by CL_ClearState, and owes nothing. CL_ParseServerMessage
 * has run CL_DownloadPacket for the packet that holds the serverdata.
 * download_req_sent is only ever set on a live request.
 */
void
CL_DownloadServerData(void)
{
	download_owed = download_asked && download_req_sent;
}

/*
 * The connection was cleared (CL_ClearState): no precache waits, and no
 * "-1" has come on it yet. Nothing asked on it is in flight, but for an
 * answer a serverdata owes (CL_DownloadServerData): that one stays in
 * flight, so nothing else is asked for and no name changes until it has
 * ended. Its bound counts from the first serverdata after the last answer
 * or ask: a repeated serverdata does not restart it (download_carried),
 * and an answer heard (CL_ParseDownload) or a new ask (CL_DownloadAsked)
 * ends the carry.
 */
void
CL_DownloadClear(void)
{
	download_asked = download_owed;
	download_owed = false;

	/* no precache is under way on this connection: a download ending
	   before CL_Precache_f does not go on at the last one's stage. Only
	   CL_ResetPrecacheCheck starts one. */
	precache_check = TEXTURE_CNT + 2;

	if (download_asked)
	{
		/* only the first serverdata starts the bound */
		if (!download_carried)
		{
			download_heard = cls.realtime;
		}

		download_carried = true;
	}
	else
	{
		download_carried = false;
	}

	download_waiting = false;
	download_unsynced = false;
	download_second_try = false;
}

#ifdef YQ2_UNIT_TESTS
/* what one test left is not the next one's */
void
CL_ForgetDownloads(void)
{
	download_owed = false;
	download_req_live = false;
	download_req_sent = false;
	CL_DownloadClear();
	download_heard = 0;
	CL_ForgetGivenUp();
	dont_restart_texture_stage = false;
	download_second_try = false;
	CL_FreePrecacheModel();
	precache_model_skin = 0;
}
#endif

/*
 * A new precache. A model the last one kept, for the skins it had not
 * asked for yet, is freed.
 */
void
CL_ResetPrecacheCheck(void)
{
	CL_FreePrecacheModel();
	precache_model_skin = 0;
	precache_check = CS_MODELS;
}

/*
 * The download in flight ended: a precache that waited for it starts over.
 * Its stages went past the file they could not ask for.
 */
static void
CL_DownloadEnded(void)
{
	download_asked = false;

	if (download_waiting)
	{
		download_waiting = false;
		CL_ResetPrecacheCheck();
	}
}

/*
 * Called each packet frame. A precache that waits, and has heard nothing of
 * the download in flight for DOWNLOAD_WAIT_MS, closes its file as it is (it
 * is resumed on the next connection) and goes on to "begin" without asking
 * for more: an answer to what was asked may still come, and it could not be
 * told from the answer to a new request.
 */
void
CL_CheckDownloadWait(void)
{
	if (!download_waiting || !CL_DownloadInFlight() ||
		(cls.realtime - download_heard < DOWNLOAD_WAIT_MS))
	{
		return;
	}

	Com_Printf("No answer for %s, no more downloads on this connection.\n",
			cls.downloadname);

	if (cls.download)
	{
		fclose(cls.download);
		cls.download = NULL;
	}

	download_unsynced = true;
	CL_DownloadEnded();
	CL_RequestNextDownload();
}

/*
 * Loads the file into precache_model and reads where its skin names are.
 * Returns false, and keeps no file, if it is not a model or if its names
 * are not all inside it.
 */
static qboolean
CL_LoadPrecacheModel(const char *name)
{
	dmdl_t header;
	int len, num_skins, ofs_skins;

	len = FS_LoadFile(name, (void **)&precache_model);

	if (!precache_model)
	{
		return false;
	}

	if (len < (int)sizeof(header))
	{
		CL_FreePrecacheModel();
		return false;
	}

	memcpy(&header, precache_model, sizeof(header));

	/* not an alias model, or not one of this version */
	if ((LittleLong(header.ident) != IDALIASHEADER) ||
		(LittleLong(header.version) != ALIAS_VERSION))
	{
		CL_FreePrecacheModel();
		return false;
	}

	num_skins = LittleLong(header.num_skins);
	ofs_skins = LittleLong(header.ofs_skins);

	/* no names are nowhere, whatever the offset; the division cannot
	   overflow, as the product could */
	if ((num_skins < 0) || ((num_skins > 0) &&
		((ofs_skins < 0) || (ofs_skins > len) ||
		 (num_skins > (len - ofs_skins) / MAX_SKINNAME))))
	{
		Com_Printf("%s: its skin names are outside of the file.\n", name);
		CL_FreePrecacheModel();
		return false;
	}

	precache_num_skins = num_skins;
	precache_ofs_skins = ofs_skins;

	return true;
}

void
CL_RequestNextDownload(void)
{
	unsigned int map_checksum; /* for detecting cheater maps */
	char fn[MAX_OSPATH];

	if (cls.state != ca_connected)
	{
		return;
	}

	/* "begin" was sent: only a new precache asks again */
	if (precache_check > TEXTURE_CNT + 1)
	{
		return;
	}

	if (!allow_download->value && (precache_check < ENV_CNT))
	{
		precache_check = ENV_CNT;
	}

	if (precache_check == CS_MODELS)
	{
		precache_check = CS_MODELS + 2;

		/* a new precache: what one that did not finish had skipped is
		   not skipped in this one */
		dont_restart_texture_stage = false;
		CL_ForgetGivenUp();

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
					/* the name can have changed under a kept model */
					CL_FreePrecacheModel();
					precache_model_skin = 0;
					precache_check++;
					continue;
				}

				if (precache_model_skin == 0)
				{
					if (!CL_CheckOrDownloadFile(cl.configstrings[precache_check]))
					{
						precache_model_skin = 1;
						return; /* started a download */
					}

					precache_model_skin = 1;
				}

				/* checking for skins in the model */
				if (!precache_model &&
					!CL_LoadPrecacheModel(cl.configstrings[precache_check]))
				{
					precache_model_skin = 0;
					precache_check++;
					continue; /* couldn't load it */
				}

				while (precache_model_skin - 1 < precache_num_skins)
				{
					/* a copy: the name is normalised in place */
					char skin[MAX_SKINNAME];

					memcpy(skin, precache_model + precache_ofs_skins +
							(precache_model_skin - 1) * MAX_SKINNAME,
							sizeof(skin));
					precache_model_skin++;

					/* a name must end inside its entry */
					if (!memchr(skin, '\0', sizeof(skin)))
					{
						continue;
					}

					if (!CL_CheckOrDownloadFile(skin))
					{
						return; /* started a download */
					}
				}

				CL_FreePrecacheModel();

				precache_model_skin = 0;

				precache_check++;
			}
		}

		CL_FreePrecacheModel();
		precache_model_skin = 0;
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


	/* precache phase completed */
	if (!dont_restart_texture_stage)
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

	/* This map is done, start over for next map. */
	precache_check = TEXTURE_CNT + 999;

	/* a wait was this precache's: the end of a download it waited for
	   does not start it over after "begin" */
	download_waiting = false;
	dont_restart_texture_stage = false;
	CL_ForgetGivenUp();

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
		/* a script the engine runs as commands (exec, and at startup
		   config.cfg and autoexec.cfg): a download is never run */
		".cfg",
		/* a container the filesystem mounts (fs_packtypes): its
		   autoexec.cfg or config.cfg would be run as commands */
		".pak",
		/* the temp name of a download is the name without its
		   extension plus ".tmp": no final name may collide with one */
		".tmp",
		NULL,
	};

	if ((*filename == '.') || (*filename == '/') || strchr(filename, ':') || strstr(filename, ".."))
	{
		Com_Printf("Refusing to download a path containing '..' or ':' or starting with '.' or '/': %s\n", filename);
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
 * Returns true if the file exists, otherwise it attempts
 * to start a download from the server.
 */
qboolean
CL_CheckOrDownloadFile(const char *filename)
{
	FILE *fp;
	char name[MAX_OSPATH];
	char final[MAX_OSPATH];
	char temp[MAX_OSPATH];
	char *ptr;

	/* fix backslashes - this is mostly für UNIX comaptiblity */
	while ((ptr = (char *)strchr(filename, '\\')))
	{
		*ptr = '/';
	}

	if (CL_DownloadFilter(filename))
	{
		return true;
	}

	Q_strlcpy(final, filename, sizeof(final));

	if (CL_DownloadGivenUp(final))
	{
		return true;
	}

	/* download to a temp name, and only rename
	   to the real name when done, so if interrupted
	   a runt file wont be left */
	COM_StripExtension(final, temp);
	Q_strlcat(temp, ".tmp", sizeof(temp));

	/* check to see if we already have a tmp for this
	   file, if so, try to resume and open the file if
	   not opened yet */
	CL_DownloadFileName(name, sizeof(name), temp);

	if (!name[0])
	{
		Com_Printf("Refusing to download a name that is too long: %s\n", filename);
		return true;
	}

	/* after the bound nothing more is asked for on this connection */
	if (download_unsynced)
	{
		return true;
	}

	/* the answers to a second request could not be told from those to
	   the first: this one waits, and the precache starts over after */
	if (CL_DownloadInFlight())
	{
		download_waiting = true;
		return false;
	}

	/* both or none: a name that is not asked for leaves those of the
	   download that is */
	Q_strlcpy(cls.downloadname, final, sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, temp, sizeof(cls.downloadtempname));

	fp = Q_fopen(name, "r+b");

	if (fp)
	{
		/* it exists */
		int len;
		fseek(fp, 0, SEEK_END);
		len = ftell(fp);

		cls.download = fp;
		CL_DownloadOpened(name, strlen(name));

		/* give the server an offset to start the download */
		Com_Printf("Resuming %s\n", cls.downloadname);
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, va("download %s %i", cls.downloadname, len));
	}
	else
	{
		Com_Printf("Downloading %s\n", cls.downloadname);
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, va("download %s", cls.downloadname));
	}

	CL_DownloadAsked();
	cls.downloadnumber++;
	cls.forcePacket = true;

	return false;
}

/*
 * Request a download from the server
 */
void
CL_Download_f(void)
{
	char filename[MAX_OSPATH];
	char name[MAX_OSPATH];
	char temp[MAX_OSPATH];

	if (Cmd_Argc() != 2)
	{
		Com_Printf("Usage: download <filename>\n");
		return;
	}

	Com_sprintf(filename, sizeof(filename), "%s", Cmd_Argv(1));

	if (CL_DownloadFilter(filename))
	{
		return;
	}

	Com_Printf("Downloading %s\n", filename);

	/* download to a temp name, and only rename
	   to the real name when done, so if interrupted
	   a runt file wont be left */
	COM_StripExtension(filename, temp);
	Q_strlcat(temp, ".tmp", sizeof(temp));

	CL_DownloadFileName(name, sizeof(name), temp);

	if (!name[0])
	{
		Com_Printf("Refusing to download a name that is too long: %s\n", filename);
		return;
	}

	/* its answers could not be told from a late one to what was asked */
	if (download_unsynced)
	{
		Com_Printf("Refusing to download %s: the server stopped answering a download.\n",
				filename);
		return;
	}

	/* an answer carries no name: a second request in flight would give
	   one download's data to the other (the same name too: its data would
	   go in twice). The precache waits; the player is told to */
	if (CL_DownloadInFlight())
	{
		Com_Printf("Refusing to download %s: %s is still downloading.\n",
				filename, cls.downloadname);
		return;
	}

	Q_strlcpy(cls.downloadname, filename, sizeof(cls.downloadname));
	Q_strlcpy(cls.downloadtempname, temp, sizeof(cls.downloadtempname));

	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, va("download %s", cls.downloadname));

	CL_DownloadAsked();
	cls.downloadnumber++;
}

/*
 * A download message has been received from the server
 */
void
CL_ParseDownload(void)
{
	char name[MAX_OSPATH];
	int r, percent, size;
	size_t there = 0;
	qboolean made;

	/* read the data */
	size = MSG_ReadShort(&net_message);
	percent = MSG_ReadByte(&net_message);
	download_heard = cls.realtime;

	/* an answer heard ends the carry: the next serverdata restarts the bound */
	download_carried = false;

	if (size == -1)
	{
		const char *missing = cls.downloadname;

		Com_Printf("Server does not have this file.\n");

		if (cls.download)
		{
			missing = download_name;

			/* if here, we tried to resume a
			 * file but the server said no */
			fclose(cls.download);
			cls.download = NULL;
		}

		if (download_second_try)
		{
			/* only the sky and texture stages start over, see below. A
			   stage has moved on when it asks: one more step would skip
			   the next file, or the rest of the textures */
			if (precache_check > ENV_CNT)
			{
				dont_restart_texture_stage = true;
			}

			download_second_try = false;
		}
		else
		{
			download_second_try = true;
		}

		/* not asked for a second time, a map names a texture often;
		   where the stage starts over, not without an end */
		if (dont_restart_texture_stage)
		{
			CL_GiveUpDownload(missing, DOWNLOAD_TRIES);
		}
		else if (precache_check > ENV_CNT)
		{
			CL_GiveUpDownload(missing, 1);
		}

		CL_DownloadEnded();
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

	/* after the bound: whose chunk it is cannot be told, so it goes into
	   no file and asks for no more (a late -1, above, asks for nothing
	   either: "begin" was sent) */
	if (download_unsynced)
	{
		net_message.readcount += size;
		return;
	}

	download_second_try = false;

	/* open the file if not opened yet */
	if (!cls.download)
	{
		CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

		made = name[0] && FS_CreateDownloadPath(name, strlen(FS_Gamedir()), &there);
		cls.download = made ? Q_fopen(name, "wb") : NULL;

		if (!cls.download)
		{
			net_message.readcount += size;

			if (name[0] && !made)
			{
				Com_Printf("Refusing to download %s: its directory could not be made.\n",
						cls.downloadname);
			}
			else
			{
				Com_Printf("Failed to open %s\n", cls.downloadtempname);
			}

			if (made)
			{
				FS_RemoveCreatedPath(name, there);
			}

			/* the sky and texture stages start over at every request and
			   would ask for this file again, without an end; the stages
			   before them have not got that far */
			if (precache_check > ENV_CNT)
			{
				dont_restart_texture_stage = true;
			}

			CL_GiveUpDownload(cls.downloadname, DOWNLOAD_TRIES);

			CL_DownloadEnded();
			CL_RequestNextDownload();
			return;
		}

		CL_DownloadOpened(name, there);
	}

	fwrite(net_message.data + net_message.readcount, 1, size, cls.download);
	net_message.readcount += size;

	if (percent != 100)
	{
		/* request next block */
		cls.downloadpercent = percent;

		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		SZ_Print(&cls.netchan.message, "nextdl");
		cls.forcePacket = true;
	}
	else
	{
		FILE *fp;

		fclose(cls.download);

		/* rename the temp file to its final name */
		r = 1;

		if (!download_final[0])
		{
			Com_Printf("failed to rename: name too long.\n");
		}
		else if ((fp = Q_fopen(download_final, "rb")) != NULL)
		{
			/* never replace an existing file */
			fclose(fp);
			Com_Printf("%s already exists, not replacing it.\n", download_name);
			Sys_Remove(download_path);
			r = 0;
		}
		else
		{
			/* another name was asked for meanwhile: what came since may
			   be that file. Only the temporary name's directories were
			   made: where the final one needs others that are not there,
			   the rename fails */
			if (!strcmp(cls.downloadname, download_name))
			{
				r = Sys_Rename(download_path, download_final);
			}

			if (r)
			{
				Com_Printf("failed to rename.\n");
			}
		}

		/* nothing of it stays */
		if (r)
		{
			Sys_Remove(download_path);
			FS_RemoveCreatedPath(download_path, download_there);
		}

		/* what the engine does not find is not asked for again: the rename
		   failed, or the name is of MAX_QPATH */
		if (!FS_FileExists(download_name))
		{
			CL_GiveUpDownload(download_name, DOWNLOAD_TRIES);
		}

		cls.download = NULL;
		cls.downloadpercent = 0;

		/* get another file if needed */
		CL_DownloadEnded();
		CL_RequestNextDownload();
	}
}

