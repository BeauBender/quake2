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
 * The scene's side of the floors and metal that answer the room's lamps
 * (r_rt_gloss, TASK430): its setting, the map's table of what its
 * triangles are and where its floors are damp, and what the direct light's
 * kernel is told for a view. Nothing of it is in the game module, on the
 * network or in a savegame.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_material.h"
#include "header/rm_gloss.h"

unsigned
rm_gloss_class_word(int klass, float up)
{
	const float polish = rm_material_shine(klass)->mid;

	/* rock, flesh, wood and what has no class: nothing, and never damp */
	if (!(polish > 0.0f))
	{
		return 0u;
	}

	return mtl_gloss_word(polish, mtl_gloss_blur(polish), up > 0.7f);
}

/* one more damp place at p, unless one before it is nearer than RM_GLOSS_APART of its reach or the table is full */
static void
gloss_spot(unsigned *out, unsigned *n, const float *p, float reach)
{
	unsigned i;
	float at[4];

	for (i = 0; i < *n; i++)
	{
		float d[3];

		memcpy(at, &out[2 + 4 * i], sizeof(at));
		d[0] = at[0] - p[0];
		d[1] = at[1] - p[1];
		d[2] = at[2] - p[2];

		if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < RM_GLOSS_APART * RM_GLOSS_APART * reach * reach)
		{
			return;
		}
	}

	if (*n >= MTL_GLOSS_SPOTS)
	{
		return;
	}

	at[0] = p[0];
	at[1] = p[1];
	at[2] = p[2];
	at[3] = reach;
	memcpy(&out[2 + 4 * *n], at, sizeof(at));
	(*n)++;
}

long
rm_gloss_map(const rm_surfrec_t *recs, const rm_gloss_face_t *faces, long nrecs, const rm_wvert_t *verts,
		unsigned long nverts, const unsigned *indices, unsigned long nindices, unsigned *out, unsigned long nwords)
{
	const unsigned long ntris = nindices / 3;
	unsigned nspots = 0;
	unsigned long k;
	long s;

	if (!out || (nwords < MTL_GLOSS_HEAD) || (ntris > nwords - MTL_GLOSS_HEAD) || (ntris > 0xffffffffUL))
	{
		return -1;
	}

	memset(out, 0, (MTL_GLOSS_HEAD + ntris) * sizeof(*out));

	for (s = 0; recs && faces && verts && indices && (s < nrecs); s++)
	{
		const rm_surfrec_t *r = &recs[s];
		const unsigned long first = r->first_index, n = r->num_indices;
		const int open = (r->texflags & (RM_TEX_SKY | RM_TEX_WARP | RM_TEX_TRANS33 | RM_TEX_TRANS66)) != 0;
		const int liquid = (r->texflags & RM_TEX_WARP) && faces[s].liquid && (r->normal[2] > 0.7f);
		const int pipe = !open && (faces[s].klass == RM_MATERIAL_PIPE);
		const int grate = !open && (faces[s].klass == RM_MATERIAL_GRATE) && (r->normal[2] > 0.7f);
		const unsigned word = open ? 0u : rm_gloss_class_word(faces[s].klass, r->normal[2]);
		float mid[3] = { 0.0f, 0.0f, 0.0f };
		int inside = 1;

		/* the face's triangles: whole, inside the buffers */
		if ((first % 3) || (n % 3) || (n == 0) || (first > nindices) || (n > nindices - first))
		{
			continue;
		}

		for (k = first; k < first + n; k++)
		{
			inside = inside && (indices[k] < nverts);
		}

		if (!inside)
		{
			continue;
		}

		for (k = 0; k < n / 3; k++)
		{
			out[MTL_GLOSS_HEAD + first / 3 + k] = word;
		}

		for (k = first; k < first + n; k++)
		{
			const float *a = verts[indices[k]].pos;
			const float *b = verts[indices[first + (k - first) / 3 * 3 + (k - first + 1) % 3]].pos;
			const float edge[3] = { 0.5f * (a[0] + b[0]), 0.5f * (a[1] + b[1]), 0.5f * (a[2] + b[2]) };

			mid[0] += a[0] / (float)n;
			mid[1] += a[1] / (float)n;
			mid[2] += a[2] / (float)n;

			if (liquid)
			{
				gloss_spot(out, &nspots, a, RM_GLOSS_REACH_LIQUID);
				gloss_spot(out, &nspots, edge, RM_GLOSS_REACH_LIQUID);
			}
		}

		if (pipe || grate)
		{
			mid[2] -= RM_GLOSS_BELOW;
			gloss_spot(out, &nspots, mid, pipe ? RM_GLOSS_REACH_PIPE : RM_GLOSS_REACH_GRATE);
		}
	}

	out[0] = (unsigned)ntris;
	out[1] = nspots;
	return (long)nspots;
}

#ifndef RM_GLOSS_PURE
static cvar_t *r_rt_gloss;
static int gloss_made;   /* the back end has this map's table, or was told that there is none */

void
RM_Gloss_Init(void)
{
	/* the strength is the owner's to slide, 0 to MTL_GLOSS_MOST; off by default and in no preset */
	r_rt_gloss = ri.Cvar_Get("r_rt_gloss", "0", 0);
	gloss_made = 0;
}

/* whether a liquid's picture is lava's, whose banks are not damp */
static int
gloss_lava(const char *name)
{
	const char *base = name ? strrchr(name, '/') : NULL;

	return base && (strstr(base, "lava") != NULL);
}

void
RM_Gloss_Map(void)
{
	if (gloss_made)
	{
		rmb_rtdir_set_gloss_map(NULL, 0);
		gloss_made = 0;
	}
}

/* the table of the map wm (rm_gloss_map) to the back end; none when memory runs out */
static void
gloss_make(const model_t *wm)
{
	const rm_world_t *w = wm->world;
	const unsigned long nindices = w->size.indices, nwords = MTL_GLOSS_HEAD + nindices / 3;
	const long nrecs = (long)w->size.surfs;
	unsigned *words = (w->recs && w->verts && w->indices && (nrecs > 0)) ? malloc(nwords * sizeof(*words)) : NULL;
	rm_gloss_face_t *faces = words ? malloc((size_t)nrecs * sizeof(*faces)) : NULL;
	long s, spots = -1;

	gloss_made = 1;

	for (s = 0; faces && (s < nrecs); s++)
	{
		const int img = w->recs[s].image;
		const char *name = ((img >= 0) && (img < MAX_GLTEXTURES)) ? gltextures[img].name : NULL;

		faces[s].klass = rm_material_class(name);
		faces[s].liquid = !gloss_lava(name);
	}

	if (faces)
	{
		spots = rm_gloss_map(w->recs, faces, nrecs, w->verts, w->size.verts, w->indices, nindices, words, nwords);
	}

	if ((spots < 0) || !rmb_rtdir_set_gloss_map(words, nwords))
	{
		rmb_rtdir_set_gloss_map(NULL, 0);
	}

	/* with developer 1 the log has, each time the table is made, where its floors may be damp */
	for (s = 0; s < spots; s++)
	{
		float at[4];

		memcpy(at, &words[2 + 4 * s], sizeof(at));
		R_Printf(PRINT_DEVELOPER, "r_rt_gloss: %s: damp about %.0f %.0f %.0f, %.0f units\n", wm->name, at[0], at[1], at[2], at[3]);
	}

	free(faces);
	free(words);
}

void
RM_Gloss_View(float head, float top)
{
	rm_gloss_t g;

	memset(&g, 0, sizeof(g));
	g.strength = r_rt_gloss ? mtl_gloss_strength(r_rt_gloss->value) : 0.0f;
	g.head = (head > 0.0f) ? head : 1.0f;
	g.top = ((top > 0.0f) && (top <= 1.0f)) ? top : 1.0f;

	/* off: nothing of it is kept */
	if (!(g.strength > 0.0f))
	{
		RM_Gloss_Map();
	}
	else if (!gloss_made && r_worldmodel && r_worldmodel->world)
	{
		gloss_make(r_worldmodel);
	}

	rmb_rtdir_set_gloss(&g);
}
#endif /* RM_GLOSS_PURE */
