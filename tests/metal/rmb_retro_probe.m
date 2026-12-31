/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What a Retro frame shows (TASK186), on the GPU: the real back end and
 * its shader library on a layer without a window, frames of several sizes
 * read back and held byte for byte to common/mtl_retro_math.h on the CPU.
 * The 2D layer goes through the dither, the filter of the board and the
 * curve; a view goes through them once, whatever the 2D layer draws beside
 * it or over it, when it is kept for a menu and when the frame is split; a
 * stock frame goes through none. And a view that is smaller than the frame
 * and drawn with fewer lines, Retro's or not: the enlargement leaves it its
 * own colours up to its edge. Without a Metal device it says so and passes.
 * It needs no ray tracing.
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
#include "header/rm_gbuf.h"
#include "common/mtl_matrix.h"
#include "common/mtl_retro_math.h"

#define MAX_W 360
#define MAX_H 225

typedef unsigned char pic_t[MAX_H][MAX_W][3];   /* red first */
typedef unsigned char map_t[MAX_H][MAX_W];

static int W = 64, H = 64;   /* the frame's size */
static int checks, failures;
static unsigned char px[MAX_W * MAX_H * 4];
static float ident[16];

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s, at %d x %d\n", __FILE__, __LINE__, #cond, W, H); \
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

	CHECK(rmb_frame_begin(W, H, W, H, black));
}

/* the last frame, or in one what it would show now, and its alpha */
static void
take_alpha(pic_t out, map_t alpha)
{
	int x, y, c;

	memset(px, 0, sizeof(px));
	CHECK(rmb_read(px, sizeof(px)));

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			for (c = 0; c < 3; c++)
			{
				out[y][x][c] = px[(y * W + x) * 4 + 2 - c];
			}

			alpha[y][x] = px[(y * W + x) * 4 + 3];
		}
	}
}

static void
take(pic_t out)
{
	static map_t alpha;

	take_alpha(out, alpha);
}

static int
same(pic_t a, pic_t b)
{
	int y, bad = 0;

	for (y = 0; y < H; y++)
	{
		bad += memcmp(a[y], b[y], (size_t)W * 3) != 0;
	}

	return bad == 0;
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

		v[i].pos[0] = px_x / W * 2 - 1;
		v[i].pos[1] = 1 - px_y / H * 2;
		v[i].pos[3] = 1;
		v[i].uv[0] = px_x / W;
		v[i].uv[1] = px_y / H;
		v[i].color[0] = v[i].color[1] = v[i].color[2] = (tex != 0) ? 1 : 0;
		v[i].color[3] = alpha;
	}

	CHECK(rmb_draw_2d(rm_pipe_2d(tex ? RM_TEXENV_MODULATE : RM_TEXENV_UNTEXTURED, 0, alpha < 1), tex,
			RMB_SAMPLER(RMB_SMP_NEAREST, 1), 0, v, 4, ident));
}

/* one of two pictures, in place of the texture old: slopes with steps in them, which a filter smooths, and hard edges, which
   it leaves */
static int
texture(int old, int which, pic_t p)
{
	static unsigned char t[MAX_W * MAX_H * 4];
	int x, y, c;

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			for (c = 0; c < 3; c++)
			{
				const int slope = (which ? (y * 3 + x * (c + 1)) : (x * 3 + y * (c + 1))) + ((x ^ y) & 3) * 3;

				p[y][x][c] = (unsigned char)((((x / 8 + y / 8 + which) & 3) == 0) ? 230 - 20 * c : (slope & 255));
				t[(y * W + x) * 4 + c] = p[y][x][c];
			}

			t[(y * W + x) * 4 + 3] = 255;
		}
	}

	return rmb_texture_upload(old, t, W, H, 0, 1);
}

/* the rectangle of the picture src drawn over in, which no pass has seen there */
static void
cover(pic_t in, map_t done, pic_t src, int x, int y, int w, int h)
{
	int row;

	for (row = y; row < y + h; row++)
	{
		memcpy(in[row][x], src[row][x], (size_t)w * 3);
		memset(&done[row][x], 0, (size_t)w);
	}
}

/* the CPU's passes over in: the frame buffer's levels, unless done has the pixel (NULL: none), and the filter in the rows 0 to h - 1 */
static void
board_does(pic_t in, map_t done, int board, int h, pic_t out)
{
	static pic_t held;
	int x, y, c, k;

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < W; x++)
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
		for (x = 0; x < W; x++)
		{
			for (c = 0; c < 3; c++)
			{
				unsigned n[3];

				for (k = 0; k < 3; k++)
				{
					const int tx = x + (int)mtl_retro_tap_x(board, k), ty = y + (int)mtl_retro_tap_y(board, k);

					n[k] = held[(ty < h) ? ty : h - 1][(tx < W) ? tx : W - 1][c];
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

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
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

/* the view: the texture in the upper rows, as many as VIEW_H, finished as rm_main.c does it */
#define VIEW_H (H * 5 / 8)

static void
view(int tex, int board)
{
	patch(tex, 0, 0, W, VIEW_H, 1);
	CHECK(rmb_retro_pass(0, 0, W, VIEW_H, board));
}

/* a stock frame: what is drawn is what is shown */
static void
stock(void)
{
	static pic_t hud, frame;
	const int t_hud = texture(0, 1, hud);

	rmb_retro_frame_set(0, MTL_RETRO_VOODOO3, 0.5f);
	begin();
	patch(t_hud, 0, 0, W, H, 1);
	rmb_frame_end();
	take(frame);
	CHECK(same(hud, frame));
	rmb_texture_free(t_hud);
}

static void
frames(int board, float expo)
{
	static map_t done;
	static pic_t world, hud, frame, want, alone, mixed, seen;
	const int t_world = texture(0, 0, world), t_hud = texture(0, 1, hud);
	int x, y, moved = 0;

	/* a frame of the 2D layer alone: a menu with no game, a video */
	rmb_retro_frame_set(1, board, expo);
	begin();
	patch(t_hud, 0, 0, W, H, 1);
	rmb_frame_end();
	take(frame);
	board_does(hud, NULL, board, H, want);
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
	memset(done, 1, (size_t)VIEW_H * MAX_W);
	cover(mixed, done, hud, 10, 20, 30, 36);

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			const int over = (x >= 10) && (x < 40) && (y >= 20) && (y < 56);

			moved += !over && memcmp(alone[y][x], frame[y][x], 3);
		}
	}

	CHECK(moved == 0);
	board_does(mixed, done, board, H, want);
	CHECK(off_curve(want, frame, expo) == 0);

	/* the dark that a menu lays over a game: blended before the curve, so it is the curve of the darker picture */
	begin();
	view(t_world, board);
	patch(0, 0, 0, W, H, 0.6f);
	rmb_retro_frame_set(1, MTL_RETRO_NO_FILTER, 1);   /* of the frames to come, and this one's last pass */
	rmb_frame_end();
	take(mixed);
	memset(want, 0, sizeof(want));
	board_does(world, NULL, board, VIEW_H, want);

	for (moved = 0, y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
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
	rmb_texture_free(t_world);
	rmb_texture_free(t_hud);
	stock();   /* and stock again */
}

/* the view kept for an open menu (FIX533): a frame that shows it is the frame that drew it */
static void
kept(int board, float expo)
{
	static pic_t world, hud, drawn, shown;
	const int t_world = texture(0, 0, world), t_hud = texture(0, 1, hud);
	int i;

	rmb_retro_frame_set(1, board, expo);
	begin();
	view(t_world, board);
	CHECK(rmb_keep_take());
	patch(t_hud, 7, 9, W / 3, H / 2, 1);
	rmb_frame_end();
	take(drawn);

	for (i = 0; i < 2; i++)
	{
		begin();
		CHECK(rmb_keep_held() && rmb_keep_show());
		patch(t_hud, 7, 9, W / 3, H / 2, 1);
		rmb_frame_end();
		take(shown);
		CHECK(same(drawn, shown));
	}

	rmb_keep_drop();
	rmb_texture_free(t_world);
	rmb_texture_free(t_hud);
}

/* a texture written again after the open frame drew it: the frame is split in two, and is still one Retro frame */
static void
split(int board, float expo)
{
	static map_t done;
	static pic_t world, hud, mixed, want, frame;
	const int tex = texture(0, 0, world);
	rmb_stats_t before, after;
	rm_ledger_t ledger;

	rmb_stats(&before, &ledger);
	rmb_retro_frame_set(1, board, expo);
	begin();
	patch(tex, 0, 0, W, H, 1);
	CHECK(rmb_retro_pass(0, 0, W, VIEW_H, board));
	CHECK(texture(tex, 1, hud) == tex);
	patch(tex, 3, 5, W / 2, H / 2, 1);
	rmb_frame_end();
	rmb_stats(&after, &ledger);
	CHECK(after.splits == before.splits + 1);
	take(frame);

	memcpy(mixed, world, sizeof(mixed));
	board_does(world, NULL, board, VIEW_H, mixed);
	memset(done, 0, sizeof(done));
	memset(done, 1, (size_t)VIEW_H * MAX_W);
	cover(mixed, done, hud, 3, 5, W / 2, H / 2);
	board_does(mixed, done, board, H, want);
	CHECK(off_curve(want, frame, expo) == 0);
	rmb_texture_free(tex);
}

/*
 * A view of size percent of the frame's sides with a border round it,
 * drawn scale times smaller and enlarged, over the colour clear (NULL:
 * black), as Retro's or, with retro 0, as a stock one. It has one colour,
 * which the frame buffer holds, so each of its pixels has to have that one,
 * the outermost too, and under Retro the mark that its passes are done. The
 * border stays as it was drawn.
 */
static void
stretched(int retro, int board, float expo, double scale, int size, const float *clear)
{
	static const int bits[3] = { 5, 6, 5 };
	static const float quad[] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 };
	static map_t alpha, done;
	static pic_t hud, plain, want, frame;
	const int rw = (int)floor(W / scale + 0.5), rh = (int)floor(H / scale + 0.5);
	const int vw = W * size / 100, vh = H * size / 100, vx = (W - vw) / 2, vy = (H - vh) / 2;
	const rm_viewport_t dst = { .x = vx, .y = vy, .w = vw, .h = vh, .zfar = 1 };
	const int t_hud = texture(0, 1, hud);
	unsigned char flat[3];
	rm_viewport_t src;
	float col[4] = { 0, 0, 0, 1 };
	int x, y, c, pass, other = 0, open = 0, spilt = 0;

	/* the next byte down that the dither leaves as it is at each of its 16 places */
	for (c = 0; c < 3; c++)
	{
		for (flat[c] = (unsigned char)(200 - 40 * c), x = 0; x < 16; x++)
		{
			if (mtl_retro_quant(flat[c], (unsigned)bits[c], (unsigned)x) != flat[c])
			{
				flat[c]--;
				x = -1;
			}
		}

		col[c] = flat[c] / 255.0f;
	}

	CHECK(flat[0] > 150 && flat[1] > 80 && flat[2] > 80);

	rm_gb_render_rect(&dst, W, H, rw, rh, &src);
	CHECK((src.x > 0) && (src.y > 0) && (src.x + src.w < rw) && (src.y + src.h < rh));

	/* without the frame's last pass, so that what it reads is seen, then with it */
	for (pass = 0; pass <= retro; pass++)
	{
		rmb_retro_frame_set(pass, board, expo);
		rmb_gbuf_set_retro(retro, board);
		begin();
		patch(t_hud, 0, 0, W, H, 1);
		CHECK(rmb_gbuf_view_begin(RM_GB_PATH_MOTION, rw, rh, 0, clear));
		CHECK(rmb_draw_color(quad, 4, col, ident, &src, 0));
		rmb_gbuf_view_end(&src, &dst);
		CHECK(rmb_gbuf_retro_done() == retro);
		rmb_frame_end();
		take_alpha(pass ? frame : plain, pass ? done : alpha);
	}

	for (y = 0; y < H; y++)
	{
		for (x = 0; x < W; x++)
		{
			const int in = (x >= vx) && (x < vx + vw) && (y >= vy) && (y < vy + vh);

			other += in && memcmp(plain[y][x], flat, 3);
			open += in && retro && alpha[y][x];
			spilt += !in && memcmp(plain[y][x], hud[y][x], 3);
			done[y][x] = in;
		}
	}

	CHECK(other == 0);
	CHECK(open == 0);
	CHECK(spilt == 0);

	if (retro)
	{
		board_does(plain, done, board, H, want);
		CHECK(off_curve(want, frame, expo) == 0);
	}

	rmb_gbuf_set_retro(0, 0);
	rmb_texture_free(t_hud);
}

int
main(int argc, char **argv)
{
	@autoreleasepool
	{
		static const float pink[4] = { 1, 0, 0.5f, 0.5f };   /* gl1's clear colour under r_clear 1 */
		/* the first one again at the end: the targets are made anew for each size */
		static const int sizes[][2] = { { 64, 64 }, { 161, 90 }, { 40, 121 }, { 64, 64 } };
		/* the frame, the enlargement and viewsize */
		static const struct { int w, h; double scale; int size; } views[] = { { 240, 160, 2, 80 }, { 353, 211, 3.7, 70 },
			{ 360, 225, 4.5, 80 } };
		CAMetalLayer *layer = [CAMetalLayer layer];
		char err[256] = "";
		rmb_caps_t caps;
		rmb_stats_t stats;
		rm_ledger_t ledger;
		int vsync, i, open;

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

			for (i = 0; i < (int)(sizeof(sizes) / sizeof(sizes[0])); i++)
			{
				W = sizes[i][0];
				H = sizes[i][1];
				frames(MTL_RETRO_NO_FILTER, 1);
				frames(MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1));
				frames(MTL_RETRO_VOODOO2, mtl_retro_expo(2, 1.6f));
				kept(MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1));
				split(MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1));
			}

			for (i = 0; i < 2 * (int)(sizeof(views) / sizeof(views[0])); i++)
			{
				const float *clear = (i & 1) ? pink : NULL;   /* r_clear */

				W = views[i / 2].w;
				H = views[i / 2].h;
				stretched(0, MTL_RETRO_NO_FILTER, 1, views[i / 2].scale, views[i / 2].size, clear);
				stretched(1, MTL_RETRO_NO_FILTER, 1, views[i / 2].scale, views[i / 2].size, clear);
				stretched(1, MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1), views[i / 2].scale, views[i / 2].size, clear);
				stretched(1, MTL_RETRO_VOODOO2, mtl_retro_expo(2, 1.6f), views[i / 2].scale, views[i / 2].size, clear);
			}

			/* the renderer ends within a Retro frame, and starts again */
			rmb_retro_frame_set(1, MTL_RETRO_VOODOO3, 0.7f);
			begin();
			patch(0, 0, 0, W, H, 1);
			CHECK(rmb_retro_pass(0, 0, W, VIEW_H, MTL_RETRO_VOODOO3));
			rmb_detach();
			CHECK(!rmb_read(px, sizeof(px)));
			open = rmb_attach((__bridge void *)layer, vsync, err, sizeof(err));
			CHECK(open);

			if (open)
			{
				stock();
				frames(MTL_RETRO_VOODOO3, mtl_retro_expo(2, 1));
				rmb_detach();
			}
		}

		rmb_resources_close();
		rmb_close(&stats, &ledger);
		CHECK(ledger.unreleased == 0);
	}

	printf("rmb_retro_probe: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
