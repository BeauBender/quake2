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
 * The cache of skinned MD5 frames (TASK270 slice 2),
 * src/client/refresh/metal/rm_md5cache.c, as a step function: sequences
 * of calls over views, its bounds at a file's caps, what it evicts and
 * what it never does, and that it frees what it took.
 *
 * =======================================================================
 */

#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_md5cache.h"

static rm_md5_cache_t c;
static const char models[200];   /* their addresses are the models */

/* a frame of n bytes, written with its name; the answer, and the data in *d */
static rm_md5c_t
t_get(int model, int frame, size_t n, unsigned long work, float **d)
{
	const rm_md5c_t r = rm_md5c_get(&c, &models[model], frame, n, work, d);

	if (r == RM_MD5C_MISS)
	{
		(*d)[0] = (float)model;
		(*d)[n / sizeof(float) - 1] = (float)frame;
	}

	return r;
}

/* the slots' bytes are the total, and under the cap */
static int
t_sound(void)
{
	size_t sum = 0;
	int i;

	for (i = 0; i < RM_MD5C_SLOTS; i++)
	{
		sum += c.slot[i].bytes;
	}

	return (sum == c.bytes) && (sum <= RM_MD5C_BYTES) && (c.work <= RM_MD5C_WORK);
}

static void
t_empty(void)
{
	int i;

	for (i = 0; i < (int)sizeof(models); i++)
	{
		rm_md5c_drop(&c, &models[i]);
	}
}

static void
t_start(void)
{
	t_empty();
	memset(&c, 0, sizeof(c));
	rm_md5c_view(&c);
}

TEST(rm_md5cache_one_skinning_a_frame)
{
	float *a, *b, *d;

	t_start();
	/* two entities of one model in other frames, another model in the first one's */
	T_EQ_INT(t_get(1, 7, 64, 10, &a), RM_MD5C_MISS);
	T_EQ_INT(t_get(1, 8, 64, 10, &b), RM_MD5C_MISS);
	T_EQ_INT(t_get(2, 7, 64, 10, &d), RM_MD5C_MISS);
	T_CHECK((a != b) && (a != d) && (b != d));
	/* the raster after the ray-traced scene, and the next view's motion: no work */
	T_EQ_INT(t_get(1, 7, 64, 10, &d), RM_MD5C_HIT);
	T_CHECK((d == a) && (d[0] == 1) && (d[15] == 7));
	T_EQ_INT(c.work, 30);
	rm_md5c_view(&c);
	T_EQ_INT(t_get(1, 8, 64, 10, &d), RM_MD5C_HIT);
	T_CHECK((d == b) && (d[0] == 1) && (d[15] == 8));
	T_EQ_INT(c.work, 0);
	T_EQ_INT(c.skinned, 3);
	T_EQ_INT(c.reused, 2);
	T_EQ_INT(c.busiest, 30);
	/* no model, no bytes */
	T_EQ_INT(rm_md5c_get(&c, NULL, 0, 64, 1, &d), RM_MD5C_FULL);
	T_CHECK(d == NULL);
	T_EQ_INT(t_get(1, 9, 0, 1, &d), RM_MD5C_FULL);
	t_empty();
}

TEST(rm_md5cache_slots_and_oldest_first)
{
	float *d, *first = NULL;
	int i;

	t_start();

	/* every slot in one view: the next frame is refused, and nothing has gone for it */
	for (i = 0; i < RM_MD5C_SLOTS; i++)
	{
		T_CHECK(t_get(1, i, 16, 1, &d) == RM_MD5C_MISS);
		first = i ? first : d;
	}

	T_EQ_INT(t_get(1, 9999, 16, 1, &d), RM_MD5C_FULL);
	T_CHECK(d == NULL);
	T_EQ_INT(c.evicted, 0);
	T_EQ_INT(c.refused, 1);
	T_EQ_INT(t_get(1, 0, 16, 1, &d), RM_MD5C_HIT);
	T_CHECK((d == first) && (d[0] == 1) && (d[3] == 0));

	/* the next view touches all but frames 5 and 300, the one after all but 300: 300 is the oldest */
	rm_md5c_view(&c);

	for (i = 0; i < RM_MD5C_SLOTS; i++)
	{
		T_CHECK((i == 5) || (i == 300) || (t_get(1, i, 16, 1, &d) == RM_MD5C_HIT));
	}

	rm_md5c_view(&c);
	T_EQ_INT(t_get(1, 5, 16, 1, &d), RM_MD5C_HIT);
	rm_md5c_view(&c);
	T_EQ_INT(t_get(2, 0, 16, 1, &d), RM_MD5C_MISS);
	T_EQ_INT(c.evicted, 1);
	T_EQ_INT(t_get(1, 5, 16, 1, &d), RM_MD5C_HIT);
	T_EQ_INT(t_get(1, 299, 16, 1, &d), RM_MD5C_HIT);
	T_EQ_INT(t_get(1, 300, 16, 1, &d), RM_MD5C_MISS);   /* it left and comes back: skinned again */
	T_CHECK(t_sound());
	t_empty();
}

TEST(rm_md5cache_bytes)
{
	const size_t big = (size_t)32768 * 6 * sizeof(float);   /* a frame at the draw's cap */
	const int fit = (int)(RM_MD5C_BYTES / big);
	float *d, *keep;
	int i;

	t_start();

	for (i = 0; i < fit; i++)
	{
		T_CHECK(t_get(1, i, big, 1, &d) == RM_MD5C_MISS);
	}

	T_EQ_INT(t_get(1, i, big, 1, &d), RM_MD5C_FULL);
	T_EQ_INT(c.evicted, 0);
	/* a small one still goes in beside them */
	T_EQ_INT(t_get(2, 0, 64, 1, &d), RM_MD5C_MISS);
	/* the next view holds one of them: a big one takes one old one's place, not more */
	rm_md5c_view(&c);
	T_EQ_INT(t_get(1, 0, big, 1, &keep), RM_MD5C_HIT);
	T_EQ_INT(t_get(3, 0, big, 1, &d), RM_MD5C_MISS);
	T_EQ_INT(c.evicted, 1);
	T_EQ_INT(t_get(1, 0, big, 1, &d), RM_MD5C_HIT);
	T_CHECK((d == keep) && (keep[0] == 1) && (keep[big / sizeof(float) - 1] == 0));
	T_CHECK(t_sound());
	/* more than it can ever hold */
	rm_md5c_view(&c);
	T_EQ_INT(t_get(1, 7777, RM_MD5C_BYTES + 4, 1, &d), RM_MD5C_FULL);
	T_EQ_INT(t_get(1, 7777, (size_t)-4, 1, &d), RM_MD5C_FULL);
	T_EQ_INT(c.evicted, 1);
	T_CHECK(t_sound());
	t_empty();
	T_EQ_INT(c.bytes, 0);
}

TEST(rm_md5cache_work_at_the_caps)
{
	/*
	 * a model at every cap of the parser and the one draw of before TASK415: 16384 vertices of 16 weights, 16384
	 * triangles; a view skins 113 frames of it, sixteen times the seven of before, for the rounder models
	 */
	const unsigned long work = 16384ul + 16384ul * 16 + 16384ul;
	unsigned long done = 0;
	float *d;
	int i, k;

	t_start();

	/* its frames, small in bytes, for the two frames of 128 entities, in three views */
	for (k = 0; k < 3; k++)
	{
		done = 0;

		for (i = 0; i < 256; i++)
		{
			if (t_get(1, 1000 * k + i, 64, work, &d) == RM_MD5C_MISS)
			{
				done += work;
			}
		}

		T_EQ_INT(done / work, 113);
		T_CHECK((done <= RM_MD5C_WORK) && (c.busiest == done));
		/* what the view has is free; less work still fits, and no more than is left */
		T_EQ_INT(t_get(1, 1000 * k, 64, work, &d), RM_MD5C_HIT);
		T_EQ_INT(t_get(2, 1000 * k, 64, RM_MD5C_WORK - done + 1, &d), RM_MD5C_FULL);
		T_EQ_INT(t_get(2, 1000 * k, 64, RM_MD5C_WORK - done, &d), RM_MD5C_MISS);
		T_EQ_INT(t_get(3, 1000 * k, 64, 1, &d), RM_MD5C_FULL);
		c.busiest = 0;
		rm_md5c_view(&c);
	}

	T_EQ_INT(t_get(1, 1, 64, RM_MD5C_WORK + 1, &d), RM_MD5C_HIT);
	T_EQ_INT(t_get(4, 1, 64, RM_MD5C_WORK + 1, &d), RM_MD5C_FULL);
	T_EQ_INT(t_get(4, 1, 64, ~0ul, &d), RM_MD5C_FULL);
	t_empty();
}

TEST(rm_md5cache_forget_drop_restart)
{
	float *a, *b, *d;

	t_start();
	T_EQ_INT(t_get(1, 1, 64, 1, &a), RM_MD5C_MISS);
	T_EQ_INT(t_get(1, 2, 128, 1, &b), RM_MD5C_MISS);
	T_EQ_INT(t_get(2, 1, 256, 1, &d), RM_MD5C_MISS);
	/* a frame that could not be skinned is not there */
	rm_md5c_forget(&c, a);
	rm_md5c_forget(&c, NULL);
	T_EQ_INT(c.bytes, 384);
	T_EQ_INT(t_get(1, 1, 64, 1, &a), RM_MD5C_MISS);
	/* a model that goes takes its own frames alone, and another at its address starts anew */
	rm_md5c_drop(&c, &models[1]);
	rm_md5c_drop(&c, NULL);
	T_EQ_INT(c.bytes, 256);
	T_EQ_INT(t_get(2, 1, 256, 1, &a), RM_MD5C_HIT);
	T_CHECK(a == d);
	T_EQ_INT(t_get(1, 2, 64, 1, &b), RM_MD5C_MISS);
	/* every model gone, as at a renderer restart: nothing is held, and it starts again */
	t_empty();
	T_EQ_INT(c.bytes, 0);
	T_EQ_INT(t_get(1, 2, 64, 1, &b), RM_MD5C_MISS);
	T_CHECK(t_sound());
	t_empty();
}

/*
 * A long sequence against what a view is promised: a frame it got keeps
 * its place and its contents to the view's end, and the totals stay sound.
 */
TEST(rm_md5cache_long_sequence)
{
	static struct { int model, frame; float *d; } mine[RM_MD5C_SLOTS + 1];
	unsigned long seed = 12345, hits = 0, refused = 0;
	int v, i, k, n;

	t_start();

	for (v = 0; v < 400; v++)
	{
		rm_md5c_view(&c);

		for (n = 0, i = 0; i < 300; i++)
		{
			float *d;
			int model, frame;
			size_t size;
			rm_md5c_t r;

			seed = (seed * 1103515245ul + 12345ul) & 0x7ffffffful;
			model = (int)((seed >> 8) % 20);
			frame = (int)((seed >> 14) % 40) + v / 4;   /* the frames move on, as an animation's */
			size = (size_t)(model + 1) * 32768;
			r = t_get(model, frame, size, 2000, &d);
			hits += r == RM_MD5C_HIT;
			refused += r == RM_MD5C_FULL;

			if (r == RM_MD5C_FULL)
			{
				continue;
			}

			T_CHECK((d[0] == (float)model) && (d[size / sizeof(float) - 1] == (float)frame));

			if (r == RM_MD5C_MISS)
			{
				mine[n].model = model;
				mine[n].frame = frame;
				mine[n++].d = d;
			}
		}

		for (k = 0; k < n; k++)
		{
			float *d;

			T_CHECK((t_get(mine[k].model, mine[k].frame, 4, 1, &d) == RM_MD5C_HIT) && (d == mine[k].d) &&
					(d[0] == (float)mine[k].model));
		}

		T_CHECK(t_sound());
	}

	/* the sequence reaches every answer */
	T_CHECK(hits && refused && c.evicted);
	t_empty();
	T_EQ_INT(c.bytes, 0);
}
