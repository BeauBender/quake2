/*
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * TASK416, frame generation: the fit of a view's depth and motion to the
 * interpolated picture, on the GPU with no window, and the known answer
 * the rule of header/rm_fgfit.h rests on.
 *
 *   1. rm_fragment_fg_fit of the built library against rm_fgfit.h's block
 *      in C: for source sizes 2, 1.5 and just under 2 times the target's,
 *      each target pixel holds the depth of the nearest source pixel of
 *      its block and that same pixel's motion in pixels of the target.
 *   2. MTLFXFrameInterpolator with a known answer: a pattern moves PAN
 *      pixels a frame over a picture of 1280x720, depth and motion are
 *      2560x1440, the true picture half way is known. With depth and
 *      motion fitted to the picture first the output is that picture
 *      (asserted, FIT_DB at least). With them as they are it is not; that
 *      line is printed and not asserted, it is Apple's to change.
 *
 * Usage: rmb_fgfit_probe <directory of ref_metal.metallib>. Run by
 * tests/check-ref-metal.sh. It skips, saying so, without a Metal device;
 * part 2 alone where there is no frame interpolator.
 *
 * =======================================================================
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_fgfit.h"

#define PAN 40
#define RM_TOL 0.07f   /* a half float near 64 holds steps of 1/32 */
#define FIT_DB 45.0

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

static id<MTLDevice> dev;
static id<MTLCommandQueue> queue;
static id<MTLRenderPipelineState> fit_pipe;
static id<MTLDepthStencilState> fit_ds;

static id<MTLTexture>
tex(MTLPixelFormat f, int w, int h, MTLTextureUsage usage, const void *bytes)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];
	id<MTLTexture> t;

	d.storageMode = MTLStorageModePrivate;
	d.usage = usage | MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
	t = [dev newTextureWithDescriptor:d];

	if (t && bytes)
	{
		const NSUInteger row = (NSUInteger)w * 4, n = row * (NSUInteger)h;
		id<MTLBuffer> b = [dev newBufferWithBytes:bytes length:n options:MTLResourceStorageModeShared];
		id<MTLCommandBuffer> c = [queue commandBuffer];
		id<MTLBlitCommandEncoder> e = [c blitCommandEncoder];

		[e copyFromBuffer:b sourceOffset:0 sourceBytesPerRow:row sourceBytesPerImage:n sourceSize:MTLSizeMake((NSUInteger)w, (NSUInteger)h, 1)
				toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
		[e endEncoding];
		[c commit];
		[c waitUntilCompleted];
	}

	return t;
}

/* 4 bytes a pixel of every format here (BGRA8, RG16Float, Depth32Float) */
static NSData *
readback(id<MTLTexture> t)
{
	const NSUInteger row = t.width * 4, n = row * t.height;
	id<MTLBuffer> b = [dev newBufferWithLength:n options:MTLResourceStorageModeShared];
	id<MTLCommandBuffer> c = [queue commandBuffer];
	id<MTLBlitCommandEncoder> e = [c blitCommandEncoder];

	[e copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(t.width, t.height, 1)
			toBuffer:b destinationOffset:0 destinationBytesPerRow:row destinationBytesPerImage:n];
	[e endEncoding];
	[c commit];
	[c waitUntilCompleted];
	return [NSData dataWithBytes:b.contents length:n];
}

static uint16_t
half_of(float f)
{
	__fp16 h = (__fp16)f;
	uint16_t u;

	memcpy(&u, &h, 2);
	return u;
}

static float
float_of(uint16_t u)
{
	__fp16 h;

	memcpy(&h, &u, 2);
	return (float)h;
}

/* the back end's fit pass (rmb_framegen.m's rmb_fg_view), into depth and motion of pw x ph */
static void
fit(id<MTLTexture> depth, id<MTLTexture> motion, id<MTLTexture> out_depth, id<MTLTexture> out_motion)
{
	MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
	id<MTLCommandBuffer> c = [queue commandBuffer];
	id<MTLRenderCommandEncoder> e;
	rm_fg_fit_t u;

	rm_fg_fit((int)motion.width, (int)motion.height, (int)out_motion.width, (int)out_motion.height, &u);
	rp.colorAttachments[0].texture = out_motion;
	rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	rp.colorAttachments[0].storeAction = MTLStoreActionStore;
	rp.depthAttachment.texture = out_depth;
	rp.depthAttachment.loadAction = MTLLoadActionDontCare;
	rp.depthAttachment.storeAction = MTLStoreActionStore;
	e = [c renderCommandEncoderWithDescriptor:rp];
	[e setRenderPipelineState:fit_pipe];
	[e setDepthStencilState:fit_ds];
	[e setFragmentTexture:depth atIndex:0];
	[e setFragmentTexture:motion atIndex:1];
	[e setFragmentBytes:&u length:sizeof(u) atIndex:0];
	[e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[e endEncoding];
	[c commit];
	[c waitUntilCompleted];
}

/* part 1: the shader against the block in C */
static void
fit_case(int iw, int ih, int pw, int ph)
{
	float *dp = malloc(sizeof(float) * (size_t)iw * (size_t)ih);
	uint16_t *mv = malloc(sizeof(uint16_t) * 2 * (size_t)iw * (size_t)ih);
	id<MTLTexture> depth, motion, od, om;
	NSData *rd, *rm;
	const float *gd;
	const uint16_t *gm;
	rm_fg_fit_t u;
	uint32_t r = 4242u + (uint32_t)iw;
	int i, x, y, bad_depth = 0, bad_motion = 0;

	/* depths that are all different, so one pixel of a block is the nearest; motions that a half float holds */
	for (i = 0; i < iw * ih; i++)
	{
		r ^= r << 13; r ^= r >> 17; r ^= r << 5;
		dp[i] = 0.05f + 0.9f * (float)(r & 0xfffff) / (float)0xfffff;
		mv[i * 2] = half_of((float)((int)((r >> 8) & 511) - 256) * 0.25f);
		mv[i * 2 + 1] = half_of((float)((int)((r >> 17) & 511) - 256) * 0.25f);
	}

	depth = tex(MTLPixelFormatDepth32Float, iw, ih, 0, dp);
	motion = tex(MTLPixelFormatRG16Float, iw, ih, 0, mv);
	od = tex(MTLPixelFormatDepth32Float, pw, ph, 0, NULL);
	om = tex(MTLPixelFormatRG16Float, pw, ph, 0, NULL);
	fit(depth, motion, od, om);
	rd = readback(od);
	rm = readback(om);
	gd = rd.bytes;
	gm = rm.bytes;
	rm_fg_fit(iw, ih, pw, ph, &u);

	for (y = 0; y < ph; y++)
	{
		for (x = 0; x < pw; x++)
		{
			int ax, bx, ay, by, sx, sy, best;

			rm_fg_fit_block(x, u.ratio[0], u.last[0], u.span[0], &ax, &bx);
			rm_fg_fit_block(y, u.ratio[1], u.last[1], u.span[1], &ay, &by);
			best = ay * iw + ax;

			for (sy = ay; sy <= by; sy++)
			{
				for (sx = ax; sx <= bx; sx++)
				{
					if (dp[sy * iw + sx] < dp[best])
					{
						best = sy * iw + sx;
					}
				}
			}

			bad_depth += (gd[y * pw + x] != dp[best]);
			bad_motion += (fabsf(float_of(gm[(y * pw + x) * 2]) - float_of(mv[best * 2]) * u.scale[0]) > RM_TOL) ||
				(fabsf(float_of(gm[(y * pw + x) * 2 + 1]) - float_of(mv[best * 2 + 1]) * u.scale[1]) > RM_TOL);
		}
	}

	printf("rmb_fgfit_probe: fit %dx%d to %dx%d: %d of %d depths and %d motions are not the nearest pixel's\n", iw, ih, pw, ph,
			bad_depth, pw * ph, bad_motion);
	CHECK(bad_depth == 0);
	CHECK(bad_motion == 0);
	free(dp);
	free(mv);
}

static double
psnr(const uint8_t *a, const uint8_t *b, int w, int h, int border)
{
	double s = 0, n = 0;
	int x, y;

	for (y = 16; y < h - 16; y++)
	{
		for (x = border; x < w - border; x++)
		{
			const double d = (double)a[(y * w + x) * 4 + 1] - (double)b[(y * w + x) * 4 + 1];

			s += d * d;
			n++;
		}
	}

	return (s > 0) ? 10 * log10(255.0 * 255.0 * n / s) : 99;
}

/* part 2: the picture half way of a pattern that moves PAN pixels a frame; fitted: depth and motion go through the fit first */
static double
pan(int fitted, int *made)
{
	enum { W = 1280, H = 720, IW = 2560, IH = 1440, N = 5, BW = W + N * PAN };
	MTLFXFrameInterpolatorDescriptor *g = [MTLFXFrameInterpolatorDescriptor new];
	id<MTLFXFrameInterpolator> n;
	id<MTLTexture> col[2] = { nil, nil }, out, depth, motion;
	float *big = calloc((size_t)BW * H, sizeof(float)), *dp = malloc(sizeof(float) * IW * IH);
	uint32_t *px = malloc(sizeof(uint32_t) * W * H), *mid = malloc(sizeof(uint32_t) * W * H);
	uint16_t *mv = malloc(sizeof(uint16_t) * 2 * IW * IH);
	NSData *res = nil;
	double db;
	int o, i, x, y, gw, gh;

	/* five octaves of smooth noise */
	for (o = 0; o < 5; o++)
	{
		const int cell = 4 << o, cw = BW / cell + 2, ch = H / cell + 2;
		float *grid = malloc(sizeof(float) * (size_t)cw * (size_t)ch);
		uint32_t r = 99u + (uint32_t)o * 7919u;

		for (i = 0; i < cw * ch; i++)
		{
			r ^= r << 13; r ^= r >> 17; r ^= r << 5;
			grid[i] = (float)(r & 1023) / 1023;
		}

		for (y = 0; y < H; y++)
		{
			for (x = 0; x < BW; x++)
			{
				const int cx = x / cell, cy = y / cell;
				const float fx = (float)(x % cell) / (float)cell, fy = (float)(y % cell) / (float)cell;
				const float a = grid[cy * cw + cx] * (1 - fx) + grid[cy * cw + cx + 1] * fx;
				const float b = grid[(cy + 1) * cw + cx] * (1 - fx) + grid[(cy + 1) * cw + cx + 1] * fx;

				big[(size_t)y * BW + x] += (a * (1 - fy) + b * fy) / 5;
			}
		}

		free(grid);
	}

	/* previous minus current, in pixels of the depth and motion's own size, as the game's */
	for (i = 0; i < IW * IH; i++)
	{
		dp[i] = 0.9f;
		mv[i * 2] = half_of((float)(-PAN * (IW / W)));
		mv[i * 2 + 1] = half_of(0.0f);
	}

	rm_fg_input(IW, IH, W, H, &gw, &gh);
	g.colorTextureFormat = g.outputTextureFormat = MTLPixelFormatBGRA8Unorm;
	g.depthTextureFormat = MTLPixelFormatDepth32Float;
	g.motionTextureFormat = MTLPixelFormatRG16Float;
	g.inputWidth = (NSUInteger)(fitted ? gw : IW);
	g.inputHeight = (NSUInteger)(fitted ? gh : IH);
	g.outputWidth = W;
	g.outputHeight = H;
	n = [g newFrameInterpolatorWithDevice:dev];
	*made = (n != nil);

	if (!n)
	{
		return 0;
	}

	out = tex(MTLPixelFormatBGRA8Unorm, W, H, n.outputTextureUsage, NULL);
	depth = tex(MTLPixelFormatDepth32Float, IW, IH, n.depthTextureUsage, dp);
	motion = tex(MTLPixelFormatRG16Float, IW, IH, n.motionTextureUsage, mv);

	if (fitted)
	{
		id<MTLTexture> fd = tex(MTLPixelFormatDepth32Float, gw, gh, n.depthTextureUsage, NULL);
		id<MTLTexture> fm = tex(MTLPixelFormatRG16Float, gw, gh, n.motionTextureUsage, NULL);

		fit(depth, motion, fd, fm);
		depth = fd;
		motion = fm;
	}

	for (i = 0; i < N; i++)
	{
		/* the content moves to the right: pixel x shows big[x + off]; half way to the frame before it is PAN / 2 further */
		const int off = (N - 1 - i) * PAN;
		id<MTLCommandBuffer> c;

		for (y = 0; y < H; y++)
		{
			for (x = 0; x < W; x++)
			{
				const uint32_t v = (uint32_t)(big[(size_t)y * BW + x + off] * 255), m = (uint32_t)(big[(size_t)y * BW + x + off + PAN / 2] * 255);

				px[y * W + x] = 0xff000000u | (v << 16) | (v << 8) | v;
				mid[y * W + x] = 0xff000000u | (m << 16) | (m << 8) | m;
			}
		}

		col[i & 1] = tex(MTLPixelFormatBGRA8Unorm, W, H, n.colorTextureUsage, px);
		n.colorTexture = col[i & 1];
		n.prevColorTexture = col[!(i & 1)] ? col[!(i & 1)] : col[i & 1];
		n.depthTexture = depth;
		n.motionTexture = motion;
		n.outputTexture = out;
		n.motionVectorScaleX = 1.0f;
		n.motionVectorScaleY = 1.0f;
		n.depthReversed = NO;
		n.deltaTime = 1.0f / 30;
		n.nearPlane = 4;
		n.farPlane = 4096;
		n.fieldOfView = 73.74f;
		n.aspectRatio = (float)W / H;
		n.shouldResetHistory = !i;
		c = [queue commandBuffer];
		[n encodeToCommandBuffer:c];
		[c commit];
		[c waitUntilCompleted];
	}

	res = readback(out);
	db = psnr(res.bytes, (const uint8_t *)mid, W, H, PAN + 32);
	free(big);
	free(dp);
	free(px);
	free(mid);
	free(mv);
	return db;
}

int
main(int argc, char **argv)
{
	@autoreleasepool
	{
		NSError *e = nil;
		id<MTLLibrary> lib;
		MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
		MTLDepthStencilDescriptor *z = [MTLDepthStencilDescriptor new];

		if (argc != 2)
		{
			fprintf(stderr, "usage: rmb_fgfit_probe <directory of ref_metal.metallib>\n");
			return 2;
		}

		dev = MTLCreateSystemDefaultDevice();

		if (!dev)
		{
			printf("rmb_fgfit_probe: skipped: no Metal device\n");
			return 0;
		}

		queue = [dev newCommandQueue];
		lib = [dev newLibraryWithURL:[NSURL fileURLWithPath:[@(argv[1]) stringByAppendingPathComponent:@"ref_metal.metallib"]] error:&e];
		d.vertexFunction = [lib newFunctionWithName:@"rm_vertex_alpha"];
		d.fragmentFunction = [lib newFunctionWithName:@"rm_fragment_fg_fit"];
		d.colorAttachments[0].pixelFormat = MTLPixelFormatRG16Float;
		d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
		fit_pipe = (d.vertexFunction && d.fragmentFunction) ? [dev newRenderPipelineStateWithDescriptor:d error:&e] : nil;
		z.depthCompareFunction = MTLCompareFunctionAlways;
		z.depthWriteEnabled = YES;
		fit_ds = [dev newDepthStencilStateWithDescriptor:z];
		CHECK(fit_pipe != nil);
		CHECK(fit_ds != nil);

		if (!fit_pipe || !fit_ds)
		{
			printf("rmb_fgfit_probe: the library has no rm_fragment_fg_fit pipeline%s%s\n", e ? ": " : "", e ? e.localizedDescription.UTF8String : "");
			printf("rmb_fgfit_probe: %d checks, %d failed\n", checks, failures);
			return 1;
		}

		fit_case(64, 36, 32, 18);   /* 2x: no scaler */
		fit_case(48, 27, 32, 18);   /* 1.5x: a scaler at 0.75 */
		fit_case(63, 35, 32, 18);   /* an odd frame */
		fit_case(128, 72, 32, 18);  /* 4x: the whole span */

		if (@available(macOS 26.0, *))
		{
			if ([MTLFXFrameInterpolatorDescriptor class] && [MTLFXFrameInterpolatorDescriptor supportsDevice:dev])
			{
				int made = 0;
				const double fitted = pan(1, &made);

				if (!made)
				{
					printf("rmb_fgfit_probe: the interpolator half skipped: none could be made\n");
				}
				else
				{
					const double plain = pan(0, &made);

					printf("rmb_fgfit_probe: a pattern %d pixels a frame, against the true picture half way: %.1f dB with depth and motion fitted, "
							"%.1f dB with them at twice the picture's size (not asserted)\n", PAN, fitted, made ? plain : 0.0);
					CHECK(fitted >= FIT_DB);
				}
			}
			else
			{
				printf("rmb_fgfit_probe: the interpolator half skipped: no frame interpolator on this device\n");
			}
		}
		else
		{
			printf("rmb_fgfit_probe: the interpolator half skipped: no frame interpolator before macOS 26\n");
		}

		printf("rmb_fgfit_probe: %d checks, %d failed\n", checks, failures);
	}

	return failures ? 1 : 0;
}
