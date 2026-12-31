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
 * Draws the icon of the Mac app (TASK409): a numeral II of two halves, one
 * warm and one cool, joined in the middle by a bright seam. The drawing
 * was made for this project, from the numbers below and from nothing else.
 *
 * Usage: icon <directory.iconset>, which must exist. It writes the seven
 * PNG files that iconutil makes an .icns from (make macos-app). It needs
 * nothing but the frameworks of macOS.
 *
 * There is none of 32 pixels or less: with them, macOS 27 puts the icon in
 * a grey frame at those sizes where a point is one pixel (not on a Retina
 * screen); without, it scales a larger one down.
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

/* One half of the numeral as a path: side is 1 for the right half. */
static void
Half(CGContextRef c, int side)
{
	/* the left half, from the middle at the top round to the middle; r rounds a corner */
	static const struct { CGFloat x, y, r; } at[] = {
		{512, 774, 0}, {236, 774, 26}, {236, 654, 26}, {312, 654, 0}, {312, 370, 0}, {236, 370, 26},
		{236, 250, 26}, {512, 250, 0}, {512, 370, 0}, {440, 370, 0}, {440, 654, 0}, {512, 654, 0}
	};
	const int n = sizeof(at) / sizeof(at[0]);
	int i;

	CGContextMoveToPoint(c, at[0].x, at[0].y);

	for (i = 1; i < n; i++)
	{
		const int next = (i + 1) % n;
		const CGFloat x = side ? UNITS - at[i].x : at[i].x;

		CGContextAddArcToPoint(c, x, at[i].y, side ? UNITS - at[next].x : at[next].x, at[next].y, at[i].r);
	}

	CGContextClosePath(c);
}

/* A thin light line inside the edge of the path that Half or Round sets. */
static void
Edge(CGContextRef c, CGFloat alpha)
{
	CGPathRef p = CGContextCopyPath(c);

	CGContextSaveGState(c);
	CGContextClip(c);
	CGContextAddPath(c, p);
	Fill(c, 0xffffff, alpha);
	CGContextSetLineWidth(c, 10);
	CGContextStrokePath(c);
	CGContextRestoreGState(c);
	CGPathRelease(p);
}

/* A round light that fades out at r. */
static void
Glow(CGContextRef c, CGFloat x, CGFloat y, CGFloat r)
{
	CGGradientRef g = Gradient(0xffd27a, 0.55, 0xffd27a, 0);

	CGContextDrawRadialGradient(c, g, CGPointMake(x, y), 0, CGPointMake(x, y), r, 0);
	CGGradientRelease(g);
}

static void
DrawIcon(CGContextRef c)
{
	const CGFloat light[4] = {1, 0xf3 / 255.0, 0xcf / 255.0, 0.9};
	CGColorRef color;
	int i;

	/* the ground, where macOS has it: 824 units in 1024 */
	Round(c, 100, 100, 824, 824, 185);
	Shade(c, 0x2b323b, 0x0b0e12);
	Round(c, 100, 100, 824, 824, 185);
	Edge(c, 0.1);
	Round(c, 100, 100, 824, 824, 185);
	CGContextClip(c);

	/* the light of the two joints, on the ground */
	Glow(c, 512, 310, 250);
	Glow(c, 512, 714, 250);

	for (i = 0; i < 2; i++)
	{
		Half(c, i);
		Shade(c, i ? 0x5fe3dc : 0xffa04d, i ? 0x15698c : 0xc93a16);
		Half(c, i);
		Edge(c, 0.22);
	}

	/* the seam, at the bottom and at the top; a shadow is measured in pixels */
	color = CGColorCreate(space, light);
	CGContextSetShadowWithColor(c, CGSizeZero, 40 * CGContextGetCTM(c).a, color);
	CGColorRelease(color);
	Fill(c, 0xfff3cf, 1);

	for (i = 0; i < 2; i++)
	{
		Round(c, 501, i ? 654 : 250, 22, 120, 4);
		CGContextFillPath(c);
	}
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
	DrawIcon(c);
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
		{"32x32@2x", 64}, {"128x128", 128}, {"128x128@2x", 256}, {"256x256", 256},
		{"256x256@2x", 512}, {"512x512", 512}, {"512x512@2x", 1024}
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
