/*
 * Copyright (C) 2026 Yamagi Quake II contributors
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
 * directory holds an image for the MD2's first skin. Otherwise the model
 * draws its MD2, with one console line saying why. The MD2 stays loaded
 * either way: its frames give the cull box, the ray-traced scene and the
 * frame count, so the server's frame numbers mean the same.
 *
 * R_DrawAliasModel (rm_mesh.c) asks RM_MD5_Emit for the draw's vertices
 * and indices in place of rm_alias_emit's: both frames skinned on the
 * CPU, lerped as gl1 lerps an MD2's, lit with gl1's shade dots at the
 * light normal nearest to the skinned normal. The rest of the draw (the
 * light, the matrix, the shells, the shadow, the G-buffer's motion) is
 * the MD2's.
 *
 * =======================================================================
 */

#include "header/rm_md5draw.h"
#include "header/rm_md5.h"

cvar_t *r_md5;

struct rm_md5_s
{
	md5_model_t model;
	md5_anim_t anim;
	long nverts, nindices;
	unsigned short *idx;    /* nindices: the meshes' triangles, after rm_md5_indices */
	float (*uv)[2];         /* nverts */
	unsigned short *same;   /* nverts: the first vertex of each one's point (rm_md5_points) */
	int num_skins;
	char skinnames[MAX_MD2SKINS][MAX_QPATH];   /* "" where the md5 directory has no image */
	image_t *skins[MAX_MD2SKINS];
};

/* one draw's skinned frames: the current and old frame, and the matched entity's two for the motion */
static float s_cur[RM_ALIAS_MAX_VERTS * 3], s_curn[RM_ALIAS_MAX_VERTS * 3];
static float s_old[RM_ALIAS_MAX_VERTS * 3], s_oldn[RM_ALIAS_MAX_VERTS * 3];
static float s_pcur[RM_ALIAS_MAX_VERTS * 3], s_pold[RM_ALIAS_MAX_VERTS * 3];
static float s_pn[RM_ALIAS_MAX_VERTS * 3], s_pon[RM_ALIAS_MAX_VERTS * 3];
static float s_lerp[RM_ALIAS_MAX_VERTS][4], s_plerp[RM_ALIAS_MAX_VERTS][4];
static float s_sum[RM_ALIAS_MAX_VERTS][4];      /* rm_md5_point_normals' scratch */
static md5_pose_t s_joints[MD5_MAX_JOINTS];

_Static_assert(RM_ALIAS_MAX_VERTS <= 65535, "a 16-bit index reaches every vertex of one alias draw");

void
RM_MD5_Free(struct rm_md5_s *md5)
{
	if (!md5)
	{
		return;
	}

	MD5_FreeModel(&md5->model);
	MD5_FreeAnim(&md5->anim);
	free(md5->idx);
	free(md5->uv);
	free(md5->same);
	free(md5);
}

void
RM_MD5_Register(struct rm_md5_s *md5)
{
	int i;

	for (i = 0; i < md5->num_skins; i++)
	{
		md5->skins[i] = md5->skinnames[i][0] ? R_FindImage(md5->skinnames[i], it_skin) : NULL;
	}
}

const image_t *
RM_MD5_Skin(const struct rm_md5_s *md5, int si)
{
	const image_t *skin = ((si >= 0) && (si < md5->num_skins)) ? md5->skins[si] : NULL;

	/* a skin the md5 directory lacks takes the first one: the MD2's would not fit the MD5's coordinates */
	return skin ? skin : md5->skins[0];
}

/* the line of a model that draws its MD2, and the MD5 it had freed */
static void
RM_MD5_Fallback(model_t *mod, rm_md5_why_t why, const md5_error_t *err, const char *file)
{
	if (err && (why == RM_MD5_PARSE))
	{
		R_Printf(PRINT_ALL, "r_md5: %s: drawn as MD2: %s: %s: %s (line %d)\n", mod->name, rm_md5_why_text(why),
				file, err->reason, err->line);
	}
	else if (file)
	{
		R_Printf(PRINT_ALL, "r_md5: %s: drawn as MD2: %s: %s\n", mod->name, rm_md5_why_text(why), file);
	}
	else
	{
		R_Printf(PRINT_ALL, "r_md5: %s: drawn as MD2: %s\n", mod->name, rm_md5_why_text(why));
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

void
RM_MD5_Load(model_t *mod)
{
	const dmdl_t *h = (const dmdl_t *)mod->extradata;
	char meshname[MAX_QPATH], animname[MAX_QPATH];
	struct rm_md5_s *md5;
	md5_error_t err;
	md5_status_t st;
	rm_md5_why_t why;
	char *buf;
	int len, i;

	if (!r_md5 || !r_md5->value || (mod->type != mod_alias) || !h || mod->md5)
	{
		return;
	}

	if (!rm_md5_paths(mod->name, meshname, animname, sizeof(meshname)))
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

	/* the two sides of a sheet, told apart in the bind pose: two points from here on */
	if ((MD5_BindPose(&md5->model, s_joints, MD5_MAX_JOINTS, &err) != MD5_OK) ||
		(RM_MD5_SkinJoints(md5, s_cur, s_curn, &err) != MD5_OK))
	{
		RM_MD5_Fallback(mod, RM_MD5_PARSE, &err, meshname);
		return;
	}

	if (rm_md5_sides(md5->nverts, s_curn, md5->idx, md5->nindices, md5->same) < 0)
	{
		RM_MD5_Fallback(mod, RM_MD5_NOMEM, NULL, NULL);
		return;
	}

	/* each MD2 skin's image in the md5 directory (rm_md2_check holds the names terminated), png then tga */
	md5->num_skins = (h->num_skins < MAX_MD2SKINS) ? h->num_skins : MAX_MD2SKINS;

	for (i = 0; i < md5->num_skins; i++)
	{
		const char *skin = (const char *)h + h->ofs_skins + (size_t)i * MAX_SKINNAME;
		static const char *const ext[] = { ".png", ".tga" };
		int k;

		for (k = 0; k < 2; k++)
		{
			if (rm_md5_skin_path(mod->name, skin, ext[k], md5->skinnames[i], sizeof(md5->skinnames[i])) &&
				(ri.FS_LoadFile(md5->skinnames[i], NULL) > 0))
			{
				break;
			}

			md5->skinnames[i][0] = '\0';
		}
	}

	if ((md5->num_skins < 1) || !md5->skinnames[0][0])
	{
		RM_MD5_Fallback(mod, RM_MD5_SKIN, NULL, NULL);
		return;
	}

	RM_MD5_Register(md5);

	if (!md5->skins[0])
	{
		RM_MD5_Fallback(mod, RM_MD5_SKIN, NULL, md5->skinnames[0]);
		return;
	}

	R_Printf(PRINT_ALL, "r_md5: %s: drawn as MD5: %ld vertices, %ld triangles, %d meshes, %d frames (MD2 %d)\n",
			mod->name, md5->nverts, md5->nindices / 3, md5->model.num_meshes, md5->anim.num_frames,
			h->num_frames);
}

/* frame frame's positions and normals of every mesh, one after another; 0 when the frame or a mesh is refused */
static int
RM_MD5_SkinFrame(const struct rm_md5_s *md5, int frame, float *pos, float *nrm)
{
	const int f = rm_md5_frame(frame, md5->anim.num_frames);

	if ((f < 0) || (MD5_FrameJoints(&md5->anim, f, s_joints, MD5_MAX_JOINTS, NULL) != MD5_OK) ||
		(RM_MD5_SkinJoints(md5, pos, nrm, NULL) != MD5_OK))
	{
		return 0;
	}

	/* one normal a point: MD5_SkinMesh sums a vertex's own triangles, and a texture seam splits a point's */
	rm_md5_point_normals(md5->nverts, pos, md5->idx, md5->nindices, md5->same, s_sum, nrm);
	return 1;
}

/* the frame and the old frame skinned and lerped into lerp (shell: pushed out along the frame's normals) */
static int
RM_MD5_Lerp(const struct rm_md5_s *md5, int frame, int oldframe, int shell, const float *move, const float *frontv,
		const float *backv, float *cur, float *curn, float *old, float *oldn, float (*lerp)[4])
{
	if (!RM_MD5_SkinFrame(md5, frame, cur, curn))
	{
		return 0;
	}

	if (oldframe == frame)
	{
		memcpy(old, cur, (size_t)md5->nverts * 3 * sizeof(float));
		memcpy(oldn, curn, (size_t)md5->nverts * 3 * sizeof(float));
	}
	else if (!RM_MD5_SkinFrame(md5, oldframe, old, oldn))
	{
		return 0;
	}

	rm_md5_lerp(md5->nverts, cur, old, curn, shell, move, frontv, backv, lerp);
	return 1;
}

long
RM_MD5_Emit(const struct rm_md5_s *md5, int frame, int oldframe, int shell, const float *move, const float *frontv,
		const float *backv, int row, const float *shadelight, int shell_rgb, const byte *minlight, const byte *gamma,
		byte alpha, rm_avert_t *out, long vcap, unsigned short *idx, long icap, long *nidx)
{
	long i;

	*nidx = 0;

	if ((md5->nverts > vcap) || (md5->nindices > icap) ||
		!RM_MD5_Lerp(md5, frame, oldframe, shell, move, frontv, backv, s_cur, s_curn, s_old, s_oldn, s_lerp))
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
RM_MD5_Extra(const struct rm_md5_s *md5, int prev, int pframe, int poframe, int shell, const float *pmove,
		const float *pfrontv, const float *pbackv, float backlerp, long nv, rm_gb_avx_t *out)
{
	const float (*p)[4] = (const float (*)[4])s_lerp;
	long i;

	if (nv != md5->nverts)
	{
		return 0;
	}

	/* the matched entity's frames lerped as this frame's (RM_MD5_Emit's when there is no match) */
	if (prev)
	{
		if (!RM_MD5_Lerp(md5, pframe, poframe, shell, pmove, pfrontv, pbackv, s_pcur, s_pn, s_pold, s_pon, s_plerp))
		{
			return 0;
		}

		p = (const float (*)[4])s_plerp;
	}

	for (i = 0; i < nv; i++)
	{
		out[i].prev[0] = p[i][0];
		out[i].prev[1] = p[i][1];
		out[i].prev[2] = p[i][2];
		out[i].prev[3] = 1.0f;
		rm_md5_normal_lerp(&s_curn[3 * i], &s_oldn[3 * i], backlerp, out[i].normal);
		out[i].normal[3] = 0.0f;
	}

	return 1;
}
