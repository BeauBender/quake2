/*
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
 * The safe rectangle of an SDL window, read in one place (FIX421) by the
 * four that must agree on it: ref_metal (rm_sdl.c), the touch controls
 * (input/sdl3.c), the record of the screen (vid/glimp_sdl3.c) and, on a Mac,
 * the menus, which begin below its camera (GLimp_TopInset there, FIX578). It is SDL's
 * rectangle, and on iPhone and iPad, from iOS 26, that rectangle moved in
 * to UIKit's corner-aware insets, so the 2D layer is clear of the rounded
 * corners. Before iOS 26, and on tvOS, visionOS and macOS, it is SDL's.
 * UIKit is asked on every call, on the main thread: nothing is kept that a
 * turn or a fold could leave old. A frame makes up to five calls: the record
 * of the screen, the renderer's size and its layer at the start of the frame,
 * and, while the touch controls are attached, they and a menu that is open. An
 * event of a touch or of the screen makes one more. On a Mac an open menu makes
 * several a frame, which read the insets that SDL keeps.
 * Header-only: no module links the other.
 *
 * =======================================================================
 */

#ifndef RM_SAFE_WINDOW_H
#define RM_SAFE_WINDOW_H

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "rm_safe_area.h"

#if defined(__APPLE__) && TARGET_OS_IOS
#ifndef __OBJC__
#error "rm_safe_window.h needs Objective-C on iOS, or its user would place the screen by other insets than the rest"
#endif
#import <UIKit/UIKit.h>

/*
 * UIKit's corner-aware insets of the window's view in points, left, top,
 * right, bottom, with the corners cleared from the sides, which costs an
 * iPhone with a sensor housing nothing (docs/runbook/FIX421.md). 0 when there
 * are none to ask for.
 */
static inline int
rm_corner_insets(SDL_Window *win, float *out)
{
	if (@available(iOS 26.0, *))
	{
		@autoreleasepool
		{
			UIWindow *uiw = (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(win),
					SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
			/* the view whose safe area SDL takes */
			UIView *v = uiw.rootViewController.view;

			if (v)
			{
				const UIEdgeInsets in = [v edgeInsetsForLayoutRegion:[UIViewLayoutRegion
						safeAreaLayoutRegionWithCornerAdaptation:UIViewLayoutRegionAdaptivityAxisHorizontal]];

				out[0] = (float)in.left;
				out[1] = (float)in.top;
				out[2] = (float)in.right;
				out[3] = (float)in.bottom;
				return 1;
			}
		}
	}

	return 0;
}
#endif

/* SDL_GetWindowSafeArea, clear of the rounded corners on iPhone and iPad */
static inline bool
rm_safe_window(SDL_Window *win, SDL_Rect *r)
{
	if (!SDL_GetWindowSafeArea(win, r))
	{
		return false;
	}

#if defined(__APPLE__) && TARGET_OS_IOS
	{
		rm_safe_rect_t safe = { r->x, r->y, r->w, r->h };
		float corner[4];
		int w, h;

		if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner))
		{
			rm_safe_area_corners(w, h, &safe, corner);
			r->x = safe.x;
			r->y = safe.y;
			r->w = safe.w;
			r->h = safe.h;
		}
	}
#endif

	return true;
}

#endif
