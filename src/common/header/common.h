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
 * Prototypes witch are shared between the client, the server and the
 * game. This is the main game API, changes here will most likely
 * requiere changes to the game ddl.
 *
 * =======================================================================
 */

#ifndef CO_COMMON_H
#define CO_COMMON_H

#include "shared.h"
#include "crc.h"

#define YQ2VERSION "8.71pre"

/* Display strings. These are only shown to the user. Everything that is
   compared or stored (YQ2VERSION, CFGDIRNAME, SAVEGAMEVER, ...) is kept
   apart from them and must not be derived from them. */
#define DISPLAYNAME "Portmanbeau Quake II"
/* This game's own version, for the texts and the Mac app's Info.plist (the
   Makefile reads it here). Digits and dots only. */
#define APPVERSION "1.0.0"
#define DISPLAYCREDIT "based on id Software's Quake II"
#define BASEDIRNAME "baseq2"

#ifndef YQ2OSTYPE
#error YQ2OSTYPE should be defined by the build system
#endif

#ifndef BUILD_DATE
#define BUILD_DATE __DATE__
#endif

/* The directory of the configs, savegames and so on. Sys_GetHomeDir says
   where it is. No other Quake II uses this name. */
#define CFGDIRNAME "Portmanbeau"

#ifndef YQ2ARCH
  #ifdef _MSC_VER
    // Setting YQ2ARCH for VisualC++ from CMake doesn't work when using VS integrated CMake
    // so set it in code instead
    #ifdef YQ2ARCH
      #undef YQ2ARCH
    #endif
    #ifdef _M_X64
      // this matches AMD64 and ARM64EC (but not regular ARM64), but they're supposed to be binary-compatible somehow, so whatever
      #define YQ2ARCH "x86_64"
    #elif defined(_M_ARM64)
      #define YQ2ARCH "arm64"
    #elif defined(_M_ARM)
      #define YQ2ARCH "arm"
    #elif defined(_M_IX86)
      #define YQ2ARCH "x86"
    #else
      // if you're not targeting one of the aforementioned architectures,
      // check https://learn.microsoft.com/en-us/cpp/preprocessor/predefined-macros
      // to find out how to detect yours and add it here - and please send a patch :)
      #error "Unknown CPU architecture!"
      // (for a quick and dirty solution, comment out the previous line, but keep in mind
      //  that savegames may not be compatible with other builds of the game)
      #define YQ2ARCH "UNKNOWN"
    #endif // _M_X64 etc
  #else // other compilers than MSVC
    #error YQ2ARCH should be defined by the build system
  #endif // _MSC_VER
#endif // YQ2ARCH

/* ================================================================== */

// Quake II requires setjmp() / longjmp() for it's error handling.
#ifdef _WIN32
  #if defined(__GNUC__)
    // When compiled with mingw / gcc, calling the msvcrt.dll longjmp()
    // corrupts the the internal state of ntdll.dll. This is long
    // standing // problem, known since at least 2012. Work around by
    // using gcc builtins instead.
    #define YQ2_SETJMP(ENV)  __builtin_setjmp(ENV)
    #define YQ2_LONGJMP(ENV, RET)  __builtin_longjmp(ENV, RET)
  #else // not __GNUC__
    #define YQ2_SETJMP(ENV)  setjmp(ENV)
    #define YQ2_LONGJMP(ENV, RET)  longjmp(ENV, RET)
  #endif
#else // not _WIN32
  #define YQ2_SETJMP(ENV)  setjmp(ENV)
  #define YQ2_LONGJMP(ENV, RET)  longjmp(ENV, RET)
#endif

/* ================================================================== */

typedef struct sizebuf_s
{
	qboolean allowoverflow;     /* if false, do a Com_Error */
	qboolean overflowed;        /* set to true if the buffer size failed */
	byte *data;
	int maxsize;
	int cursize;
	int readcount;
} sizebuf_t;

void SZ_Init(sizebuf_t *buf, byte *data, int length);
void SZ_Clear(sizebuf_t *buf);
void *SZ_GetSpace(sizebuf_t *buf, int length);
void SZ_Write(sizebuf_t *buf, const void *data, int length);
void SZ_Print(sizebuf_t *buf, const char *data);  /* strcats onto the sizebuf */

/* ================================================================== */

struct usercmd_s;
struct entity_state_s;

size_t MSG_ConfigString_Size(const char *s);
size_t MSG_DeltaEntity_Size(const entity_state_t *from, const entity_state_t *to,
	qboolean force, qboolean newentity);

void MSG_WriteChar(sizebuf_t *sb, int c);
void MSG_WriteByte(sizebuf_t *sb, int c);
void MSG_WriteShort(sizebuf_t *sb, int c);
void MSG_WriteLong(sizebuf_t *sb, int c);
void MSG_WriteFloat(sizebuf_t *sb, float f);
void MSG_WriteString(sizebuf_t *sb, const char *s);
void MSG_WriteCoord(sizebuf_t *sb, float f);
void MSG_WritePos(sizebuf_t *sb, const vec3_t pos);
void MSG_WriteAngle(sizebuf_t *sb, float f);
void MSG_WriteAngle16(sizebuf_t *sb, float f);
void MSG_WriteConfigString(sizebuf_t *sb, short index, const char *s);
void MSG_WriteDeltaUsercmd(sizebuf_t *sb, const struct usercmd_s *from,
		const struct usercmd_s *cmd);
void MSG_WriteDeltaEntity(const struct entity_state_s *from,
		const struct entity_state_s *to, sizebuf_t *msg,
		qboolean force, qboolean newentity);
void MSG_WriteDir(sizebuf_t *sb, const vec3_t vector);

void MSG_BeginReading(sizebuf_t *sb);

int MSG_ReadChar(sizebuf_t *sb);
int MSG_ReadByte(sizebuf_t *sb);
int MSG_ReadShort(sizebuf_t *sb);
int MSG_ReadLong(sizebuf_t *sb);
float MSG_ReadFloat(sizebuf_t *sb);
char *MSG_ReadString(sizebuf_t *sb);
char *MSG_ReadStringLine(sizebuf_t *sb);

float MSG_ReadCoord(sizebuf_t *sb);
void MSG_ReadPos(sizebuf_t *sb, vec3_t pos);
float MSG_ReadAngle(sizebuf_t *sb);
float MSG_ReadAngle16(sizebuf_t *sb);
void MSG_ReadDeltaUsercmd(sizebuf_t *sb,
		struct usercmd_s *from,
		struct usercmd_s *cmd);

void MSG_ReadDir(sizebuf_t *sb, vec3_t vector);

void MSG_ReadData(sizebuf_t *sb, void *buffer, int size);

/* ================================================================== */

extern qboolean bigendien;

extern short BigShort(short l);
extern short LittleShort(short l);
extern int BigLong(int l);
extern int LittleLong(int l);
extern float BigFloat(float l);
extern float LittleFloat(float l);

/* ================================================================== */

int COM_Argc(void);
char *COM_Argv(int arg);    /* range and null checked */
void COM_ClearArgv(int arg);
int COM_CheckParm(char *parm);
void COM_AddParm(char *parm);

void COM_Init(void);
void COM_InitArgv(int argc, char **argv);

char *CopyString(const char *in);

/* ================================================================== */

void Info_Print(char *s);

/* PROTOCOL */

#define PROTOCOL_VERSION 34

/* ========================================= */

#define PORT_MASTER 27900
#define PORT_CLIENT 27901
#define PORT_SERVER 27910

/* ========================================= */

#define UPDATE_BACKUP 16    /* copies of entity_state_t to keep buffered */
#define UPDATE_MASK (UPDATE_BACKUP - 1)

/* server to client */
enum svc_ops_e
{
	svc_bad,

	/* these ops are known to the game dll */
	svc_muzzleflash,
	svc_muzzleflash2,
	svc_temp_entity,
	svc_layout,
	svc_inventory,

	/* the rest are private to the client and server */
	svc_nop,
	svc_disconnect,
	svc_reconnect,
	svc_sound,                  /* <see code> */
	svc_print,                  /* [byte] id [string] null terminated string */
	svc_stufftext,              /* [string] stuffed into client's console buffer, should be \n terminated */
	svc_serverdata,             /* [long] protocol ... */
	svc_configstring,           /* [short] [string] */
	svc_spawnbaseline,
	svc_centerprint,            /* [string] to put in center of the screen */
	svc_download,               /* [short] size [size bytes] */
	svc_playerinfo,             /* variable */
	svc_packetentities,         /* [...] */
	svc_deltapacketentities,    /* [...] */
	svc_frame
};

/* ============================================== */

/* client to server */
enum clc_ops_e
{
	clc_bad,
	clc_nop,
	clc_move,               /* [[usercmd_t] */
	clc_userinfo,           /* [[userinfo string] */
	clc_stringcmd           /* [string] message */
};

/* ============================================== */

/* plyer_state_t communication */
#define PS_M_TYPE (1 << 0)
#define PS_M_ORIGIN (1 << 1)
#define PS_M_VELOCITY (1 << 2)
#define PS_M_TIME (1 << 3)
#define PS_M_FLAGS (1 << 4)
#define PS_M_GRAVITY (1 << 5)
#define PS_M_DELTA_ANGLES (1 << 6)

#define PS_VIEWOFFSET (1 << 7)
#define PS_VIEWANGLES (1 << 8)
#define PS_KICKANGLES (1 << 9)
#define PS_BLEND (1 << 10)
#define PS_FOV (1 << 11)
#define PS_WEAPONINDEX (1 << 12)
#define PS_WEAPONFRAME (1 << 13)
#define PS_RDFLAGS (1 << 14)

/*============================================== */

/* user_cmd_t communication */

/* ms and light always sent, the others are optional */
#define CM_ANGLE1 (1 << 0)
#define CM_ANGLE2 (1 << 1)
#define CM_ANGLE3 (1 << 2)
#define CM_FORWARD (1 << 3)
#define CM_SIDE (1 << 4)
#define CM_UP (1 << 5)
#define CM_BUTTONS (1 << 6)
#define CM_IMPULSE (1 << 7)

/*============================================== */

/* a sound without an ent or pos will be a local only sound */
#define SND_VOLUME (1 << 0)         /* a byte */
#define SND_ATTENUATION (1 << 1)      /* a byte */
#define SND_POS (1 << 2)            /* three coordinates */
#define SND_ENT (1 << 3)            /* a short 0-2: channel, 3-12: entity */
#define SND_OFFSET (1 << 4)         /* a byte, msec offset from frame start */

#define DEFAULT_SOUND_PACKET_VOLUME 1.0
#define DEFAULT_SOUND_PACKET_ATTENUATION 1.0

/*============================================== */

/* entity_state_t communication */

/* try to pack the common update flags into the first byte */
#define U_ORIGIN1 (1 << 0)
#define U_ORIGIN2 (1 << 1)
#define U_ANGLE2 (1 << 2)
#define U_ANGLE3 (1 << 3)
#define U_FRAME8 (1 << 4)       /* frame is a byte */
#define U_EVENT (1 << 5)
#define U_REMOVE (1 << 6)       /* REMOVE this entity, don't add it */
#define U_MOREBITS1 (1 << 7)      /* read one additional byte */

/* second byte */
#define U_NUMBER16 (1 << 8)      /* NUMBER8 is implicit if not set */
#define U_ORIGIN3 (1 << 9)
#define U_ANGLE1 (1 << 10)
#define U_MODEL (1 << 11)
#define U_RENDERFX8 (1 << 12)     /* fullbright, etc */
#define U_EFFECTS8 (1 << 14)     /* autorotate, trails, etc */
#define U_MOREBITS2 (1 << 15)     /* read one additional byte */

/* third byte */
#define U_SKIN8 (1 << 16)
#define U_FRAME16 (1 << 17)     /* frame is a short */
#define U_RENDERFX16 (1 << 18)    /* 8 + 16 = 32 */
#define U_EFFECTS16 (1 << 19)     /* 8 + 16 = 32 */
#define U_MODEL2 (1 << 20)      /* weapons, flags, etc */
#define U_MODEL3 (1 << 21)
#define U_MODEL4 (1 << 22)
#define U_MOREBITS3 (1 << 23)     /* read one additional byte */

/* fourth byte */
#define U_OLDORIGIN (1 << 24)
#define U_SKIN16 (1 << 25)
#define U_SOUND (1 << 26)
#define U_SOLID (1 << 27)

/* CMD - Command text buffering and command execution */

/*
 * Any number of commands can be added in a frame, from several different
 * sources.  Most commands come from either keybindings or console line
 * input, but remote servers can also send across commands and entire text
 * files can be execed.
 *
 * The + command line options are also added to the command buffer.
 *
 * The game starts with a Cbuf_AddText ("exec quake.rc\n"); Cbuf_Execute
 * ();
 */

#define EXEC_NOW 0          /* don't return until completed */
#define EXEC_INSERT 1       /* insert at current position, but don't run yet */
#define EXEC_APPEND 2       /* add to end of the command buffer */

void Cbuf_Init(void);

/* allocates an initial text buffer that will grow as needed */

void Cbuf_AddText(const char *text);

/* as new commands are generated from the console or keybindings, */
/* the text is added to the end of the command buffer. Text that does not */
/* fit is refused as a whole, with a message. */

void Cbuf_AddLine(const char *text);

/* Cbuf_AddText for the text of one line and its line end: both or neither */
/* go into a full buffer. A caller that has a line in pieces uses this, */
/* never one call for each piece. */

void Cbuf_AddKeptText(const char *text);

/* Cbuf_AddText for the engine's own commands behind a change that has */
/* happened: no runaway text in the same run of the buffer takes them along. */

void Cbuf_InsertText(char *text);

/* when a command wants to issue other commands immediately, the text is */
/* inserted at the beginning of the buffer, before any remaining unexecuted */
/* commands. If they do not all fit, the text is refused with a message and */
/* the commands stay. */

qboolean Cbuf_Fits(size_t len);

/* whether that many bytes can be added at the end */

void Cbuf_AddServerText(const char *text);
void Cbuf_DropServerText(void);

/* svc_stufftext text from a server is added at the end like */
/* Cbuf_AddText, but marked as the server's, and so is any text a server */
/* line queues while it runs. Cbuf_DropServerText discards all of it, */
/* and keeps the player's, when the connection it came from ends. */

void Cbuf_AddGameText(const char *text);

/* The same for svc_stufftext text of the game that this program runs */
/* (SV_RunsGame): a server's text, but TEXT_GAME (FIX455). */

void Cbuf_AddBindingLine(const char *text, int whose, const char *key);

/* the line of a key: whose says who bound it, a TEXT_* below */

void Cbuf_AddPlayerText(const char *text);

/* Cbuf_AddText, but marked as the player's even inside a server line. */

qboolean Cbuf_MayChangeGame(const char *dir, qboolean message);

/* False if the line that runs does not change the game directory, with a */
/* line the first time: text has started too much other text in this run of */
/* the buffer, a server's in this frame (FIX507). True outside of the */
/* buffer's lines. message: a server's message names it, which takes from the */
/* same count of that server's, and a no has no line (FIX516). */

int Cbuf_ConfigBegins(void);
void Cbuf_AddConfigText(const char *start, const char *rest, int held);

/* The same for the exec of the player's own config files */
/* (Qcommon_ExecConfigs). When they run because of a server, their lines */
/* neither send rcon nor hold a secret's value (FIX454): held is the answer */
/* of Cbuf_ConfigBegins, asked once for each load, before the text that */
/* waits runs. start is for the lines of a load up to the exec of */
/* config.cfg: when one runs, config.cfg is not loaded any more */
/* (Qcommon_ConfigNotLoaded, FIX491). */

void Cbuf_SetCvarHeld(const char *var_name, const char *value);

/* Cvar_Set of a value of the player's because of a server: the config */
/* files that it may run are held in the same way (Cvar_RestoreGame). */

/* Whose a text is, or a value. The player's is 0, so that the answer can be */
/* asked as a yes or no: is it a server's? */
enum
{
	TEXT_PLAYER = 0,
	TEXT_GAME = 2,   /* a server's: the game that this program runs */
	TEXT_LINE = 3,   /* a server's, but the words are the player's: a file of */
	                 /* theirs that a server had run wrote it (FIX456) */
	TEXT_SERVER = 4, /* a server's on another computer, or a demo's */
	TEXT_BOTH = TEXT_LINE | TEXT_SERVER /* words of the two in one line, or */
	                 /* the running game's in a value that was put back, or */
	                 /* a latched value that a savegame put back */
};

int Cbuf_ExecutingServerText(void);

/* not TEXT_PLAYER while Cbuf_Execute runs a line of a server's bytes: a */
/* command that refuses a server's use refuses it then. No line holds */
/* bytes of two sources (FIX461), and a line's source is its own bytes', */
/* also in a Cbuf_Execute nested inside a server line (FIX156). */

/* It stays true for the rest of a server line that runs */
/* Cbuf_DropServerText. */

qboolean Cbuf_ExecutingLoad(void);

/* true while a line of the config files runs that the engine loads by itself */
/* (Qcommon_ExecConfigs), or a line that such a one queued (FIX508) */

qboolean Cbuf_ExecutingLineForServer(void);

/* true while a line of the player's, out of a file, an alias, a cvar or */
/* the console, runs because a server's text had it run (FIX456). It is not */
/* when the player uses the alias or the key that such a line made. */

void Cbuf_ForgetConfig(void);

/* what waits of a config.cfg is no longer that of the game directory */

void Cbuf_ResetSource(void);

/* called by Com_Error before its teardown: the error ends the line, */
/* and the next line is the player's unless it holds the server's bytes. */

/* Whose a text is and what it is for: the CBUF_* of cmdparser.c, which has one */
/* for each byte of the text. A byte is too narrow for it (TASK379). */
typedef unsigned short cbufmark_t;

typedef struct
{
	cbufmark_t source;
	int depth;
} cbufline_t;

cbufline_t Cbuf_BeginKey(void);
void Cbuf_EndKey(cbufline_t line);

/* around what a key of the player's does (IN_KeyEvent): it is the */
/* player's, and outside every line, also while a server's line runs. */

cbufline_t Cbuf_BeginSlots(void);

/* up to Cbuf_EndKey, around a key on a page of saved games: what it queues */
/* does not run if the game directory changes before (Cbuf_DropSlots, FIX517). */

void Cbuf_DropSlots(void);

/* called when the game directory has changed. */

qboolean Cmd_ExecutingLine(void);

/* true while Cmd_ExecuteString runs a line; a cvar write outside */
/* every line is the engine's own (FIX158). */

void Cbuf_ExecuteText(int exec_when, char *text);

/* this can be used in place of either Cbuf_AddText or Cbuf_InsertText */

void Cbuf_AddEarlyCommands(qboolean clear);

/* adds all the +set commands from the command line */

qboolean Cbuf_AddLateCommands(void);

/* adds all the remaining + commands from the command line */
/* Returns true if any late commands were added, which */
/* will keep the demoloop from immediately starting */

void Cbuf_Execute(void);

/* Pulls off \n terminated lines of text from the command buffer and sends */
/* them through Cmd_ExecuteString.  Stops when the buffer is empty, at a */
/* "wait", and when the player's text starts too much other text, or does */
/* so for too long (FIX507). */
/* Normally called once per frame, but may be explicitly invoked. */
/* Do not call inside a command function! */

void Cbuf_NewFrame(void);

/* A frame begins: what a server's text may start in it is counted anew */
/* (FIX507). The buffer can run more than once in a frame. */

void Cbuf_CopyToDefer(void);
void Cbuf_InsertFromDefer(void);

/* These two functions are used to defer any pending commands while a map */
/* is being loaded */

/*=================================================================== */

/*
 * Command execution takes a null terminated string, breaks it into tokens,
 * then searches for a command or variable that matches the first token.
 */

typedef void (*xcommand_t)(void);

void Cmd_Init(void);
void Cmd_Shutdown(void);

void Cmd_AddCommand(const char *cmd_name, xcommand_t function);

/* called by the init functions of other parts of the program to */
/* register commands and functions to call for them. */
/* The cmd_name is referenced later, so it should not be in temp memory */
/* if function is NULL, the command will be forwarded to the server */
/* as a clc_stringcmd instead of executed locally */
void Cmd_AddPlayerCommand(const char *cmd_name, xcommand_t function,
		const char *refusal);
void Cmd_AddPlayerSubcommand(const char *cmd_name, const char *arg1,
		const char *refusal);
void Cmd_AddLocalCommand(const char *cmd_name, xcommand_t function,
		const char *refusal);

/* the player-only registry (TASK284): Cmd_AddPlayerCommand registers */
/* a command that a line holding a server's bytes */
/* (Cbuf_ExecutingServerText) may not run, Cmd_AddPlayerSubcommand */
/* the same for one first argument of a command (in any letter case), */
/* Cmd_AddLocalCommand the same but for the text of the game that this */
/* program runs, which may run it (TEXT_GAME, FIX455). */
/* Cmd_ExecuteString prints the refusal and does not run the command. */
/* Every command that refuses server text is registered so; */
/* tests/check-player-only-commands.sh holds the list. */
/* A command whose handler writes the environment or a file (FIX414) */
/* is registered so, or is an "open" line of that list with its reason. */
/* The check reads the handler and the functions of its own file only: */
/* a write in another file, behind a function pointer, or a command */
/* registered through a wrapper macro is not seen, so the author of */
/* such a handler makes the decision by hand. */

const char *Cmd_PlayerOnlyRefusal(const char *cmd_name, const char *arg1,
		int owner);

/* the refusal text if a line of owner's, a TEXT_* of a server's, may not */
/* run cmd_name with arg1 (arg1 may be NULL or empty), else NULL. */

void Cmd_RemoveCommand(const char *cmd_name);

qboolean Cmd_Exists(const char *cmd_name);

/* used by the cvar code to check for cvar / command name overlap */

const char *Cmd_CompleteCommand(const char *partial);

const char *Cmd_CompleteMapCommand(const char *partial);

/* attempts to match a partial command for automatic command line completion */
/* returns NULL if nothing fits */

int Cmd_Argc(void);
char *Cmd_Argv(int arg);
char *Cmd_Args(void);

/* The functions that execute commands get their parameters with these */
/* functions. Cmd_Argv () will return an empty string, not a NULL */
/* if arg > argc, so string operations are always safe. */

void Cmd_TokenizeString(char *text, qboolean macroExpand);

/* Takes a null terminated string.  Does not need to be /n terminated. */
/* breaks the string up into arg tokens. */

size_t Cmd_NameSpan(const char *name);

/* How much of a name, a file's or one a server chose, can be part of one */
/* command: all of it, or up to the first ';', quote or control character */
/* (FIX435). */

qboolean Cmd_TextIsPlain(const char *text);

/* True for a text that does nothing as, or in, a line of commands: a */
/* server's text that the player went on from is theirs then (FIX443). */

qboolean Cmd_NameIsWord(const char *name);

/* true if a line reads such a name as one word and expands nothing in it */

void Cmd_ExecuteString(char *text);

/* Parses a single line of text into arguments and tries to execute it */
/* as if it was typed at the console */

void Cmd_ExecuteServerString(char *text);

/* The same for a line that counts as a server's */
/* (Cbuf_ExecutingServerText), and so does what it queues: an rcon */
/* command in a game the client program hosts (FIX435). */

qboolean Cmd_SendRefused(const char *what);

/* true, with a line in the console, if the words of the line that runs may */
/* not go into a message (Cbuf_ExecutingLineForServer, FIX456): a command */
/* that sends them asks it first. what is the command that is not sent. */

const char *Cmd_WriteMode(const char *mode);
void Cmd_WriteFailed(void);

/* For a command that opens the file its argument names, by a server's text */
/* too: the mode for Q_fopen, "wb" in mode, in which such a text */
/* replaces no file, and the line in the console for a failure (FIX500). */

void Cmd_ForwardToServer(void);

/* adds the current command line as a clc_stringcmd to the client message. */
/* things like godmode, noclip, etc, are commands directed to the server, */
/* so when they are typed in at the console, they will need to be forwarded. */

/* CVAR */

/*
 * cvar_t variables are used to hold scalar or string variables that can be
 * changed or displayed at the console or prog code as well as accessed
 * directly in C code.
 *
 * The user can access cvars from the console in three ways:
 * r_draworder			prints the current value
 * r_draworder 0		sets the current value to 0
 * set r_draworder 0	as above, but creates the cvar if not present
 * Cvars are restricted from having the same names as commands to keep this
 * interface from being ambiguous.
 */

extern cvar_t *cvar_vars;

cvar_t *Cvar_Get(const char *var_name, const char *value, int flags);

/* the variable, NULL if there is none: registers nothing */
cvar_t *Cvar_FindVar(const char *var_name);

/* creates the variable if it doesn't exist, or returns the existing one */
/* if it exists, the value will not be changed, but flags will be ORed in */
/* that allows variables to be unarchived without needing bitflags */

cvar_t *Cvar_Set(const char *var_name, const char *value);

/* will create the variable if it doesn't exist */

cvar_t *Cvar_SetByNobody(const char *var_name, const char *value);

/* Cvar_Set for a value that nobody chose, a limit say, whatever line runs: */
/* it stays whose it was, and the player's own one stays under a server's */
/* (TASK379) */

cvar_t *Cvar_SetByRenderer(const char *var_name, const char *value);

/* the same for the renderer (TASK193, FIX508). Where it refuses a value that */
/* the player wrote over a server's, the value is the server's again */

void Cvar_SetValueByRenderer(const char *var_name, float value);

/* the same for a number, written as Cvar_SetValue writes it (TASK374) */

void Cvar_RendererRead(qboolean started);

/* the client calls it when the renderer has drawn a frame, and when it has */
/* started: what it has read by then it has not refused (FIX508) */

void Cvar_HoldMarks(qboolean hold);

/* around writes that put another value in a cvar for a moment, and the one */
/* that was there back: what the renderer has not read yet stays as it was */

qboolean Cvar_LoadWrote(const char *var_name);

/* true if the value came from the config files that the engine ran, at its */
/* start or for another game directory, and nothing has changed it since */

cvar_t *Cvar_ForceSet(const char *var_name, const char *value);

/* will set the variable even if NOSET or LATCH */

cvar_t *Cvar_FullSet(const char *var_name, const char *value, int flags);

void Cvar_SetValue(const char *var_name, float value);

/* expands value to a string and calls Cvar_Set */

void Cvar_SetByPlayer(const char *var_name, const char *value);

/* Cvar_Set for a value the player chose in a menu: it is the player's */
/* from now on, and saved, also where a server wrote the cvar (FIX426). */
/* One that the engine has lent takes it once that is over (FIX548) */

void Cvar_ForceSetByPlayer(const char *var_name, const char *value);

/* the same with Cvar_ForceSet: a latched cvar takes it at once */

void Cvar_SetValueByPlayer(const char *var_name, float value);

/* the same for a number, written as Cvar_SetValue writes it (FIX443) */

void Cvar_NumberText(char *val, int size, float value);

/* that text */

qboolean Cvar_SetByServer(const char *var_name, const char *value);

/* Cvar_Set for a value that a server's message gives, outside every */
/* line: the value is the server's (Cvar_ServerWrote, FIX454). False if the */
/* server has changed the game directory too often in this frame, and does not */
/* change it now (Cbuf_MayChangeGame, FIX516) */

void Cvar_SetBack(const char *var_name, const char *value, int whose);

/* Cvar_Set for a value that the engine read out of a cvar earlier and */
/* writes back: whose is what Cvar_ServerWrote said of it then, a TEXT_*, */
/* and decides alone whose the value is */

void Cvar_SetFrom(const char *var_name, const char *value, const char *from);
void Cvar_SetValueFrom(const char *var_name, float value, const char *from);

/* Cvar_Set and Cvar_SetValue for what the engine derives from the cvar from: */
/* it is whose that one's value is, and where that is a server the player's */
/* own stays in config.cfg (FIX482) */

const char *Cvar_StricterOf(const char *a, const char *b);

/* from, for a value that is derived from two cvars: the one whose owner may */
/* do less */

float Cvar_PlayersNumber(const char *var_name);

/* the player's own number, also while a server's is in force: the one that */
/* config.cfg keeps, or else the default */

cvar_t *Cvar_SetByGame(const char *var_name, const char *value, qboolean force);

/* Cvar_Set or Cvar_ForceSet for the game module: a text that is no */
/* number counts as a server's, since it may come out of a level */

void Cvar_RestoreGame(void);

/* the game directory of the player again, when a connection ends */

void Cvar_GameChanges(qboolean base);

/* the engine calls it before another game directory comes into use: a server */
/* that chose it does not make the engine forget to save the cvar (FIX530) */

void Cvar_GameChanged(void);

/* the engine calls it before the config files of a new game directory run: */
/* what the change of the cvar still owes is done, whatever they do (FIX529) */

qboolean Cvar_Exists(const char *var_name);

/* is there a cvar of that name, as a line would find it */

qboolean Cvar_IsPlayerOnly(const char *var_name);

/* one that no line of a server's may write, registered yet or not */

void Cvar_PutBack(const char *var_name, const char *value, int whose);

/* the value the cvar had before, and its writer: a server's line, or not */

typedef struct
{
	char value[64]; /* "" if none is known */
	qboolean saved; /* config.cfg has it, and not the server's */
} cvar_own_t;

cvar_own_t Cvar_OwnUnder(const char *var_name);
void Cvar_PutBackWhole(const char *var_name, const char *value, int whose,
		const cvar_own_t *own);

/* the player's own value under a server's, read together with the value and */
/* its writer, and Cvar_PutBack of all three (TASK379) */

const char *Cvar_AfterLoan(const char *var_name, int *whose, cvar_own_t *own);
float Cvar_ValueAfterLoan(const char *var_name);
void Cvar_PutBackAfterLoan(const char *var_name, const char *value, int whose,
		const cvar_own_t *own);

/* the value, its writer and the own one under it that a cvar has once the */
/* engine has given it back (Cvar_Borrow), and Cvar_PutBackWhole of that; */
/* with nothing lent, those of the cvar (FIX544). A menu shows this value */

float Cvar_VariableValue(const char *var_name);

/* returns 0 if not defined or non numeric */

const char *Cvar_VariableString(const char *var_name);

/* returns an empty string if not defined */

qboolean Cvar_IsSecret(const char *var_name);

/* true if the cvar holds a secret of the player's, whose value no line */
/* of a server's takes (FIX454) */

int Cvar_ServerWrote(const char *var_name);

/* not TEXT_PLAYER if a server's line or message wrote the value the cvar */
/* holds and neither the player's text nor Cvar_SetByPlayer has written it */
/* since: whose it is, TEXT_GAME, TEXT_LINE, TEXT_SERVER or TEXT_BOTH */
/* (FIX158, FIX455, FIX456). vstr */
/* queues it as that server's text, and a line that expands it with $ is */
/* that server's. */
/* This is the one place that says so; gamedir goes with game (FIX454). */

const char *Cvar_ServerReplaced(const char *var_name);

/* the value such a server line replaced, the first of them; "" if none */
/* is known (FIX444): a menu asks it whether the player had the number. */
/* The string is valid until the next write of that cvar: a caller that */
/* needs it longer copies it. */

const char *Cvar_OwnString(const char *var_name);

/* the player's own value for a file that they save, never a server's and */
/* never one that the engine lent: "" if none is known (TASK379) */

void Cvar_Borrow(const char *var_name, const char *value);
void Cvar_GiveBack(const char *var_name);
int Cvar_LentWrites(void);

/* how often a line with a server's bytes in it, a demo's text too, has */
/* changed the value of a cvar that was borrowed then. What the renderer */
/* writes in such a line does not count (TASK374). */

/* sets a registered cvar for the engine's use (FIX483). Until GiveBack, */
/* the configuration has the value from before, and the player's text sets */
/* that one; a server's text and the engine still set the cvar itself. */
/* With a value, only for a plain cvar: not one that is CVAR_NOSET or */
/* CVAR_LATCH, or that a server's line created. */
/* A NULL value sets nothing and is for good: the cvar holds what the */
/* engine reports, no setting, and is never saved. */

char *Cvar_CompleteVariable(char *partial);

/* attempts to match a partial variable name for command line completion */
/* returns NULL if nothing fits */

void Cvar_GetLatchedVars(void);

/* any CVAR_LATCHED variables that have been set will now take effect */

void Cvar_SavedAdd(const char *var_name, const char *value);
void Cvar_SavedApply(void);
void Cvar_SavedReport(void);
void Cvar_SavedDrop(void);

/* a loaded savegame's cvars: Add keeps a value, Apply sets the kept values */
/* whose cvars are CVAR_LATCH, Cvar_Get sets one when it registers its */
/* cvar as CVAR_LATCH, Report names those that still wait, and Drop */
/* forgets them, when their game ends */

qboolean Cvar_Command(void);

/* called by Cmd_ExecuteString when Cmd_Argv(0) doesn't match a known */
/* command.  Returns true if the command was a variable reference that */
/* was handled. (print or change) */

void Cvar_WriteVariables(FILE *f);

/* writes lines containing "set variable value" for all variables */
/* with the archive flag set to true, but not what a server wrote or gave */
/* rise to (Cvar_SetFrom), and not the value Cvar_Borrow set. */

void Cvar_Init(void);

void Cvar_Fini(void);

char *Cvar_Userinfo(void);

/* returns an info string containing all the CVAR_USERINFO cvars */

char *Cvar_Serverinfo(void);

/* returns an info string containing all the CVAR_SERVERINFO cvars */

extern qboolean userinfo_modified;
/* this is set each time a CVAR_USERINFO variable is changed */
/* so that the client knows to send it to the server */

/* NET */

#define PORT_ANY -1
#define MAX_MSGLEN 1400             /* max length of a message */
#define PACKET_HEADER 10            /* two ints and a short */

typedef enum
{
	NA_LOOPBACK,
	NA_BROADCAST,
	NA_IP,
	NA_IPX,
	NA_BROADCAST_IPX,
	NA_IP6,
	NA_MULTICAST6
} netadrtype_t;

typedef enum {NS_CLIENT, NS_SERVER} netsrc_t;

typedef struct
{
	netadrtype_t type;
	byte ip[16];
	unsigned int scope_id;
	byte ipx[10];

	unsigned short port;
} netadr_t;

void NET_Init(void);
void NET_Shutdown(void);

void NET_Config(qboolean multiplayer);

qboolean NET_GetPacket(netsrc_t sock, netadr_t *net_from,
		sizebuf_t *net_message);
void NET_SendPacket(netsrc_t sock, int length, void *data, netadr_t to);

qboolean NET_CompareAdr(netadr_t a, netadr_t b);
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b);
qboolean NET_IsLocalAddress(netadr_t adr);
char *NET_AdrToString(netadr_t a);
qboolean NET_StringToAdr(const char *s, netadr_t *a);
void NET_Sleep(int msec);

/*=================================================================== */

#define OLD_AVG 0.99
#define MAX_LATENT 32

typedef struct
{
	qboolean fatal_error;

	netsrc_t sock;

	int dropped;                    /* between last packet and previous */

	int last_received;              /* for timeouts */
	int last_sent;                  /* for retransmits */

	netadr_t remote_address;
	int qport;                      /* qport value to write when transmitting */

	/* sequencing variables */
	int incoming_sequence;
	int incoming_acknowledged;
	int incoming_reliable_acknowledged;         /* single bit */

	int incoming_reliable_sequence;             /* single bit, maintained local */

	int outgoing_sequence;
	int reliable_sequence;                  /* single bit */
	int last_reliable_sequence;             /* sequence number of last send */

	/* reliable staging and holding areas */
	sizebuf_t message;          /* writing buffer to send to server */
	byte message_buf[MAX_MSGLEN - 16];          /* leave space for header */

	/* message is copied to this buffer when it is first transfered */
	int reliable_length;
	byte reliable_buf[MAX_MSGLEN - 16];         /* unacked reliable message */
} netchan_t;

extern netadr_t net_from;
extern sizebuf_t net_message;
extern byte net_message_buffer[MAX_MSGLEN];

void Netchan_Init(void);
void Netchan_Setup(netsrc_t sock, netchan_t *chan, netadr_t adr, int qport);

qboolean Netchan_NeedReliable(netchan_t *chan);
void Netchan_Transmit(netchan_t *chan, int length, byte *data);
void Netchan_OutOfBand(int net_socket, netadr_t adr, int length, byte *data);
void Netchan_OutOfBandPrint(int net_socket, netadr_t adr, char *format, ...);
qboolean Netchan_Process(netchan_t *chan, sizebuf_t *msg);

qboolean Netchan_CanReliable(netchan_t *chan);

/* CMODEL */

#include "files.h"

cmodel_t *CM_LoadMap(const char *name, qboolean clientload, unsigned *checksum);
cmodel_t *CM_InlineModel(const char *name);       /* *1, *2, etc */

int CM_NumClusters(void);
int CM_NumInlineModels(void);
char *CM_EntityString(void);

/* creates a clipping hull for an arbitrary box */
int CM_HeadnodeForBox(vec3_t mins, vec3_t maxs);

/* returns an ORed contents mask */
int CM_PointContents(const vec3_t p, int headnode);
int CM_TransformedPointContents(const vec3_t p, int headnode,
		vec3_t origin, vec3_t angles);

trace_t CM_BoxTrace(const vec3_t start, const vec3_t end, const vec3_t mins,
		const vec3_t maxs, int headnode, int brushmask);
trace_t CM_TransformedBoxTrace(const vec3_t start, const vec3_t end,
		const vec3_t mins, const vec3_t maxs, int headnode,
		int brushmask, const vec3_t origin, const vec3_t angles);

byte *CM_ClusterPVS(int cluster);
byte *CM_ClusterPHS(int cluster);

int CM_PointLeafnum(const vec3_t p);

/* call with topnode set to the headnode, returns with topnode */
/* set to the first node that splits the box */
int CM_BoxLeafnums(vec3_t mins, vec3_t maxs, int *list,
		int listsize, int *topnode);

int CM_LeafContents(int leafnum);
int CM_LeafCluster(int leafnum);
int CM_LeafArea(int leafnum);

void CM_SetAreaPortalState(int portalnum, qboolean open);
qboolean CM_AreasConnected(int area1, int area2);

int CM_WriteAreaBits(byte *buffer, int area);
qboolean CM_HeadnodeVisible(int headnode, const byte *visbits);

void CM_WritePortalState(FILE *f);

/* PLAYER MOVEMENT CODE */

extern float pm_airaccelerate;

void Pmove(pmove_t *pmove);

/* FILESYSTEM */

#define SFF_INPACK 0x20

typedef int fileHandle_t;

typedef enum
{
	FS_READ,
	FS_WRITE,
	FS_APPEND
} fsMode_t;

typedef enum
{
	FS_SEEK_CUR,
	FS_SEEK_SET,
	FS_SEEK_END
} fsOrigin_t;

typedef enum
{
	FS_SEARCH_PATH_EXTENSION,
	FS_SEARCH_BY_FILTER,
	FS_SEARCH_FULL_PATH
} fsSearchType_t;

void FS_DPrintf(const char *format, ...);
int FS_FOpenFile(const char *name, fileHandle_t *f, qboolean gamedir_only);
void FS_FCloseFile(fileHandle_t f);
qboolean FS_TrackNameValid(const char *track);
int FS_Read(void *buffer, int size, fileHandle_t f);
int FS_FRead(void *buffer, int size, int count, fileHandle_t f);

// returns the filename used to open f, but (if opened from pack) in correct case
// returns NULL if f is no valid handle
const char* FS_GetFilenameForHandle(fileHandle_t f);

strlist_t FS_ListFiles(const char *findname,
		unsigned musthave, unsigned canthave);
strlist_t FS_ListFiles2(const char *findname,
		unsigned musthave, unsigned canthave);
qboolean FS_AnyInPacks(int (*wanted)(const char *name));

void FS_InitFilesystem(void);
void FS_ShutdownFilesystem(void);
qboolean FS_GameDirValid(const char *name);
void FS_BuildGameSpecificSearchPath(const char *dir);
const char *FS_Gamedir(void);
const char *FS_NextPath(const char *prevpath);
int FS_LoadFile2(const char *path, void **buffer, int pad);
int FS_LoadFile(const char *path, void **buffer);
#define FS_FileExists(path) (FS_LoadFile2(path, NULL, 0) >= 0)
qboolean FS_FileInGamedir(const char *file);
/* whether a server sent the file: asks, says so from now on, or no longer */
typedef enum { SENT_ASK, SENT_MARK, SENT_CLEAR } sentfile_t;
qboolean FS_ServerFile(FILE *f, sentfile_t what);
/* whether a server sent the file that FS_FOpenFile found last (FIX514) */
extern qboolean file_from_server;

/* The kind of a file, for the allow_download settings (FIX537) */
typedef enum
{
	DL_OTHER,  /* a picture, say: allow_download alone decides */
	DL_MAP,
	DL_MAPART, /* the sky and the wall textures, which go with the maps */
	DL_MODEL,  /* the sprites too */
	DL_PLAYER,
	DL_SOUND,
	DL_SAVE,   /* the savegames, which neither side downloads (FIX539) */
	DL_UNSURE  /* the volume decides which of them it is */
} dlkind_t;

dlkind_t FS_DownloadKind(const char *name);
const char *FS_DownloadOff(const char *name);
qboolean FS_AddPAKFromGamedir(const char *pak);
const char* FS_GetNextRawPath(const char* lastRawPath);
strlist_t FS_ListMods(void);

/* the game library that Sys_GetGameAPI looks for in a game directory */
#if defined(_WIN32)
#define GAMELIBNAME "game.dll"
#elif defined(__APPLE__)
#define GAMELIBNAME "game.dylib"
#else
#define GAMELIBNAME "game.so"
#endif
qboolean FS_ModNeedsLibrary(const char *name);

/* The game data folder a player chose on macOS (TASK361): the macOS client
   and the unit tests only, see src/common/filesystem.c. */
#define DATADIR_FILE "datadir.path"

typedef enum
{
	DATADIR_CHOSEN,   /* the player chose a folder */
	DATADIR_DECLINED, /* the player quit or cancelled */
	DATADIR_FAILED    /* the window could not be shown */
} dataDirAnswer_t;

/* Asks the player for a folder. dir is set only for DATADIR_CHOSEN. */
typedef dataDirAnswer_t (*fsAskDataDir_t)(const char *text, char *dir, size_t len);

qboolean FS_ReadDataDir(char *dir, size_t len);
qboolean FS_WriteDataDir(const char *dir);
qboolean FS_FindGameData(void);
dataDirAnswer_t FS_AskGameData(fsAskDataDir_t ask);
void FS_ChooseGameData(qboolean (*opened)(void), fsAskDataDir_t ask);
void FS_RequireGameData(void);

/* src/client/vid/vid.c, the macOS client only */
qboolean VID_OpenedByFinder(void);
dataDirAnswer_t VID_AskDataDir(const char *text, char *dir, size_t len);

/* a null buffer will just return the file length without loading */
/* a -1 length is not present */

/* properly handles partial reads */

void FS_FreeFile(void *buffer);
void FS_CreatePath(const char *path);
qboolean FS_CreatePathTry(const char *path);
qboolean FS_CreatePathTryKept(const char *path, size_t *there);
qboolean FS_CreatePathTryNamed(const char *path, size_t *there);
qboolean FS_CreatePathChecked(const char *path, size_t baselen, size_t *there);
void FS_RemoveCreatedPath(const char *path, size_t there);
qboolean FS_SafeRelativeName(const char *name);

/* MISC */

#define ERR_FATAL 0         /* exit the entire game with a popup window */
#define ERR_DROP 1          /* print to console and disconnect from game */
#define ERR_QUIT 2          /* not an error, just a normal exit */

#define EXEC_NOW 0          /* don't return until completed */
#define EXEC_INSERT 1       /* insert at current position, but don't run yet */
#define EXEC_APPEND 2       /* add to end of the command buffer */

#define PRINT_ALL 0
#define PRINT_DEVELOPER 1   /* only print when "developer 1" */

void Com_BeginRedirect(int target, char *buffer, int buffersize, void (*flush)(int, char *));
void Com_EndRedirect(void);
void Com_Printf(const char *fmt, ...) PRINTF_ATTR(1, 2);
void Com_DPrintf(const char *fmt, ...) PRINTF_ATTR(1, 2);
void Com_VPrintf(int print_level, const char *fmt, va_list argptr); /* print_level is PRINT_ALL, PRINT_DEVELOPER or PRINT_REPORT */
void Com_MDPrintf(const char *fmt, ...) PRINTF_ATTR(1, 2);
YQ2_ATTR_NORETURN_FUNCPTR void Com_Error(int code, const char *fmt, ...) PRINTF_ATTR(2, 3);
qboolean Com_InError(void);
YQ2_ATTR_NORETURN void Com_Quit(void);

/* Ugly work around for unsupported
 * format specifiers unter mingw. */
#ifdef WIN32
#define YQ2_COM_PRId64 "%I64d"
#define YQ2_COM_PRIdS "%Id"
#else
#define YQ2_COM_PRId64 "%ld"
#define YQ2_COM_PRIdS "%zd"
#endif

// terminate yq2 (with Com_Error()) if VAR is NULL (after malloc() or similar)
// and print message about it
#define YQ2_COM_CHECK_OOM(VAR, ALLOC_FN_NAME, ALLOC_SIZE) \
	if(VAR == NULL) { \
		Com_Error(ERR_FATAL, "%s for " YQ2_COM_PRIdS " bytes failed in %s() (%s == NULL)! Out of Memory?!\n", \
		                     ALLOC_FN_NAME, (size_t)ALLOC_SIZE, __func__, #VAR); }

int Com_ServerState(void);              /* this should have just been a cvar... */
void Com_SetServerState(int state);

unsigned Com_BlockChecksum(const void *buffer, int length);
byte COM_BlockSequenceCRCByte(const byte *base, int length, int sequence);

extern cvar_t *developer;
extern cvar_t *modder;
extern cvar_t *dedicated;
extern cvar_t *host_speeds;
extern cvar_t *log_stats;

/* External entity files. */
extern cvar_t *sv_entfile;

/* Hack for portable client */
extern qboolean is_portable;

/* Hack for external datadir, this is where baseq2 is located */
extern char datadir[MAX_OSPATH];

/* Hack for external datadir, this is the NAME of the folder where config
 * and save files are located */
extern char cfgdir[MAX_OSPATH];

/* Hack for working 'game' cmd */
extern char userGivenGame[MAX_QPATH];
void CleanCachedMapsList(void);

extern FILE *log_stats_file;

/* host_speeds times */
extern int time_before_game;
extern int time_after_game;
extern int time_before_ref;
extern int time_after_ref;

#include "zone.h"

void Qcommon_Init(int argc, char **argv);
void Qcommon_ExecConfigs(qboolean addEarlyCmds);
void Qcommon_ExecDueConfigs(void);
void Qcommon_ConfigNotLoaded(void);
qboolean Qcommon_ConfigAsked(const char *text);
void Qcommon_ConfigLoaded(void);
void Qcommon_ConfigWritten(void);
qboolean Qcommon_ConfigMayBeWritten(void);
const char* Qcommon_GetInitialGame(void);
void Qcommon_Shutdown(void);

#define NUMVERTEXNORMALS 162
extern vec3_t bytedirs[NUMVERTEXNORMALS];

/* this is in the client code, but can be used for debugging from server */
void SCR_DebugGraph(float value, int color);

/* CLIENT / SERVER SYSTEMS */

void CL_Init(void);
void CL_Drop(void);
qboolean CL_DropChangesGame(void);
void CL_Shutdown(void);
void CL_Frame(int packetdelta, int renderdelta, int timedelta, qboolean packetframe, qboolean renderframe);
void Con_Print(char *text);
void Con_PrintReport(char *text);
void SCR_BeginLoadingPlaque(void);

void SV_Init(void);
void SV_Shutdown(char *finalmsg, qboolean reconnect);
qboolean SV_RunsGame(void);
void SV_Frame(int usec);

/* What a savegame slot holds, for the load and save menus. A damaged
   save is one that `load` refuses for its server.ssv. */
typedef enum
{
	SAVE_EMPTY,
	SAVE_DAMAGED,
	SAVE_GOOD
} savestate_t;

/* the comment field of server.ssv: part of the savegame format */
#define SAVE_COMMENT_CHARS 32

savestate_t SV_SaveSlotState(const char *slot, char comment[SAVE_COMMENT_CHARS]);
void SV_DeleteSave(const char *slot);

/* How the last demo ended, for the pin harness: nothing has ended yet,
   it reached its end marker, or the file ended before the marker. */
#define DEMOEND_NONE 0
#define DEMOEND_MARKER 1
#define DEMOEND_CUT 2
int SV_DemoEnd(void);
void SV_DemoEndReset(void);

/* ======================================================================= */

// Platform specific functions.

// system.c
char *Sys_ConsoleInput(void);
void Sys_ConsoleOutput(char *string);
YQ2_ATTR_NORETURN void Sys_Error(const char *error, ...);
YQ2_ATTR_NORETURN void Sys_Quit(void);
void Sys_Init(void);
char *Sys_GetHomeDir(void);
/* Unix backend only: the app sandbox home dir and the missing game data text. */
qboolean Sys_SandboxHomeDir(const char *home, char *out, size_t len);
qboolean Sys_PakCaseMismatch(const char *dir, char *out, size_t len);
void Sys_MissingDataMessage(const char *dir, char *out, size_t len);
extern qboolean sys_sandbox_home;
#ifdef YQ2_UNIT_TESTS
/* Unix backend only, for tests/unit: forget the cached home directory.
   Built only into the unit-test objects. */
void Sys_ForgetHomeDir(void);
/* For tests/unit: what Sys_GetBinaryDir returns, when it is set. */
extern const char *sys_test_binary_dir;
#endif
void Sys_Remove(const char *path);
int Sys_Rename(const char *from, const char *to);
qboolean Sys_LockDir(const char *path, int *lock);
void Sys_UnlockDir(int lock);
qboolean Sys_FileId(FILE *f, unsigned long long id[2]);
void Sys_RemoveDir(const char *path);
long long Sys_Microseconds(void);
void Sys_Nanosleep(int);
void Sys_GetRandomBytes(void *buf, size_t len);
void *Sys_GetProcAddress(void *handle, const char *sym);
void Sys_FreeLibrary(void *handle);
void *Sys_LoadLibrary(const char *path, const char *sym, void **handle);
void *Sys_GetGameAPI(void *parms);
void Sys_UnloadGame(void);
void Sys_GetWorkDir(char *buffer, size_t len);
qboolean Sys_SetWorkDir(char *path);
qboolean Sys_Realpath(const char *in, char *out, size_t size);

// Windows only (system.c)
#ifdef _WIN32
void Sys_RedirectStdout(void);
void Sys_SetHighDPIMode(void);
#endif

// misc.c
const char *Sys_GetBinaryDir(void);
void Sys_SetupFPU(void);

/* ======================================================================= */

/* stringlist_t API
 * Store strings in a dynamic array
 */

typedef struct
{
	char **lst;
	int n;
	int cap;
} stringlist_t;

/* Frees all dynamic memory and initializes the data structure back to zero */
void StringList_Free(stringlist_t *sl);

/* Looks for string s in the list.
 * If s is NULL, returns the next free spot in the list.
 * Otherwise returns index of s found in the list.
 * Returns length of list + 1 if nothing was found.
*/
int StringList_Find(const stringlist_t *sl, const char *s);

/* Returns true if s is in the list, false otherwise */
qboolean StringList_IsInList(const stringlist_t *sl, const char *s);

/* Adds s to the first free spot in the list, resizes if necessary */
void StringList_Add(stringlist_t *sl, const char *s);

#define StringList_Len(sl) (sl)->n
#define StringList_Elem(sl, i) (sl)->lst[i]

#endif
