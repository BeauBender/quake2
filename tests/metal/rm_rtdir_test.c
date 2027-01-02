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
 * The host test of the RT-primary presentation's direct light (TASK188,
 * PM6 slice 1): rm_rtdir.c and common/mtl_rtdir_math.h, with no SDL, no
 * Metal and no game data. The mode's switch (RT-primary only), qrad3's
 * falloff and cone, what a shadow ray does at a face, the light the
 * resolve reads and its clamps, the kernel's text for the no-lightmap rule
 * with ten mutants it must refuse (test_no_lightmap_kernel) and the host's
 * bindings for it (test_host_binding), the fit's
 * samples, the fit itself and the frame it is taken from, the fixed
 * exposure, the lights a pixel takes past the cap, the lights' packing
 * and its intensity clamp, the style table, the view and the lines. Run
 * by tests/check-ref-metal.sh from the repository's top directory.
 *
 * =======================================================================
 */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/refresh/metal/header/rm_rtdir.h"
#include "../../src/client/refresh/metal/header/rm_rtgate.h"
#include "../../src/client/refresh/metal/common/mtl_gbuf_math.h"
#include "../../src/client/refresh/metal/common/mtl_shader_math.h"
#include "common/mtl_detail_math.h"   /* TASK432: by the include path, so that the check can put a mutant in its place */
#include "common/mtl_material_math.h" /* TASK451: likewise */

/* src/common/shared/shared.c, linked for rm_pure.c, prints through the engine */
void
Com_Printf(const char *msg, ...)
{
	(void)msg;
}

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

static int
near(double a, double b, double eps)
{
	return fabs(a - b) <= eps;
}

/* the term runs under RT-primary only: stock, enhanced and retro never trace it, whatever r_rt_direct reads */
static void
test_on(void)
{
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, 1, 1, 0) == 1);
	CHECK(rm_rtdir_on(RM_PRES_STOCK, 1, 1, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_ENHANCED, 1, 1, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RETRO, 1, 1, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, 0, 1, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, NAN, 1, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, 1, 0, 0) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, 1, 1, 1) == 0);
	CHECK(rm_rtdir_on(RM_PRES_RTPRIMARY, 1, 1, NAN) == 0);

	CHECK(rm_rtdir_show(0) == 0);
	CHECK(rm_rtdir_show(1) == RM_RTDIR_SHOW_DIRECT);
	CHECK(rm_rtdir_show(2.9f) == RM_RTDIR_SHOW_VIS);
	CHECK(rm_rtdir_show(3) == RM_RTDIR_SHOW_NOSHADOW);
	CHECK(rm_rtdir_show(4) == RM_RTDIR_SHOW_DLIGHTS);
	/* TASK189: the sky light's and the sun's terms alone */
	CHECK(rm_rtdir_show(5) == RM_RTDIR_SHOW_SKY && RM_RTDIR_SHOW_SKY == 5);
	CHECK(rm_rtdir_show(6.5f) == RM_RTDIR_SHOW_SUN && RM_RTDIR_SHOW_SUN == 6);
	/* slice 2: the bounce's term alone */
	CHECK(rm_rtdir_show(7.5f) == RM_RTDIR_SHOW_BOUNCE && RM_RTDIR_SHOW_BOUNCE == 7 && RM_RTDIR_SHOW_MAX == 7);
	CHECK(rm_rtdir_show(99) == RM_RTDIR_SHOW_MAX);
	CHECK(rm_rtdir_show(-1) == 0);
	CHECK(rm_rtdir_show(NAN) == 0);
	CHECK(rm_rtdir_show(INFINITY) == 0);
}

/* qrad3's GatherSampleLight: (intensity - dist) x dot, nothing at N.L 0.001 or below, nothing outside the cone */
static void
test_scale(void)
{
	CHECK(near(mtl_rtdir_scale(300, 100, 1, 1, MTL_RTDIR_NOSPOT), 200, 1e-4));
	CHECK(near(mtl_rtdir_scale(300, 100, 0.5f, 1, MTL_RTDIR_NOSPOT), 100, 1e-4));
	CHECK(mtl_rtdir_scale(300, 300, 1, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, 400, 1, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, 100, MTL_RTDIR_MIN_DOT, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, 100, 0.0011f, 1, MTL_RTDIR_NOSPOT) > 0);
	CHECK(mtl_rtdir_scale(300, 100, -1, 1, MTL_RTDIR_NOSPOT) == 0);
	/* a point light at any direction: -1 is still above NOSPOT */
	CHECK(mtl_rtdir_scale(300, 100, 1, -1, MTL_RTDIR_NOSPOT) > 0);
	/* a 10-degree cone: inside at 5 degrees, outside at 15 and on the edge */
	CHECK(mtl_rtdir_scale(300, 100, 1, (float)cos(5 * M_PI / 180), (float)cos(10 * M_PI / 180)) > 0);
	CHECK(mtl_rtdir_scale(300, 100, 1, (float)cos(15 * M_PI / 180), (float)cos(10 * M_PI / 180)) == 0);
	CHECK(mtl_rtdir_scale(300, 100, 1, 0.5f, 0.5f) == 0);
	CHECK(mtl_rtdir_scale(NAN, 100, 1, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, NAN, 1, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, 100, NAN, 1, MTL_RTDIR_NOSPOT) == 0);
	CHECK(mtl_rtdir_scale(300, 100, 1, NAN, MTL_RTDIR_NOSPOT) == 0);
}

/* a shadow ray passes water and translucent faces, the first MTL_RTDIR_LAYERS of them; anything else shadows */
static void
test_at(void)
{
	unsigned m;

	CHECK(mtl_rtdir_at(3, 0) == MTL_RTDIR_AT_PASS);
	CHECK(mtl_rtdir_at(5, 0) == MTL_RTDIR_AT_PASS);
	CHECK(mtl_rtdir_at(3, MTL_RTDIR_LAYERS - 1) == MTL_RTDIR_AT_PASS);
	CHECK(mtl_rtdir_at(3, MTL_RTDIR_LAYERS) == MTL_RTDIR_AT_SHADOW);
	CHECK(mtl_rtdir_at(5, MTL_RTDIR_LAYERS) == MTL_RTDIR_AT_SHADOW);

	/* TASK188 slice 3b: a model that carries the dynamic light passes its ray, up to the same layers */
	CHECK(mtl_rtdir_at(MTL_RTDIR_MAT_CARRIER, 0) == MTL_RTDIR_AT_PASS);
	CHECK(mtl_rtdir_at(MTL_RTDIR_MAT_CARRIER, MTL_RTDIR_LAYERS) == MTL_RTDIR_AT_SHADOW);

	for (m = 0; m < 256; m++)
	{
		if ((m != 3) && (m != 5) && (m != MTL_RTDIR_MAT_CARRIER))
		{
			CHECK(mtl_rtdir_at(m, 0) == MTL_RTDIR_AT_SHADOW);
		}
	}
}

/* the light the resolve reads: raw x exposure, its strongest channel at most 1 and the others with it, 0 for NaN, alpha 1 */
static void
test_light(void)
{
	mtl_rgba_t c = mtl_rtdir_light(0.25f, 0.5f, 0.125f, 2, 1.0f);

	CHECK(near(c.r, 0.5, 1e-6) && near(c.g, 1.0, 1e-6) && near(c.b, 0.25, 1e-6) && (c.a == 1.0f));
	c = mtl_rtdir_light(0.75f, 3, -1, 2, 1.0f);
	CHECK(near(c.r, 0.25, 1e-6) && (c.g == 1.0f) && (c.b == 0.0f));
	c = mtl_rtdir_light(NAN, 0.5f, 0.5f, 1, 1.0f);
	CHECK((c.r == 0.0f) && near(c.g, 0.5, 1e-6));
	c = mtl_rtdir_light(0.5f, 0.5f, 0.5f, NAN, 1.0f);
	CHECK((c.r == 0.0f) && (c.g == 0.0f) && (c.b == 0.0f) && (c.a == 1.0f));
	c = mtl_rtdir_light(0, 0, 0, 16, 1.0f);
	CHECK((c.r == 0.0f) && (c.g == 0.0f) && (c.b == 0.0f));
}

/* the occurrences of needle in text[0, len) */
static int
count_in(const char *text, size_t len, const char *needle)
{
	const size_t nl = strlen(needle);
	size_t i;
	int n = 0;

	for (i = 0; nl && (i + nl <= len); i++)
	{
		if (!memcmp(text + i, needle, nl))
		{
			n++;
			i += nl - 1;
		}
	}

	return n;
}

static int
ident_char(char c)
{
	return ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) || (c == '_');
}

/* the occurrences of the identifier word in text[0, len), as a whole word */
static int
words_in(const char *text, size_t len, const char *word)
{
	const size_t wl = strlen(word);
	size_t i;
	int n = 0;

	for (i = 0; wl && (i + wl <= len); i++)
	{
		if (!memcmp(text + i, word, wl) && ((i == 0) || !ident_char(text[i - 1])) &&
			((i + wl == len) || !ident_char(text[i + wl])))
		{
			n++;
			i += wl - 1;
		}
	}

	return n;
}

/* the text with its comments taken out (no string literal in the kernel's file holds a comment mark) */
static void
strip_comments(const char *in, char *out, size_t cap)
{
	size_t o = 0;

	while (*in && (o + 1 < cap))
	{
		if ((in[0] == '/') && (in[1] == '*'))
		{
			const char *e = strstr(in + 2, "*/");

			in = e ? e + 2 : in + strlen(in);
		}
		else if ((in[0] == '/') && (in[1] == '/'))
		{
			while (*in && (*in != '\n'))
			{
				in++;
			}
		}
		else
		{
			out[o++] = *in++;
		}
	}

	out[o] = 0;
}

/* a function's parameter list and body in text, found by the head of its definition */
typedef struct
{
	const char *params;
	size_t nparams;
	const char *body;
	size_t nbody;
} fn_t;

/* the span from the opening bracket at p to its match; 0 when it does not close */
static size_t
matched(const char *p, char open, char close)
{
	size_t i;
	int depth = 0;

	for (i = 0; p[i]; i++)
	{
		if (p[i] == open)
		{
			depth++;
		}
		else if ((p[i] == close) && (--depth == 0))
		{
			return i + 1;
		}
	}

	return 0;
}

/* 1 when the definition headed head (its return type, a newline, its name and "(") is in text exactly once */
static int
find_fn(const char *text, const char *head, fn_t *f)
{
	const char *p = strstr(text, head), *b;

	memset(f, 0, sizeof(*f));

	if (!p || strstr(p + 1, head))
	{
		return 0;
	}

	p += strlen(head) - 1;
	f->params = p;
	f->nparams = matched(p, '(', ')');
	b = f->nparams ? strchr(p + f->nparams, '{') : NULL;

	if (!b)
	{
		return 0;
	}

	f->body = b;
	f->nbody = matched(b, '{', '}');
	return f->nbody != 0;
}

/* text[0, len) with its spaces, tabs and newlines taken out, in out; its length */
static size_t
squeeze(const char *text, size_t len, char *out, size_t cap)
{
	size_t i, o = 0;

	for (i = 0; (i < len) && text[i] && (o + 1 < cap); i++)
	{
		if ((text[i] != ' ') && (text[i] != '\t') && (text[i] != '\n') && (text[i] != '\r'))
		{
			out[o++] = text[i];
		}
	}

	out[o] = 0;
	return o;
}

/* a pin's verdict: it holds, the text differs, or the text differs in its whitespace alone */
enum { PIN_OK, PIN_BROKEN, PIN_SPACE };

/* the rule's message, told that a whitespace-only mismatch is still one */
#define PIN_WHY(r, why) (((r) == PIN_SPACE) ? why " (reformatted? the pin is exact)" : why)

/* needle in text[0, len) exactly n times; PIN_SPACE when it is there n times once both lose their whitespace */
static int
pin_count(const char *text, size_t len, const char *needle, int n)
{
	static char st[65536], sn[4096];
	size_t lt, ln;

	if (count_in(text, len, needle) == n)
	{
		return PIN_OK;
	}

	lt = squeeze(text, len, st, sizeof(st));
	ln = squeeze(needle, strlen(needle), sn, sizeof(sn));
	return (ln && (count_in(st, lt, sn) == n)) ? PIN_SPACE : PIN_BROKEN;
}

/* text[0, len) is pin exactly; PIN_SPACE when the two differ in their whitespace alone */
static int
pin_is(const char *text, size_t len, const char *pin)
{
	static char st[65536], sp[65536];
	size_t lt, lp;

	if ((len == strlen(pin)) && !strncmp(text, pin, len))
	{
		return PIN_OK;
	}

	lt = squeeze(text, len, st, sizeof(st));
	lp = squeeze(pin, strlen(pin), sp, sizeof(sp));
	return ((lt == lp) && !memcmp(st, sp, lt)) ? PIN_SPACE : PIN_BROKEN;
}

/* the worse of two verdicts */
static int
pin_and(int a, int b)
{
	return (a == PIN_BROKEN) || (b == PIN_BROKEN) ? PIN_BROKEN : ((a == PIN_SPACE) || (b == PIN_SPACE) ? PIN_SPACE : PIN_OK);
}

/* the kernel's parameters, whole: seven textures, the six buffers it reads and its position */
#define KERNEL_PARAMS \
	"(depth2d<float, access::read> depth [[texture(0)]],\n" \
	"\t\ttexture2d<float, access::read> normal [[texture(1)]],\n" \
	"\t\ttexture2d<uint, access::read> mat [[texture(2)]],\n" \
	"\t\ttexture2d<float, access::read> lm [[texture(3)]],\n" \
	"\t\ttexture2d<float, access::read> base [[texture(4)]],\n" \
	"\t\ttexture2d<float, access::write> vis_out [[texture(5)]],\n" \
	"\t\ttexture2d<float, access::write> light_out [[texture(6)]],\n" \
	"\t\tconstant rm_rtdir_view &v [[buffer(0)]],\n" \
	"\t\tconstant packed_float3 *styles [[buffer(1)]],\n" \
	"\t\tinstance_acceleration_structure ias [[buffer(2)]],\n" \
	"\t\tdevice const uint *inst [[buffer(3)]],\n" \
	"\t\tdevice const uchar *tmat [[buffer(4)]],\n" \
	"\t\tconstant uint &ntris [[buffer(5)]],\n" \
	"\t\tdevice atomic_uint *counts [[buffer(6)]],\n" \
	"\t\tdevice const uint *grid [[buffer(7)]],\n" \
	"\t\tdevice const rm_rtdir_light *lights [[buffer(9)]],\n" \
	"\t\tconstant rm_rtdir_dlight *dl [[buffer(10)]],\n" \
	"\t\tdevice const uint *self [[buffer(11)]],\n" \
	"\t\tdevice const ushort *tile [[buffer(12)]],\n" \
	"\t\ttexture2d_array<float> atlas [[texture(7)]],\n" \
	"\t\tdevice const float4 *verts [[buffer(13)]],\n" \
	"\t\tdevice const uint *idx [[buffer(14)]],\n" \
	"\t\tconstant rm_rtdir_geom &g [[buffer(15)]],\n" \
	"\t\tdevice const uint *brec [[buffer(16)]],\n" \
	"\t\tuint2 px [[thread_position_in_grid]])"

/* the traced light, the whole statement */
/* rm_rtdir_direct's parameter list, whole (TASK188 slice 2): no texture, no buffer but the scene's and the lights */
#define DIRECT_PARAMS \
	"(constant rm_rtdir_view &v, float3 p, float3 n, constant packed_float3 *styles,\n" \
	"\t\tinstance_acceleration_structure ias, device const uint *inst, device const uchar *tmat, uint ntris,\n" \
	"\t\tdevice const rm_rtdir_light *lights, device const uint *grid, constant rm_rtdir_dlight *dl,\n" \
	"\t\tdevice const uint *self, thread rm_rtdir_tally &t)"

#define KERNEL_RAW \
	"const float3 raw = world ? rm_rtdir_direct(v, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f), styles, ias,\n" \
	"\t\t\tinst, tmat, ntris, lights, grid, dl, self, t) : float3(0.0f);"

/* the kernel body's reads, each once and no other: the material, depth and normal, and base on a pixel not traced */
static const char *const kernel_reads[] = { "mat.read(px)", "depth.read(px)", "normal.read(px)", "base.read(px)" };

/* the file's macros, each once and no other (the counts' slots) */
static const char *const kernel_defines[] = {
	"#define RM_RTDIR_C_WORLD 0\n", "#define RM_RTDIR_C_INRANGE 1\n", "#define RM_RTDIR_C_RAYS 2\n",
	"#define RM_RTDIR_C_LIT 3\n", "#define RM_RTDIR_C_FIT_LM 4\n", "#define RM_RTDIR_C_FIT_RAW 5\n",
	"#define RM_RTDIR_C_FIT_N 6\n", "#define RM_RTDIR_C_INRANGE_HI 7\n", "#define RM_RTDIR_C_RAYS_HI 8\n",
	"#define RM_RTDIR_C_LIT_HI 9\n", "#define RM_RTDIR_C_CAPPED 10\n", "#define RM_RTDIR_C_SKY_RAYS 11\n",
	"#define RM_RTDIR_C_SKY_HITS 12\n", "#define RM_RTDIR_C_SUN_RAYS 13\n", "#define RM_RTDIR_C_SUN_LIT 14\n",
	"#define RM_RTDIR_C_BOUNCE_RAYS 15\n", "#define RM_RTDIR_C_BOUNCE_HITS 16\n",
};

/* TASK414: the cell of the point in rm_rtdir_direct, the whole statement: the point's own axes, the grid's first seven words */
#define KERNEL_CELL \
	"\tconst uint cell = mtl_rtdir_grid_cell(p.x, p.y, p.z, as_type<float>(grid[0]), as_type<float>(grid[1]),\n" \
	"\t\t\tas_type<float>(grid[2]), as_type<float>(grid[3]), grid[4], grid[5], grid[6]);\n"

/* TASK419: the end of rm_rtdir_direct's first loop: a light kept by its contribution times its colour and style */
#define KERNEL_KEEP \
	"\t\tt.inrange++;\n" \
	"\n" \
	"\t\t\n" \
	"\t\tconst float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]);\n" \
	"\n" \
	"\t\ts *= mtl_rtdir_top(c.r, c.g, c.b);\n" \
	"\n" \
	"\t\tif (s > 0.0f)\n" \
	"\t\t{\n" \
	"\t\t\tmtl_rtdir_keep(&k, i, s);\n" \
	"\t\t}\n" \
	"\t}\n" \
	"\n"

/*
 * TASK188 slice 3, TASK419: rm_rtdir_direct from its ranked candidates to
 * the cap, whole, so nothing stands between the state's start and the
 * walk: traced strongest first under mtl_rtdir_walk's bound, each one's
 * weight before its ray, one shadow ray each, and a light counted toward
 * the MTL_RTDIR_MAX_TRACED only once its ray reached it
 */
#define KERNEL_WALK \
	"\tmtl_rtdir_keep_rank(&k);\n" \
	"\n" \
	"\tmtl_rtdir_walk_t st = mtl_rtdir_begin();\n" \
	"\tconst float shown = (v.bounce.y > 0.0f) ? v.bounce.y : v.exposure;\n" \
	"\n" \
	"\tfor (uint j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)\n" \
	"\t{\n" \
	"\t\t\n" \
	"\t\tconst float w = (v.show < 2u) ? mtl_rtdir_weight(&k, j, st.found, shown) : 1.0f;\n" \
	"\n" \
	"\t\tif (!(w > 0.0f))\n" \
	"\t\t{\n" \
	"\t\t\tst.cut = 1u;\n" \
	"\t\t\tbreak;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tconst rm_rtdir_light l = lights[k.i[j]];\n" \
	"\n" \
	"\t\tif (v.show != 3u)\n" \
	"\t\t{\n" \
	"\t\t\tconst float3 to = l.pos.xyz - o;\n" \
	"\t\t\tconst float len = length(to);\n" \
	"\n" \
	"\t\t\tt.rays++;\n" \
	"\n" \
	"\t\t\tif ((len > 1.0f) && (rm_rtdir_seen_of(ray(o, to / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, 0u,\n" \
	"\t\t\t\t\tmtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < 0.5f))\n" \
	"\t\t\t{\n" \
	"\t\t\t\tcontinue;\n" \
	"\t\t\t}\n" \
	"\n" \
	"\t\t\tt.lit++;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tconst float3 c = l.color.rgb * float3(styles[(uint)l.color.w & 255u]);\n" \
	"\t\tconst float3 add = w * k.s[j] * (c / mtl_rtdir_top(c.r, c.g, c.b));\n" \
	"\n" \
	"\t\tmtl_rtdir_found(&st, add.r, add.g, add.b);\n" \
	"\t\traw += add;\n" \
	"\t}\n" \
	"\n" \
	"\tt.capped = mtl_rtdir_capped(k.capped, st);\n"

/*
 * TASK188 slice 3b: the dynamic lights' term, whole: under its own bound
 * (mtl_rtdir_dlight_walk), its rule (rm_rtdir_move, gl1's radius rule but for a ball of fire, TASK453, and a laser, TASK454), one
 * shadow ray each that passes the model carrying the light, and its
 * colour; and the three terms' sum, the dynamic lights alone under view 4
 */
#define KERNEL_DYN \
	"\tfor (uint i = 0; mtl_rtdir_dlight_walk(i, v.ndlights); i++)\n" \
	"\t{\n" \
	"\t\tconst rm_rtdir_dlight d = dl[i];\n" \
	"\t\tconst float a = rm_rtdir_move(d, p, n);\n" \
	"\t\tconst float3 at = rm_rtdir_move_at(d, p, n);\n" \
	"\n" \
	"\t\tif (!(a > 0.0f))\n" \
	"\t\t{\n" \
	"\t\t\tcontinue;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tt.inrange++;\n" \
	"\n" \
	"\t\tif (v.show != 3u)\n" \
	"\t\t{\n" \
	"\t\t\tconst float3 to = at - o;\n" \
	"\t\t\tconst float len = length(to);\n" \
	"\n" \
	"\t\t\tt.rays++;\n" \
	"\n" \
	"\t\t\tif ((len > 1.0f) &&\n" \
	"\t\t\t\t(rm_rtdir_seen_of(ray(o, to / len, 0.0f, len - 1.0f), ias, inst, tmat, ntris, mtl_rtdir_dlight_bit(i),\n" \
	"\t\t\t\t\tmtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < 0.5f))\n" \
	"\t\t\t{\n" \
	"\t\t\t\tcontinue;\n" \
	"\t\t\t}\n" \
	"\n" \
	"\t\t\tt.lit++;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tsum += a * d.color.rgb;\n" \
	"\t}\n"

#define KERNEL_TERMS \
	"\t{\n" \
	"\t\tconst float3 dyn = rm_rtdir_dyn(v, p, n, o, ias, inst, tmat, ntris, dl, t);\n" \
	"\t\tconst float3 own = ((v.show == 3u) || (v.show == 4u)) ? float3(0.0f) :\n" \
	"\t\t\t\trm_rtdir_own(v, p, ias, inst, tmat, ntris, self) * float3(styles[0]);\n" \
	"\n" \
	"\t\treturn ((v.show == 4u) ? dyn : (raw + dyn + own)) * MTL_RTDIR_UNIT;\n" \
	"\t}\n"

/* the own light's lookup: the triangle's word, inside the table, through mtl_rtdir_self */
#define KERNEL_OWN \
	"\t\tif (mtl_rtdir_at(m, hop) != MTL_RTDIR_AT_PASS)\n" \
	"\t\t{\n" \
	"\t\t\tconst mtl_rgba_t c = mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u);\n" \
	"\n" \
	"\t\t\treturn float3(c.r, c.g, c.b);\n" \
	"\t\t}\n"

/* the world's write (TASK189: with the sky light and the sun, rm_rtdir_out_open; slice 2: and the bounce) */
#define KERNEL_WRITE "light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);"

#define KERNEL_WORLD_BRANCH \
	"\t\tif (world)\n" \
	"\t\t{\n" \
	"\t\t\t" KERNEL_WRITE "\n" \
	"\t\t\tvis_out.write(rm_rtdir_vis(v.show, t), px);\n" \
	"\t\t}\n" \
	"\t\telse\n" \
	"\t\t{\n" \
	"\t\t\tlight_out.write(base.read(px), px);\n" \
	"\t\t\tvis_out.write(float4(0.0f), px);\n" \
	"\t\t}\n"

#define KERNEL_FIT_SAMPLE \
	"{\n" \
	"\tconst float4 lms = lm.read(px);\n" \
	"\n" \
	"\treturn uint2(mtl_rtdir_q(lms.r, lms.g, lms.b), mtl_rtdir_q(raw.r, raw.g, raw.b));\n" \
	"}"

#define KERNEL_OUT \
	"{\n" \
	"\tconst mtl_rgba_t c = mtl_rtdir_light(raw.r, raw.g, raw.b, exposure, lim);\n" \
	"\n" \
	"\treturn float4(c.r, c.g, c.b, c.a);\n" \
	"}"

/*
 * The plan's section 6, item 5, in the kernel's text (src) with its
 * comments taken out: no world pixel's light reads the lightmap. The
 * traced light comes from rm_rtdir_direct, which takes no texture; it is
 * held in a const raw that the kernel names three times (its definition,
 * the fit's sample, the world's write); the lightmap texture lm is read
 * once, in rm_rtdir_fit_sample, which takes raw by value and returns the
 * two quantized values the frame's sums take; the world branch writes
 * rm_rtdir_out of raw and the exposure, and only the other branch writes
 * base. NULL when it holds, else the first rule broken.
 */
static const char *
kernel_broken(const char *src)
{
	static char text[65536];
	fn_t k, dir, fit, out;
	size_t i;
	int r;

	strip_comments(src, text, sizeof(text));

	/* no name is built out of others, and no macro but the counts' slots stands for anything */
	if (count_in(text, strlen(text), "##"))
	{
		return "the file pastes tokens (##)";
	}

	r = (count_in(text, strlen(text), "#define") == (int)(sizeof(kernel_defines) / sizeof(kernel_defines[0]))) ?
		PIN_OK : PIN_BROKEN;

	for (i = 0; i < sizeof(kernel_defines) / sizeof(kernel_defines[0]); i++)
	{
		r = pin_and(r, pin_count(text, strlen(text), kernel_defines[i], 1));
	}

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "the file defines a macro beyond the counts' slots");
	}

	if (!find_fn(text, "kernel void\nrm_rtdir_trace(", &k))
	{
		return "the kernel rm_rtdir_trace is not defined once";
	}

	/* the kernel's inputs: the seven textures and the buffers it has, no other */
	if ((r = pin_is(k.params, k.nparams, KERNEL_PARAMS)) != PIN_OK)
	{
		return PIN_WHY(r, "the kernel's parameters are not its known seven textures and buffers");
	}

	/* what the kernel's body reads: the four known reads, once each, and no other */
	r = (count_in(k.body, k.nbody, ".read(") == (int)(sizeof(kernel_reads) / sizeof(kernel_reads[0]))) ? PIN_OK :
		PIN_BROKEN;

	for (i = 0; i < sizeof(kernel_reads) / sizeof(kernel_reads[0]); i++)
	{
		r = pin_and(r, pin_count(k.body, k.nbody, kernel_reads[i], 1));
	}

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "the kernel's body reads beyond the material, depth, normal and base");
	}

	if (!find_fn(text, "static float3\nrm_rtdir_direct(", &dir))
	{
		return "rm_rtdir_direct is not defined once";
	}

	if (!find_fn(text, "static uint2\nrm_rtdir_fit_sample(", &fit))
	{
		return "rm_rtdir_fit_sample is not defined once";
	}

	if (!find_fn(text, "static float4\nrm_rtdir_out(", &out))
	{
		return "rm_rtdir_out is not defined once";
	}

	/*
	 * TASK188 slice 2: the point lights and the emissive faces come in one
	 * buffer, read twice (the loop's record and the kept one's), through the
	 * reach test and the dispatch, and nothing else enters the trace: its
	 * parameters are pinned whole.
	 */
	if ((r = pin_is(dir.params, dir.nparams, DIRECT_PARAMS)) != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_direct's parameters are not the view, the point, the styles, the scene and the lights");
	}

	r = pin_and(pin_count(dir.body, dir.nbody, "const rm_rtdir_light l = lights[i];", 1),
		pin_count(dir.body, dir.nbody, "const rm_rtdir_light l = lights[k.i[j]];", 1));
	r = pin_and(r, pin_count(dir.body, dir.nbody, "if (!mtl_rtdir_reach(l.pos.w, dist, l.spot.w))", 1));
	r = pin_and(r, pin_count(dir.body, dir.nbody,
		"s = mtl_rtdir_contrib(l.pos.w, dist, dot(n, dir), -dot(dir, l.spot.xyz), l.spot.w);", 1));

	if ((r != PIN_OK) || (count_in(dir.body, dir.nbody, "lights[") != 2) || (words_in(dir.body, dir.nbody, "lights") != 2))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN, "rm_rtdir_direct's lights are not the buffer's two reads, its reach and its dispatch");
	}

	/*
	 * TASK414: the first loop is the walk over the lights of the point's
	 * cell, each line of it once: the cell of the point as it is, the end
	 * read from the word after the cell's, the words below that end, the
	 * light a word names, and the stop past the view's lights. The grid is
	 * read in those ten places and no other.
	 */
	r = pin_and(pin_count(dir.body, dir.nbody, KERNEL_CELL, 1),
		pin_count(dir.body, dir.nbody, "\tconst uint cend = grid[MTL_RTDIR_GRID_HEAD + cell + 1u];\n", 1));
	r = pin_and(r, pin_count(dir.body, dir.nbody, "\tfor (uint q = grid[MTL_RTDIR_GRID_HEAD + cell]; q < cend; q++)\n", 1));
	r = pin_and(r, pin_count(dir.body, dir.nbody, "\t\tconst uint i = grid[q];\n", 1));
	r = pin_and(r, pin_count(dir.body, dir.nbody, "\t\tif (!(i < v.nlights))\n\t\t{\n\t\t\tbreak;\n\t\t}\n", 1));

	if ((r != PIN_OK) || (count_in(dir.body, dir.nbody, "grid[") != 10) || (words_in(dir.body, dir.nbody, "grid") != 10) ||
		(words_in(dir.body, dir.nbody, "cell") != 3) || (words_in(dir.body, dir.nbody, "cend") != 2) ||
		(words_in(dir.body, dir.nbody, "q") != 4) || (count_in(dir.body, dir.nbody, "break;") != 2))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN,
			"rm_rtdir_direct's first loop is not the walk over the lights of the point's cell, inside the view's lights");
	}

	/*
	 * TASK188 slice 3: the candidates kept once each in the first loop, by
	 * their strength (TASK419); from there the rank, the walk and the cap
	 * whole; the one shadow ray of the file inside it (no ray before the
	 * bound); the walk's state and the candidates touched nowhere else.
	 */
	r = pin_and(pin_count(dir.body, dir.nbody, KERNEL_WALK, 1),
		pin_count(dir.body, dir.nbody, KERNEL_KEEP, 1));

	if ((r != PIN_OK) || (count_in(text, strlen(text), "rm_rtdir_seen_of(") != 4) ||
		(count_in(text, strlen(text), "rm_rtdir_seen(") != 1) ||
		(count_in(dir.body, dir.nbody, "mtl_rtdir_keep(") != 1) ||
		(count_in(dir.body, dir.nbody, "mtl_rtdir_keep_rank(") != 1) || (words_in(dir.body, dir.nbody, "st") != 6) ||
		(count_in(dir.body, dir.nbody, "k.n") != 2) || (count_in(dir.body, dir.nbody, "k.s") != 1))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN,
			"rm_rtdir_direct's walk is not its candidates traced strongest first, one ray each, under the bound");
	}

	/*
	 * TASK188 slice 3b: the dynamic lights' term whole, its walk the one of
	 * the file, its ray the file's third; the own light's lookup whole; the
	 * three terms summed once, each function called once
	 */
	{
		fn_t dyn, own;

		if (!find_fn(text, "static float3\nrm_rtdir_dyn(", &dyn) || !find_fn(text, "static float3\nrm_rtdir_own(", &own))
		{
			return "rm_rtdir_dyn or rm_rtdir_own is not defined once";
		}

		r = pin_count(dyn.body, dyn.nbody, KERNEL_DYN, 1);

		if ((r != PIN_OK) || (count_in(text, strlen(text), "mtl_rtdir_dlight_walk(") != 1) ||
			(count_in(dyn.body, dyn.nbody, "rm_rtdir_seen_of(") != 1) || (count_in(text, strlen(text), "rm_rtdir_dyn(") != 2) ||
			(count_in(text, strlen(text), "dl[") != 1))
		{
			return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN,
				"rm_rtdir_dyn is not the dynamic lights by gl1's rule, one ray each, under their bound");
		}

		/* TASK188 slice 3c: the sum a check of its own, so a mutant of it is refused for its own reason */
		if ((r = pin_count(dir.body, dir.nbody, KERNEL_TERMS, 1)) != PIN_OK)
		{
			return PIN_WHY(r, "rm_rtdir_direct does not sum its three terms once (the own light's ray not under views 3 and 4)");
		}

		r = pin_count(own.body, own.nbody, KERNEL_OWN, 1);

		if ((r != PIN_OK) || (count_in(text, strlen(text), "rm_rtdir_own(") != 2) ||
			(count_in(text, strlen(text), "mtl_rtdir_self(") != 1) || (count_in(text, strlen(text), "self[") != 1))
		{
			return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN, "rm_rtdir_own is not the face's own light from its triangle's word");
		}
	}

	/* the traced light: no texture in reach */
	if (count_in(dir.params, dir.nparams, "texture") || count_in(dir.body, dir.nbody, ".read(") ||
		words_in(dir.body, dir.nbody, "lm") || words_in(dir.body, dir.nbody, "base") ||
		words_in(dir.body, dir.nbody, "fit"))
	{
		return "rm_rtdir_direct reaches a texture or the fit";
	}

	/* the lightmap: the kernel's parameter, its one use (the fit's call), the fit's parameter and its read */
	if ((words_in(text, strlen(text), "lm") != 4) || (count_in(text, strlen(text), "lm.read(") != 1) ||
		(words_in(k.params, k.nparams, "lm") != 1) || (words_in(k.body, k.nbody, "lm") != 1) ||
		(count_in(k.body, k.nbody, "rm_rtdir_fit_sample(lm, px, raw)") != 1))
	{
		return "the lightmap is named outside the fit's sample";
	}

	r = pin_and(pin_is(fit.params, fit.nparams, "(texture2d<float, access::read> lm, uint2 px, float3 raw)"),
		pin_is(fit.body, fit.nbody, KERNEL_FIT_SAMPLE));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_fit_sample is not the fit's sample alone");
	}

	r = pin_and(pin_is(out.params, out.nparams, "(float3 raw, float exposure, float lim)"), pin_is(out.body, out.nbody, KERNEL_OUT));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_out is not mtl_rtdir_light of the traced light");
	}

	/* raw: defined const from the trace, the whole statement, named by the fit's sample and the world's write, nowhere else */
	if ((r = pin_count(k.body, k.nbody, KERNEL_RAW, 1)) != PIN_OK)
	{
		return PIN_WHY(r, "the kernel's raw is not the traced light alone");
	}

	if (words_in(k.body, k.nbody, "raw") != 3)
	{
		return "the kernel's raw is not the traced light alone";
	}

	/* the fit's values: defined once, into the frame's sums only */
	if ((count_in(k.body, k.nbody, "const uint2 fit = ") != 1) || (words_in(k.body, k.nbody, "fit") != 3) ||
		(count_in(k.body, k.nbody, "simd_sum(fit.x)") != 1) || (count_in(k.body, k.nbody, "simd_sum(fit.y)") != 1))
	{
		return "the fit's values go somewhere but the frame's sums";
	}

	/* the light out: the world branch from the traced light, base on every other pixel */
	if ((r = pin_count(k.body, k.nbody, KERNEL_WORLD_BRANCH, 1)) != PIN_OK)
	{
		return PIN_WHY(r, "the world branch is not the traced light's single write");
	}

	if ((count_in(text, strlen(text), "light_out.write(") != 2) ||
		(words_in(k.body, k.nbody, "base") != 1) || (words_in(text, strlen(text), "base") != 2))
	{
		return "the world branch is not the traced light's single write";
	}

	if ((count_in(text, strlen(text), "for (int layer = 0; layer <= MTL_RTDIR_LAYERS; layer++)") != 1) ||
		(count_in(text, strlen(text), "if (mtl_rtdir_at(m, layer) != MTL_RTDIR_AT_PASS)") != 1))
	{
		return "the shadow ray's layer walk changed";
	}

	return NULL;
}

/* src with the first occurrence of from replaced by to, in out; 0 when from is not in src */
static int
mutate(const char *src, const char *from, const char *to, char *out, size_t cap)
{
	const char *p = strstr(src, from);
	const size_t a = p ? (size_t)(p - src) : 0, fl = strlen(from), tl = strlen(to);

	if (!p || (strlen(src) - fl + tl + 1 > cap))
	{
		return 0;
	}

	memcpy(out, src, a);
	memcpy(out + a, to, tl);
	strcpy(out + a + tl, p + fl);
	return 1;
}

/* a file of the tree, read whole into buf; 0 when it cannot be */
static int
read_file(const char *path, char *buf, size_t cap)
{
	FILE *f = fopen(path, "rb");
	size_t len;
	int ok;

	if (!f)
	{
		return 0;
	}

	len = fread(buf, 1, cap - 1, f);
	ok = !ferror(f) && (len < cap - 1);
	fclose(f);
	buf[len] = 0;
	return ok;
}

/*
 * TASK432: rm_rtdir.metal as its own unit compiles it, in place: without
 * the lines under #ifdef RM_RTDIR_DETAIL_TU, and without the calls of
 * RM_RTDIR_BUMP and RM_RTDIR_SHINE, which are nothing there. So every pin below holds the stock
 * kernel to what it was. What the detail's unit has more goes to detail
 * (NULL: nowhere), of 65536 bytes. 0 when the two are not told apart.
 */
static int
stock_unit(char *src, char *detail)
{
	static const char call[] = " RM_RTDIR_BUMP(";
	char *in = src, *out = src, *p;
	int mode = 0, blocks = 0;   /* 1 in the detail's lines, 2 in those of its #else, 3 in an #ifndef's */

	while (*in)
	{
		char *end = strchr(in, '\n');
		const size_t n = end ? (size_t)(end - in) + 1 : strlen(in);

		if (!mode && !strncmp(in, "#ifdef RM_RTDIR_DETAIL_TU\n", n))
		{
			mode = 1;
			blocks++;
		}
		else if (!mode && !strncmp(in, "#ifndef RM_RTDIR_DETAIL_TU\n", n))
		{
			mode = 3;
		}
		else if (mode && !strncmp(in, "#endif", 6))
		{
			mode = 0;
		}
		else if ((mode == 1) && !strncmp(in, "#else\n", n))
		{
			mode = 2;
		}
		else if (!mode && !strncmp(in + strspn(in, "\t"), "RM_RTDIR_SHINE(", 15))
		{
			/* a whole line, nothing in the stock unit */
		}
		else if (mode == 1)
		{
			if (detail)
			{
				memcpy(detail, in, n);
				detail += n;
			}
		}
		else if ((mode != 2) || (strncmp(in, "#define RM_RTDIR_BUMP(dir)\n", n) && strncmp(in, "#define RM_RTDIR_SHINE(sum, e, dir)\n", n)))
		{
			memmove(out, in, n);
			out += n;
		}

		in += n;
	}

	*out = 0;

	if (detail)
	{
		*detail = 0;
	}

	while ((p = strstr(src, call)) != NULL)
	{
		char *e = strstr(p, ");\n");

		if (!e)
		{
			return 0;
		}

		memmove(p, e + 1, strlen(e + 1) + 1);
	}

	return !mode && (blocks > 0) && !strstr(src, "RM_RTDIR_BUMP") && !strstr(src, "RM_RTDIR_SHINE") && !strstr(src, "RM_RTDIR_DETAIL_TU");
}

/*
 * TASK451: the arithmetic of a wall's shine by its class
 * (common/mtl_material_math.h), each rule with a line of its own. The
 * mutants that leave one out are in tests/check-ref-metal.sh.
 */
static void
test_material(void)
{
	static const float nan_f = NAN;
	int code_good = 1, bits_good = 1, wear_good = 1, stain_good = 1, polish_good = 1, far_good = 1, dirt_good = 1;
	int width_good = 1, keep_good = 1, slant_good = 1, mirror_good = 1, top_good = 1;
	float was;
	int i, w;

	/* the three codes are no tilt's (4 to 253) and no wall's with nothing (0 and 255), and each names its width */
	for (i = 0; i < 256; i++)
	{
		const float a = (float)i / 255.0f;

		code_good = code_good && (mtl_material_width(a) == (((i >= 1) && (i <= 3)) ? i - 1 : -1));
		/* the polish has all 8 bits: each byte is read back as it was written */
		bits_good = bits_good && (fabsf(mtl_material_pack(a) - a) < 1.0e-6f) && (fabsf(mtl_material_unpack(mtl_material_pack(a)) - a) < 1.0e-6f);
	}

	for (i = 0; i < 125; i++)
	{
		const float t = (float)(i - 62) / 62.0f;

		code_good = code_good && (mtl_material_width(mtl_detail_pack(t, 0)) == -1) && (mtl_material_width(mtl_detail_pack(t, 1)) == -1);
	}

	for (w = MTL_MATERIAL_WIDE; w <= MTL_MATERIAL_NARROW; w++)
	{
		code_good = code_good && (mtl_material_width(mtl_material_code(w)) == w) && (mtl_material_code(w) * 255.0f > 0.5f) &&
			(mtl_material_code(w) * 255.0f < 3.5f);
	}

	code_good = code_good && (mtl_material_width(mtl_material_code(-5)) == MTL_MATERIAL_WIDE) && (mtl_material_width(mtl_material_code(9)) == MTL_MATERIAL_NARROW);
	bits_good = bits_good && (mtl_material_pack(-1.0f) == 0.0f) && (mtl_material_pack(7.0f) == 1.0f) && (mtl_material_pack(0.001f) == 0.0f);

	/* the wear: 0 as the surroundings, more the lighter, within -1 and 1, and never what is no number */
	wear_good = wear_good && (mtl_material_wear(0.3f, 0.3f) == 0.0f) && (mtl_material_wear(0.0f, 0.0f) == 0.0f);
	wear_good = wear_good && (mtl_material_wear(0.6f, 0.3f) == 1.0f) && (mtl_material_wear(1.0f, 0.001f) == 1.0f);
	wear_good = wear_good && (mtl_material_wear(0.0f, 0.3f) == -1.0f) && (mtl_material_wear(nan_f, 0.3f) == -1.0f) && (mtl_material_wear(0.3f, nan_f) == -1.0f);

	for (i = 0, was = -2.0f; i <= 100; i++)
	{
		const float v = mtl_material_wear((float)i / 100.0f, 0.5f);

		wear_good = wear_good && (v >= was) && (v >= -1.0f) && (v <= 1.0f);
		was = v;
	}

	wear_good = wear_good && (mtl_material_wear(0.55f, 0.5f) > 0.0f) && (mtl_material_wear(0.55f, 0.5f) < 1.0f) && (mtl_material_wear(0.45f, 0.5f) < 0.0f);

	/* the wear's ends have a slope and no edge: -1, 0 and 1 stay, it never turns back, and next to 1 it hardly changes */
	{
		int ease_good = (mtl_material_ease(0.0f) == 0.0f) && (mtl_material_ease(1.0f) == 1.0f) && (mtl_material_ease(-1.0f) == -1.0f) &&
			(mtl_material_ease(3.0f) == 1.0f) && (mtl_material_ease(-3.0f) == -1.0f) && (mtl_material_ease(nan_f) == -1.0f);

		for (i = 0, was = -2.0f; i <= 200; i++)
		{
			const float v = mtl_material_ease((float)(i - 100) / 100.0f);

			ease_good = ease_good && (v > was) && (v >= -1.0f) && (v <= 1.0f);
			was = v;
		}

		ease_good = ease_good && (mtl_material_ease(1.0f) - mtl_material_ease(0.9f) < 0.02f) && (mtl_material_ease(-0.9f) - mtl_material_ease(-1.0f) < 0.02f) &&
			(mtl_material_ease(0.1f) > 0.14f) && (MTL_MATERIAL_SOFT > 0.0f);

		if (!ease_good)
		{
			printf("material: a worn place has an edge\n");
		}

		CHECK(ease_good);
	}

	/* the blurred texel only where a texel is large on the screen: all of it from two pixels a texel up, none from one pixel down */
	{
		int blurs_good = (mtl_material_blurs(0.0f) == 1.0f) && (mtl_material_blurs(0.25f) == 1.0f) && (mtl_material_blurs(0.5f) == 1.0f) &&
			(mtl_material_blurs(0.75f) == 0.5f) && (mtl_material_blurs(1.0f) == 0.0f) && (mtl_material_blurs(16.0f) == 0.0f) &&
			(mtl_material_blurs(nan_f) == 1.0f) && (mtl_material_blurs(-1.0f) == 1.0f);

		for (i = 0, was = 2.0f; i <= 200; i++)
		{
			const float v = mtl_material_blurs((float)i / 100.0f);

			blurs_good = blurs_good && (v <= was) && (v >= 0.0f) && (v <= 1.0f);
			was = v;
		}

		if (!blurs_good)
		{
			printf("material: a far wall's wear is read at a fixed level\n");
		}

		CHECK(blurs_good);
	}

	/*
	 * metal's highlight in the metal's colour: a texel lighter than its surroundings loses of its polish what its lightness would
	 * add to the highlight, all of it at share 1 (the strength goes by the polish's square), none at 0; one no lighter keeps all
	 */
	{
		int even_good = (mtl_material_even(0.4f, 0.4f, 0.75f) == 1.0f) && (mtl_material_even(0.2f, 0.4f, 0.75f) == 1.0f) &&
			(mtl_material_even(0.8f, 0.4f, 0.0f) == 1.0f) && (mtl_material_even(0.8f, 0.4f, -2.0f) == 1.0f) &&
			(mtl_material_even(nan_f, 0.4f, 0.75f) == 1.0f) && (mtl_material_even(0.8f, nan_f, 0.75f) == 1.0f) &&
			(mtl_material_even(0.0f, 0.0f, 1.0f) == 1.0f) && (mtl_material_even(0.8f, -0.1f, 1.0f) == 1.0f);

		for (i = 1; i <= 100; i++)
		{
			const float own = 0.4f + 0.006f * (float)i, all = mtl_material_even(own, 0.4f, 1.0f), most = mtl_material_even(own, 0.4f, 0.75f);

			/* all: as bright as its surroundings; most: between that and its own; and never more polish than it had */
			even_good = even_good && (fabsf(all * all * own - 0.4f) < 1.0e-5f) && (most > all) && (most < 1.0f) &&
				(fabsf(most * most - (1.0f - 0.75f * (1.0f - 0.4f / own))) < 1.0e-5f) && (mtl_material_even(own, 0.4f, 7.0f) == all);
		}

		even_good = even_good && (mtl_material_even(0.8f, 0.0f, 1.0f) == 0.0f) && (mtl_material_even(0.8f, 0.0f, 0.75f) == 0.5f);

		if (!even_good)
		{
			printf("material: a light texel shines towards white\n");
		}

		CHECK(even_good);
	}

	/* the stain: grey steel and the game's brownish steel have none, rust and moss are stained through, black is not stained */
	stain_good = stain_good && (mtl_material_stained(0.4f, 0.4f, 0.4f) == 0.0f) && (mtl_material_stained(0.40f, 0.36f, 0.33f) == 0.0f);
	stain_good = stain_good && (mtl_material_stained(0.35f, 0.38f, 0.42f) == 0.0f) && (mtl_material_stained(0.0f, 0.0f, 0.0f) == 0.0f);
	stain_good = stain_good && (mtl_material_stained(0.5f, 0.25f, 0.12f) == 1.0f) && (mtl_material_stained(0.3f, 0.45f, 0.15f) == 1.0f);
	stain_good = stain_good && (mtl_material_stained(0.12f, 0.25f, 0.5f) == 1.0f);
	stain_good = stain_good && (mtl_material_stained(0.5f, 0.42f, 0.34f) > 0.0f) && (mtl_material_stained(0.5f, 0.42f, 0.34f) < 1.0f);

	/* the polish: the middle, moved by the spread as the place is worn, less by the stain's share; a class without one has none */
	polish_good = polish_good && (fabsf(mtl_material_polish(0.5f, 0.3f, 0.8f, 0.0f, 0.0f) - 0.5f) < 1.0e-6f);
	polish_good = polish_good && (fabsf(mtl_material_polish(0.5f, 0.3f, 0.8f, 1.0f, 0.0f) - 0.8f) < 1.0e-6f);
	polish_good = polish_good && (fabsf(mtl_material_polish(0.5f, 0.3f, 0.8f, -1.0f, 0.0f) - 0.2f) < 1.0e-6f);
	polish_good = polish_good && (mtl_material_polish(0.9f, 0.5f, 0.0f, 1.0f, 0.0f) == 1.0f) && (mtl_material_polish(0.1f, 0.5f, 0.0f, -1.0f, 0.0f) == 0.0f);
	polish_good = polish_good && (mtl_material_polish(0.0f, 0.0f, 0.0f, 1.0f, 0.0f) == 0.0f) && (mtl_material_polish(0.0f, 0.0f, 1.0f, -1.0f, 1.0f) == 0.0f);

	if (!(fabsf(mtl_material_polish(0.5f, 0.3f, 0.8f, 0.0f, 1.0f) - 0.1f) < 1.0e-6f) || !(mtl_material_polish(0.5f, 0.3f, 0.0f, 0.0f, 1.0f) == 0.5f) ||
		!(mtl_material_polish(0.5f, 0.3f, 0.8f, 0.0f, 0.5f) < 0.5f) || !(mtl_material_polish(0.5f, 0.3f, 7.0f, 0.0f, 7.0f) == 0.0f))
	{
		printf("material: a stain shines as the steel\n");
		CHECK(0);
	}

	/* the distance: all near, none far, and never more on the way */
	far_good = far_good && (mtl_material_far(0.0f) == 1.0f) && (mtl_material_far(MTL_MATERIAL_NEAR - 1.0f) == 1.0f) &&
		(mtl_material_far(MTL_MATERIAL_NEAR) > 0.9999f);
	/* at the far end less than the least step of the polish, and nothing a unit on */
	far_good = far_good && (mtl_material_far(MTL_MATERIAL_FAR) < 0.0001f) && (mtl_material_pack(mtl_material_far(MTL_MATERIAL_FAR)) == 0.0f) &&
		(mtl_material_far(MTL_MATERIAL_FAR + 1.0f) == 0.0f) && (mtl_material_far(1.0e9f) == 0.0f) && (mtl_material_far(nan_f) == 0.0f);

	for (i = 0, was = 1.0f; i <= 100; i++)
	{
		const float v = mtl_material_far(MTL_MATERIAL_NEAR + (MTL_MATERIAL_FAR - MTL_MATERIAL_NEAR) * (float)i / 100.0f);

		far_good = far_good && (v <= was) && (v >= 0.0f);
		was = v;
	}

	far_good = far_good && (fabsf(mtl_material_far(0.5f * (MTL_MATERIAL_NEAR + MTL_MATERIAL_FAR)) - 0.5f) < 1.0e-4f);

	/* the strength: none without polish, so a far wall and a class that never shines have no highlight; more the more polish */
	dirt_good = dirt_good && (mtl_material_gain(0.0f) == 0.0f) && (mtl_material_gain(-1.0f) == 0.0f) && (mtl_material_gain(1.0f) == MTL_MATERIAL_GAIN);
	dirt_good = dirt_good && (mtl_material_gain(2.0f) == MTL_MATERIAL_GAIN) && (mtl_material_gain(0.2f) < 0.1f * mtl_material_gain(0.8f));

	for (i = 0, was = -1.0f; i <= 100; i++)
	{
		const float v = mtl_material_gain((float)i / 100.0f);

		dirt_good = dirt_good && (v > was);
		was = v;
	}

	/* the width: wide on a rough class and narrow on a smooth one, narrower the more polish, and the polish that mtl_detail_gloss takes has it */
	for (i = 0; i <= 100; i++)
	{
		const float p = (float)i / 100.0f;

		width_good = width_good && (mtl_material_rough(MTL_MATERIAL_WIDE, p) > mtl_material_rough(MTL_MATERIAL_MIDDLE, p) + 0.1f) &&
			(mtl_material_rough(MTL_MATERIAL_MIDDLE, p) > mtl_material_rough(MTL_MATERIAL_NARROW, p) + 0.1f);

		for (w = MTL_MATERIAL_WIDE; w <= MTL_MATERIAL_NARROW; w++)
		{
			const float a = mtl_material_rough(w, p);

			width_good = width_good && (a >= 0.25f) && (a <= 0.75f) && (fabsf(mtl_detail_rough(mtl_material_as_polish(w, p)) - a) < 1.0e-5f) &&
				(!i || (a < mtl_material_rough(w, (float)(i - 1) / 100.0f)));
			/* a highlight's middle is as bright on each, and beside it a wide one has more left */
			width_good = width_good && (fabsf(mtl_detail_gloss(1.0f, mtl_material_as_polish(w, p)) - 1.0f) < 1.0e-3f);
		}

		width_good = width_good && (mtl_detail_gloss(0.9f, mtl_material_as_polish(MTL_MATERIAL_WIDE, p)) >
				mtl_detail_gloss(0.9f, mtl_material_as_polish(MTL_MATERIAL_NARROW, p)));
	}

	/* the dull light: all of it without polish, less with more, and a worn edge keeps what the plate keeps */
	keep_good = keep_good && (mtl_material_keep(0.0f) == 1.0f) && (mtl_material_keep(-3.0f) == 1.0f) && (mtl_material_keep(0.25f) < 1.0f);
	keep_good = keep_good && (mtl_material_keep(0.25f) > mtl_material_keep(MTL_MATERIAL_DARKEST)) && (mtl_material_keep(MTL_MATERIAL_DARKEST) > 0.5f);

	if (!(mtl_material_keep(1.0f) == mtl_material_keep(MTL_MATERIAL_DARKEST)) || !(mtl_material_keep(0.75f) == mtl_material_keep(MTL_MATERIAL_DARKEST)))
	{
		printf("material: a worn edge is darker than its plate\n");
		CHECK(0);
	}

	/* the slant: 1 straight on, more along the face, 1 for what is no number */
	slant_good = slant_good && (mtl_material_slant(1.0f) == 1.0f) && (mtl_material_slant(2.0f) == 1.0f) && (mtl_material_slant(nan_f) == 1.0f);
	slant_good = slant_good && (fabsf(mtl_material_slant(0.0f) - 1.0f - MTL_MATERIAL_SLANT) < 1.0e-6f) && (mtl_material_slant(-1.0f) == mtl_material_slant(0.0f));
	slant_good = slant_good && (mtl_material_slant(0.5f) > 1.0f) && (mtl_material_slant(0.5f) < mtl_material_slant(0.2f));

	/* a highlight of a class ends at what the picture shows without HDR; another wall's at the store's limit */
	top_good = top_good && (mtl_material_top(1, 1.0f) == MTL_MATERIAL_TOP) && (mtl_material_top(1, 8.0f) == MTL_MATERIAL_TOP) && (mtl_material_top(1, 0.5f) == 0.5f) &&
		(MTL_MATERIAL_TOP <= 1.0f);
	top_good = top_good && (mtl_material_top(0, 8.0f) == 8.0f) && (mtl_material_top(0, 1.0f) == 1.0f);

	/* the mirror ray: a wall by its class sends none whatever its polish; one with detail of its own from the first step above none */
	for (i = 0; i <= 255; i++)
	{
		mirror_good = mirror_good && !mtl_material_mirrors(1, (float)i / 255.0f);
	}

	if (!mirror_good)
	{
		printf("material: a wall by its class sends a mirror ray\n");
	}

	mirror_good = mirror_good && !mtl_material_mirrors(0, 0.0f) && mtl_material_mirrors(0, 1.0f / 3.0f) && mtl_material_mirrors(0, 2.0f / 3.0f) &&
		mtl_material_mirrors(0, 1.0f) && (MTL_MATERIAL_MIRROR_STEP == 1);

	if (!code_good)
	{
		printf("material: a class's code is a tilt's or none\n");
	}

	if (!bits_good)
	{
		printf("material: the polish is not read back as it was packed\n");
	}

	if (!wear_good)
	{
		printf("material: the wear leaves its limits\n");
	}

	if (!stain_good)
	{
		printf("material: grey steel is stained or rust is not\n");
	}

	if (!polish_good)
	{
		printf("material: the polish is not the class's, moved by the wear\n");
	}

	if (!far_good)
	{
		printf("material: the shine does not fade with the distance\n");
	}

	if (!dirt_good)
	{
		printf("material: a place without polish shines\n");
	}

	if (!width_good)
	{
		printf("material: a rough class's highlight is no wider than a smooth one's\n");
	}

	if (!slant_good)
	{
		printf("material: the slant is not 1 straight on and more along the face\n");
	}

	if (!top_good)
	{
		printf("material: a class's highlight passes the picture's limit\n");
	}

	CHECK(code_good);
	CHECK(bits_good);
	CHECK(wear_good);
	CHECK(stain_good);
	CHECK(polish_good);
	CHECK(far_good);
	CHECK(dirt_good);
	CHECK(width_good);
	CHECK(keep_good);
	CHECK(slant_good);
	CHECK(top_good);
	CHECK(mirror_good);
}

/* TASK451: what the two shaders do for a wall by its class, each line once */
static const struct
{
	int trace;   /* in rm_rtdir.metal, else in rm_gbuf.metal */
	const char *line, *why;
} material_pins[] = {
	{ 0, "if (!dt.pack || dt.on || !(dt.worn_mid + dt.worn_spread > 0.0f))\n\t{\n\t\treturn;\n\t}", "a look without the trace, or a wall with detail of its own, takes the class's shine" },
	{ 0, "const float3 around = tex.sample(rm_gb_dsmp, in.uv, level(dt.worn_level)).rgb;", "the texel is not held against its picture's blurred level" },
	{ 0, "const float3 soft = mix(t.rgb, tex.sample(rm_gb_dsmp, in.uv, level(min(dt.worn_level, MTL_MATERIAL_SOFT))).rgb,", "a worn place has an edge" },
	{ 0, "const float2 across = in.uv * float2(float(tex.get_width()), float(tex.get_height()));", "a far wall's wear is read at a fixed level" },
	{ 0, "mtl_material_blurs(max(length(dfdx(across)), length(dfdy(across)))));", "a far wall's wear is read at a fixed level" },
	{ 0, "const float wear = mtl_material_ease(mtl_material_wear(rm_gb_lum(soft), rm_gb_lum(around)));", "a worn place has an edge" },
	{ 0, "const float even = mtl_material_even(max(t.r, max(t.g, t.b)), max(around.r, max(around.g, around.b)), dt.worn_tint);", "a light texel shines towards white" },
	{ 0, "mtl_material_stained(soft.r, soft.g, soft.b)) * even * mtl_material_far(length(in.pt.xyz)));", "the class's shine does not fade with the distance" },
	{ 0, "if (polish > 0.0f)\n\t{\n\t\tt.a = polish;\n\t\tlight.a = mtl_material_code(int(dt.worn_width));\n\t}", "a place without polish is packed" },
	{ 0, "rm_gb_detail_px(in, dt, pl, m, det, shapes, plate, plain, lm, lsmp, l.slice, t, light);\n\t\trm_gb_material_px(in, dt, tex, t, light);", "the class's shine is not the last to pack" },
	{ 1, "const int width = world ? mtl_material_width(code.y) : -1;\n\tconst bool classed = width >= 0;\n\tconst float worn = mtl_material_unpack(code.x);", "the class's two alphas are not read as they were packed" },
	{ 1, "if (classed)\n\t{\n\t\tt.bent = normalize(nn.xyz * 2.0f - 1.0f);", "a wall by its class is not level" },
	{ 1, "t.polish = mtl_material_as_polish(width, worn);", "the highlight of a class has not its width" },
	{ 1, "t.gain = shine * mtl_material_gain(worn) * mtl_material_slant(dot(t.bent, normalize(v.eye.xyz - rm_rtdir_position(v, px, d))));", "the highlight of a class has not its strength" },
	{ 1, "if ((t.gain > 0.0f) && mtl_material_mirrors(classed, t.polish) && (v.show == 0u))", "a wall by its class sends a mirror ray" },
	{ 1, "rm_rtdir_out_open(classed ? float4(lamps.rgb * mtl_material_keep(worn), lamps.a) : lamps,", "another wall's light is darkened" },
	{ 1, "const float3 room = max(float3(mtl_material_top(classed, v.sun.w)) - dull.rgb, 0.0f) / max(gloss, 0.0001f);", "a class's highlight passes the picture's limit" },
};

static const char *
material_broken(const char *rt, const char *gb)
{
	static char trt[65536], tgb[65536];
	int i;

	strip_comments(rt, trt, sizeof(trt));
	strip_comments(gb, tgb, sizeof(tgb));

	for (i = 0; i < (int)(sizeof(material_pins) / sizeof(material_pins[0])); i++)
	{
		const char *t = material_pins[i].trace ? trt : tgb;

		if (count_in(t, strlen(t), material_pins[i].line) != 1)
		{
			return material_pins[i].why;
		}
	}

	return NULL;
}

/*
 * TASK451: the shaders use the rule, and each mutant that leaves a part of
 * it out is refused by that part's line: the class's shine in a look
 * without the trace, on a wall with detail of its own, never fading, packed
 * where there is none, a mirror ray from any polish, the light of other
 * walls darkened, and the highlight past the picture's limit.
 */
static void
test_material_unit(void)
{
	static char src[65536], gb[65536], m[65536 + 1024];
	const char *why;
	int i, refused = 0;

	static const struct
	{
		const char *name;
		int trace;
		const char *from, *to, *why;
	} mutants[] = {
		{ "other-looks", 0, "if (!dt.pack || dt.on || !(dt.worn_mid", "if (dt.on || !(dt.worn_mid", "a look without the trace, or a wall with detail of its own, takes the class's shine" },
		{ "own-detail-too", 0, "if (!dt.pack || dt.on || !(dt.worn_mid", "if (!dt.pack || !(dt.worn_mid", "a look without the trace, or a wall with detail of its own, takes the class's shine" },
		{ "never-fades", 0, " * mtl_material_far(length(in.pt.xyz)));", ");", "the class's shine does not fade with the distance" },
		{ "level-zero", 0, "level(dt.worn_level)", "level(0.0f)", "the texel is not held against its picture's blurred level" },
		{ "hard-edge", 0, "level(min(dt.worn_level, MTL_MATERIAL_SOFT))", "level(0.0f)", "a worn place has an edge" },
		{ "no-ease", 0, "mtl_material_ease(mtl_material_wear(", "(mtl_material_wear(", "a worn place has an edge" },
		{ "far-unfiltered", 0, "mtl_material_blurs(max(length(dfdx(across)), length(dfdy(across)))));", "1.0f);", "a far wall's wear is read at a fixed level" },
		{ "across-a-pixel", 0, "const float2 across = in.uv * float2(float(tex.get_width()), float(tex.get_height()));", "const float2 across = in.uv;", "a far wall's wear is read at a fixed level" },
		{ "towards-white", 0, ", dt.worn_tint);", ", 0.0f);", "a light texel shines towards white" },
		{ "even-left-out", 0, " * even * mtl_material_far(", " * mtl_material_far(", "the class's shine does not fade with the distance" },
		{ "dull-packed", 0, "if (polish > 0.0f)\n\t{\n\t\tt.a = polish;", "{\n\t\tt.a = polish;", "a place without polish is packed" },
		{ "packs-first", 0, "\n\t\trm_gb_material_px(in, dt, tex, t, light);", "", "the class's shine is not the last to pack" },
		{ "alphas-swapped", 1, "mtl_material_width(code.y)", "mtl_material_width(code.x)", "the class's two alphas are not read as they were packed" },
		{ "tilted", 1, "if (classed)\n\t{\n\t\tt.bent = normalize(nn.xyz * 2.0f - 1.0f);", "if (classed)\n\t{", "a wall by its class is not level" },
		{ "one-width", 1, "mtl_material_as_polish(width, worn)", "worn", "the highlight of a class has not its width" },
		{ "no-slant", 1, " * mtl_material_slant(dot(t.bent, normalize(v.eye.xyz - rm_rtdir_position(v, px, d))));", ";", "the highlight of a class has not its strength" },
		{ "mirror-any-polish", 1, "mtl_material_mirrors(classed, t.polish)", "(t.polish > 0.0f)", "a wall by its class sends a mirror ray" },
		{ "mirror-unclassed", 1, "mtl_material_mirrors(classed, t.polish)", "mtl_material_mirrors(false, t.polish)", "a wall by its class sends a mirror ray" },
		{ "all-darker", 1, "classed ? float4(lamps.rgb * mtl_material_keep(worn), lamps.a) : lamps,", "float4(lamps.rgb * mtl_material_keep(worn), lamps.a),", "another wall's light is darkened" },
		{ "no-top", 1, "float3(mtl_material_top(classed, v.sun.w))", "float3(v.sun.w)", "a class's highlight passes the picture's limit" },
	};

	CHECK(read_file("src/client/refresh/metal/rm_gbuf.metal", gb, sizeof(gb)));
	CHECK(read_file("src/client/refresh/metal/rm_rtdir.metal", src, sizeof(src)));
	why = material_broken(src, gb);

	if (why)
	{
		printf("material: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		why = mutate(mutants[i].trace ? src : gb, mutants[i].from, mutants[i].to, m, sizeof(m)) ?
			material_broken(mutants[i].trace ? m : src, mutants[i].trace ? gb : m) : NULL;

		if (!why || strcmp(why, mutants[i].why))
		{
			printf("material mutant %s: %s\n", mutants[i].name, why ? why : "not refused");
		}

		CHECK(why && !strcmp(why, mutants[i].why));
		refused += why && !strcmp(why, mutants[i].why);
	}

	printf("rm_rtdir_test: %d material mutants refused\n", refused);
}

/* TASK432: each bump that the raster packs, on walls of many directions, is the one that the trace reads back */
static void
test_detail_tilt(void)
{
	int i, j, k, good = 1, bits_good = 1, flat_good = 1;

	for (i = 0; i < 400; i++)
	{
		/* spread over the sphere, and the six axes */
		const float z = 1.0f - 2.0f * ((float)(i % 394) + 0.5f) / 394.0f, r = sqrtf(1.0f - z * z), turn = 2.3999632f * (float)i;
		float n[3] = { r * cosf(turn), r * sinf(turn), z };
		float side[3], up[3], len;
		mtl_detail_v3 w, o;

		if (i >= 394)
		{
			n[0] = n[1] = n[2] = 0.0f;
			n[(i - 394) % 3] = (i < 397) ? 1.0f : -1.0f;
		}

		w = MTL_DETAIL_V3(n[0], n[1], n[2]);

		/* two directions along the wall, of this test's own */
		k = (fabsf(n[0]) < 0.5f) ? 0 : 1;

		for (j = 0; j < 3; j++)
		{
			side[j] = ((j == k) ? 1.0f : 0.0f) - n[k] * n[j];
		}

		len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);

		for (j = 0; j < 3; j++)
		{
			side[j] /= len;
		}

		for (j = 0; j < 3; j++)
		{
			up[j] = n[(j + 1) % 3] * side[(j + 2) % 3] - n[(j + 2) % 3] * side[(j + 1) % 3];
		}

		for (k = 0; k < 24; k++)
		{
			const float lean = 0.3f * (float)(k % 4), way = 0.2617994f * (float)k;
			float b[3], a[2];

			for (j = 0; j < 3; j++)
			{
				b[j] = n[j] + lean * (cosf(way) * side[j] + sinf(way) * up[j]);
			}

			len = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);

			for (j = 0; j < 3; j++)
			{
				b[j] /= len;
			}

			for (j = 0; j < 2; j++)
			{
				/* what the attachment keeps of it, with the place's polish, 0 to 3 */
				a[j] = floorf(mtl_detail_pack(mtl_detail_tilt(w, MTL_DETAIL_V3(b[0], b[1], b[2]), j), ((k / 4) >> j) & 1) * 255.0f +
						0.5f) / 255.0f;
			}

			/* a step of the tilt is 1/62 on each axis: within three quarters of a degree */
			o = mtl_detail_untilt(w, a[0], a[1]);
			good = good && (o.x * b[0] + o.y * b[1] + o.z * b[2] > 0.99992f);
			bits_good = bits_good && (mtl_detail_bit(a[0]) + 2 * mtl_detail_bit(a[1]) == ((k / 4) & 3));
		}

		/* where the raster packed none, the wall's own */
		o = mtl_detail_untilt(w, 1.0f, 0.0f);
		flat_good = flat_good && (o.x == n[0]) && (o.y == n[1]) && (o.z == n[2]);
	}

	if (!good)
	{
		printf("detail: a bump is not read back as it was packed\n");
	}

	CHECK(good);
	CHECK(bits_good);
	CHECK(flat_good);
}

/*
 * TASK429: the rivets' arithmetic, over 400 panels of 29 rivets as the
 * raster numbers them. Each rivet is its own; the states come in their
 * shares; the outline is no circle and keeps within its limits, and the head
 * ends there; the head is a flattened dome, lower than TASK432's part of a
 * ball; and no place, on it or off it, gives what is no number. Each line's
 * mutant is in tests/check-ref-metal.sh.
 */
static void
test_detail_rivets(void)
{
	static const float places[][2] = {
		{ 0.0f, 0.0f }, { 1.0e-9f, 0.0f }, { 0.0f, -1.0e-9f }, { 0.5f, 0.5f }, { -0.3f, 0.7f }, { 1.0f, 0.0f }, { 0.0f, -1.0f },
		{ 0.7071f, 0.7071f }, { 3.0f, -3.0f }, { 40.0f, 1.0e9f }, { NAN, 0.0f }, { 0.2f, NAN }, { INFINITY, 0.0f }, { 0.0f, -INFINITY },
	};
	static const float softs[] = { 0.05f, 0.0f, -1.0f, 1.0f, NAN, INFINITY };
	int states[5] = { 0, 0, 0, 0, 0 }, n = 0, pairs = 0, circles = 0, u, v, i, j, k;
	int own_good = 1, shape_good = 1, limits_good = 1, ends_good = 1, dome_good = 1, number_good = 1, shares_good;
	double apart = 0.0;

	for (v = 0; v < 20; v++)
	{
		for (u = 0; u < 20; u++)
		{
			const unsigned panel = mtl_detail_panel(u - 10, v - 10, 8, 0, 0, 512);
			float before = 0.0f;

			for (i = 0; i < 29; i++, n++)
			{
				const unsigned own = mtl_detail_rivet_own(panel, i);
				const mtl_detail_rivet_t r = mtl_detail_rivet(own);
				float least = 9.0f, most = 0.0f, high = 0.0f;

				/* the same again, and not its neighbour's, nor that of its place on the next panel */
				own_good = own_good && (own == mtl_detail_rivet_own(panel, i)) && (own != mtl_detail_rivet_own(panel, i + 1)) &&
					(own != mtl_detail_rivet_own(mtl_detail_panel(u - 9, v - 10, 8, 0, 0, 512), i));

				if ((r.state < 0) || (r.state > 4) || (r.state != mtl_detail_rivet_state(own)))
				{
					own_good = 0;
					continue;
				}

				states[r.state]++;
				shape_good = shape_good && (r.size >= 1.3f) && (r.size <= 1.9f) && (r.high > 0.1f) && (r.high <= 1.0f) &&
					(r.crown >= 0.2f) && (r.crown <= 0.85f) && (r.oval >= 0.0f) && (r.lobes >= 0.0f) && (r.chip >= 0.45f);

				if (i > 0)
				{
					apart += fabsf(r.size - before);
					pairs++;
				}

				before = r.size;

				for (k = 0; k < 64; k++)
				{
					const float a = 0.09817477f * (float)k, ux = cosf(a), uy = sinf(a);
					const float e = mtl_detail_rivet_edge(r, ux, uy);
					/* with a piece broken off the head ends before its outline, on that side */
					const mtl_detail_head_t in = mtl_detail_rivet_head(r, own, ux * e * 0.9f, uy * e * 0.9f, 0.05f);
					const mtl_detail_head_t out = mtl_detail_rivet_head(r, own, ux * e * 1.1f, uy * e * 1.1f, 0.05f);

					least = (e < least) ? e : least;
					most = (e > most) ? e : most;
					limits_good = limits_good && (e >= 1.0f - MTL_DETAIL_RIVET_OUT) && (e <= 1.0f + MTL_DETAIL_RIVET_OUT);
					ends_good = ends_good && (out.in == 0.0f) && ((in.in == 1.0f) || (r.chip < 2.0f)) && (out.way > 1.0f) &&
						((in.way < 1.0f) || (r.chip < 2.0f));
				}

				circles += most - least < 0.03f;

				/* how far the middle stands over the outline, of the radius: the side's lean summed from one to the other */
				for (k = 0; k < 100; k++)
				{
					const float way = ((float)k + 0.5f) / 100.0f, lean = mtl_detail_rivet_side(r, way);

					high += lean / 100.0f;
					/* on the crown a quarter of the foot's lean at most, none steeper than the foot, which is as steep as the rivet says */
					dome_good = dome_good && (lean >= 0.0f) && (lean <= r.high * 1.0001f) && ((way > r.crown) || (lean <= 0.25f * r.high));
				}

				dome_good = dome_good && (mtl_detail_rivet_side(r, 0.0f) == 0.0f) && (fabsf(mtl_detail_rivet_side(r, 1.0f) - r.high) < 1.0e-4f) &&
					(high <= 0.4f) && ((r.state == MTL_DETAIL_RIVET_IS_FLAT) ? (high < 0.1f) : (high > 0.1f));

				for (k = 0; k < (int)(sizeof(places) / sizeof(places[0])); k++)
				{
					for (j = 0; j < (int)(sizeof(softs) / sizeof(softs[0])); j++)
					{
						const mtl_detail_head_t h = mtl_detail_rivet_head(r, own, places[k][0], places[k][1], softs[j]);

						number_good = number_good && (h.in >= 0.0f) && (h.in <= 1.0f) && (h.way >= 0.0f) && isfinite(h.way) &&
							(fabsf(h.sx) <= MTL_DETAIL_RIVET_STEEP) && (fabsf(h.sy) <= MTL_DETAIL_RIVET_STEEP) &&
							(h.crown >= 0.0f) && (h.crown <= 1.0f) && (h.cut >= 0.0f) && (h.cut <= 1.0f);
					}
				}
			}
		}
	}

	/* gone, worn flat, rusted over, rubbed bright, as forged: the shares that the header names, within a hundredth */
	shares_good = near((double)states[0] / n, MTL_DETAIL_RIVET_GONE, 0.01) &&
		near((double)states[1] / n, MTL_DETAIL_RIVET_FLAT - MTL_DETAIL_RIVET_GONE, 0.01) &&
		near((double)states[2] / n, MTL_DETAIL_RIVET_RUSTY - MTL_DETAIL_RIVET_FLAT, 0.015) &&
		near((double)states[3] / n, MTL_DETAIL_RIVET_WORN - MTL_DETAIL_RIVET_RUSTY, 0.015) &&
		near((double)states[4] / n, 1.0 - MTL_DETAIL_RIVET_WORN, 0.015) && (states[0] > 0) && (states[1] > 0);
	/* no kin to the next in the row: two such sizes are a third of their range apart */
	shape_good = shape_good && (pairs > 0) && near(apart / (pairs ? pairs : 1), 0.48 / 3.0, 0.02);

	if (!own_good)
	{
		printf("detail: a rivet has not its own number\n");
	}

	if (!shares_good)
	{
		printf("detail: the rivets' states are not in their shares\n");
	}

	if (!shape_good)
	{
		printf("detail: a rivet's shape is not its own\n");
	}

	if (!limits_good)
	{
		printf("detail: a rivet's outline leaves its limits\n");
	}

	if (circles)
	{
		printf("detail: a rivet's outline is a circle\n");
	}

	if (!ends_good)
	{
		printf("detail: a rivet's head does not end at its outline\n");
	}

	if (!dome_good)
	{
		printf("detail: a rivet's head is no flattened dome\n");
	}

	if (!number_good)
	{
		printf("detail: a rivet's head gives what is no number\n");
	}

	CHECK(n == 11600);
	CHECK(own_good);
	CHECK(shares_good);
	CHECK(shape_good);
	CHECK(limits_good);
	CHECK(circles == 0);
	CHECK(ends_good);
	CHECK(dome_good);
	CHECK(number_good);
}

/* rm_gbuf.metal's and rm_rtdir.metal's lines that make the bump take the light, and the panel the model's: n times each */
#define DETAIL_RATIO "t.rgb *= (still * (mtl_detail_ratio(dot(n, from), dot(bent, from)) + gain * mtl_detail_gloss(dot(bent, normalize(from + eye)), polish)) +\n\t\t\t\tbright) / all;"
#define DETAIL_MOVING "bright += add * (mtl_detail_ratio(dot(n, dir), dot(bent, dir)) + gain * mtl_detail_gloss(dot(bent, normalize(normalize(to) + eye)), polish));"
#define DETAIL_PACK0 "t.a = mtl_detail_pack(mtl_detail_tilt(wn, wb, 0), level & 1);"
#define DETAIL_PACK1 "light.a = mtl_detail_pack(mtl_detail_tilt(wn, wb, 1), level >> 1);"
#define DETAIL_BUMP "#define RM_RTDIR_BUMP(dir) * mtl_detail_ratio(dot(n, normalize(dir)), dot(t.bent, normalize(dir)))\n"
#define DETAIL_SHINE "#define RM_RTDIR_SHINE(sum, e, dir) \\\n\tt.sum += (e) * (t.gain * mtl_detail_gloss(dot(t.bent, normalize(normalize(dir) + normalize(v.eye.xyz - p))), t.polish));\n"
#define DETAIL_BENT "t.bent = world ? mtl_detail_untilt(normalize(nn.xyz * 2.0f - 1.0f), code.x, code.y) : float3(0.0f);"

#define DETAIL_PLAIN "if (mtl_detail_plain(level, dull, scatter))\n\t\t{\n\t\t\treturn;\n\t\t}"
#define DETAIL_GAIN "const float gain = dt.shine * mtl_detail_gain(polish, dull);"

static const struct
{
	int trace;   /* in rm_rtdir.metal, else in rm_gbuf.metal */
	const char *line, *why;
} detail_pins[] = {
	{ 1, DETAIL_BUMP, "the traced light does not take the bump" },
	{ 1, DETAIL_SHINE, "the traced light gives no highlight on the bump" },
	{ 1, "raw += add RM_RTDIR_BUMP(l.pos.xyz - p);\n\t\tRM_RTDIR_SHINE(lamps, add, l.pos.xyz - p)", "a map light is without the bump" },
	{ 1, "sum += a * d.color.rgb RM_RTDIR_BUMP(at - p + n * 32.0f);\n\t\tRM_RTDIR_SHINE(lamps, a * d.color.rgb, at - p)", "a moving light is without the bump" },
	{ 1, "RM_RTDIR_BUMP(v.sun_dir.xyz);\n\t\t\tRM_RTDIR_SHINE(sun, v.sun.rgb * (vis * nl), v.sun_dir.xyz)", "the sun is without the bump" },
	{ 1, "const float2 code = (world && mtl_detail_told(shine)) ? float2(albedo.read(px).a, lm.read(px).a) : float2(0.0f);", "the two alphas are not read as they were packed" },
	{ 1, DETAIL_BENT, "the two alphas are not read as they were packed" },
	{ 0, "const float3 wb = (m.nrm * float4(bent, 0.0f)).xyz;", "the tilt is not packed in the world's space" },
	{ 0, DETAIL_PACK0, "the tilt is not packed on its two axes" },
	{ 0, DETAIL_PACK1, "the tilt is not packed on its two axes" },
	{ 1, "t.gain = (world && mtl_detail_packed(code.y)) ? shine * mtl_detail_gain(t.polish, 1.0f) : 0.0f;", "a pixel without a tilt shines" },
	{ 0, "rm_gb_rivets(q, dt, det, panel, at, fray, pixel, near);", "the rivets are not drawn" },
	{ 0, "mtl_detail_rivet_head(rv, own, c.x, c.y, ", "the rivets' heads are not those that are tested" },
	{ 0, "const float shines = mtl_detail_fade(texels * 0.6f), dull = later ? mtl_clamp01(8.0f * shines) : mtl_detail_dull(shines);", "the shine does not fade" },
	{ 0, ", apart) * shines;", "the shine does not fade" },
	/* TASK429: a later wall is traced without a mirror, whose edges beside rust were pale patches in the dark */
	{ 0, "const int level = later ? 0 : int(polish * 3.0f + mix(scatter, 0.5f, apart));", "a later wall has a mirror" },
	{ 0, DETAIL_PLAIN, "the traced shine does not fade" },
	{ 0, DETAIL_GAIN, "the raster's shine does not fade" },
	{ 0, DETAIL_RATIO, "the raster's light does not take the bump" },
	{ 0, DETAIL_MOVING, "the raster's moving lights do not take the bump" },
	{ 0, "const float3 wall = float3(mtl_detail_back(m.nrm[0].x, m.nrm[0].y, m.nrm[0].z, wn.x, wn.y, wn.z),\n"
		"\t\t\tmtl_detail_back(m.nrm[1].x, m.nrm[1].y, m.nrm[1].z, wn.x, wn.y, wn.z),\n"
		"\t\t\tmtl_detail_back(m.nrm[2].x, m.nrm[2].y, m.nrm[2].z, wn.x, wn.y, wn.z));", "a turning door does not keep its panels" },
	{ 0, "const uint panel = mtl_detail_face(int(which.x), int(which.y), wall.x, wall.y, wall.z, dot(p + pl.eye.xyz, n));", "a turning door does not keep its panels" },
};

/* NULL, or what the detail's shaders do not do; rt and gb are the two files */
static const char *
detail_broken(const char *rt, const char *gb)
{
	static char trt[65536], tgb[65536];
	int i;

	strip_comments(rt, trt, sizeof(trt));
	strip_comments(gb, tgb, sizeof(tgb));

	for (i = 0; i < (int)(sizeof(detail_pins) / sizeof(detail_pins[0])); i++)
	{
		const char *t = detail_pins[i].trace ? trt : tgb;

		if (count_in(t, strlen(t), detail_pins[i].line) != 1)
		{
			return detail_pins[i].why;
		}
	}

	return NULL;
}

/*
 * TASK432: the detail's unit reads the raster's light for its alpha alone,
 * the tilt, and the lightmap's colour nowhere. And the shaders use the bump:
 * each mutant that leaves it out, or takes it from another side, is refused.
 * That the two sides of the tilt fit is test_detail_tilt's, whose mutants
 * are in tests/check-ref-metal.sh.
 */
static void
test_detail_unit(void)
{
	static char src[65536], gb[65536], detail[65536], m[65536 + 1024];
	const char *why;
	int i, refused = 0;

	static const struct
	{
		const char *name;
		int trace;
		const char *from, *to, *why;
	} mutants[] = {
		{ "bump-empty", 1, DETAIL_BUMP, "#define RM_RTDIR_BUMP(dir)\n", "the traced light does not take the bump" },
		{ "bump-flat", 1, "dot(t.bent, normalize(dir)))\n", "dot(n, normalize(dir)))\n", "the traced light does not take the bump" },
		{ "shine-flat", 1, "mtl_detail_gloss(dot(t.bent,", "mtl_detail_gloss(dot(n,", "the traced light gives no highlight on the bump" },
		{ "lamp-flat", 1, "raw += add RM_RTDIR_BUMP(l.pos.xyz - p);", "raw += add;", "a map light is without the bump" },
		{ "moving-flat", 1, " RM_RTDIR_BUMP(at - p + n * 32.0f);", ";", "a moving light is without the bump" },
		{ "sun-flat", 1, " RM_RTDIR_BUMP(v.sun_dir.xyz);", ";", "the sun is without the bump" },
		{ "alphas-swapped", 1, ", code.x, code.y)", ", code.y, code.x)", "the two alphas are not read as they were packed" },
		{ "bump-left-out", 1, "mtl_detail_untilt(normalize(nn.xyz * 2.0f - 1.0f), code.x, code.y)", "normalize(nn.xyz * 2.0f - 1.0f)", "the two alphas are not read as they were packed" },
		{ "pack-in-model", 0, "(m.nrm * float4(bent, 0.0f)).xyz;", "bent;", "the tilt is not packed in the world's space" },
		{ "pack-one-axis", 0, "(wn, wb, 1), level >> 1)", "(wn, wb, 0), level >> 1)", "the tilt is not packed on its two axes" },
		{ "ratio-one", 0, "t.rgb *= (still * (mtl_detail_ratio(dot(n, from), dot(bent, from))", "t.rgb *= (still * (1.0f", "the raster's light does not take the bump" },
		{ "moving-ratio-one", 0, "bright += add * (mtl_detail_ratio(dot(n, dir), dot(bent, dir))", "bright += add * (1.0f", "the raster's moving lights do not take the bump" },
		{ "untold-read", 1, "(world && mtl_detail_told(shine)) ? float2(albedo", "world ? float2(albedo", "the two alphas are not read as they were packed" },
		{ "gain-unpacked", 1, "(world && mtl_detail_packed(code.y)) ? shine", "world ? shine", "a pixel without a tilt shines" },
		{ "plain-left-out", 0, DETAIL_PLAIN, "", "the traced shine does not fade" },
		{ "dull-never", 0, "mtl_detail_gain(polish, dull);", "mtl_detail_gain(polish, 1.0f);", "the raster's shine does not fade" },
		{ "later-mirrors", 0, "later ? 0 : int(polish", "int(polish", "a later wall has a mirror" },
		{ "panel-in-world", 0, "wall.x, wall.y, wall.z, dot(", "wn.x, wn.y, wn.z, dot(", "a turning door does not keep its panels" },
	};

	CHECK(read_file("src/client/refresh/metal/rm_gbuf.metal", gb, sizeof(gb)));
	CHECK(read_file("src/client/refresh/metal/rm_rtdir.metal", src, sizeof(src)));
	why = detail_broken(src, gb);

	if (why)
	{
		printf("detail: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		why = mutate(mutants[i].trace ? src : gb, mutants[i].from, mutants[i].to, m, sizeof(m)) ?
			detail_broken(mutants[i].trace ? m : src, mutants[i].trace ? gb : m) : NULL;

		if (!why || strcmp(why, mutants[i].why))
		{
			printf("detail mutant %s: %s\n", mutants[i].name, why ? why : "not refused");
		}

		CHECK(why && !strcmp(why, mutants[i].why));
		refused += why && !strcmp(why, mutants[i].why);
	}

	printf("rm_rtdir_test: %d detail mutants refused\n", refused);

	CHECK(stock_unit(src, detail));
	/* TASK450: and the four of the glass's kernel: the material, the depth and the normal of a pixel of the glass, and how whole a shot glass is */
	CHECK(count_in(detail, strlen(detail), ".read(") == 6);
	CHECK(count_in(detail, strlen(detail), "base.read(px).a") == 1);
	CHECK(count_in(detail, strlen(detail), "mat.read(px).r != MTL_GB_MAT_GLASS") == 1);
	CHECK(count_in(detail, strlen(detail), "depth.read(px)") == 1);
	CHECK(count_in(detail, strlen(detail), "normal.read(px)") == 1);
	CHECK(count_in(detail, strlen(detail), "albedo.read(px).a") == 1);
	CHECK(count_in(detail, strlen(detail), "lm.read(px).a") == 1);
}

/*
 * The kernel's file holds the rule, and each mutant that gives a world
 * pixel the lightmap breaks it: the lightmap added to the write
 * (add-lm), the fit's sample reused in it (reuse-sample), the world
 * written from base (world-from-base), the two branches swapped
 * (branch-swap, the correctness review's), the fit's value added into
 * raw after the sample (fit-leak, the spec review's), the fit's sample
 * taking raw by reference and adding the lightmap to it (fit-sample-leak),
 * the trace reading the lightmap (direct-reads-lm), and three that add
 * a texture read after the trace's call: the lightmap's name pasted
 * together by a macro (paste-macro, the correctness review's), and a new
 * texture parameter, q (new-binding, whose host half test_host_binding
 * refuses) or lmx (the spec review's). The kernel's parameters, its
 * body's reads, its traced light's statement and the file's macros are
 * pinned whole for them.
 */
static void
test_no_lightmap_kernel(void)
{
	static char src[65536], m[65536 + 1024], m2[65536 + 1024];
	FILE *f = fopen("src/client/refresh/metal/rm_rtdir.metal", "rb");
	const char *why;
	size_t len;
	int i;

	/* each mutant is up to three replacements, applied in order, so that it still compiles */
	static const struct
	{
		const char *name, *edit[3][2];
	} mutants[] = {
		{ "add-lm", { { KERNEL_WRITE,
			"light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w) + lm.read(px), px);" } } },
		{ "reuse-sample", { { KERNEL_WRITE,
			"light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw + float3(float(fit.x)) / 64.0f, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);" } } },
		{ "world-from-base", { { KERNEL_WRITE, "light_out.write(base.read(px), px);" } } },
		{ "branch-swap", { { KERNEL_WORLD_BRANCH,
			"\t\tif (world)\n\t\t{\n\t\t\tlight_out.write(base.read(px), px);\n\t\t\tvis_out.write(float4(0.0f), px);\n"
			"\t\t}\n\t\telse\n\t\t{\n\t\t\t" KERNEL_WRITE "\n"
			"\t\t\tvis_out.write(rm_rtdir_vis(v.show, t), px);\n\t\t}\n" } } },
		{ "fit-leak", { { "const float3 raw = world ? rm_rtdir_direct(", "float3 raw = world ? rm_rtdir_direct(" },
			{ "rm_rtdir_fit_sample(lm, px, raw) : uint2(0u);\n",
				"rm_rtdir_fit_sample(lm, px, raw) : uint2(0u);\n\traw += float3(float(fit.x)) * 0.001f;\n" } } },
		{ "fit-sample-leak", { { "const float3 raw = world ? rm_rtdir_direct(", "float3 raw = world ? rm_rtdir_direct(" },
			{ "rm_rtdir_fit_sample(texture2d<float, access::read> lm, uint2 px, float3 raw)",
				"rm_rtdir_fit_sample(texture2d<float, access::read> lm, uint2 px, thread float3 &raw)" },
			{ "\tconst float4 lms = lm.read(px);\n", "\tconst float4 lms = lm.read(px);\n\traw += lms.rgb;\n" } } },
		{ "direct-reads-lm", { { "self, thread rm_rtdir_tally &t)\n{\n\tconst float3 o",
			"self, thread rm_rtdir_tally &t, texture2d<float, access::read> lm)\n{\n\tconst float3 o" },
			{ "\tfloat3 raw = float3(0.0f);\n", "\tfloat3 raw = lm.read(uint2(0)).rgb;\n" },
			{ "lights, grid, dl, self, t) : float3(0.0f);", "lights, grid, dl, self, t, lm) : float3(0.0f);" } } },
		{ "paste-macro", { { "kernel void\nrm_rtdir_trace(", "#define RM_CAT(a, b) a##b\nkernel void\nrm_rtdir_trace(" },
			{ "lights, grid, dl, self, t) : float3(0.0f);", "lights, grid, dl, self, t) + RM_CAT(l, m).read(px).rgb : float3(0.0f);" } } },
		{ "new-binding", { { "\t\ttexture2d<float, access::write> light_out [[texture(6)]],\n",
			"\t\ttexture2d<float, access::write> light_out [[texture(6)]],\n"
			"\t\ttexture2d<float, access::read> q [[texture(8)]],\n" },
			{ "lights, grid, dl, self, t) : float3(0.0f);", "lights, grid, dl, self, t) + q.read(px).rgb : float3(0.0f);" } } },
		{ "emit-buffer", { { "self, thread rm_rtdir_tally &t)\n{\n\tconst float3 o",
			"self, thread rm_rtdir_tally &t, device const float4 *lmc)\n{\n\tconst float3 o" },
			{ "\t\traw += add;\n", "\t\traw += add + lmc[0].rgb;\n" },
			{ "lights, grid, dl, self, t) : float3(0.0f);", "lights, grid, dl, self, t, (device const float4 *)inst) : float3(0.0f);" } } },
		{ "emit-third-read", { { "\tfor (uint j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)\n",
			"\traw += lights[v.nlights].color.rgb;\n\tfor (uint j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)\n" } } },
		{ "emit-bypass", { { "if (!mtl_rtdir_reach(l.pos.w, dist, l.spot.w))", "if (!(dist > 0.0f))" } } },
		{ "trace-in-range", { { "\t\tt.inrange++;\n",
			"\t\tif (rm_rtdir_seen(ray(o, dir, 0.0f, dist - 1.0f), ias, inst, tmat, ntris, 0u) < 0.5f)\n"
			"\t\t{\n\t\t\tcontinue;\n\t\t}\n\n\t\tt.inrange++;\n" } } },
		{ "walk-unbounded", { { "mtl_rtdir_walk(j, k.n, st.seen)", "(j < k.n)" } } },
		{ "seen-before-ray", { { "\t\tmtl_rtdir_found(&st, add.r, add.g, add.b);\n", "" },
			{ "\t\tif (v.show != 3u)\n\t\t{\n\t\t\tconst float3 to = l.pos.xyz - o;\n",
				"\t\tmtl_rtdir_found(&st, 0.0f, 0.0f, 0.0f);\n\n\t\tif (v.show != 3u)\n\t\t{\n\t\t\tconst float3 to = l.pos.xyz - o;\n" } } },
		{ "vis-ignored", { { "mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < 0.5f))\n\t\t\t{\n\t\t\t\tcontinue;\n\t\t\t}\n\n\t\t\tt.lit++;",
			"mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)) < -1.0f))\n\t\t\t{\n\t\t\t\tcontinue;\n\t\t\t}\n\n\t\t\tt.lit++;" } } },
		/* TASK419: the walk's start: no candidate left, the lights all found, a light found that is not there; the weights */
		{ "walk-no-rest", { { "\tmtl_rtdir_keep_rank(&k);\n", "\tmtl_rtdir_keep_rank(&k);\n\tk.n = 0u;\n" } } },
		{ "walk-end", { { "st = mtl_rtdir_begin();\n", "st = mtl_rtdir_begin();\n\tst.seen = MTL_RTDIR_MAX_TRACED - 1u;\n" } } },
		{ "walk-found", { { "st = mtl_rtdir_begin();\n", "st = mtl_rtdir_begin();\n\tst.found = 1e6f;\n" } } },
		{ "walk-found-start", { { "st = mtl_rtdir_begin();\n", "st = { 0u, 0u, 1e6f };\n" } } },
		{ "walk-hard-cut", { { "add = w * k.s[j]", "add = k.s[j]" } } },
		{ "walk-cut-dropped", { { "\t\t\tst.cut = 1u;\n", "" } } },
		{ "keep-no-style", { { "\t\ts *= mtl_rtdir_top(c.r, c.g, c.b);\n", "" } } },
		/* TASK414: the walk over the lights of the point's cell */
		{ "cell-past-end", { { "q < cend; q++", "q <= cend; q++" } } },
		{ "cell-past-view", { { "if (!(i < v.nlights))", "if (0)" } } },
		{ "cell-axes", { { "mtl_rtdir_grid_cell(p.x, p.y, p.z,", "mtl_rtdir_grid_cell(p.y, p.x, p.z," } } },
		{ "cell-empty", { { "grid[MTL_RTDIR_GRID_HEAD + cell + 1u]", "grid[MTL_RTDIR_GRID_HEAD + cell]" } } },
		/* TASK188 slice 3b: the dynamic lights' term and the emissive faces' own light */
		{ "dlight-noshadow", { { "\t\t\tif ((len > 1.0f) &&\n\t\t\t\t(rm_rtdir_seen_of(",
			"\t\t\tif ((len > 1.0f) && (v.nself == 12345u) &&\n\t\t\t\t(rm_rtdir_seen_of(" } } },
		{ "dlight-unbounded", { { "mtl_rtdir_dlight_walk(i, v.ndlights)", "(i < v.ndlights)" } } },
		{ "dlight-falloff", { { "\t\tconst float a = rm_rtdir_move(d, p, n);\n",
			"\t\tconst float a = d.pos.w - distance(p, d.pos.xyz);\n" } } },
		{ "dlight-no-carrier", { { "ntris, mtl_rtdir_dlight_bit(i),\n", "ntris, 0u,\n" } } },
		{ "dlight-dropped", { { "(raw + dyn + own)", "(raw + own)" } } },
		{ "self-ignored", { { "mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u)", "mtl_rtdir_self(0u)" } } },
		{ "self-unbounded", { { "mtl_rtdir_self((tri < v.nself) ? self[tri] : 0u)", "mtl_rtdir_self(self[tri])" } } },
		{ "self-dropped", { { "(raw + dyn + own)", "(raw + dyn)" } } },
		/* TASK188 slice 3c: the own light's eye ray cast where it is not used (views 3 and 4) */
		{ "self-ray-unused", { { "((v.show == 3u) || (v.show == 4u)) ? float3(0.0f) :", "(v.show == 99u) ? float3(0.0f) :" } } },
		{ "lmx", { { "\t\ttexture2d<float, access::read> base [[texture(4)]],\n",
			"\t\ttexture2d<float, access::read> base [[texture(4)]],\n"
			"\t\ttexture2d<float, access::read> lmx [[texture(8)]],\n" },
			{ "lights, grid, dl, self, t) : float3(0.0f);", "lights, grid, dl, self, t) + lmx.read(px).rgb : float3(0.0f);" } } },
	};

	CHECK(f != NULL);

	if (!f)
	{
		return;
	}

	len = fread(src, 1, sizeof(src) - 1, f);
	CHECK(!ferror(f) && (len < sizeof(src) - 1));
	fclose(f);
	src[len] = 0;
	CHECK(stock_unit(src, NULL));

	why = kernel_broken(src);

	if (why)
	{
		printf("rm_rtdir.metal: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		int applied = 1, e;

		strcpy(m, src);

		for (e = 0; applied && (e < 3) && mutants[i].edit[e][0]; e++)
		{
			strcpy(m2, m);
			applied = mutate(m2, mutants[i].edit[e][0], mutants[i].edit[e][1], m, sizeof(m));
		}

		why = applied ? kernel_broken(m) : NULL;

		/* by hand: RM_RTDIR_MUTANTS=<dir> writes each mutant to <dir>/<name>.metal, to compile it */
		if (applied && getenv("RM_RTDIR_MUTANTS"))
		{
			char path[1024];
			FILE *o;

			snprintf(path, sizeof(path), "%s/%s.metal", getenv("RM_RTDIR_MUTANTS"), mutants[i].name);
			o = fopen(path, "wb");

			if (o)
			{
				fputs(m, o);
				fclose(o);
			}

			printf("mutant %s: %s\n", mutants[i].name, why ? why : "passes the kernel check");
		}

		if (!applied || !why)
		{
			printf("mutant %s: %s\n", mutants[i].name, applied ? "passes the kernel check" : "does not apply");
		}

		CHECK(applied && (why != NULL));
	}

	/* the spec review's wrap of the world's write: refused, and the message says the pin is exact */
	CHECK(mutate(src, KERNEL_WRITE,
		"light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w),\n\t\t\t\tpx);", m, sizeof(m)));
	why = kernel_broken(m);
	CHECK(why && strstr(why, "reformatted? the pin is exact"));
}

/* the direct pass's texture bindings in rmb_rtdir.m, (texture, index) as the kernel's parameters take them */
static const char *const host_bindings[] = {
	"[ce setTexture:depth atIndex:0];", "[ce setTexture:normal atIndex:1];", "[ce setTexture:material atIndex:2];",
	"[ce setTexture:lm atIndex:3];", "[ce setTexture:base atIndex:4];", "[ce setTexture:t_vis atIndex:5];",
	"[ce setTexture:t_light atIndex:6];",
	/* TASK189 slice 2: the bounce's lightmap array, the one the stock draw samples (read at a hit, never at a pixel) */
	"[ce setTexture:(lm_ok ? atlas : white_arr) atIndex:7];",
	/* TASK432: the albedo, for its alpha, with the detail's kernel alone */
	"[ce setTexture:albedo atIndex:8];",
};

/* TASK190 slice 1: rmb_rtdir_accumulate's, rm_rtp_temporal's ten (the guides, the trace's light, the histories, the output) */
static const char *const acc_bindings[] = {
	"[ce setTexture:depth atIndex:0];", "[ce setTexture:normal atIndex:1];", "[ce setTexture:material atIndex:2];",
	"[ce setTexture:mv atIndex:3];", "[ce setTexture:light atIndex:4];", "[ce setTexture:t_hist[hist_cur] atIndex:5];",
	"[ce setTexture:t_key[hist_cur] atIndex:6];", "[ce setTexture:t_acc atIndex:7];",
	"[ce setTexture:t_hist[1 - hist_cur] atIndex:8];", "[ce setTexture:t_key[1 - hist_cur] atIndex:9];",
};

/* TASK433: the live returned light's textures, and the meter's: neither is the pixel's own lightmap */
static const char *const live_bindings[] = {
	"[ce setTexture:depth atIndex:0];", "[ce setTexture:normal atIndex:1];", "[ce setTexture:material atIndex:2];",
	"[ce setTexture:t_returned atIndex:6];", "[ce setTexture:atlas atIndex:7];", "[ce setTexture:in atIndex:3];",
	"[ce setTexture:t_returned atIndex:4];", "[ce setTexture:t_live atIndex:5];",
};
static const char *const tone_bindings[] = {
	"[ce setTexture:in atIndex:0];", "[ce setTexture:material atIndex:1];", "[ce setTexture:t_tone atIndex:2];",
};
static const char *const meter_bindings[] = { "[ce setTexture:light atIndex:0];", "[ce setTexture:material atIndex:1];",
	"[ce setTexture:air_light ? air_light : light atIndex:2];" };

/* 1 when the function headed head binds the n textures of pins, each once and no other; its body is then set aside in text */
static int
bindings_aside(char *text, const char *head, const char *const *pins, size_t n)
{
	fn_t f;
	size_t i;
	int ok;

	if (!find_fn(text, head, &f))
	{
		return 0;
	}

	ok = count_in(f.body, f.nbody, "setTexture") == (int)n;

	for (i = 0; i < n; i++)
	{
		ok = ok && (count_in(f.body, f.nbody, pins[i]) == 1);
	}

	memset(text + (f.body - text), ' ', f.nbody);
	return ok;
}

/*
 * The host half of the rule, in rmb_rtdir.m's text (src) with its
 * comments taken out: the file binds a compute texture only in
 * rmb_rtdir_trace, the seven known (texture, index) pairs, each once, and
 * none else (setTexture or setTextures anywhere), but in TASK190's
 * rmb_rtdir_accumulate, the accumulation's ten, each once, whose body is
 * then set aside for the rest of the rule, and TASK433's rmb_rtdir_live,
 * rmb_rtdir_meter_encode and rmb_rtdir_tone, likewise. NULL when it holds,
 * else the rule broken.
 */
static const char *
binding_broken(const char *src)
{
	static char text[65536];
	const size_t n = sizeof(host_bindings) / sizeof(host_bindings[0]);
	const size_t na = sizeof(acc_bindings) / sizeof(acc_bindings[0]);
	fn_t tr, acc;
	size_t i;
	int r;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "static id<MTLTexture>\nrmb_rtdir_trace(", &tr))
	{
		return "rmb_rtdir_trace is not defined once";
	}

	if (!find_fn(text, "static id<MTLTexture>\nrmb_rtdir_accumulate(", &acc))
	{
		return "rmb_rtdir_accumulate is not defined once";
	}

	r = (count_in(acc.body, acc.nbody, "setTexture") == (int)na) ? PIN_OK : PIN_BROKEN;

	for (i = 0; i < na; i++)
	{
		r = pin_and(r, pin_count(acc.body, acc.nbody, acc_bindings[i], 1));
	}

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "the accumulation binds a texture beyond its known ten");
	}

	memset(text + (acc.body - text), ' ', acc.nbody);

	if (!bindings_aside(text, "static id<MTLTexture>\nrmb_rtdir_live(", live_bindings,
		sizeof(live_bindings) / sizeof(live_bindings[0])))
	{
		return "the live returned light binds a texture beyond its known eight";
	}

	if (!bindings_aside(text, "static void\nrmb_rtdir_meter_encode(", meter_bindings,
		sizeof(meter_bindings) / sizeof(meter_bindings[0])))
	{
		return "the meter binds a texture beyond its known three";
	}

	if (!bindings_aside(text, "static id<MTLTexture>\nrmb_rtdir_tone(", tone_bindings,
		sizeof(tone_bindings) / sizeof(tone_bindings[0])))
	{
		return "the tone pass binds a texture beyond its known three";
	}

	/*
	 * TASK189 slice 2: the bounce's array the world's (rmb_rtdir_set_bounce's lmtex), bound at index 7 while it
	 * is there, its records' count taken at the encode; FIX197: a check of its own, ahead of the binding list,
	 * so a mutant of it is refused for that
	 */
	r = pin_and(pin_count(tr.body, tr.nbody, "[ce setTexture:(lm_ok ? atlas : white_arr) atIndex:7];", 1),
		pin_count(tr.body, tr.nbody, "id<MTLTexture> atlas = brec_lmtex ? rmb_texture_for_draw(brec_lmtex) : nil;", 1));
	r = pin_and(r, pin_count(text, strlen(text), "brec_lmtex = lmtex;", 1));
	r = pin_and(r, pin_count(tr.body, tr.nbody, "view.nbrec = (brec && lm_ok && geom_ok) ? (unsigned)nbrec : 0u;", 1));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "the bounce's lightmap array: index 7 is not the world's lightmap array");
	}

	r = ((count_in(text, strlen(text), "setTexture") == (int)n) && (count_in(tr.body, tr.nbody, "setTexture") == (int)n)) ?
		PIN_OK : PIN_BROKEN;

	for (i = 0; i < n; i++)
	{
		r = pin_and(r, pin_count(tr.body, tr.nbody, host_bindings[i], 1));
	}

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "the direct pass binds a texture beyond its known nine");
	}

	/* TASK188 slice 2: the lights and the emissive faces in one buffer, bound once at the kernel's index 9 */
	r = pin_and(pin_count(tr.body, tr.nbody, "[ce setBuffer:lights offset:0 atIndex:9];", 1),
		pin_count(text, strlen(text), "(n > RM_RTDIR_MAX_UPLOAD)", 1));

	if ((r != PIN_OK) || (count_in(text, strlen(text), "atIndex:9]") != 1))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN, "the lights are not one buffer at index 9 of the upload's cap");
	}

	/*
	 * TASK188 slice 3b: the frame's dynamic lights, every slot of the array
	 * bound at index 10, their count held to MTL_RTDIR_MAX_DLIGHTS and handed
	 * to the view; the own-light table at index 11, its count the view's
	 */
	r = pin_and(pin_count(tr.body, tr.nbody, "[ce setBytes:dlights length:sizeof(dlights) atIndex:10];", 1),
		pin_count(tr.body, tr.nbody, "[ce setBuffer:(selftab ? selftab : counts) offset:0 atIndex:11];", 1));
	r = pin_and(r, pin_count(text, strlen(text), "n = (n > MTL_RTDIR_MAX_DLIGHTS) ? MTL_RTDIR_MAX_DLIGHTS : n;", 1));
	r = pin_and(r, pin_count(text, strlen(text), "static rm_rtdir_dlight_t dlights[MTL_RTDIR_MAX_DLIGHTS];", 1));
	r = pin_and(r, pin_count(text, strlen(text), "view.ndlights = ndlights;", 1));
	/* TASK188 slice 3c: the table's count taken at the encode, beside its binding, whatever the order of the calls before */
	r = pin_and(r, pin_count(tr.body, tr.nbody, "view.nself = selftab ? (unsigned)nself : 0u;", 1));

	if ((r != PIN_OK) || (count_in(text, strlen(text), "atIndex:10]") != 1) || (count_in(text, strlen(text), "atIndex:11]") != 1) ||
		(count_in(text, strlen(text), "view.ndlights") != 1) || (count_in(text, strlen(text), "view.nself") != 1))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN,
			"the dynamic lights are not the bounded array at index 10, or the own-light table not the one at index 11");
	}

	return NULL;
}

/*
 * rmb_rtdir.m binds the kernel's textures, and the host half of the
 * new-binding mutant (the lightmap bound again, at a new index, for a new
 * kernel parameter) breaks it, as does a binding through setTextures.
 * A binding re-indented is still refused, and says so.
 */
static void
test_host_binding(void)
{
	static char src[65536], m[65536 + 1024];
	static const struct
	{
		const char *name, *from, *to;
	} mutants[] = {
		{ "new-binding", "\t\t[ce setTexture:t_light atIndex:6];\n",
			"\t\t[ce setTexture:t_light atIndex:6];\n\t\t[ce setTexture:lm atIndex:8];\n" },
		{ "new-binding-range", "\t\t[ce setTexture:t_light atIndex:6];\n",
			"\t\t[ce setTexture:t_light atIndex:6];\n\t\t[ce setTextures:&lm withRange:NSMakeRange(8, 1)];\n" },
		{ "lights-cap", "(n > RM_RTDIR_MAX_UPLOAD)", "(n > RM_RTL_MAX_LIGHTS)" },
		{ "lights-twice", "\t\t[ce setBuffer:lights offset:0 atIndex:9];\n",
			"\t\t[ce setBuffer:lights offset:0 atIndex:9];\n\t\t[ce setBuffer:counts offset:0 atIndex:9];\n" },
		/* TASK188 slice 3b */
		{ "dlights-cap", "\tn = (n > MTL_RTDIR_MAX_DLIGHTS) ? MTL_RTDIR_MAX_DLIGHTS : n;\n", "" },
		{ "dlights-count", "\tview.ndlights = ndlights;\n", "\tview.ndlights = 4096;\n" },
		{ "self-count", "\tview.nself = selftab ? (unsigned)nself : 0u;\n", "\tview.nself = 0xffffffffu;\n" },
		/* TASK188 slice 3c: the table's count not taken at the encode */
		{ "self-count-early", "\t\tview.nself = selftab ? (unsigned)nself : 0u;\n", "" },
		/* TASK190 slice 1: the accumulation binding the trace's own light for a new parameter */
		{ "acc-new-binding", "\t\t[ce setTexture:t_key[1 - hist_cur] atIndex:9];\n",
			"\t\t[ce setTexture:t_key[1 - hist_cur] atIndex:9];\n\t\t[ce setTexture:t_light atIndex:10];\n" },
	};
	const char *why;
	int i;

	CHECK(read_file("src/client/refresh/metal/rmb_rtdir.m", src, sizeof(src)));
	why = binding_broken(src);

	if (why)
	{
		printf("rmb_rtdir.m: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		const int applied = mutate(src, mutants[i].from, mutants[i].to, m, sizeof(m));

		why = applied ? binding_broken(m) : NULL;

		if (!applied || !why)
		{
			printf("host mutant %s: %s\n", mutants[i].name, applied ? "passes the binding check" : "does not apply");
		}

		CHECK(applied && (why != NULL));
	}

	CHECK(mutate(src, "[ce setTexture:lm atIndex:3];", "[ce setTexture:lm  atIndex:3];", m, sizeof(m)));
	why = binding_broken(m);
	CHECK(why && strstr(why, "reformatted? the pin is exact"));
}

/* the fit's samples: the channel mean, clamped to QMAX, in 1/64 steps; sums exact whatever the order */
static void
test_q(void)
{
	unsigned long s1 = 0, s2 = 0;
	int i;

	CHECK(mtl_rtdir_q(0, 0, 0) == 0);
	CHECK(mtl_rtdir_q(1, 1, 1) == 64);
	CHECK(mtl_rtdir_q(0.5f, 0, 1) == 32);
	CHECK(mtl_rtdir_q(100, 100, 100) == 1024);
	CHECK(mtl_rtdir_q(-1, -1, -1) == 0);
	CHECK(mtl_rtdir_q(NAN, 0, 0) == 0);
	CHECK(mtl_rtdir_q(INFINITY, 0, 0) == 1024);

	for (i = 0; i < 1000; i++)
	{
		s1 += mtl_rtdir_q(i / 997.0f, 0.3f, 0.1f);
		s2 += mtl_rtdir_q((999 - i) / 997.0f, 0.3f, 0.1f);
	}

	CHECK(s1 == s2);
	/* the 32-bit sums: an 8K view's samples at the most a sample holds */
	CHECK((unsigned long long)(7680 / MTL_RTDIR_FIT_STEP + 1) * (4320 / MTL_RTDIR_FIT_STEP + 1) * 1024 < 0xffffffffULL);
}

/* the stated rule: lightmap sum / raw sum, clamped; the exposure in use when nothing was sampled */
static void
test_fit(void)
{
	int fixed = -1;

	CHECK(near(rm_rtdir_fit(200, 100, 10, 1), 2.0, 1e-6));
	CHECK(near(rm_rtdir_fit(100, 400, 10, 1), 0.25, 1e-6));
	CHECK(near(rm_rtdir_fit(100, 4000, 10, 1), RM_RTDIR_FIT_MIN, 1e-6));
	CHECK(near(rm_rtdir_fit(100000, 1, 10, 1), RM_RTDIR_FIT_MAX, 1e-6));
	CHECK(near(rm_rtdir_fit(100, 0, 10, 3), 3.0, 1e-6));
	CHECK(near(rm_rtdir_fit(100, 50, 0, 3), 3.0, 1e-6));
	CHECK(near(rm_rtdir_fit(0, 50, 10, 3), RM_RTDIR_FIT_MIN, 1e-6));

	CHECK(near(rm_rtdir_exposure(0, 2.5f, &fixed), 2.5, 1e-6) && (fixed == 0));
	CHECK(near(rm_rtdir_exposure(1.5f, 2.5f, &fixed), 1.5, 1e-6) && (fixed == 1));
	CHECK(near(rm_rtdir_exposure(1000, 2.5f, &fixed), RM_RTDIR_EXPOSURE_MAX, 1e-6) && (fixed == 1));
	CHECK(near(rm_rtdir_exposure(-1, 2.5f, &fixed), 2.5, 1e-6) && (fixed == 0));
	CHECK(near(rm_rtdir_exposure(NAN, 2.5f, &fixed), 2.5, 1e-6) && (fixed == 0));
	CHECK(near(rm_rtdir_exposure(INFINITY, 2.5f, NULL), 2.5, 1e-6));
}

/*
 * TASK188 slice 3c, the exposure fit at map load, in the engine's and the
 * back end's text (scene, back) with their comments taken out: the map's
 * fit is taken once, in RM_RTDir_Lights, after its reset to 1 there; the
 * view's exposure is rm_rtdir_exposure of r_rt_direct_exposure and that
 * fit, once, in RM_RTDir_View; and the back end neither fits nor writes
 * the view's exposure. NULL when it holds, else the rule broken.
 */
static const char *
fit_rule_broken(const char *scene, const char *back)
{
	static char text[65536], btext[65536], sq[65536];
	const char *reset, *taken;
	fn_t li, vi;

	strip_comments(scene, text, sizeof(text));
	strip_comments(back, btext, sizeof(btext));

	if (!find_fn(text, "static void\nRM_RTDir_Lights(", &li) || !find_fn(text, "void\nRM_RTDir_View(", &vi))
	{
		return "RM_RTDir_Lights or RM_RTDir_View is not defined once";
	}

	reset = strstr(li.body, "dir_fit = 1.0f;");
	taken = strstr(li.body, "dir_fit = rm_rtdir_fit_tree(");

	if ((count_in(text, strlen(text), "dir_fit = ") != 2) || (count_in(li.body, li.nbody, "dir_fit = 1.0f;") != 1) ||
		(count_in(li.body, li.nbody, "dir_fit = rm_rtdir_fit_tree(") != 1) || !reset || !taken || (reset > taken))
	{
		return "the map's fit is not taken once, in RM_RTDir_Lights, after its reset";
	}

	if ((count_in(text, strlen(text), "rm_rtdir_exposure(") != 1) ||
		(pin_count(vi.body, vi.nbody, "exposure = rm_rtdir_exposure(RM_Effect(r_rt_direct_exposure), dir_fit, &dir_fixed);", 1) !=
			PIN_OK))
	{
		return "the view's exposure is not r_rt_direct_exposure's, else the map's fit";
	}

	squeeze(btext, strlen(btext), sq, sizeof(sq));

	if ((count_in(sq, strlen(sq), "view.exposure=") != 0) || (count_in(sq, strlen(sq), "view.exposure+=") != 0) ||
		(count_in(sq, strlen(sq), "view.exposure*=") != 0) || (count_in(btext, strlen(btext), "rm_rtdir_fit") != 0))
	{
		return "the back end fits or writes the view's exposure";
	}

	return NULL;
}

/* the fit-at-load pin holds on the real files, and each mutant of it is refused */
static void
test_fit_binding(void)
{
	static char scene[65536], back[65536], m[65536 + 1024];
	static const struct
	{
		const char *name, *file, *from, *to;
	} mutants[] = {
		/* the fit computed and not used: every map at 1 */
		{ "fit-ignored", "scene", "r_rt_direct_exposure), dir_fit, &dir_fixed);", "r_rt_direct_exposure), 1.0f, &dir_fixed);" },
		/* the reset dropped: a map whose fit is not reached keeps the old map's */
		{ "reset-dropped", "scene", "\tdir_fit = 1.0f;\n", "" },
		/* a fit again each view */
		{ "fit-per-view", "scene", "\texposure = rm_rtdir_exposure(",
			"\tdir_fit = rm_rtdir_fit_tree(dir_lights, dir_nlights, NULL, 0, NULL, NULL);\n\texposure = rm_rtdir_exposure(" },
		/* the back end overriding the view's exposure, so the scene's fit never reaches the kernel */
		{ "back-end-exposure", "back", "\t\t[ce setBytes:&view length:sizeof(view) atIndex:0];",
			"\t\tview.exposure = 1.0f;\n\t\t[ce setBytes:&view length:sizeof(view) atIndex:0];" },
	};
	const char *why;
	int i;

	CHECK(read_file("src/client/refresh/metal/rm_rtdirscene.c", scene, sizeof(scene)));
	CHECK(read_file("src/client/refresh/metal/rmb_rtdir.m", back, sizeof(back)));
	why = fit_rule_broken(scene, back);

	if (why)
	{
		printf("the exposure fit: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		const int sc = !strcmp(mutants[i].file, "scene");
		const int applied = mutate(sc ? scene : back, mutants[i].from, mutants[i].to, m, sizeof(m));

		why = applied ? (sc ? fit_rule_broken(m, back) : fit_rule_broken(scene, m)) : NULL;

		if (!applied || !why)
		{
			printf("fit mutant %s: %s\n", mutants[i].name, applied ? "passes the fit check" : "does not apply");
		}

		CHECK(applied && (why != NULL));
	}
}

/* a test's line test: a line that ends at x past fit_wall[0] is blocked; each line's ends recorded */
static float fit_wall[1] = { 1e30f };
static float fit_a[3], fit_b[3];

static int
fit_clear(void *ctx, const float *a, const float *b)
{
	(void)ctx;
	memcpy(fit_a, a, sizeof(fit_a));
	memcpy(fit_b, b, sizeof(fit_b));
	return b[0] < fit_wall[0];
}

static void
fit_point_light(rm_rtdir_light_t *l, float x, float y, float z, float intensity)
{
	memset(l, 0, sizeof(*l));
	l->pos[0] = x;
	l->pos[1] = y;
	l->pos[2] = z;
	l->pos[3] = intensity;
	l->color[0] = l->color[1] = l->color[2] = 1.0f;
	l->spot[3] = MTL_RTDIR_NOSPOT;
}

static void
fit_point(rm_rtdir_fitpt_t *p, float x, float lm)
{
	memset(p, 0, sizeof(*p));
	p->pos[0] = x;
	p->normal[2] = 1.0f;
	p->lm[0] = p->lm[1] = p->lm[2] = lm;
}

/* TASK188 slice 3c: which samples enter: not near black, not clipped, a number */
static void
test_fit_enters(void)
{
	const float in[][3] = { { 20, 10, 5 }, { 16, 0, 0 }, { 0, 0, 16 }, { 254, 254, 254 }, { 100, 254.5f, 3 } };
	const float out[][3] = { { 15.9f, 15.9f, 15.9f }, { 0, 0, 0 }, { -50, -50, -50 }, { 255, 10, 10 }, { 10, 10, 300 },
		{ NAN, 50, 50 }, { 50, INFINITY, 50 } };
	int i;

	CHECK(RM_RTDIR_FIT_DARK == 16.0f && RM_RTDIR_FIT_CLIP == 255.0f);

	for (i = 0; i < (int)(sizeof(in) / sizeof(in[0])); i++)
	{
		CHECK(rm_rtdir_fit_enters(in[i]) == 1);
	}

	for (i = 0; i < (int)(sizeof(out) / sizeof(out[0])); i++)
	{
		CHECK(rm_rtdir_fit_enters(out[i]) == 0);
	}
}

/* the traced light at a sample: the kernel's rule on the host, with the line test as its shadow ray */
static void
test_fit_light(void)
{
	static rm_rtdir_light_t l[64];
	const float p[3] = { 0, 0, 0 }, n[3] = { 0, 0, 1 };
	float out[3];
	unsigned long rays = 0;
	double want = 0;
	int i;

	/* one point light 100 above, intensity 300: (300 - 100) x 1, its line from 1 off the face to 1 short of the light */
	fit_point_light(&l[0], 0, 0, 100, 300);
	l[0].color[1] = 0.5f;
	fit_wall[0] = 1e30f;
	rm_rtdir_fit_light(l, 1, p, n, fit_clear, NULL, out, &rays);
	CHECK(near(out[0], 200, 1e-3) && near(out[1], 100, 1e-3) && near(out[2], 200, 1e-3) && (rays == 1));
	CHECK(near(fit_a[2], RM_RTDIR_FIT_BIAS, 1e-4) && near(fit_b[2], 99, 1e-3) && near(fit_a[0], 0, 1e-6));

	/* blocked: nothing; out of range or behind: no ray */
	fit_wall[0] = -1;
	rays = 0;
	rm_rtdir_fit_light(l, 1, p, n, fit_clear, NULL, out, &rays);
	CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0 && (rays == 1));
	fit_point_light(&l[0], 0, 0, -100, 300);
	fit_point_light(&l[1], 0, 0, 400, 300);
	rays = 0;
	rm_rtdir_fit_light(l, 2, p, n, fit_clear, NULL, out, &rays);
	CHECK(out[0] == 0 && (rays == 0));

	/* an emissive face 100 above, facing down: intensity / dist^2 */
	memset(&l[0], 0, sizeof(l[0]));
	l[0].pos[2] = 100;
	l[0].pos[3] = 1e6f;
	l[0].color[0] = l[0].color[1] = l[0].color[2] = 1.0f;
	l[0].spot[2] = -1;
	l[0].spot[3] = MTL_RTDIR_EMITTER;
	fit_wall[0] = 1e30f;
	rm_rtdir_fit_light(l, 1, p, n, fit_clear, NULL, out, NULL);
	CHECK(near(out[0], 100, 1e-3));

	/* the bound: 64 visible lights at one place sum the 16 strongest in 16 rays; behind a wall, 32 rays and nothing */
	for (i = 0; i < 64; i++)
	{
		fit_point_light(&l[i], 0, 0, 100, 300 + (float)i);
	}

	rays = 0;
	rm_rtdir_fit_light(l, 64, p, n, fit_clear, NULL, out, &rays);
	CHECK(rays == MTL_RTDIR_MAX_TRACED);

	/* each (300 + i - 100) x 1, the 16 strongest the last 16 */
	for (i = 48; i < 64; i++)
	{
		want += 200.0 + i;
	}

	CHECK(near(out[0], want, 1e-2));
	fit_wall[0] = -1;
	rays = 0;
	rm_rtdir_fit_light(l, 64, p, n, fit_clear, NULL, out, &rays);
	CHECK((rays == MTL_RTDIR_MAX_RAYS) && (out[0] == 0));
	fit_wall[0] = 1e30f;
}

/*
 * The map's exposure: a known luxel set and its ratio; an all-dark map
 * reads 1; a lit room beside a dark one that a very bright fixture
 * reaches keeps the lit room's ratio (the dark luxels and the clipped
 * one left out), where a fit over every luxel is crushed to the floor.
 */
static void
test_fit_map(void)
{
	static rm_rtdir_light_t l[2];
	static rm_rtdir_fitpt_t pts[32];
	rm_rtdir_mapfit_t f;
	int i;

	fit_wall[0] = 1e30f;

	/* the known set: a light of 300 at 100 above; lightmap 100 and 200 where the traced light is 200 */
	fit_point_light(&l[0], 0, 0, 100, 300);
	fit_point(&pts[0], 0, 100);
	fit_point(&pts[1], 0, 200);
	CHECK(mtl_rtdir_q(100 / 255.0f, 100 / 255.0f, 100 / 255.0f) == 25 && mtl_rtdir_q(200 / 255.0f, 200 / 255.0f, 200 / 255.0f) == 50);
	CHECK(near(rm_rtdir_fit_map(l, 1, pts, 2, fit_clear, NULL, &f), 0.75, 1e-6));
	CHECK((f.lm == 75) && (f.raw == 100) && (f.n == 2) && (f.dark == 0) && (f.clipped == 0) && (f.rays == 2) &&
		near(f.exposure, 0.75, 1e-6));

	/* the same with the light behind a wall: no traced light, so 1 */
	fit_wall[0] = -1;
	CHECK(near(rm_rtdir_fit_map(l, 1, pts, 2, fit_clear, NULL, &f), 1.0, 1e-6) && (f.n == 2) && (f.raw == 0));
	fit_wall[0] = 1e30f;

	/* an all-dark map: nothing enters, 1 */
	for (i = 0; i < 8; i++)
	{
		fit_point(&pts[i], (float)i, 5);
	}

	CHECK(near(rm_rtdir_fit_map(l, 1, pts, 8, fit_clear, NULL, &f), 1.0, 1e-6) && (f.n == 0) && (f.dark == 8) && (f.rays == 0));
	CHECK(near(rm_rtdir_fit_map(l, 1, NULL, 0, fit_clear, NULL, NULL), 1.0, 1e-6));
	CHECK(near(rm_rtdir_fit_map(NULL, 0, pts, 8, fit_clear, NULL, NULL), 1.0, 1e-6));

	/* one very bright fixture: 4 lit luxels (100 / 200 = 0.5), 20 dark ones (4) and 1 clipped one under it */
	fit_point_light(&l[0], 0, 0, 100, 300);
	memset(&l[1], 0, sizeof(l[1]));
	l[1].pos[0] = 10000;
	l[1].pos[2] = 50;
	l[1].pos[3] = 1e9f;
	l[1].color[0] = l[1].color[1] = l[1].color[2] = 1.0f;
	l[1].spot[2] = -1;
	l[1].spot[3] = MTL_RTDIR_EMITTER;

	for (i = 0; i < 4; i++)
	{
		fit_point(&pts[i], 0, 100);
	}

	for (i = 4; i < 24; i++)
	{
		fit_point(&pts[i], 10000, 4);
	}

	fit_point(&pts[24], 10000, 255);
	CHECK(near(rm_rtdir_fit_map(l, 2, pts, 25, fit_clear, NULL, &f), 0.5, 1e-6));
	CHECK((f.n == 4) && (f.dark == 20) && (f.clipped == 1) && (f.lm == 100) && (f.raw == 200));

	/* the same luxels all entered (each lightmap raised to the floor) take the fixture's light: crushed to the floor */
	for (i = 4; i < 25; i++)
	{
		fit_point(&pts[i], 10000, 16);
	}

	CHECK(near(rm_rtdir_fit_map(l, 2, pts, 25, fit_clear, NULL, &f), RM_RTDIR_FIT_MIN, 1e-6) && (f.n == 25));
}

/* a face's lightmap at the nearest luxel, its maps summed, the luxel held to the face */
static void
test_fit_luxel(void)
{
	/* two maps of 2 x 2 luxels, 3 bytes each */
	static const unsigned char s[2 * 4 * 3] = {
		1, 2, 3, 10, 20, 30, 4, 5, 6, 40, 50, 60,
		100, 100, 100, 101, 101, 101, 102, 102, 102, 103, 103, 103,
	};
	float out[3];

	rm_rtdir_fit_luxel(s, 1, 2, 2, 0.4f, 0.6f, out);
	CHECK(out[0] == 4 && out[1] == 5 && out[2] == 6);
	rm_rtdir_fit_luxel(s, 2, 2, 2, 0.4f, 0.6f, out);
	CHECK(out[0] == 106 && out[1] == 107 && out[2] == 108);
	rm_rtdir_fit_luxel(s, 2, 2, 2, 0.6f, 0.4f, out);
	CHECK(out[0] == 111 && out[1] == 121 && out[2] == 131);
	rm_rtdir_fit_luxel(s, 1, 2, 2, -3.0f, 9.0f, out);
	CHECK(out[0] == 4 && out[1] == 5 && out[2] == 6);
	rm_rtdir_fit_luxel(s, 1, 2, 2, 2.6f, -0.2f, out);
	CHECK(out[0] == 10 && out[1] == 20 && out[2] == 30);
	rm_rtdir_fit_luxel(s, 1, 2, 2, NAN, NAN, out);
	CHECK(out[0] == 1 && out[1] == 2 && out[2] == 3);
	rm_rtdir_fit_luxel(s, 0, 2, 2, 0, 0, out);
	CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0);
	rm_rtdir_fit_luxel(NULL, 1, 2, 2, 0, 0, out);
	CHECK(out[0] == 0);
	rm_rtdir_fit_luxel(s, 1, 0, 2, 0, 0, out);
	CHECK(out[0] == 0);
}

/* the fit's tree tests: the nodes are rm_rtdir_node_t themselves */
static void
tree_read(const void *p, rm_rtdir_node_t *out)
{
	memcpy(out, p, sizeof(*out));
}

static int
tree_line(rm_rtdir_tree_t *t, float ax, float ay, float bx, float by)
{
	const float a[3] = { ax, ay, 0 }, b[3] = { bx, by, 0 };

	return rm_rtdir_tree_clear(t, a, b);
}

/*
 * TASK188 slice 3c: the fit's line test on a tree of two nodes and three
 * leaves. The root splits at x = 0: in front (x >= 0) a node splitting at
 * y = 0, whose front leaf is empty and whose back leaf is solid; behind
 * it an empty leaf.
 */
static void
test_fit_tree(void)
{
	static rm_rtdir_node_t chain[RM_RTDIR_FIT_DEPTH + 2];
	rm_rtdir_node_t empty = { 1, 0, { 0, 0, 0 }, 0, { NULL, NULL } };
	rm_rtdir_node_t solid = { 1, RM_RTDIR_CONTENTS_SOLID | 0x40, { 0, 0, 0 }, 0, { NULL, NULL } };
	rm_rtdir_node_t back = { 1, 0x20, { 0, 0, 0 }, 0, { NULL, NULL } };
	rm_rtdir_node_t ynode = { 0, 0, { 0, 1, 0 }, 0, { &empty, &solid } };
	rm_rtdir_node_t root = { 0, 0, { 1, 0, 0 }, 0, { &ynode, &back } };
	rm_rtdir_tree_t t = { &root, tree_read, 0, 1000, 0 };
	int i, n;

	/* on one side of every plane: the empty leaf in front, the one behind */
	CHECK(tree_line(&t, 1, 1, 2, 5) == 1);
	CHECK(tree_line(&t, -1, 1, -3, -4) == 1);
	CHECK(tree_line(&t, 1, -1, 2, -5) == 0);
	CHECK(t.visits == 3 + 2 + 3);

	/* across y = 0 into the solid leaf, either way */
	CHECK(tree_line(&t, 1, 1, 1, -1) == 0);
	CHECK(tree_line(&t, 1, -1, 1, 1) == 0);

	/* across x = 0 into empty space, either way */
	CHECK(tree_line(&t, 1, 1, -1, 1) == 1);
	CHECK(tree_line(&t, -1, 1, 1, 1) == 1);

	/* out of the solid leaf across x = 0: its half is solid, wherever the other half goes */
	CHECK(tree_line(&t, 1, -1, -1, -1) == 0);
	CHECK(tree_line(&t, -1, -1, 1, -1) == 0);

	/* a point at 0 is in front: on x = 0 below y = 0 is the solid leaf, not the empty one behind */
	CHECK(tree_line(&t, 0, -1, 0, -2) == 0);
	CHECK(tree_line(&t, 0, 1, 0, 2) == 1);
	CHECK(tree_line(&t, 0, -1, -1, -1) == 0);

	/* a missing child is blocked */
	root.child[1] = NULL;
	CHECK(tree_line(&t, -1, 1, -2, 1) == 0);
	root.child[1] = &back;
	CHECK(!t.over);

	/* the depth cap: a chain of n nodes, each with the line in front, then an empty leaf at depth n */
	t.root = chain;
	t.cap = 1UL << 20;

	for (n = RM_RTDIR_FIT_DEPTH; n <= RM_RTDIR_FIT_DEPTH + 1; n++)
	{
		for (i = 0; i < n; i++)
		{
			memset(&chain[i], 0, sizeof(chain[i]));
			chain[i].normal[0] = 1;
			chain[i].dist = -1000;
			chain[i].child[0] = &chain[i + 1];
			chain[i].child[1] = &solid;
		}

		chain[n] = empty;
		CHECK(tree_line(&t, 1, 1, 2, 2) == (n == RM_RTDIR_FIT_DEPTH));
	}

	CHECK(!t.over);

	/* the visit cap: the crossing line visits four nodes; at three it is blocked, and every line after it */
	t.root = &root;
	t.visits = 0;
	t.cap = 4;
	CHECK(tree_line(&t, 1, 1, -1, 1) == 1 && t.visits == 4 && !t.over);
	t.visits = 0;
	t.cap = 3;
	CHECK(tree_line(&t, 1, 1, -1, 1) == 0 && t.over);
	t.visits = 0;
	CHECK(tree_line(&t, 1, 1, 2, 5) == 0 && t.visits == 0);

	/* no tree, no read */
	CHECK(rm_rtdir_tree_clear(NULL, (const float[3]){ 0, 0, 0 }, (const float[3]){ 1, 1, 1 }) == 0);
	t.over = 0;
	t.read = NULL;
	CHECK(tree_line(&t, 1, 1, 2, 5) == 0);
}

/* the fit over a tree: the fit_map of rm_rtdir_tree_clear, and 1 past the visit cap */
static void
test_fit_tree_map(void)
{
	rm_rtdir_node_t empty = { 1, 0, { 0, 0, 0 }, 0, { NULL, NULL } };
	rm_rtdir_tree_t t = { &empty, tree_read, 0, RM_RTDIR_FIT_VISITS, 0 };
	rm_rtdir_light_t l;
	rm_rtdir_fitpt_t p[2];
	rm_rtdir_mapfit_t f, g;
	float e;

	fit_wall[0] = 1e30f;
	fit_point_light(&l, 0, 0, 100, 300);
	fit_point(&p[0], 0, 100);
	fit_point(&p[1], 10, 120);
	e = rm_rtdir_fit_map(&l, 1, p, 2, fit_clear, NULL, &g);
	CHECK(e != 1.0f && g.n == 2);
	CHECK(rm_rtdir_fit_tree(&l, 1, p, 2, &t, &f) == e);
	CHECK(f.exposure == e && f.n == 2 && f.rays == 2 && f.visits == 2 && !f.over);

	/* past the cap: the exposure 1, and the cap said */
	t.visits = 0;
	t.cap = 1;
	CHECK(rm_rtdir_fit_tree(&l, 1, p, 2, &t, &f) == 1.0f);
	CHECK(f.exposure == 1.0f && f.over && f.visits == 1);
	CHECK(rm_rtdir_fit_tree(&l, 1, p, 2, NULL, NULL) == 1.0f);
}

/* the faces that take samples: a lightmap, and no fixture, translucent, sky or warp flag */
static void
test_fit_face(void)
{
	static const int skip[] = { 0x1, 0x4, 0x8, 0x10, 0x20 };
	int i;

	CHECK(rm_rtdir_fit_face_ok(0, 1) == 1);
	CHECK(rm_rtdir_fit_face_ok(0, 0) == 0);
	CHECK(rm_rtdir_fit_face_ok(0x2 | 0x40 | 0x80 | 0x100 | 0x200, 1) == 1);  /* slick, flowing, nodraw, hint, skip */

	for (i = 0; i < (int)(sizeof(skip) / sizeof(skip[0])); i++)
	{
		CHECK(rm_rtdir_fit_face_ok(skip[i], 1) == 0);
		CHECK(rm_rtdir_fit_face_ok(skip[i] | 0x40, 1) == 0);
	}
}

/* a sample's luxel coordinates, texturemins taken off both, and the sample stride past the cap */
static void
test_fit_st(void)
{
	const float vecs[2][4] = { { 1, 0, 0, 8 }, { 0, 1, 0, -2 } };
	const float diag[2][4] = { { 0.5f, 0.5f, 0, 0 }, { 0, 0, 2, 4 } };
	const float pos[3] = { 40, 50, 3 };
	const short mins[2] = { 32, 16 }, zero[2] = { 0, 0 }, neg[2] = { -48, -64 };
	float st[2];

	rm_rtdir_fit_st(pos, vecs, mins, st);
	CHECK(st[0] == 1.0f && st[1] == 2.0f);
	rm_rtdir_fit_st(pos, vecs, zero, st);
	CHECK(st[0] == 3.0f && st[1] == 3.0f);
	rm_rtdir_fit_st(pos, vecs, neg, st);
	CHECK(st[0] == 6.0f && st[1] == 7.0f);
	rm_rtdir_fit_st(pos, diag, mins, st);
	CHECK(st[0] == 0.8125f && st[1] == -0.375f);

	CHECK(rm_rtdir_fit_every(0, 8192) == 1);
	CHECK(rm_rtdir_fit_every(8192, 8192) == 1);
	CHECK(rm_rtdir_fit_every(8193, 8192) == 2);
	CHECK(rm_rtdir_fit_every(16384, 8192) == 2);
	CHECK(rm_rtdir_fit_every(16385, 8192) == 3);
	CHECK(rm_rtdir_fit_every(100, 0) == 1);

	/* every k-th of total points is at most cap of them */
	{
		long total, k;

		for (total = 1; total < 40000; total += 997)
		{
			k = rm_rtdir_fit_every(total, 8192);
			CHECK((total + k - 1) / k <= 8192);
			CHECK((k == 1) || ((total + k - 2) / (k - 1) > 8192));
		}
	}
}

/* a pixel's candidates: all of them up to MTL_RTDIR_MAX_RAYS; past it the strongest; ranked strongest first */
static void
test_keep(void)
{
	mtl_rtdir_keep_t k;
	unsigned i;
	int ranked = 1, strongest = 1;

	memset(&k, 0, sizeof(k));

	for (i = 0; i < MTL_RTDIR_MAX_RAYS; i++)
	{
		mtl_rtdir_keep(&k, i, 1.0f + (float)i);
	}

	CHECK((k.n == MTL_RTDIR_MAX_RAYS) && (k.capped == 0));

	/* a weaker light past the cap is dropped, an equal one too (the first weakest stays) */
	mtl_rtdir_keep(&k, 100, 0.5f);
	mtl_rtdir_keep(&k, 101, 1.0f);
	CHECK((k.n == MTL_RTDIR_MAX_RAYS) && (k.capped == 1) && (k.i[0] == 0));

	/* a stronger one replaces the weakest; ranked, it is first, and the rest follow strongest first */
	mtl_rtdir_keep(&k, 102, 50.0f);
	mtl_rtdir_keep_rank(&k);
	CHECK((k.i[0] == 102) && (k.s[0] == 50.0f));

	for (i = 1; i < MTL_RTDIR_MAX_RAYS; i++)
	{
		ranked &= (k.i[i] == MTL_RTDIR_MAX_RAYS - i) && (k.s[i] == (float)(MTL_RTDIR_MAX_RAYS - i + 1));
	}

	CHECK(ranked);

	/* 2048 lights in range, the strongest at the end: the bound's strongest are kept, strongest first */
	memset(&k, 0, sizeof(k));

	for (i = 0; i < RM_RTL_MAX_LIGHTS; i++)
	{
		mtl_rtdir_keep(&k, i, (float)i);
	}

	mtl_rtdir_keep_rank(&k);

	for (i = 0; i < MTL_RTDIR_MAX_RAYS; i++)
	{
		strongest &= (k.i[i] == RM_RTL_MAX_LIGHTS - 1 - i);
	}

	CHECK((k.n == MTL_RTDIR_MAX_RAYS) && k.capped && strongest);

	/* equal contributions rank by the buffer's order */
	memset(&k, 0, sizeof(k));

	for (i = 0; i < 10; i++)
	{
		mtl_rtdir_keep(&k, 9 - i, 2.0f);
	}

	mtl_rtdir_keep_rank(&k);

	for (i = 0, ranked = 1; i < 10; i++)
	{
		ranked &= (k.i[i] == i);
	}

	CHECK(ranked);
}

/* the kernel's choice (rm_rtdir_direct's two loops, every light whole) on the host: s[i] each light's contribution, vis[i] its ray */
typedef struct
{
	double sum;
	unsigned rays, seen, capped;
	unsigned took[MTL_RTDIR_MAX_RAYS];
} choice_t;

static choice_t
choose(const float *s, const unsigned char *vis, unsigned n)
{
	mtl_rtdir_walk_t st = mtl_rtdir_begin();
	mtl_rtdir_keep_t k;
	choice_t c;
	unsigned i, j;

	memset(&k, 0, sizeof(k));
	memset(&c, 0, sizeof(c));

	for (i = 0; i < n; i++)
	{
		if (s[i] > 0.0f)
		{
			mtl_rtdir_keep(&k, i, s[i]);
		}
	}

	mtl_rtdir_keep_rank(&k);

	for (j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)
	{
		c.rays++;

		if (!vis[k.i[j]])
		{
			continue;
		}

		c.took[st.seen] = k.i[j];
		mtl_rtdir_found(&st, k.s[j], k.s[j], k.s[j]);
		c.sum += k.s[j];
	}

	c.seen = st.seen;
	c.capped = mtl_rtdir_capped(k.capped, st);
	return c;
}

/*
 * TASK188 slice 3: the 16 lights a pixel sums are chosen among the visible
 * ones. The candidates are traced strongest first until 16 reach the
 * pixel, at most MTL_RTDIR_MAX_RAYS rays; an occluded light takes no
 * place. Past the bound (more lights in range than candidates, and fewer
 * than 16 of these visible) the weaker lights are not tried: the pixel is
 * capped.
 */
static void
test_visible_choice(void)
{
	static float s[RM_RTL_MAX_LIGHTS];
	static unsigned char vis[RM_RTL_MAX_LIGHTS];
	choice_t c, d;
	unsigned i;
	int ok;

	CHECK(MTL_RTDIR_MAX_RAYS == 32);
	CHECK(MTL_RTDIR_MAX_TRACED == 16);

	/* 20 lights, the 4 strongest occluded: the next 16 are summed, none of the occluded */
	for (i = 0; i < 20; i++)
	{
		s[i] = 100.0f - (float)i;
		vis[i] = i >= 4;
	}

	c = choose(s, vis, 20);
	CHECK((c.seen == MTL_RTDIR_MAX_TRACED) && (c.rays == 20) && (c.capped == 0));

	for (i = 0, ok = 1; i < c.seen; i++)
	{
		ok &= (c.took[i] == 4 + i);
	}

	CHECK(ok);

	/* every other light occluded, 40 in range: the first 16 visible, strongest first, in 31 rays */
	for (i = 0; i < 40; i++)
	{
		s[i] = 100.0f - (float)i;
		vis[i] = !(i & 1u);
	}

	c = choose(s, vis, 40);
	CHECK((c.seen == MTL_RTDIR_MAX_TRACED) && (c.rays == 31) && (c.capped == 0));

	for (i = 0, ok = 1; i < c.seen; i++)
	{
		ok &= (c.took[i] == 2 * i);
	}

	CHECK(ok);

	/* 40 in range and none visible: the bound, MTL_RTDIR_MAX_RAYS rays, and the pixel capped */
	memset(vis, 0, sizeof(vis));
	c = choose(s, vis, 40);
	CHECK((c.seen == 0) && (c.rays == MTL_RTDIR_MAX_RAYS) && (c.capped == 1) && (c.sum == 0));

	/* only the 33rd strongest visible: past the bound, not tried; the 32nd is the last tried */
	vis[32] = 1;
	c = choose(s, vis, 40);
	CHECK((c.seen == 0) && (c.rays == MTL_RTDIR_MAX_RAYS) && (c.capped == 1));
	vis[32] = 0;
	vis[31] = 1;
	c = choose(s, vis, 40);
	CHECK((c.seen == 1) && (c.took[0] == 31) && (c.rays == MTL_RTDIR_MAX_RAYS) && (c.capped == 1));

	/* 10 in range, 3 occluded: every one tried, 7 summed, not capped (nothing was left out) */
	for (i = 0; i < 10; i++)
	{
		vis[i] = ((i % 3) != 0) || (i == 9);
	}

	c = choose(s, vis, 10);
	CHECK((c.seen == 7) && (c.rays == 10) && (c.capped == 0));

	/* 2048 rising lights, all visible: the 16 strongest in 16 rays; all occluded: the bound */
	for (i = 0; i < RM_RTL_MAX_LIGHTS; i++)
	{
		s[i] = (float)i + 1.0f;
		vis[i] = 1;
	}

	c = choose(s, vis, RM_RTL_MAX_LIGHTS);
	CHECK((c.seen == MTL_RTDIR_MAX_TRACED) && (c.rays == MTL_RTDIR_MAX_TRACED) && (c.capped == 0) &&
		(c.took[0] == RM_RTL_MAX_LIGHTS - 1) &&
		(c.took[MTL_RTDIR_MAX_TRACED - 1] == RM_RTL_MAX_LIGHTS - MTL_RTDIR_MAX_TRACED));
	memset(vis, 0, sizeof(vis));
	c = choose(s, vis, RM_RTL_MAX_LIGHTS);
	CHECK((c.seen == 0) && (c.rays == MTL_RTDIR_MAX_RAYS) && (c.capped == 1));

	/* equal lights, all visible: the first 16 of the buffer, the same twice */
	for (i = 0; i < 40; i++)
	{
		s[i] = 5.0f;
		vis[i] = 1;
	}

	c = choose(s, vis, 40);
	d = choose(s, vis, 40);
	CHECK(!memcmp(&c, &d, sizeof(c)) && (c.seen == MTL_RTDIR_MAX_TRACED) && (c.took[0] == 0) &&
		(c.took[MTL_RTDIR_MAX_TRACED - 1] == MTL_RTDIR_MAX_TRACED - 1));
}

static void
test_pack(void)
{
	static rm_rtl_lights_t l;
	static rm_rtdir_light_t out[RM_RTL_MAX_LIGHTS];
	rm_rtdir_pack_t why;
	long n, i;

	memset(&l, 0, sizeof(l));
	l.nlights = 5;
	/* a point light */
	l.light[0].origin[0] = 1;
	l.light[0].origin[1] = 2;
	l.light[0].origin[2] = 3;
	l.light[0].intensity = 300;
	l.light[0].color[0] = 1;
	l.light[0].color[1] = 0.5f;
	l.light[0].color[2] = 0.25f;
	l.light[0].style = 5;
	/* a spotlight with its target */
	l.light[1].intensity = 200;
	l.light[1].spot = 1;
	l.light[1].cone = 60;
	l.light[1].target_state = RM_RTL_TARGET_FOUND;
	l.light[1].dir[2] = -1;
	l.light[1].style = 300;
	/* a spotlight without its target, a dark light and a NaN one: left out */
	l.light[2].intensity = 300;
	l.light[2].spot = 1;
	l.light[2].target_state = RM_RTL_TARGET_MISSING;
	l.light[3].intensity = -50;
	l.light[4].intensity = NAN;

	n = rm_rtdir_pack(&l, out, RM_RTL_MAX_LIGHTS, &why);
	CHECK(n == 2 && why.kept == 2 && why.untargeted == 1 && why.dark == 2 && why.over == 0);
	CHECK(out[0].pos[0] == 1 && out[0].pos[1] == 2 && out[0].pos[2] == 3 && out[0].pos[3] == 300);
	CHECK(out[0].color[0] == 1 && out[0].color[1] == 0.5f && out[0].color[2] == 0.25f && out[0].color[3] == 5);
	CHECK(out[0].spot[3] == MTL_RTDIR_NOSPOT && out[0].spot[0] == 0 && out[0].spot[2] == 0);
	CHECK(out[1].spot[2] == -1 && near(out[1].spot[3], 0.5, 1e-6));
	/* a style outside 0 to 255 reads 0 */
	CHECK(out[1].color[3] == 0);

	/* the cap */
	n = rm_rtdir_pack(&l, out, 1, &why);
	CHECK(n == 1 && why.over == 1);
	n = rm_rtdir_pack(NULL, out, 1, NULL);
	CHECK(n == 0);

	/* every light of a full lump */
	memset(&l, 0, sizeof(l));
	l.nlights = RM_RTL_MAX_LIGHTS;

	for (i = 0; i < RM_RTL_MAX_LIGHTS; i++)
	{
		l.light[i].intensity = 100;
	}

	n = rm_rtdir_pack(&l, out, RM_RTL_MAX_LIGHTS, &why);
	CHECK(n == RM_RTL_MAX_LIGHTS && why.over == 0 && why.clamped == 0);

	/* the intensity held to RM_RTDIR_MAX_INTENSITY: a map's light of 1e30 or FLT_MAX packs as it */
	l.light[0].intensity = 1e30f;
	l.light[1].intensity = 3.4e38f;
	l.light[2].intensity = RM_RTDIR_MAX_INTENSITY;
	n = rm_rtdir_pack(&l, out, RM_RTL_MAX_LIGHTS, &why);
	CHECK(n == RM_RTL_MAX_LIGHTS && why.clamped == 2);
	CHECK(out[0].pos[3] == RM_RTDIR_MAX_INTENSITY && out[1].pos[3] == RM_RTDIR_MAX_INTENSITY);
	CHECK(out[2].pos[3] == RM_RTDIR_MAX_INTENSITY && out[3].pos[3] == 100);
	CHECK(RM_RTDIR_MAX_INTENSITY > 8192.0 * sqrt(3.0));
	/* a count past the array is held to it */
	l.nlights = RM_RTL_MAX_LIGHTS + 10;
	n = rm_rtdir_pack(&l, out, RM_RTL_MAX_LIGHTS, &why);
	CHECK(n == RM_RTL_MAX_LIGHTS);
}

static void
test_styles(void)
{
	static float out[3 * RM_RTL_STYLES];
	float st[2][3] = { { 1, 1, 1 }, { 0.5f, NAN, 2 } };

	rm_rtdir_styles((const float (*)[3])st, 2, 1.5f, out);
	CHECK(out[0] == 1.5f && out[1] == 1.5f && out[2] == 1.5f);
	CHECK(out[3] == 0.75f && out[4] == 0.0f && out[5] == 3.0f);
	CHECK(out[6] == 1.5f && out[3 * RM_RTL_STYLES - 1] == 1.5f);
	rm_rtdir_styles(NULL, 0, 1, out);
	CHECK(out[0] == 1 && out[3 * RM_RTL_STYLES - 1] == 1);
}

static void
test_view_lines(void)
{
	static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	static const float zero[16];
	const rm_viewport_t vp = { 0, 0, 640, 480, 0, 1 };
	const float eye[3] = { 1, 2, 3 };
	rm_rtdir_view_t v;
	rm_rtdir_stats_t s;
	rm_rtdir_pack_t p;
	char line[512];

	CHECK(sizeof(rm_rtdir_view_t) == 192);
	CHECK(sizeof(rm_rtdir_dlight_t) == 48);
	CHECK(sizeof(rm_rtdir_light_t) == 48);
	CHECK(rm_rtdir_view(ident, ident, &vp, eye, 4, 2.0f, 7, 2, &v) == 1);
	CHECK(v.exposure == 2.0f && v.nlights == 7 && v.show == 2 && v.eye[0] == 1 && v.eye[2] == 3 && v.vp[2] == 640);
	/* the back end's counts, 0 until it sets them */
	CHECK(v.ndlights == 0 && v.nself == 0);
	CHECK(rm_rtdir_view(zero, ident, &vp, eye, 4, 2.0f, 7, 2, &v) == 0);
	CHECK(rm_rtdir_view(ident, ident, &vp, eye, 0, 2.0f, 7, 2, &v) == 0);

	memset(&s, 0, sizeof(s));
	s.frame = 9;
	s.pixels = 100;
	s.world = 50;
	s.inrange = 200;
	s.rays = 200;
	s.lit = 150;
	s.capped = 4;
	s.fit_lm = 10;
	s.fit_raw = 5;
	s.fit_n = 3;
	s.exposure = 2;
	s.ms = -1;
	CHECK(rm_rtdir_stats_format(&s, 256, 0, line, sizeof(line)) == 1);
	CHECK(!strcmp(line, "ref_metal: rt direct: frame 9: 100 pixels, 50 world, 256 lights, 200 in range, 200 shadow rays "
			"(4.00 a world pixel), 150 lit, 4 pixels past the bound (32 rays, 16 lights), fit 10/5 over 3 samples, "
			"exposure 2.0000 (fit), - ms"));
	/* the GPU's 64-bit counts: past 32 bits they print whole */
	s.inrange = 5000000000ULL;
	CHECK(rm_rtdir_stats_format(&s, 256, 0, line, sizeof(line)) == 1 && strstr(line, " 5000000000 in range,"));
	s.inrange = 200;
	s.ms = 1.5;
	CHECK(rm_rtdir_stats_format(&s, 256, 1, line, sizeof(line)) == 1 && strstr(line, "(r_rt_direct_exposure), 1.500 ms"));
	CHECK(rm_rtdir_stats_format(&s, 256, 1, line, 20) == 0 && line[0] == 0);

	/*
	 * TASK190 slice 1's accumulation line (rm_rtp_temporal's own GPU time), and TASK246 slice 2's rejections at its end
	 * under r_rt_stats 2: the world pixels whose history RT7 rejected and their share of the world pixels it judged
	 */
	s.tms = 0.125;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 && !strcmp(line, "ref_metal: rt direct temporal: frame 9: 0.125 ms"));
	s.tms = -1;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 && !strcmp(line, "ref_metal: rt direct temporal: frame 9: - ms"));
	s.counted = 1;
	s.rejected = 0;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 &&
			!strcmp(line, "ref_metal: rt direct temporal: frame 9: - ms, rejected 0 of 50 (0.000 %)"));
	s.rejected = 5;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 && strstr(line, "- ms, rejected 5 of 50 (10.000 %)"));
	s.rejected = 6;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 && strstr(line, "- ms, rejected 6 of 50 (12.000 %)"));
	s.world = 0;
	s.rejected = 0;
	CHECK(rm_rtdir_temporal_format(&s, line, sizeof(line)) == 1 && strstr(line, "- ms, rejected 0 of 0") && !strchr(line, '%'));
	CHECK(rm_rtdir_temporal_format(&s, line, 40) == 0 && line[0] == 0);
	CHECK(rm_rtdir_temporal_format(&s, line, 0) == 0);
	s.world = 50;
	s.counted = 0;
	s.rejected = 0;

	memset(&p, 0, sizeof(p));
	p.kept = 250;
	p.dark = 6;
	CHECK(rm_rtdir_map_format("maps/base1.bsp", &p, line, sizeof(line)) == 1);
	CHECK(!strcmp(line, "ref_metal: rt direct: maps/base1.bsp: 250 lights uploaded (6 dark, 0 spotlights without a "
			"target, 0 past the cap left out, 0 brighter than 16384 held to it)"));
	CHECK(rm_rtdir_map_format("maps/base1.bsp", &p, line, 10) == 0 && line[0] == 0);
}

/*
 * TASK188 slice 2, the emissive faces: qrad3's emit_surface falloff
 * (intensity / dist^2 x both cosines), the range its cut gives, and the
 * dispatch the kernel calls for every light of the buffer.
 */
static void
test_emit_scale(void)
{
	/* 1e6 at 100 units, both cosines 1: 100; each cosine scales it */
	CHECK(near(mtl_rtdir_emit_scale(1e6f, 100, 1, 1), 100, 1e-3));
	CHECK(near(mtl_rtdir_emit_scale(1e6f, 100, 0.5f, 1), 50, 1e-3));
	CHECK(near(mtl_rtdir_emit_scale(1e6f, 100, 1, 0.5f), 50, 1e-3));
	CHECK(near(mtl_rtdir_emit_scale(1e6f, 200, 1, 1), 25, 1e-3));
	/* behind the face, or the face behind the point: nothing (qrad3's 0.001) */
	CHECK(mtl_rtdir_emit_scale(1e6f, 100, 1, MTL_RTDIR_MIN_DOT) == 0);
	CHECK(mtl_rtdir_emit_scale(1e6f, 100, 1, -1) == 0);
	CHECK(mtl_rtdir_emit_scale(1e6f, 100, MTL_RTDIR_MIN_DOT, 1) == 0);
	/* the range: sqrt(intensity / MTL_RTDIR_EMIT_CUT), 1000 for 1e6 */
	CHECK(mtl_rtdir_emit_scale(1e6f, 1000, 1, 1) > 0);
	CHECK(mtl_rtdir_emit_scale(1e6f, 1001, 1, 1) == 0);
	CHECK(mtl_rtdir_reach(1e6f, 1000, MTL_RTDIR_EMITTER) && !mtl_rtdir_reach(1e6f, 1001, MTL_RTDIR_EMITTER));
	/* a point light's reach is its intensity, as slice 1's cheap test */
	CHECK(mtl_rtdir_reach(300, 299, MTL_RTDIR_NOSPOT) && !mtl_rtdir_reach(300, 300, MTL_RTDIR_NOSPOT));
	CHECK(mtl_rtdir_reach(300, 299, 0.9f) && !mtl_rtdir_reach(300, 0, MTL_RTDIR_NOSPOT));
	CHECK(!mtl_rtdir_reach(NAN, 10, MTL_RTDIR_EMITTER) && !mtl_rtdir_reach(1e6f, NAN, MTL_RTDIR_EMITTER));
	/* not a number, or at the face's own point */
	CHECK(mtl_rtdir_emit_scale(NAN, 100, 1, 1) == 0 && mtl_rtdir_emit_scale(1e6f, NAN, 1, 1) == 0);
	CHECK(mtl_rtdir_emit_scale(1e6f, 100, NAN, 1) == 0 && mtl_rtdir_emit_scale(1e6f, 100, 1, NAN) == 0);
	CHECK(mtl_rtdir_emit_scale(1e6f, 0, 1, 1) == 0);
	/* a point a hair from the face is finite: the distance is taken as at least 1, as qrad3 does */
	CHECK(isfinite(mtl_rtdir_emit_scale(1e6f, 1e-20f, 1, 1)) && near(mtl_rtdir_emit_scale(1e6f, 1e-20f, 1, 1), 1e6, 1e-3));
	CHECK(isfinite(mtl_rtdir_emit_scale(16384.0f * 16384.0f, 1e-20f, 1, 1)));
	CHECK(near(mtl_rtdir_emit_scale(1e6f, 0.5f, 1, 1), 1e6, 1e-3));
	/* the dispatch: the marker picks the face's falloff, any other cone the point's */
	CHECK(mtl_rtdir_contrib(1e6f, 100, 1, 1, MTL_RTDIR_EMITTER) == mtl_rtdir_emit_scale(1e6f, 100, 1, 1));
	CHECK(mtl_rtdir_contrib(300, 100, 1, 0, MTL_RTDIR_NOSPOT) == mtl_rtdir_scale(300, 100, 1, 0, MTL_RTDIR_NOSPOT));
	CHECK(mtl_rtdir_contrib(300, 100, 1, 0.5f, 0.9f) == 0);
	/* a face's direction word is its normal: a point behind it (facedot below 0) is not lit, whatever the range */
	CHECK(mtl_rtdir_contrib(1e6f, 100, 1, -0.5f, MTL_RTDIR_EMITTER) == 0);
}

/* the colour, the choice qrad3 makes (RM_RTDIR_EMIT_QRAD3_COLOUR, RM_RTDIR_EMIT_UNREAD) */
static void
test_reflectivity(void)
{
	const float bright[3] = { 0.8f, 0.6f, 0.2f }, dim[3] = { 0.4f, 0.2f, 0.1f }, bad[3] = { NAN, -1, 0.3f };
	float r[3];

	/* a largest channel of 0.5 or more: the mean as it is */
	rm_rtdir_reflectivity(bright, 1, r);
	CHECK(near(r[0], 0.8, 1e-6) && near(r[1], 0.6, 1e-6) && near(r[2], 0.2, 1e-6));
	/* under 0.5: doubled, as CalcTextureReflectivity scales the dim textures up */
	rm_rtdir_reflectivity(dim, 1, r);
	CHECK(near(r[0], 0.8, 1e-6) && near(r[1], 0.4, 1e-6) && near(r[2], 0.2, 1e-6));
	/* a texture qrad3 cannot read: 0, it lights nothing */
	rm_rtdir_reflectivity(bright, 0, r);
	CHECK((r[0] == RM_RTDIR_EMIT_UNREAD) && (r[1] == RM_RTDIR_EMIT_UNREAD) && (r[2] == RM_RTDIR_EMIT_UNREAD));
	CHECK(RM_RTDIR_EMIT_UNREAD == 0.0f);
	/* not a number or below 0: 0; the rest doubled by the largest left, 0.3 */
	rm_rtdir_reflectivity(bad, 1, r);
	CHECK((r[0] == 0) && (r[1] == 0) && near(r[2], 0.6, 1e-6));
}

/* a 64 x 32 face in the z = 100 plane facing down, its points 4 floats apart as the world's vertices */
static const float face_pts[4][4] = { { 0, 0, 100, 1 }, { 64, 0, 100, 1 }, { 64, 32, 100, 1 }, { 0, 32, 100, 1 } };

static void
face_init(rm_rtdir_face_t *f)
{
	f->pts = &face_pts[0][0];
	f->stride = 4;
	f->n = 4;
	f->normal[0] = 0;
	f->normal[1] = 0;
	f->normal[2] = -1;
}

/* one face as qrad3's emit_surface patch */
static void
test_emitter(void)
{
	const float white[3] = { 1, 1, 1 }, orange[3] = { 1, 0.5f, 0 }, faint[3] = { 0.125f, 0.125f, 0.125f };
	rm_rtdir_face_t f;
	rm_rtdir_light_t l;
	int cl = -1;

	face_init(&f);
	memset(&l, 0, sizeof(l));
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_KEPT && cl == 0);
	/* the points' mean a unit in front, the face's normal, the marker, style 0 */
	CHECK(near(l.pos[0], 32, 1e-4) && near(l.pos[1], 16, 1e-4) && near(l.pos[2], 99, 1e-4));
	CHECK((l.spot[0] == 0) && (l.spot[1] == 0) && (l.spot[2] == -1) && (l.spot[3] == MTL_RTDIR_EMITTER));
	CHECK(l.color[3] == 0);
	/* value x max(refl) x area x direct_scale: 300 x 1 x 2048 x 0.4 */
	CHECK(near(l.pos[3], 300.0 * 2048.0 * 0.4, 1e-1));
	CHECK(near(l.color[0], 1, 1e-6) && near(l.color[1], 1, 1e-6) && near(l.color[2], 1, 1e-6));

	/* a coloured texture: the light refl x refl / max, normalized, so orange's green is a quarter */
	CHECK(rm_rtdir_emitter(&f, 300, orange, &l, &cl) == RM_RTDIR_EMIT_KEPT);
	CHECK(near(l.color[0], 1, 1e-6) && near(l.color[1], 0.25, 1e-6) && (l.color[2] == 0));
	CHECK(near(l.pos[3], 300.0 * 2048.0 * 0.4, 1e-1));

	/* below qrad3's DIRECT_LIGHT (3) in every channel: no direct light; an unread texture (0) likewise */
	CHECK(rm_rtdir_emitter(&f, 23, faint, &l, &cl) == RM_RTDIR_EMIT_DIM);
	CHECK(rm_rtdir_emitter(&f, 24, faint, &l, &cl) == RM_RTDIR_EMIT_KEPT);
	{
		const float zero[3] = { 0, 0, 0 };

		CHECK(rm_rtdir_emitter(&f, 300, zero, &l, &cl) == RM_RTDIR_EMIT_DIM);
	}

	/* the intensity cap: a huge value is held to it and counted */
	CHECK(rm_rtdir_emitter(&f, 2000000000, white, &l, &cl) == RM_RTDIR_EMIT_KEPT && cl == 1);
	CHECK(l.pos[3] == RM_RTDIR_MAX_EMIT_INTENSITY && isfinite(l.pos[3]));

	/* shapeless: too few points, too many, a line, a bad normal, a value not above 0 */
	f.n = 2;
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	f.n = RM_RTDIR_EMIT_MAXPTS + 1;
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	{
		static const float line[3][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
		rm_rtdir_face_t g = { &line[0][0], 3, 3, { 0, 0, 1 } };

		CHECK(rm_rtdir_emitter(&g, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	}
	{
		static const float huge[3][3] = { { 0, 0, 0 }, { 3e38f, 0, 0 }, { 3e38f, 3e38f, 0 } };
		rm_rtdir_face_t g = { &huge[0][0], 3, 3, { 0, 0, 1 } };

		/* the points' mean overflows no float (the sums are doubles); the area is finite: held to the cap */
		CHECK(rm_rtdir_emitter(&g, 300, white, &l, &cl) == RM_RTDIR_EMIT_KEPT && cl == 1 && isfinite(l.pos[0]));
	}
	face_init(&f);
	f.normal[2] = -2;
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	f.normal[2] = NAN;
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	face_init(&f);
	CHECK(rm_rtdir_emitter(&f, 0, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);
	CHECK(rm_rtdir_emitter(NULL, 300, white, &l, &cl) == RM_RTDIR_EMIT_SHAPELESS);

	/* lit as the kernel lights it: a floor point 100 below the centre gets intensity / 99^2 */
	CHECK(rm_rtdir_emitter(&f, 300, white, &l, &cl) == RM_RTDIR_EMIT_KEPT);
	{
		const float s = mtl_rtdir_contrib(l.pos[3], 99, 1, -(0 * l.spot[0] + 0 * l.spot[1] + 1 * l.spot[2]), l.spot[3]);

		CHECK(near(s, 300.0 * 2048.0 * 0.4 / (99.0 * 99.0), 1e-2));
	}
}

/* the world's faces for test_pack_emitters: face 7 is a submodel's, the others the test face */
static int
face_of(void *ctx, long face, rm_rtdir_face_t *out)
{
	(void)ctx;

	if (face == 7)
	{
		return 0;
	}

	face_init(out);
	return 1;
}

static void
test_pack_emitters(void)
{
	static rm_rtl_emitters_t e;
	static rm_rtdir_light_t out[RM_RTDIR_MAX_EMITTERS + 8];
	rm_rtdir_emitpack_t why;
	char line[512];
	long n, i;

	memset(&e, 0, sizeof(e));
	e.ntex = 3;
	e.tex[0].read = 1;
	e.tex[0].mean[0] = e.tex[0].mean[1] = e.tex[0].mean[2] = 0.8f;
	e.tex[1].read = 0;        /* unread: qrad3's 0, so dim */
	e.tex[1].mean[0] = e.tex[1].mean[1] = e.tex[1].mean[2] = RM_RTL_UNREAD_GREY;
	e.tex[2].read = 1;        /* dim: 0.2 doubled to 0.4, value 5: 2 < 3 */
	e.tex[2].mean[0] = e.tex[2].mean[1] = e.tex[2].mean[2] = 0.2f;

	e.emit[0] = (rm_rtl_emit_t){ 0, 0, 300 };
	e.emit[1] = (rm_rtl_emit_t){ 1, 1, 300 };
	e.emit[2] = (rm_rtl_emit_t){ 2, 2, 5 };
	e.emit[3] = (rm_rtl_emit_t){ 7, 0, 300 };      /* a submodel's face: not the world's */
	e.emit[4] = (rm_rtl_emit_t){ 4, -1, 300 };     /* past the texture cap: unread */
	e.emit[5] = (rm_rtl_emit_t){ 5, 0, 200 };
	e.emit[6] = (rm_rtl_emit_t){ 6, 0, 2000000000 }; /* held to the intensity cap */
	e.n = 7;

	n = rm_rtdir_pack_emitters(&e, face_of, NULL, out, RM_RTDIR_MAX_EMITTERS, &why);
	CHECK(n == 3 && why.kept == 3);
	CHECK(why.bmodel == 1 && why.dim == 3 && why.unread == 2 && why.shapeless == 0 && why.over == 0 && why.clamped == 1);
	/* in e's order: 300, 200, the cap */
	CHECK(near(out[0].pos[3], 300.0 * 0.8 * 2048 * 0.4, 1e-1) && near(out[1].pos[3], 200.0 * 0.8 * 2048 * 0.4, 1e-1));
	CHECK(out[2].pos[3] == RM_RTDIR_MAX_EMIT_INTENSITY);

	/* the same input packs the same records */
	{
		static rm_rtdir_light_t again[RM_RTDIR_MAX_EMITTERS + 8];

		CHECK(rm_rtdir_pack_emitters(&e, face_of, NULL, again, RM_RTDIR_MAX_EMITTERS, NULL) == 3 &&
			!memcmp(out, again, 3 * sizeof(out[0])));
	}

	/* the cap: past it counted, the first ones kept */
	for (i = 0; i < RM_RTDIR_MAX_EMITTERS + 5; i++)
	{
		e.emit[i] = (rm_rtl_emit_t){ 0, 0, 300 };
	}

	e.n = RM_RTDIR_MAX_EMITTERS + 5;
	n = rm_rtdir_pack_emitters(&e, face_of, NULL, out, RM_RTDIR_MAX_EMITTERS, &why);
	CHECK(n == RM_RTDIR_MAX_EMITTERS && why.over == 5);
	CHECK(rm_rtdir_pack_emitters(NULL, face_of, NULL, out, RM_RTDIR_MAX_EMITTERS, &why) == 0 && why.kept == 0);
	CHECK(rm_rtdir_pack_emitters(&e, NULL, NULL, out, RM_RTDIR_MAX_EMITTERS, &why) == 0);

	/* the buffer holds both kinds */
	CHECK(RM_RTDIR_MAX_UPLOAD == RM_RTL_MAX_LIGHTS + RM_RTDIR_MAX_EMITTERS);

	memset(&why, 0, sizeof(why));
	why.kept = 214;
	why.dim = 2;
	CHECK(rm_rtdir_emit_format("maps/base1.bsp", &why, line, sizeof(line)) == 1);
	CHECK(!strcmp(line, "ref_metal: rt direct: maps/base1.bsp: 214 emissive faces uploaded (0 not the world's, "
			"0 shapeless, 2 below qrad3's direct light, 0 of an unread texture, 0 past the cap of 2048 left out, "
			"0 held to the intensity cap)"));
	CHECK(rm_rtdir_emit_format("maps/base1.bsp", &why, line, 10) == 0 && line[0] == 0);
}

/*
 * The candidates a pixel traces are chosen deterministically: with point
 * lights and emitters in one buffer, the MTL_RTDIR_MAX_RAYS strongest of
 * those in range, the same set for the same input, ranked strongest
 * first. The selection mtl_rtdir_keep runs per light as the kernel's loop
 * does.
 */
static void
test_mixed_choice(void)
{
	mtl_rtdir_keep_t a, b;
	unsigned i;
	int same = 1;

	memset(&a, 0, sizeof(a));
	memset(&b, 0, sizeof(b));

	/* 40 lights: even ones points, odd ones faces, contributions by the kernel's dispatch */
	for (i = 0; i < 40; i++)
	{
		const float s = (i & 1u) ? mtl_rtdir_contrib(4e5f, 50.0f + (float)i, 1, 1, MTL_RTDIR_EMITTER) :
			mtl_rtdir_contrib(400, 100.0f + (float)i, 1, 0, MTL_RTDIR_NOSPOT);

		if (s > 0)
		{
			mtl_rtdir_keep(&a, i, s);
			mtl_rtdir_keep(&b, i, s);
		}
	}

	mtl_rtdir_keep_rank(&a);
	mtl_rtdir_keep_rank(&b);
	CHECK(a.n == MTL_RTDIR_MAX_RAYS && a.capped);

	for (i = 0; i < a.n; i++)
	{
		same = same && (a.i[i] == b.i[i]) && (a.s[i] == b.s[i]) && ((i == 0) || (a.s[i - 1] >= a.s[i]));
	}

	CHECK(same);

	/* the points (400 - d: 300 down to 262) outshine the faces (4e5 / d^2: 154 down to 50): the 20 points, then the 12 nearest faces */
	for (i = 0, same = 1; i < a.n; i++)
	{
		same = same && (a.i[i] == ((i < 20) ? 2 * i : 2 * (i - 20) + 1));
	}

	CHECK(same);

	/* a face near the point beats them all and takes the weakest kept face's place */
	mtl_rtdir_keep(&a, 41, mtl_rtdir_contrib(4e5f, 20, 1, 1, MTL_RTDIR_EMITTER));
	mtl_rtdir_keep_rank(&a);
	CHECK(a.n == MTL_RTDIR_MAX_RAYS && a.i[0] == 41 && a.i[MTL_RTDIR_MAX_RAYS - 1] == 21);
}

/* the mode itself: RT-primary is chosen where the device traces rays, and reads 0 where it does not */
static void
test_mode(void)
{
	int why = -1;

	CHECK(rm_pres_decide(3, RM_RTG_COMPUTE, &why) == RM_PRES_RTPRIMARY && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(3, RM_RTG_RENDER, &why) == RM_PRES_RTPRIMARY && why == RM_PRES_WHY_OK);
	CHECK(rm_pres_decide(3, RM_RTG_NONE, &why) == RM_PRES_STOCK && why == RM_PRES_WHY_NORT);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_direct", 0) == 1);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", 1) == 0);
	CHECK(rm_pres_value(RM_PRES_STOCK, "r_rt_direct", 0) == 0);
	CHECK(rm_pres_value(RM_PRES_ENHANCED, "r_rt_direct", 0) == 0);
	CHECK(rm_pres_value(RM_PRES_RETRO, "r_rt_direct", 0) == 0);
}

/*
 * TASK188 slice 3b: the dynamic light's falloff (mtl_rtdir_dlight_add, the
 * kernel's) against the stock rule, gl1's R_AddDynamicLights as the
 * lightmap takes it (rm_lm_dlight), at the one luxel of a 1 x 1 surface
 * on the plane z = 0 whose texture axes are the compiler's base axes at
 * scale 1: the light's height, its offset in the plane and its intensity
 * at a few radii, the cut at DLIGHT_CUTOFF on both sides, and the values.
 */
static void
test_dlight(void)
{
	static const float normal[3] = { 0, 0, 1 }, vecs0[4] = { 1, 0, 0, 0 }, vecs1[4] = { 0, 1, 0, 0 };
	static const float color[3] = { 1.0f, 0.5f, 0.25f };
	/* x, y, height, intensity, the add gl1 gives */
	static const float cases[][5] = {
		{ 0, 0, 10, 300, 290 },             /* straight above */
		{ 100, 0, 10, 300, 190 },           /* 100 out in the plane */
		{ 100, 60, 50, 300, 120 },          /* frad 250, fdist 100 + 60 / 2 */
		{ -150, 40, 50, 300, 80 },          /* frad 250, fdist 150 + 20 */
		{ 185, 0, 50, 300, 65 },            /* just inside the radius: 185 < 250 - 64 */
		{ 186, 0, 50, 300, 0 },             /* at it: nothing */
		{ 250, 0, 50, 300, 0 },             /* past it */
		{ 0, 0, 200, 300, 100 },            /* frad 100 */
		{ 0, 0, 236, 300, 0 },              /* frad 64: fdist 0 is not below 0 */
		{ 0, 0, 240, 300, 0 },              /* frad 60, under the cutoff */
		{ 33.7f, -12.2f, 20.5f, 200, 179.5f - 39.0f },  /* fractional: truncated offsets 33 and 12, 33 + 6 */
		{ 500, 300, 100, 1000, 900 - 650 }, /* a big light: 500 + 300 / 2 */
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		float bl[3] = { 0, 0, 0 };
		const float o[3] = { cases[i][0], cases[i][1], cases[i][2] };
		const float a = mtl_rtdir_dlight_add(mtl_rts_v3(0, 0, 0), mtl_rts_v3(0, 0, 1), mtl_rts_v3(o[0], o[1], o[2]),
				cases[i][3]);
		int k;

		CHECK(rm_lm_dlight(bl, 1, 1, normal, 0, vecs0, vecs1, 0, 0, o, cases[i][3], color) == 1);
		CHECK(near(a, cases[i][4], 1e-3));

		for (k = 0; k < 3; k++)
		{
			CHECK(near(bl[k], a * color[k], 1e-3));
		}
	}

	/* behind the plane: gl1 marks the front only, so the kernel adds nothing there */
	CHECK(mtl_rtdir_dlight_add(mtl_rts_v3(0, 0, 0), mtl_rts_v3(0, 0, 1), mtl_rts_v3(0, 0, -10), 300) == 0.0f);
	/* the same light on a wall (normal +x), the in-plane offsets on y and z */
	CHECK(near(mtl_rtdir_dlight_add(mtl_rts_v3(0, 0, 0), mtl_rts_v3(1, 0, 0), mtl_rts_v3(50, 100, 60), 300), 250 - 130, 1e-3));
	/* a value that is not a number adds nothing */
	CHECK(!(mtl_rtdir_dlight_add(mtl_rts_v3(0, 0, 0), mtl_rts_v3(0, 0, 1), mtl_rts_v3(0, 0, 10), NAN) > 0.0f));

	/* the record: origin and intensity, the colour; one rm_dlight_ok refuses is not taken */
	{
		const float org[3] = { 1, 2, 3 }, bad[3] = { NAN, 0, 0 }, far[3] = { 2e9f, 0, 0 };
		rm_rtdir_dlight_t d;

		CHECK(rm_rtdir_dlight(org, color, 200, &d) == 1);
		CHECK(d.pos[0] == 1 && d.pos[2] == 3 && d.pos[3] == 200 && d.color[1] == 0.5f && d.color[3] == 0);
		CHECK(rm_rtdir_dlight(bad, color, 200, &d) == 0);
		CHECK(rm_rtdir_dlight(far, color, 200, &d) == 0);
		CHECK(rm_rtdir_dlight(org, color, INFINITY, &d) == 0);
		CHECK(rm_rtdir_dlight(NULL, color, 200, &d) == 0);
	}
}

/*
 * The ray bound with N dynamic lights, a host model of the kernel's walks:
 * with every map light and every dynamic light in range and seen, a pixel
 * traces its map lights' walk (at most MTL_RTDIR_MAX_RAYS) and one ray a
 * dynamic light up to MTL_RTDIR_MAX_DLIGHTS, whatever N the view says; the
 * carried bit of each is its own.
 */
static void
test_dlight_bound(void)
{
	static const unsigned ns[] = { 0, 1, 4, 31, 32, 33, 100, 4096, 0xffffffffu };
	size_t a;
	unsigned i, bits = 0;

	for (a = 0; a < sizeof(ns) / sizeof(ns[0]); a++)
	{
		unsigned rays = 0;

		for (i = 0; mtl_rtdir_dlight_walk(i, ns[a]); i++)
		{
			rays++;
		}

		CHECK(rays == ((ns[a] < MTL_RTDIR_MAX_DLIGHTS) ? ns[a] : MTL_RTDIR_MAX_DLIGHTS));
	}

	/* the pixel's whole bound: the map's candidates and the dynamic lights */
	{
		mtl_rtdir_keep_t k;
		unsigned j, seen = 0, rays = 0;

		k.n = 0;
		k.capped = 0;

		for (i = 0; i < 4096; i++)
		{
			mtl_rtdir_keep(&k, i, 1.0f + (float)(i % 7));
		}

		mtl_rtdir_keep_rank(&k);

		/* every map light occluded: the walk tries all its candidates */
		for (j = 0; mtl_rtdir_walk(j, k.n, seen); j++)
		{
			rays++;
		}

		for (i = 0; mtl_rtdir_dlight_walk(i, 4096); i++)
		{
			rays++;
		}

		CHECK(rays == MTL_RTDIR_MAX_RAYS + MTL_RTDIR_MAX_DLIGHTS && rays == 64);
	}

	for (i = 0; i < MTL_RTDIR_MAX_DLIGHTS; i++)
	{
		CHECK(mtl_rtdir_dlight_bit(i) == (1u << i));
		CHECK(!(bits & mtl_rtdir_dlight_bit(i)));
		bits |= mtl_rtdir_dlight_bit(i);
	}

	CHECK(bits == 0xffffffffu && mtl_rtdir_dlight_bit(32) == 0 && mtl_rtdir_dlight_bit(0xffffffffu) == 0);
	/* the refdef's own bound */
	CHECK(MTL_RTDIR_MAX_DLIGHTS == RM_MAX_DLIGHTS);
}

/* the world's faces for test_self: face 3 is a submodel's, the others a test face */
static int
self_face(void *ctx, long face, rm_rtdir_face_t *out)
{
	(void)ctx;

	if (face == 3)
	{
		return 0;
	}

	face_init(out);
	return 1;
}

/*
 * The emissive faces' own light: qrad3's patch light, its word (rounded,
 * held to MTL_RTDIR_SELF_MAX, none without MTL_RTDIR_SELF_ON) and the
 * per-triangle table the kernel looks it up in, over the map's surface
 * records: an emitter's triangles marked, a dim face's, a submodel's, a
 * face past the records and one whose record leaves the buffer not.
 */
static void
test_self(void)
{
	static rm_rtl_emitters_t e;
	static const rm_surfrec_t recs[6] = {
		{ .first_index = 0, .num_indices = 6 }, { .first_index = 6, .num_indices = 9 },
		{ .first_index = 15, .num_indices = 3 }, { .first_index = 18, .num_indices = 6 },
		{ .first_index = 24, .num_indices = 3 }, { .first_index = 27, .num_indices = 300 },
	};
	const float refl[3] = { 0.8f, 0.4f, 0.2f };
	unsigned table[10], w;
	float rgb[3];
	mtl_rgba_t c;
	int i;

	/* the patch light: 300 x refl x refl / 0.8 */
	CHECK(rm_rtdir_patch_light(300, refl, rgb) == 1);
	CHECK(near(rgb[0], 240, 1e-3) && near(rgb[1], 60, 1e-3) && near(rgb[2], 15, 1e-3));
	CHECK(rm_rtdir_patch_light(3, refl, rgb) == 0 && rgb[0] == 0 && rgb[2] == 0);   /* 2.4: under DIRECT_LIGHT */
	CHECK(rm_rtdir_patch_light(0, refl, rgb) == 0);

	/* the word: rounded, held, none without the flag */
	w = mtl_rtdir_self_pack(240, 60.4f, 15.6f);
	c = mtl_rtdir_self(w);
	CHECK((w & MTL_RTDIR_SELF_ON) && c.r == 240 && c.g == 60 && c.b == 16 && c.a == 1);
	c = mtl_rtdir_self(mtl_rtdir_self_pack(5000, NAN, -3));
	CHECK(c.r == MTL_RTDIR_SELF_MAX && c.g == 0 && c.b == 0 && c.a == 1);
	c = mtl_rtdir_self(0);
	CHECK(c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0);
	c = mtl_rtdir_self(~MTL_RTDIR_SELF_ON);
	CHECK(c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0);

	memset(&e, 0, sizeof(e));
	e.ntex = 1;
	e.tex[0].read = 1;
	e.tex[0].mean[0] = 0.8f;
	e.tex[0].mean[1] = 0.4f;
	e.tex[0].mean[2] = 0.2f;
	e.emit[0] = (rm_rtl_emit_t){ 1, 0, 300 };     /* triangles 2 to 4 */
	e.emit[1] = (rm_rtl_emit_t){ 2, 0, 3 };       /* dim */
	e.emit[2] = (rm_rtl_emit_t){ 3, 0, 300 };     /* a submodel's */
	e.emit[3] = (rm_rtl_emit_t){ 4, 0, 600 };     /* triangle 8 */
	e.emit[4] = (rm_rtl_emit_t){ 5, 0, 300 };     /* its record leaves the buffer */
	e.emit[5] = (rm_rtl_emit_t){ 9, 0, 300 };     /* past the records */
	e.n = 6;

	memset(table, 0xff, sizeof(table));
	CHECK(rm_rtdir_self_table(&e, self_face, NULL, recs, 6, table, 10) == 2);

	for (i = 0; i < 10; i++)
	{
		c = mtl_rtdir_self(table[i]);

		if ((i >= 2) && (i <= 4))
		{
			CHECK(c.a == 1 && c.r == 240 && c.g == 60 && c.b == 15);
		}
		else if (i == 8)
		{
			CHECK(c.a == 1 && c.r == 480 && c.g == 120 && c.b == 30);
		}
		else
		{
			CHECK(table[i] == 0);
		}
	}

	/* no table, and no emitters: every triangle 0 */
	CHECK(rm_rtdir_self_table(&e, self_face, NULL, recs, 6, NULL, 10) == -1);
	CHECK(rm_rtdir_self_table(&e, self_face, NULL, recs, 6, table, 0) == -1);
	memset(table, 0xff, sizeof(table));
	CHECK(rm_rtdir_self_table(NULL, self_face, NULL, recs, 6, table, 10) == 0 && table[0] == 0 && table[9] == 0);
}

/* ---- TASK189, PM7 slice 1: the sky light and the sun ------------------------------------ */

/* the kernel's statement of the two terms: from their rays alone, the same point and normal as the traced light's */
#define KERNEL_OPEN \
	"const float3 open = world ? rm_rtdir_open(v, px, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f), ias,\n" \
	"\t\t\tinst, tmat, ntris, tile, t) : float3(0.0f);"

/* rm_rtdir_open's parameters: the view, the pixel and its point, the scene, the noise tile and the tally; no texture */
#define OPEN_PARAMS \
	"(constant rm_rtdir_view &v, uint2 px, float3 p, float3 n, instance_acceleration_structure ias,\n" \
	"\t\tdevice const uint *inst, device const uchar *tmat, uint ntris, device const ushort *tile, thread rm_rtdir_tally &t)"

/*
 * rm_rtdir_open's body, whole: one sky ray, cosine-weighted from the
 * tile's numbers moved on by the view's frame, its term the sky's colour
 * where it reached the sky; one sun ray toward the sun where the pixel
 * faces it, its term the sun's colour times its visibility and N.L; each
 * under mtl_rtsky_traces
 */
#define OPEN_BODY \
	"{\n" \
	"\tconst float3 o = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);\n" \
	"\tconst mtl_rtao_v3_t nv = mtl_rtao_v3(n.x, n.y, n.z);\n" \
	"\tfloat3 sum = float3(0.0f);\n" \
	"\n" \
	"\tif (mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SKY, max(v.sky.r, max(v.sky.g, v.sky.b))))\n" \
	"\t{\n" \
	"\t\tconst float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 0u)], v.frame, 0u);\n" \
	"\t\tconst float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 1u)], v.frame, 1u);\n" \
	"\t\tconst mtl_rtao_v3_t d = mtl_rtsky_dir(nv, u, w);\n" \
	"\t\tconst float hit = rm_rtdir_sky_hit(ray(o, float3(d.x, d.y, d.z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);\n" \
	"\n" \
	"\t\tt.sky_rays++;\n" \
	"\t\tt.sky_hits += (hit > 0.5f) ? 1u : 0u;\n" \
	"\t\tsum += float3(mtl_rtsky_term(v.sky.r, hit), mtl_rtsky_term(v.sky.g, hit), mtl_rtsky_term(v.sky.b, hit));\n" \
	"\t}\n" \
	"\n" \
	"\tif (mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SUN, max(v.sun.r, max(v.sun.g, v.sun.b))))\n" \
	"\t{\n" \
	"\t\tconst float nl = mtl_rtsun_ndotl(nv, mtl_rtao_v3(v.sun_dir.x, v.sun_dir.y, v.sun_dir.z));\n" \
	"\n" \
	"\t\tif (nl > 0.0f)\n" \
	"\t\t{\n" \
	"\t\t\tconst float vis = rm_rtdir_sun_seen(v, px, o, ias, inst, tmat, ntris, tile, t);\n" \
	"\n" \
	"\t\t\tsum += float3(mtl_rtsky_term(v.sun.r, vis * nl), mtl_rtsky_term(v.sun.g, vis * nl),\n" \
	"\t\t\t\t\tmtl_rtsky_term(v.sun.b, vis * nl));\n" \
	"\t\t}\n" \
	"\t}\n" \
	"\n" \
	"\treturn sum;\n" \
	"}"

/* TASK447: one ray to the sun's middle where it has no width, else its rays to the points of its disc, and their mean */
#define SUN_SEEN_BODY \
	"{\n" \
	"\tconst uint h = MTL_RTAO_TILE / 2;\n" \
	"\tfloat u, w, lit = 0.0f;\n" \
	"\n" \
	"\tif (!(v.sun_dir.w > 0.0f))\n" \
	"\t{\n" \
	"\t\tlit = rm_rtdir_sky_hit_of(ray(o, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris,\n" \
	"\t\t\tmtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own));\n" \
	"\t\tt.sun_rays++;\n" \
	"\t\tt.sun_lit += (lit > 0.5f) ? 1u : 0u;\n" \
	"\t\treturn lit;\n" \
	"\t}\n" \
	"\n" \
	"\tu = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x + h, px.y + h, 0u)], v.frame, 0u);\n" \
	"\tw = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x + h, px.y + h, 1u)], v.frame, 1u);\n" \
	"\n" \
	"\tfor (int k = 0; k < MTL_RTDIR_SUN_RAYS; k++)\n" \
	"\t{\n" \
	"\t\tconst mtl_rtao_v3_t d = mtl_rtdir_sun_ray(mtl_rtao_v3(v.sun_dir.x, v.sun_dir.y, v.sun_dir.z), v.sun_dir.w, k, u, w);\n" \
	"\n" \
	"\t\tlit += rm_rtdir_sky_hit_of(ray(o, float3(d.x, d.y, d.z), 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris,\n" \
	"\t\t\tmtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own));\n" \
	"\t}\n" \
	"\n" \
	"\tt.sun_rays += MTL_RTDIR_SUN_RAYS;\n" \
	"\tt.sun_lit += uint(lit);\n" \
	"\treturn lit / float(MTL_RTDIR_SUN_RAYS);\n" \
	"}"

/* rm_rtdir_sky_hit's walk: RT2's rule at each face (mtl_rtsky_at), nothing met shadowed, at most MTL_RTSUN_LAYERS + 1 */
#define SKY_HIT_BODY \
	"{\n" \
	"\tintersector<triangle_data, instancing> isect;\n" \
	"\n" \
	"\tisect.assume_geometry_type(geometry_type::triangle);\n" \
	"\n" \
	"\tfor (int layer = 0; layer <= MTL_RTSUN_LAYERS; layer++)\n" \
	"\t{\n" \
	"\t\tintersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, mask);\n" \
	"\t\tuint b, m = 0xffu, at;\n" \
	"\n" \
	"\t\tif (hit.type == intersection_type::none)\n" \
	"\t\t{\n" \
	"\t\t\treturn 0.0f;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tb = inst[2 * hit.instance_id];\n" \
	"\n" \
	"\t\tif (b != 0xffffffffu)\n" \
	"\t\t{\n" \
	"\t\t\tm = (b + hit.primitive_id < ntris) ? (uint)tmat[b + hit.primitive_id] : (uint)MTL_GB_MAT_WORLD;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tat = mtl_rtsky_at(m, layer);\n" \
	"\n" \
	"\t\tif (at != MTL_RTSUN_AT_PASS)\n" \
	"\t\t{\n" \
	"\t\t\treturn (at == MTL_RTSUN_AT_LIT) ? 1.0f : 0.0f;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tr.min_distance = hit.distance + 0.01f;\n" \
	"\n" \
	"\t\tif (!(r.min_distance < r.max_distance))\n" \
	"\t\t{\n" \
	"\t\t\treturn 0.0f;\n" \
	"\t\t}\n" \
	"\t}\n" \
	"\n" \
	"\treturn 0.0f;\n" \
	"}"

/* the write's addition: mtl_rtsky_light of the exposed light and the two terms, alone under views 5 and 6 */
#define OUT_OPEN_BODY \
	"{\n" \
	"\tmtl_rgba_t l;\n" \
	"\n" \
	"\tl.r = c.r;\n" \
	"\tl.g = c.g;\n" \
	"\tl.b = c.b;\n" \
	"\tl.a = c.a;\n" \
	"\tl = mtl_rtsky_light(l, open.r, open.g, open.b, mtl_rtsky_alone(show), lim);\n" \
	"\treturn float4(l.r, l.g, l.b, l.a);\n" \
	"}"

/*
 * The sky light's and the sun's rules in the kernel's text (src) with its
 * comments taken out: the two terms come from rm_rtdir_open alone, whose
 * parameters hold no texture and whose body is pinned whole (one sky ray
 * and one sun ray, each under its view's and colour's test, the sky ray's
 * noise moved on by the view's frame); their rays walk rm_rtdir_sky_hit,
 * RT2's sun rule, pinned whole; they join the exposed light once, in the
 * world's write, through rm_rtdir_out_open. NULL when it holds, else the
 * first rule broken.
 */
static const char *
open_broken(const char *src)
{
	static char text[65536];
	fn_t k, open, sun, hit, out;
	int r;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "kernel void\nrm_rtdir_trace(", &k) || !find_fn(text, "static float3\nrm_rtdir_open(", &open) ||
		!find_fn(text, "static float\nrm_rtdir_sky_hit_of(", &hit) || !find_fn(text, "static float4\nrm_rtdir_out_open(", &out))
	{
		return "rm_rtdir_open, rm_rtdir_sky_hit or rm_rtdir_out_open is not defined once";
	}

	r = pin_and(pin_count(k.body, k.nbody, KERNEL_OPEN, 1), pin_count(k.body, k.nbody, KERNEL_WRITE, 1));

	if ((r != PIN_OK) || (words_in(k.body, k.nbody, "open") != 2) || (count_in(text, strlen(text), "rm_rtdir_open(") != 2) ||
		(count_in(text, strlen(text), "rm_rtdir_out_open(") != 2))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN, "the sky light and the sun do not join the exposed light once, in the world's write");
	}

	if ((r = pin_is(open.params, open.nparams, OPEN_PARAMS)) != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_open's parameters are not the view, the point, the scene, the tile and the tally");
	}

	if ((r = pin_is(open.body, open.nbody, OPEN_BODY)) != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_open is not one sky ray and one sun ray by their rules");
	}

	if (!find_fn(text, "static float\nrm_rtdir_sun_seen(", &sun) || (pin_is(sun.body, sun.nbody, SUN_SEEN_BODY) != PIN_OK))
	{
		return "rm_rtdir_sun_seen is not one ray to the sun's middle, or the mean of its rays by the tile's numbers of the frame";
	}

	if ((r = pin_is(hit.body, hit.nbody, SKY_HIT_BODY)) != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_sky_hit is not RT2's sun rule at each face");
	}

	r = pin_and(pin_is(out.params, out.nparams, "(float4 c, float3 open, uint show, float lim)"), pin_is(out.body, out.nbody, OUT_OPEN_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_out_open is not mtl_rtsky_light of the exposed light and the terms");
	}

	/* the rays and the noise: the two calls of the walk, the tile read twice and named nowhere else */
	/* slice 2: and the bounce's two numbers, read in rm_rtdir_bounce (bounce_broken); TASK447: and the sun ray's two */
	if ((count_in(text, strlen(text), "rm_rtdir_sky_hit_of(") != 4) || (count_in(text, strlen(text), "rm_rtdir_sky_hit(") != 2) ||
		(count_in(text, strlen(text), "tile[") != 6) ||
		(words_in(text, strlen(text), "tile") != 13) || (count_in(text, strlen(text), "mtl_rtsky_at(") != 1))
	{
		return "the sky's and the sun's rays are not rm_rtdir_open's two, on the tile's noise";
	}

	return NULL;
}

/*
 * mtl_rtsky_traces's body, whole (round 1 of TASK189 slice 1): the picture
 * traces both terms, views 5 and 6 one each, every other view neither, so
 * view 1 is the direct term alone and view 3 is view 1 without its shadows
 */
#define TRACES_BODY \
	"{\n" \
	"\tif (!(scale > 0.0f))\n" \
	"\t{\n" \
	"\t\treturn 0;\n" \
	"\t}\n" \
	"\n" \
	"\tif (show == 0u)\n" \
	"\t{\n" \
	"\t\treturn 1;\n" \
	"\t}\n" \
	"\n" \
	"\treturn (show == ((term == MTL_RTSKY_TERM_SKY) ? MTL_RTSKY_SHOW_SKY : MTL_RTSKY_SHOW_SUN)) ? 1 : 0;\n" \
	"}"

/* which views trace the two terms, in the header's text (src) with its comments taken out: NULL when it holds */
static const char *
traces_broken(const char *src)
{
	static char text[65536];
	fn_t f;
	int r;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "static inline int\nmtl_rtsky_traces(", &f))
	{
		return "mtl_rtsky_traces is not defined once";
	}

	r = pin_and(pin_is(f.params, f.nparams, "(unsigned show, unsigned term, float scale)"), pin_is(f.body, f.nbody, TRACES_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "mtl_rtsky_traces does not trace the two terms under the picture and their views alone, and nowhere else");
	}

	if ((count_in(text, strlen(text), "MTL_RTSKY_SHOW_SKY 5u") != 1) || (count_in(text, strlen(text), "MTL_RTSKY_SHOW_SUN 6u") != 1))
	{
		return "the views of the two terms alone are not 5 and 6";
	}

	return NULL;
}

/*
 * The kernel's file holds the sky's and the sun's rules, and each mutant
 * of one breaks a check (open_broken's, or kernel_broken's for the
 * lightmap): nothing met counts as the sky (sky-miss-lit), any face as
 * the sky (sky-any-face), the layers unbounded (sky-layers), a second sky
 * ray (sky-two-rays, the ray bound), the noise's frame left out (the seed,
 * sky-no-frame), the sky traced under any view (sky-ungated), the terms
 * dropped from the write (open-dropped), the sun without N.L (sun-no-ndotl),
 * toward the normal (sun-dir), from a face turned away (sun-backface), the
 * terms reading the lightmap (open-reads-lm), the views of a term alone
 * ignored (alone-ignored), the terms added before the exposure
 * (open-exposed), and the sky or the sun traced under view 1 (round 1:
 * sky-view-dropped and sun-view-dropped in the kernel; view1-both,
 * view1-sun and views-low in mtl_rtsky_math.h, judged by traces_broken),
 * which would add them to the direct term alone.
 */
static void
test_open_kernel(void)
{
	static char src[65536], hdr[65536], m[65536 + 1024], m2[65536 + 1024];
	const char *why;
	int i, refused = 0;

	static const struct
	{
		const char *name, *edit[3][2];
	} mutants[] = {
		{ "sky-miss-lit", { { "\t\t\treturn 0.0f;\n\t\t}\n\n\t\tb = inst[2 * hit.instance_id];\n\n\t\tif (b != 0xffffffffu)",
			"\t\t\treturn 1.0f;\n\t\t}\n\n\t\tb = inst[2 * hit.instance_id];\n\n\t\tif (b != 0xffffffffu)" } } },
		{ "sky-any-face", { { "at = mtl_rtsky_at(m, layer);", "at = (m == m) ? MTL_RTSUN_AT_LIT : MTL_RTSUN_AT_LIT;" } } },
		{ "sky-layers", { { "for (int layer = 0; layer <= MTL_RTSUN_LAYERS; layer++)\n\t{\n\t\tintersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, mask);\n\t\tuint b, m = 0xffu, at;",
			"for (int layer = 0; layer <= 64; layer++)\n\t{\n\t\tintersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, mask);\n\t\tuint b, m = 0xffu, at;" } } },
		{ "sky-two-rays", { { "\t\tt.sky_rays++;\n",
			"\t\tt.sky_rays++;\n\t\tsum += v.sky.rgb * rm_rtdir_sky_hit(ray(o, n, 0.0f, MTL_RTSUN_RANGE), ias, inst, tmat, ntris);\n" } } },
		{ "sky-no-frame", { { "const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 1u)], v.frame, 1u);",
			"const float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 1u)], 0u, 1u);" } } },
		{ "sun-no-frame", { { "px.y + h, 0u)], v.frame, 0u)", "px.y + h, 0u)], 0u, 0u)" } } },
		{ "sun-one-of-four", { { "k < MTL_RTDIR_SUN_RAYS", "k < 1" } } },
		{ "sun-always-wide", { { "\tif (!(v.sun_dir.w > 0.0f))\n", "\tif (v.sun_dir.w < 0.0f)\n" } } },
		{ "sky-ungated", { { "mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SKY, max(v.sky.r, max(v.sky.g, v.sky.b)))",
			"(max(v.sky.r, max(v.sky.g, v.sky.b)) > 0.0f)" } } },
		{ "open-dropped", { { "rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w)", "rm_rtdir_out(raw, v.exposure, v.sun.w), float3(0.0f), v.show, v.sun.w)" } } },
		{ "sun-no-ndotl", { { "mtl_rtsky_term(v.sun.r, vis * nl)", "mtl_rtsky_term(v.sun.r, vis)" } } },
		{ "sun-dir", { { "ray(o, v.sun_dir.xyz, 0.0f, MTL_RTSUN_RANGE)", "ray(o, n, 0.0f, MTL_RTSUN_RANGE)" } } },
		{ "sun-backface", { { "\t\tif (nl > 0.0f)\n", "\t\tif (nl > -2.0f)\n" } } },
		{ "open-reads-lm", { { "device const ushort *tile, thread rm_rtdir_tally &t)\n{",
			"device const ushort *tile, thread rm_rtdir_tally &t, texture2d<float, access::read> lm)\n{" },
			{ "\tconst mtl_rtao_v3_t nv = mtl_rtao_v3(n.x, n.y, n.z);\n\tfloat3 sum = float3(0.0f);\n",
				"\tconst mtl_rtao_v3_t nv = mtl_rtao_v3(n.x, n.y, n.z);\n\tfloat3 sum = lm.read(px).rgb;\n" },
			{ "ntris, tile, t) : float3(0.0f);", "ntris, tile, t, lm) : float3(0.0f);" } } },
		{ "alone-ignored", { { "mtl_rtsky_alone(show)", "0" } } },
		{ "open-exposed", { { KERNEL_WRITE, "light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw + open, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);" } } },
		{ "sky-view-dropped", { { "mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SKY,", "mtl_rtsky_traces(0u, MTL_RTSKY_TERM_SKY," } } },
		{ "sun-view-dropped", { { "mtl_rtsky_traces(v.show, MTL_RTSKY_TERM_SUN,", "mtl_rtsky_traces(v.show & 4u, MTL_RTSKY_TERM_SUN," } } },
	};

	/* mutants of mtl_rtsky_math.h that let view 1 trace and add the sky or the sun */
	static const struct
	{
		const char *name, *from, *to;
	} hmutants[] = {
		{ "view1-both", "\tif (show == 0u)\n", "\tif (show <= 1u)\n" },
		{ "view1-sun", "(term == MTL_RTSKY_TERM_SKY) ? MTL_RTSKY_SHOW_SKY : MTL_RTSKY_SHOW_SUN",
			"(term == MTL_RTSKY_TERM_SKY) ? MTL_RTSKY_SHOW_SKY : ((show == 1u) ? 1u : MTL_RTSKY_SHOW_SUN)" },
		{ "views-low", "\tif (show == 0u)\n", "\tif (show <= 2u)\n" },
	};

	CHECK(read_file("src/client/refresh/metal/common/mtl_rtsky_math.h", hdr, sizeof(hdr)));
	why = traces_broken(hdr);

	if (why)
	{
		printf("mtl_rtsky_math.h: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(hmutants) / sizeof(hmutants[0])); i++)
	{
		const int applied = mutate(hdr, hmutants[i].from, hmutants[i].to, m, sizeof(m));

		why = applied ? traces_broken(m) : NULL;

		if (!applied || !why)
		{
			printf("sky mutant %s: %s\n", hmutants[i].name, applied ? "passes the views' check" : "does not apply");
		}

		CHECK(applied && (why != NULL));
		refused += (applied && why) ? 1 : 0;
	}

	CHECK(read_file("src/client/refresh/metal/rm_rtdir.metal", src, sizeof(src)) && stock_unit(src, NULL));
	why = open_broken(src);

	if (why)
	{
		printf("rm_rtdir.metal: %s\n", why);
	}

	CHECK(why == NULL);
	CHECK(kernel_broken(src) == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		int applied = 1, e;

		strcpy(m, src);

		for (e = 0; applied && (e < 3) && mutants[i].edit[e][0]; e++)
		{
			strcpy(m2, m);
			applied = mutate(m2, mutants[i].edit[e][0], mutants[i].edit[e][1], m, sizeof(m));
		}

		why = applied ? open_broken(m) : NULL;

		if (applied && !why)
		{
			why = kernel_broken(m);
		}

		/* by hand: RM_RTDIR_MUTANTS=<dir> writes each mutant to <dir>/<name>.metal, to compile it */
		if (applied && getenv("RM_RTDIR_MUTANTS"))
		{
			char path[1024];
			FILE *o;

			snprintf(path, sizeof(path), "%s/%s.metal", getenv("RM_RTDIR_MUTANTS"), mutants[i].name);
			o = fopen(path, "wb");

			if (o)
			{
				fputs(m, o);
				fclose(o);
			}

			printf("sky mutant %s: %s\n", mutants[i].name, why ? why : "passes the sky check");
		}

		if (!applied || !why)
		{
			printf("sky mutant %s: %s\n", mutants[i].name, applied ? "passes the sky check" : "does not apply");
		}

		CHECK(applied && (why != NULL));
		refused += (applied && why) ? 1 : 0;
	}

	/* check-ref-metal.sh counts these in its direct-light segment */
	printf("rm_rtdir_test: %d sky mutants refused\n", refused);
}

/* a host mirror of rm_rtdir_sky_hit's walk over the faces a ray meets, nearest first (n of them): 1 when it reaches the sky */
static float
sky_walk(const unsigned *mats, int n)
{
	int layer;

	for (layer = 0; layer <= MTL_RTSUN_LAYERS; layer++)
	{
		unsigned at;

		if (layer >= n)
		{
			return 0.0f;
		}

		at = mtl_rtsky_at(mats[layer], layer);

		if (at != MTL_RTSUN_AT_PASS)
		{
			return (at == MTL_RTSUN_AT_LIT) ? 1.0f : 0.0f;
		}
	}

	return 0.0f;
}

/* the sky light's and the sun's arithmetic, the ray bound, the view, the line, and the AO off under the mode */
static void
test_sky_sun(void)
{
	static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	static const unsigned sky[] = { 4 }, world[] = { 1 }, alias[] = { 0xff }, water_sky[] = { 3, 5, 4 };
	static const unsigned four_sky[] = { 3, 3, 5, 3, 4 }, five_sky[] = { 3, 3, 5, 3, 3, 4 }, water_wall[] = { 3, 1, 4 };
	const rm_viewport_t vp = { 0, 0, 640, 480, 0, 1 };
	const float eye[3] = { 0, 0, 0 }, skyc[3] = { 0.2f, 0.4f, 0.6f }, dir[3] = { 0, 0, 1 }, sunc[3] = { 0.35f, 0.3f, 0.2f };
	const float bad[3] = { NAN, 0, 1 }, neg[3] = { -1, INFINITY, 0.5f };
	const mtl_rgba_t zero = { 0, 0, 0, 0 }, half = { 0.5f, 0.5f, 0.5f, 1 };
	rm_rtdir_view_t v;
	rm_rtdir_stats_t s;
	mtl_rgba_t c;
	char line[512];
	double mz = 0, mx = 0, my = 0;
	int i, j, ok = 1;

	/* a sky hit gives the sky's colour, any other face or nothing gives 0 */
	CHECK(sky_walk(sky, 1) == 1.0f && mtl_rtsky_term(0.3f, sky_walk(sky, 1)) == 0.3f);
	CHECK(sky_walk(world, 1) == 0.0f && mtl_rtsky_term(0.3f, sky_walk(world, 1)) == 0.0f);
	CHECK(sky_walk(alias, 1) == 0.0f);
	CHECK(sky_walk(NULL, 0) == 0.0f);
	CHECK(sky_walk(water_sky, 3) == 1.0f);
	CHECK(sky_walk(water_wall, 3) == 0.0f);
	/* behind MTL_RTSUN_LAYERS water and translucent faces the sky is reached, behind one more it is not */
	CHECK(sky_walk(four_sky, 5) == 1.0f && MTL_RTSUN_LAYERS == 4);
	CHECK(sky_walk(five_sky, 6) == 0.0f);
	CHECK(mtl_rtsky_term(NAN, 1) == 0.0f && mtl_rtsky_term(0.5f, NAN) == 0.0f && mtl_rtsky_term(-1, 1) == 0.0f);

	/* RT2's rule at every face and layer, unchanged */
	for (i = 0; i < 256; i++)
	{
		for (j = 0; j <= MTL_RTSUN_LAYERS + 1; j++)
		{
			ok = ok && (mtl_rtsky_at((unsigned)i, j) == mtl_rtsun_step(mtl_rtsun_at((unsigned)i), j));
		}
	}

	CHECK(ok);

	/* the sun lit against occluded, as RT2 adds its term (mtl_rtsun_light on a black base), without the floor */
	for (i = 0; i < 2; i++)
	{
		for (j = 0; j <= 4; j++)
		{
			const float vis = (float)i, nl = (float)j / 4.0f;
			const mtl_rgba_t rt2 = mtl_rtsun_light(zero, 1u, MTL_RTSUN_C_LIT, vis, nl, sunc[0], sunc[1], sunc[2], 1.0f);

			c = mtl_rtsky_light(zero, mtl_rtsky_term(sunc[0], vis * nl), mtl_rtsky_term(sunc[1], vis * nl),
					mtl_rtsky_term(sunc[2], vis * nl), 0, 1.0f);
			CHECK(fabsf(c.r - rt2.r) < 1e-6f && fabsf(c.g - rt2.g) < 1e-6f && fabsf(c.b - rt2.b) < 1e-6f);
			CHECK((i == 0) ? (c.r == 0.0f) : (fabsf(c.r - sunc[0] * nl) < 1e-6f));
		}
	}

	/* a face turned from the sun takes nothing, as RT2's N.L */
	CHECK(mtl_rtsun_ndotl(mtl_rtao_v3(0, 0, 1), mtl_rtao_v3(0, 0, -1)) == 0.0f);
	CHECK(mtl_rtsun_ndotl(mtl_rtao_v3(0, 0, 1), mtl_rtao_v3(0, 0, 1)) == 1.0f);

	/* which views trace which term: the picture both, views 1 to 4 neither (view 1 the direct term alone), 5 and 6 one each */
	CHECK(mtl_rtsky_traces(0, MTL_RTSKY_TERM_SKY, 1) && mtl_rtsky_traces(0, MTL_RTSKY_TERM_SUN, 1));

	for (i = 1; i <= 4; i++)
	{
		CHECK(!mtl_rtsky_traces((unsigned)i, MTL_RTSKY_TERM_SKY, 1) && !mtl_rtsky_traces((unsigned)i, MTL_RTSKY_TERM_SUN, 1));
	}

	CHECK(!mtl_rtsky_traces(7, MTL_RTSKY_TERM_SKY, 1) && !mtl_rtsky_traces(7, MTL_RTSKY_TERM_SUN, 1));
	CHECK(mtl_rtsky_traces(5, MTL_RTSKY_TERM_SKY, 1) && !mtl_rtsky_traces(5, MTL_RTSKY_TERM_SUN, 1));
	CHECK(!mtl_rtsky_traces(6, MTL_RTSKY_TERM_SKY, 1) && mtl_rtsky_traces(6, MTL_RTSKY_TERM_SUN, 1));
	CHECK(!mtl_rtsky_traces(0, MTL_RTSKY_TERM_SKY, 0) && !mtl_rtsky_traces(0, MTL_RTSKY_TERM_SUN, NAN));
	CHECK(mtl_rtsky_alone(5) && mtl_rtsky_alone(6) && !mtl_rtsky_alone(0) && !mtl_rtsky_alone(1) && !mtl_rtsky_alone(4));

	/* the ray bound: one sky ray and one sun ray a pixel, beside the direct light's */
	CHECK(MTL_RTSKY_RAYS == 1 && MTL_RTSKY_SUN_RAYS == 4);
	/* slice 2: and one bounce ray */
	CHECK(MTL_RTSKY_BOUNCE_RAYS == 1);
	CHECK(MTL_RTSKY_PIXEL_RAYS == MTL_RTDIR_MAX_RAYS + MTL_RTDIR_MAX_DLIGHTS + 7 && MTL_RTSKY_PIXEL_RAYS == 71);

	/* the sky ray: unit, above the plane by MTL_RTAO_MIN_COS, cosine-weighted (mean cosine 2/3), the whole circle */
	for (i = 0; i < 64; i++)
	{
		for (j = 0; j < 64; j++)
		{
			const mtl_rtao_v3_t d = mtl_rtsky_dir(mtl_rtao_v3(0, 0, 1), ((float)i + 0.5f) / 64.0f, ((float)j + 0.5f) / 64.0f);
			const mtl_rtao_v3_t e = mtl_rtsky_dir(mtl_rtao_v3(0.6f, 0, -0.8f), ((float)i + 0.5f) / 64.0f, ((float)j + 0.5f) / 64.0f);
			const float len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z), le = sqrtf(e.x * e.x + e.y * e.y + e.z * e.z);

			ok = ok && (fabsf(len - 1) < 1e-4f) && (fabsf(le - 1) < 1e-4f) && (d.z >= MTL_RTAO_MIN_COS - 1e-5f) &&
				(0.6f * e.x - 0.8f * e.z >= MTL_RTAO_MIN_COS - 1e-5f);
			mz += d.z;
			mx += d.x;
			my += d.y;
		}
	}

	CHECK(ok);
	CHECK(fabs(mz / 4096 - 2.0 / 3.0) < 0.01 && fabs(mx / 4096) < 0.01 && fabs(my / 4096) < 0.01);

	/* the light the resolve reads with the terms: after the exposure, clamped, the terms alone under views 5 and 6 */
	c = mtl_rtsky_light(half, 0.25f, 0.0f, 0.75f, 0, 1.0f);
	CHECK(near(c.r, 0.6, 1e-6) && near(c.g, 0.4, 1e-6) && c.b == 1.0f && c.a == 1.0f);
	c = mtl_rtsky_light(half, 0.25f, 0.0f, 0.75f, 1, 1.0f);
	CHECK(c.r == 0.25f && c.g == 0.0f && c.b == 0.75f && c.a == 1.0f);
	c = mtl_rtsky_light(half, NAN, -2.0f, INFINITY, 0, 1.0f);
	CHECK(c.r == 0.0f && c.g == 0.0f && c.b == 1.0f);

	/* the sky's scale, and the view's terms */
	CHECK(rm_rtdir_sky_scale(NAN) == 0 && rm_rtdir_sky_scale(-1) == 0 && rm_rtdir_sky_scale(INFINITY) == 0);
	CHECK(rm_rtdir_sky_scale(2) == 2 && rm_rtdir_sky_scale(99) == MTL_RTSKY_SCALE_MAX);
	CHECK(offsetof(rm_rtdir_view_t, frame) == 120 && offsetof(rm_rtdir_view_t, sun_dir) == 128);
	CHECK(offsetof(rm_rtdir_view_t, sun) == 144 && offsetof(rm_rtdir_view_t, sky) == 160);
	CHECK(rm_rtdir_view(ident, ident, &vp, eye, 4, 1.0f, 3, 0, &v) == 1);
	/* rm_rtdir_view alone traces neither term: their colours 0 */
	CHECK(v.sky[0] == 0 && v.sky[2] == 0 && v.sun[0] == 0 && v.sun[2] == 0 && v.frame == 0);
	rm_rtdir_view_open(&v, skyc, 2, dir, sunc, 77);
	CHECK(fabsf(v.sky[0] - 0.4f) < 1e-6f && fabsf(v.sky[1] - 0.8f) < 1e-6f && fabsf(v.sky[2] - 1.2f) < 1e-6f && v.sky[3] == 0);
	CHECK(v.sun[0] == sunc[0] && v.sun[2] == sunc[2] && v.sun_dir[2] == 1 && v.sun_dir[3] == 0 && v.frame == 77);
	rm_rtdir_view_open(&v, NULL, 2, bad, sunc, 1);
	CHECK(v.sky[0] == 0 && v.sky[1] == 0 && v.sun[0] == 0 && v.sun[1] == 0 && v.sun_dir[0] == 0);
	rm_rtdir_view_open(&v, neg, 1, dir, neg, 1);
	CHECK(v.sky[0] == 0 && v.sky[1] == 0 && v.sky[2] == 0.5f && v.sun[0] == 0 && v.sun[1] == 0 && v.sun[2] == 0.5f);
	rm_rtdir_view_open(&v, skyc, NAN, dir, NULL, 1);
	CHECK(v.sky[1] == 0 && v.sun[1] == 0 && v.sun_dir[2] == 1);

	/* the r_rt_stats 2 line */
	memset(&s, 0, sizeof(s));
	s.frame = 9;
	s.world = 50;
	s.sky_rays = 50;
	s.sky_hits = 20;
	s.sun_rays = 30;
	s.sun_lit = 10;
	s.bounce_rays = 50;
	s.bounce_hits = 40;
	CHECK(rm_rtdir_open_format(&s, line, sizeof(line)) && !strcmp(line,
		"ref_metal: rt direct sky: frame 9: 50 world, 50 sky rays (20 reached the sky), 30 sun rays (10 lit), "
		"50 bounce rays (40 read a lightmap), at most 71 rays a pixel"));
	CHECK(!rm_rtdir_open_format(&s, line, 16) && line[0] == 0);

	/* the AO off under RT-primary and on under enhanced, as the overlay reads r_rt_ao; RT2's sun likewise, its scale the user's */
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", 1) == 0 && rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_ao", 0) == 0);
	CHECK(rm_pres_value(RM_PRES_ENHANCED, "r_rt_ao", 0) == 1 && rm_pres_value(RM_PRES_ENHANCED, "r_rt_ao", 1) == 1);
	CHECK(rm_pres_value(RM_PRES_STOCK, "r_rt_ao", 0) == 0 && rm_pres_value(RM_PRES_STOCK, "r_rt_ao", 1) == 1);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_sun", 1) == 0 && rm_pres_value(RM_PRES_ENHANCED, "r_rt_sun", 0) == 1);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_sunscale", 0.5f) == 0.5f);
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_direct_sky", 0.5f) == 0.5f);
}

/* ---- TASK447: the sun's width --------------------------------------------------------- */

/* of n x n sun rays from a point, the share that passes a straight edge dist away which covers everything left of x */
static double
sun_passes(mtl_rtao_v3_t l, mtl_rtao_v3_t across, float spread, double dist, double x, int n)
{
	int i, j, lit = 0;

	for (i = 0; i < n; i++)
	{
		for (j = 0; j < n; j++)
		{
			const mtl_rtao_v3_t d = mtl_rtdir_sun_dir(l, spread, ((float)i + 0.5f) / (float)n, ((float)j + 0.5f) / (float)n);
			const double along = (double)d.x * l.x + (double)d.y * l.y + (double)d.z * l.z;
			const double side = (double)d.x * across.x + (double)d.y * across.y + (double)d.z * across.z;

			lit += (side / along * dist > x) ? 1 : 0;
		}
	}

	return (double)lit / ((double)n * n);
}

static void
test_sun_width(void)
{
	/* up, down, level on each side, the low suns, one just under the horizon; and one unit vector across each */
	static const float suns[][6] = {
		{ 0, 0, 1, 1, 0, 0 }, { 0, 0, -1, 1, 0, 0 }, { 1, 0, 0, 0, 0, 1 }, { 0, -1, 0, 1, 0, 0 },
		{ -0.3171156f, -0.8712678f, 0.3746066f, 0.9396926f, -0.3420201f, 0 }, { 0.6f, 0, -0.8f, 0, 1, 0 },
	};
	const float spread = (float)tan(1.5 * M_PI / 180), vz[3] = { 1, 2, 3 };
	rm_rtdir_view_t v;
	size_t k;
	int i, j;

	for (k = 0; k < sizeof(suns) / sizeof(suns[0]); k++)
	{
		const mtl_rtao_v3_t l = mtl_rtao_v3(suns[k][0], suns[k][1], suns[k][2]);
		const mtl_rtao_v3_t across = mtl_rtao_v3(suns[k][3], suns[k][4], suns[k][5]);
		mtl_rtao_v3_t d = mtl_rtdir_sun_dir(l, 0.0f, 0.3f, 0.7f);
		double mx = 0, my = 0, mz = 0, worst = 0, unit = 0, square = 0;

		/* no width: the vector itself, every bit, so the picture is the one before */
		CHECK(!memcmp(&d, &l, sizeof(l)));
		d = mtl_rtdir_sun_dir(l, NAN, 0.3f, 0.7f);
		CHECK(!memcmp(&d, &l, sizeof(l)));

		/* a width: unit vectors, none past the disc's rim, spread evenly about the middle */
		for (i = 0; i < 64; i++)
		{
			for (j = 0; j < 64; j++)
			{
				double along, t2, len;

				d = mtl_rtdir_sun_dir(l, spread, ((float)i + 0.5f) / 64, ((float)j + 0.5f) / 64);
				len = sqrt((double)d.x * d.x + (double)d.y * d.y + (double)d.z * d.z);
				along = (double)d.x * l.x + (double)d.y * l.y + (double)d.z * l.z;
				t2 = len * len / (along * along) - 1;
				unit = fmax(unit, fabs(len - 1));
				worst = fmax(worst, t2);
				square += t2 / 4096;
				mx += d.x / 4096.0;
				my += d.y / 4096.0;
				mz += d.z / 4096.0;
			}
		}

		CHECK(unit < 1e-5);
		CHECK(sqrt(worst) < spread * 1.01 && sqrt(worst) > spread * 0.97);
		CHECK(fabs(mx - l.x) < 0.001 && fabs(my - l.y) < 0.001 && fabs(mz - l.z) < 0.001);
		CHECK(fabs(square / (spread * spread) - 0.5) < 0.02);   /* evenly over the disc: the mean of the radius squared is half */

		/*
		 * a shadow's edge: half of the sun at the edge itself; its light comes in over 2 x spread x the distance,
		 * so 8 units of distance make an edge under half a unit wide and 500 one of 26
		 */
		CHECK(fabs(sun_passes(l, across, spread, 500, 0, 64) - 0.5) < 0.03);
		CHECK(sun_passes(l, across, spread, 8, -0.25, 64) == 1 && sun_passes(l, across, spread, 8, 0.25, 64) == 0);
		CHECK(sun_passes(l, across, spread, 500, -14, 64) == 1 && sun_passes(l, across, spread, 500, 14, 64) == 0);
		CHECK(fabs(sun_passes(l, across, spread, 500, -6.5, 64) - 0.805) < 0.03);
		CHECK(fabs(sun_passes(l, across, spread, 500, 6.5, 64) - 0.195) < 0.03);
		CHECK(sun_passes(l, across, 0.0f, 500, -0.01, 8) == 1 && sun_passes(l, across, 0.0f, 500, 0.01, 8) == 0);
	}

	/*
	 * a pixel's rays lie apart: whatever its two numbers, the light at the edge itself is one to three of the four, and
	 * over the numbers it comes out at half; a quarter of the way in it is never dark; and each ray keeps to its own ring
	 * of the disc, all rings of one area
	 */
	{
		const mtl_rtao_v3_t l = mtl_rtao_v3(suns[4][0], suns[4][1], suns[4][2]);
		const mtl_rtao_v3_t across = mtl_rtao_v3(suns[4][3], suns[4][4], suns[4][5]);
		int least = 9, most = 0, in = 9, sum = 0, off = 0;

		for (i = 0; i < 64 * 64; i++)
		{
			int n = 0, n2 = 0;

			for (j = 0; j < MTL_RTDIR_SUN_RAYS; j++)
			{
				const mtl_rtao_v3_t d = mtl_rtdir_sun_ray(l, spread, j, ((float)(i % 64) + 0.5f) / 64, ((float)(i / 64) + 0.5f) / 64);
				const float side = (d.x * across.x + d.y * across.y + d.z * across.z) / spread;
				const double c = (double)d.x * l.x + (double)d.y * l.y + (double)d.z * l.z;
				const double ring = (1.0 / (c * c) - 1.0) / ((double)spread * spread) * MTL_RTDIR_SUN_RAYS;

				n += (side > 0) ? 1 : 0;
				n2 += (side > -0.5f) ? 1 : 0;
				off += (ring < j - 0.05 || ring > j + 1.05) ? 1 : 0;
			}

			least = (n < least) ? n : least;
			most = (n > most) ? n : most;
			in = (n2 < in) ? n2 : in;
			sum += n;
		}

		CHECK(least >= 1 && most <= 3 && in >= 2);
		CHECK(off == 0);
		CHECK(near(sum / (4096.0 * MTL_RTDIR_SUN_RAYS), 0.5, 0.01));
	}

	/* r_rt_sun_soft into the view: the width across, so half of it; what is no width is none, and it ends at the most */
	memset(&v, 0, sizeof(v));
	rm_rtdir_view_open(&v, NULL, 0, vz, vz, 0);
	CHECK(v.sun_dir[3] == 0);
	rm_rtdir_view_soft(&v, 3);
	CHECK(near(v.sun_dir[3], tan(1.5 * M_PI / 180), 1e-7) && v.sun_dir[0] == 1 && v.sun_dir[2] == 3);
	rm_rtdir_view_soft(&v, 1000);
	CHECK(near(v.sun_dir[3], tan(0.5 * MTL_RTDIR_SUN_WIDTH_MAX * M_PI / 180), 1e-7));
	rm_rtdir_view_soft(&v, NAN);
	CHECK(v.sun_dir[3] == 0);
	rm_rtdir_view_soft(&v, 3);
	rm_rtdir_view_soft(&v, -1);
	CHECK(v.sun_dir[3] == 0);
	rm_rtdir_view_soft(&v, INFINITY);
	CHECK(v.sun_dir[3] == 0);
	rm_rtdir_view_soft(&v, 3);
	rm_rtdir_view_soft(&v, 0);
	CHECK(v.sun_dir[3] == 0);
}

/* ---- TASK189, PM7 slice 2: the bounce ------------------------------------------------- */

/* rm_rtdir_bounce's and rm_rtdir_tri_lm's parameters and bodies, and mtl_rtsky_math.h's bounce rules, whole */
#define BOUNCE_PARAMS \
	"(constant rm_rtdir_view &v, uint2 px, float3 p, float3 n, instance_acceleration_structure ias,\n" \
	"\t\tdevice const uint *inst, device const uchar *tmat, uint ntris, device const ushort *tile,\n" \
	"\t\ttexture2d_array<float> atlas, device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g,\n" \
	"\t\tdevice const uint *brec, thread rm_rtdir_tally &t)"
#define BOUNCE_BODY \
	"{\n" \
	"\tintersector<triangle_data, instancing> isect;\n" \
	"\tfloat3 o, dir;\n" \
	"\tray r;\n" \
	"\n" \
	"\tif (!mtl_rtsky_bounces(v.show, v.bounce.x))\n" \
	"\t{\n" \
	"\t\treturn float3(0.0f);\n" \
	"\t}\n" \
	"\n" \
	"\to = p + n * mtl_rtao_bias(distance(p, v.eye.xyz), v.bias_k);\n" \
	"\n" \
	"\t{\n" \
	"\t\tconst float u = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 2u)], v.frame, 2u);\n" \
	"\t\tconst float w = mtl_rtao_noise(tile[mtl_rtao_tile_index(px.x, px.y, 3u)], v.frame, 3u);\n" \
	"\t\tconst mtl_rtao_v3_t d = mtl_rtsky_dir(mtl_rtao_v3(n.x, n.y, n.z), u, w);\n" \
	"\n" \
	"\t\tdir = float3(d.x, d.y, d.z);\n" \
	"\t}\n" \
	"\n" \
	"\tisect.assume_geometry_type(geometry_type::triangle);\n" \
	"\tr = ray(o, dir, 0.0f, MTL_RTSUN_RANGE);\n" \
	"\tt.bounce_rays++;\n" \
	"\n" \
	"\tfor (int face = 0; face <= MTL_RTDIR_LAYERS; face++)\n" \
	"\t{\n" \
	"\t\tintersection_result<triangle_data, instancing> hit = isect.intersect(r, ias, MTL_RTAO_MASK);\n" \
	"\t\tuint b, tri = 0xffffffffu, m = 0xffu, at, rec, slice;\n" \
	"\t\tfloat2 st;\n" \
	"\t\tfloat3 l;\n" \
	"\n" \
	"\t\tif (hit.type == intersection_type::none)\n" \
	"\t\t{\n" \
	"\t\t\treturn float3(0.0f);\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tb = inst[2 * hit.instance_id];\n" \
	"\n" \
	"\t\tif (b != 0xffffffffu)\n" \
	"\t\t{\n" \
	"\t\t\ttri = b + hit.primitive_id;\n" \
	"\t\t\tm = (tri < ntris) ? (uint)tmat[tri] : (uint)MTL_GB_MAT_WORLD;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tat = mtl_rtsky_bounce_at(m, face);\n" \
	"\n" \
	"\t\tif (at == MTL_RTSKY_BOUNCE_PASS)\n" \
	"\t\t{\n" \
	"\t\t\tr.min_distance = hit.distance + 0.01f;\n" \
	"\n" \
	"\t\t\tif (!(r.min_distance < r.max_distance))\n" \
	"\t\t\t{\n" \
	"\t\t\t\treturn float3(0.0f);\n" \
	"\t\t\t}\n" \
	"\n" \
	"\t\t\tcontinue;\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tif ((at != MTL_RTSKY_BOUNCE_SHADE) || (tri >= v.nbrec))\n" \
	"\t\t{\n" \
	"\t\t\treturn float3(0.0f);\n" \
	"\t\t}\n" \
	"\n" \
	"\t\trec = brec[tri];\n" \
	"\t\tslice = mtl_rtsky_brec_slice(rec);\n" \
	"\n" \
	"\t\tif ((slice == MTL_RTSKY_NOLM) || (slice >= atlas.get_array_size()) ||\n" \
	"\t\t\t!rm_rtdir_tri_lm(verts, idx, g, tri, hit.triangle_barycentric_coord, st))\n" \
	"\t\t{\n" \
	"\t\t\treturn float3(0.0f);\n" \
	"\t\t}\n" \
	"\n" \
	"\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n" \
	"\t\tt.bounce_hits++;\n" \
	"\t\treturn float3(mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 0u), l.r, v.bounce.x),\n" \
	"\t\t\t\tmtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 1u), l.g, v.bounce.x),\n" \
	"\t\t\t\tmtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 2u), l.b, v.bounce.x));\n" \
	"\t}\n" \
	"\n" \
	"\treturn float3(0.0f);\n" \
	"}"

#define TRI_LM_PARAMS \
	"(device const float4 *verts, device const uint *idx, constant rm_rtdir_geom &g, uint tri, float2 bc,\n" \
	"\t\tthread float2 &st)"
#define TRI_LM_BODY \
	"{\n" \
	"\tuint i0, i1, i2;\n" \
	"\tfloat4 a0, a1, a2;\n" \
	"\n" \
	"\tif ((tri >= g.ntris) || (g.stride4 < 2))\n" \
	"\t{\n" \
	"\t\treturn false;\n" \
	"\t}\n" \
	"\n" \
	"\ti0 = idx[3 * tri];\n" \
	"\ti1 = idx[3 * tri + 1];\n" \
	"\ti2 = idx[3 * tri + 2];\n" \
	"\n" \
	"\tif ((i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts))\n" \
	"\t{\n" \
	"\t\treturn false;\n" \
	"\t}\n" \
	"\n" \
	"\ta0 = verts[i0 * g.stride4 + 1];\n" \
	"\ta1 = verts[i1 * g.stride4 + 1];\n" \
	"\ta2 = verts[i2 * g.stride4 + 1];\n" \
	"\tst = float2(mtl_rtsky_bary(a0.z, a1.z, a2.z, bc.x, bc.y), mtl_rtsky_bary(a0.w, a1.w, a2.w, bc.x, bc.y));\n" \
	"\treturn true;\n" \
	"}"

#define BOUNCES_BODY \
	"{\n" \
	"\tif (!(scale > 0.0f))\n" \
	"\t{\n" \
	"\t\treturn 0;\n" \
	"\t}\n" \
	"\n" \
	"\treturn ((show == 0u) || (show == MTL_RTSKY_SHOW_BOUNCE)) ? 1 : 0;\n" \
	"}"

#define BOUNCE_AT_BODY \
	"{\n" \
	"\tif (mat == 1u)\n" \
	"\t{\n" \
	"\t\treturn MTL_RTSKY_BOUNCE_SHADE;\n" \
	"\t}\n" \
	"\n" \
	"\tif (((mat == 3u) || (mat == 5u)) && (layer < MTL_RTDIR_LAYERS))\n" \
	"\t{\n" \
	"\t\treturn MTL_RTSKY_BOUNCE_PASS;\n" \
	"\t}\n" \
	"\n" \
	"\treturn MTL_RTSKY_BOUNCE_DARK;\n" \
	"}"

#define ALONE_BODY \
	"{\n" \
	"\treturn ((show == MTL_RTSKY_SHOW_SKY) || (show == MTL_RTSKY_SHOW_SUN) || (show == MTL_RTSKY_SHOW_BOUNCE)) ? 1 : 0;\n" \
	"}"

/* the kernel's statement of the bounce: from its ray alone, the same point and normal as the traced light's */
#define KERNEL_BOUNCE \
	"const float3 bounce = world ? rm_rtdir_bounce(v, px, rm_rtdir_position(v, px, d), normalize(nn.xyz * 2.0f - 1.0f),\n" \
	"\t\t\tias, inst, tmat, ntris, tile, atlas, verts, idx, g, brec, t) : float3(0.0f);"

/*
 * The bounce's rules in the kernel's text (src) with its comments taken
 * out: the term comes from rm_rtdir_bounce alone, whose parameters and
 * body are pinned whole (one cosine-weighted ray on the tile's third and
 * fourth numbers, under mtl_rtsky_bounces; water and translucent faces
 * passed by mtl_rtsky_bounce_at, at most MTL_RTDIR_LAYERS + 1
 * intersections; a lightmapped world face read once, in the stock
 * lightmap array at the hit's lightmap coordinates, times its record's
 * albedo and the scale; no shadow ray), and it joins the exposed light
 * once, in the world's write, with the sky's and the sun's terms. The
 * array is named only there: never at the pixel. NULL when it holds,
 * else the first rule broken.
 */
static const char *
bounce_broken(const char *src)
{
	static char text[65536];
	fn_t k, b, lm;
	int r;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "kernel void\nrm_rtdir_trace(", &k) || !find_fn(text, "static float3\nrm_rtdir_bounce(", &b) ||
		!find_fn(text, "static bool\nrm_rtdir_tri_lm(", &lm))
	{
		return "rm_rtdir_bounce or rm_rtdir_tri_lm is not defined once";
	}

	/*
	 * FIX197: the rules a mutant breaks, each a check of its own ahead of the
	 * whole-body pins below, so each mutant is refused by the rule its name
	 * says (test_bounce_kernel asserts each one's line)
	 */
	if (count_in(b.body, b.nbody, "\tif (!mtl_rtsky_bounces(v.show, v.bounce.x))\n") != 1)
	{
		return "the view gate: the bounce is not traced by the view's own show and scale";
	}

	if ((count_in(b.body, b.nbody, "px.y, 2u)], v.frame, 2u)") != 1) || (count_in(b.body, b.nbody, "px.y, 3u)], v.frame, 3u)") != 1) ||
		(count_in(b.body, b.nbody, "mtl_rtao_noise(") != 2))
	{
		return "the bounce's numbers: its direction is not the tile's third and fourth numbers";
	}

	if (count_in(b.body, b.nbody, "\tfor (int face = 0; face <= MTL_RTDIR_LAYERS; face++)\n") != 1)
	{
		return "the layer bound: the faces the bounce passes are not bounded by MTL_RTDIR_LAYERS";
	}

	if (count_in(b.body, b.nbody, "(tri >= v.nbrec)") != 1)
	{
		return "the record bound: a bounce record past the table is read";
	}

	if (count_in(b.body, b.nbody, "(slice >= atlas.get_array_size())") != 1)
	{
		return "the slice bound: a lightmap slice past the array's layers is read";
	}

	if (count_in(b.body, b.nbody, "rm_rtdir_seen(") != 0)
	{
		return "the shadow ray: the bounce casts a ray of its own at its hit";
	}

	if ((count_in(b.params, b.nparams, "texture2d<") != 0) || (count_in(b.body, b.nbody, ".read(") != 0))
	{
		return "the own lightmap: the bounce reads a lightmap at the pixel, not at its hit";
	}

	if ((count_in(b.body, b.nbody, "\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n") != 1) ||
		(count_in(b.body, b.nbody, "l = ") != 1))
	{
		return "the styled lightmap: the hit's light is not the frame's lightmap array";
	}

	if ((count_in(b.body, b.nbody, "mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 0u), l.r, v.bounce.x)") != 1) ||
		(count_in(b.body, b.nbody, "mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 1u), l.g, v.bounce.x)") != 1) ||
		(count_in(b.body, b.nbody, "mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 2u), l.b, v.bounce.x)") != 1))
	{
		return "the albedo: the bounce's term is not its record's albedo times the light and the scale";
	}

	if (words_in(b.body, b.nbody, "sky") != 0)
	{
		return "the sky's colour: the bounce adds the sky at a hit, which the sky light already counts";
	}

	if ((count_in(lm.body, lm.nbody, "\tst = float2(mtl_rtsky_bary(a0.z, a1.z, a2.z, bc.x, bc.y), "
		"mtl_rtsky_bary(a0.w, a1.w, a2.w, bc.x, bc.y));\n") != 1) || (count_in(lm.body, lm.nbody, " * g.stride4 + 1];\n") != 3))
	{
		return "the lightmap coordinates: rm_rtdir_tri_lm does not read the hit triangle's lightmap coordinates";
	}

	if ((count_in(lm.body, lm.nbody, "(tri >= g.ntris)") != 1) ||
		(count_in(lm.body, lm.nbody, "(i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts)") != 1))
	{
		return "the vertex bound: rm_rtdir_tri_lm reads a triangle or a vertex past the buffers";
	}

	if (count_in(k.body, k.nbody, "bounce, v.exposure, v.sun.w)") != 0)
	{
		return "the exposure: the bounce's term is exposed with the traced light";
	}

	r = pin_and(pin_count(k.body, k.nbody, KERNEL_BOUNCE, 1), pin_count(k.body, k.nbody, KERNEL_WRITE, 1));

	if ((r != PIN_OK) || (words_in(k.body, k.nbody, "bounce") != 2) || (count_in(text, strlen(text), "rm_rtdir_bounce(") != 2))
	{
		return PIN_WHY((r != PIN_OK) ? r : PIN_BROKEN, "the bounce does not join the exposed light once, in the world's write");
	}

	r = pin_and(pin_is(b.params, b.nparams, BOUNCE_PARAMS), pin_is(b.body, b.nbody, BOUNCE_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_bounce is not one ray reading the stock lightmap at its hit");
	}

	r = pin_and(pin_is(lm.params, lm.nparams, TRI_LM_PARAMS), pin_is(lm.body, lm.nbody, TRI_LM_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "rm_rtdir_tri_lm is not the hit triangle's lightmap coordinates");
	}

	/* the lightmap array: the kernel's parameter, its one use (the bounce's call), the bounce's parameter, its two uses */
	if ((words_in(text, strlen(text), "atlas") != 5) || (count_in(text, strlen(text), "atlas.sample(") != 1) ||
		(words_in(k.body, k.nbody, "atlas") != 1) || (words_in(b.body, b.nbody, "atlas") != 2) ||
		(count_in(text, strlen(text), "rm_rtdir_tri_lm(") != 2) || (words_in(text, strlen(text), "brec") != 4) ||
		(count_in(text, strlen(text), "mtl_rtsky_bounce_at(") != 1) || (count_in(text, strlen(text), "rm_rtdir_seen_of(") != 4) ||
		(count_in(text, strlen(text), "rm_rtdir_seen(") != 1))
	{
		return "the lightmap array or the bounce records are named outside the bounce";
	}

	return NULL;
}

/* which views trace the bounce, what its ray does at a face, which views are a term alone: mtl_rtsky_math.h's text */
static const char *
bounces_broken(const char *src)
{
	static char text[65536];
	fn_t f, a, al;
	int r;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "static inline int\nmtl_rtsky_bounces(", &f) ||
		!find_fn(text, "static inline unsigned\nmtl_rtsky_bounce_at(", &a) ||
		!find_fn(text, "static inline int\nmtl_rtsky_alone(", &al))
	{
		return "mtl_rtsky_bounces, mtl_rtsky_bounce_at or mtl_rtsky_alone is not defined once";
	}

	r = pin_and(pin_is(f.params, f.nparams, "(unsigned show, float scale)"), pin_is(f.body, f.nbody, BOUNCES_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "mtl_rtsky_bounces does not trace the bounce under the picture and view 7 alone");
	}

	/* FIX197: the layer bound a check of its own, so a mutant that widens it is refused for that */
	if (count_in(a.body, a.nbody, "(layer < MTL_RTDIR_LAYERS)") != 1)
	{
		return "the layer bound: mtl_rtsky_bounce_at passes faces past MTL_RTDIR_LAYERS";
	}

	r = pin_and(pin_is(a.params, a.nparams, "(unsigned mat, int layer)"), pin_is(a.body, a.nbody, BOUNCE_AT_BODY));

	if (r != PIN_OK)
	{
		return PIN_WHY(r, "mtl_rtsky_bounce_at does not shade world faces alone and pass water and glass");
	}

	if ((r = pin_is(al.body, al.nbody, ALONE_BODY)) != PIN_OK)
	{
		return PIN_WHY(r, "mtl_rtsky_alone is not the views 5, 6 and 7");
	}

	if ((count_in(text, strlen(text), "#define MTL_RTSKY_BOUNCE_RAYS 1\n") != 1) ||
		(count_in(text, strlen(text), "MTL_RTSKY_SUN_RAYS + \\\n\tMTL_RTSKY_BOUNCE_RAYS)") != 1) ||
		(count_in(text, strlen(text), "#define MTL_RTSKY_SHOW_BOUNCE 7u\n") != 1))
	{
		return "the bounce is not one ray a pixel in the bound, or its view not 7";
	}

	return NULL;
}

/* the stock lightmap coordinate of a vertex (rm_model.c, gl1's): one axis, in its slice of RM_LM_WIDTH luxels */
static float
stock_lmuv(const float *pos, const float *vec, short tmin, int light)
{
	float s = pos[0] * vec[0] + pos[1] * vec[1] + pos[2] * vec[2] + vec[3];

	s -= tmin;
	s += light * 16;
	s += 8;
	return s / (RM_LM_WIDTH * 16);
}

/* a bilinear sample of one channel of a host slice (w x h luxels) at (s, t) in 0..1, clamped to the edge, as Metal's */
static float
host_bilinear(const float *slice, int w, int h, float s, float t)
{
	const float x = s * (float)w - 0.5f, y = t * (float)h - 0.5f;
	const int x0 = (int)floorf(x), y0 = (int)floorf(y);
	const float fx = x - (float)x0, fy = y - (float)y0;
	float c[4];
	int i;

	for (i = 0; i < 4; i++)
	{
		int xi = x0 + (i & 1), yi = y0 + (i >> 1);

		xi = (xi < 0) ? 0 : ((xi >= w) ? w - 1 : xi);
		yi = (yi < 0) ? 0 : ((yi >= h) ? h - 1 : yi);
		c[i] = slice[yi * w + xi];
	}

	return (c[0] * (1 - fx) + c[1] * fx) * (1 - fy) + (c[2] * (1 - fx) + c[3] * fx) * fy;
}

/*
 * TASK189 slice 2: the bounce's arithmetic: what its ray does at a face,
 * which views trace and add it, its direction, the records, the term, the
 * scale, the ray bound, and the lightmap read at a hit against the stock
 * lightmap's rule at several points
 */
static void
test_bounce(void)
{
	static const rm_surfrec_t recs[7] = {
		{ .texflags = 0, .lm_slice = 2, .first_index = 0, .num_indices = 6 },
		{ .texflags = RM_TEX_SKY, .lm_slice = 1, .first_index = 6, .num_indices = 3 },
		{ .texflags = RM_TEX_WARP, .lm_slice = 1, .first_index = 9, .num_indices = 3 },
		{ .texflags = RM_TEX_TRANS33, .lm_slice = 1, .first_index = 12, .num_indices = 3 },
		{ .texflags = 0, .lm_slice = -1, .first_index = 15, .num_indices = 3 },
		{ .texflags = 0, .lm_slice = 255, .first_index = 18, .num_indices = 3 },
		{ .texflags = 0, .lm_slice = 0, .first_index = 21, .num_indices = 300 },
	};
	const float albedo[7][3] = { { 0.5f, 0.25f, 1.5f }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { NAN, -1, 0.2f },
		{ 1, 1, 1 }, { 1, 1, 1 } };
	unsigned table[9], w, mat;
	rm_rtdir_view_t v;
	int layer, i, j, ok;

	/* a face: shaded where it is lightmapped world, passed where water or glass (up to the layers), else dark */
	ok = 1;

	for (mat = 0; mat < 256; mat++)
	{
		for (layer = 0; layer <= MTL_RTDIR_LAYERS + 1; layer++)
		{
			const unsigned at = mtl_rtsky_bounce_at(mat, layer);
			const unsigned want = (mat == MTL_GB_MAT_WORLD) ? MTL_RTSKY_BOUNCE_SHADE :
				(((mat == MTL_GB_MAT_WATER) || (mat == MTL_GB_MAT_TRANS)) && (layer < MTL_RTDIR_LAYERS)) ?
				MTL_RTSKY_BOUNCE_PASS : MTL_RTSKY_BOUNCE_DARK;

			ok = ok && (at == want);
		}
	}

	CHECK(ok);
	/* the sky, a model and nothing give 0: the sky light has the sky (slice 1), a model has no lightmap */
	CHECK(mtl_rtsky_bounce_at(MTL_GB_MAT_SKY, 0) == MTL_RTSKY_BOUNCE_DARK);
	CHECK(mtl_rtsky_bounce_at(MTL_GB_MAT_ALIAS, 0) == MTL_RTSKY_BOUNCE_DARK && mtl_rtsky_bounce_at(0xffu, 0) == MTL_RTSKY_BOUNCE_DARK);

	/* the views: the picture and 7 trace it, every other view not (1 the direct term alone); 7 is a term alone */
	for (i = 0; i <= 9; i++)
	{
		CHECK(mtl_rtsky_bounces((unsigned)i, 1) == ((i == 0) || (i == 7)));
	}

	CHECK(!mtl_rtsky_bounces(0, 0) && !mtl_rtsky_bounces(7, NAN) && !mtl_rtsky_bounces(0, -1));
	CHECK(mtl_rtsky_alone(7) && mtl_rtsky_alone(5) && mtl_rtsky_alone(6) && !mtl_rtsky_alone(1) && !mtl_rtsky_alone(0));
	/* view 7 traces neither the sky's nor the sun's ray, views 5 and 6 no bounce */
	CHECK(!mtl_rtsky_traces(7, MTL_RTSKY_TERM_SKY, 1) && !mtl_rtsky_traces(7, MTL_RTSKY_TERM_SUN, 1));
	CHECK(!mtl_rtsky_bounces(5, 1) && !mtl_rtsky_bounces(6, 1));

	/* the bound: one bounce ray a pixel, beside the others: 68 */
	CHECK(MTL_RTSKY_BOUNCE_RAYS == 1 && MTL_RTSKY_PIXEL_RAYS == 71);

	/* the direction: the tile's third and fourth numbers, another place in the tile than the sky ray's; unit, above the plane */
	ok = 1;

	for (i = 0; i < 64; i++)
	{
		for (j = 0; j < 64; j++)
		{
			const mtl_rtao_v3_t n = mtl_rtao_v3(0.0f, 0.6f, -0.8f);
			const float u = mtl_rtao_noise(mtl_rtao_tile_index((unsigned)i, (unsigned)j, 2u) & 4095u, 17u, 2u);
			const float vv = mtl_rtao_noise(mtl_rtao_tile_index((unsigned)i, (unsigned)j, 3u) & 4095u, 17u, 3u);
			const mtl_rtao_v3_t d = mtl_rtsky_dir(n, u, vv);
			const float len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);

			ok = ok && (fabsf(len - 1) < 1e-4f) && (0.6f * d.y - 0.8f * d.z >= MTL_RTAO_MIN_COS - 1e-5f);
			ok = ok && (mtl_rtao_tile_index((unsigned)i, (unsigned)j, 2u) != mtl_rtao_tile_index((unsigned)i, (unsigned)j, 0u));
			ok = ok && (mtl_rtao_tile_index((unsigned)i, (unsigned)j, 3u) != mtl_rtao_tile_index((unsigned)i, (unsigned)j, 1u));
		}
	}

	CHECK(ok);

	/* the records: the albedo's bytes and the slice, none for the sky, warped and translucent faces and a bad slice */
	w = mtl_rtsky_brec_pack(128, 64, 255, 2);
	CHECK(mtl_rtsky_brec_slice(w) == 2 && near(mtl_rtsky_brec_albedo(w, 0), 128.0f / 255.0f, 1e-6) &&
		near(mtl_rtsky_brec_albedo(w, 1), 64.0f / 255.0f, 1e-6) && mtl_rtsky_brec_albedo(w, 2) == 1.0f);
	CHECK(rm_rtdir_bounce_table(recs, 7, albedo, table, 9) == 2);
	CHECK(table[0] == mtl_rtsky_brec_pack(128, 64, 255, 2) && table[1] == table[0]);
	CHECK(mtl_rtsky_brec_slice(table[2]) == MTL_RTSKY_NOLM && mtl_rtsky_brec_slice(table[3]) == MTL_RTSKY_NOLM &&
		mtl_rtsky_brec_slice(table[4]) == MTL_RTSKY_NOLM);
	/* no slice: none; a slice past the bytes: none; the albedo not a number or below 0: 0 */
	CHECK(table[5] == mtl_rtsky_brec_pack(0, 0, 51, MTL_RTSKY_NOLM) && table[6] == mtl_rtsky_brec_pack(255, 255, 255, MTL_RTSKY_NOLM));
	/* a record past the buffer marks nothing */
	CHECK(table[7] == mtl_rtsky_brec_pack(0, 0, 0, MTL_RTSKY_NOLM) && table[8] == table[7]);
	CHECK(rm_rtdir_bounce_table(recs, 7, albedo, NULL, 9) == -1 && rm_rtdir_bounce_table(recs, 7, albedo, table, 0) == -1);
	CHECK(rm_rtdir_bounce_table(NULL, 0, NULL, table, 9) == 0 && table[0] == table[7]);

	/* the term: albedo times the lightmap times the scale; 0 for a value not a number or below 0 */
	CHECK(near(mtl_rtsky_bounce_term(0.5f, 0.4f, 1), 0.2f, 1e-6) && near(mtl_rtsky_bounce_term(0.5f, 0.4f, 2), 0.4f, 1e-6));
	CHECK(mtl_rtsky_bounce_term(NAN, 0.4f, 1) == 0 && mtl_rtsky_bounce_term(0.5f, -0.4f, 1) == 0 &&
		mtl_rtsky_bounce_term(0.5f, 0.4f, 0) == 0);

	/* the scale and the view's field */
	CHECK(rm_rtdir_bounce_scale(1) == 1 && rm_rtdir_bounce_scale(9) == MTL_RTSKY_BOUNCE_MAX && rm_rtdir_bounce_scale(-1) == 0);
	/* TASK433: the brightness scales every term of the light once, and at 1, or no number, nothing at all */
	{
		rm_rtdir_view_t a, b;
		mtl_rtlive_t k = { 9, 9, 9, 9, 0, 0, 0, 0 };
		float *x[] = { &b.exposure, &b.sky[1], &b.sun[2], &b.bounce[0] }, *y[] = { &a.exposure, &a.sky[1], &a.sun[2], &a.bounce[0] };
		int i;

		memset(&a, 0, sizeof(a));
		a.exposure = 0.5f;
		a.sky[1] = 0.25f;
		a.sun[2] = 0.75f;
		a.sun[3] = 1.0f;
		a.bounce[0] = 1.0f;
		b = a;
		rm_rtdir_view_adapt(&b, 1.0f);
		rm_rtdir_view_adapt(&b, 0.0f);
		rm_rtdir_view_adapt(&b, NAN);
		CHECK(!memcmp(&a, &b, sizeof(a)));
		rm_rtdir_view_adapt(&b, 2.0f);

		for (i = 0; i < 4; i++)
		{
			CHECK(*x[i] == 2.0f * *y[i]);
		}

		CHECK(b.sun[3] == 1.0f);

		/* with the head room: every term at a sixteenth of the brightness, and the exposure it is shown at kept beside it */
		b = a;
		CHECK((rm_rtdir_view_head(&b, 2.0f) == 2.0f / MTL_RTEXP_HEAD) && (b.bounce[1] == 2.0f * a.exposure) &&
			(b.bounce[2] == 2.0f / MTL_RTEXP_HEAD));

		for (i = 0; i < 4; i++)
		{
			CHECK(*x[i] * MTL_RTEXP_HEAD == 2.0f * *y[i]);
		}

		b = a;
		CHECK((rm_rtdir_view_head(&b, NAN) == 1.0f / MTL_RTEXP_HEAD) && (b.bounce[1] == a.exposure));
		/* the live returned light: no view but the picture and the bounce's own; each parameter in its range */
		CHECK(!rm_rtdir_live(1, 1, 1, 1, 1, 1, 1, &k) && !rm_rtdir_live(0, 0, 1, 1, 1, 1, 1, &k) &&
			!rm_rtdir_live(0, 1, 1, NAN, 1, 1, 1, &k) && (k.scale == 9));
		k.cool = k.share = k.knee = 9;
		CHECK(rm_rtdir_live(0, 1, 2, 3, 0.25f, 2, 1, &k) && k.scale == 3 && k.lightmap == 0.5f && k.rays == 2 && k.smooth == 1);
		CHECK(k.cool == 0 && k.share == 1 && k.knee == 0);   /* TASK446: a filled set has no mood until its caller gives it one */
		CHECK(rm_rtdir_live(7, 1, 1, 99, 7, NAN, NAN, &k) && k.scale == MTL_RTLIVE_SCALE_MAX && k.lightmap == 1 && k.rays == 1 && k.smooth == 0);
		CHECK(rm_rtdir_live(0, 1, 1, 1, NAN, 99, 0, &k) && k.lightmap == 0 && k.rays == MTL_RTLIVE_RAYS);
	}

	/* TASK453: an explosion's light is a ball of fire of its own age; any other is left alone */
	{
		const rm_rtdir_dlight_t born = { { 1, 2, 3, 350 }, { 1, 0.5f, 0.5f, 0 }, { 0 } }, late = { { 400, 2, 3, 350 / 16.0f * 8 }, { 1, 0.5f, 0.5f, 0 }, { 0 } };
		const rm_rtdir_dlight_t shot = { { 1, 2, 3, 215 }, { 1, 1, 0, 0 }, { 0 } };
		rm_rtdir_dlight_t d = born, e = late, n = shot, half = born;
		float lift[3] = { 9, 9, 9 }, other[3];

		/* 12.5 s: into no tenth of a second, so the ages are 0 and 8 */
		CHECK(rm_rtdir_live_fire(&d, 2.5f, 1, 12.5f, lift) == 1 && d.pos[0] == 1 && d.pos[2] == 3 && d.pos[3] == 875);
		CHECK(d.color[1] > 0.85f * d.color[0] && d.color[3] == mtl_rtfire(0).size && lift[2] == 0);
		CHECK(rm_rtdir_live_fire(&e, 2.5f, 1, 12.5f, other) == 1 && e.color[0] < 0.5f * d.color[0] && e.color[1] < 0.5f * e.color[0]);
		CHECK(e.color[3] > d.color[3] && other[2] == mtl_rtfire(8).rise && fabsf(other[0]) <= 6 && fabsf(other[1]) <= 6);
		/* between two steps of the client's the ball goes on */
		CHECK(rm_rtdir_live_fire(&half, 2.5f, 1, 12.55f, other) == 1 && half.color[3] > d.color[3] && half.color[3] < mtl_rtfire(1).size && other[2] > 0);
		/* the strength, and no strength */
		d = born;
		e = born;
		CHECK(rm_rtdir_live_fire(&d, 1, 1, 12.5f, lift) && rm_rtdir_live_fire(&e, 1, 2, 12.5f, lift) && e.color[1] == 2 * d.color[1] && e.pos[3] == 350);
		d = born;
		CHECK(rm_rtdir_live_fire(&d, NAN, NAN, 12.5f, lift) && d.color[0] == 0 && d.pos[3] == 350);
		/* a time that is no number is the start of a step */
		d = born;
		CHECK(rm_rtdir_live_fire(&d, 1, 1, NAN, lift) && d.color[3] == mtl_rtfire(0).size);
		/* a shot */
		lift[0] = 9;
		CHECK(rm_rtdir_live_fire(&n, 2.5f, 1, 12.5f, lift) == 0 && !memcmp(&n, &shot, sizeof(n)) && lift[0] == 9);
		/* the models that shade nothing: an explosion's, and no shot, smoke or weapon */
		CHECK(rm_rtdir_fire_model(0x8 | 0x2000) && rm_rtdir_fire_model(0x8 | 0x2000 | 0x20) && !rm_rtdir_fire_model(0x8) &&
			!rm_rtdir_fire_model(0x2000) && !rm_rtdir_fire_model(0x8 | 0x2000 | 0x4) && !rm_rtdir_fire_model(0));
	}

	/* TASK454: a laser of the refdef is a light with two ends, in the mean of its four colours */
	{
		const unsigned char px[4][4] = { { 200, 0, 0, 255 }, { 50, 50, 250, 255 }, { 240, 20, 0, 255 }, { 0, 0, 250, 255 } };
		const float from[3] = { 10, 20, 30 }, to[3] = { 10, 20, 130 }, bad[3] = { 10, NAN, 30 }, eye[3] = { 0, 0, 0 };
		unsigned pal[256] = { 0 };
		rm_rtdir_dlight_t b, c, d[MTL_RTDIR_MAX_DLIGHTS], many[40];
		int n;

		memcpy(&pal[0xf0], px, sizeof(px));
		memcpy(&pal[0xd0], px, sizeof(px));
		CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xf0, 1, &b) == 1 && b.pos[0] == 10 && b.pos[2] == 30 && b.end[2] == 130);
		CHECK(b.pos[3] == MTL_RTBEAM_REACH && b.color[3] == -MTL_RTBEAM_GLOW - 4 && fabsf(b.color[0] - 1) < 1e-5f && b.color[2] == 0);
		/* whichever of its colours the client took for this picture */
		CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xf2, 1, &c) == 1 && !memcmp(&b, &c, sizeof(b)));
		CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xf1, 1, &b) && rm_rtdir_live_beam(from, to, 4, pal, 0xf3, 1, &c) &&
			!memcmp(&b, &c, sizeof(b)) && fabsf(b.color[2] - 1) < 1e-5f && b.color[0] < 0.2f);
		CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xd0, 1, &b) && b.color[0] > 0.9f && b.color[2] > 0.9f);

		for (i = 1; i < 4; i++)
		{
			CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xd0 + i, 1, &c) && !memcmp(&b, &c, sizeof(b)));
		}

		/* a fat one twice as strong; the strength; none for a spark, a place that is none or a colour that is black */
		CHECK(rm_rtdir_live_beam(from, to, 16, pal, 0xf0, 1, &b) && fabsf(b.color[0] - 2) < 1e-5f && b.color[3] == -MTL_RTBEAM_GLOW - 16);
		CHECK(rm_rtdir_live_beam(from, to, 4, pal, 0xf0, 3, &b) && fabsf(b.color[0] - 3) < 1e-5f);
		c = b;
		CHECK(!rm_rtdir_live_beam(from, from, 4, pal, 0xf0, 1, &c) && !rm_rtdir_live_beam(bad, to, 4, pal, 0xf0, 1, &c) &&
			!rm_rtdir_live_beam(from, bad, 4, pal, 0xf0, 1, &c) && !rm_rtdir_live_beam(from, to, 4, pal, 0x10, 1, &c) &&
			!memcmp(&b, &c, sizeof(b)));
		CHECK(rm_rtdir_live_beam(from, to, -7, pal, 0x1f0, 1, &b) && b.color[3] == -MTL_RTBEAM_GLOW - 1);

		/* 40 lasers and 29 lights: every light stays, and the three places left go to the nearest lasers */
		memset(d, 0, sizeof(d));
		memset(many, 0, sizeof(many));

		for (i = 0; i < 29; i++)
		{
			d[i].pos[0] = (float)(1000 + i);
		}

		for (i = 0; i < 40; i++)
		{
			/* both ends far to the sides, the middle at 100 + 10 * i, out of order */
			many[(i * 7) % 40].pos[0] = many[(i * 7) % 40].end[0] = (float)(100 + 10 * i);
			many[(i * 7) % 40].pos[1] = -5000;
			many[(i * 7) % 40].end[1] = 5000;
		}

		n = rm_rtdir_live_beams(d, 29, MTL_RTDIR_MAX_DLIGHTS, many, 40, eye);
		CHECK(n == MTL_RTDIR_MAX_DLIGHTS && d[28].pos[0] == 1028 && d[29].pos[0] == 100 && d[30].pos[0] == 110 && d[31].pos[0] == 120);
		CHECK(rm_rtdir_live_beams(d, 32, 32, many, 30, eye) == 32 && d[31].pos[0] == 120 && rm_rtdir_live_beams(d, 5, 32, many, 2, eye) == 7 &&
			d[4].pos[0] == 1004 && rm_rtdir_live_beams(d, 5, 32, many, 0, eye) == 5);
	}

	/* TASK433: a moving light given more reach and strength, an explosion's turned toward orange, another hue kept */
	{
		rm_rtdir_dlight_t d = { { 1, 2, 3, 350 }, { 1, 0.5f, 0.5f }, { 0 } }, e = { { 0, 0, 0, 700 }, { 0.25f, 0.5f, 1 }, { 0 } };
		rm_rtdir_dlight_t n = { { 0, 0, 0, 200 }, { -1, -1, -1 }, { 0 } }, r = { { 0, 0, 0, 175 }, { 1, 0.25f, 0 }, { 0 } };
		float sun[4] = { 0.1f, 0.05f, 0.2f, 1 }, none[4] = { 0, 0, 0, 0 };

		rm_rtdir_live_dlight(&d, 2, 3);
		CHECK(d.pos[2] == 3 && d.pos[3] == 700 && d.color[0] == 3 && d.color[1] < 1.5f && d.color[2] < d.color[1] && d.color[2] > 0);
		rm_rtdir_live_dlight(&e, 99, 2);
		CHECK(e.pos[3] == 700 * MTL_RTLIVE_REACH_MAX && e.color[0] == 0.5f && e.color[1] == 1 && e.color[2] == 2);
		/* a rocket's: half the size, a quarter of the added reach, and less red */
		rm_rtdir_live_dlight(&r, 3, 1);
		CHECK(r.pos[3] == 175 * 1.5f && r.color[0] == 1 && r.color[1] > 0.3f && r.color[2] > 0);
		rm_rtdir_live_dlight(&n, NAN, NAN);
		CHECK(d.color[3] == 0 && e.color[3] == 0);
		CHECK(n.pos[3] == 200 && n.color[0] == 0 && n.color[2] == 0);
		rm_rtdir_live_sun(none, 2);
		CHECK(none[0] == 0 && none[1] == 0 && none[2] == 0);
		rm_rtdir_live_sun(sun, NAN);
		CHECK(sun[0] == 0.1f && sun[2] == 0.2f);
		rm_rtdir_live_sun(sun, 2);
		CHECK(fabsf(fmaxf(sun[0], fmaxf(sun[1], sun[2])) - 2) < 1e-5f && sun[1] > 0 && sun[3] == 1);
		}

	CHECK(rm_rtdir_bounce_scale(NAN) == 0 && rm_rtdir_bounce_scale(INFINITY) == 0 && MTL_RTSKY_BOUNCE_MAX == 4.0f);
	memset(&v, 0x7f, sizeof(v));
	rm_rtdir_view_bounce(&v, 0.5f);
	CHECK(v.bounce[0] == 0.5f && v.bounce[1] == 0 && v.bounce[2] == 0 && v.bounce[3] == 0);
	CHECK(offsetof(rm_rtdir_view_t, bounce) == 176 && offsetof(rm_rtdir_view_t, nbrec) == 124);
	/* r_rt_direct_bounce is the user's under the mode, and a setting the gate's table names */
	CHECK(rm_pres_value(RM_PRES_RTPRIMARY, "r_rt_direct_bounce", 0.5f) == 0.5f);

	/*
	 * The lightmap read at a hit, against the stock rule: a face on the xy
	 * plane at luxel (light_s, light_t) of its slice, the triangle's vertices'
	 * lightmap coordinates as rm_model.c makes them, interpolated at the hit
	 * by its barycentrics (mtl_rtsky_bary, rm_rtdir_tri_lm's), land on the
	 * luxel the stock rule gives the hit's point (rm_rtdir_fit_st, the fit's),
	 * and a bilinear read there gives that luxel (rm_rtdir_fit_luxel) at its
	 * centre and the mean of two between them.
	 */
	{
		static float slice[RM_LM_WIDTH * RM_LM_HEIGHT];
		static unsigned char samples[8 * 8 * 3];
		const float vecs[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
		const short tmin[2] = { 0, 0 };
		const int ls = 40, lt = 70, smax = 8, tmax = 8;
		const float tri[3][3] = { { 0, 0, 0 }, { 160, 0, 0 }, { 0, 160, 0 } };
		float vs[3], vt[3];
		static const float pts[6][2] = { { 0, 0 }, { 16, 32 }, { 48, 16 }, { 64, 48 }, { 24, 32 }, { 40, 72 } };
		int k;

		for (k = 0; k < smax * tmax * 3; k++)
		{
			samples[k] = (unsigned char)((k * 37) & 255);
		}

		/* the slice as R_BuildLightMap fills it with one map at style 1: the face's luxels at its place, red */
		for (j = 0; j < tmax; j++)
		{
			for (i = 0; i < smax; i++)
			{
				slice[(lt + j) * RM_LM_WIDTH + ls + i] = (float)samples[(j * smax + i) * 3] / 255.0f;
			}
		}

		for (k = 0; k < 3; k++)
		{
			vs[k] = stock_lmuv(tri[k], vecs[0], tmin[0], ls);
			vt[k] = stock_lmuv(tri[k], vecs[1], tmin[1], lt);
		}

		ok = 1;

		for (k = 0; k < 6; k++)
		{
			const float pos[3] = { pts[k][0], pts[k][1], 0 };
			const float bu = pos[0] / 160.0f, bv = pos[1] / 160.0f;
			const float s = mtl_rtsky_bary(vs[0], vs[1], vs[2], bu, bv), t = mtl_rtsky_bary(vt[0], vt[1], vt[2], bu, bv);
			float st[2], lux[3], got;

			rm_rtdir_fit_st(pos, vecs, tmin, st);
			/* the luxel the stock rule gives the point, in the slice */
			ok = ok && near(s * RM_LM_WIDTH - 0.5f, st[0] + (float)ls, 1e-3) && near(t * RM_LM_HEIGHT - 0.5f, st[1] + (float)lt, 1e-3);
			got = host_bilinear(slice, RM_LM_WIDTH, RM_LM_HEIGHT, s, t);

			if ((pts[k][0] == floorf(pts[k][0] / 16) * 16) && (pts[k][1] == floorf(pts[k][1] / 16) * 16))
			{
				/* at a luxel's centre: that luxel, the fit's nearest */
				rm_rtdir_fit_luxel(samples, 1, smax, tmax, st[0], st[1], lux);
				ok = ok && near(got, lux[0] / 255.0f, 1e-5);
			}
			else if (pts[k][0] == 24)
			{
				/* half way between luxels 1 and 2 of row 2 */
				ok = ok && near(got, ((float)samples[(2 * smax + 1) * 3] + (float)samples[(2 * smax + 2) * 3]) / 510.0f, 1e-5);
			}
		}

		CHECK(ok);
	}
}

/*
 * FIX197: what RM_RTDir_Lights uploaded is kept only for the world, the
 * name and the lightmap array it was built for. A world freed and made
 * again at the same address with the same name (flushmap 1, or the same
 * map loaded again) has a new array: the bounce records are built again,
 * so they never name the freed one. Each case with its verdict; the
 * line printed is the one tests/check-ref-metal.sh's reload mutant
 * (lmtex-dropped) must show.
 */
static void
test_reload(void)
{
	static const char wa[1], wb[1];
	static const struct
	{
		const char *why;
		const void *last, *world;
		const char *last_name, *name;
		int last_lmtex, lmtex, current;
	} cases[] = {
		{ "same world, name and array: kept", wa, wa, "maps/base1.bsp", "maps/base1.bsp", 7, 7, 1 },
		{ "a same-name reload with a new lightmap array is not built again", wa, wa, "maps/base1.bsp",
			"maps/base1.bsp", 7, 9, 0 },
		{ "a new world: built again", wa, wb, "maps/base1.bsp", "maps/base1.bsp", 7, 7, 0 },
		{ "a new name: built again", wa, wa, "maps/base1.bsp", "maps/base2.bsp", 7, 7, 0 },
		{ "no array before or now: kept", wa, wa, "maps/base1.bsp", "maps/base1.bsp", 0, 0, 1 },
		{ "an array gone to none: built again", wa, wa, "maps/base1.bsp", "maps/base1.bsp", 7, 0, 0 },
		{ "an array made where none was: built again", wa, wa, "maps/base1.bsp", "maps/base1.bsp", 0, 7, 0 },
		{ "no array and a new world: built again", wa, wb, "maps/base1.bsp", "maps/base1.bsp", 0, 0, 0 },
		{ "the pass reopened (no world uploaded): built again", NULL, wa, "maps/base1.bsp", "maps/base1.bsp", 7, 7, 0 },
		{ "nothing uploaded yet: built again", NULL, wa, "", "maps/base1.bsp", 0, 7, 0 },
		{ "a NULL name: built again", wa, wa, NULL, "maps/base1.bsp", 7, 7, 0 },
	};
	int i;

	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		const int got = rm_rtdir_lights_current(cases[i].last, cases[i].last_name, cases[i].last_lmtex, cases[i].world,
				cases[i].name, cases[i].lmtex);

		if (got != cases[i].current)
		{
			printf("reload: %s\n", cases[i].why);
		}

		CHECK(got == cases[i].current);
	}
}

/* the glue's key, RM_RTDir_Lights's one early return: the pure rule's, with the world's array now and the one stored */
#define RELOAD_GLUE "\tif (rm_rtdir_lights_current(dir_world, dir_map, dir_lmtex, wm->world, wm->name, wm->world->lmtex))\n" \
	"\t{\n" \
	"\t\treturn;\n" \
	"\t}\n" \
	"\n" \
	"\tdir_world = wm->world;\n" \
	"\tQ_strlcpy(dir_map, wm->name, sizeof(dir_map));\n" \
	"\tdir_lmtex = wm->world->lmtex;\n"

/* NULL when rm_rtdirscene.c's text (src) keys the upload by rm_rtdir_lights_current alone, else the rule broken */
static const char *
reload_glue_broken(const char *src)
{
	static char text[65536];
	fn_t li;

	strip_comments(src, text, sizeof(text));

	if (!find_fn(text, "static void\nRM_RTDir_Lights(", &li))
	{
		return "RM_RTDir_Lights is not defined once";
	}

	if ((pin_count(li.body, li.nbody, RELOAD_GLUE, 1) != PIN_OK) ||
		(count_in(text, strlen(text), "rm_rtdir_lights_current(") != 1) || (words_in(text, strlen(text), "dir_lmtex") != 4) ||
		(count_in(li.body, li.nbody, "return;") != 1))
	{
		return "the upload is not kept by the world, the name and the lightmap array it was built for";
	}

	return NULL;
}

/* the glue holds the key, and a mutant that drops the array from it (reload-glue-lmtex) is refused for that */
static void
test_reload_glue(void)
{
	static char scene[65536], m[65536 + 1024];
	const char *why;

	CHECK(read_file("src/client/refresh/metal/rm_rtdirscene.c", scene, sizeof(scene)));
	why = reload_glue_broken(scene);

	if (why)
	{
		printf("rm_rtdirscene.c: %s\n", why);
	}

	CHECK(why == NULL);
	CHECK(mutate(scene, "dir_lmtex, wm->world, wm->name, wm->world->lmtex))", "dir_lmtex, wm->world, wm->name, dir_lmtex))", m,
		sizeof(m)));
	why = reload_glue_broken(m);
	CHECK(why && !strcmp(why, "the upload is not kept by the world, the name and the lightmap array it was built for"));
}

/*
 * The kernel's file holds the bounce's rules, and each mutant of one
 * breaks a check (bounce_broken's): a second shadow ray at the hit
 * (bounce-shadow-ray), the hit's light not the frame's lightmap with its
 * styles but a constant (bounce-unstyled), the bounce traced and added
 * under every view, view 1 among them (bounce-view1), the pixel's own
 * lightmap read (bounce-own-lm), the term before the exposure
 * (bounce-exposed), the albedo left out (bounce-no-albedo), the faces
 * passed unbounded (bounce-unbounded), the sky ray's numbers reused
 * (bounce-sky-numbers), the sky's colour at a sky hit, counted twice
 * (bounce-sky-lit), a record past the table read (bounce-unbounded-rec),
 * the term dropped from the write (bounce-dropped), and (FIX197) a slice
 * past the array read (bounce-unbounded-slice), the hit's diffuse
 * coordinates read for its lightmap's (tri-lm-diffuse-st) and a vertex
 * past the buffer read (tri-lm-unbounded-vert); in mtl_rtsky_math.h
 * (bounces_broken): view 1 tracing it (view1-bounce), the sky shaded
 * (bounce-sky-shade), view 7 not alone (bounce-not-alone), the layers
 * widened (bounce-layers) and two rays (bounce-two-rays); in rmb_rtdir.m
 * and rm_rtdirscene.c: another texture than the world's lightmap array
 * bound (bounce-white-array, bounce-other-texture, bounce-no-lmtex).
 * FIX197: each mutant names the check that refuses it, and the test
 * holds each to that check's own line.
 */
static void
test_bounce_kernel(void)
{
	static char src[65536], hdr[65536], host[65536], scene[65536], m[65536 + 1024], m2[65536 + 1024];
	const char *why;
	int i, refused = 0;

	static const struct
	{
		const char *name, *edit[3][2], *why;
	} mutants[] = {
		{ "bounce-shadow-ray", { { "\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n",
			"\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n"
			"\t\tl *= rm_rtdir_seen(ray(o, dir, 0.0f, hit.distance), ias, inst, tmat, ntris, 0u);\n" } },
			"the shadow ray: the bounce casts a ray of its own at its hit" },
		{ "bounce-unstyled", { { "\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n", "\t\tl = float3(1.0f);\n" } },
			"the styled lightmap: the hit's light is not the frame's lightmap array" },
		{ "bounce-view1", { { "mtl_rtsky_bounces(v.show, v.bounce.x)", "mtl_rtsky_bounces(0u, v.bounce.x)" } },
			"the view gate: the bounce is not traced by the view's own show and scale" },
		{ "bounce-own-lm", { { "\t\tdevice const uint *brec, thread rm_rtdir_tally &t)\n{",
			"\t\tdevice const uint *brec, thread rm_rtdir_tally &t, texture2d<float, access::read> lm)\n{" },
			{ "\t\tl = atlas.sample(rm_rtdir_lmsmp, st, slice, level(0.0f)).rgb;\n", "\t\tl = lm.read(px).rgb;\n" },
			{ "atlas, verts, idx, g, brec, t) : float3(0.0f);", "atlas, verts, idx, g, brec, t, lm) : float3(0.0f);" } },
			"the own lightmap: the bounce reads a lightmap at the pixel, not at its hit" },
		{ "bounce-exposed", { { KERNEL_WRITE,
			"light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw + bounce, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);" } },
			"the exposure: the bounce's term is exposed with the traced light" },
		{ "bounce-no-albedo", { { "mtl_rtsky_bounce_term(mtl_rtsky_brec_albedo(rec, 0u), l.r, v.bounce.x)",
			"mtl_rtsky_bounce_term(1.0f, l.r, v.bounce.x)" } },
			"the albedo: the bounce's term is not its record's albedo times the light and the scale" },
		{ "bounce-unbounded", { { "for (int face = 0; face <= MTL_RTDIR_LAYERS; face++)", "for (int face = 0; face <= 64; face++)" } },
			"the layer bound: the faces the bounce passes are not bounded by MTL_RTDIR_LAYERS" },
		{ "bounce-sky-numbers", { { "px.y, 2u)], v.frame, 2u)", "px.y, 0u)], v.frame, 0u)" },
			{ "px.y, 3u)], v.frame, 3u)", "px.y, 1u)], v.frame, 1u)" } },
			"the bounce's numbers: its direction is not the tile's third and fourth numbers" },
		{ "bounce-sky-lit", { { "\t\tif ((at != MTL_RTSKY_BOUNCE_SHADE) || (tri >= v.nbrec))\n\t\t{\n\t\t\treturn float3(0.0f);\n",
			"\t\tif ((at != MTL_RTSKY_BOUNCE_SHADE) || (tri >= v.nbrec))\n\t\t{\n\t\t\treturn (m == 4u) ? v.sky.rgb : float3(0.0f);\n" } },
			"the sky's colour: the bounce adds the sky at a hit, which the sky light already counts" },
		{ "bounce-unbounded-rec", { { "(tri >= v.nbrec)", "(tri == 0xffffffffu)" } },
			"the record bound: a bounce record past the table is read" },
		{ "bounce-dropped", { { KERNEL_WRITE, "light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open, v.show, v.sun.w), px);" } },
			"the bounce does not join the exposed light once, in the world's write" },
		{ "bounce-unbounded-slice", { { "(slice >= atlas.get_array_size()) ||", "(slice == 0xffffffffu) ||" } },
			"the slice bound: a lightmap slice past the array's layers is read" },
		{ "tri-lm-diffuse-st", { { "mtl_rtsky_bary(a0.z, a1.z, a2.z, bc.x, bc.y), mtl_rtsky_bary(a0.w, a1.w, a2.w, bc.x, bc.y)",
			"mtl_rtsky_bary(a0.x, a1.x, a2.x, bc.x, bc.y), mtl_rtsky_bary(a0.y, a1.y, a2.y, bc.x, bc.y)" } },
			"the lightmap coordinates: rm_rtdir_tri_lm does not read the hit triangle's lightmap coordinates" },
		{ "tri-lm-unbounded-vert", { { "if ((i0 >= g.nverts) || (i1 >= g.nverts) || (i2 >= g.nverts))",
			"if ((i0 >= g.nverts) || (i1 >= g.nverts))" } },
			"the vertex bound: rm_rtdir_tri_lm reads a triangle or a vertex past the buffers" },
	};

	static const struct
	{
		const char *name, *from, *to, *why;
	} hmutants[] = {
		{ "view1-bounce", "\treturn ((show == 0u) || (show == MTL_RTSKY_SHOW_BOUNCE)) ? 1 : 0;\n",
			"\treturn ((show <= 1u) || (show == MTL_RTSKY_SHOW_BOUNCE)) ? 1 : 0;\n",
			"mtl_rtsky_bounces does not trace the bounce under the picture and view 7 alone" },
		{ "bounce-sky-shade", "\tif (mat == 1u)\n", "\tif ((mat == 1u) || (mat == 4u))\n",
			"mtl_rtsky_bounce_at does not shade world faces alone and pass water and glass" },
		{ "bounce-not-alone", " || (show == MTL_RTSKY_SHOW_BOUNCE)) ? 1 : 0;\n}\n\n/*\n * Slice 2", ") ? 1 : 0;\n}\n\n/*\n * Slice 2",
			"mtl_rtsky_alone is not the views 5, 6 and 7" },
		{ "bounce-layers", "(layer < MTL_RTDIR_LAYERS))\n\t{\n\t\treturn MTL_RTSKY_BOUNCE_PASS;", "(layer < 64))\n\t{\n\t\treturn MTL_RTSKY_BOUNCE_PASS;",
			"the layer bound: mtl_rtsky_bounce_at passes faces past MTL_RTDIR_LAYERS" },
		{ "bounce-two-rays", "#define MTL_RTSKY_BOUNCE_RAYS 1\n", "#define MTL_RTSKY_BOUNCE_RAYS 2\n",
			"the bounce is not one ray a pixel in the bound, or its view not 7" },
	};

	CHECK(read_file("src/client/refresh/metal/common/mtl_rtsky_math.h", hdr, sizeof(hdr)));
	why = bounces_broken(hdr);

	if (why)
	{
		printf("mtl_rtsky_math.h: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(hmutants) / sizeof(hmutants[0])); i++)
	{
		const int applied = mutate(hdr, hmutants[i].from, hmutants[i].to, m, sizeof(m));

		why = applied ? bounces_broken(m) : NULL;

		if (!applied || !why)
		{
			printf("bounce mutant %s: %s\n", hmutants[i].name, applied ? "passes the bounce check" : "does not apply");
		}
		else if (strcmp(why, hmutants[i].why))
		{
			printf("bounce mutant %s: refused by \"%s\", not by \"%s\"\n", hmutants[i].name, why, hmutants[i].why);
		}

		CHECK(applied && why && !strcmp(why, hmutants[i].why));
		refused += (applied && why && !strcmp(why, hmutants[i].why)) ? 1 : 0;
	}

	CHECK(read_file("src/client/refresh/metal/rm_rtdir.metal", src, sizeof(src)) && stock_unit(src, NULL));
	why = bounce_broken(src);

	if (why)
	{
		printf("rm_rtdir.metal: %s\n", why);
	}

	CHECK(why == NULL);

	for (i = 0; i < (int)(sizeof(mutants) / sizeof(mutants[0])); i++)
	{
		int applied = 1, e;

		strcpy(m, src);

		for (e = 0; applied && (e < 3) && mutants[i].edit[e][0]; e++)
		{
			strcpy(m2, m);
			applied = mutate(m2, mutants[i].edit[e][0], mutants[i].edit[e][1], m, sizeof(m));
		}

		/* FIX197: refused by the check its name says, ahead of the whole-body pins, and by no other */
		why = applied ? bounce_broken(m) : NULL;

		/* by hand: RM_RTDIR_MUTANTS=<dir> writes each mutant to <dir>/<name>.metal, to compile it */
		if (applied && getenv("RM_RTDIR_MUTANTS"))
		{
			char path[1024];
			FILE *o;

			snprintf(path, sizeof(path), "%s/%s.metal", getenv("RM_RTDIR_MUTANTS"), mutants[i].name);
			o = fopen(path, "wb");

			if (o)
			{
				fputs(m, o);
				fclose(o);
			}

			printf("bounce mutant %s: %s\n", mutants[i].name, why ? why : "passes the bounce check");
		}

		if (!applied || !why)
		{
			printf("bounce mutant %s: %s\n", mutants[i].name, applied ? "passes the bounce check" : "does not apply");
		}
		else if (strcmp(why, mutants[i].why))
		{
			printf("bounce mutant %s: refused by \"%s\", not by \"%s\"\n", mutants[i].name, why, mutants[i].why);
		}

		CHECK(applied && why && !strcmp(why, mutants[i].why));
		refused += (applied && why && !strcmp(why, mutants[i].why)) ? 1 : 0;
	}

	/* the host side: the world's lightmap array, the one R_RegenAllLightmaps keeps with the frame's styles, bound */
	CHECK(read_file("src/client/refresh/metal/rmb_rtdir.m", host, sizeof(host)));
	CHECK(binding_broken(host) == NULL);
	/* bounce-white-array, bounce-other-texture: refused by the bounce's array check, by its own line */
	CHECK(mutate(host, "[ce setTexture:(lm_ok ? atlas : white_arr) atIndex:7];", "[ce setTexture:white_arr atIndex:7];", m, sizeof(m)));
	why = binding_broken(m);
	CHECK(why && !strcmp(why, "the bounce's lightmap array: index 7 is not the world's lightmap array"));
	refused += (why && !strcmp(why, "the bounce's lightmap array: index 7 is not the world's lightmap array")) ? 1 : 0;
	CHECK(mutate(host, "rmb_texture_for_draw(brec_lmtex)", "rmb_texture_for_draw(1)", m, sizeof(m)));
	why = binding_broken(m);
	CHECK(why && !strcmp(why, "the bounce's lightmap array: index 7 is not the world's lightmap array"));
	refused += (why && !strcmp(why, "the bounce's lightmap array: index 7 is not the world's lightmap array")) ? 1 : 0;

	/* bounce-no-lmtex: the scene hands the back end the world's array, by its own line */
	CHECK(read_file("src/client/refresh/metal/rm_rtdirscene.c", scene, sizeof(scene)));
	CHECK(count_in(scene, strlen(scene), "rmb_rtdir_set_bounce(rec, ntris, w->lmtex)") == 1);
	CHECK(mutate(scene, "rmb_rtdir_set_bounce(rec, ntris, w->lmtex)", "rmb_rtdir_set_bounce(rec, ntris, 0)", m, sizeof(m)));
	why = (count_in(m, strlen(m), "rmb_rtdir_set_bounce(rec, ntris, w->lmtex)") == 1) ? NULL : "the bounce is not given the world's lightmap array";
	CHECK(why != NULL);
	refused += why ? 1 : 0;

	/* check-ref-metal.sh counts these in its direct-light segment */
	printf("rm_rtdir_test: %d bounce mutants refused\n", refused);
}

/* ---- TASK414: the lights by world cell ---------------------------------------------------- */

static unsigned grid_rng = 12345u;

static float
grid_rand(float lo, float hi)
{
	grid_rng = grid_rng * 1664525u + 1013904223u;
	return lo + (hi - lo) * (float)((grid_rng >> 8) & 0xffffu) / 65535.0f;
}

/* the kernel's test of light l at p, as rm_rtdir_direct computes it */
static int
grid_reaches(const rm_rtdir_light_t *l, const float *p)
{
	const float dx = l->pos[0] - p[0], dy = l->pos[1] - p[1], dz = l->pos[2] - p[2];

	return mtl_rtdir_reach(l->pos[3], sqrtf(dx * dx + dy * dy + dz * dz), l->spot[3]);
}

/*
 * At each of the points: the lights of the point's cell that reach it are
 * the lights of the whole buffer that reach it, in the buffer's order.
 * Returns the points whose cell is not the cell of every light.
 */
static long
grid_same(const rm_rtdir_light_t *l, long n, const unsigned *g, unsigned long words, const float (*pts)[3], long npts)
{
	float org[3], inv;
	const unsigned cells = g[4] * g[5] * g[6];
	long i, k, inside = 0;

	memcpy(org, &g[0], sizeof(org));
	memcpy(&inv, &g[3], sizeof(inv));
	CHECK(words >= MTL_RTDIR_GRID_HEAD + cells + 2);
	CHECK(g[MTL_RTDIR_GRID_HEAD + cells + 1] == words);

	for (k = 0; k < npts; k++)
	{
		const unsigned c = mtl_rtdir_grid_cell(pts[k][0], pts[k][1], pts[k][2], org[0], org[1], org[2], inv, g[4], g[5], g[6]);
		unsigned q = g[MTL_RTDIR_GRID_HEAD + c];
		const unsigned end = g[MTL_RTDIR_GRID_HEAD + c + 1];
		int ok = (c <= cells) && (q <= end) && (end <= words);

		inside += (c < cells) ? 1 : 0;

		for (i = 0; ok && (i < n); i++)
		{
			/* the walk skips the cell's lights that do not reach, as the kernel does */
			while ((q < end) && (g[q] < (unsigned)i))
			{
				ok = ok && !grid_reaches(&l[g[q]], pts[k]);
				q++;
			}

			if (grid_reaches(&l[i], pts[k]))
			{
				ok = ok && (q < end) && (g[q] == (unsigned)i);
				q++;
			}
		}

		for (i = g[MTL_RTDIR_GRID_HEAD + c]; ok && ((unsigned long)i + 1 < end); i++)
		{
			ok = (g[i] < g[i + 1]) && (g[i + 1] < (unsigned)n);
		}

		checks++;

		if (!ok)
		{
			failures++;
			printf("FAIL %s:%d: point %ld (%g %g %g) of cell %u\n", __FILE__, __LINE__, k, (double)pts[k][0],
					(double)pts[k][1], (double)pts[k][2], c);
			return inside;
		}
	}

	return inside;
}

/* 1 when common/mtl_rtdir_math.h holds text once */
static int
header_has(const char *text)
{
	static char src[65536];
	FILE *f = fopen("src/client/refresh/metal/common/mtl_rtdir_math.h", "rb");
	size_t len;

	if (!f)
	{
		return 0;
	}

	len = fread(src, 1, sizeof(src) - 1, f);
	fclose(f);
	src[len] = 0;
	return (len < sizeof(src) - 1) && (count_in(src, len, text) == 1);
}

static void
test_grid(void)
{
	static rm_rtdir_light_t l[RM_RTDIR_MAX_UPLOAD];
	static float pts[20000][3];
	unsigned long words = 0;
	unsigned *g;
	long i, n, inside;

	/* no light: one empty cell and the empty cell of all */
	g = rm_rtdir_grid_build(NULL, 0, &words);
	CHECK(g && (words == MTL_RTDIR_GRID_HEAD + 3) && (g[4] * g[5] * g[6] == 1));
	CHECK(g && (g[MTL_RTDIR_GRID_HEAD] == words) && (g[MTL_RTDIR_GRID_HEAD + 2] == words));
	free(g);
	CHECK(rm_rtdir_grid_build(l, -1, &words) == NULL);
	CHECK(rm_rtdir_grid_build(l, RM_RTDIR_MAX_UPLOAD + 1, &words) == NULL);
	CHECK(rm_rtdir_grid_build(NULL, 1, &words) == NULL);

	/* a map's worth: point lights, spots and emissive faces, some dark, one not a number, one far outside the bound */
	n = 700;
	memset(l, 0, sizeof(l));

	for (i = 0; i < n; i++)
	{
		l[i].pos[0] = grid_rand(-2000, 2000);
		l[i].pos[1] = grid_rand(-1500, 1500);
		l[i].pos[2] = grid_rand(-300, 500);
		l[i].pos[3] = (i % 3 == 2) ? grid_rand(100, 90000) : grid_rand(-10, 600);
		l[i].spot[3] = (i % 3 == 2) ? MTL_RTDIR_EMITTER : ((i % 3 == 1) ? 0.9f : MTL_RTDIR_NOSPOT);
	}

	l[5].pos[1] = NAN;
	l[6].pos[3] = INFINITY;
	l[7].pos[0] = 1000000.0f;
	l[8].pos[0] = 8100.0f;
	l[8].pos[3] = 400.0f;
	l[9].pos[3] = RM_RTDIR_MAX_INTENSITY;

	for (i = 0; i < 20000; i++)
	{
		/* most in the map, some on a light's edge, some far out, some not numbers */
		const rm_rtdir_light_t *e = &l[i % n];
		const float r = (e->spot[3] == MTL_RTDIR_EMITTER) ? sqrtf(e->pos[3] > 0 ? e->pos[3] : 0) : e->pos[3];

		pts[i][0] = grid_rand(-2600, 2600);
		pts[i][1] = grid_rand(-2100, 2100);
		pts[i][2] = grid_rand(-900, 1100);

		if (i % 4 == 1)
		{
			const int a = (int)(i / 4) % 3;

			pts[i][0] = e->pos[0];
			pts[i][1] = e->pos[1];
			pts[i][2] = e->pos[2];
			pts[i][a] += ((i & 8) ? r : -r) * grid_rand(0.9999f, 1.0001f);
		}
		else if (i % 50 == 2)
		{
			pts[i][i % 3] = grid_rand(-40000, 40000);
		}
		else if (i % 500 == 3)
		{
			pts[i][i % 3] = (i & 1) ? NAN : INFINITY;
		}
	}

	g = rm_rtdir_grid_build(l, n, &words);
	CHECK(g != NULL);

	if (g)
	{
		inside = grid_same(l, n, g, words, pts, 20000);
		CHECK(inside > 15000);
		CHECK((g[4] <= RM_RTDIR_GRID_AXIS) && (g[5] <= RM_RTDIR_GRID_AXIS) && (g[6] <= RM_RTDIR_GRID_AXIS));
		CHECK((unsigned long)g[4] * g[5] * g[6] <= RM_RTDIR_GRID_CELLS);
		CHECK(words <= MTL_RTDIR_GRID_HEAD + RM_RTDIR_GRID_CELLS + 2 + RM_RTDIR_GRID_REFS + (unsigned long)n);

		/* the lists are short: a cell in the map holds far fewer than all the lights (the reason for them) */
		{
			unsigned long sum = 0, c, cells = (unsigned long)g[4] * g[5] * g[6];

			for (c = 0; c < cells; c++)
			{
				sum += g[MTL_RTDIR_GRID_HEAD + c + 1] - g[MTL_RTDIR_GRID_HEAD + c];
			}

			CHECK(sum / cells < (unsigned long)n / 4);
		}

		free(g);
	}

	/* a light far away adds nothing to any cell of the map: the same lists, one more index in the cell of all */
	{
		unsigned long w2 = 0;
		unsigned *g2;

		l[n] = l[0];
		l[n].pos[0] += 1000000.0f;
		l[n].pos[3] = 1.0f;
		g = rm_rtdir_grid_build(l, n, &words);
		g2 = rm_rtdir_grid_build(l, n + 1, &w2);
		CHECK(g && g2 && (w2 == words + 1));

		if (g && g2 && (w2 == words + 1))
		{
			/* the head, each cell's start and the start of the cell of all; then every list and the first n of the cell of all */
			const unsigned long tab = MTL_RTDIR_GRID_HEAD + (unsigned long)g[4] * g[5] * g[6] + 1;

			CHECK(!memcmp(g, g2, tab * sizeof(*g)));
			CHECK((g[tab] == words) && (g2[tab] == w2));
			CHECK(!memcmp(g + tab + 1, g2 + tab + 1, (words - tab - 1) * sizeof(*g)));
			CHECK(g2[w2 - 1] == (unsigned)n);
		}

		free(g);
		free(g2);
	}

	/* I2: a point that float rounding puts in the next cell still meets a light that ends just short of that cell */
	{
		static rm_rtdir_light_t e[3];
		const float at[1][3] = { { -2e-4f, 0.0f, 0.0f } };

		memset(e, 0, sizeof(e));
		e[0].pos[0] = -8000.0f; e[0].pos[3] = 192.0f;  e[0].spot[3] = MTL_RTDIR_NOSPOT; /* the origin on the bound */
		e[1].pos[0] = -5.0002f; e[1].pos[3] = 5.0001f; e[1].spot[3] = MTL_RTDIR_NOSPOT; /* reaches the point, ends at x -0.0001 */
		e[2].pos[0] = 100.0f;   e[2].pos[3] = 50.0f;   e[2].spot[3] = MTL_RTDIR_NOSPOT; /* the grid goes on past x 0 */
		CHECK(grid_reaches(&e[1], at[0]));
		g = rm_rtdir_grid_build(e, 3, &words);
		CHECK(g != NULL);

		if (g)
		{
			CHECK(grid_same(e, 3, g, words, at, 1) == 1);
			free(g);
		}
	}

	/*
	 * The security review's stall: lights whose box of reach covers the whole
	 * grid on every axis and whose sphere meets no cell of it. None is listed,
	 * and none is tried against a cell, where each was tried against every
	 * cell in both passes (4.2e9 tries).
	 */
	{
		static rm_rtdir_light_t e[2048];
		const float at[2][3] = { { 4000.0f, 4000.0f, 4000.0f }, { 8191.0f, 8191.0f, 8191.0f } };
		unsigned long cells;

		memset(e, 0, sizeof(e));

		for (i = 0; i < 2048; i++)
		{
			e[i].pos[0] = e[i].pos[1] = e[i].pos[2] = 18192.0f;
			e[i].pos[3] = RM_RTDIR_MAX_INTENSITY;
			e[i].spot[3] = MTL_RTDIR_NOSPOT;
		}

		g = rm_rtdir_grid_build(e, 2048, &words);
		CHECK(g != NULL);

		if (g)
		{
			cells = (unsigned long)g[4] * g[5] * g[6];
			CHECK(cells > 1000000UL);
			CHECK(words == MTL_RTDIR_GRID_HEAD + cells + 2 + 2048);
			CHECK(rm_rtdir_grid_tested == 0);
			CHECK(grid_same(e, 2048, g, words, at, 2) == 2);
			free(g);
		}
	}

	/* one light */
	g = rm_rtdir_grid_build(&l[0], 1, &words);
	CHECK(g != NULL);

	if (g)
	{
		grid_same(&l[0], 1, g, words, pts, 20000);
		free(g);
	}

	/* more lights at one place than a cell could hold in any fixed list: every light of the buffer, all of them kept */
	for (i = 0; i < RM_RTDIR_MAX_UPLOAD; i++)
	{
		l[i].pos[0] = 10.0f;
		l[i].pos[1] = 20.0f;
		l[i].pos[2] = 30.0f;
		l[i].pos[3] = 300.0f + (float)(i % 7);
		l[i].spot[3] = MTL_RTDIR_NOSPOT;
	}

	g = rm_rtdir_grid_build(l, RM_RTDIR_MAX_UPLOAD, &words);
	CHECK(g != NULL);

	if (g)
	{
		const float at[1][3] = { { 11.0f, 21.0f, 31.0f } };
		float org[3], inv;
		unsigned c;

		memcpy(org, &g[0], sizeof(org));
		memcpy(&inv, &g[3], sizeof(inv));
		c = mtl_rtdir_grid_cell(11.0f, 21.0f, 31.0f, org[0], org[1], org[2], inv, g[4], g[5], g[6]);
		CHECK(c < g[4] * g[5] * g[6]);
		CHECK(g[MTL_RTDIR_GRID_HEAD + c + 1] - g[MTL_RTDIR_GRID_HEAD + c] == RM_RTDIR_MAX_UPLOAD);
		grid_same(l, RM_RTDIR_MAX_UPLOAD, g, words, at, 1);
		grid_same(l, RM_RTDIR_MAX_UPLOAD, g, words, pts, 2000);
		free(g);
	}

	/* lights that reach everything: the lists pass the bound, the cells grow until they fit */
	for (i = 0; i < RM_RTDIR_MAX_UPLOAD; i++)
	{
		l[i].pos[0] = grid_rand(-4000, 4000);
		l[i].pos[1] = grid_rand(-4000, 4000);
		l[i].pos[2] = grid_rand(-4000, 4000);
		l[i].pos[3] = RM_RTDIR_MAX_INTENSITY;
	}

	g = rm_rtdir_grid_build(l, RM_RTDIR_MAX_UPLOAD, &words);
	CHECK(g != NULL);

	if (g)
	{
		CHECK(words <= MTL_RTDIR_GRID_HEAD + RM_RTDIR_GRID_CELLS + 2 + RM_RTDIR_GRID_REFS + RM_RTDIR_MAX_UPLOAD);
		grid_same(l, RM_RTDIR_MAX_UPLOAD, g, words, pts, 2000);
		free(g);
	}

	/* the cell of a point: outside, on the edges, not a number */
	CHECK(mtl_rtdir_grid_cell(0, 0, 0, 0, 0, 0, 1, 2, 3, 4) == 0);
	CHECK(mtl_rtdir_grid_cell(1.5f, 2.5f, 3.5f, 0, 0, 0, 1, 2, 3, 4) == 1 + 2 * (2 + 3 * 3));
	CHECK(mtl_rtdir_grid_cell(2.0f, 0, 0, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(-0.001f, 0, 0, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(0, 3.0f, 0, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(0, 0, 4.0f, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(NAN, 0, 0, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(0, INFINITY, 0, 0, 0, 0, 1, 2, 3, 4) == 24);
	CHECK(mtl_rtdir_grid_cell(0, 0, -INFINITY, 0, 0, 0, 1, 2, 3, 4) == 24);

	/*
	 * The security review's N1: the cell is held in integers after the
	 * conversion, so whatever the conversion gives where a math mode has
	 * folded the float guard away, the index is a cell of the grid or the
	 * cell of all. Every combination of in-range, edge and wild words.
	 */
	{
		static const unsigned w[] = { 0u, 1u, 2u, 3u, 4u, 5u, 255u, 256u, 0x7fffffffu, 0x80000000u, 0xfffffffeu, 0xffffffffu };
		const int nw = (int)(sizeof(w) / sizeof(w[0]));
		int x, y, z, bad = 0;

		for (x = 0; x < nw; x++)
		{
			for (y = 0; y < nw; y++)
			{
				for (z = 0; z < nw; z++)
				{
					const unsigned c = mtl_rtdir_grid_index(w[x], w[y], w[z], 2, 3, 4);
					const int in = (w[x] < 2u) && (w[y] < 3u) && (w[z] < 4u);

					bad += (c != (in ? w[x] + 2u * (w[y] + 3u * w[z]) : 24u)) ? 1 : 0;
				}
			}
		}

		CHECK(bad == 0);
		CHECK(mtl_rtdir_grid_index(255u, 255u, 15u, 256u, 256u, 16u) == 1048575u);
		CHECK(mtl_rtdir_grid_index(256u, 255u, 15u, 256u, 256u, 16u) == 1048576u);

		/* host C catches the wild values in the float test already, so the way through the integer one is held in the text */
		CHECK(header_has("\treturn mtl_rtdir_grid_index((unsigned)fx, (unsigned)fy, (unsigned)fz, nx, ny, nz);\n"));
	}
}

/* ---- TASK419: no ray for light the picture cannot show, and the last lights fade out ------ */

/* one light at a pixel: its contribution, its colour times its style, whether its ray reaches the pixel */
typedef struct
{
	float s, rgb[3];
	int lit;
} rest_light_t;

typedef struct
{
	unsigned rays, seen, capped, cut;
	float light[3];     /* the light written, before the exposure */
	float found;
} rest_pixel_t;

/* rm_rtdir_direct from a light's contribution on, by the functions the kernel calls; rule 0: every light whole (view 2) */
static rest_pixel_t
rest_pixel(const rest_light_t *l, unsigned n, float exposure, int rule)
{
	mtl_rtdir_walk_t st = mtl_rtdir_begin();
	mtl_rtdir_keep_t k;
	rest_pixel_t p;
	unsigned i, j;
	int c;

	memset(&k, 0, sizeof(k));
	memset(&p, 0, sizeof(p));

	for (i = 0; i < n; i++)
	{
		const float s = l[i].s * mtl_rtdir_top(l[i].rgb[0], l[i].rgb[1], l[i].rgb[2]);

		if (s > 0.0f)
		{
			mtl_rtdir_keep(&k, i, s);
		}
	}

	mtl_rtdir_keep_rank(&k);

	for (j = 0; mtl_rtdir_walk(j, k.n, st.seen); j++)
	{
		const float w = rule ? mtl_rtdir_weight(&k, j, st.found, exposure) : 1.0f;
		const rest_light_t *a = &l[k.i[j]];
		float add[3];

		if (!(w > 0.0f))
		{
			st.cut = 1;
			break;
		}

		p.rays++;

		if (!a->lit)
		{
			continue;
		}

		for (c = 0; c < 3; c++)
		{
			add[c] = w * k.s[j] * (a->rgb[c] / mtl_rtdir_top(a->rgb[0], a->rgb[1], a->rgb[2]));
			p.light[c] += add[c];
		}

		mtl_rtdir_found(&st, add[0], add[1], add[2]);
	}

	p.seen = st.seen;
	p.cut = st.cut;
	p.found = st.found;
	p.capped = mtl_rtdir_capped(k.capped, st);
	return p;
}

/* the largest channel's step from a to b, in steps of 1 / 255 as written */
static float
rest_diff(const rest_pixel_t *a, const rest_pixel_t *b, float exposure)
{
	float m = 0.0f;
	int c;

	for (c = 0; c < 3; c++)
	{
		m = fmaxf(m, fabsf(a->light[c] - b->light[c]) * exposure);
	}

	return m;
}

static void
rest_white(rest_light_t *l, float s, float style)
{
	l->s = s;
	l->rgb[0] = l->rgb[1] = l->rgb[2] = style;
	l->lit = 1;
}

/* the weight of candidate j and the walk's start */
static void
test_weight(void)
{
	const mtl_rtdir_walk_t st = mtl_rtdir_begin();
	mtl_rtdir_keep_t k;
	unsigned i;

	CHECK((st.seen == 0) && (st.cut == 0) && (st.found == 0.0f));
	CHECK(MTL_RTDIR_REST_MOST < 8.0f);
	CHECK(MTL_RTDIR_REST_STEP <= MTL_RTDIR_REST_MOST);

	/* a light's strength: its largest channel; none when it is switched off, negative or not a number */
	CHECK(mtl_rtdir_top(0.25f, 2.0f, 1.0f) == 2.0f);
	CHECK(mtl_rtdir_top(3.0f, 2.0f, 1.0f) == 3.0f);
	CHECK(mtl_rtdir_top(0.5f, 0.0f, 1.5f) == 1.5f);
	CHECK((mtl_rtdir_top(0.0f, 0.0f, 0.0f) == 0.0f) && (mtl_rtdir_top(-1.0f, -2.0f, -1.0f) == 0.0f));
	CHECK(mtl_rtdir_top(NAN, NAN, NAN) == 0.0f);

	/* one light alone in the dark: whole from the limit up, nothing from half of it down, in a line between */
	memset(&k, 0, sizeof(k));
	mtl_rtdir_keep(&k, 0, MTL_RTDIR_REST_STEP);
	CHECK(mtl_rtdir_weight(&k, 0, 0.0f, 1.0f) == 1.0f);
	CHECK(mtl_rtdir_weight(&k, 0, 0.0f, 0.5f) == 0.0f);
	CHECK(mtl_rtdir_weight(&k, 0, 0.0f, 0.75f) == 0.5f);
	CHECK(mtl_rtdir_weight(&k, 0, 0.0f, 0.0f) == 0.0f);

	/* beside light found: its share, in steps as written; never above MTL_RTDIR_REST_MOST */
	CHECK(mtl_rtdir_weight(&k, 0, 10.0f * MTL_RTDIR_REST_STEP, 1.0f) == 0.0f);
	CHECK(mtl_rtdir_weight(&k, 0, 5.0f * MTL_RTDIR_REST_STEP, 1.0f) > 0.0f);
	k.s[0] = MTL_RTDIR_REST_MOST;
	CHECK(mtl_rtdir_weight(&k, 0, 1e6f, 1.0f) == 1.0f);
	CHECK(mtl_rtdir_weight(&k, 0, 1e6f, 0.99f) < 1.0f);
	CHECK(mtl_rtdir_weight(&k, 0, 1e6f, 0.51f) > 0.0f);

	/* every candidate after it counts, and the ones before it that are less than twice as strong */
	memset(&k, 0, sizeof(k));

	for (i = 0; i < MTL_RTDIR_MAX_RAYS; i++)
	{
		mtl_rtdir_keep(&k, i, 1.5f * MTL_RTDIR_REST_STEP / 2.0f / MTL_RTDIR_MAX_RAYS);
	}

	CHECK(fabsf(mtl_rtdir_weight(&k, 0, 0.0f, 1.0f) - 0.5f) < 1e-5f);
	CHECK(fabsf(mtl_rtdir_weight(&k, 15, 0.0f, 1.0f) - 0.5f) < 1e-5f);
	CHECK(fabsf(mtl_rtdir_weight(&k, 31, 0.0f, 1.0f) - 0.5f) < 1e-5f);
	k.n = MTL_RTDIR_MAX_RAYS + 5;
	CHECK(fabsf(mtl_rtdir_weight(&k, 0, 0.0f, 1.0f) - 0.5f) < 1e-5f);
	memset(&k, 0, sizeof(k));
	mtl_rtdir_keep(&k, 0, 3.0f);
	mtl_rtdir_keep(&k, 1, 1.5f);
	CHECK(mtl_rtdir_weight(&k, 1, 0.0f, 1.0f) == 0.5f);

	/* a value that is not a number, or a sum without end, never takes light away */
	CHECK(mtl_rtdir_weight(&k, 1, NAN, 0.1f) == 1.0f);
	CHECK(mtl_rtdir_weight(&k, 1, INFINITY, 0.1f) == 1.0f);
	CHECK(mtl_rtdir_weight(&k, 1, 0.0f, NAN) == 1.0f);
	CHECK(mtl_rtdir_weight(&k, 1, 0.0f, INFINITY) == 1.0f);
	k.s[1] = NAN;
	CHECK(mtl_rtdir_weight(&k, 1, 0.0f, 0.1f) == 1.0f);

	/* host C gives these answers without the bit tests too, relaxed shader math does not: the tests are held in the text */
	CHECK(header_has("\tif (!mtl_rtdir_finite(share))\n") && header_has("\tif (!mtl_rtdir_finite(left))\n"));
	CHECK(header_has("\treturn ((MTL_RTT_BITS(f) & ~MTL_RTT_SIGN) < MTL_RTT_BITS_INF) ? 1 : 0;\n"));
	CHECK(mtl_rtdir_finite(0.0f) && mtl_rtdir_finite(-3.0f) && mtl_rtdir_finite(1e38f) && mtl_rtdir_finite(1e-42f));
	CHECK(!mtl_rtdir_finite(NAN) && !mtl_rtdir_finite(-NAN) && !mtl_rtdir_finite(INFINITY) && !mtl_rtdir_finite(-INFINITY));
}

static void
test_rest(void)
{
	/* the lightstyles of the game: off, dim, the normal 'm', style 1's 'q', and 'z' (CL_SetLightstyle) times r_modulate */
	static const float style[] = { 0.0f, 0.1f, 1.0f, 1.0f, 1.0f, 16.0f / 12.0f, 25.0f / 12.0f, 2.0f * 25.0f / 12.0f };
	rest_light_t l[40];
	rest_pixel_t a, b;
	unsigned i, round, over = 0, fewer = 0, same = 0;
	float worst = 0.0f;
	int c, t;

	/*
	 * The review's three (I1): a strong light and a weak one at style 'z', then at 'q': what is left out is counted
	 * as it is written; and a strong light that is switched off is no light found: the weak one beside it stays
	 */
	rest_white(&l[0], 60.0f, 1.0f);
	rest_white(&l[1], 6.9f, 25.0f / 12.0f);
	a = rest_pixel(l, 2, 1.0f, 0);
	b = rest_pixel(l, 2, 1.0f, 1);
	CHECK((a.light[0] > 74.0f) && (rest_diff(&a, &b, 1.0f) <= MTL_RTDIR_REST_MOST));
	rest_white(&l[1], 6.9f, 16.0f / 12.0f);
	a = rest_pixel(l, 2, 1.0f, 0);
	b = rest_pixel(l, 2, 1.0f, 1);
	CHECK((a.light[0] > 69.0f) && (rest_diff(&a, &b, 1.0f) <= MTL_RTDIR_REST_MOST));
	rest_white(&l[0], 60.0f, 0.0f);
	rest_white(&l[1], 6.9f, 1.0f);
	a = rest_pixel(l, 2, 1.0f, 0);
	b = rest_pixel(l, 2, 1.0f, 1);
	CHECK((a.light[0] == 6.9f) && (b.light[0] == 6.9f) && (b.rays == 1));

	/*
	 * The largest case, a full set and lights past it, among 20,000 pixels of every mix of strengths, colours, styles,
	 * shadows and exposures: no channel is brighter than the walk to the bounds writes it, none darker by more than
	 * the limit (MTL_RTDIR_REST_STEP and the share of the light found, MTL_RTDIR_REST_MOST at most), and no more rays.
	 */
	for (round = 0; round < 20000; round++)
	{
		const float exposure = (round % 5 == 0) ? 0.25f : ((round % 5 == 1) ? 16.0f : grid_rand(0.5f, 2.0f));
		const float top = (round % 3 == 0) ? 3.0f : ((round % 3 == 1) ? 60.0f : 600.0f);
		const unsigned n = (round % 7 == 0) ? 1 + (round / 7) % 40 : 40;

		for (i = 0; i < n; i++)
		{
			/* most lights weak, a few strong, as in a map */
			const float u = grid_rand(0.0f, 1.0f), y = style[(unsigned)grid_rand(0.0f, 7.99f)];

			l[i].s = 0.01f + top * u * u * u * u;
			l[i].rgb[i % 3] = y;
			l[i].rgb[(i + 1) % 3] = y * ((round & 1) ? 1.0f : grid_rand(0.0f, 1.0f));
			l[i].rgb[(i + 2) % 3] = y * ((round & 1) ? 1.0f : grid_rand(0.0f, 1.0f));
			l[i].lit = (round % 11 == 0) ? 1 : ((round % 11 == 1) ? 0 : (grid_rand(0.0f, 1.0f) < 0.3f));
		}

		a = rest_pixel(l, n, exposure, 0);
		b = rest_pixel(l, n, exposure, 1);
		worst = fmaxf(worst, rest_diff(&a, &b, exposure));
		over += (rest_diff(&a, &b, exposure) > 1e-3f + a.found * exposure * 1e-5f + fminf(MTL_RTDIR_REST_MOST,
			MTL_RTDIR_REST_STEP + MTL_RTDIR_REST_SHARE * (b.light[0] + b.light[1] + b.light[2]) / 3.0f * exposure)) ? 1 : 0;
		over += (fabsf(b.found - (b.light[0] + b.light[1] + b.light[2]) / 3.0f) > 1e-4f * (1.0f + b.found)) ? 1 : 0;
		over += (b.rays > a.rays) ? 1 : 0;

		for (c = 0; c < 3; c++)
		{
			over += (b.light[c] > a.light[c] * 1.00001f) ? 1 : 0;
		}

		over += (!b.cut && (a.capped != b.capped)) || (b.cut && b.capped);
		fewer += (b.rays < a.rays) ? 1 : 0;
		same += (b.rays == a.rays) ? 1 : 0;
	}

	CHECK(over == 0);
	CHECK((worst > 0.5f * MTL_RTDIR_REST_MOST) && (worst <= MTL_RTDIR_REST_MOST));
	CHECK(fewer > 5000);
	CHECK(same > 100);

	/* the review's wall (I4): a second light that falls by 0.01 a pixel through the limit; no pixel steps from the next */
	for (i = 0, worst = 0.0f; i < 1000; i++)
	{
		rest_white(&l[0], 60.0f, 1.0f);
		rest_white(&l[1], 10.0f - 0.01f * (float)i, 1.0f);
		b = rest_pixel(l, 2, 1.0f, 1);

		if (i)
		{
			worst = fmaxf(worst, rest_diff(&a, &b, 1.0f));
		}

		a = b;
	}

	CHECK((a.light[0] == 60.0f) && (worst < 0.05f));

	/*
	 * The same with 32 lights, 300 walls: each light's strength goes its own way from one end of the wall to the
	 * other, so they change places, lit and shadowed ones alike, and cross the limit. No neighbour of 4,000 is off by
	 * half a step where the walk to the bounds is off by a tenth of one.
	 */
	for (round = 0, worst = 0.0f; round < 300; round++)
	{
		float from[32], to[32], top = (round & 1) ? 12.0f : 60.0f;
		rest_pixel_t a0, b0;

		for (i = 0; i < 32; i++)
		{
			from[i] = top * powf(grid_rand(0.05f, 1.0f), 3.0f);
			to[i] = top * powf(grid_rand(0.05f, 1.0f), 3.0f);
			rest_white(&l[i], 0.0f, 1.0f);
			l[i].rgb[i % 3] = grid_rand(0.2f, 1.0f);

			/* at most 15 lit: the bound of 16 has steps of its own, which are not this rule's */
			l[i].lit = (i < 15) && (i % 2);
		}

		memset(&a0, 0, sizeof(a0));
		memset(&b0, 0, sizeof(b0));

		for (t = 0; t < 4000; t++)
		{
			for (i = 0; i < 32; i++)
			{
				l[i].s = from[i] + (to[i] - from[i]) * (float)t / 4000.0f;
			}

			a = rest_pixel(l, 32, 1.0f, 0);
			b = rest_pixel(l, 32, 1.0f, 1);

			if (t && (rest_diff(&a, &a0, 1.0f) < 0.1f))
			{
				worst = fmaxf(worst, rest_diff(&b, &b0, 1.0f));
			}

			a0 = a;
			b0 = b;
		}
	}

	printf("rm_rtdir_test: the fade's largest step from one pixel to the next: %.3f of 255\n", (double)worst);
	CHECK((worst > 0.0f) && (worst < 0.5f));

	/* I3: 40 lights seen, 4 strong and 36 that the picture cannot show: the weights end the walk, the bounds do not */
	for (i = 0; i < 40; i++)
	{
		rest_white(&l[i], (i < 4) ? 100.0f : 0.01f, 1.0f);
	}

	a = rest_pixel(l, 40, 1.0f, 0);
	b = rest_pixel(l, 40, 1.0f, 1);
	CHECK((a.rays == 16) && (a.capped == 0) && (b.rays == 4) && b.cut && (b.capped == 0));

	/* 40 strong ones, all but 4 behind a wall: the bound is reached with the rule as without it */
	for (i = 0; i < 40; i++)
	{
		rest_white(&l[i], 1000.0f + (float)i, 1.0f);
		l[i].lit = (i > 35);
	}

	a = rest_pixel(l, 40, 1.0f, 0);
	b = rest_pixel(l, 40, 1.0f, 1);
	CHECK((a.rays == MTL_RTDIR_MAX_RAYS) && (b.rays == a.rays) && a.capped && b.capped && !b.cut);
	CHECK((b.light[0] == a.light[0]) && (b.light[0] > 4000.0f));

	/* a full set that together adds less than half of the limit: no ray at all */
	for (i = 0; i < 32; i++)
	{
		rest_white(&l[i], MTL_RTDIR_REST_STEP / (2.1f * MTL_RTDIR_MAX_RAYS), 1.0f);
	}

	b = rest_pixel(l, 32, 1.0f, 1);
	CHECK((b.rays == 0) && (b.light[0] == 0.0f) && b.cut);
}

/* ---- TASK435: the work that TASK414 and TASK419 leave out, counted -------------------------- */

/* a count held to its bound: a line that names what is done again, and a failure */
static void
count_held(const char *name, unsigned long n, unsigned long most)
{
	checks++;
	printf("rm_rtdir_test: counts: %s: %lu, at most %lu\n", name, n, most);

	if (n > most)
	{
		failures++;
		printf("FAIL %s:%d: %lu > %lu (%s, step 0, host)\n", __FILE__, __LINE__, n, most, name);
	}
}

/* the grid of n lights: its cells, and how many lights stand in their lists */
static unsigned long
count_grid(const rm_rtdir_light_t *l, unsigned n, unsigned long *listed)
{
	unsigned long words = 0, cells = 0;
	unsigned *g = rm_rtdir_grid_build(l, n, &words);

	CHECK(g != NULL);

	if (g)
	{
		cells = (unsigned long)g[4] * g[5] * g[6];
		*listed = words - (MTL_RTDIR_GRID_HEAD + cells + 2 + n);
	}

	free(g);
	return cells;
}

static void
test_counts(void)
{
	static rm_rtdir_light_t l[300];
	rest_light_t p[40];
	unsigned long cells, tries = 0, listed = 0, rays = 0, all = 0;
	unsigned i, round;

	grid_rng = 435u;

	/*
	 * Lights far outside the bound, whose boxes of reach cover the grid (AR-5): the sphere of four of them meets its
	 * corner and that of four does not. One of the first is tried against every cell in both passes, and one of the
	 * others against none. That cost a light is as it is: nothing bounds the tries of all of them together.
	 */
	memset(l, 0, sizeof(l));

	for (i = 0; i < 8; i++)
	{
		l[i].pos[0] = l[i].pos[1] = l[i].pos[2] = (i % 2) ? 18192.0f : RM_RTDIR_GRID_BOUND + 0.995f * RM_RTDIR_MAX_INTENSITY / sqrtf(3.0f);
		l[i].pos[3] = RM_RTDIR_MAX_INTENSITY;
		l[i].spot[3] = MTL_RTDIR_NOSPOT;
	}

	cells = count_grid(l, 8, &listed);
	CHECK((cells > 10000) && (listed >= 4) && (listed % 4 == 0) && (rm_rtdir_grid_tested > 0));
	count_held("cells tried for far lights", rm_rtdir_grid_tested, 2 * 4 * cells);

	/* a map's lights: each is tried against the cells of its own box alone, and listed in those its sphere meets */
	for (i = 0; i < 300; i++)
	{
		l[i].pos[0] = grid_rand(-2000, 2000);
		l[i].pos[1] = grid_rand(-1500, 1500);
		l[i].pos[2] = grid_rand(-300, 500);
		l[i].pos[3] = grid_rand(100, 500);
		tries += 2 * (unsigned long)powf(floorf(2.0f * (l[i].pos[3] * 1.001f + 0.25f) / (float)RM_RTDIR_GRID_CELL) + 2.0f, 3.0f);
	}

	(void)count_grid(l, 300, &listed);
	count_held("cells tried for a map's lights", rm_rtdir_grid_tested, tries);
	count_held("lights listed in the cells", listed, tries / 3);

	/* most lights weak, a few strong, three of ten lit: the rays of 2,000 pixels, and those with every light whole */
	for (round = 0; round < 2000; round++)
	{
		for (i = 0; i < 40; i++)
		{
			const float u = grid_rand(0.0f, 1.0f);

			rest_white(&p[i], 0.01f + 200.0f * powf(u, 8.0f), 1.0f);
			p[i].lit = grid_rand(0.0f, 1.0f) < 0.3f;
		}

		rays += rest_pixel(p, 40, 1.0f, 1).rays;
		all += rest_pixel(p, 40, 1.0f, 0).rays;
	}

	printf("rm_rtdir_test: counts: %lu shadow rays with every light whole\n", all);
	count_held("shadow rays", rays, 41000);
}

int
main(int argc, char **argv)
{
	if ((argc > 1) && !strcmp(argv[1], "-counts"))
	{
		test_counts();
		printf("rm_rtdir_test: %d checks, %d failed\n", checks, failures);
		return failures ? 1 : 0;
	}

	if ((argc > 1) && !strcmp(argv[1], "-sun"))
	{
		test_sun_width();
		printf("rm_rtdir_test: %d checks, %d failed\n", checks, failures);
		return failures ? 1 : 0;
	}

	test_on();
	test_scale();
	test_at();
	test_light();
	test_no_lightmap_kernel();
	test_detail_unit();
	test_detail_tilt();
	test_detail_rivets();
	test_material();
	test_material_unit();
	test_host_binding();
	test_open_kernel();
	test_fit_binding();
	test_q();
	test_fit();
	test_fit_enters();
	test_fit_light();
	test_fit_map();
	test_fit_luxel();
	test_fit_tree();
	test_fit_tree_map();
	test_fit_face();
	test_fit_st();
	test_keep();
	test_visible_choice();
	test_pack();
	test_styles();
	test_view_lines();
	test_emit_scale();
	test_reflectivity();
	test_emitter();
	test_pack_emitters();
	test_mixed_choice();
	test_dlight();
	test_dlight_bound();
	test_self();
	test_mode();
	test_sky_sun();
	test_sun_width();
	test_bounce();
	test_reload();
	test_reload_glue();
	test_bounce_kernel();
	test_grid();
	test_weight();
	test_rest();
	test_counts();
	printf("rm_rtdir_test: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
