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
 * This file implements the non generic part of the menu system, e.g.
 * the menu shown to the player. Beware! This code is very fragile and
 * should only be touched with great care and exessive testing.
 * Otherwise strange things and hard to track down bugs can occure. In a
 * better world someone would rewrite this file to something more like
 * Quake III Team Arena.
 *
 * =======================================================================
 */

#include <ctype.h>

#include "../header/client.h"
#include "../input/header/gyro.h"
#include "../input/header/input.h"
#include "../input/header/keypreset.h"
#include "../input/header/touch.h"
#include "../sound/header/local.h"
#include "../header/upscale.h"
#include "../header/upscale_metalfx.h"
#include "../header/upscale_vt.h"
#include "header/qmenu.h"
#include "header/optimize.h"
#include "header/vidrules.h"

/* Number of the frames of the spinning quake logo */
#define NUM_CURSOR_FRAMES 15
static int m_cursor_width = 0;

/* Signals the file system to start the demo loop. */
qboolean menu_startdemoloop;

void M_Menu_Main_f(void);
static void M_Menu_Game_f(void);
static void M_Menu_LoadGame_f(void);
static void M_Menu_SaveGame_f(void);
static void M_Menu_PlayerConfig_f(void);
static void M_Menu_DownloadOptions_f(void);
static void M_Menu_Credits_f(void);
static void M_Menu_Mods_f(void);
static void M_Menu_Multiplayer_f(void);
static void M_Menu_Multiplayer_Keys_f(void);
static void M_Menu_JoinServer_f(void);
static void M_Menu_AddressBook_f(void);
static void M_Menu_StartServer_f(void);
static void M_Menu_DMOptions_f(void);
void M_Menu_Video_f(void);
void VID_Preset_f(void);              /* videomenu.c: vid_preset, a graphics preset by its name (TASK396) */
void M_Menu_GfxSpeed_f(void);         /* videomenu.c: the presets' page after "optimize speed" (TASK374) */
static void M_Menu_Options_f(void);
static void M_Menu_Keys_f(void);
static void M_Menu_Joy_f(void);
static void M_Menu_Quit_f(void);
static void M_EndWait(menuframework_s *m);
static qboolean M_PlacePreview(const menuframework_s *menu);
void M_Menu_Credits(void);

qboolean m_entersound; /* play after drawing a frame, so caching won't disrupt the sound */

/* Maximal number of submenus */
#define MAX_MENU_DEPTH 8

static menuframework_s *m_layers[MAX_MENU_DEPTH];
static int m_menudepth;
static qboolean m_unseen[MAX_MENU_DEPTH];	/* of each layer: a server's line brought it up, and the player has not
											   seen it since (M_Keydown, FIX523) */
static unsigned m_pagenumber;	/* M_PageNumber: goes up with each page opened or left, each flag changed by
								   M_SetArmed, each server found, each new list to confirm, each other set of
								   buttons (ControllerSetFunc) and each time the menu is taken from the screen
								   (M_Covered) */

static menupopup_s m_popup;

/*
 * What comes up by itself has to be on the screen for this many ms before a
 * press can be meant for it. A finger on its way to a message box that ends
 * by its time lands on what lay behind it: no look counts as shown for as
 * long after the first frame without the box (FIX505). A box that a press
 * closed does not wait. A page that a server's line brought up takes no key
 * for as long after its first frame (FIX523). M_Seen counts it.
 */
#define UNSEEN_MS 250

typedef struct
{
	int drawn;	/* cls.realtime in the turn whose frame drew it first, 0 for none */
	int since;	/* and in the next turn, 0 for not yet */
} menulook_t;

static menulook_t m_pagelook;	/* the page on top */
static menulook_t m_boxlook;	/* what a box left behind that ended by its time */

/* What the last frame showed of all that decides what a press means: the page, the message box, the window and the
   menu scale, by which the rows are placed, and the touch layer's layout: its safe rectangle, which is where the
   window's picture lies on the glass, and the keys of the touch pad, with whether they are drawn. */
static struct
{
	unsigned look;	/* its number */
	unsigned page, boxes;
	qboolean box;
	int width, height;
	float scale;
	touch_layout_t pad;
	int pad_hidden;
} m_shown;

menuframework_s *
M_GetActiveMenu(void)
{
	return ((m_menudepth > 0) && (m_menudepth < MAX_MENU_DEPTH)) ?
		m_layers[m_menudepth - 1] : NULL;
}

static qboolean
M_IsGame(const char *gamename)
{
	cvar_t *game = Cvar_Get("game", "", CVAR_LATCH | CVAR_SERVERINFO);

	if (strcmp(game->string, gamename) == 0
		|| (strcmp(gamename, BASEDIRNAME) == 0 && strcmp(game->string, "") == 0))
	{
		return true;
	}

	return false;
}

/* The name of a map or a mod, read from a directory or from maps.lst, goes
   into a line of command text only if the line stays one command: a volume
   may give back a ';' that was not written (FIX435). Else a popup says so. */
static qboolean
M_NameFitsCommand(const char *name)
{
	if (!name[Cmd_NameSpan(name)])
	{
		return true;
	}

	Menu_StartPopup(&m_popup,
		"This name holds a ';', a quote\n"
		"or a control character: rename\n"
		"it to start it from here.",
		3000);

	return false;
}

/*
 * A field that shows a cvar's text and writes it back later: when the menu
 * closes, by whatever line or message, or when it starts a game. The text
 * that a server wrote stays the server's then, and the player's the player's,
 * whoever has written the cvar while the menu was open (FIX454). A text that
 * the player edited is theirs (FIX443), but for one that still holds a part
 * of the server's and would do something in a line: they may not have seen
 * what it does. Emptied and typed anew, any text but the server's own is
 * theirs: that one typed again changes nothing, and so no owner.
 */
static void
M_FieldFromCvar(menufield_s *f, const char *var_name, int len, int vislen)
{
	Field_InitState(f, Cvar_VariableString(var_name), len, vislen);
	f->by_server = Cvar_ServerWrote(var_name);
}

static void
M_FieldToCvar(const menufield_s *f, const char *var_name)
{
	Cvar_SetBack(var_name, f->buffer,
		(f->generic.touched && Cmd_TextIsPlain(f->buffer)) ? TEXT_PLAYER : f->by_server);
}

void
M_ForceMenuOff(void)
{
	int i;

	for (i = m_menudepth - 1; i >= 0; i--)
	{
		menuframework_s *menu = m_layers[i];

		if (menu && menu->close)
		{
			menu->close(menu);
		}
	}

	/* one whose time is over too, that the last frame showed it, and the quarter of a second after it: the next menu
	   waits for none of them (M_Draw) */
	Menu_ClosePopup(&m_popup);
	m_shown.box = false;
	m_boxlook.drawn = 0;

	m_menudepth = 0;

	cls.key_dest = key_game;
	Key_MarkAllUp();
	Cvar_Set("paused", "0");
}

/*
 * Sets or clears a flag by which the next select, or the next key, does
 * another thing than the one before: a warning that the next select
 * confirms, a question, a wait for a key. Each such flag of the menus is
 * changed here and nowhere else (tests/check-menu-audit.sh), for that is a
 * new page to a finger: one that was down before is not the answer.
 */
void
M_SetArmed(int *flag, int on)
{
	if (*flag != on)
	{
		*flag = on;
		m_pagenumber++;
	}
}

void
M_ShowMessage(const char *text)
{
	Menu_StartPopup(&m_popup, text, 0);	/* until a key closes it */
}

qboolean
M_BoxOpen(void)
{
	return Menu_PopupActive(&m_popup);
}

/*
 * True while a server's line runs, or one of the player's that a server had
 * run: what it does to the menus is not the player's doing, whose keys are
 * meant for what they saw before (m_unseen).
 */
static qboolean
M_InServersLine(void)
{
	return Cbuf_ExecutingServerText() || Cbuf_ExecutingLineForServer();
}

static void
M_PopMenu(qboolean silent)
{
	menuframework_s *menu;

	m_pagenumber++;
	m_pagelook.drawn = 0;

	if (m_menudepth <= 0)
	{
		M_ForceMenuOff();
		return;
	}

	menu = M_GetActiveMenu();

	if (menu && menu->close)
	{
		menu->close(menu);
	}

	m_menudepth--;

	if (m_menudepth && M_InServersLine())
	{
		m_unseen[m_menudepth - 1] = true;
	}

	if (silent)
	{
		return;
	}

	S_StartLocalSound(menu_out_sound);

	if (!m_menudepth)
	{
		M_ForceMenuOff();

		/* play music */
		if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
				OGG_Status() == PAUSE && cl.attractloop == false)
		{
			Cbuf_AddText("ogg toggle\n");
		}
	}
}

/*
 * Closes every menu after a command has opened one, and lets the music go on
 * as the last Esc does. That menu's pause is still in the command buffer when
 * the music plays now, so what waits there is answered with another "ogg
 * toggle"; music that an earlier menu paused gets its one.
 */
void
M_LeaveMenus(void)
{
	qboolean opened = m_menudepth > 0;

	M_ForceMenuOff();

	if (Cvar_VariableValue("ogg_pausewithgame") == 1 && cl.attractloop == false)
	{
		int status = OGG_Status();

		if (status == PAUSE || (status == PLAY && opened))
		{
			Cbuf_AddText("ogg toggle\n");
		}
	}
}

/*
 * This crappy function maintaines a stack of opened menus.
 * The steps in this horrible mess are:
 *
 * 1. But the game into pause if a menu is opened
 *
 * 2. If the requested menu is already open, close it.
 *
 * 3. If the requested menu is already open but not
 *    on top, close all menus above it and the menu
 *    itself. This is necessary since an instance of
 *    the reqeuested menu is in flight and will be
 *    displayed.
 *
 * 4. Save the previous menu on top (which was in flight)
 *    to the stack and make the requested menu the menu in
 *    flight.
 */
void
M_PushMenu(menuframework_s* menu)
{
	int i;
	int alreadyPresent = 0;

	if (menu == NULL)
	{
		return;
	}

	M_EndWait(NULL);	/* the page that waits for a key is covered or left */

	if ((Cvar_VariableValue("maxclients") == 1) &&
			Com_ServerState())
	{
		Cvar_Set("paused", "1");
	}


	/* pause music */
	if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
		OGG_Status() == PLAY && cl.attractloop == false)
	{
		Cbuf_AddText("ogg toggle\n");
	}

	/* if this menu is already open (and on top),
	   close it => toggling behaviour */
	if (M_GetActiveMenu() == menu)
	{
		M_PopMenu(false);
		return;
	}

	/* if this menu is already present, drop back to
	   that level to avoid stacking menus by hotkeys */
	for (i = 0; i < m_menudepth; i++)
	{
		if (m_layers[i] == menu)
		{
			alreadyPresent = 1;
			break;
		}
	}

	/* menu was already opened further down the stack: close
	   all above it. Its own layer goes without its close
	   hook, which would free what the caller has just built */
	while (alreadyPresent && m_menudepth > i + 1)
	{
		M_PopMenu(false);
	}

	if (alreadyPresent)
	{
		m_menudepth = i;
	}

	if (m_menudepth >= MAX_MENU_DEPTH)
	{
		Com_Printf("Too many open menus!\n");
		return;
	}

	m_unseen[m_menudepth] = M_InServersLine();
	m_pagelook.drawn = 0;
	m_layers[m_menudepth] = menu;
	m_menudepth++;
	m_pagenumber++;

	m_entersound = true;

	cls.key_dest = key_menu;

	/* a page with a panel was built before it was known whether it has the room */
	if (menu->preview)
	{
		M_PlacePreview(menu);
		Menu_FollowWindow(menu);
	}
}

extern qboolean japanese_confirm;

int
Key_GetMenuKey(int key)
{
	switch (key)
	{
		case K_KP_UPARROW:
			if (IN_NumpadIsOn() == true) { break; }
		case K_UPARROW:
		case K_DPAD_UP:
			return K_UPARROW;

		case K_TAB:
		case K_KP_DOWNARROW:
			if (IN_NumpadIsOn() == true) { break; }
		case K_DOWNARROW:
		case K_DPAD_DOWN:
			return K_DOWNARROW;

		case K_KP_LEFTARROW:
			if (IN_NumpadIsOn() == true) { break; }
		case K_LEFTARROW:
		case K_DPAD_LEFT:
		case K_SHOULDER_LEFT:
			return K_LEFTARROW;

		case K_KP_RIGHTARROW:
			if (IN_NumpadIsOn() == true) { break; }
		case K_RIGHTARROW:
		case K_DPAD_RIGHT:
		case K_SHOULDER_RIGHT:
			return K_RIGHTARROW;

		case K_MOUSE1:
		case K_MOUSE2:
		case K_MOUSE3:
		case K_MOUSE4:
		case K_MOUSE5:

		case K_KP_ENTER:
		case K_ENTER:
			return K_ENTER;

		case K_KP_DEL:
			if (IN_NumpadIsOn() == true) { break; }
		case K_DEL:
			return K_DEL;

		case K_BACKSPACE:
		case K_BTN_NORTH:
			return K_BACKSPACE;

		case K_KP_INS:
			if (IN_NumpadIsOn() == true) { break; }
		case K_INS:
			return K_INS;

		case K_BTN_SOUTH:
			if (japanese_confirm) return K_ESCAPE;
			else return K_ENTER;

		case K_BTN_EAST:
			if (japanese_confirm) return K_ENTER;
			else return K_ESCAPE;
	}

	return key;
}

const char *
Default_MenuKey(menuframework_s *m, int key)
{
	const char *sound;
	menucommon_s *item;
	int menu_key;

	if (Menu_PopupActive(&m_popup))
	{
		Menu_ClosePopup(&m_popup);
		return NULL;
	}

	menu_key = Key_GetMenuKey(key);

	item = Menu_ItemAtCursor(m);

	if (item && item->type == MTYPE_FIELD)
	{
		if (Field_Key((menufield_s *)item, key))
		{
			return NULL;
		}
	}

	sound = NULL;

	switch (menu_key)
	{
		case K_ESCAPE:
			Field_ResetCursor(m);
			M_PopMenu(false);
			break;

		case K_UPARROW:
			Field_ResetCursor(m);
			m->cursor--;
			Menu_AdjustCursor(m, -1);
			sound = menu_move_sound;
			break;

		case K_DOWNARROW:
			Field_ResetCursor(m);
			m->cursor++;
			Menu_AdjustCursor(m, 1);
			sound = menu_move_sound;
			break;

		case K_LEFTARROW:
			if (Menu_SlideItem(m, -1))
			{
				sound = menu_move_sound;
			}
			break;

		case K_RIGHTARROW:
			if (Menu_SlideItem(m, 1))
			{
				sound = menu_move_sound;
			}
			break;

		case K_ENTER:
			if (Menu_SelectItem(m))
			{
				sound = menu_move_sound;
			}
			break;
	}

	return sound;
}

void
Default_MenuDraw(menuframework_s *m)
{
	Menu_Draw(m);
	Menu_DrawPopup(320, 240, &m_popup);
}

/* Unsused, left for backward compability */
void
M_DrawPic(int x, int y, char *pic)
{
	float scale = SCR_GetMenuScale();

	Draw_PicScaled((x + ((viddef.width - 320) >> 1)) * scale,
			   (y + ((viddef.height - 240) >> 1)) * scale, pic, scale);
}

/*
 * Draws an animating cursor with the point at
 * x,y. The pic will extend to the left of x,
 * and both above and below y.
 */
static void
M_DrawCursor(int x, int y, int f)
{
	char cursorname[80];
	static qboolean cached;
	float scale = SCR_GetMenuScale();

	if (!cached)
	{
		int i;

		for (i = 0; i < NUM_CURSOR_FRAMES; i++)
		{
			Com_sprintf(cursorname, sizeof(cursorname), "m_cursor%d", i);

			Draw_FindPic(cursorname);
		}

		cached = true;
	}

	Com_sprintf(cursorname, sizeof(cursorname), "m_cursor%d", f);
	Draw_PicScaled(x * scale, y * scale, cursorname, scale);
}

static void
M_DrawTextBox(int x, int y, int width, int lines)
{
	int cx, cy;
	int n;
	float scale = SCR_GetMenuScale();

	/* draw left side */
	cx = x;
	cy = y;
	Menu_DrawCharacter(cx * scale, cy * scale, 1);

	for (n = 0; n < lines; n++)
	{
		cy += 8;
		Menu_DrawCharacter(cx * scale, cy * scale, 4);
	}

	Menu_DrawCharacter(cx * scale, cy * scale + 8 * scale, 7);

	/* draw middle */
	cx += 8;

	while (width > 0)
	{
		cy = y;
		Menu_DrawCharacter(cx * scale, cy * scale, 2);

		for (n = 0; n < lines; n++)
		{
			cy += 8;
			Menu_DrawCharacter(cx * scale, cy * scale, 5);
		}

		Menu_DrawCharacter(cx * scale, cy *scale + 8 * scale, 8);
		width -= 1;
		cx += 8;
	}

	/* draw right side */
	cy = y;
	Menu_DrawCharacter(cx * scale, cy * scale, 3);

	for (n = 0; n < lines; n++)
	{
		cy += 8;
		Menu_DrawCharacter(cx * scale, cy * scale, 6);
	}

	Menu_DrawCharacter(cx * scale, cy * scale + 8 * scale, 9);
}

/*
 * MAIN MENU
 */

static menuframework_s s_main;
static menubitmap_s s_plaque;
static menubitmap_s s_logo;
static menubitmap_s s_game;
static menubitmap_s s_multiplayer;
static menubitmap_s s_options;
static menubitmap_s s_video;
static menubitmap_s s_quit;

static void
GameFunc(void *unused)
{
	M_Menu_Game_f();
}

static void
MultiplayerFunc(void *unused)
{
	M_Menu_Multiplayer_f();
}

static void
OptionsFunc(void *unused)
{
	M_Menu_Options_f();
}

static void
VideoFunc(void *unused)
{
	M_Menu_Video_f();
}

static void
QuitFunc(void *unused)
{
	M_Menu_Quit_f();
}

static void
MainMenu_Layout(menuframework_s *m)
{
	menubitmap_s *const items[] = {&s_game, &s_multiplayer, &s_options, &s_video, &s_quit};
	const int nitems = sizeof(items) / sizeof(items[0]);
	const float scale = SCR_GetMenuScale();
	int widest = -1;
	int x, y, w, h, i;

	for (i = 0; i < nitems; i++)
	{
		if (items[i]->width > widest)
		{
			widest = items[i]->width;
		}
	}

	x = (viddef.width / scale - widest + 70) / 2;
	y = (viddef.height / (2 * scale) - 110);

	Draw_GetPicSize(&w, &h, "m_main_plaque");
	s_plaque.generic.x = (x - (m_cursor_width + 5) - w);
	s_plaque.generic.y = y;
	s_logo.generic.x = (x - (m_cursor_width + 5) - w);
	s_logo.generic.y = y + h + 5;
	y += 10;

	for (i = 0; i < nitems; i++)
	{
		items[i]->generic.x = x;
		items[i]->generic.y = y;
		y += items[i]->height + 8;
	}

	Menu_Center(m);
}

static void
InitMainMenu(void)
{
	int w = 0;
	int h = 0;

	int tmp = s_main.cursor;
	memset(&s_main, 0, sizeof( menuframework_s ));
	s_main.cursor = tmp;
	s_main.layout = MainMenu_Layout;

	s_plaque.generic.type = MTYPE_BITMAP;
	s_plaque.generic.flags = QMF_LEFT_JUSTIFY | QMF_INACTIVE;
	s_plaque.generic.name = "m_main_plaque";
	s_plaque.generic.callback = NULL;
	s_plaque.focuspic = 0;

	s_logo.generic.type = MTYPE_BITMAP;
	s_logo.generic.flags = QMF_LEFT_JUSTIFY | QMF_INACTIVE;
	s_logo.generic.name = "m_main_logo";
	s_logo.generic.callback = NULL;
	s_logo.focuspic = 0;

	s_game.generic.type = MTYPE_BITMAP;
	s_game.generic.flags = QMF_LEFT_JUSTIFY | QMF_HIGHLIGHT_IF_FOCUS;
	s_game.generic.name = "m_main_game";
	s_game.generic.callback = GameFunc;
	s_game.focuspic = "m_main_game_sel";

	Draw_GetPicSize(&w, &h, ( char * )s_game.generic.name);
	s_game.width = w;
	s_game.height = h;

	s_multiplayer.generic.type = MTYPE_BITMAP;
	s_multiplayer.generic.flags = QMF_LEFT_JUSTIFY | QMF_HIGHLIGHT_IF_FOCUS;
	s_multiplayer.generic.name = "m_main_multiplayer";
	s_multiplayer.generic.callback = MultiplayerFunc;
	s_multiplayer.focuspic = "m_main_multiplayer_sel";

	Draw_GetPicSize(&w, &h, ( char * )s_multiplayer.generic.name);
	s_multiplayer.width = w;
	s_multiplayer.height = h;

	s_options.generic.type = MTYPE_BITMAP;
	s_options.generic.flags = QMF_LEFT_JUSTIFY | QMF_HIGHLIGHT_IF_FOCUS;
	s_options.generic.name = "m_main_options";
	s_options.generic.callback = OptionsFunc;
	s_options.focuspic = "m_main_options_sel";

	Draw_GetPicSize(&w, &h, ( char * )s_options.generic.name);
	s_options.width = w;
	s_options.height = h;

	s_video.generic.type = MTYPE_BITMAP;
	s_video.generic.flags = QMF_LEFT_JUSTIFY | QMF_HIGHLIGHT_IF_FOCUS;
	s_video.generic.name = "m_main_video";
	s_video.generic.callback = VideoFunc;
	s_video.focuspic = "m_main_video_sel";

	Draw_GetPicSize(&w, &h, ( char * )s_video.generic.name);
	s_video.width = w;
	s_video.height = h;

	s_quit.generic.type = MTYPE_BITMAP;
	s_quit.generic.flags = QMF_LEFT_JUSTIFY | QMF_HIGHLIGHT_IF_FOCUS;
	s_quit.generic.name = "m_main_quit";
	s_quit.generic.callback = QuitFunc;
	s_quit.focuspic = "m_main_quit_sel";

	Draw_GetPicSize(&w, &h, ( char * )s_quit.generic.name);
	s_quit.width = w;
	s_quit.height = h;

	Menu_AddItem(&s_main, (void *)&s_plaque);
	Menu_AddItem(&s_main, (void *)&s_logo);
	Menu_AddItem(&s_main, (void *)&s_game);
	Menu_AddItem(&s_main, (void *)&s_multiplayer);
	Menu_AddItem(&s_main, (void *)&s_options);
	Menu_AddItem(&s_main, (void *)&s_video);
	if (VidRules_Has(PLATITEM_QUIT))
	{
		Menu_AddItem(&s_main, (void *)&s_quit);
	}

	Menu_Layout(&s_main);
}


static void
M_Main_Draw(menuframework_s *m)
{
	const menucommon_s *item;

	Menu_Draw(m);

	item = Menu_ItemAtCursor(m);

	if (item)
	{
		M_DrawCursor(item->x - m_cursor_width, item->y,
			(cls.realtime / 100) % NUM_CURSOR_FRAMES);
	}

	Menu_DrawPopup(320, 240, &m_popup);
}

void
M_Menu_Main_f(void)
{
	/* the menu key, or a tap, during "optimize speed" (TASK374) stops it; its page opens again on the next frame */
	if (Optimize_StopSpeed())
	{
		return;
	}

	InitMainMenu();
	s_main.draw = M_Main_Draw;
	s_main.key  = Default_MenuKey;

	Menu_AdjustCursor(&s_main, 1);

	M_PushMenu(&s_main);
}

/*
 * MULTIPLAYER MENU
 */

static menuframework_s s_multiplayer_menu;
static menuaction_s s_join_network_server_action;
static menuaction_s s_start_network_server_action;
static menuaction_s s_player_setup_action;
static menuaction_s s_customize_options_action;

static void
PlayerSetupFunc(void *unused)
{
	M_Menu_PlayerConfig_f();
}

static void
MultplayerCustomizeControlsFunc(void *unused)
{
	M_Menu_Multiplayer_Keys_f();
}

static void
JoinNetworkServerFunc(void *unused)
{
	M_Menu_JoinServer_f();
}

static void
StartNetworkServerFunc(void *unused)
{
	M_Menu_StartServer_f();
}

static void
Multiplayer_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = (int)(viddef.width * 0.50f) - 64 * scale;
	Menu_Center(m);
}

static void
Multiplayer_MenuInit(void)
{
	s_multiplayer_menu.nitems = 0;
	s_multiplayer_menu.layout = Multiplayer_Layout;
	s_multiplayer_menu.banner = "m_banner_multiplayer";

	s_join_network_server_action.generic.type = MTYPE_ACTION;
	s_join_network_server_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_join_network_server_action.generic.x = 0;
	s_join_network_server_action.generic.y = 0;
	s_join_network_server_action.generic.name = " join network server...";
	s_join_network_server_action.generic.callback = JoinNetworkServerFunc;

	s_start_network_server_action.generic.type = MTYPE_ACTION;
	s_start_network_server_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_start_network_server_action.generic.x = 0;
	s_start_network_server_action.generic.y = 10;
	s_start_network_server_action.generic.name = " start network server...";
	s_start_network_server_action.generic.callback = StartNetworkServerFunc;

	s_player_setup_action.generic.type = MTYPE_ACTION;
	s_player_setup_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_player_setup_action.generic.x = 0;
	s_player_setup_action.generic.y = 20;
	s_player_setup_action.generic.name = " player setup...";
	s_player_setup_action.generic.callback = PlayerSetupFunc;

	s_customize_options_action.generic.type = MTYPE_ACTION;
	s_customize_options_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_customize_options_action.generic.x = 0;
	s_customize_options_action.generic.y = 30;
	s_customize_options_action.generic.name = " chat and wave keys...";
	s_customize_options_action.generic.callback = MultplayerCustomizeControlsFunc;

	Menu_AddItem(&s_multiplayer_menu, (void *)&s_join_network_server_action);
	Menu_AddItem(&s_multiplayer_menu, (void *)&s_start_network_server_action);
	Menu_AddItem(&s_multiplayer_menu, (void *)&s_player_setup_action);
	Menu_AddItem(&s_multiplayer_menu, (void *)&s_customize_options_action);

	Menu_SetStatusBar(&s_multiplayer_menu, NULL);

	Menu_Layout(&s_multiplayer_menu);
}

static void
M_Menu_Multiplayer_f(void)
{
	Multiplayer_MenuInit();
	s_multiplayer_menu.draw = Default_MenuDraw;
	s_multiplayer_menu.key  = Default_MenuKey;

	M_PushMenu(&s_multiplayer_menu);
}

/*
 * KEYS MENU
 */

char *bindnames[][2] =
{
	{"+attack", "attack"},
	{"weapnext", "next weapon"},
	{"weapprev", "previous weapon"},
	{"+forward", "walk forward"},
	{"+back", "backpedal"},
	{"+left", "turn left"},
	{"+right", "turn right"},
	{"+speed", "run"},
	{"+moveleft", "step left"},
	{"+moveright", "step right"},
	{"+strafe", "sidestep"},
	{"+lookup", "look up"},
	{"+lookdown", "look down"},
	{"centerview", "center view"},
	{"+mlook", "mouse look"},
	{"+klook", "keyboard look"},
	{"+moveup", "up / jump"},
	{"+movedown", "down / crouch"},
	{"inven", "inventory"},
	{"invuse", "use item"},
	{"invdrop", "drop item"},
	{"invprev", "prev item"},
	{"invnext", "next item"},
	{"cmd help", "help computer"}
};

int keys_cursor;
static int menukeyitem_bind;

static menuframework_s s_keys_menu;
static menuframework_s s_multiplayer_keys_menu;
static menuframework_s s_controller_buttons_menu;
static menuframework_s s_joy_menu;
static menuaction_s s_keys_actions[ARRLEN(bindnames)];

static const char keys_statusbar[] = "ENTER to change, BACKSPACE to clear";
static void GamepadMenu_StatusPrompt(menuframework_s *m);

static void
M_UnbindCommand(char *command, int scope)
{
	int j;
	int begin = 0, end = K_LAST;
	switch (scope)
	{
		case KEYS_KEYBOARD_MOUSE:
			end = K_JOY_FIRST_BTN;
			break;
		case KEYS_CONTROLLER:
			begin = K_JOY_FIRST_BTN;
			end = K_JOY_FIRST_BTN_ALT;
			break;
		case KEYS_CONTROLLER_ALT:
			begin = K_JOY_FIRST_BTN_ALT;
	}

	for (j = begin; j < end; j++)
	{
		const char *b;
		b = keybindings[j];

		if (!b)
		{
			continue;
		}

		if (!strcmp(b, command))
		{
			Key_ClearForPlayer(j);
		}
	}
}

static void
M_FindKeysForCommand(char *command, int *twokeys, int scope)
{
	int count;
	int j;
	int begin = 0, end = K_LAST;
	switch (scope)
	{
		case KEYS_KEYBOARD_MOUSE:
			end = K_JOY_FIRST_BTN;
			break;
		case KEYS_CONTROLLER:
			begin = K_JOY_FIRST_BTN;
			end = K_JOY_FIRST_BTN_ALT;
			break;
		case KEYS_CONTROLLER_ALT:
			begin = K_JOY_FIRST_BTN_ALT;
	}

	twokeys[0] = twokeys[1] = -1;
	count = 0;

	for (j = begin; j < end; j++)
	{
		const char *b;
		b = keybindings[j];

		if (!b)
		{
			continue;
		}

		if (!strcmp(b, command))
		{
			twokeys[count] = j;
			count++;

			if (count == 2)
			{
				break;
			}
		}
	}
}

/* the next key or button is the answer: until it comes the action keeps the keys it has (FIX526) */
static void
M_WaitForKey(menuframework_s *m, const char *statusbar)
{
	M_SetArmed(&menukeyitem_bind, true);
	Menu_SetStatusBar(m, statusbar);
}

/*
 * The wait is over, with an answer or without one, and the line under the
 * page says so. The three pages share the flag, so each gets its line back.
 * It is their close hook too, and M_PushMenu calls it: a wait ends with its
 * page, and when another page covers that one (FIX524).
 */
static void
M_EndWait(menuframework_s *m)
{
	(void)m;

	if (!menukeyitem_bind)
	{
		return;
	}

	M_SetArmed(&menukeyitem_bind, false);
	Menu_SetStatusBar(&s_keys_menu, keys_statusbar);
	Menu_SetStatusBar(&s_multiplayer_keys_menu, keys_statusbar);
	GamepadMenu_StatusPrompt(&s_controller_buttons_menu);
}

/*
 * The answer: the key is bound to command, in the place of the keys that
 * command has in scope if it has two. They stay where there is no new one:
 * "bind" refuses '^' and '~', and says so, and a line that finds no room in
 * the command buffer does not run. The last byte of the buffer may be used
 * here (Cbuf_InsertText), which Cbuf_Fits leaves free.
 */
static void
M_BindKey(int key, char *command, int scope)
{
	char cmd[1024];
	int keys[2];

	Com_sprintf(cmd, sizeof(cmd), "bind \"%s\" \"%s\"\n", Key_KeynumToString(key), command);

	if ((key != '^') && (key != '~') && Cbuf_Fits(strlen(cmd) - 1))
	{
		M_FindKeysForCommand(command, keys, scope);

		if (keys[1] != -1)
		{
			M_UnbindCommand(command, scope);
		}
	}

	Cbuf_InsertText(cmd);
}

/* True while a page waits for a key: each one is the answer then, those too that do something else over a menu (Key_Event) */
qboolean
M_KeyWanted(void)
{
	return menukeyitem_bind && cls.key_dest == key_menu;
}

/* The end of a wait on a page for the keyboard, and a word where the key was one that "bind" refuses. */
static void
M_EndWaitFor(menuframework_s *m, int key)
{
	M_EndWait(m);

	if (key == '^' || key == '~' || key == '`' || key == K_CONSOLE)
	{
		Menu_SetStatusBar(m, "that key cannot be bound, ENTER to retry");
	}
}

static void
KeyCursorDrawFunc(menuframework_s *menu)
{
	const menucommon_s *item = (const menucommon_s *)Menu_ItemAtCursor(menu);
	float scale;
	int c;

	if (!item)
	{
		return;
	}

	if (menukeyitem_bind)
	{
		c = '=';
	}
	else
	{
		c = 12 + ((int)(Sys_Milliseconds() / 250) & 1);
	}

	scale = SCR_GetMenuScale();

	Draw_CharScaled(menu->x, (menu->y + item->y) * scale, c, scale);
}

static void
DrawKeyBindingFunc(void *self)
{
	int keys[2];
	menuaction_s *a = (menuaction_s *)self;
	float scale = SCR_GetMenuScale();

	M_FindKeysForCommand(bindnames[a->generic.localdata[0]][0], keys, KEYS_KEYBOARD_MOUSE);

	if (keys[0] == -1)
	{
		Menu_DrawString(a->generic.x + a->generic.parent->x + RCOLUMN_OFFSET * scale,
						a->generic.y + a->generic.parent->y, "???");
	}
	else
	{
		int x;
		const char *name;

		name = Key_KeynumToString(keys[0]);

		Menu_DrawString(a->generic.x + a->generic.parent->x + RCOLUMN_OFFSET * scale,
						a->generic.y + a->generic.parent->y, name);

		x = strlen(name) * 8;

		if (keys[1] != -1)
		{
			Menu_DrawString(a->generic.x + a->generic.parent->x + 24 * scale + (x * scale),
							a->generic.y + a->generic.parent->y, "or");
			Menu_DrawString(a->generic.x + a->generic.parent->x + 48 * scale + (x * scale),
							a->generic.y + a->generic.parent->y,
							Key_KeynumToString(keys[1]));
		}
	}
}

static void
Keys_MenuInit(void)
{
	int i;

	s_keys_menu.layout = Menu_LayoutColumns;
	s_keys_menu.title = "Key bindings";
	s_keys_menu.nitems = 0;
	s_keys_menu.cursordraw = KeyCursorDrawFunc;

	for (i = 0; i < ARRLEN(bindnames); i++)
	{
		s_keys_actions[i].generic.type = MTYPE_ACTION;
		s_keys_actions[i].generic.flags = QMF_GRAYED;
		s_keys_actions[i].generic.x = 0;
		s_keys_actions[i].generic.y = (i * 9);
		s_keys_actions[i].generic.ownerdraw = DrawKeyBindingFunc;
		s_keys_actions[i].generic.localdata[0] = i;
		s_keys_actions[i].generic.name = bindnames[s_keys_actions[i].generic.localdata[0]][1];

		Menu_AddItem(&s_keys_menu, (void *)&s_keys_actions[i]);
	}

	Menu_SetStatusBar(&s_keys_menu, keys_statusbar);
	Menu_Layout(&s_keys_menu);
}

static const char *
Keys_MenuKey(menuframework_s *m, int key)
{
	menuaction_s *item = (menuaction_s *)Menu_ItemAtCursor(m);

	if (menukeyitem_bind)
	{
		// Any key/button except from the game controller and escape keys
		if ((key != K_ESCAPE) && (key != '`') && (key != K_CONSOLE) && (key < K_JOY_FIRST_BTN))
		{
			M_BindKey(key, bindnames[item->generic.localdata[0]][0], KEYS_KEYBOARD_MOUSE);
		}

		M_EndWaitFor(m, key);
		return menu_out_sound;
	}

	key = Key_GetMenuKey(key);
	switch (key)
	{
	case K_ENTER:
		M_WaitForKey(m, "press a key or button for this action");
		return menu_in_sound;
	case K_DEL:
	case K_BACKSPACE: /* delete bindings */
		M_UnbindCommand(bindnames[item->generic.localdata[0]][0], KEYS_KEYBOARD_MOUSE);
		return menu_out_sound;
	default:
		return Default_MenuKey(m, key);
	}
}

static void
M_Menu_Keys_f(void)
{
	Keys_MenuInit();
	s_keys_menu.draw = Default_MenuDraw;
	s_keys_menu.key  = Keys_MenuKey;
	s_keys_menu.close = M_EndWait;

	M_PushMenu(&s_keys_menu);
}

/*
 * MULTIPLAYER KEYS MENU
 */

char *multiplayer_key_bindnames[][2] =
{
	{"score", "score"},
	{"messagemode", "chat"},
	{"messagemode2", "team chat"},
	{"wave 1", "wave 1"},
	{"wave 2", "wave 2"},
	{"wave 3", "wave 3"},
	{"wave 4", "wave 4"},
};

static menuaction_s s_multiplayer_keys_actions[ARRLEN(multiplayer_key_bindnames)];

static void
MultiplayerDrawKeyBindingFunc(void *self)
{
	int keys[2];
	menuaction_s *a = (menuaction_s *)self;
	float scale = SCR_GetMenuScale();

	M_FindKeysForCommand(multiplayer_key_bindnames[a->generic.localdata[0]][0], keys, KEYS_ALL);

	if (keys[0] == -1)
	{
		Menu_DrawString(a->generic.x + a->generic.parent->x + RCOLUMN_OFFSET * scale,
						a->generic.y + a->generic.parent->y, "???");
	}
	else
	{
		int x;
		const char *name;

		name = Key_KeynumToString(keys[0]);

		Menu_DrawString(a->generic.x + a->generic.parent->x + RCOLUMN_OFFSET * scale,
						a->generic.y + a->generic.parent->y, name);

		x = strlen(name) * 8;

		if (keys[1] != -1)
		{
			Menu_DrawString(a->generic.x + a->generic.parent->x + 24 * scale + (x * scale),
							a->generic.y + a->generic.parent->y, "or");
			Menu_DrawString(a->generic.x + a->generic.parent->x + 48 * scale + (x * scale),
							a->generic.y + a->generic.parent->y,
							Key_KeynumToString(keys[1]));
		}
	}
}

static void
MultiplayerKeys_MenuInit(void)
{
	int i;

	s_multiplayer_keys_menu.layout = Menu_LayoutColumns;
	s_multiplayer_keys_menu.title = "Chat and wave keys";
	s_multiplayer_keys_menu.nitems = 0;
	s_multiplayer_keys_menu.cursordraw = KeyCursorDrawFunc;

	for (i = 0; i < ARRLEN(multiplayer_key_bindnames); i++)
	{
		s_multiplayer_keys_actions[i].generic.type = MTYPE_ACTION;
		s_multiplayer_keys_actions[i].generic.flags = QMF_GRAYED;
		s_multiplayer_keys_actions[i].generic.x = 0;
		s_multiplayer_keys_actions[i].generic.y = (i * 9);
		s_multiplayer_keys_actions[i].generic.ownerdraw = MultiplayerDrawKeyBindingFunc;
		s_multiplayer_keys_actions[i].generic.localdata[0] = i;
		s_multiplayer_keys_actions[i].generic.name = multiplayer_key_bindnames[s_multiplayer_keys_actions[i].generic.localdata[0]][1];

		Menu_AddItem(&s_multiplayer_keys_menu, (void *)&s_multiplayer_keys_actions[i]);
	}

	Menu_SetStatusBar(&s_multiplayer_keys_menu, keys_statusbar);
	Menu_Layout(&s_multiplayer_keys_menu);
}

static const char *
MultiplayerKeys_MenuKey(menuframework_s *m, int key)
{
	menuaction_s *item = (menuaction_s *)Menu_ItemAtCursor(m);

	if (menukeyitem_bind)
	{
		// Any key/button but the escape ones
		if ((key != K_ESCAPE) && (key != '`') && (key != K_CONSOLE))
		{
			M_BindKey(key, multiplayer_key_bindnames[item->generic.localdata[0]][0], KEYS_ALL);
		}

		M_EndWaitFor(m, key);
		return menu_out_sound;
	}

	key = Key_GetMenuKey(key);
	switch (key)
	{
	case K_ENTER:
		M_WaitForKey(m, "press a key or button for this action");
		return menu_in_sound;
	case K_DEL:
	case K_BACKSPACE: /* delete bindings */
		M_UnbindCommand(multiplayer_key_bindnames[item->generic.localdata[0]][0], KEYS_ALL);
		return menu_out_sound;
	default:
		return Default_MenuKey(m, key);
	}
}

static void
M_Menu_Multiplayer_Keys_f(void)
{
	MultiplayerKeys_MenuInit();
	s_multiplayer_keys_menu.draw = Default_MenuDraw;
	s_multiplayer_keys_menu.key  = MultiplayerKeys_MenuKey;
	s_multiplayer_keys_menu.close = M_EndWait;

	M_PushMenu(&s_multiplayer_keys_menu);
}

/* a row or a part of it greyed with its reason, never hidden, or its help line */
static void
M_Grey(void *item, unsigned flags, qboolean grey, const char *why, const char *help)
{
	menucommon_s *c = (menucommon_s *)item;

	c->flags = grey ? (c->flags | flags) : (c->flags & ~flags);
	c->statusbar = grey ? why : help;
}

/*
 * The pages behind "gamepad..." (TASK386). Each asks at every drawing what is
 * connected, as Options does: with no gamepad all their rows are grey, and
 * without a motor or a gyro those that need it; no row goes, so the cursor
 * stays on its own, and another gamepad gives the rows back while the page is
 * open. On iPhone and iPad the touch sticks are one, with neither of the two.
 */
typedef struct
{
	void *item;
	const char *help;
} padrow_t;

/* what IN_Devices says of the gamepad, 0 for none */
static int
PadDevices(void)
{
	const int devices = IN_Devices();

	return (devices & (INDEV_GAMEPAD | INDEV_TOUCHSTICKS)) ? devices : 0;
}

/* the same, with the rows of a page greyed or given back by it */
static int
PadRows_Update(const padrow_t *rows, int num)
{
	const int devices = PadDevices();
	int i;

	for (i = 0; i < num; i++)
	{
		M_Grey(rows[i].item, QMF_GRAYED, !devices, "connect a gamepad", rows[i].help);
	}

	return devices;
}

/* why there is no gyro to aim with, NULL where there is one: the game takes none without an acceleration sensor beside it */
static const char *
PadNoGyro(int devices)
{
	if (devices & INDEV_GYRO)
	{
		return NULL;
	}

	if (!(devices & INDEV_GAMEPAD))
	{
		return (devices & INDEV_TOUCHSTICKS) ? "connect a gamepad with a gyro" : "connect a gamepad";
	}

	return (devices & INDEV_GYRO_ALONE) ? "this gamepad has no acceleration sensor" : "this gamepad has no gyro";
}

static void
PadSlider(menuslider_s *s, int y, const char *name, char *cvar, float minvalue, float maxvalue, float step, char *format)
{
	s->generic.type = MTYPE_SLIDER;
	s->generic.x = 0;
	s->generic.y = y;
	s->generic.name = name;
	s->cvar = cvar;
	s->minvalue = minvalue;
	s->maxvalue = maxvalue;
	s->slidestep = step;	/* 0: a tenth */
	s->printformat = format;	/* NULL: with one decimal */
}

static void
PadList(menulist_s *l, int y, const char *name, void (*callback)(void *), const char **names, int value)
{
	l->generic.type = MTYPE_SPINCONTROL;
	l->generic.x = 0;
	l->generic.y = y;
	l->generic.name = name;
	l->generic.callback = callback;
	l->itemnames = names;
	l->curvalue = value;
}

static void
PadAction(menuaction_s *a, int y, const char *name, void (*callback)(void *))
{
	a->generic.type = MTYPE_ACTION;
	a->generic.x = 0;
	a->generic.y = y;
	a->generic.name = name;
	a->generic.callback = callback;
}

/*
 * GAME CONTROLLER ( GAMEPAD / JOYSTICK ) BUTTONS MENU: the first row says
 * which of the two sets the others are, the buttons alone or those with the
 * button of "hold for alt set" held
 */

static void
GamepadMenu_StatusPrompt(menuframework_s *m)
{
	static char m_gamepadbind_statusbar[64];
	int btn_confirm, btn_cancel;

	if (japanese_confirm)
	{
		btn_confirm = K_BTN_EAST;
		btn_cancel = K_BTN_SOUTH;
	}
	else
	{
		btn_confirm = K_BTN_SOUTH;
		btn_cancel = K_BTN_EAST;
	}

	snprintf(m_gamepadbind_statusbar, 64, "%s assigns, %s clears, %s exits",
		Key_KeynumToString_Joy(btn_confirm), Key_KeynumToString_Joy(K_BTN_NORTH),
		Key_KeynumToString_Joy(btn_cancel));

	Menu_SetStatusBar(m, m_gamepadbind_statusbar);
}

char *controller_bindnames[][2] =
{
	{"+attack", "attack"},
	{"+moveup", "up / jump"},
	{"+movedown", "down / crouch"},
	{"weapnext", "next weapon"},
	{"weapprev", "previous weapon"},
	{"cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle"
	 " weapon_machinegun weapon_blaster", "long range weapon"},
	{"cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist",
	 "close range weapon"},
	{"cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher"
	 " weapon_grenadelauncher ammo_grenades", "explosive weapon"},
	{"cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster"
	 " ammo_tesla ammo_trap", "special weapon"},
	{"prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun"
	 " weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster",
	 "best safe weapon"},
	{"prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher"
	 " weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun"
	 " weapon_proxlauncher ammo_grenades weapon_supershotgun", "best unsafe weapon"},
	{"centerview", "center view"},
	{"inven", "inventory"},
	{"invuse", "use item"},
	{"invdrop", "drop item"},
	{"invprev", "prev item"},
	{"invnext", "next item"},
	{"cmd help", "help computer"},
	{"+gyroaction", "gyro off / on"},
	{"+joyaltselector", "hold for alt set"}
};

char *controller_alt_bindnames[][2] =
{
	{"weapnext", "next weapon"},
	{"weapprev", "previous weapon"},
	{"cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle"
	 " weapon_machinegun weapon_blaster", "long range weapon"},
	{"cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist",
	 "close range weapon"},
	{"cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher"
	 " weapon_grenadelauncher ammo_grenades", "explosive weapon"},
	{"cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster"
	 " ammo_tesla ammo_trap", "special weapon"},
	{"prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun"
	 " weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster",
	 "best safe weapon"},
	{"prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher"
	 " weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun"
	 " weapon_proxlauncher ammo_grenades weapon_supershotgun", "best unsafe weapon"},
	{"centerview", "center view"},
	{"inven", "inventory"},
	{"invuse", "use item"},
	{"invdrop", "drop item"},
	{"invprev", "prev item"},
	{"invnext", "next item"},
	{"use invulnerability", "invulnerability"},
	{"use rebreather", "rebreather"},
	{"use environment suit", "environment suit"},
	{"use power shield", "power shield"},
	{"use quad damage", "quad damage"},
	{"cmd help", "help computer"}
};

typedef struct
{
	char *(*binds)[2];	/* the command, and its name */
	int num;
	int scope;
} buttonset_t;

static const buttonset_t button_sets[] =
{
	{controller_bindnames, ARRLEN(controller_bindnames), KEYS_CONTROLLER},
	{controller_alt_bindnames, ARRLEN(controller_alt_bindnames), KEYS_CONTROLLER_ALT}
};

static menulist_s s_controller_set_box;	/* its value is the place in button_sets */
static menuaction_s s_controller_buttons_actions[Q_max(ARRLEN(controller_bindnames), ARRLEN(controller_alt_bindnames))];

static void
DrawControllerButtonBindingFunc(void *self)
{
	int keys[2];
	const menuaction_s *a = (const menuaction_s *)self;
	const buttonset_t *set = &button_sets[s_controller_set_box.curvalue];
	void (*draw)(int, int, const char *) = !PadDevices() ? Menu_DrawStringDark : Menu_DrawString;
	const int y = a->generic.y + a->generic.parent->y;
	const float scale = SCR_GetMenuScale();
	const float x = a->generic.x + a->generic.parent->x + RCOLUMN_OFFSET * scale;
	const char *name;

	M_FindKeysForCommand(set->binds[a->generic.localdata[0]][0], keys, set->scope);

	if (keys[0] == -1)
	{
		draw(x, y, "???");
		return;
	}

	name = Key_KeynumToString_Joy(keys[0]);
	draw(x, y, name);

	if (keys[1] != -1)
	{
		const float end = x + strlen(name) * 8 * scale;

		draw(end + 8 * scale, y, "or");
		draw(end + 32 * scale, y, Key_KeynumToString_Joy(keys[1]));
	}
}

static void ControllerSetFunc(void *unused);

/* the first row, and the actions of the set that it names */
static void
ControllerButtons_Rows(void)
{
	static const char *set_names[] = { "main set", "alt set", NULL };
	const buttonset_t *set = &button_sets[s_controller_set_box.curvalue];
	int i;

	s_controller_buttons_menu.nitems = 0;
	PadList(&s_controller_set_box, 0, "showing", ControllerSetFunc, set_names, s_controller_set_box.curvalue);
	Menu_AddItem(&s_controller_buttons_menu, (void *)&s_controller_set_box);

	for (i = 0; i < set->num; i++)
	{
		menucommon_s *c = &s_controller_buttons_actions[i].generic;

		c->type = MTYPE_ACTION;
		c->flags = QMF_GRAYED;	/* a dark name, as any with a value beside it */
		c->x = 0;
		c->y = 14 + i * 9;
		c->ownerdraw = DrawControllerButtonBindingFunc;
		c->localdata[0] = i;
		c->name = set->binds[i][1];

		Menu_AddItem(&s_controller_buttons_menu, (void *)&s_controller_buttons_actions[i]);
	}
}

/* the other set is in the same rows: a finger that was down before is on another action now */
static void
ControllerSetFunc(void *unused)
{
	ControllerButtons_Rows();
	m_pagenumber++;
}

/* the line is made again for each frame: the touch pad and a controller may
   have changed places since the page was opened (FIX513), or there is no
   gamepad any more, whose button a wait would be for (TASK386) */
static void
ControllerButtons_MenuDraw(menuframework_s *m)
{
	const qboolean grey = !PadDevices();

	M_Grey(&s_controller_set_box, QMF_GRAYED, grey, "connect a gamepad", "alt set: with the button for it held");

	if (grey)
	{
		M_EndWait(m);
		Menu_SetStatusBar(m, "connect a gamepad");
	}
	else if (!menukeyitem_bind)
	{
		GamepadMenu_StatusPrompt(m);
	}

	Default_MenuDraw(m);
}

static const char *
ControllerButtons_MenuKey(menuframework_s *m, int key)
{
	const menucommon_s *item = (const menucommon_s *)Menu_ItemAtCursor(m);
	const buttonset_t *set = &button_sets[s_controller_set_box.curvalue];

	if (menukeyitem_bind)
	{
		// Only controller buttons allowed; in the alt set, different from the alt buttons modifier
		if (key >= K_JOY_FIRST_BTN && (set->scope != KEYS_CONTROLLER_ALT ||
			keybindings[key] == NULL || strcmp(keybindings[key], "+joyaltselector") != 0))
		{
			// else Key_Event has done it. The modifier does not tell: also while it is held, a button
			// that has a binding, and whose alternate has none, comes as itself
			if (set->scope == KEYS_CONTROLLER_ALT && key < K_JOY_FIRST_BTN_ALT)
			{
				key = key + (K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN);   // change input to its ALT mode
			}

			M_BindKey(key, set->binds[item->localdata[0]][0], set->scope);
		}

		M_EndWait(m);
		return menu_out_sound;
	}

	if (item == &s_controller_set_box.generic || !PadDevices())
	{
		return Default_MenuKey(m, key);
	}

	key = Key_GetMenuKey(key);
	switch (key)
	{
		case K_ENTER:
			M_WaitForKey(m, "press a button for this action");
			return menu_in_sound;
		case K_DEL:
		case K_BACKSPACE:
			M_UnbindCommand(set->binds[item->localdata[0]][0], set->scope);
			return menu_out_sound;
		default:
			return Default_MenuKey(m, key);
	}
}

static void
ControllerButtons_Open(int set)
{
	menuframework_s *m = &s_controller_buttons_menu;

	/* open with the other set, the page is opened anew with this one; with this one its command closes it (M_PushMenu) */
	if (M_GetActiveMenu() == m && s_controller_set_box.curvalue != set)
	{
		M_PopMenu(true);
	}

	s_controller_set_box.curvalue = set;
	m->layout = Menu_LayoutColumns;
	m->title = "Buttons";
	m->cursordraw = KeyCursorDrawFunc;
	m->draw = ControllerButtons_MenuDraw;
	m->key = ControllerButtons_MenuKey;
	m->close = M_EndWait;
	ControllerButtons_Rows();
	GamepadMenu_StatusPrompt(m);
	Menu_Layout(m);

	M_PushMenu(m);
}

static void
M_Menu_ControllerButtons_f(void)
{
	ControllerButtons_Open(0);
}

static void
M_Menu_ControllerAltButtons_f(void)
{
	ControllerButtons_Open(1);
}

/*
 * STICK TUNING MENU
 */

static menuframework_s s_sticks_config_menu;

static menuslider_s s_joy_yawspeed_slider;
static menuslider_s s_joy_pitchspeed_slider;
static menuslider_s s_joy_extra_yawspeed_slider;
static menuslider_s s_joy_extra_pitchspeed_slider;
static menuslider_s s_joy_ramp_time_slider;
static menuseparator_s s_stk_title_text[3];
static menuslider_s s_stk_expo_slider[2];
static menuslider_s s_stk_deadzone_slider[4];
static menuslider_s s_stk_threshold_slider;

static void
Stick_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	s_stk_title_text[0].generic.x = 48 * scale;
	s_stk_title_text[1].generic.x = 48 * scale;
	s_stk_title_text[2].generic.x = 48 * scale;
	Menu_LayoutColumns(m);
}

static void
Stick_MenuDraw(menuframework_s *m)
{
	static const padrow_t rows[] =
	{
		{&s_joy_yawspeed_slider, "left and right, stick at its end"},
		{&s_joy_pitchspeed_slider, "up and down, stick at its end"},
		{&s_joy_extra_yawspeed_slider, "added while the stick is at its end"},
		{&s_joy_extra_pitchspeed_slider, "added while the stick is at its end"},
		{&s_joy_ramp_time_slider, "seconds until the extra speed is full"},
		{&s_stk_expo_slider[0], "higher: finer near the middle"},
		{&s_stk_deadzone_slider[0], "holds a push straight"},
		{&s_stk_deadzone_slider[1], "what counts as no push"},
		{&s_stk_expo_slider[1], "higher: finer near the middle"},
		{&s_stk_deadzone_slider[2], "holds a push straight"},
		{&s_stk_deadzone_slider[3], "what counts as no push"},
		{&s_stk_threshold_slider, "what counts as a full push"}
	};

	PadRows_Update(rows, ARRLEN(rows));
	Default_MenuDraw(m);
}

static void
StickHeading(menuseparator_s *t, int y, const char *name)
{
	t->generic.type = MTYPE_SEPARATOR;
	t->generic.y = y;
	t->generic.name = name;
}

static void
M_Menu_Stick_f(void)
{
	menuframework_s *m = &s_sticks_config_menu;

	m->nitems = 0;
	m->layout = Stick_Layout;
	m->title = "Stick tuning";

	/* the speeds that the slider of "gamepad..." on Options sets together: one of them changed here makes it "custom" */
	PadSlider(&s_joy_yawspeed_slider, 0, "turn speed", "joy_yawspeed", 0, 720, 10, "%.0f");
	PadSlider(&s_joy_pitchspeed_slider, 10, "pitch speed", "joy_pitchspeed", 0, 720, 10, "%.0f");
	s_joy_pitchspeed_slider.abs = true;	/* its sign is "invert look" */
	PadSlider(&s_joy_extra_yawspeed_slider, 20, "extra turn speed", "joy_extra_yawspeed", 0, 720, 10, "%.0f");
	PadSlider(&s_joy_extra_pitchspeed_slider, 30, "extra pitch speed", "joy_extra_pitchspeed", 0, 720, 10, "%.0f");
	PadSlider(&s_joy_ramp_time_slider, 40, "ramp time", "joy_ramp_time", 0, 1, 0.05f, "%.2f");

	StickHeading(&s_stk_title_text[0], 60, "left stick");
	PadSlider(&s_stk_expo_slider[0], 72, "expo", "joy_left_expo", 1, 5, 0, NULL);
	PadSlider(&s_stk_deadzone_slider[0], 82, "snap to axis", "joy_left_snapaxis", 0, 0.50f, 0.01f, "%.2f");
	PadSlider(&s_stk_deadzone_slider[1], 92, "deadzone", "joy_left_deadzone", 0, 0.50f, 0.01f, "%.2f");

	StickHeading(&s_stk_title_text[1], 112, "right stick");
	PadSlider(&s_stk_expo_slider[1], 124, "expo", "joy_right_expo", 1, 5, 0, NULL);
	PadSlider(&s_stk_deadzone_slider[2], 134, "snap to axis", "joy_right_snapaxis", 0, 0.50f, 0.01f, "%.2f");
	PadSlider(&s_stk_deadzone_slider[3], 144, "deadzone", "joy_right_deadzone", 0, 0.50f, 0.01f, "%.2f");

	StickHeading(&s_stk_title_text[2], 164, "both sticks");
	PadSlider(&s_stk_threshold_slider, 176, "outer threshold", "joy_outer_threshold", 0, 0.30f, 0.01f, "%.2f");

	Menu_AddItem(&s_sticks_config_menu, (void *)&s_joy_yawspeed_slider);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_joy_pitchspeed_slider);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_joy_extra_yawspeed_slider);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_joy_extra_pitchspeed_slider);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_joy_ramp_time_slider);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_title_text[0]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_expo_slider[0]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_deadzone_slider[0]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_deadzone_slider[1]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_title_text[1]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_expo_slider[1]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_deadzone_slider[2]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_deadzone_slider[3]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_title_text[2]);
	Menu_AddItem(&s_sticks_config_menu, (void *)&s_stk_threshold_slider);

	Menu_Layout(m);
	m->draw = Stick_MenuDraw;
	m->key = Default_MenuKey;

	M_PushMenu(m);
}

/*
 * GYRO OPTIONS MENU
 */

static menuframework_s s_gyro_menu;

static menulist_s s_gyro_mode_box;
static menulist_s s_gyro_space_box;
static menulist_s s_gyro_local_roll_box;
static menuslider_s s_gyro_yawsensitivity_slider;
static menuslider_s s_gyro_pitchsensitivity_slider;
static menuslider_s s_gyro_tightening_slider;
static menuslider_s s_gyro_smoothing_slider;
static menulist_s s_gyro_acceleration_box;
static menuslider_s s_gyro_accel_mult_slider;
static menuslider_s s_gyro_accel_lower_thresh_slider;
static menuslider_s s_gyro_accel_upper_thresh_slider;
static menuseparator_s s_calibrating_text[2];
static menuaction_s s_calibrate_gyro;

extern void StartCalibration(void);
extern qboolean IsCalibrationZero(void);

static void
CalibrateGyroFunc(void *unused)
{
	/* it may be gone since the row was drawn */
	if (PadNoGyro(PadDevices()))
	{
		return;
	}

	Menu_StartPopup(&m_popup,
		"Calibrating, please wait...", 4650);

	Menu_DrawPopup(320, 240, &m_popup);
	R_EndFrame();
	StartCalibration();
}

void
CalibrationFinishedCallback(void)
{
	Menu_StartPopup(&m_popup, "Calibration complete!", 1900);
	Menu_DrawPopup(320, 240, &m_popup);
	R_EndFrame();
}

static void
GyroModeFunc(void *unused)
{
	Cvar_SetValueByPlayer("gyro_mode", (int)s_gyro_mode_box.curvalue);
}

static void
GyroSpaceFunc(void *unused)
{
	Cvar_SetValueByPlayer("gyro_space", s_gyro_space_box.curvalue);
}

static void
GyroLocalRollFunc(void *unused)
{
	Cvar_SetValueByPlayer("gyro_local_roll", s_gyro_local_roll_box.curvalue);
}

static void
GyroAccelerationFunc(void *unused)
{
	Cvar_SetValueByPlayer("gyro_acceleration", s_gyro_acceleration_box.curvalue);
}

static void
GyroAcceThreshFunc(void *unused)
{
	// Make sure the accel upper threshold is always greater than or equal to
	// the accel lower threshold. Both are the player's own: a server's may be
	// in the place of either, and is not what is saved.
	const float min_value = ClampCvar(GYRO_MIN_ACCEL_THRESH, GYRO_MAX_ACCEL_THRESH,
		Cvar_PlayersNumber("gyro_accel_lower_thresh"));
	const float value = Cvar_PlayersNumber("gyro_accel_upper_thresh");

	// The slider has written the one the player moved. The other goes with it.
	if (value < min_value || value > GYRO_MAX_ACCEL_THRESH)
	{
		Cvar_SetValueByPlayer("gyro_accel_upper_thresh",
			ClampCvar(min_value, GYRO_MAX_ACCEL_THRESH, value));
	}
}

static void
Gyro_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	/* in the middle: 27 and 20 letters, each drawn from its last one */
	s_calibrating_text[0].generic.x = 108 * scale;
	s_calibrating_text[1].generic.x = 80 * scale;
	Menu_LayoutColumns(m);
}

/* the rows that another row rules out are grey with the reason, at once: the page is not built anew */
static void
Gyro_MenuDraw(menuframework_s *m)
{
	static const padrow_t rows[] =
	{
		{&s_gyro_mode_box, "when the gyro aims"},
		{&s_gyro_space_box, "which way of turning counts"},
		{&s_gyro_local_roll_box, "rolling the gamepad turns you too"},
		{&s_gyro_yawsensitivity_slider, "left and right"},
		{&s_gyro_pitchsensitivity_slider, "up and down"},
		{&s_gyro_tightening_slider, "holds slow, shaky moves back"},
		{&s_gyro_smoothing_slider, "evens out small moves"},
		{&s_gyro_acceleration_box, "on: fast turns count for more"},
		{&s_gyro_accel_mult_slider, "how much more a fast turn counts"},
		{&s_gyro_accel_lower_thresh_slider, "the speed at which it begins"},
		{&s_gyro_accel_upper_thresh_slider, "the speed at which it is full"},
		{&s_calibrate_gyro, "takes a few seconds"}
	};

	const char *none = PadNoGyro(PadRows_Update(rows, ARRLEN(rows)));
	int i;

	for (i = 0; i < ARRLEN(rows); i++)
	{
		const qboolean roll = (rows[i].item == &s_gyro_local_roll_box) && (s_gyro_space_box.curvalue != GYRO_SPACE_LOCAL);
		const qboolean accel = !s_gyro_acceleration_box.curvalue && (rows[i].item == &s_gyro_accel_mult_slider ||
			rows[i].item == &s_gyro_accel_lower_thresh_slider || rows[i].item == &s_gyro_accel_upper_thresh_slider);

		M_Grey(rows[i].item, QMF_GRAYED, none || roll || accel,
			none ? none : roll ? "only in local space" : "acceleration is off", rows[i].help);
	}

	if (!none && IsCalibrationZero())
	{
		s_gyro_mode_box.generic.statusbar = "calibrate the gyro first, at the bottom";
		s_calibrate_gyro.generic.statusbar = "not done yet; takes a few seconds";
	}

	Default_MenuDraw(m);
}

static void
M_Menu_Gyro_f(void)
{
	static const char *gyro_modes[] =
	{
		"always off",
		"off, button enables",
		"on, button disables",
		"always on",
		NULL
	};

	static const char *gyro_space_choices[] =
	{
		"local",
		"player",
		"world",
		NULL
	};

	static const char *gyro_local_roll_choices[] =
	{
		"off",
		"on",
		"on, invert",
		NULL
	};

	static const char *onoff_names[] =
	{
		"off",
		"on",
		NULL
	};

	menuframework_s *m = &s_gyro_menu;

	m->nitems = 0;
	m->layout = Gyro_Layout;
	m->title = "Gyro";

	PadList(&s_gyro_mode_box, 0, "gyro mode", GyroModeFunc, gyro_modes, ClampCvar(0, 3, gyro_mode->value));
	PadList(&s_gyro_space_box, 10, "gyro space", GyroSpaceFunc, gyro_space_choices,
		ClampCvar(GYRO_SPACE_LOCAL, GYRO_SPACE_WORLD, Cvar_VariableValue("gyro_space")));
	PadList(&s_gyro_local_roll_box, 20, "local roll", GyroLocalRollFunc, gyro_local_roll_choices,
		ClampCvar(GYRO_LOCAL_ROLL_OFF, GYRO_LOCAL_ROLL_INVERT, Cvar_VariableValue("gyro_local_roll")));

	PadSlider(&s_gyro_yawsensitivity_slider, 40, "turn speed", "gyro_yawsensitivity",
		GYRO_MIN_SENS, GYRO_MAX_SENS, GYRO_STEP_SENS, NULL);
	s_gyro_yawsensitivity_slider.abs = true;
	PadSlider(&s_gyro_pitchsensitivity_slider, 50, "pitch speed", "gyro_pitchsensitivity",
		GYRO_MIN_SENS, GYRO_MAX_SENS, GYRO_STEP_SENS, NULL);
	s_gyro_pitchsensitivity_slider.abs = true;

	PadSlider(&s_gyro_tightening_slider, 70, "tightening", "gyro_tightening",
		GYRO_MIN_TIGHT_THRESH, GYRO_MAX_TIGHT_THRESH, GYRO_STEP_TIGHT_THRESH, NULL);
	PadSlider(&s_gyro_smoothing_slider, 80, "smoothing", "gyro_smoothing",
		GYRO_MIN_SMOOTH_THRESH, GYRO_MAX_SMOOTH_THRESH, GYRO_STEP_SMOOTH_THRESH, NULL);

	PadList(&s_gyro_acceleration_box, 100, "acceleration", GyroAccelerationFunc, onoff_names,
		Cvar_VariableValue("gyro_acceleration") > 0);
	PadSlider(&s_gyro_accel_mult_slider, 110, "multiplier", "gyro_accel_multiplier",
		GYRO_MIN_ACCEL_MULT, GYRO_MAX_ACCEL_MULT, GYRO_STEP_ACCEL_MULT, NULL);
	PadSlider(&s_gyro_accel_lower_thresh_slider, 120, "lower threshold", "gyro_accel_lower_thresh",
		GYRO_MIN_ACCEL_THRESH, GYRO_MAX_ACCEL_THRESH, GYRO_STEP_ACCEL_THRESH, "%.0f");
	s_gyro_accel_lower_thresh_slider.generic.callback = GyroAcceThreshFunc;
	PadSlider(&s_gyro_accel_upper_thresh_slider, 130, "upper threshold", "gyro_accel_upper_thresh",
		GYRO_MIN_ACCEL_THRESH, GYRO_MAX_ACCEL_THRESH, GYRO_STEP_ACCEL_THRESH, "%.0f");
	s_gyro_accel_upper_thresh_slider.generic.callback = GyroAcceThreshFunc;

	s_calibrating_text[0].generic.type = MTYPE_SEPARATOR;
	s_calibrating_text[0].generic.y = 150;
	s_calibrating_text[0].generic.name = "place the gamepad on a flat,";
	s_calibrating_text[1].generic.type = MTYPE_SEPARATOR;
	s_calibrating_text[1].generic.y = 160;
	s_calibrating_text[1].generic.name = "stable surface, then";
	PadAction(&s_calibrate_gyro, 175, "calibrate", CalibrateGyroFunc);

	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_mode_box);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_space_box);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_local_roll_box);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_yawsensitivity_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_pitchsensitivity_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_tightening_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_smoothing_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_acceleration_box);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_accel_mult_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_accel_lower_thresh_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_gyro_accel_upper_thresh_slider);
	Menu_AddItem(&s_gyro_menu, (void *)&s_calibrating_text[0]);
	Menu_AddItem(&s_gyro_menu, (void *)&s_calibrating_text[1]);
	Menu_AddItem(&s_gyro_menu, (void *)&s_calibrate_gyro);

	Menu_Layout(m);
	m->draw = Gyro_MenuDraw;
	m->key = Default_MenuKey;

	M_PushMenu(m);
}

/*
 * GAMEPAD MENU: what the look speed on Options does not say
 */
static menulist_s s_joy_invertpitch_box;
static menulist_s s_joy_layout_box;
static menuslider_s s_joy_haptic_slider;
static menuaction_s s_joy_customize_buttons_action;
static menuaction_s s_joy_stickcfg_action;
static menuaction_s s_joy_gyro_action;

static void
CustomizeControllerButtonsFunc(void *unused)
{
	M_Menu_ControllerButtons_f();
}

static void
ConfigStickFunc(void *unused)
{
	M_Menu_Stick_f();
}

static void
ConfigGyroFunc(void *unused)
{
	M_Menu_Gyro_f();
}

/*
 * Both rows "invert look" are the sign of a speed. Its size stays the player's own; a server's, which the
 * item does not show and which may be 0 or no number, gives way to the player's, or to the default's where they gave
 * none (FIX443, FIX482, TASK386). A speed of the player's that has no sign, 0 say, stays too, and the item says "no"
 * again.
 */
static void
InvertSpeed(menulist_s *l, const cvar_t *speed)
{
	const float v = fabsf(Cvar_PlayersNumber(speed->name));

	Cvar_SetValueByPlayer(speed->name, l->curvalue ? -v : v);
	l->curvalue = (speed->value < 0);
}

static void
InvertJoyPitchFunc(void *unused)
{
	InvertSpeed(&s_joy_invertpitch_box, joy_pitchspeed);
}

#define STICK_LAYOUTS 4	/* those that need no gyro */

/*
 * The layouts of the sticks. Flick stick leaves looking up and down to the
 * gyro: without one it is listed as "(n/a)", unless it is the layout in
 * force, which a config.cfg or a line can set.
 */
static void
StickLayouts_Update(qboolean gyro)
{
	static const char *all_names[] =
	{
		"default",
		"southpaw",
		"legacy",
		"legacy southpaw",
		"flick stick",
		"flick stick spaw",
		NULL
	};

	static const char *na_names[] =
	{
		"default",
		"southpaw",
		"legacy",
		"legacy southpaw",
		"flick stick (n/a)",
		NULL
	};

	menulist_s *l = &s_joy_layout_box;
	const char **names = (gyro || joy_layout->value >= STICK_LAYOUTS) ? all_names : na_names;

	/* a "(n/a)" is shown for as long as the cursor is on it */
	if (l->itemnames != names || Menu_ItemAtCursor(&s_joy_menu) != l)
	{
		l->itemnames = names;
		l->curvalue = ClampCvar(0, 5, joy_layout->value);
	}

	if (l->curvalue >= STICK_LAYOUTS && names == na_names && !(l->generic.flags & QMF_GRAYED))
	{
		l->generic.statusbar = "needs a gyro, to look up and down";
	}
}

static void
Joy_Update(void)
{
	static const padrow_t rows[] =
	{
		{&s_joy_invertpitch_box, "yes: stick up looks down"},
		{&s_joy_layout_box, "which stick walks and which looks"},
		{&s_joy_haptic_slider, "0 is off"},
		{&s_joy_customize_buttons_action, "which button does what"},
		{&s_joy_stickcfg_action, "speeds, curves and dead zones"},
		{&s_joy_gyro_action, "aim by turning the gamepad"}
	};

	const int devices = PadRows_Update(rows, ARRLEN(rows));
	const char *none = PadNoGyro(devices);

	if (devices && !(devices & INDEV_RUMBLE))
	{
		M_Grey(&s_joy_haptic_slider, QMF_GRAYED, true,
			(devices & INDEV_GAMEPAD) ? "this gamepad has no rumble" : "connect a gamepad with rumble", NULL);
	}

	if (none)
	{
		M_Grey(&s_joy_gyro_action, QMF_GRAYED, true, none, NULL);
	}

	StickLayouts_Update(!none);
}

static void
StickLayoutFunc(void *unused)
{
	/* nothing is written for the "(n/a)": the layout stays the one that it was */
	if (s_joy_layout_box.itemnames[STICK_LAYOUTS + 1] || s_joy_layout_box.curvalue < STICK_LAYOUTS)
	{
		Cvar_SetValueByPlayer("joy_layout", (int)s_joy_layout_box.curvalue);
	}
}

static void
Joy_MenuDraw(menuframework_s *m)
{
	Joy_Update();
	Default_MenuDraw(m);
}

static void
M_Menu_Joy_f(void)
{
	static const char *yesno_names[] =
	{
		"no",
		"yes",
		NULL
	};

	menuframework_s *m = &s_joy_menu;

	m->nitems = 0;
	m->layout = Menu_LayoutColumns;
	m->title = "Gamepad";

	PadList(&s_joy_invertpitch_box, 0, "invert look", InvertJoyPitchFunc, yesno_names, Cvar_VariableValue("joy_pitchspeed") < 0);
	PadList(&s_joy_layout_box, 10, "stick layout", StickLayoutFunc, NULL, 0);	/* its list: StickLayouts_Update */
	PadSlider(&s_joy_haptic_slider, 20, "rumble", "joy_haptic_magnitude", 0, 2, 0, NULL);
	PadAction(&s_joy_customize_buttons_action, 40, "buttons...", CustomizeControllerButtonsFunc);
	PadAction(&s_joy_stickcfg_action, 50, "stick tuning...", ConfigStickFunc);
	PadAction(&s_joy_gyro_action, 60, "gyro...", ConfigGyroFunc);

	Menu_AddItem(&s_joy_menu, (void *)&s_joy_invertpitch_box);
	Menu_AddItem(&s_joy_menu, (void *)&s_joy_layout_box);
	Menu_AddItem(&s_joy_menu, (void *)&s_joy_haptic_slider);
	Menu_AddItem(&s_joy_menu, (void *)&s_joy_customize_buttons_action);
	Menu_AddItem(&s_joy_menu, (void *)&s_joy_stickcfg_action);
	Menu_AddItem(&s_joy_menu, (void *)&s_joy_gyro_action);

	Joy_Update();
	Menu_Layout(m);
	m->draw = Joy_MenuDraw;
	m->key = Default_MenuKey;

	M_PushMenu(m);
}

/*
 * TOUCH CONTROLS MENU (TASK151, TASK384), where the platform has them
 */

static menuframework_s s_touch_menu;
static menuslider_s s_touch_scale_slider;
static menulist_s s_touch_swap_box;

static void
TouchSwapFunc(void *unused)
{
	Cvar_SetValueByPlayer("in_touch_swap", s_touch_swap_box.curvalue);
}

static void
TouchPageFunc(void *unused)
{
	static const char *yesno_names[] =
	{
		"no",
		"yes",
		NULL
	};

	s_touch_menu.title = "Touch controls";
	s_touch_menu.layout = Menu_LayoutColumns;
	s_touch_menu.nitems = 0;

	s_touch_scale_slider.generic.type = MTYPE_SLIDER;
	s_touch_scale_slider.generic.x = 0;
	s_touch_scale_slider.generic.y = 0;
	s_touch_scale_slider.generic.name = "touch size";
	s_touch_scale_slider.generic.statusbar = "the size of the buttons and sticks";
	s_touch_scale_slider.cvar = "in_touch_scale";
	s_touch_scale_slider.minvalue = TOUCH_SCALE_MIN;
	s_touch_scale_slider.maxvalue = TOUCH_SCALE_MAX;
	s_touch_scale_slider.slidestep = 0.1f;
	s_touch_scale_slider.printformat = "%.1f";
	Menu_AddItem(&s_touch_menu, (void *)&s_touch_scale_slider);

	s_touch_swap_box.generic.type = MTYPE_SPINCONTROL;
	s_touch_swap_box.generic.x = 0;
	s_touch_swap_box.generic.y = 10;
	s_touch_swap_box.generic.name = "left-handed";
	s_touch_swap_box.generic.statusbar = "yes: fire is on the left";
	s_touch_swap_box.generic.callback = TouchSwapFunc;
	s_touch_swap_box.itemnames = yesno_names;
	s_touch_swap_box.curvalue = (Cvar_VariableValue("in_touch_swap") != 0);
	Menu_AddItem(&s_touch_menu, (void *)&s_touch_swap_box);

	Menu_Layout(&s_touch_menu);
	s_touch_menu.draw = Default_MenuDraw;
	s_touch_menu.key = Default_MenuKey;

	M_PushMenu(&s_touch_menu);
}

/*
 * OPTIONS MENU: the sound, what the player holds, the crosshair, and what
 * is rare. A row whose name ends in three dots has its details on the page
 * behind it (Menu_OpenRow, TASK384).
 */

extern void IN_ApplyJoyPreset(void);
extern qboolean IN_MatchJoyPreset(void);

static menuframework_s s_options_menu;
static menuslider_s s_options_sfxvolume_slider;
static menuslider_s s_options_oggvolume_slider;
#define MUSIC_ORDERS 4	/* of ogg_shuffle */
static menulist_s s_options_music_box;
static menuaction_s s_options_keys_action;
static menuslider_s s_options_sensitivity_slider;
static menuslider_s s_options_joy_slider;
static menulist_s s_options_joy_box;	/* in the slider's place where the player set the speeds one by one */
static menulist_s s_options_touch_box;
static menulist_s s_options_crosshair_box;
static menulist_s s_options_crosshair_color_box;
static menuaction_s s_options_defaults_action;
static menuaction_s s_options_console_action;

/* the list of "music": off, the player's own order (s_options_music_own), and the other three after it */
static const char *s_options_music_names[MUSIC_ORDERS + 2];
static int s_options_music_own;

/* told what goes, by the press before the one that does it */
static int s_options_reset_armed, s_options_joy_armed;
static qboolean s_options_reset_refused;	/* the last press found no room for the reset, and nothing was done */

static int
MusicOrder(float number)
{
	return (int)ClampCvar(0, MUSIC_ORDERS - 1, number);
}

/*
 * The list of "music", and which of it is in force. The player's own order
 * stands next to "off": one step turns the music off and one step turns it on
 * as it was. The list stays as it is while the cursor is on the row, so the
 * steps from there pass each order once.
 */
static void
MusicList(void)
{
	static const char *const orders[MUSIC_ORDERS] = { "default", "play once", "sequential", "random" };
	const int order = MusicOrder(Cvar_VariableValue("ogg_shuffle"));
	int i;

	s_options_music_own = MusicOrder(Cvar_PlayersNumber("ogg_shuffle"));
	s_options_music_names[0] = "off";

	for (i = 0; i < MUSIC_ORDERS; i++)
	{
		s_options_music_names[i + 1] = orders[(s_options_music_own + i) % MUSIC_ORDERS];
	}

	/* the sound plays where ogg_enable is 1 and no other number (ogg.c) */
	s_options_music_box.curvalue = (Cvar_VariableValue("ogg_enable") == 1) ?
		1 + (order - s_options_music_own + MUSIC_ORDERS) % MUSIC_ORDERS : 0;
}

/*
 * What the rows need, as it is now. The page asks at every drawing, so a
 * keyboard, a mouse or a gamepad that comes or goes while it is open greys
 * its row or gives it back; no row goes, and the cursor stays on its own.
 */
static void
Options_Update(void)
{
	static const char *custom_names[] =
	{
		"",
		"custom",
		"",
		NULL
	};

	/* another list, not another text: a press on the value ends with the question (Menu_PointerSpin) */
	static const char *ask_names[] =
	{
		"",
		"lose custom?",
		"",
		NULL
	};

	menuframework_s *m = &s_options_menu;
	const int devices = IN_Devices();
	const qboolean pad = (devices & (INDEV_GAMEPAD | INDEV_TOUCHSTICKS)) != 0;
	const vidplat_t platform = VidRules_Platform();
	/* what opens a page: Enter, a tap on its name, or on a Vision Pro a pinch on it */
	const int opens = (platform == VIDPLAT_IOS) ? 1 : (platform == VIDPLAT_VISIONOS) ? 2 : 0;
	static const char *const mouse_help[] = { "mouse speed; Enter: WASD, run, layouts",
		"mouse speed; tap name: WASD, layouts", "mouse speed; pinch name: WASD, layouts" };
	static const char *const no_mouse[] = { "no mouse; Enter: WASD, run, key layouts",
		"no mouse; tap name: WASD, run, layouts", "no mouse; pinch name: WASD, run, layouts" };
	static const char *const pad_help[] = { "its look speed; Enter: buttons, rumble",
		"look speed; tap name: buttons, rumble", "look speed; pinch name: buttons, rumble" };
	static const char *const own_help[] = { "set one by one; Enter: buttons, rumble",
		"one by one; tap name: buttons, rumble", "one by one; pinch name: buttons, rumble" };
	const qboolean touch = !(devices & INDEV_GAMEPAD);	/* the touch sticks alone, where one of the two is there */
	void *joy = IN_MatchJoyPreset() ? (void *)&s_options_joy_slider : (void *)&s_options_joy_box;
	int i;

	for (i = 0; i < m->nitems; i++)
	{
		if ((m->items[i] == &s_options_joy_slider) || (m->items[i] == &s_options_joy_box))
		{
			/* the other of the two asks, or does not: a finger that was down before is not the answer */
			m_pagenumber += (m->items[i] != joy);
			m->items[i] = joy;
		}
	}

	if (Menu_ItemAtCursor(m) != &s_options_music_box)
	{
		MusicList();
	}

	if (Menu_ItemAtCursor(m) != &s_options_defaults_action)
	{
		M_SetArmed(&s_options_reset_armed, 0);
		s_options_reset_refused = false;
	}

	if (!pad || (Menu_ItemAtCursor(m) != &s_options_joy_box))
	{
		M_SetArmed(&s_options_joy_armed, 0);
	}

	M_Grey(&s_options_oggvolume_slider, QMF_GRAYED, !s_options_music_box.curvalue, "music is off", "how loud the music is");
	/* its page binds the buttons of a mouse too, and what an Apple TV's remote sends are keys, of no keyboard that SDL lists */
	M_Grey(&s_options_keys_action, QMF_GRAYED, !(devices & (INDEV_KEYBOARD | INDEV_MOUSE)) &&
		(platform != VIDPLAT_TVOS), "connect a keyboard or a mouse", "which key does what");
	/* its door stays open: "always run" is for each of them */
	M_Grey(&s_options_sensitivity_slider, QMF_GRAYED, !(devices & INDEV_MOUSE), no_mouse[opens], mouse_help[opens]);
	M_Grey(&s_options_joy_slider, QMF_GRAYED | QMF_SHUT, !pad, "connect a gamepad",
		touch ? "look speed by touch; tap name: buttons" : pad_help[opens]);
	M_Grey(&s_options_joy_box, QMF_GRAYED | QMF_SHUT, !pad, "connect a gamepad",
		s_options_joy_armed ? "again: your own stick speeds are lost" :
		touch ? "set one by one; tap name: buttons" : own_help[opens]);
	s_options_joy_box.itemnames = s_options_joy_armed ? ask_names : custom_names;
	M_Grey(&s_options_crosshair_color_box, QMF_GRAYED, !s_options_crosshair_box.curvalue, "the crosshair is off", "applies at once");

	s_options_defaults_action.generic.name = s_options_reset_armed ? "yes, reset them" : "reset to defaults";
	/* the yq2.cfg that comes with the game, for the player to copy into place, has "set vid_fullscreen 0" */
	s_options_defaults_action.generic.statusbar = s_options_reset_refused ? "nothing was reset: try again in a moment" :
		!s_options_reset_armed ? "controls as at a first start; asks first" :
		((platform == VIDPLAT_MAC) && (FS_LoadFile("yq2.cfg", NULL) >= 0)) ? "again: controls, crosshair, full screen" :
		"again: keys, buttons, mouse, crosshair";
}

/* the slider has written joy_sensitivity, whose speeds go to the sticks */
static void
JoySpeedFunc(void *unused)
{
	IN_ApplyJoyPreset();
}

/* "custom", in the slider's place: a step gives the slider back, and the player's own speeds are lost then */
static void
JoyCustomFunc(void *unused)
{
	const int armed = s_options_joy_armed;

	s_options_joy_box.curvalue = 1;
	M_SetArmed(&s_options_joy_armed, !armed);

	if (armed)
	{
		IN_ApplyJoyPreset();
	}

	Options_Update();
}

static void
TouchControlsFunc(void *unused)
{
	Cvar_SetValueByPlayer("in_touch", s_options_touch_box.curvalue);
}

static void
CrosshairFunc(void *unused)
{
	Cvar_SetValueByPlayer("crosshair", (float)s_options_crosshair_box.curvalue);
}

static void
CrosshairColorFunc(void *unused)
{
	static const float color_values[][3] =
	{
		{1.0f, 1.0f, 1.0f},  /* white */
		{1.0f, 0.0f, 0.0f},  /* red */
		{0.0f, 1.0f, 0.0f},  /* green */
		{0.0f, 0.0f, 1.0f},  /* blue */
		{1.0f, 1.0f, 0.0f},  /* yellow */
		{0.0f, 1.0f, 1.0f},  /* cyan */
		{1.0f, 0.0f, 1.0f},  /* magenta */
		{1.0f, 0.5f, 0.0f},  /* orange */
	};

	int idx = s_options_crosshair_color_box.curvalue;

	if (idx < 0 || idx >= (int)ARRLEN(color_values))
	{
		idx = 0;
	}

	Cvar_SetValueByPlayer("crosshair_color_r", color_values[idx][0]);
	Cvar_SetValueByPlayer("crosshair_color_g", color_values[idx][1]);
	Cvar_SetValueByPlayer("crosshair_color_b", color_values[idx][2]);
}

static void
CustomizeControlsFunc(void *unused)
{
	M_Menu_Keys_f();
}

static void
CustomizeJoyFunc(void *unused)
{
	M_Menu_Joy_f();
}

static void
ControlsSetMenuItemValues(void)
{
	MusicList();
	s_options_touch_box.curvalue = (Cvar_VariableValue("in_touch") != 0);
	s_options_crosshair_box.curvalue = ClampCvar(0, 3, crosshair->value);

	/* Match crosshair color cvars to a preset index */
	{
		static const float color_values[][3] =
		{
			{1.0f, 1.0f, 1.0f},  /* white */
			{1.0f, 0.0f, 0.0f},  /* red */
			{0.0f, 1.0f, 0.0f},  /* green */
			{0.0f, 0.0f, 1.0f},  /* blue */
			{1.0f, 1.0f, 0.0f},  /* yellow */
			{0.0f, 1.0f, 1.0f},  /* cyan */
			{1.0f, 0.0f, 1.0f},  /* magenta */
			{1.0f, 0.5f, 0.0f},  /* orange */
		};
		float r = Cvar_VariableValue("crosshair_color_r");
		float g = Cvar_VariableValue("crosshair_color_g");
		float b = Cvar_VariableValue("crosshair_color_b");
		int i, best = 0;
		float best_dist = 999.0f;

		for (i = 0; i < 8; i++)
		{
			float dr = r - color_values[i][0];
			float dg = g - color_values[i][1];
			float db = b - color_values[i][2];
			float dist = dr * dr + dg * dg + db * db;

			if (dist < best_dist)
			{
				best_dist = dist;
				best = i;
			}
		}

		s_options_crosshair_color_box.curvalue = best;
	}
}

#define RESET_LINES "exec default.cfg\nexec yq2.cfg\nbind_gamepad\nbind_wasd look\n"

/*
 * Whether the command buffer has room for the whole reset: its lines, and the longer of the two files, which goes in front
 * of what waits as its line runs. A server can fill the buffer. Without the room the gamepad would be reset, which is done
 * at the press, and the keys not (TASK384).
 */
static qboolean
ResetFits(void)
{
	const int defaults = FS_LoadFile("default.cfg", NULL), yq2 = FS_LoadFile("yq2.cfg", NULL);

	return Cbuf_Fits(strlen(RESET_LINES) + Q_max(Q_max(defaults, yq2), 0) + 1);
}

static void
ControlsResetDefaultsFunc(void *unused)
{
	const int armed = s_options_reset_armed;

	M_SetArmed(&s_options_reset_armed, !armed);

	s_options_reset_refused = armed && !ResetFits();

	if (armed && !s_options_reset_refused)
	{
		static keyplan_t pad;

		/* the gamepad's buttons, which the touch controls press too, as from "gamepad's own", for files that have no
		   "unbindall" */
		KeyPreset_Plan(KEYPRESET_PAD, &pad);
		KeyPreset_Apply(&pad);
		KeyPreset_FreePlan(&pad);

		/* the files that have one take them, and hardly a line of them binds one: bind_gamepad gives those that they leave
		   without a command that of a new game, and bind_wasd gives the keys and the mouse look of one. They are lines behind
		   the files, because a "wait", the player's, a file's or a server's, can hold those back until long after this
		   function; in one text, so that all of it is queued or none */
		Cbuf_AddText(RESET_LINES);
		Cbuf_Execute();

		ControlsSetMenuItemValues();
	}

	Options_Update();
}

/* off, or one of the four orders of ogg_shuffle; off has the order that the player came with, whichever steps led there */
static void
MusicFunc(void *unused)
{
	const qboolean was = (Cvar_VariableValue("ogg_enable") == 1);
	const qboolean on = (s_options_music_box.curvalue > 0);
	const int order = on ? (s_options_music_own + s_options_music_box.curvalue - 1) % MUSIC_ORDERS : s_options_music_own;

	Cvar_SetValueByPlayer("ogg_enable", on);
	Cvar_SetValueByPlayer("ogg_shuffle", order);

	if (!on)
	{
		OGG_Shutdown();
		return;
	}

	if (!was)
	{
		OGG_Init();
		OGG_InitTrackList();
		OGG_Stop();

		if (cls.state == ca_active)
		{
			OGG_PlayTrack(cl.configstrings[CS_CDTRACK], true, true);
		}
	}
}

extern void Key_ClearTyping(void);

static void
ConsoleFunc(void *unused)
{
	SCR_EndLoadingPlaque(); /* get rid of loading plaque */

	if (cl.attractloop)
	{
		Cbuf_AddText("killserver\n");
		return;
	}

	Key_ClearTyping();
	Con_ClearNotify();

	M_ForceMenuOff();
	cls.key_dest = key_console;

	if ((Cvar_VariableValue("maxclients") == 1) &&
			Com_ServerState())
	{
		Cvar_Set("paused", "1");
	}
}

/*
 * UPSCALE TEXTURES (TASK124): upscale_textures from the menu, as rows of
 * the page "Textures and models" (TASK387, videomenu.c). The size of the
 * copies, whether files already there are written again, and one item
 * per backend, which opens its confirm page (below). A backend that the
 * platform has and this device cannot use is greyed with its reason.
 * Adding the rows makes no Metal or MetalFX object (decision 0012): it
 * asks CL_UpscaleMetalFXAvailable, and a run finds the rest out itself.
 * The vt item (TASK167) likewise asks CL_UpscaleVTAvailable, at the
 * selected factor, and CL_UpscaleVTFetchState, each frame; neither makes
 * a VideoToolbox object. A press of the item, which stuffed text cannot
 * make, is the one thing that starts the model's download (decision
 * 0013): it runs on its own while the item shows that it is fetching.
 */
static menulist_s s_upscale_factor_list;
static menulist_s s_upscale_force_box;
static menuaction_s s_upscale_scale2x_action;
static menuaction_s s_upscale_metalfx_action;
static menuaction_s s_upscale_vt_action;
static char s_upscale_vt_reason[192];

/*
 * TASK331 slice B. A backend item opens the confirm page: how many files
 * the run would write, about how much space they need and how much is
 * free (CL_UpscalePlan), and that it can take minutes. Start is greyed
 * with its reason when they need more than is free. Start runs the
 * command and opens the progress page: the run's progress while it goes,
 * where Escape or "cancel" ends it after the texture it is on, then what
 * the menu's own line came to (CL_UpscaleMenuLast, FIX390): the end text,
 * or the refusal; a later line from the console does not replace it. A run
 * started from the console opens no page. While a run is under way the
 * backend items are greyed with that reason.
 */
#define UPSCALE_SAY_BUSY "a run is on"

static menuframework_s s_upscale_confirm_menu;
static menuaction_s s_upscale_start_action;
static menuaction_s s_upscale_back_action;
static char s_upscale_confirm_text[256];
static char s_upscale_start_reason[128];
static upscale_backend_t s_upscale_backend;

static menuframework_s s_upscale_progress_menu;
static menuaction_s s_upscale_cancel_action;

/* text's lines, centred in the rectangle and wrapped to its width, from y down, 10 apart: the y
   after them; with draw false nothing is drawn (the room a text needs) */
static int
M_WrapIn(const menurect_t *in, const char *text, int y, qboolean draw)
{
	const float scale = SCR_GetMenuScale();
	int width = (int)(in->w / (8 * scale)) - 2;
	char line[128];

	/* a screen narrower than three letters: one a line, never none */
	if (width < 1)
	{
		width = 1;
	}

	while (*text)
	{
		int n = 0, cut = 0;

		/* up to the newline, or the last space that fits */
		while (text[n] && (text[n] != '\n') && (n < width) &&
			(n < (int)sizeof(line) - 1))
		{
			if (text[n] == ' ')
			{
				cut = n;
			}

			n++;
		}

		if (text[n] && (text[n] != '\n') && cut)
		{
			n = cut;
		}

		memcpy(line, text, n);
		line[n] = '\0';

		if (draw)
		{
			Menu_DrawString((int)(in->x + (in->w - n * 8 * scale) / 2), y, line);
		}

		y += 10;
		text += n;

		if ((*text == '\n') || (*text == ' '))
		{
			text++;
		}
	}

	return y;
}

/* the same on the whole screen */
static int
M_WrapLines(const char *text, int y, qboolean draw)
{
	return M_WrapIn(&(menurect_t){ 0, 0, viddef.width, viddef.height }, text, y, draw);
}

static int
UpscaleDrawLines(const char *text, int y)
{
	return M_WrapLines(text, y, true);
}

static void
UpscaleProgressFunc(void *unused)
{
	if (CL_UpscaleRunning())
	{
		CL_UpscaleCancel_f();
	}
	else
	{
		M_PopMenu(false);
	}
}

/* the run's progress, then what its line came to; the item cancels, then goes back */
static void
UpscaleProgress_MenuDraw(menuframework_s *m)
{
	char text[MAX_OSPATH + 1024];
	const float scale = SCR_GetMenuScale();
	int y = (int)(viddef.height / scale / 2);

	if (CL_UpscaleProgress(text, sizeof(text)))
	{
		s_upscale_cancel_action.generic.name = "cancel";
		s_upscale_cancel_action.generic.statusbar = "stops after this texture; files stay";
	}
	else
	{
		if (!CL_UpscaleMenuLast(text, sizeof(text)))
		{
			Q_strlcpy(text, "starting...\n", sizeof(text));
		}

		s_upscale_cancel_action.generic.name = "back";
		s_upscale_cancel_action.generic.statusbar = NULL;
	}

	/* the screen's overlay (SCR_DrawUpscale) stands aside for this page */
	m->x = viddef.width / 2;
	m->y = UpscaleDrawLines(text, y) + 10;
	m->titlegap = m->y - y + 20;	/* above the lines */
	Default_MenuDraw(m);
}

/*
 * 1 while the progress page is the menu drawn: it shows the run's progress
 * itself, so the screen's overlay (SCR_DrawUpscale) does not draw it again
 */
qboolean
M_UpscalePageShown(void)
{
	return (cls.key_dest == key_menu) &&
		(M_GetActiveMenu() == &s_upscale_progress_menu);
}

static const char *
UpscaleProgress_MenuKey(menuframework_s *m, int key)
{
	/* Escape ends a run under way and stays; else it goes back */
	if ((Key_GetMenuKey(key) == K_ESCAPE) && CL_UpscaleRunning())
	{
		CL_UpscaleCancel_f();
		return NULL;
	}

	return Default_MenuKey(m, key);
}

static void
UpscaleStartFunc(void *unused)
{
	char cmd[64];

	Com_sprintf(cmd, sizeof(cmd), "upscale_textures %d %s%s\n",
		s_upscale_factor_list.curvalue ? 4 : 2,
		CL_UpscaleBackendName(s_upscale_backend),
		s_upscale_force_box.curvalue ? " force" : "");

	CL_UpscaleFromMenu();
	Cbuf_AddText(cmd);

	s_upscale_progress_menu.nitems = 0;
	s_upscale_progress_menu.title = "Fine textures";
	s_upscale_progress_menu.cursor = 0;
	s_upscale_cancel_action.generic.type = MTYPE_ACTION;
	s_upscale_cancel_action.generic.x = 0;
	s_upscale_cancel_action.generic.y = 0;
	s_upscale_cancel_action.generic.name = "cancel";
	s_upscale_cancel_action.generic.callback = UpscaleProgressFunc;
	Menu_AddItem(&s_upscale_progress_menu, (void *)&s_upscale_cancel_action);
	s_upscale_progress_menu.draw = UpscaleProgress_MenuDraw;
	s_upscale_progress_menu.key = UpscaleProgress_MenuKey;

	/* the confirm page goes; Back from the progress page is the page of the rows */
	M_PopMenu(true);
	M_PushMenu(&s_upscale_progress_menu);
}

static void
UpscaleBackFunc(void *unused)
{
	M_PopMenu(false);
}

static void
UpscaleConfirm_MenuDraw(menuframework_s *m)
{
	UpscaleDrawLines(s_upscale_confirm_text, m->y - 50);
	Default_MenuDraw(m);
}

/* the confirm page of a run with backend, at the factor and force chosen */
static void
UpscaleRun(upscale_backend_t backend)
{
	const int factor = s_upscale_factor_list.curvalue ? 4 : 2;
	const unsigned long long mb = 1024 * 1024;
	upscale_plan_t plan;
	char freetext[64];

	M_TexturesApply();	/* a restart that comes later would end the run */
	CL_UpscalePlan(factor, s_upscale_force_box.curvalue, &plan);
	s_upscale_backend = backend;

	if (plan.freeknown)
	{
		Com_sprintf(freetext, sizeof(freetext), "%llu MB free", plan.freebytes / mb);
	}
	else
	{
		Q_strlcpy(freetext, "free space not known", sizeof(freetext));
	}

	Com_sprintf(s_upscale_confirm_text, sizeof(s_upscale_confirm_text),
		"%d files to make, %dx with %s\n"
		"about %llu MB needed, %s\n"
		"this can take minutes; Escape cancels it\n",
		plan.files, factor, CL_UpscaleBackendName(backend),
		(plan.bytes + mb - 1) / mb, freetext);

	s_upscale_confirm_menu.x = viddef.width / 2;
	s_upscale_confirm_menu.nitems = 0;
	s_upscale_confirm_menu.title = "Fine textures";
	s_upscale_confirm_menu.titlegap = 70;	/* three lines of text are between them */
	s_upscale_confirm_menu.cursor = 0;

	s_upscale_start_action.generic.type = MTYPE_ACTION;
	s_upscale_start_action.generic.x = 0;
	s_upscale_start_action.generic.y = 0;
	s_upscale_start_action.generic.name = "start";
	s_upscale_start_action.generic.callback = UpscaleStartFunc;

	/* greyed with its reason, never hidden */
	if (plan.freeknown && (plan.bytes > plan.freebytes))
	{
		s_upscale_start_action.generic.flags |= QMF_GRAYED;
		Com_sprintf(s_upscale_start_reason, sizeof(s_upscale_start_reason),
			"needs %llu MB, %llu MB are free",
			(plan.bytes + mb - 1) / mb, plan.freebytes / mb);
		s_upscale_start_action.generic.statusbar = s_upscale_start_reason;
	}
	else
	{
		s_upscale_start_action.generic.flags &= ~QMF_GRAYED;
		s_upscale_start_action.generic.statusbar = "writes the files now";
	}

	s_upscale_back_action.generic.type = MTYPE_ACTION;
	s_upscale_back_action.generic.x = 0;
	s_upscale_back_action.generic.y = 10;
	s_upscale_back_action.generic.name = "back";
	s_upscale_back_action.generic.callback = UpscaleBackFunc;

	Menu_AddItem(&s_upscale_confirm_menu, (void *)&s_upscale_start_action);
	Menu_AddItem(&s_upscale_confirm_menu, (void *)&s_upscale_back_action);
	Menu_SetStatusBar(&s_upscale_confirm_menu, NULL);
	Menu_Center(&s_upscale_confirm_menu);
	Menu_AdjustCursor(&s_upscale_confirm_menu, 1);
	s_upscale_confirm_menu.draw = UpscaleConfirm_MenuDraw;
	s_upscale_confirm_menu.key = Default_MenuKey;

	M_PushMenu(&s_upscale_confirm_menu);
}

static void
UpscaleScale2xFunc(void *unused)
{
	UpscaleRun(UPSCALE_SCALE2X);
}

static void
UpscaleMetalFXFunc(void *unused)
{
	UpscaleRun(UPSCALE_METALFX);
}

/* the vt item, greyed by the selected factor and while the model downloads */
static void
UpscaleVTUpdate(void)
{
	char why[160], fetchwhy[160];
	const int factor = s_upscale_factor_list.curvalue ? 4 : 2;
	const int available = CL_UpscaleVTAvailable(factor, why, sizeof(why));
	static char said[160];
	const upscale_vt_fetch_t fetch = CL_UpscaleVTFetchState(fetchwhy, sizeof(fetchwhy));

	/* the whole reason of a download that failed, once: the help line has no room for it */
	if (fetch != UPSCALE_VT_FETCH_FAILED)
	{
		said[0] = '\0';
	}
	else if (strcmp(said, fetchwhy))
	{
		Q_strlcpy(said, fetchwhy, sizeof(said));
		Com_Printf("upscale_textures: vt: %s\n", said);
	}

	if (CL_UpscaleVTItem(available, why, fetch, s_upscale_vt_reason, sizeof(s_upscale_vt_reason)))
	{
		s_upscale_vt_action.generic.flags &= ~QMF_GRAYED;
	}
	else
	{
		s_upscale_vt_action.generic.flags |= QMF_GRAYED;
	}

	s_upscale_vt_action.generic.statusbar = s_upscale_vt_reason;
}

static void
UpscaleVTFunc(void *unused)
{
	const int factor = s_upscale_factor_list.curvalue ? 4 : 2;
	upscale_vt_facts_t facts;
	char reason[192];

	/* the model is missing: this press, and nothing else, has it fetched */
	CL_UpscaleVTFacts(factor, &facts);

	if (CL_UpscaleVTState(&facts, factor, reason, sizeof(reason)) == UPSCALE_VT_FETCH)
	{
		Com_Printf("%s", UPSCALE_SAY_VT_FETCH);

		if (!CL_UpscaleVTFetchStart(factor, reason, sizeof(reason)))
		{
			Com_Printf("upscale_textures: vt: %s\n", reason);
		}

		UpscaleVTUpdate();
		return;
	}

	UpscaleRun(UPSCALE_VT);
}

/* the backend items: as they apply here, and greyed while a run is under way */
static int s_upscale_metalfx_ok;

static void
UpscaleItemsUpdate(void)
{
	const int busy = CL_UpscaleRunning();

	UpscaleVTUpdate();

	if (busy)
	{
		s_upscale_scale2x_action.generic.flags |= QMF_GRAYED;
		s_upscale_metalfx_action.generic.flags |= QMF_GRAYED;
		s_upscale_vt_action.generic.flags |= QMF_GRAYED;
		s_upscale_scale2x_action.generic.statusbar = UPSCALE_SAY_BUSY;
		s_upscale_metalfx_action.generic.statusbar = UPSCALE_SAY_BUSY;
		s_upscale_vt_action.generic.statusbar = UPSCALE_SAY_BUSY;
		return;
	}

	s_upscale_scale2x_action.generic.flags &= ~QMF_GRAYED;
	s_upscale_scale2x_action.generic.statusbar = "makes them; keeps pixel edges";

	if (s_upscale_metalfx_ok)
	{
		s_upscale_metalfx_action.generic.flags &= ~QMF_GRAYED;
		s_upscale_metalfx_action.generic.statusbar = "makes them with Apple's scaler";
	}
	else
	{
		s_upscale_metalfx_action.generic.flags |= QMF_GRAYED;
		s_upscale_metalfx_action.generic.statusbar = "no MetalFX spatial scaler on this device";
	}
}

/* the rows as they are now: at each drawing of their page, and it reads no file */
void
M_UpscaleRowsRules(void)
{
	UpscaleItemsUpdate();
}

/* the model's download, once, from y down: its own message, with its progress if macOS reports it */
void
M_UpscaleRowsSay(int y)
{
	char text[256], why[8];

	if (CL_UpscaleVTFetchText(CL_UpscaleVTFetchState(why, sizeof(why)),
		CL_UpscaleVTFetchPercent(), text, sizeof(text)))
	{
		menurect_t in;

		Menu_Frame(&s_tex_menu, &in);
		M_WrapIn(&in, text, y, true);
	}
}

/* adds the rows to the page, from y down, as many as the platform has; the y of the last one. Their choices stay from one
   opening to the next */
int
M_UpscaleRows(int y)
{
	static const char *factor_names[] = { "2x", "4x", NULL };
	static const char *again_names[] = { "no", "yes", NULL };
	char reason[128] = "";

	s_upscale_factor_list.generic.type = MTYPE_SPINCONTROL;
	s_upscale_factor_list.generic.x = 0;
	s_upscale_factor_list.generic.y = y;
	s_upscale_factor_list.generic.name = "copy size";
	s_upscale_factor_list.generic.statusbar = "the size of the copies made below";
	s_upscale_factor_list.itemnames = factor_names;

	s_upscale_force_box.generic.type = MTYPE_SPINCONTROL;
	s_upscale_force_box.generic.x = 0;
	s_upscale_force_box.generic.y = (y += 10);
	s_upscale_force_box.generic.name = "write again";
	s_upscale_force_box.generic.statusbar = "yes: replaces the files there";
	s_upscale_force_box.itemnames = again_names;

	s_upscale_scale2x_action.generic.type = MTYPE_ACTION;
	s_upscale_scale2x_action.generic.x = 0;
	s_upscale_scale2x_action.generic.y = (y += 10);
	s_upscale_scale2x_action.generic.name = "scale2x";
	s_upscale_scale2x_action.generic.callback = UpscaleScale2xFunc;

	Menu_AddItem(&s_tex_menu, (void *)&s_upscale_factor_list);
	Menu_AddItem(&s_tex_menu, (void *)&s_upscale_force_box);
	Menu_AddItem(&s_tex_menu, (void *)&s_upscale_scale2x_action);

	s_upscale_metalfx_ok = CL_UpscaleMetalFXAvailable(reason, sizeof(reason));

	if (VidRules_Has(PLATITEM_FILESCALERS))
	{
		s_upscale_metalfx_action.generic.type = MTYPE_ACTION;
		s_upscale_metalfx_action.generic.x = 0;
		s_upscale_metalfx_action.generic.y = (y += 10);
		s_upscale_metalfx_action.generic.name = "MetalFX spatial";
		s_upscale_metalfx_action.generic.callback = UpscaleMetalFXFunc;

		s_upscale_vt_action.generic.type = MTYPE_ACTION;
		s_upscale_vt_action.generic.x = 0;
		s_upscale_vt_action.generic.y = (y += 10);
		s_upscale_vt_action.generic.name = "VideoToolbox ML";
		s_upscale_vt_action.generic.callback = UpscaleVTFunc;

		Menu_AddItem(&s_tex_menu, (void *)&s_upscale_metalfx_action);
		Menu_AddItem(&s_tex_menu, (void *)&s_upscale_vt_action);
	}

	UpscaleItemsUpdate();

	return y;
}

/*
 * MOUSE AND KEYS (TASK384), behind "mouse and keys..." of the options menu,
 * with the key layouts (TASK337 slice 3; the presets of keypreset.h). A
 * choice of one plans it (KeyPreset_Plan) and opens the confirm page, which lists every change before anything is written, a
 * screenful at a time ("earlier" and "later" move it: items, so that a
 * key, a button, the pointer and a touch all reach them). "apply" plans
 * again and writes only when the list is still the one shown; otherwise,
 * or when KeyPreset_Apply refuses, the new list is shown. The applied
 * plan is the undo, kept until the options menu closes by any road
 * (KeyPresets_Leave, its close hook) or the game directory changes.
 */
static menuframework_s s_mousekeys_menu;
static menulist_s s_mousekeys_run_box;
static menulist_s s_mousekeys_invert_box;
static menulist_s s_mousekeys_freelook_box;
static menulist_s s_mousekeys_lookstrafe_box;
static menuaction_s s_keypresets_actions[3];
static menuaction_s s_keypresets_undo_action;
static menuframework_s s_keypreset_confirm_menu;
static menuaction_s s_keypreset_earlier_action;
static menuaction_s s_keypreset_later_action;
static menuaction_s s_keypreset_apply_action;
static menuaction_s s_keypreset_back_action;
static keyplan_t s_keypreset_shown;	/* the list the player reads */
static keyplan_t s_keypreset_undo;	/* the applied one */
static char s_keypreset_undo_dir[MAX_OSPATH];
static int s_keypreset_top;	/* the first change drawn */
static const char *s_keypreset_note;

#define KEYPRESET_SAY_NO_UNDO "no layout to undo"
#define KEYPRESET_SAY_NEW_LIST "the bindings changed since the list was shown: this is the new list"
#define KEYPRESET_SAY_ALT "this replaces the button that holds +joyaltselector: " \
	"the alternate layer is out of reach until a button is bound to it again"

static const char *const keypreset_names[] =
{
	"WASD and mouse", "classic Quake II", "gamepad's own"
};

/* the undo, which a change of the game directory drops: it compares the
   bindings by text, and would put an old directory's key back */
static qboolean
KeyPresets_Undoable(void)
{
	if (s_keypreset_undo.applied && strcmp(s_keypreset_undo_dir, FS_Gamedir()))
	{
		KeyPreset_FreePlan(&s_keypreset_undo);
	}

	M_Grey(&s_keypresets_undo_action, QMF_GRAYED, !s_keypreset_undo.applied, KEYPRESET_SAY_NO_UNDO,
		"the keys as they were before it");

	return s_keypreset_undo.applied;
}

/* the options menu closes: Back, Escape, a map change, a disconnect */
static void
KeyPresets_Leave(menuframework_s *m)
{
	KeyPreset_FreePlan(&s_keypreset_shown);
	KeyPreset_FreePlan(&s_keypreset_undo);
}

/* a binding as a row says it, in max letters at most */
static const char *
KeyPreset_Text(const char *binding, int max)
{
	static char cut[128];

	if (!binding || !binding[0])
	{
		return "unbound";
	}

	if ((int)strlen(binding) <= max)
	{
		return binding;
	}

	Com_sprintf(cut, sizeof(cut), "%.*s...", max - 3, binding);
	return cut;
}

/* 1 when the list takes +joyaltselector off a button and no other has it
   then; an _ALT key does not count, for it is itself behind the selector */
static qboolean
KeyPreset_LosesAlt(const keyplan_t *p)
{
	const keychange_t *c = p->changes;	/* in key order */
	qboolean loses = false;
	int key;

	for (key = 0; key < K_JOY_FIRST_BTN_ALT; key++)
	{
		const char *then = keybindings[key];

		if ((c < p->changes + p->num) && (c->key == key))
		{
			/* the player's, or the one in effect, which may be a server's */
			loses |= (then && !strcmp(then, "+joyaltselector"))
				|| (c->was.player && !strcmp(c->was.player, "+joyaltselector"));
			then = (c++)->to;
		}

		if (then && !strcmp(then, "+joyaltselector"))
		{
			return false;
		}
	}

	return loses;
}

/* The page's first row: under the touch controls' "Con" button, which is drawn
   over the top of a menu, where the button is drawn; 16 where it is not */
static int
KeyPreset_TextTop(void)
{
	touch_draw_t list[TOUCH_MAX_DRAW];
	const float scale = SCR_GetMenuScale();
	float ppp = 1.0f;
	const int n = IN_TouchOverlay(list, TOUCH_MAX_DRAW, &ppp);
	int i, y = Q_max(16, (int)ceilf(GLimp_TopInset() / scale) + 2);

	for (i = 0; i < n; i++)
	{
		if (list[i].label && !strcmp(list[i].label, "Con"))
		{
			y = Q_max(y, (int)ceilf((list[i].r.y + list[i].r.h) * ppp / scale) + 2);
		}
	}

	return y;
}

/* The page's text from change top on: the heading, then each change as the
   key, what it does now and what it will do, as many as have room above
   the items (one at least, its binding cut until it has). Of a key a server
   holds it tells the player's own text, never the server's. Gives the
   first change that is not shown. */
static int
KeyPreset_Layout(int top, qboolean draw)
{
	const keyplan_t *p = &s_keypreset_shown;
	const int bottom = s_keypreset_confirm_menu.y - 10;
	char line[512];
	int i, y = KeyPreset_TextTop() + 18, range;	/* under the title */

	Com_sprintf(line, sizeof(line), (p->num == 1) ? "%s: %d change, none made yet" :
		p->num ? "%s: %d changes, none made yet" :
		"%s: no change to make, the keys are as it sets them",
		keypreset_names[p->preset], p->num);
	y = M_WrapLines(line, y, draw);

	if (s_keypreset_note)
	{
		y = M_WrapLines(s_keypreset_note, y, draw);
	}

	if (KeyPreset_LosesAlt(p))
	{
		y = M_WrapLines(KEYPRESET_SAY_ALT, y, draw);
	}

	/* a row for "changes 1 to 9 of 19", known once they are laid out */
	range = y;

	for (i = top, y += 16; i < p->num; i++)
	{
		const keychange_t *c = &p->changes[i];
		const char *name = (p->preset == KEYPRESET_PAD) ?
			Key_KeynumToString_Joy(c->key) : Key_KeynumToString(c->key);
		const qboolean server = c->was.server;
		int max = 120;

		do
		{
			const char *own = KeyPreset_Text(c->was.player, max);

			if (server && !strcmp(own, c->to))
			{
				Com_sprintf(line, sizeof(line), "%s: %s, given back from the server", name, own);
			}
			else
			{
				Com_sprintf(line, sizeof(line), "%s: now %s%s%s, then %s", name,
					server ? "the server's (yours: " : "", own, server ? ")" : "",
					c->to[0] ? c->to : "unbound");
			}
		}
		while ((i == top) && ((max -= 10) > 20) && (M_WrapLines(line, y, false) > bottom));

		if ((i > top) && (M_WrapLines(line, y, false) > bottom))
		{
			break;
		}

		y = M_WrapLines(line, y, draw);
	}

	if (p->num)
	{
		Com_sprintf(line, sizeof(line), "changes %d to %d of %d", top + 1, i, p->num);
		M_WrapLines(line, range, draw);
	}

	return i;
}

/* the list from its start, with note above it; the cursor on "back" */
static void
KeyPreset_Reset(const char *note)
{
	s_keypreset_top = 0;
	s_keypreset_note = note;
	s_keypreset_confirm_menu.cursor = 3;

	M_Grey(&s_keypreset_apply_action, QMF_GRAYED, !s_keypreset_shown.num, "there is no change to make",
		"writes the list; undo is one page back");
}

/* the items' place, from the bottom of the screen */
static void
KeyPresetConfirm_Layout(menuframework_s *m)
{
	m->x = viddef.width / 2;
	m->y = (int)(viddef.height / SCR_GetMenuScale()) - 56;
	m->titlegap = m->y - KeyPreset_TextTop();
}

static void
KeyPresetConfirm_MenuDraw(menuframework_s *m)
{
	const int next = KeyPreset_Layout(s_keypreset_top, true);

	M_Grey(&s_keypreset_earlier_action, QMF_GRAYED, !s_keypreset_top, "the list starts here", NULL);
	M_Grey(&s_keypreset_later_action, QMF_GRAYED, next >= s_keypreset_shown.num, "the list ends here", NULL);

	Default_MenuDraw(m);
}

/* a screenful on, or back: the earliest start whose screenful reaches this one */
static void
KeyPresetScrollFunc(void *self)
{
	const int here = s_keypreset_top, next = KeyPreset_Layout(here, false);

	if (self == &s_keypreset_later_action)
	{
		s_keypreset_top = (next < s_keypreset_shown.num) ? next : here;
		return;
	}

	while ((s_keypreset_top > 0) && (KeyPreset_Layout(s_keypreset_top - 1, false) >= here))
	{
		s_keypreset_top--;
	}
}

/* 1 when the two plans list the same changes of the same bindings */
static qboolean
KeyPreset_SamePlan(const keyplan_t *a, const keyplan_t *b)
{
	int i;

	for (i = 0; (a->num == b->num) && (i < a->num); i++)
	{
		const keychange_t *x = &a->changes[i], *y = &b->changes[i];

		if ((x->key != y->key) || strcmp(x->to, y->to) || (x->was.server != y->was.server) ||
			strcmp(x->was.player ? x->was.player : "", y->was.player ? y->was.player : ""))
		{
			return false;
		}
	}

	return a->num == b->num;
}

static void
KeyPresetApplyFunc(void *unused)
{
	static keyplan_t fresh;

	/* a guard: no press is in a server's line (Cbuf_BeginKey) */
	if (Cbuf_ExecutingServerText())
	{
		return;
	}

	/* a server, or a new game directory's config.cfg, may have bound a key since the list was drawn */
	KeyPreset_Plan(s_keypreset_shown.preset, &fresh);

	if (KeyPreset_SamePlan(&fresh, &s_keypreset_shown) && KeyPreset_Apply(&s_keypreset_shown))
	{
		KeyPreset_FreePlan(&fresh);
		KeyPreset_FreePlan(&s_keypreset_undo);
		s_keypreset_undo = s_keypreset_shown;
		memset(&s_keypreset_shown, 0, sizeof(s_keypreset_shown));
		Q_strlcpy(s_keypreset_undo_dir, FS_Gamedir(), sizeof(s_keypreset_undo_dir));
		KeyPresets_Undoable();
		M_PopMenu(false);
		return;
	}

	KeyPreset_FreePlan(&s_keypreset_shown);
	s_keypreset_shown = fresh;
	memset(&fresh, 0, sizeof(fresh));
	m_pagenumber++;	/* a finger that was down before does not confirm the new list */
	KeyPreset_Reset(KEYPRESET_SAY_NEW_LIST);
}

/* the confirm page closes: the list goes, and nothing was written */
static void
KeyPresetConfirm_Close(menuframework_s *m)
{
	KeyPreset_FreePlan(&s_keypreset_shown);
}

static void
KeyPresetItem(menuaction_s *a, int y, const char *name, void (*callback)(void *))
{
	a->generic.type = MTYPE_ACTION;
	a->generic.x = 0;
	a->generic.y = y;
	a->generic.name = name;
	a->generic.callback = callback;
}

/* a key layout is chosen: its confirm page */
static void
KeyPresetChooseFunc(void *self)
{
	menuframework_s *m = &s_keypreset_confirm_menu;

	/* a guard: no press is in a server's line (Cbuf_BeginKey) */
	if (Cbuf_ExecutingServerText())
	{
		return;
	}

	KeyPreset_Plan(((menucommon_s *)self)->localdata[0], &s_keypreset_shown);

	m->nitems = 0;
	m->layout = KeyPresetConfirm_Layout;
	m->title = "Key layout";
	Menu_Layout(m);
	KeyPresetItem(&s_keypreset_earlier_action, 0, "earlier", KeyPresetScrollFunc);
	KeyPresetItem(&s_keypreset_later_action, 10, "later", KeyPresetScrollFunc);
	KeyPresetItem(&s_keypreset_apply_action, 20, "apply", KeyPresetApplyFunc);
	KeyPresetItem(&s_keypreset_back_action, 30, "back", UpscaleBackFunc);
	s_keypreset_back_action.generic.statusbar = "writes nothing";
	Menu_AddItem(&s_keypreset_confirm_menu, (void *)&s_keypreset_earlier_action);
	Menu_AddItem(&s_keypreset_confirm_menu, (void *)&s_keypreset_later_action);
	Menu_AddItem(&s_keypreset_confirm_menu, (void *)&s_keypreset_apply_action);
	Menu_AddItem(&s_keypreset_confirm_menu, (void *)&s_keypreset_back_action);
	KeyPreset_Reset(NULL);
	m->draw = KeyPresetConfirm_MenuDraw;
	m->key = Default_MenuKey;
	m->close = KeyPresetConfirm_Close;

	M_PushMenu(m);
}

static void
KeyPresetUndoFunc(void *unused)
{
	/* a guard: no press is in a server's line (Cbuf_BeginKey) */
	if (Cbuf_ExecutingServerText())
	{
		return;
	}

	if (KeyPresets_Undoable())
	{
		KeyPreset_Undo(&s_keypreset_undo);
		KeyPresets_Undoable();
	}
}

static void
AlwaysRunFunc(void *unused)
{
	Cvar_SetValueByPlayer("cl_run", s_mousekeys_run_box.curvalue);
}

static void
InvertMouseFunc(void *unused)
{
	InvertSpeed(&s_mousekeys_invert_box, m_pitch);
}

static void
FreeLookFunc(void *unused)
{
	Cvar_SetValueByPlayer("freelook", s_mousekeys_freelook_box.curvalue);
}

static void
LookstrafeFunc(void *unused)
{
	Cvar_SetValueByPlayer("lookstrafe", s_mousekeys_lookstrafe_box.curvalue);
}

/* what the rows need, as Options_Update asks it */
static void
MouseKeys_Update(void)
{
	static const char *const connect = "connect a mouse", *const shows = "shows the changes first; undo below";
	const int devices = IN_Devices();
	const qboolean mouse = (devices & INDEV_MOUSE) != 0;
	int i;

	M_Grey(&s_mousekeys_invert_box, QMF_GRAYED, !mouse, connect, "yes: mouse forward looks down");
	M_Grey(&s_mousekeys_freelook_box, QMF_GRAYED, !mouse, connect, "the mouse looks up and down too");
	M_Grey(&s_mousekeys_lookstrafe_box, QMF_GRAYED, !mouse, connect, "sidesteps with the mouse, on mouse look");

	for (i = 0; i < 3; i++)
	{
		M_Grey(&s_keypresets_actions[i], QMF_GRAYED, (i == KEYPRESET_PAD) &&
			!(devices & (INDEV_GAMEPAD | INDEV_TOUCHSTICKS)), "connect a gamepad", shows);
	}

	KeyPresets_Undoable();
}

static void
MouseKeys_MenuDraw(menuframework_s *m)
{
	MouseKeys_Update();
	Default_MenuDraw(m);
}

static void
MouseKeys_List(menulist_s *l, int y, const char *name, void (*callback)(void *), qboolean value)
{
	static const char *yesno_names[] =
	{
		"no",
		"yes",
		NULL
	};

	l->generic.type = MTYPE_SPINCONTROL;
	l->generic.x = 0;
	l->generic.y = y;
	l->generic.name = name;
	l->generic.callback = callback;
	l->itemnames = yesno_names;
	l->curvalue = value;
}

static void
MouseKeysFunc(void *unused)
{
	menuframework_s *m = &s_mousekeys_menu;
	int i;

	m->nitems = 0;
	m->layout = Menu_LayoutColumns;
	m->title = "Mouse and keys";

	MouseKeys_List(&s_mousekeys_run_box, 0, "always run", AlwaysRunFunc, cl_run->value != 0);
	s_mousekeys_run_box.generic.statusbar = "the run key then walks";
	MouseKeys_List(&s_mousekeys_invert_box, 10, "invert look", InvertMouseFunc, m_pitch->value < 0);
	MouseKeys_List(&s_mousekeys_freelook_box, 20, "free look", FreeLookFunc, freelook->value != 0);
	MouseKeys_List(&s_mousekeys_lookstrafe_box, 30, "lookstrafe", LookstrafeFunc, lookstrafe->value != 0);
	Menu_AddItem(&s_mousekeys_menu, (void *)&s_mousekeys_run_box);
	Menu_AddItem(&s_mousekeys_menu, (void *)&s_mousekeys_invert_box);
	Menu_AddItem(&s_mousekeys_menu, (void *)&s_mousekeys_freelook_box);
	Menu_AddItem(&s_mousekeys_menu, (void *)&s_mousekeys_lookstrafe_box);

	for (i = 0; i < 3; i++)
	{
		KeyPresetItem(&s_keypresets_actions[i], 50 + i * 10, keypreset_names[i], KeyPresetChooseFunc);
		s_keypresets_actions[i].generic.localdata[0] = i;
		Menu_AddItem(&s_mousekeys_menu, (void *)&s_keypresets_actions[i]);
	}

	KeyPresetItem(&s_keypresets_undo_action, 80, "undo the layout", KeyPresetUndoFunc);
	Menu_AddItem(&s_mousekeys_menu, (void *)&s_keypresets_undo_action);
	MouseKeys_Update();
	m->cursor = 0;	/* not the row it was left on */
	Menu_Layout(m);
	m->draw = MouseKeys_MenuDraw;
	m->key = Default_MenuKey;

	M_PushMenu(m);
}

static void
Options_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = (int)(viddef.width / 2 - 8 * scale);
	m->y = viddef.height / (2 * scale) - 66;	/* under the picture */
}

static void
Options_MenuInit(void)
{
	static const char *yesno_names[] =
	{
		"no",
		"yes",
		NULL
	};

	static const char *crosshair_names[] =
	{
		"none",
		"cross",
		"dot",
		"angle",
		NULL
	};

	static const char *crosshair_color_names[] =
	{
		"white",
		"red",
		"green",
		"blue",
		"yellow",
		"cyan",
		"magenta",
		"orange",
		NULL
	};

	unsigned short int y = 0;

	s_options_menu.close = KeyPresets_Leave;
	s_options_menu.banner = "m_banner_options";
	s_options_menu.nitems = 0;
	s_options_menu.layout = Options_Layout;

	s_options_sfxvolume_slider.generic.type = MTYPE_SLIDER;
	s_options_sfxvolume_slider.generic.x = 0;
	s_options_sfxvolume_slider.generic.y = y;
	s_options_sfxvolume_slider.generic.name = "effects volume";
	s_options_sfxvolume_slider.generic.statusbar = "how loud weapons and monsters are";
	s_options_sfxvolume_slider.cvar = "s_volume";
	s_options_sfxvolume_slider.minvalue = 0.0f;
	s_options_sfxvolume_slider.maxvalue = 1.0f;
	Menu_AddItem(&s_options_menu, (void *)&s_options_sfxvolume_slider);

	s_options_oggvolume_slider.generic.type = MTYPE_SLIDER;
	s_options_oggvolume_slider.generic.x = 0;
	s_options_oggvolume_slider.generic.y = (y += 10);
	s_options_oggvolume_slider.generic.name = "music volume";
	s_options_oggvolume_slider.cvar = "ogg_volume";
	s_options_oggvolume_slider.minvalue = 0.0f;
	s_options_oggvolume_slider.maxvalue = 1.0f;
	Menu_AddItem(&s_options_menu, (void *)&s_options_oggvolume_slider);

	s_options_music_box.generic.type = MTYPE_SPINCONTROL;
	s_options_music_box.generic.x = 0;
	s_options_music_box.generic.y = (y += 10);
	s_options_music_box.generic.name = "music";
	s_options_music_box.generic.callback = MusicFunc;
	s_options_music_box.generic.statusbar = "off, or the order of the tracks";
	s_options_music_box.itemnames = s_options_music_names;
	Menu_AddItem(&s_options_menu, (void *)&s_options_music_box);

	/* what the player holds */
	s_options_keys_action.generic.type = MTYPE_ACTION;
	s_options_keys_action.generic.x = 0;
	s_options_keys_action.generic.y = (y += 20);
	s_options_keys_action.generic.name = "key bindings...";
	s_options_keys_action.generic.callback = CustomizeControlsFunc;
	Menu_AddItem(&s_options_menu, (void *)&s_options_keys_action);

	s_options_sensitivity_slider.generic.type = MTYPE_SLIDER;
	s_options_sensitivity_slider.generic.x = 0;
	s_options_sensitivity_slider.generic.y = (y += 10);
	s_options_sensitivity_slider.generic.name = "mouse and keys...";
	s_options_sensitivity_slider.generic.open = MouseKeysFunc;
	s_options_sensitivity_slider.cvar = "sensitivity";
	s_options_sensitivity_slider.minvalue = 0;
	s_options_sensitivity_slider.maxvalue = 11;
	s_options_sensitivity_slider.slidestep = 0.5f;
	Menu_AddItem(&s_options_menu, (void *)&s_options_sensitivity_slider);

	s_options_joy_slider.generic.type = MTYPE_SLIDER;
	s_options_joy_slider.generic.x = 0;
	s_options_joy_slider.generic.y = (y += 10);
	s_options_joy_slider.generic.name = "gamepad...";
	s_options_joy_slider.generic.callback = JoySpeedFunc;
	s_options_joy_slider.generic.open = CustomizeJoyFunc;
	s_options_joy_slider.cvar = "joy_sensitivity";
	s_options_joy_slider.minvalue = 0.0f;
	s_options_joy_slider.maxvalue = 8.0f;
	s_options_joy_slider.slidestep = 1.0f;
	s_options_joy_slider.printformat = "%.0f";

	s_options_joy_box.generic.type = MTYPE_SPINCONTROL;
	s_options_joy_box.generic.x = 0;
	s_options_joy_box.generic.y = y;
	s_options_joy_box.generic.name = "gamepad...";
	s_options_joy_box.generic.callback = JoyCustomFunc;
	s_options_joy_box.generic.open = CustomizeJoyFunc;
	s_options_joy_box.curvalue = 1;

	/* one row: Options_Update says which of the two stands there */
	Menu_AddItem(&s_options_menu, (void *)&s_options_joy_slider);
	Menu_AddItem(&s_options_menu, (void *)&s_options_joy_box);
	s_options_menu.nitems--;

	if (VidRules_Has(PLATITEM_TOUCH))
	{
		s_options_touch_box.generic.type = MTYPE_SPINCONTROL;
		s_options_touch_box.generic.x = 0;
		s_options_touch_box.generic.y = (y += 10);
		s_options_touch_box.generic.name = "touch controls...";
		s_options_touch_box.generic.callback = TouchControlsFunc;
		s_options_touch_box.generic.open = TouchPageFunc;
		s_options_touch_box.generic.statusbar = "no: only the buttons for the menus";
		s_options_touch_box.itemnames = yesno_names;
		Menu_AddItem(&s_options_menu, (void *)&s_options_touch_box);
	}

	s_options_crosshair_box.generic.type = MTYPE_SPINCONTROL;
	s_options_crosshair_box.generic.x = 0;
	s_options_crosshair_box.generic.y = (y += 20);
	s_options_crosshair_box.generic.name = "crosshair";
	s_options_crosshair_box.generic.callback = CrosshairFunc;
	s_options_crosshair_box.generic.statusbar = "the mark in the middle of the view";
	s_options_crosshair_box.itemnames = crosshair_names;
	Menu_AddItem(&s_options_menu, (void *)&s_options_crosshair_box);

	s_options_crosshair_color_box.generic.type = MTYPE_SPINCONTROL;
	s_options_crosshair_color_box.generic.x = 0;
	s_options_crosshair_color_box.generic.y = (y += 10);
	s_options_crosshair_color_box.generic.name = "crosshair color";
	s_options_crosshair_color_box.generic.callback = CrosshairColorFunc;
	s_options_crosshair_color_box.itemnames = crosshair_color_names;
	Menu_AddItem(&s_options_menu, (void *)&s_options_crosshair_color_box);

	s_options_defaults_action.generic.type = MTYPE_ACTION;
	s_options_defaults_action.generic.x = 0;
	s_options_defaults_action.generic.y = (y += 20);
	s_options_defaults_action.generic.callback = ControlsResetDefaultsFunc;
	Menu_AddItem(&s_options_menu, (void *)&s_options_defaults_action);

	s_options_console_action.generic.type = MTYPE_ACTION;
	s_options_console_action.generic.x = 0;
	s_options_console_action.generic.y = (y += 10);
	s_options_console_action.generic.name = "go to console";
	s_options_console_action.generic.callback = ConsoleFunc;
	s_options_console_action.generic.statusbar = "for typed commands";
	Menu_AddItem(&s_options_menu, (void *)&s_options_console_action);
	Menu_Layout(&s_options_menu);

	ControlsSetMenuItemValues();
	s_options_reset_refused = false;
	M_SetArmed(&s_options_reset_armed, 0);
	M_SetArmed(&s_options_joy_armed, 0);
	Options_Update();
}

static void
Options_MenuDraw(menuframework_s *m)
{
	Options_Update();
	Default_MenuDraw(m);
}

/* the page behind a row may have changed what the row says, with no frame between its last key and this one */
static const char *
Options_MenuKey(menuframework_s *m, int key)
{
	Options_Update();
	return Default_MenuKey(m, key);
}

static void
M_Menu_Options_f(void)
{
	Options_MenuInit();
	s_options_menu.draw = Options_MenuDraw;
	s_options_menu.key  = Options_MenuKey;

	M_PushMenu(&s_options_menu);
}

/*
 * END GAME MENU
 */

menuframework_s s_credits;

#define CREDITS_SIZE 256
static int credits_start_time;
static const char **credits;
static char *creditsIndex[CREDITS_SIZE];
static char *creditsBuffer;
static const char *idcredits[] = {
	"+QUAKE II BY ID SOFTWARE",
	"",
	"+PROGRAMMING",
	"John Carmack",
	"John Cash",
	"Brian Hook",
	"",
	"+ART",
	"Adrian Carmack",
	"Kevin Cloud",
	"Paul Steed",
	"",
	"+LEVEL DESIGN",
	"Tim Willits",
	"American McGee",
	"Christian Antkow",
	"Jennell Jaquays",
	"Brandon James",
	"",
	"+BIZ",
	"Todd Hollenshead",
	"Barrett (Bear) Alexander",
	"Donna Jackson",
	"",
	"",
	"+SPECIAL THANKS",
	"Ben Donges for beta testing",
	"",
	"",
	"",
	"",
	"",
	"",
	"+ADDITIONAL SUPPORT",
	"",
	"+LINUX PORT AND CTF",
	"Zoid Kirsch",
	"",
	"+CINEMATIC SEQUENCES",
	"Ending Cinematic by Blur Studio - ",
	"Venice, CA",
	"",
	"Environment models for Introduction",
	"Cinematic by Karl Dolgener",
	"",
	"Assistance with environment design",
	"by Cliff Iwai",
	"",
	"+SOUND EFFECTS AND MUSIC",
	"Sound Design by Soundelux Media Labs.",
	"Music Composed and Produced by",
	"Soundelux Media Labs.  Special thanks",
	"to Bill Brown, Tom Ozanich, Brian",
	"Celano, Jeff Eisner, and The Soundelux",
	"Players.",
	"",
	"\"Level Music\" by Sonic Mayhem",
	"www.sonicmayhem.com",
	"",
	"\"Quake II Theme Song\"",
	"(C) 1997 Rob Zombie. All Rights",
	"Reserved.",
	"",
	"Track 10 (\"Climb\") by Jer Sypult",
	"",
	"Voice of computers by",
	"Carly Staehlin-Taylor",
	"",
	"+THANKS TO ACTIVISION",
	"+IN PARTICULAR:",
	"",
	"John Tam",
	"Steve Rosenthal",
	"Marty Stratton",
	"Henk Hartong",
	"",
	"+PATCHES AUTHORS",
	"eliasm",
	"",
	"+YAMAGI QUAKE II BY",
	"Yamagi Burmeister",
	"Daniel Gibson",
	"Sander van Dijk",
	"Denis Pauk",
	"Bjorn Alfredsson",
	"Jaime Moreira",
	"",
	"Quake II(tm) (C)1997 Id Software, Inc.",
	"All Rights Reserved.  Distributed by",
	"Activision, Inc. under license.",
	"Quake II(tm), the Id Software name,",
	"the \"Q II\"(tm) logo and id(tm)",
	"logo are trademarks of Id Software,",
	"Inc. Activision(R) is a registered",
	"trademark of Activision, Inc. All",
	"other trademarks and trade names are",
	"properties of their respective owners.",
	NULL
};

static const char *xatcredits[] =
{
	"+QUAKE II MISSION PACK: THE RECKONING",
	"+BY",
	"+XATRIX ENTERTAINMENT, INC.",
	"",
	"+DESIGN AND DIRECTION",
	"Drew Markham",
	"",
	"+PRODUCED BY",
	"Greg Goodrich",
	"",
	"+PROGRAMMING",
	"Rafael Paiz",
	"",
	"+LEVEL DESIGN / ADDITIONAL GAME DESIGN",
	"Alex Mayberry",
	"",
	"+LEVEL DESIGN",
	"Mal Blackwell",
	"Dan Koppel",
	"",
	"+ART DIRECTION",
	"Michael \"Maxx\" Kaufman",
	"",
	"+COMPUTER GRAPHICS SUPERVISOR AND",
	"+CHARACTER ANIMATION DIRECTION",
	"Barry Dempsey",
	"",
	"+SENIOR ANIMATOR AND MODELER",
	"Jason Hoover",
	"",
	"+CHARACTER ANIMATION AND",
	"+MOTION CAPTURE SPECIALIST",
	"Amit Doron",
	"",
	"+ART",
	"Claire Praderie-Markham",
	"Viktor Antonov",
	"Corky Lehmkuhl",
	"",
	"+INTRODUCTION ANIMATION",
	"Dominique Drozdz",
	"",
	"+ADDITIONAL LEVEL DESIGN",
	"Aaron Barber",
	"Rhett Baldwin",
	"",
	"+3D CHARACTER ANIMATION TOOLS",
	"Gerry Tyra, SA Technology",
	"",
	"+ADDITIONAL EDITOR TOOL PROGRAMMING",
	"Robert Duffy",
	"",
	"+ADDITIONAL PROGRAMMING",
	"Ryan Feltrin",
	"",
	"+PRODUCTION COORDINATOR",
	"Victoria Sylvester",
	"",
	"+SOUND DESIGN",
	"Gary Bradfield",
	"",
	"+MUSIC BY",
	"Sonic Mayhem",
	"",
	"",
	"",
	"+SPECIAL THANKS",
	"+TO",
	"+OUR FRIENDS AT ID SOFTWARE",
	"",
	"John Carmack",
	"John Cash",
	"Brian Hook",
	"Adrian Carmack",
	"Kevin Cloud",
	"Paul Steed",
	"Tim Willits",
	"Christian Antkow",
	"Jennell Jaquays",
	"Brandon James",
	"Todd Hollenshead",
	"Barrett (Bear) Alexander",
	"Zoid Kirsch",
	"Donna Jackson",
	"",
	"",
	"",
	"+THANKS TO ACTIVISION",
	"+IN PARTICULAR:",
	"",
	"Marty Stratton",
	"Henk \"The Original Ripper\" Hartong",
	"Kevin Kraff",
	"Jamey Gottlieb",
	"Chris Hepburn",
	"",
	"+AND THE GAME TESTERS",
	"",
	"Tim Vanlaw",
	"Doug Jacobs",
	"Steven Rosenthal",
	"David Baker",
	"Chris Campbell",
	"Aaron Casillas",
	"Steve Elwell",
	"Derek Johnstone",
	"Igor Krinitskiy",
	"Samantha Lee",
	"Michael Spann",
	"Chris Toft",
	"Juan Valdes",
	"",
	"+THANKS TO INTERGRAPH COMPUTER SYSTEMS",
	"+IN PARTICULAR:",
	"",
	"Michael T. Nicolaou",
	"",
	"",
	"Quake II Mission Pack: The Reckoning",
	"(tm) (C)1998 Id Software, Inc. All",
	"Rights Reserved. Developed by Xatrix",
	"Entertainment, Inc. for Id Software,",
	"Inc. Distributed by Activision Inc.",
	"under license. Quake(R) is a",
	"registered trademark of Id Software,",
	"Inc. Quake II Mission Pack: The",
	"Reckoning(tm), Quake II(tm), the Id",
	"Software name, the \"Q II\"(tm) logo",
	"and id(tm) logo are trademarks of Id",
	"Software, Inc. Activision(R) is a",
	"registered trademark of Activision,",
	"Inc. Xatrix(R) is a registered",
	"trademark of Xatrix Entertainment,",
	"Inc. All other trademarks and trade",
	"names are properties of their",
	"respective owners.",
	NULL
};

static const char *roguecredits[] =
{
	"+QUAKE II MISSION PACK 2: GROUND ZERO",
	"+BY",
	"+ROGUE ENTERTAINMENT, INC.",
	"",
	"+PRODUCED BY",
	"Jim Molinets",
	"",
	"+PROGRAMMING",
	"Peter Mack",
	"Patrick Magruder",
	"",
	"+LEVEL DESIGN",
	"Jim Molinets",
	"Cameron Lamprecht",
	"Berenger Fish",
	"Robert Selitto",
	"Steve Tietze",
	"Steve Thoms",
	"",
	"+ART DIRECTION",
	"Rich Fleider",
	"",
	"+ART",
	"Rich Fleider",
	"Steve Maines",
	"Won Choi",
	"",
	"+ANIMATION SEQUENCES",
	"Creat Studios",
	"Steve Maines",
	"",
	"+ADDITIONAL LEVEL DESIGN",
	"Rich Fleider",
	"Steve Maines",
	"Peter Mack",
	"",
	"+SOUND",
	"James Grunke",
	"",
	"+GROUND ZERO THEME",
	"+AND",
	"+MUSIC BY",
	"Sonic Mayhem",
	"",
	"+VWEP MODELS",
	"Brent \"Hentai\" Dill",
	"",
	"",
	"",
	"+SPECIAL THANKS",
	"+TO",
	"+OUR FRIENDS AT ID SOFTWARE",
	"",
	"John Carmack",
	"John Cash",
	"Brian Hook",
	"Adrian Carmack",
	"Kevin Cloud",
	"Paul Steed",
	"Tim Willits",
	"Christian Antkow",
	"Jennell Jaquays",
	"Brandon James",
	"Todd Hollenshead",
	"Barrett (Bear) Alexander",
	"Katherine Anna Kang",
	"Donna Jackson",
	"Zoid Kirsch",
	"",
	"",
	"",
	"+THANKS TO ACTIVISION",
	"+IN PARTICULAR:",
	"",
	"Marty Stratton",
	"Henk Hartong",
	"Mitch Lasky",
	"Steve Rosenthal",
	"Steve Elwell",
	"",
	"+AND THE GAME TESTERS",
	"",
	"The Ranger Clan",
	"Zoid Kirsch",
	"Nihilistic Software",
	"Robert Duffy",
	"",
	"And Countless Others",
	"",
	"",
	"",
	"Quake II Mission Pack 2: Ground Zero",
	"(tm) (C)1998 Id Software, Inc. All",
	"Rights Reserved. Developed by Rogue",
	"Entertainment, Inc. for Id Software,",
	"Inc. Distributed by Activision Inc.",
	"under license. Quake(R) is a",
	"registered trademark of Id Software,",
	"Inc. Quake II Mission Pack 2: Ground",
	"Zero(tm), Quake II(tm), the Id",
	"Software name, the \"Q II\"(tm) logo",
	"and id(tm) logo are trademarks of Id",
	"Software, Inc. Activision(R) is a",
	"registered trademark of Activision,",
	"Inc. Rogue(R) is a registered",
	"trademark of Rogue Entertainment,",
	"Inc. All other trademarks and trade",
	"names are properties of their",
	"respective owners.",
	NULL
};

static void
M_Credits_Draw(menuframework_s *m)
{
	int i, y;
	float scale = SCR_GetMenuScale();
	const int top = GLimp_TopInset();
	/* a line slides over the edge of a window, and never into a camera, the corners or the home bar (FIX578) */
	const qboolean low = VidRules_Platform() == VIDPLAT_IOS, high = low || top > 0;

	/* draw the credits */
	for (
		i = 0,
		y = (int)(viddef.height / scale - ((cls.realtime - credits_start_time) / 40.0F));
		credits[i] && y < viddef.height / scale;
		y += 10, i++
		)
	{
		int j, stringoffset = 0;
		int bold = false;

		if ((y <= -8) || (high && (int)(y * scale) < top) || (low && (y + 8) * scale > viddef.height))
		{
			continue;
		}

		if (credits[i][0] == '+')
		{
			bold = true;
			stringoffset = 1;
		}
		else
		{
			bold = false;
			stringoffset = 0;
		}

		for (j = 0; credits[i][j + stringoffset]; j++)
		{
			int x;

			x = (viddef.width / scale- (int)strlen(credits[i]) * 8 - stringoffset *
				 8) / 2 + (j + stringoffset) * 8;

			if (bold)
			{
				Draw_CharScaled(x * scale, y * scale, credits[i][j + stringoffset] + 128, scale);
			}

			else
			{
				Draw_CharScaled(x * scale, y * scale, credits[i][j + stringoffset], scale);
			}
		}
	}

	if (y < 0)
	{
		credits_start_time = cls.realtime;
	}
}

static void
M_Credits_Close(menuframework_s *m)
{
	if (creditsBuffer)
	{
		FS_FreeFile(creditsBuffer);
		creditsBuffer = NULL;
	}
}

static const char *
M_Credits_Key(menuframework_s *m, int key)
{
	key = Key_GetMenuKey(key);

	if (key == K_ESCAPE)
	{
		M_PopMenu(false);
	}

	return NULL;
}

static void
M_Menu_Credits_f(void)
{
	int count;
	char *p;

	creditsBuffer = NULL;
	count = FS_LoadFile("credits", (void **)&creditsBuffer);

	if (count != -1)
	{
		int n;
		p = creditsBuffer;

		// CREDITS_SIZE - 1 - last pointer should be NULL
		for (n = 0; n < CREDITS_SIZE - 1; n++)
		{
			creditsIndex[n] = p;

			while (*p != '\r' && *p != '\n')
			{
				p++;

				if (--count == 0)
				{
					break;
				}
			}

			if (*p == '\r')
			{
				*p++ = 0;

				if (--count == 0)
				{
					break;
				}
			}

			*p++ = 0;

			if (--count == 0)
			{
				// no credits any more
				// move one step futher for set NULL
				n ++;
				break;
			}
		}

		creditsIndex[n] = 0;
		credits = (const char **)creditsIndex;
	}
	else
	{
		if (M_IsGame("xatrix")) /* Xatrix - The Reckoning */
		{
			credits = xatcredits;
		}

		else if (M_IsGame("rogue")) /* Rogue - Ground Zero */
		{
			credits = roguecredits;
		}

		else
		{
			credits = idcredits;
		}
	}

	credits_start_time = cls.realtime;

	s_credits.draw  = M_Credits_Draw;
	s_credits.key   = M_Credits_Key;
	s_credits.close = M_Credits_Close;

	M_PushMenu(&s_credits);
}

/*
 * MODS MENU
 */

#define MODS_MAX_DISPNAMELEN 15

static menuframework_s s_mods_menu;
static menulist_s s_mods_list;
static menuaction_s s_mods_apply_action;
static char mods_statusbar[64];

static strlist_t modnames;
static strlist_t moddispnames;

static void
Mods_NamesFinish(void)
{
	StrList_Free(&modnames);
	StrList_Free(&moddispnames);

	s_mods_list.itemnames = NULL;
}

/* create array of bracketed display names from folder names - TG626 */
static strlist_t
Mods_DisplayNamesInit(const strlist_t *mods)
{
	strlist_t list;
	int i;

	StrList_Init(&list, 0);

	for (i = 0; i < mods->num; i++)
	{
		const char *m;
		char dispname[MODS_MAX_DISPNAMELEN + 3];
		int len;

		strcpy(dispname, "[");

		m = mods->data[i];
		len = strlen(m);

		if (len <= MODS_MAX_DISPNAMELEN)
		{
			int j;

			strcat(dispname, m);

			for (j = 0; j < (MODS_MAX_DISPNAMELEN - len); j++)
			{
				strcat(dispname, " ");
			}
		}
		else
		{
			strncat(dispname, m, MODS_MAX_DISPNAMELEN - 3);
			strcat(dispname, "...");
		}

		strcat(dispname, "]");

		StrList_Append(&list, dispname);
	}

	return list;
}

static void
Mods_NamesInit(void)
{
	/* initialize list of mods once, reuse it afterwards */
	if (!modnames.num)
	{
		modnames = FS_ListMods();
		moddispnames = Mods_DisplayNamesInit(&modnames);

		StrList_Compress(&modnames);
		StrList_Compress(&moddispnames);
	}
}

static void
ModsListFunc(void *unused)
{
	/* 40 letters, as wide as a menu is */
	static const char needs_library[] = "needs a game library this download lacks";
	const char *m, *sb;
	int i;

	i = s_mods_list.curvalue;

	if ((i < 0) || (i >= modnames.num))
	{
		strcpy(mods_statusbar, "(invalid)");
		return;
	}

	m = modnames.data[i];
	M_Grey(&s_mods_apply_action, QMF_GRAYED, FS_ModNeedsLibrary(m), needs_library, NULL);

	if (s_mods_apply_action.generic.flags & QMF_GRAYED)
	{
		sb = needs_library;
	}
	else if (!strcmp(BASEDIRNAME, m))
	{
		sb = "Quake II";
	}
	else if (!strcmp("ctf", m))
	{
		sb = "Quake II Capture The Flag";
	}
	else if (!strcmp("rogue", m))
	{
		sb = "Quake II Mission Pack: Ground Zero";
	}
	else if (!strcmp("xatrix", m))
	{
		sb = "Quake II Mission Pack: The Reckoning";
	}
	else
	{
		sb = "";
	}

	strcpy(mods_statusbar, sb);
}

static void
ModsApplyActionFunc(void *unused)
{
	int i = s_mods_list.curvalue;

	if ((i < 0) || (i >= modnames.num))
	{
		return;
	}

	if (M_IsGame(modnames.data[i]) || FS_ModNeedsLibrary(modnames.data[i]))
	{
		return;
	}

	if (!M_NameFitsCommand(modnames.data[i]))
	{
		return;
	}

	if (Com_ServerState())
	{
		// equivalent to "killserver" cmd, but avoids cvar latching below
		SV_Shutdown("Server is changing games.\n", false);
		NET_Config(false);
	}

	// called via command buffer so that any running server has time to shutdown
	Cbuf_AddText(va("game %s\n", modnames.data[i]));

	// start the demo cycle in the new game directory
	menu_startdemoloop = true;

	M_ForceMenuOff();
}

static int
Mods_CurrentModIndex(void)
{
	int m;

	for (m = 0; m < modnames.num; m++)
	{
		if (M_IsGame(modnames.data[m]))
		{
			return m;
		}
	}

	return 0;
}

static void
Mods_MenuInit(void)
{
	int x = 0, y = 0;

	Mods_NamesInit();

	s_mods_menu.x = viddef.width * 0.50;
	s_mods_menu.nitems = 0;
	s_mods_menu.title = "Mods";

	s_mods_list.generic.type = MTYPE_SPINCONTROL;
	s_mods_list.generic.name = "mod";
	s_mods_list.generic.x = x;
	s_mods_list.generic.y = y;
	s_mods_list.generic.callback = ModsListFunc;
	s_mods_list.itemnames = (const char **)moddispnames.data;
	s_mods_list.curvalue = Mods_CurrentModIndex();

	y += 20;

	s_mods_apply_action.generic.type = MTYPE_ACTION;
	s_mods_apply_action.generic.name = "apply";
	s_mods_apply_action.generic.x = x;
	s_mods_apply_action.generic.y = y;
	s_mods_apply_action.generic.callback = ModsApplyActionFunc;

	Menu_AddItem(&s_mods_menu, (void *)&s_mods_list);
	Menu_AddItem(&s_mods_menu, (void *)&s_mods_apply_action);

	Menu_Center(&s_mods_menu);

	/* set the original mods statusbar */
	ModsListFunc(0);
	Menu_SetStatusBar(&s_mods_menu, mods_statusbar);
}

static void
M_Menu_Mods_f(void)
{
	Mods_MenuInit();
	s_mods_menu.draw = Default_MenuDraw;
	s_mods_menu.key  = Default_MenuKey;

	M_PushMenu(&s_mods_menu);
}

/*
 * GAME MENU
 */

static int m_game_cursor;

static menuframework_s s_game_menu;
static menuaction_s s_easy_game_action;
static menuaction_s s_medium_game_action;
static menuaction_s s_hard_game_action;
static menuaction_s s_hardp_game_action;
static menuaction_s s_load_game_action;
static menuaction_s s_save_game_action;
static menuaction_s s_credits_action;
static menuaction_s s_mods_action;
static menuseparator_s s_blankline;

static void
StartGame(void)
{
	if (cls.state != ca_disconnected && cls.state != ca_uninitialized)
	{
		CL_Disconnect();
	}

	/* disable updates and start the cinematic going */
	cl.servercount = -1;
	M_ForceMenuOff();
	Cvar_SetValueByPlayer("deathmatch", 0);
	Cvar_SetValueByPlayer("coop", 0);

	Cbuf_AddText("loading ; killserver ; wait ; newgame\n");
	cls.key_dest = key_game;
}

static void
EasyGameFunc(void *data)
{
	Cvar_ForceSetByPlayer("skill", "0");
	StartGame();
}

static void
MediumGameFunc(void *data)
{
	Cvar_ForceSetByPlayer("skill", "1");
	StartGame();
}

static void
HardGameFunc(void *data)
{
	Cvar_ForceSetByPlayer("skill", "2");
	StartGame();
}

static void
HardpGameFunc(void *data)
{
	Cvar_ForceSetByPlayer("skill", "3");
	StartGame();
}

static void
LoadGameFunc(void *unused)
{
	M_Menu_LoadGame_f();
}

static void
SaveGameFunc(void *unused)
{
	M_Menu_SaveGame_f();
}

static void
CreditsFunc(void *unused)
{
	M_Menu_Credits_f();
}

static void
ModsFunc(void *unused)
{
	M_Menu_Mods_f();
}

static void
Game_MenuInit(void)
{
	Mods_NamesInit();

	s_game_menu.x = (int)(viddef.width * 0.50f);
	s_game_menu.nitems = 0;
	s_game_menu.banner = "m_banner_game";

	s_easy_game_action.generic.type = MTYPE_ACTION;
	s_easy_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_easy_game_action.generic.x = 0;
	s_easy_game_action.generic.y = 0;
	s_easy_game_action.generic.name = "easy";
	s_easy_game_action.generic.callback = EasyGameFunc;

	s_medium_game_action.generic.type = MTYPE_ACTION;
	s_medium_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_medium_game_action.generic.x = 0;
	s_medium_game_action.generic.y = 10;
	s_medium_game_action.generic.name = "medium";
	s_medium_game_action.generic.callback = MediumGameFunc;

	s_hard_game_action.generic.type = MTYPE_ACTION;
	s_hard_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_hard_game_action.generic.x = 0;
	s_hard_game_action.generic.y = 20;
	s_hard_game_action.generic.name = "hard";
	s_hard_game_action.generic.callback = HardGameFunc;

	s_hardp_game_action.generic.type = MTYPE_ACTION;
	s_hardp_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_hardp_game_action.generic.x = 0;
	s_hardp_game_action.generic.y = 30;
	s_hardp_game_action.generic.name = "hard+";
	s_hardp_game_action.generic.callback = HardpGameFunc;

	s_blankline.generic.type = MTYPE_SEPARATOR;

	s_load_game_action.generic.type = MTYPE_ACTION;
	s_load_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_load_game_action.generic.x = 0;
	s_load_game_action.generic.y = 50;
	s_load_game_action.generic.name = "load game...";
	s_load_game_action.generic.callback = LoadGameFunc;

	s_save_game_action.generic.type = MTYPE_ACTION;
	s_save_game_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_save_game_action.generic.x = 0;
	s_save_game_action.generic.y = 60;
	s_save_game_action.generic.name = "save game...";
	s_save_game_action.generic.callback = SaveGameFunc;

	s_credits_action.generic.type = MTYPE_ACTION;
	s_credits_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_credits_action.generic.x = 0;
	s_credits_action.generic.y = 70;
	s_credits_action.generic.name = "credits...";
	s_credits_action.generic.callback = CreditsFunc;

	Menu_AddItem(&s_game_menu, (void *)&s_easy_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_medium_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_hard_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_hardp_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_blankline);
	Menu_AddItem(&s_game_menu, (void *)&s_load_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_save_game_action);
	Menu_AddItem(&s_game_menu, (void *)&s_credits_action);

	if(modnames.num > 1)
	{
		s_mods_action.generic.type = MTYPE_ACTION;
		s_mods_action.generic.flags = QMF_LEFT_JUSTIFY;
		s_mods_action.generic.x = 0;
		s_mods_action.generic.y = 90;
		s_mods_action.generic.name = "mods...";
		s_mods_action.generic.callback = ModsFunc;

		Menu_AddItem(&s_game_menu, (void *)&s_blankline);
		Menu_AddItem(&s_game_menu, (void *)&s_mods_action);
	}

	Menu_Center(&s_game_menu);
}

static void
M_Menu_Game_f(void)
{
	Game_MenuInit();
	s_game_menu.draw = Default_MenuDraw;
	s_game_menu.key  = Default_MenuKey;

	M_PushMenu(&s_game_menu);
	m_game_cursor = 1;
}


/*
 * LOADGAME MENU
 */

#define MAX_SAVESLOTS 14
#define MAX_SAVEPAGES 4

static char m_quicksavestring[SAVE_COMMENT_CHARS];
static savestate_t m_quicksavestate;

static char m_savestrings[MAX_SAVESLOTS][SAVE_COMMENT_CHARS];
static savestate_t m_savestates[MAX_SAVESLOTS];

static int m_loadsave_page;
static char m_loadsave_statusbar[32];
static char m_loadsave_dir[MAX_OSPATH];	/* FS_Gamedir() as the names were read */
static char m_loadsave_shown[MAX_OSPATH];	/* and as a frame last showed them; until one has, as the engine started */

static menuframework_s s_loadgame_menu;
static menuaction_s s_loadgame_actions[MAX_SAVESLOTS + 1]; // One for quick

static menuframework_s s_savegame_menu;
static menuaction_s s_savegame_actions[MAX_SAVESLOTS + 1]; // One for quick

/* DELETE SAVEGAME */

static qboolean menukeyitem_delete = false;

/*
 * The menu that read the list of saves last. Both show one list and one
 * page, but each has the slots of its own: where the other menu was open
 * above, this one builds itself again before it takes a key.
 */
static const menuframework_s *m_loadsave_owner;

static void LoadSave_MenuDraw(menuframework_s *m);
static const char *LoadSave_MenuKey(menuframework_s *m, int key);

/*
 * Forgets an open question, with its text: the answer is the next key of
 * the menu it was asked in, or there is none. Both menus share the flag,
 * so both are reset; called when either is opened, and as their close hook.
 */
static void
LoadSave_DropQuestion(menuframework_s *m)
{
	(void)m;

	M_SetArmed(&menukeyitem_delete, false);
	Menu_SetStatusBar(&s_loadgame_menu, m_loadsave_statusbar);
	Menu_SetStatusBar(&s_savegame_menu, m_loadsave_statusbar);
}

static void
PromptDeleteSaveFunc(menuframework_s *m)
{
	const menucommon_s *item = Menu_ItemAtCursor(m);
	if (item == NULL || item->type != MTYPE_ACTION)
	{
		return;
	}

	if (item->localdata[0] == -1)
	{
		if (m_quicksavestate != SAVE_EMPTY)
		{
			M_SetArmed(&menukeyitem_delete, true);
		}
	}
	else
	{
		if (m_savestates[item->localdata[0] - m_loadsave_page * MAX_SAVESLOTS] != SAVE_EMPTY)
		{
			M_SetArmed(&menukeyitem_delete, true);
		}
	}

	if (menukeyitem_delete)
	{
		Menu_SetStatusBar( m, "are you sure you want to delete? y\\n" );
	}
}

static qboolean
ExecDeleteSaveFunc(menuframework_s *m, int menu_key)
{
	menucommon_s *item = Menu_ItemAtCursor(m);
	M_SetArmed(&menukeyitem_delete, false);

	if (menu_key == K_ENTER || menu_key == 'y' || menu_key == 'Y')
	{
		char name[MAX_OSPATH] = {0};
		if (item->localdata[0] == -1)	// quicksave
		{
			Q_strlcpy(name, "quick", sizeof(name));
		}
		else
		{
			Com_sprintf(name, sizeof(name), "save%d", item->localdata[0]);
		}
		SV_DeleteSave(name);
		return true;
	}
	Menu_SetStatusBar( m, m_loadsave_statusbar );
	return false;
}

static void
Create_Savestrings(void)
{
	int i;
	char tmp[SAVE_COMMENT_CHARS];

	Q_strlcpy(m_loadsave_dir, FS_Gamedir(), sizeof(m_loadsave_dir));

	// The quicksave slot...
	m_quicksavestate = SV_SaveSlotState("quick", tmp);

	if (m_quicksavestate != SAVE_GOOD)
	{
		Com_sprintf(m_quicksavestring, sizeof(m_quicksavestring), "QUICKSAVE %s", tmp);
	}
	else if (strlen(tmp) > 12)
	{
		/* Horrible hack to construct a nice looking 'QUICKSAVE Level Name'
		   comment string matching the 'ENTERING Level Name' comment string
		   of autosaves. The comment field is in format 'HH:MM mm:dd  Level
		   Name'. Remove the date (the first 13) characters and replace it
		   with 'QUICKSAVE'. */
		Com_sprintf(m_quicksavestring, sizeof(m_quicksavestring), "QUICKSAVE %s", tmp + 13);
	}
	else
	{
		Q_strlcpy(m_quicksavestring, tmp, sizeof(m_quicksavestring));
	}

	// ... and everything else.
	for (i = 0; i < MAX_SAVESLOTS; i++)
	{
		char slot[16];

		Com_sprintf(slot, sizeof(slot), "save%i", m_loadsave_page * MAX_SAVESLOTS + i);
		m_savestates[i] = SV_SaveSlotState(slot, m_savestrings[i]);
	}
}

static void
LoadSave_AdjustPage(int dir)
{
	int i;

	m_loadsave_page += dir;
	m_pagenumber++;

	if (m_loadsave_page >= MAX_SAVEPAGES)
	{
		m_loadsave_page = 0;
	}
	else if (m_loadsave_page < 0)
	{
		m_loadsave_page = MAX_SAVEPAGES - 1;
	}

	strcpy(m_loadsave_statusbar, "pages: ");

	for (i = 0; i < MAX_SAVEPAGES; i++)
	{
		char *str;
		str = va("%c%d%c",
				i == m_loadsave_page ? '[' : ' ',
				i + 1,
				i == m_loadsave_page ? ']' : ' ');

		if (strlen(m_loadsave_statusbar) + strlen(str) >=
			sizeof(m_loadsave_statusbar))
		{
			break;
		}

		Q_strlcat(m_loadsave_statusbar, str, sizeof(m_loadsave_statusbar));
	}
}

static void
LoadGameCallback(void *self)
{
	menuaction_s *a = (menuaction_s *)self;

	if (a->generic.localdata[0] == -1)
	{
		Cbuf_AddText("load quick\n");
	}
	else
	{
		Cbuf_AddText(va("load save%i\n", a->generic.localdata[0]));
	}

	M_ForceMenuOff();
}

static void
LoadGame_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = viddef.width / 2 - (120 * scale);
	m->y = viddef.height / (2 * scale) - 58;
}

static void
LoadGame_MenuInit(void)
{
	int i;

	s_loadgame_menu.banner = "m_banner_load_game";
	s_loadgame_menu.nitems = 0;
	s_loadgame_menu.layout = LoadGame_Layout;

	m_loadsave_owner = &s_loadgame_menu;
	Create_Savestrings();

	// The quicksave slot...
	s_loadgame_actions[0].generic.type = MTYPE_ACTION;
	s_loadgame_actions[0].generic.name = m_quicksavestring;
	s_loadgame_actions[0].generic.x = 0;
	s_loadgame_actions[0].generic.y = 0;
	s_loadgame_actions[0].generic.localdata[0] = -1;
	s_loadgame_actions[0].generic.flags = QMF_LEFT_JUSTIFY;

	if (m_quicksavestate == SAVE_DAMAGED)
	{
		s_loadgame_actions[0].generic.flags |= QMF_GRAYED;
	}

	if (m_quicksavestate == SAVE_EMPTY)
	{
		s_loadgame_actions[0].generic.callback = NULL;
	}
	else
	{
		s_loadgame_actions[0].generic.callback = LoadGameCallback;
	}

	Menu_AddItem(&s_loadgame_menu, &s_loadgame_actions[0]);

	// ...and everything else.
	for (i = 0; i < MAX_SAVESLOTS; i++)
	{
		s_loadgame_actions[i + 1].generic.type = MTYPE_ACTION;
		s_loadgame_actions[i + 1].generic.name = m_savestrings[i];
		s_loadgame_actions[i + 1].generic.x = 0;
		s_loadgame_actions[i + 1].generic.y = i * 10 + 20;
		s_loadgame_actions[i + 1].generic.localdata[0] = i + m_loadsave_page * MAX_SAVESLOTS;
		s_loadgame_actions[i + 1].generic.flags = QMF_LEFT_JUSTIFY;

		if (m_savestates[i] == SAVE_DAMAGED)
		{
			s_loadgame_actions[i + 1].generic.flags |= QMF_GRAYED;
		}

		if (m_savestates[i] == SAVE_EMPTY)
		{
			s_loadgame_actions[i + 1].generic.callback = NULL;
		}
		else
		{
			s_loadgame_actions[i + 1].generic.callback = LoadGameCallback;
		}

		Menu_AddItem(&s_loadgame_menu, &s_loadgame_actions[i + 1]);
	}

	Menu_Layout(&s_loadgame_menu);
	Menu_SetStatusBar(&s_loadgame_menu, m_loadsave_statusbar);
}

static const char *
LoadGame_MenuKey(menuframework_s *m, int key)
{
	int menu_key = Key_GetMenuKey(key);

	if (menukeyitem_delete)
	{
		if (ExecDeleteSaveFunc(m, menu_key))
		{
			LoadGame_MenuInit();
		}
		return menu_move_sound;
	}

	switch (menu_key)
	{
	case K_UPARROW:
		if (m->cursor == 0)
		{
			LoadSave_AdjustPage(-1);
			LoadGame_MenuInit();
		}
		break;

	case K_DOWNARROW:
		if (m->cursor == m->nitems - 1)
		{
			LoadSave_AdjustPage(1);
			LoadGame_MenuInit();
		}
		break;

	case K_LEFTARROW:
		LoadSave_AdjustPage(-1);
		LoadGame_MenuInit();
		return menu_move_sound;

	case K_RIGHTARROW:
		LoadSave_AdjustPage(1);
		LoadGame_MenuInit();
		return menu_move_sound;

	case K_DEL:
	case K_BACKSPACE:
		PromptDeleteSaveFunc(m);
		return menu_move_sound;

	default:
		s_savegame_menu.cursor = s_loadgame_menu.cursor;
		break;
	}

	return Default_MenuKey(m, key);
}

static void
M_Menu_LoadGame_f(void)
{
	LoadSave_DropQuestion(NULL);
	LoadSave_AdjustPage(0);
	LoadGame_MenuInit();
	s_loadgame_menu.draw = LoadSave_MenuDraw;
	s_loadgame_menu.key  = LoadSave_MenuKey;
	s_loadgame_menu.close = LoadSave_DropQuestion;

	M_PushMenu(&s_loadgame_menu);
}

/*
 * SAVEGAME MENU
 */

static void
SaveGameCallback(void *self)
{
	menuaction_s *a = (menuaction_s *)self;

	if (a->generic.localdata[0] == -1)
	{
		Menu_StartPopup(&m_popup,
			"This slot is reserved for\n"
			"quicksaving, so please select\n"
			"another one.",
			2000);
		Menu_DrawPopup(320, 240, &m_popup);
		return;
	}

	if (a->generic.localdata[0] == 0)
	{
		Menu_StartPopup(&m_popup,
			"This slot is reserved for\n"
			"autosaving, so please select\n"
			"another one.",
			2000);
		Menu_DrawPopup(320, 240, &m_popup);
		return;
	}

	Cbuf_AddText(va("save save%i\n", a->generic.localdata[0]));
	M_ForceMenuOff();
}

static void
SaveGame_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = viddef.width / 2 - (120 * scale);
	m->y = viddef.height / (2 * scale) - 58;
}

static void
SaveGame_MenuInit(void)
{
	int i;

	s_savegame_menu.banner = "m_banner_save_game";
	s_savegame_menu.nitems = 0;
	s_savegame_menu.layout = SaveGame_Layout;

	m_loadsave_owner = &s_savegame_menu;
	Create_Savestrings();

	// The quicksave slot...
	s_savegame_actions[0].generic.type = MTYPE_ACTION;
	s_savegame_actions[0].generic.name = m_quicksavestring;
	s_savegame_actions[0].generic.x = 0;
	s_savegame_actions[0].generic.y = 0;
	s_savegame_actions[0].generic.localdata[0] = -1;
	s_savegame_actions[0].generic.flags = QMF_LEFT_JUSTIFY;
	s_savegame_actions[0].generic.callback = SaveGameCallback;

	Menu_AddItem(&s_savegame_menu, &s_savegame_actions[0]);

	// ...and everything else.
	for (i = 0; i < MAX_SAVESLOTS; i++)
	{
		s_savegame_actions[i + 1].generic.type = MTYPE_ACTION;
		s_savegame_actions[i + 1].generic.name = m_savestrings[i];
		s_savegame_actions[i + 1].generic.x = 0;
		s_savegame_actions[i + 1].generic.y = i * 10 + 20;
		s_savegame_actions[i + 1].generic.localdata[0] = i + m_loadsave_page * MAX_SAVESLOTS;
		s_savegame_actions[i + 1].generic.flags = QMF_LEFT_JUSTIFY;
		s_savegame_actions[i + 1].generic.callback = SaveGameCallback;

		Menu_AddItem(&s_savegame_menu, &s_savegame_actions[i + 1]);
	}

	Menu_Layout(&s_savegame_menu);

	Menu_SetStatusBar(&s_savegame_menu, m_loadsave_statusbar);
}

static const char *
SaveGame_MenuKey(menuframework_s *m, int key)
{
	int menu_key = Key_GetMenuKey(key);

	if (Menu_PopupActive(&m_popup))
	{
		Menu_ClosePopup(&m_popup);
		return NULL;
	}

	if (menukeyitem_delete)
	{
		if (ExecDeleteSaveFunc(m, menu_key))
		{
			SaveGame_MenuInit();
		}
		return menu_move_sound;
	}

	switch (menu_key)
	{
	case K_UPARROW:
		if (m->cursor == 0)
		{
			LoadSave_AdjustPage(-1);
			SaveGame_MenuInit();
		}
		break;

	case K_DOWNARROW:
		if (m->cursor == m->nitems - 1)
		{
			LoadSave_AdjustPage(1);
			SaveGame_MenuInit();
		}
		break;

	case K_LEFTARROW:
		LoadSave_AdjustPage(-1);
		SaveGame_MenuInit();
		return menu_move_sound;

	case K_RIGHTARROW:
		LoadSave_AdjustPage(1);
		SaveGame_MenuInit();
		return menu_move_sound;

	case K_DEL:
	case K_BACKSPACE:
		PromptDeleteSaveFunc(m);
		return menu_move_sound;

	default:
		s_loadgame_menu.cursor = s_savegame_menu.cursor;
		break;
	}

	return Default_MenuKey(m, key);
}

/*
 * LOADGAME AND SAVEGAME MENU
 *
 * Both are drawn and get their keys here. The game directory can change with
 * the menu open, by a server's text or message, a function key or a new
 * level, and a slot holds another game then (FIX517). So a key acts only in
 * the directory whose games a frame showed last, also if a server's text has
 * opened the menu anew since, and a line that it queues does not run in
 * another one.
 */

static void
LoadSave_MenuInit(const menuframework_s *m)
{
	if (m == &s_loadgame_menu)
	{
		LoadGame_MenuInit();
	}
	else
	{
		SaveGame_MenuInit();
	}
}

static void
LoadSave_MenuDraw(menuframework_s *m)
{
	if (strcmp(m_loadsave_dir, FS_Gamedir()))
	{
		LoadSave_DropQuestion(m);
		LoadSave_MenuInit(m);
		m_pagenumber++;
	}

	Q_strlcpy(m_loadsave_shown, m_loadsave_dir, sizeof(m_loadsave_shown));
	Default_MenuDraw(m);
}

static const char *
LoadSave_MenuKey(menuframework_s *m, int key)
{
	const char *(*page)(menuframework_s *, int) =
		(m == &s_loadgame_menu) ? LoadGame_MenuKey : SaveGame_MenuKey;
	const char *sound;
	cbufline_t line;

	/* a "no" and the way out, which touch no game */
	if (Key_GetMenuKey(key) == K_ESCAPE)
	{
		return page(m, key);
	}

	/* the names are of another one if the page opened there and this one came back */
	if (strcmp(m_loadsave_shown, FS_Gamedir()) || strcmp(m_loadsave_dir, FS_Gamedir()))
	{
		return NULL;
	}

	if (m_loadsave_owner != m)
	{
		LoadSave_MenuInit(m);
	}

	line = Cbuf_BeginSlots();
	sound = page(m, key);
	Cbuf_EndKey(line);

	return sound;
}

static void
M_Menu_SaveGame_f(void)
{
	if (!Com_ServerState())
	{
		return; /* not playing a game */
	}

	LoadSave_DropQuestion(NULL);
	LoadSave_AdjustPage(0);
	SaveGame_MenuInit();
	s_savegame_menu.draw = LoadSave_MenuDraw;
	s_savegame_menu.key  = LoadSave_MenuKey;
	s_savegame_menu.close = LoadSave_DropQuestion;

	M_PushMenu(&s_savegame_menu);
}

/*
 * JOIN SERVER MENU
 */

#define MAX_LOCAL_SERVERS 8

static menuframework_s s_joinserver_menu;
static menuseparator_s s_joinserver_server_title;
static menuaction_s s_joinserver_search_action;
static menuaction_s s_joinserver_address_book_action;
static menuaction_s s_joinserver_server_actions[MAX_LOCAL_SERVERS];

int m_num_servers;
#define NO_SERVER_STRING "<no server>"

/* network address */
static netadr_t local_server_netadr[MAX_LOCAL_SERVERS];

/* user readable information */
static char local_server_names[MAX_LOCAL_SERVERS][80];
static char local_server_netadr_strings[MAX_LOCAL_SERVERS][80];

void
M_AddToServerList(netadr_t adr, char *info)
{
	const char *s;
	int i;

	if (m_num_servers == MAX_LOCAL_SERVERS)
	{
		return;
	}

	while (*info == ' ')
	{
		info++;
	}

	s = NET_AdrToString(adr);

	/* ignore if duplicated */
	for (i = 0; i < m_num_servers; i++)
	{
		if (!strcmp(local_server_names[i], info) &&
			!strcmp(local_server_netadr_strings[i], s))
		{
			return;
		}
	}

	local_server_netadr[m_num_servers] = adr;
	Q_strlcpy(local_server_names[m_num_servers], info,
			sizeof(local_server_names[m_num_servers]));
	Q_strlcpy(local_server_netadr_strings[m_num_servers], s,
			sizeof(local_server_netadr_strings[m_num_servers]));
	m_num_servers++;

	/* a row that did nothing now joins it, which ends the game; under a
	   message box a press closes the box, whatever the row, and no other
	   page has these rows */
	if (M_GetActiveMenu() == &s_joinserver_menu && !Menu_PopupActive(&m_popup))
	{
		m_pagenumber++;
	}
}

static void
JoinServerFunc(void *self)
{
	char buffer[128];
	int index;

	index = (int)((menuaction_s *)self - s_joinserver_server_actions);

	if (Q_stricmp(local_server_names[index], NO_SERVER_STRING) == 0)
	{
		return;
	}

	if (index >= m_num_servers)
	{
		return;
	}

	Com_sprintf(buffer, sizeof(buffer), "connect %s\n",
				NET_AdrToString(local_server_netadr[index]));
	Cbuf_AddText(buffer);
	M_ForceMenuOff();
}

static void
AddressBookFunc(void *self)
{
	M_Menu_AddressBook_f();
}

static void
SearchLocalGames(void)
{
	int i;

	m_num_servers = 0;

	for (i = 0; i < MAX_LOCAL_SERVERS; i++)
	{
		strcpy(local_server_names[i], NO_SERVER_STRING);
		local_server_netadr_strings[i][0] = '\0';
	}

	Menu_StartPopup(&m_popup,
		"Searching for local servers. This\n"
		"could take up to a minute, so\n"
		"please be patient.",
		2000);
	Menu_DrawPopup(320, 240, &m_popup);

	/* the text box won't show up unless we do a buffer swap */
	R_EndFrame();

	/* send out info packets */
	CL_PingServers_f();
}

static void
SearchLocalGamesFunc(void *self)
{
	SearchLocalGames();
}

static void
JoinServer_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = (int)(viddef.width * 0.50f) - 120 * scale;
	s_joinserver_server_title.generic.x = 80 * scale;
	Menu_Center(m);
}

static void
JoinServer_MenuInit(void)
{
	int i;

	const int y = VidRules_Row(PLATITEM_ADDRESSBOOK, 10);

	s_joinserver_menu.nitems = 0;
	s_joinserver_menu.layout = JoinServer_Layout;
	s_joinserver_menu.banner = "m_banner_join_server";

	s_joinserver_address_book_action.generic.type = MTYPE_ACTION;
	s_joinserver_address_book_action.generic.name = "address book...";
	s_joinserver_address_book_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_joinserver_address_book_action.generic.x = 0;
	s_joinserver_address_book_action.generic.y = 0;
	s_joinserver_address_book_action.generic.callback = AddressBookFunc;

	s_joinserver_search_action.generic.type = MTYPE_ACTION;
	s_joinserver_search_action.generic.name = "refresh server list";
	s_joinserver_search_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_joinserver_search_action.generic.x = 0;
	s_joinserver_search_action.generic.y = y;
	s_joinserver_search_action.generic.callback = SearchLocalGamesFunc;
	s_joinserver_search_action.generic.statusbar = "search for servers";

	s_joinserver_server_title.generic.type = MTYPE_SEPARATOR;
	s_joinserver_server_title.generic.name = "connect to";
	s_joinserver_server_title.generic.y = y + 20;

	for (i = 0; i < MAX_LOCAL_SERVERS; i++)
	{
		s_joinserver_server_actions[i].generic.type = MTYPE_ACTION;
		s_joinserver_server_actions[i].generic.name = local_server_names[i];
		s_joinserver_server_actions[i].generic.flags = QMF_LEFT_JUSTIFY;
		s_joinserver_server_actions[i].generic.x = 0;
		s_joinserver_server_actions[i].generic.y = y + 30 + i * 10;
		s_joinserver_server_actions[i].generic.callback = JoinServerFunc;
		s_joinserver_server_actions[i].generic.statusbar =
			local_server_netadr_strings[i];
	}

	if (VidRules_Has(PLATITEM_ADDRESSBOOK))
	{
		Menu_AddItem(&s_joinserver_menu, &s_joinserver_address_book_action);
	}
	Menu_AddItem(&s_joinserver_menu, &s_joinserver_server_title);
	Menu_AddItem(&s_joinserver_menu, &s_joinserver_search_action);

	for (i = 0; i < 8; i++)
	{
		Menu_AddItem(&s_joinserver_menu, &s_joinserver_server_actions[i]);
	}

	Menu_Layout(&s_joinserver_menu);

	SearchLocalGames();

	/* without the address book the first item is a heading, on which no cursor stands */
	Menu_AdjustCursor(&s_joinserver_menu, 1);
}

static void
M_Menu_JoinServer_f(void)
{
	JoinServer_MenuInit();
	s_joinserver_menu.draw = Default_MenuDraw;
	s_joinserver_menu.key  = Default_MenuKey;

	M_PushMenu(&s_joinserver_menu);
}

/*
 * START SERVER MENU
 */

static menuframework_s s_startserver_menu;
static strlist_t maplist;

static menuaction_s s_startserver_start_action;
static menuaction_s s_startserver_dmoptions_action;
static menufield_s s_timelimit_field;
static menufield_s s_fraglimit_field;
static menufield_s s_capturelimit_field;
static menufield_s s_maxclients_field;
static menufield_s s_hostname_field;
static menulist_s s_startmap_list;
static menulist_s s_rules_box;

static void
DMOptionsFunc(void *self)
{
	M_Menu_DMOptions_f();
}

static void
RulesChangeFunc(void *self)
{
	/* Deathmatch */
	if (s_rules_box.curvalue == 0)
	{
		s_maxclients_field.generic.statusbar = NULL;
		s_startserver_dmoptions_action.generic.statusbar = NULL;
	}

	/* Ground Zero game modes */
	else if (M_IsGame("rogue"))
	{
		if (s_rules_box.curvalue == 2)
		{
			s_maxclients_field.generic.statusbar = NULL;
			s_startserver_dmoptions_action.generic.statusbar = NULL;
		}
	}
}

static const char *
GetStartSpot(const char *startmap)
{
	const char **s;

	static const char *spots[] =
	{
		"bunk1", "start",
		"mintro", "start",
		"fact1", "start",
		"power1", "pstart",
		"biggun", "bstart",
		"hangar1", "unitstart",
		"city1", "unitstart",
		"boss1", "bosstart"
	};

	for (s = spots; s < ARREND(spots); s += 2)
	{
		if (!Q_stricmp(startmap, *s))
		{
			return *(s + 1);
		}
	}

	return NULL;
}

static void
StartServerActionFunc(void *self)
{
	const char *startmap, *spot;
	float timelimit;
	float fraglimit;
	float maxclients;

	if (s_startmap_list.curvalue >= maplist.num)
	{
		return;
	}

	startmap = strchr(maplist.data[s_startmap_list.curvalue], '\n');

	if (!startmap)
	{
		return;
	}

	startmap++;

	if (!M_NameFitsCommand(startmap))
	{
		return;
	}

	maxclients = (float)strtod(s_maxclients_field.buffer, (char **)NULL);
	timelimit = (float)strtod(s_timelimit_field.buffer, (char **)NULL);
	fraglimit = (float)strtod(s_fraglimit_field.buffer, (char **)NULL);

	if (M_IsGame("ctf"))
	{
		float capturelimit;

		capturelimit = (float)strtod(s_capturelimit_field.buffer, (char **)NULL);
		Cvar_SetValueByPlayer("capturelimit", ClampCvar(0, capturelimit, capturelimit));
	}

	Cvar_SetValueByPlayer("maxclients", ClampCvar(0, maxclients, maxclients));
	Cvar_SetValueByPlayer("timelimit", ClampCvar(0, timelimit, timelimit));
	Cvar_SetValueByPlayer("fraglimit", ClampCvar(0, fraglimit, fraglimit));
	M_FieldToCvar(&s_hostname_field, "hostname");

	Cvar_SetValueByPlayer("singleplayer", 0);

	if ((s_rules_box.curvalue < 2) || M_IsGame("rogue"))
	{
		Cvar_SetValueByPlayer("deathmatch", (float)!s_rules_box.curvalue);
		Cvar_SetValueByPlayer("coop", (float)s_rules_box.curvalue);
	}
	else
	{
		Cvar_SetValueByPlayer("deathmatch", 1); /* deathmatch is always true for rogue games */
		Cvar_SetValueByPlayer("coop", 0); /* This works for at least the main game and both addons */
	}

	spot = NULL;

	if (s_rules_box.curvalue == 1)
	{
		spot = GetStartSpot(startmap);
	}

	if (spot)
	{
		if (Com_ServerState())
		{
			Cbuf_AddText("disconnect\n");
		}

		Cbuf_AddText(va("gamemap \"*%s$%s\"\n", startmap, spot));
	}
	else
	{
		Cbuf_AddText(va("map %s\n", startmap));
	}

	M_ForceMenuOff();
}

void
CleanCachedMapsList(void)
{
	StrList_Free(&maplist);

	s_startmap_list.itemnames = NULL;
}

static strlist_t
MapsInLst(void)
{
	strlist_t list;
	char *buffer;

	StrList_Init(&list, 0);

	if (FS_LoadFile("maps.lst", (void **)&buffer) > 0)
	{
		char *bufpos;

		bufpos = buffer;

		while (bufpos)
		{
			char shortname[64];
			char scratch[128];
			const char *s;

			s = COM_Parse(&bufpos);
			if (!s || *s == '\0')
			{
				break;
			}

			if (Q_strlcpy(shortname, s,
				sizeof(shortname)) >= sizeof(shortname))
			{
				continue;
			}

			Q_strupr(shortname);

			s = COM_Parse(&bufpos);
			if (!s || *s == '\0')
			{
				break;
			}

			if (snprintf(scratch, sizeof(scratch),
				"%.*s\n%s",
				63, s, shortname) < sizeof(scratch))
			{
				StrList_Append(&list, scratch);
			}
		}
	}

	FS_FreeFile(buffer);

	return list;
}

static int
ls_mapeq(const char *list_s, const char *targ_s)
{
	const char *slash = strchr(list_s, '\n');

	return (!slash) ? 0 : Q_stricmp(targ_s, slash + 1);
}

/* Add bsp files in maps/ dir to list */
static void
MapsInFolder(strlist_t *maps)
{
	strlist_t list;
	int i;

	list = FS_ListFiles2("maps/*.bsp", 0, 0);

	for (i = 0; i < list.num; i++)
	{
		char scratch[128];
		const char *s;
		size_t len;

		len = strlen(list.data[i]);
		/* maps/ + .bsp */
		if (len <= 9 || len > (63+9))
		{
			continue;
		}

		list.data[i][len - 4]  = '\0';

		s = list.data[i] + 5;

		if (StrList_Contains2(maps, ls_mapeq, s))
		{
			continue;
		}

		if (snprintf(scratch, sizeof(scratch), "%s\n%s",
			s, s) < sizeof(scratch))
		{
			StrList_Append(maps, scratch);
		}
	}

	StrList_Free(&list);
}

static void
StartServer_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = (int)(viddef.width * 0.50f);
	s_startserver_dmoptions_action.generic.x = 16 * scale;	/* 20 letters, up to the edge of 320 columns */
	s_startserver_start_action.generic.x = 16 * scale;
	Menu_Center(m);
}

static void
StartServer_MenuInit(void)
{
	int y;

	static const char *dm_coop_names[] =
	{
		"deathmatch",
		"cooperative",
		NULL
	};
	static const char *dm_coop_names_rogue[] =
	{
		"deathmatch",
		"cooperative",
		"tag",
		NULL
	};

	/* initialize list of maps once, reuse it afterwards (=> it isn't freed unless the game dir is changed) */
	if (!maplist.num)
	{
		s_startmap_list.curvalue = 0;

		maplist = MapsInLst();

		MapsInFolder(&maplist);

		StrList_Compress(&maplist);

		if (!maplist.num)
		{
			Menu_StartPopup(&m_popup, "No maps were found\nin maps.lst or folders", 2000);
		}
	}

	/* initialize the menu stuff */
	s_startserver_menu.banner = "m_banner_start_server";
	s_startserver_menu.nitems = 0;
	s_startserver_menu.layout = StartServer_Layout;

	y = 18;
	s_startmap_list.generic.type = MTYPE_SPINCONTROL;
	s_startmap_list.generic.x = 0;
	s_startmap_list.generic.y = y;
	s_startmap_list.generic.name = "initial map";
	s_startmap_list.itemnames = (const char **)maplist.data;

	if (M_IsGame("ctf"))
	{
		y += 26;
		s_capturelimit_field.generic.type = MTYPE_FIELD;
		s_capturelimit_field.generic.name = "capture limit";
		s_capturelimit_field.generic.flags = QMF_NUMBERSONLY;
		s_capturelimit_field.generic.x = 0;
		s_capturelimit_field.generic.y = y;
		s_capturelimit_field.generic.statusbar = "0 = no limit";
		Field_InitState(&s_capturelimit_field,
			Cvar_VariableString("capturelimit"), 3, 3);
	}
	else
	{
		y += 20;
		s_rules_box.generic.type = MTYPE_SPINCONTROL;
		s_rules_box.generic.x = 0;
		s_rules_box.generic.y = y;
		s_rules_box.generic.name = "rules";

		/* Ground Zero games only available with rogue game */
		if (M_IsGame("rogue"))
		{
			s_rules_box.itemnames = dm_coop_names_rogue;
		}
		else
		{
			s_rules_box.itemnames = dm_coop_names;
		}

		if (Cvar_VariableValue("coop"))
		{
			s_rules_box.curvalue = 1;
		}
		else
		{
			s_rules_box.curvalue = 0;
		}

		s_rules_box.generic.callback = RulesChangeFunc;
	}

	y += 18;
	s_timelimit_field.generic.type = MTYPE_FIELD;
	s_timelimit_field.generic.name = "time limit";
	s_timelimit_field.generic.flags = QMF_NUMBERSONLY;
	s_timelimit_field.generic.x = 0;
	s_timelimit_field.generic.y = y;
	s_timelimit_field.generic.statusbar = "0 = no limit";
	Field_InitState(&s_timelimit_field,
		Cvar_VariableString("timelimit"), 3, 3);

	y += 18;
	s_fraglimit_field.generic.type = MTYPE_FIELD;
	s_fraglimit_field.generic.name = "frag limit";
	s_fraglimit_field.generic.flags = QMF_NUMBERSONLY;
	s_fraglimit_field.generic.x = 0;
	s_fraglimit_field.generic.y = y;
	s_fraglimit_field.generic.statusbar = "0 = no limit";
	Field_InitState(&s_fraglimit_field,
		Cvar_VariableString("fraglimit"), 3, 3);

	/* maxclients determines the maximum number of players that can join
	   the game. If maxclients is only "1" then we should default the menu
	   option to 8 players, otherwise use whatever its current value is.
	   Clamping will be done when the server is actually started. */
	y += 18;
	s_maxclients_field.generic.type = MTYPE_FIELD;
	s_maxclients_field.generic.name = "max players";
	s_maxclients_field.generic.flags = QMF_NUMBERSONLY;
	s_maxclients_field.generic.x = 0;
	s_maxclients_field.generic.y = y;
	s_maxclients_field.generic.statusbar = NULL;
	Field_InitState(&s_maxclients_field,
		Cvar_VariableValue("maxclients") == 1 ? "8" : Cvar_VariableString("maxclients"), 3, 3);

	y += 18;
	s_hostname_field.generic.type = MTYPE_FIELD;
	s_hostname_field.generic.name = "hostname";
	s_hostname_field.generic.flags = 0;
	s_hostname_field.generic.x = 0;
	s_hostname_field.generic.y = y;
	s_hostname_field.generic.statusbar = NULL;
	M_FieldFromCvar(&s_hostname_field, "hostname", 12, 12);

	y += 18;
	s_startserver_dmoptions_action.generic.type = MTYPE_ACTION;
	s_startserver_dmoptions_action.generic.name = " deathmatch flags...";
	s_startserver_dmoptions_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_startserver_dmoptions_action.generic.y = y;
	s_startserver_dmoptions_action.generic.statusbar = NULL;
	s_startserver_dmoptions_action.generic.callback = DMOptionsFunc;

	y += 20;
	s_startserver_start_action.generic.type = MTYPE_ACTION;
	s_startserver_start_action.generic.name = " begin";
	s_startserver_start_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_startserver_start_action.generic.y = y;
	s_startserver_start_action.generic.callback = StartServerActionFunc;

	Menu_AddItem(&s_startserver_menu, &s_startmap_list);

	if (M_IsGame("ctf"))
	{
		Menu_AddItem(&s_startserver_menu, &s_capturelimit_field);
	}
	else
	{
		Menu_AddItem(&s_startserver_menu, &s_rules_box);
	}

	Menu_AddItem(&s_startserver_menu, &s_timelimit_field);
	Menu_AddItem(&s_startserver_menu, &s_fraglimit_field);
	Menu_AddItem(&s_startserver_menu, &s_maxclients_field);
	Menu_AddItem(&s_startserver_menu, &s_hostname_field);
	Menu_AddItem(&s_startserver_menu, &s_startserver_dmoptions_action);
	Menu_AddItem(&s_startserver_menu, &s_startserver_start_action);

	Menu_Layout(&s_startserver_menu);

	/* call this now to set proper inital state */
	RulesChangeFunc(NULL);
}

static void
M_Menu_StartServer_f(void)
{
	StartServer_MenuInit();
	s_startserver_menu.draw = Default_MenuDraw;
	s_startserver_menu.key  = Default_MenuKey;

	M_PushMenu(&s_startserver_menu);
}

/*
 * DMOPTIONS BOOK MENU
 */

static char dmoptions_statusbar[128];

/* the bits of dmflags that some item of the page shows, and those of them that are set as the items stand */
static int dmoptions_bits, dmoptions_set;

static menuframework_s s_dmoptions_menu;

static menulist_s s_friendlyfire_box;
static menulist_s s_falls_box;
static menulist_s s_weapons_stay_box;
static menulist_s s_instant_powerups_box;
static menulist_s s_powerups_box;
static menulist_s s_health_box;
static menulist_s s_spawn_farthest_box;
static menulist_s s_teamplay_box;
static menulist_s s_samelevel_box;
static menulist_s s_force_respawn_box;
static menulist_s s_armor_box;
static menulist_s s_allow_exit_box;
static menulist_s s_infinite_ammo_box;
static menulist_s s_fixed_fov_box;
static menulist_s s_quad_drop_box;
static menulist_s s_no_mines_box;
static menulist_s s_no_nukes_box;
static menulist_s s_stack_double_box;
static menulist_s s_no_spheres_box;

static void
DMFlagCallback(void *self)
{
	const menulist_s *f = (menulist_s *)self;
	int flags;
	int bit = 0;

	/* a press writes what the page shows, a server's bits too, and the
	   player's own bits where no item shows one (TASK379) */
	flags = dmoptions_set | ((int)Cvar_PlayersNumber("dmflags") & ~dmoptions_bits);

	if (f == &s_friendlyfire_box)
	{
		if (f->curvalue)
		{
			flags &= ~DF_NO_FRIENDLY_FIRE;
		}

		else
		{
			flags |= DF_NO_FRIENDLY_FIRE;
		}

		goto setvalue;
	}
	else if (f == &s_falls_box)
	{
		if (f->curvalue)
		{
			flags &= ~DF_NO_FALLING;
		}

		else
		{
			flags |= DF_NO_FALLING;
		}

		goto setvalue;
	}
	else if (f == &s_weapons_stay_box)
	{
		bit = DF_WEAPONS_STAY;
	}
	else if (f == &s_instant_powerups_box)
	{
		bit = DF_INSTANT_ITEMS;
	}
	else if (f == &s_allow_exit_box)
	{
		bit = DF_ALLOW_EXIT;
	}
	else if (f == &s_powerups_box)
	{
		if (f->curvalue)
		{
			flags &= ~DF_NO_ITEMS;
		}

		else
		{
			flags |= DF_NO_ITEMS;
		}

		goto setvalue;
	}
	else if (f == &s_health_box)
	{
		if (f->curvalue)
		{
			flags &= ~DF_NO_HEALTH;
		}

		else
		{
			flags |= DF_NO_HEALTH;
		}

		goto setvalue;
	}
	else if (f == &s_spawn_farthest_box)
	{
		bit = DF_SPAWN_FARTHEST;
	}
	else if (f == &s_teamplay_box)
	{
		if (f->curvalue == 1)
		{
			flags |= DF_SKINTEAMS;
			flags &= ~DF_MODELTEAMS;
		}
		else if (f->curvalue == 2)
		{
			flags |= DF_MODELTEAMS;
			flags &= ~DF_SKINTEAMS;
		}
		else
		{
			flags &= ~(DF_MODELTEAMS | DF_SKINTEAMS);
		}

		goto setvalue;
	}
	else if (f == &s_samelevel_box)
	{
		bit = DF_SAME_LEVEL;
	}
	else if (f == &s_force_respawn_box)
	{
		bit = DF_FORCE_RESPAWN;
	}
	else if (f == &s_armor_box)
	{
		if (f->curvalue)
		{
			flags &= ~DF_NO_ARMOR;
		}

		else
		{
			flags |= DF_NO_ARMOR;
		}

		goto setvalue;
	}
	else if (f == &s_infinite_ammo_box)
	{
		bit = DF_INFINITE_AMMO;
	}
	else if (f == &s_fixed_fov_box)
	{
		bit = DF_FIXED_FOV;
	}
	else if (f == &s_quad_drop_box)
	{
		bit = DF_QUAD_DROP;
	}
	else if (M_IsGame("rogue"))
	{
		if (f == &s_no_mines_box)
		{
			bit = DF_NO_MINES;
		}
		else if (f == &s_no_nukes_box)
		{
			bit = DF_NO_NUKES;
		}
		else if (f == &s_stack_double_box)
		{
			bit = DF_NO_STACK_DOUBLE;
		}
		else if (f == &s_no_spheres_box)
		{
			bit = DF_NO_SPHERES;
		}
	}
	else if (M_IsGame("ctf"))
	{
		if (f == &s_no_mines_box)
		{
			bit = DF_NO_MINES;			/* Equivalent to DF_CTF_FORCEJOIN in CTF */
		}
		else if (f == &s_no_nukes_box)
		{
			bit = DF_NO_NUKES;			/* Equivalent to DF_CTF_NO_TECH   in CTF */
		}
		else if (f == &s_stack_double_box)
		{
			bit = DF_NO_STACK_DOUBLE;	/* Equivalent to DF_ARMOR_PROTECT in CTF */
		}
	}

	if (f)
	{
		if (f->curvalue == 0)
		{
			flags &= ~bit;
		}

		else
		{
			flags |= bit;
		}
	}

setvalue:
	/* the page that opens asks for the line under it alone */
	if (f)
	{
		dmoptions_set = flags & dmoptions_bits;
		Cvar_SetValueByPlayer("dmflags", (float)flags);
	}

	Com_sprintf(dmoptions_statusbar, sizeof(dmoptions_statusbar),
				"dmflags = %d", (int)Cvar_VariableValue("dmflags"));
}

static void
DMOptions_MenuInit(void)
{
	static const char *yes_no_names[] =
	{
		"no", "yes", NULL
	};
	static const char *teamplay_names[] =
	{
		"disabled", "by skin", "by model", NULL
	};
	int dmflags = Cvar_VariableValue("dmflags");
	unsigned short int y = 0;

	/* every game has an item for each bit below "quadfire drop", which has none, but for ctf */
	dmoptions_bits = DF_QUADFIRE_DROP - 1;

	if (M_IsGame("rogue"))
	{
		dmoptions_bits |= DF_NO_MINES | DF_NO_NUKES | DF_NO_STACK_DOUBLE | DF_NO_SPHERES;
	}
	else if (M_IsGame("ctf"))
	{
		dmoptions_bits &= ~(DF_SKINTEAMS | DF_MODELTEAMS | DF_NO_FRIENDLY_FIRE);
		dmoptions_bits |= DF_NO_MINES | DF_NO_NUKES | DF_NO_STACK_DOUBLE;
	}

	dmoptions_set = dmflags & dmoptions_bits;

	s_dmoptions_menu.layout = Menu_LayoutColumns;
	s_dmoptions_menu.title = "Deathmatch flags";
	s_dmoptions_menu.nitems = 0;

	s_falls_box.generic.type = MTYPE_SPINCONTROL;
	s_falls_box.generic.x = 0;
	s_falls_box.generic.y = y;
	s_falls_box.generic.name = "falling damage";
	s_falls_box.generic.callback = DMFlagCallback;
	s_falls_box.itemnames = yes_no_names;
	s_falls_box.curvalue = (dmflags & DF_NO_FALLING) == 0;

	s_weapons_stay_box.generic.type = MTYPE_SPINCONTROL;
	s_weapons_stay_box.generic.x = 0;
	s_weapons_stay_box.generic.y = y += 10;
	s_weapons_stay_box.generic.name = "weapons stay";
	s_weapons_stay_box.generic.callback = DMFlagCallback;
	s_weapons_stay_box.itemnames = yes_no_names;
	s_weapons_stay_box.curvalue = (dmflags & DF_WEAPONS_STAY) != 0;

	s_instant_powerups_box.generic.type = MTYPE_SPINCONTROL;
	s_instant_powerups_box.generic.x = 0;
	s_instant_powerups_box.generic.y = y += 10;
	s_instant_powerups_box.generic.name = "instant powerups";
	s_instant_powerups_box.generic.callback = DMFlagCallback;
	s_instant_powerups_box.itemnames = yes_no_names;
	s_instant_powerups_box.curvalue = (dmflags & DF_INSTANT_ITEMS) != 0;

	s_powerups_box.generic.type = MTYPE_SPINCONTROL;
	s_powerups_box.generic.x = 0;
	s_powerups_box.generic.y = y += 10;
	s_powerups_box.generic.name = "allow powerups";
	s_powerups_box.generic.callback = DMFlagCallback;
	s_powerups_box.generic.statusbar = "applies with the next map";
	s_powerups_box.itemnames = yes_no_names;
	s_powerups_box.curvalue = (dmflags & DF_NO_ITEMS) == 0;

	s_health_box.generic.type = MTYPE_SPINCONTROL;
	s_health_box.generic.x = 0;
	s_health_box.generic.y = y += 10;
	s_health_box.generic.callback = DMFlagCallback;
	s_health_box.generic.statusbar = "applies with the next map";
	s_health_box.generic.name = "allow health";
	s_health_box.itemnames = yes_no_names;
	s_health_box.curvalue = (dmflags & DF_NO_HEALTH) == 0;

	s_armor_box.generic.type = MTYPE_SPINCONTROL;
	s_armor_box.generic.x = 0;
	s_armor_box.generic.y = y += 10;
	s_armor_box.generic.name = "allow armor";
	s_armor_box.generic.callback = DMFlagCallback;
	s_armor_box.generic.statusbar = "applies with the next map";
	s_armor_box.itemnames = yes_no_names;
	s_armor_box.curvalue = (dmflags & DF_NO_ARMOR) == 0;

	s_spawn_farthest_box.generic.type = MTYPE_SPINCONTROL;
	s_spawn_farthest_box.generic.x = 0;
	s_spawn_farthest_box.generic.y = y += 10;
	s_spawn_farthest_box.generic.name = "spawn farthest";
	s_spawn_farthest_box.generic.callback = DMFlagCallback;
	s_spawn_farthest_box.itemnames = yes_no_names;
	s_spawn_farthest_box.curvalue = (dmflags & DF_SPAWN_FARTHEST) != 0;

	s_samelevel_box.generic.type = MTYPE_SPINCONTROL;
	s_samelevel_box.generic.x = 0;
	s_samelevel_box.generic.y = y += 10;
	s_samelevel_box.generic.name = "same map";
	s_samelevel_box.generic.callback = DMFlagCallback;
	s_samelevel_box.itemnames = yes_no_names;
	s_samelevel_box.curvalue = (dmflags & DF_SAME_LEVEL) != 0;

	s_force_respawn_box.generic.type = MTYPE_SPINCONTROL;
	s_force_respawn_box.generic.x = 0;
	s_force_respawn_box.generic.y = y += 10;
	s_force_respawn_box.generic.name = "force respawn";
	s_force_respawn_box.generic.callback = DMFlagCallback;
	s_force_respawn_box.itemnames = yes_no_names;
	s_force_respawn_box.curvalue = (dmflags & DF_FORCE_RESPAWN) != 0;

	if (!M_IsGame("ctf"))
	{
		s_teamplay_box.generic.type = MTYPE_SPINCONTROL;
		s_teamplay_box.generic.x = 0;
		s_teamplay_box.generic.y = y += 10;
		s_teamplay_box.generic.name = "teamplay";
		s_teamplay_box.generic.callback = DMFlagCallback;
		s_teamplay_box.itemnames = teamplay_names;
		/* with both bits the game takes the model (ClientTeam) */
		s_teamplay_box.curvalue = (dmflags & DF_MODELTEAMS) ? 2 :
			(dmflags & DF_SKINTEAMS) ? 1 : 0;
	}

	s_allow_exit_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_exit_box.generic.x = 0;
	s_allow_exit_box.generic.y = y += 10;
	s_allow_exit_box.generic.name = "allow exit";
	s_allow_exit_box.generic.callback = DMFlagCallback;
	s_allow_exit_box.itemnames = yes_no_names;
	s_allow_exit_box.curvalue = (dmflags & DF_ALLOW_EXIT) != 0;

	s_infinite_ammo_box.generic.type = MTYPE_SPINCONTROL;
	s_infinite_ammo_box.generic.x = 0;
	s_infinite_ammo_box.generic.y = y += 10;
	s_infinite_ammo_box.generic.name = "infinite ammo";
	s_infinite_ammo_box.generic.callback = DMFlagCallback;
	s_infinite_ammo_box.generic.statusbar = "ammo on the map: with the next map";
	s_infinite_ammo_box.itemnames = yes_no_names;
	s_infinite_ammo_box.curvalue = (dmflags & DF_INFINITE_AMMO) != 0;

	s_fixed_fov_box.generic.type = MTYPE_SPINCONTROL;
	s_fixed_fov_box.generic.x = 0;
	s_fixed_fov_box.generic.y = y += 10;
	s_fixed_fov_box.generic.name = "fixed FOV";
	s_fixed_fov_box.generic.callback = DMFlagCallback;
	s_fixed_fov_box.generic.statusbar = "applies when a player next spawns";
	s_fixed_fov_box.itemnames = yes_no_names;
	s_fixed_fov_box.curvalue = (dmflags & DF_FIXED_FOV) != 0;

	s_quad_drop_box.generic.type = MTYPE_SPINCONTROL;
	s_quad_drop_box.generic.x = 0;
	s_quad_drop_box.generic.y = y += 10;
	s_quad_drop_box.generic.name = "quad drop";
	s_quad_drop_box.generic.callback = DMFlagCallback;
	s_quad_drop_box.itemnames = yes_no_names;
	s_quad_drop_box.curvalue = (dmflags & DF_QUAD_DROP) != 0;

	if (!M_IsGame("ctf"))
	{
		s_friendlyfire_box.generic.type = MTYPE_SPINCONTROL;
		s_friendlyfire_box.generic.x = 0;
		s_friendlyfire_box.generic.y = y += 10;
		s_friendlyfire_box.generic.name = "friendly fire";
		s_friendlyfire_box.generic.callback = DMFlagCallback;
		s_friendlyfire_box.itemnames = yes_no_names;
		s_friendlyfire_box.curvalue = (dmflags & DF_NO_FRIENDLY_FIRE) == 0;
	}

	if (M_IsGame("rogue"))
	{
		s_no_mines_box.generic.type = MTYPE_SPINCONTROL;
		s_no_mines_box.generic.x = 0;
		s_no_mines_box.generic.y = y += 10;
		s_no_mines_box.generic.name = "remove mines";
		s_no_mines_box.generic.callback = DMFlagCallback;
		s_no_mines_box.itemnames = yes_no_names;
		s_no_mines_box.curvalue = (dmflags & DF_NO_MINES) != 0;

		s_no_nukes_box.generic.type = MTYPE_SPINCONTROL;
		s_no_nukes_box.generic.x = 0;
		s_no_nukes_box.generic.y = y += 10;
		s_no_nukes_box.generic.name = "remove nukes";
		s_no_nukes_box.generic.callback = DMFlagCallback;
		s_no_nukes_box.itemnames = yes_no_names;
		s_no_nukes_box.curvalue = (dmflags & DF_NO_NUKES) != 0;

		s_stack_double_box.generic.type = MTYPE_SPINCONTROL;
		s_stack_double_box.generic.x = 0;
		s_stack_double_box.generic.y = y += 10;
		s_stack_double_box.generic.name = "2x/4x stacking off";
		s_stack_double_box.generic.callback = DMFlagCallback;
		s_stack_double_box.itemnames = yes_no_names;
		s_stack_double_box.curvalue = (dmflags & DF_NO_STACK_DOUBLE) != 0;

		s_no_spheres_box.generic.type = MTYPE_SPINCONTROL;
		s_no_spheres_box.generic.x = 0;
		s_no_spheres_box.generic.y = y += 10;
		s_no_spheres_box.generic.name = "remove spheres";
		s_no_spheres_box.generic.callback = DMFlagCallback;
		s_no_spheres_box.itemnames = yes_no_names;
		s_no_spheres_box.curvalue = (dmflags & DF_NO_SPHERES) != 0;
	}
	else if (M_IsGame("ctf"))
	{
		s_no_mines_box.generic.type = MTYPE_SPINCONTROL;
		s_no_mines_box.generic.x = 0;
		s_no_mines_box.generic.y = y += 10;
		s_no_mines_box.generic.name = "force join";
		s_no_mines_box.generic.callback = DMFlagCallback;
		s_no_mines_box.itemnames = yes_no_names;
		s_no_mines_box.curvalue = (dmflags & DF_NO_MINES) != 0;

		s_stack_double_box.generic.type = MTYPE_SPINCONTROL;
		s_stack_double_box.generic.x = 0;
		s_stack_double_box.generic.y = y += 10;
		s_stack_double_box.generic.name = "armor protect";
		s_stack_double_box.generic.callback = DMFlagCallback;
		s_stack_double_box.itemnames = yes_no_names;
		s_stack_double_box.curvalue = (dmflags & DF_NO_STACK_DOUBLE) != 0;

		s_no_nukes_box.generic.type = MTYPE_SPINCONTROL;
		s_no_nukes_box.generic.x = 0;
		s_no_nukes_box.generic.y = y += 10;
		s_no_nukes_box.generic.name = "techs off";
		s_no_nukes_box.generic.callback = DMFlagCallback;
		s_no_nukes_box.itemnames = yes_no_names;
		s_no_nukes_box.curvalue = (dmflags & DF_NO_NUKES) != 0;
	}

	Menu_AddItem(&s_dmoptions_menu, &s_falls_box);
	Menu_AddItem(&s_dmoptions_menu, &s_weapons_stay_box);
	Menu_AddItem(&s_dmoptions_menu, &s_instant_powerups_box);
	Menu_AddItem(&s_dmoptions_menu, &s_powerups_box);
	Menu_AddItem(&s_dmoptions_menu, &s_health_box);
	Menu_AddItem(&s_dmoptions_menu, &s_armor_box);
	Menu_AddItem(&s_dmoptions_menu, &s_spawn_farthest_box);
	Menu_AddItem(&s_dmoptions_menu, &s_samelevel_box);
	Menu_AddItem(&s_dmoptions_menu, &s_force_respawn_box);

	if (!M_IsGame("ctf"))
	{
		Menu_AddItem(&s_dmoptions_menu, &s_teamplay_box);
	}

	Menu_AddItem(&s_dmoptions_menu, &s_allow_exit_box);
	Menu_AddItem(&s_dmoptions_menu, &s_infinite_ammo_box);
	Menu_AddItem(&s_dmoptions_menu, &s_fixed_fov_box);
	Menu_AddItem(&s_dmoptions_menu, &s_quad_drop_box);

	if (!M_IsGame("ctf"))
	{
		Menu_AddItem(&s_dmoptions_menu, &s_friendlyfire_box);
	}

	if (M_IsGame("rogue"))
	{
		Menu_AddItem(&s_dmoptions_menu, &s_no_mines_box);
		Menu_AddItem(&s_dmoptions_menu, &s_no_nukes_box);
		Menu_AddItem(&s_dmoptions_menu, &s_stack_double_box);
		Menu_AddItem(&s_dmoptions_menu, &s_no_spheres_box);
	}
	else if (M_IsGame("ctf"))
	{
		Menu_AddItem(&s_dmoptions_menu, &s_no_mines_box);
		Menu_AddItem(&s_dmoptions_menu, &s_stack_double_box);
		Menu_AddItem(&s_dmoptions_menu, &s_no_nukes_box);
	}

	Menu_Layout(&s_dmoptions_menu);

	/* set the original dmflags statusbar */
	DMFlagCallback(0);
	Menu_SetStatusBar(&s_dmoptions_menu, dmoptions_statusbar);
}

static void
M_Menu_DMOptions_f(void)
{
	DMOptions_MenuInit();
	s_dmoptions_menu.draw = Default_MenuDraw;
	s_dmoptions_menu.key  = Default_MenuKey;

	M_PushMenu(&s_dmoptions_menu);
}

/*
 * DOWNLOADOPTIONS BOOK MENU
 */

static menuframework_s s_downloadoptions_menu;

static menulist_s s_allow_download_box;

static menulist_s s_allow_download_maps_box;
static menulist_s s_allow_download_models_box;
static menulist_s s_allow_download_players_box;
static menulist_s s_allow_download_sounds_box;

static void
DownloadCallback(void *self)
{
	const menulist_s *f = (menulist_s *)self;

	if (f == &s_allow_download_box)
	{
		Cvar_SetValueByPlayer("allow_download", (float)f->curvalue);
	}
	else if (f == &s_allow_download_maps_box)
	{
		Cvar_SetValueByPlayer("allow_download_maps", (float)f->curvalue);
	}
	else if (f == &s_allow_download_models_box)
	{
		Cvar_SetValueByPlayer("allow_download_models", (float)f->curvalue);
	}
	else if (f == &s_allow_download_players_box)
	{
		Cvar_SetValueByPlayer("allow_download_players", (float)f->curvalue);
	}
	else if (f == &s_allow_download_sounds_box)
	{
		Cvar_SetValueByPlayer("allow_download_sounds", (float)f->curvalue);
	}
}

static void
DownloadOptions_MenuInit(void)
{
	static const char *yes_no_names[] =
	{
		"no", "yes", NULL
	};
	unsigned short int y = 0;

	s_downloadoptions_menu.nitems = 0;
	s_downloadoptions_menu.layout = Menu_LayoutColumns;
	s_downloadoptions_menu.title = "Download options";

	s_allow_download_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_download_box.generic.x = 0;
	s_allow_download_box.generic.y = y;
	s_allow_download_box.generic.name = "allow downloading";
	s_allow_download_box.generic.callback = DownloadCallback;
	s_allow_download_box.itemnames = yes_no_names;
	s_allow_download_box.curvalue = (Cvar_VariableValue("allow_download") != 0);

	y += 10;

	s_allow_download_maps_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_download_maps_box.generic.x = 0;
	s_allow_download_maps_box.generic.y = y += 10;
	s_allow_download_maps_box.generic.name = "maps";
	s_allow_download_maps_box.generic.callback = DownloadCallback;
	s_allow_download_maps_box.itemnames = yes_no_names;
	s_allow_download_maps_box.curvalue =
		(Cvar_VariableValue("allow_download_maps") != 0);

	s_allow_download_players_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_download_players_box.generic.x = 0;
	s_allow_download_players_box.generic.y = y += 10;
	s_allow_download_players_box.generic.name = "players and skins";
	s_allow_download_players_box.generic.callback = DownloadCallback;
	s_allow_download_players_box.itemnames = yes_no_names;
	s_allow_download_players_box.curvalue =
		(Cvar_VariableValue("allow_download_players") != 0);

	s_allow_download_models_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_download_models_box.generic.x = 0;
	s_allow_download_models_box.generic.y = y += 10;
	s_allow_download_models_box.generic.name = "models";
	s_allow_download_models_box.generic.callback = DownloadCallback;
	s_allow_download_models_box.itemnames = yes_no_names;
	s_allow_download_models_box.curvalue =
		(Cvar_VariableValue("allow_download_models") != 0);

	s_allow_download_sounds_box.generic.type = MTYPE_SPINCONTROL;
	s_allow_download_sounds_box.generic.x = 0;
	s_allow_download_sounds_box.generic.y = y += 10;
	s_allow_download_sounds_box.generic.name = "sounds";
	s_allow_download_sounds_box.generic.callback = DownloadCallback;
	s_allow_download_sounds_box.itemnames = yes_no_names;
	s_allow_download_sounds_box.curvalue =
		(Cvar_VariableValue("allow_download_sounds") != 0);

	Menu_AddItem(&s_downloadoptions_menu, &s_allow_download_box);

	Menu_AddItem(&s_downloadoptions_menu, &s_allow_download_maps_box);
	Menu_AddItem(&s_downloadoptions_menu, &s_allow_download_players_box);
	Menu_AddItem(&s_downloadoptions_menu, &s_allow_download_models_box);
	Menu_AddItem(&s_downloadoptions_menu, &s_allow_download_sounds_box);

	Menu_Layout(&s_downloadoptions_menu);
}

static void
M_Menu_DownloadOptions_f(void)
{
	DownloadOptions_MenuInit();
	s_downloadoptions_menu.draw = Default_MenuDraw;
	s_downloadoptions_menu.key  = Default_MenuKey;

	M_PushMenu(&s_downloadoptions_menu);
}

/*
 * ADDRESS BOOK MENU
 */

static menuframework_s s_addressbook_menu;
static menufield_s s_addressbook_fields[NUM_ADDRESSBOOK_ENTRIES];

static void
AddressBook_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = viddef.width / 2 - (142 * scale);
	m->y = viddef.height / (2 * scale) - 58;
}

static void
AddressBook_MenuInit(void)
{
	int i;

	s_addressbook_menu.banner = "m_banner_addressbook";
	s_addressbook_menu.nitems = 0;
	s_addressbook_menu.layout = AddressBook_Layout;

	for (i = 0; i < NUM_ADDRESSBOOK_ENTRIES; i++)
	{
		menufield_s *f;
		char buffer[20];

		Com_sprintf(buffer, sizeof(buffer), "adr%d", i);

		Cvar_Get(buffer, "", CVAR_ARCHIVE);

		f = &s_addressbook_fields[i];

		f->generic.type = MTYPE_FIELD;
		f->generic.name = NULL;
		f->generic.callback = NULL;
		f->generic.x = 0;
		f->generic.y = i * 18 + 0;
		f->generic.localdata[0] = i;
		M_FieldFromCvar(f, buffer, 60, 30);

		Menu_AddItem(&s_addressbook_menu, f);
	}

	Menu_Layout(&s_addressbook_menu);
}

static void
AddressBook_MenuClose(menuframework_s *m)
{
	int index;

	for (index = 0; index < NUM_ADDRESSBOOK_ENTRIES; index++)
	{
		char buffer[20];

		Com_sprintf(buffer, sizeof(buffer), "adr%d", index);
		M_FieldToCvar(&s_addressbook_fields[index], buffer);
	}
}

static void
M_Menu_AddressBook_f(void)
{
	AddressBook_MenuInit();
	s_addressbook_menu.draw  = Default_MenuDraw;
	s_addressbook_menu.key   = Default_MenuKey;
	s_addressbook_menu.close = AddressBook_MenuClose;

	M_PushMenu(&s_addressbook_menu);
}

/*
 * PLAYER CONFIG MENU
 */

static menuframework_s s_player_config_menu;
static menufield_s s_player_name_field;
static int s_player_skin_by_server; /* whose the skin was when the menu opened, a TEXT_* */
static menubitmap_s s_player_icon_bitmap;
static menulist_s s_player_model_box;
static menulist_s s_player_skin_box;
static menulist_s s_player_handedness_box;
static menulist_s s_player_rate_box;
static menuseparator_s s_player_skin_title;
static menuseparator_s s_player_model_title;
static menuseparator_s s_player_hand_title;
static menuseparator_s s_player_rate_title;
static menuaction_s s_player_download_action;

#define MAX_PLAYERMODELS 1024

// player model info
static strlist_t s_skinnames[MAX_PLAYERMODELS];
static strlist_t s_modelname;
static char player_icon_path[MAX_QPATH];

static int rate_tbl[] = {2500, 3200, 5000, 10000, 25000};
static const char *rate_names[] = {"28.8 Modem", "33.6 Modem", "Single ISDN",
								   "Dual ISDN/Cable", "T1/LAN", "User defined", NULL};

static const cvar_t *model_preview_start = NULL;
static const cvar_t *model_preview_end = NULL;

static void
SelectedModelSkin(const char **mdl, const char **img)
{
	int mi = s_player_model_box.curvalue;
	int si = s_player_skin_box.curvalue;

	if (mdl)
	{
		*mdl = NULL;
	}

	if (img)
	{
		*img = NULL;
	}

	if (mi >= 0 && mi < s_modelname.num)
	{
		if (mdl)
		{
			*mdl = s_modelname.data[mi];
		}

		if (img && si >= 0 && si < s_skinnames[mi].num)
		{
			*img = s_skinnames[mi].data[si];
		}
	}
}

static void
DownloadOptionsFunc(void *self)
{
	M_Menu_DownloadOptions_f();
}

static void
HandednessCallback(void *unused)
{
	Cvar_SetValueByPlayer("hand", (float)s_player_handedness_box.curvalue);
}

static void
RateCallback(void *self)
{
	const menulist_s *r = self;

	if (r->curvalue >= 0 && r->curvalue != ARRLEN(rate_tbl))
	{
		Cvar_SetValueByPlayer("rate", rate_tbl[r->curvalue]);
	}
}

static void
SkinCallback(void *unused)
{
	const char *mdl, *img;

	SelectedModelSkin(&mdl, &img);

	if (!mdl || !img ||
		snprintf(player_icon_path, sizeof(player_icon_path),
			"/players/%s/%s_i.pcx", mdl,img) >= sizeof(player_icon_path))
	{
		*player_icon_path = '\0';
	}
}

static void
ModelCallback(void *self)
{
	const menulist_s *m = self;
	menulist_s *s = &s_player_skin_box;
	const char **skinnames;

	skinnames = (const char **)s_skinnames[m->curvalue].data;

	if (s->itemnames != skinnames)
	{
		s->itemnames = skinnames;
		s->curvalue = 0;

		SkinCallback(s);
	}
}

// returns true if icon .pcx exists for skin .pcx
static qboolean
IconOfSkinExists(const char *skin, const strlist_t *files, const char *ext)
{
	char scratch[MAX_QPATH];
	int i;

	if (Q_strlcpy(scratch, skin, sizeof(scratch)) >= sizeof(scratch))
	{
		return false;
	}

	COM_StripExtension2(scratch);

	if (Q_strlcat(scratch, "_i.", sizeof(scratch)) >= sizeof(scratch) ||
		Q_strlcat(scratch, ext, sizeof(scratch)) >= sizeof(scratch))
	{
		return false;
	}

	for (i = 0; i < files->num; i++)
	{
		if (strcmp(files->data[i], scratch) == 0)
		{
			return true;
		}
	}

	return false;
}

// qsort directory name compare function
static int
dircmp_func(const void* _a, const void* _b)
{
	const char* a = strrchr(*(const char**)_a, '/') + 1;
	const char* b = strrchr(*(const char**)_b, '/') + 1;

	// sort by male, female, then alphabetical
	if (strcmp(a, "male") == 0)
	{
		return -1;
	}
	else if (strcmp(b, "male") == 0)
	{
		return 1;
	}

	if (strcmp(a, "female") == 0)
	{
		return -1;
	}
	else if (strcmp(b, "female") == 0)
	{
		return 1;
	}

	return strcmp(a, b);
}

// frees all player model info
static void
PlayerModelFree()
{
	int i;

	for (i = 0; i < MAX_PLAYERMODELS; i++)
	{
		StrList_Free(&s_skinnames[i]);
	}

	StrList_Free(&s_modelname);

	s_player_model_box.itemnames = NULL;
	s_player_skin_box.itemnames = NULL;

	model_preview_start = NULL;
	model_preview_end = NULL;
}

// list all player model directories.
// directory names are stored players/<modelname>.
// directory number never exceeds MAX_PLAYERMODELS
static strlist_t
PlayerDirectoryList(void)
{
	strlist_t dirs, list;
	const char *findname = "players/*";
	int i;
	size_t listoff = strlen(findname);

	StrList_Init(&list, 0);

	dirs = FS_ListFiles2(findname, 0, 0);

	for (i = 0; i < dirs.num; ++i)
	{
		char *slash;

		/*
		 * search slash after "players/" and use only directory name
		 * pak search does not return directory names, only files in
		 * directories
		 */
		slash = Q_strchrs(dirs.data[i] + listoff, "/\\");
		if (slash)
		{
			*slash = '\0';
		}

		if (!StrList_Contains(&list, dirs.data[i]))
		{
			if (list.num >= MAX_PLAYERMODELS)
			{
				Com_Printf("Too many player models\n");
				break;
			}

			StrList_Append(&list, dirs.data[i]);
		}
	}

	StrList_Free(&dirs);

	/* sort them male, female, alphabetical */
	if (list.num > 2)
	{
		qsort(list.data, list.num - 1, sizeof(char*), dircmp_func);
	}

	return list;
}

static void
SkinsInDir(strlist_t *sl, const char *dirname, const char *ext)
{
	strlist_t list;
	char findname[MAX_QPATH];
	size_t dirname_size;
	int i;

	if (snprintf(findname, sizeof(findname), "%s/*.%s",
		dirname, ext) >= sizeof(findname))
	{
		return;
	}

	list = FS_ListFiles2(findname, 0, 0);
	dirname_size = strlen(dirname) + 1;

	StrList_Expand(sl, sl->num + list.num);

	for (i = 0; i < list.num && sl->num < sl->cap; i++)
	{
		if (!strchr(list.data[i] + dirname_size, '/'))
		{
			sl->data[sl->num] = list.data[i];
			sl->num++;

			list.data[i] = NULL;
		}
	}

	StrList_Free(&list);
}

/*
 * list all valid player models.
 * call PlayerDirectoryList first.
 * model names is always allocated MAX_PLAYERMODELS
 */
static qboolean
PlayerModelList(const strlist_t *dirs)
{
	int i;

	StrList_Init(&s_modelname, 3);

	/* verify the existence of at least one pcx skin */
	for (i = 0; i < dirs->num; ++i)
	{
		strlist_t list, *sl;
		const char *s, *mdl;
		int k;

		s = dirs->data[i];

		if (!s || !FS_FileExists(va("%s/tris.md2", s)))
		{
			continue;
		}

		StrList_Init(&list, 0);

		SkinsInDir(&list, s, "pcx");
		SkinsInDir(&list, s, "png");

		if (!list.num)
		{
			StrList_Free(&list);
			continue;
		}

		sl = &s_skinnames[s_modelname.num];
		StrList_Init(sl, 0);

		for (k = 0; k < list.num; ++k)
		{
			char *t;

			if (strstr(list.data[k], "_i.png") ||
				strstr(list.data[k], "_i.pcx"))
			{
				continue;
			}

			if (!IconOfSkinExists(list.data[k], &list, "png") &&
				!IconOfSkinExists(list.data[k], &list, "pcx"))
			{
				continue;
			}

			t = Q_strrchrs(list.data[k], "/\\");
			if (!t)
			{
				t = list.data[k];
			}
			else
			{
				t++;
			}

			COM_StripExtension2(t);

			StrList_Append(sl, t);
		}

		/* no matching icon */
		if (!sl->num)
		{
			StrList_Free(sl);
			StrList_Free(&list);
			continue;
		}

		if (sl->num > 1)
		{
			qsort(sl->data, sl->num, sizeof(char*), Q_sort_stricmp);
		}


		StrList_Compress(sl);

		mdl = strrchr(s, '/');
		if (!mdl)
		{
			mdl = s;
		}
		else
		{
			mdl++;
		}

		StrList_Append(&s_modelname, mdl);

		StrList_Free(&list);
	}

	if (!s_modelname.num)
	{
		PlayerModelFree();
		return false;
	}

	StrList_Compress(&s_modelname);

	return true;
}

static qboolean
PlayerConfig_ScanDirectories(void)
{
	strlist_t dirs;
	qboolean result;

	// directory names
	dirs = PlayerDirectoryList();
	if (!dirs.num)
	{
		Com_Printf("No valid player directories found.\n");
		return false;
	}

	// valid models
	result = PlayerModelList(&dirs);

	if (!result)
	{
		Com_Printf("No valid player models found.\n");
	}

	StrList_Free(&dirs);

	return result;
}

static void
ListModels_f(void)
{
	PlayerConfig_ScanDirectories();

	for (size_t i = 0; i < s_modelname.num; i++)
	{
		for (size_t j = 0; j < s_skinnames[i].num; j++)
		{
			Com_Printf("%s/%s\n", s_modelname.data[i], s_skinnames[i].data[j]);
		}
	}

	PlayerModelFree();
}

static int
CurrentRateIndex(void)
{
	int i, curr_rate;

	curr_rate = Cvar_VariableValue("rate");

	for (i = 0; i < ARRLEN(rate_tbl); i++)
	{
		if (rate_tbl[i] == curr_rate)
		{
			break;
		}
	}

	return i;
}

static void
PlayerConfig_Layout(menuframework_s *m)
{
	const float scale = SCR_GetMenuScale();

	m->x = viddef.width / 2 - 112 * scale;	/* the 19 letters of the last row end in the middle, where the model's box begins */
	m->y = viddef.height / (2 * scale) - 97;
	s_player_icon_bitmap.generic.x = ((viddef.width / scale - 95) / 2) - 104;
	s_player_icon_bitmap.generic.y = ((viddef.height / (2 * scale))) - 72;
	s_player_model_title.generic.x = -8 * scale;
	s_player_model_box.generic.x = -56 * scale;
	s_player_skin_title.generic.x = -16 * scale;
	s_player_skin_box.generic.x = -56 * scale;
	s_player_hand_title.generic.x = 32 * scale;
	s_player_handedness_box.generic.x = -56 * scale;
	s_player_rate_title.generic.x = 56 * scale;
	s_player_rate_box.generic.x = -56 * scale;
	s_player_download_action.generic.x = -24 * scale;
}

static qboolean
PlayerConfig_MenuInit(void)
{
	cvar_t *hand = Cvar_Get( "hand", "0", CVAR_USERINFO | CVAR_ARCHIVE );
	static const char *handedness[] = { "right", "left", "center", NULL};
	char mdlname[MAX_QPATH];
	const char *imgname;
	char *slash;
	int mdlindex, imgindex;

	if (!PlayerConfig_ScanDirectories())
	{
		Menu_StartPopup(&m_popup,
			"No player models\nwere found", 3000);
	}

	Q_strlcpy(mdlname, Cvar_VariableString("skin"), sizeof(mdlname));
	s_player_skin_by_server = Cvar_ServerWrote("skin");

	slash = Q_strchrs(mdlname, "/\\");
	if (slash)
	{
		*slash = '\0';
		imgname = slash + 1;
	}
	else
	{
		strcpy(mdlname, "male");
		imgname = "grunt";
	}

	mdlindex = StrList_Find(&s_modelname, Q_stricmp, mdlname);
	if (mdlindex >= s_modelname.num)
	{
		mdlindex = 0;
	}

	imgindex = StrList_Find(&s_skinnames[mdlindex], Q_stricmp, imgname);
	if (imgindex >= s_skinnames[mdlindex].num)
	{
		imgindex = 0;
	}

	if (hand->value < 0 || hand->value > 2)
	{
		Cvar_SetByNobody("hand", "0");
	}

	s_player_config_menu.nitems = 0;
	s_player_config_menu.layout = PlayerConfig_Layout;
	s_player_config_menu.title = "Player setup";

	s_player_name_field.generic.type = MTYPE_FIELD;
	s_player_name_field.generic.name = "name";
	s_player_name_field.generic.callback = NULL;
	s_player_name_field.generic.x = 0;
	s_player_name_field.generic.y = 0;
	M_FieldFromCvar(&s_player_name_field, "name", 20, 20);

	s_player_icon_bitmap.generic.type = MTYPE_BITMAP;
	s_player_icon_bitmap.generic.flags = QMF_INACTIVE;
	s_player_icon_bitmap.generic.name = player_icon_path;
	s_player_icon_bitmap.generic.callback = NULL;
	s_player_icon_bitmap.focuspic = 0;

	s_player_model_title.generic.type = MTYPE_SEPARATOR;
	s_player_model_title.generic.name = "model";
	s_player_model_title.generic.y = 60;

	s_player_model_box.generic.type = MTYPE_SPINCONTROL;
	s_player_model_box.generic.y = 70;
	s_player_model_box.generic.callback = ModelCallback;
	s_player_model_box.generic.cursor_offset = -48;
	s_player_model_box.curvalue = mdlindex;
	s_player_model_box.itemnames = (const char**)s_modelname.data;

	s_player_skin_title.generic.type = MTYPE_SEPARATOR;
	s_player_skin_title.generic.name = "skin";
	s_player_skin_title.generic.y = 84;

	s_player_skin_box.generic.type = MTYPE_SPINCONTROL;
	s_player_skin_box.generic.y = 94;
	s_player_skin_box.generic.name = NULL;
	s_player_skin_box.generic.callback = SkinCallback;
	s_player_skin_box.generic.cursor_offset = -48;
	s_player_skin_box.curvalue = imgindex;
	s_player_skin_box.itemnames = (const char **)s_skinnames[mdlindex].data;

	/* initialize player icon */
	SkinCallback(&s_player_skin_box);

	s_player_hand_title.generic.type = MTYPE_SEPARATOR;
	s_player_hand_title.generic.name = "handedness";
	s_player_hand_title.generic.y = 108;

	s_player_handedness_box.generic.type = MTYPE_SPINCONTROL;
	s_player_handedness_box.generic.y = 118;
	s_player_handedness_box.generic.name = NULL;
	s_player_handedness_box.generic.cursor_offset = -48;
	s_player_handedness_box.generic.callback = HandednessCallback;
	s_player_handedness_box.curvalue = ClampCvar(0, 2, atof(Cvar_AfterLoan("hand", NULL, NULL)));
	s_player_handedness_box.itemnames = handedness;

	s_player_rate_title.generic.type = MTYPE_SEPARATOR;
	s_player_rate_title.generic.name = "connect speed";
	s_player_rate_title.generic.y = 156;

	s_player_rate_box.generic.type = MTYPE_SPINCONTROL;
	s_player_rate_box.generic.y = 166;
	s_player_rate_box.generic.name = NULL;
	s_player_rate_box.generic.cursor_offset = -48;
	s_player_rate_box.generic.callback = RateCallback;
	s_player_rate_box.curvalue = CurrentRateIndex();
	s_player_rate_box.itemnames = rate_names;

	s_player_download_action.generic.type = MTYPE_ACTION;
	s_player_download_action.generic.name = "download options...";
	s_player_download_action.generic.flags = QMF_LEFT_JUSTIFY;
	s_player_download_action.generic.y = 186;
	s_player_download_action.generic.statusbar = NULL;
	s_player_download_action.generic.callback = DownloadOptionsFunc;

	Menu_AddItem(&s_player_config_menu, &s_player_name_field);
	Menu_AddItem(&s_player_config_menu, &s_player_icon_bitmap);
	Menu_AddItem(&s_player_config_menu, &s_player_model_title);
	Menu_AddItem(&s_player_config_menu, &s_player_model_box);
	Menu_AddItem(&s_player_config_menu, &s_player_skin_title);
	Menu_AddItem(&s_player_config_menu, &s_player_skin_box);
	Menu_AddItem(&s_player_config_menu, &s_player_hand_title);
	Menu_AddItem(&s_player_config_menu, &s_player_handedness_box);
	Menu_AddItem(&s_player_config_menu, &s_player_rate_title);
	Menu_AddItem(&s_player_config_menu, &s_player_rate_box);
	Menu_AddItem(&s_player_config_menu, &s_player_download_action);
	Menu_Layout(&s_player_config_menu);

	return true;
}

extern float CalcFov(float fov_x, float w, float h);

/*
 * Model animation
 */
static void
PlayerConfig_AnimateModel(entity_t *entity, int count, int curTime)
{
	int startFrame, endFrame;

	if (!model_preview_start)
	{
		model_preview_start = Cvar_Get("cl_model_preview_start", "84", CVAR_ARCHIVE);
	}

	if (!model_preview_end)
	{
		model_preview_end = Cvar_Get("cl_model_preview_end", "94", CVAR_ARCHIVE);
	}

	startFrame = model_preview_start->value;
	endFrame = model_preview_end->value;

	if (startFrame >= 0 && endFrame > startFrame)
	{
		int i;

		for (i = 0; i < count; i++)
		{
			/* salute male 84..94 frame */
			entity[i].frame = (curTime / 100) % (endFrame - startFrame) + startFrame;
		}
	}
}

static void
PlayerConfig_ModelDraw(void)
{
	refdef_t refdef;
	float scale = SCR_GetMenuScale();
	entity_t entities[2];
	char scratch[MAX_QPATH];
	int i, curTime;
	const char *mdlname, *imgname;
	/* the lines of the box: 21, or what is free above the help line, which is one less under a notch at the largest size */
	const int lines = Q_min(21, (int)((viddef.height / scale - 18 - (s_player_config_menu.y + 15) + 0.5f) / 8) - 2);

	SelectedModelSkin(&mdlname, &imgname);
	if (!mdlname || !imgname)
	{
		return;
	}

	memset(&refdef, 0, sizeof(refdef));

	refdef.x = viddef.width / 2 + 8 * scale;
	refdef.y = (s_player_config_menu.y + 20) * scale;	/* level with the icon, but for the 5 units that the help line needs */
	refdef.width = 144 * scale;
	refdef.height = lines * 8 * scale;
	refdef.fov_x = 40;
	refdef.fov_y = CalcFov(refdef.fov_x, (float)refdef.width, (float)refdef.height);
	refdef.time = cls.realtime * 0.001f;

	memset(&entities, 0, sizeof(entities));

	Com_sprintf(scratch, sizeof(scratch), "players/%s/tris.md2", mdlname);
	entities[0].model = R_RegisterModel(scratch);

	Com_sprintf(scratch, sizeof(scratch), "players/%s/%s.pcx", mdlname,
		imgname);
	entities[0].skin = R_RegisterSkin(scratch);

	curTime = Sys_Milliseconds();

	/* multiplayer weapons loaded */
	if (num_cl_weaponmodels)
	{
		int weapon_id;

		/* change weapon every 3 rounds */
		weapon_id = curTime / 9000;

		weapon_id = weapon_id % num_cl_weaponmodels;
		/* show weapon also */
		Com_sprintf(scratch, sizeof(scratch),
			"players/%s/%s", mdlname, cl_weaponmodels[weapon_id]);
		entities[1].model = R_RegisterModel(scratch);
	}

	/* no such weapon model */
	if (!entities[1].model)
	{
		/* show weapon also */
		Com_sprintf(scratch, sizeof(scratch),
			"players/%s/weapon.md2", mdlname);
		entities[1].model = R_RegisterModel(scratch);
	}

	curTime = curTime % 3000;
	for (i = 0; i < 2; i++)
	{
		entities[i].flags = RF_FULLBRIGHT;
		entities[i].origin[0] = 80;
		entities[i].origin[1] = 0;
		entities[i].origin[2] = 0;
		VectorCopy(entities[i].origin, entities[i].oldorigin);
		entities[i].frame = 0;
		entities[i].oldframe = 0;
		entities[i].backlerp = 0.0;
		// one full turn is 3s = 3000ms => 3000/360 deg per millisecond
		entities[i].angles[1] = (float)curTime/(3000.0f/360.0f);
	}

	PlayerConfig_AnimateModel(entities, 2, curTime);

	refdef.areabits = 0;
	refdef.num_entities = (entities[1].model) ? 2 : 1;
	refdef.entities = entities;
	refdef.lightstyles = NULL;
	refdef.rdflags = RDF_NOWORLDMODEL;

	/* in the middle 320 by 240 units: their right half, beside "download options..." */
	M_DrawTextBox(160, s_player_config_menu.y + 15 - (int)((viddef.height / scale - 240) / 2),
	  144 / 8, lines);	/* not from refdef's pixels, which are cut: at a scale with a fraction that is a row less */
	refdef.height += 4 * scale;

	R_RenderFrame(&refdef);
}

static void
PlayerConfig_MenuDraw(menuframework_s *m)
{
	PlayerConfig_ModelDraw();
	Default_MenuDraw(m);
}

static void
PlayerConfig_MenuClose(menuframework_s *m)
{
	const char *mdl, *img;

	M_FieldToCvar(&s_player_name_field, "name");

	SelectedModelSkin(&mdl, &img);
	if (mdl && img)
	{
		char skin[MAX_QPATH];

		Com_sprintf(skin, sizeof(skin), "%s/%s", mdl, img);

		/* The names are those of files, which a server can send. The
		   value counts as a server's, whoever picked it, if the model's
		   name is no single word to a line, or if the image's holds a
		   '$', a ';' or a line break: a ';' ends a line too. A blank in
		   the image's name does not matter: the model's name and the '/'
		   stand before it, so what follows it is never a line's first
		   word (FIX454). A skin that a server set stays the server's
		   until the player picks one (FIX443). */
		const int whose = (s_player_model_box.generic.touched ||
				s_player_skin_box.generic.touched) ? TEXT_PLAYER : s_player_skin_by_server;

		Cvar_SetBack("skin", skin, (!whose &&
				(!Cmd_NameIsWord(mdl) || strpbrk(img, "$;\n\r"))) ? TEXT_SERVER : whose);
	}

	PlayerModelFree();          // free player skins, models and directories
}

static void
M_Menu_PlayerConfig_f(void)
{
	if (!PlayerConfig_MenuInit())
	{
		Menu_SetStatusBar(&s_multiplayer_menu, "no valid player models found");
		return;
	}

	Menu_SetStatusBar(&s_multiplayer_menu, NULL);
	s_player_config_menu.draw  = PlayerConfig_MenuDraw;
	s_player_config_menu.key   = Default_MenuKey;
	s_player_config_menu.close = PlayerConfig_MenuClose;

	M_PushMenu(&s_player_config_menu);
}

/*
 * QUIT MENU
 */

menuframework_s s_quit_menu;

static const char *
M_Quit_Key(menuframework_s *m, int key)
{
	int menu_key = Key_GetMenuKey(key);
	switch (menu_key)
	{
	case K_ESCAPE:
	case 'n':
	case 'N':
		M_PopMenu(false);
		break;

	case K_ENTER:
	case 'Y':
	case 'y':
		cls.key_dest = key_console;
		CL_Quit_f();
		break;

	default:
		break;
	}

	return NULL;
}

static void
M_Quit_Draw(menuframework_s *m)
{
	int w, h;
	float scale = SCR_GetMenuScale();
	menurect_t in;

	/* whole, below the camera of a Mac (FIX578) */
	Menu_Frame(m, &in);
	Draw_GetPicSize(&w, &h, "quit");

	if (h * scale > in.h && in.h > 0)
	{
		scale = (float)in.h / h;
	}

	Draw_PicScaled((viddef.width - w * scale) / 2, in.y + (in.h - h * scale) / 2, "quit", scale);
}

static void
M_Menu_Quit_f(void)
{
	s_quit_menu.draw = M_Quit_Draw;
	s_quit_menu.key  = M_Quit_Key;

	M_PushMenu(&s_quit_menu);
}

#ifdef YQ2_INPUT_PROBE
/*
 * Test builds only (TASK23, built with -DYQ2_INPUT_PROBE). "menu_probe
 * state" prints where the menu is; "menu_probe walk" visits every screen
 * reachable from the main menu with only the six inputs of the Siri Remote
 * (up, down, left, right, select and back: K_UPARROW, K_DOWNARROW,
 * K_LEFTARROW, K_RIGHTARROW, K_ENTER, K_ESCAPE, through M_Keydown as a key
 * press reaches it). On each screen it requires every selectable item to
 * be reached with down and with up, select on every action item (a screen
 * it opens is walked the same way), and back to leave every screen it
 * opened. On the four binding screens select must enter bind mode and
 * back must leave it, binding nothing; any other greyed item must do
 * nothing on select. Select changes settings and queues commands (a new game, a
 * connect): the walk drops what was queued and ends the run with quit.
 */
extern sizebuf_t cmd_text; /* src/common/cmdparser.c: what select queued */

static menuframework_s *walk_seen[128];
static int walk_nseen, walk_fail, walk_presses, walk_bound, walk_greyset;
static int walk_path[MAX_MENU_DEPTH];

static void
Walk_Key(int key)
{
	/* a popup (the server search's) ends with time, and no time passes
	   inside the walk, which runs from the command line before the first
	   frame: every key would only close it (Default_MenuKey) */
	if (Menu_PopupActive(&m_popup))
	{
		Menu_ClosePopup(&m_popup);
	}

	walk_presses++;
	M_Keydown(key);
}

static const char *
Walk_Name(const menuframework_s *m)
{
	if (m->banner)
	{
		return m->banner;
	}

	if (m->nitems > 0 && ((const menucommon_s *)m->items[0])->name)
	{
		return ((const menucommon_s *)m->items[0])->name;
	}

	return "(unnamed)";
}

/* a slider or a list with a page behind it, which opens whether its value is greyed or not (Menu_OpenRow) */
static qboolean
Walk_Door(const menucommon_s *it)
{
	return it->open && !(it->flags & QMF_SHUT);
}

static qboolean
Walk_Selectable(const menuframework_s *m, int i)
{
	const menucommon_s *it = (const menucommon_s *)m->items[i];

	return it->type != MTYPE_SEPARATOR && !(it->flags & QMF_INACTIVE);
}

/* a hash of every key's binding, to see one change */
static unsigned
Walk_Bindings(void)
{
	unsigned h = 2166136261u;
	const char *s;
	int k;

	for (k = 0; k < K_LAST; k++)
	{
		for (s = keybindings[k] ? keybindings[k] : ""; *s; s++)
		{
			h = (h ^ (unsigned char)*s) * 16777619u;
		}

		h = (h ^ 0xff) * 16777619u;
	}

	return h;
}

/* one of the four key and controller binding screens, by its key function */
static qboolean
Walk_BindingScreen(const menuframework_s *m)
{
	return m->key == Keys_MenuKey || m->key == MultiplayerKeys_MenuKey ||
		m->key == ControllerButtons_MenuKey;
}

/* the screen at <depth> is on top, as it was */
static qboolean
Walk_On(const menuframework_s *m, int depth)
{
	return m_menudepth == depth && m_layers[depth - 1] == m;
}

/* down until the cursor is on item <i>; false when it is never reached */
static qboolean
Walk_GoTo(menuframework_s *m, int depth, int i)
{
	int k;

	for (k = 0; k <= m->nitems && m->cursor != i && Walk_On(m, depth); k++)
	{
		Walk_Key(K_DOWNARROW);
	}

	return Walk_On(m, depth) && m->cursor == i;
}

/* the main menu, then select along walk_path to <depth>; false when the path is gone */
static qboolean
Walk_Reopen(int depth)
{
	int l;

	M_ForceMenuOff();
	M_Menu_Main_f();

	for (l = 1; l < depth; l++)
	{
		if (!Walk_GoTo(m_layers[l - 1], l, walk_path[l - 1]))
		{
			return false;
		}

		Walk_Key(K_ENTER);

		if (m_menudepth != l + 1)
		{
			return false;
		}
	}

	return true;
}

static void
Walk_Screen(int depth)
{
	menuframework_s *m = m_layers[depth - 1];
	qboolean seen[64];
	int i, k, n;

	Com_Printf("menu_probe: screen %d '%s' at depth %d, %d items\n",
			walk_nseen, Walk_Name(m), depth, m->nitems);

	if (walk_nseen < (int)(sizeof(walk_seen) / sizeof(walk_seen[0])))
	{
		walk_seen[walk_nseen++] = m;
	}

	/* every selectable item is reached with down, and with up */
	for (k = 0; k < 2 && m->nitems > 0; k++)
	{
		memset(seen, 0, sizeof(seen));

		for (i = 0; i <= m->nitems && Walk_On(m, depth); i++)
		{
			if (m->cursor >= 0 && m->cursor < m->nitems)
			{
				seen[m->cursor] = true;
			}

			Walk_Key(k ? K_UPARROW : K_DOWNARROW);
		}

		if (!Walk_On(m, depth))
		{
			Com_Printf("menu_probe: FAIL: %s on '%s' left the screen\n", k ? "up" : "down", Walk_Name(m));
			walk_fail++;

			if (!Walk_Reopen(depth))
			{
				return;
			}
		}

		for (i = 0; i < m->nitems; i++)
		{
			if (Walk_Selectable(m, i) && !seen[i])
			{
				Com_Printf("menu_probe: FAIL: item %d '%s' of '%s' is not reached with %s\n", i,
						((menucommon_s *)m->items[i])->name ? ((menucommon_s *)m->items[i])->name : "",
						Walk_Name(m), k ? "up" : "down");
				walk_fail++;
			}
		}
	}

	/*
	 * TASK196 (HD5): every greyed setting (a spin control or a slider; the
	 * binding screens' dark labels are not greyed settings) is shown with
	 * its reason, and select, left and right change nothing: not its value
	 * (the slider's cvar, the list's choice), the screen, the cursor, the
	 * status bar or the commands queued. Select opens the page behind one
	 * (TASK384), with the items below.
	 */
	for (i = 0; i < m->nitems && !Walk_BindingScreen(m); i++)
	{
		menucommon_s *it = (menucommon_s *)m->items[i];
		const char *statusbar;
		char value[64];
		int cursor, queued, k;

		if (!Walk_Selectable(m, i) || !(it->flags & QMF_GRAYED) ||
			(it->type != MTYPE_SPINCONTROL && it->type != MTYPE_SLIDER))
		{
			continue;
		}
		if (!Walk_GoTo(m, depth, i))
		{
			Com_Printf("menu_probe: FAIL: item %d of '%s' is not reached\n", i, Walk_Name(m));
			walk_fail++;
			continue;
		}

		Com_Printf("menu_probe: item %d '%s' of '%s' is greyed: %s\n", i, it->name ? it->name : "",
				Walk_Name(m), it->statusbar ? it->statusbar : "(no reason)");
		if (!it->statusbar || !it->statusbar[0])
		{
			Com_Printf("menu_probe: FAIL: greyed item %d '%s' of '%s' has no reason\n", i,
					it->name ? it->name : "", Walk_Name(m));
			walk_fail++;
		}

		if (it->type == MTYPE_SLIDER)
		{
			Q_strlcpy(value, ((menuslider_s *)it)->cvar ? Cvar_VariableString(((menuslider_s *)it)->cvar) : "",
					sizeof(value));
		}
		else
		{
			Com_sprintf(value, sizeof(value), "%d", ((menulist_s *)it)->curvalue);
		}
		cursor = m->cursor;
		statusbar = m->statusbar;
		queued = cmd_text.cursize;

		for (k = Walk_Door(it); k < 3 && Walk_On(m, depth); k++)
		{
			Walk_Key((k == 0) ? K_ENTER : ((k == 1) ? K_LEFTARROW : K_RIGHTARROW));
		}

		if (!Walk_On(m, depth) || m->cursor != cursor || m->statusbar != statusbar || cmd_text.cursize != queued ||
			strcmp(value, (it->type == MTYPE_SLIDER) ? (((menuslider_s *)it)->cvar ?
				Cvar_VariableString(((menuslider_s *)it)->cvar) : "") :
				va("%d", ((menulist_s *)it)->curvalue)))
		{
			Com_Printf("menu_probe: FAIL: greyed setting %d '%s' of '%s' changed on select, left or right\n", i,
					it->name ? it->name : "", Walk_Name(m));
			walk_fail++;
			cmd_text.cursize = queued;

			if (!Walk_On(m, depth) && !Walk_Reopen(depth))
			{
				return;
			}
			continue;
		}
		walk_greyset++;
	}

	/* select on every action item, and on a row with a page behind it; a screen it opens is walked, then left with back */
	for (i = 0; i < m->nitems; i++)
	{
		menucommon_s *it = (menucommon_s *)m->items[i];
		menuframework_s *child;
		const char *statusbar = NULL;
		unsigned binds = 0;
		qboolean binding, grayed;
		int cursor = -1, queued = 0;

		if (!Walk_Selectable(m, i) || (it->type != MTYPE_ACTION && it->type != MTYPE_BITMAP && !Walk_Door(it)))
		{
			continue;
		}

		if (!Walk_GoTo(m, depth, i))
		{
			Com_Printf("menu_probe: FAIL: item %d of '%s' is not reached\n", i, Walk_Name(m));
			walk_fail++;
			continue;
		}

		/* an item of a binding screen is a binding item whatever its
		   flags: those screens set QMF_GRAYED on every item (upstream's
		   dark label), and their handlers do not read it */
		binding = Walk_BindingScreen(m);

		if (binding)
		{
			grayed = false;
			binds = Walk_Bindings();
		}
		else if ((it->flags & QMF_GRAYED) && !it->open)
		{
			/* greyed, never hidden: reached, shown with its reason, and
			   select does nothing on it (Menu_SelectItem) */
			Com_Printf("menu_probe: item %d '%s' of '%s' is greyed: %s\n", i, it->name ? it->name : "",
					Walk_Name(m), it->statusbar ? it->statusbar : "(no reason)");
			/* TASK196 (HD5): a greyed item says why */
			if (!it->statusbar || !it->statusbar[0])
			{
				Com_Printf("menu_probe: FAIL: greyed item %d '%s' of '%s' has no reason\n", i,
						it->name ? it->name : "", Walk_Name(m));
				walk_fail++;
			}
			grayed = true;
			cursor = m->cursor;
			statusbar = m->statusbar;
			binds = Walk_Bindings();
			queued = cmd_text.cursize;
		}
		else
		{
			grayed = false;
		}

		Walk_Key(K_ENTER);

		/* select on a greyed item changes nothing: the screen, the cursor,
		   the status bar, bind mode, a binding and the command buffer
		   are as they were */
		if (grayed && (!Walk_On(m, depth) || menukeyitem_bind || m->cursor != cursor ||
				m->statusbar != statusbar || Walk_Bindings() != binds || cmd_text.cursize != queued))
		{
			Com_Printf("menu_probe: FAIL: greyed item %d '%s' of '%s' did something on select:%s%s%s%s%s%s\n",
					i, it->name ? it->name : "", Walk_Name(m),
					!Walk_On(m, depth) ? " left the screen" : "", menukeyitem_bind ? " bind mode" : "",
					m->cursor != cursor ? " cursor" : "", m->statusbar != statusbar ? " status bar" : "",
					Walk_Bindings() != binds ? " a binding" : "", cmd_text.cursize != queued ? " queued" : "");
			walk_fail++;
		}

		if (binding)
		{
			/* select on a binding item enters bind mode, and back leaves it
			   binding nothing: no binding changes and nothing is queued */
			if (!Walk_On(m, depth) || !menukeyitem_bind)
			{
				Com_Printf("menu_probe: FAIL: binding item %d '%s' of '%s' did not enter bind mode on select\n",
						i, it->name ? it->name : "", Walk_Name(m));
				walk_fail++;
			}
			else
			{
				queued = cmd_text.cursize;
				Walk_Key(K_ESCAPE);

				if (!Walk_On(m, depth) || menukeyitem_bind || Walk_Bindings() != binds ||
						cmd_text.cursize != queued)
				{
					Com_Printf("menu_probe: FAIL: binding item %d '%s' of '%s': back did not cancel bind mode:%s%s%s%s\n",
							i, it->name ? it->name : "", Walk_Name(m),
							!Walk_On(m, depth) ? " left the screen" : "", menukeyitem_bind ? " bind mode" : "",
							Walk_Bindings() != binds ? " a binding" : "", cmd_text.cursize != queued ? " queued" : "");
					walk_fail++;
				}
				else
				{
					walk_bound++;
				}
			}
		}

		if (menukeyitem_bind)
		{
			/* bind mode still on: back cancels it */
			Walk_Key(K_ESCAPE);
		}

		if (m_menudepth == depth + 1 && m_layers[depth - 1] == m)
		{
			child = m_layers[depth];
			walk_path[depth - 1] = i;

			for (n = 0; n < walk_nseen && walk_seen[n] != child; n++)
			{
			}

			if (n == walk_nseen)
			{
				Walk_Screen(depth + 1);
			}

			if (m_menudepth == depth + 1 && m_layers[depth] == child)
			{
				Walk_Key(K_ESCAPE);
			}

			if (!Walk_On(m, depth))
			{
				Com_Printf("menu_probe: FAIL: '%s' is not left with back\n", Walk_Name(child));
				walk_fail++;
			}
		}

		if (!Walk_On(m, depth) && !Walk_Reopen(depth))
		{
			Com_Printf("menu_probe: FAIL: '%s' cannot be reached again\n", Walk_Name(m));
			walk_fail++;
			return;
		}
	}
}

static void
M_Probe_f(void)
{
	menuframework_s *m = M_GetActiveMenu();

	if (!strcmp(Cmd_Argv(1), "state"))
	{
		const menucommon_s *it = m ? (const menucommon_s *)Menu_ItemAtCursor(m) : NULL;

		Com_Printf("menu_probe: key_dest %d, depth %d, screen '%s', cursor %d '%s'%s%s\n",
				cls.key_dest, m_menudepth, m ? Walk_Name(m) : "", m ? m->cursor : -1,
				it && it->name ? it->name : "", it && (it->flags & QMF_GRAYED) ? " (greyed)" : "",
				menukeyitem_bind ? ", bind mode" : "");
		return;
	}

	if (strcmp(Cmd_Argv(1), "walk"))
	{
		Com_Printf("Usage: menu_probe state|walk\n");
		return;
	}

	walk_nseen = walk_fail = walk_presses = walk_bound = walk_greyset = 0;
	Com_Printf("menu_probe: walk at cls.realtime %d\n", cls.realtime);
	M_ForceMenuOff();
	M_Menu_Main_f();
	Walk_Screen(1);

	if (Walk_On(m_layers[0], 1))
	{
		Walk_Key(K_ESCAPE);
	}

	if (m_menudepth != 0)
	{
		Com_Printf("menu_probe: FAIL: the main menu is not left with back\n");
		walk_fail++;
	}

	Com_Printf("menu_probe: %d binding items entered bind mode on select and left it with back\n", walk_bound);
	Com_Printf("menu_probe: %d greyed settings changed nothing on select, left and right\n", walk_greyset);
	Com_Printf("menu_probe: walk %s: %d screens, %d key presses, %d failures\n",
			walk_fail ? "FAIL" : "ok", walk_nseen, walk_presses, walk_fail);

	/* drop what the selects queued (a map, a connect), then end the run */
	Cbuf_CopyToDefer();
	Cbuf_AddText("quit\n");
}
#endif

void
M_Init(void)
{
	char cursorname[MAX_QPATH];
	int w = 0;
	int h = 0;

#ifdef YQ2_INPUT_PROBE
	Cmd_AddCommand("menu_probe", M_Probe_f);
#endif

	Cmd_AddCommand("playermodels", ListModels_f);
	RTPreset_Init();   /* rt_preset and rt_ab (TASK195) */
	Optimize_Init();   /* the command "optimize" (TASK374) */
	Optimize_SetSpeedShow(M_Menu_GfxSpeed_f);   /* its end opens the presets' page */

	Cmd_AddCommand("menu_main", M_Menu_Main_f);
	Cmd_AddCommand("menu_game", M_Menu_Game_f);
	Cmd_AddCommand("menu_loadgame", M_Menu_LoadGame_f);
	Cmd_AddCommand("menu_savegame", M_Menu_SaveGame_f);
	Cmd_AddCommand("menu_joinserver", M_Menu_JoinServer_f);
	Cmd_AddCommand("menu_addressbook", M_Menu_AddressBook_f);
	Cmd_AddCommand("menu_startserver", M_Menu_StartServer_f);
	Cmd_AddCommand("menu_dmoptions", M_Menu_DMOptions_f);
	Cmd_AddCommand("menu_playerconfig", M_Menu_PlayerConfig_f);
	Cmd_AddCommand("menu_downloadoptions", M_Menu_DownloadOptions_f);
	Cmd_AddCommand("menu_credits", M_Menu_Credits_f);
	Cmd_AddCommand("menu_mods", M_Menu_Mods_f);
	Cmd_AddCommand("menu_multiplayer", M_Menu_Multiplayer_f);
	Cmd_AddCommand("menu_multiplayer_keys", M_Menu_Multiplayer_Keys_f);
	Cmd_AddCommand("menu_video", M_Menu_Video_f);
	Cmd_AddCommand("menu_options", M_Menu_Options_f);
	Cmd_AddPlayerCommand("vid_preset", VID_Preset_f, "vid_preset: refused from a server's or a demo's text\n");
	Cmd_AddCommand("menu_keys", M_Menu_Keys_f);
	Cmd_AddCommand("menu_joy", M_Menu_Joy_f);
	Cmd_AddCommand("menu_gyro", M_Menu_Gyro_f);
	Cmd_AddCommand("menu_buttons", M_Menu_ControllerButtons_f);
	Cmd_AddCommand("menu_altbuttons", M_Menu_ControllerAltButtons_f);
	Cmd_AddCommand("menu_sticks", M_Menu_Stick_f);
	Cmd_AddCommand("menu_quit", M_Menu_Quit_f);

	/* a page of saved games takes a key before its first frame here (LoadSave_MenuKey) */
	Q_strlcpy(m_loadsave_shown, FS_Gamedir(), sizeof(m_loadsave_shown));

	/* initialize the server address book cvars (adr0, adr1, ...)
	 * so the entries are not lost if you don't open the address book */
	for (int index = 0; index < NUM_ADDRESSBOOK_ENTRIES; index++)
	{
		char buffer[20];
		Com_sprintf(buffer, sizeof(buffer), "adr%d", index);
		Cvar_Get(buffer, "", CVAR_ARCHIVE);
	}

	/* the player's values from before a graphics preset (TASK354): archived
	 * here, at the client's start, so the value config.cfg set is written
	 * again at quit whether or not the video menu is opened */
	Cvar_Get("vid_preset_saved", "", CVAR_ARCHIVE);   /* VIDGFX_SAVED_CVAR */
	Cvar_Get("vid_gpu_speed", "", CVAR_ARCHIVE);      /* VIDGFX_SPEED_CVAR (TASK374), for the same reason */

	// cache the cursor frames
	for (int i = 0; i < NUM_CURSOR_FRAMES; i++)
	{
		Com_sprintf(cursorname, sizeof(cursorname), "m_cursor%d", i);
		Draw_FindPic(cursorname);
		Draw_GetPicSize(&w, &h, cursorname);

		if (w > m_cursor_width)
		{
			m_cursor_width = w;
		}
	}
}

static unsigned m_looks;	/* the last number given to a look (M_PageNumber) */

static qboolean
M_IsShown(void)
{
	const touch_t *t = IN_TouchState(false);

	/* the layout is floats alone, made anew from the same numbers each time (Touch_MakeLayout) */
	return m_shown.page == m_pagenumber && m_shown.boxes == m_popup.opened &&
		m_shown.box == Menu_PopupActive(&m_popup) && m_shown.scale == SCR_GetMenuScale() &&
		m_shown.width == viddef.width && m_shown.height == viddef.height &&
		m_shown.pad_hidden == t->hidden && !memcmp(&m_shown.pad, &t->layout, sizeof(m_shown.pad));
}

/*
 * Asked in each frame that draws it: true once it has been on the screen for
 * UNSEEN_MS. That counts from the turn of the client after the one that drew
 * it first: a line of a server's may hold that turn up, behind cls.realtime
 * and before the frame (snd_restart). And it ends with a turn that began
 * later than that, so a key pressed in one that was held up comes too early.
 */
static qboolean
M_Seen(menulook_t *l)
{
	if (!l->drawn)
	{
		l->drawn = cls.realtime;
		l->since = 0;
	}
	else if (!l->since)
	{
		l->since = (cls.realtime != l->drawn) ? cls.realtime : 0;
	}
	else
	{
		return (unsigned)cls.realtime - (unsigned)l->since > UNSEEN_MS;	/* also if the clock was set back */
	}

	return false;
}

/* the panel of a Video page and the view beside it, for the frame and the touch pad as they are now */
static qboolean
M_PlacePreview(const menuframework_s *menu)
{
	touch_draw_t pad[TOUCH_MAX_DRAW];
	menurect_t keys[TOUCH_MAX_DRAW];
	float ppp;
	int n;

	if (!menu || !menu->preview)
	{
		return false;
	}

	n = IN_TouchOverlay(pad, TOUCH_MAX_DRAW, &ppp);

	for (int i = 0; i < n; i++)
	{
		/* with its outline, 2 pixels wide (SCR_DrawTouch) */
		const int x = (int)floorf(pad[i].r.x) - 2, y = (int)floorf(pad[i].r.y) - 2;

		keys[i] = (menurect_t){ x, y, (int)ceilf(pad[i].r.x + pad[i].r.w) + 2 - x, (int)ceilf(pad[i].r.y + pad[i].r.h) + 2 - y };
	}

	Menu_PreviewPlace(&menu_preview, viddef.width, viddef.height, SCR_GetMenuScale(), keys, n);
	return menu_preview.on;
}

qboolean
M_PreviewShown(void)
{
	return cls.key_dest == key_menu && M_PlacePreview(M_GetActiveMenu());
}

/* the words about the picture, on a bar at its foot */
static void
M_DrawPreviewLine(void)
{
	const menurect_t *in = &menu_preview.line;
	const float scale = SCR_GetMenuScale();
	qboolean view;
	const char *text = VID_MenuPreviewLine(&view);
	const int high = M_WrapIn(in, text, 0, false) - 2;
	const int y = (int)((in->y + in->h) / scale) - high;

	if (text[0])
	{
		Draw_Fill(in->x, (int)(y * scale), in->w, (int)(high * scale), 0);
		M_WrapIn(in, text, y, true);
	}
}

void
M_Draw(void)
{
	qboolean preview, view = true;
	const qboolean went = m_shown.box && m_popup.string && !Menu_PopupActive(&m_popup);
	const touch_t *t;
	menuframework_s *menu;

	if (cls.key_dest != key_menu)
	{
		return;
	}

	/* where this frame lies: the last finger may have come before a turn */
	t = IN_TouchState(true);

	if (!M_IsShown() && ((!went && !m_boxlook.drawn) || M_Seen(&m_boxlook)))
	{
		m_boxlook.drawn = 0;
		m_shown.page = m_pagenumber;
		m_shown.boxes = m_popup.opened;
		m_shown.box = Menu_PopupActive(&m_popup);
		m_shown.scale = SCR_GetMenuScale();
		m_shown.width = viddef.width;
		m_shown.height = viddef.height;
		m_shown.pad = t->layout;
		m_shown.pad_hidden = t->hidden;
		m_shown.look = ++m_looks;
	}

	menu = M_GetActiveMenu();
	preview = M_PlacePreview(menu);

	if (preview)
	{
		VID_MenuPreviewLine(&view);
	}

	/* dim everything behind it down, but for a page that previews the
	   3D view behind it (TASK194's ray-tracing screen, and beside the
	   panel of every Video page, TASK390) */
	if (cl.cinematictime > 0)
	{
		Draw_Fill(0, 0, viddef.width, viddef.height, 0);
	}

	/* no game is behind it: nothing that was drawn there stands for one */
	else if (preview && !view)
	{
		Draw_Fill(0, 0, viddef.width, viddef.height, 0);
	}

	else if (!preview && !(menu && menu->keepview))
	{
		Draw_FadeScreen();
	}

	if (preview)
	{
		Draw_Fill(menu_preview.panel.x, menu_preview.panel.y, menu_preview.panel.w, menu_preview.panel.h, 0);
	}

	if (menu && menu->draw)
	{
		Menu_FollowWindow(menu);

		if (M_Seen(&m_pagelook))
		{
			m_unseen[m_menudepth - 1] = false;
		}

		/* before the page, whose message box may lie over it */
		if (preview)
		{
			M_DrawPreviewLine();
		}

		menu->draw(menu);
	}

	/* delay playing the enter sound until after the
	   menu has been drawn, to avoid delay while
	   caching images */
	if (m_entersound)
	{
		S_StartLocalSound(menu_in_sound);
		m_entersound = false;
	}
}

/*
 * Where the mouse button M_Keydown gets next was pressed, in viddef pixels.
 * Set only where the platform gives a press a place to be taken at its word
 * (visionOS, IN_MenuPointer in sdl3.c); without it a button is Enter.
 */
static qboolean m_pointer, m_pointer_unseen;
static float m_pointer_x, m_pointer_y;

void
M_PointerPos(qboolean known, float x, float y)
{
	m_pointer = known;
	m_pointer_unseen = false;
	m_pointer_x = x;
	m_pointer_y = y;
}

/* the press just placed is on a page that no frame has shown: it does nothing */
void
M_PointerUnseen(void)
{
	m_pointer_unseen = true;
}

/* a press at x, y; key is what a screen that waits for a key gets */
static const char *
M_PointerKey(menuframework_s *menu, int key, float x, float y)
{
	/* a binding screen that waits for a key: the button is the answer */
	if (menukeyitem_bind && menu->cursordraw == KeyCursorDrawFunc)
	{
		return menu->key(menu, key);
	}

	if (Menu_PopupActive(&m_popup))
	{
		Menu_ClosePopup(&m_popup);
		return NULL;
	}

	/* "are you sure you want to delete?" is about the current save: a press
	   on it is yes, anywhere else no, and the cursor never moves off it */
	if (menukeyitem_delete && (menu == &s_loadgame_menu || menu == &s_savegame_menu))
	{
		const int hit = Menu_HitTest(menu, x, y, SCR_GetMenuScale());

		return menu->key(menu, (hit >= 0 && hit == menu->cursor) ? K_ENTER : K_ESCAPE);
	}

	/* on the picture beside a Video page: the preset that waits is shown there */
	for (int i = 0; menu->preview && menu_preview.on && i < menu_preview.nviews; i++)
	{
		const menurect_t *r = &menu_preview.view[i];

		if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h)
		{
			return VID_MenuPreviewPress() ? menu_move_sound : NULL;
		}
	}

	return Menu_PointerPress(menu, x, y);
}

/*
 * True where Esc is more than a step back: it ends a run of the upscaler. On
 * a page that the player has not seen it waits then (M_Keydown, M_UnseenPress),
 * but for one under the loading picture, which may stand for two minutes.
 */
static qboolean
M_EscEndsRun(void)
{
	return !cls.disable_screen && M_UpscalePageShown() && CL_UpscaleRunning();
}

/*
 * Each key, button, typed letter and mouse press in a menu comes here, and a
 * finger's tap to M_Tap. A page that the player has not seen, because a
 * server's line brought it up, takes none of them but Esc before it has been
 * on the screen for UNSEEN_MS: they were meant for something else (FIX523).
 */
void
M_Keydown(int key)
{
	menuframework_s *menu;

	menu = M_GetActiveMenu();

	if (menu && m_unseen[m_menudepth - 1])
	{
		if (Key_GetMenuKey(key) != K_ESCAPE || M_EscEndsRun())
		{
			return;
		}

		key = K_ESCAPE;	/* and not a button, which a wait for a key would bind */
	}

	if (menu && menu->key)
	{
		const char *s;

		if (m_pointer && key >= K_MOUSE1 && key <= K_MOUSE5)
		{
			s = m_pointer_unseen ? NULL : M_PointerKey(menu, key, m_pointer_x, m_pointer_y);
		}
		else
		{
			s = menu->key(menu, key);
		}

		if (s)
		{
			S_StartLocalSound(s);
		}
	}
}

/*
 * A finger's tap (iPhone and iPad, IN_TouchEvent in sdl3.c), in viddef
 * pixels: a press at that place. It is no key: a binding screen that waits
 * for one is left as Esc leaves it, with nothing bound. Its place is not
 * kept, so the next button is Enter on the current item, as ever. It is the
 * player's, whatever line runs, as a key is (IN_KeyEvent).
 */
void
M_Tap(float x, float y)
{
	menuframework_s *menu = M_GetActiveMenu();

	if (cls.key_dest == key_menu && menu && menu->key && !m_unseen[m_menudepth - 1])
	{
		const cbufline_t line = Cbuf_BeginKey();
		const char *s = M_PointerKey(menu, K_ESCAPE, x, y);

		Cbuf_EndKey(line);

		if (s)
		{
			S_StartLocalSound(s);
		}
	}
}

/*
 * A number that is another one when what a tap means may have changed since
 * a finger went down (Touch_SetPage): a menu opened or closed, another page
 * of saved games, a warning, a question or a wait for a key begun or ended
 * (M_SetArmed), a message box opened or ended (by its time too, which
 * nothing else tells), a server found, another list of a key preset to
 * confirm, another window or menu scale (the frame after it places the menu
 * again, Menu_FollowWindow), another safe rectangle (a half turn may move
 * that alone), another size or side of the touch pad, the loading picture over
 * it all or a new start of the renderer (M_Covered). Until a frame has shown
 * the change each answer is a new one, so that no tap acts on what the player
 * has not seen, and no button of the touch pad either (Touch_PressedOn), but
 * for the Menu button (IN_TouchMenuKey) and for Back (M_UnseenPress).
 * What is as the last frame showed it, with no page opened or left, no flag
 * changed, no box opened and no loading picture since, has that frame's
 * number, also when a size or a side was something else in between; no other
 * number comes twice. Where a frame finds the games of another directory for a
 * page of saved ones, the next frame is the one that counts (LoadSave_MenuDraw).
 */
unsigned
M_PageNumber(void)
{
	return M_IsShown() ? m_shown.look : ++m_looks;
}

/* the picture of the menu is gone from the screen, or was never there: the loading picture is over it, the renderer
   starts anew, "timerefresh" shows the world alone, or the app is in the background */
void
M_Covered(void)
{
	m_pagenumber++;
	m_pagelook.drawn = 0;
	m_boxlook.drawn = 0;
}

/*
 * A press of a button of the touch pad that is none for the look of the menu
 * now (Touch_PressedOn): it does nothing, but for Back. With touch alone Back
 * is the way out of the menu where no look counts as shown: the loading
 * picture may stand for two minutes, and a menu may look different in every
 * frame (FIX513). It comes as Esc and not as the pad's button, which a wait
 * for a key would bind: Esc selects nothing in any menu. A run of the upscaler
 * it ends under the picture alone (M_EscEndsRun). It does not go through
 * IN_KeyEvent, where Esc does nothing under the picture (Key_Event), so it
 * asks and marks here what that does.
 */
void
M_UnseenPress(int key)
{
	if (IN_InputOpen() && Key_GetMenuKey(key) == K_ESCAPE && !M_EscEndsRun())
	{
		const cbufline_t line = Cbuf_BeginKey();

		M_Keydown(K_ESCAPE);
		Cbuf_EndKey(line);
	}
}

/*
 * True when the menu on top has a text field under its cursor, so that
 * typed text goes to it (the on-screen keyboard of iOS, TASK150).
 */
qboolean
M_TextFieldActive(void)
{
	menuframework_s *menu = M_GetActiveMenu();
	menucommon_s *item;

	if (!menu)
	{
		return false;
	}

	item = (menucommon_s *)Menu_ItemAtCursor(menu);

	return item && item->type == MTYPE_FIELD;
}

void
M_Free(void)
{
	Mods_NamesFinish();
	CleanCachedMapsList();
	PlayerModelFree();
}
