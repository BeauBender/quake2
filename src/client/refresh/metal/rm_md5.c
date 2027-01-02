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
 * The re-release's MD5 models in ref_metal (TASK270, slice 1; plan
 * docs/plans/high-resolution.md, P3; docs/runbook/TASK270.md). With
 * r_md5 1, read when a model loads, an MD2 "<dir>/<base>.md2" carries
 * "<dir>/md5/<base>.md5mesh" and ".md5anim" beside it, read through the
 * engine's filesystem and parsed by files/md5.c, when both parse, pair,
 * have at least the MD2's frames and fit one alias draw, and the md5
 * directory holds an image for the MD2's first skin. The re-release's own
 * MD5 is taken for the original game's MD2 with the original game's skins
 * alone, told by their bytes, and so not for a mod's or a player's of the
 * same name (FIX575, FIX577). Otherwise
 * the model draws its MD2, with one console line saying why. The MD2 stays loaded
 * either way: its frames give the cull box, the place of each pose and the
 * frame count, so the server's frame numbers mean the same. An
 * ".md5scale" beside them, when there is one, sizes the joints it names.
 * With r_md5_round 1 (TASK438, a trial) the game's own infantry is loaded
 * with a round head and round forearms: more vertices and triangles, made
 * of each skinned frame by rm_md5round.c, for every reader alike.
 *
 * R_DrawAliasModel (rm_mesh.c) asks RM_MD5_Emit for the draw's vertices
 * and indices in place of rm_alias_emit's: both frames skinned on the
 * CPU, once for every reader of the view (rm_md5cache.c), lerped as gl1 lerps an MD2's, lit with gl1's shade dots at the
 * light normal nearest to the skinned normal. The rest of the draw (the
 * light, the matrix, the shells, the shadow, the G-buffer's motion) is
 * the MD2's. The ray-traced scene (rm_rtscene.c) takes the same positions
 * from RM_MD5_Scene, so a ray that starts on the drawn surface starts on
 * the traced one.
 *
 * =======================================================================
 */

#include "header/rm_md5draw.h"
#include "header/rm_md5.h"
#include "header/rm_md5cache.h"

cvar_t *r_md5;
cvar_t *r_md5_glow;
cvar_t *r_md5_round;

struct rm_md5_s
{
	md5_model_t model;
	md5_anim_t anim;
	md5_scale_t scale;      /* no table (NULL) for a model without an md5scale */
	int num_at;
	rm_md5_at_t *at;        /* num_at, the MD2's frames: what stands for each, and where */
	long nverts, nindices;
	unsigned long work;     /* of skinning one frame (rm_md5_work) */
	unsigned short *idx;    /* nindices: the meshes' triangles, after rm_md5_indices */
	float (*uv)[2];         /* nverts */
	unsigned short *same;   /* nverts: the first vertex of each one's point (rm_md5_points) */
	long nfile;             /* the file's vertices: nverts, but for a round shape (TASK438), whose idx, uv and same these are */
	rm_md5_round_t round;
	unsigned short *fidx, *fsame;   /* of a round shape: the file's own triangles and points, for a frame that folds a part */
	long nfidx;
	int num_skins;
	char skinnames[MAX_MD2SKINS][MAX_QPATH];   /* "" where the md5 directory has no image */
	image_t *skins[MAX_MD2SKINS];
	char glownames[MAX_MD2SKINS][MAX_QPATH];   /* TASK424: each skin's glow picture, "" where there is none to draw */
	image_t *glows[MAX_MD2SKINS];
	int glows_asked;        /* the glow pictures were looked for (RM_MD5_LoadGlows) */
	int drawn;              /* the line of its first draw was printed (RM_MD5_Drawn) */
};

static int s_toldscale;         /* the line on an import without the md5scales was printed */

static int s_toldroom;          /* this map's line on a ring without room was printed (RM_MD5_NoRoom) */

/*
 * The skinned frames, positions then normals, shared by every draw of a
 * view and by the ray-traced scene, and kept for the views after it; and
 * the entities of this view
 */
static rm_md5_cache_t s_cache;
static const entity_t *s_ents;
static int s_num_ents;
static unsigned long s_traced, s_traced_md2;   /* the scene's entities with an MD5, for the metal_stats line */

/*
 * What each entity of the view is drawn from, decided once, when the scene
 * or the raster first asks, and the frame ring's bytes its draws hold until
 * they are made: the model's, its shadow's (FIX357)
 */
typedef enum { RM_MD5_UNASKED = 0, RM_MD5_YES, RM_MD5_NO } rm_md5_choice_t;
static rm_md5_choice_t s_choice[RM_MAX_ENTITIES];
static size_t s_held[RM_MAX_ENTITIES][2];
static unsigned long s_noroom;                  /* entities drawn from their MD2 for want of ring room, for that line */

/* one draw: its lerped positions, its frames' normals in the cache, and the matched entity's positions */
static float s_lerp[RM_ALIAS_MAX_VERTS][4], s_plerp[RM_ALIAS_MAX_VERTS][4];
static const float *s_curn, *s_oldn;

static float s_sum[RM_ALIAS_MAX_VERTS][4];      /* rm_md5_point_normals' scratch */
static float s_skin[2][3 * RM_ALIAS_MAX_VERTS]; /* a frame of the file's vertices, which a round shape is made of */
static unsigned short s_pt[RM_ALIAS_MAX_VERTS]; /* a load's points, before a sheet's sides part (rm_md5_sides) */
static unsigned char s_fold[RM_ALIAS_MAX_VERTS]; /* a round frame's vertices that the frame folds away */
static md5_pose_t s_joints[MD5_MAX_JOINTS];

_Static_assert(RM_ALIAS_MAX_VERTS <= 65535, "a 16-bit index reaches every vertex of one alias draw");

void
RM_MD5_Free(struct rm_md5_s *md5)
{
	if (!md5)
	{
		return;
	}

	rm_md5c_drop(&s_cache, md5);
	MD5_FreeModel(&md5->model);
	MD5_FreeAnim(&md5->anim);
	MD5_FreeScale(&md5->scale);
	free(md5->at);

	if (!md5->round.nverts)
	{
		free(md5->idx);
		free(md5->uv);
		free(md5->same);
	}

	free(md5->fidx);
	free(md5->fsame);

	rm_md5_round_free(&md5->round);
	free(md5);
}

/* the images of the names it has, which keeps them over a registration's sweep */
static void
RM_MD5_FindImages(struct rm_md5_s *md5)
{
	int i;

	for (i = 0; i < md5->num_skins; i++)
	{
		md5->skins[i] = md5->skinnames[i][0] ? R_FindImage(md5->skinnames[i], it_skin) : NULL;
		md5->glows[i] = (md5->skins[i] && md5->glownames[i][0]) ? R_FindImage(md5->glownames[i], it_skin) : NULL;
	}
}

static int RM_MD5_HasFile(const char *name);
static size_t RM_MD5_Bytes(const struct rm_md5_s *md5, int shadow);

/*
 * TASK424: the glow picture of each skin that has an image, looked for once,
 * the first time that the model is loaded or registered with r_md5_glow above
 * 0: "measure speed" loads models with it at 0 and then gives the player's
 * value back. One that is missing, did not load or is not the size of its
 * skin's image is not drawn, and one line says so; its image, when it loaded,
 * is left to the registration's sweep.
 */
static void
RM_MD5_LoadGlows(const model_t *mod, struct rm_md5_s *md5)
{
	int i;

	if (md5->glows_asked || !r_md5_glow || !(r_md5_glow->value > 0))
	{
		return;
	}

	md5->glows_asked = 1;

	for (i = 0; i < md5->num_skins; i++)
	{
		const image_t *skin = md5->skins[i];
		const image_t *glow = NULL;
		rm_glow_why_t why;
		int has;

		if (!skin)
		{
			continue;
		}

		has = rm_md5_glow_file(md5->skinnames[i], RM_MD5_HasFile, md5->glownames[i], sizeof(md5->glownames[i]));

		if (has)
		{
			glow = R_FindImage(md5->glownames[i], it_skin);
		}

		why = rm_md5_glow_why(has, glow && (glow->texnum > 0), glow ? glow->width : 0, glow ? glow->height : 0,
				skin->width, skin->height);

		if (why != RM_GLOW_OK)
		{
			R_Printf(PRINT_REPORT, "r_md5: %s: skin %s: no glow: %s\n", mod->name, md5->skinnames[i],
					rm_md5_glow_why_text(why));
			md5->glownames[i][0] = '\0';
			glow = NULL;
		}

		md5->glows[i] = (image_t *)glow;
	}
}

void
RM_MD5_Register(const model_t *mod)
{
	RM_MD5_FindImages(mod->md5);
	RM_MD5_LoadGlows(mod, mod->md5);
}

const image_t *
RM_MD5_Glow(const struct rm_md5_s *md5, const image_t *skin)
{
	int i;

	for (i = 0; skin && (i < md5->num_skins); i++)
	{
		if (md5->skins[i] == skin)
		{
			return (md5->glows[i] && (md5->glows[i]->texnum > 0)) ? md5->glows[i] : NULL;
		}
	}

	return NULL;
}

size_t
RM_MD5_GlowBytes(const struct rm_md5_s *md5)
{
	return RM_MD5_Bytes(md5, 1);
}

int
RM_MD5_HasGlow(const struct rm_md5_s *md5)
{
	int i;

	for (i = 0; i < md5->num_skins; i++)
	{
		if (md5->glows[i])
		{
			return 1;
		}
	}

	return 0;
}

static const image_t *
RM_MD5_Skin(const struct rm_md5_s *md5, int si)
{
	const image_t *skin = ((si >= 0) && (si < md5->num_skins)) ? md5->skins[si] : NULL;

	/* a skin the md5 directory lacks takes the first one: the MD2's would not fit the MD5's coordinates */
	return skin ? skin : md5->skins[0];
}

/* whether the filesystem has a file of this name with something in it */
static int
RM_MD5_HasFile(const char *name)
{
	return ri.FS_LoadFile(name, NULL) > 0;
}

/* the line of a model that draws its MD2, and the MD5 it had freed */
static void
RM_MD5_Fallback(model_t *mod, rm_md5_why_t why, const md5_error_t *err, const char *file)
{
	if (err && (why == RM_MD5_PARSE))
	{
		R_Printf(PRINT_REPORT, "r_md5: %s: drawn as MD2: %s: %s: %s (line %d)\n", mod->name, rm_md5_why_text(why),
				file, err->reason, err->line);
	}
	else if (file)
	{
		R_Printf(PRINT_REPORT, "r_md5: %s: drawn as MD2: %s: %s\n", mod->name, rm_md5_why_text(why), file);
	}
	else
	{
		R_Printf(PRINT_REPORT, "r_md5: %s: drawn as MD2: %s\n", mod->name, rm_md5_why_text(why));
	}

	RM_MD5_Free(mod->md5);
	mod->md5 = NULL;
}

/* a file of the md5 directory through the engine's filesystem, *len bytes; NULL with *why (none: no such file) */
static char *
RM_MD5_File(const char *name, rm_md5_why_t none, int *len, rm_md5_why_t *why)
{
	void *buf = NULL;

	/* the size alone first: a file too large is not read */
	*len = ri.FS_LoadFile(name, NULL);

	if ((*why = rm_md5_file_why(*len, none)) != RM_MD5_OK)
	{
		return NULL;
	}

	*len = ri.FS_LoadFile(name, &buf);

	if ((*why = rm_md5_file_why(buf ? *len : -1, none)) != RM_MD5_OK)
	{
		if (buf)
		{
			ri.FS_FreeFile(buf);
		}

		return NULL;
	}

	return buf;
}

/* whether an image file is the original game's or the re-release's (0) or somebody's own (1); -1: no such file */
static int
RM_MD5_OwnImage(const char *name)
{
	void *buf = NULL;
	const int len = ri.FS_LoadFile(name, &buf);
	int own;

	if (!buf)
	{
		return -1;
	}

	own = !rm_md5_listed(rm_md5_images, name, len, rm_md5_sum(RM_MD5_SUM, buf, len));
	ri.FS_FreeFile(buf);
	return own;
}

/*
 * Whether the image skin, an MD2's or an MD5's, is drawn with somebody's
 * own paint (FIX577): the file itself, or one that r_retexturing takes in
 * its place, in LoadHiColorImage's order. A .png there says nothing:
 * upscale_textures writes the player's copies of the game's own skins so.
 */
static int
RM_MD5_OwnPaint(const char *skin)
{
	const char *dot = strrchr(skin, '.');
	const int stem = dot ? (int)(dot - skin) : (int)strlen(skin);
	char name[MAX_QPATH + 4];
	int own;

	if (RM_MD5_OwnImage(skin) > 0)
	{
		return 1;
	}

	if (!r_retexturing->value)
	{
		return 0;
	}

	snprintf(name, sizeof(name), "%.*s.tga", stem, skin);

	if ((own = RM_MD5_OwnImage(name)) >= 0)
	{
		return own;
	}

	snprintf(name, sizeof(name), "%.*s.png", stem, skin);

	if (RM_MD5_HasFile(name))
	{
		return 0;
	}

	snprintf(name, sizeof(name), "%.*s.jpg", stem, skin);
	return RM_MD5_HasFile(name);
}

/* the positions and MD5_SkinMesh's normals of every mesh at s_joints, one after another */
static md5_status_t
RM_MD5_SkinJoints(const struct rm_md5_s *md5, float *pos, float *nrm, md5_error_t *err)
{
	long first = 0;
	int i;

	for (i = 0; i < md5->model.num_meshes; i++)
	{
		const md5_status_t st = MD5_SkinMesh(&md5->model, i, s_joints, md5->model.num_joints, pos + 3 * first,
				nrm + 3 * first, (int)(RM_ALIAS_MAX_VERTS - first), err);

		if (st != MD5_OK)
		{
			return st;
		}

		first += md5->model.meshes[i].num_verts;
	}

	return MD5_OK;
}

/*
 * The joints of MD2 frame frame into s_joints, for everything that draws
 * the model: the animation frame that stands for it, sized by the model's
 * md5scale and moved to the MD2's place. MD5_ERR_ARG for a frame the MD2
 * does not have.
 */
static md5_status_t
RM_MD5_Joints(const struct rm_md5_s *md5, int frame, md5_error_t *err)
{
	const rm_md5_at_t *at;
	md5_status_t st;
	int i;

	if ((frame < 0) || (frame >= md5->num_at))
	{
		return MD5_ERR_ARG;
	}

	at = &md5->at[frame];
	st = MD5_FrameJoints(&md5->anim, at->frame, s_joints, MD5_MAX_JOINTS, err);

	if ((st == MD5_OK) && md5->scale.scale)
	{
		st = MD5_ScaleJoints(&md5->scale, at->frame, s_joints, md5->anim.num_joints, err);
	}

	for (i = 0; (st == MD5_OK) && (i < md5->anim.num_joints); i++)
	{
		VectorAdd(s_joints[i].pos, at->shift, s_joints[i].pos);
	}

	return st;
}

/* which animation frame stands for each MD2 frame, and where it goes: at load, so a draw looks nothing up */
static rm_md5_why_t
RM_MD5_Place(struct rm_md5_s *md5, const char *name, const dmdl_t *h, md5_error_t *err)
{
	const byte *frames = (const byte *)h + h->ofs_frames;
	rm_md5_why_t why = RM_MD5_OK;
	rm_md5_box_t *box;
	float *pos = s_lerp[0], *nrm = s_plerp[0];   /* a draw's scratch: no draw runs during a load */
	int i;

	md5->at = malloc((size_t)h->num_frames * sizeof(md5->at[0]));

	if (!md5->at)
	{
		return RM_MD5_NOMEM;
	}

	md5->num_at = h->num_frames;
	rm_md5_map(rm_md5_ranges, name, ((const daliasframe_t *)frames)->name, (size_t)h->framesize, h->num_frames,
			md5->anim.num_frames, md5->at);

	if (!rm_md5_place_ok(&md5->model, h->num_frames))
	{
		return RM_MD5_OK;
	}

	box = malloc((size_t)h->num_frames * 2 * sizeof(box[0]));

	if (!box)
	{
		return RM_MD5_NOMEM;
	}

	for (i = 0; i < h->num_frames; i++)
	{
		const daliasframe_t *f = (const daliasframe_t *)(frames + (size_t)i * h->framesize);

		if ((RM_MD5_Joints(md5, i, err) != MD5_OK) || (RM_MD5_SkinJoints(md5, pos, nrm, err) != MD5_OK))
		{
			why = RM_MD5_PARSE;
			break;
		}

		rm_md5_md2_box(h->num_xyz, (const byte *)f->verts, f->scale, f->translate, box[i]);
		rm_md5_box(md5->nfile, pos, box[h->num_frames + i]);
	}

	if (why == RM_MD5_OK)
	{
		rm_md5_place(h->num_frames, (const rm_md5_box_t *)box, (const rm_md5_box_t *)box + h->num_frames, md5->at);
	}

	free(box);
	return why;
}

void
RM_MD5_Load(model_t *mod, const void *file, int filelen)
{
	const dmdl_t *h = (const dmdl_t *)mod->extradata;
	char name[MAX_QPATH], meshname[MAX_QPATH], animname[MAX_QPATH], scalename[MAX_QPATH];
	const char *paint = NULL;
	struct rm_md5_s *md5;
	md5_error_t err;
	md5_status_t st;
	rm_md5_why_t why;
	unsigned long long sum;
	long size;
	char *buf;
	int len, i, own, round, listed;

	if (!r_md5 || !r_md5->value || (mod->type != mod_alias) || !h || mod->md5)
	{
		return;
	}

	/* a map or a mod may spell it with "./" or "//": the lists go by the name of the file */
	rm_md5_clean(mod->name, name, sizeof(name));

	if (!rm_md5_paths(name, meshname, animname, scalename, sizeof(meshname)))
	{
		RM_MD5_Fallback(mod, RM_MD5_NAME, NULL, NULL);
		return;
	}

	/* the slot holds it from here: a drop below (R_FindImage) frees it with the slot (Mod_Free) */
	md5 = calloc(1, sizeof(*md5));

	if (!md5)
	{
		RM_MD5_Fallback(mod, RM_MD5_NOMEM, NULL, NULL);
		return;
	}

	mod->md5 = md5;
	memset(&err, 0, sizeof(err));

	if (!(buf = RM_MD5_File(meshname, RM_MD5_NOMESH, &len, &why)))
	{
		RM_MD5_Fallback(mod, why, NULL, meshname);
		return;
	}

	/* not a file of the original game: a mod's or the player's, which the re-release's MD5 does not stand for (FIX575) */
	own = !rm_md5_listed(rm_md5_stock, name, filelen, rm_md5_sum(RM_MD5_SUM, file, filelen));

	/* each MD2 skin's image in the md5 directory (rm_md2_check holds the names terminated), png then tga */
	md5->num_skins = (h->num_skins < MAX_MD2SKINS) ? h->num_skins : MAX_MD2SKINS;

	for (i = 0; i < md5->num_skins; i++)
	{
		const char *skin = (const char *)h + h->ofs_skins + (size_t)i * MAX_SKINNAME;

		rm_md5_skin_file(name, skin, RM_MD5_HasFile, md5->skinnames[i], sizeof(md5->skinnames[i]));

		/* the game's model, but repainted: the re-release's does not stand for that either (FIX577) */
		if (!own && !paint && RM_MD5_OwnPaint(skin))
		{
			paint = skin;
		}
	}

	/* the infantry alone has a round head and round forearms, and only while the setting is on (TASK438); that the
	   MD2, the MD5's mesh and animation and every image are the game's own is asked below, where the MD5 is known.
	   The sizes of its joints (.md5scale) are not in the list: a mod's own give its folds to the round shape too */
	round = r_md5_round && (r_md5_round->value >= 1.0f) && !Q_stricmp(name, "models/monsters/infantry/tris.md2");
	size = len;
	sum = (own || paint || round) ? rm_md5_sum(RM_MD5_SUM, buf, len) : 0;
	st = MD5_ParseMesh(buf, (size_t)len, &md5->model, &err);
	ri.FS_FreeFile(buf);

	if (st != MD5_OK)
	{
		RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, meshname);
		return;
	}

	if (!(buf = RM_MD5_File(animname, RM_MD5_NOANIM, &len, &why)))
	{
		RM_MD5_Fallback(mod, why, NULL, animname);
		return;
	}

	/* the size and checksum tell the game's file from another; they are no protection against one made to match,
	   so what works on a listed model is as safe for any model that the parser accepts */
	listed = (own || paint || round) && rm_md5_listed(rm_md5_rerelease, name, size + len, rm_md5_sum(sum, buf, len));

	/* somebody's own image under a name of the MD5's skins is there to be seen on the shape it was painted for */
	for (i = 0; round && listed && (i < md5->num_skins); i++)
	{
		round = !md5->skinnames[i][0] || !RM_MD5_OwnPaint(md5->skinnames[i]);
	}

	if ((own || paint) && listed)
	{
		/* the re-release's shape, but it may have somebody's own paint, which is there to be seen */
		for (i = 0; (i < md5->num_skins) && (!md5->skinnames[i][0] || !RM_MD5_OwnPaint(md5->skinnames[i])); i++)
		{
		}

		if (i == md5->num_skins)
		{
			ri.FS_FreeFile(buf);
			RM_MD5_Fallback(mod, own ? RM_MD5_OWN : RM_MD5_PAINT, NULL, paint);
			return;
		}
	}

	st = MD5_ParseAnim(buf, (size_t)len, &md5->anim, &err);
	ri.FS_FreeFile(buf);

	if (st != MD5_OK)
	{
		RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, animname);
		return;
	}

	if (MD5_CheckPair(&md5->model, &md5->anim, &err) != MD5_OK)
	{
		RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, animname);
		return;
	}

	/* the size of its joints, which nine of the re-release's models have; one that is there and refused keeps the MD2 */
	if ((buf = RM_MD5_File(scalename, RM_MD5_NOSCALE, &len, &why)))
	{
		st = MD5_ParseScale(buf, (size_t)len, &md5->anim, &md5->scale, &err);
		ri.FS_FreeFile(buf);

		if (st != MD5_OK)
		{
			RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, scalename);
			return;
		}
	}
	else if (why != RM_MD5_NOSCALE)
	{
		RM_MD5_Fallback(mod, why, NULL, scalename);
		return;
	}

	why = rm_md5_accept(&md5->model, &md5->anim, h->num_frames, RM_ALIAS_MAX_VERTS, RM_ALIAS_MAX_INDICES,
			&md5->nverts, &md5->nindices);

	if (why != RM_MD5_OK)
	{
		RM_MD5_Fallback(mod, why, NULL, NULL);
		return;
	}

	md5->idx = malloc((size_t)md5->nindices * sizeof(md5->idx[0]));
	md5->uv = malloc((size_t)md5->nverts * sizeof(md5->uv[0]));
	md5->same = malloc((size_t)md5->nverts * sizeof(md5->same[0]));

	if (!md5->idx || !md5->uv || !md5->same || (rm_md5_points(&md5->model, md5->same, md5->nverts) < 0))
	{
		RM_MD5_Fallback(mod, RM_MD5_NOMEM, NULL, NULL);
		return;
	}

	if ((rm_md5_indices(&md5->model, md5->idx, md5->nindices) != md5->nindices) ||
		(rm_md5_uvs(&md5->model, md5->uv, md5->nverts) != md5->nverts))
	{
		RM_MD5_Fallback(mod, RM_MD5_TRIS, NULL, NULL);
		return;
	}

	md5->nfile = md5->nverts;
	md5->work = rm_md5_work(&md5->model);

	/* the two sides of a sheet, told apart in the bind pose: two points from here on (in the draws' scratch) */
	if ((MD5_BindPose(&md5->model, s_joints, MD5_MAX_JOINTS, &err) != MD5_OK) ||
		(RM_MD5_SkinJoints(md5, s_lerp[0], s_plerp[0], &err) != MD5_OK))
	{
		RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, meshname);
		return;
	}

	memcpy(s_pt, md5->same, (size_t)md5->nverts * sizeof(s_pt[0]));

	if (rm_md5_sides(md5->nverts, s_plerp[0], md5->idx, md5->nindices, md5->same) < 0)
	{
		RM_MD5_Fallback(mod, RM_MD5_NOMEM, NULL, NULL);
		return;
	}

	/* a shape that does not fit one alias draw stays as the file has it */
	if (round && listed && rm_md5_round(&md5->model, s_lerp[0], md5->idx, md5->nindices, (const float (*)[2])md5->uv,
			s_pt, md5->same, md5->nverts, RM_ALIAS_MAX_VERTS, RM_ALIAS_MAX_INDICES, &md5->round))
	{
		free(md5->uv);
		md5->fidx = md5->idx;
		md5->fsame = md5->same;
		md5->nfidx = md5->nindices;
		md5->work += rm_md5_round_work(&md5->round);
		md5->idx = md5->round.idx;
		md5->uv = md5->round.uv;
		md5->same = md5->round.same;
		md5->nverts = md5->round.nverts;
		md5->nindices = md5->round.nindices;
		R_Printf(PRINT_REPORT, "r_md5_round: %s: round head and forearms: %ld vertices of the file's %ld\n", mod->name,
				md5->nverts, md5->nfile);
	}

	if ((why = RM_MD5_Place(md5, name, h, &err)) != RM_MD5_OK)
	{
		RM_MD5_Fallback(mod, why, &err, (why == RM_MD5_PARSE) ? animname : NULL);
		return;
	}

	if ((md5->num_skins < 1) || !md5->skinnames[0][0])
	{
		RM_MD5_Fallback(mod, RM_MD5_SKIN, NULL, NULL);
		return;
	}

	RM_MD5_FindImages(md5);

	if (!md5->skins[0])
	{
		RM_MD5_Fallback(mod, RM_MD5_SKIN, NULL, md5->skinnames[0]);
		return;
	}

	R_Printf(PRINT_REPORT, "r_md5: %s: MD5 loaded: %ld vertices, %ld triangles, %d meshes, %d frames (MD2 %d)\n",
			mod->name, md5->nverts, md5->nindices / 3, md5->model.num_meshes, md5->anim.num_frames,
			h->num_frames);
	RM_MD5_LoadGlows(mod, md5);

	/* here, for a model that is drawn from its MD5 */
	if (!md5->scale.scale && rm_md5_has_scale(name) && !s_toldscale)
	{
		s_toldscale = 1;
		R_Printf(PRINT_ALL, "r_md5: %s: no %s: parts its MD2 hides are drawn; run import_md5 again to get the "
				"models' .md5scale files\n", mod->name, scalename);
	}
}

/*
 * The view's entities are drawn: the room of those that were not (out of
 * sight, held for the scene) goes back, for the 2D drawing that follows
 */
void
RM_MD5_ViewEnd(void)
{
	memset(s_held, 0, sizeof(s_held));
	rmb_ring_release((size_t)-1);
}

void
RM_MD5_View(const refdef_t *fd)
{
	rm_md5c_view(&s_cache);
	s_ents = fd ? fd->entities : NULL;
	s_num_ents = s_ents ? rm_entity_count(fd->num_entities) : 0;
	memset(s_choice, 0, sizeof(s_choice));
	RM_MD5_ViewEnd();   /* a view that ended early may still hold some */
}

/* the entity's place in the view's list, -1 for one of no list */
static int
RM_MD5_Ent(const entity_t *e)
{
	const uintptr_t base = (uintptr_t)s_ents, at = (uintptr_t)e;

	if (!s_ents || (at < base) || ((at - base) % sizeof(entity_t)) || ((at - base) / sizeof(entity_t) >= (size_t)s_num_ents))
	{
		return -1;
	}

	return (int)((at - base) / sizeof(entity_t));
}

/*
 * 1 when entity j is drawn from what entity i is: itself, or a shell around
 * it, which the client adds as an entity of its own in the same place
 */
static int
RM_MD5_With(int i, int j)
{
	const entity_t *e = &s_ents[i], *f = &s_ents[j];

	return (i == j) || ((f->flags & RM_RF_SHELLS) && (f->model == e->model) && (f->skin == e->skin) &&
		(f->frame == e->frame) && (f->oldframe == e->oldframe) && !memcmp(f->origin, e->origin, sizeof(f->origin)));
}

/*
 * The most the ring gives up for a draw of md5 (rmb_draw_alias): its
 * vertices and indices and, but for a shadow, the G-buffer's data of each
 * vertex, which a view without a G-buffer does not take
 */
static size_t
RM_MD5_Bytes(const struct rm_md5_s *md5, int shadow)
{
	const size_t part[3] = { (size_t)md5->nverts * RM_AVERT_STRIDE, (size_t)md5->nindices * sizeof(unsigned short),
		shadow ? 0 : (size_t)md5->nverts * sizeof(rm_gb_avx_t) };

	return ((part[0] + MTL_RING_ALIGN - 1) / MTL_RING_ALIGN + (part[1] + MTL_RING_ALIGN - 1) / MTL_RING_ALIGN +
		(part[2] + MTL_RING_ALIGN - 1) / MTL_RING_ALIGN) * MTL_RING_ALIGN;
}

void
RM_MD5_Map(void)
{
	s_toldroom = 0;
}

/*
 * The ring refused the draws of e, n entities of the view's list: their
 * MD2s, counted, and one line a map, at the first (FIX362). In a skipped
 * frame nothing is drawn and no ring was asked: neither, so the map's
 * line is left for a ring that is full.
 */
static void
RM_MD5_NoRoom(const entity_t *e, int n)
{
	if (!rmb_ring_open())
	{
		return;
	}

	s_noroom += n;

	if (!s_toldroom)
	{
		s_toldroom = 1;
		R_Printf(PRINT_REPORT, "r_md5: %s: no room in the frame ring: drawn from its MD2, as every model without room on this map\n",
				e->model->name);
	}
}

void
RM_MD5_Drawn(const model_t *mod)
{
	if (!mod->md5->drawn)
	{
		mod->md5->drawn = 1;
		R_Printf(PRINT_REPORT, "r_md5: %s: drawn from its MD5\n", mod->name);
	}
}

/* the scene could not take entity i: it and the shells around it are the MD2 in this view, and what they hold goes back */
static void
RM_MD5_Refuse(int i)
{
	int j;

	for (j = 0; j < s_num_ents; j++)
	{
		if ((s_choice[j] == RM_MD5_YES) && RM_MD5_With(i, j))
		{
			rmb_ring_release(s_held[j][0] + s_held[j][1]);
			s_held[j][0] = s_held[j][1] = 0;
			s_choice[j] = RM_MD5_NO;
		}
	}
}

/*
 * Whether the frame ring has room for every draw of entity e, i in the
 * view's list, and of the shells around it: asked once a view, before
 * anything is skinned, and held for them, so all of them are the MD5 or
 * all the MD2. A shell around two models is settled with the one asked
 * first, and the other's want of ring room leaves it alone. An entity of
 * no list (i is -1) has no place for the answer: it is asked each time,
 * and holds nothing.
 */
static int
RM_MD5_Room(const entity_t *e, int i, const struct rm_md5_s *md5)
{
	const size_t model = RM_MD5_Bytes(md5, 0), shadow = RM_MD5_Bytes(md5, 1);
	size_t n = 0;
	int j, ok, none = 0;

	if (i < 0)
	{
		n = model + (rm_shadow_drawn(e->flags, gl_shadows->value) ? shadow : 0);
		ok = rmb_ring_hold(n);
		rmb_ring_release(ok ? n : 0);

		if (!ok)
		{
			RM_MD5_NoRoom(e, 0);
		}

		return ok;
	}

	if (s_choice[i] != RM_MD5_UNASKED)
	{
		return s_choice[i] == RM_MD5_YES;
	}

	for (j = 0; j < s_num_ents; j++)
	{
		if ((s_choice[j] == RM_MD5_UNASKED) && RM_MD5_With(i, j))
		{
			n += model + (rm_shadow_drawn(s_ents[j].flags, gl_shadows->value) ? shadow : 0);
		}
	}

	ok = rmb_ring_hold(n);

	for (j = 0; j < s_num_ents; j++)
	{
		if ((s_choice[j] == RM_MD5_UNASKED) && RM_MD5_With(i, j))
		{
			s_choice[j] = ok ? RM_MD5_YES : RM_MD5_NO;
			s_held[j][0] = ok ? model : 0;
			s_held[j][1] = (ok && rm_shadow_drawn(s_ents[j].flags, gl_shadows->value)) ? shadow : 0;
			none += !ok;
		}
	}

	if (!ok)
	{
		RM_MD5_NoRoom(e, none);
	}

	return ok;
}

const struct rm_md5_s *
RM_MD5_Pick(const entity_t *e, const model_t *mod, const image_t **skin)
{
	*skin = NULL;

	/* a custom skin, a player's, is made for the MD2 */
	if (!mod->md5 || e->skin)
	{
		return NULL;
	}

	*skin = RM_MD5_Skin(mod->md5, rm_alias_skin(e->skinnum, (const void *const *)mod->skins));
	return (*skin && ((*skin)->texnum > 0) && RM_MD5_Room(e, RM_MD5_Ent(e), mod->md5)) ? mod->md5 : NULL;
}

void
RM_MD5_Release(const entity_t *e, int shadow)
{
	const int i = RM_MD5_Ent(e);

	if (i >= 0)
	{
		rmb_ring_release(s_held[i][shadow != 0]);
		s_held[i][shadow != 0] = 0;
	}
}

const unsigned short *
RM_MD5_Triangles(const struct rm_md5_s *md5, long *nverts, long *ntris)
{
	*nverts = md5->nverts;
	*ntris = md5->nindices / 3;
	return md5->idx;
}

void
RM_MD5_Factors(int flags, int frame, int oldframe, const float *origin, const float *oldorigin, const float *angles,
		float backlerp, int num_frames, rm_md5_factors_t *l)
{
	static const float one[3] = { 1, 1, 1 }, zero[3] = { 0, 0, 0 };
	vec3_t delta, vectors[3];

	l->frame = frame;
	l->oldframe = oldframe;

	if (!(flags & RF_WEAPONMODEL))
	{
		rm_alias_frames(&l->frame, &l->oldframe, num_frames, 1);
	}

	rm_alias_frames(&l->frame, &l->oldframe, num_frames, 0);
	VectorSubtract(oldorigin, origin, delta);
	AngleVectors((float *)angles, vectors[0], vectors[1], vectors[2]);
	rm_alias_lerp_setup(one, zero, one, zero, r_lerpmodels->value ? backlerp : 0, delta, vectors[0], vectors[1],
			vectors[2], l->move, l->frontv, l->backv);
}

/* MD2 frame frame's positions and normals of every mesh, one after another, from the cache; 0 when they are refused */
static int
RM_MD5_Frame(const struct rm_md5_s *md5, int frame, const float **pos, const float **nrm)
{
	float *data;

	/* keyed by the MD2's frame: two of them may be one animation frame in two places */
	if ((frame < 0) || (frame >= md5->num_at))
	{
		return 0;
	}

	switch (rm_md5c_get(&s_cache, md5, frame, (size_t)md5->nverts * 6 * sizeof(float), md5->work, &data))
	{
		case RM_MD5C_FULL:
			return 0;

		case RM_MD5C_HIT:
			break;

		case RM_MD5C_MISS:
			if ((RM_MD5_Joints(md5, frame, NULL) != MD5_OK) ||
				(RM_MD5_SkinJoints(md5, md5->round.nverts ? s_skin[0] : data,
					md5->round.nverts ? s_skin[1] : data + 3 * md5->nverts, NULL) != MD5_OK))
			{
				rm_md5c_forget(&s_cache, data);
				return 0;
			}

			/* the round shape of this frame, and the file's normals where a point's own cancel */
			if (md5->round.nverts)
			{
				rm_md5_round_frame(&md5->round, s_skin[0], data, data + 3 * md5->nverts);
				memset(data + 3 * md5->nverts, 0, (size_t)md5->nverts * 3 * sizeof(float));
				memcpy(data + 3 * md5->nverts, s_skin[1], (size_t)md5->nfile * 3 * sizeof(float));
			}

			/* one normal a point: MD5_SkinMesh sums a vertex's own triangles, and a texture seam splits a point's */
			rm_md5_point_normals(md5->nverts, data, md5->idx, md5->nindices, md5->same, s_sum, data + 3 * md5->nverts);

			/* a part that this frame folds away (a head shot off) is the file's there, places and normals: no shell of
			   splinters around it. A whole frame has none and is left as it is */
			if (md5->round.nverts && md5->scale.scale && rm_md5_round_fold(&md5->round,
					md5->scale.scale + (size_t)md5->at[frame].frame * (size_t)md5->scale.num_joints, s_fold))
			{
				rm_md5_point_normals(md5->nfile, s_skin[0], md5->fidx, md5->nfidx, md5->fsame, s_sum, s_skin[1]);
				rm_md5_round_folded(&md5->round, s_fold, s_skin[0], s_skin[1], data, data + 3 * md5->nverts);
			}

			break;
	}

	*pos = data;
	*nrm = data + 3 * md5->nverts;
	return 1;
}

/*
 * The positions an entity is drawn at, from the two skinned frames, and
 * the frames' normals: for the ray-traced scene and the raster alike, so
 * both hold the same bytes. 0 when a frame is refused.
 */
static int
RM_MD5_Lerp(const struct rm_md5_s *md5, const rm_md5_factors_t *l, int shell, float (*out)[4], const float **curn,
		const float **oldn)
{
	const float *cur, *old;

	if (!RM_MD5_Frame(md5, l->frame, &cur, curn) || !RM_MD5_Frame(md5, l->oldframe, &old, oldn))
	{
		return 0;
	}

	rm_md5_lerp(md5->nverts, cur, old, *curn, shell, l->move, l->frontv, l->backv, out);
	return 1;
}

int
RM_MD5_Scene(const entity_t *e, const struct rm_md5_s *md5, int mid, rmb_rt_lerp_t *l, float *mins, float *maxs)
{
	const dmdl_t *h = (const dmdl_t *)e->model->extradata;
	const float *pos, *nrm;
	float (*out)[4] = NULL;
	rm_md5_factors_t f;
	long ofs = -1;

	RM_MD5_Factors(e->flags, e->frame, e->oldframe, e->origin, e->oldorigin, e->angles, e->backlerp, h->num_frames, &f);

	/* the frames first, held for the view from here: then the vertices' room, and nothing after it can refuse */
	if ((mid > 0) && RM_MD5_Frame(md5, f.frame, &pos, &nrm) && RM_MD5_Frame(md5, f.oldframe, &pos, &nrm))
	{
		out = rmb_rt_skin_take(md5->nverts, md5->nindices / 3, &ofs);
	}

	if (!out || !RM_MD5_Lerp(md5, &f, 0, out, &pos, &nrm))
	{
		const int i = RM_MD5_Ent(e);

		if (i >= 0)
		{
			RM_MD5_Refuse(i);
		}

		s_traced_md2++;
		return 0;
	}

	l->mid = mid;
	l->skin = ofs;
	rm_rt_box_grow((const float (*)[4])out, md5->nverts, mins, maxs);
	s_traced++;
	return 1;
}

long
RM_MD5_Emit(const struct rm_md5_s *md5, const rm_md5_factors_t *l, int shell, int row, const float *shadelight,
		int shell_rgb, const byte *minlight, const byte *gamma, byte alpha, rm_avert_t *out, long vcap,
		unsigned short *idx, long icap, long *nidx)
{
	long i;

	*nidx = 0;

	if ((md5->nverts > vcap) || (md5->nindices > icap) ||
		!RM_MD5_Lerp(md5, l, shell, s_lerp, &s_curn, &s_oldn))
	{
		return -1;
	}

	for (i = 0; i < md5->nverts; i++)
	{
		rm_avert_t *o = &out[i];

		memset(o, 0, sizeof(*o));
		o->pos[0] = s_lerp[i][0];
		o->pos[1] = s_lerp[i][1];
		o->pos[2] = s_lerp[i][2];
		o->pos[3] = 1.0f;

		/* as rm_alias_emit: the RGB shells untextured in the shell's colour */
		if (shell_rgb)
		{
			rm_alias_color(0, shadelight, 1, minlight, gamma, alpha, o->color);
		}
		else
		{
			o->uv[0] = md5->uv[i][0];
			o->uv[1] = md5->uv[i][1];
			rm_alias_color(rm_shadedot(row, rm_md5_anorm(&s_curn[3 * i])), shadelight, 0, minlight, gamma, alpha,
					o->color);
		}
	}

	memcpy(idx, md5->idx, (size_t)md5->nindices * sizeof(idx[0]));
	*nidx = md5->nindices;
	return md5->nverts;
}

int
RM_MD5_Extra(const struct rm_md5_s *md5, const rm_md5_factors_t *p, int shell, float backlerp, long nv,
		rm_gb_avx_t *out)
{
	const float (*prev)[4] = (const float (*)[4])s_lerp;
	const float *pn, *pon;
	long i;

	if (nv != md5->nverts)
	{
		return 0;
	}

	/* the matched entity's frames lerped as this frame's; RM_MD5_Emit's when there is no match or no room for them */
	if (p && RM_MD5_Lerp(md5, p, shell, s_plerp, &pn, &pon))
	{
		prev = (const float (*)[4])s_plerp;
	}

	for (i = 0; i < nv; i++)
	{
		out[i].prev[0] = prev[i][0];
		out[i].prev[1] = prev[i][1];
		out[i].prev[2] = prev[i][2];
		out[i].prev[3] = 1.0f;
		rm_md5_normal_lerp(&s_curn[3 * i], &s_oldn[3 * i], backlerp, out[i].normal);
		out[i].normal[3] = 0.0f;
	}

	return 1;
}

void
RM_MD5_Stats(int print)
{
	char line[RM_STATS_LINE];

	if (rm_md5c_format(&s_cache, s_traced, s_traced_md2, s_noroom, line, sizeof(line)) && print)
	{
		R_Printf(PRINT_ALL, "%s\n", line);
	}

	s_traced = s_traced_md2 = s_noroom = 0;
}
