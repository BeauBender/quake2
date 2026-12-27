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
 * TASK382: Metal is the only renderer. When it does not start the engine
 * ends, after one attempt, and says why: in its log, on stderr and in a
 * box. The engine's own VID_LoadRenderer and VID_CheckChanges run here,
 * cut out of vid.c (vid_start.inc, see the Makefile), with a library that
 * the tests make. The rest of vid.c needs SDL.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"

qboolean CL_ConfigMayBeWritten(void);	/* cl_main.c, in stub_client_cmds.c */

/* what is wrong with ref_metal */
typedef enum { VS_MISSING, VS_NOT_LOADED, VS_OLD_API, VS_OLD_SDL, VS_NO_START, VS_SILENT, VS_GOOD } vs_fault_t;

static vs_fault_t vs_fault, vs_mylib;	/* and with a library of the player's */
static refimport_t vs_ri;
static int vs_tries;	/* the libraries that were looked for */
static qboolean vs_ran;	/* the client had started */
static qboolean vs_first;	/* nobody has registered r_mode yet, which a renderer does */

static vs_fault_t
vs_now(void)
{
	return !strcmp(Cvar_VariableString("vid_renderer"), "metal") ? vs_fault : vs_mylib;
}

static void
vs_print(int level, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vs_ri.Com_VPrintf(level, fmt, ap);
	va_end(ap);
}

static qboolean
vs_init(void)
{
	vs_print(PRINT_ALL, "Refresh: a test\n");
	vs_ri.Cvar_Get("r_mode", "4", CVAR_ARCHIVE);	/* as Metal does */
	if (vs_now() == VS_NO_START)
	{
		vs_print(PRINT_ALL, "Metal did not start: this Mac has no Metal device\n");
		vs_print(PRINT_DEVELOPER, "a line for a developer\n");
	}
	else if (vs_now() == VS_SILENT)
	{
		return false;
	}
	if (vs_now() == VS_NO_START)
	{
		/* as Metal tries the mode that ran before, and the client a window */
		Cvar_SetValueByRenderer("r_mode", 4);
		Cvar_SetValueByRenderer("vid_fullscreen", 0);
		Cvar_SetValueByRenderer("vid_rate", -1);
		return false;
	}
	return true;
}

static void vs_nothing(void) { }

static refexport_t
vs_api(refimport_t ri)
{
	refexport_t r;

	memset(&r, 0, sizeof(r));
	vs_ri = ri;
	r.api_version = API_VERSION - (vs_now() == VS_OLD_API);
	r.framework_version = 3 - (vs_now() == VS_OLD_SDL);
	r.Init = vs_init;
	r.Shutdown = vs_nothing;
	return r;
}

static qboolean
vs_has(const char *renderer)
{
	vs_tries++;
	return vs_now() != VS_MISSING;
}

static void *
vs_library(const char *path, const char *sym, void **handle)
{
	return (vs_now() == VS_NOT_LOADED) ? NULL : (void *)vs_api;
}

static void
vs_box(const char *text)
{
	Com_Printf("\nbox<%s>\n", text);
}

/* the engine ends: whether CL_Shutdown, which the Sys_Error of this build does not call, would write config.cfg on the way */
static void
vs_ends(void)
{
	Com_Printf("\ntries %d, config.cfg %s\n", vs_tries, CL_ConfigMayBeWritten() ? "written" : "kept");
	Com_Printf("mode %s, fullscreen %s, rate %s\n", Cvar_VariableString("r_mode"), Cvar_VariableString("vid_fullscreen"),
		Cvar_VariableString("vid_rate"));
}

/* what the engine lends a renderer, and this one never calls */
int GLimp_InitGraphics(int fullscreen, int *pwidth, int *pheight) { return 0; }
qboolean GLimp_GetDesktopMode(int *pwidth, int *pheight) { return false; }
qboolean VID_GetModeInfo(int *width, int *height, int mode) { return false; }
void VID_WriteScreenshot(int width, int height, int comp, const void *data) { }
void VID_RequestRestart(ref_restart_t rs) { }

static refexport_t vs_re;
static qboolean vs_active;
static void *reflib_handle;
static ref_restart_t restart_state;
static const char *lib_ext = "dylib";

#define re vs_re
#define ref_active vs_active
#define VID_HasRenderer vs_has
#define VID_CheckChanges vs_check_changes
#define VID_FatalBox vs_box
#define VID_GetRendererLibPath(r, p, n) Q_strlcpy(p, r, n)
#define Sys_LoadLibrary vs_library
#define Sys_FreeLibrary(h)
#define GLimp_ShutdownGraphics()
#define GLimp_GetFrameworkVersion() 3
#define VID_StartRecord()
#define VID_RecordCvars()
#define VID_MenuRestarted()
#define RefRec_Recording() false
#define RefRec_StopRecord()
#define CL_ClearTEntModels()
#define Key_MarkAllUp()
#define Com_Error(...) (vs_ends(), Com_Error(__VA_ARGS__))
#include "vid_start.inc"

static void
vs_start(const char *renderer)
{
	stub_client_cvars();
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", "metal", CVAR_ARCHIVE);
	Cvar_Get("vid_rate", "-1", CVAR_ARCHIVE);	/* as GLimp_Init */
	Cvar_Set("vid_renderer", renderer);
	cls.state = vs_ran ? ca_disconnected : ca_uninitialized;
	if (vs_ran)
	{
		/* a game runs, with the renderer in order until now */
		const vs_fault_t fault = vs_fault;

		vs_fault = VS_GOOD;
		restart_state = RESTART_FULL;
		VID_CheckChanges();
		vs_fault = fault;
	}
	else
	{
		vid_loaded_renderer[0] = '\0';
	}
	/* what the player asks for now */
	if (!vs_first)
	{
		Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
		Cvar_Set("r_mode", "6");
	}
	Cvar_Set("vid_fullscreen", "1");
	Cvar_Set("vid_rate", "60");
	vs_tries = 0;
	restart_state = RESTART_FULL;
	VID_CheckChanges();
}

static void
VsMetal(void *arg)
{
	vs_start("metal");
}

static void
VsMylib(void *arg)
{
	vs_start("mylib");
}

#define VS_ENDS "Quake II cannot start its graphics and has to end.\n"

/* whatever is wrong with Metal, as the engine starts and in a running game: one attempt, the reason in the log, in the box
   and on stderr, and an engine that has not read its settings yet does not write them */
TEST(vid_start_without_metal_ends_with_the_reason)
{
	static const struct { vs_fault_t fault; const char *why; } cases[] = {
		{ VS_MISSING, "ref_metal.dylib cannot be found" },
		{ VS_NOT_LOADED, "ref_metal.dylib cannot be loaded" },
		{ VS_OLD_API, "ref_metal.dylib is of another version of the game" },
		{ VS_OLD_SDL, "ref_metal.dylib is of another version of SDL" },
		{ VS_NO_START, "Metal did not start: this Mac has no Metal device" },
		{ VS_SILENT, "Refresh: a test" },
	};
	char out[16384], text[256];

	for (int c = 0; c < 2 * (int)ARRLEN(cases); c++)
	{
		vs_fault = cases[c / 2].fault;
		vs_ran = c & 1;
		snprintf(text, sizeof(text), VS_ENDS "metal: %s\n", cases[c / 2].why);
		T_CHECK(t_expect_exit(VsMetal, NULL, out, sizeof(out)) > 0);
		T_CHECK(strstr(out, va("\n%s\nbox<", text)) != NULL);	/* the log */
		T_CHECK(strstr(out, va("box<%s>", text)) != NULL);
		T_CHECK(strstr(out, va("Error: %s", text)) != NULL);
		T_CHECK(strstr(out, va("\ntries 1, config.cfg %s\nmode 6, fullscreen 1, rate 60\n", vs_ran ? "written" : "kept")) != NULL);
	}
	vs_ran = false;
}

/* a library of the player's own that does not start gives way to Metal, once; when Metal does not start either both
   reasons are there. No other name is tried, not the one that ran before */
TEST(vid_start_mylib_gives_way_to_metal_once)
{
	char out[16384];

	vs_mylib = VS_MISSING;
	vs_fault = VS_NO_START;
	T_CHECK(t_expect_exit(VsMylib, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "box<" VS_ENDS "mylib: ref_mylib.dylib cannot be found\n"
			"metal: Metal did not start: this Mac has no Metal device\n>") != NULL);
	T_CHECK(strstr(out, "\ntries 2, config.cfg kept\n") != NULL);

	/* Metal gets the mode that the player asked for, and not the one that mylib tried */
	vs_mylib = VS_NO_START;
	vs_fault = VS_GOOD;
	vs_start("mylib");
	T_EQ_INT(vs_tries, 2);
	T_EQ_STR(va("%s %s %s", Cvar_VariableString("r_mode"), Cvar_VariableString("vid_fullscreen"),
		Cvar_VariableString("vid_rate")), "6 1 60");
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(Cvar_VariableString("vid_renderer"), "metal");
	VID_CheckChanges();	/* and nothing more is asked for */
	T_EQ_INT(vs_tries, 2);

	/* the one that ran before is no second way out */
	vs_mylib = VS_GOOD;
	vs_ran = true;
	vs_fault = VS_NO_START;
	T_CHECK(t_expect_exit(VsMetal, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\ntries 1, config.cfg written\n") != NULL);
	vs_ran = false;
}

/* a start with no r_mode in any configuration, in a process where nobody has registered it */
static void
VsFirstStart(void *arg)
{
	for (cvar_t **at = &cvar_vars; *at; at = &(*at)->next)
	{
		if (!strcmp((*at)->name, "r_mode"))
		{
			*at = (*at)->next;
			break;
		}
	}
	T_REQUIRE(!Cvar_Exists("r_mode"));
	vs_first = true;
	vs_start("mylib");
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(Cvar_VariableString("r_mode"), "4");
	T_CHECK(Cvar_FindVar("r_mode")->flags & CVAR_ARCHIVE);
	T_EQ_STR(va("%s %s", Cvar_VariableString("vid_fullscreen"), Cvar_VariableString("vid_rate")), "1 60");
}

/* the first start of all, with a library of the player's own that is not there, or that starts and gives up: Metal has its
   own default for the mode, and that is what config.cfg gets */
TEST(vid_start_the_first_one_after_mylib_has_the_default_mode)
{
	static const vs_fault_t faults[] = { VS_MISSING, VS_NOT_LOADED, VS_OLD_API, VS_NO_START };
	char out[16384];

	vs_fault = VS_GOOD;
	for (int i = 0; i < (int)ARRLEN(faults); i++)
	{
		vs_mylib = faults[i];
		if (t_expect_exit(VsFirstStart, NULL, out, sizeof(out)))
		{
			t_fail(__FILE__, __LINE__, "mylib with fault %d: %s", (int)faults[i], out);
		}
	}
}

/* a server set the mode, fullscreen or the rate before a library that writes all three on its way gives way to Metal: the
   value is back and still the server's, so config.cfg does not get it as the player's */
static void
VsServers(void *arg)
{
	const char *const name = arg;

	stub_client_cvars();
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	Cvar_Get("vid_rate", "-1", CVAR_ARCHIVE);
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", "metal", CVAR_ARCHIVE);
	Cbuf_AddText("set r_mode 6\nset vid_fullscreen 1\nset vid_rate 60\nset vid_renderer mylib\n");
	Cbuf_Execute();
	Cbuf_AddServerText(va("set %s 2\n", name));
	Cbuf_Execute();
	T_EQ_INT(Cvar_ServerWrote(name), TEXT_SERVER);
	cls.state = ca_disconnected;
	vs_mylib = VS_NO_START;
	vs_fault = VS_GOOD;
	restart_state = RESTART_FULL;
	VID_CheckChanges();
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(Cvar_VariableString(name), "2");
	T_EQ_INT(Cvar_ServerWrote(name), TEXT_SERVER);
}

TEST(vid_start_a_servers_mode_stays_the_servers)
{
	static char *const names[] = { "r_mode", "vid_fullscreen", "vid_rate" };
	char out[16384];

	for (int i = 0; i < (int)ARRLEN(names); i++)
	{
		if (t_expect_exit(VsServers, names[i], out, sizeof(out)))
		{
			t_fail(__FILE__, __LINE__, "%s: %s", names[i], out);
		}
	}
}

/* and the value that the player had before the server's is still known (TASK379) */
static void
VsOwn(void *arg)
{
	const char *const *const own = arg;

	VsServers((void *)own[0]);
	T_EQ_STR(Cvar_ServerReplaced(own[0]), own[1]);
}

TEST(vid_start_the_players_mode_stays_under_a_servers)
{
	static const char *const own[][2] = { { "r_mode", "6" }, { "vid_fullscreen", "1" }, { "vid_rate", "60" } };
	char out[16384];

	for (int i = 0; i < (int)ARRLEN(own); i++)
	{
		if (t_expect_exit(VsOwn, (void *)own[i], out, sizeof(out)))
		{
			t_fail(__FILE__, __LINE__, "%s: %s", own[i][0], out);
		}
	}
}

/* the player's own renderer, and a server's over it that is gone or does not start: Metal takes the place of the server's
   name, and the own one is still known under it (FIX541) */
static void
VsOwnRenderer(void *arg)
{
	stub_client_cvars();
	Cvar_Get("r_mode", "4", CVAR_ARCHIVE);
	Cvar_Get("vid_rate", "-1", CVAR_ARCHIVE);
	vid_fullscreen = Cvar_Get("vid_fullscreen", "0", CVAR_ARCHIVE);
	vid_renderer = Cvar_Get("vid_renderer", "metal", CVAR_ARCHIVE);
	Cbuf_AddText("set vid_renderer mine\n");
	Cbuf_Execute();
	Cbuf_AddServerText(va("set vid_renderer %s\n", (const char *)arg));
	Cbuf_Execute();
	cls.state = ca_disconnected;
	vs_mylib = VS_NO_START;
	vs_fault = VS_GOOD;
	restart_state = RESTART_FULL;
	VID_CheckChanges();
	T_EQ_STR(vid_loaded_renderer, "metal");
	T_EQ_STR(vid_renderer->string, "metal");
	T_EQ_INT(Cvar_ServerWrote("vid_renderer"), TEXT_SERVER);
	T_EQ_STR(Cvar_ServerReplaced("vid_renderer"), "mine");
}

TEST(vid_start_the_players_renderer_stays_under_a_servers)
{
	static char *const names[] = { "gl1", "gl3", "soft", "mylib" };	/* removed, and one that does not start */
	char out[16384];

	for (int i = 0; i < (int)ARRLEN(names); i++)
	{
		if (t_expect_exit(VsOwnRenderer, names[i], out, sizeof(out)))
		{
			t_fail(__FILE__, __LINE__, "%s: %s", names[i], out);
		}
	}
}

extern char key_lines[NUM_KEY_LINES][MAXCMDLINE];	/* cl_keyboard.c, in stub_client_cmds.c */
extern char fs_gamedir[];	/* src/common/filesystem.c */

/* the engine ends, the real CL_Shutdown: as the client starts, or with a client that ran */
static void
VsShutdown(void *state)
{
	stub_whole_client = 1;
	stub_client_cvars();
	Com_sprintf(fs_gamedir, MAX_OSPATH, "%s/vs_ends", t_tmpdir());
	cl_entities = NULL;	/* the stub's table, which CL_Shutdown would free */
	memset(key_lines, 0, sizeof(key_lines));
	Q_strlcpy(key_lines[0], "]of this run", sizeof(key_lines[0]));
	cls.state = *(const connstate_t *)state;
	CL_Shutdown();
}

/* a failed first start ends before the configuration and the console's history are read, and leaves both files as they are */
TEST(vid_start_a_failed_first_one_keeps_the_console_history)
{
	static connstate_t states[] = { ca_uninitialized, ca_disconnected };
	static const char *const want[] = { "]of the last run\n", "]of this run\n" };
	char path[MAX_OSPATH], out[8192], text[64];

	Com_sprintf(path, sizeof(path), "%sconsole_history.txt", Sys_GetBinaryDir());
	t_write_file("vs_ends/.keep", "", 0);
	for (int i = 0; i < (int)ARRLEN(states); i++)
	{
		FILE *f = fopen(path, "w");
		size_t n;

		T_REQUIRE(f != NULL);
		fputs(want[0], f);
		fclose(f);
		T_EQ_INT(t_expect_exit(VsShutdown, &states[i], out, sizeof(out)), 0);
		f = fopen(path, "r");
		T_REQUIRE(f != NULL);
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
		text[n] = '\0';
		T_EQ_STR(text, want[i]);
		T_EQ_INT(access(va("%s/vs_ends/config.cfg", t_tmpdir()), F_OK) == 0, i);
	}
	remove(path);
}

/* where a static build goes at once, a pin run too */
static void
VsNoRenderer(void *why)
{
	VID_NoRenderer(why ? why : "metal: why\n");
}

/* a name or a reason may end inside a character, and the system shows no box for a text that is no UTF-8, but ends the
   program: the text is ASCII */
TEST(vid_start_the_text_of_the_box_is_ascii)
{
	static char why[] = "myl\xc3: caf\xc3\xa9\nmetal: a line ~ \xe2\x82\n";
	char out[16384];

	T_CHECK(t_expect_exit(VsNoRenderer, why, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "box<" VS_ENDS "myl?: caf??\nmetal: a line ~ ??\n>") != NULL);
}

/* nobody reads the box of a pin run: it ends without one, whichever renderer it asked for */
TEST(vid_start_a_pin_run_shows_no_box)
{
	char out[16384];

	stub_pins_run = 1;
	vs_fault = VS_NO_START;
	T_CHECK(t_expect_exit(VsMetal, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "pins: renderer metal failed to load, no fallback while capturing") != NULL);
	T_CHECK(strstr(out, "box<") == NULL);
	vs_mylib = VS_MISSING;
	T_CHECK(t_expect_exit(VsMylib, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\ntries 1, config.cfg kept\n") != NULL);
	T_CHECK(strstr(out, "box<") == NULL);
	T_CHECK(t_expect_exit(VsNoRenderer, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "\n" VS_ENDS "metal: why\n") != NULL);
	T_CHECK(strstr(out, "box<") == NULL);
	stub_pins_run = 0;
	T_CHECK(t_expect_exit(VsNoRenderer, NULL, out, sizeof(out)) > 0);
	T_CHECK(strstr(out, "box<" VS_ENDS "metal: why\n>") != NULL);
}
