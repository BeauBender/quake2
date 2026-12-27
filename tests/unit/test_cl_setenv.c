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
 * The setenv console command keeps what it sets (FIX405).
 *
 * putenv(3) keeps the pointer it is given, so a command that passed a
 * stack buffer left the environment pointing into a dead frame. The
 * value must survive the stack being reused, and the printed lines
 * stay as they were.
 *
 * =======================================================================
 */

#include "test.h"
#include "stub_client.h"

#define VAR "YQ2TEST_FIX405"

/* Reuses the stack below the caller's frame. */
static __attribute__((noinline)) int
clobber_stack(int depth)
{
	volatile char big[8192];

	memset((void *)big, 'X', sizeof(big));

	if (depth > 0)
	{
		return clobber_stack(depth - 1) + big[depth];
	}

	return big[100];
}

TEST(cl_setenv_value_survives_stack_reuse)
{
	stub_client_setenv();
	unsetenv(VAR);

	Cmd_ExecuteString("setenv " VAR " value");
	T_CHECK(clobber_stack(8) != 0);

	T_CHECK(getenv(VAR) != NULL);

	if (getenv(VAR))
	{
		T_EQ_STR(getenv(VAR), "value ");
	}

	unsetenv(VAR);
}

TEST(cl_setenv_one_argument_prints)
{
	stub_client_setenv();
	unsetenv(VAR);

	t_console_reset();
	Cmd_ExecuteString("setenv " VAR);
	T_CONSOLE_HAS(VAR " undefined\n");

	setenv(VAR, "abc", 1);
	t_console_reset();
	Cmd_ExecuteString("setenv " VAR);
	T_CONSOLE_HAS(VAR "=abc\n");

	unsetenv(VAR);
}

/* A server's line may not set the environment (FIX414): the lazy readers
   (MGL_READBACK_DUMP and the like) take the value at their own time. */
TEST(cl_setenv_refused_from_server_text)
{
	stub_client_setenv();
	setenv(VAR, "before", 1);

	t_console_reset();
	Cbuf_AddServerText("setenv " VAR " server\n");
	Cbuf_Execute();

	T_CONSOLE_HAS("setenv: refused from a server's or a demo's text\n");
	T_CHECK(getenv(VAR) != NULL);

	if (getenv(VAR))
	{
		T_EQ_STR(getenv(VAR), "before");
	}

	/* the player's own line still sets it */
	Cbuf_AddText("setenv " VAR " player\n");
	Cbuf_Execute();
	T_CHECK(getenv(VAR) != NULL);

	if (getenv(VAR))
	{
		T_EQ_STR(getenv(VAR), "player ");
	}

	unsetenv(VAR);
}
