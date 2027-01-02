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
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * Main header for the client
 *
 * =======================================================================
 */

#ifndef CL_CLIENT_H
#define CL_CLIENT_H

#define MAX_CLIENTWEAPONMODELS 20

/* what the player-only setenv prints for a server's line (FIX414) */
#define CL_SETENV_SERVER_REFUSAL "setenv: refused from a server's or a demo's text\n"
/* the same for rcon, which sends rcon_password (FIX454) */
#define CL_RCON_SERVER_REFUSAL "rcon: refused from a server's or a demo's text\n"
#define	CMD_BACKUP 256 /* allow a lot of command backups for very fast systems */

/* the cl_parse_entities must be large enough to hold UPDATE_BACKUP frames of
   entities, so that when a delta compressed message arives from the server
   it can be un-deltad from the original */
#define	MAX_PARSE_ENTITIES	1024

#define MAX_SUSTAINS		32
#define	PARTICLE_GRAVITY 40
#define INSTANT_PARTICLE -10000.0

/*
 * The client time (cl.time, and the server times it follows) is
 * milliseconds modulo 2^32, held in an int. A server passes 2^31 ms
 * after about 24.8 days on one map, or at once if it sends a large
 * frame number. These take the sum and the distance modulo 2^32; below
 * 2^31 ms they equal the plain forms. Two times 2^31 ms or more apart
 * compare the wrong way round, so a slot that is free must say so
 * itself, and not by an old end time.
 */
static inline int
CL_TimeAdd(int a, int b)
{
	return (int)((unsigned)a + (unsigned)b);
}

/* a - b modulo 2^32, as a signed distance. */
static inline int
CL_TimeDiff(int a, int b)
{
	return (int)((unsigned)a - (unsigned)b);
}

/* a is before b */
static inline int
CL_TimeBefore(int a, int b)
{
	return CL_TimeDiff(a, b) < 0;
}

/*
 * The age in ms of an effect, or -1 if it is over because the server's
 * time jumped back to before it. The client time stays within 100 ms
 * behind the server's, so an effect may start that much ahead of it: it
 * is then at its first frame, at the age of 0.
 */
static inline int
CL_EffectAge(int now, int start)
{
	int age = CL_TimeDiff(now, start);

	if (age < 0)
	{
		return (age < -100) ? -1 : 0;
	}

	return age;
}

// Number of entries in server addressbook.
#define NUM_ADDRESSBOOK_ENTRIES 9

#include <math.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <limits.h>

#include "../../common/header/common.h"

#include "../sound/header/sound.h"
#include "../sound/header/vorbis.h"
#include "../vid/header/ref.h"
#include "../vid/header/vid.h"

#include "screen.h"
#include "keyboard.h"
#include "console.h"

typedef struct
{
	qboolean		valid; /* cleared if delta parsing was invalid */
	int				serverframe;
	int				servertime; /* server time the message is valid for (in msec) */
	int				deltaframe;
	byte			areabits[MAX_MAP_AREAS/8]; /* portalarea visibility bits */
	player_state_t	playerstate;
	int				num_entities;
	int				parse_entities; /* non-masked index into cl_parse_entities array */
} frame_t;

typedef struct
{
	entity_state_t	baseline; /* delta from this if not from a previous frame */
	entity_state_t	current;
	entity_state_t	prev; /* will always be valid, but might just be a copy of current */

	int			serverframe_created; /* set any time the client ent is initialized */
	int			serverframe; /* if not current, this ent isn't in the frame */

	int			trailcount;	 /* for diminishing grenade trails */
	vec3_t		lerp_origin; /* for trails (variable hz) */

	int			fly_stoptime;
} centity_t;

typedef struct
{
	char	name[MAX_QPATH];
	char	cinfo[MAX_QPATH];

	struct image_s	*skin;

	struct image_s	*icon;
	char	iconname[MAX_QPATH];

	struct model_s	*model;

	struct model_s	*weaponmodel[MAX_CLIENTWEAPONMODELS];
} clientinfo_t;

extern char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
extern int num_cl_weaponmodels;

/* the client_state_t structure is wiped
   completely at every server map change */
typedef struct
{
	int			timeoutcount;

	qboolean	precache_due; /* from a level's serverdata to its precache */
	qboolean	precache_waits; /* for the answer that is out, to ask for its next file */
	qboolean	strings_asked; /* the first "configstrings" went out, and no precache came yet */
	char		held_request[64]; /* that one, until the answer that is out is in */

	int			timedemo_frames;
	int			timedemo_start;

	qboolean	refresh_prepped; /* false if on new level or new ref dll */
	qboolean	sound_prepped; /* ambient sounds can start */
	qboolean	force_refdef; /* vid has changed, so we can't use a paused refdef */

	int			parse_entities; /* index (not anded off) into cl_parse_entities[] */

	usercmd_t	cmd;
	usercmd_t	cmds[CMD_BACKUP]; /* each mesage will send several old cmds */
	int			cmd_time[CMD_BACKUP]; /* time sent, for calculating pings */
	short		predicted_origins[CMD_BACKUP][3]; /* for debug comparing against server */

	float		predicted_step; /* for stair up smoothing */
	unsigned	predicted_step_time;

	vec3_t		predicted_origin; /* generated by CL_PredictMovement */
	vec3_t		predicted_angles;
	vec3_t		prediction_error;

	frame_t		frame; /* received from server */
	int			surpressCount; /* number of messages rate supressed */
	frame_t		frames[UPDATE_BACKUP];

	/* the client maintains its own idea of view angles, which are
	   sent to the server each frame.  It is cleared to 0 upon entering each level.
	   the server sends a delta each frame which is added to the locally
	   tracked view angles to account for standing on rotating objects,
	   and teleport direction changes */
	vec3_t		viewangles;

	int			time; /* this is the time value that the client is rendering at. always <= cls.realtime */
	float		lerpfrac; /* between oldframe and frame */

	refdef_t	refdef;

	vec3_t		v_forward, v_right, v_up; /* set when refdef.angles is set */

	/* transient data from server */
	char		layout[1024]; /* general 2D overlay */
	int			inventory[MAX_ITEMS];

	/* non-gameserver infornamtion */
	fileHandle_t cinematic_file;
	int			cinematictime; /* cls.realtime for first cinematic frame */
	int			cinematicframe;
	unsigned char	cinematicpalette[768];
	qboolean	cinematicpalette_active;

	/* server state information */
	qboolean	attractloop; /* running the attract loop, any key will menu */
	int			servercount; /* server identification for prespawns */
	char		gamedir[MAX_QPATH];
	int			playernum;

	char		configstrings[MAX_CONFIGSTRINGS][MAX_QPATH];

	/* locally derived information from server state */

	struct model_s	*model_draw[MAX_MODELS];

	struct cmodel_s	*model_clip[MAX_MODELS];

	struct sfx_s	*sound_precache[MAX_SOUNDS];

	struct image_s	*image_precache[MAX_IMAGES];

	clientinfo_t	clientinfo[MAX_CLIENTS];
	clientinfo_t	baseclientinfo;
} client_state_t;

extern	client_state_t	cl;
extern int cl_serverdata_count;   /* svc_serverdata messages parsed: each is a new game for optimize.c and the loading plaque */

/* The draw and clip model of a model index the server sent (an entity's
   modelindex*, the gun's gunindex). Today the byte they are read as keeps
   them inside the tables; these keep the bound explicit at the sinks: an
   index outside the tables has no model, as index 0 has none. */
static inline struct model_s *
CL_DrawModel(int index)
{
	return ((index >= 0) && (index < MAX_MODELS)) ? cl.model_draw[index] : NULL;
}

static inline struct cmodel_s *
CL_ClipModel(int index)
{
	return ((index >= 0) && (index < MAX_MODELS)) ? cl.model_clip[index] : NULL;
}

/* the client_static_t structure is persistant through
   an arbitrary number of server connections */
typedef enum
{
	ca_uninitialized,
	ca_disconnected,  /* not talking to a server */
	ca_connecting, /* sending request packets to the server */
	ca_connected, /* netchan_t established, waiting for svc_serverdata */
	ca_active /* game views should be displayed */
} connstate_t;

typedef enum
{
	dl_none,
	dl_model,
	dl_sound,
	dl_skin,
	dl_single
} dltype_t;

typedef enum {key_game, key_console, key_message, key_menu} keydest_t;

typedef struct
{
	connstate_t	state;
	keydest_t	key_dest;

	int			framecount;
	int			realtime; /* always increasing, no clamping, etc, in MS */
	float		rframetime; /* seconds since last render frame */
	float		nframetime; /* network frame time */

	/* the view behind an open menu stands still (V_RenderView, FIX533) */
	int			input_time; /* realtime of the last key, button or finger */
	qboolean	view_stale; /* its picture is to be drawn anew: the app was in the background */

	/* screen rendering information */
	float		disable_screen; /* showing loading plaque between levels */
								/* or changing rendering dlls */

	/* if time gets > 30 seconds ahead, break it */
	int			disable_serverdata; /* cl_serverdata_count at the plaque: the first frame after another */
									/* serverdata clears disable_screen. Not cl.servercount, which the */
									/* attract loop's demo repeats when it is played again */
	qboolean	disable_initial; /* the plaque of the initial game start (the menu's StartGame */
								 /* sets cl.servercount to -1), which CL_Drop leaves up */

	/* connection information */
	char		servername[256]; /* name of server from original connect */
	float		connect_time; /* for connection retransmits */

	int			quakePort; /* a 16 bit value that allows quake servers */
						   /* to work around address translating routers */
	netchan_t	netchan;
	int			serverProtocol; /* in case we are doing some kind of version hack */

	int			challenge; /* from the server to use for connecting */

	qboolean	forcePacket; /* Forces a package to be send at the next frame. */

	FILE		*download; /* file transfer from server */
	char		downloadtempname[MAX_OSPATH];
	char		downloadname[MAX_OSPATH];
	char		downloaddir[MAX_OSPATH]; /* FS_Gamedir() when it was asked for */
	int			downloadnumber;
	dltype_t	downloadtype;
	int			downloadpercent;
	qboolean	downloadout; /* a request was sent, and its answer has not come: an answer */
							 /* carries no name, so no other request is sent (cl_download.c) */
	qboolean	downloadqueued; /* that request is still in netchan.message */
	int			downloadsent; /* realtime of that request */

	/* demo recording info must be here, so it isn't cleared on level change */
	qboolean	demorecording;
	qboolean	demowaiting; /* don't record until a non-delta message is received */
	FILE		*demofile;

} client_static_t;

extern client_static_t	cls;

/* Evil hack against too many power screen and power
   shield impact sounds. For example if the player
   fires his shotgun onto a Brain. */
extern int num_power_sounds;

/* Even more evil hack against spurious cinematic
   aborts caused by an unspeakable evil hack right
   out of the deeps of hell... Aeh... KeyEvent(). */
extern int abort_cinematic;

/* cvars */
extern	cvar_t	*cl_gun;
extern	cvar_t	*cl_add_blend;
extern	cvar_t	*cl_add_lights;
extern	cvar_t	*cl_add_particles;
extern	cvar_t	*cl_add_entities;
extern	cvar_t	*cl_predict;
extern	cvar_t	*cl_footsteps;
extern	cvar_t	*cl_noskins;
extern	cvar_t	*cl_upspeed;
extern	cvar_t	*cl_forwardspeed;
extern	cvar_t	*cl_sidespeed;
extern	cvar_t	*cl_yawspeed;
extern	cvar_t	*cl_pitchspeed;
extern	cvar_t	*cl_run;
extern	cvar_t	*cl_anglespeedkey;
extern	cvar_t	*cl_shownet;
extern	cvar_t	*cl_showmiss;
extern	cvar_t	*cl_showclamp;
extern	cvar_t	*lookstrafe;
extern	cvar_t	*joy_layout;
extern	cvar_t	*joy_pitchspeed;
extern	cvar_t	*gyro_mode;
extern	cvar_t	*m_pitch;
extern	cvar_t	*m_yaw;
extern	cvar_t	*m_forward;
extern	cvar_t	*m_side;
extern	cvar_t	*freelook;
extern	cvar_t	*cl_lightlevel;
extern	cvar_t	*cl_paused;
extern	cvar_t	*cl_loadpaused;
extern  cvar_t  *cl_audiopaused;
extern  cvar_t  *cl_unpaused_scvis;
extern	cvar_t	*cl_timedemo;
extern	cvar_t	*cl_vwep;
extern	cvar_t  *horplus;
extern	cvar_t	*cin_force43;
extern	cvar_t	*vid_fullscreen;
extern  cvar_t  *vid_renderer;
extern  char    vid_loaded_renderer[32];

/* The name of the renderer that runs: the loaded one, or vid_renderer while
   none is loaded. The two differ where vid_renderer was changed with no
   vid_restart since, and in a static build, which runs its one renderer and
   keeps the name it finds. What depends on the renderer asks here (FIX432);
   vid_renderer itself is only what the next vid_restart is to load. */
static inline const char *
VID_RunningRenderer(void)
{
	return vid_loaded_renderer[0] ? vid_loaded_renderer : Cvar_VariableString("vid_renderer");
}

extern	cvar_t	*cl_kickangles;
extern  cvar_t  *cl_r1q2_lightstyle;
extern  cvar_t  *cl_limitsparksounds;
extern	cvar_t	*cl_laseralpha;
extern	cvar_t	*cl_nodownload_list;

typedef struct
{
	int		key; /* so entities can reuse same entry */
	vec3_t	color;
	vec3_t	origin;
	float	radius;
	int		die; /* stop lighting after this time */
	float	decay; /* drop this each second */
	float	minlight; /* don't add when contributing less */
	qboolean	inuse; /* false: never used, or over */
} cdlight_t;

extern	cdlight_t	cl_dlights[MAX_DLIGHTS];

extern	centity_t	*cl_entities;
extern	int			cl_numentities;

/* This limit is due to entnums being sent in signed 16-bit */
#define MAX_CL_ENTNUM SHRT_MAX

centity_t *CL_AllocEntity(int entnum);
void CL_ClearEntities(void);

extern	entity_state_t	cl_parse_entities[MAX_PARSE_ENTITIES];

extern	netadr_t	net_from;
extern	sizebuf_t	net_message;

extern qboolean paused_at_load;

void DrawStringScaled(int x, int y, const char *s, float factor);
void DrawAltStringScaled(int x, int y, const char *s, float factor);	// toggle high bit
qboolean	CL_CheckOrDownloadFile (const char *filename);

void CL_AddNetgraph (void);

typedef struct cl_sustain
{
	int			id;
	int			type;
	int			endtime;
	int			nextthink;
	int			thinkinterval;
	vec3_t		org;
	vec3_t		dir;
	int			color;
	int			count;
	int			magnitude;
	void		(*think)(struct cl_sustain *self);
} cl_sustain_t;

void CL_ParticleSteamEffect2(cl_sustain_t *self);

void CL_TeleporterParticles (entity_state_t *ent);
void CL_ParticleEffect (vec3_t org, vec3_t dir, int color, int count);
void CL_ParticleEffect2 (vec3_t org, vec3_t dir, int color, int count);

void CL_ParticleEffect3 (vec3_t org, vec3_t dir, int color, int count);


typedef struct particle_s
{

	struct particle_s	*next;

	int			time; /* client time it was made at */

	vec3_t		org;
	vec3_t		vel;
	vec3_t		accel;
	float		color;
	float		colorvel;
	float		alpha;
	float		alphavel;
} cparticle_t;

void CL_ClearEffects (void);
void CL_ClearTEnts (void);
void CL_ClearTEntModels (void);
void CL_BlasterTrail (vec3_t start, vec3_t end);
void CL_QuadTrail (vec3_t start, vec3_t end);	// unused
void CL_RailTrail (vec3_t start, vec3_t end);
void CL_BubbleTrail (vec3_t start, vec3_t end);
void CL_FlagTrail (vec3_t start, vec3_t end, int color);

void CL_IonripperTrail (vec3_t start, vec3_t end);

void CL_BlasterParticles2 (vec3_t org, vec3_t dir, unsigned int color);
void CL_BlasterTrail2 (vec3_t start, vec3_t end);
void CL_DebugTrail (vec3_t start, vec3_t end);
void CL_SmokeTrail (vec3_t start, vec3_t end, int colorStart, int colorRun, int spacing);	// unused
void CL_Flashlight (int ent, vec3_t pos);
void CL_ForceWall (vec3_t start, vec3_t end, int color);
void CL_GenericParticleEffect (vec3_t org, vec3_t dir, int color, int count, int numcolors, int dirspread, float alphavel);	// unused
void CL_BubbleTrail2 (vec3_t start, vec3_t end, int dist);
void CL_Heatbeam (vec3_t start, vec3_t end);
void CL_ParticleSteamEffect (vec3_t org, vec3_t dir, int color, int count, int magnitude);
void CL_TrackerTrail (vec3_t start, vec3_t end, int particleColor);
void CL_Tracker_Explode(vec3_t origin);	// unused
void CL_TagTrail (vec3_t start, vec3_t end, int color);
void CL_ColorFlash (vec3_t pos, int ent, float intensity, float r, float g, float b);
void CL_Tracker_Shell(vec3_t origin);
void CL_MonsterPlasma_Shell(vec3_t origin);
void CL_ColorExplosionParticles (vec3_t org, int color, int run);
void CL_ParticleSmokeEffect (vec3_t org, vec3_t dir, int color, int count, int magnitude);
void CL_Widowbeamout (cl_sustain_t *self);
void CL_Nukeblast (cl_sustain_t *self);
void CL_WidowSplash (vec3_t org);

void CL_ParseTEnt (void);
void CL_AddMuzzleFlash (void);
void CL_AddMuzzleFlash2 (void);

void CL_SetLightstyle (int i);

void CL_RunDLights (void);
void CL_RunLightStyles (void);

void CL_CalcViewValues(void);
/* TASK172: Hor+ at w x h; with vertical_minimum never narrower than fov (a window under 4:3 shows more height instead). */
float CL_AspectFov(float fov, float w, float h, qboolean vertical_minimum);
void CL_AddEntities (void);

/*
 * TASK448: the player's own body for the Ray traced look (cl_entities.c).
 * CL_ViewerBodyLevel: what r_rt_body asks under the look r_presentation
 * (pres), 0 under every look but the Ray traced one. CL_ViewerBodyOrigin:
 * the body's place under an eye at vieworg whose height is lerp of the
 * way from oldoffset to offset. CL_AddViewerBody: puts the body that the
 * last CL_AddPacketEntities kept aside behind a list of n entities with
 * room for max, as far as places are left; the new count.
 */
int CL_ViewerBodyLevel(float pres, float body);

/*
 * The client's own mark on the entities of the player's body, beside
 * RF_VIEWERMODEL: a bit of an entity's flags that no server sets, since
 * CL_AddPacketEntities takes it out of every state's render effects. An
 * entity that a server flags RF_VIEWERMODEL is so not taken for the body
 * and is drawn as it always was. The renderer has its copy
 * (RM_RTBODY_RF_BODY, rm_rtbody.h); tests/unit/test_cl_entities.c holds
 * the two equal.
 */
#define CL_RF_VIEWERBODY 0x40000000
void CL_ViewerBodyOrigin(const float *vieworg, const float *oldoffset, const float *offset, float lerp, float *out);
int CL_AddViewerBody(entity_t *list, int n, int max);
int CL_ClockStep (int timedelta);
void CL_AddDLights (void);
void CL_AddTEnts (void);
void CL_AddLightStyles (void);
struct sfx_s *CL_RandomFootstepSfx (void);
struct model_s *CL_PowerScreenModel (void);

void CL_PrepRefresh (void);
qboolean CL_MapName(const char *configstring, char *mapname, size_t size);
void CL_RegisterSounds (void);

void CL_Quit_f (void);

void CL_Init (void);

/* cl_main.c: tells the jobs that run over many frames why they may end:
   the renderer starts again, or the game ends */
typedef enum
{
	CL_JOBS_VID_RESTART,
	CL_JOBS_QUIT
} cl_jobsend_t;

void CL_JobsEnd (cl_jobsend_t why);

/* Pin harness: values latched from the command line by CL_PinsLatch */
const char *CL_PinsDir(void);
const char *CL_PinsScenario(void);
const char *CL_PinsRecord(void);
int CL_PinsCapture(void);
qboolean CL_PinsInvalid(void);
const char *CL_PinsReplayPath(void);
qboolean CL_PinsReplayRequested(void);
qboolean CL_PinsRun(void);
qboolean CL_PinsSeed(unsigned int *seed);
void CL_PinsReplayStart(void);
qboolean CL_PinsReplaying(void);
void CL_PinsReplay(void);

void CL_FixUpGender(void);
void CL_Disconnect (void);
void CL_Disconnect_f (void);
void CL_PingServers_f (void);
void CL_Snd_Restart_f (void);
void CL_RequestNextDownload (void);
void CL_StartPrecache (void);
void CL_StopDownload (void);
void CL_DownloadAnswered (void);
void CL_DownloadConnected (void);
void CL_DownloadSent (void);
void CL_DownloadServerData (void);
qboolean CL_DownloadSilent (void);
qboolean CL_DownloadKeepsLevel (void);
qboolean CL_HoldRequest (const char *request);
void CL_CheckDownloadWait (void);

typedef struct
{
	int			down[2]; /* key nums holding it down */
	unsigned	downtime; /* msec timestamp */
	unsigned	msec; /* msec down this frame */
	int			state;
} kbutton_t;

extern 	kbutton_t 	in_strafe;

void CL_InitInput (void);
void CL_RefreshCmd(void);
void CL_SendCmd (void);
void CL_RefreshMove(void);

void CL_ClearState (void);
void CL_GiveBackCheats (void);

void CL_ReadPackets (void);

void IN_CenterView (void);

typedef enum
{
	LBL_SDL = 0,
	LBL_XBOX,
	LBL_PLAYSTATION,
	LBL_SWITCH,
	LBL_MAX_COUNT
} gamepad_labels_t;

char *Key_KeynumToString (int keynum);
const char *Key_KeynumToString_Joy (int key);

int CL_MaxClients(void);
void CL_WriteDemoMessage (void);
void CL_Stop_f (void);

void CL_ParseServerMessage (void);
void CL_LoadClientinfo (clientinfo_t *ci, char *s);
void CL_ParseClientinfo (int player);
void CL_Download_f (void);

extern	int			gun_frame;

extern	struct model_s	*gun_model;

void V_Init (void);
void V_RenderView( float stereo_separation );
void V_AddEntity (entity_t *ent);
void V_AddParticle (vec3_t org, unsigned int color, float alpha);
void V_AddLight (vec3_t org, float intensity, float r, float g, float b);
void V_AddLightStyle (int style, float r, float g, float b);

void CL_RegisterTEntSounds (void);
void CL_RegisterTEntModels (void);
void CL_SmokeAndFlash(vec3_t origin);

void CL_CheckPredictionError (void);

cdlight_t *CL_AllocDlight (int key);
void CL_BigTeleportParticles (vec3_t org);
void CL_RocketTrail (vec3_t start, vec3_t end, centity_t *old);
void CL_DiminishingTrail (vec3_t start, vec3_t end, centity_t *old, int flags);
void CL_FlyEffect (centity_t *ent, vec3_t origin);
void CL_BfgParticles (entity_t *ent);
void CL_AddParticles (void);
void CL_EntityEvent (entity_state_t *ent);
void CL_TrapParticles (entity_t *ent);

void M_Init (void);
void M_Free (void);
void M_Keydown (int key);
void M_PointerPos (qboolean known, float x, float y);
void M_PointerUnseen (void);
void M_Tap (float x, float y);
unsigned M_PageNumber (void);
/* FIX505: the loading picture stands over the menu from now on, until the next M_Draw (SCR_BeginLoadingPlaque) */
void M_Covered (void);
/* and a press of the touch pad's button that Touch_PressedOn refused: Back goes back all the same, but for one that would
   end a run of the upscaler, unless the loading picture is over the menu (FIX513) */
void M_UnseenPress (int key);
qboolean M_TextFieldActive (void);
qboolean M_BoxOpen (void);	/* a message box lies over the page */
qboolean M_KeyWanted (void);	/* the page waits for a key to bind */
void M_Draw (void);
/* TASK331: the menu's upscale progress page is the page drawn (SCR_DrawUpscale then stands aside) */
qboolean M_UpscalePageShown (void);
qboolean M_PreviewShown (void);	/* a Video page with the view undimmed beside it (TASK390) */
/* TASK343: what is on the screen while the GPU's speed is measured (menu/optimize.c), at most 40 letters; NULL when it is not */
const char *M_OptimizeText (void);
void M_Menu_Main_f (void);
void M_ForceMenuOff (void);
void M_LeaveMenus (void);
void M_AddToServerList (netadr_t adr, char *info);

void CL_ParseInventory (void);
void CL_DrawInventory (void);

void CL_PredictMovement (void);
trace_t CL_PMTrace(vec3_t start, vec3_t mins, vec3_t maxs, vec3_t end);

#endif
