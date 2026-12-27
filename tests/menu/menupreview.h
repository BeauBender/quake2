/*
 * TASK390, slice 8 (docs/menus/STRUCTURE.md, "The preview"): the panel of the
 * Video pages, the view beside it, and the words about the picture.
 * menukey_test.c includes this file after menurows.h, whose ways to press a
 * row it takes: menu.c, qmenu.c, videomenu.c and touch.c are the real ones.
 *
 * Every page with a panel is drawn as a Mac's window, an iPad and a phone
 * held both ways has it, with the touch pad at each size and side and without
 * it, at each menu scale. With the panel no letter is off it or under a key,
 * and the view is not covered; without the room for it the page is, letter
 * for letter, the one without a panel. How often the view is drawn is
 * tests/unit/test_menu_hold.c's.
 */

static const char *const preview_pages[][4] = {
	{ NULL }, { "HDR..." }, { "MetalFX..." }, { "fine textures..." }, { "advanced..." }, { "ray tracing..." },
	{ "ray tracing...", "amounts..." }, { "advanced...", "optimizer..." },
	{ "advanced...", "optimizer...", "see the result" }	/* the longest list of changes */
};

/* the Mac's have no pad. panel: where it is at the automatic menu size and the usual pad: at the left, down to the pad's
   keys, between them, at the top; - where there is none */
enum { MAC, PAD };
static const struct { glass_t g; int kind; char panel; } preview_glass[] = {
	{ { "Mac, 5120x2880", 5120, 2880, 1 }, MAC, 'l' },
	{ { "Mac, 1920x1080", 1920, 1080, 1 }, MAC, 'l' },
	{ { "Mac, 1280x800", 1280, 800, 1 }, MAC, 'l' },
	{ { "Mac, 1024x768", 1024, 768, 1 }, MAC, 'l' },
	{ { "Mac, 640x480", 640, 480, 1 }, MAC, 'l' },
	{ { "Mac, 640x360", 640, 360, 1 }, MAC, 'l' },
	{ { "Mac, 640x240", 640, 240, 1 }, MAC, 'l' },
	{ { "Mac, 512x384", 512, 384, 1 }, MAC, '-' },
	{ { "Mac, 320x240", 320, 240, 1 }, MAC, '-' },
	{ { "iPhone 17, landscape", 874, 402, 3, 62, 0, 62, 20 }, PAD, 'b' },
	{ { "iPhone 17, portrait", 402, 874, 3, 0, 62, 0, 34 }, PAD, 't' },
	{ { "iPhone SE, landscape", 667, 375, 2, 0, 0, 0, 0 }, PAD, 'b' },
	{ { "iPhone SE, portrait", 375, 667, 2, 0, 20, 0, 0 }, PAD, 't' },
	{ { "iPhone Duo outer, landscape", 678, 466, 3, 84, 0, 0, 34 }, PAD, 'a' },
	{ { "iPhone Duo inner, landscape", 951, 669, 3, 47, 0, 32, 20 }, PAD, 'a' },
	{ { "iPhone Duo inner, portrait", 669, 951, 3, 0, 47, 0, 20 }, PAD, 't' },
	{ { "iPad mini, landscape", 1158, 756, 2, 0, 0, 0, 20 }, PAD, 'a' },
	{ { "iPad mini, portrait", 744, 1133, 2, 0, 32, 0, 20 }, PAD, 't' },
	{ { "iPad (A16), portrait", 820, 1180, 2, 0, 32, 0, 20 }, PAD, 't' },
	{ { "iPad Pro 13-inch, landscape", 1376, 1032, 2, 0, 32, 0, 20 }, PAD, 'a' },
	{ { "insets left 84, top 18, right 30, bottom 34", 900, 500, 2, 84, 18, 30, 34 }, PAD, 'b' },
};

static qboolean
Meet(menurect_t a, menurect_t b)
{
	return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static qboolean
Within(menurect_t a, menurect_t b)
{
	return a.x >= b.x && a.y >= b.y && a.x + a.w <= b.x + b.w && a.y + a.h <= b.y + b.h;
}

/* the menu size that "auto" gives (SCR_GetDefaultScale) */
static int
AutoScale(void)
{
	const int s = Q_min(viddef.width / 640, viddef.height / 240);

	return s < 1 ? 1 : s;
}

/* a frame: what is drawn, from nothing */
static void
PreviewFrame(places_t *out)
{
	nfilled = npics = dimmed = 0;
	Frame(out);
}

/* what is wrong with the page on top as it is drawn, or NULL; on: whether it has a panel */
static const char *
PreviewFault(qboolean *on, char *where)
{
	static places_t is, was;
	const menurect_t whole = { 0, 0, viddef.width, viddef.height };
	const menupreview_t *p = &menu_preview;
	menuframework_s *const m = M_GetActiveMenu();
	touch_draw_t list[TOUCH_MAX_DRAW];
	menurect_t keys[TOUCH_MAX_DRAW];
	const int size = (int)ceilf(8 * SCR_GetMenuScale());
	int n, seen = 0;
	float ppp;

	PreviewFrame(&is);
	*on = p->on;
	*where = '-';

	if (!p->on)
	{
		const int dim = dimmed;

		m->preview = 0;
		PreviewFrame(&was);
		m->preview = 1;
		return (is.n != was.n || memcmp(is.at, was.at, is.n * sizeof(is.at[0]))) ? "without the room it is another page than before" :
			(dim != !m->keepview || dimmed != dim) ? "without the room it is not dimmed as before" : NULL;
	}

	n = IN_TouchOverlay(list, TOUCH_MAX_DRAW, &ppp);
	*where = p->panel.w == viddef.width ? 't' : p->panel.x ? 'b' : p->panel.h < viddef.height ? 'a' : 'l';

	if (dimmed || nfilled < 1 || memcmp(&filled[0].r, &p->panel, sizeof(p->panel)) || filled[0].c != 0)
	{
		return "the view is dimmed, or the panel is not drawn first";
	}

	if (!Within(p->panel, whole) || !Within(p->rows, p->panel) || p->nviews < 1)
	{
		return "the panel is not in the frame";
	}

	for (int i = 0; i < p->nviews; i++)
	{
		if (!Within(p->view[i], whole) || Meet(p->view[i], p->panel) || p->view[i].w < 1 || p->view[i].h < 1)
		{
			return "the panel is over the view";
		}

		seen += Within(p->line, p->view[i]);

		/* nothing is filled there but the bar of the words */
		for (int k = 0; k < nfilled; k++)
		{
			if (Meet(filled[k].r, p->view[i]) && !Within(filled[k].r, p->line))
			{
				return "something is filled over the view";
			}
		}
	}

	if (seen != 1)
	{
		return "the words are in no view";
	}

	for (int i = 0; i < n; i++)
	{
		keys[i] = (menurect_t){ (int)floorf(list[i].r.x) - 2, (int)floorf(list[i].r.y) - 2, (int)ceilf(list[i].r.w) + 4, (int)ceilf(list[i].r.h) + 4 };

		if (Meet(keys[i], p->rows))
		{
			return "a key is over the rows";
		}

		if (keys[i].y > 0 && Meet(keys[i], p->panel))
		{
			return "a key is over the panel";
		}
	}

	for (int i = 0; i < npics; i++)
	{
		if (!Within(pics[i], p->rows))
		{
			return "the picture of the title is off the panel";
		}
	}

	for (int i = 0; drawn[i]; i++)
	{
		const menurect_t c = { drawn_x[i], drawn_y[i], size, size };

		if (drawn[i] == ' ')
		{
			continue;
		}

		/* a pixel for the cut of a scale that is not whole */
		if (!Within(c, (menurect_t){ p->rows.x, p->rows.y - 1, p->rows.w, p->rows.h + 2 }) &&
			!Within(c, (menurect_t){ p->line.x, p->line.y, p->line.w, p->line.h + 1 }))
		{
			return va("letter %d of \"%.60s\" at %d %d is off the panel", i, drawn, c.x, c.y);
		}

		for (int k = 0; k < n; k++)
		{
			if (Meet(c, keys[k]))
			{
				return "a letter is under a key";
			}
		}
	}

	return NULL;
}

/* the page on top in one frame; the fault is said once for each window */
static int
PreviewCheck(const char *name, const char *page, char *where)
{
	qboolean on;
	const char *const fault = PreviewFault(&on, where);

	CHECK(!fault);

	if (fault)
	{
		printf("  %s, scale %g, pad %g%s%s, %s: %s\n", name, menuscale.value, touch_size, touch_swapped ? ", left-handed" : "",
			touch_hidden ? ", hidden" : "", page ? page : "Video", fault);
	}

	return on;
}

static void
test_preview_places(void)
{
	static const float sizes[] = { 0.5f, 1, 1.4f, 2 };
	int panels = 0, plain = 0;

	cls.state = ca_active;
	cl.refresh_prepped = true;
	video_real = true;
	opt_views = true;
	opt_view = (vidoptres_in_t){ .outcome = VIDOPTRES_MET, .target_ms = 16.7f, .start_ms = 30, .result_ms = 16, .nchanges = OPT_NCV };

	for (size_t w = 0; w < ARRLEN(preview_glass); w++)
	{
		const qboolean pad = preview_glass[w].kind == PAD;

		VidRules_SetPlatform(pad ? VIDPLAT_IOS : VIDPLAT_MAC);
		OnGlass(&preview_glass[w].g);
		glass = pad ? glass : NULL;

		for (size_t k = 0; k < ARRLEN(preview_pages); k++)
		{
			char where;

			num_video_set = 0;
			menuscale.value = AutoScale();
			VID_MenuRestarted();
			VideoSet("r_presentation", "0");
			OpenVideoPage(preview_pages[k]);

			PreviewCheck(preview_glass[w].g.name, preview_pages[k][0], &where);
			CHECK(where == preview_glass[w].panel);

			if (where != preview_glass[w].panel)
			{
				printf("  %s: the panel is at %c, not %c\n", preview_glass[w].g.name, where, preview_glass[w].panel);
			}

			/* the same page, open, as the size of the menu, the pad and its side change under it */
			for (int s = 1; s <= AutoScale() + 2 && viddef.width >= 320 * s && viddef.height >= 240 * s; s++)
			{
				for (int v = 0; v < (pad ? 4 * (int)ARRLEN(sizes) : 1); v++)
				{
					menuscale.value = s;
					touch_size = sizes[v / 4];
					touch_swapped = v & 1;
					touch_hidden = (v & 2) != 0;
					*(PreviewCheck(preview_glass[w].g.name, preview_pages[k][0], &where) ? &panels : &plain) += 1;
				}
			}

			touch_size = 1;
			touch_swapped = touch_hidden = false;
			M_ForceMenuOff();
		}
	}

	CHECK(panels > 0 && plain > 0);
	printf("menukey_test: the preview, %d pages with a panel, %d without the room\n", panels, plain);
}

/* the page as it says it now has this line beside it, and no other of them */
static void
Says(const char *want)
{
	qboolean view;
	const char *const is = VID_MenuPreviewLine(&view);
	char letters[64];
	int n = 0;

	PreviewFrame(&now);

	/* the letters in the view, in the order they were drawn; the end of a line is a blank */
	for (int i = 0; drawn[i] && n < (int)sizeof(letters) - 2; i++)
	{
		if (drawn_x[i] >= menu_preview.line.x && drawn_x[i] < menu_preview.line.x + menu_preview.line.w && !Meet(menu_preview.panel,
			(menurect_t){ drawn_x[i], drawn_y[i], 1, 1 }))
		{
			if (n && drawn_y[i] != drawn_y[i - 1])
			{
				letters[n++] = ' ';
			}

			letters[n++] = drawn[i];
		}
	}

	letters[n] = '\0';
	CHECK(menu_preview.on && !strcmp(is, want) && !strcmp(letters, want));

	if (strcmp(is, want) || strcmp(letters, want))
	{
		printf("  the words are \"%s\", drawn \"%s\", not \"%s\"\n", is, letters, want);
	}
}

/* the value of the preset's row */
static const char *
PresetShown(void)
{
	const menulist_s *const l = M_GetActiveMenu()->items[ItemNamed("graphics preset")];

	return l->itemnames[l->curvalue];
}

/* the row, stepped until it shows that preset */
static void
StepTo(const char *preset)
{
	M_GetActiveMenu()->cursor = ItemNamed("graphics preset");

	for (int i = 0; i < 4 && strcmp(PresetShown(), preset); i++)
	{
		const char *const was = PresetShown();

		M_Keydown(K_RIGHTARROW);

		if (!strcmp(PresetShown(), was))	/* the last one: from the first on */
		{
			for (int k = 0; k < 4; k++)
			{
				M_Keydown(K_LEFTARROW);
			}
		}
	}

	CHECK(!strcmp(PresetShown(), preset));
}

/* Video, with a preset that fits, and Quality, which waits */
static menuframework_s *
PreviewWaits(vidplat_t plat, const glass_t *g)
{
	menuframework_s *m;

	VidRules_SetPlatform(plat);
	OnGlass(g);
	glass = (plat == VIDPLAT_IOS) ? g : NULL;
	menuscale.value = AutoScale();
	num_video_set = 0;
	up_running = 0;
	M_ForceMenuOff();
	VID_MenuRestarted();
	VideoSet("vid_gpu_speed", "1 v2 11 Apple M6");
	VideoSet("vid_preset_saved", "");
	OpenVideoPage((const char *const[]){ NULL });
	StepTo("Performance");
	M_ForceMenuOff();
	VID_MenuRestarted();
	Video_Open();
	m = M_GetActiveMenu();
	m->cursor = ItemNamed("graphics preset");
	Says("as set now");
	StepTo("Quality");
	return m;
}

static void
test_preview_words(void)
{
	static const struct { vidplat_t plat; int glass; const char *here, *ends, *away; } plats[] = {
		{ VIDPLAT_MAC, 1, "Enter shows Quality", "Enter ends the run for Quality", "not Quality yet; Enter on its row" },
		{ VIDPLAT_IOS, 9, "tap here for Quality", "a tap here ends the run for Quality", "tap here for Quality" },
		{ VIDPLAT_IOS, 10, "tap here for Quality", "a tap here ends the run for Quality", "tap here for Quality" },
		{ VIDPLAT_TVOS, 1, "Enter shows Quality", "Enter ends the run for Quality", "not Quality yet; Enter on its row" },
		{ VIDPLAT_VISIONOS, 1, "pinch here for Quality", "a pinch here ends the run for Quality", "pinch here for Quality" } };
	const char *const none = "start a game to see it here";

	video_real = true;

	for (size_t i = 0; i < ARRLEN(plats); i++)
	{
		const glass_t *const g = &preview_glass[plats[i].glass].g;

		/* each way to ask for it: Enter, the gamepad's A, a mouse's button, a press on the picture */
		for (int way = 0; way < 4; way++)
		{
			menuframework_s *m;
			menurect_t v;
			int before;

			cls.state = ca_active;
			cl.refresh_prepped = true;
			m = PreviewWaits(plats[i].plat, g);
			v = menu_preview.view[menu_preview.nviews - 1];
			Says(plats[i].here);
			before = num_video_set;

			/* nothing but the row and the picture shows it, and no game, no press on the picture */
			m->cursor = ItemNamed("brightness");
			Says(plats[i].away);
			M_Keydown(K_ENTER);
			cls.state = ca_connected;
			Says(none);
			M_Tap(v.x + v.w / 2, v.y + 4);
			m->cursor = ItemNamed("graphics preset");
			M_Keydown(K_ENTER);
			CHECK(num_video_set == before && M_GetActiveMenu() == m);
			cls.state = ca_active;
			up_running = 1;
			Says(plats[i].ends);
			up_running = 0;
			Says(plats[i].here);

			/* a message box takes the press first */
			M_ShowMessage("a box");
			PreviewFrame(&now);
			cls.realtime += 2000;
			PreviewFrame(&now);

			for (int press = 0; press < 2; press++)
			{
				CHECK(num_video_set == before);

				if (way < 3)
				{
					M_Keydown(way == 0 ? K_ENTER : way == 1 ? K_BTN_SOUTH : K_MOUSE1);
				}
				else
				{
					M_Tap(v.x + v.w / 2, v.y + 4);
				}
			}

			CHECK(num_video_set > before && M_GetActiveMenu() == m && m->cursor == ItemNamed("graphics preset"));
			VID_MenuRestarted();
			Says("as set now");
			CHECK(!strcmp(PresetShown(), "Quality") && M_GetActiveMenu() == m && m->cursor == ItemNamed("graphics preset"));

			/* and once more does nothing */
			before = num_video_set;
			M_Tap(v.x + v.w / 2, v.y + 4);
			M_Keydown(K_ENTER);
			CHECK(num_video_set == before);

			/* another row that waits for the renderer */
			m->cursor = ItemNamed("brightness");
			M_Keydown(K_RIGHTARROW);
			Says("as set now; the rest on leaving");
			M_ForceMenuOff();
			VID_MenuRestarted();
		}
	}

	up_running = 0;
}

/* no level, one that loads, a film, a lost connection, a new level, each while the page is open: with no view of now the
   frame is black under the page, so nothing drawn before is left to be taken for the game */
static void
test_preview_without_a_game(void)
{
	static const connstate_t states[] = { ca_uninitialized, ca_disconnected, ca_connecting, ca_connected, ca_active };

	for (int i = 0; i < 4 * (int)ARRLEN(states); i++)
	{
		const qboolean view = states[i / 4] == ca_active && (i & 1) && !(i & 2);
		const menurect_t whole = { 0, 0, 1920, 1080 };

		cls.state = ca_active;
		cl.refresh_prepped = true;
		cl.cinematictime = 0;
		PreviewWaits(VIDPLAT_MAC, &preview_glass[1].g);
		M_ForceMenuOff();
		VID_MenuRestarted();
		Video_Open();
		Says("as set now");
		CHECK(memcmp(&filled[0].r, &whole, sizeof(whole)));
		cls.state = states[i / 4];
		cl.refresh_prepped = i & 1;
		cl.cinematictime = (i & 2) ? 5 : 0;
		Says(view ? "as set now" : "start a game to see it here");
		CHECK(!memcmp(&filled[0].r, &whole, sizeof(whole)) == !view && filled[0].c == 0 && !filled[0].letters && !dimmed);
		M_ForceMenuOff();
	}

	cl.cinematictime = 0;
}

/* a page that is left alone writes nothing, so nothing that the view is drawn anew for changes (V_SettingsSum) */
static void
test_preview_left_alone(void)
{
	cls.state = ca_active;
	cl.refresh_prepped = true;

	for (size_t k = 0; k < ARRLEN(preview_pages); k++)
	{
		PreviewWaits(VIDPLAT_MAC, &preview_glass[1].g);
		M_ForceMenuOff();
		VID_MenuRestarted();
		OpenVideoPage(preview_pages[k]);
		PreviewFrame(&now);
		set_calls = written_other = restarts = 0;

		for (int i = 0, n = num_video_set; i < 300; i++)
		{
			cls.realtime += 16;
			PreviewFrame(&now);
			CHECK(num_video_set == n && !set_calls && !written_other && !restarts);
		}

		M_ForceMenuOff();
	}
}

static void
test_preview(void)
{
	const viddef_t was = viddef;
	const connstate_t state = cls.state;

	test_preview_places();
	test_preview_words();
	test_preview_without_a_game();
	test_preview_left_alone();
	opt_views = false;
	VidRules_SetPlatform(VIDPLAT_MAC);
	M_ForceMenuOff();
	cls.state = state;
	cl.refresh_prepped = false;
	video_real = false;
	num_video_set = 0;
	glass = NULL;
	memset(&touch, 0, sizeof(touch));
	menuscale.value = SCALE;
	viddef = was;
}
