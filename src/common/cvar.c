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
 * The Quake II CVAR subsystem. Implements dynamic variable handling.
 *
 * =======================================================================
 */

#include "header/common.h"
#include "header/cvar_reports.h"

cvar_t *cvar_vars;


typedef struct
{
	char *old;
	char *new;
} replacement_t;

/* An ugly hack to rewrite CVARs loaded from config.cfg */
static const replacement_t replacements[] = {
	{"cd_shuffle", "ogg_shuffle"},
	{"cl_anglekicks", "cl_kickangles"},
	{"cl_drawfps", "cl_showfps"},
	{"gl_drawentities", "r_drawentities"},
	{"gl_drawworld", "r_drawworld"},
	{"gl_fullbright", "r_fullbright"},
	{"gl_lerpmodels", "r_lerpmodels"},
	{"gl_lightlevel", "r_lightlevel"},
	{"gl_norefresh", "r_norefresh"},
	{"gl_novis", "r_novis"},
	{"gl_speeds", "r_speeds"},
	{"gl_clear", "r_clear"},
	{"gl_consolescale", "r_consolescale"},
	{"gl_hudscale", "r_hudscale"},
	{"gl_menuscale", "r_scale"},
	{"gl_customheight", "r_customheight"},
	{"gl_customwidth", "r_customheight"},
	{"gl_dynamic", "gl1_dynamic"},
	{"gl_farsee", "r_farsee"},
	{"gl_flashblend", "gl1_flashblend"},
	{"gl_lockpvs", "r_lockpvs"},
	{"gl_maxfps", "vid_maxfps"},
	{"gl_mode", "r_mode"},
	{"gl_modulate", "r_modulate"},
	{"gl_overbrightbits", "gl1_overbrightbits"},
	{"gl_particle_min_size", "gl1_particle_min_size"},
	{"gl_particle_max_size", "gl1_particle_max_size"},
	{"gl_particle_size", "gl1_particle_size"},
	{"gl_particle_att_a", "gl1_particle_att_a"},
	{"gl_particle_att_b", "gl1_particle_att_b"},
	{"gl_particle_att_c", "gl1_particle_att_c"},
	{"gl_pointparameters", "gl1_pointparameters"},
	{"gl_stencilshadows", "gl1_stencilshadows"},
	{"gl_swapinterval", "r_vsync"},
	{"gl_msaa_samples", "r_msaa_samples"},
	{"gl_nolerp_list", "r_nolerp_list"},
	{"gl_retexturing", "r_retexturing"},
	{"gl_shadows", "r_shadows"},
	{"gl_anisotropic", "r_anisotropic"},
	{"gl_lightmap", "r_lightmap"},
	{"gl1_polyblend", "gl_polyblend"},
	{"gl_cull", "r_cull"},
	{"intensity", "gl1_intensity"}
};

/* An ugly hack to rewrite changed CVARs */
static const char *
Cvar_CheckReplacement(const char *var_name, qboolean msg)
{
	const replacement_t *r;

	for (r = replacements; r < ARREND(replacements); r++)
	{
		if (!strcmp(var_name, r->old))
		{
			if (msg)
			{
				Com_Printf("cvar %s is deprecated, use %s instead\n",
					r->old, r->new);
			}

			return r->new;
		}
	}

	return var_name;
}

static char *
Cvar_CopyString(char *old_str, const char *new_value)
{
	size_t ol, nl;

	if (!new_value)
	{
		new_value = "";
	}

	if (!old_str)
	{
		return CopyString(new_value);
	}

	ol = Z_BlockSize(old_str);
	nl = strlen(new_value) + 1;

	if (nl > ol)
	{
		old_str = Z_Realloc(old_str, nl);
	}

	strcpy(old_str, new_value);

	return old_str;
}

static qboolean
Cvar_InfoValidate(const char *s)
{
	if (strstr(s, "\\"))
	{
		return false;
	}

	if (strstr(s, "\""))
	{
		return false;
	}

	if (strstr(s, ";"))
	{
		return false;
	}

	return true;
}

cvar_t *
Cvar_FindVar(const char *var_name)
{
	cvar_t *var;

	for (var = cvar_vars; var; var = var->next)
	{
		if (!strcmp(var_name, var->name))
		{
			return var;
		}
	}

	return NULL;
}

static qboolean
Cvar_IsFloat(const char *s)
{
	int dot = '.';

	if (*s == '-')
	{
		s++;
	}

	if (!*s)
	{
		return false;
	}

	do {
		int c;

		c = *s++;

		if (c == dot)
		{
			dot = 0;
		}
		else if (c < '0' || c > '9')
		{
			return false;
		}
	} while (*s);

	return true;
}

qboolean
Cvar_Exists(const char *var_name)
{
	return Cvar_FindVar(Cvar_CheckReplacement(var_name, true)) != NULL;
}

float
Cvar_VariableValue(const char *var_name)
{
	const cvar_t *var;

	var = Cvar_FindVar(Cvar_CheckReplacement(var_name, true));

	if (!var)
	{
		return 0;
	}

	return strtod(var->string, (char **)NULL);
}

const char *
Cvar_VariableString(const char *var_name)
{
	const cvar_t *var;

	var = Cvar_FindVar(Cvar_CheckReplacement(var_name, true));

	return var ? var->string : "";
}

/*
 * If the variable already exists, the value will not be set
 * The flags will be or'ed in if the variable exists.
 */
static cvar_t *
Cvar_AddToList(const char *var_name, const char *var_value, int flags)
{
	cvar_t *var;
	cvar_t **pos;

	var = Z_Malloc(sizeof(*var));

	var->name = CopyString(var_name);
	var->string = CopyString(var_value);
	var->default_string = CopyString(var_value);
	var->flags = flags;
	var->modified = true;
	var->value = strtod(var_value, (char **)NULL);

	pos = &cvar_vars;

	while (*pos && strcmp((*pos)->name, var->name) < 0)
	{
		pos = &(*pos)->next;
	}

	var->next = *pos;
	*pos = var;

	return var;
}

/*
 * The game cvar never holds a value FS_GameDirValid refuses (FIX173):
 * the filesystem and the music lister build paths from it, and
 * userGivenGame, which a disconnect restores, is copied from it. Every
 * write of a value goes through Cvar_GetNew, Cvar_Get, Cvar_SetVar
 * (Cvar_Set, Cvar_ForceSet, the console, a latched write) or
 * Cvar_FullSet, which ask this first; the latched value Cvar_GetLatchedVars
 * applies was asked when it was written.
 */
static qboolean
Cvar_RefusedGameValue(const char *var_name, const char *value)
{
	char shown[41];
	size_t i;

	if (strcmp(var_name, "game") != 0 || FS_GameDirValid(value))
	{
		return false;
	}

	/* The value is a server's text: control bytes and 0x7f or above
	   are shown as '?'. */
	for (i = 0; i < sizeof(shown) - 1 && value[i]; i++)
	{
		unsigned char c = (unsigned char)value[i];

		shown[i] = (c < 0x20 || c >= 0x7f) ? '?' : (char)c;
	}

	shown[i] = '\0';
	Com_Printf("game: refused \"%s\", not a single directory name.\n", shown);
	return true;
}

static cvar_t *
Cvar_GetNew(const char *var_name, const char *var_value, int flags)
{
	if (!var_value)
	{
		return NULL;
	}

	if (Cvar_RefusedGameValue(var_name, var_value))
	{
		var_value = "";
	}

	if (flags & (CVAR_USERINFO | CVAR_SERVERINFO))
	{
		if (!Cvar_InfoValidate(var_name))
		{
			Com_Printf("invalid info cvar name\n");
			return NULL;
		}

		if (!Cvar_InfoValidate(var_value))
		{
			Com_Printf("invalid info cvar value\n");
			return NULL;
		}
	}

	// if $game is the default one ("baseq2"), then use "" instead because
	// other code assumes this behavior (e.g. FS_BuildGameSpecificSearchPath())
	if (strcmp(var_name, "game") == 0 && strcmp(var_value, BASEDIRNAME) == 0)
	{
		var_value = "";
	}

	return Cvar_AddToList(var_name, var_value, flags);
}

/*
 * The cvars of the savegame that was loaded (FIX103, FIX287). A save
 * holds the CVAR_LATCH cvars, but its file can name any, and it is read
 * before the game registers its own (skill, maxentities, a mod's). So the
 * file sets nothing by itself: a value waits here until its cvar is known
 * to be latched, at once (Cvar_SavedApply) or when the game registers it
 * (Cvar_Get), which a mod may do as late as when the player enters. What
 * waits ends with its game (Cvar_SavedDrop).
 */
typedef struct cvar_saved_s
{
	struct cvar_saved_s *next;
	char *name;
	char *value;
} cvar_saved_t;

static cvar_saved_t *cvar_saved;

static qboolean Cvar_SetVar(cvar_t *var, const char *value, qboolean force);
static void Cvar_EngineGaveFlags(const char *var_name, int flags);

/*
 * Whose the next write is, if it changes the value: of the line that runs,
 * if one does, or the server's or the player's whatever line runs, where
 * the engine writes a value that it had from one of them (FIX454).
 * Cvar_NoteWriter takes it, for one write.
 */
typedef enum
{
	WRITER_LINE,
	WRITER_SERVER,
	WRITER_GAME,   /* the module of the game that runs here (FIX455) */
	WRITER_PLAYER
} cvar_writer_t;

static cvar_writer_t cvar_writer;

/* whose a WRITER_SERVER's value is, a TEXT_* (Cvar_SetBack) */
static int cvar_writer_owner;

/* Whose the write is that comes now: WRITER_LINE is the engine's own,
   outside every line, which nobody's text has chosen. The module's is a
   server's (Cvar_WriterOwner says which). */
static cvar_writer_t
Cvar_Writer(void)
{
	if (cvar_writer == WRITER_GAME)
	{
		return WRITER_SERVER;
	}

	if (cvar_writer != WRITER_LINE || !Cmd_ExecutingLine())
	{
		return cvar_writer;
	}

	return Cbuf_ExecutingServerText() ? WRITER_SERVER : WRITER_PLAYER;
}

/* Which server's a write is that Cvar_Writer calls a server's (FIX455). */
static int
Cvar_WriterOwner(void)
{
	const int owner = Cbuf_ExecutingServerText();

	return (cvar_writer == WRITER_SERVER) ? cvar_writer_owner :
		(cvar_writer == WRITER_GAME) ? Q_max(owner, TEXT_GAME) : owner;
}

static cvar_saved_t **
Cvar_FindSaved(const char *var_name)
{
	cvar_saved_t **s;

	for (s = &cvar_saved; *s && strcmp((*s)->name, var_name); s = &(*s)->next)
	{
	}

	return s;
}

static void
Cvar_FreeSaved(cvar_saved_t **s)
{
	cvar_saved_t *gone = *s;

	*s = gone->next;
	Z_Free(gone->name);
	Z_Free(gone->value);
	Z_Free(gone);
}

/* var is latched: it takes the value the savegame has for it, if any. The
   file does not say whose the value was, and it may have been a server's,
   so one that changes the cvar counts as a server's (FIX454). It may be the
   player's words as well, which no server's line sends: words of both
   (FIX456). */
static void
Cvar_SavedTake(cvar_t *var)
{
	cvar_saved_t **s = Cvar_FindSaved(var->name);

	if (*s)
	{
		/* the save was read from the game directory in use, so game stays
		   the name of that one: the write builds no search path. One that
		   waits latched goes, as any other cvar's does (FIX479) */
		const qboolean game = !strcmp(var->name, "game");

		cvar_writer = WRITER_SERVER;
		cvar_writer_owner = TEXT_BOTH;
		Cvar_SetVar(var, game ? var->string : (*s)->value, true);
		cvar_writer = WRITER_LINE; /* a refused write noted no writer */
		Cvar_FreeSaved(s);
	}
}

void
Cvar_SavedAdd(const char *var_name, const char *value)
{
	cvar_saved_t **s;

	var_name = Cvar_CheckReplacement(var_name, true);
	s = Cvar_FindSaved(var_name);

	/* the last value of a name counts */
	if (!*s)
	{
		*s = Z_Malloc(sizeof(**s));
		(*s)->name = CopyString(var_name);
	}

	(*s)->value = Cvar_CopyString((*s)->value, value);
}

void
Cvar_SavedApply(void)
{
	cvar_t *var;

	for (var = cvar_vars; var; var = var->next)
	{
		if (var->flags & CVAR_LATCH)
		{
			Cvar_SavedTake(var);
		}
	}
}

void
Cvar_SavedReport(void)
{
	cvar_saved_t *s;

	for (s = cvar_saved; s; s = s->next)
	{
		Com_Printf("server.ssv: %s is not set: no latched cvar has that name yet.\n",
				s->name);
	}
}

void
Cvar_SavedDrop(void)
{
	while (cvar_saved)
	{
		Cvar_FreeSaved(&cvar_saved);
	}
}

cvar_t *
Cvar_Get(const char *var_name, const char *var_value, int flags)
{
	cvar_t *var;

	if (!var_value)
	{
		return NULL;
	}

	if (flags & (CVAR_USERINFO | CVAR_SERVERINFO))
	{
		if (!Cvar_InfoValidate(var_name))
		{
			Com_Printf("invalid info cvar name\n");
			return NULL;
		}

		if (!Cvar_InfoValidate(var_value))
		{
			Com_Printf("invalid info cvar value\n");
			return NULL;
		}
	}

	var_name = Cvar_CheckReplacement(var_name, true);

	if (Cvar_RefusedGameValue(var_name, var_value))
	{
		var_value = "";
	}

	// if $game is the default one ("baseq2"), then use "" instead because
	// other code assumes this behavior (e.g. FS_BuildGameSpecificSearchPath())
	if (strcmp(var_name, "game") == 0 && strcmp(var_value, BASEDIRNAME) == 0)
	{
		var_value = "";
	}

	var = Cvar_FindVar(var_name);

	if (var)
	{
		var->flags |= flags;
		Cvar_EngineGaveFlags(var_name, flags);
		var->default_string = Cvar_CopyString(var->default_string, var_value);
	}
	else
	{
		var = Cvar_AddToList(var_name, var_value, flags);
	}

	if (flags & CVAR_LATCH)
	{
		Cvar_SavedTake(var);
	}

	return var;
}

/*
 * nextserver and nextdemo hold console text: SV_Map copies nextdemo
 * into nextserver, and SV_Nextserver queues nextserver from SV_Frame,
 * so it runs as the player's when a demo or cinematic ends. A line the
 * server sent may not set either (FIX153), or its text would come back
 * as the player's and pass the commands that refuse a server's use.
 * Every write of a value goes through Cvar_SetVar, Cvar_Set2 or
 * Cvar_FullSet, which ask this first. A server line that dropped server
 * text before the write (SV_Map's demo drop, CL_Drop in SV_InitGame) is
 * still the server's: Cbuf_DropServerText leaves the running line's
 * source alone.
 */
/* The cvars a server line may not write: the cvar side of the
   player-only registry (TASK284). A table here, by name, since cvar_t
   crosses the game API and takes no new field. The renderer's answers
   about the GPU and the display, by which the menu picks what it saves,
   are the rows of cvar_reports.h that say so (TASK381).
   tests/check-player-only-commands.sh holds both against its baseline. */
static const char *const cvar_playeronly[] = {
	"nextserver",
	"nextdemo",
	"vid_preset_saved",   /* TASK354: the player's values "restore" writes back, archived */
	"s_sdldriver",        /* FIX408: "disk" writes an unbounded sdlaudio.raw */
	"logfile",            /* FIX435: qconsole.log, with no bound on its size */
	"log_stats",          /* FIX435: stats.log, the same */
	"rcon_password",      /* FIX454: a secret of the player's (Cvar_IsSecret) */
	"rcon_address",       /* FIX454: where rcon sends it without a connection */
	"vid_gl3_taken",      /* TASK382: at 0 the next start writes the player's settings for Metal again */
	"vid_gpu_speed",      /* TASK374: the speed measured on this device, by which the presets are picked */
	"cl_md5_given",       /* TASK422: at 0 the next start switches the re-release's models on again */
	"allow_download",     /* FIX531: which files of a server's the player takes */
	"allow_download_maps",
	"allow_download_models",
	"allow_download_players",
	"allow_download_sounds",
};

qboolean
Cvar_IsPlayerOnly(const char *var_name)
{
	size_t i;

	for (i = 0; i < sizeof(cvar_playeronly) / sizeof(cvar_playeronly[0]); i++)
	{
		if (!strcmp(var_name, cvar_playeronly[i]))
		{
			return true;
		}
	}

	for (i = 0; i < sizeof(cvar_reports) / sizeof(cvar_reports[0]); i++)
	{
		if (cvar_reports[i].server && !strcmp(var_name, cvar_reports[i].name))
		{
			return true;
		}
	}

	return false;
}

static qboolean
Cvar_RefusedFromServer(const char *var_name)
{
	if (!Cbuf_ExecutingServerText() || !Cvar_IsPlayerOnly(var_name))
	{
		return false;
	}

	Com_Printf("%s may not be set by the server.\n", var_name);
	return true;
}

/*
 * True for a cvar that holds a secret of the player's: no line of a
 * server's takes its value, with $ or with vstr (Cmd_SecretRefused in
 * src/common/cmdparser.c, FIX454). This is the one place that says which
 * they are. A cvar added here goes into cvar_playeronly as well, which
 * guards its value and its flags. "password" is none: it is userinfo,
 * sent to every server.
 */
qboolean
Cvar_IsSecret(const char *var_name)
{
	return !strcmp(Cvar_CheckReplacement(var_name, false), "rcon_password");
}

/*
 * The cvars whose value a server line wrote (FIX158), by name: cvar_t
 * crosses the game API and takes no new field. vstr of such a cvar
 * queues its value as server text, and a line that expands it with $
 * runs as the server's (src/common/cmdparser.c), so a server that sets
 * `x "<gated command>"` cannot have it run as the player's text. It is
 * FIX156's rule for aliases and binds.
 */
typedef struct cvar_servermark_s
{
	struct cvar_servermark_s *next;
	char *name;
	qboolean waits; /* the player's value waits latched: the mark goes
	                   when the cvar takes it (Cvar_GetLatchedVars) */
	qboolean restored; /* and it is the one that Cvar_RestoreGame left */
	int owner;      /* which server's: a TEXT_* (FIX455) */
	char *replaced; /* Cvar_ServerReplaced */
	qboolean kept;  /* config.cfg has that one (Cvar_SetFrom) */
	float was;      /* in cvar_lostmarks: the server's number, */
	qboolean item;  /* and that a menu's item wrote over it last */
} cvar_servermark_t;

/*
 * The names of the cvars a server line created (FIX168): their
 * default_string is the server's value, so the player's reset or
 * resetall to it is not the player choosing a value. A name is added
 * once, and a cvar is never removed, so the list is bounded by the
 * cvar count.
 */
typedef struct cvar_serverdefault_s
{
	struct cvar_serverdefault_s *next;
	char *name;
	char *value; /* the value that created the cvar */
	int owner;   /* whose line did, a TEXT_* (FIX456) */
	int flags;   /* those that only a server's line gave it (Cvar_Set_f) */
} cvar_serverdefault_t;

static cvar_serverdefault_t *cvar_serverdefaults;

static cvar_servermark_t *cvar_servermarks;

/* The marks of values that the player has written over and the renderer has
   not read yet: it may still refuse the player's (Cvar_SetByRenderer, FIX508). */
static cvar_servermark_t *cvar_lostmarks;
static qboolean cvar_holding;	/* those stay as they are (Cvar_HoldMarks) */

static cvar_servermark_t **
Cvar_FindMarkIn(cvar_servermark_t **m, const char *var_name)
{
	for (; *m; m = &(*m)->next)
	{
		if (!strcmp((*m)->name, var_name))
		{
			return m;
		}
	}

	return NULL;
}

static cvar_servermark_t **
Cvar_FindServerMark(const char *var_name)
{
	return Cvar_FindMarkIn(&cvar_servermarks, var_name);
}

static void
Cvar_FreeServerMark(cvar_servermark_t *m)
{
	Z_Free(m->name);
	Z_Free(m->replaced);
	Z_Free(m);
}

static void
Cvar_FreeMarkIn(cvar_servermark_t **m)
{
	cvar_servermark_t *gone = *m;

	*m = gone->next;
	Cvar_FreeServerMark(gone);
}

/* The owner of a value that the engine writes back: that of the game that
   runs here becomes a server's, which may do less (FIX455), but not one of
   that server's own words, which it may have sent. The player's words in it
   stay theirs (FIX456). */
static int
Cvar_KeptOwner(int owner)
{
	return (owner == TEXT_GAME) ? TEXT_BOTH : owner;
}

/* The owner of a mark that stands for two values, one of each: another
   server's counts, and that the other holds the player's words or those of
   the game that runs here (FIX456). */
static int
Cvar_OwnerOfTwo(int a, int b)
{
	const int owner = Q_max(a, b);

	return ((owner & TEXT_SERVER) && a != b && Q_min(a, b) != TEXT_PLAYER) ?
		TEXT_BOTH : owner;
}

typedef struct cvar_borrowed_s cvar_borrowed_t;
static cvar_borrowed_t **Cvar_FindBorrowed(const char *var_name);
static qboolean cvar_nobodys;	/* nobody's write (Cvar_SetByNobody) */
static int cvar_lentwrites;	/* Cvar_LentWrites */

/* the value is the player's from here on */
static void
Cvar_ClearServerMark(const char *var_name)
{
	cvar_servermark_t **found = Cvar_FindServerMark(var_name);

	if (found)
	{
		Cvar_FreeMarkIn(found);
	}
}

/* The same for a value that the player writes, or a menu's item for them, over
   the number was: a mark waits until the renderer has read the new one. */
static void
Cvar_LoseServerMark(const char *var_name, float was, qboolean item)
{
	cvar_servermark_t **found;

	if (cvar_holding)
	{
		Cvar_ClearServerMark(var_name);
		return;
	}

	found = Cvar_FindServerMark(var_name);

	if (found)
	{
		cvar_servermark_t *m = *found;

		*found = m->next;
		m->waits = false;
		m->was = was;
		m->next = cvar_lostmarks;
		cvar_lostmarks = m;
	}

	found = Cvar_FindMarkIn(&cvar_lostmarks, var_name);

	if (found)
	{
		(*found)->item = item;

		if (item)
		{
			/* as in Cvar_NoteWriter: the value that is kept is an older one than the item's */
			(*found)->replaced[0] = '\0';
		}
	}
}

void
Cvar_HoldMarks(qboolean hold)
{
	cvar_holding = hold;
}

/*
 * The renderer has drawn a frame, or it has started. What it has read by then
 * it has taken, and a number that it writes later is no answer to it. It reads
 * a cvar as it starts, or in a frame, and says so with the modified flag.
 */
void
Cvar_RendererRead(qboolean started)
{
	cvar_servermark_t **m = &cvar_lostmarks;

	while (*m)
	{
		const cvar_t *var = Cvar_FindVar((*m)->name);

		if (started || !var || !var->modified)
		{
			Cvar_FreeMarkIn(m);
		}
		else
		{
			m = &(*m)->next;
		}
	}
}

static void
Cvar_AddServerMark(const char *var_name, int owner, const char *replaced)
{
	cvar_servermark_t **lost = Cvar_FindMarkIn(&cvar_lostmarks, var_name);
	cvar_servermark_t *m;

	if (lost && !cvar_holding)
	{
		Cvar_FreeMarkIn(lost);
	}

	m = Z_Malloc(sizeof(*m));
	m->name = CopyString(var_name);
	m->owner = owner;
	m->replaced = CopyString(replaced);
	m->next = cvar_servermarks;
	cvar_servermarks = m;
}

/* the value is a server's from here on: owner is a TEXT_*, not the player */
static void
Cvar_SetServerMark(const char *var_name, int owner, const char *replaced)
{
	cvar_servermark_t **found = Cvar_FindServerMark(var_name);

	if (found)
	{
		(*found)->owner = owner;
	}
	else
	{
		Cvar_AddServerMark(var_name, owner, replaced);
	}
}

/*
 * The cvars whose value a load of the player's config files wrote
 * (Cbuf_ExecutingLoad), by name, as above: the engine ran the files, and the
 * player has not typed that value (FIX508).
 */
typedef struct cvar_loaded_s
{
	struct cvar_loaded_s *next;
	char *name;
} cvar_loaded_t;

static cvar_loaded_t *cvar_loaded;

static cvar_loaded_t **
Cvar_FindLoaded(const char *var_name)
{
	cvar_loaded_t **l;

	for (l = &cvar_loaded; *l && strcmp((*l)->name, var_name); l = &(*l)->next)
	{
	}

	return l;
}

static void
Cvar_NoteLoaded(const char *var_name)
{
	cvar_loaded_t **l = Cvar_FindLoaded(var_name);
	cvar_loaded_t *gone = *l;

	if (Cbuf_ExecutingLoad() && !gone)
	{
		*l = Z_Malloc(sizeof(**l));
		(*l)->name = CopyString(var_name);
	}
	else if (!Cbuf_ExecutingLoad() && gone)
	{
		*l = gone->next;
		Z_Free(gone->name);
		Z_Free(gone);
	}
}

qboolean
Cvar_LoadWrote(const char *var_name)
{
	return *Cvar_FindLoaded(var_name) != NULL;
}

static void
Cvar_FreeServerMarks(void)
{
	while (cvar_servermarks)
	{
		Cvar_FreeMarkIn(&cvar_servermarks);
	}

	while (cvar_lostmarks)
	{
		Cvar_FreeMarkIn(&cvar_lostmarks);
	}

	while (cvar_loaded)
	{
		cvar_loaded_t *l = cvar_loaded;

		cvar_loaded = l->next;
		Z_Free(l->name);
		Z_Free(l);
	}

	while (cvar_serverdefaults)
	{
		cvar_serverdefault_t *d = cvar_serverdefaults;

		cvar_serverdefaults = d->next;
		Z_Free(d->name);
		Z_Free(d->value);
		Z_Free(d);
	}
}

static cvar_serverdefault_t *
Cvar_FindServerDefault(const char *var_name)
{
	cvar_serverdefault_t *d;

	for (d = cvar_serverdefaults; d; d = d->next)
	{
		if (!strcmp(d->name, var_name))
		{
			return d;
		}
	}

	return NULL;
}

/* the engine registers the cvar: these flags are its own now, also where a
   server's line had given them before */
static void
Cvar_EngineGaveFlags(const char *var_name, int flags)
{
	cvar_serverdefault_t *d = Cvar_FindServerDefault(var_name);

	if (d)
	{
		d->flags &= ~flags;
	}
}

/* A cvar just created: where the value is a server's (Cvar_NoteWriter), so
   is the default. */
static void
Cvar_NoteCreated(const cvar_t *var)
{
	cvar_serverdefault_t *d;
	cvar_servermark_t **found = var ? Cvar_FindServerMark(var->name) : NULL;

	if (!found || Cvar_FindServerDefault(var->name))
	{
		return;
	}

	d = Z_Malloc(sizeof(*d));
	d->name = CopyString(var->name);
	d->value = CopyString(var->default_string);
	d->owner = (*found)->owner;
	d->next = cvar_serverdefaults;
	cvar_serverdefaults = d;
}

/*
 * Records who wrote a cvar's value. Every write that was not refused
 * calls it, changed or not. A write that leaves the value as it is
 * never changes the owner, whichever source wrote it:
 * - the player's line makes the value the player's if it changed it,
 *   so the player takes a value back by writing another one, and the
 *   server's own config.cfg round trip (a game directory change writes
 *   config.cfg and runs it as the player's text) cannot clear a mark;
 * - a server line makes it the server's if it changed the value, so a
 *   server that runs the player's config.cfg again does not take over
 *   the player's values;
 * - the engine's own write, outside any line, leaves the owner as it
 *   was: no text chose the value, so nothing makes it the player's.
 *   Where the engine writes a value that it had from a server or from
 *   the player, it says so (cvar_writer), and that counts as a line's.
 * Of two servers' texts, that of the one on another computer counts: in
 * its line the game's module writes for it, and one mark stands for the
 * value in force and for one that waits latched (FIX455).
 * replaced is the value the write takes the place of, "" for a cvar it
 * created and NULL if it changed nothing. The first of a server's writes
 * keeps it beside the mark (Cvar_ServerReplaced).
 */
static void
Cvar_NoteWriter(const cvar_t *var, const char *replaced)
{
	const cvar_writer_t writer = Cvar_Writer();
	const int owner = Cvar_WriterOwner();
	cvar_servermark_t **found;

	/* for this write alone, not for the lines of the config files that
	   a new game directory runs */
	cvar_writer = WRITER_LINE;

	/* a write that leaves the value as it is changes no owner,
	   whoever wrote it */
	if (!var || !replaced)
	{
		return;
	}

	Cvar_NoteLoaded(var->name);

	if (writer == WRITER_SERVER && *Cvar_FindBorrowed(var->name))
	{
		cvar_lentwrites++;
	}

	found = Cvar_FindServerMark(var->name);

	if (writer == WRITER_LINE)
	{
		/* a menu's write, say, over the server's: the server's next
		   line does not replace the value that is kept. What the engine or
		   the renderer makes of the server's number is no such choice
		   (FIX508, TASK379), and one that waits is over nothing yet */
		if (found && !cvar_nobodys && !var->latched_string)
		{
			(*found)->replaced[0] = '\0';
		}

		return;
	}

	/* a server's write over the player's waiting value, of the very text
	   that is in force and the player's: nothing of a server's is left */
	if (writer == WRITER_SERVER && !found && var->latched_string &&
		!strcmp(var->latched_string, var->string))
	{
		return;
	}

	if (writer == WRITER_PLAYER)
	{
		/* latched, it waits, and the live value is still the server's */
		if (found && var->latched_string)
		{
			(*found)->waits = true;
			(*found)->restored = false;
			return;
		}

		Cvar_LoseServerMark(var->name, var->value, false);
	}
	else if (!found)
	{
		Cvar_AddServerMark(var->name, owner, replaced);
	}
	else
	{
		if ((*found)->waits)
		{
			/* the player's value that waited is the one that is lost now */
			(*found)->waits = false;
			(*found)->replaced = Cvar_CopyString((*found)->replaced, replaced);
		}

		(*found)->owner = var->latched_string ?
			Cvar_OwnerOfTwo((*found)->owner, owner) : owner;
	}
}

/*
 * Not TEXT_PLAYER if a server's line or message wrote the value var_name
 * holds now, and neither the player's text nor Cvar_SetByPlayer has written
 * it since: TEXT_GAME for the game that runs here, TEXT_LINE for the
 * player's words, out of a file that a server had run or a default that its
 * line put back, TEXT_BOTH for words of the two (FIX456), else TEXT_SERVER
 * (FIX455).
 * This is the one place that answers it, for $ and vstr too. gamedir is the
 * engine's copy of game (FS_BuildGameSpecificSearchPath) and goes with it
 * (FIX454).
 */
int
Cvar_ServerWrote(const char *var_name)
{
	cvar_servermark_t **found;

	var_name = Cvar_CheckReplacement(var_name, false);
	found = Cvar_FindServerMark(strcmp(var_name, "gamedir") ? var_name : "game");

	return found ? (*found)->owner : TEXT_PLAYER;
}

/*
 * The value the player lost to the server while Cvar_ServerWrote is true:
 * the one that the first server line since then replaced. "" if there is
 * none: no server wrote the cvar, one created it, or the engine wrote it
 * after the server. The string is valid until the next write of that cvar:
 * a caller that needs it longer copies it.
 */
const char *
Cvar_ServerReplaced(const char *var_name)
{
	cvar_servermark_t **found;

	found = Cvar_FindServerMark(Cvar_CheckReplacement(var_name, false));

	return found ? (*found)->replaced : "";
}

/* The player's value that config.cfg has while a server's is in force, or
   NULL (Cvar_SetFrom). */
static const char *
Cvar_KeptValue(const char *var_name)
{
	cvar_servermark_t **found = Cvar_FindServerMark(var_name);

	return (found && (*found)->kept && (*found)->replaced[0]) ?
		(*found)->replaced : NULL;
}

/*
 * The cvars whose value is the engine's now, not the player's setting
 * (FIX483), by name, as above. The player's value waits here with its
 * owner, and Cvar_WriteVariables, the one place that saves a cvar, writes
 * that one: whatever writes the file, and however the borrower ends.
 */
struct cvar_borrowed_s
{
	struct cvar_borrowed_s *next;
	char *name;
	char *value;     /* NULL: borrowed for good, never saved */
	int owner;       /* what Cvar_ServerWrote said of the value, a TEXT_* */
	char *replaced;  /* and the rest of its mark: Cvar_ServerReplaced, */
	qboolean kept;   /* Cvar_KeptValue */
};

static cvar_borrowed_t *cvar_borrowed;

static cvar_borrowed_t **
Cvar_FindBorrowed(const char *var_name)
{
	cvar_borrowed_t **b;

	for (b = &cvar_borrowed; *b && strcmp((*b)->name, var_name); b = &(*b)->next)
	{
	}

	return b;
}

static void
Cvar_FreeBorrowed(cvar_borrowed_t **b)
{
	cvar_borrowed_t *gone = *b;

	*b = gone->next;
	Z_Free(gone->name);
	Z_Free(gone->value);
	Z_Free(gone->replaced);
	Z_Free(gone);
}

/*
 * The player's own value of a cvar, for a file that they save: the one that
 * waits while the cvar is borrowed, or else the one in force. Under a server's
 * it is the one that this replaced, "" if none is known. The string is valid
 * until the next write of that cvar.
 */
const char *
Cvar_OwnString(const char *var_name)
{
	const cvar_borrowed_t *b;

	var_name = Cvar_CheckReplacement(var_name, false);
	b = *Cvar_FindBorrowed(var_name);

	if (b && b->value)
	{
		return (b->owner == TEXT_PLAYER) ? b->value : b->replaced;
	}

	return Cvar_ServerWrote(var_name) ? Cvar_ServerReplaced(var_name) :
		Cvar_VariableString(var_name);
}

/* how often a server's line has changed a cvar that was borrowed then */
int
Cvar_LentWrites(void)
{
	return cvar_lentwrites;
}

void
Cvar_Borrow(const char *var_name, const char *value)
{
	cvar_t *var = Cvar_FindVar(var_name);
	cvar_borrowed_t *b;

	if (*Cvar_FindBorrowed(var_name) || (value && !var))
	{
		return;
	}

	b = Z_Malloc(sizeof(*b));
	b->name = CopyString(var_name);

	if (value)
	{
		b->value = CopyString(var->string);
		b->owner = Cvar_ServerWrote(var_name);
		b->replaced = CopyString(Cvar_ServerReplaced(var_name));
		b->kept = Cvar_KeptValue(var_name) != NULL;
		Cvar_SetVar(var, value, true);
	}

	b->next = cvar_borrowed;
	cvar_borrowed = b;
}

void
Cvar_GiveBack(const char *var_name)
{
	cvar_borrowed_t **b = Cvar_FindBorrowed(var_name);
	char *value = *b ? (*b)->value : NULL;

	if (value)
	{
		(*b)->value = NULL; /* so that Cvar_WaitsForGiveBack lets it through */
		Cvar_ForceSet(var_name, value);
		Cvar_ClearServerMark(var_name);

		if ((*b)->owner != TEXT_PLAYER)
		{
			Cvar_AddServerMark(var_name, (*b)->owner, (*b)->replaced);
			cvar_servermarks->kept = (*b)->kept;
		}

		Z_Free(value);
		Cvar_FreeBorrowed(b);
	}
}

/*
 * True if the player's text sets a borrowed cvar: the value waits for
 * Cvar_GiveBack. The config.cfg that a change of game writes and runs is
 * such text, and it must not take the value the borrower needs.
 */
static qboolean
Cvar_WaitsForGiveBack(const cvar_t *var, const char *value)
{
	cvar_borrowed_t *b = *Cvar_FindBorrowed(var->name);

	if (!b || !b->value || Cvar_Writer() != WRITER_PLAYER)
	{
		return false;
	}

	/* also when that value waits already: the line did not set the cvar */
	if (strcmp(value, var->string))
	{
		Com_Printf("%s is in use and will be changed afterwards.\n", var->name);
	}

	if (strcmp(value, b->value))
	{
		b->value = Cvar_CopyString(b->value, value);
		b->owner = TEXT_PLAYER;
	}

	return true;
}

/*
 * True, with a line, if Cvar_SetVar refuses this value whatever force
 * says.
 */
static qboolean
Cvar_RefusedValue(const cvar_t *var, const char *value)
{
	if (Cvar_RefusedFromServer(var->name) ||
		Cvar_RefusedGameValue(var->name, value))
	{
		return true;
	}

	if ((var->flags & (CVAR_USERINFO | CVAR_SERVERINFO)) &&
		!Cvar_InfoValidate(value))
	{
		Com_Printf("invalid info cvar value\n");
		return true;
	}

	return false;
}

/*
 * False if the write was refused, with a line, but for a server's change of the
 * game directory behind the one line that a frame has for it (Cbuf_MayStart), or
 * by a message, whose reader says it (Cvar_SetByServer). Then it has changed
 * nothing and run no line, and the caller changes nothing that goes with the
 * value: a flag (FIX103), the player's own game directory (FIX507).
 */
static qboolean
Cvar_SetVar(cvar_t *var, const char *value, qboolean force)
{
	if (Cvar_RefusedValue(var, value))
	{
		return false;
	}

	if (Cvar_WaitsForGiveBack(var, value))
	{
		return true;
	}

	// if $game is the default one ("baseq2"), then use "" instead because
	// other code assumes this behavior (e.g. FS_BuildGameSpecificSearchPath())
	if (strcmp(var->name, "game") == 0 && strcmp(value, BASEDIRNAME) == 0)
	{
		value = "";
	}

	if (!force)
	{
		if (var->flags & CVAR_NOSET)
		{
			Com_Printf("%s is write protected.\n", var->name);
			return false;
		}

		if (var->flags & CVAR_LATCH)
		{
			/* the value that the write takes the place of */
			char *latched = var->latched_string;
			const char *was = latched ? latched : var->string;

			if (strcmp(value, was) == 0)
			{
				Cvar_NoteWriter(var, NULL);
				return true;
			}

			/* the latched value is the one the cvar takes next: a
			   server that writes it owns the cvar from now, the
			   player once the cvar takes it (Cvar_GetLatchedVars) */
			if (Com_ServerState())
			{
				Com_Printf("%s will be changed for next game.\n", var->name);
				var->latched_string = CopyString(value);
				Cvar_NoteWriter(var, was);
				Z_Free(latched);
			}
			else if (!strcmp(var->name, "game") &&
				(cvar_writer == WRITER_LINE || cvar_writer == WRITER_SERVER) &&
				!Cbuf_MayChangeGame(value, cvar_writer == WRITER_SERVER))
			{
				/* config files that name each other's directory (FIX507),
				   or a server that does not stop naming one (FIX516) */
				return false;
			}
			else
			{
				var->latched_string = NULL;
				Cvar_NoteWriter(var, was);
				Z_Free(latched);
				var->string = Cvar_CopyString(var->string, value);
				var->value = (float)strtod(var->string, (char **)NULL);

				if (!strcmp(var->name, "game"))
				{
					FS_BuildGameSpecificSearchPath(var->string);
				}
			}

			return true;
		}
	}
	else
	{
		if (var->latched_string)
		{
			Z_Free(var->latched_string);
			var->latched_string = NULL;
		}
	}

	if (!strcmp(value, var->string))
	{
		Cvar_NoteWriter(var, NULL);
		return true;
	}

	Cvar_NoteWriter(var, var->string);
	var->modified = true;

	if (var->flags & CVAR_USERINFO)
	{
		userinfo_modified = true;
	}

	var->string = Cvar_CopyString(var->string, value);
	var->value = strtod(var->string, (char **)NULL);

	return true;
}

static cvar_t *
Cvar_Set2(const char *var_name, const char *value, qboolean force)
{
	cvar_t *var;

	var_name = Cvar_CheckReplacement(var_name, true);
	var = Cvar_FindVar(var_name);

	if (var)
	{
		Cvar_SetVar(var, value, force);
		return var;
	}

	/* a refused write still returns a cvar, created empty */
	if (Cvar_RefusedFromServer(var_name))
	{
		return Cvar_GetNew(var_name, "", 0);
	}

	var = Cvar_GetNew(var_name, value, 0);
	Cvar_NoteWriter(var, "");
	Cvar_NoteCreated(var);

	return var;
}

cvar_t *
Cvar_ForceSet(const char *var_name, const char *value)
{
	return Cvar_Set2(var_name, value, true);
}

cvar_t *
Cvar_Set(const char *var_name, const char *value)
{
	return Cvar_Set2(var_name, value, false);
}

/*
 * Cvar_Set for a value that nobody chose: a number that is out of its range is
 * limited, say (TASK379, record 0021). It is in no line, as the player's key is
 * (Cbuf_BeginKey), for the line that happens to run has not chosen it either. So
 * the value stays whose it was, and the player's own one stays under a server's.
 */
cvar_t *
Cvar_SetByNobody(const char *var_name, const char *value)
{
	const cbufline_t line = Cbuf_BeginKey();
	cvar_t *var;

	cvar_nobodys = true;
	var = Cvar_Set(var_name, value);
	cvar_nobodys = false;
	Cbuf_EndKey(line);

	return var;
}

/*
 * Cvar_SetByNobody for the renderer (VID_LoadRenderer). r_metalfx_modes,
 * r_rt_available and r_gpu are its answers about the GPU, r_hdr_headroom
 * the one about the display. A server's line may not write
 * them, but the renderer puts them back as it draws, and a command of such a
 * line draws while a level loads ("precache"). So its write is in no line
 * (TASK193).
 * So is every other write of its own (FIX508). A number of the
 * player's that it limits is still their setting. But where theirs went over a
 * server's, and this is the answer to it, the server's number is the server's
 * again, and over a menu's item any other one is too, as where the page puts
 * the old value back (videomenu.c).
 */
cvar_t *
Cvar_SetByRenderer(const char *var_name, const char *value)
{
	const float before = Cvar_VariableValue(var_name);
	cvar_t *var = Cvar_SetByNobody(var_name, value);
	cvar_servermark_t **lost = var ? Cvar_FindMarkIn(&cvar_lostmarks, var->name) : NULL;

	/* not where it writes the same number in another spelling, or the player
	   had chosen the server's number themselves */
	if (lost && var->value != before && before != (*lost)->was &&
		((*lost)->item || var->value == (*lost)->was))
	{
		cvar_servermark_t *m = *lost;

		*lost = m->next;
		m->next = cvar_servermarks;
		cvar_servermarks = m;
	}

	return var;
}

cvar_t *
Cvar_FullSet(const char *var_name, const char *value, int flags)
{
	cvar_t *var;

	var_name = Cvar_CheckReplacement(var_name, true);
	var = Cvar_FindVar(var_name);

	/* neither the value nor the flags, so not the archive flag */
	if (Cvar_RefusedFromServer(var_name))
	{
		return var ? var : Cvar_GetNew(var_name, "", 0);
	}

	if (var && Cvar_RefusedGameValue(var_name, value))
	{
		return var;
	}

	if (!var)
	{
		var = Cvar_GetNew(var_name, value, flags);
		Cvar_NoteWriter(var, "");
		Cvar_NoteCreated(var);

		return var;
	}

	if (Cvar_WaitsForGiveBack(var, value))
	{
		var->flags = flags;

		return var;
	}

	var->modified = true;

	if (var->flags & CVAR_USERINFO)
	{
		userinfo_modified = true;
	}

	// if $game is the default one ("baseq2"), then use "" instead because
	// other code assumes this behavior (e.g. FS_BuildGameSpecificSearchPath())
	if (strcmp(var_name, "game") == 0 && strcmp(value, BASEDIRNAME) == 0)
	{
		value = "";
	}

	Cvar_NoteWriter(var, strcmp(var->string, value) ? var->string : NULL);

	var->string = Cvar_CopyString(var->string, value);
	var->value = (float)strtod(var->string, (char **)NULL);

	var->flags = flags;

	return var;
}

void
Cvar_NumberText(char *val, int size, float value)
{
	/* only a value that an int holds is cast: "nan" is not one */
	if (value >= -2147483648.0f && value < 2147483648.0f && value == (int)value)
	{
		Com_sprintf(val, size, "%i", (int)value);
	}
	else
	{
		Com_sprintf(val, size, "%f", value);
	}
}

void
Cvar_SetValue(const char *var_name, float value)
{
	char val[32];

	Cvar_NumberText(val, sizeof(val), value);
	Cvar_Set(var_name, val);
}

/* the same for the renderer (VID_LoadRenderer) */
void
Cvar_SetValueByRenderer(const char *var_name, float value)
{
	char val[32];

	Cvar_NumberText(val, sizeof(val), value);
	Cvar_SetByRenderer(var_name, val);
}

/*
 * A value the cvar had before, with the one who had written it: whose is what
 * Cvar_ServerWrote said of it then. A server's counts as another server's, as
 * with Cvar_SetBack (FIX455). Unlike Cvar_Set also inside a line, whose source is
 * not the writer (TASK335). A write that was refused changes no owner. One of
 * the player's that waits latched is theirs once the cvar takes it, as a typed
 * one is (Cvar_NoteWriter). A server's is not: it is not for a latched cvar.
 */
static void
Cvar_PutBackFor(const char *var_name, const char *value, int whose, qboolean item, qboolean force)
{
	const float was = Cvar_VariableValue(var_name);
	const cvar_t *var = Cvar_Set2(var_name, value, force);

	if (!var || strcmp(var->string, value))
	{
		cvar_servermark_t **found = var ? Cvar_FindServerMark(var->name) : NULL;

		if (found && whose == TEXT_PLAYER && var->latched_string &&
			!strcmp(var->latched_string, value))
		{
			(*found)->waits = true;
			(*found)->restored = false;
		}

		return;
	}

	if (whose == TEXT_PLAYER)
	{
		Cvar_LoseServerMark(var->name, was, item);
	}
	else
	{
		Cvar_SetServerMark(var->name, Cvar_KeptOwner(whose), "");
	}
}

void
Cvar_PutBack(const char *var_name, const char *value, int whose)
{
	Cvar_PutBackFor(var_name, value, whose, false, false);
}

/*
 * What the player had before a server's value, for one who puts that value away
 * and back again: another value of the player's goes over it meanwhile, and the
 * engine forgets the first (TASK379). A text that is too long is not kept.
 */
static cvar_own_t
Cvar_OwnOf(const char *value, qboolean saved)
{
	cvar_own_t own = { "", false };

	if (strlen(value) < sizeof(own.value))
	{
		Q_strlcpy(own.value, value, sizeof(own.value));
		own.saved = saved;
	}

	return own;
}

cvar_own_t
Cvar_OwnUnder(const char *var_name)
{
	return Cvar_OwnOf(Cvar_ServerReplaced(var_name),
		Cvar_KeptValue(Cvar_CheckReplacement(var_name, false)) != NULL);
}

/* Cvar_PutBack with that: a server's value stands over the player's own one
   again, and config.cfg holds that one again if it did */
void
Cvar_PutBackWhole(const char *var_name, const char *value, int whose, const cvar_own_t *own)
{
	cvar_servermark_t **found;

	Cvar_PutBack(var_name, value, whose);
	var_name = Cvar_CheckReplacement(var_name, false);
	found = Cvar_FindServerMark(var_name);

	/* not where the write was refused and another value is in force */
	if (whose != TEXT_PLAYER && found && !strcmp(Cvar_VariableString(var_name), value))
	{
		(*found)->replaced = Cvar_CopyString((*found)->replaced, own->value);
		(*found)->kept = own->saved;
	}
}

/*
 * Cvar_Set for a value the player chose in a menu (FIX426). A key press
 * runs outside any line, where Cvar_Set keeps the mark of a server that
 * wrote the cvar (Cvar_NoteWriter), and config.cfg would not hold the
 * player's choice. Here the value becomes the player's, also when the
 * server had written the same one. The caller passes a value of its own
 * or the player's, never a text a server may have written. A number that
 * the player's key made out of a server's, a slider one step on, is the
 * player's where the item shows it. What the item does not show of it, the
 * speed behind "invert mouse" say, or what is no number, the caller takes
 * from the default (FIX443).
 * So it does in a line of the player's, a key bound to menu_video say,
 * which leaves the page (TASK368). Inside a server's line it is only
 * Cvar_Set: no key was pressed, and the server owns what its line writes.
 * A write that was refused, or that waits latched, leaves the old value in
 * the cvar, and so its mark too, until the cvar takes the one that waits.
 * One that the engine has lent takes it once that is over, as it does a typed
 * one (Cvar_WaitsForGiveBack), and Cvar_AfterLoan has it till then (FIX548).
 * One that Cvar_SetVar would refuse is refused then too, and does not wait.
 */
static void
Cvar_SetChosen(const char *var_name, const char *value, qboolean force)
{
	static const cvar_own_t none;
	const cvar_borrowed_t *b = *Cvar_FindBorrowed(Cvar_CheckReplacement(var_name, false));

	if (Cbuf_ExecutingServerText())
	{
		Cvar_Set2(var_name, value, force);
	}
	else if (b && b->value)
	{
		const cvar_t *var = Cvar_FindVar(Cvar_CheckReplacement(var_name, false));

		if (var && !Cvar_RefusedValue(var, value))
		{
			Cvar_PutBackAfterLoan(var_name, value, TEXT_PLAYER, &none);
		}
	}
	else
	{
		Cvar_PutBackFor(var_name, value, TEXT_PLAYER, true, force);
	}
}

void
Cvar_SetByPlayer(const char *var_name, const char *value)
{
	Cvar_SetChosen(var_name, value, false);
}

/* the same with Cvar_ForceSet: a latched cvar takes it at once */
void
Cvar_ForceSetByPlayer(const char *var_name, const char *value)
{
	Cvar_SetChosen(var_name, value, true);
}

void
Cvar_SetValueByPlayer(const char *var_name, float value)
{
	char val[32];

	Cvar_NumberText(val, sizeof(val), value);
	Cvar_SetByPlayer(var_name, val);
}

/*
 * What a cvar holds once the engine has given it back, with its writer and the
 * own value under it, and a write of all three (FIX544). The value in force
 * stays the borrower's. With nothing lent they are Cvar_VariableString and
 * Cvar_PutBackWhole. whose and own may be NULL.
 */
const char *
Cvar_AfterLoan(const char *var_name, int *whose, cvar_own_t *own)
{
	const cvar_borrowed_t *b = *Cvar_FindBorrowed(Cvar_CheckReplacement(var_name, false));
	const qboolean lent = b && b->value;

	if (whose)
	{
		*whose = lent ? b->owner : Cvar_ServerWrote(var_name);
	}

	if (own)
	{
		*own = lent ? Cvar_OwnOf(b->replaced, b->kept) : Cvar_OwnUnder(var_name);
	}

	return lent ? b->value : Cvar_VariableString(var_name);
}

/*
 * The number of that, for a command that counts from it (FIX549). With nothing
 * lent it is the one in force, which the engine may have limited where it left
 * the text alone.
 */
float
Cvar_ValueAfterLoan(const char *var_name)
{
	const cvar_t *var = Cvar_FindVar(Cvar_CheckReplacement(var_name, false));
	const char *text = Cvar_AfterLoan(var_name, NULL, NULL);

	return (var && text == var->string) ? var->value : (float)strtod(text, (char **)NULL);
}

void
Cvar_PutBackAfterLoan(const char *var_name, const char *value, int whose, const cvar_own_t *own)
{
	cvar_borrowed_t *b = *Cvar_FindBorrowed(Cvar_CheckReplacement(var_name, false));

	if (!b || !b->value)
	{
		Cvar_PutBackWhole(var_name, value, whose, own);
		return;
	}

	b->value = Cvar_CopyString(b->value, value);
	b->replaced = Cvar_CopyString(b->replaced, own->value);
	b->owner = Cvar_KeptOwner(whose);
	b->kept = own->saved;
}

/*
 * Cvar_Set for a value that is a server's although no line of a server's
 * writes it (FIX454): the game directory of its connect message. As with a
 * line, a write that changes nothing changes no owner. False if the server has
 * changed the directory too often in this frame (Cbuf_MayChangeGame, FIX516).
 * A name that no info string can hold is refused with a line, and true.
 */
qboolean
Cvar_SetByServer(const char *var_name, const char *value)
{
	cvar_t *var = Cvar_FindVar(var_name);
	qboolean may = true;

	if (var && !Cvar_RefusedValue(var, value))
	{
		cvar_writer = WRITER_SERVER;
		cvar_writer_owner = TEXT_SERVER;
		may = Cvar_SetVar(var, value, false);
		cvar_writer = WRITER_LINE; /* a refused write noted no writer */
	}

	return may;
}

/*
 * Cvar_Set for a value that the engine read out of a cvar, kept, and now
 * writes back. whose is what Cvar_ServerWrote said of the cvar when it
 * was read, and alone says whose the value is now, whatever line runs and
 * whoever has written the cvar since (FIX454). As with a line, a write that
 * changes nothing changes no owner. One that changes a value of the game that
 * runs here makes it another server's, the owner that may do less (FIX455).
 */
void
Cvar_SetBack(const char *var_name, const char *value, int whose)
{
	cvar_writer = whose ? WRITER_SERVER : WRITER_PLAYER;
	cvar_writer_owner = Cvar_KeptOwner(whose);
	Cvar_Set(var_name, value);
	cvar_writer = WRITER_LINE; /* a refused write noted no writer */
}

/*
 * Cvar_Set for a value that the engine derives from the cvar from, maybe
 * frames after that one was written: it is whose from's value is, whatever
 * line runs (FIX482). A server's is for the session: its line did not name
 * this cvar, so the player's value stays in config.cfg. The player's is
 * theirs also where a server's gave the same value.
 */
void
Cvar_SetFrom(const char *var_name, const char *value, const char *from)
{
	const int whose = Cvar_ServerWrote(from);
	cvar_servermark_t **found;

	if (whose == TEXT_PLAYER)
	{
		Cvar_PutBack(var_name, value, TEXT_PLAYER);
		return;
	}

	Cvar_SetBack(var_name, value, whose);
	found = Cvar_FindServerMark(var_name);

	if (found)
	{
		(*found)->kept = true;
		/* also where the text stays as another owner's gave it */
		(*found)->owner = Cvar_KeptOwner(whose);
	}
}

/*
 * Of two cvars that a value is derived from, the one to give Cvar_SetFrom:
 * the one whose owner lets it do less in a line. That is the order of the
 * numbers, but for the game that runs here, whose value Cvar_SetFrom makes one
 * of both (Cvar_KeptOwner). Not Cvar_OwnerOfTwo, for a value that holds no
 * words of either: the player's words and a server's are not two in it.
 */
const char *
Cvar_StricterOf(const char *a, const char *b)
{
	return (Cvar_KeptOwner(Cvar_ServerWrote(a)) >
			Cvar_KeptOwner(Cvar_ServerWrote(b))) ? a : b;
}

void
Cvar_SetValueFrom(const char *var_name, float value, const char *from)
{
	char val[32];

	Cvar_NumberText(val, sizeof(val), value);
	Cvar_SetFrom(var_name, val, from);
}

/*
 * The number of a cvar that is the player's own: the one in force, or under a
 * server's the one that this replaced, whether config.cfg has it (a derived
 * one) or not (a named one), or else the default. For what a menu's item does
 * not show of a number, its sign say (FIX443, FIX482), and for what a step
 * would write over (TASK384).
 */
float
Cvar_PlayersNumber(const char *var_name)
{
	const cvar_t *var = Cvar_FindVar(var_name);
	const char *own = Cvar_OwnString(var_name);
	int whose;

	if (!var)
	{
		return 0;
	}

	Cvar_AfterLoan(var_name, &whose, NULL);

	return (float)strtod((whose && !own[0]) ? var->default_string : own, (char **)NULL);
}

/*
 * Cvar_Set, or with force Cvar_ForceSet, for the game module. It may take
 * the text out of a level, a file that a server can send, and does not say
 * so: one that is no number counts as a server's, whatever line runs
 * (FIX454), of the game that runs here: the module may start a level with
 * it (FIX455). A number carries nothing, and is of the line that runs.
 */
cvar_t *
Cvar_SetByGame(const char *var_name, const char *value, qboolean force)
{
	cvar_t *var;

	if (value && *value && !Cvar_IsFloat(value))
	{
		cvar_writer = WRITER_GAME;
	}

	var = Cvar_Set2(var_name, value, force);
	cvar_writer = WRITER_LINE; /* a refused write noted no writer */

	return var;
}

/*
 * What a change of the game directory still owes to `game`, put in force by
 * Cvar_GameChanged. The change runs the player's config files, and an error in
 * one never comes back to the function that made it (FIX529).
 */
static int game_flags;          /* flags the cvar gets */
static qboolean game_restored;  /* the change is Cvar_RestoreGame's */

/* The player had `game` saved as a server chose the directory, and gets the
   flag back when the connection ends (FIX530). */
static int game_owed;

/*
 * Another game directory comes into use, the base game if base. That one takes
 * the flags of the cvar (FS_BuildGameSpecificSearchPath). A server's choice is
 * for the connection only, and so is what a file does that runs because of it.
 * The player's own line takes the flag for good.
 */
void
Cvar_GameChanges(qboolean base)
{
	const cvar_t *game = Cvar_FindVar("game");

	if (game && Cvar_ServerWrote("game"))
	{
		game_owed |= game->flags & CVAR_ARCHIVE;
	}
	else if (base && !Cbuf_ExecutingLineForServer())
	{
		game_owed = 0;
	}
}

/*
 * The directory left is saved and the new one is in use: called before the
 * first line of its files runs (Qcommon_ExecConfigs), so none runs in between,
 * and behind a write that loaded none. A second call does nothing.
 */
void
Cvar_GameChanged(void)
{
	cvar_t *game = Cvar_FindVar("game");
	cvar_servermark_t **mark = Cvar_FindServerMark("game");
	const qboolean restored = game_restored;

	if (!game)
	{
		return;
	}

	game->flags |= game_flags;
	game_flags = 0;
	game_restored = false;

	if (!restored)
	{
		return;
	}

	/* a write that changed nothing noted no writer */
	if (mark && game->latched_string && strcmp(game->string, game->latched_string))
	{
		(*mark)->waits = true;
		(*mark)->restored = true;
	}
	else if (!strcmp(game->string, Q_stricmp(userGivenGame, BASEDIRNAME) ? userGivenGame : ""))
	{
		Cvar_ClearServerMark("game");
	}
}

/*
 * The player's own game directory again when a connection ends, by
 * whoever's line or message (CL_Disconnect). userGivenGame is only ever
 * the player's, so the name is no longer a server's. Where the one in
 * force was, a server is why the config files run again, and they are
 * held (FIX454); else the player chose both, the one that waited too.
 * While a demo or a game runs here the player's name waits latched, and
 * the one in force is a server's until Cvar_GetLatchedVars takes the other.
 */
void
Cvar_RestoreGame(void)
{
	cvar_t *game = Cvar_FindVar("game");
	cvar_servermark_t **mark = Cvar_FindServerMark("game");
	const int owed = game_owed;
	const int archive = owed | ((game && mark) ? (game->flags & CVAR_ARCHIVE) : 0);

	if (!game)
	{
		return;
	}

	/* The write below first saves the config of the server's directory. A
	   line with the player's there would lead away from it later. */
	game->flags &= ~archive;
	game_flags = archive;
	game_owed = 0;
	game_restored = true;
	cvar_writer = WRITER_PLAYER;

	if (mark)
	{
		Cbuf_SetCvarHeld("game", userGivenGame);
	}
	else
	{
		Cvar_Set("game", userGivenGame);
	}

	cvar_writer = WRITER_LINE;
	Cvar_GameChanged();

	/* a line of the files that went to the base game took the flag */
	game->flags |= archive;

	/* the player's name waits: the flag goes with it (Cvar_GetLatchedVars) */
	if (game->latched_string)
	{
		game_owed = owed;
	}
}

/*
 * Any variables with latched values will now be updated
 */
void
Cvar_GetLatchedVars(void)
{
	cvar_t *var;

	for (var = cvar_vars; var; var = var->next)
	{
		cvar_servermark_t **found;

		if (!var->latched_string)
		{
			continue;
		}

		found = Cvar_FindServerMark(var->name);

		if (found && (*found)->waits)
		{
			const qboolean restored = (*found)->restored;

			Cvar_ClearServerMark(var->name);

			if (!strcmp(var->name, "game"))
			{
				/* The name that Cvar_RestoreGame left gets the flag as there.
				   One that the player typed since does what it does at once:
				   the base game takes the flag, a mod leaves it as it is. */
				const qboolean base = !var->latched_string[0] ||
					!Q_stricmp(var->latched_string, BASEDIRNAME);
				const int has = var->flags & game_owed;

				var->flags &= ~game_owed;
				game_flags = restored ? game_owed : base ? 0 : has;

				if (restored || base)
				{
					game_owed = 0;
				}
			}
		}

		Z_Free(var->string);
		var->string = var->latched_string;
		var->latched_string = NULL;
		var->value = strtod(var->string, (char **)NULL);

		if (!strcmp(var->name, "game"))
		{
			FS_BuildGameSpecificSearchPath(var->string);
		}
	}
}

/*
 * Handles variable inspection and changing from the console
 */
qboolean
Cvar_Command(void)
{
	const cvar_serverdefault_t *d;
	char given[MAX_QPATH];
	const int owed = game_owed;
	cvar_t *v;

	/* check variables */
	v = Cvar_FindVar(Cvar_CheckReplacement(Cmd_Argv(0), true));

	if (!v)
	{
		return false;
	}

	/* perform a variable print or set */
	if (Cmd_Argc() == 1)
	{
		Com_Printf("\"%s\" is \"%s\"\n", v->name, v->string);
		return true;
	}

	/* a line of the player's that a server made run does not become the
	   value of a cvar that a server on another computer created, by a line
	   with words of its own: it could read it with $. The line is an unknown
	   command, as without that cvar. A cvar that a file of the player's
	   created, or the game that runs here, is set, and one that the program
	   has registered since with another default (FIX456). */
	d = Cvar_FindServerDefault(v->name);

	if (d && !strcmp(d->value, v->default_string) && (d->owner & TEXT_SERVER) &&
		Cbuf_ExecutingLineForServer())
	{
		return false;
	}

	/* Another evil hack: The user has just changed 'game' trough
	   the console. We reset userGivenGame to that value, otherwise
	   we would revert to the initialy given game at disconnect. A
	   server's line is not the user (Cvar_RestoreGame). It is set before
	   the change, whose config files can name another one. */
	Q_strlcpy(given, userGivenGame, sizeof(given));

	if (strcmp(v->name, "game") == 0 && !Cbuf_ExecutingServerText() &&
		FS_GameDirValid(Cmd_Argv(1)))
	{
		Q_strlcpy(userGivenGame, Cmd_Argv(1), sizeof(userGivenGame));

		/* The player goes to the base game, also where a server has put it in
		   use, and the line changes nothing: that takes the flag (FIX530). */
		if (given[0] && Q_stricmp(given, BASEDIRNAME) &&
			(!userGivenGame[0] || !Q_stricmp(userGivenGame, BASEDIRNAME)))
		{
			game_owed = 0;
		}
	}

	if (!Cvar_SetVar(v, Cmd_Argv(1), false))
	{
		Q_strlcpy(userGivenGame, given, sizeof(userGivenGame));
		game_owed = owed;
	}

	return true;
}

/*
 * Allows setting and defining of arbitrary cvars from console
 */
static void
Cvar_Set_f(void)
{
	const char *firstarg;
	int c;

	c = Cmd_Argc();

	if ((c != 3) && (c != 4))
	{
		Com_Printf("usage: set <variable> <value> [u / s]\n");
		return;
	}

	firstarg = Cvar_CheckReplacement(Cmd_Argv(1), false);

	if (c == 4)
	{
		const qboolean servers = Cbuf_ExecutingServerText() != TEXT_PLAYER;
		cvar_serverdefault_t *d;
		int flags, kept = 0;
		cvar_t *var;

		if (!strcmp(Cmd_Argv(3), "a"))
		{
			flags = CVAR_ARCHIVE;
		}
		else if (!strcmp(Cmd_Argv(3), "u"))
		{
			flags = CVAR_USERINFO;
		}
		else if (!strcmp(Cmd_Argv(3), "s"))
		{
			flags = CVAR_SERVERINFO;
		}
		else
		{
			Com_Printf("flags can only be 'a', 'u' or 's'\n");
			return;
		}

		var = Cvar_FindVar(firstarg);

		/* Same refusal as the three argument form. A cvar that does
		   not exist yet is created, so "+set" before registration
		   keeps working. */
		if (var && (var->flags & CVAR_NOSET))
		{
			Com_Printf("%s is write protected.\n", var->name);
			return;
		}

		/* the three argument form's check, for the flag asked for and
		   for the ones the cvar has */
		if (((flags | (var ? var->flags : 0)) & (CVAR_USERINFO | CVAR_SERVERINFO)) &&
			!Cvar_InfoValidate(Cmd_Argv(2)))
		{
			Com_Printf("invalid info cvar value\n");
			return;
		}

		/* Cvar_FullSet would replace the flags, CVAR_LATCH with them,
		   and set the value at once: a latched cvar takes it through
		   the latch and gains the flag */
		if (var && (var->flags & CVAR_LATCH))
		{
			const qboolean game = !strcmp(var->name, "game");

			/* the name of the game directory changes back when the
			   connection ends, and a server's flag would stay on
			   the player's (Cvar_RestoreGame, FIX454) */
			if (game && servers)
			{
				flags = 0;
			}

			/* an error in the files of that directory does not come back */
			game_flags = game ? flags : 0;

			if (Cvar_SetVar(var, Cmd_Argv(2), false))
			{
				var->flags |= flags;
			}

			game_flags = 0;
			return;
		}

		/* The player's flag takes the place of the others. A server's is
		   added to those that the player or the engine gave (TASK379): only
		   what a server gave to a cvar of its own goes. */
		d = Cvar_FindServerDefault(firstarg);

		if (servers && var)
		{
			kept = var->flags & ~(d ? d->flags : 0);
		}

		Cvar_FullSet(firstarg, Cmd_Argv(2), kept | flags);
		d = Cvar_FindServerDefault(firstarg);

		if (d)
		{
			d->flags = servers ? (flags & ~kept) : 0;
		}
	}
	else
	{
		Cvar_Set(firstarg, Cmd_Argv(2));
	}
}

/*
 * True if "set <name> "<value>"" read back runs exactly one set
 * of exactly this name and value.
 */
static qboolean
Cvar_WriteSafe(const char *name, const char *value)
{
	const unsigned char *c;

	if (!*name || strstr(name, "//") || strpbrk(value, "\"\n\r"))
	{
		return false;
	}

	/* Cbuf_Execute truncates a line of 1024 bytes or more, so the
	   read-back would run no set. The line is "set ", the name, a
	   space, a quote, the value, a quote and the newline. */
	if (strlen(name) + strlen(value) + 8 >= 1024)
	{
		return false;
	}

	for (c = (const unsigned char *)name; *c; c++)
	{
		if (*c <= ' ' || *c >= 0x7f || *c == ';' || *c == '"' || *c == '$')
		{
			return false;
		}
	}

	return true;
}

/*
 * Writes lines containing "set variable value" for all variables
 * with the archive flag set to true. The caller looks at the results,
 * as for Key_WriteBindings.
 */
void
Cvar_WriteVariables(FILE *f)
{
	const cvar_t *var;

	for (var = cvar_vars; var; var = var->next)
	{
		if (var->flags & CVAR_ARCHIVE)
		{
			const cvar_borrowed_t *b = *Cvar_FindBorrowed(var->name);
			const char *value = b ? b->value : var->string;

			/* A cvar a server wrote is not the player's setting: skip it
			   silently, before the safety check, so a server-written
			   value is never named by the line below. Under one that the
			   engine derived from a server's is the player's still. */
			if (b ? b->owner : Cvar_ServerWrote(var->name))
			{
				value = !b ? Cvar_KeptValue(var->name) : b->kept ? b->replaced : NULL;
			}

			if (!value) continue;

			/* The tokenizer has no escape and the name is written
			   unquoted. A quote in the value would end it early, a
			   newline always splits, and in the name a ';' or a
			   space, a control or high byte, a '$' (macro expansion)
			   or a "//" (comment) would change how the line parses at
			   the next start. Refuse to write such a cvar. */
			if (!Cvar_WriteSafe(var->name, value))
			{
				Com_Printf("Not saving cvar %s: its name or value cannot be written back.\n",
						var->name);
				continue;
			}

			fprintf(f, "set %s \"%s\"\n", var->name, value);
		}
	}
}

static void
Cvar_List_f(void)
{
	cvar_t *var;
	int i;

	i = 0;

	for (var = cvar_vars; var; var = var->next, i++)
	{
		if (var->flags & CVAR_ARCHIVE)
		{
			Com_Printf("*");
		}
		else
		{
			Com_Printf(" ");
		}

		if (var->flags & CVAR_USERINFO)
		{
			Com_Printf("U");
		}
		else
		{
			Com_Printf(" ");
		}

		if (var->flags & CVAR_SERVERINFO)
		{
			Com_Printf("S");
		}
		else
		{
			Com_Printf(" ");
		}

		if (var->flags & CVAR_NOSET)
		{
			Com_Printf("-");
		}
		else if (var->flags & CVAR_LATCH)
		{
			Com_Printf("L");
		}
		else
		{
			Com_Printf(" ");
		}

		Com_Printf(" %s \"%s\"\n", var->name, var->string);
	}

	Com_Printf("%i cvars\n", i);
}

qboolean userinfo_modified;

static char *
Cvar_BitInfo(int bit)
{
	static char info[MAX_INFO_STRING];
	cvar_t *var;

	info[0] = 0;

	for (var = cvar_vars; var; var = var->next)
	{
		if (var->flags & bit)
		{
			Info_SetValueForKey(info, var->name, var->string);
		}
	}

	return info;
}

/*
 * returns an info string containing
 * all the CVAR_USERINFO cvars
 */
char *
Cvar_Userinfo(void)
{
	return Cvar_BitInfo(CVAR_USERINFO);
}

/*
 * returns an info string containing
 * all the CVAR_SERVERINFO cvars
 */
char *
Cvar_Serverinfo(void)
{
	return Cvar_BitInfo(CVAR_SERVERINFO);
}

/*
 * Increments the given cvar by 1 or adds the
 * optional given float value to it.
 */
static void
Cvar_Inc_f(void)
{
	const char *var_name, *text;
	char string[MAX_QPATH];
	cvar_t *var;
	float value;

	if (Cmd_Argc() < 2)
	{
		Com_Printf("Usage: %s <cvar> [value]\n", Cmd_Argv(0));
		return;
	}

	var_name = Cvar_CheckReplacement(Cmd_Argv(1), true);
	var = Cvar_FindVar(var_name);

	if (!var)
	{
		Com_Printf("%s is not a cvar\n", var_name);
		return;
	}

	text = Cvar_AfterLoan(var->name, NULL, NULL);

	if (!Cvar_IsFloat(text))
	{
		Com_Printf("\"%s\" is \"%s\", can't %s\n", var->name, text, Cmd_Argv(0));
		return;
	}

	value = 1;

	if (Cmd_Argc() > 2)
	{
		value = atof(Cmd_Argv(2));
	}

	if (!strcmp(Cmd_Argv(0), "dec"))
	{
		value = -value;
	}

	Com_sprintf(string, sizeof(string), "%f", Cvar_ValueAfterLoan(var->name) + value);
	Cvar_SetVar(var, string, false);
}

/*
 * Resets a cvar to its default value.
 */
static void
Cvar_ResetVar(cvar_t *var)
{
	const cvar_serverdefault_t *d = Cvar_FindServerDefault(var->name);
	const char *was = var->latched_string ? var->latched_string : var->string;
	const qboolean changed = strcmp(was, var->default_string) != 0;
	const int before = Cvar_ServerWrote(var->name);
	cvar_borrowed_t *b = *Cvar_FindBorrowed(var->name);
	int owner;

	/* the default will wait (Cvar_WaitsForGiveBack), and is whose it is there
	   too, as below (TASK379) */
	if (b && b->value && Cvar_Writer() == WRITER_PLAYER)
	{
		const qboolean waits = strcmp(b->value, var->default_string) != 0;

		Cvar_SetVar(var, var->default_string, false);

		if (waits && d && !strcmp(d->value, var->default_string) &&
			!strcmp(b->value, var->default_string))
		{
			b->owner = Cvar_KeptOwner(d->owner);
			b->replaced[0] = '\0';
			b->kept = false;
		}

		return;
	}

	Cvar_SetVar(var, var->default_string, false);
	was = var->latched_string ? var->latched_string : var->string;

	/* A reset that changed nothing changed no owner. */
	if (!changed || strcmp(was, var->default_string))
	{
		return;
	}

	/* a default a server line created is the server's value: the
	   reset leaves the cvar the server's (FIX168), and another server's
	   also where the game that runs here resets it: the text is not its
	   own (FIX455). Only while the default is still the one the server's
	   line created: Cvar_Get replaces it when the engine registers the
	   cvar later */
	if (d && !strcmp(d->value, var->default_string))
	{
		owner = Cvar_KeptOwner(d->owner);
	}
	/* any other is the player's or the program's: a server that puts it
	   back wrote none of its words (FIX456) */
	else if (Cvar_WriterOwner() == TEXT_SERVER)
	{
		owner = TEXT_LINE;
	}
	else
	{
		return;
	}

	Cvar_SetServerMark(var->name, var->latched_string ?
			Cvar_OwnerOfTwo(before, owner) : owner, "");
}

static void
Cvar_Reset_f(void)
{
	const char *var_name;
	cvar_t *var;

	if (Cmd_Argc() < 2)
	{
		Com_Printf("Usage: %s <cvar>\n", Cmd_Argv(0));
		return;
	}

	var_name = Cvar_CheckReplacement(Cmd_Argv(1), true);
	var = Cvar_FindVar(var_name);

	if (!var)
	{
		Com_Printf("%s is not a cvar\n", var_name);
		return;
	}

	Com_Printf("%s: %s\n", var->name, var->default_string);
	Cvar_ResetVar(var);
}

/*
 * Resets all known cvar (with the exception of `game') to
 * their default values. vid_gl3_taken is no setting but says what has
 * been done (TASK382): at its default, the next start would put the old
 * renderer's values in the place of the defaults again. So does cl_md5_given
 * (TASK422), and r_md5 would be on again at the next start.
 */
static void
Cvar_ResetAll_f(void)
{
	cvar_t *var;

	for (var = cvar_vars; var; var = var->next)
	{
		if ((var->flags & CVAR_NOSET))
		{
			continue;
		}
		else if ((strcmp(var->name, "game") == 0) || (strcmp(var->name, "vid_gl3_taken") == 0) ||
			(strcmp(var->name, "cl_md5_given") == 0))
		{
			continue;
		}

		Cvar_ResetVar(var);
	}
}

/*
 * Toggles a cvar between 0 and 1 or the given values.
 */
static void
Cvar_Toggle_f(void)
{
	const char *var_name, *text;
	cvar_t *var;
	int i, argc = Cmd_Argc();

	if (argc < 2)
	{
		Com_Printf("Usage: %s <cvar> [values]\n", Cmd_Argv(0));
		return;
	}

	var_name = Cvar_CheckReplacement(Cmd_Argv(1), true);
	var = Cvar_FindVar(var_name);

	if (!var)
	{
		Com_Printf("%s is not a cvar\n", var_name);
		return;
	}

	text = Cvar_AfterLoan(var->name, NULL, NULL);

	if (argc < 3)
	{
		if (!strcmp(text, "0"))
		{
			Cvar_SetVar(var, "1", false);
		}
		else if (!strcmp(text, "1"))
		{
			Cvar_SetVar(var, "0", false);
		}
		else
		{
			Com_Printf("\"%s\" is \"%s\", can't toggle\n", var->name, text);
		}

		return;
	}

	for (i = 0; i < argc - 2; i++)
	{
		if (!Q_stricmp(text, Cmd_Argv(2 + i)))
		{
			i = (i + 1) % (argc - 2);
			Cvar_SetVar(var, Cmd_Argv(2 + i), false);

			return;
		}
	}

	Com_Printf("\"%s\" is \"%s\", can't cycle\n", var->name, text);
}

/*
 * Reads in all archived cvars
 */
void
Cvar_Init(void)
{
	cvar_vars = NULL;

	Cmd_AddCommand("cvarlist", Cvar_List_f);
	Cmd_AddCommand("dec", Cvar_Inc_f);
	Cmd_AddCommand("inc", Cvar_Inc_f);
	Cmd_AddCommand("reset", Cvar_Reset_f);
	Cmd_AddCommand("resetall", Cvar_ResetAll_f);
	Cmd_AddCommand("set", Cvar_Set_f);
	Cmd_AddCommand("toggle", Cvar_Toggle_f);
}

/*
 * Free list of cvars
 */
static void
Cvar_FreeList(void)
{
	cvar_t *var;

	for (var = cvar_vars; var;)
	{
		cvar_t *next;

		Z_Free(var->name);
		Z_Free(var->string);
		Z_Free(var->default_string);
		Z_Free(var->latched_string);

		next = var->next;
		Z_Free(var);
		var = next;
	}

	cvar_vars = NULL;
	Cvar_FreeServerMarks();
	Cvar_SavedDrop();

	while (cvar_borrowed)
	{
		Cvar_FreeBorrowed(&cvar_borrowed);
	}
}

void
Cvar_Fini(void)
{
	Cvar_FreeList();

	Cmd_RemoveCommand("cvarlist");
	Cmd_RemoveCommand("dec");
	Cmd_RemoveCommand("inc");
	Cmd_RemoveCommand("reset");
	Cmd_RemoveCommand("resetall");
	Cmd_RemoveCommand("set");
	Cmd_RemoveCommand("toggle");
}

