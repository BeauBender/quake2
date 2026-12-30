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
 * The keys of a first start (TASK400), as lines of a config file:
 * test_config_kept.c starts the game with them, test_menu_saved.c resets
 * them.
 *
 * =======================================================================
 */

#ifndef T_TEST_KEYS_H
#define T_TEST_KEYS_H

/* The keys that the default.cfg of 1997 has, but for some that no layout names. */
#define KEYS_1997 \
	"bind UPARROW +forward\nbind DOWNARROW +back\nbind LEFTARROW +left\nbind RIGHTARROW +right\n" \
	"bind , +moveleft\nbind . +moveright\nbind SPACE +moveup\nbind c +movedown\nbind a +lookup\nbind z +lookdown\n" \
	"bind PGDN +lookup\nbind DEL +lookdown\nbind END centerview\nbind \\ +mlook\nbind INS +klook\nbind MOUSE1 +attack\n" \
	"bind CTRL +attack\nbind SHIFT +speed\nbind ALT +strafe\nbind MOUSE2 +strafe\nbind MOUSE3 +forward\nbind / weapnext\n" \
	"bind TAB inven\nbind ENTER invuse\nbind BACKSPACE invdrop\nbind [ invprev\nbind ] invnext\nbind F1 \"cmd help\"\n" \
	"bind 1 \"use Blaster\"\nbind 0 \"use BFG10K\"\nbind q \"use quad damage\"\nbind s \"use silencer\"\n" \
	"bind e \"use environment suit\"\nbind x score\nbind F12 screenshot\n"

/* What "WASD and mouse" makes of them. */
#define KEYS_WASD \
	"bind w +forward\nbind s +back\nbind a +moveleft\nbind d +moveright\nbind SPACE +moveup\nbind c +movedown\n" \
	"bind MOUSE1 +attack\nbind SHIFT +speed\nbind MWHEELUP weapnext\nbind MWHEELDOWN weapprev\nbind q weaplast\n" \
	"bind e invuse\nbind TAB inven\nbind [ invprev\nbind ] invnext\nbind F1 \"cmd help\"\nbind BACKSPACE invdrop\n" \
	"bind x centerview\n" \
	"bind LEFTARROW +left\nbind RIGHTARROW +right\nbind z +lookdown\nbind PGDN +lookup\nbind DEL +lookdown\n" \
	"bind \\ +mlook\nbind INS +klook\nbind CTRL +attack\nbind ALT +strafe\nbind MOUSE2 +strafe\nbind / weapnext\n" \
	"bind ENTER invuse\nbind 1 \"use Blaster\"\nbind 0 \"use BFG10K\"\nbind F12 screenshot\n"

#endif
