/*
 * The host test of ref_metal's bloom (TASK425): common/mtl_bloom_math.h,
 * the arithmetic its shaders (rm_fragment_bloom_* in rm_shaders.metal)
 * share. Built and run by tests/check-ref-metal.sh with the system
 * compiler, ASAN and UBSAN where they exist; no Metal, no SDL, no game
 * data.
 *
 * It covers which part of a source spreads, the sizes and the number of the
 * pyramid's pictures at every size a window can have, the weights, the
 * memory, the limit of the sum and the mix into the frame, which looks run
 * it, what counts as a source, and a model of the whole chain in C: a view
 * with no source comes out byte for byte as it went in (the ticket's limit
 * for it is no difference at all), and a source has a halo that fades with
 * the distance and stays with it as it moves.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/common/mtl_bloom_math.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* the first byte of a source whose linear value passes the foot */
static int
first_bright_byte(void)
{
	int b;

	for (b = 0; b < 256; b++)
	{
		if (mtl_bloom_keep(mtl_hdr_linear(b / 255.0f)) > 0.0f)
		{
			return b;
		}
	}

	return 256;
}

static void
test_keep(void)
{
	float m, last = 0.0f;
	int rising = 1, below = 1, i;

	/* nothing at and under the foot, exactly */
	for (i = 0; i <= 1000; i++)
	{
		below &= (mtl_bloom_keep(MTL_BLOOM_FOOT * i / 1000.0f) == 0.0f);
	}

	CHECK(below);
	CHECK(mtl_bloom_keep(0.0f) == 0.0f);
	CHECK(mtl_bloom_keep(-1.0f) == 0.0f);
	CHECK(mtl_bloom_keep(NAN) == 0.0f);

	/* all of a bright one, half of one half way */
	CHECK(mtl_bloom_keep(MTL_BLOOM_FULL) == 1.0f);
	CHECK(mtl_bloom_keep(1.0f) == 1.0f);
	CHECK(mtl_bloom_keep(INFINITY) == 1.0f);
	CHECK(fabsf(mtl_bloom_keep((MTL_BLOOM_FOOT + MTL_BLOOM_FULL) / 2) - 0.5f) < 1e-6f);

	/* the share never falls as the pixel brightens, and never passes the whole pixel */
	for (m = 0.0f; m < 2.0f; m += 0.0001f)
	{
		const float k = mtl_bloom_keep(m);

		rising &= (k >= last - 1e-6f) && (k <= 1.0f);
		last = k;
	}

	CHECK(rising);
	/* past the cap a pixel counts as the cap: no single pixel floods the picture */
	CHECK(mtl_bloom_cap(1e9f) == MTL_BLOOM_CAP);
	CHECK(mtl_bloom_cap(INFINITY) == MTL_BLOOM_CAP);
	CHECK(mtl_bloom_cap(NAN) == 0.0f);
	CHECK(mtl_bloom_cap(-3.0f) == 0.0f);
	CHECK(mtl_bloom_cap(0.5f) == 0.5f);

	/* the dark parts of a source: every byte up to 89 of 255 */
	CHECK(first_bright_byte() == 90);

	/* what the shader leaves out without decoding it spreads nothing */
	for (m = 0.0f; m <= MTL_BLOOM_DIM; m += 0.0001f)
	{
		below &= (mtl_bloom_keep(mtl_hdr_linear(m)) == 0.0f);
	}

	CHECK(below);
	CHECK(mtl_bloom_keep(mtl_hdr_linear(MTL_BLOOM_DIM)) == 0.0f);
}

/* a yellow spreads as an orange, and no other colour changes */
static void
test_warm(void)
{
	int i, rising = 1;
	float last = 0.0f;

	CHECK(fabsf(mtl_bloom_warm(1.0f, 1.0f, 0.0f) - MTL_BLOOM_WARM) < 1e-6f);
	CHECK(mtl_bloom_warm(1.0f, 0.5f, 0.0f) < 0.5f);
	CHECK(mtl_bloom_warm(1.0f, 1.0f, 1.0f) == 1.0f);
	CHECK(mtl_bloom_warm(0.5f, 0.5f, 0.5f) == 0.5f);
	CHECK(mtl_bloom_warm(0.0f, 1.0f, 0.0f) == 1.0f);
	CHECK(mtl_bloom_warm(0.5f, 1.0f, 0.0f) == 1.0f);
	CHECK(mtl_bloom_warm(0.0f, 1.0f, 1.0f) == 1.0f);
	CHECK(mtl_bloom_warm(0.2f, 0.4f, 1.0f) == 0.4f);
	CHECK(mtl_bloom_warm(1.0f, 0.0f, 0.0f) == 0.0f);

	/* from yellow to white with no step */
	for (i = 0; i <= 1000; i++)
	{
		const float g = mtl_bloom_warm(1.0f, 1.0f, i / 1000.0f);

		rising &= (g >= last) && ((i == 0) || (g - last < 0.002f));
		last = g;
	}

	CHECK(rising);
}

static void
test_pyramid(void)
{
	int w, h, ok = 1, l;

	/* the display of the ticket: seven pictures from a quarter down */
	CHECK(mtl_bloom_levels(5120, 2880) == 7);
	CHECK((mtl_bloom_side(5120, 0) == 1280) && (mtl_bloom_side(2880, 0) == 720));
	CHECK((mtl_bloom_side(5120, 6) == 20) && (mtl_bloom_side(2880, 6) == 12));
	CHECK(mtl_bloom_levels(1920, 1080) == 6);
	CHECK(mtl_bloom_levels(1280, 720) == 5);
	CHECK(mtl_bloom_levels(640, 480) == 4);
	CHECK(mtl_bloom_levels(320, 240) == 3);
	/* a view too small for one picture has none, and so has an empty one */
	CHECK(mtl_bloom_levels(31, 2000) == 0);
	CHECK(mtl_bloom_levels(2000, 31) == 0);
	CHECK(mtl_bloom_levels(32, 32) == 1);
	CHECK(mtl_bloom_levels(0, 0) == 0);
	CHECK(mtl_bloom_levels(-5, 100) == 0);

	/* every size up to the largest texture: each picture covers the one before, none is empty, none is over a quarter */
	for (w = 1; w <= 16384; w += 37)
	{
		for (h = 1; h <= 16384; h += 1021)
		{
			const int n = mtl_bloom_levels(w, h);

			ok &= (n >= 0) && (n <= MTL_BLOOM_LEVELS);

			for (l = 0; l < n; l++)
			{
				const int lw = mtl_bloom_side(w, l), lh = mtl_bloom_side(h, l);

				ok &= (lw >= 1) && (lh >= 1) && (lw * (MTL_BLOOM_FIRST << l) >= w) && (lh * (MTL_BLOOM_FIRST << l) >= h);
				ok &= ((lw - 1) * (MTL_BLOOM_FIRST << l) < w) && ((lh - 1) * (MTL_BLOOM_FIRST << l) < h);
				ok &= ((lw < lh) ? lw : lh) >= MTL_BLOOM_MIN_SIDE;
			}
		}
	}

	CHECK(ok);
	CHECK(mtl_bloom_side(16384, 0) == 4096);
	CHECK(mtl_bloom_side(1, 3) == 1);
	CHECK(mtl_bloom_side(0, 0) == 0);

	/* the memory: 4 bytes a pixel of each picture, the first one twice; 8.6 MB at the ticket's display */
	CHECK(mtl_bloom_bytes(5120, 2880) == 4u * (2 * 1280 * 720 + 640 * 360 + 320 * 180 + 160 * 90 + 80 * 45 + 40 * 23 + 20 * 12));
	CHECK(mtl_bloom_bytes(5120, 2880) == 8601440u);
	CHECK(mtl_bloom_bytes(32, 32) == 2 * 4u * 8 * 8);
	CHECK(mtl_bloom_bytes(16, 16) == 0);
}

static void
test_weights(void)
{
	int n, l;

	for (n = 1; n <= MTL_BLOOM_LEVELS; n++)
	{
		float sum = 0.0f;

		for (l = 0; l < n; l++)
		{
			CHECK(mtl_bloom_weight(l, n) > 0.0f);
			sum += mtl_bloom_weight(l, n);
		}

		/* they add up to the whole: a wide even field of light comes back as bright as it was */
		CHECK(fabsf(sum - 1.0f) < 1e-6f);
		CHECK(mtl_bloom_weight(n, n) == 0.0f);
		CHECK(mtl_bloom_weight(-1, n) == 0.0f);
	}

	CHECK(mtl_bloom_weight(0, 0) == 0.0f);

	/* one look at every size: the smallest pictures, of the same share of the view's height, weigh the same but for the sum */
	for (n = 4; n < MTL_BLOOM_LEVELS; n++)
	{
		for (l = 1; l < 3; l++)
		{
			CHECK(fabsf(mtl_bloom_weight(n - 1 - l, n) / mtl_bloom_weight(n - 1, n) - mtl_bloom_weight(n - l, n + 1) / mtl_bloom_weight(n, n + 1)) < 1e-5f);
		}
	}

	/* r_bloom: 0 off, 1 the look's strength, larger stronger up to the limit; not a number is off */
	CHECK(mtl_bloom_strength(0.0f) == 0.0f);
	CHECK(mtl_bloom_strength(-1.0f) == 0.0f);
	CHECK(mtl_bloom_strength(NAN) == 0.0f);
	CHECK(mtl_bloom_strength(1.0f) == MTL_BLOOM_STRENGTH);
	CHECK(mtl_bloom_strength(2.0f) == 2.0f * MTL_BLOOM_STRENGTH);
	CHECK(mtl_bloom_strength(1e9f) == MTL_BLOOM_STRENGTH_MAX * MTL_BLOOM_STRENGTH);
}

static void
test_mix(void)
{
	int b, same = 1, near = 1, up = 1;
	float c;

	/* no light to add: the very value, whatever it is */
	for (b = 0; b < 256; b++)
	{
		same &= (mtl_bloom_mix(b / 255.0f, 0.0f) == b / 255.0f);
		/* light too faint for a byte: the same byte */
		near &= ((int)(mtl_hdr_clamp(mtl_bloom_mix(b / 255.0f, 1e-7f)) * 255.0f + 0.5f) == b);
		up &= (mtl_bloom_mix(b / 255.0f, 0.05f) > b / 255.0f);
	}

	CHECK(same);
	CHECK(near);
	CHECK(up);
	CHECK(mtl_bloom_mix(3.5f, 0.0f) == 3.5f);
	CHECK(mtl_bloom_mix(-0.25f, 0.0f) == -0.25f);
	CHECK(mtl_bloom_mix(0.5f, -1.0f) == 0.5f);
	CHECK(mtl_bloom_mix(0.5f, NAN) == 0.5f);

	/*
	 * never darker than it was, however little the light and wherever the value lies between two bytes (the float16
	 * target holds such values, and a decode and encode that came out a hair lower read back as one byte less)
	 */
	{
		int i, lower = 0;

		for (i = 0; i <= 200000; i++)
		{
			const float v = i / 100000.0f;

			lower += (mtl_bloom_mix(v, 1e-9f) < v) || (mtl_bloom_mix(v, 1e-6f) < v) || (mtl_bloom_mix(v, 1e-4f) < v);
		}

		CHECK(lower == 0);
	}

	/* added in linear light: black with 0.5 of light is the encoding of 0.5 */
	CHECK(fabsf(mtl_bloom_mix(0.0f, 0.5f) - mtl_hdr_encode(0.5f)) < 1e-6f);
	c = mtl_bloom_mix(0.5f, 0.25f);
	CHECK(fabsf(mtl_hdr_linear(c) - (mtl_hdr_linear(0.5f) + 0.25f)) < 1e-5f);
	/* above white too, for the float16 target, and never past float16 */
	CHECK(fabsf(mtl_hdr_linear(mtl_bloom_mix(2.0f, 3.0f)) - (mtl_hdr_linear(2.0f) + 3.0f)) < 1e-3f);
	CHECK(isfinite(mtl_bloom_mix(1e30f, 1e30f)));
	CHECK(mtl_bloom_mix(NAN, 0.5f) == mtl_bloom_mix(0.0f, 0.5f));
}

/* the limit of the sum and the room below white */
static void
test_part(void)
{
	float m, last = 0.0f;
	int rising = 1, under = 1, white = 1, b;

	for (m = 0.0f; m < 100.0f; m += 0.01f)
	{
		const float got = mtl_bloom_cap(m) * mtl_bloom_part(m, 0.0f);

		rising &= (got >= last);
		under &= (got < MTL_BLOOM_TOP);
		last = got;
	}

	CHECK(rising);
	CHECK(under);

	/* a faint halo is given whole on black, and by half on a pixel half way to white */
	CHECK(fabsf(mtl_bloom_part(1e-4f, 0.0f) - 1.0f) < 1e-3f);
	CHECK(fabsf(mtl_bloom_part(1e-4f, 0.5f) - 0.5f) < 1e-3f);

	/* white, and what is over it on the float16 target, takes none; no pixel is lifted past white */
	CHECK(mtl_bloom_part(1.0f, 1.0f) == 0.0f);
	CHECK(mtl_bloom_part(1.0f, 7.0f) == 0.0f);

	for (b = 0; b < 256; b++)
	{
		const float l = mtl_hdr_linear(b / 255.0f);

		white &= (l + MTL_BLOOM_CAP * mtl_bloom_part(MTL_BLOOM_CAP, l) <= 1.0f + 1e-5f);
	}

	CHECK(white);
	CHECK(mtl_bloom_part(0.0f, 0.2f) == 0.0f);
	CHECK(mtl_bloom_part(NAN, 0.2f) == 0.0f);
	CHECK(mtl_bloom_part(-1.0f, 0.2f) == 0.0f);
	CHECK(mtl_bloom_part(INFINITY, 0.2f) * MTL_BLOOM_CAP < MTL_BLOOM_TOP);
	CHECK(mtl_bloom_part(1.0f, NAN) == mtl_bloom_part(1.0f, 0.0f));
	CHECK(mtl_bloom_part(1.0f, -1.0f) == mtl_bloom_part(1.0f, 0.0f));
}

/* what gives light: the map's light surfaces and the sky, the effects and the burning shots; nothing that is only lit */
static void
test_sources(void)
{
	int c, all = 1;

	CHECK(mtl_glow_surface(0x1));            /* SURF_LIGHT: a lamp */
	CHECK(mtl_glow_surface(0x1 | 0x8));      /* and SURF_WARP: lava */
	CHECK(mtl_glow_surface(0x4));            /* SURF_SKY */
	CHECK(!mtl_glow_surface(0));             /* a wall */
	CHECK(!mtl_glow_surface(0x8));           /* water */
	CHECK(!mtl_glow_surface(0x1 | 0x10));    /* SURF_TRANS33: glass */
	CHECK(!mtl_glow_surface(0x1 | 0x20));    /* SURF_TRANS66 */

	CHECK(mtl_glow_entity(0x80, 0, NULL));   /* RF_BEAM */
	CHECK(mtl_glow_entity(0x20, 1, "sprites/s_bfg1.sp2"));
	CHECK(mtl_glow_entity(0x8, 0, "models/objects/explode/tris.md2"));   /* RF_FULLBRIGHT */
	CHECK(mtl_glow_entity(0, 0, "models/objects/laser/tris.md2"));
	CHECK(mtl_glow_entity(0, 0, "models/objects/rocket/tris.md2"));
	/* what a blaster's bolt leaves where it hits: the client draws it with no flag (CL_ParseTEnt, TE_BLASTER) */
	CHECK(mtl_glow_entity(0, 0, "models/objects/explode/tris.md2"));
	CHECK(!mtl_glow_entity(0, 0, "models/objects/rocke"));
	CHECK(!mtl_glow_entity(0, 0, "models/objects/grenade/tris.md2"));
	CHECK(!mtl_glow_entity(0, 0, "models/monsters/soldier/tris.md2"));
	CHECK(!mtl_glow_entity(0, 0, ""));
	CHECK(!mtl_glow_entity(0, 0, NULL));
	/* the player's weapon (RF_WEAPONMODEL) and the crosshair (RF_DEPTHHACK) never, fullbright or not */
	CHECK(!mtl_glow_entity(0x4 | 0x8, 0, "models/weapons/v_blast/tris.md2"));
	CHECK(!mtl_glow_entity(0x10 | 0x8, 0, "models/crosshair/tris.md2"));

	/* every colour of the palette but the 16 greys of smoke and dust and the eight reds of blood */
	for (c = 0; c < 256; c++)
	{
		all &= (mtl_glow_particle(c) == ((c > 0x0f) && ((c < 0xe8) || (c > 0xef))));
	}

	CHECK(all);
}

static void
test_looks(void)
{
	int look, traced, noworld, show;

	/* off in Stock and Retro whatever is set; on in Enhanced and Ray traced, and in Stock with a ray-traced layer on (Enhanced as the presets write it) */
	for (look = 0; look < 4; look++)
	{
		for (traced = 0; traced < 2; traced++)
		{
			const int has = mtl_bloom_look(look == 1, look == 3, look == 2, traced);

			CHECK(has == ((look == 1) || (look == 3) || ((look == 0) && traced)));

			for (noworld = 0; noworld < 2; noworld++)
			{
				for (show = 0; show < 2; show++)
				{
					CHECK(mtl_bloom_runs(1.0f, has, noworld, show) == (has && !noworld && !show));
					CHECK(mtl_bloom_runs(0.0f, has, noworld, show) == 0);
					CHECK(mtl_bloom_runs(NAN, has, noworld, show) == 0);
					CHECK(mtl_bloom_runs(-1.0f, has, noworld, show) == 0);
				}
			}
		}
	}
}

/*
 * The chain in C, as the shaders run it, on a picture of bytes (one
 * channel): the first picture from the sources (the share of each pixel,
 * averaged over 4 x 4), smoothed over its neighbours, the pictures below it
 * (four taps), back up (four taps, added), and the mix.
 */
#define MW 640
#define MH 360

typedef struct
{
	int w, h;
	float *v;
} pic_t;

static float
pic_at(const pic_t *p, int x, int y)
{
	x = (x < 0) ? 0 : ((x >= p->w) ? p->w - 1 : x);
	y = (y < 0) ? 0 : ((y >= p->h) ? p->h - 1 : y);
	return p->v[y * p->w + x];
}

/* a bilinear sample at the pixel coordinates x, y (centres at .5), clamped to the edge */
static float
pic_sample(const pic_t *p, float x, float y)
{
	const float fx = floorf(x - 0.5f), fy = floorf(y - 0.5f);
	const float ax = x - 0.5f - fx, ay = y - 0.5f - fy;
	const int ix = (int)fx, iy = (int)fy;

	return (pic_at(p, ix, iy) * (1 - ax) + pic_at(p, ix + 1, iy) * ax) * (1 - ay) +
		(pic_at(p, ix, iy + 1) * (1 - ax) + pic_at(p, ix + 1, iy + 1) * ax) * ay;
}

static pic_t
pic_new(int w, int h)
{
	pic_t p = { w, h, calloc((size_t)(w * h), sizeof(float)) };

	return p;
}

/* four taps of p at the place of the pixel x, y of a picture of w x h, off texels off on each axis, averaged (rm_bloom_taps) */
static float
pic_taps(const pic_t *p, int x, int y, int w, int h, float off)
{
	const float at = (x + 0.5f) * p->w / w, down = (y + 0.5f) * p->h / h;

	return (pic_sample(p, at - off, down - off) + pic_sample(p, at + off, down - off) +
		pic_sample(p, at - off, down + off) + pic_sample(p, at + off, down + off)) / 4.0f;
}

/* the light that the sources in give each pixel, in linear light, at the look's strength 1 */
static void
light(const unsigned char *in, float *halo)
{
	pic_t read = pic_new(mtl_bloom_side(MW, 0), mtl_bloom_side(MH, 0)), lv[MTL_BLOOM_LEVELS];
	const int n = mtl_bloom_levels(MW, MH);
	int l, x, y;

	/* each frame pixel by itself; MW and MH are multiples of 4, so none is past the edge */
	for (y = 0; y < MH; y++)
	{
		for (x = 0; x < MW; x++)
		{
			const float m = mtl_bloom_cap(mtl_hdr_linear(in[y * MW + x] / 255.0f));

			read.v[y / MTL_BLOOM_FIRST * read.w + x / MTL_BLOOM_FIRST] += m * mtl_bloom_keep(m) / (MTL_BLOOM_FIRST * MTL_BLOOM_FIRST);
		}
	}

	for (l = 0; l < n; l++)
	{
		lv[l] = pic_new(mtl_bloom_side(MW, l), mtl_bloom_side(MH, l));

		for (y = 0; y < lv[l].h; y++)
		{
			for (x = 0; x < lv[l].w; x++)
			{
				lv[l].v[y * lv[l].w + x] = l ? pic_taps(&lv[l - 1], x, y, lv[l].w, lv[l].h, 1.0f) :
					pic_taps(&read, x, y, lv[l].w, lv[l].h, 0.5f);
			}
		}
	}

	for (l = n - 2; l >= 0; l--)
	{
		for (y = 0; y < lv[l].h; y++)
		{
			for (x = 0; x < lv[l].w; x++)
			{
				lv[l].v[y * lv[l].w + x] += pic_taps(&lv[l + 1], x, y, lv[l].w, lv[l].h, 0.5f) * mtl_bloom_step(l, n);
			}
		}
	}

	for (y = 0; y < MH; y++)
	{
		for (x = 0; x < MW; x++)
		{
			halo[y * MW + x] = pic_sample(&lv[0], (x + 0.5f) / MTL_BLOOM_FIRST, (y + 0.5f) / MTL_BLOOM_FIRST) * mtl_bloom_weight(0, n);
		}
	}

	for (l = 0; l < n; l++)
	{
		free(lv[l].v);
	}

	free(read.v);
}

/* the picture in with the halo of the sources src */
static void
model(const unsigned char *in, const unsigned char *src, unsigned char *out, float strength)
{
	static float halo[MW * MH];
	int k;

	light(src, halo);

	for (k = 0; k < MW * MH; k++)
	{
		const float h = halo[k] * strength;

		out[k] = (unsigned char)mtl_hdr_byte(mtl_bloom_mix(in[k] / 255.0f, h * mtl_bloom_part(h, mtl_hdr_linear(in[k] / 255.0f))));
	}
}

/* the byte that the light l is on a black pixel at r_bloom 1 */
static int
on_black(float l)
{
	l *= mtl_bloom_strength(1.0f);
	return mtl_hdr_byte(mtl_bloom_mix(0.0f, l * mtl_bloom_part(l, 0.0f)));
}

/*
 * A small white thing of w x h pixels on black that moves one pixel a frame, through the four places it can have in
 * the 4 x 4 pixels of one pixel of the first picture and on to the first of the next, right (dx 1), down (dy 1) or
 * both. Seen from the thing, its halo is to stay: at every place there is one, of the byte least or more; its light as a
 * whole is the same to 3 %, since each pixel of a source counts for one pixel of the first picture and every pass keeps
 * the sum, but where a picture has an odd number of rows (here 23 and 45); and from one frame to the next no pixel of it
 * changes by more than STEP_BYTES at r_bloom 1, nor by more than share of the halo's own brightest pixel in linear
 * light before the limit. The second holds for every r_bloom, because all that follows the share multiplies and adds, and
 * the limit only takes from it. Neither is 0: the first picture is a quarter of the view, so the middle of the narrowest
 * part of a small halo moves by 4 pixels every fourth frame, and that shows where the halo is steepest, beside the
 * thing. (When the threshold was on averages of 2 x 2 pixels, a dot of 2 x 2 had a halo of 39 levels in one frame and
 * none in the next, a line of 2 one of 69 and none, and a line of 1 never had one.)
 */
#define STEP_BYTES 16

static void
moves(int w, int h, int dx, int dy, int least, float share)
{
	static unsigned char in[MW * MH];
	static float halo[5][MW * MH];
	float sum[5], peak[5], step = 0.0f, most = 0.0f;
	int i, x, y, bytes = 0, seen = 1, even = 1;

	for (i = 0; i < 5; i++)
	{
		const int x0 = 300 + i * dx, y0 = 160 + i * dy;

		memset(in, 0, sizeof(in));
		sum[i] = peak[i] = 0.0f;

		for (y = y0; y < y0 + h; y++)
		{
			memset(&in[y * MW + x0], 255, (size_t)w);
		}

		light(in, halo[i]);

		for (y = 0; y < MH; y++)
		{
			for (x = 0; x < MW; x++)
			{
				float *l = &halo[i][y * MW + x];

				sum[i] += *l;

				/* the thing's own pixels are white whatever the halo is */
				if ((x >= x0) && (x < x0 + w) && (y >= y0) && (y < y0 + h))
				{
					*l = 0.0f;
				}

				peak[i] = (*l > peak[i]) ? *l : peak[i];
			}
		}

		seen &= (on_black(peak[i]) >= least);
		even &= (fabsf(sum[i] - sum[0]) <= 0.03f * sum[0]);
		most = (peak[i] > most) ? peak[i] : most;
	}

	for (i = 0; i < 4; i++)
	{
		for (y = 0; y < MH - 4; y++)
		{
			for (x = 0; x < MW - 4; x++)
			{
				const float a = halo[i][(y + i * dy) * MW + x + i * dx], b = halo[i + 1][(y + (i + 1) * dy) * MW + x + (i + 1) * dx];

				step = (fabsf(a - b) > step) ? fabsf(a - b) : step;
				bytes = (abs(on_black(a) - on_black(b)) > bytes) ? abs(on_black(a) - on_black(b)) : bytes;
			}
		}
	}

	CHECK(seen);
	CHECK(even);
	CHECK(bytes <= STEP_BYTES);
	CHECK(step <= share * most);

	if (!seen || !even || (bytes > STEP_BYTES) || !(step <= share * most))
	{
		printf("  a thing of %d x %d moved by %d, %d: its halo's brightest byte %d %d %d %d %d, its light %.3f %.3f %.3f %.3f %.3f, "
				"the largest step %d bytes, %.2f of the brightest\n", w, h, dx, dy, on_black(peak[0]), on_black(peak[1]),
				on_black(peak[2]), on_black(peak[3]), on_black(peak[4]), sum[0], sum[1], sum[2], sum[3], sum[4], bytes, step / most);
	}
}

static void
test_moves(void)
{
	/* dots, lines one and two pixels thick, up to the size of a lamp */
	static const struct
	{
		int w, h, least;
		float share;
	} thing[] = {
		{ 1, 1, 24, 0.42f }, { 2, 2, 48, 0.25f }, { 3, 3, 72, 0.18f }, { 4, 4, 88, 0.14f }, { 8, 8, 128, 0.09f },
		{ 16, 16, 156, 0.06f }, { 1, 40, 98, 0.3f }, { 2, 40, 122, 0.13f }, { 40, 1, 98, 0.3f }, { 40, 2, 122, 0.13f }
	};
	size_t i;

	for (i = 0; i < sizeof(thing) / sizeof(thing[0]); i++)
	{
		moves(thing[i].w, thing[i].h, 1, 0, thing[i].least, thing[i].share);
		moves(thing[i].w, thing[i].h, 0, 1, thing[i].least, thing[i].share);
		moves(thing[i].w, thing[i].h, 1, 1, thing[i].least, thing[i].share);
	}
}

static void
box(unsigned char *p, int x0, int y0, int w, int h, int byte)
{
	int y;

	for (y = y0; y < y0 + h; y++)
	{
		memset(&p[y * MW + x0], byte, (size_t)w);
	}
}

static void
test_model(void)
{
	static unsigned char in[MW * MH], src[MW * MH], out[MW * MH];
	const int mid = MH / 2 * MW;
	int x, k, falls = 1, darker = 0;
	unsigned seed = 12345;

	/*
	 * a room with no source in it, of any bytes up to white: no byte differs, at the largest strength. The ticket's
	 * limit is no pixel changed by more than 1/255 and the mean not at all; the mean of a picture that only gains light
	 * stays only when no pixel changes, so the limit is held as no change at all.
	 */
	for (k = 0; k < MW * MH; k++)
	{
		seed = seed * 1664525u + 1013904223u;
		in[k] = (unsigned char)(seed >> 16);
	}

	memset(src, 0, sizeof(src));
	model(in, src, out, mtl_bloom_strength(MTL_BLOOM_STRENGTH_MAX));
	CHECK(memcmp(in, out, sizeof(in)) == 0);

	/* one with a source that is as dark as the last byte under the foot: the same */
	memset(src, first_bright_byte() - 1, sizeof(src));
	model(in, src, out, mtl_bloom_strength(MTL_BLOOM_STRENGTH_MAX));
	CHECK(memcmp(in, out, sizeof(in)) == 0);

	/* with a bright one: no pixel of it is darker */
	memset(src, 0, sizeof(src));
	box(src, 300, 160, 40, 40, 255);
	model(in, src, out, mtl_bloom_strength(1.0f));

	for (k = 0; k < MW * MH; k++)
	{
		darker += out[k] < in[k];
	}

	CHECK(darker == 0);

	/* a white lamp of 16 x 48 pixels on black: a bright glow beside it, a tenth of the picture's height away still one to see, little far off */
	memset(in, 0, sizeof(in));
	memset(src, 0, sizeof(src));
	box(src, 312, 156, 16, 48, 255);
	memcpy(in, src, sizeof(in));
	model(in, src, out, mtl_bloom_strength(1.0f));
	CHECK(out[mid + 320] == 255);
	CHECK(out[mid + 332] >= 120);              /* 4 pixels off its edge */
	CHECK(out[mid + 328 + MH / 10] >= 40);
	CHECK(out[mid + 328 + MH / 10] < out[mid + 332]);
	CHECK(out[mid + 620] <= 12);
	printf("  a lamp of 16 x 48 in 640 x 360: %d beside it, %d a tenth of the height off, %d at the edge of the picture\n",
			out[mid + 332], out[mid + 328 + MH / 10], out[mid + 620]);

	for (x = 330; x + 4 < MW; x += 4)
	{
		falls &= (out[mid + x + 4] <= out[mid + x] + 1);
	}

	CHECK(falls);

	/* off: the picture itself */
	model(in, src, out, mtl_bloom_strength(0.0f));
	CHECK(memcmp(in, out, sizeof(in)) == 0);
}

/* a cover: what spreads of a white source behind it is about the light that is seen of it, less the more it hides, and nothing behind an opaque one */
static void
test_cover(void)
{
	float last = 1;
	int i, falls = 1, little = 1;

	CHECK(mtl_bloom_cover(0) == 0);
	CHECK((mtl_bloom_cover(1) == 1) && (mtl_bloom_cover(2) == 1));

	for (i = 0; i <= 1000; i++)
	{
		const float a = i / 1000.0f, seen = mtl_hdr_linear(1 - a), left = mtl_hdr_linear(1 - mtl_bloom_cover(a));
		const float spreads = left * mtl_bloom_keep(left);

		falls &= (spreads <= last);
		little &= (spreads <= seen + 0.035f);
		last = spreads;

		if ((i == 330) || (i == 660))
		{
			CHECK((spreads > 0.6f * seen) && (spreads < 1.1f * seen));   /* glass and water */
		}
	}

	CHECK(falls);
	CHECK(little);
	CHECK(last == 0);
}

int
main(void)
{
	test_keep();
	test_warm();
	test_pyramid();
	test_weights();
	test_mix();
	test_part();
	test_sources();
	test_looks();
	test_model();
	test_moves();
	test_cover();
	printf("rm_bloom_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
