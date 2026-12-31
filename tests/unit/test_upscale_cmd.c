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
 * The upscale_textures command (src/client/cl_upscale_cmd.c, included
 * whole; its PNG encoder, MetalFX and VideoToolbox calls are stubbed here;
 * the decoder is the client's own, cl_image.c and ImageIO) when
 * something that is not a directory holds the name of a directory it
 * writes into (FIX257): the file fails, the engine goes on and nothing
 * the run made is left. And a server's download that puts such a file
 * there, with upscale_textures and import_md5 run after it. And a
 * server's line naming the command, refused by the player-only registry
 * (TASK284) before the command reads it.
 *
 * =======================================================================
 */

#include <dirent.h>
#include <stddef.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test.h"
/* the encoder alone is the stub below: the decoder of the same file is linked */
#define IMGDEC_EncodePNG upc_encode_png
#include "../../src/client/cl_upscale_cmd.c"
#include "../../src/client/header/md5import.h"
#include "../../src/client/menu/header/vidrules.h"
#include "../../src/client/menu/header/optimize.h"
#include "stub_client.h"

void CL_ParseDownload(void);

extern char vid_loaded_renderer[32];	/* vid.c's, a stub here */

/* filesystem.c's write directory */
extern char fs_gamedir[MAX_OSPATH];

/* cmdparser.c's command buffer, where quit is queued */
extern sizebuf_t cmd_text;

/* the PNG stub's answer */
static int upc_encode_fails;

/* 1: the stub ends in a Com_Error(ERR_DROP), a file's step cut short */
static int upc_encode_error;

/* 1: the stub's PNG is as long as a real one of pixels that do not
   compress (upc_png_stored), not 4 bytes */
static int upc_encode_stored;

/*
 * The length of a w by h RGBA8 PNG whose deflate stream is stored, not
 * compressed: what an encoder falls back to when the pixels do not
 * compress, so the most a real one writes for them. The chunks are the
 * ones ImageIO writes (signature, IHDR, sRGB, a 68-byte eXIf, IDAT, IEND;
 * docs/runbook/FIX391.md); the scanlines carry one filter byte each; zlib
 * adds 2 + 4 bytes and a stored block 5 for each 65535; an IDAT chunk 12
 * for each 8192 bytes of the stream.
 */
static size_t
upc_png_stored(size_t w, size_t h)
{
	size_t raw = h * (4 * w + 1);
	size_t z = 2 + raw + 5 * ((raw + 65534) / 65535) + 4;

	return 8 + 25 + 13 + (12 + 68) + z + 12 * ((z + 8191) / 8192) + 12;
}

/* what the last PNG was made of: its size, and its colour when it has one alone */
static int upc_seen_w, upc_seen_h, upc_seen_plain;
static byte upc_seen[4];

imgdec_result_t
upc_encode_png(const unsigned char *rgba, size_t width, size_t height,
		unsigned char **out, size_t *outlen)
{
	size_t len = upc_encode_stored ? upc_png_stored(width, height) : 4, i;

	upc_seen_w = (int)width;
	upc_seen_h = (int)height;
	upc_seen_plain = 1;
	memcpy(upc_seen, rgba, 4);

	for (i = 1; i < width * height; i++)
	{
		upc_seen_plain &= !memcmp(rgba + 4 * i, upc_seen, 4);
	}

	if (upc_encode_error)
	{
		Com_Error(ERR_DROP, "stub: encode");
	}

	*out = upc_encode_fails ? NULL : calloc(1, len);

	if (!*out)
	{
		return IMGDEC_ERR_MEMORY;
	}

	memcpy(*out, "png!", 4);
	*outlen = len;

	return IMGDEC_OK;
}

#if defined(__APPLE__) && TARGET_OS_OSX
/* 1: metalfx and vt start, and scale with nearest neighbour, alpha 255 */
static int upc_scaler;

/* the passes of metalfx and of vt since a test set them to 0 */
static int upc_scaled, upc_scaled_vt;

int
CL_UpscaleMetalFXBegin(char *reason, size_t size)
{
	Q_strlcpy(reason, "stub", size);
	return upc_scaler;
}

static int
upc_nearest(const unsigned char *in, int iw, int ih, unsigned char *out, int ow, int oh)
{
	int x, y;

	for (y = 0; upc_scaler && (y < oh); y++)
	{
		for (x = 0; x < ow; x++)
		{
			unsigned char *o = out + ((size_t)y * ow + x) * 4;

			memcpy(o, in + ((size_t)(y * ih / oh) * iw + x * iw / ow) * 4, 3);
			o[3] = 255;
		}
	}

	return upc_scaler;
}

int
CL_UpscaleMetalFXScale(void *ctx, const unsigned char *in, int iw, int ih,
		unsigned char *out, int ow, int oh)
{
	(void)ctx;
	upc_scaled += upc_scaler;

	return upc_nearest(in, iw, ih, out, ow, oh);
}

void
CL_UpscaleMetalFXEnd(void)
{
}

/* what VideoToolbox says: all zero, not built */
static upscale_vt_facts_t upc_vt;

void
CL_UpscaleVTFacts(int factor, upscale_vt_facts_t *facts)
{
	(void)factor;
	*facts = upc_vt;
}

int
CL_UpscaleVTBegin(int factor, char *reason, size_t size)
{
	(void)factor;
	Q_strlcpy(reason, "stub", size);
	return upc_scaler;
}

int
CL_UpscaleVTScale(void *ctx, const unsigned char *in, int iw, int ih,
		unsigned char *out, int ow, int oh)
{
	(void)ctx;
	upc_scaled_vt += upc_scaler;

	return upc_nearest(in, iw, ih, out, ow, oh);
}

void
CL_UpscaleVTEnd(void)
{
}
#endif

/* a game directory of this name, new, with the sources in baseq2. It is
   set directly, by its whole path; upc_done sets it back. */
static void
upc_game(const char *dir)
{
	byte wal[sizeof(miptex_t) + 4] = {0};
	byte pcx[sizeof(pcx_t) + 1 + 768] = {0};
	miptex_t mt;

	memset(&mt, 0, sizeof(mt));
	mt.width = LittleLong(2);
	mt.height = LittleLong(2);
	mt.offsets[0] = LittleLong((int)sizeof(mt));
	memcpy(wal, &mt, sizeof(mt));
	t_write_file("data/baseq2/textures/fix257/sub/a.wal", wal, sizeof(wal));
	/* manufacturer, version, encoding, bits, one plane: 1 by 1 */
	pcx[0] = 10;
	pcx[1] = 5;
	pcx[2] = 1;
	pcx[3] = 8;
	pcx[offsetof(pcx_t, color_planes)] = 1;
	t_write_file("data/baseq2/pics/colormap.pcx", pcx, sizeof(pcx));

	memset(&cls, 0, sizeof(cls));
	memset(&cl, 0, sizeof(cl));
	upc_encode_fails = 0;
	upc_encode_error = 0;
	upc_encode_stored = 0;
	t_write_file(va("%s/.keep", dir), "", 0);
	snprintf(fs_gamedir, MAX_OSPATH, "%s/%s", t_tmpdir(), dir);
}

static void
upc_done(void)
{
	/* a run a test left running ends before its game directory goes */
	CL_UpscaleShutdown(UPSCALE_END_QUIT);
	upscale_step_ms = UPSCALE_STEP_MS;
	upc_encode_fails = 0;
	upc_encode_error = 0;
	upc_encode_stored = 0;
	unlink(va("%s/data/baseq2/textures/fix257/sub/a.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/textures/fix257/sub/b.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/textures/fix257/sub/c.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/textures/fix257/sub/d.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/textures/fix257/sub/e.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/textures/fix257/sub/x y.wal", t_tmpdir()));
	unlink(va("%s/data/baseq2/pics/colormap.pcx", t_tmpdir()));
	memset(&cls, 0, sizeof(cls));
	FS_BuildGameSpecificSearchPath("");
}

/* what is at name in the game directory: 'd', 'l', 'f', or '-' */
static int
upc_kind(const char *name)
{
	struct stat st;

	if (lstat(va("%s/%s", FS_Gamedir(), name), &st) != 0)
	{
		return '-';
	}

	return S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : 'f';
}

/* the command line, run as typed: a run starts, nothing more */
static void
upc_cmd(char *line)
{
	Cmd_TokenizeString(line, false);
	t_console_reset();
	CL_UpscaleTextures_f();
}

/* the frames' steps until the run ends: how many there were */
static int
upc_steps(void)
{
	int frames = 0;

	while ((upscale_run.state == UPSCALE_RUN_RUNNING) && (frames < 1000))
	{
		CL_UpscaleTick();
		frames++;
	}

	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);

	return frames;
}

static void
upc_run(void)
{
	upc_cmd("upscale_textures 2");
	upc_steps();
}

#define UPC_OUT "textures/fix257/sub/a.png"

/* the real directory step on UPC_OUT's path */
static int
upc_makedirs(void)
{
	char path[MAX_OSPATH];
	upscale_job_t job;

	memset(&job, 0, sizeof(job));
	snprintf(path, sizeof(path), "%s/" UPC_OUT, FS_Gamedir());

	return CL_UpscaleStepMakeDirs(&job, path);
}

/* what the menu's line of "fine textures..." counts as a copy (TASK387) */
TEST(upscale_any_copy)
{
	static const struct { const char *name; int counts; } files[] = {
		{ "textures/e1u1/any.png", 1 }, { "env/any_bk.png", 1 }, { "players/male/any.png", 1 },
		{ "models/monsters/any/skin.png", 1 },
		/* a pack that the player installed */
		{ "textures/e1u1/any.tga", 1 }, { "models/items/any/skin.jpg", 1 },
		/* the game's own skies, the skins that import_md5 writes, and what no texture is */
		{ "env/any_bk.tga", 0 }, { "models/monsters/any/md5/skin.png", 0 }, { "textures/e1u1/any.wal", 0 },
		{ "pics/any.png", 0 },
	};
	byte pak[12 + 4 + 64] = "PACK";
	char path[MAX_OSPATH];

	t_write_file("data/anycopy/.keep", "", 0);
	FS_BuildGameSpecificSearchPath("anycopy");
	T_EQ_INT(CL_UpscaleAnyCopy(), 0);

	for (size_t i = 0; i < ARRLEN(files); i++)
	{
		snprintf(path, sizeof(path), "data/anycopy/%s", files[i].name);
		t_write_file(path, "x", 1);
		if (!CL_UpscaleAnyCopy() != !files[i].counts)
		{
			t_fail(__FILE__, __LINE__, "%s: a copy, or none: %d", files[i].name, !files[i].counts);
		}
		unlink(va("%s/%s", t_tmpdir(), path));
	}

	/* a directory and a dead link with a picture's name are none; a link to a file is one, and so is a file further down */
	snprintf(path, sizeof(path), "%s/data/anycopy/textures", t_tmpdir());
	mkdir(path, 0755);
	T_EQ_INT(mkdir(va("%s/dir.png", path), 0755), 0);
	T_EQ_INT(CL_UpscaleAnyCopy(), 0);
	T_EQ_INT(symlink("nothing", va("%s/dead.png", path)), 0);
	T_EQ_INT(symlink(".", va("%s/self", path)), 0);	/* a loop ends */
	T_EQ_INT(CL_UpscaleAnyCopy(), 0);
	t_write_file("data/anycopy/other.bin", "x", 1);
	T_EQ_INT(symlink("../other.bin", va("%s/link.png", path)), 0);
	T_EQ_INT(CL_UpscaleAnyCopy(), 1);
	unlink(va("%s/link.png", path));
	T_EQ_INT(CL_UpscaleAnyCopy(), 0);
	t_write_file("data/anycopy/textures/dir.png/a/b.TGA", "x", 1);
	T_EQ_INT(CL_UpscaleAnyCopy(), 1);
	unlink(va("%s/dir.png/a/b.TGA", path));
	unlink(va("%s/dead.png", path));
	unlink(va("%s/self", path));

	/* and in a pak */
	T_EQ_INT(CL_UpscaleAnyCopy(), 0);
	*(int *)(pak + 4) = LittleLong(16);
	*(int *)(pak + 8) = LittleLong(64);
	Q_strlcpy((char *)pak + 16, "textures/e1u1/any.png", 56);
	*(int *)(pak + 72) = LittleLong(12);
	*(int *)(pak + 76) = LittleLong(4);
	t_write_file("data/anycopy/pak0.pak", pak, sizeof(pak));
	FS_BuildGameSpecificSearchPath("");
	FS_BuildGameSpecificSearchPath("anycopy");
	T_EQ_INT(CL_UpscaleAnyCopy(), 1);
	FS_BuildGameSpecificSearchPath("");
	unlink(va("%s/data/anycopy/pak0.pak", t_tmpdir()));
}

#ifdef __APPLE__
/* elsewhere the command has no PNG encoder and stops first */

static void
upc_run_fails(void)
{
	upc_run();
	T_CONSOLE_HAS(UPC_OUT ": " UPSCALE_SAY_NO_DIR);
}

TEST(upscale_cmd_writes)
{
	upc_game("upcok");
	upc_run();
	T_EQ_INT(upc_kind(UPC_OUT), 'f');
	upc_done();
}

/* the entry step's lstat (ENOTDIR) refuses it before the directory step,
   which is run on its own too */
TEST(upscale_cmd_file_at_dir_fails)
{
	FILE *f;

	upc_game("upcfile");
	T_EQ_INT(mkdir(va("%s/textures", FS_Gamedir()), 0755), 0);
	f = fopen(va("%s/textures/fix257", FS_Gamedir()), "wb");
	T_REQUIRE(f != NULL);
	fclose(f);
	upc_run();
	T_CONSOLE_HAS(UPC_OUT ": " UPSCALE_SAY_UNKNOWN);
	T_EQ_INT(upc_makedirs(), 0);
	T_EQ_INT(upc_kind("textures/fix257"), 'f');
	upc_done();
}

TEST(upscale_cmd_dangling_link_fails)
{
	struct stat st;
	char target[MAX_OSPATH];

	upc_game("upclink");
	snprintf(target, sizeof(target), "%s/upclink_target", t_tmpdir());
	T_EQ_INT(symlink(target, va("%s/textures", FS_Gamedir())), 0);
	upc_run_fails();
	T_EQ_INT(upc_kind("textures"), 'l');
	T_CHECK(lstat(target, &st) != 0);
	upc_done();
}

/* a link to a directory elsewhere: nothing is written through it */
TEST(upscale_cmd_link_to_dir_fails)
{
	char target[MAX_OSPATH];

	upc_game("upcdirlink");
	snprintf(target, sizeof(target), "%s/upcdirlink_target", t_tmpdir());
	T_EQ_INT(mkdir(target, 0755), 0);
	T_EQ_INT(symlink(target, va("%s/textures", FS_Gamedir())), 0);
	upc_run_fails();
	/* rmdir takes only an empty directory */
	T_EQ_INT(rmdir(target), 0);
	upc_done();
}

TEST(upscale_cmd_unwritable_dir_fails)
{
	char dir[MAX_OSPATH];

	upc_game("upcro");
	snprintf(dir, sizeof(dir), "%s/textures", FS_Gamedir());
	T_EQ_INT(mkdir(dir, 0555), 0);

	/* a user no mode bit stops (root): nothing to show */
	if (access(dir, W_OK) != 0)
	{
		upc_run_fails();
		T_EQ_INT(upc_kind("textures/fix257"), '-');
	}

	T_EQ_INT(chmod(dir, 0755), 0);
	upc_done();
}

/* ---- the run across frames (TASK331) ---- */

#define UPC_OUT2 "textures/fix257/sub/b.png"

/* a second source, after a.wal, and one file a frame */
static void
upc_two(const char *dir)
{
	byte wal[sizeof(miptex_t) + 4] = {0};
	miptex_t mt;

	upc_game(dir);
	memset(&mt, 0, sizeof(mt));
	mt.width = LittleLong(2);
	mt.height = LittleLong(2);
	mt.offsets[0] = LittleLong((int)sizeof(mt));
	memcpy(wal, &mt, sizeof(mt));
	t_write_file("data/baseq2/textures/fix257/sub/b.wal", wal, sizeof(wal));
	upscale_step_ms = 0;
}

/* 1 when the directory of UPC_OUT holds a name with .tmp in it */
static int
upc_tmp_left(void)
{
	DIR *d = opendir(va("%s/textures/fix257/sub", FS_Gamedir()));
	struct dirent *e;
	int found = 0;

	if (!d)
	{
		return 0;
	}

	while ((e = readdir(d)) != NULL)
	{
		found |= (strstr(e->d_name, ".tmp") != NULL);
	}

	closedir(d);

	return found;
}

TEST(upscale_cmd_progress_spans_frames)
{
	char text[512];

	upc_two("upcframes");
	upc_cmd("upscale_textures 2");
	/* the command's own frame writes nothing */
	T_EQ_INT(upc_kind(UPC_OUT), '-');
	T_EQ_INT(CL_UpscaleProgress(text, sizeof(text)), 1);
	T_CHECK(strstr(text, "upscaling textures: 0 of 2 (0%)\n") == text);
	CL_UpscaleTick();
	T_EQ_INT(CL_UpscaleProgress(text, sizeof(text)), 1);
	T_CHECK(strstr(text, "upscaling textures: 1 of 2 (50%)\n1 written,") == text);
	T_EQ_INT(upc_kind(UPC_OUT), 'f');
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	T_EQ_INT(upc_steps(), 1);
	T_EQ_INT(CL_UpscaleProgress(text, sizeof(text)), 0);
	T_EQ_INT(upc_kind(UPC_OUT2), 'f');
	T_CONSOLE_HAS("upscale_textures: 2 written, 0 skipped, 0 refused, 0 failed, 8 bytes, 2x, in ");
	upc_done();
}

/* the screen's strings drawn by one SCR_UpdateScreen, with the progress page shown or not */
static int
upc_screen_strings(int page)
{
	stub_client_cvars();
	con.initialized = true;
	viddef.width = 640;
	viddef.height = 480;
	stub_upscale_page = page;
	memset(&stub_calls, 0, sizeof(stub_calls));
	SCR_UpdateScreen();
	stub_upscale_page = 0;
	con.initialized = false;

	return stub_calls.strings;
}

/*
 * TASK331 slice C: the screen draws the run's progress over every menu but
 * the progress page, which draws it itself; so it is drawn once there
 */
TEST(upscale_cmd_overlay_once)
{
	const int idle = upc_screen_strings(0);

	upc_two("upcoverlay");
	upc_cmd("upscale_textures 2");
	T_CHECK(upc_screen_strings(0) > idle);
	T_EQ_INT(upc_screen_strings(1), idle);
	upc_done();
}

/* cancelled after the first file: it stays, the second is not begun */
TEST(upscale_cmd_cancel_keeps_finished)
{
	upc_two("upccancel");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	CL_UpscaleCancel_f();
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_ENDED);
	T_CONSOLE_HAS("upscale_textures: cancelled after 1 of 2;");
	T_CONSOLE_HAS("upscale_textures: 1 written, 0 skipped");
	CL_UpscaleTick();
	T_EQ_INT(upc_kind(UPC_OUT), 'f');
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	T_EQ_INT(upc_tmp_left(), 0);

	/* with no run, cancel says so */
	t_console_reset();
	CL_UpscaleCancel_f();
	T_CONSOLE_HAS("upscale_cancel: no upscale_textures run is under way");
	upc_done();
}

/* a forced run cancelled: the rest keep their earlier copies, and the
   end text gives the forced command, not the plain one */
TEST(upscale_cmd_cancel_force_text)
{
	upc_two("upcforce");
	upc_cmd("upscale_textures 2 force");
	CL_UpscaleTick();
	CL_UpscaleCancel_f();
	T_CONSOLE_HAS("upscale_textures: cancelled after 1 of 2; the files it did not reach keep their earlier copies, and upscale_textures 2 scale2x force writes them all again\n");
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	upc_done();
}

TEST(upscale_cmd_resume_after_cancel)
{
	upc_two("upcresume");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	CL_UpscaleCancel_f();
	upc_cmd("upscale_textures 2");
	upc_steps();
	T_CONSOLE_HAS("upscale_textures: 1 written, 1 skipped, 0 refused, 0 failed, 4 bytes, 2x, in ");
	T_EQ_INT(upc_kind(UPC_OUT2), 'f');
	upc_done();
}

TEST(upscale_cmd_second_run_refused)
{
	upc_two("upcsecond");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	upc_cmd("upscale_textures 4 force");
	T_CONSOLE_HAS("upscale_textures: a run is under way (1 of 2); upscale_cancel ends it\n");
	T_EQ_INT(upscale_run.factor, 2);
	T_EQ_INT(upc_steps(), 1);
	T_CONSOLE_HAS("upscale_textures: 2 written");
	upc_done();
}

TEST(upscale_cmd_gamedir_change_ends)
{
	char was[MAX_OSPATH];

	upc_two("upcgamedir");
	Q_strlcpy(was, fs_gamedir, sizeof(was));
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	snprintf(fs_gamedir, MAX_OSPATH, "%s/upcgamedir2", t_tmpdir());
	CL_UpscaleTick();
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_ENDED);
	T_EQ_INT(upscale_run.how, UPSCALE_END_GAMEDIR);
	T_CONSOLE_HAS("upscale_textures: stopped: the game directory changed after 1 of 2;");
	T_CONSOLE_HAS(va(", in %s\n", was));
	Q_strlcpy(fs_gamedir, was, sizeof(fs_gamedir));
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	upc_done();
}

/* quit (CL_Shutdown) and vid_restart end it; quit, the word, quits after */
TEST(upscale_cmd_shutdown_ends)
{
	upc_two("upcquit");
	SZ_Clear(&cmd_text);
	upc_cmd("upscale_textures 2 quit");
	CL_UpscaleTick();
	CL_UpscaleShutdown(UPSCALE_END_VID_RESTART);
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_ENDED);
	T_CONSOLE_HAS("upscale_textures: stopped by vid_restart after 1 of 2;");
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	T_REQUIRE(cmd_text.cursize >= 5);
	T_EQ_MEM(cmd_text.data + cmd_text.cursize - 5, "quit\n", 5);
	SZ_Clear(&cmd_text);

	upc_cmd("upscale_textures 2");
	CL_UpscaleShutdown(UPSCALE_END_QUIT);
	T_CONSOLE_HAS("upscale_textures: stopped by quit after 0 of 2;");
	T_EQ_INT(cmd_text.cursize, 0);
	upc_done();
}

/* a start the command refuses, with quit: the engine quits at once */
TEST(upscale_cmd_refused_quits)
{
	upc_game("upcrefq");
	unlink(va("%s/data/baseq2/pics/colormap.pcx", t_tmpdir()));
	SZ_Clear(&cmd_text);
	upc_cmd("upscale_textures 2 quit");
	T_CONSOLE_HAS("upscale_textures: no 8-bit palette in pics/colormap.pcx\n");
	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);
	T_EQ_INT(cmd_text.cursize, 5);
	T_EQ_MEM(cmd_text.data, "quit\n", 5);

	/* without quit, the refusal queues nothing */
	SZ_Clear(&cmd_text);
	upc_cmd("upscale_textures 2");
	T_CONSOLE_HAS("upscale_textures: no 8-bit palette in pics/colormap.pcx\n");
	T_EQ_INT(cmd_text.cursize, 0);
	upc_done();
}

/* the line refused with text: what it queued is quit, once, or nothing */
static void
upc_refused(char *line, const char *text, int quits)
{
	SZ_Clear(&cmd_text);
	upc_cmd(line);
	T_CONSOLE_HAS(text);
	T_EQ_INT(cmd_text.cursize, quits ? 5 : 0);

	if (quits && (cmd_text.cursize == 5))
	{
		T_EQ_MEM(cmd_text.data, "quit\n", 5);
	}

	SZ_Clear(&cmd_text);
}

/* the other refusals quit as well: a git work tree, a demo (one begun
   during a run too, which the next step ends) and vt without its model */
TEST(upscale_cmd_each_other_refusal_quits)
{
	upc_two("upcotherq");
	t_write_file("upcotherq/.git", "", 0);
	upc_refused("upscale_textures 2 quit", "refusing to write: ", 1);
	unlink(va("%s/.git", FS_Gamedir()));

#if defined(__APPLE__) && TARGET_OS_OSX
	upc_vt.built = upc_vt.os = upc_vt.supported = 1;
	upc_vt.factor = upc_vt.config = 1;
	upc_vt.model = UPSCALE_VT_MODEL_DOWNLOAD;
	upc_refused("upscale_textures 2 vt quit", "; nothing written\n", 1);
	memset(&upc_vt, 0, sizeof(upc_vt));
#endif

	cl.attractloop = true;
	upc_refused("upscale_textures 2 quit", UPSCALE_SERVER_REFUSAL, 1);
	cl.attractloop = false;
	upc_cmd("upscale_textures 2");
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_RUNNING);
	cl.attractloop = true;
	upc_refused("upscale_textures 2 quit", UPSCALE_SERVER_REFUSAL, 1);
	cl.attractloop = false;
	upc_done();
}

/* refused while a run is under way (AR-13): no quit is queued, and the
   run goes on to its end with the quit it was itself started with */
TEST(upscale_cmd_refused_under_way_goes_on)
{
	upc_two("upcbusy");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	upc_refused("upscale_textures 2 quit", "upscale_textures: a run is under way (1 of 2); upscale_cancel ends it\n", 0);
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_RUNNING);
	upc_steps();
	T_CONSOLE_HAS("upscale_textures: 2 written");
	T_EQ_INT(cmd_text.cursize, 0);
	upc_done();

	upc_two("upcbusyq");
	upc_cmd("upscale_textures 2 quit");
	CL_UpscaleTick();
	upc_refused("upscale_textures 2 quit", "a run is under way (1 of 2)", 0);
	upc_refused("upscale_textures 2", "a run is under way (1 of 2)", 0);
	upc_steps();
	T_CONSOLE_HAS("upscale_textures: 2 written");
	T_EQ_INT(cmd_text.cursize, 5);
	SZ_Clear(&cmd_text);
	upc_done();
}

/* an error in the middle of a file (AR-14) ends the run and leaves no
   temporary file */
TEST(upscale_cmd_error_leaves_no_tmp)
{
	upc_two("upcerr");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	T_EQ_INT(upc_kind(UPC_OUT), 'f');
	upc_encode_error = 1;
	T_EXPECT_DROP(CL_UpscaleTick());
	upc_encode_error = 0;
	T_EQ_INT(upc_tmp_left(), 0);
	CL_UpscaleTick();
	T_EQ_INT(upscale_run.how, UPSCALE_END_ERROR);
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	T_EQ_INT(upc_tmp_left(), 0);
	upc_done();
}

/* a line the command cannot read prints the usage and does not quit */
TEST(upscale_cmd_usage_no_quit)
{
	upc_game("upcusageq");
	SZ_Clear(&cmd_text);
	upc_cmd("upscale_textures 3 quit");
	T_CONSOLE_HAS(UPSCALE_USAGE);
	upc_cmd("upscale_textures 2 quit force");
	T_CONSOLE_HAS(UPSCALE_USAGE);
	T_EQ_INT(cmd_text.cursize, 0);
	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);
	upc_done();
}

/* a server's line (TASK284): the player-only registry refuses it before
   the command reads it, so the refusal prints, the menu's last result
   stays as it was and no run starts (quit is queued only when a run ends,
   so no run is what shows it is never queued) */
TEST(upscale_cmd_server_line_refused)
{
	int last;

	upc_game("upcserver");

	if (Cmd_Exists("upscale_textures"))
	{
		Cmd_RemoveCommand("upscale_textures");
	}

	Cmd_AddPlayerCommand("upscale_textures", CL_UpscaleTextures_f,
		UPSCALE_SERVER_REFUSAL);
	last = CL_UpscaleLast(NULL, 0);
	SZ_Clear(&cmd_text);
	t_console_reset();
	Cbuf_AddServerText("upscale_textures 2 quit\n");
	Cbuf_Execute();
	T_CONSOLE_HAS(UPSCALE_SERVER_REFUSAL);
	T_EQ_INT(CL_UpscaleLast(NULL, 0), last);
	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);
	Cmd_RemoveCommand("upscale_textures");
	SZ_Clear(&cmd_text);
	upc_done();
}

/* upscale_cancel is player-only too (FIX409): a server's or a demo's line
   leaves a run the player started under way */
TEST(upscale_cmd_cancel_server_line_refused)
{
	upc_two("upccsrv");
	if (Cmd_Exists("upscale_cancel"))
	{
		Cmd_RemoveCommand("upscale_cancel");
	}

	Cmd_AddPlayerCommand("upscale_cancel", CL_UpscaleCancel_f,
		UPSCALE_CANCEL_SERVER_REFUSAL);
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_RUNNING);
	SZ_Clear(&cmd_text);
	t_console_reset();
	Cbuf_AddServerText("upscale_cancel\n");
	Cbuf_Execute();
	T_CONSOLE_HAS(UPSCALE_CANCEL_SERVER_REFUSAL);
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_RUNNING);

	/* the player's own line still cancels */
	t_console_reset();
	Cmd_ExecuteString("upscale_cancel");
	T_EQ_INT(upscale_run.state, UPSCALE_RUN_ENDED);
	T_CONSOLE_HAS("upscale_textures: cancelled after 1 of 2;");
	Cmd_RemoveCommand("upscale_cancel");
	SZ_Clear(&cmd_text);
	upc_done();
}

/* ---- the menu's view of a run (TASK331 slice B) ---- */

/* five sources, a to e, one file a frame */
static void
upc_five(const char *dir)
{
	byte wal[sizeof(miptex_t) + 4] = {0};
	miptex_t mt;
	const char *c;

	upc_game(dir);
	memset(&mt, 0, sizeof(mt));
	mt.width = LittleLong(2);
	mt.height = LittleLong(2);
	mt.offsets[0] = LittleLong((int)sizeof(mt));
	memcpy(wal, &mt, sizeof(mt));

	for (c = "bcde"; *c; c++)
	{
		t_write_file(va("data/baseq2/textures/fix257/sub/%c.wal", *c), wal,
			sizeof(wal));
	}

	upscale_step_ms = 0;
}

/* cancelled after two frames of five: two kept, no temporary file, and
   the same command again writes the other three and skips the two */
TEST(upscale_cmd_cancel_five_resume)
{
	upc_five("upcfive");
	upc_cmd("upscale_textures 2");
	CL_UpscaleTick();
	CL_UpscaleTick();
	CL_UpscaleCancel_f();
	T_EQ_INT(upscale_run.how, UPSCALE_END_CANCELLED);
	T_EQ_INT(upscale_run.n.written, 2);
	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);
	T_EQ_INT(upc_kind("textures/fix257/sub/a.png"), 'f');
	T_EQ_INT(upc_kind("textures/fix257/sub/b.png"), 'f');
	T_EQ_INT(upc_kind("textures/fix257/sub/c.png"), '-');
	T_EQ_INT(upc_tmp_left(), 0);

	upc_cmd("upscale_textures 2");
	upc_steps();
	T_EQ_INT(upscale_run.how, UPSCALE_END_DONE);
	T_EQ_INT(upscale_run.n.written, 3);
	T_EQ_INT(upscale_run.n.skipped, 2);
	T_EQ_INT(upc_kind("textures/fix257/sub/e.png"), 'f');
	T_EQ_INT(upc_tmp_left(), 0);
	upc_done();
}

/* the menu's page reads what the last line came to: a refusal, or the
   run's end text once it ended */
TEST(upscale_cmd_last_text)
{
	char text[MAX_OSPATH + 1024];
	int t0;

	upc_game("upclast");
	unlink(va("%s/data/baseq2/pics/colormap.pcx", t_tmpdir()));
	t0 = CL_UpscaleLast(NULL, 0);
	upc_cmd("upscale_textures 2");
	T_EQ_INT(CL_UpscaleLast(text, sizeof(text)), t0 + 1);
	T_EQ_STR(text, "upscale_textures: no 8-bit palette in pics/colormap.pcx\n");
	upc_done();

	upc_two("upclast2");
	upc_cmd("upscale_textures 2");
	T_EQ_INT(CL_UpscaleLast(text, sizeof(text)), t0 + 2);
	T_EQ_STR(text, "");
	CL_UpscaleTick();
	CL_UpscaleCancel_f();
	T_EQ_INT(CL_UpscaleLast(text, sizeof(text)), t0 + 2);
	T_CHECK(strstr(text, "upscale_textures: cancelled after 1 of 2;") == text);
	T_CHECK(strstr(text, "upscale_textures: 1 written, 0 skipped") != NULL);
	T_CHECK(strstr(text, "\n" UPSCALE_SAY_SHOW) != NULL);

	/* a second line during a run: its refusal is what it came to */
	upc_cmd("upscale_textures 2");
	upc_cmd("upscale_textures 2");
	T_EQ_INT(CL_UpscaleLast(text, sizeof(text)), t0 + 4);
	T_EQ_STR(text, "upscale_textures: a run is under way (0 of 2); upscale_cancel ends it\n");
	upc_done();
}

/* FIX390: the menu's page follows the menu's own line: a refused line
   from the console after its run ended leaves the page's end text */
TEST(upscale_cmd_menu_token)
{
	char text[MAX_OSPATH + 1024], end[MAX_OSPATH + 1024];

	upc_two("upcmenu");
	CL_UpscaleFromMenu();
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 0);
	upc_cmd("upscale_textures 2");
	T_CHECK(CL_UpscaleRunning());
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 0);
	upc_steps();
	T_CHECK(!CL_UpscaleRunning());
	T_EQ_INT(CL_UpscaleMenuLast(end, sizeof(end)), 1);
	T_CHECK(strstr(end, "upscale_textures: 2 written, 0 skipped") == end);
	CL_UpscaleLast(text, sizeof(text));
	T_EQ_STR(text, end);

	/* the console's refused line: the console's text changes, the page's not */
	upc_cmd("upscale_textures 3");
	T_CONSOLE_HAS(UPSCALE_USAGE);
	CL_UpscaleLast(text, sizeof(text));
	T_EQ_STR(text, UPSCALE_USAGE);
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 1);
	T_EQ_STR(text, end);

	/* the menu's own line refused: the page shows that refusal */
	CL_UpscaleFromMenu();
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 0);
	upc_cmd("upscale_textures 3");
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 1);
	T_EQ_STR(text, UPSCALE_USAGE);
	upc_done();
}

/* a server's line queued ahead of the menu's neither takes nor clears the
   mark: the player-only registry (TASK284) refuses it before the command
   runs. The server line is a usage error, so one that did run would end at
   once and show as the menu's end */
TEST(upscale_cmd_menu_server_line)
{
	char text[MAX_OSPATH + 1024];

	upc_two("upcsrv");

	if (Cmd_Exists("upscale_textures"))
	{
		Cmd_RemoveCommand("upscale_textures");
	}

	Cmd_AddPlayerCommand("upscale_textures", CL_UpscaleTextures_f,
		UPSCALE_SERVER_REFUSAL);
	CL_UpscaleFromMenu();
	Cbuf_AddServerText("upscale_textures 9\n");	/* CL_ReadPackets */
	Cbuf_AddText("upscale_textures 2\n");		/* the menu's Start */
	Cbuf_Execute();
	T_CHECK(CL_UpscaleRunning());
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 0);
	upc_steps();
	T_EQ_INT(CL_UpscaleMenuLast(text, sizeof(text)), 1);
	T_CHECK(strstr(text, "upscale_textures: 2 written") == text);
	Cmd_RemoveCommand("upscale_textures");
	upc_done();
}

/* a write directory over 1000 bytes: the git-tree refusal keeps its end */
TEST(upscale_cmd_long_gamedir_refusal_whole)
{
	const char *end = "is inside a git work tree, or its real path is unknown\n";
	char text[MAX_OSPATH + 1024];
	size_t len;
	int i;

	upc_game("upclonggame");
	snprintf(fs_gamedir, MAX_OSPATH, "%s/upclonggame", t_tmpdir());

	/* twelve directories of 99 letters each, none of them made */
	for (i = 0; i < 12; i++)
	{
		Q_strlcat(fs_gamedir, "/", sizeof(fs_gamedir));
		len = strlen(fs_gamedir);
		memset(fs_gamedir + len, 'a' + i, 99);
		fs_gamedir[len + 99] = '\0';
	}

	T_CHECK(strlen(FS_Gamedir()) > 1000);
	upc_cmd("upscale_textures 2");
	CL_UpscaleLast(text, sizeof(text));
	len = strlen(text);
	T_CHECK(len > strlen(end));
	T_CHECK(strstr(text, "upscale_textures: refusing to write: ") == text);
	T_CHECK(strstr(text, FS_Gamedir()) != NULL);
	T_EQ_STR(text + len - strlen(end), end);
	upc_done();
}

/* a later step fails: the directories the run made go, others stay */
TEST(upscale_cmd_failure_leaves_no_dirs)
{
	upc_game("upcundo");
	T_EQ_INT(mkdir(va("%s/textures", FS_Gamedir()), 0755), 0);
	upc_encode_fails = 1;
	upc_run();
	T_EQ_INT(upc_kind("textures"), 'd');
	T_EQ_INT(upc_kind("textures/fix257"), '-');
	upc_done();
}

/* two files that cannot be written: the page keeps the end text and the
   first one's reason line, as the console got it; the second is counted */
TEST(upscale_cmd_last_first_failure)
{
	char text[MAX_OSPATH + 1024], first[MAX_OSPATH + 128];
	char second[MAX_OSPATH + 128], dir[MAX_OSPATH];

	upc_two("upcfirst");
	snprintf(dir, sizeof(dir), "%s/textures/fix257/sub", FS_Gamedir());
	T_EQ_INT(mkdir(va("%s/textures", FS_Gamedir()), 0755), 0);
	T_EQ_INT(mkdir(va("%s/textures/fix257", FS_Gamedir()), 0755), 0);
	T_EQ_INT(mkdir(dir, 0555), 0);

	/* a user no mode bit stops (root): nothing to show */
	if (access(dir, W_OK) != 0)
	{
		snprintf(first, sizeof(first), "upscale_textures: %s/" UPC_OUT ": "
			UPSCALE_SAY_WRITE "\n", FS_Gamedir());
		snprintf(second, sizeof(second), "upscale_textures: %s/" UPC_OUT2
			": " UPSCALE_SAY_WRITE "\n", FS_Gamedir());
		upc_run();
		T_CONSOLE_HAS(first);
		T_CONSOLE_HAS(second);
		CL_UpscaleLast(text, sizeof(text));
		T_CHECK(strstr(text, "upscale_textures: 0 written, 0 skipped, 0 refused, 2 failed, ") == text);
		T_CHECK(strstr(text, first) != NULL);
		T_CHECK(strstr(text, second) == NULL);
	}

	T_EQ_INT(chmod(dir, 0755), 0);
	upc_done();
}

#if TARGET_OS_OSX
/* metalfx unsupported (its stub): the fallback line is kept with the end text */
TEST(upscale_cmd_last_fallback)
{
	const char *line = "upscale_textures: metalfx is unsupported here (stub); using scale2x\n";
	char text[MAX_OSPATH + 1024];

	upc_game("upcfallback");
	upc_cmd("upscale_textures 2 metalfx");
	upc_steps();
	T_CONSOLE_HAS(line);
	CL_UpscaleLast(text, sizeof(text));
	T_CHECK(strstr(text, "upscale_textures: 1 written, 0 skipped, 0 refused, 0 failed, ") == text);
	T_CHECK(strstr(text, line) != NULL);
	upc_done();
}
#endif
#endif

/* b rounded up to whole blocks of the game directory's disk, as the plan
   counts a file (4096 when statvfs cannot tell) */
static unsigned long long
upc_blocks(unsigned long long b)
{
	unsigned long long block = 4096;
	struct statvfs fs;

	if ((statvfs(FS_Gamedir(), &fs) == 0) && (fs.f_frsize > 0))
	{
		block = fs.f_frsize;
	}

	return (b + block - 1) / block * block;
}

/* the confirm page's facts: the sources a run would write, the most they
   need (from each 2 by 2 header: 4 bytes a texel and one a row at the
   factor, 1/256 more, 1024 a file, in whole blocks) and the free space */
TEST(upscale_cmd_plan)
{
	const unsigned long long at2 = 4 * (4 * 4 + 1) + 0 + 1024;
	const unsigned long long at4 = 8 * (4 * 8 + 1) + 1 + 1024;
	upscale_plan_t plan;

	upc_two("upcplan");
	CL_UpscalePlan(2, 0, &plan);
	T_EQ_INT(plan.files, 2);
	T_EQ_INT(plan.bytes, 2 * upc_blocks(at2));
	T_EQ_INT(plan.freeknown, 1);
	T_CHECK(plan.freebytes > 0);

	/* a.png is there: without force it is not counted, with force it is */
	t_write_file("upcplan/" UPC_OUT, "png!", 4);
	CL_UpscalePlan(2, 0, &plan);
	T_EQ_INT(plan.files, 1);
	T_EQ_INT(plan.bytes, upc_blocks(at2));
	CL_UpscalePlan(4, 1, &plan);
	T_EQ_INT(plan.files, 2);
	T_EQ_INT(plan.bytes, 2 * upc_blocks(at4));

	/* nothing was written, and no run was started */
	T_EQ_INT(upc_kind(UPC_OUT2), '-');
	T_CHECK(upscale_run.state != UPSCALE_RUN_RUNNING);

	/* a game directory statvfs cannot find: free space not known */
	snprintf(fs_gamedir, MAX_OSPATH, "%s/upcplan-none", t_tmpdir());
	CL_UpscalePlan(2, 0, &plan);
	T_EQ_INT(plan.freeknown, 0);
	T_EQ_INT(plan.files, 2);
	T_EQ_INT(plan.bytes, 2 * ((at2 + 4095) / 4096 * 4096));
	upc_done();
}

#ifdef __APPLE__
/* ---- the plan against a run of the same tree (FIX391) ---- */

/* textures/fix257/sub/<c>.wal, w by h with its three mip levels, of
   indices that vary from texel to texel (no 255: no flood fill) */
static void
upc_wal(int c, int w, int h)
{
	size_t size = sizeof(miptex_t), i;
	miptex_t mt;
	byte *wal;
	int m;

	memset(&mt, 0, sizeof(mt));
	mt.width = LittleLong(w);
	mt.height = LittleLong(h);

	for (m = 0; m < 4; m++)
	{
		mt.offsets[m] = LittleLong((int)size);
		size += (size_t)(w >> m) * (h >> m);
	}

	wal = calloc(1, size);
	T_REQUIRE(wal != NULL);
	memcpy(wal, &mt, sizeof(mt));

	for (i = sizeof(mt); i < size; i++)
	{
		wal[i] = (byte)((i * 151 + (i >> 3) * 37 + c) % 255);
	}

	t_write_file(va("data/baseq2/textures/fix257/sub/%c.wal", c), wal, size);
	free(wal);
}

/* the size of the file name in the game directory, 0 when there is none */
static unsigned long long
upc_size(const char *name)
{
	struct stat st;

	if (lstat(va("%s/%s", FS_Gamedir(), name), &st) != 0)
	{
		return 0;
	}

	return (unsigned long long)st.st_size;
}

/*
 * The plan of a new game directory, then a run with the same factor: a
 * 16 by 16 and a 32 by 8 source are written, and c.wal, whose header says
 * 2048 by 2, is refused. The plan counts the files the run wrote or
 * refused, and needs at least the bytes the run wrote.
 */
static void
upc_plan_then_run(const char *dir, int factor)
{
	unsigned long long written;
	upscale_plan_t plan;
	byte wal[sizeof(miptex_t) + 4] = {0};
	miptex_t mt;
	char line[64];

	upc_game(dir);
	upc_wal('a', 16, 16);
	upc_wal('b', 32, 8);
	memset(&mt, 0, sizeof(mt));
	mt.width = LittleLong(2048);
	mt.height = LittleLong(2);
	mt.offsets[0] = LittleLong((int)sizeof(mt));
	memcpy(wal, &mt, sizeof(mt));
	t_write_file("data/baseq2/textures/fix257/sub/c.wal", wal, sizeof(wal));
	upc_encode_stored = 1;

	CL_UpscalePlan(factor, 0, &plan);
	snprintf(line, sizeof(line), "upscale_textures %d", factor);
	upc_cmd(line);
	upc_steps();

	T_EQ_INT(upscale_run.how, UPSCALE_END_DONE);
	T_EQ_INT(upscale_run.n.written, 2);
	T_EQ_INT(upscale_run.n.refused, 1);
	T_EQ_INT(upscale_run.n.failed, 0);
	T_EQ_INT(upc_size("textures/fix257/sub/a.png"),
		upc_png_stored(16 * factor, 16 * factor));
	T_EQ_INT(upc_kind("textures/fix257/sub/c.png"), '-');
	written = upc_size("textures/fix257/sub/a.png") +
		upc_size("textures/fix257/sub/b.png");
	T_EQ_INT(written, upscale_run.n.bytes);

	T_EQ_INT(plan.files, upscale_run.n.written + upscale_run.n.refused);

	if (plan.bytes < written)
	{
		t_fail(__FILE__, __LINE__, "factor %d: the plan needs %llu bytes, the run wrote %llu",
			factor, plan.bytes, written);
	}

	upc_done();
}

TEST(upscale_cmd_plan_bounds_run)
{
	upc_plan_then_run("upcbound2", 2);
	upc_plan_then_run("upcbound4", 4);
}

/* the plan of the largest source at 4x: at least a stored PNG of 4096 by
   4096, in whole blocks; its 1/256 term is what covers the stored blocks
   and IDAT headers there */
TEST(upscale_cmd_plan_largest)
{
	upscale_plan_t plan;

	upc_game("upclarge");
	upc_wal('a', 1024, 1024);
	CL_UpscalePlan(4, 0, &plan);
	T_EQ_INT(plan.files, 1);

	if (plan.bytes < upc_blocks(upc_png_stored(4096, 4096)))
	{
		t_fail(__FILE__, __LINE__, "the plan needs %llu bytes, a stored PNG is %llu",
			plan.bytes, upc_blocks(upc_png_stored(4096, 4096)));
	}

	upc_done();
}

/*
 * The plan counts what a forced run refuses as the run does: x y.wal,
 * whose name the run refuses, and b.wal, whose output is a directory.
 * Both are counted as files, and neither adds bytes.
 */
TEST(upscale_cmd_plan_counts_refused)
{
	upscale_plan_t plan;

	upc_game("upcrefuse");
	upc_wal('b', 16, 16);
	t_write_file("data/baseq2/textures/fix257/sub/x y.wal", "", 0);
	T_EQ_INT(mkdir(va("%s/textures", FS_Gamedir()), 0755), 0);
	T_EQ_INT(mkdir(va("%s/textures/fix257", FS_Gamedir()), 0755), 0);
	T_EQ_INT(mkdir(va("%s/textures/fix257/sub", FS_Gamedir()), 0755), 0);
	T_EQ_INT(mkdir(va("%s/textures/fix257/sub/b.png", FS_Gamedir()), 0755), 0);
	upc_encode_stored = 1;

	CL_UpscalePlan(2, 1, &plan);
	upc_cmd("upscale_textures 2 force");
	upc_steps();

	T_EQ_INT(upscale_run.how, UPSCALE_END_DONE);
	T_EQ_INT(upscale_run.n.written, 1);
	T_EQ_INT(upscale_run.n.refused, 2);
	T_EQ_INT(upscale_run.n.failed, 0);
	T_EQ_INT(upc_kind("textures/fix257/sub/b.png"), 'd');
	T_EQ_INT(plan.files, upscale_run.n.written + upscale_run.n.refused);
	T_CHECK(plan.bytes >= upscale_run.n.bytes);

	upc_done();
}

/* ---- the skies, each there as a .tga and as a .pcx (FIX562) ---- */

/* the 24-bit file's colour, and the one the 256-colour file has by its index 1 */
static const byte sky_full[4] = { 10, 200, 30, 255 };
static const byte sky_index[4] = { 180, 20, 60, 255 };

/* what is wrong with a .tga: SKY_LARGE and those after it are larger than what is scaled */
enum { SKY_GOOD, SKY_CUT, SKY_KIND, SKY_LARGE, SKY_LARGE_CUT, SKY_LARGE_KIND, SKY_AREA };

typedef struct
{
	const char *name;
	int side;	/* of the picture, which is a square */
	int bad;	/* SKY_*, for a .tga */
} skyfile_t;

/* a 24-bit .tga of one colour, or a bad one, into out: its length */
static size_t
sky_tga(const skyfile_t *f, byte *out)
{
	/* one row more than the largest side, a pixel wide, is large enough to refuse */
	int w = (f->bad >= SKY_LARGE) ? 1 : f->side, h = (f->bad >= SKY_LARGE) ? UPSCALE_MAX_SIDE + 1 : f->side;
	size_t len = 18, i;

	/* one row more than the decoder takes, without its pixels */
	if (f->bad == SKY_AREA)
	{
		w = IMGDEC_MAX_SIDE;
		h = (int)(IMGDEC_MAX_AREA / IMGDEC_MAX_SIDE) + 1;
	}

	memset(out, 0, 18);
	out[2] = 2;	/* true colour, not run-length */
	out[12] = w & 255;
	out[13] = w >> 8;
	out[14] = h & 255;
	out[15] = h >> 8;
	out[16] = (f->bad == SKY_KIND) ? 15 : 24;

	/* the other kind that the decoder refuses: a colour map that is not 24-bit */
	if (f->bad == SKY_LARGE_KIND)
	{
		out[1] = out[2] = 1;
		out[7] = 32;
	}

	for (i = 0; (i < (size_t)w * h) && (f->bad != SKY_AREA); i++)
	{
		out[len++] = sky_full[2];
		out[len++] = sky_full[1];
		out[len++] = sky_full[0];
	}

	return ((f->bad == SKY_CUT) || (f->bad == SKY_LARGE_CUT)) ? 18 + (len - 18) / 2 : len;
}

/* a .pcx of index 1 alone, with the palette that makes it sky_index */
static size_t
sky_pcx(const skyfile_t *f, byte *out)
{
	size_t len = offsetof(pcx_t, data);
	pcx_t pcx;

	memset(&pcx, 0, sizeof(pcx));
	pcx.manufacturer = 10;
	pcx.version = 5;
	pcx.encoding = 1;
	pcx.bits_per_pixel = 8;
	pcx.xmax = LittleShort(f->side - 1);
	pcx.ymax = LittleShort(f->side - 1);
	pcx.color_planes = 1;
	pcx.bytes_per_line = LittleShort(f->side);
	memcpy(out, &pcx, len);
	memset(out + len, 1, (size_t)f->side * f->side);
	len += (size_t)f->side * f->side;
	out[len++] = 12;
	memset(out + len, 0, 768);
	memcpy(out + len + 3, sky_index, 3);

	return len + 768;
}

/*
 * A game directory name to write into, and a mod of the same name whose pak
 * holds the palette and the n files: the run finds these alone.
 */
static void
sky_game(const char *name, const skyfile_t *files, int n)
{
	static byte pak[1 << 16];
	char dir[MAX_QPATH];	/* name can be va's */
	const skyfile_t colormap = { "pics/colormap.pcx", 4, SKY_GOOD };
	size_t len = 12, table = sizeof(pak) - 64 * (n + 1);
	int i;

	Q_strlcpy(dir, name, sizeof(dir));
	upc_game(dir);
	unlink(va("%s/data/baseq2/textures/fix257/sub/a.wal", t_tmpdir()));
	memset(pak, 0, sizeof(pak));
	memcpy(pak, "PACK", 4);
	*(int *)(pak + 4) = LittleLong((int)table);
	*(int *)(pak + 8) = LittleLong(64 * (n + 1));

	for (i = 0; i <= n; i++)
	{
		const skyfile_t *f = (i < n) ? &files[i] : &colormap;
		byte *entry = pak + table + 64 * i;
		size_t size = !Q_stricmp(COM_FileExtension(f->name), "tga") ? sky_tga(f, pak + len) : sky_pcx(f, pak + len);

		Q_strlcpy((char *)entry, f->name, 56);
		*(int *)(entry + 56) = LittleLong((int)len);
		*(int *)(entry + 60) = LittleLong((int)size);
		len += size;
		T_REQUIRE(len <= table);
	}

	t_write_file(va("data/%s/pak0.pak", dir), pak, sizeof(pak));
	FS_BuildGameSpecificSearchPath(dir);
	snprintf(fs_gamedir, MAX_OSPATH, "%s/%s", t_tmpdir(), dir);
	memset(upc_seen, 0, sizeof(upc_seen));
	upc_seen_w = upc_seen_h = upc_seen_plain = 0;
}

/* line run to its end: the counts of its summary, which make up the total */
static void
sky_run(const char *line, int written, int skipped, int refused, int failed)
{
	char text[64];

	Q_strlcpy(text, line, sizeof(text));
	upc_cmd(text);
	upc_steps();
	T_EQ_INT(upscale_run.how, UPSCALE_END_DONE);
	T_CONSOLE_HAS(va("upscale_textures: %d written, %d skipped, %d refused, %d failed, ", written, skipped, refused, failed));
	T_EQ_INT(upscale_run.total, written + skipped + refused + failed);
}

/* the last PNG was side by side of the one colour want */
static void
sky_made(const byte *want, int side)
{
	T_EQ_INT(upc_seen_w, side);
	T_EQ_INT(upc_seen_h, side);
	T_EQ_INT(upc_seen_plain, 1);
	T_EQ_MEM(upc_seen, want, 4);
}

/* the full-colour file is what each backend scales, and the face is made once */
TEST(upscale_sky_from_tga)
{
	static const skyfile_t both[] = {
		{ "env/fix562_bk.pcx", 4, SKY_GOOD }, { "env/fix562_bk.tga", 8, SKY_GOOD }
	};
	static const char *const backends[] = { "scale2x", "metalfx", "vt" };
	int b, factor;

	for (b = 0; b < (int)ARRLEN(backends); b++)
	{
		for (factor = 2; factor <= 4; factor += 2)
		{
			sky_game(va("skytga%d%d", b, factor), both, 2);
#if TARGET_OS_OSX
			upc_scaler = 1;
			upc_scaled = upc_scaled_vt = 0;
			memset(&upc_vt, 1, sizeof(upc_vt));
			upc_vt.model = UPSCALE_VT_MODEL_READY;
#endif
			sky_run(va("upscale_textures %d %s", factor, backends[b]), 1, 0, 0, 0);
			sky_made(sky_full, 8 * factor);
			T_EQ_INT(upc_kind("env/fix562_bk.png"), 'f');
#if TARGET_OS_OSX
			T_EQ_INT(upc_scaled, b == 1);
			T_EQ_INT(upc_scaled_vt, b == 2);
			upc_scaler = 0;
			memset(&upc_vt, 0, sizeof(upc_vt));
#endif
			upc_done();
		}
	}
}

/* a face that is there in one of the two forms is made from that one */
TEST(upscale_sky_one_file)
{
	static const skyfile_t pcx = { "env/fix562_up.pcx", 4, SKY_GOOD };
	static const skyfile_t tga = { "env/fix562_up.tga", 4, SKY_GOOD };

	sky_game("skypcx", &pcx, 1);
	sky_run("upscale_textures 2", 1, 0, 0, 0);
	sky_made(sky_index, 8);
	upc_done();

	sky_game("skytga", &tga, 1);
	sky_run("upscale_textures 2", 1, 0, 0, 0);
	sky_made(sky_full, 8);
	upc_done();
}

/*
 * A .tga that is cut short, of a kind the decoder refuses or over its limit of
 * pixels is not drawn by the game either, which takes the .pcx: so does the run,
 * whatever size the header gives, and without a .pcx the face fails. One that
 * decodes and is larger than the limit is drawn: a copy of the .pcx would take
 * its place, so the face is refused. What the header tells is found before the
 * file is loaded, which the loader's line under developer shows.
 */
TEST(upscale_sky_bad_tga)
{
	static const int bad[] = { SKY_CUT, SKY_KIND, SKY_LARGE, SKY_LARGE_CUT, SKY_LARGE_KIND, SKY_AREA };
	const float saved_developer = developer->value;
	int i;

	developer->value = 1;

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		const skyfile_t files[] = {
			{ "env/fix562_ft.tga", 8, bad[i] }, { "env/fix562_ft.pcx", 4, SKY_GOOD }
		};
		const int large = (bad[i] == SKY_LARGE), cut = (bad[i] == SKY_CUT) || (bad[i] == SKY_LARGE_CUT);

		sky_game(va("skybad%d", i), files, 1);
		sky_run("upscale_textures 2", 0, 0, large, !large);
		T_EQ_INT(strstr(t_console(), "couldn't load data from env/fix562_ft.tga") != NULL, cut);
		T_EQ_INT(upc_seen_w, 0);
		T_EQ_INT(upc_kind("env"), '-');
		upc_done();

		sky_game(va("skybadpcx%d", i), files, 2);
		sky_run("upscale_textures 2", !large, 0, large, 0);

		if (large)
		{
			T_EQ_INT(upc_seen_w, 0);
			T_EQ_INT(upc_kind("env"), '-');
		}
		else
		{
			sky_made(sky_index, 8);
		}

		upc_done();
	}

	developer->value = saved_developer;
}

/*
 * Names that differ in their capital letters are one face, also where the
 * listing passes over the .tga, whose extension it looks for in small letters.
 * A name that leads out of env/ is refused.
 */
TEST(upscale_sky_names)
{
	static const char *const names[] = { "env/FIX562_Dn.tga", "ENV/FIX562_DN.TGA" };
	int i;

	for (i = 0; i < (int)ARRLEN(names); i++)
	{
		const skyfile_t files[] = {
			{ "env/fix562_dn.pcx", 4, SKY_GOOD }, { names[i], 8, SKY_GOOD },
			{ "env/../fix562_rt.tga", 8, SKY_GOOD }
		};

		sky_game(va("skynames%d", i), files, 3);
		sky_run("upscale_textures 2", 1, 0, 1, 0);
		sky_made(sky_full, 16);
		T_EQ_INT(upc_kind("fix562_rt.png"), '-');
		sky_run("upscale_textures 2", 0, 1, 1, 0);
		upc_done();
	}
}

/* the .tga is a loose file further down, the .pcx one of a pak; a directory with a refused name is counted once */
TEST(upscale_sky_loose_tga)
{
	static const skyfile_t pcx = { "env/sub/fix562_up.pcx", 4, SKY_GOOD };
	static const skyfile_t tga = { "", 8, SKY_GOOD };
	byte file[18 + 3 * 8 * 8];

	sky_game("skyloose", &pcx, 1);
	t_write_file("data/skyloose/env/sub/fix562_up.tga", file, sky_tga(&tga, file));
	t_write_file("data/skyloose/env/a name/.keep", "", 0);
	sky_run("upscale_textures 2", 1, 0, 0, 0);
	sky_made(sky_full, 16);
	T_CONSOLE_HAS("; 1 directory with a refused name not looked at\n");
	T_EQ_INT(upc_kind("env/sub/fix562_up.png"), 'f');
	upc_done();
}

/* the way the manual gives for a sky that an earlier version made: force, or the file deleted */
TEST(upscale_sky_made_before)
{
	static const skyfile_t both[] = {
		{ "env/fix562_lf.tga", 8, SKY_GOOD }, { "env/fix562_lf.pcx", 4, SKY_GOOD }
	};

	sky_game("skyold", both, 2);
	t_write_file("skyold/env/fix562_lf.png", "an earlier one", 14);
	sky_run("upscale_textures 2", 0, 1, 0, 0);
	T_EQ_INT(upc_size("env/fix562_lf.png"), 14);
	T_EQ_INT(upc_seen_w, 0);
	sky_run("upscale_textures 2 force", 1, 0, 0, 0);
	T_EQ_INT(upc_size("env/fix562_lf.png"), 4);
	sky_made(sky_full, 16);

	upc_seen_w = 0;
	unlink(va("%s/env/fix562_lf.png", FS_Gamedir()));
	sky_run("upscale_textures 2", 1, 0, 0, 0);
	sky_made(sky_full, 16);
	upc_done();
}

/*
 * The confirm page counts a face once, and has room for either file of it. A
 * .tga that its header alone rules out gives way to the .pcx there: too large,
 * which the run refuses only when it decodes, or refused by the decoder.
 */
TEST(upscale_sky_plan)
{
	static const int bad[] = { SKY_GOOD, SKY_CUT, SKY_KIND, SKY_LARGE, SKY_LARGE_CUT, SKY_LARGE_KIND, SKY_AREA };
	int i, big;

	for (i = 0; i < (int)ARRLEN(bad); i++)
	{
		/* the .pcx the larger one, then the .tga */
		for (big = 0; big <= 1; big++)
		{
			const skyfile_t files[] = {
				{ "env/fix562_rt.tga", big ? 64 : 8, bad[i] }, { "env/fix562_rt.pcx", big ? 8 : 64, SKY_GOOD }
			};
			const unsigned long long side = 4 * ((big && (bad[i] > SKY_CUT)) ? 8 : 64);
			const unsigned long long raw = side * (4 * side + 1);
			upscale_plan_t plan;

			sky_game(va("skyplan%d%d", i, big), files, 2);
			upc_encode_stored = 1;
			CL_UpscalePlan(4, 0, &plan);
			T_EQ_INT(plan.files, 1);
			sky_run("upscale_textures 4", bad[i] != SKY_LARGE, 0, bad[i] == SKY_LARGE, 0);
			T_CHECK(plan.bytes >= upscale_run.n.bytes);
			/* the scanlines, and what little the bound adds to them */
			T_CHECK((plan.bytes > raw) && (plan.bytes < raw + 32768));
			upc_done();
		}
	}
}

/* ---- the job seam (AR-08): this run and "optimize speed" (TASK374)
   together, in forked children, on the real CL_Frame and CL_Shutdown ---- */

static int jobs_ticks;   /* optimize.c's ticks: each reads its clock once */
static int jobs_pos;     /* the files the upscale run had done at the last */
static int jobs_error;   /* optimize.c's next tick raises an error */

static long long
jobs_clock(void)
{
	if (jobs_error)
	{
		jobs_error = 0;
		Com_Error(ERR_DROP, "stub: tick");
	}

	jobs_ticks++;
	jobs_pos = upscale_run.pos;

	return 1000000;
}

static void jobs_play(const char *demo) { (void)demo; }
static int jobs_exists(const char *demo) { (void)demo; return 1; }

/* at the console, both runs begun; the player keeps timedemo in config.cfg */
static void
jobs_start(void)
{
	stub_whole_client = 1;
	stub_client_cvars();
	Cvar_FullSet("dedicated", "0", CVAR_NOSET);
	Cvar_FullSet("timedemo", "0", CVAR_ARCHIVE);
	host_speeds = Cvar_Get("host_speeds", "0", 0);
	log_stats = Cvar_Get("log_stats", "0", 0);
	upc_two("upcjobs");
	cls.state = ca_disconnected;
	cls.disable_screen = Sys_Milliseconds();   /* since when: after two minutes the client would end it */
	cl_entities = NULL;   /* the stub's table, which CL_Shutdown would free */
	Q_strlcpy(vid_loaded_renderer, "metal", sizeof(vid_loaded_renderer));
	Optimize_SetHooks(jobs_play, jobs_exists);
	Optimize_SetClock(jobs_clock);
	/* what "optimize speed" asks of the device: these tests run alone too */
	Cvar_Get("r_rt_available", "1", 0);
	Cvar_Set("r_rt_available", "1");
	Cvar_Get("r_metalfx_modes", "15", 0);
	Cvar_Set("r_metalfx_modes", "15");
	Optimize_Init();
	Cmd_ExecuteString("optimize speed");
	upc_cmd("upscale_textures 2 force");
	T_CHECK(Optimize_Running() && CL_UpscaleRunning());
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
	jobs_ticks = 0;
}

/* fn in a child, which exits 0 and prints want */
static void
jobs_run(void (*fn)(void *), const char *want)
{
	char out[8192];
	int status = t_expect_exit(fn, NULL, out, sizeof(out));

	if ((status != 0) || !strstr(out, want))
	{
		t_fail(__FILE__, __LINE__, "exit %d, without \"%s\":\n%s", status, want, out);
	}

	upc_done();
}

static void
jobs_frame(int packet, int render, int ticks, int files)
{
	CL_Frame(0, 0, 0, packet, render);
	T_EQ_INT(jobs_ticks, ticks);
	T_EQ_INT(upscale_run.pos, files);
}

/* a frame ticks optimize.c once, drawn or not, then in a drawn one the
   upscale run once; an error in one's tick cuts that frame, not the other */
static void
jobs_frames_child(void *arg)
{
	(void)arg;
	jobs_start();
	jobs_frame(true, false, 1, 0);
	jobs_frame(false, true, 2, 1);
	T_EQ_INT(jobs_pos, 0);

	jobs_error = 1;
	T_EXPECT_DROP(CL_Frame(0, 0, 0, false, true));
	T_EQ_INT(upscale_run.pos, 1);

	/* the upscale run's step is reached again, and raises one itself */
	upc_encode_error = 1;
	T_EXPECT_DROP(CL_Frame(0, 0, 0, false, true));
	T_EQ_INT(jobs_ticks, 3);
	T_CHECK(CL_UpscaleRunning());

	jobs_frame(false, true, 4, 1);
	T_EQ_INT(upscale_run.how, UPSCALE_END_ERROR);
	T_EQ_INT(Optimize_Running(), 1);
}

TEST(jobs_frame_ticks_each_once)
{
	jobs_run(jobs_frames_child, "upscale_textures: stopped by an error after 1 of 2;");
}

/* a vid_restart, as VID_CheckChanges tells it, ends the upscale run alone */
static void
jobs_restart_child(void *arg)
{
	(void)arg;
	jobs_start();
	CL_JobsEnd(CL_JOBS_VID_RESTART);
	T_CHECK(!CL_UpscaleRunning());
	T_EQ_INT(upscale_run.how, UPSCALE_END_VID_RESTART);
	T_EQ_INT(Optimize_Running(), 1);
	T_EQ_STR(Cvar_VariableString("timedemo"), "1");
}

TEST(jobs_restart_ends_upscale_only)
{
	jobs_run(jobs_restart_child, "upscale_textures: stopped by vid_restart after 0 of 2;");
}

/* the game ends in the middle of both runs: each is ended before config.cfg
   is written, which has the player's own timedemo */
static void
jobs_quit_child(void *arg)
{
	char cfg[65536];
	size_t len = 0;
	FILE *f;

	(void)arg;
	jobs_start();
	CL_Shutdown();
	T_EQ_INT(upscale_run.how, UPSCALE_END_QUIT);
	T_EQ_INT(Optimize_Running(), 0);
	T_EQ_STR(Cvar_VariableString("r_rt_ab"), "");   /* no known look on the B side */
	f = fopen(va("%s/config.cfg", FS_Gamedir()), "r");
	T_CHECK(f != NULL);

	if (f)
	{
		len = fread(cfg, 1, sizeof(cfg) - 1, f);
		fclose(f);
	}

	cfg[len] = '\0';
	T_CHECK(strstr(cfg, "set timedemo \"0\"\n") != NULL);
	T_CHECK(strstr(cfg, "set timedemo \"1\"\n") == NULL);
}

TEST(jobs_quit_before_config)
{
	jobs_run(jobs_quit_child, "upscale_textures: stopped by quit after 0 of 2;");
}
#endif

/* ENAMETOOLONG: no source name is long enough for it (MAX_QPATH), and the
   entry step's lstat would stop it first, so the directory step alone */
TEST(upscale_cmd_long_name_fails)
{
	char path[MAX_OSPATH], longname[301];
	upscale_job_t job;

	upc_game("upclong");
	memset(&job, 0, sizeof(job));
	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	snprintf(path, sizeof(path), "%s/textures/%s/a.png", FS_Gamedir(), longname);
	T_EQ_INT(CL_UpscaleStepMakeDirs(&job, path), 0);
	T_EQ_INT(upc_kind("textures"), '-');
	upc_done();
}

/* as FS_CreatePath refused it: a ".." in the write directory itself,
   which FS_CreatePathChecked does not look at */
TEST(upscale_cmd_dotdot_refused)
{
	upc_game("upcdots");
	snprintf(fs_gamedir, MAX_OSPATH, "%s/upcdots/../upcdots", t_tmpdir());
	T_EQ_INT(upc_kind(".keep"), 'f');
	T_EQ_INT(upc_makedirs(), 0);
	T_EQ_INT(upc_kind("textures"), '-');
	upc_done();
}

/* ---- a server's download at a directory's name ---- */

/* the client asks for name and the server sends it whole */
static void
upc_download(char *name)
{
	static byte netbuf[MAX_MSGLEN], svbuf[64];

	memset(&cls, 0, sizeof(cls));
	SZ_Init(&cls.netchan.message, netbuf, sizeof(netbuf));
	cl_nodownload_list = Cvar_Get("cl_nodownload_list", "", 0);
	Cvar_Set("cl_nodownload_list", "");
	T_EQ_INT(CL_CheckOrDownloadFile(name), false);

	SZ_Init(&net_message, svbuf, sizeof(svbuf));
	MSG_WriteShort(&net_message, 7);
	MSG_WriteByte(&net_message, 100);
	SZ_Write(&net_message, "planted", 7);
	MSG_BeginReading(&net_message);
	CL_ParseDownload();
	memset(&cls, 0, sizeof(cls));
}

static int
upc_git_outside(void *ctx, const char *dir)
{
	(void)ctx;
	(void)dir;

	return UPSCALE_GIT_OUTSIDE;
}

TEST(upscale_cmd_download_at_dir_survived)
{
	char tex[] = "textures/fix257", mod[] = "models/fix257";
	static const char entry[] = "models/fix257/md5/a.png";
	byte pak[12 + 4 + 64] = "PACK";
	md5import_count_t n;
	char pakpath[MAX_OSPATH], why[256];

	upc_game("upcdl");

	/* the filter lets both names through, and the files land there */
	upc_download(tex);
	upc_download(mod);
	T_EQ_INT(upc_kind("textures/fix257"), 'f');
	T_EQ_INT(upc_kind("models/fix257"), 'f');

	/* both commands go on past them */
	upc_run();
#ifdef __APPLE__
	T_CONSOLE_HAS(UPC_OUT ": " UPSCALE_SAY_UNKNOWN);
#endif
	T_EQ_INT(upc_makedirs(), 0);

	pak[4] = 16;
	pak[8] = 64;
	memcpy(pak + 12, "png!", 4);
	memcpy(pak + 16, entry, sizeof(entry));
	pak[16 + 56] = 12;
	pak[16 + 60] = 4;
	t_write_file("upcdl_pak0.pak", pak, sizeof(pak));
	snprintf(pakpath, sizeof(pakpath), "%s/upcdl_pak0.pak", t_tmpdir());
	T_EQ_INT(CL_MD5ImportPak(pakpath, FS_Gamedir(), upc_git_outside, NULL,
		&n, why, sizeof(why)), 1);
	T_EQ_INT(n.failed, 1);
	T_EQ_INT(n.copied, 0);

	T_EQ_INT(upc_kind("textures/fix257"), 'f');
	T_EQ_INT(upc_kind("models/fix257"), 'f');
	upc_done();
}
