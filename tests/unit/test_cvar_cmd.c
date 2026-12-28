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
 * Cvars (src/common/cvar.c) and the command buffer (src/common/
 * cmdparser.c): the console's configuration and scripting surface, and
 * the path a server's stufftext takes on a client.
 *
 * =======================================================================
 */

#include <unistd.h>

#include "test.h"

/* Runs a script through the command buffer and returns what it printed. */
static const char *
run(const char *script)
{
	t_console_reset();
	Cbuf_AddText(script);
	Cbuf_Execute();
	return t_console();
}

TEST(cvar_get_set)
{
	cvar_t *v;

	v = Cvar_Get("t_plain", "12.5", 0);
	T_REQUIRE(v != NULL);
	T_EQ_STR(v->string, "12.5");
	T_EQ_FLT(v->value, 12.5f);
	T_EQ_STR(v->default_string, "12.5");

	/* A second Cvar_Get keeps the value, ORs the flags in and replaces
	   the default. */
	v->modified = false;
	T_CHECK(Cvar_Get("t_plain", "99", CVAR_ARCHIVE) == v);
	T_EQ_STR(v->string, "12.5");
	T_EQ_STR(v->default_string, "99");
	T_CHECK(v->flags & CVAR_ARCHIVE);

	Cvar_Set("t_plain", "abc");
	T_EQ_STR(Cvar_VariableString("t_plain"), "abc");
	T_EQ_FLT(Cvar_VariableValue("t_plain"), 0.0f);
	T_CHECK(v->modified);

	Cvar_SetValue("t_plain", 3);
	T_EQ_STR(v->string, "3");
	Cvar_SetValue("t_plain", 0.25f);
	T_EQ_STR(v->string, "0.250000");

	/* Unknown variables read as empty / 0, and Cvar_Set creates them. */
	T_EQ_STR(Cvar_VariableString("t_nope"), "");
	T_EQ_FLT(Cvar_VariableValue("t_nope"), 0.0f);
	Cvar_Set("t_created", "1");
	v = Cvar_Get("t_created", "other", 0);
	T_REQUIRE(v != NULL);
	T_EQ_STR(v->string, "1");
	T_EQ_INT(v->flags, 0);

	/* A NULL default does not create. */
	T_CHECK(Cvar_Get("t_null", NULL, 0) == NULL);
	T_EQ_STR(Cvar_VariableString("t_null"), "");
}

TEST(cvar_info_validation)
{
	cvar_t *v;

	t_console_reset();
	T_CHECK(Cvar_Get("t_bad\\name", "x", CVAR_USERINFO) == NULL);
	T_CHECK(Cvar_Get("t_badval", "a;b", CVAR_SERVERINFO) == NULL);
	T_CHECK(Cvar_Get("t_badq", "a\"b", CVAR_USERINFO) == NULL);
	T_CONSOLE_HAS("invalid info cvar name");
	T_CONSOLE_HAS("invalid info cvar value");

	v = Cvar_Get("t_info", "ok", CVAR_USERINFO);
	T_REQUIRE(v != NULL);
	Cvar_Set("t_info", "no\\backslash");
	T_EQ_STR(v->string, "ok");
	Cvar_Set("t_info", "fine");
	T_EQ_STR(v->string, "fine");
	T_EQ_STR(Info_ValueForKey(Cvar_Userinfo(), "t_info"), "fine");
	T_EQ_STR(Info_ValueForKey(Cvar_Serverinfo(), "t_info"), "");
}

TEST(cvar_noset)
{
	cvar_t *v = Cvar_Get("t_noset", "locked", CVAR_NOSET);

	/* Cvar_Set and the console's three-argument "set" refuse... */
	t_console_reset();
	Cvar_Set("t_noset", "changed");
	T_EQ_STR(v->string, "locked");
	T_CONSOLE_HAS("t_noset is write protected.");
	run("set t_noset changed\n");
	T_EQ_STR(v->string, "locked");
	run("t_noset changed\n");
	T_EQ_STR(v->string, "locked");

	/* ...Cvar_ForceSet does not... */
	Cvar_ForceSet("t_noset", "forced");
	T_EQ_STR(v->string, "forced");

	/* ...and the four-argument "set" refuses too, one assertion per
	   flag form: value and flags stay, the console says why. */
	Cvar_ForceSet("t_noset", "locked");
	t_console_reset();
	run("set t_noset viaflags\n");
	T_EQ_STR(v->string, "locked");
	T_CONSOLE_HAS("t_noset is write protected.");

	run("set t_noset viaflags u\n");
	T_EQ_STR(v->string, "locked");
	T_EQ_INT(v->flags, CVAR_NOSET);
	T_CONSOLE_HAS("t_noset is write protected.");

	run("set t_noset viaflags s\n");
	T_EQ_STR(v->string, "locked");
	T_EQ_INT(v->flags, CVAR_NOSET);
	T_CONSOLE_HAS("t_noset is write protected.");

	run("set t_noset viaflags a\n");
	T_EQ_STR(v->string, "locked");
	T_EQ_INT(v->flags, CVAR_NOSET);
	T_CONSOLE_HAS("t_noset is write protected.");

	/* Cvar_FullSet itself is the engine's own path (mapname, gamedir)
	   and is not guarded. */
	Cvar_FullSet("t_noset", "engine", CVAR_NOSET);
	T_EQ_STR(v->string, "engine");

	t_console_reset();
	run("set t_noset x q\n");
	T_CONSOLE_HAS("flags can only be 'a', 'u' or 's'");
	run("set t_noset\n");
	T_CONSOLE_HAS("usage: set <variable> <value> [u / s]");
}

/* The four-argument "set" of a latched cvar (FIX103): the value waits in
   the latch as the three-argument form's does, the flag is added and
   CVAR_LATCH stays. Mutant: the latch branch of Cvar_Set_f removed. */
TEST(cvar_set_flag_keeps_latch)
{
	static const char *const forms[] = {"a", "u", "s"};
	static const int bits[] = {CVAR_ARCHIVE, CVAR_USERINFO, CVAR_SERVERINFO};
	cvar_t *v;
	int i;

	for (i = 0; i < 3; i++)
	{
		v = Cvar_Get(va("t_setlatch%d", i), "d", CVAR_LATCH);
		T_REQUIRE(v != NULL);

		/* a server runs: a latched write waits for the next game */
		Com_SetServerState(1);
		run(va("set t_setlatch%d v %s\n", i, forms[i]));
		Com_SetServerState(0);

		T_EQ_STR(v->string, "d");
		T_EQ_STR(v->latched_string, "v");
		T_EQ_INT(v->flags, CVAR_LATCH | bits[i]);
		T_CONSOLE_HAS("will be changed for next game.");

		Cvar_GetLatchedVars();
		T_EQ_STR(v->string, "v");
		v->flags = CVAR_LATCH;  /* later tests print the info strings */
	}
}

/* The same of a cvar that the engine has borrowed (FIX483): the value waits
   for Cvar_GiveBack, which is no refusal, so the flag is added. Mutant:
   Cvar_SetVar answers false there (FIX507). */
TEST(cvar_set_flag_of_a_borrowed_latch)
{
	cvar_t *v = Cvar_Get("t_setlent", "d", CVAR_LATCH);

	Cvar_Borrow("t_setlent", "b");
	run("set t_setlent v a\n");
	T_EQ_STR(v->string, "b");
	T_EQ_INT(v->flags, CVAR_LATCH | CVAR_ARCHIVE);
	Cvar_GiveBack("t_setlent");
	T_EQ_STR(v->string, "v");
	v->flags = CVAR_LATCH;
}

/* The four-argument "set" makes the three-argument form's info check
   (FIX103), and a refused value changes neither the value nor the flags.
   Mutants: the check removed; the cvar's own flags left out of it (the
   info cvar). */
TEST(cvar_set_flag_checks_info_value)
{
	static const char *const bad[] = {"a\\b", "a;b"};
	cvar_t *plain = Cvar_Get("t_setinfo", "ok", CVAR_ARCHIVE);
	cvar_t *info = Cvar_Get("t_setinfop", "ok", CVAR_SERVERINFO);
	int i;

	for (i = 0; i < 2; i++)
	{
		run(va("set t_setinfo \"%s\" u\n", bad[i]));
		T_CONSOLE_HAS("invalid info cvar value");
		run(va("set t_setinfo \"%s\" s\n", bad[i]));
		T_CONSOLE_HAS("invalid info cvar value");
		T_EQ_STR(plain->string, "ok");
		T_EQ_INT(plain->flags, CVAR_ARCHIVE);

		/* "a" asks for no info flag, but the cvar has one */
		run(va("set t_setinfop \"%s\" a\n", bad[i]));
		T_CONSOLE_HAS("invalid info cvar value");
		T_EQ_STR(info->string, "ok");
		T_EQ_INT(info->flags, CVAR_SERVERINFO);
	}

	run("set t_setinfo fine u\n");
	T_EQ_STR(plain->string, "fine");
	T_CHECK(plain->flags & CVAR_USERINFO);

	plain->flags = 0;
	info->flags = 0;
}

TEST(cvar_noset_registration_order)
{
	cvar_t *v;

	/* A value set before the cvar is registered, as +set does on the
	   command line, survives the later NOSET registration. */
	run("set t_pre1 fromcmdline\n");
	v = Cvar_Get("t_pre1", "default", CVAR_NOSET);
	T_EQ_STR(v->string, "fromcmdline");
	T_CHECK(v->flags & CVAR_NOSET);

	run("set t_pre2 fromcmdline a\n");
	v = Cvar_Get("t_pre2", "default", CVAR_NOSET);
	T_EQ_STR(v->string, "fromcmdline");
	T_CHECK(v->flags & CVAR_NOSET);

	/* Once registered it is protected. */
	run("set t_pre2 later\n");
	T_EQ_STR(v->string, "fromcmdline");
}

TEST(cvar_set_flag_forms)
{
	cvar_t *v = Cvar_Get("t_forms", "0", 0);

	run("set t_forms one\n");
	T_EQ_STR(v->string, "one");
	T_EQ_INT(v->flags, 0);

	run("set t_forms two u\n");
	T_EQ_STR(v->string, "two");
	T_EQ_INT(v->flags, CVAR_USERINFO);

	run("set t_forms three s\n");
	T_EQ_STR(v->string, "three");
	T_EQ_INT(v->flags, CVAR_SERVERINFO);

	run("set t_forms four a\n");
	T_EQ_STR(v->string, "four");
	T_EQ_INT(v->flags, CVAR_ARCHIVE);
}

TEST(cvar_latch)
{
	cvar_t *v = Cvar_Get("t_latch", "1", CVAR_LATCH);
	int state = Com_ServerState();

	/* With no server running a latched cvar changes at once. */
	Com_SetServerState(0);
	Cvar_Set("t_latch", "2");
	T_EQ_STR(v->string, "2");
	T_CHECK(v->latched_string == NULL);

	/* With a server running it latches until Cvar_GetLatchedVars. */
	Com_SetServerState(2); /* ss_game: any nonzero state latches */
	t_console_reset();
	Cvar_Set("t_latch", "3");
	T_EQ_STR(v->string, "2");
	T_REQUIRE(v->latched_string != NULL);
	T_EQ_STR(v->latched_string, "3");
	T_CONSOLE_HAS("t_latch will be changed for next game.");

	/* Setting it back to the latched value is a no-op, a third value
	   replaces the latch. */
	Cvar_Set("t_latch", "4");
	T_EQ_STR(v->latched_string, "4");

	Cvar_GetLatchedVars();
	T_EQ_STR(v->string, "4");
	T_EQ_FLT(v->value, 4.0f);
	T_CHECK(v->latched_string == NULL);

	/* ForceSet drops a pending latch and sets immediately. */
	Cvar_Set("t_latch", "5");
	T_REQUIRE(v->latched_string != NULL);
	Cvar_ForceSet("t_latch", "6");
	T_CHECK(v->latched_string == NULL);
	T_EQ_STR(v->string, "6");

	Com_SetServerState(state);
}

TEST(cvar_console_commands)
{
	cvar_t *v = Cvar_Get("t_cmd", "5", 0);

	T_EQ_STR(run("t_cmd\n"), "\"t_cmd\" is \"5\"\n");
	run("t_cmd 7\n");
	T_EQ_STR(v->string, "7");
	/* inc / dec write the "%f" form. */
	run("inc t_cmd\n");
	T_EQ_STR(v->string, "8.000000");
	run("dec t_cmd 10.5\n");
	T_EQ_STR(v->string, "-2.500000");

	/* toggle flips 0 and 1 only, or cycles through the given values. */
	run("toggle t_cmd\n");
	T_CONSOLE_HAS("\"t_cmd\" is \"-2.500000\", can't toggle");
	run("t_cmd 0\n");
	run("toggle t_cmd\n");
	T_EQ_STR(v->string, "1");
	run("toggle t_cmd\n");
	T_EQ_STR(v->string, "0");
	run("toggle t_cmd a b c\n");
	T_CONSOLE_HAS("can't cycle");
	run("t_cmd B\n");
	run("toggle t_cmd a b c\n");
	T_EQ_STR(v->string, "c");
	run("toggle t_cmd a b c\n");
	T_EQ_STR(v->string, "a");

	run("t_cmd text\n");
	run("inc t_cmd\n");
	T_CONSOLE_HAS("can't inc");
	T_EQ_STR(v->string, "text");

	run("reset t_cmd\n");
	T_EQ_STR(v->string, "5");
}

static t_text_t trace;

static void
t_record_f(void)
{
	t_text_printf(&trace, "argc=%d args=[%s]", Cmd_Argc(), Cmd_Args());

	for (int i = 0; i < Cmd_Argc(); i++)
	{
		t_text_printf(&trace, " <%s>", Cmd_Argv(i));
	}

	t_text_printf(&trace, "\n");
}

/* Tokenizes one line with macro expansion from an exactly sized heap copy
   and prints argv, or nothing for a discarded line, into out. */
static void
expand_line(const char *line, char *out, size_t outsize)
{
	size_t n = strlen(line);
	char *copy = malloc(n + 1);
	int i;

	memcpy(copy, line, n + 1);
	out[0] = 0;
	Cmd_TokenizeString(copy, true);

	for (i = 0; i < Cmd_Argc(); i++)
	{
		Q_strlcat(out, "[", outsize);
		Q_strlcat(out, Cmd_Argv(i), outsize);
		Q_strlcat(out, "]", outsize);
	}

	free(copy);
}

#define LONGNAME "t_mx_very_long_macro_name_x"

TEST(cmd_macro_expand_current_line)
{
	char out[2 * MAX_STRING_CHARS + 64];
	char line[2 * MAX_STRING_CHARS + 64];
	char msg[96];
	size_t i;

	Cvar_Set("t_mx_quote", "xx\"");
	Cvar_Set(LONGNAME, "");
	Cvar_Set("t_mx_short", "s");
	Cvar_Set("t_mx_long", "LLLLLLLLLLLLLLLLLLLL");
	Cvar_Set("t_mx_one", "1");

	/* A long expansion leaves a quote in the static buffer, in the range
	   that a shorter line's expansion no longer covers. The next line
	   must not see it. */
	t_console_reset();
	expand_line("m $t_mx_quote", out, sizeof(out));
	T_CONSOLE_HAS("unmatched quote");
	t_console_reset();
	expand_line("m $" LONGNAME, out, sizeof(out));
	T_EQ_STR(out, "[m]");
	T_EQ_STR(t_console(), "");

	/* A macro that expands to a shorter value. */
	expand_line("a $t_mx_short b", out, sizeof(out));
	T_EQ_STR(out, "[a][s][b]");
	expand_line("a $" LONGNAME " b", out, sizeof(out));
	T_EQ_STR(out, "[a][b]");

	/* A longer value. */
	expand_line("a $t_mx_long b", out, sizeof(out));
	T_EQ_STR(out, "[a][LLLLLLLLLLLLLLLLLLLL][b]");

	/* Two macros on one line, shorter then longer and the reverse. */
	expand_line("$" LONGNAME " $t_mx_long $t_mx_short", out, sizeof(out));
	T_EQ_STR(out, "[LLLLLLLLLLLLLLLLLLLL][s]");
	expand_line("$t_mx_long $" LONGNAME " $t_mx_short", out, sizeof(out));
	T_EQ_STR(out, "[LLLLLLLLLLLLLLLLLLLL][s]");

	/* A macro at the end of the line, and a bare dollar sign. */
	expand_line("a b $" LONGNAME, out, sizeof(out));
	T_EQ_STR(out, "[a][b]");
	expand_line("a $", out, sizeof(out));
	T_EQ_STR(out, "[a][$]");

	/* A quote opened before a macro: no expansion inside it. An
	   unclosed one discards the line. */
	expand_line("a \"$t_mx_long\" $" LONGNAME " b", out, sizeof(out));
	T_EQ_STR(out, "[a][$t_mx_long][b]");
	t_console_reset();
	expand_line("a $" LONGNAME " \"$t_mx_long", out, sizeof(out));
	T_EQ_STR(out, "");
	T_CONSOLE_HAS("unmatched quote");

	/* A macro name that is an unterminated quoted token reads only up
	   to the end of the line; the next line is unaffected. */
	expand_line("a $\"abc", out, sizeof(out));
	expand_line("a b", out, sizeof(out));
	T_EQ_STR(out, "[a][b]");

	/* The expansion count limit: 99 expansions pass, the 100th is
	   refused. */
	line[0] = 0;

	for (i = 0; i < 99; i++)
	{
		Q_strlcat(line, "$t_mx_one ", sizeof(line));
	}

	t_console_reset();
	expand_line(line, out, sizeof(out));
	T_CHECK(strncmp(out, "[1][1]", 6) == 0);
	T_EQ_STR(t_console(), "");
	Q_strlcat(line, "$t_mx_one ", sizeof(line));
	expand_line(line, out, sizeof(out));
	T_EQ_STR(out, "");
	T_CONSOLE_HAS("Macro expansion loop, discarded.");

	/* The length limits: a line of MAX_STRING_CHARS - 1 passes, one of
	   MAX_STRING_CHARS is refused; an expansion that reaches
	   MAX_STRING_CHARS is refused, one byte less is not. */
	memset(line, 'x', MAX_STRING_CHARS - 1);
	line[MAX_STRING_CHARS - 1] = 0;
	t_console_reset();
	expand_line(line, out, sizeof(out));
	T_CHECK(Cmd_Argc() == 1);
	T_EQ_STR(t_console(), "");
	line[MAX_STRING_CHARS - 1] = 'x';
	line[MAX_STRING_CHARS] = 0;
	expand_line(line, out, sizeof(out));
	T_EQ_STR(out, "");
	Com_sprintf(msg, sizeof(msg), "Line exceeded %i chars, discarded.",
			MAX_STRING_CHARS);
	T_CONSOLE_HAS(msg);

	/* "$t_mx_long" is 10 characters and adds 20: a line of
	   MAX_STRING_CHARS - 21 grows to MAX_STRING_CHARS - 1, one byte
	   longer to MAX_STRING_CHARS. */
	memset(line, 'x', MAX_STRING_CHARS - 21 - 11);
	strcpy(line + MAX_STRING_CHARS - 21 - 11, " $t_mx_long");
	T_EQ_INT(strlen(line), MAX_STRING_CHARS - 21);
	t_console_reset();
	expand_line(line, out, sizeof(out));
	T_CHECK(Cmd_Argc() == 2);
	T_EQ_STR(t_console(), "");
	memmove(line + 1, line, strlen(line) + 1);
	line[0] = 'x';
	expand_line(line, out, sizeof(out));
	T_EQ_STR(out, "");
	Com_sprintf(msg, sizeof(msg), "Expanded line exceeded %i chars, discarded.",
			MAX_STRING_CHARS);
	T_CONSOLE_HAS(msg);
}

TEST(cmd_tokenize_and_buffer)
{
	trace.len = 0;
	Cmd_AddCommand("t_record", t_record_f);
	T_CHECK(Cmd_Exists("t_record"));

	Cvar_Set("t_macro", "expanded");
	run("t_record one two;t_record \"quoted ; semicolon\" three\n"
		"T_RECORD  spaced   out  \n"
		"t_record $t_macro \"$t_macro\" pre$t_macro\n"
		"t_record // comment\n"
		"t_record \"unmatched\n");
	T_CONSOLE_HAS("Line has unmatched quote, discarded.");
	t_text_printf(&trace, "--- insert vs. add\n");
	Cbuf_AddText("t_record added\n");
	Cbuf_InsertText("t_record inserted\n");
	Cbuf_Execute();
	t_text_printf(&trace, "--- exec now\n");
	Cbuf_ExecuteText(EXEC_NOW, "t_record now");
	Cbuf_ExecuteText(EXEC_APPEND, "t_record appended\n");
	Cbuf_Execute();

	Cmd_RemoveCommand("t_record");
	T_CHECK(!Cmd_Exists("t_record"));

	t_pin("cmd-tokenize", trace.data);
	t_text_free(&trace);
}

TEST(cmd_alias)
{
	T_EQ_STR(run("alias t_greet \"echo hi; echo there\"\nt_greet\n"), "hi \nthere \n");

	/* Redefining replaces; aliases may call aliases. */
	T_EQ_STR(run("alias t_greet echo again\nalias t_outer t_greet\nt_outer\n"), "again \n");

	/* A self-recursive alias is stopped (FIX507, test_cbuf_runaway.c),
	   and 16 of them that end by themselves are not. */
	T_EQ_STR(run("alias t_loop t_loop\nt_loop\n"),
		"Stopped at \"t_loop\": too much text started by other text in one frame. "
		"What it queued is dropped. A loop needs a \"wait\".\n");

	{
		char def[64];
		int k;

		for (k = 1; k <= 16; k++)
		{
			Com_sprintf(def, sizeof(def), (k < 16) ? "alias t_c%d t_c%d\n" : "alias t_c%d echo reached\n", k, k + 1);
			run(def);
		}

		T_EQ_STR(run("t_c1\n"), "reached \n");
	}

	/* vstr runs a cvar's value as a command. */
	Cvar_Set("t_script", "echo from vstr");
	T_EQ_STR(run("vstr t_script\n"), "from vstr \n");
}

TEST(cmd_wait)
{
	int start;

	/* "wait" stops the buffer until more than 16 ms of wall-clock time
	   (Sys_Milliseconds) have passed; Cbuf_Execute compares against the
	   time "wait" ran. No public function sets that clock or the wait
	   mark, so this test depends on real time, and is written so that it
	   cannot flake: the "still waiting" check is made only when the
	   second Cbuf_Execute provably came within 16 ms of the "wait" (the
	   wait ran at or after start), and the release follows a sleep
	   longer than the interval (usleep sleeps at least that long). */
	Sys_Milliseconds();
	usleep(2000);

	t_console_reset();
	start = Sys_Milliseconds();
	Cbuf_AddText("echo before; wait; echo after\n");
	Cbuf_Execute();
	T_EQ_STR(t_console(), "before \n");
	Cbuf_Execute();

	if (Sys_Milliseconds() - start <= 16)
	{
		T_EQ_STR(t_console(), "before \n");
	}

	usleep(40 * 1000);
	Cbuf_Execute();
	T_EQ_STR(t_console(), "before \nafter \n");
}

TEST(cbuf_overflow_and_long_lines)
{
	static char big[40000];

	/* Text that does not fit the 32 KiB buffer is dropped whole. */
	memset(big, 'x', sizeof(big) - 1);
	big[sizeof(big) - 1] = '\0';
	t_console_reset();
	Cbuf_AddText(big);
	T_CONSOLE_HAS("No room in the command buffer, not run: xxx");
	T_EQ_STR(run(""), "");

	/* A macro expansion that grows past MAX_STRING_CHARS is discarded. */
	memset(big, 'y', 1100);
	big[1100] = '\0';
	Cvar_Set("t_long", big);
	run("echo $t_long $t_long\n");
	T_CONSOLE_HAS("Expanded line exceeded");
}

/* FIX165: every line Cvar_WriteVariables writes, run again through the
   command buffer, sets exactly one cvar, with the same name and value.
   The tokenizer has no escape, the name is written unquoted, and the
   buffer splits at ';' and newlines, expands '$' and skips "//". */
static char fix165_buf[8192];

static void
fix165_write(void)
{
	char path[512];
	FILE *f;
	size_t n;

	snprintf(path, sizeof(path), "%s/cvarwrite.cfg", t_tmpdir());
	unlink(path);
	t_console_reset();
	Cvar_WriteVariables(path);

	f = fopen(path, "r");
	T_REQUIRE(f != NULL);
	n = fread(fix165_buf, 1, sizeof(fix165_buf) - 1, f);
	fix165_buf[n] = '\0';
	fclose(f);
	unlink(path);
}

/* The line is 8 bytes more than name and value: 1023 for t_w_len,
   1024 for t_w_lenx. */
#define V100 "0123456789012345678901234567890123456789" \
	"0123456789012345678901234567890123456789" \
	"01234567890123456789"
#define V1000 V100 V100 V100 V100 V100 V100 V100 V100 V100 V100
#define LONGV V1000 "01234567"

static int
fix165_count(void)
{
	const cvar_t *v;
	int n = 0;

	for (v = cvar_vars; v; v = v->next)
	{
		n++;
	}

	return n;
}

TEST(cvar_write_refuses_unsafe_values)
{
	static const struct
	{
		const char *name;
		const char *value;
		qboolean ok;
	} cases[] = {
		{"t_w_ok", "fine", true},
		{"t_w_semi", "a;b", true},
		{"t_w_dollar_v", "$t_w_ok", true},
		{"t_w_slash_v", "a//b", true},
		{"t_w_quote", "a\"b;t_w_inj\"c", false},
		{"t_w_nl", "x\nquit", false},
		{"t_w_cr", "x\rquit", false},
		{"t_n;set t_n_inj pwned;set t_n_end", "1", false},
		{"t_w_sp ace", "1", false},
		{"t_w_tab\tx", "1", false},
		{"t_w_nlname\nset t_n_inj2 1", "1", false},
		{"t_w_crname\rx", "1", false},
		{"t_w_qname\"x", "1", false},
		{"t_w_$t_w_ok", "1", false},
		{"t_w_//x", "1", false},
		{"//t_w_comment", "1", false},
		{"t_w_hi\xc3\xa9", "1", false},
		{"t_w_del\x7f", "1", false},
		{"t_w_semi;set_t_n_inj3", "1", false},
		{"t_w_len", LONGV, true},
		{"t_w_lenx", LONGV, false},
	};
	char *line;
	char *next;
	int i, nlines, before, after;

	/* The hostile unquoted word is reachable through the buffer. */
	run("set t_w_word a\"b;t_w_inj\"c a\n");
	T_EQ_STR(Cvar_VariableString("t_w_word"), "a\"b;t_w_inj\"c");

	/* A lone quote is not: the buffer discards the line. */
	run("set t_w_lone a\"b;t_w_inj a\n");
	T_CONSOLE_HAS("unmatched quote");
	T_EQ_STR(Cvar_VariableString("t_w_lone"), "");

	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		Cvar_FullSet(cases[i].name, cases[i].value, CVAR_ARCHIVE);
	}

	fix165_write();
	T_CONSOLE_HAS("t_n;set t_n_inj");
	T_CHECK(strstr(fix165_buf, "t_w_word") == NULL);
	T_CHECK(strstr(fix165_buf, "t_w_semi;") == NULL);
	T_CHECK(strstr(fix165_buf, "t_w_lenx") == NULL);

	/* Overwrite every safe cvar, run each written line back, and
	   count: one set per line, the original value restored. */
	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		if (cases[i].ok)
		{
			Cvar_FullSet(cases[i].name, "CHANGED", CVAR_ARCHIVE);
		}
	}

	nlines = 0;
	before = fix165_count();

	for (line = fix165_buf; *line; line = next)
	{
		char *nl = strchr(line, '\n');

		T_REQUIRE(nl != NULL);
		*nl = '\0';
		next = nl + 1;

		/* Every written line is run, none skipped. */
		nlines++;
		Cbuf_AddText(line);
		Cbuf_AddText("\n");
		Cbuf_Execute();
	}

	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		if (cases[i].ok)
		{
			T_EQ_STR(Cvar_VariableString(cases[i].name), cases[i].value);
		}
	}

	/* No line created a cvar. */
	after = fix165_count();
	T_EQ_INT(after, before);
	T_CHECK(nlines >= 5);
	T_EQ_STR(Cvar_VariableString("t_n_inj"), "");
	T_EQ_STR(Cvar_VariableString("t_n_end"), "");
	T_EQ_STR(Cvar_VariableString("t_n_inj2"), "");
	T_EQ_STR(Cvar_VariableString("t_w_inj"), "");
	T_EQ_STR(Cvar_VariableString("t_w_ok"), "fine");
}

extern char retval[256]; /* cmdparser.c: what Tab returns */

/* What Tab makes of two cvars whose names share n characters. */
static void
complete_shared(int n)
{
	char name[320], typed[16];
	const char *got;

	Com_sprintf(typed, sizeof(typed), "t_451_%d_", n);
	memset(name, 'x', sizeof(name));
	memcpy(name, typed, strlen(typed));
	strcpy(name + n, "a");
	Cvar_Get(name, "", 0);
	strcpy(name + n, "b");
	Cvar_Get(name, "", 0);

	got = Cmd_CompleteCommand(typed);

	if ((got != retval) || !memchr(retval, 0, sizeof(retval)))
	{
		t_fail(__FILE__, __LINE__, "%d shared characters: no end in the buffer", n);
		return;
	}

	T_EQ_INT((int)strlen(got), (n < 255) ? n : 255);
	T_CHECK(!strncmp(got, name, strlen(got)));
}

static void
complete_child(void *arg)
{
	static const char *const maps[] = {"a", "b"};
	char name[256];
	int i;

	complete_shared(20);
	complete_shared(254);
	complete_shared(255);
	complete_shared(256);
	complete_shared(302);

	/* an alias and a cvar of one name, and a name that begins another */
	run("alias t_451one x\nset t_451one 1\nset t_451two 1\nset t_451twofold 1\n");
	T_EQ_STR(Cmd_CompleteCommand("t_451o"), "t_451one");
	T_EQ_STR(Cmd_CompleteCommand("t_451t"), "t_451two");
	run("set t_451twx 1\n");
	T_EQ_STR(Cmd_CompleteCommand("t_451t"), "t_451tw");

	/* map names: a file name has at most 255 characters, .bsp included */
	memset(name, 'x', sizeof(name));

	for (i = 0; i < 2; i++)
	{
		memcpy(name, "t_451", 5);
		strcpy(name + 250, maps[i]);
		t_write_file(va("data/baseq2/maps/%s.bsp", name), "", 0);
	}

	name[250] = '\0';
	T_EQ_STR(Cmd_CompleteMapCommand("t_451"), name);

	for (i = 0; i < 2; i++)
	{
		T_EQ_INT(remove(va("%s/data/baseq2/maps/%s%s.bsp", t_tmpdir(), name, maps[i])), 0);
	}
}

/* Tab's text has an end inside its buffer, however much the names share
   (FIX451): the names of cvars, which a server can create, have no bound.
   Red before: no end from 256 shared characters up, and, under ASAN=1, a
   read past an alias and a cvar of one name. The map names are green
   before, by design: no name that is offered reaches the end of the buffer.
   Mutants: the bound at sizeof(retval), the bound removed, the stop at the
   first name's end removed (ASAN=1), the last name not compared or taken
   for the second. */
TEST(cmd_complete_text_has_an_end)
{
	char out[8192];

	T_EQ_INT(t_expect_exit(complete_child, NULL, out, sizeof(out)), 0);
}

/* FIX549: with nothing lent "inc" counts from the number in force, also where the engine has limited that and not the text */
TEST(cvar_inc_counts_from_the_number_in_force)
{
	cvar_t *v = Cvar_Get("t_incnumber", "5", 0);

	v->value = 3;
	Cbuf_AddText("inc t_incnumber\n");
	Cbuf_Execute();
	T_EQ_STR(v->string, "4.000000");
}
