/*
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
 * The range of Apple GPU families both Metal renderers ask for and print
 * (FIX258): ref_metal (header/rmb.h) and the gl1 Metal shim
 * (gl1/metal/mgl_layer.m) take it from here, so the startup line's
 * "(apple5 to apple11)" has one source. Constants only, no includes, so
 * the shim can use it without pulling in ref_metal's headers.
 *
 * =======================================================================
 */

#ifndef MTL_FAMILY_H
#define MTL_FAMILY_H

/* The first and the last Apple GPU family n (appleN) either renderer asks the device for. */
#define MTL_FAMILY_FIRST 1
#define MTL_FAMILY_LAST 11
/* A renderer refuses a device below this family. */
#define MTL_FAMILY_FLOOR 5

#endif
