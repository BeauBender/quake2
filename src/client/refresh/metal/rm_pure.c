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
 * The parts of ref_metal with neither SDL nor Metal: the apple5 floor,
 * the readback conversion, the object ledger and its lines. Host-tested
 * by tests/metal/rm_host_test.c (tests/check-ref-metal.sh).
 *
 * =======================================================================
 */

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "header/rmb.h"
#include "common/rm_pres_table.h"
#include "common/mtl_matrix.h"
#include "common/mtl_shader_math.h"
#include "common/mtl_hdr_math.h"

int
rm_caps_floor_ok(unsigned families)
{
	int n;

	for (n = RMB_FAMILY_FLOOR; n <= RMB_FAMILY_LAST; n++)
	{
		if (families & RMB_FAMILY_BIT(n))
		{
			return 1;
		}
	}

	return 0;
}

/* vsnprintf at buf + *used; 0 once the text no longer fits (buf is then full and terminated) */
static int
rm_append(char *buf, size_t len, size_t *used, const char *fmt, ...)
{
	va_list ap;
	int n;

	if (*used >= len)
	{
		return 0;
	}

	va_start(ap, fmt);
	n = vsnprintf(buf + *used, len - *used, fmt, ap);
	va_end(ap);

	if ((n < 0) || ((size_t)n >= len - *used))
	{
		*used = len;
		return 0;
	}

	*used += (size_t)n;
	return 1;
}

int
rm_caps_family_report(unsigned families, char *buf, size_t len)
{
	int ok = rm_caps_family_list(families, buf, len);

	if (!ok && (len >= 4))
	{
		memcpy(buf + len - 4, "...", 4);
	}

	return ok;
}

int
rm_caps_family_list(unsigned families, char *buf, size_t len)
{
	size_t used = 0;
	int n, ok = 1, any = 0;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';

	/* the report names the families from the floor on, as the shim's does */
	for (n = RMB_FAMILY_FLOOR; n <= RMB_FAMILY_LAST && ok; n++)
	{
		if (families & RMB_FAMILY_BIT(n))
		{
			ok = rm_append(buf, len, &used, "%sapple%d", any ? " " : "", n);
			any = 1;
		}
	}

	if (!any)
	{
		ok = rm_append(buf, len, &used, "none");
	}

	return ok;
}

void
rm_bgra_to_rgb(const unsigned char *bgra, size_t src_stride, int w, int h, unsigned char *rgb)
{
	int x, y;

	for (y = 0; y < h; y++)
	{
		const unsigned char *s = bgra + (size_t)y * src_stride;

		for (x = 0; x < w; x++, s += 4, rgb += 3)
		{
			rgb[0] = s[2];
			rgb[1] = s[1];
			rgb[2] = s[0];
		}
	}
}

void
rm_ledger_create(rm_ledger_t *l, rm_obj_kind_t kind)
{
	if ((unsigned)kind >= RM_OBJ_KINDS)
	{
		l->unmatched++;
		return;
	}

	l->created[kind]++;
}

void
rm_ledger_destroy(rm_ledger_t *l, rm_obj_kind_t kind)
{
	if (((unsigned)kind >= RM_OBJ_KINDS) || (l->destroyed[kind] >= l->created[kind]))
	{
		l->unmatched++;
		return;
	}

	l->destroyed[kind]++;
}

unsigned long
rm_ledger_live(const rm_ledger_t *l)
{
	unsigned long live = l->unreleased;
	int k;

	for (k = 0; k < RM_OBJ_KINDS; k++)
	{
		live += l->created[k] - l->destroyed[k];
	}

	return live;
}

int
rm_ledger_format(const rm_ledger_t *l, char *buf, size_t len)
{
	static const char *names[RM_OBJ_KINDS] = { "device", "queue", "view", "texture", "buffer", "state", "rt", "metalfx" };
	size_t used = 0;
	int k, ok;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';
	ok = rm_append(buf, len, &used, "ref_metal: teardown: %lu live objects (created/destroyed:",
			rm_ledger_live(l));

	for (k = 0; k < RM_OBJ_KINDS && ok; k++)
	{
		ok = rm_append(buf, len, &used, "%s %s %lu/%lu", k ? "," : "", names[k],
				l->created[k], l->destroyed[k]);
	}

	ok = ok && rm_append(buf, len, &used, "), %lu unreleased, %lu unmatched", l->unreleased, l->unmatched);
	return ok;
}

void
rm_busy_add(rm_busy_t *b, double start, double end, int frame)
{
	if (start < b->last)
	{
		start = b->last;
	}

	if (end > start)
	{
		b->busy += end - start;
		b->last = end;
	}

	if (frame)
	{
		b->frames++;
		b->at = b->busy;
	}
}

int
rm_stats_format(const rmb_stats_t *s, const rm_ledger_t *l, char *buf, size_t len)
{
	size_t used = 0;
	int ok;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';
	ok = rm_append(buf, len, &used, "ref_metal: metal_stats: %lu frames, %lu without a drawable, ",
			s->frames, s->no_drawable);
	ok = ok && rm_append(buf, len, &used, "%lu skipped, %lu failed command buffers, ", s->skipped, s->failed);
	ok = ok && rm_append(buf, len, &used, "%lu readbacks, %lu no-op calls, ", s->readbacks, s->noop_calls);
	ok = ok && rm_append(buf, len, &used, "%lu draws, %lu draws skipped, %lu uploads, %lu uploads skipped, ",
			s->draws, s->draw_skips, s->uploads, s->upload_skips);
	ok = ok && rm_append(buf, len, &used, "%lu pass splits, %lu pipelines, %lu created after init, ",
			s->splits, s->pipelines, s->late_pipelines);
	ok = ok && rm_append(buf, len, &used, "%lu live objects, ", rm_ledger_live(l));
	ok = ok && rm_append(buf, len, &used, "skipped surfaces: %lu sky, %lu warped, %lu translucent, %lu flowing",
			s->sky_skips, s->warp_skips, s->trans_skips, s->flow_skips);
	ok = ok && rm_append(buf, len, &used, "; %lu dynamic lights left out", s->dlight_skips);
	ok = ok && rm_append(buf, len, &used, "; %lu particles refused", s->particle_skips);
	ok = ok && rm_append(buf, len, &used, "; skipped entities: %lu sprites, %lu beams, %lu null models, ",
			s->sprite_skips, s->beam_skips, s->null_skips);
	ok = ok && rm_append(buf, len, &used, "%lu translucent brush models, %lu refused", s->bmodel_trans_skips,
			s->ent_skips);
	return ok;
}

int
rm_presents_format(const rmb_stats_t *s, char *buf, size_t len)
{
	size_t used = 0;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';
	return rm_append(buf, len, &used, "ref_metal: teardown: %lu presents apart, %lu waits for them past the bound",
			s->presents, s->present_drains_late);
}

rm_load_t
rm_color_load(int clear, int defined, int first)
{
	if (clear)
	{
		return RM_LOAD_CLEAR;
	}

	return (defined && !first) ? RM_LOAD_KEEP : RM_LOAD_BLACK;
}

int
rm_targets_rebuild(int have_color, int have_depth, int cw, int ch, int w, int h)
{
	return !have_color || !have_depth || (cw != w) || (ch != h);
}

unsigned long
rm_ledger_kind_live(const rm_ledger_t *l, rm_obj_kind_t kind)
{
	if ((unsigned)kind >= RM_OBJ_KINDS)
	{
		return 0;
	}

	return l->created[kind] - l->destroyed[kind];
}

int
rm_ledger_clean(const rm_ledger_t *l)
{
	int k;

	for (k = 0; k < RM_OBJ_KINDS; k++)
	{
		if (rm_ledger_kind_live(l, (rm_obj_kind_t)k) != 0)
		{
			return 0;
		}
	}

	return (l->unreleased == 0) && (l->unmatched == 0);
}

int
rm_frame_size(int vid_w, int vid_h, int *w, int *h)
{
	*w = *h = 0;

	if ((vid_w <= 0) || (vid_h <= 0) || (vid_w > RMB_MAX_TEXTURE_SIDE) || (vid_h > RMB_MAX_TEXTURE_SIDE))
	{
		return 0;
	}

	*w = vid_w;
	*h = vid_h;
	return 1;
}

unsigned
rm_frame_remake(const rm_frame_held_t *held, int w, int h, int dw, int dh)
{
	unsigned make = 0;

	if (rm_targets_rebuild(held->color, held->depth, held->cw, held->ch, w, h))
	{
		make |= RM_REMAKE_COLOR | RM_REMAKE_DEPTH;
	}

	/* a present slot's colour target is already of the frame's size (FIX51): the depth target follows the frame */
	if ((held->zw != w) || (held->zh != h))
	{
		make |= RM_REMAKE_DEPTH;
	}

	if ((held->lw != dw) || (held->lh != dh))
	{
		make |= RM_REMAKE_DRAWABLE;
	}

	return make;
}

int
rm_present_region_in(int tw, int th, int dw, int dh, const rm_inset_t *in, rm_present_t *out)
{
	/* the one rule, common/rm_safe_area.h, which the touch overlay follows too */
	return rm_safe_area_region(tw, th, dw, dh, in, out);
}

int
rm_present_region(int tw, int th, int dw, int dh, rm_present_t *out)
{
	static const rm_inset_t none = { 0, 0, 0, 0 };

	return rm_present_region_in(tw, th, dw, dh, &none, out);
}

int
rm_safe_insets(float x, float y, float w, float h, float density, int pw, int ph, rm_inset_t *out)
{
	/* the one rule, common/rm_safe_area.h, which the touch overlay follows too */
	return rm_safe_area_insets(x, y, w, h, density, pw, ph, out);
}

int
rm_window_sizes(int pw, int ph, const rm_inset_t *in, rm_sizes_t *out)
{
	long sw, sh;

	memset(out, 0, sizeof(*out));

	if ((pw <= 0) || (ph <= 0))
	{
		return 0;
	}

	out->vw = out->lw = pw;
	out->vh = out->lh = ph;

	if (!in || (in->left < 0) || (in->top < 0) || (in->right < 0) || (in->bottom < 0))
	{
		return 0;
	}

	/* the sums in long, so they cannot wrap */
	sw = (long)pw - in->left - in->right;
	sh = (long)ph - in->top - in->bottom;

	if ((sw <= 0) || (sh <= 0))
	{
		return 0;
	}

	out->vw = (int)sw;
	out->vh = (int)sh;
	/* the layer stays the whole window: the present puts the frame at the rectangle's place in it */
	return 1;
}

int
rm_frame_layout(int vid_w, int vid_h, int dw, int dh, const rm_inset_t *in, int extend, rm_layout_t *out)
{
	memset(out, 0, sizeof(*out));

	/* the sums in long, so they cannot wrap */
	if (extend && ((long)vid_w + in->left + in->right == dw) && ((long)vid_h + in->top + in->bottom == dh) &&
		rm_frame_size(dw, dh, &out->w, &out->h))
	{
		out->place = *in;
		return 1;
	}

	out->present = *in;
	return rm_frame_size(vid_w, vid_h, &out->w, &out->h);
}

void
rm_2d_rect(int tw, int th, const rm_inset_t *place, rm_viewport_t *out)
{
	/* the sums in long, so they cannot wrap */
	const long w = (long)tw - place->left - place->right, h = (long)th - place->top - place->bottom;
	const int fits = (place->left >= 0) && (place->top >= 0) && (place->right >= 0) && (place->bottom >= 0) &&
		(w > 0) && (h > 0);

	out->x = fits ? place->left : 0;
	out->y = fits ? place->top : 0;
	out->w = fits ? w : tw;
	out->h = fits ? h : th;
	out->znear = 0;
	out->zfar = 1;
}

int
rm_display_sync(int always, int wanted)
{
	return (always || wanted) ? 1 : 0;
}

int
rm_upload_bytes(long w, long h, size_t cap, size_t *bytes)
{
	*bytes = 0;

	if ((w <= 0) || (h <= 0))
	{
		return 0;
	}

	/* each side on its own: a texture descriptor above the device's maximum aborts in Metal */
	if ((w > RMB_MAX_TEXTURE_SIDE) || (h > RMB_MAX_TEXTURE_SIDE))
	{
		return 0;
	}

	/* w * h * 4 <= cap, checked by division before the product is formed */
	if ((unsigned long)w > cap / 4 / (unsigned long)h)
	{
		return 0;
	}

	*bytes = (size_t)w * (size_t)h * 4;
	return 1;
}

/* from gl1_draw.c, RDraw_StretchRaw (the 8-bit frame on the non-power-of-two path) */
int
rm_raw8_to_rgba(const unsigned char *data, int cols, int rows, const unsigned *palette,
		unsigned char *out, size_t out_len)
{
	size_t need, i, j;

	if (!rm_upload_bytes(cols, rows, out_len, &need))
	{
		return 0;
	}

	for (i = 0; i < (size_t)rows; ++i)
	{
		size_t rowOffset = i * (size_t)cols;

		for (j = 0; j < (size_t)cols; ++j)
		{
			memcpy(out + (rowOffset + j) * 4, &palette[data[rowOffset + j]], 4);
		}
	}

	return 1;
}

int
rm_fan_indices(int n, unsigned short *idx, int cap)
{
	int i, k = 0;

	if ((n < 3) || (n > 65535) || (cap < 0) || ((n - 2) > cap / 3))
	{
		return 0;
	}

	for (i = 1; i + 1 < n; i++)
	{
		idx[k++] = 0;
		idx[k++] = (unsigned short)i;
		idx[k++] = (unsigned short)(i + 1);
	}

	return k;
}

int
rm_pipe_2d(rm_texenv_t env, int alpha_test, int blend)
{
	if (((int)env < 0) || (env >= RM_TEXENVS))
	{
		return -1;
	}

	return ((int)env * 2 + (alpha_test ? 1 : 0)) * 2 + (blend ? 1 : 0);
}

float
rm_2d_bright(float v, float gamma)
{
	if (v != v)
	{
		return 1.0f;
	}

	v = (v < 0.0f) ? 0.0f : ((v > RM_2D_BRIGHT_MAX) ? RM_2D_BRIGHT_MAX : v);
	return (v == 1.0f) ? 1.0f : powf(v, 1.0f / ((gamma > 0.1f) ? gamma : 0.1f));
}

int
rm_pipe_2d_textured(int pipe)
{
	if ((pipe < 0) || (pipe >= RM_PIPE_2D_COUNT))
	{
		return 0;
	}

	return (pipe / 4) != RM_TEXENV_UNTEXTURED;
}

int
rm_dir_of(const char *path, char *dir, size_t len)
{
	const char *slash = strrchr(path, '/');
	size_t n = slash ? (size_t)(slash - path) : 1;
	const char *from = slash ? path : ".";

	if (slash && (n == 0))
	{
		n = 1;   /* the root directory */
	}

	if (len == 0)
	{
		return 0;
	}

	if (n >= len)
	{
		dir[0] = '\0';
		return 0;
	}

	memcpy(dir, from, n);
	dir[n] = '\0';
	return 1;
}

/* from gl1_image.c: R_LoadPic's GL_NEAREST for nolerp, R_TextureMode's two branches */
int
rm_image_sampler(int mipmapped, int nolerp, int mode_change)
{
	if (nolerp && !(mode_change && mipmapped))
	{
		return RMB_SAMPLER(RMB_SMP_NEAREST, 0);
	}

	return RMB_SAMPLER(mipmapped ? RMB_SMP_MIP : RMB_SMP_FLAT, 0);
}

/* from gl1_image.c, R_LoadPic: scale 2, or 3 if lerp image on a target of 240 * 3 lines or more */
int
rm_scale8_factor(int enabled, int nolerp, int height)
{
	if (!enabled)
	{
		return 1;
	}

	return (!nolerp && (height >= 240 * 3)) ? 3 : 2;
}

/* from gl1_image.c, R_LoadPic: width > INT_MAX / height / scale / scale is an error there */
int
rm_scale8_dims(int w, int h, int scale, int *ow, int *oh)
{
	*ow = 0;
	*oh = 0;

	if ((w <= 0) || (h <= 0) || (scale < 2) || (scale > 3) || (w > INT_MAX / h / scale / scale))
	{
		return 0;
	}

	*ow = w * scale;
	*oh = h * scale;
	return 1;
}

/*
 * What R_LoadPic does with an 8-bit picture outside the scrap: drop it when the
 * scaled sides overflow, upload it unscaled when the cvar is off or the scaled
 * picture would pass the staging limit (as gl1 does), else upload it scaled.
 */
int
rm_scale8_plan(int enabled, int nolerp, int height, int w, int h, size_t staging_limit,
		int *sw, int *sh)
{
	const int scale = rm_scale8_factor(enabled, nolerp, height);
	size_t bytes;

	*sw = w;
	*sh = h;

	if (scale <= 1)
	{
		return RM_SCALE8_UNSCALED;
	}

	if (!rm_scale8_dims(w, h, scale, sw, sh))
	{
		/* rm_scale8_dims left both sides 0 */
		return RM_SCALE8_DROP;
	}

	if (!rm_upload_bytes(*sw, *sh, staging_limit, &bytes))
	{
		*sw = w;
		*sh = h;
		return RM_SCALE8_UNSCALED;
	}

	return RM_SCALE8_SCALED;
}

int
rm_colorspace_mode(float cvar)
{
	return (cvar == 1.0f) ? 1 : 0;
}

int
rm_hud_mode(float cvar)
{
	return (cvar == 1.0f) ? 1 : 0;
}

int
rm_hdr_mode(float cvar)
{
	return (cvar == 1.0f) ? 1 : 0;
}

int
rm_hdr_active(int mode, int retro)
{
	return (mode && !retro) ? 1 : 0;
}

int
rm_hdr_format(int active)
{
	return active ? RM_FMT_RGBA16F : RM_FMT_BGRA8;
}

int
rm_hdr_light_format(int active)
{
	return active ? RM_FMT_RGBA16F : RM_FMT_RGBA16;
}

float
rm_hdr_light_max(int active)
{
	return active ? RM_HDR_LIGHT_MAX : 1.0f;
}

int
rm_hdr_slot_keep(int fmt, int w, int h, int want_fmt, int want_w, int want_h)
{
	return (fmt == want_fmt) && (w == want_w) && (h == want_h);
}

int
rm_hdr_fx_note(int fmt)
{
	return (fmt == RM_FMT_RGBA16F) ? 3 : 1;   /* RM_FX_NOTE_HDR, RM_FX_NOTE_UNMADE */
}

static const char *
rm_hdr_fmt_name(int fmt, char *tmp, size_t len)
{
	if (fmt == RM_FMT_BGRA8)
	{
		return "BGRA8Unorm";
	}

	if (fmt == RM_FMT_RGBA16F)
	{
		return "RGBA16Float";
	}

	snprintf(tmp, len, "pixel format %d", fmt);
	return tmp;
}

static void
rm_hdr_reading(float v, char *buf, size_t len)
{
	if (!(v >= 0.0f) || !isfinite(v))
	{
		snprintf(buf, len, "unavailable");
	}
	else
	{
		snprintf(buf, len, "%.2f", (double)v);
	}
}

int
rm_hdr_info_format(int fmt, const char *cs, int edr, float now, float potential, float reference,
		char *buf, size_t len)
{
	char tmp[32], a[16], b[16], c[16];
	int n;

	if (len == 0)
	{
		return 0;
	}

	rm_hdr_reading(now, a, sizeof(a));
	rm_hdr_reading(potential, b, sizeof(b));

	if ((reference >= 0.0f) && (reference < 1.0f))
	{
		snprintf(c, sizeof(c), "none");
	}
	else
	{
		rm_hdr_reading(reference, c, sizeof(c));
	}

	n = snprintf(buf, len, "ref_metal: hdr: layer %s, colour space %s, extended dynamic range %s; "
			"headroom %s now, %s potential, reference %s", rm_hdr_fmt_name(fmt, tmp, sizeof(tmp)),
			(cs && cs[0]) ? cs : "none", edr ? "on" : "off", a, b, c);

	if ((n < 0) || ((size_t)n >= len))
	{
		buf[0] = '\0';
		return 0;
	}

	return 1;
}

/*
 * one reading (HD1): -1 with no screen, not finite or below 0; below 1.0
 * it is low (1.0 for a headroom, SDR white; 0 for the reference, none);
 * past RM_HDR_HEADROOM_MAX it is that, so the float is finite and the
 * line's "%.2f" fits its field
 */
static float
rm_hdr_take_one(int screen, double v, float low)
{
	if (!screen || !isfinite(v) || !(v >= 0.0))
	{
		return -1.0f;
	}

	if (v < 1.0)
	{
		return low;
	}

	return (v < (double)RM_HDR_HEADROOM_MAX) ? (float)v : RM_HDR_HEADROOM_MAX;
}

void
rm_hdr_headroom_take(int screen, double now, double potential, double reference,
		float *out_now, float *out_potential, float *out_reference)
{
	float n = rm_hdr_take_one(screen, now, 1.0f);
	const float p = rm_hdr_take_one(screen, potential, 1.0f);

	/* the headroom now is never above the potential: a potential of 1.0 is no extended range */
	if ((p >= 0.0f) && (n > p))
	{
		n = p;
	}

	*out_now = n;
	*out_potential = p;
	*out_reference = rm_hdr_take_one(screen, reference, 0.0f);
}

/* snprintf into buf, 1 when it fits; 0 with buf empty when it does not (len 0: nothing written) */
static int
rm_hdr_line(char *buf, size_t len, const char *fmt, ...)
{
	va_list ap;
	int n;

	if (len == 0)
	{
		return 0;
	}

	va_start(ap, fmt);
	n = vsnprintf(buf, len, fmt, ap);
	va_end(ap);

	if ((n < 0) || ((size_t)n >= len))
	{
		buf[0] = '\0';
		return 0;
	}

	return 1;
}

int
rm_hdr_range(float now, float potential)
{
	/* no extended range: the potential is 1.0 (the plan's section 2.4), or, with no potential read, the headroom now */
	return (now >= 0.0f) && isfinite(now) && ((now > 1.0f) || ((potential > 1.0f) && isfinite(potential)));
}

int
rm_hdr_report(int active, float cvar, float now, float potential, char *buf, size_t len)
{
	char a[16], b[16];

	if (!active)
	{
		return rm_hdr_line(buf, len, "ref_metal: hdr: off");
	}

	if (!(now >= 0.0f) || !isfinite(now))
	{
		return rm_hdr_line(buf, len, "ref_metal: hdr: on, shown at SDR: the display's headroom is unavailable");
	}

	if (!rm_hdr_range(now, potential))
	{
		return rm_hdr_line(buf, len, "ref_metal: hdr: on, shown at SDR: this display reports no extended range");
	}

	rm_hdr_reading(now, a, sizeof(a));
	rm_hdr_reading(potential, b, sizeof(b));

	return rm_hdr_line(buf, len, "ref_metal: hdr: on (r_hdr 1), peak %.2f (r_hdr_peak %.2f, display %s now, %s potential)",
			(double)mtl_hdr_peak(cvar, now), (double)cvar, a, b);
}

float
rm_hdr_headroom_value(float potential)
{
	return (isfinite(potential) && (potential >= 0.0f)) ? potential : -1.0f;
}

int
rm_hdr_headroom_text(float potential, char *buf, size_t len)
{
	const int n = snprintf(buf, len, "%g", (double)rm_hdr_headroom_value(potential));

	if (n < 0 || (size_t)n >= len)
	{
		if (len)
		{
			buf[0] = '\0';
		}

		return 0;
	}

	return 1;
}

int
rm_hdr_peak_line(float cvar, float now, char *buf, size_t len)
{
	char a[16];

	rm_hdr_reading(now, a, sizeof(a));

	return rm_hdr_line(buf, len, "ref_metal: hdr: peak %.2f in force (r_hdr_peak %.2f, headroom %s)",
			(double)mtl_hdr_peak(cvar, now), (double)cvar, a);
}

float
rm_hdr_half(unsigned short h)
{
	const int e = (h >> 10) & 0x1f;
	const int m = h & 0x3ff;
	float v;

	if (e == 0)
	{
		v = ldexpf((float)m, -24);   /* zero and the subnormals */
	}
	else if (e == 31)
	{
		v = m ? NAN : INFINITY;
	}
	else
	{
		v = ldexpf((float)(m | 0x400), e - 25);
	}

	return (h & 0x8000) ? -v : v;
}

int
rm_hdr_probe_format(int fmt, int x, int y, const unsigned char *px, char *buf, size_t len)
{
	char tmp[32];
	float v[4];
	int i;

	if (fmt == RM_FMT_RGBA16F)
	{
		for (i = 0; i < 4; i++)
		{
			v[i] = rm_hdr_half((unsigned short)(px[2 * i] | (px[2 * i + 1] << 8)));
		}
	}
	else if (fmt == RM_FMT_BGRA8)
	{
		v[0] = px[2] / 255.0f;
		v[1] = px[1] / 255.0f;
		v[2] = px[0] / 255.0f;
		v[3] = px[3] / 255.0f;
	}
	else
	{
		return rm_hdr_line(buf, len, "ref_metal: hdr: probe (%d, %d) of the drawable, %s: not read", x, y,
				rm_hdr_fmt_name(fmt, tmp, sizeof(tmp)));
	}

	return rm_hdr_line(buf, len, "ref_metal: hdr: probe (%d, %d) of the drawable, %s: r %.4f g %.4f b %.4f a %.4f, %s",
			x, y, rm_hdr_fmt_name(fmt, tmp, sizeof(tmp)), (double)v[0], (double)v[1], (double)v[2], (double)v[3],
			((v[0] > 1.0f) || (v[1] > 1.0f) || (v[2] > 1.0f)) ? "above SDR white" : "at or below SDR white");
}

/* one of metal_hdr_probe's coordinates: 1 with v the whole decimal number s held to [0, INT_MAX] */
static int
rm_hdr_probe_arg(const char *s, int *v)
{
	char *end;
	long n;

	if (!s || !*s)
	{
		return 0;
	}

	n = strtol(s, &end, 10);   /* out of range: LONG_MIN or LONG_MAX, held below as any other */

	if ((end == s) || (*end != '\0'))
	{
		return 0;
	}

	*v = (n < 0) ? 0 : ((n > INT_MAX) ? INT_MAX : (int)n);
	return 1;
}

int
rm_hdr_probe_cancel(int *wait)
{
	int pending = (*wait != 0);

	*wait = 0;
	return pending;
}

int
rm_hdr_probe_args(const char *xs, const char *ys, int *x, int *y)
{
	int a, b;

	if (!rm_hdr_probe_arg(xs, &a) || !rm_hdr_probe_arg(ys, &b))
	{
		return 0;
	}

	*x = a;
	*y = b;
	return 1;
}

int
rm_2d_sharp(float cvar, int smp, int flat_linear)
{
	if ((cvar != 1.0f) || !flat_linear)
	{
		return 0;
	}

	/* the repeat and the clamp form of the flat class, and nothing else, whatever the index */
	return (smp == RMB_SAMPLER(RMB_SMP_FLAT, 0)) || (smp == RMB_SAMPLER(RMB_SMP_FLAT, 1));
}

/* from gl1_image.c, the modes table of R_TextureMode */
int
rm_texture_mode(const char *name, int *min, int *mag_linear)
{
	static const struct
	{
		const char *name;
		int min, mag_linear;
	} modes[] = {
		{"GL_NEAREST", 0, 0},
		{"GL_LINEAR", 1, 1},
		{"GL_NEAREST_MIPMAP_NEAREST", 2, 0},
		{"GL_LINEAR_MIPMAP_NEAREST", 3, 1},
		{"GL_NEAREST_MIPMAP_LINEAR", 4, 0},
		{"GL_LINEAR_MIPMAP_LINEAR", 5, 1}
	};
	size_t i;

	for (i = 0; name && i < sizeof(modes) / sizeof(modes[0]); i++)
	{
		if (!strcasecmp(modes[i].name, name))
		{
			*min = modes[i].min;
			*mag_linear = modes[i].mag_linear;
			return 1;
		}
	}

	return 0;
}

/* ---- the scrap, pics and characters ----------------------------------------- */

/* from gl1_scrap.c, CommonAllocBlock, with the bounds gl1 leaves to its caller */
int
rm_scrap_alloc(int *allocated, int aw, int ah, int w, int h, int *x, int *y)
{
	int i, j, best, best2, bx = 0, by = 0, found = 0;

	if (!allocated || !x || !y || (aw < 1) || (ah < 1) || (w < 1) || (h < 1) || (w > aw) || (h > ah))
	{
		return 0;
	}

	best = ah;

	/* gl1's bound, aw - w: a block never starts in the last w columns */
	for (i = 0; i < aw - w; i++)
	{
		best2 = 0;

		for (j = 0; j < w; j++)
		{
			if (allocated[i + j] >= best)
			{
				break;
			}

			if (allocated[i + j] > best2)
			{
				best2 = allocated[i + j];
			}
		}

		if (j == w)
		{
			/* this is a valid spot */
			bx = i;
			by = best = best2;
			found = 1;
		}
	}

	if (!found || (best + h > ah))
	{
		return 0;
	}

	for (i = 0; i < w; i++)
	{
		allocated[bx + i] = best + h;
	}

	*x = bx;
	*y = by;
	return 1;
}

int
rm_scrap_copy(unsigned *texels, int aw, int ah, int x, int y, int w, int h, const unsigned *pic)
{
	int i;

	if (!texels || !pic || (aw < 1) || (ah < 1) || (w < 1) || (h < 1) || (x < 0) || (y < 0)
			|| (w > aw - x) || (h > ah - y))
	{
		return 0;
	}

	for (i = 0; i < h; i++)
	{
		memcpy(&texels[(size_t)(y + i) * (size_t)aw + (size_t)x], pic + (size_t)i * (size_t)w,
				(size_t)w * sizeof(unsigned));
	}

	return 1;
}

int
rm_scrap_needs_upload(int dirty, int tex)
{
	(void)tex;   /* a missing texture is made again, not skipped */
	return dirty != 0;
}

int
rm_scrap_texture(const int *tex, int count, int n)
{
	if (!tex || (n < 0) || (n >= count))
	{
		return 0;
	}

	return tex[n];
}

int
rm_scrap_sampler(int n, int unfiltered)
{
	if ((n < 0) || (n >= RM_MAX_SCRAPS))
	{
		return RMB_SAMPLER(RMB_SMP_FLAT, 0);
	}

	return RMB_SAMPLER((n < RM_MAX_SCRAPS_NOLERP) || unfiltered ? RMB_SMP_NEAREST : RMB_SMP_FLAT, 0);
}

/* from gl1_draw.c, RDraw_CharScaled */
int
rm_char_quad(rm_quad_t *q, int x, int y, int num, float scale, const float *st)
{
	int row, col;
	float frow, fcol, size, scaledSize;

	num &= 255;

	if ((num & 127) == 32)
	{
		return 0;   /* space */
	}

	if (y <= -8)
	{
		return 0;   /* totally off screen */
	}

	row = num >> 4;
	col = num & 15;

	frow = row * 0.0625;
	fcol = col * 0.0625;
	size = 0.0625;

	scaledSize = 8 * scale;

	q->x0 = x;
	q->y0 = y;
	q->x1 = x + scaledSize;
	q->y1 = y + scaledSize;
	q->s0 = st[0] + fcol * (st[2] - st[0]);
	q->t0 = st[1] + frow * (st[3] - st[1]);
	q->s1 = st[0] + (fcol + size) * (st[2] - st[0]);
	q->t1 = st[1] + (frow + size) * (st[3] - st[1]);
	return 1;
}

/* from gl1_draw.c, RDraw_PicScaled and RDraw_StretchPic */
void
rm_pic_quad(rm_quad_t *q, int x, int y, int w, int h, float factor, const float *st)
{
	q->x0 = x;
	q->y0 = y;
	q->x1 = x + w * factor;
	q->y1 = y + h * factor;
	q->s0 = st[0];
	q->t0 = st[1];
	q->s1 = st[2];
	q->t1 = st[3];
}

/* from gl1_draw.c, RDraw_TileClear: the body of its two loops */
int
rm_tile_quad(rm_quad_t *q, int x, int y, int w, int h, int iw, int ih, long x2, long y2, const float *st)
{
	long next_x, next_y;
	int tile_w, tile_h;

	if ((iw < 1) || (ih < 1) || (w < 1) || (h < 1) || (x2 < 0) || (y2 < 0) || (x2 >= w) || (y2 >= h))
	{
		return 0;
	}

	next_x = x + x2 + iw;

	if (next_x > (long)x + w)
	{
		next_x = (long)x + w;
	}

	tile_w = (int)(next_x - (x + x2));

	next_y = y + y2 + ih;

	if (next_y > (long)y + h)
	{
		next_y = (long)y + h;
	}

	tile_h = (int)(next_y - (y + y2));

	q->x0 = x + x2;
	q->y0 = y + y2;
	q->x1 = next_x;
	q->y1 = next_y;
	q->s0 = st[0];
	q->t0 = st[1];
	q->s1 = st[0] + (st[2] - st[0]) * ((float)tile_w / iw);
	q->t1 = st[1] + (st[3] - st[1]) * ((float)tile_h / ih);
	return 1;
}

int
rm_batch_fits(long count, long add, long cap)
{
	return (count >= 0) && (add > 0) && (cap > 0) && (count <= cap) && (add <= cap - count);
}

int
rm_quad_indices(int n, unsigned short *idx, int cap)
{
	int i, k = 0;

	/* 4 vertices a quad: the last vertex index is 4 * n - 1, at most 65535 */
	if (!idx || (n < 1) || (n > 16384) || (cap < 0) || (n > cap / 6))
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		unsigned base = (unsigned)i * 4;

		idx[k++] = (unsigned short)base;
		idx[k++] = (unsigned short)(base + 1);
		idx[k++] = (unsigned short)(base + 2);
		idx[k++] = (unsigned short)base;
		idx[k++] = (unsigned short)(base + 2);
		idx[k++] = (unsigned short)(base + 3);
	}

	return k;
}

void
rm_tint_color(float *rgba, const float *rgb)
{
	rgba[0] = rgb[0];
	rgba[1] = rgb[1];
	rgba[2] = rgb[2];
	rgba[3] = 1;
}

/* ---- the world (N4) ------------------------------------------------------------- */

_Static_assert(offsetof(rm_wvert_t, pos) == 0, "the position of a world vertex is at offset 0");
_Static_assert(sizeof(rm_wvert_t) == 48, "a world vertex is 48 bytes, no padding");
_Static_assert(RM_WVERT_STRIDE == 48, "the world vertex stride is its size");
_Static_assert(offsetof(rm_wvert_t, uv) == 16, "the diffuse coordinates follow the position and its w");
_Static_assert(offsetof(rm_wvert_t, lmrect) == 32, "the lightmap rectangle follows the lightmap coordinates");
_Static_assert(RM_WVERT_STRIDE % 4 == 0, "the world vertex stride is a multiple of 4");
_Static_assert(sizeof(rm_surfrec_t) == 48, "a surface record is 48 bytes, as rm_shaders.metal and RT read it");

rm_material_t
rm_material(int texflags)
{
	if (texflags & RM_TEX_SKY)
	{
		return RM_MAT_SKY;
	}

	if (texflags & (RM_TEX_TRANS33 | RM_TEX_TRANS66))
	{
		return RM_MAT_TRANSLUCENT;
	}

	if (texflags & RM_TEX_WARP)
	{
		return RM_MAT_WATER;
	}

	return (texflags & RM_TEX_FLOWING) ? RM_MAT_FLOWING : RM_MAT_WORLD;
}

void
rm_surf_normal(const float *pn, int planeback, float *out)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		out[i] = planeback ? -pn[i] : pn[i];
	}
}

int
rm_world_add(rm_world_size_t *s, long n)
{
	unsigned long tris;

	if ((n < 3) || (s->surfs >= RM_MAX_MAP_FACES) || (s->verts > RM_WORLD_MAX_VERTS) ||
		(s->indices > RM_WORLD_MAX_INDICES))
	{
		return 0;
	}

	/* each total against what is left of its limit: no sum is formed that could pass it */
	tris = (unsigned long)n - 2;

	if (((unsigned long)n > RM_WORLD_MAX_VERTS - s->verts) || (tris > (RM_WORLD_MAX_INDICES - s->indices) / 3))
	{
		return 0;
	}

	s->surfs++;
	s->verts += (unsigned long)n;
	s->indices += 3 * tris;
	return 1;
}

int
rm_world_bytes(const rm_world_size_t *s, size_t cap, size_t *vbytes, size_t *ibytes, size_t *sbytes)
{
	*vbytes = *ibytes = *sbytes = 0;

	if ((s->surfs > RM_MAX_MAP_FACES) || (s->verts > RM_WORLD_MAX_VERTS) || (s->indices > RM_WORLD_MAX_INDICES))
	{
		return 0;
	}

	/* count * size <= cap, by division before the product is formed */
	if ((s->verts > cap / sizeof(rm_wvert_t)) || (s->indices > cap / sizeof(unsigned)) ||
		(s->surfs > cap / sizeof(rm_surfrec_t)))
	{
		return 0;
	}

	*vbytes = (size_t)s->verts * sizeof(rm_wvert_t);
	*ibytes = (size_t)s->indices * sizeof(unsigned);
	*sbytes = (size_t)s->surfs * sizeof(rm_surfrec_t);
	return 1;
}

/* from gl1_buffer.c, R_SetBufferIndices (GL_TRIANGLE_FAN), into the static buffer */
long
rm_world_fan(unsigned long base, long n, unsigned *idx, unsigned long cap)
{
	long i, k = 0;

	if ((n < 3) || ((unsigned long)(n - 2) > cap / 3) || (base > 0xfffffffful) ||
		((unsigned long)n - 1 > 0xfffffffful - base))
	{
		return 0;
	}

	for (i = 0; i < n - 2; i++)
	{
		idx[k++] = (unsigned)base;
		idx[k++] = (unsigned)(base + i + 1);
		idx[k++] = (unsigned)(base + i + 2);
	}

	return k;
}

int
rm_leaf_ok(long cluster, long area, long numclusters, int has_vis)
{
	if ((area < 0) || (area >= RM_MAX_MAP_AREAS))
	{
		return 0;
	}

	return !has_vis || (cluster == -1) || ((cluster >= 0) && (cluster < numclusters));
}

int
rm_leaf_contents_ok(long contents)
{
	return contents != -1;   /* CONTENTS_NODE */
}

rm_slot_t
rm_slot_state(int named, int loaded, int holds)
{
	if (named && loaded)
	{
		return RM_SLOT_LOADED;
	}

	if (!named && !loaded && !holds)
	{
		return RM_SLOT_EMPTY;
	}

	return RM_SLOT_UNFINISHED;
}

/* from files/pvs.c, Mod_DecompressVis, with both ends bounded */
int
rm_decompress_vis(const unsigned char *in, size_t in_len, size_t row, unsigned char *out, size_t out_cap)
{
	size_t i = 0, o = 0;

	if (out_cap < row)
	{
		return 0;
	}

	/*
	 * A byte of a row takes two bytes of input at the most (a zero and its
	 * count of one). A count of zero writes nothing, so without this end a
	 * lump of zeros would be walked whole for each row that is asked for.
	 */
	if (in_len / 2 > row)
	{
		in_len = row * 2;
	}

	while (o < row)
	{
		unsigned c;

		if (i >= in_len)
		{
			break;
		}

		if (in[i])
		{
			out[o++] = in[i++];
			continue;
		}

		if (i + 1 >= in_len)
		{
			break;
		}

		c = in[i + 1];
		i += 2;

		while (c && (o < row))
		{
			out[o++] = 0;
			c--;
		}
	}

	if (o < row)
	{
		/* the input ended inside the row: everything visible, as without visibility */
		memset(out, 0xff, row);
		return 0;
	}

	return 1;
}

int
rm_world_format(const char *map, const rm_world_size_t *s, char *buf, size_t len)
{
	size_t vb, ib, sb, used = 0;
	int ok;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';

	if (!rm_world_bytes(s, (size_t)-1, &vb, &ib, &sb))
	{
		return 0;
	}

	ok = rm_append(buf, len, &used, "ref_metal: metal_stats: world %s: %lu vertices (%zu bytes), ", map, s->verts, vb);
	ok = ok && rm_append(buf, len, &used, "%lu indices (%zu bytes), %lu surface records (%zu bytes)",
			s->indices, ib, s->surfs, sb);
	return ok;
}

void
rm_view_ext(int rx, int ry, int rw, int rh, int vid_w, int vid_h, const rm_inset_t *place, int rdflags,
		rm_inset_t *ext)
{
	memset(ext, 0, sizeof(*ext));

	if ((rx == 0) && (ry == 0) && (rw == vid_w) && (rh == vid_h) && !(rdflags & RM_RDF_NOWORLDMODEL))
	{
		*ext = *place;
	}
}

/* from gl1_main.c, R_SetupGL: the viewport, as mgl_compute_raster turns it into Metal's */
void
rm_view_rect(int rx, int ry, int rw, int rh, int vid_w, int vid_h, const rm_inset_t *place, int rdflags,
		int th, rm_viewport_t *out)
{
	rm_inset_t ext;
	int x, x2, y2, y, w, h;

	x = floor(rx * vid_w / (float)vid_w);
	x2 = ceil((rx + rw) * vid_w / (float)vid_w);
	y = floor(vid_h - ry * vid_h / (float)vid_h);
	y2 = ceil(vid_h - (ry + rh) * vid_h / (float)vid_h);

	w = x2 - x;
	h = y - y2;

	rm_view_ext(rx, ry, rw, rh, vid_w, vid_h, place, rdflags, &ext);

	/* glViewport(x, y2, w, h); mgl_compute_raster; at viddef's place in the target, and gone on past it */
	out->x = x + place->left - ext.left;
	out->y = (double)th - y2 - h - place->bottom - ext.top;
	out->w = w + ext.left + ext.right;
	out->h = h + ext.top + ext.bottom;
	out->znear = 0;
	out->zfar = 1;
}

/* the shim's glRotatef and glTranslatef: m = m * r */
static void
rm_mat_rotate_on(float *m, float angle, float x, float y, float z)
{
	float r[16];

	if (mtl_mat_rotate(r, angle, x, y, z))
	{
		mtl_mat_mul(m, m, r);
	}
}

void
rm_blend_matrix(float *m)
{
	mtl_mat_identity(m);
	rm_mat_rotate_on(m, -90, 1, 0, 0);   /* put Z going up */
	rm_mat_rotate_on(m, 90, 0, 0, 1);    /* put Z going up */
}

/* from gl1_main.c, R_SetupGL: the modelview */
void
rm_view_matrix(float *m, const float *angles, const float *org)
{
	float t[16];

	rm_blend_matrix(m);
	rm_mat_rotate_on(m, -angles[2], 1, 0, 0);
	rm_mat_rotate_on(m, -angles[0], 0, 1, 0);
	rm_mat_rotate_on(m, -angles[1], 0, 0, 1);
	mtl_mat_translate(t, -org[0], -org[1], -org[2]);
	mtl_mat_mul(m, m, t);
}

/*
 * from gl1_main.c, R_SetPerspective (no stereo): m = m * the frustum, as
 * the shim's glFrustum multiplies it onto the current matrix; m untouched
 * and 0 when glFrustum refuses
 */
static int
rm_perspective_on(float *m, float fovy, int width, int height, float znear, int farsee,
		int underwater, float time, float waterwarp)
{
	/* gluPerspective style parameters */
	const double zNear = (znear > 0.1f) ? znear : 0.1f;
	const double zFar = farsee ? 8192.0f : 4096.0f;
	double aspectratio, xmin, xmax, ymin, ymax;
	float f[16];

	if (height == 0)
	{
		return 0;   /* glFrustum refuses bottom == top */
	}

	aspectratio = (double)width / height;
	ymax = zNear * tan(fovy * M_PI / 360.0);
	xmax = ymax * aspectratio;

	if (underwater && waterwarp)
	{
		const double warp = sin(time * 1.5) * 0.03 * waterwarp;

		ymax *= 1.0 - warp;
		xmax *= 1.0 + warp;
	}

	ymin = -ymax;
	xmin = -xmax;

	if (!mtl_mat_frustum(f, xmin, xmax, ymin, ymax, zNear, zFar))
	{
		return 0;
	}

	mtl_mat_mul(m, m, f);
	return 1;
}

/* from gl1_main.c, R_SetPerspective (no stereo), on the identity of glLoadIdentity */
int
rm_projection(float *m, float fovy, int width, int height, float znear, int farsee,
		int underwater, float time, float waterwarp)
{
	float t[16];

	mtl_mat_identity(t);

	if (!rm_perspective_on(t, fovy, width, height, znear, farsee, underwater, time, waterwarp))
	{
		return 0;   /* m untouched */
	}

	memcpy(m, t, sizeof(t));
	return 1;
}

void
rm_proj_extend(float *m, int w, int h, const rm_inset_t *ext)
{
	const double fw = (double)w + ext->left + ext->right, fh = (double)h + ext->top + ext->bottom;
	int c;

	if (!(ext->left || ext->right || ext->top || ext->bottom) || (w <= 0) || (h <= 0))
	{
		return;
	}

	/* the view's clip square is this part of the larger one: x' = x w / fw + (left - right) / fw, y up the same */
	for (c = 0; c < 16; c += 4)
	{
		m[c + 0] = (float)((m[c + 0] * (double)w + m[c + 3] * (double)(ext->left - ext->right)) / fw);
		m[c + 1] = (float)((m[c + 1] * (double)h + m[c + 3] * (double)(ext->bottom - ext->top)) / fh);
	}
}

int
rm_extend_planes(const float *mvp, const float *org, const rm_inset_t *ext, float normal[4][3], float *dist)
{
	int f, i;

	if (!(ext->left || ext->right || ext->top || ext->bottom))
	{
		return 0;
	}

	for (f = 0; f < 4; f++)
	{
		/* inside: w + x, w - x, w + y and w - y of the clip coordinates are not negative */
		const double side = (f & 1) ? -1 : 1;
		double n[3], len;

		for (i = 0; i < 3; i++)
		{
			n[i] = mvp[i * 4 + 3] + side * mvp[i * 4 + (f >> 1)];
		}

		len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);

		if (!(len > 0))
		{
			return 0;
		}

		for (i = 0; i < 3; i++)
		{
			normal[f][i] = (float)(n[i] / len);
		}

		/* all four go through the eye */
		dist[f] = (float)((n[0] * org[0] + n[1] * org[1] + n[2] * org[2]) / len);
	}

	return 1;
}

/* from gl1_main.c, R_SetupFrame (v_blend) and R_PolyBlend (whether it draws) */
int
rm_polyblend(const float *blend, float sw_gamma, float polyblend, float *rgba)
{
	int i;

	if (!polyblend || !blend[3])
	{
		return 0;
	}

	for (i = 0; i < 3; i++)
	{
		rgba[i] = blend[i] * sw_gamma;
	}

	rgba[3] = blend[3];
	return 1;
}

/* ---- the lightmaps (N5) --------------------------------------------------------- */

/* Mod_SurfaceExtents (files/surfbounds.h) for one axis, with the float checked before it becomes an int */
int
rm_surface_extents(float mins, float maxs, short *texturemin, short *extent)
{
	double bmin, bmax;

	if (!isfinite(mins) || !isfinite(maxs) || (maxs < mins))
	{
		return 0;
	}

	/* gl1: bmins = floor(mins / 16), bmaxs = ceil(maxs / 16), the division in float */
	bmin = floor(mins / 16);
	bmax = ceil(maxs / 16);

	/* texturemins = bmins * 16 and extents = (bmaxs - bmins) * 16 are shorts */
	if ((bmin < -2048) || (bmin > 2047) || (bmax - bmin > 2047))
	{
		return 0;
	}

	*texturemin = (short)((int)bmin * 16);
	*extent = (short)(((int)bmax - (int)bmin) * 16);
	return 1;
}

int
rm_lm_size(long extent0, long extent1, int *smax, int *tmax)
{
	long s, t;

	if ((extent0 < 0) || (extent1 < 0))
	{
		return 0;
	}

	s = (extent0 >> 4) + 1;
	t = (extent1 >> 4) + 1;

	/* LM_AllocBlock places nothing wider than BLOCK_WIDTH - 1; R_BuildLightMap's s_blocklights check */
	if ((s > RM_LM_WIDTH - 1) || (t > RM_LM_HEIGHT) || (s * t > RM_LM_MAX_LUXELS))
	{
		return 0;
	}

	*smax = (int)s;
	*tmax = (int)t;
	return 1;
}

int
rm_lm_nummaps(const unsigned char *styles)
{
	int n;

	for (n = 0; n < RM_LM_STYLES && styles[n] != RM_LM_STYLE_END; n++)
	{
	}

	return n;
}

int
rm_dlight_count(long n)
{
	return (n < 0) ? 0 : (n > RM_MAX_DLIGHTS ? RM_MAX_DLIGHTS : (int)n);
}

unsigned
rm_dlight_bit(int i)
{
	return ((i < 0) || (i >= RM_MAX_DLIGHTS)) ? 0 : (1u << i);
}

int
rm_lm_alloc(int *allocated, int w, int h, int *x, int *y)
{
	/* gl1's LM_AllocBlock is CommonAllocBlock's loop on the lightmap block (gl1_lightmap.c, gl1_scrap.c) */
	return rm_scrap_alloc(allocated, RM_LM_WIDTH, RM_LM_HEIGHT, w, h, x, y);
}

int
rm_lm_slices_ok(long n)
{
	return (n >= 1) && (n <= RM_LM_MAX_SLICES);
}

/* from gl1_lightmap.c, LM_CreateSurfaceLightmap */
int
rm_lm_place(int *allocated, int *slice, int w, int h, int *x, int *y)
{
	int empty[RM_LM_WIDTH];

	if ((w < 1) || (w > RM_LM_WIDTH) || (h < 1) || (h > RM_LM_HEIGHT) || (*slice < 0) ||
		(*slice >= RM_LM_MAX_SLICES))
	{
		return 0;
	}

	if (rm_lm_alloc(allocated, w, h, x, y))
	{
		return 1;
	}

	/* the next slice must exist and take the block when it is empty (gl1's second LM_AllocBlock) */
	memset(empty, 0, sizeof(empty));

	if ((*slice + 1 >= RM_LM_MAX_SLICES) || !rm_lm_alloc(empty, w, h, x, y))
	{
		return 0;
	}

	memcpy(allocated, empty, sizeof(empty));
	(*slice)++;
	return 2;
}

int
rm_region_ok(long tw, long th, long tslices, long slice, long x, long y, long w, long h)
{
	/* x >= 0 and x <= tw - w imply w <= tw, and with w >= 1 a texture at least one wide */
	return (slice >= 0) && (slice < tslices) && (x >= 0) && (y >= 0) && (w >= 1) && (h >= 1) &&
		(x <= tw - w) && (y <= th - h);
}

int
rm_lm_region_ok(long slice, long nslices, long x, long y, long w, long h)
{
	return rm_lm_slices_ok(nslices) && rm_region_ok(RM_LM_WIDTH, RM_LM_HEIGHT, nslices, slice, x, y, w, h);
}

/* from gl1_surf.c */
void
rm_lm_join(const rm_lmrect_t *adding, rm_lmrect_t *obj)
{
	if (adding->top < obj->top)
	{
		obj->top = adding->top;
	}

	if (adding->bottom > obj->bottom)
	{
		obj->bottom = adding->bottom;
	}

	if (adding->left < obj->left)
	{
		obj->left = adding->left;
	}

	if (adding->right > obj->right)
	{
		obj->right = adding->right;
	}
}

int
rm_lm_regen_mark(int uploaded, int dlit, int cacheable, int *dirty)
{
	*dirty = !uploaded || dlit;

	return !*dirty && cacheable;
}

/* from gl1_image.c, R_InitImages; a NaN is 0 (gl1 would convert it to a byte) */
int
rm_minlight_table(float m, unsigned char *table)
{
	int i;

	if (m != m)
	{
		m = 0;
	}

	m = m < 0 ? 0 : (m > 255 ? 255 : m);

	for (i = 0; i < 256; i++)
	{
		float inf = (255.0f - m) * (float)i / 255.0f + m;

		inf = inf < 0 ? 0 : (inf > 255 ? 255 : inf);
		table[i] = (unsigned char)inf;      /* the identity at m 0: 255 * i / 255 is i exactly */
	}

	return m != 0;
}

/*
 * Q_ftol, with the values a float cannot hold as an int (a NaN, or a
 * light past a billion from a huge r_modulate) saturated instead of
 * converted, which C leaves undefined; every other value is Q_ftol's.
 */
static long
rm_ftol(float f)
{
	if (f != f)
	{
		return 0;
	}

	if (f > 1e9f)
	{
		return 1000000000L;
	}

	if (f < -1e9f)
	{
		return -1000000000L;
	}

	return (long)f;
}

void
rm_lm_face_rect(int light_s, int light_t, int smax, int tmax, float *out)
{
	if ((smax < 1) || (tmax < 1))
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}

	out[0] = (float)light_s;
	out[1] = (float)light_t;
	out[2] = (float)(light_s + smax);
	out[3] = (float)(light_t + tmax);
}

/* the size rm_lm_size gives for the extents (smax - 1) * 16 and (tmax - 1) * 16 (below 1 is negative) */
static int
rm_lm_dims_ok(int smax, int tmax)
{
	int ok_s, ok_t;

	return rm_lm_size(((long)smax - 1) * 16, ((long)tmax - 1) * 16, &ok_s, &ok_t);
}

/* from gl1_light.c, R_BuildLightMap: the styles, before the dynamic lights (rm_lm_dlight, N8) */
int
rm_lm_styles(const unsigned char *samples, int smax, int tmax, int nummaps, const float (*rgb)[3],
		float modulate, float *blocklights)
{
	int i, size, maps;
	const unsigned char *lightmap;
	float scale[3];
	float *bl;

	if (!rm_lm_dims_ok(smax, tmax) || (nummaps < 0) || (nummaps > RM_LM_STYLES))
	{
		return 0;
	}

	size = smax * tmax;

	/* set to full bright if no light data */
	if (!samples)
	{
		for (i = 0; i < size * 3; i++)
		{
			blocklights[i] = 255;
		}

		return 1;
	}

	lightmap = samples;

	/* add all the lightmaps */
	if (nummaps == 1)
	{
		for (maps = 0; maps < nummaps; maps++)
		{
			bl = blocklights;

			for (i = 0; i < 3; i++)
			{
				scale[i] = modulate * rgb[maps][i];
			}

			if ((scale[0] == 1.0F) && (scale[1] == 1.0F) && (scale[2] == 1.0F))
			{
				for (i = 0; i < size; i++, bl += 3)
				{
					bl[0] = lightmap[i * 3 + 0];
					bl[1] = lightmap[i * 3 + 1];
					bl[2] = lightmap[i * 3 + 2];
				}
			}
			else
			{
				for (i = 0; i < size; i++, bl += 3)
				{
					bl[0] = lightmap[i * 3 + 0] * scale[0];
					bl[1] = lightmap[i * 3 + 1] * scale[1];
					bl[2] = lightmap[i * 3 + 2] * scale[2];
				}
			}

			lightmap += size * 3; /* skip to next lightmap */
		}
	}
	else
	{
		memset(blocklights, 0, sizeof(blocklights[0]) * size * 3);

		for (maps = 0; maps < nummaps; maps++)
		{
			bl = blocklights;

			for (i = 0; i < 3; i++)
			{
				scale[i] = modulate * rgb[maps][i];
			}

			if ((scale[0] == 1.0F) && (scale[1] == 1.0F) && (scale[2] == 1.0F))
			{
				for (i = 0; i < size; i++, bl += 3)
				{
					bl[0] += lightmap[i * 3 + 0];
					bl[1] += lightmap[i * 3 + 1];
					bl[2] += lightmap[i * 3 + 2];
				}
			}
			else
			{
				for (i = 0; i < size; i++, bl += 3)
				{
					bl[0] += lightmap[i * 3 + 0] * scale[0];
					bl[1] += lightmap[i * 3 + 1] * scale[1];
					bl[2] += lightmap[i * 3 + 2] * scale[2];
				}
			}

			lightmap += size * 3; /* skip to next lightmap */
		}
	}

	/* gl1 adds the dynamic lights here (R_AddDynamicLights): rm_lm_dlight, a step of its own (N8) */
	return 2;
}

void
rm_light_grey(float *rgb, int n)
{
	int i;

	for (i = 0; i < n; i++, rgb += 3)
	{
		rgb[0] = rgb[1] = rgb[2] = (rgb[0] + rgb[1] + rgb[2]) / 3.0f;
	}
}

/* the colour of a translucent brush entity's surface: the world's translucent surfaces', at gl1's alpha (TASK382) */
void
rm_trans_bmodel_color(float inverse_intensity, float *rgba)
{
	rm_trans_color(inverse_intensity, 0.25f, rgba);
}

/* from gl1_light.c, R_BuildLightMap: the store, after the dynamic lights */
int
rm_lm_store(int smax, int tmax, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char *dest, long stride, const float *blocklights)
{
	int r, g, b, a, max;
	int i, j;
	const float *bl;

	if (!rm_lm_dims_ok(smax, tmax) || (stride < (long)smax * RM_LM_BYTES))
	{
		return 0;
	}

	stride -= (smax << 2);
	bl = blocklights;

	for (i = 0; i < tmax; i++, dest += stride)
	{
		for (j = 0; j < smax; j++)
		{
			r = (int)rm_ftol(bl[0]);
			g = (int)rm_ftol(bl[1]);
			b = (int)rm_ftol(bl[2]);

			/* catch negative lights */
			if (r < 0)
			{
				r = 0;
			}

			if (g < 0)
			{
				g = 0;
			}

			if (b < 0)
			{
				b = 0;
			}

			/* determine the brightest of the three color components */
			if (r > g)
			{
				max = r;
			}
			else
			{
				max = g;
			}

			if (b > max)
			{
				max = b;
			}

			/* alpha is ONLY used for the mono lightmap case: the brightest component */
			a = max;

			/* rescale all the color components if the intensity of the greatest channel exceeds 1.0 */
			if (max > 255)
			{
				float t = 255.0F / max;

				r = r * t;
				g = g * t;
				b = b * t;
				a = a * t;
			}

			if (minlight)
			{
				r = minlight[r];
				g = minlight[g];
				b = minlight[b];
			}

			dest[0] = gamma[r];
			dest[1] = gamma[g];
			dest[2] = gamma[b];
			dest[3] = a;

			bl += 3;
			dest += 4;
		}
	}

	return 1;
}

/* from gl1_light.c, R_BuildLightMap without the dynamic lights: the styles, then the store */
int
rm_lm_build(const unsigned char *samples, int smax, int tmax, int nummaps, const float (*rgb)[3],
		float modulate, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char *dest, long stride, float *blocklights)
{
	/* nothing written to dest when either refuses (the styles write only blocklights, the scratch) */
	return rm_lm_styles(samples, smax, tmax, nummaps, rgb, modulate, blocklights) &&
		rm_lm_store(smax, tmax, minlight, gamma, dest, stride, blocklights);
}

/* from gl1_main.c, RI_BeginFrame */
int
rm_overbright(float v)
{
	int obb = (v != v) ? 0 : (v > 4 ? 4 : (v < 0 ? 0 : (int)v));

	return (obb == 3) ? 2 : obb;
}

int
rm_lm_env(int overbright, int lightmap_only)
{
	if (overbright)
	{
		return MTL_LM_COMBINE;
	}

	return lightmap_only ? MTL_LM_REPLACE : MTL_LM_MODULATE;
}

int
rm_lm_format(const char *map, long slices, char *buf, size_t len)
{
	size_t used = 0;

	if (len == 0)
	{
		return 0;
	}

	buf[0] = '\0';

	if (!rm_lm_slices_ok(slices) || !rm_append(buf, len, &used,
			"ref_metal: metal_stats: lightmaps %s: %ld slices of %d by %d (%ld bytes)", map, slices,
			RM_LM_WIDTH, RM_LM_HEIGHT, slices * RM_LM_WIDTH * RM_LM_HEIGHT * RM_LM_BYTES))
	{
		buf[0] = '\0';
		return 0;
	}

	return 1;
}

rm_reopen_t
rm_split_reopen(int pass_open, int pass_depth)
{
	return (pass_open && pass_depth) ? RM_REOPEN_3D_KEEP : RM_REOPEN_NONE;
}

/* ---- sky, warped water, flowing and translucent surfaces (N6) --------------------- */

/*
 * gl1's TURBSCALE and its table, constants/warpsin.h (included by
 * gl1_warp.c as r_turbsin), which gl1's RI_Init halves in place before
 * the first frame: the values the water uses are half of the file's.
 */
#define RM_TURBSCALE (256.0 / (2 * M_PI))

static const float rm_turbsin[RM_TURB_SIZE] = {
#include "../constants/warpsin.h"
};

float
rm_turb_sin(int i)
{
	return rm_turbsin[i & (RM_TURB_SIZE - 1)] * 0.5;
}

/* the int a double truncates to as gl1's (int) cast does, where that is defined; saturated, a NaN is 0, elsewhere */
static int
rm_itrunc(double d)
{
	if (d != d)
	{
		return 0;
	}

	if (d >= 2147483647.0)
	{
		return INT_MAX;
	}

	if (d <= -2147483648.0)
	{
		return INT_MIN;
	}

	return (int)d;
}

int
rm_warp_index(float c, float time)
{
	double x = (c * 0.125 + time) * RM_TURBSCALE;

	if (x != x)
	{
		return 0;
	}

	/* gl1 converts the value to an int unchecked; the table is periodic, so take it modulo its period */
	if ((x >= 2147483647.0) || (x <= -2147483648.0))
	{
		x = fmod(x, (double)RM_TURB_SIZE);

		if (x != x)
		{
			return 0;   /* an infinity */
		}
	}

	return (int)x & (RM_TURB_SIZE - 1);
}

float
rm_warp_scroll(float time, int flowing)
{
	if (!flowing)
	{
		return 0;
	}

	return -64 * ((time * 0.5) - rm_itrunc(time * 0.5));
}

float
rm_flow_scroll(float time)
{
	float scroll = -64 * ((time / 40.0) - rm_itrunc(time / 40.0));

	if (scroll == 0.0)
	{
		scroll = -64.0;
	}

	return scroll;
}

void
rm_warp_st(float os, float ot, float time, float scroll, float *s, float *t)
{
	float ss, tt;

	ss = os + rm_turb_sin(rm_warp_index(ot, time)) + scroll;
	tt = ot + rm_turb_sin(rm_warp_index(os, time));

	*s = ss * (1.0 / 64);
	*t = tt * (1.0 / 64);
}

/* ---- the warp subdivision ---- */

/* the vertices a piece may have after its cut: at most two per vertex it had, and it had RM_WARP_MAX_VERTS */
#define RM_WARP_CLIP 128

typedef struct
{
	const float *vec0, *vec1;
	float *out;
	unsigned long out_cap, nv;
	unsigned *polylen;
	unsigned poly_cap, np;
	unsigned long calls;
	int failed;
} rm_warp_ctx_t;

static void
rm_warp_piece(rm_warp_ctx_t *c, int numverts, float *verts, int depth)
{
	int i, j, k;
	float mins[3], maxs[3];
	float m;
	float *v;
	float front[RM_WARP_CLIP][3], back[RM_WARP_CLIP][3];
	int f, b;
	float dist[RM_WARP_MAX_VERTS + 1];
	float frac;
	float s, t;
	float total[3];
	float total_s, total_t;
	float *o;

	if (c->failed)
	{
		return;
	}

	if ((++c->calls > RM_WARP_MAX_CALLS) || (depth > RM_WARP_MAX_DEPTH) || (numverts > RM_WARP_MAX_VERTS) ||
		(numverts < 0))
	{
		c->failed = 1;
		return;
	}

	/* gl1's R_BoundPoly */
	mins[0] = mins[1] = mins[2] = FLT_MAX;
	maxs[0] = maxs[1] = maxs[2] = -FLT_MAX;
	v = verts;

	for (i = 0; i < numverts; i++)
	{
		for (j = 0; j < 3; j++, v++)
		{
			if (*v < mins[j])
			{
				mins[j] = *v;
			}

			if (*v > maxs[j])
			{
				maxs[j] = *v;
			}
		}
	}

	for (i = 0; i < 3; i++)
	{
		m = (mins[i] + maxs[i]) * 0.5;
		m = RM_WARP_SIZE * floor(m / RM_WARP_SIZE + 0.5);

		if (maxs[i] - m < 8)
		{
			continue;
		}

		if (m - mins[i] < 8)
		{
			continue;
		}

		/* cut it */
		v = verts + i;

		for (j = 0; j < numverts; j++, v += 3)
		{
			dist[j] = *v - m;
		}

		/* wrap cases */
		dist[j] = dist[0];
		v -= i;
		v[0] = verts[0];
		v[1] = verts[1];
		v[2] = verts[2];

		f = b = 0;
		v = verts;

		for (j = 0; j < numverts; j++, v += 3)
		{
			if (dist[j] >= 0)
			{
				front[f][0] = v[0];
				front[f][1] = v[1];
				front[f][2] = v[2];
				f++;
			}

			if (dist[j] <= 0)
			{
				back[b][0] = v[0];
				back[b][1] = v[1];
				back[b][2] = v[2];
				b++;
			}

			if ((dist[j] == 0) || (dist[j + 1] == 0))
			{
				continue;
			}

			if ((dist[j] > 0) != (dist[j + 1] > 0))
			{
				/* clip point */
				frac = dist[j] / (dist[j] - dist[j + 1]);

				for (k = 0; k < 3; k++)
				{
					front[f][k] = back[b][k] = v[k] + frac * (v[3 + k] - v[k]);
				}

				f++;
				b++;
			}
		}

		rm_warp_piece(c, f, front[0], depth + 1);
		rm_warp_piece(c, b, back[0], depth + 1);
		return;
	}

	/* a piece with no vertex has no fan (gl1 would divide by 0 for its centre) */
	if (numverts < 1)
	{
		return;
	}

	if ((c->np >= c->poly_cap) || (c->nv > c->out_cap) || ((unsigned long)numverts + 2 > c->out_cap - c->nv))
	{
		c->failed = 1;
		return;
	}

	/* add a point in the center to help keep warp valid */
	o = c->out + c->nv * RM_WARP_FLOATS;
	total[0] = total[1] = total[2] = 0;
	total_s = 0;
	total_t = 0;

	for (i = 0; i < numverts; i++, verts += 3)
	{
		o[(i + 1) * RM_WARP_FLOATS] = verts[0];
		o[(i + 1) * RM_WARP_FLOATS + 1] = verts[1];
		o[(i + 1) * RM_WARP_FLOATS + 2] = verts[2];
		s = verts[0] * c->vec0[0] + verts[1] * c->vec0[1] + verts[2] * c->vec0[2];
		t = verts[0] * c->vec1[0] + verts[1] * c->vec1[1] + verts[2] * c->vec1[2];

		total_s += s;
		total_t += t;
		total[0] = verts[0] + total[0];
		total[1] = verts[1] + total[1];
		total[2] = verts[2] + total[2];

		o[(i + 1) * RM_WARP_FLOATS + 3] = s;
		o[(i + 1) * RM_WARP_FLOATS + 4] = t;
	}

	{
		/* gl1's VectorScale takes its scale as a float */
		float scale = 1.0 / numverts;

		o[0] = total[0] * scale;
		o[1] = total[1] * scale;
		o[2] = total[2] * scale;
	}
	o[3] = total_s / numverts;
	o[4] = total_t / numverts;

	/* copy first vertex to last */
	memcpy(o + (numverts + 1) * RM_WARP_FLOATS, o + RM_WARP_FLOATS, RM_WARP_FLOATS * sizeof(float));

	c->polylen[c->np++] = (unsigned)numverts + 2;
	c->nv += (unsigned long)numverts + 2;
}

int
rm_warp_subdivide(const float *verts, int numverts, const float *vec0, const float *vec1,
		float *out, unsigned long out_cap, unsigned *polylen, unsigned poly_cap,
		unsigned *npolys, unsigned long *nverts)
{
	rm_warp_ctx_t c;
	float top[(RM_WARP_MAX_VERTS + 1) * 3];
	int i;

	*npolys = 0;
	*nverts = 0;

	if ((numverts < 3) || (numverts > RM_WARP_MAX_VERTS))
	{
		return 0;
	}

	/* a coordinate outside the bound, or not a number, is refused */
	for (i = 0; i < numverts * 3; i++)
	{
		if (!(fabsf(verts[i]) <= RM_WARP_COORD_MAX))
		{
			return 0;
		}

		top[i] = verts[i];
	}

	memset(&c, 0, sizeof(c));
	c.vec0 = vec0;
	c.vec1 = vec1;
	c.out = out;
	c.out_cap = out_cap;
	c.polylen = polylen;
	c.poly_cap = poly_cap;

	rm_warp_piece(&c, numverts, top, 0);

	if (c.failed)
	{
		return 0;
	}

	*npolys = c.np;
	*nverts = c.nv;
	return 1;
}

/* ---- the sky box ---- */

static const float rm_skyclip[6][3] = {
	{1, 1, 0},
	{1, -1, 0},
	{0, -1, 1},
	{0, 1, 1},
	{1, 0, 1},
	{-1, 0, 1}
};

static const int rm_st_to_vec[6][3] = {
	{3, -1, 2},
	{-3, 1, 2},

	{1, 3, 2},
	{-1, -3, 2},

	{-2, -1, 3}, /* 0 degrees yaw, look straight up */
	{2, -1, -3} /* look straight down */
};

static const int rm_vec_to_st[6][3] = {
	{-2, 3, 1},
	{2, 3, -1},

	{1, 3, 2},
	{-1, 3, -2},

	{-2, -1, 3},
	{-2, 1, -3}
};

static const int rm_skytexorder[6] = {0, 2, 1, 3, 4, 5};

void
rm_sky_clear(rm_skybounds_t *b)
{
	int i;

	for (i = 0; i < 6; i++)
	{
		b->mins[0][i] = b->mins[1][i] = 9999;
		b->maxs[0][i] = b->maxs[1][i] = -9999;
	}
}

/* gl1's R_DrawSkyPolygon: the face the fully clipped polygon maps to, and its bounds grown */
static void
rm_sky_draw_polygon(rm_skybounds_t *b, int nump, const float *vecs)
{
	int i, j, idx;
	float v[3], av[3];
	float s, t, dv;
	int axis;
	const float *vp;

	/* decide which face it maps to */
	v[0] = v[1] = v[2] = 0;

	for (i = 0, vp = vecs; i < nump; i++, vp += 3)
	{
		v[0] = vp[0] + v[0];
		v[1] = vp[1] + v[1];
		v[2] = vp[2] + v[2];
	}

	av[0] = fabs(v[0]);
	av[1] = fabs(v[1]);
	av[2] = fabs(v[2]);

	if ((av[0] > av[1]) && (av[0] > av[2]))
	{
		axis = (v[0] < 0) ? 1 : 0;
	}
	else if ((av[1] > av[2]) && (av[1] > av[0]))
	{
		axis = (v[1] < 0) ? 3 : 2;
	}
	else
	{
		axis = (v[2] < 0) ? 5 : 4;
	}

	/* project new texture coords */
	for (i = 0; i < nump; i++, vecs += 3)
	{
		j = rm_vec_to_st[axis][2];
		idx = (j > 0) ? (j - 1) : (-j - 1);

		if ((idx < 0) || (idx > 2))
		{
			return;
		}

		dv = (j > 0) ? vecs[idx] : -vecs[idx];

		if (dv < 0.001)
		{
			continue; /* don't divide by zero */
		}

		j = rm_vec_to_st[axis][0];
		idx = (j < 0) ? (-j - 1) : (j - 1);

		if ((idx < 0) || (idx > 2))
		{
			return;
		}

		s = (j < 0) ? -vecs[idx] / dv : vecs[idx] / dv;

		j = rm_vec_to_st[axis][1];
		idx = (j < 0) ? (-j - 1) : (j - 1);

		if ((idx < 0) || (idx > 2))
		{
			return;
		}

		t = (j < 0) ? -vecs[idx] / dv : vecs[idx] / dv;

		if (s < b->mins[0][axis])
		{
			b->mins[0][axis] = s;
		}

		if (t < b->mins[1][axis])
		{
			b->mins[1][axis] = t;
		}

		if (s > b->maxs[0][axis])
		{
			b->maxs[0][axis] = s;
		}

		if (t > b->maxs[1][axis])
		{
			b->maxs[1][axis] = t;
		}
	}
}

/* gl1's R_ClipSkyPolygon on vecs, which holds room for nump + 1 vertices (the wrap vertex is written) */
static int
rm_sky_clip_stage(rm_skybounds_t *b, int nump, float *vecs, int stage)
{
	const float *norm;
	float *v;
	int front, back;
	float d, e;
	float dists[RM_SKY_MAX_VERTS];
	int sides[RM_SKY_MAX_VERTS];
	float newv[2][RM_SKY_MAX_VERTS][3];
	int newc[2];
	int i, j;

	if ((nump < 0) || (nump > RM_SKY_MAX_VERTS - 2))
	{
		return 0;
	}

	if (stage == 6)
	{
		/* fully clipped, so draw it */
		rm_sky_draw_polygon(b, nump, vecs);
		return 1;
	}

	front = back = 0;
	norm = rm_skyclip[stage];

	for (i = 0, v = vecs; i < nump; i++, v += 3)
	{
		d = v[0] * norm[0] + v[1] * norm[1] + v[2] * norm[2];

		if (d > 0.1)
		{
			front = 1;
			sides[i] = 0;   /* SIDE_FRONT */
		}
		else if (d < -0.1)
		{
			back = 1;
			sides[i] = 1;   /* SIDE_BACK */
		}
		else
		{
			sides[i] = 2;   /* SIDE_ON */
		}

		dists[i] = d;
	}

	if (!front || !back)
	{
		/* not clipped */
		return rm_sky_clip_stage(b, nump, vecs, stage + 1);
	}

	/* clip it */
	sides[i] = sides[0];
	dists[i] = dists[0];
	vecs[i * 3] = vecs[0];
	vecs[i * 3 + 1] = vecs[1];
	vecs[i * 3 + 2] = vecs[2];
	newc[0] = newc[1] = 0;

	for (i = 0, v = vecs; i < nump; i++, v += 3)
	{
		/* a polygon that is not convex can cross a plane more often than a convex one: never past the buffers */
		if ((newc[0] >= RM_SKY_MAX_VERTS - 1) || (newc[1] >= RM_SKY_MAX_VERTS - 1))
		{
			return 0;
		}

		switch (sides[i])
		{
			case 0:
				memcpy(newv[0][newc[0]], v, 3 * sizeof(float));
				newc[0]++;
				break;
			case 1:
				memcpy(newv[1][newc[1]], v, 3 * sizeof(float));
				newc[1]++;
				break;
			default:
				memcpy(newv[0][newc[0]], v, 3 * sizeof(float));
				newc[0]++;
				memcpy(newv[1][newc[1]], v, 3 * sizeof(float));
				newc[1]++;
				break;
		}

		if ((sides[i] == 2) || (sides[i + 1] == 2) || (sides[i + 1] == sides[i]))
		{
			continue;
		}

		d = dists[i] / (dists[i] - dists[i + 1]);

		for (j = 0; j < 3; j++)
		{
			e = v[j] + d * (v[j + 3] - v[j]);
			newv[0][newc[0]][j] = e;
			newv[1][newc[1]][j] = e;
		}

		newc[0]++;
		newc[1]++;
	}

	/* continue */
	return rm_sky_clip_stage(b, newc[0], newv[0][0], stage + 1) &
		rm_sky_clip_stage(b, newc[1], newv[1][0], stage + 1);
}

int
rm_sky_clip(rm_skybounds_t *b, int nump, const float *vecs)
{
	float work[(RM_SKY_MAX_VERTS + 1) * 3];

	if ((nump < 0) || (nump > RM_SKY_MAX_VERTS - 2))
	{
		return 0;
	}

	memcpy(work, vecs, (size_t)nump * 3 * sizeof(float));
	return rm_sky_clip_stage(b, nump, work, 0);
}

int
rm_sky_prepare(rm_skybounds_t *b, float rotate)
{
	int i;

	if (!rotate)
	{
		return 1;
	}

	/* check for no sky at all */
	for (i = 0; i < 6; i++)
	{
		if ((b->mins[0][i] < b->maxs[0][i]) && (b->mins[1][i] < b->maxs[1][i]))
		{
			break;
		}
	}

	if (i == 6)
	{
		return 0; /* nothing visible */
	}

	for (i = 0; i < 6; i++)
	{
		b->mins[0][i] = -1;
		b->mins[1][i] = -1;
		b->maxs[0][i] = 1;
		b->maxs[1][i] = 1;
	}

	return 1;
}

int
rm_sky_face_visible(const rm_skybounds_t *b, int face)
{
	if ((face < 0) || (face >= 6))
	{
		return 0;
	}

	return !((b->mins[0][face] >= b->maxs[0][face]) || (b->mins[1][face] >= b->maxs[1][face]));
}

int
rm_sky_image_of_face(int face)
{
	return ((face >= 0) && (face < 6)) ? rm_skytexorder[face] : -1;
}

int
rm_sky_vec(float s, float t, int face, int farsee, float *v, float *st)
{
	float b[3];
	int j, k, idx;
	const float sky_min = 1.0 / 512, sky_max = 511.0 / 512;

	if ((face < 0) || (face >= 6))
	{
		return 0;
	}

	if (!farsee)
	{
		b[0] = s * 2300;
		b[1] = t * 2300;
		b[2] = 2300;
	}
	else
	{
		b[0] = s * 4096;
		b[1] = t * 4096;
		b[2] = 4096;
	}

	for (j = 0; j < 3; j++)
	{
		k = rm_st_to_vec[face][j];
		idx = (k < 0) ? (-k - 1) : (k - 1);

		if ((idx < 0) || (idx > 2))
		{
			return 0;
		}

		v[j] = (k < 0) ? -b[idx] : b[idx];
	}

	/* avoid bilerp seam */
	s = (s + 1) * 0.5;
	t = (t + 1) * 0.5;

	if (s < sky_min)
	{
		s = sky_min;
	}
	else if (s > sky_max)
	{
		s = sky_max;
	}

	if (t < sky_min)
	{
		t = sky_min;
	}
	else if (t > sky_max)
	{
		t = sky_max;
	}

	t = 1.0 - t;

	st[0] = s;
	st[1] = t;
	return 1;
}

void
rm_sky_matrix(float *out, const float *world, const float *origin, float time, float rotate,
		const float *axis)
{
	float t[16];

	mtl_mat_translate(t, origin[0], origin[1], origin[2]);
	mtl_mat_mul(out, world, t);
	rm_mat_rotate_on(out, time * rotate, axis[0], axis[1], axis[2]);
}

int
rm_sky_name_ok(const char *name)
{
	size_t i, n;

	if (!name)
	{
		return 0;
	}

	n = strnlen(name, RM_SKY_NAME_MAX + 1);

	if ((n < 1) || (n > RM_SKY_NAME_MAX) || (name[0] == '.'))
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		char c = name[i];

		if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) ||
			(c == '_') || (c == '-') || (c == '.')))
		{
			return 0;
		}

		if ((c == '.') && (name[i + 1] == '.'))
		{
			return 0;
		}
	}

	return 1;
}

int
rm_sky_params_ok(float rotate, const float *axis)
{
	return isfinite(rotate) && isfinite(axis[0]) && isfinite(axis[1]) && isfinite(axis[2]);
}

float
rm_trans_alpha(int texflags)
{
	if (texflags & RM_TEX_TRANS33)
	{
		return 0.33f;
	}

	if (texflags & RM_TEX_TRANS66)
	{
		return 0.66f;
	}

	return 1.0f;
}

void
rm_trans_color(float inverse_intensity, float alpha, float *rgba)
{
	rgba[0] = rgba[1] = rgba[2] = inverse_intensity;
	rgba[3] = alpha;
}

float
rm_inverse_intensity(float gamma, float intensity)
{
	return gamma / intensity;
}

int
rm_warp_color(int overbright, float inverse_intensity, float *rgba)
{
	if (overbright)
	{
		rgba[0] = rgba[1] = rgba[2] = rgba[3] = 1.0f;
		return 0;
	}

	rgba[0] = rgba[1] = rgba[2] = inverse_intensity;
	rgba[3] = 1.0f;
	return 1;
}

int
rm_world_frame(float time)
{
	return rm_itrunc(time * 2);
}

int
rm_alpha_break(long count, int cur_tex, float cur_alpha, int tex, float alpha)
{
	return (count > 0) && ((cur_tex != tex) || (cur_alpha != alpha));
}

/* ---- alias models, the view weapon and brush entities (N7) ---------------------------- */

/* shared.h's vector macros, which rm_pure.c does not include: the same text, so the same arithmetic */
#define RM_DotProduct(x, y) (x[0] * y[0] + x[1] * y[1] + x[2] * y[2])

/* gl1_mesh.c's tables */
static const float rm_avertexnormals[RM_NUMVERTEXNORMALS][3] = {
#include "../constants/anorms.h"
};

static const float rm_avertexnormal_dots[RM_SHADEDOT_QUANT][256] = {
#include "../constants/anormtab.h"
};

/* a little-endian int of the file, as LittleLong reads it on a little-endian host */
static long
rm_le32(const unsigned char *p)
{
	unsigned u = (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
	int i;

	memcpy(&i, &u, sizeof(i));
	return i;
}

static int
rm_le_float_ok(const unsigned char *p)
{
	unsigned u = (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
	float f;

	memcpy(&f, &u, sizeof(f));
	return isfinite(f) != 0;
}

int
rm_alias_region(mtl_ring_t *ring, long nv, long ni, rm_region_t *r)
{
	mtl_ring_t saved;
	long voff, ioff;

	memset(r, 0, sizeof(*r));

	if (!ring || (nv < 3) || (nv > RM_ALIAS_MAX_VERTS) || (ni < 3) || (ni > RM_ALIAS_MAX_INDICES) || (ni % 3))
	{
		return 0;
	}

	saved = *ring;
	voff = mtl_ring_alloc(ring, (size_t)nv * RM_AVERT_STRIDE);
	ioff = (voff < 0) ? -1 : mtl_ring_alloc(ring, (size_t)ni * sizeof(unsigned short));

	if (ioff < 0)
	{
		*ring = saved;
		return 0;
	}

	r->voff = voff;
	r->ioff = ioff;
	r->nverts = (unsigned long)nv;
	r->nindices = (unsigned long)ni;
	r->vbytes = (size_t)nv * RM_AVERT_STRIDE;
	r->ibytes = (size_t)ni * sizeof(unsigned short);
	return 1;
}

int
rm_ring_hold(mtl_ring_t *ring, size_t *held, size_t n, size_t keep)
{
	const size_t at = (ring->used + MTL_RING_ALIGN - 1) / MTL_RING_ALIGN * MTL_RING_ALIGN;
	const size_t free = (at < ring->size) ? ring->size - at : 0;

	/* n is bounded before it is rounded up, so nothing wraps */
	if ((n == 0) || (n > free))
	{
		return 0;
	}

	n = (n + MTL_RING_ALIGN - 1) / MTL_RING_ALIGN * MTL_RING_ALIGN;

	if ((n > free) || (keep > free - n))
	{
		return 0;
	}

	ring->size -= n;
	*held += n;
	return 1;
}

void
rm_ring_release(mtl_ring_t *ring, size_t *held, size_t n)
{
	if (n > *held)
	{
		n = *held;
	}

	ring->size += n;
	*held -= n;
}

/* ofs + cnt * size inside 0 .. end, in 64 bits (the loader's MD2_RANGE_BAD, negated) */
static int
rm_md2_range_ok(long ofs, long cnt, long size, long end)
{
	return (ofs >= 0) && ((long long)ofs + (long long)cnt * (long long)size <= (long long)end);
}

int
rm_regions_apart(const long *ofs, const long *bytes, int n, long header)
{
	int i, j;

	for (i = 0; i < n; i++)
	{
		if ((ofs[i] < header) || (bytes[i] < 0))
		{
			return 0;
		}

		for (j = 0; j < i; j++)
		{
			if ((bytes[i] > 0) && (bytes[j] > 0) &&
				((long long)ofs[i] < (long long)ofs[j] + (long long)bytes[j]) &&
				((long long)ofs[j] < (long long)ofs[i] + (long long)bytes[i]))
			{
				return 0;
			}
		}
	}

	return 1;
}

/* the command stream of norder ints at cmds: 1 with the expanded counts when gl1's draw can walk it */
static int
rm_md2_stream_ok(const unsigned char *cmds, long norder, long num_xyz, long *verts, long *indices)
{
	long pos = 0;

	*verts = *indices = 0;

	for (;;)
	{
		long c, n, k;

		if (pos >= norder)
		{
			return 0;   /* no terminating 0 */
		}

		c = rm_le32(cmds + 4 * pos);
		pos++;

		if (c == 0)
		{
			return *verts > 0;
		}

		n = (c < 0) ? -c : c;

		if ((n < 3) || (n > (norder - pos) / 3))
		{
			return 0;
		}

		for (k = 0; k < n; k++)
		{
			const unsigned char *v = cmds + 4 * (pos + 3 * k);
			long xyz = rm_le32(v + 8);

			if (!rm_le_float_ok(v) || !rm_le_float_ok(v + 4) || (xyz < 0) || (xyz >= num_xyz))
			{
				return 0;
			}
		}

		pos += 3 * n;
		*verts += n;
		*indices += 3 * (n - 2);

		if (*verts > RM_ALIAS_MAX_VERTS)
		{
			return 0;
		}
	}
}

int
rm_md2_check(const unsigned char *buf, long len, rm_md2_info_t *info)
{
	long h[RM_MD2_HEADER / 4], skins, ofs_end, f, i, ofs[5], bytes[5];

	memset(info, 0, sizeof(*info));

	if (!buf || (len < RM_MD2_HEADER))
	{
		return 0;
	}

	for (i = 0; i < RM_MD2_HEADER / 4; i++)
	{
		h[i] = rm_le32(buf + 4 * i);
	}

	/* dmdl_t: ident, version, skinwidth, skinheight, framesize, num_skins, num_xyz, num_st, num_tris,
	   num_glcmds, num_frames, ofs_skins, ofs_st, ofs_tris, ofs_frames, ofs_glcmds, ofs_end */
	ofs_end = h[16];

	/* the loader's conditions, in its order */
	if ((h[0] != RM_MD2_IDENT) || (h[1] != RM_MD2_VERSION) || (ofs_end < 0) || (ofs_end > len) ||
		(h[3] > RM_MD2_MAX_SKINHEIGHT) || (h[6] <= 0) || (h[6] > RM_MD2_MAX_VERTS) || (h[7] <= 0) ||
		(h[8] <= 0) || (h[10] <= 0))
	{
		return 0;
	}

	skins = (h[5] > RM_MD2_MAX_SKINS) ? RM_MD2_MAX_SKINS : h[5];   /* the loader keeps the first 32 */

	if ((skins < 0) || (h[9] <= 0) || (h[4] < RM_MD2_FRAME_HEADER + 4 * h[6]) ||
		!rm_md2_range_ok(h[11], skins, RM_MD2_SKINNAME, ofs_end) ||
		!rm_md2_range_ok(h[12], h[7], 4, ofs_end) ||
		!rm_md2_range_ok(h[13], h[8], 12, ofs_end) ||
		!rm_md2_range_ok(h[14], h[10], h[4], ofs_end) ||
		!rm_md2_range_ok(h[15], h[9], 4, ofs_end))
	{
		return 0;
	}

	/*
	 * The loader swaps the header into its hunk, clamps num_skins there to
	 * 32 and then copies each region to the region's own offset: a region
	 * over the header puts the file's words back (a num_skins past 32 then
	 * makes its skin loop write past model_t.skins), and two regions over
	 * each other leave the hunk unlike the file read here. Every region
	 * past the header, no two sharing a byte (the skins as many as it
	 * copies; the counts are inside ofs_end, so the products are too).
	 */
	ofs[0] = h[11];
	bytes[0] = skins * RM_MD2_SKINNAME;
	ofs[1] = h[12];
	bytes[1] = h[7] * 4;
	ofs[2] = h[13];
	bytes[2] = h[8] * 12;
	ofs[3] = h[14];
	bytes[3] = h[10] * h[4];
	ofs[4] = h[15];
	bytes[4] = h[9] * 4;

	if (!rm_regions_apart(ofs, bytes, 5, RM_MD2_HEADER))
	{
		return 0;
	}

	/* what the loader reads in place and gl1's draw trusts */
	if ((h[14] % 4) || (h[4] % 4) || (h[15] % 4) || (h[12] % 2) || (h[13] % 2))
	{
		return 0;
	}

	/* the loader refuses a triangle whose vertex or st index is out of range (FIX3) */
	for (i = 0; i < 6 * h[8]; i++)
	{
		const unsigned char *s = buf + h[13] + 2 * i;
		long v = s[0] | (s[1] << 8);

		if (v >= 0x8000)
		{
			v -= 0x10000;   /* a short */
		}

		if ((v < 0) || (v >= ((i % 6) < 3 ? h[6] : h[7])))
		{
			return 0;
		}
	}

	for (i = 0; i < skins; i++)
	{
		if (!memchr(buf + h[11] + i * RM_MD2_SKINNAME, 0, RM_MD2_SKINNAME))
		{
			return 0;
		}
	}

	for (f = 0; f < h[10]; f++)
	{
		const unsigned char *frame = buf + h[14] + f * h[4];

		for (i = 0; i < 6; i++)
		{
			if (!rm_le_float_ok(frame + 4 * i))
			{
				return 0;
			}
		}

		for (i = 0; i < h[6]; i++)
		{
			if (frame[RM_MD2_FRAME_HEADER + 4 * i + 3] >= RM_NUMVERTEXNORMALS)
			{
				return 0;
			}
		}
	}

	if (!rm_md2_stream_ok(buf + h[15], h[9], h[6], &info->verts, &info->indices))
	{
		info->verts = info->indices = 0;
		return 0;
	}

	info->num_xyz = (int)h[6];
	info->num_frames = (int)h[10];
	info->num_skins = (int)skins;
	info->framesize = (int)h[4];
	info->ofs_frames = (int)h[14];
	info->ofs_glcmds = (int)h[15];
	info->num_glcmds = (int)h[9];
	return 1;
}

int
rm_sp2_check(const unsigned char *buf, long len)
{
	long n, i, ofs, bytes;

	if (!buf || (len < RM_SP2_HEADER) || (rm_le32(buf) != RM_SP2_IDENT) || (rm_le32(buf + 4) != RM_SP2_VERSION))
	{
		return 0;
	}

	n = rm_le32(buf + 8);

	if (n <= 0)
	{
		return 0;
	}

	if (n > RM_MD2_MAX_SKINS)
	{
		n = RM_MD2_MAX_SKINS;   /* the loader keeps the first 32 */
	}

	/* its one region, the frame records the loader writes in place, past the header (it is, by the format) */
	ofs = RM_SP2_HEADER;
	bytes = n * RM_SP2_FRAME;

	if (!rm_md2_range_ok(ofs, n, RM_SP2_FRAME, len) || !rm_regions_apart(&ofs, &bytes, 1, RM_SP2_HEADER))
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		if (!memchr(buf + ofs + i * RM_SP2_FRAME + 16, 0, RM_MD2_SKINNAME))
		{
			return 0;
		}
	}

	return 1;
}

/* from gl1_mesh.c, R_CullAliasModel (cull) and R_DrawAliasModel */
void
rm_alias_frames(int *frame, int *oldframe, int numframes, int cull)
{
	if (cull)
	{
		if ((*frame >= numframes) || (*frame < 0))
		{
			*frame = 0;
		}

		if ((*oldframe >= numframes) || (*oldframe < 0))
		{
			*oldframe = 0;
		}

		return;
	}

	if ((*frame >= numframes) || (*frame < 0))
	{
		*frame = 0;
		*oldframe = 0;
	}

	if ((*oldframe >= numframes) || (*oldframe < 0))
	{
		*frame = 0;
		*oldframe = 0;
	}
}

/* from gl1_mesh.c, R_DrawAliasModel's select skin */
int
rm_alias_skin(int skinnum, const void *const *skins)
{
	if ((skinnum >= RM_MD2_MAX_SKINS) || (skinnum < 0))
	{
		return 0;
	}

	return skins[skinnum] ? skinnum : 0;
}

/* from gl1_mesh.c, R_DrawAliasFrameLerp */
void
rm_alias_lerp_setup(const float *fscale, const float *ftranslate, const float *oscale, const float *otranslate,
		float backlerp, const float *delta, const float *forward, const float *right, const float *up,
		float *move, float *frontv, float *backv)
{
	float frontlerp;
	int i;

	frontlerp = 1.0 - backlerp;

	/* move should be the delta back to the previous frame * backlerp */
	move[0] = RM_DotProduct(delta, forward); /* forward */
	move[1] = -RM_DotProduct(delta, right); /* left */
	move[2] = RM_DotProduct(delta, up); /* up */

	move[0] = move[0] + otranslate[0];
	move[1] = move[1] + otranslate[1];
	move[2] = move[2] + otranslate[2];

	for (i = 0; i < 3; i++)
	{
		move[i] = backlerp * move[i] + frontlerp * ftranslate[i];
	}

	for (i = 0; i < 3; i++)
	{
		frontv[i] = frontlerp * fscale[i];
		backv[i] = backlerp * oscale[i];
	}
}

/* from gl1_mesh.c, R_LerpVerts; a light normal index is below RM_NUMVERTEXNORMALS (rm_md2_check), bounded again */
void
rm_alias_lerp(int n, const unsigned char *v, const unsigned char *ov, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4])
{
	int i;

	if (shell)
	{
		for (i = 0; i < n; i++, v += 4, ov += 4)
		{
			const int ni = (v[3] < RM_NUMVERTEXNORMALS) ? v[3] : 0;
			const float *normal = rm_avertexnormals[ni];

			out[i][0] = move[0] + ov[0] * backv[0] + v[0] * frontv[0] +
					  normal[0] * RM_POWERSUIT_SCALE;
			out[i][1] = move[1] + ov[1] * backv[1] + v[1] * frontv[1] +
					  normal[1] * RM_POWERSUIT_SCALE;
			out[i][2] = move[2] + ov[2] * backv[2] + v[2] * frontv[2] +
					  normal[2] * RM_POWERSUIT_SCALE;
		}
	}
	else
	{
		for (i = 0; i < n; i++, v += 4, ov += 4)
		{
			out[i][0] = move[0] + ov[0] * backv[0] + v[0] * frontv[0];
			out[i][1] = move[1] + ov[1] * backv[1] + v[1] * frontv[1];
			out[i][2] = move[2] + ov[2] * backv[2] + v[2] * frontv[2];
		}
	}
}

int
rm_alias_lit(int flags)
{
	return !(flags & (RM_RF_SHELLS | RM_RF_FULLBRIGHT));
}

float
rm_alias_glow(int flags, int rdflags, int look, float value)
{
	if (!look || !(value > 0.0f) || (flags & (RM_RF_SHELLS | RM_RF_FULLBRIGHT | RM_RF_TRANSLUCENT)) ||
		((rdflags & RM_RDF_IRGOGGLES) && (flags & RM_RF_IR_VISIBLE)))
	{
		return 0.0f;
	}

	return (value < 1.0f) ? value : 1.0f;
}

void
rm_alias_glow_verts(rm_avert_t *v, long nv, float strength)
{
	long i;

	for (i = 0; i < nv; i++)
	{
		v[i].color[0] = v[i].color[1] = v[i].color[2] = strength;
		v[i].color[3] = 1.0f;
	}
}

/* from gl1_mesh.c, R_DrawAliasModel's lighting information */
void
rm_alias_shade(int flags, int rdflags, const float *point, float time, float overbright, float *shadelight)
{
	int i;

	if (flags & RM_RF_SHELLS)
	{
		shadelight[0] = shadelight[1] = shadelight[2] = 0;

		if (flags & RM_RF_SHELL_HALF_DAM)
		{
			shadelight[0] = 0.56;
			shadelight[1] = 0.59;
			shadelight[2] = 0.45;
		}

		if (flags & RM_RF_SHELL_DOUBLE)
		{
			shadelight[0] = 0.9;
			shadelight[1] = 0.7;
		}

		if (flags & RM_RF_SHELL_RED)
		{
			shadelight[0] = 1.0;
		}

		if (flags & RM_RF_SHELL_GREEN)
		{
			shadelight[1] = 1.0;
		}

		if (flags & RM_RF_SHELL_BLUE)
		{
			shadelight[2] = 1.0;
		}
	}
	else if (flags & RM_RF_FULLBRIGHT)
	{
		for (i = 0; i < 3; i++)
		{
			shadelight[i] = 1.0;
		}
	}
	else
	{
		for (i = 0; i < 3; i++)
		{
			shadelight[i] = point[i];
		}
	}

	if (flags & RM_RF_MINLIGHT)
	{
		for (i = 0; i < 3; i++)
		{
			if (shadelight[i] > 0.1)
			{
				break;
			}
		}

		if (i == 3)
		{
			shadelight[0] = 0.1;
			shadelight[1] = 0.1;
			shadelight[2] = 0.1;
		}
	}

	if (flags & RM_RF_GLOW)
	{
		/* bonus items will pulse with time */
		float scale;
		float min;

		scale = 0.1 * sin(time * 7);

		for (i = 0; i < 3; i++)
		{
			min = shadelight[i] * 0.8;
			shadelight[i] += scale;

			if (shadelight[i] < min)
			{
				shadelight[i] = min;
			}
		}
	}

	/* gl1_overbrightbits applies to the mesh too, or it appears dimmer relative to walls */
	if (overbright)
	{
		for (i = 0; i < 3; ++i)
		{
			shadelight[i] *= overbright;
		}
	}

	/* ir goggles color override */
	if ((rdflags & RM_RDF_IRGOGGLES) && (flags & RM_RF_IR_VISIBLE))
	{
		shadelight[0] = 1.0;
		shadelight[1] = 0.0;
		shadelight[2] = 0.0;
	}
}

/*
 * from gl1_main.c, R_SetLightLevel: pick the greatest component. The client
 * sends the level as one byte, in which one below 0 would be bright and one
 * above 255 dark, so it is held between the two (FIX538).
 */
float
rm_light_level(const float *shadelight)
{
	float level = shadelight[0];

	if (shadelight[1] > level)
	{
		level = shadelight[1];
	}

	if (shadelight[2] > level)
	{
		level = shadelight[2];
	}

	level *= 150;

	return (level < 0) ? 0 : (level > 255) ? 255 : level;
}

/* from gl1_mesh.c: shadedots = r_avertexnormal_dots[((int)(angles[1] * (SHADEDOT_QUANT / 360.0))) & (SHADEDOT_QUANT - 1)] */
int
rm_shadedot_row(float yaw)
{
	return rm_itrunc(yaw * (RM_SHADEDOT_QUANT / 360.0)) & (RM_SHADEDOT_QUANT - 1);
}

float
rm_shadedot(int row, int normal)
{
	return rm_avertexnormal_dots[row & (RM_SHADEDOT_QUANT - 1)][normal & 255];
}

unsigned char
rm_alias_alpha(int flags, float alpha)
{
	float a = (flags & RM_RF_TRANSLUCENT) ? alpha : 1.0;
	float v = a * 255;

	/* gl1's conversion of alpha * 255 to a byte, defined from 0 to 255 */
	if (!(v >= 0))
	{
		return 0;
	}

	if (v >= 255)
	{
		return 255;
	}

	return (unsigned char)v;
}

/* gl1's truncation of a light to a colour index, and Q_clamp(idx, 0, 255) */
static int
rm_alias_index(float f)
{
	int idx = rm_itrunc(f);

	return (0 > idx) ? 0 : (idx > 255) ? 255 : idx;
}

/* from gl1_mesh.c, R_DrawAliasFrameLerp, with GLBUFFER_COLOR and the shim's reading of the bytes */
void
rm_alias_color(float l, const float *shadelight, int shell, const unsigned char *minlight,
		const unsigned char *gamma, unsigned char alpha, float *rgba)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		int idx;

		if (shell)
		{
			idx = rm_alias_index(shadelight[i] * 255);
		}
		else
		{
			idx = rm_alias_index(l * shadelight[i] * 255);
		}

		if (minlight)
		{
			idx = minlight[idx];
		}

		rgba[i] = gamma[idx] / 255.0f;
	}

	rgba[3] = alpha / 255.0f;
}

long
rm_alias_emit(const int *order, long norder, const float (*lerped)[4], const unsigned char *verts, int num_xyz,
		int row, const float *shadelight, int shell, const unsigned char *minlight, const unsigned char *gamma,
		unsigned char alpha, rm_avert_t *out, long vcap, unsigned short *idx, long icap, long *nidx)
{
	long pos = 0, nv = 0, ni = 0;

	*nidx = 0;

	for (;;)
	{
		long count, i, fan;

		/* get the vertex count and primitive type */
		if (pos >= norder)
		{
			return -1;
		}

		count = order[pos++];

		if (!count)
		{
			break; /* done */
		}

		fan = (count < 0);

		if (fan)
		{
			count = -count;
		}

		if ((count < 3) || (count > (norder - pos) / 3) || (count > vcap - nv) || (3 * (count - 2) > icap - ni))
		{
			return -1;
		}

		/* R_SetBufferIndices */
		for (i = 0; i < count - 2; i++)
		{
			if (fan)
			{
				idx[ni] = (unsigned short)nv;
				idx[ni + 1] = (unsigned short)(nv + i + 1);
				idx[ni + 2] = (unsigned short)(nv + i + 2);
			}
			else if (i % 2 == 0)
			{
				idx[ni] = (unsigned short)(nv + i);
				idx[ni + 1] = (unsigned short)(nv + i + 1);
				idx[ni + 2] = (unsigned short)(nv + i + 2);
			}
			else /* backwards order */
			{
				idx[ni] = (unsigned short)(nv + i + 2);
				idx[ni + 1] = (unsigned short)(nv + i + 1);
				idx[ni + 2] = (unsigned short)(nv + i);
			}

			ni += 3;
		}

		do
		{
			rm_avert_t *o = &out[nv];
			const int index_xyz = order[pos + 2];

			if ((index_xyz < 0) || (index_xyz >= num_xyz))
			{
				return -1;
			}

			memset(o, 0, sizeof(*o));
			o->pos[0] = lerped[index_xyz][0];
			o->pos[1] = lerped[index_xyz][1];
			o->pos[2] = lerped[index_xyz][2];
			o->pos[3] = 1.0f;

			if (shell)
			{
				rm_alias_color(0, shadelight, 1, minlight, gamma, alpha, o->color);
			}
			else
			{
				/* texture coordinates come from the draw list */
				memcpy(&o->uv[0], &order[pos], sizeof(float));
				memcpy(&o->uv[1], &order[pos + 1], sizeof(float));

				/* normals and vertexes come from the frame list */
				rm_alias_color(rm_shadedot(row, verts[4 * index_xyz + 3]), shadelight, 0, minlight, gamma,
						alpha, o->color);
			}

			pos += 3;
			nv++;
		}
		while (--count);
	}

	*nidx = ni;
	return nv;
}

/* from gl1_mesh.c, R_CullAliasModel */
int
rm_alias_culled(const float *fscale, const float *ftranslate, const float *oscale, const float *otranslate,
		int same, const float *origin, const float *forward, const float *right, const float *up,
		const float (*normal)[3], const float *dist)
{
	float mins[3], maxs[3], bbox[8][3];
	int i, p, f, aggregatemask = ~0;

	/* compute axially aligned mins and maxs */
	if (same)
	{
		for (i = 0; i < 3; i++)
		{
			mins[i] = ftranslate[i];
			maxs[i] = mins[i] + fscale[i] * 255;
		}
	}
	else
	{
		for (i = 0; i < 3; i++)
		{
			float thismins, oldmins, thismaxs, oldmaxs;

			thismins = ftranslate[i];
			thismaxs = thismins + fscale[i] * 255;

			oldmins = otranslate[i];
			oldmaxs = oldmins + oscale[i] * 255;

			if (thismins < oldmins)
			{
				mins[i] = thismins;
			}
			else
			{
				mins[i] = oldmins;
			}

			if (thismaxs > oldmaxs)
			{
				maxs[i] = thismaxs;
			}
			else
			{
				maxs[i] = oldmaxs;
			}
		}
	}

	/* compute a full bounding box, rotated */
	for (i = 0; i < 8; i++)
	{
		float tmp[3];

		tmp[0] = (i & 1) ? mins[0] : maxs[0];
		tmp[1] = (i & 2) ? mins[1] : maxs[1];
		tmp[2] = (i & 4) ? mins[2] : maxs[2];

		bbox[i][0] = RM_DotProduct(forward, tmp);
		bbox[i][1] = -RM_DotProduct(right, tmp);
		bbox[i][2] = RM_DotProduct(up, tmp);

		bbox[i][0] = origin[0] + bbox[i][0];
		bbox[i][1] = origin[1] + bbox[i][1];
		bbox[i][2] = origin[2] + bbox[i][2];
	}

	for (p = 0; p < 8; p++)
	{
		int mask = 0;

		for (f = 0; f < 4; f++)
		{
			float dp = RM_DotProduct(normal[f], bbox[p]);

			if ((dp - dist[f]) < 0)
			{
				mask |= (1 << f);
			}
		}

		aggregatemask &= mask;
	}

	return aggregatemask != 0;
}

/* from gl1_main.c, R_RotateForEntity, on the shim's matrices */
void
rm_entity_matrix(float *out, const float *world, const float *origin, const float *a)
{
	float t[16];

	memmove(out, world, 16 * sizeof(float));
	mtl_mat_translate(t, origin[0], origin[1], origin[2]);
	mtl_mat_mul(out, out, t);

	rm_mat_rotate_on(out, a[1], 0, 0, 1);
	rm_mat_rotate_on(out, -a[0], 0, 1, 0);
	rm_mat_rotate_on(out, -a[2], 1, 0, 0);
}

/* from gl1_buffer.c, R_ApplyGLBuffer with RF_WEAPONMODEL */
int
rm_weapon_projection(float *m, float fovy, float gunfov, float hand, int width, int height, float znear,
		int farsee, int underwater, float time, float waterwarp)
{
	mtl_mat_identity(m);

	if (hand == 1.0f)
	{
		float s[16];

		mtl_mat_scale(s, -1, 1, 1);
		mtl_mat_mul(m, m, s);
	}

	return rm_perspective_on(m, (gunfov < 0) ? fovy : gunfov, width, height, znear, farsee, underwater, time,
			waterwarp);
}

/* from gl1_buffer.c (glDepthRange) and gl1_main.c's R_Clear without gl1_ztrick: gldepthmin 0, gldepthmax 1 */
void
rm_alias_depth(int flags, double *znear, double *zfar)
{
	const double gldepthmin = 0, gldepthmax = 1;

	*znear = gldepthmin;
	*zfar = gldepthmax;

	if (flags & RM_RF_DEPTHHACK)
	{
		/* hack the depth range to prevent view model from poking into walls */
		*zfar = gldepthmin + 0.3 * (gldepthmax - gldepthmin);
	}
}

int
rm_alias_cull_mode(int cull, int flags, float hand)
{
	if (!cull)
	{
		return RMB_CULL_NONE;
	}

	return ((flags & RM_RF_WEAPONMODEL) && (hand == 1.0f)) ? RMB_CULL_BACK : RMB_CULL_FRONT;
}

int
rm_alias_drawn(int flags, float hand)
{
	return !((flags & RM_RF_WEAPONMODEL) && (hand == 2));
}

/* from gl1_surf.c, R_DrawBrushModel */
int
rm_brush_bounds(const float *origin, const float *angles, const float *mins, const float *maxs, float radius,
		float *bmins, float *bmaxs)
{
	int i;

	if (angles[0] || angles[1] || angles[2])
	{
		for (i = 0; i < 3; i++)
		{
			bmins[i] = origin[i] - radius;
			bmaxs[i] = origin[i] + radius;
		}

		return 1;
	}

	for (i = 0; i < 3; i++)
	{
		bmins[i] = origin[i] + mins[i];
		bmaxs[i] = origin[i] + maxs[i];
	}

	return 0;
}

void
rm_brush_modelorg(const float *vieworg, const float *origin, int rotated, const float *forward,
		const float *right, const float *up, float *modelorg)
{
	modelorg[0] = vieworg[0] - origin[0];
	modelorg[1] = vieworg[1] - origin[1];
	modelorg[2] = vieworg[2] - origin[2];

	if (rotated)
	{
		float temp[3];

		temp[0] = modelorg[0];
		temp[1] = modelorg[1];
		temp[2] = modelorg[2];
		modelorg[0] = RM_DotProduct(temp, forward);
		modelorg[1] = -RM_DotProduct(temp, right);
		modelorg[2] = RM_DotProduct(temp, up);
	}
}

int
rm_brush_face_visible(const float *modelorg, const float *normal, float dist, int planeback)
{
	const float dot = RM_DotProduct(modelorg, normal) - dist;

	return (planeback && (dot < -0.01)) || (!planeback && (dot > 0.01));
}

int
rm_entity_floats_ok(const float *origin, const float *oldorigin, const float *angles, float backlerp,
		float alpha)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		if (!isfinite(origin[i]) || !isfinite(oldorigin[i]) || !isfinite(angles[i]))
		{
			return 0;
		}
	}

	return isfinite(backlerp) && isfinite(alpha);
}

int
rm_entity_count(long n)
{
	return (n < 0) ? 0 : (n > RM_MAX_ENTITIES) ? RM_MAX_ENTITIES : (int)n;
}

/* ---- sprites, beams, null models, shadows, dynamic lights, flash blobs (N8) --------- */

/*
 * shared.c (src/common/shared/shared.c), which gl1's R_DrawBeam and
 * R_DrawAliasModel call and ref_metal and the host test link: gl1's own
 * functions, declared here as shared.h declares them (vec3_t is float[3])
 */
float VectorNormalize(float *v);
void VectorScale(const float *in, float scale, float *out);
void PerpendicularVector(float *dst, const float *src);
void RotatePointAroundVector(float *dst, const float *dir, const float *point, float degrees);

/* shared.c's VectorMA, the same statement (so the same contraction) */
static void
rm_vector_ma(const float *veca, float scale, const float *vecb, float *vecc)
{
	vecc[0] = veca[0] + scale * vecb[0];
	vecc[1] = veca[1] + scale * vecb[1];
	vecc[2] = veca[2] + scale * vecb[2];
}

static int
rm_finite3(const float *v)
{
	return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

int
rm_prim_indices(int strip, int n, int base, unsigned short *idx, int cap)
{
	int i, k = 0;

	/* a negative cap leaves cap / 3 at most 0, below n - 2 */
	if ((n < 3) || (base < 0) || ((long)base + n > 65536) || ((n - 2) > cap / 3))
	{
		return 0;
	}

	for (i = 0; i < n - 2; i++)
	{
		int p0, p1, p2;

		if (!strip)
		{
			p0 = 0;
			p1 = i + 1;
			p2 = i + 2;
		}
		else
		{
			/* GL 1.4, section 2.6.1: every odd triangle swaps its first two vertices */
			p0 = (i & 1) ? i + 1 : i;
			p1 = (i & 1) ? i : i + 1;
			p2 = i + 2;
		}

		idx[k++] = (unsigned short)(base + p0);
		idx[k++] = (unsigned short)(base + p1);
		idx[k++] = (unsigned short)(base + p2);
	}

	return k;
}

/* from gl1_main.c, R_DrawSpriteModel */
int
rm_sprite_frame(int frame, int numframes)
{
	if ((numframes < 1) || (numframes > RM_MD2_MAX_SKINS))
	{
		return -1;
	}

	/* A negative frame would leave a negative remainder and index before frames[] and skins[]; use the first frame. */
	if (frame < 0)
	{
		frame = 0;
	}

	return frame % numframes;
}

/* from gl1_main.c, R_DrawSpriteModel */
float
rm_sprite_alpha(int flags, float alpha, int *blend, int *atest)
{
	float a = 1.0F;

	if (flags & RM_RF_TRANSLUCENT)
	{
		a = alpha;
	}

	*blend = a != 1.0F;
	*atest = a == 1.0;
	return a;
}

/* from gl1_main.c, R_DrawSpriteModel */
int
rm_sprite_quad(const float *origin, int width, int height, int origin_x, int origin_y, const float *up,
		const float *right, float (*point)[3])
{
	/* gl1's int expressions -origin_y, height - origin_y, -origin_x and width - origin_x, without overflow */
	const float ny = (float)(-(long long)origin_y), hy = (float)((long long)height - origin_y);
	const float nx = (float)(-(long long)origin_x), wx = (float)((long long)width - origin_x);
	int i;

	rm_vector_ma(origin, ny, up, point[0]);
	rm_vector_ma(point[0], nx, right, point[0]);

	rm_vector_ma(origin, hy, up, point[1]);
	rm_vector_ma(point[1], nx, right, point[1]);

	rm_vector_ma(origin, hy, up, point[2]);
	rm_vector_ma(point[2], wx, right, point[2]);

	rm_vector_ma(origin, ny, up, point[3]);
	rm_vector_ma(point[3], wx, right, point[3]);

	for (i = 0; i < 4; i++)
	{
		if (!rm_finite3(point[i]))
		{
			return 0;
		}
	}

	return 1;
}

/* from gl1_main.c, R_DrawBeam */
int
rm_beam_points(const float *origin_in, const float *oldorigin_in, int frame, float (*vtx)[3])
{
	int i;
	float perpvec[3];
	float direction[3], normalized_direction[3];
	float start_points[RM_BEAM_SEGS][3], end_points[RM_BEAM_SEGS][3];
	float oldorigin[3], origin[3];
	unsigned int index_vtx = 0;
	unsigned int pointb;

	oldorigin[0] = oldorigin_in[0];
	oldorigin[1] = oldorigin_in[1];
	oldorigin[2] = oldorigin_in[2];

	origin[0] = origin_in[0];
	origin[1] = origin_in[1];
	origin[2] = origin_in[2];

	normalized_direction[0] = direction[0] = oldorigin[0] - origin[0];
	normalized_direction[1] = direction[1] = oldorigin[1] - origin[1];
	normalized_direction[2] = direction[2] = oldorigin[2] - origin[2];

	if (VectorNormalize(normalized_direction) == 0)
	{
		return 0;
	}

	PerpendicularVector(perpvec, normalized_direction);
	VectorScale(perpvec, frame / 2, perpvec);

	for (i = 0; i < 6; i++)
	{
		RotatePointAroundVector(start_points[i], normalized_direction, perpvec,
				(360.0 / RM_BEAM_SEGS) * i);
		/* VectorAdd, shared.h's macro */
		start_points[i][0] = start_points[i][0] + origin[0];
		start_points[i][1] = start_points[i][1] + origin[1];
		start_points[i][2] = start_points[i][2] + origin[2];
		end_points[i][0] = start_points[i][0] + direction[0];
		end_points[i][1] = start_points[i][1] + direction[1];
		end_points[i][2] = start_points[i][2] + direction[2];
	}

	for (i = 0; i < RM_BEAM_SEGS; i++)
	{
		memcpy(vtx[index_vtx++], start_points[i], sizeof(vtx[0]));
		memcpy(vtx[index_vtx++], end_points[i], sizeof(vtx[0]));

		pointb = (i + 1) % RM_BEAM_SEGS;
		memcpy(vtx[index_vtx++], start_points[pointb], sizeof(vtx[0]));
		memcpy(vtx[index_vtx++], end_points[pointb], sizeof(vtx[0]));
	}

	for (i = 0; i < RM_BEAM_VERTS; i++)
	{
		if (!rm_finite3(vtx[i]))
		{
			return -1;
		}
	}

	return 1;
}

/* from gl1_main.c, R_DrawBeam: glColor4ub(gammatable[clr[0]], gammatable[clr[1]], gammatable[clr[2]], clr[3]) */
void
rm_beam_color(const unsigned *palette, const unsigned char *gamma, int skinnum, float alpha, float *rgba)
{
	const unsigned p = palette[skinnum & 0xFF];
	const float a = alpha * 255;
	int clr[4];

	clr[0] = p & 0xFF;
	clr[1] = (p >> 8) & 0xFF;
	clr[2] = (p >> 16) & 0xFF;
	/* clr[3] = e->alpha * 255, defined inside an int; glColor4ub takes its low byte */
	clr[3] = ((a > -2147483648.0f) && (a < 2147483648.0f)) ? (int)a : ((a > 0) ? INT_MAX : INT_MIN);

	rgba[0] = gamma[clr[0]] / 255.0f;
	rgba[1] = gamma[clr[1]] / 255.0f;
	rgba[2] = gamma[clr[2]] / 255.0f;
	rgba[3] = (unsigned char)clr[3] / 255.0f;
}

/* from gl1_main.c, R_DrawNullModel */
void
rm_null_model(float (*vtx)[3])
{
	const float vtxA[] = {
		0, 0, -16,
		16 * cos( 0 * M_PI / 2 ), 16 * sin( 0 * M_PI / 2 ), 0,
		16 * cos( 1 * M_PI / 2 ), 16 * sin( 1 * M_PI / 2 ), 0,
		16 * cos( 2 * M_PI / 2 ), 16 * sin( 2 * M_PI / 2 ), 0,
		16 * cos( 3 * M_PI / 2 ), 16 * sin( 3 * M_PI / 2 ), 0,
		16 * cos( 4 * M_PI / 2 ), 16 * sin( 4 * M_PI / 2 ), 0
	};
	const float vtxB[] = {
		0, 0, 16,
		16 * cos( 4 * M_PI / 2 ), 16 * sin( 4 * M_PI / 2 ), 0,
		16 * cos( 3 * M_PI / 2 ), 16 * sin( 3 * M_PI / 2 ), 0,
		16 * cos( 2 * M_PI / 2 ), 16 * sin( 2 * M_PI / 2 ), 0,
		16 * cos( 1 * M_PI / 2 ), 16 * sin( 1 * M_PI / 2 ), 0,
		16 * cos( 0 * M_PI / 2 ), 16 * sin( 0 * M_PI / 2 ), 0
	};

	int i;

	/* row by row: each vtx[i] is three floats */
	for (i = 0; i < RM_NULL_VERTS / 2; i++)
	{
		memcpy(vtx[i], &vtxA[3 * i], sizeof(vtx[i]));
		memcpy(vtx[RM_NULL_VERTS / 2 + i], &vtxB[3 * i], sizeof(vtx[i]));
	}
}

/* from gl1_mesh.c, R_DrawAliasModel */
int
rm_shadow_drawn(int flags, float shadows)
{
	return (shadows != 0) && !(flags & (RM_RF_TRANSLUCENT | RM_RF_WEAPONMODEL | RM_RF_NOSHADOW));
}

/* from gl1_mesh.c, R_DrawAliasModel */
void
rm_shadevector(float yaw, float *shadevector)
{
	float an;

	an = yaw / 180 * M_PI;
	shadevector[0] = cos(-an);
	shadevector[1] = sin(-an);
	shadevector[2] = 1;
	VectorNormalize(shadevector);
}

/* from gl1_mesh.c, R_DrawAliasShadow */
void
rm_shadow_point(const float *p, const float *shadevector, float lheight, float *out)
{
	float point[3];
	float height;

	height = -lheight + 0.1f;

	memcpy(point, p, sizeof(point));

	point[0] -= shadevector[0] * (point[2] + lheight);
	point[1] -= shadevector[1] * (point[2] + lheight);
	point[2] = height;

	memcpy(out, point, sizeof(point));
}

/* from gl1_mesh.c, R_DrawAliasModel: glTranslatef(origin), then glRotatef(yaw, 0, 0, 1) */
void
rm_shadow_matrix(float *out, const float *world, const float *origin, float yaw)
{
	float t[16];

	memmove(out, world, 16 * sizeof(float));
	mtl_mat_translate(t, origin[0], origin[1], origin[2]);
	mtl_mat_mul(out, out, t);
	rm_mat_rotate_on(out, yaw, 0, 0, 1);
}

int
rm_dlight_ok(const float *origin, const float *color, float intensity)
{
	int i;

	/* each test fails for a NaN as well */
	if (!(fabsf(intensity) <= RM_DLIGHT_MAX_INTENSITY))
	{
		return 0;
	}

	for (i = 0; i < 3; i++)
	{
		if (!(fabsf(origin[i]) <= RM_DLIGHT_MAX_COORD) || !(fabsf(color[i]) <= RM_DLIGHT_MAX_COLOR))
		{
			return 0;
		}
	}

	return 1;
}

/* the size of the light's point in texture space gl1 converts to int (less a luxel's 16 units) */
#define RM_DLIGHT_LOCAL_MAX 1073741824.0f

/* from gl1_light.c, R_AddDynamicLights: the body of its loop, for one light the surface is marked for */
int
rm_lm_dlight(float *blocklights, int smax, int tmax, const float *normal, float dist, const float *vecs0,
		const float *vecs1, int texturemin0, int texturemin1, const float *origin, float intensity,
		const float *color)
{
	int sd, td;
	float fdist, frad, fminlight;
	float impact[3], local[2];
	int s, t;
	int i;
	float *pfBL;
	float fsacc, ftacc;

	if (!rm_lm_dims_ok(smax, tmax))
	{
		return 0;
	}

	frad = intensity;
	fdist = RM_DotProduct(origin, normal) - dist;

	/* a plane or a light gl1 would carry as a NaN or an infinity into its int conversions */
	if (!isfinite(fdist) || !isfinite(frad))
	{
		return 0;
	}

	frad -= fabs(fdist);

	/* rad is now the highest intensity on the plane */
	fminlight = RM_DLIGHT_CUTOFF;

	if (frad < fminlight)
	{
		return 1;
	}

	fminlight = frad - fminlight;

	for (i = 0; i < 3; i++)
	{
		impact[i] = origin[i] - normal[i] * fdist;
	}

	local[0] = RM_DotProduct(impact, vecs0) + vecs0[3] - texturemin0;
	local[1] = RM_DotProduct(impact, vecs1) + vecs1[3] - texturemin1;

	/* gl1 converts local less up to 16 * 127 to int, then sums |s| and |t| / 2: defined inside these */
	if (!(fabsf(local[0]) <= RM_DLIGHT_LOCAL_MAX) || !(fabsf(local[1]) <= RM_DLIGHT_LOCAL_MAX))
	{
		return 0;
	}

	pfBL = blocklights;

	for (t = 0, ftacc = 0; t < tmax; t++, ftacc += 16)
	{
		td = local[1] - ftacc;

		if (td < 0)
		{
			td = -td;
		}

		for (s = 0, fsacc = 0; s < smax; s++, fsacc += 16, pfBL += 3)
		{
			sd = (long)(local[0] - fsacc);   /* Q_ftol */

			if (sd < 0)
			{
				sd = -sd;
			}

			if (sd > td)
			{
				fdist = sd + (td >> 1);
			}
			else
			{
				fdist = td + (sd >> 1);
			}

			if (fdist < fminlight)
			{
				pfBL[0] += (frad - fdist) * color[0];
				pfBL[1] += (frad - fdist) * color[1];
				pfBL[2] += (frad - fdist) * color[2];
			}
		}
	}

	return 1;
}

long
rm_bmodel_headnode(long firstnode, long numnodes)
{
	return ((firstnode >= 0) && (firstnode < numnodes)) ? firstnode : -1;
}

/* from gl1_light.c, R_RenderDlight, and the GLBUFFER_COLOR bytes as the shim reads them */
void
rm_flash_blob(const float *origin, float intensity, const float *color, const float *vpn, const float *vright,
		const float *vup, const unsigned char *gamma, rm_avert_t *out)
{
	const float rad = intensity * 0.35;
	int i, j, k = 0, clr[3];
	float vtx[3], a;

	memset(out, 0, RM_FLASH_VERTS * sizeof(*out));

	for ( i = 0; i < 3; i++ )
	{
		vtx [ i ] = origin [ i ] - vpn [ i ] * rad;
		clr [ i ] = color [ i ] * 51;	// 255 * 0.2 = 51
	}

	for (j = 0; j < 3; j++)
	{
		out[k].pos[j] = vtx[j];
		/* gammatable[clr]: gl1 reads outside the table below 0 and past 255 */
		out[k].color[j] = gamma[(clr[j] < 0) ? 0 : ((clr[j] > 255) ? 255 : clr[j])] / 255.0f;
	}

	out[k].pos[3] = 1;
	out[k].color[3] = 255 / 255.0f;
	k++;

	for ( i = 16; i >= 0; i-- )
	{
		a = i / 16.0 * M_PI * 2;

		for ( j = 0; j < 3; j++ )
		{
			vtx[ j ] = origin [ j ] + vright [ j ] * cos( a ) * rad
				+ vup [ j ] * sin( a ) * rad;
		}

		for (j = 0; j < 3; j++)
		{
			out[k].pos[j] = vtx[j];
			out[k].color[j] = gamma[0] / 255.0f;
		}

		out[k].pos[3] = 1;
		out[k].color[3] = 255 / 255.0f;
		k++;
	}
}

/* ---- particles (N9) ------------------------------------------------------------- */

int
rm_particle_count(long n, long *refused)
{
	long kept = (n < 0) ? 0 : ((n > RM_MAX_PARTICLES) ? RM_MAX_PARTICLES : n);

	*refused = (n > kept) ? (n - kept) : 0;
	return (int)kept;
}

int
rm_particle_ok(const float *origin, int color, float alpha)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		/* the negated form refuses NaN as well */
		if (!(fabsf(origin[i]) <= RM_PARTICLE_BOUND))
		{
			return 0;
		}
	}

	return (color >= 0) && (color < 256) && (alpha >= 0.0f) && (alpha <= 1.0f);
}

void
rm_point_fade(rm_avert_t *v, long q, float fade)
{
	long i;

	if (!(fade > 0.0f))
	{
		return;
	}

	fade = (fade < RM_FADE_MAX) ? fade : RM_FADE_MAX;

	for (i = 0; i < 4 * q; i++)
	{
		if (v[i].pad[1] == 1.0f)
		{
			v[i].pad[1] = RM_POINT_SOFT + fade;
		}
	}
}

/* ---- r_particle_soft (TASK428) ---- */

int
rm_soft_on(int pres_mode, float value)
{
	/* 0 is off, and so is no number */
	if ((value == 0.0f) || (value != value))
	{
		return 0;
	}

	return (pres_mode == RM_PRES_ENHANCED) || (pres_mode == RM_PRES_RTPRIMARY);
}

int
rm_particle_lit(int color)
{
	return ((color >= 0) && (color <= 15)) || ((color >= 232) && (color <= 239));
}

void
rm_particle_light(float *rgba, const float *light)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		const float l = light[i];

		/* no number fails both comparisons: 0 */
		rgba[i] *= (l >= 1.0f) ? 1.0f : ((l > 0.0f) ? l : 0.0f);
	}
}

void
rm_plight_begin(rm_plight_t *c)
{
	if (++c->stamp == 0)
	{
		memset(c, 0, sizeof(*c));
		c->stamp = 1;
	}

	c->fresh = 0;
	c->last = 0;
}

float *
rm_plight_cell(rm_plight_t *c, const float *origin, int *fresh)
{
	rm_plight_cell_t *at;
	int key[3], i;
	unsigned h;

	for (i = 0; i < 3; i++)
	{
		/* within RM_PARTICLE_BOUND (rm_particle_ok), so the quotient is far inside an int */
		key[i] = (int)floorf(origin[i] / RM_PLIGHT_CELL);
	}

	h = ((unsigned)key[0] * 73856093u) ^ ((unsigned)key[1] * 19349663u) ^ ((unsigned)key[2] * 83492791u);
	h &= RM_PLIGHT_CELLS - 1;
	at = &c->cell[h];

	if ((at->stamp == c->stamp) && (at->key[0] == key[0]) && (at->key[1] == key[1]) && (at->key[2] == key[2]))
	{
		*fresh = 0;
		return at->rgb;
	}

	if (c->fresh >= RM_PLIGHT_MAX)
	{
		*fresh = 0;
		return c->cell[c->last].rgb;
	}

	memcpy(at->key, key, sizeof(key));
	at->stamp = c->stamp;
	at->rgb[0] = at->rgb[1] = at->rgb[2] = 1.0f;
	c->fresh++;
	c->last = (int)h;
	*fresh = 1;
	return at->rgb;
}

float
rm_sprite_soft(float width, float height)
{
	const float side = (width < height) ? width : height;
	const float r = 0.25f * side;

	/* no number fails the first comparison: 2 */
	return (r > 2.0f) ? ((r < RM_SOFT_SPRITE_MAX) ? r : RM_SOFT_SPRITE_MAX) : 2.0f;
}

/* from gl1_main.c, R_DrawParticles and R_DrawParticles2: gammatable[colour byte] and p->alpha * 255 as bytes, read as the shim reads them */
void
rm_particle_color(const unsigned *palette, const unsigned char *gamma, int color, float alpha, float *rgba)
{
	const unsigned p = palette[color & 0xFF];

	rgba[0] = gamma[p & 0xFF] / 255.0f;
	rgba[1] = gamma[(p >> 8) & 0xFF] / 255.0f;
	rgba[2] = gamma[(p >> 16) & 0xFF] / 255.0f;
	/* a valid alpha is 0 to 1, so the byte is 0 to 255 */
	rgba[3] = (unsigned char)(alpha * 255) / 255.0f;
}

/* metal_particle_cap: gl1's largest particle size, or that size scaled like the size itself, by height / 480 */
float
rm_particle_cap(float max, float height, int mode)
{
	double cap;

	if ((mode != 1) || !(height > 0.0f) || !isfinite(max))
	{
		return max;
	}

	cap = (double)max * (double)height / 480.0;

	if (!(cap < (double)RM_POINT_ALIASED_MAX))
	{
		return RM_POINT_ALIASED_MAX;
	}

	return (float)cap;
}

/* GL's initial point state (the shim's mgl_state_reset) */
void
rm_point_state_init(rm_points_t *s)
{
	memset(s, 0, sizeof(*s));
	s->size = 1.0f;
	s->min = 0.0f;
	s->max = RM_POINT_ALIASED_MAX;
	s->att[0] = 1.0f;
}

/* the shim's glPointSize: a size that is not above 0 (NaN included) is refused and the old one stays */
void
rm_point_set_size(rm_points_t *s, float size)
{
	if (size > 0.0f)
	{
		s->size = size;
	}
}

/* the shim's glPointParameterf of GL_POINT_SIZE_MIN and _MAX: each a value below 0 refused (NaN is stored) */
void
rm_point_set_range(rm_points_t *s, float min, float max)
{
	if (!(min < 0.0f))
	{
		s->min = min;
	}

	if (!(max < 0.0f))
	{
		s->max = max;
	}
}

/* the shim's mgl_xform: out = m * (x, y, z, w), column-major as GL keeps m */
static void
rm_point_xform(const float *m, const float *v, double *out)
{
	int r;

	for (r = 0; r < 4; r++)
	{
		out[r] = (double)m[r] * v[0] + (double)m[4 + r] * v[1] + (double)m[8 + r] * v[2] + (double)m[12 + r] * v[3];
	}
}

/* from the shim's mgl_point_size (gl1/metal/mgl_draw.c): ARB_point_parameters, then the sizes GL allows */
float
rm_point_size(const rm_points_t *s, const float *eye)
{
	const float *a = s->att;
	double d2 = (double)eye[0] * eye[0] + (double)eye[1] * eye[1] + (double)eye[2] * eye[2];
	double den = a[0] + a[1] * sqrt(d2) + a[2] * d2;
	double size = s->size;

	if (den > 0.0)
	{
		size /= sqrt(den);
	}

	size = size < s->min ? s->min : size;
	size = size > s->max ? s->max : size;

	/* NaN or infinity (from the state or the attenuation) never leaves: 1 */
	if (!isfinite(size))
	{
		size = 1.0;
	}

	if (s->smooth)
	{
		size = size < RM_POINT_SMOOTH_MIN ? RM_POINT_SMOOTH_MIN : size;
		return (float)(size > RM_POINT_SMOOTH_MAX ? RM_POINT_SMOOTH_MAX : size);
	}

	size = floor(size + 0.5);
	size = size < 1.0 ? 1.0 : size;
	return (float)(size > RM_POINT_ALIASED_MAX ? RM_POINT_ALIASED_MAX : size);
}

/*
 * from the shim's mgl_point_quads: each point (position, colour) becomes
 * one quad in clip coordinates, corners in the shim's order, as the
 * smooth-point pipeline reads it (uv: the corner's offset from the centre
 * in pixels, pad: the radius and 1 for a smooth point, else 0). The
 * indices of quad k are 4k + (0 1 2 0 2 3).
 */
long
rm_point_quads(const rm_points_t *s, const float *mv, const float *mvp, const rm_avert_t *in, long n,
		rm_avert_t *out, long vcap, unsigned short *idx, long icap)
{
	static const double corner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
	double clip[4], eye[4], xw, yw, cx, cy, half;
	float e[4], size;
	long i, k = 0;
	int c;

	if (!s || !mv || !mvp || !in || !out || !idx || (n < 0) || (n > RM_MAX_PARTICLES) ||
		(vcap < 4 * n) || (icap < 6 * n))
	{
		return -1;
	}

	if (!(s->vw > 0) || !(s->vh > 0))
	{
		return 0;
	}

	for (i = 0; i < n; i++)
	{
		const rm_avert_t *p = &in[i];

		rm_point_xform(mvp, p->pos, clip);

		/* GL 1.4, section 2.12: a point outside the clip volume is discarded */
		if (!(clip[3] > 0) || !(fabs(clip[0]) <= clip[3]) || !(fabs(clip[1]) <= clip[3]) || !(fabs(clip[2]) <= clip[3]))
		{
			continue;
		}

		rm_point_xform(mv, p->pos, eye);
		e[0] = (float)eye[0];
		e[1] = (float)eye[1];
		e[2] = (float)eye[2];
		e[3] = (float)eye[3];
		size = rm_point_size(s, e);

		/* window coordinates, GL's bottom-left origin */
		xw = s->vx + (clip[0] / clip[3] + 1) * s->vw * 0.5;
		yw = s->vy + (clip[1] / clip[3] + 1) * s->vh * 0.5;

		if (s->smooth)
		{
			/* section 3.3.2: a disc about the exact centre; no pixel past r + 1/2 is covered */
			cx = xw;
			cy = yw;
			half = size * 0.5 + 0.5;
		}
		else if ((long)size & 1)
		{
			/* section 3.3.1: an odd width is centred on a pixel, an even one on a corner */
			cx = floor(xw) + 0.5;
			cy = floor(yw) + 0.5;
			half = size * 0.5;
		}
		else
		{
			cx = floor(xw + 0.5);
			cy = floor(yw + 0.5);
			half = size * 0.5;
		}

		for (c = 0; c < 4; c++)
		{
			rm_avert_t *q = &out[4 * k + c];
			double x = cx + corner[c][0] * half, y = cy + corner[c][1] * half;

			*q = *p;
			/* back to clip coordinates at the point's w: the same depth on every corner */
			q->pos[0] = (float)(((x - s->vx) * 2 / s->vw - 1) * clip[3]);
			q->pos[1] = (float)(((y - s->vy) * 2 / s->vh - 1) * clip[3]);
			q->pos[2] = (float)clip[2];
			q->pos[3] = (float)clip[3];
			q->uv[0] = (float)(corner[c][0] * half);
			q->uv[1] = (float)(corner[c][1] * half);
			q->pad[0] = size * 0.5f;
			q->pad[1] = s->smooth ? 1.0f : 0.0f;
		}

		idx[6 * k] = (unsigned short)(4 * k);
		idx[6 * k + 1] = (unsigned short)(4 * k + 1);
		idx[6 * k + 2] = (unsigned short)(4 * k + 2);
		idx[6 * k + 3] = (unsigned short)(4 * k);
		idx[6 * k + 4] = (unsigned short)(4 * k + 2);
		idx[6 * k + 5] = (unsigned short)(4 * k + 3);
		k++;
	}

	return k;
}

/*
 * from gl1_main.c, R_DrawParticles2 (gl1_pointparameters 0): the triangle
 * of one particle, the point itself and the point plus the view's up and
 * right vectors (1.5 long) scaled up with the distance along the view
 * direction, with gl1's arithmetic; its texture coordinates are
 * rm_particle_tex. 1, 0 when a vertex is not finite (not drawn).
 */
int
rm_particle_tri(const float *origin, const float *eye, const float *vpn, const float *vup, const float *vright,
		float (*vtx)[3])
{
	float up[3], right[3], scale;
	int i, j;

	for (i = 0; i < 3; i++)
	{
		up[i] = vup[i] * 1.5;
		right[i] = vright[i] * 1.5;
	}

	/* hack a scale up to keep particles from disapearing */
	scale = ( origin [ 0 ] - eye [ 0 ] ) * vpn [ 0 ] +
		( origin [ 1 ] - eye [ 1 ] ) * vpn [ 1 ] +
		( origin [ 2 ] - eye [ 2 ] ) * vpn [ 2 ];

	if ( scale < 20 )
	{
		scale = 1;
	}
	else
	{
		scale = 1 + scale * 0.004;
	}

	for (i = 0; i < 3; i++)
	{
		vtx[0][i] = origin[i];
		vtx[1][i] = origin [ i ] + up [ i ] * scale;
		vtx[2][i] = origin [ i ] + right [ i ] * scale;
	}

	for (i = 0; i < 3; i++)
	{
		for (j = 0; j < 3; j++)
		{
			if (!isfinite(vtx[i][j]))
			{
				return 0;
			}
		}
	}

	return 1;
}

/* from gl1_main.c, R_DrawParticles2: the texture coordinates of the three vertices of a particle */
void
rm_particle_tex(float (*tex)[2])
{
	tex[0][0] = 0.0625f;
	tex[0][1] = 0.0625f;
	tex[1][0] = 1.0625f;
	tex[1][1] = 0.0625f;
	tex[2][0] = 0.0625f;
	tex[2][1] = 1.0625f;
}

/* from gl1_misc.c: the particle texture's two tables, alpha in steps of 85 */
static const unsigned char rm_dot_texture[16][16] = {
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 1, 2, 3, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 1, 3, 3, 3, 3, 3, 3, 1, 0, 0, 0, 0, 0, 0, 0},
	{0, 2, 3, 3, 3, 3, 3, 3, 2, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 2, 3, 3, 3, 3, 3, 3, 2, 0, 0, 0, 0, 0, 0, 0},
	{0, 1, 3, 3, 3, 3, 3, 3, 1, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 1, 2, 3, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

static const unsigned char rm_square_texture[16][16] = {
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
	{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
};

/* from gl1_misc.c, R_InitParticleTexture: white, the table's alpha times 85, partData[y][x] from the table at [x][y] */
void
rm_particle_texture(int square, unsigned char (*data)[16][4])
{
	const unsigned char (*t)[16] = square ? rm_square_texture : rm_dot_texture;
	int x, y;

	for (x = 0; x < 16; x++)
	{
		for (y = 0; y < 16; y++)
		{
			data[y][x][0] = 255;
			data[y][x][1] = 255;
			data[y][x][2] = 255;
			data[y][x][3] = t[x][y] * 85;
		}
	}
}
