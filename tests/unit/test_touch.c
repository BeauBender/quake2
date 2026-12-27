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
 * The touch layer (TASK150, src/client/input/touch.c): fingers in, the
 * two sticks, the trigger and the buttons of a virtual gamepad out.
 *
 * - A finger down in a stick zone is that stick's origin; half the stick
 *   radius is half deflection, past the radius is full deflection and
 *   never outside -32768 to 32767; lifting returns the stick to 0.
 * - Fingers are followed by id, each bound to the zone it went down in;
 *   a finger that slides out of its stick zone keeps it, one that went
 *   down outside every zone does nothing, one zone takes one finger.
 * - A button presses on down inside it and releases on up or when the
 *   finger slides off it.
 * - Every zone lies inside the safe rectangle (an iPhone's and two
 *   iPads', at the scales 0.5, 1 and 2, mirrored or not), none overlaps
 *   another, and the mirror is exact.
 * - The overlay is drawn over the hit zones (FIX210): with a safe-area
 *   inset (four device windows) every zone's corners land in viddef where
 *   ref_metal's frame puts the points a finger hits; with no inset the
 *   rectangles are the ones drawn before.
 * - Portrait has its own layout (TASK240): the sticks at the bottom, the
 *   buttons in two columns on top of them, 44 points at every scale where
 *   the width has the room; landscape is byte for byte what it was before;
 *   a turn lets go.
 *
 * - The safe rectangle (FIX399, Touch_SafeRect) is SDL's, or the whole
 *   window when it has an empty one: the pixels over the density, or the
 *   whole points with no density or no size in pixels.
 * - The switch, in_touch (TASK335): a change from the menu, the console or
 *   a loaded configuration is there at the next use, lets every finger go,
 *   and leaves the Menu button and the menu mode.
 *
 * - The inventory, the help computer and the previous weapon (TASK359):
 *   in the strip at the top and above the next weapon, in both layouts,
 *   and no other zone gave way to them.
 *
 * - The open inventory (TASK364): the previous and the next weapon's button
 *   move the selection in its list, and say so; no zone moves, nothing else
 *   changes, and only a finger on one of those two is let go.
 *
 * - A tap in the menu mode (TASK358): a finger that goes down on no control,
 *   stays within 10 points and lifts, at the place where it went down; none
 *   when it was let go in between, or when the page or the safe rectangle
 *   changed. What a menu does with it is in tests/menu/menukey_test.c.
 *
 * Not proven here: the SDL glue (the virtual joystick, the events), see
 * the TASK150 runbook.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/input/header/touch.h"

/* The safe rectangles of C2's cases: an iPhone 17 landscape (59 points of corner each side), two iPads. */
static const touch_rect_t screens[] = {
	{ 59, 0, 734, 372 },
	{ 0, 24, 1194, 810 },
	{ 0, 24, 1366, 1000 }
};
#define NSCREENS ((int)(sizeof(screens) / sizeof(screens[0])))

static const float scales[] = { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
#define NSCALES ((int)(sizeof(scales) / sizeof(scales[0])))

static touch_t T;

static void
t_setup(touch_rect_t safe, float scale, int swap)
{
	memset(&T, 0, sizeof(T));
	Touch_SetLayout(&T, safe, scale, swap);
}

static float
cx(int zone)
{
	return T.layout.zone[zone].x + T.layout.zone[zone].w * 0.5f;
}

static float
cy(int zone)
{
	return T.layout.zone[zone].y + T.layout.zone[zone].h * 0.5f;
}

static void
t_out(int *axes, uint32_t *buttons)
{
	Touch_Output(&T, axes, buttons);
}

/*
 * Whether the layout of a game that has the inventory open is l, the one
 * Touch_MakeLayout gives, byte for byte: opened before it was made and after
 * (TASK364). So what a test holds of l's zones holds with it open too.
 */
static int
t_same_open(const touch_layout_t *l, touch_rect_t safe, float scale, int swap)
{
	static touch_t o;
	int same;

	memset(&o, 0, sizeof(o));
	Touch_SetInven(&o, 1);
	Touch_SetLayout(&o, safe, scale, swap);
	same = !memcmp(&o.layout, l, sizeof(*l));
	Touch_SetInven(&o, 0);
	same = same && !memcmp(&o.layout, l, sizeof(*l));
	Touch_SetInven(&o, 1);
	return same && !memcmp(&o.layout, l, sizeof(*l));
}

static int
t_find(const touch_draw_t *d, int n, touch_rect_t r)
{
	int i;

	for (i = 0; i < n; i++)
	{
		if (d[i].kind == TD_BUTTON && d[i].r.x == r.x && d[i].r.y == r.y && d[i].r.w == r.w && d[i].r.h == r.h)
		{
			return i;
		}
	}

	return -1;
}

TEST(touch_half_radius_is_half_deflection_and_lift_returns_to_zero)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	float r;

	t_setup(screens[0], 1.0f, 0);
	r = T.layout.radius;
	T_CHECK(r > 0);

	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);

	Touch_Motion(&T, 1, cx(TZ_MOVE) + r * 0.5f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= 16383 && axes[TOUCH_AXIS_LEFTX] <= 16384);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTY], 0);

	/* up is y negative */
	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - r * 0.5f);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_CHECK(axes[TOUCH_AXIS_LEFTY] <= -16383 && axes[TOUCH_AXIS_LEFTY] >= -16384);

	Touch_Up(&T, 1);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);
	T_EQ_INT((int)btn, 0);
}

TEST(touch_past_the_radius_is_full_deflection_never_beyond_the_range)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	float r;

	t_setup(screens[0], 1.0f, 0);
	r = T.layout.radius;

	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE) + r * 3.0f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);

	Touch_Motion(&T, 1, cx(TZ_MOVE) - r * 3.0f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= -32768);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] <= -32767);

	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) + r * 1000.0f);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 32767);

	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - r * 1000.0f);
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTY] >= -32768 && axes[TOUCH_AXIS_LEFTY] <= -32767);

	/* a diagonal is clamped to the radius in its direction: the length stays within a full deflection */
	Touch_Motion(&T, 1, cx(TZ_MOVE) + r * 5.0f, cy(TZ_MOVE) + r * 5.0f);
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] > 0 && axes[TOUCH_AXIS_LEFTX] <= 32767);
	T_CHECK(axes[TOUCH_AXIS_LEFTY] > 0 && axes[TOUCH_AXIS_LEFTY] <= 32767);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], axes[TOUCH_AXIS_LEFTY]);
	T_CHECK((double)axes[TOUCH_AXIS_LEFTX] * axes[TOUCH_AXIS_LEFTX] * 2.0 <= 32768.0 * 32768.0);
}

TEST(touch_stick_radius_is_a_thumb_sized_share_of_the_short_side)
{
	int s;

	for (s = 0; s < NSCREENS; s++)
	{
		touch_layout_t l;
		const float u = screens[s].w < screens[s].h ? screens[s].w : screens[s].h;

		Touch_MakeLayout(&l, screens[s], 1.0f, 0);
		T_CHECK(l.radius >= 0.15f * u && l.radius <= 0.2f * u);
	}
}

TEST(touch_two_fingers_move_the_two_sticks_independently)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	float r;

	t_setup(screens[1], 1.0f, 0);
	r = T.layout.radius;

	Touch_Down(&T, 10, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Down(&T, 11, cx(TZ_LOOK), cy(TZ_LOOK));

	Touch_Motion(&T, 10, cx(TZ_MOVE) + r, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTY], 0);

	Touch_Motion(&T, 11, cx(TZ_LOOK), cy(TZ_LOOK) + r * 0.5f);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
	T_CHECK(axes[TOUCH_AXIS_RIGHTY] >= 16383 && axes[TOUCH_AXIS_RIGHTY] <= 16384);

	/* lifting the first leaves the second */
	Touch_Up(&T, 10);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_CHECK(axes[TOUCH_AXIS_RIGHTY] >= 16383);

	Touch_Up(&T, 11);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTY], 0);
}

TEST(touch_finger_sliding_out_of_its_zone_keeps_its_binding)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	float r;

	t_setup(screens[0], 1.0f, 0);
	r = T.layout.radius;

	/* the move stick's finger slides into the look zone, then off the screen */
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_LOOK), cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) + r * 0.5f);
	Touch_Motion(&T, 1, -500.0f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], -32767);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	/* and a second finger in the move zone is not given the stick meanwhile */
	Touch_Down(&T, 2, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 2, cx(TZ_MOVE), cy(TZ_MOVE) - r);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], -32767);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);
}

TEST(touch_finger_down_outside_every_zone_does_nothing)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	int i;

	t_setup(screens[0], 1.0f, 0);

	/* off the screen, the corner of the housing left of the safe rectangle, and the top strip's gap */
	Touch_Down(&T, 1, -10.0f, -10.0f);
	Touch_Down(&T, 2, screens[0].x - 5.0f, 100.0f);
	Touch_Down(&T, 3, screens[0].x + 1.0f, screens[0].y + 1.0f);

	for (i = 1; i <= 3; i++)
	{
		Touch_Motion(&T, i, 300.0f, 200.0f);
	}

	t_out(axes, &btn);

	for (i = 0; i < TOUCH_NUM_AXES; i++)
	{
		T_EQ_INT(axes[i], 0);
	}

	T_EQ_INT((int)btn, 0);

	/* it does not hold a zone either: a finger in the zone afterwards has the stick */
	Touch_Down(&T, 4, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 4, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
}

TEST(touch_a_zone_takes_one_finger)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);

	Touch_Down(&T, 1, cx(TZ_LOOK), cy(TZ_LOOK));
	Touch_Down(&T, 2, cx(TZ_LOOK) + 5.0f, cy(TZ_LOOK));
	Touch_Motion(&T, 2, cx(TZ_LOOK) + T.layout.radius, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	/* lifting the first frees it */
	Touch_Up(&T, 1);
	Touch_Down(&T, 2, cx(TZ_LOOK), cy(TZ_LOOK));
	Touch_Motion(&T, 2, cx(TZ_LOOK) + T.layout.radius, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 32767);
}

TEST(touch_up_for_an_unknown_finger_changes_nothing)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));

	/* a cancel and an up come as one call; an id never seen is ignored */
	Touch_Up(&T, 999);
	Touch_Motion(&T, 999, 0, 0);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);

	/* the cancel of the finger itself releases it like an up */
	Touch_Up(&T, 1);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
}

TEST(touch_reset_releases_everything)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Down(&T, 3, cx(TZ_JUMP), cy(TZ_JUMP));

	Touch_Reset(&T);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);
	T_EQ_INT((int)btn, 0);
}

TEST(touch_buttons_press_on_down_and_release_on_up)
{
	static const struct
	{
		int zone;
		int bit;
		const char *label;
		int open_bit;	/* the same with the inventory open */
		const char *open_label;
	} map[] = {
		{ TZ_JUMP, TOUCH_BTN_SOUTH, "Jump", TOUCH_BTN_SOUTH, "Jump" },
		{ TZ_CROUCH, TOUCH_BTN_EAST, "Duck", TOUCH_BTN_EAST, "Duck" },
		{ TZ_NEXTWEAP, TOUCH_BTN_NORTH, "Next", TOUCH_BTN_DPAD_RIGHT, "v" },
		{ TZ_PREVWEAP, TOUCH_BTN_LEFT_SHOULDER, "Prev", TOUCH_BTN_DPAD_LEFT, "^" },
		{ TZ_USE, TOUCH_BTN_WEST, "Use", TOUCH_BTN_WEST, "Use" },
		{ TZ_INVEN, TOUCH_BTN_BACK, "Inv", TOUCH_BTN_BACK, "Inv" },
		{ TZ_HELP, TOUCH_BTN_DPAD_UP, "Help", TOUCH_BTN_DPAD_UP, "Help" },
		{ TZ_MENU, TOUCH_BTN_START, "Menu", TOUCH_BTN_START, "Menu" },
		{ TZ_CONSOLE, TOUCH_BTN_MISC1, "Con", TOUCH_BTN_MISC1, "Con" }
	};
	const int nmap = (int)(sizeof(map) / sizeof(map[0]));
	int axes[TOUCH_NUM_AXES];
	touch_draw_t d[TOUCH_MAX_DRAW];
	uint32_t btn;
	int i, n, at, r;

	t_setup(screens[1], 1.0f, 0);

	/* the inventory closed, open (any non-zero) and closed again */
	for (r = 0; r < 3 * nmap; r++)
	{
		const int open = r / nmap == 1;

		i = r % nmap;
		Touch_SetInven(&T, open ? 2 : 0);
		Touch_Down(&T, 5, cx(map[i].zone), cy(map[i].zone));
		t_out(axes, &btn);
		T_EQ_INT((int)btn, 1 << (open ? map[i].open_bit : map[i].bit));
		T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);

		/* the label drawn over it is its own */
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		at = t_find(d, n, T.layout.zone[map[i].zone]);
		T_REQUIRE(at >= 0);
		T_EQ_STR(d[at].label, open ? map[i].open_label : map[i].label);
		T_CHECK(d[at].pressed);

		Touch_Up(&T, 5);
		t_out(axes, &btn);
		T_EQ_INT((int)btn, 0);
	}

	/* every zone of the game but the sticks and fire is in the list */
	T_EQ_INT(nmap, TZ_COUNT - TZ_JUMP);

	/* SDL's numbers, which the glue asserts too */
	T_EQ_INT(TOUCH_BTN_BACK, 4);
	T_EQ_INT(TOUCH_BTN_LEFT_SHOULDER, 9);

	/* fire is the right trigger, no button */
	Touch_Down(&T, 6, cx(TZ_FIRE), cy(TZ_FIRE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_LTRIG], 0);
	T_EQ_INT((int)btn, 0);
	Touch_Up(&T, 6);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);
}

TEST(touch_button_releases_when_the_finger_slides_off_it)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[1], 1.0f, 0);

	Touch_Down(&T, 1, cx(TZ_JUMP), cy(TZ_JUMP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_SOUTH);

	Touch_Motion(&T, 1, cx(TZ_JUMP) + 1.0f, cy(TZ_JUMP) + 1.0f);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_SOUTH);

	/* off it, onto the look stick's zone: released, and it does not turn the view */
	Touch_Motion(&T, 1, cx(TZ_LOOK), cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	/* back on it, still released: a slide off is final until the lift */
	Touch_Motion(&T, 1, cx(TZ_JUMP), cy(TZ_JUMP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);

	Touch_Up(&T, 1);
	Touch_Down(&T, 1, cx(TZ_JUMP), cy(TZ_JUMP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_SOUTH);

	/* the fire button likewise */
	Touch_Up(&T, 1);
	Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Motion(&T, 2, cx(TZ_FIRE) - 1000.0f, cy(TZ_FIRE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);
}

TEST(touch_two_buttons_at_once)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);

	Touch_Down(&T, 1, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Down(&T, 2, cx(TZ_JUMP), cy(TZ_JUMP));
	Touch_Down(&T, 3, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 3, cx(TZ_MOVE), cy(TZ_MOVE) + T.layout.radius);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 32767);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_SOUTH);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 32767);
}

TEST(touch_finger_ids_reused_after_a_lift_start_fresh)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);

	Touch_Down(&T, 7, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 7, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	Touch_Up(&T, 7);

	/* the same id in the look zone: no trace of the move stick, no deflection yet */
	Touch_Down(&T, 7, cx(TZ_LOOK), cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	Touch_Motion(&T, 7, cx(TZ_LOOK) + T.layout.radius * 0.5f, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_CHECK(axes[TOUCH_AXIS_RIGHTX] >= 16383 && axes[TOUCH_AXIS_RIGHTX] <= 16384);

	/* a down for an id still followed (a lift that never came) starts over from where it is */
	Touch_Down(&T, 7, cx(TZ_LOOK) + 3.0f, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

	/* an id of 64 bits */
	Touch_Down(&T, 0xFFFFFFFFFFFFFFFFULL, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 0xFFFFFFFFFFFFFFFFULL, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	Touch_Up(&T, 0xFFFFFFFFFFFFFFFFULL);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
}

static int
t_inside(touch_rect_t r, touch_rect_t s)
{
	const float e = 0.001f;

	return r.x >= s.x - e && r.y >= s.y - e &&
		r.x + r.w <= s.x + s.w + e && r.y + r.h <= s.y + s.h + e;
}

static int
t_overlap(touch_rect_t a, touch_rect_t b)
{
	const float e = 0.001f;

	return a.x < b.x + b.w - e && b.x < a.x + a.w - e &&
		a.y < b.y + b.h - e && b.y < a.y + a.h - e;
}

TEST(touch_zones_lie_in_the_safe_rectangle_and_do_not_overlap)
{
	int s, k, swap, i, j;

	for (s = 0; s < NSCREENS; s++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				touch_layout_t l;

				Touch_MakeLayout(&l, screens[s], scales[k], swap);
				T_CHECK(l.radius > 0);

				for (i = 0; i < TZ_COUNT; i++)
				{
					/* every zone has an area */
					T_CHECK(l.zone[i].w > 0 && l.zone[i].h > 0);
					T_CHECK(t_inside(l.zone[i], screens[s]));

					for (j = i + 1; j < TZ_COUNT; j++)
					{
						T_CHECK(!t_overlap(l.zone[i], l.zone[j]));
					}
				}
			}
		}
	}
}

TEST(touch_swap_mirrors_every_zone)
{
	int s, k, i;

	for (s = 0; s < NSCREENS; s++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			touch_layout_t a, b;

			Touch_MakeLayout(&a, screens[s], scales[k], 0);
			Touch_MakeLayout(&b, screens[s], scales[k], 1);

			T_EQ_FLT(a.radius, b.radius);

			for (i = 0; i < TZ_ALL; i++)
			{
				const float mx = screens[s].x + screens[s].w - (a.zone[i].x - screens[s].x) - a.zone[i].w;

				T_EQ_FLT(b.zone[i].x, mx);
				T_EQ_FLT(b.zone[i].y, a.zone[i].y);
				T_EQ_FLT(b.zone[i].w, a.zone[i].w);
				T_EQ_FLT(b.zone[i].h, a.zone[i].h);
			}

			/* the move stick is on the left unmirrored, and on the right mirrored */
			T_CHECK(a.zone[TZ_MOVE].x < a.zone[TZ_LOOK].x);
			T_CHECK(b.zone[TZ_MOVE].x > b.zone[TZ_LOOK].x);
		}
	}
}

TEST(touch_swap_moves_the_move_stick_to_the_right_half)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 1);
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	T_CHECK(cx(TZ_MOVE) > screens[0].x + screens[0].w * 0.5f);
	Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	t_out(axes, &btn);

	/* still the left axes: only the place of the zone moved */
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
}

TEST(touch_scale_is_held_to_its_range)
{
	touch_layout_t lo, hi, a, b;
	const float nan = 0.0f / 0.0f;
	int i;

	Touch_MakeLayout(&lo, screens[0], 0.5f, 0);
	Touch_MakeLayout(&hi, screens[0], 2.0f, 0);

	Touch_MakeLayout(&a, screens[0], 0.0f, 0);
	Touch_MakeLayout(&b, screens[0], -3.0f, 0);
	T_EQ_FLT(a.radius, lo.radius);
	T_EQ_FLT(b.radius, lo.radius);

	Touch_MakeLayout(&a, screens[0], 9.0f, 0);
	T_EQ_FLT(a.radius, hi.radius);

	Touch_MakeLayout(&a, screens[0], nan, 0);
	T_CHECK(a.radius == a.radius && a.radius > 0);

	for (i = 0; i < TZ_COUNT; i++)
	{
		T_CHECK(a.zone[i].w == a.zone[i].w);
	}

	/* the size follows the scale */
	T_CHECK(hi.radius > lo.radius * 3.9f);
	T_CHECK(hi.zone[TZ_FIRE].w > lo.zone[TZ_FIRE].w * 3.9f);
}

TEST(touch_an_empty_safe_rectangle_gives_no_zone)
{
	static const touch_rect_t bad[] = {
		{ 0, 0, 0, 0 }, { 0, 0, -5, 100 }, { 0, 0, 100, 0 }
	};
	int b, i;

	for (b = 0; b < (int)(sizeof(bad) / sizeof(bad[0])); b++)
	{
		touch_layout_t l;
		int axes[TOUCH_NUM_AXES];
		uint32_t btn;

		Touch_MakeLayout(&l, bad[b], 1.0f, 0);

		for (i = 0; i < TZ_COUNT; i++)
		{
			T_CHECK(l.zone[i].w == 0 && l.zone[i].h == 0);
		}

		/* a finger finds nothing to hold */
		memset(&T, 0, sizeof(T));
		Touch_SetLayout(&T, bad[b], 1.0f, 0);
		Touch_Down(&T, 1, 10, 10);
		Touch_Motion(&T, 1, 50, 50);
		t_out(axes, &btn);

		for (i = 0; i < TOUCH_NUM_AXES; i++)
		{
			T_EQ_INT(axes[i], 0);
		}

		T_EQ_INT((int)btn, 0);
	}
}

/* FIX399: the rectangle IN_TouchSync lays the zones in. 1001x701 pixels at 2 is no whole number of the 500x350 points. */
TEST(touch_safe_rect_is_sdls_or_the_whole_window)
{
	static const struct
	{
		touch_rect_t safe;
		float density;
		int pw, ph;
		touch_rect_t want;
	} c[] = {
		/* no rectangle: the pixels over the density */
		{ { 0, 0, 0, 0 }, 2.0f, 1001, 701, { 0, 0, 500.5f, 350.5f } },
		/* no density, or no size in pixels: the whole points */
		{ { 0, 0, 0, 0 }, 0.0f, 1001, 701, { 0, 0, 500, 350 } },
		{ { 0, 0, 0, 0 }, 2.0f, 0, 701, { 0, 0, 500, 350 } },
		{ { 0, 0, 0, 0 }, 2.0f, 1001, 0, { 0, 0, 500, 350 } },
		/* one side empty is no rectangle */
		{ { 10, 20, 0, 100 }, 2.0f, 1001, 701, { 0, 0, 500.5f, 350.5f } },
		{ { 10, 20, 100, 0 }, 2.0f, 1001, 701, { 0, 0, 500.5f, 350.5f } },
		/* SDL's rectangle stays */
		{ { 10, 20, 300, 200 }, 2.0f, 1001, 701, { 10, 20, 300, 200 } }
	};
	int i;

	for (i = 0; i < (int)(sizeof(c) / sizeof(c[0])); i++)
	{
		const touch_rect_t r = Touch_SafeRect(c[i].safe, c[i].density, c[i].pw, c[i].ph, 500, 350);

		if (r.x != c[i].want.x || r.y != c[i].want.y || r.w != c[i].want.w || r.h != c[i].want.h)
		{
			t_fail(__FILE__, __LINE__, "case %d: got %g %g %gx%g", i, r.x, r.y, r.w, r.h);
		}
	}
}

/*
 * ---- TASK151: the overlay, the menu mode, and the rules moved out of the iOS glue ----
 */

/* The pixels per point of the cases: an iPhone at 3, the iPads at 2. */
static const float ppps[] = { 3.0f, 2.0f, 2.0f };

static const int menu_zones[] = { TZM_UP, TZM_DOWN, TZM_LEFT, TZM_RIGHT, TZM_OK, TZM_BACK, TZ_CONSOLE };
#define NMENUZ ((int)(sizeof(menu_zones) / sizeof(menu_zones[0])))

TEST(touch_menu_zones_lie_in_the_safe_rectangle_and_do_not_overlap)
{
	int s, k, swap, i, j;

	for (s = 0; s < NSCREENS; s++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				touch_layout_t l;

				Touch_MakeLayout(&l, screens[s], scales[k], swap);

				for (i = 0; i < NMENUZ; i++)
				{
					const touch_rect_t a = l.zone[menu_zones[i]];

					T_CHECK(a.w > 0 && a.h > 0);
					T_CHECK(t_inside(a, screens[s]));

					for (j = i + 1; j < NMENUZ; j++)
					{
						T_CHECK(!t_overlap(a, l.zone[menu_zones[j]]));
					}
				}
			}
		}
	}
}

TEST(touch_menu_pad_presses_the_dpad_south_and_east)
{
	static const struct
	{
		int zone;
		uint32_t bit;
	} want[] = {
		{ TZM_UP, TOUCH_BTN_DPAD_UP }, { TZM_DOWN, TOUCH_BTN_DPAD_DOWN },
		{ TZM_LEFT, TOUCH_BTN_DPAD_LEFT }, { TZM_RIGHT, TOUCH_BTN_DPAD_RIGHT },
		{ TZM_OK, TOUCH_BTN_SOUTH }, { TZM_BACK, TOUCH_BTN_EAST },
		{ TZ_CONSOLE, TOUCH_BTN_MISC1 }
	};
	int i, s, swap;

	for (s = 0; s < NSCREENS; s++)
	{
		for (swap = 0; swap < 2; swap++)
		{
			for (i = 0; i < (int)(sizeof(want) / sizeof(want[0])); i++)
			{
				int axes[TOUCH_NUM_AXES];
				uint32_t btn;

				t_setup(screens[s], 1.0f, swap);
				Touch_SetMode(&T, 1);
				Touch_Down(&T, 1, cx(want[i].zone), cy(want[i].zone));
				t_out(axes, &btn);
				T_EQ_INT((int)btn, (int)(1u << want[i].bit));
				T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
				T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);

				Touch_Up(&T, 1);
				t_out(axes, &btn);
				T_EQ_INT((int)btn, 0);
			}
		}
	}

	/* the bits are SDL's d-pad buttons */
	T_EQ_INT(TOUCH_BTN_DPAD_UP, 11);
	T_EQ_INT(TOUCH_BTN_DPAD_DOWN, 12);
	T_EQ_INT(TOUCH_BTN_DPAD_LEFT, 13);
	T_EQ_INT(TOUCH_BTN_DPAD_RIGHT, 14);
}

TEST(touch_each_mode_ignores_the_other_modes_zones)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	int i;

	/* the menu mode: the game's stick and buttons do nothing */
	t_setup(screens[0], 1.0f, 0);
	Touch_SetMode(&T, 1);
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Down(&T, 3, cx(TZ_NEXTWEAP), cy(TZ_NEXTWEAP));
	Touch_Down(&T, 4, cx(TZ_MENU), cy(TZ_MENU));
	Touch_Down(&T, 5, cx(TZ_PREVWEAP), cy(TZ_PREVWEAP));
	Touch_Down(&T, 6, cx(TZ_INVEN), cy(TZ_INVEN));
	Touch_Down(&T, 7, cx(TZ_HELP), cy(TZ_HELP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);

	for (i = 0; i < TOUCH_NUM_AXES; i++)
	{
		T_EQ_INT(axes[i], 0);
	}

	/* the game mode: the d-pad does nothing (OK and Back lie over game buttons, which do their own) */
	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZM_UP), cy(TZM_UP));
	Touch_Down(&T, 2, cx(TZM_DOWN), cy(TZM_DOWN));
	Touch_Down(&T, 3, cx(TZM_LEFT), cy(TZM_LEFT));
	Touch_Down(&T, 4, cx(TZM_RIGHT), cy(TZM_RIGHT));
	t_out(axes, &btn);
	T_EQ_INT((int)(btn & ((1u << TOUCH_BTN_DPAD_UP) | (1u << TOUCH_BTN_DPAD_DOWN) |
			(1u << TOUCH_BTN_DPAD_LEFT) | (1u << TOUCH_BTN_DPAD_RIGHT))), 0);

	/* the console button works in both */
	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZ_CONSOLE), cy(TZ_CONSOLE));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_MISC1));
}

TEST(touch_a_change_of_mode_lets_every_finger_go)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;

	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Down(&T, 2, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 2, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);

	/* the help computer's button is the pad's d-pad up, which a menu reads */
	Touch_Down(&T, 4, cx(TZ_HELP), cy(TZ_HELP));
	Touch_Down(&T, 5, cx(TZ_INVEN), cy(TZ_INVEN));
	Touch_Down(&T, 6, cx(TZ_PREVWEAP), cy(TZ_PREVWEAP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)((1u << TOUCH_BTN_DPAD_UP) | (1u << TOUCH_BTN_BACK) | (1u << TOUCH_BTN_LEFT_SHOULDER)));

	/* the same mode again changes nothing */
	Touch_SetMode(&T, 0);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);

	Touch_SetMode(&T, 1);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], 0);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_EQ_INT((int)btn, 0);

	/* still on the glass, they move over the menu's pad: nothing */
	Touch_Motion(&T, 4, cx(TZM_UP), cy(TZM_UP));
	Touch_Motion(&T, 5, cx(TZM_OK), cy(TZM_OK));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);

	/* and back: a held pad button is let go as well */
	Touch_Down(&T, 3, cx(TZM_OK), cy(TZM_OK));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_SOUTH));
	Touch_SetMode(&T, 0);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);

	/* any non-zero is the menu mode */
	Touch_SetMode(&T, 5);
	T_EQ_INT(T.menu, 1);
}

/*
 * TASK364: the inventory opens, or closes, under the fingers. The two
 * buttons that then press something else are let go, and their fingers
 * press nothing until they lift; both sticks, fire and the other buttons
 * are held on, so opening it does not stop a player who runs and turns.
 */
TEST(touch_the_inventory_lets_go_of_the_two_buttons_it_changes_alone)
{
	const int held = (1 << TOUCH_BTN_SOUTH) | (1 << TOUCH_BTN_WEST);
	int axes[TOUCH_NUM_AXES], open, p;
	uint32_t btn;

	for (p = 0; p < 2; p++)
	{
		const touch_rect_t safe = { 0, 62, p ? 402 : 778, p ? 778 : 402 };

		t_setup(safe, 1.0f, 0);

		for (open = 1; open >= 0; open--)
		{
			const int was = open ? (1 << TOUCH_BTN_LEFT_SHOULDER) | (1 << TOUCH_BTN_NORTH)
				: (1 << TOUCH_BTN_DPAD_LEFT) | (1 << TOUCH_BTN_DPAD_RIGHT);

			Touch_Reset(&T);
			Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
			Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - T.layout.radius);
			Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
			Touch_Down(&T, 3, cx(TZ_JUMP), cy(TZ_JUMP));
			Touch_Down(&T, 4, cx(TZ_USE), cy(TZ_USE));
			Touch_Down(&T, 5, cx(TZ_PREVWEAP), cy(TZ_PREVWEAP));
			Touch_Down(&T, 6, cx(TZ_NEXTWEAP), cy(TZ_NEXTWEAP));
			Touch_Down(&T, 7, cx(TZ_LOOK), cy(TZ_LOOK));
			Touch_Motion(&T, 7, cx(TZ_LOOK) + T.layout.radius, cy(TZ_LOOK));

			/* as it was: nothing changes */
			Touch_SetInven(&T, !open);
			t_out(axes, &btn);
			T_EQ_INT((int)btn, held | was);

			Touch_SetInven(&T, open);
			t_out(axes, &btn);
			T_EQ_INT((int)btn, held);
			T_EQ_INT(axes[TOUCH_AXIS_LEFTY], -TOUCH_AXIS_MAX);
			T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], TOUCH_AXIS_MAX);
			T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);

			/* the look stick goes on: back to its middle, and out again */
			Touch_Motion(&T, 7, cx(TZ_LOOK), cy(TZ_LOOK));
			t_out(axes, &btn);
			T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
			Touch_Motion(&T, 7, cx(TZ_LOOK), cy(TZ_LOOK) + T.layout.radius);
			t_out(axes, &btn);
			T_EQ_INT(axes[TOUCH_AXIS_RIGHTY], TOUCH_AXIS_MAX);

			/* still on the glass, they press nothing */
			Touch_Motion(&T, 5, cx(TZ_PREVWEAP) + 1.0f, cy(TZ_PREVWEAP));
			Touch_Motion(&T, 6, cx(TZ_NEXTWEAP) + 1.0f, cy(TZ_NEXTWEAP));
			t_out(axes, &btn);
			T_EQ_INT((int)btn, held);

			/* lifted and down again: what the button is for now */
			Touch_Up(&T, 5);
			Touch_Down(&T, 5, cx(TZ_PREVWEAP), cy(TZ_PREVWEAP));
			t_out(axes, &btn);
			T_EQ_INT((int)btn, held | 1 << (open ? TOUCH_BTN_DPAD_LEFT : TOUCH_BTN_LEFT_SHOULDER));
		}
	}

	/* a menu over the open inventory: its own pad, and the game as it was left */
	t_setup(screens[0], 1.0f, 0);
	Touch_SetInven(&T, 1);
	Touch_SetMode(&T, 1);
	Touch_Down(&T, 1, cx(TZM_LEFT), cy(TZM_LEFT));
	Touch_SetInven(&T, 1);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_DPAD_LEFT);
	Touch_SetInven(&T, 0);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_DPAD_LEFT);
	Touch_SetInven(&T, 1);
	Touch_SetMode(&T, 0);
	Touch_Down(&T, 2, cx(TZ_PREVWEAP), cy(TZ_PREVWEAP));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 1 << TOUCH_BTN_DPAD_LEFT);
}

TEST(touch_drawables_at_rest_lie_in_the_safe_rectangle_and_do_not_overlap)
{
	int s, k, swap, mode, i, j;

	for (s = 0; s < NSCREENS; s++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				for (mode = 0; mode < 2; mode++)
				{
					touch_draw_t d[TOUCH_MAX_DRAW];
					int n;

					t_setup(screens[s], scales[k], swap);
					Touch_SetMode(&T, mode);
					n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);

					/* the game: ten buttons and two rings; a menu: the pad and the console button */
					T_EQ_INT(n, mode ? 7 : 12);

					for (i = 0; i < n; i++)
					{
						T_CHECK(d[i].r.w > 0 && d[i].r.h > 0);
						T_CHECK(t_inside(d[i].r, screens[s]));
						T_CHECK(!d[i].pressed);

						for (j = i + 1; j < n; j++)
						{
							T_CHECK(!t_overlap(d[i].r, d[j].r));
						}
					}
				}
			}
		}
	}
}

TEST(touch_drawables_are_bounded_by_the_room_given)
{
	touch_draw_t d[TOUCH_MAX_DRAW];

	t_setup(screens[0], 1.0f, 0);
	T_EQ_INT(Touch_Drawables(&T, d, 3), 3);
	T_EQ_INT(Touch_Drawables(&T, d, 0), 0);
	T_EQ_INT(Touch_Drawables(&T, d, -4), 0);
	T_EQ_INT(Touch_Drawables(&T, NULL, 5), 0);

	/* two sticks held, the longest list: all of it, within the largest one */
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Down(&T, 2, cx(TZ_LOOK), cy(TZ_LOOK));
	T_EQ_INT(Touch_Drawables(&T, d, TOUCH_MAX_DRAW), 14);
}

TEST(touch_a_pressed_button_is_marked_and_released_after_the_finger_lifts)
{
	touch_draw_t d[TOUCH_MAX_DRAW];
	int n, i, j, mode;

	for (mode = 0; mode < 2; mode++)
	{
		/* the game's buttons, or the console button and the pad */
		for (i = mode ? TZ_CONSOLE : TZ_FIRE; i < (mode ? TZ_ALL : TZ_COUNT); i++)
		{
			int at;

			t_setup(screens[0], 1.0f, 0);
			Touch_SetMode(&T, mode);
			Touch_Down(&T, 1, cx(i), cy(i));
			n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
			at = t_find(d, n, T.layout.zone[i]);
			T_REQUIRE(at >= 0);

			for (j = 0; j < n; j++)
			{
				T_EQ_INT(d[j].pressed, j == at);
			}

			/* a finger that slid off its button: the button is released */
			Touch_Motion(&T, 1, T.layout.safe.x - 5.0f, T.layout.safe.y - 5.0f);
			n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);

			for (j = 0; j < n; j++)
			{
				T_CHECK(!d[j].pressed);
			}

			Touch_Up(&T, 1);
			n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);

			for (j = 0; j < n; j++)
			{
				T_CHECK(!d[j].pressed);
			}
		}
	}
}

TEST(touch_a_held_stick_draws_its_ring_where_the_finger_went_down_and_a_knob)
{
	touch_draw_t d[TOUCH_MAX_DRAW];
	int s, n, i, rings, knobs, held;

	for (s = 0; s < NSCREENS; s++)
	{
		float ox, oy, r;

		t_setup(screens[s], 1.0f, 0);
		r = T.layout.radius;
		ox = cx(TZ_MOVE) - 10.0f;
		oy = cy(TZ_MOVE) + 5.0f;
		Touch_Down(&T, 1, ox, oy);
		Touch_Motion(&T, 1, ox + r * 0.5f, oy);

		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		rings = knobs = held = 0;

		for (i = 0; i < n; i++)
		{
			T_CHECK(t_inside(d[i].r, screens[s]));

			if (d[i].kind == TD_RING)
			{
				rings++;

				if (d[i].pressed)
				{
					held++;

					/* centred on where the finger went down */
					T_CHECK(fabsf(d[i].r.x + d[i].r.w * 0.5f - ox) < 0.01f);
					T_CHECK(fabsf(d[i].r.y + d[i].r.h * 0.5f - oy) < 0.01f);
				}
			}
			else if (d[i].kind == TD_KNOB)
			{
				knobs++;
				T_CHECK(d[i].pressed);

				/* to the right of the ring's centre */
				T_CHECK(d[i].r.x + d[i].r.w * 0.5f > ox + 1.0f);
			}
		}

		T_EQ_INT(rings, 2);	/* the other stick rests */
		T_EQ_INT(held, 1);
		T_EQ_INT(knobs, 1);

		Touch_Up(&T, 1);
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		T_EQ_INT(n, 12);

		for (i = 0; i < n; i++)
		{
			T_CHECK(!d[i].pressed && d[i].kind != TD_KNOB);
		}
	}
}

TEST(touch_a_ring_held_at_the_edge_stays_inside_the_safe_rectangle)
{
	touch_draw_t d[TOUCH_MAX_DRAW];
	int s, n, i;

	for (s = 0; s < NSCREENS; s++)
	{
		t_setup(screens[s], 2.0f, 0);
		Touch_Down(&T, 1, T.layout.zone[TZ_MOVE].x, T.layout.zone[TZ_MOVE].y);
		Touch_Motion(&T, 1, T.layout.zone[TZ_MOVE].x - 500.0f, T.layout.zone[TZ_MOVE].y - 500.0f);
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		T_CHECK(n > 0);

		for (i = 0; i < n; i++)
		{
			T_CHECK(t_inside(d[i].r, screens[s]));
		}
	}
}

/* TASK330: the controls are shown while touch is the only input. */
TEST(touch_shown_only_while_touch_is_the_only_input)
{
	static const struct
	{
		int pad_used, pad_coming, keyboard, in_menu, shown, shown_off;
	} rows[16] = {
		/* a physical controller is in use, or none is: never, as before */
		{ 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 1, 0, 0 }, { 0, 0, 1, 0, 0, 0 }, { 0, 0, 1, 1, 0, 0 },
		{ 0, 1, 0, 0, 0, 0 }, { 0, 1, 0, 1, 0, 0 }, { 0, 1, 1, 0, 0, 0 }, { 0, 1, 1, 1, 0, 0 },
		/* touch alone: in the game and in a menu, switched off too (what is left is Touch_SetOn's) */
		{ 1, 0, 0, 0, 1, 1 }, { 1, 0, 0, 1, 1, 1 },
		/* a keyboard: in a menu only, and nowhere when they are switched off */
		{ 1, 0, 1, 0, 0, 0 }, { 1, 0, 1, 1, 1, 0 },
		/* a controller about to take over: nowhere */
		{ 1, 1, 0, 0, 0, 0 }, { 1, 1, 0, 1, 0, 0 }, { 1, 1, 1, 0, 0, 0 }, { 1, 1, 1, 1, 0, 0 }
	};
	int i;

	for (i = 0; i < 16; i++)
	{
		T_EQ_INT(Touch_Shown(1, rows[i].pad_used, rows[i].pad_coming, rows[i].keyboard, rows[i].in_menu),
				rows[i].shown);
		T_EQ_INT(Touch_Shown(0, rows[i].pad_used, rows[i].pad_coming, rows[i].keyboard, rows[i].in_menu),
				rows[i].shown_off);
	}
}

/* what sdl3.c does once a frame: the devices connected now, and where the keys go */
static int
t_devices(int keyboards, int controllers, int menu)
{
	touch_draw_t d[TOUCH_MAX_DRAW];

	Touch_SetMode(&T, menu);
	Touch_SetShown(&T, Touch_Shown(1, controllers == 0, 0, keyboards > 0, menu));
	return Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
}

/* a finger goes down on a zone and lifts: whether anything was pressed */
static int
t_presses(int zone)
{
	int axes[TOUCH_NUM_AXES], i, any;
	uint32_t buttons;

	Touch_Down(&T, 77, cx(zone), cy(zone));
	Touch_Motion(&T, 77, cx(zone) + 4.0f, cy(zone));
	Touch_Output(&T, axes, &buttons);
	Touch_Up(&T, 77);

	for (i = 0, any = buttons != 0; i < TOUCH_NUM_AXES; i++)
	{
		any |= axes[i] != 0;
	}

	return any;
}

TEST(touch_shown_follows_each_device_that_is_connected_or_removed)
{
	static const struct
	{
		const char *what;
		int keyboards, controllers, shown;
	} steps[] = {
		{ "start with a keyboard", 1, 0, 0 },
		{ "the keyboard removed", 0, 0, 1 },
		{ "a keyboard connected later", 1, 0, 0 },
		{ "a second keyboard", 2, 0, 0 },
		{ "one of two keyboards removed", 1, 0, 0 },
		{ "the other one removed", 0, 0, 1 },
		{ "a controller connected", 0, 1, 0 },
		{ "a keyboard beside it", 1, 1, 0 },
		{ "the controller removed, the keyboard stays", 1, 0, 0 },
		{ "the controller back", 1, 1, 0 },
		{ "the keyboard removed, the controller stays", 0, 1, 0 },
		{ "both gone in the background", 0, 0, 1 },
		{ "both connected in the background", 1, 1, 0 },
		{ "touch alone again", 0, 0, 1 }
	};
	size_t i;

	t_setup(screens[1], 1.0f, 0);

	for (i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
	{
		/* a menu is touched with or without a keyboard, not beside a controller */
		const int in_menu = steps[i].controllers == 0;
		char got[128], want[128];
		int z, game, menu, pressed = 0, menu_pressed = 0;

		game = t_devices(steps[i].keyboards, steps[i].controllers, 0) > 0;

		for (z = 0; z < TZ_COUNT; z++)
		{
			pressed += t_presses(z);
		}

		menu = t_devices(steps[i].keyboards, steps[i].controllers, 1) > 0;

		for (z = TZ_CONSOLE; z < TZ_ALL; z++)
		{
			menu_pressed += t_presses(z);
		}

		snprintf(got, sizeof(got), "%s: game drawn %d, %d react; menu drawn %d, %d react",
				steps[i].what, game, pressed, menu, menu_pressed);
		snprintf(want, sizeof(want), "%s: game drawn %d, %d react; menu drawn %d, %d react",
				steps[i].what, steps[i].shown, steps[i].shown ? TZ_COUNT : 0,
				in_menu, in_menu ? TZ_ALL - TZ_CONSOLE : 0);
		T_EQ_STR(got, want);
	}
}

/* nothing pressed, no axis off its rest */
static int
t_at_rest(void)
{
	int axes[TOUCH_NUM_AXES], i;
	uint32_t buttons;

	Touch_Output(&T, axes, &buttons);

	for (i = 0; i < TOUCH_NUM_AXES; i++)
	{
		if (axes[i])
		{
			return 0;
		}
	}

	return buttons == 0;
}

TEST(touch_hidden_a_held_control_is_released_and_its_finger_presses_nothing_on_return)
{
	t_setup(screens[1], 1.0f, 0);
	T_CHECK(t_devices(0, 0, 0) > 0);

	/* run, look, fire and jump */
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - 50.0f);
	Touch_Down(&T, 2, cx(TZ_LOOK), cy(TZ_LOOK));
	Touch_Motion(&T, 2, cx(TZ_LOOK) + 50.0f, cy(TZ_LOOK));
	Touch_Down(&T, 3, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Down(&T, 4, cx(TZ_JUMP), cy(TZ_JUMP));
	T_CHECK(!t_at_rest());

	/* shown on every frame: a held control stays held */
	T_CHECK(t_devices(0, 0, 0) > 0);
	T_CHECK(!t_at_rest());

	T_EQ_INT(t_devices(1, 0, 0), 0);
	T_CHECK(t_at_rest());

	/* a finger that goes down while they are hidden */
	Touch_Down(&T, 5, cx(TZ_CROUCH), cy(TZ_CROUCH));
	T_CHECK(t_at_rest());

	/* they are back, all five still on the glass, and move */
	T_CHECK(t_devices(0, 0, 0) > 0);
	T_CHECK(t_at_rest());
	Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - 20.0f);
	Touch_Motion(&T, 3, cx(TZ_FIRE) + 1.0f, cy(TZ_FIRE));
	Touch_Motion(&T, 5, cx(TZ_CROUCH) + 1.0f, cy(TZ_CROUCH));
	T_CHECK(t_at_rest());

	/* lifted and put down again: pressed */
	Touch_Up(&T, 3);
	Touch_Down(&T, 3, cx(TZ_FIRE), cy(TZ_FIRE));
	T_CHECK(!t_at_rest());
}

TEST(touch_hidden_a_menu_control_held_with_a_keyboard_is_released_in_the_game)
{
	t_setup(screens[1], 1.0f, 0);
	T_CHECK(t_devices(1, 0, 1) > 0);
	Touch_Down(&T, 1, cx(TZM_OK), cy(TZM_OK));
	T_CHECK(!t_at_rest());

	T_EQ_INT(t_devices(1, 0, 0), 0);
	T_CHECK(t_at_rest());

	T_CHECK(t_devices(1, 0, 1) > 0);
	Touch_Motion(&T, 1, cx(TZM_OK) + 1.0f, cy(TZM_OK));
	T_CHECK(t_at_rest());
}

/* TASK335: what sdl3.c does once a frame with touch as the only input, in_touch read there and then */
static int
t_switch(int menu)
{
	const int on = Cvar_VariableValue("in_touch") != 0;
	touch_draw_t d[TOUCH_MAX_DRAW];

	Touch_SetMode(&T, menu);
	Touch_SetOn(&T, on);
	Touch_SetShown(&T, Touch_Shown(on, 1, 0, 0, menu));
	return Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
}

/* in_touch as the menu's item writes it (TouchControlsFunc), as the console does, and as a loaded configuration does */
static void
t_set_touch(int how, int on)
{
	char path[MAX_OSPATH];
	FILE *f;

	if (how == 0)
	{
		Cvar_SetValue("in_touch", on);
		return;
	}

	if (how == 1)
	{
		Cbuf_AddText(on ? "in_touch 1\n" : "in_touch 0\n");
		Cbuf_Execute();
		return;
	}

	Com_sprintf(path, sizeof(path), "%s/t_touch.cfg", FS_Gamedir());
	f = fopen(path, "w");
	T_CHECK(f != NULL);

	if (f)
	{
		fprintf(f, "set in_touch \"%d\"\n", on);
		fclose(f);
	}

	Cbuf_AddText("exec t_touch.cfg\n");
	Cbuf_Execute();
	remove(path);
}

TEST(touch_switch_applies_at_once_from_the_menu_the_console_and_a_configuration)
{
	int how, z;

	Cvar_Get("in_touch", "1", CVAR_ARCHIVE);

	for (how = 0; how < 3; how++)
	{
		int pressed = 0;

		Cvar_SetValue("in_touch", 1);
		t_setup(screens[1], 1.0f, 0);
		T_EQ_INT(t_switch(0), 12);

		/* run, look, fire and jump are held; the next frame after the switch they are not */
		Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
		Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - 50.0f);
		Touch_Down(&T, 2, cx(TZ_LOOK), cy(TZ_LOOK));
		Touch_Motion(&T, 2, cx(TZ_LOOK) + 50.0f, cy(TZ_LOOK));
		Touch_Down(&T, 3, cx(TZ_FIRE), cy(TZ_FIRE));
		Touch_Down(&T, 4, cx(TZ_JUMP), cy(TZ_JUMP));
		T_CHECK(!t_at_rest());
		t_set_touch(how, 0);
		T_EQ_INT(t_switch(0), 1);
		T_CHECK(t_at_rest());

		/* off: the Menu button alone reacts */
		for (z = 0; z < TZ_COUNT; z++)
		{
			T_EQ_INT(t_presses(z), z == TZ_MENU);
		}

		/* on again with no restart: the fingers still down press nothing, new ones do */
		t_set_touch(how, 1);
		T_CHECK(t_switch(0) > 1);
		Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE) - 20.0f);
		T_CHECK(t_at_rest());

		for (z = 0; z < TZ_COUNT; z++)
		{
			pressed += t_presses(z);
		}

		T_EQ_INT(pressed, TZ_COUNT);
	}
}

TEST(touch_switched_off_the_menu_can_be_opened_and_worked_by_touch)
{
	int axes[TOUCH_NUM_AXES], z;
	uint32_t buttons;

	Cvar_Get("in_touch", "1", CVAR_ARCHIVE);
	Cvar_SetValue("in_touch", 1);
	t_setup(screens[0], 1.0f, 0);
	T_EQ_INT(t_switch(1), 7);

	/* the item is changed by a finger on the pad: it lets go, and what it holds is not pressed again */
	Touch_Down(&T, 1, cx(TZM_RIGHT), cy(TZM_RIGHT));
	T_CHECK(!t_at_rest());
	t_set_touch(0, 0);
	T_EQ_INT(t_switch(1), 7);
	T_CHECK(t_at_rest());
	Touch_Up(&T, 1);

	for (z = TZ_CONSOLE; z < TZ_ALL; z++)
	{
		T_CHECK(t_presses(z));
	}

	/* the menu is left: the game has its Menu button, the start button of the pad, which is Esc */
	T_EQ_INT(t_switch(0), 1);
	Touch_Down(&T, 1, cx(TZ_MENU), cy(TZ_MENU));
	Touch_Output(&T, axes, &buttons);
	T_EQ_INT(buttons, 1 << TOUCH_BTN_START);

	/* a frame with no change of the switch lets nothing go */
	T_EQ_INT(t_switch(0), 1);
	T_CHECK(!t_at_rest());
}

static touch_tap_t tap;

/* Command down or up, unbound, from a keyboard, on iOS */
static int
t_command(int down, uint64_t ms)
{
	return Touch_CommandTap(&tap, 1, 1, 1, down, 0, ms);
}

/* any other key */
static int
t_other(int down, uint64_t ms)
{
	return Touch_CommandTap(&tap, 1, 0, 1, down, 0, ms);
}

TEST(touch_keyboard_a_command_tap_alone_is_escape)
{
	memset(&tap, 0, sizeof(tap));
	T_EQ_INT(t_command(1, 1000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 1000 + TOUCH_TAP_MS), TOUCH_TAP_ESCAPE);

	/* each tap is one, and a release without its press is none */
	T_EQ_INT(t_command(0, 1510), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(1, 2000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 2000), TOUCH_TAP_ESCAPE);

	/* a key held before it (Shift for the console, W) and its release are no chord */
	T_EQ_INT(t_other(1, 3000), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(1, 3010), TOUCH_TAP_TAKE);
	T_EQ_INT(t_other(0, 3020), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(0, 3030), TOUCH_TAP_ESCAPE);
}

TEST(touch_keyboard_a_command_chord_or_a_long_press_is_not_escape)
{
	memset(&tap, 0, sizeof(tap));
	T_EQ_INT(t_command(1, 1000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 1001 + TOUCH_TAP_MS), TOUCH_TAP_TAKE);

	T_EQ_INT(t_command(1, 2000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_other(1, 2010), TOUCH_TAP_PASS);
	T_EQ_INT(t_other(0, 2020), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(0, 2030), TOUCH_TAP_TAKE);

	/* the second Command key while the first is down, or a repeat */
	T_EQ_INT(t_command(1, 3000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(1, 3010), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 3020), TOUCH_TAP_TAKE);

	/* an event time before the press */
	T_EQ_INT(t_command(1, 4000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 3999), TOUCH_TAP_TAKE);
}

TEST(touch_keyboard_a_command_press_that_ends_with_the_focus_is_not_escape)
{
	/* Cmd+H and Cmd+Tab: SDL_ResetKeyboard's release names no keyboard */
	memset(&tap, 0, sizeof(tap));
	T_EQ_INT(t_command(1, 1000), TOUCH_TAP_TAKE);
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 0, 0, 0, 1010), TOUCH_TAP_TAKE);

	/* the real release that comes later is none either */
	T_EQ_INT(t_command(0, 1020), TOUCH_TAP_PASS);

	/* a press without the focus, or from no keyboard, is left alone */
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 0, 1, 0, 2000), TOUCH_TAP_PASS);
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 0, 0, 0, 2010), TOUCH_TAP_PASS);
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 0, 1, 0, 3000), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(0, 3010), TOUCH_TAP_PASS);

	/* the next tap is whole again */
	T_EQ_INT(t_command(1, 4000), TOUCH_TAP_TAKE);
	T_EQ_INT(t_command(0, 4010), TOUCH_TAP_ESCAPE);
}

TEST(touch_keyboard_a_bound_command_key_is_never_taken_and_other_systems_have_no_tap)
{
	memset(&tap, 0, sizeof(tap));
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 1, 1, 1, 1000), TOUCH_TAP_PASS);
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 1, 0, 1, 1010), TOUCH_TAP_PASS);

	/* unbound while it is down: the release goes where the press went */
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 1, 1, 1, 2000), TOUCH_TAP_PASS);
	T_EQ_INT(t_command(0, 2010), TOUCH_TAP_PASS);

	/* bound while it is down: no Esc, and the release is taken as the press was */
	T_EQ_INT(t_command(1, 3000), TOUCH_TAP_TAKE);
	T_EQ_INT(Touch_CommandTap(&tap, 1, 1, 1, 0, 1, 3010), TOUCH_TAP_TAKE);

	/* macOS and the rest */
	memset(&tap, 0, sizeof(tap));
	T_EQ_INT(Touch_CommandTap(&tap, 0, 1, 1, 1, 0, 4000), TOUCH_TAP_PASS);
	T_EQ_INT(Touch_CommandTap(&tap, 0, 1, 1, 0, 0, 4010), TOUCH_TAP_PASS);
	T_EQ_INT(Touch_CommandTap(&tap, Touch_Supported(), 1, 1, 1, 0, 5000), TOUCH_TAP_PASS);
}

TEST(touch_without_a_layout_nothing_is_drawn)
{
	touch_draw_t d[TOUCH_MAX_DRAW];
	touch_rect_t none = { 0, 0, 0, 0 };

	t_setup(none, 1.0f, 0);
	T_EQ_INT(Touch_Drawables(&T, d, TOUCH_MAX_DRAW), 0);
	Touch_SetMode(&T, 1);
	T_EQ_INT(Touch_Drawables(&T, d, TOUCH_MAX_DRAW), 0);
}

TEST(touch_every_label_fits_its_rectangle_at_the_smallest_scale)
{
	int s, mode, n, i;

	for (s = 0; s < NSCREENS; s++)
	{
		/* the game, a menu, the game with the inventory open */
		for (mode = 0; mode < 3; mode++)
		{
			touch_draw_t d[TOUCH_MAX_DRAW];

			t_setup(screens[s], 0.5f, 0);
			Touch_SetMode(&T, mode == 1);
			Touch_SetInven(&T, mode == 2);
			n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);

			for (i = 0; i < n; i++)
			{
				if (d[i].kind == TD_BUTTON)
				{
					const float w_px = d[i].r.w * ppps[s];
					int sc;

					T_REQUIRE(d[i].label != NULL && d[i].label[0]);
					sc = Touch_LabelScale(d[i].label, w_px, 4);
					T_CHECK(sc >= 1);
					T_CHECK((float)strlen(d[i].label) * 8.0f * (float)sc <= w_px);
				}
				else
				{
					T_CHECK(d[i].label == NULL);
				}
			}
		}
	}
}

TEST(touch_label_scale_is_the_largest_whole_scale_that_fits)
{
	T_EQ_INT(Touch_LabelScale("OK", 16.0f, 4), 1);
	T_EQ_INT(Touch_LabelScale("OK", 15.9f, 4), 0);
	T_EQ_INT(Touch_LabelScale("OK", 32.0f, 4), 2);
	T_EQ_INT(Touch_LabelScale("OK", 63.9f, 4), 3);
	T_EQ_INT(Touch_LabelScale("OK", 1000.0f, 4), 4);
	T_EQ_INT(Touch_LabelScale("OK", 1000.0f, 1), 1);
	T_EQ_INT(Touch_LabelScale("OK", 1000.0f, 0), 0);
	T_EQ_INT(Touch_LabelScale("Back", 32.0f, 4), 1);
	T_EQ_INT(Touch_LabelScale("Back", 31.0f, 4), 0);
	T_EQ_INT(Touch_LabelScale("", 100.0f, 4), 0);
	T_EQ_INT(Touch_LabelScale(NULL, 100.0f, 4), 0);
	T_EQ_INT(Touch_LabelScale("OK", -5.0f, 4), 0);
	T_EQ_INT(Touch_LabelScale("OK", 0.0f / 0.0f, 4), 0);
}

TEST(touch_a_finger_on_the_split_between_the_sticks_is_the_look_stick)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	float split;

	t_setup(screens[0], 1.0f, 0);
	split = T.layout.zone[TZ_LOOK].x;
	T_EQ_FLT(split, T.layout.zone[TZ_MOVE].x + T.layout.zone[TZ_MOVE].w);

	Touch_Down(&T, 1, split, cy(TZ_LOOK));
	Touch_Motion(&T, 1, split + T.layout.radius, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);

	/* one step to the left is the move stick */
	Touch_Up(&T, 1);
	Touch_Down(&T, 2, split - 0.01f, cy(TZ_LOOK));
	Touch_Motion(&T, 2, split - 0.01f + T.layout.radius, cy(TZ_LOOK));
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 32767);
	T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);
}

TEST(touch_a_rectangle_takes_its_top_left_edge_and_not_its_far_edge)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	touch_rect_t c;

	t_setup(screens[0], 1.0f, 0);
	c = T.layout.zone[TZ_CROUCH];

	/* the top left corner is in */
	Touch_Down(&T, 1, c.x, c.y);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_EAST));
	Touch_Up(&T, 1);

	/* the far edges are out: right of the column, and below the row */
	Touch_Down(&T, 1, c.x + c.w, c.y + c.h * 0.5f);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);
	Touch_Up(&T, 1);

	Touch_Down(&T, 1, c.x + c.w * 0.5f, c.y + c.h);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);
	Touch_Up(&T, 1);

	/* just inside the far corner is in */
	Touch_Down(&T, 1, c.x + c.w - 0.01f, c.y + c.h - 0.01f);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_EAST));
	Touch_Up(&T, 1);

	/* just outside the near edges is out */
	Touch_Down(&T, 1, c.x - 0.01f, c.y + c.h * 0.5f);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);
	Touch_Up(&T, 1);

	Touch_Down(&T, 1, c.x + c.w * 0.5f, c.y - 0.01f);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, 0);
}

TEST(touch_a_position_that_is_not_a_number_is_ignored)
{
	const float nan = 0.0f / 0.0f;
	const float inf = 1.0f / 0.0f;
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	int i;

	t_setup(screens[0], 1.0f, 0);

	/* down at a bad position starts nothing, even if the other coordinate is in a zone */
	Touch_Down(&T, 1, nan, cy(TZ_MOVE));
	Touch_Down(&T, 2, cx(TZ_MOVE), nan);
	Touch_Down(&T, 3, inf, cy(TZ_MOVE));
	Touch_Down(&T, 4, cx(TZ_MOVE), -inf);

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		T_EQ_INT(T.finger[i].active, 0);
	}

	/* a bad motion leaves the finger where it was */
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius * 0.5f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= 16383 && axes[TOUCH_AXIS_LEFTX] <= 16384);

	Touch_Motion(&T, 1, nan, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= 16383 && axes[TOUCH_AXIS_LEFTX] <= 16384);

	Touch_Motion(&T, 1, cx(TZ_MOVE), inf);
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= 16383 && axes[TOUCH_AXIS_LEFTX] <= 16384);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);

	Touch_Motion(&T, 1, -inf, nan);
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] >= 16383 && axes[TOUCH_AXIS_LEFTY] == 0);

	/* a button finger is not let off by a bad motion */
	Touch_Down(&T, 5, cx(TZ_FIRE), cy(TZ_FIRE));
	Touch_Motion(&T, 5, nan, nan);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);
}

TEST(touch_default_bindings_are_made_only_without_a_config_and_over_no_binding)
{
	T_EQ_INT(Touch_WantBind(0, 0), 1);
	T_EQ_INT(Touch_WantBind(1, 0), 0);
	T_EQ_INT(Touch_WantBind(0, 1), 0);
	T_EQ_INT(Touch_WantBind(1, 1), 0);
	T_EQ_INT(Touch_WantBind(0, 7), 0);
	T_EQ_INT(Touch_WantBind(5, 0), 0);
}

TEST(touch_the_keyboard_is_wanted_in_the_console_a_message_or_a_menu_text_field)
{
	T_EQ_INT(Touch_WantText(0, 0, 0), 0);
	T_EQ_INT(Touch_WantText(1, 0, 0), 1);
	T_EQ_INT(Touch_WantText(0, 1, 1), 1);
	T_EQ_INT(Touch_WantText(0, 1, 0), 0);
	/* a field under a menu that is not up is not typed into */
	T_EQ_INT(Touch_WantText(0, 0, 1), 0);
	T_EQ_INT(Touch_WantText(1, 1, 1), 1);
	T_EQ_INT(Touch_WantText(1, 1, 0), 1);
}

TEST(touch_text_input_follows_the_want_and_is_asked_again_when_the_system_hid_it)
{
	int asks = 0;

	/* nothing asked yet */
	T_EQ_INT(Touch_TextInput(0, -1, 0, &asks), 0);
	T_EQ_INT(Touch_TextInput(1, -1, 0, &asks), 1);
	T_EQ_INT(Touch_TextInput(1, -1, 1, &asks), 1);

	/* a change */
	T_EQ_INT(Touch_TextInput(1, 0, 0, &asks), 1);
	T_EQ_INT(Touch_TextInput(0, 1, 1, &asks), 0);

	/* no change, and the system agrees */
	T_EQ_INT(Touch_TextInput(1, 1, 1, &asks), -1);
	T_EQ_INT(Touch_TextInput(0, 0, 0, &asks), -1);

	/* wanted, asked, but the system stopped it (the iPad hide key): again */
	asks = 0;
	T_EQ_INT(Touch_TextInput(1, 1, 0, &asks), 1);
	T_EQ_INT(asks, 1);

	/* not wanted: a system that keeps it on is left alone, it is not ours to stop every frame */
	T_EQ_INT(Touch_TextInput(0, 0, 1, &asks), -1);
}

TEST(touch_text_input_is_asked_again_only_a_few_times_in_a_row)
{
	int asks = 0, i;

	/* a start that keeps failing, or a keyboard that is never shown */
	for (i = 0; i < TOUCH_TEXT_ASKS; i++)
	{
		T_EQ_INT(Touch_TextInput(1, 1, 0, &asks), 1);
	}

	T_EQ_INT(asks, TOUCH_TEXT_ASKS);

	for (i = 0; i < 10; i++)
	{
		T_EQ_INT(Touch_TextInput(1, 1, 0, &asks), -1);
	}

	T_EQ_INT(asks, TOUCH_TEXT_ASKS);

	/* the system agrees once: the next hide is asked again, from the start */
	T_EQ_INT(Touch_TextInput(1, 1, 1, &asks), -1);
	T_EQ_INT(asks, 0);
	T_EQ_INT(Touch_TextInput(1, 1, 0, &asks), 1);

	/* a change of want starts a new count */
	asks = TOUCH_TEXT_ASKS;
	T_EQ_INT(Touch_TextInput(0, 1, 0, &asks), 0);
	T_EQ_INT(asks, 0);
	asks = TOUCH_TEXT_ASKS;
	T_EQ_INT(Touch_TextInput(1, 0, 0, &asks), 1);
	T_EQ_INT(asks, 0);

	/* not wanted: the count is not kept */
	asks = 2;
	T_EQ_INT(Touch_TextInput(0, 0, 0, &asks), -1);
	T_EQ_INT(asks, 0);
}

TEST(touch_is_not_supported_off_ios)
{
	/* the unit suite is built for the host, never for iOS */
	T_EQ_INT(Touch_Supported(), 0);
}

TEST(touch_a_ring_at_rest_is_centred_in_its_zone_and_held_to_the_zone)
{
	touch_draw_t d[TOUCH_MAX_DRAW];
	int n, i, s, zone;

	for (s = 0; s < NSCREENS; s++)
	{
		t_setup(screens[s], 0.5f, 0);
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);

		for (zone = TZ_MOVE; zone <= TZ_LOOK; zone++)
		{
			const touch_rect_t z = T.layout.zone[zone];
			int found = 0;

			for (i = 0; i < n; i++)
			{
				if (d[i].kind == TD_RING && d[i].r.x >= z.x - 0.01f && d[i].r.x + d[i].r.w <= z.x + z.w + 0.01f)
				{
					found++;
					T_CHECK(fabsf(d[i].r.x + d[i].r.w * 0.5f - (z.x + z.w * 0.5f)) < 0.01f);
					T_CHECK(fabsf(d[i].r.y + d[i].r.h * 0.5f - (z.y + z.h * 0.5f)) < 0.01f);
				}
			}

			T_EQ_INT(found, 1);
		}

		/* a zone narrower or lower than two radii holds its ring */
		T.layout.zone[TZ_MOVE].w = 12.0f;
		T.layout.zone[TZ_LOOK].h = 9.0f;
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		T_REQUIRE(n >= 2 && d[0].kind == TD_RING && d[1].kind == TD_RING);
		T_CHECK(d[0].r.w <= 12.01f && d[0].r.h <= 12.01f);
		T_CHECK(d[1].r.w <= 9.01f && d[1].r.h <= 9.01f);
	}
}

/*
 * The overlay over the hit zones (FIX210). A window as its device logs it
 * (the Screen: line and ref_metal's "safe area:" line): its size in points,
 * the density, the safe rectangle's insets in points and the same insets
 * in pixels as ref_metal places the frame by. viddef is the window less
 * those pixels, and the frame lies at the left and top inset in the
 * window, so a point x is at x * density in the window and at
 * x * density - left in viddef.
 */
typedef struct
{
	const char *name;
	float w, h, density;
	float il, it, ir, ib;	/* insets, points: left, top, right, bottom */
	int pl, pt, pr, pb;	/* insets, pixels: left, top, right, bottom */
} touch_window_t;

static const touch_window_t inset_windows[] = {
	/* a real device, 2026-11-30 (FIX210's comment) */
	{ "iPhone 15 Pro Max landscape", 932, 430, 3, 59, 0, 59, 20, 177, 0, 177, 60 },
	/* the simulator, the TASK172 runbook */
	{ "iPhone 17 landscape", 874, 402, 3, 62, 0, 62, 20, 186, 0, 186, 60 },
	/* FIX210's trace: the safe width 1146 pixels, the left inset 0 */
	{ "iPhone Duo portrait", 466, 678, 3, 0, 0, 84, 34, 0, 0, 252, 102 },
	/* the TASK172 runbook: the sensor housing on the left only */
	{ "iPhone Duo landscape", 678, 466, 3, 84, 0, 0, 34, 252, 0, 0, 102 }
};
#define NINSET ((int)(sizeof(inset_windows) / sizeof(inset_windows[0])))

static int
t_near_px(int line, const char *name, int zone, const char *what, float got, float want)
{
	if (!(fabsf(got - want) < 0.01f))
	{
		t_fail(__FILE__, line, "%s, zone %d, %s: drawn at %.2f viddef pixels, hit at %.2f", name, zone, what, got, want);
		return 0;
	}

	return 1;
}

/*
 * Every zone's corners (the game's and the menu's) through Touch_ToViddef,
 * against where a finger hits them in viddef; the first that is off is
 * reported.
 */
static void
t_check_overlay(int line, const char *name, touch_rect_t safe, float density, int pw, int ph,
		int vw, int vh, float ox, float oy, float sx, float sy)
{
	int z;

	t_setup(safe, 1.0f, 0);

	for (z = 0; z < TZ_ALL; z++)
	{
		const touch_rect_t r = T.layout.zone[z];
		const touch_rect_t d = Touch_ToViddef(r, safe, density, pw, ph, vw, vh);

		if (!t_near_px(line, name, z, "left", d.x, r.x * sx - ox)
			|| !t_near_px(line, name, z, "top", d.y, r.y * sy - oy)
			|| !t_near_px(line, name, z, "right", d.x + d.w, (r.x + r.w) * sx - ox)
			|| !t_near_px(line, name, z, "bottom", d.y + d.h, (r.y + r.h) * sy - oy))
		{
			return;
		}
	}
}

TEST(touch_overlay_is_drawn_over_the_hit_zones_with_a_safe_area_inset)
{
	int i;

	for (i = 0; i < NINSET; i++)
	{
		const touch_window_t *W = &inset_windows[i];
		const int pw = (int)(W->w * W->density), ph = (int)(W->h * W->density);
		const int vw = pw - W->pl - W->pr, vh = ph - W->pt - W->pb;
		touch_rect_t safe;

		safe.x = W->il;
		safe.y = W->it;
		safe.w = W->w - W->il - W->ir;
		safe.h = W->h - W->it - W->ib;

		/* the logged pixels are the points at the density: the case is what ref_metal makes */
		T_EQ_INT(W->pl, (int)(W->il * W->density));
		T_EQ_INT(W->pt, (int)(W->it * W->density));
		T_EQ_INT(W->pr, (int)(W->ir * W->density));
		T_EQ_INT(W->pb, (int)(W->ib * W->density));

		t_check_overlay(__LINE__, W->name, safe, W->density, pw, ph, vw, vh,
				(float)W->pl, (float)W->pt, W->density, W->density);
	}
}

TEST(touch_overlay_without_an_inset_is_drawn_as_before)
{
	/* an iPad landscape with no inset, and a desktop window at density 1 */
	static const struct
	{
		const char *name;
		float w, h, density;
	} plain[] = {
		{ "iPad landscape, no inset", 1194, 834, 2 },
		{ "window at density 1", 1024, 768, 1 }
	};
	int i;

	for (i = 0; i < (int)(sizeof(plain) / sizeof(plain[0])); i++)
	{
		const int pw = (int)(plain[i].w * plain[i].density), ph = (int)(plain[i].h * plain[i].density);
		const float before = (float)pw / plain[i].w;	/* viddef.width / w, the ratio drawn with until FIX210 */
		touch_rect_t safe;

		safe.x = safe.y = 0;
		safe.w = plain[i].w;
		safe.h = plain[i].h;

		/* viddef is the window: the same rectangles as before */
		t_check_overlay(__LINE__, plain[i].name, safe, plain[i].density, pw, ph, pw, ph,
				0, 0, before, before);
	}
}

TEST(touch_overlay_follows_the_renderers_placement_when_viddef_is_not_the_safe_rectangle)
{
	/* the iPhone 17's safe rectangle, but viddef is not it: ref_metal still puts the frame 1:1 on the rectangle's bottom-left corner (FIX293, as rm_present_region_in) */
	const touch_window_t *W = &inset_windows[1];
	const int pw = (int)(W->w * W->density), ph = (int)(W->h * W->density);
	touch_rect_t safe, d;

	safe.x = W->il;
	safe.y = W->it;
	safe.w = W->w - W->il - W->ir;
	safe.h = W->h - W->it - W->ib;

	/* viddef the whole window: cropped to the rectangle, the bottom rows kept, so y is raised by the bottom inset */
	t_check_overlay(__LINE__, "iPhone 17, viddef the window", safe, W->density, pw, ph, pw, ph,
			(float)W->pl, (float)-W->pb, W->density, W->density);

	/* a viddef half the window: not scaled to it; its bottom row on the rectangle's bottom row */
	t_check_overlay(__LINE__, "iPhone 17, viddef half the window", safe, W->density, pw, ph, pw / 2, ph / 2,
			(float)W->pl, (float)(ph - W->pb - ph / 2), W->density, W->density);

	/* no density, no size: nothing to draw */
	d = Touch_ToViddef(safe, safe, 0.0f, pw, ph, pw, ph);
	T_CHECK(d.w == 0 && d.h == 0);
	d = Touch_ToViddef(safe, safe, NAN, pw, ph, pw, ph);
	T_CHECK(d.w == 0 && d.h == 0);
	d = Touch_ToViddef(safe, safe, W->density, 0, ph, pw, ph);
	T_CHECK(d.w == 0 && d.h == 0);
	d = Touch_ToViddef(safe, safe, W->density, pw, ph, 0, ph);
	T_CHECK(d.w == 0 && d.h == 0);
}

/*
 * Every form factor (TASK277). A landscape window as the simulator of its
 * device type logs it (the "Screen:" line, iOS 27.2, 2026-11-30, the
 * runbook TASK277), in points. The safe rectangle is the window less the
 * insets, as SDL reports it. Where a device type has no measurement here,
 * the runbook names it and it is left out.
 */
typedef struct
{
	const char *name;
	float w, h, density;
	float il, it, ir, ib;	/* insets, points */
} form_t;

static const form_t forms[] = {
	{ "iPhone SE (3rd generation)", 667, 375, 2, 0, 0, 0, 0 },
	{ "iPhone 17", 874, 402, 3, 62, 0, 62, 20 },
	{ "iPhone 18 Pro Max", 956, 440, 3, 62, 0, 62, 20 },
	/* the outer display, from the TASK172 runbook: the simulator cannot screenshot this device type */
	{ "iPhone Duo outer display", 678, 466, 3, 84, 0, 0, 34 },
	/* the inner display, 2026-12-19, the TASK349 runbook */
	{ "iPhone Duo inner display", 951, 669, 3, 0, 0, 0, 34 },
	/* both with the corner-aware insets of iOS 27.3, the FIX421 runbook */
	{ "iPhone Duo outer display, clear of the corners", 678, 466, 3, 84, 18, 18, 34 },
	{ "iPhone Duo inner display, clear of the corners", 951, 669, 3, 16, 16, 16, 34 },
	{ "iPad mini (A20 Pro)", 1158, 756, 2, 0, 0, 0, 20 },
	{ "iPad Pro 11-inch (M5)", 1210, 834, 2, 0, 0, 0, 20 },
	{ "iPad Pro 13-inch (M5)", 1376, 1032, 2, 0, 0, 0, 20 },
	/* made up: the iPad mini less a third of 375 points and a divider of 10 (Split View), and a square */
	{ "iPad mini, two thirds", 773, 756, 2, 0, 0, 0, 20 },
	{ "600x600", 600, 600, 2, 0, 0, 0, 0 }
};
#define NFORMS ((int)(sizeof(forms) / sizeof(forms[0])))

/*
 * Portrait (TASK240): device windows (the TASK240 runbook says where each
 * comes from), and rows made up where the layout's limits bite. Where the
 * insets are not measured the row has none and says so.
 */
static const form_t portrait_forms[] = {
	{ "iPhone 17 portrait", 402, 874, 3, 0, 62, 0, 34 },
	{ "iPhone Duo outer display portrait", 466, 678, 3, 0, 0, 84, 34 },
	{ "iPad (A16) portrait", 820, 1180, 2, 0, 0, 0, 20 },
	{ "iPad (A16) portrait, status bar", 820, 1180, 2, 0, 32, 0, 20 },
	/* the safe size the TASK172 runbook gives, 2007x2652 pixels: no log of the insets */
	{ "iPhone Duo inner display portrait, size only", 669, 884, 3, 0, 0, 0, 0 },
	/* the landscape window turned: not measured */
	{ "iPhone SE (3rd generation) portrait, turned", 375, 667, 2, 0, 0, 0, 0 },
	/* the largest iPhone, its landscape window turned: not measured, the insets of the iPhone 17 */
	{ "iPhone 18 Pro Max portrait, turned", 440, 956, 3, 0, 62, 0, 34 },
	/* Split View on the largest and the smallest iPad: made up from the whole screen, with a divider of 10 */
	{ "iPad Pro 13-inch, half", 683, 1032, 2, 0, 0, 0, 20 },
	{ "iPad Pro 13-inch, two thirds", 991, 1032, 2, 0, 0, 0, 20 },
	{ "iPad mini, a third", 375, 756, 2, 0, 0, 0, 20 },
	/* made up: nearly square, the narrowest with 44 points at every scale, and narrower than it */
	{ "600x620", 600, 620, 2, 0, 0, 0, 0 },
	{ "600x601", 600, 601, 2, 0, 0, 0, 0 },
	{ "341x342", 341, 342, 2, 0, 0, 0, 0 },
	{ "180x600", 180, 600, 2, 0, 0, 0, 0 },
	{ "100x400", 100, 400, 2, 0, 0, 0, 0 }
};
#define NPORTRAIT ((int)(sizeof(portrait_forms) / sizeof(portrait_forms[0])))

/* Row f of the two tables, landscape first. */
static const form_t *
f_form(int f)
{
	return f < NFORMS ? &forms[f] : &portrait_forms[f - NFORMS];
}

static touch_rect_t
f_safe(const form_t *F)
{
	touch_rect_t s;

	s.x = F->il;
	s.y = F->it;
	s.w = F->w - F->il - F->ir;
	s.h = F->h - F->it - F->ib;
	return s;
}

/* The two modes' button zones. */
static const int game_zones[] = {
	TZ_FIRE, TZ_JUMP, TZ_CROUCH, TZ_NEXTWEAP, TZ_PREVWEAP, TZ_USE, TZ_INVEN, TZ_HELP, TZ_MENU, TZ_CONSOLE
};
static const int pad_zones[] = { TZM_UP, TZM_DOWN, TZM_LEFT, TZM_RIGHT, TZM_OK, TZM_BACK, TZ_CONSOLE };
#define NGAMEZ ((int)(sizeof(game_zones) / sizeof(game_zones[0])))
#define NPADZ ((int)(sizeof(pad_zones) / sizeof(pad_zones[0])))

/* The smallest target Apple's interface guidelines give, in points. */
#define MIN_TARGET 44.0f

TEST(touch_every_form_factor_zones_lie_in_the_safe_rectangle_and_do_not_overlap)
{
	int f, k, swap, mode, i, j;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				touch_layout_t l;
				const touch_rect_t safe = f_safe(f_form(f));

				Touch_MakeLayout(&l, safe, scales[k], swap);

				if (!t_same_open(&l, safe, scales[k], swap))
				{
					t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d: the open inventory moves a zone",
						f_form(f)->name, scales[k], swap);
				}

				for (mode = 0; mode < 2; mode++)
				{
					const int *set = mode ? pad_zones : game_zones;
					const int nset = mode ? NPADZ : NGAMEZ;

					for (i = 0; i < nset; i++)
					{
						const touch_rect_t a = l.zone[set[i]];

						if (!(a.w > 0 && a.h > 0 && t_inside(a, safe)))
						{
							t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d, mode %d: zone %d is not in the safe rectangle",
								f_form(f)->name, scales[k], swap, mode, set[i]);
						}

						for (j = i + 1; j < nset; j++)
						{
							if (t_overlap(a, l.zone[set[j]]))
							{
								t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d, mode %d: zones %d and %d overlap",
									f_form(f)->name, scales[k], swap, mode, set[i], set[j]);
							}
						}
					}
				}

				/* the sticks, in the game: in the rectangle, clear of every button */
				for (i = TZ_MOVE; i <= TZ_LOOK; i++)
				{
					if (!(l.zone[i].w > 0 && t_inside(l.zone[i], safe)))
					{
						t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d: stick zone %d is not in the safe rectangle",
							f_form(f)->name, scales[k], swap, i);
					}

					for (j = 0; j < NGAMEZ; j++)
					{
						if (t_overlap(l.zone[i], l.zone[game_zones[j]]))
						{
							t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d: stick zone %d overlaps zone %d",
								f_form(f)->name, scales[k], swap, i, game_zones[j]);
						}
					}
				}
			}
		}
	}
}

TEST(touch_every_form_factor_button_is_at_least_44_points_at_the_default_size)
{
	int f, mode, i;

	for (f = 0; f < NFORMS; f++)
	{
		for (mode = 0; mode < 2; mode++)
		{
			const int *set = mode ? pad_zones : game_zones;
			const int nset = mode ? NPADZ : NGAMEZ;

			t_setup(f_safe(&forms[f]), 1.0f, 0);

			for (i = 0; i < nset; i++)
			{
				const touch_rect_t a = T.layout.zone[set[i]];

				if (!(a.w >= MIN_TARGET && a.h >= MIN_TARGET))
				{
					t_fail(__FILE__, __LINE__, "%s, %s: zone %d is %.2f x %.2f points, below %.0f",
						forms[f].name, mode ? "menu" : "game", set[i], a.w, a.h, MIN_TARGET);
				}
			}
		}
	}
}

/*
 * The hit test the engine calls (Touch_Down) at a point in window points:
 * the zone a finger gets, or -1.
 */
static int
f_hit(float x, float y)
{
	int i;

	Touch_Reset(&T);
	Touch_Down(&T, 1, x, y);

	for (i = 0; i < TOUCH_MAX_FINGERS; i++)
	{
		if (T.finger[i].active)
		{
			return T.finger[i].zone;
		}
	}

	return -1;
}

TEST(touch_every_form_factor_each_drawn_button_is_hit_at_its_centre_and_corners)
{
	int f, k, swap, mode, i;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		const form_t *F = f_form(f);
		const int pw = (int)lroundf(F->w * F->density), ph = (int)lroundf(F->h * F->density);
		const int pl = (int)lroundf(F->il * F->density), pt = (int)lroundf(F->it * F->density);
		const int vw = pw - pl - (int)lroundf(F->ir * F->density);
		const int vh = ph - pt - (int)lroundf(F->ib * F->density);
		const touch_rect_t safe = f_safe(F);

		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				/* the game with the inventory open, the game, a menu */
				for (mode = -1; mode < 2; mode++)
				{
					touch_draw_t d[TOUCH_MAX_DRAW];
					int n, rings = 0;

					t_setup(safe, scales[k], swap);
					Touch_SetInven(&T, mode < 0);
					Touch_SetMode(&T, mode > 0);
					n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
					T_EQ_INT(n, mode > 0 ? NPADZ : NGAMEZ + 2);

					for (i = 0; i < n; i++)
					{
						touch_rect_t v;
						float x0, y0, x1, y1;
						float px[5], py[5];
						int z, own = -1, c;
						const float e = 0.05f;

						if (d[i].kind != TD_BUTTON && d[i].kind != TD_RING)
						{
							continue;
						}

						/* the zone this control stands for: the one with its rectangle; a ring, the stick it is drawn for
						 * (Touch_Drawables emits the move ring, then the look ring), which must hold the ring */
						if (d[i].kind == TD_RING)
						{
							const int sz = rings++ == 0 ? TZ_MOVE : TZ_LOOK;

							if (mode <= 0 && t_inside(d[i].r, T.layout.zone[sz]))
							{
								own = sz;
							}
						}

						for (z = 0; z < TZ_ALL && d[i].kind != TD_RING; z++)
						{
							const touch_rect_t r = T.layout.zone[z];

							if (r.x == d[i].r.x && r.y == d[i].r.y && r.w == d[i].r.w && r.h == d[i].r.h
								&& (mode > 0 ? z >= TZ_CONSOLE : z < TZ_COUNT))
							{
								own = z;
								break;
							}
						}

						if (own < 0)
						{
							t_fail(__FILE__, __LINE__, "%s: drawn control %s is no zone", F->name, d[i].label);
							continue;
						}

						/* drawn in viddef pixels, taken back to window points: pixel + inset, over the density */
						v = Touch_ToViddef(d[i].r, safe, F->density, pw, ph, vw, vh);

						/* the label fits in them, as SCR_DrawTouch asks: whole pixels */
						if (d[i].kind == TD_BUTTON && Touch_LabelScale(d[i].label, (float)(int)v.w, 1) != 1)
						{
							t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: the label %s does not fit in %.2f pixels",
								F->name, scales[k], swap, d[i].label, v.w);
						}
						x0 = ((float)pl + v.x) / F->density;
						y0 = ((float)pt + v.y) / F->density;
						x1 = ((float)pl + v.x + v.w) / F->density;
						y1 = ((float)pt + v.y + v.h) / F->density;

						/* the centre, and the four corners a hair inside (the far edges are not in the zone) */
						px[0] = (x0 + x1) * 0.5f; py[0] = (y0 + y1) * 0.5f;
						px[1] = x0 + e; py[1] = y0 + e;
						px[2] = x1 - e; py[2] = y0 + e;
						px[3] = x0 + e; py[3] = y1 - e;
						px[4] = x1 - e; py[4] = y1 - e;

						/* a ring is a hint, not a button: its centre is what a finger lands on */
						for (c = 0; c < (d[i].kind == TD_RING ? 1 : 5); c++)
						{
							const int got = f_hit(px[c], py[c]);

							if (got != own)
							{
								t_fail(__FILE__, __LINE__, "%s, scale %.1f, swap %d, %s: control %s, point %d (%.2f, %.2f) hits zone %d, not %d",
									F->name, scales[k], swap, mode > 0 ? "menu" : "game", d[i].label, c, px[c], py[c], got, own);
								break;
							}
						}
					}
				}
			}
		}
	}
}

/*
 * Small landscape rectangles (TASK277): the floor and the scale never push a
 * button out of the safe rectangle or onto another one, in the game's set
 * and in the menu's, apart.
 */
TEST(touch_small_landscape_rectangles_keep_every_button_inside_and_apart)
{
	static const touch_rect_t small[] = {
		{ 0, 0, 667, 250 }, { 0, 0, 380, 354 }, { 0, 0, 360, 320 }, { 0, 0, 712, 354 },
		{ 0, 0, 180, 180 }, { 0, 0, 365, 365 }
	};
	const int nsmall = (int)(sizeof(small) / sizeof(small[0]));
	const int before = t_failures();
	int r, k, swap, mode, i, j;

	/* the rows, then a grid: 27 widths from a sliver to more than any display, each a square down to a third as high */
	for (r = 0; r < nsmall + 27 * 20; r++)
	{
		touch_rect_t safe = { 16, 18, 0, 0 };

		if (r < nsmall)
		{
			safe = small[r];
		}
		else
		{
			safe.w = (float)(40 + (r - nsmall) / 20 * 61);
			safe.h = safe.w * (1.0f - (float)((r - nsmall) % 20) / 29.0f);

			/* one bad size says it */
			if (t_failures() > before)
			{
				return;
			}
		}

		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				touch_layout_t l;

				Touch_MakeLayout(&l, safe, scales[k], swap);

				if (!t_same_open(&l, safe, scales[k], swap))
				{
					t_fail(__FILE__, __LINE__, "%.0fx%.0f, scale %g, swap %d: the open inventory moves a zone",
						safe.w, safe.h, scales[k], swap);
				}

				/* the sticks keep a zone: the look zone is at least one button wide (main never gives it none) */
				if (!(l.zone[TZ_MOVE].w > 0) || !(l.zone[TZ_LOOK].w >= l.zone[TZ_FIRE].w - 0.001f))
				{
					t_fail(__FILE__, __LINE__, "%.0fx%.0f, scale %g, swap %d: move zone %.2f wide, look zone %.2f wide, button %.2f",
						safe.w, safe.h, scales[k], swap, l.zone[TZ_MOVE].w, l.zone[TZ_LOOK].w, l.zone[TZ_FIRE].w);
				}

				for (mode = 0; mode < 2; mode++)
				{
					const int *set = mode ? pad_zones : game_zones;
					const int nset = mode ? NPADZ : NGAMEZ;

					for (i = 0; i < nset; i++)
					{
						const touch_rect_t a = l.zone[set[i]];

						if (!(a.w > 0 && a.h > 0 && t_inside(a, safe)))
						{
							t_fail(__FILE__, __LINE__, "%.0fx%.0f, scale %g, swap %d, mode %d: zone %d is not in the safe rectangle",
								safe.w, safe.h, scales[k], swap, mode, set[i]);
						}

						for (j = i + 1; j < nset; j++)
						{
							if (t_overlap(a, l.zone[set[j]]))
							{
								t_fail(__FILE__, __LINE__, "%.0fx%.0f, scale %g, swap %d, mode %d: zones %d and %d overlap",
									safe.w, safe.h, scales[k], swap, mode, set[i], set[j]);
							}
						}
					}
				}
			}
		}
	}
}

/*
 * TASK359: the inventory and the help computer are in the strip at the top,
 * outside the menu and the console button, and as high as they are; the
 * previous weapon is one row above the next weapon, as large as it is.
 */
TEST(touch_the_added_zones_are_in_the_strip_and_above_the_next_weapon)
{
	int f, k, swap;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				const touch_rect_t safe = f_safe(f_form(f)), *z;
				const float e = 0.01f;
				touch_layout_t l;
				int left, right, ok;

				Touch_MakeLayout(&l, safe, scales[k], swap);
				z = l.zone;
				left = swap ? TZ_HELP : TZ_INVEN;
				right = swap ? TZ_INVEN : TZ_HELP;

				ok = z[TZ_INVEN].y == safe.y && z[TZ_HELP].y == safe.y
					&& z[TZ_INVEN].h == z[TZ_MENU].h && z[TZ_HELP].h == z[TZ_MENU].h
					&& z[left].x + z[left].w < fminf(z[TZ_MENU].x, z[TZ_CONSOLE].x)
					&& z[right].x > fmaxf(z[TZ_MENU].x, z[TZ_CONSOLE].x) + z[TZ_MENU].w;

				/* as wide as they are too, on every row here */
				ok = ok && fabsf(z[TZ_INVEN].w - z[TZ_MENU].w) < e && fabsf(z[TZ_HELP].w - z[TZ_MENU].w) < e;

				ok = ok && z[TZ_PREVWEAP].x == z[TZ_NEXTWEAP].x && z[TZ_PREVWEAP].w == z[TZ_NEXTWEAP].w
					&& z[TZ_PREVWEAP].h == z[TZ_NEXTWEAP].h
					&& fabsf(z[TZ_PREVWEAP].y + 1.05f * z[TZ_NEXTWEAP].h - z[TZ_NEXTWEAP].y) < e;

				if (!ok)
				{
					t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: an added zone is not in its place",
						f_form(f)->name, scales[k], swap);
				}
			}
		}
	}
}

/* The cap never bites on a real device at the default size: the sizes are the floored formula's. */
TEST(touch_the_cap_does_not_bite_on_a_real_device_at_the_default_size)
{
	int f;

	for (f = 0; f < NFORMS; f++)
	{
		const touch_rect_t safe = f_safe(&forms[f]);
		const float u = safe.w < safe.h ? safe.w : safe.h;
		const float b = 44.0f > 0.11f * u ? 44.0f : 0.11f * u;
		const float top = 44.0f > 0.1f * u ? 44.0f : 0.1f * u;

		t_setup(safe, 1.0f, 0);
		T_CHECK(T.layout.zone[TZ_FIRE].w == b);
		T_CHECK(T.layout.zone[TZ_MENU].w == top);
	}
}

TEST(touch_a_stick_without_a_finger_keeps_no_value)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	int kept;

	/* the move stick is held, the menu opens: the finger goes, the 0 is dropped by IN_Update, the old value stays kept */
	t_setup(screens[0], 1.0f, 0);
	Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
	Touch_Motion(&T, 1, cx(TZ_MOVE) + 40.0f, cy(TZ_MOVE));
	t_out(axes, &btn);
	T_CHECK(axes[TOUCH_AXIS_LEFTX] > 0);
	kept = axes[TOUCH_AXIS_LEFTX];
	T_EQ_INT(Touch_StickKept(1, axes[TOUCH_AXIS_LEFTX], kept), kept);

	Touch_SetMode(&T, 1);
	t_out(axes, &btn);
	T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
	T_EQ_INT(Touch_StickKept(1, axes[TOUCH_AXIS_LEFTX], kept), 0);

	/* a physical pad in use keeps its value */
	T_EQ_INT(Touch_StickKept(0, 0, kept), kept);
}

/*
 * Landscape as it was before TASK240 gave portrait its own layout: a
 * frozen copy of Touch_MakeLayout's landscape formula at that commit's base,
 * TASK277's floor and limits included.
 * Never bring it up to date with touch.c: a change of the landscape layout
 * is a card of its own, which edits this copy on purpose.
 */
static touch_rect_t
base_rect(float x, float y, float w, float h)
{
	touch_rect_t r;

	r.x = x;
	r.y = y;
	r.w = w > 0 ? w : 0;
	r.h = h > 0 ? h : 0;
	return r;
}

static void
base_layout(touch_layout_t *l, touch_rect_t safe, float scale, int swap)
{
	float u, top, b, p, right, bottom, mid;
	int i;

	memset(l, 0, sizeof(*l));

	if (!(scale >= 0.5f))
	{
		scale = 0.5f;
	}

	if (scale > 2.0f)
	{
		scale = 2.0f;
	}

	if (!(safe.w > 0) || !(safe.h > 0))
	{
		return;
	}

	u = safe.w < safe.h ? safe.w : safe.h;
	top = 44.0f > 0.1f * u ? 44.0f : 0.1f * u;
	b = 44.0f > 0.11f * u ? 44.0f : 0.11f * u;
	top *= scale;
	b *= scale;

	if (top > 0.25f * safe.h)
	{
		top = 0.25f * safe.h;
	}

	if (top > safe.w / 2.5f)
	{
		top = safe.w / 2.5f;
	}

	if (b > (safe.h - top) / 3.1f)
	{
		b = (safe.h - top) / 3.1f;
	}

	if (b > safe.w / 6.2f)
	{
		b = safe.w / 6.2f;
	}

	p = 1.05f * b;
	right = safe.x + safe.w;
	bottom = safe.y + safe.h;
	mid = safe.x + safe.w * 0.5f;

	l->radius = 0.18f * u * scale;

	l->zone[TZ_MOVE] = base_rect(safe.x, safe.y + top, safe.w * 0.5f, safe.h - top);
	l->zone[TZ_LOOK] = base_rect(mid, safe.y + top, safe.w * 0.5f - 2.0f * p, safe.h - top);

	l->zone[TZ_FIRE] = base_rect(right - b, bottom - b, b, b);
	l->zone[TZ_JUMP] = base_rect(right - b, bottom - p - b, b, b);
	l->zone[TZ_USE] = base_rect(right - b, bottom - 2.0f * p - b, b, b);
	l->zone[TZ_CROUCH] = base_rect(right - p - b, bottom - b, b, b);
	l->zone[TZ_NEXTWEAP] = base_rect(right - p - b, bottom - p - b, b, b);

	l->zone[TZ_MENU] = base_rect(mid - top - 0.25f * top, safe.y, top, top);
	l->zone[TZ_CONSOLE] = base_rect(mid + 0.25f * top, safe.y, top, top);

	l->zone[TZM_UP] = base_rect(safe.x + p, bottom - 2.0f * p - b, b, b);
	l->zone[TZM_DOWN] = base_rect(safe.x + p, bottom - b, b, b);
	l->zone[TZM_LEFT] = base_rect(safe.x, bottom - p - b, b, b);
	l->zone[TZM_RIGHT] = base_rect(safe.x + 2.0f * p, bottom - p - b, b, b);
	l->zone[TZM_OK] = base_rect(right - b, bottom - p - b, b, b);
	l->zone[TZM_BACK] = base_rect(right - p - b, bottom - b, b, b);
	l->safe = safe;

	if (swap)
	{
		for (i = 0; i < TZ_ALL; i++)
		{
			l->zone[i].x = safe.x + safe.w - (l->zone[i].x - safe.x) - l->zone[i].w;
		}
	}
}

static const float p_scales[] = { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
#define NPSCALES ((int)(sizeof(p_scales) / sizeof(p_scales[0])))

static void
base_compare(int line, const char *name, touch_rect_t safe)
{
	static const float wild[] = { 0.0f, -3.0f, 9.0f };
	int k, swap;

	T_CHECK(safe.w >= safe.h);

	for (k = 0; k < NPSCALES + 3; k++)
	{
		const float scale = k < NPSCALES ? p_scales[k] : wild[k - NPSCALES];

		for (swap = 0; swap < 2; swap++)
		{
			touch_layout_t got, want;

			Touch_MakeLayout(&got, safe, scale, swap);
			base_layout(&want, safe, scale, swap);

			/* the zones the base had not (TASK359): every other one is where it was */
			want.zone[TZ_PREVWEAP] = got.zone[TZ_PREVWEAP];
			want.zone[TZ_INVEN] = got.zone[TZ_INVEN];
			want.zone[TZ_HELP] = got.zone[TZ_HELP];

			/* floats only: no padding to differ */
			if (memcmp(&got, &want, sizeof(got)) != 0)
			{
				t_fail(__FILE__, line, "%s, %g x %g, scale %g, swap %d: not the landscape layout of the base",
					name, safe.w, safe.h, scale, swap);
			}
		}
	}
}

TEST(touch_landscape_and_square_layouts_are_byte_for_byte_the_base)
{
	/* plain windows, squares, and one a point wider than it is high */
	static const touch_rect_t plain[] = {
		{ 0, 0, 1194, 834 }, { 0, 0, 1024, 768 }, { 0, 0, 600, 600 }, { 12, 34, 341, 341 },
		{ 0, 0, 1, 1 }, { 0, 0, 601, 600 }, { 0, 0, 200, 100 }, { 0, 0, 667, 250 },
		{ 0, 0, 380, 354 }, { 0, 0, 360, 320 }, { 0, 0, 712, 354 }, { 0, 0, 180, 180 },
		{ 0, 0, 365, 365 }, { 0, 0, 0, 0 }
	};
	int i, w, h;

	/* a grid over every size from a sliver to more than any display */
	for (w = 10; w <= 2010; w += 40)
	{
		for (h = 10; h <= w; h += 30)
		{
			const touch_rect_t s = { 16, 18, (float)w, (float)h };

			base_compare(__LINE__, "grid", s);
		}
	}

	for (i = 0; i < (int)(sizeof(plain) / sizeof(plain[0])); i++)
	{
		base_compare(__LINE__, "plain", plain[i]);
	}

	for (i = 0; i < NSCREENS; i++)
	{
		base_compare(__LINE__, "screens", screens[i]);
	}

	for (i = 0; i < NFORMS; i++)
	{
		touch_rect_t s = f_safe(&forms[i]);

		base_compare(__LINE__, forms[i].name, s);

		/* the square of the same height */
		s.w = s.h;
		base_compare(__LINE__, forms[i].name, s);
	}

	for (i = 0; i < NINSET; i++)
	{
		const touch_window_t *W = &inset_windows[i];
		touch_rect_t s;

		s.x = W->il;
		s.y = W->it;
		s.w = W->w - W->il - W->ir;
		s.h = W->h - W->it - W->ib;

		if (s.w >= s.h)
		{
			base_compare(__LINE__, W->name, s);
		}
	}
}

/* The layout of a portrait row; the row's rectangle back. */
static touch_rect_t
p_make(int f, float scale, int swap, touch_layout_t *l)
{
	const touch_rect_t safe = f_safe(&portrait_forms[f]);

	T_CHECK(safe.h > safe.w);
	Touch_MakeLayout(l, safe, scale, swap);
	return safe;
}

#define P_CHECK(COND) \
	do { if (!(COND)) { t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: %s", \
		portrait_forms[f].name, p_scales[k], swap, #COND); } } while (0)

#define P_EACH \
	for (f = 0; f < NPORTRAIT; f++) \
		for (k = 0; k < NPSCALES; k++) \
			for (swap = 0; swap < 2; swap++)

TEST(touch_portrait_zones_lie_in_the_safe_rectangle_and_do_not_overlap)
{
	int f, k, swap, mode, i, j;

	P_EACH
	{
		touch_layout_t l;
		const touch_rect_t safe = p_make(f, p_scales[k], swap, &l);

		for (mode = 0; mode < 2; mode++)
		{
			/* the game's zones with the sticks, or the console button and the pad */
			const int first = mode ? TZ_CONSOLE : 0, end = mode ? TZ_ALL : TZ_COUNT;

			for (i = first; i < end; i++)
			{
				if (!(l.zone[i].w > 0 && l.zone[i].h > 0 && t_inside(l.zone[i], safe)))
				{
					t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: zone %d is not in the safe rectangle",
						portrait_forms[f].name, p_scales[k], swap, i);
				}

				for (j = i + 1; j < end; j++)
				{
					if (t_overlap(l.zone[i], l.zone[j]))
					{
						t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: zones %d and %d overlap",
							portrait_forms[f].name, p_scales[k], swap, i, j);
					}
				}
			}
		}
	}
}

TEST(touch_portrait_button_is_at_least_44_points_at_every_scale)
{
	int f, k, swap, i, wide = 0;

	P_EACH
	{
		touch_layout_t l;
		const touch_rect_t safe = p_make(f, p_scales[k], swap, &l);

		/* below 341 points there is no room for it */
		if (safe.w < 341.0f)
		{
			continue;
		}

		wide++;

		for (i = TZ_FIRE; i < TZ_ALL; i++)
		{
			if (!(l.zone[i].w >= MIN_TARGET && l.zone[i].h >= MIN_TARGET))
			{
				t_fail(__FILE__, __LINE__, "%s, scale %g, swap %d: zone %d is %.2f x %.2f points, below %.0f",
					portrait_forms[f].name, p_scales[k], swap, i, l.zone[i].w, l.zone[i].h, MIN_TARGET);
			}
		}
	}

	T_CHECK(wide > 0);
}

TEST(touch_portrait_sticks_are_half_the_width_each_at_the_bottom)
{
	int f, k, swap;

	P_EACH
	{
		touch_layout_t l;
		const float e = 0.01f;
		const touch_rect_t safe = p_make(f, p_scales[k], swap, &l);
		const touch_rect_t m = l.zone[TZ_MOVE], o = l.zone[TZ_LOOK];
		const touch_rect_t a = swap ? o : m, b = swap ? m : o;	/* the left and the right one */

		P_CHECK(m.w == safe.w * 0.5f);
		P_CHECK(o.w == safe.w * 0.5f);
		P_CHECK(m.y == o.y && m.h == o.h);

		/* side by side, the whole width, down to the bottom */
		P_CHECK(fabsf(a.x - safe.x) < e);
		P_CHECK(fabsf(a.x + a.w - b.x) < e);
		P_CHECK(fabsf(b.x + b.w - (safe.x + safe.w)) < e);
		P_CHECK(fabsf(m.y + m.h - (safe.y + safe.h)) < e);

		/* two fifths of the height or half the width, whichever is less */
		P_CHECK(fabsf(m.h - fminf(0.4f * safe.h, 0.5f * safe.w)) < e);
	}
}

TEST(touch_portrait_rings_at_rest_are_whole_and_in_the_lower_half)
{
	int f, k, swap, i;

	P_EACH
	{
		touch_draw_t d[TOUCH_MAX_DRAW];
		const touch_rect_t safe = f_safe(&portrait_forms[f]);
		int n;

		t_setup(safe, p_scales[k], swap);
		P_CHECK(T.layout.radius > 0 && T.layout.radius <= 0.2f * safe.w + 0.001f);
		n = Touch_Drawables(&T, d, TOUCH_MAX_DRAW);
		T_REQUIRE(n == 12 && d[0].kind == TD_RING && d[1].kind == TD_RING);

		for (i = 0; i < 2; i++)
		{
			/* two radii across, not held to a zone too small for it */
			P_CHECK(fabsf(d[i].r.w - 2.0f * T.layout.radius) < 0.01f);
			P_CHECK(t_inside(d[i].r, T.layout.zone[TZ_MOVE + i]));
			P_CHECK(d[i].r.y >= safe.y + safe.h * 0.5f);
		}
	}
}

TEST(touch_portrait_game_buttons_stand_on_the_sticks_in_the_outer_thirds)
{
	int f, k, swap, i;

	P_EACH
	{
		touch_layout_t l;
		const float e = 0.01f;
		const touch_rect_t safe = p_make(f, p_scales[k], swap, &l);
		const touch_rect_t *z = l.zone;
		const float left = safe.x + safe.w / 3.0f, right = safe.x + safe.w * 2.0f / 3.0f;

		for (i = TZ_FIRE; i <= TZ_USE; i++)
		{
			P_CHECK(z[i].x + z[i].w <= left + e || z[i].x >= right - e);
		}

		/* the first row on top of the sticks, at the edges */
		P_CHECK(fabsf(z[TZ_FIRE].y + z[TZ_FIRE].h - z[TZ_MOVE].y) < e);
		P_CHECK(fabsf(z[TZ_CROUCH].y + z[TZ_CROUCH].h - z[TZ_MOVE].y) < e);

		if (swap)
		{
			P_CHECK(fabsf(z[TZ_FIRE].x - safe.x) < e);
			P_CHECK(fabsf(z[TZ_CROUCH].x + z[TZ_CROUCH].w - safe.x - safe.w) < e);
		}
		else
		{
			P_CHECK(fabsf(z[TZ_FIRE].x + z[TZ_FIRE].w - safe.x - safe.w) < e);
			P_CHECK(fabsf(z[TZ_CROUCH].x - safe.x) < e);
		}

		/* the order: fire, jump, use upwards, and crouch, next weapon, previous weapon */
		P_CHECK(z[TZ_JUMP].x == z[TZ_FIRE].x && z[TZ_USE].x == z[TZ_FIRE].x);
		P_CHECK(z[TZ_NEXTWEAP].x == z[TZ_CROUCH].x);
		P_CHECK(z[TZ_FIRE].y > z[TZ_JUMP].y && z[TZ_JUMP].y > z[TZ_USE].y);
		P_CHECK(z[TZ_PREVWEAP].x == z[TZ_CROUCH].x);
		P_CHECK(z[TZ_CROUCH].y > z[TZ_NEXTWEAP].y && z[TZ_NEXTWEAP].y > z[TZ_PREVWEAP].y);
		P_CHECK(z[TZ_NEXTWEAP].y == z[TZ_JUMP].y);

		/* the menu and the console button are at the top */
		P_CHECK(z[TZ_MENU].y == safe.y && z[TZ_CONSOLE].y == safe.y);
		P_CHECK(swap ? z[TZ_MENU].x > z[TZ_CONSOLE].x : z[TZ_MENU].x < z[TZ_CONSOLE].x);
	}
}

TEST(touch_portrait_swap_mirrors_every_zone)
{
	int f, k, i;

	for (f = 0; f < NPORTRAIT; f++)
	{
		for (k = 0; k < NPSCALES; k++)
		{
			touch_layout_t a, b;
			const touch_rect_t safe = p_make(f, p_scales[k], 0, &a);

			p_make(f, p_scales[k], 1, &b);
			T_EQ_FLT(a.radius, b.radius);

			for (i = 0; i < TZ_ALL; i++)
			{
				const float mx = safe.x + safe.w - (a.zone[i].x - safe.x) - a.zone[i].w;

				T_EQ_FLT(b.zone[i].x, mx);
				T_EQ_FLT(b.zone[i].y, a.zone[i].y);
				T_EQ_FLT(b.zone[i].w, a.zone[i].w);
				T_EQ_FLT(b.zone[i].h, a.zone[i].h);
			}

			T_CHECK(a.zone[TZ_MOVE].x < a.zone[TZ_LOOK].x);
			T_CHECK(b.zone[TZ_MOVE].x > b.zone[TZ_LOOK].x);
		}
	}
}

TEST(touch_portrait_scale_is_held_to_its_range_and_never_shrinks_a_button)
{
	static const struct
	{
		float given, held;
	} wild[] = { { 0.0f, 0.5f }, { -3.0f, 0.5f }, { 9.0f, 2.0f } };
	touch_layout_t a, b;
	int f, k, i;

	for (f = 0; f < NPORTRAIT; f++)
	{
		for (i = 0; i < 3; i++)
		{
			p_make(f, wild[i].given, 0, &a);
			p_make(f, wild[i].held, 0, &b);
			T_EQ_MEM(&a, &b, sizeof(a));
		}

		/* a larger size is never a smaller control */
		for (k = 1; k < NPSCALES; k++)
		{
			p_make(f, p_scales[k - 1], 0, &a);
			p_make(f, p_scales[k], 0, &b);
			T_CHECK(b.zone[TZ_FIRE].w >= a.zone[TZ_FIRE].w);
			T_CHECK(b.zone[TZ_MENU].w >= a.zone[TZ_MENU].w);
			T_CHECK(b.radius >= a.radius);
		}
	}

	/* and it does follow the scale: an iPhone 17 at 2 has buttons twice those at 1 */
	p_make(0, 1.0f, 0, &a);
	p_make(0, 2.0f, 0, &b);
	T_CHECK(fabsf(b.zone[TZ_FIRE].w - 2.0f * a.zone[TZ_FIRE].w) < 0.01f);
	T_CHECK(fabsf(a.radius - 0.18f * 402.0f) < 0.01f);
}

TEST(touch_portrait_one_finger_to_a_zone_and_buttons_before_sticks)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t btn;
	int f, swap;

	for (f = 0; f < NPORTRAIT; f++)
	{
		for (swap = 0; swap < 2; swap++)
		{
			const touch_rect_t safe = f_safe(&portrait_forms[f]);

			/* a second finger in the move zone is not followed */
			t_setup(safe, 1.0f, swap);
			Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
			Touch_Down(&T, 2, cx(TZ_MOVE), cy(TZ_MOVE));
			Touch_Motion(&T, 2, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
			t_out(axes, &btn);
			T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
			T_EQ_INT((int)btn, 0);

			/* both sticks and a button together */
			Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
			Touch_Down(&T, 3, cx(TZ_LOOK), cy(TZ_LOOK));
			Touch_Motion(&T, 3, cx(TZ_LOOK), cy(TZ_LOOK) + T.layout.radius);
			Touch_Down(&T, 4, cx(TZ_FIRE), cy(TZ_FIRE));
			t_out(axes, &btn);
			T_CHECK(axes[TOUCH_AXIS_LEFTX] >= TOUCH_AXIS_MAX - 1);
			T_CHECK(axes[TOUCH_AXIS_RIGHTY] >= TOUCH_AXIS_MAX - 1);
			T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);

			/* a button laid over a stick wins */
			t_setup(safe, 1.0f, swap);
			T.layout.zone[TZ_JUMP] = T.layout.zone[TZ_LOOK];
			Touch_Down(&T, 1, cx(TZ_LOOK), cy(TZ_LOOK));
			Touch_Motion(&T, 1, cx(TZ_LOOK) + 1.0f, cy(TZ_LOOK));
			t_out(axes, &btn);
			T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_SOUTH));
			T_EQ_INT(axes[TOUCH_AXIS_RIGHTX], 0);

			/*
			 * Between the columns, one point above the sticks: no zone.
			 * The point comes from the safe rectangle and not from the
			 * zone, so a zone begun higher does not move it. A column is
			 * at most W / 4.5 wide, so none reaches 0.4 W (0.6 W swapped).
			 */
			t_setup(safe, 1.0f, swap);
			Touch_Down(&T, 1, safe.x + (swap ? 0.6f : 0.4f) * safe.w,
					safe.y + safe.h - fminf(0.4f * safe.h, 0.5f * safe.w) - 1.0f);
			T_EQ_INT(T.finger[0].active, 0);
		}
	}
}

/* The state gives nothing: no axis, no button. */
static int
p_rests(void)
{
	int axes[TOUCH_NUM_AXES], i;
	uint32_t btn;

	t_out(axes, &btn);

	for (i = 0; i < TOUCH_NUM_AXES; i++)
	{
		if (axes[i] != 0)
		{
			return 0;
		}
	}

	return btn == 0;
}

TEST(touch_a_turn_lets_every_finger_go_until_it_lifts)
{
	/* an iPhone 17 each way; a square, which is landscape, and a point higher */
	static const touch_rect_t from[] = {
		{ 62, 0, 750, 382 }, { 0, 62, 402, 778 }, { 0, 0, 600, 600 }, { 0, 0, 600, 601 }
	};
	static const touch_rect_t to[] = {
		{ 0, 62, 402, 778 }, { 62, 0, 750, 382 }, { 0, 0, 600, 601 }, { 0, 0, 600, 600 }
	};
	int i;

	for (i = 0; i < 4; i++)
	{
		int axes[TOUCH_NUM_AXES];
		uint32_t btn;

		t_setup(from[i], 1.0f, 0);
		Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
		Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
		Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
		Touch_Down(&T, 3, cx(TZ_JUMP), cy(TZ_JUMP));
		t_out(axes, &btn);
		T_CHECK(axes[TOUCH_AXIS_LEFTX] >= TOUCH_AXIS_MAX - 1);
		T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);
		T_EQ_INT((int)btn, (int)(1u << TOUCH_BTN_SOUTH));

		Touch_SetLayout(&T, to[i], 1.0f, 0);
		T_CHECK(p_rests());

		/* they still move, over a stick and the buttons: nothing */
		Touch_Motion(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
		Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
		Touch_Motion(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));
		Touch_Motion(&T, 3, cx(TZ_JUMP), cy(TZ_JUMP));
		T_CHECK(p_rests());

		/* they lift; a touch works again, in the new layout */
		Touch_Up(&T, 1);
		Touch_Up(&T, 2);
		Touch_Up(&T, 3);
		T_CHECK(p_rests());
		Touch_Down(&T, 1, cx(TZ_MOVE), cy(TZ_MOVE));
		T_CHECK(p_rests());
		Touch_Motion(&T, 1, cx(TZ_MOVE) + T.layout.radius, cy(TZ_MOVE));
		Touch_Down(&T, 4, cx(TZ_FIRE), cy(TZ_FIRE));
		t_out(axes, &btn);
		T_CHECK(axes[TOUCH_AXIS_LEFTX] >= TOUCH_AXIS_MAX - 1);
		T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);

		/* in a menu too, and the mode stays */
		t_setup(from[i], 1.0f, 0);
		Touch_SetMode(&T, 1);
		Touch_Down(&T, 1, cx(TZM_OK), cy(TZM_OK));
		T_CHECK(!p_rests());
		Touch_SetLayout(&T, to[i], 1.0f, 0);
		T_CHECK(p_rests());
		T_EQ_INT(T.menu, 1);
	}
}

TEST(touch_an_inset_change_within_one_orientation_keeps_the_fingers)
{
	/* the iPad's status bar comes and goes; an iPhone's side inset; the same rectangle again */
	static const touch_rect_t from[] = { { 0, 32, 820, 1128 }, { 62, 0, 750, 382 }, { 0, 62, 402, 778 } };
	static const touch_rect_t to[] = { { 0, 0, 820, 1160 }, { 0, 0, 812, 382 }, { 0, 62, 402, 778 } };
	int i, back;

	for (i = 0; i < 3; i++)
	{
		for (back = 0; back < 2; back++)
		{
			int axes[TOUCH_NUM_AXES];
			uint32_t btn;
			float x, y, r;

			t_setup(back ? to[i] : from[i], 1.0f, 0);
			x = cx(TZ_MOVE);
			y = cy(TZ_MOVE);
			r = T.layout.radius;
			Touch_Down(&T, 1, x, y);
			Touch_Motion(&T, 1, x + r, y);
			Touch_Down(&T, 2, cx(TZ_FIRE), cy(TZ_FIRE));

			Touch_SetLayout(&T, back ? from[i] : to[i], 1.0f, 0);
			t_out(axes, &btn);
			T_CHECK(axes[TOUCH_AXIS_LEFTX] >= TOUCH_AXIS_MAX - 1);
			T_EQ_INT(axes[TOUCH_AXIS_RTRIG], TOUCH_AXIS_MAX);

			/* measured from the place it went down at */
			Touch_Motion(&T, 1, x, y);
			t_out(axes, &btn);
			T_EQ_INT(axes[TOUCH_AXIS_LEFTX], 0);
			T_EQ_INT(axes[TOUCH_AXIS_LEFTY], 0);
		}
	}
}

/*
 * The switch (TASK335) with a turn or a resize, in either order: the layout
 * is the one of the window now, the switch is as last set, and no finger
 * from before acts.
 */
TEST(touch_the_switch_and_a_turn_or_a_resize_in_either_order)
{
	/* a turn each way, and a resize within portrait and within landscape */
	static const touch_rect_t from[] = {
		{ 62, 0, 750, 382 }, { 0, 62, 402, 778 }, { 0, 32, 820, 1128 }, { 62, 0, 750, 382 }
	};
	static const touch_rect_t to[] = {
		{ 0, 62, 402, 778 }, { 62, 0, 750, 382 }, { 0, 0, 382, 644 }, { 0, 0, 812, 382 }
	};
	int i, on, first;

	for (i = 0; i < 4; i++)
	{
		for (on = 0; on < 2; on++)
		{
			for (first = 0; first < 2; first++)
			{
				touch_layout_t want;
				touch_draw_t d[TOUCH_MAX_DRAW];
				int z;

				Touch_MakeLayout(&want, to[i], 1.0f, 0);

				/* the switch changes to on while a finger holds the Menu button */
				t_setup(from[i], 1.0f, 0);
				Touch_SetOn(&T, !on);
				Touch_Down(&T, 1, cx(TZ_MENU), cy(TZ_MENU));
				T_CHECK(!t_at_rest());

				if (first)
				{
					Touch_SetOn(&T, on);
					Touch_SetLayout(&T, to[i], 1.0f, 0);
				}
				else
				{
					Touch_SetLayout(&T, to[i], 1.0f, 0);
					Touch_SetOn(&T, on);
				}

				T_CHECK(t_at_rest());
				T_EQ_MEM(&T.layout, &want, sizeof(want));
				T_EQ_INT(Touch_Drawables(&T, d, TOUCH_MAX_DRAW), on ? 12 : 1);

				for (z = 0; z < TZ_COUNT; z++)
				{
					T_EQ_INT(t_presses(z), on || z == TZ_MENU);
				}

				Touch_SetMode(&T, 1);
				T_EQ_INT(Touch_Drawables(&T, d, TOUCH_MAX_DRAW), 7);

				for (z = TZ_CONSOLE; z < TZ_ALL; z++)
				{
					T_CHECK(t_presses(z));
				}
			}
		}
	}
}

/*
 * The card's properties over a grid of portrait rectangles, from a sliver
 * to more than any display, a point taller than wide to four times.
 */
TEST(touch_portrait_every_size_keeps_the_zones_inside_apart_and_off_the_middle)
{
	int w, k, swap, mode, i, j, n;

	for (w = 40; w <= 1600; w += 13)
	{
		for (n = 0; n < 40; n++)
		{
			const touch_rect_t safe = { 16, 18, (float)w, (float)(w + 1 + n * w / 13) };

			for (k = 0; k < NPSCALES; k++)
			{
				for (swap = 0; swap < 2; swap++)
				{
					const char *why = NULL;
					touch_draw_t d[TOUCH_MAX_DRAW];

					t_setup(safe, p_scales[k], swap);

					if (!t_same_open(&T.layout, safe, p_scales[k], swap))
					{
						why = "the open inventory moves a zone";
					}

					for (mode = 0; mode < 2; mode++)
					{
						const int first = mode ? TZ_CONSOLE : 0, end = mode ? TZ_ALL : TZ_COUNT;

						for (i = first; i < end; i++)
						{
							const touch_rect_t z = T.layout.zone[i];

							if (!(z.w > 0 && z.h > 0 && t_inside(z, safe)))
							{
								why = "a zone is not in the safe rectangle";
							}

							/* 44 points where the width has the room */
							if (i >= TZ_FIRE && safe.w >= 341.0f && !(z.w >= MIN_TARGET && z.h >= MIN_TARGET))
							{
								why = "a button is below 44 points";
							}

							for (j = i + 1; j < end; j++)
							{
								if (t_overlap(z, T.layout.zone[j]))
								{
									why = "two zones overlap";
								}
							}
						}
					}

					/* the game's buttons on the sticks */
					for (i = TZ_FIRE; i <= TZ_USE; i++)
					{
						const touch_rect_t z = T.layout.zone[i];

						if (z.x + z.w > safe.x + safe.w / 3.0f + 0.01f && z.x < safe.x + safe.w * 2.0f / 3.0f - 0.01f)
						{
							why = "a button reaches the middle third";
						}
					}

					/* the third row starts below the strip, also where the two are not above one another */
					if (!(fminf(T.layout.zone[TZ_USE].y, T.layout.zone[TZ_PREVWEAP].y) >= safe.y + T.layout.zone[TZ_MENU].h - 0.01f))
					{
						why = "the third row of buttons reaches into the strip";
					}

					if (Touch_Drawables(&T, d, TOUCH_MAX_DRAW) != 12 || d[0].kind != TD_RING || d[1].kind != TD_RING
						|| d[0].r.y < safe.y + safe.h * 0.5f || d[1].r.y < safe.y + safe.h * 0.5f)
					{
						why = "a ring is not in the lower half";
					}

					if (why)
					{
						t_fail(__FILE__, __LINE__, "%g x %g, scale %g, swap %d: %s", safe.w, safe.h,
							p_scales[k], swap, why);
						return;
					}
				}
			}
		}
	}
}

/* ---- a tap in the menu mode (TASK358) ---- */

#define TAP_ID 41

/* the menu mode in a device's safe rectangle, and a point of it that is on no control: the middle */
static void
tap_setup(int f, float *x, float *y)
{
	const touch_rect_t safe = f_safe(f_form(f));

	t_setup(safe, 1.0f, 0);
	Touch_SetMode(&T, 1);
	Touch_SetPage(&T, 1);
	*x = safe.x + safe.w * 0.5f;
	*y = safe.y + safe.h * 0.5f;
}

/* the finger lifts: whether it was a tap at x, y */
static int
tap_lift(uint64_t id, float x, float y)
{
	float tx = -1, ty = -1;
	const int tap = Touch_Tapped(&T, id, &tx, &ty);

	Touch_Up(&T, id);

	if (tap && (tx != x || ty != y))
	{
		t_fail(__FILE__, __LINE__, "a tap at %g, %g, not at %g, %g", tx, ty, x, y);
	}

	return tap;
}

TEST(touch_tap_is_a_finger_on_no_control_that_lifts_near_where_it_went_down)
{
	/* the furthest place it was at, and whether it is a tap: 10 points, in any direction */
	static const struct
	{
		float dx, dy;
		int tap;
	} way[] = {
		{ 0, 0, 1 }, { 9.5f, 0, 1 }, { 0, -9.5f, 1 }, { 10, 0, 1 }, { 6, 8, 1 }, { 10.5f, 0, 0 }, { 0, 10.5f, 0 },
		{ -10.5f, 0, 0 }, { 0, -10.5f, 0 }, { 8, 8, 0 }, { 300, 0, 0 }
	};
	float x, y;
	int f, i;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		tap_setup(f, &x, &y);

		for (i = 0; i < (int)(sizeof(way) / sizeof(way[0])); i++)
		{
			Touch_Down(&T, TAP_ID, x, y);
			Touch_Motion(&T, TAP_ID, x + way[i].dx, y + way[i].dy);
			T_CHECK(p_rests());

			/* back again: how far it was counts, not where it lifts */
			Touch_Motion(&T, TAP_ID, x, y);
			T_EQ_INT(tap_lift(TAP_ID, x, y), way[i].tap);

			/* once */
			T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
		}
	}

	/* small steps that add up are a way too */
	tap_setup(0, &x, &y);
	Touch_Down(&T, TAP_ID, x, y);

	for (i = 1; i <= 12; i++)
	{
		Touch_Motion(&T, TAP_ID, x + (float)i, y);
	}

	T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
}

TEST(touch_tap_is_none_on_a_control_nor_in_the_game)
{
	float x, y;
	int f, z, i;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		tap_setup(f, &x, &y);

		for (z = TZ_CONSOLE; z < TZ_ALL; z++)
		{
			const touch_rect_t r = T.layout.zone[z];
			int axes[TOUCH_NUM_AXES];
			uint32_t btn;

			Touch_Down(&T, TAP_ID, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
			t_out(axes, &btn);
			T_CHECK(btn != 0);

			/* a second finger on the same control, and one that slides off it */
			Touch_Down(&T, TAP_ID + 1, r.x + r.w * 0.25f, r.y + r.h * 0.25f);
			T_EQ_INT(tap_lift(TAP_ID + 1, 0, 0), 0);
			Touch_Motion(&T, TAP_ID, r.x + r.w * 0.5f, r.y - 3.0f);
			T_EQ_INT(tap_lift(TAP_ID, 0, 0), 0);
		}

		/* the game: on a stick, on a button, anywhere */
		Touch_SetMode(&T, 0);

		for (i = 0; i < 100; i++)
		{
			const touch_rect_t s = T.layout.safe;

			Touch_Down(&T, TAP_ID, s.x + s.w * (float)(i % 10) / 10.0f, s.y + s.h * (float)(i / 10) / 10.0f);
			T_EQ_INT(tap_lift(TAP_ID, 0, 0), 0);
		}
	}
}

/* a finger down and up at x, y in the menu mode: whether it was a tap */
static int
tap_at(float x, float y)
{
	Touch_Down(&T, TAP_ID, x, y);
	return tap_lift(TAP_ID, x, y);
}

/* FIX505: the square between the four keys, and the gaps beside them, belong to the pad; the four corners do not */
TEST(touch_tap_is_none_between_the_keys_of_the_pad)
{
	int n, c;

	for (n = 0; n < (NFORMS + NPORTRAIT) * 16 * 2; n++)
	{
		const int swap = n & 1;
		touch_rect_t u, d, l, r;

		/* each "touch size" that the menu offers, 0.5 to 2 */
		t_setup(f_safe(f_form(n / 32)), 0.5f + 0.1f * (float)(n / 2 % 16), swap);
		Touch_SetMode(&T, 1);
		Touch_SetPage(&T, 1);
		u = T.layout.zone[TZM_UP];
		d = T.layout.zone[TZM_DOWN];
		l = T.layout.zone[swap ? TZM_RIGHT : TZM_LEFT];
		r = T.layout.zone[swap ? TZM_LEFT : TZM_RIGHT];
		T_CHECK(l.x + l.w < u.x && u.x + u.w < r.x && u.y + u.h < l.y && l.y + l.h < d.y);

		/* the middle, and the gap to each of the four keys */
		T_EQ_INT(tap_at(u.x + u.w * 0.5f, l.y + l.h * 0.5f), 0);
		T_EQ_INT(tap_at((l.x + l.w + u.x) * 0.5f, l.y + l.h * 0.1f), 0);
		T_EQ_INT(tap_at((u.x + u.w + r.x) * 0.5f, l.y + l.h * 0.9f), 0);
		T_EQ_INT(tap_at(u.x + u.w * 0.1f, (u.y + u.h + l.y) * 0.5f), 0);
		T_EQ_INT(tap_at(u.x + u.w * 0.9f, (l.y + l.h + d.y) * 0.5f), 0);
		T_CHECK(p_rests());

		/* beside the pad: between two of its ends, where on the narrowest windows the largest "Back" is */
		for (c = 0; c < 4; c++)
		{
			const float x = (c & 1) ? r.x + r.w * 0.5f : l.x + l.w * 0.5f;
			const float y = (c & 2) ? d.y + d.h * 0.5f : u.y + u.h * 0.5f;
			const touch_rect_t b = T.layout.zone[TZM_BACK];
			const int back = x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;

			T_EQ_INT(tap_at(x, y), !back);
		}
	}
}

/* FIX505: which page a button of the pad was pressed on, asked a turn later, when the finger may be gone */
TEST(touch_a_button_is_of_the_page_its_finger_went_down_on)
{
	static const int of[] = { TOUCH_BTN_DPAD_UP, TOUCH_BTN_DPAD_DOWN, TOUCH_BTN_DPAD_LEFT, TOUCH_BTN_DPAD_RIGHT,
		TOUCH_BTN_SOUTH, TOUCH_BTN_EAST };
	int z;

	t_setup(f_safe(f_form(1)), 1.0f, 0);
	Touch_SetMode(&T, 1);
	Touch_SetPage(&T, 7);

	for (z = 0; z < 6; z++)
	{
		const touch_rect_t r = T.layout.zone[TZM_UP + z];
		const float x = r.x + r.w * 0.5f, y = r.y + r.h * 0.5f;

		Touch_SetPage(&T, 7);
		T_CHECK(!Touch_PressedOn(&T, of[z], 7));
		Touch_Down(&T, TAP_ID, x, y);
		T_CHECK(Touch_PressedOn(&T, of[z], 7) && !Touch_PressedOn(&T, of[z], 8));

		/* the page changes under it, and it is held: no press of the new one, before the lift nor after it */
		Touch_SetPage(&T, 8);
		T_CHECK(!Touch_PressedOn(&T, of[z], 8));

		/* nor when a second finger lands on the key that is held, which presses nothing */
		Touch_Down(&T, TAP_ID + 1, x, y);
		T_CHECK(!Touch_PressedOn(&T, of[z], 8));
		Touch_Up(&T, TAP_ID + 1);
		Touch_Up(&T, TAP_ID);
		T_CHECK(!Touch_PressedOn(&T, of[z], 8) && Touch_PressedOn(&T, of[z], 7));

		/* pressed again it is */
		Touch_Down(&T, TAP_ID, x, y);
		Touch_Up(&T, TAP_ID);
		T_CHECK(Touch_PressedOn(&T, of[z], 8));
	}

	/* no button of the pad, whatever lies beside the array */
	for (z = 0; z < 10; z++)
	{
		T_CHECK(!Touch_PressedOn(&T, -1, (unsigned)z) && !Touch_PressedOn(&T, TOUCH_NUM_BUTTONS, (unsigned)z));
	}
}

TEST(touch_tap_is_none_when_the_finger_was_let_go_meanwhile)
{
	const touch_rect_t safe = f_safe(&forms[1]), moved = { safe.x + 5, safe.y, safe.w - 5, safe.h };
	float x, y;
	int i;

	for (i = 0; i < 12; i++)
	{
		tap_setup(1, &x, &y);

		if (i == 0)
		{
			/* a stick or any finger of the game, as the menu opens */
			Touch_SetMode(&T, 0);
		}

		Touch_Down(&T, TAP_ID, x, y);

		switch (i)
		{
			case 0: Touch_SetMode(&T, 1); break;
			case 1: Touch_SetMode(&T, 0); break;
			case 2: Touch_SetMode(&T, 0); Touch_SetMode(&T, 1); break;
			case 3: Touch_SetPage(&T, 2); break;
			case 4: Touch_SetPage(&T, 2); Touch_SetPage(&T, 1); break;
			case 5: Touch_SetShown(&T, 0); break;
			case 6: Touch_SetShown(&T, 0); Touch_SetShown(&T, 1); break;
			case 7: Touch_SetOn(&T, 0); break;
			case 8: Touch_Reset(&T); break;
			case 9: Touch_Up(&T, TAP_ID); break; /* the system took it away */
			case 10: Touch_SetLayout(&T, moved, 1.0f, 0); break;
			case 11: Touch_SetLayout(&T, f_safe(&portrait_forms[0]), 1.0f, 0); break;
		}

		if (tap_lift(TAP_ID, x, y))
		{
			t_fail(__FILE__, __LINE__, "case %d is a tap", i);
		}
	}

	/* what is asked on every event, and changes nothing, keeps it; so does a control's new size */
	tap_setup(1, &x, &y);
	Touch_Down(&T, TAP_ID, x, y);
	Touch_SetOn(&T, 1);
	Touch_SetShown(&T, 1);
	Touch_SetLayout(&T, safe, 1.0f, 0);
	Touch_SetLayout(&T, safe, 1.5f, 1);
	Touch_SetMode(&T, 1);
	Touch_SetPage(&T, 1);
	T_EQ_INT(tap_lift(TAP_ID, x, y), 1);
}

/*
 * The inventory, the help computer and the two weapon buttons are the
 * game's (TASK359, TASK364): a menu hides them, and a finger where one of
 * them is taps the menu, unless the menus' pad has a control there. The
 * inventory opening or closing behind the menu takes no tap and no held
 * control away. In the game the finger is the button's, and no tap when a
 * menu opens under it.
 */
TEST(touch_tap_where_the_game_has_the_added_buttons)
{
	static const int added[] = { TZ_INVEN, TZ_HELP, TZ_PREVWEAP, TZ_NEXTWEAP };
	int f, k, swap, open, i, z, taps = 0;

	for (f = 0; f < NFORMS + NPORTRAIT; f++)
	{
		for (k = 0; k < NSCALES; k++)
		{
			for (swap = 0; swap < 2; swap++)
			{
				for (open = 0; open < 2; open++)
				{
					t_setup(f_safe(f_form(f)), scales[k], swap);
					Touch_SetInven(&T, open);
					Touch_SetPage(&T, 1);

					for (i = 0; i < (int)(sizeof(added) / sizeof(added[0])); i++)
					{
						const float x = cx(added[i]), y = cy(added[i]);
						int axes[TOUCH_NUM_AXES], control = 0;
						uint32_t btn, was;

						for (z = TZ_CONSOLE; z < TZ_ALL; z++)
						{
							const touch_rect_t r = T.layout.zone[z];

							control |= x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
						}

						Touch_SetMode(&T, 1);
						Touch_Down(&T, TAP_ID, x, y);
						t_out(axes, &was);
						T_EQ_INT(was != 0, control);
						Touch_SetInven(&T, !open);
						Touch_SetInven(&T, open);
						t_out(axes, &btn);
						T_EQ_INT((int)btn, (int)was);
						T_EQ_INT(tap_lift(TAP_ID, x, y), !control);
						taps += !control;

						Touch_SetMode(&T, 0);
						Touch_Down(&T, TAP_ID, x, y);
						t_out(axes, &btn);
						T_CHECK(btn != 0);
						T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
						Touch_Down(&T, TAP_ID, x, y);
						Touch_SetMode(&T, 1);
						T_CHECK(p_rests());
						T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
					}
				}
			}
		}
	}

	T_CHECK(taps > 0);
}

TEST(touch_tap_works_with_the_switch_off_and_not_while_hidden)
{
	float x, y;

	tap_setup(1, &x, &y);
	Touch_SetOn(&T, 0);
	Touch_Down(&T, TAP_ID, x, y);
	T_EQ_INT(tap_lift(TAP_ID, x, y), 1);

	Touch_SetShown(&T, 0);
	Touch_Down(&T, TAP_ID, x, y);
	T_EQ_INT(tap_lift(TAP_ID, x, y), 0);

	/* down while they were hidden, lifted once they are shown */
	Touch_Down(&T, TAP_ID, x, y);
	Touch_SetShown(&T, 1);
	T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
}

TEST(touch_tap_two_fingers_are_two_taps_and_a_held_control_is_none)
{
	const uint32_t ok = 1u << TOUCH_BTN_SOUTH;
	int axes[TOUCH_NUM_AXES], i;
	uint32_t btn;
	float x, y;

	tap_setup(1, &x, &y);
	Touch_Down(&T, 7, cx(TZM_OK), cy(TZM_OK));
	Touch_Down(&T, 1, x, y);
	Touch_Down(&T, 2, x + 30, y);

	/* the way of the one is not the other's */
	Touch_Motion(&T, 2, x + 60, y);
	T_EQ_INT(tap_lift(1, x, y), 1);
	T_EQ_INT(tap_lift(2, x + 30, y), 0);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)ok);

	/* the control is no tap when it lifts, on the page it went down on */
	T_EQ_INT(tap_lift(7, 0, 0), 0);
	Touch_Down(&T, 7, cx(TZM_OK), cy(TZM_OK));

	/* another page: the control stays pressed, the tap goes */
	Touch_Down(&T, 1, x, y);
	Touch_SetPage(&T, 2);
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)ok);
	T_EQ_INT(tap_lift(1, x, y), 0);
	T_EQ_INT(tap_lift(7, 0, 0), 0);
	T_CHECK(p_rests());

	/* the same id again without a lift is a new finger */
	Touch_Down(&T, 1, x, y);
	Touch_Down(&T, 1, x + 40, y);
	T_EQ_INT(tap_lift(1, x + 40, y), 1);
	Touch_Down(&T, 1, x, y);
	Touch_Down(&T, 1, cx(TZM_OK), cy(TZM_OK));
	T_EQ_INT(tap_lift(1, 0, 0), 0);
	Touch_Down(&T, 1, cx(TZM_OK), cy(TZM_OK));
	Touch_Down(&T, 1, x, y);
	T_CHECK(p_rests());
	T_EQ_INT(tap_lift(1, x, y), 1);

	/* a hand on the glass takes no control's place */
	for (i = 0; i < 3 * TOUCH_MAX_FINGERS; i++)
	{
		Touch_Down(&T, 100 + (uint64_t)i, x, y);
	}

	Touch_Down(&T, 7, cx(TZM_OK), cy(TZM_OK));
	t_out(axes, &btn);
	T_EQ_INT((int)btn, (int)ok);

	for (i = 0; i < 3 * TOUCH_MAX_FINGERS; i++)
	{
		T_EQ_INT(tap_lift(100 + (uint64_t)i, x, y), i < TOUCH_MAX_FINGERS);
	}
}

TEST(touch_tap_needs_a_place_that_is_a_number)
{
	const float bad[] = { NAN, INFINITY, -INFINITY };
	float x, y;
	int i;

	for (i = 0; i < 3; i++)
	{
		tap_setup(1, &x, &y);
		Touch_Down(&T, TAP_ID, bad[i], y);
		T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
		Touch_Down(&T, TAP_ID, x, bad[i]);
		T_EQ_INT(tap_lift(TAP_ID, x, y), 0);

		/* and so must the way be */
		Touch_Down(&T, TAP_ID, x, y);
		Touch_Motion(&T, TAP_ID, bad[i], y);
		T_EQ_INT(tap_lift(TAP_ID, x, y), 0);
	}
}
