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
 * The gamepads that come and go (FIX331): which one is in use, with the
 * touch controls there as on iPhone and iPad, and without them. sdl3.c
 * needs SDL, so its part is cut out (pad_plug.inc, Makefile) and the SDL
 * here is a list of joysticks:
 *
 * - it lists the physical ones first and the touch pad last, as SDL's
 *   drivers are ordered, and tells of each one with an ADDED event at the
 *   next frame, those that were there at the start too;
 * - a removed one is off the list before its REMOVED event.
 *
 * =======================================================================
 */

#include <stdarg.h>
#include <stdbool.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/input/header/touch.h"

typedef uint32_t SDL_JoystickID;
typedef struct { SDL_JoystickID id; const char *name; bool gamepad, in_db, shut; } tp_pad_t;    /* shut: does not open */
typedef tp_pad_t SDL_Joystick;
typedef tp_pad_t SDL_Gamepad;
typedef tp_pad_t SDL_Haptic;
typedef struct { int n; } SDL_GUID;

#define TP_MAX 8

static tp_pad_t tp_all[32];     /* one for each id that was given out, so a pointer to a removed one stays good */
static int tp_ids;
static SDL_JoystickID tp_list[TP_MAX], tp_events[TP_MAX];
static int tp_num, tp_num_events, tp_inits, tp_kept;
static qboolean tp_db;          /* there is a gamecontrollerdb.txt */
static char tp_said[4096];
static cvar_t tp_initjoy;       /* in_initjoy and "paused": the engine's own are other tests' */
static float tp_paused;
static cvar_t tp_in_touch;      /* 1, as on iPhone and iPad */
static cvar_t *const in_touch = &tp_in_touch;
static touch_t touch;

static SDL_JoystickID touch_joy_id;
static qboolean tp_touch_in_use;
#define touch_in_use tp_touch_in_use     /* the client's own is another object's */
static SDL_Gamepad *controller;
static SDL_Haptic *joystick_haptic;
static qboolean show_gamepad, show_gyro, show_haptic, gyro_active, gyro_enabled;
static int joystick_left_x, joystick_left_y, joystick_right_x, joystick_right_y;
static int joy_active_layout;

enum { LAYOUT_NONE };
typedef enum { REASON_NONE, REASON_CONTROLLERINIT, REASON_GYROCALIBRATION } updates_countdown_reasons;

static void
tp_printf(const char *fmt, ...)
{
	const size_t used = strlen(tp_said);
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(tp_said + used, sizeof(tp_said) - used, fmt, ap);
	va_end(ap);
}

static tp_pad_t *
tp_of(SDL_JoystickID id)
{
	for (int i = 0; i < tp_num; i++)
	{
		if (tp_list[i] == id)
		{
			return &tp_all[id];
		}
	}

	return NULL;
}

static tp_pad_t *
tp_open(SDL_JoystickID id)
{
	return tp_of(id) && !tp_of(id)->shut ? tp_of(id) : NULL;
}

static SDL_JoystickID *
tp_GetJoysticks(int *n)
{
	SDL_JoystickID *l = malloc(sizeof(tp_list) + sizeof(*l));

	memcpy(l, tp_list, sizeof(tp_list));
	*n = tp_num;
	tp_inits++;
	tp_kept++;
	return l;
}

static void
tp_free(void *p)
{
	tp_kept -= p != NULL;
	free(p);
}

static bool
tp_IsGamepad(SDL_JoystickID id)
{
	return tp_of(id) && tp_of(id)->gamepad;
}

static const char *
tp_NextRawPath(const char *last)
{
	return tp_db && !last ? "somewhere" : NULL;
}

static int
tp_AddMappings(void)
{
	int n = 0;

	for (int i = 1; i <= tp_ids; i++)
	{
		n += tp_all[i].in_db;
		tp_all[i].gamepad |= tp_all[i].in_db;
	}

	return n;
}

static cvar_t *
tp_Cvar_Get(const char *name)
{
	T_EQ_STR(name, "in_initjoy");
	return &tp_initjoy;
}

static void
tp_Cvar_SetValue(const char *name, float value)
{
	T_EQ_STR(name, "paused");
	tp_paused = value;
}

static void tp_nothing(void) {}

#define Com_Printf tp_printf
#define Com_DPrintf(...) ((void)0)
#define Cvar_Get(name, value, flags) tp_Cvar_Get(name)
#define Cvar_SetValue tp_Cvar_SetValue
#define FS_GetNextRawPath tp_NextRawPath
#define SDL_INIT_GAMEPAD 1
#define SDL_INIT_HAPTIC 2
#define SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN ""
#define SDL_WasInit(what) (what)
#define SDL_Init(what) true
#define SDL_GetError() ""
#define SDL_GetJoysticks tp_GetJoysticks
#define SDL_free tp_free
#define SDL_IsGamepad tp_IsGamepad
#define SDL_AddGamepadMappingsFromFile(file) tp_AddMappings()
#define SDL_OpenJoystick tp_of
#define SDL_CloseJoystick(j) ((void)(j))
#define SDL_GetJoystickName(j) ((j)->name)
#define SDL_GetJoystickNameForID(id) (tp_of(id) ? tp_of(id)->name : NULL)
#define SDL_GetJoystickGUIDForID(id) ((SDL_GUID){(int)(id)})
#define SDL_GUIDToString(g, to, size) snprintf(to, size, "%d", (g).n)
#define SDL_OpenGamepad tp_open
#define SDL_CloseGamepad(c) ((void)(c))
#define SDL_GetGamepadName(c) ((c)->name)
#define SDL_GetGamepadJoystick(c) (c)
#define SDL_GetJoystickID(j) ((j)->id)
#define SDL_OpenHapticFromMouse() NULL
#define SDL_OpenHapticFromJoystick(j) NULL
#define SDL_CloseHaptic(h) ((void)(h))
#define SDL_GetGamepadProperties(c) (c)
#define SDL_GetBooleanProperty(p, name, or) (or)
#define IN_Joy_IMU_Treatment(j, name, id) ((void)0)
#define IN_GameController_Verify_Init_Complete() (show_gamepad)
#define IN_Haptic_Prepare tp_nothing
#define IN_Haptic_Effects_Shutdown tp_nothing
#define IN_Gyro_and_LED_Enabling tp_nothing
#define IN_GamepadLabels_Changed tp_nothing
#define IN_GamepadConfirm_Changed tp_nothing
#define IN_GamepadTrigger_Changed tp_nothing
#define IN_InitGyro tp_nothing
#define IsCalibrationZero() false
#define Key_PadAutoBind(physical) ((void)(physical))
static void IN_Controller_Shutdown(qboolean notify_user);
#include "pad_plug.inc"
#undef Com_Printf
#undef Com_DPrintf
#undef Cvar_Get
#undef Cvar_SetValue

/* a physical one goes before the touch pad, which is the last of SDL's drivers here */
static SDL_JoystickID
tp_plug(const char *name, bool gamepad)
{
	const SDL_JoystickID id = ++tp_ids;
	int at = tp_num;

	T_CHECK(tp_num < TP_MAX && tp_num_events < TP_MAX && id < ARRLEN(tp_all));
	tp_all[id] = (tp_pad_t){id, name, gamepad, false, false};

	if (at && tp_list[at - 1] == touch_joy_id)
	{
		tp_list[at] = tp_list[at - 1];
		at--;
	}

	tp_list[at] = id;
	tp_num++;
	tp_events[tp_num_events++] = id;
	return id;
}

static void
tp_unplug(SDL_JoystickID id)
{
	int n = 0;

	for (int i = 0; i < tp_num; i++)
	{
		if (tp_list[i] != id)
		{
			tp_list[n++] = tp_list[i];
		}
	}

	tp_num = n;
	IN_PadRemoved(id);
}

static int
tp_hidden(void)
{
	return touch.hidden;
}

/* IN_Update's part, n times, and a drawn frame's question whether the touch controls are shown */
static void
tp_frames(int n)
{
	while (n--)
	{
		for (int i = 0; i < tp_num_events; i++)
		{
			IN_PadAdded(tp_events[i]);
		}

		tp_num_events = 0;

		if (updates_countdown && !--updates_countdown)
		{
			T_EQ_INT(countdown_reason, REASON_CONTROLLERINIT);
			IN_PadCountdownEnds();
		}

		IN_TouchShown();
	}
}

/* the program starts; pads that are there by then have been plugged in after tp_reset */
static void
tp_reset(void)
{
	static qboolean kept;
	static unsigned short int countdown;

	/* what the file starts with */
	if (!kept)
	{
		kept = true;
		countdown = updates_countdown;
		T_CHECK(first_init && !pad_waits && countdown_reason == REASON_CONTROLLERINIT);
		T_EQ_INT(countdown, 30);
	}

	SDL_free(pads_seen);
	pads_seen = NULL;
	first_init = true;
	pad_waits = tp_db = false;
	updates_countdown = countdown;
	countdown_reason = REASON_CONTROLLERINIT;
	controller = NULL;
	show_gamepad = touch_in_use = false;
	touch_joy_id = 0;
	num_pads_seen = tp_num = tp_num_events = tp_ids = tp_inits = tp_kept = 0;
	tp_said[0] = 0;
	tp_paused = 0;
	tp_initjoy.value = tp_in_touch.value = 1;
	Touch_Reset(&touch);
}

/* IN_Init: the touch pad where there is a touch screen, then the first look */
static void
tp_start(qboolean touch)
{
	if (touch)
	{
		touch_joy_id = tp_plug("Touch controls", true);
	}

	IN_Controller_Init(false);
}

/* PAD is the one in use, 0 for none */
#define TP_USES(PAD) \
	do { T_EQ_INT(controller ? controller->id : 0, PAD); \
		T_EQ_INT(touch_in_use, touch_joy_id && (PAD) == touch_joy_id); } while (0)

static int
tp_says(const char *what)
{
	const int says = strstr(tp_said, what) != NULL;

	tp_said[0] = 0;
	return says;
}

/* a gamepad there before the start is in use at once, and no second look is taken for the events that tell of it */
TEST(padplug_there_before_the_start)
{
	for (int touch = 0; touch < 2; touch++)
	{
		SDL_JoystickID pad;

		tp_reset();
		pad = tp_plug("DualSense", true);
		tp_start(touch);
		TP_USES(pad);
		T_EQ_INT(tp_says("Gamepad in use: 'DualSense', the touch controls are idle."), touch);
		tp_frames(500);
		TP_USES(pad);
		T_EQ_INT(tp_inits, 1);
		T_CHECK(!first_init && !tp_says("Controller connected"));
	}
}

/* FIX331: SDL tells of it in any frame of the start's countdown, or after it: in use 100 frames later, the
   countdown's own frame counted */
TEST(padplug_connected_after_the_start)
{
	for (int touch = 0; touch < 2; touch++)
	{
		for (int at = 0; at < 40; at++)
		{
			SDL_JoystickID pad;

			tp_reset();
			tp_start(touch);
			T_EQ_INT(tp_says("No controller is connected, only the touch controls are there."), touch);
			tp_frames(at);
			TP_USES(touch_joy_id);
			IN_TouchShown();
			T_EQ_INT(tp_hidden(), !touch);
			pad = tp_plug("DualSense", true);
			tp_frames(1);
			T_CHECK(tp_says("Controller connected: 'DualSense'"));
			T_CHECK(tp_hidden());   /* at once, while the touch pad is still open */
			tp_frames(98);
			T_CHECK(tp_hidden());
			TP_USES(touch_joy_id);
			tp_frames(1);
			TP_USES(pad);
			T_CHECK(tp_hidden() && !pad_waits && !first_init);
			T_EQ_INT(tp_says("Gamepad in use: 'DualSense', the touch controls are idle."), touch);
			tp_frames(500);
			T_EQ_INT(tp_inits, 2);
			T_EQ_INT(tp_kept, 1);   /* the list of the last look, and no other */
		}
	}
}

/* turned off and on, at the start and later, twice: the game pauses, the touch controls are back at once */
TEST(padplug_turned_off_and_on_again)
{
	for (int touch = 0; touch < 2; touch++)
	{
		for (int at = 0; at < 200; at += 20)
		{
			SDL_JoystickID pad;

			tp_reset();
			pad = tp_plug("DualSense", true);
			tp_start(touch);

			for (int again = 0; again < 2; again++)
			{
				tp_frames(at);
				TP_USES(pad);
				tp_unplug(pad);
				TP_USES(touch_joy_id);
				T_EQ_INT((int)tp_paused, 1);
				T_EQ_INT(tp_says("Gamepad in use: 'Touch controls'"), touch);
				tp_paused = 0;
				tp_frames(at);
				TP_USES(touch_joy_id);
				IN_TouchShown();
				T_EQ_INT(tp_hidden(), !touch);
				pad = tp_plug("DualSense", true);
				tp_frames(100);
				TP_USES(pad);
				T_CHECK(tp_hidden());
			}
		}
	}
}

/* gone again before the countdown has ended: the touch controls stay in use, and nothing waits */
TEST(padplug_gone_before_it_was_in_use)
{
	for (int at = 0; at < 40; at++)
	{
		SDL_JoystickID pad;

		tp_reset();
		tp_start(true);
		tp_frames(at);
		pad = tp_plug("DualSense", true);
		tp_frames(50);
		tp_unplug(pad);
		tp_frames(100);
		TP_USES(touch_joy_id);
		T_CHECK(!tp_hidden() && !pad_waits);
	}
}

/* two: the first keeps its place and is not opened anew, the second takes over when it goes, and the touch controls come when both are off */
TEST(padplug_two_gamepads)
{
	for (int touch = 0; touch < 2; touch++)
	{
		for (int there = 0; there < 3; there++)
		{
			SDL_JoystickID one = 0, two = 0;
			int inits;

			tp_reset();
			one = there > 0 ? tp_plug("DualSense", true) : 0;
			two = there > 1 ? tp_plug("Xbox", true) : 0;
			tp_start(touch);
			one = one ? one : tp_plug("DualSense", true);
			tp_frames(200);
			TP_USES(one);
			inits = tp_inits;
			two = two ? two : tp_plug("Xbox", true);
			tp_frames(200);
			TP_USES(one);
			T_EQ_INT(tp_inits, inits);
			tp_unplug(one);
			TP_USES(two);
			tp_unplug(two);
			TP_USES(touch_joy_id);
		}
	}
}

/* in_initjoy counts the touch pad too, and never takes it while a gamepad is there, one that only
   gamecontrollerdb.txt knows included */
TEST(padplug_never_the_touch_pad_beside_a_gamepad)
{
	for (int db = 0; db < 2; db++)
	{
		SDL_JoystickID pad;

		tp_reset();
		tp_db = db;
		tp_initjoy.value = 2;
		pad = tp_plug("Some pad", !db);
		tp_all[pad].in_db = db;
		tp_start(true);
		TP_USES(pad);
	}
}

/* a joystick that is no gamepad: looked at once at the start, as before, and the touch controls stay in use */
TEST(padplug_a_joystick_that_is_no_gamepad)
{
	for (int touch = 0; touch < 2; touch++)
	{
		tp_reset();
		tp_plug("Flight stick", false);
		tp_start(touch);
		T_CHECK(tp_says("To identify joystick as Gamepad"));
		tp_frames(1);
		T_EQ_INT(tp_hidden(), !touch);
		tp_frames(500);
		TP_USES(touch_joy_id);
		T_EQ_INT(tp_inits, 1);
	}
}

/* later in the game every ADDED event has a second look, also for one that a look has seen: the first gamepad goes in
   the update that brings the second, which does not open yet */
TEST(padplug_one_that_did_not_open_is_tried_again)
{
	for (int touch = 0; touch < 2; touch++)
	{
		SDL_JoystickID one, two;

		tp_reset();
		one = tp_plug("DualSense", true);
		tp_start(touch);
		tp_frames(200);
		two = tp_plug("Xbox", true);
		tp_all[two].shut = true;
		tp_unplug(one);
		T_CHECK(IN_PadSeen(two));
		tp_frames(50);
		tp_all[two].shut = false;
		tp_frames(50);
		TP_USES(two);
	}
}

/* a name is the device's: no control character of it reaches the console, so none begins a line */
TEST(padplug_a_name_with_control_characters)
{
	static const char *const names[] = {
		"Pad\nGamepad in use: 'other'", "Pad\rother", "Pad\001other", "Pad\033[2Jother", "Pad\177other",
		"Pad\302\205other", "Pad\302\237other", "Pad\302"
	};

	for (int i = 0; i < ARRLEN(names); i++)
	{
		for (int gamepad = 0; gamepad < 2; gamepad++)
		{
			tp_reset();
			tp_start(true);
			tp_frames(1);
			tp_plug(names[i], gamepad);
			tp_frames(100);
			T_CHECK(strstr(tp_said, "\nController connected: 'Pad'\n") != NULL);
			T_CHECK(strstr(tp_said, "\nTrying joystick 1, 'Pad'\n") != NULL);
			T_CHECK(strstr(tp_said, gamepad ? "\nGamepad in use: 'Pad', " : ",Pad,leftx:a0,") != NULL);
			T_CHECK(strstr(tp_said, "other") == NULL);
		}
	}

	T_EQ_STR(IN_PadName("Pro Controller \302\256 \303\251"), "Pro Controller \302\256 \303\251");
	T_EQ_STR(IN_PadName(NULL), "");
}

/* FIX552: the name's field in the example for a joystick of that name that SDL does not know. The example has to be
   one value in quotes, whose second field that is, in the seven bits of each byte that condump writes. */
static const char *
tp_example(const char *name)
{
	static const char start[] = "\nSDL_GAMECONTROLLERCONFIG='1,";
	static const char end[] = ",leftx:a0,lefty:a1,rightx:a2,righty:a3,back:b1,...'\n";
	static char field[256];
	char *shown;
	size_t n;

	tp_reset();
	tp_plug(name, false);
	tp_start(false);
	shown = strstr(tp_said, start);
	T_REQUIRE(shown != NULL);
	shown += strlen(start);

	for (char *c = shown; *c; c++)
	{
		*c &= 0x7f;
	}

	n = strcspn(shown, ",:'\"\\\n");
	T_CHECK(!strncmp(shown + n, end, strlen(end)));
	snprintf(field, sizeof(field), "%.*s", (int)n, shown);
	return field;
}

/* any printable character and any byte above ASCII in the name, first, last and between */
TEST(padplug_the_example_is_one_quoted_value)
{
	for (int c = ' '; c <= 0xff; c++)
	{
		const char name[] = {(char)c, 'P', 'a', 'd', ' ', (char)c, '2', (char)c, 0};
		const char *field = tp_example(name);

		if (c < 0x7f)
		{
			char trying[64];

			/* the other line has the device's own */
			snprintf(trying, sizeof(trying), "\nTrying joystick 1, '%s'\n", name);
			T_CHECK(strstr(tp_said, trying) != NULL);

			if (isalnum(c) || c == ' ')
			{
				T_EQ_STR(field, name);
			}
		}
	}

	T_EQ_STR(tp_example("Contr\303\264leur \302\247\303\247"), "Contr  leur     ");
}

/* a name longer than the 127 bytes that are shown, with a comma and a quote before, at and behind the cut */
TEST(padplug_the_example_of_a_long_name)
{
	char name[201];

	for (int at = 120; at < 200; at++)
	{
		memset(name, 'a', sizeof(name) - 1);
		name[sizeof(name) - 1] = 0;
		T_CHECK(strlen(tp_example(name)) == 127 && !strncmp(tp_example(name), name, 127));
		name[at - 1] = ',';
		name[at] = '\'';
		T_EQ_INT(strlen(tp_example(name)), 127);
	}
}

/* SDL has no name for it: a slot in Steam's file of virtual gamepads that gives none */
TEST(padplug_a_joystick_without_a_name)
{
	tp_reset();
	tp_plug(NULL, false);
	tp_start(false);
	T_CHECK(strstr(tp_said, "\nTrying joystick 1, ''\n") != NULL);
	T_CHECK(tp_says("='1,,leftx:a0,"));
}
