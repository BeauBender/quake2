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
 * The Metal back end of the ripples of light under water (r_rt_caustics,
 * TASK440; header/rm_caustic.h): the pipeline of rm_rtcaustic.metal, the
 * map's water by triangle and the light with the ripples in it, at the
 * size and format of the light it is given. All of it is made at the first
 * view with the setting on and water in it. Every object is counted in the
 * ledger as RM_OBJ_RT.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>

#include <stdio.h>
#include <string.h>

#include "header/rm_gbuf.h"
#include "header/rm_rt.h"
#include "header/rm_rtdir.h"
#include "header/rm_caustic.h"
#include "header/rmb_internal.h"

#if !__has_feature(objc_arc)
#error "rmb_rtcaustic.m is written for ARC: compile it with -fobjc-arc"
#endif

/* rmb_device.m */
extern id<MTLDevice> rmb_device;
extern rm_ledger_t rmb_ledger;

_Static_assert(sizeof(mtl_ctc_view_t) == 32, "the view is rm_rtcaustic.metal's 32 bytes");

static id<MTLComputePipelineState> ctc_pipe;
static int refused;
static id<MTLBuffer> water;                 /* mtl_ctc_word for each triangle of the map */
static unsigned nwater;
static id<MTLTexture> t_out;
static mtl_ctc_view_t view;
static int view_set;

/* Sets a strong slot to obj (nil releases it), counting both in the ledger as RM_OBJ_RT. */
#define RMB_CAUSTIC_SET(slot, obj) \
	do \
	{ \
		if (slot) \
		{ \
			rm_ledger_destroy(&rmb_ledger, RM_OBJ_RT); \
		} \
		(slot) = (obj); \
		if (slot) \
		{ \
			rm_ledger_create(&rmb_ledger, RM_OBJ_RT); \
		} \
	} while (0)

/* The frames still in flight keep what they use: a command buffer retains its resources. */
void
rmb_caustic_close(void)
{
	@autoreleasepool
	{
		RMB_CAUSTIC_SET(ctc_pipe, nil);
		RMB_CAUSTIC_SET(water, nil);
		RMB_CAUSTIC_SET(t_out, nil);
	}

	refused = view_set = 0;
	nwater = 0;
}

int
rmb_caustic_set_water(const unsigned *words, unsigned long n)
{
	nwater = 0;

	@autoreleasepool
	{
		/* a new buffer a map: a frame in flight keeps the old one */
		RMB_CAUSTIC_SET(water, (words && n && (n <= 0xffffffffUL / sizeof(uint32_t)) && rmb_device) ?
				[rmb_device newBufferWithBytes:words length:n * sizeof(uint32_t) options:MTLResourceStorageModeShared] : nil);
	}

	nwater = water ? (unsigned)n : 0;
	return water != nil;
}

void
rmb_caustic_set_view(const mtl_ctc_view_t *v)
{
	view_set = (v != NULL);

	if (v)
	{
		view = *v;
	}
}

/* the pipeline and the light's texture, like light; 0 when one cannot be made, said once */
static int
rmb_caustic_open(id<MTLTexture> light)
{
	if (refused)
	{
		return 0;
	}

	if (!ctc_pipe)
	{
		NSError *e = nil;
		id<MTLFunction> f = rmb_library() ? [rmb_library() newFunctionWithName:@"rm_caustic_light"] : nil;

		RMB_CAUSTIC_SET(ctc_pipe, f ? [rmb_device newComputePipelineStateWithFunction:f error:&e] : nil);

		if (!ctc_pipe)
		{
			refused = 1;
			fprintf(stderr, "ref_metal: r_rt_caustics is off: %s\n", e ? e.localizedDescription.UTF8String : "the function is missing");
			return 0;
		}
	}

	if (!t_out || (t_out.width != light.width) || (t_out.height != light.height) || (t_out.pixelFormat != light.pixelFormat))
	{
		MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:light.pixelFormat
				width:light.width height:light.height mipmapped:NO];

		d.storageMode = MTLStorageModePrivate;
		d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
		RMB_CAUSTIC_SET(t_out, [rmb_device newTextureWithDescriptor:d]);

		if (!t_out)
		{
			refused = 1;
			fprintf(stderr, "ref_metal: r_rt_caustics is off: no texture of %lux%lu\n", (unsigned long)light.width,
					(unsigned long)light.height);
			return 0;
		}
	}

	return 1;
}

id<MTLTexture>
rmb_caustic_light(rmb_rtfx_io_t *io, id<MTLTexture> was, id<MTLTexture> light, int toned)
{
	const int asked = view_set;
	unsigned long fno = 0;
	id<MTLCommandBuffer> cmd;
	id<MTLComputeCommandEncoder> ce;
	rmb_rtdir_frame_t f;

	view_set = 0;

	if (!asked || !water || !light || !was || (was.width != light.width) || (was.height != light.height) ||
		!io->depth || !io->normal || !io->material || !rmb_rtdir_frame(&f) || f.view.show)
	{
		return light;
	}

	@autoreleasepool
	{
		if (!rmb_caustic_open(light) || !(cmd = rmb_frame_compute(&fno)) || !(ce = [cmd computeCommandEncoder]))
		{
			return light;
		}

		/* the scene; its transmission and count go to slots 20 and 21, which the kernel does not read */
		if (!rmb_rt_bind_scene(ce, fno, 2, 3, 20, 21) || !rmb_rt_bind_materials(ce, 4, 5))
		{
			[ce endEncoding];
			return light;
		}

		[ce setComputePipelineState:ctc_pipe];
		[ce setTexture:io->depth atIndex:0];
		[ce setTexture:io->normal atIndex:1];
		[ce setTexture:io->material atIndex:2];
		[ce setTexture:light atIndex:3];
		[ce setTexture:t_out atIndex:4];
		[ce setTexture:was atIndex:5];
		view.unit = toned ? MTL_RTEXP_HEAD : 1.0f;
		view.top = toned ? MTL_RTEXP_WHITE : f.view.sun[3];
		[ce setBytes:&f.view length:sizeof(f.view) atIndex:0];
		[ce setBytes:f.styles length:3 * RM_RTL_STYLES * sizeof(float) atIndex:1];
		[ce setBytes:&view length:sizeof(view) atIndex:6];
		[ce setBuffer:f.grid offset:0 atIndex:7];
		[ce setBuffer:water offset:0 atIndex:8];
		[ce setBuffer:f.lights offset:0 atIndex:9];
		[ce setBytes:&nwater length:sizeof(nwater) atIndex:10];
		[ce dispatchThreads:MTLSizeMake(light.width, light.height, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
		[ce endEncoding];
	}

	return t_out;
}
