/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * Draws the icon of the Mac app (TASK394): a portmanteau, the travelling
 * case that opens in two halves, with light coming out of the gap. The
 * drawing was made for this project, from the numbers below and from
 * nothing else.
 *
 * Usage: icon <directory.iconset>, which must exist. It writes the ten
 * PNG files that iconutil makes an .icns from (make macos-app). It needs
 * nothing but the frameworks of macOS.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <string.h>

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

/* All places are on a square of 1024 units, y upwards. */
#define UNITS 1024

static CGColorSpaceRef space;

static void
Fill(CGContextRef c, unsigned rgb, CGFloat alpha)
{
	const CGFloat v[4] = {
		((rgb >> 16) & 255) / 255.0, ((rgb >> 8) & 255) / 255.0, (rgb & 255) / 255.0, alpha
	};
	CGColorRef color = CGColorCreate(space, v);

	CGContextSetFillColorWithColor(c, color);
	CGContextSetStrokeColorWithColor(c, color);
	CGColorRelease(color);
}

static void
Round(CGContextRef c, CGFloat x, CGFloat y, CGFloat w, CGFloat h, CGFloat r)
{
	CGPathRef p = CGPathCreateWithRoundedRect(CGRectMake(x, y, w, h), r, r, NULL);

	CGContextAddPath(c, p);
	CGPathRelease(p);
}

static CGGradientRef
Gradient(unsigned from, CGFloat alpha, unsigned to, CGFloat alpha_to)
{
	const CGFloat v[8] = {
		((from >> 16) & 255) / 255.0, ((from >> 8) & 255) / 255.0, (from & 255) / 255.0, alpha,
		((to >> 16) & 255) / 255.0, ((to >> 8) & 255) / 255.0, (to & 255) / 255.0, alpha_to
	};

	return CGGradientCreateWithColorComponents(space, v, NULL, 2);
}

/* The path that is set, filled from top to bottom. */
static void
Shade(CGContextRef c, unsigned top, unsigned bottom)
{
	CGRect box = CGContextGetPathBoundingBox(c);
	CGGradientRef g = Gradient(top, 1, bottom, 1);

	CGContextSaveGState(c);
	CGContextClip(c);
	CGContextDrawLinearGradient(c, g, CGPointMake(0, CGRectGetMaxY(box)),
			CGPointMake(0, CGRectGetMinY(box)), 0);
	CGContextRestoreGState(c);
	CGGradientRelease(g);
}

/*
 * One half of the case, seen from the front: x is its left side, and side
 * is 1 for the right half, whose hinge is at the left.
 */
static void
Half(CGContextRef c, CGFloat x, int side, int small)
{
	const CGFloat w = 246, y = 262, h = 420;
	const CGFloat strap = x + (side ? w - 128 : 66), outer = x + (side ? w - 50 : -6);
	int i;

	Round(c, x, y, w, h, 44);
	Shade(c, 0xb5623a, 0x6e3018);

	/* a seam near the edge */
	if (!small)
	{
		Fill(c, 0xf0b088, 0.55);
		CGContextSetLineWidth(c, 5);
		Round(c, x + 18, y + 18, w - 36, h - 36, 30);
		CGContextStrokePath(c);
	}

	/* the strap, with a buckle */
	Fill(c, 0x3d1a10, 1);
	CGContextFillRect(c, CGRectMake(strap, y, 62, h));

	if (!small)
	{
		Round(c, strap - 13, y + 250, 88, 78, 14);
		Shade(c, 0xf2d694, 0xb08a3c);
		Fill(c, 0x3d1a10, 1);
		Round(c, strap + 9, y + 270, 44, 38, 6);
		CGContextFillPath(c);
	}

	/* the metal corners, at the outer side */
	for (i = 0; i < 2; i++)
	{
		Round(c, outer, y + (i ? h - 86 : -8), 56, 94, 22);
		Shade(c, 0xf2d694, 0xb08a3c);
	}
}

/* small: 32 pixels or less, where thin lines are only grey */
static void
DrawIcon(CGContextRef c, int small)
{
	CGGradientRef g;

	/* the ground, where macOS has it: 824 units in 1024 */
	Round(c, 100, 100, 824, 824, 185);
	CGContextSaveGState(c);
	CGContextClip(c);
	g = Gradient(0x2f6f86, 1, 0x0d2230, 1);
	CGContextDrawLinearGradient(c, g, CGPointMake(0, 924), CGPointMake(0, 100), 0);
	CGGradientRelease(g);

	/* the light, on the ground behind the case and up out of the gap */
	g = Gradient(0xffd98a, 0.95, 0xffb040, 0);
	CGContextDrawRadialGradient(c, g, CGPointMake(512, 500), 40, CGPointMake(512, 500), 400, 0);
	CGGradientRelease(g);
	CGContextRestoreGState(c);

	/* the handle, one bow for each half */
	Fill(c, 0x3d1a10, 1);
	CGContextSetLineWidth(c, small ? 56 : 40);
	Round(c, 392, 640, 240, 130, 52);
	CGContextStrokePath(c);

	/* what is in the case: light */
	Round(c, 430, 276, 164, 392, 20);
	Shade(c, 0xfffbe8, 0xffc24a);

	Half(c, small ? 216 : 228, 0, small);
	Half(c, small ? 562 : 550, 1, small);
}

static int
WritePng(const char *dir, const char *name, int size)
{
	char path[4096];
	CGContextRef c = CGBitmapContextCreate(NULL, size, size, 8, 0, space, kCGImageAlphaPremultipliedLast);
	CGImageRef image;
	CFURLRef url;
	CGImageDestinationRef to;
	int n, ok;

	n = snprintf(path, sizeof(path), "%s/icon_%s.png", dir, name);

	if (!c || n < 0 || n >= (int)sizeof(path))
	{
		return 0;
	}

	CGContextScaleCTM(c, (CGFloat)size / UNITS, (CGFloat)size / UNITS);
	DrawIcon(c, size <= 32);
	image = CGBitmapContextCreateImage(c);
	url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, n, false);
	to = url ? CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL) : NULL;

	if (!image || !to)
	{
		return 0;
	}

	CGImageDestinationAddImage(to, image, NULL);
	ok = CGImageDestinationFinalize(to);
	CFRelease(to);
	CFRelease(url);
	CGImageRelease(image);
	CGContextRelease(c);

	return ok;
}

int
main(int argc, char **argv)
{
	static const struct { const char *name; int size; } files[] = {
		{"16x16", 16}, {"16x16@2x", 32}, {"32x32", 32}, {"32x32@2x", 64}, {"128x128", 128},
		{"128x128@2x", 256}, {"256x256", 256}, {"256x256@2x", 512}, {"512x512", 512}, {"512x512@2x", 1024}
	};
	size_t i;

	if (argc != 2)
	{
		fprintf(stderr, "usage: icon <directory.iconset>\n");
		return 1;
	}

	space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);

	for (i = 0; i < sizeof(files) / sizeof(files[0]); i++)
	{
		if (!space || !WritePng(argv[1], files[i].name, files[i].size))
		{
			fprintf(stderr, "icon: cannot write icon_%s.png in %s\n", files[i].name, argv[1]);
			return 1;
		}
	}

	return 0;
}
