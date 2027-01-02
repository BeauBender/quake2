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
 * The engine side of RT-primary's direct light (TASK188, PM6 slice 1;
 * header/rm_rtdir.h, header/rm_rtdirscene.h): the cvars (r_rt_direct,
 * which the mode's overlay reads 1, r_rt_direct_exposure and the
 * development view r_rt_direct_show), the map's lights (TASK187's light
 * entities, rm_rtdata.c) and after them its emissive faces as qrad3's
 * surface lights (TASK188 slice 2), uploaded once a map, with the map's
 * exposure fitted then from a sample of its luxels (slice 3c), the frame's decision (with it the view
 * takes the G-buffer path), the view and the style table handed to the
 * back end before the raster, and the r_rt_stats lines. TASK189 (PM7
 * slice 1) adds the sky light (r_rt_direct_sky, its noise's seed
 * r_rt_direct_seed) and the sun (TASK56's direction and r_rt_sunscale,
 * RM_RTSun_Primary) to the view; slice 2 the bounce (r_rt_direct_bounce,
 * the map's per-triangle bounce records with their textures' means and
 * the world's lightmap array). TASK190 slice 1 (PM8) accumulates the light
 * over the views with RT7's reset state (RM_RTT_ViewFor), by r_rt_temporal.
 * Under any presentation but RT-primary nothing here builds or allocates
 * anything.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtdir.h"
#include "header/rm_rtdirscene.h"
#include "header/rm_rtdata.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtao.h"
#include "header/rm_rtsunscene.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtair.h"
#include "header/rm_gloss.h"
#include "header/rm_screenlight.h"
#include "header/rm_caustic.h"
#include "header/rm_rtscene.h"   /* TASK448: RM_RT_HitsModels */
#include "common/mtl_mood_math.h"

static cvar_t *r_rt_direct;
static cvar_t *r_rt_direct_exposure;
static cvar_t *r_rt_direct_show;
static cvar_t *r_rt_direct_sky;
static cvar_t *r_rt_direct_seed;
static cvar_t *r_rt_direct_bounce;  /* TASK189 slice 2 */
static cvar_t *r_rt_adapt;          /* TASK433: the brightness that follows the light in view */
static cvar_t *r_rt_adapt_amount;
static cvar_t *r_rt_adapt_goal;
static cvar_t *r_rt_adapt_min;
static cvar_t *r_rt_adapt_max;
static cvar_t *r_rt_adapt_contrast;
static cvar_t *r_rt_sun_soft;       /* TASK447: the sun's width across in degrees; 0: a point */
static cvar_t *r_rt_live;           /* TASK433: the live returned light */
static cvar_t *r_rt_glass;          /* TASK450: how much the glass of a monitor mirrors; 0: nothing */
static cvar_t *r_rt_live_scale;
static cvar_t *r_rt_live_dlights;
static cvar_t *r_rt_live_reach;
static cvar_t *r_rt_live_sun;
static cvar_t *r_rt_live_lightmap;
static cvar_t *r_rt_live_rays;
static cvar_t *r_rt_live_smooth;
static cvar_t *r_rt_stats_ref;
static unsigned long dir_count;     /* TASK189: the views traced, the sky ray's noise frame without a seed */

/* the map's lights, then its emissive faces (TASK188 slice 2) */
static rm_rtdir_light_t dir_lights[RM_RTDIR_MAX_UPLOAD];
static long dir_nscreens;           /* TASK455: the screens' lights after them, -1 while they were not looked for */
static long dir_nself;              /* the emissive faces drawn at their own light (TASK188 slice 3b) */
static float dir_styles[3 * RM_RTL_STYLES];

static int dir_device;              /* rmb_caps_t.raytracing */
static int dir_opened;              /* rmb_rtdir_open succeeded */
static int dir_refused;             /* it failed in this context: not tried again */
static int dir_active;              /* this frame traces the direct light */
static int dir_lent;                /* TASK426: this frame does not trace it, the air reads its lights */
static int dir_viewed;              /* RM_RTDir_View handed this frame's view to the back end */
static float dir_live_lift;         /* FIX585: in that view the returned light's scale over the stock bounce's, 0 without r_rt_live */
static const rm_world_t *dir_world; /* the map whose lights are uploaded */
static char dir_map[MAX_QPATH];     /* its model name (a new map's buffers may take the old one's address) */
static int dir_lmtex;               /* its lightmap array, the bounce's (FIX197: a reload at the same address has a new one) */
static long dir_nlights;            /* the records uploaded: the lights, then the emissive faces */
static int dir_fixed;               /* the frame's exposure is r_rt_direct_exposure's */
static float dir_fit;               /* the map's exposure, fitted at its load (TASK188 slice 3c, rm_rtdir_fit_tree) */
static const rm_world_t *fit_world; /* the map dir_fit is of: kept across a reopen of the pass, reset by a new map */
static char fit_map[MAX_QPATH];
static mtl_rtexp_t dir_adapt;       /* TASK433: the brightness now; 0: the next measure sets it at once (a new map, the switch) */
static float dir_adapt_goal;        /* the last measure's goal, 0 for none yet */
static float dir_adapt_time;        /* the refdef's time at the last step */
static float dir_bright;            /* the brightness that this frame's view was handed over with, 0: not followed (RM_RTDir_Bright) */

void
RM_RTDir_Init(const rmb_caps_t *caps)
{
	/* the switch defaults to 0 like every effect's (rm_rtgate_test --names); RT-primary's overlay reads it 1 */
	r_rt_direct = ri.Cvar_Get("r_rt_direct", "0", 0);
	r_rt_direct_exposure = ri.Cvar_Get("r_rt_direct_exposure", "0", CVAR_ARCHIVE);
	r_rt_direct_show = ri.Cvar_Get("r_rt_direct_show", "0", 0);
	/* TASK189: the sky light's scale, and its noise's seed (r_rt_ao_seed's rule) */
	r_rt_direct_sky = ri.Cvar_Get("r_rt_direct_sky", "1", CVAR_ARCHIVE);
	r_rt_direct_seed = ri.Cvar_Get("r_rt_direct_seed", "0", 0);
	r_rt_direct_bounce = ri.Cvar_Get("r_rt_direct_bounce", "1", CVAR_ARCHIVE);
	r_rt_adapt = ri.Cvar_Get("r_rt_adapt", "0", CVAR_ARCHIVE);
	r_rt_adapt_amount = ri.Cvar_Get("r_rt_adapt_amount", "0.65", CVAR_ARCHIVE);
	r_rt_adapt_goal = ri.Cvar_Get("r_rt_adapt_goal", "0.6", CVAR_ARCHIVE);
	r_rt_adapt_min = ri.Cvar_Get("r_rt_adapt_min", "0.5", CVAR_ARCHIVE);
	r_rt_adapt_max = ri.Cvar_Get("r_rt_adapt_max", "4", CVAR_ARCHIVE);
	r_rt_adapt_contrast = ri.Cvar_Get("r_rt_adapt_contrast", "1.2", CVAR_ARCHIVE);
	r_rt_sun_soft = ri.Cvar_Get("r_rt_sun_soft", "0", 0);
	r_rt_live = ri.Cvar_Get("r_rt_live", "0", CVAR_ARCHIVE);
	r_rt_glass = ri.Cvar_Get("r_rt_glass", "0", 0);
	r_rt_live_scale = ri.Cvar_Get("r_rt_live_scale", "5", CVAR_ARCHIVE);
	r_rt_live_dlights = ri.Cvar_Get("r_rt_live_dlights", "1", CVAR_ARCHIVE);
	r_rt_live_reach = ri.Cvar_Get("r_rt_live_reach", "2.5", CVAR_ARCHIVE);
	r_rt_live_sun = ri.Cvar_Get("r_rt_live_sun", "2.5", CVAR_ARCHIVE);
	r_rt_live_lightmap = ri.Cvar_Get("r_rt_live_lightmap", "0.25", CVAR_ARCHIVE);
	r_rt_live_rays = ri.Cvar_Get("r_rt_live_rays", "6", CVAR_ARCHIVE);
	r_rt_live_smooth = ri.Cvar_Get("r_rt_live_smooth", "1", CVAR_ARCHIVE);
	r_rt_stats_ref = ri.Cvar_Get("r_rt_stats", "0", 0);
	RM_ScreenLight_Init();   /* TASK455 */
	RM_Caustic_Init();   /* TASK440 */
	dir_adapt.k = dir_adapt.wait = dir_adapt_goal = 0;
	dir_count = 0;
	dir_device = caps->raytracing != 0;
	dir_opened = dir_refused = dir_active = dir_viewed = dir_fixed = 0;
	dir_world = fit_world = NULL;
	dir_map[0] = fit_map[0] = '\0';
	dir_lmtex = 0;
	dir_nlights = 0;
}

void
RM_RTDir_Shutdown(void)
{
	if (dir_opened)
	{
		rmb_rtdir_close();
	}

	dir_opened = dir_active = dir_viewed = 0;
	dir_world = fit_world = NULL;
	fit_map[0] = '\0';
	dir_nlights = 0;
}

/*
 * rm_rtdir_pack_emitters's face: the polygon of face index face from the
 * world's retained vertices (RM_BuildWorld's, one a polygon point, in the
 * faces lump's order), its plane normal flipped for SURF_PLANEBACK. 0 for
 * a face outside the world model's own range (a brush entity's: qrad3
 * lets only the world's faces emit).
 */
int
RM_RTDir_Face(void *ctx, long face, rm_rtdir_face_t *out)
{
	const model_t *wm = ctx;
	const msurface_t *fa;
	long first = 0, num = wm->numsurfaces;
	int k;

	if (wm->numsubmodels > 0)
	{
		first = wm->submodels[0].firstmodelsurface;
		num = wm->submodels[0].nummodelsurfaces;
	}

	if ((face < first) || (face >= first + num) || (face < 0) || (face >= wm->numsurfaces) || !wm->world ||
		!wm->world->verts)
	{
		return 0;
	}

	fa = &wm->surfaces[face];

	if (!fa->plane || ((unsigned long)fa->first_vertex + fa->num_vertices > (unsigned long)wm->world->size.verts))
	{
		return 0;
	}

	out->pts = wm->world->verts[fa->first_vertex].pos;
	out->stride = (int)(sizeof(rm_wvert_t) / sizeof(float));
	out->n = (int)fa->num_vertices;

	for (k = 0; k < 3; k++)
	{
		out->normal[k] = (fa->flags & SURF_PLANEBACK) ? -fa->plane->normal[k] : fa->plane->normal[k];
	}

	return 1;
}

/* the engine's values of the fit's copies (rm_rtdir.h) */
typedef char rm_rtdir_surf_same[((RM_RTDIR_SURF_LIGHT == SURF_LIGHT) && (RM_RTDIR_SURF_SKY == SURF_SKY) &&
	(RM_RTDIR_SURF_WARP == SURF_WARP) && (RM_RTDIR_SURF_TRANS33 == SURF_TRANS33) &&
	(RM_RTDIR_SURF_TRANS66 == SURF_TRANS66) && (RM_RTDIR_CONTENTS_SOLID == CONTENTS_SOLID)) ? 1 : -1];

/* rm_rtdir_tree_t's read: a node or a leaf of the world's tree (mleaf_t shares mnode_t's contents) */
static void
RM_RTDir_Node(const void *p, rm_rtdir_node_t *out)
{
	const mnode_t *node = p;

	memset(out, 0, sizeof(*out));
	out->leaf = node->contents != CONTENTS_NODE;
	out->contents = node->contents;

	if (!out->leaf)
	{
		VectorCopy(node->plane->normal, out->normal);
		out->dist = node->plane->dist;
		out->child[0] = node->children[0];
		out->child[1] = node->children[1];
	}
}

/*
 * TASK188 slice 3c: the exposure fit's samples, at most cap: of every
 * n-th world face (about RM_RTDIR_FIT_FACES of them) that takes samples
 * (rm_rtdir_fit_face_ok: a lightmap, not a fixture, whose own luxels
 * qrad3 fills with its own light, nor translucent), its centre and the
 * points half way from it to each corner, each with the face's lightmap
 * at its luxel (rm_rtdir_fit_st, rm_rtdir_fit_luxel, every style at 1).
 * Past cap, every k-th of those points (rm_rtdir_fit_every), so the
 * samples cover the whole face list. In the faces' order, so the samples
 * are a function of the map alone. With pts NULL, the points counted.
 */
static long
RM_RTDir_FitPoints(const model_t *wm, rm_rtdir_fitpt_t *pts, long cap, long every)
{
	long first = 0, num = wm->numsurfaces, face, stride, n = 0, g = 0;

	if (wm->numsubmodels > 0)
	{
		first = wm->submodels[0].firstmodelsurface;
		num = wm->submodels[0].nummodelsurfaces;
	}

	stride = 1 + num / RM_RTDIR_FIT_FACES;

	for (face = first; (face < first + num) && (face < wm->numsurfaces) && (!pts || (n < cap)); face += stride)
	{
		const msurface_t *fa;
		const mtexinfo_t *tex;
		rm_rtdir_face_t f;
		float c[3] = { 0, 0, 0 };
		int smax, tmax, v, k;

		if (face < 0)
		{
			continue;
		}

		fa = &wm->surfaces[face];
		tex = fa->texinfo;

		if (!tex || !rm_rtdir_fit_face_ok(tex->flags, fa->samples != NULL) ||
			!rm_lm_size(fa->extents[0], fa->extents[1], &smax, &tmax) || !RM_RTDir_Face((void *)wm, face, &f) || (f.n < 3))
		{
			continue;
		}

		if (!pts)
		{
			n += f.n + 1;
			continue;
		}

		for (v = 0; v < f.n; v++)
		{
			for (k = 0; k < 3; k++)
			{
				c[k] += f.pts[v * f.stride + k] / (float)f.n;
			}
		}

		for (v = -1; (v < f.n) && (n < cap); v++, g++)
		{
			rm_rtdir_fitpt_t *p;
			float st[2];

			if (g % every)
			{
				continue;
			}

			p = &pts[n++];

			for (k = 0; k < 3; k++)
			{
				p->pos[k] = (v < 0) ? c[k] : 0.5f * (c[k] + f.pts[v * f.stride + k]);
				p->normal[k] = f.normal[k];
			}

			rm_rtdir_fit_st(p->pos, tex->vecs, fa->texturemins, st);
			rm_rtdir_fit_luxel(fa->samples, rm_lm_nummaps(fa->styles), smax, tmax, st[0], st[1], p->lm);
		}
	}

	return n;
}

/*
 * TASK189 slice 2: an image's albedo for the bounce, the mean of its .wal's
 * texels through the palette (rm_rtl_wal_mean, as TASK187 reads an
 * emitter's), RM_RTL_UNREAD_GREY for an image that is not a .wal or cannot
 * be read. One read a distinct image a map.
 */
static void
RM_RTDir_Albedo(int img, float (*cache)[3], unsigned char *have, float *out)
{
	const image_t *image;
	size_t len;
	byte *wal = NULL;
	int n, k;

	for (k = 0; k < 3; k++)
	{
		out[k] = RM_RTL_UNREAD_GREY;
	}

	if ((img < 0) || (img >= MAX_GLTEXTURES))
	{
		return;
	}

	if (!have[img])
	{
		image = &gltextures[img];
		len = strlen(image->name);
		have[img] = 1;
		cache[img][0] = cache[img][1] = cache[img][2] = RM_RTL_UNREAD_GREY;

		if ((len > 4) && !Q_stricmp(image->name + len - 4, ".wal"))
		{
			n = ri.FS_LoadFile(image->name, (void **)&wal);

			if (wal)
			{
				if ((n <= 0) || !rm_rtl_wal_mean(wal, (size_t)n, d_8to24table, cache[img]))
				{
					cache[img][0] = cache[img][1] = cache[img][2] = RM_RTL_UNREAD_GREY;
				}

				ri.FS_FreeFile(wal);
			}
		}
	}

	for (k = 0; k < 3; k++)
	{
		out[k] = cache[img][k];
	}
}

/*
 * TASK189 slice 2: the map's bounce records (rm_rtdir_bounce_table), each
 * face's albedo its texture's mean, with the world's lightmap array; none
 * (the bounce then reads nothing) when memory runs out.
 */
static void
RM_RTDir_Bounce(const model_t *wm)
{
	static float cache[MAX_GLTEXTURES][3];
	static unsigned char have[MAX_GLTEXTURES];
	const rm_world_t *w = wm->world;
	const unsigned long ntris = w->size.indices / 3;
	const long nrecs = (long)w->size.surfs;
	unsigned *rec = (ntris && w->recs) ? malloc(ntris * sizeof(*rec)) : NULL;
	float (*albedo)[3] = (rec && (nrecs > 0)) ? malloc((size_t)nrecs * sizeof(*albedo)) : NULL;
	long s, lit = -1;

	memset(have, 0, sizeof(have));

	if (albedo)
	{
		for (s = 0; s < nrecs; s++)
		{
			RM_RTDir_Albedo(w->recs[s].image, cache, have, albedo[s]);
		}

		lit = rm_rtdir_bounce_table(w->recs, nrecs, (const float (*)[3])albedo, rec, ntris);
	}

	if ((lit < 0) || !rmb_rtdir_set_bounce(rec, ntris, w->lmtex))
	{
		lit = 0;
		rmb_rtdir_set_bounce(NULL, 0, 0);
	}

	free(albedo);
	free(rec);

	if (r_rt_stats_ref && r_rt_stats_ref->value)
	{
		R_Printf(PRINT_ALL, "ref_metal: rt direct: %s: %ld of %lu triangles read a lightmap at a bounce's hit\n",
				wm->name, lit, ntris);
	}
}

/* the map's lights and emissive faces into the back end's buffer, once a map (and after the pass opened again) */
static void
RM_RTDir_Lights(void)
{
	const model_t *wm = r_worldmodel;
	const rm_rtl_lights_t *l;
	const rm_rtl_emitters_t *e;
	const char *map = NULL, *emap = NULL;
	rm_rtdir_pack_t why;
	rm_rtdir_emitpack_t ewhy;
	long nemit = 0;

	/* FIX197: a same-name reload at the same address has a new lightmap array, so it is built again */
	if (rm_rtdir_lights_current(dir_world, dir_map, dir_lmtex, wm->world, wm->name, wm->world->lmtex))
	{
		return;
	}

	dir_world = wm->world;
	Q_strlcpy(dir_map, wm->name, sizeof(dir_map));
	dir_lmtex = wm->world->lmtex;
	dir_adapt.k = dir_adapt.wait = dir_adapt_goal = 0;   /* TASK433: a new map begins at its own brightness */
	memset(&why, 0, sizeof(why));
	memset(&ewhy, 0, sizeof(ewhy));

	/* the data gathered at this map's load, else none: a world with no light entity is lit by nothing here */
	l = RM_RTD_Lights(&map);
	dir_nlights = (l && map && !strcmp(map, wm->name)) ? rm_rtdir_pack(l, dir_lights, RM_RTL_MAX_LIGHTS, &why) : 0;

	/* the emissive faces after them, so a point light keeps its index */
	e = RM_RTD_Emitters(&emap);

	if (e && emap && !strcmp(emap, wm->name))
	{
		nemit = rm_rtdir_pack_emitters(e, RM_RTDir_Face, (void *)wm, dir_lights + dir_nlights, RM_RTDIR_MAX_EMITTERS,
				&ewhy);
	}

	if (!rmb_rtdir_set_lights(dir_lights, dir_nlights + nemit))
	{
		R_Printf(PRINT_ALL, "ref_metal: rt direct: %s: the lights cannot be uploaded; none\n", wm->name);
		dir_nlights = nemit = 0;
	}

	/*
	 * TASK188 slice 3c: the map's exposure, once a map, from a sample of its luxels (rm_rtdir_fit_tree); a
	 * reopen of the pass on the same map (r_rt_direct or the presentation away and back) keeps it
	 */
	if ((fit_world != wm->world) || strcmp(fit_map, wm->name))
	{
		const long every = rm_rtdir_fit_every(RM_RTDir_FitPoints(wm, NULL, 0, 1), RM_RTDIR_FIT_POINTS);
		rm_rtdir_fitpt_t *pts = malloc(RM_RTDIR_FIT_POINTS * sizeof(*pts));
		const long npts = (pts && wm->nodes) ? RM_RTDir_FitPoints(wm, pts, RM_RTDIR_FIT_POINTS, every) : 0;
		rm_rtdir_tree_t tree = { wm->nodes, RM_RTDir_Node, 0, RM_RTDIR_FIT_VISITS, 0 };
		rm_rtdir_mapfit_t f;

		/* the old map's fit never survives into a new one's */
		fit_world = wm->world;
		Q_strlcpy(fit_map, wm->name, sizeof(fit_map));
		dir_fit = 1.0f;
		dir_fit = rm_rtdir_fit_tree(dir_lights, dir_nlights + nemit, pts, npts, &tree, &f);
		free(pts);

		if (f.over)
		{
			R_Printf(PRINT_REPORT, "ref_metal: rt direct: %s: the exposure fit's line tests passed %lu node visits; "
					"exposure 1\n", wm->name, (unsigned long)RM_RTDIR_FIT_VISITS);
		}

		if (r_rt_stats_ref && r_rt_stats_ref->value)
		{
			R_Printf(PRINT_ALL, "ref_metal: rt direct: %s: exposure fit %.4f over %lu luxels of %ld (%lu near black, "
					"%lu clipped), %lu lines, %lu node visits, every %ld-th point\n", wm->name, (double)dir_fit, f.n,
					npts, f.dark, f.clipped, f.rays, f.visits, every);
		}
	}

	if (r_rt_stats_ref && r_rt_stats_ref->value)
	{
		char line[RM_STATS_LINE];

		why.kept = dir_nlights;
		ewhy.kept = nemit;

		if (rm_rtdir_map_format(wm->name, &why, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}

		if (rm_rtdir_emit_format(wm->name, &ewhy, line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}

	dir_nlights += nemit;

	/* TASK188 slice 3b: each emissive face's own light, per triangle of the map's index buffer */
	{
		const unsigned long ntris = wm->world->size.indices / 3;
		unsigned *self = (e && emap && !strcmp(emap, wm->name) && ntris) ? malloc(ntris * sizeof(*self)) : NULL;

		dir_nself = self ? rm_rtdir_self_table(e, RM_RTDir_Face, (void *)wm, wm->world->recs,
				(long)wm->world->size.surfs, self, ntris) : 0;

		if ((dir_nself < 0) || !rmb_rtdir_set_self(self, (dir_nself > 0) ? ntris : 0))
		{
			dir_nself = 0;
			rmb_rtdir_set_self(NULL, 0);
		}

		free(self);

		if (r_rt_stats_ref && r_rt_stats_ref->value)
		{
			R_Printf(PRINT_ALL, "ref_metal: rt direct: %s: %ld emissive faces drawn at their own light\n", wm->name,
					dir_nself);
		}
	}

	RM_RTDir_Bounce(wm);
	RM_Gloss_Map();     /* TASK430 */
	RM_Caustic_Map();   /* TASK440 */
	dir_nscreens = -1;
}

/*
 * TASK455: the lights of the map's screens (r_rt_screens), which join the
 * map's own in the buffer at the first view that shows them, after all of
 * them and after the exposure was fitted: nothing else reads them but the
 * trace of a view that counts them in its nlights. Returns how many the
 * view has: 0 while the switch is off, and then nothing was made.
 */
static long
RM_RTDir_Screens(void)
{
	if (dir_lent || !RM_ScreenLight_On())
	{
		return 0;
	}

	if (dir_nscreens < 0)
	{
		dir_nscreens = RM_ScreenLight_Gather(r_worldmodel, dir_lights, dir_nlights, RM_RTDIR_MAX_UPLOAD);

		if ((dir_nscreens > 0) && !rmb_rtdir_set_lights(dir_lights, dir_nlights + dir_nscreens))
		{
			R_Printf(PRINT_ALL, "ref_metal: r_rt_screens: %s: the screens' lights cannot be uploaded; none\n", dir_map);
			dir_nscreens = 0;

			if (!rmb_rtdir_set_lights(dir_lights, dir_nlights))
			{
				dir_nlights = 0;
			}
		}

		if (r_rt_stats_ref && r_rt_stats_ref->value)
		{
			R_Printf(PRINT_ALL, "ref_metal: rt direct: %s: %ld lights of screens\n", dir_map, dir_nscreens);
		}
	}

	return dir_nscreens;
}

/*
 * The direct light's ask for the frame's ray-tracing scene (RM_RT_Wanted,
 * the map load's RM_RT_MapLoaded and the scene's keep flag): only under
 * RT-primary, on a device with ray tracing.
 */
int
RM_RTDir_Wanted(void)
{
	return r_rt_direct && (RM_PresentationMode() == RM_PRES_RTPRIMARY) &&
		rm_rt_wanted(RM_Effect(r_rt_direct), dir_device);
}

int
RM_RTDir_Live(void)
{
	return RM_RTDir_Wanted() && RM_Effect(r_rt_live);
}

/* FIX585: how many times the stock bounce's strength the walls' returned light has in the view just made; 0 without r_rt_live */
float
RM_RTDir_LiveLift(void)
{
	return dir_viewed ? dir_live_lift : 0.0f;
}

/*
 * TASK191 slice 3: 1 when RM_RTDir_Frame traces fd once its scene is
 * built (scene_ready), asked as the scene is built (RM_RTModel_Wants): the
 * presentation, the switch, r_fullbright, a view with the world, and the
 * pass not refused in this context. A pass that fails its first open says
 * so from the next frame on.
 */
int
RM_RTDir_Will(const refdef_t *fd)
{
	return r_rt_direct && rm_rtdir_on(RM_PresentationMode(), RM_Effect(r_rt_direct), dir_device, r_fullbright->value) &&
		fd && !(fd->rdflags & RDF_NOWORLDMODEL) && r_worldmodel && r_worldmodel->world && !dir_refused;
}

void
RM_RTDir_Frame(const refdef_t *fd, int scene_ready)
{
	rm_rtdir_stats_t st[RMB_FRAMES_IN_FLIGHT];
	int i, n;

	/* no view survives from an earlier frame: only RM_RTDir_View, before this frame's raster, hands one over */
	dir_active = dir_viewed = dir_lent = 0;
	rmb_rtdir_set_view(NULL, NULL);

	/* a refused pass is never opened again (dir_refused), so Will's test is the one this frame traces by */
	if (RM_RTDir_Will(fd) && scene_ready)
	{
		if (!dir_opened && !dir_refused)
		{
			char err[256];

			dir_opened = rmb_rtdir_open(err, sizeof(err));

			if (!dir_opened)
			{
				dir_refused = 1;
				R_Printf(PRINT_ALL, "ref_metal: rt direct: %s; no direct light\n", err);
			}

			dir_world = NULL;
		}

		if (dir_opened)
		{
			RM_RTDir_Lights();
		}

		dir_active = dir_opened;
	}

	if (dir_opened && !RM_RTDir_Wanted() && !RM_RTAir_Wanted())
	{
		rmb_rtdir_close();
		dir_opened = 0;
		dir_world = NULL;
	}

	if (!dir_opened)
	{
		return;
	}

	/* the lines of the frames completed since */
	n = rmb_rtdir_stats(st, RMB_FRAMES_IN_FLIGHT);

	for (i = 0; i < n; i++)
	{
		if (r_rt_stats_ref && (r_rt_stats_ref->value >= 2))
		{
			char line[RM_STATS_LINE];

			if (rm_rtdir_stats_format(&st[i], (int)dir_nlights, dir_fixed, line, sizeof(line)))
			{
				R_Printf(PRINT_ALL, "%s\n", line);
			}

			/* TASK189: the sky light's and the sun's rays */
			if (rm_rtdir_open_format(&st[i], line, sizeof(line)))
			{
				R_Printf(PRINT_ALL, "%s\n", line);
			}

			/* TASK190 slice 1: the accumulation's own GPU time, on a frame that accumulated */
			if (st[i].accumulated && rm_rtdir_temporal_format(&st[i], line, sizeof(line)))
			{
				R_Printf(PRINT_ALL, "%s\n", line);
			}
		}
	}
}

int
RM_RTDir_Lend(void)
{
	char err[256];

	if (!dir_opened && !dir_refused)
	{
		dir_opened = rmb_rtdir_open(err, sizeof(err));
		dir_refused = !dir_opened;
		dir_world = NULL;

		if (dir_refused)
		{
			R_Printf(PRINT_ALL, "ref_metal: rt air: %s; no light in the air\n", err);
		}
	}

	if (dir_opened)
	{
		RM_RTDir_Lights();
	}

	dir_lent = dir_opened;
	return dir_lent;
}

int
RM_RTDir_Active(void)
{
	return dir_active;
}

float
RM_RTDir_Bright(void)
{
	return dir_viewed ? dir_bright : 0;
}

/* only a view that was handed over is traced and shown */
int
RM_RTDir_ShowOnly(void)
{
	return dir_active && dir_viewed && r_rt_direct_show && rm_rtdir_show(r_rt_direct_show->value);
}

/* TASK190 slice 3: the view is asked for, whether or not this frame traces it yet (rm_main.c sizes the scaler before Frame) */
int
RM_RTDir_ShowAsked(void)
{
	return RM_RTDir_Wanted() && r_rt_direct_show && rm_rtdir_show(r_rt_direct_show->value);
}

/*
 * TASK433: this view's brightness, moved toward the goal of the newest
 * measure by the time since the last view (mtl_rtexp_step). The first
 * measure of a map, and of a switch turned on, is taken at once. 0 while
 * r_rt_adapt is off. At 2 the brightness is held where it is, to compare
 * two pictures.
 */
static float
RM_RTDir_Adapt(void)
{
	const float now = r_newrefdef.time, dt = now - dir_adapt_time;

	dir_adapt_time = now;

	if (!RM_Effect(r_rt_adapt))
	{
		dir_adapt.k = dir_adapt.wait = dir_adapt_goal = 0;
		return 0;
	}

	if (!(dir_adapt.k > 0))
	{
		dir_adapt.k = dir_adapt_goal;
		dir_adapt.wait = 0;
	}
	else if (RM_Effect(r_rt_adapt) < 2)
	{
		dir_adapt = mtl_rtexp_follow(dir_adapt, dir_adapt_goal, dt);
	}

	return (dir_adapt.k > 0) ? dir_adapt.k : 1.0f;
}

/* TASK433: the view measured, its brightness k (0: not followed) and its light traced at traced times its size, and the newest measure's goal taken */
static void
RM_RTDir_Measure(float k, float traced)
{
	const float ms = R_MoodStrength();   /* TASK446 */
	float mean, goal;

	if (!rmb_rtdir_meter((k > 0) ? traced : 0, &mean))
	{
		return;
	}

	/* TASK446: with the mood the numbers are its own, so that a dark room stays dark */
	goal = (ms > 0.0f) ? mtl_rtexp_goal(mean, mtl_mood_mix(RM_Effect(r_rt_adapt_goal), MTL_MOOD_ADAPT_GOAL, ms),
			mtl_mood_mix(RM_Effect(r_rt_adapt_amount), MTL_MOOD_ADAPT_AMOUNT, ms),
			mtl_mood_mix(RM_Effect(r_rt_adapt_min), MTL_MOOD_ADAPT_MIN, ms),
			mtl_mood_mix(RM_Effect(r_rt_adapt_max), MTL_MOOD_ADAPT_MAX, ms)) :
		mtl_rtexp_goal(mean, RM_Effect(r_rt_adapt_goal), RM_Effect(r_rt_adapt_amount), RM_Effect(r_rt_adapt_min),
			RM_Effect(r_rt_adapt_max));
	dir_adapt_goal = (goal > 0) ? goal : dir_adapt_goal;

	if (r_rt_stats_ref && (r_rt_stats_ref->value >= 2))
	{
		R_Printf(PRINT_ALL, "ref_metal: rt direct: brightness %.3f, goal %.3f, mean light %.4f\n", (double)k,
				(double)dir_adapt_goal, (double)mean);
	}
}

/* TASK453: a ball of fire's middle moved along lift, as far as it stays out of the walls: inside one it would light nothing */
static void
RM_RTDir_Lift(float *pos, const float *lift)
{
	int i, k;

	for (i = 4; (i > 0) && r_worldmodel && r_worldmodel->nodes; i--)
	{
		vec3_t to;

		for (k = 0; k < 3; k++)
		{
			to[k] = pos[k] + 0.25f * (float)i * lift[k];
		}

		if (Mod_PointInLeaf(to, r_worldmodel->nodes)->contents != CONTENTS_SOLID)
		{
			VectorCopy(to, pos);
			return;
		}
	}
}

/* TASK454: the view's lasers, each as strong as power, behind its k moving lights in dl, where there is a place left; how many there are then */
static int
RM_RTDir_Beams(rm_rtdir_dlight_t *dl, int k, float power)
{
	static rm_rtdir_dlight_t beams[RM_MAX_ENTITIES];
	const int ne = (r_drawentities->value && r_newrefdef.entities) ? rm_entity_count(r_newrefdef.num_entities) : 0;
	int i, j, n = 0;

	for (i = 0; (i < ne) && (n < RM_MAX_ENTITIES); i++)
	{
		const entity_t *e = &r_newrefdef.entities[i];
		rm_rtdir_dlight_t *b = &beams[n];

		if (!(e->flags & RF_BEAM) || !rm_rtdir_live_beam(e->origin, e->oldorigin, e->frame, d_8to24table, e->skinnum,
				power, b))
		{
			continue;
		}

		/* a laser begins inside the thing that sends it, where no light comes out: its start moved to the open */
		for (j = 0; (j < 16) && r_worldmodel && r_worldmodel->nodes; j++)
		{
			vec3_t at, way;

			VectorCopy(b->pos, at);
			VectorSubtract(b->end, b->pos, way);

			if ((Mod_PointInLeaf(at, r_worldmodel->nodes)->contents != CONTENTS_SOLID) || !(VectorNormalize(way) > 8.0f))
			{
				break;
			}

			VectorMA(at, 4.0f, way, b->pos);
		}

		n++;
	}

	return rm_rtdir_live_beams(dl, k, MTL_RTDIR_MAX_DLIGHTS, beams, n, r_newrefdef.vieworg);
}

/* TASK446: a light's colour c with the mood: the share k of its warmth out (mtl_mood_light) */
static void
RM_RTDir_MoodLight(float *c, float k)
{
	const mtl_mood_rgb_t o = mtl_mood_light(c[0], c[1], c[2], k);

	c[0] = o.r;
	c[1] = o.g;
	c[2] = o.b;
}

void
RM_RTDir_View(const rm_view_t *view)
{
	float st[MAX_LIGHTSTYLES][3], exposure, adapt, plain_sun[3];
	/* TASK433, for the Ray traced look alone: a view that is lent to the air (TASK426, Enhanced) is none of it */
	int live = !dir_lent && RM_Effect(r_rt_live);
	const float mood = dir_lent ? 0.0f : R_MoodStrength();   /* TASK446: the mood's strength, 0 for none */
	const float contrast = !RM_Effect(r_rt_adapt) ? 1.0f : (mood > 0.0f) ?
		mtl_mood_mix(RM_Effect(r_rt_adapt_contrast), MTL_MOOD_ADAPT_CONTRAST, mood) : RM_Effect(r_rt_adapt_contrast);
	rm_rtdir_view_t v;
	int w, h, i, n = 0;

	dir_viewed = 0;
	dir_live_lift = 0.0f;

	if (!dir_active && !dir_lent)
	{
		return;
	}

	RM_GB_TargetSize(&w, &h);

	/*
	 * TASK433: the brightness that follows the light in view, 0 while r_rt_adapt is off. Both switches need the tone
	 * pass, so it is asked for before anything is built for them: refused, or at a contrast of 0, they are off
	 */
	adapt = dir_lent ? 0 : RM_RTDir_Adapt();

	if (!rmb_rtdir_set_tone(((adapt > 0) || live) ? contrast : 0, (unsigned long)w, (unsigned long)h))
	{
		adapt = 0;
		live = 0;
	}

	/* the lightstyles as the lightmap takes them (rm_light.c): the refdef's rgb times r_modulate */
	if (r_newrefdef.lightstyles)
	{
		for (i = 0; i < MAX_LIGHTSTYLES; i++)
		{
			st[i][0] = r_newrefdef.lightstyles[i].rgb[0];
			st[i][1] = r_newrefdef.lightstyles[i].rgb[1];
			st[i][2] = r_newrefdef.lightstyles[i].rgb[2];
		}

		n = MAX_LIGHTSTYLES;
	}

	rm_rtdir_styles((const float (*)[3])st, n, r_modulate->value, dir_styles);

	/* TASK188 slice 3b: the frame's dynamic lights, the renderer's checked copy (R_TakeDlights) in its order */
	{
		rm_rtdir_dlight_t dl[MTL_RTDIR_MAX_DLIGHTS];
		const int nd = r_newrefdef.dlights ? rm_dlight_count(r_newrefdef.num_dlights) : 0;
		const float stretch = RM_Effect(r_rt_live_reach), strength = RM_Effect(r_rt_live_dlights);
		/* TASK446: with the mood every moving light, an explosion, a shot and a laser, is weaker and reaches less far */
		const float reach = (mood > 0.0f) ? 1.0f + (stretch - 1.0f) * mtl_mood_mix(1.0f, MTL_MOOD_FLASH_REACH, mood) : stretch;
		const float power = (mood > 0.0f) ? strength * mtl_mood_share(MTL_MOOD_FLASH, mood) : strength;
		float lift[3];
		int k = 0;

		for (i = 0; (i < nd) && (k < MTL_RTDIR_MAX_DLIGHTS); i++)
		{
			const dlight_t *d = &r_newrefdef.dlights[i];

			if (!rm_rtdir_dlight(d->origin, d->color, d->intensity, &dl[k]))
			{
				continue;
			}

			if (live && rm_rtdir_live_fire(&dl[k], reach, power, r_newrefdef.time, lift))
			{
				RM_RTDir_Lift(dl[k].pos, lift);
			}
			else if (live || (adapt > 0))
			{
				if (live)
				{
					rm_rtdir_live_dlight(&dl[k], reach, power);
				}

				dl[k].color[3] = MTL_RTSHOT;   /* TASK433: its end is soft, gl1's would be an edge once it is made brighter */
			}

			k++;
		}

		rmb_rtdir_set_dlights(dl, live ? RM_RTDir_Beams(dl, k, power) : k);
	}
	/* r_rt_direct_exposure's, else the map's fit (TASK188 slice 3c) */
	exposure = rm_rtdir_exposure(RM_Effect(r_rt_direct_exposure), dir_fit, &dir_fixed);

	if (!rm_rtdir_view(view->proj, view->world, &view->vp, r_newrefdef.vieworg, gl_znear->value, exposure,
			(unsigned)dir_nlights, (unsigned)rm_rtdir_show(r_rt_direct_show->value), &v) ||
		(!dir_lent && !rmb_rtdir_prepare((unsigned long)w, (unsigned long)h)))
	{
		rmb_rtdir_set_view(NULL, NULL);
		return;
	}

	/*
	 * TASK189: the sky light, the mean of the sky box's five faces above the
	 * horizon (gl1's order, dn last) times r_rt_direct_sky, none without a
	 * sky image; the sun, TASK56's direction and colour
	 */
	{
		float means[6][3], sky[3], sun_dir[3], sun[3];
		const unsigned frame = rm_rtao_frame(r_rt_direct_seed->value, dir_count);
		int have[6], has_sky;

		RM_SkyMeans(means, have);
		has_sky = rm_rtl_sky_mean((const float (*)[3])means, have, 5, sky);
		RM_RTSun_Primary(sun_dir, sun);

		if (mood > 0.0f)
		{
			RM_RTDir_MoodLight(sky, mtl_mood_cool(MTL_MOOD_SKY, mood));
			RM_RTDir_MoodLight(sun, mtl_mood_cool(MTL_MOOD_SUN, mood));
		}

		rm_rtdir_view_open(&v, has_sky ? sky : NULL, RM_Effect(r_rt_direct_sky), sun_dir, sun, frame);
		memcpy(plain_sun, v.sun, sizeof(plain_sun));

		if (live)
		{
			rm_rtdir_live_sun(sun, RM_Effect(r_rt_live_sun));
			rm_rtdir_view_open(&v, has_sky ? sky : NULL, RM_Effect(r_rt_direct_sky), sun_dir, sun, frame);
		}

		/* TASK447: the sun's width, and with it how soft a shadow's edge gets with the distance */
		rm_rtdir_view_soft(&v, RM_Effect(r_rt_sun_soft));
		dir_count++;
	}

	/* TASK189 slice 2: the bounce's scale */
	rm_rtdir_view_bounce(&v, RM_Effect(r_rt_direct_bounce));

	/*
	 * TASK433: the followed brightness and the live returned light in the bounce's place, each with the head room and
	 * the soft end of the light; with both off, the view as it is
	 */
	/* TASK455: the light of the screens, as bright as they are themselves, whatever the brightness of the room's */
	{
		const long screens = RM_RTDir_Screens();

		if (screens)
		{
			v.nlights = (unsigned)(dir_nlights + screens);
			RM_ScreenLight_Styles(dir_styles, exposure * ((adapt > 0) ? adapt : 1.0f));
		}

		rmb_rtdir_set_room((unsigned long)dir_nlights);
	}

	/* TASK448: a mirror's ray meets what the water's meets only where the models have rows (mtl_rtbody_walk) */
	v.sky[3] = RM_RT_HitsModels() ? 1.0f : 0.0f;

	/* TASK450: the glass of the screens mirrors in the look's own view alone */
	rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);

	if ((adapt > 0) || live)
	{
		const float bounce = v.bounce[0], traced = rm_rtdir_view_head(&v, (adapt > 0) ? adapt : 1.0f);
		mtl_rtlive_t k;

		rmb_rtdir_set_view(&v, dir_styles);
		RM_Gloss_View(traced, 1.0f / MTL_RTEXP_HEAD);   /* TASK430: its rays read a lightmap, which takes the head room there */
		rmb_rtdir_set_tone(contrast, (unsigned long)w, (unsigned long)h);
		RM_RTDir_Measure(adapt, traced);
		memset(&k, 0, sizeof(k));
		i = live && rm_rtdir_live(v.show, bounce, traced, RM_Effect(r_rt_live_scale),
				RM_Effect(r_rt_live_lightmap), RM_Effect(r_rt_live_rays), RM_Effect(r_rt_live_smooth), &k);
		dir_live_lift = (bounce > 0.0f) ? k.scale / bounce : 0.0f;   /* k is all 0 without r_rt_live */
		k.cool = mtl_mood_cool(MTL_MOOD_BACK, mood);
		k.share = (mood > 0.0f) ? mtl_mood_share(MTL_MOOD_LIVE, mood) : 1.0f;
		k.knee = MTL_MOOD_LIVE_KNEE;
		rmb_rtdir_set_live(i ? &k : NULL, (unsigned long)w, (unsigned long)h);
	}
	else
	{
		rmb_rtdir_set_view(&v, dir_styles);
		RM_RTDir_Measure(0, 0);
		RM_Gloss_View(1.0f, 1.0f);
		rmb_rtdir_set_live(NULL, 0, 0);
	}

	rmb_rtdir_set_plain(exposure, plain_sun, (adapt > 0) ? adapt : 1.0f);

	if (dir_lent)
	{
		rmb_rtdir_lend();
		return;
	}

	/*
	 * TASK190 slice 1 (PM8): the light accumulated over the views, by
	 * r_rt_temporal as the user set it (no presentation overlays it), with
	 * the one reset state RT7's effects share: at 0 nothing is made and
	 * the trace's light is the resolve's, bit for bit
	 */
	rmb_rtdir_temporal(RM_RTT_ViewFor(view), (unsigned long)w, (unsigned long)h);
	dir_bright = adapt;
	RM_Caustic_View(view);   /* TASK440 */
	dir_viewed = 1;
}
