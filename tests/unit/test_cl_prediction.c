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
 * The predicted view angles of CL_PredictMovement
 * (src/client/cl_prediction.c) when no command of the client has a time
 * (FIX232). A command gets its time in CL_RefreshCmd, which returns before
 * it when the wall clock has not moved a millisecond since the last call,
 * as it does under fixedtime on a fast host. Then Pmove never runs, and the
 * angles that the prediction published were the zeroed pmove_t's: the drawn
 * view snapped to yaw 0 until a command with a time came.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

#define SPAWN_YAW 135.0f

/* A client at its spawn: the server's yaw 135 comes as delta_angles, the
   client's own angles are zero, one command sent and one in progress, the
   server has acknowledged none after them. */
static void
spawn_with_cmd_msec(int sent_msec)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_active;
	cl_predict->value = 1;
	cl_paused->value = 0;

	cl.frame.valid = true;
	cl.frame.playerstate.pmove.pm_type = PM_NORMAL;
	cl.frame.playerstate.pmove.delta_angles[YAW] = ANGLE2SHORT(SPAWN_YAW);

	cls.netchan.incoming_acknowledged = 11;
	cls.netchan.outgoing_sequence = 13;
	cl.cmds[12 & (CMD_BACKUP - 1)].msec = sent_msec; /* the one sent */
	cl.cmds[13 & (CMD_BACKUP - 1)].msec = 0; /* the one in progress */
}

/* No command has a time: the view keeps the server's yaw, not zero. */
TEST(cl_predict_angles_with_no_timed_cmd)
{
	spawn_with_cmd_msec(0);
	CL_PredictMovement();
	T_CHECK(fabsf((cl.predicted_angles[YAW]) - (SPAWN_YAW)) < 0.01f);
	T_CHECK(fabsf((cl.predicted_angles[PITCH]) - (0.0f)) < 0.01f);
}

/* A timed command runs Pmove, which gives the same angles: unchanged. */
TEST(cl_predict_angles_with_a_timed_cmd)
{
	spawn_with_cmd_msec(16);
	CL_PredictMovement();
	T_CHECK(fabsf((cl.predicted_angles[YAW]) - (SPAWN_YAW)) < 0.01f);
	T_CHECK(fabsf((cl.predicted_angles[PITCH]) - (0.0f)) < 0.01f);
}

/* The client's own turn is added to the server's yaw when no command has a
   time, as the commands that Pmove runs would add it. */
TEST(cl_predict_angles_with_no_timed_cmd_adds_the_client_turn)
{
	spawn_with_cmd_msec(0);
	cl.viewangles[YAW] = 10.0f;
	CL_PredictMovement();
	T_CHECK(fabsf((cl.predicted_angles[YAW]) - (SPAWN_YAW + 10.0f)) < 0.01f);
}
