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
 * The cache of skinned MD5 frames. See header/rm_md5cache.h.
 *
 * =======================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rm_md5cache.h"

static void
rm_md5c_free(rm_md5_cache_t *c, rm_md5c_slot_t *s)
{
	free(s->data);
	c->bytes -= s->bytes;
	memset(s, 0, sizeof(*s));
}

void
rm_md5c_view(rm_md5_cache_t *c)
{
	c->view++;
	c->work = 0;
}

rm_md5c_t
rm_md5c_get(rm_md5_cache_t *c, const void *model, int frame, size_t bytes, unsigned long work, float **data)
{
	rm_md5c_slot_t *s = NULL;
	size_t held = 0;
	int i;

	*data = NULL;

	if (!model || !bytes)
	{
		return RM_MD5C_FULL;
	}

	for (i = 0; i < RM_MD5C_SLOTS; i++)
	{
		rm_md5c_slot_t *p = &c->slot[i];

		if ((p->model == model) && (p->frame == frame))
		{
			p->view = c->view;
			*data = p->data;
			c->reused++;
			return RM_MD5C_HIT;
		}

		if (!p->model || (p->view != c->view))
		{
			s = p;
		}
		else
		{
			held += p->bytes;
		}
	}

	/* decided before anything goes: a refusal evicts no frame */
	if (!s || (bytes > RM_MD5C_BYTES) || (held > RM_MD5C_BYTES - bytes) || (c->work > RM_MD5C_WORK) ||
		(work > RM_MD5C_WORK - c->work))
	{
		c->refused++;
		return RM_MD5C_FULL;
	}

	/* the frames of the oldest views go until a slot and the bytes are free; none of this view's, by the test above */
	for (;;)
	{
		rm_md5c_slot_t *old = NULL;

		s = NULL;

		for (i = 0; i < RM_MD5C_SLOTS; i++)
		{
			rm_md5c_slot_t *p = &c->slot[i];

			if (!p->model)
			{
				s = s ? s : p;
			}
			else if ((p->view != c->view) && (!old || (p->view < old->view)))
			{
				old = p;
			}
		}

		if ((s && (c->bytes <= RM_MD5C_BYTES - bytes)) || !old)
		{
			break;
		}

		rm_md5c_free(c, old);
		c->evicted++;
	}

	if (!s || !(s->data = malloc(bytes)))
	{
		c->refused++;
		return RM_MD5C_FULL;
	}

	s->model = model;
	s->frame = frame;
	s->view = c->view;
	s->bytes = bytes;
	c->bytes += bytes;
	c->work += work;
	c->skinned++;
	c->peak = (c->bytes > c->peak) ? c->bytes : c->peak;
	c->busiest = (c->work > c->busiest) ? c->work : c->busiest;
	*data = s->data;
	return RM_MD5C_MISS;
}

void
rm_md5c_forget(rm_md5_cache_t *c, const float *data)
{
	int i;

	for (i = 0; data && (i < RM_MD5C_SLOTS); i++)
	{
		if (c->slot[i].data == data)
		{
			rm_md5c_free(c, &c->slot[i]);
			return;
		}
	}
}

void
rm_md5c_drop(rm_md5_cache_t *c, const void *model)
{
	int i;

	for (i = 0; model && (i < RM_MD5C_SLOTS); i++)
	{
		if (c->slot[i].model == model)
		{
			rm_md5c_free(c, &c->slot[i]);
		}
	}
}

int
rm_md5c_format(rm_md5_cache_t *c, unsigned long traced, unsigned long traced_md2, unsigned long noroom, char *buf,
		size_t len)
{
	int n = 0;

	if (c->skinned || c->reused || c->refused || noroom)
	{
		n = snprintf(buf, len, "ref_metal: metal_stats: md5: %lu frames skinned, %lu reused, %lu evicted, %lu refused; "
				"busiest view %lu of %lu units of skinning, at most %zu of %zu bytes; "
				"ray-traced scene: %lu from the MD5, %lu refused and from the MD2; "
				"%lu entities drawn from the MD2 for want of room in the frame ring", c->skinned, c->reused, c->evicted,
				c->refused, c->busiest, RM_MD5C_WORK, c->peak, RM_MD5C_BYTES, traced, traced_md2, noroom);
	}

	c->skinned = c->reused = c->evicted = c->refused = c->busiest = 0;
	c->peak = c->bytes;

	if ((n <= 0) || ((size_t)n >= len))
	{
		if (len)
		{
			buf[0] = '\0';
		}

		return 0;
	}

	return 1;
}
