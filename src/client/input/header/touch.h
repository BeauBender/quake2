/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * The touch layer (TASK150): fingers in, a virtual gamepad out. Pure C,
 * no SDL, built for every platform; src/client/input/sdl3.c feeds it
 * the finger events and hands its output to a virtual joystick.
 *
 * Coordinates are points inside the window; the layout is made from the
 * safe rectangle (so nothing sits under a notch or a home indicator).
 *
 * =======================================================================
 */

#ifndef CL_INPUT_TOUCH_H
#define CL_INPUT_TOUCH_H

#include <stdint.h>

/* Fingers followed at once, and the axes and buttons of the output. */
#define TOUCH_MAX_FINGERS 10
#define TOUCH_NUM_AXES 6

/* SDL_GamepadAxis order, the values in SDL's range (triggers 0 to 32767). */
#define TOUCH_AXIS_LEFTX 0
#define TOUCH_AXIS_LEFTY 1
#define TOUCH_AXIS_RIGHTX 2
#define TOUCH_AXIS_RIGHTY 3
#define TOUCH_AXIS_LTRIG 4
#define TOUCH_AXIS_RTRIG 5

#define TOUCH_AXIS_MAX 32767
#define TOUCH_AXIS_MIN (-32768)

/* SDL_GamepadButton order; the glue asserts that these equal SDL's. */
#define TOUCH_BTN_SOUTH 0
#define TOUCH_BTN_EAST 1
#define TOUCH_BTN_WEST 2
#define TOUCH_BTN_NORTH 3
#define TOUCH_BTN_BACK 4
#define TOUCH_BTN_START 6
#define TOUCH_BTN_LEFT_SHOULDER 9
#define TOUCH_BTN_DPAD_UP 11
#define TOUCH_BTN_DPAD_DOWN 12
#define TOUCH_BTN_DPAD_LEFT 13
#define TOUCH_BTN_DPAD_RIGHT 14
#define TOUCH_BTN_MISC1 15
#define TOUCH_NUM_BUTTONS 16

/* The scale is held to this range. */
#define TOUCH_SCALE_MIN 0.5f
#define TOUCH_SCALE_MAX 2.0f

typedef struct
{
	float x, y, w, h;
} touch_rect_t;

typedef enum
{
	TZ_MOVE,	/* floating stick, left axes */
	TZ_LOOK,	/* floating stick, right axes */
	TZ_FIRE,	/* right trigger */
	TZ_JUMP,	/* south */
	TZ_CROUCH,	/* east */
	TZ_NEXTWEAP,	/* north */
	TZ_PREVWEAP,	/* left shoulder */
	TZ_USE,		/* west */
	TZ_INVEN,	/* back, the view button */
	TZ_HELP,	/* dpad up */
	TZ_MENU,	/* start */
	TZ_CONSOLE,	/* misc1, in both modes */
	TZ_COUNT,	/* the zones of the game mode */

	/* The menu mode (TASK151): a d-pad, OK and Back on the same pad, and the console button. */
	TZM_UP = TZ_COUNT,	/* dpad up */
	TZM_DOWN,		/* dpad down */
	TZM_LEFT,		/* dpad left */
	TZM_RIGHT,		/* dpad right */
	TZM_OK,			/* south */
	TZM_BACK,		/* east */
	TZ_ALL
} touch_zone_t;

typedef struct
{
	touch_rect_t zone[TZ_ALL];
	touch_rect_t safe;	/* the safe rectangle it was made from */
	float radius;	/* the stick radius, points */
} touch_layout_t;

typedef struct
{
	int active;
	uint64_t id;
	int zone;
	int off;	/* a button finger that slid off its button */
	float ox, oy;	/* where it went down */
	float x, y;	/* where it is */
} touch_finger_t;

/* A finger that may become a tap (Touch_Tapped). */
typedef struct
{
	int active;
	uint64_t id;
	float x, y;	/* where it went down */
} touch_press_t;

typedef struct
{
	touch_layout_t layout;
	touch_finger_t finger[TOUCH_MAX_FINGERS];
	touch_press_t press[TOUCH_MAX_FINGERS];
	unsigned page;	/* the page the presses are on (Touch_SetPage) */
	unsigned pressed_on[TOUCH_NUM_BUTTONS];	/* the page each button was last pressed on (Touch_PressedOn) */
	int menu;	/* the menu mode: a menu, the console or a message is up */
	int hidden;	/* the controls are not shown (Touch_SetShown) */
	int menus_only;	/* the controls are switched off (Touch_SetOn) */
	int inven;	/* the game has the inventory open (Touch_SetInven) */
} touch_t;

/*
 * The zones for a safe rectangle; scale is held to [0.5, 2], swap mirrors
 * them. A rectangle taller than it is wide gets the portrait layout, any
 * other (a square one too) the landscape one.
 */
void Touch_MakeLayout(touch_layout_t *l, touch_rect_t safe, float scale, int swap);

/* No finger followed. */
void Touch_Reset(touch_t *t);

/*
 * Touch_MakeLayout for the state. A change between portrait and landscape
 * lets every finger go: it must lift before it acts again. Any other
 * change keeps the fingers.
 */
void Touch_SetLayout(touch_t *t, touch_rect_t safe, float scale, int swap);
void Touch_Down(touch_t *t, uint64_t id, float x, float y);
void Touch_Motion(touch_t *t, uint64_t id, float x, float y);

/* A finger lifted, or the system took it away: the same. */
void Touch_Up(touch_t *t, uint64_t id);

/* The state now: axes (TOUCH_NUM_AXES) and the pressed buttons as a bit mask. */
void Touch_Output(const touch_t *t, int *axes, uint32_t *buttons);

/*
 * The mode: 0 is the game, 1 a menu, the console or a message. A
 * change lets every finger go.
 */
void Touch_SetMode(touch_t *t, int menu);

/*
 * A tap in the menu mode (TASK358): a finger that goes down on no control,
 * nor between the four keys of the pad (FIX505), never gets further than
 * TOUCH_TAP_SLOP points from that place, and lifts, however long that takes.
 * Touch_Tapped is asked for the finger that lifts, before Touch_Up, and gives
 * the place where it went down, in points; for a finger the system took away
 * it is not asked. What lets every finger go (above and below) leaves no tap,
 * nor does a safe rectangle that changed meanwhile, since the picture moved
 * under the finger.
 */
#define TOUCH_TAP_SLOP 10.0f
int Touch_Tapped(const touch_t *t, uint64_t id, float *x, float *y);

/*
 * The page on the screen, a number that is another one when a tap would mean
 * something else, or the pad is another one than was drawn (M_PageNumber).
 * A change leaves no tap of a finger that is down, and holds on to the
 * controls that are pressed.
 */
void Touch_SetPage(touch_t *t, unsigned page);

/*
 * Whether a button (TOUCH_BTN_*) was last pressed on this page. The event of
 * a press reaches the menu a turn of IN_Update later than the finger does: it
 * is no answer to a page that came in between (FIX505). Where the answer is
 * no, M_UnseenPress lets Back through, but for one that would end a run of
 * the upscaler, unless the loading picture is over the menu.
 */
int Touch_PressedOn(const touch_t *t, int button, unsigned page);

/*
 * Whether the game has the inventory open (TASK364). While it has, the
 * previous and the next weapon's button move the selection in its list
 * instead, up (d-pad left, invprev) and down (d-pad right, invnext); no
 * zone moves. A change lets go of a finger on one of those two, which must
 * lift before it acts again, and of no other.
 */
void Touch_SetInven(touch_t *t, int open);

/*
 * Shows or hides the controls (Touch_Shown). Hiding lets every finger go,
 * and a finger that goes down while they are hidden is not followed: when
 * they are shown again it presses nothing until it is lifted.
 */
void Touch_SetShown(touch_t *t, int shown);

/*
 * The switch, in_touch (TASK335). Off leaves what the menus need, so that
 * a person with no other input can turn it on again: the Menu button in the
 * game, which then opens the menu under any layout too (IN_TouchMenuKey,
 * input.h), and the whole menu mode. A change lets every finger go.
 */
void Touch_SetOn(touch_t *t, int on);

/*
 * The value the game keeps for a stick axis (what IN_Update stored from the
 * virtual pad). While the touch controls are the pad in use and no finger
 * holds the axis (touch_axis is 0), it is 0: IN_Update drops the return to
 * rest in a menu, the console, a message or a pause, and nothing would send
 * another. A physical pad in use (in_use 0) keeps its own value.
 */
int Touch_StickKept(int in_use, int touch_axis, int kept);

/* What the overlay draws: a rectangle, its label, whether it is held. */
typedef enum
{
	TD_BUTTON,	/* an outline, a label */
	TD_RING,	/* a stick's ring, no label */
	TD_KNOB		/* a stick's knob, a small filled square */
} touch_draw_kind_t;

typedef struct
{
	touch_rect_t r;
	const char *label;	/* NULL for a ring or a knob */
	int pressed;
	int kind;
} touch_draw_t;

#define TOUCH_MAX_DRAW 16

/*
 * The overlay of the mode now, at most max entries, the count back. None
 * while the controls are hidden, or without a layout. Every rectangle lies
 * inside the safe rectangle.
 */
int Touch_Drawables(const touch_t *t, touch_draw_t *out, int max);

/*
 * The largest whole scale, up to max_scale, at which the label (8 pixels
 * a character) fits in w_px pixels; 0 when it does not fit even once.
 */
int Touch_LabelScale(const char *label, float w_px, int max_scale);

/*
 * A rectangle r in window points to viddef pixels (FIX210, FIX293), so that
 * the overlay is drawn over the zone a finger hits. safe is the window's
 * safe rectangle in points (SDL's), density the pixels a point, pw by ph
 * the window in pixels and vw by vh viddef. The frame is placed as ref_metal
 * places it, by the one rule both include (refresh/metal/common/
 * rm_safe_area.h): 1:1, on the bottom-left corner of the safe rectangle
 * (the window less its insets, each edge rounded to the nearest pixel) and
 * cropped to it, never scaled, whatever size viddef is. So a point x is
 * x * density less the rectangle's left edge, and y likewise from the
 * frame's top row as the renderer shows it. An empty rectangle when the
 * density or a size is not above 0, or the frame has no overlap with the
 * window.
 *
 * Precondition (TASK309, AR-12): this holds only where ref_metal placed the
 * picture under the overlay. The callers are on iOS (the touch controls,
 * Touch_Supported) and visionOS (the menu pointer), and the Makefile's iOS
 * block, which makes both, sets override STATIC_RENDERER := metal. No build
 * error checks it; tests/check-ios.sh expects ref_metal's object. A build of
 * either with another renderer must place by its rule.
 */
touch_rect_t Touch_ToViddef(touch_rect_t r, touch_rect_t safe, float density, int pw, int ph, int vw, int vh);

/*
 * The safe rectangle the overlay is placed by, in points: safe, or, when it
 * is empty, the whole window of pw by ph pixels, which Touch_ToViddef meets
 * with no inset, as the renderer does (FIX399). A guard: the vendored SDL
 * answers the whole window when it has no safe rectangle
 * (third_party/SDL3/src/video/SDL_video.c:4364-4380). pw / density is not
 * always the window's whole points w by h, which are taken only when there is
 * no density or no size in pixels.
 */
touch_rect_t Touch_SafeRect(touch_rect_t safe, float density, int pw, int ph, int w, int h);

/* The touch layer exists on this platform (iOS): elsewhere in_touch does nothing. */
int Touch_Supported(void);

/*
 * Whether a default gamepad binding is made: only on a start without a
 * config.cfg, and never over a key that is bound.
 */
int Touch_WantBind(int have_config, int bound);

/*
 * Whether the on-screen keyboard is wanted: typing in the console or a
 * chat message, or a menu with a text field under its cursor.
 */
int Touch_WantText(int console_or_message, int menu_open, int menu_field);

/*
 * What to do with text input: want is whether it is wanted, applied what
 * was last asked of the system (-1 nothing yet), active what the system
 * says now. 1 start it, 0 stop it, -1 leave it. A keyboard the system
 * hid while it is wanted is started again, at most TOUCH_TEXT_ASKS times
 * in a row (asks counts them, the caller keeps it between frames, a
 * change or a system that agrees sets it back to 0).
 */
#define TOUCH_TEXT_ASKS 3
int Touch_TextInput(int want, int applied, int active, int *asks);

/*
 * Whether the on-screen controls are shown (TASK330): drawn, and a finger
 * presses them. They are while touch is the only input. on: the switch
 * (Touch_SetOn says what is left when it is off). pad_used: the
 * touch pad is the controller the engine uses, no physical one;
 * pad_coming: a physical one was connected and takes over in a moment;
 * keyboard: a hardware keyboard is connected; in_menu: a menu is up, where
 * a keyboard leaves them, so that the menus can still be touched, but not
 * when they are switched off: the keyboard works the menu. What counts is
 * what is connected, never what was used last.
 */
int Touch_Shown(int on, int pad_used, int pad_coming, int keyboard, int in_menu);

/*
 * A hardware keyboard on iOS (TASK278). A key counts as a hardware one
 * when its event names a keyboard and the window has the focus: the
 * on-screen keyboard's keys, and the releases SDL makes up when the focus
 * or the keyboard goes, name none.
 */

/* The Command key tapped alone stands in for Esc on a keyboard without one. */
#define TOUCH_TAP_MS 500

typedef struct
{
	int held;	/* a Command press was taken, its release is too */
	int armed;	/* nothing so far says that press is not a tap */
	uint64_t ms;	/* when it went down */
} touch_tap_t;

typedef enum
{
	TOUCH_TAP_PASS,	/* not ours: the key goes on as ever */
	TOUCH_TAP_TAKE,	/* ours: the key goes no further */
	TOUCH_TAP_ESCAPE	/* ours, and the tap is complete: press Esc */
} touch_tap_result_t;

/*
 * A key event: command whether it is the Command key, bound whether the
 * player has bound that key (then it is never taken), ms the event's time.
 */
touch_tap_result_t Touch_CommandTap(touch_tap_t *t, int supported, int command, int hardware,
		int down, int bound, uint64_t ms);

#endif
