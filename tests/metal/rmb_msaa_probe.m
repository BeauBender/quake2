/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * r_msaa_samples (TASK360) on the GPU: the real back end and its shader
 * library on a layer without a window, 64 by 64 pixels read back, each
 * picture drawn with and without samples and compared. Without a Metal
 * device it says so and passes. It needs no ray tracing.
 *
 * Usage: rmb_msaa_probe <the directory of ref_metal.metallib>. Run by
 * tests/check-ref-metal.sh, with Metal's validation on.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rmb_internal.h"
#include "common/mtl_matrix.h"
#include "common/mtl_shader_math.h"

#define SIDE 64

typedef unsigned char shot_t[SIDE * SIDE * 4];   /* a frame, blue first */

static int checks, failures;
static int samples;   /* what every 3D pass of pass3d gets */
static int side = SIDE, across = SIDE;   /* the height and the width of the frame */
static float ident[16];
static rm_viewport_t view = { .w = SIDE, .h = SIDE, .zfar = 1 };
static int white_tex, lm_tex;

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

/* the textures that multisampling holds, which are gone afterwards */
static long
held(void)
{
	rmb_stats_t s;
	rm_ledger_t was, l;

	rmb_stats(&s, &was);
	rmb_msaa_drop();
	rmb_stats(&s, &l);
	return (long)rm_ledger_kind_live(&was, RM_OBJ_TEXTURE) - (long)rm_ledger_kind_live(&l, RM_OBJ_TEXTURE);
}

static unsigned long
splits(void)
{
	rmb_stats_t s;
	rm_ledger_t l;

	rmb_stats(&s, &l);
	return s.splits;
}

static void
begin(void)
{
	static const float teal[4] = { 0.1f, 0.3f, 0.5f, 1 };

	CHECK(rmb_frame_begin(across, side, across, side, teal));
}

static void
pass3d(int stencil)
{
	rmb_msaa_next(samples);
	CHECK(rmb_pass_3d(stencil));
	CHECK(rmb_msaa_pass() == samples);
}

static void
end(shot_t px)
{
	memset(px, 0, sizeof(shot_t));
	CHECK(rmb_read(px, sizeof(shot_t)));
	rmb_frame_end();
	CHECK(!rmb_msaa_pass());
}

/* ---- a triangle through each pipeline of the 3D pass ---- */

/* no side of it is upright or level */
static const float tri[3][2] = { { -0.8f, -0.7f }, { 0.75f, -0.55f }, { -0.1f, 0.8f } };

static void
alias(rmb_alias_draw_t d, const float *rgba, float z, float shift)
{
	static const unsigned short idx[3] = { 0, 1, 2 };
	rm_avert_t v[3];
	int i;

	memset(v, 0, sizeof(v));

	for (i = 0; i < 3; i++)
	{
		v[i].pos[0] = tri[i][0] + shift;
		v[i].pos[1] = tri[i][1];
		v[i].pos[2] = z;
		v[i].pos[3] = 1;
		v[i].pad[0] = SIDE;   /* a particle: its radius, and no soft rim */
		memcpy(v[i].color, rgba, sizeof(v[i].color));
	}

	d.zfar = (d.zfar > 0) ? d.zfar : 1;
	CHECK(rmb_draw_alias(v, 3, idx, 3, &d, ident, &view));
}

static void
world(int kind, int tex, int slice, const float *rgba, float z, float shift)
{
	static const unsigned idx[3] = { 0, 1, 2 };
	rm_wvert_t v[3];
	rmb_dyn_t d;
	int i;

	memset(v, 0, sizeof(v));
	memset(&d, 0, sizeof(d));

	for (i = 0; i < 3; i++)
	{
		v[i].pos[0] = tri[i][0] + shift;
		v[i].pos[1] = tri[i][1];
		v[i].pos[2] = z;
		v[i].pos[3] = 1;
		v[i].lmuv[0] = v[i].lmuv[1] = 2.0f / RM_LM_WIDTH;
	}

	d.kind = kind;
	d.tex = tex;
	memcpy(d.color, rgba, sizeof(d.color));
	d.lm.lmtex = lm_tex;
	d.lm.slice = slice;
	d.lm.env = MTL_LM_MODULATE;
	d.lm.scale = 1;
	CHECK(rmb_draw_world_dyn(v, 3, idx, 3, &d, ident, &view, 0));
}

static const float white[4] = { 1, 1, 1, 1 };

static void
pipe_draw(int pipe)
{
	const float xyz[9] = { tri[0][0], tri[0][1], 0, tri[1][0], tri[1][1], 0, tri[2][0], tri[2][1], 0 };
	rmb_alias_draw_t d;
	rm_plights_t l;

	memset(&d, 0, sizeof(d));
	memset(&l, 0, sizeof(l));
	d.depth_write = 1;

	switch (pipe)
	{
		case RM_PIPE_COLOR_BLEND:
			CHECK(rmb_draw_color(xyz, 3, white, ident, &view, 0));
			break;
		case RM_PIPE_WORLD_TEX:
			world(RM_DYN_TEX, white_tex, 0, white, 0.5f, 0);
			break;
		case RM_PIPE_WORLD_TEXC:
			world(RM_DYN_TEXC, white_tex, 0, white, 0.5f, 0);
			break;
		case RM_PIPE_WORLD_TEXC_BLEND:
			world(RM_DYN_TEXC_BLEND, white_tex, 0, white, 0.5f, 0);
			break;
		case RM_PIPE_WORLD_LM:
			world(RM_DYN_LM, white_tex, 0, white, 0.5f, 0);
			break;
		case RM_PIPE_WORLD_LIT:
			l.count = l.gamma = 1;
			rmb_draw_lights(&l);
			world(RM_DYN_LM, white_tex, 0, white, 0.5f, 0);
			rmb_draw_lights(NULL);
			break;
		case RM_PIPE_ALIAS:
			d.tex = white_tex;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_BLEND:
			d.tex = white_tex;
			d.blend = 1;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_ATEST:
			d.tex = white_tex;
			d.atest = 1;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_SHELL:
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_SHELL_BLEND:
			d.blend = 1;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_SHELL_ADD:
			d.add = 1;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_ALIAS_GLOW:
			d.tex = white_tex;
			d.glow = 1;
			d.depth_write = 0;
			alias(d, white, 0.5f, 0);
			break;
		case RM_PIPE_PARTICLE:
			d.point = 1;
			alias(d, white, 0.5f, 0);
			break;
		default:
			CHECK(!"a draw for every pipeline of the 3D pass");
	}
}

/* red of the triangle alone: 255, and 26 of the clear colour around it */
static int
red(const shot_t px, int x, int y)
{
	return px[(y * SIDE + x) * 4 + 2];
}

/* whether the 3 x 3 pixels around x, y are of one colour */
static int
flat(const shot_t px, int x, int y)
{
	int i, j;

	for (j = -1; j <= 1; j++)
	{
		for (i = -1; i <= 1; i++)
		{
			if ((x + i >= 0) && (x + i < SIDE) && (y + j >= 0) && (y + j < SIDE) &&
				memcmp(px + ((y + j) * SIDE + x + i) * 4, px + (y * SIDE + x) * 4, 4))
			{
				return 0;
			}
		}
	}

	return 1;
}

/* the edge of a triangle in every pipeline: values between the two it parts, and everything else as without samples */
static void
edges(int n)
{
	int pipe, x, y, i;

	for (pipe = 0; pipe < RM_PIPE_3D_COUNT; pipe++)
	{
		static shot_t off, on;
		int between0 = 0, between = 0, levels = 0, wrong = 0;
		unsigned char seen[256] = { 0 };

		samples = 0;
		begin();
		pass3d(0);
		pipe_draw(pipe);
		end(off);
		samples = n;
		begin();
		pass3d(0);
		pipe_draw(pipe);
		end(on);

		for (y = 0; y < SIDE; y++)
		{
			for (x = 0; x < SIDE; x++)
			{
				between0 += (red(off, x, y) != 26) && (red(off, x, y) != 255);
				seen[red(on, x, y)] = 1;
				between += (red(on, x, y) != 26) && (red(on, x, y) != 255);
				wrong += flat(off, x, y) && memcmp(off + (y * SIDE + x) * 4, on + (y * SIDE + x) * 4, 4);
			}
		}

		for (i = 27; i < 255; i++)
		{
			levels += seen[i];
		}

		CHECK(red(off, 30, 30) == 255 && red(off, 1, 1) == 26);
		CHECK(between0 == 0);
		CHECK(between > 40);
		CHECK(levels == n - 1);   /* one to n - 1 of n samples */
		CHECK(wrong == 0);
	}
}

/* ---- what is not the 3D view ---- */

static void
quad2d(float x0, float x1, int tex)
{
	rmb_vert2d_t v[4];
	int i;

	memset(v, 0, sizeof(v));

	for (i = 0; i < 4; i++)
	{
		const int right = (i == 1) || (i == 2), up = i > 1;

		v[i].pos[0] = right ? x1 : x0;
		v[i].pos[1] = up ? 1 : -1;
		v[i].pos[3] = 1;
		v[i].uv[0] = right ? 1 : 0;
		v[i].uv[1] = up ? 0 : 1;
		v[i].color[0] = v[i].color[1] = v[i].color[2] = v[i].color[3] = 1;
	}

	CHECK(rmb_draw_2d(rm_pipe_2d(RM_TEXENV_MODULATE, 0, 0), tex, RMB_SAMPLER(RMB_SMP_NEAREST, 1), 0, v, 4, ident));
}

/*
 * A picture of every byte value drawn before the view, beside its rectangle
 * (the tiles round a small view), or over it afterwards (the status bar, the
 * console): its pixels are the same with samples. The view is the left half.
 */
static void
beside(int n, int before)
{
	static unsigned char noise[SIDE * SIDE * 4];
	static shot_t shot[2];
	int k, i, tex, x, y, wrong = 0, edge = 0;
	unsigned r = 1;

	for (i = 0; i < SIDE * SIDE * 4; i++)
	{
		r = r * 1103515245u + 12345u;
		noise[i] = ((i & 3) == 3) ? 255 : (unsigned char)(r >> 16);
	}

	tex = rmb_texture_upload(0, noise, SIDE, SIDE, 0, 0);
	view.w = SIDE / 2;

	for (k = 0; k < 2; k++)
	{
		samples = k ? n : 0;
		begin();

		if (before)
		{
			quad2d(0, 1, tex);
		}

		pass3d(0);
		pipe_draw(RM_PIPE_ALIAS_SHELL);

		if (!before)
		{
			CHECK(rmb_pass_2d());
			quad2d(0, 1, tex);
		}

		end(shot[k]);
	}

	view.w = SIDE;
	rmb_texture_free(tex);

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			const int differ = memcmp(shot[0] + (y * SIDE + x) * 4, shot[1] + (y * SIDE + x) * 4, 4) != 0;

			wrong += differ && (x >= SIDE / 2);
			edge += differ && (x < SIDE / 2);
		}
	}

	CHECK(wrong == 0);
	CHECK(edge > 20);
	CHECK(red(shot[1], 50, 9) != red(shot[1], 51, 9) || red(shot[1], 50, 9) != red(shot[1], 52, 9));   /* it is there */
}

/* a second view of the frame without samples (the player model of a menu) is as in a frame that has none at all */
static void
second_view(int n)
{
	static shot_t shot[2];
	int k, x, y, wrong = 0;

	for (k = 0; k < 2; k++)
	{
		samples = k ? n : 0;
		begin();
		pass3d(0);
		pipe_draw(RM_PIPE_ALIAS_SHELL);
		CHECK(rmb_pass_3d(0));   /* rmb_msaa_next was for the first */
		CHECK(!rmb_msaa_pass());
		view.x = SIDE / 2;
		view.w = SIDE / 2;
		CHECK(rmb_draw_color((const float[12]){ -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 }, 4, (const float[4]){ 0, 0, 1, 1 }, ident, &view, 0));
		pipe_draw(RM_PIPE_WORLD_TEX);
		view.x = 0;
		view.w = SIDE;
		end(shot[k]);
	}

	for (y = 0; y < SIDE; y++)
	{
		for (x = SIDE / 2; x < SIDE; x++)
		{
			wrong += memcmp(shot[0] + (y * SIDE + x) * 4, shot[1] + (y * SIDE + x) * 4, 4) != 0;
		}
	}

	CHECK(wrong == 0);
	CHECK(memcmp(shot[0], shot[1], sizeof(shot_t)) != 0);
}

/* ---- in the middle of the pass ---- */

/*
 * A texture is rewritten between two draws of the view that read it (whole:
 * all of it, else a region of a slice, as a light's map is), which without
 * samples splits the command buffer: each draw has what the texture held when
 * it was made, the slice beside it is kept, and the frame is the one of two
 * textures that nothing rewrites.
 */
static void
rewritten(int n, int whole)
{
	static shot_t cut, uncut;
	unsigned char lm[16 * 16 * 4], green[4] = { 0, 255, 0, 255 };
	int i, k;

	for (i = 0; i < 16 * 16; i++)
	{
		memcpy(lm + 4 * i, green, 4);
	}

	samples = n;

	for (k = 0; k < 2; k++)
	{
		const int old_lm = lm_tex;
		const unsigned long was = splits();
		int tex = rmb_texture_upload(0, (const unsigned char[4]){ 255, 255, 255, 255 }, 1, 1, 0, 0), other = 0;

		if (k)
		{
			if (whole)
			{
				other = rmb_texture_upload(0, green, 1, 1, 0, 0);
			}
			else
			{
				other = rmb_texture_array(2);
				memset(lm, 255, sizeof(lm));
				CHECK(rmb_texture_region(other, 1, 0, 0, 16, 16, lm, 64));

				for (i = 0; i < 16 * 16; i++)
				{
					memcpy(lm + 4 * i, green, 4);
				}

				CHECK(rmb_texture_region(other, 0, 0, 0, 16, 16, lm, 64));
			}
		}

		begin();
		pass3d(0);

		if (whole)
		{
			world(RM_DYN_TEX, tex, 0, white, 0.6f, 0);
			CHECK(k || (rmb_texture_upload(tex, green, 1, 1, 0, 0) == tex));
			world(RM_DYN_TEX, k ? other : tex, 0, white, 0.5f, 0.4f);
		}
		else
		{
			world(RM_DYN_LM, tex, 0, white, 0.6f, 0);
			CHECK(k || rmb_texture_region(lm_tex, 0, 0, 0, 16, 16, lm, 64));
			lm_tex = k ? other : lm_tex;
			world(RM_DYN_LM, tex, 0, white, 0.5f, 0.4f);
			world(RM_DYN_LM, tex, 1, white, 0.4f, -0.5f);
			lm_tex = old_lm;
		}

		CHECK(rmb_msaa_pass() == n);
		CHECK(splits() == was + (!k && !n));
		end(k ? uncut : cut);

		if (!k && !whole)
		{
			/* as it was, for the next picture */
			memset(lm, 255, sizeof(lm));
			CHECK(rmb_texture_region(lm_tex, 0, 0, 0, 16, 16, lm, 64));
		}

		rmb_texture_free(tex);
		rmb_texture_free(other);
	}

	CHECK(memcmp(cut, uncut, sizeof(shot_t)) == 0);
	CHECK((red(cut, 20, 40) == 255) && (red(cut, 45, 40) == 0));
}

/* what is in front stays in front, the weapon's part of the depth too, and a stencil shadow darkens a place once */
static void
depths(int n)
{
	static shot_t shot[2];
	const float dark[4] = { 0, 0, 0, 0.5f }, grey[4] = { 0.2f, 0.2f, 0.2f, 1 };
	rmb_alias_draw_t far_ = { .depth_write = 1 }, weapon = { .depth_write = 1, .zfar = 0.3 };
	rmb_alias_draw_t shadow = { .blend = 1, .stencil = 1 };
	int k, x, y, wrong = 0;

	for (k = 0; k < 2; k++)
	{
		samples = k ? n : 0;
		begin();
		pass3d(1);
		alias(far_, white, 0.5f, 0);
		alias(far_, grey, 0.6f, 0.3f);     /* behind it */
		alias(shadow, dark, 0.4f, -0.2f);
		alias(shadow, dark, 0.4f, -0.1f);
		alias(weapon, grey, 0.9f, 0.5f);   /* 0.27 of the depth */
		end(shot[k]);
	}

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			wrong += flat(shot[0], x, y) && memcmp(shot[0] + (y * SIDE + x) * 4, shot[1] + (y * SIDE + x) * 4, 4);
		}
	}

	CHECK(wrong == 0);
	CHECK((red(shot[1], 30, 30) > 120) && (red(shot[1], 30, 30) < 135));   /* white, darkened once by the two */
}

/* a glow picture (TASK424) lies on the samples of its model, all of them and no other, and not on what is nearer */
static void
glow(int n)
{
	static shot_t shot[5];   /* the model, with its glow, that without samples, and the first two with something nearer */
	const float red40[4] = { 0.4f, 0, 0, 1 }, grey[4] = { 0.2f, 0.2f, 0.2f, 1 };
	rmb_alias_draw_t model = { .tex = white_tex, .depth_write = 1 }, near_ = { .depth_write = 1 };
	rmb_alias_draw_t lit = { .tex = white_tex, .glow = 1 };
	int k, x, y, apart = 0, edge = 0, wrong = 0, hidden = 0;

	for (k = 0; k < 5; k++)
	{
		samples = (k == 2) ? 0 : n;
		begin();
		pass3d(0);

		if (k > 2)
		{
			alias(near_, grey, 0.3f, 0.5f);
		}

		alias(model, red40, 0.5f, 0);

		if ((k != 0) && (k != 3))
		{
			alias(lit, red40, 0.5f, 0);
		}

		end(shot[k]);
	}

	for (y = 0; y < SIDE; y++)
	{
		for (x = 0; x < SIDE; x++)
		{
			/* of the clear colour's 26: 102 of the model, 204 with its glow, each by the share of the samples */
			const int m = red(shot[0], x, y) - 26, g = red(shot[1], x, y) - 26;

			apart += abs(g * (102 - 26) - m * (204 - 26)) > (102 - 26) + (204 - 26);
			edge += (m > 1) && (m < 102 - 26 - 1);
			wrong += flat(shot[2], x, y) && memcmp(shot[1] + (y * SIDE + x) * 4, shot[2] + (y * SIDE + x) * 4, 4);

			if (red(shot[3], x, y) == 51)
			{
				hidden++;
				wrong += red(shot[4], x, y) != 51;
			}
		}
	}

	CHECK((apart == 0) && (edge > 40));
	CHECK((red(shot[1], 30, 30) == 204) && (red(shot[2], 30, 30) == 204));
	CHECK((wrong == 0) && (hidden > 200));
}

/* ---- the targets ---- */

/* made at the first view that takes them, again at another size, dropped when asked; in memory or in the tiles alone */
static void
targets(int n)
{
	/* both sides halved, then one alone: each is a size of its own for the targets */
	static const int w[] = { SIDE, SIDE, SIDE / 2, SIDE, SIDE / 2, SIDE, SIDE }, h[] = { SIDE, SIDE, SIDE / 2, SIDE, SIDE, SIDE, SIDE / 2 };
	static shot_t shot[7];
	int k;

	for (k = 0; k < 7; k++)
	{
		samples = n;
		rmb_msaa_refuse = (k == 1) ? RMB_MSAA_REFUSE_TILES : 0;
		view.w = across = w[k];
		view.h = side = h[k];
		begin();
		pass3d(0);
		pipe_draw(RM_PIPE_ALIAS_SHELL);
		end(shot[k]);
	}

	view.w = across = SIDE;
	view.h = side = SIDE;
	CHECK(held() == 2);   /* those of the last size alone */
	rmb_msaa_refuse = 0;
	CHECK(memcmp(shot[0], shot[1], sizeof(shot_t)) == 0);
	CHECK(memcmp(shot[0], shot[3], sizeof(shot_t)) == 0);   /* back from the other size */
	CHECK(memcmp(shot[0], shot[5], sizeof(shot_t)) == 0);
	/* the small frame, whose rows are half as long: its triangle in the middle, its edge smoothed */
	CHECK(shot[2][(15 * (SIDE / 2) + 15) * 4 + 2] == 255 && shot[2][2] == 26);
	CHECK(shot[4][(31 * (SIDE / 2) + 15) * 4 + 2] == 255 && shot[4][2] == 26);
	CHECK(shot[6][(15 * SIDE + 31) * 4 + 2] == 255 && shot[6][2] == 26);
}

/* no target can be made, the copy of what was drawn before neither: the view is the one without samples, and it is known */
static void
refused(int n, int before)
{
	static shot_t shot[2];
	int k;

	CHECK(!rmb_msaa_failed());

	for (k = 0; k < 2; k++)
	{
		rmb_msaa_refuse = k ? RMB_MSAA_REFUSE_ALL : 0;
		begin();

		if (before)
		{
			quad2d(0.5f, 1, white_tex);
		}

		rmb_msaa_next(k ? n : 0);
		CHECK(rmb_pass_3d(0));
		CHECK(!rmb_msaa_pass());
		pipe_draw(RM_PIPE_ALIAS_SHELL);
		end(shot[k]);
	}

	rmb_msaa_refuse = 0;
	CHECK(rmb_msaa_failed());
	CHECK(held() == 0);
	CHECK(memcmp(shot[0], shot[1], sizeof(shot_t)) == 0);
	CHECK(rmb_msaa_open(n));   /* the next start of the renderer tries again */
	CHECK(!rmb_msaa_failed());
}

int
main(int argc, char **argv)
{
	@autoreleasepool
	{
		CAMetalLayer *layer = [CAMetalLayer layer];
		unsigned char texels[16 * 16 * 4];
		char err[256] = "";
		rmb_caps_t caps;
		rmb_stats_t stats, was;
		rm_ledger_t ledger;
		unsigned have;
		int n, done = 0;

		if (argc != 2)
		{
			return 2;
		}

		if (!rmb_open(&caps, err, sizeof(err)))
		{
			printf("rmb_msaa_probe: skipped: %s\n", err);
			return 0;
		}

		mtl_mat_identity(ident);

		if (!rmb_resources_open(argv[1], err, sizeof(err)) ||
			!rmb_attach((__bridge void *)layer, 0, err, sizeof(err)))
		{
			printf("rmb_msaa_probe: %s\n", err);
			return 1;
		}

		memset(texels, 255, sizeof(texels));
		white_tex = rmb_texture_upload(0, texels, 1, 1, 0, 0);
		lm_tex = rmb_texture_array(2);
		CHECK(rmb_texture_region(lm_tex, 0, 0, 0, 16, 16, texels, 64));
		CHECK(rmb_texture_region(lm_tex, 1, 0, 0, 16, 16, texels, 64));
		rewritten(0, 0);
		rewritten(0, 1);
		CHECK(held() == 0);
		have = rmb_msaa_counts();
		CHECK(have & (1u << 4));   /* every GPU that Metal runs on */

		for (n = 2; n < 32; n++)
		{
			if (!(have & (1u << n)))
			{
				continue;
			}

			rmb_stats(&was, &ledger);
			CHECK(rmb_msaa_open(n));
			rmb_stats(&stats, &ledger);
			CHECK(stats.pipelines == was.pipelines + RM_PIPE_3D_COUNT + 1);
			edges(n);
			CHECK(held() == 2);
			beside(n, 1);
			CHECK(held() == 3);   /* and the copy of what was drawn before */
			beside(n, 0);
			CHECK(held() == 2);
			second_view(n);
			rewritten(n, 0);
			rewritten(n, 1);
			depths(n);
			glow(n);
			targets(n);
			refused(n, 0);
			refused(n, 1);
			printf("rmb_msaa_probe: %d samples drawn\n", n);
			done++;

			/* pipelines for this count, and a pass that is asked for another: drawn as without samples, not wrong */
			begin();
			rmb_msaa_next(n + 1);
			CHECK(rmb_pass_3d(0) && !rmb_msaa_pass());
			rmb_frame_end();
		}

		CHECK(done > 0);
		rmb_texture_free(white_tex);
		rmb_texture_free(lm_tex);
		rmb_close(&stats, &ledger);
		CHECK(rm_ledger_clean(&ledger));
		CHECK(stats.failed == 0);
		CHECK(stats.draw_skips == 0);
	}

	printf("rmb_msaa_probe: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
