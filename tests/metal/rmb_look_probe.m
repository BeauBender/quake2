/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What the settings that came over from the OpenGL 3.2 renderer draw
 * (TASK382), on the GPU: the real back end and its shader library on a
 * layer without a window, 64 by 64 pixels read back. Without a Metal
 * device it says so and passes. It needs no ray tracing.
 *
 * Usage: rmb_look_probe <the directory of ref_metal.metallib>. Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "common/mtl_matrix.h"
#include "common/mtl_shader_math.h"

#define SIDE 64

static int checks, failures;
static unsigned char px[SIDE * SIDE * 4];   /* the frame, blue first */
static float ident[16];
static const rm_viewport_t view = { .w = SIDE, .h = SIDE, .zfar = 1 };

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

/* channel c (0 red, 1 green, 2 blue) of the pixel x, y */
static int
at(int x, int y, int c)
{
	return px[(y * SIDE + x) * 4 + 2 - c];
}

static void
begin(void)
{
	static const float black[4] = { 0, 0, 0, 1 };

	CHECK(rmb_frame_begin(SIDE, SIDE, SIDE, SIDE, black));
}

static void
end(void)
{
	CHECK(rmb_read(px, sizeof(px)));
	rmb_frame_end();
}

/* r_particle_fade: a white point of radius 24, its alpha seen on black */
static void
particle(float fade)
{
	static const unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	const float r = 24;
	rmb_alias_draw_t d;
	rm_avert_t v[4];
	int i;

	memset(v, 0, sizeof(v));

	for (i = 0; i < 4; i++)
	{
		const float e = r + 1;

		v[i].pos[0] = corner[i][0] * e / (SIDE / 2);
		v[i].pos[1] = corner[i][1] * e / (SIDE / 2);
		v[i].pos[3] = 1;
		v[i].uv[0] = corner[i][0] * e;
		v[i].uv[1] = corner[i][1] * e;
		v[i].pad[0] = r;
		v[i].pad[1] = 1;
		v[i].color[0] = v[i].color[1] = v[i].color[2] = v[i].color[3] = 1;
	}

	rm_point_fade(v, 1, fade);
	memset(&d, 0, sizeof(d));
	d.point = d.blend = 1;
	d.zfar = 1;
	begin();
	rmb_pass_3d(0);
	CHECK(rmb_draw_alias(v, 4, idx, 6, &d, ident, &view));
	end();
}

static void
particles(void)
{
	particle(0);
	CHECK(at(32, 32, 0) == 255);
	CHECK(at(32 + 20, 32, 0) == 255);   /* full up to the rim */
	particle(1.2f);
	CHECK(at(32, 32, 0) == 255);
	CHECK((at(32 + 12, 32, 0) > 200) && (at(32 + 12, 32, 0) < 240));   /* 1.2 * (1 - 1/4) */
	CHECK((at(32 + 20, 32, 0) > 60) && (at(32 + 20, 32, 0) < 110));
	CHECK(at(32 + 24, 32, 0) == 0);
}

/* r_2D_brightness: a grey fill, as the status bar and the menu are drawn, and the 3D view beside it */
static void
flat(float bright, int want)
{
	static const float grey[4] = { 0.25f, 0.25f, 0.25f, 1 };
	static const float quad[12] = { -1, -1, 0, 0, -1, 0, 0, 1, 0, -1, 1, 0 };
	rmb_vert2d_t v[4];
	int i;

	memset(v, 0, sizeof(v));

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = ((i == 1) || (i == 2)) ? 1 : 0;
		v[i].pos[1] = (i < 2) ? -1 : 1;
		v[i].pos[3] = 1;
		memcpy(v[i].color, grey, sizeof(grey));
	}

	begin();
	rmb_2d_bright_set(rm_2d_bright(bright, 1));
	rmb_pass_3d(0);
	CHECK(rmb_draw_color(quad, 4, grey, ident, &view, 0));
	rmb_pass_2d();
	CHECK(rmb_draw_2d(rm_pipe_2d(RM_TEXENV_UNTEXTURED, 1, 0), 0, 0, 0, v, 4, ident));
	end();
	rmb_2d_bright_set(1);
	CHECK(at(16, 32, 0) == 64);
	CHECK((at(48, 32, 0) == want) && (at(48, 32, 1) == want) && (at(48, 32, 2) == want));
}

/* r_water_ripple: an upright edge in the rectangle x 0 to 47 is moved by what mtl_water_ripple says, the rest is not */
static void
ripple(float time)
{
	static const float white[4] = { 1, 1, 1, 1 };
	/* white from x 24 on (-0.25 in clip coordinates) */
	static const float quad[12] = { -0.25f, -1, 0, 1, -1, 0, 1, 1, 0, -0.25f, 1, 0 };
	int y, moved = 0, wrong = 0;

	begin();
	rmb_pass_3d(0);
	CHECK(rmb_draw_color(quad, 4, white, ident, &view, 0));
	CHECK(rmb_ripple_pass(0, 0, 48, SIDE, time));
	end();

	for (y = 0; y < SIDE; y++)
	{
		/* the pixel beside the edge takes as much of the white as it looks to the right */
		const float d = mtl_water_ripple(23.5f / 48, 1 - (y + 0.5f) / SIDE, time).u * 48;
		const int want = (int)(((d > 0) ? d : 0) * 255 + 0.5f);

		moved += want > 20;
		wrong += (at(23, y, 0) < want - 3) || (at(23, y, 0) > want + 3) || (at(60, y, 0) != 255) || (at(5, y, 0) != 0);
	}

	CHECK(wrong == 0);
	CHECK(moved > 10);
	CHECK(at(47, 32, 0) == 255);   /* never from outside the rectangle's far edge */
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

		if (argc != 2)
		{
			return 2;
		}

		if (!rmb_open(&caps, err, sizeof(err)))
		{
			printf("rmb_look_probe: skipped: %s\n", err);
			return 0;
		}

		mtl_mat_identity(ident);

		if (!rmb_resources_open(argv[1], err, sizeof(err)) ||
			!rmb_attach((__bridge void *)layer, 0, err, sizeof(err)))
		{
			printf("rmb_look_probe: %s\n", err);
			return 1;
		}

		particles();
		ripple(0);
		ripple(3.7f);
		flat(1, 64);
		flat(1.5f, 96);
		flat(10, 255);
		flat(0, 0);
		rmb_detach();
		rmb_resources_close();
		rmb_close(&stats, &ledger);
	}

	printf("rmb_look_probe: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
