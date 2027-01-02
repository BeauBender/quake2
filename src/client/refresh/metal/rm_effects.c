/*
 * Copyright (C) 1997-2001 Id Software, Inc.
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
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * =======================================================================
 *
 * Sprites, beams and null models, from gl1_main.c (docs/plans/
 * ref-metal-native.md, sections 2 and 4; as built, section 23):
 * R_DrawSpriteModel, R_DrawBeam and R_DrawNullModel. The arithmetic is
 * rm_pure.c's, host-tested against gl1's lines (the sprite's frame,
 * alpha and corners, the beam's strip and colour, the null model's
 * fans); each draw is one region of the frame ring with the alias
 * vertices (rmb_draw_alias), drawn with the state gl1 sets: a sprite
 * GL_MODULATE with alpha 1 alpha-tested, else blended; a beam untextured
 * and blended without depth writes; a null model untextured in R_LightPoint's
 * colour. Each works on a copy of the entity, whose floats are checked
 * first (rm_entity_floats_ok).
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtdirscene.h"
#include "common/mtl_matrix.h"
#include "common/mtl_bloom_math.h"
#include "common/mtl_shader_math.h"

/* one draw's vertices and indices: the beam is the largest (a strip of RM_BEAM_VERTS) */
static rm_avert_t e_verts[RM_BEAM_VERTS];
static unsigned short e_idx[3 * (RM_BEAM_VERTS - 2)];

/*
 * r_particle_soft (TASK428, docs/runbook/TASK428.md), 0 by default: in
 * the looks Enhanced and Ray traced, blended sprites (an explosion's)
 * fade where they meet the level, and the particles of smoke, dust and
 * blood take the light of their place (rm_particle_lit's rule). The
 * point-sized particles themselves do not fade at the level. Read through
 * RM_Effect, so the tuning harness's B side can set it. Off, and in Stock
 * and Retro, nothing below runs and every draw is the stock one.
 */
static rm_plight_t p_light;

static int
R_SoftOn(void)
{
	return r_particle_soft && rm_soft_on(R_BloomLook(), RM_Effect(r_particle_soft));
}

void
R_SoftView(const rm_view_t *view)
{
	int want = 0, i, n;

	if (!R_SoftOn())
	{
		return;   /* the back end's view began with none wanted */
	}

	/* the depth is copied only for a view that has something to fade: a blended sprite */
	n = r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;

	for (i = 0; !want && (i < n); i++)
	{
		const entity_t *e = &r_newrefdef.entities[i];

		want = (e->flags & RF_TRANSLUCENT) && e->model && (((const model_t *)e->model)->type == mod_sprite);
	}

	rmb_gbuf_set_soft(want, view->proj[10], view->proj[14]);
}

/* gl1's GL_CULL_FACE with glCullFace(GL_FRONT) when r_cull is set (R_SetupGL) */
static int
R_EffectCull(const rm_view_t *view)
{
	return view->cull ? RMB_CULL_FRONT : RMB_CULL_NONE;
}

/* from gl1_main.c */
int
R_DrawSpriteModel(const entity_t *currententity, const model_t *currentmodel, const rm_view_t *view, int depth_write)
{
	static const float tex[4][2] = {
		{ 0, 1 },
		{ 0, 0 },
		{ 1, 0 },
		{ 1, 1 }
	};
	const dsprite_t *psprite = (const dsprite_t *)currentmodel->extradata;
	const dsprframe_t *frame;
	const image_t *skin;
	entity_t e = *currententity;
	float point[4][3], alpha;
	rmb_alias_draw_t d;
	int f, i, ni, blend, atest;

	if (!psprite || !rm_entity_floats_ok(e.origin, e.oldorigin, e.angles, e.backlerp, e.alpha))
	{
		return 0;
	}

	/* don't even bother culling, because it's just a single polygon without a surface cache */
	f = rm_sprite_frame(e.frame, psprite->numframes);

	if (f < 0)
	{
		return 0;
	}

	frame = &psprite->frames[f];

	/* normal sprite */
	alpha = rm_sprite_alpha(e.flags, e.alpha, &blend, &atest);

	skin = currentmodel->skins[f];

	if (!skin || (skin->texnum <= 0))
	{
		skin = r_notexture; /* fallback... */
	}

	if (!rm_sprite_quad(e.origin, frame->width, frame->height, frame->origin_x, frame->origin_y, vup, vright, point))
	{
		return 0;
	}

	memset(e_verts, 0, 4 * sizeof(e_verts[0]));

	/* glColor4f(1, 1, 1, alpha), GL_MODULATE */
	for (i = 0; i < 4; i++)
	{
		memcpy(e_verts[i].pos, point[i], sizeof(point[i]));
		e_verts[i].pos[3] = 1;
		e_verts[i].uv[0] = tex[i][0];
		e_verts[i].uv[1] = tex[i][1];
		e_verts[i].color[0] = e_verts[i].color[1] = e_verts[i].color[2] = 1;
		e_verts[i].color[3] = alpha;
	}

	/* glDrawArrays(GL_TRIANGLE_FAN, 0, 4) */
	ni = rm_prim_indices(0, 4, 0, e_idx, (int)(sizeof(e_idx) / sizeof(e_idx[0])));

	memset(&d, 0, sizeof(d));
	d.tex = skin->texnum;
	d.smp = skin->sampler;
	d.blend = blend;
	d.atest = atest;
	/* TASK428: a blended sprite (an explosion's, the BFG's) fades where it meets the level */
	d.soft = (blend && R_SoftOn()) ? rm_sprite_soft((float)frame->width, (float)frame->height) : 0.0f;
	d.depth_write = depth_write;
	d.cull = R_EffectCull(view);
	d.zfar = 1;

	return rmb_draw_alias(e_verts, 4, e_idx, (unsigned long)ni, &d, view->mvp, &view->vp);
}

/*
 * from gl1_main.c: a beam whose direction has no length is not drawn and
 * leaves the depth writes as they were; any other ends with gl1's
 * glDepthMask(GL_TRUE) (*drawn set), whether or not its draw is refused
 */
int
R_DrawBeam(const entity_t *currententity, const rm_view_t *view, int *drawn)
{
	entity_t e = *currententity;
	float vtx[RM_BEAM_VERTS][3], rgba[4];
	rmb_alias_draw_t d;
	int i, ni, r;

	*drawn = 0;

	if (!rm_entity_floats_ok(e.origin, e.oldorigin, e.angles, e.backlerp, e.alpha))
	{
		return 0;
	}

	r = rm_beam_points(e.origin, e.oldorigin, e.frame, vtx);

	if (r == 0)
	{
		return 1;
	}

	*drawn = 1;

	if (r < 0)
	{
		return 0;
	}

	rm_beam_color(d_8to24table, gammatable, e.skinnum, e.alpha, rgba);
	memset(e_verts, 0, sizeof(e_verts));

	for (i = 0; i < RM_BEAM_VERTS; i++)
	{
		memcpy(e_verts[i].pos, vtx[i], sizeof(vtx[i]));
		e_verts[i].pos[3] = 1;
		memcpy(e_verts[i].color, rgba, sizeof(rgba));
	}

	/* glDrawArrays(GL_TRIANGLE_STRIP, 0, NUM_BEAM_SEGS * 4) */
	ni = rm_prim_indices(1, RM_BEAM_VERTS, 0, e_idx, (int)(sizeof(e_idx) / sizeof(e_idx[0])));

	/* GL_TEXTURE_2D off, GL_BLEND on, glDepthMask(GL_FALSE) */
	memset(&d, 0, sizeof(d));
	d.blend = 1;
	d.cull = R_EffectCull(view);
	d.zfar = 1;

	return rmb_draw_alias(e_verts, RM_BEAM_VERTS, e_idx, (unsigned long)ni, &d, view->mvp, &view->vp);
}

/* from gl1_main.c */
int
R_DrawNullModel(const entity_t *currententity, const rm_view_t *view, int depth_write)
{
	entity_t e = *currententity;
	vec3_t shadelight;
	float vtx[RM_NULL_VERTS][3], mv[16], mvp[16];
	rmb_alias_draw_t d;
	int i, ni;

	if (!rm_entity_floats_ok(e.origin, e.oldorigin, e.angles, e.backlerp, e.alpha))
	{
		return 0;
	}

	if (e.flags & RF_FULLBRIGHT)
	{
		shadelight[0] = shadelight[1] = shadelight[2] = 1.0F;
	}
	else
	{
		R_LightPoint(&e, e.origin, shadelight);
	}

	/* R_RotateForEntity, as gl1 calls it here (the angles unturned) */
	rm_entity_matrix(mv, view->world, e.origin, e.angles);
	mtl_mat_mul(mvp, view->proj, mv);

	/* GL_TEXTURE_2D off, glColor4f(shadelight[0], shadelight[1], shadelight[2], 1) */
	rm_null_model(vtx);
	memset(e_verts, 0, RM_NULL_VERTS * sizeof(e_verts[0]));

	for (i = 0; i < RM_NULL_VERTS; i++)
	{
		memcpy(e_verts[i].pos, vtx[i], sizeof(vtx[i]));
		e_verts[i].pos[3] = 1;
		e_verts[i].color[0] = shadelight[0];
		e_verts[i].color[1] = shadelight[1];
		e_verts[i].color[2] = shadelight[2];
		e_verts[i].color[3] = 1;
	}

	/* two glDrawArrays(GL_TRIANGLE_FAN, 0, 6), in order, in one draw */
	ni = rm_prim_indices(0, 6, 0, e_idx, (int)(sizeof(e_idx) / sizeof(e_idx[0])));
	ni += rm_prim_indices(0, 6, 6, e_idx + ni, (int)(sizeof(e_idx) / sizeof(e_idx[0])) - ni);

	memset(&d, 0, sizeof(d));
	d.depth_write = depth_write;
	d.cull = R_EffectCull(view);
	d.zfar = 1;

	return rmb_draw_alias(e_verts, RM_NULL_VERTS, e_idx, (unsigned long)ni, &d, mvp, &view->vp);
}

/*
 * The particles (N9), from gl1_main.c: R_DrawParticles draws gl1's
 * GL_POINTS as the shim does, CPU-made quads (rm_point_quads) with GL's
 * size, snapping and smooth coverage; with gl1_pointparameters 0 at
 * start-up R_DrawParticles2 draws a textured triangle per particle with
 * r_particletexture. Both blend without depth writes.
 */

/* gl1's point state (glPointSize, glPointParameterf, GL_POINT_SMOOTH) and gl_config.pointparameters */
static rm_points_t r_points;
static qboolean r_pointparameters;
/* gl1_particle_max_size as the start-up set it: the cap's base, gl1 never reads the cvar again */
static float r_point_max_base;
static unsigned long particle_skips;

/* the view's particles taken (position and colour), and their quads or triangles */
static rm_avert_t p_in[RM_MAX_PARTICLES];
static rm_avert_t p_verts[4 * RM_MAX_PARTICLES];
static unsigned short p_idx[6 * RM_MAX_PARTICLES];

/* from gl1_main.c, R_Init (the extension is the shim's), and gl1_misc.c, R_SetDefaultState */
void
R_InitParticles(void)
{
	rm_point_state_init(&r_points);
	r_pointparameters = gl1_pointparameters->value != 0;

	if (r_pointparameters)
	{
		rm_point_set_range(&r_points, gl1_particle_min_size->value, gl1_particle_max_size->value);
		r_points.att[0] = gl1_particle_att_a->value;
		r_points.att[1] = gl1_particle_att_b->value;
		r_points.att[2] = gl1_particle_att_c->value;
		r_points.smooth = !gl1_particle_square->value;
		r_point_max_base = r_points.max;
	}
}

/* from gl1_main.c, RI_BeginFrame: gl1_particle_square changed */
void
R_ParticleSquare(void)
{
	if (r_pointparameters)
	{
		r_points.smooth = !gl1_particle_square->value;
	}
	else
	{
		/* particles aren't drawn as GL_POINTS, but as textured triangles */
		R_InitParticleTexture();
	}
}

void
RM_ParticleSkips(rmb_stats_t *s)
{
	s->particle_skips = particle_skips;
}

/* gl1's points: the quads of n points of p_in, untextured, in clip coordinates (drawn with the identity) */
static int
R_DrawPoints(const rm_view_t *view, int n)
{
	rmb_alias_draw_t d;
	rm_points_t pts;
	float identity[16];
	int tw = 0, th = 0;
	long q;

	/* assume the particle size looks good with window height 480px and scale according to real resolution */
	rm_point_set_size(&r_points, gl1_particle_size->value * (float)r_newrefdef.height / 480.0f);

	/* metal_particle_cap 1: the largest size scales by the same factor (0: gl1's, the start-up value) */
	rm_point_set_range(&r_points, r_points.min,
			rm_particle_cap(r_point_max_base, (float)r_newrefdef.height, metal_particle_cap->value == 1.0f ? 1 : 0));

	/*
	 * The sizes above are in frame pixels: a G-buffer or motion view drawn
	 * below the frame's size (r_rt_gbuffer_scale, TASK54) takes them in its
	 * own, so a particle covers as much of the view as at the frame's size
	 * once the view is stretched. Elsewhere the scale is 1 and pts is r_points.
	 */
	pts = r_points;
	rm_gb_point_scale(&pts, RM_GB_PixelScale());

	/* R_SetupGL's glViewport, GL's bottom-left origin in the target the view is drawn into, which the quads are snapped in */
	RM_GB_TargetSize(&tw, &th);
	pts.vx = view->vp.x;
	pts.vy = th - view->vp.y - view->vp.h;
	pts.vw = view->vp.w;
	pts.vh = view->vp.h;

	q = rm_point_quads(&pts, view->world, view->mvp, p_in, n, p_verts, 4 * RM_MAX_PARTICLES,
			p_idx, 6 * RM_MAX_PARTICLES);

	if (q <= 0)
	{
		return q == 0;  /* every point outside the clip volume: nothing to draw */
	}

	rm_point_fade(p_verts, q, RM_Effect(r_particle_fade));
	memset(&d, 0, sizeof(d));
	d.point = 1;
	d.blend = 1;
	d.cull = RMB_CULL_NONE;  /* GL culls polygons only */
	d.zfar = 1;
	mtl_mat_identity(identity);

	return rmb_draw_alias(p_verts, (unsigned)(4 * q), p_idx, (unsigned long)(6 * q), &d, identity, &view->vp);
}

/* from gl1_main.c: the textured triangles of n particles of p_in (gl1_pointparameters 0) */
static int
R_DrawParticles2(const rm_view_t *view, int n)
{
	float vtx[3][3], tex[3][2];
	rmb_alias_draw_t d;
	int i, j, k = 0;

	if (!r_particletexture)
	{
		particle_skips += n;
		return 0;
	}

	rm_particle_tex(tex);

	/* n is rm_particle_count's, at most the ring: the bound is restated for the arrays */
	for (i = 0; (i < n) && (i < RM_MAX_PARTICLES); i++)
	{
		if (!rm_particle_tri(p_in[i].pos, r_origin, vpn, vup, vright, vtx))
		{
			particle_skips++;
			continue;
		}

		for (j = 0; j < 3; j++)
		{
			rm_avert_t *v = &p_verts[3 * k + j];

			memset(v, 0, sizeof(*v));
			memcpy(v->pos, vtx[j], sizeof(vtx[j]));
			v->pos[3] = 1;
			v->uv[0] = tex[j][0];
			v->uv[1] = tex[j][1];
			memcpy(v->color, p_in[i].color, sizeof(v->color));
			p_idx[3 * k + j] = (unsigned short)(3 * k + j);
		}

		k++;
	}

	if (!k)
	{
		return 1;
	}

	/* R_Bind(r_particletexture->texnum), glDepthMask(GL_FALSE), GL_BLEND, GL_MODULATE */
	memset(&d, 0, sizeof(d));
	d.tex = r_particletexture->texnum;
	d.smp = r_particletexture->sampler;
	d.blend = 1;
	d.cull = R_EffectCull(view);
	d.zfar = 1;

	return rmb_draw_alias(p_verts, (unsigned)(3 * k), p_idx, (unsigned long)(3 * k), &d, view->mvp, &view->vp);
}

/*
 * TASK428: the light of a particle's place. In the Ray traced look the world
 * and the models are lifted or lowered by the view's brightness (TASK433,
 * RM_RTDir_Bright), and so is this light, held as theirs is: by its
 * strongest channel, its colour kept. bright 0, every other view, is the
 * stock light as it comes.
 */
static void
R_ParticleLight(const vec3_t origin, float bright, float *light)
{
	mtl_rgba_t c;

	R_LightPointAt(origin, light);

	if (bright > 0)
	{
		c.r = light[0] * bright;
		c.g = light[1] * bright;
		c.b = light[2] * bright;
		c.a = 1.0f;
		c = mtl_light_hold(c, 1.0f);
		light[0] = c.r;
		light[1] = c.g;
		light[2] = c.b;
	}
}

/*
 * from gl1_main.c: each particle the client sends is read once, into a
 * copy that is checked (rm_particle_ok) and drawn; one past the ring or
 * with a field out of its bound is counted and not drawn
 */
static int
R_DrawParticlesOf(const rm_view_t *view, int glow)
{
	const particle_t *in = r_newrefdef.particles;
	long refused;
	int n, i, k = 0;
	/* TASK428: smoke, dust and blood take the light of their place; not without a world's light (as R_LightPoint) or under r_fullbright */
	const int lit = R_SoftOn() && !r_fullbright->value && r_worldmodel && !(r_newrefdef.rdflags & RDF_NOWORLDMODEL);
	const float bright = lit ? RM_RTDir_Bright() : 0.0f;   /* this frame's: the view is handed over before its raster, and this is drawn after */

	n = rm_particle_count(r_newrefdef.num_particles, &refused);
	particle_skips = (unsigned long)refused;

	if (n <= 0) /* avoiding VLA with no size and vertexes built on it */
	{
		return 1;
	}

	if (!in)
	{
		particle_skips += n;
		return 0;
	}

	if (lit)
	{
		rm_plight_begin(&p_light);
	}

	/* n is 0 to the ring (rm_particle_count): the bound is restated for the arrays */
	for (i = 0; (i < n) && (i < RM_MAX_PARTICLES); i++)
	{
		particle_t p = in[i];

		if (!rm_particle_ok(p.origin, p.color, p.alpha))
		{
			particle_skips++;
			continue;
		}

		memset(&p_in[k], 0, sizeof(p_in[k]));
		memcpy(p_in[k].pos, p.origin, sizeof(p.origin));
		p_in[k].pos[3] = 1;
		rm_particle_color(d_8to24table, gammatable, p.color, p.alpha, p_in[k].color);

		/* TASK425: among the sources, one that gives no light takes of what is behind it */
		if (glow && !mtl_glow_particle(p.color))
		{
			p_in[k].color[0] = p_in[k].color[1] = p_in[k].color[2] = 0.0f;
			p_in[k].color[3] = mtl_bloom_cover(p_in[k].color[3]);
		}
		else if (lit && rm_particle_lit(p.color))
		{
			int fresh = 0;
			float *light = rm_plight_cell(&p_light, p.origin, &fresh);

			if (fresh)
			{
				R_ParticleLight(p.origin, bright, light);
			}

			rm_particle_light(p_in[k].color, light);
		}

		k++;
	}

	if (!k)
	{
		return 1;
	}

	return r_pointparameters ? R_DrawPoints(view, k) : R_DrawParticles2(view, k);
}

int
R_DrawParticles(const rm_view_t *view)
{
	return R_DrawParticlesOf(view, 0);
}

int
R_GlowParticles(const rm_view_t *view)
{
	const unsigned long skips = particle_skips;   /* the view's own: metal_stats counts each particle once */
	const int ok = R_DrawParticlesOf(view, 1);

	particle_skips = skips;
	return ok;
}

int
R_GlowParticlesAny(void)
{
	const particle_t *in = r_newrefdef.particles;
	long refused;
	const int n = rm_particle_count(r_newrefdef.num_particles, &refused);
	int i;

	for (i = 0; in && (i < n) && (i < RM_MAX_PARTICLES); i++)
	{
		if (mtl_glow_particle(in[i].color))
		{
			return 1;
		}
	}

	return 0;
}

/* ---- what gives light, for the bloom (TASK425) ------------------------------------------ */

static int glow_ready;   /* the depth of this view is kept and a source is in it */

/*
 * What an entity is to the bloom: a source, a cover (translucent and no
 * source: smoke, glass, a shell), which takes of the light behind it what it
 * hides, or nothing (opaque, its depth hides what is behind it). A brush
 * entity is a source for its own light surfaces alone (R_GlowBrushes).
 */
static int
R_GlowEntity(const entity_t *e)
{
	const model_t *m = e->model;
	const int cover = (e->flags & RF_TRANSLUCENT) ? MTL_GLOW_COVER : MTL_GLOW_NONE;
	int i;

	if (m && (m->type == mod_brush) && !(e->flags & RF_BEAM))
	{
		/* the range is inside the world's surfaces (Mod_CheckNodes), as R_DrawInlineBModel has it */
		for (i = 0; !cover && (i < m->nummodelsurfaces); i++)
		{
			if (mtl_glow_surface(r_worldmodel->surfaces[m->firstmodelsurface + i].texinfo->flags) ||
				RM_Screens_Glows(R_TextureAnimation(e, r_worldmodel->surfaces[m->firstmodelsurface + i].texinfo)))   /* TASK449: a screen's display */
			{
				return MTL_GLOW_SOURCE;
			}
		}

		return cover;
	}

	return ((m || (e->flags & RF_BEAM)) && mtl_glow_entity(e->flags, m && (m->type == mod_sprite), m ? m->name : NULL)) ?
			MTL_GLOW_SOURCE : cover;
}

static int
R_GlowEntities(void)
{
	return r_drawentities->value ? rm_entity_count(r_newrefdef.num_entities) : 0;
}

/*
 * With what is opaque in the view drawn and its pass open: where the bloom
 * is on and a source is in the view, its depth is kept as it is now, since
 * glass and water write theirs over it and hide nothing whole. A view with
 * no source has no more passes than without the bloom, and no halo.
 */
void
R_GlowKeep(void)
{
	const int n = R_GlowEntities();
	int i, any;

	glow_ready = 0;

	if (!(R_BloomStrength(&r_newrefdef) > 0.0f))
	{
		return;
	}

	any = R_GlowWorldAny() || R_GlowParticlesAny();

	for (i = 0; !any && (i < n); i++)
	{
		any = R_GlowEntity(&r_newrefdef.entities[i]) == MTL_GLOW_SOURCE;
	}

	glow_ready = any && rmb_glow_keep();
}

/*
 * With every draw of the view made and its pass still open, what gives
 * light in it is drawn once more into a picture of its own, on black and
 * against the depth R_GlowKeep kept: the light surfaces of the world and of
 * the brush entities, the sky, the entities that burn and the particles.
 * What is translucent and gives none is drawn there too, in its place in the
 * view's order and black, so each source is left in the measure that it is
 * still seen. The blobs of gl1_flashblend add light and hide nothing: they
 * are left out. It is all that the bloom reads (R_Bloom).
 */
void
R_DrawGlow(const rm_view_t *view)
{
	const int n = R_GlowEntities(), ready = glow_ready;
	int i, pass, depth_write;

	glow_ready = 0;

	if (!ready || !rmb_glow_begin(&view->vp, RM_GB_JitterOut()))
	{
		return;
	}

	R_GlowWorld(view);
	R_GlowBrushes(1);
	R_AliasPassMode(RM_ALIAS_GLOW);

	/* the opaque ones first, then the translucent ones, with the depth writes that the view had (R_DrawEntitiesOnList) */
	for (pass = 0; pass < 2; pass++)
	{
		depth_write = 0;

		for (i = 0; i < n; i++)
		{
			const entity_t *e = &r_newrefdef.entities[i];
			const int kind = R_GlowEntity(e);

			if ((((e->flags & RF_TRANSLUCENT) != 0) == pass) && (kind != MTL_GLOW_NONE))
			{
				depth_write = pass ? depth_write : 1;
				rmb_glow_cover(kind == MTL_GLOW_COVER);
				R_DrawEntity(e, &depth_write);
			}
		}
	}

	rmb_glow_cover(0);
	R_AliasPassMode(RM_ALIAS_ALL);
	R_GlowBrushes(0);
	R_GlowParticles(view);
	rmb_glow_cover(1);
	R_GlowAlphaSurfaces(view);
	R_PolyBlend();
	rmb_glow_end();
}
