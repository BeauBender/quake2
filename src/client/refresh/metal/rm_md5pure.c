/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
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
 * The pure part of ref_metal's MD5 models (TASK270): header/rm_md5.h.
 * The C library alone, so the unit suite links it as it ships.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "header/rm_md5.h"
#include "header/rm_md5files.h"

/* anorms.h's 162 light normals, as rm_pure.c holds them */
static const float rm_md5_anorms[][3] = {
#include "../constants/anorms.h"
};

#define RM_MD5_NUM_ANORMS ((int)(sizeof(rm_md5_anorms) / sizeof(rm_md5_anorms[0])))
#define RM_MD5_POWERSUIT_SCALE 4.0f     /* rmb.h's RM_POWERSUIT_SCALE */
#define RM_MD5_MAX_INDEXED 65535        /* the vertices a 16-bit index reaches */
#define RM_MD5_OPPOSITE 0.999f  /* two unit normals are opposite below minus this dot product: 2.6 degrees */
#define RM_MD5_SIDES_MAX 64     /* a point of more vertices is not looked at for a sheet: the look costs their square */
#define RM_MD5_CANCEL 1e-3      /* a point's normals cancel below this part of their summed lengths */
#define RM_MD5_NEAR 3.0f        /* units: a box's middle or half size this far off its MD2's is the same */
#define RM_MD5_PLACE_MAX (1l << 24)     /* the weights and triangles the load skins to place a model's frames */

/* the models that ship an md5scale */
static const char *const rm_md5_scales[] = {
	"models/monsters/blackwidow2/tris.md2",
	"models/monsters/boss3/rider/tris.md2",
	"models/monsters/brain/tris.md2",
	"models/monsters/flyer/tris.md2",
	"models/monsters/gunner/tris.md2",
	"models/monsters/infantry/tris.md2",
	"models/monsters/tank/tris.md2",
	"models/weapons/v_handgr/tris.md2",
	"models/weapons/v_tesla/tris.md2",
	NULL
};

/*
 * The skins the re-release's own MD2 of a model names otherwise than the
 * 1997 one at the same index. These two are the tank commander's: their
 * last parts alone are the ordinary tank's skins (FIX566).
 */
static const struct
{
	const char *skin, *now;
} rm_md5_renamed[] = {
	{ "models/monsters/tank/../ctank/skin.pcx", "models/monsters/tank/cskin.pcx" },
	{ "models/monsters/tank/../ctank/pain.pcx", "models/monsters/tank/cpain.pcx" },
	{ NULL, NULL }
};

const rm_md5_range_t rm_md5_ranges[] = {
	/* the first attack was animated anew, the old one kept as the third */
	{ "models/monsters/infantry/tris.md2", 207, 264, 184, 15, 217, "attak101", "attak115" },
	/* a frame before these is gone, and the last is there twice */
	{ "models/weapons/v_launch/tris.md2", 66, 66, 7, 11, 6, "pow01", "pow11" },
	{ "models/weapons/v_plaunch/tris.md2", 66, 66, 7, 11, 6, "pow01", "pow11" },
	{ NULL, 0, 0, 0, 0, 0, NULL, NULL }
};

const char *
rm_md5_why_text(rm_md5_why_t why)
{
	switch (why)
	{
		case RM_MD5_OK:
			return "drawn as MD5";
		case RM_MD5_NAME:
			return "not a <dir>/<base>.md2 name, or the MD5 names do not fit";
		case RM_MD5_NOMESH:
			return "no md5mesh";
		case RM_MD5_NOANIM:
			return "no md5anim";
		case RM_MD5_NODATA:
			return "an empty file";
		case RM_MD5_TOOBIG:
			return "a file over the MD5 parser's 16 MB";
		case RM_MD5_NOSCALE:
			return "no md5scale";
		case RM_MD5_PARSE:
			return "refused by the MD5 parser";
		case RM_MD5_EMPTY:
			return "no mesh";
		case RM_MD5_FRAMES:
			return "fewer MD5 frames than MD2 frames";
		case RM_MD5_FEW:
			return "fewer than three vertices";
		case RM_MD5_VERTS:
			return "more vertices than one alias draw holds";
		case RM_MD5_TRIS:
			return "more triangles than one alias draw holds";
		case RM_MD5_SKIN:
			return "no image for the first skin in the md5 directory";
		case RM_MD5_NOMEM:
			return "out of memory";
		case RM_MD5_OWN:
			return "not a model of the original game, and the MD5 is the re-release's for that one";
		case RM_MD5_PAINT:
			return "painted with a skin that is not the original game's, and the MD5 is the re-release's";
	}

	return "unknown";
}

void
rm_md5_clean(const char *name, char *out, size_t size)
{
	size_t n = 0;

	for (; *name && (n + 1 < size); name++)
	{
		const int start = !n || (out[n - 1] == '/');

		if (start && (name[0] == '.') && (name[1] == '/'))
		{
			name++;
		}
		else if (!start || (name[0] != '/'))
		{
			out[n++] = *name;
		}
	}

	if (size)
	{
		out[n] = '\0';
	}
}

/* the length of the directory part of name, its last '/' included (0 for none) */
static size_t
rm_md5_dirlen(const char *name)
{
	const char *slash = strrchr(name, '/');

	return slash ? (size_t)(slash - name) + 1 : 0;
}

/* dir (dirlen bytes of a name), "md5/", base (baselen bytes), tail into out; 1 when it fits */
static int
rm_md5_join(char *out, size_t size, const char *dir, size_t dirlen, const char *base, size_t baselen,
		const char *tail)
{
	size_t taillen = strlen(tail);

	if (!size || (dirlen > size) || (4 > size - dirlen) || (baselen > size - dirlen - 4) ||
		(taillen >= size - dirlen - 4 - baselen))
	{
		if (size)
		{
			out[0] = '\0';
		}

		return 0;
	}

	memcpy(out, dir, dirlen);
	memcpy(out + dirlen, "md5/", 4);
	memcpy(out + dirlen + 4, base, baselen);
	memcpy(out + dirlen + 4 + baselen, tail, taillen + 1);
	return 1;
}

int
rm_md5_paths(const char *md2, char *mesh, char *anim, char *scale, size_t size)
{
	size_t len = strlen(md2), dirlen = rm_md5_dirlen(md2);

	if (size)
	{
		mesh[0] = anim[0] = scale[0] = '\0';
	}

	/* "<dir><base>.md2" with a base of one byte or more */
	if ((len < 4) || strcasecmp(md2 + len - 4, ".md2") || (len - 4 <= dirlen))
	{
		return 0;
	}

	if (!rm_md5_join(mesh, size, md2, dirlen, md2 + dirlen, len - 4 - dirlen, ".md5mesh") ||
		!rm_md5_join(anim, size, md2, dirlen, md2 + dirlen, len - 4 - dirlen, ".md5anim") ||
		!rm_md5_join(scale, size, md2, dirlen, md2 + dirlen, len - 4 - dirlen, ".md5scale"))
	{
		mesh[0] = anim[0] = scale[0] = '\0';
		return 0;
	}

	return 1;
}

int
rm_md5_has_scale(const char *md2)
{
	int i;

	for (i = 0; rm_md5_scales[i]; i++)
	{
		if (!strcmp(rm_md5_scales[i], md2))
		{
			return 1;
		}
	}

	return 0;
}

unsigned long long
rm_md5_sum(unsigned long long sum, const void *data, long len)
{
	const unsigned char *p = data;
	long i;

	for (i = 0; i < len; i++)
	{
		sum = (sum ^ p[i]) * 0x100000001b3ull;
	}

	return sum;
}

int
rm_md5_listed(const rm_md5_file_t *list, const char *model, long size, unsigned long long sum)
{
	for (; list->model; list++)
	{
		if ((list->size == size) && (list->sum == sum) && !strcasecmp(list->model, model))
		{
			return 1;
		}
	}

	return 0;
}

rm_md5_why_t
rm_md5_file_why(long len, rm_md5_why_t none)
{
	if (len < 0)
	{
		return none;
	}

	if (!len)
	{
		return RM_MD5_NODATA;
	}

	return (len > MD5_MAX_FILE) ? RM_MD5_TOOBIG : RM_MD5_OK;
}

int
rm_md5_skin_path(const char *md2, const char *skin, const char *ext, char *out, size_t size)
{
	const char *base = skin, *p, *dot = NULL;
	size_t baselen;

	if (size)
	{
		out[0] = '\0';
	}

	for (p = skin; *p; p++)
	{
		if ((*p == '/') || (*p == '\\'))
		{
			base = p + 1;
		}
	}

	for (p = base; *p; p++)
	{
		const unsigned char c = (unsigned char)*p;

		if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) ||
			  (c == '_') || (c == '-') || (c == '.')))
		{
			return 0;
		}

		if (c == '.')
		{
			dot = p;
		}
	}

	baselen = dot ? (size_t)(dot - base) : strlen(base);

	if (!baselen || (base[0] == '.'))
	{
		return 0;
	}

	return rm_md5_join(out, size, md2, rm_md5_dirlen(md2), base, baselen, ext);
}

int
rm_md5_skin_file(const char *md2, const char *skin, int (*has)(const char *name), char *out, size_t size)
{
	static const char *const ext[] = { ".png", ".tga" };
	const char *names[2] = { NULL, skin };
	int i, k;

	for (i = 0; rm_md5_renamed[i].skin; i++)
	{
		if (!strcmp(rm_md5_renamed[i].skin, skin))
		{
			names[0] = rm_md5_renamed[i].now;
		}
	}

	for (i = 0; i < 2; i++)
	{
		for (k = 0; names[i] && (k < 2); k++)
		{
			if (rm_md5_skin_path(md2, names[i], ext[k], out, size) && has(out))
			{
				return 1;
			}
		}
	}

	if (size)
	{
		out[0] = '\0';
	}

	return 0;
}

int
rm_md5_glow_file(const char *image, int (*has)(const char *name), char *out, size_t size)
{
	static const char glow[] = "_glow";
	const char *ext[3] = { NULL, ".png", ".tga" };
	const char *dot = NULL, *p;
	size_t baselen, extlen;
	int k;

	for (p = image; *p; p++)
	{
		if ((*p == '/') || (*p == '\\'))
		{
			dot = NULL;
		}
		else if (*p == '.')
		{
			dot = p;
		}
	}

	/* the base is what stands before the last component's last dot, and is not empty */
	if (size)
	{
		out[0] = '\0';
	}

	if (!dot || (dot == image) || (dot[-1] == '/') || (dot[-1] == '\\'))
	{
		return 0;
	}

	ext[0] = dot;
	baselen = (size_t)(dot - image);

	for (k = 0; k < 3; k++)
	{
		if (k && !strcmp(ext[k], ext[0]))
		{
			continue;
		}

		extlen = strlen(ext[k]);

		if ((baselen >= size) || (sizeof(glow) - 1 >= size - baselen) || (extlen >= size - baselen - (sizeof(glow) - 1)))
		{
			continue;
		}

		memcpy(out, image, baselen);
		memcpy(out + baselen, glow, sizeof(glow) - 1);
		memcpy(out + baselen + sizeof(glow) - 1, ext[k], extlen + 1);

		if (has(out))
		{
			return 1;
		}

		out[0] = '\0';
	}

	return 0;
}

rm_glow_why_t
rm_md5_glow_why(int has_file, int loaded, int w, int h, int skin_w, int skin_h)
{
	if (!has_file)
	{
		return RM_GLOW_NOFILE;
	}

	if (!loaded)
	{
		return RM_GLOW_DAMAGED;
	}

	if ((w < 1) || (h < 1) || (w != skin_w) || (h != skin_h))
	{
		return RM_GLOW_SIZE;
	}

	return RM_GLOW_OK;
}

const char *
rm_md5_glow_why_text(rm_glow_why_t why)
{
	switch (why)
	{
		case RM_GLOW_OK:
			return "drawn";
		case RM_GLOW_NOFILE:
			return "no glow picture";
		case RM_GLOW_DAMAGED:
			return "the glow picture did not load";
		case RM_GLOW_SIZE:
			return "the glow picture is not the size of the skin";
	}

	return "unknown";
}

rm_md5_why_t
rm_md5_accept(const md5_model_t *model, const md5_anim_t *anim, int md2_frames, long vcap, long icap,
		long *nverts, long *nindices)
{
	long nv = 0, ni = 0;
	int i;

	if (model->num_meshes < 1)
	{
		return RM_MD5_EMPTY;
	}

	if (anim->num_frames < md2_frames)
	{
		return RM_MD5_FRAMES;
	}

	/* the parser holds each count to its cap (16 meshes of 8192 vertices and 16384 triangles): no overflow */
	for (i = 0; i < model->num_meshes; i++)
	{
		nv += model->meshes[i].num_verts;
		ni += 3l * model->meshes[i].num_tris;
	}

	if (nv < 3)
	{
		return RM_MD5_FEW;
	}

	if ((nv > vcap) || (nv > RM_MD5_MAX_INDEXED))
	{
		return RM_MD5_VERTS;
	}

	if (ni > icap)
	{
		return RM_MD5_TRIS;
	}

	*nverts = nv;
	*nindices = ni;
	return RM_MD5_OK;
}

/* whether range r is for this model and animation: its counts, and the names at its two ends */
static int
rm_md5_range_is(const rm_md5_range_t *r, const char *model, const char *names, size_t stride, int md2_frames,
		int md5_frames)
{
	return !strcmp(r->model, model) && (r->md2_frames == md2_frames) && (r->md5_frames == md5_frames) &&
		   !strncmp(names + (size_t)r->first * stride, r->first_name, 16) &&
		   !strncmp(names + (size_t)(r->first + r->count - 1) * stride, r->last_name, 16);
}

void
rm_md5_map(const rm_md5_range_t *ranges, const char *model, const char *names, size_t stride, int md2_frames,
		int md5_frames, rm_md5_at_t *at)
{
	int i;

	memset(at, 0, (size_t)md2_frames * sizeof(*at));

	for (i = 0; i < md2_frames; i++)
	{
		at[i].frame = i;
	}

	for (; ranges->model; ranges++)
	{
		if (rm_md5_range_is(ranges, model, names, stride, md2_frames, md5_frames))
		{
			for (i = 0; i < ranges->count; i++)
			{
				at[ranges->first + i].frame = ranges->to + i;
			}
		}
	}
}

int
rm_md5_place_ok(const md5_model_t *model, int frames)
{
	long work = 0;
	int i, k;

	/* the parser's caps: 16 meshes of 8192 vertices of 16 weights, and 2048 frames */
	for (i = 0; i < model->num_meshes; i++)
	{
		work += model->meshes[i].num_tris;

		for (k = 0; k < model->meshes[i].num_verts; k++)
		{
			work += model->meshes[i].verts[k].num_weights;
		}
	}

	return work <= RM_MD5_PLACE_MAX / (frames ? frames : 1);
}

/* the box of no vertices, and one more in it */
static void
rm_md5_box_add(rm_md5_box_t box, const float *p)
{
	int j;

	for (j = 0; j < 3; j++)
	{
		box[0][j] = p ? fminf(box[0][j], p[j]) : HUGE_VALF;
		box[1][j] = p ? fmaxf(box[1][j], p[j]) : -HUGE_VALF;
	}
}

void
rm_md5_box(long n, const float *pos, rm_md5_box_t box)
{
	long i;

	rm_md5_box_add(box, NULL);

	for (i = 0; i < n; i++)
	{
		rm_md5_box_add(box, &pos[3 * i]);
	}
}

void
rm_md5_md2_box(long n, const unsigned char *v, const float *scale, const float *translate, rm_md5_box_t box)
{
	long i;

	rm_md5_box_add(box, NULL);

	for (i = 0; i < n; i++, v += 4)
	{
		const float p[3] = { v[0] * scale[0] + translate[0], v[1] * scale[1] + translate[1],
			v[2] * scale[2] + translate[2] };

		rm_md5_box_add(box, p);
	}
}

static int
rm_md5_moved(const rm_md5_at_t *at)
{
	return at->fits && (at->shift[0] || at->shift[1] || at->shift[2]);
}

/* how far MD2 frame's box is from its MD5 frame's along axis j, middle to middle */
static float
rm_md5_off(const rm_md5_box_t md2, const rm_md5_box_t md5, int j)
{
	return ((md2[0][j] - md5[0][j]) + (md2[1][j] - md5[1][j])) / 2;
}

void
rm_md5_place(int n, const rm_md5_box_t *md2, const rm_md5_box_t *md5, rm_md5_at_t *at)
{
	int i, j;

	for (i = 0; i < n; i++)
	{
		float off[3], far = 0, size = 0;

		at[i].fits = 1;

		for (j = 0; j < 3; j++)
		{
			const float lo = md2[i][0][j] - md5[i][0][j], hi = md2[i][1][j] - md5[i][1][j];
			const float half = fabsf(hi - lo) / 2;

			off[j] = rm_md5_off(md2[i], md5[i], j);
			far = fmaxf(far, fabsf(off[j]));
			size = fmaxf(size, half);

			/* not so for a number that is none, nor past what an MD5's position may be (an MD2's scale is any float) */
			at[i].fits = at[i].fits && (half <= RM_MD5_NEAR) && (fabsf(off[j]) <= MD5_MAX_COORD);
		}

		for (j = 0; j < 3; j++)
		{
			at[i].shift[j] = (at[i].fits && (far >= 2 * size) && (fabsf(off[j]) > RM_MD5_NEAR)) ? off[j] : 0;
		}
	}

	/*
	 * A frame that was not moved along an axis, between two that were: a
	 * pose held while its box breathes about the limits above would jump
	 * back for a frame. It goes with them, at the mean of their shifts: on
	 * every axis when its box has another size, else on the axes where
	 * that brings it nearer to its MD2's place.
	 */
	for (i = 1; i < n - 1; i++)
	{
		if (!rm_md5_moved(&at[i - 1]) || !rm_md5_moved(&at[i + 1]))
		{
			continue;
		}

		for (j = 0; j < 3; j++)
		{
			const float a = at[i - 1].shift[j], b = at[i + 1].shift[j], mean = (a + b) / 2;
			const float off = rm_md5_off(md2[i], md5[i], j);

			if (!at[i].fits || (!at[i].shift[j] && a && b && (fabsf(off - mean) < fabsf(off))))
			{
				at[i].shift[j] = mean;
			}
		}
	}
}

unsigned long
rm_md5_work(const md5_model_t *model)
{
	unsigned long n = 0;
	int i, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		const md5_mesh_t *m = &model->meshes[i];

		n += (unsigned long)m->num_verts + (unsigned long)m->num_tris;

		for (k = 0; k < m->num_verts; k++)
		{
			n += (unsigned long)m->verts[k].num_weights;
		}
	}

	return n;
}

long
rm_md5_indices(const md5_model_t *model, unsigned short *idx, long icap)
{
	long first = 0, ni = 0;
	int i, t, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		const md5_mesh_t *m = &model->meshes[i];

		if ((long)m->num_tris * 3 > icap - ni)
		{
			return -1;
		}

		for (t = 0; t < m->num_tris; t++)
		{
			for (k = 0; k < 3; k++)
			{
				/* the parser holds each index below the mesh's vertex count */
				const long v = first + m->tris[t][k];

				if ((v < 0) || (v > RM_MD5_MAX_INDEXED))
				{
					return -1;
				}

				idx[ni++] = (unsigned short)v;
			}
		}

		first += m->num_verts;
	}

	return ni;
}

long
rm_md5_uvs(const md5_model_t *model, float (*uv)[2], long vcap)
{
	long nv = 0;
	int i, k;

	for (i = 0; i < model->num_meshes; i++)
	{
		const md5_mesh_t *m = &model->meshes[i];

		if (m->num_verts > vcap - nv)
		{
			return -1;
		}

		for (k = 0; k < m->num_verts; k++, nv++)
		{
			uv[nv][0] = m->verts[k].st[0];
			uv[nv][1] = m->verts[k].st[1];
		}
	}

	return nv;
}

/* a vertex and its weights, to sort the vertices of one point together */
typedef struct
{
	const md5_weight_t *w;
	int n, v;
} rm_md5_key_t;

/* two keys by their weights alone; the numbers are finite (the parser's word), and 0 equals -0 */
static int
rm_md5_weights_cmp(const rm_md5_key_t *a, const rm_md5_key_t *b)
{
	int i, k;

	if (a->n != b->n)
	{
		return (a->n > b->n) ? 1 : -1;
	}

	for (i = 0; i < a->n; i++)
	{
		const md5_weight_t *x = &a->w[i], *y = &b->w[i];

		if (x->joint != y->joint)
		{
			return (x->joint > y->joint) ? 1 : -1;
		}

		if (x->bias != y->bias)
		{
			return (x->bias > y->bias) ? 1 : -1;
		}

		for (k = 0; k < 3; k++)
		{
			if (x->pos[k] != y->pos[k])
			{
				return (x->pos[k] > y->pos[k]) ? 1 : -1;
			}
		}
	}

	return 0;
}

/* qsort's order: by the weights, the vertices of one point in their own order */
static int
rm_md5_key_cmp(const void *a, const void *b)
{
	const rm_md5_key_t *x = a, *y = b;
	const int c = rm_md5_weights_cmp(x, y);

	return c ? c : (x->v > y->v) - (x->v < y->v);
}

long
rm_md5_points(const md5_model_t *model, unsigned short *same, long vcap)
{
	rm_md5_key_t *keys;
	long nv = 0, points = 0, first = 0, i;
	int m, k;

	for (m = 0; m < model->num_meshes; m++)
	{
		nv += model->meshes[m].num_verts;
	}

	if ((nv > vcap) || (nv > RM_MD5_MAX_INDEXED))
	{
		return -1;
	}

	keys = malloc((size_t)(nv ? nv : 1) * sizeof(*keys));

	if (!keys)
	{
		return -1;
	}

	for (m = 0, i = 0; m < model->num_meshes; m++)
	{
		const md5_mesh_t *me = &model->meshes[m];

		for (k = 0; k < me->num_verts; k++, i++)
		{
			/* the parser holds each vertex's weights inside the mesh's */
			keys[i].w = &me->weights[me->verts[k].start_weight];
			keys[i].n = me->verts[k].num_weights;
			keys[i].v = (int)i;
		}
	}

	qsort(keys, (size_t)nv, sizeof(*keys), rm_md5_key_cmp);

	for (i = 0; i < nv; i++)
	{
		if (!i || rm_md5_weights_cmp(&keys[first], &keys[i]))
		{
			first = i;
		}
		else if (i == first + 1)
		{
			points++;
		}

		same[keys[i].v] = (unsigned short)keys[first].v;
	}

	free(keys);
	return points;
}

/* 1 when vertex v's normal is vertex a's, -1 when it is the opposite one, else 0 */
static int
rm_md5_side(const float *nrm, long a, long v)
{
	const float d = nrm[3 * a] * nrm[3 * v] + nrm[3 * a + 1] * nrm[3 * v + 1] + nrm[3 * a + 2] * nrm[3 * v + 2];

	return (d > RM_MD5_OPPOSITE) - (d < -RM_MD5_OPPOSITE);
}

/* whether the triangles at vertex a's point that face as a does and those that face the other way reach two points or
 * more in common, as a sheet's two sides do however each is cut; reach holds nv entries of scratch */
static int
rm_md5_sheet(long nv, const float *nrm, const unsigned short *idx, long nidx, const unsigned short *point, long a,
		unsigned short *reach)
{
	long i, both = 0;
	int k;

	memset(reach, 0, (size_t)nv * sizeof(*reach));

	for (i = 0; i + 2 < nidx; i += 3)
	{
		for (k = 0; k < 3; k++)
		{
			const int side = (point[idx[i + k]] == point[a]) ? rm_md5_side(nrm, a, idx[i + k]) : 0;

			if (side)
			{
				reach[point[idx[i + (k + 1) % 3]]] |= (side > 0) ? 1 : 2;
				reach[point[idx[i + (k + 2) % 3]]] |= (side > 0) ? 1 : 2;
			}
		}
	}

	for (i = 0; i < nv; i++)
	{
		both += reach[i] == 3;
	}

	return both >= 2;
}

long
rm_md5_sides(long nv, const float *nrm, const unsigned short *idx, long nidx, unsigned short *same)
{
	unsigned short *point = malloc((size_t)(nv ? nv : 1) * 3 * sizeof(*point)), *count;
	long a, v, split = 0;

	if (!point)
	{
		return -1;
	}

	/* the points as they came: a neighbour already split is still one point to both sides */
	memcpy(point, same, (size_t)nv * sizeof(*point));
	count = point + 2 * nv;
	memset(count, 0, (size_t)nv * sizeof(*count));

	for (v = 0; v < nv; v++)
	{
		count[same[v]]++;
	}

	for (a = 0; a < nv; a++)
	{
		const unsigned short p = same[a];
		long first[3] = { -1, -1, -1 };

		if (count[point[a]] > RM_MD5_SIDES_MAX)
		{
			continue;
		}

		for (v = a + 1; (v < nv) && ((same[v] != p) || (rm_md5_side(nrm, a, v) >= 0)); v++)
		{
		}

		if ((v >= nv) || !rm_md5_sheet(nv, nrm, idx, nidx, point, a, point + nv))
		{
			continue;
		}

		/* those that face the other way, neither way and as a does: a point each, named by its first vertex */
		for (v = p; v < nv; v++)
		{
			if (same[v] == p)
			{
				long *f = &first[rm_md5_side(nrm, a, v) + 1];

				*f = (*f < 0) ? v : *f;
				same[v] = (unsigned short)*f;
			}
		}

		split++;
	}

	free(point);
	return split;
}

void
rm_md5_point_normals(long nv, const float *pos, const unsigned short *idx, long nidx, const unsigned short *same,
		float (*sum)[4], float *nrm)
{
	long i;
	int k;

	memset(sum, 0, (size_t)nv * sizeof(*sum));

	/* MD5_SkinMesh's sum, (c - a) x (b - a) of each triangle, over the points; and those normals' lengths */
	for (i = 0; i + 2 < nidx; i += 3)
	{
		const float *a = pos + 3 * idx[i], *b = pos + 3 * idx[i + 1], *c = pos + 3 * idx[i + 2];
		const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		const float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		const float n[3] = { e2[1] * e1[2] - e2[2] * e1[1], e2[2] * e1[0] - e2[0] * e1[2],
			e2[0] * e1[1] - e2[1] * e1[0] };
		const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);

		for (k = 0; k < 3; k++)
		{
			float *s = sum[same[idx[i + k]]];

			s[0] += n[0];
			s[1] += n[1];
			s[2] += n[2];
			s[3] += len;
		}
	}

	/* a point's first vertex comes before its copies, so a copy finds it done */
	for (i = 0; i < nv; i++)
	{
		const float *s = sum[same[i]];
		const double x = s[0], y = s[1], z = s[2], len = sqrt(x * x + y * y + z * z);

		if (same[i] != i)
		{
			memcpy(&nrm[3 * i], &nrm[3 * same[i]], 3 * sizeof(float));
		}
		else if (isfinite(len) && (len > RM_MD5_CANCEL * s[3]))
		{
			nrm[3 * i] = (float)(x / len);
			nrm[3 * i + 1] = (float)(y / len);
			nrm[3 * i + 2] = (float)(z / len);
		}
	}
}

int
rm_md5_anorm(const float *n)
{
	float best;
	int i, b = 0;

	if (!isfinite(n[0]) || !isfinite(n[1]) || !isfinite(n[2]))
	{
		return 0;
	}

	best = n[0] * rm_md5_anorms[0][0] + n[1] * rm_md5_anorms[0][1] + n[2] * rm_md5_anorms[0][2];

	for (i = 1; i < RM_MD5_NUM_ANORMS; i++)
	{
		const float d = n[0] * rm_md5_anorms[i][0] + n[1] * rm_md5_anorms[i][1] + n[2] * rm_md5_anorms[i][2];

		if (d > best)
		{
			best = d;
			b = i;
		}
	}

	return b;
}

void
rm_md5_lerp(long n, const float *cur, const float *old, const float *curn, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4])
{
	long i;
	int k;

	for (i = 0; i < n; i++)
	{
		for (k = 0; k < 3; k++)
		{
			out[i][k] = move[k] + old[3 * i + k] * backv[k] + cur[3 * i + k] * frontv[k];

			if (shell)
			{
				out[i][k] += curn[3 * i + k] * RM_MD5_POWERSUIT_SCALE;
			}
		}
	}
}

void
rm_md5_normal_lerp(const float *n, const float *on, float backlerp, float *out)
{
	float len;
	int i;

	for (i = 0; i < 3; i++)
	{
		out[i] = n[i] * (1.0f - backlerp) + on[i] * backlerp;
	}

	len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);

	if (!(len > 1e-6f))
	{
		memcpy(out, n, 3 * sizeof(float));
		return;
	}

	for (i = 0; i < 3; i++)
	{
		out[i] /= len;
	}
}
