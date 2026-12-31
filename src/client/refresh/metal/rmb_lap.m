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
 * Two measuring aids of ref_metal, both off by default.
 *
 * metal_frame_log 1: a record of each frame, kept in memory and printed at
 * the renderer's close ("mtl_frame:" lines): when the frame began, what the
 * CPU spent waiting for a frame slot, drawing the view, waiting for the
 * drawable and in all, when the GPU began and ended it, how long it was
 * busy, and when the display showed it (0: never). It makes no wait and no
 * extra command buffer, so the run is the one without it.
 *
 * metal_pass_times 1: the GPU time of each step of a frame ("mtl_pass:"
 * lines). Each compute dispatch gets an encoder of its own, with the
 * bindings of the one it was written into, and each encoder and render
 * pass a pair of timestamps. One fence chains them all, over the frames in
 * flight too, so no step overlaps another and their sum is the frame's time
 * without overlap; the copy to the display is on a queue of its own, outside
 * the chain and the sum. MetalFX is the gap before the copy of its picture.
 * metal_pass_times 2: without the chain, to compare: times may count twice.
 *
 * =======================================================================
 */

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <os/lock.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header/rmb_internal.h"
#include "header/rm_rt.h"

extern unsigned long rmb_frame_serial;
extern id<MTLDevice> rmb_device;

#define LAP_SETS 8          /* more than the frames and presents in flight: a set is read when it is used again */
#define LAP_SAMPLES 256
#define LAP_LAPS 96
#define LAP_NAMES 128
#define LAP_SKIP 60         /* the frames of a level's start are left out, as the bench cases do */
#define LAP_BUFFERS 31
#define LAP_TEXTURES 64
#define FL_FRAMES 65536
#define LAP_SCALED "copy of the scaled picture"

static int laps_on, frames_on;   /* laps_on 1: chained, 2: not */
static id<MTLFence> lap_fence;
static id lap_open;              /* the render, blit or build encoder that waited for the fence and has yet to update it */
const char *rmb_lap_next = "a pass without a name";   /* the next pass that rmb_frame_open_pass opens */

/* ---- the steps ---- */

typedef struct
{
	char name[64];
	double frame;       /* this frame's sum, being read */
	float *ms;          /* a sum for each frame that had the step */
	int n, cap;
} lap_name_t;

typedef struct
{
	id<MTLCounterSampleBuffer> buf;
	int used, laps;
	uint64_t last;      /* the latest time read from it: an older one was not written again */
	struct
	{
		int name, first;
	} lap[LAP_LAPS];
} lap_set_t;

static lap_name_t lap_names[LAP_NAMES];
static int lap_nnames;
static lap_set_t lap_sets[LAP_SETS];
static int lap_cur;
static unsigned long lap_serial, lap_frames, lap_lost;
static NSMapTable *lap_pipes;

static int
lap_name(const char *name)
{
	int i;

	for (i = 0; i < lap_nnames; i++)
	{
		if (!strcmp(lap_names[i].name, name))
		{
			return i;
		}
	}

	if (lap_nnames == LAP_NAMES)
	{
		return -1;
	}

	snprintf(lap_names[i].name, sizeof(lap_names[i].name), "%s", name);
	return lap_nnames++;
}

static void
lap_add(int i, double ms)
{
	lap_name_t *l = &lap_names[i];

	if (l->n == l->cap)
	{
		const int cap = l->cap ? l->cap * 2 : 1024;
		float *ms_new = realloc(l->ms, (size_t)cap * sizeof(*ms_new));

		if (!ms_new)
		{
			return;
		}

		l->ms = ms_new;
		l->cap = cap;
	}

	l->ms[l->n++] = (float)ms;
}

/* the times of a frame whose command buffers have all completed */
static void
lap_read(lap_set_t *s)
{
	if (s->laps && s->buf)
	{
		NSData *d = [s->buf resolveCounterRange:NSMakeRange(0, (NSUInteger)s->used)];
		const MTLCounterResultTimestamp *t = d ? (const MTLCounterResultTimestamp *)d.bytes : NULL;
		uint64_t lo = UINT64_MAX, hi = 0, seen = s->last;
		const int show = (lap_frames >= 200) && (lap_frames < 203);
		double sum = 0;
		int i;

		for (i = 0; i < LAP_NAMES; i++)
		{
			lap_names[i].frame = -1;
		}

		for (i = 0; t && (i < s->laps); i++)
		{
			const uint64_t a = t[s->lap[i].first].timestamp, b = t[s->lap[i].first + 1].timestamp;
			lap_name_t *l = &lap_names[s->lap[i].name];
			double ms;

			if ((a == MTLCounterErrorValue) || (b == MTLCounterErrorValue) || (a <= s->last) || (b < a))
			{
				lap_lost++;
				continue;
			}

			seen = (b > seen) ? b : seen;
			ms = rmb_rt_gpu_ms(b - a);

			if (!strncmp(l->name, "present", 7))
			{
				l->frame = ((l->frame < 0) ? 0 : l->frame) + ms;
				continue;
			}

			/* the scaler has no encoder of ours: what is between the step before and the copy of its picture */
			if ((laps_on == 1) && hi && (a > hi) && !strcmp(l->name, LAP_SCALED))
			{
				const int k = lap_name("MetalFX");

				if (k >= 0)
				{
					lap_names[k].frame = ((lap_names[k].frame < 0) ? 0 : lap_names[k].frame) + rmb_rt_gpu_ms(a - hi);
					sum += rmb_rt_gpu_ms(a - hi);
				}
			}

			l->frame = ((l->frame < 0) ? 0 : l->frame) + ms;
			sum += ms;
			lo = (a < lo) ? a : lo;
			hi = (b > hi) ? b : hi;

			if (show)
			{
				fprintf(stderr, "mtl_lap: %lu %.4f %.4f %s\n", lap_frames, rmb_rt_gpu_ms(a - lo), rmb_rt_gpu_ms(b - lo), l->name);
			}
		}

		s->last = seen;

		if (hi && (++lap_frames > LAP_SKIP))
		{
			const int n = lap_nnames;

			for (i = 0; i < n; i++)
			{
				if (lap_names[i].frame >= 0)
				{
					lap_add(i, lap_names[i].frame);
				}
			}

			if (((i = lap_name("all steps")) >= 0))
			{
				lap_add(i, sum);
			}

			if (((i = lap_name("first to last")) >= 0))
			{
				lap_add(i, rmb_rt_gpu_ms(hi - lo));
			}
		}
	}

	s->used = s->laps = 0;
}

/* a pair of samples for a step of the open frame: the first one's place, -1 none; *buf the buffer it is in */
static int
lap_take(const char *name, id<MTLCounterSampleBuffer> __strong *buf)
{
	lap_set_t *s;
	int i;

	if (!laps_on || !rmb_device)
	{
		return -1;
	}

	if (lap_serial != rmb_frame_serial)
	{
		lap_serial = rmb_frame_serial;
		lap_cur = (lap_cur + 1) % LAP_SETS;
		lap_read(&lap_sets[lap_cur]);
	}

	s = &lap_sets[lap_cur];

	if (!s->buf)
	{
		MTLCounterSampleBufferDescriptor *sd = [MTLCounterSampleBufferDescriptor new];
		NSError *e = nil;

		for (id<MTLCounterSet> cs in rmb_device.counterSets)
		{
			if ([cs.name isEqualToString:MTLCommonCounterSetTimestamp])
			{
				sd.counterSet = cs;
			}
		}

		sd.storageMode = MTLStorageModeShared;
		sd.sampleCount = LAP_SAMPLES;
		s->buf = sd.counterSet ? [rmb_device newCounterSampleBufferWithDescriptor:sd error:&e] : nil;

		if (!s->buf)
		{
			fprintf(stderr, "mtl_pass: no timestamps here: %s\n", e ? e.localizedDescription.UTF8String : "no counter set");
			laps_on = 0;
			return -1;
		}
	}

	i = lap_name(name);

	if ((i < 0) || (s->laps == LAP_LAPS) || (s->used + 2 > LAP_SAMPLES))
	{
		lap_lost++;
		return -1;
	}

	s->lap[s->laps].name = i;
	s->lap[s->laps++].first = s->used;
	s->used += 2;
	*buf = s->buf;
	return s->used - 2;
}

/* the fence that chains the steps, nil without the chain */
id<MTLFence>
rmb_lap_fence(void)
{
	if ((laps_on == 1) && !lap_fence)
	{
		lap_fence = [rmb_device newFence];
	}

	return (laps_on == 1) ? lap_fence : nil;
}

/* ends a render, blit or build encoder of rmb_lap_*, or any other */
void
rmb_lap_end(id<MTLCommandEncoder> e)
{
	if (e && (e == lap_open))
	{
		if ([e conformsToProtocol:@protocol(MTLRenderCommandEncoder)])
		{
			[(id<MTLRenderCommandEncoder>)e updateFence:lap_fence afterStages:MTLRenderStageFragment];
		}
		else if ([e conformsToProtocol:@protocol(MTLBlitCommandEncoder)])
		{
			[(id<MTLBlitCommandEncoder>)e updateFence:lap_fence];
		}
		else
		{
			[(id<MTLAccelerationStructureCommandEncoder>)e updateFence:lap_fence];
		}

		lap_open = nil;
	}

	[e endEncoding];
}

/* an encoder that keeps what is bound to it and gives each dispatch one of its own */
@interface RMBLapEncoder : NSObject
{
	id<MTLCommandBuffer> cmd;
	id<MTLComputePipelineState> pipe;
	id bound[LAP_BUFFERS];
	NSUInteger offset[LAP_BUFFERS];
	id<MTLTexture> tex[LAP_TEXTURES];
	NSMutableArray<id<MTLResource>> *uses;
	NSMutableArray<NSNumber *> *usage;
}
- (instancetype)initWithCommandBuffer:(id<MTLCommandBuffer>)c;
@end

@implementation RMBLapEncoder

- (instancetype)initWithCommandBuffer:(id<MTLCommandBuffer>)c
{
	if ((self = [super init]))
	{
		cmd = c;
		uses = [NSMutableArray array];
		usage = [NSMutableArray array];
	}

	return self;
}

- (void)setComputePipelineState:(id<MTLComputePipelineState>)p
{
	pipe = p;
}

- (void)setBuffer:(id<MTLBuffer>)b offset:(NSUInteger)o atIndex:(NSUInteger)i
{
	bound[i] = b;
	offset[i] = o;
}

- (void)setBytes:(const void *)p length:(NSUInteger)n atIndex:(NSUInteger)i
{
	bound[i] = [NSData dataWithBytes:p length:n];
}

- (void)setAccelerationStructure:(id<MTLAccelerationStructure>)a atBufferIndex:(NSUInteger)i
{
	bound[i] = a;
}

- (void)setTexture:(id<MTLTexture>)t atIndex:(NSUInteger)i
{
	tex[i] = t;
}

- (void)useResource:(id<MTLResource>)r usage:(MTLResourceUsage)u
{
	[uses addObject:r];
	[usage addObject:@(u)];
}

- (void)useResources:(const id<MTLResource> __unsafe_unretained [])r count:(NSUInteger)n usage:(MTLResourceUsage)u
{
	for (NSUInteger i = 0; i < n; i++)
	{
		[self useResource:r[i] usage:u];
	}
}

/* encoders of one command buffer run in order over tracked resources */
- (void)memoryBarrierWithScope:(MTLBarrierScope)s
{
	(void)s;
}

- (id<MTLComputeCommandEncoder>)open
{
	MTLComputePassDescriptor *cp = [MTLComputePassDescriptor computePassDescriptor];
	NSString *name = [lap_pipes objectForKey:pipe];
	id<MTLCounterSampleBuffer> buf = nil;
	const int first = lap_take(name ? name.UTF8String : "a kernel without a name", &buf);
	id<MTLComputeCommandEncoder> e;

	if (first >= 0)
	{
		cp.sampleBufferAttachments[0].sampleBuffer = buf;
		cp.sampleBufferAttachments[0].startOfEncoderSampleIndex = (NSUInteger)first;
		cp.sampleBufferAttachments[0].endOfEncoderSampleIndex = (NSUInteger)first + 1;
	}

	e = [cmd computeCommandEncoderWithDescriptor:cp];

	if (rmb_lap_fence())
	{
		[e waitForFence:rmb_lap_fence()];
	}

	[e setComputePipelineState:pipe];

	for (NSUInteger i = 0; i < LAP_BUFFERS; i++)
	{
		if ([bound[i] isKindOfClass:[NSData class]])
		{
			[e setBytes:((NSData *)bound[i]).bytes length:((NSData *)bound[i]).length atIndex:i];
		}
		else if ([bound[i] conformsToProtocol:@protocol(MTLAccelerationStructure)])
		{
			[e setAccelerationStructure:bound[i] atBufferIndex:i];
		}
		else if (bound[i])
		{
			[e setBuffer:bound[i] offset:offset[i] atIndex:i];
		}
	}

	for (NSUInteger i = 0; i < LAP_TEXTURES; i++)
	{
		if (tex[i])
		{
			[e setTexture:tex[i] atIndex:i];
		}
	}

	for (NSUInteger i = 0; i < uses.count; i++)
	{
		[e useResource:uses[i] usage:(MTLResourceUsage)usage[i].unsignedIntegerValue];
	}

	return e;
}

- (void)dispatchThreads:(MTLSize)n threadsPerThreadgroup:(MTLSize)g
{
	id<MTLComputeCommandEncoder> e = [self open];

	[e dispatchThreads:n threadsPerThreadgroup:g];
	[self close:e];
}

- (void)dispatchThreadgroups:(MTLSize)n threadsPerThreadgroup:(MTLSize)g
{
	id<MTLComputeCommandEncoder> e = [self open];

	[e dispatchThreadgroups:n threadsPerThreadgroup:g];
	[self close:e];
}

- (void)dispatchThreadgroupsWithIndirectBuffer:(id<MTLBuffer>)b indirectBufferOffset:(NSUInteger)o
		threadsPerThreadgroup:(MTLSize)g
{
	id<MTLComputeCommandEncoder> e = [self open];

	[e dispatchThreadgroupsWithIndirectBuffer:b indirectBufferOffset:o threadsPerThreadgroup:g];
	[self close:e];
}

- (void)close:(id<MTLComputeCommandEncoder>)e
{
	if (rmb_lap_fence())
	{
		[e updateFence:rmb_lap_fence()];
	}

	[e endEncoding];
}

- (void)endEncoding
{
}

@end

id<MTLComputeCommandEncoder>
rmb_lap_compute(id<MTLCommandBuffer> cmd, MTLComputePassDescriptor *cp)
{
	if (laps_on && cmd)
	{
		return (id<MTLComputeCommandEncoder>)(id)[[RMBLapEncoder alloc] initWithCommandBuffer:cmd];
	}

	return cp ? [cmd computeCommandEncoderWithDescriptor:cp] : [cmd computeCommandEncoder];
}

id<MTLRenderCommandEncoder>
rmb_lap_render(id<MTLCommandBuffer> cmd, MTLRenderPassDescriptor *rp, const char *name)
{
	const int chained = rmb_lap_fence() && strncmp(name, "present", 7);
	id<MTLRenderCommandEncoder> e;

	if (laps_on && cmd)
	{
		id<MTLCounterSampleBuffer> buf = nil;
		char vertex[64];
		int v, f;

		snprintf(vertex, sizeof(vertex), "%s, vertices", name);
		v = lap_take(vertex, &buf);
		f = lap_take(name, &buf);

		if ((v >= 0) && (f >= 0))
		{
			rp.sampleBufferAttachments[0].sampleBuffer = buf;
			rp.sampleBufferAttachments[0].startOfVertexSampleIndex = (NSUInteger)v;
			rp.sampleBufferAttachments[0].endOfVertexSampleIndex = (NSUInteger)v + 1;
			rp.sampleBufferAttachments[0].startOfFragmentSampleIndex = (NSUInteger)f;
			rp.sampleBufferAttachments[0].endOfFragmentSampleIndex = (NSUInteger)f + 1;
		}
	}

	e = [cmd renderCommandEncoderWithDescriptor:rp];

	if (e && chained)
	{
		[e waitForFence:lap_fence beforeStages:MTLRenderStageVertex];
		lap_open = e;
	}

	return e;
}

id<MTLAccelerationStructureCommandEncoder>
rmb_lap_build(id<MTLCommandBuffer> cmd, MTLAccelerationStructurePassDescriptor *ap, const char *name)
{
	id<MTLAccelerationStructureCommandEncoder> e;

	if (laps_on && cmd)
	{
		id<MTLCounterSampleBuffer> buf = nil;
		const int first = lap_take(name, &buf);

		ap = [MTLAccelerationStructurePassDescriptor accelerationStructurePassDescriptor];

		if (first >= 0)
		{
			ap.sampleBufferAttachments[0].sampleBuffer = buf;
			ap.sampleBufferAttachments[0].startOfEncoderSampleIndex = (NSUInteger)first;
			ap.sampleBufferAttachments[0].endOfEncoderSampleIndex = (NSUInteger)first + 1;
		}
	}

	e = ap ? [cmd accelerationStructureCommandEncoderWithDescriptor:ap] : [cmd accelerationStructureCommandEncoder];

	if (e && rmb_lap_fence())
	{
		[e waitForFence:lap_fence];
		lap_open = e;
	}

	return e;
}

id<MTLBlitCommandEncoder>
rmb_lap_blit(id<MTLCommandBuffer> cmd, const char *name)
{
	id<MTLCounterSampleBuffer> buf = nil;
	const int first = cmd ? lap_take(name, &buf) : -1;
	MTLBlitPassDescriptor *bp;
	id<MTLBlitCommandEncoder> e;

	if (first < 0)
	{
		return [cmd blitCommandEncoder];
	}

	bp = [MTLBlitPassDescriptor blitPassDescriptor];
	bp.sampleBufferAttachments[0].sampleBuffer = buf;
	bp.sampleBufferAttachments[0].startOfEncoderSampleIndex = (NSUInteger)first;
	bp.sampleBufferAttachments[0].endOfEncoderSampleIndex = (NSUInteger)first + 1;
	e = [cmd blitCommandEncoderWithDescriptor:bp];

	if (e && rmb_lap_fence())
	{
		[e waitForFence:lap_fence];
		lap_open = e;
	}

	return e;
}

/* device's pipeline of function f, whose steps are named after the file that made it and the function */
id<MTLComputePipelineState>
rmb_lap_pipe(const char *file, id<MTLFunction> f, NSError **err)
{
	id<MTLComputePipelineState> p = [rmb_device newComputePipelineStateWithFunction:f error:err];

	if (laps_on && p)
	{
		const char *base = strrchr(file, '/');
		NSString *from = [[@(base ? base + 1 : file) stringByDeletingPathExtension] stringByReplacingOccurrencesOfString:@"rmb_"
				withString:@""];

		if (!lap_pipes)
		{
			lap_pipes = [NSMapTable strongToStrongObjectsMapTable];
		}

		[lap_pipes setObject:[NSString stringWithFormat:@"%@ %@", from, f.name] forKey:p];
	}

	return p;
}

/* ---- the frames ---- */

typedef struct
{
	double begin, got, view0, view, draw, end;
	double gpu0, gpu1, busy, shown, shown_gen;
	int hot, drawable;
} fl_frame_t;

static fl_frame_t *fl;
static int fl_n;
static double fl_mark;
static os_unfair_lock fl_lock = OS_UNFAIR_LOCK_INIT;

static fl_frame_t *
fl_now(void)
{
	return (frames_on && fl && fl_n && (fl_n <= FL_FRAMES)) ? &fl[fl_n - 1] : NULL;
}

void
rmb_fl_begin(void)
{
	fl_frame_t *f;

	if (!frames_on || (fl_n > FL_FRAMES))
	{
		return;
	}

	if (!fl && !(fl = calloc(FL_FRAMES, sizeof(*fl))))
	{
		frames_on = 0;
		return;
	}

	fl_n++;

	if ((f = fl_now()))
	{
		f->begin = f->got = CACurrentMediaTime();
		f->hot = (int)NSProcessInfo.processInfo.thermalState;
	}
}

/* the frame's slot is free */
void
rmb_fl_got(void)
{
	fl_frame_t *f = fl_now();

	if (f)
	{
		f->got = CACurrentMediaTime();
	}
}

/* around the drawing of a view, and around the wait for the drawable */
void
rmb_fl_part(int what, int end)
{
	fl_frame_t *f = fl_now();

	if (!f)
	{
		return;
	}

	if (!end)
	{
		fl_mark = CACurrentMediaTime();
	}
	else if (what == RMB_FL_VIEW)
	{
		f->view += CACurrentMediaTime() - fl_mark;
	}
	else
	{
		f->draw += CACurrentMediaTime() - fl_mark;
	}
}

void
rmb_fl_end(void)
{
	fl_frame_t *f = fl_now();

	if (f)
	{
		f->end = CACurrentMediaTime();
	}
}

/* a command buffer of the frame, before its commit */
void
rmb_fl_watch(id<MTLCommandBuffer> cmd)
{
	fl_frame_t *f = fl_now();

	if (!f)
	{
		return;
	}

	[cmd addCompletedHandler:^(id<MTLCommandBuffer> b) {
		const double a = b.GPUStartTime, z = b.GPUEndTime;

		if (z > a)
		{
			os_unfair_lock_lock(&fl_lock);
			f->gpu0 = (f->gpu0 && (f->gpu0 < a)) ? f->gpu0 : a;
			f->gpu1 = (f->gpu1 > z) ? f->gpu1 : z;
			f->busy += z - a;
			os_unfair_lock_unlock(&fl_lock);
		}
	}];
}

void
rmb_fl_drawable(id<CAMetalDrawable> d)
{
	fl_frame_t *f = fl_now();

	if (!f || !d)
	{
		return;
	}

	f->drawable = 1;
	[d addPresentedHandler:^(id<MTLDrawable> p) {
		os_unfair_lock_lock(&fl_lock);
		f->shown = p.presentedTime;
		os_unfair_lock_unlock(&fl_lock);
	}];
}

/* TASK416, measuring only: the record of the frame being drawn, and when a picture of record i was shown (gen: its generated one) */
int
rmb_fl_index(void)
{
	return fl_now() ? fl_n - 1 : -1;
}

void
rmb_fl_shown_at(int i, int gen, id<CAMetalDrawable> d)
{
	fl_frame_t *f = (frames_on && fl && (i >= 0) && (i < FL_FRAMES)) ? &fl[i] : NULL;

	if (!f || !d)
	{
		return;
	}

	[d addPresentedHandler:^(id<MTLDrawable> p) {
		os_unfair_lock_lock(&fl_lock);
		*(gen ? &f->shown_gen : &f->shown) = p.presentedTime;
		os_unfair_lock_unlock(&fl_lock);
	}];
}

/* ---- on, off and the report ---- */

void
rmb_lap_set(int frames, int passes)
{
	frames_on = frames != 0;
	laps_on = passes;
}

static int
lap_cmp(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;

	return (x > y) - (x < y);
}

/* once no command buffer of the renderer is left: prints both, and starts anew */
void
rmb_lap_close(void)
{
	int i;

	for (i = 0; i < LAP_SETS; i++)
	{
		@autoreleasepool
		{
			lap_read(&lap_sets[(lap_cur + 1 + i) % LAP_SETS]);
		}
	}

	for (i = 0; i < LAP_SETS; i++)
	{
		lap_sets[i].buf = nil;
		lap_sets[i].last = 0;
	}

	for (i = 0; i < lap_nnames; i++)
	{
		lap_name_t *l = &lap_names[i];
		double sum = 0;
		int k;

		for (k = 0; k < l->n; k++)
		{
			sum += l->ms[k];
		}

		if (l->n)
		{
			qsort(l->ms, (size_t)l->n, sizeof(*l->ms), lap_cmp);
			fprintf(stderr, "mtl_pass: %d frames, mean %.4f, median %.4f, p95 %.4f ms: %s\n", l->n, sum / l->n,
					l->ms[l->n / 2], l->ms[(l->n * 95) / 100], l->name);
		}

		free(l->ms);
	}

	if (lap_nnames)
	{
		fprintf(stderr, "mtl_pass: %lu steps without a time\n", lap_lost);
	}

	memset(lap_names, 0, sizeof(lap_names));
	lap_nnames = 0;
	lap_frames = lap_lost = 0;
	lap_pipes = nil;
	lap_fence = nil;
	lap_open = nil;

	if (fl)
	{
		const double t0 = fl[0].begin;
		const int n = (fl_n < FL_FRAMES) ? fl_n : FL_FRAMES;

		fprintf(stderr, "mtl_frame: columns: n begin slot view drawable cpu gpu_start gpu_end gpu_busy shown thermal (ms)\n");
		os_unfair_lock_lock(&fl_lock);

		for (i = 0; i < n; i++)
		{
			const fl_frame_t *f = &fl[i];

			if (f->end)
			{
				fprintf(stderr, "mtl_frame: %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %d\n", i,
						(f->begin - t0) * 1e3, (f->got - f->begin) * 1e3, f->view * 1e3, f->draw * 1e3,
						(f->end - f->begin) * 1e3, f->gpu0 ? (f->gpu0 - t0) * 1e3 : 0.0,
						f->gpu1 ? (f->gpu1 - t0) * 1e3 : 0.0, f->busy * 1e3, f->shown ? (f->shown - t0) * 1e3 : 0.0,
						f->hot);
			}
		}

		/* TASK416, measuring only: when the generated picture of a frame was shown */
		for (i = 0; i < n; i++)
		{
			if (fl[i].end && fl[i].shown_gen)
			{
				fprintf(stderr, "mtl_gen: %d %.3f\n", i, (fl[i].shown_gen - t0) * 1e3);
			}
		}

		os_unfair_lock_unlock(&fl_lock);
		/* the records stay: a handler of a present that the drain gave up on may still write one */
		fl = NULL;
	}

	fl_n = 0;
}
