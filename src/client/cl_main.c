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
 * This is the clients main loop as well as some miscelangelous utility
 * and support functions
 *
 * =======================================================================
 */

#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include "header/client.h"
#include "header/upscale.h"
#include "header/md5import.h"
#include "input/header/input.h"
#include "menu/header/optsearch.h"

void CL_ForwardToServer_f(void);
void CL_Changing_f(void);
void CL_Reconnect_f(void);
void CL_Connect_f(void);
void CL_Rcon_f(void);
void CL_Packet_f(void);
void CL_CheckForResend(void);

cvar_t *rcon_client_password;
cvar_t *rcon_address;

cvar_t *cl_noskins;
cvar_t *cl_footsteps;
cvar_t *cl_timeout;
cvar_t *cl_predict;
cvar_t *cl_showfps;
cvar_t *cl_showspeed;
cvar_t *cl_gun;
cvar_t *cl_add_particles;
cvar_t *cl_add_lights;
cvar_t *cl_add_entities;
cvar_t *cl_add_blend;
cvar_t *cl_kickangles;
cvar_t *cl_laseralpha;
cvar_t *cl_nodownload_list;

cvar_t *cl_shownet;
cvar_t *cl_showmiss;
cvar_t *cl_showclamp;

cvar_t *cl_paused;
cvar_t *cl_loadpaused;
cvar_t *cl_audiopaused;
cvar_t *cl_unpaused_scvis;

cvar_t *cl_lightlevel;
cvar_t *cl_r1q2_lightstyle;
cvar_t *cl_limitsparksounds;

/* userinfo */
cvar_t *name;
cvar_t *skin;
cvar_t *rate;
cvar_t *fov;
cvar_t *horplus;
cvar_t *windowed_mouse;
cvar_t *hand;
cvar_t *gender;
cvar_t *gender_auto;


cvar_t *cl_vwep;

client_static_t cls;
client_state_t cl;

/* initialize the entities array to at least this many entities */
#define ALLOC_ENTITIES_MIN 32

centity_t *cl_entities;
int cl_numentities;

entity_state_t cl_parse_entities[MAX_PARSE_ENTITIES];

/*Evil hack against too many power screen and power
  shield impact sounds. For example if the player
  fires his shotgun onto a Brain. */
int num_power_sounds;

/* Used to communicate if we entered paused mode
   during server connect or if we were already in
   it. */
qboolean paused_at_load;

extern cvar_t *allow_download;
extern cvar_t *allow_download_players;
extern cvar_t *allow_download_models;
extern cvar_t *allow_download_sounds;
extern cvar_t *allow_download_maps;

void
CL_ClearEntities(void)
{
	if (cl_entities)
	{
		Z_Free(cl_entities);
		cl_entities = NULL;
	}

	cl_numentities = 0;
}

centity_t *
CL_AllocEntity(int entnum)
{
	int nextpow2;

	if ((entnum < 0) || (entnum > MAX_CL_ENTNUM))
	{
		return NULL;
	}

	if (entnum >= cl_numentities)
	{
		nextpow2 = (cl_numentities || (entnum >= ALLOC_ENTITIES_MIN)) ?
			(int)NextPow2gt(entnum) : ALLOC_ENTITIES_MIN;

		cl_entities = Z_Realloc(cl_entities, nextpow2 * sizeof(centity_t));
		cl_numentities = nextpow2;
	}

	return &cl_entities[entnum];
}

/*
 * Returns max clients in the current session
 * Returns 1 if the value is bad (<= 0) or the configstring is blank
 */
int
CL_MaxClients(void)
{
	int i = 0;

	sscanf(cl.configstrings[CS_MAXCLIENTS], " %i ", &i);

	if (i > MAX_CLIENTS)
	{
		return MAX_CLIENTS;
	}

	return i <= 0 ? 1 : i;
}

/*
 * Dumps the current net message, prefixed by the length
 */
void
CL_WriteDemoMessage(void)
{
	int len, swlen;

	/* the first eight bytes are just packet sequencing stuff */
	len = net_message.cursize - 8;
	swlen = LittleLong(len);
	fwrite(&swlen, 4, 1, cls.demofile);
	fwrite(net_message.data + 8, len, 1, cls.demofile);
}

/*
 * stop recording a demo
 */
void
CL_Stop_f(void)
{
	int len;

	if (!cls.demorecording)
	{
		Com_Printf("Not recording a demo.\n");
		return;
	}

	len = -1;

	fwrite(&len, 4, 1, cls.demofile);
	fclose(cls.demofile);
	cls.demofile = NULL;
	cls.demorecording = false;
	Com_Printf("Stopped demo.\n");
}

/*
 * record <demoname>
 * Begins recording a demo from the current position
 */
static void
CL_Record_f(void)
{
	char name[MAX_OSPATH];
	byte buf_data[MAX_MSGLEN];
	sizebuf_t buf;
	int i;
	int len;
	entity_state_t *ent;

	if (Cmd_Argc() != 2)
	{
		Com_Printf("record <demoname>\n");
		return;
	}

	if (cls.demorecording)
	{
		Com_Printf("Already recording.\n");
		return;
	}

	if (cls.state != ca_active)
	{
		Com_Printf("You must be in a level to record.\n");
		return;
	}

	if (!FS_SafeRelativeName(Cmd_Argv(1)))
	{
		Com_Printf("record: refusing the demo name, it must not contain '..', ':' or '\\', or start with '/' or '.'.\n");
		return;
	}

	Com_sprintf(name, sizeof(name), "%s/demos/%s.dm2", FS_Gamedir(), Cmd_Argv(1));

	if (!FS_CreatePathTryNamed(name, NULL))
	{
		Com_Printf("ERROR: couldn't make the directory.\n");
		return;
	}

	cls.demofile = Q_fopen(name, Cmd_WriteMode("wb"));

	if (!cls.demofile)
	{
		Cmd_WriteFailed();
		return;
	}

	Com_Printf("recording to %s.\n", name);

	cls.demorecording = true;

	/* don't start saving messages until a non-delta compressed message is received */
	cls.demowaiting = true;

	/* write out messages to hold the startup information */
	SZ_Init(&buf, buf_data, sizeof(buf_data));

	/* send the serverdata */
	MSG_WriteByte(&buf, svc_serverdata);
	MSG_WriteLong(&buf, PROTOCOL_VERSION);
	MSG_WriteLong(&buf, 0x10000 + cl.servercount);
	MSG_WriteByte(&buf, 1);  /* demos are always attract loops */
	MSG_WriteString(&buf, cl.gamedir);
	MSG_WriteShort(&buf, cl.playernum);

	MSG_WriteString(&buf, cl.configstrings[CS_NAME]);

	/* configstrings */
	for (i = 0; i < MAX_CONFIGSTRINGS; i++)
	{
		if (cl.configstrings[i][0])
		{
			if (buf.cursize + strlen(cl.configstrings[i]) + 32 > buf.maxsize)
			{
				len = LittleLong(buf.cursize);
				fwrite(&len, 4, 1, cls.demofile);
				fwrite(buf.data, buf.cursize, 1, cls.demofile);
				buf.cursize = 0;
			}

			MSG_WriteByte(&buf, svc_configstring);
			MSG_WriteConfigString(&buf, i, cl.configstrings[i]);
		}
	}

	/* baselines */
	for (i = 0; i < cl_numentities; i++)
	{
		ent = &cl_entities[i].baseline;

		if (!ent->modelindex)
		{
			continue;
		}

		if (buf.cursize + 64 > buf.maxsize)
		{
			len = LittleLong(buf.cursize);
			fwrite(&len, 4, 1, cls.demofile);
			fwrite(buf.data, buf.cursize, 1, cls.demofile);
			buf.cursize = 0;
		}

		MSG_WriteByte(&buf, svc_spawnbaseline);

		MSG_WriteDeltaEntity(NULL, &cl_entities[i].baseline,
				&buf, true, true);
	}

	MSG_WriteByte(&buf, svc_stufftext);

	MSG_WriteString(&buf, "precache\n");

	/* write it to the demo file */
	len = LittleLong(buf.cursize);
	fwrite(&len, 4, 1, cls.demofile);
	fwrite(buf.data, buf.cursize, 1, cls.demofile);
}

static void
CL_Setenv_f(void)
{
	int argc = Cmd_Argc();

	if (argc > 2)
	{
		char value[1000];
		int i;

		value[0] = '\0';

		for (i = 2; i < argc; i++)
		{
			Q_strlcat(value, Cmd_Argv(i), sizeof(value));
			Q_strlcat(value, " ", sizeof(value));
		}

		/* setenv copies; putenv would keep a pointer to the stack */
		if (setenv(Cmd_Argv(1), value, 1))
		{
			Com_Printf("%s: putenv is failed: %s\n",
				__func__, strerror(errno));
		}
	}

	else if (argc == 2)
	{
		char *env = getenv(Cmd_Argv(1));

		if (env)
		{
			Com_Printf("%s=%s\n", Cmd_Argv(1), env);
		}

		else
		{
			Com_Printf("%s undefined\n", Cmd_Argv(1));
		}
	}
}

static void
CL_Pause_f(void)
{
	/* never pause in multiplayer */
	if ((Cvar_VariableValue("maxclients") > 1) || !Com_ServerState())
	{
		Cvar_SetValue("paused", 0);
		return;
	}

	Cvar_SetValue("paused", !cl_paused->value);

	if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
	    OGG_Status() == PAUSE && cl_paused->value == 0)			/* play music */
	{
	    Cbuf_AddText("ogg toggle\n");
	}
	else if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
	    OGG_Status() == PLAY && cl_paused->value == 1)			/* pause music */
	{
	    Cbuf_AddText("ogg toggle\n");
	}
}

void
CL_Quit_f(void)
{
	CL_Disconnect();
	Com_Quit();
}

int precache_check;

void
CL_ClearState(void)
{
	S_StopAllSounds();
	CL_ClearEffects();
	CL_ClearTEnts();

	/* wipe the entire cl structure */
	memset(&cl, 0, sizeof(cl));
	CL_ClearEntities();

	/* no precache runs until the new level's */
	precache_check = 0;

	SZ_Clear(&cls.netchan.message);
}

/*
 * Handle a reply from a ping
 */
void
CL_ParseStatusMessage(void)
{
	char *s;

	s = MSG_ReadString(&net_message);

	Com_Printf("%s\n", s);
	M_AddToServerList(net_from, s);
}

/*
 * Load or download any custom player skins and models
 */
static void
CL_Skins_f(void)
{
	int i;

	for (i = 0; i < MAX_CLIENTS; i++)
	{
		if (!cl.configstrings[CS_PLAYERSKINS + i][0])
		{
			continue;
		}

		Com_Printf("client %i: %s\n", i, cl.configstrings[CS_PLAYERSKINS + i]);

		SCR_UpdateScreen();

		IN_Update();  /* pump message loop */

		CL_ParseClientinfo(i);
	}
}

/* This fixes some problems with wrong tagged models and skins */
void
CL_FixUpGender(void)
{
	char *p;
	char sk[80];

	if (gender_auto->value)
	{
		/* a server's skin gives no gender of the player's, nor does a
		   gender_auto that a server turned on (FIX482) */
		const char *from = Cvar_StricterOf("gender_auto", "skin");

		if (gender->modified)
		{
			/* was set directly, don't override the user */
			gender->modified = false;
			return;
		}

		Q_strlcpy(sk, skin->string, sizeof(sk));

		if ((p = strchr(sk, '/')) != NULL)
		{
			*p = 0;
		}

		if ((Q_stricmp(sk, "male") == 0) || (Q_stricmp(sk, "cyborg") == 0))
		{
			Cvar_SetFrom("gender", "male", from);
		}
		else if ((Q_stricmp(sk, "female") == 0) || (Q_stricmp(sk, "crackhor") == 0))
		{
			Cvar_SetFrom("gender", "female", from);
		}
		else
		{
			Cvar_SetFrom("gender", "none", from);
		}

		gender->modified = false;
	}
}

static void
CL_Userinfo_f(void)
{
	Com_Printf("User info settings:\n");
	Info_Print(Cvar_Userinfo());
}

/*
 * Restart the sound subsystem so it can pick up
 * new parameters and flush all sounds
 */
void
CL_Snd_Restart_f(void)
{
	OGG_SaveState();

	S_Shutdown();
	S_Init();

	CL_RegisterSounds();

	OGG_InitTrackList();
	OGG_RecoverState();
}

int precache_spawncount;
int precache_tex;
int precache_model_skin;
byte *precache_model;

/*
 * The server will send this command right
 * before allowing the client into the server
 */
static void
CL_Precache_f(void)
{
	cl.precache_due = false;

	/* Yet another hack to let old demos work */
	if (Cmd_Argc() < 2)
	{
		unsigned map_checksum;    /* for detecting cheater maps */

		/* the exchange is over here too: what is asked for from now on
		   was not sent before the strings (CL_StartPrecache) */
		cl.strings_asked = false;

		CM_LoadMap(cl.configstrings[CS_MODELS + 1], true, &map_checksum);
		CL_RegisterSounds();
		CL_PrepRefresh();
		return;
	}

	CL_StartPrecache();

	precache_spawncount = (int)strtol(Cmd_Argv(1), (char **)NULL, 10);
	precache_model = 0;
	precache_model_skin = 0;

	CL_RequestNextDownload();
}

static void
CL_CurrentMap_f(void)
{
	Com_Printf("%s\n", cl.configstrings[CS_MODELS + 1]);
}

static void
CL_InitLocal(void)
{
	cls.state = ca_disconnected;
	cls.realtime = Sys_Milliseconds();

	CL_InitInput();

	/* register our variables */
	cin_force43 = Cvar_Get("cin_force43", "1", CVAR_ARCHIVE);

	cl_add_blend = Cvar_Get("cl_blend", "1", 0);
	cl_add_lights = Cvar_Get("cl_lights", "1", 0);
	cl_add_particles = Cvar_Get("cl_particles", "1", 0);
	cl_add_entities = Cvar_Get("cl_entities", "1", 0);
	cl_kickangles = Cvar_Get("cl_kickangles", "1", 0);
	cl_gun = Cvar_Get("cl_gun", "2", CVAR_ARCHIVE);
	cl_footsteps = Cvar_Get("cl_footsteps", "1", 0);
	cl_noskins = Cvar_Get("cl_noskins", "0", 0);
	cl_predict = Cvar_Get("cl_predict", "1", 0);
	cl_showfps = Cvar_Get("cl_showfps", "0", CVAR_ARCHIVE);
	/* TASK334: Apple's Metal performance HUD, which ref_metal reads; kept under any renderer */
	Cvar_Get("metal_hud", "0", CVAR_ARCHIVE);
	cl_showspeed = Cvar_Get("cl_showspeed", "0", CVAR_ARCHIVE);
	cl_laseralpha = Cvar_Get("cl_laseralpha", "0.3", 0);
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", CVAR_ARCHIVE);

	cl_upspeed = Cvar_Get("cl_upspeed", "200", 0);
	cl_forwardspeed = Cvar_Get("cl_forwardspeed", "200", 0);
	cl_sidespeed = Cvar_Get("cl_sidespeed", "200", 0);
	cl_yawspeed = Cvar_Get("cl_yawspeed", "140", 0);
	cl_pitchspeed = Cvar_Get("cl_pitchspeed", "150", 0);
	cl_anglespeedkey = Cvar_Get("cl_anglespeedkey", "1.5", 0);

	cl_run = Cvar_Get("cl_run", "0", CVAR_ARCHIVE);

	cl_shownet = Cvar_Get("cl_shownet", "0", 0);
	cl_showmiss = Cvar_Get("cl_showmiss", "0", 0);
	cl_showclamp = Cvar_Get("showclamp", "0", 0);
	cl_timeout = Cvar_Get("cl_timeout", "120", 0);
	cl_paused = Cvar_Get("paused", "0", 0);
	cl_loadpaused = Cvar_Get("cl_loadpaused", "1", CVAR_ARCHIVE);
	cl_audiopaused = Cvar_Get("cl_audiopaused", "1", CVAR_ARCHIVE);
	cl_unpaused_scvis = Cvar_Get("cl_unpaused_scvis", "1", CVAR_ARCHIVE);


	rcon_client_password = Cvar_Get("rcon_password", "", 0);
	rcon_address = Cvar_Get("rcon_address", "", 0);

	cl_lightlevel = Cvar_Get("r_lightlevel", "0", 0);
	cl_r1q2_lightstyle = Cvar_Get("cl_r1q2_lightstyle", "1", CVAR_ARCHIVE);
	cl_limitsparksounds = Cvar_Get("cl_limitsparksounds", "0", CVAR_ARCHIVE);

	/* userinfo */
	name = Cvar_Get("name", "unnamed", CVAR_USERINFO | CVAR_ARCHIVE);
	skin = Cvar_Get("skin", "male/grunt", CVAR_USERINFO | CVAR_ARCHIVE);
	rate = Cvar_Get("rate", "8000", CVAR_USERINFO | CVAR_ARCHIVE);
	hand = Cvar_Get("hand", "0", CVAR_USERINFO | CVAR_ARCHIVE);
	fov = Cvar_Get("fov", "90", CVAR_USERINFO | CVAR_ARCHIVE);
	horplus = Cvar_Get("horplus", "1", CVAR_ARCHIVE);
	windowed_mouse = Cvar_Get("windowed_mouse", "1", CVAR_USERINFO | CVAR_ARCHIVE);
	gender = Cvar_Get("gender", "male", CVAR_USERINFO | CVAR_ARCHIVE);
	gender_auto = Cvar_Get("gender_auto", "1", CVAR_ARCHIVE);
	gender->modified = false;

	// USERINFO cvars are special, they just need to be registered
	Cvar_Get("password", "", CVAR_USERINFO);
	Cvar_Get("spectator", "0", CVAR_USERINFO);

	cl_vwep = Cvar_Get("cl_vwep", "1", CVAR_ARCHIVE);

	/* register our commands */
	Cmd_AddCommand("cmd", CL_ForwardToServer_f);
	Cmd_AddCommand("pause", CL_Pause_f);
	Cmd_AddCommand("pingservers", CL_PingServers_f);
	Cmd_AddCommand("skins", CL_Skins_f);

	Cmd_AddCommand("userinfo", CL_Userinfo_f);
	Cmd_AddCommand("snd_restart", CL_Snd_Restart_f);
	/* player-only: a server's or a demo's line is refused (TASK284) */
	Cmd_AddPlayerCommand("upscale_textures", CL_UpscaleTextures_f,
		UPSCALE_SERVER_REFUSAL);
	Cmd_AddPlayerCommand("upscale_cancel", CL_UpscaleCancel_f,
		UPSCALE_CANCEL_SERVER_REFUSAL);
	Cmd_AddPlayerCommand("import_md5", CL_MD5Import_f, MD5IMPORT_SERVER_REFUSAL);

	Cmd_AddCommand("changing", CL_Changing_f);
	Cmd_AddCommand("disconnect", CL_Disconnect_f);
	Cmd_AddCommand("record", CL_Record_f);
	Cmd_AddCommand("stop", CL_Stop_f);

	Cmd_AddCommand("quit", CL_Quit_f);

	Cmd_AddCommand("connect", CL_Connect_f);
	Cmd_AddCommand("reconnect", CL_Reconnect_f);

	Cmd_AddCommand("packet", CL_Packet_f);

	/* player-only: a server's or a demo's line is refused (FIX414, FIX454) */
	Cmd_AddPlayerCommand("setenv", CL_Setenv_f, CL_SETENV_SERVER_REFUSAL);
	Cmd_AddPlayerCommand("rcon", CL_Rcon_f, CL_RCON_SERVER_REFUSAL);

	Cmd_AddCommand("precache", CL_Precache_f);

	Cmd_AddCommand("download", CL_Download_f);

	Cmd_AddCommand("currentmap", CL_CurrentMap_f);

	/* forward to server commands
	 * the only thing this does is allow command completion
	 * to work -- all unknown commands are automatically
	 * forwarded to the server */
	Cmd_AddCommand("wave", NULL);
	Cmd_AddCommand("inven", NULL);
	Cmd_AddCommand("kill", NULL);
	Cmd_AddCommand("use", NULL);
	Cmd_AddCommand("drop", NULL);
	Cmd_AddCommand("say", NULL);
	Cmd_AddCommand("say_team", NULL);
	Cmd_AddCommand("info", NULL);
	Cmd_AddCommand("prog", NULL);
	Cmd_AddCommand("give", NULL);
	Cmd_AddCommand("god", NULL);
	Cmd_AddCommand("notarget", NULL);
	Cmd_AddCommand("noclip", NULL);
	Cmd_AddCommand("invuse", NULL);
	Cmd_AddCommand("invprev", NULL);
	Cmd_AddCommand("invnext", NULL);
	Cmd_AddCommand("invdrop", NULL);
	Cmd_AddCommand("weapnext", NULL);
	Cmd_AddCommand("weapprev", NULL);
	Cmd_AddCommand("listentities", NULL);
	Cmd_AddCommand("teleport", NULL);
	Cmd_AddCommand("spawnentity", NULL);
	Cmd_AddCommand("spawnonstart", NULL);
	Cmd_AddCommand("cycleweap", NULL);
}

/*
 * Whether config.cfg may be written now. The console says once when it
 * may not because the file there was not loaded (FIX491).
 */
qboolean
CL_ConfigMayBeWritten(void)
{
	/* Pin harness: a pin run never reads or rewrites config.cfg */
	return (cls.state != ca_uninitialized) && !CL_PinsRun() &&
		   Qcommon_ConfigMayBeWritten();
}

extern sizebuf_t cmd_text; /* src/common/cmdparser.c */

/*
 * Names a config.cfg that was not loaded now, while the player can still
 * load it, and not only at the next write. What waits in the buffer can
 * be the rest of the file, behind a wait: then nothing is certain yet.
 */
void
CL_ConfigNotice(void)
{
	if (!cmd_text.cursize)
	{
		CL_ConfigMayBeWritten();
	}
}

/*
 * Writes the key bindings and archived cvars to f, a new file, and that to
 * the disk, and closes it. rights are what it gets, 0 for the usual ones.
 * False, with the reason in errno, when any of it fails.
 */
static qboolean
CL_WriteConfigFile(FILE *f, mode_t rights)
{
	qboolean ok;

	if (rights)
	{
		fchmod(fileno(f), rights);
	}

	fprintf(f, "// generated by quake, do not modify\n");

	Key_WriteBindings(f);

	/* a renderer, mode or fullscreen that the player has not said yes to is not saved: the one before it is */
	VID_MenuHoldScreen(true);
	Cvar_WriteVariables(f);
	VID_MenuHoldScreen(false);

	ok = !fflush(f) && !ferror(f) && !fsync(fileno(f));

	if (ok)
	{
		/* The player's, whatever file had its number before. No download has this
		   name, and what a server wrote is not saved in it (FIX514). */
		FS_ServerFile(f, SENT_CLEAR);
	}

	return !fclose(f) && ok;
}

/*
 * Gives the file at path the new state, or leaves it as it is and returns
 * false with the reason in errno. The state is written to a new file beside
 * it, which then takes its name. Nothing loads that one or gives it out. path
 * follows the links.
 */
static qboolean
CL_ReplaceConfig(char path[MAX_OSPATH])
{
	char tmp[MAX_OSPATH + 32], to[MAX_OSPATH], *name;
	struct stat old = {0};
	ssize_t len;
	int err, i = 0;
	FILE *f;

	/* the player can protect the file; links in a circle end here too */
	if ((stat(path, &old) || access(path, W_OK)) && (errno != ENOENT))
	{
		return false;
	}

	/* a directory or a device keeps its place */
	if (old.st_mode && !S_ISREG(old.st_mode))
	{
		errno = ENOTSUP;
		return false;
	}

	/* the file behind a link is replaced, there or not, and not the link,
	   but for one without a text, which macOS allows and which leads nowhere */
	while ((len = readlink(path, to, sizeof(to))) > 0)
	{
		name = (to[0] == '/') ? path : strrchr(path, '/') + 1;

		if (len >= path + MAX_OSPATH - name)
		{
			errno = ENAMETOOLONG;
			return false;
		}

		memcpy(name, to, len);
		name[len] = '\0';
	}

	/* A name that nothing has: what has one can be the file that a second game
	   writes at this moment. So each game renames and removes only its own. */
	do
	{
		Com_sprintf(tmp, sizeof(tmp), "%s.%d.tmp", path, i);
		errno = EEXIST; /* Q_fopen does not say it of a directory */
		f = Q_fopen(tmp, "wx");
	}
	while (!f && (errno == EEXIST) && (++i < 1000));

	if (!f)
	{
		return false;
	}

	if (CL_WriteConfigFile(f, old.st_mode & 0777) && !rename(tmp, path))
	{
		return true;
	}

	err = errno;
	remove(tmp);
	errno = err;

	return false;
}

/*
 * Writes key bindings and archived cvars to config.cfg. Returns false
 * when it was not written: it is as it was then.
 */
qboolean
CL_WriteConfiguration(void)
{
	char path[MAX_OSPATH];

	if (!CL_ConfigMayBeWritten())
	{
		return false;
	}

	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());

	if (!CL_ReplaceConfig(path))
	{
		Com_Printf("Couldn't write config.cfg, this session's settings are not saved: %s.\n",
				strerror(errno));
		return false;
	}

	Qcommon_ConfigWritten();
	return true;
}

typedef struct
{
	char *name;
	char *value;
	int flags; /* CVAR_ARCHIVE, as the game module has it: the player's own is lent */
	cvar_t *var;
} cheatvar_t;

cheatvar_t cheatvars[] = {
	{"timescale", "1"},
	{"timedemo", "0"},
	{"r_drawworld", "1"},
	{"cl_testlights", "0"},
	{"r_fullbright", "0"},
	{"gl_drawflat", "0"},
	{"paused", "0"},
	{"fixedtime", "0"},
	{"r_lightmap", "0"},
	{"gl_saturatelighting", "0"},
	{"cl_kickangles", "1"},
	{"g_footsteps", "1", CVAR_ARCHIVE},
	{"g_machinegun_norecoil", "0", CVAR_ARCHIVE},
	{"g_swap_speed", "1", CVAR_ARCHIVE},
	{"r_rt_gbuffer_show", "0"},
	{"r_rt_shadows_show", "0"},
	{"r_rt_ao_show", "0"},
	{"r_rt_sun_show", "0"},
	{"r_rt_water_show", "0"},
	{"r_rt_flatlight", "0"},
	{NULL, NULL}
};

static int numcheatvars;

/*
 * The multiplayer game is over: the player's own values of the settings
 * that it fixed, and that are saved, are in force again (TASK379).
 */
void
CL_GiveBackCheats(void)
{
	const cheatvar_t *var;

	for (var = cheatvars; var->name; var++)
	{
		if (var->flags & CVAR_ARCHIVE)
		{
			Cvar_GiveBack(var->name);
		}
	}
}

static void
CL_FixCvarCheats(void)
{
	int i;
	cheatvar_t *var;

	if (!strcmp(cl.configstrings[CS_MAXCLIENTS], "1") ||
		cls.state <= ca_disconnected)
	{
		CL_GiveBackCheats();
		return; /* single player can cheat  */
	}

	if (!cl.configstrings[CS_MAXCLIENTS][0])
	{
		return; /* the server has not said yet what game it is */
	}

	/* find all the cvars if we haven't done it yet */
	if (!numcheatvars)
	{
		while (cheatvars[numcheatvars].name)
		{
			cheatvars[numcheatvars].var = Cvar_Get(cheatvars[numcheatvars].name,
					cheatvars[numcheatvars].value, cheatvars[numcheatvars].flags);
			numcheatvars++;
		}
	}

	/* make sure they are all set to the proper values */
	for (i = 0, var = cheatvars; i < numcheatvars; i++, var++)
	{
		/* for this game alone: config.cfg keeps the player's own */
		if (var->flags & CVAR_ARCHIVE)
		{
			Cvar_Borrow(var->name, var->value);
		}

		/* a server's line may have set it since */
		if (strcmp(var->var->string, var->value))
		{
			Cvar_SetByNobody(var->name, var->value);
		}
	}
}

static void
CL_UpdateWindowedMouse(void)
{
	if (cls.disable_screen)
	{
		return;
	}

	if (cls.key_dest == key_menu || cls.key_dest == key_console ||
		(cls.key_dest == key_game && (cls.state != ca_active || !cl.refresh_prepped)))
	{
		if (windowed_mouse->value)
		{
			Cvar_SetValue("windowed_mouse", 0);
		}
	}
	else
	{
		if (!windowed_mouse->value)
		{
			Cvar_SetValue("windowed_mouse", 1);
		}
	}
}

/*
 * With pin capture on, quit once demo playback has ended, so a scenario
 * run is unattended. The capture itself happens in SCR_UpdateScreen
 * (SCR_PinsCapture), before the frame is presented. A demo whose file
 * ended before its end marker, or that ended before a frame of it was
 * played, fails the run: the engine exits non-zero (Com_Error turns a
 * dropped pin run into a fatal error the same way). A cinematic played
 * with demomap ends the same way once its last frame was shown
 * (SCR_CinematicEnd), and fails the run when it could not be opened.
 */
static void
CL_PinsFrame(void)
{
	static qboolean was_playing;
	static qboolean quitting;
	int demoend, cinend;

	if ((CL_PinsCapture() <= 0) || quitting)
	{
		return;
	}

	if (cl.attractloop && (cls.state == ca_active))
	{
		if (cl.playernum != -1)
		{
			/* a demo, not a cinematic: an earlier cinematic's end is stale */
			SCR_ResetCinematicEnd();
		}

		was_playing = true;
		return;
	}

	demoend = SV_DemoEnd();
	cinend = SCR_CinematicEnd();

	if ((cls.state != ca_disconnected) ||
		(!was_playing && (demoend == DEMOEND_NONE) &&
		 (cinend == CINEND_NONE)))
	{
		return;
	}

	if (cinend == CINEND_FAILED)
	{
		Com_Error(ERR_FATAL, "pins: the cinematic could not be played\n");
	}

	if (demoend == DEMOEND_CUT)
	{
		Com_Error(ERR_FATAL, "pins: the demo ended before its end marker\n");
	}

	if ((demoend == DEMOEND_NONE) && (cinend == CINEND_NONE))
	{
		Com_Error(ERR_FATAL, "pins: playback stopped before the demo ended\n");
	}

	if (!was_playing)
	{
		Com_Error(ERR_FATAL, "pins: the demo ended before a frame of it was played\n");
	}

	quitting = true;
	Cbuf_AddText("quit\n");
}

/*
 * Pin harness replay (pins_replay, docs/plans/refapi-record-replay.md
 * section 4): CL_Init opens the trace once the renderer is loaded, and
 * from then on Qcommon_Frame calls CL_PinsReplay instead of the server and
 * CL_Frame, so no server, demo, sound or input runs. Each call feeds one
 * recorded frame to the renderer; the captures happen inside it, where the
 * trace marks them. After the last frame the engine quits; a trace that
 * cannot be opened or is refused part way ends it with an error.
 */
static qboolean pins_replaying;

void
CL_PinsReplayStart(void)
{
	if (!CL_PinsReplayRequested())
	{
		return;
	}

	if (!CL_PinsReplayPath()[0])
	{
		Com_Error(ERR_FATAL, "pins: pins_replay was refused (it needs pins_dir, not pins_record)\n");
	}

	if (!VID_OpenReplay(CL_PinsReplayPath()))
	{
		Com_Error(ERR_FATAL, "pins: cannot replay %s\n", CL_PinsReplayPath());
	}

	pins_replaying = true;
}

qboolean
CL_PinsReplaying(void)
{
	return pins_replaying;
}

void
CL_PinsReplay(void)
{
	int r = VID_ReplayFrame();

	if (r > 0)
	{
		return;
	}

	pins_replaying = false;
	VID_CloseReplay();

	if (r < 0)
	{
		Com_Error(ERR_FATAL, "pins: the replay of %s was refused\n", CL_PinsReplayPath());
	}

	Com_Quit();
}

/*
 * The job seam (AR-08): the work that runs over many frames, the settings
 * optimizer (menu/optimize.c) and an upscale_textures run
 * (cl_upscale_cmd.c). The frame, a renderer restart (VID_CheckChanges) and
 * CL_Shutdown reach them through these two calls, the optimizer first. The
 * seam keeps no state, so an error that jumps out of one job's tick leaves
 * the other's next tick as it was.
 *
 * The two points of a frame differ: the optimizer checks its time cap,
 * timedemo and the renderer in every connection state, drawn frame or not,
 * after the cheat check that may reset timedemo (TASK203); a run's files
 * are scaled before the draw, in a drawn frame only (TASK331).
 */
static void
CL_JobsTick(qboolean draw)
{
	if (!draw)
	{
		Optimize_Tick();
	}
	else
	{
		CL_UpscaleTick();
	}
}

void
CL_JobsEnd(cl_jobsend_t why)
{
	const qboolean quit = (why == CL_JOBS_QUIT);

	Optimize_Shutdown(quit);
	CL_UpscaleShutdown(quit ? UPSCALE_END_QUIT : UPSCALE_END_VID_RESTART);
}

void
CL_Frame(int packetdelta, int renderdelta, int timedelta, qboolean packetframe, qboolean renderframe)
{
	static int lasttimecalled;

	// Dedicated?
	if (dedicated->value)
	{
		return;
	}

	// In the background (iOS): nothing is drawn (SCR_UpdateScreen),
	// so sleep instead of spinning. The input below still runs, to
	// see the return. The time of the suspension is capped below.
	if (SCR_IsSuspended())
	{
		Sys_Nanosleep(50000000);
	}

	// Calculate simulation time.
	cls.nframetime = packetdelta / 1000000.0f;
	cls.rframetime = renderdelta / 1000000.0f;
	cls.realtime = curtime;
	/* modulo 2^32, as the server time */
	cl.time = CL_TimeAdd(cl.time, CL_ClockStep(timedelta));

	// Don't extrapolate too far ahead.
	if (cls.nframetime > 0.5f)
	{
		cls.nframetime = 0.5f;
	}

	if (cls.rframetime > 0.5f)
	{
		cls.rframetime = 0.5f;
	}

	// if in the debugger last frame, don't timeout.
	if (timedelta > 5000000)
	{
		cls.netchan.last_received = Sys_Milliseconds();
		cls.downloadsent = cls.realtime;
	}

	// Reset power shield / power screen sound counter.
	num_power_sounds = 0;

	if (!cl_timedemo->value)
	{
		// Don't throttle too much when connecting / loading.
		if ((cls.state == ca_connected) && (packetdelta > 100000))
		{
			packetframe = true;
		}
	}

	// Update input stuff.
	if (packetframe || renderframe)
	{
		CL_ReadPackets();
		CL_UpdateWindowedMouse();
		IN_Update();
		Cbuf_Execute();
		CL_FixCvarCheats();
		CL_JobsTick(false);
		/* the time of the video menu's question, in every connection state too (TASK335) */
		VID_MenuTick();

		if (cls.state > ca_connecting)
		{
			CL_RefreshCmd();
		}
		else
		{
			CL_RefreshMove();
		}
	}

	if (cls.forcePacket || userinfo_modified)
	{
		packetframe = true;
		cls.forcePacket = false;
	}

	if (packetframe)
	{
		CL_SendCmd();
		CL_CheckForResend();
	}

	if (renderframe)
	{
		if (SCR_VidCheckDue())
		{
			VID_CheckChanges();
		}

		CL_PredictMovement();

		if (SCR_PrepRefreshDue())
		{
			CL_PrepRefresh();
		}

		CL_JobsTick(true);

		/* update the screen */
		if (host_speeds->value)
		{
			time_before_ref = Sys_Milliseconds();
		}

		SCR_UpdateScreen();

		if (host_speeds->value)
		{
			time_after_ref = Sys_Milliseconds();
		}

		/* update audio */
		S_Update(cl.refdef.vieworg, cl.v_forward, cl.v_right, cl.v_up);

		/* advance local effects for next frame */
		CL_RunDLights();
		CL_RunLightStyles();
		SCR_RunCinematic();
		SCR_RunConsole();

		/* Update framecounter */
		cls.framecount++;

		/* Pin harness: quit when demo playback has ended. */
		CL_PinsFrame();

		if (log_stats->value)
		{
			if (cls.state == ca_active)
			{
				if (!lasttimecalled)
				{
					lasttimecalled = Sys_Milliseconds();

					if (log_stats_file)
					{
						fprintf(log_stats_file, "0\n");
					}
				}

				else
				{
					int now = Sys_Milliseconds();

					if (log_stats_file)
					{
						fprintf(log_stats_file, "%d\n", now - lasttimecalled);
					}

					lasttimecalled = now;
				}
			}
		}
	}
}

void
CL_Init(void)
{
	if (dedicated->value)
	{
		return; /* nothing running on the client */
	}

	/* all archived variables will now be loaded */
	Con_Init();

	S_Init();

	SCR_Init();

	CL_MD5AutoBegin(); /* before the renderer registers r_md5 */

	VID_Init();

	/* pins_replay: the trace is checked against the loaded renderer */
	CL_PinsReplayStart();

	IN_Init();

	V_Init();

	net_message.data = net_message_buffer;

	net_message.maxsize = sizeof(net_message_buffer);

	M_Init();

	cls.disable_screen = true; /* don't draw yet */

	CL_InitLocal();

	CL_MD5AutoCopy(1000); /* there is a window, and no level yet */

	Cbuf_Execute();

	/* the console is up: a config.cfg that the start did not load is named */
	CL_ConfigNotice();

	Key_ReadConsoleHistory();
}

void
CL_Shutdown(void)
{
	static qboolean isdown = false;

	if (isdown)
	{
		printf("recursive shutdown\n");
		return;
	}

	isdown = true;

	/* before the renderer and its device go */
	CL_JobsEnd(CL_JOBS_QUIT);

	CL_WriteConfiguration();

	/* an engine that ends as it starts has not read the lines yet: it would empty the file (TASK382) */
	if (cls.state != ca_uninitialized)
	{
		Key_WriteConsoleHistory();
	}

	OGG_Stop();

	S_Shutdown();
	IN_Shutdown();
	VID_Shutdown();

	CL_ClearEntities();
	M_Free();
}
