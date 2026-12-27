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
 * The WAV header checks (FIX20, src/client/sound/wave.c): GetWavinfo
 * returns a wavinfo_t only when every field is consistent with the file
 * length, and S_CacheSize bounds the resampled size SDL_Cache allocates.
 * Each test builds a WAV in a buffer of exactly the file's length, so a
 * read past the end is an ASan report, and feeds the real code.
 *
 * =======================================================================
 */

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "stub_client.h"
#include "../../src/client/header/client.h"
#include "../../src/client/sound/header/local.h"

typedef struct
{
	int rate;
	int bits;
	int channels;
	int datalen;      /* the data chunk's length word */
	int databytes;    /* bytes actually present after it */
	int cue;          /* 1: a cue chunk with a loop start */
	int loopstart;
	int skipdata;     /* 1: no data chunk at all */
	int tail;         /* bytes of a cut-short chunk header appended */
	int cut;          /* bytes removed from the end of the file */
	int listlen;      /* >0: a LIST chunk of this many bytes after the cue
	                     chunk, with the data chunk placed before the cue */
	int marklen;      /* the loop length in its "mark" entry */
} wavspec_t;

static void
put16(byte *p, int v)
{
	p[0] = v & 255;
	p[1] = (v >> 8) & 255;
}

static void
put32(byte *p, int v)
{
	put16(p, v & 0xffff);
	put16(p + 2, (v >> 16) & 0xffff);
}

static wavspec_t
stock(int bits, int channels, int rate, int frames)
{
	wavspec_t s;

	memset(&s, 0, sizeof(s));
	s.rate = rate;
	s.bits = bits;
	s.channels = channels;
	s.databytes = frames * channels * (bits / 8);
	s.datalen = s.databytes;
	s.loopstart = -1;
	return s;
}

/* The returned buffer is exactly *len bytes long. */
static byte *
build(const wavspec_t *s, int *full, int *len)
{
	int total = 12 + 24 + (s->cue ? 36 : 0) + s->listlen +
			(s->skipdata ? 0 : 8 + s->databytes) + s->tail;
	byte *buf = calloc(1, total + 8);
	byte *p = buf;
	byte *out;
	int i;

	memcpy(p, "RIFF", 4);
	put32(p + 4, total - 8);
	memcpy(p + 8, "WAVE", 4);
	p += 12;
	memcpy(p, "fmt ", 4);
	put32(p + 4, 16);
	put16(p + 8, 1);
	put16(p + 10, s->channels);
	put32(p + 12, s->rate);
	put32(p + 16, s->rate * s->channels * (s->bits / 8));
	put16(p + 20, s->channels * (s->bits / 8));
	put16(p + 22, s->bits);
	p += 24;

	for (i = 0; i < 2; i++)
	{
		int j;

		if ((i == 0) == (s->listlen > 0))
		{
			/* the data chunk goes first only with a LIST chunk */
			if (!s->skipdata)
			{
				memcpy(p, "data", 4);
				put32(p + 4, s->datalen);

				for (j = 0; j < s->databytes; j++)
				{
					p[8 + j] = (byte)(j * 7 + 3);
				}

				p += 8 + s->databytes;
			}
		}
		else
		{
			if (s->cue)
			{
				memcpy(p, "cue ", 4);
				put32(p + 4, 28);
				put32(p + 8, 1);
				put32(p + 32, s->loopstart);
				p += 36;
			}

			if (s->listlen > 0)
			{
				memcpy(p, "LIST", 4);
				put32(p + 4, s->listlen - 8);

				if (s->listlen > 28)
				{
					/* a cut entry keeps the start of the marker */
					memcpy(p + 28, "mark", (s->listlen - 28 < 4) ? s->listlen - 28 : 4);
					put32(p + 24, s->marklen);
				}

				p += s->listlen;
			}
		}
	}

	for (i = 0; i < s->tail; i++)
	{
		p[i] = (byte)"junk"[i & 3];
	}

	*full = total;
	*len = total - s->cut;
	out = malloc(*len > 0 ? *len : 1);
	memcpy(out, buf, *len > 0 ? *len : 0);
	free(buf);
	return out;
}

static wavinfo_t
parse(const wavspec_t *s)
{
	int full, len;
	byte *b = build(s, &full, &len);
	wavinfo_t info = GetWavinfo("test.wav", b, len);

	free(b);
	return info;
}

static int
accepted(wavinfo_t i)
{
	return i.samples > 0;
}

TEST(wave_stock_8bit)
{
	wavspec_t s = stock(8, 1, 22050, 1000);
	wavinfo_t i = parse(&s);

	T_EQ_INT(i.rate, 22050);
	T_EQ_INT(i.width, 1);
	T_EQ_INT(i.channels, 1);
	T_EQ_INT(i.samples, 1000);
	T_EQ_INT(i.loopstart, -1);
	T_EQ_INT(i.dataofs, 12 + 24 + 8);
}

TEST(wave_stock_16bit_stereo)
{
	wavspec_t s = stock(16, 2, 44100, 500);
	wavinfo_t i = parse(&s);

	T_EQ_INT(i.rate, 44100);
	T_EQ_INT(i.width, 2);
	T_EQ_INT(i.channels, 2);
	/* the sample count is the data length over the width, as it always was */
	T_EQ_INT(i.samples, 1000);
	T_EQ_INT(i.dataofs, 12 + 24 + 8);
}

TEST(wave_stock_cue_loop)
{
	wavspec_t s = stock(16, 1, 11025, 400);
	wavinfo_t i;

	s.cue = 1;
	s.loopstart = 100;
	i = parse(&s);
	T_EQ_INT(i.samples, 400);
	T_EQ_INT(i.loopstart, 100);
	T_EQ_INT(i.dataofs, 12 + 24 + 36 + 8);
}

TEST(wave_data_length_past_file)
{
	wavspec_t s = stock(16, 1, 22050, 100);

	s.datalen = s.databytes + 2;
	T_CHECK(!accepted(parse(&s)));
	s.datalen = INT_MAX;
	T_CHECK(!accepted(parse(&s)));
	s.datalen = -2;
	T_CHECK(!accepted(parse(&s)));
	s.datalen = s.databytes;
	T_CHECK(accepted(parse(&s)));
}

TEST(wave_dataofs_at_end)
{
	/* a data chunk whose body is empty: the offset is the end of the file */
	wavspec_t s = stock(8, 1, 22050, 0);

	T_CHECK(!accepted(parse(&s)));

	/* one byte of data: the offset is one byte before the end */
	s = stock(8, 1, 22050, 1);
	T_CHECK(accepted(parse(&s)));
}

TEST(wave_sample_count_fit)
{
	wavspec_t s = stock(16, 1, 22050, 50);

	T_CHECK(accepted(parse(&s)));
	s.datalen = s.databytes + 2;
	T_CHECK(!accepted(parse(&s)));
	/* the file cut one byte short of the length word's claim */
	s = stock(16, 1, 22050, 50);
	s.cut = 1;
	T_CHECK(!accepted(parse(&s)));
	/* stereo counts its samples the same way */
	s = stock(8, 2, 22050, 50);
	T_CHECK(accepted(parse(&s)));
	s.datalen = s.databytes + 1;
	T_CHECK(!accepted(parse(&s)));
}

TEST(wave_loopstart_bounds)
{
	wavspec_t s = stock(8, 1, 22050, 100);

	s.cue = 1;
	s.loopstart = 99;
	T_CHECK(accepted(parse(&s)));
	s.loopstart = 100;
	T_CHECK(!accepted(parse(&s)));
	s.loopstart = 101;
	T_CHECK(!accepted(parse(&s)));
	s.loopstart = -2;
	T_CHECK(!accepted(parse(&s)));
	s.loopstart = INT_MAX;
	T_CHECK(!accepted(parse(&s)));
	s.loopstart = 0;
	T_CHECK(accepted(parse(&s)));
}

TEST(wave_rate_range)
{
	wavspec_t s = stock(8, 1, 0, 10);

	s.rate = 0;
	T_CHECK(!accepted(parse(&s)));
	s.rate = -1;
	T_CHECK(!accepted(parse(&s)));
	s.rate = INT_MIN;
	T_CHECK(!accepted(parse(&s)));
	s.rate = S_WAV_RATE_MIN - 1;
	T_CHECK(!accepted(parse(&s)));
	s.rate = S_WAV_RATE_MIN;
	T_CHECK(accepted(parse(&s)));
	s.rate = S_WAV_RATE_MAX;
	T_CHECK(accepted(parse(&s)));
	s.rate = S_WAV_RATE_MAX + 1;
	T_CHECK(!accepted(parse(&s)));
	s.rate = INT_MAX;
	T_CHECK(!accepted(parse(&s)));
	/* the stock rates are inside */
	T_CHECK(S_WAV_RATE_MIN <= 11025 && S_WAV_RATE_MAX >= 44100);
}

TEST(wave_width_values)
{
	wavspec_t s = stock(8, 1, 22050, 10);

	s.bits = 0;
	T_CHECK(!accepted(parse(&s)));
	s.bits = 24;
	T_CHECK(!accepted(parse(&s)));
	s.bits = 32;
	T_CHECK(!accepted(parse(&s)));
	s.bits = 8;
	T_CHECK(accepted(parse(&s)));
	s.bits = 16;
	T_CHECK(accepted(parse(&s)));
}

TEST(wave_channel_values)
{
	wavspec_t s = stock(8, 1, 22050, 10);

	s.channels = 0;
	T_CHECK(!accepted(parse(&s)));
	s.channels = 3;
	T_CHECK(!accepted(parse(&s)));
	s.channels = -1;
	T_CHECK(!accepted(parse(&s)));
	s.channels = 1;
	T_CHECK(accepted(parse(&s)));
	s.channels = 2;
	T_CHECK(accepted(parse(&s)));
}

TEST(wave_cue_without_data)
{
	wavspec_t s = stock(8, 1, 22050, 10);
	wavinfo_t i;

	s.cue = 1;
	s.loopstart = 3;
	s.skipdata = 1;
	i = parse(&s);
	T_CHECK(!accepted(i));
	T_EQ_INT(i.dataofs, 0);
	T_EQ_INT(i.samples, 0);
}

TEST(wave_cut_chunk_header)
{
	int tail;

	/* a chunk header that ends 1 to 7 bytes after the last chunk starts */
	for (tail = 1; tail <= 7; tail++)
	{
		wavspec_t s = stock(8, 1, 22050, 10);
		wavinfo_t i;

		s.tail = tail;
		i = parse(&s);
		T_EQ_INT(i.samples, 10);
		T_EQ_INT(i.dataofs, 12 + 24 + 8);
		T_EQ_INT(i.loopstart, -1);
	}
}

TEST(wave_cut_fmt_and_cue)
{
	wavspec_t s = stock(8, 1, 22050, 10);
	int len, cut;

	/* the file ends inside the RIFF header or the fmt chunk, at every length */
	for (len = 0; len < 12 + 24; len++)
	{
		wavspec_t t = s;

		t.cut = 12 + 24 + 8 + 10 - len;
		T_CHECK(!accepted(parse(&t)));
	}

	/* the file ends inside the cue chunk */
	s.cue = 1;
	s.loopstart = 2;
	s.skipdata = 1;

	for (cut = 1; cut < 36; cut++)
	{
		wavspec_t t = s;

		t.cut = cut;
		T_CHECK(!accepted(parse(&t)));
	}
}

TEST(wave_null_and_empty)
{
	byte one = 0;

	T_CHECK(!accepted(GetWavinfo("x", NULL, 10)));
	T_CHECK(!accepted(GetWavinfo("x", &one, 0)));
	T_CHECK(!accepted(GetWavinfo("x", &one, 1)));
}

/* ---- the SDL_Cache size ---- */

/* what SDL_Cache computed before: the frame count, then an int product */
static int
old_bytes(const wavinfo_t *i, int speed)
{
	float stepscale = (float)i->rate / speed;
	int len = (int)(i->samples / stepscale);

	return (int)((unsigned)len * (unsigned)i->width * (unsigned)i->channels);
}

static wavinfo_t
cinfo(int rate, int width, int channels, int samples)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	i.rate = rate;
	i.width = width;
	i.channels = channels;
	i.samples = samples;
	i.loopstart = -1;
	return i;
}

TEST(wave_cachesize_ordinary)
{
	wavinfo_t i = cinfo(22050, 2, 1, 22050);
	int frames = 0, bytes = 0, step = 0;

	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(frames, 44100);
	T_EQ_INT(bytes, 44100 * 2);

	i = cinfo(44100, 1, 2, 1000);
	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(frames, 1000);
	T_EQ_INT(bytes, 2000);
}

TEST(wave_cachesize_old_wrap)
{
	/* 16M samples at 1 kHz played at 48 kHz: the int product wrapped */
	wavinfo_t i = cinfo(1000, 2, 2, 16777216);
	int frames = 7, bytes = 7, step = 7;

	T_CHECK(old_bytes(&i, 48000) < 16777216 * 4);
	T_CHECK(!S_CacheSize(&i, 48000, &frames, &bytes, &step));
	T_EQ_INT(frames, 7);
	T_EQ_INT(bytes, 7);
}

TEST(wave_cachesize_limit)
{
	int frames = 0, bytes = 0, step = 0;
	wavinfo_t i = cinfo(44100, 2, 2, S_CACHE_MAX_BYTES / 4);

	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(bytes, S_CACHE_MAX_BYTES);
	T_EQ_INT(frames, S_CACHE_MAX_BYTES / 4);

	/* the next count the float division can tell apart */
	i.samples = S_CACHE_MAX_BYTES / 4 + 4;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.samples = INT_MAX;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.width = 1;
	i.channels = 1;
	i.samples = S_CACHE_MAX_BYTES;
	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(bytes, S_CACHE_MAX_BYTES);
}

TEST(wave_cachesize_refusals)
{
	int frames = 0, bytes = 0, step = 0;
	wavinfo_t i = cinfo(0, 2, 1, 100);

	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.rate = -5;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.rate = 22050;
	T_CHECK(!S_CacheSize(&i, 0, &frames, &bytes, &step));
	T_CHECK(!S_CacheSize(&i, -1, &frames, &bytes, &step));
	i.samples = 0;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.samples = -3;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.samples = 100;
	i.width = 0;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	i.width = 2;
	i.channels = 3;
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
	/* a rate so low against the speed that no frame is left */
	i = cinfo(1000, 2, 1, 1);
	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(frames, 44);
	i = cinfo(192000, 2, 1, 1);
	T_CHECK(!S_CacheSize(&i, 44100, &frames, &bytes, &step));
}

TEST(wave_list_mark_loop)
{
	wavspec_t s = stock(16, 1, 22050, 100);
	wavinfo_t i;
	int len;

	s.cue = 1;
	s.loopstart = 10;
	s.listlen = 32;
	s.marklen = 40;
	i = parse(&s);
	/* the loop end, as the mark entry says, is the sample count */
	T_EQ_INT(i.samples, 50);
	T_EQ_INT(i.loopstart, 10);

	/* a LIST chunk one byte short of holding the mark entry: ignored */
	s.listlen = 31;
	i = parse(&s);
	T_EQ_INT(i.samples, 100);
	T_EQ_INT(i.loopstart, 10);

	/* a LIST chunk cut in its header, at each length */
	for (len = 1; len < 8; len++)
	{
		s.listlen = 8;
		s.cut = 8 - len;
		i = parse(&s);
		T_EQ_INT(i.samples, 100);
	}
}

TEST(wave_list_mark_overflow)
{
	wavspec_t s = stock(16, 1, 22050, 100);

	/* a loop end past int is not wrapped into a small count */
	s.cue = 1;
	s.loopstart = 10;
	s.listlen = 32;
	s.marklen = INT_MAX;
	/* the file is refused like any other bad one, no disconnect */
	T_CHECK(!accepted(parse(&s)));
}

/* ---- S_WavinfoValid directly ---- */

static wavinfo_t
vinfo(void)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	i.rate = 22050;
	i.width = 2;
	i.channels = 1;
	i.samples = 100;
	i.loopstart = -1;
	i.dataofs = 44;
	return i;
}

TEST(wave_valid_fields)
{
	wavinfo_t i = vinfo();

	/* 44 bytes of header and 200 of data */
	T_CHECK(S_WavinfoValid(&i, 244));

	i = vinfo();
	i.width = 0;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i.width = 3;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i = vinfo();
	i.channels = 0;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i.channels = 3;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i = vinfo();
	i.samples = 0;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i.samples = -1;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i = vinfo();
	i.dataofs = -1;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i = vinfo();
	i.dataofs = 244;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i.dataofs = 243;
	i.samples = 1;
	i.width = 1;
	T_CHECK(S_WavinfoValid(&i, 244));
	i.samples = 2;
	T_CHECK(!S_WavinfoValid(&i, 244));
	/* the samples times the width does not wrap */
	i = vinfo();
	i.samples = INT_MAX;
	T_CHECK(!S_WavinfoValid(&i, 244));
	i.samples = 1 << 30;
	T_CHECK(!S_WavinfoValid(&i, INT_MAX));
	T_CHECK(!S_WavinfoValid(&i, 0));
}

TEST(wave_cachesize_one_frame)
{
	wavinfo_t i = cinfo(44100, 1, 1, 1);
	int frames = 0, bytes = 0, step = 0;

	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(frames, 1);
	T_EQ_INT(bytes, 1);
}

/* ---- the resample bounds ---- */

TEST(wave_cache_last_source_index)
{
	/* a very low rate into a high speed: the last frame's source index
	   was one past the samples */
	wavinfo_t i = cinfo(1125, 2, 1, 786433);
	int frames = 0, bytes = 0, step = 0;

	T_CHECK(S_CacheSize(&i, 48000, &frames, &bytes, &step));
	T_CHECK(frames > 0);
	T_CHECK((((long long)(frames - 1) * step) >> 8) < i.samples);
	T_EQ_INT(bytes, frames * 2);
	/* one frame fewer than the unbounded count, and no more */
	T_EQ_INT(frames, (int)(((long long)i.samples * 256 - 1) / step + 1));
}

TEST(wave_cache_stock_sweep)
{
	static const int rates[] = {11025, 22050, 44100};
	static const int speeds[] = {11025, 22050, 44100, 48000};
	static const int counts[] = {1, 2, 3, 1000, 22087, 100003};
	int r, sp, w, c, n, l;

	for (r = 0; r < 3; r++)
	{
		for (sp = 0; sp < 4; sp++)
		{
			for (w = 1; w <= 2; w++)
			{
				for (c = 1; c <= 2; c++)
				{
					for (n = 0; n < 6; n++)
					{
						wavinfo_t i = cinfo(rates[r], w, c, counts[n]);
						float stepscale = (float)rates[r] / speeds[sp];
						int frames = 0, bytes = 0, step = 0;
						int starts[4];

						starts[0] = -1;
						starts[1] = 0;
						starts[2] = counts[n] / 2;
						/* a stock loop starts well before the end */
						starts[3] = (counts[n] >= 1000) ? counts[n] - 100 : 0;

						if ((int)(counts[n] / stepscale) < 1)
						{
							continue;
						}

						T_CHECK(S_CacheSize(&i, speeds[sp], &frames,
								&bytes, &step));
						T_EQ_INT(frames, (int)(counts[n] / stepscale));
						T_EQ_INT(bytes, old_bytes(&i, speeds[sp]));
						T_EQ_INT(step, (int)(stepscale * 256));

						for (l = 0; l < 4; l++)
						{
							int old = (starts[l] == -1) ? -1 :
									(int)(starts[l] / stepscale);

							i.loopstart = starts[l];

							T_EQ_INT(S_CacheLoopStart(&i, speeds[sp], frames),
									old);
						}
					}
				}
			}
		}
	}
}

TEST(wave_cache_loopstart_below_frames)
{
	wavinfo_t i = cinfo(88200, 1, 1, 11);
	int frames = 0, bytes = 0, step = 0;

	i.loopstart = 10;
	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(frames, 5);
	T_EQ_INT(S_CacheLoopStart(&i, 44100, frames), frames - 1);

	/* 48000 Hz into 44100: the first failing count is 13 */
	i = cinfo(48000, 1, 1, 13);
	i.loopstart = 12;
	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_CHECK(S_CacheLoopStart(&i, 44100, frames) < frames);
	T_EQ_INT(S_CacheLoopStart(&i, 44100, frames), frames - 1);

	/* one below the clamp is kept as it was */
	i.loopstart = 6;
	T_EQ_INT(S_CacheLoopStart(&i, 44100, frames), 5);

	i.loopstart = -1;
	T_EQ_INT(S_CacheLoopStart(&i, 44100, frames), -1);
}

/* ---- S_GetStatistics reads ---- */

static void
stats(const byte *d, int n, int width, int ch, int *out)
{
	/* the data is an exact-size heap copy, so a stray read is an ASan hit */
	size_t bytes = (size_t)n * width;
	byte *copy = malloc(bytes ? bytes : 1);

	memcpy(copy, d, bytes);
	S_GetStatistics(copy, n, width, ch, 0.0, &out[0], &out[1], &out[2],
			&out[3]);
	free(copy);
}

TEST(wave_stats_last_sample_loud_16)
{
	short d[8] = {0, 0, 0, 0, 0, 0, 0, 20000};
	int o[4] = {-1, -1, -1, -1};

	stats((const byte *)d, 8, 2, 1, o);
	T_EQ_INT(o[0], 8);
	T_EQ_INT(o[2], 0);
	T_CHECK(o[1] >= 0 && o[1] <= 8);
	T_CHECK(o[3] >= 0 && o[3] <= 8);
}

TEST(wave_stats_one_sample)
{
	short d16 = 20000;
	byte d8 = 200;
	int o[4] = {-1, -1, -1, -1};

	stats((const byte *)&d16, 1, 2, 1, o);
	T_CHECK(o[0] >= 0 && o[0] <= 1);
	T_CHECK(o[1] >= 0 && o[1] <= 1);
	T_CHECK(o[2] >= 0 && o[2] <= 1);
	T_CHECK(o[3] >= 0 && o[3] <= 1);
	stats(&d8, 1, 1, 1, o);
	T_CHECK(o[0] >= 0 && o[0] <= 1);
	T_CHECK(o[1] >= 0 && o[1] <= 1);
	T_CHECK(o[2] >= 0 && o[2] <= 1);
	T_CHECK(o[3] >= 0 && o[3] <= 1);
}

TEST(wave_stats_last_sample_loud_8)
{
	byte d[8] = {128, 128, 128, 128, 128, 128, 128, 250};
	int o[4] = {-1, -1, -1, -1};

	stats(d, 8, 1, 1, o);
	T_CHECK(o[0] >= 0 && o[0] <= 8);
	T_CHECK(o[2] >= 0 && o[2] <= 8);
}

/* A stock shape: silence, a rise, a body, a decay and a tail. */
TEST(wave_stats_stock_unchanged)
{
	short d16[40];
	byte d8[40];
	int o[4], i;

	for (i = 0; i < 40; i++)
	{
		int v = (i < 5 || i >= 35) ? 100 : (i < 10) ? 8000 : (i < 25) ? 20000 : 8000;

		d16[i] = (short)((i & 1) ? -v : v);
		d8[i] = (byte)((i < 5 || i >= 35) ? 1 : (i < 10) ? 40 : (i < 25) ? 120 : 40);
	}

	stats((const byte *)d16, 40, 2, 1, o);
	/* what the scans gave before the bounds were added */
	T_EQ_INT(o[0], 6);
	T_EQ_INT(o[1], 6);
	T_EQ_INT(o[2], 5);
	T_EQ_INT(o[3], 10);
	stats(d8, 40, 1, 1, o);
	T_EQ_INT(o[0], 6);
	T_EQ_INT(o[1], 6);
	T_EQ_INT(o[2], 5);
	T_EQ_INT(o[3], 10);
}

TEST(wave_cache_step_zero)
{
	/* a rate so low against the speed that the step is zero: every frame
	   reads the first sample, and nothing divides by the step */
	wavinfo_t i = cinfo(1, 1, 1, 1);
	int frames = 0, bytes = 0, step = 7;

	T_CHECK(S_CacheSize(&i, 44100, &frames, &bytes, &step));
	T_EQ_INT(step, 0);
	T_EQ_INT(frames, 44100);
}

TEST(wave_stats_no_samples)
{
	int o[4] = {-1, -1, -1, -1};
	byte none[1] = {0};

	/* nothing to read: the outputs are zero and no byte is touched */
	stats(none, 0, 2, 1, o);
	T_EQ_INT(o[0] | o[1] | o[2] | o[3], 0);
	stats(none, 0, 1, 1, o);
	T_EQ_INT(o[0] | o[1] | o[2] | o[3], 0);
}

/*
 * FIX105: the Vorbis length sizes the allocation of OGG_LoadAsWav. These
 * feed the unsigned stream length through S_VorbisWavinfo, the check
 * OGG_LoadAsWav makes before Z_Malloc.
 */

TEST(wave_vorbis_ok)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	T_CHECK(S_VorbisWavinfo(44100, 44100, 2, &i));
	T_EQ_INT(i.samples, 88200);
	T_EQ_INT(i.width, 2);
	T_EQ_INT(i.channels, 2);
	T_EQ_INT(i.loopstart, -1);
	T_EQ_INT(i.dataofs, 0);
	/* exactly the limit: 2^26 shorts = 2^27 bytes */
	T_CHECK(S_VorbisWavinfo(1u << 25, 44100, 2, &i));
	T_CHECK(S_VorbisWavinfo(1u << 26, 44100, 1, &i));
}

TEST(wave_vorbis_length_past_limit)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	/* one frame past the limit, 1 and 2 channels */
	T_CHECK(!S_VorbisWavinfo((1u << 26) + 1, 44100, 1, &i));
	T_CHECK(!S_VorbisWavinfo((1u << 25) + 1, 44100, 2, &i));
}

TEST(wave_vorbis_length_wraps_int)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	/* frames * 2 channels wraps to a negative int (a huge size_t for
	   Z_Malloc, which is ERR_FATAL) or to a small positive one */
	T_CHECK(!S_VorbisWavinfo(0x80000000u, 44100, 2, &i));
	T_CHECK(!S_VorbisWavinfo(0xc0000000u, 44100, 2, &i));
	T_CHECK(!S_VorbisWavinfo(0x80000001u, 44100, 2, &i));
	/* the header saturates a long stream to 0xfffffffe */
	T_CHECK(!S_VorbisWavinfo(0xfffffffeu, 44100, 1, &i));
	T_CHECK(!S_VorbisWavinfo(0xfffffffeu, 44100, 2, &i));
	/* 2^31-1 frames of two channels is 2^32-2 shorts, 2^33-4 bytes */
	T_CHECK(!S_VorbisWavinfo(0x7fffffffu, 44100, 2, &i));
}

TEST(wave_vorbis_no_frames)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	/* a stream with no length (0 from stb_vorbis on error) */
	T_CHECK(!S_VorbisWavinfo(0, 44100, 1, &i));
}

TEST(wave_vorbis_bad_rate_or_channels)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	T_CHECK(!S_VorbisWavinfo(1000, 0, 1, &i));
	T_CHECK(!S_VorbisWavinfo(1000, -44100, 1, &i));
	T_CHECK(!S_VorbisWavinfo(1000, 999, 1, &i));
	T_CHECK(!S_VorbisWavinfo(1000, 192001, 1, &i));
	T_CHECK(!S_VorbisWavinfo(1000, 44100, 0, &i));
	T_CHECK(!S_VorbisWavinfo(1000, 44100, 3, &i));
	T_CHECK(!S_VorbisWavinfo(1000, 44100, -1, &i));
	T_CHECK(S_VorbisWavinfo(1000, 1000, 1, &i));
	T_CHECK(S_VorbisWavinfo(1000, 192000, 2, &i));
}

TEST(wave_vorbis_decoded)
{
	wavinfo_t i;

	memset(&i, 0, sizeof(i));
	T_CHECK(S_VorbisWavinfo(1000, 44100, 2, &i));
	/* fewer frames than the header promised: the samples shrink */
	T_CHECK(S_VorbisDecoded(&i, 600));
	T_EQ_INT(i.samples, 1200);
	/* none decoded: refused */
	T_CHECK(!S_VorbisDecoded(&i, 0));
	T_CHECK(!S_VorbisDecoded(&i, -1));
	/* more than the limit allows: refused, not wrapped */
	T_CHECK(!S_VorbisDecoded(&i, 1 << 30));
	T_CHECK(!S_VorbisDecoded(&i, INT_MAX));
	/* over the limit but still inside an int of bytes: only the cap
	   refuses it */
	T_CHECK(!S_VorbisDecoded(&i, (1 << 25) + 1));
	T_CHECK(S_VorbisDecoded(&i, 1 << 25));
}

TEST(wave_vorbis_decoded_runs_wavinfo_valid)
{
	wavinfo_t i;

	/* the decoded info goes through S_WavinfoValid: a field it refuses
	   is refused here too */
	memset(&i, 0, sizeof(i));
	T_CHECK(S_VorbisWavinfo(1000, 44100, 1, &i));
	i.rate = 0;
	T_CHECK(!S_VorbisDecoded(&i, 500));
	T_CHECK(S_VorbisWavinfo(1000, 44100, 1, &i));
	i.width = 4;
	T_CHECK(!S_VorbisDecoded(&i, 500));
	T_CHECK(S_VorbisWavinfo(1000, 44100, 1, &i));
	i.loopstart = 600;
	T_CHECK(!S_VorbisDecoded(&i, 500));
	T_CHECK(S_VorbisWavinfo(1000, 44100, 1, &i));
	T_CHECK(S_VorbisDecoded(&i, 500));
	T_EQ_INT(i.samples, 500);
}

/* ---- the total sound cache (FIX410) ---- */

TEST(wave_cache_total_bounded)
{
	int n = 0;
	int bytes = S_CACHE_MAX_BYTES;

	T_EQ_INT((int)S_CacheTotal(), 0);

	/* sounds of the most one sound may hold, until the bound */
	while (S_CacheReserve(bytes))
	{
		n++;
		T_CHECK(n <= 8);
		T_CHECK(S_CacheTotal() <= S_CACHE_TOTAL_MAX_BYTES);

		if (n > 8)
		{
			break;
		}
	}

	T_EQ_INT(n, S_CACHE_TOTAL_MAX_BYTES / S_CACHE_MAX_BYTES);
	T_CHECK(S_CacheTotal() == S_CACHE_TOTAL_MAX_BYTES);

	/* a refusal counts nothing, and a smaller sound is refused too */
	T_CHECK(!S_CacheReserve(1));
	T_CHECK(!S_CacheReserve(INT_MAX));
	T_CHECK(!S_CacheReserve(-1));
	T_CHECK(S_CacheTotal() == S_CACHE_TOTAL_MAX_BYTES);

	/* a release makes room for as much as it gave back */
	S_CacheRelease(4096);
	T_CHECK(!S_CacheReserve(4097));
	T_CHECK(S_CacheReserve(4096));

	while (n-- > 0)
	{
		S_CacheRelease(S_CACHE_MAX_BYTES);
	}

	S_CacheRelease(4096);
	T_EQ_INT((int)S_CacheTotal(), 0);

	/* more released than counted does not go below 0 */
	S_CacheRelease(100);
	T_EQ_INT((int)S_CacheTotal(), 0);
}

TEST(wave_cache_free_releases_once)
{
	sfx_t sfx;
	sfxcache_t *sc;

	memset(&sfx, 0, sizeof(sfx));
	sc = Z_Malloc(sizeof(sfxcache_t) + 1000);
	sc->bytes = 1000;
	T_CHECK(S_CacheReserve(1000));
	T_CHECK(S_CacheReserve(500));
	sfx.cache = sc;

	S_CacheFree(&sfx);
	T_CHECK(sfx.cache == NULL);
	T_EQ_INT((int)S_CacheTotal(), 500);

	/* a sound with no cache gives back nothing a second time */
	S_CacheFree(&sfx);
	T_EQ_INT((int)S_CacheTotal(), 500);

	S_CacheRelease(500);
	T_EQ_INT((int)S_CacheTotal(), 0);
}

/* ---- the sound cache across a map change (FIX410) ----
   The real S_Init, registration and S_StartSound of sound.c, over the
   SDL_Cache stub: every sound is a quarter of the bound. */

#define QUARTER (S_CACHE_TOTAL_MAX_BYTES / 4)

static void
write_sound(const char *name)
{
	wavspec_t s = stock(8, 1, 11025, 200);
	char path[MAX_QPATH];
	int full, len;
	byte *wav = build(&s, &full, &len);

	Com_sprintf(path, sizeof(path), "data/baseq2/sound/%s", name);
	t_write_file(path, wav, len);
	free(wav);
}

static void
sound_start(void)
{
	static const char *names[] = {
		"t410/a0.wav", "t410/a1.wav", "t410/a2.wav", "t410/a3.wav",
		"t410/a4.wav", "t410/a5.wav", "t410/b0.wav", "t410/b1.wav",
		"t410/b2.wav",
	};
	size_t i;

	FS_BuildGameSpecificSearchPath("");

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		write_sound(names[i]);
	}

	memset(&stub_sound, 0, sizeof(stub_sound));
	stub_sound.on = 1;
	stub_sound.bytes = QUARTER;
	S_Init();
}

static void
sound_end(void)
{
	S_Shutdown();
	memset(&stub_sound, 0, sizeof(stub_sound));
	T_CHECK(S_CacheTotal() == 0);
}

/* One map's registration of the n sounds of names. */
static void
register_map(const char **names, sfx_t **sfx, int n)
{
	int i;

	S_BeginRegistration();

	for (i = 0; i < n; i++)
	{
		sfx[i] = S_RegisterSound(names[i]);
	}

	S_EndRegistration();
	T_CHECK(S_CacheTotal() <= S_CACHE_TOTAL_MAX_BYTES);
}

/* Returns the sound that S_StartSound queued last, or NULL. */
static sfx_t *
play(sfx_t *sfx)
{
	sfx_t *queued;

	S_StopAllSounds();
	S_StartSound(NULL, -1, 0, sfx, 1, 1, 0);
	queued = (s_pendingplays.next == &s_pendingplays) ?
			NULL : s_pendingplays.next->sfx;
	S_StopAllSounds();
	return queued;
}

/* Map A fills the bound; map B keeps one of its sounds and adds three. */
TEST(wave_sound_map_change_releases)
{
	const char *a[] = { "t410/a0.wav", "t410/a1.wav", "t410/a2.wav", "t410/a3.wav" };
	const char *b[] = { "t410/a3.wav", "t410/b0.wav", "t410/b1.wav", "t410/b2.wav" };
	sfx_t *as[4], *bs[4];
	int i;

	sound_start();
	register_map(a, as, 4);

	for (i = 0; i < 4; i++)
	{
		T_CHECK(as[i]->cache != NULL);
	}

	T_CHECK(S_CacheTotal() == S_CACHE_TOTAL_MAX_BYTES);
	T_EQ_INT(stub_sound.tries, 4);

	register_map(b, bs, 4);

	for (i = 0; i < 4; i++)
	{
		T_CHECK(bs[i]->cache != NULL);
	}

	for (i = 0; i < 3; i++)
	{
		T_CHECK(as[i]->cache == NULL);
	}

	T_CHECK(S_CacheTotal() == S_CACHE_TOTAL_MAX_BYTES);
	/* the shared sound is not read again, nor is one of A's alone */
	T_EQ_INT(stub_sound.tries, 7);
	sound_end();
}

TEST(wave_sound_refused_once_per_map)
{
	const char *a[] = { "t410/a0.wav", "t410/a1.wav", "t410/a2.wav",
		"t410/a3.wav", "t410/a4.wav", "t410/a5.wav" };
	sfx_t *as[6], *bs[1];

	sound_start();
	register_map(a, as, 6);
	T_CHECK(as[3]->cache != NULL);
	T_CHECK(as[4]->cache == NULL);
	T_CHECK(as[5]->cache == NULL);
	T_EQ_INT(stub_sound.tries, 6);

	/* neither a play nor another registration in the map tries again */
	t_console_reset();
	T_CHECK(play(as[4]) == NULL);
	T_CHECK(play(as[4]) == NULL);
	T_CHECK(S_RegisterSound(a[4]) == as[4]);
	T_EQ_INT(stub_sound.tries, 6);
	T_EQ_STR(t_console(), "");

	/* the next map registers one of the two and plays the other */
	register_map(a + 4, bs, 1);
	T_CHECK(bs[0]->cache != NULL);
	T_CHECK(as[5]->cache == NULL);
	T_EQ_INT(stub_sound.tries, 7);
	T_CHECK(play(as[5]) == as[5]);
	T_EQ_INT(stub_sound.tries, 8);
	T_CHECK(S_CacheTotal() == 2 * QUARTER);
	sound_end();
}

/* A player's own sound (S_RegisterSexedSound) is found in the table by
   its name and not registered again: its first play after the change
   loads it and is heard. */
TEST(wave_sound_of_an_earlier_map_plays)
{
	const char *a[] = { "t410/a0.wav" };
	const char *b[] = { "t410/b0.wav" };
	sfx_t *as[1], *bs[1];

	sound_start();
	register_map(a, as, 1);
	register_map(b, bs, 1);
	T_CHECK(as[0]->cache == NULL);
	T_CHECK(S_CacheTotal() == QUARTER);
	T_CHECK(play(as[0]) == as[0]);
	T_CHECK(as[0]->cache != NULL);
	T_CHECK(S_CacheTotal() == 2 * QUARTER);
	sound_end();
}

/* Only the bound marks a sound as refused: an unusable file and a
   missing one are tried at every play, as they were before the bound. */
TEST(wave_sound_unusable_is_tried_again)
{
	const char *a[] = { "t410/a0.wav", "t410/late.wav" };
	sfx_t *as[2];

	sound_start();
	stub_sound.bytes = 0;
	register_map(a, as, 2);
	T_EQ_INT(stub_sound.tries, 1);
	T_CHECK(play(as[0]) == NULL);
	T_EQ_INT(stub_sound.tries, 2);
	T_CHECK(play(as[1]) == NULL);
	T_EQ_INT(stub_sound.tries, 2);

	stub_sound.bytes = QUARTER;
	write_sound("t410/late.wav");
	T_CHECK(play(as[0]) == as[0]);
	T_CHECK(play(as[1]) == as[1]);
	sound_end();
}

/* A channel does not go on with a sound whose samples were freed; one
   the new map registered again plays on. */
TEST(wave_sound_map_change_stops_channel)
{
	const char *a[] = { "t410/a0.wav", "t410/a1.wav" };
	sfx_t *as[2], *bs[1];

	sound_start();
	register_map(a, as, 2);
	channels[0].sfx = as[0];
	channels[1].sfx = as[1];
	register_map(a + 1, bs, 1);
	T_CHECK(channels[0].sfx == NULL);
	T_CHECK(channels[1].sfx == as[1]);
	T_CHECK(as[1]->cache != NULL);
	sound_end();
}

/* ---- a map change that is short of room in the table (FIX433) ----
   S_EndRegistration takes the sounds the new map did not register out of
   the table and frees the file name of an alias, the name a player's own
   sound falls back to. */

/* the sounds of map A and of map B: with the alias they fill all 512
   entries (MAX_SFX), since the first two are the same in both */
#define FULL_A 255
#define FULL_B 258

static sfx_t *full_a[FULL_A], *full_b[FULL_B];

/* Registers "*pain.wav", t410/a0.wav and then names of this map alone:
   n sounds in all. */
static void
register_full(char map, sfx_t **sfx, int n)
{
	char name[MAX_QPATH];
	int i;

	S_BeginRegistration();
	sfx[0] = S_RegisterSound("*pain.wav");
	sfx[1] = S_RegisterSound("t410/a0.wav");

	for (i = 2; i < n; i++)
	{
		Com_sprintf(name, sizeof(name), "t433/%c%i.wav", map, i);
		sfx[i] = S_RegisterSound(name);
		T_CHECK(sfx[i] != NULL);
	}

	S_EndRegistration();
}

/* Map A. Its sounds are small, and three have a file: the one the alias
   stands for, t410/a0.wav and t433/a2.wav. */
static void
full_start(void)
{
	sound_start();
	stub_sound.bytes = 1000;
	s_numchannels = MAX_CHANNELS;
	write_sound("player/male/pain.wav");
	write_sound("t433/a2.wav");
	register_full('a', full_a, FULL_A);
}

/* Plays the player's own sound and returns its entry, an alias. */
static sfx_t *
play_alias(void)
{
	sfx_t *alias = play(full_a[0]);

	T_REQUIRE(alias != NULL);
	T_CHECK(alias->truename != NULL);
	return alias;
}

static int
pending(void)
{
	const playsound_t *ps;
	int n = 0;

	for (ps = s_pendingplays.next; ps != &s_pendingplays; ps = ps->next)
	{
		n++;
	}

	return n;
}

/* Queues the n sounds of sfx in turn until no playsound is free, and
   returns how many are pending. */
static int
queue_all(sfx_t **sfx, int n)
{
	int i, before;

	for (i = 0; ; i++)
	{
		before = pending();
		S_StartSound(NULL, -1, 0, sfx[i % n], 1, 1, 0);

		if (pending() == before)
		{
			return before;
		}
	}
}

/* Every playsound and every channel is in use, by the alias, by a sound
   the new map leaves out and by one it registers again. */
TEST(wave_sound_full_table_drops_pending)
{
	sfx_t *played[3], *alias;
	const playsound_t *ps;
	int i, all, kept = 0;

	full_start();
	alias = play_alias();
	played[0] = alias;
	played[1] = full_a[1];
	played[2] = full_a[2];
	all = queue_all(played, 3);
	T_CHECK(all > MAX_CHANNELS);

	for (ps = s_pendingplays.next; ps != &s_pendingplays; ps = ps->next)
	{
		kept += (ps->sfx == full_a[1]);
	}

	for (i = 0; i < MAX_CHANNELS; i++)
	{
		channels[i].sfx = played[i % 3];
	}

	register_full('b', full_b, FULL_B);
	T_CHECK(full_b[1] == full_a[1]);
	T_CHECK(alias->name[0] == 0);
	T_CHECK(full_a[2]->name[0] == 0);

	for (i = 0; i < MAX_CHANNELS; i++)
	{
		T_CHECK(channels[i].sfx == ((i % 3 == 1) ? full_a[1] : NULL));
	}

	/* what stays is the sound that stayed, and it plays */
	T_EQ_INT(pending(), kept);
	memset(channels, 0, sizeof(channels));
	t_console_reset();

	while (s_pendingplays.next != &s_pendingplays)
	{
		T_CHECK(s_pendingplays.next->sfx == full_a[1]);
		S_IssuePlaysound(s_pendingplays.next);
	}

	T_EQ_STR(t_console(), "");
	T_CHECK(channels[0].sfx == full_a[1]);
	T_CHECK(full_a[1]->cache != NULL);

	/* and every playsound is free again */
	T_EQ_INT(queue_all(&full_a[1], 1), all);
	sound_end();
}

/* The client may still hold a removed sound: CL_RegisterSounds stops at
   the first empty configstring and leaves the later pointers of
   cl.sound_precache as they were. Such a sound is silent. */
TEST(wave_sound_removed_alias_is_silent)
{
	sfx_t *alias;
	int tries;

	full_start();
	alias = play_alias();
	register_full('b', full_b, FULL_B);
	T_CHECK(alias->name[0] == 0);
	T_CHECK(alias->truename == NULL);
	tries = stub_sound.tries;
	T_CHECK(play(alias) == NULL);
	T_CHECK(alias->cache == NULL);
	T_EQ_INT(stub_sound.tries, tries);
	sound_end();
}

/* With room in the table a sound the new map leaves out stays in it, and
   a pending one is loaded again when its turn comes. */
TEST(wave_sound_map_change_keeps_pending)
{
	const char *b[] = { "t410/b0.wav" };
	sfx_t *alias, *bs[1];

	full_start();
	alias = play_alias();
	S_StartSound(NULL, -1, 0, alias, 1, 1, 0);
	register_map(b, bs, 1);
	T_CHECK(alias->cache == NULL);
	T_EQ_INT(pending(), 1);

	/* no T_REQUIRE: the sound system would stay started for the tests after this one */
	if (pending() == 1)
	{
		S_IssuePlaysound(s_pendingplays.next);
		T_EQ_INT(pending(), 0);
		T_CHECK(channels[0].sfx == alias);
		T_CHECK(alias->cache != NULL);
	}

	sound_end();
}

/* ---- the silenced muzzle flash and a reused entry (FIX448) ----
   With s_ps_sorting 3 S_IssuePlaysound leaves out a sound whose entry
   S_LoadSound marked as the silenced muzzle flash. */

#define FLASH "weapons/blastf1a.wav"

/* One millisecond long, which counts as silence. */
static void
write_flash(void)
{
	wavspec_t s = stock(8, 1, 11025, 11);
	int full, len;
	byte *wav = build(&s, &full, &len);

	t_write_file("data/baseq2/sound/" FLASH, wav, len);
	free(wav);
}

/* Starts sfx and issues it. Returns the sound on a channel, or NULL. */
static sfx_t *
heard(sfx_t *sfx)
{
	int i;

	S_StopAllSounds();
	S_StartSound(NULL, -1, 0, sfx, 1, 1, 0);
	T_REQUIRE(pending() == 1);
	S_IssuePlaysound(s_pendingplays.next);
	T_EQ_INT(pending(), 0);

	for (i = 0; i < MAX_CHANNELS; i++)
	{
		if (channels[i].sfx)
		{
			return channels[i].sfx;
		}
	}

	return NULL;
}

/* The flash, registered first, has entry 0 and map A does not register
   it: the change to map B, short of room, removes it. */
static sfx_t *
flash_start(void)
{
	sfx_t *flash;

	sound_start();
	stub_sound.bytes = 1000;
	s_numchannels = MAX_CHANNELS;
	Cvar_Set("s_ps_sorting", "3");
	write_flash();
	write_sound("player/male/pain.wav");
	flash = S_RegisterSound(FLASH);
	T_REQUIRE(flash != NULL);
	T_CHECK(heard(flash) == NULL);
	register_full('a', full_a, FULL_A - 1);
	return flash;
}

static void
flash_end(void)
{
	Cvar_Set("s_ps_sorting", "1");
	sound_end();
}

TEST(wave_sound_silenced_flash_left_out)
{
	sfx_t *flash = flash_start();

	/* loaded again after a map change, in the same entry */
	T_CHECK(heard(flash) == NULL);

	/* and played with the other sortings */
	Cvar_Set("s_ps_sorting", "2");
	T_CHECK(heard(flash) == flash);
	flash_end();
}

TEST(wave_sound_alias_on_silenced_entry_heard)
{
	sfx_t *flash = flash_start(), *alias;

	register_full('b', full_b, FULL_B);
	T_CHECK(flash->name[0] == 0);
	/* the player's own sound takes the free entry */
	alias = heard(full_a[0]);
	T_REQUIRE(alias == flash);
	T_CHECK(alias->truename != NULL);
	flash_end();
}

TEST(wave_sound_plain_on_silenced_entry_heard)
{
	sfx_t *flash = flash_start(), *plain;

	register_full('b', full_b, FULL_B);
	T_CHECK(flash->name[0] == 0);
	plain = S_RegisterSound("t410/b0.wav");
	T_REQUIRE(plain == flash);
	T_CHECK(heard(plain) == plain);
	flash_end();
}

/* Map B removes the flash, map C registers it again: it is in another
   entry, and the one it had first is an alias's. */
TEST(wave_sound_silenced_flash_two_map_changes)
{
	const char *c[] = { "*pain.wav", FLASH };
	sfx_t *flash = flash_start(), *sfx[2];

	register_full('b', full_b, FULL_B);
	T_CHECK(flash->name[0] == 0);
	T_CHECK(heard(full_a[0]) == flash);

	register_map(c, sfx, 2);
	T_CHECK(sfx[1] != flash);
	T_CHECK(heard(sfx[1]) == NULL);
	T_CHECK(flash->name[0] == 0);
	T_CHECK(heard(sfx[0]) == flash);
	flash_end();
}

/* A pak with the one entry "sound/", which is what a nameless entry
   would be loaded from, holding a WAV. */
static void
write_nameless_pak(const char *relpath)
{
	wavspec_t s = stock(8, 1, 11025, 200);
	int full, len;
	byte *wav = build(&s, &full, &len);
	byte *pak = calloc(1, 12 + len + 64);

	memcpy(pak, "PACK", 4);
	put32(pak + 4, 12 + len);
	put32(pak + 8, 64);
	memcpy(pak + 12, wav, len);
	memcpy(pak + 12 + len, "sound/", 6);
	put32(pak + 12 + len + 56, 12);
	put32(pak + 12 + len + 60, len);
	t_write_file(relpath, pak, 12 + len + 64);
	free(wav);
	free(pak);
}

/* The client may still hold a removed sound. Its entry never gets
   samples: a channel on it would outlive them when the entry is taken. */
TEST(wave_sound_removed_entry_is_not_loaded)
{
	sfx_t *flash = flash_start(), *plain;
	int tries;

	register_full('b', full_b, FULL_B);
	T_CHECK(flash->name[0] == 0);
	write_nameless_pak("data/t448nameless/pak0.pak");
	FS_BuildGameSpecificSearchPath("t448nameless");
	T_REQUIRE(FS_LoadFile("sound/", NULL) > 0);
	tries = stub_sound.tries;
	t_console_reset();
	T_CHECK(play(flash) == NULL);
	T_CHECK(flash->cache == NULL);
	T_EQ_INT(stub_sound.tries, tries);
	T_EQ_STR(t_console(), "");
	plain = S_RegisterSound("t410/b0.wav");
	T_REQUIRE(plain == flash);
	T_CHECK(heard(plain) == plain);
	FS_BuildGameSpecificSearchPath("");
	flash_end();
}

/* ---- the count and the bound of the table ---- */

/* Registers n names that no other call here uses; returns how many got
   an entry. */
static int
register_new(char map, sfx_t **sfx, int n)
{
	char name[MAX_QPATH];
	int i;

	for (i = 0; i < n; i++)
	{
		Com_sprintf(name, sizeof(name), "t448/%c%i.wav", map, i);
		sfx[i] = S_RegisterSound(name);

		if (!sfx[i])
		{
			break;
		}
	}

	return i;
}

/* One map that registers the n sounds of sfx again. */
static void
register_again(sfx_t **sfx, int n)
{
	int i;

	S_BeginRegistration();

	for (i = 0; i < n; i++)
	{
		T_REQUIRE(S_RegisterSound(sfx[i]->name) == sfx[i]);
	}

	S_EndRegistration();
}

/* An entry that is taken again is not counted twice: the table would be
   short of room too early, and in the end its walks would leave it. */
TEST(wave_sound_reused_entry_counted_once)
{
	static sfx_t *a[400], *c[50];

	sound_start();
	S_BeginRegistration();
	T_EQ_INT(register_new('a', a, 400), 400);
	S_EndRegistration();

	/* 400 entries and 112 sounds are 512: the other 288 are removed */
	register_again(a, 112);
	T_CHECK(a[112]->name[0] == 0);

	S_BeginRegistration();
	T_EQ_INT(register_new('c', c, 50), 50);
	S_EndRegistration();

	/* 400 and 80 leave room, so the 50 of the last map stay */
	register_again(a, 80);
	T_CHECK(c[0]->name[0] != 0);
	T_CHECK(c[49]->name[0] != 0);
	sound_end();
}

/* the entries of the table, MAX_SFX in sound.c */
#define TABLE_SFX 512

/* A full table gives each removed entry once more, and no more. */
TEST(wave_sound_full_table_reuses_removed_entries)
{
	static sfx_t *a[TABLE_SFX + 1], *b[TABLE_SFX];

	sound_start();
	S_BeginRegistration();
	T_EQ_INT(register_new('a', a, TABLE_SFX + 1), TABLE_SFX);
	S_EndRegistration();

	register_again(a, 100);
	S_BeginRegistration();
	T_EQ_INT(register_new('b', b, TABLE_SFX), TABLE_SFX - 100);
	S_EndRegistration();
	sound_end();
}
