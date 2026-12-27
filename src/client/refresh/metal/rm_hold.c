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
 * The view behind an open menu (FIX533): when a scene is drawn for it.
 * The rules are in header/rm_hold.h; no Metal here.
 *
 * =======================================================================
 */

#include "header/rm_hold.h"

int
rm_hold_step(rm_hold_t *h, const rm_hold_in_t *in, int *reset)
{
	const int first = !h->on;

	*reset = 0;
	h->viewed = 1;
	h->shown = 0;

	if (!in->menu)
	{
		/* a skipped frame leaves the reset to the next one */
		if (in->drawing)
		{
			*reset = h->stale;
			h->stale = 0;
			h->live = 1;
		}

		h->on = h->owe = h->renew = h->kept = 0;
		return RM_HOLD_LIVE;
	}

	h->on = 1;

	if (first && h->live && !h->stale)
	{
		/* the view goes on from the last frame, so its histories do too */
		h->owe = 1;
	}
	else if (first || in->renew || (h->kept && !in->have && in->drawing))
	{
		/* asked for, or the kept picture is lost: another size or format, or the GPU did not draw it */
		h->owe = RM_HOLD_SETTLE;
		h->renew = 1;
	}

	if (!in->drawing)
	{
		h->shown = 1;   /* nothing is drawn, and the histories stay */
		return RM_HOLD_SHOW;
	}

	/* from the second frame on the picture is an old one, and so are the histories */
	h->stale |= !h->live;
	h->live = 0;

	if (!in->have || (h->owe && !in->busy && !in->wait))
	{
		h->owe -= h->owe > 0;
		h->kept = 0;
		*reset = h->renew;
		h->renew = 0;
		h->scenes++;
		return RM_HOLD_DRAW;
	}

	h->shown = 1;
	h->shows++;
	return RM_HOLD_SHOW;
}

void
rm_hold_drew(rm_hold_t *h, int kept, int several)
{
	h->kept = kept;

	if (!several)
	{
		h->owe = 0;
	}
}

int
rm_hold_frame_end(rm_hold_t *h)
{
	const int none = !h->viewed;

	if (none)
	{
		h->on = h->live = h->owe = h->renew = h->kept = h->stale = 0;
	}

	h->viewed = 0;
	h->shown = 0;
	return none;
}
