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
 * What the client stubs in stub_client_full.c record, and the one call
 * that gives their cvars a value.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_STUB_CLIENT_H
#define YQ2_TESTS_UNIT_STUB_CLIENT_H

#define STUB_MAX_TILES 8

typedef struct
{
	int lights;       /* V_AddLight calls */
	float last_light; /* the intensity of the last one */
	int chars;        /* Draw_CharScaled calls */
	int pics;         /* Draw_PicScaled calls */
	int strings;      /* DrawStringScaled calls */
	float col_scale;  /* the scale of the last Draw_PicScaledCol */
	int begins;       /* R_BeginFrame calls */
	int ends;         /* R_EndFrame calls */
	int ents;         /* V_AddEntity calls */
	int viewer_ents;  /* of them, the ones flagged RF_VIEWERMODEL (the player's own never; one that a server flags is) */
	int body_ents;    /* of them, the ones with the client's mark on its own body (CL_RF_VIEWERBODY): none, ever */
	int trails;       /* CL_RocketTrail and CL_DiminishingTrail calls */
	int min_ent_frame; /* the lowest frame of them */
	const void *watch_model; /* set by a test after clearing the record */
	int watch_hits;    /* V_AddEntity calls whose model is watch_model */
	int tiles;         /* Draw_TileClear calls */
	int tile[STUB_MAX_TILES][4]; /* the x, y, w and h of the first ones */
	int stretch[4];    /* the x, y, w and h of the last Draw_StretchPic */
} stub_calls_t;

extern stub_calls_t stub_calls;

/* Where Draw_CharScaled writes its characters, each row after a newline; NULL: nowhere. */
extern char *stub_drawn;
extern size_t stub_drawn_size;
/* and the x of each character of the last row */
#define STUB_MAX_ROW 1100
extern int stub_drawn_x[STUB_MAX_ROW];

/* True, in a forked child after stub_client_cmds(): what the engine prints goes
   to the real console too (test_con_notify.c). */
extern qboolean stub_console_prints;

/* what M_PreviewShown says: a Video page has the view undimmed beside it */
extern qboolean stub_preview_shown;
/* what M_UpscalePageShown says: the menu's upscale progress page is drawn */
extern int stub_upscale_page;

/* The calls of Key_Event and Char_Event, in order (test_ingate.c). */
#define STUB_MAX_KEYS 16

typedef struct
{
	int n;                    /* Key_Event calls */
	int key[STUB_MAX_KEYS];   /* their keys */
	int down[STUB_MAX_KEYS];  /* and down flags */
	int chars;                /* Char_Event calls */
	int last_char;            /* the last character */
	int menus;                /* M_Menu_Main_f calls */
	int menu_whose;           /* and whose line ran in the last one */
} stub_keys_t;

extern stub_keys_t stub_keys;

extern int stub_covered;	/* M_Covered calls */

/* What the two do with a key beside counting it, NULL for nothing. */
extern void (*stub_key_does)(int key);

/* What the CL_PinsRun stub returns: false but in the input gate's test. */
extern int stub_pins_run;

/* The SDL_BackendInit and SDL_Cache stubs. All zero, the default: no
   backend, and every sound is refused, as an unusable one is. With `on`
   S_Init starts, and SDL_Cache counts `bytes` against the bound of the
   sound cache as the real one does, but allocates no samples
   (test_wave.c, FIX410). */
typedef struct
{
	int on;
	int bytes; /* the size of every sound; 0: the sound is unusable */
	int tries; /* SDL_Cache calls */
} stub_sound_t;

extern stub_sound_t stub_sound;

/* What CL_Disconnect's CL_WriteConfiguration does: nothing without one. */
extern qboolean (*stub_write_configuration)(void);
extern qboolean stub_key_names;

/* True, in a forked child: Com_Error ends the connection with the real CL_Drop,
   as in the client program (FIX518). Else only the server that runs here ends,
   as in q2ded. */
extern qboolean stub_error_ends_connection;

/* Creates the cvar pointers cl_*.c read without checking for NULL. */
void stub_client_cvars(void);

/* Adds the real condump, record and stop commands (stub_client_cmds.c).
   For a forked child: the suite's own commands stay as they are. */
void stub_client_cmds(void);

/* 1, in a forked child: CL_Frame and CL_Shutdown run (test_upscale_cmd.c), the
   stubs in stub_client_cmds.c that they call do nothing, and CL_Disconnect and
   a change of game write the real config.cfg (test_optimize.c). */
extern int stub_whole_client;

/* Adds the real setenv command if it is not there (stub_client_cmds.c). */
void stub_client_setenv(void);

/* The client's own cvars and commands, for a test in a child (FIX454). */
void stub_client_local(void);
void stub_client_cheats(void);
void stub_client_cheats_anew(void);

/* Adds the real precache command (stub_client_cmds.c); the test removes it. */
void stub_client_precache(void);

/* What CL_ClearState calls: NULL, nothing, but in a test that sets it to
   the real one, which stub_client_clear_state calls (stub_client_cmds.c). */
extern void (*stub_clear_state)(void);
void stub_client_clear_state(void);

/* A client connected to a remote server, for a file that cannot include
   client.h (server.h has its own client_state_t): an IP address with no
   open socket, so CL_Disconnect's goodbye sends nothing. */
void stub_client_connect(void);
int stub_client_connected(void);  /* cls.state >= ca_connected */

#endif
