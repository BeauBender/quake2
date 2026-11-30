/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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


/* A command with no time elapsed, fire held, goes out with the view angles */
TEST(cl_cmd_with_no_time_carries_view_angles)
{
	stub_client_cvars();
	memset(&cl, 0, sizeof(cl));
	memset(&cls, 0, sizeof(cls));
	cls.state = ca_disconnected;
	cls.netchan.outgoing_sequence = 13;

	cl.viewangles[PITCH] = 12.0f;
	cl.viewangles[YAW] = 200.0f;
	cl.viewangles[ROLL] = 0.0f;

	/* no time elapsed since the last call */
	CL_RefreshCmd();
	CL_RefreshCmd();
	CL_SendCmd();

	T_CHECK(cl.cmd.msec == 0);
	T_CHECK(cl.cmd.angles[PITCH] == (short)ANGLE2SHORT(12.0f));
	T_CHECK(cl.cmd.angles[YAW] == (short)ANGLE2SHORT(200.0f));
	T_CHECK(cl.cmd.angles[ROLL] == (short)ANGLE2SHORT(0.0f));
}
