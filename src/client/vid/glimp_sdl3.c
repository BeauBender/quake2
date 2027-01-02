/*
 * Copyright (C) 2010 Yamagi Burmeister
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
 * This is the client side of the render backend, implemented trough SDL.
 * The SDL window and related functrion (mouse grap, fullscreen switch)
 * are implemented here, everything else is in the renderers.
 *
 * =======================================================================
 */

/* TODO SDL3:
 *  * Bump copyright.
 *  * `fullscreen` should be an enum to make the code more readable.
 *  * Debug fullscreen handling, maybe refactor it further.
 *  * Check if window size handling is correct.
 *  * Check pointers returned by SDL functions for memory leaks.
 */

#include "../../common/header/common.h"
#include "header/ref.h"

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && defined(__OBJC__) && TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#endif

#if defined(__APPLE__)
#include "../refresh/metal/common/rm_safe_window.h"
#endif

/* AppKit is macOS only: iOS, tvOS and visionOS have no NSWindow */
#if defined(__APPLE__) && defined(__OBJC__) && TARGET_OS_OSX
#import <AppKit/NSWindow.h>
#endif

float glimp_refreshRate = -1.0f;

static cvar_t *vid_displayrefreshrate;
static cvar_t *vid_displayindex;
static cvar_t *vid_highdpiaware;
static cvar_t *vid_rate;

static int last_flags = 0;
static int last_display = 0;
static int last_position_x = SDL_WINDOWPOS_UNDEFINED;
static int last_position_y = SDL_WINDOWPOS_UNDEFINED;
static SDL_Window* window = NULL;
static qboolean initSuccessful = false;
static SDL_DisplayID *displays;
static char **displayindices = NULL;
static int num_displays = 0;

/* Fullscreen modes */
enum
{
	FULLSCREEN_OFF = 0,
	FULLSCREEN_EXCLUSIVE = 1,
	FULLSCREEN_DESKTOP = 2
};

/*
 * Returns the index in displays[] for a given display ID.
 */
static int
GetDisplayIndex(SDL_DisplayID displayid)
{
	for (int i = 0; i < num_displays; i++)
	{
		if (displays[i] == displayid)
		{
			return i;
		}
	}

	return 0;
}

/*
 * Resets the display index Cvar if out of bounds
 */
static void
ClampDisplayIndexCvar(void)
{
	if (!vid_displayindex)
	{
		// uninitialized render?
		return;
	}

	if (vid_displayindex->value < 0 || vid_displayindex->value >= num_displays)
	{
		Cvar_SetByNobody("vid_displayindex", "0");
	}
}

static void
ClearDisplayIndices(void)
{
	if ( displayindices )
	{
		for ( int i = 0; i < num_displays; i++ )
		{
			free( displayindices[ i ] );
		}

		free( displayindices );
		displayindices = NULL;
	}

	SDL_free(displays);
}

/*
 * On macOS AppKit's order-out animation, started when SDL closes a
 * window, kept every window closed by vid_restart alive in the window
 * server (FIX41). The window now closes without that animation.
 */
static void
DisableCloseAnimation(SDL_Window *w)
{
#if defined(__APPLE__) && defined(__OBJC__) && TARGET_OS_OSX
	NSWindow *nswindow = (NSWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(w),
			SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);

	if (nswindow)
	{
		[nswindow setAnimationBehavior:NSWindowAnimationBehaviorNone];
	}
#else
	(void)w;
#endif
}

#if defined(__APPLE__) && TARGET_OS_IPHONE
/* The screen the video was made for (GLimp_ScreenChanged). */
static int made_screen[GLIMP_SCREEN_INTS];

/* The window's pixel size and safe rectangle (rm_safe_window) now; 0 for all of them without a window or when SDL gives none. */
static void
MeasureScreen(int *v)
{
	SDL_Rect r;

	memset(v, 0, GLIMP_SCREEN_INTS * sizeof(int));

	if (window && SDL_GetWindowSizeInPixels(window, &v[0], &v[1]) && rm_safe_window(window, &r))
	{
		v[2] = r.x;
		v[3] = r.y;
		v[4] = r.w;
		v[5] = r.h;
	}
}

/*
 * The window as the scene gives it now, for the log (TASK172): its size in
 * points and in pixels, the density, each of the four insets of its safe
 * rectangle (rm_safe_window) in points on its own, and the orientation of
 * the display it is on. Nothing here asks UIScreen or the device's model.
 */
static void
LogScreenAs(const char *what)
{
	SDL_Rect r;
	int w = 0, h = 0, pw = 0, ph = 0;
	SDL_DisplayID d = SDL_GetDisplayForWindow(window);

	if (!SDL_GetWindowSize(window, &w, &h) || !SDL_GetWindowSizeInPixels(window, &pw, &ph) ||
		!rm_safe_window(window, &r))
	{
		return;
	}

	Com_Printf("%s: window %ix%i points, %ix%i pixels, density %.2f, insets left %i top %i right %i bottom %i points, "
			"orientation %i, display %u\n", what, w, h, pw, ph, SDL_GetWindowPixelDensity(window),
			r.x, r.y, w - r.x - r.w, h - r.y - r.h, (int)SDL_GetCurrentDisplayOrientation(d), (unsigned)d);

#if defined(__OBJC__) && TARGET_OS_IOS
	/* FIX209: UIKit's own figures beside SDL's, to tell a mirrored inset from a real one */
	{
		UIWindow *uiw = (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
				SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);

		if (uiw)
		{
			UIEdgeInsets vi = uiw.rootViewController.view.safeAreaInsets;
			UIEdgeInsets wi = uiw.safeAreaInsets;

			Com_Printf("%s: UIKit view insets left %.0f top %.0f right %.0f bottom %.0f, window insets left %.0f top %.0f "
					"right %.0f bottom %.0f, scene interfaceOrientation %i\n", what, vi.left, vi.top, vi.right, vi.bottom,
					wi.left, wi.top, wi.right, wi.bottom, (int)uiw.windowScene.effectiveGeometry.interfaceOrientation);
		}
	}

	/* FIX421: UIKit's corner-aware insets, which the first line's are made of (rm_safe_area_corners) */
	{
		float c[4];

		if (rm_corner_insets(window, c))
		{
			Com_Printf("%s: UIKit corner insets left %.2f top %.2f right %.2f bottom %.2f\n", what, c[0], c[1], c[2], c[3]);
		}
	}
#endif
}

static void
LogScreen(void)
{
	LogScreenAs("Screen");
}

/*
 * TASK200: what SDL and UIKit say about the displays, for the log: SDL's
 * list (each display's id, name and bounds in points) and the display the
 * window is on, then, on iOS, the window's scene (its role, its activation
 * state and its screen's bounds) and every connected scene of the app. An
 * iPhone Duo has two integrated screens; this shows which of them the app
 * is told about when one powers off.
 */
static void
LogDisplays(const char *why)
{
	SDL_DisplayID *list;
	int n = 0;

	list = SDL_GetDisplays(&n);
	Com_Printf("Displays (%s): %i, the window on display %u\n", why, n,
			window ? (unsigned)SDL_GetDisplayForWindow(window) : 0u);

	for (int i = 0; list && i < n; i++)
	{
		SDL_Rect b = {0};
		const char *name = SDL_GetDisplayName(list[i]);

		SDL_GetDisplayBounds(list[i], &b);
		Com_Printf("Display %u: \"%s\", %ix%i points at %i,%i\n", (unsigned)list[i], name ? name : "",
				b.w, b.h, b.x, b.y);
	}

	SDL_free(list);

#if defined(__OBJC__) && TARGET_OS_IOS
	{
		UIWindow *uiw = window ? (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
				SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL) : nil;

		for (UIScene *s in [UIApplication sharedApplication].connectedScenes)
		{
			UIWindowScene *ws = [s isKindOfClass:[UIWindowScene class]] ? (UIWindowScene *)s : nil;
			CGRect sb = ws ? ws.screen.bounds : CGRectZero;

			Com_Printf("Display scene%s: role %s, state %i, screen %.0fx%.0f points, %u window(s)\n",
					(uiw && ws == uiw.windowScene) ? " (the window's)" : "",
					[s.session.role UTF8String], (int)s.activationState, sb.size.width, sb.size.height,
					ws ? (unsigned)ws.windows.count : 0u);
		}
	}
#endif
}

/*
 * TASK200: an event watch that logs the display and window-visibility events
 * as SDL posts them (a display added, removed or moved, the window moved to
 * another display, hidden, shown or occluded), each with LogDisplays. It
 * changes nothing; the main thread alone prints (UIKit's notifications
 * arrive there).
 */
static bool SDLCALL
DisplayWatch(void *userdata, SDL_Event *ev)
{
	const char *what = NULL;

	(void)userdata;

	switch (ev->type)
	{
		case SDL_EVENT_DISPLAY_ADDED: what = "display added"; break;
		case SDL_EVENT_DISPLAY_REMOVED: what = "display removed"; break;
		case SDL_EVENT_DISPLAY_MOVED: what = "display moved"; break;
		case SDL_EVENT_DISPLAY_ORIENTATION: what = "display orientation"; break;
		case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED: what = "display desktop mode"; break;
		case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: what = "display current mode"; break;
		case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED: what = "display content scale"; break;
		case SDL_EVENT_WINDOW_DISPLAY_CHANGED: what = "window display changed"; break;
		case SDL_EVENT_WINDOW_HIDDEN: what = "window hidden"; break;
		case SDL_EVENT_WINDOW_SHOWN: what = "window shown"; break;
		case SDL_EVENT_WINDOW_OCCLUDED: what = "window occluded"; break;
		case SDL_EVENT_WINDOW_MINIMIZED: what = "window minimized"; break;
		case SDL_EVENT_WINDOW_RESTORED: what = "window restored"; break;
		default: break;
	}

	if (what && SDL_IsMainThread())
	{
		Com_Printf("Display event: %s (%u)\n", what, (ev->type >= SDL_EVENT_DISPLAY_FIRST &&
				ev->type <= SDL_EVENT_DISPLAY_LAST) ? (unsigned)ev->display.displayID : 0u);
		LogDisplays(what);
	}

	return true;
}

static qboolean display_watch_on;

/*
 * The safe area or the pixel size moved (SDL_EVENT_WINDOW_SAFE_AREA_CHANGED,
 * SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED): a rotation, or a fold or an unfold
 * of an iPhone Duo, which moves the window to the other display. TASK172:
 * the video follows it live, with no vid_restart. viddef takes the
 * renderer's new drawable, the safe rectangle in pixels (ref_metal's
 * RI_GetDrawableSize), and the renderer takes the same size at its next
 * frame (RI_BeginFrame), so the 3D view, the HUD, the console and the menus
 * are laid out for the new window on the next frame; the touch overlay
 * reads the safe area at each touch (IN_TouchSync). A window with no
 * pixels (hidden in the middle of a fold) is left alone: nothing is drawn
 * for it, and the change is taken when it has a size again. A renderer that
 * gives no drawable falls back to the vid_restart of TASK147. On iPhone and
 * iPad it is also asked once a frame (IN_Update, FIX421): the corner-aware
 * insets can move alone, or after the event, and SDL has no event for them.
 * Each call measures the screen, so this is one of the reads of the insets
 * in a frame (rm_safe_window.h).
 */
void
GLimp_ScreenEvent(void)
{
	int now[GLIMP_SCREEN_INTS];
	int w = 0, h = 0;

	if (!initSuccessful)
	{
		return;
	}

	MeasureScreen(now);

	/* the renderer's drawable, asked only when the screen differs from the record */
	if ((now[0] > 0) && (now[1] > 0) && GLimp_ScreenChanged(made_screen, now) && re.GetDrawableSize)
	{
		re.GetDrawableSize(&w, &h);
	}

	switch (GLimp_ScreenAction(made_screen, now, w, h))
	{
		case GLIMP_SCREEN_IGNORE:
			return;

		case GLIMP_SCREEN_RESTART:
			/* the next event of the same change finds it noted and does nothing */
			memcpy(made_screen, now, sizeof(made_screen));
			LogScreen();
			Cbuf_AddText("vid_restart\n");
			return;

		default:
			memcpy(made_screen, now, sizeof(made_screen));
			LogScreen();
			viddef.width = w;
			viddef.height = h;
			Com_Printf("Drawable size: %ix%i (live)\n", viddef.width, viddef.height);
			return;
	}
}
#endif

#if defined(__APPLE__) && TARGET_OS_IOS && defined(__OBJC__)
/*
 * Asks the window scene for an interface orientation (TASK172), the way a
 * rotation of the device does: the same size change, safe-area change or
 * insets swap reaches GLimp_ScreenEvent. bits are GLIMP_ORIENT_* values
 * (GLimp_OrientationBits). The system answers only for orientations the
 * app supports (Info.plist and SDL's hint, CreateSDLWindow: portrait and
 * the two landscapes), and says so in its error otherwise; nothing here
 * forces one.
 */
void
GLimp_RequestOrientation(int bits)
{
	UIWindow *uiwindow;
	UIWindowScene *scene;
	UIInterfaceOrientationMask mask = 0;
	UIWindowSceneGeometryPreferencesIOS *prefs;

	if (!window)
	{
		return;
	}

	uiwindow = (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
	scene = uiwindow.windowScene;

	if (!scene)
	{
		Com_Printf("Orientation: the window has no scene.\n");
		return;
	}

	if (!bits)
	{
		/* no request: say what the scene and SDL report now (a measurement, not a change of the screen) */
		Com_Printf("Orientation now: scene %i\n", (int)scene.effectiveGeometry.interfaceOrientation);
		LogScreenAs("Screen now");
		return;
	}

	if (bits & GLIMP_ORIENT_PORTRAIT)
	{
		mask |= UIInterfaceOrientationMaskPortrait;
	}

	if (bits & GLIMP_ORIENT_UPSIDEDOWN)
	{
		mask |= UIInterfaceOrientationMaskPortraitUpsideDown;
	}

	if (bits & GLIMP_ORIENT_LANDSCAPELEFT)
	{
		mask |= UIInterfaceOrientationMaskLandscapeLeft;
	}

	if (bits & GLIMP_ORIENT_LANDSCAPERIGHT)
	{
		mask |= UIInterfaceOrientationMaskLandscapeRight;
	}

	Com_Printf("Orientation: asking for mask %i\n", (int)mask);
	prefs = [[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:mask];
	[scene requestGeometryUpdateWithPreferences:prefs errorHandler:^(NSError *error) {
		/* called on the main thread, the one that prints */
		if (SDL_IsMainThread())
		{
			Com_Printf("Orientation: refused (%s)\n", [[error localizedDescription] UTF8String]);
		}
	}];
	[prefs release];
}
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
/* The client wants typed text now (the on-screen keyboard), applied to every window made. */
static qboolean text_input_wanted;

/*
 * Starts text input on a window with the properties the console needs:
 * plain text, no capital for the first letter of a word or a sentence,
 * no autocorrect and no prediction (a command, a path or the value
 * typed after "password" must arrive as it was typed), one line. If the
 * properties cannot be made nothing is started, never the system's
 * defaults (they turn autocorrect back on): the keyboard stays off, it is
 * said once, and the input code asks again a few times (Touch_TextInput).
 */
static void
StartTextInput(SDL_Window *win)
{
	SDL_PropertiesID props = SDL_CreateProperties();
	qboolean ok = false;

	if (props)
	{
		ok = SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER, SDL_TEXTINPUT_TYPE_TEXT) &&
			SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE) &&
			SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false) &&
			SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, false);

		if (ok)
		{
			ok = SDL_StartTextInputWithProperties(win, props);
		}

		SDL_DestroyProperties(props);
	}

	if (!ok)
	{
		static qboolean said;

		if (!said)
		{
			said = true;
			Com_Printf("Text input with autocorrect off failed (%s), the keyboard stays off.\n", SDL_GetError());
		}
	}
}

/*
 * iOS only: text input, and with it the on-screen keyboard, on or off.
 * Called by the input code when it changes, never every frame.
 */
void
GLimp_TextInput(qboolean on)
{
	text_input_wanted = on;

	if (!window)
	{
		return;
	}

	if (on)
	{
		StartTextInput(window);
	}
	else
	{
		SDL_StopTextInput(window);
	}
}

/*
 * iOS only: whether text input runs now and its keyboard is up. The hide
 * key of an iPad only hides the keyboard and leaves SDL's text input
 * active, so both are asked. With no window there is nothing to ask: the
 * want is kept and applied when the window is made.
 */
qboolean
GLimp_TextInputActive(void)
{
	return !window || (SDL_TextInputActive(window) && SDL_ScreenKeyboardShown(window));
}
#endif

static qboolean
CreateSDLWindow(SDL_WindowFlags flags, int fullscreen, int w, int h)
{
	if (SDL_WINDOWPOS_ISUNDEFINED(last_position_x) || SDL_WINDOWPOS_ISUNDEFINED(last_position_y) || last_position_x < 0 ||last_position_y < 24)
	{
		last_position_x = last_position_y = SDL_WINDOWPOS_UNDEFINED_DISPLAY(displays[(int)vid_displayindex->value]);
	}

	/* Force the window to minimize when focus is lost. This was the
	 * default behavior until SDL 2.0.12 and changed with 2.0.14.
	 * The windows staying maximized has some odd implications for
	 * window ordering under Windows and some X11 window managers
	 * like kwin. See:
	 *  * https://github.com/libsdl-org/SDL/issues/4039
	 *  * https://github.com/libsdl-org/SDL/issues/3656 */
	SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "1");

#if defined(__APPLE__) && TARGET_OS_IOS
	/* the screen follows the device into portrait and landscape, either way up: SDL lets the window
	 * turn only to what this hint names, or without it to the window's own aspect, whatever else
	 * Info.plist lists (FIX207); the home indicator is dimmed so that a first swipe does not leave the game */
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait");
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
#endif

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, DISPLAYNAME);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, last_position_x);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, last_position_y);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags);

	window = SDL_CreateWindowWithProperties(props);
	SDL_DestroyProperties(props);

	if (window)
	{
		DisableCloseAnimation(window);

		/* enable text input; on iOS the on-screen keyboard follows the
		   client's need to type instead (GLimp_TextInput, TASK150) */
#if defined(__APPLE__) && TARGET_OS_IPHONE
		if (text_input_wanted)
		{
			StartTextInput(window);
		}
#else
		SDL_StartTextInput(window);
#endif

		/* save current display as default */
		SDL_DisplayID current = SDL_GetDisplayForWindow(window);

		if (current == 0)
		{
			/* There are some obscure setups were SDL is
			   unable to get the current display,one X11
			   server with several screen is one of these,
			   so add a fallback to the first display. */
			last_display = 0;
		}
		else
		{
			last_display = GetDisplayIndex(current);
		}

		/* Set requested fullscreen mode. */
		if (flags & SDL_WINDOW_FULLSCREEN)
		{
            /* SDLs behavior changed between SDL 2 and SDL 3: In SDL 2
			   the fullscreen window could be set with whatever mode
			   was requested. In SDL 3 the fullscreen window is always
			   created at desktop resolution. If a fullscreen window
			   is requested, we can't do anything else and are done here. */
			if (fullscreen == FULLSCREEN_DESKTOP)
			{
				return true;
			}

			/* Otherwise try to find a mode near the requested one and
			   switch to it in exclusive fullscreen mode. */
			SDL_DisplayMode closestMode;

			if (vid_rate->value > 0)
			{
				if (SDL_GetClosestFullscreenDisplayMode(displays[last_display], w, h, vid_rate->value, true, &closestMode) != true)
				{
					Com_Printf("SDL was unable to find a mode close to %ix%i@%f\n", w, h, vid_rate->value);
					Com_Printf("Retrying with desktop refresh rate\n");

					/* This is likely pointless. SDL3 walks the complete mode list
					   when trying to find a matching mode. If it didn't find a
					   refresh rate above something is very wrong it won't find
					   one here either. */
					if (SDL_GetClosestFullscreenDisplayMode(displays[last_display], w, h, 0, true, &closestMode) == true)
					{
						Cvar_SetValueByRenderer("vid_rate", -1);
					}
					else
					{
						Com_Printf("SDL was unable to find a mode close to %ix%i@0\n", w, h);
						return false;
					}
				}
			}
			else
			{
				if (SDL_GetClosestFullscreenDisplayMode(displays[last_display], w, h, 0, true, &closestMode) != true)
				{
					Com_Printf("SDL was unable to find a mode close to %ix%i@0\n", w, h);
					return false;
				}
			}

			Com_Printf("User requested %ix%i@%f, setting closest mode %ix%i@%f\n",
					w, h, vid_rate->value, closestMode.w, closestMode.h , closestMode.refresh_rate);


			/* TODO SDL3: Same code is in InitGraphics(), refactor into
			 * a function? */
			if (!SDL_SetWindowFullscreenMode(window, &closestMode))
			{
				Com_Printf("Couldn't set closest mode: %s\n", SDL_GetError());
				return false;
			}

			if (!SDL_SetWindowFullscreen(window, true))
			{
				Com_Printf("Couldn't switch to exclusive fullscreen: %s\n", SDL_GetError());
				return false;
			}

			if (!SDL_SyncWindow(window))
			{
				Com_Printf("Couldn't synchronize window state: %s\n", SDL_GetError());
				return false;
			}
		}
	}
	else
	{
		Com_Printf("Creating window failed: %s\n", SDL_GetError());
		return false;
	}

	return true;
}

static int
GetFullscreenType()
{
	if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)
	{
		/* TODO SDL3: Leak? */
		const SDL_DisplayMode *fsmode = SDL_GetWindowFullscreenMode(window);

		if (fsmode != NULL)
		{
			return FULLSCREEN_EXCLUSIVE;
		}
		else
		{
			return FULLSCREEN_DESKTOP;
		}
	}

	return FULLSCREEN_OFF;
}

static qboolean
GetWindowSize(int* w, int* h)
{
	if (window == NULL || w == NULL || h == NULL)
	{
		return false;
	}

	if (!SDL_GetWindowSize(window, w, h))
	{
		Com_Printf("Couldn't get window size: %s\n", SDL_GetError());
		return false;
	}

	return true;
}

/*
 * Lists all available display modes.
 */
static void
PrintDisplayModes(void)
{
	int curdisplay;

	if (window == NULL)
	{
		/* Called without a windows, list modes
		   from the first display. This is the
		   primary display and likely the one the
		   game will run on. */
		curdisplay = SDL_GetPrimaryDisplay();
	}
	else
	{
		/* Otherwise use the display were the window
		   is displayed. There are some obscure
		   setups were this can fail - one X11 server
		   with several screen is one of these - so
		   add a fallback to the first display. */
		if ((curdisplay = SDL_GetDisplayForWindow(window)) == 0)
		{
			curdisplay = SDL_GetPrimaryDisplay();
		}
	}

	int nummodes = 0;
	SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(curdisplay, &nummodes);

	if (modes)
	{
        for (int i = 0; i < nummodes; ++i)
		{
            const SDL_DisplayMode *mode = modes[i];
			Com_Printf(" - Mode %2i: %ix%i@%.2f\n", i, mode->w, mode->h, mode->refresh_rate);
		}

		SDL_free(modes);
	}
	else
	{
		Com_Printf("Couldn't get display modes: %s\n", SDL_GetError());
	}
}

/*
 * Sets the window icon
 */
static void
SetSDLIcon()
{
	#include "icon/q2icon64.h" // 64x64 32 Bit

	/* these masks are needed to tell SDL_CreateRGBSurface(From)
	   to assume the data it gets is byte-wise RGB(A) data */
	Uint32 rmask, gmask, bmask, amask;

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
	int shift = (q2icon64.bytes_per_pixel == 3) ? 8 : 0;
	rmask = 0xff000000 >> shift;
	gmask = 0x00ff0000 >> shift;
	bmask = 0x0000ff00 >> shift;
	amask = 0x000000ff >> shift;
#else /* little endian, like x86 */
	rmask = 0x000000ff;
	gmask = 0x0000ff00;
	bmask = 0x00ff0000;
	amask = (q2icon64.bytes_per_pixel == 3) ? 0 : 0xff000000;
#endif

	SDL_Surface* icon = SDL_CreateSurfaceFrom(q2icon64.width, q2icon64.height, SDL_GetPixelFormatForMasks(q2icon64.bytes_per_pixel * 8, rmask, gmask, bmask, amask), (void *)q2icon64.pixel_data, q2icon64.bytes_per_pixel * q2icon64.width);
	SDL_SetWindowIcon(window, icon);
	SDL_DestroySurface(icon);
}

// FIXME: We need a header for this.
// Maybe we could put it in vid.h.
void GLimp_GrabInput(qboolean grab);

/*
 * Shuts the SDL render backend down
 */
static void
ShutdownGraphics(void)
{
	ClampDisplayIndexCvar();

	if (window)
	{
		/* save current display as default */
		SDL_DisplayID current = SDL_GetDisplayForWindow(window);

		if (current == 0)
		{
			/* There are some obscure setups were SDL is
			   unable to get the current display,one X11
			   server with several screen is one of these,
			   so add a fallback to the first display. */
			last_display = 0;
		}
		else
		{
			last_display = GetDisplayIndex(current);
		}

		/* or if current display isn't the desired default */
		if (last_display != displays[(int)vid_displayindex->value]) {
			last_position_x = last_position_y = SDL_WINDOWPOS_UNDEFINED;
			last_display = displays[(int)vid_displayindex->value];
		}
		else {
			SDL_GetWindowPosition(window, &last_position_x, &last_position_y);
		}

		/* cleanly ungrab input (needs window) */
		GLimp_GrabInput(false);
		SDL_DestroyWindow(window);

		window = NULL;
	}

	// make sure that after vid_restart the refreshrate will be queried from SDL again.
	glimp_refreshRate = -1;

	initSuccessful = false; // not initialized anymore
}
// --------

/*
 * Initializes the SDL video subsystem. Must
 * be called before anything else.
 */
qboolean
GLimp_Init(void)
{
	vid_displayrefreshrate = Cvar_Get("vid_displayrefreshrate", "-1", CVAR_ARCHIVE);
	vid_displayindex = Cvar_Get("vid_displayindex", "0", CVAR_ARCHIVE);
	vid_highdpiaware = Cvar_Get("vid_highdpiaware", "1", CVAR_ARCHIVE);
	vid_rate = Cvar_Get("vid_rate", "-1", CVAR_ARCHIVE);

	if (!SDL_WasInit(SDL_INIT_VIDEO))
	{
		if (!SDL_Init(SDL_INIT_VIDEO))
		{
			Com_Printf("Couldn't init SDL video: %s.\n", SDL_GetError());

			return false;
		}

		int version = SDL_GetVersion();

		Com_Printf("-------- vid initialization --------\n");
		Com_Printf("SDL version is: %i.%i.%i\n", SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version), SDL_VERSIONNUM_MICRO(version));
		Com_Printf("SDL video driver is \"%s\".\n", SDL_GetCurrentVideoDriver());

		if ((displays = SDL_GetDisplays(&num_displays)) == NULL)
		{
			Com_Printf("Couldn't get number of displays: %s\n", SDL_GetError());
			num_displays = 1;
		}
		else
		{
			Com_Printf("SDL displays:\n");
			displayindices = malloc((num_displays + 1) * sizeof(char *));
			YQ2_COM_CHECK_OOM(displayindices, "malloc()", (num_displays + 1) * sizeof(char *))
			if (!displayindices)
			{
				/* unaware about YQ2_ATTR_NORETURN_FUNCPTR? */
				return false;
			}

			// Generate display ID strings for the menu.
			for ( int i = 0; i < num_displays; i++ )
			{
				// There are a maximum of 10 digits in 32 bit int + 1 for the NULL terminator.
				displayindices[ i ] = malloc(11 * sizeof( char ));
				YQ2_COM_CHECK_OOM(displayindices[i], "malloc()", 11 * sizeof( char ))
				if (!displayindices[i])
				{
					/* unaware about YQ2_ATTR_NORETURN_FUNCPTR? */
					return false;
				}

				Com_sprintf(displayindices[ i ], 11, "%d", i);

				Com_Printf(" - %d\n", displays[i]);
			}

			/* The last entry is NULL to indicate the list of strings ends. */
			displayindices[ num_displays ] = 0;
		}

		ClampDisplayIndexCvar();
		Com_Printf("SDL display modes:\n");

		PrintDisplayModes();
		Com_Printf("------------------------------------\n\n");
	}

	return true;
}

/*
 * Shuts the SDL video subsystem down. Must
 * be called after evrything's finished and
 * clean up.
 */
void
GLimp_Shutdown(void)
{
	ShutdownGraphics();

#if defined(__APPLE__) && TARGET_OS_IPHONE
	if (display_watch_on)
	{
		SDL_RemoveEventWatch(DisplayWatch, NULL);
		display_watch_on = false;
	}
#endif

	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	ClearDisplayIndices();
}

/*
 * Determine if we want to be high dpi aware. If
 * we are we must scale ourself. If we are not the
 * compositor might scale us.
 */
static int
Glimp_DetermineHighDPISupport(SDL_WindowFlags flags)
{
	/* Make sure that high dpi is never set when we don't want it. */
	flags &= ~SDL_WINDOW_HIGH_PIXEL_DENSITY;

	/* Handle high dpi awareness based on the render backend.
	   SDL doesn't support high dpi awareness for all backends
	   and the quality and behavior differs between them:
	   wayland, cocoa and uikit (GLimp_HighDPIWanted). */
	if (GLimp_HighDPIWanted(vid_highdpiaware->value, SDL_GetCurrentVideoDriver()))
	{
		flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
	}

#if defined(__APPLE__) && TARGET_OS_IPHONE
	/* the screen's own pixels, whatever vid_highdpiaware says */
	flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif

	return flags;
}

/*
 * (Re)initializes the actual window.
 */
qboolean
GLimp_InitGraphics(int fullscreen, int *pwidth, int *pheight)
{
	SDL_WindowFlags flags;
	SDL_WindowFlags fs_flag = 0;
	int curWidth, curHeight;
	int width = *pwidth;
	int height = *pheight;

#if defined(__APPLE__) && TARGET_OS_IPHONE
	/* The window is always the whole screen, at the screen's own size,
	   whatever r_mode and vid_fullscreen say: the renderer reads both
	   cvars (GLimp_DrawableInPixels), so they are set to match. */
	{
		float own_mode = 0;

		if (GLimp_OwnScreenOnly("uikit", &fullscreen, &own_mode))
		{
			Cvar_SetValueByRenderer("r_mode", own_mode);
		}
	}
#endif

	/* One fullscreen value per window: vid_fullscreen holds the
	   value this window is made with, from here on. A renderer
	   passes the cvar truncated to an int (2.5 is passed as 2),
	   and its own fallback passes 0 while the cvar may still
	   say 2; the fallback below writes 0 when SDL can't make a
	   fullscreen window. Every renderer reads the cvar to pick
	   its size, so it decides on the same value as viddef below
	   (GLimp_DrawableInPixels()). Nothing restarts on this
	   write: vid_fullscreen->modified is read only while no
	   renderer was loaded yet (VID_CheckChanges()). */
	Cvar_SetValueByRenderer("vid_fullscreen", fullscreen);

	if (fullscreen == FULLSCREEN_EXCLUSIVE || fullscreen == FULLSCREEN_DESKTOP)
	{
		fs_flag = SDL_WINDOW_FULLSCREEN;
	}

	/* Only do this if we already have a working window and a fully
	initialized rendering backend GLimp_InitGraphics() is also
	called when recovering if creating GL context fails or the
	one we got is unusable. */
	if (initSuccessful && GetWindowSize(&curWidth, &curHeight)
			&& (curWidth == width) && (curHeight == height))
	{
		SDL_DisplayMode closestMode;


		/* If we want fullscreen, but aren't */
		if (GetFullscreenType())
		{
			if (fullscreen == FULLSCREEN_EXCLUSIVE)
			{
				if (SDL_GetClosestFullscreenDisplayMode(displays[last_display], width, height, vid_rate->value, false, &closestMode) != true)
				{
					Com_Printf("SDL was unable to find a mode close to %ix%i@%f\n", width, height, vid_rate->value);

					if (vid_rate->value != 0)
					{
						Com_Printf("Retrying with desktop refresh rate\n");

						if (SDL_GetClosestFullscreenDisplayMode(displays[last_display], width, height, 0, false, &closestMode) == true)
						{
							Cvar_SetValueByRenderer("vid_rate", 0);
						}
						else
						{
							Com_Printf("SDL was unable to find a mode close to %ix%i@0\n", width, height);
							return false;
						}
					}
				}
			}
			else if (fullscreen == FULLSCREEN_DESKTOP)
			{
				/* Fullscreen window */
				/* closestMode = NULL; */
			}

			if (!SDL_SetWindowFullscreenMode(window, &closestMode))
			{
				Com_Printf("Couldn't set fullscreen modmode: %s\n", SDL_GetError());
			}
			else
			{
				if (!SDL_SetWindowFullscreen(window, true))
				{
					Com_Printf("Couldn't switch to exclusive fullscreen: %s\n", SDL_GetError());
				}
				else
				{
					if (!SDL_SyncWindow(window))
					{
						Com_Printf("Couldn't synchronize window state: %s\n", SDL_GetError());
					}
				}
			}

			/* a failure above writes no 0 first: over a server's 0
			   this would then not be the player's any more (FIX508) */
			Cvar_SetValueByRenderer("vid_fullscreen", fullscreen);
		}

		/* Are we now? */
		if (GetFullscreenType())
		{
			return true;
		}
	}

	/* Is the surface used? */
	if (window)
	{
		re.ShutdownContext();
		ShutdownGraphics();

		window = NULL;
	}

	if(last_flags != -1 && (last_flags & SDL_WINDOW_OPENGL))
	{
		/* Reset SDL. */
		SDL_GL_ResetAttributes();
	}

	/* Let renderer prepare things (window attributes).
	   FIXME: This is no longer necessary, the renderer
	   could and should pass the flags when calling this
	   function. */
	flags = re.PrepareForWindow();

	if (flags == -1)
	{
		/* It's PrepareForWindow() job to log an error */
		return false;
	}

	if (fs_flag)
	{
		flags |= fs_flag;
	}

	/* Check for high dpi support. */
	flags = Glimp_DetermineHighDPISupport(flags);

	/* Mkay, now the hard work. Let's create the window. */
	cvar_t *gl_msaa_samples = Cvar_Get("r_msaa_samples", "0", CVAR_ARCHIVE);

	while (1)
	{
		if (!CreateSDLWindow(flags, fullscreen, width, height))
		{
			if((flags & SDL_WINDOW_OPENGL) && gl_msaa_samples->value)
			{
				int msaa_samples = gl_msaa_samples->value;

				if (msaa_samples > 0)
				{
					msaa_samples /= 2;
				}

				Com_Printf("SDL SetVideoMode failed: %s\n", SDL_GetError());
				Com_Printf("Reverting to %s r_mode %i (%ix%i) with %dx MSAA.\n",
					        (flags & fs_flag) ? "fullscreen" : "windowed",
					        (int) Cvar_VariableValue("r_mode"), width, height,
					        msaa_samples);

				/* Try to recover */
				Cvar_SetValueByRenderer("r_msaa_samples", msaa_samples);

				SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS,
					msaa_samples > 0 ? 1 : 0);
				SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES,
					msaa_samples);
			}
			else if (width != 640 || height != 480 || (flags & fs_flag))
			{
				Com_Printf("SDL SetVideoMode failed: %s\n", SDL_GetError());
				Com_Printf("Reverting to windowed r_mode 4 (640x480).\n");

				/* Try to recover. vid_fullscreen keeps the
				   value the window is made with (see above). */
				Cvar_SetValueByRenderer("r_mode", 4);
				Cvar_SetValueByRenderer("vid_fullscreen", 0);
				Cvar_SetValueByRenderer("vid_rate", -1);

				fullscreen = FULLSCREEN_OFF;
				*pwidth = width = 640;
				*pheight = height = 480;
				flags &= ~fs_flag;
			}
			else
			{
				Com_Printf("Failed to revert to r_mode 4. Will try another render backend...\n");
				return false;
			}
		}
		else
		{
			break;
		}
	}

	last_flags = flags;

	/* Now that we've got a working window print its mode. */
	int curdisplay;
	if ((curdisplay = SDL_GetDisplayForWindow(window)) == 0)
	{
		/* There are some obscure setups were SDL is
		   unable to get the current display,one X11
		   server with several screen is one of these,
		   so add a fallback to the first display. */
		curdisplay = SDL_GetPrimaryDisplay();
	}

	const SDL_DisplayMode *mode;
	if ((mode = SDL_GetCurrentDisplayMode(curdisplay)) == NULL)
	{
		Com_Printf("Couldn't get current display mode: %s\n", SDL_GetError());
	}
	else
	{
		Com_Printf("Real display mode: %ix%i@%.2f\n", mode->w, mode->h, mode->refresh_rate);
	}


    /* Initialize rendering context. */
	if (!re.InitContext(window))
	{
		/* InitContext() should have logged an error. */
		return false;
	}

	/* We need the actual drawable size for things like the
	   console, the menus, etc. This might be different to
	   the resolution due to high dpi awareness.

	   The fullscreen window is special. We want it to fill
	   the screen when native resolution is requestes, all
	   other cases should look broken.

	   Another bug or design failure in SDL: When we are
	   not high dpi aware the drawable size returned by
	   SDL may be too small. It seems like the window
	   decoration are taken into account when they shouldn't.
	   It can be seen when creating a fullscreen window.

	   Work around that by always using the resolution and
	   not the drawable size when we are not high dpi aware.
	   GLimp_DrawableInPixels() makes the choice. */
	if (GLimp_DrawableInPixels((flags & SDL_WINDOW_HIGH_PIXEL_DENSITY) ? true : false,
			fullscreen, Cvar_Get("r_mode", "4", 0)->value))
	{
		re.GetDrawableSize(&viddef.width, &viddef.height);
	}
	else
	{
		/* Not high dpi aware, or the user likes it broken. */
		viddef.width = *pwidth;
		viddef.height = *pheight;
	}

	Com_Printf("Drawable size: %ix%i\n", viddef.width, viddef.height);

#if defined(__APPLE__) && TARGET_OS_IPHONE
	MeasureScreen(made_screen);
	LogScreen();
	LogDisplays("window made");

	if (!display_watch_on)
	{
		display_watch_on = SDL_AddEventWatch(DisplayWatch, NULL);
	}
#endif

	/* Set the window icon, this must be done after creating the window */
	SetSDLIcon();

	/* No cursor */
	SDL_ShowCursor();

	initSuccessful = true;

	return true;
}

/*
 * Shuts the window down.
 */
void
GLimp_ShutdownGraphics(void)
{
	SDL_GL_ResetAttributes();
	ShutdownGraphics();
}

#if defined(__APPLE__) && TARGET_OS_IOS && defined(__OBJC__)
static qboolean pointer_locked;	/* what the system said last */

/*
 * FIX374: the pointer of an iPad's trackpad or mouse. SDL asks the system to
 * lock it, which hides it, but the system refuses that where the app does not
 * have the whole screen. So it is hidden by its style too: SDL's view gives
 * the hidden one while SDL's cursor is hidden, and is asked for it again
 * when its interaction is invalidated. What the system answered is logged.
 */
static void
PointerState(qboolean grab)
{
	static int last[GLIMP_POINTER_INTS] = {-2};

	pointer_locked = false;

	@autoreleasepool
	{
		UIWindow *uiw = window ? (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
				SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL) : nil;
		UIWindowScene *scene = uiw.windowScene;
		UIViewController *vc = uiw.rootViewController;

		if (!scene)
		{
			return;
		}

		if (SDL_CursorVisible() == (grab ? true : false))
		{
			if (grab)
			{
				SDL_HideCursor();
			}
			else
			{
				SDL_ShowCursor();
			}

			for (id<UIInteraction> i in vc.view.interactions)
			{
				if ([i isKindOfClass:[UIPointerInteraction class]])
				{
					[(UIPointerInteraction *)i invalidate];
				}
			}
		}

		const CGSize size = uiw.bounds.size, screen = scene.screen.bounds.size;
		const int now[GLIMP_POINTER_INTS] = {
			grab ? 1 : 0,
			vc.prefersPointerLocked,
			SDL_HasMouse(),
			scene.pointerLockState ? scene.pointerLockState.locked : -1,
			(int)scene.activationState,
			(int)size.width, (int)size.height,
			(int)screen.width, (int)screen.height
		};

		pointer_locked = now[3] == 1;

		if (GLimp_PointerChanged(last, now))
		{
			Com_DPrintf("Pointer: grab %d, lock asked %d, mouse %d, locked %d, scene state %d, window %dx%d of %dx%d.\n",
					now[0], now[1], now[2], now[3], now[4], now[5], now[6], now[7], now[8]);
		}
	}
}

/*
 * FIX374: the way the pointer went, to be added to the view, where SDL's
 * relative mode is on, so that it drops the pointer's motion events, and
 * the system did not lock the pointer. What turns the view is logged once
 * per change.
 */
qboolean
GLimp_PointerLook(qboolean restart, qboolean delta, float *dx, float *dy)
{
	static const char *const names[] = {
		"motion events", "nothing yet, no lock", "the pointer's places, no lock", "the mouse's differences, no lock"
	};
	static glimp_look_t look;
	const int was = look.source;
	const qboolean unlocked = !restart && !pointer_locked && window && SDL_GetWindowRelativeMouseMode(window);
	qboolean moved;
	float x, y;

	SDL_GetMouseState(&x, &y);
	moved = GLimp_LookMove(&look, unlocked, delta, x, y, dx, dy);

	if (look.source != was)
	{
		Com_DPrintf("Pointer: the view turns by %s.\n", names[look.source]);
	}

	return moved;
}
#endif

/*
 * (Un)grab Input
 */
void
GLimp_GrabInput(qboolean grab)
{
	if(window != NULL)
	{
		SDL_SetWindowMouseGrab(window, grab ? true : false);
	}

	if (GLimp_RelativeMouseWanted(SDL_GetCurrentVideoDriver(), SDL_HasMouse(), grab))
	{
		static qboolean reported;
		qboolean ok = SDL_SetWindowRelativeMouseMode(window, grab ? true : false);

		if (GLimp_RelativeMouseReport(ok, &reported))
		{
			Com_Printf("WARNING: Setting Relative Mousemode failed, reason: %s\n", SDL_GetError());
		}
	}

#if defined(__APPLE__) && TARGET_OS_IOS && defined(__OBJC__)
	PointerState(grab);
#endif
}

/*
 * SDL gives the inset for a full screen that covers the whole display; a
 * window, and a full screen of its own space, have none
 * (third_party/SDL3/src/video/cocoa/SDL_cocoawindow.m:3115-3129). iPhone
 * and iPad need none here: the screen is the safe rectangle there
 * (RI_GetSafeInsets).
 */
int
GLimp_TopInset(void)
{
#if defined(__APPLE__) && !TARGET_OS_IPHONE
	SDL_Rect r;
	int h = 0;

	if (window && SDL_GetWindowSize(window, NULL, &h) && rm_safe_window(window, &r))
	{
		return GLimp_InsetPixels(r.y, h, viddef.height);
	}
#endif

	return 0;
}

/*
 * Returns the current display refresh rate.
 */
float
GLimp_GetRefreshRate(void)
{

	if (vid_displayrefreshrate->value > -1 ||
			vid_displayrefreshrate->modified)
	{
		glimp_refreshRate = vid_displayrefreshrate->value;
		vid_displayrefreshrate->modified = false;
	}
	else if (glimp_refreshRate == -1)
	{
		const SDL_DisplayMode *mode;
		int curdisplay;

		if (window == NULL)
		{
			/* This is paranoia. This function should only be
			   called if there is a working window. Otherwise
			   things will likely break somewhere else in the
			   client. */
			curdisplay = SDL_GetPrimaryDisplay();
		}
		else
		{
			if ((curdisplay = SDL_GetDisplayForWindow(window)) == 0)
			{
				/* There are some obscure setups were SDL is
				   unable to get the current display,one X11
				   server with several screen is one of these,
				   so add a fallback to the first display. */
				curdisplay = SDL_GetPrimaryDisplay();
			}

		}

		if ((mode = SDL_GetCurrentDisplayMode(curdisplay)) == NULL)
		{
			printf("Couldn't get display refresh rate: %s\n", SDL_GetError());
		}
		else
		{
			glimp_refreshRate = mode->refresh_rate;
		}
	}

	return glimp_refreshRate;
}

/*
 * Detect current desktop mode
 */
qboolean
GLimp_GetDesktopMode(int *pwidth, int *pheight)
{
	if (window == NULL)
	{
		/* Renderers call into this function before the
		   window is created. This could be refactored
		   by passing the mode and not the geometry from
		   the renderer to GLimp_InitGraphics(), however
		   that would break the renderer API. */
		SDL_DisplayID current = SDL_GetPrimaryDisplay();

		if (current == 0)
		{
			last_display = 0;
		}
		else
		{
			last_display = GetDisplayIndex(current);
		}
	}
	else
	{
		/* save current display as default */
		SDL_DisplayID current = SDL_GetDisplayForWindow(window);

		if (current == 0)
		{
			/* There are some obscure setups were SDL is
			   unable to get the current display,one X11
			   server with several screen is one of these,
			   so add a fallback to the first display. */
			last_display = 0;
		}
		else
		{
			last_display = GetDisplayIndex(current);
		}

		SDL_GetWindowPosition(window, &last_position_x, &last_position_y);
	}

	const SDL_DisplayMode *mode;

	if ((mode = SDL_GetCurrentDisplayMode(displays[last_display])) == NULL)
	{
		Com_Printf("Couldn't detect default desktop mode: %s\n", SDL_GetError());
		return false;
	}

	*pwidth = mode->w;
	*pheight = mode->h;

	return true;
}

const char**
GLimp_GetDisplayIndices(void)
{
	return (const char**)displayindices;
}

int
GLimp_GetNumVideoDisplays(void)
{
	return num_displays;
}

int
GLimp_GetWindowDisplayIndex(void)
{
	return last_display;
}

int
GLimp_GetFrameworkVersion(void)
{
	int version = SDL_GetVersion();
	return SDL_VERSIONNUM_MAJOR(version);
}
