/*
 * Copyright (C) 1997-2001 Id Software, Inc.
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The key bindings and who wrote them (FIX156), apart from the rest of
 * the keyboard code so that the unit tests link it: it needs no SDL, no
 * menu and no key name table but Key_KeynumToString.
 *
 * A binding a server line writes is the server's, as an alias is
 * (Cmd_Alias_f): pressing the key picks when it runs, the server picked
 * what, so Key_Event queues it as server text and a command that
 * refuses a server's use refuses it.
 *
 * What config.cfg saves is only ever what the player's own text wrote:
 * each key keeps the player's last binding apart (keybindplayer[]),
 * which only the player's text writes, and Key_WriteBindingLines writes
 * that. A server write never removes or replaces it. A server line
 * that writes the player's own binding gives the key back to the
 * player, so a server line that runs the player's config.cfg, its
 * leading unbindall included (`exec config.cfg`, or `game <dir>` on a
 * remote client, which runs default.cfg and config.cfg inside that
 * line), leaves every key the player's and config.cfg as it was.
 *
 * =======================================================================
 */

#include "header/client.h"
#include "input/header/padmap.h"
#include "input/header/touch.h"

char *keybindings[K_LAST];
/* the player's own last binding of each key: what config.cfg saves */
static char *keybindplayer[K_LAST];
/* not TEXT_PLAYER if a server line wrote keybindings[] for this key: a
   press queues it as the text of that server */
static int keybindserver[K_LAST];

/* Replaces *slot by a copy of binding (which may be *slot itself). */
static void
Key_SetBody(char **slot, const char *binding)
{
	size_t l = strlen(binding);
	char *new = Z_Malloc(l + 1);

	memcpy(new, binding, l + 1);

	if (*slot)
	{
		Z_Free(*slot);
	}

	*slot = new;
}

void
Key_SetBinding(int keynum, const char *binding)
{
	int server;

	/* a key number outside the tables, for example a server's
	   `bind "<0x80>" x` where char is signed, binds nothing */
	if ((keynum < 0) || (keynum >= K_LAST) || !binding)
	{
		return;
	}

	server = Cbuf_ExecutingServerText();

	if (!server)
	{
		Key_SetBody(&keybindplayer[keynum], binding);
	}
	else if (!strcmp(binding, keybindplayer[keynum] ? keybindplayer[keynum] : ""))
	{
		/* the player's own binding: the key is the player's again */
		server = TEXT_PLAYER;
	}

	Key_SetBody(&keybindings[keynum], binding);
	keybindserver[keynum] = server;
}

/* True if a press of keynum queues its binding as the server's text;
   a key outside the tables is never the player's. */
qboolean
Key_BindingIsServer(int keynum)
{
	if ((keynum < 0) || (keynum >= K_LAST))
	{
		return true;
	}

	return keybindserver[keynum];
}

/* The Keys menu clearing a key. A key the player owns becomes unbound,
   which is what the player sees. A key the server owns shows the
   server's command, and clearing it removes only that: the key goes
   back to what the player saved (unbound if nothing), which the menu
   never showed and so must not erase. */
void
Key_ClearForPlayer(int keynum)
{
	if ((keynum < 0) || (keynum >= K_LAST))
	{
		return;
	}

	if (keybindserver[keynum])
	{
		Key_SetBody(&keybindings[keynum],
				keybindplayer[keynum] ? keybindplayer[keynum] : "");
		keybindserver[keynum] = TEXT_PLAYER;
		return;
	}

	Key_SetBinding(keynum, "");
}

const char *
Key_PlayerBinding(int keynum)
{
	if ((keynum < 0) || (keynum >= K_LAST) || !keybindplayer[keynum])
	{
		return "";
	}

	return keybindplayer[keynum];
}

/* Key_SetBody, where a NULL binding empties the slot: Key_Event tells a
   key never bound (NULL) from one bound to nothing. */
static void
Key_CopyBody(char **slot, const char *binding)
{
	if (binding)
	{
		Key_SetBody(slot, binding);
	}
	else if (*slot)
	{
		Z_Free(*slot);
		*slot = NULL;
	}
}

/* Copies the three slots of a key into saved, freeing what it held; a key
   outside the tables is saved as never bound. */
void
Key_SaveBinding(int keynum, keysaved_t *saved)
{
	if ((keynum < 0) || (keynum >= K_LAST))
	{
		Key_FreeSaved(saved);
		return;
	}

	Key_CopyBody(&saved->inuse, keybindings[keynum]);
	Key_CopyBody(&saved->player, keybindplayer[keynum]);
	saved->server = keybindserver[keynum];
}

/* Puts the three slots back as Key_SaveBinding copied them, the owner too:
   a server's binding is the server's again, and what config.cfg saves is
   the player's text of then. Under server text it does nothing. */
void
Key_RestoreBinding(int keynum, const keysaved_t *saved)
{
	if (Cbuf_ExecutingServerText() || (keynum < 0) || (keynum >= K_LAST))
	{
		return;
	}

	Key_CopyBody(&keybindings[keynum], saved->inuse);
	Key_CopyBody(&keybindplayer[keynum], saved->player);
	keybindserver[keynum] = saved->server;
}

void
Key_FreeSaved(keysaved_t *saved)
{
	Key_CopyBody(&saved->inuse, NULL);
	Key_CopyBody(&saved->player, NULL);
	saved->server = TEXT_PLAYER;
}

/* Queues text from key's binding as one line, as the text of whoever wrote
   it, a TEXT_*: the server's if a server did, and with whose words it holds
   (FIX456); a key outside the tables has no binding and queues nothing. In
   a full buffer the console names the key, never the text. */
void
Key_AddBindingText(int key, const char *text)
{
	if ((key < 0) || (key >= K_LAST))
	{
		return;
	}

	Cbuf_AddBindingLine(text, keybindserver[key], Key_KeynumToString(key));
}

/* unbindall: every bound key gets the empty binding; from the player's
   text that clears what config.cfg saves too, from a server's it does
   not. */
void
Key_UnbindAll(void)
{
	int i;

	for (i = 0; i < K_LAST; i++)
	{
		if (keybindings[i])
		{
			Key_SetBinding(i, "");
		}
	}
}

/* The "bind key value" lines of config.cfg: the player's own bindings,
   never a server's, which the next start would run as the player's. */
void
Key_WriteBindingLines(FILE *f)
{
	int i;
	const char *name;

	for (i = 0; i < K_LAST; i++)
	{
		if (keybindplayer[i] && keybindplayer[i][0])
		{
			name = Key_KeynumToString(i);

			/* a body with a quote ends its own quoted string, one
			   with a line break ends the line: the rest would run as
			   a second command at the next start (FIX166). The key
			   names are the engine's (a printable character other
			   than ; " ' $ and space, or a table name), but a name
			   that is empty or holds one of those is refused too. */
			if (!name[0] || strpbrk(name, " ;\"$\t\r\n"))
			{
				Com_Printf("Not saving bind for a key whose name cannot be written back.\n");
				continue;
			}

			if (strpbrk(keybindplayer[i], "\"\n\r"))
			{
				Com_Printf("Not saving bind for %s: its body holds a quote or a line break.\n",
						name);
				continue;
			}

			fprintf(f, "bind %s \"%s\"\n", name, keybindplayer[i]);
		}
	}
}

/* Frees every binding, the player's saved ones too, at shutdown. */
void
Key_FreeBindings(void)
{
	int i;

	for (i = 0; i < K_LAST; ++i)
	{
		if (keybindings[i])
		{
			Z_Free(keybindings[i]);
			keybindings[i] = NULL;
		}

		if (keybindplayer[i])
		{
			Z_Free(keybindplayer[i]);
			keybindplayer[i] = NULL;
		}

		keybindserver[i] = TEXT_PLAYER;
	}
}

/*
 * TASK342: the one writer of the controller's default bindings. Each key
 * of keys (nkeys of them), or with keys NULL each row of the default
 * mapping in its order, gets its default command (PadMap_DefaultFor) as
 * the player's binding where rule consents:
 *
 * PADDEF_FIRST_START, the iOS first start (Key_PadDefaultsFirstStart):
 *   Touch_WantBind(have_config, the key is bound in effect), so a start
 *   with a config.cfg binds nothing and a bound key is never replaced;
 * PADDEF_AUTOBIND, the autobind (Key_PadDefaultsFill): the player left
 *   the key unbound and the server does not own it now; have_config is
 *   not read;
 * PADDEF_RESTORE, the player's "restore defaults" (KeyPreset_Apply), and the
 *   end of "reset to defaults" (Key_PadDefaultsUnbound): every key given,
 *   whoever bound it; have_config is not read.
 *
 * Who calls it keeps its own trigger: when it runs, and what else it does.
 */
void
Key_PadDefaultsWrite(const int *keys, int nkeys, paddef_rule_t rule, qboolean have_config)
{
	const char *cmd;
	char buf[64];
	int i, k;

	for (i = 0; keys ? i < nkeys : PadMap_Default(i, &k, &cmd); i++)
	{
		qboolean want;

		if (keys)
		{
			k = keys[i];

			if (k < 0 || k >= K_LAST || !(cmd = PadMap_DefaultFor(k)))
			{
				continue;
			}
		}

		if (rule == PADDEF_FIRST_START)
		{
			want = Touch_WantBind(have_config, keybindings[k] && keybindings[k][0]);
		}
		else
		{
			want = rule == PADDEF_RESTORE ||
				((!keybindplayer[k] || !keybindplayer[k][0]) && !keybindserver[k]);
		}

		if (want)
		{
			Q_strlcpy(buf, cmd, sizeof(buf));
			Key_SetBinding(k, buf);
		}
	}
}

/*
 * TASK333, FIX383: the controller's default mapping, for a physical
 * controller opened while joy_autobind is on; Key_PadAutoBind
 * (cl_keyboard.c) calls it and defers it while server text runs. The
 * judge and the fill read the player's own bindings, what config.cfg
 * saves, never the ones in effect, which a server's unbindall or bind
 * changed without the player: when no controller button is bound by
 * the player (each unbound or holding its own default,
 * PadMap_Untouched), the default fills each key the player left
 * unbound and the server does not own now, as the player's binding.
 * Either way joy_autobind turns off: it happens once, and a key the
 * player unbinds later stays unbound. Under server text it does
 * nothing.
 *
 * TASK379: whether to fill is the player's own number of joy_autobind,
 * never the one that a server's line put over it: its 1 does not fill the
 * pad again, its 0 does not keep the defaults away. The 0 is written as
 * the player's, also over a server's value, or config.cfg would have none
 * and the next start would fill again.
 */
void
Key_PadDefaultsFill(qboolean physical)
{
	qboolean wanted;

	Cvar_Get("joy_autobind", "1", CVAR_ARCHIVE);

	if (Cbuf_ExecutingServerText() || !physical)
	{
		return;
	}

	wanted = Cvar_PlayersNumber("joy_autobind") != 0;

	if (wanted || Cvar_ServerWrote("joy_autobind"))
	{
		Cvar_SetByPlayer("joy_autobind", "0");
	}

	if (!wanted || !PadMap_Untouched(keybindplayer))
	{
		return;
	}

	Key_PadDefaultsWrite(NULL, 0, PADDEF_AUTOBIND, false);

	Com_Printf("The controller has the default mapping (joy_autobind).\n");
}

/*
 * TASK384: the command bind_gamepad, the last line of the options menu's
 * "reset to defaults". It waits in the command buffer behind the exec lines
 * of the two files, so it runs when they have, however long a "wait" holds
 * them back. A button that they bound keeps that; one that the player has no
 * binding for gets its default as the player's own, also where a server has
 * bound it meanwhile. It asks nothing about the line that it runs in: the
 * registry refuses a server's (Cmd_AddPlayerCommand in Key_Init).
 */
void
Key_PadDefaultsUnbound(void)
{
	const char *cmd;
	int i, k;

	for (i = 0; PadMap_Default(i, &k, &cmd); i++)
	{
		if (!Key_PlayerBinding(k)[0])
		{
			Key_PadDefaultsWrite(&k, 1, PADDEF_RESTORE, false);
		}
	}
}

/*
 * TASK150: the iOS first start. A start with no config.cfg yet binds the
 * gamepad keys that have no binding (the touch controls and a physical
 * controller both act through them). A binding that is there, from
 * the game's configuration files or the user's, is never replaced, and
 * a start with a config.cfg binds nothing: what was unbound stays so.
 *
 * It runs once per start, which *done records: a game directory change
 * runs the configs again, and the keys are left as they are.
 */
void
Key_PadDefaultsFirstStart(qboolean *done)
{
	const int *keys;
	int nkeys, have_config;

	if (*done)
	{
		return;
	}

	*done = true;
	have_config = FS_LoadFile("config.cfg", NULL) >= 0;

	nkeys = PadMap_TouchKeys(&keys);
	Key_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);
}
