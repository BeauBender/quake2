/*
 * TASK384, slice 2 (docs/menus/STRUCTURE.md): the row that switches
 * and opens, Options, Mouse and keys, Touch controls. menukey_test.c
 * includes this file, with menu.c in it and qmenu.c linked.
 *
 * A click here is a press with a place (M_PointerPos), which a Vision Pro's
 * pinch alone has (IN_MenuPointer, sdl3.c). On a Mac and an iPad a mouse
 * button has none: it is Enter on the row that the cursor is on
 * (test_a_macs_click_is_enter).
 */

/* the ways to use a row: a key, the controller, a pinch on a Vision Pro, a finger */
enum { WAY_KEY, WAY_PAD, WAY_CLICK, WAY_TAP, NUM_WAYS };

static void
RowAt(const menuframework_s *m, const void *item, int *i)
{
	for (*i = 0; *i < m->nitems && m->items[*i] != item; (*i)++)
	{
	}

	CHECK(*i < m->nitems);
}

/* a press on the value of an item: at its left end, or right of a slider's knob */
static void
PressValue(const menuframework_s *m, int i, int way, qboolean right)
{
	const menucommon_s *c = m->items[i];
	const float x = m->x + c->x + (RCOLUMN_OFFSET + (right ? 84 : 4)) * SCALE, y = (m->y + c->y + 4) * SCALE;

	if (way == WAY_CLICK)
	{
		PressAt(x, y);
		M_PointerPos(false, 0, 0);
		return;
	}

	FingerDown(1, x, y);
	FingerUp(1);
}

/* one step up of a slider, or the next value of a list */
static void
Change(menuframework_s *m, int i, int way)
{
	kp_draw();

	if (way == WAY_KEY || way == WAY_PAD)
	{
		m->cursor = i;
		M_Keydown((way == WAY_KEY) ? K_RIGHTARROW : K_DPAD_RIGHT);
		return;
	}

	m->cursor = i ? 0 : 1;	/* a press gets there by its place alone */
	PressValue(m, i, way, ((menucommon_s *)m->items[i])->type == MTYPE_SLIDER);
	CHECK(m->cursor == i);
}

/* Enter, A, a pinch on the name, a tap on the name, with the cursor on the row */
static void
Select(menuframework_s *m, int i, int way)
{
	kp_draw();

	if (way == WAY_KEY || way == WAY_PAD)
	{
		M_Keydown((way == WAY_KEY) ? K_ENTER : K_BTN_SOUTH);
	}
	else if (way == WAY_CLICK)
	{
		Press(m, i);
		M_PointerPos(false, 0, 0);
	}
	else
	{
		TapItem(m, i);
	}
}

/* and from another row: a key goes there first, a press by its place */
static void
Open(menuframework_s *m, int i, int way)
{
	m->cursor = (way < WAY_CLICK) ? i : i ? 0 : 1;
	Select(m, i, way);
	CHECK(m->cursor == i);
}

/* Options as this platform has it, with those devices; cvars keep what is written */
static menuframework_s *
Options(vidplat_t platform, int connected)
{
	VidRules_SetPlatform(platform);
	devices = connected;
	OnGlass(&glasses[0]);
	M_ForceMenuOff();
	video_real = true;
	num_video_set = 0;
	speed = 3;
	joy_custom = false;
	M_Menu_Options_f();
	s_options_menu.cursor = 0;
	kp_draw();
	set_calls = 0;
	command[0] = '\0';
	return &s_options_menu;
}

static void
OptionsEnd(void)
{
	M_ForceMenuOff();
	VidRules_SetPlatform(VIDPLAT_MAC);
	devices = ALL_DEVICES;
	video_real = joy_custom = false;
	num_video_set = 0;
}

/* each row with a page behind it: its value changes and stays on the page, its name opens the page and writes nothing */
static void
test_row_switches_and_opens(void)
{
	static const struct { void *item; menuframework_s *page; const char *cvar; float from, to; } rows[] = {
		{ &s_options_sensitivity_slider, &s_mousekeys_menu, "sensitivity", 3, 3.5f },
		{ &s_options_joy_slider, &s_joy_menu, "joy_sensitivity", 0, 1 },
		{ &s_options_touch_box, &s_touch_menu, "in_touch", 0, 1 },
	};

	for (size_t r = 0; r < ARRLEN(rows); r++)
	{
		for (int way = 0; way < NUM_WAYS; way++)
		{
			menuframework_s *m = Options(VIDPLAT_IOS, ALL_DEVICES);
			const int before = failed;
			int i;

			RowAt(m, rows[r].item, &i);
			Change(m, i, way);
			CHECK(M_GetActiveMenu() == m && set_calls == 1 && !strcmp(set_name, rows[r].cvar) && set_value == rows[r].to);

			set_calls = 0;
			Open(m, i, way);
			CHECK(M_GetActiveMenu() == rows[r].page && !set_calls);

			/* and back, on the row that was left */
			M_Keydown(K_ESCAPE);
			CHECK(M_GetActiveMenu() == m && m->cursor == i);

			/* a row that nothing is known of any more: its value and its page are both shut */
			((menucommon_s *)rows[r].item)->flags |= QMF_GRAYED | QMF_SHUT;
			drawn[0] = '\0';
			m->cursor = i;
			CHECK(!Menu_SelectItem(m) && !Menu_SlideItem(m, 1) && M_GetActiveMenu() == m && !set_calls);
			((menucommon_s *)rows[r].item)->flags &= ~(QMF_GRAYED | QMF_SHUT);

			if (failed != before)
			{
				printf("  row \"%s\", way %d\n", ((menucommon_s *)rows[r].item)->name, way);
			}
		}
	}

	/* the letter beside the value, left of it, is the name's */
	{
		menuframework_s *m = Options(VIDPLAT_MAC, ALL_DEVICES);
		int i;

		RowAt(m, &s_options_sensitivity_slider, &i);
		PressAt(m->x + (RCOLUMN_OFFSET - 1) * SCALE, (m->y + ((menucommon_s *)m->items[i])->y + 4) * SCALE);
		CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !set_calls);
		M_PointerPos(false, 0, 0);
	}

	/* a row with no page behind it keeps what it does: a slider's name nothing, a list's the next value, Enter no step */
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *m = Options(VIDPLAT_MAC, ALL_DEVICES);
		int i;

		RowAt(m, &s_options_sfxvolume_slider, &i);
		Change(m, i, way);
		CHECK(set_calls == 1 && !strcmp(set_name, "s_volume"));
		Open(m, i, way);
		CHECK(set_calls == 1 && M_GetActiveMenu() == m && m->cursor == i);

		RowAt(m, &s_options_crosshair_box, &i);
		Change(m, i, way);
		CHECK(set_calls == 2 && !strcmp(set_name, "crosshair") && set_value == 1);
		Open(m, i, way);
		CHECK(!strcmp(set_name, "crosshair") && set_value == ((way < WAY_CLICK) ? 1 : 2) && M_GetActiveMenu() == m);
	}

	OptionsEnd();
}

/* a mouse button on a Mac or an iPad says no place: it is Enter, wherever the pointer is, and changes no value */
static void
test_a_macs_click_is_enter(void)
{
	static const struct { void *item; menuframework_s *page; } rows[] = {
		{ &s_options_sensitivity_slider, &s_mousekeys_menu },
		{ &s_options_joy_slider, &s_joy_menu },
		{ &s_options_touch_box, &s_touch_menu },
	};

	for (int n = 0; n < 5; n++)
	{
		const vidplat_t platform = (n < 2) ? VIDPLAT_MAC : VIDPLAT_IOS;
		menuframework_s *m = Options(platform, ALL_DEVICES);
		int i;

		RowAt(m, rows[(n < 2) ? n : n - 2].item, &i);
		m->cursor = i;
		kp_draw();
		M_Keydown(K_MOUSE1);
		CHECK(!set_calls && !num_video_set && M_GetActiveMenu() == rows[(n < 2) ? n : n - 2].page);
	}

	OptionsEnd();
}

/* a grey value does not shut the door; it is shut where every row behind it is grey */
static void
test_row_grey_with_an_open_door(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *m = Options(VIDPLAT_IOS, 0);
		int i;

		RowAt(m, &s_options_sensitivity_slider, &i);
		Change(m, i, way);
		CHECK(!set_calls && speed == 3 && M_GetActiveMenu() == m);
		/* its name is light, as an action's, and written from its end */
		CHECK(strstr(kp_draw(), "no mouse; tap name: run, key layouts") && strstr(drawn, "...deeps esuom") && !strstr(drawn, "...dapemag"));
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == &s_mousekeys_menu && !set_calls);

		/* there "always run" is for every device, and the three of the mouse are grey */
		m = &s_mousekeys_menu;
		Change(m, 0, way);
		CHECK(set_calls == 1 && !strcmp(set_name, "cl_run") && set_value == 1);

		for (int k = 1; k < 4; k++)
		{
			Change(m, k, way);
			Open(m, k, way);
			CHECK(set_calls == 1 && M_GetActiveMenu() == m && strstr(kp_draw(), "connect a mouse"));
		}

		Open(m, KP_PAGE(KEYPRESET_PAD), way);
		CHECK(M_GetActiveMenu() == m && strstr(kp_draw(), "connect a gamepad"));
		Open(m, KP_UNDO, way);
		CHECK(M_GetActiveMenu() == m && strstr(kp_draw(), "no layout to undo"));

		/* no gamepad: neither its speed nor its page */
		m = Options(VIDPLAT_IOS, 0);
		RowAt(m, &s_options_joy_slider, &i);
		Change(m, i, way);
		Open(m, i, way);
		CHECK(!set_calls && M_GetActiveMenu() == m && m->cursor == i && strstr(kp_draw(), "connect a gamepad"));

		RowAt(m, &s_options_keys_action, &i);
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == m && m->cursor == i && strstr(kp_draw(), "connect a keyboard or a mouse"));

		/* the page of the touch controls asks for no device */
		RowAt(m, &s_options_touch_box, &i);
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == &s_touch_menu);
		Change(&s_touch_menu, 0, way);
		CHECK(set_calls == 1 && !strcmp(set_name, "in_touch_scale"));
		Change(&s_touch_menu, 1, way);
		CHECK(set_calls == 2 && !strcmp(set_name, "in_touch_swap") && set_value == 1);
	}

	/* the touch sticks reach the engine as a gamepad: their look speed is this row's, on a phone with nothing connected */
	{
		menuframework_s *m = Options(VIDPLAT_IOS, INDEV_TOUCHSTICKS);
		int i;

		RowAt(m, &s_options_joy_slider, &i);
		Change(m, i, WAY_TAP);
		CHECK(set_calls == 1 && !strcmp(set_name, "joy_sensitivity") && strstr(kp_draw(), "look speed by touch; tap name: buttons"));
		CHECK(strstr(drawn, "...dapemag") && !strstr(drawn, "emulov"));	/* no page behind the volumes: dark */
		Open(m, i, WAY_TAP);
		CHECK(M_GetActiveMenu() == &s_joy_menu);
	}

	OptionsEnd();
}

/* a keyboard, a mouse and a gamepad come and go while the page is open: the cursor stays on its row, which says why */
static void
test_devices_come_and_go(void)
{
	static const struct { int device; void *item; const char *why; qboolean options; int without; } rows[] = {
		{ INDEV_KEYBOARD, &s_options_keys_action, "connect a keyboard or a mouse", true, INDEV_MOUSE },
		{ INDEV_MOUSE, &s_options_sensitivity_slider, "no mouse; tap name: run, key layouts", true, INDEV_KEYBOARD },
		{ INDEV_GAMEPAD, &s_options_joy_slider, "connect a gamepad", true },
		{ INDEV_MOUSE, &s_mousekeys_invert_box, "connect a mouse", false },
		{ INDEV_MOUSE, &s_mousekeys_freelook_box, "connect a mouse", false },
		{ INDEV_MOUSE, &s_mousekeys_lookstrafe_box, "connect a mouse", false },
		{ INDEV_GAMEPAD, &s_keypresets_actions[KEYPRESET_PAD], "connect a gamepad", false },
	};

	for (size_t r = 0; r < ARRLEN(rows); r++)
	{
		menuframework_s *m = Options(VIDPLAT_IOS, ALL_DEVICES & ~rows[r].without);
		menucommon_s *c = rows[r].item;
		const int before = failed;
		unsigned was = 0;	/* the rows that are grey with the device there */
		int i, nitems;

		if (!rows[r].options)
		{
			MouseKeysFunc(NULL);
			m = &s_mousekeys_menu;
		}

		nitems = m->nitems;
		RowAt(m, c, &i);
		m->cursor = i;
		CHECK(!strstr(kp_draw(), rows[r].why) && !(c->flags & (QMF_GRAYED | QMF_SHUT)));

		for (int k = 0; k < nitems; k++)
		{
			was |= (((menucommon_s *)m->items[k])->flags & QMF_GRAYED) ? 1u << k : 0;
		}

		for (int turn = 0; turn < 2; turn++)
		{
			unsigned grey = 0;

			devices &= ~rows[r].device;
			CHECK(strstr(kp_draw(), rows[r].why) && (c->flags & QMF_GRAYED));
			CHECK(M_GetActiveMenu() == m && m->nitems == nitems && m->cursor == i && m->items[i] == c);

			/* and no row that does not need it is grey with it; without a keyboard and a mouse, both reasons are said */
			for (int k = 0; k < nitems; k++)
			{
				const menucommon_s *o = m->items[k];

				grey += (o->flags & QMF_GRAYED) && !(was & (1u << k)) && strcmp(o->statusbar, rows[r].why) &&
					!(rows[r].without == INDEV_KEYBOARD && o == &s_options_keys_action.generic);
			}

			CHECK(!grey);
			devices |= rows[r].device;
			CHECK(!strstr(kp_draw(), rows[r].why) && !(c->flags & (QMF_GRAYED | QMF_SHUT)));
			CHECK(M_GetActiveMenu() == m && m->nitems == nitems && m->cursor == i && m->items[i] == c);
		}

		if (failed != before)
		{
			printf("  row \"%s\"\n", c->name);
		}
	}

	OptionsEnd();
}

/* the help line says what opens a page there: Enter, a tap, or a pinch, also with a gamepad connected */
static void
test_help_says_what_opens(void)
{
	static const char *const opens[VIDPLAT_COUNT] = { [VIDPLAT_MAC] = "Enter: ", [VIDPLAT_IOS] = "tap name: ",
		[VIDPLAT_TVOS] = "Enter: ", [VIDPLAT_VISIONOS] = "pinch name: " };
	static const struct { void *item; int devices; qboolean custom; } rows[] = {
		{ &s_options_sensitivity_slider, ALL_DEVICES }, { &s_options_sensitivity_slider, 0 },
		{ &s_options_joy_slider, ALL_DEVICES }, { &s_options_joy_box, ALL_DEVICES, true }, { &s_options_joy_slider, INDEV_GAMEPAD } };

	for (int k = 0; k < (int)ARRLEN(rows) * VIDPLAT_COUNT; k++)
	{
		const vidplat_t platform = k % VIDPLAT_COUNT;
		menuframework_s *m = Options(platform, rows[k / VIDPLAT_COUNT].devices);
		int i;

		if (platform == VIDPLAT_TVOS && rows[k / VIDPLAT_COUNT].item == &s_options_sensitivity_slider)
		{
			continue;	/* an Apple TV has no mouse, and the row is not there */
		}

		joy_custom = rows[k / VIDPLAT_COUNT].custom;
		kp_draw();
		RowAt(m, rows[k / VIDPLAT_COUNT].item, &i);
		m->cursor = i;
		kp_draw();

		for (int o = 0; o < VIDPLAT_COUNT; o++)
		{
			CHECK(!strstr(drawn, opens[o]) == !!strcmp(opens[o], opens[platform]));
		}
	}

	OptionsEnd();
}

/* on a Mac with a yq2.cfg in place the question names full screen, which the file ends; elsewhere it has none to end */
static void
test_reset_names_full_screen(void)
{
	for (int k = 0; k < 2 * VIDPLAT_COUNT; k++)
	{
		menuframework_s *m = Options(k / 2, ALL_DEVICES);
		const qboolean named = (k / 2 == VIDPLAT_MAC) && (k & 1);
		int i;

		yq2_there = k & 1;
		RowAt(m, &s_options_defaults_action, &i);
		m->cursor = i;
		CHECK(strstr(kp_draw(), "controls as at a first start; asks first"));
		M_Keydown(K_ENTER);
		CHECK(!strstr(kp_draw(), "again: controls, crosshair, full screen") == !named);
		CHECK(!strstr(drawn, "again: keys, buttons, mouse, crosshair") == named);
	}

	yq2_there = false;
	OptionsEnd();
}

/* what the reset queues, all of it or nothing: the steps of the gamepad and of the keys behind the files, whatever holds
   them back */
#define OPTIONS_RESET "exec default.cfg\nexec yq2.cfg\nbind_gamepad\nbind_wasd look\n"

/* the reset asks first, and once more after another row, another page or another finger */
static void
test_reset_asks_twice(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *m = Options(VIDPLAT_MAC, ALL_DEVICES);
		const int before = failed;
		float x, y;
		int i;

		RowAt(m, &s_options_defaults_action, &i);
		CHECK(kp_draw() && !strcmp(((menucommon_s *)m->items[i])->name, "reset to defaults"));

		for (int left = 0; left < 3; left++)
		{
			Open(m, i, way);
			CHECK(!command[0] && M_GetActiveMenu() == m && m->cursor == i);
			CHECK(strstr(kp_draw(), "again: keys, buttons, mouse, crosshair") && !strcmp(((menucommon_s *)m->items[i])->name, "yes, reset them"));

			if (left == 0)
			{
				M_Keydown(K_UPARROW);
				kp_draw();
				M_Keydown(K_DOWNARROW);
			}
			else if (left == 1)
			{
				M_Keydown(K_ESCAPE);
				M_Menu_Options_f();
			}
			else
			{
				M_ForceMenuOff();
				M_Menu_Options_f();
			}

			CHECK(kp_draw() && !strcmp(((menucommon_s *)m->items[i])->name, "reset to defaults"));
		}

		/* a finger that was down before the question is not the answer */
		ItemAt(m, i, &x, &y);
		FingerDown(2, x, y);
		Open(m, i, way);
		kp_draw();
		CHECK(!FingerUp(2) && !command[0]);

		/* with no room for its lines nothing of it is done, and the row says so until it is pressed again or left */
		Key_SetBinding(K_TRIG_RIGHT, "+moveup");
		cbuf_full = true;
		Select(m, i, way);
		CHECK(!command[0] && !strcmp(Key_PlayerBinding(K_TRIG_RIGHT), "+moveup"));
		CHECK(strstr(kp_draw(), "nothing was reset: try again in a moment") && !strcmp(((menucommon_s *)m->items[i])->name, "reset to defaults"));
		M_Keydown(K_UPARROW);
		kp_draw();
		M_Keydown(K_DOWNARROW);
		CHECK(strstr(kp_draw(), "controls as at a first start; asks first"));
		cbuf_full = false;
		Open(m, i, way);
		CHECK(!command[0] && strstr(kp_draw(), "again: keys, buttons, mouse, crosshair"));

		Select(m, i, way);
		CHECK(!strcmp(command, OPTIONS_RESET) && kp_draw() && !strcmp(((menucommon_s *)m->items[i])->name, "reset to defaults"));
		CHECK(!strcmp(Key_PlayerBinding(K_TRIG_RIGHT), "+attack"));

		if (failed != before)
		{
			printf("  the reset, way %d\n", way);
		}
	}

	OptionsEnd();
}

/* "custom", the player's own stick speeds: the step that would lose them asks first, by a press too */
static void
test_custom_speed_asks_twice(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *m = Options(VIDPLAT_MAC, ALL_DEVICES);
		const int before = failed;
		int i;

		/* they were set on the page behind the row: the slider gives way to "custom", the cursor stays */
		RowAt(m, &s_options_joy_slider, &i);
		m->cursor = i;
		joy_custom = true;
		joy_applied = 0;
		CHECK(strstr(kp_draw(), "custom") && m->cursor == i && m->items[i] == &s_options_joy_box);

		for (int left = 0; left < 3; left++)
		{
			Change(m, i, way);
			CHECK(!joy_applied && m->cursor == i && strstr(kp_draw(), "lose custom?") && strstr(drawn, "again: your own stick speeds are lost"));

			if (left == 0)
			{
				M_Keydown(K_UPARROW);
			}
			else if (left == 1)
			{
				devices &= ~INDEV_GAMEPAD;
				kp_draw();
				devices |= INDEV_GAMEPAD;
			}
			else
			{
				Select(m, i, way);	/* the page behind it, and back */
				CHECK(M_GetActiveMenu() == &s_joy_menu && !joy_applied);
				M_Keydown(K_ESCAPE);
				M_Keydown(K_UPARROW);
			}

			CHECK(!strstr(kp_draw(), "lose custom?") && strstr(drawn, "custom"));
		}

		Change(m, i, way);
		CHECK(!joy_applied);
		kp_draw();

		if (way == WAY_KEY || way == WAY_PAD)
		{
			M_Keydown((way == WAY_KEY) ? K_LEFTARROW : K_DPAD_LEFT);
		}
		else
		{
			PressValue(m, i, way, false);
		}

		CHECK(joy_applied == 1);
		joy_custom = false;	/* sdl3.c wrote the speeds of the slider's number */
		CHECK(!strstr(kp_draw(), "custom") && m->items[i] == &s_options_joy_slider && m->cursor == i);

		if (failed != before)
		{
			printf("  the custom speed, way %d\n", way);
		}
	}

	OptionsEnd();
}

/* the next value of a list on whose row the cursor is already */
static void
NextOnRow(menuframework_s *m, int i, int way)
{
	kp_draw();
	CHECK(m->cursor == i);

	if (way < WAY_CLICK)
	{
		M_Keydown((way == WAY_KEY) ? K_RIGHTARROW : K_DPAD_RIGHT);
		return;
	}

	PressValue(m, i, way, false);
}

/* one row for the music: off, or the order. Off keeps the order that the player came with, whichever steps lead there,
   and one step from there is that order again; each of the five can be reached from the others in each way */
static void
test_music_row(void)
{
	static const char *const said[] = { "default", "play once", "sequential", "random" };
	menuframework_s *m;
	int i;

	for (int n = 0; n < 4 * NUM_WAYS; n++)
	{
		const int own = n / NUM_WAYS, way = n % NUM_WAYS, before = failed;
		unsigned seen = 0;

		m = Options(VIDPLAT_MAC, ALL_DEVICES);
		VideoSet("ogg_enable", "1");
		VideoSet("ogg_shuffle", va("%d", own));
		ControlsSetMenuItemValues();
		RowAt(m, &s_options_music_box, &i);
		m->cursor = i;
		CHECK(strstr(kp_draw(), said[own]) && !(s_options_oggvolume_slider.generic.flags & QMF_GRAYED));

		if (way < WAY_CLICK)
		{
			/* one step to the left: the music is off, with its order */
			M_Keydown((way == WAY_KEY) ? K_LEFTARROW : K_DPAD_LEFT);
			CHECK(strstr(kp_draw(), "off"));
			CHECK(Cvar_VariableValue("ogg_enable") == 0 && Cvar_VariableValue("ogg_shuffle") == own);
			NextOnRow(m, i, way);
			CHECK(strstr(kp_draw(), said[own]));
		}

		/* through each order, by presses round to off, by keys to the last one and back */
		for (int step = 0; step < 4; step++)
		{
			CHECK(Cvar_VariableValue("ogg_enable") == 1);
			CHECK(strstr(kp_draw(), said[(int)Cvar_VariableValue("ogg_shuffle")]));
			seen |= 1u << (int)Cvar_VariableValue("ogg_shuffle");
			NextOnRow(m, i, way);
		}

		for (int step = 0; step < 4 && way < WAY_CLICK; step++)
		{
			M_Keydown((way == WAY_KEY) ? K_LEFTARROW : K_DPAD_LEFT);
		}

		CHECK(seen == 15 && strstr(kp_draw(), "off") && (s_options_oggvolume_slider.generic.flags & QMF_GRAYED));
		CHECK(Cvar_VariableValue("ogg_enable") == 0 && Cvar_VariableValue("ogg_shuffle") == own);

		/* on again, later: the page was left meanwhile */
		M_Keydown(K_ESCAPE);
		M_Menu_Options_f();
		NextOnRow(m, i, way);
		CHECK(Cvar_VariableValue("ogg_enable") == 1 && Cvar_VariableValue("ogg_shuffle") == own && strstr(kp_draw(), said[own]));

		/* another order, and another row: that order is the player's now */
		NextOnRow(m, i, way);
		m->cursor = 0;
		kp_draw();
		m->cursor = i;
		CHECK(strstr(kp_draw(), said[(own + 1) % 4]));
		M_Keydown(K_LEFTARROW);
		CHECK(Cvar_VariableValue("ogg_enable") == 0 && Cvar_VariableValue("ogg_shuffle") == (own + 1) % 4);

		if (failed != before)
		{
			printf("  music, %s, way %d\n", said[own], way);
		}
	}

	/* a reset that says nothing about it leaves it */
	m = Options(VIDPLAT_MAC, ALL_DEVICES);
	VideoSet("ogg_enable", "1");
	VideoSet("ogg_shuffle", "3");
	ControlsSetMenuItemValues();
	RowAt(m, &s_options_defaults_action, &m->cursor);
	M_Keydown(K_ENTER);
	M_Keydown(K_ENTER);
	CHECK(!strcmp(command, OPTIONS_RESET));
	m->cursor = i;
	CHECK(strstr(kp_draw(), "random"));

	M_Keydown(K_LEFTARROW);
	m->cursor = 1;
	CHECK(strstr(kp_draw(), "music is off"));

	/* the sound plays at 1 and at no other number */
	VideoSet("ogg_enable", "2");
	ControlsSetMenuItemValues();
	CHECK(s_options_music_box.curvalue == 0);
	OptionsEnd();
}

/* "key bindings...": its page binds the keys of a keyboard and the buttons of a mouse, so one of the two will do */
static void
test_keys_row_needs_one_of_two(void)
{
	static const int with[] = { INDEV_KEYBOARD, INDEV_MOUSE, INDEV_KEYBOARD | INDEV_MOUSE, INDEV_GAMEPAD | INDEV_TOUCHSTICKS, 0 };

	for (size_t n = 0; n < ARRLEN(with) * NUM_WAYS; n++)
	{
		const int way = n % NUM_WAYS, before = failed;
		const qboolean open = n / NUM_WAYS < 3;
		menuframework_s *m = Options(VIDPLAT_IOS, with[n / NUM_WAYS]);
		int i;

		RowAt(m, &s_options_keys_action, &i);
		m->cursor = i;
		CHECK(!strstr(kp_draw(), "connect a keyboard or a mouse") == open);
		CHECK(!strstr(drawn, "which key does what") != open);
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == (open ? &s_keys_menu : m));

		if (failed != before)
		{
			printf("  key bindings, devices %d, way %d\n", with[n / NUM_WAYS], way);
		}
	}

	/* an Apple TV's remote sends keys, and SDL lists no keyboard for it: the row is never grey there */
	{
		menuframework_s *m = Options(VIDPLAT_TVOS, 0);
		int i;

		RowAt(m, &s_options_keys_action, &i);
		m->cursor = i;
		CHECK(strstr(kp_draw(), "which key does what"));
		Open(m, i, WAY_KEY);
		CHECK(M_GetActiveMenu() == &s_keys_menu);
	}

	OptionsEnd();
}

/* the slider gives way to "custom", or comes back, under a finger that is down: it lifts on another row than it chose */
static void
test_custom_speed_is_another_row(void)
{
	for (int was = 0; was < 2; was++)
	{
		menuframework_s *m = Options(VIDPLAT_IOS, ALL_DEVICES);
		float x, y;
		int i;

		joy_custom = was;
		joy_applied = 0;
		RowAt(m, &s_options_joy_slider, &i);
		m->cursor = i;
		kp_draw();
		x = m->x + (RCOLUMN_OFFSET + 4) * SCALE;
		y = (m->y + ((menucommon_s *)m->items[i])->y + 4) * SCALE;
		FingerDown(1, x, y);
		joy_custom = !was;
		CHECK(!strstr(kp_draw(), "custom") == was);
		CHECK(!FingerUp(1) && !set_calls && !joy_applied && !strstr(kp_draw(), "lose custom?"));

		/* and with nothing changed it counts: right of the knob, or on "custom" */
		x += was ? 80 * SCALE : 0;
		FingerDown(1, x, y);
		kp_draw();
		CHECK(FingerUp(1));
		CHECK(was ? (set_calls == 1) : (!set_calls && strstr(kp_draw(), "lose custom?") != NULL));
	}

	/* set on the page behind the row, then Escape and a step with no frame between them: it asks */
	{
		menuframework_s *m = Options(VIDPLAT_MAC, ALL_DEVICES);
		int i;

		joy_applied = 0;
		RowAt(m, &s_options_joy_slider, &i);
		Open(m, i, WAY_KEY);
		CHECK(M_GetActiveMenu() == &s_joy_menu);
		joy_custom = true;
		M_Keydown(K_ESCAPE);
		M_Keydown(K_RIGHTARROW);
		CHECK(!set_calls && !joy_applied && strstr(kp_draw(), "lose custom?"));
	}

	OptionsEnd();
}

/* TASK385, slice 4: "go back to", on the video page, by each way: the preset that a value was changed of, and the page
   stays with the player's own settings as the next one; then those, the page there still, and the save is empty. Grey, it
   does nothing */
static void
test_row_go_back(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		const int before = failed;
		menuframework_s *m;
		float x, y;
		int i;

		OnGlass(&glasses[0]);
		num_video_set = 0;
		OpenVideoPage((const char *const[]){ NULL });
		VideoSet("vid_gpu_speed", "1 v2 11 Apple M6");
		VideoSet("r_presentation", "0");
		VideoSet("vid_preset_saved", "preset=1:effects:0.5 r_anisotropic=4 r_rt_sun=0");
		VID_MenuRestarted();
		M_ForceMenuOff();
		OpenVideoPage((const char *const[]){ NULL });
		m = M_GetActiveMenu();
		i = ItemNamed("go back to");
		m->cursor = i;
		CHECK(strstr(kp_draw(), "my own settings") && strstr(drawn, "your values from before"));

		/* a value changed while the page is open, as a server's line can; a finger that was down before does neither */
		ItemAt(m, i, &x, &y);
		FingerDown(2, x, y);
		VideoSet("r_rt_sun", "0");
		CHECK(strstr(kp_draw(), "Balanced") && strstr(drawn, "chosen again") && !strstr(drawn, "my own settings"));
		CHECK(!FingerUp(2) && M_GetActiveMenu() == m && Cvar_VariableValue("r_rt_sun") == 0 && Cvar_VariableString("vid_preset_saved")[0]);
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == m && Cvar_VariableValue("r_rt_sun") == 1 && Cvar_VariableValue("r_anisotropic") == 16);
		CHECK(!strncmp(Cvar_VariableString("vid_preset_saved"), "preset=1:effects:", 17));
		CHECK(strstr(Cvar_VariableString("vid_preset_saved"), " r_anisotropic=4 r_rt_sun=0") != NULL);
		CHECK(strstr(kp_draw(), "my own settings") && strstr(drawn, "your values from before"));

		Open(m, i, way);
		CHECK(M_GetActiveMenu() == m && Cvar_VariableValue("r_rt_sun") == 0 && Cvar_VariableValue("r_anisotropic") == 4);
		CHECK(!Cvar_VariableString("vid_preset_saved")[0]);
		M_ForceMenuOff();

		OpenVideoPage((const char *const[]){ NULL });
		m = M_GetActiveMenu();
		m->cursor = i;
		CHECK(strstr(kp_draw(), "no preset was chosen yet"));
		num_video_set = 0;
		VideoSet("vid_preset_saved", "");
		VideoSet("r_md5", "0");
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == m && num_video_set == 2);
		M_ForceMenuOff();
		VID_MenuRestarted();

		if (failed != before)
		{
			printf("  \"go back to\", way %d\n", way);
		}
	}

	video_real = false;
	num_video_set = 0;
}

/* the video page, or the one behind its door, "fine textures..." (TASK387); cvars keep what is
   written */
static menuframework_s *
Textures(vidplat_t platform, qboolean door)
{
	VidRules_SetPlatform(platform);
	OnGlass(&glasses[0]);
	M_ForceMenuOff();
	video_real = true;
	num_video_set = 0;
	VideoSet("r_md5", "0");
	VideoSet("r_retexturing", "0");
	VideoSet("r_anisotropic", "2");
	VideoSet("gl_texturemode", "GL_NEAREST");
	OpenVideoPage(door ? (const char *const[]){ NULL } : (const char *const[]){ "fine textures...", NULL });
	VID_MenuRestarted();
	kp_draw();
	set_calls = restarts = 0;
	command[0] = '\0';
	return M_GetActiveMenu();
}

static void
TexturesEnd(void)
{
	M_ForceMenuOff();
	VID_MenuRestarted();
	VidRules_SetPlatform(VIDPLAT_MAC);
	video_real = false;
	num_video_set = 0;
	up_running = up_ended = 0;
}

/* every row of the page and its door by key, gamepad, a pinch and a tap, as a Mac and as an iPhone */
static void
test_textures_page(void)
{
	static const vidplat_t plats[] = { VIDPLAT_MAC, VIDPLAT_IOS };
	static const struct { const char *name, *cvar, *to; } rows[] = {
		{ "fine models", "r_md5", "1" }, { "texture filter", "gl_texturemode", "GL_LINEAR" },
		{ "anisotropy", "r_anisotropic", "4" }, { "copy size", NULL, "4x" }, { "write again", NULL, "yes" },
	};

	for (int n = 0; n < NUM_WAYS * (int)ARRLEN(plats); n++)
	{
		const int way = n % NUM_WAYS, before = failed;
		const vidplat_t plat = plats[n / NUM_WAYS];
		menuframework_s *m = Textures(plat, true), *page;
		int i = ItemNamed("fine textures...");

		/* the door says how it is opened here, where there are no copies */
		m->cursor = i;
		CHECK(strstr(kp_draw(), (plat == VIDPLAT_IOS) ? "no copies yet: tap name to make them" : "no copies yet: open this to make them"));

		/* the door: its value is switched and the page stays; its name opens the page behind it, after the restart that
		   the change waits for, and Back is on it */
		Change(m, i, way);
		CHECK(M_GetActiveMenu() == m && Cvar_VariableValue("r_retexturing") == 1 && !restarts);
		Open(m, i, way);
		CHECK(OnTextures() && restarts == 1);
		VID_MenuRestarted();
		M_Keydown(K_ESCAPE);
		CHECK(M_GetActiveMenu() == m && m->cursor == i && restarts == 1);

		/* each list */
		page = Textures(plat, false);

		for (size_t r = 0; r < ARRLEN(rows); r++)
		{
			i = ItemNamed(rows[r].name);
			Change(page, i, way);
			CHECK(M_GetActiveMenu() == page && !strcmp(rows[r].cvar ? Cvar_VariableString(rows[r].cvar) :
				((menulist_s *)page->items[i])->itemnames[((menulist_s *)page->items[i])->curvalue], rows[r].to));
			M_Keydown(K_LEFTARROW);	/* and back, for the next way */
		}

		/* the import, with no path */
		Open(page, ItemNamed("import models"), way);
		CHECK(M_GetActiveMenu() == page && !command[0] && strstr(kp_draw(), "type the path above"));

		/* and with one: gfx_import_refuses_a_control_character (tests/unit/test_gfx_saved.c) types it */
		Q_strlcpy(((menufield_s *)page->items[ItemNamed("re-release pak0")])->buffer, "x", 2);
		kp_draw();
		Open(page, ItemNamed("import models"), way);
		CHECK(!M_GetActiveMenu() && !strcmp(command, "import_md5 \"x\"\n"));

		/* a run: what waits for a restart gets it before the page that asks, and none comes in the run */
		up_plan = (upscale_plan_t){ 7, 1ull << 30, 2ull << 30, 1 };
		VID_MenuRestarted();
		restarts = 0;
		page = Textures(plat, false);
		Change(page, ItemNamed("fine models"), way);
		CHECK(Cvar_VariableValue("r_md5") == 1 && !restarts);
		Open(page, ItemNamed("scale2x"), way);
		CHECK(M_GetActiveMenu() == &s_upscale_confirm_menu && restarts == 1);
		VID_MenuRestarted();
		Open(&s_upscale_confirm_menu, 0, way);
		CHECK(M_UpscalePageShown() && strstr(command, "upscale_textures ") == command);
		up_running = 1;

		/* left by the game, and opened again: the run goes on, and nothing starts another */
		M_ForceMenuOff();
		up_cancels = 0;
		page = Textures(plat, false);
		command[0] = '\0';

		for (int k = 0; k < ((plat == VIDPLAT_MAC) ? 3 : 1); k++)
		{
			static const char *const makes[] = { "scale2x", "MetalFX spatial", "VideoToolbox ML" };

			Open(page, ItemNamed(makes[k]), way);
			CHECK(M_GetActiveMenu() == page && !command[0] && strstr(kp_draw(), "a run is on"));
		}

		CHECK(!restarts && !up_cancels && up_running);
		M_Keydown(K_ESCAPE);
		CHECK(!strcmp(M_GetActiveMenu()->banner, "m_banner_video") && !restarts && up_running);
		TexturesEnd();

		/* and what was changed on Video, the page under the one that asks */
		VidRules_SetPlatform(plat);
		video_real = true;
		VideoSet("vid_gamma", "1");
		VideoSet("vid_gpu_speed", "1 v2 11 Apple M6");
		OpenVideoPage((const char *const[]){ NULL });
		VID_MenuRestarted();
		page = M_GetActiveMenu();
		page->cursor = ItemNamed("brightness");
		restarts = 0;
		M_Keydown(K_RIGHTARROW);
		CHECK(!restarts && Cvar_VariableValue("vid_gamma") != 1 && strstr(kp_draw(), "the renderer restarts when you leave"));
		Open(page, ItemNamed("fine textures..."), way);
		page = M_GetActiveMenu();
		Open(page, ItemNamed("scale2x"), way);
		CHECK(M_GetActiveMenu() == &s_upscale_confirm_menu && restarts == 1);
		VID_MenuRestarted();
		Open(&s_upscale_confirm_menu, 0, way);
		up_running = 1;
		M_ForceMenuOff();
		CHECK(restarts == 1 && up_running);

		/* changed there in a run, the row says what leaving ends, and no longer so once the run is over */
		OpenVideoPage((const char *const[]){ NULL });
		page = M_GetActiveMenu();
		page->cursor = ItemNamed("brightness");
		CHECK(!strstr(kp_draw(), "ends the run"));
		M_Keydown(K_RIGHTARROW);
		CHECK(strstr(kp_draw(), "leaving restarts and ends the run"));
		up_running = 0;
		CHECK(strstr(kp_draw(), "the renderer restarts when you leave"));
		TexturesEnd();

		/* Apple's scaler: grey with the reason on a Mac that has not got it, and not there on an iPhone */
		for (up_metalfx = 0; (plat == VIDPLAT_MAC) && (up_metalfx < 2); up_metalfx++)
		{
			page = Textures(plat, false);
			page->cursor = i = ItemNamed("MetalFX spatial");
			CHECK(!strstr(kp_draw(), "no MetalFX spatial scaler on this device") == up_metalfx);
			CHECK(!(((menucommon_s *)page->items[i])->flags & QMF_GRAYED) == up_metalfx);
			Open(page, i, way);
			CHECK((M_GetActiveMenu() == &s_upscale_confirm_menu) == up_metalfx);
			TexturesEnd();
		}

		up_metalfx = 0;

		if (failed != before)
		{
			printf("  the textures' page, way %d, platform %d\n", way, plat);
		}
	}
}

/* TASK389: a preset chosen for another size of the frame, as this file's is, is picked again by each way to press its row:
   the rows show it at once, with their stars, and nothing is written before the page is left */
static void
test_row_stale_preset(void)
{
	static const struct { vidplat_t plat; const char *says; } plats[] = {
		{ VIDPLAT_MAC, "aims at 60 fps; Enter fits it again" }, { VIDPLAT_IOS, "aims at 60 fps; tap name to fit again" },
		{ VIDPLAT_VISIONOS, "aims at 60 fps; pinch name to fit again" } };

	for (int n = 0; n < NUM_WAYS * (int)ARRLEN(plats); n++)
	{
		const int way = n % NUM_WAYS, before = failed;
		menuframework_s *m;
		int i, written;

		OnGlass(&glasses[0]);
		VidRules_SetPlatform(plats[n / NUM_WAYS].plat);
		num_video_set = 0;
		OpenVideoPage((const char *const[]){ NULL });
		/* chosen on this device: the look with the scalers that it has */
		M_GetActiveMenu()->cursor = ItemNamed("graphics preset");
		M_Keydown(K_LEFTARROW);
		M_ForceMenuOff();
		VID_MenuRestarted();
		Video_Open();
		M_GetActiveMenu()->cursor = ItemNamed("graphics preset");
		M_Keydown(K_RIGHTARROW);
		M_ForceMenuOff();
		VID_MenuRestarted();
		Video_Open();
		VideoSet("vid_gpu_speed", "1 v2 11 Apple M6");
		VID_MenuRestarted();
		m = M_GetActiveMenu();
		i = ItemNamed("graphics preset");
		m->cursor = i;
		if (!strstr(kp_draw(), plats[n / NUM_WAYS].says))
		{
			printf("  a stale preset says: %s\n", ((menucommon_s *)m->items[i])->statusbar);
			CHECK(!"the line of a stale preset");
		}
		CHECK(strstr(drawn, "Balanced") != NULL);
		written = num_video_set;
		restarts = 0;
		Open(m, i, way);
		CHECK(M_GetActiveMenu() == m && strstr(kp_draw(), "Balanced") && !strstr(drawn, plats[n / NUM_WAYS].says));
		CHECK(num_video_set == written && !restarts);
		CHECK((((menucommon_s *)m->items[ItemNamed("fine textures...")])->flags & QMF_STAR) && strchr(drawn, '*'));
		M_ForceMenuOff();
		CHECK(num_video_set > written && num_video_set < (int)ARRLEN(video_set));
		VID_MenuRestarted();
		Video_Open();
		CHECK(strstr(kp_draw(), "Balanced") && !strstr(drawn, plats[n / NUM_WAYS].says));	/* and it fits from now on */
		M_ForceMenuOff();
		if (failed != before)
		{
			printf("  a stale preset, way %d, platform %d\n", way, plats[n / NUM_WAYS].plat);
		}
	}
	VidRules_SetPlatform(VIDPLAT_MAC);
	video_real = false;
	num_video_set = 0;
}

/*
 * TASK387: a restart ends a run of upscale_textures, so while one is on each row that asks for a restart says so, and no
 * other row does. Every row of every page behind Video is found by its doors, stepped both ways and pressed, as each
 * platform: a row that comes later is held too.
 */
enum { ENDS_NOTHING, ENDS_BY_HAND, ENDS_OWN, ENDS_PRESET, ENDS_MODE, ENDS_BRIGHTNESS, ENDS_LIGHT, ENDS_SWITCH, ENDS_NUM };	/* what is there before */
static char ends_rows[1024];	/* the rows that restarted */
static int ends_cases;

static menuframework_s *
EndsOpen(const char **way, int before)
{
	/* the rows that wait, moved on Video, or the switch on the page Ray tracing, before another one is used */
	static const char *const first[ENDS_NUM] = { [ENDS_PRESET] = "graphics preset", [ENDS_MODE] = "resolution",
		[ENDS_BRIGHTNESS] = "brightness", [ENDS_LIGHT] = "ray tracing...", [ENDS_SWITCH] = "shadows" };
	menuframework_s *m;

	/* what the case before asked for: its restart, the question after a mode, and the restart of the no */
	for (int i = 0; i < 3; i++)
	{
		M_ForceMenuOff();
		VID_MenuRestarted();
	}

	M_ForceMenuOff();
	up_running = num_video_set = 0;
	VideoSet("vid_gamma", "1");
	VideoSet("gl1_intensity", "2");
	VideoSet("gl1_minlight", "8");
	/* TASK388: "all light", from which a step is another light, or an older build's effects, whose first switch that moves
	   needs a restart */
	VideoSet("r_presentation", (before == ENDS_LIGHT) ? "3" : "1");

	if (before == ENDS_BY_HAND || before == ENDS_OWN)
	{
		/* "go back to" a preset, or to the player's own settings, with a value that the renderer reads as it starts */
		VideoSet("vid_gpu_speed", "1 v2 11 Apple M6");
		VideoSet("r_presentation", "0");
		VideoSet("vid_preset_saved", "preset=1:effects:0.5 r_md5=0");

		if (before == ENDS_BY_HAND)
		{
			VideoSet("r_md5", "0");
		}
	}

	VID_MenuRestarted();
	OpenVideoPage(way);
	m = M_GetActiveMenu();
	up_running = 1;
	restarts = 0;

	if (first[before])
	{
		m->cursor = ItemNamed(first[before]);
		M_Keydown(K_LEFTARROW);
		CHECK(!restarts && M_GetActiveMenu() == m);
	}

	return m;
}

/* what the row at the cursor says, drawn */
static qboolean
EndsSays(const char *what)
{
	return strstr(kp_draw(), what) != NULL;
}

static void
EndsRow(const char **way, int deep, int before, int i, int key, int steps)
{
	menuframework_s *const m = EndsOpen(way, before);
	const char *const name = ((menucommon_s *)m->items[i])->name;
	char row[64];
	qboolean says, surely;

	snprintf(row, sizeof(row), "%s/%s, ", deep ? way[deep - 1] : "Video", name);
	ends_cases++;
	m->cursor = i;
	says = surely = false;

	/* a row that asks first is pressed once more, and says it in its question too */
	for (int k = 0; (k < steps || (k == 1 && key == K_ENTER && EndsSays("select again"))) && !restarts && M_GetActiveMenu() == m; k++)
	{
		const qboolean asks = EndsSays("the run: select again");

		says = asks || EndsSays("ends the run");
		surely = asks || EndsSays("this restarts and ends the run");
		M_Keydown(key);
	}

	/* a second press answers the question of a row that asks first, "reset ray tracing" */
	if (key != K_ENTER || (steps > 1 && !restarts && M_GetActiveMenu() == m))
	{
		/* a step restarts nothing yet; the page is left then */
		CHECK(!restarts && M_GetActiveMenu() == m);
		says = surely = EndsSays("ends the run");
		up_running = 0;
		CHECK(!EndsSays("ends the run"));
		up_running = 1;
		M_Keydown(K_ESCAPE);
	}

	if (restarts ? !says : surely)
	{
		printf("  %s, platform %d, before %d, key %d x %d: %d restarts, and it %s so\n", row, VidRules_Platform(), before, key,
			steps, restarts, says ? "says" : "does not say");
		CHECK(!"a row says what ends the run");
	}

	if (restarts && !strstr(ends_rows, row))
	{
		snprintf(ends_rows + strlen(ends_rows), sizeof(ends_rows) - strlen(ends_rows), "%s", row);
	}
}

static void
EndsPage(const char **way, int deep, int before)
{
	const int num = EndsOpen(way, before)->nitems;

	for (int i = 0; i < num; i++)
	{
		const menucommon_s *const c = EndsOpen(way, before)->items[i];
		const char *const name = c->name;	/* a row that asks first has another one then */
		const size_t n = name ? strlen(name) : 0;
		const qboolean door = n > 3 && !strcmp(name + n - 3, "...") && !(c->flags & (QMF_GRAYED | QMF_SHUT));	/* now: a press can grey it */

		if (!n || c->type == MTYPE_SEPARATOR)
		{
			continue;
		}

		/* where a row waits already its own line says so, and only a press of another one asks for a restart itself */
		for (int k = 1; k <= 3 && before < ENDS_PRESET && (c->type == MTYPE_SPINCONTROL || c->type == MTYPE_SLIDER); k++)
		{
			EndsRow(way, deep, before, i, K_LEFTARROW, k);
			EndsRow(way, deep, before, i, K_RIGHTARROW, k);
		}

		EndsRow(way, deep, before, i, K_ENTER, 1);

		if (before < ENDS_PRESET)
		{
			EndsRow(way, deep, before, i, K_ENTER, 2);
		}

		if (door && before < ENDS_PRESET)
		{
			CHECK(deep + 1 < WALK_DEEP);
			way[deep] = name;
			way[deep + 1] = NULL;
			EndsPage(way, deep + 1, before);
			way[deep] = NULL;
		}
	}
}

static void
test_every_row_that_ends_a_run(void)
{
	/* that the walk gets there: each of these restarts */
	static const char *const rows[] = { "Video/graphics preset", "Video/go back to", "Video/ray tracing...", "Video/HDR...",
		"Video/MetalFX...", "Video/fine textures...", "Video/brightness", "Video/apply", "Video/advanced...",
		"advanced.../color intensity", "advanced.../minimum light", "ray tracing.../shadows", "ray tracing.../amounts...",
		"ray tracing.../reset ray tracing", "fine textures.../fine models" };
	static const char *way[WALK_DEEP + 1];

	OnGlass(&glasses[0]);
	ends_rows[0] = '\0';
	ends_cases = 0;

	for (int plat = 0; plat < VIDPLAT_COUNT; plat++)
	{
		VidRules_SetPlatform((vidplat_t)plat);

		for (int before = 0; before < ENDS_NUM; before++)
		{
			if (before != ENDS_MODE || VidRules_Has(PLATITEM_SCREEN))
			{
				way[0] = (before == ENDS_SWITCH) ? "ray tracing..." : NULL;
				EndsPage(way, before == ENDS_SWITCH, before);
				way[0] = NULL;
			}
		}
	}

	/* the switches and the light are one value: each of them says it, not the moved one alone */
	way[0] = "ray tracing...";
	EndsOpen(way, ENDS_SWITCH)->cursor = ItemNamed("sun");
	CHECK(EndsSays("leaving restarts and ends the run"));
	up_running = 0;
	CHECK(EndsSays("the renderer restarts when you leave"));
	way[0] = NULL;

	/* and with brightness moved on Video, the row of the page "MetalFX" that leaves every page */
	VidRules_SetPlatform(VIDPLAT_MAC);
	way[0] = "MetalFX...";
	EndsOpen((const char *[]){ NULL }, ENDS_BRIGHTNESS);
	M_GetActiveMenu()->cursor = ItemNamed(way[0]);
	M_Keydown(K_ENTER);
	M_GetActiveMenu()->cursor = ItemNamed("fit 3D resolution");
	CHECK(EndsSays("this restarts and ends the run"));
	M_Keydown(K_ENTER);
	CHECK(EndsSays("the run: select again") && !restarts);
	M_Keydown(K_ENTER);
	CHECK(restarts == 1);
	way[0] = NULL;

	for (size_t k = 0; k < ARRLEN(rows); k++)
	{
		if (!strstr(ends_rows, va("%s, ", rows[k])))
		{
			printf("  %s: never restarted the renderer\n", rows[k]);
			CHECK(!"the walk reaches each row that restarts");
		}
	}

	printf("menukey_test: what ends a run, %d cases: %s\n", ends_cases, ends_rows);
	(void)EndsOpen(way, ENDS_NOTHING);
	TexturesEnd();
}

static void
test_rows(void)
{
	test_every_row_that_ends_a_run();
	test_textures_page();
	test_row_switches_and_opens();
	test_a_macs_click_is_enter();
	test_row_grey_with_an_open_door();
	test_devices_come_and_go();
	test_help_says_what_opens();
	test_reset_names_full_screen();
	test_reset_asks_twice();
	test_custom_speed_asks_twice();
	test_custom_speed_is_another_row();
	test_keys_row_needs_one_of_two();
	test_music_row();
	test_row_go_back();
	test_row_stale_preset();
	test_every_row_that_ends_a_run();
}
