/*
 * The host test of ref_metal's bloom (TASK425): common/mtl_bloom_math.h,
 * the arithmetic its shaders (rm_fragment_bloom_* in rm_shaders.metal)
 * share. Built and run by tests/check-ref-metal.sh with the system
 * compiler, ASAN and UBSAN where they exist; no Metal, no SDL, no game
 * data.
 *
 * It covers the threshold and its knee, the sizes and the number of the
 * pyramid's pictures at every size a window can have, the weights, the
 * memory, the mix into the frame, which looks run it, and a model of the
 * whole chain in C: a picture with nothing bright comes out byte for byte
 * as it went in (the ticket's limit for it is no difference at all), and
 * one with a bright thing has a halo that fades with the distance.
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

/* the first byte whose linear value passes the knee's foot: every byte below it is ordinary light */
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
test_threshold(void)
{
	const float foot = MTL_BLOOM_THRESHOLD - MTL_BLOOM_KNEE, top = MTL_BLOOM_THRESHOLD + MTL_BLOOM_KNEE;
	float m, last = 0.0f;
	int rising = 1, below = 1, i;

	/* nothing at and under the foot, exactly */
	for (i = 0; i <= 1000; i++)
	{
		below &= (mtl_bloom_keep(foot * i / 1000.0f) == 0.0f);
	}

	CHECK(below);
	CHECK(mtl_bloom_keep(0.0f) == 0.0f);
	CHECK(mtl_bloom_keep(-1.0f) == 0.0f);
	CHECK(mtl_bloom_keep(NAN) == 0.0f);

	/* above the knee what is over the threshold, as a share of the pixel */
	CHECK(fabsf(mtl_bloom_keep(1.0f) - (1.0f - MTL_BLOOM_THRESHOLD)) < 1e-6f);
	CHECK(fabsf(mtl_bloom_keep(4.0f) * 4.0f - (4.0f - MTL_BLOOM_THRESHOLD)) < 1e-5f);
	/* the knee meets it there, and is half of the knee's width at the threshold's quarter */
	CHECK(fabsf(mtl_bloom_keep(top) * top - MTL_BLOOM_KNEE) < 1e-6f);
	CHECK(fabsf(mtl_bloom_keep(MTL_BLOOM_THRESHOLD) * MTL_BLOOM_THRESHOLD - MTL_BLOOM_KNEE / 4.0f) < 1e-6f);

	/* the share never falls as the pixel brightens, and never reaches the whole pixel */
	for (m = foot; m < 20.0f; m += 0.001f)
	{
		const float k = mtl_bloom_keep(m);

		rising &= (k >= last - 1e-6f) && (k < 1.0f);
		last = k;
	}

	CHECK(rising);
	/* past the cap a pixel counts as the cap: no single pixel floods the picture */
	CHECK(mtl_bloom_keep(1e9f) * mtl_bloom_cap(1e9f) <= MTL_BLOOM_CAP);
	CHECK(mtl_bloom_cap(1e9f) == MTL_BLOOM_CAP);
	CHECK(mtl_bloom_cap(INFINITY) == MTL_BLOOM_CAP);
	CHECK(mtl_bloom_cap(NAN) == 0.0f);
	CHECK(mtl_bloom_cap(-3.0f) == 0.0f);
	CHECK(mtl_bloom_cap(0.5f) == 0.5f);

	/* a wall in ordinary light: every byte up to 195 of 255 is under the foot */
	CHECK(first_bright_byte() == 196);
}

static void
test_pyramid(void)
{
	int w, h, ok = 1, l;

	/* the display of the ticket: six pictures from a quarter down */
	CHECK(mtl_bloom_levels(5120, 2880) == 6);
	CHECK((mtl_bloom_side(5120, 0) == 1280) && (mtl_bloom_side(2880, 0) == 720));
	CHECK((mtl_bloom_side(5120, 5) == 40) && (mtl_bloom_side(2880, 5) == 23));
	CHECK(mtl_bloom_levels(1920, 1080) == 6);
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

	/* the memory: 4 bytes a pixel of each picture; 4.9 MB at the ticket's display, under a third of a twelfth of the frame's pixels */
	CHECK(mtl_bloom_bytes(5120, 2880) == 4u * (1280 * 720 + 640 * 360 + 320 * 180 + 160 * 90 + 80 * 45 + 40 * 23));
	CHECK(mtl_bloom_bytes(5120, 2880) < 5u * 1000 * 1000);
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

		/* they add up to the whole: a wide even field of excess light comes back as bright as it was */
		CHECK(fabsf(sum - 1.0f) < 1e-6f);
		CHECK(mtl_bloom_weight(n, n) == 0.0f);
		CHECK(mtl_bloom_weight(-1, n) == 0.0f);
	}

	CHECK(mtl_bloom_weight(0, 0) == 0.0f);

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
 * channel): the first picture from the frame (four taps, each the average
 * of 2 x 2 pixels, the threshold on each), the pictures below it (four
 * taps), back up (four taps, added), and the mix.
 */
#define MW 256
#define MH 128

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

static void
model(const unsigned char *in, unsigned char *out, float strength)
{
	pic_t frame = pic_new(MW, MH), lv[MTL_BLOOM_LEVELS];
	const int n = mtl_bloom_levels(MW, MH);
	int l, x, y, k;

	for (k = 0; k < MW * MH; k++)
	{
		frame.v[k] = in[k] / 255.0f;
	}

	for (l = 0; l < n; l++)
	{
		lv[l] = pic_new(mtl_bloom_side(MW, l), mtl_bloom_side(MH, l));

		for (y = 0; y < lv[l].h; y++)
		{
			for (x = 0; x < lv[l].w; x++)
			{
				float sum = 0.0f;

				for (k = 0; k < 4; k++)
				{
					const float dx = (k & 1) ? 1.0f : -1.0f, dy = (k & 2) ? 1.0f : -1.0f;

					if (l == 0)
					{
						const float e = pic_sample(&frame, (x + 0.5f) * MTL_BLOOM_FIRST + dx, (y + 0.5f) * MTL_BLOOM_FIRST + dy);
						const float m = mtl_bloom_cap(mtl_hdr_linear(e));

						sum += m * mtl_bloom_keep(m);
					}
					else
					{
						sum += pic_sample(&lv[l - 1], (x + 0.5f) * lv[l - 1].w / lv[l].w + dx,
								(y + 0.5f) * lv[l - 1].h / lv[l].h + dy);
					}
				}

				lv[l].v[y * lv[l].w + x] = sum / 4.0f;
			}
		}
	}

	for (l = n - 2; l >= 0; l--)
	{
		for (y = 0; y < lv[l].h; y++)
		{
			for (x = 0; x < lv[l].w; x++)
			{
				float sum = 0.0f;

				for (k = 0; k < 4; k++)
				{
					const float dx = (k & 1) ? 0.5f : -0.5f, dy = (k & 2) ? 0.5f : -0.5f;

					sum += pic_sample(&lv[l + 1], (x + 0.5f) * lv[l + 1].w / lv[l].w + dx,
							(y + 0.5f) * lv[l + 1].h / lv[l].h + dy);
				}

				lv[l].v[y * lv[l].w + x] += sum / 4.0f * mtl_bloom_step(l, n);
			}
		}
	}

	for (y = 0; y < MH; y++)
	{
		for (x = 0; x < MW; x++)
		{
			const float b = n ? pic_sample(&lv[0], (x + 0.5f) / MTL_BLOOM_FIRST, (y + 0.5f) / MTL_BLOOM_FIRST) : 0.0f;
			const float c = mtl_bloom_mix(frame.v[y * MW + x], b * mtl_bloom_weight(0, n) * strength);

			out[y * MW + x] = (unsigned char)mtl_hdr_byte(c);
		}
	}

	for (l = 0; l < n; l++)
	{
		free(lv[l].v);
	}

	free(frame.v);
}

static void
test_model(void)
{
	static unsigned char in[MW * MH], out[MW * MH];
	const int dim = first_bright_byte() - 1;
	int x, y, k, falls = 1;
	unsigned seed = 12345;

	/*
	 * a room with nothing bright, every pixel a byte up to the last ordinary one: no byte differs. The ticket's limit
	 * is no pixel changed by more than 1/255 and the mean not at all; the mean of a picture that only gains light
	 * stays only when no pixel changes, so the limit is held as no change at all.
	 */
	for (k = 0; k < MW * MH; k++)
	{
		seed = seed * 1664525u + 1013904223u;
		in[k] = (unsigned char)((seed >> 16) % (unsigned)(dim + 1));
	}

	in[77] = (unsigned char)dim;
	model(in, out, mtl_bloom_strength(MTL_BLOOM_STRENGTH_MAX));
	CHECK(memcmp(in, out, sizeof(in)) == 0);

	/* a wall of that last ordinary byte everywhere: the same */
	memset(in, dim, sizeof(in));
	model(in, out, mtl_bloom_strength(1.0f));
	CHECK(memcmp(in, out, sizeof(in)) == 0);

	/* a white thing of 16 x 16 pixels on black: a halo beside it that fades, and nothing far from it */
	memset(in, 0, sizeof(in));

	for (y = 56; y < 72; y++)
	{
		for (x = 120; x < 136; x++)
		{
			in[y * MW + x] = 255;
		}
	}

	model(in, out, mtl_bloom_strength(1.0f));
	CHECK(out[64 * MW + 128] == 255);
	CHECK(out[64 * MW + 138] >= 40);     /* 3 pixels off its edge */
	CHECK(out[64 * MW + 150] >= 8);      /* 15 pixels off */
	CHECK(out[64 * MW + 150] < out[64 * MW + 138]);

	for (x = 138; x + 4 < MW; x += 4)
	{
		falls &= (out[64 * MW + x + 4] <= out[64 * MW + x] + 1);
	}

	CHECK(falls);
	CHECK(out[64 * MW + 250] <= 2);
	CHECK(out[2 * MW + 2] <= 2);

	/* off: the picture itself */
	model(in, out, mtl_bloom_strength(0.0f));
	CHECK(memcmp(in, out, sizeof(in)) == 0);
}

int
main(void)
{
	test_threshold();
	test_pyramid();
	test_weights();
	test_mix();
	test_looks();
	test_model();
	printf("rm_bloom_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
