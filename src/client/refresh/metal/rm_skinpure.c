/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * A skin's detail up close (TASK437, TASK460): the pictures that get it,
 * and what is made of one on the player's machine (header/rm_skin.h).
 *
 * =======================================================================
 */

#include <stdlib.h>
#include <string.h>

#include "header/rm_skin.h"
#include "header/rm_md5.h"

#define HAND(x0, y0, x1, y1) { x0, y0, x1, y1, RM_SKIN_SOFT | RM_SKIN_WARM }
#define END { 0, 0, 0, 0, -1 }
#define V "models/weapons/v_"
#define ROW460 0.35f, 1.0f, 0.25f, 1.0f   /* TASK460: these skins have a texel for up to twice as many pixels as the railgun's, parts drawn out long, and flat faces of bare metal as large as a hand */
#define ROWCHAIN 0.2f, 1.0f, 0.25f, 1.0f  /* the chaingun's has the fewest texels for its size */
#define ROW97 0.2f, 1.0f, 0.0f, 0.0f      /* a skin of 1997: with the slopes of the painting's relief or with the highlight its model showed lines of single dark pixels along the borders of its faces, which the re-release's model does not (seen at 5120x2880), so its row has neither; and its texels are few, each a patch of the screen, on which a larger share of the grain read as sand */

/* TASK460: where the hands and arms are, in each skin's own texels (docs/runbook/TASK460.md): the skins of 1997 hold them twice */
static const rm_skin_box_t blast_97[] = { HAND(4, 57, 147, 130), HAND(151, 57, 295, 130), END };
static const rm_skin_box_t blast_rr[] = { HAND(0, 183, 160, 255), HAND(3, 27, 33, 62), HAND(165, 234, 205, 249), END };
static const rm_skin_box_t shotg_97[] = { HAND(0, 138, 125, 179), HAND(132, 138, 257, 178), HAND(168, 43, 202, 60), END };
static const rm_skin_box_t shotg_rr[] = { HAND(0, 6, 71, 162), END };
static const rm_skin_box_t shotg2_97[] = { HAND(0, 122, 106, 190), HAND(146, 123, 253, 191), END };
static const rm_skin_box_t shotg2_rr[] = { HAND(117, 23, 171, 102), HAND(150, 300, 255, 508), HAND(23, 295, 58, 322), END };
static const rm_skin_box_t machn_97[] = { HAND(10, 58, 135, 191), HAND(159, 58, 299, 191), END };
static const rm_skin_box_t machn_rr[] = { HAND(0, 110, 178, 255), END };
static const rm_skin_box_t launch_97[] = { HAND(3, 23, 54, 152), HAND(126, 23, 177, 152), HAND(9, 153, 110, 190), HAND(132, 153, 231, 190), END };
static const rm_skin_box_t launch_rr[] = { HAND(0, 6, 68, 169), HAND(0, 173, 160, 255), HAND(165, 230, 205, 249), END };
static const rm_skin_box_t hyperb_97[] = { HAND(82, 3, 145, 120), HAND(220, 3, 295, 122), END };
static const rm_skin_box_t hyperb_rr[] = { HAND(62, 120, 135, 255), END };
static const rm_skin_box_t bfg_97[] = { HAND(14, 93, 98, 188), HAND(122, 94, 209, 188), END };
static const rm_skin_box_t bfg_rr[] = { HAND(0, 93, 84, 255), END };
static const rm_skin_box_t handgr_97[] = { HAND(0, 0, 307, 194), END };
static const rm_skin_box_t handgr_rr[] = { HAND(0, 0, 255, 511), END };

const rm_skin_row_t rm_skin_rows[] = {
	{ V "rail/skin.pcx", 308, 181, 0x65effd2a3d63b19full, NULL, NULL, 1.0f, 0.0f, 1.0f, 1.0f },
	{ V "rail/md5/skin.png", 256, 256, 0xf179d9790cace20full, NULL, NULL, 1.0f, 0.0f, 1.0f, 1.0f },
	{ V "rail/md5/skin_glow.png", 256, 256, 0xceffd5341e8cb6a9ull, V "rail/md5/skin.png", NULL, 1.0f, 0.0f, 1.0f, 1.0f },
	{ V "blast/skin.pcx", 296, 164, 0xa2cdf8e92d99b32full, NULL, blast_97, ROW97 },
	{ V "blast/md5/skin.png", 256, 256, 0x93acdd57b07a57b6ull, NULL, blast_rr, ROW460 },
	{ V "blast/md5/skin_glow.png", 256, 256, 0xab32bb12dc759435ull, V "blast/md5/skin.png", NULL, ROW460 },
	{ V "shotg/skin.pcx", 264, 180, 0xa928d59a9aef1be2ull, NULL, shotg_97, ROW97 },
	{ V "shotg/md5/skin.png", 256, 256, 0x2377fb4985fe45ecull, NULL, shotg_rr, ROW460 },
	/* the shotgun's glow picture (256x256, 0x997f24f698a98021) has no row: its display is stripes of one texel, and read smoothed they lost a quarter of their light (the brightest tenth 172 of 255 as it is, 130 with a row); drawn as it is */
	{ V "shotg2/skin.pcx", 296, 194, 0x9434e526ea62392aull, NULL, shotg2_97, ROW97 },
	{ V "shotg2/md5/skin.png", 256, 512, 0x1863e3c911c4766cull, NULL, shotg2_rr, ROW460 },
	{ V "machn/skin.pcx", 300, 194, 0xf8746bc3785c733eull, NULL, machn_97, ROW97 },
	{ V "machn/md5/skin.png", 256, 256, 0x6d40247c0acc3985ull, NULL, machn_rr, ROW460 },
	{ V "chain/skin.pcx", 264, 164, 0xc54f9ecac56cddd3ull, NULL, NULL, ROW97 },
	{ V "chain/md5/skin.png", 256, 256, 0x1cd1021f67769198ull, NULL, NULL, ROWCHAIN },
	{ V "launch/skin.pcx", 248, 194, 0x4b10715b9f3799d4ull, NULL, launch_97, ROW97 },
	{ V "launch/md5/skin.png", 256, 256, 0xf1f17ec27d38f0eeull, NULL, launch_rr, ROW460 },
	{ V "launch/md5/skin_glow.png", 256, 256, 0xff36037b7b36d6f1ull, V "launch/md5/skin.png", NULL, ROW460 },
	/* the rocket launcher's skin of 1997 (252x194, 0x1edfd5db030ab91e) has no row: its top face has so few texels that the rust's dots, a texel each, ran into blots and the grain read as ripples, worse than drawn as it is */
	{ V "rocket/md5/skin.png", 256, 256, 0x67bd147bb78d7e33ull, NULL, NULL, ROW460 },
	{ V "rocket/md5/skin_glow.png", 256, 256, 0xff05b3d5670b9645ull, V "rocket/md5/skin.png", NULL, ROW460 },
	{ V "hyperb/skin.pcx", 296, 194, 0x9f2d649fa172f0caull, NULL, hyperb_97, ROW97 },
	{ V "hyperb/md5/skin.png", 256, 256, 0x7344ec74c73fe64bull, NULL, hyperb_rr, ROW460 },
	{ V "hyperb/md5/skin_glow.png", 256, 256, 0x3a8fbad2ba8384c3ull, V "hyperb/md5/skin.png", NULL, ROW460 },
	{ V "bfg/skin.pcx", 216, 195, 0x8318577a7b21a173ull, NULL, bfg_97, ROW97 },
	{ V "bfg/md5/skin.png", 256, 256, 0x1391e35911b19f76ull, NULL, bfg_rr, ROW460 },
	{ V "bfg/md5/skin_glow.png", 256, 256, 0x85913116d79d12a6ull, V "bfg/md5/skin.png", NULL, ROW460 },
	{ V "handgr/skin.pcx", 308, 195, 0x0c8d2d1941bce4a5ull, NULL, handgr_97, ROW97 },
	{ V "handgr/md5/skin.png", 256, 512, 0x0f43e68fd09591e5ull, NULL, handgr_rr, ROW460 },
	{ V "handgr/md5/skin_glow.png", 256, 512, 0x7c8a0d799b560ec5ull, V "handgr/md5/skin.png", NULL, ROW460 },
	{ NULL, 0, 0, 0ull, NULL, NULL, 0.0f, 0.0f, 0.0f, 0.0f }
};

const rm_skin_row_t *
rm_skin_row(const char *name, int w, int h, const unsigned char *rgba, unsigned long long *sum)
{
	const rm_skin_row_t *r = rm_skin_rows;

	while (name && r->name && strcmp(r->name, name))
	{
		r++;
	}

	if (!name || !r->name || !rgba)
	{
		return (name && r->name) ? r : NULL;
	}

	*sum = rm_md5_sum(RM_MD5_SUM, rgba, (long)w * h * 4);
	return ((r->w == w) && (r->h == h) && (r->sum == *sum)) ? r : NULL;
}

void
rm_skin_mask(const unsigned char *rgba, int w, int h, unsigned char *mask)
{
	const int n = w * h;
	int i, k, pass, changed;

	memset(mask, 0, (size_t)n);
	mask[0] = 1;

	/* forward and backward until nothing joins: a few rounds for an atlas's ground */
	do
	{
		changed = 0;

		for (pass = 0; pass < 2; pass++)
		{
			for (k = 0; k < n; k++)
			{
				const int x = (i = pass ? n - 1 - k : k) % w, y = i / w;

				if (!mask[i] && !memcmp(rgba + i * 4, rgba, 4) && (((x > 0) && mask[i - 1]) || ((x < w - 1) && mask[i + 1]) ||
					((y > 0) && mask[i - w]) || ((y < h - 1) && mask[i + w])))
				{
					mask[i] = changed = 1;
				}
			}
		}
	}
	while (changed);
}

/* what the boxes say of the texel at x, y of the colour c: the last box that holds it counts */
static unsigned char
rm_skin_what(const rm_skin_box_t *b, int x, int y, const unsigned char *c)
{
	/* skin's colours: red over green over blue, not dark, the blue from 44 to 80 hundredths of the red (wood and brass have less, steel more) */
	const int warm = (c[0] >= c[1]) && (c[1] >= c[2]) && (c[0] >= 40) && (c[2] * 100 >= c[0] * 44) && (c[2] * 100 <= c[0] * 80);
	int what = RM_SKIN_BARE;

	for (; b && (b->what >= 0); b++)
	{
		if ((x >= b->x0) && (x <= b->x1) && (y >= b->y0) && (y <= b->y1) && (warm || !(b->what & RM_SKIN_WARM)))
		{
			what = b->what & 255;
		}
	}

	return (unsigned char)what;
}

/* the texels about texel i of pad, four bytes each, that m does not mask: how many, and of each byte the sum, the least and the most */
static int
rm_skin_about(const unsigned char *pad, const unsigned char *m, int w, int h, int i, int *sum, unsigned char *lo, unsigned char *hi)
{
	int x, y, c, n = 0;

	for (y = i / w - 1; y <= i / w + 1; y++)
	{
		for (x = i % w - 1; x <= i % w + 1; x++)
		{
			if ((x < 0) || (x >= w) || (y < 0) || (y >= h) || (m && m[y * w + x]))
			{
				continue;
			}

			for (c = 0; c < 4; c++)
			{
				const unsigned char v = pad[(y * w + x) * 4 + c];

				sum[c] += v;
				lo[c] = (v < lo[c]) ? v : lo[c];
				hi[c] = (v > hi[c]) ? v : hi[c];
			}

			n++;
		}
	}

	return n;
}

int
rm_skin_make(const unsigned char *rgba, const unsigned char *mask, int w, int h, int glow, const rm_skin_box_t *boxes,
		unsigned char *lo, unsigned char *hi)
{
	const int n = w * h;
	unsigned char *pad = malloc((size_t)n * 6), *m = pad ? pad + n * 4 : NULL, *m2 = pad ? pad + n * 5 : NULL;
	unsigned char l[4] = { 0, 0, 0, 0 }, u[4] = { 0, 0, 0, 0 };
	int i, c, pass, cnt, sum[4];

	if (!pad)
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		const int a = glow ? rgba[i * 4 + 3] : 255;

		for (c = 0; c < 3; c++)
		{
			pad[i * 4 + c] = (unsigned char)((rgba[i * 4 + c] * a + 127) / 255);
		}

		pad[i * 4 + 3] = rm_skin_what(boxes, i % w, i / w, rgba + i * 4);
		m[i] = mask ? mask[i] : 0;
	}

	/* the colours beside the ground spread into it, a texel a round */
	for (pass = 0; pass < RM_SKIN_PAD; pass++)
	{
		memcpy(m2, m, (size_t)n);

		for (i = 0; i < n; i++)
		{
			sum[0] = sum[1] = sum[2] = sum[3] = 0;
			l[3] = RM_SKIN_BARE;
			cnt = m[i] ? rm_skin_about(pad, m, w, h, i, sum, l, u) : 0;

			/* the ground takes the mean colour beside it, and is the softest thing beside it */
			for (c = 0; cnt && (c < 4); c++)
			{
				pad[i * 4 + c] = (c < 3) ? (unsigned char)(sum[c] / cnt) : l[3];
			}

			m2[i] = m[i] && !cnt;
		}

		memcpy(m, m2, (size_t)n);
	}

	for (i = 0; i < n; i++)
	{
		const unsigned char *p = pad + i * 4;

		memcpy(l, p, 4);
		memcpy(u, p, 4);
		sum[0] = sum[1] = sum[2] = sum[3] = 0;
		rm_skin_about(pad, NULL, w, h, i, sum, l, u);
		memcpy(lo + i * 4, l, 4);
		memcpy(hi + i * 4, u, 3);
		hi[i * 4 + 3] = (unsigned char)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
	}

	free(pad);
	return 1;
}
