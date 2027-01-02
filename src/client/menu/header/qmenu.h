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
 * The header file for the generic part of the menu system
 *
 * =======================================================================
 */

#ifndef CL_MENU_QMENU_H
#define CL_MENU_QMENU_H

extern const char *menu_in_sound;
extern const char *menu_move_sound;
extern const char *menu_out_sound;

#define RCOLUMN_OFFSET  16
#define LCOLUMN_OFFSET -16

#define MAXMENUITEMS 64

#define MTYPE_SLIDER        0
#define MTYPE_LIST          1
#define MTYPE_ACTION        2
#define MTYPE_SPINCONTROL   3
#define MTYPE_SEPARATOR     4
#define MTYPE_FIELD         5
#define MTYPE_BITMAP        6

#define QMF_LEFT_JUSTIFY        0x00000001
#define QMF_GRAYED              0x00000002
#define QMF_NUMBERSONLY         0x00000004
#define QMF_HIGHLIGHT_IF_FOCUS  0x00000008
#define QMF_INACTIVE            0x00000010
#define QMF_SHUT                0x00000020	/* a row with a page behind it: every row there is grey, and the name opens nothing */
#define QMF_STAR                0x00000040	/* a list with a '*' before its value: the graphics preset chose it (TASK389) */

enum {
	KEYS_ALL	= 0,
	KEYS_KEYBOARD_MOUSE,
	KEYS_CONTROLLER,
	KEYS_CONTROLLER_ALT
};

/* a rectangle of the frame, in viddef pixels */
typedef struct
{
	int x, y, w, h;
} menurect_t;

typedef struct _tag_menuframework
{
	int x, y;
	int cursor;

	int nitems;
	void *items[64];

	const char *banner;
	const char *title;	/* a line of text above the first row, on a page with no banner, or with no room for it */
	int titlegap;	/* the units from it to the first row, where the page has text of its own between them; 0: Menu_Fit's */
	const char *statusbar;

	void (*draw)(struct _tag_menuframework *m);
	const char *(*key)(struct _tag_menuframework *m, int k);
	void (*close)(struct _tag_menuframework *m);
	void (*cursordraw)(struct _tag_menuframework *m);

	/* 1: the 3D view behind this page is drawn undimmed (TASK194's ray-tracing screen) */
	int keepview;

	/* 1: a Video page, whose rows stand on a panel with the view undimmed beside it, where the window has the room
	   (Menu_PreviewPlace, TASK390) */
	int preview;

	/* places the menu, and its items that move with the menu scale, for viddef and the menu scale as
	   they are now, and changes nothing else. NULL: Menu_Center, and x a part of the window's width */
	void (*layout)(struct _tag_menuframework *m);

	/* the window and the menu scale it is placed for (Menu_Center, Menu_Layout); 0: not placed */
	int placed_width, placed_height;
	float placed_scale;
	menurect_t placed_frame;	/* and the rectangle that it lies in (Menu_Frame) */
	int placed_pic;	/* and the height of the banner's picture, which another game directory or renderer may change */

	/* the title as Menu_Fit placed it, in units: whether it is the banner, its height, 0 for none, and its top */
	qboolean title_pic;
	int title_high;
	float title_y;
} menuframework_s;

typedef struct
{
	int type;
	const char *name;
	int x, y;
	menuframework_s *parent;
	int cursor_offset;
	int localdata[4];
	unsigned flags;

	const char *statusbar;

	void (*callback)(void *self);
	void (*open)(void *self);	/* a slider or a list whose name ends in three dots: opens the page behind it */
	void (*statusbarfunc)(void *self);
	void (*ownerdraw)(void *self);
	void (*cursordraw)(void *self);

	qboolean touched; /* a key or a pointer moved the list, or a key edited the field, since the page was built (FIX443) */
} menucommon_s;

typedef struct
{
	menucommon_s    generic;
	char *          focuspic;	
	int             width;
	int             height;
} menubitmap_s;

typedef struct
{
	menucommon_s generic;

	char buffer[80];
	int cursor;
	int length;
	int visible_length;

	int by_server; /* a TEXT_*: whose the text is, or a part of it, for M_FieldToCvar (FIX454, FIX443) */
} menufield_s;

typedef struct
{
	menucommon_s generic;

	char *	cvar;
	float	minvalue;
	float	maxvalue;
	float	slidestep;
	char *	printformat;
	qboolean	abs;

	qboolean by_server; /* the value that the last step changed was a server's, for the page's callback (FIX443) */

	/* for a value that is not the whole cvar, one number of two: how it is read, and written as the player's; NULL: it is */
	float (*read)(const void *self);
	void (*write)(void *self, float value);
} menuslider_s;

typedef struct
{
	menucommon_s generic;

	int curvalue;

	const char **itemnames;
} menulist_s;

typedef struct
{
	menucommon_s generic;
} menuaction_s;

typedef struct
{
	menucommon_s generic;
} menuseparator_s;

void M_PushMenu(menuframework_s* menu);
/* the menu on top, NULL for none: whether M_PushMenu pushed (it refuses a full stack) */
menuframework_s *M_GetActiveMenu(void);
/* changes a flag by which the next select does another thing than the last one; no other code does */
void M_SetArmed(int *flag, int on);
/* a message box over the open page, for videomenu.c; the text is not copied */
void M_ShowMessage(const char *text);
/* one is open */
qboolean M_BoxOpen(void);
/* the rows of upscale_textures (menu.c) on the page "Textures and models" (videomenu.c): added, as they are now, and
   the line of a download */
int M_UpscaleRows(int y);
void M_UpscaleRowsRules(void);
void M_UpscaleRowsSay(int y);
extern menuframework_s s_tex_menu;	/* that page */
/* what the player changed there and waits for the renderer applies now, before a run that a restart would end */
void M_TexturesApply(void);

void Field_InitState(menufield_s *f, const char *s, int len, int vislen);
void Field_ResetCursor(menuframework_s *m);
qboolean Field_Key(menufield_s *field, int key);

void Menu_AddItem(menuframework_s *menu, void *item);
void Menu_AdjustCursor(menuframework_s *menu, int dir);
void Menu_Center(menuframework_s *menu);
void Menu_Layout(menuframework_s *menu);
/* layout functions for a page of names and values: with its middle where 18 letters of a name and 19 of a value fit the
   smallest panel, and as far left as that allows, the view beside it left clear */
void Menu_LayoutColumns(menuframework_s *menu);
void Menu_LayoutLeft(menuframework_s *menu);
void Menu_FollowWindow(menuframework_s *menu);

/*
 * The panel of the Video pages and the view beside it (TASK390), for a frame
 * of w by h at a menu scale, with the touch pad's keys as they are drawn on
 * it. The panel is 41 letters wide at the left, down to the pad's keys where
 * they reach under it; where those leave no room for a page above them it
 * stands between them; in a frame taller than it is wide it is at the top,
 * over the whole width. rows is the part of it for a page and its help line,
 * clear of every key, view the part of the frame beside it, and line where the
 * words about the picture go: in the view, above the keys. on is 0, and the
 * page looks as it did before, where that does not fit.
 */
typedef struct
{
	int on;
	menurect_t panel, rows, view[2], line;
	int nviews;
} menupreview_t;

void Menu_PreviewPlace(menupreview_t *p, int w, int h, float scale, const menurect_t *keys, int nkeys);
extern menupreview_t menu_preview;	/* as M_Draw placed it last */
/* the rectangle that a page lies in: the panel's rows, or the whole frame; true for the panel's */
qboolean Menu_Frame(const menuframework_s *menu, menurect_t *r);

/* videomenu.c: the words about the picture beside a Video page, and whether there is one; a press on it, which shows the
   preset that waits: true when it did */
const char *VID_MenuPreviewLine(qboolean *view);
qboolean VID_MenuPreviewPress(void);
void Menu_Draw(menuframework_s *menu);
void *Menu_ItemAtCursor(menuframework_s *m);
qboolean Menu_SelectItem(menuframework_s *s);
void Menu_SetStatusBar(menuframework_s *s, const char *string);
qboolean Menu_SlideItem(menuframework_s *s, int dir);

/*
 * The pointer (TASK175), in viddef pixels. Menu_HitTest gives the index of
 * the item drawn at a position, at the menu scale given, and -1 where there
 * is none to select. Menu_PointerPress makes that item the current one and
 * activates it, and gives the sound to play, or NULL.
 */
int Menu_HitTest(const menuframework_s *m, float px, float py, float scale);
const char *Menu_PointerPress(menuframework_s *m, float px, float py);

void Menu_DrawCharacter(int cx, int cy, int num);
void Menu_DrawString(int, int, const char *);
void Menu_DrawStringDark(int, int, const char *);
void Menu_DrawStringR2L(int, int, const char *);
void Menu_DrawStringR2LDark(int, int, const char *);

typedef struct
{
	const char *string;
	int endtime;
	unsigned opened;	/* how often one was opened */
} menupopup_s;

void Menu_DrawTextBox(int x, int y, int width, int lines);
void Menu_DrawText(int x, int y, const char *str);
void Menu_DrawPopup(int x, int y, const menupopup_s *pup);
void Menu_StartPopup(menupopup_s *pup, const char *string, int lifetime);

#define Menu_PopupActive(pup) ((pup)->string && ((pup)->endtime <= 0 || (pup)->endtime >= cls.realtime))
/* by a press; one that ends by its time keeps its text, which tells M_Draw the two apart (FIX505) */
#define Menu_ClosePopup(pup) (pup)->string = NULL

float ClampCvar(float min, float max, float value);

#endif
