/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What a Retro frame shows (TASK186), on the GPU: the real back end and
 * its shader library on a layer without a window, 64 by 64 pixels read
 * back and held byte for byte to common/mtl_retro_math.h on the CPU. The
 * 2D layer goes through the dither, the filter of the board and the curve;
 * a view goes through them once, whatever the 2D layer draws beside it or
 * over it; a stock frame through none. Without a Metal device it says so
 * and passes. It needs no ray tracing.
 *
 * Usage: rmb_retro_probe <the directory of ref_metal.metallib>. Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rmb.h"
#include "common/mtl_matrix.h"
#include "common/mtl_retro_math.h"

#define SIDE 64
#define VIEW_H 40   /* the view's rectangle: the full width, the upper 40 rows */

typedef unsigned char pic_t[SIDE][SIDE][3];   /* red first */

static int checks, failures;
static unsigned char px[SIDE * SIDE * 4];
static float ident[16];

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

static void
begin(void)
{
	static const float black[4] = { 0, 0, 0, 1 };

	CHECK(rmb_frame_begin(SIDE, SIDE, SIDE, SIDE, black));
}

/* the last frame, or in one what it would show now */
static void
take(pic_t out)
{
	int x, y, c;

	memset(px, 0, sizeof(px));
	CHECK(rmb_read(px, sizeof(px)));

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (c = 0; c < 3; c++)
			{
				out[y][x][c] = px[(y * SIDE + x) * 4 + 2 - c];
			}
		}
	}
}

static int
same(pic_t a, pic_t b)
{
	return !memcmp(a, b, sizeof(pic_t));
}

/* the rectangle of the frame filled with the texture tex, one texel a pixel, at the opacity alpha; tex 0: black */
static void
patch(int tex, int x, int y, int w, int h, float alpha)
{
	static const float at[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
	rmb_vert2d_t v[4];
	int i;

	memset(v, 0, sizeof(v));

	for (i = 0; i < 4; i++)
	{
		const float px_x = x + at[i][0] * w, px_y = y + at[i][1] * h;

		v[i].pos[0] = px_x / SIDE * 2 - 1;
		v[i].pos[1] = 1 - px_y / SIDE * 2;
		v[i].pos[3] = 1;
		v[i].uv[0] = px_x / SIDE;
		v[i].uv[1] = px_y / SIDE;
		v[i].color[0] = v[i].color[1] = v[i].color[2] = (tex != 0) ? 1 : 0;
		v[i].color[3] = alpha;
	}

	CHECK(rmb_draw_2d(rm_pipe_2d(tex ? RM_TEXENV_MODULATE : RM_TEXENV_UNTEXTURED, 0, alpha < 1), tex,
			RMB_SAMPLER(RMB_SMP_NEAREST, 1), 0, v, 4, ident));
}

/* one of two pictures: slopes with steps in them, which a filter smooths, and hard edges, which it leaves */
static int
texture(int which, pic_t p)
{
	static unsigned char t[SIDE * SIDE * 4];
	int x, y, c;

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (c = 0; c < 3; c++)
			{
				const int slope = (which ? (y * 3 + x * (c + 1)) : (x * 3 + y * (c + 1))) + ((x ^ y) & 3) * 3;

				p[y][x][c] = (unsigned char)((((x / 8 + y / 8 + which) & 3) == 0) ? 230 - 20 * c : (slope & 255));
				t[(y * SIDE + x) * 4 + c] = p[y][x][c];
			}

			t[(y * SIDE + x) * 4 + 3] = 255;
		}
	}

	return rmb_texture_upload(0, t, SIDE, SIDE, 0, 1);
}

/* the CPU's passes over in: the frame buffer's levels, unless done has the pixel (NULL: none), and the filter in the rows 0 to h - 1 */
static void
board_does(pic_t in, unsigned char done[SIDE][SIDE], int board, int h, pic_t out)
{
	static pic_t held;
	int x, y, c, k;

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (c = 0; c < 3; c++)
			{
				held[y][x][c] = (done && done[y][x]) ? in[y][x][c] :
					(unsigned char)mtl_retro_quant(in[y][x][c], (c == 1) ? 6 : 5, mtl_retro_bayer((unsigned)x, (unsigned)y));
			}
		}
	}

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (c = 0; c < 3; c++)
			{
				unsigned n[3];

				for (k = 0; k < 3; k++)
				{
					const int tx = x + (int)mtl_retro_tap_x(board, k), ty = y + (int)mtl_retro_tap_y(board, k);

					n[k] = held[(ty < h) ? ty : h - 1][(tx < SIDE) ? tx : SIDE - 1][c];
				}

				out[y][x][c] = ((board == MTL_RETRO_NO_FILTER) || (done && done[y][x])) ? held[y][x][c] :
					(unsigned char)mtl_retro_filter(board, c, held[y][x][c], n[0], n[1], n[2]);
			}
		}
	}
}

/* how many bytes of the frame are not in to the power expo; one that lies between two levels may be either */
static int
off_curve(pic_t in, pic_t frame, float expo)
{
	int x, y, c, bad = 0;

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (c = 0; c < 3; c++)
			{
				const float want = powf(in[y][x][c] / 255.0f, expo) * 255.0f;

				bad += fabsf(frame[y][x][c] - want) > 0.505f;
			}
		}
	}

	return bad;
}

/* the view: the texture in the upper rows, finished as rm_main.c does it */
static void
view(int tex, int board)
{
	patch(tex, 0, 0, SIDE, VIEW_H, 1);
	CHECK(rmb_retro_pass(0, 0, SIDE, VIEW_H, board));
}

static void
frames(int board, float expo)
{
	static unsigned char done[SIDE][SIDE];
	static pic_t world, hud, frame, want, alone, mixed, seen;
	const int t_world = texture(0, world), t_hud = texture(1, hud);
	int x, y, moved = 0;

	/* a frame of the 2D layer alone: a menu with no game, a video */
	rmb_retro_frame_set(1, board, expo);
	begin();
	patch(t_hud, 0, 0, SIDE, SIDE, 1);
	rmb_frame_end();
	take(frame);
	board_does(hud, NULL, board, SIDE, want);
	CHECK(off_curve(want, frame, expo) == 0);

	/* a view and nothing over it: through the passes once, and the black below it stays */
	begin();
	view(t_world, board);
	rmb_frame_end();
	take(alone);
	memset(want, 0, sizeof(want));
	board_does(world, NULL, board, VIEW_H, want);
	CHECK(off_curve(want, alone, expo) == 0);

	/* the same with a picture that covers a part of it: only that part changes */
	begin();
	view(t_world, board);
	patch(t_hud, 10, 20, 30, 36, 1);
	take(seen);   /* a screenshot within the frame is the picture so far, and the frame goes on */
	rmb_frame_end();
	take(frame);
	CHECK(same(seen, frame));
	memcpy(mixed, want, sizeof(mixed));
	memset(done, 0, sizeof(done));

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			const int over = (x >= 10) && (x < 40) && (y >= 20) && (y < 56);

			done[y][x] = (y < VIEW_H) && !over;
			moved += !over && memcmp(alone[y][x], frame[y][x], 3);

			if (over)
			{
				memcpy(mixed[y][x], hud[y][x], 3);
			}
		}
	}

	CHECK(moved == 0);
	board_does(mixed, done, board, SIDE, want);
	CHECK(off_curve(want, frame, expo) == 0);

	/* the dark that a menu lays over a game: blended before the curve, so it is the curve of the darker picture */
	begin();
	view(t_world, board);
	patch(0, 0, 0, SIDE, SIDE, 0.6f);
	rmb_retro_frame_set(1, MTL_RETRO_NO_FILTER, 1);   /* of the frames to come, and this one's last pass */
	rmb_frame_end();
	take(mixed);
	memset(want, 0, sizeof(want));
	board_does(world, NULL, board, VIEW_H, want);

	for (moved = 0, y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			for (int c = 0; c < 3; c++)
			{
				const unsigned dark = (unsigned)(want[y][x][c] * 0.4f + 0.5f), bits = (c == 1) ? 6 : 5;
				const unsigned rank = mtl_retro_bayer((unsigned)x, (unsigned)y);

				/* the blend may round either way */
				moved += (mixed[y][x][c] != mtl_retro_quant(dark, bits, rank)) &&
					(mixed[y][x][c] != mtl_retro_quant(dark + 1, bits, rank)) &&
					(mixed[y][x][c] != mtl_retro_quant(dark ? dark - 1 : 0, bits, rank));
			}
		}
	}

	CHECK(moved == 0);

	/* and stock again: what is drawn is what is shown */
	rmb_retro_frame_set(0, board, expo);
	begin();
	patch(t_hud, 0, 0, SIDE, SIDE, 1);
	rmb_frame_end();
	take(frame);
	CHECK(same(hud, frame));
	rmb_texture_free(t_world);
	rmb_texture_free(t_hud);
}

int
main(int argc, char **argv)
{
	@autoreleasepool
	{
		CAMetalLayer *layer = [CAMetalLayer layer];
		char err[256] = "";
		rmb_caps_t caps;
		rmb_stats_t stats;
		rm_ledger_t ledger;
		int vsync;

		if (argc != 2)
		{
			return 2;
		}

		if (!rmb_open(&caps, err, sizeof(err)))
		{
			printf("rmb_retro_probe: skipped: %s\n", err);
			return 0;
		}

		mtl_mat_identity(ident);

		if (!rmb_resources_open(argv[1], err, sizeof(err)))
		{
			printf("rmb_retro_probe: %s\n", err);
			return 1;
		}

		/* with display sync the frame ends in its own target, without it in one that the present reads */
		for (vsync = 0; vsync < 2; vsync++)
		{
			if (!rmb_attach((__bridge void *)layer, vsync, err, sizeof(err)))
			{
				printf("rmb_retro_probe: %s\n", err);
				return 1;
			}

			frames(MTL_RETRO_NO_FILTER, 1);
			frames(MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1));
			frames(MTL_RETRO_VOODOO2, mtl_retro_expo(2, 1.6f));
			rmb_detach();
		}

		rmb_resources_close();
		rmb_close(&stats, &ledger);
		CHECK(ledger.unreleased == 0);
	}

	printf("rmb_retro_probe: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
