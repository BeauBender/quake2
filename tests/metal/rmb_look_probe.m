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
 * And a wall with r_detail in the raster look, and a model's glow (FIX582).
 *
 * And what lies over the surfaces of a view that MetalFX's denoiser scales: the screen's blend and the water (FIX584).
 *
 * Usage: rmb_look_probe <the directory of ref_metal.metallib> [soft|detail|late]:
 * with soft the fading sprite alone (TASK428), with detail the two after it, with late the last. Run by tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rmb_internal.h"
#include "header/rm_gbuf.h"
#include "header/rm_detail.h"
#include "header/rm_metalfx.h"
#include "common/mtl_gbuf_math.h"
#include "common/mtl_matrix.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_bloom_math.h"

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
particle_w(float smooth, float fade)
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
		v[i].pad[1] = smooth;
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
particle(float fade)
{
	particle_w(1, fade);
}

static void
particles(void)
{
	particle(0);
	CHECK(at(32, 32, 0) == 255);
	CHECK(at(32 + 20, 32, 0) == 255);   /* full up to the rim */
	particle_w(1.00001f, 0);
	CHECK((at(32, 32, 0) == 255) && (at(32 + 20, 32, 0) == 255));   /* a 1 that a GPU interpolates to a little more */
	particle(1.2f);
	CHECK(at(32, 32, 0) == 255);
	CHECK((at(32 + 12, 32, 0) > 200) && (at(32 + 12, 32, 0) < 240));   /* 1.2 * (1 - 1/4) */
	CHECK((at(32 + 20, 32, 0) > 60) && (at(32 + 20, 32, 0) < 110));
	CHECK(at(32 + 24, 32, 0) == 0);
}

/* r_2d_brightness: a grey fill, as the status bar and the menu are drawn, and the 3D view beside it */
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

/* r_bloom (TASK425): the quad of corners v, of one colour and at one depth, against the depth, blended or not and writing it or not */
static int quad_tex;   /* 0 for none; the G-buffer's own pass takes no model without one */

static void
quad_on(const float *v, float z, const float *rgba, int blend, int write, const rm_viewport_t *vp)
{
	static const unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };
	rmb_alias_draw_t d;
	rm_avert_t a[4];
	int i;

	memset(a, 0, sizeof(a));

	for (i = 0; i < 4; i++)
	{
		a[i].pos[0] = v[3 * i];
		a[i].pos[1] = v[3 * i + 1];
		a[i].pos[2] = z;
		a[i].pos[3] = 1;
		memcpy(a[i].color, rgba, sizeof(a[i].color));
	}

	memset(&d, 0, sizeof(d));
	d.tex = quad_tex;
	d.blend = blend;
	d.depth_write = write;
	d.cull = RMB_CULL_NONE;
	d.zfar = 1;
	CHECK(rmb_draw_alias(a, 4, idx, 6, &d, ident, vp));
}

static void
quad_at(const float *v, float z, const float *rgba, int blend, int write)
{
	quad_on(v, z, rgba, blend, write, &view);
}

/* as the opaque models are */
static void
solid(const float *v, float z, const float *rgba)
{
	quad_at(v, z, rgba, 0, 1);
}

/* the sources' pass of a view with nothing translucent: its depth is taken right before */
static int
glow(const rm_viewport_t *vp, const float *jitter)
{
	return rmb_glow_keep() && rmb_glow_begin(vp, jitter);
}

/*
 * A source: a rectangle of side x side pixels of the grey byte with its top left corner at the pixel x, y, on black,
 * drawn in the view and again in the sources' picture, with the pass over the columns 0 to w - 1 at strength (0: no
 * pass). The frame is left in px. The first run of
 * bloom() keeps every frame; the second, whose pass goes through a copy (bloom_copy), is to give the same ones.
 */
static unsigned char bloom_kept[24][sizeof(px)];
static int bloom_frames, bloom_copy;
static const float still[2];   /* no jitter */

static void
bloom_rect(int x, int y, int side, int byte, int w, float strength)
{
	const float grey[4] = { byte / 255.0f, byte / 255.0f, byte / 255.0f, 1 };
	const float x0 = x * 2.0f / SIDE - 1, x1 = (x + side) * 2.0f / SIDE - 1;
	const float y0 = 1 - y * 2.0f / SIDE, y1 = 1 - (y + side) * 2.0f / SIDE;
	const float quad[12] = { x0, y1, 0, x1, y1, 0, x1, y0, 0, x0, y0, 0 };

	const rm_viewport_t vp = { 0, 0, w, SIDE, 0, 1 };

	begin();
	rmb_pass_3d(0);
	solid(quad, 0.5f, grey);

	if (strength > 0)
	{
		CHECK(glow(&vp, still));
		solid(quad, 0.5f, grey);
		rmb_glow_end();
	}

	CHECK(rmb_bloom_pass(0, 0, w, SIDE, strength) == (strength > 0));
	end();

	if (bloom_frames >= (int)(sizeof(bloom_kept) / sizeof(bloom_kept[0])))
	{
		CHECK(!"room for the frame");
		return;
	}

	if (!bloom_copy)
	{
		memcpy(bloom_kept[bloom_frames], px, sizeof(px));
	}
	else
	{
		CHECK(memcmp(bloom_kept[bloom_frames], px, sizeof(px)) == 0);
	}

	bloom_frames++;
}

static void
bloom_frame(int byte, int w, float strength)
{
	bloom_rect(28, 28, 8, byte, w, strength);
}

/*
 * A white dot of side x side pixels that moves a pixel right and down at a time, through the places it can have in the
 * blocks of 4 x 4 pixels that the pass averages: it has a halo at each of them, and, seen from the dot, no pixel of
 * the halo changes by more than step levels from one place to the next (tests/metal/rm_bloom_test.c has the same for
 * the model of the pass in C, and says why it is not 0).
 */
static void
bloom_moves(int side, int least, int step)
{
	static unsigned char last[SIDE][SIDE];
	int i, x, y;

	for (i = 0; i < 5; i++)
	{
		int top = 0, most = 0;

		bloom_rect(30 + i, 30 + i, side, 255, SIDE, mtl_bloom_strength(1));
		CHECK((at(30 + i, 30 + i, 0) == 255) && (at(29 + i + side, 29 + i + side, 0) == 255));

		for (y = 0; y < SIDE - 5; y++)
		{
			for (x = 0; x < SIDE - 5; x++)
			{
				const int dot = (x >= 30) && (x < 30 + side) && (y >= 30) && (y < 30 + side);
				const int l = dot ? 0 : at(x + i, y + i, 0);

				top = (l > top) ? l : top;
				most = (i && (abs(l - last[y][x]) > most)) ? abs(l - last[y][x]) : most;
				last[y][x] = l;
			}
		}

		CHECK(top >= least);
		CHECK(most <= step);
	}
}

/*
 * What is no source has no halo and what hides one hides its halo: a white wall alone that no source is drawn for, then
 * a white source behind a dark crate, as large and nearer, both byte for byte the frame without the pass; and the same
 * source in front of it, which has one. The sources' draws leave the view's depth as it is.
 */
static void
bloom_hidden(void)
{
	static const float white[4] = { 1, 1, 1, 1 }, dark[4] = { 0.1f, 0.1f, 0.1f, 1 };
	static const float mid[12] = { -0.25f, -0.25f, 0, 0.25f, -0.25f, 0, 0.25f, 0.25f, 0, -0.25f, 0.25f, 0 };
	static unsigned char before[sizeof(px)];
	int i;

	for (i = 0; i < 6; i++)
	{
		const int pass = i & 1, what = i / 2;   /* 0: a wall and no source, 1: a source behind the crate, 2: before it */
		const float z = (what == 2) ? 0.3f : 0.7f;

		begin();
		rmb_pass_3d(0);
		solid(mid, 0.5f, what ? dark : white);

		if (what)
		{
			solid(mid, z, white);
		}

		if (pass)
		{
			CHECK(glow(&view, still));

			if (what)
			{
				solid(mid, z, white);
			}

			rmb_glow_end();
			CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, mtl_bloom_strength(1)));
		}

		end();

		if (!pass)
		{
			CHECK(at(32, 32, 0) == ((what == 1) ? 26 : 255));
			memcpy(before, px, sizeof(px));
		}
		else
		{
			CHECK((memcmp(before, px, sizeof(px)) == 0) == (what != 2));
		}
	}
}

/*
 * A view drawn at another size and place than it is shown at, as a scaler has it. A black frame with the halo of a
 * source of 8 x 8 pixels at 28, 28; then the same source drawn 8 pixels right and 8 up, with that as the jitter: the
 * same halo to a level. And one of 4 x 4 at 14, 14 in a view of half the size: its halo is where the large view's
 * is, the same on every side of the frame's middle.
 */
static void
bloom_scaled(void)
{
	static const float white[4] = { 1, 1, 1, 1 }, moved[2] = { 8, -8 };
	static const rm_viewport_t half = { 0, 0, SIDE / 2, SIDE / 2, 0, 1 };
	static unsigned char before[sizeof(px)];
	int i, x, even = 1;

	for (i = 0; i < 3; i++)
	{
		const float x0 = (i == 1) ? 36 : ((i == 2) ? 14 : 28), y0 = (i == 1) ? 20 : ((i == 2) ? 14 : 28), side = (i == 2) ? 4 : 8;
		const float l = x0 * 2 / SIDE - 1, r = (x0 + side) * 2 / SIDE - 1, t = 1 - y0 * 2 / SIDE, b = 1 - (y0 + side) * 2 / SIDE;
		const float quad[12] = { l, b, 0, r, b, 0, r, t, 0, l, t, 0 };

		begin();
		rmb_pass_3d(0);
		CHECK(glow((i == 2) ? &half : &view, (i == 1) ? moved : still));
		solid(quad, 0.5f, white);
		rmb_glow_end();
		CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, mtl_bloom_strength(1)));
		end();

		if (i == 0)
		{
			memcpy(before, px, sizeof(px));
			CHECK(at(32, 32, 0) > 100);
		}
		else if (i == 1)
		{
			int k, most = 0;

			for (k = 0; k < SIDE * SIDE; k++)
			{
				/* but for the 12 pixels at the frame's edge, past which the moved view has nothing */
				if ((k % SIDE >= 12) && (k % SIDE < SIDE - 12) && (k / SIDE >= 12) && (k / SIDE < SIDE - 12))
				{
					most = (abs(px[4 * k] - before[4 * k]) > most) ? abs(px[4 * k] - before[4 * k]) : most;
				}
			}

			CHECK(most <= 1);
		}
	}

	for (x = 0; x < SIDE / 2; x++)
	{
		even &= (abs(at(32 + x, 32, 0) - at(31 - x, 32, 0)) <= 1) && (abs(at(32, 32 + x, 0) - at(32, 31 - x, 0)) <= 1);
	}

	CHECK(even);
	CHECK((at(32, 32, 0) > 100) && (at(40, 32, 0) > 20) && (at(40, 32, 0) < at(32, 32, 0)));
}

/*
 * What the player sees through something keeps its halo in the measure that it is still seen. A white lamp at the depth
 * z, and a pane over the whole view at 0.3 with its alpha (0: none), which writes depth or not; late draws the lamp after
 * it, as a translucent source later in the list. Both are drawn in the view and, the pane as a cover, in the sources'
 * picture. path: the stock view, or the one with motion or with the G-buffer, which are to give the same bytes; cut: the
 * frame's command buffer is split inside the sources' pass too. Answers the halo beside the lamp: the pane is black, so
 * all the light there is the halo's.
 */
static int
through(int path, int cut, float z, float alpha, int write, int late)
{
	static const float white[4] = { 1, 1, 1, 1 }, black[4] = { 0, 0, 0, 1 };
	static const float mid[12] = { -0.25f, -0.25f, 0, 0.25f, -0.25f, 0, 0.25f, 0.25f, 0, -0.25f, 0.25f, 0 };
	static const float all[12] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 };
	const float pane[4] = { 0, 0, 0, alpha };
	rm_gb_uniforms_t u;
	int i;

	memset(&u, 0, sizeof(u));
	mtl_mat_identity(u.cur);
	mtl_mat_identity(u.prev);
	mtl_mat_identity(u.nrm);
	begin();

	if (path == RM_GB_PATH_FORWARD)
	{
		rmb_pass_3d(0);
	}
	else
	{
		CHECK(rmb_gbuf_view_begin(path, SIDE, SIDE, 0, black));
		rmb_gbuf_set_motion(&u);
	}

	if (path == RM_GB_PATH_GBUFFER)
	{
		rm_gb_resolve_t r;

		memset(&r, 0, sizeof(r));
		r.scale = 1;
		CHECK(rmb_gbuf_resolve(&r));
		rmb_gbuf_set_motion(&u);
	}

	for (i = 0; i < 2; i++)
	{
		if (!late)
		{
			solid(mid, z, white);
		}

		if (!i)
		{
			CHECK(rmb_glow_keep());
		}

		if (alpha > 0)
		{
			rmb_glow_cover(i);
			quad_at(all, 0.3f, pane, 1, write);
			rmb_glow_cover(0);
		}

		if (late)
		{
			quad_at(mid, z, white, 1, 0);
		}

		if (!i)
		{
			CHECK(rmb_glow_begin(&view, still));
		}

		if (cut)
		{
			rmb_encode_split();
		}
	}

	rmb_glow_end();

	if (path != RM_GB_PATH_FORWARD)
	{
		rmb_gbuf_view_end(&view, &view);
	}

	CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, mtl_bloom_strength(1)));
	end();
	return at(43, 32, 0);
}

static void
bloom_through(void)
{
	static const int paths[] = { RM_GB_PATH_FORWARD, RM_GB_PATH_MOTION, RM_GB_PATH_GBUFFER };
	static unsigned char stock[7][sizeof(px)];
	int i, k;

	for (i = 0; i < 6; i++)
	{
		int h[7];

		for (k = 0; k < 7; k++)
		{
			static const struct { float z, alpha; int write, late; } of[7] =
			{
				{ 0.7f, 0, 0, 0 },       /* nothing in front of the lamp */
				{ 0.7f, 0.33f, 1, 0 },   /* glass or water, which write depth */
				{ 0.7f, 0.33f, 0, 0 },   /* smoke, which does not */
				{ 0.7f, 0.66f, 0, 0 },
				{ 0.2f, 0.66f, 1, 0 },   /* the lamp in front of it */
				{ 0.7f, 1, 0, 0 },       /* a cover that hides it whole */
				{ 0.7f, 0.33f, 1, 1 },   /* a source drawn after a cover that wrote depth: the view does not show it */
			};

			h[k] = through(paths[i / 2], i & 1, of[k].z, of[k].alpha, of[k].write, of[k].late);

			if (!i)
			{
				memcpy(stock[k], px, sizeof(px));
			}

			CHECK(memcmp(stock[k], px, sizeof(px)) == 0);
		}

		CHECK(h[0] > 100);
		CHECK((h[1] >= 20) && (h[1] < h[0]));
		CHECK(h[2] == h[1]);
		CHECK((h[3] >= 8) && (h[3] < h[2] - 20));
		CHECK(h[4] == h[0]);
		CHECK(h[5] == 0);
		CHECK(h[6] == 0);
	}
}

/* a cover gives no light itself, however bright it is: a white pane alone, drawn as the models, the glass and the screen's blend are */
static void
bloom_cover(void)
{
	static const float white[4] = { 1, 1, 1, 0.9f };
	static const float all[12] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 };
	static const unsigned idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const unsigned char texel[4] = { 255, 255, 255, 255 };
	rm_wvert_t v[4];
	rmb_dyn_t d;
	int i;

	memset(v, 0, sizeof(v));
	memset(&d, 0, sizeof(d));

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = all[3 * i];
		v[i].pos[1] = all[3 * i + 1];
		v[i].pos[2] = 0.3f;
		v[i].pos[3] = 1;
	}

	d.kind = RM_DYN_TEXC_BLEND;
	d.tex = rmb_texture_upload(0, texel, 1, 1, 0, 0);
	d.color[0] = d.color[1] = d.color[2] = d.color[3] = 0.9f;

	for (i = 0; i < 3; i++)
	{
		begin();
		rmb_pass_3d(0);
		CHECK(glow(&view, still));
		rmb_glow_cover(1);

		if (i == 0)
		{
			quad_at(all, 0.3f, white, 1, 0);
		}
		else if (i == 1)
		{
			CHECK(rmb_draw_world_dyn(v, 4, idx, 6, &d, ident, &view, 0));
		}
		else
		{
			CHECK(rmb_draw_color(all, 4, white, ident, &view, 0));
		}

		rmb_glow_end();   /* the cover ends with it */
		CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, mtl_bloom_strength(1)));
		end();
		CHECK((at(32, 32, 0) == 0) && (at(5, 5, 2) == 0));
	}

	rmb_texture_free(d.tex);
}

/*
 * The frame's ring is nearly used up by the view: the sources' particles, as many as there can be, are left out, and
 * what the 2D layer draws next, RMB_RING_2D bytes of it, is drawn.
 */
static void
bloom_ring(void)
{
	static rm_avert_t v[4 * RM_MAX_PARTICLES];
	static unsigned short idx[6 * RM_MAX_PARTICLES];
	static const float white[4] = { 1, 1, 1, 1 };
	rmb_vert2d_t q[4];
	rmb_alias_draw_t d;
	int i, missing = 0;

	memset(v, 0, sizeof(v));
	memset(q, 0, sizeof(q));
	memset(&d, 0, sizeof(d));

	for (i = 0; i < 4 * RM_MAX_PARTICLES; i++)
	{
		v[i].pos[0] = 5;   /* beside the picture */
		v[i].pos[3] = 1;
	}

	for (i = 0; i < 4; i++)
	{
		q[i].pos[0] = ((i == 1) || (i == 2)) ? 1 : 0;
		q[i].pos[1] = (i < 2) ? -1 : 1;
		q[i].pos[3] = 1;
		memcpy(q[i].color, white, sizeof(white));
	}

	d.point = d.blend = 1;
	d.zfar = 1;
	begin();
	rmb_pass_3d(0);

	for (i = 0; i < 8; i++)
	{
		CHECK(rmb_draw_alias(v, 4 * RM_MAX_PARTICLES, idx, 6 * RM_MAX_PARTICLES, &d, ident, &view));
	}

	CHECK(glow(&view, still));
	CHECK(rmb_draw_alias(v, 4 * RM_MAX_PARTICLES, idx, 6 * RM_MAX_PARTICLES, &d, ident, &view) == 0);
	rmb_glow_end();
	rmb_pass_2d();

	for (i = 0; i < (int)(RMB_RING_2D / (2 * 256)) - 2; i++)   /* a fill takes two places of 256 bytes */
	{
		missing += !rmb_draw_2d(rm_pipe_2d(RM_TEXENV_UNTEXTURED, 1, 0), 0, 0, 0, q, 4, ident);
	}

	CHECK(missing == 0);
	end();
	CHECK(at(48, 32, 0) == 255);
}

static void
bloom(int copy)
{
	static unsigned char before[sizeof(px)];
	const int dim = 89;   /* the last byte under the foot (tests/metal/rm_bloom_test.c) */
	int x, y, falls = 1, outside = 1, even = 1;

	rmb_bloom_fetch_refuse = bloom_copy = copy;
	bloom_frames = 0;

	/* nothing bright: byte for byte the frame without the pass, at the largest strength too */
	bloom_frame(dim, SIDE, 0);
	CHECK((at(32, 32, 0) == dim) && (at(20, 32, 0) == 0));
	memcpy(before, px, sizeof(px));
	bloom_frame(dim, SIDE, mtl_bloom_strength(1));
	CHECK(memcmp(before, px, sizeof(px)) == 0);
	bloom_frame(dim, SIDE, mtl_bloom_strength(MTL_BLOOM_STRENGTH_MAX));
	CHECK(memcmp(before, px, sizeof(px)) == 0);

	/* white: a halo beside the square that fades with the distance, the same on every side, and the square itself white */
	bloom_frame(255, SIDE, mtl_bloom_strength(1));
	CHECK((at(32, 32, 0) == 255) && (at(32, 32, 1) == 255) && (at(32, 32, 2) == 255));
	CHECK(at(38, 32, 0) >= 30);
	CHECK(at(46, 32, 0) >= 4);
	CHECK(at(46, 32, 0) < at(38, 32, 0));

	for (x = 36; x + 2 < SIDE; x += 2)
	{
		falls &= (at(x + 2, 32, 0) <= at(x, 32, 0));
	}

	for (x = 1; x <= 24; x++)
	{
		even &= (abs(at(35 + x, 32, 0) - at(28 - x, 32, 0)) <= 2) && (abs(at(32, 35 + x, 0) - at(32, 28 - x, 0)) <= 2) &&
			(abs(at(35 + x, 32, 0) - at(32, 35 + x, 0)) <= 2);
	}

	CHECK(falls);
	CHECK(even);
	memcpy(before, px, sizeof(px));

	/* twice the strength: more of it */
	bloom_frame(255, SIDE, mtl_bloom_strength(2));
	CHECK(at(40, 32, 0) > before[(32 * SIDE + 40) * 4 + 2]);

	/* the pass over the left half alone (the square is at its right edge): nothing right of x 31 changes */
	bloom_frame(255, 32, 0);
	memcpy(before, px, sizeof(px));
	bloom_frame(255, 32, mtl_bloom_strength(1));

	for (y = 0; y < SIDE; y++)
	{
		for (x = 32; x < SIDE; x++)
		{
			outside &= (memcmp(&before[(y * SIDE + x) * 4], &px[(y * SIDE + x) * 4], 4) == 0);
		}
	}

	CHECK(outside);
	CHECK((at(27, 32, 0) >= 20) && (at(26, 32, 0) > 0));   /* one picture: a narrow halo */

	/* what the 2D layer draws after the pass has no halo: a white fill of the right half, the left half stays black */
	{
		static const float white[4] = { 1, 1, 1, 1 };
		rmb_vert2d_t v[4];
		int i, dark = 1;

		memset(v, 0, sizeof(v));

		for (i = 0; i < 4; i++)
		{
			v[i].pos[0] = ((i == 1) || (i == 2)) ? 1 : 0;
			v[i].pos[1] = (i < 2) ? -1 : 1;
			v[i].pos[3] = 1;
			memcpy(v[i].color, white, sizeof(white));
		}

		begin();
		rmb_pass_3d(0);
		CHECK(glow(&view, still));
		rmb_glow_end();
		CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, mtl_bloom_strength(MTL_BLOOM_STRENGTH_MAX)));
		rmb_pass_2d();
		CHECK(rmb_draw_2d(rm_pipe_2d(RM_TEXENV_UNTEXTURED, 1, 0), 0, 0, 0, v, 4, ident));
		end();

		for (y = 0; y < SIDE; y++)
		{
			for (x = 0; x < 32; x++)
			{
				dark &= (at(x, y, 0) == 0) && (at(x, y, 1) == 0) && (at(x, y, 2) == 0);
			}
		}

		CHECK(dark);
		CHECK(at(32, 32, 0) == 255);
	}

	/* a view too small for one picture, and one whose sources were not drawn: no pass */
	{
		static const rm_viewport_t small = { 0, 0, 31, SIDE, 0, 1 };

		begin();
		rmb_pass_3d(0);
		CHECK(glow(&small, still));
		rmb_glow_end();
		CHECK(rmb_bloom_pass(0, 0, 31, SIDE, 1) == 0);
		CHECK(rmb_bloom_pass(0, 0, SIDE, SIDE, 1) == 0);
		CHECK(glow(&view, still) == 0);   /* the view's pass is closed: no depth to draw against */
		end();
	}

	bloom_hidden();
	bloom_through();
	bloom_cover();
	bloom_ring();
	bloom_scaled();

	/* small things: a halo wherever they stand, and none that comes and goes */
	bloom_moves(1, 40, 15);
	bloom_moves(2, 72, 11);
	rmb_bloom_fetch_refuse = 0;
}

/*
 * r_pixel_dlights: a wall in the plane z 0, 256 units wide, that the eye sees from z 100, with a red light of
 * intensity 200 at height z over its middle. gamma as vid_gamma. n 0: no light, the stock pipeline.
 */
static void
wall(int n, float z, float gamma, unsigned char lm, int wrongside)
{
	static const unsigned idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const float corner[4][2] = { { -128, -128 }, { 128, -128 }, { 128, 128 }, { -128, 128 } };
	static const unsigned char white[4] = { 255, 255, 255, 255 };
	unsigned char texel[4 * 4 * 4];
	rm_wvert_t v[4];
	rm_plights_t l;
	rmb_dyn_t d;
	float mvp[16];
	int i, x, wrong = 0;

	memset(v, 0, sizeof(v));
	memset(&l, 0, sizeof(l));
	memset(&d, 0, sizeof(d));
	memcpy(mvp, ident, sizeof(mvp));
	mvp[0] = mvp[5] = 1.0f / 128;
	mvp[10] = -1.0f / 1000;   /* nearer to the eye is less deep */
	mvp[14] = 0.5f;

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = corner[i][0];
		v[i].pos[1] = corner[i][1];
		v[i].pos[3] = 1;
		v[i].lmuv[0] = v[i].lmuv[1] = 2.0f / RM_LM_WIDTH;
	}

	for (i = 0; i < 4 * 4; i++)
	{
		texel[4 * i] = texel[4 * i + 1] = texel[4 * i + 2] = lm;
		texel[4 * i + 3] = 255;
	}

	l.count = n;
	l.gamma = gamma;
	l.eye[2] = 100;
	l.light[0][2] = z - 100;
	l.light[0][3] = 200;
	l.color[0][0] = 1;

	d.kind = RM_DYN_LM;
	d.tex = rmb_texture_upload(0, white, 1, 1, 0, 0);
	d.lm.lmtex = rmb_texture_array(1);
	d.lm.env = MTL_LM_MODULATE;
	d.lm.scale = 1;
	begin();
	CHECK(rmb_texture_region(d.lm.lmtex, 0, 0, 0, 4, 4, texel, 16));
	rmb_pass_3d(0);
	rmb_draw_lights(&l);
	CHECK(rmb_draw_world_dyn(v, 4, idx, 6, &d, mvp, &view, 0));
	rmb_draw_lights(NULL);
	end();
	rmb_texture_free(d.tex);
	rmb_texture_free(d.lm.lmtex);

	for (x = 0; x < SIDE; x++)
	{
		const float wx = (x + 0.5f) * 4 - 128, wy = -2;   /* row 32 */
		const float add = (n && !wrongside) ? mtl_pixel_light(-wx, -wy, z, 0, 0, 1, 200) : 0;
		const int want = (int)(mtl_clamp01(mtl_pixel_light_add(lm / 255.0f, add, gamma)) * 255 + 0.5f);

		wrong += (at(x, 32, 0) < want - 1) || (at(x, 32, 0) > want + 1) || (at(x, 32, 1) != lm) || (at(x, 32, 2) != lm);
	}

	CHECK(wrong == 0);
}

/* gl_zfix: a red face in the very place of a green one is drawn over it, or stays behind it with the offset */
static void
zfix(int on)
{
	static const unsigned idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	static const unsigned char white[4] = { 255, 255, 255, 255 };
	rm_wvert_t v[4];
	rmb_dyn_t d;
	int i;

	memset(v, 0, sizeof(v));
	memset(&d, 0, sizeof(d));

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = corner[i][0];
		v[i].pos[1] = corner[i][1];
		v[i].pos[2] = 0.1f * corner[i][0];
		v[i].pos[3] = 1;
	}

	d.kind = RM_DYN_TEXC;
	d.tex = rmb_texture_upload(0, white, 1, 1, 0, 0);
	d.color[1] = d.color[3] = 1;
	begin();
	rmb_pass_3d(0);
	CHECK(rmb_draw_world_dyn(v, 4, idx, 6, &d, ident, &view, 0));
	d.color[0] = 1;
	d.color[1] = 0;
	rmb_depth_offset(on);
	CHECK(rmb_draw_world_dyn(v, 4, idx, 6, &d, ident, &view, 0));
	rmb_depth_offset(0);
	end();
	rmb_texture_free(d.tex);
	CHECK((at(32, 32, 0) == (on ? 0 : 255)) && (at(32, 32, 1) == (on ? 255 : 0)));
}

/*
 * r_particle_soft (TASK428): a black wall 100 units from the eye in the G-buffer, and a white sprite dist units from it,
 * drawn after the resolve with a fade over range units. want: what the view says to the back end. Answers the white that
 * is left.
 */
static int
soft_at(int want, float dist, float range)
{
	static const unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const float all[12] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 }, black[4] = { 0, 0, 0, 1 };
	static const unsigned char white[4] = { 255, 255, 255, 255 };
	const float a = -(4096.0f + 4) / (4096 - 4), b = -2.0f * 4096 * 4 / (4096 - 4);   /* planes at 4 and 4096 units */
	rm_gb_uniforms_t u;
	rm_gb_resolve_t r;
	rmb_alias_draw_t d, w;
	rm_avert_t v[4], f[4];
	int i;

	memset(&u, 0, sizeof(u));
	mtl_mat_identity(u.cur);
	mtl_mat_identity(u.prev);
	mtl_mat_identity(u.nrm);
	memset(&r, 0, sizeof(r));
	r.scale = 1;
	memset(&d, 0, sizeof(d));
	memset(v, 0, sizeof(v));

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = all[3 * i];
		v[i].pos[1] = all[3 * i + 1];
		v[i].pos[2] = b / dist - a;
		v[i].pos[3] = 1;
		v[i].color[0] = v[i].color[1] = v[i].color[2] = v[i].color[3] = 1;
		f[i] = v[i];
		f[i].pos[2] = b / 100 - a;
		f[i].color[0] = f[i].color[1] = f[i].color[2] = 0;
	}

	d.tex = rmb_texture_upload(0, white, 1, 1, 0, 0);
	d.cull = RMB_CULL_NONE;
	d.zfar = 1;
	w = d;               /* the wall: an opaque model's draw, which the G-buffer's pass takes */
	w.depth_write = 1;
	d.blend = 1;
	d.soft = range;
	begin();
	CHECK(rmb_gbuf_view_begin(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, black));
	rmb_gbuf_set_motion(&u);
	CHECK(rmb_draw_alias(f, 4, idx, 6, &w, ident, &view));
	rmb_gbuf_set_soft(want, a, b);
	CHECK(rmb_gbuf_resolve(&r));
	rmb_gbuf_set_motion(&u);
	CHECK(rmb_draw_alias(v, 4, idx, 6, &d, ident, &view));
	rmb_gbuf_view_end(&view, &view);
	end();
	rmb_texture_free(d.tex);
	return at(32, 32, 0);
}

static void
soft_sprite(void)
{
	CHECK(abs(soft_at(1, 92, 16) - 128) <= 2);   /* half of the range in front of the wall */
	CHECK(soft_at(1, 99.9f, 16) <= 3);
	CHECK(soft_at(1, 80, 16) == 255);
	CHECK(soft_at(1, 92, 0) == 255);             /* no range, and a view that asked for no copy: as it was */
	CHECK(soft_at(0, 92, 16) == 255);
	CHECK(abs(soft_at(1, 96, 16) - 64) <= 2);
}

/* a texture of one colour */
static int
plain_tex(int red, int green, int blue, int alpha)
{
	const unsigned char c[4] = { (unsigned char)red, (unsigned char)green, (unsigned char)blue, (unsigned char)alpha };
	const int t = rmb_texture_upload(0, c, 1, 1, 0, 0);

	CHECK(t != 0);
	return t;
}

/*
 * r_detail in the raster look (FIX582): a grey wall, 256 units wide and lit evenly, drawn through the G-buffer and
 * resolved. Its picture without rust and rivets is red, its shapes are flat, and there is no rust (the shapes' blue), so
 * the fine picture is plate's alone. on 0: no detail. lit as rm_detail_t's. The frame is left in px.
 */
static void
detail_wall(int on, int lit, int plate_r, int plate_g)
{
	static const unsigned idx[6] = { 0, 1, 2, 0, 2, 3 };
	static const float corner[4][2] = { { -128, -128 }, { 128, -128 }, { 128, 128 }, { -128, 128 } };
	static const float up[4][4] = { { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 1, 0 } };
	static const float black[4] = { 0, 0, 0, 1 };
	const int fine = plain_tex(128, 128, 128, 128), plate = plain_tex(plate_r, plate_g, 128, 128);
	const int shapes = plain_tex(128, 128, 0, 0), plain = plain_tex(200, 20, 20, 0);
	unsigned char texel[4 * 4 * 4];
	rm_wvert_t v[4];
	rm_gb_uniforms_t u;
	rm_gb_resolve_t r;
	rm_plights_t l;
	rm_detail_t w;
	rmb_dyn_t d;
	int i;

	memset(v, 0, sizeof(v));
	memset(&u, 0, sizeof(u));
	memset(&r, 0, sizeof(r));
	memset(&l, 0, sizeof(l));
	memset(&w, 0, sizeof(w));
	memset(&d, 0, sizeof(d));
	memset(texel, 160, sizeof(texel));
	mtl_mat_identity(u.cur);
	u.cur[0] = u.cur[5] = 1.0f / 128;
	u.cur[10] = -1.0f / 1000;   /* nearer to the eye is less deep */
	memcpy(u.prev, u.cur, sizeof(u.prev));
	mtl_mat_identity(u.nrm);
	u.material = MTL_GB_MAT_WORLD;
	r.scale = 1;
	l.gamma = 1;
	l.eye[2] = 100;

	for (i = 0; i < 4; i++)
	{
		v[i].pos[0] = corner[i][0];
		v[i].pos[1] = corner[i][1];
		v[i].pos[3] = 1;
		v[i].uv[0] = (corner[i][0] + 128) / 256;
		v[i].uv[1] = (corner[i][1] + 128) / 256;
		v[i].lmuv[0] = v[i].lmuv[1] = 2.0f / RM_LM_WIDTH;
	}

	w.color = w.bump = w.shape = 1;
	w.tile[0] = w.tile[1] = 0.05f;   /* a texel of it is a few pixels */
	w.on = on;
	w.lit = lit;
	w.size[0] = w.size[1] = 128;
	w.metal[0] = w.metal[1] = w.metal[2] = 0.5f;
	w.ratio[0] = w.ratio[1] = w.ratio[2] = 1;
	d.kind = RM_DYN_LM;
	d.tex = plain_tex(128, 128, 128, 255);
	d.lm.lmtex = rmb_texture_array(1);
	d.lm.env = MTL_LM_MODULATE;
	d.lm.scale = 1;
	begin();
	CHECK(rmb_texture_region(d.lm.lmtex, 0, 0, 0, 4, 4, texel, 16));
	rmb_gbuf_set_detail(fine, plate, 0, 0);
	CHECK(rmb_gbuf_view_begin(RM_GB_PATH_GBUFFER, SIDE, SIDE, 0, black));
	rmb_gbuf_set_motion(&u);
	rmb_gbuf_set_detail_lights(&l);
	rmb_gbuf_set_detail_wall(&w, shapes, plain);
	rmb_gbuf_set_dyn_normals(up, 4);
	CHECK(rmb_draw_world_dyn(v, 4, idx, 6, &d, u.cur, &view, 0));
	CHECK(rmb_gbuf_resolve(&r));
	rmb_gbuf_view_end(&view, &view);
	end();
	rmb_gbuf_set_detail(0, 0, 0, 0);
	rmb_texture_free(fine);
	rmb_texture_free(plate);
	rmb_texture_free(shapes);
	rmb_texture_free(plain);
	rmb_texture_free(d.tex);
	rmb_texture_free(d.lm.lmtex);
}

/* how many pixels of the frame differ from was's by more than a step */
static int
differ(const unsigned char *was)
{
	int i, n = 0;

	for (i = 0; i < SIDE * SIDE; i++)
	{
		n += (abs(px[4 * i] - was[4 * i]) > 1) || (abs(px[4 * i + 1] - was[4 * i + 1]) > 1) || (abs(px[4 * i + 2] - was[4 * i + 2]) > 1);
	}

	return n;
}

static void
detailed(void)
{
	static unsigned char was[sizeof(px)];
	int i, grey = 0, red = 0;

	detail_wall(0, 0, 128, 128);

	for (i = 0; i < SIDE * SIDE; i++)
	{
		grey += (px[4 * i] == px[4 * i + 2]) && (px[4 * i] > 60);
	}

	CHECK(grey == SIDE * SIDE);   /* the wall's own picture, for its pipeline is the stock one */
	memcpy(was, px, sizeof(was));
	detail_wall(1, 0, 128, 128);
	CHECK(differ(was) > SIDE * SIDE / 2);   /* a wall with detail is not the wall without */

	for (i = 0; i < SIDE * SIDE; i++)
	{
		red += px[4 * i + 2] > 3 * px[4 * i + 1];
	}

	CHECK(red > SIDE * SIDE / 2);   /* and has the plain picture's colour, not the shapes' */
	memcpy(was, px, sizeof(was));
	detail_wall(1, 1, 128, 128);
	CHECK(differ(was) == 0);   /* no moving light: whether the lightmap holds them is all the same */
	detail_wall(1, 0, 240, 128);
	CHECK(differ(was) > SIDE * SIDE / 2);   /* the plate's colour shows on bare metal */
	printf("rmb_look_probe: the detailed wall: %d of %d pixels of the plain picture's red, %d changed by the plate\n", red,
			SIDE * SIDE, differ(was));
}

/*
 * A model's glow (r_md5_glow, FIX582): a grey model with a glow picture of a darker blue on its left half and, of no
 * alpha, white on its right. Each view that has a pipeline of its own for it adds the one and leaves the other.
 */
static void
model_glow(int path)
{
	static const float all[12] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 }, grey[4] = { 0.5f, 0.5f, 0.5f, 1 };
	static const float black[4] = { 0, 0, 0, 1 };
	static const unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };
	static unsigned char was[sizeof(px)];
	rm_gb_uniforms_t u;
	rm_gb_resolve_t r;
	rmb_alias_draw_t d;
	rm_avert_t v[4];
	int i, k, on, tex[2], darker = 0, lit = 0, still_there = 0;

	memset(&u, 0, sizeof(u));
	mtl_mat_identity(u.cur);
	mtl_mat_identity(u.prev);
	mtl_mat_identity(u.nrm);
	memset(&r, 0, sizeof(r));
	r.scale = 1;
	tex[0] = plain_tex(0, 10, 90, 255);
	tex[1] = plain_tex(255, 255, 255, 0);

	for (on = 0; on < 2; on++)
	{
		begin();

		if (path == RM_GB_PATH_FORWARD)
		{
			rmb_pass_3d(0);
		}
		else
		{
			CHECK(rmb_gbuf_view_begin(path, SIDE, SIDE, 0, black));
			rmb_gbuf_set_motion(&u);

			if (path == RM_GB_PATH_GBUFFER)
			{
				CHECK(rmb_gbuf_resolve(&r));
				rmb_gbuf_set_motion(&u);
			}
		}

		solid(all, 0.5f, grey);

		for (k = 0; on && (k < 2); k++)
		{
			memset(&d, 0, sizeof(d));
			memset(v, 0, sizeof(v));
			d.tex = tex[k];
			d.glow = 1;
			d.cull = RMB_CULL_NONE;
			d.zfar = 1;

			for (i = 0; i < 4; i++)
			{
				v[i].pos[0] = (all[3 * i] + (k ? 1 : -1)) * 0.5f;
				v[i].pos[1] = all[3 * i + 1];
				v[i].pos[2] = 0.5f;
				v[i].pos[3] = v[i].color[0] = v[i].color[1] = v[i].color[2] = v[i].color[3] = 1;
			}

			CHECK(rmb_draw_alias(v, 4, idx, 6, &d, ident, &view));
		}

		if (path != RM_GB_PATH_FORWARD)
		{
			rmb_gbuf_view_end(&view, &view);
		}

		end();

		if (!on)
		{
			memcpy(was, px, sizeof(was));
		}
	}

	for (i = 0; i < SIDE * SIDE; i++)
	{
		const unsigned char *a = was + 4 * i, *b = px + 4 * i;

		darker += (b[0] < a[0]) || (b[1] < a[1]) || (b[2] < a[2]);
		lit += (abs(b[0] - a[0] - 90) <= 1) && (abs(b[1] - a[1] - 10) <= 1) && (b[2] == a[2]);
		still_there += !memcmp(a, b, 3);
	}

	CHECK(darker == 0);
	CHECK(lit == SIDE * SIDE / 2);
	CHECK(still_there == SIDE * SIDE / 2);
	printf("rmb_look_probe: the glow, path %d: %d pixels brighter by its colour, %d as they were, %d darker\n", path, lit,
			still_there, darker);
	rmb_texture_free(tex[0]);
	rmb_texture_free(tex[1]);
}

static void
walls_and_glow(void)
{
	detailed();
	model_glow(RM_GB_PATH_FORWARD);   /* rmb_resource.m's pipeline */
	model_glow(RM_GB_PATH_MOTION);    /* rmb_gbuf.m's, with the motion */
	model_glow(RM_GB_PATH_GBUFFER);
}

/*
 * FIX584: a view of 32 by 32 pixels that a MetalFX scaler enlarges into a rectangle of 44 by 40 of the frame, mode the
 * scaler: a wall of two colours, its left half with next to no blue, and over it, with water, a see-through face.
 * hand: the screen's blend that the view hands on, or NULL. unfit: the scaler is prepared for another size, so it gives
 * nothing and the view is stretched. gone: a view before this one handed a blend on and never ended. The answer is whether
 * the blend was taken. Each view starts without a history, so two with the same draws are the same picture but for a step.
 */
static const rm_viewport_t late_in = { .w = 32, .h = 32, .zfar = 1 }, late_out = { .x = 12, .y = 8, .w = 44, .h = 40, .zfar = 1 };

static int
late_view(int mode, int water, const float *hand, int unfit, int gone)
{
	static const float halves[2][12] = { { -1, -1, 0, 0, -1, 0, 0, 1, 0, -1, 1, 0 }, { 0, -1, 0, 1, -1, 0, 1, 1, 0, 0, 1, 0 } };
	static const float all[12] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 };
	static const float white[4] = { 1, 1, 1, 1 }, face[4] = { 0.1f, 0.1f, 0.2f, 0.6f };
	static const float black[4] = { 0, 0, 0, 1 };
	const rm_fx_size_t s = { unfit ? 40 : (int)late_in.w, (int)late_in.h, (int)late_out.w, (int)late_out.h, (int)late_out.x, (int)late_out.y };
	rm_gb_uniforms_t u;
	rm_gb_resolve_t r;
	int took = 0, i;

	memset(&u, 0, sizeof(u));
	mtl_mat_identity(u.cur);
	mtl_mat_identity(u.prev);
	mtl_mat_identity(u.nrm);
	u.material = MTL_GB_MAT_ALIAS;
	memset(&r, 0, sizeof(r));
	r.scale = 1;
	begin();
	CHECK(rmb_fx_prepare(mode, &s, 0, 0, 1));

	if (gone)
	{
		CHECK(rmb_fx_blend_late(face));
		rmb_fx_unready();
		CHECK(rmb_fx_prepare(mode, &s, 0, 0, 1));
	}

	rmb_fx_set_camera(ident, ident);
	CHECK(rmb_gbuf_view_begin(RM_GB_PATH_GBUFFER, (int)late_in.w, (int)late_in.h, 0, black));
	rmb_gbuf_set_motion(&u);

	for (i = 0; i < 2; i++)
	{
		quad_tex = plain_tex(150, 150, i ? 150 : 2, 255);
		quad_on(halves[i], 0.5f, white, 0, 1, &late_in);
		rmb_texture_free(quad_tex);
	}

	quad_tex = 0;

	CHECK(rmb_gbuf_resolve(&r));
	rmb_gbuf_set_motion(&u);

	if (water)
	{
		quad_on(all, 0.4f, face, 1, 0, &late_in);
	}

	if (hand)
	{
		took = rmb_fx_blend_late(hand);
	}

	rmb_gbuf_view_end(&late_in, &late_out);
	end();
	return took;
}

/* the frame is was with c over the view's rectangle alone */
static int
late_over(const unsigned char *was, const float *c)
{
	int x, y, k, n = 0;

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			const int in = (x >= late_out.x) && (x < late_out.x + late_out.w) && (y >= late_out.y) && (y < late_out.y + late_out.h);

			for (k = 0; k < 3; k++)
			{
				const int o = was[(y * SIDE + x) * 4 + 2 - k];
				const float want = in ? (1 - c[3]) * o + c[3] * 255 * c[k] : o;

				n += fabsf(at(x, y, k) - want) > 1.01f;
			}
		}
	}

	return n == 0;
}

static void
late(void)
{
	static const float flash[4] = { 1, 0.5f, 0.25f, 0.4f };
	static unsigned char was[sizeof(px)];
	const unsigned has = rmb_fx_support();
	int x, most = -255;

	if (!(has & RM_FX_HAS(RM_FX_DENOISED)) || !(has & RM_FX_HAS(RM_FX_TEMPORAL)))
	{
		printf("rmb_look_probe: after the denoiser: skipped: no denoised scaler on this GPU\n");
		return;
	}

	CHECK(!late_view(RM_FX_DENOISED, 0, NULL, 0, 0));
	memcpy(was, px, sizeof(was));
	CHECK((at(20, 24, 0) > 60) && (at(4, 24, 0) == 0));    /* the view is in its rectangle */
	CHECK(late_view(RM_FX_DENOISED, 0, flash, 0, 0));
	CHECK(late_over(was, flash));                          /* in the same frame, over the whole view, with its own colour */
	CHECK(!late_view(RM_FX_DENOISED, 0, NULL, 0, 0));
	CHECK(differ(was) == 0);                               /* and nothing of it in the next */
	CHECK(!late_view(RM_FX_DENOISED, 0, NULL, 0, 1));
	CHECK(differ(was) == 0);                               /* nor of one whose view never ended */
	CHECK(!late_view(RM_FX_DENOISED, 0, NULL, 1, 0));
	memcpy(was, px, sizeof(was));
	CHECK(rmb_fx_prepare(RM_FX_OFF, NULL, 0, 0, 0) == 0);  /* the refusal of the unfit view forgotten */
	CHECK(late_view(RM_FX_DENOISED, 0, flash, 1, 0));
	CHECK(late_over(was, flash));                          /* the scaler gave nothing: over the stretched view */
	CHECK(rmb_fx_prepare(RM_FX_OFF, NULL, 0, 0, 0) == 0);
	CHECK(!late_view(RM_FX_TEMPORAL, 0, flash, 0, 0));     /* any other scaler: the caller draws it in the view */
	rmb_fx_unready();
	CHECK(!rmb_fx_blend_late(flash));                      /* and no scaler */

	/* a face of 0.1, 0.1, 0.2 at 0.6 over the two halves: no pixel has more blue than the right one's, 150 * 0.4 + 51 * 0.6 */
	CHECK(!late_view(RM_FX_DENOISED, 1, NULL, 0, 0));

	for (x = (int)late_out.x; x < late_out.x + late_out.w; x++)
	{
		most = (at(x, 28, 2) > most) ? at(x, 28, 2) : most;
	}

	printf("rmb_look_probe: after the denoiser: the water's bluest pixel %d, left %d,%d,%d right %d,%d,%d\n", most, at(20, 28, 0), at(20, 28, 1), at(20, 28, 2),
			at(48, 28, 0), at(48, 28, 1), at(48, 28, 2));
	CHECK((most > 80) && (most < 100));
	rmb_fx_prepare(RM_FX_OFF, NULL, 0, 0, 0);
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

		if ((argc != 2) && ((argc != 3) || (strcmp(argv[2], "soft") && strcmp(argv[2], "detail") && strcmp(argv[2], "late"))))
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

		if ((argc == 2) || !strcmp(argv[2], "detail"))
		{
			walls_and_glow();
		}

		if ((argc == 2) || !strcmp(argv[2], "soft"))
		{
			soft_sprite();
		}

		if ((argc == 2) || !strcmp(argv[2], "late"))
		{
			late();
		}

		if (argc == 3)
		{
			rmb_detach();
			rmb_resources_close();
			rmb_close(&stats, &ledger);
			printf("rmb_look_probe: %d checks, %d failed\n", checks, failures);
			return failures != 0;
		}

		particles();
		zfix(0);
		zfix(1);
		wall(0, 20, 1, 40, 0);
		wall(1, 20, 1, 0, 0);
		CHECK((at(32, 32, 0) > 120) && (at(2, 32, 0) < 40));
		wall(1, 20, 1.4f, 40, 0);
		wall(1, -20, 1, 40, 1);   /* a light behind the wall */
		ripple(0);
		ripple(3.7f);
		bloom(0);
		bloom(1);   /* the same through a copy of the frame, as on a device that reads no framebuffer */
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
