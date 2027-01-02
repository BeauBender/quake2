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
 * The pure part of ref_metal's hardware gate for ray tracing (RT8,
 * TASK60): header/rm_rtgate.h says what each function does;
 * tests/metal/rm_rtgate_test.c holds them.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "header/rmb.h"
#include "header/rm_rtgate.h"
#include "header/rm_rtfx.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_rtao_math.h"   /* MTL_RTAO_DIV_MAX: the effect scales' largest divisor */

/* rmb_caps_t.families: the range is the device probe's, one constant (FIX251) */
#define RTG_FAMILY_FIRST RMB_FAMILY_FIRST
#define RTG_FAMILY_LAST RMB_FAMILY_LAST
_Static_assert(RTG_FAMILY_LAST == RMB_FAMILY_LAST, "the gate reads the families the probe asks for");

rm_rtg_t
rm_rtg_decide(unsigned families, int raytracing, int raytracing_render)
{
	rm_rtg_t g;
	int n;

	g.family = 0;

	for (n = RTG_FAMILY_FIRST; n <= RTG_FAMILY_LAST; n++)
	{
		if (families & (1u << (n - 1)))
		{
			g.family = n;
		}
	}

	g.path = RM_RTG_NONE;
	g.why = RM_RTG_WHY_OK;

	if (g.family == 0)
	{
		g.why = RM_RTG_WHY_NOFAMILY;
	}
	else if (!raytracing)
	{
		g.why = RM_RTG_WHY_NORT;
	}
	else if (g.family < RM_RTG_COMPUTE_FAMILY)
	{
		g.why = RM_RTG_WHY_FAMILY;
	}
	else if ((g.family >= RM_RTG_RENDER_FAMILY) && raytracing_render)
	{
		g.path = RM_RTG_RENDER;
	}
	else
	{
		g.path = RM_RTG_COMPUTE;
	}

	return g;
}

int
rm_rtg_traces(const rm_rtg_t *g)
{
	return g->path != RM_RTG_NONE;
}

const char *
rm_rtg_why_text(int why)
{
	switch (why)
	{
		case RM_RTG_WHY_NOFAMILY:
			return "no Apple GPU family reported";
		case RM_RTG_WHY_NORT:
			return "no supportsRaytracing";
		case RM_RTG_WHY_FAMILY:
			return "supportsRaytracing below apple6";
		default:
			return "";
	}
}

/* snprintf into buf: 1 when it fits, else 0 with buf empty */
static int
rtg_put(int n, char *buf, size_t len)
{
	if ((n < 0) || ((size_t)n >= len))
	{
		buf[0] = '\0';
		return 0;
	}

	return 1;
}

int
rm_rtg_format(const rm_rtg_t *g, char *buf, size_t len)
{
	if (len == 0)
	{
		return 0;
	}

	/* the decision stays three-way for TASK25 (TASK61): the compute passes run there too by default, and
	   r_rt_stage 1 moves every effect's queries to fragments, so the line names the default's path */
	if (g->path == RM_RTG_RENDER)
	{
		return rtg_put(snprintf(buf, len,
				"ref_metal: ray tracing: compute path (apple%d, supportsRaytracing; render-stage available: r_rt_stage 1 for the shadows, the AO, the sun and the water)",
				g->family), buf, len);
	}

	if (g->path == RM_RTG_COMPUTE)
	{
		return rtg_put(snprintf(buf, len, "ref_metal: ray tracing: compute path (apple%d, supportsRaytracing)", g->family),
				buf, len);
	}

	if (g->family == 0)
	{
		return rtg_put(snprintf(buf, len, "ref_metal: ray tracing: none (%s); the ray-tracing effects read 0",
				rm_rtg_why_text(g->why)), buf, len);
	}

	return rtg_put(snprintf(buf, len, "ref_metal: ray tracing: none (apple%d: %s); the ray-tracing effects read 0",
			g->family, rm_rtg_why_text(g->why)), buf, len);
}

int
rm_rtg_reset_format(const char *name, const rm_rtg_t *g, char *buf, size_t len)
{
	if (len == 0)
	{
		return 0;
	}

	return rtg_put(snprintf(buf, len, "ref_metal: %s reads 0: no ray tracing on this device (%s)", name,
			rm_rtg_why_text(g->why)), buf, len);
}

int
rm_rtg_scales_format(const rm_rtg_t *g, char *buf, size_t len)
{
	if (len == 0)
	{
		return 0;
	}

	if (rm_rtg_traces(g))
	{
		buf[0] = '\0';
		return 0;
	}

	return rtg_put(snprintf(buf, len, "ref_metal: ray tracing: none on this device: the effect scales do nothing"),
			buf, len);
}

int
rm_rtg_stage(float asked, int path, unsigned div, int show, int *why)
{
	int w = RM_RTG_STAGE_WHY_OK;

	/* a value that is not finite is 0 (a NaN compares false): not asked */
	if (!(asked >= 1.0f) || !isfinite(asked))
	{
		w = RM_RTG_STAGE_WHY_OFF;
	}
	else if (path != RM_RTG_RENDER)
	{
		w = RM_RTG_STAGE_WHY_DEVICE;
	}
	/* slice 3: below scale 1 the render stage's pass at the effect size; a divisor outside 1 to 3 has none */
	else if ((div < 1) || (div > MTL_RTAO_DIV_MAX))
	{
		w = RM_RTG_STAGE_WHY_SCALE;
	}
	else if (show)
	{
		w = RM_RTG_STAGE_WHY_SHOW;
	}

	if (why)
	{
		*why = w;
	}

	return (w == RM_RTG_STAGE_WHY_OK) ? RM_RTG_STAGE_RENDER : RM_RTG_STAGE_COMPUTE;
}

int
rm_rtg_stage_ao(float asked, int path, unsigned div, int ao_dn, int ao_acc, int ao_show, int sun, int rts, int *why)
{
	int w = RM_RTG_STAGE_WHY_OK;

	/* the shadows' rule for the request, the device and the scale; then the AO's own, in their order */
	if (rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER)
	{
		if (ao_dn)
		{
			w = RM_RTG_STAGE_WHY_DENOISE;
		}
		else if (ao_acc)
		{
			w = RM_RTG_STAGE_WHY_TEMPORAL;
		}
		else if (ao_show)
		{
			w = RM_RTG_STAGE_WHY_SHOW;
		}
		/* slice 3: below divisor 1 the pass's upsample writes the light texture before the sun or the shadows read it */
		else if (sun && (div == 1))
		{
			w = RM_RTG_STAGE_WHY_SUN;
		}
		else if (rts && (div == 1))
		{
			w = RM_RTG_STAGE_WHY_SHADOWS;
		}
	}

	if (why)
	{
		*why = w;
	}

	return (w == RM_RTG_STAGE_WHY_OK) ? RM_RTG_STAGE_RENDER : RM_RTG_STAGE_COMPUTE;
}

/* TASK25: the water's has no condition but the request, the device and the scale (header/rm_rtgate.h says why) */
int
rm_rtg_stage_water(float asked, int path, unsigned div, int *why)
{
	return rm_rtg_stage(asked, path, div, 0, why);
}

/* TASK25 slice 2: the sun's, the shadows' rule and RT7's accumulation (header/rm_rtgate.h says why no other) */
int
rm_rtg_stage_sun(float asked, int path, unsigned div, int acc, int *why)
{
	int w = RM_RTG_STAGE_WHY_OK;

	if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)
	{
		w = RM_RTG_STAGE_WHY_TEMPORAL;
	}

	if (why)
	{
		*why = w;
	}

	return (w == RM_RTG_STAGE_WHY_OK) ? RM_RTG_STAGE_RENDER : RM_RTG_STAGE_COMPUTE;
}

int
rm_rtg_stage_taken(int stage, int ready, int *why)
{
	if (stage != RM_RTG_STAGE_RENDER)
	{
		return RM_RTG_STAGE_COMPUTE;
	}

	/*
	 * the rule asked for it and the back end did not take it: the compute
	 * dispatch runs, and the line says why (slice 2: a closed pass is not a
	 * refusal, which is said on stderr)
	 */
	if (ready != RM_RTG_STAGE_READY_YES)
	{
		if (why)
		{
			*why = (ready == RM_RTG_STAGE_READY_CLOSED) ? RM_RTG_STAGE_WHY_CLOSED : RM_RTG_STAGE_WHY_REFUSED;
		}

		return RM_RTG_STAGE_COMPUTE;
	}

	return RM_RTG_STAGE_RENDER;
}

int
rm_rtg_stage_due(int stage, int ran, int key, int said)
{
	return (key != said) && (ran == stage);
}

/* a reason's text; fx, the effect ("shadows", "ao", "sun" or "water"), names its cvars for the scale and the view */
static const char *
rtg_stage_why_text(const char *fx, int why, char *name, size_t nlen)
{
	switch (why)
	{
		case RM_RTG_STAGE_WHY_DEVICE:
			return "no render-stage ray tracing on this device (apple9 and supportsRaytracingFromRender)";
		case RM_RTG_STAGE_WHY_SCALE:
			/* the range is the rule's: 1 to MTL_RTAO_DIV_MAX */
			snprintf(name, nlen, "r_rt_%s_scale's divisor is not 1 to %d", fx, MTL_RTAO_DIV_MAX);
			return name;
		case RM_RTG_STAGE_WHY_TEMPORAL:
			return "r_rt_temporal accumulates in the compute pass";
		case RM_RTG_STAGE_WHY_SHOW:
			snprintf(name, nlen, "r_rt_%s_show is drawn from the compute pass", fx);
			return name;
		case RM_RTG_STAGE_WHY_REFUSED:
			return "the render stage's pass was refused; the reason is on stderr";
		case RM_RTG_STAGE_WHY_CLOSED:
			return "the pass is not open";
		case RM_RTG_STAGE_WHY_DENOISE:
			return "the AO's denoiser runs in the compute pass";
		case RM_RTG_STAGE_WHY_SUN:
			return "r_rt_sun adds its term to the AO's light before the lighting resolve";
		case RM_RTG_STAGE_WHY_SHADOWS:
			return "the shadows' compute resolve reads the AO's light";
		default:
			return "";
	}
}

/* slice 4: the ending of the shadows' render line while r_rt_temporal is above 0 (design section 4) */
#define RTG_STAGE_RT7_NOTE "; r_rt_temporal reads 0 for the shadows (no history on the render stage)"

/* the line of an effect (fx, "shadows", "ao", "sun" or "water"); rt7 (the shadows alone) ends the render line with the note */
static int
rtg_stage_line(const char *fx, int stage, int why, unsigned div, int rt7, char *buf, size_t len)
{
	char name[64];

	if (len == 0)
	{
		return 0;
	}

	/* slice 3: below divisor 1 the queries run in a fragment pass of their own at the effect size */
	if ((stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK))
	{
		return rtg_put(snprintf(buf, len, "ref_metal: rt %s: render stage (r_rt_stage 1): %s%s", fx,
				(div > 1) ? "the queries in a fragment pass at the effect size" : "the queries in the lighting resolve",
				rt7 ? RTG_STAGE_RT7_NOTE : ""), buf, len);
	}

	if (why == RM_RTG_STAGE_WHY_OFF)
	{
		return rtg_put(snprintf(buf, len, "ref_metal: rt %s: compute dispatch (r_rt_stage 0)", fx), buf, len);
	}

	return rtg_put(snprintf(buf, len, "ref_metal: rt %s: compute dispatch (r_rt_stage 1: %s)", fx,
			rtg_stage_why_text(fx, why, name, sizeof(name))), buf, len);
}

int
rm_rtg_stage_format(int stage, int why, unsigned div, char *buf, size_t len)
{
	return rtg_stage_line("shadows", stage, why, div, 0, buf, len);
}

int
rm_rtg_stage_ao_format(int stage, int why, unsigned div, char *buf, size_t len)
{
	return rtg_stage_line("ao", stage, why, div, 0, buf, len);
}

int
rm_rtg_stage_water_format(int stage, int why, char *buf, size_t len)
{
	/* TASK25: the pass's line at every divisor: 2 stands for any but the resolve's 1 */
	return rtg_stage_line("water", stage, why, 2, 0, buf, len);
}

int
rm_rtg_stage_sun_format(int stage, int why, char *buf, size_t len)
{
	return rtg_stage_line("sun", stage, why, 2, 0, buf, len);
}

int
rm_rtg_stage_key(int stage, int why, unsigned div)
{
	return stage * 16 + why + (((stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK) && (div > 1)) ? 256 : 0);
}

/* slice 4: the design's reading, RT7's history for the shadows off the render stage alone */
int
rm_rtg_stage_hist(int stage, int acc)
{
	return acc && (stage != RM_RTG_STAGE_RENDER);
}

int
rm_rtg_stage_rt7_format(int stage, int why, unsigned div, int rt7, char *buf, size_t len)
{
	/* the note ends the render line alone (rtg_stage_line) */
	return rtg_stage_line("shadows", stage, why, div, rt7, buf, len);
}

int
rm_rtg_stage_rt7_key(int stage, int why, unsigned div, int rt7)
{
	return rm_rtg_stage_key(stage, why, div) +
		((rt7 && (stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK)) ? 512 : 0);
}

int
rm_rtg_stage_in_resolve(int stage, unsigned div)
{
	return (stage == RM_RTG_STAGE_RENDER) && (div == 1);
}

/*
 * Every r_rt_* cvar of ref_metal, sorted by name. An effect switch (the
 * switch of a row of the effect table, rm_rtfx_is_switch: TASK179 keeps
 * the one list there) turns on a pass that traces rays, which a device
 * without ray tracing cannot run: it is forced to 0 there, so it reads
 * what the picture shows. Every other name is a setting, left as it
 * is: it tunes or views an effect and does
 * nothing while the effect is off, or it chooses a raster path that every
 * Metal GPU runs. RT11's r_metalfx_scale, when it lands, is a setting (it reads
 * 1 there, which RT11 does).
 */
static const char *const rtg_cvars[] = {
	/* TASK195's A/B side: an overlay of the tuning settings' values, which turns on no pass itself */
	"r_rt_ab",
	/* TASK433: whether the traced light's brightness follows the light in view, how far, toward what and between
	   which limits: read only while the direct light runs; they trace nothing */
	"r_rt_adapt",
	"r_rt_adapt_amount",
	"r_rt_adapt_contrast",
	"r_rt_adapt_goal",
	"r_rt_adapt_max",
	"r_rt_adapt_min",
	/* TASK426's light in the air, and its density, reach and strength, read only while it runs */
	"r_rt_air",
	"r_rt_air_density",
	"r_rt_air_reach",
	"r_rt_air_strength",
	/* RT5's ambient occlusion pass (TASK57): its rays are what it draws */
	"r_rt_ao",
	/* the AO's floor, ray length, rays, trace size and noise step: read only while r_rt_ao runs */
	"r_rt_ao_min",
	"r_rt_ao_range",
	"r_rt_ao_rays",
	"r_rt_ao_scale",
	"r_rt_ao_seed",
	/* the AO's development view: drawn only while the AO pass runs (RM_RTAO_Show) */
	"r_rt_ao_show",
	/* TASK194's read-only report of the gate's path for the menu: the renderer sets it, it traces nothing */
	"r_rt_available",
	/* TASK448: whether the player's own body stands in the traced scene for mirrors (1) and shadows (2), read only
	   under r_presentation 3: it adds one or two instances and traces no ray of its own */
	"r_rt_body",
	/* TASK440: the ripples of light under water, a ray a light for each pixel under it: read only while the direct
	   light runs */
	"r_rt_caustics",
	/* TASK113: the denoiser's selection (off, RT7's bilateral, MetalFX): it overlays r_rt_temporal and
	   r_metalfx and traces no ray itself */
	"r_rt_denoiser",
	/* TASK188's direct light of RT-primary (PM6): a ray each light in range and pixel, only under
	   r_presentation 3, whose overlay reads it 1 */
	"r_rt_direct",
	/* the bounce's scale (TASK189 slice 2), its fixed exposure, the sky ray's noise seed, its development view
	   and the sky light's scale (TASK189): read only while the direct light runs */
	"r_rt_direct_bounce",
	"r_rt_direct_exposure",
	/* TASK191 slice 2: whether the direct light lights the rastered models too (1) or leaves them stock-lit (0) */
	"r_rt_direct_models",
	"r_rt_direct_seed",
	"r_rt_direct_show",
	"r_rt_direct_sky",
	/* TASK443's dust in the light in the air, and its strength: read only while r_rt_air runs; its rays are the air's kind */
	"r_rt_dust",
	"r_rt_dust_strength",
	/* TASK173's preview grey: it replaces a lightmap sample on the G-buffer raster path, which every
	   Metal GPU runs, and traces nothing itself; left alone, it does nothing where the path is off */
	"r_rt_flatlight",
	/* RT2's G-buffer (TASK54): a raster path every Metal GPU runs, built and pinned on the VM; the
	   picture the same within one level, and no ray traced */
	"r_rt_gbuffer",
	/* the G-buffer's size, its images' view, the view's jitter: the raster path's, no ray traced */
	"r_rt_gbuffer_scale",
	"r_rt_gbuffer_show",
	/* TASK450: how much the glass of a monitor mirrors: a ray of the direct light's trace, which nothing runs without ray tracing */
	"r_rt_glass",
	/* TASK430's streaks of the lamps and blurred room on metal floors and walls, and its strength: rays of a world
	   pixel of a polished class in the direct light's kernel, read only while that runs; a setting, it turns on no pass */
	"r_rt_gloss",
	/* whether the view weapon enters the ray-traced scene, which no device without ray tracing builds */
	"r_rt_gunshadow",
	"r_rt_jitter_x",
	"r_rt_jitter_y",
	/* TASK433: the live returned light in the bounce's place, a few rays a world pixel, its strengths and its
	   rays: read only while the direct light runs */
	"r_rt_live",
	"r_rt_live_dlights",
	"r_rt_live_lightmap",
	"r_rt_live_rays",
	"r_rt_live_reach",
	"r_rt_live_scale",
	"r_rt_live_smooth",
	"r_rt_live_sun",
	/* TASK442: the models in the mirror on metal and in the water: read only while one of the two runs */
	"r_rt_mirror_models",
	/* TASK446: the mood of the Ray traced look, a pass over the finished view and colder light: it traces nothing */
	"r_rt_mood",
	"r_rt_mood_strength",
	/* RT2's depth and motion on the raster path (an upscaler's input), on any Metal GPU */
	"r_rt_motion",
	/* a check of the motion images, the raster path's */
	"r_rt_motion_test",
	/* TASK455: the strength of the light that the game's screens give the room, read only while the direct light runs */
	"r_rt_screens",
	/* RT3's dynamic-light shadows (TASK55): a ray each light and pixel */
	"r_rt_shadows",
	/* TASK126: the size the shadows trace at, a setting (its effect is off without ray tracing) */
	"r_rt_shadows_scale",
	/* the shadows' development view: drawn only while the shadow pass runs (RM_RTS_Show) */
	"r_rt_shadows_show",
	/* TASK61 slice 1: where the shadows' queries run (the compute dispatch, or the resolve on a render-stage
	   device), a setting: it traces no ray of its own, and does nothing while the shadows are off */
	"r_rt_stage",
	/* the structures' report: draws nothing, and without ray tracing builds nothing and says so once */
	"r_rt_stats",
	/* RT4's sun and sky shadow (TASK56): a ray each pixel toward the sun */
	"r_rt_sun",
	/* the sun's direction, development view, floor and strength: read only while r_rt_sun runs
	   (RM_RTSun_Show needs sun_active) */
	"r_rt_sun_angles",
	/* TASK447: whether the sun takes a map's low row of the table, read only where a sun is traced */
	"r_rt_sun_low",
	/* TASK126: the size the sun traces at, a setting (its effect is off without ray tracing) */
	"r_rt_sun_scale",
	"r_rt_sun_show",
	/* FIX416: read-only report of whether the map in view has sky for the sun, for the menu: it traces nothing */
	"r_rt_sun_sky",
	/* TASK447: the sun's width, which spreads the one sun ray of the direct light: read only while that runs */
	"r_rt_sun_soft",
	"r_rt_sunfloor",
	"r_rt_sunscale",
	/* RT7's temporal accumulation (TASK59): it blends what the effects traced and traces no ray itself;
	   read only while an effect it accumulates runs, RT-primary's light among them (TASK190), which no
	   presentation overlays: the user's value, or the water, whose reflections it blurs (slice 2b) */
	"r_rt_temporal",
	/* TASK110 slice 3a: RT7's converged reference, a running mean with no denoiser; read only where the
	   accumulation runs, and it traces no ray itself */
	"r_rt_temporal_reference",
	/* RT6's water reflections (TASK58): a ray each water pixel */
	"r_rt_water",
	/* the reflections' hit shading, tilt, blend and development view: read only while r_rt_water runs */
	"r_rt_water_hits",
	"r_rt_water_normal",
	"r_rt_water_reflect",
	/* TASK126: the size the reflections trace at, a setting (its effect is off without ray tracing) */
	"r_rt_water_scale",
	"r_rt_water_show",
	/* TASK462: whether a window's glass mirrors the room: a ray of the water's pass for a pixel of glass, read only
	   under r_presentation 3, and nothing without ray tracing */
	"r_rt_windows",
};

#define RTG_NCVARS ((int)(sizeof(rtg_cvars) / sizeof(rtg_cvars[0])))

int
rm_rtg_ncvars(void)
{
	return RTG_NCVARS;
}

const char *
rm_rtg_cvar(int i, int *effect)
{
	if ((i < 0) || (i >= RTG_NCVARS))
	{
		return NULL;
	}

	if (effect)
	{
		*effect = rm_rtfx_is_switch(rtg_cvars[i]);
	}

	return rtg_cvars[i];
}

int
rm_rtg_find(const char *name)
{
	int i;

	for (i = 0; name && (i < RTG_NCVARS); i++)
	{
		if (!strcmp(rtg_cvars[i], name))
		{
			return i;
		}
	}

	return -1;
}

const char *
rm_rtg_effect(int k)
{
	int i;

	for (i = 0; (k >= 0) && (i < RTG_NCVARS); i++)
	{
		if (rm_rtfx_is_switch(rtg_cvars[i]) && (k-- == 0))
		{
			return rtg_cvars[i];
		}
	}

	return NULL;
}

void
rm_rtg_state_reset(rm_rtg_state_t *s)
{
	memset(s, 0, sizeof(*s));
}

/* the same value: equal, or both not a number */
static int
rtg_same(float a, float b)
{
	return (a == b) || ((a != a) && (b != b));
}

int
rm_rtg_step(int path, const float *v, int n, rm_rtg_state_t *s, rm_rtg_out_t *out)
{
	int i;

	out->nreset = 0;
	out->nsay = 0;
	n = (n < 0) ? 0 : ((n > RM_RTG_MAX_EFFECTS) ? RM_RTG_MAX_EFFECTS : n);

	for (i = 0; i < n; i++)
	{
		if ((path == RM_RTG_NONE) && (v[i] != 0.0f))
		{
			out->reset[out->nreset++] = i;

			if (!rtg_same(v[i], s->seen[i]))
			{
				out->say[out->nsay++] = i;
			}
		}

		s->seen[i] = v[i];
	}

	return out->nreset;
}

/*
 * The presentation modes (TASK183): each mode's overlay is its table in
 * common/rm_pres_table.h (TASK237), which says why each row is there and
 * which the client's video menu reads too. No cvar is written; the overlay
 * is read-only.
 */

int
rm_pres_decide(float requested, int path, int *why)
{
	int w = RM_PRES_WHY_OK, mode = RM_PRES_STOCK;

	/* a value that is not a number compares false here and is no mode */
	if (!((requested >= 0.0f) && (requested < (float)RM_PRES_COUNT)))
	{
		w = RM_PRES_WHY_NOTBUILT;
	}
	else if (rm_pres_needs_rt((int)requested) && (path == RM_RTG_NONE))
	{
		/* Enhanced, and RT-primary by capability only (decision 0014): wherever the device traces rays */
		w = RM_PRES_WHY_NORT;
	}
	else
	{
		mode = (int)requested;
	}

	if (why)
	{
		*why = w;
	}

	return mode;
}

float
rm_pres_value(int mode, const char *name, float user)
{
	float v;

	return rm_pres_row(mode, name, &v) ? v : user;
}

float
rm_pres_fx(int mode, float user, int temporal, int show, int below)
{
	/* RT-primary's row is the temporal scaler: off without one, never a mode below it, and off for a development view */
	if ((mode == RM_PRES_RTPRIMARY) && (!temporal || show))
	{
		return 0.0f;
	}

	/* at the output's own size no scaler of the mode's runs: the user's value (TAA at 1:1 where it asks for one) */
	if ((mode == RM_PRES_RTPRIMARY) && !below)
	{
		return user;
	}

	return rm_pres_value(mode, "r_metalfx", user);
}

int
rm_pres_fx_format(int mode, int temporal, char *buf, size_t len)
{
	if (len == 0)
	{
		return 0;
	}

	if (mode != RM_PRES_RTPRIMARY)
	{
		buf[0] = '\0';
		return 0;
	}

	if (!temporal)
	{
		return rtg_put(snprintf(buf, len,
				"ref_metal: presentation: ray traced: r_metalfx reads 0 (off): no MetalFX temporal scaler on this device"),
				buf, len);
	}

	return rtg_put(snprintf(buf, len,
			"ref_metal: presentation: ray traced: r_metalfx reads 2 (temporal) where the internal size is below the output, r_metalfx_scale the user's"), buf, len);
}

const char *
rm_pres_name(int mode)
{
	switch (mode)
	{
		case RM_PRES_STOCK:
			return "stock";
		case RM_PRES_ENHANCED:
			return "enhanced";
		case RM_PRES_RETRO:
			return "retro";
		case RM_PRES_RTPRIMARY:
			return "ray traced";
		default:
			return "";
	}
}

int
rm_pres_format(float requested, int mode, int why, char *buf, size_t len)
{
	const int r = ((requested >= 0.0f) && (requested < 1e9f)) ? (int)requested : -1;
	const char *rname = (r >= 0) ? rm_pres_name(r) : "";
	char req[48];

	if (len == 0)
	{
		return 0;
	}

	if (why == RM_PRES_WHY_OK)
	{
		if (mode == RM_PRES_ENHANCED)
		{
			return rtg_put(snprintf(buf, len,
					"ref_metal: presentation: enhanced (r_presentation %d): r_rt_shadows, r_rt_sun, r_rt_ao and r_rt_water read 1, the user's values kept",
					mode), buf, len);
		}

		if (mode == RM_PRES_RETRO)
		{
			return rtg_put(snprintf(buf, len,
					"ref_metal: presentation: retro (r_presentation %d): the 3D view in RGB565 with the 4 x 4 dither, r_retro_filter and r_retro_gamma read each frame; r_rt_shadows, r_rt_sun, r_rt_ao, r_rt_water, r_rt_gunshadow and r_metalfx read 0",
					mode), buf, len);
		}

		if (mode == RM_PRES_RTPRIMARY)
		{
			return rtg_put(snprintf(buf, len,
					"ref_metal: presentation: ray traced (r_presentation %d): the lightmap off at the visible world surface, the direct light of the map's lights in its place; r_rt_direct and r_rt_water read 1, r_rt_shadows, r_rt_sun and r_rt_ao read 0",
					mode), buf, len);
		}

		return rtg_put(snprintf(buf, len, "ref_metal: presentation: %s (r_presentation %d)", rm_pres_name(mode), mode),
				buf, len);
	}

	if (r < 0)
	{
		snprintf(req, sizeof(req), "%g", requested);
	}
	else if (rname[0])
	{
		snprintf(req, sizeof(req), "%d (%s)", r, rname);
	}
	else
	{
		snprintf(req, sizeof(req), "%d", r);
	}

	return rtg_put(snprintf(buf, len, "ref_metal: presentation: %s; r_presentation %s reads 0: %s", rm_pres_name(mode),
			req, (why == RM_PRES_WHY_NORT) ? "no ray tracing on this device" : "not in this build"), buf, len);
}

/* FIX270: the parser is common/rm_ab_value.h, which the client's video menu reads too */
int
rm_ab_value(const char *spec, const char *name, char *out, size_t len)
{
	return rm_ab_lookup(spec, name, out, len);
}

int
rm_effect_overlaid(int pres_mode, const char *ab_spec, const char *name)
{
	char b[RM_AB_MAXVALUE];

	if (!name)
	{
		return 0;
	}

	if (rm_pres_row(pres_mode, name, NULL))
	{
		return 1;
	}

	return ab_spec && ab_spec[0] && rm_ab_value(ab_spec, name, b, sizeof(b));
}

int
rm_ab_format(const char *spec, char *buf, size_t len)
{
	const char *bar = rm_ab_bar(spec);
	int n = 0;

	if (!bar)
	{
		return rtg_put(snprintf(buf, len, "ref_metal: A/B: A: your settings"), buf, len);
	}

	for (const char *p = bar + 1; *p; p++)
	{
		n += (*p == ';');
	}

	return rtg_put(snprintf(buf, len, "ref_metal: A/B: %.*s (%d settings overlaid, no cvar written)",
			(int)(bar - spec), spec, n), buf, len);
}
