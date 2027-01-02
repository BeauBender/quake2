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
 * The pure part of ref_metal's MD5 models (TASK270, r_md5): the names of
 * a model's MD5 files and skins, the decision to draw the MD5 or fall
 * back to the MD2, the frame that stands for each MD2 frame and where
 * it goes, the normals of the points a texture
 * seam splits, the nearest light normal and the frame lerp. It needs the
 * C library and files/md5.h alone, so the unit suite links it as it ships
 * (tests/unit/test_rm_md5.c). rm_md5.c is the part that loads and draws.
 *
 * =======================================================================
 */

#ifndef SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5_H_
#define SRC_CLIENT_REFRESH_METAL_HEADER_RM_MD5_H_

#include <stddef.h>

#include "../../files/md5.h"

/* Why a model draws its MD2 (RM_MD5_OK: it draws the MD5). */
typedef enum
{
	RM_MD5_OK = 0,
	RM_MD5_NAME,       /* the model's name is not <dir>/<base>.md2, or the MD5 names do not fit */
	RM_MD5_NOMESH,     /* no md5mesh file */
	RM_MD5_NOANIM,     /* no md5anim file */
	RM_MD5_NODATA,     /* a file of no bytes */
	RM_MD5_TOOBIG,     /* a file over MD5_MAX_FILE, which is not read */
	RM_MD5_NOSCALE,    /* no md5scale file: few models have one, and the MD5 is drawn */
	RM_MD5_PARSE,      /* the parser refused a file, or the two disagree (md5_error_t says why) */
	RM_MD5_EMPTY,      /* no mesh */
	RM_MD5_FRAMES,     /* fewer animation frames than the MD2 has */
	RM_MD5_FEW,        /* fewer than three vertices, which the alias draw refuses */
	RM_MD5_VERTS,      /* more vertices than one alias draw holds */
	RM_MD5_TRIS,       /* more triangle indices than one alias draw holds */
	RM_MD5_SKIN,       /* no image for the MD2's first skin in the md5 directory */
	RM_MD5_NOMEM,      /* an allocation failed */
	RM_MD5_OWN,        /* not a model of the original game, and the MD5 is the re-release's (FIX575) */
	RM_MD5_PAINT       /* a skin that is not the original game's, and the MD5 is the re-release's (FIX577) */
} rm_md5_why_t;

/* A short text for each reason, never NULL. */
const char *rm_md5_why_text(rm_md5_why_t why);

/*
 * The name under which the filesystem finds name (FS_FOpenFile), as the
 * lists below have it: without "./", empty directories and a leading '/'.
 */
void rm_md5_clean(const char *name, char *out, size_t size);

/*
 * The MD5 files of the MD2 model md2 ("<dir>/<base>.md2"): into mesh,
 * anim and scale (size bytes each), "<dir>/md5/<base>.md5mesh",
 * ".md5anim" and ".md5scale". 1 when all fit; 0 (all empty) when md2 does
 * not end in ".md2" (any case), has an empty base, or a name does not fit.
 */
int rm_md5_paths(const char *md2, char *mesh, char *anim, char *scale, size_t size);

/*
 * Whether the re-release has an md5scale for the MD2 model md2. An
 * import made before import_md5 took them lacks it.
 */
int rm_md5_has_scale(const char *md2);

/*
 * A model's file by its bytes: the MD2's name (any case), the size and
 * rm_md5_sum of them. rm_md5_stock is every MD2 file of the original game,
 * its demo, its patch and the three packs that the re-release has an MD5
 * for; rm_md5_rerelease is that MD5, the mesh file with the animation file
 * behind it; rm_md5_images, by the image's own name, is every file the same
 * sources have for a skin of those MD2s, and the images beside the MD5s
 * (FIX577). Each ends with a NULL model (header/rm_md5files.h, which
 * scripts/md5-models.py makes; docs/runbook/FIX575.md).
 */
typedef struct
{
	const char *model;
	long size;
	unsigned long long sum;
} rm_md5_file_t;

extern const rm_md5_file_t rm_md5_stock[], rm_md5_rerelease[], rm_md5_images[];

/* 64-bit FNV-1a of len bytes: RM_MD5_SUM for sum, or what the bytes before them gave. */
#define RM_MD5_SUM 0xcbf29ce484222325ull
unsigned long long rm_md5_sum(unsigned long long sum, const void *data, long len);

/* Whether list has a file of this name, size and sum. */
int rm_md5_listed(const rm_md5_file_t *list, const char *model, long size, unsigned long long sum);

/*
 * Whether a file the filesystem gives len bytes for (negative: no such
 * file) is read: none, RM_MD5_NODATA or RM_MD5_TOOBIG, else RM_MD5_OK.
 */
rm_md5_why_t rm_md5_file_why(long len, rm_md5_why_t none);

/*
 * The MD5 skin of an MD2 skin: "<dir of md2>/md5/<base of skin><ext>",
 * where the base is the skin name's last component ('/' or '\\') without
 * its last extension. 1 when it fits; 0 (out empty) when the base is
 * empty, starts with '.', or holds a byte outside A-Z a-z 0-9 _ - .,
 * since the skin name comes from the model file.
 */
int rm_md5_skin_path(const char *md2, const char *skin, const char *ext, char *out, size_t size);

/*
 * The image file of an MD2 skin in the md5 directory: the first that has()
 * knows of rm_md5_skin_path's names with ".png" and ".tga". The two skins
 * of the tank commander are looked for as the re-release's "cskin" and
 * "cpain" first, and under their own last part ("skin", "pain") when it
 * has neither file. 1 when there is one; 0 (out empty) when not.
 */
int rm_md5_skin_file(const char *md2, const char *skin, int (*has)(const char *name), char *out, size_t size);

/*
 * The glow picture of a skin's image in the md5 directory (TASK424):
 * "<x>_glow<ext>" for the image "<x><ext>", the first that has() knows
 * with the image's own extension, then ".png", then ".tga". Its alpha
 * marks the texels that give light, its colour is the light they give.
 * 1 when there is one; 0 (out empty) when not, when the image's name has
 * no extension or an empty base, or when the name does not fit.
 */
int rm_md5_glow_file(const char *image, int (*has)(const char *name), char *out, size_t size);

/* Why a skin has no glow, or RM_GLOW_OK. */
typedef enum
{
	RM_GLOW_OK = 0,
	RM_GLOW_NOFILE,    /* no glow picture beside the skin's image */
	RM_GLOW_DAMAGED,   /* the picture did not load */
	RM_GLOW_SIZE       /* the picture is not the size of the skin's image */
} rm_glow_why_t;

/*
 * Whether the glow picture of a skin's image of skin_w by skin_h is
 * drawn: there is a file (has_file), it loaded, and its w by h is the
 * image's, so the model's texture coordinates fit it. The first reason
 * in the enum's order, else RM_GLOW_OK.
 */
rm_glow_why_t rm_md5_glow_why(int has_file, int loaded, int w, int h, int skin_w, int skin_h);
const char *rm_md5_glow_why_text(rm_glow_why_t why);

/*
 * Whether a parsed and paired model and animation can stand for an MD2
 * of md2_frames frames in one alias draw of at most vcap vertices and
 * icap indices (and 65535 vertices, the 16-bit index): RM_MD5_EMPTY,
 * RM_MD5_FRAMES, RM_MD5_FEW, RM_MD5_VERTS or RM_MD5_TRIS, in that order, else
 * RM_MD5_OK with *nverts and *nindices the totals over the meshes.
 */
rm_md5_why_t rm_md5_accept(const md5_model_t *model, const md5_anim_t *anim, int md2_frames, long vcap, long icap,
		long *nverts, long *nindices);

/* A box: the smallest and the largest x, y and z. */
typedef float rm_md5_box_t[2][3];

/* What stands for an MD2 frame: an animation frame, every joint of it moved by shift. */
typedef struct
{
	int frame;
	int fits;          /* rm_md5_place: the two boxes have one size */
	float shift[3];
} rm_md5_at_t;

/*
 * Frames whose pose the re-release keeps under another number: frame
 * first + i of the MD2 model, for i below count, is the animation's frame
 * to + i. Taken only for an MD2 of md2_frames frames, whose frames first
 * and first + count - 1 have these names, and an animation of md5_frames.
 */
typedef struct
{
	const char *model;
	int md2_frames, md5_frames;
	int first, count, to;
	const char *first_name, *last_name;
} rm_md5_range_t;

/* The re-release's (docs/runbook/TASK270.md), ended by a NULL model. */
extern const rm_md5_range_t rm_md5_ranges[];

/*
 * The animation frame of every MD2 frame into at[0 .. md2_frames - 1],
 * nothing moved: its own number, but for the frames a range of ranges
 * names. names is the first frame's name (16 bytes, the NUL not
 * promised), the next one's stride bytes on. md2_frames is at most
 * md5_frames (rm_md5_accept).
 */
void rm_md5_map(const rm_md5_range_t *ranges, const char *model, const char *names, size_t stride, int md2_frames,
		int md5_frames, rm_md5_at_t *at);

/* Whether the model skinned in that many frames is little enough work to do at load, to look where each goes. */
int rm_md5_place_ok(const md5_model_t *model, int frames);

/* The box of n vertices: three floats each, or an MD2 frame's four bytes at its scale and translate. */
void rm_md5_box(long n, const float *pos, rm_md5_box_t box);
void rm_md5_md2_box(long n, const unsigned char *v, const float *scale, const float *translate, rm_md5_box_t box);

/*
 * Where each of n frames goes, from the boxes of the MD2's frames and of
 * the animation frames at names: the re-release moved some poses as a
 * whole, and the game still puts the model where the MD2 has it. A frame
 * of the MD2's size (each axis within 3 units a side) that is more than 3
 * units off along an axis, and twice as far as the sizes differ, is moved
 * back along such axes. A frame between two that are moved goes halfway
 * between their shifts: on every axis when it has another size, else on
 * an axis both are moved along and it is not, when that brings it nearer
 * to its MD2's place. Every other frame stays. Neighbours are the frames
 * before and after by number, of whatever animation.
 */
void rm_md5_place(int n, const rm_md5_box_t *md2, const rm_md5_box_t *md5, rm_md5_at_t *at);

/*
 * What skinning one frame of the model costs, for the cache's bound on a
 * view (RM_MD5C_WORK, rm_md5cache.h): one for each vertex, each vertex's
 * weights (two vertices may name the same ones) and each triangle.
 */
unsigned long rm_md5_work(const md5_model_t *model);

/*
 * The model's triangles as one index list: each mesh's after the
 * vertices of the meshes before it, in the parser's order (the MD2's
 * winding: docs/runbook/TASK270.md), and each vertex's texture
 * coordinate. The index count, or -1 when icap or vcap is too small or
 * an index does not fit 16 bits.
 */
long rm_md5_indices(const md5_model_t *model, unsigned short *idx, long icap);
long rm_md5_uvs(const md5_model_t *model, float (*uv)[2], long vcap);

/*
 * The points of the model, found once at load. An md5mesh vertex has one
 * texture coordinate, so a point on a texture seam is stored as several
 * vertices with the same weights, and those are at the same place in
 * every frame. same[v] is the first vertex, over all the meshes, whose
 * weights (the count, and each one's joint, bias and position, in order)
 * equal v's: v itself for a vertex with no earlier copy. Vertices that
 * only meet in one pose have other weights and stay apart. The number of
 * points with two vertices or more, or -1 when vcap is too small, a vertex
 * does not fit 16 bits or an allocation (freed again) failed.
 */
long rm_md5_points(const md5_model_t *model, unsigned short *same, long vcap);

/*
 * A sheet drawn from both sides, once at load: its two sides have
 * vertices of the same weights, and with one normal a point one side would
 * be lit as the other. So a point where two vertices face opposite ways
 * (within 2.6 degrees), and where the triangles of the two sides reach two
 * points or more in common, becomes a point for each side, and one for the
 * vertices that face neither way (what the sheet stands on). Two faces
 * that only meet at an edge or a corner stay one point, and so does a
 * point of more than 64 vertices, which bounds what a file can make the
 * look cost. nrm is MD5_SkinMesh's normals in one pose, idx
 * rm_md5_indices' list, same comes from rm_md5_points. The number of
 * splits made, or -1 when an allocation (freed again) failed.
 */
long rm_md5_sides(long nv, const float *nrm, const unsigned short *idx, long nidx, unsigned short *same);

/*
 * One normal a point, for one frame: nrm (three floats a vertex) comes in
 * as MD5_SkinMesh left it, each vertex's normal over its own triangles,
 * and leaves with every vertex of a point holding the unit sum over the
 * triangles of all of them, weighted as MD5_SkinMesh weights them. Where
 * the sum cancels (two faces folded back to back) they all take the first
 * vertex's own. A vertex with no copy keeps its normal. pos is the frame's
 * positions, idx rm_md5_indices' list, same rm_md5_points' after
 * rm_md5_sides, sum nv entries of scratch, whatever they hold.
 */
void rm_md5_point_normals(long nv, const float *pos, const unsigned short *idx, long nidx, const unsigned short *same,
		float (*sum)[4], float *nrm);

/* The light normal (anorms.h, 0 to 161) nearest to n, by the largest dot product; 0 for a zero or non-finite n. */
int rm_md5_anorm(const float *n);

/*
 * The MD2 lerp of R_LerpVerts for skinned positions: out[i] = move +
 * old[i] * backv + cur[i] * frontv (three floats a vertex in cur and old),
 * move, frontv and backv from rm_alias_lerp_setup with a scale of 1 and a
 * translate of 0; a shell is pushed out along the current frame's normal
 * (curn) by RM_POWERSUIT_SCALE (4), as rm_alias_lerp does.
 */
void rm_md5_lerp(long n, const float *cur, const float *old, const float *curn, int shell, const float *move,
		const float *frontv, const float *backv, float (*out)[4]);

/* The G-buffer's light normal: n and on lerped by backlerp, unit length; n when the sum is near zero. */
void rm_md5_normal_lerp(const float *n, const float *on, float backlerp, float *out);

/*
 * Round heads and forearms (TASK438, r_md5_round; rm_md5round.c). The
 * round parts are the triangles whose three vertices hang most on a joint
 * that rm_md5_round_part names; no vertex, triangle or place of any model
 * is listed. An edge between two of them is cut at its middle, level after
 * level, and the vertices move by Loop's rule, in every frame from that
 * frame's own places, so no weight is made up. An edge is kept, uncut and
 * its two ends where the file has them, when its faces meet at more than
 * the hard angle in the bind pose, when one of its triangles is not of a
 * round part, and when it is the edge of one triangle or of more than two.
 * Vertices at one point (rm_md5_points) move as one, so no seam of the
 * texture opens; a new vertex has the texture coordinate halfway between
 * its edge's ends. Before the first cut the file's points are moved out,
 * so that the cut brings them back to where the file has them: a round
 * part does not shrink. The points where a round part ends are moved out
 * with them and put back exactly, so the part is round up to its end and
 * meets there what it met.
 */
#define RM_MD5_ROUND_LEVELS 2
#define RM_MD5_ROUND_HARD 0.5f               /* the cosine of the hard angle, 60 degrees */
#define RM_MD5_ROUND_FOLD (1.0f / 256.0f)   /* a joint's scale in a frame, up to which its part is folded away */

/*
 * Whether a joint of the model carries a round part, by the names in the
 * file, in any case: one with "head" in its name, and one with "lowerarm"
 * or "forearm" in it on which a joint hangs whose name ends in "hand".
 */
int rm_md5_round_part(const md5_model_t *model, int joint);

typedef struct
{
	long nin, nout;             /* the vertices before the cut and after it */
	unsigned short (*mid)[4];   /* of each new one: its edge's two ends and the two points across */
	long nfree, nfit;           /* the points that move, and with those that a frame moves out and puts back */
	unsigned short *at;         /* their first vertices, nfit, */
	long *first;                /* and where each one's neighbours start in nb, nfit + 1 entries */
	unsigned short *nb;
	long ncopy;
	unsigned short (*copy)[2];  /* a further vertex of a point that moves, and the point's first */
} rm_md5_round_level_t;

typedef struct
{
	long nfile;                 /* the file's vertices, which come first */
	long nverts, nindices;
	unsigned short *idx;        /* nindices */
	float (*uv)[2];             /* nverts */
	unsigned short *same;       /* nverts, as rm_md5_points and rm_md5_sides leave it */
	unsigned short *pt;         /* nverts: the first vertex at each vertex's place, which moves as it does */
	float *work;                /* room of a frame: three floats a vertex */
	unsigned short *joint;      /* nfile: the joint that holds most of each of the file's vertices */
	rm_md5_round_level_t level[RM_MD5_ROUND_LEVELS];
} rm_md5_round_t;

/*
 * The round shape of a model of nv vertices: pos is its bind pose (three
 * floats a vertex), idx and uv come from rm_md5_indices and rm_md5_uvs,
 * pt from rm_md5_points, same from rm_md5_sides. 1 with *r filled, for
 * rm_md5_round_free; 0 with *r zeroed, and the model is drawn as its file
 * has it, when nothing of it is round, when it would pass vcap vertices
 * (at most 65535) or icap indices, or when memory ends. The same model
 * gives the same shape.
 */
int rm_md5_round(const md5_model_t *model, const float *pos, const unsigned short *idx, long nidx,
		const float (*uv)[2], const unsigned short *pt, const unsigned short *same, long nv, long vcap, long icap,
		rm_md5_round_t *r);
void rm_md5_round_free(rm_md5_round_t *r);

/* what a frame of the round shape costs beyond the skinning of the file's vertices, in rm_md5_work's units: its
   vertices, its triangles twice (the normals of the move and of the light), and the neighbours that each pass reads */
unsigned long rm_md5_round_work(const rm_md5_round_t *r);

/*
 * One frame: in is the file's nfile vertices as skinned, out takes the
 * nverts of the round shape, tmp is room for as many (three floats each).
 * It allocates nothing, and uses r's own room: one frame at a time.
 */
void rm_md5_round_frame(const rm_md5_round_t *r, const float *in, float *out, float *tmp);

/*
 * A frame that folds a part away (rm_md5round.c). rm_md5_round_fold marks
 * in fold, nverts of them, the vertices that the frame's scales, one a
 * joint, fold away, and says how many of the file's they are: 0 for a
 * whole frame, which needs nothing more. Otherwise, after
 * rm_md5_round_frame and the round shape's normals, rm_md5_round_folded
 * gives the marked vertices their places and normals in out and nout: in
 * and nin are the file's nfile vertices as skinned and their normals, one
 * a point.
 */
long rm_md5_round_fold(const rm_md5_round_t *r, const float *scale, unsigned char *fold);
void rm_md5_round_folded(const rm_md5_round_t *r, const unsigned char *fold, const float *in, const float *nin, float *out,
		float *nout);

#endif
