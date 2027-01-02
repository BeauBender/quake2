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
 * A wall's detail up close (TASK432), the view's part: the settings, the
 * pictures, made at the first view that shows them, and what each draw of a
 * wall is told. Only a view with a G-buffer has it, in the looks of R_BloomLook;
 * with r_detail 0 no texture and no pipeline is made and nothing is drawn
 * differently: the image keeps a copy of its picture, 4 bytes for each texel
 * as it was uploaded (16 to 64 KB for the game's own pictures, 16 times that
 * after a fourfold upscale_textures), and that is all. What the walls hold
 * once they are made is in docs/runbook/TASK429-walls.md.
 *
 * =======================================================================
 */

#include <time.h>

#ifdef __APPLE__
#include <dispatch/dispatch.h>   /* of the system: the walls of a level are made side by side */
#endif

#include "header/local.h"
#include "header/rm_detail.h"
#include "header/rm_gbuf.h"
#include "header/rm_gbufscene.h"   /* TASK452: the view's size under a scaler */
#include "header/rm_material.h"
#include "header/rm_md5.h"
#include "header/rm_rtdirscene.h"
#include "header/rm_screenlight.h"

static cvar_t *r_detail, *r_detail_color, *r_detail_bump, *r_detail_shape, *r_detail_scale, *r_detail_shine;
static int picture;     /* the texture of rust; 0 not made, -1 refused */
static int plate;       /* and of the metal under it */
static int walls;       /* how many images of the level can have detail */
static int on, packed;  /* this view's walls have detail; its tilt goes to the trace */
static cvar_t *r_material;   /* TASK451 */
static int classed;     /* this view's walls without detail of their own shine by their class */
static int listed;      /* the level whose classes the log has */

/* ---- the screens of the game (TASK449) ---------------------------------------------------- */

/*
 * A screen is dark glass with a display that gives its own light, in Ray
 * traced alone and with r_screens 1: the pixels of its glass have a material
 * of their own (rm_screens.c has the table, common/mtl_gbuf_math.h the rule).
 * Its draws take the pipeline of a wall's detail, which reads what a draw is
 * told; without r_detail a picture of one texel stands for the detail's.
 * With r_screens 0 no texture and no pipeline is made and nothing is drawn
 * differently: an image that is a screen keeps a number, and that is all.
 */
static cvar_t *r_screens, *gl1_intensity;
static signed char screen_row[MAX_GLTEXTURES];   /* an image's row in the table and 1; 0 for what is no screen of the game's */
static int screen_light[MAX_GLTEXTURES];        /* the texture of its own light, for the halo; 0 not made, -1 refused */
static float screen_glow[MAX_GLTEXTURES][3];    /* TASK455: the mean light of its display (rm_screenlight_glow) */
static int screens;                             /* how many images of the level are one */
static int screen_stand;                        /* the picture of one texel; 0 not made, -1 refused */
static int glass;                               /* this view's screens are glass: the texture that stands for the detail's pictures */
static cvar_t *r_screens_sharp;                 /* TASK452 */
static int screen_sharp[MAX_GLTEXTURES];        /* TASK452: the texture of its display, larger; 0 not made, -1 refused */
static int sharp;                               /* TASK452: this view's screens show them */
static float sharp_view;   /* the view's pixels for each of the frame's, where a scaler makes the frame of several views; else 1 */
static void RM_Displays_Free(int at);

static int
RM_Screens_At(const image_t *image)
{
	return (image && (image >= gltextures) && (image < &gltextures[MAX_GLTEXTURES])) ? (int)(image - gltextures) : -1;
}

/*
 * An image is loaded (rm_image.c, before anything changes the picture):
 * whether it is a screen of the original game's, by its .wal and by the
 * picture that is drawn for it. A mod's picture of that name is no screen.
 */
void
RM_Screens_Its(const image_t *image, const unsigned *data, int width, int height)
{
	const int at = RM_Screens_At(image);
	char name[sizeof(image->name) + 4];
	const unsigned char *texels;
	void *buf = NULL;
	const char *dot;
	int len, row;

	if (at < 0)
	{
		return;
	}

	if (screen_row[at])
	{
		screens--;
		screen_row[at] = 0;
	}

	if ((image->type != it_wall) || (rm_screen_row(image->name) < 0))
	{
		return;
	}

	/* the picture can be another file's (r_retexturing): the .wal says what it is a picture of */
	dot = strrchr(image->name, '.');
	snprintf(name, sizeof(name), "%.*s.wal", dot ? (int)(dot - image->name) : (int)strlen(image->name), image->name);
	len = ri.FS_LoadFile(name, &buf);

	if (!buf || (len <= 0))
	{
		if (buf)
		{
			ri.FS_FreeFile(buf);
		}

		return;
	}

	row = rm_screen_wal(name, buf, len, rm_md5_sum(RM_MD5_SUM, buf, len), &texels);

	if ((row >= 0) && rm_screen_same(row, (const unsigned char *)data, width, height, texels, d_8to24table))
	{
		screen_row[at] = (signed char)(row + 1);
		rm_screenlight_glow(row, texels, d_8to24table, screen_glow[at]);   /* TASK455 */
		screens++;
	}
	else
	{
		R_Printf(PRINT_DEVELOPER, "r_screens: %s: not the original game's picture, drawn as it is\n", image->name);
	}

	ri.FS_FreeFile(buf);
}

static void
RM_Screens_Free(const image_t *image)
{
	const int at = RM_Screens_At(image);

	if ((at >= 0) && screen_row[at])
	{
		screens--;
		screen_row[at] = 0;
	}

	if ((at >= 0) && (screen_light[at] > 0))
	{
		rmb_texture_free(screen_light[at]);
	}

	if (at >= 0)
	{
		screen_light[at] = 0;
		RM_Displays_Free(at);   /* TASK452 */
	}
}

static void
RM_Screens_Shutdown(void)
{
	if (screen_stand > 0)
	{
		rmb_texture_free(screen_stand);
	}

	screen_stand = glass = sharp = 0;
}

/* the view begins: the texture that stands for the detail's pictures where the screens are glass in it, else 0 */
static int
RM_Screens_Begin(int gbuffer)
{
	static const unsigned char texel[4] = { 0, 0, 0, 255 };

	glass = 0;

	if (!gbuffer || !screens || !(rm_detail_strength(r_screens->value, 1.0f) > 0.0f) || r_fullbright->value || !RM_RTDir_Active())
	{
		return 0;
	}

	if (!screen_stand)
	{
		screen_stand = rmb_texture_upload(0, texel, 1, 1, 0, 0);

		if (!screen_stand)
		{
			R_Printf(PRINT_ALL, "ref_metal: r_screens is off: no memory for its picture\n");
			screen_stand = -1;
		}
	}

	glass = (screen_stand > 0) ? screen_stand : 0;
	return glass;
}

/* a draw of image: its glass, where it is a screen in a view that has them */
static void
RM_Screens_Wall(const image_t *image, rm_detail_t *d)
{
	const int at = glass ? RM_Screens_At(image) : -1;

	if ((at >= 0) && screen_row[at])
	{
		rm_screen_glass(screen_row[at] - 1, d);
	}
}

/* TASK455: whether this view's screens are glass, and so can light what stands before them */
int
RM_Screens_On(void)
{
	return glass != 0;
}

/* TASK455: the row of the screen that image is, with its display's mean light in glow (or NULL); -1 for no screen, whatever the view */
int
RM_Screens_Glow(const image_t *image, float *glow)
{
	const int at = RM_Screens_At(image);

	if ((at < 0) || !screen_row[at])
	{
		return -1;
	}

	if (glow)
	{
		memcpy(glow, screen_glow[at], sizeof(screen_glow[at]));
	}

	return screen_row[at] - 1;
}

/* the halo's (rm_surf.c): the display of image gives light in this view */
int
RM_Screens_Glows(const image_t *image)
{
	const int at = glass ? RM_Screens_At(image) : -1;

	return (at >= 0) && screen_row[at];
}

/*
 * The texture of the light that the screen of image gives by itself
 * (rm_screen_light), made from its .wal at the first halo that shows it, as
 * bright as the picture was uploaded (R_LightScaleTexture). 0 without one:
 * the screen then has no halo.
 */
int
RM_Screens_Light(const image_t *image)
{
	const int at = RM_Screens_Glows(image) ? RM_Screens_At(image) : -1;
	char name[sizeof(image->name) + 4];
	const unsigned char *texels;
	unsigned char *rgba;
	void *buf = NULL;
	const char *dot;
	int len, row, i, k;

	if (at < 0)
	{
		return 0;
	}

	if (screen_light[at])
	{
		return (screen_light[at] > 0) ? screen_light[at] : 0;
	}

	screen_light[at] = -1;
	dot = strrchr(image->name, '.');
	snprintf(name, sizeof(name), "%.*s.wal", dot ? (int)(dot - image->name) : (int)strlen(image->name), image->name);
	len = ri.FS_LoadFile(name, &buf);
	row = (buf && (len > 0)) ? rm_screen_wal(name, buf, len, rm_md5_sum(RM_MD5_SUM, buf, len), &texels) : -1;

	if (row == screen_row[at] - 1)
	{
		const rm_screen_t *s = rm_screen(row);
		const size_t n = (size_t)s->w * (size_t)s->h;

		rgba = malloc(n * 8);

		if (rgba)
		{
			for (i = 0; i < (int)n; i++)
			{
				const unsigned char *c = (const unsigned char *)&d_8to24table[texels[i]];

				for (k = 0; k < 3; k++)
				{
					const float v = (float)c[k] * ((gl1_intensity->value > 1.0f) ? gl1_intensity->value : 1.0f);

					rgba[(size_t)i * 4 + (size_t)k] = gammatable[(v < 255.0f) ? (int)v : 255];
				}

				rgba[(size_t)i * 4 + 3] = 255;
			}

			rm_screen_light(row, rgba, s->w, s->h, rgba + n * 4);
			i = rmb_texture_upload(0, rgba + n * 4, s->w, s->h, 1, 1);
			screen_light[at] = i ? i : -1;
			free(rgba);
		}
	}

	if (buf)
	{
		ri.FS_FreeFile(buf);
	}

	return (screen_light[at] > 0) ? screen_light[at] : 0;
}

/* ---- the display of a screen, sharp (TASK452) ---------------------------------------------- */

/*
 * With r_screens_sharp 1 a screen that is glass in this view shows a larger
 * picture of its display, which rm_display_picture makes of its .wal the
 * first time a view wants it, as bright as the wall's own picture was
 * uploaded. Without the cvar nothing is read, made or told. A picture that
 * cannot be made leaves the screen as r_screens alone draws it.
 */
static void
RM_Displays_Free(int at)
{
	if (screen_sharp[at] > 0)
	{
		rmb_texture_free(screen_sharp[at]);
	}

	screen_sharp[at] = 0;
}

static void
RM_Displays_Make(int at)
{
	const image_t *image = &gltextures[at];
	char name[sizeof(image->name) + 4];
	const unsigned char *texels;
	unsigned char *rgba, scale[256];
	void *buf = NULL;
	const char *dot;
	int len, row, w, h, i;

	screen_sharp[at] = -1;
	dot = strrchr(image->name, '.');
	snprintf(name, sizeof(name), "%.*s.wal", dot ? (int)(dot - image->name) : (int)strlen(image->name), image->name);
	len = ri.FS_LoadFile(name, &buf);
	row = (buf && (len > 0)) ? rm_screen_wal(name, buf, len, rm_md5_sum(RM_MD5_SUM, buf, len), &texels) : -1;

	if ((row == screen_row[at] - 1) && rm_display_size(row, &w, &h))
	{
		rgba = malloc((size_t)w * (size_t)h * 4);

		/* as RM_Screens_Light: what the upload makes of a byte of the palette */
		for (i = 0; i < 256; i++)
		{
			const float v = (float)i * ((gl1_intensity->value > 1.0f) ? gl1_intensity->value : 1.0f);

			scale[i] = gammatable[(v < 255.0f) ? (int)v : 255];
		}

		if (rgba && rm_display_picture(row, texels, d_8to24table, scale, rgba))
		{
			i = rmb_texture_upload(0, rgba, w, h, 1, 0);
			screen_sharp[at] = i ? i : -1;
		}

		free(rgba);
	}

	if (screen_sharp[at] < 0)
	{
		R_Printf(PRINT_DEVELOPER, "r_screens_sharp: %s: no larger picture, drawn as it is\n", image->name);
	}

	if (buf)
	{
		ri.FS_FreeFile(buf);
	}
}

/* the view begins, after RM_Screens_Begin: the pictures that are not made yet */
static void
RM_Displays_Begin(void)
{
	int at;

	const float *out = RM_GB_JitterOut();

	sharp = glass && (rm_detail_strength(r_screens_sharp->value, 1.0f) > 0.0f);
	/*
	 * A scaler that takes the view's jitter out again makes a pixel of the
	 * frame from several views, each drawn a part of a pixel apart: the
	 * picture is read as finely as the frame shows it. A scaler without
	 * jitter, and a view that is only enlarged, show what one view holds.
	 */
	sharp_view = ((out[0] != 0.0f) || (out[1] != 0.0f)) ? RM_GB_PixelScale() : 1.0f;

	for (at = 0; sharp && (at < numgltextures); at++)
	{
		if (screen_row[at] && !screen_sharp[at])
		{
			RM_Displays_Make(at);
		}
	}
}

/* a draw of image, after RM_Screens_Wall: what it is told of its display's picture, and the texture; 0 without one */
static int
RM_Displays_Wall(const image_t *image, rm_detail_t *d)
{
	const int at = glass ? RM_Screens_At(image) : -1;

	if ((at < 0) || !screen_row[at])
	{
		return 0;
	}

	/* a screen's draw reads these as its display's picture: none, whatever a wall's detail left in them */
	d->color = d->bump = 0.0f;
	d->tile[0] = d->tile[1] = d->size[0] = d->size[1] = 0.0f;

	if (!sharp || (screen_sharp[at] <= 0))
	{
		return 0;
	}

	rm_display_told(screen_row[at] - 1, d);
	d->bump = sharp_view;
	return screen_sharp[at];
}

void
RM_Detail_Init(void)
{
	r_detail = ri.Cvar_Get("r_detail", "0", 0);
	r_detail_color = ri.Cvar_Get("r_detail_color", "1", 0);
	r_detail_bump = ri.Cvar_Get("r_detail_bump", "1", 0);
	r_detail_shape = ri.Cvar_Get("r_detail_shape", "1", 0);
	r_detail_shine = ri.Cvar_Get("r_detail_shine", "1", 0);
	r_detail_scale = ri.Cvar_Get("r_detail_scale", "1", 0);
	r_screens = ri.Cvar_Get("r_screens", "0", 0);   /* TASK449 */
	r_screens_sharp = ri.Cvar_Get("r_screens_sharp", "0", 0);   /* TASK452 */
	gl1_intensity = ri.Cvar_Get("gl1_intensity", "2", CVAR_ARCHIVE);   /* rm_image.c's: what a texture is brightened by */
	r_material = ri.Cvar_Get("r_material", "0", 0);
}

void
RM_Detail_Shutdown(void)
{
	if (picture > 0)
	{
		rmb_texture_free(picture);
		rmb_texture_free(plate);
	}

	picture = plate = on = packed = classed = listed = 0;
	RM_Screens_Shutdown();
}

static void
RM_Detail_MakePictures(void)
{
	unsigned char *rgba = malloc(MTL_DETAIL_SIZE * MTL_DETAIL_SIZE * 4);

	if (rgba && rm_detail_picture(RM_DETAIL_RUST, rgba))
	{
		picture = rmb_texture_upload(0, rgba, MTL_DETAIL_SIZE, MTL_DETAIL_SIZE, 1, 0);
	}

	if (rgba && picture && rm_detail_picture(RM_DETAIL_METAL, rgba))
	{
		plate = rmb_texture_upload(0, rgba, MTL_DETAIL_SIZE, MTL_DETAIL_SIZE, 1, 0);
	}

	free(rgba);

	if (!plate)
	{
		if (picture)
		{
			rmb_texture_free(picture);
		}

		R_Printf(PRINT_ALL, "ref_metal: r_detail is off: no memory for its pictures\n");
		picture = -1;
	}
}

int
RM_Detail_Its(const image_t *image, const unsigned *data, int width, int height)
{
	char name[sizeof(image->name) + 4];
	void *buf = NULL;
	const char *dot;
	int len, its = 0;

	if ((image->type != it_wall) || !rm_detail_material(image->name))
	{
		return 0;
	}

	/* the picture can be another file's (r_retexturing): the .wal says what it is a picture of */
	dot = strrchr(image->name, '.');
	snprintf(name, sizeof(name), "%.*s.wal", dot ? (int)(dot - image->name) : (int)strlen(image->name), image->name);
	len = ri.FS_LoadFile(name, &buf);

	if (!buf)
	{
		return 0;
	}

	if ((len > (int)sizeof(miptex_t)) && rm_detail_listed(name, len, rm_md5_sum(RM_MD5_SUM, buf, len)))
	{
		/* a file with the sum of the game's need not be the game's: where its texels are is checked as for any file (LoadWal) */
		const int ofs = LittleLong((int)((const miptex_t *)buf)->offsets[0]);

		if ((ofs > 0) && (ofs < len))
		{
			its = rm_detail_same(name, (const unsigned char *)data, width, height,
					(const unsigned char *)buf + ofs, len - ofs, d_8to24table);
		}
	}

	ri.FS_FreeFile(buf);

	if (!its)
	{
		R_Printf(PRINT_DEVELOPER, "r_detail: %s: not the original game's picture, drawn without detail\n", image->name);
	}

	return its;
}

void
RM_Detail_Keep(image_t *image, const unsigned *data, int width, int height)
{
	const size_t bytes = (size_t)width * (size_t)height * 4;

	image->detail_rgba = malloc(bytes);

	if (image->detail_rgba)
	{
		memcpy(image->detail_rgba, data, bytes);
		walls++;
	}
}

void
RM_Detail_Free(image_t *image)
{
	if (image->detail_rgba || image->detail)
	{
		walls--;
	}

	RM_Screens_Free(image);   /* TASK449 */

	free(image->detail_rgba);
	rmb_texture_free(image->detail);
	rmb_texture_free(image->detail_plain);
	image->detail_rgba = NULL;
	image->detail = image->detail_plain = 0;
}

#define DETAIL_AT_ONCE 32    /* walls made at a time; a level of the game has 16 */

typedef struct
{
	image_t *image;
	rm_detail_wall_t own;
	int made;
} detail_job_t;

/* one wall, on whatever core is free: rm_detail_wall reads its picture and the tables and writes what it is given */
static void
RM_Detail_Bake(void *arg)
{
	detail_job_t *job = arg;
	const image_t *image = job->image;

	job->made = rm_detail_wall(image->name, image->detail_rgba, image->upload_width, image->upload_height, &job->own);
}

/*
 * n walls, side by side where the system can, the largest first: the rock
 * takes longest, and its own rows are shared too (rm_relief_rows). Not as
 * rows of one dispatch_apply, within which a second one has a single core.
 */
static void
RM_Detail_BakeAll(detail_job_t *jobs, int n)
{
	int i, k;

	for (i = 1; i < n; i++)
	{
		const detail_job_t job = jobs[i];

		for (k = i; (k > 0) && (jobs[k - 1].image->width * jobs[k - 1].image->height < job.image->width * job.image->height); k--)
		{
			jobs[k] = jobs[k - 1];
		}

		jobs[k] = job;
	}

#ifdef __APPLE__
	{
		dispatch_group_t group = (n > 1) ? dispatch_group_create() : NULL;

		if (group)
		{
			for (k = 0; k < n; k++)
			{
				dispatch_group_async_f(group, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), &jobs[k], RM_Detail_Bake);
			}

			dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
			dispatch_release(group);
			return;
		}
	}
#endif

	for (k = 0; k < n; k++)
	{
		RM_Detail_Bake(&jobs[k]);
	}
}

/*
 * The two pictures of each wall of this level that has not got them yet; one
 * that they cannot be made for stays as it is without detail. A wall that an
 * earlier level left in the list is made when a level has it again. With
 * developer 1 the log says how many were made and how long it took.
 */
static void
RM_Detail_MakeWalls(void)
{
	detail_job_t jobs[DETAIL_AT_ONCE];
	struct timespec t0, t1;
	int i = 0, k, n, all = 0;

	clock_gettime(CLOCK_MONOTONIC, &t0);

	while (i < numgltextures)
	{
		for (n = 0; (i < numgltextures) && (n < DETAIL_AT_ONCE); i++)
		{
			if (gltextures[i].detail_rgba && (gltextures[i].registration_sequence == registration_sequence))
			{
				jobs[n++].image = &gltextures[i];
			}
		}

		RM_Detail_BakeAll(jobs, n);
		all += n;

		/* the textures, on the thread that draws */
		for (k = 0; k < n; k++)
		{
			image_t *image = jobs[k].image;
			rm_detail_wall_t *own = &jobs[k].own;

			if (jobs[k].made)
			{
				image->detail = rmb_texture_upload(0, own->shapes, own->sw, own->sh, 1, 0);
				image->detail_plain = rmb_texture_upload(0, own->plain, own->pw, own->ph, 1, 0);
				memcpy(image->detail_tone, own->tone, sizeof(image->detail_tone));
			}

			free(own->shapes);
			free(own->plain);

			if (image->detail && image->detail_plain)
			{
				free(image->detail_rgba);
				image->detail_rgba = NULL;
			}
			else
			{
				R_Printf(PRINT_ALL, "ref_metal: r_detail is off for %s: no memory\n", image->name);
				RM_Detail_Free(image);
			}
		}
	}

	if (all)
	{
		clock_gettime(CLOCK_MONOTONIC, &t1);
		R_Printf(PRINT_DEVELOPER, "r_detail: %d walls made in %.0f ms\n", all,
				(double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6);
	}
}

/*
 * The level is loaded (RI_EndRegistration): with r_detail on, in a look
 * that has it, the walls are made now, behind the loading picture, and not
 * in the first view, where the game would stand still for as long (I1 of
 * the last review of TASK429). Whether that view has a G-buffer is not known
 * here: the pictures are made for it all the same. r_detail switched on in
 * the level makes them in the next view, as before.
 */
void
RM_Detail_MapLoaded(void)
{
	if (!walls || !(rm_detail_strength(r_detail->value, 1.0f) > 0.0f) || r_fullbright->value || !R_BloomLook())
	{
		return;
	}

	if (!picture)
	{
		RM_Detail_MakePictures();
	}

	if (picture > 0)
	{
		RM_Detail_MakeWalls();
	}
}

/*
 * TASK451: whether this view's walls shine by their class: in Ray traced
 * alone, whose trace has the highlights. With developer 1 the log has, once
 * for a level, the class of each of its walls' pictures.
 */
static int
RM_Material_Begin(int gbuffer)
{
	int i;

	if (!gbuffer || !(rm_detail_strength(r_material->value, RM_MATERIAL_MOST) > 0.0f) || r_fullbright->value || !RM_RTDir_Active())
	{
		return 0;
	}

	if (listed != registration_sequence)
	{
		listed = registration_sequence;

		for (i = 0; i < numgltextures; i++)
		{
			const image_t *image = &gltextures[i];

			if ((image->type == it_wall) && (image->registration_sequence == registration_sequence))
			{
				R_Printf(PRINT_DEVELOPER, "r_material: %s: %s\n", image->name, rm_material_name(rm_material_class(image->name)));
			}
		}
	}

	return 1;
}

void
RM_Detail_Begin(int gbuffer)
{
	on = gbuffer && walls && (rm_detail_strength(r_detail->value, 1.0f) > 0.0f) && !r_fullbright->value && R_BloomLook();
	classed = RM_Material_Begin(gbuffer);

	if ((on || classed) && !picture)
	{
		RM_Detail_MakePictures();
	}

	on = on && (picture > 0);
	classed = classed && (picture > 0);

	if (on)
	{
		RM_Detail_MakeWalls();
	}

	packed = (on || classed) && RM_RTDir_Active();
	/* TASK449: without a wall's detail or class, a view whose screens are glass still has its pipeline */
	if (!RM_Screens_Begin(gbuffer) || on || classed)
	{
		rmb_gbuf_set_detail((on || classed) ? picture : 0, plate, packed, rm_detail_strength(r_detail_shine->value, 4.0f));
	}
	else
	{
		rmb_gbuf_set_detail(glass, glass, 0, 0.0f);
	}

	RM_Displays_Begin();   /* TASK452 */

	RM_Detail_Lights(NULL);
}

void
RM_Detail_Lights(const entity_t *e)
{
	rm_plights_t l;

	if (!on && !classed)
	{
		return;
	}

	R_LightsFor(e, &l);

	/* they light no wall then */
	if (!gl1_dynamic->value || gl1_flashblend->value)
	{
		l.count = 0.0f;
	}

	rmb_gbuf_set_detail_lights(&l);
}

void
RM_Detail_Wall(const image_t *image)
{
	rm_detail_t d;
	float density;
	int display;

	if (!on && !classed && !glass)
	{
		return;
	}

	memset(&d, 0, sizeof(d));
	d.pack = packed;

	/* TASK449: on, since a view whose screens are glass comes here without r_detail too. The scale, as RM_Detail_Metal
	   has it: at 0 a worked wall is told nothing of its shape, which Ray traced would take for its class's shine */
	if (on && image && (image->detail > 0) && (image->detail_plain > 0) &&
		(rm_detail_strength(r_detail_scale->value, 4.0f) > 0.0f))
	{
		density = MTL_DETAIL_DENSITY * rm_detail_strength(r_detail_scale->value, 4.0f) / (float)MTL_DETAIL_SIZE;
		d.on = density > 0.0f;
		d.color = rm_detail_strength(r_detail_color->value, 4.0f);
		d.bump = rm_detail_strength(r_detail_bump->value, 4.0f);
		d.shape = rm_detail_strength(r_detail_shape->value, 4.0f);
		d.shine = rm_detail_strength(r_detail_shine->value, 4.0f);
		d.tile[0] = (float)image->width * density;
		d.tile[1] = (float)image->height * density;
		d.lit = r_dlight_term;
		memcpy(d.metal, image->detail_tone, sizeof(d.metal));
		memcpy(d.ratio, &image->detail_tone[3], sizeof(d.ratio));
		rm_detail_plate(image->name, &d);
	}
	else if (classed && image)
	{
		/* TASK451: every other wall, and that one too while it has no detail (r_detail 0, or a picture that is not the game's) */
		rm_material_wall(image->name, image->width, image->height, image->upload_width, image->upload_height,
				r_material->value, d.worn);
	}

	RM_Screens_Wall(image, &d);   /* TASK449 */
	display = RM_Displays_Wall(image, &d);   /* TASK452: its display's picture in the place of a wall's shapes, which a screen has none of */
	rmb_gbuf_set_detail_wall(&d, display ? display : ((on && image) ? image->detail : 0), (on && image) ? image->detail_plain : 0);
}

/* TASK436: the marks' question (rm_marksscene.c), asked after RM_Detail_Begin: RM_Detail_Wall's condition for d.on */
int
RM_Detail_Metal(const image_t *image, float *rgb)
{
	if (!on || !image || (image->detail <= 0) || (image->detail_plain <= 0) ||
		!(rm_detail_strength(r_detail_scale->value, 4.0f) > 0.0f))
	{
		return 0;
	}

	memcpy(rgb, image->detail_tone, 3 * sizeof(float));
	return 1;
}
