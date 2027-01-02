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
 * ref_metal's shot marks in the scene (TASK427, docs/runbook/TASK427.md):
 * the cvar r_marks, the command r_mark the client runs for a hit, the
 * map's faces a hit's mark is cut to, and the draw of a frame's marks in
 * the G-buffer raster. The rules are header/rm_marks.h's (rm_marks.c,
 * tested in tests/unit/test_rm_marks.c).
 *
 * The marks reach the renderer as the text of a console command, which
 * the renderer registers through refimport_t's Cmd_AddCommand, as it
 * registers imagelist: no struct of ref.h changes, and a renderer
 * without the command gets no mark. A server's text can run it, as it
 * can send the hit itself; rm_mark_parse holds what it can ask for.
 *
 * The marks are drawn in a view of the G-buffer path alone, which the
 * Enhanced and Ray traced looks take; the Stock look's forward view and
 * Retro draw none. r_marks is 0 unless the player sets it (no look and
 * no preset turns it on), and at 0 nothing here draws or keeps a mark,
 * and neither the picture nor a pipeline is made.
 *
 * =======================================================================
 */

#include "header/local.h"
#include "header/rm_gbuf.h"
#include "header/rm_gbufscene.h"
#include "header/rm_marks.h"
#include "common/rm_pres_table.h"

static cvar_t *r_marks;
static rm_marks_t marks;
static rm_mark_vert_t mark_verts[RM_MARK_MAX * RM_MARK_VERTS];
static unsigned char mark_pic[RM_MARK_TEX_W * RM_MARK_TEX_H * 4];
static int mark_tex;        /* the picture's texture (rmb_texture_upload), 0 when not made */
static float mark_now;      /* the time of the last view that could draw marks */

/* the hit being cut to the map's faces, and what it has so far */
static rm_mark_hit_t cut_hit;
static rm_mark_t cut_mark[RM_MARK_PARTS];
static float cut_angle, cut_reach;
static int cut_faces;   /* the faces it was cut to so far */
/* TASK436: the pictures that can have detail (r_detail, TASK432) of the faces this map's marks were cut to: a vertex's
   wall is 1 and its place here. Images live as long as their map, and the marks no longer */
static const image_t *mark_walls[RM_MARK_WALLS];

/* the wall of a face with that picture: 0 for one that can have no detail, and for one more than the table holds */
static int
RM_MarkWall(const image_t *image)
{
	int i;

	if (!image || (!image->detail_rgba && !image->detail))
	{
		return 0;
	}

	for (i = 0; i < RM_MARK_WALLS; i++)
	{
		if (!mark_walls[i] || (mark_walls[i] == image))
		{
			mark_walls[i] = image;
			return i + 1;
		}
	}

	return 0;
}

static void
RM_MarkSurface(const rm_world_t *w, const msurface_t *surf)
{
	const int back = (surf->flags & SURF_PLANEBACK) != 0;
	float normal[3], dist;

	/* the sky, water and glass take none: the raster does not draw them as a wall */
	if ((surf->flags & (SURF_DRAWSKY | SURF_DRAWTURB)) || !surf->texinfo || !surf->plane ||
		(surf->texinfo->flags & (SURF_SKY | SURF_WARP | SURF_TRANS33 | SURF_TRANS66 | SURF_NODRAW)) ||
		(surf->num_vertices < 3) || (surf->num_vertices > 64) ||
		(surf->first_vertex > w->size.verts) || (surf->num_vertices > w->size.verts - surf->first_vertex))
	{
		return;
	}

	normal[0] = back ? -surf->plane->normal[0] : surf->plane->normal[0];
	normal[1] = back ? -surf->plane->normal[1] : surf->plane->normal[1];
	normal[2] = back ? -surf->plane->normal[2] : surf->plane->normal[2];
	dist = back ? -surf->plane->dist : surf->plane->dist;

	if (rm_mark_face_ok(&cut_hit, normal, dist) && (cut_faces < RM_MARK_FACES))
	{
		cut_faces++;
		cut_hit.wall = RM_MarkWall(surf->texinfo->image);
		rm_mark_clip(&cut_hit, cut_angle, w->verts[surf->first_vertex].pos,
				(int)(sizeof(rm_wvert_t) / sizeof(float)), (int)surf->num_vertices, normal, cut_mark, RM_MARK_PARTS);
	}
}

/* the faces of the nodes whose plane the hit's reach crosses, as R_MarkLights walks them */
static void
RM_MarkNode(const model_t *world, const mnode_t *node)
{
	while (node && (node->contents == CONTENTS_NODE))
	{
		const cplane_t *p = node->plane;
		const float d = cut_hit.origin[0] * p->normal[0] + cut_hit.origin[1] * p->normal[1] +
			cut_hit.origin[2] * p->normal[2] - p->dist;
		unsigned i;

		if (d > cut_reach)
		{
			node = node->children[0];
			continue;
		}

		if (d < -cut_reach)
		{
			node = node->children[1];
			continue;
		}

		for (i = 0; i < node->numsurfaces; i++)
		{
			const unsigned s = (unsigned)node->firstsurface + i;

			if (s < (unsigned)world->numsurfaces)
			{
				RM_MarkSurface(world->world, &world->surfaces[s]);
			}
		}

		RM_MarkNode(world, node->children[0]);
		node = node->children[1];
	}
}

/* makes the picture, unless it is there */
static void
RM_MarkPicture(void)
{
	if (!mark_tex)
	{
		rm_mark_texture(mark_pic);
		mark_tex = rmb_texture_upload(0, mark_pic, RM_MARK_TEX_W, RM_MARK_TEX_H, 1, 0);
	}
}

/* r_mark <kind> <x> <y> <z> <nx> <ny> <nz> <size>: a hit on the map, from the client (cl_marks.c) */
static void
RM_Mark_f(void)
{
	const char *argv[RM_MARK_ARGS_WAY];
	const int argc = ri.Cmd_Argc() - 1;
	float half;
	int i, under;

	for (i = 0; (i < argc) && (i < RM_MARK_ARGS_WAY); i++)
	{
		argv[i] = ri.Cmd_Argv(i + 1);
	}

	if (!rm_mark_parse(argc, argv, &cut_hit))
	{
		R_Printf(PRINT_ALL, "usage: r_mark <kind 0-%d> <x> <y> <z> <nx> <ny> <nz> <size> [<wx> <wy> <wz>]\n", RM_MARK_KINDS - 1);
		return;
	}

	if (!r_marks || !r_marks->value || !r_worldmodel || !r_worldmodel->world || !r_worldmodel->world->verts ||
		!r_worldmodel->nodes)
	{
		return;
	}

	RM_MarkPicture();   /* r_marks came on after the map: a command runs between the frames, where a texture can be made */
	memset(cut_mark, 0, sizeof(cut_mark));

	for (i = 0; i < RM_MARK_PARTS; i++)
	{
		cut_mark[i].time = mark_now;
		cut_mark[i].kind = cut_hit.kind;
	}

	cut_angle = rm_mark_angle(cut_hit.origin);

	/* no two holes of a burst are one size: a bullet's and a pellet's follow from the place too, 0.85 to 1 of it */
	if ((cut_hit.kind == RM_MARK_BULLET) || (cut_hit.kind == RM_MARK_SHELL))
	{
		cut_hit.scale *= 0.85f + 0.15f * (cut_angle * 5.0f / 6.2831853f - (float)(int)(cut_angle * 5.0f / 6.2831853f));
	}

	/* the corner of the square, or of a slanted shot's longer mark, is the farthest of it */
	half = rm_mark_radius(cut_hit.kind) * cut_hit.scale;
	cut_reach = half * (rm_mark_slant(&cut_hit, &cut_angle) + 0.4143f);
	cut_faces = 0;
	under = rm_marks_under(&marks, &cut_hit, half);

	for (i = 0; i < RM_MARK_PARTS; i++)
	{
		cut_mark[i].under = under;
		cut_mark[i].half = half;
		VectorCopy(cut_hit.origin, cut_mark[i].origin);
	}

	RM_MarkNode(r_worldmodel, r_worldmodel->nodes);

	if (cut_mark[0].nv >= 3)
	{
		rm_marks_wear(&marks, &cut_hit, half);   /* the dents it lies on are worn by it */
	}

	rm_marks_add(&marks, cut_mark, RM_MARK_PARTS);
}

void
RM_Marks_Init(void)
{
	r_marks = ri.Cvar_Get("r_marks", "0", CVAR_ARCHIVE);
	ri.Cmd_AddCommand("r_mark", RM_Mark_f);
	rm_marks_clear(&marks);
	memset(mark_walls, 0, sizeof(mark_walls));
	mark_now = 0.0f;
	mark_tex = 0;   /* made with r_marks on, when a map loads or at a hit: off, the renderer holds nothing of the marks */
}

void
RM_Marks_Shutdown(void)
{
	ri.Cmd_RemoveCommand("r_mark");
	rm_marks_clear(&marks);
	rmb_marks_close();

	if (mark_tex)
	{
		rmb_texture_free(mark_tex);
		mark_tex = 0;
	}
}

void
RM_Marks_NewMap(void)
{
	rm_marks_clear(&marks);
	memset(mark_walls, 0, sizeof(mark_walls));
	mark_now = 0.0f;

	/* here, while the map loads, so that the first shot does not wait for it */
	if (r_marks && r_marks->value)
	{
		RM_MarkPicture();
	}
}

void
RM_Marks_Draw(const rm_view_t *view, const refdef_t *fd)
{
	long n;
	int i;

	mark_now = fd->time;

	if (!r_marks || !r_marks->value)
	{
		rm_marks_clear(&marks);   /* switched off: none is kept for later */
		return;
	}

	if (!rm_marks_expire(&marks, mark_now) || !mark_tex || !RM_GB_Raster() ||
		(RM_PresentationMode() == RM_PRES_RETRO))
	{
		return;
	}

	/* a wall that this view draws with detail gives its dents its plate */
	for (i = 0; i < RM_MARK_WALLS; i++)
	{
		if (!RM_Detail_Metal(mark_walls[i], marks.metal[i]))
		{
			marks.metal[i][0] = marks.metal[i][1] = marks.metal[i][2] = 0.0f;
		}
	}

	n = rm_marks_emit(&marks, mark_now, fd->vieworg, mark_verts, (long)(sizeof(mark_verts) / sizeof(mark_verts[0])));

	if (n > 0)
	{
		rmb_gbuf_marks(mark_verts, (unsigned long)n, mark_tex, RMB_SAMPLER(RMB_SMP_MIP, 1), view->mvp, &view->vp);
	}
}
