/*
 * The host test of ref_metal's Retro texture upload and low-resolution 3D
 * view (TASK185, PM3): common/mtl_retro_tex.h, the pure part. Built and
 * run by tests/check-ref-metal.sh with the system compiler, ASAN and
 * UBSAN where they exist; no Metal, no SDL, no game data.
 *
 * It covers the RGB565 and ARGB4444 values against an independent
 * floating-point reference, the dither pattern, the alpha kept for the
 * 4444 class, the sides and the resampling of id's renderer, the sampler's
 * filter name and the 480-line view's scale, one assertion a case.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/common/mtl_retro_tex.h"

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

/* the quantization written out in floating point: floor(c / 255 * L + (r + 0.5) / 16), widened to the nearest byte */
static unsigned
ref_quant(unsigned c, unsigned bits, unsigned r)
{
	const double l = (double)((1u << bits) - 1u);
	const double k = floor((double)c / 255.0 * l + ((double)r + 0.5) / 16.0);

	return (unsigned)floor(k * 255.0 / l + 0.5);
}

/* every byte at every rank, every width the classes use, against the reference */
static void
test_values(void)
{
	unsigned bits[3] = { 4, 5, 6 }, b, c, r;
	int bad = 0;

	for (b = 0; b < 3; b++)
	{
		for (c = 0; c < 256; c++)
		{
			for (r = 0; r < 16; r++)
			{
				bad += (mtl_retro_quant(c, bits[b], r) != ref_quant(c, bits[b], r));
			}
		}
	}

	CHECK(bad == 0);

	/* 565: black and white stay, byte 128 is 123 or 132 in 5 bits and 125 or 130 in 6 bits */
	{
		unsigned char px[8] = { 0, 0, 0, 255, 255, 255, 255, 255 };

		mtl_retro_tex_quantize(px, 2, 1, 0);
		CHECK((px[0] == 0) && (px[1] == 0) && (px[2] == 0) && (px[3] == 255));
		CHECK((px[4] == 255) && (px[5] == 255) && (px[6] == 255) && (px[7] == 255));
	}

	CHECK(mtl_retro_quant(128, 5, 0) == 123);
	CHECK(mtl_retro_quant(128, 5, 15) == 132);
	CHECK(mtl_retro_quant(128, 6, 0) == 125);
	CHECK(mtl_retro_quant(128, 6, 15) == 130);
}

/* an opaque image: red and blue are one of 32 levels, green one of 64, alpha untouched */
static void
test_565(void)
{
	unsigned char px[256 * 4];
	unsigned lv5[256] = { 0 }, lv6[256] = { 0 }, k;
	int i, bad = 0, badalpha = 0;

	for (k = 0; k < 32; k++)
	{
		lv5[(k * 255 + 15) / 31] = 1;
	}

	for (k = 0; k < 64; k++)
	{
		lv6[(k * 255 + 31) / 63] = 1;
	}

	for (i = 0; i < 256; i++)
	{
		px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = (unsigned char)i;
		px[i * 4 + 3] = 255;
	}

	mtl_retro_tex_quantize(px, 16, 16, 0);

	for (i = 0; i < 256; i++)
	{
		bad += !lv5[px[i * 4]] || !lv6[px[i * 4 + 1]] || !lv5[px[i * 4 + 2]];
		badalpha += (px[i * 4 + 3] != 255);
	}

	CHECK(bad == 0);
	CHECK(badalpha == 0);
}

/* the 4444 class: every channel, alpha too, one of 16 levels (a multiple of 17); alpha 0 and 255 kept */
static void
test_4444(void)
{
	unsigned char px[256 * 4];
	int i, bad = 0, badends = 0;

	for (i = 0; i < 256; i++)
	{
		px[i * 4] = (unsigned char)i;
		px[i * 4 + 1] = (unsigned char)(255 - i);
		px[i * 4 + 2] = (unsigned char)((i * 7) & 255);
		px[i * 4 + 3] = (unsigned char)((i & 1) ? 255 : 0);
	}

	mtl_retro_tex_quantize(px, 16, 16, 1);

	for (i = 0; i < 256; i++)
	{
		bad += (px[i * 4] % 17) || (px[i * 4 + 1] % 17) || (px[i * 4 + 2] % 17) || (px[i * 4 + 3] % 17);
		badends += (px[i * 4 + 3] != ((i & 1) ? 255 : 0));
	}

	CHECK(bad == 0);
	CHECK(badends == 0);

	/* a middle alpha becomes one of its two neighbouring levels, both showing over the 16 ranks */
	{
		unsigned char m[16 * 4];
		int lo = 0, hi = 0;

		for (i = 0; i < 16; i++)
		{
			m[i * 4] = m[i * 4 + 1] = m[i * 4 + 2] = 255;
			m[i * 4 + 3] = 128;
		}

		mtl_retro_tex_quantize(m, 4, 4, 1);

		for (i = 0; i < 16; i++)
		{
			lo += (m[i * 4 + 3] == 119);
			hi += (m[i * 4 + 3] == 136);
		}

		CHECK(lo + hi == 16);
		CHECK((lo > 0) && (hi > 0));
	}
}

/* the dither: a flat image becomes the Bayer pattern, 4 texels in a period, the 16 averaging to the byte */
static void
test_dither(void)
{
	unsigned char px[8 * 8 * 4];
	int x, y, per = 1, differs = 0, sum = 0;

	for (x = 0; x < 64; x++)
	{
		px[x * 4] = px[x * 4 + 1] = px[x * 4 + 2] = 128;
		px[x * 4 + 3] = 255;
	}

	mtl_retro_tex_quantize(px, 8, 8, 0);

	for (y = 0; y < 8; y++)
	{
		for (x = 0; x < 8; x++)
		{
			const unsigned char *p = px + (y * 8 + x) * 4;
			const unsigned char *q = px + ((y & 3) * 8 + (x & 3)) * 4;

			per &= (p[0] == q[0]) && (p[1] == q[1]) && (p[2] == q[2]);
			/* the texel's own rank decides it */
			CHECK(p[0] == mtl_retro_quant(128, 5, mtl_retro_bayer((unsigned)x, (unsigned)y)));
			CHECK(p[1] == mtl_retro_quant(128, 6, mtl_retro_bayer((unsigned)x, (unsigned)y)));
		}
	}

	CHECK(per);

	for (y = 0; y < 4; y++)
	{
		for (x = 0; x < 4; x++)
		{
			differs += (px[(y * 8 + x) * 4] != px[0]);
			sum += px[(y * 8 + x) * 4];
		}
	}

	CHECK(differs > 0);
	/* the 16 ranks average to the byte within 1 */
	CHECK(abs(sum / 16 - 128) <= 1);
}

/* a side as id's loop has it, with its gl_round_down 1 for an image with mip levels (GL_Upload32, gl_image.c) */
static int
ref_side(int n, int mipmap)
{
	int s;

	for (s = 1; s < n; s <<= 1)
	{
	}

	if ((s > n) && mipmap)
	{
		s >>= 1;
	}

	return (s > 256) ? 256 : (s < 1) ? 1 : s;
}

/* the sides: every one up to 4096, and the ones the game has: the banner's 260 x 195, a wall's 176, a skin's 308 */
static void
test_sides(void)
{
	int n, bad = 0;

	for (n = 1; n <= 4096; n++)
	{
		bad += (mtl_retro_side(n, 0) != ref_side(n, 0)) || (mtl_retro_side(n, 1) != ref_side(n, 1));
	}

	CHECK(bad == 0);
	CHECK((mtl_retro_side(260, 1) == 256) && (mtl_retro_side(195, 1) == 128));
	CHECK((mtl_retro_side(176, 1) == 128) && (mtl_retro_side(176, 0) == 256));
	CHECK((mtl_retro_side(255, 1) == 128) && (mtl_retro_side(256, 1) == 256) && (mtl_retro_side(257, 1) == 256));
	CHECK((mtl_retro_side(308, 1) == 256) && (mtl_retro_side(1, 1) == 1) && (mtl_retro_side(3, 1) == 2));
	CHECK(mtl_retro_side(0x7fffffff, 0) == 256);
}

/*
 * The resampling against the four texels id's GL_ResampleTexture reads,
 * written out: a quarter and three quarters of the output texel's width in
 * 16.16 steps, the same of its height, the average rounded down. Smaller,
 * larger, odd and one-texel sizes; each buffer is of exactly its size, so
 * a read or a write past it is a sanitizer error.
 */
static void
test_resample(void)
{
	static const int sizes[][2] = {
		{ 260, 195 }, { 176, 64 }, { 308, 196 }, { 1, 1000 }, { 1000, 1 }, { 3, 3 },
		{ 257, 257 }, { 1025, 513 }, { 4096, 4096 }, { 16384, 2 }
	};
	size_t i;
	int mip;

	for (i = 0; i < 2 * sizeof(sizes) / sizeof(sizes[0]); i++)
	{
		const int w = sizes[i / 2][0], h = sizes[i / 2][1];
		const size_t len = (size_t)w * (size_t)h * 4;
		unsigned char *in = malloc(len), *out;
		int ow, oh, x, y, c, bad = 0;
		size_t k;

		mip = (int)(i & 1);
		ow = mtl_retro_side(w, mip);
		oh = mtl_retro_side(h, mip);
		out = malloc((size_t)ow * (size_t)oh * 4);
		CHECK(in && out);

		if (!in || !out)
		{
			free(in);
			free(out);
			return;
		}

		for (k = 0; k < len; k++)
		{
			in[k] = (unsigned char)((k * 7) ^ (k >> 5) ^ (k >> 11));
		}

		mtl_retro_resample(in, w, h, out, ow, oh);

		for (y = 0; y < oh; y++)
		{
			const int y1 = (int)((y + 0.25) * h / oh), y2 = (int)((y + 0.75) * h / oh);

			for (x = 0; x < ow; x++)
			{
				const unsigned step = (unsigned)w * 0x10000u / (unsigned)ow;
				const unsigned x1 = ((step >> 2) + (unsigned)x * step) >> 16;
				const unsigned x2 = (3 * (step >> 2) + (unsigned)x * step) >> 16;

				for (c = 0; c < 4; c++)
				{
					const unsigned s = (unsigned)in[((size_t)y1 * w + x1) * 4 + c] + in[((size_t)y1 * w + x2) * 4 + c]
						+ in[((size_t)y2 * w + x1) * 4 + c] + in[((size_t)y2 * w + x2) * 4 + c];

					bad += out[((size_t)y * ow + x) * 4 + c] != (s >> 2);
				}
			}
		}

		CHECK(bad == 0);
		free(in);
		free(out);
	}

	/* half the size is the plain average of each 2 x 2, rounded down */
	{
		const unsigned char in[16] = { 0, 10, 20, 255, 1, 10, 21, 255, 1, 11, 20, 255, 1, 12, 20, 0 };
		unsigned char out[4];

		mtl_retro_resample(in, 2, 2, out, 1, 1);
		CHECK((out[0] == 0) && (out[1] == 10) && (out[2] == 20) && (out[3] == 191));
	}
}

/* the sampler's filter and the 480-line view */
static void
test_view(void)
{
	CHECK(strcmp(MTL_RETRO_TEXMODE, "GL_LINEAR_MIPMAP_NEAREST") == 0);
	CHECK(MTL_RETRO_LINES == 480);
	CHECK(MTL_RETRO_TEX_CAP == 256);
	CHECK(mtl_retro_view_scale(480) == 1.0f);
	CHECK(mtl_retro_view_scale(300) == 1.0f);
	CHECK(fabsf(mtl_retro_view_scale(960) - 0.5f) < 1e-6f);
	CHECK(fabsf(mtl_retro_view_scale(2880) - 480.0f / 2880.0f) < 1e-6f);
	/* the lines it gives, rounded, are 480 at every height above */
	CHECK((int)floor(1080 * mtl_retro_view_scale(1080) + 0.5) == 480);
	CHECK((int)floor(2880 * mtl_retro_view_scale(2880) + 0.5) == 480);
	CHECK((int)floor(481 * mtl_retro_view_scale(481) + 0.5) == 480);
}

int
main(void)
{
	test_values();
	test_565();
	test_4444();
	test_dither();
	test_sides();
	test_resample();
	test_view();
	printf("rm_retro_tex_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
