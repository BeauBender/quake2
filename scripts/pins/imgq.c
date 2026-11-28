/*
 * scripts/pins/imgq.c -- image-quality metrics per region (TASK110 slice 1),
 * beside framediff.c and on its frame format: uncompressed 24/32-bit TGA
 * (type 2), the format the engine's pin capture writes. A file it cannot read
 * exactly is a format error (exit 3): another type, a colour map, a depth
 * other than 24 or 32, no pixels, fewer bytes than its header promises, or,
 * between two inputs, another row origin. The image file it writes is itself
 * never a symbolic link (a link in a directory above it is followed) and is
 * never anything but a regular file, which it truncates.
 *
 * The metrics are those of section 9 of docs/plans/metal-raytracing-design.md
 * (TASK117), so the two sets of numbers compare: on the luma
 * Y = round(0.299 R + 0.587 G + 0.114 B) of the 8-bit frames, PSNR =
 * 10 log10(255^2 / MSE) over a region's pixels (inf when MSE is 0), and SSIM
 * as Wang et al. (2004) define it: an 11 x 11 Gaussian window, sigma 1.5,
 * K1 0.01, K2 0.03, L 255, no downsampling. The SSIM map is computed where
 * the window lies inside the frame (a 5-pixel border is left out), and a
 * region's SSIM is the mean of the map over the window centres inside the
 * region. mad is the mean absolute luma difference over the region's pixels,
 * the program's still-camera stability when the two frames are consecutive
 * frames of one candidate.
 *
 * A region is a mask frame of the frames' size: a pixel is in it when any of
 * its three channels is above 0 (framediff's --mask rule).
 *
 *   imgq REF.tga CAND.tga [--mask NAME=M.tga]...
 *       one line per region, "all" first (every pixel), then each --mask in
 *       order (NAME: 1 to 31 of a-z, 0-9, _ and -, and not "all", which is
 *       reserved for the first line; at most 16 masks):
 *       "imgq region=NAME pixels=<n> mse=<f> psnr=<dB|inf|none>
 *       ssim=<f|none> windows=<n> mad=<f> w=<n> h=<n>". none: the region
 *       has no pixel (psnr) or no window centre (ssim). Exits 0, 3 on a
 *       format or size mismatch, 1 on a usage error.
 *   imgq --matmask MAT.tga OUT.tga ID[,ID]...
 *       MAT is a capture of r_rt_gbuffer_show 3, the G-buffer's material id
 *       times 40 in each channel (rm_fragment_show_gbuf); OUT marks (255)
 *       the pixels whose id is in the list (0 to 6). Prints "matmask
 *       marked=<n> unknown=<n> w=<n> h=<n>": unknown counts the pixels whose
 *       channels differ or are more than 4 levels from a multiple of 40.
 *       Exits 2 when unknown is not 0: then OUT is not opened, so an OUT that
 *       exists is left as it was, and the caller checks the exit status.
 *       Exits 3 on a format error, 1 on a usage error.
 *   imgq --edge MAT.tga OUT.tga
 *       from the same capture, marks every pixel whose 3 x 3 neighbourhood
 *       (clipped to the frame) holds more than one material id: the
 *       material-id half of the silhouette region. Prints "edge marked=<n>
 *       unknown=<n> w=<n> h=<n>"; exits as --matmask.
 *   imgq --minus A.tga B.tga OUT.tga
 *       marks the pixels A marks and B does not (textured surfaces less the
 *       silhouettes). Prints "minus marked=<n> w=<n> h=<n>". Exits 0, 3 on a
 *       format or size mismatch, 1 on a usage error.
 *
 * Portable C99, no dependencies: cc -O2 -o imgq imgq.c -lm. Built with
 * -DIMGQ_NO_MAIN it has no main, for tests/imgq/imgq_test.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

typedef struct { int w, h, bpp, desc; unsigned char *px; } iq_frame_t;

#define IQ_WIN 11
#define IQ_HALF 5
#define IQ_SIGMA 1.5
#define IQ_K1 0.01
#define IQ_K2 0.03
#define IQ_L 255.0
#define IQ_MAXMASKS 16

static int iq_read_tga(const char *path, iq_frame_t *f)
{
	unsigned char hdr[18];
	FILE *fp = fopen(path, "rb");
	f->px = NULL;
	if (!fp) { fprintf(stderr, "imgq: cannot open %s\n", path); return 0; }
	if (fread(hdr, 1, 18, fp) != 18 || hdr[2] != 2) { fprintf(stderr, "imgq: %s is not an uncompressed truecolor TGA\n", path); fclose(fp); return 0; }
	if (hdr[1] != 0) { fprintf(stderr, "imgq: %s has a colour map\n", path); fclose(fp); return 0; }
	f->w = hdr[12] | (hdr[13] << 8); f->h = hdr[14] | (hdr[15] << 8); f->desc = hdr[17];
	if (f->w < 1 || f->h < 1) { fprintf(stderr, "imgq: %s has no pixels (%dx%d)\n", path, f->w, f->h); fclose(fp); return 0; }
	if (hdr[16] != 24 && hdr[16] != 32) { fprintf(stderr, "imgq: %s: unsupported depth %d\n", path, hdr[16]); fclose(fp); return 0; }
	f->bpp = hdr[16] / 8;
	size_t n = (size_t)f->w * f->h * f->bpp;
	/* a regular file shorter than its header says is refused before the pixels are allocated */
	struct stat st;
	if (fstat(fileno(fp), &st) == 0 && S_ISREG(st.st_mode) && (unsigned long long)st.st_size < 18ull + hdr[0] + n) { fprintf(stderr, "imgq: %s is shorter than its header says\n", path); fclose(fp); return 0; }
	if (hdr[0] && fseek(fp, hdr[0], SEEK_CUR) != 0) { fprintf(stderr, "imgq: %s: short read\n", path); fclose(fp); return 0; }
	f->px = malloc(n);
	if (!f->px || fread(f->px, 1, n, fp) != n) { fprintf(stderr, "imgq: %s: short read\n", path); free(f->px); f->px = NULL; fclose(fp); return 0; }
	fclose(fp);
	return 1;
}

/* an output file: itself never a symbolic link, and nothing but a regular file, truncated */
static FILE *iq_open_out(const char *path)
{
	struct stat st;
	FILE *fp;
	int fd = open(path, O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0666);
	if (fd < 0) { fprintf(stderr, "imgq: cannot open %s for writing (a symbolic link is refused): %s\n", path, strerror(errno)); return NULL; }
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { fprintf(stderr, "imgq: %s is not a regular file\n", path); close(fd); return NULL; }
	if (ftruncate(fd, 0) != 0) { fprintf(stderr, "imgq: cannot truncate %s: %s\n", path, strerror(errno)); close(fd); return NULL; }
	fp = fdopen(fd, "wb");
	if (!fp) close(fd);
	return fp;
}

static int iq_write_tga(const char *path, const iq_frame_t *f)
{
	unsigned char hdr[18] = {0};
	FILE *fp;
	size_t n = (size_t)f->w * f->h * f->bpp;
	int ok;
	if (f->w < 1 || f->h < 1 || f->w > 65535 || f->h > 65535) { fprintf(stderr, "imgq: an image of %dx%d does not fit a TGA\n", f->w, f->h); return 0; }
	hdr[2] = 2; hdr[12] = f->w & 255; hdr[13] = f->w >> 8; hdr[14] = f->h & 255; hdr[15] = f->h >> 8; hdr[16] = f->bpp * 8; hdr[17] = f->desc;
	fp = iq_open_out(path);
	if (!fp) return 0;
	ok = fwrite(hdr, 1, 18, fp) == 18 && fwrite(f->px, 1, n, fp) == n;
	if (fclose(fp) != 0) ok = 0;
	if (!ok) fprintf(stderr, "imgq: short write to %s\n", path);
	return ok;
}

/* the luma of pixel i: TGA stores B, G, R */
static int iq_luma(const iq_frame_t *f, size_t i)
{
	const unsigned char *p = f->px + i * f->bpp;
	return (int)floor(0.299 * p[2] + 0.587 * p[1] + 0.114 * p[0] + 0.5);
}

static int iq_marked(const iq_frame_t *m, size_t i)
{
	const unsigned char *p = m->px + i * m->bpp;
	return (p[0] | p[1] | p[2]) != 0;
}

/* the normalised 1-D Gaussian of the window */
static void iq_gauss(double g[IQ_WIN])
{
	double s = 0;
	for (int k = 0; k < IQ_WIN; k++) {
		double d = k - IQ_HALF;
		g[k] = exp(-d * d / (2 * IQ_SIGMA * IQ_SIGMA));
		s += g[k];
	}
	for (int k = 0; k < IQ_WIN; k++) g[k] /= s;
}

/* the SSIM of one window from its weighted moments */
static double iq_ssim_px(double mx, double my, double xx, double yy, double xy)
{
	const double c1 = (IQ_K1 * IQ_L) * (IQ_K1 * IQ_L), c2 = (IQ_K2 * IQ_L) * (IQ_K2 * IQ_L);
	double vx = xx - mx * mx, vy = yy - my * my, cxy = xy - mx * my;
	return ((2 * mx * my + c1) * (2 * cxy + c2)) / ((mx * mx + my * my + c1) * (vx + vy + c2));
}

typedef struct {
	size_t pixels, windows;
	double sqerr, abserr, ssim;
} iq_region_t;

/*
 * The metrics of b against a for region 0 (every pixel) and for the nm masks
 * (regions 1 to nm). The frames and masks share one size, checked by the
 * caller. Returns 0 when memory runs out.
 */
static int iq_measure(const iq_frame_t *a, const iq_frame_t *b, const iq_frame_t *masks, int nm, iq_region_t *r)
{
	size_t w = (size_t)a->w, h = (size_t)a->h, npx = w * h;
	double g[IQ_WIN];
	unsigned char *ya = malloc(npx), *yb = malloc(npx);
	/* the horizontal pass of the last IQ_WIN rows, five moments each: x, y, xx, yy, xy */
	double *hp = malloc(IQ_WIN * w * 5 * sizeof *hp);
	if (!ya || !yb || !hp) { free(ya); free(yb); free(hp); return 0; }
	memset(r, 0, (size_t)(nm + 1) * sizeof *r);
	for (size_t i = 0; i < npx; i++) {
		ya[i] = (unsigned char)iq_luma(a, i); yb[i] = (unsigned char)iq_luma(b, i);
		int d = (int)ya[i] - (int)yb[i];
		for (int k = 0; k <= nm; k++) {
			if (k && !iq_marked(&masks[k - 1], i)) continue;
			r[k].pixels++; r[k].sqerr += (double)d * d; r[k].abserr += d < 0 ? -d : d;
		}
	}
	iq_gauss(g);
	for (size_t y = 0; w >= IQ_WIN && y < h; y++) {
		double *row = hp + (y % IQ_WIN) * w * 5;
		for (size_t x = IQ_HALF; x + IQ_HALF < w; x++) {
			double m[5] = {0, 0, 0, 0, 0};
			for (int k = 0; k < IQ_WIN; k++) {
				size_t i = y * w + x + k - IQ_HALF;
				double vx = ya[i], vy = yb[i];
				m[0] += g[k] * vx; m[1] += g[k] * vy; m[2] += g[k] * vx * vx; m[3] += g[k] * vy * vy; m[4] += g[k] * vx * vy;
			}
			memcpy(row + x * 5, m, sizeof m);
		}
		if (y + 1 < IQ_WIN) continue;
		/* every row of the window centred on yc has its horizontal pass */
		size_t yc = y - IQ_HALF;
		for (size_t x = IQ_HALF; x + IQ_HALF < w; x++) {
			double m[5] = {0, 0, 0, 0, 0};
			for (int k = 0; k < IQ_WIN; k++) {
				const double *p = hp + ((yc + k - IQ_HALF) % IQ_WIN) * w * 5 + x * 5;
				for (int c = 0; c < 5; c++) m[c] += g[k] * p[c];
			}
			double s = iq_ssim_px(m[0], m[1], m[2], m[3], m[4]);
			size_t ic = yc * w + x;
			for (int k = 0; k <= nm; k++) {
				if (k && !iq_marked(&masks[k - 1], ic)) continue;
				r[k].windows++; r[k].ssim += s;
			}
		}
	}
	free(ya); free(yb); free(hp);
	return 1;
}

/* PSNR in dB of a region, HUGE_VAL when its MSE is 0; NAN with no pixel */
static double iq_psnr(const iq_region_t *r)
{
	if (!r->pixels) return NAN;
	double mse = r->sqerr / r->pixels;
	return mse == 0 ? HUGE_VAL : 10 * log10(IQ_L * IQ_L / mse);
}

static double iq_ssim(const iq_region_t *r)
{
	return r->windows ? r->ssim / r->windows : NAN;
}

static void iq_print(const char *name, const iq_region_t *r, int w, int h)
{
	double p = iq_psnr(r), s = iq_ssim(r);
	printf("imgq region=%s pixels=%zu mse=%.6f psnr=", name, r->pixels, r->pixels ? r->sqerr / r->pixels : 0.0);
	if (isnan(p)) printf("none");
	else if (isinf(p)) printf("inf");
	else printf("%.4f", p);
	printf(" ssim=");
	if (isnan(s)) printf("none");
	else printf("%.9f", s);
	printf(" windows=%zu mad=%.6f w=%d h=%d\n", r->windows, r->pixels ? r->abserr / r->pixels : 0.0, w, h);
}

static int iq_valid_name(const char *s, size_t n)
{
	if (n < 1 || n > 31) return 0;
	for (size_t i = 0; i < n; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-')) return 0;
	return 1;
}

static int iq_same_size(const iq_frame_t *a, const iq_frame_t *b, const char *what)
{
	if (a->w != b->w || a->h != b->h) {
		fprintf(stderr, "imgq: %s size mismatch %dx%d vs %dx%d\n", what, b->w, b->h, a->w, a->h);
		return 0;
	}
	if ((a->desc ^ b->desc) & 0x20) {
		fprintf(stderr, "imgq: %s and the frame differ in row origin\n", what);
		return 0;
	}
	return 1;
}

static int iq_compare_main(int argc, char **argv)
{
	iq_frame_t a, b, masks[IQ_MAXMASKS];
	char names[IQ_MAXMASKS][32];
	const char *paths[IQ_MAXMASKS];
	iq_region_t r[IQ_MAXMASKS + 1];
	int nm = 0;
	for (int i = 3; i < argc; i++) {
		const char *eq;
		if (strcmp(argv[i], "--mask") || i + 1 >= argc) { fprintf(stderr, "imgq: unknown or incomplete option %s\n", argv[i]); return 1; }
		eq = strchr(argv[++i], '=');
		if (!eq || !iq_valid_name(argv[i], (size_t)(eq - argv[i])) || !eq[1]) { fprintf(stderr, "imgq: --mask needs NAME=M.tga (NAME 1 to 31 of a-z, 0-9, _ and -), got %s\n", argv[i]); return 1; }
		if (nm >= IQ_MAXMASKS) { fprintf(stderr, "imgq: at most %d masks\n", IQ_MAXMASKS); return 1; }
		memcpy(names[nm], argv[i], (size_t)(eq - argv[i])); names[nm][eq - argv[i]] = 0;
		if (!strcmp(names[nm], "all")) { fprintf(stderr, "imgq: the region name all is reserved\n"); return 1; }
		for (int k = 0; k < nm; k++) if (!strcmp(names[k], names[nm])) { fprintf(stderr, "imgq: the region %s is named twice\n", names[nm]); return 1; }
		paths[nm++] = eq + 1;
	}
	if (!iq_read_tga(argv[1], &a) || !iq_read_tga(argv[2], &b)) return 3;
	if (!iq_same_size(&a, &b, "frame")) return 3;
	for (int k = 0; k < nm; k++) {
		if (!iq_read_tga(paths[k], &masks[k])) return 3;
		if (!iq_same_size(&a, &masks[k], "mask")) return 3;
	}
	if (!iq_measure(&a, &b, masks, nm, r)) { fprintf(stderr, "imgq: out of memory\n"); return 1; }
	iq_print("all", &r[0], a.w, a.h);
	for (int k = 0; k < nm; k++) iq_print(names[k], &r[k + 1], a.w, a.h);
	return 0;
}

/* the material id of pixel i of an r_rt_gbuffer_show 3 capture, -1 when it is none */
static int iq_material(const iq_frame_t *f, size_t i)
{
	const unsigned char *p = f->px + i * f->bpp;
	int id = (p[0] + 20) / 40, d = p[0] - id * 40;
	if (p[1] != p[0] || p[2] != p[0] || d > 4 || d < -4) return -1;
	return id;
}

static int iq_new_mask(const iq_frame_t *like, iq_frame_t *o)
{
	o->w = like->w; o->h = like->h; o->bpp = 3; o->desc = like->desc;
	o->px = calloc((size_t)o->w * o->h, 3);
	return o->px != NULL;
}

static void iq_mark(iq_frame_t *o, size_t i)
{
	memset(o->px + i * 3, 255, 3);
}

/* the ids of a list "1,2,5" as bits; 0 on a bad list */
static unsigned iq_id_bits(const char *s)
{
	unsigned bits = 0;
	for (;;) {
		if (*s < '0' || *s > '6') return 0;
		bits |= 1u << (*s++ - '0');
		if (!*s) return bits;
		if (*s++ != ',') return 0;
	}
}

static int iq_matmask_main(int argc, char **argv, int edge)
{
	iq_frame_t f, o;
	unsigned bits = 0;
	size_t marked = 0, unknown = 0;
	if (argc != (edge ? 4 : 5)) { fprintf(stderr, "usage: imgq --matmask MAT.tga OUT.tga ID[,ID]... | --edge MAT.tga OUT.tga\n"); return 1; }
	if (!edge && !(bits = iq_id_bits(argv[4]))) { fprintf(stderr, "imgq: --matmask needs ids 0 to 6 separated by commas, got %s\n", argv[4]); return 1; }
	if (!iq_read_tga(argv[2], &f)) return 3;
	if (!iq_new_mask(&f, &o)) { fprintf(stderr, "imgq: out of memory\n"); return 1; }
	size_t w = (size_t)f.w, h = (size_t)f.h;
	for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
		size_t i = y * w + x;
		int id = iq_material(&f, i), on = 0;
		if (id < 0) { unknown++; continue; }
		if (!edge) on = (bits >> id) & 1;
		else for (size_t ny = y ? y - 1 : 0; ny <= y + 1 && ny < h; ny++) for (size_t nx = x ? x - 1 : 0; nx <= x + 1 && nx < w; nx++) {
			int n = iq_material(&f, ny * w + nx);
			if (n >= 0 && n != id) on = 1;
		}
		if (on) { iq_mark(&o, i); marked++; }
	}
	printf("%s marked=%zu unknown=%zu w=%d h=%d\n", edge ? "edge" : "matmask", marked, unknown, f.w, f.h);
	if (unknown) { fprintf(stderr, "imgq: %s: %zu pixels are no material id (not an r_rt_gbuffer_show 3 capture?); no mask written\n", argv[2], unknown); return 2; }
	return iq_write_tga(argv[3], &o) ? 0 : 1;
}

static int iq_minus_main(int argc, char **argv)
{
	iq_frame_t a, b, o;
	size_t marked = 0;
	if (argc != 5) { fprintf(stderr, "usage: imgq --minus A.tga B.tga OUT.tga\n"); return 1; }
	if (!iq_read_tga(argv[2], &a) || !iq_read_tga(argv[3], &b)) return 3;
	if (!iq_same_size(&a, &b, "mask")) return 3;
	if (!iq_new_mask(&a, &o)) { fprintf(stderr, "imgq: out of memory\n"); return 1; }
	for (size_t i = 0; i < (size_t)a.w * a.h; i++)
		if (iq_marked(&a, i) && !iq_marked(&b, i)) { iq_mark(&o, i); marked++; }
	printf("minus marked=%zu w=%d h=%d\n", marked, a.w, a.h);
	return iq_write_tga(argv[4], &o) ? 0 : 1;
}

#ifdef IMGQ_NO_MAIN
/* the test calls the modes directly; this keeps the compare mode referenced */
int (*const iq_compare_entry)(int, char **) = iq_compare_main;
#else
int main(int argc, char **argv)
{
	if (argc >= 2 && !strcmp(argv[1], "--matmask")) return iq_matmask_main(argc, argv, 0);
	if (argc >= 2 && !strcmp(argv[1], "--edge")) return iq_matmask_main(argc, argv, 1);
	if (argc >= 2 && !strcmp(argv[1], "--minus")) return iq_minus_main(argc, argv);
	if (argc < 3 || argv[1][0] == '-' || argv[2][0] == '-') {
		fprintf(stderr, "usage: imgq REF.tga CAND.tga [--mask NAME=M.tga]... | --matmask MAT.tga OUT.tga ID[,ID]... | --edge MAT.tga OUT.tga | --minus A.tga B.tga OUT.tga\n");
		return 1;
	}
	return iq_compare_main(argc, argv);
}
#endif
