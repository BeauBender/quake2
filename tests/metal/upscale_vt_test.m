/*
 * Host test of the vt backend of upscale_textures (TASK167, FIX261),
 * src/client/cl_upscale_vt.m, built alone with UPSCALE_VT_TEST by
 * tests/check-upscale-vt.sh, in two builds:
 *
 * - the real one, against VideoToolbox. Reading the model's status can
 *   make macOS fetch the model (FIX261), so by default it makes no
 *   configuration and reads no status: it runs the cases that need
 *   neither and says that scaling was not asked for.
 *   UPSCALE_VT_ASK=1 (the check sets it on real hardware) asks too, and a
 *   session that cannot start stays a skip. UPSCALE_VT_REQUIRE=1 asks: the
 *   scaling cases run, and anything that
 *   keeps them from running is a failure.
 * - the fake one (UPSCALE_VT_FAKE; the check renames VideoToolbox's
 *   classes with -D, so Apple's headers declare the renamed ones and
 *   this file implements them). argv[1] is how the fake scaler behaves;
 *   argv[2] "ask" runs the scaling cases on it without
 *   UPSCALE_VT_REQUIRE=1. It counts the configurations made and the
 *   status reads, so "a run that does not ask makes none" is a result.
 *
 * Asked, three results are kept apart:
 * (a) unsupported here (or no model): said on one line, failing only
 *     under UPSCALE_VT_REQUIRE=1;
 * (b) every session start was refused (startSessionWithConfiguration's
 *     own answer, counted in the backend): the same;
 * (c) anything else that gives wrong pixels or none: a failure, always.
 *
 * The scaling cases: a 24 x 24 and a 72 x 72 tile (16 and 64 plus the
 * four-texel wrap border) at 2x and 4x, the same bytes twice with
 * another size between, alpha 255 everywhere; flat tiles keep their
 * colour; a wrong output size is refused; nothing is scaled after the
 * run. The other cases: nothing is scaled outside a run; with the test
 * switch isSupported reads NO, the menu's check gives the reason and a
 * run does not start.
 */

#import <Foundation/Foundation.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreMedia/CoreMedia.h>
#import <VideoToolbox/VideoToolbox.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/upscale_vt.h"

extern int upscale_vt_test_unsupported;
extern int upscale_vt_test_started, upscale_vt_test_refused;
extern long upscale_vt_test_error;

static int passed, failed;

static void
check(int ok, const char *what)
{
	printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	ok ? passed++ : failed++;
}

static unsigned long long
fnv(const unsigned char *p, size_t n)
{
	unsigned long long h = 1469598103934665603ULL;

	while (n--)
	{
		h = (h ^ *p++) * 1099511628211ULL;
	}

	return h;
}

/* hard-edged blocks, as a palette tile has */
static void
tile(unsigned char *t, int w, int h)
{
	int x, y;

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			unsigned char *p = t + ((size_t)y * w + x) * 4;

			p[0] = (unsigned char)(((x / 4) * 37 + (y / 4) * 11) & 255);
			p[1] = (unsigned char)(((x / 8) * 53) & 255);
			p[2] = (unsigned char)(((y / 3) * 29) & 255);
			p[3] = ((x * 7 + y) % 7) ? 255 : 0;
		}
	}
}

/* one scale of a side by side tile at factor; its hash, 0 on failure */
static unsigned long long
scale(int side, int factor, int *alpha)
{
	const int o = side * factor;
	unsigned char *in = malloc((size_t)side * side * 4);
	unsigned char *out = malloc((size_t)o * o * 4);
	unsigned long long h = 0;
	size_t i;

	*alpha = 1;
	tile(in, side, side);
	memset(out, 7, (size_t)o * o * 4);

	if (CL_UpscaleVTScale(NULL, in, side, side, out, o, o))
	{
		h = fnv(out, (size_t)o * o * 4);

		for (i = 0; i < (size_t)o * o; i++)
		{
			*alpha &= (out[i * 4 + 3] == 255);
		}
	}

	free(in);
	free(out);

	return h;
}

/*
 * A flat 72 x 72 tile of one colour scaled at the run's factor: 1 when
 * the mean of each colour channel out is within 4 levels of the colour
 * in (a scaler that keeps colours keeps a flat tile flat), the means in
 * mean; 0 when the scale fails or a channel moves.
 */
static int
flat(const unsigned char rgb[3], int factor, int mean[3])
{
	const int s = 72, o = s * factor;
	unsigned char *in = malloc((size_t)s * s * 4);
	unsigned char *out = malloc((size_t)o * o * 4);
	long long sum[3] = { 0, 0, 0 };
	size_t i;
	int c, ok;

	for (i = 0; i < (size_t)s * s; i++)
	{
		in[i * 4] = rgb[0];
		in[i * 4 + 1] = rgb[1];
		in[i * 4 + 2] = rgb[2];
		in[i * 4 + 3] = 255;
	}

	ok = CL_UpscaleVTScale(NULL, in, s, s, out, o, o);

	for (i = 0; ok && (i < (size_t)o * o); i++)
	{
		for (c = 0; c < 3; c++)
		{
			sum[c] += out[i * 4 + c];
		}
	}

	for (c = 0; c < 3; c++)
	{
		mean[c] = ok ? (int)(sum[c] / ((long long)o * o)) : -1;
	}

	for (c = 0; c < 3; c++)
	{
		ok = ok && (abs(mean[c] - rgb[c]) <= 4);
	}

	free(in);
	free(out);

	return ok;
}

#ifdef UPSCALE_VT_FAKE
/*
 * The fake scaler. How it behaves (fake_mode):
 *   good         nearest-neighbour pixels
 *   only4        the class lists 4x and not 2x (the M6)
 *   unsupported  isSupported says no
 *   nomodel      the model is not on the machine
 *   refuse       no session starts
 *   partial      the first start works, every later one is refused
 *   noformat     the configuration lists no pixel format: no start is tried
 *   black        a session starts, and every pixel comes back black
 *   drift        a session starts, and the frames differ
 *   none         a session starts, and processing fails
 */
static const char *fake_mode;
static int fake_configs, fake_reads, fake_starts, fake_frames;
static long fake_cw, fake_ch, fake_cf;

static int
mode(const char *name)
{
	return !strcmp(fake_mode, name);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wincomplete-implementation"
#pragma clang diagnostic ignored "-Wobjc-property-implementation"
#pragma clang diagnostic ignored "-Wobjc-designated-initializers"
#pragma clang diagnostic ignored "-Wprotocol"
#pragma clang diagnostic ignored "-Wunguarded-availability-new"

@implementation VTFrameProcessorFrame
{
	CVPixelBufferRef kept;
}

- (instancetype)initWithBuffer:(CVPixelBufferRef)b presentationTimeStamp:(CMTime)t
{
	(void)t;

	if ((self = [super init]))
	{
		kept = CVPixelBufferRetain(b);
	}

	return self;
}

- (CVPixelBufferRef)buffer
{
	return kept;
}

- (void)dealloc
{
	CVPixelBufferRelease(kept);
}
@end

@implementation VTSuperResolutionScalerParameters
{
	VTFrameProcessorFrame *source, *dest;
}

- (instancetype)initWithSourceFrame:(VTFrameProcessorFrame *)s
	previousFrame:(VTFrameProcessorFrame *)p
	previousOutputFrame:(VTFrameProcessorFrame *)o
	opticalFlow:(VTFrameProcessorOpticalFlow *)f
	submissionMode:(VTSuperResolutionScalerParametersSubmissionMode)m
	destinationFrame:(VTFrameProcessorFrame *)d
{
	(void)p;
	(void)o;
	(void)f;
	(void)m;

	if ((self = [super init]))
	{
		source = s;
		dest = d;
	}

	return self;
}

- (VTFrameProcessorFrame *)sourceFrame
{
	return source;
}

- (VTFrameProcessorFrame *)destinationFrame
{
	return dest;
}
@end

@implementation VTSuperResolutionScalerConfiguration
{
	NSInteger cw, ch, cf;
}

+ (BOOL)isSupported
{
	return !mode("unsupported");
}

+ (NSArray<NSNumber *> *)supportedScaleFactors
{
	return mode("only4") ? @[ @4 ] : @[ @2, @4 ];
}

+ (VTSuperResolutionScalerConfigurationRevision)defaultRevision
{
	return VTSuperResolutionScalerConfigurationRevision1;
}

- (instancetype)initWithFrameWidth:(NSInteger)w
	frameHeight:(NSInteger)h scaleFactor:(NSInteger)f
	inputType:(VTSuperResolutionScalerConfigurationInputType)i
	usePrecomputedFlow:(BOOL)u
	qualityPrioritization:(VTSuperResolutionScalerConfigurationQualityPrioritization)q
	revision:(VTSuperResolutionScalerConfigurationRevision)r
{
	(void)i;
	(void)u;
	(void)q;
	(void)r;
	fake_configs++;

	if ((self = [super init]))
	{
		cw = w;
		ch = h;
		cf = f;
	}

	return self;
}

- (NSInteger)frameWidth
{
	return cw;
}

- (NSInteger)frameHeight
{
	return ch;
}

- (NSInteger)scaleFactor
{
	return cf;
}

- (VTSuperResolutionScalerConfigurationModelStatus)configurationModelStatus
{
	fake_reads++;

	return mode("nomodel") ?
		VTSuperResolutionScalerConfigurationModelStatusDownloadRequired :
		VTSuperResolutionScalerConfigurationModelStatusReady;
}

- (NSArray<NSNumber *> *)frameSupportedPixelFormats
{
	return mode("noformat") ? @[] : @[ @(kCVPixelFormatType_64RGBAHalf) ];
}
@end

@implementation VTFrameProcessor
- (BOOL)startSessionWithConfiguration:(id<VTFrameProcessorConfiguration>)c
	error:(NSError **)e
{
	VTSuperResolutionScalerConfiguration *cfg = (VTSuperResolutionScalerConfiguration *)c;

	if (mode("refuse") || (mode("partial") && (fake_starts > 0)))
	{
		if (e)
		{
			*e = [NSError errorWithDomain:@"fake" code:-19730 userInfo:nil];
		}

		return NO;
	}

	/* a session answers for the size it was configured for, and no other */
	fake_cw = (long)cfg.frameWidth;
	fake_ch = (long)cfg.frameHeight;
	fake_cf = (long)cfg.scaleFactor;
	fake_starts++;

	return YES;
}

- (BOOL)processWithParameters:(id<VTFrameProcessorParameters>)params
	error:(NSError **)e
{
	VTSuperResolutionScalerParameters *sp = (VTSuperResolutionScalerParameters *)params;
	CVPixelBufferRef s = sp.sourceFrame.buffer;
	CVPixelBufferRef d = sp.destinationFrame.buffer;
	const size_t w = CVPixelBufferGetWidth(d), h = CVPixelBufferGetHeight(d);
	const size_t n = w / CVPixelBufferGetWidth(s);
	size_t x, y;

	(void)e;
	fake_frames++;

	if (mode("none"))
	{
		return NO;
	}

	if (((long)CVPixelBufferGetWidth(s) != fake_cw) || ((long)CVPixelBufferGetHeight(s) != fake_ch) ||
		((long)w != fake_cw * fake_cf) || ((long)h != fake_ch * fake_cf))
	{
		return NO;
	}

	CVPixelBufferLockBaseAddress(s, kCVPixelBufferLock_ReadOnly);
	CVPixelBufferLockBaseAddress(d, 0);

	for (y = 0; y < h; y++)
	{
		const char *from = (const char *)CVPixelBufferGetBaseAddress(s) +
			(y / n) * CVPixelBufferGetBytesPerRow(s);
		char *to = (char *)CVPixelBufferGetBaseAddress(d) +
			y * CVPixelBufferGetBytesPerRow(d);

		for (x = 0; x < w; x++)
		{
			if (mode("black"))
			{
				memset(to + x * 8, 0, 8);
			}
			else
			{
				memcpy(to + x * 8, from + (x / n) * 8, 8);
			}
		}

		/* one channel of one pixel, another value two frames on */
		if (mode("drift") && (y == 0))
		{
			const unsigned short v = ((fake_frames / 2) & 1) ? 0x3c00 : 0x3800;

			memcpy(to, &v, sizeof(v));
		}
	}

	CVPixelBufferUnlockBaseAddress(d, 0);
	CVPixelBufferUnlockBaseAddress(s, kCVPixelBufferLock_ReadOnly);

	return YES;
}

- (void)endSession
{
}
@end
#pragma clang diagnostic pop
#endif /* UPSCALE_VT_FAKE */

/* the test switch: isSupported reads NO, before a configuration is made */
static void
switched(void)
{
	upscale_vt_facts_t f;
	char reason[160];

	upscale_vt_test_unsupported = 1;
	CL_UpscaleVTFacts(2, &f);
	check(f.built && !f.supported && !f.config,
		"the switch: the facts say isSupported is NO");
	check(!CL_UpscaleVTAvailable(4, reason, sizeof(reason)) && strlen(reason) > 0,
		"the switch: the menu's check gives a reason");
	printf("reason: %s\n", reason);
	check(!CL_UpscaleVTBegin(2, reason, sizeof(reason)),
		"the switch: a run does not start");
	check(!CL_UpscaleVTFetchStart(4, reason, sizeof(reason)) && strlen(reason) > 0,
		"the switch: no download starts");
	upscale_vt_test_unsupported = 0;
}

/*
 * 1 when no session can start here, result (b): a scale of each side at
 * each factor VideoToolbox lists, every one of which ended in a start the
 * framework refused. A scale that failed in another way, or one start
 * that worked, is not (b), and the scaling cases judge it.
 */
static int
no_session(const int *sides)
{
	char reason[160];
	int factor, k, a, tries = 0;

	upscale_vt_test_started = upscale_vt_test_refused = 0;

	for (factor = 2; factor <= 4; factor += 2)
	{
		/* the class's list: 4x may be in it and 2x not (the M6) */
		if (!CL_UpscaleVTAvailable(factor, reason, sizeof(reason)))
		{
			continue;
		}

		CL_UpscaleVTBegin(factor, reason, sizeof(reason));

		for (k = 0; k < 2; k++, tries++)
		{
			scale(sides[k], factor, &a);
		}

		CL_UpscaleVTEnd();
	}

	return (tries > 0) && !upscale_vt_test_started &&
		(upscale_vt_test_refused == tries);
}

/* the cases that read the model's status: run only when asked for */
static void
asked(int require)
{
	static const int sides[] = { 24, 72 };
	static const unsigned char levels[][3] = {
		{ 0, 0, 0 }, { 32, 32, 32 }, { 128, 128, 128 }, { 200, 200, 200 },
		{ 255, 255, 255 }, { 200, 64, 32 }, { 16, 128, 240 }
	};
	upscale_vt_facts_t f;
	unsigned char in[64 * 4], out[16 * 64 * 4];
	char reason[160];
	int factor, k, a1, a2;

	memset(in, 1, sizeof(in));
	CL_UpscaleVTFacts(2, &f);
	printf("facts at 2x: os %d, isSupported %d, factor %d, config %d, model %d\n",
		f.os, f.supported, f.factor, f.config, f.model);
	CL_UpscaleVTFacts(4, &f);
	/* the scaling cases need the model, judged at 4x */
	printf("facts at 4x: os %d, isSupported %d, factor %d, config %d, model %d\n",
		f.os, f.supported, f.factor, f.config, f.model);

	if (!f.supported)
	{
		printf("skipped: unsupported here\n");
		check(!require, "UPSCALE_VT_REQUIRE is not 1 (unsupported here)");
		return;
	}

	if (f.model != UPSCALE_VT_MODEL_READY)
	{
		printf("skipped: the model is not on this machine\n");
		check(!CL_UpscaleVTBegin(4, reason, sizeof(reason)),
			"the model is not ready: a run does not start");
		check(!require, "UPSCALE_VT_REQUIRE is not 1 (no model)");
		return;
	}

	if (no_session(sides))
	{
		printf("skipped: the scaler is supported and no session can start "
			"(%d starts refused, the last with error %ld)\n",
			upscale_vt_test_refused, upscale_vt_test_error);
		check(!require, "UPSCALE_VT_REQUIRE is not 1 (no session can start)");
		return;
	}

	for (factor = 2; factor <= 4; factor += 2)
	{
		/* the M6 has 4x only: a factor VideoToolbox lacks is not run */
		CL_UpscaleVTFacts(factor, &f);

		if (!f.factor)
		{
			printf("skipped: VideoToolbox has no %dx here\n", factor);
			check(!CL_UpscaleVTBegin(factor, reason, sizeof(reason)),
				"a run at a factor it lacks does not start");
			check(!CL_UpscaleVTAvailable(factor, reason, sizeof(reason)) &&
				strstr(reason, "has no"), "the menu greys a factor it lacks");
			continue;
		}

		check(CL_UpscaleVTBegin(factor, reason, sizeof(reason)), "a run starts");

		for (k = 0; k < 2; k++)
		{
			unsigned long long h1 = scale(sides[k], factor, &a1);
			unsigned long long h2;
			char what[96];

			scale(sides[1 - k], factor, &a2);
			h2 = scale(sides[k], factor, &a2);
			snprintf(what, sizeof(what), "%d x %d at %dx: %016llx, the same twice",
				sides[k], sides[k], factor, h1);
			check(h1 && (h1 == h2), what);
			check(a1 && a2, "alpha 255 everywhere");
		}

		/* greys from black to white, and colours: each channel survives */
		for (k = 0; k < (int)(sizeof(levels) / sizeof(levels[0])); k++)
		{
			int m[3];
			char what[128];
			const int ok = flat(levels[k], factor, m);

			snprintf(what, sizeof(what), "a flat (%d, %d, %d) tile at %dx comes "
				"back near itself: (%d, %d, %d)", levels[k][0], levels[k][1],
				levels[k][2], factor, m[0], m[1], m[2]);
			check(ok, what);
		}

		check(!CL_UpscaleVTScale(NULL, in, 8, 8, out, 8 * factor + 1, 8 * factor),
			"a wrong output size is refused");
		CL_UpscaleVTEnd();
		check(!CL_UpscaleVTScale(NULL, in, 8, 8, out, 8 * factor, 8 * factor),
			"nothing is scaled after the run");
	}
}

int
main(int argc, char **argv)
{
	unsigned char in[64 * 4], out[16 * 64 * 4];
	char reason[160];
	int require = getenv("UPSCALE_VT_REQUIRE") && !strcmp(getenv("UPSCALE_VT_REQUIRE"), "1");
	int ask = require || (getenv("UPSCALE_VT_ASK") && !strcmp(getenv("UPSCALE_VT_ASK"), "1"));

#ifdef UPSCALE_VT_FAKE
	fake_mode = (argc > 1) ? argv[1] : "good";
	ask = ask || ((argc > 2) && !strcmp(argv[2], "ask"));

	if (mode("probe"))
	{
		/* the backend is behind @available: before macOS 26 it runs nothing */
		if (@available(macOS 26.0, *))
		{
			return 0;
		}

		return 3;
	}
#else
	(void)argc;
	(void)argv;
#endif

	@autoreleasepool
	{
		memset(in, 1, sizeof(in));
		check(!CL_UpscaleVTScale(NULL, in, 8, 8, out, 16, 16),
			"nothing is scaled outside a run");

		switched();

		if (ask)
		{
			asked(require);
		}
		else if (!CL_UpscaleVTAvailable(4, reason, sizeof(reason)))
		{
			printf("skipped: %s\n", reason);
		}
		else
		{
			printf("skipped: the scaler is supported here and real scaling was not "
				"asked for (UPSCALE_VT_REQUIRE=1 asks, which can make macOS fetch "
				"the model): neither the model nor a session was tried\n");
		}

#ifdef UPSCALE_VT_FAKE
		check(ask || (!fake_configs && !fake_reads),
			"a run that does not ask makes no configuration and reads no status");
#endif

		/*
		 * nothing a run found is remembered: after the runs above (the
		 * M6 refuses 2x), the menu's check at each factor is the class's
		 * list, so a refusal at one factor greys nothing at another
		 */
		{
			int factor;

			for (factor = 2; factor <= 4; factor += 2)
			{
				char what[96];
				int listed = 0;

				/* class properties: no object is made, no status read */
				if (@available(macOS 26.0, *))
				{
					listed = ([VTSuperResolutionScalerConfiguration class] != nil) &&
						VTSuperResolutionScalerConfiguration.isSupported &&
						[VTSuperResolutionScalerConfiguration.supportedScaleFactors
							containsObject:@(factor)];
				}

				snprintf(what, sizeof(what), "after the runs, the menu's check "
					"at %dx is the class's list (%d)", factor, listed);
				check(CL_UpscaleVTAvailable(factor, reason, sizeof(reason)) ==
					listed, what);
			}
		}

		check(!CL_UpscaleVTAvailable(3, reason, 12) && (strlen(reason) == 11),
			"a reason cut to the menu's buffer");
		check((CL_UpscaleVTFetchState(reason, sizeof(reason)) == UPSCALE_VT_FETCH_IDLE) &&
			!reason[0], "nothing was fetched: the test never starts a download");
		check(CL_UpscaleVTFetchPercent() == -1,
			"no download's progress: none was started by this process");
	}

	printf("%d passed, %d failed\n", passed, failed);

	return failed ? 1 : 0;
}
