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
 * The node graph, the visibility input and the area portal number of a
 * map, in the two loaders a map passes through: the collision model
 * (src/common/collision.c, CM_LoadMap, linked into the suite) and the
 * renderers' shared loader (src/client/refresh/files/models.c,
 * Mod_LoadNodes, compiled into this file whole because nothing else in
 * the suite links it). Each case generates its map here and feeds the
 * same bytes to both loaders.
 *
 * - The node graph must be a forest (FIX43): no node or leaf with two
 *   parents, no node on a cycle, no path from a root deeper than the
 *   bound. Both loaders refuse such a graph with Com_Error(ERR_DROP) and
 *   name the map; a stock-shaped map and a chain at the bound load as
 *   before.
 * - CM_DecompressVis reads no byte past the visibility lump (FIX23, D1):
 *   the lump is made exactly MAX_MAP_VISIBILITY bytes long, so a read
 *   past it leaves the global array and the address sanitizer reports
 *   it, and the rest of a row whose input runs out is visible.
 * - CM_SetAreaPortalState refuses a portal number equal to the portal
 *   count and above it (FIX23, D3).
 * - The collision model bounds a leaf's cluster and every visibility
 *   offset (FIX137, cmvis_*): a lump whose count or offsets do not fit
 *   it and a leaf whose cluster is below -1 or (with visibility) one the
 *   lump has no offsets for are refused at load, the inclusive offset
 *   edges 0 and the lump's length load, and CM_ClusterPVS and
 *   CM_ClusterPHS answer any other
 *   cluster outside the lump with the no-vis row.
 * - The lumps of a map may start anywhere in the file (FIX496).
 *
 * =======================================================================
 */

#include "test.h"

#include <limits.h>
#include <sys/mman.h>
#include <unistd.h>

qboolean CM_ReadPortalState(FILE *f); /* src/common/collision.c; no header has it */

/* the hunks that the loaders of models.c began and did not free: a refusal leaves none */
static int t_hunks;

static void *
t_hunk_begin(int maxsize)
{
	t_hunks++;
	return Hunk_Begin(maxsize);
}

static void
t_hunk_free(void *base)
{
	t_hunks--;
	Hunk_Free(base);
}

#define Hunk_Begin t_hunk_begin
#define Hunk_Free t_hunk_free
#include "../../src/client/refresh/files/models.c"
#undef Hunk_Begin
#undef Hunk_Free
#include "placedmap.h"

/* Each renderer supplies this; the node loader never calls it. */
struct image_s *
GetTexImage(const char *name, findimage_t find_image)
{
	(void)name;
	(void)find_image;
	return NULL;
}

/* The depth bound of both loaders (MAX_NODE_DEPTH in each). */
#define T_DEPTH 1024

#define G_MAXNODES (T_DEPTH + 8)
#define G_MAXLEAFS (G_MAXNODES + 2)

typedef struct
{
	dnode_t nodes[G_MAXNODES];
	int nnodes;
	dleaf_t leafs[G_MAXLEAFS];
	int nleafs;
	dmodel_t models[2];
	int nmodels;
	dareaportal_t portals[4];
	int nportals;
	darea_t areas[4];	/* the area lump when nareas is set, else one empty area */
	int nareas;
	int noarealump;	/* a zero-length area lump (no area at all) */
	const byte *vistail;	/* the last bytes of the visibility lump */
	int nvistail;
	/* the face lumps (FIX118), written when nfaces is set */
	dface_t faces[3];
	int nfaces;
	int surfedges[8];
	int nsurfedges;
	dedge_t edges[8];
	int nedges;
	dvertex_t verts[4];
	int nverts;
	int vis[8];		/* a small visibility lump, written when nvis is set */
	int nvis;
	texinfo_t texinfos[3];	/* the texinfo lump when ntexinfo is set, else one texinfo */
	int ntexinfo;
} gmap_t;

static gmap_t g;
static byte *gbuf;
static int gserial;

/* Leaf 0 is the solid error leaf no node names, as in every stock map. */
static void
g_leafs(int n)
{
	int i;

	memset(g.leafs, 0, sizeof(g.leafs));
	g.nleafs = n;
	g.leafs[0].contents = CONTENTS_SOLID;

	for (i = 1; i < n; i++)
	{
		g.leafs[i].cluster = -1;
	}

	/* leaf 1 is solid and holds the one brush */
	g.leafs[1].contents = CONTENTS_SOLID;
	g.leafs[1].numleafbrushes = 1;
}

static void
g_node(int i, int plane, int front, int back)
{
	g.nodes[i].planenum = plane;
	g.nodes[i].children[0] = front;
	g.nodes[i].children[1] = back;
}

#define LEAF(n) (-1 - (n))

/*
 * Stock-shaped: the world is node 0 on x = 0 with the solid leaf 1 behind
 * it and node 1 on y = 0 in front (leafs 2 and 3, clusters 0 and 1); the
 * one submodel has its own node 2 and leafs 4 and 5.
 */
static void
g_default(void)
{
	memset(&g, 0, sizeof(g));
	g_leafs(6);
	g.leafs[2].cluster = 0;
	g.leafs[3].cluster = 1;
	g_node(0, 0, 1, LEAF(1));
	g_node(1, 1, LEAF(2), LEAF(3));
	g_node(2, 1, LEAF(4), LEAF(5));
	g.nnodes = 3;
	g.models[0].mins[0] = g.models[0].mins[1] = g.models[0].mins[2] = -64;
	g.models[0].maxs[0] = g.models[0].maxs[1] = g.models[0].maxs[2] = 64;
	g.models[0].headnode = 0;
	g.models[1].headnode = 2;
	g.nmodels = 2;
}

/* Serialises g into gbuf; every lump 4-byte aligned. */
static int
g_build(void)
{
	static const char ents[] = "{\n\"classname\" \"worldspawn\"\n}\n";
	dheader_t *h;
	dplane_t planes[2];
	texinfo_t tex;
	unsigned short leafbrush = 0;
	dbrush_t brush;
	dbrushside_t side;
	darea_t area;
	int ofs = sizeof(dheader_t);

	if (!gbuf)
	{
		gbuf = malloc(MAX_MAP_VISIBILITY + 0x40000);
	}

	memset(gbuf, 0, MAX_MAP_VISIBILITY + 0x40000);
	memset(planes, 0, sizeof(planes));
	planes[0].normal[0] = 1;
	planes[0].type = PLANE_X;
	planes[1].normal[1] = 1;
	planes[1].type = PLANE_Y;
	memset(&tex, 0, sizeof(tex));
	Q_strlcpy(tex.texture, "e1u1/floor1_1", sizeof(tex.texture));
	memset(&brush, 0, sizeof(brush));
	brush.numsides = 1;
	brush.contents = CONTENTS_SOLID;
	memset(&side, 0, sizeof(side));
	memset(&area, 0, sizeof(area));

	h = (dheader_t *)gbuf;
	h->ident = IDBSPHEADER;
	h->version = BSPVERSION;

#define LUMP(N, PTR, LEN) \
	do { \
		h->lumps[N].fileofs = ofs; \
		h->lumps[N].filelen = (LEN); \
		memcpy(gbuf + ofs, (PTR), (LEN)); \
		ofs += ((LEN) + 3) & ~3; \
	} while (0)

	LUMP(LUMP_ENTITIES, ents, (int)sizeof(ents));
	LUMP(LUMP_PLANES, planes, (int)sizeof(planes));
	LUMP(LUMP_NODES, g.nodes, g.nnodes * (int)sizeof(dnode_t));
	if (g.ntexinfo)
	{
		LUMP(LUMP_TEXINFO, g.texinfos, g.ntexinfo * (int)sizeof(texinfo_t));
	}
	else
	{
		LUMP(LUMP_TEXINFO, &tex, (int)sizeof(tex));
	}
	LUMP(LUMP_LEAFS, g.leafs, g.nleafs * (int)sizeof(dleaf_t));
	LUMP(LUMP_LEAFBRUSHES, &leafbrush, (int)sizeof(leafbrush));
	LUMP(LUMP_MODELS, g.models, g.nmodels * (int)sizeof(dmodel_t));
	LUMP(LUMP_BRUSHES, &brush, (int)sizeof(brush));
	LUMP(LUMP_BRUSHSIDES, &side, (int)sizeof(side));
	if (g.noarealump)
	{
		LUMP(LUMP_AREAS, &area, 0);
	}
	else if (g.nareas)
	{
		LUMP(LUMP_AREAS, g.areas, g.nareas * (int)sizeof(darea_t));
	}
	else
	{
		LUMP(LUMP_AREAS, &area, (int)sizeof(area));
	}
	LUMP(LUMP_AREAPORTALS, g.portals, g.nportals * (int)sizeof(dareaportal_t));

	if (g.nfaces)
	{
		LUMP(LUMP_FACES, g.faces, g.nfaces * (int)sizeof(dface_t));
		LUMP(LUMP_SURFEDGES, g.surfedges, g.nsurfedges * (int)sizeof(int));
		LUMP(LUMP_EDGES, g.edges, g.nedges * (int)sizeof(dedge_t));
		LUMP(LUMP_VERTEXES, g.verts, g.nverts * (int)sizeof(dvertex_t));
	}

	if (g.nvis)
	{
		LUMP(LUMP_VISIBILITY, g.vis, g.nvis * (int)sizeof(int));
	}

#undef LUMP

	if (g.nvistail)
	{
		/* MAX_MAP_VISIBILITY bytes: numclusters, every offset at the
		   tail, zeros, the tail as the lump's last bytes */
		byte *vis = gbuf + ofs;
		int *ints = (int *)vis;
		int tailofs = MAX_MAP_VISIBILITY - g.nvistail;
		int c, numclusters = 24;

		ints[0] = numclusters;

		for (c = 0; c < numclusters; c++)
		{
			ints[1 + 2 * c] = tailofs;
			ints[2 + 2 * c] = tailofs;
		}

		memcpy(vis + tailofs, g.vistail, g.nvistail);
		h->lumps[LUMP_VISIBILITY].fileofs = ofs;
		h->lumps[LUMP_VISIBILITY].filelen = MAX_MAP_VISIBILITY;
		ofs += MAX_MAP_VISIBILITY;
	}

	return ofs;
}

/* Writes gbuf under a fresh name (CM_LoadMap caches by name). */
static const char *
g_write(int len)
{
	static char name[MAX_QPATH];
	char rel[MAX_OSPATH];

	Com_sprintf(name, sizeof(name), "maps/t_graph%d.bsp", gserial++);
	Com_sprintf(rel, sizeof(rel), "data/baseq2/%s", name);
	t_write_file(rel, gbuf, len);
	return name;
}

/* The renderer side: the shared loader over the same bytes. */
static mleaf_t r_leafs[G_MAXLEAFS];
static cplane_t r_planes[2];
static mnode_t *r_nodes;
static int r_numnodes;
static void *r_hunk;

static void
r_load(const char *name)
{
	const dheader_t *h = (const dheader_t *)gbuf;
	int i;

	memset(r_leafs, 0, sizeof(r_leafs));

	for (i = 0; i < g.nleafs; i++)
	{
		r_leafs[i].contents = g.leafs[i].contents;
	}

	memset(r_planes, 0, sizeof(r_planes));
	r_planes[0].normal[0] = 1;
	r_planes[0].type = PLANE_X;
	r_planes[1].normal[1] = 1;
	r_planes[1].type = PLANE_Y;
	r_nodes = NULL;
	r_numnodes = 0;
	r_hunk = Hunk_Begin(G_MAXNODES * sizeof(mnode_t) + 4096);
	Mod_LoadNodes(name, r_planes, 2, r_leafs, g.nleafs, &r_nodes,
		&r_numnodes, gbuf, &h->lumps[LUMP_NODES]);
}

static void
r_free(void)
{
	/* Hunk_Free needs the size Hunk_End records */
	Hunk_End();
	Hunk_Free(r_hunk);
	r_hunk = NULL;
}

static int
r_leafat(float x, float y)
{
	vec3_t p;

	VectorSet(p, x, y, 0);
	return (int)(Mod_PointInLeaf(p, r_nodes) - r_leafs);
}

static int
cm_leafat(float x, float y)
{
	vec3_t p;

	VectorSet(p, x, y, 0);
	return CM_PointLeafnum(p);
}

TEST(bspgraph_stock_shape)
{
	const char *name;
	unsigned checksum;
	vec3_t a = { 10, 10, 0 }, b = { -10, 10, 0 }, zero = { 0, 0, 0 };
	trace_t tr;

	g_default();
	name = g_write(g_build());

	T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);
	T_EQ_INT(cm_leafat(10, 10), 2);
	T_EQ_INT(cm_leafat(10, -10), 3);
	T_EQ_INT(cm_leafat(-10, 10), 1);
	T_EQ_INT(CM_PointContents(b, 0), CONTENTS_SOLID);
	T_EQ_INT(CM_PointContents(b, 2), 0);
	tr = CM_BoxTrace(a, b, zero, zero, 0, MASK_SOLID);
	T_CHECK(tr.fraction > 0.49f && tr.fraction < 0.5f);
	T_EQ_INT(tr.contents, CONTENTS_SOLID);

	r_load(name);
	T_EQ_INT(r_numnodes, 3);
	T_EQ_INT(r_leafat(10, 10), 2);
	T_EQ_INT(r_leafat(10, -10), 3);
	T_EQ_INT(r_leafat(-10, 10), 1);
	T_CHECK(r_nodes[0].parent == NULL);
	T_CHECK(r_nodes[1].parent == &r_nodes[0]);
	T_CHECK(r_leafs[3].parent == &r_nodes[1]);
	r_free();
}

/* A chain of n nodes, each with a leaf behind it, the last also in front. */
static void
g_chain(int n)
{
	int i;

	memset(&g, 0, sizeof(g));
	g_leafs(n + 2);

	for (i = 0; i < n; i++)
	{
		g_node(i, 0, (i + 1 < n) ? i + 1 : LEAF(n + 1), LEAF(i + 1));
	}

	g.nnodes = n;
	g.models[0].headnode = 0;
	g.nmodels = 1;
}

/* node 0 -> 1 -> 2, and node 2's front child is the root again */
static void
s_back_to_root(void)
{
	g_chain(3);
	g.nodes[2].children[0] = 0;
}

/* node 0 -> 1 -> 2, and node 2's front child is its parent */
static void
s_back_to_parent(void)
{
	g_chain(3);
	g.nodes[2].children[0] = 1;
}

/* node 0 -> 1 -> 2 and a ring 3 -> 4 -> 3 no root reaches, which the
   submodel names as its head */
static void
s_ring(void)
{
	g_chain(3);
	g_leafs(8);
	g_node(3, 0, 4, LEAF(5));
	g_node(4, 0, 3, LEAF(6));
	g.nnodes = 5;
	g.models[1].headnode = 3;
	g.nmodels = 2;
}

/* node 0 -> 1 and 2, both of which have node 3 in front */
static void
s_shared_node(void)
{
	memset(&g, 0, sizeof(g));
	g_leafs(6);
	g_node(0, 0, 1, 2);
	g_node(1, 1, 3, LEAF(1));
	g_node(2, 1, 3, LEAF(2));
	g_node(3, 1, LEAF(3), LEAF(4));
	g.nnodes = 4;
	g.nmodels = 1;
}

/* node 0 has leaf 2 behind it, and node 1 in front has it too */
static void
s_shared_leaf(void)
{
	memset(&g, 0, sizeof(g));
	g_leafs(4);
	g_node(0, 0, 1, LEAF(2));
	g_node(1, 1, LEAF(2), LEAF(3));
	g.nnodes = 2;
	g.nmodels = 1;
}

/* one node with the same leaf on both sides */
static void
s_same_leaf_twice(void)
{
	memset(&g, 0, sizeof(g));
	g_leafs(3);
	g_node(0, 0, LEAF(2), LEAF(2));
	g.nnodes = 1;
	g.nmodels = 1;
}

static void s_chain_past_bound(void) { g_chain(T_DEPTH + 1); }

/* Both loaders refuse the map with ERR_DROP, name it and say why. */
static void
refused_by_both(const char *what, void (*shape)(void), const char *why)
{
	const char *name;
	unsigned checksum;

	shape();
	name = g_write(g_build());

	T_EXPECT_DROP(CM_LoadMap(name, false, &checksum));
	if (!strstr(t_console(), name) || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "%s: collision message: %s", what, t_console());
	}

	T_EXPECT_DROP(r_load(name));
	if (!strstr(t_console(), name) || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "%s: renderer message: %s", what, t_console());
	}

	r_free();
}

#define CYCLE "not a tree: cycle through node 0"
#define TWICE "not a tree: child with a second parent"
#define DEEP "not a tree: path too deep at 1024"

TEST(bspgraph_back_to_root) { refused_by_both("back to root", s_back_to_root, CYCLE); }
TEST(bspgraph_back_to_parent) { refused_by_both("back to parent", s_back_to_parent, TWICE " 1"); }
TEST(bspgraph_ring) { refused_by_both("ring", s_ring, "not a tree: cycle through node 3"); }
TEST(bspgraph_shared_node) { refused_by_both("shared node", s_shared_node, TWICE " 3"); }
TEST(bspgraph_shared_leaf) { refused_by_both("shared leaf", s_shared_leaf, TWICE " -3"); }
TEST(bspgraph_same_leaf_twice) { refused_by_both("same leaf twice", s_same_leaf_twice, TWICE " -3"); }
TEST(bspgraph_chain_past_bound) { refused_by_both("chain past bound", s_chain_past_bound, DEEP); }

/* The collision model refuses a map without nodes first ("with no
   nodes"); the renderer's loader must not walk an empty node array. */
TEST(bspgraph_renderer_no_nodes)
{
	const char *name;

	g_default();
	g.nnodes = 0;
	name = g_write(g_build());

	T_EXPECT_DROP(r_load(name));
	T_CONSOLE_HAS("not a tree: node or leaf count 0");
	r_free();
}

/* The renderers' walks tell a leaf from a node by its contents: a leaf
   whose contents read as CONTENTS_NODE is refused before any walk, and
   a leaf with other contents loads. */
TEST(bspgraph_renderer_leaf_node_contents)
{
	const char *name;

	g_default();
	g.leafs[2].contents = CONTENTS_NODE;
	name = g_write(g_build());

	T_EXPECT_DROP(r_load(name));
	T_CONSOLE_HAS("leaf 2 of");
	T_CONSOLE_HAS("has the node contents");
	r_free();

	g_default();
	g.leafs[2].contents = CONTENTS_NODE - 1;
	name = g_write(g_build());
	r_load(name);
	T_CHECK(r_leafs[2].parent != NULL);
	r_free();
}

TEST(bspgraph_chain_at_bound)
{
	const char *name;
	unsigned checksum;
	vec3_t a = { 10, 0, 0 }, b = { -10, 0, 0 }, zero = { 0, 0, 0 };
	trace_t tr;

	T_EQ_INT(MAX_NODE_DEPTH, T_DEPTH);
	g_chain(T_DEPTH);
	name = g_write(g_build());

	T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);
	T_EQ_INT(cm_leafat(10, 0), T_DEPTH + 1);
	T_EQ_INT(cm_leafat(-10, 0), 1);
	tr = CM_BoxTrace(a, b, zero, zero, 0, MASK_SOLID);
	T_CHECK(tr.fraction > 0.49f && tr.fraction < 0.5f);

	r_load(name);
	T_EQ_INT(r_leafat(10, 0), T_DEPTH + 1);
	T_CHECK(r_leafs[T_DEPTH + 1].parent == &r_nodes[T_DEPTH - 1]);
	r_free();
}

/* The PVS row of cluster 0 (24 clusters, 3 bytes) decoded from a lump
   that ends with the given bytes. */
static void
vis_row(const byte *tail, int ntail, byte *row)
{
	const char *name;
	unsigned checksum;

	g_default();
	g.leafs[3].cluster = 23;
	g.vistail = tail;
	g.nvistail = ntail;
	name = g_write(g_build());
	T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);
	T_EQ_INT(CM_NumClusters(), 24);
	memcpy(row, CM_ClusterPVS(0), 3);
}

TEST(bspgraph_vis_ends_at_lump_end)
{
	static const byte run_last[] = { 0x11, 0x00, 0x02 };
	static const byte byte_last[] = { 0x00, 0x02, 0x33 };
	byte row[3];

	/* the count of a zero run is the lump's last byte */
	vis_row(run_last, sizeof(run_last), row);
	T_EQ_INT(row[0], 0x11);
	T_EQ_INT(row[1], 0x00);
	T_EQ_INT(row[2], 0x00);

	/* a literal byte is the lump's last byte */
	vis_row(byte_last, sizeof(byte_last), row);
	T_EQ_INT(row[0], 0x00);
	T_EQ_INT(row[1], 0x00);
	T_EQ_INT(row[2], 0x33);
}

TEST(bspgraph_vis_run_count_past_end)
{
	static const byte tail[] = { 0x11, 0x00 };
	byte row[3];

	vis_row(tail, sizeof(tail), row);
	T_EQ_INT(row[0], 0x11);
	T_EQ_INT(row[1], 0xff);
	T_EQ_INT(row[2], 0xff);
}

TEST(bspgraph_vis_zero_runs_at_end)
{
	static const byte tail[] = { 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	byte row[3];

	vis_row(tail, sizeof(tail), row);
	T_EQ_INT(row[0], 0x11);
	T_EQ_INT(row[1], 0xff);
	T_EQ_INT(row[2], 0xff);
}

TEST(bspgraph_areaportal_bound)
{
	const char *name;
	unsigned checksum;

	g_default();
	g.nportals = 3;
	name = g_write(g_build());
	T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);

	CM_SetAreaPortalState(2, true);
	T_EXPECT_DROP(CM_SetAreaPortalState(3, true));
	T_CONSOLE_HAS("areaportal > numareaportals");
	T_EXPECT_DROP(CM_SetAreaPortalState(4, true));
	T_CONSOLE_HAS("areaportal > numareaportals");
	T_EXPECT_DROP(CM_SetAreaPortalState(-1, true));
	CM_SetAreaPortalState(2, false);
}

/*
 * The collision model's visibility (FIX137): CMod_LoadVisibility refuses
 * a lump whose cluster count does not fit it or whose PVS or PHS offset
 * is outside it, CM_LoadMap refuses a leaf whose cluster is neither -1
 * nor below the lump's count, and CM_ClusterPVS and CM_ClusterPHS answer
 * a cluster outside the lump with the no-vis row (all visible). The
 * stock shape is g_default's two clusters in a 24-byte lump: the count,
 * the four offsets, then one byte of each row.
 */
static void
v_map(void)
{
	g.vis[0] = 2;
	g.vis[1] = 20;	/* cluster 0 PVS */
	g.vis[2] = 21;	/* cluster 0 PHS */
	g.vis[3] = 22;	/* cluster 1 PVS */
	g.vis[4] = 23;	/* cluster 1 PHS */
	g.vis[5] = LittleLong(0x02030201);	/* bytes 20..23: 01 02 03 02 */
	g.nvis = 6;
}

static const char *
v_load(void)
{
	return g_write(g_build());
}

TEST(cmvis_stock_shape_rows)
{
	unsigned checksum;

	g_default();
	v_map();
	T_REQUIRE(CM_LoadMap(v_load(), false, &checksum) != NULL);
	T_EQ_INT(CM_NumClusters(), 2);
	T_EQ_INT(CM_ClusterPVS(0)[0], 0x01);
	T_EQ_INT(CM_ClusterPHS(0)[0], 0x02);
	T_EQ_INT(CM_ClusterPVS(1)[0], 0x03);
	T_EQ_INT(CM_ClusterPHS(1)[0], 0x02);
	T_EQ_INT(CM_ClusterPVS(-1)[0], 0x00);
	T_EQ_INT(CM_ClusterPHS(-1)[0], 0x00);
}

/* a map that must be refused at load, with why in the message */
static void
v_refused(const char *why)
{
	const char *name = v_load();
	unsigned checksum;

	T_EXPECT_DROP(CM_LoadMap(name, false, &checksum));
	if (!strstr(t_console(), name) || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "message: %s", t_console());
	}
}

TEST(cmvis_leaf_cluster_minus_two)
{
	g_default();
	v_map();
	g.leafs[3].cluster = -2;
	v_refused("leaf 3 has cluster -2, the visibility has 2 clusters");
}

TEST(cmvis_leaf_cluster_at_count)
{
	g_default();
	v_map();
	g.leafs[3].cluster = 2;
	v_refused("leaf 3 has cluster 2, the visibility has 2 clusters");
}

TEST(cmvis_pvs_offset_negative)
{
	g_default();
	v_map();
	g.vis[3] = -4;
	v_refused("cluster 1 has its visibility at -4, outside 24 bytes");
}

TEST(cmvis_phs_offset_past_lump)
{
	g_default();
	v_map();
	g.vis[2] = 25;
	v_refused("cluster 0 has its visibility at 25, outside 24 bytes");
}

TEST(cmvis_clusters_past_lump)
{
	g_default();
	v_map();
	g.vis[0] = 3;	/* three clusters' offsets do not fit in 24 bytes */
	v_refused("visibility of 3 clusters in 24 bytes");

	g_default();
	v_map();
	g.vis[0] = -1;
	v_refused("visibility of -1 clusters in 24 bytes");

	/* a lump of 2 bytes, too short for its count */
	g_default();
	v_map();
	g.nvis = 1;
	{
		int len = g_build();
		const char *name;
		unsigned checksum;

		((dheader_t *)gbuf)->lumps[LUMP_VISIBILITY].filelen = 2;
		name = g_write(len);
		T_EXPECT_DROP(CM_LoadMap(name, false, &checksum));
		T_CONSOLE_HAS("has 2 bytes of visibility");
	}
}

/*
 * Defence in depth: a cluster the lump has no offsets for (a leaf of a
 * map without visibility may carry any cluster of 0 or more, and a
 * caller may pass any) is answered with the no-vis row, reading nothing before or after
 * the lump's table. Cluster 2's offsets would be the row bytes, and -2's
 * the 16 bytes before map_visibility.
 */
TEST(cmvis_cluster_outside_lump_is_novis)
{
	unsigned checksum;

	g_default();
	v_map();
	g.vis[5] = LittleLong(-1000);	/* cluster 2's PVS offset, if read */
	T_REQUIRE(CM_LoadMap(v_load(), false, &checksum) != NULL);
	T_EQ_INT(CM_ClusterPVS(2)[0], 0xff);
	T_EQ_INT(CM_ClusterPHS(2)[0], 0xff);
	T_EQ_INT(CM_ClusterPVS(-2)[0], 0xff);
	T_EQ_INT(CM_ClusterPHS(-2)[0], 0xff);
	T_EQ_INT(CM_ClusterPVS(0)[0], 0x18);	/* the low byte of -1000 */
}

/*
 * Without visibility a leaf's cluster of 0 or more is not bounded, and
 * every row but -1's is all visible, as before. A cluster below -1 is
 * refused with or without visibility (FIX137 round 2): the server skips
 * only -1 when it links an entity, and indexes its fat PVS and PHS rows
 * and CM_HeadnodeVisible's row by the cluster.
 */
TEST(cmvis_no_vis_any_cluster)
{
	unsigned checksum;

	g_default();
	g.leafs[3].cluster = 7;
	T_REQUIRE(CM_LoadMap(v_load(), false, &checksum) != NULL);
	T_EQ_INT(CM_ClusterPVS(0)[0], 0xff);
	T_EQ_INT(CM_ClusterPVS(7)[0], 0xff);
	T_EQ_INT(CM_ClusterPVS(-2)[0], 0xff);
	T_EQ_INT(CM_ClusterPHS(-2)[0], 0xff);
	T_EQ_INT(CM_ClusterPVS(-1)[0], 0x00);

	g_default();
	g.leafs[3].cluster = -2;
	v_refused("leaf 3 has cluster -2, the visibility has 0 clusters");

	g_default();
	g.leafs[3].cluster = -32768;
	v_refused("leaf 3 has cluster -32768, the visibility has 0 clusters");
}

/*
 * The offset bound is inclusive at both ends: an offset of 0 (the count's
 * own bytes, here 02 00 00 00) and one equal to the lump's length (no
 * input: the row is all visible) both load.
 */
TEST(cmvis_offset_at_lump_edges)
{
	unsigned checksum;

	g_default();
	v_map();
	g.vis[1] = 0;	/* cluster 0 PVS at the lump's start */
	g.vis[4] = 24;	/* cluster 1 PHS at the lump's end */
	T_REQUIRE(CM_LoadMap(v_load(), false, &checksum) != NULL);
	T_EQ_INT(CM_ClusterPVS(0)[0], 0x02);
	T_EQ_INT(CM_ClusterPHS(0)[0], 0x02);
	T_EQ_INT(CM_ClusterPVS(1)[0], 0x03);
	T_EQ_INT(CM_ClusterPHS(1)[0], 0xff);
}

/*
 * The shared BSP checks (FIX118) every renderer's Mod_LoadBrushModel runs
 * before it reads a lump, in its order: the lumps, the visibility, the
 * nodes, the face edges, the leaves. The stock shape gets one triangle (face 0 of
 * node 0) and a two-cluster visibility lump; each hostile map breaks one
 * bound and is refused by its check with the reason, the checks before
 * it passing.
 */
static char c_why[256];

/* the index of the check that refuses gbuf, or 5 when all five pass */
static int
c_check(int len)
{
	const dheader_t *h = (const dheader_t *)gbuf;

	c_why[0] = '\0';

	if (!Mod_CheckLumps(gbuf, h, len, c_why, sizeof(c_why)))
	{
		return 0;
	}

	if (!Mod_CheckVis(gbuf, h, c_why, sizeof(c_why)))
	{
		return 1;
	}

	if (!Mod_CheckNodes(gbuf, h, c_why, sizeof(c_why)))
	{
		return 2;
	}

	if (!Mod_CheckFaceEdges(gbuf, h, c_why, sizeof(c_why)))
	{
		return 3;
	}

	if (!Mod_CheckLeafs(gbuf, h, c_why, sizeof(c_why)))
	{
		return 4;
	}

	return 5;
}

static void
c_default(void)
{
	g_default();
	g.nverts = 3;
	g.edges[1].v[0] = 0;
	g.edges[1].v[1] = 1;
	g.edges[2].v[0] = 1;
	g.edges[2].v[1] = 2;
	g.edges[3].v[0] = 2;
	g.edges[3].v[1] = 0;
	g.nedges = 4;	/* edge 0 is unused, as in every stock map */
	g.surfedges[0] = 1;
	g.surfedges[1] = 2;
	g.surfedges[2] = -3;
	g.nsurfedges = 3;
	g.faces[0].firstedge = 0;
	g.faces[0].numedges = 3;
	g.nfaces = 1;
	g.nodes[0].firstface = 0;
	g.nodes[0].numfaces = 1;
	/* two clusters in 24 bytes: the offsets, then one byte of each row */
	g.vis[0] = 2;
	g.vis[1] = 20;
	g.vis[2] = 21;
	g.vis[3] = 22;
	g.vis[4] = 23;
	g.nvis = 6;
}

#define C_REFUSED(LEN, CHECK, WHY) \
	do { \
		T_EQ_INT(c_check(LEN), (CHECK)); \
		if (!strstr(c_why, (WHY))) \
		{ \
			t_fail(__FILE__, __LINE__, "reason: %s", c_why); \
		} \
	} while (0)

TEST(bspcheck_stock_shape_passes)
{
	c_default();
	T_EQ_INT(c_check(g_build()), 5);
	T_EQ_STR(c_why, "");
}

TEST(bspcheck_lump_past_file_end)
{
	int len;

	c_default();
	len = g_build();
	((dheader_t *)gbuf)->lumps[LUMP_LEAFS].filelen = len;
	C_REFUSED(len, 0, "lump 8 (");

	/* the file cut 4 bytes short: its last lump passes the end */
	c_default();
	len = g_build();
	C_REFUSED(len - 4, 0, "is not inside the");

	/* a header cut short */
	C_REFUSED((int)sizeof(dheader_t) - 1, 0, "too short for a BSP header");
}

TEST(bspcheck_vis_offset_past_lump)
{
	c_default();
	g.vis[3] = 25;	/* the PVS of cluster 1 at 25 of 24 bytes */
	C_REFUSED(g_build(), 1, "cluster 1 has its visibility at 25, outside 24 bytes");

	c_default();
	g.vis[0] = 3;	/* three clusters' offsets do not fit in 24 bytes */
	C_REFUSED(g_build(), 1, "visibility of 3 clusters in 24 bytes");
}

TEST(bspcheck_node_child_out_of_range)
{
	c_default();
	g_node(1, 1, LEAF(2), 3);	/* node 3 of 3 */
	C_REFUSED(g_build(), 2, "node 1 names node 3");

	c_default();
	g_node(1, 1, LEAF(6), LEAF(3));	/* leaf 6 of 6 */
	C_REFUSED(g_build(), 2, "node 1 names leaf 6, the map has 6");

	c_default();
	g.nodes[1].firstface = 0;	/* face 0 in node 0 and node 1 */
	g.nodes[1].numfaces = 1;
	C_REFUSED(g_build(), 2, "node 1 has surfaces 0 to 1 of 1, or one of another node");

	c_default();
	g.nodes[0].numfaces = 2;	/* faces 0 and 1 of 1 */
	C_REFUSED(g_build(), 2, "node 0 has surfaces 0 to 2 of 1");

	c_default();
	g.models[0].headnode = 3;	/* model 0 at node 3 of 3 */
	C_REFUSED(g_build(), 2, "3 nodes and 2 models, model 0 at node 3");
}

TEST(bspcheck_face_edges_past_surfedges)
{
	c_default();
	g.faces[0].firstedge = 1;	/* surfedges 1 to 3 of 3 */
	C_REFUSED(g_build(), 3, "face 0 has 3 edges from 1, the map has 3");

	c_default();
	g.faces[0].numedges = 2;	/* fewer than 3 */
	C_REFUSED(g_build(), 3, "face 0 has 2 edges from 0");

	c_default();
	g.surfedges[2] = -4;	/* edge 4 of 4 */
	C_REFUSED(g_build(), 3, "face 0 names edge -4, the map has 4");

	c_default();
	g.edges[3].v[0] = 3;	/* vertex 3 of 3 */
	C_REFUSED(g_build(), 3, "face 0 has an edge past the 3 vertices");
}

/*
 * dnode_t.firstface and numfaces are unsigned short on disk: a map with
 * more than 32768 faces has nodes whose faces start at 32768 or beyond,
 * and Mod_LoadNodes reads them unsigned. The face lump is sized for
 * 0x8001 faces after the built lumps; node 1 holds the last of them.
 */
TEST(bspcheck_node_faces_past_32k)
{
	dheader_t *h;
	int len, ofs;

	c_default();
	g.nodes[1].firstface = 0x8000;
	g.nodes[1].numfaces = 1;
	len = g_build();
	h = (dheader_t *)gbuf;
	ofs = (len + 3) & ~3;
	h->lumps[LUMP_FACES].fileofs = ofs;
	h->lumps[LUMP_FACES].filelen = 0x8001 * (int)sizeof(dface_t);
	len = ofs + h->lumps[LUMP_FACES].filelen;
	T_REQUIRE(len <= MAX_MAP_VISIBILITY + 0x40000);

	c_why[0] = '\0';
	T_EQ_INT(Mod_CheckLumps(gbuf, h, len, c_why, sizeof(c_why)), true);
	T_EQ_INT(Mod_CheckNodes(gbuf, h, c_why, sizeof(c_why)), true);
	T_EQ_STR(c_why, "");

	/* one past the lump is still refused */
	((dnode_t *)(gbuf + h->lumps[LUMP_NODES].fileofs))[1].firstface = 0x8001;
	T_EQ_INT(Mod_CheckNodes(gbuf, h, c_why, sizeof(c_why)), false);
	T_CHECK(strstr(c_why, "node 1 has surfaces 32769 to 32770 of 32769") != NULL);
}

/* n texinfos and their nexts (0 or less ends a chain, as Mod_LoadTexinfo reads it) */
static void
c_texinfos(int n, int next0, int next1, int next2)
{
	int i;

	c_default();
	g.ntexinfo = n;

	for (i = 0; i < n; i++)
	{
		Q_strlcpy(g.texinfos[i].texture, "e1u1/floor1_1", sizeof(g.texinfos[i].texture));
	}

	g.texinfos[0].nexttexinfo = next0;
	g.texinfos[1].nexttexinfo = next1;
	g.texinfos[2].nexttexinfo = next2;
}

TEST(bspcheck_texinfo_chains)
{
	/* a stock animation, 1 -> 2 -> 1, and texinfo 0 not animated */
	c_texinfos(3, -1, 2, 1);
	T_EQ_INT(c_check(g_build()), 5);

	/* texinfo 0 runs into the 2-cycle 1 -> 2 -> 1 and never comes back */
	c_texinfos(3, 1, 2, 1);
	C_REFUSED(g_build(), 0, "a texinfo animation chain leaves the lump or never ends");

	/* a next of 3 in a lump of 3 */
	c_texinfos(3, -1, 3, -1);
	C_REFUSED(g_build(), 0, "a texinfo animation chain leaves the lump or never ends");

	/* a 32-byte name with no NUL */
	c_texinfos(3, -1, -1, -1);
	memset(g.texinfos[2].texture, 'a', sizeof(g.texinfos[2].texture));
	C_REFUSED(g_build(), 0, "texinfo 2 has an unterminated texture name");
}

/*
 * A header whose lumps are all empty at the end of the header, but lump,
 * filelen bytes of zeros there; the caller frees it.
 */
static byte *
c_flat(int lump, int filelen, int *len)
{
	byte *buf = calloc(1, sizeof(dheader_t) + (size_t)filelen);
	dheader_t *h = (dheader_t *)buf;
	int i;

	T_REQUIRE(buf != NULL);

	h->ident = IDBSPHEADER;
	h->version = BSPVERSION;

	for (i = 0; i < HEADER_LUMPS; i++)
	{
		h->lumps[i].fileofs = (int)sizeof(dheader_t);
	}

	h->lumps[lump].filelen = filelen;
	*len = (int)sizeof(dheader_t) + filelen;
	return buf;
}

TEST(bspcheck_lump_limits)
{
	byte *buf;
	int len;

	/* the lighting at its limit passes, one byte over it is refused */
	buf = c_flat(LUMP_LIGHTING, MAX_MAP_LIGHTING, &len);
	T_EQ_INT(Mod_CheckLumps(buf, (dheader_t *)buf, len, c_why, sizeof(c_why)), true);
	free(buf);

	buf = c_flat(LUMP_LIGHTING, MAX_MAP_LIGHTING + 1, &len);
	T_EQ_INT(Mod_CheckLumps(buf, (dheader_t *)buf, len, c_why, sizeof(c_why)), false);
	T_EQ_STR(c_why, "2097153 bytes of lighting, more than 2097152");
	free(buf);

	/* the edges at their limit pass, one over it is refused */
	buf = c_flat(LUMP_EDGES, MAX_MAP_EDGES * (int)sizeof(dedge_t), &len);
	T_EQ_INT(Mod_CheckLumps(buf, (dheader_t *)buf, len, c_why, sizeof(c_why)), true);
	free(buf);

	buf = c_flat(LUMP_EDGES, (MAX_MAP_EDGES + 1) * (int)sizeof(dedge_t), &len);
	T_EQ_INT(Mod_CheckLumps(buf, (dheader_t *)buf, len, c_why, sizeof(c_why)), false);
	T_EQ_STR(c_why, "128001 edges, more than 128000");
	free(buf);
}

/*
 * More clusters than MAX_MAP_LEAFS, in a visibility lump with room for
 * all their offsets (each 0, inside the lump): only the leaf bound
 * refuses it.
 */
TEST(bspcheck_vis_clusters_past_leafs)
{
	byte *buf;
	int len;

	buf = c_flat(LUMP_VISIBILITY, 4 + 8 * MAX_MAP_LEAFS, &len);
	*(int *)(buf + sizeof(dheader_t)) = MAX_MAP_LEAFS;
	T_EQ_INT(Mod_CheckVis(buf, (dheader_t *)buf, c_why, sizeof(c_why)), true);
	free(buf);

	buf = c_flat(LUMP_VISIBILITY, 4 + 8 * (MAX_MAP_LEAFS + 1), &len);
	*(int *)(buf + sizeof(dheader_t)) = MAX_MAP_LEAFS + 1;
	T_EQ_INT(Mod_CheckVis(buf, (dheader_t *)buf, c_why, sizeof(c_why)), false);
	T_EQ_STR(c_why, "visibility of 65537 clusters in 524300 bytes");
	free(buf);
}

/*
 * A leaf's cluster (a signed short) is -1 or one of the visibility's
 * clusters (FIX134): the renderers' ClusterPVS and R_MarkLeaves index the
 * offset table and the row by it. The stock shape has two clusters.
 */
TEST(bspcheck_leaf_cluster_past_numclusters)
{
	c_default();
	g.leafs[3].cluster = 2;
	C_REFUSED(g_build(), 4, "leaf 3 has cluster 2, the visibility has 2 clusters");
}

TEST(bspcheck_leaf_cluster_below_minus_one)
{
	c_default();
	g.leafs[2].cluster = -2;
	C_REFUSED(g_build(), 4, "leaf 2 has cluster -2, the visibility has 2 clusters");
}

TEST(bspcheck_leaf_cluster_below_minus_one_no_vis)
{
	/* refused without visibility too, as the collision model does */
	c_default();
	g.nvis = 0;
	g.leafs[2].cluster = -2;
	C_REFUSED(g_build(), 4, "leaf 2 has cluster -2, the visibility has 0 clusters");
}

TEST(bspcheck_leaf_cluster_bounds_pass)
{
	/* the last cluster and -1 pass; without visibility no cluster is read */
	c_default();
	g.leafs[2].cluster = 1;
	g.leafs[3].cluster = -1;
	T_EQ_INT(c_check(g_build()), 5);

	c_default();
	g.nvis = 0;
	g.leafs[3].cluster = 7;
	T_EQ_INT(c_check(g_build()), 5);
}

/*
 * The cases ref_metal's host test held for its own copies of these checks
 * (TASK198: rm_lump_ok, rm_face_edges_ok, rm_surfedge_ok, rm_vis_header_ok,
 * rm_world_head_ok, rm_node_tree_ok, rm_mark_once), now run against the
 * shared Mod_Check* the renderers call.
 */
static void
c_header_lump(int lump, int fileofs, int filelen)
{
	dheader_t *h = (dheader_t *)gbuf;

	h->lumps[lump].fileofs = fileofs;
	h->lumps[lump].filelen = filelen;
}

TEST(bspcheck_lump_ranges)
{
	int len;

	/* a negative offset or length, and offset plus length overflowing */
	c_default();
	len = g_build();
	c_header_lump(LUMP_LEAFS, -4, 4);
	C_REFUSED(len, 0, "lump 8 (");
	c_header_lump(LUMP_LEAFS, 4, -4);
	C_REFUSED(len, 0, "lump 8 (");
	c_header_lump(LUMP_LEAFS, 0x7fffffff, 0x7fffffff);
	C_REFUSED(len, 0, "lump 8 (");

	/* a lump ending exactly at the file's end passes, one byte more does not */
	c_default();
	len = g_build();
	c_header_lump(LUMP_ENTITIES, len - 4, 4);
	T_EQ_INT(c_check(len), 5);
	c_header_lump(LUMP_ENTITIES, len - 4, 5);
	C_REFUSED(len, 0, "lump 0 (");

	/* an offset need not be a multiple of 4 (FIX496), and one byte past the end is refused at any */
	c_default();
	len = g_build();
	c_header_lump(LUMP_ENTITIES, len - 3, 3);
	T_EQ_INT(c_check(len), 5);
	c_header_lump(LUMP_ENTITIES, len - 3, 4);
	C_REFUSED(len, 0, "lump 0 (");
	c_header_lump(LUMP_ENTITIES, len + 1, 0);
	C_REFUSED(len, 0, "lump 0 (");
}

TEST(bspcheck_face_edge_ranges)
{
	c_default();
	T_EQ_INT(c_check(g_build()), 5);	/* 3 edges from 0 of 3 surfedges */

	c_default();
	g.faces[0].firstedge = -1;
	C_REFUSED(g_build(), 3, "face 0 has 3 edges from -1");

	c_default();
	g.faces[0].numedges = -3;
	C_REFUSED(g_build(), 3, "face 0 has -3 edges from 0");

	c_default();
	g.faces[0].firstedge = 0x7fffffff;
	C_REFUSED(g_build(), 3, "face 0 has 3 edges from 2147483647");

	/* a surfedge names edges -(n-1) to n-1: n, -n and the most negative int are refused */
	c_default();
	g.surfedges[2] = 3;
	T_EQ_INT(c_check(g_build()), 5);
	g.surfedges[2] = -3;
	T_EQ_INT(c_check(g_build()), 5);
	g.surfedges[2] = 4;
	C_REFUSED(g_build(), 3, "face 0 names edge 4, the map has 4");
	g.surfedges[2] = -4;
	C_REFUSED(g_build(), 3, "face 0 names edge -4, the map has 4");
	g.surfedges[2] = -2147483647 - 1;
	C_REFUSED(g_build(), 3, "names edge -2147483648");
}

TEST(bspcheck_vis_header_bounds)
{
	dheader_t *h;
	int len;

	/* 2 clusters need 4 + 16 = 20 bytes: 20 passes (offsets inside it), 19 does not */
	c_default();
	g.vis[1] = g.vis[2] = g.vis[3] = g.vis[4] = 0;
	len = g_build();
	h = (dheader_t *)gbuf;
	h->lumps[LUMP_VISIBILITY].filelen = 20;
	T_EQ_INT(c_check(len), 5);
	h->lumps[LUMP_VISIBILITY].filelen = 19;
	C_REFUSED(len, 1, "visibility of 2 clusters in 19 bytes");

	/* under 4 bytes there is no count at all */
	h->lumps[LUMP_VISIBILITY].filelen = 3;
	C_REFUSED(len, 1, "3 bytes of visibility");

	/* a negative count, and one whose offsets could not fit */
	c_default();
	g.vis[0] = -1;
	C_REFUSED(g_build(), 1, "visibility of -1 clusters");
	c_default();
	g.vis[0] = 0x7fffffff / 4;
	C_REFUSED(g_build(), 1, "clusters in 24 bytes");
}

TEST(bspcheck_world_head)
{
	c_default();
	g.nnodes = 0;
	C_REFUSED(g_build(), 2, "0 nodes and 2 models");

	c_default();
	g.nmodels = 0;
	C_REFUSED(g_build(), 2, "model 0 at node -1");

	c_default();
	g.models[0].headnode = -1;
	C_REFUSED(g_build(), 2, "model 0 at node -1");

	/* the last node is a head */
	c_default();
	g.models[0].headnode = 2;
	T_EQ_INT(c_check(g_build()), 5);
}

TEST(bspcheck_node_tree)
{
	/* node 2 is a child of node 0 and of node 1 */
	c_default();
	g_node(0, 0, 1, 2);
	g_node(1, 1, 2, LEAF(1));
	C_REFUSED(g_build(), 2, "node 1 names node 2");

	/* node 1 is both children of node 0 */
	c_default();
	g_node(0, 0, 1, 1);
	C_REFUSED(g_build(), 2, "node 0 names node 1");

	/* 0 -> 1 -> 0 */
	c_default();
	g_node(1, 1, 0, LEAF(2));
	C_REFUSED(g_build(), 2, "node 1 names node 0");

	/* 0 -> 1 -> 2 -> 1, and 1 -> 1 */
	c_default();
	g_node(0, 0, 1, 2);
	g_node(1, 1, 2, LEAF(1));
	g_node(2, 1, 1, LEAF(2));
	C_REFUSED(g_build(), 2, "not a tree from node 0");
	c_default();
	g_node(1, 1, 1, LEAF(2));
	C_REFUSED(g_build(), 2, "node 1 names node 1");

	/* the last slot of the last node names the root, or node 1 again */
	c_default();
	g.nodes[2].children[1] = 0;
	C_REFUSED(g_build(), 2, "node 2 names node 0");
	c_default();
	g.nodes[2].children[1] = 1;
	C_REFUSED(g_build(), 2, "node 2 names node 1");

	/* a leaf past the leafs, and the most negative child */
	c_default();
	g.nodes[2].children[0] = LEAF(6);
	C_REFUSED(g_build(), 2, "node 2 names leaf 6");
	c_default();
	g.nodes[2].children[0] = -2147483647 - 1;
	C_REFUSED(g_build(), 2, "names leaf 2147483647");

	/* a leaf may have two parents */
	c_default();
	g.nodes[2].children[0] = LEAF(2);
	T_EQ_INT(c_check(g_build()), 5);

	/* the scratch is cleared on each call: a refused map does not poison the next */
	c_default();
	g_node(0, 0, 1, 1);
	T_EQ_INT(c_check(g_build()), 2);
	c_default();
	T_EQ_INT(c_check(g_build()), 5);
	T_EQ_INT(c_check(g_build()), 5);
}

TEST(bspcheck_node_faces_once)
{
	/* two faces, each in one node */
	c_default();
	g.nfaces = 2;
	g.faces[1].firstedge = 0;
	g.faces[1].numedges = 3;
	g.nodes[1].firstface = 1;
	g.nodes[1].numfaces = 1;
	g.nodes[2].firstface = 2;	/* an empty range at the end */
	T_EQ_INT(c_check(g_build()), 5);

	/* node 1 claims both: face 0 is node 0's */
	g.nodes[1].firstface = 0;
	g.nodes[1].numfaces = 2;
	C_REFUSED(g_build(), 2, "node 1 has surfaces 0 to 2 of 2");

	/* the first face of node 2's one-face range is taken already */
	g.nodes[1].firstface = 1;
	g.nodes[1].numfaces = 1;
	g.nodes[2].firstface = 1;
	g.nodes[2].numfaces = 1;
	C_REFUSED(g_build(), 2, "node 2 has surfaces 1 to 2 of 2");

	/* only the LAST face of node 2's two-face range is taken already */
	g.nfaces = 3;
	g.faces[2] = g.faces[1];
	g.nodes[1].firstface = 2;
	g.nodes[1].numfaces = 1;
	g.nodes[2].firstface = 1;
	g.nodes[2].numfaces = 2;
	C_REFUSED(g_build(), 2, "node 2 has surfaces 1 to 3 of 3");

	g.nfaces = 2;
	g.nodes[1].firstface = 1;
	g.nodes[1].numfaces = 1;
	g.nodes[2].firstface = 1;
	g.nodes[2].numfaces = 1;

	/* a range that starts inside and ends past the lump */
	g.nodes[1].numfaces = 0;
	g.nodes[2].numfaces = 2;
	C_REFUSED(g_build(), 2, "node 2 has surfaces 1 to 3 of 2");
}

/*
 * A refusal after Hunk_Begin and before Hunk_End (FIX135): Mod_LoadBrushModel
 * begins the hunk before its lump loaders run, so a lump a loader refuses
 * (a bad texinfo number in Mod_LoadFaces, for example) longjmps with the
 * hunk still open. Hunk_Free must unmap all of it then; it used to read a
 * size of 0 from the header and end in Sys_Error.
 */
static void
hunk_unfinished_child(void *arg)
{
	void *base;
	byte *p;

	(void)arg;

	base = Hunk_Begin(256 * 1024);
	p = Hunk_Alloc(4096);
	memset(p, 0x5a, 4096);
	Hunk_Free(base);
	printf("yq2test-child: freed\n");
}

TEST(hunk_unfinished_free)
{
	char out[1024];
	int status = t_expect_exit(hunk_unfinished_child, NULL, out, sizeof(out));

	T_EQ_INT(status, 0);
	T_CHECK(strstr(out, "munmap failed") == NULL);
	T_CHECK(strstr(out, "yq2test-child: freed") != NULL);
}

/*
 * The collision model's areas (FIX3, paths 1 and 2): CM_LoadMap refuses a
 * leaf whose area is not one of the area lump's, an area whose portal
 * range is not inside the area portal lump, and an area portal whose
 * portal number or other area is out of range of its lump. FloodArea_r
 * (at load and on every CM_SetAreaPortalState) and CM_WriteAreaBits and
 * CM_AreasConnected (with a leaf's area) index by them unchecked. The
 * stock shape is three areas: 0 unused, 1 and 2 joined by portal 1, one
 * area portal record on each side of it after the unused record 0.
 */
static void
a_map(void)
{
	memset(g.areas, 0, sizeof(g.areas));
	g.areas[1].numareaportals = 1;
	g.areas[1].firstareaportal = 1;
	g.areas[2].numareaportals = 1;
	g.areas[2].firstareaportal = 2;
	g.nareas = 3;
	memset(g.portals, 0, sizeof(g.portals));
	g.portals[1].portalnum = 1;
	g.portals[1].otherarea = 2;
	g.portals[2].portalnum = 1;
	g.portals[2].otherarea = 1;
	g.nportals = 3;
	g.leafs[2].area = 1;
	g.leafs[3].area = 2;
}

TEST(cmarea_stock_shape)
{
	unsigned checksum;

	g_default();
	a_map();
	T_REQUIRE(CM_LoadMap(g_write(g_build()), false, &checksum) != NULL);
	T_EQ_INT(CM_LeafArea(2), 1);
	T_EQ_INT(CM_LeafArea(3), 2);
	T_CHECK(!CM_AreasConnected(1, 2));
	CM_SetAreaPortalState(1, true);
	T_CHECK(CM_AreasConnected(1, 2));
	CM_SetAreaPortalState(1, false);
	T_CHECK(!CM_AreasConnected(1, 2));
}

/* CM_AreasConnected refuses an area outside 0..max(numareas, 1) - 1 */
TEST(cmarea_connected_bounds)
{
	unsigned checksum;

	g_default();
	a_map();
	T_REQUIRE(CM_LoadMap(g_write(g_build()), false, &checksum) != NULL);
	T_CHECK(CM_AreasConnected(0, 0));
	T_CHECK(!CM_AreasConnected(1, 2));
	T_EXPECT_DROP(CM_AreasConnected(-1, 1));
	T_EXPECT_DROP(CM_AreasConnected(1, -1));
	T_EXPECT_DROP(CM_AreasConnected(3, 1));
	T_EXPECT_DROP(CM_AreasConnected(1, 3));
}

/* the default one-area lump: area 0 connects to itself, 1 and -1 are refused */
TEST(cmarea_connected_one_area)
{
	unsigned checksum;

	g_default();
	T_REQUIRE(CM_LoadMap(g_write(g_build()), false, &checksum) != NULL);
	T_CHECK(CM_AreasConnected(0, 0));
	T_EXPECT_DROP(CM_AreasConnected(1, 0));
	T_EXPECT_DROP(CM_AreasConnected(0, -1));
}

/* the stock shape with one value changed, refused at load with why */
static void
a_refused(const char *why)
{
	const char *name = g_write(g_build());
	unsigned checksum;

	T_EXPECT_DROP(CM_LoadMap(name, false, &checksum));
	if (!strstr(t_console(), name) || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "message: %s", t_console());
	}
}

TEST(cmarea_leaf_area_at_count)
{
	g_default();
	a_map();
	g.leafs[3].area = 3;
	a_refused("leaf 3 has area 3 (3 areas)");
}

TEST(cmarea_leaf_area_negative)
{
	g_default();
	a_map();
	g.leafs[2].area = -1;
	a_refused("leaf 2 has area -1 (3 areas)");
}

/* the default single area lump: a leaf's area 0 loads, 1 does not */
TEST(cmarea_leaf_area_one_area)
{
	unsigned checksum;

	g_default();
	T_REQUIRE(CM_LoadMap(g_write(g_build()), false, &checksum) != NULL);
	T_EQ_INT(CM_LeafArea(2), 0);

	g_default();
	g.leafs[2].area = 1;
	a_refused("leaf 2 has area 1 (1 areas)");
}

/* FIX280: no area lump at all. A map without portal records keeps its one
   area 0 (numareas is 0, the checks use 1); portal records with no area to
   name are refused at load, as FIX3 left it (stock qbsp always writes the
   lump, and every stock map has one). */
TEST(cmarea_no_area_lump_no_portals)
{
	unsigned checksum;

	g_default();
	g.noarealump = 1;
	T_REQUIRE(CM_LoadMap(g_write(g_build()), false, &checksum) != NULL);
	T_EQ_INT(CM_LeafArea(2), 0);
	T_CHECK(CM_AreasConnected(0, 0));
	T_EXPECT_DROP(CM_AreasConnected(1, 0));
}

TEST(cmarea_no_area_lump_with_portals)
{
	g_default();
	g.noarealump = 1;
	g.portals[0].portalnum = 0;
	g.portals[0].otherarea = 0;
	g.nportals = 1;
	a_refused("area portal 0 has portal 0 and area 0 (1 area portals, 0 areas)");
}

TEST(cmarea_portal_range_past_count)
{
	g_default();
	a_map();
	g.areas[2].numareaportals = 2;
	a_refused("area 2 has bad area portal range 2+2 (3 area portals)");
}

TEST(cmarea_portal_first_negative)
{
	g_default();
	a_map();
	g.areas[1].firstareaportal = -1;
	a_refused("area 1 has bad area portal range -1+1 (3 area portals)");
}

TEST(cmarea_portal_count_negative)
{
	g_default();
	a_map();
	g.areas[1].numareaportals = -1;
	a_refused("area 1 has bad area portal range 1+-1 (3 area portals)");
}

TEST(cmarea_portalnum_at_count)
{
	g_default();
	a_map();
	g.portals[2].portalnum = 3;
	a_refused("area portal 2 has portal 3 and area 1 (3 area portals, 3 areas)");
}

TEST(cmarea_portalnum_negative)
{
	g_default();
	a_map();
	g.portals[1].portalnum = -1;
	a_refused("area portal 1 has portal -1 and area 2 (3 area portals, 3 areas)");
}

TEST(cmarea_otherarea_at_count)
{
	g_default();
	a_map();
	g.portals[1].otherarea = 3;
	a_refused("area portal 1 has portal 1 and area 3 (3 area portals, 3 areas)");
}

TEST(cmarea_otherarea_negative)
{
	g_default();
	a_map();
	g.portals[2].otherarea = -1;
	a_refused("area portal 2 has portal 1 and area -1 (3 area portals, 3 areas)");
}

/*
 * The alias loader's indices (FIX3, path 5): Mod_LoadMD2 refuses a
 * triangle whose vertex or texture coordinate index is not below num_xyz
 * or num_st (a renderer indexes the frame's vertices and the
 * st list by them), and a command stream that runs past num_glcmds, has
 * no terminating 0 inside it, or names a vertex not below num_xyz (gl1
 * indexes s_lerped and the frame's vertices by it). The stock shape is
 * one triangle over three vertices and one strip of three.
 */
enum
{
	M_OFS_SKIN = sizeof(dmdl_t),
	M_OFS_ST = M_OFS_SKIN + MAX_SKINNAME,
	M_OFS_TRIS = M_OFS_ST + 3 * sizeof(dstvert_t),
	M_OFS_FRAMES = M_OFS_TRIS + sizeof(dtriangle_t),
	M_FRAMESIZE = sizeof(daliasframe_t) + 2 * sizeof(dtrivertx_t),
	M_OFS_GL = M_OFS_FRAMES + M_FRAMESIZE,
	M_NGL = 11,
	M_SIZE = M_OFS_GL + M_NGL * sizeof(int)
};

static int m_store[M_SIZE / sizeof(int)];	/* int-aligned, as a file buffer is */
static byte *const m_file = (byte *)m_store;

static dmdl_t *
m_header(void)
{
	return (dmdl_t *)m_file;
}

static dtriangle_t *
m_tri(void)
{
	return (dtriangle_t *)(m_file + M_OFS_TRIS);
}

static int *
m_gl(void)
{
	return (int *)(m_file + M_OFS_GL);
}

static void
m_default(void)
{
	dmdl_t *h = m_header();
	int i;

	memset(m_store, 0, sizeof(m_store));
	h->ident = IDALIASHEADER;
	h->version = ALIAS_VERSION;
	h->skinwidth = 8;
	h->skinheight = 8;
	h->framesize = M_FRAMESIZE;
	h->num_skins = 1;
	h->num_xyz = 3;
	h->num_st = 3;
	h->num_tris = 1;
	h->num_glcmds = M_NGL;
	h->num_frames = 1;
	h->ofs_skins = M_OFS_SKIN;
	h->ofs_st = M_OFS_ST;
	h->ofs_tris = M_OFS_TRIS;
	h->ofs_frames = M_OFS_FRAMES;
	h->ofs_glcmds = M_OFS_GL;
	h->ofs_end = M_SIZE;
	strcpy((char *)m_file + M_OFS_SKIN, "models/x/skin.pcx");

	for (i = 0; i < 3; i++)
	{
		m_tri()->index_xyz[i] = i;
		m_tri()->index_st[i] = i;
	}

	/* one strip of three vertices (s, t, vertex), then the end */
	m_gl()[0] = 3;

	for (i = 0; i < 3; i++)
	{
		m_gl()[1 + 3 * i + 2] = i;
	}

	m_gl()[10] = 0;
}

static char t_image_bytes[8];

static struct image_s *
t_find_image_ok(const char *name, imagetype_t type)
{
	(void)name;
	(void)type;
	return (struct image_s *)t_image_bytes;
}

static void *
m_load(void)
{
	vec3_t mins, maxs;
	struct image_s *skins[MAX_MD2SKINS];
	modtype_t type;

	t_console_reset();
	t_hunks = 0;
	return Mod_LoadMD2("models/t/tris.md2", m_file, M_SIZE, mins, maxs,
		skins, t_find_image_ok, &type);
}

TEST(md2_stock_shape)
{
	void *model;

	m_default();
	model = m_load();
	T_REQUIRE(model != NULL);
	Hunk_End();
	Hunk_Free(model);
}

/* the stock shape with one value changed: refused, nothing kept */
static void
m_refused(const char *why)
{
	void *model = m_load();

	if (model)
	{
		t_fail(__FILE__, __LINE__, "loaded, expected \"%s\"", why);
		Hunk_End();
		Hunk_Free(model);
		return;
	}

	if (!strstr(t_console(), "models/t/tris.md2") || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "message: %s", t_console());
	}

	T_EQ_INT(t_hunks, 0);
}

TEST(md2_tri_xyz_at_count)
{
	m_default();
	m_tri()->index_xyz[2] = 3;
	m_refused("triangle 0 has vertex 3 and st 2 (3 vertices, 3 st)");
}

TEST(md2_tri_xyz_negative)
{
	m_default();
	m_tri()->index_xyz[0] = -1;
	m_refused("triangle 0 has vertex -1 and st 0 (3 vertices, 3 st)");
}

TEST(md2_tri_st_at_count)
{
	m_default();
	m_tri()->index_st[1] = 3;
	m_refused("triangle 0 has vertex 1 and st 3 (3 vertices, 3 st)");
}

TEST(md2_tri_st_negative)
{
	m_default();
	m_tri()->index_st[2] = -32768;
	m_refused("triangle 0 has vertex 2 and st -32768 (3 vertices, 3 st)");
}

TEST(md2_glcmd_xyz_at_count)
{
	m_default();
	m_gl()[1 + 3 + 2] = 3;
	m_refused("command 1 names vertex 3 (3 vertices)");
}

TEST(md2_glcmd_xyz_negative)
{
	m_default();
	m_gl()[1 + 6 + 2] = -1;
	m_refused("command 1 names vertex -1 (3 vertices)");
}

/* a fan of four needs 12 ints after its count; 10 are left */
TEST(md2_glcmd_count_past_stream)
{
	m_default();
	m_gl()[0] = -4;
	m_refused("command 1 at 0 has 4 vertices, past the 11 ints of its stream");
}

/* one int short of a three-vertex strip: 3 vertices need 9 ints after
   the count, 8 are left. The bound (num_glcmds - i) / 3 lets it by */
TEST(md2_glcmd_strip_one_int_short)
{
	m_default();
	m_header()->num_glcmds = 9;
	m_refused("command 1 at 0 has 3 vertices, past the 9 ints of its stream");
}

TEST(md2_glcmd_count_int_min)
{
	m_default();
	m_gl()[0] = INT_MIN;
	m_refused("command 1 at 0 has 2147483648 vertices, past the 11 ints of its stream");
}

/* the stream without its terminating 0: gl1 reads the next int as a count */
TEST(md2_glcmd_no_end)
{
	m_default();
	m_header()->num_glcmds = M_NGL - 1;
	m_refused("command stream has no end in its 10 ints");
}

/*
 * FIX412: a region that starts inside the header, or over another region.
 * The big model has 32 skins (2048 bytes) after the header and room for the
 * rest; its header says 200 skins, which the loader clamps in its hunk.
 */
enum
{
	B_SIZE = 16384,
	B_OFS_ST = sizeof(dmdl_t) + MAX_MD2SKINS * MAX_SKINNAME,
	B_OFS_TRIS = B_OFS_ST + 12 * sizeof(dstvert_t),
	B_OFS_FRAMES = B_OFS_TRIS + sizeof(dtriangle_t),
	B_OFS_GL = B_OFS_FRAMES + M_FRAMESIZE
};

static int b_store[B_SIZE / sizeof(int)];

static dmdl_t *
b_header(void)
{
	return (dmdl_t *)b_store;
}

static void
b_default(void)
{
	dmdl_t *h = b_header();
	dtriangle_t *tri = (dtriangle_t *)((byte *)b_store + B_OFS_TRIS);
	int *gl = (int *)((byte *)b_store + B_OFS_GL);
	int i;

	memset(b_store, 0, sizeof(b_store));
	h->ident = IDALIASHEADER;
	h->version = ALIAS_VERSION;
	h->skinwidth = 8;
	h->skinheight = 8;
	h->framesize = M_FRAMESIZE;
	h->num_skins = MAX_MD2SKINS;
	h->num_xyz = 3;
	h->num_st = 12;
	h->num_tris = 1;
	h->num_glcmds = M_NGL;
	h->num_frames = 1;
	h->ofs_skins = sizeof(dmdl_t);
	h->ofs_st = B_OFS_ST;
	h->ofs_tris = B_OFS_TRIS;
	h->ofs_frames = B_OFS_FRAMES;
	h->ofs_glcmds = B_OFS_GL;
	h->ofs_end = B_OFS_GL + M_NGL * sizeof(int);

	for (i = 0; i < 3; i++)
	{
		tri->index_xyz[i] = i;
		tri->index_st[i] = i;
		gl[1 + 3 * i + 2] = i;
	}

	gl[0] = 3;
}

/* how often the loader asks for a skin */
static int b_skin_calls;

static struct image_s *
b_find_image(const char *name, imagetype_t type)
{
	(void)type;
	(void)name;
	b_skin_calls++;
	return (struct image_s *)t_image_bytes;
}

static void *
b_load(void)
{
	vec3_t mins, maxs;
	struct image_s *skins[256];
	modtype_t type;

	t_console_reset();
	b_skin_calls = 0;
	t_hunks = 0;
	return Mod_LoadMD2("models/t/tris.md2", b_store, B_SIZE, mins, maxs,
		skins, b_find_image, &type);
}

static void
b_refused(const char *why)
{
	void *model = b_load();

	if (model)
	{
		t_fail(__FILE__, __LINE__, "loaded (find_image called %d times), expected \"%s\"",
			b_skin_calls, why);
		Hunk_End();
		Hunk_Free(model);
		return;
	}

	if (!strstr(t_console(), "models/t/tris.md2") || !strstr(t_console(), why))
	{
		t_fail(__FILE__, __LINE__, "message: %s", t_console());
	}

	T_CHECK(b_skin_calls == 0);
	T_EQ_INT(t_hunks, 0);
}

TEST(md2_regions_stock_shape)
{
	void *model;

	b_default();
	model = b_load();
	T_REQUIRE(model != NULL);
	T_CHECK(b_skin_calls == MAX_MD2SKINS);
	Hunk_End();
	Hunk_Free(model);
}

/* the st copy over the header puts the file's num_skins (200) back at byte 20 */
TEST(md2_st_over_header_num_skins)
{
	b_default();
	b_header()->num_skins = 200;
	b_header()->ofs_st = 0;
	b_refused("overlaps the header or another region");
}

TEST(md2_skins_in_header)
{
	b_default();
	b_header()->ofs_skins = 4;
	b_refused("overlaps the header or another region");
}

TEST(md2_tris_in_header)
{
	b_default();
	b_header()->ofs_tris = sizeof(dmdl_t) - 2;
	b_refused("overlaps the header or another region");
}

TEST(md2_frames_over_tris)
{
	b_default();
	b_header()->ofs_frames = B_OFS_TRIS + 4;
	b_refused("overlaps the header or another region");
}

TEST(md2_glcmds_over_frames)
{
	b_default();
	b_header()->ofs_glcmds = B_OFS_FRAMES;
	b_refused("overlaps the header or another region");
}

/* the clamped skin count is what is copied: 200 skins' names would reach the st region */
TEST(md2_skins_clamped_do_not_overlap)
{
	void *model;

	b_default();
	b_header()->num_skins = 200;
	model = b_load();
	T_REQUIRE(model != NULL);
	T_CHECK(b_skin_calls == MAX_MD2SKINS);
	Hunk_End();
	Hunk_Free(model);
}

/*
 * The lumps of a map may start anywhere in the file (FIX496): the
 * collision model reads the same numbers from it, wherever they are.
 */

extern int numtexinfo;
extern mapsurface_t map_surfaces[];

/* what the collision model has of its map, a line a record, with portal 1 closed and open */
static void
p_world(char *text)
{
	static const vec3_t points[] = {{-10, 5, 5}, {10, 5, 5}, {10, -5, 5}, {10, -5, -5}, {40, -5, -5}};
	vec3_t zero = {0, 0, 0}, half = {0.5f, 0.5f, 0.5f};
	int i, k, count = CM_NumInlineModels();

	text[0] = '\0';
	pm_add(text, "%d models, %d clusters, %d texinfos\n", count, CM_NumClusters(), numtexinfo);
	pm_add(text, "%s", CM_EntityString());

	for (i = 1; i < count; i++)
	{
		const cmodel_t *m = CM_InlineModel(va("*%d", i));

		pm_add(text, "model %d", m->headnode);
		pm_floats(text, m->mins, 3);
		pm_floats(text, m->maxs, 3);
		pm_floats(text, m->origin, 3);
		pm_add(text, "\n");
	}

	for (i = 0; i < numtexinfo; i++)
	{
		pm_add(text, "texinfo %s %s %d %d\n", map_surfaces[i].c.name, map_surfaces[i].rname,
			map_surfaces[i].c.flags, map_surfaces[i].c.value);
	}

	for (i = 0; i < (int)ARRLEN(pm_leafs); i++)
	{
		pm_add(text, "leaf %d %d %d\n", CM_LeafContents(i), CM_LeafCluster(i), CM_LeafArea(i));
	}

	for (i = 0; i < CM_NumClusters(); i++)
	{
		pm_add(text, "sees %02x", CM_ClusterPVS(i)[0]);
		pm_add(text, " hears %02x\n", CM_ClusterPHS(i)[0]);
	}

	for (i = 0; i < (int)ARRLEN(points); i++)
	{
		pm_add(text, "point %d %d %d\n", CM_PointLeafnum(points[i]), CM_PointContents(points[i], 0),
			CM_PointContents(points[i], 2));

		for (k = 0; k < (int)ARRLEN(points); k++)
		{
			int head = (i + k) % 2 * 2;
			trace_t tr = CM_BoxTrace(points[i], points[k], k % 2 ? zero : half, half, head, MASK_ALL);

			pm_add(text, "trace %d %d %d %s %d", tr.allsolid, tr.startsolid, tr.contents,
				tr.surface ? tr.surface->name : "-", tr.plane.type);
			pm_floats(text, &tr.fraction, 1);
			pm_floats(text, tr.plane.normal, 3);
			pm_floats(text, &tr.plane.dist, 1);
			pm_add(text, "\n");
		}
	}

	pm_add(text, "areas %d", CM_AreasConnected(1, 2));
	CM_SetAreaPortalState(1, true);
	pm_add(text, " %d %d\n", CM_AreasConnected(1, 2), CM_AreasConnected(0, 1));
}

TEST(cmplace_lumps_start_anywhere)
{
	static char want[PM_TEXT], got[PM_TEXT];
	int step, len;

	for (step = 0; step < PM_STEPS; step++)
	{
		byte *map = pm_map(step, &len);
		unsigned checksum, filesum = LittleLong(Com_BlockChecksum(map, len));
		char name[MAX_QPATH], rel[MAX_OSPATH];
		const char *line;

		Com_sprintf(name, sizeof(name), "maps/t_place%d.bsp", step);
		Com_sprintf(rel, sizeof(rel), "data/baseq2/%s", name);
		t_write_file(rel, map, len);
		free(map);
		T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);
		T_CHECK(checksum == filesum);	/* the sum of the file as it is */
		p_world(step ? got : want);
		line = step ? pm_differs(got, want) : NULL;

		if (line)
		{
			t_fail(__FILE__, __LINE__, "step %d gives \"%s\"", step, line);
			return;
		}
	}
}

/*
 * What the loaders read in place has no address that is wrong for it: the
 * compiler takes each as a record at any address. The sizes are the file's.
 */
TEST(bspcheck_records_have_no_alignment)
{
#define P_RECORD(TYPE, SIZE) \
	do { \
		T_EQ_INT(_Alignof(TYPE), 1); \
		T_EQ_INT(sizeof(TYPE), (SIZE)); \
	} while (0)

	P_RECORD(dmodel_t, 48);
	P_RECORD(dvertex_t, 12);
	P_RECORD(dplane_t, 20);
	P_RECORD(dnode_t, 28);
	P_RECORD(texinfo_t, 76);
	P_RECORD(dedge_t, 4);
	P_RECORD(dsurfedge_t, 4);
	P_RECORD(dface_t, 20);
	P_RECORD(dleaf_t, 28);
	P_RECORD(dleafface_t, 2);
	P_RECORD(dleafbrush_t, 2);
	P_RECORD(dbrushside_t, 4);
	P_RECORD(dbrush_t, 12);
	P_RECORD(dvis_t, 68);
	P_RECORD(dareaportal_t, 8);
	P_RECORD(darea_t, 8);
#undef P_RECORD
}

/* the bound on a map's hunk (FIX17): the last size that is taken and the first that is not */
TEST(bspgraph_hunk_size_has_a_bound)
{
	char why[256];

	T_EQ_INT(Mod_CheckHunkSize(MOD_MAX_HUNK, why, sizeof(why)), true);
	T_EQ_INT(Mod_CheckHunkSize((long long)MOD_MAX_HUNK + 1, why, sizeof(why)), false);
	T_CHECK(strstr(why, "268435457 bytes") != NULL);
	/* what an int took for 0 */
	T_EQ_INT(Mod_CheckHunkSize(1LL << 32, why, sizeof(why)), false);
}

/* a lump as long as a file can be is counted without a wrap (FIX17) */
TEST(bspgraph_hunk_size_does_not_wrap)
{
	const lump_t longest = {0, INT_MAX - INT_MAX % 28};

	T_CHECK(Mod_CalcLumpHunkSize(&longest, 28, 256, 0) == (INT_MAX / 28) * 256LL);
}

/*
 * A refused map counts as no map (FIX574): one case for each refusal of
 * CM_LoadMap, over a good map that was loaded before it. Not made: "too
 * small entity lump", whose negative length CMod_CheckLumps refuses first,
 * and "reflooded" of FloodAreaConnections, which no map reaches at load,
 * where every portal is closed.
 */
#define R_BIG (4 * 1024 * 1024)

static byte *rbuf;
static int rlen;

/* lump l gets len bytes; the zeros that it then needs are appended */
static void
r_grow(int l, int len)
{
	dheader_t *h = (dheader_t *)rbuf;
	int old = h->lumps[l].filelen;

	if (len > old)
	{
		memcpy(rbuf + rlen, rbuf + h->lumps[l].fileofs, old);
		h->lumps[l].fileofs = rlen;
		rlen += (len + 3) & ~3;
		T_REQUIRE(rlen <= R_BIG);
	}

	h->lumps[l].filelen = len;
}

static void *
r_lump(int l)
{
	return rbuf + ((dheader_t *)rbuf)->lumps[l].fileofs;
}

/* a good map: two areas joined by two portals, and visibility */
static void
r_good(void)
{
	c_default();
	g.areas[1].numareaportals = 1;
	g.areas[2].firstareaportal = 1;
	g.areas[2].numareaportals = 1;
	g.nareas = 3;
	g.portals[0].otherarea = 2;
	g.portals[1].portalnum = 1;
	g.portals[1].otherarea = 1;
	g.nportals = 2;
	g.leafs[2].cluster = 1;
}

static const char *const r_why[] = {
	"Couldn't load",
	"is too small",
	"has wrong version number",
	"lies outside the file",
	"CMod_LoadSurfaces: funny lump size",
	"CMod_LoadSurfaces: Map with no surfaces",
	"Map has too many surfaces",
	"CMod_LoadLeafs: funny lump size",
	"CMod_LoadLeafs: Map with no leafs",
	"Map has too many planes",		/* leafs */
	"Map leaf 0 is not CONTENTS_SOLID",
	"Map does not have an empty leaf",
	"CMod_LoadLeafBrushes: Map maps/t_refused.bsp funny lump size",
	"Map with no planes",			/* leafbrushes */
	"Map has too many leafbrushes",
	"Mod_LoadPlanes: funny lump size",
	"Map with no planes",
	"Map has too many planes",
	"CMod_LoadBrushes: Map maps/t_refused.bsp funny lump size",
	"Map has too many brushes",
	"Mod_LoadBrushSides: funny lump size",
	"Map has too many planes",		/* brushsides */
	"brushside 0 has bad plane index",
	"Bad brushside texinfo",
	"CMod_LoadSubmodels: Map maps/t_refused.bsp has funny lump size",
	"with no models",
	"has too many models",
	"CMod_LoadNodes: Map maps/t_refused.bsp funny lump size",
	"with no nodes",
	"Map has too many nodes",
	"node 0 has bad plane index",
	"node 0 has bad child",
	"leaf 1 has bad leafbrush range",
	"leafbrush 0 has bad brush index",
	"brush 0 has bad brushside range",
	"submodel 1 has bad headnode",
	"node graph is not a tree",
	"Mod_LoadAreas: funny lump size",
	"Map has too many areas",
	"Mod_LoadAreaPortals: funny lump size",
	"Map has too many areas",		/* area portals */
	"leaf 2 has area",
	"area 1 has bad area portal range",
	"area portal 0 has portal",
	"Map has too large visibility lump",
	"has 2 bytes of visibility",
	"has visibility of 3 clusters",
	"cluster 1 has its visibility at",
	"has cluster -2",
	"has too large entity lump",
	"Not enough room for box tree",
};

/* writes the file that refusal i of r_why needs */
static void
r_bad(int i)
{
	dheader_t *h;

	r_good();

	switch (i)
	{
		case 10: g.leafs[0].contents = 0; break;
		case 11: g.leafs[2].contents = g.leafs[3].contents = g.leafs[4].contents =
			g.leafs[5].contents = CONTENTS_SOLID; break;
		case 30: g.nodes[0].planenum = 2; break;
		case 31: g.nodes[0].children[0] = 3; break;
		case 32: g.leafs[1].numleafbrushes = 2; break;
		case 35: g.models[1].headnode = 3; break;
		case 36: g_node(1, 1, LEAF(2), 0); break;
		case 41: g.leafs[2].area = 3; break;
		case 42: g.areas[1].numareaportals = 3; break;
		case 43: g.portals[0].portalnum = 2; break;
		case 46: g.vis[0] = 3; break;
		case 47: g.vis[3] = 25; break;
		case 48: g.leafs[2].cluster = -2; break;
	}

	rlen = g_build();
	memset(rbuf, 0, R_BIG);
	memcpy(rbuf, gbuf, rlen);
	rlen = (rlen + 3) & ~3;
	h = (dheader_t *)rbuf;

	switch (i)
	{
		case 1: rlen = (int)sizeof(dheader_t) - 1; break;
		case 2: h->version = BSPVERSION + 1; break;
		case 3: h->lumps[LUMP_LEAFS].filelen = R_BIG; break;
		case 4: r_grow(LUMP_TEXINFO, (int)sizeof(texinfo_t) - 1); break;
		case 5: r_grow(LUMP_TEXINFO, 0); break;
		case 6: r_grow(LUMP_TEXINFO, (MAX_MAP_TEXINFO + 1) * (int)sizeof(texinfo_t)); break;
		case 7: r_grow(LUMP_LEAFS, (int)sizeof(dleaf_t) - 1); break;
		case 8: r_grow(LUMP_LEAFS, 0); break;
		case 9: r_grow(LUMP_LEAFS, (MAX_MAP_PLANES + 1) * (int)sizeof(dleaf_t)); break;
		case 12: r_grow(LUMP_LEAFBRUSHES, 1); break;
		case 13: r_grow(LUMP_LEAFBRUSHES, 0); break;
		case 14: r_grow(LUMP_LEAFBRUSHES, (MAX_MAP_LEAFBRUSHES + 1) * 2); break;
		case 15: r_grow(LUMP_PLANES, (int)sizeof(dplane_t) - 1); break;
		case 16: r_grow(LUMP_PLANES, 0); break;
		case 17: r_grow(LUMP_PLANES, (MAX_MAP_PLANES + 1) * (int)sizeof(dplane_t)); break;
		case 18: r_grow(LUMP_BRUSHES, (int)sizeof(dbrush_t) - 1); break;
		case 19: r_grow(LUMP_BRUSHES, (MAX_MAP_BRUSHES + 1) * (int)sizeof(dbrush_t)); break;
		case 20: r_grow(LUMP_BRUSHSIDES, (int)sizeof(dbrushside_t) - 1); break;
		case 21: r_grow(LUMP_BRUSHSIDES, (MAX_MAP_BRUSHSIDES + 1) * (int)sizeof(dbrushside_t)); break;
		case 22: ((dbrushside_t *)r_lump(LUMP_BRUSHSIDES))->planenum = 2; break;
		case 23: ((dbrushside_t *)r_lump(LUMP_BRUSHSIDES))->texinfo = 1; break;
		case 24: r_grow(LUMP_MODELS, (int)sizeof(dmodel_t) - 1); break;
		case 25: r_grow(LUMP_MODELS, 0); break;
		case 26: r_grow(LUMP_MODELS, (MAX_MAP_MODELS + 1) * (int)sizeof(dmodel_t)); break;
		case 27: r_grow(LUMP_NODES, (int)sizeof(dnode_t) - 1); break;
		case 28: r_grow(LUMP_NODES, 0); break;
		case 29: r_grow(LUMP_NODES, (MAX_MAP_NODES + 1) * (int)sizeof(dnode_t)); break;
		case 33: *(unsigned short *)r_lump(LUMP_LEAFBRUSHES) = 1; break;
		case 34: ((dbrush_t *)r_lump(LUMP_BRUSHES))->numsides = 2; break;
		case 37: r_grow(LUMP_AREAS, (int)sizeof(darea_t) - 1); break;
		case 38: r_grow(LUMP_AREAS, (MAX_MAP_AREAS + 1) * (int)sizeof(darea_t)); break;
		case 39: r_grow(LUMP_AREAPORTALS, (int)sizeof(dareaportal_t) - 1); break;
		case 40: r_grow(LUMP_AREAPORTALS, (MAX_MAP_AREAS + 1) * (int)sizeof(dareaportal_t)); break;
		case 44: r_grow(LUMP_VISIBILITY, MAX_MAP_VISIBILITY + 1); break;
		case 45: r_grow(LUMP_VISIBILITY, 2); break;
		case 49: r_grow(LUMP_ENTITIES, MAX_MAP_ENTSTRING); break;
		case 50: r_grow(LUMP_BRUSHES, MAX_MAP_BRUSHES * (int)sizeof(dbrush_t)); break;
	}

	if (i)
	{
		t_write_file("data/baseq2/maps/t_refused.bsp", rbuf, rlen);
	}
}

/*
 * What each function that another file calls says when there is no map: an
 * empty world (FIX576). Who calls it, and when that can be without a map:
 *   CM_BoxTrace, CM_TransformedBoxTrace, CM_HeadnodeForBox, CM_PointContents,
 *   CM_TransformedPointContents: the client's prediction, crosshair and marks,
 *     in any frame of a server, so also one that names no map; the server's
 *     SV_Trace and SV_PointContents, for the game.
 *   CM_NumInlineModels, CM_InlineModel: the client's CL_ParseFrame,
 *     CL_PrepRefresh and configstrings; SV_SpawnServer, PF_setmodel.
 *   CM_BoxLeafnums, CM_PointLeafnum, CM_Leaf*, CM_Cluster*, CM_NumClusters,
 *   CM_HeadnodeVisible, CM_WriteAreaBits, CM_AreasConnected: the server alone
 *     (links, frames, multicast, sounds), which has loaded a map or "" by then,
 *     but for a game that asks CM_AreasConnected in its Init.
 *   CM_SetAreaPortalState, CM_*PortalState, CM_EntityString: the server alone.
 * A start node is asked for that is the world's, a leaf, and one of a map that
 * is gone.
 */
static void
r_no_map(const char *why)
{
	vec3_t a = { 10, 10, 0 }, b = { -10, 10, 0 }, zero = { 0, 0, 0 };
	vec3_t mins = { -16, -16, -24 }, maxs = { 16, 16, 32 }, turned = { 0, 45, 0 };
	byte bits[MAX_MAP_AREAS / 8], see = 1, blind = 0xfe;
	int nodes[] = { 0, -1, 2, -3, CM_HeadnodeForBox(mins, maxs) };
	int i, leafs[2] = { 7, 7 }, top = 7;
	FILE *f;
	trace_t tr;

#define R_EQ(GOT, WANT) \
	do { \
		if ((GOT) != (WANT)) \
		{ \
			t_fail(__FILE__, __LINE__, "after \"%s\": %s is %d", why, #GOT, (int)(GOT)); \
		} \
	} while (0)

	R_EQ(CM_NumInlineModels(), 0);
	R_EQ(nodes[4], -1);
	tr = CM_BoxTrace(a, b, zero, zero, 0, MASK_SOLID);
	R_EQ(tr.fraction == 1.0f, 1);
	R_EQ(CM_PointContents(a, 0), 0);

	for (i = 0; i < 5; i++)
	{
		tr = CM_BoxTrace(a, b, mins, maxs, nodes[i], MASK_ALL);
		R_EQ(tr.fraction == 1.0f && !tr.startsolid && tr.surface != NULL, 1);
		R_EQ(tr.endpos[0], -10);
		R_EQ(tr.endpos[1], 10);
		tr = CM_BoxTrace(a, a, mins, maxs, nodes[i], MASK_ALL);
		R_EQ(tr.fraction == 1.0f && !tr.startsolid, 1);
		tr = CM_TransformedBoxTrace(a, b, mins, maxs, nodes[i], MASK_ALL, b, turned);
		R_EQ(tr.fraction == 1.0f && !tr.startsolid, 1);
		R_EQ(tr.endpos[0], -10);
		R_EQ(CM_PointContents(a, nodes[i]), 0);
		R_EQ(CM_TransformedPointContents(a, nodes[i], b, turned), 0);
		R_EQ(CM_HeadnodeVisible(nodes[i], &see), 1);
		R_EQ(CM_HeadnodeVisible(nodes[i], &blind), 0);
	}

	R_EQ(CM_BoxLeafnums(mins, maxs, leafs, 2, &top), 1);
	R_EQ(leafs[0], 0);
	R_EQ(top, -1);
	R_EQ(CM_PointLeafnum(a), 0);
	R_EQ(CM_NumClusters(), 1);
	R_EQ(numtexinfo, 0);
	R_EQ(CM_EntityString()[0], 0);
	R_EQ(CM_LeafContents(0), 0);
	R_EQ(CM_LeafCluster(0), 0);
	R_EQ(CM_LeafArea(0), 0);
	R_EQ(CM_ClusterPVS(0)[0], 0xff);
	R_EQ(CM_ClusterPHS(0)[0], 0xff);
	R_EQ(CM_WriteAreaBits(bits, 0), 1);
	R_EQ(bits[0], 1);
	R_EQ(CM_AreasConnected(0, 0), 1);
	f = tmpfile();
	T_REQUIRE(f != NULL);
	CM_WritePortalState(f);
	rewind(f);
	R_EQ(CM_ReadPortalState(f), 1);
	fclose(f);
	T_EXPECT_DROP(CM_LeafContents(1));
	T_EXPECT_DROP(CM_AreasConnected(0, 1));
	T_EXPECT_DROP(CM_SetAreaPortalState(0, true));
	T_EXPECT_DROP(CM_InlineModel("*1"));
#undef R_EQ
}

TEST(cmno_map_yet_is_an_empty_world)
{
	if (t_alone())
	{
		r_no_map("no map yet");
	}
}

/* the blocks that the zone holds, a file of FS_LoadFile among them */
static int
r_blocks(void)
{
	const char *of;
	int n = -1;

	t_console_reset();
	Z_Stats_f();
	of = strstr(t_console(), " in ");
	T_REQUIRE(of && sscanf(of, " in %d blocks", &n) == 1);

	return n;
}

/* in a process of its own, for a start node that is not held back can walk
   the nodes of the refused map without end */
TEST(cmrefused_map_is_no_map)
{
	const char *good, *name = "maps/t_refused.bsp";
	unsigned checksum, sum;
	int i, held, n = (int)(sizeof(r_why) / sizeof(r_why[0]));

	t_child_timeout = 60;
	i = t_alone();
	t_child_timeout = 10;

	if (!i)
	{
		return;
	}

	rbuf = malloc(R_BIG);
	T_REQUIRE(rbuf != NULL);
	r_good();
	good = g_write(g_build());

	for (i = 0; i < n; i++)
	{
		const char *load = i ? name : "maps/t_missing.bsp";

		T_REQUIRE(CM_LoadMap(good, false, &checksum) != NULL);
		T_EQ_INT(CM_NumInlineModels(), 2);
		r_bad(i);
		held = r_blocks();

		T_EXPECT_DROP(CM_LoadMap(load, false, &checksum));
		if (!strstr(t_console(), r_why[i]))
		{
			t_fail(__FILE__, __LINE__, "not \"%s\": %s", r_why[i], t_console());
		}

		/* its file is freed (FIX576), as a good map's was */
		if (r_blocks() != held)
		{
			t_fail(__FILE__, __LINE__, "after \"%s\": %d blocks, not %d", r_why[i], r_blocks(), held);
		}

		r_no_map(r_why[i]);

		/* the last good map is read again, and not taken for loaded */
		T_REQUIRE(CM_LoadMap(good, false, &checksum) != NULL);
		T_EQ_INT(CM_NumInlineModels(), 2);
		T_EQ_INT(cm_leafat(10, -10), 3);

		/* the empty name is no map either, with no checksum */
		sum = 1;
		CM_LoadMap("", false, &sum);
		T_EQ_INT(sum, 0);

		/* a good map of the same name loads, and is read */
		r_good();
		t_write_file("data/baseq2/maps/t_refused.bsp", gbuf, g_build());
		T_REQUIRE(CM_LoadMap(name, false, &checksum) != NULL);
		T_EQ_INT(CM_NumInlineModels(), 2);
		T_EQ_INT(cm_leafat(10, -10), 3);
		T_EQ_INT(CM_PointContents((vec3_t){ -10, 10, 0 }, 0), CONTENTS_SOLID);
		CM_LoadMap("", false, &sum);
	}

	free(rbuf);
	rbuf = NULL;
}
