/*
 * The host test of r_burst (docs/runbook/TASK457.md): the fire and the smoke
 * that stand in for the model of an explosion. It runs the arithmetic the
 * shader runs (common/mtl_burst_math.h, shared with rm_burst.metal) and
 * the rules of rm_burstpure.c: which looks have the setting, which entity
 * is a burst, how old it is, where its ellipsoid stands and which faces of
 * its box are drawn. Built and run by tests/check-ref-metal.sh with the
 * system compiler, ASAN and UBSAN where they exist; no Metal, no SDL, no
 * game data (the frame names below are the names of the game's model, not
 * its data).
 *
 * What a player is promised, as far as arithmetic can hold it: the burst
 * never covers more of the picture than the game's own does at that age;
 * its outline is not its ellipsoid; nothing of it is at the ellipsoid's
 * rim or its box; it changes a little from one frame of 1/60 s to the
 * next and never at once; it cools, from the outside in; two bursts are
 * not the same; smoke in a dark room is dark.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_burst.h"
#include "mtl_shader_math.h"
#include "mtl_burst_math.h"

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

/* the game's own rule, written again from CL_AddExplosions (ex_poly): opaque for ten frames of 0.1 s, then (16 - frame) / 16 */
static float
game_alpha(float age)
{
	const int f = (int)floorf(age * 10.0f);

	if (age < 0.0f)
	{
		return 0.0f;
	}

	if (f < 10)
	{
		return 1.0f;
	}

	return (f < 16) ? (float)(16 - f) / 16.0f : 0.0f;
}

typedef struct
{
	float alpha;        /* what the ray covers of the picture behind it */
	float rgb[3];       /* what it adds, already times its cover */
	float heat;         /* the mean heat of what is seen */
} ray_t;

/*
 * A ray through a ball of radius R as rm_fragment_burst walks it: from
 * (-x, y, z) along x, y and z in the ball's radii, in a room of the given
 * light. The same functions in the same order, with the grain at a half.
 */
static ray_t
ray(float R, float y, float z, float age, float life, unsigned seed, float room)
{
	const float h2 = 1.0f - (y * y + z * z);
	const float left = mtl_burst_left(age, life);
	mtl_burst_rgb_t light;
	ray_t o;
	float t0, dt, trans = 1.0f, hs = 0.0f, ws = 0.0f;
	int i;

	memset(&o, 0, sizeof(o));
	light.r = light.g = light.b = room;

	if (!(h2 > 0.0f) || !(left > 0.0f))
	{
		return o;
	}

	t0 = -sqrtf(h2) * R;
	dt = -2.0f * t0 / (float)MTL_BURST_STEPS;

	for (i = 0; (i < MTL_BURST_STEPS) && (trans > 0.02f); i++)
	{
		const float x = t0 + ((float)i + 0.5f) * dt;
		const float r = sqrtf(x * x / (R * R) + y * y + z * z);
		mtl_burst_at_t at;
		mtl_burst_rgb_t c, s;
		float fire, cover;

		if (r >= 1.0f)
		{
			continue;
		}

		at = mtl_burst_at(x, y * R, z * R, x / R, y, z, age, life, 0.0f, seed);

		if (!(at.dens > 0.0f))
		{
			continue;
		}

		fire = mtl_burst_fire(at.heat);
		c = mtl_burst_emit(at.heat);
		s = mtl_burst_smoke(at.n, at.r, z, light, c, age);
		cover = mtl_burst_cover(at.dens, fire, dt, left);
		o.rgb[0] += trans * cover * mtl_burst_mix(s.r, c.r * mtl_burst_flash(age), fire);
		o.rgb[1] += trans * cover * mtl_burst_mix(s.g, c.g * mtl_burst_flash(age), fire);
		o.rgb[2] += trans * cover * mtl_burst_mix(s.b, c.b * mtl_burst_flash(age), fire);
		hs += trans * cover * at.heat;
		ws += trans * cover;
		trans *= 1.0f - cover;
	}

	o.alpha = (1.0f - trans) * mtl_burst_keep(1.0f - trans, left);
	o.heat = (ws > 0.0f) ? hs / ws : 0.0f;

	for (i = 0; i < 3; i++)
	{
		o.rgb[i] *= mtl_burst_keep(1.0f - trans, left);
	}

	return o;
}

/* the radius of a rocket's burst at an age, about as the game's frames have it times MTL_BURST_GROW */
static float
radius(float age)
{
	return 20.0f + 70.0f * mtl_clamp01(age);
}

/* which looks have the setting, and which values are on */
static void
test_setting(void)
{
	CHECK(rm_burst_on(1, 1.0f) == 1);
	CHECK(rm_burst_on(1, 2.0f) == 1);
	CHECK(rm_burst_on(1, 0.0f) == 0);
	CHECK(rm_burst_on(0, 1.0f) == 0);           /* Retro, and Stock with no ray-traced layer */
	CHECK(rm_burst_on(1, nanf("")) == 0);
	CHECK(rm_burst_on(0, 0.0f) == 0);
}

/* which entity is a burst */
static void
test_takes(void)
{
	const char *rocket = "models/objects/r_explode/tris.md2";

	CHECK(rm_burst_model(rocket));
	CHECK(rm_burst_model("models/objects/r_explode2/tris.md2"));
	CHECK(rm_burst_model(rocket) == RM_BURST_FIRE);
	CHECK(rm_burst_model("models/objects/explode/tris.md2") == RM_BURST_HIT);   /* TASK461: the ball of a bolt's hit */
	CHECK(!rm_burst_model("models/objects/explode/tris.md3"));
	CHECK(!rm_burst_model("models/objects/r_explode/tris.md5"));
	CHECK(!rm_burst_model(""));
	CHECK(!rm_burst_model(NULL));

	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT, 0, rocket, 1));
	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_TRANSLUCENT, 0, rocket, 1));   /* its last frames */
	CHECK(!rm_burst_takes(0, 0, rocket, 1));                                      /* a mod's use of the model, lit */
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT, 1, rocket, 1));                       /* a skin of its own */
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_WEAPONMODEL, 0, rocket, 1));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_DEPTHHACK, 0, rocket, 1));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_BEAM, 0, rocket, 1));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_SHELLS, 0, rocket, 1));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT, 0, "models/objects/rocket/tris.md2", 1));
	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT, 0, rocket, 1) == RM_BURST_FIRE);

	/* TASK461: a bolt's hit, lit by the room as the blaster's is and bright and blended as the addons' are; the game's own file alone */
	{
		static const char *hit = "models/objects/explode/tris.md2";

		CHECK(rm_burst_takes(0, 0, hit, 1) == RM_BURST_HIT);
		CHECK(rm_burst_takes(RM_RF_TRANSLUCENT, 0, hit, 1) == RM_BURST_HIT);
		CHECK(rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_TRANSLUCENT, 0, hit, 1) == RM_BURST_HIT);
		CHECK(!rm_burst_takes(0, 0, hit, 0));
		CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_TRANSLUCENT, 0, hit, 0));
		CHECK(!rm_burst_takes(0, 1, hit, 1));
		CHECK(!rm_burst_takes(RM_RF_WEAPONMODEL, 0, hit, 1));
		CHECK(!rm_burst_takes(RM_RF_DEPTHHACK, 0, hit, 1));
		CHECK(!rm_burst_takes(RM_RF_BEAM, 0, hit, 1));
		CHECK(!rm_burst_takes(RM_RF_SHELLS, 0, hit, 1));
	}
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT, 0, NULL, 1));

	/* a mod's own file under the game's name keeps its picture, in its opaque frames and its last ones */
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT, 0, rocket, 0));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_TRANSLUCENT, 0, rocket, 0));
	CHECK(!rm_burst_takes(RM_RF_FULLBRIGHT, 0, "models/objects/r_explode2/tris.md2", 0));
}

/* which file is the game's own: every row of the list, and nothing beside it */
static void
test_file(void)
{
	static const char *const models[2] = { "models/objects/r_explode/tris.md2", "models/objects/r_explode2/tris.md2" };
	const rm_burst_file_t *f;
	int m, rows = 0, has[2] = { 0, 0 };

	for (f = rm_burst_files; f->name; f++, rows++)
	{
		CHECK(rm_burst_model(f->name));
		CHECK(f->size > 0);
		CHECK(rm_burst_file(f->name, f->size, f->sum) == 1);
		CHECK(rm_burst_file(f->name, f->size + 1, f->sum) == 0);     /* a longer file of that sum */
		CHECK(rm_burst_file(f->name, f->size - 1, f->sum) == 0);
		CHECK(rm_burst_file(f->name, f->size, f->sum ^ 1ull) == 0);  /* the size, other bytes */
		CHECK(rm_burst_file(f->name, f->size, f->sum ^ 0x8000000000000000ull) == 0);
		CHECK(rm_burst_file(f->name, 0, 0) == 0);
		CHECK(rm_burst_file(f->name, -1, f->sum) == 0);
		CHECK(rm_burst_file("models/objects/rocket/tris.md2", f->size, f->sum) == 0);
		CHECK(rm_burst_file(NULL, f->size, f->sum) == 0);

		for (m = 0; m < 2; m++)
		{
			if (!strcmp(f->name, models[m]))
			{
				has[m]++;
			}
			else
			{
				/* the rocket's bytes under the barrel's name are no file of the game's, unless the list says so */
				const rm_burst_file_t *g;
				int listed = 0;

				for (g = rm_burst_files; g->name; g++)
				{
					listed |= !strcmp(g->name, models[m]) && (g->size == f->size) && (g->sum == f->sum);
				}

				CHECK(rm_burst_file(models[m], f->size, f->sum) == listed);
			}
		}
	}

	/* each of the two models has its file in the list, and the list is not long */
	CHECK(has[0] >= 1);
	CHECK(has[1] >= 1);
	CHECK((rows >= 2) && (rows <= 16));
	CHECK(rm_burst_file(models[0], 0, 0) == 0);
	CHECK(rm_burst_file("", 0, 0) == 0);
}

/* the order of a view's bursts: from far to near, whatever the list's order */
static void
test_order(void)
{
	float dist[RM_BURST_MAX + 1];
	int order[RM_BURST_MAX + 1], seen[RM_BURST_MAX], i, n;
	unsigned h = 0x1234567u;

	/* the reviewer's two: the near one first in the list, the far one is drawn first */
	dist[0] = 170.0f;
	dist[1] = 350.0f;
	CHECK(rm_burst_order(dist, 2, order) == 2);
	CHECK((order[0] == 1) && (order[1] == 0));

	/* and the other way around in the list: the same order in the picture */
	dist[0] = 350.0f;
	dist[1] = 170.0f;
	CHECK(rm_burst_order(dist, 2, order) == 2);
	CHECK((order[0] == 0) && (order[1] == 1));

	/* one burst, none, too many, no list */
	order[0] = 7;
	CHECK((rm_burst_order(dist, 1, order) == 1) && (order[0] == 0));
	CHECK(rm_burst_order(dist, 0, order) == 0);
	CHECK(rm_burst_order(dist, -1, order) == 0);
	CHECK(rm_burst_order(dist, RM_BURST_MAX + 1, order) == 0);
	CHECK(rm_burst_order(NULL, 2, order) == 0);
	CHECK(rm_burst_order(dist, 2, NULL) == 0);

	/* two at one distance keep the list's order, so a pair does not swap from frame to frame */
	dist[0] = 100.0f;
	dist[1] = 300.0f;
	dist[2] = 100.0f;
	dist[3] = 300.0f;
	CHECK(rm_burst_order(dist, 4, order) == 4);
	CHECK((order[0] == 1) && (order[1] == 3) && (order[2] == 0) && (order[3] == 2));

	/* a distance that is no number is drawn first, under every other */
	dist[0] = 50.0f;
	dist[1] = nanf("");
	dist[2] = 900.0f;
	CHECK(rm_burst_order(dist, 3, order) == 3);
	CHECK((order[0] == 1) && (order[1] == 2) && (order[2] == 0));
	dist[1] = INFINITY;
	CHECK((rm_burst_order(dist, 3, order) == 3) && (order[0] == 1) && (order[1] == 2) && (order[2] == 0));

	/* the most the list holds, in many orders: every place once, never a nearer one before a farther one */
	for (n = 2; n <= RM_BURST_MAX; n += (n < 8) ? 1 : 7)
	{
		int round;

		for (round = 0; round < 50; round++)
		{
			int ok = 1;

			for (i = 0; i < n; i++)
			{
				h = h * 1664525u + 1013904223u;
				dist[i] = (float)((h >> 8) % 977u);
				seen[i] = 0;
			}

			CHECK(rm_burst_order(dist, n, order) == n);

			for (i = 0; i < n; i++)
			{
				ok &= (order[i] >= 0) && (order[i] < n);

				if (ok)
				{
					seen[order[i]]++;
				}

				if (ok && (i > 0))
				{
					ok &= (dist[order[i - 1]] > dist[order[i]]) ||
						((dist[order[i - 1]] == dist[order[i]]) && (order[i - 1] < order[i]));
				}
			}

			for (i = 0; i < n; i++)
			{
				ok &= seen[i] == 1;
			}

			CHECK(ok);
		}
	}

	n = RM_BURST_MAX;

	for (i = 0; i < n; i++)
	{
		dist[i] = (float)i;   /* the list from near to far: wholly turned around */
	}

	CHECK(rm_burst_order(dist, n, order) == n);
	CHECK((order[0] == n - 1) && (order[n - 1] == 0));
}

/* a square pool's face at the height 0, from -100 to 100, with a fourth float each that the rule does not read */
static const float pool[4][4] = {
	{ -100.0f, -100.0f, 0.0f, 9.0f }, { 100.0f, -100.0f, 0.0f, 9.0f },
	{ 100.0f, 100.0f, 0.0f, 9.0f }, { -100.0f, 100.0f, 0.0f, 9.0f }
};

/* whether the way from the eye to a burst's middle goes through a see-through face, and what follows for its turn */
static void
test_crossed(void)
{
	const long st = (long)sizeof(pool[0]);
	float eye[3] = { 0.0f, -300.0f, 120.0f }, at[3], back[4][4], pane[4][3], tri[3][3], bad[4][4];
	int i, k;

	/* a burst above the water, before it from the eye: not through the face */
	at[0] = 0.0f;
	at[1] = 0.0f;
	at[2] = 30.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);

	/* one under the water: through it */
	at[2] = -30.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 1);

	/* and seen from below, the eye in the water: the burst above is behind the face, the one below is not */
	eye[2] = -120.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[2] = 30.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 1);
	eye[2] = 120.0f;

	/* the face's corners in the other order are the same face */
	for (i = 0; i < 4; i++)
	{
		memcpy(back[i], pool[3 - i], sizeof(back[i]));
	}

	at[2] = -30.0f;
	CHECK(rm_burst_crossed(eye, at, back, st, 4) == 1);
	at[2] = 30.0f;
	CHECK(rm_burst_crossed(eye, at, back, st, 4) == 0);

	/* under the plane but beside the pool: the way passes the plane outside the face, on each of its four sides */
	at[2] = -30.0f;
	at[0] = 400.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[0] = -400.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[0] = 0.0f;
	eye[1] = 0.0f;
	at[1] = 700.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[1] = -700.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	eye[1] = -300.0f;
	at[1] = 0.0f;

	/* the burst's middle in the face's plane, and the eye in it: neither is through it */
	at[2] = 0.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[2] = -30.0f;
	eye[2] = 0.0f;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	eye[2] = 120.0f;

	/* the way is the same way from either end */
	CHECK(rm_burst_crossed(at, eye, pool, st, 4) == 1);

	/* a pane of glass that stands upright, three floats a corner: a burst behind it, one before it, one beside it */
	for (i = 0; i < 4; i++)
	{
		pane[i][0] = (i == 1 || i == 2) ? 64.0f : -64.0f;
		pane[i][1] = 200.0f;
		pane[i][2] = (i >= 2) ? 96.0f : 0.0f;
	}

	eye[0] = 0.0f;
	eye[1] = 0.0f;
	eye[2] = 40.0f;
	at[0] = 10.0f;
	at[1] = 320.0f;
	at[2] = 50.0f;
	CHECK(rm_burst_crossed(eye, at, pane, 12, 4) == 1);
	at[1] = 150.0f;
	CHECK(rm_burst_crossed(eye, at, pane, 12, 4) == 0);
	at[1] = 320.0f;
	at[0] = 300.0f;
	CHECK(rm_burst_crossed(eye, at, pane, 12, 4) == 0);
	at[0] = 10.0f;
	at[2] = 400.0f;
	CHECK(rm_burst_crossed(eye, at, pane, 12, 4) == 0);

	/* a triangle: inside it and outside it past its slanted side */
	tri[0][0] = 0.0f;
	tri[0][1] = 0.0f;
	tri[0][2] = 0.0f;
	tri[1][0] = 100.0f;
	tri[1][1] = 0.0f;
	tri[1][2] = 0.0f;
	tri[2][0] = 0.0f;
	tri[2][1] = 100.0f;
	tri[2][2] = 0.0f;
	eye[0] = 20.0f;
	eye[1] = 20.0f;
	eye[2] = 50.0f;
	at[0] = 20.0f;
	at[1] = 20.0f;
	at[2] = -50.0f;
	CHECK(rm_burst_crossed(eye, at, tri, 12, 3) == 1);
	eye[0] = at[0] = 70.0f;
	eye[1] = at[1] = 70.0f;
	CHECK(rm_burst_crossed(eye, at, tri, 12, 3) == 0);

	/* what is no face: fewer than three corners, a stride too short for a corner, corners in one line, no list */
	eye[0] = at[0] = 20.0f;
	eye[1] = at[1] = 20.0f;
	CHECK(rm_burst_crossed(eye, at, tri, 12, 2) == 0);
	CHECK(rm_burst_crossed(eye, at, tri, 12, 0) == 0);
	CHECK(rm_burst_crossed(eye, at, tri, 12, -3) == 0);
	CHECK(rm_burst_crossed(eye, at, tri, 11, 3) == 0);
	CHECK(rm_burst_crossed(eye, at, NULL, 12, 3) == 0);
	CHECK(rm_burst_crossed(NULL, at, tri, 12, 3) == 0);
	CHECK(rm_burst_crossed(eye, NULL, tri, 12, 3) == 0);
	tri[2][0] = 200.0f;
	tri[2][1] = 0.0f;
	CHECK(rm_burst_crossed(eye, at, tri, 12, 3) == 0);

	/* a value that is no number, in the face or in the way */
	eye[0] = 0.0f;
	eye[1] = -300.0f;
	eye[2] = 120.0f;
	at[0] = 0.0f;
	at[1] = 0.0f;
	at[2] = -30.0f;

	for (i = 0; i < 4; i++)
	{
		for (k = 0; k < 3; k++)
		{
			memcpy(bad, pool, sizeof(bad));
			bad[i][k] = nanf("");
			CHECK(rm_burst_crossed(eye, at, bad, st, 4) == 0);
			bad[i][k] = INFINITY;
			CHECK(rm_burst_crossed(eye, at, bad, st, 4) == 0);
		}
	}

	at[2] = nanf("");
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	at[2] = -30.0f;
	eye[1] = INFINITY;
	CHECK(rm_burst_crossed(eye, at, pool, st, 4) == 0);
	eye[1] = -300.0f;

	/*
	 * A burst that falls through the water's face, its middle from 40 above to 40 below: it is before the face until
	 * its middle is under it and behind it from then on, and it changes once. Half in the water it is whole on one
	 * side: the rule goes by the middle.
	 */
	{
		int side, last = RM_BURST_BEFORE, changes = 0;

		for (i = 0; i <= 80; i++)
		{
			at[2] = 40.0f - (float)i;
			side = rm_burst_side(rm_burst_crossed(eye, at, pool, st, 4));
			CHECK(side == ((at[2] < 0.0f) ? RM_BURST_BEHIND : RM_BURST_BEFORE));
			changes += side != last;
			last = side;
		}

		CHECK(changes == 1);
	}

	/* the turn: behind a face with one or with several in the way, before them with none */
	CHECK(rm_burst_side(0) == RM_BURST_BEFORE);
	CHECK(rm_burst_side(1) == RM_BURST_BEHIND);
	CHECK(rm_burst_side(3) == RM_BURST_BEHIND);
	CHECK(rm_burst_side(-1) == RM_BURST_BEFORE);
	CHECK(RM_BURST_BEHIND != RM_BURST_BEFORE);
}

/* the run of frames a frame belongs to: the model's own three runs, by their names */
static void
test_run(void)
{
	enum { STRIDE = 40, N = 49 };
	static unsigned char names[N * STRIDE + 16];
	int i, index = -1, count = -1;

	memset(names, 0xee, sizeof(names));

	for (i = 0; i < N; i++)
	{
		char name[16];

		memset(name, 0, sizeof(name));

		if (i < 15)
		{
			snprintf(name, sizeof(name), "explode%d", i + 1);
		}
		else if (i < 30)
		{
			snprintf(name, sizeof(name), "explodb%d", i - 14);
		}
		else
		{
			snprintf(name, sizeof(name), "explodc%d", i - 29);
		}

		memcpy(names + i * STRIDE, name, 16);
	}

	CHECK(rm_burst_run(names, STRIDE, N, 0, &index, &count) && (index == 0) && (count == 15));
	CHECK(rm_burst_run(names, STRIDE, N, 14, &index, &count) && (index == 14) && (count == 15));
	CHECK(rm_burst_run(names, STRIDE, N, 15, &index, &count) && (index == 0) && (count == 15));
	CHECK(rm_burst_run(names, STRIDE, N, 22, &index, &count) && (index == 7) && (count == 15));
	CHECK(rm_burst_run(names, STRIDE, N, 30, &index, &count) && (index == 0) && (count == 19));
	CHECK(rm_burst_run(names, STRIDE, N, 48, &index, &count) && (index == 18) && (count == 19));

	/* outside the model, and a table that cannot hold a name */
	CHECK(!rm_burst_run(names, STRIDE, N, -1, &index, &count));
	CHECK(!rm_burst_run(names, STRIDE, N, N, &index, &count));
	CHECK(!rm_burst_run(names, 15, N, 3, &index, &count));
	CHECK(!rm_burst_run(NULL, STRIDE, N, 3, &index, &count));
	CHECK(!rm_burst_run(names, STRIDE, 0, 0, &index, &count));

	/* a frame alone in its run has no age to read: the model is drawn as it is */
	memcpy(names + 20 * STRIDE, "other\0\0\0\0\0\0\0\0\0\0\0", 16);
	CHECK(!rm_burst_run(names, STRIDE, N, 20, &index, &count));
	CHECK(rm_burst_run(names, STRIDE, N, 19, &index, &count) && (index == 4) && (count == 5));

	/* a name of 16 bytes with no end, and one that is digits alone */
	memset(names + 20 * STRIDE, 'x', 16);
	memset(names + 21 * STRIDE, 'x', 16);
	CHECK(rm_burst_run(names, STRIDE, N, 20, &index, &count) && (index == 0) && (count == 2));
	memcpy(names + 20 * STRIDE, "12\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16);
	memcpy(names + 21 * STRIDE, "13\0\0\0\0\0\0\0\0\0\0\0\0\0\0", 16);
	CHECK(!rm_burst_run(names, STRIDE, N, 20, &index, &count));
}

/* where the ellipsoid stands, and what is refused */
static void
test_shape(void)
{
	static const float axis[3][3] = { { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } };     /* a yaw of 90 */
	static const float origin[3] = { 100, 200, 300 };
	const float scale[3] = { 0.2f, 0.2f, 0.4f }, translate[3] = { -25.5f, -25.5f, 0.0f };
	const float oldscale[3] = { 0.1f, 0.1f, 0.2f }, oldtranslate[3] = { -12.75f, -12.75f, 0.0f };
	float big[3] = { 0.2f, 9.0f, 0.4f }, bad[3] = { 0.2f, 0.2f, 0.4f }, far_[3] = { -25.5f, -25.5f, 2000.0f };
	rm_burst_t b;

	memset(&b, 0, sizeof(b));
	CHECK(rm_burst_shape(scale, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	CHECK(fabsf(b.half[0] - (25.5f * MTL_BURST_GROW + 2.0f)) < 1e-3f);
	CHECK(fabsf(b.half[2] - (51.0f * MTL_BURST_GROW + 2.0f)) < 1e-3f);
	CHECK((fabsf(b.centre[0] - 100.0f) < 1e-3f) && (fabsf(b.centre[1] - 200.0f) < 1e-3f));
	CHECK(fabsf(b.centre[2] - 351.0f) < 1e-3f);                    /* the middle of the box, above the origin */
	CHECK((fabsf(b.age - 0.3f) < 1e-5f) && (fabsf(b.life - 1.5f) < 1e-5f));

	/* between two frames: the box between the two boxes, so nothing jumps at a frame's end */
	CHECK(rm_burst_shape(scale, translate, oldscale, oldtranslate, 0.5f, origin, axis, 2.5f, 15.0f, &b));
	CHECK(fabsf(b.half[0] - (19.125f * MTL_BURST_GROW + 2.0f)) < 1e-3f);
	CHECK(fabsf(b.centre[2] - 338.25f) < 1e-3f);
	CHECK(rm_burst_shape(scale, translate, oldscale, oldtranslate, 1.0f, origin, axis, 2.0f, 15.0f, &b));
	CHECK(fabsf(b.half[2] - (25.5f * MTL_BURST_GROW + 2.0f)) < 1e-3f);

	/* a middle away from the origin turns with the model */
	{
		const float off[3] = { 10.0f, -25.5f, 0.0f };

		CHECK(rm_burst_shape(scale, off, scale, off, 0.0f, origin, axis, 0.0f, 15.0f, &b));
		CHECK((fabsf(b.centre[0] - 100.0f) < 1e-3f) && (fabsf(b.centre[1] - 235.5f) < 1e-3f));
	}

	/* a box no burst of the game's has, a value that is no number, a life of nothing */
	CHECK(!rm_burst_shape(big, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	CHECK(!rm_burst_shape(scale, translate, big, oldtranslate, 1.0f, origin, axis, 3.0f, 15.0f, &b));

	/* a box that large around the origin itself: its size alone refuses it, and one a little under the limit is taken */
	{
		const float mid[3] = { -25.5f, -1147.5f, 0.0f }, under[3] = { 0.2f, 8.0f, 0.4f }, umid[3] = { -25.5f, -1020.0f, 0.0f };

		CHECK(!rm_burst_shape(big, mid, big, mid, 0.0f, origin, axis, 3.0f, 15.0f, &b));
		CHECK(rm_burst_shape(under, umid, under, umid, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	}
	CHECK(!rm_burst_shape(scale, far_, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	bad[1] = nanf("");
	CHECK(!rm_burst_shape(bad, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	bad[1] = INFINITY;
	CHECK(!rm_burst_shape(bad, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	bad[1] = -0.2f;
	CHECK(!rm_burst_shape(bad, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));
	CHECK(!rm_burst_shape(scale, translate, oldscale, oldtranslate, nanf(""), origin, axis, 3.0f, 15.0f, &b));
	CHECK(!rm_burst_shape(scale, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 0.0f, &b));
	CHECK(!rm_burst_shape(scale, translate, oldscale, oldtranslate, 0.0f, origin, axis, nanf(""), 15.0f, &b));
	CHECK(!rm_burst_shape(NULL, translate, oldscale, oldtranslate, 0.0f, origin, axis, 3.0f, 15.0f, &b));

	/* a flat frame still has a ball to draw */
	{
		const float flat[3] = { 0.0f, 0.0f, 0.0f };

		CHECK(rm_burst_shape(flat, translate, flat, translate, 0.0f, origin, axis, 0.0f, 15.0f, &b));
		CHECK((b.half[0] >= 2.0f) && (b.half[1] >= 2.0f) && (b.half[2] >= 2.0f));
	}
}

/* two bursts are two numbers; one burst keeps its own */
static void
test_seed(void)
{
	const float a[3] = { 100, 200, 300 }, b[3] = { 100, 200, 301 }, c[3] = { 101, 200, 300 }, d[3] = { 100, 201, 300 };

	CHECK(rm_burst_seed(a, 30.0f) == rm_burst_seed(a, 30.0f));
	CHECK(rm_burst_seed(a, 30.0f) != rm_burst_seed(b, 30.0f));
	CHECK(rm_burst_seed(a, 30.0f) != rm_burst_seed(c, 30.0f));
	CHECK(rm_burst_seed(a, 30.0f) != rm_burst_seed(d, 30.0f));
	CHECK(rm_burst_seed(a, 30.0f) != rm_burst_seed(a, 31.0f));     /* two at one place, as a barrel and a grenade */
	CHECK(rm_burst_seed(b, 30.0f) != rm_burst_seed(c, 30.0f));
}

/* how many of the drawn faces a ray from the eye along dir goes through */
static int
faces_hit(const rm_avert_t *v, int nv, const float *eye, const float *dir)
{
	int f, k, n = 0;

	for (f = 0; f + 3 < nv; f += 4)
	{
		float e1[3], e2[3], nrm[3], w[3], denom, t, a, b2;

		for (k = 0; k < 3; k++)
		{
			e1[k] = v[f + 1].pos[k] - v[f].pos[k];
			e2[k] = v[f + 3].pos[k] - v[f].pos[k];
		}

		nrm[0] = e1[1] * e2[2] - e1[2] * e2[1];
		nrm[1] = e1[2] * e2[0] - e1[0] * e2[2];
		nrm[2] = e1[0] * e2[1] - e1[1] * e2[0];
		denom = nrm[0] * dir[0] + nrm[1] * dir[1] + nrm[2] * dir[2];

		if (fabsf(denom) < 1e-9f)
		{
			continue;
		}

		t = (nrm[0] * (v[f].pos[0] - eye[0]) + nrm[1] * (v[f].pos[1] - eye[1]) + nrm[2] * (v[f].pos[2] - eye[2])) / denom;

		if (!(t > 0.0f))
		{
			continue;
		}

		for (k = 0; k < 3; k++)
		{
			w[k] = eye[k] + dir[k] * t - v[f].pos[k];
		}

		a = (w[0] * e1[0] + w[1] * e1[1] + w[2] * e1[2]) / (e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
		b2 = (w[0] * e2[0] + w[1] * e2[1] + w[2] * e2[2]) / (e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2]);

		if ((a >= 0.0f) && (a <= 1.0f) && (b2 >= 0.0f) && (b2 <= 1.0f))
		{
			n++;
		}
	}

	return n;
}

/* the faces that are drawn: each pixel of the box once, from outside and from inside, and what the shader reads */
static void
test_box(void)
{
	static const float eyes[5][3] = {
		{ 400, 50, 20 },       /* outside, past two of its sides */
		{ 80, 60, 0 },         /* outside, straight at one side */
		{ 5, -3, 8 },          /* inside */
		{ 0, 0, 0 },           /* in the middle */
		{ -30, 300, -500 }     /* outside, past three of them, from below */
	};
	static const int want[5] = { 4, 5, 6, 6, 3 };
	rm_burst_t b;
	rm_avert_t v[RM_BURST_VERTS];
	unsigned short idx[RM_BURST_INDICES];
	unsigned rnd = 12345u;
	int e, i, k, nv, ni;

	memset(&b, 0, sizeof(b));
	b.axis[0][0] = 0.8f;
	b.axis[0][1] = 0.6f;
	b.axis[1][0] = -0.6f;
	b.axis[1][1] = 0.8f;
	b.axis[2][2] = 1.0f;
	b.half[0] = 40.0f;
	b.half[1] = 50.0f;
	b.half[2] = 70.0f;
	b.age = 0.4f;
	b.life = 1.5f;
	b.seed = 99u;

	for (e = 0; e < 5; e++)
	{
		int once = 1, inside_hit = 1;

		ni = -1;
		nv = rm_burst_box(&b, eyes[e], v, idx, &ni);
		CHECK(nv == want[e] * 4);
		CHECK(ni == want[e] * 6);

		for (i = 0; i < ni; i++)
		{
			CHECK(idx[i] < nv);
		}

		for (i = 0; i < nv; i++)
		{
			for (k = 0; k < 3; k++)
			{
				/* what the shader takes for the ray: the corner's place from the middle */
				CHECK(fabsf(v[i].color[k] - (v[i].pos[k] - b.centre[k])) < 1e-3f);
			}

			CHECK(v[i].pos[3] == 1.0f);
		}

		/* rays towards places in and around the box: through the box is through one drawn face, past it through none */
		for (i = 0; i < 4000; i++)
		{
			float to[3], dir[3], o[3], d[3], tmin = -1e30f, tmax = 1e30f;
			int hit, through = 1;

			for (k = 0; k < 3; k++)
			{
				rnd = rnd * 1664525u + 1013904223u;
				to[k] = ((float)(rnd >> 8) / 16777216.0f - 0.5f) * 260.0f;
				dir[k] = to[k] - eyes[e][k];
			}

			/* the box itself, by slabs */
			for (k = 0; k < 3; k++)
			{
				float t1, t2;

				o[k] = eyes[e][0] * b.axis[k][0] + eyes[e][1] * b.axis[k][1] + eyes[e][2] * b.axis[k][2];
				d[k] = dir[0] * b.axis[k][0] + dir[1] * b.axis[k][1] + dir[2] * b.axis[k][2];

				if (fabsf(d[k]) < 1e-6f)
				{
					through = through && (fabsf(o[k]) < b.half[k]);
					continue;
				}

				t1 = (-b.half[k] - o[k]) / d[k];
				t2 = (b.half[k] - o[k]) / d[k];
				tmin = fmaxf(tmin, fminf(t1, t2));
				tmax = fmaxf(tmax > 1e29f ? fmaxf(t1, t2) : fminf(tmax, fmaxf(t1, t2)), -1e30f);
			}

			through = through && (tmax > tmin + 1e-3f) && (tmax > 1e-3f);
			hit = faces_hit(v, nv, eyes[e], dir);

			/* a ray along an edge may count two faces or none: leave those out */
			if (through && (tmax - fmaxf(tmin, 0.0f) > 0.5f))
			{
				once = once && (hit == 1);
				inside_hit = inside_hit && (hit >= 1);
			}
			else if (!through && (tmax < tmin - 0.5f))
			{
				once = once && (hit == 0);
			}
		}

		CHECK(once);
		CHECK(inside_hit);
	}

	CHECK(rm_burst_box(NULL, eyes[0], v, idx, &ni) == 0);
	CHECK(rm_burst_box(&b, eyes[0], v, idx, NULL) == 0);

	/* what the fragment function reads */
	{
		static const float eye[3] = { 400, 50, 20 }, fwd[3] = { -1, 0, 0 };
		const float light[3] = { 0.25f, 3.0f, -1.0f };
		rm_burst_u_t u;
		float rim[3], l[3];

		b.centre[0] = 10.0f;
		b.centre[1] = 20.0f;
		b.centre[2] = 30.0f;
		rm_burst_uniform(&b, eye, fwd, light, 2.0f, &u);
		CHECK((u.eye[0] == 390.0f) && (u.eye[1] == 30.0f) && (u.eye[2] == -10.0f));
		CHECK((u.eye[3] == 0.4f) && (u.fwd[3] == 1.5f) && (u.seed == 99u));
		CHECK((u.fwd[0] == -1.0f) && (u.fwd[1] == 0.0f) && (u.fwd[2] == 0.0f));
		CHECK((u.light[0] == 0.25f) && (u.light[1] == 1.0f) && (u.light[2] == 0.0f) && (u.light[3] == 2.0f));

		/* the end of each half axis is on the rim, at a length of 1 */
		for (i = 0; i < 3; i++)
		{
			for (k = 0; k < 3; k++)
			{
				rim[k] = b.axis[i][k] * b.half[i];
			}

			l[0] = u.m0[0] * rim[0] + u.m0[1] * rim[1] + u.m0[2] * rim[2];
			l[1] = u.m1[0] * rim[0] + u.m1[1] * rim[1] + u.m1[2] * rim[2];
			l[2] = u.m2[0] * rim[0] + u.m2[1] * rim[1] + u.m2[2] * rim[2];
			CHECK(fabsf(sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]) - 1.0f) < 1e-5f);
			CHECK(fabsf(l[i] - 1.0f) < 1e-5f);
		}

		/* a strength that is no number or absurd is 1 */
		rm_burst_uniform(&b, eye, fwd, light, nanf(""), &u);
		CHECK(u.light[3] == 1.0f);
		rm_burst_uniform(&b, eye, fwd, light, 1000.0f, &u);
		CHECK(u.light[3] == 1.0f);
	}

	CHECK(sizeof(rm_burst_u_t) == 112);
}

/* the noise: 0..1, the same on every run, smooth, and safe with any number */
static void
test_noise(void)
{
	float lo = 1.0f, hi = 0.0f, step = 0.0f, mean = 0.0f;
	int i;

	for (i = 0; i < 20000; i++)
	{
		const float x = (float)i * 0.137f - 900.0f, y = (float)i * 0.071f + 3.0f, z = (float)(i % 97) * 0.31f;
		const float n = mtl_burst_fbm(x, y, z, 7u), n1 = mtl_burst_noise(x, y, z, 7u);
		const float m = mtl_burst_fbm(x + 0.01f, y, z, 7u);

		lo = fminf(lo, fminf(n, n1));
		hi = fmaxf(hi, fmaxf(n, n1));
		step = fmaxf(step, fabsf(m - n));
		mean += n;
	}

	CHECK((lo >= 0.0f) && (hi <= 1.0f));
	CHECK((lo < 0.3f) && (hi > 0.7f));                        /* it is no constant */
	CHECK(fabsf(mean / 20000.0f - 0.5f) < 0.03f);
	CHECK(step < 0.06f);                                      /* no jump between two near places */
	CHECK(mtl_burst_hash(3, -4, 5, 6u) == mtl_burst_hash(3, -4, 5, 6u));
	CHECK(mtl_burst_hash(3, -4, 5, 6u) != mtl_burst_hash(3, -4, 5, 7u));
	CHECK(mtl_burst_hash(3, -4, 5, 6u) != mtl_burst_hash(4, -4, 5, 6u));
	CHECK(isfinite(mtl_burst_fbm(nanf(""), 1e30f, -1e30f, 1u)));
	CHECK(isfinite(mtl_burst_noise(INFINITY, -INFINITY, nanf(""), 1u)));
	CHECK(mtl_burst_noise(2.0f, 3.0f, 4.0f, 9u) == mtl_burst_hash(2, 3, 4, 9u));   /* at a lattice point: that point's value */
}

/* never more than the game's own burst hides, at every age */
static void
test_left(void)
{
	static const float lives[4] = { 1.5f, 1.9f, 0.5f, 30.0f };
	int l, i;

	for (i = -20; i < 2400; i++)
	{
		const float age = (float)i * 0.001f;

		CHECK(mtl_burst_game_alpha(age) == game_alpha(age));
	}

	for (l = 0; l < 4; l++)
	{
		float worst = 0.0f, jump = 0.0f, prev = mtl_burst_left(0.0f, lives[l]);
		int in_range = 1;

		for (i = 0; i < 40000; i++)
		{
			const float age = (float)i * 0.0001f;
			const float left = mtl_burst_left(age, lives[l]);

			in_range = in_range && (left >= 0.0f) && (left <= 1.0f);
			worst = fmaxf(worst, left - game_alpha(age));
			jump = fmaxf(jump, fabsf(left - prev));
			prev = left;
		}

		CHECK(in_range);
		CHECK(worst <= 0.0f);
		CHECK(jump < 0.002f);                                  /* it fades and never goes at once */
		CHECK(mtl_burst_left(0.0f, lives[l]) == 1.0f);
		CHECK(mtl_burst_left(0.5f, lives[l]) == 1.0f);         /* all of it while it burns */
		CHECK(mtl_burst_left(0.86f, lives[l]) == 1.0f);        /* nearly to the end of the game's opaque second */
		CHECK((lives[l] < 1.4f) || (mtl_burst_left(1.05f, lives[l]) > 0.2f)); /* and smoke is left after it */
		CHECK(mtl_burst_left(1.6f, lives[l]) == 0.0f);         /* gone when the game's is */
		CHECK(mtl_burst_left(-0.1f, lives[l]) == 0.0f);
		CHECK(mtl_burst_left(nanf(""), lives[l]) == 0.0f);
	}

	/* the cap: what a ray covers is never more than is left */
	for (i = 0; i <= 100; i++)
	{
		const float a = (float)i * 0.01f;

		for (l = 0; l <= 100; l++)
		{
			const float left = (float)l * 0.01f;

			if (a * mtl_burst_keep(a, left) > left + 1e-6f)
			{
				CHECK(0);
			}
		}
	}

	CHECK(mtl_burst_keep(0.5f, 1.0f) == 1.0f);
	CHECK(mtl_burst_keep(0.0f, 0.0f) == 1.0f);
	CHECK(fabsf(0.8f * mtl_burst_keep(0.8f, 0.2f) - 0.2f) < 1e-6f);
}

/* the colours: hotter is never darker in any part, cold is black, the hottest is white; smoke takes the room's light */
static void
test_colour(void)
{
	mtl_burst_rgb_t prev = mtl_burst_emit(0.0f), c, dark, lit, none, glow;
	int i, rising = 1, warm = 1;

	memset(&none, 0, sizeof(none));
	CHECK((prev.r == 0.0f) && (prev.g == 0.0f) && (prev.b == 0.0f));

	for (i = 1; i <= 1000; i++)
	{
		c = mtl_burst_emit((float)i * 0.001f);
		rising = rising && (c.r >= prev.r) && (c.g >= prev.g) && (c.b >= prev.b);
		warm = warm && (c.r >= c.g) && (c.g >= c.b);           /* red, orange, yellow, white: never green or blue */
		prev = c;
	}

	CHECK(rising);
	CHECK(warm);
	c = mtl_burst_emit(1.0f);
	CHECK((c.r == 1.0f) && (c.g == 1.0f) && (c.b == 1.0f));
	c = mtl_burst_emit(0.4f);
	CHECK((c.r > 0.5f) && (c.g < 0.35f) && (c.b == 0.0f));     /* a dull red */
	c = mtl_burst_emit(7.0f);
	CHECK(c.r == 1.0f);
	c = mtl_burst_emit(-7.0f);
	CHECK(c.r == 0.0f);

	CHECK(mtl_burst_fire(0.0f) == 0.0f);
	CHECK(mtl_burst_fire(0.12f) == 0.0f);
	CHECK(mtl_burst_fire(0.5f) == 1.0f);
	CHECK((mtl_burst_fire(0.2f) > 0.0f) && (mtl_burst_fire(0.2f) < 1.0f));

	/* smoke is as dark as its room, and never bright */
	lit.r = lit.g = lit.b = 1.0f;
	glow = mtl_burst_emit(0.6f);
	dark = mtl_burst_smoke(0.5f, 0.8f, 0.0f, none, none, 0.5f);
	CHECK((dark.r == 0.0f) && (dark.g == 0.0f) && (dark.b == 0.0f));
	c = mtl_burst_smoke(0.5f, 0.8f, 0.0f, lit, none, 9.0f);
	CHECK((c.r > 0.05f) && (c.r < 0.35f) && (c.g < 0.35f) && (c.b < 0.35f));
	CHECK(c.b >= c.r);                                          /* soot, a little cold: never brown by itself */
	dark = mtl_burst_smoke(0.5f, 0.2f, 0.0f, lit, none, 9.0f);
	CHECK(dark.r < c.r);                                        /* a cleft takes less of the room's light than a lump that stands out */
	dark = mtl_burst_smoke(0.5f, 0.8f, -1.0f, lit, none, 9.0f);
	c = mtl_burst_smoke(0.5f, 0.8f, 1.0f, lit, none, 9.0f);
	CHECK(dark.r < 0.6f * c.r);                                 /* the top more than the bottom: the lower side is the darker one */
	c = mtl_burst_smoke(0.5f, 0.8f, 0.0f, none, glow, 9.0f);
	CHECK((c.r > 0.0f) && (c.r > c.b));                         /* in a black room it is lit by what burns in it */

	/* the side that faces the burst's middle has the light of what burns there: warm, weak, and gone when that is cold */
	c = mtl_burst_smoke(0.5f, 0.3f, 0.0f, none, none, 0.5f);
	dark = mtl_burst_smoke(0.5f, 0.7f, 0.0f, none, none, 0.5f);
	CHECK((c.r > 0.03f) && (c.r < 0.15f) && (c.r > c.g) && (c.g > c.b));
	CHECK(dark.r < 0.5f * c.r);
	c = mtl_burst_smoke(0.5f, 0.3f, 0.0f, none, none, 2.5f);
	CHECK(c.r + c.g + c.b < 0.01f);                             /* in a dark room old smoke is dark */

	/* more smoke or more fire in the way covers more, and nothing covers nothing */
	CHECK(mtl_burst_cover(0.0f, 1.0f, 3.0f, 1.0f) == 0.0f);
	CHECK(mtl_burst_cover(1.0f, 1.0f, 3.0f, 0.0f) == 0.0f);
	CHECK(mtl_burst_cover(1.0f, 0.0f, 3.0f, 1.0f) < mtl_burst_cover(1.0f, 1.0f, 3.0f, 1.0f));
	CHECK(mtl_burst_cover(0.5f, 0.0f, 3.0f, 1.0f) < mtl_burst_cover(1.0f, 0.0f, 3.0f, 1.0f));
	CHECK(mtl_burst_cover(1.0f, 1.0f, 1000.0f, 1.0f) <= 1.0f);
}

/* the burst itself: nothing at its rim, an outline that is not the ellipsoid, a core that cools, and two that differ */
static void
test_burst(void)
{
	static const float ages[6] = { 0.15f, 0.35f, 0.55f, 0.75f, 0.95f, 1.25f };
	int a, i, k, in_range = 1, none_at_rim = 1;

	/* at the rim and past it nothing, whatever the noise and the lobes; near it next to nothing */
	for (a = 0; a < 6; a++)
	{
		for (i = 0; i <= 20; i++)
		{
			for (k = 0; k <= 20; k++)
			{
				const float n = (float)i * 0.05f, lobe = (float)k * 0.05f;

				none_at_rim = none_at_rim && (mtl_burst_density(1.0f, n, lobe, ages[a], 1.5f) == 0.0f) &&
					(mtl_burst_density(1.3f, n, lobe, ages[a], 1.5f) == 0.0f) &&
					(mtl_burst_density(nanf(""), n, lobe, ages[a], 1.5f) == 0.0f) &&
					(mtl_burst_density(0.999f, n, lobe, ages[a], 1.5f) < 0.01f);
				in_range = in_range && (mtl_burst_density(0.5f, n, lobe, ages[a], 1.5f) >= 0.0f) &&
					(mtl_burst_density(0.5f, n, lobe, ages[a], 1.5f) <= 1.0f);
			}
		}
	}

	CHECK(none_at_rim);
	CHECK(in_range);
	CHECK(mtl_burst_density(0.1f, 0.5f, 0.5f, 0.3f, 1.5f) == 1.0f);       /* its middle is full while it is young */
	CHECK(mtl_burst_density(0.1f, 0.5f, 0.5f, 1.5f, 1.5f) == 0.0f);       /* and eaten away at its end */

	/*
	 * The outline, at the ages a player sees it best: along 48 directions
	 * around the middle, how far out the burst still covers half of what
	 * is behind it. A clean ball has one such distance; this has lobes, and
	 * most of it ends well inside its ellipsoid.
	 */
	for (a = 1; a < 4; a++)
	{
		unsigned seed;

		for (seed = 1u; seed <= 5u; seed++)
		{
			float lo = 2.0f, hi = 0.0f;
			int d, at_rim = 0;

			for (d = 0; d < 48; d++)
			{
				const float ang = (float)d * (6.2831853f / 48.0f);
				float end = 0.0f;

				for (k = 1; k < 50; k++)
				{
					const float off = (float)k * 0.02f;

					if (ray(radius(ages[a]), off * cosf(ang), off * sinf(ang), ages[a], 1.5f, seed * 7919u, 0.5f).alpha > 0.5f)
					{
						end = off;
					}
				}

				lo = fminf(lo, end);
				hi = fmaxf(hi, end);
				at_rim += (end > 0.92f);
			}

			CHECK(hi - lo >= 0.2f);                            /* lobes: a fifth of the radius between the least and the most */
			CHECK(at_rim <= 8);                                /* the ellipsoid is not its outline */
			CHECK(hi > 0.45f);                                 /* and it is there */
		}
	}

	/* what a ray covers is never more than the game's own burst hides, at any age, and under a twelfth next to the rim */
	{
		float worst = 0.0f, rim = 0.0f;
		unsigned seed = 3u;

		for (i = 0; i < 160; i++)
		{
			const float age = (float)i * 0.01f;

			for (k = 0; k < 24; k++)
			{
				const float off = (float)(k % 8) * 0.125f, ang = (float)k * 0.9f;
				const ray_t r = ray(radius(age), off * cosf(ang), off * sinf(ang), age, 1.5f, seed, 0.5f);

				seed = seed * 1664525u + 1013904223u;
				worst = fmaxf(worst, r.alpha - game_alpha(age));
				worst = fmaxf(worst, fmaxf(r.rgb[0], fmaxf(r.rgb[1], r.rgb[2])) - mtl_burst_flash(age)); /* brighter than white in the flash alone */
				rim = fmaxf(rim, ray(radius(age), 0.995f * cosf(ang), 0.995f * sinf(ang), age, 1.5f, seed, 0.5f).alpha);
			}
		}

		CHECK(worst <= 1e-5f);
		CHECK(rim < 0.08f);
	}

	/*
	 * No popping: the picture of a burst 1/60 s later is nearly the picture
	 * before, over its whole life. The mean cover and the mean light of
	 * 256 rays across it, step by step.
	 */
	{
		float prev_a = -1.0f, prev_l = 0.0f, step_a = 0.0f, step_l = 0.0f;

		for (i = 0; i <= 96; i++)
		{
			const float age = (float)i / 60.0f;
			float ma = 0.0f, ml = 0.0f;

			for (k = 0; k < 256; k++)
			{
				const float y = ((float)(k % 16) - 7.5f) / 8.5f, z = ((float)(k / 16) - 7.5f) / 8.5f;
				const ray_t r = ray(radius(age), y, z, age, 1.5f, 4242u, 0.5f);

				ma += r.alpha;
				ml += r.rgb[0] + r.rgb[1] + r.rgb[2];
			}

			ma /= 256.0f;
			ml /= 768.0f;

			if (prev_a >= 0.0f)
			{
				step_a = fmaxf(step_a, fabsf(ma - prev_a));
				step_l = fmaxf(step_l, fabsf(ml - prev_l));
			}

			prev_a = ma;
			prev_l = ml;
		}

		CHECK(step_a < 0.08f);
		CHECK(step_l < 0.08f);
	}

	/* it cools: white in its middle at first, then less heat at every later age; the outside is cold before the inside */
	{
		float prev = 2.0f;
		int cooling = 1, inside_hotter = 1;

		mtl_burst_rgb_t c;

		CHECK(mtl_burst_heat(0.2f, 0.5f, 1.0f, 0.05f) == 1.0f);                       /* white under its skin at first */
		CHECK(fabsf(mtl_burst_heat(0.2f, 0.5f, 0.0f, 0.05f) - 0.5f) < 1e-6f);         /* and its skin's face is orange */
		c = mtl_burst_emit(mtl_burst_heat(0.2f, 0.5f, 0.0f, 0.05f));
		CHECK((c.r > 0.9f) && (c.g > 0.2f) && (c.g < 0.5f) && (c.b == 0.0f));
		CHECK(mtl_burst_heat(0.2f, 0.5f, 0.5f * mtl_burst_skin(0.05f), 0.05f) > 0.7f); /* yellow between the two */
		CHECK(mtl_burst_heat(0.2f, 0.5f, 0.5f * mtl_burst_skin(0.05f), 0.05f) < 0.8f);
		CHECK(mtl_burst_heat(0.3f, 0.5f, 0.0f, 0.5f) == mtl_burst_heat(0.3f, 0.5f, 1.0f, 0.5f)); /* a skin only while it is young */
		CHECK(mtl_burst_skin(0.0f) > 2.0f * mtl_burst_skin(0.3f));
		CHECK(mtl_burst_skin(0.3f) == MTL_BURST_SKIN);
		CHECK(mtl_burst_heat(0.0f, 0.0f, 1.0f, 0.4f) <= 0.8f + 1e-6f);                /* only the flash is white */
		c = mtl_burst_emit(mtl_burst_heat(0.0f, 0.0f, 1.0f, 0.4f));
		CHECK((c.r == 1.0f) && (c.g > 0.8f) && (c.b < 0.5f));                          /* yellow */
		CHECK(mtl_burst_fire(mtl_burst_heat(0.3f, 0.5f, 1.0f, 0.4f)) == 1.0f);        /* fire, 0.4 s old */
		CHECK(mtl_burst_fire(mtl_burst_heat(0.6f, 0.5f, 1.0f, 0.9f)) == 1.0f);        /* fire at its mean end to the end of the game's opaque time */
		CHECK(mtl_burst_heat(0.6f, 0.3f, 1.0f, 0.9f) > mtl_burst_heat(0.6f, 0.7f, 1.0f, 0.9f)); /* the clefts more than the lumps */
		CHECK(mtl_burst_fire(mtl_burst_heat(0.95f, 0.8f, 1.0f, 0.9f)) == 0.0f);       /* the lumps that stand out are smoke by then */
		CHECK(mtl_burst_fire(mtl_burst_heat(0.6f, 0.5f, 1.0f, 1.3f)) == 0.0f);        /* smoke after */
		CHECK(mtl_burst_heat(0.1f, 0.5f, 1.0f, 1.2f) < 0.5f);                         /* a dull red at the most at 1.2 s */
		CHECK(mtl_burst_heat(0.1f, 0.5f, 1.0f, 1.2f) > 0.12f);                        /* but its core still glows */
		CHECK(mtl_burst_cool(0.5f) == 1.0f);
		CHECK((mtl_burst_cool(0.9f) > 0.8f) && (mtl_burst_cool(1.4f) < 0.3f));

		for (i = 3; i <= 160; i++)
		{
			const float age = (float)i * 0.01f, h = mtl_burst_heat(0.3f, 0.5f, 1.0f, age);

			cooling = cooling && (h <= prev + 1e-6f);
			prev = h;

			for (k = 0; k < 9; k++)
			{
				const float r = (float)k * 0.1f;

				inside_hotter = inside_hotter && (mtl_burst_heat(r, 0.5f, 1.0f, age) >= mtl_burst_heat(r + 0.1f, 0.5f, 1.0f, age)) &&
					(mtl_burst_heat(r, 0.5f, 0.1f, age) >= mtl_burst_heat(r, 0.5f, 0.0f, age));
			}
		}

		CHECK(cooling);
		CHECK(inside_hotter);
		CHECK(mtl_burst_core(0.0f) > 1.0f);
		CHECK(mtl_burst_core(1.4f) < 0.5f);
	}

	/* a hot core and dark smoke: seen from outside, young it is bright, old it is dark in a dim room */
	{
		float young = 0.0f, late = 0.0f, old = 0.0f, old_black = 0.0f, old_cover = 0.0f, late_heat = 0.0f, old_heat = 0.0f;
		float flash_mid, flash_edge = 0.0f, flash_g = 0.0f;
		int edge = 0;

		for (k = 0; k < 64; k++)
		{
			const float y = ((float)(k % 8) - 3.5f) / 8.0f, z = ((float)(k / 8) - 3.5f) / 8.0f;
			const ray_t a1 = ray(radius(0.2f), y, z, 0.2f, 1.5f, 77u, 0.3f), a2 = ray(radius(1.2f), y, z, 1.2f, 1.5f, 77u, 0.3f);
			const ray_t a3 = ray(radius(1.2f), y, z, 1.2f, 1.5f, 77u, 0.0f), a4 = ray(radius(0.8f), y, z, 0.8f, 1.5f, 77u, 0.3f);

			young += (a1.rgb[0] + a1.rgb[1] + a1.rgb[2]) / (3.0f * 64.0f);
			late += (a4.rgb[0] + a4.rgb[1] + a4.rgb[2]) / (3.0f * 64.0f);
			old += (a2.rgb[0] + a2.rgb[1] + a2.rgb[2]) / 3.0f;
			old_black += (a3.rgb[0] + a3.rgb[1] + a3.rgb[2]) / 3.0f;
			old_cover += a2.alpha;
			late_heat += a4.heat * a4.alpha;
			old_heat += a2.heat * a2.alpha;
		}

		CHECK(young > 0.3f);
		CHECK(late > 0.4f * young);                 /* at 0.8 s it still burns: the game's ball is yellow until 0.9 s */
		CHECK(late_heat > 3.0f * old_heat);
		CHECK(old_cover > 1.0f);
		CHECK(old < 0.25f * old_cover);             /* what is left at 1.2 s is dark smoke */
		CHECK(old_black <= old);

		/* the flash, 0.05 s old: white in its middle, and its edge yellow to orange, never a flat white lump */
		{
			const ray_t m = ray(radius(0.05f), 0.0f, 0.0f, 0.05f, 1.5f, 77u, 0.3f);

			flash_mid = m.rgb[2];
			CHECK((m.rgb[0] > 0.95f) && (m.rgb[1] > 0.9f));
		}

		for (k = 0; k < 256; k++)
		{
			const float ang = (float)(k % 32) * (6.2831853f / 32.0f), rr = 0.2f + 0.1f * (float)(k / 32);
			const ray_t e = ray(radius(0.05f), rr * cosf(ang), rr * sinf(ang), 0.05f, 1.5f, 77u, 0.3f);

			/* the burst's own edge along this direction: where it covers between a tenth and a half */
			if ((e.alpha > 0.1f) && (e.alpha < 0.5f))
			{
				flash_edge += e.rgb[2] / e.alpha;
				flash_g += e.rgb[1] / e.alpha;
				edge++;
			}
		}

		CHECK(edge >= 8);
		CHECK(flash_mid > 0.6f);                                        /* white: blue in it */
		CHECK(flash_edge < 0.35f * (float)edge);                        /* the edge has little blue: yellow to orange */
		CHECK(flash_g > 0.3f * (float)edge);                            /* and is no dark red */
	}

	/* what a ray needs of the burst: its size at first, its flash, the samples, the touch of the level, a column, the depth */
	{
		const float pa = -(4096.0f + 4.0f) / (4096.0f - 4.0f), pb = -2.0f * 4096.0f * 4.0f / (4096.0f - 4.0f);
		int mono = 1, solid_rays = 0, solid_ok = 1, prev = 0;

		CHECK((mtl_burst_young(0.0f) < 0.8f) && (mtl_burst_young(0.1f) == 1.0f) && (mtl_burst_young(3.0f) == 1.0f));
		CHECK(mtl_burst_young(-1.0f) == mtl_burst_young(0.0f));
		CHECK(mtl_burst_end(0.5f, 0.0f) < mtl_burst_end(0.5f, 0.1f));   /* smaller for its first tenth of a second */
		CHECK((mtl_burst_flash(0.0f) == 1.8f) && (mtl_burst_flash(0.1f) == 1.0f) && (mtl_burst_flash(1.0f) == 1.0f));
		CHECK((mtl_burst_flash(0.05f) > 1.3f) && (mtl_burst_flash(-1.0f) == 1.8f));
		CHECK(fabsf(mtl_burst_thin(0.0f, 0.0f) - 0.15f) < 1e-6f);        /* the young skin is thin, so the white shows through */
		CHECK((mtl_burst_thin(1.0f, 0.0f) == 1.0f) && (mtl_burst_thin(0.0f, 0.4f) == 1.0f));

		CHECK((mtl_burst_steps(0.2f, 1.0f) == MTL_BURST_STEPS) && (mtl_burst_steps(5.0f, 1.0f) == MTL_BURST_STEPS));
		CHECK((mtl_burst_steps(0.06f, 1.0f) == MTL_BURST_STEPS_FAR) && (mtl_burst_steps(0.0f, 1.0f) == MTL_BURST_STEPS_FAR));
		CHECK(mtl_burst_steps(nanf(""), 1.0f) == MTL_BURST_STEPS_FAR);
		CHECK(mtl_burst_steps(0.01f, 0.1f) == MTL_BURST_STEPS);          /* a young burst has them all */
		CHECK((MTL_BURST_STEPS == 40) && (MTL_BURST_STEPS_FAR == 16));

		for (i = 0; i <= 300; i++)
		{
			const int n = mtl_burst_steps((float)i * 0.001f, 1.0f);

			mono = mono && (n >= prev) && (n >= MTL_BURST_STEPS_FAR) && (n <= MTL_BURST_STEPS);
			prev = n;
		}

		CHECK(mono);
		CHECK((mtl_burst_steps(0.13f, 1.0f) > 24) && (mtl_burst_steps(0.13f, 1.0f) < 32));

		CHECK((mtl_burst_touch(0.0f) == 0.0f) && (mtl_burst_touch(-3.0f) == 0.0f) && (mtl_burst_touch(MTL_BURST_SOFT) == 1.0f));
		CHECK((mtl_burst_touch(0.5f * MTL_BURST_SOFT) == 0.5f) && (mtl_burst_touch(1.0e30f) == 1.0f));
		CHECK((MTL_BURST_SOFT >= 4.0f) && (MTL_BURST_SOFT <= 24.0f));    /* some units: no line, and no burst that stands off its wall */

		CHECK((mtl_burst_column(30.0f, 30.0f) == 0.0f) && (mtl_burst_column(30.0f, 45.0f) == 1.0f));
		CHECK((mtl_burst_column(30.0f, 36.0f) > 0.0f) && (mtl_burst_column(30.0f, 36.0f) < 1.0f));
		CHECK((mtl_burst_column(0.0f, 36.0f) == 0.0f) && (mtl_burst_column(nanf(""), 36.0f) == 0.0f) && (mtl_burst_column(45.0f, 30.0f) == 0.0f));
		CHECK(fabsf(mtl_burst_reach(0.3f, 0.4f, -0.5f, 0.0f, 0.5f) - sqrtf(0.5f)) < 1e-6f);      /* a ball's own distance */
		CHECK(mtl_burst_reach(0.3f, 0.0f, -0.6f, 1.0f, 0.5f) > 2.0f * mtl_burst_reach(0.3f, 0.0f, 0.0f, 0.0f, 0.5f)); /* the foot thins to a stem */
		CHECK(mtl_burst_reach(0.3f, 0.0f, -0.6f, 1.0f, 0.8f) > mtl_burst_reach(0.3f, 0.0f, -0.6f, 1.0f, 0.2f)); /* more with its age */
		CHECK(mtl_burst_reach(0.5f, 0.0f, 0.5f, 1.0f, 0.5f) < sqrtf(0.25f + 0.16f) - 0.05f);                   /* the top stands out as a cap: wider than its height alone makes it */
		CHECK(mtl_burst_reach(0.0f, 0.0f, 0.7f, 1.0f, 0.5f) < 0.6f);                                            /* and reaches the box's top */

		/* the depth: mtl_soft_dist the other way round */
		for (i = 1; i < 100; i++)
		{
			const float d = (float)i * 0.01f;

			if (fabsf(mtl_burst_depth(mtl_soft_dist(d, pa, pb), pa, pb) - d) > 1e-5f)
			{
				CHECK(0);
			}
		}

		CHECK(mtl_burst_depth(100.0f, pa, pb) < mtl_burst_depth(200.0f, pa, pb));
		CHECK(fabsf(mtl_burst_solid(0.5f, 0.3f, 1.4f) - (MTL_BURST_EDGE - MTL_BURST_SOLID)) < 1e-6f);
		CHECK(mtl_burst_solid(1.0f, 0.3f, 1.4f) > mtl_burst_solid(0.5f, 0.3f, 1.4f));
		CHECK(mtl_burst_solid(0.0f, 0.3f, 1.4f) < 0.05f);                /* a lobe that ends near the middle has next to none */
		CHECK(mtl_burst_front(2.0f, 3.0f) == 2.0f);                      /* the depth stands where the ray enters the burst */
		CHECK(mtl_burst_front(-1.0f, 3.0f) == 3.0f);                     /* and from inside it at the opaque part's near side */
		CHECK(mtl_burst_front(0.0f, 3.0f) == 3.0f);
		CHECK(mtl_burst_solid(1.0f, 0.9f, 1.4f) == 0.0f);                /* none once the burst is no longer whole */
		CHECK(mtl_burst_solid(1.0f, -0.1f, 1.4f) == 0.0f);
		CHECK(mtl_burst_solid(0.5f, 0.8f, 1.0f) < mtl_burst_solid(0.5f, 0.8f, 1.4f));  /* less of it where it is eaten away */

		/* where the burst has that depth it hides what is behind it: a spark there is not seen through the fire */
		for (k = 0; k < 256; k++)
		{
			const float y = ((float)(k % 16) - 7.5f) / 8.5f, z = ((float)(k / 16) - 7.5f) / 8.5f;
			unsigned seed;

			for (seed = 3u; seed <= 5u; seed++)
			{
				const float ages[3] = { 0.15f, 0.4f, 0.8f };

				for (a = 0; a < 3; a++)
				{
					const float rho = mtl_burst_solid(mtl_burst_lobes(0.0f, y, z, ages[a], seed), ages[a], 1.4f);

					if (sqrtf(y * y + z * z) < rho)
					{
						solid_rays++;
						solid_ok = solid_ok && (ray(radius(ages[a]), y, z, ages[a], 1.4f, seed, 0.3f).alpha >= 0.85f);
					}
				}
			}
		}

		CHECK(solid_rays > 100);
		CHECK(solid_ok);
		CHECK(mtl_burst_eaten(0.6f) < 0.0f);                              /* nothing is eaten while the game's model is opaque */
		CHECK(mtl_burst_density(0.1f, 0.3f, 0.5f, 0.84f, 1.4f) == 1.0f);
		CHECK(mtl_burst_eaten(1.0f) > 0.8f);
	}

	/* two bursts side by side differ, and one burst is itself again */
	{
		int differ = 0, same = 1;

		for (k = 0; k < 256; k++)
		{
			const float y = ((float)(k % 16) - 7.5f) / 8.5f, z = ((float)(k / 16) - 7.5f) / 8.5f;
			const ray_t a1 = ray(60.0f, y, z, 0.5f, 1.5f, 1001u, 0.5f), a2 = ray(60.0f, y, z, 0.5f, 1.5f, 2002u, 0.5f);
			const ray_t a3 = ray(60.0f, y, z, 0.5f, 1.5f, 1001u, 0.5f);

			differ += (fabsf(a1.alpha - a2.alpha) > 0.25f) || (fabsf(a1.rgb[0] - a2.rgb[0]) > 0.25f);
			same = same && (a1.alpha == a3.alpha) && (a1.rgb[1] == a3.rgb[1]);
		}

		CHECK(differ >= 40);
		CHECK(same);
	}

	/* the lumps rise, and never fall */
	CHECK(mtl_burst_rise(0.0f) == 0.0f);
	CHECK(mtl_burst_rise(0.5f) > mtl_burst_rise(0.2f));
	CHECK(mtl_burst_rise(1.5f) > mtl_burst_rise(1.0f));
	CHECK(mtl_burst_lump(0.0f) < mtl_burst_lump(1.0f));
	CHECK(mtl_burst_lump(5.0f) == mtl_burst_lump(1.0f));
	CHECK(mtl_burst_lump(-1.0f) >= 10.0f);
}

/* the uniform says how much of a column the burst is: from its box, up being the model's third axis */
static void
test_column(void)
{
	static const float eye[3] = { 300.0f, 0.0f, 0.0f }, fwd[3] = { -1.0f, 0.0f, 0.0f }, light[3] = { 0.5f, 0.5f, 0.5f };
	rm_burst_t b;
	rm_burst_u_t u;

	memset(&b, 0, sizeof(b));
	b.axis[0][0] = b.axis[1][1] = b.axis[2][2] = 1.0f;
	b.half[0] = b.half[1] = b.half[2] = 40.0f;
	b.age = 0.3f;
	b.life = 1.8f;
	rm_burst_uniform(&b, eye, fwd, light, 1.0f, &u);
	CHECK(u.col == 0.0f);
	b.half[2] = 60.0f;
	rm_burst_uniform(&b, eye, fwd, light, 1.0f, &u);
	CHECK(u.col == 1.0f);
	b.half[0] = 70.0f;                    /* wide one way: no column */
	rm_burst_uniform(&b, eye, fwd, light, 1.0f, &u);
	CHECK(u.col == 0.0f);
	b.half[0] = 40.0f;
	b.half[1] = 70.0f;                    /* or the other */
	rm_burst_uniform(&b, eye, fwd, light, 1.0f, &u);
	CHECK(u.col == 0.0f);
	b.half[1] = 40.0f;
	b.half[2] = 48.0f;
	rm_burst_uniform(&b, eye, fwd, light, 1.0f, &u);
	CHECK((u.col > 0.3f) && (u.col < 0.6f));
}

/* the view's jitter as rm_gb_jitter (rm_gbuf.c) lays it on a matrix, written again: clip x and y take the w row's times the offset */
static void
late_jitter(const float *m, float jx, float jy, float vw, float vh, float *out)
{
	int c;

	memcpy(out, m, 16 * sizeof(float));

	for (c = 0; c < 4; c++)
	{
		out[c * 4 + 0] = m[c * 4 + 0] + 2.0f * jx / vw * m[c * 4 + 3];
		out[c * 4 + 1] = m[c * 4 + 1] - 2.0f * jy / vh * m[c * 4 + 3];
	}
}

/* where m puts the place p in a viewport (x, y, width, height), in pixels, +y down */
static void
late_pixel(const float *m, const float *p, const float *vp, float *px)
{
	float c[4];
	int r;

	for (r = 0; r < 4; r++)
	{
		c[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
	}

	px[0] = vp[0] + (c[0] / c[3] * 0.5f + 0.5f) * vp[2];
	px[1] = vp[1] + (0.5f - c[1] / c[3] * 0.5f) * vp[3];
}

/* the share of a pixel of the picture, x pixels from the rectangle's corner, that a small view's row of depths lets through: open[i] 1 or 0 */
static float
late_open(const mtl_burst_late_t *l, float x, const int *open, int n)
{
	const float s = mtl_burst_late_at(l->at[0] + x + 0.5f, l->at[0], l->from[0], l->deep);
	const float first = floorf(s);
	float sum = 0.0f;
	int k;

	for (k = 0; k < 4; k++)
	{
		int i = (int)first + (k & 1);

		i = (i < 0) ? 0 : ((i > n - 1) ? n - 1 : i);
		sum += mtl_burst_share(s - first, 0.25f, k) * (float)open[i];
	}

	return sum;
}

/* under MetalFX's denoiser a burst before the see-through faces is drawn after the scaler, at the picture's size */
static void
test_late(void)
{
	static const float mvp[16] = {
		1.2f, 0.1f, 0.0f, 0.0f,
		-0.2f, 1.7f, 0.1f, 0.1f,
		0.3f, 0.0f, -1.0f, -1.0f,
		0.5f, -0.4f, 7.0f, 8.0f
	};
	static const float vp[4] = { 8.0f, 4.0f, 320.0f, 180.0f }, rect[4] = { 100.0f, 50.0f, 640.0f, 360.0f };
	static const float none[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, flat[4] = { 100.0f, 50.0f, 640.0f, 0.0f };
	static const float place[3][3] = { { 0.5f, -0.25f, -3.0f }, { -2.0f, 1.0f, -6.0f }, { 0.0f, 0.0f, -1.5f } };
	static const float jit[5][2] = { { 0.0f, 0.0f }, { 0.25f, -0.375f }, { -0.5f, 0.5f }, { 0.4375f, 0.0625f }, { -0.3f, -0.2f } };
	const float a = -1.002f, b = -8.008f;   /* a projection's depth row, near 4 and far 4096 */
	mtl_burst_late_t l;
	float jm[16], um[16], keep[16];
	int i, j, k;

	/* who is drawn when: only the burst on the eye's side of the see-through faces, and only under the denoiser */
	CHECK(rm_burst_when(RM_BURST_BEFORE, 1) == RM_BURST_LATE);
	CHECK(rm_burst_when(RM_BURST_BEHIND, 1) == RM_BURST_BEHIND);
	CHECK(rm_burst_when(RM_BURST_BEFORE, 0) == RM_BURST_BEFORE);
	CHECK(rm_burst_when(RM_BURST_BEHIND, 0) == RM_BURST_BEHIND);
	CHECK((RM_BURST_LATE != RM_BURST_BEFORE) && (RM_BURST_LATE != RM_BURST_BEHIND));
	CHECK(MTL_BURST_NEAR == (float)RM_BURST_DEPTH);
	CHECK(sizeof(mtl_burst_late_t) == 48);

	/* no rectangle, no draw, and nothing written */
	memset(&l, 0, sizeof(l));
	memset(um, 0, sizeof(um));
	CHECK(!mtl_burst_late(vp, none, 0.25f, 0.25f, mvp, &l, um));
	CHECK(!mtl_burst_late(vp, flat, 0.25f, 0.25f, mvp, &l, um));
	CHECK(!mtl_burst_late(none, rect, 0.25f, 0.25f, mvp, &l, um));
	CHECK((l.deep == 0.0f) && (um[0] == 0.0f));

	for (j = 0; j < 5; j++)
	{
		const float jx = jit[j][0], jy = jit[j][1];

		/* the view's matrix as the view was drawn: with the jitter */
		late_jitter(mvp, jx, jy, vp[2], vp[3], jm);
		memcpy(keep, jm, sizeof(keep));
		memset(&l, 0, sizeof(l));
		l.blend[0] = 0.5f;
		l.blend[3] = 0.25f;
		CHECK(mtl_burst_late(vp, rect, jx, jy, jm, &l, um));
		CHECK(!memcmp(keep, jm, sizeof(keep)));
		CHECK((l.blend[0] == 0.5f) && (l.blend[3] == 0.25f));      /* the caller's */
		CHECK(l.deep == 0.5f);
		CHECK((l.at[0] == rect[0]) && (l.at[1] == rect[1]));

		/* the matrix is the view's without the jitter */
		for (i = 0; i < 16; i++)
		{
			CHECK(fabsf(um[i] - mvp[i]) < 1.0e-5f);
		}

		for (i = 0; i < 3; i++)
		{
			float small[2], big[2], s[2];

			/* a place of the world: where the small view has it, and where the late draw puts it in the picture */
			late_pixel(jm, place[i], vp, small);
			late_pixel(um, place[i], rect, big);
			s[0] = mtl_burst_late_at(big[0], l.at[0], l.from[0], l.deep);
			s[1] = mtl_burst_late_at(big[1], l.at[1], l.from[1], l.deep);
			/* the depth that is read there is the small view's at that place: a pixel's middle is a whole number */
			CHECK(fabsf(s[0] - (small[0] - 0.5f)) < 2.0e-3f);
			CHECK(fabsf(s[1] - (small[1] - 0.5f)) < 2.0e-3f);
		}
	}

	/*
	 * I2 of the last review: the scaler gave nothing and the view was only stretched into the rectangle. With a
	 * jitter of 0 the matrix is the view's as it was drawn, the fire lies where the stretched view has each place,
	 * jitter and all, and the depth is read at that place of the small view.
	 */
	for (j = 0; j < 5; j++)
	{
		late_jitter(mvp, jit[j][0], jit[j][1], vp[2], vp[3], jm);
		memset(&l, 0, sizeof(l));
		CHECK(mtl_burst_late(vp, rect, 0.0f, 0.0f, jm, &l, um));

		for (i = 0; i < 16; i++)
		{
			CHECK(um[i] == jm[i]);
		}

		for (i = 0; i < 3; i++)
		{
			float small[2], big[2];

			late_pixel(jm, place[i], vp, small);
			late_pixel(um, place[i], rect, big);

			for (k = 0; k < 2; k++)
			{
				CHECK(fabsf(big[k] - (rect[k] + (small[k] - vp[k]) * 2.0f)) < 2.0e-3f);
				CHECK(fabsf(mtl_burst_late_at(big[k], l.at[k], l.from[k], l.deep) - (small[k] - 0.5f)) < 2.0e-3f);
			}
		}
	}

	/* the four shares: all of it at a pixel's middle, half and half between two, one in all */
	CHECK((mtl_burst_share(0.0f, 0.0f, 0) == 1.0f) && (mtl_burst_share(0.0f, 0.0f, 1) == 0.0f) &&
		(mtl_burst_share(0.0f, 0.0f, 2) == 0.0f) && (mtl_burst_share(0.0f, 0.0f, 3) == 0.0f));
	CHECK(mtl_burst_share(1.0f, 0.0f, 1) == 1.0f);
	CHECK(mtl_burst_share(0.0f, 1.0f, 2) == 1.0f);
	CHECK(mtl_burst_share(1.0f, 1.0f, 3) == 1.0f);
	CHECK((mtl_burst_share(0.5f, 0.0f, 0) == 0.5f) && (mtl_burst_share(0.5f, 0.0f, 1) == 0.5f));
	CHECK((mtl_burst_share(0.0f, 0.5f, 0) == 0.5f) && (mtl_burst_share(0.0f, 0.5f, 2) == 0.5f));
	CHECK((mtl_burst_share(0.25f, 0.75f, 1) == 0.0625f) && (mtl_burst_share(0.25f, 0.75f, 2) == 0.5625f));

	for (i = 0; i <= 8; i++)
	{
		for (j = 0; j <= 8; j++)
		{
			float sum = 0.0f;

			for (k = 0; k < 4; k++)
			{
				sum += mtl_burst_share((float)i / 8.0f, (float)j / 8.0f, k);
			}

			CHECK(fabsf(sum - 1.0f) < 1.0e-6f);
		}
	}

	/* the level as the fire in the view has it; nothing behind the view weapon's range, which the pass's depth test hid */
	for (i = 0; i < 6; i++)
	{
		static const float d[6] = { 0.3f, 0.5f, 0.9f, 0.99f, 0.999f, 1.0f };
		const float level = mtl_soft_dist(d[i], a, b);

		CHECK(level > 0.0f);
		CHECK(mtl_burst_wall(d[i], a, b, 0.8f) == level / 0.8f);
		CHECK(mtl_burst_level(d[i], a, b, 0.8f) == level / 0.8f);   /* the fire in its view: the same level */
		CHECK(mtl_burst_wall(d[i], a, b, 1.0f) == level);
		CHECK(mtl_burst_wall(d[i], a, b, 1.0e-5f) == 1.0e30f);   /* a ray across the view's direction: no end */
		CHECK(mtl_burst_wall(d[i], a, b, -0.5f) == 1.0e30f);
	}

	CHECK(mtl_burst_level(0.29f, a, b, 0.8f) == mtl_soft_dist(0.29f, a, b) / 0.8f);   /* which its pass's depth test hides, not this */
	CHECK(mtl_burst_level(0.5f, a, b, 1.0e-5f) == 1.0e30f);
	CHECK(mtl_burst_level(0.5f, a, -b, 0.8f) == 1.0e30f);
	CHECK(mtl_burst_wall(0.29f, a, b, 0.8f) == 0.0f);
	CHECK(mtl_burst_wall(0.0f, a, b, 0.8f) == 0.0f);
	CHECK(mtl_burst_wall(0.1f, a, b, -0.5f) == 0.0f);
	CHECK(mtl_burst_wall(0.5f, a, -b, 0.8f) == 1.0e30f);         /* a distance that is not positive: no end */
	CHECK(mtl_burst_touch(mtl_burst_wall(0.1f, a, b, 0.8f) - 1.0f) == 0.0f);

	/*
	 * A wall's edge in the small view, half the picture's size: the wall hides the burst left of the edge. Across it the
	 * burst comes in without a stair: each pixel of the picture has at most half more than the one before, never less,
	 * and the place where half of it shows is within half a pixel of the small view of the edge, whatever the jitter.
	 */
	for (j = 0; j < 5; j++)
	{
		static const float edge[3] = { 19.0f, 19.5f, 20.3f };

		for (i = 0; i < 3; i++)
		{
			const float jx = jit[j][0];
			int open[40];
			float before = 0.0f, half = -1.0f;

			late_jitter(mvp, jx, 0.0f, 40.0f, 180.0f, jm);
			{
				static const float v40[4] = { 0.0f, 0.0f, 40.0f, 180.0f }, r80[4] = { 0.0f, 0.0f, 80.0f, 360.0f };

				CHECK(mtl_burst_late(v40, r80, jx, 0.0f, jm, &l, um));
			}

			/* a pixel of the jittered view shows the wall when its middle, less the jitter, is left of the edge */
			for (k = 0; k < 40; k++)
			{
				open[k] = ((float)k + 0.5f - jx) >= edge[i];
			}

			for (k = 0; k < 80; k++)
			{
				const float now = late_open(&l, (float)k, open, 40);

				CHECK((now >= before) && (now - before <= 0.5f + 1.0e-5f));
				CHECK((now >= 0.0f) && (now <= 1.0f + 1.0e-6f));

				if ((half < 0.0f) && (now >= 0.5f))
				{
					/* between the middles of this pixel and the one before */
					half = ((float)k + 0.5f) - ((now > before) ? (now - 0.5f) / (now - before) : 0.0f);
				}

				before = now;
			}

			CHECK(before == 1.0f);
			CHECK(late_open(&l, 0.0f, open, 40) == 0.0f);
			CHECK((half >= 0.0f) && (fabsf(half * 0.5f - edge[i]) <= 0.5f + 1.0e-4f));
		}
	}

	/* drawn after the screen's blend, over the blended view: the same as the blend over the burst in the view */
	for (i = 0; i < 4; i++)
	{
		static const float fire[4][2] = { { 0.9f, 1.0f }, { 0.3f, 0.5f }, { 0.0f, 0.2f }, { 0.0f, 0.0f } };   /* colour, alpha */
		static const float tint[4][2] = { { 1.0f, 0.5f }, { 0.2f, 0.25f }, { 0.0f, 1.0f }, { 0.7f, 0.0f } };  /* colour, alpha */

		for (j = 0; j < 4; j++)
		{
			for (k = 0; k <= 4; k++)
			{
				const float view = (float)k / 4.0f, c = fire[i][0], al = fire[i][1], t = tint[j][0], tb = tint[j][1];
				const float in_view = (1.0f - tb) * (c + (1.0f - al) * view) + tb * t;
				const float late = mtl_burst_under(c, al, t, tb) + (1.0f - al) * ((1.0f - tb) * view + tb * t);

				CHECK(fabsf(in_view - late) < 1.0e-6f);
			}

			CHECK((tint[j][1] != 0.0f) || (mtl_burst_under(fire[i][0], fire[i][1], tint[j][0], 0.0f) == fire[i][0]));
		}
	}

	CHECK(mtl_burst_under(0.5f, 1.0f, 1.0f, 0.5f) == 0.75f);
	CHECK(mtl_burst_under(0.5f, 0.5f, 0.0f, 0.5f) == 0.25f);
}

/*
 * TASK461: what a pixel shows of a hit's light when it looks straight down
 * on the face at the place (x, y) of the light's room, marched as
 * rm_hit_walk marches it: what it covers and its colour, already times
 * the cover.
 */
typedef struct
{
	float cover;
	float rgb[3];
} hit_ray_t;

static hit_ray_t
hit_ray(float x, float y, float age, unsigned seed, int tint)
{
	const float dt = MTL_HIT_HIGH / (float)MTL_HIT_STEPS;
	float sum = 0.0f, rgb[3] = { 0.0f, 0.0f, 0.0f };
	hit_ray_t o;
	int i;

	for (i = 0; i < MTL_HIT_STEPS; i++)
	{
		const mtl_hit_at_t at = mtl_hit_at(x, y, 1.0f - ((float)i + 0.5f) / (float)MTL_HIT_STEPS, age, seed);
		const mtl_burst_rgb_t c = mtl_hit_colour(at.heat, tint);
		const float g = at.glow * dt * MTL_HIT_GAIN;

		sum += g;
		rgb[0] += g * c.r;
		rgb[1] += g * c.g;
		rgb[2] += g * c.b;
	}

	o.cover = mtl_hit_cover(sum);

	for (i = 0; i < 3; i++)
	{
		o.rgb[i] = (sum > 0.0f) ? rgb[i] / sum * o.cover : 0.0f;
	}

	return o;
}

/* TASK461: the game's flash, a white ball of a tenth of a second, is a hit's light without a face, in its own colour */
static void
test_flash(void)
{
	static const float origin[3] = { 10.0f, 20.0f, 30.0f }, normal[3] = { 0.0f, 3.0f, 4.0f };
	volatile float zero = 0.0f;
	mtl_burst_rgb_t c;
	rm_burst_t b;

	CHECK(rm_burst_model("models/objects/flash/tris.md2") == RM_BURST_FLASH);
	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT, 0, "models/objects/flash/tris.md2", 1) != 0);
	/* the welding sparks' flash is a beam; a mod's file of the model is not the game's; the game's flash is bright */
	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT | RM_RF_BEAM, 0, "models/objects/flash/tris.md2", 1) == 0);
	CHECK(rm_burst_takes(RM_RF_FULLBRIGHT, 0, "models/objects/flash/tris.md2", 0) == 0);
	CHECK(rm_burst_takes(0, 0, "models/objects/flash/tris.md2", 1) == 0);
	CHECK(rm_burst_file("models/objects/flash/tris.md2", 2020, 0xdd4b7fa7f750b354ull) != 0);
	CHECK(rm_burst_file("models/objects/flash/tris.md2", 2020, 0xdd4b7fa7f750b355ull) == 0);

	memset(&b, 0, sizeof(b));
	CHECK(rm_burst_flash(origin, normal, 0.5f, &b) == 1);
	CHECK((b.hit == RM_BURST_HIT_FREE) && (b.tint == 3));
	/* half of its tenth of a second is half of the three tenths of a hit */
	CHECK(fabsf(b.age - 0.15f) < 1.0e-6f);
	CHECK((fabsf(b.axis[2][1] - 0.6f) < 1.0e-6f) && (fabsf(b.axis[2][2] - 0.8f) < 1.0e-6f));
	CHECK((b.centre[0] == 10.0f) && (b.half[0] == MTL_HIT_REACH * MTL_HIT_FREE_REACH));
	CHECK(rm_burst_flash(origin, normal, zero / zero, &b) == 0);
	CHECK(rm_burst_flash(NULL, normal, 0.5f, &b) == 0);

	/* a yellow white that goes white with the heat */
	c = mtl_hit_colour(0.0f, 3);
	CHECK((c.r == 1.0f) && (c.g > 0.75f) && (c.g < 0.9f) && (c.b > 0.2f) && (c.b < 0.4f));
	c = mtl_hit_colour(1.0f, 3);
	CHECK((c.r == 1.0f) && (fabsf(c.g - 1.0f) < 1.0e-6f) && (fabsf(c.b - 1.0f) < 1.0e-6f));
}

/* TASK461: the end of a burst is smoke: the fire goes out, and the smoke has its own share of what is left */
static void
test_out(void)
{
	const mtl_burst_rgb_t room = { 1.0f, 1.0f, 1.0f }, dark = { 0.0f, 0.0f, 0.0f };
	static const float lives[6] = { 0.5f, 1.1f, 1.3f, 1.5f, 1.6f, 3.0f };
	volatile float zero = 0.0f;
	float last = 0.0f;
	int i, j, k, there = 0, burning = 0;

	/* the fire: all of it for 0.8 s, half of it out where the model stops being opaque, out from 1.2 s on; it only goes out */
	CHECK(mtl_burst_out(0.0f) == 0.0f);
	CHECK(mtl_burst_out(0.8f) == 0.0f);
	CHECK(fabsf(mtl_burst_out(1.0f) - 0.5f) < 1.0e-6f);
	CHECK(mtl_burst_out(1.2f) == 1.0f);
	CHECK(mtl_burst_out(5.0f) == 1.0f);

	for (i = 0; i <= 160; i++)
	{
		const float o = mtl_burst_out(0.01f * (float)i);

		CHECK((o >= last) && (o <= 1.0f));
		last = o;
	}

	/* at 1.25 s nothing in a burst burns, and smoke is there; at 0.7 s it burns */
	for (i = -4; i <= 4; i++)
	{
		for (j = -4; j <= 4; j++)
		{
			for (k = -4; k <= 4; k++)
			{
				const float ex = 0.2f * (float)i, ey = 0.2f * (float)j, ez = 0.2f * (float)k;
				const mtl_burst_at_t late = mtl_burst_at(40.0f * ex, 40.0f * ey, 40.0f * ez, ex, ey, ez, 1.25f, 1.5f, 0.0f, 77u);
				const mtl_burst_at_t young = mtl_burst_at(40.0f * ex, 40.0f * ey, 40.0f * ez, ex, ey, ez, 0.7f, 1.5f, 0.0f, 77u);

				CHECK(late.heat == 0.0f);
				CHECK(mtl_burst_fire(late.heat) == 0.0f);
				there += (late.dens > 0.5f);
				burning += (young.dens > 0.5f) && (young.heat > 0.5f);
			}
		}
	}

	CHECK(there >= 20);
	CHECK(burning >= 20);

	/* that smoke is dark, a little cold, lit by the room alone: in a dark room it is black; at 0.5 s its middle had the fire's glow */
	for (i = 0; i < 3; i++)
	{
		for (j = 0; j < 3; j++)
		{
			for (k = -1; k <= 1; k++)
			{
				const mtl_burst_rgb_t lit = mtl_burst_smoke(0.2f + 0.3f * (float)i, 0.1f + 0.4f * (float)j, (float)k, room, dark, 1.25f);
				const mtl_burst_rgb_t unlit = mtl_burst_smoke(0.2f + 0.3f * (float)i, 0.1f + 0.4f * (float)j, (float)k, dark, dark, 1.25f);

				CHECK((lit.r > 0.01f) && (lit.r < 0.35f) && (lit.g < 0.35f) && (lit.b < 0.35f) && (lit.r <= lit.b));
				CHECK((unlit.r == 0.0f) && (unlit.g == 0.0f) && (unlit.b == 0.0f));
			}
		}
	}

	CHECK(mtl_burst_smoke(0.5f, 0.1f, 0.0f, dark, dark, 0.5f).r > 0.05f);

	/*
	 * What is left of the smoke: all of it for 0.87 s, none at the burst's end and after it, which is the game's; never
	 * less than of the fire and never more than 1; it falls without a step.
	 */
	CHECK(mtl_burst_smoke_left(0.5f, 1.5f) == 1.0f);
	CHECK(mtl_burst_smoke_left(1.5f, 1.5f) == 0.0f);
	CHECK(mtl_burst_smoke_left(2.0f, 1.5f) == 0.0f);
	CHECK(mtl_burst_smoke_left(-0.1f, 1.5f) == 0.0f);
	CHECK(mtl_burst_smoke_left(zero / zero, 1.5f) == 0.0f);
	CHECK((mtl_burst_smoke_left(1.2f, 1.5f) > 0.7f) && (mtl_burst_smoke_left(1.2f, 1.5f) < 0.75f));
	CHECK(mtl_burst_smoke_left(1.499f, 1.5f) < 0.01f);

	for (j = 0; j < 6; j++)
	{
		last = 1.0f;

		for (i = 0; i <= 480; i++)
		{
			const float age = (float)i / 240.0f;
			const float s = mtl_burst_smoke_left(age, lives[j]), l = mtl_burst_left(age, lives[j]);

			CHECK((s >= l) && (s <= 1.0f) && (s >= 0.0f));
			CHECK(fabsf(s - last) < 0.04f);
			CHECK((l > 0.0f) == (s > 0.0f));
			last = s;
		}
	}

	/* on a ray's way the smoke counts as what is left of it while the fire burns, and half of that once it is out */
	CHECK(mtl_burst_wisp(0.5f, 1.5f) == 1.0f);
	CHECK(fabsf(mtl_burst_wisp(1.25f, 1.5f) - 0.5f * mtl_burst_smoke_left(1.25f, 1.5f)) < 1.0e-6f);
	CHECK((mtl_burst_wisp(1.0f, 1.5f) > 0.5f * mtl_burst_smoke_left(1.0f, 1.5f)) && (mtl_burst_wisp(1.0f, 1.5f) < mtl_burst_smoke_left(1.0f, 1.5f)));
	CHECK((mtl_burst_wisp(1.45f, 1.5f) > 0.0f) && (mtl_burst_wisp(1.5f, 1.5f) == 0.0f));

	/* a sample, or a ray's sum: the fire's part by what is left of the fire, the smoke's by what is left of the smoke */
	CHECK(fabsf(mtl_burst_left_of(1.0f, 0.2f, 0.7f) - 0.2f) < 1.0e-6f);
	CHECK(mtl_burst_left_of(0.0f, 0.2f, 0.7f) == 0.7f);
	CHECK(fabsf(mtl_burst_left_of(0.5f, 0.2f, 0.7f) - 0.45f) < 1.0e-6f);
	CHECK(fabsf(mtl_burst_left_of(2.0f, 0.2f, 0.7f) - 0.2f) < 1.0e-6f);
	CHECK(mtl_burst_left_of(-1.0f, 0.2f, 0.7f) == 0.7f);
}

/* the farthest of 40 places along a direction (turn, 1 once around) where such a pixel covers a tenth or more, 0..1 */
static float
hit_reach(float turn, float age, unsigned seed)
{
	const float cx = cosf(turn * 6.2831853f), sy = sinf(turn * 6.2831853f);
	float far_ = 0.0f;
	int i;

	for (i = 1; i < 40; i++)
	{
		const float r = (float)i / 40.0f;

		if (hit_ray(r * cx, r * sy, age, seed, 0).cover >= 0.1f)
		{
			far_ = r;
		}
	}

	return far_;
}

static void
test_hit(void)
{
	static const float origin[3] = { 100.0f, -40.0f, 24.0f };
	float dir[3];
	rm_burst_t b;
	rm_burst_u_t u;
	int i, j, k, s;

	/* the direction the client turned the ball to; the game's "no plane" is none */
	CHECK(rm_burst_hit_dir(90.0f, 0.0f, dir) && (fabsf(dir[0] - 1.0f) < 1e-5f) && (fabsf(dir[1]) < 1e-5f) && (fabsf(dir[2]) < 1e-5f));
	CHECK(rm_burst_hit_dir(0.0f, 0.0f, dir) && (fabsf(dir[2] - 1.0f) < 1e-5f));                    /* a floor */
	CHECK(rm_burst_hit_dir(180.0f, 0.0f, dir) && (fabsf(dir[2] + 1.0f) < 1e-5f));                  /* a ceiling */
	CHECK(rm_burst_hit_dir(90.0f, 270.0f, dir) && (fabsf(dir[1] + 1.0f) < 1e-5f));
	CHECK(!rm_burst_hit_dir(acosf(0.850651f) * 57.29578f, 180.0f, dir));                           /* bytedirs[0] */
	CHECK(rm_burst_hit_dir(acosf(0.850651f) * 57.29578f, 0.0f, dir) && (dir[0] > 0.5f));           /* its mirror is a direction */
	CHECK(!rm_burst_hit_dir(nanf(""), 0.0f, dir) && !rm_burst_hit_dir(0.0f, INFINITY, dir) && !rm_burst_hit_dir(0.0f, 0.0f, NULL));

	/* the light's room: on the face, its third axis the normal, the three square to each other, whatever the normal */
	for (i = 0; i < 7; i++)
	{
		static const float n[7][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 3, 4, 0 }, { 1, 1, 1 }, { -0.1f, 0.2f, 5 } };
		const float len = sqrtf(n[i][0] * n[i][0] + n[i][1] * n[i][1] + n[i][2] * n[i][2]);

		memset(&b, 0x55, sizeof(b));
		CHECK(rm_burst_hit(origin, n[i], RM_BURST_HIT_FACE, 0, 1.5f, &b));
		CHECK((b.hit == RM_BURST_HIT_FACE) && (b.tint == 0) && (b.seed == 0));
		CHECK((fabsf(b.age - 0.15f) < 1e-6f) && (b.life == MTL_HIT_LIFE));
		CHECK((b.half[0] == MTL_HIT_REACH) && (b.half[1] == MTL_HIT_REACH) && (b.half[2] == MTL_HIT_HIGH));

		for (k = 0; k < 3; k++)
		{
			const float *a0 = b.axis[k], *a1 = b.axis[(k + 1) % 3];

			CHECK(fabsf(a0[0] * a0[0] + a0[1] * a0[1] + a0[2] * a0[2] - 1.0f) < 1e-5f);
			CHECK(fabsf(a0[0] * a1[0] + a0[1] * a1[1] + a0[2] * a1[2]) < 1e-5f);
			CHECK(fabsf(b.axis[2][k] - n[i][k] / len) < 1e-6f);
			CHECK(b.centre[k] == origin[k]);
		}
	}

	/* no face: smaller, and marked so; the skin is the colour, and a skin the game does not give is the blaster's */
	CHECK(rm_burst_hit(origin, dir, RM_BURST_HIT_FREE, 1, 0.0f, &b) && (b.hit == RM_BURST_HIT_FREE) && (b.tint == 1));
	CHECK((b.half[0] == MTL_HIT_REACH * MTL_HIT_FREE_REACH) && (b.half[2] == MTL_HIT_HIGH * MTL_HIT_FREE_HIGH));
	CHECK(rm_burst_hit(origin, dir, RM_BURST_HIT_FACE, 2, -3.0f, &b) && (b.tint == 2) && (b.age == 0.0f));
	CHECK(rm_burst_hit(origin, dir, RM_BURST_HIT_FACE, 7, 0.0f, &b) && (b.tint == 0));
	CHECK(rm_burst_hit(origin, dir, RM_BURST_HIT_FACE, -1, 0.0f, &b) && (b.tint == 0));
	{
		const float none[3] = { 0.0f, 0.0f, 0.0f }, bad[3] = { nanf(""), 0.0f, 1.0f }, far_[3] = { INFINITY, 0.0f, 0.0f };

		CHECK(!rm_burst_hit(origin, none, RM_BURST_HIT_FACE, 0, 0.0f, &b));
		CHECK(!rm_burst_hit(origin, bad, RM_BURST_HIT_FACE, 0, 0.0f, &b));
		CHECK(!rm_burst_hit(bad, dir, RM_BURST_HIT_FACE, 0, 0.0f, &b));
		CHECK(!rm_burst_hit(far_, dir, RM_BURST_HIT_FACE, 0, 0.0f, &b));
		CHECK(!rm_burst_hit(origin, dir, RM_BURST_HIT_FACE, 0, nanf(""), &b));
		CHECK(!rm_burst_hit(NULL, dir, RM_BURST_HIT_FACE, 0, 0.0f, &b) && !rm_burst_hit(origin, dir, RM_BURST_HIT_FACE, 0, 0.0f, NULL));
	}

	/* the fragment function is told what to draw and in which colour; a fire says 0 */
	{
		static const float eye[3] = { 0.0f, 0.0f, 0.0f }, light[3] = { 1.0f, 1.0f, 1.0f };
		static const float up[3] = { 0.0f, 0.0f, 1.0f };

		CHECK(rm_burst_hit(origin, up, RM_BURST_HIT_FACE, 2, 0.0f, &b));
		rm_burst_uniform(&b, eye, up, light, 1.0f, &u);
		CHECK((u.m0[3] == (float)MTL_HIT_FACE) && (u.m1[3] == 2.0f) && (fabsf(u.m2[2] - 1.0f / MTL_HIT_HIGH) < 1e-7f));
		CHECK(rm_burst_hit(origin, up, RM_BURST_HIT_FREE, 0, 0.0f, &b));
		rm_burst_uniform(&b, eye, up, light, 1.0f, &u);
		CHECK((u.m0[3] == (float)MTL_HIT_FREE) && (u.m1[3] == 0.0f));
		b.hit = 0;
		rm_burst_uniform(&b, eye, up, light, 1.0f, &u);
		CHECK((u.m0[3] == 0.0f) && (u.m1[3] == 0.0f) && (u.m2[3] == 0.0f));
	}

	/* the ring closes, stays in 0..1, and two seeds are two rings */
	for (s = 0; s < 8; s++)
	{
		float differs = 0.0f;

		for (k = 3; k <= 13; k += 2)
		{
			CHECK(mtl_hit_ring(0.0f, k, (unsigned)s) == mtl_hit_ring(1.0f, k, (unsigned)s));
			CHECK(fabsf(mtl_hit_ring(0.9995f, k, (unsigned)s) - mtl_hit_ring(0.0005f, k, (unsigned)s)) < 0.01f);

			for (i = 0; i < 200; i++)
			{
				const float v = mtl_hit_ring((float)i / 200.0f - 0.5f, k, (unsigned)s);

				CHECK((v >= 0.0f) && (v <= 1.0f));
				CHECK(fabsf(v - mtl_hit_ring((float)(i + 1) / 200.0f - 0.5f, k, (unsigned)s)) < 0.12f);
				differs += fabsf(v - mtl_hit_ring((float)i / 200.0f - 0.5f, k, (unsigned)s + 100u));
			}
		}

		CHECK(differs > 20.0f);
	}

	/* gone when the game's ball is, whatever the place; nothing at the room's end or past it, so the room shows as no edge */
	for (s = 0; s < 6; s++)
	{
		for (i = -12; i <= 12; i++)
		{
			for (j = -12; j <= 12; j++)
			{
				const float x = (float)i / 10.0f, y = (float)j / 10.0f;

				for (k = 0; k <= 12; k++)
				{
					const float z = (float)k / 8.0f - 0.25f;

					CHECK(mtl_hit_at(x, y, z, MTL_HIT_LIFE, (unsigned)s).glow == 0.0f);
					CHECK(mtl_hit_at(x, y, z, 0.31f, (unsigned)s).glow == 0.0f);
					CHECK(mtl_hit_at(x, y, z, 5.0f, (unsigned)s).glow == 0.0f);
					CHECK(mtl_hit_at(x, y, z, -0.01f, (unsigned)s).glow == 0.0f);

					if ((x * x + y * y >= 1.0f) || (z >= 1.0f))
					{
						CHECK(mtl_hit_at(x, y, z, 0.05f, (unsigned)s).glow == 0.0f);
					}
					else if ((x * x + y * y >= 0.9f) || (z >= 0.9f))
					{
						CHECK(mtl_hit_at(x, y, z, 0.05f, (unsigned)s).glow < 0.05f);
					}
				}
			}
		}

		CHECK(mtl_hit_at(0.0f, 0.0f, 0.1f, 0.0f, (unsigned)s).glow > 1.0f);
		CHECK(mtl_hit_at(0.0f, 0.0f, 0.1f, 0.29f, (unsigned)s).glow < 0.01f);
	}

	CHECK((mtl_hit_left(0.0f) == 1.0f) && (mtl_hit_left(MTL_HIT_LIFE) == 0.0f) && (mtl_hit_left(0.299f) < 1e-4f));

	/*
	 * Tongues, no ball and no star of even rays: around the hit some directions are lit and some are dark, the lit
	 * ones reach differently far, and they stand at uneven distances from each other. Over 32 hits.
	 */
	{
		int uneven = 0, some = 0;

		for (s = 0; s < 32; s++)
		{
			float least = 2.0f, most = 0.0f, gaps[72];
			int lit = 0, runs = 0, first = -1, last = -1, ngaps = 0;

			for (i = 0; i < 72; i++)
			{
				const float reach = hit_reach((float)i / 72.0f, 0.15f, 1000u + (unsigned)s);
				const int on = reach > 0.3f, before = hit_reach((float)(i + 71) / 72.0f, 0.15f, 1000u + (unsigned)s) > 0.3f;

				CHECK(reach < 0.999f);
				lit += on;

				if (on)
				{
					least = (reach < least) ? reach : least;
					most = (reach > most) ? reach : most;
				}

				if (on && !before)
				{
					if (last >= 0)
					{
						gaps[ngaps++] = (float)(i - last);
					}

					first = (first < 0) ? i : first;
					last = i;
					runs++;
				}
			}

			if (runs > 1)
			{
				gaps[ngaps++] = (float)(first + 72 - last);
			}

			/* every hit has a tongue, and none is lit all around */
			CHECK((lit >= 3) && (lit <= 40));
			some += (runs >= 2) && (runs <= 9);

			if (runs >= 2)
			{
				float gmin = 1000.0f, gmax = 0.0f;

				for (k = 0; k < ngaps; k++)
				{
					gmin = (gaps[k] < gmin) ? gaps[k] : gmin;
					gmax = (gaps[k] > gmax) ? gaps[k] : gmax;
				}

				uneven += (gmax >= 1.5f * gmin) && (most - least >= 0.15f);
			}
		}

		CHECK(some >= 28);
		CHECK(uneven >= 24);
	}

	/* the tongues of one hit are not of one length */
	{
		int differ = 0;

		for (s = 0; s < 32; s++)
		{
			float lo = 2.0f, hi = 0.0f;

			for (i = 0; i < 360; i++)
			{
				const mtl_hit_tongue_t t = mtl_hit_tongue((float)i / 360.0f, 1000u + (unsigned)s);

				CHECK((t.len >= 0.35f) && (t.len <= 1.0f) && (t.across >= 0.0f) && (t.across <= 1.0f));

				if (t.across > 0.0f)
				{
					lo = (t.len < lo) ? t.len : lo;
					hi = (t.len > hi) ? t.len : hi;
				}
			}

			differ += (hi - lo >= 0.2f);
		}

		CHECK(differ >= 24);
	}

	/* the colour: the bolt's own where it is not hot, white where it is, and each part only rises with the heat */
	for (k = 0; k < 3; k++)
	{
		const mtl_burst_rgb_t cold = mtl_hit_colour(0.0f, k), hot = mtl_hit_colour(1.0f, k);
		mtl_burst_rgb_t before = mtl_hit_colour(-1.0f, k);

		CHECK((hot.r == 1.0f) && (hot.g == 1.0f) && (hot.b == 1.0f));
		CHECK((before.r == cold.r) && (before.g == cold.g) && (before.b == cold.b));

		if (k == 0)
		{
			CHECK((cold.r == 1.0f) && (cold.g < 0.6f * cold.r) && (cold.b < 0.25f * cold.g));      /* orange */
		}
		else if (k == 1)
		{
			CHECK((cold.g == 1.0f) && (cold.r < 0.3f) && (cold.b < 0.3f));                          /* green */
		}
		else
		{
			CHECK((cold.b == 1.0f) && (cold.r < 0.3f) && (cold.g < 0.6f) && (cold.g > cold.r));     /* blue */
		}

		for (i = 1; i <= 20; i++)
		{
			const mtl_burst_rgb_t c = mtl_hit_colour((float)i / 20.0f, k);

			CHECK((c.r >= before.r) && (c.g >= before.g) && (c.b >= before.b));
			CHECK((c.r <= 1.0f) && (c.g <= 1.0f) && (c.b <= 1.0f));
			before = c;
		}
	}

	/* an unknown tint is the blaster's */
	CHECK(mtl_hit_colour(0.0f, 9).g == mtl_hit_colour(0.0f, 0).g);

	/* the middle is white at once and no longer at 0.13 s; a tongue keeps the bolt's colour */
	for (s = 0; s < 8; s++)
	{
		const hit_ray_t mid = hit_ray(0.0f, 0.0f, 0.0f, 50u + (unsigned)s, 0);
		int tongues = 0;

		CHECK((mid.cover > 0.9f) && (mid.rgb[0] > 0.85f) && (mid.rgb[1] > 0.85f) && (mid.rgb[2] > 0.85f));
		CHECK(hit_ray(0.0f, 0.0f, 0.13f, 50u + (unsigned)s, 0).rgb[2] < 0.2f);
		CHECK(hit_ray(0.0f, 0.0f, 0.03f, 50u + (unsigned)s, 0).cover < mid.cover);

		for (i = 0; i < 72; i++)
		{
			const float t = (float)i / 72.0f * 6.2831853f;

			for (k = 0; k < 3; k++)
			{
				const hit_ray_t at = hit_ray(0.45f * cosf(t), 0.45f * sinf(t), 0.08f, 50u + (unsigned)s, k);

				if (at.cover > 0.1f)
				{
					const float r = at.rgb[0] / at.cover, g = at.rgb[1] / at.cover, bl = at.rgb[2] / at.cover;

					tongues++;
					CHECK((k != 0) || ((r > 0.99f) && (g < 0.62f) && (bl < 0.2f)));
					CHECK((k != 1) || ((g > 0.99f) && (r < 0.4f) && (bl < 0.4f)));
					CHECK((k != 2) || ((bl > 0.99f) && (r < 0.45f) && (g < 0.7f)));
				}
			}
		}

		CHECK(tongues > 0);
	}

	/*
	 * Nothing jumps: from one sixtieth of a second to the next the light as a whole changes by less than a fifth of
	 * its most, and the pixels' changes together are less than a fifth of that most too: the pool shrinks, the
	 * tongues run and fade, and neither goes out or leaps with a step.
	 */
	for (s = 0; s < 6; s++)
	{
		static hit_ray_t was[41][41];
		float step = 0.0f, flick = 0.0f, most = 0.0f, before = 0.0f;

		for (k = 0; k <= 19; k++)
		{
			float sum = 0.0f, diff = 0.0f;

			for (i = 0; i <= 40; i++)
			{
				for (j = 0; j <= 40; j++)
				{
					const hit_ray_t now = hit_ray((float)(i - 20) / 20.0f, (float)(j - 20) / 20.0f, (float)k / 60.0f, 7u + (unsigned)s, 0);

					sum += now.cover;
					diff += fabsf(now.cover - was[i][j].cover);
					was[i][j] = now;
				}
			}

			if (k > 0)
			{
				step = (fabsf(sum - before) > step) ? fabsf(sum - before) : step;
				flick = (diff > flick) ? diff : flick;
			}

			most = (sum > most) ? sum : most;
			before = sum;
		}

		CHECK((most > 0.0f) && (step < 0.2f * most));
		CHECK(flick < 0.2f * most);
		CHECK(before == 0.0f);      /* the last of them is past the life */
	}

	/* two hits, two pictures */
	{
		float differs = 0.0f;

		for (i = 0; i <= 40; i++)
		{
			for (j = 0; j <= 40; j++)
			{
				differs += fabsf(hit_ray((float)(i - 20) / 20.0f, (float)(j - 20) / 20.0f, 0.06f, 1u, 0).cover -
						hit_ray((float)(i - 20) / 20.0f, (float)(j - 20) / 20.0f, 0.06f, 2u, 0).cover);
			}
		}

		CHECK(differs / (41.0f * 41.0f) > 0.01f);
	}

	/*
	 * A hyperblaster's hits over each other, a new one each tenth of a second at one place, each laid over the one
	 * before as the pipeline blends them: outside the small middle no pixel is white, and the picture keeps orange.
	 */
	for (s = 0; s < 4; s++)
	{
		int white = 0, orange = 0;

		for (i = 0; i <= 40; i++)
		{
			for (j = 0; j <= 40; j++)
			{
				const float x = (float)(i - 20) / 20.0f, y = (float)(j - 20) / 20.0f;
				float px[3] = { 0.1f, 0.1f, 0.1f };

				for (k = 2; k >= 0; k--)
				{
					const hit_ray_t h = hit_ray(x, y, 0.02f + 0.1f * (float)k, 300u + (unsigned)s, 0);
					int c;

					for (c = 0; c < 3; c++)
					{
						px[c] = h.rgb[c] + (1.0f - MTL_HIT_HIDES * h.cover) * px[c];
					}
				}

				if (x * x + y * y > 0.2f * 0.2f)
				{
					white += (px[0] > 0.9f) && (px[1] > 0.9f) && (px[2] > 0.9f);
					orange += (px[0] > 0.5f) && (px[2] < 0.5f * px[0]);
				}

				CHECK((px[0] <= 1.5f) && (px[1] <= 1.5f));
			}
		}

		CHECK(white == 0);
		CHECK(orange > 10);
	}

	CHECK((mtl_hit_cover(0.0f) == 0.0f) && (mtl_hit_cover(-2.0f) == 0.0f) && (fabsf(mtl_hit_cover(1.0f) - 0.6321206f) < 1e-6f));
	CHECK((mtl_hit_cover(30.0f) <= 1.0f) && (mtl_hit_cover(2.0f) > mtl_hit_cover(1.0f)));
	CHECK((MTL_HIT_HIDES > 0.0f) && (MTL_HIT_HIDES < 1.0f));

	/* on the face and before it all of the light; past the face's edge, where the level is far behind the plane, none */
	CHECK((mtl_hit_backed(-3.0f) == 1.0f) && (mtl_hit_backed(0.0f) == 1.0f) && (mtl_hit_backed(1.5f) == 1.0f));
	CHECK((fabsf(mtl_hit_backed(3.0f) - 0.5f) < 1e-6f) && (mtl_hit_backed(4.5f) == 0.0f) && (mtl_hit_backed(1.0e30f) == 0.0f));

	/* the ray's stretch in the room */
	{
		mtl_burst_span_t sp = mtl_hit_span(0.0f, 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0e30f);   /* straight down on the face */

		CHECK((sp.t0 == 4.0f) && (sp.t1 == 5.0f));
		sp = mtl_hit_span(0.0f, 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, 0.0f, 4.5f);                       /* something stands in it */
		CHECK((sp.t0 == 4.0f) && (sp.t1 == 4.5f));
		sp = mtl_hit_span(0.0f, 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, 0.0f, 3.0f);                       /* and before it */
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
		sp = mtl_hit_span(0.0f, 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, -1.0f, 1.0e30f);                   /* no face: both sides */
		CHECK((sp.t0 == 4.0f) && (sp.t1 == 6.0f));
		sp = mtl_hit_span(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0e30f);                    /* from behind the face: nothing */
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
		sp = mtl_hit_span(-5.0f, 0.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0e30f);                    /* along the face */
		CHECK((sp.t0 == 4.0f) && (sp.t1 == 6.0f));
		sp = mtl_hit_span(-5.0f, 2.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0e30f);                    /* beside the room */
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
		sp = mtl_hit_span(-5.0f, 0.0f, 1.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0e30f);                    /* over it */
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
		sp = mtl_hit_span(0.5f, 0.0f, 0.5f, 0.6f, 0.0f, -0.8f, 0.0f, 1.0e30f);                    /* an eye inside */
		CHECK((sp.t0 == 0.0f) && (fabsf(sp.t1 - 0.625f) < 1e-6f));
		sp = mtl_hit_span(0.0f, 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, 0.0f, nanf(""));
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
		sp = mtl_hit_span(nanf(""), 0.0f, 5.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0e30f);
		CHECK((sp.t0 == 0.0f) && (sp.t1 == 0.0f));
	}
}

int
main(void)
{
	test_hit();
	test_flash();
	test_out();
	test_late();
	test_setting();
	test_takes();
	test_file();
	test_order();
	test_crossed();
	test_run();
	test_shape();
	test_seed();
	test_box();
	test_noise();
	test_left();
	test_colour();
	test_burst();
	test_column();

	printf("rm_burst_test: %d passed, %d failed\n", checks - failures, failures);
	return failures ? 1 : 0;
}
