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
 * ref_metal's MD5 models from the load to the two readers of their
 * positions (TASK270 slice 2): rm_md5.c as it ships, with the pure parts,
 * the cache, the parser and rm_rt.c's room, over files made here. The
 * engine's filesystem, the images and the back end's vertex buffer are
 * stubs. What is held: the raster and the ray-traced scene get the same
 * bytes; an entity is an MD5 for both or an MD2 for both; a frame is
 * skinned once; and what is taken is given back. Run by
 * tests/check-ref-metal.sh.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_md5draw.h"
#include "../../src/client/refresh/metal/header/rm_md5.h"
#include "../../src/client/refresh/metal/header/rm_md5cache.h"

static int checks, failures;

#define CHECK(cond) \
	do { \
		checks++; \
		if (!(cond)) \
		{ \
			failures++; \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while (0)

/* ---- the stubs ---- */

refimport_t ri;
static cvar_t t_lerpmodels, t_md5, t_shadows, t_round;
cvar_t *r_lerpmodels = &t_lerpmodels, *gl_shadows = &t_shadows;

static char t_mesh[4 << 20], t_anim[1 << 20], t_line[2048];
static int t_nroom, t_ndrawn;   /* the lines on a ring without room, and of a first draw (FIX362) */
static int t_nroundroom, t_nunround;    /* of a view without room for the rounder models, and of a model without a rounder one */
static image_t t_image;
static int t_texnum = 7;

static int
t_load(const char *name, void **buf)
{
	const size_t n = strlen(name);
	const char *text = strstr(name, ".md5mesh") ? t_mesh : strstr(name, ".md5anim") ? t_anim :
		((n > 4) && !strcmp(name + n - 4, ".png")) ? "png" : NULL;

	if (!text)
	{
		return -1;
	}

	if (buf)
	{
		*buf = strdup(text);
	}

	return (int)strlen(text);
}

static void
t_free(void *buf)
{
	free(buf);
}

image_t *
R_FindImage(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;
	t_image.texnum = t_texnum;
	return &t_image;
}

void
R_Printf(int level, const char *msg, ...)
{
	va_list ap;

	(void)level;
	va_start(ap, msg);
	vsnprintf(t_line, sizeof(t_line), msg, ap);
	va_end(ap);
	t_nroom += strstr(t_line, "no room in the frame ring") != NULL;
	t_ndrawn += strstr(t_line, ": drawn from its MD5") != NULL;
	t_nroundroom += strstr(t_line, "r_md5_round: no room for four times the triangles") != NULL;
	t_nunround += strstr(t_line, ": drawn as its file has it: four times the triangles do not fit") != NULL;
}

/* shared.c's, for what this test does not call */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

/* the back end's buffer: the room is the shipped one */
static float t_verts[RM_RT_SKIN_BYTES / 16][4];
static rm_rt_room_t t_room;
static unsigned long t_frame;
static int t_no_room;
static long t_ntris, t_ni;   /* what the scene asked room for last, and what the raster drew last */

float
(*rmb_rt_skin_take(long nv, long ntris, long *ofs))[4]
{
	t_ntris = ntris;
	*ofs = t_no_room ? -1 : rm_rt_room(&t_room, t_frame, nv, ntris);
	return (*ofs < 0) ? NULL : &t_verts[*ofs / 16];
}

/* the frame ring, as rmb_encode.m holds and gives back its room: t_ring_open starts a frame's; t_skipped, a skipped one */
static mtl_ring_t t_ring;
static size_t t_held;
static int t_skipped;

static model_t t_mod;

/* rm_model.c's walk over the loaded models after another r_md5_round (TASK415) */
void
Mod_MD5Round(void)
{
	(void)RM_MD5_Rounded(&t_mod);
}

int
rmb_ring_open(void)
{
	return !t_skipped;
}

int
rmb_ring_hold(size_t n)
{
	return rmb_ring_open() && rm_ring_hold(&t_ring, &t_held, n, RMB_RING_KEEP);
}

void
rmb_ring_release(size_t n)
{
	rm_ring_release(&t_ring, &t_held, n);
}

static void
t_ring_open(size_t size, size_t used)
{
	t_ring.size = size;
	t_ring.used = used;
	t_held = 0;
}

/* ---- the files ---- */

#define T_RING 7        /* six around and the seam's copy of the first */

static int
t_put(char *buf, size_t size, int at, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf + at, size - (size_t)at, fmt, ap);
	va_end(ap);
	CHECK((n >= 0) && ((size_t)(at + n) < size));
	return at + n;
}

#define MESH(...) (at = t_put(t_mesh, sizeof(t_mesh), at, __VA_ARGS__))
#define ANIM(...) (at = t_put(t_anim, sizeof(t_anim), at, __VA_ARGS__))

/* frames frames of three joints, every component of each moving, and a frame unlike the one before it */
static void
t_anim_text(int frames)
{
	int at = 0, f, j;

	ANIM("MD5Version 10\ncommandline \"\"\nnumFrames %d\nnumJoints 3\nframeRate 10\nnumAnimatedComponents 18\n", frames);
	ANIM("hierarchy {\n\"root\" -1 63 0\n\"arm\" 0 63 6\n\"tip\" 1 63 12\n}\nbounds {\n");

	for (f = 0; f < frames; f++)
	{
		ANIM("( -50 -50 -50 ) ( 50 50 50 )\n");
	}

	ANIM("}\nbaseframe {\n( 0 0 0 ) ( 0 0 0 )\n( 0 0 10 ) ( 0 0 0 )\n( 0 0 10 ) ( 0 0 0 )\n}\n");

	for (f = 0; f < frames; f++)
	{
		ANIM("frame %d {\n", f);

		for (j = 0; j < 3; j++)
		{
			ANIM("%f %f %f %f %f %f\n", 0.7 * f + j, 1.1 * f - 2 * j, 10.0 * (j > 0) - 0.4 * f, 0.1 * ((f * 3 + j) % 5) - 0.2,
					0.08 * ((f + 2 * j) % 6), 0.15 * ((f * 2 + j) % 4) - 0.1);
		}

		ANIM("}\n");
	}
}

/*
 * A tube of five rings with a texture seam (one, two or three weights a
 * vertex), a second tube on the tip, and a sheet drawn from both sides:
 * 35, 14 and 8 vertices.
 */
static void
t_model_text(void)
{
	static const int rings[2] = { 5, 2 };
	int at = 0, m, r, k, w, n;

	MESH("MD5Version 10\ncommandline \"\"\nnumJoints 3\nnumMeshes 3\njoints {\n\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n"
			"\"arm\" 0 ( 0 0 10 ) ( 0 0 0 )\n\"tip\" 1 ( 0 0 20 ) ( 0 0 0 )\n}\n");

	for (m = 0; m < 2; m++)
	{
		MESH("mesh {\nshader \"a\"\nnumverts %d\n", rings[m] * T_RING);

		for (w = 0, r = 0; r < rings[m]; r++)
		{
			for (k = 0; k < T_RING; k++)
			{
				n = m ? 1 : 1 + r % 3;
				MESH("vert %d ( %f %f ) %d %d\n", r * T_RING + k, k / 6.0, r / 5.0, w, n);
				w += n;
			}
		}

		MESH("numtris %d\n", (rings[m] - 1) * 12);

		for (w = 0, r = 0; r < rings[m] - 1; r++)
		{
			for (k = 0; k < 6; k++)
			{
				const int a = r * T_RING + k;

				MESH("tri %d %d %d %d\n", w, a, a + T_RING, a + 1);
				MESH("tri %d %d %d %d\n", w + 1, a + 1, a + T_RING, a + T_RING + 1);
				w += 2;
			}
		}

		for (w = 0, r = 0; r < rings[m]; r++)
		{
			w += T_RING * (m ? 1 : 1 + r % 3);
		}

		MESH("numweights %d\n", w);

		for (w = 0, r = 0; r < rings[m]; r++)
		{
			for (k = 0; k < T_RING; k++)
			{
				const double a = (k % 6) * M_PI / 3;
				int i;

				n = m ? 1 : 1 + r % 3;

				for (i = 0; i < n; i++)
				{
					/* the weights of one vertex are on other joints, unequal, and meet in one place in the bind pose */
					const int j = m ? 2 : (r + i) % 3;
					const double b = (n == 1) ? 1 : (n == 2) ? (i ? 0.25 : 0.75) : (i ? 0.2 : 0.6);

					MESH("weight %d %d %f ( %f %f %f )\n", w++, j, b, 4 * cos(a), 3 * sin(a), 5.0 * r - 10 * j + 22 * m);
				}
			}
		}

		MESH("}\n");
	}

	/* the sheet: the same four points twice, wound the other way */
	MESH("mesh {\nshader \"b\"\nnumverts 8\n");

	for (k = 0; k < 8; k++)
	{
		MESH("vert %d ( %d %d ) %d 1\n", k, k & 1, (k >> 1) & 1, k);
	}

	MESH("numtris 4\ntri 0 0 1 2\ntri 1 1 3 2\ntri 2 4 6 5\ntri 3 5 6 7\nnumweights 8\n");

	for (k = 0; k < 8; k++)
	{
		MESH("weight %d 1 1 ( %d 0 %d )\n", k, 8 + 5 * (k & 1), 5 * ((k >> 1) & 1));
	}

	MESH("}\n");
	t_anim_text(120);   /* more than the MD2's six, so a count that is the animation's shows */
}

/* a model at every cap: 2 meshes of 8192 vertices, each with the same 16 weights, and 8192 triangles */
static void
t_big_text(int frames)
{
	int at = 0, m, k;

	MESH("MD5Version 10\ncommandline \"\"\nnumJoints 3\nnumMeshes 2\njoints {\n\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n"
			"\"arm\" 0 ( 0 0 10 ) ( 0 0 0 )\n\"tip\" 1 ( 0 0 20 ) ( 0 0 0 )\n}\n");

	for (m = 0; m < 2; m++)
	{
		MESH("mesh {\nshader \"a\"\nnumverts 8192\n");

		for (k = 0; k < 8192; k++)
		{
			MESH("vert %d ( 0 0 ) %d 16\n", k, (k * 5) % 1000);
		}

		MESH("numtris 8192\n");

		for (k = 0; k < 8192; k++)
		{
			MESH("tri %d %d %d %d\n", k, k, (k + 1) % 8192, (k + 2) % 8192);
		}

		MESH("numweights 1016\n");

		for (k = 0; k < 1016; k++)
		{
			MESH("weight %d %d 0.0625 ( %d %d %d )\n", k, k % 3, k % 37, k % 41, k % 43 + m);
		}

		MESH("}\n");
	}

	t_anim_text(frames);
}

/* a waving sheet of w by h squares, every vertex on one joint: (w + 1) (h + 1) vertices and 2 w h triangles */
static void
t_sheet_text(int w, int h, int frames)
{
	const int nv = (w + 1) * (h + 1);
	int at = 0, k;

	MESH("MD5Version 10\ncommandline \"\"\nnumJoints 3\nnumMeshes 1\njoints {\n\"root\" -1 ( 0 0 0 ) ( 0 0 0 )\n"
			"\"arm\" 0 ( 0 0 10 ) ( 0 0 0 )\n\"tip\" 1 ( 0 0 20 ) ( 0 0 0 )\n}\nmesh {\nshader \"a\"\nnumverts %d\n", nv);

	for (k = 0; k < nv; k++)
	{
		MESH("vert %d ( 0 0 ) %d 1\n", k, k);
	}

	MESH("numtris %d\n", 2 * w * h);

	for (k = 0; k < w * h; k++)
	{
		const int a = k / w * (w + 1) + k % w;

		MESH("tri %d %d %d %d\n", 2 * k, a, a + w + 1, a + 1);
		MESH("tri %d %d %d %d\n", 2 * k + 1, a + 1, a + w + 1, a + w + 2);
	}

	MESH("numweights %d\n", nv);

	for (k = 0; k < nv; k++)
	{
		MESH("weight %d 0 1 ( %d %d %f )\n", k, k % (w + 1), k / (w + 1), 2 * sin(k % (w + 1) * 0.5));
	}

	MESH("}\n");
	t_anim_text(frames);
}

/* ---- the model and the view ---- */

static struct
{
	dmdl_t h;
	char skin[2][MAX_SKINNAME];
	daliasframe_t frame;
} t_md2;

static entity_t t_ents[RM_MAX_ENTITIES];
static rm_avert_t t_out[RM_ALIAS_MAX_VERTS];
static unsigned short t_idx[RM_ALIAS_MAX_INDICES];
static rm_gb_avx_t t_avx[RM_ALIAS_MAX_VERTS];
static byte t_table[256];

static void
t_open(int frames)
{
	memset(&t_md2, 0, sizeof(t_md2));
	t_md2.h.num_frames = frames;
	t_md2.h.num_skins = 1;
	t_md2.h.ofs_skins = offsetof(__typeof__(t_md2), skin);
	/* every frame is the one of one point: another size than the MD5's, so no pose is moved (tests/unit/test_rm_md5load.c) */
	t_md2.h.num_xyz = 1;
	t_md2.h.ofs_frames = offsetof(__typeof__(t_md2), frame);
	t_md2.h.framesize = 0;
	strcpy(t_md2.skin[0], "models/test/skin.pcx");
	memset(&t_mod, 0, sizeof(t_mod));
	strcpy(t_mod.name, "models/test/tris.md2");
	t_mod.type = mod_alias;
	t_mod.extradata = &t_md2;
	t_mod.skins[0] = &t_image;
	RM_MD5_Load(&t_mod);

	if (!t_mod.md5)
	{
		printf("%s", t_line);
	}
}

static void
t_close(void)
{
	RM_MD5_Free(t_mod.md5);
	t_mod.md5 = NULL;
}

static int t_ring_kept;         /* the test sets the ring itself */

/* a view of the first n entities, each the model at rest until the test says otherwise */
static void
t_view(int n)
{
	refdef_t fd;

	memset(&fd, 0, sizeof(fd));
	fd.entities = t_ents;
	fd.num_entities = n;
	t_frame++;

	if (!t_ring_kept)
	{
		t_ring_open((size_t)1 << 30, 0);
	}

	RM_MD5_View(&fd);
}

static void
t_reset(void)
{
	int i;

	memset(t_ents, 0, sizeof(t_ents));

	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		t_ents[i].model = &t_mod;
	}
}

static void
t_entity(int i, int frame, int oldframe, float backlerp, float x, float yaw)
{
	entity_t *e = &t_ents[i];

	e->frame = frame;
	e->oldframe = oldframe;
	e->backlerp = backlerp;
	VectorSet(e->origin, x, 2 * x + 5, -x);
	VectorSet(e->oldorigin, x - 6, 2 * x + 8, 1 - x);
	VectorSet(e->angles, yaw / 3, yaw, 0);   /* no roll: gl1 turns the model and the move by it opposite ways */
}

/* the scene's step for entity i: 1 when its instance is the MD5's, at *v */
static int
t_scene(int i, const float (**v)[4], float *mins, float *maxs)
{
	const image_t *skin;
	const struct rm_md5_s *md5 = RM_MD5_Pick(&t_ents[i], &t_mod, &skin);
	rmb_rt_lerp_t l;

	VectorSet(mins, 0, 0, 0);
	VectorSet(maxs, 0, 0, 0);
	memset(&l, 0, sizeof(l));
	l.mid = 3;
	l.skin = -1;

	if (!md5 || !RM_MD5_Scene(&t_ents[i], md5, 9, &l, mins, maxs))
	{
		/* the instance is still the MD2's */
		CHECK((l.mid == 3) && (l.skin == -1) && (mins[0] == 0) && (maxs[0] == 0));
		return 0;
	}

	CHECK((l.mid == 9) && (l.skin >= 0) && (l.skin % 256 == 0));
	*v = (const float (*)[4])&t_verts[l.skin / 16];
	return 1;
}

/* the raster's step, as R_DrawAliasModel takes it: the vertex count of the MD5, 0 for the MD2 */
static long
t_raster(int i, int shell)
{
	static const float light[3] = { 1, 1, 1 };
	const entity_t *e = &t_ents[i];
	const image_t *skin;
	const struct rm_md5_s *md5 = RM_MD5_Pick(e, &t_mod, &skin);
	rm_md5_factors_t f;
	long nv, ni;

	if (!md5)
	{
		return 0;
	}

	CHECK(skin == &t_image);
	RM_MD5_Factors(e->flags, e->frame, e->oldframe, e->origin, e->oldorigin, e->angles, e->backlerp,
			t_md2.h.num_frames, &f);
	nv = RM_MD5_Emit(md5, &f, shell, 3, light, 0, t_table, t_table, 255, t_out, RM_ALIAS_MAX_VERTS, t_idx,
			RM_ALIAS_MAX_INDICES, &ni);
	CHECK((nv < 0) == (ni == 0));
	t_ni = ni;
	return (nv < 0) ? 0 : nv;
}

static int
t_same(const float (*v)[4], long nv)
{
	long i;

	for (i = 0; i < nv; i++)
	{
		if (memcmp(v[i], t_out[i].pos, 3 * sizeof(float)))
		{
			return 0;
		}
	}

	return nv > 0;
}

/* a count of the metal_stats line, by the word after it */
static long
t_stat(const char *word)
{
	const char *p;

	t_line[0] = '\0';
	RM_MD5_Stats(1);
	p = strstr(t_line, word);

	while (p && (p > t_line) && !((p[-1] >= '0') && (p[-1] <= '9')))
	{
		p--;
	}

	while (p && (p > t_line) && (p[-1] >= '0') && (p[-1] <= '9'))
	{
		p--;
	}

	return p ? atol(p) : -1;
}

/* ---- the tests ---- */

/* p of a frame from the parser's own functions, the meshes one after another, every vertex at its weights' sum */
static void
t_skin(int frame, float *pos)
{
	static float nrm[3 * 64];
	md5_model_t m;
	md5_anim_t a;
	md5_pose_t j[3];
	long at = 0;
	int i;

	CHECK(MD5_ParseMesh(t_mesh, strlen(t_mesh), &m, NULL) == MD5_OK);
	CHECK(MD5_ParseAnim(t_anim, strlen(t_anim), &a, NULL) == MD5_OK);
	CHECK(MD5_FrameJoints(&a, frame, j, 3, NULL) == MD5_OK);

	for (i = 0; i < m.num_meshes; i++)
	{
		CHECK(MD5_SkinMesh(&m, i, j, 3, pos + 3 * at, nrm, 64, NULL) == MD5_OK);
		at += m.meshes[i].num_verts;
	}

	MD5_FreeModel(&m);
	MD5_FreeAnim(&a);
}

/*
 * The raster and the scene get the same bytes, and they are the right
 * ones: in the world, the point of the old frame at the old origin and of
 * the new one at the new origin, lerped, under the entity's turn.
 */
static void
test_same_positions(void)
{
	static const struct { int frame, oldframe; float backlerp, x, yaw; int flags; } t[] = {
		{ 4, 1, 0.3f, 100, 75, 0 }, { 2, 5, 0.65f, -40, 200, 0 }, { 4, 1, 0.8f, 100, 75, 0 }, { 3, 3, 0.5f, 7, 10, 0 },
		{ 1, 4, 0, 20, 33, 0 }, { 1, 4, 1, 20, 33, 0 }, { 5, 0, 0.4f, 60, 120, RF_WEAPONMODEL },
		{ 99, 2, 0.4f, 60, 120, 0 }, { 2, -1, 0.4f, 60, 120, RF_TRANSLUCENT }, { 4, 99, 0.4f, 60, 120, RF_WEAPONMODEL }
	};
	const int n = (int)(sizeof(t) / sizeof(t[0]));
	const float (*v[16])[4];
	float mins[16][3], maxs[16][3];
	int i, k, c;

	t_model_text();
	t_open(6);
	CHECK(t_mod.md5 != NULL);
	t_reset();

	for (i = 0; i < n; i++)
	{
		t_entity(i, t[i].frame, t[i].oldframe, t[i].backlerp, t[i].x, t[i].yaw);
		t_ents[i].flags = t[i].flags;
	}

	t_view(n);

	/* the whole scene first, then the whole raster, as a frame runs */
	for (i = 0; i < n; i++)
	{
		CHECK(t_scene(i, &v[i], mins[i], maxs[i]));
	}

	for (i = 0; i < n; i++)
	{
		/* a frame the model does not have is 0; the view weapon then takes 0 for both, as gl1 does */
		const int fbad = t[i].frame > 5, obad = (t[i].oldframe < 0) || (t[i].oldframe > 5);
		const int both = (t[i].flags & RF_WEAPONMODEL) && (fbad || obad);
		const int f = (fbad || both) ? 0 : t[i].frame, of = (obad || both) ? 0 : t[i].oldframe;
		const entity_t *e = &t_ents[i];
		static float cur[3 * 64], old[3 * 64];
		float xf[12];

		CHECK(t_raster(i, 0) == 57);
		CHECK(t_same(v[i], 57));
		CHECK((t_ntris > 0) && (t_ni == 3 * t_ntris));
		t_skin(f, cur);
		t_skin(of, old);
		rm_rt_transform(e->origin, e->angles, 0, xf);

		for (k = 0; k < 57; k++)
		{
			const float *p = v[i][k];

			for (c = 0; c < 3; c++)
			{
				/* both sides of the lerp in the world; the box holds the point */
				const double turn = xf[c] * ((1 - t[i].backlerp) * cur[3 * k] + t[i].backlerp * old[3 * k]) +
					xf[3 + c] * ((1 - t[i].backlerp) * cur[3 * k + 1] + t[i].backlerp * old[3 * k + 1]) +
					xf[6 + c] * ((1 - t[i].backlerp) * cur[3 * k + 2] + t[i].backlerp * old[3 * k + 2]);
				const double want = turn + (1 - t[i].backlerp) * e->origin[c] + t[i].backlerp * e->oldorigin[c];
				const double got = xf[c] * p[0] + xf[3 + c] * p[1] + xf[6 + c] * p[2] + xf[9 + c];

				CHECK(fabs(got - want) < 1e-3);
				CHECK((p[c] >= mins[i][c]) && (p[c] <= maxs[i][c]));
			}
		}
	}

	/* entities of one model in other frames, or at another lerp, are not one another's */
	CHECK(memcmp(v[0], v[1], 57 * 16) && memcmp(v[0], v[2], 57 * 16) && memcmp(v[4], v[5], 57 * 16));
	/* six frames, whatever the entities, the passes and the lerps */
	CHECK(t_stat(" frames skinned") == 6);

	/* without r_lerpmodels both hold the new frame alone */
	t_lerpmodels.value = 0;
	t_view(n);
	CHECK(t_scene(0, &v[0], mins[0], maxs[0]) && t_raster(0, 0) && t_same(v[0], 57));
	t_skin(4, (float *)t_avx);

	for (k = 0; k < 3 * 57; k++)
	{
		CHECK(v[0][k / 3][k % 3] == ((const float *)t_avx)[k]);
	}

	t_lerpmodels.value = 1;
	t_close();
}

/* a shell is closed over the seam and the two tubes' copies, and open between the two sides of the sheet */
static void
test_shell(void)
{
	int r, k;

	t_open(6);
	t_reset();
	t_entity(0, 4, 1, 0.3f, 100, 75);
	t_view(1);
	CHECK(t_raster(0, 1) == 57);

	for (r = 0; r < 7; r++)
	{
		CHECK(!memcmp(t_out[r * T_RING].pos, t_out[r * T_RING + 6].pos, sizeof(t_out[0].pos)));
	}

	for (k = 0; k < 4; k++)
	{
		const float *a = t_out[49 + k].pos, *b = t_out[53 + k].pos;

		CHECK(fabsf(sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
			(a[2] - b[2]) * (a[2] - b[2])) - 8) < 1e-3f);
	}

	t_close();
}

/* an entity the scene cannot take is the MD2 for both, in that view alone; the others are not touched */
static void
test_refused(void)
{
	const float (*v)[4];
	const image_t *skin;
	const struct rm_md5_s *md5;
	rmb_rt_lerp_t l;
	float mins[3], maxs[3];

	t_open(6);
	t_reset();
	t_entity(0, 4, 1, 0.3f, 100, 75);
	t_entity(1, 4, 1, 0.3f, 100, 75);
	t_entity(2, 4, 1, 0.3f, 100, 75);
	(void)t_stat("md5");
	t_view(3);
	t_no_room = 1;
	CHECK(!t_scene(1, &v, mins, maxs));
	t_no_room = 0;
	CHECK(t_scene(0, &v, mins, maxs));
	/* the back end has no model for it */
	memset(&l, 0, sizeof(l));
	md5 = RM_MD5_Pick(&t_ents[2], &t_mod, &skin);
	CHECK(md5 && !RM_MD5_Scene(&t_ents[2], md5, 0, &l, mins, maxs));
	CHECK(t_raster(0, 0) == 57);
	CHECK((t_raster(1, 0) == 0) && (t_raster(1, 1) == 0) && (t_raster(2, 0) == 0));
	CHECK(t_stat(" refused and from the MD2") == 2);
	t_view(3);
	CHECK((t_raster(1, 0) == 57) && (t_raster(2, 0) == 57));

	/* a custom skin, an image that did not load: the MD2, for the scene too */
	t_ents[0].skin = &t_image;
	CHECK(!t_scene(0, &v, mins, maxs) && !t_raster(0, 0));
	t_ents[0].skin = NULL;
	t_image.texnum = 0;
	CHECK(!t_scene(0, &v, mins, maxs) && !t_raster(0, 0));
	t_image.texnum = t_texnum;
	CHECK(t_scene(0, &v, mins, maxs) && t_raster(0, 0));

	/* an entity of no list, and a view of none, are asked and answered */
	{
		const entity_t e = t_ents[0];

		CHECK(RM_MD5_Pick(&e, &t_mod, &skin) == t_mod.md5);
		RM_MD5_View(NULL);
		CHECK(RM_MD5_Pick(&t_ents[0], &t_mod, &skin) == t_mod.md5);
	}

	t_close();
}

/*
 * 128 entities of a model at every cap, each in frames of its own: the
 * view skins seven frames and no more, three entities are the MD5 for both
 * readers and the rest the MD2 for both. The next view takes more of them.
 */
static void
test_caps(void)
{
	const float (*v[RM_MAX_ENTITIES])[4];
	float mins[3], maxs[3];
	int view, i, scene, raster;

	t_big_text(256);
	t_open(256);
	CHECK(t_mod.md5 != NULL);
	t_reset();

	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		t_entity(i, 2 * i + 1, 2 * i, 0.25f, (float)i, 3.0f * i);
	}

	(void)t_stat("md5");

	for (view = 0; view < 3; view++)
	{
		t_view(RM_MAX_ENTITIES);

		for (scene = 0, i = 0; i < RM_MAX_ENTITIES; i++)
		{
			v[i] = NULL;
			scene += t_scene(i, &v[i], mins, maxs);
		}

		for (raster = 0, i = 0; i < RM_MAX_ENTITIES; i++)
		{
			const long nv = t_raster(i, 0);

			CHECK((nv != 0) == (v[i] != NULL));
			CHECK(!nv || t_same(v[i], nv));
			raster += nv != 0;
		}

		/* 3 new entities a view (a frame of a pair may be held from the view before) until the vertices' room ends it */
		CHECK((scene == raster) && (scene >= 3 * (view + 1)) && (scene <= 4 * (view + 1)));
		CHECK(t_stat(" frames skinned") <= 7);
	}

	/* one pair of frames for all: the room for vertices is the bound, 16 of them */
	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		t_entity(i, 1, 0, i / 128.0f, (float)i, 3.0f * i);
	}

	t_view(RM_MAX_ENTITIES);

	for (scene = 0, i = 0; i < RM_MAX_ENTITIES; i++)
	{
		scene += t_scene(i, &v[i], mins, maxs);
		CHECK((i < 16) == (scene == i + 1));
	}

	CHECK((t_raster(15, 0) == 16384) && (t_raster(16, 0) == 0));
	t_close();
}

/* bytes as the ring takes them */
static size_t
t_at(size_t n)
{
	return (n + 255) / 256 * 256;
}

/* a draw of the raster as rmb_draw_alias takes the ring for it, its G-buffer data first when extra: 1 when it fits */
static int
t_take(long nv, long ni, int extra)
{
	rm_region_t r;

	return (!extra || (mtl_ring_alloc(&t_ring, (size_t)nv * sizeof(rm_gb_avx_t)) >= 0)) && rm_alias_region(&t_ring, nv, ni, &r);
}

/*
 * The lines a pin scenario and a player read (FIX362): one for a model's
 * first draw from its MD5, none while it is the MD2; one for the first
 * entity of a map the ring has no room for, on either way to ask it.
 */
static void
test_lines(void)
{
	size_t model;
	int pass;

	t_model_text();
	t_open(6);
	t_reset();
	t_view(1);
	CHECK(t_raster(0, 0) == 57);
	model = t_at(57 * 48) + t_at((size_t)t_ni * 2) + t_at(57 * 32);
	t_ring_kept = 1;
	t_nroom = t_ndrawn = 0;

	/* the view's list, then an entity outside it (the menu's): a full ring says so once, and again after a map */
	for (pass = 0; pass < 2; pass++)
	{
		RM_MD5_Map();
		t_ring_open(model + RMB_RING_KEEP - 1, 0);
		t_view(pass ? 0 : 1);
		CHECK(!t_raster(0, 0) && (t_nroom == pass + 1));
		CHECK(strstr(t_line, t_ents[0].model->name) != NULL);
		t_view(pass ? 0 : 1);
		CHECK(!t_raster(0, 0) && (t_nroom == pass + 1));
	}

	/*
	 * A skipped frame holds nothing for want of a frame, not of room: no
	 * line and no count, and the map's one line is still there for the
	 * full ring after it, whose entities are the ones counted
	 */
	t_nroom = 0;

	for (pass = 0; pass < 2; pass++)
	{
		RM_MD5_Map();
		(void)t_stat("md5");
		t_skipped = 1;
		t_ring_open(model + RMB_RING_KEEP, 0);  /* it would have room */
		t_view(pass ? 0 : 1);
		CHECK(!t_raster(0, 0) && (t_nroom == pass));
		CHECK(t_stat(" entities drawn from the MD2 for want of room") <= 0);
		t_skipped = 0;
		t_ring_open(model + RMB_RING_KEEP - 1, 0);
		t_view(pass ? 0 : 1);
		CHECK(!t_raster(0, 0) && (t_nroom == pass + 1));
		CHECK(pass || (t_stat(" entities drawn from the MD2 for want of room") == 1));
	}

	RM_MD5_Map();
	t_ring_open(model + RMB_RING_KEEP, 0);
	t_view(1);
	CHECK((t_raster(0, 0) == 57) && (t_nroom == 2) && (t_ndrawn == 0));

	RM_MD5_Drawn(t_ents[0].model);
	CHECK((t_ndrawn == 1) && strstr(t_line, t_ents[0].model->name));
	RM_MD5_Drawn(t_ents[0].model);
	CHECK(t_ndrawn == 1);
	RM_MD5_Map();           /* another map with the model still loaded: not again */
	RM_MD5_Drawn(t_ents[0].model);
	CHECK(t_ndrawn == 1);
	t_ring_kept = 0;
	t_close();
}

/*
 * The frame ring's room (FIX357): asked before anything is skinned, for every
 * draw of the entity and of the shells around it, and kept for them, with
 * RMB_RING_KEEP left for the rest of the frame. Without it the entity, its
 * shells and its instance in the scene are the MD2.
 */
static void
test_ring(void)
{
	const float (*v)[4];
	const image_t *skin;
	float mins[3], maxs[3];
	size_t model, shadow;
	long ni;
	int i, pass;

	t_model_text();
	t_open(6);
	t_reset();
	t_view(1);
	CHECK(t_raster(0, 0) == 57);
	ni = t_ni;
	model = t_at(57 * 48) + t_at((size_t)ni * 2) + t_at(57 * 32);
	shadow = t_at(57 * 48) + t_at((size_t)ni * 2);
	t_ring_kept = 1;
	(void)t_stat("md5");

	/* at the limit and one byte over it, from an empty ring and from one in use, whose next region starts on 256 */
	for (pass = 0; pass < 4; pass++)
	{
		const size_t used = (pass & 2) ? 257 : 0, at = t_at(used);

		t_entity(0, pass + 1, pass + 1, 0, 100, 75);     /* a frame no view had */
		t_ring_open(at + model + RMB_RING_KEEP - (pass & 1), used);
		t_view(1);
		CHECK(t_scene(0, &v, mins, maxs) == !(pass & 1));
		CHECK((t_raster(0, 0) == 57) == !(pass & 1));
		CHECK(t_stat(" frames skinned") == !(pass & 1));       /* nothing is skinned without room */
	}

	/* the shadow is a draw of the entity; a translucent one, the weapon and RF_NOSHADOW have none */
	t_shadows.value = 1;

	for (pass = 0; pass < 8; pass++)
	{
		static const int flags[4] = { 0, RF_TRANSLUCENT, RF_WEAPONMODEL, RF_NOSHADOW };
		const size_t need = model + ((pass >> 1) ? 0 : shadow);

		t_ents[0].flags = flags[pass >> 1];
		t_ring_open(need + RMB_RING_KEEP - (pass & 1), 0);
		t_view(1);
		CHECK((t_raster(0, 0) == 57) == !(pass & 1));
	}

	t_shadows.value = 0;

	/* a model and the two shells around it, with one of another place: the three are one, whichever is asked first */
	t_entity(0, 4, 1, 0.3f, 100, 75);
	t_entity(1, 4, 1, 0.3f, 100, 75);
	t_entity(2, 4, 1, 0.3f, 100, 75);
	t_entity(3, 4, 1, 0.3f, 50, 75);
	t_ents[0].flags = 0;
	t_ents[1].flags = RF_TRANSLUCENT | RF_SHELL_RED;
	t_ents[2].flags = RF_TRANSLUCENT | RF_SHELL_BLUE;
	t_ents[3].flags = RF_TRANSLUCENT | RF_SHELL_BLUE;
	(void)t_stat("md5");

	for (pass = 0; pass < 2; pass++)
	{
		t_ring_open(3 * model + RMB_RING_KEEP - pass, 0);
		t_view(4);
		CHECK(t_scene(0, &v, mins, maxs) == !pass);
		CHECK((t_raster(0, 0) == 57) == !pass);
		CHECK((t_raster(1, 1) == 57) == !pass);
		CHECK((t_raster(2, 1) == 57) == !pass);
		CHECK((t_raster(3, 1) == 57) == pass);          /* what the three did not take is the fourth's */
		CHECK(t_stat(" entities drawn from the MD2 for want of room") == (pass ? 3 : 1));
	}

	/* a model the scene refuses takes its shells with it, and gives back what they held */
	t_ring_open(3 * model + RMB_RING_KEEP, 0);
	t_view(4);
	t_no_room = 1;
	CHECK(!t_scene(0, &v, mins, maxs) && (t_held == 0));
	t_no_room = 0;
	CHECK(!t_raster(0, 0) && !t_raster(1, 1) && !t_raster(2, 1) && (t_raster(3, 1) == 57));

	/* two models in one place are two entities */
	t_ents[1].flags = 0;
	t_ring_open(model + RMB_RING_KEEP, 0);
	t_view(2);
	CHECK(t_scene(0, &v, mins, maxs) && !t_scene(1, &v, mins, maxs));
	CHECK((t_raster(0, 0) == 57) && !t_raster(1, 0));
	/* and a shell around both is settled, and its room held, with the first */
	t_ring_open(3 * model + RMB_RING_KEEP, 0);
	t_view(3);
	CHECK(t_raster(0, 0) && t_raster(1, 0) && t_raster(2, 1) && (t_held == 3 * model));
	/* the second model's refusal leaves the shells of the first as they are, and what they hold with them */
	t_ents[3] = t_ents[2];
	t_ring_open(3 * model + RMB_RING_KEEP, 0);
	(void)t_stat("md5");
	t_view(4);
	CHECK(t_raster(0, 0) && !t_raster(1, 0) && t_raster(2, 1) && t_raster(3, 1) && (t_held == 3 * model));
	CHECK(t_stat(" entities drawn from the MD2 for want of room") == 1);

	for (i = 0; i < 4; i++)
	{
		RM_MD5_Release(&t_ents[i], 0);
	}

	CHECK(t_held == 0);

	/*
	 * Room for five of eight, with their shadows: the scene and the raster
	 * agree on each, and what was said yes to is there at the draw although
	 * the rest of the frame took all it was left. The shadows are drawn in a
	 * pass of their own, after it took that.
	 */
	t_reset();
	t_shadows.value = 1;

	for (i = 0; i < 8; i++)
	{
		t_entity(i, i % 6, 1, 0.3f, 100.0f + i, 75);
	}

	for (pass = 0; pass < 2; pass++)
	{
		t_ring_open(5 * (model + shadow) + RMB_RING_KEEP + 300, 100);
		t_view(8);

		for (i = 0; i < 8; i++)
		{
			CHECK(t_scene(i, &v, mins, maxs) == (i < 5));
		}

		while (mtl_ring_alloc(&t_ring, 1000) >= 0)
		{
		}

		for (i = 0; i < 8; i++)
		{
			CHECK((t_raster(i, 0) == 57) == (i < 5));

			if (i < 5)
			{
				CHECK(!t_take(57, ni, 1));
				RM_MD5_Release(&t_ents[i], 0);
				CHECK(t_take(57, ni, 1));
				RM_MD5_Release(&t_ents[i], 0);  /* once */
				CHECK(!t_take(57, ni, 1));
			}
		}

		for (i = 0; i < 5; i++)
		{
			CHECK(t_raster(i, 0) == 57);
			RM_MD5_Release(&t_ents[i], 1);
			CHECK(t_take(57, ni, 0));
		}

		CHECK(t_held == 0);
	}

	/* a refused entity's draw gives back nothing of what another one holds */
	t_ring_open(model + shadow + RMB_RING_KEEP, 0);
	t_view(2);
	CHECK(t_raster(0, 0) && !t_raster(1, 0));
	RM_MD5_Release(&t_ents[1], 0);
	RM_MD5_Release(&t_ents[1], 1);
	CHECK(t_held == model + shadow);

	/* a second view of one frame starts without what the first one held and did not draw */
	t_ring_open(model + shadow + RMB_RING_KEEP, 0);
	t_view(1);
	CHECK(t_raster(0, 0) == 57);
	t_view(2);
	CHECK((t_held == 0) && !!RM_MD5_Pick(&t_ents[1], &t_mod, &skin) && !RM_MD5_Pick(&t_ents[0], &t_mod, &skin));

	/* the view's end gives back what was held and not drawn, for the 2D drawing; a late give-back adds nothing */
	t_ring_open(2 * (model + shadow) + RMB_RING_KEEP, 0);
	t_view(2);
	CHECK(RM_MD5_Pick(&t_ents[0], &t_mod, &skin) && (t_held == model + shadow));
	RM_MD5_ViewEnd();
	CHECK((t_held == 0) && (t_ring.size == 2 * (model + shadow) + RMB_RING_KEEP));
	RM_MD5_Release(&t_ents[0], 0);
	RM_MD5_Release(&t_ents[0], 1);
	CHECK((t_held == 0) && (t_ring.size == 2 * (model + shadow) + RMB_RING_KEEP));

	/* an entity of no list is asked each time and holds nothing */
	{
		const entity_t e = t_ents[0];

		t_ring_open(model + shadow + RMB_RING_KEEP, 0);
		t_view(1);
		CHECK(RM_MD5_Pick(&e, &t_mod, &skin) && RM_MD5_Pick(&e, &t_mod, &skin) && (t_held == 0));
		t_ring.size--;
		CHECK(!RM_MD5_Pick(&e, &t_mod, &skin));
	}

	t_shadows.value = 0;
	t_ring_kept = 0;
	t_close();
}

/*
 * The first n entities, each in the scene as in the raster, of nv vertices
 * and nt triangles, and none is the MD2; what a draw holds goes back
 */
static void
t_all(int n, long nv, long nt)
{
	const float (*v[RM_MAX_ENTITIES])[4];
	float mins[3], maxs[3];
	int i;

	for (i = 0; i < n; i++)
	{
		CHECK(t_scene(i, &v[i], mins, maxs) && (t_ntris == nt));
	}

	for (i = 0; i < n; i++)
	{
		CHECK((t_raster(i, 0) == nv) && (t_ni == 3 * nt) && t_same(v[i], nv));
		RM_MD5_Release(&t_ents[i], 0);
		RM_MD5_Release(&t_ents[i], 1);
	}

	CHECK(t_held == 0);
	CHECK(t_stat(" entities drawn from the MD2 for want of room") <= 0);
}

/* the views without a model that end the wait of the rounder ones after a view without room */
static void
t_calm(void)
{
	int i;

	for (i = 0; i < RM_MD5_ROUND_VIEWS; i++)
	{
		t_view(0);
	}
}

/*
 * The rounder models (TASK415): four times the triangles for the scene and
 * the raster alike, in every model of a view or, for want of one byte of
 * the ring, in none. They are then as the file has them, never the MD2,
 * and a line says so once a map.
 */
static void
test_round_ring(void)
{
	const float (*v)[4];
	const image_t *skin;
	size_t file, model, shadow;
	float mins[3], maxs[3];
	long nv, nt;
	int i, pass, md5s;

	t_model_text();
	t_open(6);
	t_reset();
	t_view(1);
	CHECK(t_raster(0, 0) == 57);
	nt = t_ni / 3;
	file = t_at(57 * 48) + t_at((size_t)t_ni * 2) + t_at(57 * 32);

	/* the loaded model changes at the next view, and an entity of no list is as the file has it */
	t_round.value = 2;
	t_round.modified = true;
	t_view(1);
	nv = t_raster(0, 0);
	CHECK((nv > 57) && (t_ni == 12 * nt));
	{
		const entity_t e = t_ents[0];

		CHECK(RM_MD5_Pick(&e, &t_mod, &skin) == t_mod.md5);
	}
	model = t_at((size_t)nv * 48) + t_at((size_t)nt * 12 * 2) + t_at((size_t)nv * 32);
	shadow = t_at((size_t)nv * 48) + t_at((size_t)nt * 12 * 2);

	/* of seven, four have a shadow, the weapon and a translucent one have none, and a custom skin is the MD2 */
	t_shadows.value = 1;
	t_ring_kept = 1;

	for (i = 0; i < 7; i++)
	{
		t_entity(i, i % 6, (i + 2) % 6, 0.3f, 10.0f * i, 75);
	}

	t_ents[4].flags = RF_WEAPONMODEL;
	t_ents[5].flags = RF_TRANSLUCENT;
	t_ents[6].skin = &t_image;
	t_nroom = t_nroundroom = 0;
	(void)t_stat("md5");

	for (pass = 0; pass < 6; pass++)
	{
		const int less = pass & 1;

		if (pass == 4)
		{
			RM_MD5_Map();
		}

		t_calm();

		t_ring_open(300 + 212 + 6 * model + 4 * shadow + RMB_RING_KEEP - less, 300);
		t_view(7);
		CHECK((t_held == 6 * model + 4 * shadow) == !less);
		t_all(6, less ? 57 : nv, less ? nt : 4 * nt);
		CHECK(!t_scene(6, &v, mins, maxs) && !t_raster(6, 0));
		CHECK((t_nroom == 0) && (t_nroundroom == ((pass < 1) ? 0 : (pass < 5) ? 1 : 2)));
	}

	/* with less room than the file's models need it is as without r_md5_round: the MD2 for those that find none */
	t_shadows.value = 0;
	t_ring_open(4 * file + RMB_RING_KEEP, 0);
	t_view(6);

	for (md5s = 0, i = 0; i < 6; i++)
	{
		nv = t_raster(i, 0);
		CHECK((nv == 57) == (i < 4));
		md5s += nv != 0;
	}

	CHECK((md5s == 4) && (t_nroom == 1) && (t_nroundroom == 2));
	CHECK(t_stat(" entities drawn from the MD2 for want of room") == 2);

	/* a skipped frame, which has no ring, says nothing, and leaves the map's line for a full one */
	RM_MD5_Map();
	t_skipped = 1;
	t_view(6);
	CHECK(t_nroundroom == 2);
	t_skipped = 0;
	t_ring_open(6 * file + RMB_RING_KEEP, 0);
	t_view(6);
	CHECK(t_nroundroom == 3);

	/* and back */
	t_ring_kept = 0;
	t_round.value = 1;
	t_round.modified = true;
	t_view(6);
	CHECK((t_held == 0) && (t_nroundroom == 3));
	t_all(6, 57, nt);
	t_close();
}

/* 1 with the first n entities of a view rounder, 0 with all as the file has them (57 vertices) */
static int
t_isround(int n)
{
	int i, round = 0;

	t_view(n);

	for (i = 0; i < n; i++)
	{
		const long nv = t_raster(i, 0);

		CHECK(nv >= 57);
		round += nv > 57;
		RM_MD5_Release(&t_ents[i], 0);
		RM_MD5_Release(&t_ents[i], 1);
	}

	CHECK((round == 0) || (round == n));
	CHECK(t_held == 0);
	return round > 0;
}

/*
 * After a view without room the models stay as the file has them until
 * RM_MD5_ROUND_VIEWS views in a row needed seven eighths of the ring's
 * room or less; a skipped frame counts for nothing, and another map
 * starts afresh.
 */
static void
test_round_wait(void)
{
	const int n = 4;
	size_t need, low;
	long nv;
	int i, pass, changes, last;

	t_model_text();
	t_round.value = 2;
	t_open(6);
	t_reset();

	for (i = 0; i < n; i++)
	{
		t_entity(i, i % 6, (i + 2) % 6, 0.3f, 10.0f * i, 75);
	}

	RM_MD5_Map();
	t_view(1);
	nv = t_raster(0, 0);
	CHECK(nv > 57);
	need = n * (t_at((size_t)nv * 48) + t_at((size_t)t_ni * 2) + t_at((size_t)nv * 32));
	low = need + t_at(need / 7);
	t_ring_kept = 1;

	/* room for them and none by turns: one change, at the first view without, and none at the room's last byte after it */
	for (i = 0, changes = 0, last = 1; i < 200; i++)
	{
		const int less = i & 1;

		t_ring_open(need + RMB_RING_KEEP - less, 0);
		pass = t_isround(n);
		changes += pass != last;
		last = pass;
	}

	CHECK((changes == 1) && !last);

	for (i = 0; i < 100; i++)
	{
		t_ring_open(((i < 50) ? need : low - 1) + RMB_RING_KEEP, 0);
		CHECK(!t_isround(n));
	}

	/* enough beside them, but for skipped frames: the last of the wait's views is rounder, and those after it up to the room */
	for (i = 1; i <= RM_MD5_ROUND_VIEWS; i++)
	{
		t_ring_open(low + RMB_RING_KEEP, 0);
		CHECK(t_isround(n) == (i == RM_MD5_ROUND_VIEWS));

		if (i == 15)
		{
			t_skipped = 1;

			for (pass = 0; pass < 40; pass++)
			{
				t_view(n);
			}

			t_skipped = 0;
		}
	}

	t_skipped = 1;
	t_view(n);
	t_skipped = 0;
	t_ring_open(need + RMB_RING_KEEP, 0);
	CHECK(t_isround(n));

	/* another map */
	t_ring_open(need + RMB_RING_KEEP - 1, 0);
	CHECK(!t_isround(n));
	t_ring_open(need + RMB_RING_KEEP, 0);
	CHECK(!t_isround(n));
	RM_MD5_Map();
	CHECK(t_isround(n));

	t_ring_kept = 0;
	t_close();
	t_round.value = 1;
}

/*
 * The skinning of one view is a bound of its own: with room in the ring
 * for all, the most entities whose four frames it allows are rounder, and
 * with one more all are as the file has them.
 */
static void
test_round_work(void)
{
	md5_model_t in, out;
	unsigned long work;
	long nv, nt = 4l * 2 * 25 * 39;
	int i, n, low;

	t_sheet_text(25, 39, 256);
	CHECK(MD5_ParseMesh(t_mesh, strlen(t_mesh), &in, NULL) == MD5_OK);
	CHECK(rm_md5_round(&in, RM_ALIAS_MAX_VERTS, RM_ALIAS_MAX_INDICES, &out) == 1);
	work = rm_md5_work(&out);
	nv = out.meshes[0].num_verts;
	n = (int)(RM_MD5C_WORK / (4 * work));
	CHECK((n > 0) && (n < RM_MAX_ENTITIES) && (4 * RM_MAX_ENTITIES * rm_md5_work(&in) <= RM_MD5C_WORK));
	low = (int)(RM_MD5C_WORK / 8 * 7 / (4 * work));
	CHECK((low > 0) && (low < n));
	MD5_FreeModel(&in);
	MD5_FreeModel(&out);

	t_round.value = 2;
	t_open(256);
	t_reset();

	for (i = 0; i < RM_MAX_ENTITIES; i++)
	{
		t_entity(i, 2 * i + 1, 2 * i, 0.25f, (float)i, 3.0f * i);
	}

	RM_MD5_Map();
	t_nroundroom = 0;
	(void)t_stat("md5");
	t_view(n);
	t_all(n, nv, nt);
	CHECK(t_nroundroom == 0);
	t_view(n + 1);
	t_all(n + 1, 26 * 40, nt / 4);
	CHECK(t_nroundroom == 1);
	t_view(RM_MAX_ENTITIES);
	t_all(RM_MAX_ENTITIES, 26 * 40, nt / 4);
	CHECK(t_nroundroom == 1);

	/* and after it at seven eighths of the bound (test_round_wait) */
	for (i = 0; i < 2 * RM_MD5_ROUND_VIEWS; i++)
	{
		t_view(low + 1);
	}

	t_all(low + 1, 26 * 40, nt / 4);

	for (i = 1; i < RM_MD5_ROUND_VIEWS; i++)
	{
		t_view(low);
	}

	t_all(low, 26 * 40, nt / 4);
	t_view(low);
	t_all(low, nv, nt);
	t_view(n);
	t_all(n, nv, nt);
	t_close();
	t_round.value = 1;
}

/*
 * A model of more than a quarter of one draw's triangles has no rounder
 * one: it is drawn as its file has it. The largest of the detailed set has.
 */
static void
test_round_model(void)
{
	const long nt = 3258, nv = 3089 + 3 * nt;     /* the boss's, a new vertex on every side of every triangle at most */

	CHECK((4 * nt * 3 <= RM_ALIAS_MAX_INDICES) && (nv <= RM_ALIAS_MAX_VERTS));

	t_big_text(16);
	t_round.value = 2;
	t_nunround = 0;
	t_open(16);
	CHECK((t_mod.md5 != NULL) && (t_nunround == 1));
	t_reset();
	t_nroundroom = 0;
	t_view(1);
	t_all(1, 16384, 16384);
	CHECK((t_nroundroom == 0) && (t_nunround == 1));
	t_close();
	t_round.value = 1;
}

/*
 * The shipped ring holds the busiest view of demo1 with the rounder models
 * (RMB_RING_BYTES): 65 entities of 63622 triangles, as many vertices as
 * the worst of its models has for them (0.825 a triangle), a G-buffer and
 * a shadow each. One MB less does not.
 */
static void
test_round_view(void)
{
	const size_t n = 65, nt = 63622 / 65 + 1, nv = nt * 825 / 1000 + 1;
	const size_t need = n * (2 * t_at(nv * 48) + 2 * t_at(nt * 6) + t_at(nv * 32));

	CHECK(need + RMB_RING_KEEP <= RMB_RING_BYTES);
	CHECK(need + RMB_RING_KEEP > RMB_RING_BYTES - (1u << 20));
}

/* the G-buffer's data: the matched entity's positions, this frame's without a match or room, the normals lerped */
static void
test_extra(void)
{
	static const float o0[3] = { 10, 20, 30 }, o1[3] = { 16, 14, 33 }, a0[3] = { 5, 70, 0 };
	static rm_gb_avx_t one[64];
	const image_t *skin;
	rm_md5_factors_t p;
	const struct rm_md5_s *md5;
	long nv;
	int i, moved = 0, turned = 0;

	t_model_text();
	t_open(6);
	t_reset();
	t_entity(0, 4, 1, 0.3f, 100, 75);
	t_entity(1, 2, 5, 0.6f, 100, 75);
	VectorCopy(o0, t_ents[1].origin);
	VectorCopy(o1, t_ents[1].oldorigin);
	VectorCopy(a0, t_ents[1].angles);
	t_view(2);
	md5 = RM_MD5_Pick(&t_ents[0], &t_mod, &skin);
	RM_MD5_Factors(0, 2, 5, o0, o1, a0, 0.6f, 6, &p);

	/* entity 1 is where entity 0 was: what it draws is entity 0's previous positions */
	CHECK((nv = t_raster(0, 0)) == 57);
	CHECK(RM_MD5_Extra(md5, NULL, 0, 0.3f, nv, one) == 1);

	for (i = 0; i < nv; i++)
	{
		CHECK(!memcmp(one[i].prev, t_out[i].pos, sizeof(one[i].prev)));
	}

	/* the normals are this frame's, whatever the matched entity's frames */
	CHECK(RM_MD5_Extra(md5, &p, 0, 0.3f, nv, t_avx) == 1);

	for (i = 0; i < nv; i++)
	{
		CHECK(!memcmp(t_avx[i].normal, one[i].normal, sizeof(one[i].normal)));
	}

	CHECK(RM_MD5_Extra(md5, &p, 0, 0.8f, nv, t_avx) == 1);
	CHECK(t_raster(1, 0) == nv);

	for (i = 0; i < nv; i++)
	{
		const float *n = t_avx[i].normal;

		CHECK(!memcmp(t_avx[i].prev, t_out[i].pos, sizeof(t_avx[i].prev)));
		moved += memcmp(t_avx[i].prev, one[i].prev, sizeof(one[i].prev)) != 0;
		turned += memcmp(n, one[i].normal, sizeof(one[i].normal)) != 0;
		CHECK(fabsf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] - 1) < 1e-4f);
	}

	CHECK((moved == nv) && (turned > nv / 2));
	CHECK(RM_MD5_Extra(md5, &p, 0, 0.8f, nv + 1, t_avx) == 0);
	t_close();

	/* no room for the matched entity's frames: this frame's positions, and the normals still */
	t_big_text(16);
	t_open(16);
	t_reset();
	t_view(1);

	for (i = 0; i < 4; i++)
	{
		t_entity(0, 2 * i + 1, 2 * i, 0.5f, 1, 2);
		nv = t_raster(0, 0);
		CHECK((nv == 16384) == (i < 3));
	}

	t_entity(0, 1, 0, 0.5f, 1, 2);
	CHECK((nv = t_raster(0, 0)) == 16384);
	RM_MD5_Factors(0, 12, 11, o0, o1, a0, 0.6f, 16, &p);
	CHECK(RM_MD5_Extra(t_mod.md5, &p, 0, 0.5f, nv, t_avx) == 1);

	for (i = 0; i < nv; i++)
	{
		CHECK(!memcmp(t_avx[i].prev, t_out[i].pos, sizeof(t_avx[i].prev)) && (t_avx[i].normal[3] == 0));
	}

	t_close();
}

/* an entity that leaves and comes back, and a renderer that starts again */
static void
test_lives(void)
{
	const float (*v)[4];
	float first[57][4], mins[3], maxs[3];
	int i;

	t_model_text();
	t_open(6);
	t_reset();
	t_entity(0, 4, 1, 0.3f, 100, 75);
	(void)t_stat("md5");
	t_view(1);
	CHECK(t_scene(0, &v, mins, maxs));
	memcpy(first, v, sizeof(first));

	/* it is away for some views; its frames are still held, and it looks the same */
	for (i = 0; i < 10; i++)
	{
		t_view(0);
	}

	t_view(1);
	CHECK(t_scene(0, &v, mins, maxs) && !memcmp(first, v, 57 * 3 * sizeof(float)));
	CHECK(t_raster(0, 0) && t_same(v, 57));
	CHECK(t_stat(" frames skinned") == 2);
	/* the line starts again, and says nothing when nothing was asked */
	CHECK(t_stat("md5") == -1);

	/* the models freed and loaded again: the frames are skinned again, from the new one, and nothing more is held */
	for (i = 0; i < 3; i++)
	{
		t_close();
		CHECK(t_stat("md5") == -1);
		t_anim_text(6 + i);
		t_open(6);
		t_view(1);
		CHECK(t_scene(0, &v, mins, maxs) && !memcmp(first, v, 57 * 3 * sizeof(float)));
		CHECK(t_raster(0, 0) && t_same(v, 57));
		CHECK(t_stat(" frames skinned") == 2);
		t_view(1);
		CHECK(t_raster(0, 0));
		CHECK(t_stat(" of 16777216 bytes") == 2 * 57 * 24);
	}

	t_close();
}

int
main(void)
{
	int i;

	for (i = 0; i < 256; i++)
	{
		t_table[i] = (byte)i;
	}

	ri.FS_LoadFile = t_load;
	ri.FS_FreeFile = t_free;
	r_md5 = &t_md5;
	t_md5.value = 1;
	t_lerpmodels.value = 1;
	r_md5_round = &t_round;
	t_round.value = 1;

	test_same_positions();
	test_shell();
	test_refused();
	test_ring();
	test_lines();
	test_caps();
	test_extra();
	test_lives();
	test_round_ring();
	test_round_wait();
	test_round_work();
	test_round_model();
	test_round_view();

	printf("rm_md5_test: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
