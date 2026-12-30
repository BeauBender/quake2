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
 * upscale_textures <2|4> [scale2x|metalfx|vt] [force]: writes 2x or 4x PNG
 * versions of the
 * world textures (textures/ .wal), the sky faces (env/ .tga, which the
 * game draws, else .pcx; FIX562) and the
 * model and player skins (models/ and players/ .pcx, not the players'
 * _i.pcx icons) of the player's own data into the write directory,
 * FS_Gamedir(), under the same names with .png, where r_retexturing
 * loads them at the original's size (docs/plans/high-resolution.md,
 * P6). With scale2x (the default) the indices are scaled, once per
 * doubling, then converted with the 8-bit palette as the renderers
 * convert them; with metalfx (TASK124, decision 0012, macOS) they are
 * converted first and scaled by MetalFX's spatial scaler in one pass
 * (CL_UpscaleRGBA, cl_upscale_metalfx.m); with vt (TASK167, macOS 26)
 * the same RGBA path runs VideoToolbox's super-resolution scaler
 * (cl_upscale_vt.m), whose model the operating system downloads once,
 * started from the menu item only (a run without it refuses and writes
 * nothing; decision 0013). Where a backend
 * is unsupported the run says so in one line and uses scale2x. The PNG is written by
 * ImageIO (decision 0010). A file that exists is left
 * alone unless force is given; a link is never written through.
 *
 * This file does the I/O only: listing, loading, scaling, and it hands
 * the real steps to CL_UpscaleWriteOut. Every decision is made in
 * cl_upscale.c, where the unit tests run it: which names are sources
 * and how they are written (CL_UpscaleOutName), which directories are
 * walked, skip, write or refuse, the order of one file's steps, the
 * git work-tree check of the write directory and of each output file's
 * directory, the file write itself, the demo and remote-server
 * refusal, the counts and the summary line.
 *
 * =======================================================================
 */

#include "header/client.h"
#include "header/upscale.h"
#include "header/upscale_metalfx.h"
#include "header/upscale_vt.h"
#include "refresh/files/imgdecode.h"
#include "refresh/files/skyorder.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#ifndef _WIN32
#include <sys/statvfs.h>
#endif

#if !(defined(__APPLE__) && TARGET_OS_OSX)
/* cl_upscale_metalfx.m is built for macOS only (decision 0012) */
#define UPSCALE_NO_METALFX "not built for this platform"

int
CL_UpscaleMetalFXAvailable(char *reason, size_t size)
{
	Q_strlcpy(reason, UPSCALE_NO_METALFX, size);
	return 0;
}

int
CL_UpscaleMetalFXBegin(char *reason, size_t size)
{
	Q_strlcpy(reason, UPSCALE_NO_METALFX, size);
	return 0;
}

int
CL_UpscaleMetalFXScale(void *ctx, const unsigned char *in, int iw, int ih,
		unsigned char *out, int ow, int oh)
{
	(void)ctx;
	(void)in;
	(void)iw;
	(void)ih;
	(void)out;
	(void)ow;
	(void)oh;
	return 0;
}

void
CL_UpscaleMetalFXEnd(void)
{
}

/* cl_upscale_vt.m is built for macOS only (TASK167): iOS says unsupported */
void
CL_UpscaleVTFacts(int factor, upscale_vt_facts_t *facts)
{
	(void)factor;
	memset(facts, 0, sizeof(*facts));
}

int
CL_UpscaleVTAvailable(int factor, char *reason, size_t size)
{
	(void)factor;
	Q_strlcpy(reason, UPSCALE_NO_METALFX, size);
	return 0;
}

int
CL_UpscaleVTFetchStart(int factor, char *reason, size_t size)
{
	(void)factor;
	Q_strlcpy(reason, UPSCALE_NO_METALFX, size);
	return 0;
}

upscale_vt_fetch_t
CL_UpscaleVTFetchState(char *reason, size_t size)
{
	Q_strlcpy(reason, "", size);
	return UPSCALE_VT_FETCH_IDLE;
}

int
CL_UpscaleVTFetchPercent(void)
{
	return -1;
}

int
CL_UpscaleVTBegin(int factor, char *reason, size_t size)
{
	(void)factor;
	Q_strlcpy(reason, UPSCALE_NO_METALFX, size);
	return 0;
}

int
CL_UpscaleVTScale(void *ctx, const unsigned char *in, int iw, int ih,
		unsigned char *out, int ow, int oh)
{
	return CL_UpscaleMetalFXScale(ctx, in, iw, ih, out, ow, oh);
}

void
CL_UpscaleVTEnd(void)
{
}
#endif

/*
 * Every name with an extension of kind in its directory and the ones below
 * it, from the paks and the loose files of every search path, into
 * files (once each). The listing is bounded: UPSCALE_MAX_DIRS
 * directories, UPSCALE_MAX_FILES names; n->cut is set when it stops at
 * either, and a loose directory whose name is refused is counted in
 * n->baddirs.
 */
static void
CL_UpscaleList(const upscale_kind_t *kind, strlist_t *files,
		upscale_count_t *n)
{
	const char *const exts[] = { kind->ext, kind->full };
	strlist_t dirs;
	int d;

	StrList_Init(&dirs, 0);
	StrList_Append(&dirs, kind->dir);

	/* CL_UpscaleListAdd keeps dirs.num at most UPSCALE_MAX_DIRS */
	for (d = 0; d < dirs.num; d++)
	{
		char pattern[MAX_OSPATH];
		strlist_t found;
		int i, e;

		for (e = 0; (e < (int)ARRLEN(exts)) && exts[e]; e++)
		{
			/* in a pak the star also matches '/': everything below */
			Com_sprintf(pattern, sizeof(pattern), "%s/*.%s", dirs.data[d], exts[e]);
			found = FS_ListFiles2(pattern, 0, SFF_SUBDIR);

			for (i = 0; i < found.num; i++)
			{
				if (!CL_UpscaleListAdd(files, found.data[i], UPSCALE_MAX_FILES, &n->cut))
				{
					break;
				}
			}

			StrList_Free(&found);
		}

		/* loose directories are listed one level at a time */
		Com_sprintf(pattern, sizeof(pattern), "%s/*", dirs.data[d]);
		found = FS_ListFiles2(pattern, SFF_SUBDIR, 0);

		for (i = 0; i < found.num; i++)
		{
			if (!CL_UpscaleListDir(&dirs, found.data[i], &n->cut, &n->baddirs))
			{
				break;
			}
		}

		StrList_Free(&found);
	}

	StrList_Free(&dirs);
}

/*
 * The palette indices of name, w by h: the first mip level of a .wal,
 * or an 8-bit .pcx, its size checked before anything is allocated for
 * its pixels. NULL when the file is refused or cannot be read.
 */
static unsigned char *
CL_UpscaleLoad(const char *name, int wal, int *w, int *h, int *refused)
{
	unsigned char *raw = NULL, *idx = NULL;
	int len, ok;
	size_t ofs = 0;

	*refused = 0;
	len = FS_LoadFile(name, (void **)&raw);

	if (!raw || (len <= 0))
	{
		return NULL;
	}

	ok = wal ? CL_UpscaleWalPixels(raw, (size_t)len, w, h, &ofs) :
		CL_UpscalePcxSize(raw, (size_t)len, w, h);

	if (!ok)
	{
		FS_FreeFile(raw);
		*refused = 1;
		return NULL;
	}

	if (wal)
	{
		idx = malloc((size_t)*w * *h);

		if (idx)
		{
			memcpy(idx, raw + ofs, (size_t)*w * *h);
		}

		FS_FreeFile(raw);
	}
	else
	{
		char path[MAX_QPATH];
		byte *pic = NULL, *pal = NULL;
		int pw = 0, ph = 0, bits = 0;

		FS_FreeFile(raw);
		Q_strlcpy(path, name, sizeof(path));
		SCR_LoadImageWithPalette(path, &pic, &pal, &pw, &ph, &bits);
		free(pal);

		/* what the header said, as 8-bit indices */
		if (CL_UpscalePcxDecodedOk(pic, bits, pw, ph, *w, *h))
		{
			idx = pic;
		}
		else
		{
			free(pic);
		}
	}

	return idx;
}

/*
 * The first size bytes of the file name into head, zeros after its end: the
 * file's length, 0 when it cannot be read.
 */
static int
CL_UpscaleReadHead(const char *name, unsigned char *head, int size)
{
	fileHandle_t f = 0;
	int len;

	memset(head, 0, size);
	len = FS_FOpenFile(name, &f, false);

	if (!f)
	{
		return 0;
	}

	if ((len <= 0) || (FS_Read(head, (len < size) ? len : size, f) <= 0))
	{
		len = 0;
	}

	FS_FCloseFile(f);

	return len;
}

/*
 * The size a .tga's header gives: 0 when the decoder refuses the file for
 * what the header says, or for its length, so that it is not loaded for that.
 */
static int
CL_UpscaleFullSize(const char *name, int *w, int *h)
{
	unsigned char head[18];
	int len = CL_UpscaleReadHead(name, head, sizeof(head));

	return IMGDEC_FileSizeOk((size_t)len, IMGDEC_MAX_FILE) &&
		!IMGDEC_TgaLayoutRefused(head, (size_t)len) &&
		SkyOrder_TgaSize(head, (size_t)len, w, h) &&
		IMGDEC_AreaOk((size_t)*w, (size_t)*h, IMGDEC_MAX_AREA);
}

/*
 * The RGBA8 texels of the .tga name, w by h, as the client's image loader
 * reads it. NULL when it cannot be decoded, whatever size its header gives,
 * and, with *refused set, when it decodes, so that the game draws it, but is
 * larger than what is scaled. Such a file is decoded to tell the two apart.
 */
static unsigned char *
CL_UpscaleLoadFull(const char *name, int *w, int *h, int *refused)
{
	char path[MAX_QPATH];
	byte *pic = NULL;
	int pw = 0, ph = 0, bits = 0;

	*refused = 0;

	if (!CL_UpscaleFullSize(name, w, h))
	{
		return NULL;
	}

	Q_strlcpy(path, name, sizeof(path));
	SCR_LoadImageWithPalette(path, &pic, NULL, &pw, &ph, &bits);

	/* what the header said */
	if (pic && ((bits != 32) || (pw != *w) || (ph != *h)))
	{
		free(pic);
		pic = NULL;
	}

	if (pic && !CL_UpscaleSizeOk(*w, *h))
	{
		free(pic);
		pic = NULL;
		*refused = 1;
	}

	return pic;
}

/* one source and what is needed to scale it: the steps' context */
typedef struct
{
	const char *name;
	const upscale_kind_t *kind;
	int factor;
	upscale_backend_t backend;
	const unsigned *table;
	upscale_gitcache_t *git;
	int made; /* the directory step succeeded, with there its answer */
	size_t there;
} upscale_job_t;

static upscale_entry_t
CL_UpscaleStepEntry(void *ctx, const char *path)
{
	(void)ctx;

	return CL_UpscaleEntryKind(path);
}

static int
CL_UpscaleStepMakeDirs(void *ctx, const char *path)
{
	upscale_job_t *job = ctx;

	/* FS_CreatePathChecked refuses a ".." below the write directory; one
	   in the write directory itself is refused here, "a..b" too, which
	   FS_CreatePathTry takes */
	if (strstr(path, ".."))
	{
		return 0;
	}

	job->made = FS_CreatePathChecked(path, strlen(FS_Gamedir()), &job->there);

	return job->made;
}

static int
CL_UpscaleStepGit(void *ctx, const char *path)
{
	return CL_UpscalePathInGitTree(((upscale_job_t *)ctx)->git, path);
}

/* what scales RGBA texels for a backend */
static upscale_scaler_t
CL_UpscaleScaler(upscale_backend_t backend)
{
	switch (backend)
	{
		case UPSCALE_VT:
			return CL_UpscaleVTScale;
		case UPSCALE_METALFX:
			return CL_UpscaleMetalFXScale;
		default:
			return CL_UpscaleScale2xRGBA;
	}
}

/* the source loaded, scaled and encoded as a PNG */
static upscale_outcome_t
CL_UpscaleStepMake(void *ctx, unsigned char **png, size_t *pnglen)
{
	const upscale_job_t *job = ctx;
	char name[MAX_QPATH];
	unsigned char *idx = NULL, *full = NULL, *big, *rgba = NULL;
	int w = 0, h = 0, refused = 0, factor = job->factor;

	/* the game draws this one, and the other where it does not decode */
	if (job->kind->full && CL_UpscaleWithExt(job->name, job->kind->full, name, sizeof(name)))
	{
		full = CL_UpscaleLoadFull(name, &w, &h, &refused);
	}

	if (!full && !refused && CL_UpscaleWithExt(job->name, job->kind->ext, name, sizeof(name)))
	{
		idx = CL_UpscaleLoad(name, job->kind->wal, &w, &h, &refused);
	}

	if (!full && !idx)
	{
		Com_DPrintf("upscale_textures: %s %s\n", refused ? "refused size of" :
			"cannot read", job->name);
		return refused ? UPSCALE_REFUSED : UPSCALE_FAILED;
	}

	if (idx && job->kind->skin)
	{
		CL_UpscaleFloodFillSkin(idx, w, h, job->table);
	}

	if (full)
	{
		rgba = CL_UpscaleFull(full, w, h, factor, CL_UpscaleScaler(job->backend), NULL);
		free(full);
	}
	else if (CL_UpscaleBackendRGBA(job->backend))
	{
		/* the RGBA padded, scaled in one pass, cropped, its alpha from the indices */
		rgba = CL_UpscaleRGBA(idx, w, h, factor, job->kind->wrap, job->table,
			CL_UpscaleScaler(job->backend), NULL);
		free(idx);
	}
	else
	{
		big = CL_UpscaleIndices(idx, w, h, factor, job->kind->wrap);
		free(idx);

		/* w and h are at most UPSCALE_MAX_SIDE, so the RGBA size fits */
		if (big)
		{
			rgba = CL_UpscaleToRGBA(big, (size_t)w * factor,
				(size_t)h * factor, job->table);
		}

		free(big);
	}

	if (!rgba || (IMGDEC_EncodePNG(rgba, (size_t)w * factor,
		(size_t)h * factor, png, pnglen) != IMGDEC_OK))
	{
		Com_DPrintf("upscale_textures: cannot scale %s\n", job->name);
		free(rgba);
		free(*png);
		*png = NULL;
		return UPSCALE_FAILED;
	}

	free(rgba);

	return UPSCALE_WRITTEN;
}

static int
CL_UpscaleStepWrite(void *ctx, const char *path, const unsigned char *data,
		size_t len)
{
	(void)ctx;

	return CL_UpscaleWriteFile(path, data, len);
}

/* the run's lines the menu's page shows after its end text (CL_UpscaleLast):
   the first file's reason the console got, and the backend's fallback */
static char upscale_first[MAX_OSPATH + 128];
static char upscale_fallback[MAX_OSPATH + 512];

static void
CL_UpscaleStepSay(void *ctx, int developer, const char *path,
		const char *text)
{
	(void)ctx;

	if (developer)
	{
		Com_DPrintf("upscale_textures: %s: %s\n", path, text);
	}
	else
	{
		Com_Printf("upscale_textures: %s: %s\n", path, text);

		/* the later ones are counted in the summary */
		if (!upscale_first[0])
		{
			snprintf(upscale_first, sizeof(upscale_first),
				"upscale_textures: %s: %s\n", path, text);
		}
	}
}

static const upscale_steps_t upscale_steps = {
	CL_UpscaleStepEntry,
	CL_UpscaleStepMakeDirs,
	CL_UpscaleStepGit,
	CL_UpscaleStepMake,
	CL_UpscaleStepWrite,
	CL_UpscaleStepSay
};

/* scales name and writes it as its output name in the write directory */
static upscale_outcome_t
CL_UpscaleOne(const char *name, const upscale_kind_t *kind, int factor,
		upscale_backend_t backend, int force, const unsigned *table,
		upscale_gitcache_t *git, size_t *bytes)
{
	char outname[MAX_QPATH], path[MAX_OSPATH];
	upscale_job_t job;
	upscale_outcome_t outcome;

	*bytes = 0;

	if (!CL_UpscaleOutName(name, outname, sizeof(outname)) ||
		!CL_UpscaleOutPath(FS_Gamedir(), outname, path, sizeof(path)))
	{
		Com_DPrintf("upscale_textures: refused name %s\n", name);
		return UPSCALE_REFUSED;
	}

	job.name = name;
	job.kind = kind;
	job.factor = factor;
	job.backend = backend;
	job.table = table;
	job.git = git;
	job.made = 0;
	job.there = 0;

	outcome = CL_UpscaleWriteOut(path, force, &upscale_steps, &job, bytes);

	/* a file that was not written leaves no directory made for it */
	if (job.made && (outcome != UPSCALE_WRITTEN))
	{
		FS_RemoveCreatedPath(path, job.there);
	}

	return outcome;
}

/*
 * The checks of a vt run at factor (CL_UpscaleVTState), then the run
 * started: 1 when it may scale; 0 with the reason, for scale2x; -1 with
 * the reason when the model is missing or being downloaded, and the run
 * writes nothing. A run never fetches the model: only the menu item
 * does (decision 0013), so no command, stuffed text among them, starts
 * a download. Nothing a run finds is remembered.
 */
static int
CL_UpscaleVTRun(int factor, char *reason, size_t size)
{
	upscale_vt_facts_t facts;
	upscale_vt_state_t state;

	CL_UpscaleVTFacts(factor, &facts);
	state = CL_UpscaleVTState(&facts, factor, reason, size);

	if (state == UPSCALE_VT_FETCH)
	{
		return -1;
	}

	return (state == UPSCALE_VT_READY) && CL_UpscaleVTBegin(factor, reason, size);
}

/* the run under way (TASK331): its sources and what scales them */
typedef struct
{
	strlist_t sources;	/* sorted */
	unsigned table[256];
	upscale_gitcache_t git;
	int quit, supported;
	int menu;	/* the menu's run (CL_UpscaleFromMenu) */
} upscale_cmd_run_t;

static upscale_run_t upscale_run;
static upscale_cmd_run_t upscale_cur;
static int upscale_lines;	/* upscale_textures lines run (CL_UpscaleLast) */
static char upscale_last[MAX_OSPATH + 1024];	/* what the last one came to */
static int upscale_menu_next;	/* CL_UpscaleFromMenu: the next line is the menu's */
static int upscale_menu_ended;	/* the menu's line came to upscale_menu_last */
static char upscale_menu_last[sizeof(upscale_last)];
static int upscale_step_ms = UPSCALE_STEP_MS;	/* the tests set 0: one file a step */

static int
CL_UpscaleSortCmp(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* the source at position i, as the kind its directory makes it */
static upscale_outcome_t
CL_UpscaleRunOne(void *ctx, int i, size_t *bytes)
{
	upscale_cmd_run_t *cur = ctx;
	const char *name = cur->sources.data[i];
	int k;

	*bytes = 0;

	/* the kinds' directories differ: one kind at most */
	for (k = 0; k < UPSCALE_KINDS; k++)
	{
		if (CL_UpscaleIsSource(CL_UpscaleKind(k), name))
		{
			return CL_UpscaleOne(name, CL_UpscaleKind(k), upscale_run.factor,
				upscale_run.backend, upscale_run.force, cur->table, &cur->git,
				bytes);
		}
	}

	return UPSCALE_REFUSED;
}

/* the menu's line came to what the last line came to */
static void
CL_UpscaleMenuEnd(void)
{
	Q_strlcpy(upscale_menu_last, upscale_last, sizeof(upscale_menu_last));
	upscale_menu_ended = 1;
}

/* the run ended: its backend's objects go, the end text, then quit */
static void
CL_UpscaleRunEnded(void *ctx)
{
	upscale_cmd_run_t *cur = ctx;
	char text[MAX_OSPATH + 1024];

	if (cur->supported && (upscale_run.backend == UPSCALE_METALFX))
	{
		CL_UpscaleMetalFXEnd();
	}
	else if (cur->supported && (upscale_run.backend == UPSCALE_VT))
	{
		CL_UpscaleVTEnd();
	}

	StrList_Free(&cur->sources);
	CL_UpscaleRunEndText(&upscale_run, text, sizeof(text));
	Com_Printf("%s", text);
	Q_strlcpy(upscale_last, text, sizeof(upscale_last));

	/* the menu's page also says what makes them show */
	if (upscale_run.n.written > 0)
	{
		Q_strlcat(upscale_last, UPSCALE_SAY_SHOW, sizeof(upscale_last));
	}

	/* after the end text, which stays whole: a cut falls in these */
	Q_strlcat(upscale_last, upscale_fallback, sizeof(upscale_last));
	Q_strlcat(upscale_last, upscale_first, sizeof(upscale_last));

	if (cur->menu)
	{
		cur->menu = 0;
		CL_UpscaleMenuEnd();
	}

	/* quitting already: nothing to queue */
	if (cur->quit && (upscale_run.how != UPSCALE_END_QUIT))
	{
		Cbuf_AddText("quit\n");
	}
}

static int
CL_UpscaleRunClock(void *ctx)
{
	(void)ctx;

	return Sys_Milliseconds();
}

/* the values the world check compares */
static void
CL_UpscaleWorldNow(upscale_world_t *w)
{
	memset(w, 0, sizeof(*w));
	w->state = cls.state;
	w->local = NET_IsLocalAddress(cls.netchan.remote_address);
	w->demo = cl.attractloop;
	w->server = Com_ServerState();
	w->serverdata = cl_serverdata_count;
	Q_strlcpy(w->gamedir, FS_Gamedir(), sizeof(w->gamedir));
}

/* a refusal: printed as before, and kept for the menu's page */
static void
CL_UpscaleRefuse(const char *text)
{
	Com_Printf("%s", text);
	Q_strlcpy(upscale_last, text, sizeof(upscale_last));
}

/* every source of every kind, sorted, into sources; the listing's counts in n */
static void
CL_UpscaleSources(strlist_t *sources, upscale_count_t *n)
{
	int k;

	StrList_Init(sources, 0);

	for (k = 0; k < UPSCALE_KINDS; k++)
	{
		const upscale_kind_t *kind = CL_UpscaleKind(k);
		const int first = sources->num;
		strlist_t files;
		int i;

		StrList_Init(&files, 0);
		CL_UpscaleList(kind, &files, n);

		for (i = 0; i < files.num; i++)
		{
			/* a face that has both files is one source */
			if (CL_UpscaleIsSource(kind, files.data[i]) &&
				!(kind->full && CL_UpscaleListed(sources, first, files.data[i])))
			{
				StrList_Append(sources, files.data[i]);
			}
		}

		StrList_Free(&files);
	}

	/* a run stopped early goes on in the same order */
	if (sources->num > 1)
	{
		qsort(sources->data, sources->num, sizeof(sources->data[0]),
			CL_UpscaleSortCmp);
	}
}

/*
 * The refusals, then the run started: 1 when it was, -1 when the refusal
 * is that a run is under way, 0 for each other one. Each refusal says
 * why in one line; the files are scaled by the frames' steps
 * (CL_UpscaleTick).
 */
static int
CL_UpscaleStart(int factor, upscale_backend_t backend, int force, int quit,
		int menu)
{
	const char *colormap = "pics/colormap.pcx";
	const unsigned char *palette;
	unsigned char *raw = NULL;
	char reason[192];
	upscale_run_calls_t calls = { CL_UpscaleRunOne, CL_UpscaleRunEnded,
		CL_UpscaleRunClock, &upscale_cur };
	upscale_world_t world;
	upscale_count_t n;
	int len, supported;

	if (!CL_UpscaleAllowed(cls.state >= ca_connected,
		NET_IsLocalAddress(cls.netchan.remote_address), cl.attractloop))
	{
		CL_UpscaleRefuse(UPSCALE_SERVER_REFUSAL);
		return 0;
	}

	/* before a backend is begun: the run's own is in use */
	if (upscale_run.state == UPSCALE_RUN_RUNNING)
	{
		CL_UpscaleRefuse(va("upscale_textures: a run is under way (%d of %d); upscale_cancel ends it\n",
			upscale_run.pos, upscale_run.total));
		return -1;
	}

#ifndef __APPLE__
	CL_UpscaleRefuse("upscale_textures: no PNG encoder on this platform\n");
	return 0;
#endif

	if (CL_UpscaleDirInGitTree(FS_Gamedir()))
	{
		/* not va: its 1024 bytes would cut a long write directory's line */
		char msg[sizeof(upscale_last)];

		Com_sprintf(msg, sizeof(msg), "upscale_textures: refusing to write: %s is inside a git work tree, or its real path is unknown\n",
			FS_Gamedir());
		CL_UpscaleRefuse(msg);
		return 0;
	}

	len = FS_LoadFile(colormap, (void **)&raw);
	palette = (raw && (len > 0)) ? CL_UpscalePalette(raw, (size_t)len) : NULL;

	if (!palette)
	{
		CL_UpscaleRefuse(va("upscale_textures: no 8-bit palette in %s\n", colormap));

		if (raw)
		{
			FS_FreeFile(raw);
		}

		return 0;
	}

	CL_UpscaleTable(palette, upscale_cur.table);
	FS_FreeFile(raw);

	/* a backend's objects live for this run only; unsupported: scale2x, one line */
	reason[0] = '\0';
	supported = 0;

	if (backend == UPSCALE_METALFX)
	{
		supported = CL_UpscaleMetalFXBegin(reason, sizeof(reason));
	}
	else if (backend == UPSCALE_VT)
	{
		supported = CL_UpscaleVTRun(factor, reason, sizeof(reason));

		if (supported < 0)
		{
			CL_UpscaleRefuse(va("upscale_textures: vt: %s; nothing written\n", reason));
			return 0;
		}
	}

	/* this run's own lines: the chooser empties the fallback first */
	upscale_first[0] = '\0';
	backend = CL_UpscaleChooseBackend(backend, supported, reason,
		upscale_fallback, sizeof(upscale_fallback));

	if (upscale_fallback[0])
	{
		Com_Printf("%s", upscale_fallback);
	}

	memset(&n, 0, sizeof(n));
	memset(&upscale_cur.git, 0, sizeof(upscale_cur.git));
	upscale_cur.quit = quit;
	upscale_cur.menu = menu;
	upscale_cur.supported = supported;
	CL_UpscaleSources(&upscale_cur.sources, &n);
	CL_UpscaleWorldNow(&world);

	return CL_UpscaleRunStart(&upscale_run, &calls, upscale_cur.sources.num,
		&n, factor, backend, force, &world);
}

void
CL_UpscaleTextures_f(void)
{
	const char *argv[5];
	upscale_backend_t backend;
	int argc, factor, force, quit, k;
	const int menu = upscale_menu_next;

	upscale_menu_next = 0;
	argc = Cmd_Argc();
	upscale_lines++;
	upscale_last[0] = '\0';

	for (k = 0; (k < argc) && (k < 5); k++)
	{
		argv[k] = Cmd_Argv(k);
	}

	if ((argc > 5) ||
		!CL_UpscaleParseArgs(argc, argv, &factor, &backend, &force, &quit))
	{
		CL_UpscaleRefuse(UPSCALE_USAGE);
	}
	/* a run that does not start ends at once: quit is not left waiting;
	   but a quit now would cut short a run under way (AR-13) */
	else if ((CL_UpscaleStart(factor, backend, force, quit, menu) == 0) && quit)
	{
		Cbuf_AddText("quit\n");
	}

	/* the menu's line that left no run of its own going has come to its end */
	if (menu && !(CL_UpscaleRunning() && upscale_cur.menu))
	{
		CL_UpscaleMenuEnd();
	}
}

void
CL_UpscaleCancel_f(void)
{
	if (upscale_run.state != UPSCALE_RUN_RUNNING)
	{
		Com_Printf("upscale_cancel: no upscale_textures run is under way\n");
		return;
	}

	CL_UpscaleRunEnd(&upscale_run, UPSCALE_END_CANCELLED);
}

void
CL_UpscaleTick(void)
{
	upscale_world_t now;

	if (upscale_run.state != UPSCALE_RUN_RUNNING)
	{
		return;
	}

	CL_UpscaleWorldNow(&now);
	CL_UpscaleRunStep(&upscale_run, &now, upscale_step_ms);
}

void
CL_UpscaleShutdown(upscale_end_t how)
{
	CL_UpscaleRunEnd(&upscale_run, how);
}

int
CL_UpscaleProgress(char *out, size_t size)
{
	if (upscale_run.state != UPSCALE_RUN_RUNNING)
	{
		return 0;
	}

	CL_UpscaleRunProgress(&upscale_run, Sys_Milliseconds(), out, size);

	return 1;
}

/*
 * The size of the .wal or .pcx name from its header, checked as the run's
 * load checks it (CL_UpscaleWalPixels, CL_UpscalePcxSize): 1 with w and h; 0
 * when the run refuses it or it cannot be opened. Only the header is
 * read: both checks look at the header alone and at the file's length,
 * which is passed whole.
 */
static int
CL_UpscaleSourceSize(const char *name, int wal, int *w, int *h)
{
	unsigned char head[sizeof(miptex_t) + sizeof(pcx_t)];
	int len = CL_UpscaleReadHead(name, head, sizeof(head));
	size_t ofs;

	return wal ? CL_UpscaleWalPixels(head, (size_t)len, w, h, &ofs) :
		CL_UpscalePcxSize(head, (size_t)len, w, h);
}

/*
 * The most bytes a w by h source scaled factor times is written as, for
 * any backend: the scanlines of its RGBA8 PNG, 4 bytes a texel and a
 * filter byte a row; 1/256 of them more for deflate's stored blocks (5
 * bytes each 65535), which an encoder falls back to when the pixels do
 * not compress, and the IDAT chunks' headers (12 bytes each 8192 or
 * more), together under 1/600; and 1024 bytes a file for the signature,
 * IHDR, the zlib wrapper, IEND and what else an encoder adds (ImageIO's
 * sRGB and eXIf: about 160 bytes in all, docs/runbook/FIX391.md). An
 * encoder that compresses writes less. The disk keeps a file in whole
 * blocks, so the bound is rounded up to block bytes.
 */
static unsigned long long
CL_UpscalePlanBytes(int w, int h, int factor, unsigned long long block)
{
	unsigned long long ow = (unsigned long long)w * factor;
	unsigned long long oh = (unsigned long long)h * factor;
	unsigned long long raw = oh * (4 * ow + 1);
	unsigned long long most = raw + raw / 256 + 1024;

	return (most + block - 1) / block * block;
}

/*
 * CL_UpscalePlanBytes of the source name: 0 when its files' headers tell that
 * the run writes nothing for it
 */
static unsigned long long
CL_UpscaleSourceBytes(const char *name, int factor, unsigned long long block)
{
	const upscale_kind_t *kind = NULL;
	unsigned long long bytes = 0, other;
	char file[MAX_QPATH];
	int k, w, h;

	for (k = 0; (k < UPSCALE_KINDS) && !kind; k++)
	{
		kind = CL_UpscaleIsSource(CL_UpscaleKind(k), name) ? CL_UpscaleKind(k) : NULL;
	}

	if (!kind)
	{
		return 0;
	}

	if (kind->full && CL_UpscaleWithExt(name, kind->full, file, sizeof(file)) &&
		CL_UpscaleFullSize(file, &w, &h) && CL_UpscaleSizeOk(w, h))
	{
		bytes = CL_UpscalePlanBytes(w, h, factor, block);
	}

	/* it can still fail to decode, too large or not, and give way to the
	   other: room for either */
	if (CL_UpscaleWithExt(name, kind->ext, file, sizeof(file)) &&
		CL_UpscaleSourceSize(file, kind->wal, &w, &h))
	{
		other = CL_UpscalePlanBytes(w, h, factor, block);
		bytes = (other > bytes) ? other : bytes;
	}

	return bytes;
}

int
CL_UpscaleRunning(void)
{
	return upscale_run.state == UPSCALE_RUN_RUNNING;
}

void
CL_UpscalePlan(int factor, int force, upscale_plan_t *plan)
{
	strlist_t sources;
	upscale_count_t n;
	/* the disk's block, when statvfs does not tell it */
	unsigned long long block = 4096;
	int i;
#ifndef _WIN32
	struct statvfs fs;
#endif

	memset(plan, 0, sizeof(*plan));
	memset(&n, 0, sizeof(n));

#ifndef _WIN32
	if (statvfs(FS_Gamedir(), &fs) == 0)
	{
		plan->freebytes = (unsigned long long)fs.f_bavail * fs.f_frsize;
		plan->freeknown = 1;

		if (fs.f_frsize > 0)
		{
			block = fs.f_frsize;
		}
	}
#endif

	CL_UpscaleSources(&sources, &n);

	for (i = 0; i < sources.num; i++)
	{
		char outname[MAX_QPATH], path[MAX_OSPATH];
		upscale_action_t action;

		/* as CL_UpscaleOne names it: a name it refuses is counted, no bytes */
		if (!CL_UpscaleOutName(sources.data[i], outname, sizeof(outname)) ||
			!CL_UpscaleOutPath(FS_Gamedir(), outname, path, sizeof(path)))
		{
			plan->files++;
			continue;
		}

		/* as CL_UpscaleWriteOut decides first: skipped, refused or written */
		action = CL_UpscaleAction(CL_UpscaleEntryKind(path), force);

		if (action == UPSCALE_SKIP)
		{
			continue;
		}

		plan->files++;

		/* a source the run's load refuses writes nothing */
		if (action == UPSCALE_WRITE)
		{
			plan->bytes += CL_UpscaleSourceBytes(sources.data[i], factor, block);
		}
	}

	StrList_Free(&sources);
}

/*
 * CL_UpscaleAnyCopy for the loose files of dir in the search path base, and
 * of the directories below it. *left is how many names may be looked at yet.
 */
static int
CL_UpscaleAnyLoose(const char *base, const char *dir, int *left)
{
	const size_t skip = strlen(base) + 1;
	strlist_t dirs;
	int d, any = 0;

	StrList_Init(&dirs, 0);
	StrList_Append(&dirs, dir);

	/* CL_UpscaleListDir keeps dirs.num at most UPSCALE_MAX_DIRS */
	for (d = 0; !any && (d < dirs.num); d++)
	{
		char pattern[MAX_OSPATH];
		const char *path;

		Com_sprintf(pattern, sizeof(pattern), "%s/%s/*", base, dirs.data[d]);

		for (path = Sys_FindFirst(pattern, 0, 0); path && (*left > 0); path = Sys_FindNext(0, 0))
		{
			int cut, refused = 0;

			(*left)--;

			/* a directory or a dead link can have a picture's name */
			if (CL_UpscaleIsCopy(path + skip) && Sys_IsFile(path))
			{
				any = 1;
				break;
			}

			if (Sys_IsDir(path))
			{
				CL_UpscaleListDir(&dirs, path + skip, &cut, &refused);
			}
		}

		Sys_FindClose();
	}

	StrList_Free(&dirs);

	return any;
}

int
CL_UpscaleAnyCopy(void)
{
	const char *first = FS_NextPath(NULL), *base;
	int left = UPSCALE_MAX_FILES;

	/* a file of a pak is one, and its name is in memory */
	if (FS_AnyInPacks(CL_UpscaleIsCopy))
	{
		return 1;
	}

	/* the game directory, where a run writes, comes first, and once more in its place */
	for (base = first; base; base = FS_NextPath(base))
	{
		int k;

		for (k = 0; (k < UPSCALE_KINDS) && ((base == first) || strcmp(base, first)); k++)
		{
			if (CL_UpscaleAnyLoose(base, CL_UpscaleKind(k)->dir, &left))
			{
				return 1;
			}
		}
	}

	return 0;
}

int
CL_UpscaleLast(char *out, size_t size)
{
	if (out)
	{
		Q_strlcpy(out, upscale_last, size);
	}

	return upscale_lines;
}


void
CL_UpscaleFromMenu(void)
{
	upscale_menu_next = 1;
	upscale_menu_ended = 0;
	upscale_menu_last[0] = '\0';
}

int
CL_UpscaleMenuLast(char *out, size_t size)
{
	if (out)
	{
		Q_strlcpy(out, upscale_menu_ended ? upscale_menu_last : "", size);
	}

	return upscale_menu_ended;
}
