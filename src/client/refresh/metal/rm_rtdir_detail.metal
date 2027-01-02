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
 * The trace of Ray traced's direct light with a wall's detail (TASK432), in
 * a translation unit of its own, linked into ref_metal.metallib beside
 * rm_rtdir.metal: that file with RM_RTDIR_DETAIL_TU, whose kernel is
 * rm_rtdir_trace_detail. rmb_rtdir.m runs it in place of rm_rtdir_trace
 * while r_detail is on, and never else, so the stock unit stays as it was.
 *
 * =======================================================================
 */

#define RM_RTDIR_DETAIL_TU 1
#include "rm_rtdir.metal"
