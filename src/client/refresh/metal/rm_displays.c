/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * The display of a screen, sharp (TASK452), the pure part:
 * header/rm_detail.h says what each function does. The C library alone.
 *
 * A screen's picture in the game is a few dozen texels wide. Here a larger
 * one is made of it, with nothing but the texels and the palette of the
 * player's own files and with letters that are strokes written down below:
 * no picture of anybody's is in this file.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "header/rm_detail.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_gbuf_math.h"   /* what the glass shows of a texel */

/*
 * Where the game's pictures have text: rows of lit texels that stand for
 * lines of it, read off each picture by hand (docs/runbook/TASK452.md). A
 * frame of a chain has its own, since its text has run on. Everything of a
 * display that is in no strip is enlarged as it is.
 */
typedef struct
{
	const char *name;   /* as rm_screen_t's */
	int nstrips;
	rm_display_strip_t strips[RM_DISPLAY_STRIPS];
	int soft;           /* its drawings are shaded blots and beams: they stay as soft as the game draws them */
} display_text_t;

/* a terminal's line: three texels, two of them lit and a shade; a letter is two wide */
#define TERM(x0, y0, x1, y1) { x0, y0, x1, y1, 2, 3, 3 }
/* a caption of one row of texels, and the pitch of its lines */
#define CAPTION(x0, y0, x1, y1, pitch) { x0, y0, x1, y1, 1, 1, pitch }
/* a label of a lit row and its shade */
#define LABEL(x0, y0, x1, y1, pitch) { x0, y0, x1, y1, 1, 2, pitch }

static const display_text_t texts[] = {
	{ "e1u1/+0comp10_1", 2, { TERM(6, 8, 64, 26), TERM(6, 27, 64, 33) }, 0 },
	{ "e1u1/+1comp10_1", 2, { TERM(6, 6, 64, 21), TERM(6, 22, 64, 34) }, 0 },
	{ "e1u1/+2comp10_1", 2, { TERM(6, 5, 64, 17), TERM(6, 18, 64, 33) }, 0 },
	{ "e1u1/+3comp10_1", 2, { TERM(6, 8, 64, 14), TERM(6, 15, 64, 33) }, 0 },
	{ "e1u1/+4comp10_1", 2, { TERM(6, 6, 64, 9), TERM(6, 10, 64, 34) }, 0 },
	{ "e1u1/comp3_1", 3, { TERM(5, 8, 20, 11), TERM(5, 11, 64, 26), TERM(36, 27, 64, 30) }, 0 },
	{ "e1u1/comp3_3", 2, { CAPTION(6, 8, 20, 9, 1), CAPTION(44, 45, 57, 50, 2) }, 0 },
	{ "e1u1/comp3_4", 6, { CAPTION(4, 8, 18, 9, 1), LABEL(52, 9, 60, 13, 2), LABEL(52, 14, 56, 16, 2), LABEL(52, 22, 60, 24, 2),
		CAPTION(27, 26, 42, 27, 1), LABEL(2, 29, 33, 31, 2) }, 0 },
	{ "e1u1/comp3_7", 6, { CAPTION(5, 8, 19, 9, 1), LABEL(54, 9, 60, 13, 2), LABEL(54, 14, 58, 16, 2), LABEL(54, 22, 60, 24, 2),
		CAPTION(35, 26, 47, 27, 1), LABEL(4, 29, 36, 31, 2) }, 0 },
	{ "e1u1/comp3_8", 4, { LABEL(6, 8, 20, 10, 2), { 46, 15, 52, 26, 1, 2, 3 }, CAPTION(43, 34, 49, 35, 1), CAPTION(50, 45, 57, 50, 2) }, 1 },
	{ "e1u1/comp5_2", 3, { CAPTION(6, 8, 20, 9, 1), CAPTION(40, 21, 43, 46, 4), CAPTION(44, 45, 57, 50, 2) }, 0 },
	{ "e1u1/comp5_3", 4, { LABEL(6, 8, 20, 10, 2), { 46, 15, 52, 26, 1, 2, 3 }, CAPTION(43, 34, 49, 35, 1), CAPTION(50, 45, 57, 50, 2) }, 1 },
	{ "e1u1/comp5_4", 1, { CAPTION(5, 8, 19, 9, 1) }, 0 },
};

#define TEXTS ((int)(sizeof(texts) / sizeof(texts[0])))

int
rm_display_soft(int row)
{
	const rm_screen_t *s = rm_screen(row);
	size_t i;

	for (i = 0; s && (i < sizeof(texts) / sizeof(texts[0])); i++)
	{
		if (!strcasecmp(s->name, texts[i].name))
		{
			return texts[i].soft;
		}
	}

	return 0;
}

int
rm_display_strips(int row, const rm_display_strip_t **strips)
{
	const rm_screen_t *s = rm_screen(row);
	int i;

	*strips = NULL;

	for (i = 0; s && (i < TEXTS); i++)
	{
		if (!strcasecmp(texts[i].name, s->name))
		{
			*strips = texts[i].strips;
			return texts[i].nstrips;
		}
	}

	return 0;
}

int
rm_display_box(int row, int *x0, int *y0, int *x1, int *y1)
{
	const rm_screen_t *s = rm_screen(row);
	int i;

	*x0 = *y0 = *x1 = *y1 = 0;

	if (!s || (s->nrects < 1) || (s->w < 1) || (s->h < 1))
	{
		return 0;
	}

	*x0 = s->w;
	*y0 = s->h;

	for (i = 0; (i < s->nrects) && (i < RM_SCREEN_RECTS); i++)
	{
		const rm_screen_rect_t *r = &s->rects[i];

		*x0 = (r->x0 < *x0) ? r->x0 : *x0;
		*y0 = (r->y0 < *y0) ? r->y0 : *y0;
		*x1 = (r->x1 > *x1) ? r->x1 : *x1;
		*y1 = (r->y1 > *y1) ? r->y1 : *y1;
	}

	/* the table's corners can be outside the picture */
	*x0 = (*x0 < 0) ? 0 : *x0;
	*y0 = (*y0 < 0) ? 0 : *y0;
	*x1 = (*x1 > s->w) ? s->w : *x1;
	*y1 = (*y1 > s->h) ? s->h : *y1;

	if ((*x1 <= *x0) || (*y1 <= *y0))
	{
		*x0 = *y0 = *x1 = *y1 = 0;
		return 0;
	}

	return ((s->w > RM_DISPLAY_SMALL) || (s->h > RM_DISPLAY_SMALL)) ? RM_DISPLAY_SCALE / 2 : RM_DISPLAY_SCALE;
}

int
rm_display_size(int row, int *w, int *h)
{
	int x0, y0, x1, y1;
	const int k = rm_display_box(row, &x0, &y0, &x1, &y1);

	*w = (x1 - x0) * k;
	*h = (y1 - y0) * k;
	return k;
}

void
rm_display_told(int row, rm_detail_t *d)
{
	const rm_screen_t *s = rm_screen(row);
	int x0, y0, x1, y1;
	const int k = rm_display_box(row, &x0, &y0, &x1, &y1);

	if (!k)
	{
		return;
	}

	d->color = (float)k;
	d->tile[0] = (float)s->w;
	d->tile[1] = (float)s->h;
	d->size[0] = (float)x0;
	d->size[1] = (float)y0;
}

/* ---- the letters ---------------------------------------------------------------------------- */

/*
 * Letters of our own, as strokes from point to point of a lattice five
 * wide and seven high (0, 0 is the top left): angular, some of them turned
 * round, as the signs of the base have theirs. They say nothing. The last
 * GLYPHS_NARROW are for a cell of half the width.
 */
typedef struct
{
	unsigned char n;
	unsigned char seg[8][4];
} glyph_t;

static const glyph_t glyphs[] = {
	/* the signs' own turned letters: the E, the R, the A without a bar, the S of corners */
	{ 4, { { 0, 0, 4, 0 }, { 4, 0, 4, 6 }, { 0, 6, 4, 6 }, { 1, 3, 4, 3 } } },
	{ 5, { { 4, 0, 4, 6 }, { 0, 0, 4, 0 }, { 0, 0, 0, 3 }, { 0, 3, 4, 3 }, { 2, 3, 0, 6 } } },
	{ 4, { { 0, 6, 0, 2 }, { 0, 2, 2, 0 }, { 2, 0, 4, 2 }, { 4, 2, 4, 6 } } },
	{ 5, { { 4, 0, 0, 0 }, { 0, 0, 0, 3 }, { 0, 3, 4, 3 }, { 4, 3, 4, 6 }, { 4, 6, 0, 6 } } },
	/* open to the left, with cut corners */
	{ 5, { { 0, 0, 3, 0 }, { 3, 0, 4, 1 }, { 4, 1, 4, 5 }, { 4, 5, 3, 6 }, { 3, 6, 0, 6 } } },
	{ 6, { { 0, 0, 0, 6 }, { 0, 0, 3, 0 }, { 3, 0, 4, 1 }, { 4, 1, 4, 5 }, { 4, 5, 3, 6 }, { 3, 6, 0, 6 } } },
	/* a bowl, and one upside down */
	{ 5, { { 0, 0, 0, 5 }, { 0, 5, 1, 6 }, { 1, 6, 3, 6 }, { 3, 6, 4, 5 }, { 4, 5, 4, 0 } } },
	{ 3, { { 0, 6, 0, 0 }, { 0, 0, 4, 0 }, { 4, 0, 4, 6 } } },
	/* forks and posts */
	{ 4, { { 0, 0, 0, 3 }, { 0, 3, 4, 3 }, { 4, 0, 4, 3 }, { 2, 3, 2, 6 } } },
	{ 4, { { 0, 6, 0, 3 }, { 0, 3, 4, 3 }, { 4, 6, 4, 3 }, { 2, 3, 2, 0 } } },
	{ 2, { { 0, 6, 4, 6 }, { 2, 0, 2, 6 } } },
	{ 4, { { 0, 0, 0, 6 }, { 2, 2, 2, 6 }, { 4, 0, 4, 6 }, { 0, 6, 4, 6 } } },
	{ 4, { { 0, 6, 0, 0 }, { 2, 4, 2, 0 }, { 4, 6, 4, 0 }, { 0, 0, 4, 0 } } },
	{ 3, { { 2, 6, 2, 3 }, { 2, 3, 0, 0 }, { 2, 3, 4, 0 } } },
	{ 3, { { 2, 0, 2, 3 }, { 2, 3, 0, 6 }, { 2, 3, 4, 6 } } },
	/* hooks and flags, turned */
	{ 3, { { 4, 0, 4, 6 }, { 4, 6, 0, 6 }, { 0, 6, 0, 4 } } },
	{ 3, { { 4, 0, 4, 6 }, { 4, 0, 0, 0 }, { 4, 3, 1, 3 } } },
	{ 3, { { 4, 0, 4, 6 }, { 4, 3, 0, 0 }, { 4, 3, 0, 6 } } },
	{ 4, { { 4, 6, 4, 0 }, { 4, 0, 0, 0 }, { 0, 0, 0, 3 }, { 0, 3, 4, 3 } } },
	{ 3, { { 0, 0, 4, 0 }, { 0, 0, 0, 4 }, { 0, 4, 3, 6 } } },
	{ 3, { { 4, 6, 4, 0 }, { 4, 0, 0, 6 }, { 0, 6, 0, 0 } } },
	{ 3, { { 4, 0, 0, 0 }, { 0, 0, 4, 6 }, { 4, 6, 0, 6 } } },
	/* wedges */
	{ 2, { { 0, 6, 2, 0 }, { 2, 0, 4, 6 } } },
	{ 3, { { 0, 0, 2, 6 }, { 2, 6, 4, 0 }, { 1, 0, 3, 0 } } },
	{ 4, { { 0, 2, 2, 0 }, { 2, 0, 4, 2 }, { 2, 0, 2, 6 }, { 0, 6, 4, 6 } } },
	/* boxes */
	{ 5, { { 0, 0, 4, 0 }, { 0, 0, 0, 6 }, { 0, 6, 4, 6 }, { 4, 6, 4, 4 }, { 2, 2, 2, 3 } } },
	{ 5, { { 0, 2, 4, 2 }, { 4, 2, 4, 6 }, { 4, 6, 0, 6 }, { 0, 6, 0, 2 }, { 0, 0, 0, 2 } } },
	{ 5, { { 0, 0, 4, 0 }, { 4, 0, 4, 4 }, { 4, 4, 0, 4 }, { 0, 4, 0, 0 }, { 4, 4, 4, 6 } } },
	/* bars */
	{ 3, { { 0, 1, 4, 1 }, { 0, 5, 4, 5 }, { 2, 1, 2, 5 } } },
	{ 3, { { 0, 0, 4, 0 }, { 1, 3, 4, 3 }, { 0, 6, 4, 6 } } },
	/* narrow */
	{ 1, { { 2, 0, 2, 6 } } },
	{ 2, { { 2, 1, 2, 2 }, { 2, 4, 2, 5 } } },
	{ 2, { { 2, 0, 2, 6 }, { 2, 6, 0, 5 } } },
	{ 2, { { 2, 0, 2, 2 }, { 2, 4, 2, 6 } } },
};

#define GLYPHS ((int)(sizeof(glyphs) / sizeof(glyphs[0])))
#define GLYPHS_NARROW 4

int
rm_display_glyphs(int narrow)
{
	return narrow ? GLYPHS_NARROW : GLYPHS - GLYPHS_NARROW;
}

/* a number of a place: the same for the same x and y, and no pattern across them */
static unsigned
display_hash(unsigned x, unsigned y)
{
	unsigned h = x * 0x9e3779b1u ^ (y + 0x7f4a7c15u) * 0x85ebca6bu;

	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return h;
}

int
rm_display_glyph(int x, int y, int narrow)
{
	const unsigned h = display_hash((unsigned)x, (unsigned)y);

	return narrow ? (GLYPHS - GLYPHS_NARROW) + (int)(h % GLYPHS_NARROW) : (int)(h % (GLYPHS - GLYPHS_NARROW));
}

float
rm_display_stroke(int glyph, float x, float y, float w, float h)
{
	/* the letter's box in its cell, which leaves the space to the next one and to the next line */
	const float half = 0.5f * (RM_DISPLAY_BOLD * ((w < h) ? w : h) + 0.4f);
	const float bx = half + 0.5f + 0.07f * w, by = half + 0.5f + 0.04f * h;
	const float bw = (w - 2.0f * bx) / 4.0f, bh = (h - by - (half + 0.5f + 0.08f * h)) / 6.0f;
	float best = 1e9f, glow, ex, ey;
	int i;

	if ((glyph < 0) || (glyph >= GLYPHS))
	{
		return 0.0f;
	}

	for (i = 0; i < glyphs[glyph].n; i++)
	{
		const unsigned char *s = glyphs[glyph].seg[i];
		const float ax = bx + bw * (float)s[0], ay = by + bh * (float)s[1];
		const float dx = bx + bw * (float)s[2] - ax, dy = by + bh * (float)s[3] - ay;
		const float len = dx * dx + dy * dy;
		float t = (len > 0.0f) ? ((x - ax) * dx + (y - ay) * dy) / len : 0.0f;
		float px, py, d;

		t = (t < 0.0f) ? 0.0f : (t > 1.0f) ? 1.0f : t;
		px = x - (ax + t * dx);
		py = y - (ay + t * dy);
		d = sqrtf(px * px + py * py);
		best = (d < best) ? d : best;
	}

	/* the stroke's light in the tube round it: RM_DISPLAY_GLOW at its edge, none RM_DISPLAY_REACH of the cell further out */
	glow = 1.0f - (best - half) / (RM_DISPLAY_REACH * ((w < h) ? w : h));
	glow = (glow < 0.0f) ? 0.0f : (glow > 1.0f) ? 1.0f : glow;
	/* and none at the cell's border, so the next cell's begins where this one's ends */
	ex = ((x < w - x) ? x : w - x) / (0.5f + 0.07f * w);
	ey = ((y < h - y) ? y : h - y) / (0.5f + 0.04f * h);
	ex = (ex < ey) ? ex : ey;
	ex = (ex < 0.0f) ? 0.0f : (ex > 1.0f) ? 1.0f : ex;
	glow = RM_DISPLAY_GLOW * glow * glow * ex * ex;
	best = half + 0.5f - best;
	best = (best < 0.0f) ? 0.0f : (best > 1.0f) ? 1.0f : best;
	return (best > glow) ? best : glow;
}

/* ---- the picture ---------------------------------------------------------------------------- */

#define KIND_GLASS 1   /* a texel under the glass */
#define KIND_TEXT 2    /* and one that a letter stands for */
#define KIND_STRIP 4   /* one in a strip of text: a letter or nothing */

typedef struct
{
	const rm_screen_t *s;
	const unsigned char *texels;
	const unsigned *palette;
	const unsigned char *scale;   /* what the upload makes of a byte, or NULL */
	unsigned char *kind;
} display_t;

/*
 * What the glass shows (mtl_gb_screen, as the albedo holds it, 0 to 1) of
 * the colour rgb of the palette, which the upload brightens first. The
 * larger picture is in these colours, not in the palette's: the glass makes
 * much of a bright texel and next to nothing of a dim one, so a sign's thin
 * strokes, which a pixel from afar holds only a part of, would lose their
 * light if the glass were made of the pixel; made of the picture, a part of
 * a stroke is that part of its light, from any distance.
 */
static void
display_glass(const display_t *p, const float *rgb, float *out)
{
	mtl_rgba_t t = { 0.0f, 0.0f, 0.0f, 1.0f };
	float up[3];
	int c;

	for (c = 0; c < 3; c++)
	{
		const int b = (rgb[c] < 0.0f) ? 0 : (rgb[c] > 255.0f) ? 255 : (int)(rgb[c] + 0.5f);
		const float f = rgb[c] - (float)(int)rgb[c];

		/* between two bytes, between what the upload makes of them */
		up[c] = p->scale ? (float)p->scale[(int)rgb[c] & 255] * (1.0f - f) + (float)p->scale[(((int)rgb[c] & 255) < 255) ? ((int)rgb[c] & 255) + 1 : 255] * f : (float)b;
	}

	t.r = up[0] / 255.0f;
	t.g = up[1] / 255.0f;
	t.b = up[2] / 255.0f;
	t = mtl_gb_screen(t);
	out[0] = (t.r < 1.0f) ? t.r : 1.0f;
	out[1] = (t.g < 1.0f) ? t.g : 1.0f;
	out[2] = (t.b < 1.0f) ? t.b : 1.0f;
}

static const unsigned char *
display_color(const display_t *p, int x, int y)
{
	return (const unsigned char *)&p->palette[p->texels[y * p->s->w + x]];
}

static int
display_max(const unsigned char *c)
{
	return (c[0] > c[1]) ? ((c[0] > c[2]) ? c[0] : c[2]) : ((c[1] > c[2]) ? c[1] : c[2]);
}

int
rm_display_lit(int m)
{
	return (m >= RM_DISPLAY_INK) ? 2 : (m >= RM_DISPLAY_LIT) ? 1 : 0;
}

/* the brightest texel of a line's rows at x, when that is ink and under the glass; else NULL */
static const unsigned char *
display_ink(const display_t *p, const rm_display_strip_t *st, int x, int ly)
{
	const unsigned char *best = NULL;
	int y;

	for (y = ly; (y < ly + st->ch) && (y < st->y1) && (y < p->s->h); y++)
	{
		const unsigned char *c;

		if ((x < 0) || (x >= p->s->w) || (y < 0) || !(p->kind[y * p->s->w + x] & KIND_GLASS))
		{
			continue;
		}

		c = display_color(p, x, y);

		if ((display_max(c) >= RM_DISPLAY_INK) && (!best || (display_max(c) > display_max(best))))
		{
			best = c;
		}
	}

	return best;
}

/*
 * The lines of a strip: with rgba NULL the texels that a letter stands for
 * are marked, else the letters are written into the picture, k pixels a
 * texel, whose first texel is bx, by and which is stride pixels wide.
 */
static void
display_text(const display_t *p, const rm_display_strip_t *st, unsigned char *rgba, int k, int bx, int by, int bw, int bh)
{
	int ly, x, y, i, j, c;

	if ((st->cw < 1) || (st->ch < 1) || (st->pitch < 1))
	{
		return;
	}

	for (ly = st->y0; ly < st->y1; ly += st->pitch)
	{
		const int rows = (ly + st->ch <= st->y1) ? st->ch : st->y1 - ly;

		for (x = st->x0; x < st->x1; )
		{
			int end = x, cx;

			while ((end < st->x1) && display_ink(p, st, end, ly))
			{
				end++;
			}

			if (end == x)
			{
				x++;
				continue;
			}

			/* a word from x up to end: its letters, the last one narrow where the word has a texel left over */
			for (cx = x; cx < end; cx += st->cw)
			{
				const int wide = (end - cx < st->cw) ? end - cx : st->cw;
				const int glyph = rm_display_glyph(cx, ly, wide < st->cw);
				float light = 0.0f, cover = 0.0f, best = -1.0f, hue[3] = { 0.0f, 0.0f, 0.0f }, dark[3], none[3] = { 0.0f, 0.0f, 0.0f }, stroke, band, most;
				int texs = 0, pixels = 0, code;

				if (!rgba)
				{
					for (y = ly; (y < ly + rows) && (y < p->s->h); y++)
					{
						for (i = cx; i < cx + wide; i++)
						{
							if ((y >= 0) && (p->kind[y * p->s->w + i] & KIND_GLASS))
							{
								p->kind[y * p->s->w + i] |= KIND_TEXT;
							}
						}
					}

					continue;
				}

				/* the light that the cell's texels give through the glass, and the brightest of them, whose colour the sign has */
				for (y = ly; (y < ly + rows) && (y < p->s->h); y++)
				{
					for (i = cx; i < cx + wide; i++)
					{
						if ((y >= 0) && (p->kind[y * p->s->w + i] & KIND_TEXT))
						{
							const unsigned char *t = display_color(p, i, y);
							const float own[3] = { (float)t[0], (float)t[1], (float)t[2] };
							float shown[3];

							display_glass(p, own, shown);
							light += shown[0] + shown[1] + shown[2];
							texs++;

							if (shown[0] + shown[1] + shown[2] > best)
							{
								best = shown[0] + shown[1] + shown[2];
								memcpy(hue, shown, sizeof(hue));
							}
						}
					}
				}

				most = (hue[0] > hue[1]) ? ((hue[0] > hue[2]) ? hue[0] : hue[2]) : ((hue[1] > hue[2]) ? hue[1] : hue[2]);

				if (!texs || !(most > 0.0f))
				{
					continue;
				}

				/* how much of the cell the sign and its glow fill, over the pixels that are written */
				for (j = 0; j < rows * k; j++)
				{
					for (i = 0; i < wide * k; i++)
					{
						const int tx = cx + i / k, ty = ly + j / k;

						if ((ty < p->s->h) && (p->kind[ty * p->s->w + tx] & KIND_TEXT))
						{
							cover += rm_display_stroke(glyph, (float)i + 0.5f, (float)j + 0.5f, (float)(wide * k), (float)(st->ch * k));
							pixels++;
						}
					}
				}

				/*
				 * The cell gives the light that its texels gave
				 * (RM_DISPLAY_LIGHT of it). The strokes are as bright as
				 * that takes, which is brighter than the texels were, in
				 * the brightest texel's colour and up to the glass's white
				 * in that colour. What the strokes cannot carry is a band
				 * under them, as a tube glows round a bright line, up to
				 * RM_DISPLAY_BAND of the strokes: a row of texels that is
				 * all white would be all band, and a sign must be read.
				 */
				hue[0] /= most;
				hue[1] /= most;
				hue[2] /= most;
				light = RM_DISPLAY_LIGHT * light / ((float)texs * (hue[0] + hue[1] + hue[2]));
				cover = pixels ? cover / (float)pixels : 0.0f;
				stroke = (cover > 0.0f) ? light / cover : 1.0f;
				stroke = (stroke < 1.0f) ? stroke : 1.0f;
				band = (cover < 1.0f) ? (light - stroke * cover) / (1.0f - cover) : 0.0f;
				band = (band > 0.0f) ? ((band < RM_DISPLAY_BAND * stroke) ? band : RM_DISPLAY_BAND * stroke) : 0.0f;
				display_glass(p, none, dark);

				/* the stroke's width in texels, which says from how far the sign is a sign (mtl_display_sharp) */
				code = (int)(255.0f * (RM_DISPLAY_BOLD * (float)(((wide < st->ch) ? wide : st->ch) * k) + 0.4f) / (float)k + 0.5f);
				code = (code < RM_DISPLAY_CODE) ? RM_DISPLAY_CODE : (code > 255) ? 255 : code;

				for (j = 0; j < rows * k; j++)
				{
					const int py = (ly - by) * k + j;

					for (i = 0; i < wide * k; i++)
					{
						const int tx = cx + i / k, ty = ly + j / k, px = (cx - bx) * k + i;
						float v;

						if ((px < 0) || (px >= bw) || (py < 0) || (py >= bh) || (ty >= p->s->h) ||
							!(p->kind[ty * p->s->w + tx] & KIND_TEXT))
						{
							continue;
						}

						v = band + (stroke - band) * rm_display_stroke(glyph, (float)i + 0.5f, (float)j + 0.5f, (float)(wide * k), (float)(st->ch * k));

						for (c = 0; c < 3; c++)
						{
							/* never darker than the glass where nothing is lit */
							rgba[((size_t)py * (size_t)bw + (size_t)px) * 4 + (size_t)c] = (unsigned char)(255.0f * ((hue[c] * v > dark[c]) ? hue[c] * v : dark[c]) + 0.5f);
						}

						rgba[((size_t)py * (size_t)bw + (size_t)px) * 4 + 3] = (unsigned char)code;
					}
				}
			}

			x = end;
		}
	}
}

/* a texel of a picture that repeats */
static int
display_wrap(int v, int n)
{
	v %= n;
	return (v < 0) ? v + n : v;
}

unsigned char *
rm_display_edges(const unsigned char *mask, int w, int h, int times)
{
	unsigned char *cur = malloc((size_t)w * (size_t)h), *next;
	int x, y, t;

	if (cur)
	{
		memcpy(cur, mask, (size_t)w * (size_t)h);
	}

	for (t = 0; cur && (t < times); t++, w *= 2, h *= 2)
	{
		/* the last time the quarters are the texel's own: the outline keeps a tooth of the raster's, and is no drawn curve */
		const int rule = t < times - RM_DISPLAY_TOOTH;

		next = malloc((size_t)w * (size_t)h * 4);

		for (y = 0; next && (y < h); y++)
		{
			for (x = 0; x < w; x++)
			{
				/* the texel and the four beside it: above, right, left, below */
				const unsigned char p = cur[y * w + x];
				const unsigned char a = cur[display_wrap(y - 1, h) * w + x], b = cur[y * w + display_wrap(x + 1, w)];
				const unsigned char c = cur[y * w + display_wrap(x - 1, w)], d = cur[display_wrap(y + 1, h) * w + x];
				unsigned char *out = &next[(size_t)(2 * y) * (size_t)(2 * w) + (size_t)(2 * x)];

				out[0] = (rule && (c == a) && (c != d) && (a != b)) ? a : p;
				out[1] = (rule && (a == b) && (a != c) && (b != d)) ? b : p;
				out[2 * w] = (rule && (d == c) && (d != b) && (c != a)) ? c : p;
				out[2 * w + 1] = (rule && (b == d) && (b != a) && (d != c)) ? d : p;
			}
		}

		free(cur);
		cur = next;
	}

	return cur;
}

int
rm_display_picture(int row, const unsigned char *texels, const unsigned *palette, const unsigned char *scale, unsigned char *rgba)
{
	display_t p;
	const rm_display_strip_t *strips;
	unsigned char *mask, *edges;
	int x0, y0, x1, y1, w, h, x, y, i, c, nstrips, times = 0;
	const int k = rm_display_box(row, &x0, &y0, &x1, &y1);
	unsigned spots, n;
	float none[3] = { 0.0f, 0.0f, 0.0f }, dead[3];

	if (!k || !texels || !palette || !rgba)
	{
		return 0;
	}

	while ((1 << times) < k)
	{
		times++;
	}

	p.s = rm_screen(row);
	p.texels = texels;
	p.palette = palette;
	p.scale = scale;

	w = (x1 - x0) * k;
	h = (y1 - y0) * k;
	p.kind = calloc((size_t)p.s->w * (size_t)p.s->h, 1);
	mask = calloc((size_t)p.s->w * (size_t)p.s->h, 1);

	if (!p.kind || !mask)
	{
		free(p.kind);
		free(mask);
		return 0;
	}

	for (y = 0; y < p.s->h; y++)
	{
		for (x = 0; x < p.s->w; x++)
		{
			for (i = 0; (i < p.s->nrects) && (i < RM_SCREEN_RECTS); i++)
			{
				const rm_screen_rect_t *r = &p.s->rects[i];

				if ((x >= r->x0) && (x < r->x1) && (y >= r->y0) && (y < r->y1))
				{
					p.kind[y * p.s->w + x] = KIND_GLASS;
				}
			}
		}
	}

	nstrips = rm_display_strips(row, &strips);

	for (i = 0; i < nstrips; i++)
	{
		display_text(&p, &strips[i], NULL, k, x0, y0, w, h);

		for (y = strips[i].y0; (y < strips[i].y1) && (y < p.s->h); y++)
		{
			for (x = strips[i].x0; (x < strips[i].x1) && (x < p.s->w); x++)
			{
				if ((x >= 0) && (y >= 0))
				{
					p.kind[y * p.s->w + x] |= KIND_STRIP;
				}
			}
		}
	}

	/*
	 * What is lit and in no strip of text: its outline, with the steps of a
	 * slope made one line. A dim texel is part of it only beside a bright
	 * one, where the artist smoothed an edge with it; alone it is a faint
	 * line or a glow, and stays soft.
	 */
	for (y = 0; y < p.s->h; y++)
	{
		for (x = 0; x < p.s->w; x++)
		{
			const int at = y * p.s->w + x;
			int lit = ((p.kind[at] == KIND_GLASS) && !rm_display_soft(row)) ? rm_display_lit(display_max(display_color(&p, x, y))) : 0;

			if (lit == 1)
			{
				static const int beside[4][2] = { { 0, -1 }, { 1, 0 }, { -1, 0 }, { 0, 1 } };

				for (i = 0, lit = 0; i < 4; i++)
				{
					const int bx = display_wrap(x + beside[i][0], p.s->w), by = display_wrap(y + beside[i][1], p.s->h);

					if ((p.kind[by * p.s->w + bx] == KIND_GLASS) && (rm_display_lit(display_max(display_color(&p, bx, by))) == 2))
					{
						lit = 1;
					}
				}
			}

			mask[at] = lit != 0;
		}
	}

	edges = rm_display_edges(mask, p.s->w, p.s->h, times);

	if (!edges)
	{
		free(p.kind);
		free(mask);
		return 0;
	}

	/*
	 * A pixel inside the outline has the colour of the lit texels round it,
	 * one outside it that of the dark ones, which is the glass with the glare
	 * that is painted into it: both as soft as the game's own picture is
	 * drawn, and one colour for each cell of the raster.
	 */
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			/* the colour is that of the raster's cell, from its middle */
			const int cell = (k >= RM_DISPLAY_LINES) ? k / RM_DISPLAY_LINES : 1;
			const float u = ((float)(x / cell * cell) + 0.5f * (float)cell) / (float)k - 0.5f;
			const float v = ((float)(y / cell * cell) + 0.5f * (float)cell) / (float)k - 0.5f;
			const int tx = (int)floorf(u), ty = (int)floorf(v);
			const float fx = u - (float)tx, fy = v - (float)ty;
			const int in = edges[(size_t)(y0 * k + y) * (size_t)(p.s->w * k) + (size_t)(x0 * k + x)];
			unsigned char *out = &rgba[((size_t)y * (size_t)w + (size_t)x) * 4];
			float sum = 0.0f, col[3] = { 0.0f, 0.0f, 0.0f }, shown[3];

			for (i = 0; i < 4; i++)
			{
				const int at = display_wrap(y0 + ty + (i >> 1), p.s->h) * p.s->w + display_wrap(x0 + tx + (i & 1), p.s->w);
				const unsigned char *own = (const unsigned char *)&palette[texels[at]];
				const float wgt = ((i & 1) ? fx : 1.0f - fx) * ((i >> 1) ? fy : 1.0f - fy);

				/* a letter's texel is neither: its cell is black but for the letter */
				/* nor is the frame round the glass: its edge is hard */
				if ((mask[at] != 0) == (in != 0) && (p.kind[at] & KIND_GLASS) && !(p.kind[at] & KIND_TEXT))
				{
					sum += wgt;

					for (c = 0; c < 3; c++)
					{
						col[c] += wgt * (float)own[c];
					}
				}
			}

			for (c = 0; c < 3; c++)
			{
				/* outside, a share of lit texels is a share of black: the glare ends at a lit edge */
				col[c] = in ? ((sum > 0.0f) ? col[c] / sum : 0.0f) : col[c];
			}

			display_glass(&p, col, shown);

			for (c = 0; c < 3; c++)
			{
				out[c] = (unsigned char)(255.0f * shown[c] + 0.5f);
			}

			out[3] = (p.kind[(y0 + y / k) * p.s->w + x0 + x / k] & KIND_GLASS) ? 255 : 0;
		}
	}

	free(edges);
	free(mask);

	for (i = 0; i < nstrips; i++)
	{
		display_text(&p, &strips[i], rgba, k, x0, y0, w, h);
	}

	/* a few spots of the raster that are dead, the glass with nothing lit: by the glass's size alone, so the frames of a chain have the same */
	display_glass(&p, none, dead);
	spots = (unsigned)((x1 - x0) * (y1 - y0)) / RM_DISPLAY_DEAD;

	for (n = 0; n < spots; n++)
	{
		const unsigned hs = display_hash(n, (unsigned)(w * 31 + h));
		const int cell = (k >= RM_DISPLAY_LINES) ? k / RM_DISPLAY_LINES : 1;
		const int sx = (int)(hs % (unsigned)(w / cell)) * cell, sy = (int)((hs >> 12) % (unsigned)(h / cell)) * cell;
		const int big = ((hs >> 28) & 3) == 0;

		for (y = 0; y < cell * (big ? 2 : 1); y++)
		{
			for (x = 0; x < cell * (big ? 2 : 1); x++)
			{
				if ((sx + x < w) && (sy + y < h))
				{
					for (c = 0; c < 3; c++)
					{
						rgba[((size_t)(sy + y) * (size_t)w + (size_t)(sx + x)) * 4 + (size_t)c] = (unsigned char)(255.0f * dead[c] + 0.5f);
					}
				}
			}
		}
	}

	free(p.kind);
	return 1;
}
