/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * One small map with something in each of its 19 lumps, and the same map
 * with the lumps at other places in the file (FIX496): each lump alone at
 * each remainder of 4, all of them at the same one, and all of them at
 * different ones. The file is an allocation of exactly its length, so the
 * address sanitizer sees a read past it. test_gl1_model.c, test_gl3_model.c
 * and test_sw_model.c (through facebounds.h), tests/metal/rm_lightload_test.c
 * and test_bspgraph.c hand the maps to the loaders. The includer has the
 * types of src/common/header/files.h, and defines PM_WORLD when it has a
 * renderer's struct model_s and wants pm_world.
 *
 * =======================================================================
 */

#ifndef YQ2_TESTS_UNIT_PLACEDMAP_H
#define YQ2_TESTS_UNIT_PLACEDMAP_H

#include <stdarg.h>

enum { PM_STEPS = (HEADER_LUMPS + 2) * 4, PM_TEXT = 1 << 16 };

static const char pm_entities[] = "{\n\"classname\" \"worldspawn\"\n}\n";
static const dplane_t pm_planes[] = {{{1, 0, 0}, 0, PLANE_X}, {{0, 1, 0}, 0, PLANE_Y}, {{0, 0, 1}, 0, PLANE_Z},
	{{-0.6f, 0, 0.8f}, -4.25f, PLANE_ANYZ}};
static const dvertex_t pm_verts[] = {{{0, 0, 0}}, {{16, 0, 0}}, {{16, 16, 0}}, {{0, 16, 0}},
	{{32.5f, 0, 1}}, {{48.5f, 0, 1}}, {{48.5f, 16, 1}}, {{32.5f, 16, 1}}};
/* two clusters: the count, the four offsets, a byte for each row */
static const int pm_vis[] = {2, 20, 21, 22, 23, 0x02030201};
static const dnode_t pm_nodes[] = {
	{0, {1, -2}, {-64, -65, -66}, {64, 65, 66}, 0, 1},
	{1, {-3, -4}, {0, -61, -62}, {60, 61, 62}, 1, 1},
	{2, {-5, -6}, {-51, -52, -53}, {51, 52, 53}, 2, 1}};
static const texinfo_t pm_texinfo[] = {
	{{{1, 0, 0, 0}, {0, 1, 0, 0}}, SURF_LIGHT, 300, "pm/one", -1},
	{{{1, 0, 0, 8}, {0, -1, 0, 0.5f}}, SURF_SLICK, 2, "pm/two", 2},
	{{{1, 0, 0, 16}, {0, 1, 0, 32}}, SURF_FLOWING, 3, "pm/three", 1}};
static const dface_t pm_faces[] = {
	{0, 0, 0, 4, 0, {0, 255, 255, 255}, 0},
	{2, 1, 4, 4, 1, {1, 2, 255, 255}, 27},
	{3, 0, 8, 4, 2, {3, 255, 255, 255}, 81}};
static const dleaf_t pm_leafs[] = {
	{CONTENTS_SOLID, -1, 0, {0}, {0}, 0, 0, 0, 0},
	{CONTENTS_SOLID, -1, 0, {-64, -64, -64}, {0, 64, 64}, 0, 0, 1, 1},
	{0, 0, 1, {0, 1, 2}, {61, 62, 63}, 1, 2, 0, 0},
	{CONTENTS_WATER, 1, 2, {3, -4, 5}, {54, 0, 56}, 0, 1, 0, 0},
	{CONTENTS_LAVA, -1, 1, {-7, -8, 9}, {7, 8, 19}, 2, 1, 2, 1},
	{0, -1, 1, {-7, -8, -9}, {7, 8, 0}, 0, 0, 0, 0}};
static const short pm_leaffaces[] = {1, 0, 2};
static const unsigned short pm_leafbrushes[] = {1, 0, 1};
static const dedge_t pm_edges[] = {{{0, 0}}, {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}}, {{4, 5}}, {{5, 6}}, {{6, 7}}, {{7, 4}}};
static const int pm_surfedges[] = {1, 2, 3, 4, 5, 6, 7, 8, -8, -7, -6, -5};
static const dmodel_t pm_models[] = {
	{{-64, -65, -66}, {64, 65, 66}, {0, 0, 0}, 0, 0, 2},
	{{-51, -52, -53}, {51, 52, 53}, {1.5f, -2.25f, 3}, 2, 2, 1}};
/* all that is behind plane 0, and all that is behind plane 3 and the front of plane 1 */
static const dbrush_t pm_brushes[] = {{0, 1, CONTENTS_SOLID}, {1, 2, CONTENTS_LAVA}};
static const dbrushside_t pm_brushsides[] = {{0, 2}, {3, 0}, {1, 1}};
static const int pm_pop[] = {0x01020304};
/* areas 1 and 2 are joined by portal 1 */
static const darea_t pm_areas[] = {{0, 0}, {1, 0}, {1, 1}};
static const dareaportal_t pm_areaportals[] = {{1, 2}, {1, 1}};

/* the remainder of 4 at which the map of this step has a lump */
static inline int
pm_remainder(int step, int lump)
{
	int alone = step / 4;

	if (alone == HEADER_LUMPS)
	{
		return step % 4;
	}

	if (alone > HEADER_LUMPS)
	{
		return (step + lump) % 4;
	}

	return (lump == alone) ? step % 4 : 0;
}

/* the map of this step, 0 to PM_STEPS - 1, and its length; the caller frees it. Step 0 has every lump at a multiple of 4 */
static inline byte *
pm_map(int step, int *len)
{
	byte light[108];
	const struct
	{
		const void *data;
		size_t len;
	} lumps[HEADER_LUMPS] = {
#define PM_LUMP(NUM, DATA) [NUM] = {DATA, sizeof(DATA)}
		PM_LUMP(LUMP_ENTITIES, pm_entities),
		PM_LUMP(LUMP_PLANES, pm_planes),
		PM_LUMP(LUMP_VERTEXES, pm_verts),
		PM_LUMP(LUMP_VISIBILITY, pm_vis),
		PM_LUMP(LUMP_NODES, pm_nodes),
		PM_LUMP(LUMP_TEXINFO, pm_texinfo),
		PM_LUMP(LUMP_FACES, pm_faces),
		PM_LUMP(LUMP_LIGHTING, light),
		PM_LUMP(LUMP_LEAFS, pm_leafs),
		PM_LUMP(LUMP_LEAFFACES, pm_leaffaces),
		PM_LUMP(LUMP_LEAFBRUSHES, pm_leafbrushes),
		PM_LUMP(LUMP_EDGES, pm_edges),
		PM_LUMP(LUMP_SURFEDGES, pm_surfedges),
		PM_LUMP(LUMP_MODELS, pm_models),
		PM_LUMP(LUMP_BRUSHES, pm_brushes),
		PM_LUMP(LUMP_BRUSHSIDES, pm_brushsides),
		PM_LUMP(LUMP_POP, pm_pop),
		PM_LUMP(LUMP_AREAS, pm_areas),
		PM_LUMP(LUMP_AREAPORTALS, pm_areaportals),
#undef PM_LUMP
	};
	dheader_t header;
	byte *map;
	int i;

	for (i = 0; i < (int)sizeof(light); i++)
	{
		light[i] = 1 + i;
	}

	header.ident = IDBSPHEADER;
	header.version = BSPVERSION;
	*len = sizeof(header);

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		*len += (pm_remainder(step, i) - *len) & 3;
		header.lumps[i].fileofs = *len;
		header.lumps[i].filelen = lumps[i].len;
		*len += lumps[i].len;
	}

	map = malloc(*len);

	if (!map)
	{
		abort();
	}

	/* what is between the lumps is not 0 */
	memset(map, 0xee, *len);
	memcpy(map, &header, sizeof(header));

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		memcpy(map + header.lumps[i].fileofs, lumps[i].data, lumps[i].len);
	}

	return map;
}

static inline void __attribute__((format(printf, 2, 3)))
pm_add(char *text, const char *fmt, ...)
{
	size_t n = strlen(text);
	va_list ap;

	va_start(ap, fmt);

	if ((size_t)vsnprintf(text + n, PM_TEXT - n, fmt, ap) >= PM_TEXT - n)
	{
		abort();
	}

	va_end(ap);
}

static inline void
pm_floats(char *text, const float *f, int n)
{
	while (n--)
	{
		pm_add(text, " %a", *f++);
	}
}

static inline void
pm_bytes(char *text, const char *what, const void *data, int n)
{
	int i;

	pm_add(text, "%s %d:", what, n);

	for (i = 0; i < n; i++)
	{
		pm_add(text, " %02x", ((const byte *)data)[i]);
	}

	pm_add(text, "\n");
}

#ifdef PM_WORLD
/* what a renderer has of its world, a line a record, pointers as the numbers of what they point to */
static inline void
pm_world(char *text, const struct model_s *w)
{
	int i;

	text[0] = '\0';
	pm_add(text, "hunk %d\n", w->extradatasize);

	for (i = 0; i < w->numvertexes; i++)
	{
		pm_add(text, "vertex");
		pm_floats(text, w->vertexes[i].position, 3);
		pm_add(text, "\n");
	}

	for (i = 0; i < w->numedges; i++)
	{
		pm_add(text, "edge %d %d\n", w->edges[i].v[0], w->edges[i].v[1]);
	}

	for (i = 0; i < w->numsurfedges; i++)
	{
		pm_add(text, "surfedge %d\n", w->surfedges[i]);
	}

	for (i = 0; i < w->numplanes; i++)
	{
		const cplane_t *p = &w->planes[i];

		pm_add(text, "plane %d %d", p->type, p->signbits);
		pm_floats(text, p->normal, 3);
		pm_floats(text, &p->dist, 1);
		pm_add(text, "\n");
	}

	for (i = 0; i < w->numtexinfo; i++)
	{
		const mtexinfo_t *t = &w->texinfo[i];

		pm_add(text, "texinfo %d %d %d", t->flags, t->numframes, t->next ? (int)(t->next - w->texinfo) : -1);
		pm_floats(text, t->vecs[0], 4);
		pm_floats(text, t->vecs[1], 4);
		pm_add(text, "\n");
	}

	for (i = 0; i < w->numsurfaces; i++)
	{
		const msurface_t *s = &w->surfaces[i];

		pm_add(text, "face %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", (int)(s->plane - w->planes), s->flags,
			s->firstedge, s->numedges, s->texturemins[0], s->texturemins[1], s->extents[0], s->extents[1],
			(int)(s->texinfo - w->texinfo), s->samples ? (int)(s->samples - w->lightdata) : -1,
			s->styles[0], s->styles[1], s->styles[2], s->styles[3]);
	}

	for (i = 0; i < w->nummarksurfaces; i++)
	{
		pm_add(text, "leafface %d\n", (int)(w->marksurfaces[i] - w->surfaces));
	}

	for (i = 0; i < w->numleafs; i++)
	{
		const mleaf_t *l = &w->leafs[i];

		pm_add(text, "leaf %d %d %d %d %u %d", l->contents, l->cluster, l->area,
			(int)(l->firstmarksurface - w->marksurfaces), l->nummarksurfaces,
			l->parent ? (int)(l->parent - w->nodes) : -1);
		pm_floats(text, l->minmaxs, 6);
		pm_add(text, "\n");
	}

	for (i = 0; i < w->numnodes; i++)
	{
		const mnode_t *n = &w->nodes[i];
		int c;

		pm_add(text, "node %d %d %d %d", (int)(n->plane - w->planes), n->firstsurface, n->numsurfaces,
			n->parent ? (int)(n->parent - w->nodes) : -1);

		for (c = 0; c < 2; c++)
		{
			pm_add(text, " %d", (n->children[c]->contents == CONTENTS_NODE) ? (int)(n->children[c] - w->nodes) :
				-1 - (int)((const mleaf_t *)n->children[c] - w->leafs));
		}

		pm_floats(text, n->minmaxs, 6);
		pm_add(text, "\n");
	}

	for (i = 0; i < w->numsubmodels; i++)
	{
		const struct model_s *m = &w->submodels[i];

		pm_add(text, "model %d %d %d", m->firstnode, m->firstmodelsurface, m->nummodelsurfaces);
		pm_floats(text, m->mins, 3);
		pm_floats(text, m->maxs, 3);
		pm_floats(text, m->origin, 3);
		pm_add(text, "\n");
	}

	pm_bytes(text, "visibility", w->vis, w->vislen);
	pm_bytes(text, "light", w->lightdata, w->lightlen);
}
#endif

/* the first line of got that is another in want, for a message; NULL when the two are the same */
static inline const char *
pm_differs(const char *got, const char *want)
{
	static char line[256];
	const char *start = got;

	while (*got && (*got == *want))
	{
		if (*got == '\n')
		{
			start = got + 1;
		}

		got++;
		want++;
	}

	if (*got == *want)
	{
		return NULL;
	}

	snprintf(line, sizeof(line), "%.*s", (int)strcspn(start, "\n"), start);
	return line;
}

#endif
