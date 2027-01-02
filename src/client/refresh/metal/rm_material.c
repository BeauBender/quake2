/*
 * Copyright (C) 2027 Portmanbeau Quake II contributors
 *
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
 * =======================================================================
 *
 * The pure part of a wall's class (TASK451): header/rm_material.h says
 * what each function does. The C library alone.
 *
 * =======================================================================
 */

#include <ctype.h>
#include <string.h>
#include <strings.h>

#include "common/mtl_shader_math.h"
#include "common/mtl_material_math.h"
#include "header/rm_material.h"

/* in the order of the classes */
static const struct
{
	const char *name;
	rm_material_shine_t shine;
} material_classes[RM_MATERIAL_CLASSES] = {
	{ "unknown", { 0.0f, 0.0f, 0.0f, MTL_MATERIAL_WIDE, 0.0f } },
	{ "bare metal", { 0.58f, 0.3f, 0.85f, MTL_MATERIAL_MIDDLE, 0.65f } },
	{ "painted metal", { 0.32f, 0.22f, 0.0f, MTL_MATERIAL_MIDDLE, 0.0f } },
	{ "pipe", { 0.6f, 0.28f, 0.6f, MTL_MATERIAL_NARROW, 0.65f } },
	{ "grate", { 0.47f, 0.36f, 0.9f, MTL_MATERIAL_MIDDLE, 0.4f } },
	{ "worn floor", { 0.45f, 0.4f, 0.7f, MTL_MATERIAL_WIDE, 0.0f } },
	{ "concrete", { 0.14f, 0.1f, 0.0f, MTL_MATERIAL_WIDE, 0.0f } },
	{ "rock", { 0.0f, 0.0f, 0.0f, MTL_MATERIAL_WIDE, 0.0f } },
	{ "flesh", { 0.0f, 0.0f, 0.0f, MTL_MATERIAL_WIDE, 0.0f } },
	{ "wood", { 0.0f, 0.0f, 0.0f, MTL_MATERIAL_WIDE, 0.0f } },
};

#define BARE RM_MATERIAL_BARE
#define PAINT RM_MATERIAL_PAINT
#define PIPE RM_MATERIAL_PIPE
#define GRATE RM_MATERIAL_GRATE
#define FLOOR RM_MATERIAL_FLOOR
#define CONCRETE RM_MATERIAL_CONCRETE
#define ROCK RM_MATERIAL_ROCK
#define FLESH RM_MATERIAL_FLESH
#define WOOD RM_MATERIAL_WOOD

/*
 * The families of the game's texture names, without their numbers. What a
 * family is made of was read off its pictures; a name that no row fits is
 * no class. Lamps, screens of glass, liquids and the sky have no row.
 */
static const struct
{
	const char *family;
	int klass;
} material_families[] = {
	/* plates, girders and machines */
	{ "metal", BARE }, { "metals", BARE }, { "metl", BARE }, { "mmtl", BARE }, { "rmetal", BARE }, { "rmtl", BARE },
	{ "bmetal", BARE }, { "bmetl", BARE }, { "ometal", BARE }, { "wmetl", BARE }, { "wmtal", BARE }, { "fmet", BARE },
	{ "tcmet", BARE }, { "tcmt", BARE }, { "thinm", BARE }, { "darkmet", BARE }, { "bigmet", BARE }, { "palmet", BARE },
	{ "pmetal", BARE }, { "grnx", BARE }, { "support", BARE }, { "wsupprt", BARE }, { "plate", BARE }, { "wplat", BARE },
	{ "plat", BARE }, { "lead", BARE }, { "troof", BARE }, { "wtroof", BARE }, { "notch", BARE },
	{ "slotwl", BARE }, { "watrt", BARE }, { "pillar", BARE }, { "belt", BARE }, { "mach", BARE }, { "hall", BARE },
	{ "pthnm", BARE }, { "tunl", BARE }, { "doorfc", BARE }, { "shiny", BARE }, { "grlt", BARE },
	{ "grey", BARE }, { "grey_p", BARE }, { "grndoor", BARE }, { "doorbot", BARE }, { "sym", BARE }, { "angle", BARE },
	/* paint over metal: crates of steel, coloured panels, doors, signs, the cases of the computers */
	{ "train", PAINT }, { "keydr", PAINT }, { "keydran", PAINT }, { "blumt", PAINT }, { "mvr", PAINT },
	{ "box", PAINT }, { "wbox", PAINT }, { "color", PAINT }, { "red", PAINT }, { "reds", PAINT }, { "bigred", PAINT },
	{ "yellow", PAINT }, { "green", PAINT }, { "grnmt", PAINT }, { "blum", PAINT }, { "blume", PAINT }, { "blbk", PAINT },
	{ "dump", PAINT }, { "comp", PAINT }, { "tram", PAINT }, { "station", PAINT }, { "door", PAINT }, { "dr", PAINT },
	{ "subdr", PAINT }, { "exitdr", PAINT }, { "hvy_dr", PAINT }, { "elev_dr", PAINT }, { "fusedr", PAINT },
	{ "jaildr", PAINT }, { "refdr", PAINT }, { "drsew", PAINT }, { "stripe", PAINT }, { "caution", PAINT },
	{ "sign", PAINT }, { "damage", PAINT }, { "broken", PAINT },
	{ "pipe", PIPE }, { "pip", PIPE }, { "rpip", PIPE }, { "pwpip", PIPE }, { "p_tub", PIPE }, { "cable", PIPE },
	{ "red1_2", PIPE },
	{ "grate", GRATE }, { "wgrate", GRATE }, { "ggrat", GRATE }, { "ggrate", GRATE }, { "cgrate", GRATE },
	{ "cgrbase", GRATE }, { "wslt", GRATE }, { "wall", GRATE }, { "wswall", GRATE },
	{ "slots", GRATE }, { "p_swr", GRATE },
	{ "floor", FLOOR }, { "flr", FLOOR }, { "florr", FLOOR }, { "dfloor", FLOOR }, { "sflr", FLOOR }, { "stflr", FLOOR },
	{ "bflor", FLOOR }, { "rflr", FLOOR }, { "wstfl", FLOOR }, { "sltfl", FLOOR }, { "stairs", FLOOR },
	/* poured and laid stone */
	{ "c_met", CONCRETE }, { "flat", CONCRETE }, { "basic", CONCRETE }, { "wbasic", CONCRETE }, { "con", CONCRETE },
	{ "cinder", CONCRETE }, { "cindr", CONCRETE }, { "cindb", CONCRETE }, { "brick", CONCRETE }, { "block", CONCRETE },
	{ "marble", CONCRETE }, { "geowal", CONCRETE },
	/* the ground */
	{ "rock", ROCK }, { "rocks", ROCK }, { "rrock", ROCK }, { "grocks", ROCK }, { "grass", ROCK }, { "mud", ROCK },
	{ "flesh", FLESH }, { "blood", FLESH }, { "bed", FLESH },
	{ "crate", WOOD },
};

/* whether base is of the family: it begins with it, and goes on as header/rm_material.h says */
static int
material_of(const char *base, const char *family)
{
	const size_t len = strlen(family);
	unsigned char next;

	if (strncasecmp(base, family, len))
	{
		return 0;
	}

	next = (unsigned char)base[len];   /* only now: a name that is shorter than the family has no such byte */
	return !isalpha(next) && !(isdigit((unsigned char)family[len - 1]) && isdigit(next));
}

int
rm_material_class(const char *name)
{
	static const char dir[] = "textures/";
	const char *base;
	size_t i, best = 0;
	int klass = RM_MATERIAL_UNKNOWN;

	if (!name || strncasecmp(name, dir, sizeof(dir) - 1))
	{
		return RM_MATERIAL_UNKNOWN;
	}

	base = strrchr(name, '/') + 1;

	if ((base[0] == '+') && isdigit((unsigned char)base[1]))
	{
		base += 2;
	}

	for (i = 0; i < sizeof(material_families) / sizeof(material_families[0]); i++)
	{
		const size_t len = strlen(material_families[i].family);

		if ((len > best) && material_of(base, material_families[i].family))
		{
			best = len;
			klass = material_families[i].klass;
		}
	}

	return klass;
}

const char *
rm_material_name(int klass)
{
	return material_classes[((klass > 0) && (klass < RM_MATERIAL_CLASSES)) ? klass : RM_MATERIAL_UNKNOWN].name;
}

const rm_material_shine_t *
rm_material_shine(int klass)
{
	return &material_classes[((klass > 0) && (klass < RM_MATERIAL_CLASSES)) ? klass : RM_MATERIAL_UNKNOWN].shine;
}

float
rm_material_level(int upload, int units)
{
	float level = 0.0f;
	long texels = (long)RM_MATERIAL_BLUR * upload;   /* of the picture in a texel of the level, times units */

	if ((upload <= 0) || (units <= 0))
	{
		return 0.0f;
	}

	/* a level for each doubling, and the last one has one texel */
	for (; (texels >= 2L * units) && (upload > 1); texels /= 2, upload /= 2)
	{
		level += 1.0f;
	}

	return level;
}

void
rm_material_wall(const char *name, int units_w, int units_h, int upload_w, int upload_h, float strength, float *worn)
{
	const rm_material_shine_t *s = rm_material_shine(rm_material_class(name));
	const float k = !(strength > 0.0f) ? 0.0f : (strength > RM_MATERIAL_MOST) ? RM_MATERIAL_MOST : strength;

	worn[0] = worn[1] = worn[2] = worn[3] = worn[4] = worn[5] = 0.0f;

	if (!(k > 0.0f) || !(s->mid + s->spread > 0.0f) || (units_w <= 0) || (units_h <= 0) || (upload_w <= 0) || (upload_h <= 0))
	{
		return;
	}

	worn[0] = s->mid * k;
	worn[1] = s->spread * k;
	worn[2] = s->stain;
	worn[3] = rm_material_level((upload_w > upload_h) ? upload_w : upload_h, (upload_w > upload_h) ? units_w : units_h);
	worn[4] = (float)s->width;
	worn[5] = s->tint;
}
