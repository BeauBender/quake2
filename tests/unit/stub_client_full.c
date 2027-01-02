/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * Stubs for linking four more client files into the test binary:
 * cl_parse.c, cl_network.c, cl_entities.c and cl_screen.c, plus the
 * sound frontend sound.c. They stand in for everything those files call
 * that lives in the renderer, the SDL sound mixer, the input code, the
 * console, the menu, the particle and temp-entity code and cl_main.c.
 * Every function is empty; the few that record what they were called
 * with (V_AddLight, Draw_CharScaled, Draw_PicScaled)
 * say so. Nothing here changes the code under test.
 *
 * What cannot be tested through these stubs:
 *
 * - The message types whose parser is a stub here read no bytes and
 *   apply none of their own checks: svc_temp_entity (CL_ParseTEnt),
 *   svc_muzzleflash and svc_muzzleflash2 (CL_AddMuzzleFlash, ...2),
 *   svc_inventory (CL_ParseInventory), the status bar configstrings
 *   (CL_ParseStatusMessage), lightstyle configstrings (CL_SetLightstyle)
 *   and entity events (CL_EntityEvent). Each of these stubs fails the
 *   running test when it is called, so a test that sends one of those
 *   messages cannot pass by accident.
 * - CL_AllocEntity gives a table that is already as large as an entity
 *   number can be, so the bounds checks on cl_numentities in
 *   cl_entities.c and sound.c are never the deciding check here; the
 *   entity-number check in CL_AllocEntity itself is the real one.
 * - CL_MaxClients returns a constant 1: the clamp the real function
 *   applies to the maxclients configstring is not exercised.
 *
 * =======================================================================
 */

#include "../../src/client/header/client.h"
#include "../../src/client/sound/header/local.h"
#include "../../src/client/input/header/input.h"
#include "stub_client.h"
#include "test.h"

/* ---- recorded calls ---- */

stub_calls_t stub_calls;

void V_AddLight(vec3_t org, float intensity, float r, float g, float b)
{
	stub_calls.lights++;
	stub_calls.last_light = intensity;
}

char *stub_drawn;
size_t stub_drawn_size;
int stub_drawn_x[STUB_MAX_ROW];
void
Draw_CharScaled(int x, int y, int num, float scale)
{
	stub_calls.chars++;

	if (stub_drawn)
	{
		static int last, n;
		const char row[] = "\n", c[] = { (char)num, '\0' };

		if (!*stub_drawn || (x <= last))
		{
			Q_strlcat(stub_drawn, row, stub_drawn_size);
			n = 0;
		}

		Q_strlcat(stub_drawn, c, stub_drawn_size);
		last = x;

		if (n < STUB_MAX_ROW)
		{
			stub_drawn_x[n++] = x;
		}
	}
}
void Draw_PicScaled(int x, int y, const char *pic, float f) { stub_calls.pics++; }
void Draw_GetPicSize(int *w, int *h, const char *name) { *w = 8; *h = 8; }
int GLimp_TopInset(void) { return 0; }

void Draw_TileClear(int x, int y, int w, int h, const char *n)
{
	if (stub_calls.tiles < STUB_MAX_TILES)
	{
		int *tile = stub_calls.tile[stub_calls.tiles];

		tile[0] = x;
		tile[1] = y;
		tile[2] = w;
		tile[3] = h;
	}
	stub_calls.tiles++;
}


/* A parser that is only a stub: reaching it means the test is not
   testing what it thinks, so it fails the running test. */
static void
stub_not_reachable(const char *name)
{
	t_fail(__FILE__, __LINE__, "%s is an empty stub and was called; "
		"the real parser's checks are not under test", name);
}

/* ---- cl_main.c, cl_input.c, cl_keyboard.c state ---- */

centity_t *cl_entities;
int cl_numentities;
entity_state_t cl_parse_entities[MAX_PARSE_ENTITIES];
char cl_weaponmodels[MAX_CLIENTWEAPONMODELS][MAX_QPATH];
int num_cl_weaponmodels;
qboolean paused_at_load;
console_t con;
viddef_t viddef;
int anykeydown;
int gun_frame;
int abort_cinematic;
int sys_frame_time;
struct model_s *gun_model;

cvar_t *cl_gun, *cl_kickangles, *cl_laseralpha, *cl_loadpaused, *cl_noskins;
cvar_t *cl_paused, *cl_predict, *cl_r1q2_lightstyle, *cl_showclamp, *cl_showmiss;
cvar_t *cl_showfps, *cl_shownet, *cl_showspeed, *cl_timedemo, *cl_timeout;
cvar_t *cl_vwep, *crosshair, *crosshair_color_b, *crosshair_color_g;
cvar_t *crosshair_color_r, *crosshair_scale;
cvar_t *cl_lightlevel;
cvar_t *horplus, *rcon_address, *rcon_client_password, *vid_renderer;

void
stub_client_cvars(void)
{
	static int done;
	cvar_t **all[] = { &cl_gun, &cl_kickangles, &cl_laseralpha, &cl_loadpaused,
		&cl_noskins, &cl_paused, &cl_predict, &cl_r1q2_lightstyle, &cl_showclamp, &cl_showmiss,
		&cl_showfps, &cl_shownet, &cl_showspeed, &cl_timedemo, &cl_timeout,
		&cl_vwep, &crosshair, &crosshair_color_b, &crosshair_color_g,
		&crosshair_color_r, &crosshair_scale,
		&cl_lightlevel, &horplus, &rcon_address, &rcon_client_password, &vid_renderer };
	size_t i;

	for (i = 0; i < sizeof(all) / sizeof(all[0]); i++)
	{
		char name[32];

		Com_sprintf(name, sizeof(name), "t_stub_cvar_%d", (int)i);
		*all[i] = Cvar_Get(name, "0", 0);
	}

	/* The cl_screen.c cvars, once: it adds console commands too. */
	if (!done)
	{
		done = 1;
		SCR_Init();
	}
}

extern cvar_t *qport; /* src/common/netchan.c */

void
stub_client_connect(void)
{
	static byte netbuf[1024];

	stub_client_cvars();
	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	SZ_Init(&cls.netchan.message, netbuf, sizeof(netbuf));

	/* CL_Disconnect's goodbye reads the qport and showpackets cvars */
	if (!qport)
	{
		Netchan_Init();
	}

	cls.netchan.remote_address.type = NA_IP;
	cls.state = ca_connected;
	cls.serverProtocol = PROTOCOL_VERSION;
}

int
stub_client_connected(void)
{
	return cls.state >= ca_connected;
}

/* One slot per entity number a message can name (MAX_CL_ENTNUM). */
centity_t *
CL_AllocEntity(int entnum)
{
	static centity_t ents[MAX_CL_ENTNUM + 1];

	cl_entities = ents;
	cl_numentities = MAX_CL_ENTNUM + 1;
	return (entnum >= 0 && entnum <= MAX_CL_ENTNUM) ? &ents[entnum] : NULL;
}

int CL_MaxClients(void) { return 1; }
int CL_PinsCapture(void) { return 0; }
/* a pin run, for the input gate's test (test_ingate.c); false otherwise */
int stub_pins_run;
qboolean CL_PinsRun(void) { return stub_pins_run ? true : false; }

/* What reaches the client's key and character entry points (test_ingate.c). */
stub_keys_t stub_keys;

/* The writer's key names (keybind.c, test_keybind.c): a printable
   character is itself, as in cl_keyboard.c; any other key, a gamepad
   one say (FIX383), a name config.cfg could write back. With
   stub_key_names the names are the real ones, which "bind" knows. */
qboolean stub_key_names;
char *kbd_Key_KeynumToString(int keynum);   /* cl_keyboard.c, in test_cbuf_lines.c */

char *
Key_KeynumToString(int keynum)
{
	static char name[16];

	if (stub_key_names)
	{
		return kbd_Key_KeynumToString(keynum);
	}

	if ((keynum > 32) && (keynum < 127))
	{
		name[0] = (char)keynum;
		name[1] = 0;
	}
	else
	{
		snprintf(name, sizeof(name), "KEY%d", keynum);
	}

	return name;
}

void (*stub_key_does)(int key);

void
Key_Event(int key, qboolean down, qboolean special)
{
	if (stub_keys.n < STUB_MAX_KEYS)
	{
		stub_keys.key[stub_keys.n] = key;
		stub_keys.down[stub_keys.n] = down;
	}

	(void)special;
	stub_keys.n++;

	if (down && stub_key_does)
	{
		stub_key_does(key);
	}
}

void
Char_Event(int key)
{
	stub_keys.chars++;
	stub_keys.last_char = key;

	if (stub_key_does)
	{
		stub_key_does(key);
	}
}

void
M_Menu_Main_f(void)
{
	stub_keys.menus++;
	stub_keys.menu_whose = Cbuf_ExecutingServerText();
}

/* empty, but for a test that sets it to stub_client_clear_state */
void (*stub_clear_state)(void);
void CL_ClearState(void) { if (stub_clear_state) stub_clear_state(); }
void CL_Stop_f(void) { }
qboolean cmds_CL_WriteConfiguration(void);  /* the real one (stub_client_cmds.c) */
qboolean (*stub_write_configuration)(void);
qboolean
CL_WriteConfiguration(void)
{
	if (stub_write_configuration)
	{
		return stub_write_configuration();
	}

	return stub_whole_client ? cmds_CL_WriteConfiguration() : true;
}

void CL_WriteDemoMessage(void) { }

/* What clientserver.c calls for Con_Print, Con_PrintReport, CL_Drop and CL_Shutdown (Makefile). */
qboolean stub_console_prints;
void
stub_print(char *text)
{
	if (stub_console_prints)
	{
		Con_Print(text);
	}
}
void
stub_print_report(char *text)
{
	if (stub_console_prints)
	{
		Con_PrintReport(text);
	}
}
qboolean stub_error_ends_connection;
void stub_error_shutdown(void) { }
void
stub_error_drop(void)
{
	if (stub_error_ends_connection)
	{
		CL_Drop();
	}
}
void CL_ParseStatusMessage(void) { stub_not_reachable("CL_ParseStatusMessage"); }
void CL_ParseInventory(void) { stub_not_reachable("CL_ParseInventory"); }
void CL_DrawInventory(void) { }
void In_FlushQueue(void) { }
void IN_Update(void) { }
int IN_TouchOverlay(touch_draw_t *list, int max, float *ppp) { return 0; }
void M_Draw(void) { }
int stub_covered;
void M_Covered(void) { stub_covered++; }
int stub_upscale_page;
qboolean M_UpscalePageShown(void) { return stub_upscale_page; }
qboolean stub_preview_shown;
qboolean M_PreviewShown(void) { return stub_preview_shown; }
void Con_CheckResize(void) { }
void Con_ClearNotify(void) { }
void Con_DrawConsole(float frac) { }
void Con_DrawNotify(void) { }
void SCR_PlayCinematic(char *name) { }
void SCR_StopCinematic(void) { }
qboolean SCR_DrawCinematic(void) { return false; }
void Controller_Rumble(const char *n, vec3_t s, qboolean p, unsigned int d, unsigned short int v) { }
void Haptic_Feedback(const char *n, int a, int b, int c, int d, int e, int f, int g, int h, float i) { }

/* ---- particles, temp entities, effects ---- */

void CL_AddDLights(void) { }
void CL_AddLightStyles(void) { }
void CL_AddMuzzleFlash(void) { stub_not_reachable("CL_AddMuzzleFlash"); }
void CL_AddMuzzleFlash2(void) { stub_not_reachable("CL_AddMuzzleFlash2"); }
void CL_AddParticles(void) { }
void CL_AddTEnts(void) { }
void CL_BfgParticles(entity_t *ent) { }
void CL_BlasterTrail(vec3_t s, vec3_t e) { }
void CL_BlasterTrail2(vec3_t s, vec3_t e) { }
void CL_DiminishingTrail(vec3_t s, vec3_t e, centity_t *o, int f) { stub_calls.trails++; }
void CL_EntityEvent(entity_state_t *ent) { stub_not_reachable("CL_EntityEvent"); }
void CL_FlagTrail(vec3_t s, vec3_t e, int c) { }
void CL_FlyEffect(centity_t *ent, vec3_t o) { }
void CL_IonripperTrail(vec3_t s, vec3_t e) { }
void CL_ParseTEnt(void) { stub_not_reachable("CL_ParseTEnt"); }
struct model_s *CL_PowerScreenModel(void) { return NULL; }
void CL_RegisterTEntSounds(void) { }
void CL_RocketTrail(vec3_t s, vec3_t e, centity_t *o) { stub_calls.trails++; }
void CL_SetLightstyle(int i) { stub_not_reachable("CL_SetLightstyle"); }
void CL_TagTrail(vec3_t s, vec3_t e, int c) { }
void CL_TeleporterParticles(entity_state_t *ent) { }
void CL_TrackerTrail(vec3_t s, vec3_t e, int c) { }
void CL_Tracker_Shell(vec3_t o) { }
void CL_TrapParticles(entity_t *ent) { }

/* ---- renderer ---- */

void
V_AddEntity(entity_t *ent)
{
	if (stub_calls.ents++ == 0 || ent->frame < stub_calls.min_ent_frame)
	{
		stub_calls.min_ent_frame = ent->frame;
	}

	if (stub_calls.watch_model && ((const void *)ent->model == stub_calls.watch_model))
	{
		stub_calls.watch_hits++;
	}

	if (ent->flags & RF_VIEWERMODEL)
	{
		stub_calls.viewer_ents++;
	}

	if (ent->flags & CL_RF_VIEWERBODY)
	{
		stub_calls.body_ents++;
	}
}
void CL_FixUpGender(void) { }
void IN_Move(usercmd_t *cmd) { }
void SCR_FinishCinematic(void) { }
void V_RenderView(float s) { }
void R_BeginFrame(float s) { stub_calls.begins++; }
void R_EndFrame(void) { stub_calls.ends++; }
qboolean R_EndWorldRenderpass(void) { return false; }
void R_RenderFrame(refdef_t *fd) { }
void R_SetPalette(const unsigned char *p) { }
void R_SetSky(const char *n, float r, vec3_t a) { }
struct model_s *R_RegisterModel(const char *n) { return NULL; }
struct image_s *R_RegisterSkin(const char *n) { return NULL; }
struct image_s *Draw_FindPic(const char *n) { return NULL; }
void Draw_Fill(int x, int y, int w, int h, int c) { }
void Draw_PicScaledCol(int x, int y, const char *p, float f, const float c[3]) { stub_calls.col_scale = f; }
void DrawAltStringScaled(int x, int y, const char *s, float f) { }
void DrawStringScaled(int x, int y, const char *s, float f) { stub_calls.strings++; }

/* ---- sound: the frontend sound.c is linked, the mixer is not ---- */

void OGG_Init(void) { }
void OGG_Shutdown(void) { }
void OGG_Stop(void) { }
void OGG_PlayTrack(const char *t, qboolean c, qboolean i) { }
void OGG_LoadAsWav(char *f, wavinfo_t *i, void **b) { }
stub_sound_t stub_sound;
qboolean SDL_BackendInit(void) { return stub_sound.on ? true : false; }
void SDL_BackendShutdown(void) { }

qboolean
SDL_Cache(sfx_t *s, wavinfo_t *i, byte *d, short v, int a, int b, int c, int e)
{
	stub_sound.tries++;

	if (!stub_sound.bytes || !S_CacheAdmit(s, stub_sound.bytes))
	{
		return false;
	}

	s->cache = Z_Malloc(sizeof(sfxcache_t));
	memset(s->cache, 0, sizeof(sfxcache_t));
	s->cache->bytes = stub_sound.bytes;
	s->cache->length = 1;
	s->cache->width = 1;
	s->cache->loopstart = -1;
	return true;
}

void SDL_ClearBuffer(void) { }
void SDL_RawSamples(int s, int r, int w, int c, const byte *d, float v) { }
void SDL_SoundInfo(void) { }
void SDL_Spatialize(channel_t *ch) { }
void SDL_Update(void) { }
