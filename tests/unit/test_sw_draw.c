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
 * The software renderer's 2D bounds (src/client/refresh/soft/sw_draw.c).
 * FIX40: every path that stretches a picture divides by the width or the
 * height it is given, so a width of zero with a positive height divided
 * by zero. A picture, a tinted picture or a raw frame of no area is now
 * refused before any of it: nothing is drawn, no rectangle is damaged and
 * the picture's pixels are never asked for. On arm64 an integer division
 * by zero does not trap, so the refusal is observed by those two calls.
 * FIX284: the right and bottom bounds against a size near INT_MAX, and a
 * tinted picture with no pixels. FIX281: the rows a character reads at a
 * fractional scale, and a scale that is not finite. FIX522: the border's
 * tile and a fill of any place and size.
 *
 * The file is included whole; the few renderer symbols it uses are
 * stubbed here (scale2x is the real one, from imgscale.c), R_FindImage
 * under a name of this object's own, since test_rm_md5load.c has one too.
 *
 * =======================================================================
 */

#include <limits.h>
#include <math.h>

#include "test.h"
#define R_FindImage t_swd_FindImage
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

/* each pixel three wide and three high: the column of a tripled pixel is
   enough for what is tested here */
void
scale3x(const byte *src, byte *dst, int width, int height)
{
	size_t i, n = (size_t)width * 3;
	int y;

	for (y = 0; y < height; y++, src += width, dst += n * 3)
	{
		for (i = 0; i < n; i++)
		{
			dst[i] = src[i / 3];
		}
		memcpy(dst + n, dst, n);
		memcpy(dst + 2 * n, dst, n);
	}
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

	/* and one pixel high: no height */
	t_setup(16, 1);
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

/*
 * The guard in RE_Draw_StretchPicImplementation() after
 * Get_BestImageSize(): a loaded picture with no width or no height (its
 * pixel size, not the size it is drawn at). Without it the picture's
 * height divides, and the rows are read from a picture with no rows. The
 * picture is drawn at the width of its asset so that the opaque copy
 * path is taken; the guard is the only thing that keeps it off the
 * buffer.
 */
TEST(sw_draw_stretchpic_refuses_a_picture_with_no_pixels)
{
	static const int sizes[][2] = {
		{16, 0},	/* no height */
		{0, 16},	/* no width */
	};
	size_t i;

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		static const pixel_t zero[T_BUF_W * T_BUF_H];

		/* the picture's pixels are 16 wide in the asset, and the
		   mip the real Get_BestImageSize() hands back has no area */
		t_setup(16, 16);
		t_pic.width = sizes[i][0];
		t_pic.height = sizes[i][1];
		RE_Draw_StretchPic(4, 4, 16, 16, "pics/t");
		T_CHECK(memcmp(t_buffer, zero, sizeof(t_buffer)) == 0);

		t_setup(16, 16);
		t_pic.width = sizes[i][0];
		t_pic.height = sizes[i][1];
		t_pic.transparent = true;
		RE_Draw_StretchPic(4, 4, 16, 16, "pics/t");
		T_CHECK(memcmp(t_buffer, zero, sizeof(t_buffer)) == 0);
	}
}

/*
 * RE_Draw_PicScaledCol() with a tint and a negative y (FIX40): the rows
 * above the buffer are skipped, as RE_Draw_StretchPicImplementation()
 * skips them, and nothing is written above the buffer. The frame buffer
 * has guard bytes on both sides.
 */
#define T_GUARD (T_BUF_W * 32)
#define T_FILL 0x55
#define T_GUARDB 0xaa

static pixel_t t_guarded[T_GUARD + T_BUF_W * T_BUF_H + T_GUARD];

static qboolean
t_guards_intact(void)
{
	size_t i;

	for (i = 0; i < T_GUARD; i++)
	{
		if (t_guarded[i] != T_GUARDB ||
			t_guarded[T_GUARD + T_BUF_W * T_BUF_H + i] != T_GUARDB)
		{
			return false;
		}
	}

	return true;
}

static void
t_tinted_at(int y)
{
	static const float tint[3] = {1.0f, 0.5f, 0.5f};

	t_setup(16, 16);
	memset(t_guarded, T_GUARDB, sizeof(t_guarded));
	memset(t_guarded + T_GUARD, T_FILL, T_BUF_W * T_BUF_H);
	memset(t_16to8, 9, sizeof(t_16to8));
	memset(d_8to24table, 255, sizeof(d_8to24table));
	vid_buffer = t_guarded + T_GUARD;

	RE_Draw_PicScaledCol(4, y, "pics/t", 1.0f, tint);

	vid_buffer = t_buffer;
}

TEST(sw_draw_picscaledcol_clips_a_negative_y)
{
	const pixel_t *frame = t_guarded + T_GUARD;

	/* one row above: 15 rows drawn, the first at row 0 */
	t_tinted_at(-1);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[0 * T_BUF_W + 4], 9);
	T_EQ_INT(frame[14 * T_BUF_W + 19], 9);
	T_EQ_INT(frame[15 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(frame[0 * T_BUF_W + 3], T_FILL);

	/* wholly above: nothing drawn, nothing written, and refused before
	   -y (which INT_MIN has no positive value for) and the pixels */
	t_tinted_at(-16);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[0 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(frame[15 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(t_best, 0);

	t_tinted_at(INT_MIN);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[0 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(t_best, 0);

	/* in range: all 16 rows, as before */
	t_tinted_at(2);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[1 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(frame[2 * T_BUF_W + 4], 9);
	T_EQ_INT(frame[17 * T_BUF_W + 19], 9);
	T_EQ_INT(frame[18 * T_BUF_W + 4], T_FILL);
}

/*
 * The right and bottom bounds of RE_Draw_StretchPicImplementation() and
 * RE_Draw_PicScaledCol() (FIX284): a width or height near INT_MAX must be
 * refused, not wrapped by "x + w" into a value that passes. Nothing is
 * drawn and no guard byte is touched.
 */
static void
t_guarded_setup(void)
{
	t_setup(16, 16);
	memset(t_guarded, T_GUARDB, sizeof(t_guarded));
	memset(t_guarded + T_GUARD, T_FILL, T_BUF_W * T_BUF_H);
	memset(t_16to8, 9, sizeof(t_16to8));
	memset(d_8to24table, 255, sizeof(d_8to24table));
	vid_buffer = t_guarded + T_GUARD;
}

static void
t_huge(int x, int y, int w, int h)
{
	t_guarded_setup();
	RE_Draw_StretchPic(x, y, w, h, "pics/t");
	vid_buffer = t_buffer;
}

static qboolean
t_frame_untouched(void)
{
	const pixel_t *frame = t_guarded + T_GUARD;
	size_t i;

	for (i = 0; i < T_BUF_W * T_BUF_H; i++)
	{
		if (frame[i] != T_FILL)
		{
			return false;
		}
	}

	return t_guards_intact();
}

TEST(sw_draw_stretchpic_refuses_a_width_or_height_that_wraps)
{
	/* the width compare alone: x + w wraps negative with the old sum
	   (x >= 2) while h fits; and the height compare alone, likewise */
	t_huge(4, 4, INT_MAX - 2, 8);
	T_CHECK(t_frame_untouched());
	T_EQ_INT(t_damaged, 0);

	t_huge(4, 4, 8, INT_MAX - 2);
	T_CHECK(t_frame_untouched());
	T_EQ_INT(t_damaged, 0);

	/* the extreme y is accepted as before (a negative y is clipped),
	   draws no row and writes nothing */
	t_huge(4, INT_MIN, 8, 8);
	T_CHECK(t_frame_untouched());

	/* the edges: exactly fitting is drawn, one more is not */
	t_huge(0, 0, T_BUF_W, T_BUF_H);
	T_CHECK(t_damaged > 0);
	t_huge(0, 0, T_BUF_W + 1, T_BUF_H);
	T_EQ_INT(t_damaged, 0);
	t_huge(0, 0, T_BUF_W, T_BUF_H + 1);
	T_EQ_INT(t_damaged, 0);
	t_huge(1, 0, T_BUF_W, T_BUF_H);
	T_EQ_INT(t_damaged, 0);
}

/*
 * One case per compare, so that each of the two is needed on its own. The
 * other compare passes in each case, and the offset on the wrapping axis
 * is large enough (a float near 2^31 is 128 apart; 2^25 * 63 is exact)
 * for "x + w" or "y + h" to wrap negative:
 *  - wide: a 2^25 x 1 asset at scale 63 is w = 2113929216, h = 63; at
 *    y = 0 the height fits, at x = 40000000 the old sum x + w wraps;
 *  - tall: a 1 x 2^25 asset is w = 63, h = 2113929216; at x = 0 the
 *    width fits, at y = 40000000 the old sum y + h wraps.
 * Reverting only the width compare fails the first case, only the height
 * compare the second.
 */
static void
t_scaledcol_wraps(int asset_w, int asset_h, int x, int y)
{
	static const float tint[3] = {1.0f, 0.5f, 0.5f};

	t_guarded_setup();
	t_pic.width = t_pic.asset_width = asset_w;
	t_pic.height = t_pic.asset_height = asset_h;
	RE_Draw_PicScaledCol(x, y, "pics/t", 63.0f, tint);
	vid_buffer = t_buffer;

	T_CHECK(t_frame_untouched());
	T_EQ_INT(t_damaged, 0);
}

TEST(sw_draw_picscaledcol_refuses_a_width_or_height_that_wraps)
{
	t_scaledcol_wraps(1 << 25, 1, 40000000, 0);	/* the width compare */
	t_scaledcol_wraps(1, 1 << 25, 0, 40000000);	/* the height compare */
}

/*
 * RE_Draw_PicScaledCol() after Get_BestImageSize() (FIX284): a loaded
 * image with no pixels, tinted, draws nothing, as the untinted path
 * refuses it. The asset is 16x16, so the bounds pass.
 */
TEST(sw_draw_picscaledcol_refuses_a_picture_with_no_pixels)
{
	static const int sizes[][2] = {
		{16, 0},	/* no height */
		{0, 16},	/* no width */
	};
	static const float tint[3] = {1.0f, 0.5f, 0.5f};
	size_t i;

	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		t_guarded_setup();
		t_pic.width = sizes[i][0];
		t_pic.height = sizes[i][1];
		RE_Draw_PicScaledCol(4, 4, "pics/t", 1.0f, tint);
		vid_buffer = t_buffer;

		T_CHECK(t_frame_untouched());
	}
}

/*
 * The transparent unscaled path of RE_Draw_StretchPicImplementation()
 * (FIX284): a 16x16 transparent picture drawn at its own size takes a
 * copy loop of its own, which must honour the clip like every other
 * path. Source row r holds colour r + 1.
 */
static void
t_transparent_at(int y)
{
	int r;

	t_guarded_setup();
	for (r = 0; r < 16; r++)
	{
		memset(t_pixels + r * 16, r + 1, 16);
	}
	t_pic.transparent = true;
	RE_Draw_StretchPic(4, y, 16, 16, "pics/t");
	vid_buffer = t_buffer;
}

TEST(sw_draw_stretchpic_transparent_unscaled_wholly_above_draws_nothing)
{
	/* refused before -y (which INT_MIN has no positive value for) and
	   before the pixels are asked for */
	t_transparent_at(-16);
	T_CHECK(t_frame_untouched());
	T_EQ_INT(t_best, 0);

	t_transparent_at(INT_MIN);
	T_CHECK(t_frame_untouched());
	T_EQ_INT(t_best, 0);
}

TEST(sw_draw_stretchpic_transparent_unscaled_partly_above_is_clipped)
{
	const pixel_t *frame = t_guarded + T_GUARD;
	int row, col;

	t_transparent_at(-4);
	T_CHECK(t_guards_intact());

	/* rows 0..11 hold source rows 4..15, columns 4..19 only */
	for (row = 0; row < T_BUF_H; row++)
	{
		for (col = 0; col < T_BUF_W; col++)
		{
			pixel_t want = T_FILL;

			if (row < 12 && col >= 4 && col < 20)
			{
				want = (pixel_t)(row + 4 + 1);
			}
			T_EQ_INT(frame[row * T_BUF_W + col], want);
		}
	}

	/* in range: all 16 rows, the first source row at row 2 */
	t_transparent_at(2);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[1 * T_BUF_W + 4], T_FILL);
	T_EQ_INT(frame[2 * T_BUF_W + 4], 1);
	T_EQ_INT(frame[17 * T_BUF_W + 19], 16);
	T_EQ_INT(frame[18 * T_BUF_W + 4], T_FILL);
}

/*
 * RE_Draw_CharScaled() at a fractional scale (FIX281). The atlas is
 * exactly the 128x128 conchars grid, or a hi-res one of twice that, with
 * guard bytes after it. Every glyph cell holds one colour (never 0, never
 * TRANSPARENT_COLOR) and no two cells that touch hold the same, so a row
 * read from the cell below, or from the guard past the atlas, shows in
 * the frame.
 */
#define T_ATLAS 128
#define T_ZOOM 2	/* the hi-res atlas: 16 x 16 pixels a glyph */

static byte t_atlas[T_ATLAS * T_ZOOM * (T_ATLAS + 16) * T_ZOOM];

static byte
t_cellval(int c)
{
	return (byte)(1 + (c % 100));
}

/* the pixels of glyph row r (of 8 * zoom) of character c */
static byte *
t_glyphrow(int c, int r, int zoom)
{
	return t_atlas + ((c >> 4) * 8 * zoom + r) * T_ATLAS * zoom +
		(c & 15) * 8 * zoom;
}

static void
t_atlas_setup(int zoom)
{
	int c, r;

	memset(t_atlas, 0xee, sizeof(t_atlas));
	for (c = 0; c < 256; c++)
	{
		for (r = 0; r < 8 * zoom; r++)
		{
			memset(t_glyphrow(c, r, zoom), t_cellval(c), 8 * zoom);
		}
	}

	t_setup(T_ATLAS, T_ATLAS);
	t_pic.width = t_pic.height = T_ATLAS * zoom;
	t_pic.pixels[0] = t_atlas;
	draw_chars = &t_pic;
}

TEST(sw_draw_charscaled_samples_only_its_cell_at_a_fractional_scale)
{
	static const float scales[] = {1.5f, 1.9f, 2.5f, 3.25f};
	size_t i;
	int c, k;

	for (i = 0; i < 2 * sizeof(scales) / sizeof(scales[0]); i++)
	{
		float scale = scales[i / 2];

		for (k = 0; k < 18; k++)
		{
			int rows = (int)(8 * scale);
			int cols = 8 * (int)scale;
			int u, v;

			c = (k == 0) ? 0 : (k == 1) ? 127 : 240 + (k - 2);
			if ((c & 127) == 32)
			{
				continue;
			}

			t_atlas_setup((i & 1) ? T_ZOOM : 1);
			RE_Draw_CharScaled(0, 0, c, scale);

			for (v = 0; v < T_BUF_H; v++)
			{
				for (u = 0; u < T_BUF_W; u++)
				{
					pixel_t want = (v < rows && u < cols) ?
						t_cellval(c) : 0;

					T_EQ_INT(t_buffer[v * T_BUF_W + u], want);
				}
			}
		}
	}
}

TEST(sw_draw_charscaled_fractional_scale_row_is_the_drawn_row_over_the_scale)
{
	static const float scales[] = {1.5f, 2.5f};
	size_t i;
	int v, u, r;

	for (i = 0; i < 2 * sizeof(scales) / sizeof(scales[0]); i++)
	{
		float scale = scales[i / 2];
		int zoom = (i & 1) ? T_ZOOM : 1;
		int rows = (int)(8 * scale);
		int cols = 8 * (int)scale;

		t_atlas_setup(zoom);
		/* 'A': its row r holds 10 + r */
		for (r = 0; r < 8 * zoom; r++)
		{
			memset(t_glyphrow('A', r, zoom), 10 + r, 8 * zoom);
		}

		RE_Draw_CharScaled(0, 0, 'A', scale);

		/* drawn row v shows atlas row (int)(v * zoom / scale), not
		   v * zoom / iscale */
		for (v = 0; v < rows; v++)
		{
			for (u = 0; u < cols; u++)
			{
				T_EQ_INT(t_buffer[v * T_BUF_W + u],
					10 + (int)(v * zoom / scale));
			}
		}
	}
}

TEST(sw_draw_charscaled_integer_scales_draw_each_glyph_pixel_scaled)
{
	int s, u, v, fstep;

	for (s = 1; s <= 8; s++)
	{
		t_atlas_setup(1);
		/* every pixel of the glyph for 'A' distinct */
		for (v = 0; v < 8; v++)
		{
			for (u = 0; u < 8; u++)
			{
				t_glyphrow('A', v, 1)[u] = (byte)(10 + v * 8 + u);
			}
		}

		RE_Draw_CharScaled(0, 0, 'A', (float)s);

		/* the column is the unchanged 16.16 step, truncated as it
		   always was (at scale 3 the step is 21845, so the third
		   column is still the first); the row is v / s */
		fstep = (int)((float)(T_ATLAS << 16) / ((float)s * T_ATLAS));

		for (v = 0; v < 8 * s; v++)
		{
			for (u = 0; u < 8 * s; u++)
			{
				T_EQ_INT(t_buffer[v * T_BUF_W + u],
					10 + (v / s) * 8 + ((u * fstep) >> 16));
			}
		}
	}
}

/*
 * NaN, the infinities and 1e30 are undefined in (int)scale: arm64 gives
 * them values that draw nothing by luck, so without the check they fail
 * under UBSAN=1 alone. 268435424 (the float below 2^28) converts, and
 * without the check it draws: iscale times the atlas size wraps, and the
 * row it samples is above the atlas.
 */
TEST(sw_draw_charscaled_refuses_a_scale_that_is_not_finite_or_too_large)
{
	static const float bad[] = {
		0.0f, 0.5f, -1.0f, -INFINITY, INFINITY, NAN, 1e30f,
		268435424.0f
	};
	size_t i;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
	{
		static const pixel_t zero[T_BUF_W * T_BUF_H];

		t_atlas_setup(1);
		RE_Draw_CharScaled(0, 0, 'A', bad[i]);
		T_CHECK(memcmp(t_buffer, zero, sizeof(t_buffer)) == 0);
		T_EQ_INT(t_damaged, 0);
	}
}

/*
 * RE_Draw_CharScaled() on the left and the right edge (FIX40, the check
 * FIX63 added): the columns outside the buffer are cut, the ones inside
 * keep their place in the glyph, and a character wholly outside draws
 * nothing, for any x. The buffer's rows touch, so a column that is not
 * cut lands at the other end of the row above or below; the guard bytes
 * hold what leaves the buffer.
 */
static void
t_char_at_edge(int x, float scale)
{
	const pixel_t *frame = t_guarded + T_GUARD;
	int cols = 8 * (int)scale;
	int rows = (int)(8 * scale);
	int fstep = (int)((float)(T_ATLAS << 16) / (scale * T_ATLAS));
	int row, col;

	t_atlas_setup(1);
	/* 'A': its column c holds 10 + c */
	for (row = 0; row < 8; row++)
	{
		for (col = 0; col < 8; col++)
		{
			t_glyphrow('A', row, 1)[col] = (byte)(10 + col);
		}
	}
	memset(t_guarded, T_GUARDB, sizeof(t_guarded));
	memset(t_guarded + T_GUARD, T_FILL, T_BUF_W * T_BUF_H);
	vid_buffer = t_guarded + T_GUARD;
	RE_Draw_CharScaled(x, 4, 'A', scale);
	vid_buffer = t_buffer;

	T_CHECK(t_guards_intact());
	for (row = 0; row < T_BUF_H; row++)
	{
		for (col = 0; col < T_BUF_W; col++)
		{
			long long u = (long long)col - x;
			int want = T_FILL;

			if (row >= 4 && row < 4 + rows && u >= 0 && u < cols)
			{
				want = 10 + (((int)u * fstep) >> 16);
			}
			T_EQ_INT(frame[row * T_BUF_W + col], want);
		}
	}
}

TEST(sw_draw_charscaled_is_clipped_at_the_left_and_right_edges)
{
	static const float scales[] = {1.0f, 1.5f, 2.5f};
	size_t i;

	for (i = 0; i < sizeof(scales) / sizeof(scales[0]); i++)
	{
		int cols = 8 * (int)scales[i];

		/* across each edge, by all but one column and by half */
		t_char_at_edge(1 - cols, scales[i]);
		t_char_at_edge(-4, scales[i]);
		t_char_at_edge(T_BUF_W - 4, scales[i]);
		t_char_at_edge(T_BUF_W - 1, scales[i]);

		/* touching each edge from inside, and from outside */
		t_char_at_edge(0, scales[i]);
		t_char_at_edge(T_BUF_W - cols, scales[i]);
		t_char_at_edge(-cols, scales[i]);
		t_char_at_edge(T_BUF_W, scales[i]);

		/* the integer limits */
		t_char_at_edge(INT_MIN, scales[i]);
		t_char_at_edge(INT_MAX, scales[i]);
	}
}

/*
 * The source row of a stretched picture, (skip + v) * pic_height / h
 * (FIX462): the product passes INT_MAX for a picture of tens of
 * thousands of rows with most of them above the buffer, and wrapped it
 * gives a row before the first one. One case for each of the four loops
 * that compute it. The picture is one pixel wide, its row r holds
 * t_tallval(r), and the bytes before and after it hold T_TALLGUARD, far
 * enough for the row that wrapped to read them.
 */
#define T_TALL_ROWS 50000
#define T_TALL_GUARD 40000
#define T_TALLGUARD 252

static byte t_tall[T_TALL_GUARD + T_TALL_ROWS + T_TALL_GUARD];

static byte
t_tallval(int row)
{
	return (byte)(1 + row % 250);
}

/* a 1 x rows picture, and a palette that keeps the low five bits of a
   colour through a red tint: colour c is drawn as 0x40 | (c & 31) */
static void
t_tall_setup(int rows)
{
	int i;

	t_guarded_setup();
	memset(t_tall, T_TALLGUARD, sizeof(t_tall));
	for (i = 0; i < rows; i++)
	{
		t_tall[T_TALL_GUARD + i] = t_tallval(i);
	}
	for (i = 0; i < 256; i++)
	{
		memset(d_8to24table + i * 4, (i & 31) * 8 + 4, 4);
	}
	for (i = 0; i < 32; i++)
	{
		t_16to8[i] = (byte)(0x40 | i);
	}
	t_pic.width = t_pic.asset_width = 1;
	t_pic.height = t_pic.asset_height = rows;
	t_pic.pixels[0] = t_tall + T_TALL_GUARD;
}

/* columns 4 to 3 + scale of the first drawn rows show the picture's last
   rows, each scale rows high; everything else is as it was */
static void
t_tall_check(int rows, int scale, int drawn, qboolean tinted)
{
	const pixel_t *frame = t_guarded + T_GUARD;
	int row, col;

	T_CHECK(t_guards_intact());
	for (row = 0; row < T_BUF_H; row++)
	{
		int want = T_FILL;

		if (row < drawn)
		{
			want = t_tallval(rows - (drawn - row + scale - 1) / scale);
			if (tinted)
			{
				want = 0x40 | (want & 31);
			}
		}
		for (col = 0; col < T_BUF_W; col++)
		{
			T_EQ_INT(frame[row * T_BUF_W + col],
				(col >= 4 && col < 4 + scale) ? want : T_FILL);
		}
	}
}

TEST(sw_draw_tall_picture_at_its_own_width_reads_its_own_rows)
{
	t_tall_setup(T_TALL_ROWS);
	RE_Draw_PicScaled(4, 64 - T_TALL_ROWS, "pics/t", 1.0f);
	vid_buffer = t_buffer;
	t_tall_check(T_TALL_ROWS, 1, 64, false);
}

TEST(sw_draw_tall_picture_scaled_reads_its_own_rows)
{
	/* 63 rows are drawn: this loop fills three rows at a time, so the
	   rows above the buffer are a multiple of three */
	t_tall_setup(32768);
	RE_Draw_PicScaled(4, 63 - 3 * 32768, "pics/t", 3.0f);
	vid_buffer = t_buffer;
	t_tall_check(32768, 3, 63, false);
}

TEST(sw_draw_tall_transparent_picture_scaled_reads_its_own_rows)
{
	t_tall_setup(32768);
	t_pic.transparent = true;
	RE_Draw_PicScaled(4, 63 - 3 * 32768, "pics/t", 3.0f);
	vid_buffer = t_buffer;
	t_tall_check(32768, 3, 63, false);
}

TEST(sw_draw_tall_tinted_picture_reads_its_own_rows)
{
	static const float red[3] = {1.0f, 0.0f, 0.0f};

	t_tall_setup(T_TALL_ROWS);
	RE_Draw_PicScaledCol(4, 64 - T_TALL_ROWS, "pics/t", 1.0f, red);
	vid_buffer = t_buffer;
	t_tall_check(T_TALL_ROWS, 1, 64, true);
}

/*
 * The columns of a picture stretched down from 32768 or more pixels wide
 * (FIX470): the 16.16 step (pic_width << 16) / w wrapped an int, so the
 * columns after the first were read from before the row, or, from 65536
 * on, from a wrong place inside it. The widest picture a loader lets
 * through is 2^27 (a .wal of 2^26 x 1, doubled by r_scale8bittextures).
 * The row is zero but for the columns that are to be read, which hold
 * 1 to 26, and has guard bytes on both sides.
 */
#define T_WIDE_MAX (1 << 27)
#define T_WIDE_GUARD 40000
#define T_WIDE_SCREEN 4096

static pixel_t t_screen[T_WIDE_SCREEN + 1];

enum { T_OPAQUE, T_TRANSPARENT, T_TINTED };

/* columns of the last wide picture drawn that show a guard byte */
static int t_guard_read;

/* the column that column u of a picture drawn w wide shows */
static size_t
t_column(int u, int pw, int w)
{
	return (size_t)(((uint64_t)u * (((uint64_t)pw << 16) / w)) >> 16);
}

/* a red tint draws colour c as 0x40 | (c & 31), as in t_tall_setup() */
static pixel_t
t_drawn(int u, int path)
{
	int c = 1 + u % 26;

	return (pixel_t)((path == T_TINTED) ? (0x40 | c) : c);
}

/* one row, wider than the other tests' buffer */
static void
t_screen_setup(void)
{
	memset(t_screen, T_FILL, sizeof(t_screen));
	vid_buffer = t_screen;
	vid_buffer_width = T_WIDE_SCREEN;
	vid_buffer_height = 1;
}

static void
t_screen_restore(void)
{
	vid_buffer = t_buffer;
	vid_buffer_width = T_BUF_W;
	vid_buffer_height = T_BUF_H;
}

/* how many of the first w columns show the wrong column */
static int
t_screen_wrong(int w, int path)
{
	int u, wrong = 0;

	for (u = 0; u < w; u++)
	{
		wrong += (t_screen[u] != t_drawn(u, path));
	}

	return wrong + (t_screen[w] != T_FILL);
}

/* draws a picture pw wide and one row high, w wide on the screen; mem has
   room for T_WIDE_MAX + 1 pixels between two guards, all zero */
static int
t_wide_wrong(byte *mem, int pw, int w, int path)
{
	static const float red[3] = {1.0f, 0.0f, 0.0f};
	byte *row = mem + T_WIDE_GUARD;
	int i, u, wrong;

	t_setup(16, 16);
	for (i = 0; i < 256; i++)
	{
		memset(d_8to24table + i * 4, (i & 31) * 8 + 4, 4);
	}
	for (i = 0; i < 32; i++)
	{
		t_16to8[i] = (byte)(0x40 | i);
	}

	memset(mem, T_TALLGUARD, T_WIDE_GUARD);
	memset(row + pw, T_TALLGUARD, T_WIDE_GUARD);
	for (u = 0; u < w; u++)
	{
		row[t_column(u, pw, w)] = (byte)(1 + u % 26);
	}

	/* the asset is as wide as it is drawn, as a hi-res replacement's
	   can be: the tinted path takes its size from it */
	t_pic.width = pw;
	t_pic.height = 1;
	t_pic.asset_width = w;
	t_pic.asset_height = 1;
	t_pic.pixels[0] = row;
	t_pic.transparent = (path == T_TRANSPARENT);

	t_screen_setup();
	if (path == T_TINTED)
	{
		RE_Draw_PicScaledCol(0, 0, "pics/t", 1.0f, red);
	}
	else
	{
		RE_Draw_StretchPic(0, 0, w, 1, "pics/t");
	}
	t_screen_restore();

	wrong = t_screen_wrong(w, path);

	t_guard_read = 0;
	for (u = 0; u < w; u++)
	{
		t_guard_read += (t_screen[u] ==
			((path == T_TINTED) ? (0x40 | (T_TALLGUARD & 31)) : T_TALLGUARD));
	}

	for (u = 0; u < w; u++)
	{
		row[t_column(u, pw, w)] = 0;
	}
	memset(row + pw, 0, T_WIDE_GUARD);

	return wrong;
}

/* the widths around each power of two up to the widest, against every
   screen width up to 64 and a few large ones */
static void
t_wide_path(int path)
{
	static const int large[] = {320, 1920, 3840, T_WIDE_SCREEN - 1,
		T_WIDE_SCREEN};
	byte *mem = calloc((size_t)T_WIDE_MAX + 2 * T_WIDE_GUARD + 1, 1);
	int bit, d, i, bad = 0;

	T_CHECK(mem != NULL);
	if (!mem)
	{
		return;
	}

	/* the width that FIX462 showed reading the guard bytes */
	i = t_wide_wrong(mem, 40000, 64, path);
	T_EQ_INT(t_guard_read, 0);
	T_EQ_INT(i, 0);

	for (bit = 15; bit <= 27; bit++)
	{
		for (d = -1; d <= 1; d++)
		{
			int pw = (1 << bit) + d;

			if (pw > T_WIDE_MAX)
			{
				continue;
			}

			for (i = 1; i <= 64; i++)
			{
				bad += (t_wide_wrong(mem, pw, i, path) != 0);
			}
			for (i = 0; i < (int)(sizeof(large) / sizeof(large[0])); i++)
			{
				bad += (t_wide_wrong(mem, pw, large[i], path) != 0);
			}
		}
	}

	T_EQ_INT(bad, 0);
	free(mem);
}

TEST(sw_draw_wide_picture_reads_its_own_columns)
{
	t_wide_path(T_OPAQUE);
}

TEST(sw_draw_wide_transparent_picture_reads_its_own_columns)
{
	t_wide_path(T_TRANSPARENT);
}

TEST(sw_draw_wide_tinted_picture_reads_its_own_columns)
{
	t_wide_path(T_TINTED);
}

/*
 * The widest cinematic frame: SCR_PlayCinematic holds width times height
 * to 2^24, so one row of 2^24, which r_retexturing triples.
 */
TEST(sw_draw_widest_cinematic_frame_reads_its_own_columns)
{
	enum { COLS = 1 << 24, W = 1920, H = 6 };
	static pixel_t screen[W * H];
	byte *frame = calloc(COLS, 1);
	int retex, u, v;

	T_CHECK(frame != NULL);
	if (!frame)
	{
		return;
	}

	for (retex = 0; retex <= 1; retex++)
	{
		int cols = retex ? 3 * COLS : COLS;
		int wrong = 0;

		t_setup(16, 16);
		t_retexturing.value = (float)retex;
		memset(frame, 0, COLS);
		for (u = 0; u < W; u++)
		{
			frame[t_column(u, cols, W) / (retex ? 3 : 1)] =
				(byte)(1 + u % 26);
		}

		memset(screen, T_FILL, sizeof(screen));
		vid_buffer = screen;
		vid_buffer_width = W;
		vid_buffer_height = H;
		RE_Draw_StretchRaw(0, 0, W, H, COLS, 1, frame, 8);
		t_screen_restore();

		for (v = 0; v < H; v++)
		{
			for (u = 0; u < W; u++)
			{
				wrong += (screen[v * W + u] != t_drawn(u, T_OPAQUE));
			}
		}
		T_EQ_INT(wrong, 0);
	}

	free(frame);
}

/*
 * RE_Draw_CharScaled() takes the same step from the atlas's width, which
 * a conchars of the player's own can make 32768 or more. Only the step is
 * tested: the glyph is at the offset the function computes for any width.
 */
TEST(sw_draw_charscaled_wide_atlas_reads_its_own_columns)
{
	enum { PW = 40000, GLYPH = (4 << 10) + (1 << 3) };	/* 'A' */
	static byte atlas[GLYPH + 8 * PW + 8];
	int s, u, v;

	for (v = 0; v < 8; v++)
	{
		for (u = 0; u < 8; u++)
		{
			atlas[GLYPH + v * PW + u] = (byte)(10 + u);
		}
	}

	for (s = 1; s <= 2; s++)
	{
		t_setup(16, 16);
		t_pic.width = t_pic.asset_width = PW;
		t_pic.height = t_pic.asset_height = 8;
		t_pic.pixels[0] = atlas;
		draw_chars = &t_pic;
		RE_Draw_CharScaled(0, 0, 'A', (float)s);

		for (v = 0; v < 8 * s; v++)
		{
			for (u = 0; u < 8 * s; u++)
			{
				T_EQ_INT(t_buffer[v * T_BUF_W + u], 10 + u / s);
			}
		}
	}
}

/*
 * Three edges (FIX470, left by the reviews of FIX40): a tinted picture
 * that ends on the last column is drawn, and so is the one row of a
 * tinted or a transparent picture whose other rows are above the buffer.
 */
TEST(sw_draw_picscaledcol_draws_up_to_the_last_column)
{
	static const float tint[3] = {1.0f, 0.5f, 0.5f};
	const pixel_t *frame = t_guarded + T_GUARD;

	t_guarded_setup();
	RE_Draw_PicScaledCol(T_BUF_W - 16, 4, "pics/t", 1.0f, tint);
	vid_buffer = t_buffer;

	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[4 * T_BUF_W + T_BUF_W - 16], 9);
	T_EQ_INT(frame[4 * T_BUF_W + T_BUF_W - 1], 9);
}

TEST(sw_draw_picscaledcol_draws_the_one_row_on_the_screen)
{
	const pixel_t *frame = t_guarded + T_GUARD;

	t_tinted_at(-15);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[0 * T_BUF_W + 4], 9);
	T_EQ_INT(frame[0 * T_BUF_W + 19], 9);
	T_EQ_INT(frame[1 * T_BUF_W + 4], T_FILL);
}

TEST(sw_draw_stretchpic_transparent_draws_the_one_row_on_the_screen)
{
	const pixel_t *frame = t_guarded + T_GUARD;

	/* row 15 of the source, which holds 16 */
	t_transparent_at(-15);
	T_CHECK(t_guards_intact());
	T_EQ_INT(frame[0 * T_BUF_W + 4], 16);
	T_EQ_INT(frame[0 * T_BUF_W + 19], 16);
	T_EQ_INT(frame[1 * T_BUF_W + 4], T_FILL);
}

/*
 * The border's tile and a fill (FIX522): whatever their place and size, the
 * pixels drawn are those of the rectangle that are in the picture, taken
 * here from sums in 64 bits, and no other byte is written. In a child, as a
 * write far outside ends the process.
 */
static void
t_rect(void (*draw)(int x, int y, int w, int h), int x, int y, int w, int h, qboolean tile)
{
	const pixel_t *frame = t_guarded + T_GUARD;
	int i, wrong = 0;

	memset(t_guarded + T_GUARD, T_FILL, T_BUF_W * T_BUF_H);
	draw(x, y, w, h);

	for (i = 0; i < T_BUF_W * T_BUF_H; i++)
	{
		const int u = i % T_BUF_W, v = i / T_BUF_W;
		const qboolean in = u >= x && u < (long long)x + w && v >= y && v < (long long)y + h;

		wrong += frame[i] != (!in ? T_FILL : tile ? t_pixels[v % 16 * 16 + u % 16] : 9);
	}

	if (wrong || !t_guards_intact())
	{
		t_fail(__FILE__, __LINE__, "%s at %d %d, size %d %d: %d pixels wrong, the bytes around the picture %s",
			tile ? "tile" : "fill", x, y, w, h, wrong, t_guards_intact() ? "intact" : "written");
	}
}

static void t_tile(int x, int y, int w, int h) { RE_Draw_TileClear(x, y, w, h, "backtile"); }
static void t_fill9(int x, int y, int w, int h) { RE_Draw_Fill(x, y, w, h, 9); }

static void
t_rects(void *tile)
{
	static const int at[] = { INT_MAX, INT_MAX - 1, INT_MAX - T_BUF_W, T_BUF_W, T_BUF_W - 1, 20, 1, 0, -1, -T_BUF_W,
		INT_MIN + 1, INT_MIN };
	const int n = sizeof(at) / sizeof(at[0]);
	int i;

	t_guarded_setup();

	for (i = 0; i < 16 * 16; i++)
	{
		t_pixels[i] = 10 + i % 97;
	}

	/* first the one that wrote past the end: its last row is far below the picture */
	t_rect(tile ? t_tile : t_fill9, 0, 20, T_BUF_W, INT_MAX, tile != NULL);

	for (i = 0; i < n * n * n * n && !t_failures(); i++)
	{
		t_rect(tile ? t_tile : t_fill9, at[i % n], at[i / n % n], at[i / n / n % n], at[i / n / n / n], tile != NULL);
	}
}

TEST(sw_draw_tileclear_stays_in_the_picture)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(t_rects, t_pixels, out, sizeof(out)), 0);
}

TEST(sw_draw_fill_stays_in_the_picture)
{
	char out[4096];

	T_EQ_INT(t_expect_exit(t_rects, NULL, out, sizeof(out)), 0);
}
