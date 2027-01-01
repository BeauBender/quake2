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
 * The collision model. Slaps "boxes" through the world and checks if
 * they collide with the world model, entities or other boxes.
 *
 * =======================================================================
 */

#include <stdint.h>

#include "header/common.h"

typedef struct
{
	cplane_t	*plane;
	int			children[2]; /* negative numbers are leafs */
} cnode_t;

typedef struct
{
	cplane_t	*plane;
	mapsurface_t	*surface;
} cbrushside_t;

typedef struct
{
	int			contents;
	int			cluster;
	int			area;
	unsigned short	firstleafbrush;
	unsigned short	numleafbrushes;
} cleaf_t;

typedef struct
{
	int			contents;
	unsigned int			numsides;
	unsigned int			firstbrushside;
	int			checkcount;	/* to avoid repeated testings */
} cbrush_t;

typedef struct
{
	int		numareaportals;
	int		firstareaportal;
	int		floodnum; /* if two areas have equal floodnums, they are connected */
	int		floodvalid;
} carea_t;

static byte *cmod_base; /* the file, while CM_LoadMap reads it */
static byte map_visibility[MAX_MAP_VISIBILITY];
// DG: is casted to int32_t* in SV_FatPVS() so align accordingly
static YQ2_ALIGNAS_TYPE(int32_t) byte pvsrow[MAX_MAP_LEAFS / 8];
static byte phsrow[MAX_MAP_LEAFS / 8];
static carea_t	map_areas[MAX_MAP_AREAS];
static cbrush_t map_brushes[MAX_MAP_BRUSHES];
static cbrushside_t map_brushsides[MAX_MAP_BRUSHSIDES];
static char map_name[MAX_QPATH];
static char map_entitystring[MAX_MAP_ENTSTRING];
static cbrush_t *box_brush;
static cleaf_t *box_leaf;
static cleaf_t	map_leafs[MAX_MAP_LEAFS];
static cmodel_t map_cmodels[MAX_MAP_MODELS];
static cnode_t	map_nodes[MAX_MAP_NODES+6]; /* extra for box hull */
static cplane_t *box_planes;
static cplane_t map_planes[MAX_MAP_PLANES+12]; /* extra for box hull */
static cvar_t *map_noareas;
static dareaportal_t map_areaportals[MAX_MAP_AREAPORTALS];
static dvis_t *map_vis = (dvis_t *)map_visibility;
static int box_headnode;
static int checkcount;
static int emptyleaf, solidleaf;
static int floodvalid;
static unsigned last_checksum;
static float *leaf_mins, *leaf_maxs;
static int leaf_count, leaf_maxcount;
static int *leaf_list;
static int leaf_topnode;
static int numareaportals;
static int numareas = 1;
static int numbrushes;
static int numbrushsides;
static int numclusters = 1;
static int numcmodels;
static int numentitychars;
static int numleafbrushes;
static int numleafs = 1; /* allow leaf funcs to be called without a map */
static int numnodes;
static int numplanes;
int numtexinfo;
static int numvisibility;
static int trace_contents;
mapsurface_t map_surfaces[MAX_MAP_TEXINFO];
static mapsurface_t nullsurface;
static qboolean portalopen[MAX_MAP_AREAPORTALS];
static qboolean trace_ispoint; /* optimized case */
static trace_t trace_trace;
static unsigned short map_leafbrushes[MAX_MAP_LEAFBRUSHES];
static vec3_t trace_start, trace_end;
static vec3_t trace_mins, trace_maxs;
static vec3_t trace_extents;

#ifndef DEDICATED_ONLY
int		c_pointcontents;
int		c_traces, c_brush_traces;
#endif

/* 1/32 epsilon to keep floating point happy */
#define DIST_EPSILON (0.03125f)

/*
 * No map: the state before the first one. CM_LoadMap starts from it, and
 * CM_Refuse leaves it behind (FIX574), with the file of the refused map
 * freed: Com_Error does not return to CM_LoadMap (FIX576).
 */
static void
CM_Unload(void)
{
	if (cmod_base)
	{
		FS_FreeFile(cmod_base);
		cmod_base = NULL;
	}

	box_planes = NULL;

	map_name[0] = 0;
	map_entitystring[0] = 0;
	last_checksum = 0;

	numareaportals = 0;
	numbrushes = 0;
	numbrushsides = 0;
	numcmodels = 0;
	numentitychars = 0;
	numleafbrushes = 0;
	numnodes = 0;
	numplanes = 0;
	numtexinfo = 0;
	numvisibility = 0;

	/* the one leaf, area and cluster that are there without a map */
	numareas = 1;
	numclusters = 1;
	numleafs = 1;
	memset(&map_areas[0], 0, sizeof(map_areas[0]));
	memset(&map_cmodels[0], 0, sizeof(map_cmodels[0]));
	memset(&map_leafs[0], 0, sizeof(map_leafs[0]));
}

/*
 * Every refusal of a map: a Com_Error(ERR_DROP) that leaves none behind.
 * The text is made first, for it may name a count of the refused map.
 */
YQ2_ATTR_NORETURN static void CM_Refuse(const char *fmt, ...) PRINTF_ATTR(1, 2);

static void
CM_Refuse(const char *fmt, ...)
{
	char msg[MAX_STRING_CHARS];
	va_list argptr;

	va_start(argptr, fmt);
	vsnprintf(msg, sizeof(msg), fmt, argptr);
	va_end(argptr);

	CM_Unload();
	Com_Error(ERR_DROP, "%s", msg);
}

/*
 * The node that a function of this file starts from. Without a map that is
 * the one leaf there is, and not the node that was asked for: an empty world,
 * in which a trace hits nothing and every box is in leaf 0 (FIX576). Every
 * way into map_nodes from outside goes through here. A map without nodes is
 * refused, so numnodes says whether there is one.
 */
static int
CM_StartNode(int headnode)
{
	return numnodes ? headnode : -1;
}

static void
FloodArea_r(carea_t *area, int floodnum)
{
	int i;
	const dareaportal_t *p;

	if (area->floodvalid == floodvalid)
	{
		if (area->floodnum == floodnum)
		{
			return;
		}

		Com_Error(ERR_DROP, "%s: reflooded", __func__);
		return;
	}

	area->floodnum = floodnum;
	area->floodvalid = floodvalid;
	p = &map_areaportals[area->firstareaportal];

	for (i = 0; i < area->numareaportals; i++, p++)
	{
		if (portalopen[LittleLong(p->portalnum)])
		{
			FloodArea_r(&map_areas[LittleLong(p->otherarea)], floodnum);
		}
	}
}

static void
FloodAreaConnections(void)
{
	int i, floodnum;

	/* all current floods are now invalid */
	floodvalid++;
	floodnum = 0;

	/* area 0 is not used */
	for (i = 1; i < numareas; i++)
	{
		carea_t *area;

		area = &map_areas[i];

		if (area->floodvalid == floodvalid)
		{
			continue; /* already flooded into */
		}

		floodnum++;
		FloodArea_r(area, floodnum);
	}
}

void
CM_SetAreaPortalState(int portalnum, qboolean open)
{
	if ((portalnum < 0) || (portalnum >= numareaportals))
	{
		Com_Error(ERR_DROP, "areaportal > numareaportals");
	}

	portalopen[portalnum] = open;
	FloodAreaConnections();
}

qboolean
CM_AreasConnected(int area1, int area2)
{
	int nareas;

	if (numnodes && map_noareas->value)
	{
		return true;
	}

	/* a map with no area lump has numareas 0 and its one area 0 */
	nareas = (numareas > 0) ? numareas : 1;

	if ((area1 < 0) || (area1 >= nareas) || (area2 < 0) || (area2 >= nareas))
	{
		Com_Error(ERR_DROP, "%s: area %d or %d outside 0..%d", __func__,
			area1, area2, nareas - 1);
	}

	if (map_areas[area1].floodnum == map_areas[area2].floodnum)
	{
		return true;
	}

	return false;
}

/*
 * Writes a length byte followed by a bit vector of all the areas
 * that area in the same flood as the area parameter
 *
 * This is used by the client refreshes to cull visibility
 */
int
CM_WriteAreaBits(byte *buffer, int area)
{
	int bytes;

	bytes = (numareas + 7) >> 3;

	if (numnodes && map_noareas->value)
	{
		/* for debugging, send everything */
		memset(buffer, 255, bytes);
	}

	else
	{
		int floodnum, i;

		memset(buffer, 0, bytes);

		floodnum = map_areas[area].floodnum;

		for (i = 0; i < numareas; i++)
		{
			if ((map_areas[i].floodnum == floodnum) || !area)
			{
				buffer[i >> 3] |= 1 << (i & 7);
			}
		}
	}

	return bytes;
}

/*
 * Writes the portal state to a savegame file
 */
void
CM_WritePortalState(FILE *f)
{
	fwrite(portalopen, sizeof(portalopen), 1, f);
}

/*
 * Reads the portal state from a savegame file
 * and recalculates the area connections; false,
 * without that, if the file ends too early
 */
qboolean
CM_ReadPortalState(FILE *f)
{
	if (fread(portalopen, 1, sizeof(portalopen), f) != sizeof(portalopen))
	{
		return false;
	}

	FloodAreaConnections();

	return true;
}

static qboolean
CM_HeadnodeVisible_r(int nodenum, const byte *visbits)
{
	const cnode_t *node;

	if (nodenum < 0)
	{
		int leafnum1;
		int cluster;

		leafnum1 = -1 - nodenum;
		cluster = map_leafs[leafnum1].cluster;

		if (cluster == -1)
		{
			return false;
		}

		if (visbits[cluster >> 3] & (1 << (cluster & 7)))
		{
			return true;
		}

		return false;
	}

	node = &map_nodes[nodenum];

	if (CM_HeadnodeVisible_r(node->children[0], visbits))
	{
		return true;
	}

	return CM_HeadnodeVisible_r(node->children[1], visbits);
}

/*
 * Returns true if any leaf under headnode has a cluster that
 * is potentially visible
 */
qboolean
CM_HeadnodeVisible(int headnode, const byte *visbits)
{
	return CM_HeadnodeVisible_r(CM_StartNode(headnode), visbits);
}

/*
 * Set up the planes and nodes so that the six floats of a bounding box
 * can just be stored out and get a proper clipping hull structure.
 */
static void
CM_InitBoxHull(void)
{
	cplane_t *p;
	int i;

	box_headnode = numnodes;
	box_planes = &map_planes[numplanes];

	if ((numnodes + 6 > MAX_MAP_NODES) ||
		(numleafs + 1 > MAX_MAP_LEAFS) ||
		(numbrushes + 1 > MAX_MAP_BRUSHES) ||
		(numleafbrushes + 1 > MAX_MAP_LEAFBRUSHES) ||
		(numbrushsides + 6 > MAX_MAP_BRUSHSIDES) ||
		(numplanes + 12 > MAX_MAP_PLANES))
	{
		CM_Refuse("Not enough room for box tree");
	}

	box_brush = &map_brushes[numbrushes];
	box_brush->numsides = 6;
	box_brush->firstbrushside = numbrushsides;
	box_brush->contents = CONTENTS_MONSTER;

	box_leaf = &map_leafs[numleafs];
	box_leaf->contents = CONTENTS_MONSTER;
	box_leaf->firstleafbrush = numleafbrushes;
	box_leaf->numleafbrushes = 1;

	map_leafbrushes[numleafbrushes] = numbrushes;

	for (i = 0; i < 6; i++)
	{
		cbrushside_t *s;
		cnode_t *c;
		int side;

		side = i & 1;

		/* brush sides */
		s = &map_brushsides[numbrushsides + i];
		s->plane = map_planes + (numplanes + i * 2 + side);
		s->surface = &nullsurface;

		/* nodes */
		c = &map_nodes[box_headnode + i];
		c->plane = map_planes + (numplanes + i * 2);
		c->children[side] = -1 - emptyleaf;

		if (i != 5)
		{
			c->children[side ^ 1] = box_headnode + i + 1;
		}

		else
		{
			c->children[side ^ 1] = -1 - numleafs;
		}

		/* planes */
		p = &box_planes[i * 2];
		p->type = i >> 1;
		p->signbits = 0;
		VectorClear(p->normal);
		p->normal[i >> 1] = 1;

		p = &box_planes[i * 2 + 1];
		p->type = 3 + (i >> 1);
		p->signbits = 0;
		VectorClear(p->normal);
		p->normal[i >> 1] = -1;
	}
}

/*
 * To keep everything totally uniform, bounding boxes are turned into
 * small BSP trees instead of being compared directly.
 */
int
CM_HeadnodeForBox(vec3_t mins, vec3_t maxs)
{
	if (!box_planes)
	{
		return CM_StartNode(0); /* no map, no box hull */
	}

	box_planes[0].dist = maxs[0];
	box_planes[1].dist = -maxs[0];
	box_planes[2].dist = mins[0];
	box_planes[3].dist = -mins[0];
	box_planes[4].dist = maxs[1];
	box_planes[5].dist = -maxs[1];
	box_planes[6].dist = mins[1];
	box_planes[7].dist = -mins[1];
	box_planes[8].dist = maxs[2];
	box_planes[9].dist = -maxs[2];
	box_planes[10].dist = mins[2];
	box_planes[11].dist = -mins[2];

	return box_headnode;
}

static int
CM_PointLeafnum_r(const vec3_t p, int num)
{
	float d;
	cnode_t *node;
	cplane_t *plane;

	while (num >= 0)
	{
		node = map_nodes + num;
		plane = node->plane;

		if (plane->type < 3)
		{
			d = p[plane->type] - plane->dist;
		}

		else
		{
			d = DotProduct(plane->normal, p) - plane->dist;
		}

		if (d < 0)
		{
			num = node->children[1];
		}

		else
		{
			num = node->children[0];
		}
	}

#ifndef DEDICATED_ONLY
	c_pointcontents++; /* optimize counter */
#endif

	return -1 - num;
}

int
CM_PointLeafnum(const vec3_t p)
{
	return CM_PointLeafnum_r(p, CM_StartNode(0));
}

/*
 * Fills in a list of all the leafs touched
 */
static void
CM_BoxLeafnums_r(int nodenum)
{
	while (1)
	{
		cplane_t *plane;
		cnode_t *node;
		int s;

		if (nodenum < 0)
		{
			if (leaf_count >= leaf_maxcount)
			{
				return;
			}

			leaf_list[leaf_count++] = -1 - nodenum;
			return;
		}

		node = &map_nodes[nodenum];
		plane = node->plane;
		s = BOX_ON_PLANE_SIDE(leaf_mins, leaf_maxs, plane);

		if (s == 1)
		{
			nodenum = node->children[0];
		}

		else if (s == 2)
		{
			nodenum = node->children[1];
		}

		else
		{
			/* go down both */
			if (leaf_topnode == -1)
			{
				leaf_topnode = nodenum;
			}

			CM_BoxLeafnums_r(node->children[0]);
			nodenum = node->children[1];
		}
	}
}

static int
CM_BoxLeafnums_headnode(vec3_t mins, vec3_t maxs, int *list,
		int listsize, int headnode, int *topnode)
{
	leaf_list = list;
	leaf_count = 0;
	leaf_maxcount = listsize;
	leaf_mins = mins;
	leaf_maxs = maxs;

	leaf_topnode = -1;

	CM_BoxLeafnums_r(headnode);

	if (topnode)
	{
		*topnode = leaf_topnode;
	}

	return leaf_count;
}

int
CM_BoxLeafnums(vec3_t mins, vec3_t maxs, int *list, int listsize, int *topnode)
{
	return CM_BoxLeafnums_headnode(mins, maxs, list,
			listsize, CM_StartNode(map_cmodels[0].headnode), topnode);
}

int
CM_PointContents(const vec3_t p, int headnode)
{
	int l;

	l = CM_PointLeafnum_r(p, CM_StartNode(headnode));

	return map_leafs[l].contents;
}

/*
 * Handles offseting and rotation of the end points for moving and
 * rotating entities
 */
int
CM_TransformedPointContents(const vec3_t p, int headnode,
		vec3_t origin, vec3_t angles)
{
	vec3_t p_l;
	vec3_t temp;
	vec3_t forward, right, up;
	int l;

	/* subtract origin offset */
	VectorSubtract(p, origin, p_l);

	/* rotate start and end into the models frame of reference */
	if ((headnode != box_headnode) &&
		(angles[0] || angles[1] || angles[2]))
	{
		AngleVectors(angles, forward, right, up);

		VectorCopy(p_l, temp);
		p_l[0] = DotProduct(temp, forward);
		p_l[1] = -DotProduct(temp, right);
		p_l[2] = DotProduct(temp, up);
	}

	l = CM_PointLeafnum_r(p_l, CM_StartNode(headnode));

	return map_leafs[l].contents;
}

static void
CM_ClipBoxToBrush(vec3_t mins, vec3_t maxs, vec3_t p1,
		vec3_t p2, trace_t *trace, const cbrush_t *brush)
{
	int i, j;
	cplane_t *plane, *clipplane;
	float dist;
	float enterfrac, leavefrac;
	vec3_t ofs;
	float d1, d2;
	qboolean getout, startout;
	float f;
	cbrushside_t *side, *leadside;

	enterfrac = -1;
	leavefrac = 1;
	clipplane = NULL;

	if (!brush->numsides)
	{
		return;
	}

#ifndef DEDICATED_ONLY
	c_brush_traces++;
#endif

	getout = false;
	startout = false;
	leadside = NULL;

	for (i = 0; i < brush->numsides; i++)
	{
		side = &map_brushsides[brush->firstbrushside + i];
		plane = side->plane;

		if (!trace_ispoint)
		{
			/* general box case
			   push the plane out
			   apropriately for mins/maxs */
			for (j = 0; j < 3; j++)
			{
				if (plane->normal[j] < 0)
				{
					ofs[j] = maxs[j];
				}

				else
				{
					ofs[j] = mins[j];
				}
			}

			dist = DotProduct(ofs, plane->normal);
			dist = plane->dist - dist;
		}

		else
		{
			/* special point case */
			dist = plane->dist;
		}

		d1 = DotProduct(p1, plane->normal) - dist;
		d2 = DotProduct(p2, plane->normal) - dist;

		if (d2 > 0)
		{
			getout = true; /* endpoint is not in solid */
		}

		if (d1 > 0)
		{
			startout = true;
		}

		/* if completely in front of face, no intersection */
		if ((d1 > 0) && (d2 >= d1))
		{
			return;
		}

		if ((d1 <= 0) && (d2 <= 0))
		{
			continue;
		}

		/* crosses face */
		if (d1 > d2)
		{
			/* enter */
			f = (d1 - DIST_EPSILON) / (d1 - d2);

			if (f > enterfrac)
			{
				enterfrac = f;
				clipplane = plane;
				leadside = side;
			}
		}

		else
		{
			/* leave */
			f = (d1 + DIST_EPSILON) / (d1 - d2);

			if (f < leavefrac)
			{
				leavefrac = f;
			}
		}
	}

	if (!startout)
	{
		/* original point was inside brush */
		trace->startsolid = true;

		if (!getout)
		{
			trace->allsolid = true;
		}

		return;
	}

	if (enterfrac < leavefrac)
	{
		if ((enterfrac > -1) && (enterfrac < trace->fraction))
		{
			if (enterfrac < 0)
			{
				enterfrac = 0;
			}

			if (clipplane == NULL)
			{
				Com_Error(ERR_FATAL, "%s: clipplane was NULL!\n", __func__);
				return;
			}

			trace->fraction = enterfrac;
			trace->plane = *clipplane;
			trace->surface = &(leadside->surface->c);
			trace->contents = brush->contents;
		}
	}
}

static void
CM_TestBoxInBrush(vec3_t mins, vec3_t maxs, vec3_t p1,
		trace_t *trace, const cbrush_t *brush)
{
	int i, j;
	cplane_t *plane;
	vec3_t ofs;
	cbrushside_t *side;

	if (!brush->numsides)
	{
		return;
	}

	for (i = 0; i < brush->numsides; i++)
	{
		float d1, dist;

		side = &map_brushsides[brush->firstbrushside + i];
		plane = side->plane;

		/* general box case
		   push the plane out
		   apropriately for mins/maxs */
		for (j = 0; j < 3; j++)
		{
			if (plane->normal[j] < 0)
			{
				ofs[j] = maxs[j];
			}

			else
			{
				ofs[j] = mins[j];
			}
		}

		dist = DotProduct(ofs, plane->normal);
		dist = plane->dist - dist;

		d1 = DotProduct(p1, plane->normal) - dist;

		/* if completely in front of face, no intersection */
		if (d1 > 0)
		{
			return;
		}
	}

	/* inside this brush */
	trace->startsolid = trace->allsolid = true;
	trace->fraction = 0;
	trace->contents = brush->contents;
}

static void
CM_TraceToLeaf(int leafnum)
{
	const cleaf_t *leaf;
	int k;

	leaf = &map_leafs[leafnum];

	if (!(leaf->contents & trace_contents))
	{
		return;
	}

	/* trace line against all brushes in the leaf */
	for (k = 0; k < leaf->numleafbrushes; k++)
	{
		int brushnum;
		cbrush_t *b;

		brushnum = map_leafbrushes[leaf->firstleafbrush + k];
		b = &map_brushes[brushnum];

		if (b->checkcount == checkcount)
		{
			continue; /* already checked this brush in another leaf */
		}

		b->checkcount = checkcount;

		if (!(b->contents & trace_contents))
		{
			continue;
		}

		CM_ClipBoxToBrush(trace_mins, trace_maxs, trace_start,
				trace_end, &trace_trace, b);

		if (!trace_trace.fraction)
		{
			return;
		}
	}
}

static void
CM_TestInLeaf(int leafnum)
{
	const cleaf_t *leaf;
	int k;

	leaf = &map_leafs[leafnum];

	if (!(leaf->contents & trace_contents))
	{
		return;
	}

	/* trace line against all brushes in the leaf */
	for (k = 0; k < leaf->numleafbrushes; k++)
	{
		int brushnum;
		cbrush_t *b;

		brushnum = map_leafbrushes[leaf->firstleafbrush + k];
		b = &map_brushes[brushnum];

		if (b->checkcount == checkcount)
		{
			continue; /* already checked this brush in another leaf */
		}

		b->checkcount = checkcount;

		if (!(b->contents & trace_contents))
		{
			continue;
		}

		CM_TestBoxInBrush(trace_mins, trace_maxs, trace_start, &trace_trace, b);

		if (!trace_trace.fraction)
		{
			return;
		}
	}
}

static void
CM_RecursiveHullCheck(int num, float p1f, float p2f, const vec3_t p1, const vec3_t p2)
{
	cnode_t *node;
	cplane_t *plane;
	float t1, t2, offset;
	float frac, frac2;
	float idist;
	int i;
	vec3_t mid;
	int side;
	float midf;

	if (trace_trace.fraction <= p1f)
	{
		return; /* already hit something nearer */
	}

	/* if < 0, we are in a leaf node */
	if (num < 0)
	{
		CM_TraceToLeaf(-1 - num);
		return;
	}

	/* find the point distances to the seperating plane
	   and the offset for the size of the box */
	node = map_nodes + num;
	plane = node->plane;

	if (plane->type < 3)
	{
		t1 = p1[plane->type] - plane->dist;
		t2 = p2[plane->type] - plane->dist;
		offset = trace_extents[plane->type];
	}

	else
	{
		t1 = DotProduct(plane->normal, p1) - plane->dist;
		t2 = DotProduct(plane->normal, p2) - plane->dist;

		if (trace_ispoint)
		{
			offset = 0;
		}

		else
		{
			offset = (float)fabs(trace_extents[0] * plane->normal[0]) +
					 (float)fabs(trace_extents[1] * plane->normal[1]) +
					 (float)fabs(trace_extents[2] * plane->normal[2]);
		}
	}

	/* see which sides we need to consider */
	if ((t1 >= offset) && (t2 >= offset))
	{
		CM_RecursiveHullCheck(node->children[0], p1f, p2f, p1, p2);
		return;
	}

	if ((t1 < -offset) && (t2 < -offset))
	{
		CM_RecursiveHullCheck(node->children[1], p1f, p2f, p1, p2);
		return;
	}

	/* put the crosspoint DIST_EPSILON pixels on the near side */
	if (t1 < t2)
	{
		idist = 1.0f / (t1 - t2);
		side = 1;
		frac2 = (t1 + offset + DIST_EPSILON) * idist;
		frac = (t1 - offset + DIST_EPSILON) * idist;
	}

	else if (t1 > t2)
	{
		idist = 1.0 / (t1 - t2);
		side = 0;
		frac2 = (t1 - offset - DIST_EPSILON) * idist;
		frac = (t1 + offset + DIST_EPSILON) * idist;
	}

	else
	{
		side = 0;
		frac = 1;
		frac2 = 0;
	}

	/* move up to the node */
	if (frac < 0)
	{
		frac = 0;
	}

	if (frac > 1)
	{
		frac = 1;
	}

	midf = p1f + (p2f - p1f) * frac;

	for (i = 0; i < 3; i++)
	{
		mid[i] = p1[i] + frac * (p2[i] - p1[i]);
	}

	CM_RecursiveHullCheck(node->children[side], p1f, midf, p1, mid);

	/* go past the node */
	if (frac2 < 0)
	{
		frac2 = 0;
	}

	if (frac2 > 1)
	{
		frac2 = 1;
	}

	midf = p1f + (p2f - p1f) * frac2;

	for (i = 0; i < 3; i++)
	{
		mid[i] = p1[i] + frac2 * (p2[i] - p1[i]);
	}

	CM_RecursiveHullCheck(node->children[side ^ 1], midf, p2f, mid, p2);
}

trace_t
CM_BoxTrace(const vec3_t start, const vec3_t end, const vec3_t mins, const vec3_t maxs,
		int headnode, int brushmask)
{
	checkcount++; /* for multi-check avoidance */

#ifndef DEDICATED_ONLY
	c_traces++; /* for statistics, may be zeroed */
#endif

	/* fill in a default trace */
	memset(&trace_trace, 0, sizeof(trace_trace));
	trace_trace.fraction = 1;
	trace_trace.surface = &(nullsurface.c);

	headnode = CM_StartNode(headnode);
	trace_contents = brushmask;
	VectorCopy(start, trace_start);
	VectorCopy(end, trace_end);
	VectorCopy(mins, trace_mins);
	VectorCopy(maxs, trace_maxs);

	/* check for position test special case */
	if ((start[0] == end[0]) && (start[1] == end[1]) && (start[2] == end[2]))
	{
		int leafs[1024];
		int i, numleafs;
		vec3_t c1, c2;
		int topnode;

		VectorAdd(start, mins, c1);
		VectorAdd(start, maxs, c2);

		for (i = 0; i < 3; i++)
		{
			c1[i] -= 1;
			c2[i] += 1;
		}

		numleafs = CM_BoxLeafnums_headnode(c1, c2, leafs, 1024,
				headnode, &topnode);

		for (i = 0; i < numleafs; i++)
		{
			CM_TestInLeaf(leafs[i]);

			if (trace_trace.allsolid)
			{
				break;
			}
		}

		VectorCopy(start, trace_trace.endpos);
		return trace_trace;
	}

	/* check for point special case */
	if ((mins[0] == 0) && (mins[1] == 0) && (mins[2] == 0) &&
		(maxs[0] == 0) && (maxs[1] == 0) && (maxs[2] == 0))
	{
		trace_ispoint = true;
		VectorClear(trace_extents);
	}

	else
	{
		trace_ispoint = false;
		trace_extents[0] = -mins[0] > maxs[0] ? -mins[0] : maxs[0];
		trace_extents[1] = -mins[1] > maxs[1] ? -mins[1] : maxs[1];
		trace_extents[2] = -mins[2] > maxs[2] ? -mins[2] : maxs[2];
	}

	/* general sweeping through world */
	CM_RecursiveHullCheck(headnode, 0, 1, start, end);

	if (trace_trace.fraction == 1)
	{
		VectorCopy(end, trace_trace.endpos);
	}

	else
	{
		int i;

		for (i = 0; i < 3; i++)
		{
			trace_trace.endpos[i] = start[i] + trace_trace.fraction *
									(end[i] - start[i]);
		}
	}

	return trace_trace;
}

/*
 * Handles offseting and rotation of the end points for moving and
 * rotating entities
 */
trace_t
CM_TransformedBoxTrace(const vec3_t start, const vec3_t end,
		const vec3_t mins, const vec3_t maxs, int headnode, int brushmask,
		const vec3_t origin, const vec3_t angles)
{
	vec3_t forward, right, up;
	vec3_t start_l, end_l;
	qboolean rotated;
	trace_t trace;
	vec3_t temp;

	/* subtract origin offset */
	VectorSubtract(start, origin, start_l);
	VectorSubtract(end, origin, end_l);

	/* rotate start and end into the models frame of reference */
	if ((headnode != box_headnode) &&
		(angles[0] || angles[1] || angles[2]))
	{
		rotated = true;
	}

	else
	{
		rotated = false;
	}

	if (rotated)
	{
		AngleVectors(angles, forward, right, up);

		VectorCopy(start_l, temp);
		start_l[0] = DotProduct(temp, forward);
		start_l[1] = -DotProduct(temp, right);
		start_l[2] = DotProduct(temp, up);

		VectorCopy(end_l, temp);
		end_l[0] = DotProduct(temp, forward);
		end_l[1] = -DotProduct(temp, right);
		end_l[2] = DotProduct(temp, up);
	}

	/* sweep the box through the model */
	trace = CM_BoxTrace(start_l, end_l, mins, maxs, headnode, brushmask);

	if (rotated && (trace.fraction != 1.0))
	{
		vec3_t a;

		VectorNegate(angles, a);
		AngleVectors(a, forward, right, up);

		VectorCopy(trace.plane.normal, temp);
		trace.plane.normal[0] = DotProduct(temp, forward);
		trace.plane.normal[1] = -DotProduct(temp, right);
		trace.plane.normal[2] = DotProduct(temp, up);
	}

	trace.endpos[0] = start[0] + trace.fraction * (end[0] - start[0]);
	trace.endpos[1] = start[1] + trace.fraction * (end[1] - start[1]);
	trace.endpos[2] = start[2] + trace.fraction * (end[2] - start[2]);

	return trace;
}

static void
CMod_LoadSubmodels(const char *name, lump_t *l)
{
	dmodel_t *in;
	cmodel_t *out;
	int i, j, count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: Map %s has funny lump size", __func__, name);
		return;
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("%s: Map %s with no models", __func__, name);
		return;
	}

	if (count > MAX_MAP_MODELS)
	{
		CM_Refuse("%s: Map %s has too many models", __func__, name);
		return;
	}

	numcmodels = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out = &map_cmodels[i];

		for (j = 0; j < 3; j++)
		{
			/* spread the mins / maxs by a pixel */
			out->mins[j] = LittleFloat(in->mins[j]) - 1;
			out->maxs[j] = LittleFloat(in->maxs[j]) + 1;
			out->origin[j] = LittleFloat(in->origin[j]);
		}

		out->headnode = LittleLong(in->headnode);
	}
}

static void
CMod_LoadSurfaces(lump_t *l)
{
	texinfo_t *in;
	mapsurface_t *out;
	int i, count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: funny lump size", __func__);
		return;
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("%s: Map with no surfaces", __func__);
		return;
	}

	if (count > MAX_MAP_TEXINFO)
	{
		CM_Refuse("Map has too many surfaces");
	}

	numtexinfo = count;
	out = map_surfaces;

	for (i = 0; i < count; i++, in++, out++)
	{
		Q_strlcpy(out->c.name, in->texture, sizeof(out->c.name));
		Q_strlcpy(out->rname, in->texture, sizeof(out->rname));
		out->c.flags = LittleLong(in->flags);
		out->c.value = LittleLong(in->value);
	}
}

static void
CMod_LoadNodes(const char *name, lump_t *l)
{
	dnode_t *in;
	int child;
	cnode_t *out;
	int i, j, count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: Map %s funny lump size " YQ2_COM_PRIdS,
			__func__, name, sizeof(*in));
		return;
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("%s: Map %s with no nodes", __func__, name);
		return;
	}

	if (count > MAX_MAP_NODES)
	{
		CM_Refuse("Map has too many nodes");
	}

	out = map_nodes;

	numnodes = count;

	for (i = 0; i < count; i++, out++, in++)
	{
		int planenum = LittleLong(in->planenum);

		if (planenum < 0 || planenum >= numplanes)
		{
			CM_Refuse("%s: Map %s node %d has bad plane index %d (%d planes)",
				__func__, name, i, planenum, numplanes);
		}

		out->plane = map_planes + planenum;

		for (j = 0; j < 2; j++)
		{
			child = LittleLong(in->children[j]);

			/* negative children are leafs: -(leaf + 1) */
			if ((child >= 0 && child >= count) ||
				(child < 0 && (-1 - child) >= numleafs))
			{
				CM_Refuse("%s: Map %s node %d has bad child %d (%d nodes, %d leafs)",
					__func__, name, i, child, count, numleafs);
			}

			out->children[j] = child;
		}
	}
}

/*
 * The deepest path from a root of the node graph to a leaf, counted in
 * nodes. The deepest stock map (strike.bsp) is 79 nodes deep. Every walk
 * of the graph (CM_PointLeafnum_r, CM_BoxLeafnums_r, CM_RecursiveHullCheck,
 * CM_HeadnodeVisible, and the renderers' world walks) recurses or loops
 * once per level, so this also bounds their stack.
 */
#define MAX_NODE_DEPTH 1024

/*
 * Checks that the node graph is a forest, so that every walk of it ends:
 * no node or leaf is the child of two nodes (or twice of one), every node
 * is reached from a node that is nobody's child (the world and the
 * submodel head nodes; a node that is not lies on a cycle), and no path
 * from such a root holds more than MAX_NODE_DEPTH nodes. The walk keeps
 * its own stack, so a deep graph cannot exhaust the C stack. Returns NULL
 * for a forest, else what is wrong, with the child, node or leaf number
 * (as the lump writes a child) in *bad.
 */
static const char *
CMod_CheckNodeTree(const cnode_t *nodes, int count, int nleafs, int *bad)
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
		(nleafs < 0) || (nleafs > MAX_MAP_LEAFS))
	{
		return "node or leaf count";
	}

	memset(nodemark, 0, count);
	memset(leafmark, 0, nleafs);

	for (i = 0; i < count; i++)
	{
		for (j = 0; j < 2; j++)
		{
			int child = nodes[i].children[j];
			byte *mark;

			*bad = child;

			if ((child >= count) || (child < -nleafs))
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
				int child = nodes[node].children[j];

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

static void
CMod_LoadBrushes(const char *name, lump_t *l)
{
	dbrush_t *in;
	cbrush_t *out;
	int i, count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: Map %s funny lump size", __func__, name);
		return;
	}

	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_BRUSHES)
	{
		CM_Refuse("Map has too many brushes");
	}

	out = map_brushes;

	numbrushes = count;

	for (i = 0; i < count; i++, out++, in++)
	{
		out->firstbrushside = LittleLong(in->firstside);
		out->numsides = LittleLong(in->numsides);
		out->contents = LittleLong(in->contents);
	}
}

static void
CMod_LoadLeafs(lump_t *l)
{
	int i;
	cleaf_t *out;
	dleaf_t *in;
	int count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: funny lump size", __func__);
		return;
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("%s: Map with no leafs", __func__);
		return;
	}

	/* need to save space for box planes */
	if (count > MAX_MAP_PLANES)
	{
		CM_Refuse("Map has too many planes");
	}

	out = map_leafs;
	numleafs = count;
	numclusters = 0;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->contents = LittleLong(in->contents);
		out->cluster = LittleShort(in->cluster);
		out->area = LittleShort(in->area);
		out->firstleafbrush = LittleShort(in->firstleafbrush);
		out->numleafbrushes = LittleShort(in->numleafbrushes);

		if (out->cluster >= numclusters)
		{
			numclusters = out->cluster + 1;
		}
	}

	if (map_leafs[0].contents != CONTENTS_SOLID)
	{
		CM_Refuse("Map leaf 0 is not CONTENTS_SOLID");
	}

	solidleaf = 0;
	emptyleaf = -1;

	for (i = 1; i < numleafs; i++)
	{
		if (!map_leafs[i].contents)
		{
			emptyleaf = i;
			break;
		}
	}

	if (emptyleaf == -1)
	{
		CM_Refuse("Map does not have an empty leaf");
	}
}

static void
CMod_LoadPlanes(lump_t *l)
{
	int i, j;
	cplane_t *out;
	dplane_t *in;
	int count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("Mod_LoadPlanes: funny lump size");
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("Map with no planes");
	}

	/* need to save space for box planes */
	if (count > MAX_MAP_PLANES)
	{
		CM_Refuse("Map has too many planes");
	}

	out = map_planes;
	numplanes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		int bits;

		bits = 0;

		for (j = 0; j < 3; j++)
		{
			out->normal[j] = LittleFloat(in->normal[j]);

			if (out->normal[j] < 0)
			{
				bits |= 1 << j;
			}
		}

		out->dist = LittleFloat(in->dist);
		out->type = LittleLong(in->type);
		out->signbits = bits;
	}
}

static void
CMod_LoadLeafBrushes(const char *name, lump_t *l)
{
	int i;
	unsigned short *out;
	dleafbrush_t *in;
	int count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("%s: Map %s funny lump size", __func__, name);
	}

	count = l->filelen / sizeof(*in);

	if (count < 1)
	{
		CM_Refuse("Map with no planes");
	}

	/* need to save space for box planes */
	if (count > MAX_MAP_LEAFBRUSHES)
	{
		CM_Refuse("Map has too many leafbrushes");
	}

	out = map_leafbrushes;
	numleafbrushes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		*out = LittleShort(in->brush);
	}
}

void
CMod_LoadBrushSides(lump_t *l)
{
	int i, j;
	cbrushside_t *out;
	dbrushside_t *in;
	int count;
	int num;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("Mod_LoadBrushSides: funny lump size");
	}

	count = l->filelen / sizeof(*in);

	/* need to save space for box planes */
	if (count > MAX_MAP_BRUSHSIDES)
	{
		CM_Refuse("Map has too many planes");
	}

	out = map_brushsides;
	numbrushsides = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		num = (unsigned short)LittleShort(in->planenum);

		if (num >= numplanes)
		{
			CM_Refuse("Mod_LoadBrushSides: brushside %d has bad plane index %d (%d planes)",
				i, num, numplanes);
		}

		out->plane = &map_planes[num];
		j = LittleShort(in->texinfo);

		if (j >= numtexinfo)
		{
			CM_Refuse("Bad brushside texinfo");
		}

		out->surface = (j >= 0) ? &map_surfaces[j] : &nullsurface;
	}
}

static void
CMod_LoadAreas(lump_t *l)
{
	int i;
	carea_t *out;
	darea_t *in;
	int count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("Mod_LoadAreas: funny lump size");
	}

	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_AREAS)
	{
		CM_Refuse("Map has too many areas");
	}

	out = map_areas;
	numareas = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->numareaportals = LittleLong(in->numareaportals);
		out->firstareaportal = LittleLong(in->firstareaportal);
		out->floodvalid = 0;
		out->floodnum = 0;
	}
}

static void
CMod_LoadAreaPortals(lump_t *l)
{
	dareaportal_t *out;
	dareaportal_t *in;
	int count;

	in = (void *)(cmod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
	{
		CM_Refuse("Mod_LoadAreaPortals: funny lump size");
	}

	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_AREAS)
	{
		CM_Refuse("Map has too many areas");
	}

	out = map_areaportals;
	numareaportals = count;

	memcpy(out, in, sizeof(dareaportal_t) * count);
}

/*
 * The visibility lump: empty, or a cluster count in 0..MAX_MAP_LEAFS
 * whose PVS and PHS offsets all fit the lump and each point inside it
 * (FIX137, as Mod_CheckVis has it for the renderers): CM_ClusterPVS and
 * CM_ClusterPHS index the offsets by a leaf's cluster and decompress from
 * them.
 */
static void
CMod_LoadVisibility(const char *name, lump_t *l)
{
	int i;

	numvisibility = 0;

	if (!l->filelen)
	{
		map_vis->numclusters = 0;
		return;
	}

	if (l->filelen > MAX_MAP_VISIBILITY)
	{
		CM_Refuse("Map has too large visibility lump");
	}

	if (l->filelen < 4)
	{
		CM_Refuse("%s: Map %s has %d bytes of visibility",
			__func__, name, l->filelen);
	}

	memcpy(map_visibility, cmod_base + l->fileofs, l->filelen);

	map_vis->numclusters = LittleLong(map_vis->numclusters);

	if ((map_vis->numclusters < 0) || (map_vis->numclusters > MAX_MAP_LEAFS) ||
		(map_vis->numclusters > (l->filelen - 4) / 8))
	{
		CM_Refuse("%s: Map %s has visibility of %d clusters in %d bytes",
			__func__, name, map_vis->numclusters, l->filelen);
	}

	for (i = 0; i < 2 * map_vis->numclusters; i++)
	{
		int ofs = LittleLong(map_vis->bitofs[i / 2][i % 2]);

		if ((ofs < 0) || (ofs > l->filelen))
		{
			CM_Refuse("%s: Map %s cluster %d has its visibility at %d, outside %d bytes",
				__func__, name, i / 2, ofs, l->filelen);
		}
	}

	numvisibility = l->filelen;
}

/*
 * Every leaf's cluster is -1 (none) or more (FIX137, as Mod_CheckLeafs has
 * it): the server skips only -1 when it links an entity, and indexes its
 * PVS and PHS rows by the cluster. With visibility the cluster is also one
 * the lump has offsets for: CMod_LoadLeafs raised numclusters to cover
 * them before the lump was read. Without visibility every row but -1's is
 * all visible, so a cluster of 0 or more is not bounded.
 */
static void
CMod_CheckLeafClusters(const char *name)
{
	int i;

	for (i = 0; i < numleafs; i++)
	{
		int cluster = map_leafs[i].cluster;

		if ((cluster < -1) ||
			(numvisibility && (cluster >= map_vis->numclusters)))
		{
			CM_Refuse("%s: Map %s leaf %d has cluster %d, the visibility has %d clusters",
				__func__, name, i, cluster, map_vis->numclusters);
		}
	}
}

/*
 * Every index into the areas and area portals is one of their lumps'
 * (FIX3): FloodArea_r, at load and on every CM_SetAreaPortalState, walks
 * an area's portal range and indexes portalopen and map_areas by each
 * portal's number and other area; CM_WriteAreaBits and CM_AreasConnected
 * index map_areas by a leaf's area. A map without an area lump keeps the
 * one area 0 it always had.
 */
static void
CMod_CheckAreas(const char *name)
{
	int i;
	int nareas = (numareas > 0) ? numareas : 1;

	for (i = 0; i < numleafs; i++)
	{
		int area = map_leafs[i].area;

		if ((area < 0) || (area >= nareas))
		{
			CM_Refuse("%s: Map %s leaf %d has area %d (%d areas)",
				__func__, name, i, area, numareas);
		}
	}

	for (i = 0; i < numareas; i++)
	{
		const carea_t *a = &map_areas[i];

		if ((a->firstareaportal < 0) || (a->numareaportals < 0) ||
			((long long)a->firstareaportal + a->numareaportals > numareaportals))
		{
			CM_Refuse("%s: Map %s area %d has bad area portal range %d+%d (%d area portals)",
				__func__, name, i, a->firstareaportal, a->numareaportals,
				numareaportals);
		}
	}

	for (i = 0; i < numareaportals; i++)
	{
		int portalnum = LittleLong(map_areaportals[i].portalnum);
		int otherarea = LittleLong(map_areaportals[i].otherarea);

		if ((portalnum < 0) || (portalnum >= numareaportals) ||
			(otherarea < 0) || (otherarea >= numareas))
		{
			CM_Refuse("%s: Map %s area portal %d has portal %d and area %d (%d area portals, %d areas)",
				__func__, name, i, portalnum, otherarea, numareaportals, numareas);
		}
	}
}

static void
CMod_LoadEntityString(const lump_t *l, const char *name)
{
	if (sv_entfile->value)
	{
		char *buffer = NULL, entname[256];
		size_t nameLen;
		int bufLen = -1;

		nameLen = strlen(name);
		if ((nameLen < 4) || (nameLen > (MAX_QPATH - 1)) ||
			strcmp(name + nameLen - 4, ".bsp"))
		{
			Com_Printf("%s: unsupported map format '%s'\n", __func__, name);
		}
		else
		{
			char namewe[MAX_QPATH];

			int crc = 0;

			if (l->filelen > 0) {
				crc = CRC_Block(cmod_base + l->fileofs, l->filelen - 1);
			}

			memset(namewe, 0, sizeof(namewe));
			memcpy(namewe, name, nameLen - 4);

			snprintf(entname, sizeof(entname) -1, "%s@%04x.ent", namewe, crc);

			bufLen = FS_LoadFile(entname, (void **)&buffer);
			if (buffer == NULL)
			{
				Com_Printf("No fixes found as '%s'\n", entname);

				snprintf(entname, sizeof(entname) -1, "%s.ent", namewe);
				bufLen = FS_LoadFile(entname, (void **)&buffer);
				if (buffer != NULL && bufLen > 1)
				{
					Com_Printf("Have used '%s' file without content hash.\n", entname);
				}
			}
		}

		if (buffer != NULL && bufLen > 1 && bufLen < sizeof(map_entitystring) - 1)
		{
			numentitychars = bufLen;

			memcpy(map_entitystring, buffer, bufLen);
			/* jit entity bug - null terminate the entity string! */
			map_entitystring[bufLen] = 0;
			FS_FreeFile(buffer);

			Com_Printf (".ent file %s loaded.\n", entname);
			return;
		}
		else if (bufLen != -1)
		{
			/* If the .ent file is too small or large, don't load. */
			Com_Printf("%s: .ent file %s too small.\n", __func__, entname);
			FS_FreeFile(buffer);
		}
	}

	numentitychars = l->filelen;

	if (l->filelen < 0)
	{
		CM_Refuse("%s: Map %s has too small entity lump", __func__, name);
	}

	if (l->filelen >= sizeof(map_entitystring))
	{
		CM_Refuse("%s: Map %s has too large entity lump", __func__, name);
	}

	memcpy(map_entitystring, (const char *)cmod_base + l->fileofs, numentitychars);
	/* jit entity bug - null terminate the entity string! */
	map_entitystring[numentitychars] = 0;
}

/*
 * Checks that every lump lies completely inside the file.
 */
static void
CMod_CheckLumps(const char *name, const dheader_t *header, int length)
{
	int i;

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		const lump_t *l = &header->lumps[i];

		if (l->fileofs < 0 || l->filelen < 0 ||
			(long long)l->fileofs + (long long)l->filelen > (long long)length)
		{
			CM_Refuse("%s: Map %s lump %d (ofs %d, len %d) lies outside the file (%d bytes)",
				__func__, name, i, l->fileofs, l->filelen, length);
		}
	}
}

/*
 * Cross checks indices that refer to lumps
 * which were not yet loaded when the
 * referring lump was read.
 */
static void
CMod_CheckReferences(const char *name)
{
	int i;

	for (i = 0; i < numleafs; i++)
	{
		const cleaf_t *l = &map_leafs[i];

		if (l->numleafbrushes > 0 &&
			(int)l->firstleafbrush + (int)l->numleafbrushes > numleafbrushes)
		{
			CM_Refuse("%s: Map %s leaf %d has bad leafbrush range %d+%d (%d leafbrushes)",
				__func__, name, i, l->firstleafbrush, l->numleafbrushes, numleafbrushes);
		}
	}

	for (i = 0; i < numleafbrushes; i++)
	{
		if (map_leafbrushes[i] >= numbrushes)
		{
			CM_Refuse("%s: Map %s leafbrush %d has bad brush index %d (%d brushes)",
				__func__, name, i, map_leafbrushes[i], numbrushes);
		}
	}

	for (i = 0; i < numbrushes; i++)
	{
		const cbrush_t *b = &map_brushes[i];

		if ((long long)b->firstbrushside + b->numsides > numbrushsides)
		{
			CM_Refuse("%s: Map %s brush %d has bad brushside range %d+%d (%d brushsides)",
				__func__, name, i, b->firstbrushside, b->numsides, numbrushsides);
		}
	}

	for (i = 0; i < numcmodels; i++)
	{
		const cmodel_t *m = &map_cmodels[i];

		if (m->headnode >= numnodes || (m->headnode < 0 && (-1 - m->headnode) >= numleafs))
		{
			CM_Refuse("%s: Map %s submodel %d has bad headnode %d",
				__func__, name, i, m->headnode);
		}
	}
}

/*
 * Loads in the map and all submodels
 */
cmodel_t *
CM_LoadMap(const char *name, qboolean clientload, unsigned *checksum)
{
	int i;
	dheader_t header;
	int length;

	map_noareas = Cvar_Get("map_noareas", "0", 0);

	if (strcmp(map_name, name) == 0
		&& (clientload || !Cvar_VariableValue("flushmap")))
	{
		*checksum = last_checksum;

		if (!clientload)
		{
			memset(portalopen, 0, sizeof(portalopen));
			FloodAreaConnections();
		}

		return &map_cmodels[0]; /* still have the right version */
	}

	/* free old stuff */
	CM_Unload();

	if (!name[0])
	{
		*checksum = 0;
		return &map_cmodels[0]; /* cinematic servers won't have anything at all */
	}

	length = FS_LoadFile(name, (void **)&cmod_base);

	if (!cmod_base)
	{
		CM_Refuse("Couldn't load %s", name);
	}

	if (length < (int)sizeof(dheader_t))
	{
		CM_Refuse("%s: Map %s is too small (%d bytes)",
				__func__, name, length);
	}

	last_checksum = LittleLong(Com_BlockChecksum(cmod_base, length));
	*checksum = last_checksum;

	header = *(dheader_t *)cmod_base;

	for (i = 0; i < sizeof(dheader_t) / 4; i++)
	{
		((int *)&header)[i] = LittleLong(((int *)&header)[i]);
	}

	if (header.version != BSPVERSION)
	{
		CM_Refuse("CMod_LoadBrushModel: %s has wrong version number (%i should be %i)",
				name, header.version, BSPVERSION);
	}

	CMod_CheckLumps(name, &header, length);

	/* load into heap */
	CMod_LoadSurfaces(&header.lumps[LUMP_TEXINFO]);
	CMod_LoadLeafs(&header.lumps[LUMP_LEAFS]);
	CMod_LoadLeafBrushes(name, &header.lumps[LUMP_LEAFBRUSHES]);
	CMod_LoadPlanes(&header.lumps[LUMP_PLANES]);
	CMod_LoadBrushes(name, &header.lumps[LUMP_BRUSHES]);
	CMod_LoadBrushSides(&header.lumps[LUMP_BRUSHSIDES]);
	CMod_LoadSubmodels(name, &header.lumps[LUMP_MODELS]);
	CMod_LoadNodes(name, &header.lumps[LUMP_NODES]);
	CMod_CheckReferences(name);

	{
		int bad;
		const char *why = CMod_CheckNodeTree(map_nodes, numnodes, numleafs, &bad);

		if (why)
		{
			CM_Refuse("%s: Map %s node graph is not a tree: %s %d",
				__func__, name, why, bad);
		}
	}

	CMod_LoadAreas(&header.lumps[LUMP_AREAS]);
	CMod_LoadAreaPortals(&header.lumps[LUMP_AREAPORTALS]);
	CMod_CheckAreas(name);
	CMod_LoadVisibility(name, &header.lumps[LUMP_VISIBILITY]);
	CMod_CheckLeafClusters(name);
	/* From kmquake2: adding an extra parameter for .ent support. */
	CMod_LoadEntityString(&header.lumps[LUMP_ENTITIES], name);

	FS_FreeFile(cmod_base);
	cmod_base = NULL;

	CM_InitBoxHull();

	memset(portalopen, 0, sizeof(portalopen));
	FloodAreaConnections();

	strcpy(map_name, name);

	return &map_cmodels[0];
}

cmodel_t *
CM_InlineModel(const char *name)
{
	int num;

	if (!name || (name[0] != '*'))
	{
		Com_Error(ERR_DROP, "%s: bad name", __func__);
		return NULL;
	}

	num = (int)strtol(name + 1, (char **)NULL, 10);

	if ((num < 1) || (num >= numcmodels))
	{
		Com_Error(ERR_DROP, "%s: bad number", __func__);
		return NULL;
	}

	return &map_cmodels[num];
}

int
CM_NumClusters(void)
{
	return numclusters;
}

int
CM_NumInlineModels(void)
{
	return numcmodels;
}

char *
CM_EntityString(void)
{
	return map_entitystring;
}

int
CM_LeafContents(int leafnum)
{
	if ((leafnum < 0) || (leafnum >= numleafs))
	{
		Com_Error(ERR_DROP, "CM_LeafContents: bad number");
	}

	return map_leafs[leafnum].contents;
}

int
CM_LeafCluster(int leafnum)
{
	if ((leafnum < 0) || (leafnum >= numleafs))
	{
		Com_Error(ERR_DROP, "CM_LeafCluster: bad number");
	}

	return map_leafs[leafnum].cluster;
}

int
CM_LeafArea(int leafnum)
{
	if ((leafnum < 0) || (leafnum >= numleafs))
	{
		Com_Error(ERR_DROP, "CM_LeafArea: bad number");
	}

	return map_leafs[leafnum].area;
}

void
CM_DecompressVis(byte *in, byte *out)
{
	int c;
	byte *out_p;
	const byte *end;
	int row;

	row = (numclusters + 7) >> 3;
	out_p = out;

	if (!in || !numvisibility)
	{
		/* no vis info, so make all visible */
		while (row)
		{
			*out_p++ = 0xff;
			row--;
		}

		return;
	}

	/* the input ends with the visibility lump */
	end = map_visibility + numvisibility;

	do
	{
		if ((in >= end) || (!*in && (end - in < 2)))
		{
			/* the input ran out: the rest of the row is visible */
			while (out_p - out < row)
			{
				*out_p++ = 0xff;
			}

			return;
		}

		if (*in)
		{
			*out_p++ = *in++;
			continue;
		}

		c = in[1];
		in += 2;

		if ((out_p - out) + c > row)
		{
			c = row - (out_p - out);
			Com_DPrintf("warning: Vis decompression overrun\n");
		}

		while (c)
		{
			*out_p++ = 0;
			c--;
		}
	}
	while (out_p - out < row);
}

/*
 * The input of a cluster's PVS or PHS row, or NULL (the no-vis row, all
 * visible) for a cluster the lump has no offsets for. The offset is
 * checked before the pointer is formed (FIX137): CMod_LoadVisibility
 * already refused one outside the lump, so this only keeps a pointer
 * outside map_visibility from ever being made.
 */
static byte *
CM_ClusterVisInput(int cluster, int which)
{
	int ofs;

	if (!numvisibility || (cluster < 0) || (cluster >= map_vis->numclusters))
	{
		return NULL;
	}

	ofs = LittleLong(map_vis->bitofs[cluster][which]);

	if ((ofs < 0) || (ofs > numvisibility))
	{
		return NULL;
	}

	return map_visibility + ofs;
}

byte *
CM_ClusterPVS(int cluster)
{
	if (cluster == -1)
	{
		memset(pvsrow, 0, (numclusters + 7) >> 3);
	}
	else
	{
		CM_DecompressVis(CM_ClusterVisInput(cluster, DVIS_PVS), pvsrow);
	}

	return pvsrow;
}

byte *
CM_ClusterPHS(int cluster)
{
	if (cluster == -1)
	{
		memset(phsrow, 0, (numclusters + 7) >> 3);
	}
	else
	{
		CM_DecompressVis(CM_ClusterVisInput(cluster, DVIS_PHS), phsrow);
	}

	return phsrow;
}

