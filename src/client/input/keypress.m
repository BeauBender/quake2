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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307,
 * USA.
 *
 * =======================================================================
 *
 * iOS only: the presses of a hardware keyboard as UIKit has them, and what
 * GameController says of the keyboards, for the "Key:" lines of the log
 * (FIX580, header/keylog.h). SDL's view drops each press while SDL counts a
 * keyboard, so that its own events alone do not tell whether one came.
 *
 * =======================================================================
 */

#include <TargetConditionals.h>

#if TARGET_OS_IOS
#import <GameController/GameController.h>
#import <UIKit/UIKit.h>

#include "header/keylog.h"

/*
 * The application of the game: UIApplicationMain takes the class that the
 * Info.plist names as NSPrincipalClass, because SDL names none
 * (SDL_uikitappdelegate.m). Every event passes here on its way to the
 * window, and passes on as it is.
 */
@interface YQ2Application : UIApplication
@end

@implementation YQ2Application
- (void)sendEvent:(UIEvent *)event
{
	if (event.type == UIEventTypePresses)
	{
		for (UIPress *press in ((UIPressesEvent *)event).allPresses)
		{
			const int phase = press.phase == UIPressPhaseBegan ? KEYPRESS_BEGAN :
				press.phase == UIPressPhaseEnded ? KEYPRESS_ENDED :
				press.phase == UIPressPhaseCancelled ? KEYPRESS_CANCELLED : -1;

			/* none of a controller or a remote, which have no key */
			if (phase >= 0 && press.key)
			{
				IN_KeyPress(phase, (int)press.key.keyCode,
						press.responder ? NSStringFromClass([press.responder class]).UTF8String : "nobody");
			}
		}
	}

	[super sendEvent:event];
}
@end

void
IN_KeyboardState(int *there, int *handler, unsigned *id)
{
	GCKeyboard *keyboard = GCKeyboard.coalescedKeyboard;

	*there = keyboard != nil;
	*handler = keyboard.keyboardInput.keyChangedHandler != nil;
	*id = (unsigned)(uintptr_t)(__bridge void *)keyboard;	/* as SDL_uikitevents.m makes it */
}
#endif
