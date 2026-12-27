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
 * The angles of a sent command (FIX236). CL_RefreshCmd returns before it
 * writes the angles when the wall clock has not moved a millisecond, and
 * CL_SendCmd still sends that command with its buttons. The server then
 * aimed it at yaw 0 plus delta_angles.
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/header/client.h"
#include "stub_client.h"

extern int sys_frame_time;

/* The cvars CL_BaseMove and CL_RefreshCmd read */
static void
input_test_init(void)
{
	stub_client_cvars();
	cl_upspeed = Cvar_Get("cl_upspeed", "200", 0);
	cl_forwardspeed = Cvar_Get("cl_forwardspeed", "200", 0);
	cl_sidespeed = Cvar_Get("cl_sidespeed", "200", 0);
	cl_yawspeed = Cvar_Get("cl_yawspeed", "140", 0);
	cl_pitchspeed = Cvar_Get("cl_pitchspeed", "150", 0);
	cl_run = Cvar_Get("cl_run", "0", 0);
	cl_anglespeedkey = Cvar_Get("cl_anglespeedkey", "1.5", 0);
	CL_InitInput();
}


/* A command with no time elapsed, fire held, goes out with the view angles */
TEST(cl_cmd_with_no_time_carries_view_angles)
{
	input_test_init();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_disconnected;
	cls.netchan.outgoing_sequence = 12;

	cl.viewangles[PITCH] = 12.0f;
	cl.viewangles[YAW] = 200.0f;
	cl.viewangles[ROLL] = 0.0f;

	/* sync the file's last-frame time to sys_frame_time, whatever ran
	   before, so that the next call sees no time elapsed; the sync call
	   writes slot 12, so the untimed one sees a zeroed slot, as it does
	   after a real send */
	sys_frame_time += 1000;
	CL_RefreshCmd();	/* the last timed command, before the send */
	cls.netchan.outgoing_sequence = 13;	/* the send moved to a zeroed slot */
	CL_RefreshCmd();	/* the same millisecond: returns early */
	CL_SendCmd();

	T_CHECK(cl.cmd.msec == 0);
	T_CHECK(cl.cmd.angles[PITCH] == (short)ANGLE2SHORT(12.0f));
	T_CHECK(cl.cmd.angles[YAW] == (short)ANGLE2SHORT(200.0f));
	T_CHECK(cl.cmd.angles[ROLL] == (short)ANGLE2SHORT(0.0f));
}


/* A render-only frame: CL_RefreshCmd runs, CL_SendCmd does not, and the
   prediction reads that command, so it must already hold the view angles */
TEST(cl_cmd_between_sends_carries_view_angles)
{
	usercmd_t *c;

	input_test_init();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_active;
	cls.netchan.outgoing_sequence = 13;
	cls.nframetime = 0.016f;
	cl.viewangles[PITCH] = 12.0f;
	cl.viewangles[YAW] = 200.0f;
	sys_frame_time += 1000;
	CL_RefreshCmd();	/* a render frame, no packet frame */
	c = &cl.cmds[13 & (CMD_BACKUP - 1)];
	T_CHECK(c->msec > 0);
	T_CHECK(c->angles[PITCH] == (short)ANGLE2SHORT(12.0f));
	T_CHECK(c->angles[YAW] == (short)ANGLE2SHORT(200.0f));
}
