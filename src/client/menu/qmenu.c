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
 * This file implements the generic part of the menu
 *
 * =======================================================================
 */

#include <string.h>
#include <ctype.h>
#include <limits.h>
#include "../header/client.h"
#include "header/qmenu.h"
#include "header/vidrules.h"

void IN_GetClipboardText(char *out, size_t n);
int IN_SetClipboardText(const char *s);

static void Action_Draw(menuaction_s *a);
static void Menu_DrawStatusBar(const menuframework_s *menu, const char *string);
static void MenuList_Draw(menulist_s *l);
static void Separator_Draw(menuseparator_s *s);
static void Slider_Draw(menuslider_s *s);
static void SpinControl_Draw(menulist_s *s);

static qboolean Slider_DoSlide(menuslider_s *s, int dir);
static qboolean SpinControl_DoSlide(menulist_s *s, int dir);

extern viddef_t viddef;

#define VID_WIDTH viddef.width
#define VID_HEIGHT viddef.height

const char *menu_in_sound = "misc/menu1.wav";
const char *menu_move_sound = "misc/menu2.wav";
const char *menu_out_sound = "misc/menu3.wav";

// "Wrapper" for Q_clamp to evaluate parameters just once (TODO: delete?)
// What is no number is the minimum: Q_clamp gives it back, and a slider would never leave it (FIX443)
float
ClampCvar(float min, float max, float value)
{
	return (value != value) ? min : Q_clamp(value, min, max);
}

/*
=================
Bitmap_Draw
=================
*/
static void
Bitmap_Draw(menubitmap_s * item)
{
	const char *pic;

	if ((item->generic.flags & QMF_HIGHLIGHT_IF_FOCUS) &&
		(Menu_ItemAtCursor(item->generic.parent) == item))
	{
		pic = item->focuspic;
	}
	else
	{
		pic = item->generic.name;
	}

	if (pic && *pic != '\0')
	{
		float scale = SCR_GetMenuScale();

		Draw_PicScaled(item->generic.x * scale, item->generic.y * scale,
			pic, scale);
	}
}

static void
Action_Draw(menuaction_s *a)
{
	float scale = SCR_GetMenuScale();
	int x = 0;
	int y = 0;

	x = a->generic.parent->x + a->generic.x;
	y = a->generic.parent->y + a->generic.y;

	if (a->generic.flags & QMF_LEFT_JUSTIFY)
	{
		if (a->generic.flags & QMF_GRAYED)
		{
			Menu_DrawStringDark(x + (LCOLUMN_OFFSET * scale),
				y, a->generic.name);
		}

		else
		{
			Menu_DrawString(x + (LCOLUMN_OFFSET * scale),
				y, a->generic.name);
		}
	}
	else
	{
		if (a->generic.flags & QMF_GRAYED)
		{
			Menu_DrawStringR2LDark(x + (LCOLUMN_OFFSET * scale),
				y, a->generic.name);
		}

		else
		{
			Menu_DrawStringR2L(x + (LCOLUMN_OFFSET * scale),
				y, a->generic.name);
		}
	}

	if (a->generic.ownerdraw)
	{
		a->generic.ownerdraw(a);
	}
}

void
Field_InitState(menufield_s *f, const char *s, int len, int vislen)
{
	if (len < 1)
	{
		len = 1;
	}
	else if (len > sizeof(f->buffer))
	{
		len = sizeof(f->buffer);
	}

	if (vislen < 1)
	{
		vislen = 1;
	}
	else if (vislen > len)
	{
		vislen = len;
	}

	*f->buffer = '\0';

	if (s)
	{
		if (((f->generic.flags & QMF_NUMBERSONLY) && !Q_strisnum(s)) ||
			Q_strlcpy(f->buffer, s, len) >= len)
		{
			*f->buffer = '\0';
		}
	}

	f->length = len;
	f->visible_length = vislen;
	f->cursor = strlen(f->buffer);
}

static void
Field_Draw(menufield_s *f)
{
	int i, n;
	char tempbuffer[128] = "";
	float scale = SCR_GetMenuScale();
	int x = 0;
	int y = 0;

	x = f->generic.parent->x + f->generic.x;
	y = f->generic.parent->y + f->generic.y;

	if (f->generic.name)
	{
		Menu_DrawStringR2LDark(x + LCOLUMN_OFFSET * scale,
			y, f->generic.name);
	}

	n = f->visible_length + 1;

	if (n > sizeof(tempbuffer))
	{
		n = sizeof(tempbuffer);
	}

	i = (f->cursor > f->visible_length) ? (f->cursor - f->visible_length) : 0;
	Q_strlcpy(tempbuffer, f->buffer + i, n);

	Draw_CharScaled(x + (16 * scale),
			(y - 4) * scale, 18, scale);
	Draw_CharScaled(x + 16 * scale,
			(y + 4) * scale, 24, scale);

	Draw_CharScaled(x + (24 * scale) + (f->visible_length * (8 * scale)),
			(y - 4) * scale, 20, scale);
	Draw_CharScaled(x + (24 * scale) + (f->visible_length * (8 * scale)),
			(y + 4) * scale, 26, scale);

	for (i = 0; i < f->visible_length; i++)
	{
		Draw_CharScaled(x + (24 * scale) + (i * 8 * scale),
				(y - 4) * scale, 19, scale);
		Draw_CharScaled(x + (24 * scale) + (i * 8 * scale),
				(y + 4) * scale, 25, scale);
	}

	Menu_DrawString(x + (24 * scale),
		y, tempbuffer);

	if (Menu_ItemAtCursor(f->generic.parent) == f)
	{
		if (((int)(Sys_Milliseconds() / 250)) & 1)
		{
			int offset;

			if (f->cursor > f->visible_length)
			{
				offset = f->visible_length;
			}
			else
			{
				offset = f->cursor;
			}

			Draw_CharScaled(
				x + (24 * scale) + (offset * (8 * scale)),
				y * scale, 11, scale);
		}
	}
}

void
Field_ResetCursor(menuframework_s *m)
{
	menucommon_s *item = Menu_ItemAtCursor(m);

	if (item && item->type == MTYPE_FIELD)
	{
		menufield_s *f = (menufield_s *)item;

		f->cursor = strlen(f->buffer);
	}
}

static qboolean
Field_Edit(menufield_s *f, int key)
{
	char txt[256];

	if (keydown[K_CTRL])
	{
		if (key == 'l')
		{
			*f->buffer = '\0';
			f->cursor = 0;

			return true;
		}

		if (key == 'c' || key == 'x')
		{
			if (*f->buffer != '\0')
			{
				if (IN_SetClipboardText(f->buffer))
				{
					Com_Printf("Copying menu field to clipboard failed.\n");
				}
				else if (key == 'x')
				{
					*f->buffer = '\0';
					f->cursor = 0;
				}
			}

			return true;
		}

		if (key == 'v')
		{
			IN_GetClipboardText(txt, sizeof(txt));

			if (*txt != '\0')
			{
				if ((f->generic.flags & QMF_NUMBERSONLY) && !Q_strisnum(txt))
				{
					return false;
				}

				f->cursor += Q_strins(f->buffer, txt, f->cursor, f->length);
			}
		}

		return true;
	}

	switch (key)
	{
		case K_KP_LEFTARROW:
		case K_LEFTARROW:
			if (f->cursor > 0)
			{
				f->cursor--;
			}
			break;

		case K_KP_RIGHTARROW:
		case K_RIGHTARROW:
			if (f->buffer[f->cursor] != '\0')
			{
				f->cursor++;
			}
			break;

		case K_BACKSPACE:
			if (f->cursor > 0)
			{
				Q_strdel(f->buffer, f->cursor - 1, 1);
				f->cursor--;
			}
			break;

		case K_END:
			if (f->buffer[f->cursor] == '\0')
			{
				f->cursor = 0;
			}
			else
			{
				f->cursor = strlen(f->buffer);
			}
			break;

		case K_KP_DEL:
		case K_DEL:
			if (f->buffer[f->cursor] != '\0')
			{
				Q_strdel(f->buffer, f->cursor, 1);
			}
			break;

		case K_KP_ENTER:
		case K_ENTER:
		case K_ESCAPE:
		case K_TAB:
			return false;

		default:
			if (key > 127)
			{
				return false;
			}

			if (!isdigit(key) && (f->generic.flags & QMF_NUMBERSONLY))
			{
				return false;
			}

			*txt = key;
			*(txt + 1) = '\0';

			f->cursor += Q_strins(f->buffer, txt, f->cursor, f->length);
	}

	return true;
}

qboolean
Field_Key(menufield_s *f, int key)
{
	char was[sizeof(f->buffer)];
	qboolean used;

	Q_strlcpy(was, f->buffer, sizeof(was));
	used = Field_Edit(f, key);

	if (strcmp(was, f->buffer))
	{
		f->generic.touched = true;

		if (!*f->buffer)
		{
			f->by_server = TEXT_PLAYER; /* what comes next is typed */
		}
	}

	return used;
}

void
Menu_AddItem(menuframework_s *menu, void *item)
{
	if ((menu->nitems >= 0) && (menu->nitems < MAXMENUITEMS))
	{
		menu->items[menu->nitems] = item;
		((menucommon_s *)item)->parent = menu;
		((menucommon_s *)item)->touched = false;
		menu->nitems++;
	}
}

/*
 * This function takes the given menu, the direction, and attempts
 * to adjust the menu's cursor so that it's at the next available
 * slot.
 */
void
Menu_AdjustCursor(menuframework_s *m, int dir)
{
	menucommon_s *citem = NULL;

	/* see if it's in a valid spot */
	if ((m->cursor >= 0) && (m->cursor < m->nitems))
	{
		if ((citem = Menu_ItemAtCursor(m)) != NULL)
		{
			if (citem->type != MTYPE_SEPARATOR &&
				(citem->flags & QMF_INACTIVE) != QMF_INACTIVE)
			{
				return;
			}
		}
	}

	/* it's not in a valid spot, so crawl in the direction
	   indicated until we find a valid spot */
    int cursor = m->nitems;

    while (cursor-- > 0)
    {
		citem = Menu_ItemAtCursor(m);

		if (citem)
		{
			if (citem->type != MTYPE_SEPARATOR &&
			(citem->flags & QMF_INACTIVE) != QMF_INACTIVE)
			{
				break;
			}
		}

		m->cursor += dir;

		if (m->cursor >= m->nitems)
		{
			m->cursor = 0;
		}

		if (m->cursor < 0)
		{
			m->cursor = m->nitems - 1;
		}
	}
}

menupreview_t menu_preview;

#define PANEL_WIDTH 328	/* 41 letters: the 320 units of a page's rows, and a half letter on each side */
#define PANEL_HEIGHT 240	/* a page with its title and its help line, as in the smallest frame */
#define PREVIEW_WIDTH 640	/* the least width of a frame with the panel at a side, and */
#define PREVIEW_HEIGHT 120	/* the least height of the view under a panel at the top */
#define PREVIEW_ATTOP(k) ((k)->y <= 0)

void
Menu_PreviewPlace(menupreview_t *p, int w, int h, float scale, const menurect_t *keys, int nkeys)
{
	const int width = (int)(PANEL_WIDTH * scale), height = (int)(PANEL_HEIGHT * scale);
	int left = 0, right = w, low = h, top = 0, bottom, x = 0;

	memset(p, 0, sizeof(*p));

	/* the keys of the pad: the d-pad at one side, OK and Back at the other, and the highest of them. One at the very top is
	   the console's (PREVIEW_ATTOP) */
	for (int i = 0; i < nkeys; i++)
	{
		const menurect_t *k = &keys[i];

		if (PREVIEW_ATTOP(k))
		{
			continue;
		}

		low = Q_min(low, k->y);

		if (k->x + k->w / 2 < w / 2)
		{
			left = Q_max(left, k->x + k->w);
		}
		else
		{
			right = Q_min(right, k->x);
		}
	}

	bottom = h;

	if (h > w)
	{
		if (w < 320 * scale)
		{
			return;
		}

		p->panel.w = w;
	}
	else
	{
		if (w < PREVIEW_WIDTH * scale)
		{
			return;
		}

		p->panel.w = width;

		if (left > 0 || right < width)
		{
			const qboolean between = right - left >= width;

			/* a phone's frame is wide and low: between the keys the page has all of its height */
			if (low >= height && !(between && w * 10 >= h * 17))
			{
				bottom = low;	/* over the keys */
			}
			else if (between)
			{
				x = Q_max(left, Q_min((w - width) / 2, right - width));
			}
			else
			{
				return;
			}
		}
	}

	/* the rows start under a key at the top, the console's */
	for (int i = 0; i < nkeys; i++)
	{
		const menurect_t *k = &keys[i];

		if (PREVIEW_ATTOP(k) && k->x < x + p->panel.w && k->x + k->w > x)
		{
			top = Q_max(top, k->y + k->h);
		}
	}

	if (h > w)
	{
		bottom = top + height;

		if (low - bottom < PREVIEW_HEIGHT * scale)
		{
			return;
		}

		p->view[p->nviews++] = (menurect_t){ 0, bottom, w, h - bottom };
	}
	else
	{
		if (bottom - top < height)
		{
			return;
		}

		if (x > 0)
		{
			p->view[p->nviews++] = (menurect_t){ 0, 0, x, h };
		}

		p->view[p->nviews++] = (menurect_t){ x + width, 0, w - x - width, h };
	}

	p->panel = (menurect_t){ x, 0, p->panel.w, bottom };
	p->rows = (menurect_t){ x, top, p->panel.w, bottom - top };

	/* the words: in the wider part of the view */
	p->line = p->view[(p->nviews > 1 && p->view[1].w >= p->view[0].w) ? 1 : 0];

	for (int i = 0; i < nkeys; i++)
	{
		const menurect_t *k = &keys[i];

		if (!PREVIEW_ATTOP(k) && k->x < p->line.x + p->line.w && k->x + k->w > p->line.x)
		{
			p->line.h = Q_min(p->line.h, k->y - p->line.y);
		}
	}

	p->on = 1;
}

qboolean
Menu_Frame(const menuframework_s *menu, menurect_t *r)
{
	const qboolean panel = menu->preview && menu_preview.on;
	const int top = GLimp_TopInset();

	*r = panel ? menu_preview.rows : (menurect_t){ 0, top, VID_WIDTH, VID_HEIGHT - top };
	return panel;
}

/* the units that stay free under a page's title and above its help line */
#define MENU_ROOM 10
#define TITLE_LINE 8

/* the height of the picture that is the page's title, 0 for none */
static int
Menu_PicHigh(const menuframework_s *menu)
{
	int w = 0, h = 0;

	if (menu->banner)
	{
		Draw_GetPicSize(&w, &h, menu->banner);
	}

	return Q_max(h, 0);
}

/*
 * The frame of every page with a title (FIX578): the title, the rows, the
 * help line, with MENU_ROOM between them. The page has placed its rows; they
 * stay there if that leaves the room, and else move as far as it takes. Where
 * the height is not enough the title gives way, never a row: a picture to the
 * page's name in a line of text, and a line to nothing. A page whose own text
 * is between its title and its rows (titlegap) has made the room itself.
 */
static void
Menu_Fit(menuframework_s *menu)
{
	const float scale = SCR_GetMenuScale();
	int first = INT_MAX, last = 0, least, most, y;
	menurect_t in;

	menu->title_pic = menu->title_high = Menu_PicHigh(menu);

	if ((!menu->banner && !menu->title) || menu->titlegap || !menu->nitems)
	{
		return;
	}

	for (int i = 0; i < menu->nitems; i++)
	{
		const menucommon_s *item = menu->items[i];

		/* a picture's place is on the screen and not on the page; a blank line's is not set */
		if (item->type != MTYPE_BITMAP && (item->name || item->type != MTYPE_SEPARATOR))
		{
			first = Q_min(first, item->y);
			last = Q_max(last, item->y + 8);
		}
	}

	Menu_Frame(menu, &in);
	least = (int)ceilf(in.y / scale);
	most = (int)((in.y + in.h) / scale) - 8 - MENU_ROOM - (last - first);	/* where the first row may be */

	if (!menu->title_high || least + menu->title_high + MENU_ROOM > most)
	{
		menu->title_high = (menu->title && least + TITLE_LINE + MENU_ROOM <= most) ? TITLE_LINE : 0;
		menu->title_pic = 0;
	}

	y = menu->y + first;
	menu->title_y = menu->title_pic ? Q_max(in.y / scale + in.h / scale / 2 - 110, least) : y - 20;

	if (menu->title_pic)
	{
		y = Q_max(y, (int)ceilf(menu->title_y) + menu->title_high + MENU_ROOM);
	}

	y = Q_max(Q_min(y, most), least + (menu->title_high ? menu->title_high + MENU_ROOM : 0));
	menu->title_y = Q_max(Q_min(menu->title_y, y - MENU_ROOM - menu->title_high), least);

	/* a picture goes with the rows */
	for (int i = 0; i < menu->nitems; i++)
	{
		menucommon_s *item = menu->items[i];

		item->y += (item->type == MTYPE_BITMAP) ? y - first - menu->y : 0;
	}

	menu->y = y - first;
}

static void
Menu_Placed(menuframework_s *menu)
{
	Menu_Fit(menu);
	Menu_Frame(menu, &menu->placed_frame);
	menu->placed_width = VID_WIDTH;
	menu->placed_height = VID_HEIGHT;
	menu->placed_scale = SCR_GetMenuScale();
	menu->placed_pic = Menu_PicHigh(menu);
}

void
Menu_Center(menuframework_s *menu)
{
	const int gap = (menu->banner || !menu->title) ? 0 : menu->titlegap ? menu->titlegap : 20;
	const int top = gap ? ((menucommon_s *)menu->items[0])->y : 0;
	int height;
	float scale = SCR_GetMenuScale();
	menurect_t in;

	Menu_Frame(menu, &in);
	height = ((menucommon_s *)menu->items[menu->nitems - 1])->y;
	height += 10 - top + gap;

	menu->y = (int)(in.y / scale + (in.h / scale - height) / 2) + gap - top;
	Menu_Placed(menu);
}

/*
 * A name has 18 letters and ends 8 units left of the cursor, a value has 19
 * and starts 16 right of it: 320 units with the cursor 8 left of the middle
 */
void
Menu_LayoutColumns(menuframework_s *menu)
{
	menurect_t in;

	Menu_Frame(menu, &in);
	menu->x = (int)(in.x + in.w / 2 - 8 * SCR_GetMenuScale());
	Menu_Center(menu);
}

void
Menu_LayoutLeft(menuframework_s *menu)
{
	const int least = (int)(152 * SCR_GetMenuScale()), x = (int)(VID_WIDTH * 0.30f);
	menurect_t in;

	if (Menu_Frame(menu, &in))
	{
		Menu_LayoutColumns(menu);
		return;
	}

	menu->x = (x > least) ? x : least;
	Menu_Center(menu);
}

/*
 * Places the menu by its own layout function
 */
void
Menu_Layout(menuframework_s *menu)
{
	menu->layout(menu);
	Menu_Placed(menu);
}

/*
 * Places the menu again if the window or the menu scale is not the one it
 * was placed for (FIX207): a device turned or folded, a vid_restart at
 * another size (no desktop window is resized by hand), r_menuscale set.
 * The same where the panel of a Video page moved, came or went (Menu_Frame):
 * a gamepad that is connected takes the touch pad away.
 * Only places change, so what the player chose or typed stays.
 */
void
Menu_FollowWindow(menuframework_s *menu)
{
	float part;
	int rest;
	menurect_t in;

	Menu_Frame(menu, &in);

	if (!menu->placed_width || ((menu->placed_width == VID_WIDTH) &&
		(menu->placed_height == VID_HEIGHT) && !memcmp(&menu->placed_frame, &in, sizeof(in)) &&
		(menu->placed_scale == SCR_GetMenuScale()) && (menu->placed_pic == Menu_PicHigh(menu))))
	{
		return;
	}

	if (menu->layout)
	{
		Menu_Layout(menu);
		return;
	}

	/* x was a part of the width (0.30, 0.50 or 0.55: whole twentieths, which
	   undoes the cut to a pixel), and for some a few pixels beside it */
	part = roundf(20.0f * menu->x / menu->placed_width) / 20.0f;
	rest = menu->x - (int)(menu->placed_width * part);
	menu->x = (int)(VID_WIDTH * part) + rest;
	Menu_Center(menu);
}

void
Menu_Draw(menuframework_s *menu)
{
	int i;
	menucommon_s *item;
	float scale = SCR_GetMenuScale();
	menurect_t in;

	Menu_Frame(menu, &in);

	if (menu->title_pic)
	{
		int w, h;

		Draw_GetPicSize(&w, &h, menu->banner);
		Draw_PicScaled(in.x + in.w / 2 - (w * scale) / 2, menu->title_y * scale, menu->banner, scale);
	}
	else if (menu->title && menu->nitems && (menu->title_high || menu->titlegap))
	{
		Menu_DrawString((int)(in.x + (in.w - (int)strlen(menu->title) * 8 * scale) / 2),
			menu->titlegap ? menu->y + ((menucommon_s *)menu->items[0])->y - menu->titlegap : (int)menu->title_y, menu->title);
	}

	/* draw contents */
	for (i = 0; i < menu->nitems; i++)
	{
		switch (((menucommon_s *)menu->items[i])->type)
		{
			case MTYPE_FIELD:
				Field_Draw((menufield_s *)menu->items[i]);
				break;
			case MTYPE_SLIDER:
				Slider_Draw((menuslider_s *)menu->items[i]);
				break;
			case MTYPE_LIST:
				MenuList_Draw((menulist_s *)menu->items[i]);
				break;
			case MTYPE_SPINCONTROL:
				SpinControl_Draw((menulist_s *)menu->items[i]);
				break;
			case MTYPE_BITMAP:
				Bitmap_Draw(( menubitmap_s * )menu->items[i]);
				break;
			case MTYPE_ACTION:
				Action_Draw((menuaction_s *)menu->items[i]);
				break;
			case MTYPE_SEPARATOR:
				Separator_Draw((menuseparator_s *)menu->items[i]);
				break;
		}
	}

	item = Menu_ItemAtCursor(menu);

	if (item && item->cursordraw)
	{
		item->cursordraw(item);
	}
	else if (menu->cursordraw)
	{
		menu->cursordraw(menu);
	}
	else if (item && (item->type != MTYPE_FIELD) && item->type != MTYPE_BITMAP)
	{
		if (item->flags & QMF_LEFT_JUSTIFY)
		{
			Draw_CharScaled(menu->x + (item->x / scale - 24 + item->cursor_offset) * scale,
					(menu->y + item->y) * scale,
					12 + ((int)(Sys_Milliseconds() / 250) & 1), scale);
		}
		else
		{
			// FIXME:: menu->x + (item->x / scale + 24 + item->cursor_offset) * scale
			Draw_CharScaled(menu->x + (item->cursor_offset) * scale,
					(menu->y + item->y) * scale,
					12 + ((int)(Sys_Milliseconds() / 250) & 1), scale);
		}
	}

	if (item)
	{
		if (item->statusbarfunc)
		{
			item->statusbarfunc((void *)item);
		}

		else if (item->statusbar)
		{
			Menu_DrawStatusBar(menu, item->statusbar);
		}

		else
		{
			Menu_DrawStatusBar(menu, menu->statusbar);
		}
	}
	else
	{
		Menu_DrawStatusBar(menu, menu->statusbar);
	}
}

static void
Menu_DrawStatusBar(const menuframework_s *menu, const char *string)
{
	float scale = SCR_GetMenuScale();
	menurect_t in;

	/* on the panel, whose foot is black already */
	if (Menu_Frame(menu, &in))
	{
		if (string)
		{
			const int y = (int)((in.y + in.h) / scale) - 8;

			Draw_Fill(in.x, (int)(y * scale), in.w, 8 * scale, 4);
			Menu_DrawString((int)(in.x + (in.w - (int)strlen(string) * 8 * scale) / 2), y, string);
		}
		return;
	}

	if (string)
	{
		int l = (int)strlen(string);
		int col = (VID_WIDTH / 2) - (l*8 / 2) * scale;

		Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 4);
		Menu_DrawString(col, VID_HEIGHT / scale - 8, string);
	}
	/* on iPhone and iPad the dimmed world goes on below the menu's rectangle: the empty bar was a black line over it (FIX421) */
	else if (VidRules_Has(PLATITEM_EMPTYBAR))
	{
		Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0);
	}
}

/*
 * Draws one solid graphics character cx and cy are in 320*240
 * coordinates, and will be centered on higher res screens.
 */
void
Menu_DrawCharacter(int cx, int cy, int num)
{
	float scale = SCR_GetMenuScale();

	Draw_CharScaled(cx + ((int)(viddef.width - 320 * scale) >> 1), cy + ((int)(viddef.height - 240 * scale) >> 1), num, scale);
}

void
Menu_DrawString(int x, int y, const char *string)
{
	unsigned i;
	float scale = SCR_GetMenuScale();

	for (i = 0; string[i] != '\0'; i++)
	{
		Draw_CharScaled(x + i * 8 * scale, y * scale, string[i], scale);
	}
}

void
Menu_DrawStringDark(int x, int y, const char *string)
{
	unsigned i;
	float scale = SCR_GetMenuScale();

	for (i = 0; string[i] != '\0'; i++)
	{
		Draw_CharScaled(x + i * 8 * scale, y * scale, string[i] + 128, scale);
	}
}

void
Menu_DrawStringR2L(int x, int y, const char *string)
{
	unsigned i, slen;
	float scale;

	slen = strlen(string);
	scale = SCR_GetMenuScale();

	for (i = 0; i < slen; i++)
	{
		Draw_CharScaled(x - i * 8 * scale, y * scale, string[slen - i - 1], scale);
	}
}

void
Menu_DrawStringR2LDark(int x, int y, const char *string)
{
	unsigned i, slen;
	float scale;

	slen = strlen(string);
	scale = SCR_GetMenuScale();

	for (i = 0; i < slen; i++)
	{
		Draw_CharScaled(x - i * 8 * scale, y * scale, string[slen - i - 1] + 128, scale);
	}
}

void
Menu_DrawTextBox(int x, int y, int width, int lines)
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

void
Menu_DrawText(int x, int y, const char *str)
{
	int cx, cy;
	float scale;

	scale = SCR_GetMenuScale();
	cx = x;
	cy = y;

	for (; *str != '\0'; str++)
	{
		if (*str == '\n')
		{
			cx = x;
			cy += 8;
		}
		else
		{
			Menu_DrawCharacter(cx * scale, cy * scale, (*str) + 128);
			cx += 8;
		}
	}
}

static void
GetString2DSize(const char *s, int *w_out, int *h_out)
{
	int n, w, h;

	n = 0;
	w = 0;
	h = 0;

	for (; *s != '\0'; s++)
	{
		if (*s == '\n')
		{
			h++;
			n = 0;
		}
		else
		{
			n++;

			if (n > w)
			{
				w = n;
			}
		}
	}

	if (n)
	{
		h++;
	}

	*w_out = w;
	*h_out = h;
}

void
Menu_DrawPopup(int x, int y, const menupopup_s *pup)
{
	int w, h;

	if (!pup->string)
	{
		return;
	}

	if (pup->endtime > 0 && pup->endtime < cls.realtime)
	{
		return;
	}

	if (!R_EndWorldRenderpass())
	{
		return;
	}

	GetString2DSize(pup->string, &w, &h);

	if (w)
	{
		int cx, cy;

		w += 2;

		cx = (x - (w + 2) * 8) / 2;
		cy = (y - (h + 2) * 8) / 3;

		Menu_DrawTextBox(cx, cy, w, h);
		Menu_DrawText(cx + 16, cy + 8, pup->string);
	}
}

void
Menu_StartPopup(menupopup_s *pup, const char *string, int lifetime)
{
	pup->string = string;
	pup->endtime = (lifetime <= 0) ? 0 : (cls.realtime + lifetime);
	pup->opened++;
}

void *
Menu_ItemAtCursor(menuframework_s *m)
{
	if ((m->cursor < 0) || (m->cursor >= m->nitems))
	{
		return NULL;
	}

	return m->items[m->cursor];
}

/*
 * The row whose name ends in three dots (TASK384): a slider or a list with
 * a page behind it. Left and Right, and a press on the value, change the
 * value as on any other row; Enter, the controller's A and a press on the
 * name come here and open the page. A grey value (QMF_GRAYED) does not shut
 * that door, QMF_SHUT does.
 */
static qboolean
Menu_OpenRow(menucommon_s *item)
{
	if (item->flags & QMF_SHUT)
	{
		return false;
	}

	item->open(item);

	return true;
}

qboolean
Menu_SelectItem(menuframework_s *s)
{
	menucommon_s *item = (menucommon_s *)Menu_ItemAtCursor(s);

	if (item && item->open)
	{
		return Menu_OpenRow(item);
	}

	/* A greyed item does nothing: it only shows its value and reason. */
	if (!item || (item->flags & QMF_GRAYED))
	{
		return false;
	}

	if (item->callback)
	{
		item->callback(item);

		return true;
	}

	return false;
}

void
Menu_SetStatusBar(menuframework_s *m, const char *string)
{
	m->statusbar = string;
}

qboolean
Menu_SlideItem(menuframework_s *s, int dir)
{
	menucommon_s *item = (menucommon_s *)Menu_ItemAtCursor(s);

	if (!item)
	{
		return false;
	}

	/* A greyed slider or spin control cannot be changed, it only shows
	   its value and, with the cursor on it, its status bar. */
	if ((item->type == MTYPE_SLIDER || item->type == MTYPE_SPINCONTROL) &&
		(item->flags & QMF_GRAYED))
	{
		return false;
	}

	switch (item->type)
	{
		case MTYPE_SLIDER:
			return Slider_DoSlide((menuslider_s *)item, dir);
		case MTYPE_SPINCONTROL:
			return SpinControl_DoSlide((menulist_s *)item, dir);
	}

	return false;
}

static void
MenuList_Draw(menulist_s *l)
{
	const char **n;
	float scale = SCR_GetMenuScale();
	int x = 0;
	int y = 0;

	x = l->generic.parent->x + l->generic.x;
	y = l->generic.parent->y + l->generic.y;

	Menu_DrawStringR2LDark(x + (LCOLUMN_OFFSET * scale),
		y, l->generic.name);

	n = l->itemnames;

	Draw_Fill(x - 112,
		y + l->curvalue * 10 * scale + 10 * scale, 128, 10, 16);

	while (*n)
	{
		Menu_DrawStringR2LDark(x + (LCOLUMN_OFFSET * scale),
			y, *n);

		n++;
		y += 10 * scale;
	}
}

/* the name of a slider or a list: light as an action's where it opens a page, dark where it does not */
static void
RowName_Draw(const menucommon_s *item, int x, int y)
{
	if (!item->name)
	{
		return;
	}

	if (item->open && !(item->flags & QMF_SHUT))
	{
		Menu_DrawStringR2L(x, y, item->name);
	}
	else
	{
		Menu_DrawStringR2LDark(x, y, item->name);
	}
}

static void
Separator_Draw(menuseparator_s *s)
{
	int x = 0;
	int y = 0;

	x = s->generic.parent->x + s->generic.x;
	y = s->generic.parent->y + s->generic.y;

	if (s->generic.name)
	{
		Menu_DrawStringR2LDark(x,
			y, s->generic.name);
	}
}

static float
Slider_Value(const menuslider_s *s)
{
	return s->read ? s->read(s) : (float)atof(Cvar_AfterLoan(s->cvar, NULL, NULL));
}

static qboolean
Slider_DoSlide(menuslider_s *s, int dir)
{
	const float step = (s->slidestep)? s->slidestep : 0.1f;
	float value;
	float sign = 1.0f;
	int whose;

	if (!s->cvar)
	{
		return false;
	}

	value = Slider_Value(s);

	if (s->abs)	// absolute value treatment
	{
		value = fabsf(value);
		// the slider shows no sign, so it is the player's own, and a server's goes; "invert look" follows (FIX443)
		sign = Q_signf(Cvar_PlayersNumber(s->cvar));
	}

	dir = (dir <= 0) ? -1 : 1;

	if ((value == s->minvalue && dir == -1) ||
		(value == s->maxvalue && dir == 1))
	{
		return false;
	}

	value += dir * step;
	Cvar_AfterLoan(s->cvar, &whose, NULL);
	s->by_server = whose != TEXT_PLAYER;
	value = ClampCvar(s->minvalue, s->maxvalue, value) * sign;

	if (s->write)
	{
		s->write(s, value);
	}
	else
	{
		Cvar_SetValueByPlayer(s->cvar, value);
	}

	if (s->generic.callback)
	{
		s->generic.callback(s);
	}

	return true;
}

#define SLIDER_RANGE 10

/* The knob's distance from the right column, in pixels. */
static int
Slider_Knob(const menuslider_s *s, float value, float scale)
{
	float range = (ClampCvar(s->minvalue, s->maxvalue, value) - s->minvalue) /
		(s->maxvalue - s->minvalue);

	return (int)((SLIDER_RANGE * scale - 1) * 8 * range) + 8;
}

static void
Slider_Draw(menuslider_s *s)
{
	float scale;
	int x, x_rcol, y;
	int i;

	scale = SCR_GetMenuScale();
	x = s->generic.parent->x + s->generic.x;
	x_rcol = x + (RCOLUMN_OFFSET * scale);
	y = s->generic.parent->y + s->generic.y;

	RowName_Draw(&s->generic, x + (LCOLUMN_OFFSET * scale), y);

	Draw_CharScaled(x_rcol,
		y * scale, 128, scale);

	for (i = 0; i < SLIDER_RANGE * scale; i++)
	{
		Draw_CharScaled(x_rcol + (i * 8) + 8,
			y * scale, 129, scale);
	}

	Draw_CharScaled(x_rcol + (i * 8) + 8,
		y * scale, 130, scale);

	if (s->cvar)
	{
		float value;
		char buffer[5];

		value = Slider_Value(s);
		if (s->abs && value < 0)
		{
			value = -value;
		}

		Draw_CharScaled(x_rcol + Slider_Knob(s, value, scale),
			y * scale, 131, scale);

		Com_sprintf(buffer, sizeof(buffer),
			(s->printformat)? s->printformat : "%.1f", value);
		if (s->generic.flags & QMF_GRAYED)
		{
			Menu_DrawStringDark(x_rcol + ((SLIDER_RANGE + 2) * scale * 8),
				y, buffer);
		}
		else
		{
			Menu_DrawString(x_rcol + ((SLIDER_RANGE + 2) * scale * 8),
				y, buffer);
		}
	}
}

static int
NumItemNames(const char **items)
{
	const char **i;

	for (i = items; *i; i++)
	{
	}

	return i - items;
}

static qboolean
SpinControl_DoSlide(menulist_s *s, int dir)
{
	if (!s->itemnames || !s->itemnames[0])
	{
		return false;
	}

	if ((s->curvalue < 0) ||
		(s->curvalue >= NumItemNames(s->itemnames)))
	{
		s->curvalue = 0;
	}
	else
	{
		dir = (dir <= 0) ? -1 : 1;

		if ((s->curvalue == 0 && dir == -1) ||
			(!s->itemnames[s->curvalue + 1] && dir == 1))
		{
			return false;
		}

		s->curvalue += dir;
	}

	s->generic.touched = true;

	if (s->generic.callback)
	{
		s->generic.callback(s);
	}

	return true;
}

static const char *
GetSelectedItem(const menulist_s *s)
{
	if (!s->itemnames || !s->itemnames[0])
	{
		return "(empty)";
	}

	if ((s->curvalue < 0) ||
		(s->curvalue >= NumItemNames(s->itemnames)))
	{
		return "(invalid)";
	}

	return s->itemnames[s->curvalue];
}

static void
SpinControl_Draw(menulist_s *s)
{
	const char *item, *nl;
	float scale;
	int x, y;

	scale = SCR_GetMenuScale();
	x = s->generic.parent->x + s->generic.x;
	y = s->generic.parent->y + s->generic.y;

	RowName_Draw(&s->generic, x + (LCOLUMN_OFFSET * scale), y);

	/* between the cursor and the value, which stays where it is */
	if (s->generic.flags & QMF_STAR)
	{
		((s->generic.flags & QMF_GRAYED) ? Menu_DrawStringDark : Menu_DrawString)(x + ((RCOLUMN_OFFSET - 8) * scale), y, "*");
	}

	item = GetSelectedItem(s);
	nl = strchr(item, '\n');

	if (!nl)
	{
		if (s->generic.flags & QMF_GRAYED)
		{
			Menu_DrawStringDark(x + (RCOLUMN_OFFSET * scale),
				y, item);
		}
		else
		{
			Menu_DrawString(x + (RCOLUMN_OFFSET * scale),
				y, item);
		}
	}
	else
	{
		char buffer[100];

		if (Q_strlcpy(buffer, item, sizeof(buffer)) < sizeof(buffer))
		{
			char *nlb;

			nlb = buffer + (nl - item);
			*nlb = '\0';

			Menu_DrawString(x + (RCOLUMN_OFFSET * scale),
				y + 10, nlb + 1);
		}

		Menu_DrawString(x + (RCOLUMN_OFFSET * scale),
			y, buffer);
	}
}

/*
 * The widest "first or second" two key names draw beside their action:
 * SC_THOUSANDSSEPARATOR and SC_DECIMALSEPARATOR, 21 and 19 letters, and 4
 * for the "or" between them.
 */
#define BINDING_CHARS 44

/*
 * How far the position is, in pixels, above or below the letters the item
 * draws: what the *_Draw functions above cover, in the same arithmetic. 0
 * on the letters, and -1 off the item, which reaches one unit more above
 * and below, so that the rows of a list, 10 units apart and 8 high, leave
 * no gap, and a field as far as its frame. -1 for an item that cannot be
 * selected.
 */
static float
Menu_ItemDistance(const menuframework_s *m, const menucommon_s *item, float px,
		float py, float scale)
{
	const float chr = 8 * scale;
	const int x = m->x + item->x;
	const int lcol = x + LCOLUMN_OFFSET * scale;
	const int rcol = x + RCOLUMN_OFFSET * scale;
	const int top = (m->y + item->y) * scale;
	const int name = item->name ? (int)strlen(item->name) : 0;
	int left = lcol - (name - 1) * chr;	/* the name ends in its column */
	float end = lcol + chr, dist = 0;
	int right = 0, rows = 8, frame = 0;

	if (item->type == MTYPE_SEPARATOR || (item->flags & QMF_INACTIVE))
	{
		return -1;
	}

	if (item->type == MTYPE_BITMAP)
	{
		const menubitmap_s *b = (const menubitmap_s *)item;
		const int bx = item->x * scale, by = item->y * scale;

		return (px >= bx && px < bx + b->width * scale &&
			py >= by && py < by + b->height * scale) ? 0 : -1;
	}

	/* the letters from the right column on */
	switch (item->type)
	{
		case MTYPE_SLIDER:
			right = SLIDER_RANGE + 2 + 4;
			break;

		case MTYPE_FIELD:
			right = ((const menufield_s *)item)->visible_length + 2;
			frame = 4;
			break;

		case MTYPE_SPINCONTROL:
		{
			const char *text = GetSelectedItem((const menulist_s *)item);
			const char *nl = strchr(text, '\n');

			right = (int)strlen(text);

			if (nl)
			{
				right = Q_max((int)(nl - text), right - (int)(nl - text) - 1);
				rows = 18;
			}
			break;
		}

		case MTYPE_ACTION:
			right = item->ownerdraw ? BINDING_CHARS : 0;

			if (item->flags & QMF_LEFT_JUSTIFY)
			{
				left = lcol;
				end = lcol + name * chr;
			}
			break;
	}

	if (right)
	{
		left = name ? left : rcol;
		end = x + RCOLUMN_OFFSET * scale + right * chr;
	}

	if (!(py >= top))
	{
		dist = top - py;
	}
	else if (py > top + rows * scale)
	{
		dist = py - (top + rows * scale);
	}

	if (!(px >= left && px < end && dist <= (frame + 1) * scale))
	{
		return -1;
	}

	return dist;
}

int
Menu_HitTest(const menuframework_s *m, float px, float py, float scale)
{
	float best = -1;
	int i, hit = -1;

	/* where two items reach, the one whose letters are nearer; halfway
	   between them, the later one */
	for (i = 0; i < m->nitems; i++)
	{
		const float dist = Menu_ItemDistance(m, (const menucommon_s *)m->items[i], px, py, scale);

		if (dist >= 0 && (hit < 0 || dist <= best))
		{
			best = dist;
			hit = i;
		}
	}

	return hit;
}

/*
 * A press on a spin control is its next choice, and after the last the
 * first: a pointer has no Left. The callback may refuse a choice by putting
 * the value back, then the one after it is tried, until one is taken or all
 * were refused. After the callback only the control's own value and list are
 * read, never the menu, which it may have closed or built again: the items
 * are static, so that is safe, and a new list ends the search.
 */
static qboolean
Menu_PointerSpin(menulist_s *l)
{
	const char **names = l->itemnames;
	const int was = l->curvalue;
	const int num = names ? NumItemNames(names) : 0;
	int i, next = was;

	for (i = 0; i < num; i++)
	{
		next = (next < 0 || next >= num - 1) ? 0 : next + 1;

		if (next == was)
		{
			break;
		}

		l->curvalue = next;
		l->generic.touched = true;

		if (l->generic.callback)
		{
			l->generic.callback(l);
		}

		if (l->curvalue != was || l->itemnames != names)
		{
			return true;
		}
	}

	return false;
}

/*
 * A press on a slider is Left or Right, whichever moves the knob towards
 * it, and nothing on the slider's name, unless that opens a page
 * (Menu_PointerPress).
 */
static qboolean
Menu_PointerSlide(menuframework_s *m, menucommon_s *item, float px, float scale)
{
	const menuslider_s *s = (const menuslider_s *)item;
	const float rcol = m->x + item->x + RCOLUMN_OFFSET * scale;
	float value;

	if (item->flags & QMF_GRAYED)
	{
		return false;
	}

	if (item->type == MTYPE_SPINCONTROL)
	{
		return Menu_PointerSpin((menulist_s *)item);
	}

	if (!s->cvar || px < rcol)
	{
		return false;
	}

	value = Slider_Value(s);

	if (s->abs && value < 0)
	{
		value = -value;
	}

	return Menu_SlideItem(m, px < rcol + Slider_Knob(s, value, scale) + 4 * scale ? -1 : 1);
}

const char *
Menu_PointerPress(menuframework_s *m, float px, float py)
{
	const float scale = SCR_GetMenuScale();
	const int hit = Menu_HitTest(m, px, py, scale);
	const char *sound;
	menucommon_s *item;

	if (hit < 0)
	{
		return NULL;
	}

	item = (menucommon_s *)m->items[hit];
	sound = (hit != m->cursor) ? menu_move_sound : NULL;

	if (sound)
	{
		Field_ResetCursor(m);
		m->cursor = hit;
	}

	/* left of the value is the name, which is Enter where it opens a page (Menu_OpenRow) */
	if ((item->type == MTYPE_SLIDER || item->type == MTYPE_SPINCONTROL) &&
		!(item->open && px < m->x + item->x + RCOLUMN_OFFSET * scale))
	{
		return Menu_PointerSlide(m, item, px, scale) ? menu_move_sound : sound;
	}

	/* the menu's own Enter: it starts a key binding, and refuses a greyed item */
	if (m->key)
	{
		const char *s = m->key(m, K_ENTER);

		sound = s ? s : sound;
	}

	return sound;
}
