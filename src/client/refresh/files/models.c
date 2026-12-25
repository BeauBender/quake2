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
 * The models file format
 *
 * =======================================================================
 */

#include <float.h>

#include "../ref_shared.h"
#include "surfbounds.h"

/*
 * The model load in progress (FIX135). Mod_ForName names a slot and loads
 * the file, and a loader refuses a bad model with Com_Error, which longjmps:
 * nothing after it runs, so the slot would stay named and empty (a
 * reconnect would get it back from the cache) and the file buffer would
 * leak. Mod_ForName records the load with Mod_LoadBegin and closes it with
 * Mod_LoadEnd. A load still open when the next Mod_ForName or Mod_FreeAll
 * runs was refused: Mod_LoadAbandon returns its slot, for the renderer to
 * free and clear (Mod_Free), and the file buffer, for ri.FS_FreeFile.
 * Keeping this here, not at each of the refusals, covers every loader
 * (BSP, alias, sprite) and the ones added later. ref_metal frees its
 * unfinished slots itself (RM_FreeUnfinished).
 */
static void *mod_loadslot;
static void *mod_loadbuf;
static void *mod_loadhunk;

void
Mod_LoadBegin(void *slot, void *buf)
{
	mod_loadslot = slot;
	mod_loadbuf = buf;
	mod_loadhunk = NULL;
}

void
Mod_LoadEnd(void)
{
	mod_loadslot = NULL;
	mod_loadbuf = NULL;
	mod_loadhunk = NULL;
}

/*
 * The alias and sprite loaders hold their hunk in a local until they
 * return it, and the skin lookups between Hunk_Begin and the return can
 * Com_Error (FIX140). They record it here for those calls (NULL after), so
 * Mod_ReclaimUnfinished frees it. The slot's extradata is still NULL then,
 * so the hunk is not freed twice.
 */
void
Mod_LoadHunk(void *hunk)
{
	mod_loadhunk = hunk;
}

/* the unfinished load's slot (NULL when none) and, in *buf, its file buffer */
void *
Mod_LoadAbandon(void **buf)
{
	void *slot = mod_loadslot;

	*buf = mod_loadbuf;
	Mod_LoadEnd();

	return slot;
}

/*
 * What the renderers run at the start of Mod_ForName and Mod_FreeAll: an
 * unfinished load's slot goes to mod_free (the renderer's Mod_Free, which
 * unmaps the hunk the load may have begun and clears the slot) and its file
 * buffer to free_file (ri.FS_FreeFile).
 */
void
Mod_ReclaimUnfinished(void (*mod_free)(void *slot), void (*free_file)(void *buf))
{
	void *buf;
	void *hunk = mod_loadhunk;
	void *slot = Mod_LoadAbandon(&buf);

	if (slot)
	{
		if (hunk)
		{
			Hunk_Free(hunk);
		}

		mod_free(slot);

		/* NULL while the file was still being read */
		if (buf)
		{
			free_file(buf);
		}
	}
}

/*
=================
Mod_LoadAliasModel/Mod_LoadMD2
=================
*/
void *
Mod_LoadMD2 (const char *mod_name, const void *buffer, int modfilelen,
	vec3_t mins, vec3_t maxs, struct image_s **skins, findimage_t find_image,
	modtype_t *type)
{
	dmdl_t		*pinmodel, *pheader;
	dtriangle_t	*pintri, *pouttri;
	dstvert_t	*pinst, *poutst;
	int		*pincmd, *poutcmd;
	void	*extradata;
	int		version;
	int		ofs_end;
	int		i, j;

	if (modfilelen < (int)sizeof(dmdl_t))
	{
		Com_Printf("%s: model %s is too small (%d bytes)\n",
				__func__, mod_name, modfilelen);
		return NULL;
	}

	pinmodel = (dmdl_t *)buffer;

	version = LittleLong (pinmodel->version);
	if (version != ALIAS_VERSION)
	{
		Com_Printf("%s: %s has wrong version number (%i should be %i)",
				__func__, mod_name, version, ALIAS_VERSION);
		return NULL;
	}

	ofs_end = LittleLong(pinmodel->ofs_end);
	if (ofs_end < 0 || ofs_end > modfilelen)
	{
		Com_Printf("%s: model %s file size(%d) too small, should be %d",
				__func__, mod_name, modfilelen, ofs_end);
		return NULL;
	}

	/* a refusal below frees the hunk: the caller gets NULL, no hunk (FIX135) */
	extradata = Hunk_Begin(modfilelen);
	pheader = Hunk_Alloc(ofs_end);

	// byte swap the header fields and sanity check
	for (i=0 ; i<sizeof(dmdl_t)/sizeof(int) ; i++)
		((int *)pheader)[i] = LittleLong (((int *)buffer)[i]);

	if (pheader->skinheight > MAX_LBM_HEIGHT)
	{
		Com_Printf("%s: model %s has a skin taller than %d",
				__func__, mod_name, MAX_LBM_HEIGHT);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_xyz <= 0)
	{
		Com_Printf("%s: model %s has no vertices",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_xyz > MAX_VERTS)
	{
		Com_Printf("%s: model %s has too many vertices",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_st <= 0)
	{
		Com_Printf("%s: model %s has no st vertices",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_tris <= 0)
	{
		Com_Printf("%s: model %s has no triangles",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_frames <= 0)
	{
		Com_Printf("%s: model %s has no frames",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

	if (pheader->num_skins > MAX_MD2SKINS)
	{
		Com_Printf("%s has too many skins (%i > %i), "
				"extra sprites will be ignored\n",
				mod_name, pheader->num_skins, MAX_MD2SKINS);
		pheader->num_skins = MAX_MD2SKINS;
	}

	/* validate inner offsets and sizes against ofs_end. 64 bit math
	   keeps count * size from overflowing. */
	if (pheader->num_skins < 0 || pheader->num_glcmds <= 0
		|| pheader->framesize < (int)(sizeof(daliasframe_t)
			+ (pheader->num_xyz - 1) * sizeof(dtrivertx_t)))
	{
		Com_Printf("%s: model %s has bad counts or frame size\n",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}

#define MD2_RANGE_BAD(ofs, cnt, size) \
	((ofs) < 0 || (long long)(ofs) + (long long)(cnt) * (long long)(size) > (long long)ofs_end)

	if (MD2_RANGE_BAD(pheader->ofs_skins, pheader->num_skins, MAX_SKINNAME)
		|| MD2_RANGE_BAD(pheader->ofs_st, pheader->num_st, sizeof(dstvert_t))
		|| MD2_RANGE_BAD(pheader->ofs_tris, pheader->num_tris, sizeof(dtriangle_t))
		|| MD2_RANGE_BAD(pheader->ofs_frames, pheader->num_frames, pheader->framesize)
		|| MD2_RANGE_BAD(pheader->ofs_glcmds, pheader->num_glcmds, sizeof(int)))
	{
		Com_Printf("%s: model %s has offsets outside of the file\n",
				__func__, mod_name);
		Hunk_Free(extradata);
		return NULL;
	}
#undef MD2_RANGE_BAD

	/* every region past the header and no two sharing a byte, the rule of
	   ref_metal's rm_md2_check (rm_regions_apart): a region over the header
	   puts the file's words back there, so a num_skins past MAX_MD2SKINS
	   comes back after the clamp above and the skin loop writes past
	   skins[]; two regions over each other leave a hunk unlike the file
	   (FIX412). The skins count is the clamped one, as many as are copied. */
	{
		long long ofs[5], bytes[5];
		int a, b;

		ofs[0] = pheader->ofs_skins;
		bytes[0] = (long long)pheader->num_skins * MAX_SKINNAME;
		ofs[1] = pheader->ofs_st;
		bytes[1] = (long long)pheader->num_st * sizeof(dstvert_t);
		ofs[2] = pheader->ofs_tris;
		bytes[2] = (long long)pheader->num_tris * sizeof(dtriangle_t);
		ofs[3] = pheader->ofs_frames;
		bytes[3] = (long long)pheader->num_frames * pheader->framesize;
		ofs[4] = pheader->ofs_glcmds;
		bytes[4] = (long long)pheader->num_glcmds * sizeof(int);

		for (a = 0; a < 5; a++)
		{
			int bad = ofs[a] < (long long)sizeof(dmdl_t);

			for (b = 0; !bad && b < a; b++)
			{
				bad = bytes[a] > 0 && bytes[b] > 0
					&& ofs[a] < ofs[b] + bytes[b]
					&& ofs[b] < ofs[a] + bytes[a];
			}

			if (bad)
			{
				Com_Printf("%s: model %s has a region that overlaps the header or another region\n",
						__func__, mod_name);
				Hunk_Free(extradata);
				return NULL;
			}
		}
	}

	//
	// load base s and t vertices (not used in gl version)
	//
	pinst = (dstvert_t *) ((byte *)pinmodel + pheader->ofs_st);
	poutst = (dstvert_t *) ((byte *)pheader + pheader->ofs_st);

	for (i=0 ; i<pheader->num_st ; i++)
	{
		poutst[i].s = LittleShort (pinst[i].s);
		poutst[i].t = LittleShort (pinst[i].t);
	}

	//
	// load triangle lists
	//
	pintri = (dtriangle_t *) ((byte *)pinmodel + pheader->ofs_tris);
	pouttri = (dtriangle_t *) ((byte *)pheader + pheader->ofs_tris);

	for (i=0 ; i<pheader->num_tris ; i++)
	{
		for (j=0 ; j<3 ; j++)
		{
			pouttri[i].index_xyz[j] = LittleShort (pintri[i].index_xyz[j]);
			pouttri[i].index_st[j] = LittleShort (pintri[i].index_st[j]);

			/* the software renderer indexes the frame's vertices and
			   the st list by them (FIX3) */
			if (pouttri[i].index_xyz[j] < 0
				|| pouttri[i].index_xyz[j] >= pheader->num_xyz
				|| pouttri[i].index_st[j] < 0
				|| pouttri[i].index_st[j] >= pheader->num_st)
			{
				Com_Printf("%s: model %s triangle %d has vertex %d and st %d (%d vertices, %d st)\n",
						__func__, mod_name, i, pouttri[i].index_xyz[j],
						pouttri[i].index_st[j], pheader->num_xyz, pheader->num_st);
				Hunk_Free(extradata);
				return NULL;
			}
		}
	}

	//
	// load the frames
	//
	for (i=0 ; i<pheader->num_frames ; i++)
	{
		daliasframe_t		*pinframe, *poutframe;

		pinframe = (daliasframe_t *) ((byte *)pinmodel
			+ pheader->ofs_frames + i * pheader->framesize);
		poutframe = (daliasframe_t *) ((byte *)pheader
			+ pheader->ofs_frames + i * pheader->framesize);

		memcpy (poutframe->name, pinframe->name, sizeof(poutframe->name));
		for (j=0 ; j<3 ; j++)
		{
			poutframe->scale[j] = LittleFloat (pinframe->scale[j]);
			poutframe->translate[j] = LittleFloat (pinframe->translate[j]);
		}
		// verts are all 8 bit, so no swapping needed
		memcpy (poutframe->verts, pinframe->verts,
			pheader->num_xyz*sizeof(dtrivertx_t));
	}

	//
	// load the glcmds
	//
	pincmd = (int *) ((byte *)pinmodel + pheader->ofs_glcmds);
	poutcmd = (int *) ((byte *)pheader + pheader->ofs_glcmds);
	for (i=0; i < pheader->num_glcmds; i++)
	{
		poutcmd[i] = LittleLong (pincmd[i]);
	}

	/* the renderers walk the stream until a count of 0 and index the
	   interpolated vertices by each vertex's third int (FIX3): every
	   command lies inside num_glcmds, a 0 ends the stream inside it, and
	   every vertex index is below num_xyz */
	for (i = 0, j = 1; ; j++)
	{
		long long count;

		if (i >= pheader->num_glcmds)
		{
			Com_Printf("%s: model %s command stream has no end in its %d ints\n",
					__func__, mod_name, pheader->num_glcmds);
			Hunk_Free(extradata);
			return NULL;
		}

		count = poutcmd[i];

		if (!count)
		{
			break;
		}

		if (count < 0)
		{
			count = -count;
		}

		if (count > (pheader->num_glcmds - i - 1) / 3)
		{
			Com_Printf("%s: model %s command %d at %d has %lld vertices, past the %d ints of its stream\n",
					__func__, mod_name, j, i, count, pheader->num_glcmds);
			Hunk_Free(extradata);
			return NULL;
		}

		for (i++; count > 0; count--, i += 3)
		{
			if (poutcmd[i + 2] < 0 || poutcmd[i + 2] >= pheader->num_xyz)
			{
				Com_Printf("%s: model %s command %d names vertex %d (%d vertices)\n",
						__func__, mod_name, j, poutcmd[i + 2], pheader->num_xyz);
				Hunk_Free(extradata);
				return NULL;
			}
		}
	}

	if (poutcmd[pheader->num_glcmds-1] != 0)
	{
		Com_Printf("%s: Entity %s has possible last element issues with %d verts.\n",
			__func__, mod_name, poutcmd[pheader->num_glcmds-1]);
	}

	// register all skins; a refusal in find_image frees the hunk (FIX140)
	Mod_LoadHunk(extradata);
	memcpy ((char *)pheader + pheader->ofs_skins, (char *)pinmodel + pheader->ofs_skins,
		pheader->num_skins*MAX_SKINNAME);
	for (i=0 ; i<pheader->num_skins ; i++)
	{
		skins[i] = find_image((char *)pheader + pheader->ofs_skins + i*MAX_SKINNAME,
			it_skin);
	}

	Mod_LoadHunk(NULL);

	*type = mod_alias;

	mins[0] = -32;
	mins[1] = -32;
	mins[2] = -32;
	maxs[0] = 32;
	maxs[1] = 32;
	maxs[2] = 32;

	return extradata;
}

/*
==============================================================================

SPRITE MODELS

==============================================================================
*/

/*
=================
Mod_LoadSP2

support for .sp2 sprites
=================
*/
void *
Mod_LoadSP2 (const char *mod_name, const void *buffer, int modfilelen,
	struct image_s **skins, findimage_t find_image, modtype_t *type)
{
	dsprite_t *sprin, *sprout;
	void	*extradata;
	int i;

	sprin = (dsprite_t *)buffer;
	/* a refusal below frees the hunk: the caller gets NULL, no hunk (FIX135) */
	extradata = Hunk_Begin(modfilelen);
	sprout = Hunk_Alloc(modfilelen);

	sprout->ident = LittleLong(sprin->ident);
	sprout->version = LittleLong(sprin->version);
	sprout->numframes = LittleLong(sprin->numframes);

	if (sprout->version != SPRITE_VERSION)
	{
		Com_Printf("%s has wrong version number (%i should be %i)",
				mod_name, sprout->version, SPRITE_VERSION);
		Hunk_Free(extradata);
		return NULL;
	}

	if (sprout->numframes > MAX_MD2SKINS)
	{
		Com_Printf("%s has too many frames (%i > %i), "
				"extra frames will be ignored\n",
				mod_name, sprout->numframes, MAX_MD2SKINS);
		sprout->numframes = MAX_MD2SKINS;
	}

	/* byte swap everything */
	Mod_LoadHunk(extradata);

	for (i = 0; i < sprout->numframes; i++)
	{
		sprout->frames[i].width = LittleLong(sprin->frames[i].width);
		sprout->frames[i].height = LittleLong(sprin->frames[i].height);
		sprout->frames[i].origin_x = LittleLong(sprin->frames[i].origin_x);
		sprout->frames[i].origin_y = LittleLong(sprin->frames[i].origin_y);
		memcpy(sprout->frames[i].name, sprin->frames[i].name, MAX_SKINNAME);

		skins[i] = find_image((char *)sprout->frames[i].name, it_sprite);
	}

	Mod_LoadHunk(NULL);

	*type = mod_sprite;

	return extradata;
}

/*
=================
Mod_ReLoad

Reload images in SP2/MD2 (mark registration_sequence)
=================
*/
int
Mod_ReLoadSkins(struct image_s **skins, findimage_t find_image, void *extradata,
	modtype_t type)
{
	if (type == mod_sprite)
	{
		dsprite_t	*sprout;
		int	i;

		sprout = (dsprite_t *)extradata;
		for (i=0; i < sprout->numframes; i++)
		{
			skins[i] = find_image(sprout->frames[i].name, it_sprite);
		}
		return sprout->numframes;
	}
	else if (type == mod_alias)
	{
		dmdl_t *pheader;
		int	i;

		pheader = (dmdl_t *)extradata;
		for (i=0; i < pheader->num_skins; i++)
		{
			skins[i] = find_image ((char *)pheader + pheader->ofs_skins + i*MAX_SKINNAME, it_skin);
		}
		return  pheader->num_frames;
	}
	/* Unknow format, no images associated with it */
	return 0;
}

/*
=================
Mod_SetParent
=================
*/
static void
Mod_SetParent(mnode_t *node, mnode_t *parent)
{
	node->parent = parent;
	if (node->contents != CONTENTS_NODE)
	{
		return;
	}

	Mod_SetParent (node->children[0], node);
	Mod_SetParent (node->children[1], node);
}

/*
=================
Mod_NumberLeafs
=================
*/
static void
Mod_NumberLeafs(mleaf_t *leafs, mnode_t *node, int *r_leaftovis, int *r_vistoleaf,
	int *numvisleafs)
{
	if (node->contents != CONTENTS_NODE)
	{
		mleaf_t *leaf;
		int leafnum;

		leaf = (mleaf_t *)node;
		leafnum = leaf - leafs;
		if (leaf->contents & CONTENTS_SOLID)
		{
			return;
		}

		r_leaftovis[leafnum] = *numvisleafs;
		r_vistoleaf[*numvisleafs] = leafnum;
		(*numvisleafs) ++;
		return;
	}

	Mod_NumberLeafs(leafs, node->children[0], r_leaftovis, r_vistoleaf,
		numvisleafs);
	Mod_NumberLeafs(leafs, node->children[1], r_leaftovis, r_vistoleaf,
		numvisleafs);
}

/*
 * The deepest path from a root of the node graph to a leaf, counted in
 * nodes, as in the collision model's check. The deepest stock map
 * (strike.bsp) is 79 nodes deep. Mod_SetParent, Mod_NumberLeafs and each
 * renderer's world walk recurse once per level, so this also bounds
 * their stack.
 */
#define MAX_NODE_DEPTH 1024

/*
 * Checks that the node graph in the lump is a forest before anything
 * walks it: no node or leaf is the child of two nodes (or twice of one),
 * every node is reached from a node that is nobody's child (the world
 * and the submodel head nodes; a node that is not lies on a cycle), and
 * no path from such a root holds more than MAX_NODE_DEPTH nodes. The walk
 * keeps its own stack. Returns NULL for a forest, else what is wrong,
 * with the child, node or leaf number (as the lump writes a child) in
 * *bad.
 */
/*
 * The renderers' walks tell a leaf from a node by its contents, so a
 * leaf whose contents read as CONTENTS_NODE would be walked as a node.
 * Returns the first such leaf, or -1.
 */
static int
Mod_LeafReadsAsNode(const mleaf_t *leafs, int numleafs)
{
	int i;

	for (i = 0; i < numleafs; i++)
	{
		if (leafs[i].contents == CONTENTS_NODE)
		{
			return i;
		}
	}

	return -1;
}

static const char *
Mod_CheckNodeTree(const dnode_t *in, int count, int numleafs, int *bad)
{
	/* 0: nobody's child, 1: has a parent, 2: reached from a root */
	static byte nodemark[MAX_MAP_NODES];
	static byte leafmark[MAX_MAP_LEAFS];
	/* node and depth; each level holds at most one waiting node, the
	   deepest two */
	static int stack[MAX_NODE_DEPTH + 1][2];
	int i, j;

	*bad = count;

	if ((count < 1) || (count > MAX_MAP_NODES) ||
		(numleafs < 0) || (numleafs > MAX_MAP_LEAFS))
	{
		return "node or leaf count";
	}

	memset(nodemark, 0, count);
	memset(leafmark, 0, numleafs);

	for (i = 0; i < count; i++)
	{
		for (j = 0; j < 2; j++)
		{
			int child = LittleLong(in[i].children[j]);
			byte *mark;

			*bad = child;

			if ((child >= count) || (child < -numleafs))
			{
				return "child out of range";
			}

			mark = (child >= 0) ? &nodemark[child] : &leafmark[-1 - child];

			if (*mark)
			{
				return "child with a second parent";
			}

			*mark = 1;
		}
	}

	for (i = 0; i < count; i++)
	{
		int sp = 0;

		if (nodemark[i])
		{
			continue;
		}

		stack[sp][0] = i;
		stack[sp][1] = 1;
		sp++;

		while (sp > 0)
		{
			int node, depth;

			sp--;
			node = stack[sp][0];
			depth = stack[sp][1];
			nodemark[node] = 2;

			for (j = 0; j < 2; j++)
			{
				int child = LittleLong(in[node].children[j]);

				if (child < 0)
				{
					continue;
				}

				if ((depth >= MAX_NODE_DEPTH) || (sp > MAX_NODE_DEPTH))
				{
					*bad = child;
					return "path too deep at";
				}

				stack[sp][0] = child;
				stack[sp][1] = depth + 1;
				sp++;
			}
		}
	}

	for (i = 0; i < count; i++)
	{
		if (nodemark[i] != 2)
		{
			*bad = i;
			return "cycle through node";
		}
	}

	return NULL;
}

/*
=================
Mod_LoadNodes
=================
*/
void
Mod_LoadNodes(const char *name, cplane_t *planes, int numplanes, mleaf_t *leafs,
	int numleafs, mnode_t **nodes, int *numnodes, const byte *mod_base,
	const lump_t *l)
{
	int	r_leaftovis[MAX_MAP_LEAFS], r_vistoleaf[MAX_MAP_LEAFS];
	int	i, count, numvisleafs, bad;
	const char *why;
	dnode_t	*in;
	mnode_t	*out;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc(count * sizeof(*out));

	*nodes = out;
	*numnodes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		int j, planenum;

		for (j = 0; j < 3; j++)
		{
			out->minmaxs[j] = LittleShort(in->mins[j]);
			out->minmaxs[3 + j] = LittleShort(in->maxs[j]);
		}

		planenum = LittleLong(in->planenum);
		if (planenum  < 0 || planenum >= numplanes)
		{
			Com_Error(ERR_DROP, "%s: Incorrect %d < %d planenum.",
					__func__, planenum, numplanes);
		}
		out->plane = planes + planenum;

		out->firstsurface = LittleShort(in->firstface);
		out->numsurfaces = LittleShort(in->numfaces);
		out->contents = CONTENTS_NODE; /* differentiate from leafs */

		for (j = 0; j < 2; j++)
		{
			int leafnum;

			leafnum = LittleLong(in->children[j]);

			if (leafnum >= 0)
			{
				if (leafnum  < 0 || leafnum >= *numnodes)
				{
					Com_Error(ERR_DROP, "%s: Incorrect %d nodenum as leaf.",
							__func__, leafnum);
				}

				out->children[j] = *nodes + leafnum;
			}
			else
			{
				leafnum = -1 - leafnum;
				if (leafnum  < 0 || leafnum >= numleafs)
				{
					Com_Error(ERR_DROP, "%s: Incorrect %d leafnum.",
							__func__, leafnum);
				}

				out->children[j] = (mnode_t *)(leafs + leafnum);
			}
		}
	}

	why = Mod_CheckNodeTree((const dnode_t *)(mod_base + l->fileofs), count,
		numleafs, &bad);

	if (why)
	{
		Com_Error(ERR_DROP, "%s: node graph of %s is not a tree: %s %d",
				__func__, name, why, bad);
	}

	bad = Mod_LeafReadsAsNode(leafs, numleafs);

	if (bad >= 0)
	{
		Com_Error(ERR_DROP, "%s: leaf %d of %s has the node contents",
				__func__, bad, name);
	}

	Mod_SetParent(*nodes, NULL); /* sets nodes and leafs */

	numvisleafs = 0;
	Mod_NumberLeafs (leafs, *nodes, r_leaftovis, r_vistoleaf, &numvisleafs);
}

/*
=================
Mod_LoadVisibility
=================
*/
void
Mod_LoadVisibility (dvis_t **vis, const byte *mod_base, const lump_t *l)
{
	dvis_t	*out;
	int	i;

	if (!l->filelen)
	{
		*vis = NULL;
		return;
	}

	out = Hunk_Alloc(l->filelen);
	*vis = out;
	memcpy(out, mod_base + l->fileofs, l->filelen);

	out->numclusters = LittleLong(out->numclusters);

	for (i = 0; i < out->numclusters; i++)
	{
		out->bitofs[i][0] = LittleLong(out->bitofs[i][0]);
		out->bitofs[i][1] = LittleLong(out->bitofs[i][1]);
	}
}

/*
=================
Mod_LoadVertexes

extra for skybox
=================
*/
void
Mod_LoadVertexes(const char *name, mvertex_t **vertexes, int *numvertexes,
	const byte *mod_base, const lump_t *l, int extra)
{
	dvertex_t	*in;
	mvertex_t	*out;
	int	i, count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));

	/*
	 * FIXME: Recheck with soft render
	 * Fix for the problem where the games dumped core
	 * when changing levels.
	 */
	memset(out, 0, (count + extra) * sizeof(*out));

	*vertexes = out;
	*numvertexes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->position[0] = LittleFloat(in->point[0]);
		out->position[1] = LittleFloat(in->point[1]);
		out->position[2] = LittleFloat(in->point[2]);
	}
}

/*
=================
Mod_LoadLighting
=================
*/
void
Mod_LoadLighting(byte **lightdata, const byte *mod_base, const lump_t *l)
{
	int	size;

	if (!l->filelen)
	{
		*lightdata = NULL;
		return;
	}

	size = l->filelen;
	*lightdata = Hunk_Alloc(size);
	memcpy(*lightdata, mod_base + l->fileofs, size);
}

/*
=================
Mod_LoadTexinfo

extra for skybox in soft render
=================
*/
void
Mod_LoadTexinfo(const char *name, mtexinfo_t **texinfo, int *numtexinfo,
	const byte *mod_base, const lump_t *l, findimage_t find_image,
	struct image_s *notexture, int extra)
{
	texinfo_t *in;
	mtexinfo_t *out, *step;
	int 	i, count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));

	*texinfo = out;
	*numtexinfo = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		struct image_s *image;
		int j, next;

		for (j = 0; j < 4; j++)
		{
			out->vecs[0][j] = LittleFloat(in->vecs[0][j]);
			out->vecs[1][j] = LittleFloat(in->vecs[1][j]);
		}

		out->flags = LittleLong (in->flags);

		next = LittleLong (in->nexttexinfo);
		if (next > 0)
		{
			out->next = *texinfo + next;
		}
		else
		{
			/*
			 * Fix for the problem where the game
			 * domed core when loading a new level.
			 */
			out->next = NULL;
		}

		image = GetTexImage(in->texture, find_image);
		if (!image)
		{
			Com_Printf("%s: Couldn't load %s\n",
				__func__, in->texture);
			image = notexture;
		}

		out->image = image;
	}

	// count animation frames
	for (i=0 ; i<count ; i++)
	{
		out = (*texinfo) + i;
		out->numframes = 1;
		for (step = out->next ; step && step != out ; step=step->next)
		{
			out->numframes++;
		}
	}
}

/*
=================
Mod_LoadEdges

extra is used for skybox, which adds 6 surfaces
=================
*/
void
Mod_LoadEdges(const char *name, medge_t **edges, int *numedges,
	const byte *mod_base, const lump_t *l, int extra)
{
	dedge_t *in;
	medge_t *out;
	int 	i, count;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra) * sizeof(*out));

	*edges = out;
	*numedges = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		out->v[0] = (unsigned short)LittleShort(in->v[0]);
		out->v[1] = (unsigned short)LittleShort(in->v[1]);
	}
}

/*
=================
Mod_LoadPlanes

extra is used for skybox, which adds 6 surfaces
=================
*/
void
Mod_LoadPlanes(const char *name, cplane_t **planes, int *numplanes,
	const byte *mod_base, const lump_t *l, int extra)
{
	int i;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	// FIXME: why double of count
	out = Hunk_Alloc((count * 2 + extra) * sizeof(*out));

	*planes = out;
	*numplanes = count;

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		int bits, j;

		bits = 0;
		for (j=0 ; j<3 ; j++)
		{
			out->normal[j] = LittleFloat (in->normal[j]);
			if (out->normal[j] < 0)
				bits |= 1<<j;
		}

		out->dist = LittleFloat (in->dist);
		out->type = LittleLong (in->type);
		out->signbits = bits;
	}
}

/*
=================
Mod_LoadSurfedges
=================
*/
void
Mod_LoadSurfedges(const char *name, int **surfedges, int *numsurfedges,
	const byte *mod_base, const lump_t *l, int extra)
{
	int		i, count;
	dsurfedge_t	*in;
	int		*out;

	in = (void *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		Com_Error(ERR_DROP, "%s: funny lump size in %s",
				__func__, name);
	}

	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc((count + extra)*sizeof(*out));	// extra for skybox

	*surfedges = out;
	*numsurfedges = count;

	for ( i=0 ; i<count ; i++)
		out[i] = LittleLong (in[i].edge);
}

/*
=================
Mod_CalcLumpHunkSize

calculate the size that Hunk_Alloc(), called by Mod_Load*() from Mod_LoadBrushModel(),
will use (=> includes its padding), so we'll know how big the hunk needs to be
extra is used for skybox, which adds 6 surfaces
=================
*/
long long
Mod_CalcLumpHunkSize(const lump_t *l, int inSize, int outSize, int extra)
{
	if (l->filelen % inSize)
	{
		// Mod_Load*() will error out on this because of "funny size"
		// don't error out here because in Mod_Load*() it can print the functionname
		// (=> tells us what kind of lump) before shutting down the game
		return 0;
	}

	// a lump can be as long as the file, so an int does not hold every size (FIX17)
	long long count = l->filelen / inSize + extra;
	long long size = count * outSize;

	// round to cacheline, like Hunk_Alloc() does
	size = (size + 31) & ~31;
	return size;
}

/*
 * Cuts a warped polygon in two along an axial 64 unit boundary, when one
 * leaves more than 8 units of it on both sides. False when it is a piece
 * already. verts has room for one vertex more than numverts, at most
 * MOD_MAX_WARP_EDGES; front and back have room for MOD_MAX_WARP_SPLIT.
 * gl1 and gl3 cut with it, and Mod_CalcFacesHunkSize counts with it, so
 * that the hunk has room for exactly the pieces they make (FIX17).
 */
qboolean
Mod_SplitWarp(int numverts, float *verts, vec3_t *front, int *numfront,
	vec3_t *back, int *numback)
{
	const float side = 64.0f;
	/* with 9999 here a polygon wholly beyond that was cut at the same place without end */
	vec3_t mins = {FLT_MAX, FLT_MAX, FLT_MAX}, maxs = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
	float dist[MOD_MAX_WARP_EDGES + 1];
	float m, frac;
	float *v;
	int i, j, k, f, b;

	for (i = 0, v = verts; i < numverts; i++)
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
		m = side * floor(m / side + 0.5);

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
		VectorCopy(verts, v);

		f = b = 0;
		v = verts;

		for (j = 0; j < numverts; j++, v += 3)
		{
			if (dist[j] >= 0)
			{
				VectorCopy(v, front[f]);
				f++;
			}

			if (dist[j] <= 0)
			{
				VectorCopy(v, back[b]);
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

		*numfront = f;
		*numback = b;
		return true;
	}

	return false;
}

/* what Mod_CalcFacesHunkSize counts */
typedef struct
{
	int polysize, vertsize;
	long long size;
	qboolean refused; /* the loader refuses the map at this face */
} modfaces_t;

/* a glpoly_t has room for 4 vertices; rounded as Hunk_Alloc does */
static void
Mod_CountPoly(modfaces_t *c, int numverts)
{
	c->size += (c->polysize + (long long)(numverts - 4) * c->vertsize + 31) & ~31;
}

/* the pieces of a warped face, in the order R_SubdividePolygon makes them */
static void
Mod_CountWarp(modfaces_t *c, int numverts, float *verts)
{
	vec3_t front[MOD_MAX_WARP_SPLIT], back[MOD_MAX_WARP_SPLIT];
	int f, b;

	if (numverts > MOD_MAX_WARP_EDGES)
	{
		c->refused = true;
	}

	/* enough is counted, and a face can have pieces without number */
	if (c->refused || (c->size > MOD_MAX_HUNK))
	{
		return;
	}

	if (Mod_SplitWarp(numverts, verts, front, &f, back, &b))
	{
		Mod_CountWarp(c, f, front[0]);
		Mod_CountWarp(c, b, back[0]);
		return;
	}

	/* one more in the center, and the first again as the last */
	Mod_CountPoly(c, numverts + 2);
}

/*
 * The part of the hunk that Mod_LoadFaces takes in gl1 and gl3: the
 * surfaces, and a polygon for each face or for each piece of a warped one.
 * It stops at a face that Mod_LoadFaces refuses, and past MOD_MAX_HUNK. After
 * Mod_CheckFaceEdges. (Until FIX17 a warped face was taken for 48 KB.)
 */
long long
Mod_CalcFacesHunkSize(const byte *mod_base, const dheader_t *header, int surfsize,
	int polysize, int vertsize)
{
	const lump_t *fl = &header->lumps[LUMP_FACES], *tl = &header->lumps[LUMP_TEXINFO];
	const dface_t *in = (const dface_t *)(mod_base + fl->fileofs);
	const texinfo_t *tex = (const texinfo_t *)(mod_base + tl->fileofs);
	const dsurfedge_t *surfedges = (const dsurfedge_t *)(mod_base + header->lumps[LUMP_SURFEDGES].fileofs);
	const dedge_t *edges = (const dedge_t *)(mod_base + header->lumps[LUMP_EDGES].fileofs);
	const dvertex_t *vertexes = (const dvertex_t *)(mod_base + header->lumps[LUMP_VERTEXES].fileofs);
	int count = fl->filelen / sizeof(*in), numtexinfo = tl->filelen / sizeof(*tex);
	modfaces_t c = {polysize, vertsize, Mod_CalcLumpHunkSize(fl, sizeof(*in), surfsize, 0), false};
	int i, j;

	if (fl->filelen % sizeof(*in))
	{
		return 0; /* refused before anything is taken for it */
	}

	for (; (count > 0) && !c.refused && (c.size <= MOD_MAX_HUNK); count--, in++)
	{
		vec3_t verts[MOD_MAX_WARP_EDGES + 1];
		int numedges = LittleShort(in->numedges);
		int ti = LittleShort(in->texinfo);

		if ((ti < 0) || (ti >= numtexinfo))
		{
			break;
		}

		if (!(LittleLong(tex[ti].flags) & SURF_WARP))
		{
			Mod_CountPoly(&c, numedges);
			continue;
		}

		if (!Mod_WarpEdgesOk(numedges))
		{
			break;
		}

		for (i = 0; i < numedges; i++)
		{
			int e = LittleLong(surfedges[LittleLong(in->firstedge) + i].edge);
			int v = (unsigned short)LittleShort((e > 0) ? edges[e].v[0] : edges[-e].v[1]);

			for (j = 0; j < 3; j++)
			{
				verts[i][j] = LittleFloat(vertexes[v].point[j]);
			}
		}

		Mod_CountWarp(&c, numedges, verts[0]);
	}

	return c.size;
}

/*
 * The sum of a map's hunk is one that Hunk_Begin may be asked for, or
 * false with why: it ends the program when it cannot have the memory.
 */
qboolean
Mod_CheckHunkSize(long long size, char *why, size_t whysize)
{
	if (size > MOD_MAX_HUNK)
	{
		snprintf(why, whysize, "the map takes %lld bytes of memory, more than %d", size, MOD_MAX_HUNK);
		return false;
	}

	return true;
}

/*
 * The first 4 bytes of a model file, which say what it is. FS_LoadFile
 * gives a buffer of the file's length and one byte, so a shorter file is
 * refused here (FIX17, D7); of an empty one it gives none.
 */
int
Mod_FileId(const char *name, const void *buf, int len)
{
	if (len < (int)sizeof(int))
	{
		Com_Error(ERR_DROP, "%s: %s is too short", __func__, name);
	}

	return LittleLong(*(const int *)buf);
}

/*
===============
Mod_PointInLeaf
===============
*/
mleaf_t *
Mod_PointInLeaf(const vec3_t p, mnode_t *node)
{
	if (!node)
	{
		Com_Error(ERR_DROP, "%s: bad node.", __func__);
		return NULL;
	}

	while (1)
	{
		float d;
		cplane_t *plane;

		if (node->contents != CONTENTS_NODE)
		{
			return (mleaf_t *)node;
		}

		plane = node->plane;
		d = DotProduct(p, plane->normal) - plane->dist;

		if (d > 0)
		{
			node = node->children[0];
		}
		else
		{
			node = node->children[1];
		}
	}

	return NULL; /* never reached */
}

/*
 * The BSP checks every renderer's Mod_LoadBrushModel runs before it reads
 * a lump (FIX118, from ref_metal's RM_Check*). They read the file in place
 * (the header swapped, the lumps as stored) and change nothing. Each
 * returns true when the map passes, or false with the reason in why, and
 * the caller refuses the map (Com_Error, or ref_metal's RM_Refuse), as
 * Mod_LoadNodes refuses on Mod_CheckNodeTree's reason. Mod_CheckLumps
 * runs first: the other three rely on every lump being inside the file.
 */

/* [first, first + count) inside [0, total], with no overflow */
static qboolean
Mod_RangeOk(long first, long count, long total)
{
	return (first >= 0) && (count >= 0) && (total >= 0) && (first <= total) &&
		(count <= total - first);
}

/* the lump's record count at most limit, or false with why */
static qboolean
Mod_LumpCountOk(const dheader_t *header, int lump, size_t size, long limit,
	const char *what, char *why, size_t whysize)
{
	long count = (long)((size_t)header->lumps[lump].filelen / size);

	if (count > limit)
	{
		snprintf(why, whysize, "%ld %s, more than %ld", count, what, limit);
		return false;
	}

	return true;
}

/* the next texinfo of an animation chain, or -1 at its end */
static long
Mod_TexinfoNext(const int *next, long i)
{
	return next[i] > 0 ? next[i] : -1;
}

/*
 * Every lump inside the file (at any offset: the records are packed,
 * files.h), the counts the loaders size their arrays by inside the limits,
 * the lighting inside its limit, the texinfo names terminated and their
 * animation chains bounded (Mod_LoadTexinfo prints the name with %s and
 * walks nexttexinfo).
 */
qboolean
Mod_CheckLumps(const byte *mod_base, const dheader_t *header, int len,
	char *why, size_t whysize)
{
	static int next[MAX_MAP_TEXINFO];
	const lump_t *l;
	long i, step, steps, count;

	if (len < (int)sizeof(dheader_t))
	{
		snprintf(why, whysize, "%d bytes, too short for a BSP header", len);
		return false;
	}

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		l = &header->lumps[i];

		if (!Mod_RangeOk(l->fileofs, l->filelen, len))
		{
			snprintf(why, whysize, "lump %ld (%d bytes at %d) is not inside the %d bytes of the file",
				i, l->filelen, l->fileofs, len);
			return false;
		}
	}

	if (!Mod_LumpCountOk(header, LUMP_NODES, sizeof(dnode_t), MAX_MAP_NODES, "nodes", why, whysize) ||
		!Mod_LumpCountOk(header, LUMP_PLANES, sizeof(dplane_t), MAX_MAP_PLANES, "planes", why, whysize) ||
		!Mod_LumpCountOk(header, LUMP_VERTEXES, sizeof(dvertex_t), MAX_MAP_VERTS, "vertices", why, whysize) ||
		!Mod_LumpCountOk(header, LUMP_EDGES, sizeof(dedge_t), MAX_MAP_EDGES, "edges", why, whysize) ||
		!Mod_LumpCountOk(header, LUMP_SURFEDGES, sizeof(int), MAX_MAP_SURFEDGES, "surfedges", why, whysize) ||
		!Mod_LumpCountOk(header, LUMP_LEAFFACES, sizeof(short), MAX_MAP_LEAFFACES, "leaf faces", why, whysize))
	{
		return false;
	}

	if (header->lumps[LUMP_LIGHTING].filelen > MAX_MAP_LIGHTING)
	{
		snprintf(why, whysize, "%d bytes of lighting, more than %d",
			header->lumps[LUMP_LIGHTING].filelen, MAX_MAP_LIGHTING);
		return false;
	}

	l = &header->lumps[LUMP_TEXINFO];

	if ((l->filelen % sizeof(texinfo_t)) == 0)
	{
		const texinfo_t *in = (const texinfo_t *)(mod_base + l->fileofs);

		if (!Mod_LumpCountOk(header, LUMP_TEXINFO, sizeof(texinfo_t), MAX_MAP_TEXINFO,
				"texinfos", why, whysize))
		{
			return false;
		}

		count = (long)((size_t)l->filelen / sizeof(texinfo_t));

		for (i = 0; i < count; i++)
		{
			if (!memchr(in[i].texture, 0, sizeof(in[i].texture)))
			{
				snprintf(why, whysize, "texinfo %ld has an unterminated texture name", i);
				return false;
			}

			next[i] = LittleLong(in[i].nexttexinfo);

			if (next[i] >= count)
			{
				snprintf(why, whysize, "a texinfo animation chain leaves the lump or never ends");
				return false;
			}
		}

		/* Mod_LoadTexinfo's count loop: from each texinfo until the chain ends or comes back */
		for (i = 0; i < count; i++)
		{
			for (step = Mod_TexinfoNext(next, i), steps = 0; (step != -1) && (step != i);
				step = Mod_TexinfoNext(next, step))
			{
				if (++steps > count)
				{
					snprintf(why, whysize, "a texinfo animation chain leaves the lump or never ends");
					return false;
				}
			}
		}
	}

	return true;
}

/*
 * The visibility lump: its size inside the limit, room in it for the
 * numclusters (at most MAX_MAP_LEAFS) offset pairs, and each PVS and PHS
 * offset inside it (Mod_LoadVisibility swaps them in place, the draw
 * decompresses from them).
 */
qboolean
Mod_CheckVis(const byte *mod_base, const dheader_t *header, char *why, size_t whysize)
{
	const lump_t *l = &header->lumps[LUMP_VISIBILITY];
	const dvis_t *vis;
	long numclusters, i;

	if (!l->filelen)
	{
		return true;
	}

	if ((l->filelen > MAX_MAP_VISIBILITY) || (l->filelen < 4))
	{
		snprintf(why, whysize, "%d bytes of visibility", l->filelen);
		return false;
	}

	vis = (const dvis_t *)(mod_base + l->fileofs);
	numclusters = LittleLong(vis->numclusters);

	if ((numclusters < 0) || (numclusters > MAX_MAP_LEAFS) ||
		(numclusters > (l->filelen - 4) / 8))
	{
		snprintf(why, whysize, "visibility of %ld clusters in %d bytes", numclusters, l->filelen);
		return false;
	}

	for (i = 0; i < 2 * numclusters; i++)
	{
		long bitofs = LittleLong(vis->bitofs[i / 2][i % 2]);

		if (!Mod_RangeOk(bitofs, 0, l->filelen))
		{
			snprintf(why, whysize, "cluster %ld has its visibility at %ld, outside %d bytes",
				i / 2, bitofs, l->filelen);
			return false;
		}
	}

	return true;
}

/*
 * The nodes: at least one, model 0's head one of them, a tree from node 0
 * (every child a leaf of the map, or a node other than 0 with one parent
 * at most: Mod_SetParent and Mod_NumberLeafs recurse through them and the
 * draw would chain a node's surfaces once per visit), and each node's
 * faces inside the face lump and in that node only.
 *
 * And each model's faces inside the face lump, and its head a node or a
 * leaf of the map, as the collision model has it (FIX17, D14). A negative
 * head is the leaf -1 - head: compilers write it for a submodel whose tree
 * is that one leaf. Faces hang on nodes, so it has none, and the
 * renderers, which mark lights from the head node of what they draw, never
 * use the head of a submodel without faces.
 */
qboolean
Mod_CheckNodes(const byte *mod_base, const dheader_t *header, char *why, size_t whysize)
{
	static byte seen[MAX_MAP_NODES];
	const lump_t *l = &header->lumps[LUMP_NODES];
	const dnode_t *in = (const dnode_t *)(mod_base + l->fileofs);
	long numnodes = (long)((size_t)l->filelen / sizeof(dnode_t));
	long nummodels = (long)((size_t)header->lumps[LUMP_MODELS].filelen / sizeof(dmodel_t));
	long numleafs = (long)((size_t)header->lumps[LUMP_LEAFS].filelen / sizeof(dleaf_t));
	long numfaces = (long)((size_t)header->lumps[LUMP_FACES].filelen / sizeof(dface_t));
	long headnode, i, k;
	byte *owner;
	int j;

	headnode = nummodels ? LittleLong(((const dmodel_t *)(mod_base +
		header->lumps[LUMP_MODELS].fileofs))->headnode) : -1;

	if ((numnodes < 1) || (numnodes > MAX_MAP_NODES) || (nummodels < 1) ||
		(headnode < 0) || (headnode >= numnodes))
	{
		snprintf(why, whysize, "%ld nodes and %ld models, model 0 at node %ld",
			numnodes, nummodels, headnode);
		return false;
	}

	for (i = 0; i < nummodels; i++)
	{
		const dmodel_t *m = (const dmodel_t *)(mod_base + header->lumps[LUMP_MODELS].fileofs) + i;
		long first = LittleLong(m->firstface);
		long count = LittleLong(m->numfaces);

		headnode = LittleLong(m->headnode);

		if (!Mod_RangeOk(first, count, numfaces) || (headnode >= numnodes) ||
			(headnode < -numleafs) || ((headnode < 0) && (count > 0)))
		{
			snprintf(why, whysize, "submodel %ld has %ld faces from %ld and head node %ld, "
				"the map has %ld faces, %ld nodes and %ld leafs",
				i, count, first, headnode, numfaces, numnodes, numleafs);
			return false;
		}
	}

	memset(seen, 0, (size_t)numnodes);

	for (i = 0; i < numnodes; i++)
	{
		for (j = 0; j < 2; j++)
		{
			long c = LittleLong(in[i].children[j]);

			if (c < 0)
			{
				/* a leaf, -1 - c; a leaf may have more than one parent */
				if (-1 - c >= numleafs)
				{
					snprintf(why, whysize, "node %ld names leaf %ld, the map has %ld",
						i, -1 - c, numleafs);
					return false;
				}

				continue;
			}

			/* node 0 is the root; any other node has one parent at most */
			if ((c == 0) || (c >= numnodes) || seen[c])
			{
				snprintf(why, whysize, "the %ld nodes are not a tree from node 0: node %ld names node %ld",
					numnodes, i, c);
				return false;
			}

			seen[c] = 1;
		}
	}

	owner = calloc(numfaces ? numfaces : 1, 1);

	if (!owner)
	{
		snprintf(why, whysize, "out of memory");
		return false;
	}

	for (i = 0; i < numnodes; i++)
	{
		/* unsigned short on disk, read as Mod_LoadNodes reads them */
		long first = (unsigned short)LittleShort(in[i].firstface);
		long count = (unsigned short)LittleShort(in[i].numfaces);
		qboolean ok = Mod_RangeOk(first, count, numfaces);

		for (k = first; ok && (k < first + count); k++)
		{
			ok = !owner[k];
			owner[k] = 1;
		}

		if (!ok)
		{
			free(owner);
			snprintf(why, whysize, "node %ld has surfaces %ld to %ld of %ld, or one of another node",
				i, first, first + count, numfaces);
			return false;
		}
	}

	free(owner);
	return true;
}

/*
 * Every face's edges: at least 3, inside the surfedge lump; every
 * surfedge names an edge, and both vertices of that edge exist (the
 * extents and the polygon builders index them unchecked).
 */
qboolean
Mod_CheckFaceEdges(const byte *mod_base, const dheader_t *header, char *why, size_t whysize)
{
	const lump_t *fl = &header->lumps[LUMP_FACES];
	const dface_t *in = (const dface_t *)(mod_base + fl->fileofs);
	const dsurfedge_t *surfedges = (const dsurfedge_t *)(mod_base + header->lumps[LUMP_SURFEDGES].fileofs);
	const dedge_t *edges = (const dedge_t *)(mod_base + header->lumps[LUMP_EDGES].fileofs);
	long numfaces = (long)((size_t)fl->filelen / sizeof(dface_t));
	long numsurfedges = (long)((size_t)header->lumps[LUMP_SURFEDGES].filelen / sizeof(int));
	long numedges = (long)((size_t)header->lumps[LUMP_EDGES].filelen / sizeof(dedge_t));
	long numvertexes = (long)((size_t)header->lumps[LUMP_VERTEXES].filelen / sizeof(dvertex_t));
	long f, i;

	for (f = 0; f < numfaces; f++)
	{
		/* read as the loaders read them */
		long firstedge = LittleLong(in[f].firstedge);
		long n = LittleShort(in[f].numedges);

		if ((n < 3) || !Mod_RangeOk(firstedge, n, numsurfedges))
		{
			snprintf(why, whysize, "face %ld has %ld edges from %ld, the map has %ld",
				f, n, firstedge, numsurfedges);
			return false;
		}

		for (i = 0; i < n; i++)
		{
			long e = LittleLong(surfedges[firstedge + i].edge);
			const dedge_t *edge;

			if ((e >= numedges) || (e <= -numedges))
			{
				snprintf(why, whysize, "face %ld names edge %ld, the map has %ld", f, e, numedges);
				return false;
			}

			edge = &edges[e >= 0 ? e : -e];

			if (((unsigned short)LittleShort(edge->v[0]) >= numvertexes) ||
				((unsigned short)LittleShort(edge->v[1]) >= numvertexes))
			{
				snprintf(why, whysize, "face %ld has an edge past the %ld vertices", f, numvertexes);
				return false;
			}
		}
	}

	return true;
}

/*
 * Every leaf's cluster, when the map has visibility, -1 or one of its
 * clusters (FIX134): the cluster is a signed short the loaders store as
 * it is, and ClusterPVS (the offset table) and R_MarkLeaves (the row's
 * bits) index by it. After Mod_CheckVis. Without visibility no cluster is
 * read, but one below -1 is still refused, so the renderers and the
 * collision model accept the same leaves (FIX137).
 */
qboolean
Mod_CheckLeafs(const byte *mod_base, const dheader_t *header, char *why, size_t whysize)
{
	const lump_t *vl = &header->lumps[LUMP_VISIBILITY];
	const lump_t *l = &header->lumps[LUMP_LEAFS];
	const dleaf_t *in = (const dleaf_t *)(mod_base + l->fileofs);
	long numleafs = (long)((size_t)l->filelen / sizeof(dleaf_t));
	long numclusters = 0, i;

	/* without visibility only a cluster below -1 is refused, as the
	   collision model's CMod_CheckLeafClusters does (FIX137) */
	if (vl->filelen)
	{
		numclusters = LittleLong(((const dvis_t *)(mod_base + vl->fileofs))->numclusters);
	}

	for (i = 0; i < numleafs; i++)
	{
		long cluster = LittleShort(in[i].cluster);

		if ((cluster < -1) || (vl->filelen && (cluster >= numclusters)))
		{
			snprintf(why, whysize, "leaf %ld has cluster %ld, the visibility has %ld clusters",
				i, cluster, numclusters);
			return false;
		}
	}

	return true;
}
