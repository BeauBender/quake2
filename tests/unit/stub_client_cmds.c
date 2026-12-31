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
 * condump and record as shipped (TASK301): cl_console.c and cl_main.c,
 * each included whole, for test_mkdir_nonfatal.c, test_cl_screen.c and,
 * with stub_client_local, test_cmd_playeronly.c.
 *
 * The other tests run against the stubs of what these two files define.
 * So that those tests keep them, the functions that stub_client_full.c
 * stubs get another name here. The variables need none: this file is
 * built with -fcommon (Makefile), so each one that cl_console.c or
 * cl_main.c shares with the stubs (cls, cl, con, the cvar pointers) is
 * the stubs' own.
 *
 * The functions stubbed below are called by parts of the two files that
 * no test runs but those of the job seam, which set stub_whole_client for
 * CL_Frame and CL_Shutdown; each fails any other test that calls it. Three
 * fail none: Draw_StretchPic, the console's background, records its
 * rectangle, and CL_ClearEffects and CL_ClearTEnts do nothing, for the real
 * CL_ClearState.
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"

#define Con_CheckResize cmds_Con_CheckResize
#define Con_ClearNotify cmds_Con_ClearNotify
#define Con_DrawConsole cmds_Con_DrawConsole
#define Con_DrawNotify cmds_Con_DrawNotify
#define DrawAltStringScaled cmds_DrawAltStringScaled
#define DrawStringScaled cmds_DrawStringScaled
#define CL_AllocEntity cmds_CL_AllocEntity
#define CL_ClearState cmds_CL_ClearState
#define CL_FixUpGender cmds_CL_FixUpGender
#define CL_MaxClients cmds_CL_MaxClients
#define CL_ParseStatusMessage cmds_CL_ParseStatusMessage
#define CL_Stop_f cmds_CL_Stop_f
#define CL_WriteConfiguration cmds_CL_WriteConfiguration
#define CL_WriteDemoMessage cmds_CL_WriteDemoMessage

#include "../../src/client/cl_console.c"
#include "../../src/client/cl_main.c"

/* condump comes from the real Con_Init; CL_Init starts the whole client,
   so record and stop are added here */
void
stub_client_cmds(void)
{
	Con_Init();
	Cmd_AddCommand("record", CL_Record_f);
	Cmd_AddCommand("stop", CL_Stop_f);
}

/* The real setenv command (FIX405), once. */
void
stub_client_setenv(void)
{
	if (!Cmd_Exists("setenv"))
	{
		Cmd_AddPlayerCommand("setenv", CL_Setenv_f, CL_SETENV_SERVER_REFUSAL);
	}
}

static void
Stub_SndRestart_f(void)
{
}

/* The client's own cvars and commands, registered as CL_Init has it done
   (FIX454): for a test in a child, the stubs' cvar pointers change. A new
   game directory queues snd_restart, and the suite has no sound to restart. */
void
stub_client_local(void)
{
	CL_InitLocal();
	Cmd_RemoveCommand("snd_restart");
	Cmd_AddCommand("snd_restart", Stub_SndRestart_f);
}

/* What CL_Frame does for the fixed values of a multiplayer game (TASK379). */
void
stub_client_cheats(void)
{
	CL_FixCvarCheats();
}

/* as in a program that has been in no such game yet */
void
stub_client_cheats_anew(void)
{
	numcheatvars = 0;
}

/* The real precache command (FIX263); the test removes it again. */
void
stub_client_precache(void)
{
	Cmd_AddCommand("precache", CL_Precache_f);
}

/* The real CL_ClearState (FIX267). The entities may be the stub's own array,
   which is not from the zone. */
void
stub_client_clear_state(void)
{
	cl_entities = NULL;
	cmds_CL_ClearState();
}

/* with a value, so not common: the linker warns about a common one this large */
char key_lines[NUM_KEY_LINES][MAXCMDLINE] = {{0}};
int edit_line, key_linepos;
char chat_buffer[MAXCMDLINE] = {0}; /* and the address sanitizer guards the bytes behind no common one (FIX567) */
int chat_bufferlen;
qboolean chat_team;
char vid_loaded_renderer[32];
cvar_t *cin_force43, *host_speeds, *log_stats;
FILE *log_stats_file;

int stub_whole_client;

/* the real one, of cl_keyboard.c (test_cbuf_lines.c), for the real
   CL_WriteConfiguration of test_config_kept.c, whose children call the real
   Key_Init first; those that set stub_whole_client do not, and save no keys */
void kbd_Key_WriteBindings(FILE *f);
void Key_WriteBindings(FILE *f) { if (!stub_whole_client) { kbd_Key_WriteBindings(f); } }

#define UNREACHED do { if (!stub_whole_client) { \
	t_fail(__FILE__, __LINE__, "%s is an empty stub and was called", __func__); } } while (0)

/* the real CL_ClearState calls these two */
void CL_ClearEffects(void) { }
void CL_ClearTEnts(void) { }
const char *CL_PinsReplayPath(void) { UNREACHED; return ""; }
qboolean CL_PinsReplayRequested(void) { UNREACHED; return false; }
void CL_RunDLights(void) { UNREACHED; }
void CL_RunLightStyles(void) { UNREACHED; }
void
Draw_StretchPic(int x, int y, int w, int h, const char *n)
{
	const int rect[4] = { x, y, w, h };

	memcpy(stub_calls.stretch, rect, sizeof(rect));
}

void IN_Init(void) { UNREACHED; }
void IN_Shutdown(void) { UNREACHED; }
void Key_ReadConsoleHistory(void) { UNREACHED; }
/* the real one, for the end of the engine (test_vid_start.c) */
void kbd_Key_WriteConsoleHistory(void);
void Key_WriteConsoleHistory(void) { UNREACHED; kbd_Key_WriteConsoleHistory(); }
void M_AddToServerList(netadr_t adr, char *info) { UNREACHED; }
void M_Free(void) { UNREACHED; }
void M_Init(void) { UNREACHED; }
void OGG_InitTrackList(void) { }	/* "music" of the options menu comes on (TASK384) */
void OGG_RecoverState(void) { UNREACHED; }
void OGG_SaveState(void) { UNREACHED; }
int OGG_Status(void) { UNREACHED; return 0; }
int SCR_CinematicEnd(void) { UNREACHED; return 0; }
void SCR_ResetCinematicEnd(void) { UNREACHED; }
void SCR_RunCinematic(void) { UNREACHED; }
void V_Init(void) { UNREACHED; }
void VID_CheckChanges(void) { UNREACHED; }
void VID_CloseReplay(void) { UNREACHED; }
void VID_Init(void) { UNREACHED; }
qboolean VID_OpenReplay(const char *path) { UNREACHED; return false; }
int VID_ReplayFrame(void) { UNREACHED; return 0; }
void VID_Shutdown(void) { UNREACHED; }
