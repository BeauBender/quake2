/*
 * TASK386, slice 3 (docs/menus/STRUCTURE.md): Gamepad, its buttons,
 * stick tuning and gyro. menukey_test.c includes this file after
 * menurows.h, whose ways to use a row it takes.
 */

/* the rows of the two pages of buttons as they were before they were one: a name, and the command that a button gets */
static const struct { const char *name, *command; } buttons_were[2][20] =
{
	{
		{ "attack", "+attack" },
		{ "up / jump", "+moveup" },
		{ "down / crouch", "+movedown" },
		{ "next weapon", "weapnext" },
		{ "previous weapon", "weapprev" },
		{ "long range weapon", "cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle "
			"weapon_machinegun weapon_blaster" },
		{ "close range weapon", "cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist" },
		{ "explosive weapon", "cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher "
			"ammo_grenades" },
		{ "special weapon", "cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla "
			"ammo_trap" },
		{ "best safe weapon", "prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun "
			"weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster" },
		{ "best unsafe weapon", "prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun "
			"weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster "
			"weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun" },
		{ "center view", "centerview" },
		{ "inventory", "inven" },
		{ "use item", "invuse" },
		{ "drop item", "invdrop" },
		{ "prev item", "invprev" },
		{ "next item", "invnext" },
		{ "help computer", "cmd help" },
		{ "gyro off / on", "+gyroaction" },
		{ "hold for alt set", "+joyaltselector" }
	},
	{
		{ "next weapon", "weapnext" },
		{ "previous weapon", "weapprev" },
		{ "long range weapon", "cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle "
			"weapon_machinegun weapon_blaster" },
		{ "close range weapon", "cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist" },
		{ "explosive weapon", "cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher "
			"ammo_grenades" },
		{ "special weapon", "cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla "
			"ammo_trap" },
		{ "best safe weapon", "prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun "
			"weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster" },
		{ "best unsafe weapon", "prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun "
			"weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster "
			"weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun" },
		{ "center view", "centerview" },
		{ "inventory", "inven" },
		{ "use item", "invuse" },
		{ "drop item", "invdrop" },
		{ "prev item", "invprev" },
		{ "next item", "invnext" },
		{ "invulnerability", "use invulnerability" },
		{ "rebreather", "use rebreather" },
		{ "environment suit", "use environment suit" },
		{ "power shield", "use power shield" },
		{ "quad damage", "use quad damage" },
		{ "help computer", "cmd help" }
	}
};

/* what sdl3.c says of a gamepad with all that the pages ask for */
#define WHOLE_PAD (INDEV_GAMEPAD | INDEV_RUMBLE | INDEV_GYRO)

static cvar_t pads_layout = { .name = "joy_layout", .string = "" };
static cvar_t *layout_was;

/* a page of the gamepad with these devices, drawn; cvars keep what is written */
static menuframework_s *
PadPage(void (*open)(void), int connected)
{
	OnGlass(&glasses[0]);
	M_ForceMenuOff();
	video_real = true;
	num_video_set = 0;
	uncalibrated = false;
	devices = connected;
	pads_layout.value = 0;
	joy_layout = &pads_layout;
	open();
	M_GetActiveMenu()->cursor = 0;
	kp_draw();
	set_calls = 0;
	command[0] = '\0';
	return M_GetActiveMenu();
}

static void
PadsEnd(void)
{
	OptionsEnd();
	uncalibrated = false;
	joy_layout = layout_was;
	Key_FreeBindings();
}

/* the page has these rows, in this order; a name of NULL ends them */
static void
CheckRows(const menuframework_s *m, const char *const *names)
{
	int i = 0;

	for (; names[i]; i++)
	{
		CHECK(i < m->nitems && !strcmp(((const menucommon_s *)m->items[i])->name, names[i]));
	}

	CHECK(i == m->nitems);
}

/* the rows that are grey, by the order on the page, one letter each: '-' live, '.' a text */
static const char *
GreyRows(const menuframework_s *m)
{
	static char grey[32];
	int i;

	for (i = 0; i < m->nitems && i < (int)sizeof(grey) - 1; i++)
	{
		const menucommon_s *const c = m->items[i];

		grey[i] = (c->type == MTYPE_SEPARATOR) ? '.' : (c->flags & QMF_GRAYED) ? 'G' : '-';
	}

	grey[i] = '\0';
	return grey;
}

static const char *
HelpAt(menuframework_s *m, int i)
{
	m->cursor = i;
	kp_draw();
	return ((const menucommon_s *)m->items[i])->statusbar;
}

static const char *const gamepad_rows[] = { "invert look", "stick layout", "rumble", "buttons...", "stick tuning...", "gyro...", NULL };
static const char *const tuning_rows[] = { "turn speed", "pitch speed", "extra turn speed", "extra pitch speed", "ramp time",
	"left stick", "expo", "snap to axis", "deadzone", "right stick", "expo", "snap to axis", "deadzone", "both sticks",
	"outer threshold", NULL };
static const char *const gyro_rows[] = { "gyro mode", "gyro space", "local roll", "turn speed", "pitch speed", "tightening",
	"smoothing", "acceleration", "multiplier", "lower threshold", "upper threshold", "place the gamepad on a flat,",
	"stable surface, then", "calibrate", NULL };

/* the same rows with each gamepad and with none: what it lacks is grey, says why, and comes back with another one while
   the page is open; the cursor stays on its row */
static void
test_pads_come_and_go(void)
{
	static const struct { int devices; const char *gamepad, *tuning, *gyro, *rumble_says, *gyro_says; } pads[] = {
		{ WHOLE_PAD, "------", "-----.---.---.-", "-----------..-", "0 is off", "aim by turning the gamepad" },
		{ INDEV_GAMEPAD | INDEV_GYRO, "--G---", "-----.---.---.-", "-----------..-", "this gamepad has no rumble",
			"aim by turning the gamepad" },
		{ INDEV_GAMEPAD | INDEV_RUMBLE, "-----G", "-----.---.---.-", "GGGGGGGGGGG..G", "0 is off", "this gamepad has no gyro" },
		{ INDEV_GAMEPAD | INDEV_GYRO_ALONE, "--G--G", "-----.---.---.-", "GGGGGGGGGGG..G", "this gamepad has no rumble",
			"this gamepad has no acceleration sensor" },
		{ INDEV_TOUCHSTICKS, "--G--G", "-----.---.---.-", "GGGGGGGGGGG..G", "connect a gamepad with rumble",
			"connect a gamepad with a gyro" },
		/* a keyboard and a mouse are no gamepad: an iPhone whose touch controls are off, or an Apple TV with its remote */
		{ INDEV_KEYBOARD | INDEV_MOUSE, "GGGGGG", "GGGGG.GGG.GGG.G", "GGGGGGGGGGG..G", "connect a gamepad", "connect a gamepad" }
	};
	static const struct { void (*open)(void); const char *const *rows; } pages[] = {
		{ M_Menu_Joy_f, gamepad_rows }, { M_Menu_Stick_f, tuning_rows }, { M_Menu_Gyro_f, gyro_rows }
	};

	for (size_t p = 0; p < ARRLEN(pages); p++)
	{
		menuframework_s *m;

		/* opened with each of them, and with no row that waits for another: local space, the first one, and acceleration on */
		for (size_t i = 0; i <= ARRLEN(pads); i++)
		{
			const size_t k = i % ARRLEN(pads);

			m = PadPage(pages[p].open, pads[k].devices);
			VideoSet("gyro_acceleration", "1");
			M_ForceMenuOff();
			pages[p].open();
			kp_draw();
			CheckRows(m, pages[p].rows);
			CHECK(!strcmp(GreyRows(m), (p == 0) ? pads[k].gamepad : (p == 1) ? pads[k].tuning : pads[k].gyro));
		}

		for (int cursor = 0; cursor < m->nitems; cursor++)
		{
			if (((menucommon_s *)m->items[cursor])->type == MTYPE_SEPARATOR)
			{
				continue;
			}

			/* from each gamepad to each other one */
			for (size_t n = 0; n < ARRLEN(pads) * ARRLEN(pads) * 2; n++)
			{
				const size_t i = (n & 1) ? n / 2 % ARRLEN(pads) : n / 2 / ARRLEN(pads);
				const char *const grey = (p == 0) ? pads[i].gamepad : (p == 1) ? pads[i].tuning : pads[i].gyro;
				const int before = failed;
				const char *help;

				m->cursor = cursor;
				devices = pads[i].devices;
				kp_draw();
				help = ((const menucommon_s *)m->items[cursor])->statusbar;
				CheckRows(m, pages[p].rows);
				CHECK(!strcmp(GreyRows(m), grey) && m->cursor == cursor && M_GetActiveMenu() == m && !set_calls);

				/* the reason is the help line, and what is live says what it does */
				if (grey[cursor] == 'G')
				{
					CHECK(!strcmp(help, (p == 0 && cursor == 2) ? pads[i].rumble_says : (p != 1) ? pads[i].gyro_says : "connect a gamepad"));
					M_Keydown(K_RIGHTARROW);
					M_Keydown(K_ENTER);
					M_Keydown(K_BTN_SOUTH);
					CHECK(!set_calls && M_GetActiveMenu() == m && m->cursor == cursor && !strcmp(help, HelpAt(m, cursor)));
				}
				else
				{
					CHECK(!strstr(help, "connect") && !strstr(help, "this gamepad"));
				}

				if (failed != before)
				{
					printf("  %s, devices %d: grey \"%s\", row %d says \"%s\"\n", m->title, devices, GreyRows(m), cursor, help);
				}
			}
		}
	}

	PadsEnd();
}

/* the rows that another row of the page rules out: grey at once, by each way, and the page stays as it is */
static void
test_gyro_rows_that_wait(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *const m = PadPage(M_Menu_Gyro_f, WHOLE_PAD);
		int space, accel;

		RowAt(m, &s_gyro_space_box, &space);
		RowAt(m, &s_gyro_acceleration_box, &accel);
		CHECK(!strcmp(GreyRows(m), "--------GGG..-"));
		CHECK(!strcmp(HelpAt(m, 8), "acceleration is off") && !strcmp(HelpAt(m, 2), "rolling the gamepad turns you too"));

		Change(m, space, way);
		kp_draw();
		CHECK(set_calls == 1 && !strcmp(set_name, "gyro_space") && set_value == 1 && !strcmp(GreyRows(m), "--G-----GGG..-"));
		CHECK(m->cursor == space && m_menudepth == 1 && !strcmp(HelpAt(m, 2), "only in local space"));
		Change(m, accel, way);
		kp_draw();
		CHECK(set_calls == 2 && !strcmp(set_name, "gyro_acceleration") && set_value == 1 && !strcmp(GreyRows(m), "--G--------..-"));
		CHECK(m->cursor == accel);

		/* opened so, the page has the same rows */
		M_ForceMenuOff();
		M_Menu_Gyro_f();
		kp_draw();
		CheckRows(m, gyro_rows);
		CHECK(!strcmp(GreyRows(m), "--G--------..-"));

		/* and the greyed one keeps its value, which it shows */
		Change(m, 2, way);
		Open(m, 2, way);
		CHECK(set_calls == 2 && s_gyro_local_roll_box.curvalue == 0);

		/* one that was never calibrated says so on the first row and on its own, and no more once it is */
		uncalibrated = true;
		CHECK(!strcmp(HelpAt(m, 0), "calibrate the gyro first, at the bottom") && !strcmp(HelpAt(m, 13), "not done yet; takes a few seconds"));
		calibrations = 0;
		Open(m, 13, way);
		CHECK(calibrations == 1 && Menu_PopupActive(&m_popup));
		CalibrationFinishedCallback();
		Menu_ClosePopup(&m_popup);
		uncalibrated = false;
		CHECK(!strcmp(HelpAt(m, 0), "when the gyro aims") && !strcmp(HelpAt(m, 13), "takes a few seconds"));

		/* the gyro went after the last frame */
		devices = INDEV_GAMEPAD;
		CalibrateGyroFunc(NULL);
		CHECK(calibrations == 1);
	}

	PadsEnd();
}

/* the layouts: without a gyro flick stick is listed as "(n/a)", which writes nothing and gives way once the row is left */
static void
test_stick_layouts(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *const m = PadPage(M_Menu_Joy_f, WHOLE_PAD);
		menulist_s *const l = &s_joy_layout_box;
		int i;

		RowAt(m, l, &i);

		/* with one, each of the six, as before */
		for (int v = 1; v < 6; v++)
		{
			Change(m, i, way);
			CHECK(set_calls == v && !strcmp(set_name, "joy_layout") && set_value == v && l->curvalue == v);
			pads_layout.value = set_value;
		}

		CHECK(strstr(kp_draw(), "flick stick spaw") && !strstr(drawn, "(n/a)"));

		/* the gyro goes: the layout in force stays, and can be left for each other one */
		devices = INDEV_GAMEPAD | INDEV_RUMBLE;
		CHECK(strstr(kp_draw(), "flick stick spaw") && l->curvalue == 5);
		m->cursor = i;
		M_Keydown(K_LEFTARROW);
		CHECK(set_value == 4 && l->curvalue == 4);
		pads_layout.value = 4;
		M_Keydown(K_LEFTARROW);
		CHECK(set_value == 3 && l->curvalue == 3);
		pads_layout.value = 3;

		/* and back it is not to be had */
		set_calls = 0;
		Change(m, i, way);
		CHECK(!set_calls && strstr(kp_draw(), "flick stick (n/a)") && strstr(drawn, "needs a gyro, to look up and down"));

		if (way < WAY_CLICK)
		{
			Change(m, i, way);	/* the last one of the list */
			CHECK(!set_calls && l->curvalue == 4);
		}

		m->cursor = 0;
		CHECK(strstr(kp_draw(), "legacy southpaw") && !strstr(drawn, "(n/a)") && l->curvalue == 3);

		/* a gyro comes while the "(n/a)" is shown: the row says what is in force */
		Change(m, i, way);
		kp_draw();
		devices = WHOLE_PAD;
		CHECK(strstr(kp_draw(), "legacy southpaw") && l->curvalue == 3 && !set_calls);
	}

	PadsEnd();
}

/* each slider goes from its lowest to its highest value by the steps that it had, and no further */
static void
test_pad_sliders(void)
{
	static const struct { void (*open)(void); menuslider_s *s; const char *cvar; float min, max, step; } were[] = {
		{ M_Menu_Joy_f, &s_joy_haptic_slider, "joy_haptic_magnitude", 0, 2, 0.1f },
		{ M_Menu_Stick_f, &s_joy_yawspeed_slider, "joy_yawspeed", 0, 720, 10 },
		{ M_Menu_Stick_f, &s_joy_pitchspeed_slider, "joy_pitchspeed", 0, 720, 10 },
		{ M_Menu_Stick_f, &s_joy_extra_yawspeed_slider, "joy_extra_yawspeed", 0, 720, 10 },
		{ M_Menu_Stick_f, &s_joy_extra_pitchspeed_slider, "joy_extra_pitchspeed", 0, 720, 10 },
		{ M_Menu_Stick_f, &s_joy_ramp_time_slider, "joy_ramp_time", 0, 1, 0.05f },
		{ M_Menu_Stick_f, &s_stk_expo_slider[0], "joy_left_expo", 1, 5, 0.1f },
		{ M_Menu_Stick_f, &s_stk_deadzone_slider[0], "joy_left_snapaxis", 0, 0.5f, 0.01f },
		{ M_Menu_Stick_f, &s_stk_deadzone_slider[1], "joy_left_deadzone", 0, 0.5f, 0.01f },
		{ M_Menu_Stick_f, &s_stk_expo_slider[1], "joy_right_expo", 1, 5, 0.1f },
		{ M_Menu_Stick_f, &s_stk_deadzone_slider[2], "joy_right_snapaxis", 0, 0.5f, 0.01f },
		{ M_Menu_Stick_f, &s_stk_deadzone_slider[3], "joy_right_deadzone", 0, 0.5f, 0.01f },
		{ M_Menu_Stick_f, &s_stk_threshold_slider, "joy_outer_threshold", 0, 0.3f, 0.01f },
		{ M_Menu_Gyro_f, &s_gyro_yawsensitivity_slider, "gyro_yawsensitivity", 0, 20, 0.1f },
		{ M_Menu_Gyro_f, &s_gyro_pitchsensitivity_slider, "gyro_pitchsensitivity", 0, 20, 0.1f },
		{ M_Menu_Gyro_f, &s_gyro_tightening_slider, "gyro_tightening", 0, 50, 0.5f },
		{ M_Menu_Gyro_f, &s_gyro_smoothing_slider, "gyro_smoothing", 0, 50, 0.5f },
		{ M_Menu_Gyro_f, &s_gyro_accel_mult_slider, "gyro_accel_multiplier", 1, 20, 0.1f },
		{ M_Menu_Gyro_f, &s_gyro_accel_lower_thresh_slider, "gyro_accel_lower_thresh", 0, 300, 5 },
		{ M_Menu_Gyro_f, &s_gyro_accel_upper_thresh_slider, "gyro_accel_upper_thresh", 0, 300, 5 }
	};

	for (int n = 0; n < (int)ARRLEN(were) * NUM_WAYS; n++)
	{
		const int r = n / NUM_WAYS, way = n % NUM_WAYS, before = failed;
		const float min = were[r].min, max = were[r].max, step = were[r].step;
		const qboolean by_key = way == WAY_KEY || way == WAY_PAD;
		const struct { float from, up, down; } at[] = {
			{ min, min + step, min }, { min + step, min + 2 * step, min }, { max - step, max, max - 2 * step }, { max, max, max - step }
		};
		menuframework_s *m = PadPage(were[r].open, WHOLE_PAD);
		int i;

		RowAt(m, were[r].s, &i);

		for (size_t k = 0; k < ARRLEN(at) * 2; k++)
		{
			const float from = at[k / 2].from, to = (k & 1) ? at[k / 2].down : at[k / 2].up;

			num_video_set = 0;
			VideoSet("gyro_acceleration", "1");
			VideoSet(were[r].cvar, va("%.6f", from));
			s_gyro_acceleration_box.curvalue = 1;
			kp_draw();
			set_calls = 0;

			if (by_key)
			{
				m->cursor = i;
				M_Keydown((way == WAY_KEY) ? ((k & 1) ? K_LEFTARROW : K_RIGHTARROW) : (k & 1) ? K_DPAD_LEFT : K_DPAD_RIGHT);
			}
			else
			{
				PressValue(m, i, way, !(k & 1));
			}

			/* the upper threshold goes with the lower one */
			CHECK((set_calls != 0) == (from != to) && fabsf(Cvar_VariableValue(were[r].cvar) - to) < 0.001f);
		}

		if (failed != before)
		{
			printf("  %s, way %d\n", were[r].cvar, way);
		}
	}

	PadsEnd();
}

/* the lists write what they wrote: each value from the first to the last */
static void
test_pad_lists(void)
{
	static const struct { menulist_s *l; const char *cvar; int num; } were[] = {
		{ &s_gyro_mode_box, "gyro_mode", 4 }, { &s_gyro_space_box, "gyro_space", 3 }, { &s_gyro_local_roll_box, "gyro_local_roll", 3 },
		{ &s_gyro_acceleration_box, "gyro_acceleration", 2 }
	};

	for (int n = 0; n < (int)ARRLEN(were) * NUM_WAYS; n++)
	{
		menuframework_s *const m = PadPage(M_Menu_Gyro_f, WHOLE_PAD);
		int i, v = 1;

		RowAt(m, were[n / NUM_WAYS].l, &i);
		were[n / NUM_WAYS].l->curvalue = 0;

		for (; v < were[n / NUM_WAYS].num; v++)
		{
			Change(m, i, n % NUM_WAYS);
			CHECK(set_calls == v && !strcmp(set_name, were[n / NUM_WAYS].cvar) && set_value == v);
		}

		CHECK(!were[n / NUM_WAYS].l->itemnames[v]);
	}

	/* and the sign of the pitch speed, whose size stays */
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *const m = PadPage(M_Menu_Joy_f, WHOLE_PAD);

		VideoSet("joy_pitchspeed", "150");
		Change(m, 0, way);
		CHECK(set_calls == 1 && !strcmp(set_name, "joy_pitchspeed") && set_value == -150);
	}

	PadsEnd();
}

/* the doors of the page open theirs, and Back is on the row that was left */
static void
test_pad_doors(void)
{
	static const struct { void *item; menuframework_s *page; } doors[] = {
		{ &s_joy_customize_buttons_action, &s_controller_buttons_menu }, { &s_joy_stickcfg_action, &s_sticks_config_menu },
		{ &s_joy_gyro_action, &s_gyro_menu }
	};

	for (int n = 0; n < (int)ARRLEN(doors) * NUM_WAYS; n++)
	{
		menuframework_s *const m = PadPage(M_Menu_Joy_f, WHOLE_PAD);
		int i;

		RowAt(m, doors[n / NUM_WAYS].item, &i);
		Open(m, i, n % NUM_WAYS);
		CHECK(M_GetActiveMenu() == doors[n / NUM_WAYS].page && !set_calls);
		M_Keydown(K_ESCAPE);
		CHECK(M_GetActiveMenu() == m && m->cursor == i);
	}

	PadsEnd();
}

/* the page shows this set: each of its rows, by its name */
static qboolean
ShowsSet(const menuframework_s *m, int set)
{
	qboolean same = m->nitems == 21 && s_controller_set_box.curvalue == set && !strcmp(((menucommon_s *)m->items[0])->name, "showing");

	for (int i = 0; same && i < 20; i++)
	{
		same = !strcmp(((menucommon_s *)m->items[1 + i])->name, buttons_were[set][i].name);
	}

	return same && strstr(kp_draw(), set ? "alt set" : "main set");
}

/* each row of both sets binds the command that it bound, by each way to begin, and clears it, and nothing of the other set */
static void
test_both_sets_bind_what_they_bound(void)
{
	const int alternate = K_JOY_FIRST_BTN_ALT - K_JOY_FIRST_BTN;

	for (int n = 0; n < 2 * 20 * NUM_WAYS; n++)
	{
		const int set = n / NUM_WAYS / 20, row = n / NUM_WAYS % 20, way = n % NUM_WAYS, before = failed;
		const char *const does = buttons_were[set][row].command;
		menuframework_s *const m = PadPage(set ? M_Menu_ControllerAltButtons_f : M_Menu_ControllerButtons_f, WHOLE_PAD);
		const int button = K_BTN_EAST, had = K_DPAD_UP;

		Key_FreeBindings();
		CHECK(ShowsSet(m, set));
		Open(m, 1 + row, way);
		CHECK(menukeyitem_bind && !strcmp(m->statusbar, "press a button for this action"));
		M_Keydown(button);
		CHECK(!menukeyitem_bind && !strcmp(command, va("bind \"%s\" \"%s\"\n", gamepadbtns[button - K_JOY_FIRST_BTN + set * alternate], does)));

		/* cleared: the button of this set, and not the one of the other */
		Key_SetBinding(had, does);
		Key_SetBinding(had + alternate, does);
		kp_draw();
		M_Keydown((n & 1) ? K_BACKSPACE : K_BTN_NORTH);
		CHECK(!keybindings[had + set * alternate] || !keybindings[had + set * alternate][0]);
		CHECK(keybindings[had + !set * alternate] && !strcmp(keybindings[had + !set * alternate], does));

		if (failed != before)
		{
			printf("  set %d, \"%s\", way %d: %s\n", set, buttons_were[set][row].name, way, command);
		}
	}

	PadsEnd();
}

/* "showing" changes the set in place, by each way, and no way to use it binds or clears anything */
static void
test_showing_the_other_set(void)
{
	for (int way = 0; way < NUM_WAYS; way++)
	{
		menuframework_s *m = PadPage(M_Menu_ControllerButtons_f, WHOLE_PAD);
		float x, y;

		Key_SetBinding(K_DPAD_UP, "+attack");
		Key_SetBinding(ALT_OF(K_DPAD_UP), "weapnext");
		CHECK(ShowsSet(m, 0) && strstr(drawn, "alt set: with the button for it held"));
		m->cursor = 0;
		M_Keydown(K_ENTER);
		M_Keydown(K_DEL);
		M_Keydown(K_BACKSPACE);
		CHECK(!menukeyitem_bind && !command[0] && !set_calls && !strcmp(keybindings[K_DPAD_UP], "+attack"));

		Change(m, 0, way);
		CHECK(M_GetActiveMenu() == m && m_menudepth == 1 && m->cursor == 0 && ShowsSet(m, 1) && !command[0] && !set_calls);

		/* a finger on a row of the set before is on none of this one */
		ItemAt(m, 1, &x, &y);
		FingerDown(3, x, y);
		m->cursor = 0;
		M_Keydown(K_LEFTARROW);
		CHECK(ShowsSet(m, 0) && !FingerUp(3) && !menukeyitem_bind);
		FingerDown(3, x, y);
		CHECK(FingerUp(3) && menukeyitem_bind);
		M_Keydown(K_ESCAPE);

		/* the command of the other set shows it, that of the one shown closes the page as any page's does; a server's line
		   opens a page anew, which takes no key before it was seen (FIX523) */
		M_Menu_ControllerAltButtons_f();
		CHECK(M_GetActiveMenu() == m && m_menudepth == 1 && ShowsSet(m, 1));
		ByServer(M_Menu_ControllerButtons_f);
		CHECK(M_GetActiveMenu() == m && m_menudepth == 1);
		m->cursor = 1;
		M_Keydown(K_ENTER);
		CHECK(!menukeyitem_bind && ShowsSet(m, 0));
		M_Menu_ControllerButtons_f();
		CHECK(!M_GetActiveMenu());

		/* the door shows the first set, whatever was shown last */
		m = PadPage(M_Menu_ControllerAltButtons_f, WHOLE_PAD);
		CHECK(ShowsSet(m, 1));
		M_ForceMenuOff();
		m = PadPage(M_Menu_Joy_f, WHOLE_PAD);
		Open(m, 3, way);
		CHECK(M_GetActiveMenu() == &s_controller_buttons_menu && ShowsSet(M_GetActiveMenu(), 0));
	}

	PadsEnd();
}

/* the gamepad goes while the page is open: no row binds or clears, a wait for its button is over, and it comes back */
static void
test_buttons_without_a_gamepad(void)
{
	for (int n = 0; n < 2 * 21; n++)
	{
		const int set = n / 21, row = n % 21, before = failed;
		menuframework_s *const m = PadPage(set ? M_Menu_ControllerAltButtons_f : M_Menu_ControllerButtons_f, WHOLE_PAD);
		const int had = set ? ALT_OF(K_DPAD_UP) : K_DPAD_UP;

		if (row)
		{
			Key_SetBinding(had, buttons_were[set][row - 1].command);
			m->cursor = row;
			M_Keydown(K_ENTER);
			CHECK(menukeyitem_bind);
		}

		m->cursor = row;
		devices = INDEV_KEYBOARD | INDEV_MOUSE;
		CHECK(strstr(kp_draw(), "connect a gamepad") && !menukeyitem_bind && m->cursor == row && M_GetActiveMenu() == m);

		for (int way = 0; way < NUM_WAYS; way++)
		{
			Open(m, row, way);
			CHECK(!menukeyitem_bind);
		}

		M_Keydown(K_DEL);
		M_Keydown(K_RIGHTARROW);
		CHECK(!command[0] && s_controller_set_box.curvalue == set && (!row || !strcmp(keybindings[had], buttons_were[set][row - 1].command)));

		devices = INDEV_TOUCHSTICKS;	/* on an iPhone its own come back */
		CHECK(!strstr(kp_draw(), "connect a gamepad") && ShowsSet(m, set) && m->cursor == row);

		if (row)
		{
			M_Keydown(K_ENTER);
			CHECK(menukeyitem_bind);
			M_Keydown(K_ESCAPE);
		}

		if (failed != before)
		{
			printf("  set %d, row %d\n", set, row);
		}
	}

	PadsEnd();
}

static void
test_pads(void)
{
	layout_was = joy_layout;
	test_pads_come_and_go();
	test_gyro_rows_that_wait();
	test_stick_layouts();
	test_pad_sliders();
	test_pad_lists();
	test_pad_doors();
	test_both_sets_bind_what_they_bound();
	test_showing_the_other_set();
	test_buttons_without_a_gamepad();
}
