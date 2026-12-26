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
 * A restart of the sound while music plays (TASK379): "snd_restart" closes
 * the music's file, and the track that is asked for again may not open. This
 * file includes ogg.c whole, with its decoder; the stubs of the client have
 * the same names, so the ones here are its own (TEST_PRIVATE in the Makefile).
 *
 * =======================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/sound/ogg.c"

typedef struct
{
	const char *what;
	int track;	/* what played: a number of the list, or 0 for a file by its name */
	qboolean broken;	/* the list has a file for it, which is no music */
	sndstarted_t sound;	/* whether the sound started again */
} og_case_t;

static const og_case_t og_cases[] = {
	{ "the track's file is gone", 7, false, SS_SDL },
	{ "the track's file is no music", 7, true, SS_SDL },
	{ "a file played by its name", 0, false, SS_SDL },
	{ "the sound does not start again", 7, false, SS_NOT },
};

/* CL_Snd_Restart_f, with what S_Shutdown and S_Init do for the music */
static void
OgRestart(void *arg)
{
	const og_case_t *c = arg;

	stub_client_cvars();
	sound_started = SS_SDL;
	OGG_Init();

	/* a track plays: its file is open, and was read up to here */
	ogg_file = calloc(1, sizeof(*ogg_file));
	T_REQUIRE(ogg_file != NULL);
	ogg_curfile = c->track;
	ogg_numsamples = 4711;
	ogg_status = PLAY;

	OGG_SaveState();
	OGG_Shutdown();
	sound_started = c->sound;

	if (sound_started != SS_NOT)
	{
		OGG_Init();
	}

	if (c->broken)
	{
		char path[512];
		FILE *f;

		snprintf(path, sizeof(path), "%s/broken.ogg", t_tmpdir());
		f = fopen(path, "wb");
		T_REQUIRE(f != NULL);
		fputs("no music", f);
		fclose(f);
		ogg_tracks[c->track] = strdup(path);
		ogg_maxfileindex = c->track;
	}

	OGG_RecoverState();
	T_EQ_INT(OGG_Status(), STOP);
}

/* no track opens after the restart: there is no music, and the engine goes on. Before, the place in the music was looked
   for in the file that the restart had closed, or in none */
TEST(ogg_a_sound_restart_without_the_musics_file)
{
	static char out[65536];

	for (size_t i = 0; i < ARRLEN(og_cases); i++)
	{
		og_case_t c = og_cases[i];
		const int status = t_expect_exit(OgRestart, &c, out, sizeof(out));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "%s: status %d: %.1500s", c.what, status, out);
		}
	}
}
