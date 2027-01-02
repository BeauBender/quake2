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
 * The scene's side of the ripples of light under water (r_rt_caustics,
 * TASK440; header/rm_caustic.h): its setting, the table of the map's
 * triangles that are the level top of water, and a view's numbers. Slime
 * and lava have water's material in the renderer: the map's contents under
 * and over each warped face tell them apart.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_rt.h"           /* rm_rt_range */
#include "header/rm_rtsunscene.h"   /* RM_RTSun_ViewNoWater */
#include "header/rm_caustic.h"

static cvar_t *r_rt_caustics;
static int ctc_made;                /* the table is this map's */
static long ctc_faces;              /* the faces in it that are the top of water */
static float ctc_top;               /* the highest of them */

void
RM_Caustic_Init(void)
{
	r_rt_caustics = ri.Cvar_Get("r_rt_caustics", "0", CVAR_ARCHIVE);
	ctc_made = 0;
	ctc_faces = 0;
}

void
RM_Caustic_Map(void)
{
	ctc_made = 0;
}

/* the word of face fa (mtl_ctc_word), whose model's tree begins at head; its height in *z */
static unsigned
ctc_face(const model_t *wm, const msurface_t *fa, mnode_t *head, float *z)
{
	const rm_wvert_t *v;
	vec3_t mid = { 0, 0, 0 }, at;
	float fx = 0, fy = 0;
	int over, under;
	unsigned i;

	if (!fa->texinfo || !(fa->texinfo->flags & SURF_WARP) || !fa->plane || !fa->num_vertices ||
		(fa->first_vertex > (unsigned long)wm->world->size.verts) ||
		(fa->num_vertices > (unsigned long)wm->world->size.verts - fa->first_vertex))
	{
		return MTL_CTC_NONE;
	}

	/* mud is water to the game, which a player swims in, and no light goes through it */
	if (fa->texinfo->image && strstr(fa->texinfo->image->name, "mud"))
	{
		return MTL_CTC_NONE;
	}

	v = &wm->world->verts[fa->first_vertex];

	for (i = 0; i < fa->num_vertices; i++)
	{
		VectorMA(mid, 1.0f / (float)fa->num_vertices, v[i].pos, mid);
	}

	VectorCopy(mid, at);
	at[2] = mid[2] - 2;
	under = Mod_PointInLeaf(at, head)->contents;
	at[2] = mid[2] + 2;
	over = Mod_PointInLeaf(at, head)->contents;

	if (fa->texinfo->flags & SURF_FLOWING)
	{
		fx = fa->texinfo->vecs[0][0];
		fy = fa->texinfo->vecs[0][1];
	}

	*z = mid[2];
	return mtl_ctc_word(fa->plane->normal[2], (under & MASK_WATER) == CONTENTS_WATER,
			(over & (MASK_WATER | CONTENTS_SOLID)) != 0, fx, fy);
}

/* one face of the table: the model it is of, its height, its word and its triangles */
typedef struct
{
	int model;
	float z;
	unsigned word;
	unsigned long first, n;
} ctc_top_t;

/* two tops of one model no further apart than this are one water */
#define CTC_LEVEL 1.0f

static int
ctc_order(const void *a, const void *b)
{
	const ctc_top_t *l = a, *r = b;

	return (l->model != r->model) ? ((l->model < r->model) ? -1 : 1) : ((l->z > r->z) - (l->z < r->z));
}

/*
 * The pattern goes along with water that flows. Where two faces of one
 * water do not flow the same way (a current beside still water, a bend of
 * a river) the lines under the one would stop at the other's edge, straight
 * and hard. So all of such a water has the still one's pattern, which moves
 * in its place; a water that flows one way as a whole keeps its own.
 */
static void
ctc_one_way(ctc_top_t *t, long n)
{
	long i, k, from = 0;

	if (n < 2)
	{
		return;
	}

	qsort(t, (size_t)n, sizeof(*t), ctc_order);

	for (i = 1; i <= n; i++)
	{
		int ways = 0;

		if ((i < n) && (t[i].model == t[i - 1].model) && !(t[i].z - t[i - 1].z > CTC_LEVEL))
		{
			continue;
		}

		for (k = from; k < i; k++)
		{
			ways |= t[k].word != t[from].word;
		}

		for (k = from; ways && (k < i); k++)
		{
			t[k].word = MTL_CTC_STILL;
		}

		from = i;
	}
}

/* the map's table to the back end: a word for each triangle of its index buffer, the brush entities' among them */
static void
ctc_make(const model_t *wm)
{
	const rm_world_t *w = wm->world;
	const unsigned long ntris = w->size.indices / 3;
	unsigned *words;
	ctc_top_t *tops;
	long i;
	int m, s;

	ctc_made = 1;
	ctc_faces = 0;
	ctc_top = 0;
	words = (ntris && w->recs && w->verts && (wm->numsurfaces > 0)) ? calloc(ntris, sizeof(*words)) : NULL;
	tops = words ? calloc((size_t)wm->numsurfaces, sizeof(*tops)) : NULL;

	for (m = 0; tops && (m < wm->numsubmodels); m++)
	{
		const model_t *sub = &wm->submodels[m];
		const long head = rm_bmodel_headnode(sub->firstnode, wm->numnodes);

		for (s = 0; (s < sub->nummodelsurfaces) && (head >= 0) && (ctc_faces < wm->numsurfaces); s++)
		{
			const long f = (long)sub->firstmodelsurface + s;
			unsigned long first, n;
			unsigned word;
			float z = 0;

			if ((f < 0) || (f >= wm->numsurfaces) || (f >= (long)w->size.surfs) ||
				!rm_rt_range(w->recs[f].first_index, w->recs[f].num_indices, w->size.indices, &first, &n))
			{
				continue;
			}

			word = ctc_face(wm, &wm->surfaces[f], wm->nodes + head, &z);

			if (word == MTL_CTC_NONE)
			{
				continue;
			}

			tops[ctc_faces] = (ctc_top_t){ m, z, word, first, n };

			/* a brush entity's water moves: with one the map has no highest water */
			z = m ? MTL_CTC_ANYWHERE : z;
			ctc_top = (!ctc_faces || (z > ctc_top)) ? z : ctc_top;
			ctc_faces++;
		}
	}

	ctc_one_way(tops, ctc_faces);

	for (i = 0; i < ctc_faces; i++)
	{
		unsigned long k;

		for (k = 0; k < tops[i].n; k++)
		{
			words[tops[i].first + k] = tops[i].word;
		}
	}

	if (!ctc_faces || !rmb_caustic_set_water(words, ntris))
	{
		ctc_faces = 0;
		rmb_caustic_set_water(NULL, 0);
	}

	free(tops);
	free(words);
}

void
RM_Caustic_View(const rm_view_t *view)
{
	const float strength = r_rt_caustics ? mtl_ctc_strength(RM_Effect(r_rt_caustics)) : 0;
	mtl_ctc_view_t v;

	rmb_caustic_set_view(NULL);

	/* off: nothing of it is kept */
	if (!(strength > 0) && ctc_made)
	{
		rmb_caustic_close();
		ctc_made = 0;
	}

	if (!(strength > 0) || !r_worldmodel || !r_worldmodel->world || !r_worldmodel->nodes || (view->vp.h < 1))
	{
		return;
	}

	if (!ctc_made)
	{
		ctc_make(r_worldmodel);
	}

	if (!ctc_faces || RM_RTSun_ViewNoWater())
	{
		return;
	}

	memset(&v, 0, sizeof(v));
	v.time = mtl_ctc_time(r_newrefdef.time);
	v.strength = strength;
	v.pixel = 2.0f * tanf(r_newrefdef.fov_y * (float)M_PI / 360.0f) / (float)view->vp.h;
	v.high = ctc_top;
	rmb_caustic_set_view(&v);
}
