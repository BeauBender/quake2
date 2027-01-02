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
 * The scene's side of r_burst (header/rm_burst.h, docs/runbook/TASK457.md),
 * 0 by default: in a G-buffer view of the looks Enhanced and Ray traced,
 * the model of an explosion is left out of the raster (R_BurstTakes, which
 * R_EntitySplit asks), the view asks for the copy of the level's depth
 * that TASK428 makes (R_BurstView), and in the forward pass the fire is
 * drawn where the model would be (R_BurstDraw, which R_DrawAliasModel
 * asks first). Where the fire cannot be drawn (no depth copy, no
 * pipeline, a view without a G-buffer) the model is drawn as it is.
 *
 * The bursts of a view are not drawn at their places in the list of
 * entities: R_BurstDraw keeps them, and R_BurstFlush draws them from far
 * to near, so that a nearer one is painted over a farther one, in two
 * turns around the view's see-through faces (water and glass, which are
 * drawn after every model and write no depth): before those faces the
 * bursts that stand behind one of them, as everything else behind them is
 * drawn, and after them the bursts on the eye's side, over whose thin rim
 * a face behind them would else be painted (rm_burst_side).
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gbuf.h"
#include "header/rm_burst.h"
#include "header/rm_metalfx.h"
#include "header/rm_md5.h"

static rm_avert_t b_verts[RM_BURST_VERTS];
static unsigned short b_idx[RM_BURST_INDICES];

/* a burst of the view that waits for its turn */
typedef struct
{
	const entity_t *e;
	const model_t *m;
	rm_burst_t b;
	int side;            /* RM_BURST_BEHIND or RM_BURST_BEFORE, said at the first turn */
} r_burst_held_t;

static r_burst_held_t b_held[RM_BURST_MAX];
static float b_dist[RM_BURST_MAX];
static int b_order[RM_BURST_MAX];
static int b_n;          /* how many wait */
static int b_hold;       /* 1 from R_BurstView of a view with a burst until its last turn: R_BurstDraw keeps them */
static int b_model;      /* 1 while a burst that could not be drawn is drawn as its model */
static int b_cannot;     /* TASK459: 1 from a fire that could not be drawn until one is drawn (R_BurstTakes) */

static int
R_BurstOn(void)
{
	return r_burst && rm_burst_on(R_BloomLook(), RM_Effect(r_burst));
}

/* whether the fire stands for e where it can be drawn */
static int
R_BurstWants(const entity_t *e)
{
	const model_t *m = e->model;

	return R_BurstOn() && m && (m->type == mod_alias) &&
		rm_burst_takes(e->flags, e->skin != NULL, m->name, m->burst_own);
}

/*
 * Whether the fire stands for e, for the passes that run before the fire's
 * own is open and cannot ask it (the models' places in the passes, the
 * rays' scene, the mirrors' list): not while the last fire that was asked
 * for could not be drawn (b_cannot) and its model was drawn instead. Then
 * the model is in the rays' scene and no fire is in the list, so a mirror
 * shows what the room shows. The fire is asked for again each frame
 * (R_BurstView and R_BurstDraw go by R_BurstWants), and once it is drawn
 * this is as before.
 */
int
R_BurstTakes(const entity_t *e)
{
	return !b_cannot && R_BurstWants(e);
}

/*
 * Asked once for each alias model that is read (rm_model.c), with the
 * file's bytes: 1 for the game's own file of an explosion's model. The
 * name alone is not enough: a mod's model under that name is another
 * picture, which the fire would replace (N2 of the first review).
 */
int
R_BurstFile(const char *name, const void *file, int len)
{
	if (!rm_burst_model(name) || !file || (len <= 0))
	{
		return 0;
	}

	return rm_burst_file(name, len, rm_md5_sum(RM_MD5_SUM, file, len));
}

void
R_BurstView(const rm_view_t *view)
{
	int i, n;

	/* nothing waits from a view whose forward pass was left out, nor for a scaler that did not run */
	b_n = 0;
	b_hold = 0;
	rmb_burst_late_drop();

	if (!R_BurstOn())
	{
		return;
	}

	n = r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;

	for (i = 0; i < n; i++)
	{
		if (R_BurstWants(&r_newrefdef.entities[i]))
		{
			/* the copy of the level's depth, whatever r_particle_soft asked for this view */
			rmb_gbuf_set_soft(1, view->proj[10], view->proj[14]);
			b_hold = 1;
			return;
		}
	}
}

/*
 * TASK461: the face of the level that the straight way from one place to another goes through, by the nodes whose
 * plane the way meets, as the marks walk them (RM_MarkNode): 1 and its normal, towards from; 2 for a face of glass
 * or water, which the level's depth does not hold; 0 for none. The sky is none.
 */
static int
R_BurstFace(const mnode_t *node, const float *from, const float *to, float *normal)
{
	const rm_world_t *w = r_worldmodel->world;

	while (node && (node->contents == CONTENTS_NODE))
	{
		const cplane_t *p = node->plane;
		const float d0 = DotProduct(from, p->normal) - p->dist, d1 = DotProduct(to, p->normal) - p->dist;
		unsigned i;

		if ((d0 > 0.0f) && (d1 > 0.0f))
		{
			node = node->children[0];
			continue;
		}

		if ((d0 < 0.0f) && (d1 < 0.0f))
		{
			node = node->children[1];
			continue;
		}

		for (i = 0; i < node->numsurfaces; i++)
		{
			const unsigned at = (unsigned)node->firstsurface + i;
			const msurface_t *s = (at < (unsigned)r_worldmodel->numsurfaces) ? &r_worldmodel->surfaces[at] : NULL;

			/* the face's corners within the buffer, whatever the map's file said */
			if (!s || !s->texinfo || (s->flags & SURF_DRAWSKY) || (s->texinfo->flags & (SURF_SKY | SURF_NODRAW)) ||
				(s->num_vertices < 3) || (s->first_vertex > w->size.verts) ||
				(s->num_vertices > w->size.verts - s->first_vertex))
			{
				continue;
			}

			if (rm_burst_crossed(from, to, w->verts[s->first_vertex].pos, (long)sizeof(w->verts[0]), (int)s->num_vertices))
			{
				VectorScale(p->normal, (d0 >= d1) ? 1.0f : -1.0f, normal);
				return ((s->flags & SURF_DRAWTURB) || (s->texinfo->flags & (SURF_WARP | SURF_TRANS33 | SURF_TRANS66))) ? 2 : 1;
			}
		}

		{
			const int found = R_BurstFace(node->children[0], from, to, normal);

			if (found)
			{
				return found;
			}
		}

		node = node->children[1];
	}

	return 0;
}

/*
 * TASK461: the light of a bolt's hit that stands in for the game's ball e, frames old in frames of 0.1 s. It lies on
 * the face of the level that the hit's direction goes through at the ball's place, by that face's own normal, since
 * the event's is one of the protocol's 162; where the level has no face there (a door, a lift), on the plane the
 * event names; where the game wrote no direction (a bolt that met something at the muzzle), or the face is glass,
 * which the level's depth does not hold, it faces the eye.
 */
static int
R_BurstHit(const entity_t *e, float frames, rm_burst_t *out)
{
	vec3_t dir, normal, from, to;
	int kind = RM_BURST_HIT_FREE;

	if (rm_burst_hit_dir(e->angles[0], e->angles[1], dir))
	{
		VectorMA(e->origin, 3.0f, dir, from);
		VectorMA(e->origin, -3.0f, dir, to);
		VectorCopy(dir, normal);

		if (!r_worldmodel || !r_worldmodel->world || !r_worldmodel->world->verts ||
			(R_BurstFace(r_worldmodel->nodes, from, to, normal) != 2))
		{
			kind = RM_BURST_HIT_FACE;
		}
	}

	if (kind == RM_BURST_HIT_FREE)
	{
		VectorSubtract(r_origin, e->origin, normal);

		if (DotProduct(normal, normal) < 1.0e-6f)
		{
			VectorSet(normal, 0.0f, 0.0f, 1.0f);
		}
	}

	if (!rm_burst_hit(e->origin, normal, kind, e->skinnum, frames, out))
	{
		return 0;
	}

	/* two hits at one place are two pictures: the tenth of a second the game made the ball in is in the seed, and is one for its life */
	out->seed = rm_burst_seed(e->origin,
			e->angles[1] + 360.0f * (float)((int)floorf((r_newrefdef.time - out->age) * 10.0f + 0.5f) & 1023));
	return 1;
}

/*
 * TASK461: the game's flash (CL_SmokeAndFlash: a monster's muzzle, where a
 * bullet or a shot's pellet hit), a white ball with flat faces for a tenth
 * of a second: a small burst of light that faces the eye, as a bolt's hit
 * with no face has it. Nothing says which way the wall faces there.
 */
static int
R_BurstFlash(const entity_t *e, float frames, rm_burst_t *out)
{
	vec3_t normal;

	VectorSubtract(r_origin, e->origin, normal);

	if (DotProduct(normal, normal) < 1.0e-6f)
	{
		VectorSet(normal, 0.0f, 0.0f, 1.0f);
	}

	if (!rm_burst_flash(e->origin, normal, frames, out))
	{
		return 0;
	}

	/* one picture for its life: the tenth of a second the game made it in */
	out->seed = rm_burst_seed(e->origin,
			360.0f * (float)((int)floorf((r_newrefdef.time - 0.1f * frames) * 10.0f + 0.5f) & 1023));
	return 1;
}

/*
 * The burst that stands for the entity of an explosion's model, by its frame's place in the run of the frames' names;
 * 0 for a model without such a run or with no shape, which is drawn as it is.
 */
static int
R_BurstOf(const entity_t *currententity, const model_t *currentmodel, rm_burst_t *out)
{
	const dmdl_t *hdr = (const dmdl_t *)currentmodel->extradata;
	const daliasframe_t *frame, *oldframe;
	entity_t e;
	vec3_t axis[3];
	rm_burst_t b;
	int index, count;

	e = *currententity;
	rm_alias_frames(&e.frame, &e.oldframe, hdr->num_frames, 1);
	rm_alias_frames(&e.frame, &e.oldframe, hdr->num_frames, 0);
	frame = (const daliasframe_t *)((const byte *)hdr + hdr->ofs_frames + (size_t)e.frame * hdr->framesize);
	oldframe = (const daliasframe_t *)((const byte *)hdr + hdr->ofs_frames + (size_t)e.oldframe * hdr->framesize);

	if (!r_lerpmodels->value)
	{
		e.backlerp = 0;
	}

	/* the frame's place in its run of names: the burst's age; a model without such a run is drawn as it is */
	if (!rm_burst_run((const unsigned char *)hdr + hdr->ofs_frames + offsetof(daliasframe_t, name), hdr->framesize,
			hdr->num_frames, e.frame, &index, &count))
	{
		return 0;
	}

	if (rm_burst_model(currentmodel->name) == RM_BURST_FLASH)
	{
		return R_BurstFlash(&e, (float)index - e.backlerp, out);
	}

	if (rm_burst_model(currentmodel->name) == RM_BURST_HIT)
	{
		return R_BurstHit(&e, (float)index - e.backlerp, out);
	}

	/* the model's forward, left and up (R_RotateForEntity) */
	AngleVectors(e.angles, axis[0], axis[1], axis[2]);
	VectorInverse(axis[1]);

	if (!rm_burst_shape(frame->scale, frame->translate, oldframe->scale, oldframe->translate, e.backlerp, e.origin,
			(const float (*)[3])axis, (float)index - e.backlerp, (float)(count - 1), &b))
	{
		return 0;
	}

	b.seed = rm_burst_seed(e.origin, e.angles[1]);
	*out = b;
	return 1;
}

/*
 * TASK459: what the water's pass, which walks a mirrored ray, is told of the view fd before it runs (RM_RT_Hits): whether
 * r_rt_mirror_models is on (models), and the view's bursts, the first RM_BURST_MIRRORED of its entities that the fire
 * stands for, each as the fire's pass takes it but from the world's origin, so that a ray from any place finds it
 * (rm_mirror_fire). With r_burst off, none. The fire's pass is not open yet, so whether it can draw cannot be asked
 * (rmb_burst_ready); R_BurstTakes says no while the last fire could not be drawn, and then the list is empty.
 */
void
R_BurstMirror(const refdef_t *fd, int models)
{
	static const float none[3] = {0.0f, 0.0f, 0.0f};
	rm_mirror_u_t l;
	int i;

	memset(&l, 0, sizeof(l));
	l.models = models ? 1u : 0u;

	if (fd && R_BurstOn())
	{
		/* R_LightPoint reads the view's lights and styles, which the view's own setup takes from fd after this */
		const refdef_t keep = r_newrefdef;

		r_newrefdef = *fd;

		for (i = 0; (i < fd->num_entities) && (l.n < RM_BURST_MIRRORED); i++)
		{
			entity_t e = fd->entities[i];
			vec3_t light, centre;
			rm_burst_t b;

			/* the light of a bolt's hit (TASK461) is in no mirror */
			if (!R_BurstTakes(&e) || !R_BurstOf(&e, e.model, &b) || b.hit)
			{
				continue;
			}

			/* the light a white model would have there, for the smoke */
			VectorCopy(b.centre, centre);
			R_LightPoint(&e, centre, light);
			rm_burst_uniform(&b, none, none, light, 1.0f, &l.u[l.n++]);
		}

		r_newrefdef = keep;
	}

	rmb_rtw_mirror(&l);
}

/*
 * The fire and the depth of its opaque part for b, which stands in for e;
 * 0 where the fire cannot be drawn. late (rm_burst_when's RM_BURST_LATE):
 * the fire is handed on to be drawn after the scaler and nothing is drawn
 * here; where that cannot be, it is drawn here as ever.
 */
static int
R_BurstPaint(const rm_burst_t *b, const entity_t *from, const rm_view_t *view, int late)
{
	entity_t e = *from;
	vec3_t light, centre;
	float blend[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	rm_burst_u_t u;
	rmb_alias_draw_t d;
	int nv, ni;

	nv = rm_burst_box(b, r_origin, b_verts, b_idx, &ni);

	if (nv <= 0)
	{
		return 1;
	}

	/* the light a white model would have there, for the smoke (TASK428's rule for smoke) */
	VectorCopy(b->centre, centre);
	R_LightPoint(&e, centre, light);
	rm_burst_uniform(b, r_origin, vpn, light, 1.0f, &u);
	u.a = view->proj[10];
	u.b = view->proj[14];

	if (late)
	{
		const float vp[4] = { (float)view->vp.x, (float)view->vp.y, (float)view->vp.w, (float)view->vp.h };

		/* R_PolyBlend's, which is laid over the view after this turn and so is under a fire that is drawn later */
		(void)rm_polyblend(r_newrefdef.blend, rm_sw_gamma, gl_polyblend->value, blend);

		if (rmb_burst_late_keep(&u, b_verts, b_idx, ni, view->mvp, vp, blend))
		{
			return 1;
		}
	}

	rmb_burst_set(&u);

	memset(&d, 0, sizeof(d));
	d.blend = 1;
	d.cull = RMB_CULL_NONE;
	d.znear = d.zfar = RM_BURST_DEPTH;
	d.burst = RM_BURST_DRAW_FIRE;

	/* where the fire cannot be drawn the model is: never nothing */
	if (!rmb_draw_alias(b_verts, (unsigned)nv, b_idx, (unsigned long)ni, &d, view->mvp, &view->vp))
	{
		b_cannot = 1;
		return 0;
	}

	b_cannot = 0;

	/* the light of a bolt's hit (TASK461) hides nothing: no depth */
	if (b->hit)
	{
		return 1;
	}

	/* then the depth of its opaque part, so that a spark behind it is hidden as the model hid it; without it the fire stands */
	d.blend = 0;
	d.depth_write = 1;
	d.burst = RM_BURST_DRAW_DEPTH;
	(void)rmb_draw_alias(b_verts, (unsigned)nv, b_idx, (unsigned long)ni, &d, view->mvp, &view->vp);
	return 1;
}

int
R_BurstDraw(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view)
{
	rm_burst_t b;

	if (b_model || !R_BurstWants(currententity))
	{
		return 0;
	}

	if (!rmb_burst_ready())
	{
		b_cannot = 1;
		return 0;
	}

	if (!R_BurstOf(currententity, currentmodel, &b))
	{
		return 0;
	}

	/* in the forward pass of its view it waits for its turn (R_BurstFlush); one more than the list holds is drawn here */
	if (b_hold && (b_n < RM_BURST_MAX))
	{
		r_burst_held_t *h = &b_held[b_n];
		vec3_t away;

		h->e = currententity;
		h->m = currentmodel;
		h->b = b;
		h->side = RM_BURST_BEHIND;
		VectorSubtract(b.centre, r_origin, away);
		b_dist[b_n++] = DotProduct(away, away);
		return 1;
	}

	return R_BurstPaint(&b, currententity, view, 0);
}

/*
 * How many of the view's see-through faces the straight way from one place
 * to another goes through, by each face's flat polygon as the world's
 * buffers hold it (rm_burst_crossed over R_AlphaSurfaceAfter's faces).
 */
static int
R_BurstCrossed(const float *from, const float *to)
{
	const rm_world_t *w = r_worldmodel ? r_worldmodel->world : NULL;
	long left = r_worldmodel ? r_worldmodel->numsurfaces : 0;
	const msurface_t *s;
	int n = 0;

	if (!w || !w->verts)
	{
		return 0;
	}

	for (s = R_AlphaSurfaceAfter(NULL); s && (left > 0); s = R_AlphaSurfaceAfter(s), left--)
	{
		/* the face's corners within the buffer, whatever the map's file said */
		if ((s->num_vertices < 3) || (s->first_vertex > w->size.verts) || (s->num_vertices > w->size.verts - s->first_vertex))
		{
			continue;
		}

		n += rm_burst_crossed(from, to, w->verts[s->first_vertex].pos, (long)sizeof(w->verts[0]), (int)s->num_vertices);
	}

	return n;
}

/*
 * The turn of the view's bursts that wait: side RM_BURST_BEHIND, called
 * after the forward pass's entities and before its see-through faces, says
 * each burst's side by those faces (R_BurstCrossed, the way from
 * the eye to its middle) and draws the ones behind a face; side
 * RM_BURST_BEFORE, called after those faces, draws the others and ends
 * the wait. Each turn from far to near (rm_burst_order). A burst whose
 * fire cannot be drawn is drawn as its model, in its turn. Under
 * MetalFX's denoiser the second turn draws nothing into the view: its
 * bursts are handed on, in the same order, for after the scaler
 * (rm_burst_when, rmb_burst_fx_late).
 */
void
R_BurstFlush(const rm_view_t *view, int side)
{
	/* TASK457: MetalFX's denoiser scales this view, as rmb_dust_fx_draw asks it for TASK443's specks */
	const int denoised = rmb_fx_ready() && (rmb_fx_held() == RM_FX_DENOISED);
	int i, n;

	if (!b_hold)
	{
		return;
	}

	if (side == RM_BURST_BEHIND)
	{
		for (i = 0; i < b_n; i++)
		{
			b_held[i].side = rm_burst_side(R_BurstCrossed(r_origin, b_held[i].b.centre));
		}
	}

	n = rm_burst_order(b_dist, b_n, b_order);

	for (i = 0; i < n; i++)
	{
		const r_burst_held_t *h = &b_held[b_order[i]];

		if (h->side != side)
		{
			continue;
		}

		rmb_gbuf_set_forward(rm_gb_fwd_entity(h->e->flags));   /* the region view's mark, as at its place in the list */

		if (!R_BurstPaint(&h->b, h->e, view, rm_burst_when(h->side, denoised) == RM_BURST_LATE))
		{
			b_model = 1;
			(void)R_DrawAliasModel(h->e, h->m, view, !(h->e->flags & RF_TRANSLUCENT));
			b_model = 0;
		}
	}

	if (side != RM_BURST_BEHIND)
	{
		b_n = 0;
		b_hold = 0;
	}
}

void
R_BurstShutdown(void)
{
	b_cannot = 0;
	rmb_burst_close();
}
