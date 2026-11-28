/*
 * tests/imgq/imgq_test.c -- host test of scripts/pins/imgq.c (TASK110 slice
 * 1), on frames built here with known values, so every expected number is
 * derived by hand below, not by the code under test. Built by
 * tests/check-imgq.sh as
 *
 *   cc -std=c99 -DIMGQ_NO_MAIN -include scripts/pins/imgq.c tests/imgq/imgq_test.c -lm
 *
 * and run as "imgq_test DIR" (DIR a scratch directory for the file cases).
 * Prints "ok <case>" or "FAIL <case>: <why>" per case and exits 1 when any
 * case fails. The check's mutants each name the case that must refuse them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int failures;

static void check(const char *name, int ok, const char *why)
{
	if (ok) printf("ok %s\n", name);
	else { printf("FAIL %s: %s\n", name, why); failures++; }
}

static int near(double a, double b, double tol)
{
	return fabs(a - b) <= tol;
}

/* a grey frame (R = G = B = v, so the luma is v) of w x h */
static iq_frame_t grey(int w, int h, int v)
{
	iq_frame_t f;
	f.w = w; f.h = h; f.bpp = 3; f.desc = 0;
	f.px = malloc((size_t)w * h * 3);
	memset(f.px, v, (size_t)w * h * 3);
	return f;
}

static void set(iq_frame_t *f, int x, int y, int v)
{
	memset(f->px + ((size_t)y * f->w + x) * f->bpp, v, 3);
}

static int get(const iq_frame_t *f, int x, int y)
{
	return f->px[((size_t)y * f->w + x) * f->bpp];
}

/* a frame with structure, values 20 to 200, so that +10 never clips */
static iq_frame_t textured(int w, int h)
{
	iq_frame_t f = grey(w, h, 0);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) set(&f, x, y, 20 + (x * 37 + y * 53 + x * y * 11) % 181);
	return f;
}

static iq_frame_t offset(const iq_frame_t *a, int d)
{
	iq_frame_t f = grey(a->w, a->h, 0);
	for (int y = 0; y < a->h; y++) for (int x = 0; x < a->w; x++) set(&f, x, y, get(a, x, y) + d);
	return f;
}

/*
 * The hand case. An 11 x 11 frame has exactly one SSIM window, centred on
 * (5, 5). Pixel (i, j) and its mirror (10 - i, 10 - j) have the same weight
 * w(i, j) = g(i) g(j) under the separable Gaussian, so set one of each pair
 * to m + 2 and the other to m - 2, and the centre to m: the weighted mean is
 * exactly m, and the weighted variance is 4 (1 - wc), wc the centre's weight
 * g(5)^2 = 1 / S^2 with S = sum over k = -5..5 of exp(-k^2 / (2 * 1.5^2))
 * = 3.759233 (1 + 2 (0.800737 + 0.411112 + 0.135335 + 0.028566 + 0.003866)),
 * so wc = 0.070762 and the variance 3.716951.
 *
 * Against the inverted frame y = 2m - x: equal means, equal variances and a
 * covariance of minus the variance, so SSIM = (C2 - 2 var) / (C2 + 2 var),
 * C2 = (0.03 * 255)^2 = 58.5225: (58.5225 - 7.433902) / (58.5225 + 7.433902)
 * = 0.774581.
 *
 * Against y = x + 10: the variances and the covariance are equal, so the
 * contrast and structure term is 1 and SSIM = (2 m (m + 10) + C1) /
 * (m^2 + (m + 10)^2 + C1), C1 = (0.01 * 255)^2 = 6.5025: at m = 128,
 * (35328 + 6.5025) / (16384 + 19044 + 6.5025) = 0.997178.
 */
static iq_frame_t pairs(int m)
{
	iq_frame_t f = grey(11, 11, m);
	for (int j = 0; j < 11; j++) for (int i = 0; i < 11; i++) {
		int n = j * 11 + i;
		if (n < 60) { set(&f, i, j, m + 2); set(&f, 10 - i, 10 - j, m - 2); }
	}
	return f;
}

static iq_region_t one(const iq_frame_t *a, const iq_frame_t *b)
{
	iq_region_t r[1];
	if (!iq_measure(a, b, NULL, 0, r)) { printf("FAIL memory: iq_measure ran out\n"); exit(1); }
	return r[0];
}

int main(int argc, char **argv)
{
	char why[256];
	if (argc != 2) { fprintf(stderr, "usage: imgq_test DIR\n"); return 1; }

	/* identical frames: infinite PSNR, SSIM 1, no difference */
	{
		iq_frame_t a = textured(40, 30);
		iq_region_t r = one(&a, &a);
		double p = iq_psnr(&r), s = iq_ssim(&r);
		snprintf(why, sizeof why, "psnr %g ssim %.12f mse %g mad %g windows %zu", p, s, r.sqerr / r.pixels, r.abserr / r.pixels, r.windows);
		check("identical", isinf(p) && p > 0 && near(s, 1, 1e-12) && r.sqerr == 0 && r.abserr == 0 && r.pixels == 1200 && r.windows == 30 * 20, why);
	}

	/* a constant offset of 10: MSE 100, PSNR 10 log10(65025 / 100) = 28.130804 dB */
	{
		iq_frame_t a = textured(40, 30), b = offset(&a, 10);
		iq_region_t r = one(&a, &b);
		double p = iq_psnr(&r);
		snprintf(why, sizeof why, "psnr %.9f mse %g", p, r.sqerr / r.pixels);
		check("offset", near(r.sqerr / r.pixels, 100, 1e-12) && near(p, 28.130803609, 1e-6) && near(p, 10 * log10(65025.0 / 100), 1e-12), why);
		snprintf(why, sizeof why, "mad %g", r.abserr / r.pixels);
		check("mad", near(r.abserr / r.pixels, 10, 1e-12), why);
	}

	/* the hand cases: one window, inverted and offset */
	{
		iq_frame_t a = pairs(128), inv = grey(11, 11, 0), up = offset(&a, 10);
		double s5 = 0, wc, var, c1 = 6.5025, c2 = 58.5225, want_inv, want_up;
		for (int k = -5; k <= 5; k++) s5 += exp(-k * k / 4.5);
		wc = 1 / (s5 * s5); var = 4 * (1 - wc);
		want_inv = (c2 - 2 * var) / (c2 + 2 * var);
		want_up = (2.0 * 128 * 138 + c1) / (128.0 * 128 + 138.0 * 138 + c1);
		for (int j = 0; j < 11; j++) for (int i = 0; i < 11; i++) set(&inv, i, j, 256 - get(&a, i, j));
		iq_region_t r = one(&a, &inv);
		snprintf(why, sizeof why, "ssim %.9f want %.9f (%.6f by hand), windows %zu", iq_ssim(&r), want_inv, 0.774581, r.windows);
		check("ssim-hand", r.windows == 1 && near(iq_ssim(&r), want_inv, 1e-9) && near(want_inv, 0.774581, 1e-6), why);
		r = one(&a, &up);
		snprintf(why, sizeof why, "ssim %.9f want %.9f (%.6f by hand)", iq_ssim(&r), want_up, 0.997178);
		check("ssim-luminance", r.windows == 1 && near(iq_ssim(&r), want_up, 1e-9) && near(want_up, 0.997178, 1e-6), why);
	}

	/* regions: the left half identical, the right half +10 */
	{
		iq_frame_t a = textured(24, 24), b = offset(&a, 0), masks[3];
		iq_region_t r[4];
		for (int y = 0; y < 24; y++) for (int x = 12; x < 24; x++) set(&b, x, y, get(&a, x, y) + 10);
		masks[0] = grey(24, 24, 0); masks[1] = grey(24, 24, 0); masks[2] = grey(24, 24, 0);
		for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) set(&masks[x < 12 ? 0 : 1], x, y, 255);
		/* a mask marks a pixel by any channel: one channel of the left half's first pixel */
		iq_measure(&a, &b, masks, 3, r);
		snprintf(why, sizeof why, "all mse %g windows %zu; left mse %g psnr %g windows %zu ssim %.12f; right mse %g windows %zu; empty pixels %zu",
			r[0].sqerr / r[0].pixels, r[0].windows, r[1].sqerr / r[1].pixels, iq_psnr(&r[1]), r[1].windows, iq_ssim(&r[1]),
			r[2].sqerr / r[2].pixels, r[2].windows, r[3].pixels);
		/* window centres lie in x and y 5 to 18: 14 x 14 = 196, 7 x 14 = 98 left of x 12 */
		check("regions", r[0].pixels == 576 && near(r[0].sqerr / r[0].pixels, 50, 1e-12) && r[0].windows == 196 &&
			r[1].pixels == 288 && isinf(iq_psnr(&r[1])) && r[1].windows == 98 &&
			r[2].pixels == 288 && near(r[2].sqerr / r[2].pixels, 100, 1e-12) && r[2].windows == 98 &&
			r[3].pixels == 0 && isnan(iq_psnr(&r[3])) && r[3].windows == 0 && isnan(iq_ssim(&r[3])), why);
		masks[0].px[0] = 0; masks[0].px[1] = 0; masks[0].px[2] = 1;
		check("mask-channel", iq_marked(&masks[0], 0) && !iq_marked(&masks[2], 0), "a pixel with one channel above 0 is not marked, or an empty one is");
	}

	/* a frame smaller than the window has no SSIM, but a PSNR */
	{
		iq_frame_t a = textured(10, 30), b = offset(&a, 10);
		iq_region_t r = one(&a, &b);
		snprintf(why, sizeof why, "windows %zu ssim %g psnr %g", r.windows, iq_ssim(&r), iq_psnr(&r));
		check("small", r.windows == 0 && isnan(iq_ssim(&r)) && near(iq_psnr(&r), 28.130803609, 1e-6), why);
	}

	/* the luma: TGA's channel order is B, G, R; round to nearest */
	{
		iq_frame_t f = grey(3, 1, 0);
		f.px[2] = 255;          /* red: 76.245 -> 76 */
		f.px[3 + 1] = 255;      /* green: 149.685 -> 150 */
		f.px[6 + 0] = 255;      /* blue: 29.07 -> 29 */
		snprintf(why, sizeof why, "red %d green %d blue %d", iq_luma(&f, 0), iq_luma(&f, 1), iq_luma(&f, 2));
		check("luma", iq_luma(&f, 0) == 76 && iq_luma(&f, 1) == 150 && iq_luma(&f, 2) == 29, why);
	}

	/* the material view: id times 40, 4 levels of tolerance, equal channels */
	{
		iq_frame_t f = grey(6, 1, 0);
		set(&f, 0, 0, 0); set(&f, 1, 0, 43); set(&f, 2, 0, 116); set(&f, 3, 0, 200); set(&f, 4, 0, 46);
		set(&f, 5, 0, 80); f.px[5 * 3 + 1] = 81;
		snprintf(why, sizeof why, "%d %d %d %d %d %d", iq_material(&f, 0), iq_material(&f, 1), iq_material(&f, 2), iq_material(&f, 3), iq_material(&f, 4), iq_material(&f, 5));
		check("material", iq_material(&f, 0) == 0 && iq_material(&f, 1) == 1 && iq_material(&f, 2) == 3 && iq_material(&f, 3) == 5 &&
			iq_material(&f, 4) == -1 && iq_material(&f, 5) == -1, why);
	}

	/* the file modes: --matmask, --edge and --minus on a 6 x 4 material frame */
	{
		char mat[1024], a[1024], b[1024], c[1024], bad[1024];
		iq_frame_t f = grey(6, 4, 40), o;
		/* ids: world (1) on the left three columns, sky (4) on the right three */
		for (int y = 0; y < 4; y++) for (int x = 3; x < 6; x++) set(&f, x, y, 160);
		snprintf(mat, sizeof mat, "%s/mat.tga", argv[1]);
		snprintf(a, sizeof a, "%s/sky.tga", argv[1]);
		snprintf(b, sizeof b, "%s/edge.tga", argv[1]);
		snprintf(c, sizeof c, "%s/minus.tga", argv[1]);
		snprintf(bad, sizeof bad, "%s/bad.tga", argv[1]);
		iq_write_tga(mat, &f);
		{
			char *av[] = { "imgq", "--matmask", mat, a, "4", NULL };
			int rc = iq_matmask_main(5, av, 0), ok = rc == 0 && iq_read_tga(a, &o);
			for (int y = 0; ok && y < 4; y++) for (int x = 0; x < 6; x++) if ((get(&o, x, y) == 255) != (x >= 3)) ok = 0;
			check("matmask", ok, "the sky mask is not the right three columns");
		}
		{
			/* both ids of a list are marked: the 1 columns and the 4 columns, every pixel */
			char *av[] = { "imgq", "--matmask", mat, c, "1,4", NULL };
			int rc = iq_matmask_main(5, av, 0), ok = rc == 0 && iq_read_tga(c, &o);
			for (int y = 0; ok && y < 4; y++) for (int x = 0; x < 6; x++) if (get(&o, x, y) != 255) ok = 0;
			check("matmask-ids", ok, "a list of two ids did not mark every pixel of both");
		}
		{
			char *av[] = { "imgq", "--edge", mat, b, NULL };
			int rc = iq_matmask_main(4, av, 1), ok = rc == 0 && iq_read_tga(b, &o);
			/* within one pixel of the change between columns 2 and 3: columns 2 and 3 */
			for (int y = 0; ok && y < 4; y++) for (int x = 0; x < 6; x++) if ((get(&o, x, y) == 255) != (x == 2 || x == 3)) ok = 0;
			check("edge", ok, "the edge mask is not columns 2 and 3, both sides of the change");
		}
		{
			char *av[] = { "imgq", "--minus", a, b, c, NULL };
			int rc = iq_minus_main(5, av), ok = rc == 0 && iq_read_tga(c, &o);
			for (int y = 0; ok && y < 4; y++) for (int x = 0; x < 6; x++) if ((get(&o, x, y) == 255) != (x >= 4)) ok = 0;
			check("minus", ok, "sky less the edge is not columns 4 and 5");
		}
		{
			char *av[] = { "imgq", "--matmask", mat, bad, "4", NULL };
			set(&f, 0, 0, 46);
			iq_write_tga(mat, &f);
			remove(bad);
			int rc = iq_matmask_main(5, av, 0);
			FILE *fp = fopen(bad, "rb");
			check("matmask-unknown", rc == 2 && !fp, "a frame with a pixel that is no id gave a mask");
			if (fp) fclose(fp);
		}
	}

	printf("%s: %d failed\n", failures ? "FAIL" : "PASS", failures);
	return failures ? 1 : 0;
}
