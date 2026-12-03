/*
 * Copyright (C) 2026 Yamagi Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * =======================================================================
 *
 * What the renderer loaders compiled by refresh_bounds_test.c name and the
 * test never reaches: the shared loaders, the OpenGL calls and the
 * renderers' globals. A function aborts when called; a datum is a zeroed
 * block. No header is included, so no declaration is held to a type.
 *
 * =======================================================================
 */

#include <stdlib.h>

#define F(name) void name(void); void name(void) { abort(); }
#define D(name) char name[1 << 20]

#if defined(T_GL1) || defined(T_GL3) || defined(T_SOFT)
F(Hunk_Begin) F(Hunk_End) F(Hunk_Free) F(Mod_CalcLumpHunkSize) F(Mod_CheckFaceEdges)
F(Mod_CheckLeafs) F(Mod_CheckLumps) F(Mod_CheckNodes) F(Mod_CheckVis) F(Mod_ClusterPVSRow)
F(Mod_LoadBegin) F(Mod_LoadEdges) F(Mod_LoadEnd) F(Mod_LoadLighting) F(Mod_LoadMD2) F(Mod_LoadNodes)
F(Mod_LoadPlanes) F(Mod_LoadSP2) F(Mod_LoadSurfedges) F(Mod_LoadTexinfo) F(Mod_LoadVertexes)
F(Mod_LoadVisibility) F(Mod_RadiusFromBounds) F(Mod_ReLoadSkins) F(Mod_ReclaimUnfinished)
D(r_oldviewcluster); D(r_viewcluster); D(r_worldmodel);
#endif

#if defined(T_GL1)
F(GetSkyImage) F(R_Bind) F(R_FreeUnusedImages) F(R_ImageHasFreeSpace)
F(glDisableClientState) F(glDrawArrays) F(glEnableClientState) F(glPopMatrix) F(glPushMatrix)
F(glRotatef) F(glTexCoordPointer) F(glTranslatef) F(glVertexPointer)
D(gl_buf); D(gl_config); D(r_newrefdef); D(r_origin);
#endif

#if defined(T_GL3)
F(GL3_Add3DdrawCmdToBatch) F(GL3_FindImage) F(GL3_FreeUnusedImages) F(GL3_ImageHasFreeSpace)
F(GL3_SetDrawCmdTransMatrix) F(GetSkyImage) F(HMM_MultiplyMat4) F(HMM_Rotate)
D(gl3_notexture); D(gl3_oldviewcluster); D(gl3_origin); D(gl3_viewcluster); D(gl3_worldmodel);
D(gl3state); D(r_newrefdef); D(r_palettedtexture);
#endif

#if defined(T_SOFT)
F(D_FlushCaches) F(R_FindImage) F(R_FreeUnusedImages) F(R_ImageHasFreeSpace) F(R_InitSkyBox) F(R_NewMap)
D(r_notexture_mip);
#endif
