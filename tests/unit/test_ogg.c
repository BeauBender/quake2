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
 * Music with no track to go on with (TASK379): "snd_restart" closes the
 * music's file, and the track that is asked for again may not open; and a
 * track ends, or is asked for in a pause, and none opens after it. This file
 * includes ogg.c whole, with its decoder; the stubs of the client have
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
/* the queue of samples is counted below, not mixed */
#define S_RawSamples OgRawSamples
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

void
OgRawSamples(int samples, int rate, int width, int channels, const byte *data, float volume)
{
	s_rawend += samples;
}

/* one page of an Ogg file, each packet of it shorter than 255 bytes */
static void
OgPage(FILE *f, int flags, const byte *sizes, int packets, const byte *data)
{
	byte head[27] = { 'O', 'g', 'g', 'S', 0, flags };
	size_t len = 0;

	memset(head + 6, 0xff, 8); /* no position is given */
	head[26] = packets;

	for (int i = 0; i < packets; i++)
	{
		len += sizes[i];
	}

	fwrite(head, 1, sizeof(head), f);
	fwrite(sizes, 1, packets, f);
	fwrite(data, 1, len, f);
}

enum { OG_PACKETS = 4, OG_SAMPLES = (OG_PACKETS - 1) * 1024 };

/* a file with OG_SAMPLES samples of silence: one channel, blocks of 2048, the first of which gives no samples */
static void
OgSilence(const char *path)
{
	static const byte id[30] = { 1, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, 1, 0x22, 0x56, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xbb, 1 };
	static const byte comment[16] = { 3, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	/* the setup, as pairs of a number of bits and their value */
	static const int setup[][2] = {
		{ 8, 5 }, { 8, 'v' }, { 8, 'o' }, { 8, 'r' }, { 8, 'b' }, { 8, 'i' }, { 8, 's' },
		{ 8, 0 }, { 24, 0x564342 }, { 16, 1 }, { 24, 1 }, { 2 + 5 + 4, 0 },	/* a codebook of one entry */
		{ 6 + 16, 0 },	/* the time transforms */
		{ 6, 0 }, { 16, 1 }, { 5 + 2, 0 }, { 4, 1 },	/* a floor of type 1 */
		{ 6 + 16, 0 }, { 24, 0 }, { 24, 0 }, { 24, 0 }, { 6 + 8 + 4, 0 },	/* a residue */
		{ 6 + 16, 0 }, { 1 + 1 + 2, 0 }, { 24, 0 },	/* a mapping */
		{ 6 + 1, 0 }, { 16, 0 }, { 16, 0 }, { 8, 0 }, { 1, 1 },	/* a mode, and the end */
	};
	static const byte one[1] = { sizeof(id) }, audio_sizes[OG_PACKETS] = { 1, 1, 1, 1 };
	static const byte audio[OG_PACKETS]; /* a packet of zeros is a block of silence */
	byte headers[256] = { 0 }, sizes[2];
	int bit = 0;
	FILE *f = fopen(path, "wb");

	T_REQUIRE(f != NULL);
	memcpy(headers, comment, sizeof(comment));

	for (size_t i = 0; i < ARRLEN(setup); i++)
	{
		for (int b = 0; b < setup[i][0]; b++, bit++)
		{
			headers[sizeof(comment) + bit / 8] |= ((setup[i][1] >> b) & 1) << (bit % 8);
		}
	}

	sizes[0] = sizeof(comment);
	sizes[1] = (bit + 7) / 8;
	OgPage(f, 2, one, 1, id);
	OgPage(f, 0, sizes, 2, headers);
	OgPage(f, 4, audio_sizes, OG_PACKETS, audio);
	T_EQ_INT(fclose(f), 0);
}

typedef struct
{
	const char *what;
	const char *shuffle;	/* ogg_shuffle: 0 the same again, 1 play once, 2 sequential */
	const char *first;	/* the file played by its name, or NULL for track 2 of the list */
	const char *next;	/* track 3 of the list, or NULL for a gap */
	qboolean paused;	/* track 3 is asked for in a pause, and not at the end of track 2 */
	int status;
	int curfile;
	int samples;	/* what was queued */
} og_end_t;

static const og_end_t og_ends[] = {
	{ "play once", "1", NULL, "good.ogg", false, STOP, 2, OG_SAMPLES },
	{ "the next track is missing in the list", "2", NULL, NULL, false, STOP, 2, OG_SAMPLES },
	{ "the next track's file is gone", "2", NULL, "gone.ogg", false, STOP, 2, OG_SAMPLES },
	{ "the next track's file is no music", "2", NULL, "bad.ogg", false, STOP, 2, OG_SAMPLES },
	{ "a file played by its name", "0", "good.ogg", "good.ogg", false, STOP, 0, OG_SAMPLES },
	{ "sequential goes on", "2", NULL, "good.ogg", false, PLAY, 3, 2 * OG_SAMPLES },
	{ "no music asked for in a pause", "0", NULL, "bad.ogg", true, STOP, 2, 0 },
	{ "no music asked for by its name in a pause", "0", "good.ogg", "bad.ogg", true, STOP, 0, 0 },
};

static void
OgEnd(void *arg)
{
	const og_end_t *c = arg;
	char dir[512], path[600];
	FILE *f;

	stub_client_cvars();
	sound_started = SS_SDL;
	cls.state = ca_active;
	OGG_Init();
	Cvar_Set("ogg_shuffle", c->shuffle);
	ogg_shuffle->modified = false;
	ogg_pausewithgame->modified = false;

	snprintf(dir, sizeof(dir), "%s/music", FS_Gamedir());
	snprintf(path, sizeof(path), "%s/bad.ogg", dir);
	FS_CreatePath(path);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs("no music", f);
	fclose(f);
	snprintf(path, sizeof(path), "%s/good.ogg", dir);
	OgSilence(path);
	ogg_tracks[2] = strdup(path);

	if (c->next)
	{
		snprintf(path, sizeof(path), "%s/%s", dir, c->next);
		ogg_tracks[3] = strdup(path);
	}

	ogg_maxfileindex = 3;
	paintedtime = s_rawend = 0;

	OGG_PlayTrack(c->first ? c->first : "2", false, true);
	T_REQUIRE(OGG_Status() == PLAY);

	if (c->paused)
	{
		OGG_TogglePlayback();
		OGG_PlayTrack(c->first ? c->next : "3", false, true);
	}

	/* the second time as in the frame after, and what the player may do then */
	for (int i = 0; i < 2; i++)
	{
		OGG_Stream();
		T_EQ_INT(OGG_Status(), c->status);
		T_EQ_INT(ogg_curfile, c->curfile);
		T_EQ_INT(s_rawend, c->samples);
		T_CHECK((ogg_file != NULL) == (c->status == PLAY));
		OGG_Info();
		OGG_TogglePlayback();
		OGG_TogglePlayback();
	}

	OGG_Stop();
	OGG_Shutdown();
	T_CHECK(ogg_file == NULL);
}

/* no track opens after one that ended: the music stops, and the engine goes on. Before, the file that was closed at the
   end was read again */
TEST(ogg_a_track_ends_with_none_to_follow)
{
	static char out[65536];

	for (size_t i = 0; i < ARRLEN(og_ends); i++)
	{
		og_end_t c = og_ends[i];
		const int status = t_expect_exit(OgEnd, &c, out, sizeof(out));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "%s: status %d: %.1500s", c.what, status, out);
		}
	}
}
