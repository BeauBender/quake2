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
 * The runner itself (tests/unit/main.c): the parts of t_expect_exit that
 * a gate depends on and no engine test exercises.
 *
 * =======================================================================
 */

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test.h"

static void
hang_forever(void *arg)
{
	(void)arg;

	for (;;)
	{
		pause();
	}
}

static void
exit_with(void *arg)
{
	exit(*(int *)arg);
}

static void
die_by_abort(void *arg)
{
	(void)arg;

	abort();
}

TEST(runner_expect_exit)
{
	char out[256];
	unsigned saved = t_child_timeout;
	int code = 7;

	/* The child's exit status comes back as is. */
	T_EQ_INT(t_expect_exit(exit_with, &code, out, sizeof(out)), 7);

	/* A child that never ends is killed after t_child_timeout seconds
	   instead of hanging the suite. */
	t_child_timeout = 1;
	T_EQ_INT(t_expect_exit(hang_forever, NULL, out, sizeof(out)), T_EXIT_TIMEOUT);
	t_child_timeout = saved;
}

TEST(runner_expect_exit_signalled)
{
	char out[512];
	int before = t_failures();
	int ret = t_expect_exit(die_by_abort, NULL, out, sizeof(out));
	int added = t_failures() - before;

	/* Put the count back first: the failure below is the expected one.
	   A green run's log therefore shows one FAIL line for this test. */
	t_set_failures(before);

	/* A child killed by a signal returns -1 and fails the calling test
	   once, with the signal in the message. */
	T_EQ_INT(ret, -1);
	T_EQ_INT(added, 1);
	T_CHECK(strstr(out, "died by a signal") != NULL);
}

/* Each test starts with net_message as SV_Init sets it up, whatever an
   earlier test pointed it at (FIX447): with the 64 bytes test_download.c
   leaves there, the final message of a server that ends in an error did not
   fit, and Com_Error ended the engine with "recursive error after". Red
   before in the whole suite, and in any selection where a test before it
   leaves a buffer of its own there. Mutant: the SZ_Init in the runner's
   loop removed. */
TEST(runner_starts_with_the_engines_net_message)
{
	T_CHECK(net_message.data == net_message_buffer);
	T_EQ_INT(net_message.maxsize, MAX_MSGLEN);
	T_EQ_INT(net_message.cursize, 0);
}

/* Tests make files and directories beside the binary (<bindir>/<mod>),
   so two runs of one build would meet there (FIX460). */
TEST(runner_binary_dir_is_its_own)
{
	T_CHECK(!strncmp(Sys_GetBinaryDir(), t_tmpdir(), strlen(t_tmpdir())));
}

/* The other tests get the stand-in above, so this one asks the real
   function: the running binary is in the directory it returns. */
TEST(runner_real_binary_dir_holds_the_binary)
{
	const char *own = sys_test_binary_dir;
	char path[MAX_OSPATH];
	FILE *f;

	sys_test_binary_dir = NULL;
	snprintf(path, sizeof(path), "%syq2test", Sys_GetBinaryDir());
	sys_test_binary_dir = own;
	f = fopen(path, "rb");
	T_REQUIRE(f != NULL);
	T_CHECK(fgetc(f) != EOF); /* the stand-in is empty */
	fclose(f);
}

/* as a test's own helper does after a command line, then an error */
static void
drop_after_a_rearm(void *arg)
{
	(void)arg;

	t_rearm_abortframe();
	Com_Error(ERR_DROP, "made to drop");
}

static void
require_fails(void *arg)
{
	(void)arg;

	T_REQUIRE(!"made to fail");
}

/* A child that fails ends there: it never goes back into the runner, where
   it would run the rest of the suite over the parent's scratch directory
   and leave that for the parent's tests (FIX468). Red before: each child
   says "not ok" for this test, as the runner does, and runs the tests after
   it. */
TEST(runner_failed_child_ends_there)
{
	static char out[1 << 16];
	int before = t_failures();
	int dropped, drop_added, drop_back, required, require_added, require_back;

	dropped = t_expect_exit(drop_after_a_rearm, NULL, out, sizeof(out));
	drop_added = t_failures() - before;
	drop_back = strstr(out, "not ok ") != NULL;
	required = t_expect_exit(require_fails, NULL, out, sizeof(out));
	require_added = t_failures() - before - drop_added;
	require_back = strstr(out, "not ok ") != NULL;

	/* the failure of the second child is the expected one */
	t_set_failures(before);

	T_EQ_INT(dropped, 3);
	T_EQ_INT(drop_added, 0);
	T_EQ_INT(drop_back, 0);
	T_EQ_INT(required, 1);
	T_EQ_INT(require_added, 1);
	T_EQ_INT(require_back, 0);
}
