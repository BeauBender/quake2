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
 * The upscale_textures run across frames (TASK331): its states, the
 * step each drawn frame takes (about UPSCALE_STEP_MS, one file at
 * least), the end of a run and how it ended, the world check and the
 * progress and end text. Everything a run does goes through its calls
 * (one file, the end of the backend, the clock), so the unit tests run
 * it with a stand-in; cl_upscale_cmd.c has the real ones. A run stops
 * only between files, and a file is written whole or not at all
 * (CL_UpscaleWriteFile), so a run that ends early leaves no half file
 * and the next one skips what it finished.
 *
 * =======================================================================
 */

#include "header/client.h"
#include "header/upscale.h"

int
CL_UpscaleRunStart(upscale_run_t *run, const upscale_run_calls_t *calls,
		int total, const upscale_count_t *n, int factor,
		upscale_backend_t backend, int force, const upscale_world_t *world)
{
	if (run->state == UPSCALE_RUN_RUNNING)
	{
		return 0;
	}

	memset(run, 0, sizeof(*run));
	run->calls = *calls;
	run->total = (total > 0) ? total : 0;
	run->n = *n;
	run->factor = factor;
	run->backend = backend;
	run->force = force;
	run->world = *world;
	run->started = calls->clock(calls->ctx);
	run->state = UPSCALE_RUN_RUNNING;

	return 1;
}

void
CL_UpscaleRunEnd(upscale_run_t *run, upscale_end_t how)
{
	if (run->state != UPSCALE_RUN_RUNNING)
	{
		return;
	}

	/* set first: the end call reads them, and a second end is nothing */
	run->state = UPSCALE_RUN_ENDED;
	run->how = how;
	run->calls.end(run->calls.ctx);
}

int
CL_UpscaleRunWorld(const upscale_world_t *was, const upscale_world_t *now,
		upscale_end_t *how)
{
	if (strcmp(was->gamedir, now->gamedir) != 0)
	{
		*how = UPSCALE_END_GAMEDIR;
	}
	else if (was->demo != now->demo)
	{
		*how = UPSCALE_END_DEMO;
	}
	else if ((now->state >= ca_connected) && !now->local)
	{
		*how = UPSCALE_END_CONNECTED;
	}
	else if ((was->state != now->state) || (was->local != now->local) ||
		(was->server != now->server) || (was->serverdata != now->serverdata))
	{
		*how = UPSCALE_END_MAP;
	}
	else
	{
		return 0;
	}

	return 1;
}

void
CL_UpscaleRunStep(upscale_run_t *run, const upscale_world_t *now, int budget)
{
	upscale_end_t how;
	int t0, done = 0;

	if (run->state != UPSCALE_RUN_RUNNING)
	{
		return;
	}

	/* a Com_Error longjmp out of a file: that file is not tried again */
	if (run->stepping)
	{
		CL_UpscaleRunEnd(run, UPSCALE_END_ERROR);
		return;
	}

	if (CL_UpscaleRunWorld(&run->world, now, &how))
	{
		CL_UpscaleRunEnd(run, how);
		return;
	}

	t0 = run->calls.clock(run->calls.ctx);

	/* a file ends the run when it cancels it: it was the last one */
	while (run->state == UPSCALE_RUN_RUNNING)
	{
		size_t bytes = 0;

		if (run->pos >= run->total)
		{
			CL_UpscaleRunEnd(run, UPSCALE_END_DONE);
			break;
		}

		if (done && (run->calls.clock(run->calls.ctx) - t0 >= budget))
		{
			break;
		}

		run->stepping = 1;
		CL_UpscaleCount(&run->n, run->calls.one(run->calls.ctx, run->pos,
			&bytes), bytes);
		run->stepping = 0;
		run->pos++;
		done = 1;
	}
}

void
CL_UpscaleRunProgress(const upscale_run_t *run, int now, char *out,
		size_t size)
{
	char left[64];
	const upscale_count_t *n = &run->n;
	/* a file that was there takes next to no time: it says nothing about
	   the ones to make */
	const int timed = run->pos - n->skipped;

	if (run->state != UPSCALE_RUN_RUNNING)
	{
		Q_strlcpy(out, "", size);
		return;
	}

	if (timed > 0)
	{
		/* the time so far per file not skipped, times the files still to do */
		long long ms = (long long)(now - run->started) *
			(run->total - run->pos) / timed;
		long long s = (ms + 999) / 1000;

		if (s < 60)
		{
			snprintf(left, sizeof(left), "about %llds left", s);
		}
		else
		{
			snprintf(left, sizeof(left), "about %lld min left", (s + 59) / 60);
		}
	}
	else
	{
		Q_strlcpy(left, "time left not known yet", sizeof(left));
	}

	snprintf(out, size, "upscaling textures: %d of %d (%d%%)\n"
		"%d written, %d skipped, %d refused, %d failed\n"
		"%dx with %s, %s; upscale_cancel stops it\n",
		run->pos, run->total,
		run->total ? (int)((long long)run->pos * 100 / run->total) : 100,
		n->written, n->skipped, n->refused, n->failed, run->factor,
		CL_UpscaleBackendName(run->backend), left);
}

void
CL_UpscaleRunEndText(const upscale_run_t *run, char *out, size_t size)
{
	static const char *why[] = {
		"done",
		"cancelled",
		"stopped: the map or the server changed",
		"stopped by vid_restart",
		"stopped by quit",
		"stopped: connected to a server",
		"stopped: a demo plays",
		"stopped: the game directory changed",
		"stopped by an error"
	};
	char summary[MAX_OSPATH + 512];
	size_t len;

	CL_UpscaleSummary(&run->n, run->factor, run->backend, run->world.gamedir,
		summary, sizeof(summary));

	if (run->how == UPSCALE_END_DONE)
	{
		Q_strlcpy(out, summary, size);
		return;
	}

	snprintf(out, size, "upscale_textures: %s after %d of %d; ",
		((unsigned)run->how < sizeof(why) / sizeof(why[0])) ?
		why[run->how] : "stopped", run->pos, run->total);
	len = strlen(out);

	/* force rewrote what it reached: the rest still holds the old copies */
	if (run->force)
	{
		snprintf(out + len, size - len, "the files it did not reach keep "
			"their earlier copies, and upscale_textures %d %s force writes "
			"them all again\n", run->factor,
			CL_UpscaleBackendName(run->backend));
	}
	else
	{
		Q_strlcpy(out + len, "the command without force goes on from there\n",
			size - len);
	}

	len = strlen(out);
	Q_strlcpy(out + len, summary, size - len);
}
