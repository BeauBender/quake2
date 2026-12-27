/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * =======================================================================
 *
 * The touch layer: zones, the finger tracker and the gamepad output.
 * See header/touch.h.
 *
 * =======================================================================
 */

#include <math.h>
#include <string.h>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include "header/touch.h"
#include "../refresh/metal/common/rm_safe_area.h"

/* Button zone to the gamepad button it presses; -1 for none. */
static const int zone_button[TZ_ALL] = {
	[TZ_MOVE] = -1, [TZ_LOOK] = -1, [TZ_FIRE] = -1,
	[TZ_JUMP] = TOUCH_BTN_SOUTH,
	[TZ_CROUCH] = TOUCH_BTN_EAST,
	[TZ_NEXTWEAP] = TOUCH_BTN_NORTH,
	[TZ_PREVWEAP] = TOUCH_BTN_LEFT_SHOULDER,
	[TZ_USE] = TOUCH_BTN_WEST,
	[TZ_INVEN] = TOUCH_BTN_BACK,
	[TZ_HELP] = TOUCH_BTN_DPAD_UP,
	[TZ_MENU] = TOUCH_BTN_START,
	[TZ_CONSOLE] = TOUCH_BTN_MISC1,
	[TZM_UP] = TOUCH_BTN_DPAD_UP,
	[TZM_DOWN] = TOUCH_BTN_DPAD_DOWN,
	[TZM_LEFT] = TOUCH_BTN_DPAD_LEFT,
	[TZM_RIGHT] = TOUCH_BTN_DPAD_RIGHT,
	[TZM_OK] = TOUCH_BTN_SOUTH,
	[TZM_BACK] = TOUCH_BTN_EAST
};

/*
 * The buttons that do something else while the inventory is open
 * (Touch_SetInven): the list is drawn from the top down, and the button of
 * the previous weapon is above the next one's in both layouts. The labels
 * are those of the menus' pad.
 */
static const struct
{
	int zone;
	int button;
	const char *label;
} inven_zones[] = {
	{ TZ_PREVWEAP, TOUCH_BTN_DPAD_LEFT, "^" },
	{ TZ_NEXTWEAP, TOUCH_BTN_DPAD_RIGHT, "v" }
};

/* The zone's row in inven_zones, or -1. */
static int
InvenRow(int zone)
{
	int i;

	for (i = 0; i < (int)(sizeof(inven_zones) / sizeof(inven_zones[0])); i++)
	{
		if (inven_zones[i].zone == zone)
		{
			return i;
		}
	}

	return -1;
}

/* A coordinate the layer can use: not a NaN, not infinite. */
static int
Usable(float x, float y)
{
	return isfinite(x) && isfinite(y);
}

static int
IsStick(int zone)
{
	return zone == TZ_MOVE || zone == TZ_LOOK;
}

static float
ClampScale(float scale)
{
	/* a NaN or a value out of range gives a usable scale */
	if (!(scale >= TOUCH_SCALE_MIN))
	{
		return scale > TOUCH_SCALE_MAX ? TOUCH_SCALE_MAX : TOUCH_SCALE_MIN;
	}

	return scale > TOUCH_SCALE_MAX ? TOUCH_SCALE_MAX : scale;
}

static touch_rect_t
Rect(float x, float y, float w, float h)
{
	touch_rect_t r;

	r.x = x;
	r.y = y;
	r.w = w > 0 ? w : 0;
	r.h = h > 0 ? h : 0;
	return r;
}

/*
 * A button is at least this many points at the default size (Apple's
 * interface guidelines, 44 x 44): a short window, an iPhone SE's 375
 * points, would give 41. In landscape the scale applies on top of it; in
 * portrait it holds at every scale, as far as the width has the room.
 */
#define TOUCH_MIN_TARGET 44.0f

/*
 * Whether the safe area is taller than it is wide; a square one is
 * landscape, and so is the layout of a state that has none yet.
 */
static int
IsPortrait(touch_rect_t safe)
{
	return safe.h > safe.w;
}

/*
 * The layout, for landscape: a strip at the top with the inventory, the
 * menu, the console and the help computer; below it the move stick on
 * the left half and the look stick up to the buttons; two columns of
 * buttons at the right edge, the fire button at the bottom right.
 *
 * In portrait (TASK240): the same strip; the two sticks side by side at
 * the bottom, each half the width, in the lower two fifths at most; on
 * top of them a column of buttons at each edge, fire, jump and use at the
 * right, crouch, next and previous weapon at the left, the middle third
 * of the width left free. A button is held to a width and to a height: two
 * columns and the menu's pad fit side by side (4.1 buttons), and three
 * rows (3.1 buttons) fit between the strip and the sticks.
 */
void
Touch_MakeLayout(touch_layout_t *l, touch_rect_t safe, float scale, int swap)
{
	float u, top, side, b, p, right, bottom, cx, depth = 0.0f;
	int i;

	memset(l, 0, sizeof(*l));
	scale = ClampScale(scale);

	if (!(safe.w > 0) || !(safe.h > 0))
	{
		return;
	}

	u = safe.w < safe.h ? safe.w : safe.h;

	if (IsPortrait(safe))
	{
		depth = fminf(0.4f * safe.h, 0.5f * safe.w);	/* the height of the sticks' zones */
		top = fminf(fmaxf(TOUCH_MIN_TARGET, 0.1f * safe.w * scale), 0.2f * safe.w);
		b = fminf(fmaxf(TOUCH_MIN_TARGET, 0.11f * safe.w * scale), safe.w / 4.5f);

		/* the room with the strip at its largest, so a larger size is never a smaller button */
		b = fminf(b, (safe.h - depth - 0.2f * safe.w) / 3.1f);
	}
	else
	{
		top = TOUCH_MIN_TARGET > 0.1f * u ? TOUCH_MIN_TARGET : 0.1f * u;	/* the strip of the small buttons */
		b = TOUCH_MIN_TARGET > 0.11f * u ? TOUCH_MIN_TARGET : 0.11f * u;	/* a button */
		top *= scale;
		b *= scale;

		/*
		 * The floor and the scale must leave the layout inside the rectangle:
		 * the strip's two middle buttons span 2.5 top and are a quarter of the
		 * height at most, so of the width too; below the strip the right column and the d-pad span 3.1 b
		 * (2 p + b); and the look zone, 0.5 w - 2 p = 0.5 w - 2.1 b, stays a
		 * button wide, so b is at most w / 6.2.
		 */
		if (top > 0.25f * safe.h)
		{
			top = 0.25f * safe.h;
		}

		if (b > (safe.h - top) / 3.1f)
		{
			b = (safe.h - top) / 3.1f;
		}

		if (b > safe.w / 6.2f)
		{
			b = safe.w / 6.2f;
		}
	}

	p = 1.05f * b;				/* the pitch of the grid */
	right = safe.x + safe.w;
	bottom = safe.y + safe.h;
	cx = safe.x + safe.w * 0.5f;

	l->radius = 0.18f * u * scale;

	if (IsPortrait(safe))
	{
		const float y0 = bottom - depth - b;	/* row 0, on top of the sticks */

		/* the ring fits its zone at every scale: 0.4 of the width is below half of it, and below depth */
		l->radius = fminf(l->radius, 0.2f * safe.w);

		l->zone[TZ_MOVE] = Rect(safe.x, bottom - depth, safe.w * 0.5f, depth);
		l->zone[TZ_LOOK] = Rect(cx, bottom - depth, safe.w * 0.5f, depth);

		l->zone[TZ_FIRE] = Rect(right - b, y0, b, b);
		l->zone[TZ_JUMP] = Rect(right - b, y0 - p, b, b);
		l->zone[TZ_USE] = Rect(right - b, y0 - 2.0f * p, b, b);
		l->zone[TZ_CROUCH] = Rect(safe.x, y0, b, b);
		l->zone[TZ_NEXTWEAP] = Rect(safe.x, y0 - p, b, b);
		l->zone[TZ_PREVWEAP] = Rect(safe.x, y0 - 2.0f * p, b, b);
	}
	else
	{
		l->zone[TZ_MOVE] = Rect(safe.x, safe.y + top, safe.w * 0.5f, safe.h - top);
		l->zone[TZ_LOOK] = Rect(cx, safe.y + top, safe.w * 0.5f - 2.0f * p, safe.h - top);

		/* column 0 is the right-most, row 0 the bottom one */
		l->zone[TZ_FIRE] = Rect(right - b, bottom - b, b, b);
		l->zone[TZ_JUMP] = Rect(right - b, bottom - p - b, b, b);
		l->zone[TZ_USE] = Rect(right - b, bottom - 2.0f * p - b, b, b);
		l->zone[TZ_CROUCH] = Rect(right - p - b, bottom - b, b, b);
		l->zone[TZ_NEXTWEAP] = Rect(right - p - b, bottom - p - b, b, b);
		l->zone[TZ_PREVWEAP] = Rect(right - p - b, bottom - 2.0f * p - b, b, b);
	}

	l->zone[TZ_MENU] = Rect(cx - top - 0.25f * top, safe.y, top, top);
	l->zone[TZ_CONSOLE] = Rect(cx + 0.25f * top, safe.y, top, top);

	/*
	 * The inventory and the help computer, outside those two with a gap of
	 * 0.25 top: 5 top in all. The width has the room for that in portrait
	 * and in a landscape window at least 440 points wide; in a smaller one
	 * these two get narrower, not below half of top.
	 */
	side = fminf(top, 0.5f * safe.w - 1.5f * top);
	l->zone[TZ_INVEN] = Rect(cx - 1.5f * top - side, safe.y, side, top);
	l->zone[TZ_HELP] = Rect(cx + 1.5f * top, safe.y, side, top);

	/*
	 * The menu mode: a d-pad in a cross at the bottom left, OK and Back
	 * in the corner at the bottom right (where the game's buttons are in
	 * landscape), the console button where it always is.
	 */
	l->zone[TZM_UP] = Rect(safe.x + p, bottom - 2.0f * p - b, b, b);
	l->zone[TZM_DOWN] = Rect(safe.x + p, bottom - b, b, b);
	l->zone[TZM_LEFT] = Rect(safe.x, bottom - p - b, b, b);
	l->zone[TZM_RIGHT] = Rect(safe.x + 2.0f * p, bottom - p - b, b, b);
	l->zone[TZM_OK] = Rect(right - b, bottom - p - b, b, b);
	l->zone[TZM_BACK] = Rect(right - p - b, bottom - b, b, b);
	l->safe = safe;

	if (swap)
	{
		for (i = 0; i < TZ_ALL; i++)
		{
			l->zone[i].x = safe.x + safe.w - (l->zone[i].x - safe.x) - l->zone[i].w;
		}
	}
}

/* Whether the zone can be pressed in the mode now: switched off, the game has the Menu button alone (Touch_SetOn). */
static int
ZoneOn(const touch_t *t, int zone)
{
	return t->menu || !t->menus_only || zone == TZ_MENU;
}

static int
Inside(touch_rect_t r, float x, float y)
{
	return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/*
 * What lies between the four keys of the menus' pad, on its two bars: from
 * the first key of each to the last. A thumb there has missed a key, and
 * means no item that is drawn under it (FIX505).
 */
static int
BetweenKeys(const touch_rect_t *zone, float x, float y)
{
	const touch_rect_t l = zone[TZM_LEFT], r = zone[TZM_RIGHT], u = zone[TZM_UP], d = zone[TZM_DOWN];

	/* mirrored (Touch_MakeLayout, swap), the right key is the first one */
	return Inside(Rect(fminf(l.x, r.x), l.y, fabsf(r.x - l.x), l.h), x, y) ||
		Inside(Rect(u.x, u.y, u.w, d.y - u.y), x, y);
}

/* No finger that is down can become a tap any more. */
static void
DropPresses(touch_t *t)
{
	memset(t->press, 0, sizeof(t->press));
}

void
Touch_Reset(touch_t *t)
{
	memset(t->finger, 0, sizeof(t->finger));
	DropPresses(t);
}

void
Touch_SetLayout(touch_t *t, touch_rect_t safe, float scale, int swap)
{
	const touch_rect_t was = t->layout.safe;
	const int portrait = IsPortrait(was);

	Touch_MakeLayout(&t->layout, safe, scale, swap);

	/*
	 * The window turned: where a held finger went down means nothing in
	 * the new layout, so it lets go and must lift. A change of the insets
	 * within one orientation keeps it.
	 */
	if (portrait != IsPortrait(t->layout.safe))
	{
		Touch_Reset(t);
	}

	/* the picture lies in the safe rectangle: moved, it is not what the finger went down on */
	if (was.x != t->layout.safe.x || was.y != t->layout.safe.y ||
		was.w != t->layout.safe.w || was.h != t->layout.safe.h)
	{
		DropPresses(t);
	}
}

static touch_finger_t *
Find(touch_t *t, uint64_t id)
{
	int i;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (t->finger[i].active && t->finger[i].id == id)
		{
			return &t->finger[i];
		}
	}

	return NULL;
}

/* The entry of a finger that may become a tap, -1 for none. */
static int
FindPress(const touch_t *t, uint64_t id)
{
	int i;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (t->press[i].active && t->press[i].id == id)
		{
			return i;
		}
	}

	return -1;
}

void
Touch_Up(touch_t *t, uint64_t id)
{
	touch_finger_t *f = Find(t, id);
	const int p = FindPress(t, id);

	if (f)
	{
		memset(f, 0, sizeof(*f));
	}

	if (p >= 0)
	{
		memset(&t->press[p], 0, sizeof(t->press[p]));
	}
}

/* A finger went down on no control of the menu mode. */
static void
AddPress(touch_t *t, uint64_t id, float x, float y)
{
	int i;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		touch_press_t *p = &t->press[i];

		if (!p->active)
		{
			p->active = 1;
			p->id = id;
			p->x = x;
			p->y = y;
			return;
		}
	}
}

void
Touch_Down(touch_t *t, uint64_t id, float x, float y)
{
	int i, zone = -1;
	touch_finger_t *f;

	/* a finger down again without a lift starts fresh */
	Touch_Up(t, id);

	if (t->hidden)
	{
		return;
	}

	/*
	 * No check of the position here: Inside() is false for a NaN and for
	 * an infinity (every comparison with a NaN is false, and an infinite x
	 * is not below the zone's edge), so such a finger finds no zone. As a
	 * tap (AddPress) it is checked.
	 */
	if (t->menu)
	{
		/* the console button, then the pad: the zones after the game's */
		for (i = TZ_CONSOLE; i < TZ_ALL && zone < 0; i++)
		{
			if (Inside(t->layout.zone[i], x, y))
			{
				zone = i;
			}
		}
	}
	else
	{
		/* the buttons first, then the sticks */
		for (i = TZ_FIRE; i < TZ_COUNT && zone < 0; i++)
		{
			if (ZoneOn(t, i) && Inside(t->layout.zone[i], x, y))
			{
				zone = i;
			}
		}

		for (i = TZ_MOVE; i <= TZ_LOOK && zone < 0; i++)
		{
			if (ZoneOn(t, i) && Inside(t->layout.zone[i], x, y))
			{
				zone = i;
			}
		}
	}

	if (zone < 0)
	{
		if (t->menu && Usable(x, y) && !BetweenKeys(t->layout.zone, x, y))
		{
			AddPress(t, id, x, y);
		}

		return;
	}

	/* one finger to a zone */
	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (t->finger[i].active && t->finger[i].zone == zone)
		{
			return;
		}
	}

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (!t->finger[i].active)
		{
			break;
		}
	}

	if (i == TOUCH_MAX_FINGERS)
	{
		return;
	}

	f = &t->finger[i];
	memset(f, 0, sizeof(*f));
	f->active = 1;
	f->id = id;
	f->zone = zone;
	f->ox = f->x = x;
	f->oy = f->y = y;

	if (zone_button[zone] >= 0)
	{
		t->pressed_on[zone_button[zone]] = t->page;
	}
}

void
Touch_Motion(touch_t *t, uint64_t id, float x, float y)
{
	touch_finger_t *f = Find(t, id);
	const int p = FindPress(t, id);

	if (p >= 0)
	{
		const float dx = x - t->press[p].x, dy = y - t->press[p].y;

		/* too far, or no number: it is no tap, wherever it lifts */
		if (!(dx * dx + dy * dy <= TOUCH_TAP_SLOP * TOUCH_TAP_SLOP))
		{
			t->press[p].active = 0;
		}

		return;
	}

	if (!f || !Usable(x, y))
	{
		return;
	}

	f->x = x;
	f->y = y;

	/* a button finger that left its button stays released until it lifts */
	if (!IsStick(f->zone) && !Inside(t->layout.zone[f->zone], x, y))
	{
		f->off = 1;
	}
}

static int
ToAxis(float v)
{
	int a;

	/*
	 * The range is symmetric, 32767 each way. v is clamped to it first. v
	 * is not always finite: a very small layout can overflow to an
	 * infinity, and inf / inf is a NaN. A NaN passes both comparisons, so
	 * the result is whatever lroundf gives, and the clamp of the integer
	 * below keeps it in the range either way.
	 */
	if (v > 1.0f)
	{
		v = 1.0f;
	}

	if (v < -1.0f)
	{
		v = -1.0f;
	}

	a = (int)lroundf(v * (float)TOUCH_AXIS_MAX);

	if (a > TOUCH_AXIS_MAX)
	{
		a = TOUCH_AXIS_MAX;
	}

	if (a < TOUCH_AXIS_MIN)
	{
		a = TOUCH_AXIS_MIN;
	}

	return a;
}

void
Touch_Output(const touch_t *t, int *axes, uint32_t *buttons)
{
	int i;

	memset(axes, 0, TOUCH_NUM_AXES * sizeof(int));
	*buttons = 0;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		const touch_finger_t *f = &t->finger[i];

		if (!f->active)
		{
			continue;
		}

		if (IsStick(f->zone))
		{
			float dx, dy, len, r = t->layout.radius;
			int base = (f->zone == TZ_MOVE) ? TOUCH_AXIS_LEFTX : TOUCH_AXIS_RIGHTX;

			if (!(r > 0))
			{
				continue;
			}

			dx = (f->x - f->ox) / r;
			dy = (f->y - f->oy) / r;
			len = sqrtf(dx * dx + dy * dy);

			/* the deflection is clamped to the radius, in its direction */
			if (len > 1.0f)
			{
				dx /= len;
				dy /= len;
			}

			axes[base] = ToAxis(dx);
			axes[base + 1] = ToAxis(dy);
		}
		else if (!f->off)
		{
			if (f->zone == TZ_FIRE)
			{
				axes[TOUCH_AXIS_RTRIG] = TOUCH_AXIS_MAX;
			}
			else
			{
				const int row = t->inven ? InvenRow(f->zone) : -1;
				const int button = row < 0 ? zone_button[f->zone] : inven_zones[row].button;

				if (button >= 0 && button < TOUCH_NUM_BUTTONS)
				{
					*buttons |= 1u << button;
				}
			}
		}
	}
}

void
Touch_SetMode(touch_t *t, int menu)
{
	menu = menu != 0;

	if (t->menu != menu)
	{
		Touch_Reset(t);
		t->menu = menu;
	}
}

void
Touch_SetInven(touch_t *t, int open)
{
	int i;

	open = open != 0;

	if (t->inven == open)
	{
		return;
	}

	t->inven = open;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (InvenRow(t->finger[i].zone) >= 0)
		{
			memset(&t->finger[i], 0, sizeof(t->finger[i]));
		}
	}
}

void
Touch_SetShown(touch_t *t, int shown)
{
	if (!shown)
	{
		Touch_Reset(t);
	}

	t->hidden = !shown;
}

void
Touch_SetOn(touch_t *t, int on)
{
	const int menus_only = !on;

	if (t->menus_only != menus_only)
	{
		Touch_Reset(t);
		t->menus_only = menus_only;
	}
}

void
Touch_SetPage(touch_t *t, unsigned page)
{
	if (t->page != page)
	{
		DropPresses(t);
		t->page = page;
	}
}

int
Touch_PressedOn(const touch_t *t, int button, unsigned page)
{
	return button >= 0 && button < TOUCH_NUM_BUTTONS && t->pressed_on[button] == page;
}

int
Touch_Tapped(const touch_t *t, uint64_t id, float *x, float *y)
{
	const int p = FindPress(t, id);

	if (p < 0)
	{
		return 0;
	}

	*x = t->press[p].x;
	*y = t->press[p].y;
	return 1;
}

int
Touch_StickKept(int in_use, int touch_axis, int kept)
{
	return (in_use && touch_axis == 0) ? 0 : kept;
}

static float
ClampF(float v, float lo, float hi)
{
	if (hi < lo)
	{
		return lo;
	}

	return v < lo ? lo : (v > hi ? hi : v);
}

/* A held finger in a zone, or NULL. */
static const touch_finger_t *
HeldIn(const touch_t *t, int zone)
{
	int i;

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (t->finger[i].active && t->finger[i].zone == zone)
		{
			return &t->finger[i];
		}
	}

	return NULL;
}

static int
AddDraw(touch_draw_t *out, int n, int max, touch_rect_t r, const char *label, int pressed, int kind)
{
	if (n < max)
	{
		out[n].r = r;
		out[n].label = label;
		out[n].pressed = pressed;
		out[n].kind = kind;
		n++;
	}

	return n;
}

/*
 * The ring of a stick: as wide as two radii, held to what the zone
 * can take; at rest in the middle of the zone, held where the finger
 * went down, moved inside the safe rectangle. A held stick has a knob
 * that follows the finger as far as the axis reads it.
 */
static int
AddStick(const touch_t *t, int zone, touch_draw_t *out, int n, int max)
{
	const touch_layout_t *l = &t->layout;
	const touch_rect_t z = l->zone[zone];
	const touch_finger_t *f = HeldIn(t, zone);
	float side = 2.0f * l->radius, x, y;
	touch_rect_t ring;

	if (side > z.w)
	{
		side = z.w;
	}

	if (side > z.h)
	{
		side = z.h;
	}

	if (f)
	{
		x = f->ox - side * 0.5f;
		y = f->oy - side * 0.5f;
	}
	else
	{
		x = z.x + (z.w - side) * 0.5f;
		y = z.y + (z.h - side) * 0.5f;
	}

	ring = Rect(ClampF(x, l->safe.x, l->safe.x + l->safe.w - side),
			ClampF(y, l->safe.y, l->safe.y + l->safe.h - side), side, side);
	n = AddDraw(out, n, max, ring, NULL, f != NULL, TD_RING);

	if (f && l->radius > 0)
	{
		const float k = side * 0.35f;
		const float reach = (side - k) * 0.5f;
		float dx = f->x - f->ox, dy = f->y - f->oy;
		const float len = sqrtf(dx * dx + dy * dy);
		touch_rect_t knob;

		if (len > l->radius)
		{
			dx *= l->radius / len;
			dy *= l->radius / len;
		}

		dx *= reach / l->radius;
		dy *= reach / l->radius;

		/* inside the ring, which is inside the safe rectangle */
		knob = Rect(ring.x + (side - k) * 0.5f + dx, ring.y + (side - k) * 0.5f + dy, k, k);
		n = AddDraw(out, n, max, knob, NULL, 1, TD_KNOB);
	}

	return n;
}

typedef struct
{
	int zone;
	const char *label;
} button_def_t;

static const button_def_t game_buttons[] = {
	{ TZ_FIRE, "Fire" }, { TZ_JUMP, "Jump" }, { TZ_USE, "Use" }, { TZ_CROUCH, "Duck" },
	{ TZ_NEXTWEAP, "Next" }, { TZ_PREVWEAP, "Prev" }, { TZ_INVEN, "Inv" }, { TZ_MENU, "Menu" },
	{ TZ_CONSOLE, "Con" }, { TZ_HELP, "Help" }
};

static const button_def_t menu_buttons[] = {
	{ TZM_UP, "^" }, { TZM_DOWN, "v" }, { TZM_LEFT, "<" }, { TZM_RIGHT, ">" },
	{ TZM_OK, "OK" }, { TZM_BACK, "Back" }, { TZ_CONSOLE, "Con" }
};

int
Touch_Drawables(const touch_t *t, touch_draw_t *out, int max)
{
	const button_def_t *set = t->menu ? menu_buttons : game_buttons;
	const int nset = (int)(t->menu ? sizeof(menu_buttons) / sizeof(menu_buttons[0])
			: sizeof(game_buttons) / sizeof(game_buttons[0]));
	int i, n = 0;

	if (t->hidden || !out || !(t->layout.safe.w > 0))
	{
		return 0;
	}

	if (!t->menu && !t->menus_only)
	{
		n = AddStick(t, TZ_MOVE, out, n, max);
		n = AddStick(t, TZ_LOOK, out, n, max);
	}

	for (i = 0; i < nset; i++)
	{
		const touch_finger_t *f = HeldIn(t, set[i].zone);
		const int row = t->inven ? InvenRow(set[i].zone) : -1;

		if (!ZoneOn(t, set[i].zone))
		{
			continue;
		}

		n = AddDraw(out, n, max, t->layout.zone[set[i].zone],
				row < 0 ? set[i].label : inven_zones[row].label, f != NULL && !f->off, TD_BUTTON);
	}

	return n;
}

int
Touch_LabelScale(const char *label, float w_px, int max_scale)
{
	size_t len;
	int s = 0;

	if (!label || !label[0] || !(w_px > 0) || max_scale < 1)
	{
		return 0;
	}

	len = strlen(label);

	while (s < max_scale && (float)(len * 8 * (size_t)(s + 1)) <= w_px)
	{
		s++;
	}

	return s;
}

touch_rect_t
Touch_SafeRect(touch_rect_t safe, float density, int pw, int ph, int w, int h)
{
	if (safe.w > 0 && safe.h > 0)
	{
		return safe;
	}

	if (density > 0.0f && pw > 0 && ph > 0)
	{
		return Rect(0, 0, (float)pw / density, (float)ph / density);
	}

	return Rect(0, 0, (float)w, (float)h);
}

touch_rect_t
Touch_ToViddef(touch_rect_t r, touch_rect_t safe, float density, int pw, int ph, int vw, int vh)
{
	rm_inset_t in;
	rm_present_t p;

	if (!(density > 0.0f) || pw <= 0 || ph <= 0 || vw <= 0 || vh <= 0)
	{
		return Rect(0, 0, 0, 0);
	}

	/*
	 * The renderer's rule, one copy (common/rm_safe_area.h): the insets
	 * from the safe rectangle (none when refused), then the frame 1:1 on
	 * the rectangle's bottom-left corner, cropped to it. A window pixel
	 * (px, py) is frame pixel (px - dst_x, py - dst_y + src_y).
	 */
	rm_safe_area_insets(safe.x, safe.y, safe.w, safe.h, density, pw, ph, &in);

	if (!rm_safe_area_region(vw, vh, pw, ph, &in, &p))
	{
		return Rect(0, 0, 0, 0);
	}

	return Rect(r.x * density - (float)p.dst_x, r.y * density - (float)(p.dst_y - p.src_y),
			r.w * density, r.h * density);
}

int
Touch_Supported(void)
{
#if defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST
	return 1;
#else
	return 0;
#endif
}

int
Touch_WantBind(int have_config, int bound)
{
	return !have_config && !bound;
}

int
Touch_WantText(int console_or_message, int menu_open, int menu_field)
{
	return console_or_message || (menu_open && menu_field);
}

int
Touch_TextInput(int want, int applied, int active, int *asks)
{
	want = want != 0;

	if (want != applied)
	{
		*asks = 0;
		return want;
	}

	if (!want || active)
	{
		/* the system agrees: the next stop is a new one */
		*asks = 0;
		return -1;
	}

	/*
	 * Asked for, and the system stopped it on its own (the hide key of an
	 * iPad), or never started it: ask again, but only a few times in a row,
	 * so a start that keeps failing, or a keyboard that is never shown
	 * (a hardware one), is not asked for on every frame.
	 */
	if (*asks < TOUCH_TEXT_ASKS)
	{
		(*asks)++;
		return 1;
	}

	return -1;
}

int
Touch_Shown(int on, int pad_used, int pad_coming, int keyboard, int in_menu)
{
	return pad_used && !pad_coming && (!keyboard || (on && in_menu));
}

touch_tap_result_t
Touch_CommandTap(touch_tap_t *t, int supported, int command, int hardware, int down, int bound, uint64_t ms)
{
	if (!supported)
	{
		return TOUCH_TAP_PASS;
	}

	if (!command)
	{
		/* a chord; a key let go is none */
		if (down)
		{
			t->armed = 0;
		}

		return TOUCH_TAP_PASS;
	}

	if (down)
	{
		if (t->held)
		{
			/* the other Command key, or a repeat */
			t->armed = 0;
			return TOUCH_TAP_TAKE;
		}

		if (bound || !hardware)
		{
			return TOUCH_TAP_PASS;
		}

		t->held = t->armed = 1;
		t->ms = ms;
		return TOUCH_TAP_TAKE;
	}

	if (!t->held)
	{
		return TOUCH_TAP_PASS;
	}

	t->held = 0;

	if (t->armed && hardware && !bound && ms >= t->ms && ms - t->ms <= TOUCH_TAP_MS)
	{
		return TOUCH_TAP_ESCAPE;
	}

	return TOUCH_TAP_TAKE;
}
