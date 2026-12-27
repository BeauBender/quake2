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
 * The upscale_textures run across frames (src/client/cl_upscale_run.c,
 * TASK331) with a stand-in: each file takes a set time on a clock the
 * test moves, and says an outcome the test sets.
 *
 * =======================================================================
 */

#include <setjmp.h>

#include "test.h"
#include "../../src/client/header/client.h"
#include "../../src/client/header/upscale.h"

typedef struct
{
	int clock;	/* milliseconds */
	int cost;	/* what one file takes */
	int files;	/* files done */
	int ends;	/* end calls */
	int cancel_at;	/* the file during which the run is cancelled, or -1 */
	int jump_at;	/* the file that longjmps out, as Com_Error does, or -1 */
	upscale_outcome_t outcome;
	upscale_run_t *run;
} urs_t;

static jmp_buf urs_jmp;

static upscale_outcome_t
urs_one(void *ctx, int i, size_t *bytes)
{
	urs_t *s = ctx;

	s->clock += s->cost;
	s->files++;

	if (i == s->jump_at)
	{
		longjmp(urs_jmp, 1);
	}

	if (i == s->cancel_at)
	{
		CL_UpscaleRunEnd(s->run, UPSCALE_END_CANCELLED);
	}

	*bytes = 10;

	return s->outcome;
}

static void
urs_end(void *ctx)
{
	((urs_t *)ctx)->ends++;
}

static int
urs_clock(void *ctx)
{
	return ((urs_t *)ctx)->clock;
}

static upscale_world_t urs_world;
static int urs_force;	/* the force of the runs urs_start starts */

/* a run of total files, each taking cost ms */
static void
urs_start(upscale_run_t *run, urs_t *s, int total, int cost,
		upscale_backend_t backend)
{
	upscale_run_calls_t calls = { urs_one, urs_end, urs_clock, NULL };
	upscale_count_t n;

	memset(run, 0, sizeof(*run));
	memset(s, 0, sizeof(*s));
	memset(&n, 0, sizeof(n));
	memset(&urs_world, 0, sizeof(urs_world));
	Q_strlcpy(urs_world.gamedir, "/q2/baseq2", sizeof(urs_world.gamedir));
	s->clock = 1000;
	s->cost = cost;
	s->cancel_at = -1;
	s->jump_at = -1;
	s->outcome = UPSCALE_WRITTEN;
	s->run = run;
	calls.ctx = s;
	T_EQ_INT(CL_UpscaleRunStart(run, &calls, total, &n, 2, backend,
		urs_force, &urs_world), 1);
}

static void
urs_step(upscale_run_t *run)
{
	CL_UpscaleRunStep(run, &urs_world, UPSCALE_STEP_MS);
}

/* 5 ms a file: three a step (15 ms is past 12), so 10 files take 4 steps */
TEST(upscale_run_progress_counts)
{
	upscale_run_t run;
	urs_t s;
	char text[512];

	urs_start(&run, &s, 10, 5, UPSCALE_SCALE2X);
	CL_UpscaleRunProgress(&run, s.clock, text, sizeof(text));
	T_EQ_STR(text, "upscaling textures: 0 of 10 (0%)\n"
		"0 written, 0 skipped, 0 refused, 0 failed\n"
		"2x with scale2x, time left not known yet; upscale_cancel stops it\n");

	urs_step(&run);
	T_EQ_INT(run.pos, 3);
	T_EQ_INT(run.state, UPSCALE_RUN_RUNNING);
	CL_UpscaleRunProgress(&run, s.clock, text, sizeof(text));
	T_EQ_STR(text, "upscaling textures: 3 of 10 (30%)\n"
		"3 written, 0 skipped, 0 refused, 0 failed\n"
		"2x with scale2x, about 1s left; upscale_cancel stops it\n");

	/* 60 s for 3 files: 140 s for the other 7 */
	CL_UpscaleRunProgress(&run, run.started + 60000, text, sizeof(text));
	T_CHECK(strstr(text, "about 3 min left") != NULL);

	s.outcome = UPSCALE_SKIPPED;
	urs_step(&run);
	urs_step(&run);
	T_EQ_INT(run.pos, 9);
	T_EQ_INT(run.n.written, 3);
	T_EQ_INT(run.n.skipped, 6);
	T_EQ_INT(run.n.bytes, 30);
	urs_step(&run);
	T_EQ_INT(run.pos, 10);
	T_EQ_INT(run.state, UPSCALE_RUN_ENDED);
	T_EQ_INT(run.how, UPSCALE_END_DONE);
	T_EQ_INT(s.files, 10);
	T_EQ_INT(s.ends, 1);
	CL_UpscaleRunProgress(&run, s.clock, text, sizeof(text));
	T_EQ_STR(text, "");

	/* an ended run steps no more and ends no more */
	urs_step(&run);
	CL_UpscaleRunEnd(&run, UPSCALE_END_QUIT);
	T_EQ_INT(s.files, 10);
	T_EQ_INT(s.ends, 1);
	T_EQ_INT(run.how, UPSCALE_END_DONE);
}

/* files more files, one a step, each taking cost ms with this outcome */
static void
urs_files(upscale_run_t *run, urs_t *s, int files, upscale_outcome_t outcome,
		int cost)
{
	int i;

	s->outcome = outcome;
	s->cost = cost;

	for (i = 0; i < files; i++)
	{
		CL_UpscaleRunStep(run, &urs_world, 0);
	}
}

/* the progress lines at the run's clock say left as the time left */
static void
urs_left(const upscale_run_t *run, const urs_t *s, const char *left)
{
	char text[512];

	CL_UpscaleRunProgress(run, s->clock, text, sizeof(text));
	T_EQ_STR(text, va("upscaling textures: %d of %d (%d%%)\n"
		"%d written, %d skipped, %d refused, %d failed\n"
		"2x with vt, %s; upscale_cancel stops it\n",
		run->pos, run->total, run->pos * 100 / run->total, run->n.written,
		run->n.skipped, run->n.refused, run->n.failed, left));
}

/* the time left comes from the files that were not skipped (FIX527) */
TEST(upscale_run_time_left_skipped)
{
	upscale_run_t run;
	urs_t s;

	/* at the start: 100 there, then 10 made in 10 s, 90 more to
	   make: 90 s, which the line says in whole minutes, rounded up */
	urs_start(&run, &s, 200, 0, UPSCALE_VT);
	urs_files(&run, &s, 1, UPSCALE_SKIPPED, 0);
	urs_left(&run, &s, "time left not known yet");
	urs_files(&run, &s, 99, UPSCALE_SKIPPED, 0);
	urs_left(&run, &s, "time left not known yet");
	urs_files(&run, &s, 10, UPSCALE_WRITTEN, 1000);
	urs_left(&run, &s, "about 2 min left");

	/* in the middle: a skipped file is one less to do, at the same
	   pace: 40 s for 40 */
	urs_files(&run, &s, 50, UPSCALE_SKIPPED, 0);
	urs_left(&run, &s, "about 40s left");

	/* at the end: the last files are there; the last one ends the run */
	urs_files(&run, &s, 39, UPSCALE_SKIPPED, 0);
	urs_left(&run, &s, "about 1s left");
	urs_files(&run, &s, 1, UPSCALE_SKIPPED, 0);
	T_EQ_INT(run.pos, 200);
	T_EQ_INT(run.how, UPSCALE_END_DONE);

	/* nothing to make: no time up to the last file, no division by zero */
	urs_start(&run, &s, 3, 0, UPSCALE_VT);
	urs_files(&run, &s, 2, UPSCALE_SKIPPED, 5);
	urs_left(&run, &s, "time left not known yet");
	urs_files(&run, &s, 1, UPSCALE_SKIPPED, 5);
	T_EQ_INT(run.n.skipped, 3);
	T_EQ_INT(run.state, UPSCALE_RUN_ENDED);

	/* nothing skipped: every file counts, a refused or failed one too */
	urs_start(&run, &s, 40, 0, UPSCALE_VT);
	urs_files(&run, &s, 8, UPSCALE_WRITTEN, 1000);
	urs_files(&run, &s, 1, UPSCALE_REFUSED, 1000);
	urs_files(&run, &s, 1, UPSCALE_FAILED, 1000);
	urs_left(&run, &s, "about 30s left");
}

/* a file slower than the budget: one a step, never none */
TEST(upscale_run_one_file_minimum)
{
	upscale_run_t run;
	urs_t s;

	urs_start(&run, &s, 3, 500, UPSCALE_SCALE2X);
	urs_step(&run);
	T_EQ_INT(s.files, 1);
	urs_step(&run);
	T_EQ_INT(s.files, 2);

	/* and a budget of 0 too */
	CL_UpscaleRunStep(&run, &urs_world, 0);
	T_EQ_INT(s.files, 3);
	T_EQ_INT(run.state, UPSCALE_RUN_ENDED);
	T_EQ_INT(s.ends, 1);

	/* no sources: the first step ends it, no file asked for */
	urs_start(&run, &s, 0, 1, UPSCALE_SCALE2X);
	T_EQ_INT(s.ends, 0);
	urs_step(&run);
	T_EQ_INT(s.files, 0);
	T_EQ_INT(run.how, UPSCALE_END_DONE);
	T_EQ_INT(s.ends, 1);
}

/* cancelled during file 1: it counts, file 2 is never asked for */
TEST(upscale_run_cancel_next_texture)
{
	upscale_run_t run;
	urs_t s;

	urs_start(&run, &s, 5, 1, UPSCALE_SCALE2X);
	s.cancel_at = 1;
	urs_step(&run);
	T_EQ_INT(s.files, 2);
	T_EQ_INT(run.pos, 2);
	T_EQ_INT(run.n.written, 2);
	T_EQ_INT(run.state, UPSCALE_RUN_ENDED);
	T_EQ_INT(run.how, UPSCALE_END_CANCELLED);
	T_EQ_INT(s.ends, 1);
	urs_step(&run);
	T_EQ_INT(s.files, 2);

	/* between steps, as upscale_cancel does it */
	urs_start(&run, &s, 5, 20, UPSCALE_SCALE2X);
	urs_step(&run);
	CL_UpscaleRunEnd(&run, UPSCALE_END_CANCELLED);
	urs_step(&run);
	T_EQ_INT(s.files, 1);
	T_EQ_INT(s.ends, 1);
	T_EQ_INT(run.how, UPSCALE_END_CANCELLED);
}

/* each leg of the world, changed alone, ends the run before a file */
TEST(upscale_run_world_ends)
{
	static const struct
	{
		int leg;
		upscale_end_t how;
	} legs[] = {
		{ 0, UPSCALE_END_GAMEDIR },
		{ 1, UPSCALE_END_DEMO },
		{ 2, UPSCALE_END_CONNECTED },
		{ 3, UPSCALE_END_MAP },
		{ 4, UPSCALE_END_MAP },
		{ 5, UPSCALE_END_MAP },
		{ 6, UPSCALE_END_MAP },
	};
	size_t i;

	for (i = 0; i < sizeof(legs) / sizeof(legs[0]); i++)
	{
		upscale_run_t run;
		upscale_world_t now;
		upscale_end_t how = UPSCALE_END_DONE;
		urs_t s;

		urs_start(&run, &s, 4, 1, UPSCALE_SCALE2X);
		now = urs_world;
		T_EQ_INT(CL_UpscaleRunWorld(&urs_world, &now, &how), 0);

		switch (legs[i].leg)
		{
			case 0: Q_strlcpy(now.gamedir, "/q2/mymod", sizeof(now.gamedir)); break;
			case 1: now.demo = 1; break;
			case 2: now.state = ca_connected; break;
			case 3: now.state = ca_connecting; break;
			case 4: now.server = 2; break;
			case 5: now.serverdata = 1; break;
			default: now.local = 1; break;
		}

		CL_UpscaleRunStep(&run, &now, UPSCALE_STEP_MS);
		T_EQ_INT(s.files, 0);
		T_EQ_INT(run.state, UPSCALE_RUN_ENDED);
		T_EQ_INT(run.how, legs[i].how);
		T_EQ_INT(s.ends, 1);
	}
}

/* a second start while one runs changes nothing */
TEST(upscale_run_second_start_refused)
{
	upscale_run_calls_t calls = { urs_one, urs_end, urs_clock, NULL };
	upscale_count_t n;
	upscale_run_t run;
	urs_t s, s2;

	urs_start(&run, &s, 4, 5, UPSCALE_METALFX);
	urs_step(&run);
	memset(&s2, 0, sizeof(s2));
	memset(&n, 0, sizeof(n));
	n.written = 99;
	calls.ctx = &s2;
	T_EQ_INT(CL_UpscaleRunStart(&run, &calls, 9, &n, 4, UPSCALE_VT, 0,
		&urs_world), 0);
	T_EQ_INT(run.total, 4);
	T_EQ_INT(run.pos, 3);
	T_EQ_INT(run.factor, 2);
	T_EQ_INT(run.backend, UPSCALE_METALFX);
	T_CHECK(run.calls.ctx == &s);

	/* an ended run may be started again */
	urs_step(&run);
	T_EQ_INT(s.ends, 1);
	T_EQ_INT(CL_UpscaleRunStart(&run, &calls, 9, &n, 4, UPSCALE_VT, 0,
		&urs_world), 1);
	T_EQ_INT(run.pos, 0);
	T_EQ_INT(run.n.written, 99);
	T_EQ_INT(s2.ends, 0);
}

/* the run does the same with each backend: it only names it */
TEST(upscale_run_backends_alike)
{
	upscale_backend_t b;

	for (b = UPSCALE_SCALE2X; b <= UPSCALE_VT; b++)
	{
		upscale_run_t run;
		urs_t s;
		char text[512];

		urs_start(&run, &s, 7, 4, b);
		urs_step(&run);
		T_EQ_INT(run.pos, 3);
		CL_UpscaleRunProgress(&run, s.clock, text, sizeof(text));
		T_CHECK(strstr(text, va("2x with %s,", CL_UpscaleBackendName(b))) != NULL);
		urs_step(&run);
		urs_step(&run);
		T_EQ_INT(run.how, UPSCALE_END_DONE);
		T_EQ_INT(run.n.written, 7);
		T_EQ_INT(s.files, 7);
		T_EQ_INT(s.ends, 1);
	}
}

TEST(upscale_run_end_text)
{
	upscale_run_t run;
	urs_t s;
	char text[MAX_OSPATH + 1024];

	urs_start(&run, &s, 2, 1, UPSCALE_SCALE2X);
	urs_step(&run);
	/* done: the summary alone, in the game directory of the start */
	Q_strlcpy(urs_world.gamedir, "/elsewhere", sizeof(urs_world.gamedir));
	CL_UpscaleRunEndText(&run, text, sizeof(text));
	T_EQ_STR(text, "upscale_textures: 2 written, 0 skipped, 0 refused, 0 failed, 20 bytes, 2x, in /q2/baseq2\n");

	urs_start(&run, &s, 5, 20, UPSCALE_METALFX);
	urs_step(&run);
	CL_UpscaleRunEnd(&run, UPSCALE_END_CANCELLED);
	CL_UpscaleRunEndText(&run, text, sizeof(text));
	T_EQ_STR(text, "upscale_textures: cancelled after 1 of 5; the command without force goes on from there\n"
		"upscale_textures: 1 written, 0 skipped, 0 refused, 0 failed, 10 bytes, 2x with metalfx, in /q2/baseq2\n");

	urs_start(&run, &s, 5, 20, UPSCALE_SCALE2X);
	CL_UpscaleRunEnd(&run, UPSCALE_END_VID_RESTART);
	CL_UpscaleRunEndText(&run, text, sizeof(text));
	T_CHECK(!strncmp(text, "upscale_textures: stopped by vid_restart after 0 of 5;", 54));

	/* a short buffer is cut, not overrun */
	CL_UpscaleRunEndText(&run, text, 8);
	T_EQ_STR(text, "upscale");

	/* with force: the files it did not reach still hold their old copies */
	urs_force = 1;
	urs_start(&run, &s, 5, 20, UPSCALE_METALFX);
	urs_force = 0;
	T_EQ_INT(run.force, 1);
	urs_step(&run);
	CL_UpscaleRunEnd(&run, UPSCALE_END_CANCELLED);
	CL_UpscaleRunEndText(&run, text, sizeof(text));
	T_EQ_STR(text, "upscale_textures: cancelled after 1 of 5; the files it did not reach keep their earlier copies, and upscale_textures 2 metalfx force writes them all again\n"
		"upscale_textures: 1 written, 0 skipped, 0 refused, 0 failed, 10 bytes, 2x with metalfx, in /q2/baseq2\n");
}

/* a file cut short by an error (a Com_Error longjmp) ends the run at the
   next step, as an error; the file is not tried again */
TEST(upscale_run_error_ends)
{
	/* static: what a longjmp leaves of a changed local is not defined */
	static upscale_run_t run;
	static urs_t s;
	char text[MAX_OSPATH + 1024];

	urs_start(&run, &s, 5, 1, UPSCALE_SCALE2X);
	s.jump_at = 1;

	if (!setjmp(urs_jmp))
	{
		urs_step(&run);
	}

	T_EQ_INT(s.files, 2);
	T_EQ_INT(run.pos, 1);
	T_EQ_INT(run.state, UPSCALE_RUN_RUNNING);
	T_EQ_INT(s.ends, 0);

	if (!setjmp(urs_jmp))
	{
		urs_step(&run);
	}

	T_EQ_INT(s.files, 2);
	T_EQ_INT(run.state, UPSCALE_RUN_ENDED);
	T_EQ_INT(run.how, UPSCALE_END_ERROR);
	T_EQ_INT(s.ends, 1);
	CL_UpscaleRunEndText(&run, text, sizeof(text));
	T_CHECK(!strncmp(text, "upscale_textures: stopped by an error after 1 of 5; the command without force goes on from there\n", 97));
}
