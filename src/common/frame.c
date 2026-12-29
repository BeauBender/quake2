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
 * Platform independent initialization, main loop and frame handling.
 *
 * =======================================================================
 */

#include "header/common.h"
#include <setjmp.h>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

cvar_t *developer;
cvar_t *modder;
cvar_t *timescale;
cvar_t *fixedtime;
cvar_t *cl_maxfps;
cvar_t *dedicated;

extern cvar_t *color_terminal;
extern cvar_t *logfile_active;
extern int cmd_wait; /* a wait runs since then, src/common/cmdparser.c */
extern jmp_buf abortframe; /* an ERR_DROP occured, exit the entire frame */

#ifndef DEDICATED_ONLY
FILE *log_stats_file;
cvar_t *busywait;
cvar_t *cl_async;
cvar_t *cl_timedemo;
cvar_t *vid_maxfps;
cvar_t *host_speeds;
cvar_t *log_stats;
cvar_t *showtrace;
#endif

// Forward declarations
#ifndef DEDICATED_ONLY
float GLimp_GetRefreshRate(void);
qboolean R_IsVSyncActive(void);
#endif

/* host_speeds times */
int time_before_game;
int time_after_game;
int time_before_ref;
int time_after_ref;

// Used in the network- and input paths.
int curtime;

#ifndef DEDICATED_ONLY
void Key_Init(void);
void CL_PinsLatch(void);
qboolean CL_PinsRun(void);
void CL_ConfigNotice(void);
void Key_DefaultPadBinds(void);
qboolean CL_PinsReplaying(void);
void CL_PinsReplay(void);
void Key_Shutdown(void);
void SCR_EndLoadingPlaque(void);
#endif

// Is the game portable?
qboolean is_portable;

// Game given by user
char userGivenGame[MAX_QPATH];

// Game should quit next frame.
// Hack for the signal handlers.
qboolean quitnextframe;

#ifndef DEDICATED_ONLY
#ifdef SDL_CPUPauseInstruction
#  define Sys_CpuPause() SDL_CPUPauseInstruction()
#else
static YQ2_ATTR_INLINE void Sys_CpuPause(void)
{
#if defined(__GNUC__)
#if (__i386 || __x86_64__)
	asm volatile("pause");
#elif defined(__aarch64__) || (defined(__ARM_ARCH) && __ARM_ARCH >= 7) || defined(__ARM_ARCH_6K__)
	asm volatile("yield");
#elif defined(__powerpc__) || defined(__powerpc64__)
	asm volatile("or 27,27,27");
#elif defined(__riscv) && __riscv_xlen == 64
	asm volatile(".insn i 0x0F, 0, x0, x0, 0x010");
#endif
#elif defined(_MSC_VER)
#if defined(_M_IX86) || defined(_M_X64)
	_mm_pause();
#elif defined(_M_ARM) || defined(_M_ARM64)
	__yield();
#endif
#endif
}
#endif
#endif

static void Qcommon_Frame(int usec);

// ----

static void
Qcommon_Buildstring(void)
{
	int i;
	size_t verLen;
	const char* versionString;


	versionString = va(DISPLAYNAME " v%s (" DISPLAYCREDIT ")", APPVERSION);
	verLen = strlen(versionString);

	printf("\n%s\n", versionString);

	for( i = 0; i < verLen; ++i)
	{
		printf("=");
	}

	printf("\n");


#ifndef DEDICATED_ONLY
	printf("Client build options:\n");

#ifdef SYSTEMWIDE
	printf(" + Systemwide installation\n");
#else
	printf(" - Systemwide installation\n");
#endif
#endif

#if defined(__APPLE__)
	/* no XDG directories: Sys_GetHomeDir */
#elif defined(USE_XDG)
	printf(" + XDG directory support\n");
#else
	printf(" - XDG directory support\n");
#endif

	printf("Platform: %s\n", YQ2OSTYPE);
	printf("Architecture: %s\n", YQ2ARCH);
}

static void
Qcommon_Mainloop(void)
{
	long long newtime;
	long long oldtime = Sys_Microseconds();

	/* The mainloop. The legend. */
	while (1)
	{
#ifndef DEDICATED_ONLY
		if (!cl_timedemo->value)
		{
			// Throttle the game a little bit.
			if (busywait->value)
			{
				long long spintime = Sys_Microseconds();

				while (1)
				{
					/* Give the CPU a hint that this is a very tight
					   spinloop. One PAUSE instruction each loop is
					   enough to reduce power consumption and head
					   dispersion a lot, it's 95°C against 67°C on
					   a Kaby Lake laptop. */
					Sys_CpuPause();

					if (Sys_Microseconds() - spintime >= 5)
					{
						break;
					}
				}
			}
			else
			{
				Sys_Nanosleep(5000);
			}
		}
#else
		Sys_Nanosleep(850000);
#endif

		newtime = Sys_Microseconds();

		// Save global time for network- and input code.
		curtime = (int)(newtime / 1000ll);

		Cbuf_NewFrame();

#if defined(__APPLE__) && defined(__OBJC__)
		/* The macOS client (its C files are compiled as
		   Objective-C there) has no Cocoa run loop of its own
		   to drain the main thread's autorelease pool, so each
		   frame gets one. Without it every window ever opened
		   kept its metal view and CAMetalLayer (FIX41). An
		   ERR_DROP longjmp lands inside Qcommon_Frame. */
		@autoreleasepool
		{
			Qcommon_Frame(newtime - oldtime);
		}
#else
		Qcommon_Frame(newtime - oldtime);
#endif
		oldtime = newtime;
	}
}

/*
 * The rule (FIX491): the engine writes config.cfg only when, since the
 * file was last asked for, put there or changed, every line of it has
 * run, or when there is no file. A load asks for it twice: when it is
 * queued, and when it starts to run and puts the defaults in force. An
 * empty file is none, and what the engine wrote needs no load.
 *
 * config_loaded is the game directory whose file is loaded, config_sum
 * is what that file held. Two things set the name: the end of the file
 * in the command buffer, and a write that has happened. A load clears
 * it, both times, and so does the player's own exec of the file. A file
 * that somebody else put there or changed has another sum.
 */
static char config_loaded[MAX_OSPATH];
static unsigned config_sum;
static qboolean config_said; /* the console said that the file is kept */

/*
 * Whether the config.cfg of the game directory holds just text. That is
 * what exec has read: a file, up to a zero byte if it has one, and a line
 * end (Cmd_Exec_f). One zero byte behind the last line hides nothing. The
 * file is another one than exec's when it cannot be opened, or when a pak
 * has one in front of it.
 */
static qboolean
Qcommon_ConfigIs(const char *text)
{
	char path[MAX_OSPATH];
	qboolean is;
	FILE *f;
	int c = 0;

	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = Q_fopen(path, "rb");

	if (!f)
	{
		return false;
	}

	while (*text && (c = getc(f)) == (byte)*text)
	{
		text++;
	}

	if (*text)
	{
		is = (c == EOF) && !strcmp(text, "\n");
	}
	else
	{
		is = (c == '\n') && (getc(f) == '\0') && (getc(f) == EOF);
	}

	/* a read that fails gives EOF too */
	is = is && !ferror(f);
	fclose(f);

	return is;
}

/*
 * A sum of what the config.cfg of the game directory holds (FNV-1a). A
 * read that fails ends early, and gives another one.
 */
static unsigned
Qcommon_ConfigSum(void)
{
	char path[MAX_OSPATH];
	unsigned sum = 2166136261u;
	FILE *f;
	int c;

	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());
	f = Q_fopen(path, "rb");

	if (f)
	{
		while ((c = getc(f)) != EOF)
		{
			sum = (sum ^ c) * 16777619u;
		}

		fclose(f);
	}

	return sum;
}

/*
 * From here on the engine's settings are not those of config.cfg.
 */
void
Qcommon_ConfigNotLoaded(void)
{
	config_loaded[0] = '\0';
}

/*
 * The player's exec has read text. True when that is the config.cfg of
 * the game directory, which counts as loaded when all of it has run, and
 * not before, whether or not there is room for it.
 */
qboolean
Qcommon_ConfigAsked(const char *text)
{
	/* before the comparison: what changes behind it is found */
	unsigned sum = Qcommon_ConfigSum();

	if (!Qcommon_ConfigIs(text))
	{
		return false;
	}

	Qcommon_ConfigNotLoaded();
	Cbuf_ForgetConfig();
	config_sum = sum;

	return true;
}

/*
 * Cbuf_Execute has reached the end of the game directory's config.cfg.
 */
void
Qcommon_ConfigLoaded(void)
{
	Q_strlcpy(config_loaded, FS_Gamedir(), sizeof(config_loaded));
	config_said = false;
}

/*
 * The engine has written its settings to config.cfg.
 */
void
Qcommon_ConfigWritten(void)
{
	config_sum = Qcommon_ConfigSum();
	Qcommon_ConfigLoaded();
}

/*
 * False while the game directory has a config.cfg that was not loaded
 * whole, or was changed since, whatever the reason was: a write would
 * replace the player's settings by others. The console says so once,
 * until the file is loaded or another load is queued. An empty file has
 * nothing to lose. Asking changes nothing but that.
 */
qboolean
Qcommon_ConfigMayBeWritten(void)
{
	char path[MAX_OSPATH];

	Com_sprintf(path, sizeof(path), "%s/config.cfg", FS_Gamedir());

	if (!Sys_IsFile(path) || Qcommon_ConfigIs("\n") ||
		(!strcmp(config_loaded, FS_Gamedir()) && Qcommon_ConfigSum() == config_sum))
	{
		return true;
	}

	if (!config_said)
	{
		config_said = true;
		Com_Printf("%s holds settings that this session has not loaded. The file is kept as it is, and this session's settings are not saved. To use the file's settings, type \"exec config.cfg\" in the console. To save this session's instead, move the file away.\n",
				path);
	}

	return false;
}

/* A load that an error put off until the next frame, and whose it is */
static qboolean config_due;
static int config_due_held;

/* A client's first start, on every platform, and the unit tests, which build
   no client. */
#if defined(YQ2_UNIT_TESTS) || !defined(DEDICATED_ONLY)
#define FIRST_START
#endif

#ifdef FIRST_START
qboolean KeyPreset_WalksWasd(void);

/*
 * Whether dir, a directory the game writes in, has a config.cfg with
 * something in it. One that cannot be read may have.
 */
static qboolean
Qcommon_HasSaved(const char *dir)
{
	char path[MAX_OSPATH];
	qboolean has;
	FILE *f;

	if (snprintf(path, sizeof(path), "%s/config.cfg", dir) >= (int)sizeof(path) || !Sys_IsFile(path))
	{
		return false;
	}

	f = Q_fopen(path, "rb");

	if (!f)
	{
		return true;
	}

	has = (getc(f) != EOF) || ferror(f);
	fclose(f);

	return has;
}

/*
 * The one decision about a start without saved settings (TASK394, TASK400):
 * Qcommon_LoadConfigs has what follows from it. Settings are saved when the
 * game's own folder has a config.cfg: of the mod that starts, or of the
 * game without one. A config.cfg beside the game data is no such file: the
 * old Quake II left one in almost every folder that a player can choose,
 * with a mode for a screen of its time. A yq2.cfg, which a player puts
 * there by hand, is a choice, and gets what it always got.
 */
static qboolean
Qcommon_FirstStart(void)
{
	/* Where the game writes, as FS_BuildRawPath has it. Not FS_Gamedir()
	   and "..": the folder of a mod may be a link to another place. */
	const char *root = is_portable ? NULL : Sys_GetHomeDir();

	if (!root)
	{
		root = Sys_GetBinaryDir();
	}

	return !Cvar_VariableValue("dedicated") && !Qcommon_HasSaved(FS_Gamedir()) &&
		!Qcommon_HasSaved(va("%s/%s", root, BASEDIRNAME)) &&
		FS_LoadFile("yq2.cfg", NULL) < 0;
}

/*
 * Whether a first start fills the screen at the display's own size: that of
 * the Mac app does, but for a command line that names the mode or the
 * window. The unit tests are a Mac's.
 */
static qboolean
Qcommon_FirstStartFillsScreen(void)
{
#if defined(YQ2_UNIT_TESTS) || (defined(TARGET_OS_OSX) && TARGET_OS_OSX)
	int i;

	for (i = 1; i + 1 < COM_Argc(); i++)
	{
		const char *name = COM_Argv(i + 1);

		if (!strcmp(COM_Argv(i), "+set") && (!strcmp(name, "vid_fullscreen") ||
			!strcmp(name, "r_mode") || !strcmp(name, "gl_mode")))
		{
			return false;
		}
	}

	return true;
#else
	return false;
#endif
}
#endif

/*
 * Queues the lines of a load and runs them. held: Cbuf_ConfigBegins.
 */
static void
Qcommon_LoadConfigs(qboolean gameStartUp, int held)
{
	const char *start = "exec default.cfg\nexec yq2.cfg\nexec config.cfg\n";
	const char *rest = "exec autoexec.cfg\n";
	size_t len;

#ifdef FIRST_START
	/* The session began without saved settings, and at each change of the
	   mod the player walked with the keys, and looked with the mouse, that
	   a first start gives. */
	static qboolean first, look;

	/* Behind default.cfg and a config.cfg beside the game data, which have
	   a small mode, the keys of 1997 and a mouse that walks, and in front of
	   autoexec.cfg, which wins. */
	if (gameStartUp)
	{
		first = look = Qcommon_FirstStart();

		if (first)
		{
			rest = Qcommon_FirstStartFillsScreen() ?
				"set vid_fullscreen 2\nset r_mode -2\nbind_wasd look\nexec autoexec.cfg\n" :
				"bind_wasd look\nexec autoexec.cfg\n";
		}
	}
	else if (first)
	{
		/* A mod that is chosen in that session does not bring those back.
		   Other keys are a choice, of the player or of a mod, and end it for
		   good: the files that come may hold what the player chose. */
		first = KeyPreset_WalksWasd();
		look = look && Cvar_PlayersNumber("freelook");

		if (first && !Qcommon_HasSaved(FS_Gamedir()))
		{
			rest = look ? "bind_wasd look\nexec autoexec.cfg\n" :
				"bind_wasd\nexec autoexec.cfg\n";
		}
	}
#endif

#ifndef DEDICATED_ONLY
	/* Pin harness: a pin run depends on its scenario and command line
	   only, never on a saved configuration (CL_WriteConfiguration does
	   not write one either). */
	if (CL_PinsRun())
	{
		start = "exec default.cfg\nexec yq2.cfg\n";
		rest = "";
	}
#endif

	/* What waits in the buffer runs before the lines added here. When it
	   leaves no room for them, as a server can bring about, it runs now
	   and they come behind it all the same (FIX491). Whose load it is was
	   asked before that (FIX454). */
	len = strlen(start) + strlen(rest);

	if (!Cbuf_Fits(len))
	{
		Cbuf_Execute();
	}

	/* An error in what ran just now ends the frame, and the load is due in the
	   next one still. So it is when a wait keeps the buffer full. */
	if (config_due && cmd_wait > 0 && !Cbuf_Fits(len))
	{
		return;
	}

	config_due = false;

	/* The lines are one load, queued all of them or none: the two that
	   put the defaults in force never run without the exec of the
	   player's file behind them, which can still be refused by itself.
	   Up to that one, each line says when it runs that config.cfg is not
	   loaded, whatever has set the name since. Without the load, the
	   name stays as it is: cleared, unless a line that ran just now has
	   loaded the file by itself. */
	if (Cbuf_Fits(len))
	{
		Cbuf_AddConfigText(start, rest, held);
	}
	else
	{
		Com_Printf("No room in the command buffer, not run: the config files of %s\n",
				FS_Gamedir());
	}

	if (gameStartUp)
	{
		/* Process cmd arguments only startup. */
		Cbuf_AddEarlyCommands(true);
	}

	Cbuf_Execute();

#ifndef DEDICATED_ONLY
	/* iOS only: the gamepad keys a fresh start has no binding for (TASK150) */
	Key_DefaultPadBinds();
#endif
}

/*
 * The player's own config files run as the player's text, whichever
 * line changed the game directory: a server line's `game <dir>` too
 * (FIX156). They are the player's files, not the server's bytes, and so
 * the binds in them stay the player's and the next config.cfg write
 * leaves that directory's config.cfg as it was. But when they run because
 * of a server, no line of them sends rcon or holds the value of
 * rcon_password (Cbuf_ConfigBegins, FIX454).
 */
void Qcommon_ExecConfigs(qboolean gameStartUp)
{
	const int held = Cbuf_ConfigBegins();

	/* First of all: the engine can end, or change the directory again,
	   while the files load and while what waits in front of them runs. */
	Qcommon_ConfigNotLoaded();
	config_said = false;
	Cbuf_ForgetConfig();

	/* Behind the held state above. An error in a file does not come back here. */
	Cvar_GameChanged();

	config_due = Com_InError();
	config_due_held = held;

	if (!config_due)
	{
		Qcommon_LoadConfigs(gameStartUp, held);
	}
}

/*
 * The first thing in a frame (Qcommon_Frame): the load that an error put off.
 * The end of a connection brings the player's game directory back, and its
 * files can raise an error, as what waits in front of them can. Within
 * Com_Error that would end the program. Here it ends the line, as anywhere,
 * and the rest of the files runs in the frames behind it (FIX518).
 */
void
Qcommon_ExecDueConfigs(void)
{
	if (config_due)
	{
		Qcommon_LoadConfigs(false, config_due_held);
#ifndef DEDICATED_ONLY
		CL_ConfigNotice();
#endif
	}
}

static qboolean checkForHelp(int argc, char **argv)
{
	const char* helpArgs[] = { "--help", "-h", "-help", "-?", "/?" };
	const int numHelpArgs = ARRLEN(helpArgs);

	for (int i=1; i<argc; ++i)
	{
		const char* arg = argv[i];

		for (int h=0; h<numHelpArgs; ++h)
		{
			if (Q_stricmp(arg, helpArgs[h]) == 0)
			{
				printf(DISPLAYNAME " v%s (" DISPLAYCREDIT ")\n", APPVERSION);
				printf("Most interesting commandline arguments:\n");
				printf("-h or --help: Show this help\n");
				printf("-cfgdir <path>\n");
				printf("  set the name of your config directory\n");
				printf("-datadir <path>\n");
				printf("  set path to your Quake2 game data (the directory baseq2/ is in)\n");
				printf("-portable\n");
				printf("  Write (savegames, configs, ...) in the binary directory\n");
				printf("+exec <config>\n");
				printf("  execute the given config (mainly relevant for dedicated servers)\n");
				printf("+set <cvarname> <value>\n");
				printf("  Set the given cvar to the given value, e.g. +set vid_fullscreen 0\n");

				printf("\nSome interesting cvars:\n");
				printf("+set game <gamename>\n");
				printf("  start the given addon/mod, e.g. +set game xatrix\n");
#ifndef DEDICATED_ONLY
				printf("+set vid_fullscreen <0 or 1>\n");
				printf("  start game in windowed (0) or desktop fullscreen (1)\n");
				printf("  or classic fullscreen (2) mode\n");
				printf("+set r_mode <modenumber>\n");
				printf("  start game in resolution belonging to <modenumber>,\n");
				printf("  use -1 for custom resolutions:\n");
				printf("+set r_customwidth <size in pixels>\n");
				printf("+set r_customheight <size in pixels>\n");
				printf("  if r_mode is set to -1, these cvars allow you to specify the\n");
				printf("  width/height of your custom resolution\n");
				printf("+set vid_renderer <renderer>\n");
				printf("  Selects the render backend. Currently available:\n");
				printf("    'metal' (the Metal renderer)\n");
#endif // DEDICATED_ONLY
				printf("\nSee https://github.com/BeauBender/quake2/blob/main/doc/040_cvarlist.md\nfor some more cvars\n");

				return true;
			}
		}
	}

	return false;
}

static void
Qcommon_Startup(int argc, char **argv)
{
	// Jump point used in emergency situations.
	if (YQ2_SETJMP(abortframe))
	{
		Sys_Error("Error during initialization");
	}

	if (checkForHelp(argc, argv))
	{
		// ok, --help or similar commandline option was given
		// and info was printed, exit the game now
		exit(1);
	}

	// Print the build and version string
	Qcommon_Buildstring();

	// Seed PRNG
	randk_seed();

	// Initialize zone malloc().
	Z_Init();

	// Start early subsystems.
	COM_InitArgv(argc, argv);

#ifndef DEDICATED_ONLY
	/* Pin harness: latch its arguments before Cbuf_AddEarlyCommands blanks
	   them and before any config file or command can run. */
	CL_PinsLatch();
#endif

	Swap_Init();
	Cbuf_Init();
	Cmd_Init();
	Cvar_Init();

#ifndef DEDICATED_ONLY
	Key_Init();
#endif

	/* we need to add the early commands twice, because
	   a basedir or cddir needs to be set before execing
	   config files, but we want other parms to override
	   the settings of the config files */
	Cbuf_AddEarlyCommands(false);
	Cbuf_Execute();

	// remember the initial game name that might have been set on commandline
	{
		cvar_t* gameCvar = Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);
		const char* game = "";

		if(gameCvar->string && gameCvar->string[0])
		{
			game = gameCvar->string;
		}

		Q_strlcpy(userGivenGame, game, sizeof(userGivenGame));
	}

	// The filesystems needs to be initialized after the cvars.
	FS_InitFilesystem();

	// Add and execute configuration files.
	Qcommon_ExecConfigs(true);

	// Zone malloc statistics.
	Cmd_AddCommand("z_stats", Z_Stats_f);

	// cvars

	cl_maxfps = Cvar_Get("cl_maxfps", "-1", CVAR_ARCHIVE);

	developer = Cvar_Get("developer", "0", 0);
	fixedtime = Cvar_Get("fixedtime", "0", 0);

	color_terminal = Cvar_Get("colorterminal", "1", CVAR_ARCHIVE);
	logfile_active = Cvar_Get("logfile", "1", CVAR_ARCHIVE);
	modder = Cvar_Get("modder", "0", 0);
	timescale = Cvar_Get("timescale", "1", 0);

	char *s;
	s = va("%s %s %s %s", YQ2VERSION, YQ2ARCH, BUILD_DATE, YQ2OSTYPE);
	Cvar_Get("version", s, CVAR_SERVERINFO | CVAR_NOSET);

#ifndef DEDICATED_ONLY
	busywait = Cvar_Get("busywait", "1", CVAR_ARCHIVE);
	cl_async = Cvar_Get("cl_async", "1", CVAR_ARCHIVE);
	cl_timedemo = Cvar_Get("timedemo", "0", 0);
	dedicated = Cvar_Get("dedicated", "0", CVAR_NOSET);
	vid_maxfps = Cvar_Get("vid_maxfps", "300", CVAR_ARCHIVE);
	host_speeds = Cvar_Get("host_speeds", "0", 0);
	log_stats = Cvar_Get("log_stats", "0", 0);
	showtrace = Cvar_Get("showtrace", "0", 0);
#else
	dedicated = Cvar_Get("dedicated", "1", CVAR_NOSET);
#endif

	// We can't use the clients "quit" command when running dedicated.
	if (dedicated->value)
	{
		Cmd_AddCommand("quit", Com_Quit);
	}

	// Start late subsystem.
	Sys_Init();
	NET_Init();
	Netchan_Init();
	SV_Init();
#ifndef DEDICATED_ONLY
	CL_Init();
#endif

	// Everythings up, let's add + cmds from command line.
	if (!Cbuf_AddLateCommands())
	{
		if (!dedicated->value)
		{
#ifndef DEDICATED_ONLY
			/* a pin replay runs no demo */
			if (!CL_PinsReplaying())
#endif
			{
				// Start demo loop...
				Cbuf_AddText("d1\n");
			}
		}
		else
		{
			// ...or dedicated server.
			Cbuf_AddText("dedicated_start\n");
		}

		Cbuf_Execute();
	}
#ifndef DEDICATED_ONLY
	else
	{
		/* the user asked for something explicit
		   so drop the loading plaque */
		SCR_EndLoadingPlaque();
	}
#endif

	Com_Printf("==== " DISPLAYNAME " Initialized ====\n\n");
	Com_Printf("*************************************\n\n");
}

void
Qcommon_Init(int argc, char **argv)
{
#if defined(__APPLE__) && defined(__OBJC__)
	/* Drained before the first frame, see Qcommon_Mainloop.
	   The jump point Qcommon_Startup sets is not used once it
	   returns: each Qcommon_Frame sets its own first. */
	@autoreleasepool
	{
		Qcommon_Startup(argc, argv);
	}
#else
	Qcommon_Startup(argc, argv);
#endif

	// Call the main loop
	Qcommon_Mainloop();
}

#ifndef DEDICATED_ONLY
static void
Qcommon_Frame(int usec)
{
	// Used for the dedicated server console.
	char *s;

	// Statistics.
	int time_before = 0;
	int time_between = 0;
	int time_after;

	// Target packetframerate.
	float pfps;

	// Target renderframerate.
	float rfps;

	// Time since last packetframe in microsec.
	static int packetdelta = 1000000;

	// Time since last renderframe in microsec.
	static int renderdelta = 1000000;

	// Accumulated time since last client run.
	static int clienttimedelta = 0;

	// Accumulated time since last server run.
	static int servertimedelta = 0;

	/* A packetframe runs the server and the client,
	   but not the renderer. The minimal interval of
	   packetframes is about 10.000 microsec. If run
	   more often the movement prediction in pmove.c
	   breaks. That's the Q2 variant if the famous
	   125hz bug. */
	qboolean packetframe = true;

	/* A rendererframe runs the renderer, but not the
	   client or the server. The minimal interval is
	   about 1000 microseconds. */
	qboolean renderframe = true;


	/* Tells the client to shutdown.
	   Used by the signal handlers. */
	if (quitnextframe)
	{
		Cbuf_AddText("quit");
	}


	/* In case of ERR_DROP we're jumping here. Don't know
	   if that's really save but it seems to work. So leave
	   it alone. */
	if (YQ2_SETJMP(abortframe))
	{
		return;
	}

	Qcommon_ExecDueConfigs();


	/* Pin harness replay: one recorded frame into the renderer and
	   nothing else, no server, client frame, sound, input or command
	   buffer (CL_PinsReplay quits after the last frame). */
	if (CL_PinsReplaying())
	{
		if (quitnextframe)
		{
			Com_Quit();
		}

		CL_PinsReplay();
		return;
	}


	if (log_stats->modified)
	{
		log_stats->modified = false;

		if (log_stats->value)
		{
			if (log_stats_file)
			{
				fclose(log_stats_file);
				log_stats_file = 0;
			}

			log_stats_file = Q_fopen("stats.log", "w");

			if (log_stats_file)
			{
				fprintf(log_stats_file, "entities,dlights,parts,frame time\n");
			}
		}
		else
		{
			if (log_stats_file)
			{
				fclose(log_stats_file);
				log_stats_file = 0;
			}
		}
	}


	// Timing debug crap. Just for historical reasons.
	if (fixedtime->value)
	{
		usec = (int)fixedtime->value;
	}
	else if (timescale->value)
	{
		usec *= timescale->value;
	}


	if (showtrace->value)
	{
		extern int c_traces, c_brush_traces;
		extern int c_pointcontents;

		Com_Printf("%4i traces  %4i points\n", c_traces, c_pointcontents);
		c_traces = 0;
		c_brush_traces = 0;
		c_pointcontents = 0;
	}


	/* We can render 1000 frames at maximum, because the minimum
	   frametime of the client is 1 millisecond. And of course we
	   need to render something, the framerate can never be less
	   then 1. Cap vid_maxfps between 1 and 999. */
	if (vid_maxfps->value > 999 || vid_maxfps->value < 1)
	{
		Cvar_SetByNobody("vid_maxfps", "999");
	}

	if (cl_maxfps->value > 250)
	{
		Cvar_SetByNobody("cl_maxfps", "250");
	}

	// Calculate target and renderframerate.
	if (R_IsVSyncActive())
	{
		float refreshrate = GLimp_GetRefreshRate();

		// using refreshRate - 2, because targeting a value slightly below the
		// (possibly not 100% correctly reported) refreshRate would introduce jittering, so only
		// use vid_maxfps if it looks like the user really means it to be different from refreshRate
		if (vid_maxfps->value < refreshrate - 2 )
		{
			rfps = vid_maxfps->value;
			// we can't have more packet frames than render frames, so limit pfps to rfps
			pfps = (cl_maxfps->value > rfps) ? rfps : cl_maxfps->value;
		}
		else // target refresh rate, not vid_maxfps
		{
			/* if vsync is active, we increase the target framerate a bit for two reasons
			   1. On Windows, GLimp_GetFrefreshRate() (or the SDL counterpart, or even
			      the underlying WinAPI function) often returns a too small value,
			      like 58 or 59 when it's really 59.95 and thus (as integer) should be 60
			   2. vsync will throttle us to refreshrate anyway, so there is no harm
			      in starting the frame *a bit* earlier, instead of risking starting
			      it too late */
			rfps = refreshrate * 1.2f;
			// we can't have more packet frames than render frames, so limit pfps to rfps
			// but in this case use tolerance for comparison and assign rfps with tolerance
			pfps = (cl_maxfps->value < refreshrate - 2) ? cl_maxfps->value : rfps;
		}
	}
	else
	{
		rfps = vid_maxfps->value;
		// we can't have more packet frames than render frames, so limit pfps to rfps
		pfps = (cl_maxfps->value > rfps) ? rfps : cl_maxfps->value;
	}

	// cl_maxfps <= 0 means: automatically choose a packet framerate that should work
	// well with the render framerate, which is the case if rfps is a multiple of pfps
	if (cl_maxfps->value <= 0.0f && cl_async->value != 0.0f)
	{
		// packet framerates between about 45 and 90 should be ok,
		// with other values the game (esp. movement/clipping) can become glitchy
		// as pfps must be <= rfps, for rfps < 90 just use that as pfps
		if (rfps < 90.0f)
		{
			pfps = rfps;
		}
		else
		{
			/* we want an integer divider, so every div-th renderframe is a packetframe.
			   this formula gives nice dividers that keep pfps as close as possible
			   to 60 (which seems to be ideal):
			   - for < 150 rfps div will be 2, so pfps will be between 45 and ~75
			     => exactly every second renderframe we also run a packetframe
			   - for < 210 rfps div will be 3, so pfps will be between 50 and ~70
			     => exactly every third renderframe we also run a packetframe
			   - etc, the higher the rfps, the closer the pfps-range will be to 60
			     (and you probably get the very best results by running at a
			      render framerate that's a multiple of 60) */
			float div = round(rfps/60);
			pfps = rfps/div;
		}
	}

	// Calculate timings.
	packetdelta += usec;
	renderdelta += usec;
	clienttimedelta += usec;
	servertimedelta += usec;

	if (!cl_timedemo->value)
	{
		if (cl_async->value)
		{
			// Render frames.
			if (renderdelta < (1000000.0f / rfps))
			{
				renderframe = false;
			}

			// Network frames.
			float packettargetdelta = 1000000.0f / pfps;
			// "packetdelta + renderdelta/2 >= packettargetdelta" if now we're
			// closer to when we want to run the next packetframe than we'd
			// (probably) be after the next render frame
			// also, we only run packetframes together with renderframes,
			// because we must have at least one render frame between two packet frames
			// TODO: does it make sense to use the average renderdelta of the last X frames
			//       instead of just the last renderdelta?
			if (!renderframe || packetdelta + renderdelta/2 < packettargetdelta)
			{
				packetframe = false;
			}
		}
		else
		{
			// Cap frames at target framerate.
			if (renderdelta < (1000000.0f / rfps)) {
				renderframe = false;
				packetframe = false;
			}
		}
	}

	// Dedicated server terminal console.
	do {
		s = Sys_ConsoleInput();

		if (s) {
			Cbuf_AddText(va("%s\n", s));
		}
	} while (s);

	Cbuf_Execute();


	if (host_speeds->value)
	{
		time_before = Sys_Milliseconds();
	}


	// Run the serverframe.
	if (packetframe) {
		SV_Frame(servertimedelta);
		servertimedelta = 0;
	}


	if (host_speeds->value)
	{
		time_between = Sys_Milliseconds();
	}


	// Run the client frame.
	if (packetframe || renderframe) {
		CL_Frame(packetdelta, renderdelta, clienttimedelta, packetframe, renderframe);
		clienttimedelta = 0;
	}


	if (host_speeds->value)
	{
		int all, sv, gm, cl, rf;

		time_after = Sys_Milliseconds();
		all = time_after - time_before;
		sv = time_between - time_before;
		cl = time_after - time_between;
		gm = time_after_game - time_before_game;
		rf = time_after_ref - time_before_ref;
		sv -= gm;
		cl -= rf;
		Com_Printf("all:%3i sv:%3i gm:%3i cl:%3i rf:%3i\n", all, sv, gm, cl, rf);
	}


	// Reset deltas and mark frame.
	if (packetframe) {
		packetdelta = 0;
	}

	if (renderframe) {
		renderdelta = 0;
	}
}
#else
static void
Qcommon_Frame(int usec)
{
	// For the dedicated server terminal console.
	char *s;

	// Target packetframerate.
	int pfps;

	// Time since last packetframe in microsec.
	static int packetdelta = 1000000;

	// Accumulated time since last server run.
	static int servertimedelta = 0;

	/* A packetframe runs the server and the client,
	   but not the renderer. The minimal interval of
	   packetframes is about 10.000 microsec. If run
	   more often the movement prediction in pmove.c
	   breaks. That's the Q2 variant if the famous
	   125hz bug. */
	qboolean packetframe = true;


	/* Tells the client to shutdown.
	   Used by the signal handlers. */
	if (quitnextframe)
	{
		Cbuf_AddText("quit");
	}


	/* In case of ERR_DROP we're jumping here. Don't know
	   if that' really save but it seems to work. So leave
	   it alone. */
	if (YQ2_SETJMP(abortframe))
	{
		return;
	}


	// Timing debug crap. Just for historical reasons.
	if (fixedtime->value)
	{
		usec = (int)fixedtime->value;
	}
	else if (timescale->value)
	{
		usec *= timescale->value;
	}


	// Target framerate.
	pfps = (int)cl_maxfps->value;


	// Calculate timings.
	packetdelta += usec;
	servertimedelta += usec;


	// Network frame time.
	if (packetdelta < (1000000.0f / pfps)) {
		packetframe = false;
	}


	// Dedicated server terminal console.
	do {
		s = Sys_ConsoleInput();

		if (s) {
			Cbuf_AddText(va("%s\n", s));
		}
	} while (s);

	Cbuf_Execute();


	// Run the serverframe.
	if (packetframe) {
		SV_Frame(servertimedelta);
		servertimedelta = 0;

		// Reset deltas if necessary.
		packetdelta = 0;
	}
}
#endif

void
Qcommon_Shutdown(void)
{
	FS_ShutdownFilesystem();
	Cvar_Fini();

#ifndef DEDICATED_ONLY
	Key_Shutdown();
#endif

	Cmd_Shutdown();
}
