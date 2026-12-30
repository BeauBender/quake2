/*
 * The ray-tracing tuning harness's presets and A/B toggle (TASK195,
 * src/client/menu/rtpreset.c with the rules of vidrules.c), on the real
 * cvar and command system: the name check refuses every form that could
 * leave the presets directory, a save then load brings every value back
 * on a fresh cvar table, load writes only the tuning cvars, and rt_ab
 * writes none of them, only r_rt_ab, whose B side holds the defaults or
 * the preset.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/header/optsearch.h"

static cvar_t *kept_vars;

/* a fresh table: this start; Restore puts the suite's table back for the tests after this file */
static void
FreshTable(int register_all)
{
	if (!kept_vars)
	{
		kept_vars = cvar_vars ? cvar_vars : (cvar_t *)-1;
	}
	cvar_vars = NULL;

	for (int i = 0; register_all && i < VidRules_PresetNum(); i++)
	{
		const char *def;
		const char *cv = VidRules_PresetCvar(i, &def);

		Cvar_Get(cv, def, CVAR_ARCHIVE);
	}
	RTPreset_SetDir(t_tmpdir());
}

static void
Restore(void)
{
	RTPreset_SetDir(NULL);
	if (kept_vars)
	{
		cvar_vars = (kept_vars == (cvar_t *)-1) ? NULL : kept_vars;
		kept_vars = NULL;
	}
}

/* T_REQUIRE leaves the test: the suite's table is put back first */
#define RTP_REQUIRE(COND) \
	do { if (!(COND)) { Restore(); T_REQUIRE(COND); } } while (0)

/* whether name is in the cvar table at all (Cvar_VariableString reads "" for both) */
static int
Registered(const char *name)
{
	for (const cvar_t *v = cvar_vars; v; v = v->next)
	{
		if (!strcmp(v->name, name))
		{
			return 1;
		}
	}
	return 0;
}

/* a value other than the default for row i, as a slider or a choice would set */
static const char *
Other(int i)
{
	const char *def;
	const char *cv = VidRules_PresetCvar(i, &def);
	static char buf[32];

	if (!strcmp(cv, "r_rt_sun_angles"))
	{
		return "30 120";
	}
	snprintf(buf, sizeof(buf), "%g", (double)strtof(def, NULL) + 1.0);
	return buf;
}

TEST(rtpreset_name_check)
{
	static const char *const bad[] = {
		"", "..", "a..b", "a/b", "/abs", "a\\b", ".hidden", "sp ace", "semi;colon", "quo\"te",
		"x123456789012345678901234567890123", "tab\t", "dot.cfg"
	};

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		if (!VidRules_PresetNameError(bad[i]))
		{
			t_fail(__FILE__, __LINE__, "the name \"%s\" is accepted", bad[i]);
		}
	}
	T_CHECK(VidRules_PresetNameError(NULL) != NULL);
	T_CHECK(VidRules_PresetNameError("owner-look_2") == NULL);
	T_CHECK(VidRules_PresetNameError("x1234567890123456789012345678901") == NULL);   /* 32 */

	/* the commands refuse too, and write nothing */
	FreshTable(1);
	T_EQ_INT(RTPreset_Save("../escape"), 0);
	T_CONSOLE_HAS("refused");
	T_EQ_INT(RTPreset_Load("a/b"), 0);
	T_EQ_INT(RTPreset_LoadAB(".x"), 0);
	Restore();
}

TEST(rtpreset_save_load_round_trip)
{
	const int n = VidRules_PresetNum();
	char want[32][64];

	T_REQUIRE(n > 12 && n <= 32);
	FreshTable(1);
	for (int i = 0; i < n; i++)
	{
		const char *cv = VidRules_PresetCvar(i, NULL);

		Cvar_Set(cv, Other(i));
		snprintf(want[i], sizeof(want[i]), "%s", Cvar_VariableString(cv));
	}
	T_EQ_INT(RTPreset_Save("round"), 1);

	/* a fresh start: every default, then the preset */
	FreshTable(1);
	T_CHECK(strcmp(Cvar_VariableString(VidRules_PresetCvar(0, NULL)), want[0]) != 0);
	T_EQ_INT(RTPreset_Load("round"), 1);
	for (int i = 0; i < n; i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_PresetCvar(i, NULL)), want[i]);
	}
	T_CONSOLE_HAS("loaded round");
	Restore();
}

TEST(rtpreset_load_writes_only_tuning_cvars)
{
	char path[MAX_OSPATH];
	FILE *f;

	FreshTable(1);
	Cvar_Get("r_mode", "4", 0);
	Cvar_Get("r_rt_ao_seed", "0", 0);
	snprintf(path, sizeof(path), "%s/presets/rt-other.cfg", t_tmpdir());
	FS_CreatePath(path);
	f = fopen(path, "w");
	RTP_REQUIRE(f != NULL);
	fprintf(f, "// rt preset other\nset r_mode \"9\"\nset r_rt_ao_seed \"7\"\nset r_rt_ao \"1\"\n"
		"set r_rt_sun \"1;quit\"\nalias x quit\n");
	fclose(f);

	T_EQ_INT(RTPreset_Load("other"), 1);
	T_EQ_STR(Cvar_VariableString("r_mode"), "4");
	T_EQ_STR(Cvar_VariableString("r_rt_ao_seed"), "0");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_EQ_STR(Cvar_VariableString("r_rt_sun"), "0");   /* a value with a separator is passed over */
	Restore();
}

TEST(rtpreset_ab_writes_no_tuning_cvar)
{
	const int n = VidRules_PresetNum();
	char before[32][64];
	const char *spec;

	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_rt_ao_range", "512");
	for (int i = 0; i < n; i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}

	/* B: stock, every default */
	RTPreset_AB();
	T_EQ_STR(RTPreset_Side(), "B: stock");
	spec = Cvar_VariableString("r_rt_ab");
	T_CHECK(strncmp(spec, "B: stock|", 9) == 0);
	T_CHECK(strstr(spec, "r_rt_ao=0;") != NULL);
	T_CHECK(strstr(spec, "r_rt_ao_range=128;") != NULL);
	T_CHECK(strstr(spec, "r_rt_sun_angles=55 45;") != NULL);
	for (int i = 0; i < n; i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_PresetCvar(i, NULL)), before[i]);
	}

	/* A again: the overlay is empty */
	RTPreset_AB();
	T_EQ_STR(RTPreset_Side(), "A: your settings");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");

	/* B: a preset, loaded as the B side only */
	Cvar_Set("r_rt_ao_range", "256");
	T_EQ_INT(RTPreset_Save("bside"), 1);
	Cvar_Set("r_rt_ao_range", "512");
	T_EQ_INT(RTPreset_LoadAB("bside"), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");   /* still A until flipped */
	RTPreset_AB();
	T_EQ_STR(RTPreset_Side(), "B: preset bside");
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao_range=256;") != NULL);
	T_EQ_STR(Cvar_VariableString("r_rt_ao_range"), "512");
	for (int i = 0; i < n; i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_PresetCvar(i, NULL)), before[i]);
	}
	RTPreset_AB();
	Restore();
}

TEST(rtpreset_cvars_are_the_look)
{
	/* each cvar once; neither a debug view nor the presentation (a restart) */
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		const char *cv = VidRules_PresetCvar(i, NULL);

		T_CHECK(!strstr(cv, "_show") && strcmp(cv, "r_presentation"));
		for (int j = 0; j < i; j++)
		{
			T_CHECK(strcmp(VidRules_PresetCvar(j, NULL), cv) != 0);
		}
	}
	T_CHECK(VidRules_IsPresetCvar("r_rt_sun_angles") && VidRules_IsPresetCvar("r_metalfx"));
	T_CHECK(!VidRules_IsPresetCvar("r_mode"));
}

/*
 * Under a library of the player's own most tuning cvars are not registered: a save writes no line
 * for them (nor for a value a preset may not hold), a load creates none,
 * an empty value in a file is no setting, and the B side reads the row's
 * default where the current value is unset or may not reach r_rt_ab.
 */
/* TASK186: a set and the side B have no line for the look, so Retro, which the video menu offers now, stands under both */
TEST(rtpreset_sets_leave_retro_as_it_is)
{
	T_CHECK(!VidRules_IsPresetCvar("r_presentation"));
	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Get("r_presentation", "0", CVAR_ARCHIVE);
	Cvar_Set("r_presentation", "2");
	Cvar_Set("r_rt_ao", "1");
	T_EQ_INT(RTPreset_Save("fromretro"), 1);
	Cvar_Set("r_rt_ao", "0");

	T_EQ_INT(RTPreset_Load("fromretro"), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_EQ_STR(Cvar_VariableString("r_presentation"), "2");
	RTPreset_AB();
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao=") && !strstr(Cvar_VariableString("r_rt_ab"), "r_presentation"));
	T_EQ_STR(Cvar_VariableString("r_presentation"), "2");
	RTPreset_AB();

	/* and a set saved under Retro is loaded as such a one under another look */
	Cvar_Set("r_presentation", "0");
	T_EQ_INT(RTPreset_Load("fromretro"), 1);
	T_EQ_STR(Cvar_VariableString("r_presentation"), "0");
	Restore();
}

TEST(rtpreset_unset_cvars_stay_unset)
{
	char path[MAX_OSPATH], text[4096];
	const char *spec;
	size_t got;
	FILE *f;

	FreshTable(0);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Get("r_rt_ao", "1", 0);
	Cvar_Get("r_rt_ao_range", "1;2", 0);   /* a value with r_rt_ab's separator */

	T_EQ_INT(RTPreset_Save("sparse"), 1);
	snprintf(path, sizeof(path), "%s/presets/rt-sparse.cfg", t_tmpdir());
	f = fopen(path, "r");
	RTP_REQUIRE(f != NULL);
	got = fread(text, 1, sizeof(text) - 1, f);
	fclose(f);
	text[got] = '\0';
	T_CHECK(strstr(text, "set r_rt_ao \"1\"") != NULL);
	T_CHECK(strstr(text, "\"\"") == NULL);
	T_CHECK(strstr(text, "r_rt_ao_range") == NULL);
	T_CHECK(strstr(text, "r_rt_sun_angles") == NULL);

	T_EQ_INT(RTPreset_Load("sparse"), 1);
	T_CONSOLE_HAS("loaded sparse, 0 changed");
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		const char *cv = VidRules_PresetCvar(i, NULL);

		if (strcmp(cv, "r_rt_ao") && strcmp(cv, "r_rt_ao_range") && Registered(cv))
		{
			t_fail(__FILE__, __LINE__, "load registered %s, which the save did not set", cv);
		}
	}
	T_EQ_STR(Cvar_VariableString("r_rt_ao_range"), "1;2");

	/* an empty value in a file is no setting */
	f = fopen(path, "w");
	RTP_REQUIRE(f != NULL);
	fprintf(f, "set r_rt_ao \"\"\nset r_rt_sun \"\"\n");
	fclose(f);
	T_EQ_INT(RTPreset_Load("sparse"), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_CHECK(!Registered("r_rt_sun"));

	/* the B side: the row's default where the current value is unset or may not reach r_rt_ab */
	T_EQ_INT(RTPreset_LoadAB("sparse"), 1);
	RTPreset_AB();
	spec = Cvar_VariableString("r_rt_ab");
	T_CHECK(strstr(spec, "r_rt_ao=1;") != NULL);
	T_CHECK(strstr(spec, "r_rt_ao_range=128;") != NULL);
	T_CHECK(strstr(spec, "1;2") == NULL);
	T_CHECK(strstr(spec, "r_rt_sun_angles=55 45;") != NULL);
	T_CHECK(strstr(spec, "=;") == NULL);
	RTPreset_AB();
	Restore();
}

/*
 * TASK388: a saved set of an earlier build loads as before, and one that this build writes has the same lines, which is
 * what an earlier build loads: the names, in order, are those that the build before this one had (b207020fa), though the
 * rows of the scaler, its scale and HDR have left the page that wrote them.
 */
TEST(rtpreset_of_an_earlier_build)
{
	static const char *const rows[][2] = {
		{ "r_rt_shadows", "1" }, { "r_rt_sun", "1" }, { "r_rt_ao", "0" }, { "r_rt_water", "1" }, { "r_rt_gunshadow", "1" },
		{ "r_rt_sunfloor", "0.25" }, { "r_rt_sunscale", "1.5" }, { "r_rt_ao_range", "512" }, { "r_rt_ao_min", "0.2" },
		{ "r_rt_ao_scale", "1" }, { "r_rt_water_reflect", "0.75" }, { "r_rt_water_normal", "0.5" },
		{ "r_rt_sun_angles", "30 270" }, { "r_rt_ao_rays", "1" }, { "r_rt_water_hits", "0" }, { "r_rt_temporal", "0.5" },
		{ "r_rt_flatlight", "0.1" }, { "r_metalfx", "2" }, { "r_hdr", "1" }, { "r_hdr_peak", "2.5" },
		{ "r_metalfx_scale", "0.75" },
	};
	const int num = (int)(sizeof(rows) / sizeof(rows[0]));
	char path[MAX_OSPATH], line[256], text[4096] = "// rt preset earlier\n";
	FILE *f;
	int n = 0;

	T_EQ_INT(VidRules_PresetNum(), num);
	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	for (int i = 0; i < num; i++)
	{
		snprintf(line, sizeof(line), "set %s \"%s\"\n", rows[i][0], rows[i][1]);
		Q_strlcat(text, line, sizeof(text));
		T_EQ_STR(VidRules_PresetCvar(i, NULL), rows[i][0]);
	}
	snprintf(path, sizeof(path), "%s/presets/rt-earlier.cfg", t_tmpdir());
	FS_CreatePath(path);
	f = fopen(path, "w");
	RTP_REQUIRE(f != NULL);
	fputs(text, f);
	fclose(f);
	T_EQ_INT(RTPreset_Load("earlier"), 1);
	for (int i = 0; i < num; i++)
	{
		T_EQ_STR(Cvar_VariableString(rows[i][0]), rows[i][1]);
	}

	/* and written: a set line for each, in that order, and nothing else but comments */
	T_EQ_INT(RTPreset_Save("later"), 1);
	snprintf(path, sizeof(path), "%s/presets/rt-later.cfg", t_tmpdir());
	f = fopen(path, "r");
	RTP_REQUIRE(f != NULL);
	while (fgets(line, sizeof(line), f))
	{
		char want[256];

		if (!strncmp(line, "//", 2) || line[0] == '\n')
		{
			continue;
		}
		RTP_REQUIRE(n < num);
		snprintf(want, sizeof(want), "set %s \"%s\"\n", rows[n][0], rows[n][1]);
		T_EQ_STR(line, want);
		n++;
	}
	fclose(f);
	T_EQ_INT(n, num);
	Restore();
}

/* TASK391: what a build from before the menus' new order (commit 283814b00) left behind loads as before: the result of its
   optimizer, saved as a set with the line that it wrote first, the copy that undoes it, and the ranking in config.cfg */
TEST(rtpreset_and_result_of_the_build_before_the_new_menus)
{
	static const char *const files[][2] = {
		{ "optimized", "// rt preset optimized: Yamagi Quake II 8.71pre, 2026-12-20 21:14\n"
			"set r_rt_shadows \"1\"\nset r_rt_sun \"0\"\nset r_rt_ao \"0\"\nset r_rt_water \"1\"\nset r_rt_gunshadow \"0\"\n"
			"set r_rt_sunfloor \"0.5\"\nset r_rt_sunscale \"0.35\"\nset r_rt_ao_range \"128\"\nset r_rt_ao_min \"0.4\"\n"
			"set r_rt_ao_scale \"0.5\"\nset r_rt_water_reflect \"0.5\"\nset r_rt_water_normal \"0.08\"\n"
			"set r_rt_sun_angles \"55 45\"\nset r_rt_ao_rays \"2\"\nset r_rt_water_hits \"1\"\nset r_rt_temporal \"0.9\"\n"
			"set r_rt_flatlight \"0\"\nset r_metalfx \"2\"\nset r_hdr \"0\"\nset r_hdr_peak \"4\"\nset r_metalfx_scale \"0.75\"\n" },
		{ "before-optimize", "// rt preset before-optimize: Yamagi Quake II 8.71pre, 2026-12-20 21:09\n"
			"set r_rt_shadows \"1\"\nset r_rt_sun \"1\"\nset r_rt_ao \"1\"\nset r_rt_water \"1\"\nset r_metalfx \"0\"\n"
			"set r_metalfx_scale \"1\"\n" },
	};
	int rank[OPT_NPRI], n = 0;
	char err[64], path[MAX_OSPATH];
	rtpreset_state_t st;

	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	for (int i = 0; i < 2; i++)
	{
		FILE *f;

		snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), files[i][0]);
		FS_CreatePath(path);
		f = fopen(path, "w");
		RTP_REQUIRE(f != NULL);
		fputs(files[i][1], f);
		fclose(f);
	}
	for (int i = 0; i < 2; i++)
	{
		int lines = 0;

		T_EQ_INT(RTPreset_Load(files[i][0]), 1);
		for (const char *at = strstr(files[i][1], "\nset "); at; at = strstr(at + 1, "\nset "))
		{
			char cvar[64], value[64];

			T_EQ_INT(sscanf(at, "\nset %63s \"%63[^\"]\"", cvar, value), 2);
			T_EQ_STR(Cvar_VariableString(cvar), value);
			lines++;
		}
		T_EQ_INT(lines, i ? 6 : VidRules_PresetNum());
	}
	/* and as B, which writes no setting */
	T_EQ_INT(RTPreset_LoadAB("optimized"), 1);
	RTPreset_GetState(&st);
	T_EQ_STR(st.bname, "optimized");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	/* the ranking that it saved: the words are the console's, whatever the rows are called */
	T_EQ_INT(OptSearch_ParseRank("rt resolution hdr upscale denoise presentation", rank, &n, err, sizeof(err)), 1);
	T_EQ_INT(n, OPT_NPRI);
	T_EQ_INT(rank[0], OPT_RT);
	T_EQ_INT(rank[5], OPT_PRESENTATION);
	for (int i = 0; i < 2; i++)
	{
		snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), files[i][0]);
		remove(path);
	}
	Restore();
}

/* TASK203: the 3D view's scale is a preset row; a preset without its line keeps the current value */
TEST(rtpreset_scale_row)
{
	char path[MAX_OSPATH];
	FILE *f;

	const int last = VidRules_TuneNum() - 1;

	/* Retro reads it out with the scaler */
	T_CHECK(VidRules_IsPresetCvar("r_metalfx_scale"));
	T_EQ_STR(VidRules_TuneControl(last)->cvar, "r_metalfx_scale");
	T_CHECK(VidRules_TuneOverridden(last, "metal", 0, 2) && !VidRules_TuneOverridden(last, "metal", 0, 0));
	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Set("r_metalfx_scale", "0.75");
	snprintf(path, sizeof(path), "%s/presets/rt-noscale.cfg", t_tmpdir());
	FS_CreatePath(path);
	f = fopen(path, "w");
	RTP_REQUIRE(f != NULL);
	fprintf(f, "// rt preset noscale\nset r_rt_ao \"1\"\n");
	fclose(f);

	T_EQ_INT(RTPreset_Load("noscale"), 1);
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.75");
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");
	T_EQ_INT(RTPreset_LoadAB("noscale"), 1);
	RTPreset_AB();
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_metalfx_scale=0.75;") != NULL);
	RTPreset_AB();
	Restore();
}

/* TASK203: a given set published as the B side writes no tuning cvar, and the state comes back */
TEST(rtpreset_publish_set_writes_no_tuning_cvar)
{
	static const char *const names[] = { "r_rt_ao", "r_metalfx_scale" };
	static const char *const vals[] = { "0", "0.5" };
	static const char *const bad_names[] = { "r_mode" };
	static const char *const bad_vals[] = { "1;quit" };
	const int n = VidRules_PresetNum();
	char before[32][64];
	rtpreset_state_t st;
	const char *spec;

	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_rt_ao_range", "512");
	for (int i = 0; i < n; i++)
	{
		snprintf(before[i], sizeof(before[i]), "%s", Cvar_VariableString(VidRules_PresetCvar(i, NULL)));
	}

	RTPreset_GetState(&st);
	T_EQ_INT(RTPreset_PublishSet("optimize", names, vals, 2), 1);
	T_EQ_STR(RTPreset_Side(), "B: preset optimize");
	spec = Cvar_VariableString("r_rt_ab");
	T_CHECK(strstr(spec, "r_rt_ao=0;") != NULL);
	T_CHECK(strstr(spec, "r_metalfx_scale=0.5;") != NULL);
	T_CHECK(strstr(spec, "r_rt_ao_range=512;") != NULL);   /* the other rows: A's values */

	/* refused: a cvar that is no row, a value with a separator, a name that may not name a file */
	T_EQ_INT(RTPreset_PublishSet("optimize", bad_names, vals, 1), 0);
	T_EQ_INT(RTPreset_PublishSet("optimize", names, bad_vals, 1), 0);
	T_EQ_INT(RTPreset_PublishSet("../x", names, vals, 2), 0);
	T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), "r_rt_ao=0;") != NULL);   /* a refusal leaves B as it was */

	RTPreset_SetState(&st);
	T_EQ_STR(RTPreset_Side(), "A: your settings");
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");
	for (int i = 0; i < n; i++)
	{
		T_EQ_STR(Cvar_VariableString(VidRules_PresetCvar(i, NULL)), before[i]);
	}
	Restore();
}

/* FIX454: a value that a server wrote into a row's cvar is not on the B side, which is a cvar with no server's
   mark: neither of a preset without a line for it nor of a published set. The row has its default there. So it is for
   a value of the game that runs here (FIX455): add queues the text of one or the other. */
static void
BSideWithout(void (*add)(const char *text))
{
	static const char *const names[] = { "r_metalfx_scale" };
	static const char *const vals[] = { "0.5" };
	const char *spec;

	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cbuf_AddText("set r_rt_ao 1\nset r_rt_ao_range 512\n");
	Cbuf_Execute();
	add("set r_rt_ao_range 0.777\n");
	Cbuf_Execute();
	RTP_REQUIRE(Cvar_ServerWrote("r_rt_ao_range") && !Cvar_ServerWrote("r_rt_ao"));

	T_EQ_INT(RTPreset_PublishSet("optimize", names, vals, 1), 1);
	spec = Cvar_VariableString("r_rt_ab");
	T_CHECK(strstr(spec, "r_rt_ao_range=128;") != NULL);
	T_CHECK(strstr(spec, "0.777") == NULL);
	T_CHECK(strstr(spec, "r_rt_ao=1;") != NULL);   /* the player's own is */
	RTPreset_AB();

	/* the save holds the player's own value under the server's, so B has that one (FIX541) */
	T_EQ_INT(RTPreset_Save("srvrow"), 1);
	T_EQ_INT(RTPreset_LoadAB("srvrow"), 1);
	RTPreset_AB();
	spec = Cvar_VariableString("r_rt_ab");
	T_CHECK(strncmp(spec, "B: preset srvrow|", 17) == 0);
	T_CHECK(strstr(spec, "r_rt_ao_range=512;") != NULL);
	T_CHECK(strstr(spec, "0.777") == NULL);
	T_CHECK(strstr(spec, "r_rt_ao=1;") != NULL);
	RTPreset_AB();

	/* the player's again, for the tests that follow */
	Cbuf_AddText("set r_rt_ao_range 512\n");
	Cbuf_Execute();
	Restore();
}

TEST(rtpreset_b_side_holds_no_servers_value)
{
	BSideWithout(Cbuf_AddServerText);
	BSideWithout(Cbuf_AddGameText);
}

/* TASK203: a given set saved as a preset, through rt_preset save's name check */
TEST(rtpreset_save_set)
{
	static const char *const names[] = { "r_rt_ao", "r_metalfx_scale" };
	static const char *const vals[] = { "0", "0.34" };

	FreshTable(1);
	Cvar_Set("r_rt_ao", "1");
	Cvar_Set("r_rt_ao_range", "256");
	T_EQ_INT(RTPreset_SaveSet("../escape", names, vals, 2), 0);
	T_CONSOLE_HAS("refused");
	T_EQ_INT(RTPreset_SaveSet("optimized", names, vals, 2), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "1");   /* saving writes no cvar */
	T_EQ_INT(RTPreset_SaveSet("optimized", names, vals, 2), 2);   /* replaced, and said so */
	T_CONSOLE_HAS("replaced optimized");

	FreshTable(1);
	T_EQ_INT(RTPreset_Load("optimized"), 1);
	T_EQ_STR(Cvar_VariableString("r_rt_ao"), "0");
	T_EQ_STR(Cvar_VariableString("r_metalfx_scale"), "0.34");
	T_EQ_STR(Cvar_VariableString("r_rt_ao_range"), "256");
	Restore();
}

/*
 * FIX490: a result that the optimizer saved before it stopped naming what does not run: under Stock with every effect
 * off, r_metalfx 3 and r_rt_gunshadow 0, on a map without sky r_rt_sun 1. It is read and applied value for value, on
 * the B side too
 */
TEST(rtpreset_result_of_an_older_optimizer)
{
	static const char *const old[][2] = {
		{ "r_rt_shadows", "0" }, { "r_rt_sun", "1" }, { "r_rt_ao", "0" }, { "r_rt_water", "0" }, { "r_rt_gunshadow", "0" },
		{ "r_rt_ao_rays", "1" }, { "r_rt_ao_scale", "0.33" }, { "r_rt_water_hits", "0" }, { "r_hdr", "0" },
		{ "r_metalfx", "3" }, { "r_metalfx_scale", "0.34" }
	};
	const int n = (int)(sizeof(old) / sizeof(old[0]));
	char path[MAX_OSPATH], row[64];
	FILE *f;

	FreshTable(1);
	Cvar_Get("r_rt_ab", "", 0);
	Cvar_Set("r_rt_gunshadow", "1");
	snprintf(path, sizeof(path), "%s/presets/rt-older.cfg", t_tmpdir());
	FS_CreatePath(path);
	f = fopen(path, "w");
	RTP_REQUIRE(f != NULL);
	fprintf(f, "// rt preset older: Yamagi Quake II, 2026-12-20 12:00\n");
	for (int i = 0; i < n; i++)
	{
		fprintf(f, "set %s \"%s\"\n", old[i][0], old[i][1]);
	}
	fclose(f);

	T_EQ_INT(RTPreset_LoadAB("older"), 1);
	RTPreset_AB();
	for (int i = 0; i < n; i++)
	{
		snprintf(row, sizeof(row), "%s=%s;", old[i][0], old[i][1]);
		T_CHECK(strstr(Cvar_VariableString("r_rt_ab"), row) != NULL);
	}
	RTPreset_AB();
	T_EQ_INT(RTPreset_Load("older"), 1);
	for (int i = 0; i < n; i++)
	{
		T_EQ_STR(Cvar_VariableString(old[i][0]), old[i][1]);
	}
	Restore();
}

/* the set lines of a saved set, without the comment that has the date */
static void
SetLines(const char *name, char *out, size_t size)
{
	char path[MAX_OSPATH], line[256];
	FILE *f;

	snprintf(path, sizeof(path), "%s/presets/rt-%s.cfg", t_tmpdir(), name);
	f = fopen(path, "r");
	out[0] = '\0';
	while (f && fgets(line, sizeof(line), f))
	{
		if (!strncmp(line, "set ", 4))
		{
			Q_strlcat(out, line, (int)size);
		}
	}
	if (f)
	{
		fclose(f);
	}
}

/* whether config.cfg would hold cvar with value */
static int
ConfigHas(const char *cvar, const char *value)
{
	char path[MAX_OSPATH], line[256], want[256];
	int found = 0;
	FILE *f;

	snprintf(path, sizeof(path), "%s/rtpconfig.cfg", t_tmpdir());
	snprintf(want, sizeof(want), "set %s \"%s\"\n", cvar, value);
	t_write_variables(path);
	f = fopen(path, "r");
	while (f && fgets(line, sizeof(line), f))
	{
		found |= !strcmp(line, want);
	}
	if (f)
	{
		fclose(f);
		remove(path);
	}
	return found;
}

/* a server's 0.777 in cvar: a line of a server on another computer, of the game that runs here, or derived from one */
enum { BY_SERVER, BY_GAME, BY_DERIVED, BY_COUNT };

static void
ServerSets(int by, const char *cvar)
{
	if (by == BY_DERIVED)
	{
		Cvar_Get("t_rtp_from", "0", 0);
		Cbuf_AddText("set t_rtp_from 0\n");
		Cbuf_Execute();
		Cbuf_AddServerText("set t_rtp_from 1\n");
		Cbuf_Execute();
		Cvar_SetFrom(cvar, "0.777", "t_rtp_from");
	}
	else
	{
		((by == BY_GAME) ? Cbuf_AddGameText : Cbuf_AddServerText)(va("set %s 0.777\n", cvar));
		Cbuf_Execute();
	}
}

static void
PlayerSets(const char *cvar, const char *value)
{
	Cbuf_AddText(va("set %s \"%s\"\n", cvar, value));
	Cbuf_Execute();
}

/*
 * TASK379: a set saved while the engine has a setting lent, as the speed measurement has all of them, holds what config.cfg
 * would: the player's own value, also one typed meanwhile, and never the lent one or a server's, written before or during it
 */
TEST(rtpreset_a_set_saved_while_lent_holds_the_own_values)
{
	static char plain[8192], lent[8192];

	FreshTable(1);
	for (int i = 0; i < VidRules_PresetNum(); i++)
	{
		PlayerSets(VidRules_PresetCvar(i, NULL), Other(i));
	}
	T_EQ_INT(RTPreset_Save("plain"), 1);
	SetLines("plain", plain, sizeof(plain));

	for (int n = 0; n < 2 * 2 * 2; n++)
	{
		const int fails = t_failures();

		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			const char *const cv = VidRules_PresetCvar(i, NULL);

			if (n & 1)
			{
				ServerSets(BY_SERVER, cv);
			}
			Cvar_Borrow(cv, "0.333");
			if (n & 2)
			{
				ServerSets(BY_SERVER, cv);
			}
			if (n & 4)
			{
				PlayerSets(cv, "0.444");
				PlayerSets(cv, Other(i));
			}
		}
		T_EQ_INT(RTPreset_Save("lent"), 1);
		SetLines("lent", lent, sizeof(lent));
		T_EQ_STR(lent, plain);
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			Cvar_GiveBack(VidRules_PresetCvar(i, NULL));
			PlayerSets(VidRules_PresetCvar(i, NULL), Other(i));
		}
		if (t_failures() != fails)
		{
			printf("  case %d\n", n);
		}
	}
	Restore();
}

/*
 * FIX541: a server's value over each setting that a set holds. The set has the lines that it has without a server, so it
 * holds the player's own value and no server's; and after a result that changes the setting, loading the set puts the own
 * value in force, as the player's, and in config.cfg.
 */
TEST(rtpreset_a_set_keeps_the_own_value_under_a_servers)
{
	static char plain[8192], under[8192];

	for (int by = 0; by < BY_COUNT; by++)
	{
		FreshTable(1);
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			PlayerSets(VidRules_PresetCvar(i, NULL), Other(i));
		}
		T_EQ_INT(RTPreset_Save("plain"), 1);
		SetLines("plain", plain, sizeof(plain));

		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			const char *const cv = VidRules_PresetCvar(i, NULL), *const result = "0.333";
			const int fails = t_failures();
			char own[RTPRESET_MAXVALUE];

			Q_strlcpy(own, Other(i), sizeof(own));
			ServerSets(by, cv);
			T_CHECK(Cvar_ServerWrote(cv) && !strcmp(Cvar_VariableString(cv), "0.777"));
			T_EQ_INT(RTPreset_Save("under"), 1);
			SetLines("under", under, sizeof(under));
			T_EQ_STR(under, plain);
			T_EQ_STR(Cvar_VariableString(cv), "0.777");	/* a save writes no setting */

			T_EQ_INT(RTPreset_LoadSet("result", &cv, &result, 1), 1);
			T_EQ_STR(Cvar_VariableString(cv), "0.333");
			T_EQ_INT(RTPreset_Load("under"), 1);
			T_EQ_STR(Cvar_VariableString(cv), own);
			T_EQ_INT(Cvar_ServerWrote(cv), TEXT_PLAYER);
			T_CHECK(ConfigHas(cv, own));
			if (t_failures() != fails)
			{
				printf("  %s, server %d\n", cv, by);
			}
			PlayerSets(cv, own);
		}

		/* all of them at once */
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			ServerSets(by, VidRules_PresetCvar(i, NULL));
		}
		T_EQ_INT(RTPreset_Save("under"), 1);
		SetLines("under", under, sizeof(under));
		T_EQ_STR(under, plain);
		T_EQ_INT(RTPreset_Load("under"), 1);
		Restore();
	}
}

/* FIX541: where the player has no value of their own under a server's, or one that a set may not hold, the set has no line
   for the setting */
TEST(rtpreset_no_own_value_under_a_servers_is_no_line)
{
	static char text[8192];

	for (int way = 0; way < 2; way++)
	{
		for (int i = 0; i < VidRules_PresetNum(); i++)
		{
			const char *def;
			const char *const cv = VidRules_PresetCvar(i, &def);

			FreshTable(0);
			if (way)
			{
				Cvar_Get(cv, "1|2", CVAR_ARCHIVE);
			}
			ServerSets(BY_SERVER, cv);	/* it creates the setting where nobody had */
			Cvar_Get(cv, def, CVAR_ARCHIVE);	/* and the renderer registers it after */
			T_CHECK(Cvar_ServerWrote(cv));
			T_EQ_STR(Cvar_ServerReplaced(cv), way ? "1|2" : "");
			T_EQ_INT(RTPreset_Save("none"), 1);
			SetLines("none", text, sizeof(text));
			if (text[0])
			{
				t_fail(__FILE__, __LINE__, "%s, way %d: the set has %s", cv, way, text);
			}
			PlayerSets(cv, def);
			Restore();
		}
	}
}
