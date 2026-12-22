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

/* the length of precache_model */
static int precache_model_len;

static const char *env_suf[6] = {"rt", "bk", "lf", "ft", "up", "dn"};

#define PLAYER_MULT 5

/* ENV_CNT is map load, ENV_CNT+1 is first env map */
#define ENV_CNT (CS_PLAYERSKINS + MAX_CLIENTS * PLAYER_MULT)
#define TEXTURE_CNT (ENV_CNT + 13)

/* A precache starts at the models, and no skip left by the map before
   carries into its sky and texture stages, nor a model kept for its skins */
void
CL_StartPrecache(void)
{
	precache_check = CS_MODELS;
	dont_restart_texture_stage = false;

	if (precache_model)
	{
		FS_FreeFile(precache_model);
		precache_model = 0;
	}
}

void
CL_RequestNextDownload(void)
{
	unsigned int map_checksum; /* for detecting cheater maps */
	char fn[MAX_OSPATH];
	dmdl_t *pheader;
	int num_skins, ofs_skins;

	if (cls.state != ca_connected)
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
					if (!CL_CheckOrDownloadFile(cl.configstrings[precache_check]))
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

					if (memchr(fn, '\0', MAX_SKINNAME) && !CL_CheckOrDownloadFile(fn))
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

		precache_check = TEXTURE_CNT + 999;
	}

	/* This map is done, start over for next map. */
	dont_restart_texture_stage = false;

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
 * Returns true if the file exists, otherwise it attempts
 * to start a download from the server.
 */
qboolean
CL_CheckOrDownloadFile(const char *filename)
{
	FILE *fp;
	char name[MAX_OSPATH];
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

	Q_strlcpy(cls.downloadname, filename, sizeof(cls.downloadname));

	/* download to a temp name, and only rename
	   to the real name when done, so if interrupted
	   a runt file wont be left */
	COM_StripExtension(cls.downloadname, cls.downloadtempname);
	Q_strlcat(cls.downloadtempname, ".tmp", sizeof(cls.downloadtempname));

	/* check to see if we already have a tmp for this
	   file, if so, try to resume and open the file if
	   not opened yet */
	CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

	if (!name[0])
	{
		Com_Printf("Refusing to download a name that is too long: %s\n", filename);
		return true;
	}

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
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, va("download %s %i", cls.downloadname, len));
	}
	else
	{
		Com_Printf("Downloading %s\n", cls.downloadname);
		MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
		MSG_WriteString(&cls.netchan.message, va("download %s", cls.downloadname));
	}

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

	if (CL_DownloadFilter(filename))
	{
		return;
	}

	Q_strlcpy(cls.downloadname, filename, sizeof(cls.downloadname));
	Com_Printf("Downloading %s\n", cls.downloadname);

	/* download to a temp name, and only rename
	   to the real name when done, so if interrupted
	   a runt file wont be left */
	COM_StripExtension(cls.downloadname, cls.downloadtempname);
	Q_strlcat(cls.downloadtempname, ".tmp", sizeof(cls.downloadtempname));

	CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

	if (!name[0])
	{
		Com_Printf("Refusing to download a name that is too long: %s\n", filename);
		return;
	}

	MSG_WriteByte(&cls.netchan.message, clc_stringcmd);
	MSG_WriteString(&cls.netchan.message, va("download %s", cls.downloadname));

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
	static qboolean second_try;

	/* read the data */
	size = MSG_ReadShort(&net_message);
	percent = MSG_ReadByte(&net_message);

	if (size == -1)
	{
		Com_Printf("Server does not have this file.\n");

		if (cls.download)
		{
			/* if here, we tried to resume a
			 * file but the server said no */
			fclose(cls.download);
			cls.download = NULL;
		}

		if (second_try)
		{
			precache_check++;
			dont_restart_texture_stage = true;
			second_try = false;
		}
		else
		{
			second_try = true;
		}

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

	second_try = false;

	/* open the file if not opened yet */
	if (!cls.download)
	{
		size_t there = 0;
		qboolean made;

		CL_DownloadFileName(name, sizeof(name), cls.downloadtempname);

		/* a directory that cannot be made fails the download, as an
		   open that cannot be done does; either leaves no directory
		   made for it */
		made = name[0] && FS_CreatePathTryKept(name, &there);
		cls.download = made ? Q_fopen(name, "wb") : NULL;

		if (!cls.download)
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

			/* the sky and texture stages already went past this file:
			   go on from there, or they would ask for it again; a
			   download outside those stages leaves them alone */
			if ((cls.state == ca_connected) && (precache_check > ENV_CNT) &&
				(precache_check <= TEXTURE_CNT + 1))
			{
				dont_restart_texture_stage = true;
			}

			CL_RequestNextDownload();
			return;
		}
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
		char oldn[MAX_OSPATH];
		char newn[MAX_OSPATH];
		FILE *fp;

		fclose(cls.download);

		/* rename the temp file to its final name */
		CL_DownloadFileName(oldn, sizeof(oldn), cls.downloadtempname);
		CL_DownloadFileName(newn, sizeof(newn), cls.downloadname);

		if (!oldn[0] || !newn[0])
		{
			Com_Printf("failed to rename: name too long.\n");

			/* the temp name may have fitted when the final one did not */
			if (oldn[0])
			{
				Sys_Remove(oldn);
			}

			fp = NULL;
			r = 1;
		}
		else
		{
			/* never replace an existing file */
			fp = Q_fopen(newn, "rb");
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
			Sys_Remove(oldn);
		}
		else
		{
			r = Sys_Rename(oldn, newn);

			if (r)
			{
				Com_Printf("failed to rename.\n");
			}
		}

		cls.download = NULL;
		cls.downloadpercent = 0;

		/* get another file if needed */
		CL_RequestNextDownload();
	}
}

