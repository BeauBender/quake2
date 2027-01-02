/*
 * TASK384, slice 1 (docs/menus/STRUCTURE.md): every page of the
 * menus as each platform draws it, found by opening every door from the main
 * menu on and every page that a command opens. menukey_test.c includes this
 * file: menu.c is in it, and videomenu.c, qmenu.c and vidrules.c are linked.
 *
 * On each page: an item, and the cursor on one that can be chosen; a title;
 * no two rows in one place and no doubled gap; names, values and help lines
 * no longer than the smallest panel holds, and every letter of them drawn
 * inside it at each size; the same of what it says once an item of it is
 * pressed, a warning or a question; no list that shows a value past its
 * end; no grey row without its reason; no cvar written by opening and closing it; and three dots at the end
 * of the name of each door, and of nothing else. No page is left out but
 * one that shows the same, letter for letter, as one that was walked. No
 * retired word (TASK391) is in a letter drawn, a name, a value or a help line. And
 * the items and values that differ between the platforms are those of
 * differs[], no more and no fewer.
 */

enum { WALK_PLATS = 4, WALK_MOST = 1024, WALK_DEEP = 8 };

/* an item, or a value of it ("item=value"), and the platforms that have it: a Mac, an iPhone or iPad, an Apple TV,
   a Vision Pro */
static const struct { const char *page, *item; const char *has; } differs[] = {
	{ "m_main_plaque", "m_main_quit", "1000" },
	{ "m_banner_join_server", "address book...", "1101" },
	{ "m_banner_addressbook", "*", "1101" },
	{ "m_banner_options", "touch controls...", "0100" },
	{ "Touch controls", "*", "0100" },
	{ "Textures and models", "MetalFX spatial", "1000" },
	{ "Textures and models", "VideoToolbox ML", "1000" },
	{ "m_banner_video", "resolution", "1000" },
	{ "m_banner_video", "fullscreen", "1000" },
	{ "m_banner_video", "vertical sync", "1000" },
	{ "m_banner_video", "apply", "1000" },
	{ "m_banner_video", "yes, keep it", "1000" },	/* the question after "apply" */
	{ "m_banner_video", "no, go back", "1000" },
	/* in the list where no preset is in force: the walk's one, picked for the temporal scaler, is not on a Vision Pro */
	{ "m_banner_video", "graphics preset=Custom", "0001" },
	{ "m_banner_video", "ray tracing...=all light", "1110" },	/* it draws with the temporal scaler */
	{ "MetalFX", "scaler=temporal", "1110" },
	{ "MetalFX", "scaler=denoised", "1110" },
	{ "Ray tracing", "denoiser=MetalFX", "1110" },
	{ "m_banner_video", "HDR...", "1100" },
	{ "HDR", "*", "1100" },
	{ "Video: advanced", "color space", "0011" },	/* it has no page "HDR" there */
};

static qboolean walk_quiet;	/* a fault made on purpose is counted, and not said */
static struct { char page[40], item[64]; int on; } walk_seen[WALK_MOST];
static int walk_nseen, walk_plat, walk_pages, walk_faults;
static struct { const menuframework_s *m; char *shows; } walk_visited[128];	/* the pages, and every letter of each */
/* what asks before it does something: its help line is another one after the first press. On which platforms it was seen */
static struct { const char *item; int seen; } walk_asks[] = { { "measure speed", 0 },
	{ "reset to defaults", 0 }, { "reset ray tracing", 0 } };
static const screen_t walk_sizes[] = { { 320, 240, 1 }, { 640, 480, 2 }, { 1280, 720, 3 }, { 2250, 1146, 3 }, { 1137, 1923, 3 } };

static const char *
WalkId(const menuframework_s *m)
{
	const menucommon_s *first = m->nitems ? m->items[0] : NULL;

	/* its title says what is on, after the name */
	if (m->title && !strncmp(m->title, "Ray tracing: ", 13) && strcmp(m->title, "Ray tracing: amounts"))
	{
		return "Ray tracing";
	}
	if (m->title && (!strncmp(m->title, "HDR: ", 5) || !strncmp(m->title, "MetalFX: ", 9)))
	{
		return (m->title[0] == 'H') ? "HDR" : "MetalFX";
	}

	return m->banner ? m->banner : m->title ? m->title : (first && first->name) ? first->name : "(no name)";
}

static void
WalkFault(const menuframework_s *m, const char *item, const char *what, const char *text, int n)
{
	static const char *const plats[] = { "Mac", "iOS", "tvOS", "visionOS" };
	static char said[512][200];
	static int nsaid;
	char line[200];

	if (walk_quiet)
	{
		walk_faults++;
		return;
	}

	snprintf(line, sizeof(line), "%s, %s: %s \"%s\" (%d)", WalkId(m), item ? item : "-", what, text ? text : "", n);

	for (int i = 0; i < nsaid; i++)
	{
		if (!strcmp(said[i], line))
		{
			return;
		}
	}

	if (nsaid < (int)ARRLEN(said))
	{
		snprintf(said[nsaid++], sizeof(said[0]), "%s", line);
	}

	walk_faults++;
	printf("  %s, %s\n", plats[walk_plat], line);
}

static void
WalkSee(const char *page, const char *item)
{
	for (int i = 0; i < walk_nseen; i++)
	{
		if (!strcmp(walk_seen[i].page, page) && !strcmp(walk_seen[i].item, item))
		{
			walk_seen[i].on |= 1 << walk_plat;
			return;
		}
	}

	CHECK(walk_nseen < WALK_MOST);

	if (walk_nseen < WALK_MOST)
	{
		snprintf(walk_seen[walk_nseen].page, sizeof(walk_seen[0].page), "%s", page);
		snprintf(walk_seen[walk_nseen].item, sizeof(walk_seen[0].item), "%s", item);
		walk_seen[walk_nseen++].on = 1 << walk_plat;
	}
}

/* names that are the player's files, however long */
static qboolean
WalkPlayers(const menuframework_s *m, const void *item)
{
	return item == &s_startmap_list || item == &s_mods_list || m == &s_player_config_menu;
}

static qboolean
WalkList(const menucommon_s *c)
{
	return c->type == MTYPE_SPINCONTROL || c->type == MTYPE_LIST;
}

/* TASK391: "preset" is a graphics preset, which the video page has; the other words are gone */
static void
WalkWords(const menuframework_s *m, const char *item, const char *text)
{
	/* and as a name is drawn, from its last letter to its first */
	static const char *const words[][2] = { { "presentation", "noitatneserp" }, { "enhanced", "decnahne" }, { "stock", "kcots" },
		{ "preset", "teserp" } };
	char low[4096];
	size_t n = 0;

	for (; text && text[n] && n < sizeof(low) - 1; n++)
	{
		low[n] = (text[n] & 127) ? (char)tolower(text[n] & 127) : ' ';	/* a slider's end is 128 */
	}

	low[n] = '\0';

	for (size_t w = 0; w < ARRLEN(words); w++)
	{
		if ((strstr(low, words[w][0]) || strstr(low, words[w][1])) &&
			!(w == 3 && !strcmp(WalkId(m), "m_banner_video")))
		{
			WalkFault(m, item, "a retired word:", words[w][0], 0);
		}
	}
}

/* what the page says as it is now */
static void
WalkInside(const menuframework_s *m, const menucommon_s *item, const screen_t *size, int v)
{
	const float s = SCR_GetMenuScale();

	drawn[0] = '\0';
	M_Draw();
	WalkWords(m, item->name, drawn);

	for (size_t k = 0; k < strlen(drawn); k++)
	{
		if (drawn_x[k] < 0 || drawn_x[k] + 8 * s > viddef.width || drawn_y[k] < 0 || drawn_y[k] + 8 * s > viddef.height)
		{
			char text[24];

			/* the letters about it, for the message */
			snprintf(text, sizeof(text), "%s", drawn + (k > 11 ? k - 11 : 0));
			WalkFault(m, item->name, va("outside %dx%d at %d %d:", size->w, size->h, drawn_x[k], drawn_y[k]), text, v);
			break;
		}
	}
}

/* what the page says at this size, with the cursor on each item and with each value of a list */
static void
WalkLetters(menuframework_s *m, const screen_t *size)
{
	const int cursor = m->cursor;

	for (int i = 0; i < m->nitems; i++)
	{
		menulist_s *const l = WalkList(m->items[i]) ? m->items[i] : NULL;
		const int was = l ? l->curvalue : 0;

		m->cursor = i;

		for (int v = 0; v == 0 || (l && l->itemnames && l->itemnames[v] && !WalkPlayers(m, l)); v++)
		{
			if (l)
			{
				l->curvalue = v;
			}

			WalkInside(m, m->items[i], size, v);
		}

		if (l)
		{
			l->curvalue = was;
		}
	}

	m->cursor = cursor;
}

/* an action of the pages of keys and buttons: dark by design, in a list of what a key does, and it takes its key all the
   same; what it waits for, or why it takes none, is the line of its page. Any other row there needs its own reason */
static qboolean
WalkKeys(const menuframework_s *m, const menucommon_s *c)
{
	return (m == &s_keys_menu || m == &s_multiplayer_keys_menu || m == &s_controller_buttons_menu) &&
		c->type == MTYPE_ACTION && m->statusbar && m->statusbar[0];
}

static void
WalkCheck(menuframework_s *m, qboolean full)
{
	const menucommon_s *const at = Menu_ItemAtCursor(m);

	if (!at || at->type == MTYPE_SEPARATOR || (at->flags & QMF_INACTIVE))
	{
		WalkFault(m, at ? at->name : NULL, "the cursor is on no item to choose", "", m->cursor);
	}

	/* where the title and the rows are is WalkFrame's */
	if (m != &s_main && !m->banner && !m->title)
	{
		WalkFault(m, NULL, "no title", "", 0);
	}

	if (m->statusbar && strlen(m->statusbar) > 40)
	{
		WalkFault(m, NULL, "help line", m->statusbar, (int)strlen(m->statusbar));
	}

	for (int i = 0; i < m->nitems; i++)
	{
		menucommon_s *const c = m->items[i];
		char name[64];

		if (c->name)
		{
			snprintf(name, sizeof(name), "%s", c->name);
		}
		else
		{
			snprintf(name, sizeof(name), "#%d", i);
		}

		if (full)
		{
			WalkSee(WalkId(m), name);
		}

		WalkWords(m, c->name, c->name);
		WalkWords(m, c->name, c->statusbar);

		if (c->name && !(c->flags & QMF_LEFT_JUSTIFY) && c->type != MTYPE_BITMAP && c->type != MTYPE_SEPARATOR && strlen(c->name) > 18)
		{
			WalkFault(m, c->name, "name", "", (int)strlen(c->name));
		}

		if ((c->flags & QMF_GRAYED) && (!c->statusbar || !c->statusbar[0]) && !WalkKeys(m, c))
		{
			WalkFault(m, c->name, "grey without a reason", "", c->y);
		}

		if (c->statusbar && strlen(c->statusbar) > 40)
		{
			WalkFault(m, c->name, "help line", c->statusbar, (int)strlen(c->statusbar));
		}

		for (int v = 0; WalkList(c) && !WalkPlayers(m, c) && ((menulist_s *)c)->itemnames && ((menulist_s *)c)->itemnames[v]; v++)
		{
			const char *const value = ((menulist_s *)c)->itemnames[v];

			WalkWords(m, c->name, value);

			if (strlen(value) > 19)
			{
				WalkFault(m, c->name, "value", value, (int)strlen(value));
			}

			if (full)
			{
				WalkSee(WalkId(m), va("%s=%s", name, value));
			}
		}

		for (int v = 0; WalkList(c) && ((menulist_s *)c)->itemnames && v <= ((menulist_s *)c)->curvalue; v++)
		{
			if (!((menulist_s *)c)->itemnames[v])
			{
				WalkFault(m, c->name, "shows a value past its list:", "", ((menulist_s *)c)->curvalue);
				break;
			}
		}

		/* the nearest row under this one */
		if (c->type != MTYPE_BITMAP && c->name && m != &s_player_config_menu)
		{
			int down = INT_MAX;

			for (int k = 0; k < m->nitems; k++)
			{
				const menucommon_s *const o = m->items[k];

				/* the box of a field is two letters high, over its own row and the next one's upper half */
				if (c->type == MTYPE_FIELD && o->type == MTYPE_FIELD && o->y > c->y && o->y < c->y + 16)
				{
					WalkFault(m, c->name, "its box is under that of", o->name, o->y - c->y);
				}

				if (k != i && o != (const menucommon_s *)&s_blankline && (o->y > c->y || (o->y == c->y && k > i)) && o->y - c->y < down)
				{
					down = o->y - c->y;
				}
			}

			if (down < 9 || (down > 22 && down < INT_MAX))
			{
				WalkFault(m, c->name, "units to the row under it", "", down);
			}
		}
	}
}

/*
 * FIX578: the frame of each page, at each window of the card and each choice of "interface size" there: what is drawn is
 * taken from the letters and pictures themselves, so a page that places itself is held to it too. No two things lie over one
 * another, nothing is outside the safe rectangle or behind a Mac's notch, and ROOM units are free under the title and
 * above the help line, where the rows leave them. A title is not there, or is a line of text in the place of its picture,
 * only where that much does not fit.
 */
enum { ROOM = 10 };
enum { A_TEXT, A_SLIDER, A_FIELD, A_BOX, A_PICTURE };
typedef struct { menurect_t r; int kind; char text[48]; } thing_t;
static thing_t things[512];
static int nthings, frames_seen, frames_bare;
/* every page that menu.c declares, by its name there, and how many videomenu.c does: check-video-menu.sh writes them */
static const struct { const menuframework_s *m; const char *name; } declared[] = {
#include "menuwalk_pages.inc"
};
#include "menuwalk_count.inc"
static const menuframework_s *framed[64];	/* the pages that the frames were drawn of */
static int nframed, framed_on[64];	/* and the platforms, in walk_plat's bits */

/* the platforms that have it, in walk_plat's bits; notch: a Mac's, in the middle of the top, in points */
static const struct { glass_t g; int on; float notch_w, notch_h; } walk_frames[] = {
	{ { "Mac 640x480", 640, 480, 1 }, 1 },
	{ { "Mac 1280x720", 1280, 720, 1 }, 1 | 8 },
	{ { "Mac 1512x982, notch", 1512, 982, 1 }, 1, 190, 33 },
	{ { "Mac 1512x982 at 2x, notch", 1512, 982, 2 }, 1, 190, 33 },
	{ { "Mac 2560x1440", 2560, 1440, 1 }, 1 },
	{ { "Mac 5120x2880", 5120, 2880, 1 }, 1 },
	{ { "Mac 3440x1440", 3440, 1440, 1 }, 1 },
	{ { "TV 1920x1080", 1920, 1080, 1 }, 4 },
	{ { "TV 3840x2160", 3840, 2160, 1 }, 4 },
	{ { "iPad 13-inch, landscape", 1376, 1032, 2, 0, 32, 0, 20 }, 2 },
	{ { "iPad 13-inch, portrait", 1032, 1376, 2, 0, 32, 0, 20 }, 2 },
	{ { "iPad 13-inch, half", 683, 1032, 2, 0, 32, 0, 20 }, 2 },
	{ { "iPad 13-inch, a third", 375, 1032, 2, 0, 32, 0, 20 }, 2 },
	{ { "iPad mini, landscape", 1133, 744, 2, 0, 24, 0, 20 }, 2 },
	{ { "iPhone 17, landscape", 874, 402, 3, 62, 0, 62, 20 }, 2 },
	{ { "iPhone 17, portrait", 402, 874, 3, 0, 62, 0, 34 }, 2 },
	{ { "iPhone Duo closed, landscape", 678, 466, 3, 84, 0, 0, 34 }, 2 },
	{ { "iPhone Duo closed, the other way", 678, 466, 3, 0, 0, 84, 34 }, 2 },
	{ { "iPhone Duo closed, portrait", 466, 678, 3, 0, 59, 0, 34 }, 2 },
	{ { "iPhone Duo open, landscape", 951, 669, 3, 47, 0, 32, 20 }, 2 },
	{ { "iPhone Duo open, portrait", 669, 951, 3, 0, 47, 0, 20 }, 2 },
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

/* what the last frame drew, as things: a run of letters, a slider, the box of a field or of a message, a picture */
static void
Things(float s)
{
	const int chr = (int)(8 * s);
	int last = -1, back = 0;

	nthings = 0;

	for (int i = 0; drawn[i]; i++)
	{
		const unsigned char c = drawn[i];
		const int kind = (c < 10) ? A_BOX : (c > 17 && c < 27) ? A_FIELD : (c > 127 && c < 132) ? A_SLIDER : A_TEXT;
		const int dx = i ? drawn_x[i] - drawn_x[i - 1] : 0;
		thing_t *t = nthings ? &things[nthings - 1] : NULL;

		if (c == 11)
		{
			continue;	/* the cursor in a field's text */
		}

		if (!(t && last == kind && c != 1 && c != 18 && c != 128 && (kind != A_TEXT ||
			(drawn_y[i] == drawn_y[i - 1] && abs(abs(dx) - chr) < 2 && (!back || (back > 0) == (dx > 0))))))
		{
			CHECK(nthings < (int)ARRLEN(things));
			t = &things[nthings++];
			*t = (thing_t){ { drawn_x[i], drawn_y[i], chr, chr }, kind, "" };
			back = 0;
		}
		else
		{
			const int right = Q_max(t->r.x + t->r.w, drawn_x[i] + chr), low = Q_max(t->r.y + t->r.h, drawn_y[i] + chr);

			back = dx;
			t->r.x = Q_min(t->r.x, drawn_x[i]);
			t->r.y = Q_min(t->r.y, drawn_y[i]);
			t->r.w = right - t->r.x;
			t->r.h = low - t->r.y;
		}

		last = kind;

		if (kind == A_TEXT)
		{
			const size_t n = strlen(t->text);

			if (n + 1 < sizeof(t->text) && back >= 0)
			{
				t->text[n] = (char)(c & 127);
			}
			else if (n + 1 < sizeof(t->text))
			{
				memmove(t->text + 1, t->text, n + 1);
				t->text[0] = (char)(c & 127);
			}
		}
		else
		{
			snprintf(t->text, sizeof(t->text), "%s", (kind == A_BOX) ? "(box)" : (kind == A_FIELD) ? "(field)" : "(slider)");
		}
	}

	/* a run that is blank covers nothing */
	for (int i = 0; i < nthings; i++)
	{
		if (things[i].kind == A_TEXT && !things[i].text[strspn(things[i].text, " ")])
		{
			things[i--] = things[--nthings];
		}
	}

	for (int i = 0; i < npics; i++)
	{
		things[nthings] = (thing_t){ pics[i], A_PICTURE, "" };
		snprintf(things[nthings++].text, sizeof(things[0].text), "%s", pic_names[i]);
	}

	if (view3d.w)
	{
		things[nthings++] = (thing_t){ view3d, A_PICTURE, "(model)" };
	}
}

static void
WalkFrame(const menuframework_s *m, const char *name, menurect_t notch)
{
	static places_t places;
	const float s = SCR_GetMenuScale();
	const menucommon_s *at = Menu_ItemAtCursor((menuframework_s *)m);
	const char *const help = (at && at->statusbar) ? at->statusbar : m->statusbar;
	const char *const where = va("%s, scale %g:", name, s);
	char size[64];
	int title = -1, line = -1, top = INT_MAX, low = 0, high = 0;
	menurect_t in;

	snprintf(size, sizeof(size), "%s", where);
	nfilled = npics = view3d.w = 0;
	Frame(&places);
	Things(s);
	Menu_Frame(m, &in);
	frames_seen++;

	for (int i = 0; i < nthings; i++)
	{
		const menurect_t r = things[i].r;
		/* a text that scrolls slides over the edge of a window by design; an iPhone and iPad have a camera and a home bar there */
		const qboolean slides = m == &s_credits && walk_plat != VIDPLAT_IOS;

		if (r.x < -1 || r.x + r.w > viddef.width + 1 || (!slides && (r.y < -1 || r.y + r.h > viddef.height + 1)))
		{
			WalkFault(m, things[i].text, size, "off the screen", 0);
		}

		if (notch.w && Meet(r, notch))
		{
			WalkFault(m, things[i].text, size, "behind the notch", 0);
		}

		if ((m->banner && !strcmp(things[i].text, m->banner)) || (m->title && title < 0 && !strcmp(things[i].text, m->title)))
		{
			title = i;
		}

		if (help && help[0] && things[i].kind == A_TEXT && !strcmp(things[i].text, help))
		{
			line = i;
		}

		for (int k = i + 1; k < nthings; k++)
		{
			const thing_t *a = &things[i], *b = &things[k];
			const menurect_t less = { a->r.x + 1, a->r.y + 1, a->r.w - 2, a->r.h - 2 };
			/* the text of a field or of a message in its box */
			const qboolean inside = ((a->kind == A_FIELD || a->kind == A_BOX) && Within(b->r, a->r)) ||
				((b->kind == A_FIELD || b->kind == A_BOX) && Within(a->r, b->r));

			if (Meet(less, b->r) && !inside)
			{
				WalkFault(m, a->text, size, va("over %s", b->text), 0);
			}
		}
	}

	if (m == &s_player_config_menu)
	{
		qboolean boxed = false;

		for (int i = 0; i < nthings; i++)
		{
			boxed |= things[i].kind == A_BOX && view3d.w && Within(view3d, things[i].r);
		}

		if (!boxed)
		{
			WalkFault(m, "(model)", size, "not in its box", 0);
		}

		/* the layout puts it 25 units under the first row's place */
		if (abs((int)s_player_icon_bitmap.generic.y - (int)m->y - 25) > 1)
		{
			WalkFault(m, "(icon)", size, "units under the rows' place, not 25", (int)s_player_icon_bitmap.generic.y - (int)m->y);
		}
	}

	if (!m->banner && !m->title)
	{
		return;
	}

	/* the rows and the page's own text, from the first letter to the last; not the words beside a Video page */
	for (int i = 0; i < nthings; i++)
	{
		const int edge = (things[i].kind == A_FIELD) ? (int)(4 * s) : 0;

		if (i != title && i != line && Meet(things[i].r, in) && !(menu_preview.on && m->preview && Within(things[i].r, menu_preview.line)))
		{
			top = Q_min(top, things[i].r.y + edge);
			low = Q_max(low, things[i].r.y + things[i].r.h - edge);
		}
	}

	if (title >= 0)
	{
		if (top - (things[title].r.y + things[title].r.h) < (int)(ROOM * s) - 2)
		{
			WalkFault(m, things[title].text, size, "units to the first row", (int)((top - things[title].r.y - things[title].r.h) / s));
		}
	}

	/* rows that leave less than that, with the title gone, may stand nearer to the line; never on it */
	if (in.y + in.h - 8 * s - low < ((low - top + (ROOM + 8) * s <= in.h) ? (int)(ROOM * s) - 2 : 0))
	{
		WalkFault(m, "(last row)", size, "units to the help line", (int)((in.y + in.h - low) / s) - 8);
	}

	/* rule 1 of STRUCTURE.md: from the top of the title to the foot of the last row. The list of a key layout fills the window */
	if (m != &s_keypreset_confirm_menu)
	{
		const int tall = (int)((low - ((title >= 0) ? things[title].r.y : top)) / s);
		const int most = (m == &s_keys_menu) ? 235 : !strcmp(WalkId(m), "m_banner_video") ? 230 : 220;

		if (tall > most)
		{
			WalkFault(m, NULL, size, "units high, more than STRUCTURE.md allows", tall);
		}
	}

	if (m->banner)
	{
		int w;

		Draw_GetPicSize(&w, &high, m->banner);
	}

	/* what gives way, and only where it has to */
	if (title < 0 || (m->banner && things[title].kind != A_PICTURE))
	{
		frames_bare++;

		if ((low - top) / s + (m->banner ? high : 8) + 2 * ROOM + 8 <= in.h / s - 2)
		{
			WalkFault(m, m->banner, size, "no title, and there is room for it", (int)(in.h / s));
		}

		if (title < 0 && m->title && (low - top) / s + 8 + 2 * ROOM + 8 <= in.h / s - 2)
		{
			WalkFault(m, m->title, size, "no line for a title, and there is room for it", (int)(in.h / s));
		}
	}
}

static void
WalkFrames(menuframework_s *m)
{
	const int cursor = m->cursor;
	const glass_t *const was = glass;
	const int realtime = cls.realtime;
	int known = 0;

	while (known < nframed && framed[known] != m)
	{
		known++;
	}

	CHECK(known < (int)ARRLEN(framed));
	framed[known] = m;
	nframed += known == nframed;

	/* without rows nothing of it depends on what the device can do */
	if (!m->nitems && (framed_on[known] & (1 << walk_plat)))
	{
		return;
	}

	framed_on[known] |= 1 << walk_plat;

	for (size_t f = 0; f < ARRLEN(walk_frames); f++)
	{
		const glass_t *const g = &walk_frames[f].g;
		const float d = g->density, nw = walk_frames[f].notch_w * d;
		float last = 0;

		if (!(walk_frames[f].on & (1 << walk_plat)))
		{
			continue;
		}

		OnGlass(g);
		glass = (walk_plat == VIDPLAT_IOS) ? g : NULL;
		top_inset = (int)(walk_frames[f].notch_h * d);

		/* "auto", then 1x to 6x, which the window bounds */
		for (int size = 0; size <= 6; size++)
		{
			menuscale.value = size ? size : -1;

			if (size && SCR_GetMenuScale() == last)
			{
				continue;
			}

			last = size ? SCR_GetMenuScale() : 0;

			/* the cursor at both ends; of the credits each tenth of a line, with the first line at the foot and at the top */
			for (int end = 0; end < ((m == &s_credits) ? 20 : m->nitems ? 2 : 1); end++)
			{
				if (m->nitems)
				{
					m->cursor = end ? m->nitems - 1 : 0;
					Menu_AdjustCursor(m, end ? -1 : 1);
				}

				cls.realtime = credits_start_time + 40 * (end % 10 + ((end < 10) ? 20 : (int)(viddef.height / SCR_GetMenuScale())));
				WalkFrame(m, g->name, (menurect_t){ (int)((viddef.width - nw) / 2), 0, (int)nw, (int)(walk_frames[f].notch_h * d) });
			}
		}
	}

	m->cursor = cursor;
	cls.realtime = realtime;
	top_inset = 0;
	OnGlass(&glasses[0]);
	glass = was;
}

/* opens the page at the end of a way of doors; NULL if one of them is not there */
static menuframework_s *
WalkOpen(void (*open)(void), const char *const *way, int deep)
{
	M_ForceMenuOff();
	Key_FreeBindings();
	menukeyitem_bind = menukeyitem_delete = false;
	up_running = up_ended = 0;
	num_video_set = 0;
	VID_MenuRestarted();
	open();

	for (int d = 0; d < deep; d++)
	{
		menuframework_s *const m = M_GetActiveMenu();
		int i = 0;

		Menu_ClosePopup(&m_popup);

		while (m && i < m->nitems && (!((menucommon_s *)m->items[i])->name || strcmp(((menucommon_s *)m->items[i])->name, way[d])))
		{
			i++;
		}

		if (!m || i == m->nitems)
		{
			return NULL;
		}

		m->cursor = i;
		M_Keydown(K_ENTER);
	}

	Menu_ClosePopup(&m_popup);
	return M_GetActiveMenu();
}

/* a page that asks, or shows how it goes: what leads there does something, and is no door */
static qboolean
WalkAnswers(const menuframework_s *m)
{
	return m == &s_keypreset_confirm_menu || m == &s_upscale_confirm_menu || m == &s_upscale_progress_menu;
}

/* three dots end the name of a door, and of nothing else */
static void
WalkDots(const menuframework_s *m, const menucommon_s *c, const menuframework_s *opened)
{
	const size_t n = strlen(c->name);
	const qboolean dots = n > 3 && !strcmp(c->name + n - 3, "...");

	/* a picture */
	if (c->type == MTYPE_BITMAP)
	{
		return;
	}

	if (dots != (opened && !WalkAnswers(opened)))
	{
		WalkFault(m, c->name, dots ? "three dots and no page" : "a page and no three dots", opened ? WalkId(opened) : "", 0);
	}
}

/* the page after a press that opened none: what it says then has to fit too. was: the help line from before */
static void
WalkPressed(menuframework_s *m, int i, const char *name, const char *was)
{
	const menucommon_s *const c = m->items[i];

	Menu_ClosePopup(&m_popup);
	M_Draw();
	WalkCheck(m, false);
	WalkInside(m, c, &walk_sizes[0], 0);

	for (size_t k = 0; k < ARRLEN(walk_asks); k++)
	{
		if (!strcmp(name, walk_asks[k].item) && c->statusbar && strcmp(c->statusbar, was))
		{
			walk_asks[k].seen |= 1 << walk_plat;
		}
	}
}

/* a question that no Enter asks: key on the item with this name, or on the second one */
static void
WalkAsk(void (*open)(void), const char *name, int key, const int *asks)
{
	menuframework_s *const m = WalkOpen(open, NULL, 0);

	m->cursor = name ? ItemNamed(name) : 1;
	M_Draw();
	M_Keydown(key);
	CHECK(*asks && M_GetActiveMenu() == m);
	WalkPressed(m, m->cursor, "", "");
	M_ForceMenuOff();
}

static void
WalkForget(void)
{
	while (walk_pages)
	{
		free(walk_visited[--walk_pages].shows);
	}
}

static void
WalkPage(void (*open)(void), const char **way, int deep, qboolean full)
{
	menuframework_s *m = WalkOpen(open, way, deep);

	CHECK(m);

	if (!m)
	{
		return;
	}

	if (!m->nitems && m != &s_credits && m != &s_quit_menu)
	{
		WalkFault(m, deep ? way[deep - 1] : NULL, "a door to an empty page", "", 0);
		return;
	}

	/* the credits, a text that scrolls, and the question whether to quit, a picture: no rows, and nothing behind them */
	if (!m->nitems)
	{
		WalkFrames(m);
		Screen(&walk_sizes[0]);
		return;
	}

	/* all that it shows with the cursor on its first item: a page that shows anything else is another one, also where
	   the same menu, title and items show it, as the list of each key layout does */
	m->cursor = 0;
	drawn[0] = '\0';
	M_Draw();

	for (int i = 0; i < walk_pages; i++)
	{
		if (walk_visited[i].m == m && !strcmp(walk_visited[i].shows, drawn))
		{
			return;
		}
	}

	CHECK(walk_pages < (int)ARRLEN(walk_visited) && deep < WALK_DEEP);

	if (walk_pages == (int)ARRLEN(walk_visited) || deep == WALK_DEEP)
	{
		return;
	}

	walk_visited[walk_pages].m = m;
	walk_visited[walk_pages++].shows = strdup(drawn);

	/* a page keeps its cursor from one opening to the next, and this platform has not opened it yet */
	m->cursor = 0;

	/* opened, drawn and closed: nothing is written. What the doors on the way did is not this page's */
	m = WalkOpen(open, way, deep);
	set_calls = num_video_set = written_other = 0;
	written[0] = '\0';
	m = WalkOpen(open, way, deep);
	M_Draw();
	M_Keydown(K_ESCAPE);

	/* the question whether to keep a mode is left with no, and that puts the old one back */
	if ((set_calls || num_video_set || written_other) && open != OpenQuestion)
	{
		WalkFault(m, NULL, "opening and closing it writes", set_calls ? set_name : num_video_set ? video_set[0].name : written, set_calls);
	}

	for (size_t s = 0; s < ARRLEN(walk_sizes); s++)
	{
		Screen(&walk_sizes[s]);
		m = WalkOpen(open, way, deep);
		M_Draw();	/* places it, and greys what it greys as it is drawn */
		WalkCheck(m, full);
		WalkLetters(m, &walk_sizes[s]);
	}

	WalkFrames(m);
	Screen(&walk_sizes[0]);

	for (int i = 0; m && i < m->nitems; i++)
	{
		const menucommon_s *c;
		char name[64], help[128];
		int depth;

		m = WalkOpen(open, way, deep);
		c = m->items[i];

		if (!c->name || (c->open ? (c->flags & QMF_SHUT) : (c->flags & QMF_GRAYED)))
		{
			continue;
		}

		/* and "apply" of a key layout, which writes every binding of it */
		if ((!c->open && ((c->type != MTYPE_ACTION && c->type != MTYPE_BITMAP) || (c->flags & QMF_INACTIVE) || !c->callback)) ||
			c == &s_keypreset_apply_action.generic)
		{
			WalkDots(m, c, NULL);
			continue;
		}

		way[deep] = c->name;
		depth = m_menudepth;
		m->cursor = i;
		M_Draw();
		snprintf(name, sizeof(name), "%s", c->name);
		snprintf(help, sizeof(help), "%s", c->statusbar ? c->statusbar : "");
		M_Keydown(K_ENTER);

		{
			const qboolean opened = M_GetActiveMenu() && M_GetActiveMenu() != m && m_menudepth > depth;

			WalkDots(m, c, opened ? M_GetActiveMenu() : NULL);

			if (!opened)
			{
				if (M_GetActiveMenu() == m)
				{
					WalkPressed(m, i, name, help);
				}

				continue;
			}

			WalkPage(open, way, deep + 1, full);
			m = WalkOpen(open, way, deep);
		}
	}
}

static void WalkVideo(void) { Video_Open(); }

/* the check of the reasons itself: a grey row that lost its reason is one fault more */
static void
WalkReasonMutant(void)
{
	const int was = walk_faults;
	menuframework_s *const m = WalkOpen(M_Menu_Options_f, NULL, 0);
	menucommon_s *const c = &s_options_oggvolume_slider.generic;
	const char *const reason = c->statusbar;

	M_Draw();
	walk_quiet = true;
	WalkCheck(m, false);
	CHECK(walk_faults == was && (c->flags & QMF_GRAYED) && reason);
	c->statusbar = NULL;
	WalkCheck(m, false);
	CHECK(walk_faults == was + 1);
	c->statusbar = reason;
	walk_faults = was;
	walk_quiet = false;
}

/* TASK391: what only a state shows: each side of A and B, and each end of a run. Then the check of the words itself: one in
   each kind of text, one that is built at run time too, is a fault */
static void
WalkStates(void)
{
	static const char *const sides[] = { "", "B: stock|r_rt_ao=0;", "B: preset night1|r_rt_ao=0;" };
	static const char *const advanced[] = { "advanced..." };
	static const char *mutant[] = { "off", "Enhanced", NULL };
	const int was = walk_faults;
	menuframework_s *m;
	menulist_s *l;
	menufield_s *f;

	for (size_t i = 0; i < ARRLEN(sides); i++)
	{
		m = WalkOpen(WalkVideo, advanced, 1);
		VideoSet("r_rt_ab", sides[i]);
		M_Draw();
		WalkCheck(m, false);
		WalkLetters(m, &walk_sizes[0]);
		CHECK(!strcmp(((menucommon_s *)m->items[ItemNamed("B is the default") - 1])->name,
			(i == 2) ? "showing night1" : i ? "showing B" : "showing A"));
	}

	VideoSet("r_rt_ab", "");

	Screen(&walk_sizes[0]);
	CHECK(walk_faults == was);
	walk_quiet = true;

	for (int kind = 0; kind < 7; kind++)
	{
		m = WalkOpen(WalkVideo, advanced, 1);
		M_Draw();
		l = m->items[0];
		f = m->items[ItemNamed("set name")];
		m->cursor = 0;
		walk_faults = was;

		switch (kind)
		{
			case 0: l->generic.name = "Presentation"; break;
			case 1: l->itemnames = mutant; break;
			case 2: l->generic.statusbar = "the stock look"; break;
			case 3: m->title = "Presets"; break;
			case 4: snprintf(f->buffer, sizeof(f->buffer), "stock"); break;	/* what a page draws out of its own state */
			case 6: f->generic.name = "Presentation"; break;	/* its letters, drawn from the last to the first */
			default: break;	/* and with none of them there is no fault */
		}

		if (kind < 3 || kind == 5)
		{
			WalkCheck(m, false);
		}

		if (kind >= 3)
		{
			WalkInside(m, &l->generic, &walk_sizes[0], 0);
		}

		CHECK((walk_faults > was) == (kind != 5));
		f->buffer[0] = '\0';
		f->generic.name = "set name";
		M_ForceMenuOff();
	}

	walk_faults = was;
	walk_quiet = false;
}

/* a page opened before a renderer gives its title's picture a size is placed again once it has one */
static void
WalkLatePicture(void)
{
	menuframework_s *m;

	OnGlass(&walk_frames[1].g);
	menuscale.value = -1;
	no_pics = true;
	m = WalkOpen(WalkVideo, NULL, 0);
	M_Draw();
	CHECK(!m->title_pic);
	no_pics = false;
	M_Draw();
	CHECK(m->title_pic);
	WalkFrame(m, "the picture came late", (menurect_t){ 0 });
	OnGlass(&glasses[0]);
	glass = NULL;
	Screen(&walk_sizes[0]);
}

/* no page is left out: a new one that the walk does not reach fails here, until it is named with its reason */
static void
WalkLeftOut(void)
{
	static const struct { const menuframework_s *m; const char *why; } out[] = {
		{ NULL, "no page is left out today" },
	};
	int others = nframed;

	for (size_t i = 0; i < ARRLEN(declared); i++)
	{
		qboolean seen = false;

		for (int k = 0; k < nframed; k++)
		{
			seen |= framed[k] == declared[i].m;
			others -= framed[k] == declared[i].m;
		}

		for (size_t k = 0; k < ARRLEN(out); k++)
		{
			seen |= out[k].m == declared[i].m;
		}

		if (!seen)
		{
			printf("  %s: its frames were not drawn\n", declared[i].name);
			walk_faults++;
		}
	}

	if (others != VIDEO_PAGES)
	{
		printf("  videomenu.c: the frames of %d pages were drawn, and it declares %d\n", others, VIDEO_PAGES);
		walk_faults++;
	}
}

static void
test_walk_of_every_platform(void)
{
	static const char *way[WALK_DEEP + 1];
	static char *names[] = { "one", "two", NULL };
	const strlist_t list = { names, 2, 2 };	/* the lists a page reads from files once */
	const viddef_t was = viddef;
	const savestate_t slots = fake_state;
	int pages = 0;

	CHECK(VidRules_Platform() == VIDPLAT_MAC && VIDPLAT_COUNT == WALK_PLATS);
	CHECK(Touch_Supported() == VidRules_Has(PLATITEM_TOUCH));
	maplist = modnames = moddispnames = s_modelname = s_skinnames[0] = s_skinnames[1] = list;
	video_real = true;
	walk_faults = 0;
	Screen(&walk_sizes[0]);

	for (walk_plat = 0; walk_plat < VIDPLAT_COUNT; walk_plat++)
	{
		VidRules_SetPlatform((vidplat_t)walk_plat);

		/* a device that can do it all, then one that can do nothing of it: greyed, with the reasons. Where the lists are
		   shorter, then the first one again, with a configuration whose values these lists do not have */
		for (int state = 0; state < (VidRules_Has(PLATITEM_TEMPORAL) ? 2 : 3); state++)
		{
			const qboolean full = state != 1;

			walk_bare = !full;
			mod_foreign = !full;
			devices = ALL_DEVICES;	/* with a motor and a gyro */
			walk_saved = state == 2;
			WalkForget();
			WalkPage(M_Menu_Main_f, way, 0, full);
			WalkPage(WalkVideo, way, 0, full);

			for (int i = 0; i < ncommands; i++)
			{
				if (strcmp(commands[i].name, "menu_video") &&
					!(commands[i].open == M_Menu_AddressBook_f && !VidRules_Has(PLATITEM_ADDRESSBOOK)) &&
					!(commands[i].open == OpenQuestion && !VidRules_Has(PLATITEM_SCREEN)))
				{
					WalkPage(commands[i].open, way, 0, full);
				}
			}

			CHECK(walk_pages > 25);
			pages += walk_pages;
		}

		/* the questions that another key than Enter asks: a step from "custom", and a saved game that is to be deleted */
		WalkReasonMutant();
		WalkLatePicture();
		walk_bare = 0;
		walk_saved = false;
		WalkStates();
		joy_custom = true;
		WalkAsk(M_Menu_Options_f, "gamepad...", K_RIGHTARROW, &s_options_joy_armed);
		joy_custom = false;

		/* the pages of a gamepad that lacks something, and of the touch sticks (TASK386) */
		for (int i = 0; i < 4; i++)
		{
			static const int pads[] = { INDEV_GAMEPAD, INDEV_GAMEPAD | INDEV_GYRO_ALONE, INDEV_TOUCHSTICKS, ALL_DEVICES };

			devices = pads[i];
			uncalibrated = (i == 3);
			WalkForget();
			WalkPage(M_Menu_Joy_f, way, 0, true);
			CHECK(walk_pages == ((i < 3) ? 3 : 4));	/* "gyro..." is shut without one */
			WalkPage(M_Menu_Gyro_f, way, 0, true);
			pages += walk_pages;
		}

		devices = ALL_DEVICES;
		uncalibrated = false;
		fake_state = SAVE_GOOD;
		WalkAsk(M_Menu_LoadGame_f, NULL, K_DEL, &menukeyitem_delete);
		WalkAsk(M_Menu_SaveGame_f, NULL, K_DEL, &menukeyitem_delete);
		fake_state = slots;

		/* where no help line is, the bottom is black but on iOS (FIX421) */
		WalkOpen(M_Menu_Multiplayer_f, way, 0);
		bottom_black = 0;
		M_Draw();
		CHECK(bottom_black == (walk_plat != VIDPLAT_IOS));
	}

	/* the platforms side by side: what differs is what differs[] says */
	for (int i = 0; i < walk_nseen; i++)
	{
		int want = 15;

		for (size_t k = 0; k < ARRLEN(differs); k++)
		{
			const size_t n = strlen(differs[k].item);

			if (!strcmp(differs[k].page, walk_seen[i].page) && (!strcmp(differs[k].item, "*") ||
				(!strncmp(differs[k].item, walk_seen[i].item, n) && (!walk_seen[i].item[n] || (walk_seen[i].item[n] == '=' && !strchr(differs[k].item, '='))))))
			{
				want = 0;

				for (int p = 0; p < WALK_PLATS; p++)
				{
					want |= (differs[k].has[p] == '1') << p;
				}
			}
		}

		if (walk_seen[i].on != want)
		{
			printf("  %s, %s: on the platforms %d, not %d (1 Mac, 2 iOS, 4 tvOS, 8 visionOS)\n", walk_seen[i].page, walk_seen[i].item,
				walk_seen[i].on, want);
			walk_faults++;
		}
	}

	for (size_t k = 0; k < ARRLEN(differs); k++)
	{
		int seen = !strcmp(differs[k].item, "*");

		for (int i = 0; i < walk_nseen; i++)
		{
			seen |= !strcmp(differs[k].page, walk_seen[i].page) && !strcmp(differs[k].item, walk_seen[i].item);
		}

		if (!seen)
		{
			printf("  %s, %s: on no platform\n", differs[k].page, differs[k].item);
			walk_faults++;
		}
	}

	for (size_t k = 0; k < ARRLEN(walk_asks); k++)
	{
		if (walk_asks[k].seen != 15)
		{
			printf("  \"%s\": asked first on the platforms %d, not 15\n", walk_asks[k].item, walk_asks[k].seen);
			walk_faults++;
		}
	}

	WalkForget();
	WalkLeftOut();
	CHECK(!walk_faults);
	printf("menukey_test: the frames, %d drawn of %d pages, %d of them with no picture or no title\n", frames_seen, nframed, frames_bare);
	printf("menukey_test: the platforms, %d pages, %d items and values, %d faults\n", pages, walk_nseen, walk_faults);
	VidRules_SetPlatform(VIDPLAT_MAC);
	M_ForceMenuOff();
	menukeyitem_bind = false;
	video_real = false;
	num_video_set = 0;
	viddef = was;
	menuscale.value = SCALE;
}
