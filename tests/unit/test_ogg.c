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
 * And damaged files (FIX540): one with no sound in it, with too many channels
 * or with a rate that no music has is passed over, and where nothing can be
 * played the music ends. What can be played is queued as before.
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

void Real_RawSamplesAt(int speed, int samples, int rate, int width, int channels, const byte *data, float volume); /* test_snd_driver.c */

static int og_speed;	/* the rate of the output, where the real queue is used */
static int og_heard;	/* and which tracks of the list came into it, a bit for each */

void
OgRawSamples(int samples, int rate, int width, int channels, const byte *data, float volume)
{
	if (og_speed)
	{
		og_heard |= 1 << ogg_curfile;
		Real_RawSamplesAt(og_speed, samples, rate, width, channels, data, volume);
		return;
	}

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

typedef struct
{
	const char *what;
	int packets;	/* of audio: the first gives no samples, each other one 1024 */
	int channels;
	unsigned rate;
	qboolean tone;	/* a sound that differs in each packet and channel, and not silence */
	qboolean nocomment;	/* the packet after the first is empty: the decoder refuses the file and names no error */
} og_file_t;

static void
OgBits(byte *out, int *bit, int count, unsigned value)
{
	for (int b = 0; b < count; b++, (*bit)++)
	{
		out[*bit / 8] |= ((value >> b) & 1) << (*bit % 8);
	}
}

/* a music file, with blocks of 2048 */
static void
OgWrite(const char *path, const og_file_t *file)
{
	static const byte comment[16] = { 3, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	/* the setup, as pairs of a number of bits and their value */
	static const unsigned setup[][2] = {
		{ 8, 5 }, { 8, 'v' }, { 8, 'o' }, { 8, 'r' }, { 8, 'b' }, { 8, 'i' }, { 8, 's' }, { 8, 1 },
		{ 24, 0x564342 }, { 16, 1 }, { 24, 1 }, { 2 + 5 + 4, 0 },	/* a codebook of one entry, */
		{ 24, 0x564342 }, { 16, 1 }, { 24, 1 }, { 2 + 5, 0 }, { 4, 1 },	/* and one that stands for 1.0 */
		{ 32, (788u << 21) | 1 }, { 32, 0 }, { 4 + 1 + 1, 0 },
		{ 6 + 16, 0 },	/* the time transforms */
		{ 6, 0 }, { 16, 1 }, { 5 + 2, 0 }, { 4, 1 },	/* a floor of type 1 */
		{ 6, 0 }, { 16, 1 }, { 24, 0 }, { 24, 32 }, { 24, 7 }, { 6 + 8, 0 }, { 3 + 1, 1 }, { 8, 1 },	/* a residue */
		{ 6 + 16, 0 }, { 1 + 1 + 2, 0 }, { 24, 0 },	/* a mapping */
		{ 6 + 1, 0 }, { 16, 0 }, { 16, 0 }, { 8, 0 }, { 1, 1 },	/* a mode, and the end */
	};
	enum { TONE = 40 };	/* the bytes of a packet with a sound */
	byte id[30] = { 1, 'v', 'o', 'r', 'b', 'i', 's', 0, 0, 0, 0, file->channels, file->rate, file->rate >> 8,
		file->rate >> 16, file->rate >> 24 };
	const byte one[1] = { sizeof(id) };
	byte headers[256] = { 0 }, sizes[2], audio[OG_PACKETS][TONE] = { { 0 } }, audio_sizes[OG_PACKETS];
	int bit = sizeof(comment) * 8;
	FILE *f = fopen(path, "wb");

	T_REQUIRE(f != NULL);
	id[28] = 0xbb;
	id[29] = 1;
	memcpy(headers, comment, sizeof(comment));

	for (size_t i = 0; i < ARRLEN(setup); i++)
	{
		OgBits(headers, &bit, setup[i][0], setup[i][1]);
	}

	sizes[0] = file->nocomment ? 0 : sizeof(comment);
	sizes[1] = (bit + 7) / 8 - sizeof(comment);

	/* a packet of zeros is a block of silence */
	for (int p = 0; p < OG_PACKETS; p++)
	{
		audio_sizes[p] = TONE;
		bit = 1;

		for (int c = 0; file->tone && c < file->channels; c++)
		{
			OgBits(audio[p], &bit, 1, 1);
			OgBits(audio[p], &bit, 8, 150 + 9 * p + 20 * c);
			OgBits(audio[p], &bit, 8, 150 + 9 * p + 20 * c);
		}
	}

	OgPage(f, 2, one, 1, id);
	OgPage(f, 0, sizes, 2, headers);
	OgPage(f, 4, audio_sizes, file->packets, audio[0]);
	T_EQ_INT(fclose(f), 0);
}

static const og_file_t og_good = { "music", OG_PACKETS, 1, 22050 };

/* files that the decoder opens and that cannot be played */
static const og_file_t og_damaged[] = {
	{ "no sound in it", 1, 1, 22050 },
	{ "three channels", OG_PACKETS, 3, 22050 },
	{ "sixteen channels", OG_PACKETS, 16, 22050 },
	{ "a rate below every music's", OG_PACKETS, 1, S_WAV_RATE_MIN - 1 },
	{ "a rate above every music's", OG_PACKETS, 1, S_WAV_RATE_MAX + 1 },
	{ "a rate of 2^31", OG_PACKETS, 1, 0x80000000u },
	{ "the highest rate", OG_PACKETS, 2, 0xffffffffu },
};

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

/* the client in a level, with the sound on and no music yet; dir gets the directory of the music */
static void
OgStart(const char *shuffle, char *dir, size_t size)
{
	stub_client_cvars();
	sound_started = SS_SDL;
	cls.state = ca_active;
	OGG_Init();
	Cvar_Set("ogg_shuffle", shuffle);
	ogg_shuffle->modified = false;
	ogg_pausewithgame->modified = false;
	paintedtime = s_rawend = 0;

	snprintf(dir, size, "%s/music/x", FS_Gamedir());
	FS_CreatePath(dir);
	dir[strlen(dir) - 2] = '\0';
}

static void
OgEnd(void *arg)
{
	const og_end_t *c = arg;
	char dir[512], path[600];
	FILE *f;

	OgStart(c->shuffle, dir, sizeof(dir));
	snprintf(path, sizeof(path), "%s/bad.ogg", dir);
	f = fopen(path, "wb");
	T_REQUIRE(f != NULL);
	fputs("no music", f);
	fclose(f);
	snprintf(path, sizeof(path), "%s/good.ogg", dir);
	OgWrite(path, &og_good);
	ogg_tracks[2] = strdup(path);

	if (c->next)
	{
		snprintf(path, sizeof(path), "%s/%s", dir, c->next);
		ogg_tracks[3] = strdup(path);
	}

	ogg_maxfileindex = 3;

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

typedef struct
{
	const og_file_t *file;	/* the damaged one */
	const char *shuffle;
	const char *first;	/* what is asked for: a track of the list, or bad.ogg by its name */
	qboolean good;	/* tracks 2 and 4 are music, and not damaged too */
	qboolean plays;	/* the music goes on */
} og_damage_t;

enum { OG_FRAMES = 12 };

static void
OgDamage(void *arg)
{
	const og_damage_t *c = arg;
	char dir[512], path[600];

	OgStart(c->shuffle, dir, sizeof(dir));
	Cvar_Set("ogg_ignoretrack0", "1");
	og_speed = 22050;

	snprintf(path, sizeof(path), "%s/good.ogg", dir);
	OgWrite(path, &og_good);
	ogg_tracks[2] = c->good ? strdup(path) : NULL;
	ogg_tracks[4] = c->good ? strdup(path) : NULL;
	snprintf(path, sizeof(path), "%s/bad.ogg", dir);
	OgWrite(path, c->file);

	for (int i = 2; i <= 4; i++)
	{
		if (!ogg_tracks[i])
		{
			ogg_tracks[i] = strdup(path);
		}
	}

	ogg_maxfileindex = 4;
	OGG_PlayTrack(c->first, false, true);

	for (int i = 0; i < OG_FRAMES; i++)
	{
		const int before = s_rawend;

		paintedtime = s_rawend;	/* all of it was heard */
		OGG_Stream();
		T_EQ_INT(OGG_Status(), c->plays ? PLAY : STOP);
		T_CHECK((ogg_file != NULL) == c->plays);
		T_EQ_INT(s_rawend - before, c->plays ? 2 * OG_SAMPLES : 0);
	}

	T_CHECK(!(og_heard & ~(1 << 2 | 1 << 4)));	/* nothing of the damaged file */

	if (c->plays && !strcmp(c->shuffle, "2"))
	{
		T_EQ_INT(og_heard, 1 << 2 | 1 << 4);
	}

	OGG_Shutdown();
	T_CHECK(ogg_file == NULL);
}

static void
OgDamageRun(const og_damage_t *row)
{
	static char out[65536];
	og_damage_t c = *row;
	const int status = t_expect_exit(OgDamage, &c, out, sizeof(out));

	if (status)
	{
		t_fail(__FILE__, __LINE__, "%s, ogg_shuffle %s, first %s: status %d: %.900s", c.file->what, c.shuffle, c.first,
			status, out);
	}
	else if (c.file->packets > 1 && strcmp(c.first, "2") && !strstr(out, "bad.ogg' cannot be played"))
	{
		t_fail(__FILE__, __LINE__, "%s, ogg_shuffle %s: no message: %.900s", c.file->what, c.shuffle, out);
	}
}

/* a damaged track among others costs the player that track and no more */
TEST(ogg_a_damaged_track_is_passed_over)
{
	const unsigned saved = t_child_timeout;

	t_child_timeout = 5;

	for (size_t i = 0; i < ARRLEN(og_damaged); i++)
	{
		const og_damage_t rows[] = {
			{ &og_damaged[i], "0", "3", true, false },	/* the same again, or none: this one alone was asked for */
			{ &og_damaged[i], "1", "3", true, false },
			{ &og_damaged[i], "2", "3", true, true },
			{ &og_damaged[i], "2", "2", true, true },
			{ &og_damaged[i], "3", "3", true, true },
			{ &og_damaged[i], "3", "2", true, true },
			{ &og_damaged[i], "3", "bad.ogg", true, true },
		};

		for (size_t r = 0; r < ARRLEN(rows); r++)
		{
			OgDamageRun(&rows[r]);
		}
	}

	t_child_timeout = saved;
}

/* random: a track without sound gives way to the list in order from there, so the one that can be played has its turn, also
   among many that cannot. Another random one each time would often miss it before the search ends */
static void
OgOneOfMany(void *arg)
{
	char dir[512], path[600];

	OgStart("3", dir, sizeof(dir));
	og_speed = 22050;
	snprintf(path, sizeof(path), "%s/good.ogg", dir);
	OgWrite(path, &og_good);
	ogg_tracks[2] = strdup(path);
	snprintf(path, sizeof(path), "%s/bad.ogg", dir);
	OgWrite(path, &og_damaged[0]);
	for (int i = 3; i <= 10; i++)
	{
		ogg_tracks[i] = strdup(path);
	}
	ogg_maxfileindex = 10;

	for (int i = 0; i < 40; i++)
	{
		OGG_PlayTrack(va("%d", 3 + i % 8), false, true);
		paintedtime = s_rawend;
		OGG_Stream();
		T_EQ_INT(OGG_Status(), PLAY);
		T_EQ_INT(ogg_curfile, 2);
	}
	OGG_Shutdown();
}

TEST(ogg_a_random_track_without_sound_gives_way_to_the_list)
{
	static char out[65536];
	const int status = t_expect_exit(OgOneOfMany, NULL, out, sizeof(out));

	if (status)
	{
		t_fail(__FILE__, __LINE__, "status %d: %.1500s", status, out);
	}
}

/* where no track can be played there is silence, and the game goes on, in each mode and with the first track by its name */
TEST(ogg_no_track_can_be_played)
{
	static const char *const modes[] = { "0", "1", "2", "3" };
	const unsigned saved = t_child_timeout;

	t_child_timeout = 5;

	for (size_t i = 0; i < ARRLEN(og_damaged); i++)
	{
		for (size_t m = 0; m < ARRLEN(modes); m++)
		{
			const og_damage_t rows[] = {
				{ &og_damaged[i], modes[m], "3", false, false },
				{ &og_damaged[i], modes[m], "bad.ogg", false, false },
			};

			OgDamageRun(&rows[0]);
			OgDamageRun(&rows[1]);
		}
	}

	t_child_timeout = saved;
}

static void
OgAsSound(void *arg)
{
	const og_file_t *file = arg;
	char dir[512], path[600];
	wavinfo_t info = { 0 };
	void *buffer = NULL;

	OgStart("0", dir, sizeof(dir));
	snprintf(path, sizeof(path), "%s/bad.ogg", dir);
	OgWrite(path, file);
	OGG_LoadAsWav("music/bad.ogg", &info, &buffer);
	T_CHECK(buffer == NULL);
	T_EQ_INT(info.samples, 0);
}

/* the same files in place of a sound effect: the effect is silent */
TEST(ogg_a_damaged_sound_effect_is_refused)
{
	static const og_file_t nocomment = { "refused without an error", OG_PACKETS, 1, 22050, false, true };
	static char out[65536];

	for (size_t i = 0; i <= ARRLEN(og_damaged); i++)
	{
		og_file_t file = (i < ARRLEN(og_damaged)) ? og_damaged[i] : nocomment;
		const int status = t_expect_exit(OgAsSound, &file, out, sizeof(out));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "%s: status %d: %.900s", file.what, status, out);
		}
	}
}

/* the queue as it was filled before FIX540: SDL_RawSamples of then, in one loop for the four formats */
static portable_samplepair_t og_ring[MAX_RAW_SAMPLES];
static int og_rawend;

static void
OgQueue(int speed, int samples, int rate, int width, int channels, const byte *data, float volume)
{
	const float scale = (float)rate / speed;
	const int vol = (int)(256 * volume) * (width == 1 ? 256 : 1);

	for (int i = 0; ; i++)
	{
		const int src = (int)(i * scale);
		portable_samplepair_t *dst = &og_ring[og_rawend & (MAX_RAW_SAMPLES - 1)];
		int v[2];

		if (src >= samples)
		{
			break;
		}

		for (int c = 0; c < 2; c++)
		{
			const int at = src * channels + (channels == 2 ? c : 0);

			v[c] = (width == 2) ? ((const short *)data)[at] : data[at] - 128;
		}

		og_rawend++;
		dst->left = v[0] * vol;
		dst->right = v[1] * vol;
	}
}

static void
OgSameQueue(void)
{
	T_EQ_INT(s_rawend, og_rawend);
	T_CHECK(!memcmp(s_rawsamples, og_ring, sizeof(og_ring)));
}

typedef struct
{
	int channels, rate, speed;
	const char *shuffle;	/* 0 the same track again and again, 1 once */
} og_queue_t;

static void
OgTrackQueue(void *arg)
{
	const og_queue_t *c = arg;
	const og_file_t file = { "a tone", OG_PACKETS, c->channels, c->rate, true };
	static short all[OG_SAMPLES * 2 + 2];
	const int chunk = 4096 / c->channels;	/* what OGG_Read takes at a time */
	char dir[512], path[600];
	int at = 0, loud = 0, differ = 0;
	qboolean over = false;
	stb_vorbis *f;

	OgStart(c->shuffle, dir, sizeof(dir));
	og_speed = c->speed;
	snprintf(path, sizeof(path), "%s/tone.ogg", dir);
	OgWrite(path, &file);

	/* the track by itself */
	f = stb_vorbis_open_filename(path, NULL, NULL);
	T_REQUIRE(f != NULL);
	T_EQ_INT(stb_vorbis_get_samples_short_interleaved(f, c->channels, all, ARRLEN(all)), OG_SAMPLES);
	stb_vorbis_close(f);

	for (int i = 0; i < OG_SAMPLES; i++)
	{
		loud += (all[i * c->channels] != 0);
		differ += (all[i * c->channels] != all[i * c->channels + c->channels - 1]);
	}

	T_CHECK(loud > OG_SAMPLES / 2);
	T_CHECK((differ > OG_SAMPLES / 2) == (c->channels == 2));

	ogg_tracks[2] = strdup(path);
	ogg_maxfileindex = 2;
	OGG_PlayTrack("2", true, true);

	for (int frame = 0; frame < 60; frame++)
	{
		while (!over && paintedtime + MAX_RAW_SAMPLES - 2048 > og_rawend)
		{
			const int n = (OG_SAMPLES - at < chunk) ? OG_SAMPLES - at : chunk;

			OgQueue(c->speed, n, c->rate, 2, c->channels, (const byte *)(all + at * c->channels), ogg_volume->value);
			at += n;

			if (n == 0)
			{
				at = 0;
				over = !strcmp(c->shuffle, "1");
			}
		}

		OGG_Stream();
		OgSameQueue();
		T_EQ_INT(OGG_Status(), over ? STOP : PLAY);
		paintedtime += 735;

		if (over)
		{
			break;
		}
	}

	T_CHECK(over || s_rawend > 40000);
	OGG_Shutdown();
}

/* a track, once and looped, is queued sample for sample as before */
TEST(ogg_a_track_is_queued_as_before)
{
	static const og_queue_t rows[] = {
		{ 2, 44100, 44100, "0" }, { 2, 44100, 44100, "1" }, { 1, 22050, 44100, "0" }, { 1, 22050, 44100, "1" },
		{ 2, 48000, 44100, "0" }, { 2, 44100, 48000, "1" }, { 1, 8000, 48000, "0" }, { 1, 1000, 11025, "0" },
		{ 2, 192000, 48000, "0" },
	};
	static char out[65536];

	for (size_t i = 0; i < ARRLEN(rows); i++)
	{
		og_queue_t c = rows[i];
		const int status = t_expect_exit(OgTrackQueue, &c, out, sizeof(out));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "%d channels, %d Hz to %d, ogg_shuffle %s: status %d: %.900s", c.channels, c.rate,
				c.speed, c.shuffle, status, out);
		}
	}
}

/* the sound of a film, 14 pictures a second, in each format and at rates that cl_cin.c lets through */
static void
OgFilm(void *arg)
{
	static const int rates[] = { 1, 13, 500, 999, 11025, 22050 };
	YQ2_ALIGNAS_TYPE(short) byte data[22050 / 14 * 4];

	for (size_t i = 0; i < sizeof(data); i++)
	{
		data[i] = i * 37 + i / 256;
	}

	s_rawend = 0;

	for (size_t r = 0; r < ARRLEN(rates); r++)
	{
		for (int format = 0; format < 4; format++)
		{
			for (int frame = 0; frame < 15; frame++)
			{
				const int count = (frame + 1) * rates[r] / 14 - frame * rates[r] / 14;

				Real_RawSamplesAt(44100, count, rates[r], 1 + format / 2, 1 + format % 2, data, 0.7f);
				OgQueue(44100, count, rates[r], 1 + format / 2, 1 + format % 2, data, 0.7f);
				OgSameQueue();
			}
		}
	}

	T_CHECK(s_rawend > 0);
}

TEST(ogg_the_sound_of_a_film_is_queued_as_before)
{
	static char out[65536];
	const int status = t_expect_exit(OgFilm, NULL, out, sizeof(out));

	if (status)
	{
		t_fail(__FILE__, __LINE__, "status %d: %.900s", status, out);
	}
}

static void
OgBadRate(void *arg)
{
	static const byte data[64];

	s_rawend = 0;

	for (int format = 0; format < 4; format++)
	{
		Real_RawSamplesAt(44100, 16, *(const int *)arg, 1 + format / 2, 1 + format % 2, data, 1.0f);
	}

	T_EQ_INT(s_rawend, 0);
}

/* the queue takes no sound at a rate that is none, whoever asks */
TEST(ogg_the_queue_refuses_a_rate_that_is_none)
{
	static const int rates[] = { 0, -1, INT_MIN, S_WAV_RATE_MAX + 1, INT_MAX };
	static char out[65536];
	const unsigned saved = t_child_timeout;

	t_child_timeout = 5;

	for (size_t i = 0; i < ARRLEN(rates); i++)
	{
		int rate = rates[i];
		const int status = t_expect_exit(OgBadRate, &rate, out, sizeof(out));

		if (status)
		{
			t_fail(__FILE__, __LINE__, "%d Hz: status %d: %.900s", rate, status, out);
		}
	}

	t_child_timeout = saved;
}
