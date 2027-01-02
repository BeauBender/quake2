/*
 * Copyright (C) 2010 Yamagi Burmeister
 * Copyright (C) 1997-2005 Id Software, Inc.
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
 * Joystick reading and deadzone handling is based on:
 * http://joshsutphin.com/2013/04/12/doing-thumbstick-dead-zones-right.html
 * ...and implementation is partially based on code from:
 * - http://quakespasm.sourceforge.net
 * - https://github.com/Minimuino/thumbstick-deadzones
 *
 * Flick Stick handling is based on:
 * http://gyrowiki.jibbsmart.com/blog:good-gyro-controls-part-2:the-flick-stick
 *
 * =======================================================================
 *
 * This is the Quake II input system backend, implemented with SDL.
 *
 * =======================================================================
 */

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "SDL3/SDL_gamepad.h"
#include "SDL3/SDL_properties.h"
#include "SDL3/SDL_stdinc.h"
#include "header/input.h"
#include "header/gyro.h"
#include "header/keylog.h"
#include "header/padmap.h"
#include "header/touch.h"
#include "../header/keyboard.h"
#include "../header/client.h"
#include "../refresh/metal/common/rm_safe_window.h"

// ----

// Maximal mouse move per frame
#define MOUSE_MAX 3000

// Minimal mouse move per frame
#define MOUSE_MIN 40

// ----

typedef enum
{
	LAYOUT_NONE = -1,
	LAYOUT_DEFAULT,
	LAYOUT_SOUTHPAW,
	LAYOUT_LEGACY,
	LAYOUT_LEGACY_SOUTHPAW,
	LAYOUT_FLICK_STICK,
	LAYOUT_FLICK_STICK_SOUTHPAW
} sticklayout_t;

typedef struct
{
	float x;
	float y;
} thumbstick_t;

typedef struct
{
	thumbstick_t left;
	thumbstick_t right;
	float *forwardmove;
	float *sidemove;
	float *yaw;
	float *pitch;
	float extra_scale;
	qboolean extra_active;
} joystate_t;

typedef enum
{
	REASON_NONE,
	REASON_CONTROLLERINIT,
	REASON_GYROCALIBRATION
} updates_countdown_reasons;

// ----

// These are used to communicate the events collected by
// IN_Update() called at the beginning of a frame to the
// actual movement functions called at a later time.
static float mouse_x, mouse_y;
static int joystick_left_x, joystick_left_y, joystick_right_x, joystick_right_y;
static qboolean mlooking;

// The last time input events were processed.
// Used throughout the client.
int sys_frame_time;

// the joystick altselector that turns K_BTN_X into K_BTN_X_ALT
// is pressed
qboolean joy_altselector_pressed = false;

// Gamepad labels' style (Xbox, Playstation, etc.) in use, normally set after detection
gamepad_labels_t joy_current_lbls = LBL_SDL;

// Using japanese style for confirm & cancel buttons on gamepad
qboolean japanese_confirm = false;

// Console Variables
cvar_t *freelook;
cvar_t *lookstrafe;
cvar_t *m_forward;
cvar_t *m_pitch;
cvar_t *m_side;
cvar_t *m_up;
cvar_t *m_yaw;
static cvar_t *sensitivity;

static cvar_t *exponential_speedup;
static cvar_t *in_grab;
static cvar_t *m_filter;
static cvar_t *windowed_pauseonfocuslost;
static cvar_t *windowed_mouse;
static cvar_t *haptic_feedback_filter;
static cvar_t *s_muteonfocusloss;

// ----

typedef struct haptic_effects_cache {
	int effect_volume;
	int effect_duration;
	int effect_delay;
	int effect_attack;
	int effect_fade;
	int effect_id;
	int effect_x;
	int effect_y;
	int effect_z;
} haptic_effects_cache_t;

qboolean show_gamepad = false, show_haptic = false, show_gyro = false;

static SDL_Haptic *joystick_haptic = NULL;
static SDL_Gamepad *controller = NULL;

#define HAPTIC_EFFECT_LIST_SIZE 16

static int last_haptic_volume = 0;
static int last_haptic_effect_size = HAPTIC_EFFECT_LIST_SIZE;
static int last_haptic_effect_pos = 0;
static haptic_effects_cache_t last_haptic_effect[HAPTIC_EFFECT_LIST_SIZE];

// Gamepad labels' style (Xbox, Playstation, etc.) requested by user
static cvar_t *joy_labels;

// Gamepad style for confirm and cancel buttons (traditional or japanese)
static cvar_t *joy_confirm;

// Joystick sensitivity
static cvar_t *joy_sensitivity;
static cvar_t *joy_advanced;
static cvar_t *joy_yawspeed;
cvar_t *joy_pitchspeed;
static cvar_t *joy_extra_yawspeed;
static cvar_t *joy_extra_pitchspeed;
static cvar_t *joy_ramp_time;
static cvar_t *joy_outer_threshold;
static cvar_t *joy_forwardsensitivity;
static cvar_t *joy_sidesensitivity;
static void IN_JoySensitivityChanged(void);

// Joystick's analog sticks configuration
static sticklayout_t joy_active_layout;
cvar_t *joy_layout;
static cvar_t *joy_left_expo;
static cvar_t *joy_left_snapaxis;
static cvar_t *joy_left_deadzone;
static cvar_t *joy_right_expo;
static cvar_t *joy_right_snapaxis;
static cvar_t *joy_right_deadzone;
static cvar_t *joy_flick_threshold;
static cvar_t *joy_flick_smoothed;

// Joystick's trigger threshold
static cvar_t *joy_trigger;

// Joystick haptic
static cvar_t *joy_haptic_magnitude;
static cvar_t *joy_haptic_distance;

// Gyro mode (0=off, 3=on, 1-2=uses button to enable/disable)
cvar_t *gyro_mode;

// Gyro space
static cvar_t *gyro_space;
static cvar_t *gyro_local_roll;

// Gyro sensitivity
static cvar_t *gyro_yawsensitivity;
static cvar_t *gyro_pitchsensitivity;

// Gyro tightening
static cvar_t *gyro_tightening;

// Gyro smoothing
static cvar_t *gyro_smoothing;
static cvar_t *gyro_smoothing_window;

// Gyro acceleration
static cvar_t *gyro_acceleration;
static cvar_t *gyro_accel_multiplier;
static cvar_t *gyro_accel_lower_thresh;
static cvar_t *gyro_accel_upper_thresh;

// Gyro is ready to take player inputs
static qboolean gyro_active = false;

// Controller is connected and supports gyro, gyro is not disabled, game is not
// paused, game is receiving inputs, controller is initialized and is not
// calibrating gyro.
static qboolean gyro_enabled;

// Gyro calibration
static cvar_t *gyro_calibration_a;
static cvar_t *gyro_calibration_x;
static cvar_t *gyro_calibration_y;
static cvar_t *gyro_calibration_z;

// If "SDL gyro" is not explicitly disabled, use SDL_EVENT_GAMEPAD_SENSOR_UPDATE to read gyro

#ifdef NO_SDL_GYRO // gyro can be read as a "secondary joystick" exposed by dkms-hid-nintendo
static float accel_accum[3];
static float gyro_accum[3];
static unsigned int num_accel[3];
static unsigned int num_gyro[3];
static SDL_Joystick *imu_joystick = NULL;	// gyro "joystick"
// Accelerometer values reported as 4096 digits per g.
#define IMU_JOY_ACCEL_SCALE (1.0f / 4096.0f)
#define IMU_JOY_AXIS_ACCEL_Y 1
#define IMU_JOY_AXIS_ACCEL_X 2
#define IMU_JOY_AXIS_ACCEL_Z 0
// Gyro values reported as 14247 digits per 1000 degrees/second.
#define IMU_JOY_GYRO_SCALE (float)(M_PI / (180.0 * 14.247))
#define IMU_JOY_AXIS_GYRO_PITCH 4
#define IMU_JOY_AXIS_GYRO_YAW 5
#define IMU_JOY_AXIS_GYRO_ROLL 3
#endif

// The countdown of the start: SDL_EVENT_JOYSTICK_ADDED comes then for the joysticks IN_Init has looked at, too.
static qboolean first_init = true;

// Countdown of calls to IN_Update(), needed for controller init and gyro calibration
static unsigned short int updates_countdown = 30;

// Reason for the countdown
static updates_countdown_reasons countdown_reason = REASON_CONTROLLERINIT;

// A joystick came that IN_Controller_Init has not looked at: it looks again when the countdown ends (FIX331)
static qboolean pad_waits = false;

// The joysticks that IN_Controller_Init looked at last, as SDL listed them
static SDL_JoystickID *pads_seen = NULL;
static int num_pads_seen = 0;

// Flick Stick
#define FLICK_TIME 100		// time it takes for a flick to execute, in ms
static float target_angle;	// angle to end up facing at the end of a flick
static float flick_progress = 1.0f;	// from 0.0 to 1.0
static int started_flick;	// time of flick start

// Flick Stick's rotation input samples to smooth out
#define MAX_SMOOTH_SAMPLES 8
static float flick_samples[MAX_SMOOTH_SAMPLES];
static unsigned short int front_sample = 0;

// Threshold at which a trigger press is registered, in SDL units
static int trig_thresh;

extern void CalibrationFinishedCallback(void);

/* ------------------------------------------------------------------ */

/*
 * The touch controls (TASK150): the fingers drive one virtual gamepad,
 * "Touch controls", which the controller code below opens like any
 * other, so the stick curves, the deadzones and the bindings all
 * apply. A physical gamepad is preferred over it; while one is the
 * controller in use, the touch layer is idle.
 */

SDL_COMPILE_TIME_ASSERT(touch_btn_south, TOUCH_BTN_SOUTH == SDL_GAMEPAD_BUTTON_SOUTH);
SDL_COMPILE_TIME_ASSERT(touch_btn_east, TOUCH_BTN_EAST == SDL_GAMEPAD_BUTTON_EAST);
SDL_COMPILE_TIME_ASSERT(touch_btn_west, TOUCH_BTN_WEST == SDL_GAMEPAD_BUTTON_WEST);
SDL_COMPILE_TIME_ASSERT(touch_btn_north, TOUCH_BTN_NORTH == SDL_GAMEPAD_BUTTON_NORTH);
SDL_COMPILE_TIME_ASSERT(touch_btn_back, TOUCH_BTN_BACK == SDL_GAMEPAD_BUTTON_BACK);
SDL_COMPILE_TIME_ASSERT(touch_btn_start, TOUCH_BTN_START == SDL_GAMEPAD_BUTTON_START);
SDL_COMPILE_TIME_ASSERT(touch_btn_left_shoulder, TOUCH_BTN_LEFT_SHOULDER == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
SDL_COMPILE_TIME_ASSERT(touch_btn_misc1, TOUCH_BTN_MISC1 == SDL_GAMEPAD_BUTTON_MISC1);
SDL_COMPILE_TIME_ASSERT(touch_btn_dpad_up, TOUCH_BTN_DPAD_UP == SDL_GAMEPAD_BUTTON_DPAD_UP);
SDL_COMPILE_TIME_ASSERT(touch_btn_dpad_down, TOUCH_BTN_DPAD_DOWN == SDL_GAMEPAD_BUTTON_DPAD_DOWN);
SDL_COMPILE_TIME_ASSERT(touch_btn_dpad_left, TOUCH_BTN_DPAD_LEFT == SDL_GAMEPAD_BUTTON_DPAD_LEFT);
SDL_COMPILE_TIME_ASSERT(touch_btn_dpad_right, TOUCH_BTN_DPAD_RIGHT == SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
SDL_COMPILE_TIME_ASSERT(touch_axis_lx, TOUCH_AXIS_LEFTX == SDL_GAMEPAD_AXIS_LEFTX);
SDL_COMPILE_TIME_ASSERT(touch_axis_ry, TOUCH_AXIS_RIGHTY == SDL_GAMEPAD_AXIS_RIGHTY);
SDL_COMPILE_TIME_ASSERT(touch_axis_lt, TOUCH_AXIS_LTRIG == SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
SDL_COMPILE_TIME_ASSERT(touch_axis_rt, TOUCH_AXIS_RTRIG == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);

static cvar_t *in_touch;
static cvar_t *in_touch_scale;
static cvar_t *in_touch_swap;

static touch_t touch;
static SDL_JoystickID touch_joy_id;	// the virtual joystick, 0 when not attached
static SDL_Joystick *touch_joy;		// our handle on it, to set its axes and buttons
qboolean touch_in_use;			// it is the controller in use

// What was last handed to the virtual joystick
static int touch_sent_axes[TOUCH_NUM_AXES];
static uint32_t touch_sent_buttons;
static qboolean touch_sent_valid;

/* ------------------------------------------------------------------ */

/*
 * This creepy function translates SDL keycodes into
 * the id Tech 2 engines interal representation.
 */
static int
IN_TranslateSDLtoQ2Key(unsigned int keysym)
{
	int key = 0;

	/* These must be translated */
	switch (keysym)
	{
		case SDLK_TAB:
			key = K_TAB;
			break;
		case SDLK_RETURN:
			key = K_ENTER;
			break;
		case SDLK_ESCAPE:
			key = K_ESCAPE;
			break;
		case SDLK_BACKSPACE:
			key = K_BACKSPACE;
			break;
#ifdef __APPLE__
		case SDLK_RGUI:
		case SDLK_LGUI:
			key = K_COMMAND;
			break;
#else
		case SDLK_RGUI:
		case SDLK_LGUI:
			key = K_SUPER;
			break;
#endif
		case SDLK_CAPSLOCK:
			key = K_CAPSLOCK;
			break;
		case SDLK_POWER:
			key = K_POWER;
			break;
		case SDLK_PAUSE:
			key = K_PAUSE;
			break;

		case SDLK_UP:
			key = K_UPARROW;
			break;
		case SDLK_DOWN:
			key = K_DOWNARROW;
			break;
		case SDLK_LEFT:
			key = K_LEFTARROW;
			break;
		case SDLK_RIGHT:
			key = K_RIGHTARROW;
			break;

		case SDLK_RALT:
		case SDLK_LALT:
			key = K_ALT;
			break;
		case SDLK_LCTRL:
		case SDLK_RCTRL:
			key = K_CTRL;
			break;
		case SDLK_LSHIFT:
		case SDLK_RSHIFT:
			key = K_SHIFT;
			break;
		case SDLK_INSERT:
			key = K_INS;
			break;
		case SDLK_DELETE:
			key = K_DEL;
			break;
		case SDLK_PAGEDOWN:
			key = K_PGDN;
			break;
		case SDLK_PAGEUP:
			key = K_PGUP;
			break;
		case SDLK_HOME:
			key = K_HOME;
			break;
		case SDLK_END:
			key = K_END;
			break;

		case SDLK_F1:
			key = K_F1;
			break;
		case SDLK_F2:
			key = K_F2;
			break;
		case SDLK_F3:
			key = K_F3;
			break;
		case SDLK_F4:
			key = K_F4;
			break;
		case SDLK_F5:
			key = K_F5;
			break;
		case SDLK_F6:
			key = K_F6;
			break;
		case SDLK_F7:
			key = K_F7;
			break;
		case SDLK_F8:
			key = K_F8;
			break;
		case SDLK_F9:
			key = K_F9;
			break;
		case SDLK_F10:
			key = K_F10;
			break;
		case SDLK_F11:
			key = K_F11;
			break;
		case SDLK_F12:
			key = K_F12;
			break;
		case SDLK_F13:
			key = K_F13;
			break;
		case SDLK_F14:
			key = K_F14;
			break;
		case SDLK_F15:
			key = K_F15;
			break;

		case SDLK_KP_7:
			key = K_KP_HOME;
			break;
		case SDLK_KP_8:
			key = K_KP_UPARROW;
			break;
		case SDLK_KP_9:
			key = K_KP_PGUP;
			break;
		case SDLK_KP_4:
			key = K_KP_LEFTARROW;
			break;
		case SDLK_KP_5:
			key = K_KP_5;
			break;
		case SDLK_KP_6:
			key = K_KP_RIGHTARROW;
			break;
		case SDLK_KP_1:
			key = K_KP_END;
			break;
		case SDLK_KP_2:
			key = K_KP_DOWNARROW;
			break;
		case SDLK_KP_3:
			key = K_KP_PGDN;
			break;
		case SDLK_KP_ENTER:
			key = K_KP_ENTER;
			break;
		case SDLK_KP_0:
			key = K_KP_INS;
			break;
		case SDLK_KP_PERIOD:
			key = K_KP_DEL;
			break;
		case SDLK_KP_DIVIDE:
			key = K_KP_SLASH;
			break;
		case SDLK_KP_MINUS:
			key = K_KP_MINUS;
			break;
		case SDLK_KP_PLUS:
			key = K_KP_PLUS;
			break;
		case SDLK_NUMLOCKCLEAR:
			key = K_KP_NUMLOCK;
			break;
		case SDLK_KP_MULTIPLY:
			key = K_KP_STAR;
			break;
		case SDLK_KP_EQUALS:
			key = K_KP_EQUALS;
			break;

		case SDLK_APPLICATION:
			key = K_COMPOSE;
			break;
		case SDLK_MODE:
			key = K_MODE;
			break;
		case SDLK_HELP:
			key = K_HELP;
			break;
		case SDLK_PRINTSCREEN:
			key = K_PRINT;
			break;
		case SDLK_SYSREQ:
			key = K_SYSREQ;
			break;
		case SDLK_SCROLLLOCK:
			key = K_SCROLLOCK;
			break;
		case SDLK_MENU:
			key = K_MENU;
			break;
		case SDLK_UNDO:
			key = K_UNDO;
			break;

		default:
			break;
	}

	return key;
}

static int
IN_TranslateScancodeToQ2Key(SDL_Scancode sc)
{

#define MY_SC_CASE(X) case SDL_SCANCODE_ ## X : return K_SC_ ## X;

	switch( (int)sc ) // cast to int to shut -Wswitch up
	{
		// case SDL_SCANCODE_A : return K_SC_A;
		MY_SC_CASE(A)
		MY_SC_CASE(B)
		MY_SC_CASE(C)
		MY_SC_CASE(D)
		MY_SC_CASE(E)
		MY_SC_CASE(F)
		MY_SC_CASE(G)
		MY_SC_CASE(H)
		MY_SC_CASE(I)
		MY_SC_CASE(J)
		MY_SC_CASE(K)
		MY_SC_CASE(L)
		MY_SC_CASE(M)
		MY_SC_CASE(N)
		MY_SC_CASE(O)
		MY_SC_CASE(P)
		MY_SC_CASE(Q)
		MY_SC_CASE(R)
		MY_SC_CASE(S)
		MY_SC_CASE(T)
		MY_SC_CASE(U)
		MY_SC_CASE(V)
		MY_SC_CASE(W)
		MY_SC_CASE(X)
		MY_SC_CASE(Y)
		MY_SC_CASE(Z)
		MY_SC_CASE(MINUS)
		MY_SC_CASE(EQUALS)
		MY_SC_CASE(LEFTBRACKET)
		MY_SC_CASE(RIGHTBRACKET)
		MY_SC_CASE(BACKSLASH)
		MY_SC_CASE(NONUSHASH)
		MY_SC_CASE(SEMICOLON)
		MY_SC_CASE(APOSTROPHE)
		MY_SC_CASE(GRAVE)
		MY_SC_CASE(COMMA)
		MY_SC_CASE(PERIOD)
		MY_SC_CASE(SLASH)
		MY_SC_CASE(NONUSBACKSLASH)
		MY_SC_CASE(INTERNATIONAL1)
		MY_SC_CASE(INTERNATIONAL2)
		MY_SC_CASE(INTERNATIONAL3)
		MY_SC_CASE(INTERNATIONAL4)
		MY_SC_CASE(INTERNATIONAL5)
		MY_SC_CASE(INTERNATIONAL6)
		MY_SC_CASE(INTERNATIONAL7)
		MY_SC_CASE(INTERNATIONAL8)
		MY_SC_CASE(INTERNATIONAL9)
		MY_SC_CASE(THOUSANDSSEPARATOR)
		MY_SC_CASE(DECIMALSEPARATOR)
		MY_SC_CASE(CURRENCYUNIT)
		MY_SC_CASE(CURRENCYSUBUNIT)
	}

#undef MY_SC_CASE

	return 0;
}

static void IN_Controller_Init(qboolean notify_user);
static void IN_Controller_Shutdown(qboolean notify_user);
static void IN_PadAdded(SDL_JoystickID id);
static void IN_PadRemoved(SDL_JoystickID id);
static void IN_PadCountdownEnds(void);
#ifdef YQ2_INPUT_PROBE
static void IN_Probe_Frame(void);
static int probe_nokbd;	/* FIX382: in_probe nokbd 1 hides the simulator's keyboard from the touch controls */
#endif

#if defined(__APPLE__) && (TARGET_OS_TV || (defined(TARGET_OS_VISION) && TARGET_OS_VISION && TARGET_OS_SIMULATOR))
/*
 * The tvOS simulator adds a gamepad of its own about a second after the
 * start (TASK182): a GCController named 'Gamepad' that SDL's MFi driver
 * reports as vendor 0x05ac (Apple) and product 4, its id for a controller
 * it reads through the generic input profile, with no path, and not as an
 * SDL virtual joystick. IN_Controller_Init would open it before a
 * controller that is really there. It is passed over while another
 * gamepad is present, as the touch controls are, and a gamepad added
 * while it is in use is looked at again. Alone it is still opened.
 * The visionOS simulator adds the same gamepad (TASK175 slice 2b: the
 * name, vendor, product, version and GUID of the tvOS one).
 */
#if defined(TARGET_OS_VISION) && TARGET_OS_VISION
#define IN_SIMULATOR_OS "visionOS"
#else
#define IN_SIMULATOR_OS "tvOS"
#endif

static bool
IN_IsTVSimulatorPad(SDL_JoystickID id)
{
	const char *name = SDL_GetJoystickNameForID(id);

	return id && name && !strcmp(name, "Gamepad") && !SDL_IsJoystickVirtual(id)
		&& SDL_GetJoystickVendorForID(id) == 0x05ac && SDL_GetJoystickProductForID(id) == 4;
}
#endif

/*
 * Sets the gamepad buttons' style of labels (SDL, Xbox, PS, Switch).
 * They are only visible in the gamepad binding options.
 * Traditional binding uses SDL style, no matter the gamepad.
 */
static void
IN_GamepadLabels_Changed(void)
{
	int kind = LBL_SDL;

	joy_labels->modified = false;

	if (controller)
	{
		switch (SDL_GetGamepadType(controller))
		{
			case SDL_GAMEPAD_TYPE_XBOX360:
			case SDL_GAMEPAD_TYPE_XBOXONE:
				kind = LBL_XBOX;
				break;
			case SDL_GAMEPAD_TYPE_PS3:
			case SDL_GAMEPAD_TYPE_PS4:
			case SDL_GAMEPAD_TYPE_PS5:
				kind = LBL_PLAYSTATION;
				break;
			default:
				// Getting type based on label detected by SDL3
				switch (SDL_GetGamepadButtonLabel(controller, SDL_GAMEPAD_BUTTON_SOUTH))
				{
					case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
						kind = LBL_PLAYSTATION;
						break;
					case SDL_GAMEPAD_BUTTON_LABEL_B:
						kind = LBL_SWITCH;
						break;
					default:
						break;
				}
		}
	}

	/* an unknown controller is named as an Xbox one (TASK333) */
	joy_current_lbls = (gamepad_labels_t)PadMap_LabelStyle((int)joy_labels->value,
		controller != NULL, touch_in_use, kind);
}

/*
 * Sets which gamepad button works as "confirm", and which
 * works as "cancel", in menus. The touch pad's are drawn as "OK" and
 * "Back" (Touch_Drawables) and are that whatever joy_confirm says
 * (FIX513): it is the one controller that is open while it is in use,
 * so no other one's button comes then.
 */
static void
IN_GamepadConfirm_Changed(void)
{
	const int requested = (int)joy_confirm->value;
	joy_confirm->modified = false;
	japanese_confirm = false;

	if ( !touch_in_use && ((requested < 0 && controller &&
		SDL_GetGamepadButtonLabel(controller, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_B)
		|| requested == 1) )
	{
		japanese_confirm = true;
	}
}

/*
 * Sets the threshold at which a trigger press is registered as a button
 */
static void
IN_GamepadTrigger_Changed(void)
{
	float thresh = joy_trigger->value;
	joy_trigger->modified = false;
	thresh = Q_clamp(thresh, 0.001f, 1.0f);
	trig_thresh = 32766.0f * thresh;	// max value = 32767
}

#ifdef NO_SDL_GYRO
static void
ImuJoy_AverageAccelSamples(vec3_t accel_avg)
{
	accel_avg[0] = accel_accum[0] / num_accel[0];
	accel_avg[1] = accel_accum[1] / num_accel[1];
	accel_avg[2] = accel_accum[2] / num_accel[2];
}

static void
ImuJoy_AverageGyroSamples(vec3_t gyro_avg)
{
	gyro_avg[0] = gyro_accum[0] / num_gyro[0];
	gyro_avg[1] = gyro_accum[1] / num_gyro[1];
	gyro_avg[2] = gyro_accum[2] / num_gyro[2];
}

static void
ImuJoy_ResetAccelSamples(void)
{
	memset(accel_accum, 0, sizeof(accel_accum));
	memset(num_accel, 0, sizeof(num_accel));
}

static void
ImuJoy_ResetGyroSamples(void)
{
	memset(gyro_accum, 0, sizeof(gyro_accum));
	memset(num_gyro, 0, sizeof(num_gyro));
}

static void
ImuJoy_ResetSamples(void)
{
	ImuJoy_ResetAccelSamples();
	ImuJoy_ResetGyroSamples();
}

static void
ImuJoy_PrepareSamples(void)
{
	if (num_accel[0] && num_accel[1] && num_accel[2])
	{
		vec3_t accel_data;
		ImuJoy_AverageAccelSamples(accel_data);
		ImuJoy_ResetAccelSamples();
		VectorScale(accel_data, IMU_JOY_ACCEL_SCALE, accel_data);

		// Now the data can be handled like SDL_EVENT_GAMEPAD_SENSOR_UPDATE.
		IN_GYRO_AccumulateAccelSamples(accel_data);
	}

	if (num_gyro[0] && num_gyro[1] && num_gyro[2])
	{
		vec3_t gyro_data;
		ImuJoy_AverageGyroSamples(gyro_data);
		ImuJoy_ResetGyroSamples();
		VectorScale(gyro_data, IMU_JOY_GYRO_SCALE, gyro_data);

		// Now the data can be handled like SDL_EVENT_GAMEPAD_SENSOR_UPDATE.
		IN_GYRO_AccumulateGyroSamples(gyro_data);
	}
}
#endif // NO_SDL_GYRO

static void
IN_CheckGyroModified(void)
{
	qboolean reset_needed = false;

	if (gyro_mode->modified)
	{
		gyro_active = (gyro_mode->value == 2 || gyro_mode->value == 3);
		gyro_mode->modified = false;
	}

	if (gyro_space->modified)
	{
		IN_GYRO_UpdateGyroSpace(gyro_space->value);
		gyro_space->modified = false;
		reset_needed = true;
	}

	if (gyro_local_roll->modified)
	{
		IN_GYRO_UpdateLocalRoll(gyro_local_roll->value);
		gyro_local_roll->modified = false;
	}

	if (gyro_tightening->modified)
	{
		IN_GYRO_UpdateTightening(gyro_tightening->value);
		gyro_tightening->modified = false;
	}

	if (gyro_smoothing->modified)
	{
		IN_GYRO_UpdateSmoothing(gyro_smoothing->value);
		gyro_smoothing->modified = false;
		reset_needed = true;
	}

	if (gyro_smoothing_window->modified)
	{
		IN_GYRO_UpdateSmoothingWindow(gyro_smoothing_window->value);
		gyro_smoothing_window->modified = false;
		reset_needed = true;
	}

	if (gyro_acceleration->modified)
	{
		IN_GYRO_UpdateAcceleration(gyro_acceleration->value);
		gyro_acceleration->modified = false;
	}

	if (gyro_accel_multiplier->modified)
	{
		IN_GYRO_UpdateAccelMult(gyro_accel_multiplier->value);
		gyro_accel_multiplier->modified = false;
	}

	if (gyro_accel_lower_thresh->modified || gyro_accel_upper_thresh->modified)
	{
		IN_GYRO_UpdateAccelThresh(gyro_accel_lower_thresh->value,
								  gyro_accel_upper_thresh->value);
		gyro_accel_lower_thresh->modified = false;
		gyro_accel_upper_thresh->modified = false;
	}

	if (gyro_pitchsensitivity->modified || gyro_yawsensitivity->modified)
	{
		IN_GYRO_UpdateSensitivity(gyro_pitchsensitivity->value,
								  gyro_yawsensitivity->value);
		gyro_pitchsensitivity->modified = false;
		gyro_yawsensitivity->modified = false;
	}

	if (reset_needed)
	{
		IN_GYRO_ResetState();
	}

	// Set if gyro can be used
	gyro_enabled = (show_gyro && gyro_active && !cl_paused->value
		&& cls.key_dest == key_game && countdown_reason == REASON_NONE);
}

static void
IN_VirtualKeyEvent(int keynum, qboolean *state_store, qboolean new_state)
{
	if (new_state != *state_store)
	{
		*state_store = new_state;
		IN_KeyEvent(keynum, *state_store, true);
	}
}

qboolean IN_NumpadIsOn()
{
	SDL_Keymod mod = SDL_GetModState();

	if ((mod & SDL_KMOD_NUM) == SDL_KMOD_NUM)
	{
		return true;
	}

	return false;
}

/* ------------------------------------------------------------------ */

/*
 * The "Key:" lines of the log (FIX580, developer 1). None in a pin run,
 * where a print on the screen would change the frames (FIX48).
 */
static keylog_t keylog_sdl;	/* the keys down by SDL's events */
static const char *keyboards_asked = "at the start";	/* the line of the keyboards is due, and when it is from */

SDL_COMPILE_TIME_ASSERT(keylog_keys, SDL_SCANCODE_COUNT == KEYLOG_KEYS);

static const char *
IN_ScancodeName(int scancode)
{
	return SDL_GetScancodeName((SDL_Scancode)scancode);
}

static qboolean
IN_KeyTyping(void)
{
	return KeyLog_Typing(cls.key_dest, cls.state, cls.key_dest == key_menu && M_TextFieldActive());
}

/* What the game did with a key event, key_fate; typing: IN_KeyTyping from before it did. */
static void
IN_KeyLog(const SDL_KeyboardEvent *k, qboolean typing)
{
	char line[KEYLOG_LINE];
	const keylog_event_t e = {
		k->down, k->repeat, typing, SDL_TextInputActive(SDL_GetKeyboardFocus()), k->scancode, (int)k->key, k->which,
		SDL_GetScancodeName(k->scancode), key_fate.what, keybindings[key_fate.key]
	};

	KeyLog_EventLine(line, sizeof(line), &keylog_sdl, &e);

	if (IN_InputOpen())
	{
		Com_DPrintf("%s.\n", line);
	}
}

/* The keyboards, once at the start, after a change and at each return to the foreground. */
static void
IN_KeyboardsLog(void)
{
	char line[KEYLOG_LINE];
	keylog_boards_t b = {keyboards_asked, 0, -1, -1, -1};
	SDL_KeyboardID *ids;

	if (!keyboards_asked)
	{
		return;
	}

	keyboards_asked = NULL;
	ids = SDL_GetKeyboards(&b.count);

#if defined(__APPLE__) && TARGET_OS_IOS
	{
		unsigned id;
		int i;

		IN_KeyboardState(&b.there, &b.handler, &id);
		b.known = 0;

		for (i = 0; ids && i < b.count; i++)
		{
			b.known |= b.there && ids[i] == id;
		}
	}
#endif

	SDL_free(ids);
	b.text = SDL_TextInputActive(SDL_GetKeyboardFocus());
	b.typing = IN_KeyTyping();
	b.held = (const unsigned char *)SDL_GetKeyboardState(NULL);
	b.name = IN_ScancodeName;
	KeyLog_BoardsLine(line, sizeof(line), &keylog_sdl, &b);

	if (IN_InputOpen())
	{
		Com_DPrintf("%s.\n", line);
	}
}

#if defined(__APPLE__) && TARGET_OS_IOS
/* UIKit has a press, which SDL may drop (keypress.m): on the main thread, before SDL's view gets it. */
void
IN_KeyPress(int phase, int scancode, const char *to)
{
	static keylog_t keylog_uikit;
	char line[KEYLOG_LINE];

	KeyLog_PressLine(line, sizeof(line), &keylog_uikit, phase, scancode, IN_ScancodeName(scancode), IN_KeyTyping(), to);

	if (IN_InputOpen())
	{
		Com_DPrintf("%s.\n", line);
	}
}
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
qboolean CL_WriteConfiguration(void);

/*
 * iOS sends the app to the background without asking and may end the
 * process there without another call (TASK148). This watch runs on the
 * main thread inside SDL_PumpEvents, at the time of the event, and does
 * only what must not wait for the next IN_Update: no frame is drawn
 * from the first event on (SCR_UpdateScreen), no key stays pressed
 * across the suspension, and the configuration is written before the
 * process can end. The pause, the sound and the music follow from the
 * focus events, which stay in the queue for IN_Update.
 */
static bool
IN_AppEventWatch(void *userdata, SDL_Event *event)
{
	static bool written;

	(void)userdata;

	switch (event->type)
	{
		case SDL_EVENT_WILL_ENTER_BACKGROUND:
			SCR_SetSuspended(true);
			Key_MarkAllUp();
			Touch_Reset(&touch);
			Com_Printf("App: entering the background, no frames are drawn.\n");
			break;

		case SDL_EVENT_DID_ENTER_BACKGROUND:
		case SDL_EVENT_TERMINATING:
			SCR_SetSuspended(true);

			/* UIKit's app and scene callbacks both report it: once */
			if (!written)
			{
				written = true;

				if (CL_WriteConfiguration())
				{
					Com_Printf("App: the configuration is written.\n");
				}
			}

			break;

		case SDL_EVENT_DID_ENTER_FOREGROUND:
			written = false;
			keyboards_asked = "back in the foreground";
			SCR_SetSuspended(false);
			Com_Printf("App: back in the foreground.\n");
			break;

		default:
			break;
	}

	return true;
}
#endif

/*
 * Attaches the virtual gamepad where there is a touch screen, whatever
 * in_touch says: the switch is read on every use (IN_TouchShown). The
 * touches are not mouse clicks as well (SDL_HINT_TOUCH_MOUSE_EVENTS).
 */
static void
IN_TouchAttach(void)
{
	SDL_VirtualJoystickDesc desc;

	touch_joy_id = 0;
	touch_joy = NULL;
	touch_in_use = false;
	touch_sent_valid = false;
	Touch_Reset(&touch);

	/* off iOS the cvar stays visible and does nothing: the finger events there are a trackpad's */
	if (!Touch_Supported())
	{
		static qboolean said;

		if (in_touch->value && !said)
		{
			said = true;
			Com_Printf("in_touch is set, but there is no touch screen here: the touch controls stay off.\n");
		}

		return;
	}

	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

	/* nor is a click a touch as well, which is SDL's default here: it would press a control too (FIX374) */
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");

	if (!SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC))
	{
		if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC))
		{
			Com_Printf("Couldn't init SDL Gamepad for the touch controls: %s.\n", SDL_GetError());
			return;
		}
	}

	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = TOUCH_NUM_AXES;
	desc.nbuttons = TOUCH_NUM_BUTTONS;
	desc.axis_mask = (1u << TOUCH_NUM_AXES) - 1;
	desc.button_mask = (1u << TOUCH_NUM_BUTTONS) - 1;
	desc.name = "Touch controls";

	touch_joy_id = SDL_AttachVirtualJoystick(&desc);

	if (!touch_joy_id)
	{
		Com_Printf("Couldn't attach the touch controls: %s.\n", SDL_GetError());
		return;
	}

	touch_joy = SDL_OpenJoystick(touch_joy_id);

	if (!touch_joy)
	{
		Com_Printf("Couldn't open the touch controls: %s.\n", SDL_GetError());
		SDL_DetachVirtualJoystick(touch_joy_id);
		touch_joy_id = 0;
		return;
	}

	Com_Printf("Touch controls attached.\n");
}

static void
IN_TouchDetach(void)
{
	if (touch_joy)
	{
		SDL_CloseJoystick(touch_joy);
		touch_joy = NULL;
	}

	if (touch_joy_id)
	{
		SDL_DetachVirtualJoystick(touch_joy_id);
		touch_joy_id = 0;
	}

	touch_in_use = false;
	Touch_Reset(&touch);
}

/*
 * The layout of the window now, from its safe area; the mode: the game, or
 * a menu, the console or a message; the menu's page; and whether the
 * inventory is open, as the server's last frame says. False when the
 * window has no size. The size of the window in points is given back.
 */
static qboolean
IN_TouchSync(SDL_Window *win, int *w, int *h)
{
	SDL_Rect r;
	touch_rect_t safe;
	int pw = 0, ph = 0;

	if (!win || !SDL_GetWindowSize(win, w, h) || *w <= 0 || *h <= 0)
	{
		return false;
	}

	/* the vendored SDL fails only for a bad window or no video, and answers the
	 * whole window when it has no safe rectangle (SDL_video.c:4364-4380), so
	 * Touch_SafeRect's own fallback is a guard (FIX399) */
	if (!rm_safe_window(win, &r))
	{
		SDL_zero(r);
	}

	safe.x = r.x;
	safe.y = r.y;
	safe.w = r.w;
	safe.h = r.h;
	SDL_GetWindowSizeInPixels(win, &pw, &ph);
	safe = Touch_SafeRect(safe, SDL_GetWindowPixelDensity(win), pw, ph, *w, *h);
	Touch_SetLayout(&touch, safe, in_touch_scale->value, in_touch_swap->value != 0);
	Touch_SetMode(&touch, cls.key_dest != key_game);
	Touch_SetPage(&touch, M_PageNumber());
	Touch_SetInven(&touch, cl.frame.playerstate.stats[STAT_LAYOUTS] & 2);	/* the bit SCR_UpdateScreen draws it by */
	return true;
}

/* input.h; a pin run (FIX48) asks for no device */
int
IN_Devices(void)
{
	int devices = 0;

	if (!IN_InputOpen())
	{
		return 0;
	}

	/* on iPhone and iPad SDL lists only a GCKeyboard, never the on-screen keyboard */
	if (SDL_HasKeyboard())
	{
		devices |= INDEV_KEYBOARD;
	}

#ifdef YQ2_INPUT_PROBE
	if (probe_nokbd)
	{
		devices &= ~INDEV_KEYBOARD;
	}
#endif

	if (SDL_HasMouse())
	{
		devices |= INDEV_MOUSE;
	}

	if (show_gamepad)
	{
		devices |= !touch_in_use ? INDEV_GAMEPAD : in_touch->value ? INDEV_TOUCHSTICKS : 0;

		if (show_haptic)
		{
			devices |= INDEV_RUMBLE;
		}

		if (show_gyro)
		{
			devices |= INDEV_GYRO;
		}
		else if (SDL_GamepadHasSensor(controller, SDL_SENSOR_GYRO) && !SDL_GamepadHasSensor(controller, SDL_SENSOR_ACCEL))
		{
			devices |= INDEV_GYRO_ALONE;
		}
	}

	return devices;
}

/*
 * Shows or hides the touch controls by in_touch (TASK335, Touch_SetOn) and
 * the devices connected now (TASK330, Touch_Shown). Asked on every use,
 * never kept from an event, so a device that changed while the app was in
 * the background is seen too, and in_touch applies at once whoever set it.
 */
static void
IN_TouchShown(void)
{
	const int was = touch.hidden;
	const int on = in_touch->value != 0;
	int keyboard = 0;

	/* a controller was plugged in: the swap comes when the countdown of IN_Update ends */
	const int coming = pad_waits && updates_countdown && countdown_reason == REASON_CONTROLLERINIT;

#if defined(__APPLE__) && TARGET_OS_IOS
	keyboard = (IN_Devices() & INDEV_KEYBOARD) != 0;
#endif

	Touch_SetOn(&touch, on);
	Touch_SetShown(&touch, Touch_Shown(on, touch_in_use, coming, keyboard, cls.key_dest == key_menu));

	if (touch.hidden != was)
	{
		Com_DPrintf("Touch controls %s: keyboard %d, controller %d.\n", touch.hidden ? "hidden" : "shown",
				keyboard, !touch_in_use || coming);
	}
}

/*
 * Whether the finger that lifts now tapped a menu (TASK358), and where, in
 * viddef pixels, as the touch overlay is placed. The layout, the mode and
 * the page are brought up to date first, so a finger that was down before
 * a change of them tapped nothing. Nor did a Pencil: SDL makes a mouse
 * button of its press as well, which a menu takes as Enter.
 */
static qboolean
IN_TouchTapped(const SDL_TouchFingerEvent *f, touch_rect_t *at)
{
	SDL_Window *win = SDL_GetWindowFromID(f->windowID);
	touch_rect_t pt = {0, 0, 1, 1};
	int w, h, pw, ph;

	if (!touch_joy || f->touchID == SDL_PEN_TOUCHID || !IN_InputOpen())
	{
		return false;
	}

	IN_TouchShown();

	if (!IN_TouchSync(win, &w, &h) || !Touch_Tapped(&touch, f->fingerID, &pt.x, &pt.y) ||
		cls.key_dest != key_menu || !SDL_GetWindowSizeInPixels(win, &pw, &ph))
	{
		return false;
	}

	*at = Touch_ToViddef(pt, touch.layout.safe, SDL_GetWindowPixelDensity(win), pw, ph,
			viddef.width, viddef.height);
	Com_DPrintf("Menu tap at %.0f %.0f of %dx%d (%.0f %.0f points).\n",
			at->x, at->y, viddef.width, viddef.height, pt.x, pt.y);
	return at->w > 0;
}

/*
 * A finger event: down and motion are mapped into the window's safe
 * rectangle, in points. A finger that lifts or is cancelled is let go
 * whatever else is the case; one that lifts may have tapped a menu.
 */
static void
IN_TouchEvent(const SDL_TouchFingerEvent *f, Uint32 type)
{
	int w, h;

	cls.input_time = cls.realtime;

	if (type == SDL_EVENT_FINGER_UP || type == SDL_EVENT_FINGER_CANCELED)
	{
		touch_rect_t at;
		const qboolean tapped = (type == SDL_EVENT_FINGER_UP) && IN_TouchTapped(f, &at);

		Touch_Up(&touch, f->fingerID);

		if (tapped)
		{
			M_Tap(at.x, at.y);
		}

		return;
	}

	if (!touch_joy)
	{
		return;
	}

	IN_TouchShown();

	if (!IN_TouchSync(SDL_GetWindowFromID(f->windowID), &w, &h))
	{
		return;
	}

	if (type == SDL_EVENT_FINGER_DOWN)
	{
		Touch_Down(&touch, f->fingerID, f->x * w, f->y * h);
	}
	else
	{
		Touch_Motion(&touch, f->fingerID, f->x * w, f->y * h);
	}
}

/*
 * Tells the menu where a mouse button was pressed, for the M_Keydown of the
 * key event that follows (TASK175). Only on visionOS: a pinch comes as the
 * left button at the place that was looked at. Everywhere else a button in
 * a menu stays Enter on the current item.
 */
static void
IN_MenuPointer(const SDL_MouseButtonEvent *b)
{
#if defined(__APPLE__) && defined(TARGET_OS_VISION) && TARGET_OS_VISION
	SDL_Window *win = SDL_GetWindowFromID(b->windowID);
	touch_rect_t at = {b->x, b->y, 1, 1};
	int w, h, pw, ph;
	/* a pinch acts as it goes down, so, as a tap, it does nothing on a page no frame has shown: each answer of
	   M_PageNumber is another one until then. Asked before IN_TouchSync, whose rectangle is news to the menu */
	const qboolean unseen = M_PageNumber() != M_PageNumber();

	/* a connected mouse that is grabbed points at nothing: Enter, as ever */
	if (b->which != SDL_TOUCH_MOUSEID && SDL_GetWindowRelativeMouseMode(win))
	{
		M_PointerPos(false, 0, 0);
		return;
	}

	/* window points to viddef pixels, as the touch overlay is placed */
	if (IN_TouchSync(win, &w, &h) && SDL_GetWindowSizeInPixels(win, &pw, &ph))
	{
		at = Touch_ToViddef(at, touch.layout.safe, SDL_GetWindowPixelDensity(win), pw, ph,
				viddef.width, viddef.height);
	}
	else
	{
		at.w = 0;
	}

	if (!(at.w > 0))
	{
		at.x = at.y = -1; /* no place: on no item */
	}

	if (b->down && cls.key_dest == key_menu)
	{
		Com_DPrintf("Menu press at %.0f %.0f of %dx%d (%.0f %.0f points).\n",
				at.x, at.y, viddef.width, viddef.height, b->x, b->y);
	}

	M_PointerPos(true, at.x, at.y);

	if (unseen)
	{
		M_PointerUnseen();
	}
#else
	(void)b;
#endif
}

/* the window the controls lie on: the one with the focus, else the first one */
static SDL_Window *
IN_TouchWindow(void)
{
	SDL_Window *win = SDL_GetKeyboardFocus();
	int count = 0;

	if (!win)
	{
		SDL_Window **all = SDL_GetWindows(&count);

		win = (all && count > 0) ? all[0] : NULL;
		SDL_free(all);
	}

	return win;
}

/* The touch layer's state, for the menu (input.h), whose M_PageNumber IN_TouchSync asks: not read again there. */
const touch_t *
IN_TouchState(qboolean now)
{
	int w, h;

	if (now && touch_joy)
	{
		IN_TouchShown();
		IN_TouchSync(IN_TouchWindow(), &w, &h);
	}

	return &touch;
}

/*
 * What the overlay draws now (TASK151): the list, each rectangle already
 * in viddef pixels, over the zone a finger hits (FIX210, FIX293: Touch_ToViddef,
 * 1:1 on the safe rectangle's bottom-left corner, as ref_metal presents), so
 * the pixels a point is are given back as 1. None unless the touch
 * controls are attached and shown (IN_TouchShown).
 */
int
IN_TouchOverlay(touch_draw_t *list, int max, float *pixels_per_point)
{
	SDL_Window *win;
	int w, h, pw, ph, i, n;
	float density;

	if (!touch_joy || !viddef.width)
	{
		return 0;
	}

	win = IN_TouchWindow();

	if (!IN_TouchSync(win, &w, &h) || !SDL_GetWindowSizeInPixels(win, &pw, &ph))
	{
		return 0;
	}

	/* the density ref_metal places the frame by */
	density = SDL_GetWindowPixelDensity(win);
	IN_TouchShown();
	n = Touch_Drawables(&touch, list, max);

	for (i = 0; i < n; i++)
	{
		list[i].r = Touch_ToViddef(list[i].r, touch.layout.safe, density, pw, ph,
				viddef.width, viddef.height);
	}

	*pixels_per_point = 1.0f;
	return n;
}

#if defined(__APPLE__) && TARGET_OS_IOS
/*
 * A key event of a hardware keyboard on iOS (TASK278): a tap of the
 * Command key alone is Esc. True when the key goes no further.
 */
static qboolean
IN_HardwareKey(const SDL_KeyboardEvent *k)
{
	static touch_tap_t tap;
	const int hardware = k->which != 0 && SDL_GetKeyboardFocus() != NULL;
	const char *bind = keybindings[K_COMMAND];
	const qboolean typing = IN_KeyTyping();
	touch_tap_result_t r;

	r = Touch_CommandTap(&tap, Touch_Supported(), k->key == SDLK_LGUI || k->key == SDLK_RGUI,
			hardware, k->down, bind && bind[0], k->timestamp / SDL_NS_PER_MS);

	if (r == TOUCH_TAP_ESCAPE)
	{
		IN_KeyEvent(K_ESCAPE, true, true);
		IN_KeyEvent(K_ESCAPE, false, true);
	}

	if (r != TOUCH_TAP_PASS)
	{
		key_fate.what = KEYFATE_COMMAND;
		IN_KeyLog(k, typing);
	}

	return r != TOUCH_TAP_PASS;
}
#endif

/*
 * Hands the state of the fingers to the virtual joystick, once a
 * frame, the values that changed. While the controls are hidden no finger
 * is followed and the pad rests.
 */
static void
IN_TouchSend(void)
{
	int axes[TOUCH_NUM_AXES];
	uint32_t buttons;
	int i;

	if (!touch_joy)
	{
		return;
	}

	IN_TouchShown();
	Touch_Output(&touch, axes, &buttons);

	/* IN_Update drops a stick's return to rest in a menu or a pause, and no finger would send another */
	joystick_left_x = Touch_StickKept(touch_in_use, axes[TOUCH_AXIS_LEFTX], joystick_left_x);
	joystick_left_y = Touch_StickKept(touch_in_use, axes[TOUCH_AXIS_LEFTY], joystick_left_y);
	joystick_right_x = Touch_StickKept(touch_in_use, axes[TOUCH_AXIS_RIGHTX], joystick_right_x);
	joystick_right_y = Touch_StickKept(touch_in_use, axes[TOUCH_AXIS_RIGHTY], joystick_right_y);

	for (i = 0; i < TOUCH_NUM_AXES; i++)
	{
		if (!touch_sent_valid || axes[i] != touch_sent_axes[i])
		{
			int raw = axes[i];

			// the triggers rest at the bottom of the joystick's range
			if (i == TOUCH_AXIS_LTRIG || i == TOUCH_AXIS_RTRIG)
			{
				raw = raw * 2 + TOUCH_AXIS_MIN;
			}

			raw = SDL_clamp(raw, TOUCH_AXIS_MIN, TOUCH_AXIS_MAX);
			SDL_SetJoystickVirtualAxis(touch_joy, i, (Sint16)raw);
			touch_sent_axes[i] = axes[i];
		}
	}

	for (i = 0; i < TOUCH_NUM_BUTTONS; i++)
	{
		const uint32_t bit = 1u << i;

		if (!touch_sent_valid || (buttons & bit) != (touch_sent_buttons & bit))
		{
			SDL_SetJoystickVirtualButton(touch_joy, i, (buttons & bit) != 0);
		}
	}

	touch_sent_buttons = buttons;
	touch_sent_valid = true;
}

#if defined(__APPLE__) && TARGET_OS_IOS
static unsigned mouse_held;	/* the mouse buttons Key_Event was told are down, from K_MOUSE1 on */
static qboolean look_restart;	/* since the last frame: the pointer may be at another place */
static qboolean look_delta;	/* and: the mouse sent a difference */

/*
 * FIX374: looks at each event before IN_Update does. Every mouse button that
 * is held is let go when the mouse or trackpad is disconnected, for which
 * SDL sends no release, and when the focus is lost, after which none may come.
 */
static void
IN_PointerEvent(const SDL_Event *event)
{
	int i;

	if (event->type == SDL_EVENT_MOUSE_MOTION)
	{
		/* UIKit's moves come from mouse 0, a GCMouse's differences from its own */
		look_delta |= event->motion.which != 0;
	}

	if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED)
	{
		look_restart = true;
	}

	if (event->type != SDL_EVENT_MOUSE_REMOVED && event->type != SDL_EVENT_WINDOW_FOCUS_LOST)
	{
		return;
	}

	look_restart = true;

	for (i = 0; i <= K_MOUSE5 - K_MOUSE1; i++)
	{
		if (GLimp_ButtonChanged(&mouse_held, i, false))
		{
			IN_KeyEvent(K_MOUSE1 + i, false, true);
		}
	}
}
#endif

/*
 * Updates the input queue state. Called every
 * frame by the client and does nearly all the
 * input magic.
 */
void
IN_Update(void)
{
	qboolean want_grab;
	SDL_Event event;
	unsigned int key;

	static qboolean left_trigger = false;
	static qboolean right_trigger = false;
	static qboolean left_stick[4] = {false, false, false, false};   // left, right, up, down virtual keys

	static int consoleKeyCode = 0;

	/* a controller opened during server text gets its default mapping now (TASK333) */
	Key_PadAutoBindPending(controller != NULL, !touch_in_use);

	/* Get and process an event */
	while (SDL_PollEvent(&event))
	{
#if defined(__APPLE__) && TARGET_OS_IOS
		IN_PointerEvent(&event);
#endif

		switch (event.type)
		{
			case SDL_EVENT_MOUSE_WHEEL :
				IN_KeyEvent((event.wheel.y > 0 ? K_MWHEELUP : K_MWHEELDOWN), true, true);
				IN_KeyEvent((event.wheel.y > 0 ? K_MWHEELUP : K_MWHEELDOWN), false, true);
				break;

			case SDL_EVENT_MOUSE_BUTTON_DOWN :
			case SDL_EVENT_MOUSE_BUTTON_UP :
				switch (event.button.button)
				{
					case SDL_BUTTON_LEFT:
						key = K_MOUSE1;
						break;
					case SDL_BUTTON_MIDDLE:
						key = K_MOUSE3;
						break;
					case SDL_BUTTON_RIGHT:
						key = K_MOUSE2;
						break;
					case SDL_BUTTON_X1:
						key = K_MOUSE4;
						break;
					case SDL_BUTTON_X2:
						key = K_MOUSE5;
						break;
					default:
						return;
				}

#if defined(__APPLE__) && TARGET_OS_IOS
				if (!GLimp_ButtonChanged(&mouse_held, key - K_MOUSE1, event.button.down))
				{
					break;
				}
#endif

				IN_MenuPointer(&event.button);
				IN_KeyEvent(key,
					  (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN),
					  true);
				break;

			case SDL_EVENT_MOUSE_MOTION :
				if (cls.key_dest == key_game && (int) cl_paused->value == 0)
				{
					mouse_x += event.motion.xrel;
					mouse_y += event.motion.yrel;
				}
				break;

			case SDL_EVENT_TEXT_INPUT :
			{
				int c = event.text.text[0];
				// also make sure we don't get the char that corresponds to the
				// "console key" (like "^" or "`") as text input
				if ((c >= ' ') && (c <= '~') && c != consoleKeyCode)
				{
					IN_CharEvent(c);
				}
			}

				break;

			case SDL_EVENT_KEY_DOWN :
			case SDL_EVENT_KEY_UP :
			{
				qboolean down = (event.type == SDL_EVENT_KEY_DOWN);
				const qboolean typing = IN_KeyTyping();

				key_fate.what = KEYFATE_NONE;
				key_fate.key = 0;

#if defined(__APPLE__) && TARGET_OS_IOS
				if (IN_HardwareKey(&event.key))
				{
					break;
				}
#endif

				/* workaround for AZERTY-keyboards, which don't have 1, 2, ..., 9, 0 in first row:
				 * always map those physical keys (scancodes) to those keycodes anyway
				 * see also https://bugzilla.libsdl.org/show_bug.cgi?id=3188 */
				SDL_Scancode sc = event.key.scancode;

				if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0)
				{
					/* Note that the SDL_SCANCODEs are SDL_SCANCODE_1, _2, ..., _9, SDL_SCANCODE_0
					 * while in ASCII it's '0', '1', ..., '9' => handle 0 and 1-9 separately
					 * (quake2 uses the ASCII values for those keys) */
					int key = '0'; /* implicitly handles SDL_SCANCODE_0 */

					if (sc <= SDL_SCANCODE_9)
					{
						key = '1' + (sc - SDL_SCANCODE_1);
					}

					IN_KeyEvent(key, down, false);
				}
				else
				{
					SDL_Keycode kc = event.key.key;
					if(sc == SDL_SCANCODE_GRAVE && kc != '\'' && kc != '"')
					{
						// special case/hack: open the console with the "console key"
						// (beneath Esc, left of 1, above Tab)
						// but not if the keycode for this is a quote (like on Brazilian
						// keyboards) - otherwise you couldn't type them in the console
						if((event.key.mod & (SDL_KMOD_CAPS|SDL_KMOD_SHIFT|SDL_KMOD_ALT|SDL_KMOD_CTRL|SDL_KMOD_GUI)) == 0)
						{
							// also, only do this if no modifiers like shift or AltGr or whatever are pressed
							// so kc will most likely be the ascii char generated by this and can be ignored
							// in case SDL_TEXTINPUT above (so we don't get ^ or whatever as text in console)
							// (can't just check for mod == 0 because numlock is a KMOD too)
							IN_KeyEvent(K_CONSOLE, down, true);
							consoleKeyCode = kc;
						}
					}
					else if ((kc >= SDLK_SPACE) && (kc < SDLK_DELETE))
					{
						IN_KeyEvent(kc, down, false);
					}
					else
					{
						int key = IN_TranslateSDLtoQ2Key(kc);
						if(key == 0)
						{
							// fallback to scancodes if we don't know the keycode
							key = IN_TranslateScancodeToQ2Key(sc);
						}
						if(key != 0)
						{
							IN_KeyEvent(key, down, true);
						}
						else
						{
							key_fate.what = KEYFATE_UNKNOWN;
						}
					}
				}

				IN_KeyLog(&event.key, typing);
				break;
			}

			case SDL_EVENT_KEYBOARD_REMOVED:
#if defined(__APPLE__) && TARGET_OS_IOS
				/* SDL keeps its held keys down: their releases come as key events (TASK278) */
				SDL_ResetKeyboard();
#endif
				/* fall through */
			case SDL_EVENT_KEYBOARD_ADDED:
				keyboards_asked = keyboards_asked ? keyboards_asked : "after a change";
				break;

			case SDL_EVENT_WINDOW_FOCUS_LOST:
			{
				Key_MarkAllUp();

				/* a click into another window is input too: a pin run
				   (FIX48) is never paused or unpaused by a focus change */
				if (IN_InputOpen() && windowed_pauseonfocuslost->value != 1)
				{
					Cvar_SetValue("paused", 1);
				}

				if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
						OGG_Status() == PLAY && cl.attractloop == false)
				{
					Cbuf_AddText("ogg toggle\n");
				}

				if (s_muteonfocusloss->value == 1)
				{
					S_Activate(false);
				}
				break;
			}

			case SDL_EVENT_WINDOW_FOCUS_GAINED:
			{

				if (IN_InputOpen() && windowed_pauseonfocuslost->value == 2)
				{
					Cvar_SetValue("paused", 0);
				}

				if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
						OGG_Status() == PAUSE && cl.attractloop == false &&
						cl_paused->value == 0)
				{
					Cbuf_AddText("ogg toggle\n");
				}

				if (s_muteonfocusloss->value == 1)
				{
					S_Activate(true);
				}
				break;
			}

			case SDL_EVENT_WINDOW_MOVED:
			{
				// make sure GLimp_GetRefreshRate() will query from SDL again - the window might
				// be on another display now!
				glimp_refreshRate = -1.0;
				break;
			}

#if defined(__APPLE__) && TARGET_OS_IPHONE
			case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
			case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			{
				/* a rotation, or a screen of another size: the video is made again when the rectangle really moved */
				/* not in a pin run (FIX48): no vid_restart, the frames keep the size they were made at */
				if (!IN_InputOpen())
				{
					break;
				}
				GLimp_ScreenEvent();
				break;
			}
#endif

			case SDL_EVENT_WINDOW_SHOWN:
			{
				if (IN_InputOpen() && cl_unpaused_scvis->value > 0)
				{
					Cvar_SetValue("paused", 0);
				}

				/* play music */
				if (Cvar_VariableValue("ogg_pausewithgame") == 1 &&
					OGG_Status() == PAUSE && cl.attractloop == false &&
					cl_paused->value == 0)
				{
					Cbuf_AddText("ogg toggle\n");
				}
				break;
			}

			case SDL_EVENT_FINGER_DOWN :
			case SDL_EVENT_FINGER_MOTION :
			case SDL_EVENT_FINGER_UP :
			case SDL_EVENT_FINGER_CANCELED :
				IN_TouchEvent(&event.tfinger, event.type);
				break;

			case SDL_EVENT_GAMEPAD_BUTTON_UP :
			case SDL_EVENT_GAMEPAD_BUTTON_DOWN :
			{
				unsigned char btn = event.gbutton.button;

				if (btn == SDL_GAMEPAD_BUTTON_START && touch_in_use)
				{
					IN_TouchMenuKey(in_touch->value != 0, event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
					break;
				}

				/* the touch pad's button is for what the menu showed when the finger went down (FIX505); Back goes back
				   all the same, but for one that would end a run of the upscaler, unless the loading picture is over
				   the menu (FIX513) */
				if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which == touch_joy_id &&
					cls.key_dest == key_menu && !Touch_PressedOn(&touch, btn, M_PageNumber()))
				{
					M_UnseenPress(K_JOY_FIRST_BTN + btn);
					break;
				}

				IN_KeyEvent( (btn == SDL_GAMEPAD_BUTTON_START)? K_ESCAPE : K_JOY_FIRST_BTN + btn,
					(event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN), true );
				break;
			}

			case SDL_EVENT_GAMEPAD_AXIS_MOTION :  /* Handle Controller Motion */
			{
				/* the touch pad has no stick and no trigger in a menu: what still comes is the game's (FIX505) */
				const qboolean gone = event.gaxis.which == touch_joy_id && cls.key_dest == key_menu;
				int axis_value = gone ? 0 : event.gaxis.value;

				switch (event.gaxis.axis)
				{
					case SDL_GAMEPAD_AXIS_LEFT_TRIGGER :
						IN_VirtualKeyEvent(K_TRIG_LEFT, &left_trigger, axis_value > trig_thresh);
						break;

					case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER :
						IN_VirtualKeyEvent(K_TRIG_RIGHT, &right_trigger, axis_value > trig_thresh);
						break;
				}

				if (!cl_paused->value && cls.key_dest == key_game)
				{
					switch (event.gaxis.axis)
					{
						case SDL_GAMEPAD_AXIS_LEFTX :
							joystick_left_x = axis_value;
							break;
						case SDL_GAMEPAD_AXIS_LEFTY :
							joystick_left_y = axis_value;
							break;
						case SDL_GAMEPAD_AXIS_RIGHTX :
							joystick_right_x = axis_value;
							break;
						case SDL_GAMEPAD_AXIS_RIGHTY :
							joystick_right_y = axis_value;
							break;
					}
					break;
				}

				// Virtual keys to navigate menus with left stick
				if (cls.key_dest == key_menu)
				{
					switch (event.gaxis.axis)
					{
						case SDL_GAMEPAD_AXIS_LEFTX :
							IN_VirtualKeyEvent(K_LEFTARROW, &left_stick[0], axis_value < -16896);
							IN_VirtualKeyEvent(K_RIGHTARROW, &left_stick[1], axis_value > 16896);
							break;

						case SDL_GAMEPAD_AXIS_LEFTY :
							IN_VirtualKeyEvent(K_UPARROW, &left_stick[2], axis_value < -16896);
							IN_VirtualKeyEvent(K_DOWNARROW, &left_stick[3], axis_value > 16896);
							break;
					}
				}
				break;
			}

#ifndef NO_SDL_GYRO	// gamepad sensors' reading is supported (gyro, accelerometer)
			case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
				switch (event.gsensor.sensor)
				{
					case SDL_SENSOR_ACCEL:
					{
						// SDL accelerometer data is in SI units (m/s^2).
						// Convert the data to units of gravity (g).
						vec3_t accel_data;
						accel_data[0] = event.gsensor.data[0] / SDL_STANDARD_GRAVITY;
						accel_data[1] = event.gsensor.data[1] / SDL_STANDARD_GRAVITY;
						accel_data[2] = event.gsensor.data[2] / SDL_STANDARD_GRAVITY;
						IN_GYRO_AccumulateAccelSamples(accel_data);
						break;
					}

					case SDL_SENSOR_GYRO:
						// SDL gyro data is already in radians/second.
						IN_GYRO_AccumulateGyroSamples(event.gsensor.data);
						break;

					default:
						// All other sensors are unhandled.
						break;
				}
				break;
#else	// gyro read from a "secondary joystick" (usually with name ending in "IMU")
			case SDL_EVENT_JOYSTICK_AXIS_MOTION:
				if (imu_joystick && event.cdevice.which == SDL_GetJoystickID(imu_joystick))
				{
					const int axis_value = event.gaxis.value;
					switch (event.gaxis.axis)
					{
						case IMU_JOY_AXIS_ACCEL_Y:
							accel_accum[0] -= axis_value;
							num_accel[0]++;
							break;
						case IMU_JOY_AXIS_ACCEL_X:
							accel_accum[1] += axis_value;
							num_accel[1]++;
							break;
						case IMU_JOY_AXIS_ACCEL_Z:
							accel_accum[2] -= axis_value;
							num_accel[2]++;
							break;
						case IMU_JOY_AXIS_GYRO_PITCH:
							gyro_accum[0] -= axis_value;
							num_gyro[0]++;
							break;
						case IMU_JOY_AXIS_GYRO_YAW:
							gyro_accum[1] += axis_value;
							num_gyro[1]++;
							break;
						case IMU_JOY_AXIS_GYRO_ROLL:
							gyro_accum[2] -= axis_value;
							num_gyro[2]++;
							break;
					}
				}
				break;
#endif	// !NO_SDL_GYRO

			case SDL_EVENT_GAMEPAD_REMOVED :
				/* a pin run (FIX48) leaves the gamepad alone: no pause, no shutdown, no init, nothing printed */
				if (!IN_InputOpen())
				{
					break;
				}
				IN_PadRemoved(event.gdevice.which);
				break;

			case SDL_EVENT_JOYSTICK_ADDED :
				/* a pin run (FIX48) looks for no gamepad: no init, nothing printed */
				if (!IN_InputOpen())
				{
					break;
				}
				IN_PadAdded(event.jdevice.which);
				break;

			case SDL_EVENT_JOYSTICK_BATTERY_UPDATED :
				/* nothing is printed in a pin run (FIX48) */
				if (!IN_InputOpen() || !controller || event.jbattery.which != SDL_GetJoystickID(SDL_GetGamepadJoystick(controller)))
				{
					break;
				}
				if (event.jbattery.percent <= 20)
				{
					Com_Printf("WARNING: Gamepad battery Low, it is recommended to connect it by cable.\n");
				}
				else if (event.jbattery.percent <= 1)
				{
					SCR_CenterPrint("ALERT: Gamepad battery almost Empty.\n");
				}
				break;

			case SDL_EVENT_QUIT :
			{
				/* as "quit" does in a game: a page writes on closing what it still holds (TASK368), which is the
				   player's, also where a server's line runs, whose "precache" reads the events too (FIX513) */
				const cbufline_t line = Cbuf_BeginKey();

				M_ForceMenuOff();
				Cbuf_EndKey(line);
				Com_Quit();
				break;
			}
		}
	}

	IN_KeyboardsLog();

	/* Grab and ungrab the mouse if the console or the menu is opened */
	want_grab = GLimp_GrabWanted(Touch_Supported(), vid_fullscreen->value,
			in_grab->value, windowed_mouse->value);

	// calling GLimp_GrabInput() each frame is a bit ugly but simple and should work.
	// The called SDL functions return after a cheap check, if there's nothing to do.
	GLimp_GrabInput(want_grab);

#if defined(__APPLE__) && TARGET_OS_IOS
	{
		float dx, dy;

		if (GLimp_PointerLook(look_restart, look_delta, &dx, &dy) &&
			cls.key_dest == key_game && (int)cl_paused->value == 0)
		{
			mouse_x += dx;
			mouse_y += dy;
		}

		look_restart = look_delta = false;
	}

	/* the corner-aware insets can move with no event of SDL's (FIX421); not in a pin run, as for the events above */
	if (IN_InputOpen())
	{
		GLimp_ScreenEvent();
	}
#endif

	// We need to save the frame time so other subsystems
	// know the exact time of the last input events.
	sys_frame_time = Sys_Milliseconds();

	// Hot plugging delay handling, to not be "overwhelmed" because some controllers
	// present themselves as two different devices, triggering SDL_EVENT_JOYSTICK_ADDED
	// too many times. They could trigger it even at game initialization.
	// Also used to keep time of the 'controller gyro calibration' pause.
	if (updates_countdown)
	{
		updates_countdown--;
		if (!updates_countdown)		// Countdown finished, apply needed action by reason
		{
			switch (countdown_reason)
			{
				case REASON_CONTROLLERINIT:
					IN_PadCountdownEnds();
					break;

				case REASON_GYROCALIBRATION:	// finish and save calibration
					{
						float accel_cal = 0.0f;
						vec3_t gyro_cal = {0.0f, 0.0f, 0.0f};
#ifndef NO_SDL_GYRO
						accel_cal = IN_GYRO_AverageAccelSamples() - GYRO_DEFAULT_ACCEL;
						IN_GYRO_AverageGyroSamples(gyro_cal);
#else
						if (num_accel[0] && num_accel[1] && num_accel[2])
						{
							vec3_t accel_avg;
							ImuJoy_AverageAccelSamples(accel_avg);
							VectorScale(accel_avg, IMU_JOY_ACCEL_SCALE, accel_avg);
							accel_cal = VectorLength(accel_avg) - GYRO_DEFAULT_ACCEL;
						}
						if (num_gyro[0] && num_gyro[1] && num_gyro[2])
						{
							ImuJoy_AverageGyroSamples(gyro_cal);
							VectorScale(gyro_cal, IMU_JOY_GYRO_SCALE, gyro_cal);
						}
						ImuJoy_ResetSamples();
#endif
						IN_GYRO_ResetSamples();
						IN_GYRO_UpdateCalibration(
							accel_cal + GYRO_DEFAULT_ACCEL, gyro_cal);
						// the player asked for it, whatever line runs when it ends
						const cbufline_t line = Cbuf_BeginKey();
						Cvar_SetValueByPlayer("gyro_calibration_a", accel_cal);
						Cvar_SetValueByPlayer("gyro_calibration_x", gyro_cal[0]);
						Cvar_SetValueByPlayer("gyro_calibration_y", gyro_cal[1]);
						Cvar_SetValueByPlayer("gyro_calibration_z", gyro_cal[2]);
						Cbuf_EndKey(line);
						Com_Printf("Calibration results:\n A=%f X=%f Y=%f Z=%f\n",
							gyro_calibration_a->value, gyro_calibration_x->value,
							gyro_calibration_y->value, gyro_calibration_z->value);
						CalibrationFinishedCallback();
						break;
					}

				default:
					break;	// avoiding compiler warning
			}
			countdown_reason = REASON_NONE;
		}
	}

	if (joy_sensitivity->modified)
	{
		IN_JoySensitivityChanged();
	}
	// Gamepad labels' type and "confirm & cancel style" change handling
	if (joy_labels->modified)
	{
		IN_GamepadLabels_Changed();
	}
	if (joy_confirm->modified)
	{
		IN_GamepadConfirm_Changed();
	}
	if (joy_trigger->modified)
	{
		IN_GamepadTrigger_Changed();
	}
	IN_CheckGyroModified();

#ifdef YQ2_INPUT_PROBE
	IN_Probe_Frame();
#endif

	if (touch_joy)
	{
		IN_TouchSend();
	}

#if defined(__APPLE__) && (TARGET_OS_IOS || (defined(TARGET_OS_VISION) && TARGET_OS_VISION))
	{
		// The on-screen keyboard only while text is typed: in the console,
		// in a chat message or in a menu's text field (TASK150).
		// The system can stop text input itself (the hide key of an iPad):
		// then it is started again, and said.
		static int typing = -1, asks;
		const int want = Touch_WantText(cls.key_dest == key_console || cls.key_dest == key_message,
				cls.key_dest == key_menu, cls.key_dest == key_menu && M_TextFieldActive());
		const int act = Touch_TextInput(want, typing, GLimp_TextInputActive(), &asks);

		if (act >= 0)
		{
			const int again = (typing == want);

			typing = want;
			GLimp_TextInput(act != 0);
			Com_Printf("Text input %s.\n", again ? "asked again, the system had stopped it" :
					(act ? "on, the keyboard is shown" : "off, the keyboard is hidden"));
		}
	}
#endif
}

/*
 * Joystick vector magnitude
 */
static float
IN_StickMagnitude(thumbstick_t stick)
{
	return sqrtf((stick.x * stick.x) + (stick.y * stick.y));
}

/*
 * Scales "v" from [deadzone, 1] range to [0, 1] range, then inherits sign
 */
static float
IN_MapRange(float v, float deadzone, float sign)
{
	return ((v - deadzone) / (1 - deadzone)) * sign;
}

/*
 * Radial deadzone based on github.com/jeremiah-sypult/Quakespasm-Rift
 */
static thumbstick_t
IN_RadialDeadzone(thumbstick_t stick, float deadzone, float threshold)
{
	thumbstick_t result = {0};
	float magnitude = Q_min(IN_StickMagnitude(stick), 1.0f);

	if (magnitude >= threshold)
	{
		result.x = stick.x / magnitude;
		result.y = stick.y / magnitude;
	}
	else if (magnitude > deadzone)
	{
		const float scale =
			((magnitude - deadzone) / (threshold - deadzone)) / magnitude;
		result.x = stick.x * scale;
		result.y = stick.y * scale;
	}

	return result;
}

/*
 * Sloped axial deadzone based on github.com/Minimuino/thumbstick-deadzones
 * Provides a "snap-to-axis" feeling, without losing precision near the center of the stick
 */
static thumbstick_t
IN_SlopedAxialDeadzone(thumbstick_t stick, float deadzone)
{
	thumbstick_t result = {0};
	float abs_x = fabsf(stick.x);
	float abs_y = fabsf(stick.y);
	float sign_x = copysignf(1.0f, stick.x);
	float sign_y = copysignf(1.0f, stick.y);
	float deadzone_x = deadzone * abs_y;	// deadzone of one axis depends...
	float deadzone_y = deadzone * abs_x;	// ...on the value of the other axis

	if (abs_x > deadzone_x)
	{
		result.x = IN_MapRange(abs_x, deadzone_x, sign_x);
	}
	if (abs_y > deadzone_y)
	{
		result.y = IN_MapRange(abs_y, deadzone_y, sign_y);
	}

	return result;
}

/*
 * Exponent applied on stick magnitude
 */
static thumbstick_t
IN_ApplyExpo(thumbstick_t stick, float exponent)
{
	thumbstick_t result = {0};
	float magnitude = IN_StickMagnitude(stick);
	if (magnitude == 0)
	{
		return result;
	}

	const float eased = powf(magnitude, exponent) / magnitude;
	result.x = stick.x * eased;
	result.y = stick.y * eased;
	return result;
}

/*
 * Delete flick stick's buffer of angle samples for smoothing
 */
static void
IN_ResetSmoothSamples()
{
	front_sample = 0;
	for (int i = 0; i < MAX_SMOOTH_SAMPLES; i++)
	{
		flick_samples[i] = 0.0f;
	}
}

/*
 * Soft tiered smoothing for angle rotations with Flick Stick
 * http://gyrowiki.jibbsmart.com/blog:tight-and-smooth:soft-tiered-smoothing
 */
static float
IN_SmoothedStickRotation(float value)
{
	float top_threshold = joy_flick_smoothed->value;
	float bottom_threshold = top_threshold / 2.0f;
	if (top_threshold == 0)
	{
		return value;
	}

	// sample in the circular smoothing buffer we want to write over
	front_sample = (front_sample + 1) % MAX_SMOOTH_SAMPLES;

	// if input > top threshold, it'll all be consumed immediately
	//				0 gets put into the smoothing buffer
	// if input < bottom threshold, it'll all be put in the smoothing buffer
	//				0 for immediate consumption
	float immediate_weight = (fabsf(value) - bottom_threshold)
					/ (top_threshold - bottom_threshold);
	immediate_weight = Q_min( Q_max(immediate_weight, 0.0f), 1.0f ); // clamp to [0, 1] range

	// now we can push the smooth sample
	float smooth_weight = 1.0f - immediate_weight;
	flick_samples[front_sample] = value * smooth_weight;

	// calculate smoothed result
	float average = 0;
	for (int i = 0; i < MAX_SMOOTH_SAMPLES; i++)
	{
		average += flick_samples[i];
	}
	average /= MAX_SMOOTH_SAMPLES;

	// finally, add immediate portion (original input)
	return average + value * immediate_weight;
}

/*
 * Flick Stick handling: detect if the player just started one, or return the
 * player rotation if stick was already flicked
 */
static float
IN_FlickStick(thumbstick_t stick, float axial_deadzone)
{
	static qboolean is_flicking;
	static float last_stick_angle;
	thumbstick_t processed = stick;
	float angle_change = 0;

	if (IN_StickMagnitude(stick) > Q_min(joy_flick_threshold->value, 1.0f))	// flick!
	{
		// Snap-to-axis only if player just started to flick. With x < 0.4,
		// f(x)=1-(1-x)^2 → < 0.64; this might mean a "tap" to the stick, so
		// treat it as a possible attempt to turn 90º / 180º.
		if (!is_flicking || flick_progress < 0.64f)
		{
			processed = IN_SlopedAxialDeadzone(stick, axial_deadzone);
		}

		const float stick_angle = (180 / M_PI) * atan2f(-processed.x, -processed.y);

		if (!is_flicking)
		{
			// Flicking begins now, with a new target
			is_flicking = true;
			flick_progress = 0.0f;
			started_flick = sys_frame_time;
			target_angle = stick_angle;
			IN_ResetSmoothSamples();
		}
		else
		{
			// Was already flicking, just turning now
			angle_change = stick_angle - last_stick_angle;

			// angle wrap: https://stackoverflow.com/a/11498248/1130520
			angle_change = fmod(angle_change + 180.0f, 360.0f);
			if (angle_change < 0)
			{
				angle_change += 360.0f;
			}
			angle_change -= 180.0f;
			angle_change = IN_SmoothedStickRotation(angle_change);
		}

		last_stick_angle = stick_angle;
	}
	else
	{
		is_flicking = false;
	}

	return angle_change;
}

static void
IN_AdvanceFlickStick(void)
{
	// Flick Stick: flick in progress, changing the yaw angle to the target
	// progressively
	if (flick_progress < 1.0f)
	{
		float cur_progress =
			(float)(sys_frame_time - started_flick) / FLICK_TIME;

		if (cur_progress > 1.0f)
		{
			cur_progress = 1.0f;
		}
		else
		{
			// "Ease out" warp processing: f(x)=1-(1-x)^2 , 0 <= x <= 1
			// http://gyrowiki.jibbsmart.com/blog:good-gyro-controls-part-2:the-flick-stick#toc0
			cur_progress = 1.0f - cur_progress;
			cur_progress *= cur_progress;
			cur_progress = 1.0f - cur_progress;
		}

		cl.viewangles[YAW] += (cur_progress - flick_progress) * target_angle;
		flick_progress = cur_progress;
	}
}

static void
IN_UpdateStickLayout(joystate_t *joy)
{
	switch (joy_active_layout)
	{
		case LAYOUT_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;
			joy->pitch = &joy->left.y;
			break;

		case LAYOUT_LEGACY:
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;
			joy->pitch = &joy->right.y;
			break;

		case LAYOUT_LEGACY_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;
			joy->pitch = &joy->left.y;
			break;

		case LAYOUT_FLICK_STICK:
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;			// Unused, must be zero
			joy->pitch = &joy->right.y;			// Unused, must be zero
			break;

		case LAYOUT_FLICK_STICK_SOUTHPAW:
			joy->forwardmove = &joy->right.y;
			joy->sidemove = &joy->right.x;
			joy->yaw = &joy->left.x;			// Unused, must be zero
			joy->pitch = &joy->left.y;			// Unused, must be zero
			break;

		default: // LAYOUT_DEFAULT or LAYOUT_NONE
			joy->forwardmove = &joy->left.y;
			joy->sidemove = &joy->left.x;
			joy->yaw = &joy->right.x;
			joy->pitch = &joy->right.y;
			break;
	}
}

static qboolean
IN_CrossedThreshold(joystate_t *joy, float outer_threshold)
{
	const float magnitude = Q_magnitude(*joy->yaw, *joy->pitch);
	return (magnitude >= outer_threshold);
}

static void
IN_UpdateExtraSpeed(float delta_time, float outer_threshold, joystate_t *joy)
{
	if ((joy_extra_yawspeed->value > 0.0f || joy_extra_pitchspeed->value > 0.0f)
		&& joy_active_layout < LAYOUT_FLICK_STICK
		&& IN_CrossedThreshold(joy, outer_threshold))
	{
		const float ramp_time = Q_clamp(joy_ramp_time->value, 0.0f, 1.0f);

		if (ramp_time > 1.0e-6f)
		{
			static float elapsed_time;

			if (joy->extra_active)
			{
				if (elapsed_time < ramp_time)
				{
					// Continue ramp
					elapsed_time += delta_time;
					joy->extra_scale = elapsed_time / ramp_time;
					joy->extra_scale = Q_min(joy->extra_scale, 1.0f);
				}
			}
			else
			{
				// Start ramp
				elapsed_time = 0.0f;
				joy->extra_scale = 0.0f;
				joy->extra_active = true;
			}
		}
		else
		{
			// Instant ramp
			joy->extra_scale = 1.0f;
			joy->extra_active = true;
		}
	}
	else
	{
		// Reset ramp
		joy->extra_scale = 0.0f;
		joy->extra_active = false;
	}
}

static void
IN_GamepadMove(usercmd_t *cmd)
{
	static joystate_t joy;

	// Factor used to transform from SDL joystick input ([-32768, 32767]) to
	// [-1, 1] range
	static const float normalize_sdl_axis = 1.0f / 32768.0f;

	// Left thumbstick settings
	const float left_expo = Q_clamp(joy_left_expo->value, 1.0f, 5.0f);
	const float left_snapaxis = Q_clamp(joy_left_snapaxis->value, 0.0f, 0.5f);
	const float left_deadzone = Q_clamp(joy_left_deadzone->value, 0.0f, 0.5f);

	// Right thumbstick settings
	const float right_expo = Q_clamp(joy_right_expo->value, 1.0f, 5.0f);
	const float right_snapaxis = Q_clamp(joy_right_snapaxis->value, 0.0f, 0.5f);
	const float right_deadzone = Q_clamp(joy_right_deadzone->value, 0.0f, 0.5f);

	// Shared settings
	const float outer_threshold =
		1.0f - Q_clamp(joy_outer_threshold->value, 0.0f, 0.3f);

	// Update stick layout
	const int layout = lroundf(Q_clamp(joy_layout->value, LAYOUT_DEFAULT,
									   LAYOUT_FLICK_STICK_SOUTHPAW));
	if (joy_active_layout != layout)
	{
		joy_active_layout = layout;
		memset(&joy, 0, sizeof(joy));
		IN_UpdateStickLayout(&joy);
	}

	// Joystick reading and processing
	joy.left.x = joystick_left_x * normalize_sdl_axis;
	joy.left.y = joystick_left_y * normalize_sdl_axis;
	joy.right.x = joystick_right_x * normalize_sdl_axis;
	joy.right.y = joystick_right_y * normalize_sdl_axis;

	IN_UpdateExtraSpeed(cls.rframetime, outer_threshold, &joy);

	if (joy.left.x || joy.left.y)
	{
		joy.left = IN_RadialDeadzone(joy.left, left_deadzone, outer_threshold);

		if (joy_active_layout == LAYOUT_FLICK_STICK_SOUTHPAW)
		{
			cl.viewangles[YAW] += IN_FlickStick(joy.left, left_snapaxis);
			IN_AdvanceFlickStick();
			joy.left.x = joy.left.y = 0.0f;
		}
		else
		{
			joy.left = IN_SlopedAxialDeadzone(joy.left, left_snapaxis);
			joy.left = IN_ApplyExpo(joy.left, left_expo);
		}
	}

	if (joy.right.x || joy.right.y)
	{
		joy.right =
			IN_RadialDeadzone(joy.right, right_deadzone, outer_threshold);

		if (joy_active_layout == LAYOUT_FLICK_STICK)
		{
			cl.viewangles[YAW] += IN_FlickStick(joy.right, right_snapaxis);
			IN_AdvanceFlickStick();
			joy.right.x = joy.right.y = 0.0f;
		}
		else
		{
			joy.right = IN_SlopedAxialDeadzone(joy.right, right_snapaxis);
			joy.right = IN_ApplyExpo(joy.right, right_expo);
		}
	}

	if (*joy.yaw)
	{
		const float speed =
			joy_yawspeed->value + joy.extra_scale * joy_extra_yawspeed->value;
		cl.viewangles[YAW] -= (*joy.yaw) * speed * cls.rframetime;
	}

	if (*joy.pitch)
	{
		const float speed = joy_pitchspeed->value
							+ joy.extra_scale * joy_extra_pitchspeed->value
								  * Q_signf(joy_pitchspeed->value);
		cl.viewangles[PITCH] += (*joy.pitch) * speed * cls.rframetime;
	}

	if (*joy.forwardmove)
	{
		// We need to be twice as fast because with joystick we run...
		cmd->forwardmove -= m_forward->value * joy_forwardsensitivity->value
							* cl_forwardspeed->value * 2.0f
							* (*joy.forwardmove);
	}

	if (*joy.sidemove)
	{
		// We need to be twice as fast because with joystick we run...
		cmd->sidemove += m_side->value * joy_sidesensitivity->value
						 * cl_sidespeed->value * 2.0f * (*joy.sidemove);
	}
}

/*
 * Move handling
 */
void
IN_Move(usercmd_t *cmd)
{
	static float old_mouse_x;
	static float old_mouse_y;

	/* a pin run (FIX48): no mouse, stick or gyro movement reaches the
	   view or the move; what was gathered is dropped */
	if (!IN_InputOpen())
	{
		mouse_x = mouse_y = 0;
		return;
	}

	if (m_filter->value)
	{
		if ((mouse_x > 1) || (mouse_x < -1))
		{
			mouse_x = (mouse_x + old_mouse_x) * 0.5;
		}

		if ((mouse_y > 1) || (mouse_y < -1))
		{
			mouse_y = (mouse_y + old_mouse_y) * 0.5;
		}
	}

	old_mouse_x = mouse_x;
	old_mouse_y = mouse_y;

	if (mouse_x || mouse_y)
	{
		if (!exponential_speedup->value)
		{
			mouse_x *= sensitivity->value;
			mouse_y *= sensitivity->value;
		}
		else
		{
			if ((mouse_x > MOUSE_MIN) || (mouse_y > MOUSE_MIN) ||
				(mouse_x < -MOUSE_MIN) || (mouse_y < -MOUSE_MIN))
			{
				mouse_x = (mouse_x * mouse_x * mouse_x) / 4;
				mouse_y = (mouse_y * mouse_y * mouse_y) / 4;

				if (mouse_x > MOUSE_MAX)
				{
					mouse_x = MOUSE_MAX;
				}
				else if (mouse_x < -MOUSE_MAX)
				{
					mouse_x = -MOUSE_MAX;
				}

				if (mouse_y > MOUSE_MAX)
				{
					mouse_y = MOUSE_MAX;
				}
				else if (mouse_y < -MOUSE_MAX)
				{
					mouse_y = -MOUSE_MAX;
				}
			}
		}

		// add mouse X/Y movement to cmd
		if ((in_strafe.state & 1) || (lookstrafe->value && mlooking))
		{
			cmd->sidemove += m_side->value * mouse_x;
		}
		else
		{
			cl.viewangles[YAW] -= m_yaw->value * mouse_x;
		}

		if ((mlooking || freelook->value) && !(in_strafe.state & 1))
		{
			cl.viewangles[PITCH] += m_pitch->value * mouse_y;
		}
		else
		{
			cmd->forwardmove -= m_forward->value * mouse_y;
		}

		mouse_x = mouse_y = 0;
	}

	if (controller)
	{
		IN_GamepadMove(cmd);
	}

	if (gyro_enabled)
	{
#ifdef NO_SDL_GYRO
		// IMU "joystick" data was accumulated in separate axes through
		// SDL_EVENT_JOYSTICK_AXIS_MOTION, so combine the data now.
		ImuJoy_PrepareSamples();
#endif
		// Always process gyro to keep the state current.
		thumbstick_t gyro_in = {0.0f, 0.0f};
		IN_GYRO_Process(cls.rframetime, &gyro_in.y, &gyro_in.x);

		if (gyro_in.x || gyro_in.y)
		{
			const float factor = cls.rframetime * (float)(180.0 / M_PI);

			if (gyro_in.x)
			{
				cl.viewangles[YAW] += gyro_in.x * factor;
			}

			if (gyro_in.y)
			{
				cl.viewangles[PITCH] -= gyro_in.y * factor;
			}
		}
	}
}

/* ------------------------------------------------------------------ */

/*
 * Look down
 */
static void
IN_MLookDown(void)
{
	mlooking = true;
}

/*
 * Look up
 */
static void
IN_MLookUp(void)
{
	mlooking = false;
	IN_CenterView();
}

static void
IN_JoyAltSelectorDown(void)
{
	joy_altselector_pressed = true;
}

static void
IN_JoyAltSelectorUp(void)
{
	joy_altselector_pressed = false;
}

static void
IN_GyroActionDown(void)
{
	switch ((int)gyro_mode->value)
	{
		case 1:
			gyro_active = true;
			return;
		case 2:
			gyro_active = false;
	}
}

static void
IN_GyroActionUp(void)
{
	switch ((int)gyro_mode->value)
	{
		case 1:
			gyro_active = false;
			return;
		case 2:
			gyro_active = true;
	}
}

/*
 * Removes all pending events from SDLs queue.
 */
void
In_FlushQueue(void)
{
	SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
	Key_MarkAllUp();
	IN_JoyAltSelectorUp();
}

/* ------------------------------------------------------------------ */

/*
 * Init haptic effects
 */
static int
IN_Haptic_Effect_Init(int effect_x, int effect_y, int effect_z,
				 int period, int magnitude,
				 int delay, int attack, int fade)
{
	static SDL_HapticEffect haptic_effect;

	/* limit magnitude */
	if (magnitude > SHRT_MAX)
	{
		magnitude = SHRT_MAX;
	}
	else if (magnitude < 0)
	{
		magnitude = 0;
	}

	SDL_memset(&haptic_effect, 0, sizeof(SDL_HapticEffect)); // 0 is safe default

	haptic_effect.type = SDL_HAPTIC_SINE;
	haptic_effect.periodic.direction.type = SDL_HAPTIC_CARTESIAN; // Cartesian/3d coordinates
	haptic_effect.periodic.direction.dir[0] = effect_x;
	haptic_effect.periodic.direction.dir[1] = effect_y;
	haptic_effect.periodic.direction.dir[2] = effect_z;
	haptic_effect.periodic.period = period;
	haptic_effect.periodic.magnitude = magnitude;
	haptic_effect.periodic.length = period;
	haptic_effect.periodic.delay = delay;
	haptic_effect.periodic.attack_length = attack;
	haptic_effect.periodic.fade_length = fade;

	return SDL_CreateHapticEffect(joystick_haptic, &haptic_effect);
}

static void
IN_Haptic_Effects_Info(void)
{
	Com_Printf ("Joystick/Mouse haptic:\n");
	Com_Printf (" * %d effects\n",
		    SDL_GetMaxHapticEffects(joystick_haptic));
	Com_Printf (" * %d haptic effects at the same time\n",
		    SDL_GetMaxHapticEffectsPlaying(joystick_haptic));
	Com_Printf (" * %d haptic axis\n",
		    SDL_GetNumHapticAxes(joystick_haptic));
}

static void
IN_Haptic_Effects_Init(void)
{
	last_haptic_effect_size = SDL_GetMaxHapticEffectsPlaying(joystick_haptic);

	if (last_haptic_effect_size > HAPTIC_EFFECT_LIST_SIZE)
	{
		last_haptic_effect_size = HAPTIC_EFFECT_LIST_SIZE;
	}

	memset(&last_haptic_effect, 0, sizeof(last_haptic_effect));
	for (int i=0; i<HAPTIC_EFFECT_LIST_SIZE; i++)
	{
		last_haptic_effect[i].effect_id = -1;
	}
}

/*
 * Shuts the backend down
 */
static void
IN_Haptic_Effect_Shutdown(int * effect_id)
{
	if (!effect_id)
	{
		return;
	}

	if (*effect_id >= 0)
	{
		SDL_DestroyHapticEffect(joystick_haptic, *effect_id);
	}

	*effect_id = -1;
}

static void
IN_Haptic_Effects_Shutdown(void)
{
	for (int i=0; i<HAPTIC_EFFECT_LIST_SIZE; i++)
	{
		last_haptic_effect[i].effect_volume = 0;
		last_haptic_effect[i].effect_duration = 0;
		last_haptic_effect[i].effect_delay = 0;
		last_haptic_effect[i].effect_attack = 0;
		last_haptic_effect[i].effect_fade = 0;
		last_haptic_effect[i].effect_x = 0;
		last_haptic_effect[i].effect_y = 0;
		last_haptic_effect[i].effect_z = 0;

		IN_Haptic_Effect_Shutdown(&last_haptic_effect[i].effect_id);
	}
}

static int
IN_Haptic_GetEffectId(int effect_volume, int effect_duration,
				int effect_delay, int effect_attack, int effect_fade,
				int effect_x, int effect_y, int effect_z)
{
	int i, haptic_volume;

	// check effects for reuse
	for (i=0; i < last_haptic_effect_size; i++)
	{
		if (
			last_haptic_effect[i].effect_volume != effect_volume ||
			last_haptic_effect[i].effect_duration != effect_duration ||
			last_haptic_effect[i].effect_delay != effect_delay ||
			last_haptic_effect[i].effect_attack != effect_attack ||
			last_haptic_effect[i].effect_fade != effect_fade ||
			last_haptic_effect[i].effect_x != effect_x ||
			last_haptic_effect[i].effect_y != effect_y ||
			last_haptic_effect[i].effect_z != effect_z)
		{
			continue;
		}

		return last_haptic_effect[i].effect_id;
	}

	/* create new effect */
	haptic_volume = joy_haptic_magnitude->value * effect_volume; // 32767 max strength;

	/*
	Com_Printf("%d: volume %d: %d ms %d:%d:%d ms speed: %.2f\n",
		last_haptic_effect_pos,  effect_volume, effect_duration,
		effect_delay, effect_attack, effect_fade,
		(float)effect_volume / effect_fade);
	*/

	// FIFO for effects
	last_haptic_effect_pos = (last_haptic_effect_pos + 1) % last_haptic_effect_size;
	IN_Haptic_Effect_Shutdown(&last_haptic_effect[last_haptic_effect_pos].effect_id);
	last_haptic_effect[last_haptic_effect_pos].effect_volume = effect_volume;
	last_haptic_effect[last_haptic_effect_pos].effect_duration = effect_duration;
	last_haptic_effect[last_haptic_effect_pos].effect_delay = effect_delay;
	last_haptic_effect[last_haptic_effect_pos].effect_attack = effect_attack;
	last_haptic_effect[last_haptic_effect_pos].effect_fade = effect_fade;
	last_haptic_effect[last_haptic_effect_pos].effect_x = effect_x;
	last_haptic_effect[last_haptic_effect_pos].effect_y = effect_y;
	last_haptic_effect[last_haptic_effect_pos].effect_z = effect_z;
	last_haptic_effect[last_haptic_effect_pos].effect_id = IN_Haptic_Effect_Init(
		effect_x, effect_y, effect_z,
		effect_duration, haptic_volume,
		effect_delay, effect_attack, effect_fade);

	return last_haptic_effect[last_haptic_effect_pos].effect_id;
}

// Keep it same with rumble rules, look for descriptions to rumble
// filtering in Controller_Rumble
static char *default_haptic_filter = (
	// skipped files should be before wider rule
	"!weapons/*grenlb "     // bouncing grenades don't have feedback
	"!weapons/*hgrenb "     // bouncing grenades don't have feedback
	"!weapons/*open "       // rogue's items don't have feedback
	"!weapons/*warn "       // rogue's items don't have feedback
	// any weapons that are not in previous list
	"weapons/ "
	// player{,s} effects
	"player/*land "         // fall without injury
	"player/*burn "
	"player/*pain "
	"player/*fall "
	"player/*death "
	"players/*burn "
	"players/*pain "
	"players/*fall "
	"players/*death "
	// environment effects
	"doors/ "
	"plats/ "
	"world/*dish  "
	"world/*drill2a "
	"world/*dr_ "
	"world/*explod1 "
	"world/*rocks "
	"world/*rumble  "
	"world/*quake  "
	"world/*train2 "
);

/*
 * name: sound name
 * filter: sound name rule with '*'
 * return false for empty filter
 */
static qboolean
Haptic_Feedback_Filtered_Line(const char *name, const char *filter)
{
	const char *current_filter = filter;

	// skip empty filter
	if (!*current_filter)
	{
		return false;
	}

	while (*current_filter)
	{
		char part_filter[MAX_QPATH];
		const char *name_part;
		const char *str_end;

		str_end = strchr(current_filter, '*');
		if (!str_end)
		{
			if (!strstr(name, current_filter))
			{
				// no such part in string
				return false;
			}
			// have such part
			break;
		}
		// copy filter line
		if ((str_end - current_filter) >= MAX_QPATH)
		{
			return false;
		}
		memcpy(part_filter, current_filter, str_end - current_filter);
		part_filter[str_end - current_filter] = 0;
		// place part in name
		name_part = strstr(name, part_filter);
		if (!name_part)
		{
			// no such part in string
			return false;
		}
		// have such part
		name = name_part + strlen(part_filter);
		// move to next filter
		current_filter = str_end + 1;
	}

	return true;
}

/*
 * name: sound name
 * filter: sound names separated by space, and '!' for skip file
 */
static qboolean
Haptic_Feedback_Filtered(const char *name, const char *filter)
{
	const char *current_filter = filter;

	while (*current_filter)
	{
		char line_filter[MAX_QPATH];
		const char *str_end;

		str_end = strchr(current_filter, ' ');
		// its end of filter
		if (!str_end)
		{
			// check rules inside line
			if (Haptic_Feedback_Filtered_Line(name, current_filter))
			{
				return true;
			}
			return false;
		}
		// copy filter line
		if ((str_end - current_filter) >= MAX_QPATH)
		{
			return false;
		}
		memcpy(line_filter, current_filter, str_end - current_filter);
		line_filter[str_end - current_filter] = 0;
		// check rules inside line
		if (*line_filter == '!')
		{
			// has invert rule
			if (Haptic_Feedback_Filtered_Line(name, line_filter + 1))
			{
				return false;
			}
		}
		else
		{
			if (Haptic_Feedback_Filtered_Line(name, line_filter))
			{
				return true;
			}
		}
		// move to next filter
		current_filter = str_end + 1;
	}
	return false;
}

/*
 * Haptic Feedback:
 *    effect_volume=0..SHRT_MAX
 *    effect{x,y,z} - effect direction
 *    effect{delay,attack,fade} - effect durations
 *    effect_distance - distance to sound source
 *    name - sound file name
 */
void
Haptic_Feedback(const char *name, int effect_volume, int effect_duration,
				int effect_delay, int effect_attack, int effect_fade,
				int effect_x, int effect_y, int effect_z, float effect_distance)
{
	float max_distance = joy_haptic_distance->value;

	if (!joystick_haptic || joy_haptic_magnitude->value <= 0 ||
		max_distance <= 0 || /* skip haptic if distance is negative */
		effect_distance > max_distance ||
		effect_volume <= 0 || effect_duration <= 0 ||
		last_haptic_effect_size <= 0) /* haptic but without slots? */
	{
		return;
	}

	/* combine distance and volume */
	effect_volume *= (max_distance - effect_distance) / max_distance;

	if (last_haptic_volume != (int)(joy_haptic_magnitude->value * 16))
	{
		IN_Haptic_Effects_Shutdown();
		IN_Haptic_Effects_Init();
	}

	last_haptic_volume = joy_haptic_magnitude->value * 16;

	if (Haptic_Feedback_Filtered(name, haptic_feedback_filter->string))
	{
		int effect_id;

		effect_id = IN_Haptic_GetEffectId(effect_volume, effect_duration,
			effect_delay, effect_attack, effect_fade,
			effect_x, effect_y, effect_z);

		if (effect_id == -1)
		{
			/* have rumble used some slots in haptic effect list?,
			 * ok, use little bit less haptic effects at the same time*/
			IN_Haptic_Effects_Shutdown();
			last_haptic_effect_size --;
			Com_Printf("%d haptic effects at the same time\n", last_haptic_effect_size);
			return;
		}

		SDL_RunHapticEffect(joystick_haptic, effect_id, 1);
	}
}

/*
 * Controller_Rumble:
 *	name = sound file name
 *	effect_volume = 0..USHRT_MAX
 *	effect_duration is in ms
 *	source = origin of audio
 *	from_player = if source is the client (player)
 */
void
Controller_Rumble(const char *name, vec3_t source, qboolean from_player,
		unsigned int duration, unsigned short int volume)
{
	vec_t intens = 0.0f, low_freq = 1.0f, hi_freq = 1.0f, dist_prop;
	unsigned short int max_distance = 4;
	unsigned int effect_volume;

	if (!show_haptic || !controller || joy_haptic_magnitude->value <= 0
		|| volume == 0 || duration == 0)
	{
		return;
	}

	if (strstr(name, "weapons/"))
	{
		intens = 1.75f;

		if (strstr(name, "/blastf") || strstr(name, "/hyprbf") || strstr(name, "/nail"))
		{
			intens = 0.125f;	// dampen blasters and nailgun's fire
			low_freq = 0.7f;
			hi_freq = 1.2f;
		}
		else if (strstr(name, "/shotgf") || strstr(name, "/rocklf"))
		{
			low_freq = 1.1f;	// shotgun & RL shouldn't feel so weak
			duration *= 0.7;
		}
		else if (strstr(name, "/sshotf"))
		{
			duration *= 0.6;	// the opposite for super shotgun
		}
		else if (strstr(name, "/machgf") || strstr(name, "/disint"))
		{
			intens = 1.125f;	// machine gun & disruptor fire
		}
		else if (strstr(name, "/grenlb") || strstr(name, "/hgrenb")	// bouncing grenades
			|| strstr(name, "open") || strstr(name, "warn"))	// rogue's items
		{
			return;	// ... don't have feedback
		}
		else if (strstr(name, "/plasshot"))	// phalanx cannon
		{
			intens = 1.0f;
			hi_freq = 0.3f;
			duration *= 0.5;
		}
		else if (strstr(name, "x"))		// explosions...
		{
			low_freq = 1.1f;
			hi_freq = 0.9f;
			max_distance = 550;		// can be felt far away
		}
		else if (strstr(name, "r"))		// reloads & ion ripper fire
		{
			low_freq = 0.1f;
			hi_freq = 0.6f;
		}
	}
	else if (strstr(name, "player/land"))
	{
		intens = 2.2f;	// fall without injury
		low_freq = 1.1f;
	}
	else if (strstr(name, "player/") || strstr(name, "players/"))
	{
		low_freq = 1.2f;	// exaggerate player damage
		if (strstr(name, "/burn") || strstr(name, "/pain100") || strstr(name, "/pain75"))
		{
			intens = 2.4f;
		}
		else if (strstr(name, "/fall") || strstr(name, "/pain50") || strstr(name, "/pain25"))
		{
			intens = 2.7f;
		}
		else if (strstr(name, "/death"))
		{
			intens = 2.9f;
		}
	}
	else if (strstr(name, "doors/"))
	{
		intens = 0.125f;
		low_freq = 0.4f;
		max_distance = 280;
	}
	else if (strstr(name, "plats/"))
	{
		intens = 1.0f;			// platforms rumble...
		max_distance = 200;		// when player near them
	}
	else if (strstr(name, "world/"))
	{
		max_distance = 3500;	// ambient events
		if (strstr(name, "/dish") || strstr(name, "/drill2a") || strstr(name, "/dr_")
			|| strstr(name, "/explod1") || strstr(name, "/rocks")
			|| strstr(name, "/rumble"))
		{
			intens = 0.28f;
			low_freq = 0.7f;
		}
		else if (strstr(name, "/quake"))
		{
			intens = 0.67f;		// (earth)quakes are more evident
			low_freq = 1.2f;
		}
		else if (strstr(name, "/train2"))
		{
			intens = 0.28f;
			max_distance = 290;	// just machinery
		}
	}

	if (intens == 0.0f)
	{
		return;
	}

	if (from_player)
	{
		dist_prop = 1.0f;
	}
	else
	{
		dist_prop = VectorLength(source);
		if (dist_prop > max_distance)
		{
			return;
		}
		dist_prop = (max_distance - dist_prop) / max_distance;
	}

	if (gyro_enabled)
	{
		low_freq *= 0.3;
		hi_freq *= 0.7;
	}

	effect_volume = joy_haptic_magnitude->value * intens * dist_prop * volume;
	low_freq = Q_min(effect_volume * low_freq, USHRT_MAX);
	hi_freq = Q_min(effect_volume * hi_freq, USHRT_MAX);

	// Com_Printf("%-29s: vol %5u - %4u ms - dp %.3f l %5.0f h %5.0f\n",
	//	name, effect_volume, duration, dist_prop, low_freq, hi_freq);

	if (!SDL_RumbleGamepad(controller, low_freq, hi_freq, duration))
	{
		if (!joystick_haptic)
		{
			/* no haptic, some other reason of error */
			return;
		}

		/* All haptic/force feedback slots are busy, try to clean up little bit. */
		IN_Haptic_Effects_Shutdown();
	}
}

/*
 * Gyro calibration functions, called from menu
 */
void
StartCalibration(void)
{
#ifdef NO_SDL_GYRO
	ImuJoy_ResetSamples();
#endif
	IN_GYRO_ResetSamples();
	updates_countdown = 300;
	countdown_reason = REASON_GYROCALIBRATION;
}

qboolean
IsCalibrationZero(void)
{
	return (!gyro_calibration_x->value && !gyro_calibration_y->value && !gyro_calibration_z->value);
}

static void
IN_InitGyro(void)
{
#ifdef NO_SDL_GYRO
	ImuJoy_ResetSamples();
#endif
	IN_GYRO_ResetState();
	gyro_active = (gyro_mode->value == 2 || gyro_mode->value == 3);
	IN_GYRO_UpdateGyroSpace(gyro_space->value);
	IN_GYRO_UpdateLocalRoll(gyro_local_roll->value);
	IN_GYRO_UpdateTightening(gyro_tightening->value);
	IN_GYRO_UpdateSmoothing(gyro_smoothing->value);
	IN_GYRO_UpdateSmoothingWindow(gyro_smoothing_window->value);
	IN_GYRO_UpdateAcceleration(gyro_acceleration->value);
	IN_GYRO_UpdateAccelMult(gyro_accel_multiplier->value);
	IN_GYRO_UpdateAccelThresh(gyro_accel_lower_thresh->value,
							  gyro_accel_upper_thresh->value);
	IN_GYRO_UpdateSensitivity(gyro_pitchsensitivity->value,
							  gyro_yawsensitivity->value);
	float accel_magnitude = gyro_calibration_a->value + GYRO_DEFAULT_ACCEL;
	vec3_t gyro_offset = {gyro_calibration_x->value, gyro_calibration_y->value,
						  gyro_calibration_z->value};
	IN_GYRO_UpdateCalibration(accel_magnitude, gyro_offset);
}

/*
 * Steps after calling SDL_OpenHapticFrom...()
 */
static void
IN_Haptic_Prepare(void)
{
	if (joystick_haptic &&
		(SDL_GetHapticFeatures(joystick_haptic) & SDL_HAPTIC_SINE) == 0)
	{
		/* Disable haptic for joysticks/mice without SINE */
		SDL_CloseHaptic(joystick_haptic);
		joystick_haptic = NULL;
	}

	if (joystick_haptic)
	{
		IN_Haptic_Effects_Info();
		show_haptic = true;
	}
}

/*
 * Helper functions for Gyro initialization.
 * Their nature depend on NO_SDL_GYRO.
 */

#ifndef NO_SDL_GYRO

static inline void
IN_Joy_IMU_Treatment(SDL_Joystick *joystick, const char* joystick_name, SDL_JoystickID joy_id)
{
	SDL_CloseJoystick(joystick);
	joystick = NULL;
	Com_Printf ("Skipping IMU device.\n");
}

static inline void
IN_Gyro_and_LED_Enabling(void)
{
	if (!controller) return;

	const qboolean found_gyro =
		SDL_GamepadHasSensor(controller, SDL_SENSOR_GYRO)
		&& SDL_SetGamepadSensorEnabled(
			controller, SDL_SENSOR_GYRO, true);

	const qboolean found_accel =
		SDL_GamepadHasSensor(controller, SDL_SENSOR_ACCEL)
		&& SDL_SetGamepadSensorEnabled(
			controller, SDL_SENSOR_ACCEL, true);

	if (found_gyro && found_accel)
	{
		show_gyro = true;
		Com_Printf("Sensors enabled: Gyro at %.2f Hz, Accelerometer at %.2f Hz\n",
			SDL_GetGamepadSensorDataRate(controller, SDL_SENSOR_GYRO),
			SDL_GetGamepadSensorDataRate(controller, SDL_SENSOR_ACCEL));
	}
	else
	{
		Com_Printf("Sensors not found:");
		if (!found_gyro)	Com_Printf(" Gyro");
		if (!found_gyro && !found_accel)	Com_Printf(",");
		if (!found_accel)	Com_Printf(" Accelerometer");
		Com_Printf("\n");

		// Both are required for gyro support, so disable them completely.
		SDL_SetGamepadSensorEnabled(controller, SDL_SENSOR_GYRO, false);
		SDL_SetGamepadSensorEnabled(controller, SDL_SENSOR_ACCEL, false);
	}

	const bool hasLED = SDL_GetBooleanProperty( SDL_GetGamepadProperties(controller),
			SDL_PROP_JOYSTICK_CAP_RGB_LED_BOOLEAN, false );
	if (hasLED)
	{
		SDL_SetGamepadLED(controller, 0, 80, 0);	// green light
	}
}

static inline qboolean
IN_GameController_Verify_Init_Complete(void)
{
	return show_gamepad;
}

#else	// with NO_SDL_GYRO

static inline void
IN_Joy_IMU_Treatment(SDL_Joystick *joystick, const char* joystick_name, SDL_JoystickID joy_id)
{
	// If it's not a Left JoyCon, use it as Gyro
	const qboolean using_imu = !imu_joystick &&
		!( strstr(joystick_name, "Joy-Con") && strstr(joystick_name, "L") );
	Com_Printf ("IMU device found... ");
	SDL_CloseJoystick(joystick);
	joystick = NULL;

	if (using_imu)
	{
		imu_joystick = SDL_OpenJoystick(joy_id);
		if (imu_joystick)
		{
			show_gyro = true;
			Com_Printf ("using it as Gyro sensor.\n");
		}
		else
		{
			Com_Printf ("\nCouldn't open IMU: %s.\n", SDL_GetError());
		}
	}
	else
	{
		Com_Printf ("skipping.\n");
	}
}

static inline void
IN_Gyro_and_LED_Enabling(void)
{
	// Unavailable in this case
}

static inline qboolean
IN_GameController_Verify_Init_Complete(void)
{
	return (show_gamepad && show_gyro);
}

#endif	// NO_SDL_GYRO

/*
 * A controller's name for the console, up to its first control character: the name is the device's own, and a line
 * break in it would begin a line that looks like one of ours.
 */
static const char *
IN_PadName(const char *name)
{
	static char shown[128];
	const byte *c = (const byte *)(name ? name : "");
	size_t n = 0;

	/* 0xc2 and up to 0x9f are the control characters above ASCII */
	while (n < sizeof(shown) - 1 && c[n] >= ' ' && c[n] != 0x7f && !(c[n] == 0xc2 && c[n + 1] < 0xa0))
	{
		shown[n] = c[n];
		n++;
	}

	shown[n] = '\0';
	return shown;
}

/*
 * Game Controller initialization
 */
static void
IN_Controller_Init(qboolean notify_user)
{
	int numjoysticks, joy_num, i;
	char controllerdb[MAX_OSPATH] = {0};
	SDL_Joystick *joystick = NULL;
	bool is_controller = false;

	cvar_t *cvar = Cvar_Get("in_initjoy", "1", CVAR_NOSET);
	joy_num = (int)cvar->value;
	if (joy_num < 1) return;

	if (notify_user) Com_Printf("- Gamepad init attempt -\n");

	if (!SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC))
	{
		if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC))
		{
			Com_Printf ("Couldn't init SDL Gamepad: %s.\n", SDL_GetError());
			return;
		}
	}

	SDL_JoystickID *joysticks = SDL_GetJoysticks(&numjoysticks);

	// kept until the next look, for IN_PadAdded
	SDL_free(pads_seen);
	pads_seen = joysticks;
	num_pads_seen = joysticks ? numjoysticks : 0;

	if (joysticks != NULL)
	{
		Com_Printf ("%i joysticks were found.\n", numjoysticks);
	}

	if (numjoysticks == 0)
	{
		joystick_haptic = SDL_OpenHapticFromMouse();
		IN_Haptic_Prepare();
		return;
	}

	if (touch_joy_id && numjoysticks == 1 && joysticks[0] == touch_joy_id)
	{
		Com_Printf("No controller is connected, only the touch controls are there.\n");
	}

	for (const char* rawPath = FS_GetNextRawPath(NULL); rawPath != NULL; rawPath = FS_GetNextRawPath(rawPath))
	{
		snprintf(controllerdb, MAX_OSPATH, "%s/gamecontrollerdb.txt", rawPath);
		int nummappings = SDL_AddGamepadMappingsFromFile(controllerdb);
		if (nummappings > 0)
			Com_Printf ("%d mappings loaded from gamecontrollerdb.txt\n", nummappings);
	}

	// A physical gamepad is preferred over the touch controls, one that only the mappings above know too
	bool physical = false;

	for (i = 0; joysticks != NULL && i < numjoysticks; i++)
	{
		if (joysticks[i] != touch_joy_id && SDL_IsGamepad(joysticks[i]))
		{
			physical = true;
		}
	}

#if defined(__APPLE__) && (TARGET_OS_TV || (defined(TARGET_OS_VISION) && TARGET_OS_VISION && TARGET_OS_SIMULATOR))
	// and a gamepad over the tvOS simulator's own
	bool other_pad = false;

	for (i = 0; joysticks != NULL && i < numjoysticks; i++)
	{
		if (SDL_IsGamepad(joysticks[i]) && !IN_IsTVSimulatorPad(joysticks[i]))
		{
			other_pad = true;
		}
	}
#endif

	if (joy_num > numjoysticks) joy_num = 1;
	joy_num--;
	i = joy_num;
	do
	{
		if (physical && touch_joy_id && joysticks[i] == touch_joy_id)
		{
			Com_Printf ("Skipping the touch controls, a gamepad is connected.\n");
			goto next_joy;
		}

#if defined(__APPLE__) && (TARGET_OS_TV || (defined(TARGET_OS_VISION) && TARGET_OS_VISION && TARGET_OS_SIMULATOR))
		if (other_pad && IN_IsTVSimulatorPad(joysticks[i]))
		{
			Com_Printf ("Skipping joystick %d, the " IN_SIMULATOR_OS " simulator's own gamepad: another gamepad is connected.\n", i+1);
			goto next_joy;
		}
#endif

		joystick = SDL_OpenJoystick(joysticks[i]);
		if (!joystick)
		{
			Com_Printf ("Couldn't open joystick %d: %s.\n", i+1, SDL_GetError());
			goto next_joy;	// try next joystick
		}

		const char* joystick_name = SDL_GetJoystickName(joystick);

		/* NULL for a slot in Steam's file of virtual gamepads that gives no name */
		if (!joystick_name)
		{
			joystick_name = "";
		}

		const size_t name_len = strlen(joystick_name);

		Com_Printf ("Trying joystick %d, '%s'\n", i+1, IN_PadName(joystick_name));

		// Ugly hack to detect IMU-only devices - works for Switch controllers at least
		if ( name_len > 6 && strstr(joystick_name + name_len - 6, "IMU") )
		{
			IN_Joy_IMU_Treatment(joystick, joystick_name, joysticks[i]);
			goto next_joy;
		}

		Com_DPrintf ("Buttons = %d, Axes = %d, Hats = %d\n", SDL_GetNumJoystickButtons(joystick),
				SDL_GetNumJoystickAxes(joystick), SDL_GetNumJoystickHats(joystick));
		is_controller = SDL_IsGamepad(joysticks[i]);

		if (!is_controller)
		{
			char joystick_guid[65] = {0};
			char plain[128];
			SDL_GUID guid = SDL_GetJoystickGUIDForID(joysticks[i]);
			SDL_GUIDToString(guid, joystick_guid, 64);

			/* The name is one field of a value in single quotes. The letters and digits of ASCII and -._() stay.
			   The others, a quote, a comma and the colon of a "hint:" among them, become spaces, as SDL does with
			   a comma, so the words stay apart; so does each byte from 0x80 up, of which condump writes seven bits
			   (0xa7 is a quote then). SDL finds a mapping by its GUID, whatever the name is. */
			Q_strlcpy(plain, IN_PadName(joystick_name), sizeof(plain));

			for (char *c = plain; *c; c++)
			{
				if (((byte)*c & 0x80) || (!isalnum((byte)*c) && !strchr("-._()", *c)))
				{
					*c = ' ';
				}
			}

			Com_Printf ("To identify joystick as Gamepad, provide its config by either:\n"
				" * Putting 'gamecontrollerdb.txt' file in your game directory.\n"
				" * Or setting SDL_GAMECONTROLLERCONFIG environment variable. E.g.:\n");
			Com_Printf ("SDL_GAMECONTROLLERCONFIG='%s,%s,leftx:a0,lefty:a1,rightx:a2,righty:a3,back:b1,...'\n", joystick_guid, plain);
		}

		SDL_CloseJoystick(joystick);
		joystick = NULL;

		if (is_controller && !controller)
		{
			controller = SDL_OpenGamepad(joysticks[i]);
			if (!controller)
			{
				Com_Printf("SDL Gamepad error: %s.\n", SDL_GetError());
				goto next_joy;	// try next joystick
			}

			show_gamepad = true;
			Com_Printf("Enabled as Gamepad.\n");

			touch_in_use = (touch_joy_id && joysticks[i] == touch_joy_id);

			if (touch_joy_id)
			{
				Com_Printf("Gamepad in use: '%s'%s\n", IN_PadName(SDL_GetGamepadName(controller)),
					touch_in_use ? "" : ", the touch controls are idle.");
			}

			Com_DPrintf("SDL mapping: %s\n", SDL_GetGamepadMapping(controller));
			IN_Gyro_and_LED_Enabling();

			joystick_haptic = SDL_OpenHapticFromJoystick(SDL_GetGamepadJoystick(controller));
			IN_Haptic_Prepare();

			const bool hasRumble = SDL_GetBooleanProperty( SDL_GetGamepadProperties(controller),
					SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false );
			if (hasRumble)
			{
				show_haptic = true;
				Com_Printf("Rumble support available.\n");
			}
			else
			{
				Com_Printf("Gamepad doesn't support rumble.\n");
			}

			if (show_gyro && IsCalibrationZero())
			{
				Com_Printf("NOTE: Gyro calibration might be required!\n");
			}
		}

next_joy:
		if (IN_GameController_Verify_Init_Complete()) break;
		i++;
		if (i == numjoysticks) i = 0;
	}
	while (i != joy_num);

	/* a physical controller with no binding of the person's gets the defaults (TASK333) */
	if (controller)
	{
		Key_PadAutoBind(!touch_in_use);
	}

	IN_GamepadLabels_Changed();
	IN_GamepadConfirm_Changed();
	IN_GamepadTrigger_Changed();
	IN_InitGyro();
}

/* Joysticks that come and go, down to IN_PadCountdownEnds: the unit tests build this part, IN_Controller_Init,
   IN_Controller_Shutdown, IN_PadName and IN_TouchShown (pad_plug.inc, Makefile) */
static qboolean
IN_PadSeen(SDL_JoystickID id)
{
	for (int i = 0; i < num_pads_seen; i++)
	{
		if (pads_seen[i] == id)
		{
			return true;
		}
	}

	return false;
}

/*
 * SDL has a joystick more. The gamepad in use stays, but a physical one is preferred over the touch controls: then
 * IN_Controller_Init looks again when the countdown ends. In the countdown of the start that is only for one it has not
 * looked at yet: iOS lists no controller at the first question and tells of a paired one shortly after it (FIX331).
 */
static void
IN_PadAdded(SDL_JoystickID id)
{
	const qboolean seen = IN_PadSeen(id);

	if (!seen && id != touch_joy_id)
	{
		Com_Printf("Controller connected: '%s'\n", IN_PadName(SDL_GetJoystickNameForID(id)));
	}

	if (!controller || (touch_in_use && id != touch_joy_id)
#if defined(__APPLE__) && (TARGET_OS_TV || (defined(TARGET_OS_VISION) && TARGET_OS_VISION && TARGET_OS_SIMULATOR))
		/* and a gamepad over the tvOS simulator's own */
		|| (IN_IsTVSimulatorPad(SDL_GetJoystickID(SDL_GetGamepadJoystick(controller))) && !IN_IsTVSimulatorPad(id))
#endif
		)
	{
		// This should be lower, but some controllers just don't want to get detected by the OS
		updates_countdown = 100;
		countdown_reason = REASON_CONTROLLERINIT;
		pad_waits |= !first_init || !seen;
	}
}

/* The gamepad in use is gone: the game pauses, and another one, or the touch controls, is in use at once. */
static void
IN_PadRemoved(SDL_JoystickID id)
{
	if (controller && id == SDL_GetJoystickID(SDL_GetGamepadJoystick(controller)))
	{
		Cvar_SetValue("paused", 1);
		IN_Controller_Shutdown(true);
		IN_Controller_Init(false);
	}
}

static void
IN_PadCountdownEnds(void)
{
	first_init = false;

	if (pad_waits)
	{
		pad_waits = false;
		IN_Controller_Shutdown(false);
		IN_Controller_Init(true);
	}
}

/* The speeds of joy_sensitivity, down to IN_MatchJoyPreset: the unit tests build this part (joy_preset.inc, Makefile) */
typedef struct
{
	float yawspeed;
	float pitchspeed;
	float extra_yawspeed;
	float extra_pitchspeed;
	float ramp_time;
} joy_preset_t;

static const joy_preset_t joy_presets[] = {
	[0] = {   0.0f,   0.0f,   0.0f,   0.0f, 0.00f },
	[1] = {  50.0f,  50.0f,  60.0f,   0.0f, 0.50f },
	[2] = {  80.0f,  50.0f, 150.0f, 120.0f, 0.30f },
	[3] = { 160.0f, 120.0f, 220.0f,   0.0f, 0.35f }, // Default
	[4] = { 240.0f, 200.0f, 220.0f,   0.0f, 0.30f },
	[5] = { 380.0f, 240.0f,   0.0f,   0.0f, 0.00f },
	[6] = { 450.0f, 300.0f,   0.0f,   0.0f, 0.00f },
	[7] = { 500.0f, 500.0f,   0.0f,   0.0f, 0.00f },
	[8] = { 720.0f, 720.0f,   0.0f,   0.0f, 0.00f },
};

static const char *const joy_speeds[] = {
	"joy_yawspeed", "joy_pitchspeed", "joy_extra_yawspeed", "joy_extra_pitchspeed", "joy_ramp_time"
};

/* the player's joy_sensitivity, also while a server's is in force */
static float joy_own_sensitivity;

/*
 * The five are whose joy_sensitivity is: a server's are for the session, and config.cfg keeps the player's (FIX482).
 */
static void
IN_WriteJoyPreset(void)
{
	static const int final_preset = ARRLEN(joy_presets) - 1;
	const int i = lroundf(Q_clamp(joy_sensitivity->value, 0, final_preset));
	/* no preset has a sign: the player's own stays, also under a server's, and a server's goes, as with "pitch speed"
	   (FIX443, TASK379) */
	const float sign = Q_signf(Cvar_PlayersNumber("joy_pitchspeed"));

	joy_sensitivity->modified = false;

	if (!Cvar_ServerWrote("joy_sensitivity"))
	{
		joy_own_sensitivity = joy_sensitivity->value;
	}

	if (first_init) return;

	Cvar_SetValueFrom("joy_yawspeed", joy_presets[i].yawspeed, "joy_sensitivity");
	Cvar_SetValueFrom("joy_pitchspeed", joy_presets[i].pitchspeed * sign, "joy_sensitivity");
	Cvar_SetValueFrom("joy_extra_yawspeed", joy_presets[i].extra_yawspeed, "joy_sensitivity");
	Cvar_SetValueFrom("joy_extra_pitchspeed", joy_presets[i].extra_pitchspeed, "joy_sensitivity");
	Cvar_SetValueFrom("joy_ramp_time", joy_presets[i].ramp_time, "joy_sensitivity");
}

/*
 * A line changed joy_sensitivity. Where a server's went and the player's own number is back, typed or out of the
 * config files that the end of a connection runs, the speeds are the ones that the player had with it, which they may
 * have set one by one, and not the preset's.
 */
static void
IN_JoySensitivityChanged(void)
{
	if (Cvar_ServerWrote("joy_sensitivity") || joy_sensitivity->value != joy_own_sensitivity)
	{
		IN_WriteJoyPreset();
		return;
	}

	joy_sensitivity->modified = false;

	for (int i = 0; i < ARRLEN(joy_speeds); i++)
	{
		if (Cvar_ServerReplaced(joy_speeds[i])[0])
		{
			Cvar_PutBack(joy_speeds[i], va("%s", Cvar_ServerReplaced(joy_speeds[i])), TEXT_PLAYER);
		}
	}
}

/*
 * The menu's item: the speeds are the player's, and saved, also over a server's (FIX443). The slider has written
 * joy_sensitivity. "custom", in its place, names no number, so a server's goes there too.
 */
void
IN_ApplyJoyPreset(void)
{
	if (Cvar_ServerWrote("joy_sensitivity"))
	{
		Cvar_SetValueByPlayer("joy_sensitivity", joy_own_sensitivity);
	}

	IN_WriteJoyPreset();
}

/* The preset with these five speeds, the pitch without its sign; -1: none has them. */
#define EQF(a, b) (fabsf((a) - (b)) < 1.0e-6f)
static int
IN_JoyPresetOf(float yaw, float pitch, float extra_yaw, float extra_pitch, float ramp)
{
	for (int i = 0; i < ARRLEN(joy_presets); i++)
	{
		if (EQF(joy_presets[i].yawspeed, yaw)
			&& EQF(joy_presets[i].pitchspeed, fabsf(pitch))
			&& EQF(joy_presets[i].extra_yawspeed, extra_yaw)
			&& EQF(joy_presets[i].extra_pitchspeed, extra_pitch)
			&& EQF(joy_presets[i].ramp_time, ramp))
		{
			return i;
		}
	}

	return -1;
}

/*
 * Whether the five speeds are a preset's, for the menu's slider, which shows joy_sensitivity: a server's number too,
 * while its preset is in force. The number follows the player's own speeds alone, and is the player's then: where a
 * server named the speeds themselves the page shows "custom" (FIX482). So it does where the player's own are of no
 * preset, whatever a server has put in force: a step writes over them, and "custom" asks first (TASK384).
 */
qboolean
IN_MatchJoyPreset(void)
{
	const float number = joy_sensitivity->value;
	/* a line has just written it: IN_Update gives the sticks its speeds, and the old ones do not take it back */
	const qboolean waits = joy_sensitivity->modified;
	int i;

	if (IN_JoyPresetOf(Cvar_PlayersNumber("joy_yawspeed"), Cvar_PlayersNumber("joy_pitchspeed"),
		Cvar_PlayersNumber("joy_extra_yawspeed"), Cvar_PlayersNumber("joy_extra_pitchspeed"),
		Cvar_PlayersNumber("joy_ramp_time")) < 0)
	{
		return false;
	}

	if (waits)
	{
		return true;
	}

	i = IN_JoyPresetOf(joy_yawspeed->value, joy_pitchspeed->value,
		joy_extra_yawspeed->value, joy_extra_pitchspeed->value, joy_ramp_time->value);

	if (i < 0)
	{
		return false;
	}

	if (number == i || (Cvar_ServerWrote("joy_sensitivity") && lroundf(Q_clamp(number, 0, ARRLEN(joy_presets) - 1)) == i))
	{
		return true;
	}

	for (int k = 0; k < ARRLEN(joy_speeds); k++)
	{
		if (Cvar_ServerWrote(joy_speeds[k]))
		{
			return false;
		}
	}

	Cvar_PutBack("joy_sensitivity", va("%d", i), TEXT_PLAYER);
	joy_sensitivity->modified = false;
	joy_own_sensitivity = i;
	return true;
}
#undef EQF

#ifdef YQ2_INPUT_PROBE
/*
 * Test builds only (TASK23, built with -DYQ2_INPUT_PROBE): input without
 * hands, since simctl cannot press a controller button.
 *   in_probe pad                  attaches an SDL virtual gamepad, which
 *                                 the engine finds as any controller
 *                                 plugged in after the start
 *   in_probe pad off              detaches it, as one that is turned off
 *   in_probe button <name> <0|1>  presses or releases its button (SDL's
 *                                 names: a, b, x, y, start, dpup, ...)
 *   in_probe axis <name> <value>  moves its axis (leftx, righty, ...)
 *   in_probe key <name> <0|1>     pushes the key event of a scancode (Up,
 *                                 Down, Left, Right, Return, Escape: the
 *                                 Siri Remote as keys)
 *   in_probe key <name> 1 <char>  and the character that it types behind it,
 *                                 as with text input on (FIX580)
 *   in_probe text <string>        types the characters as text input (a menu field)
 *   in_probe pads                 lists the joysticks SDL has, and which
 *                                 one is the engine's gamepad
 *   in_probe state                prints where input goes, the player's
 *                                 origin, view angles, gun, crouch and
 *                                 layouts, the right trigger as the
 *                                 engine reads it and what the command
 *                                 buffer still holds
 *   in_probe mark                 keeps those values; "in_probe expect
 *                                 <field>" then says whether one changed
 *                                 (gunframe, gun, duck, z, layouts, dest,
 *                                 ammo)
 *   in_probe bound <key>          prints a key's binding
 *   in_probe script <file>        runs a file one line a frame (TASK182)
 *
 * A key's bound command is appended to the end of the command buffer
 * (Key_Event), and "wait" leaves the rest of an exec'd file in the
 * buffer: a press inside an exec'd file with waits after it runs its
 * command only after the whole file. "script" feeds a line only when the
 * buffer is empty, so a press's command runs in the frame after it, as
 * when a person presses it; "wait <n>" there counts n frames.
 */
extern sizebuf_t cmd_text; /* src/common/cmdparser.c */

static SDL_Joystick *probe_joy;
static char *probe_script, *probe_next;
static int probe_frames;
static int probe_mark[7];
static int probe_log;

static void
IN_Probe_Values(int *v)
{
	v[0] = cl.frame.playerstate.gunframe;
	v[1] = cl.frame.playerstate.gunindex;
	v[2] = (cl.frame.playerstate.pmove.pm_flags & PMF_DUCKED) != 0;
	v[3] = cl.frame.playerstate.pmove.origin[2] / 8;
	v[4] = cl.frame.playerstate.stats[STAT_LAYOUTS];
	v[5] = cls.key_dest;
	v[6] = cl.frame.playerstate.stats[STAT_AMMO];
}

/* called once a frame from IN_Update */
static void
IN_Probe_Frame(void)
{
	char line[256];
	size_t n;
	static int last_x = 1, last_y = 1, last_dest = -1;

	/* FIX382: the stick value the engine would apply, on every change */
	if (probe_log && (joystick_left_x != last_x || joystick_left_y != last_y || cls.key_dest != last_dest))
	{
		last_x = joystick_left_x;
		last_y = joystick_left_y;
		last_dest = cls.key_dest;
		Com_Printf("in_probe: stick left_x %d left_y %d key_dest %d paused %d touch_in_use %d hidden %d\n",
				last_x, last_y, last_dest, (int)cl_paused->value, touch_in_use, touch.hidden);
	}

	if (!probe_next || cmd_text.cursize)
	{
		return;
	}

	if (probe_frames > 0)
	{
		probe_frames--;
		return;
	}

	probe_next += strspn(probe_next, "\r\n");

	if (!*probe_next)
	{
		Com_Printf("in_probe: script done\n");
		free(probe_script);
		probe_script = probe_next = NULL;
		return;
	}

	n = strcspn(probe_next, "\r\n");
	Q_strlcpy(line, probe_next, n + 1 < sizeof(line) ? n + 1 : sizeof(line));
	probe_next += n;

	if (!strncmp(line, "wait", 4) && (line[4] == ' ' || !line[4]))
	{
		probe_frames = line[4] ? (int)strtol(line + 5, NULL, 10) : 1;
	}
	else if (line[0] && strncmp(line, "//", 2))
	{
		Cbuf_AddText(line);
		Cbuf_AddText("\n");
	}
}

static void
IN_Probe_f(void)
{
	const char *what = Cmd_Argv(1);

	if (!strcmp(what, "pad"))
	{
		SDL_VirtualJoystickDesc desc;
		SDL_JoystickID id;

		if (!strcmp(Cmd_Argv(2), "off"))
		{
			id = probe_joy ? SDL_GetJoystickID(probe_joy) : 0;
			SDL_CloseJoystick(probe_joy);
			probe_joy = NULL;
			Com_Printf("in_probe: pad %s\n", id && SDL_DetachVirtualJoystick(id) ? "detached" : "not there");
			return;
		}

		if (!probe_joy)
		{
			if (!SDL_WasInit(SDL_INIT_GAMEPAD) && !SDL_Init(SDL_INIT_GAMEPAD))
			{
				Com_Printf("in_probe: no gamepad subsystem: %s\n", SDL_GetError());
				return;
			}

			SDL_INIT_INTERFACE(&desc);
			desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
			desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
			desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
			desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
			desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
			desc.name = "in_probe pad";
			id = SDL_AttachVirtualJoystick(&desc);
			probe_joy = id ? SDL_OpenJoystick(id) : NULL;
		}

		Com_Printf("in_probe: pad %s\n", probe_joy ? "attached" : SDL_GetError());
	}
	else if (!strcmp(what, "button") || !strcmp(what, "axis"))
	{
		int b = what[0] == 'b';
		int v = (int)strtol(Cmd_Argv(3), NULL, 10);
		int i = b ? (int)SDL_GetGamepadButtonFromString(Cmd_Argv(2))
			: (int)SDL_GetGamepadAxisFromString(Cmd_Argv(2));

		if (!probe_joy || i < 0)
		{
			Com_Printf("in_probe: no pad, or no %s '%s'\n", what, Cmd_Argv(2));
			return;
		}

		if (b)
		{
			int k = (i == SDL_GAMEPAD_BUTTON_START) ? K_ESCAPE : K_JOY_FIRST_BTN + i;

			SDL_SetJoystickVirtualButton(probe_joy, i, v != 0);
			Com_Printf("in_probe: button %s %s, key %s, bound to \"%s\"\n", Cmd_Argv(2),
					v ? "down" : "up", Key_KeynumToString(k), keybindings[k] ? keybindings[k] : "");
		}
		else
		{
			SDL_SetJoystickVirtualAxis(probe_joy, i, (Sint16)v);
			Com_Printf("in_probe: axis %s %d\n", Cmd_Argv(2), v);
		}
	}
	else if (!strcmp(what, "key"))
	{
		SDL_Event ev;
		SDL_Scancode sc = SDL_GetScancodeFromName(Cmd_Argv(2));
		int down = strtol(Cmd_Argv(3), NULL, 10) != 0;

		if (sc == SDL_SCANCODE_UNKNOWN)
		{
			Com_Printf("in_probe: no scancode '%s'\n", Cmd_Argv(2));
			return;
		}

		SDL_zero(ev);
		ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		ev.key.timestamp = SDL_GetTicksNS();
		ev.key.which = 1; /* a keyboard's: 0 is the on-screen one, or a release SDL made up */
		ev.key.scancode = sc;
		ev.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
		ev.key.down = down;
		SDL_PushEvent(&ev);

		/* the character that it types, as with text input on (FIX580) */
		if (down && Cmd_Argc() > 4)
		{
			static char text[2];

			text[0] = Cmd_Argv(4)[0];
			SDL_zero(ev);
			ev.type = SDL_EVENT_TEXT_INPUT;
			ev.text.text = text;
			SDL_PushEvent(&ev);
		}

		Com_Printf("in_probe: key %s %s\n", Cmd_Argv(2), down ? "down" : "up");
	}
	else if (!strcmp(what, "nokbd"))
	{
		probe_nokbd = (int)strtol(Cmd_Argv(2), NULL, 10);
		Com_Printf("in_probe: nokbd %d\n", probe_nokbd);
	}
	else if (!strcmp(what, "log"))
	{
		probe_log = (int)strtol(Cmd_Argv(2), NULL, 10);
		Com_Printf("in_probe: log %d\n", probe_log);
	}
	else if (!strcmp(what, "finger"))
	{
		/* in_probe finger <down|move|up> <id> <x> <y>: a finger event, x and y in 0..1 of the window (FIX382) */
		SDL_Event ev;
		const char *act = Cmd_Argv(2);
		SDL_Window *win = SDL_GetKeyboardFocus();

		SDL_zero(ev);
		ev.type = !strcmp(act, "down") ? SDL_EVENT_FINGER_DOWN :
				!strcmp(act, "move") ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_UP;
		ev.tfinger.timestamp = SDL_GetTicksNS();
		ev.tfinger.touchID = 1;
		ev.tfinger.fingerID = (SDL_FingerID)strtol(Cmd_Argv(3), NULL, 10);
		ev.tfinger.x = (float)strtod(Cmd_Argv(4), NULL);
		ev.tfinger.y = (float)strtod(Cmd_Argv(5), NULL);
		ev.tfinger.pressure = 1.0f;
		ev.tfinger.windowID = win ? SDL_GetWindowID(win) : 0;
		SDL_PushEvent(&ev);
		Com_Printf("in_probe: finger %s %s %s %s window %u\n", act, Cmd_Argv(3), Cmd_Argv(4), Cmd_Argv(5),
				(unsigned)ev.tfinger.windowID);
	}
	else if (!strcmp(what, "text"))
	{
		/* typed characters, as the text input of a keyboard (a menu field takes these, not key events); the
		   text of an SDL text event is a pointer, which has to outlive the event: a ring of one character each */
		static char ring[64][2];
		static int next;
		const char *s = Cmd_Argv(2);

		for (; *s; s++)
		{
			SDL_Event ev;

			ring[next][0] = *s;
			ring[next][1] = '\0';
			SDL_zero(ev);
			ev.type = SDL_EVENT_TEXT_INPUT;
			ev.text.timestamp = SDL_GetTicksNS();
			ev.text.text = ring[next];
			next = (next + 1) % 64;
			SDL_PushEvent(&ev);
		}
		Com_Printf("in_probe: text %s\n", Cmd_Argv(2));
	}
	else if (!strcmp(what, "pads"))
	{
		int i, n = 0;
		SDL_JoystickID *ids = SDL_GetJoysticks(&n);
		SDL_JoystickID used = controller ? SDL_GetJoystickID(SDL_GetGamepadJoystick(controller)) : 0;
		SDL_JoystickID mine = probe_joy ? SDL_GetJoystickID(probe_joy) : 0;

		Com_Printf("in_probe: %d joysticks\n", ids ? n : 0);

		for (i = 0; ids && i < n; i++)
		{
			const char *name = SDL_GetJoystickNameForID(ids[i]);

			const char *path = SDL_GetJoystickPathForID(ids[i]);
			char guid[33];
			SDL_Joystick *j = SDL_GetJoystickFromID(ids[i]);
			SDL_Joystick *o = j ? NULL : SDL_OpenJoystick(ids[i]);

			SDL_GUIDToString(SDL_GetJoystickGUIDForID(ids[i]), guid, sizeof(guid));
			Com_Printf("in_probe: joystick %d, id %u, '%s', gamepad %d, virtual %d%s%s\n", i + 1,
					(unsigned)ids[i], name ? name : "", SDL_IsGamepad(ids[i]), SDL_IsJoystickVirtual(ids[i]),
					ids[i] == used ? ", the engine's gamepad" : "", ids[i] == mine ? ", the probe's pad" : "");
			Com_Printf("in_probe:   vendor 0x%04x, product 0x%04x, version 0x%04x, guid %s, type %d, "
					"gamepad type '%s', path '%s', buttons %d, axes %d, hats %d, connection %d\n",
					SDL_GetJoystickVendorForID(ids[i]), SDL_GetJoystickProductForID(ids[i]),
					SDL_GetJoystickProductVersionForID(ids[i]), guid, (int)SDL_GetJoystickTypeForID(ids[i]),
					SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(ids[i])), path ? path : "",
					SDL_GetNumJoystickButtons(j ? j : o), SDL_GetNumJoystickAxes(j ? j : o),
					SDL_GetNumJoystickHats(j ? j : o), (int)SDL_GetJoystickConnectionState(j ? j : o));

			if (o)
			{
				SDL_CloseJoystick(o);
			}
		}

		SDL_free(ids);
	}
	else if (!strcmp(what, "state"))
	{
		int gun = cl.frame.playerstate.gunindex;

		Com_Printf("in_probe: key_dest %d, origin %d %d %d, angles %.0f %.0f, gunframe %d, gun %d '%s', duck %d, "
				"layouts %d, ammo %d, trigger axis %d, TRIG_RIGHT %s, buffer %d bytes\n",
				cls.key_dest, cl.frame.playerstate.pmove.origin[0] / 8,
				cl.frame.playerstate.pmove.origin[1] / 8, cl.frame.playerstate.pmove.origin[2] / 8,
				cl.viewangles[PITCH], cl.viewangles[YAW], cl.frame.playerstate.gunframe, gun,
				gun > 0 && gun < MAX_MODELS ? cl.configstrings[CS_MODELS + gun] : "",
				(cl.frame.playerstate.pmove.pm_flags & PMF_DUCKED) != 0,
				cl.frame.playerstate.stats[STAT_LAYOUTS], cl.frame.playerstate.stats[STAT_AMMO],
				controller ? SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) : 0,
				keydown[K_TRIG_RIGHT] ? "down" : "up", (int)cmd_text.cursize);
	}
	else if (!strcmp(what, "mark"))
	{
		IN_Probe_Values(probe_mark);
		Com_Printf("in_probe: mark\n");
	}
	else if (!strcmp(what, "expect"))
	{
		static const char *fields[7] = {"gunframe", "gun", "duck", "z", "layouts", "dest", "ammo"};
		int v[7], i;

		IN_Probe_Values(v);

		for (i = 0; i < 7 && strcmp(Cmd_Argv(2), fields[i]); i++)
		{
		}

		if (i == 7)
		{
			Com_Printf("in_probe: no field '%s'\n", Cmd_Argv(2));
		}
		else if (v[i] != probe_mark[i])
		{
			Com_Printf("in_probe: expect %s %s: ok, %d -> %d\n", fields[i], Cmd_Argv(3), probe_mark[i], v[i]);
		}
		else
		{
			Com_Printf("in_probe: expect %s %s: FAIL, unchanged at %d\n", fields[i], Cmd_Argv(3), v[i]);
		}
	}
	else if (!strcmp(what, "bound"))
	{
		int k;

		for (k = 0; k < K_LAST && Q_stricmp(Key_KeynumToString(k), Cmd_Argv(2)); k++)
		{
		}

		if (k == K_LAST)
		{
			Com_Printf("in_probe: no key '%s'\n", Cmd_Argv(2));
			return;
		}

		Com_Printf("in_probe: %s bound to \"%s\"\n", Cmd_Argv(2), keybindings[k] ? keybindings[k] : "");
	}
	else if (!strcmp(what, "script"))
	{
		char *buf;
		int len = FS_LoadFile((char *)Cmd_Argv(2), (void **)&buf);

		char *script;

		if (len < 0 || !(script = malloc(len + 1)))
		{
			if (len >= 0)
			{
				FS_FreeFile(buf);
			}

			Com_Printf("in_probe: no script '%s'\n", Cmd_Argv(2));
			return;
		}

		free(probe_script);
		probe_script = script;

		if (len > 0)
		{
			memcpy(probe_script, buf, len);
		}

		probe_script[len] = 0;
		FS_FreeFile(buf);
		probe_next = probe_script;
		probe_frames = 0;
		Com_Printf("in_probe: script %s, %d bytes\n", Cmd_Argv(2), len);
	}
	else
	{
		Com_Printf("Usage: in_probe pad [off]|pads|button <name> <0|1>|axis <name> <value>|key <name> <0|1>|state|"
				"mark|expect <field> <what>|bound <key>|script <file>\n");
	}
}
#endif

/*
 * Initializes the backend
 */
void
IN_Init(void)
{
	Com_Printf("------- input initialization -------\n");

#if defined(__APPLE__) && TARGET_OS_IPHONE
	SDL_AddEventWatch(IN_AppEventWatch, NULL);
#endif

#if defined(__APPLE__) && TARGET_OS_TV
	/*
	 * The Siri Remote as keys, not as a gamepad (TASK23). As a gamepad
	 * SDL maps its Menu button to the west face button and Play/Pause to
	 * the east one, so Menu would not go back. As keys its presses are
	 * the arrows, Return (select), Escape (Menu: the game menu, and back
	 * in it) and Pause (Play/Pause). A controller is still a gamepad.
	 * Before any SDL_Init of the gamepad: SDL reads it as a device is added.
	 */
	SDL_SetHint(SDL_HINT_TV_REMOTE_AS_JOYSTICK, "0");
#endif

#ifdef YQ2_INPUT_PROBE
	/* what it makes up counts as the player's input, and the lines of its
	   script are queued as the player's, so a line a server sent may not
	   use it (FIX153, FIX455) */
	Cmd_AddPlayerCommand("in_probe", IN_Probe_f,
		"in_probe: a server may not make up input\n");
#endif

	mouse_x = mouse_y = 0;
	joystick_left_x = joystick_left_y = joystick_right_x = joystick_right_y = 0;
	joy_active_layout = LAYOUT_NONE;
	gyro_active = gyro_enabled = false;

	exponential_speedup = Cvar_Get("exponential_speedup", "0", CVAR_ARCHIVE);
	freelook = Cvar_Get("freelook", "1", CVAR_ARCHIVE);
	in_grab = Cvar_Get("in_grab", "2", CVAR_ARCHIVE);
	lookstrafe = Cvar_Get("lookstrafe", "0", CVAR_ARCHIVE);
	m_filter = Cvar_Get("m_filter", "0", CVAR_ARCHIVE);
	m_up = Cvar_Get("m_up", "1", CVAR_ARCHIVE);
	m_forward = Cvar_Get("m_forward", "1", CVAR_ARCHIVE);
	m_pitch = Cvar_Get("m_pitch", "0.022", CVAR_ARCHIVE);
	m_side = Cvar_Get("m_side", "0.8", CVAR_ARCHIVE);
	m_yaw = Cvar_Get("m_yaw", "0.022", CVAR_ARCHIVE);
	sensitivity = Cvar_Get("sensitivity", "3", CVAR_ARCHIVE);

	joy_haptic_magnitude = Cvar_Get("joy_haptic_magnitude", "0.0", CVAR_ARCHIVE);
	joy_haptic_distance = Cvar_Get("joy_haptic_distance", "100.0", CVAR_ARCHIVE);
	haptic_feedback_filter = Cvar_Get("joy_haptic_filter", default_haptic_filter, CVAR_ARCHIVE);

	joy_sensitivity = Cvar_Get("joy_sensitivity", "3", CVAR_ARCHIVE);
	joy_advanced = Cvar_Get("joy_advanced", "0", CVAR_ARCHIVE);	/* read by nothing since TASK386: a config.cfg keeps its line */
	joy_yawspeed = Cvar_Get("joy_yawspeed", "160", CVAR_ARCHIVE);
	joy_pitchspeed = Cvar_Get("joy_pitchspeed", "120", CVAR_ARCHIVE);
	joy_extra_yawspeed = Cvar_Get("joy_extra_yawspeed", "220", CVAR_ARCHIVE);
	joy_extra_pitchspeed = Cvar_Get("joy_extra_pitchspeed", "0", CVAR_ARCHIVE);
	joy_ramp_time = Cvar_Get("joy_ramp_time", "0.35", CVAR_ARCHIVE);
	joy_outer_threshold = Cvar_Get("joy_outer_threshold", "0.02", CVAR_ARCHIVE);
	joy_forwardsensitivity = Cvar_Get("joy_forwardsensitivity", "1.0", CVAR_ARCHIVE);
	joy_sidesensitivity = Cvar_Get("joy_sidesensitivity", "1.0", CVAR_ARCHIVE);

	joy_labels = Cvar_Get("joy_labels", "-1", CVAR_ARCHIVE);
	joy_confirm = Cvar_Get("joy_confirm", "-1", CVAR_ARCHIVE);
	/* TASK333: the controller's default mapping, once (Key_PadAutoBind) */
	Cvar_Get("joy_autobind", "1", CVAR_ARCHIVE);
	joy_layout = Cvar_Get("joy_layout", "0", CVAR_ARCHIVE);
	joy_left_expo = Cvar_Get("joy_left_expo", "2.0", CVAR_ARCHIVE);
	joy_left_snapaxis = Cvar_Get("joy_left_snapaxis", "0.15", CVAR_ARCHIVE);
	joy_left_deadzone = Cvar_Get("joy_left_deadzone", "0.16", CVAR_ARCHIVE);
	joy_right_expo = Cvar_Get("joy_right_expo", "2.0", CVAR_ARCHIVE);
	joy_right_snapaxis = Cvar_Get("joy_right_snapaxis", "0.15", CVAR_ARCHIVE);
	joy_right_deadzone = Cvar_Get("joy_right_deadzone", "0.16", CVAR_ARCHIVE);
	joy_trigger = Cvar_Get("joy_trigger", "0.2", CVAR_ARCHIVE);
	joy_flick_threshold = Cvar_Get("joy_flick_threshold", "0.65", CVAR_ARCHIVE);
	joy_flick_smoothed = Cvar_Get("joy_flick_smoothed", "16", CVAR_ARCHIVE);

	gyro_mode = Cvar_Get("gyro_mode", "2", CVAR_ARCHIVE);
	gyro_space = Cvar_Get("gyro_space", "1", CVAR_ARCHIVE);
	gyro_local_roll = Cvar_Get("gyro_local_roll", "1", CVAR_ARCHIVE);
	gyro_yawsensitivity = Cvar_Get("gyro_yawsensitivity", "2.5", CVAR_ARCHIVE);
	gyro_pitchsensitivity = Cvar_Get("gyro_pitchsensitivity", "2.5", CVAR_ARCHIVE);
	gyro_tightening = Cvar_Get("gyro_tightening", "3.5", CVAR_ARCHIVE);
	gyro_smoothing = Cvar_Get("gyro_smoothing", "2.5", CVAR_ARCHIVE);
	gyro_smoothing_window = Cvar_Get("gyro_smoothing_window", "0.125", CVAR_ARCHIVE);
	gyro_acceleration = Cvar_Get("gyro_acceleration", "0", CVAR_ARCHIVE);
	gyro_accel_multiplier = Cvar_Get("gyro_accel_multiplier", "2.0", CVAR_ARCHIVE);
	gyro_accel_lower_thresh = Cvar_Get("gyro_accel_lower_thresh", "0.0", CVAR_ARCHIVE);
	gyro_accel_upper_thresh = Cvar_Get("gyro_accel_upper_thresh", "75.0", CVAR_ARCHIVE);
	gyro_calibration_a = Cvar_Get("gyro_calibration_a", "0.0", CVAR_ARCHIVE);
	gyro_calibration_x = Cvar_Get("gyro_calibration_x", "0.0", CVAR_ARCHIVE);
	gyro_calibration_y = Cvar_Get("gyro_calibration_y", "0.0", CVAR_ARCHIVE);
	gyro_calibration_z = Cvar_Get("gyro_calibration_z", "0.0", CVAR_ARCHIVE);

	windowed_pauseonfocuslost = Cvar_Get("vid_pauseonfocuslost", "0", CVAR_USERINFO | CVAR_ARCHIVE);
	windowed_mouse = Cvar_Get("windowed_mouse", "1", CVAR_USERINFO | CVAR_ARCHIVE);

	s_muteonfocusloss = Cvar_Get("s_muteonfocusloss", "1", CVAR_ARCHIVE);

#if defined(__APPLE__) && TARGET_OS_IOS
	in_touch = Cvar_Get("in_touch", "1", CVAR_ARCHIVE);
#else
	in_touch = Cvar_Get("in_touch", "0", CVAR_ARCHIVE);
#endif
#if defined(__APPLE__) && (TARGET_OS_IOS || (defined(TARGET_OS_VISION) && TARGET_OS_VISION))
	// the keyboard stays up across Enter in the console (the keyboard's
	// follow-up above runs on visionOS too; the touch overlay does not)
	SDL_SetHint(SDL_HINT_RETURN_KEY_HIDES_IME, "0");
#endif
	in_touch_scale = Cvar_Get("in_touch_scale", "1", CVAR_ARCHIVE);
	in_touch_swap = Cvar_Get("in_touch_swap", "0", CVAR_ARCHIVE);

	Cmd_AddCommand("+mlook", IN_MLookDown);
	Cmd_AddCommand("-mlook", IN_MLookUp);

	Cmd_AddCommand("+joyaltselector", IN_JoyAltSelectorDown);
	Cmd_AddCommand("-joyaltselector", IN_JoyAltSelectorUp);
	Cmd_AddCommand("+gyroaction", IN_GyroActionDown);
	Cmd_AddCommand("-gyroaction", IN_GyroActionUp);

	if (!SDL_WasInit(SDL_INIT_EVENTS))
	{
		if ((SDL_InitSubSystem(SDL_INIT_EVENTS)) != 0)
		{
			Com_Error(ERR_FATAL, "Couldn't initialize SDL event subsystem:%s\n", SDL_GetError());
		}
	}

	IN_TouchAttach();
	IN_Controller_Init(false);

	Com_Printf("------------------------------------\n\n");
}

/*
 * Shuts down gamepad and haptic
 */
static void
IN_Controller_Shutdown(qboolean notify_user)
{
	if (notify_user)
	{
		Com_Printf("- Gamepad disconnected -\n");
	}

	if (joystick_haptic)
	{
		IN_Haptic_Effects_Shutdown();
		SDL_CloseHaptic(joystick_haptic);
		joystick_haptic = NULL;
	}

	if (controller)
	{
		SDL_CloseGamepad(controller);
		controller = NULL;
	}
	touch_in_use = false;
	show_gamepad = show_gyro = show_haptic = gyro_active = gyro_enabled = false;
	joystick_left_x = joystick_left_y = joystick_right_x = joystick_right_y = 0;
	joy_active_layout = LAYOUT_NONE;

#ifdef NO_SDL_GYRO
	if (imu_joystick)
	{
		SDL_CloseJoystick(imu_joystick);
		imu_joystick = NULL;
	}
#endif
}

/*
 * Shuts the backend down
 */
void
IN_Shutdown(void)
{
	Cmd_RemoveCommand("force_centerview");
	Cmd_RemoveCommand("+mlook");
	Cmd_RemoveCommand("-mlook");

	Cmd_RemoveCommand("+joyaltselector");
	Cmd_RemoveCommand("-joyaltselector");
	Cmd_RemoveCommand("+gyroaction");
	Cmd_RemoveCommand("-gyroaction");

#if defined(__APPLE__) && TARGET_OS_IPHONE
	SDL_RemoveEventWatch(IN_AppEventWatch, NULL);
#endif

	Com_Printf("Shutting down input.\n");

	IN_Controller_Shutdown(false);
	IN_TouchDetach();
	SDL_free(pads_seen);
	pads_seen = NULL;
	num_pads_seen = 0;

	const Uint32 subsystems = SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC | SDL_INIT_EVENTS;
	if (SDL_WasInit(subsystems) == subsystems)
	{
		SDL_QuitSubSystem(subsystems);
	}
}

/* ------------------------------------------------------------------ */

void
IN_GetClipboardText(char *out, size_t n)
{
	char *s = SDL_GetClipboardText();

	if (!s || *s == '\0')
	{
		*out = '\0';
		return;
	}

	Q_strlcpy(out, s, n - 1);

	SDL_free(s);
}

/* Copy string s to the clipboard.
   Returns 0 on success, 1 otherwise.
*/
int
IN_SetClipboardText(const char *s)
{
	bool res = SDL_SetClipboardText(s);

	return !res;
}
