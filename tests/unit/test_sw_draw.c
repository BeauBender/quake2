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
 * The software renderer's stretched and scaled pictures against a size
 * with no area (FIX40, src/client/refresh/soft/sw_draw.c): every path
 * that stretches a picture divides by the width or the height it is
 * given, so a width of zero with a positive height divided by zero. A
 * picture, a tinted picture or a raw frame of no area is now refused
 * before any of it: nothing is drawn, no rectangle is damaged and the
 * picture's pixels are never asked for. On arm64 an integer division by
 * zero does not trap, so the refusal is observed by those two calls.
 *
 * The file is included whole; the few renderer symbols it uses are
 * stubbed here (scale2x is the real one, from imgscale.c).
 *
 * =======================================================================
 */

#include "test.h"
#include "../../src/client/refresh/soft/sw_draw.c"

#define T_BUF_W 64
#define T_BUF_H 64

static pixel_t t_buffer[T_BUF_W * T_BUF_H];
pixel_t *vid_buffer = t_buffer;
int vid_buffer_width = T_BUF_W;
int vid_buffer_height = T_BUF_H;
byte d_8to24table[256 * 4];
static byte t_16to8[65536];
byte *d_16to8table = t_16to8;
static cvar_t t_retexturing;
cvar_t *r_retexturing = &t_retexturing;

static int t_damaged;		/* VID_DamageBuffer calls */
static int t_best;		/* Get_BestImageSize calls */
static image_t t_pic;		/* what R_FindPic finds */
static byte t_pixels[16 * 16];

void
VID_DamageBuffer(int u, int v)
{
	(void)u;
	(void)v;
	t_damaged++;
}

/* the one mip level the real one returns for an image with one level */
byte *
Get_BestImageSize(const image_t *image, int *req_width, int *req_height)
{
	t_best++;
	*req_width = image->width;
	*req_height = image->height;

	return image->pixels[0];
}

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;

	return &t_pic;
}

struct image_s *
R_FindPic(const char *name, findimage_t find_image)
{
	(void)name;
	(void)find_image;

	return &t_pic;
}

void
R_Convert32To8bit(const unsigned char *pic_in, pixel_t *pic_out, size_t size,
	qboolean transparent)
{
	(void)transparent;

	while (size--)
	{
		*pic_out++ = *pic_in;
		pic_in += 4;
	}
}

void
scale3x(const byte *src, byte *dst, int width, int height)
{
	memset(dst, src[0], (size_t)width * height * 9);
}

/* a width x height picture of colour 7, opaque, one mip level */
static void
t_setup(int width, int height)
{
	memset(t_buffer, 0, sizeof(t_buffer));
	memset(t_pixels, 7, sizeof(t_pixels));
	memset(&t_pic, 0, sizeof(t_pic));
	t_pic.width = t_pic.asset_width = width;
	t_pic.height = t_pic.asset_height = height;
	t_pic.pixels[0] = t_pixels;
	t_pic.mip_levels = 1;
	t_retexturing.value = 0;
	t_damaged = 0;
	t_best = 0;
}

/* nothing drawn, nothing damaged, the pixels never asked for */
static qboolean
t_untouched(void)
{
	static const pixel_t zero[T_BUF_W * T_BUF_H];

	return (t_damaged == 0) && (t_best == 0) &&
		(memcmp(t_buffer, zero, sizeof(t_buffer)) == 0);
}

TEST(sw_draw_stretchpic_draws_a_picture_with_area)
{
	t_setup(16, 16);
	RE_Draw_StretchPic(4, 4, 8, 12, "pics/t");

	T_CHECK(t_damaged > 0);
	T_EQ_INT(t_buffer[4 * T_BUF_W + 4], 7);
	T_EQ_INT(t_buffer[15 * T_BUF_W + 11], 7);
	T_EQ_INT(t_buffer[16 * T_BUF_W + 4], 0);
}

TEST(sw_draw_stretchpic_refuses_no_area)
{
	static const int sizes[][2] = {
		{0, 8},		/* the division by zero the card names */
		{-4, 8},
		{8, 0},
		{8, -4},
		{0, 0},
		{-1, -1},
	};
	size_t i;

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		t_setup(16, 16);
		RE_Draw_StretchPic(4, 4, sizes[i][0], sizes[i][1], "pics/t");
		T_CHECK(t_untouched());

		/* the transparent copy is the other path that divides */
		t_setup(16, 16);
		t_pic.transparent = true;
		RE_Draw_StretchPic(4, 4, sizes[i][0], sizes[i][1], "pics/t");
		T_CHECK(t_untouched());
	}
}

TEST(sw_draw_picscaled_refuses_no_area)
{
	/* a picture one pixel wide at half scale: no width, a height of 8 */
	t_setup(1, 16);
	RE_Draw_PicScaled(4, 4, "pics/t", 0.5f);
	T_CHECK(t_untouched());

	t_setup(16, 16);
	RE_Draw_PicScaled(4, 4, "pics/t", 1.0f);
	T_CHECK(t_damaged > 0);
	T_EQ_INT(t_buffer[4 * T_BUF_W + 4], 7);
}

TEST(sw_draw_picscaledcol_refuses_no_area)
{
	static const float tint[3] = {1.0f, 0.5f, 0.5f};
	static const float white[3] = {1.0f, 1.0f, 1.0f};

	/* the tinted path divides itself; the untinted one stretches */
	t_setup(1, 16);
	RE_Draw_PicScaledCol(4, 4, "pics/t", 0.5f, tint);
	T_CHECK(t_untouched());

	t_setup(1, 16);
	RE_Draw_PicScaledCol(4, 4, "pics/t", 0.5f, white);
	T_CHECK(t_untouched());

	t_setup(16, 16);
	RE_Draw_PicScaledCol(4, 4, "pics/t", 1.0f, tint);
	T_CHECK(t_damaged > 0);
}

TEST(sw_draw_stretchraw_refuses_no_area)
{
	static const byte frame[4 * 4] = {
		3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
	};
	static const int sizes[][4] = {
		/* w, h, cols, rows */
		{0, 8, 4, 4},
		{8, 0, 4, 4},
		{8, 8, 0, 0},	/* no frame: its height was divided by */
		{8, 8, 4, 0},
		{8, 8, 0, 4},
		{8, 8, -4, 4},
	};
	size_t i;

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		t_setup(16, 16);
		RE_Draw_StretchRaw(4, 4, sizes[i][0], sizes[i][1],
			sizes[i][2], sizes[i][3], frame, 8);
		T_CHECK(t_untouched());

		t_setup(16, 16);
		t_retexturing.value = 1;
		RE_Draw_StretchRaw(4, 4, sizes[i][0], sizes[i][1],
			sizes[i][2], sizes[i][3], frame, 8);
		T_CHECK(t_untouched());
	}

	t_setup(16, 16);
	RE_Draw_StretchRaw(4, 4, 8, 8, 4, 4, frame, 8);
	T_CHECK(t_damaged > 0);
	T_EQ_INT(t_buffer[4 * T_BUF_W + 4], 3);
}
