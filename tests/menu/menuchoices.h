/*
 * TASK394 (#1688): how far the graphics presets and ray tracing are from the
 * main menu. A choice is Enter on a row; the arrow keys only move the cursor
 * and change a value. menukey_test.c includes this file, with the real main
 * menu in it and the real video menu linked.
 */

/* the arrow keys alone bring the cursor to the row */
static void
MoveTo(const char *name)
{
	const menuframework_s *m = M_GetActiveMenu();
	const int row = ItemNamed(name);

	for (int i = 0; i < m->nitems && m->cursor != row; i++)
	{
		kp_draw();
		M_Keydown(K_DOWNARROW);
	}

	if (m->cursor != row)
	{
		printf("the arrow keys do not reach \"%s\"\n", name);
	}
	CHECK(m->cursor == row);
	kp_draw();
}

/* from the main menu as it first opens, Enter on each row of the way, which opens another page */
static int
ChoicesTo(const char *const *way)
{
	int choices = 0;

	M_ForceMenuOff();
	s_main.cursor = 0;
	M_Menu_Main_f();
	CHECK(M_GetActiveMenu() == &s_main);

	for (; *way; way++, choices++)
	{
		const menuframework_s *const m = M_GetActiveMenu();

		MoveTo(*way);
		M_Keydown(K_ENTER);
		CHECK(M_GetActiveMenu() != m && M_GetActiveMenu() != NULL);
	}

	return choices;
}

/* a player who has changed nothing: no preset, ray tracing off */
static void
NothingChosen(void)
{
	M_ForceMenuOff();
	num_video_set = 0;
	Cvar_SetValue("r_rt_available", 1);
	Cvar_SetValue("r_presentation", 0);
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		Cvar_SetValue(VidRules_RTControl(i)->cvar, 0);
	}
	VID_MenuRestarted();
}

/* whether any ray tracing is on: the row may bring back a mix of the switches that an earlier test left */
static qboolean
AnyLight(void)
{
	for (int i = 0; i < VIDRT_SWITCHES; i++)
	{
		if (Cvar_VariableValue(VidRules_RTControl(i)->cvar))
		{
			return true;
		}
	}

	return Cvar_VariableValue("r_presentation") != 0;
}

static void
test_choices_from_the_main_menu(void)
{
	static const char *const video[] = { "m_main_video", NULL };
	static const char *const rt[] = { "m_main_video", "ray tracing...", NULL };
	const char *was;
	int choices;

	VidRules_SetPlatform(VIDPLAT_MAC);
	OnGlass(&glasses[0]);
	video_real = video_opens = true;	/* cvars keep what is written, and "video" opens the real page */
	NothingChosen();

	/* a preset: the row is on the first page, and an arrow key takes another value; Enter on it is the second choice */
	choices = ChoicesTo(video);
	MoveTo("graphics preset");
	was = ((menulist_s *)M_GetActiveMenu()->items[ItemNamed("graphics preset")])->itemnames[
		((menulist_s *)M_GetActiveMenu()->items[ItemNamed("graphics preset")])->curvalue];
	M_Keydown(K_LEFTARROW);	/* from "Custom", the last one */
	{
		const menulist_s *l = M_GetActiveMenu()->items[ItemNamed("graphics preset")];

		CHECK(!(l->generic.flags & (QMF_GRAYED | QMF_INACTIVE)) && strcmp(l->itemnames[l->curvalue], was));
	}
	CHECK(choices + 1 <= 2);

	/* ray tracing as a whole is on the first page too */
	NothingChosen();
	choices = ChoicesTo(video);
	MoveTo("ray tracing...");
	CHECK(!AnyLight());
	M_Keydown(K_RIGHTARROW);
	CHECK(AnyLight());
	CHECK(choices + 1 <= 3);

	/* and each of its parts is on the page behind it */
	NothingChosen();
	choices = ChoicesTo(rt);
	for (int i = 0; i < 2; i++)
	{
		const char *const row = i ? "sun" : "shadows", *const cvar = i ? "r_rt_sun" : "r_rt_shadows";
		const float before = Cvar_VariableValue(cvar);

		MoveTo(row);
		M_Keydown(K_RIGHTARROW);
		CHECK(Cvar_VariableValue(cvar) != before);
	}
	CHECK(choices + 1 <= 3);

	M_ForceMenuOff();
	video_real = video_opens = false;
	num_video_set = 0;
	VID_MenuRestarted();
}
