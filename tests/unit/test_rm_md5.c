/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * The pure part of ref_metal's MD5 models (TASK270),
 * src/client/refresh/metal/rm_md5pure.c: the file and skin names, the
 * decision to draw the MD5 or the MD2, the frame that stands for each MD2
 * frame and where it goes, the index and
 * texture coordinate lists, the points a texture seam splits and their
 * normals, the nearest light normal and the lerp. The
 * models are built in memory; no game data is used.
 *
 * =======================================================================
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/client/refresh/metal/header/rm_md5.h"

#define T_NAME 64

/* A model of n meshes, each of nv vertices and nt triangles (0, 1, 2 repeated); free with t_model_free. */
static void
t_model(md5_model_t *m, int n, int nv, int nt)
{
	int i, k;

	memset(m, 0, sizeof(*m));
	m->num_meshes = n;
	m->meshes = calloc((size_t)(n ? n : 1), sizeof(md5_mesh_t));

	for (i = 0; i < n; i++)
	{
		md5_mesh_t *me = &m->meshes[i];

		me->num_verts = nv;
		me->verts = calloc((size_t)(nv ? nv : 1), sizeof(md5_vert_t));
		me->num_tris = nt;
		me->tris = calloc((size_t)(nt ? nt : 1), sizeof(*me->tris));

		for (k = 0; k < nv; k++)
		{
			me->verts[k].st[0] = (float)i + k / 100.0f;
			me->verts[k].st[1] = 0.5f;
		}

		for (k = 0; k < nt; k++)
		{
			me->tris[k][0] = 0;
			me->tris[k][1] = (nv > 1) ? 1 : 0;
			me->tris[k][2] = (nv > 2) ? 2 : 0;
		}
	}
}

static void
t_model_free(md5_model_t *m)
{
	int i;

	for (i = 0; i < m->num_meshes; i++)
	{
		free(m->meshes[i].verts);
		free(m->meshes[i].tris);
	}

	free(m->meshes);
	memset(m, 0, sizeof(*m));
}

TEST(rm_md5_paths_names)
{
	char mesh[T_NAME], anim[T_NAME], scale[T_NAME];

	T_EQ_INT(rm_md5_paths("models/monsters/soldier/tris.md2", mesh, anim, scale, sizeof(mesh)), 1);
	T_EQ_STR(mesh, "models/monsters/soldier/md5/tris.md5mesh");
	T_EQ_STR(anim, "models/monsters/soldier/md5/tris.md5anim");
	T_EQ_STR(scale, "models/monsters/soldier/md5/tris.md5scale");

	/* the case of the extension, and a model at the top */
	T_EQ_INT(rm_md5_paths("models/a/W_Gun.MD2", mesh, anim, scale, sizeof(mesh)), 1);
	T_EQ_STR(mesh, "models/a/md5/W_Gun.md5mesh");
	T_EQ_INT(rm_md5_paths("tris.md2", mesh, anim, scale, sizeof(mesh)), 1);
	T_EQ_STR(anim, "md5/tris.md5anim");

	/* refused: not an MD2, no base, a sprite, too long; every output emptied */
	T_EQ_INT(rm_md5_paths("models/a/tris.sp2", mesh, anim, scale, sizeof(mesh)), 0);
	T_EQ_STR(mesh, "");
	T_EQ_STR(anim, "");
	T_EQ_STR(scale, "");
	T_EQ_INT(rm_md5_paths("models/a/.md2", mesh, anim, scale, sizeof(mesh)), 0);
	T_EQ_INT(rm_md5_paths("md2", mesh, anim, scale, sizeof(mesh)), 0);
	T_EQ_INT(rm_md5_paths("", mesh, anim, scale, sizeof(mesh)), 0);

	/* the longest that fits, the md5scale's: 63 bytes and the NUL */
	{
		char name[T_NAME + 8], want[T_NAME + 8];
		const char *tail = "/md5/t.md5scale";
		size_t dir = (T_NAME - 1) - strlen(tail);

		memset(name, 'a', dir);
		strcpy(name + dir, "/t.md2");
		memset(want, 'a', dir);
		strcpy(want + dir, tail);
		T_EQ_INT(strlen(want), T_NAME - 1);
		T_EQ_INT(rm_md5_paths(name, mesh, anim, scale, sizeof(mesh)), 1);
		T_EQ_STR(scale, want);

		/* one byte more does not fit */
		memset(name, 'a', dir + 1);
		strcpy(name + dir + 1, "/t.md2");
		T_EQ_INT(rm_md5_paths(name, mesh, anim, scale, sizeof(mesh)), 0);
		T_EQ_STR(mesh, "");
		T_EQ_STR(scale, "");
	}
}

TEST(rm_md5_skin_names)
{
	char out[T_NAME];

	T_EQ_INT(rm_md5_skin_path("models/monsters/soldier/tris.md2", "models/monsters/soldier/skin_lt.pcx", ".png",
			out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/soldier/md5/skin_lt.png");

	/* the base of a skin in another directory, a backslash, no extension, the last extension only */
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "players/male/grunt.pcx", ".tga", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/grunt.tga");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models\\a\\skin.pcx", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin.png");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "skin", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin.png");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/rockets.001.pcx", ".png", out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/rockets.001.png");

	/* refused: the file's name may hold anything */
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/", ".png", out, sizeof(out)), 0);
	T_EQ_STR(out, "");
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/..pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/.hidden.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/c:x.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/a b.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "models/a/\xe9.pcx", ".png", out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", "", ".png", out, sizeof(out)), 0);

	/* too long */
	{
		char skin[200];

		memset(skin, 'x', 150);
		strcpy(skin + 150, ".pcx");
		T_EQ_INT(rm_md5_skin_path("models/a/tris.md2", skin, ".png", out, sizeof(out)), 0);
		T_EQ_STR(out, "");
	}
}

/*
 * The skins that the 1997 game, its two mission packs and Threewave CTF
 * name in their models below models/ that the re-release has an MD5 for:
 * the names without ".pcx", and the directories of the models with them.
 * Each skin is in its model's directory. The tank's four are not here.
 */
static const struct
{
	const char *skins, *dirs;
} t_skins[] = {
	{ "dead1",
		"deadbods/dude" },
	{ "skin",
		"items/adrenal items/ammo/bullets/medium items/ammo/cells/medium items/ammo/grenades/medium "
		"items/ammo/rockets/medium items/ammo/shells/medium items/ammo/slugs/medium items/armor/body "
		"items/armor/combat items/armor/jacket items/armor/screen items/armor/shard items/armor/shield items/band "
		"items/breather items/enviro items/healing/large items/healing/medium items/healing/stimpack "
		"items/invulner items/keys/data_cd items/keys/key items/keys/pass items/keys/power items/keys/pyramid "
		"items/keys/spinner items/keys/target items/mega_h items/pack items/quaddama items/silencer "
		"monsters/commandr/head monsters/commandr monsters/parasite/segment objects/barrels objects/grenade "
		"objects/rocket weapons/g_bfg weapons/g_chain weapons/g_hyperb weapons/g_launch weapons/g_machn "
		"weapons/g_rail weapons/g_rocket weapons/g_shotg weapons/g_shotg2 weapons/v_bfg weapons/v_blast "
		"weapons/v_chain weapons/v_handgr weapons/v_hyperb weapons/v_launch weapons/v_machn weapons/v_rail "
		"weapons/v_rocket weapons/v_shotg weapons/v_shotg2 weapons/g_shotx ammo/am_disr ammo/am_prox "
		"items/ddamage items/dopple items/goggles monsters/turretbase weapons/g_beamer weapons/g_chainf "
		"weapons/g_dist weapons/g_etf_rifle weapons/g_nuke weapons/g_prox weapons/v_chainf weapons/v_dist "
		"weapons/v_etf_rifle weapons/v_tesla ctf/haste ctf/regeneration ctf/resistance ctf/strength "
		"weapons/grapple" },
	{ "red_skin",
		"items/keys/red_key" },
	{ "skin pain",
		"monsters/berserk monsters/boss1 monsters/boss2 monsters/boss3/jorg monsters/boss3/rider monsters/brain "
		"monsters/flipper monsters/float monsters/flyer monsters/gladiatr monsters/gunner monsters/infantry "
		"monsters/mutant monsters/parasite monsters/blackwidow monsters/blackwidow2 monsters/stalker" },
	{ "skin pain bi_pain bi_sk3",
		"monsters/bitch" },
	{ "skin pain rskin rpain",
		"monsters/hover monsters/medic" },
	{ "i_skin i_skin02 i_skin03",
		"monsters/insane" },
	{ "base",
		"monsters/parasite/tip weapons/g_blast weapons/g_flareg" },
	{ "skin_lt skin_ltp skin pain skin_ss skin_ssp",
		"monsters/soldier" },
	{ "skin skin2 skin3",
		"objects/dmspot" },
	{ "k_skin",
		"items/keys/green_key" },
	{ "q_skin",
		"items/quadfire" },
	{ "droid",
		"monsters/fixbot" },
	{ "gekk gekpain1 gekpain2",
		"monsters/gekk" },
	{ "m_skin",
		"objects/ammo" },
	{ "f_skin",
		"objects/trapfx" },
	{ "ripper",
		"weapons/g_boom" },
	{ "skin_pu",
		"weapons/g_trap weapons/z_trap" },
	{ "r_skin",
		"weapons/v_boomer" },
	{ "post_drk",
		"weapons/v_shotx" },
	{ "t_skin2",
		"weapons/v_trap" },
	{ "skin2",
		"ammo/am_flechette" },
	{ "skin3",
		"ammo/am_tesl" },
	{ "skin pain2",
		"monsters/carrier" },
	{ "skin skin1 skin2",
		"monsters/turret" },
	{ "proxskin",
		"weapons/g_plaunch weapons/v_plaunch" },
	{ "skin skin1 skin2 skin3",
		"weapons/g_tesla" },
	{ "skin1",
		"weapons/v_beamer" },
};

static const char *t_has[4];    /* the files t_hasfile knows; none: it knows every name */

static int
t_hasfile(const char *name)
{
	int i;

	for (i = 0; (i < 4) && t_has[i]; i++)
	{
		if (!strcmp(name, t_has[i]))
		{
			return 1;
		}
	}

	return !t_has[0];
}

/* every skin but the tank commander's two is looked for under its own name (FIX566) */
TEST(rm_md5_skin_files_of_the_game)
{
	char skins[128], dirs[2048], md2[T_NAME], skin[T_NAME], want[T_NAME], out[T_NAME];
	char *d, *s, *dnext, *snext;
	size_t i;
	int n = 0;

	memset(t_has, 0, sizeof(t_has));

	for (i = 0; i < sizeof(t_skins) / sizeof(t_skins[0]); i++)
	{
		T_CHECK(strlen(t_skins[i].dirs) < sizeof(dirs));
		snprintf(dirs, sizeof(dirs), "%s", t_skins[i].dirs);

		for (d = strtok_r(dirs, " ", &dnext); d; d = strtok_r(NULL, " ", &dnext))
		{
			snprintf(md2, sizeof(md2), "models/%s/tris.md2", d);
			snprintf(skins, sizeof(skins), "%s", t_skins[i].skins);

			for (s = strtok_r(skins, " ", &snext); s; s = strtok_r(NULL, " ", &snext))
			{
				snprintf(skin, sizeof(skin), "models/%s/%s.pcx", d, s);
				snprintf(want, sizeof(want), "models/%s/md5/%s.png", d, s);
				T_EQ_INT(rm_md5_skin_file(md2, skin, t_hasfile, out, sizeof(out)), 1);
				T_EQ_STR(out, want);
				n++;
			}
		}
	}

	T_EQ_INT(n, 170);
}

TEST(rm_md5_skin_file_choice)
{
	static const char *const tank = "models/monsters/tank/tris.md2";
	static const char *const cskin = "models/monsters/tank/../ctank/skin.pcx";
	static const char *const cpain = "models/monsters/tank/../ctank/pain.pcx";
	char out[T_NAME];

	memset(t_has, 0, sizeof(t_has));
	T_EQ_INT(rm_md5_skin_file(tank, "models/monsters/tank/skin.pcx", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/skin.png");
	T_EQ_INT(rm_md5_skin_file(tank, "models/monsters/tank/pain.pcx", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/pain.png");
	T_EQ_INT(rm_md5_skin_file(tank, cskin, t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/cskin.png");
	T_EQ_INT(rm_md5_skin_file(tank, cpain, t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/cpain.png");

	/* the same names as the re-release's MD2 has them, and a directory other than the model's */
	T_EQ_INT(rm_md5_skin_file(tank, "models/monsters/tank/cpain.pcx", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/cpain.png");
	T_EQ_INT(rm_md5_skin_file("models/monsters/bitch2/tris.md2", "models/monsters/bitch/skin.pcx", t_hasfile, out,
			sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/bitch2/md5/skin.png");

	/* a .tga of the commander's goes before the tank's .png; with neither of its own, the tank's */
	t_has[0] = "models/monsters/tank/md5/pain.png";
	t_has[1] = "models/monsters/tank/md5/cpain.tga";
	T_EQ_INT(rm_md5_skin_file(tank, cpain, t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/cpain.tga");
	t_has[1] = NULL;
	T_EQ_INT(rm_md5_skin_file(tank, cpain, t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/monsters/tank/md5/pain.png");

	/* no file, and a name that is refused */
	T_EQ_INT(rm_md5_skin_file(tank, cskin, t_hasfile, out, sizeof(out)), 0);
	T_EQ_STR(out, "");
	memset(t_has, 0, sizeof(t_has));
	T_EQ_INT(rm_md5_skin_file(tank, "models/monsters/tank/", t_hasfile, out, sizeof(out)), 0);
	T_EQ_STR(out, "");
}

/*
 * TASK424: the 141 glow pictures the re-release has beside its MD5 skins
 * ("<base>_glow.png" for the skin "<base>.png"): each model's directory
 * and the skins that have one.
 */
static const struct
{
	const char *dir, *bases;
} t_glows[] = {
	{ "ammo/am_disr", "skin" },
	{ "ammo/am_tesl", "skin3" },
	{ "items/adrenal", "skin" },
	{ "items/ammo/cells/medium", "skin" },
	{ "items/armor/screen", "skin" },
	{ "items/armor/shield", "skin" },
	{ "items/goggles", "skin" },
	{ "items/healing/large", "skin" },
	{ "items/healing/medium", "skin" },
	{ "items/healing/stimpack", "skin" },
	{ "items/keys/green_key", "k_skin" },
	{ "items/keys/key", "skin" },
	{ "items/keys/pass", "skin" },
	{ "items/keys/power", "skin" },
	{ "items/keys/pyramid", "skin" },
	{ "items/keys/red_key", "red_skin" },
	{ "items/keys/spinner", "skin" },
	{ "items/keys/target", "skin" },
	{ "items/mega_h", "skin" },
	{ "monsters/berserk", "pain skin" },
	{ "monsters/bitch", "bi_pain bi_sk3 pain skin" },
	{ "monsters/blackwidow", "pain skin" },
	{ "monsters/blackwidow2", "pain skin" },
	{ "monsters/boss1", "pain pain2 skin skin2" },
	{ "monsters/boss2", "pain skin" },
	{ "monsters/boss3/jorg", "pain skin" },
	{ "monsters/boss3/rider", "pain skin" },
	{ "monsters/brain", "pain skin" },
	{ "monsters/carrier", "pain2 skin" },
	{ "monsters/commandr", "skin" },
	{ "monsters/commandr/head", "skin" },
	{ "monsters/float", "pain skin" },
	{ "monsters/flyer", "pain skin" },
	{ "monsters/gekk", "gekpain1 gekpain2" },
	{ "monsters/gladiatr", "pain pain2 skin skin2" },
	{ "monsters/gunner", "cpain cskin pain skin" },
	{ "monsters/hover", "pain rpain rskin skin" },
	{ "monsters/infantry", "pain skin" },
	{ "monsters/medic", "pain rpain rskin skin" },
	{ "monsters/parasite", "pain skin" },
	{ "monsters/soldier", "pain skin skin_lt skin_ltp skin_ss skin_ssp sold01 sold01_p sold02 sold02_p sold03 sold03_p" },
	{ "monsters/stalker", "pain skin" },
	{ "monsters/tank", "cpain cskin pain skin" },
	{ "monsters/turret", "skin skin1 skin2" },
	{ "monsters/turretbase", "skin" },
	{ "objects/barrels", "skin" },
	{ "objects/dmspot", "skin skin2 skin3" },
	{ "objects/grenade", "skin" },
	{ "objects/grenade3", "skin" },
	{ "objects/pointer", "skin" },
	{ "objects/rocket", "skin" },
	{ "objects/trapfx", "f_skin" },
	{ "weapons/g_beamer", "skin" },
	{ "weapons/g_bfg", "skin" },
	{ "weapons/g_blast", "base" },
	{ "weapons/g_boom", "ripper" },
	{ "weapons/g_chain", "skin" },
	{ "weapons/g_dist", "skin" },
	{ "weapons/g_etf_rifle", "skin" },
	{ "weapons/g_hyperb", "skin" },
	{ "weapons/g_launch", "skin" },
	{ "weapons/g_machn", "skin" },
	{ "weapons/g_nuke", "skin" },
	{ "weapons/g_plaunch", "proxskin" },
	{ "weapons/g_rail", "skin" },
	{ "weapons/g_rocket", "skin" },
	{ "weapons/g_shotg", "skin" },
	{ "weapons/g_shotg2", "skin" },
	{ "weapons/g_shotx", "skin" },
	{ "weapons/g_tesla", "skin skin1 skin2 skin3" },
	{ "weapons/g_trap", "skin_pu" },
	{ "weapons/grapple", "skin" },
	{ "weapons/v_beamer", "skin skin1" },
	{ "weapons/v_bfg", "skin" },
	{ "weapons/v_blast", "skin" },
	{ "weapons/v_boomer", "r_skin" },
	{ "weapons/v_dist", "skin" },
	{ "weapons/v_etf_rifle", "skin" },
	{ "weapons/v_handgr", "skin" },
	{ "weapons/v_hyperb", "skin" },
	{ "weapons/v_launch", "skin" },
	{ "weapons/v_plaunch", "proxskin" },
	{ "weapons/v_rail", "skin" },
	{ "weapons/v_rocket", "skin" },
	{ "weapons/v_shotg", "skin" },
	{ "weapons/v_shotx", "post_drk" },
	{ "weapons/v_trap", "t_skin2" },
};

/* the 15 that no skin of t_skins and none of the tank's four names: skins the re-release added, and two models of its own */
static const char *const t_glow_unnamed =
	" monsters/boss1/pain2 monsters/boss1/skin2 monsters/gladiatr/pain2 monsters/gladiatr/skin2"
	" monsters/gunner/cpain monsters/gunner/cskin monsters/soldier/sold01 monsters/soldier/sold01_p"
	" monsters/soldier/sold02 monsters/soldier/sold02_p monsters/soldier/sold03 monsters/soldier/sold03_p"
	" objects/grenade3/skin objects/pointer/skin weapons/v_beamer/skin ";

/* 1 when the games' models name the skin base of the model in dir (t_skins, and the tank's four) */
static int
t_skin_named(const char *dir, const char *base)
{
	char skins[128], dirs[2048];
	char *d, *s, *dnext, *snext;
	size_t i;

	if (!strcmp(dir, "monsters/tank"))
	{
		return !strcmp(base, "skin") || !strcmp(base, "pain") || !strcmp(base, "cskin") || !strcmp(base, "cpain");
	}

	for (i = 0; i < sizeof(t_skins) / sizeof(t_skins[0]); i++)
	{
		snprintf(dirs, sizeof(dirs), "%s", t_skins[i].dirs);

		for (d = strtok_r(dirs, " ", &dnext); d; d = strtok_r(NULL, " ", &dnext))
		{
			if (strcmp(d, dir))
			{
				continue;
			}

			snprintf(skins, sizeof(skins), "%s", t_skins[i].skins);

			for (s = strtok_r(skins, " ", &snext); s; s = strtok_r(NULL, " ", &snext))
			{
				if (!strcmp(s, base))
				{
					return 1;
				}
			}
		}
	}

	return 0;
}

/*
 * Each of the re-release's 141 glow pictures is the one rm_md5_glow_file
 * names for its skin's image, and is reached from a skin the games' models
 * name (126) or is one of the 15 listed (TASK424)
 */
TEST(rm_md5_glow_files_of_the_game)
{
	char bases[256], skin[T_NAME], glow[T_NAME], want[T_NAME], md2[T_NAME], pcx[T_NAME], key[T_NAME];
	char *b, *bnext;
	size_t i;
	int n = 0, named = 0, unnamed = 0;

	for (i = 0; i < sizeof(t_glows) / sizeof(t_glows[0]); i++)
	{
		T_CHECK(strlen(t_glows[i].bases) < sizeof(bases));
		snprintf(bases, sizeof(bases), "%s", t_glows[i].bases);

		for (b = strtok_r(bases, " ", &bnext); b; b = strtok_r(NULL, " ", &bnext))
		{
			memset(t_has, 0, sizeof(t_has));
			snprintf(md2, sizeof(md2), "models/%s/tris.md2", t_glows[i].dir);
			snprintf(pcx, sizeof(pcx), "models/%s/%s.pcx", t_glows[i].dir, b);
			snprintf(want, sizeof(want), "models/%s/md5/%s_glow.png", t_glows[i].dir, b);
			snprintf(key, sizeof(key), " %s/%s ", t_glows[i].dir, b);

			/* from the MD2's skin name to the MD5's image, and from that to its glow picture */
			T_EQ_INT(rm_md5_skin_path(md2, pcx, ".png", skin, sizeof(skin)), 1);
			T_EQ_INT(rm_md5_glow_file(skin, t_hasfile, glow, sizeof(glow)), 1);
			T_EQ_STR(glow, want);
			n++;

			if (t_skin_named(t_glows[i].dir, b))
			{
				named++;
				T_CHECK(!strstr(t_glow_unnamed, key));
			}
			else
			{
				unnamed++;
				T_CHECK(strstr(t_glow_unnamed, key) != NULL);
			}
		}
	}

	T_EQ_INT(n, 141);
	T_EQ_INT(named, 126);
	T_EQ_INT(unnamed, 15);
}

TEST(rm_md5_glow_file_choice)
{
	char out[T_NAME], tiny[24];

	/* the picture beside the skin's image, its own extension first */
	memset(t_has, 0, sizeof(t_has));
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin_glow.png");
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.tga", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin_glow.tga");
	t_has[0] = "models/a/md5/skin_glow.png";
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.tga", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin_glow.png");
	t_has[0] = "models/a/md5/skin_glow.tga";
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/skin_glow.tga");
	T_EQ_INT(rm_md5_glow_file("models/a/md5/v1.2.png", t_hasfile, out, sizeof(out)), 0);
	t_has[0] = "models/a/md5/v1.2_glow.png";
	T_EQ_INT(rm_md5_glow_file("models/a/md5/v1.2.png", t_hasfile, out, sizeof(out)), 1);
	T_EQ_STR(out, "models/a/md5/v1.2_glow.png");

	/* none there: 0 and an empty name */
	t_has[0] = "models/a/md5/other_glow.png";
	strcpy(out, "x");
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, sizeof(out)), 0);
	T_EQ_STR(out, "");

	/* no extension, an empty base, no name, and a name that does not fit */
	memset(t_has, 0, sizeof(t_has));
	T_EQ_INT(rm_md5_glow_file("models/a.b/md5/skin", t_hasfile, out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_glow_file("models/a/md5/.png", t_hasfile, out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_glow_file("", t_hasfile, out, sizeof(out)), 0);
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, tiny, sizeof(tiny)), 0);
	T_EQ_STR(tiny, "");
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, 27), 1);
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, 26), 0);
	T_EQ_INT(rm_md5_glow_file("models/a/md5/skin.png", t_hasfile, out, 0), 0);
}

/* which glow picture is drawn, and the reason when it is not, in this order */
TEST(rm_md5_glow_why_rules)
{
	T_EQ_INT(rm_md5_glow_why(0, 0, 0, 0, 256, 256), RM_GLOW_NOFILE);
	T_EQ_INT(rm_md5_glow_why(0, 1, 256, 256, 256, 256), RM_GLOW_NOFILE);
	T_EQ_INT(rm_md5_glow_why(1, 0, 256, 256, 256, 256), RM_GLOW_DAMAGED);
	T_EQ_INT(rm_md5_glow_why(1, 1, 256, 128, 256, 256), RM_GLOW_SIZE);
	T_EQ_INT(rm_md5_glow_why(1, 1, 128, 256, 256, 256), RM_GLOW_SIZE);
	T_EQ_INT(rm_md5_glow_why(1, 1, 512, 512, 256, 256), RM_GLOW_SIZE);
	T_EQ_INT(rm_md5_glow_why(1, 1, 0, 0, 0, 0), RM_GLOW_SIZE);
	T_EQ_INT(rm_md5_glow_why(1, 1, 256, 512, 256, 512), RM_GLOW_OK);
	T_EQ_INT(rm_md5_glow_why(1, 1, 16384, 1, 16384, 1), RM_GLOW_OK);

	T_CHECK(strcmp(rm_md5_glow_why_text(RM_GLOW_NOFILE), rm_md5_glow_why_text(RM_GLOW_DAMAGED)) != 0);
	T_CHECK(strcmp(rm_md5_glow_why_text(RM_GLOW_SIZE), rm_md5_glow_why_text(RM_GLOW_DAMAGED)) != 0);
	T_CHECK(strcmp(rm_md5_glow_why_text(RM_GLOW_SIZE), rm_md5_glow_why_text(RM_GLOW_NOFILE)) != 0);
	T_EQ_STR(rm_md5_glow_why_text((rm_glow_why_t)99), "unknown");
}

TEST(rm_md5_accept_decisions)
{
	md5_model_t m;
	md5_anim_t a;
	long nv = -1, ni = -1;

	memset(&a, 0, sizeof(a));
	a.num_frames = 10;

	/* two meshes of 100 vertices and 50 triangles: 200 vertices, 300 indices */
	t_model(&m, 2, 100, 50);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 16384, 49152, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(nv, 200);
	T_EQ_INT(ni, 300);

	/* more animation frames than the MD2 has: drawn (the frame map is the identity) */
	T_EQ_INT(rm_md5_accept(&m, &a, 9, 16384, 49152, &nv, &ni), RM_MD5_OK);

	/* fewer: the MD2 */
	T_EQ_INT(rm_md5_accept(&m, &a, 11, 16384, 49152, &nv, &ni), RM_MD5_FRAMES);

	/* the draw's caps, at and one past */
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 200, 300, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 199, 300, &nv, &ni), RM_MD5_VERTS);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 200, 299, &nv, &ni), RM_MD5_TRIS);

	/* the 16-bit index holds 65535 vertices whatever the cap */
	t_model_free(&m);
	t_model(&m, 8, 8192, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 1000000, 1000000, &nv, &ni), RM_MD5_VERTS);
	t_model_free(&m);
	t_model(&m, 8, 8191, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 10, 1000000, 1000000, &nv, &ni), RM_MD5_OK);
	T_EQ_INT(nv, 65528);

	/* the order: frames before vertices */
	T_EQ_INT(rm_md5_accept(&m, &a, 11, 10, 10, &nv, &ni), RM_MD5_FRAMES);
	t_model_free(&m);

	/* no mesh */
	t_model(&m, 0, 0, 0);
	T_EQ_INT(rm_md5_accept(&m, &a, 1, 16384, 49152, &nv, &ni), RM_MD5_EMPTY);
	t_model_free(&m);

	/* one vertex or two: the alias draw (rm_alias_region) takes none under three, so the MD2; three over the meshes do */
	t_model(&m, 1, 1, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 1, 16384, 49152, &nv, &ni), RM_MD5_FEW);
	t_model_free(&m);
	t_model(&m, 2, 1, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 1, 16384, 49152, &nv, &ni), RM_MD5_FEW);
	t_model_free(&m);
	t_model(&m, 3, 1, 1);
	T_EQ_INT(rm_md5_accept(&m, &a, 1, 16384, 49152, &nv, &ni), RM_MD5_OK);
	t_model_free(&m);

	/* every reason has its own text */
	{
		int i, j;

		for (i = RM_MD5_OK; i <= RM_MD5_PAINT; i++)
		{
			T_CHECK(rm_md5_why_text((rm_md5_why_t)i)[0] != '\0');

			for (j = RM_MD5_OK; j < i; j++)
			{
				T_CHECK(strcmp(rm_md5_why_text((rm_md5_why_t)i), rm_md5_why_text((rm_md5_why_t)j)) != 0);
			}
		}

		T_CHECK(rm_md5_why_text((rm_md5_why_t)99) != NULL);
	}
}

TEST(rm_md5_file_reasons)
{
	T_EQ_INT(rm_md5_file_why(-1, RM_MD5_NOMESH), RM_MD5_NOMESH);
	T_EQ_INT(rm_md5_file_why(-1, RM_MD5_NOANIM), RM_MD5_NOANIM);
	T_EQ_INT(rm_md5_file_why(-1, RM_MD5_NOSCALE), RM_MD5_NOSCALE);
	T_EQ_INT(rm_md5_file_why(0, RM_MD5_NOMESH), RM_MD5_NODATA);
	T_EQ_INT(rm_md5_file_why(1, RM_MD5_NOMESH), RM_MD5_OK);
	T_EQ_INT(rm_md5_file_why(MD5_MAX_FILE, RM_MD5_NOMESH), RM_MD5_OK);
	T_EQ_INT(rm_md5_file_why(MD5_MAX_FILE + 1, RM_MD5_NOMESH), RM_MD5_TOOBIG);

	/* the text names the cap as a number */
	T_EQ_INT(MD5_MAX_FILE, 16 * 1024 * 1024);
	T_CHECK(strstr(rm_md5_why_text(RM_MD5_TOOBIG), "16 MB") != NULL);
}

/* whose files they are (FIX575): the sum of their bytes, and a row of a list by all three of its values */
TEST(rm_md5_files_by_their_bytes)
{
	static const rm_md5_file_t list[] = {
		{ "models/a/tris.md2", 6, 0x85944171f73967e8ull }, { "models/a/tris.md2", 1, 0xaf63dc4c8601ec8cull },
		{ "models/b/tris.md2", 7, 1 }, { NULL, 0, 0 }
	};

	/* the published values of 64-bit FNV-1a; in two parts as in one; a byte above 127 */
	T_CHECK(rm_md5_sum(RM_MD5_SUM, "", 0) == 0xcbf29ce484222325ull);
	T_CHECK(rm_md5_sum(RM_MD5_SUM, "a", 1) == 0xaf63dc4c8601ec8cull);
	T_CHECK(rm_md5_sum(RM_MD5_SUM, "foobar", 6) == 0x85944171f73967e8ull);
	T_CHECK(rm_md5_sum(rm_md5_sum(RM_MD5_SUM, "foo", 3), "bar", 3) == 0x85944171f73967e8ull);
	T_CHECK(rm_md5_sum(RM_MD5_SUM, "\xff", 1) == 0xaf64724c8602eb6eull);

	T_EQ_INT(rm_md5_listed(list, "models/a/tris.md2", 6, 0x85944171f73967e8ull), 1);
	T_EQ_INT(rm_md5_listed(list, "models/a/tris.md2", 1, 0xaf63dc4c8601ec8cull), 1);
	T_EQ_INT(rm_md5_listed(list, "Models/A/TRIS.MD2", 1, 0xaf63dc4c8601ec8cull), 1);
	T_EQ_INT(rm_md5_listed(list, "models/b/tris.md2", 7, 1), 1);
	T_EQ_INT(rm_md5_listed(list, "models/b/tris.md2", 6, 0x85944171f73967e8ull), 0);
	T_EQ_INT(rm_md5_listed(list, "models/a/tris.md2", 7, 0x85944171f73967e8ull), 0);
	T_EQ_INT(rm_md5_listed(list, "models/a/tris.md2", 6, 0x85944171f73967e9ull), 0);
	T_EQ_INT(rm_md5_listed(list + 3, "models/a/tris.md2", 6, 0x85944171f73967e8ull), 0);
}

/* the shipped lists: one MD5 for each of the re-release's 199 names, and an MD2 of the original only where there is one */
TEST(rm_md5_files_of_the_game)
{
	/* in how many files the game, its demo, its patch and the packs have these */
	static const struct
	{
		const char *model;
		int rows;
	} some[] = {
		{ "models/monsters/infantry/tris.md2", 4 }, { "models/monsters/berserk/tris.md2", 3 },
		{ "models/monsters/bitch/tris.md2", 2 }, { "models/weapons/v_blast/tris.md2", 1 },
		{ "models/objects/laser/tris.md2", 0 }, { "players/male/tris.md2", 1 }
	};
	char mesh[T_NAME], anim[T_NAME], scale[T_NAME];
	int i, j, n, stock = 0, rerelease = 0, skins = 0, images = 0;

	for (i = 0; rm_md5_rerelease[i].model; i++, rerelease++)
	{
		T_CHECK(rm_md5_paths(rm_md5_rerelease[i].model, mesh, anim, scale, sizeof(mesh)));
		T_CHECK(rm_md5_rerelease[i].size > 0);

		for (j = 0; j < i; j++)
		{
			T_CHECK(strcmp(rm_md5_rerelease[i].model, rm_md5_rerelease[j].model) != 0);
		}
	}

	for (i = 0; rm_md5_stock[i].model; i++, stock++)
	{
		for (j = 0, n = 0; rm_md5_rerelease[j].model; j++)
		{
			n += !strcmp(rm_md5_stock[i].model, rm_md5_rerelease[j].model);
		}

		if (n != 1)
		{
			t_fail(__FILE__, __LINE__, "%s has no MD5", rm_md5_stock[i].model);
		}

		for (j = 0; j < i; j++)
		{
			T_CHECK(strcmp(rm_md5_stock[i].model, rm_md5_stock[j].model) || (rm_md5_stock[i].sum != rm_md5_stock[j].sum));
		}
	}

	T_EQ_INT(rerelease, 199);
	T_EQ_INT(stock, 246);

	/* what they are painted with (FIX577): the .pcx files of the original, the images in the md5 folders; no row twice */
	for (i = 0; rm_md5_images[i].model; i++)
	{
		const int beside = strstr(rm_md5_images[i].model, "/md5/") != NULL;
		const char *ext = strrchr(rm_md5_images[i].model, '.');

		T_REQUIRE(ext != NULL);
		T_CHECK(beside ? (!strcmp(ext, ".png") || !strcmp(ext, ".tga")) : !strcmp(ext, ".pcx"));
		T_CHECK(!strstr(rm_md5_images[i].model, "_glow."));
		T_CHECK(rm_md5_images[i].size > 0);
		images += beside;
		skins += !beside;

		for (j = 0; j < i; j++)
		{
			T_CHECK(strcmp(rm_md5_images[i].model, rm_md5_images[j].model) || (rm_md5_images[i].sum != rm_md5_images[j].sum));
		}
	}

	T_EQ_INT(skins, 182);
	T_EQ_INT(images, 196);

	for (i = 0; i < (int)(sizeof(some) / sizeof(some[0])); i++)
	{
		for (j = 0, n = 0; rm_md5_stock[j].model; j++)
		{
			n += !strcmp(rm_md5_stock[j].model, some[i].model);
		}

		T_EQ_INT(n, some[i].rows);
	}
}

/* the name of a model as the lists have it: the filesystem opens the same file under both (FIX577) */
TEST(rm_md5_names_as_the_filesystem_cleans_them)
{
	static const char *const same[] = {
		"models/a.b/tris.md2", "./models/a.b/tris.md2", "/models/a.b/tris.md2", "//models/a.b/tris.md2", ".//models/a.b/tris.md2",
		"/./models/a.b/tris.md2", "././models/a.b/tris.md2", "models//a.b/tris.md2", "models/./a.b/tris.md2",
		"models///a.b//tris.md2", "models/././a.b/./tris.md2", "models//./a.b/tris.md2", "models/.//a.b/tris.md2"
	};
	char out[T_NAME];
	size_t i;

	t_write_file("data/t_md5names/models/a.b/tris.md2", "found", 5);
	FS_BuildGameSpecificSearchPath("t_md5names");

	for (i = 0; i < sizeof(same) / sizeof(same[0]); i++)
	{
		T_EQ_INT(FS_LoadFile(same[i], NULL), 5);
		rm_md5_clean(same[i], out, sizeof(out));
		T_EQ_STR(out, same[0]);
	}

	FS_BuildGameSpecificSearchPath("");

	/* names that are others stay so, and one too long is cut */
	rm_md5_clean("models/monsters/tank/../ctank/skin.pcx", out, sizeof(out));
	T_EQ_STR(out, "models/monsters/tank/../ctank/skin.pcx");
	rm_md5_clean("a./.b/..c/.", out, sizeof(out));
	T_EQ_STR(out, "a./.b/..c/.");
	rm_md5_clean("./abc/def", out, 5);
	T_EQ_STR(out, "abc/");
	rm_md5_clean("", out, sizeof(out));
	T_EQ_STR(out, "");
}

/* the models with an md5scale, so an import without one is told: these nine, each by its whole name */
TEST(rm_md5_scale_models)
{
	static const char *const has[] = {
		"monsters/blackwidow2", "monsters/boss3/rider", "monsters/brain", "monsters/flyer", "monsters/gunner",
		"monsters/infantry", "monsters/tank", "weapons/v_handgr", "weapons/v_tesla"
	};
	static const char *const no[] = { "monsters/soldier", "monsters/boss3/jorg", "monsters/tan", "weapons/v_launch" };
	char name[T_NAME];
	size_t i;

	for (i = 0; i < sizeof(has) / sizeof(has[0]); i++)
	{
		snprintf(name, sizeof(name), "models/%s/tris.md2", has[i]);

		if (!rm_md5_has_scale(name))
		{
			t_fail(__FILE__, __LINE__, "%s has an md5scale", name);
		}
	}

	for (i = 0; i < sizeof(no) / sizeof(no[0]); i++)
	{
		snprintf(name, sizeof(name), "models/%s/tris.md2", no[i]);
		T_EQ_INT(rm_md5_has_scale(name), 0);
	}

	T_EQ_INT(rm_md5_has_scale("models/monsters/flyer/"), 0);
	T_EQ_INT(rm_md5_has_scale(""), 0);
}

#define T_FRAMES 10     /* the made-up MD2 */
#define T_STRIDE 44     /* its frames' size: the name and a vertex, at no round number */

/* T_FRAMES names T_STRIDE apart, all 16 bytes used: "run____________0" to 3, then "die____________4" and on */
static const char *
t_names(void)
{
	static char names[T_FRAMES * T_STRIDE];
	int i;

	memset(names, 'x', sizeof(names));

	for (i = 0; i < T_FRAMES; i++)
	{
		memset(names + i * T_STRIDE, '_', 16);
		memcpy(names + i * T_STRIDE, (i < 4) ? "run" : "die", 3);
		names[i * T_STRIDE + 15] = (char)('0' + i);
	}

	return names;
}

/* every frame of an animation with three frames before those of the MD2, two in their middle and two after them */
TEST(rm_md5_map_whole_animation)
{
	static const rm_md5_range_t made[] = {
		{ "models/other/tris.md2", 10, 17, 0, 10, 7, "run____________0", "die____________9" },
		{ "models/made/up/tris.md2", 10, 17, 0, 6, 3, "run____________0", "die____________5" },
		{ "models/made/up/tris.md2", 10, 17, 6, 4, 11, "die____________6", "die____________9" },
		{ NULL, 0, 0, 0, 0, 0, NULL, NULL }
	};
	static const int want[T_FRAMES] = { 3, 4, 5, 6, 7, 8, 11, 12, 13, 14 };
	rm_md5_at_t at[T_FRAMES + 1];
	char other[T_FRAMES * T_STRIDE];
	int i;

	memset(at, 0x5a, sizeof(at));
	rm_md5_map(made, "models/made/up/tris.md2", t_names(), T_STRIDE, T_FRAMES, 17, at);

	for (i = 0; i < T_FRAMES; i++)
	{
		T_EQ_INT(at[i].frame, want[i]);
		T_EQ_FLT(at[i].shift[0], 0.0f);
		T_EQ_FLT(at[i].shift[1], 0.0f);
		T_EQ_FLT(at[i].shift[2], 0.0f);
	}

	T_EQ_INT(at[T_FRAMES].frame, 0x5a5a5a5a);

	/* a mod's MD2 of that name: one frame less, or the animation one more, and each frame is its own */
	rm_md5_map(made, "models/made/up/tris.md2", t_names(), T_STRIDE, T_FRAMES - 1, 17, at);

	for (i = 0; i < T_FRAMES - 1; i++)
	{
		T_EQ_INT(at[i].frame, i);
	}

	rm_md5_map(made, "models/made/up/tris.md2", t_names(), T_STRIDE, T_FRAMES, 18, at);

	for (i = 0; i < T_FRAMES; i++)
	{
		T_EQ_INT(at[i].frame, i);
	}

	/* the same counts and other names, at either end of a range: that range is not taken */
	memcpy(other, t_names(), sizeof(other));
	other[0] = 'R';
	other[9 * T_STRIDE + 15] = 'x';
	rm_md5_map(made, "models/made/up/tris.md2", other, T_STRIDE, T_FRAMES, 17, at);

	for (i = 0; i < T_FRAMES; i++)
	{
		T_EQ_INT(at[i].frame, i);
	}

	/* a model no range names */
	rm_md5_map(made, "models/made/up2/tris.md2", t_names(), T_STRIDE, T_FRAMES, 17, at);
	T_EQ_INT(at[0].frame, 0);
	T_EQ_INT(at[9].frame, 9);
}

/* the shipped ranges: inside both animations, no MD2 frame twice for one model, and the names as long as a field */
TEST(rm_md5_map_shipped_ranges)
{
	static char names[T_FRAMES * 100 * 16];
	const rm_md5_range_t *r;
	rm_md5_at_t at[T_FRAMES * 100];
	int i, n = 0;

	for (r = rm_md5_ranges; r->model; r++, n++)
	{
		T_REQUIRE((r->first >= 0) && (r->count > 0) && (r->to >= 0) && (r->md2_frames <= r->md5_frames));
		T_REQUIRE((r->first + r->count <= r->md2_frames) && (r->to + r->count <= r->md5_frames));
		T_REQUIRE((r->md2_frames <= T_FRAMES * 100) && (strlen(r->first_name) < 16) && (strlen(r->last_name) < 16));

		memset(names, 0, sizeof(names));
		strcpy(&names[r->first * 16], r->first_name);
		strcpy(&names[(r->first + r->count - 1) * 16], r->last_name);
		rm_md5_map(rm_md5_ranges, r->model, names, 16, r->md2_frames, r->md5_frames, at);

		for (i = 0; i < r->md2_frames; i++)
		{
			const int in = (i >= r->first) && (i < r->first + r->count);

			T_EQ_INT(at[i].frame, in ? r->to + i - r->first : i);
		}
	}

	T_EQ_INT(n, 3);
}

/* the shipped ranges by their numbers, which the files gave (docs/runbook/TASK270.md) */
TEST(rm_md5_map_shipped_frames)
{
	static const struct { const char *model; int md2, md5, first, last; const char *a, *b; int frame[4], want[4]; } t[] = {
		{ "models/monsters/infantry/tris.md2", 207, 264, 184, 198, "attak101", "attak115",
			{ 183, 184, 198, 199 }, { 183, 217, 231, 199 } },
		{ "models/weapons/v_launch/tris.md2", 66, 66, 7, 17, "pow01", "pow11", { 6, 7, 17, 18 }, { 6, 6, 16, 18 } },
		{ "models/weapons/v_plaunch/tris.md2", 66, 66, 7, 17, "pow01", "pow11", { 6, 7, 17, 18 }, { 6, 6, 16, 18 } }
	};
	static char names[207 * 16];
	rm_md5_at_t at[207];
	size_t i;
	int k;

	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
	{
		memset(names, 0, sizeof(names));
		strcpy(&names[t[i].first * 16], t[i].a);
		strcpy(&names[t[i].last * 16], t[i].b);
		rm_md5_map(rm_md5_ranges, t[i].model, names, 16, t[i].md2, t[i].md5, at);

		for (k = 0; k < 4; k++)
		{
			T_EQ_INT(at[t[i].frame[k]].frame, t[i].want[k]);
		}
	}
}

/* a frame's two boxes: the MD2's, and one off along each axis and larger by grow at both sides */
static void
t_boxes(int i, rm_md5_box_t *md2, rm_md5_box_t *md5, float x, float y, float z, float grow)
{
	const float off[3] = { x, y, z };
	int j;

	for (j = 0; j < 3; j++)
	{
		md2[i][0][j] = -16.0f - i - j;
		md2[i][1][j] = 20.0f + 2 * i + j;
		md5[i][0][j] = md2[i][0][j] - off[j] - grow;
		md5[i][1][j] = md2[i][1][j] - off[j] + grow;
	}
}

static void
t_shift(const rm_md5_at_t *at, int i, double x, double y, double z)
{
	if ((fabs(at[i].shift[0] - x) > 1e-4) || (fabs(at[i].shift[1] - y) > 1e-4) || (fabs(at[i].shift[2] - z) > 1e-4))
	{
		t_fail(__FILE__, __LINE__, "frame %d: moved (%g %g %g), want (%g %g %g)", i, at[i].shift[0], at[i].shift[1],
				at[i].shift[2], x, y, z);
	}
}

TEST(rm_md5_place_whole_animation)
{
	rm_md5_box_t md2[16], md5[16];
	rm_md5_at_t at[17];
	int i;

	t_boxes(0, md2, md5, 0, 0, 0, 0);
	t_boxes(1, md2, md5, 2, -2, 2, 0);            /* near enough */
	t_boxes(2, md2, md5, 3, -3, 3, 0);            /* at the limit */
	t_boxes(3, md2, md5, 3.25f, 0, 0, 0);         /* over it, an axis at a time */
	t_boxes(4, md2, md5, 0, -3.25f, 0, 0);
	t_boxes(5, md2, md5, 0, 0, 3.25f, 0);
	t_boxes(6, md2, md5, -26, 1, -2, 0);          /* only along the axis that is off */
	t_boxes(7, md2, md5, -26, 8, 0, 3);           /* another mesh: each side within 3 */
	t_boxes(8, md2, md5, -20, 0, 0, 3.25f);       /* another pose between two moved ones */
	t_boxes(9, md2, md5, -30, 4, 0, -3);
	t_boxes(10, md2, md5, -30, 0, 0, 3.25f);      /* another pose beside one that is not moved */
	t_boxes(11, md2, md5, 0, 0, 0, 0);
	t_boxes(12, md2, md5, 5, 0, 0, 2.75f);        /* not twice as far as the sizes differ */
	t_boxes(13, md2, md5, 5.5f, 0, 0, 2.75f);     /* twice */
	t_boxes(14, md2, md5, 0, 0, 0, 0);
	t_boxes(15, md2, md5, 9, 0, 0, 0);
	md2[14][0][1] = NAN;                          /* a frame's scale is any float */

	memset(at, 0x5a, sizeof(at));
	rm_md5_place(16, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);

	for (i = 0; i < 3; i++)
	{
		t_shift(at, i, 0, 0, 0);
	}

	t_shift(at, 3, 3.25, 0, 0);
	t_shift(at, 4, 0, -3.25, 0);
	t_shift(at, 5, 0, 0, 3.25);
	t_shift(at, 6, -26, 0, 0);
	t_shift(at, 7, -26, 8, 0);
	t_shift(at, 8, -28, 6, 0);                    /* halfway between 7 and 9 */
	t_shift(at, 9, -30, 4, 0);
	t_shift(at, 10, 0, 0, 0);
	t_shift(at, 11, 0, 0, 0);
	t_shift(at, 12, 0, 0, 0);
	t_shift(at, 13, 5.5, 0, 0);
	t_shift(at, 14, 13.5 / 2 + 0.5, 0, 0);        /* no number, between 13 and 15 */
	t_shift(at, 15, 9, 0, 0);
	T_EQ_INT(at[16].frame, 0x5a5a5a5a);

	/* the frame number is left as it is, and one frame has no neighbours */
	T_EQ_INT(at[6].frame, 0x5a5a5a5a);
	md2[8][1][2] = INFINITY;
	rm_md5_place(1, (const rm_md5_box_t *)&md2[8], (const rm_md5_box_t *)&md5[8], at);
	t_shift(at, 0, 0, 0, 0);

	/* a shift is at most what the parser takes for a position, so a vertex it moves stays a number */
	t_boxes(0, md2, md5, 65536, 0, 0, 0);
	t_boxes(1, md2, md5, 0, -65540, 0, 0);
	t_boxes(2, md2, md5, 0, 0, 1e30f, 0);
	rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
	t_shift(at, 0, 65536, 0, 0);
	t_shift(at, 1, 0, 0, 0);
	t_shift(at, 2, 0, 0, 0);
}

/* one frame off by (x y z) and half a size of (gx gy gz) more */
static void
t_boxes_by(int i, rm_md5_box_t *md2, rm_md5_box_t *md5, float x, float y, float z, float gx, float gy, float gz)
{
	const float g[3] = { gx, gy, gz };
	int j;

	t_boxes(i, md2, md5, x, y, z, 0);

	for (j = 0; j < 3; j++)
	{
		md5[i][0][j] -= g[j];
		md5[i][1][j] += g[j];
	}
}

/* a pose held while its box breathes stays where it is: no frame of it alone goes back */
TEST(rm_md5_place_held_pose)
{
	rm_md5_box_t md2[9], md5[9];
	rm_md5_at_t at[9];
	int i;

	/* 5.5 back in every frame, the sizes 2.5 apart and once 2.9: less than twice, so that frame is not moved alone */
	for (i = 0; i < 9; i++)
	{
		t_boxes_by(i, md2, md5, -5.5f, 0, 0, 0, 0, (i == 2) ? 2.9f : 2.5f);
	}

	rm_md5_place(9, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);

	for (i = 0; i < 9; i++)
	{
		t_shift(at, i, -5.5, 0, 0);
	}

	/* about the limit: 2.9 and 3.1 in turn, the ends 3.1 */
	for (i = 0; i < 9; i++)
	{
		t_boxes(i, md2, md5, 0, (i & 1) ? -2.9f : -3.1f, 0, 0);
	}

	rm_md5_place(9, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);

	for (i = 0; i < 9; i++)
	{
		t_shift(at, i, 0, -3.1, 0);
	}

	/* a frame that does stand where its MD2 is stays there, between two that were moved far, or the other way */
	t_boxes(0, md2, md5, 0, 0, 20, 0);
	t_boxes(1, md2, md5, 0, 0, 2, 0);
	t_boxes(2, md2, md5, 0, 0, 20, 0);
	t_boxes(3, md2, md5, 0, 0, -2, 0);
	t_boxes(4, md2, md5, 0, 0, 4, 0);
	rm_md5_place(5, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
	t_shift(at, 1, 0, 0, 0);
	t_shift(at, 3, 0, 0, 0);

	/* two frames that went the opposite ways, the mean nowhere */
	t_boxes(0, md2, md5, 0, 0, 8, 0);
	t_boxes(1, md2, md5, 0, 0, 1, 0);
	t_boxes(2, md2, md5, 0, 0, -8, 0);
	rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
	t_shift(at, 1, 0, 0, 0);
}

/* each axis counts: the size that holds a frame in place, the shift that makes a neighbour moved, and the gain */
TEST(rm_md5_place_every_axis)
{
	rm_md5_box_t md2[3], md5[3];
	rm_md5_at_t at[3];
	int j;

	for (j = 0; j < 3; j++)
	{
		/* 5 off along x, less than twice 2.75 whichever axis that is on */
		t_boxes_by(0, md2, md5, 5, 0, 0, (j == 0) ? 2.75f : 0, (j == 1) ? 2.75f : 0, (j == 2) ? 2.75f : 0);
		rm_md5_place(1, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
		t_shift(at, 0, 0, 0, 0);

		/* another pose between two moved along this axis alone */
		t_boxes(0, md2, md5, (j == 0) ? 9 : 0, (j == 1) ? 9 : 0, (j == 2) ? 9 : 0, 0);
		t_boxes(1, md2, md5, 0, 0, 0, 4);
		t_boxes(2, md2, md5, (j == 0) ? 9 : 0, (j == 1) ? 9 : 0, (j == 2) ? 9 : 0, 0);
		rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
		t_shift(at, 1, (j == 0) ? 9 : 0, (j == 1) ? 9 : 0, (j == 2) ? 9 : 0);

		/* 2.9 off between two moved 3.5: nearer with them, whichever axis it is */
		t_boxes(0, md2, md5, (j == 0) ? 3.5f : 0, (j == 1) ? 3.5f : 0, (j == 2) ? 3.5f : 0, 0);
		t_boxes(1, md2, md5, (j == 0) ? 2.9f : 0, (j == 1) ? 2.9f : 0, (j == 2) ? 2.9f : 0, 0);
		t_boxes(2, md2, md5, (j == 0) ? 3.5f : 0, (j == 1) ? 3.5f : 0, (j == 2) ? 3.5f : 0, 0);
		rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
		t_shift(at, 1, (j == 0) ? 3.5 : 0, (j == 1) ? 3.5 : 0, (j == 2) ? 3.5 : 0);
	}

	/* 2 off between two moved 20: nearer to its place where it is, whichever axis it is */
	for (j = 0; j < 3; j++)
	{
		t_boxes(0, md2, md5, (j == 0) ? 20 : 0, (j == 1) ? 20 : 0, (j == 2) ? 20 : 0, 0);
		t_boxes(1, md2, md5, (j == 0) ? 2 : 0, (j == 1) ? 2 : 0, (j == 2) ? 2 : 0, 0);
		t_boxes(2, md2, md5, (j == 0) ? 20 : 0, (j == 1) ? 20 : 0, (j == 2) ? 20 : 0, 0);
		rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
		t_shift(at, 1, 0, 0, 0);
	}

	/* the last frame has no neighbour after it: at[2] still holds the moved one just placed */
	t_boxes(0, md2, md5, 20, 0, 0, 0);
	t_boxes(1, md2, md5, 19, 0, 0, 4);
	rm_md5_place(2, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
	t_shift(at, 1, 0, 0, 0);

	/* a pose moved along one axis all the way, and about the limit along another: neither drops back */
	for (j = 0; j < 3; j++)
	{
		const float a[3][2] = { { 3.5f, 10 }, { 2.9f, 10 }, { 3.5f, 10 } };
		int i;

		for (i = 0; i < 3; i++)
		{
			t_boxes(i, md2, md5, a[i][(j == 0) ? 0 : 1] * (j != 2), a[i][(j == 1) ? 0 : 1] * (j != 0),
					a[i][(j == 2) ? 0 : 1] * (j != 1), 0);
		}

		rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
		t_shift(at, 1, (j == 0) ? 3.5 : (j == 1) ? 10 : 0, (j == 1) ? 3.5 : (j == 2) ? 10 : 0,
				(j == 2) ? 3.5 : (j == 0) ? 10 : 0);

		/* along an axis only one neighbour is moved on, the one before or the one after, it stays */
		for (i = 2; i >= 0; i -= 2)
		{
			t_boxes(2 - i, md2, md5, a[0][(j == 0) ? 0 : 1] * (j != 2), a[0][(j == 1) ? 0 : 1] * (j != 0),
					a[0][(j == 2) ? 0 : 1] * (j != 1), 0);
			t_boxes(i, md2, md5, 10 * (j == 1), 10 * (j == 2), 10 * (j == 0), 0);
			rm_md5_place(3, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
			t_shift(at, 1, 10 * (j == 1), 10 * (j == 2), 10 * (j == 0));
		}
	}

	/* a middle past a float's range is no place to go to, though the sizes are equal */
	for (j = 0; j < 3; j++)
	{
		md2[0][0][j] = md2[0][1][j] = 3e38f;
		md5[0][0][j] = md5[0][1][j] = 0;
	}

	rm_md5_place(1, (const rm_md5_box_t *)md2, (const rm_md5_box_t *)md5, at);
	t_shift(at, 0, 0, 0, 0);
}

TEST(rm_md5_boxes)
{
	static const float pos[4][3] = { { 1, -2, 3 }, { -4, 5, -6 }, { 0, 0, 9 }, { 99, 99, 99 } };
	static const unsigned char v[3][4] = { { 0, 10, 255, 7 }, { 4, 0, 1, 200 }, { 2, 20, 0, 161 } };
	static const float scale[3] = { 0.5f, -1, 2 }, translate[3] = { -1, 3, 10 };
	rm_md5_box_t box;

	rm_md5_box(3, &pos[0][0], box);
	T_EQ_FLT(box[0][0], -4.0f);
	T_EQ_FLT(box[0][1], -2.0f);
	T_EQ_FLT(box[0][2], -6.0f);
	T_EQ_FLT(box[1][0], 1.0f);
	T_EQ_FLT(box[1][1], 5.0f);
	T_EQ_FLT(box[1][2], 9.0f);

	rm_md5_md2_box(3, &v[0][0], scale, translate, box);
	T_EQ_FLT(box[0][0], -1.0f);
	T_EQ_FLT(box[1][0], 1.0f);
	T_EQ_FLT(box[0][1], -17.0f);
	T_EQ_FLT(box[1][1], 3.0f);
	T_EQ_FLT(box[0][2], 10.0f);
	T_EQ_FLT(box[1][2], 520.0f);
}

/* two meshes, 2^13 weights and triangles in all: 2^11 frames are the 2^24 the load takes on, and one more weight is not */
TEST(rm_md5_place_bound)
{
	md5_model_t m;
	int i;

	t_model(&m, 2, 2048, 1024);

	for (i = 0; i < 2048; i++)
	{
		m.meshes[0].verts[i].num_weights = 2;
		m.meshes[1].verts[i].num_weights = 1;
	}

	T_EQ_INT(rm_md5_place_ok(&m, 2048), 1);
	m.meshes[1].verts[2047].num_weights = 2;
	T_EQ_INT(rm_md5_place_ok(&m, 2048), 0);
	T_EQ_INT(rm_md5_place_ok(&m, 2047), 1);
	t_model_free(&m);
}

TEST(rm_md5_work_counted)
{
	md5_model_t m;

	/* three meshes of 4 vertices and 5 triangles, and two vertices' weights, the same ones named twice */
	t_model(&m, 3, 4, 5);
	T_EQ_INT(rm_md5_work(&m), 27);
	m.meshes[0].verts[1].num_weights = 3;
	m.meshes[2].verts[3].num_weights = 16;
	T_EQ_INT(rm_md5_work(&m), 46);
	t_model_free(&m);
}

TEST(rm_md5_index_list)
{
	md5_model_t m;
	unsigned short idx[16];
	float uv[8][2];

	t_model(&m, 2, 3, 2);
	m.meshes[1].tris[1][0] = 2;
	m.meshes[1].tris[1][1] = 0;
	m.meshes[1].tris[1][2] = 1;

	T_EQ_INT(rm_md5_indices(&m, idx, 12), 12);
	T_EQ_INT(idx[0], 0);
	T_EQ_INT(idx[1], 1);
	T_EQ_INT(idx[2], 2);
	T_EQ_INT(idx[6], 3);
	T_EQ_INT(idx[7], 4);
	T_EQ_INT(idx[8], 5);
	/* the second mesh's second triangle, after the first mesh's three vertices */
	T_EQ_INT(idx[9], 5);
	T_EQ_INT(idx[10], 3);
	T_EQ_INT(idx[11], 4);
	T_EQ_INT(rm_md5_indices(&m, idx, 11), -1);

	T_EQ_INT(rm_md5_uvs(&m, uv, 6), 6);
	T_EQ_FLT(uv[0][0], 0.0f);
	T_EQ_FLT(uv[2][0], 0.02f);
	T_EQ_FLT(uv[3][0], 1.0f);
	T_EQ_FLT(uv[5][1], 0.5f);
	T_EQ_INT(rm_md5_uvs(&m, uv, 5), -1);
	t_model_free(&m);
}

/* Two joints: 0 at the origin, 1 wherever a test puts it. Meshes over weights w, one weight a vertex: vertex k of
 * mesh i has weight vw[i][k]. Every array is the caller's. */
#define T_SEAM_VERTS 12

typedef struct
{
	md5_joint_t joints[2];
	md5_pose_t pose[2];
	md5_mesh_t meshes[2];
	md5_vert_t verts[2][T_SEAM_VERTS];
	md5_model_t model;
	float pos[2 * T_SEAM_VERTS * 3], own[2 * T_SEAM_VERTS * 3], nrm[2 * T_SEAM_VERTS * 3];
	unsigned short same[2 * T_SEAM_VERTS], idx[64];
	float sum[2 * T_SEAM_VERTS][4];
	long nv, points, sides;
} t_seam_t;

static void
t_seam_mesh(t_seam_t *s, int i, md5_weight_t *w, int nw, const int *vw, int nv, int (*tris)[3], int nt)
{
	md5_mesh_t *m = &s->meshes[i];
	int k;

	for (k = 0; k < nv; k++)
	{
		s->verts[i][k].st[0] = k / 10.0f;
		s->verts[i][k].start_weight = vw[k];
		s->verts[i][k].num_weights = 1;
	}

	m->num_verts = nv;
	m->verts = s->verts[i];
	m->num_weights = nw;
	m->weights = w;
	m->num_tris = nt;
	m->tris = tris;
	s->model.num_meshes = i + 1;
}

static void
t_seam_start(t_seam_t *s)
{
	memset(s, 0, sizeof(*s));
	s->model.num_joints = 2;
	s->model.joints = s->joints;
	s->model.meshes = s->meshes;
	s->pose[0].orient[3] = s->pose[1].orient[3] = 1.0f;
	s->pose[0].scale = s->pose[1].scale = 1.0f;
}

/* joint 0 turned about a skew axis and moved, so that sums which cancel on paper leave a rounding error */
static void
t_seam_turn(t_seam_t *s)
{
	s->pose[0].orient[0] = 0.6f * sinf(0.3f);
	s->pose[0].orient[1] = 0.8f * sinf(0.3f);
	s->pose[0].orient[3] = cosf(0.3f);
	s->pose[0].pos[0] = 13.37f;
}

/* the model loaded and skinned as rm_md5.c does it, in the one pose: own holds MD5_SkinMesh's normals, nrm the
 * points'. The scratch comes in dirty, as one draw leaves it to the next. */
static void
t_seam_run(t_seam_t *s)
{
	long ni;
	int i;

	s->nv = 0;

	for (i = 0; i < s->model.num_meshes; i++)
	{
		T_REQUIRE(MD5_SkinMesh(&s->model, i, s->pose, 2, s->pos + 3 * s->nv, s->own + 3 * s->nv, T_SEAM_VERTS,
				NULL) == MD5_OK);
		s->nv += s->meshes[i].num_verts;
	}

	ni = rm_md5_indices(&s->model, s->idx, 64);
	T_REQUIRE(ni > 0);
	s->points = rm_md5_points(&s->model, s->same, 2 * T_SEAM_VERTS);
	s->sides = rm_md5_sides(s->nv, s->own, s->idx, ni, s->same);
	memcpy(s->nrm, s->own, sizeof(s->nrm));
	memset(s->sum, 0x41, sizeof(s->sum));
	rm_md5_point_normals(s->nv, s->pos, s->idx, ni, s->same, s->sum, s->nrm);
}

/* how far apart the shell (four units out) puts vertices a and b, which are at one place */
static double
t_seam_gap(const t_seam_t *s, int a, int b)
{
	const float move[3] = { 0, 0, 0 }, front[3] = { 1, 1, 1 };
	float out[2 * T_SEAM_VERTS][4];
	double d = 0;
	int k;

	rm_md5_lerp(s->nv, s->pos, s->pos, s->nrm, 1, move, front, move, out);

	for (k = 0; k < 3; k++)
	{
		d += (out[a][k] - out[b][k]) * (double)(out[a][k] - out[b][k]);
	}

	return sqrt(d);
}

/* vertex v's normal is the unit vector along (x, y, z) */
static int
t_seam_is(const float *nrm, int v, double x, double y, double z)
{
	const double l = sqrt(x * x + y * y + z * z);

	return (fabs(nrm[3 * v] - x / l) < 1e-6) && (fabs(nrm[3 * v + 1] - y / l) < 1e-6) &&
		   (fabs(nrm[3 * v + 2] - z / l) < 1e-6);
}

/* the corner points of a box: 0 to 2 the top's, 3 below 1 */
static md5_weight_t t_box[] = {
	{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 0 } }
};

TEST(rm_md5_seam_one_normal)
{
	/* the top (up) and the side (along x) meet at a 90 degree edge, whose two points a texture seam splits: vertices
	 * 1 and 4, 2 and 5 */
	const int vw[] = { 0, 1, 2, 3, 1, 2 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_box, 4, vw, 6, tris, 2);
	t_seam_run(&s);

	T_CHECK(t_seam_is(s.own, 1, 0, 0, 1));
	T_CHECK(t_seam_is(s.own, 4, 1, 0, 0));
	T_EQ_INT(s.points, 2);
	T_EQ_INT(s.same[0], 0);
	T_EQ_INT(s.same[1], 1);
	T_EQ_INT(s.same[3], 3);
	T_EQ_INT(s.same[4], 1);
	T_EQ_INT(s.same[5], 2);
	T_CHECK(t_seam_is(s.nrm, 1, 1, 0, 1));
	T_CHECK(memcmp(&s.nrm[3 * 1], &s.nrm[3 * 4], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[3 * 2], &s.nrm[3 * 5], 3 * sizeof(float)) == 0);
	T_EQ_FLT(t_seam_gap(&s, 1, 4), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 2, 5), 0.0f);

	/* the vertices of no seam keep theirs to the bit */
	T_CHECK(memcmp(&s.nrm[0], &s.own[0], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[3 * 3], &s.own[3 * 3], 3 * sizeof(float)) == 0);

	/* too little room */
	T_EQ_INT(rm_md5_points(&s.model, s.same, 5), -1);
}

TEST(rm_md5_seam_area_weights)
{
	/* the side's triangle three times the top's area: the sum leans to it as one mesh's would */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, -20 } }
	};
	const int vw[] = { 0, 1, 2, 3, 1, 2 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 6, tris, 2);
	t_seam_run(&s);
	T_CHECK(t_seam_is(s.nrm, 1, 3, 0, 1));
	T_CHECK(t_seam_is(s.nrm, 4, 3, 0, 1));
}

TEST(rm_md5_seam_three_copies)
{
	/* the corner of a box, one vertex a face: up, along x, and against y */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 0 } }
	};
	const int vw[] = { 1, 0, 2, 1, 2, 3, 1, 3 };
	int tris[][3] = { { 1, 2, 0 }, { 3, 4, 5 }, { 1, 6, 7 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 8, tris, 3);
	t_seam_run(&s);
	T_EQ_INT(s.points, 3);
	T_EQ_INT(s.same[3], 0);
	T_EQ_INT(s.same[6], 0);
	T_CHECK(t_seam_is(s.nrm, 0, 1, -1, 1));
	T_CHECK(memcmp(&s.nrm[0], &s.nrm[3 * 3], 3 * sizeof(float)) == 0);
	T_CHECK(memcmp(&s.nrm[0], &s.nrm[3 * 6], 3 * sizeof(float)) == 0);
	T_EQ_FLT(t_seam_gap(&s, 0, 3), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 3, 6), 0.0f);
}

TEST(rm_md5_seam_other_weights)
{
	/* vertices 4 and 5 hang on joint 1, so they meet 1 and 2 only while it is at the origin: other points */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 10 } }, { 0, 1, { 10, 0, 10 } }, { 0, 1, { 10, 10, 10 } }, { 1, 1, { 10, 0, 0 } },
		{ 1, 1, { 10, 0, 10 } }, { 1, 1, { 10, 10, 10 } }
	};
	const int vw[] = { 0, 1, 2, 3, 4, 5 };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };
	t_seam_t s;
	int f, v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 6, vw, 6, tris, 2);

	for (f = 0; f < 2; f++)
	{
		s.pose[1].pos[0] = 25.0f * f;
		t_seam_run(&s);
		T_EQ_INT(s.points, 0);

		for (v = 0; v < 6; v++)
		{
			T_EQ_INT(s.same[v], v);
		}

		T_CHECK(memcmp(s.nrm, s.own, 6 * 3 * sizeof(float)) == 0);
		T_EQ_FLT(s.pos[3 * 4] - s.pos[3 * 1], 25.0f * f);
	}

	/* each field of a weight, and the count, tells two points apart; the sign of a zero does not */
	{
		md5_weight_t two[] = { { 0, 1, { 0, 5, 5 } }, { 0, 1, { 0, 5, 5 } } };
		const int one[] = { 0, 1, 1 };
		int tri[][3] = { { 0, 1, 2 } };
		const md5_weight_t w0 = two[0];
		unsigned short same[3];

		t_seam_start(&s);
		t_seam_mesh(&s, 0, two, 2, one, 3, tri, 1);
		T_EQ_INT(rm_md5_points(&s.model, same, 3), 1);
		T_EQ_INT(same[1], 0);
		T_EQ_INT(same[2], 0);
		two[1].pos[0] = -0.0f;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 0);
		two[1].joint = 1;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);
		T_EQ_INT(same[2], 1);
		two[1] = w0;
		two[1].bias = 0.5f;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);

		for (v = 0; v < 3; v++)
		{
			two[1] = w0;
			two[1].pos[v] += 0.001f;
			rm_md5_points(&s.model, same, 3);
			T_EQ_INT(same[1], 1);
		}

		two[1] = w0;
		s.verts[0][0].num_weights = 2;
		rm_md5_points(&s.model, same, 3);
		T_EQ_INT(same[1], 1);
	}
}

TEST(rm_md5_seam_second_weight)
{
	/* two weights a vertex: the first ones equal, the second ones apart on the last axis */
	md5_weight_t w[] = {
		{ 0, 0.5f, { 1, 2, 3 } }, { 1, 0.5f, { 4, 5, 6 } }, { 0, 0.5f, { 1, 2, 3 } }, { 1, 0.5f, { 4, 5, 7 } }
	};
	const int vw[] = { 0, 2, 2 };
	int tri[][3] = { { 0, 1, 2 } };
	unsigned short same[3];
	t_seam_t s;
	int v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 3, tri, 1);

	for (v = 0; v < 3; v++)
	{
		s.verts[0][v].num_weights = 2;
	}

	T_EQ_INT(rm_md5_points(&s.model, same, 3), 1);
	T_EQ_INT(same[1], 1);
	T_EQ_INT(same[2], 1);
	w[3] = w[1];
	T_EQ_INT(rm_md5_points(&s.model, same, 3), 1);
	T_EQ_INT(same[1], 0);
	T_EQ_INT(same[2], 0);
}

TEST(rm_md5_seam_across_meshes)
{
	/* the same edge with the side in a mesh of its own, which has its own weights */
	md5_weight_t side[] = { { 0, 1, { 10, 0, 0 } }, { 0, 1, { 10, 10, 10 } }, { 0, 1, { 10, 0, 10 } } };
	const int top_vw[] = { 0, 1, 2 }, side_vw[] = { 0, 1, 2 };
	int top[][3] = { { 0, 2, 1 } }, sides[][3] = { { 2, 1, 0 } };
	t_seam_t s;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_box, 4, top_vw, 3, top, 1);
	t_seam_mesh(&s, 1, side, 3, side_vw, 3, sides, 1);
	t_seam_run(&s);
	T_EQ_INT(s.points, 2);
	T_EQ_INT(s.same[3], 3);
	T_EQ_INT(s.same[4], 2);
	T_EQ_INT(s.same[5], 1);
	T_CHECK(t_seam_is(s.nrm, 1, 1, 0, 1));
	T_EQ_FLT(t_seam_gap(&s, 1, 5), 0.0f);
	T_EQ_FLT(t_seam_gap(&s, 2, 4), 0.0f);
}

/* the corners of a square (0 to 3), and a point below and one above its edge from 0 to 1 */
static md5_weight_t t_square[] = {
	{ 0, 1, { 0, 0, 0 } }, { 0, 1, { 10, 0, 0 } }, { 0, 1, { 10, 10, 0 } }, { 0, 1, { 0, 10, 0 } },
	{ 0, 1, { 5, 0, -10 } }, { 0, 1, { 5, 0, 10 } }
};

/* each vertex of a flat sheet drawn from both sides keeps the normal of its own side, at rest and turned: the corners
 * of no triangle oppose. face[v] is the face vertex v is of: the upper side, the lower side or a wall against y. */
enum { T_UP, T_DOWN, T_WALL };

static void
t_seam_sides(int (*tris)[3], int nt, const int *vw, const int *face, int nv)
{
	static const float dir[3][3] = { { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 } };
	t_seam_t s;
	int f, t, k, v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, t_square, 6, vw, nv, tris, nt);

	for (f = 0; f < 2; f++)
	{
		t_seam_run(&s);

		for (v = 0; v < nv; v++)
		{
			for (k = 0; k < v; k++)
			{
				/* one point a face: the two sides apart, the copies of one face together */
				T_EQ_INT(s.same[v] == s.same[k], (vw[v] == vw[k]) && (face[v] == face[k]));
			}

			T_CHECK(t_seam_is(s.nrm, v, s.own[3 * v], s.own[3 * v + 1], s.own[3 * v + 2]));
			T_CHECK(f || t_seam_is(s.nrm, v, dir[face[v]][0], dir[face[v]][1], dir[face[v]][2]));
		}

		for (t = 0; t < nt; t++)
		{
			for (k = 0; k < 3; k++)
			{
				const float *a = &s.nrm[3 * tris[t][k]], *b = &s.nrm[3 * tris[t][(k + 1) % 3]];

				T_CHECK(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] > 0.999f);
			}
		}

		t_seam_turn(&s);
	}
}

TEST(rm_md5_seam_two_sides)
{
	/* the upper side's vertices first, then the lower side's */
	const int vw[] = { 0, 1, 2, 0, 1, 2 }, face[] = { T_UP, T_UP, T_UP, T_DOWN, T_DOWN, T_DOWN };
	int tris[][3] = { { 0, 2, 1 }, { 4, 5, 3 } };

	t_seam_sides(tris, 2, vw, face, 6);
}

TEST(rm_md5_seam_two_sides_interleaved)
{
	/* a point's first vertex is now on one side, now on the other */
	const int vw[] = { 0, 1, 2, 0, 1, 2 }, face[] = { T_UP, T_DOWN, T_UP, T_DOWN, T_UP, T_DOWN };
	int tris[][3] = { { 0, 2, 4 }, { 1, 5, 3 } };

	t_seam_sides(tris, 2, vw, face, 6);
}

TEST(rm_md5_seam_two_sides_other_diagonal)
{
	/* the upper side cut from 0 to 2, the lower one from 1 to 3: at no point do the areas cancel */
	const int vw[] = { 0, 1, 2, 3, 0, 1, 2, 3 };
	const int face[] = { T_UP, T_UP, T_UP, T_UP, T_DOWN, T_DOWN, T_DOWN, T_DOWN };
	int tris[][3] = { { 0, 2, 1 }, { 0, 3, 2 }, { 4, 5, 7 }, { 5, 6, 7 } };

	t_seam_sides(tris, 4, vw, face, 8);
}

TEST(rm_md5_seam_two_sides_and_a_seam)
{
	/* the same with a texture seam along the upper side's cut: its copies stay one point, and only together do they
	 * reach what the lower side's one triangle at 0 and at 2 reaches */
	const int vw[] = { 0, 1, 2, 0, 2, 3, 0, 1, 2, 3 };
	const int face[] = { T_UP, T_UP, T_UP, T_UP, T_UP, T_UP, T_DOWN, T_DOWN, T_DOWN, T_DOWN };
	int tris[][3] = { { 0, 2, 1 }, { 3, 5, 4 }, { 6, 7, 9 }, { 7, 8, 9 } };

	t_seam_sides(tris, 4, vw, face, 10);
}

TEST(rm_md5_seam_two_sides_at_a_wall)
{
	/* the sheet stands on a wall whose own texture seam runs under it: the wall's copies come first, and stay one point
	 * with the wall's normal, and neither side of the sheet joins them */
	const int vw[] = { 0, 1, 4, 0, 1, 5, 0, 1, 2, 0, 1, 2 };
	const int face[] = { T_WALL, T_WALL, T_WALL, T_WALL, T_WALL, T_WALL, T_UP, T_UP, T_UP, T_DOWN, T_DOWN, T_DOWN };
	int tris[][3] = { { 0, 1, 2 }, { 3, 5, 4 }, { 6, 8, 7 }, { 10, 11, 9 } };

	t_seam_sides(tris, 4, vw, face, 12);
}

/* n triangles over the same three points, turn about facing up and facing down but for deg degrees; 65 at most */
static long
t_seam_stack(int n, double deg, unsigned short *same)
{
	static float nrm[3 * 65 * 3];
	static unsigned short idx[3 * 65];
	const double a = deg * 3.14159265358979 / 180.0;
	int v;

	for (v = 0; v < 3 * n; v++)
	{
		const int down = (v / 3) & 1;

		nrm[3 * v] = down ? (float)sin(a) : 0.0f;
		nrm[3 * v + 1] = 0.0f;
		nrm[3 * v + 2] = down ? -(float)cos(a) : 1.0f;
		idx[v] = (unsigned short)v;
		same[v] = (unsigned short)(v % 3);
	}

	return rm_md5_sides(3 * n, nrm, idx, 3 * n, same);
}

TEST(rm_md5_sides_bounds)
{
	unsigned short same[3 * 65];
	int v;

	/* a sheet's sides are opposite within 2.6 degrees: 1 degree parts them, 10 do not */
	T_EQ_INT(t_seam_stack(2, 1, same), 3);
	T_EQ_INT(same[3], 3);
	T_EQ_INT(t_seam_stack(2, 10, same), 0);
	T_EQ_INT(same[3], 0);

	/* a point of 64 vertices is parted and one of 65 is left whole, so a file cannot make the look slow */
	T_EQ_INT(t_seam_stack(64, 0, same), 3);

	for (v = 0; v < 3 * 64; v++)
	{
		T_EQ_INT(same[v], v % 6);
	}

	T_EQ_INT(t_seam_stack(65, 0, same), 0);

	for (v = 0; v < 3 * 65; v++)
	{
		T_EQ_INT(same[v], v % 3);
	}
}

TEST(rm_md5_seam_no_sheet)
{
	/* two faces side by side along an edge, one up and one down: no sheet's two sides, so the seam stays closed. The
	 * sum cancels, and both copies take the first one's own normal, turned too, when the sum is a rounding error */
	md5_weight_t w[] = {
		{ 0, 1, { 0, 0, 0 } }, { 0, 1, { 10, 0, 0 } }, { 0, 1, { 1, 10, 0 } }, { 0, 1, { 3, -10, 0 } }
	};
	const int vw[] = { 0, 1, 2, 0, 1, 3 };
	int tris[][3] = { { 0, 2, 1 }, { 3, 5, 4 } };
	t_seam_t s;
	int f, v;

	t_seam_start(&s);
	t_seam_mesh(&s, 0, w, 4, vw, 6, tris, 2);

	for (f = 0; f < 2; f++)
	{
		t_seam_run(&s);
		T_EQ_INT(s.points, 2);
		T_EQ_INT(s.sides, 0);

		for (v = 0; v < 2; v++)
		{
			T_CHECK(t_seam_is(s.own, v + 3, -s.own[3 * v], -s.own[3 * v + 1], -s.own[3 * v + 2]));
			T_EQ_INT(s.same[v + 3], v);
			T_CHECK(memcmp(&s.nrm[3 * v], &s.own[3 * v], 3 * sizeof(float)) == 0);
			T_EQ_FLT(t_seam_gap(&s, v, v + 3), 0.0f);
		}

		t_seam_turn(&s);
	}
}

/* anorms.h itself, beside the copy rm_md5_anorm searches */
static const float t_anorms[][3] = {
#include "../../src/client/refresh/constants/anorms.h"
};

TEST(rm_md5_nearest_normal_table)
{
	int i;

	T_EQ_INT(sizeof(t_anorms) / sizeof(t_anorms[0]), 162);

	/* every entry is its own nearest, at any length */
	for (i = 0; i < 162; i++)
	{
		const float n[3] = { 3 * t_anorms[i][0], 3 * t_anorms[i][1], 3 * t_anorms[i][2] };

		T_EQ_INT(rm_md5_anorm(t_anorms[i]), i);
		T_EQ_INT(rm_md5_anorm(n), i);
	}
}

TEST(rm_md5_nearest_normal)
{
	/* anorms.h: 0 is (-0.525731, 0, 0.850651), 5 is (0, 0, 1), 52 is (1, 0, 0), 162 entries */
	const float up[3] = { 0, 0, 1 }, x[3] = { 1, 0, 0 }, near0[3] = { -0.5f, 0.01f, 0.86f };
	const float zero[3] = { 0, 0, 0 }, inf[3] = { INFINITY, 0, 0 }, nan3[3] = { NAN, 0, 0 };
	const float scaled[3] = { 0, 0, 1000 };

	T_EQ_INT(rm_md5_anorm(up), 5);
	T_EQ_INT(rm_md5_anorm(scaled), 5);
	T_EQ_INT(rm_md5_anorm(x), 52);
	T_EQ_INT(rm_md5_anorm(near0), 0);
	T_EQ_INT(rm_md5_anorm(zero), 0);
	T_EQ_INT(rm_md5_anorm(inf), 0);
	T_EQ_INT(rm_md5_anorm(nan3), 0);
}

TEST(rm_md5_lerp_frames)
{
	/* two vertices; move (1, 2, 3), the front weight 0.75, the back weight 0.25 */
	const float cur[6] = { 4, 8, 12, 0, 0, 0 }, old[6] = { 8, 4, 0, 1, 1, 1 }, curn[6] = { 0, 0, 1, 1, 0, 0 };
	const float move[3] = { 1, 2, 3 }, frontv[3] = { 0.75f, 0.75f, 0.75f }, backv[3] = { 0.25f, 0.25f, 0.25f };
	float out[2][4], n[3];
	const float a[3] = { 1, 0, 0 }, b[3] = { 0, 1, 0 }, c[3] = { -1, 0, 0 };

	rm_md5_lerp(2, cur, old, curn, 0, move, frontv, backv, out);
	T_EQ_FLT(out[0][0], 1 + 2 + 3);
	T_EQ_FLT(out[0][1], 2 + 1 + 6);
	T_EQ_FLT(out[0][2], 3 + 0 + 9);
	T_EQ_FLT(out[1][0], 1.25f);
	T_EQ_FLT(out[1][2], 3.25f);

	/* a shell: four units out along the current frame's normal */
	rm_md5_lerp(2, cur, old, curn, 1, move, frontv, backv, out);
	T_EQ_FLT(out[0][2], 3 + 0 + 9 + 4);
	T_EQ_FLT(out[1][0], 1.25f + 4);
	T_EQ_FLT(out[1][1], 2.25f);

	/* each axis has its own weights (an MD2's come with its frames' scales) */
	{
		const float m[3] = { 10, 20, 30 }, fv[3] = { 1, 2, 3 }, bv[3] = { 5, 7, 11 };
		const float c1[3] = { 2, 3, 4 }, o1[3] = { 1, 10, 100 };

		rm_md5_lerp(1, c1, o1, curn, 0, m, fv, bv, out);
		T_EQ_FLT(out[0][0], 10 + 5 + 2);
		T_EQ_FLT(out[0][1], 20 + 70 + 6);
		T_EQ_FLT(out[0][2], 30 + 1100 + 12);
	}

	/* the normals: halfway is unit length, opposite ones keep the current one */
	rm_md5_normal_lerp(a, b, 0.5f, n);
	T_CHECK(fabs(n[0] - 1 / sqrt(2)) < 1e-6);
	T_CHECK(fabs(n[1] - 1 / sqrt(2)) < 1e-6);
	T_EQ_FLT(n[2], 0.0f);
	rm_md5_normal_lerp(a, c, 0.5f, n);
	T_EQ_FLT(n[0], 1.0f);
	rm_md5_normal_lerp(a, b, 0.0f, n);
	T_EQ_FLT(n[0], 1.0f);
	T_EQ_FLT(n[1], 0.0f);
}
