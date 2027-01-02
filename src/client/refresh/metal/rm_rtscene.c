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
 * The ray-tracing scene of ref_metal, RT1 (TASK53;
 * docs/plans/metal-raytracing-design.md, section 1): the r_rt_* cvars,
 * the map's structures from the retained world buffers at map load, each
 * alias model's frames and triangle list on its first visible frame, and
 * per frame the instance list of the refdef with the lerp factors of its
 * alias instances, handed to the back end (rmb_rt.m) before the 3D pass.
 * The decisions are rm_rt.c's (host-tested); this file walks the
 * renderer's models and entities. Nothing reads the structures yet, and
 * nothing here runs while rm_rt_wanted says no.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtscene.h"
#include "header/rm_md5draw.h"
#include "header/rm_rtshadow.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_rtsunscene.h"
#include "header/rm_rtwaterscene.h"
#include "header/rm_rtfx.h"
#include "header/rm_rtdir.h"
#include "header/rm_rtdirscene.h"
#include "header/rm_rtmodel.h"
#include "header/rm_rttemporal.h"
#include "header/rm_rthit.h"
#include "common/mtl_mood_math.h"   /* TASK446: a model's light with the mood */
#include "header/rm_rtbody.h"
#include "header/rm_burst.h"    /* TASK459: rmb_rtdir_relit */

#define RT_MAX_AMODELS 512   /* rm_model.c's MAX_MOD_KNOWN */
#define RT_TIMES 8192        /* the frames whose GPU times the summary spreads */

_Static_assert(sizeof(dtriangle_t) == 6 * sizeof(short), "an MD2 triangle is 6 shorts, index_xyz first");
_Static_assert(offsetof(daliasframe_t, verts) == RM_MD2_FRAME_HEADER, "a frame's vertices follow its 40-byte header");

static cvar_t *r_rt_stats;
static cvar_t *r_rt_gunshadow;
static cvar_t *r_rt_body;       /* TASK448: the player's own body in the scene: 1 for the mirrors, 2 for its shadow too */
static int rt_body_tail;        /* the entities RM_RT_BodyTake took off the end of this frame's list */
static cvar_t *r_rt_stage;      /* 1 asks for the render stage (development; default 0), read by RM_RT_StageAsked alone (FIX364) */
static cvar_t *r_rt_mirror_models;   /* TASK442: polished metal and water show the models a ray meets (RM_RT_Hits) */

static int rt_device;           /* rmb_caps_t.raytracing */
static int rt_opened;           /* rmb_rt_open succeeded */
static int rt_told;             /* the no-ray-tracing line was printed */
static int rt_refused;          /* rmb_rt_open failed in this context: not tried again */
static int rt_scene_ready;      /* this frame's instance structure was built (RT3 traces it) */

/* the map the structures were built from (or refused for: rt_map_ok 0) */
static const model_t *rt_world_mod;
static const rm_world_t *rt_world;
static int rt_map_ok;
static char rt_map[MAX_QPATH];
static unsigned char rt_inline_ok[MAX_MAP_MODELS];

/* the alias models the back end holds: mid, or -1 for a model refused */
typedef struct
{
	const model_t *mod;
	int mid;
	int skin;   /* its MD5's triangles (TASK270): 0 before the first instance, -1 refused */
} rt_amodel_t;

static rt_amodel_t rt_amodels[RT_MAX_AMODELS];

/* the frames since the map's structures were built, for the summary */
static double rt_alias_ms[RT_TIMES], rt_ias_ms[RT_TIMES];
static unsigned long rt_ntimes, rt_frames, rt_busy_aliases, rt_busy_tris;

/*
 * TASK126 slice 6: each scaled effect's upsample (RM_RT_UP_*): its last
 * traced size and its totals since the map's structures were built
 */
static rm_rtt_up_t rt_up[RM_RT_UP_N];
static const char *const rt_up_name[RM_RT_UP_N] = { "shadows", "sun", "ao", "water" };

/*
 * the totals start again with the frames' (the traced sizes are kept);
 * the frames still in flight for the map before are not this map's
 * (review round 1, N2: each back end hands them over at this map's
 * first frame, after RM_RT_BuildMap)
 */
static void
RM_RT_UpMap(void)
{
	unsigned long from = rmb_frame_next();
	int k;

	for (k = 0; k < RM_RT_UP_N; k++)
	{
		rm_rtt_up_map(&rt_up[k], from);
	}
}

void
RM_RT_UpFrame(int effect, unsigned long frame, unsigned div, unsigned long tw, unsigned long th, unsigned long w,
		unsigned long h, unsigned long fallbacks)
{
	char line[RM_STATS_LINE];

	if ((effect < 0) || (effect >= RM_RT_UP_N))
	{
		return;
	}

	/*
	 * the size-change line: only when the traced size is not the effect's
	 * last frame's below divisor 1, judged in frame order (rm_rtt_up_frame)
	 */
	if (rm_rtt_up_frame(&rt_up[effect], frame, div, tw, th, w * h, fallbacks) && r_rt_stats &&
		(r_rt_stats->value >= 1) &&
		rm_rtt_up_line_format(rt_up_name[effect], tw, th, w, h, fallbacks, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}
}

void
RM_RT_Init(const rmb_caps_t *caps)
{
	r_rt_stats = ri.Cvar_Get("r_rt_stats", "0", 0);
	r_rt_gunshadow = ri.Cvar_Get("r_rt_gunshadow", "0", CVAR_ARCHIVE);
	r_rt_stage = ri.Cvar_Get("r_rt_stage", "0", 0);
	r_rt_mirror_models = ri.Cvar_Get("r_rt_mirror_models", "0", 0);
	r_rt_body = ri.Cvar_Get("r_rt_body", "0", 0);
	rt_body_tail = 0;
	rt_device = caps->raytracing != 0;
	rt_told = 0;
	rt_refused = 0;
	rt_opened = 0;
	rt_world_mod = NULL;
	rt_world = NULL;
	rt_map_ok = 0;
	memset(rt_amodels, 0, sizeof(rt_amodels));
	rt_ntimes = rt_frames = rt_busy_aliases = rt_busy_tris = 0;
	memset(rt_up, 0, sizeof(rt_up));
	rt_scene_ready = 0;
	rm_rtfx_init(caps);   /* each ray-traced effect's cvars, in the table's order (rm_rtfx.c, TASK179) */
}

float
RM_RT_StageAsked(void)
{
	return RM_Effect(r_rt_stage);
}

/* the summary of the frames since the map's structures were built, when there were any; the counts start again */
static void
RM_RT_Summary(void)
{
	char line[RM_STATS_LINE];
	rm_rt_spread_t sa, si;
	int k;

	if (rt_world_mod && rt_frames)
	{
		rm_rt_spread(rt_alias_ms, rt_ntimes, &sa);
		rm_rt_spread(rt_ias_ms, rt_ntimes, &si);

		if (rm_rt_summary_format(rt_map, rt_frames, &sa, &si, rt_busy_aliases, rt_busy_tris, line, sizeof(line)))
		{
			R_Printf(PRINT_REPORT, "%s\n", line);
		}

		/* TASK126 slice 6, under r_rt_stats 1: each effect that upsampled, its fallbacks and their share */
		for (k = 0; (k < RM_RT_UP_N) && r_rt_stats && (r_rt_stats->value >= 1); k++)
		{
			if (rm_rtt_up_total_format(rt_map, rt_up_name[k], &rt_up[k], line, sizeof(line)))
			{
				R_Printf(PRINT_ALL, "%s\n", line);
			}
		}
	}

	rt_ntimes = rt_frames = rt_busy_aliases = rt_busy_tris = 0;
	RM_RT_UpMap();
}

/* releases every ray-tracing object; the ledger counts them destroyed */
static void
RM_RT_FreeAll(void)
{
	RM_RT_Summary();
	rm_rtfx_shutdown();   /* each effect's objects first, in the table's order: they use the structures */

	if (rt_opened)
	{
		rmb_rt_close();
	}

	rt_opened = 0;
	rt_scene_ready = 0;
	rt_world_mod = NULL;
	rt_world = NULL;
	rt_map_ok = 0;
	memset(rt_amodels, 0, sizeof(rt_amodels));
	memset(rt_inline_ok, 0, sizeof(rt_inline_ok));
}

void
RM_RT_Shutdown(void)
{
	if (r_rt_stats)
	{
		RM_RT_FreeAll();
	}
}

void
RM_RT_ModelFree(const model_t *mod)
{
	int i;

	if (!mod)
	{
		return;
	}

	if (mod == rt_world_mod)
	{
		RM_RT_Summary();

		if (rt_opened)
		{
			rmb_rt_free_map();
		}

		rt_world_mod = NULL;
		rt_world = NULL;
		rt_map_ok = 0;
		memset(rt_inline_ok, 0, sizeof(rt_inline_ok));
	}

	for (i = 0; i < RT_MAX_AMODELS; i++)
	{
		if (rt_amodels[i].mod == mod)
		{
			if ((rt_amodels[i].mid > 0) && rt_opened)
			{
				rmb_rt_model_free(rt_amodels[i].mid);
			}

			if ((rt_amodels[i].skin > 0) && rt_opened)
			{
				rmb_rt_model_free(rt_amodels[i].skin);
			}

			rt_amodels[i].mod = NULL;
			rt_amodels[i].mid = rt_amodels[i].skin = 0;
		}
	}
}

/*
 * The device check: 1 when structures are to be built. Without ray tracing
 * on the device (the build VM) it is 0 whatever the cvars say, and every
 * hook returns before it builds or allocates anything.
 */
static int
RM_RT_Wanted(void)
{
	return (r_rt_stats && rm_rt_wanted(r_rt_stats->value, rt_device)) || rm_rtfx_wanted();
}

int
RM_RT_SceneReady(void)
{
	return rt_scene_ready;
}

static int
RM_RT_Open(void)
{
	char err[256];

	if (rt_opened)
	{
		return 1;
	}

	if (rt_refused || !rmb_rt_open(err, sizeof(err)))
	{
		if (!rt_refused)
		{
			R_Printf(PRINT_ALL, "ref_metal: rt: %s; no acceleration structure is built\n", err);
		}

		rt_refused = 1;
		return 0;
	}

	rt_opened = 1;
	return 1;
}

/* the world's and the inline models' structures, from the world's retained buffers */
static void
RM_RT_BuildMap(void)
{
	static rmb_rt_range_t ranges[MAX_MAP_MODELS];
	const model_t *wm = r_worldmodel;
	const rm_world_t *w = wm->world;
	unsigned long ntris_all = w->size.indices / 3;
	rm_rt_map_stats_t s;
	unsigned char *mat;
	int i, nsub = wm->numsubmodels;

	if (rt_world_mod)
	{
		RM_RT_ModelFree(rt_world_mod);
	}

	rt_world_mod = wm;
	rt_world = w;
	rt_map_ok = 0;
	Q_strlcpy(rt_map, wm->name, sizeof(rt_map));
	memset(rt_inline_ok, 0, sizeof(rt_inline_ok));
	memset(&s, 0, sizeof(s));

	if ((nsub < 1) || (nsub > MAX_MAP_MODELS) || (ntris_all == 0) || !(mat = malloc(ntris_all)))
	{
		R_Printf(PRINT_ALL, "ref_metal: rt: %s: no structure is built (%d models, %lu triangles)\n", rt_map, nsub,
				ntris_all);
		return;
	}

	if (rm_rt_materials(w->recs, (long)w->size.surfs, w->size.indices, mat, ntris_all) != (long)ntris_all)
	{
		R_Printf(PRINT_ALL, "ref_metal: rt: %s: the surface records do not cover the index buffer; no structure is built\n",
				rt_map);
		free(mat);
		return;
	}

	for (i = 0; i < nsub; i++)
	{
		if (!rm_rt_range(wm->submodels[i].firstindex, wm->submodels[i].numindices, w->size.indices,
				&ranges[i].first_tri, &ranges[i].ntris))
		{
			ranges[i].first_tri = ranges[i].ntris = 0;
		}
	}

	if (!rmb_rt_build_map(w->vbuf, w->ibuf, ranges, nsub, mat, ntris_all, &s))
	{
		R_Printf(PRINT_ALL, "ref_metal: rt: %s: the structures could not be built\n", rt_map);
		free(mat);
		return;
	}

	rm_rt_count(mat, ranges[0].first_tri, ranges[0].ntris, &s.world);

	for (i = 1; i < nsub; i++)
	{
		rm_rt_tris_t t;
		int k;

		if (!ranges[i].ntris)
		{
			continue;
		}

		rt_inline_ok[i] = 1;
		rm_rt_count(mat, ranges[i].first_tri, ranges[i].ntris, &t);
		s.inline_models++;
		s.inlines.total += t.total;

		for (k = 0; k < RM_RT_MATS; k++)
		{
			s.inlines.tris[k] += t.tris[k];
		}
	}

	free(mat);
	rt_map_ok = 1;
	RM_RTS_MapBuilt(wm);   /* the last map's shadow tables go; this map's are built when the shadows are on (RT3) */
	rt_ntimes = rt_frames = rt_busy_aliases = rt_busy_tris = 0;
	RM_RT_UpMap();

	{
		char line[RM_STATS_LINE];

		if (rm_rt_map_format(rt_map, &s, line, sizeof(line)))
		{
			R_Printf(PRINT_REPORT, "%s\n", line);
		}
	}
}

int
RM_RT_MapLoaded(void)
{
	if (!RM_RT_Wanted() || !r_worldmodel || !r_worldmodel->world || !RM_RT_Open())
	{
		return 0;
	}

	if (rt_world != r_worldmodel->world)
	{
		RM_RT_BuildMap();
	}

	return rt_map_ok;
}

/* the back end's id of an alias model's frames and triangles, made on the model's first visible frame; 0 when refused */
static int
RM_RT_AliasModel(const model_t *mod)
{
	static unsigned short idx[3 * RM_RT_MD2_MAX_TRIS];
	const dmdl_t *h = (const dmdl_t *)mod->extradata;
	int i, slot = -1, mid = 0;
	size_t fb = 0;

	for (i = 0; i < RT_MAX_AMODELS; i++)
	{
		if (rt_amodels[i].mod == mod)
		{
			return (rt_amodels[i].mid > 0) ? rt_amodels[i].mid : 0;
		}

		if (!rt_amodels[i].mod && (slot < 0))
		{
			slot = i;
		}
	}

	if (slot < 0)
	{
		return 0;
	}

	/* the model rm_md2_check accepted (rm_model.c), as R_DrawAliasModel takes it; its triangles checked here */
	if (h && (mod->md2.verts > 0) && (h->num_xyz == mod->md2.num_xyz) && (h->num_frames > 0) &&
		rm_rt_frames_bytes(h->num_frames, h->framesize, RM_MD2_FRAME_HEADER, h->num_xyz, RMB_STATIC_MAX_BYTES, &fb) &&
		(rm_rt_alias_indices((const short *)((const byte *)h + h->ofs_tris), (long)(sizeof(dtriangle_t) / sizeof(short)),
			h->num_tris, h->num_xyz, idx, 3 * RM_RT_MD2_MAX_TRIS) == h->num_tris))
	{
		mid = rmb_rt_model((const byte *)h + h->ofs_frames, fb, h->num_xyz, idx, h->num_tris);
	}

	rt_amodels[slot].mod = mod;
	rt_amodels[slot].mid = mid ? mid : -1;
	return mid;
}

/* the back end's id of a model's MD5, its triangle list alone, made on its first instance; 0 when refused */
static int
RM_RT_SkinModel(const model_t *mod, const struct rm_md5_s *md5)
{
	int i;

	for (i = 0; i < RT_MAX_AMODELS; i++)
	{
		if (rt_amodels[i].mod != mod)
		{
			continue;
		}

		if (!rt_amodels[i].skin)
		{
			long nv, nt;
			const unsigned short *idx = RM_MD5_Triangles(md5, &nv, &nt);
			const int mid = rmb_rt_model(NULL, 0, nv, idx, nt);

			rt_amodels[i].skin = mid ? mid : -1;
		}

		return (rt_amodels[i].skin > 0) ? rt_amodels[i].skin : 0;
	}

	return 0;
}

/*
 * gl1's R_DrawAliasModel and R_DrawAliasFrameLerp up to the lerp: the
 * frames as the draw bounds them, and the lerp's factors; and the box of
 * those frames (rm_rts_alias_box) into mins and maxs.
 */
static void
RM_RT_Lerp(const entity_t *e, int mid, rmb_rt_lerp_t *l, float *mins, float *maxs)
{
	const dmdl_t *h = (const dmdl_t *)e->model->extradata;
	const daliasframe_t *frame, *oldframe;
	vec3_t delta, vectors[3];
	int f = e->frame, of = e->oldframe;
	float backlerp = r_lerpmodels->value ? e->backlerp : 0;

	if (!(e->flags & RF_WEAPONMODEL))
	{
		rm_alias_frames(&f, &of, h->num_frames, 1);
	}

	rm_alias_frames(&f, &of, h->num_frames, 0);
	frame = (const daliasframe_t *)((const byte *)h + h->ofs_frames + (size_t)f * h->framesize);
	oldframe = (const daliasframe_t *)((const byte *)h + h->ofs_frames + (size_t)of * h->framesize);

	VectorSubtract(e->oldorigin, e->origin, delta);
	AngleVectors(e->angles, vectors[0], vectors[1], vectors[2]);
	rm_alias_lerp_setup(frame->scale, frame->translate, oldframe->scale, oldframe->translate, backlerp, delta,
			vectors[0], vectors[1], vectors[2], l->move, l->frontv, l->backv);
	l->mid = mid;
	l->skin = -1;
	l->frame = rm_rt_frame_vertex(f, h->num_frames, h->framesize, RM_MD2_FRAME_HEADER);
	l->oldframe = rm_rt_frame_vertex(of, h->num_frames, h->framesize, RM_MD2_FRAME_HEADER);
	rm_rts_alias_box(frame->scale, frame->translate, oldframe->scale, oldframe->translate, mins, maxs);
}

/* an entity the raster draws from its MD5 (TASK270): the instance RM_RT_Lerp made of the MD2 becomes the MD5's */
static void
RM_RT_Skin(const entity_t *e, rmb_rt_lerp_t *l, float *mins, float *maxs)
{
	const image_t *skin;
	const struct rm_md5_s *md5 = RM_MD5_Pick(e, e->model, &skin);

	if (md5)
	{
		RM_MD5_Scene(e, md5, RM_RT_SkinModel(e->model, md5), l, mins, maxs);
	}
}

/* the lights an alias instance of this frame carries, bit i light i (RM_RT_Carried) */
static unsigned rt_carried;

/*
 * The frame's dynamic lights as R_TakeDlights takes them for the view, in
 * its order and with its checks (rm_dlight_ok), at most the shadow pass's
 * MTL_RTS_MAX_LIGHTS: light i here is light i of the kernel. Their
 * origins, for rm_rts_carried.
 */
static int
RM_RT_Lights(const refdef_t *fd, rm_rts_light_t *out)
{
	int i, k = 0, n = fd->dlights ? rm_dlight_count(fd->num_dlights) : 0;

	for (i = 0; (i < n) && (k < MTL_RTS_MAX_LIGHTS); i++)
	{
		const dlight_t *dl = &fd->dlights[i];

		if (!rm_dlight_ok(dl->origin, dl->color, dl->intensity))
		{
			continue;
		}

		memset(&out[k], 0, sizeof(out[k]));
		VectorCopy(dl->origin, out[k].origin);
		out[k].origin[3] = dl->intensity;
		k++;
	}

	return k;
}

unsigned
RM_RT_Carried(void)
{
	return rt_carried;
}

/* TASK448: 1 where a frame's table of hits has rows for the models, not for the player's own body alone (RM_RTDir_View) */
int
RM_RT_HitsModels(void)
{
	return r_rt_mirror_models && (RM_Effect(r_rt_mirror_models) > 0);
}

/*
 * TASK442, r_rt_mirror_models: what a ray of the mirror on metal or of the
 * water finds at each alias instance of the frame, said to the back end
 * before it builds the frame (rmb_rt_hits): its skin as R_DrawAliasModel
 * picks it (the player's own, the model's by the entity's number, the
 * detailed model's image), its light as that draw has it (R_LightPoint at
 * its origin through rm_alias_shade and the tables of rm_alias_color, at a
 * shade dot of 1: one light a model) and its alpha. The model's triangles
 * go to the back end once, the first time an instance of it is here. The
 * view weapon and the viewer's own model get nothing: no such ray meets
 * them. lerps are the frame's, one an alias instance in inst's order, as
 * RM_RT_Skin left them: skin at 0 or more is an instance of the detailed
 * model. Off, or with no effect that reads it, the frame has no table.
 *
 * TASK448: the player's own body and the weapon it carries (an instance
 * with a level in body, r_rt_body) have their rows whatever
 * r_rt_mirror_models says, and with that at 0 they alone: a mirror's ray
 * meets them by their own mask bit, and this is their skin and light.
 */
/*
 * TASK459: where the light of a model in a mirror is traced once a frame (rm_rtdir_relight): its middle and how far
 * its sides are from it, sideways and up and down, by the box of its frame; a detailed model, which has no such box,
 * as a figure of a soldier's size.
 */
static void
RM_RT_RelitPlace(const entity_t *e, const model_t *mod, int md2, float *out)
{
	float mid = 4.0f, side = 20.0f, up = 30.0f;

	if (md2 && mod && mod->extradata)
	{
		const dmdl_t *hdr = (const dmdl_t *)mod->extradata;
		const int fr = ((e->frame >= 0) && (e->frame < hdr->num_frames)) ? e->frame : 0;
		const daliasframe_t *f = (const daliasframe_t *)((const byte *)hdr + hdr->ofs_frames + (size_t)fr * hdr->framesize);
		const float hx = 127.5f * f->scale[0], hy = 127.5f * f->scale[1], hz = 127.5f * f->scale[2];

		mid = f->translate[2] + hz;
		side = ((hx > hy) ? hx : hy) + 4.0f;
		up = hz + 4.0f;
	}

	out[0] = e->origin[0];
	out[1] = e->origin[1];
	out[2] = e->origin[2] + mid;
	out[3] = (side > 8.0f) ? ((side < 128.0f) ? side : 128.0f) : 8.0f;
	out[4] = (up > 8.0f) ? ((up < 128.0f) ? up : 128.0f) : 8.0f;
}

static void
RM_RT_Hits(const refdef_t *fd, const rm_rt_inst_t *inst, int n, const rmb_rt_lerp_t *lerps)
{
	static rm_rthit_inst_t say[RM_RT_MAX_INSTANCES];
	static float relit[RM_RT_MAX_INSTANCES][5];
	static unsigned st[MTL_RTHIT_TRI * (RM_ALIAS_MAX_INDICES / 3)];
	const long cap = (long)(sizeof(st) / sizeof(st[0]));
	const int all = r_rt_mirror_models && (RM_Effect(r_rt_mirror_models) > 0);
	refdef_t keep;
	int i, k = 0, own = 0;

	for (i = 0; i < n; i++)
	{
		own |= (inst[i].body != 0);
	}

	R_BurstMirror(fd, all);   /* TASK459 */

	if ((!all && !own) || (!RM_RTW_Wanted() && !RM_RTDir_Wanted()))
	{
		rmb_rt_hits(NULL, 0);
		rmb_rtdir_relit(NULL, 0);
		return;
	}

	/* R_LightPoint reads the view's lights and styles, which the view's own setup takes from fd after this */
	keep = r_newrefdef;
	r_newrefdef = *fd;
	memset(say, 0, (size_t)n * sizeof(say[0]));
	memset(relit, 0, (size_t)n * sizeof(relit[0]));

	for (i = 0; i < n; i++)
	{
		const rmb_rt_lerp_t *l;
		const entity_t *e;
		const model_t *mod;
		const image_t *skin = NULL;
		vec3_t point, shadelight;
		float rgba[4];

		if (inst[i].kind != RM_RT_INST_ALIAS)
		{
			continue;
		}

		l = &lerps[k++];
		e = &fd->entities[inst[i].ent];
		mod = e->model;

		if ((inst[i].body ? 0 : (!all || (inst[i].noao & 1u))) || (l->mid <= 0))
		{
			continue;
		}

		if (l->skin >= 0)
		{
			const struct rm_md5_s *md5 = RM_MD5_Pick(e, mod, &skin);

			if (!md5)
			{
				continue;
			}

			if (!rmb_rt_hit_model(l->mid, NULL, 0))
			{
				long nv, nt;
				const unsigned short *idx = RM_MD5_Triangles(md5, &nv, &nt);

				rmb_rt_hit_model(l->mid, st, rm_rthit_uv(RM_MD5_UVs(md5), nv, idx, nt, st, cap));
			}
		}
		else
		{
			if (e->skin)
			{
				skin = e->skin;
			}
			else
			{
				const int si = rm_alias_skin(e->skinnum, (const void *const *)mod->skins);

				skin = ((si >= 0) && (si < MAX_MD2SKINS)) ? mod->skins[si] : NULL;
			}

			if (!rmb_rt_hit_model(l->mid, NULL, 0))
			{
				rmb_rt_hit_model(l->mid, st, rm_rthit_md2((const unsigned char *)mod->extradata, mod->extradatasize, st, cap));
			}
		}

		if (!skin || (skin->texnum <= 0))
		{
			skin = r_notexture;
		}

		VectorClear(point);

		if (rm_alias_lit(e->flags))
		{
			R_LightPointAt(e->origin, point);
		}

		rm_alias_shade(e->flags, fd->rdflags, point, fd->time, gl1_overbrightbits->value, shadelight);

		/* TASK446's mood: a mirrored model is as much dimmer and colder as the one that is looked at (R_DrawAliasModel) */
		if ((R_MoodStrength() > 0.0f) && rm_alias_lit(e->flags) && !(e->flags & RM_RF_SHELLS))
		{
			const mtl_mood_rgb_t o = mtl_mood_model(shadelight[0], shadelight[1], shadelight[2], R_MoodStrength());

			shadelight[0] = o.r;
			shadelight[1] = o.g;
			shadelight[2] = o.b;
		}

		rm_alias_color(1.0f, shadelight, 0, R_Minlight(), gammatable, rm_alias_alpha(e->flags, e->alpha), rgba);
		say[i].tid = skin->texnum;
		VectorCopy(rgba, say[i].light);
		say[i].alpha = rgba[3];

		if (all && rm_alias_lit(e->flags))
		{
			RM_RT_RelitPlace(e, mod, l->skin < 0, relit[i]);
		}
	}

	r_newrefdef = keep;
	rmb_rt_hits(say, n);
	rmb_rtdir_relit(all ? &relit[0][0] : NULL, n);
}

void
RM_RT_BodyTake(refdef_t *fd)
{
	rt_body_tail = 0;

	if (fd && fd->entities && (fd->num_entities > 0) && (fd->num_entities <= RM_MAX_ENTITIES))
	{
		rt_body_tail = rm_rtbody_tail(&fd->entities[0].flags, sizeof(fd->entities[0]), fd->num_entities);
		fd->num_entities -= rt_body_tail;
	}
}

/* TASK448: the level at which this frame's scene has the player's own body: r_rt_body's, under the Ray traced look alone */
static unsigned
RM_RT_Body(void)
{
	return rt_body_tail ? mtl_rtbody_level(RM_Effect(r_rt_body), RM_PresentationMode() == RM_PRES_RTPRIMARY) : 0;
}

void
RM_RT_Frame(const refdef_t *fd)
{
	static rm_rt_ent_t ents[RM_MAX_ENTITIES];
	static rm_rt_inst_t inst[RM_RT_MAX_INSTANCES];
	static rmb_rt_lerp_t lerps[RM_RT_MAX_INSTANCES];
	rm_rt_frame_stats_t fs;
	static rm_rts_light_t lights[MTL_RTS_MAX_LIGHTS];
	rm_rt_excl_t excl;
	double ta[RMB_FRAMES_IN_FLIGHT], ti[RMB_FRAMES_IN_FLIGHT];
	int i, n, ne, nl = 0, k, gun, nlights = 0;
	unsigned body;
	const int fire = RM_RTDir_Live();   /* TASK453: a ball of fire is light and shades nothing */

	rt_scene_ready = 0;
	rt_carried = 0;

	/* the device check (and the off state): nothing below runs without ray tracing or with every setting at its default */
	if (!RM_RT_Wanted())
	{
		if (rt_opened)
		{
			RM_RT_FreeAll();
		}

		if (r_rt_stats && r_rt_stats->value && !rt_device && !rt_told)
		{
			rt_told = 1;
			R_Printf(PRINT_ALL, "ref_metal: rt: this device has no ray tracing; no acceleration structure is built\n");
		}

		return;
	}

	/* a view without the world (the player setup menu's model) takes no ray tracing (design section 2) */
	if (!fd || (fd->rdflags & RDF_NOWORLDMODEL) || !RM_RT_MapLoaded())
	{
		return;
	}

	/* TASK191 slice 3: the weapon casts no shadow while the models are traced, and no ray of its own pixels meets it */
	gun = rm_rtm_gunshadow(RM_Effect(r_rt_gunshadow) != 0, RM_RTModel_Wants(fd));
	/* TASK448: with the body, the entities RM_RT_BodyTake took off the list's end, which stand right behind it */
	body = RM_RT_Body();
	ne = r_drawentities->value ? rm_entity_count(fd->num_entities + (body ? rt_body_tail : 0)) : 0;

	for (i = 0; i < ne; i++)
	{
		const entity_t *e = &fd->entities[i];
		const model_t *m = e->model;
		rm_rt_ent_t *r = &ents[i];

		memset(r, 0, sizeof(*r));
		r->flags = e->flags;
		VectorCopy(e->origin, r->origin);
		VectorCopy(e->angles, r->angles);
		VectorCopy(e->oldorigin, r->oldorigin);
		r->backlerp = e->backlerp;
		r->alpha = e->alpha;

		if (!m)
		{
			r->kind = RM_RT_ENT_NULL;
		}
		else if (m->type == mod_alias)
		{
			r->kind = RM_RT_ENT_ALIAS;

			/* the model's buffers only for an entity rm_rt_instances can keep */
			if (!(e->flags & (RF_BEAM | RM_RF_SHELLS)) && (!(e->flags & RF_WEAPONMODEL) || gun))
			{
				r->model = RM_RT_AliasModel(m);
			}

			/* r_burst: a model the fire stands in for is not drawn, so no ray meets it: no mirror shows it (TASK457) */
			if (R_BurstTakes(e))
			{
				r->model = 0;
			}
		}
		else if (m->type == mod_brush)
		{
			const long sub = (long)(m - r_worldmodel->submodels);

			r->kind = RM_RT_ENT_BRUSH;
			r->model = ((m >= r_worldmodel->submodels) && (sub > 0) && (sub < r_worldmodel->numsubmodels) &&
				rt_inline_ok[sub]) ? (int)sub : 0;
		}
		else
		{
			r->kind = RM_RT_ENT_SPRITE;
		}
	}

	n = rm_rt_instances_body(ents, ne, 1, gun, gl_lefthand->value, body, inst, RM_RT_MAX_INSTANCES, &excl);

	/*
	 * RT3's shadows: the lights each alias instance carries, which its shadow rays pass (rm_rts_carried);
	 * and RT-primary's dynamic lights, whose rays pass them too (TASK188 slice 3b)
	 */
	if (RM_RTS_Wanted() || RM_RTDir_Wanted())
	{
		nlights = RM_RT_Lights(fd, lights);
	}

	for (i = 0; i < n; i++)
	{
		if (inst[i].kind == RM_RT_INST_ALIAS)
		{
			float mins[3], maxs[3];

			RM_RT_Lerp(&fd->entities[inst[i].ent], inst[i].model, &lerps[nl], mins, maxs);
			RM_RT_Skin(&fd->entities[inst[i].ent], &lerps[nl++], mins, maxs);   /* the MD5 in the MD2's place (TASK270) */

			/* TASK448: the flash of the player's own shot is a light the body carries, so it throws no shadow of the body */
			if (inst[i].body)
			{
				rm_rtbody_reach(mins, maxs);
			}

			inst[i].carry = rm_rts_carried(inst[i].xform, mins, maxs, lights, nlights);
			rt_carried |= inst[i].carry;

			if (fire && rm_rtdir_fire_model(fd->entities[inst[i].ent].flags))
			{
				inst[i].noao |= RM_RT_NOSHADE;
			}
		}
	}

	memset(&fs, 0, sizeof(fs));
	fs.excl = excl;
	fs.alias_ms = fs.ias_ms = -1;

	RM_RT_Hits(fd, inst, n, lerps);   /* TASK442 */

	/* the frame's scene kept for the ray queries of RT3's shadows, RT4's sun, RT5's AO and RT6's reflections */
	if (!rmb_rt_frame(inst, n, lerps, nl, rm_rtfx_wanted(), &fs))
	{
		return;
	}

	rt_scene_ready = 1;

	k = rmb_rt_times(ta, ti, RMB_FRAMES_IN_FLIGHT);

	for (i = 0; i < k; i++)
	{
		if (rt_ntimes < RT_TIMES)
		{
			rt_alias_ms[rt_ntimes] = ta[i];
			rt_ias_ms[rt_ntimes] = ti[i];
			rt_ntimes++;
		}
	}

	if (k)
	{
		fs.alias_ms = ta[k - 1];
		fs.ias_ms = ti[k - 1];
	}

	rt_frames++;

	if ((fs.aliases > rt_busy_aliases) || ((fs.aliases == rt_busy_aliases) && (fs.alias_tris > rt_busy_tris)))
	{
		rt_busy_aliases = fs.aliases;
		rt_busy_tris = fs.alias_tris;
	}

	if (r_rt_stats->value >= 2)
	{
		char line[RM_STATS_LINE];

		if (rm_rt_frame_format(&fs, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}
}
