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
 * The engine side of ref_metal's ray-traced sun and sky shadow (RT4,
 * TASK56; header/rm_rtsun.h, header/rm_rtsunscene.h): the cvars (r_rt_sun,
 * r_rt_sunscale, r_rt_sunfloor, r_rt_sun_angles, and TASK126's
 * r_rt_sun_scale, the traced size) and the development view
 * r_rt_sun_show, the per-map table built in from scripts/rt/sun-angles.txt,
 * the map's sky share (measured once a map from the world's retained
 * buffers, TASK53's material ids), the frame's decision (with it the view
 * takes the G-buffer path; a map under 2 % sky never takes it, so it draws
 * as with the effect off), the view handed to the back end before the
 * raster, and the pass's r_rt_stats 2 line. With r_rt_sun 0 (the default)
 * nothing here builds or allocates anything.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_rt.h"
#include "header/rm_rtsun.h"
#include "header/rm_rtsunscene.h"
#include "header/rm_rtaoscene.h"
#include "header/rm_gbufscene.h"
#include "header/rm_rtscene.h"
#include "header/rm_rtgate.h"
#include "common/mtl_rtup_math.h"

/*
 * scripts/rt/sun-angles.txt, built into the renderer with a 0 after it.
 * The path is the top directory's: the Makefile runs the compiler there,
 * and lists the file as a prerequisite of this object.
 */
extern const char rm_rtsun_table_text[] __asm__("rm_rtsun_table_label");

__asm__(
	".section __TEXT,__const\n"
	".private_extern rm_rtsun_table_label\n"
	"rm_rtsun_table_label:\n"
	".incbin \"scripts/rt/sun-angles.txt\"\n"
	".byte 0\n"
	".text\n");

#define RM_RTSUN_TABLE_MAX 256

static cvar_t *r_rt_sun;
static cvar_t *r_rt_sunscale;
static cvar_t *r_rt_sunfloor;
static cvar_t *r_rt_sun_angles;
static cvar_t *r_rt_sun_low;    /* TASK447: the table's low rows count */
static cvar_t *r_rt_sun_show;
static cvar_t *r_rt_sun_scale;  /* TASK126: the traced size, a fraction of the view's width and height */
static cvar_t *r_rt_stats_ref;
static cvar_t *r_rt_sun_sky;    /* FIX416: read only, RM_RTSun_SkyOk for the menu; 1 with no map */

static rm_rtsun_entry_t sun_table[RM_RTSUN_TABLE_MAX];
static int sun_ntable;

static int sun_device;              /* rmb_caps_t.raytracing */
static int sun_opened;              /* rmb_rtsun_open succeeded */
static int sun_refused;             /* it failed in this context: not tried again */
static int sun_active;              /* this frame traces the sun */
static int sun_viewed;              /* RM_RTSun_View handed this frame's view to the back end */
static int sun_stage, sun_why;      /* FIX362: that view's stage and reason, for the line (RM_RTSun_Drawn) */
static int sun_path;                /* TASK25: the gate's path (rm_rtg_decide) */
static int sun_stage_said;          /* TASK25: the key of the stage's line last printed (rm_rtg_stage_key) */
static const rm_world_t *sun_world; /* the map measured */
static char sun_map[MAX_QPATH];     /* its model name (a new map's buffers may take the old one's address) */
static int sun_sky_ok;              /* its sky is at least 2 % of its face area */
static const rm_rtsun_entry_t *sun_entry;   /* its line of the table, NULL when none */
static const rm_rtsun_entry_t *sun_entry_low;   /* TASK447: its low line, NULL when none */
static char sun_line[RM_STATS_LINE];   /* the map's cannot-measure line, until it is printed (once, when the sun is asked) */
static char sun_key[RM_RTSUN_MAPNAME + 1];   /* the map's key for its line */
static double sun_sky_area, sun_total_area;   /* the measure; its line is made when the sun is asked */
static int sun_pending;                        /* the map's line is not yet printed */
static int sun_angles_bad;          /* r_rt_sun_angles' value did not parse (printed once a value) */

static void RM_RTSun_SkyForget(void);

void
RM_RTSun_Init(const rmb_caps_t *caps)
{
	int nbad, first;

	r_rt_sun = ri.Cvar_Get("r_rt_sun", "0", CVAR_ARCHIVE);
	r_rt_sunscale = ri.Cvar_Get("r_rt_sunscale", "0.35", CVAR_ARCHIVE);
	r_rt_sunfloor = ri.Cvar_Get("r_rt_sunfloor", "0.5", CVAR_ARCHIVE);
	r_rt_sun_angles = ri.Cvar_Get("r_rt_sun_angles", "55 45", CVAR_ARCHIVE);
	r_rt_sun_low = ri.Cvar_Get("r_rt_sun_low", "0", 0);
	r_rt_sun_show = ri.Cvar_Get("r_rt_sun_show", "0", 0);
	r_rt_sun_scale = ri.Cvar_Get("r_rt_sun_scale", "1", CVAR_ARCHIVE);
	r_rt_stats_ref = ri.Cvar_Get("r_rt_stats", "0", 0);
	r_rt_sun_sky = ri.Cvar_Get("r_rt_sun_sky", "1", 0);
	sun_device = caps->raytracing != 0;
	sun_path = rm_rtg_decide(caps->families, caps->raytracing, caps->raytracing_render).path;
	sun_stage_said = rm_rtg_stage_key(RM_RTG_STAGE_COMPUTE, RM_RTG_STAGE_WHY_OFF, 1);   /* the default says nothing */
	sun_opened = sun_refused = sun_active = sun_viewed = sun_sky_ok = sun_angles_bad = 0;
	sun_line[0] = '\0';
	sun_pending = 0;
	sun_world = NULL;
	sun_entry = sun_entry_low = NULL;
	RM_RTSun_SkyForget();

	sun_ntable = rm_rtsun_table_parse(rm_rtsun_table_text, sun_table, RM_RTSUN_TABLE_MAX, &nbad, &first);

	if (nbad)
	{
		R_Printf(PRINT_ALL, "ref_metal: rt sun: scripts/rt/sun-angles.txt: %d bad lines (the first, line %d) left out\n",
				nbad, first);
	}
}

void
RM_RTSun_Shutdown(void)
{
	if (sun_opened)
	{
		rmb_rtsun_close();
	}

	/* the map's measure is kept: it holds no GPU object, and RM_RTSun_Init forgets it */
	sun_opened = sun_active = sun_viewed = 0;
}

/* the direction of the map whose line of the table is entry (NULL: none): that line, else r_rt_sun_angles, else the default */
static void
RM_RTSun_AnglesOf(const rm_rtsun_entry_t *entry, float *pitch, float *yaw)
{
	if (entry)
	{
		*pitch = entry->pitch;
		*yaw = entry->yaw;
		return;
	}

	if (rm_rtsun_parse_angles(RM_EffectString(r_rt_sun_angles), pitch, yaw))
	{
		sun_angles_bad = 0;
		return;
	}

	if (!sun_angles_bad)
	{
		R_Printf(PRINT_ALL, "ref_metal: rt sun: r_rt_sun_angles \"%s\" is not \"pitch yaw\" (0 to 90, 0 to 360); %g %g\n",
				r_rt_sun_angles->string, RM_RTSUN_PITCH, RM_RTSUN_YAW);
		sun_angles_bad = 1;
	}

	*pitch = RM_RTSUN_PITCH;
	*yaw = RM_RTSUN_YAW;
}

/* TASK447: of a map's two lines the one that counts now: its low one while r_rt_sun_low is on, else the other */
static const rm_rtsun_entry_t *
RM_RTSun_Line(const rm_rtsun_entry_t *entry, const rm_rtsun_entry_t *low)
{
	return (low && RM_Effect(r_rt_sun_low)) ? low : entry;
}

/* the direction this frame: the measured map's line of the table, else r_rt_sun_angles, else the default */
static void
RM_RTSun_Angles(float *pitch, float *yaw)
{
	RM_RTSun_AnglesOf(RM_RTSun_Line(sun_entry, sun_entry_low), pitch, yaw);
}

/* the map's sky share and its line of the table, once a map */
static void
RM_RTSun_Measure(void)
{
	const model_t *wm = r_worldmodel;
	const rm_world_t *w = wm->world;
	char key[RM_RTSUN_MAPNAME + 1];
	double sky = 0, total = 0;

	sun_world = w;
	sun_line[0] = '\0';
	sun_pending = 0;
	Q_strlcpy(sun_map, wm->name, sizeof(sun_map));
	sun_sky_ok = 0;
	sun_entry = sun_entry_low = NULL;

	if (rm_rtsun_map_key(wm->name, key, sizeof(key)))
	{
		sun_entry = rm_rtsun_table_find(sun_table, sun_ntable, key);
		sun_entry_low = rm_rtsun_table_find_low(sun_table, sun_ntable, key);
	}
	else
	{
		Q_strlcpy(key, "?", sizeof(key));
	}

	/* the world's own faces (the first model's range), the brush entities' left out */
	if ((wm->numsubmodels < 1) || !rm_rtsun_sky_area(w->recs, (long)w->size.surfs, w->verts, w->size.verts, w->indices,
			w->size.indices, (unsigned long)wm->submodels[0].firstindex, (unsigned long)wm->submodels[0].numindices,
			&sky, &total))
	{
		snprintf(sun_line, sizeof(sun_line), "ref_metal: rt sun: %s: the world's faces cannot be measured; no sun", key);
		sun_pending = 1;
		return;
	}

	sun_sky_ok = rm_rtsun_sky_enough(sky, total);

	/* the angles and the line are made when the sun is asked: a sun-off player's log has neither */
	Q_strlcpy(sun_key, key, sizeof(sun_key));
	sun_sky_area = sky;
	sun_total_area = total;
	sun_pending = 1;
}

/* FIX416: the answer for the menu, which cannot see the map: r_rt_sun_sky is the renderer's, a written value is put back */
static void
RM_RTSun_PublishSky(int ok)
{
	if (r_rt_sun_sky && ((r_rt_sun_sky->value != (float)ok) || r_rt_sun_sky->modified))
	{
		ri.Cvar_Set("r_rt_sun_sky", ok ? "1" : "0");
		r_rt_sun_sky->modified = false;
	}
}

/* 1 when the map has at least 2 % sky; measured on the first call a map */
static int
RM_RTSun_SkyOk(void)
{
	if (!r_worldmodel || !r_worldmodel->world)
	{
		RM_RTSun_PublishSky(1);
		return 0;
	}

	if ((sun_world != r_worldmodel->world) || strcmp(sun_map, r_worldmodel->name))
	{
		RM_RTSun_Measure();
	}

	/* the map's line is said once, when the sun is first asked on it (the log is the sun-off player's own) */
	if (sun_pending && r_rt_sun && (rm_rt_wanted(RM_Effect(r_rt_sun), sun_device) ||
			rm_rtsun_on(RM_Effect(r_rt_sun), sun_device, r_fullbright->value)))
	{
		char line[RM_STATS_LINE];
		float pitch, yaw;

		sun_pending = 0;

		if (sun_line[0])
		{
			R_Printf(PRINT_ALL, "%s\n", sun_line);
			sun_line[0] = '\0';
		}
		else
		{
			RM_RTSun_Angles(&pitch, &yaw);

			if (rm_rtsun_map_format(sun_key, sun_sky_area, sun_total_area,
					RM_RTSun_Line(sun_entry, sun_entry_low) != NULL, pitch, yaw, line,
					sizeof(line)))
			{
				R_Printf(PRINT_REPORT, "%s\n", line);
			}
		}
	}

	RM_RTSun_PublishSky(sun_sky_ok);
	return sun_sky_ok;
}

/*
 * The sun's ask for the frame's ray-tracing scene (RM_RT_Wanted, the map
 * load's RM_RT_MapLoaded and the scene's keep flag): none on a map under
 * 2 % sky, so nothing is built or kept for it there. The map is measured
 * for every world view (FIX416, RM_RTSun_Frame); its line is printed once
 * the sun is asked.
 */
int
RM_RTSun_Wanted(void)
{
	return r_rt_sun && rm_rt_wanted(RM_Effect(r_rt_sun), sun_device) &&
		rm_rtsun_wanted(RM_Effect(r_rt_sun), sun_device, RM_RTSun_SkyOk());
}

int
RM_RTSun_Waits(void)
{
	return !r_worldmodel && r_rt_sun && rm_rtsun_wanted(RM_Effect(r_rt_sun), sun_device, 1);
}

/*
 * FIX519: 1 when Frame traces fd once its scene is built; a pass not
 * opened yet is taken to open (as RM_RTDir_Will). Under 2 % sky never:
 * nothing opens, the view keeps its path, the frame is the effect off's.
 */
int
RM_RTSun_Will(const refdef_t *fd)
{
	return r_rt_sun && rm_rtsun_on(RM_Effect(r_rt_sun), sun_device, r_fullbright->value) && fd &&
		!(fd->rdflags & RDF_NOWORLDMODEL) && RM_RTSun_SkyOk() && !sun_refused;
}

void
RM_RTSun_Frame(const refdef_t *fd, int scene_ready)
{
	rm_rtsun_stats_t st[RMB_FRAMES_IN_FLIGHT];
	int i, n;

	/* no view survives from an earlier frame: only RM_RTSun_View, before this frame's raster, hands one over */
	sun_active = sun_viewed = 0;
	rmb_rtsun_set_view(NULL);

	/* FIX416: the menu's answer needs the map's sky whatever the switch and the presentation in force say */
	if (!fd || !(fd->rdflags & RDF_NOWORLDMODEL))
	{
		(void)RM_RTSun_SkyOk();
	}

	if (RM_RTSun_Will(fd) && scene_ready)
	{
		if (!sun_opened)
		{
			char err[256];

			sun_opened = rmb_rtsun_open(err, sizeof(err));

			if (!sun_opened)
			{
				sun_refused = 1;
				R_Printf(PRINT_ALL, "ref_metal: rt sun: %s; no sun\n", err);
			}
		}

		sun_active = sun_opened;
	}

	if (sun_opened && !RM_RTSun_Wanted())
	{
		/* turned off, or a map under 2 % sky (one opened on an earlier map): nothing kept */
		rmb_rtsun_close();
		sun_opened = 0;
	}

	if (!sun_opened)
	{
		return;
	}

	n = rmb_rtsun_stats(st, RMB_FRAMES_IN_FLIGHT);

	/*
	 * TASK126: a world view whose sun history reset for r_rt_sun_scale (the
	 * back end's take, rm_rtt_hist_take_at). The model view and a change of
	 * fov never reach it: the one takes no sun, the other is no divisor.
	 */
	if (rmb_rtsun_scale_reset() && r_rt_stats_ref && (r_rt_stats_ref->value >= 1))
	{
		char line[RM_STATS_LINE];

		if (rm_rtt_scale_line_format("sun", line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}

	/* TASK126 slice 6: the upsample's size-change line (r_rt_stats 1) and the map summary's totals */
	for (i = 0; i < n; i++)
	{
		RM_RT_UpFrame(RM_RT_UP_SUN, st[i].frame, st[i].div, st[i].tw, st[i].th, st[i].w, st[i].h, st[i].fallbacks);
	}

	for (i = 0; i < n && r_rt_stats_ref && (r_rt_stats_ref->value >= 2); i++)
	{
		char line[RM_STATS_LINE];

		if (rm_rtsun_stats_format(&st[i], line, sizeof(line)))
		{
			R_Printf(PRINT_ALL, "%s\n", line);
		}
	}
}

int
RM_RTSun_Active(void)
{
	return sun_active;
}

/* only a view that was handed over is traced and shown */
int
RM_RTSun_ShowOnly(void)
{
	return sun_active && sun_viewed && r_rt_sun_show && rm_rtsun_show(r_rt_sun_show->value);
}

/* TASK190 slice 3: the view is asked for, whether or not this frame traces it yet (rm_main.c sizes the scaler before Frame) */
int
RM_RTSun_ShowAsked(void)
{
	return RM_RTSun_Wanted() && r_rt_sun_show && rm_rtsun_show(r_rt_sun_show->value);
}

/*
 * TASK420: 1 when no sun ray from a pixel of this view can meet the sky,
 * by the map's visibility data, so that the kernel shadows each such
 * pixel without its ray (rm_rtsun_view_t's dir[3]).
 *
 * A lit pixel's ray runs from the pixel's point through open leaves to a
 * sky face. The pixel is seen from the eye, so its leaf is in the PVS of
 * the eye's cluster (of either, at a water plane, as R_MarkLeaves) and
 * its box meets the frustum. The ray is a line of sight, so the sky
 * face's leaf is in the PVS of the pixel's cluster, unless the ray
 * crosses contents that end the compiler's sight and not the ray: a
 * liquid, a window, mist (the visible contents but solid). Then the last
 * leaf before them touches such a leaf. Call a leaf marked when it has a
 * sky face, has such contents, or touches a leaf that has. The ray
 * meets a marked leaf that its own leaf's cluster sees, and that leaf
 * lies where the ray goes: in the sweep of the pixel's leaf toward the
 * sun (the boxes' spans overlap on two axes across the sun's direction,
 * and the marked one reaches at least as far along it). A leaf with such
 * a marked leaf "may see the sky"; the view cannot when no leaf in the
 * eye's PVS and the frustum may. Without visibility data, with r_novis
 * or r_lockpvs, with the eye outside every cluster, or with a sky face on
 * a brush entity of the frame, the answer is 0, and every ray is cast.
 */
#define SUN_SKY_ODD (CONTENTS_WINDOW | CONTENTS_AUX | CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_WATER | CONTENTS_MIST)
/*
 * The most steps a map's load, or another direction of the sun, may cost: the faces of the leaves, the box tests and the
 * bytes of the visibility rows (rm_decompress_vis reads two for each at the most), all in one sum. Above it the map has no answer (0). A step is some nanoseconds.
 */
#define SUN_SKY_WORK 80000000.0
#define SUN_SKY_ROOM 1.0f           /* the boxes are whole units: a unit of room in every compare */

static const model_t *sun_sky_model;
static int sun_sky_seq;
static int sun_sky_have;                    /* the map has an answer */
static float sun_sky_axes[3][3];            /* two unit axes across the direction the answers below are for, and it */
#define SUN_MARK_SKY 1              /* the leaf has a sky face */
#define SUN_MARK_ODD 2              /* it has such contents */
#define SUN_MARK_AT 4               /* it touches a leaf that has */
#define SUN_MARK_WARP 8             /* it has a warped face (the water's test below; no mark of the sky's) */
static byte sun_sky_mark[MAX_MAP_LEAFS];    /* a leaf's marks */
static int sun_sky_list[MAX_MAP_LEAFS];     /* the marked leaves that have a cluster */
static int sun_sky_nlist;
static float sun_sky_span[MAX_MAP_LEAFS][6];    /* their boxes' spans on the three axes: least and greatest, an axis a pair */
static byte sun_sky_sees[MAX_MAP_LEAFS];    /* a leaf, for the direction of sun_sky_axes: 1 it cannot see the sky, 2 it may */

/*
 * The marks are of no map: the next question asks its own. A renderer
 * start calls it (RM_RTSun_Init): it sets registration_sequence back, and
 * the world is always the same slot of the models, so the two name a map
 * within one start only.
 */
static void
RM_RTSun_SkyForget(void)
{
	sun_sky_model = NULL;
	sun_sky_seq = 0;
	sun_sky_have = 0;
	sun_sky_nlist = 0;
	sun_sky_axes[2][0] = sun_sky_axes[2][1] = sun_sky_axes[2][2] = 0.0f;
}

/* a face of the sky; a warped one */
static int
RM_RTSun_FaceSky(const msurface_t *s)
{
	return s->texinfo && (s->texinfo->flags & SURF_SKY);
}

static int
RM_RTSun_FaceWarp(const msurface_t *s)
{
	return (s->flags & SURF_DRAWTURB) || (s->texinfo && (s->texinfo->flags & SURF_WARP));
}

/* 1 when a brush entity of the frame has such a face, or faces that cannot be read: it moves, so no leaf's marks hold it */
static int
RM_RTSun_EntityHas(int (*face)(const msurface_t *s))
{
	int i, k;

	for (i = 0; i < r_newrefdef.num_entities; i++)
	{
		const model_t *e = r_newrefdef.entities[i].model;

		if (!e || (e->type != mod_brush) || (e == r_worldmodel))
		{
			continue;
		}

		if (!e->surfaces || (e->firstmodelsurface < 0) || (e->nummodelsurfaces < 0))
		{
			return 1;
		}

		for (k = 0; k < e->nummodelsurfaces; k++)
		{
			if (face(&e->surfaces[e->firstmodelsurface + k]))
			{
				return 1;
			}
		}
	}

	return 0;
}

static void
RM_RTSun_SkyBuild(const model_t *m)
{
	int i, j, n, odd = 0;
	double work = 0;

	RM_RTSun_SkyForget();

	sun_sky_model = m;
	sun_sky_seq = registration_sequence;

	if (!m || !m->vis || !m->leafs || (m->numleafs < 1) || (m->numleafs > MAX_MAP_LEAFS))
	{
		return;
	}

	n = m->vis->numclusters;

	if ((n < 1) || (n > MAX_MAP_LEAFS))
	{
		return;
	}

	/* every leaf's faces are looked at once, and its visibility row is read once a direction (RM_RTSun_SkyAsk) */
	for (i = 0; i < m->numleafs; i++)
	{
		work += (double)m->leafs[i].nummarksurfaces + (double)((n + 7) >> 3);
	}

	if (work > SUN_SKY_WORK)
	{
		return;
	}

	memset(sun_sky_mark, 0, (size_t)m->numleafs);
	memset(sun_sky_sees, 0, (size_t)m->numleafs);

	for (i = 0; i < m->numleafs; i++)
	{
		const mleaf_t *l = &m->leafs[i];
		unsigned k;
		int f = (l->contents & SUN_SKY_ODD) ? SUN_MARK_ODD : 0;

		odd += (f != 0);

		for (k = 0; k < l->nummarksurfaces; k++)
		{
			const msurface_t *s = l->firstmarksurface[k];

			if (s && RM_RTSun_FaceSky(s))
			{
				f |= SUN_MARK_SKY;
			}

			if (s && RM_RTSun_FaceWarp(s))
			{
				f |= SUN_MARK_WARP;
			}
		}

		sun_sky_mark[i] = (byte)f;
	}

	work += (double)odd * (double)m->numleafs;

	if (work > SUN_SKY_WORK)
	{
		return;
	}

	/* the leaves that touch a leaf of such contents */
	for (i = 0; (i < m->numleafs) && odd; i++)
	{
		const mleaf_t *a = &m->leafs[i];

		if (!(a->contents & SUN_SKY_ODD))
		{
			continue;
		}

		for (j = 0; j < m->numleafs; j++)
		{
			const mleaf_t *b = &m->leafs[j];

			if (!(sun_sky_mark[j] & SUN_MARK_AT) && (a->minmaxs[0] - SUN_SKY_ROOM <= b->minmaxs[3]) &&
				(b->minmaxs[0] - SUN_SKY_ROOM <= a->minmaxs[3]) && (a->minmaxs[1] - SUN_SKY_ROOM <= b->minmaxs[4]) &&
				(b->minmaxs[1] - SUN_SKY_ROOM <= a->minmaxs[4]) && (a->minmaxs[2] - SUN_SKY_ROOM <= b->minmaxs[5]) &&
				(b->minmaxs[2] - SUN_SKY_ROOM <= a->minmaxs[5]))
			{
				sun_sky_mark[j] |= SUN_MARK_AT;
			}
		}
	}

	for (i = 0; i < m->numleafs; i++)
	{
		if ((sun_sky_mark[i] & (SUN_MARK_SKY | SUN_MARK_ODD | SUN_MARK_AT)) && (m->leafs[i].cluster >= 0) &&
			(m->leafs[i].cluster < n))
		{
			sun_sky_list[sun_sky_nlist++] = i;
		}
	}

	/* every leaf is asked once a direction, against every listed one */
	work += (double)sun_sky_nlist * (double)m->numleafs;

	if (work > SUN_SKY_WORK)
	{
		return;
	}

	sun_sky_have = 1;
}

/* leaf i of m may see the sky: 2, else 1 (Mod_ClusterPVS's row is its own, so the caller holds no other) */
static byte
RM_RTSun_SkyAsk(const model_t *m, int i)
{
	{
		const mleaf_t *l = &m->leafs[i];
		const byte *vis = Mod_ClusterPVS(l->cluster, m);
		float lo[3], hi[3];
		int k, j, y = 0;

		for (k = 0; k < 3; k++)
		{
			rm_rtsun_span(l->minmaxs, sun_sky_axes[k], &lo[k], &hi[k]);
		}

		for (j = 0; (j < sun_sky_nlist) && !y; j++)
		{
			const mleaf_t *f = &m->leafs[sun_sky_list[j]];
			const float *fs = sun_sky_span[j];

			if ((f->cluster != l->cluster) && !(vis[f->cluster >> 3] & (1 << (f->cluster & 7))))
			{
				continue;
			}

			y = rm_rtsun_swept(lo, hi, fs, SUN_SKY_ROOM);
		}

		return (byte)(y ? 2 : 1);
	}
}

/* dir: the unit vector toward the sun */
static int
RM_RTSun_NoSky(const float *dir)
{
	const model_t *m = r_worldmodel;
	static byte row[MAX_MAP_LEAFS / 8];
	int pass, i, n;

	if (!m || !m->vis || r_novis->value || r_lockpvs->value || (r_viewcluster < 0))
	{
		return 0;
	}

	if ((m != sun_sky_model) || (registration_sequence != sun_sky_seq))
	{
		RM_RTSun_SkyBuild(m);
	}

	/* a sun ray that meets a sky face of a brush entity lights its pixel as the world's do (rm_rtsun_hit) */
	if (!sun_sky_have || RM_RTSun_EntityHas(RM_RTSun_FaceSky))
	{
		return 0;
	}

	/* another direction: two axes across it, and every leaf asked again */
	if ((dir[0] != sun_sky_axes[2][0]) || (dir[1] != sun_sky_axes[2][1]) || (dir[2] != sun_sky_axes[2][2]))
	{
		vec3_t d, u, v;

		VectorCopy(dir, d);

		if (!(VectorNormalize(d) > 0.5f))
		{
			return 0;
		}

		PerpendicularVector(u, d);
		CrossProduct(d, u, v);
		VectorNormalize(u);
		VectorNormalize(v);
		VectorCopy(u, sun_sky_axes[0]);
		VectorCopy(v, sun_sky_axes[1]);
		VectorCopy(dir, sun_sky_axes[2]);
		n = m->vis->numclusters;

		/* every leaf's answer for this direction, here and not in the frames that first see it */
		for (i = 0; i < sun_sky_nlist; i++)
		{
			for (pass = 0; pass < 3; pass++)
			{
				rm_rtsun_span(m->leafs[sun_sky_list[i]].minmaxs, sun_sky_axes[pass], &sun_sky_span[i][2 * pass],
						&sun_sky_span[i][2 * pass + 1]);
			}
		}

		for (i = 0; i < m->numleafs; i++)
		{
			const int cl = m->leafs[i].cluster;

			sun_sky_sees[i] = ((cl < 0) || (cl >= n)) ? 1 : RM_RTSun_SkyAsk(m, i);
		}
	}

	n = m->vis->numclusters;

	for (pass = 0; pass < 2; pass++)
	{
		const int c = pass ? r_viewcluster2 : r_viewcluster;

		if (pass && (c == r_viewcluster))
		{
			break;
		}

		if ((c < 0) || (c >= n))
		{
			return 0;
		}

		memcpy(row, Mod_ClusterPVS(c, m), (size_t)(n + 7) >> 3);

		for (i = 0; i < m->numleafs; i++)
		{
			mleaf_t *l = &m->leafs[i];
			const int cl = l->cluster;

			if ((cl < 0) || (cl >= n) || !(row[cl >> 3] & (1 << (cl & 7))))
			{
				continue;
			}

			if (r_cull->value && R_CullBox(l->minmaxs, l->minmaxs + 3, frustum))
			{
				continue;
			}

			if (sun_sky_sees[i] != 1)
			{
				return 0;
			}
		}
	}

	return 1;
}

/*
 * TASK420: 1 when no pixel of this view can show water, for the
 * reflections' pass (RM_RTW_View): the water's search of the picture
 * then finds nothing. A pixel of the map's water, opaque or
 * translucent, lies on a warped face or on the side of a liquid: the
 * leaf the eye's sight reaches it through is in the eye's PVS and the
 * frustum, and has that face, or such contents, or touches a leaf that
 * has. A brush entity's water moves with it, so any brush entity of the
 * frame with a warped face answers 0. The marks are the sky test's.
 */
int
RM_RTSun_ViewNoWater(void)
{
	const model_t *m = r_worldmodel;
	static byte row[MAX_MAP_LEAFS / 8];
	int pass, i, n;

	if (!m || !m->vis || r_novis->value || r_lockpvs->value || (r_viewcluster < 0))
	{
		return 0;
	}

	if ((m != sun_sky_model) || (registration_sequence != sun_sky_seq))
	{
		RM_RTSun_SkyBuild(m);
	}

	if (!sun_sky_have)
	{
		return 0;
	}

	if (RM_RTSun_EntityHas(RM_RTSun_FaceWarp))
	{
		return 0;
	}

	n = m->vis->numclusters;

	for (pass = 0; pass < 2; pass++)
	{
		const int c = pass ? r_viewcluster2 : r_viewcluster;

		if (pass && (c == r_viewcluster))
		{
			break;
		}

		if ((c < 0) || (c >= n))
		{
			return 0;
		}

		memcpy(row, Mod_ClusterPVS(c, m), (size_t)(n + 7) >> 3);

		for (i = 0; i < m->numleafs; i++)
		{
			mleaf_t *l = &m->leafs[i];
			const int cl = l->cluster;

			if (!(sun_sky_mark[i] & (SUN_MARK_ODD | SUN_MARK_AT | SUN_MARK_WARP)) || (cl < 0) || (cl >= n) ||
				!(row[cl >> 3] & (1 << (cl & 7))))
			{
				continue;
			}

			if (r_cull->value && R_CullBox(l->minmaxs, l->minmaxs + 3, frustum))
			{
				continue;
			}

			return 0;
		}
	}

	return 1;
}

void
RM_RTSun_View(const rm_view_t *view)
{
	rm_rtsun_view_t v;
	float pitch, yaw, dir[3], sky[3], means[6][3];
	int have[6], w, h, acc;

	sun_viewed = 0;

	if (!sun_active)
	{
		return;
	}

	/* everything the trace needs that can fail, before the raster: the view's inverse and the outputs */
	RM_GB_TargetSize(&w, &h);
	RM_RTSun_Angles(&pitch, &yaw);
	rm_rtsun_dir(pitch, yaw, dir);
	RM_SkyMeans(means, have);
	rm_rtsun_sky_color((const float (*)[3])means, have, sky);

	if (!rm_rtsun_view(view->proj, view->world, &view->vp, r_newrefdef.vieworg, gl_znear->value, dir, sky,
			rm_rtsun_scale(RM_Effect(r_rt_sunscale)), rm_rtsun_floor(RM_Effect(r_rt_sunfloor)),
			(unsigned)rm_rtsun_show(r_rt_sun_show->value), &v))
	{
		rmb_rtsun_set_view(NULL);
		return;
	}

	/* TASK126: the size the sun traces at, a share of the render size; at 1 the stock trace */
	v.div = mtl_rtup_div(RM_Effect(r_rt_sun_scale));

	/* TASK420: no ray where none can meet the sky */
	v.dir[3] = RM_RTSun_NoSky(dir) ? 1.0f : 0.0f;

	if (!rmb_rtsun_prepare((unsigned long)w, (unsigned long)h, v.div))
	{
		rmb_rtsun_set_view(NULL);
		return;
	}

	rmb_rtsun_set_view(&v);
	/* the histories at the traced size: the render size at divisor 1 */
	acc = rmb_rtsun_temporal(RM_RTT_ViewFor(view), (unsigned long)mtl_rtup_size((unsigned)w, v.div),
			(unsigned long)mtl_rtup_size((unsigned)h, v.div));
	sun_viewed = 1;

	/* TASK25: the rays in a fragment pass, or the compute dispatch, as the back end took it; RM_RTSun_Drawn says which */
	{
		int why = RM_RTG_STAGE_WHY_OFF;
		const int asked = rm_rtg_stage_sun(RM_RT_StageAsked(), sun_path, v.div, acc, &why);
		const int ready = rmb_rtsun_set_stage(asked == RM_RTG_STAGE_RENDER);
		const int stage = rm_rtg_stage_taken(asked, ready, &why);

		sun_stage = stage;
		sun_why = why;
	}
}

/* the line of the view's stage, when it changes, after the resolve, as the shadows' (FIX362) */
void
RM_RTSun_Drawn(void)
{
	const int key = rm_rtg_stage_key(sun_stage, sun_why, 1);
	char line[RM_STATS_LINE];

	if (!sun_viewed || !rm_rtg_stage_due(sun_stage, rmb_rtsun_ran(), key, sun_stage_said))
	{
		return;
	}

	sun_stage_said = key;

	if (rm_rtg_stage_sun_format(sun_stage, sun_why, line, sizeof(line)))
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}
}

void
RM_RTSun_Primary(float *dir, float *sun)
{
	const rm_rtsun_entry_t *entry = NULL;
	char key[RM_RTSUN_MAPNAME + 1];
	float pitch, yaw, sky[3], means[6][3];
	int have[6], i;

	/* the map in use's line of the table, looked up here: sun_entry is the one RT2 measured, while r_rt_sun ran */
	if (r_worldmodel && rm_rtsun_map_key(r_worldmodel->name, key, sizeof(key)))
	{
		entry = RM_RTSun_Line(rm_rtsun_table_find(sun_table, sun_ntable, key),
				rm_rtsun_table_find_low(sun_table, sun_ntable, key));
	}

	RM_RTSun_AnglesOf(entry, &pitch, &yaw);
	rm_rtsun_dir(pitch, yaw, dir);
	RM_SkyMeans(means, have);
	rm_rtsun_sky_color((const float (*)[3])means, have, sky);

	for (i = 0; i < 3; i++)
	{
		sun[i] = sky[i] * rm_rtsun_scale(RM_Effect(r_rt_sunscale));
	}
}
