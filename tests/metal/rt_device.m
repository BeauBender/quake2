/*
 * Does this Mac's GPU still give a result, and does it trace rays, from a
 * compute pass and from a render stage? Prints one line, "compute=0|1
 * render=0|1"; it opens no window. The result is a small buffer that the GPU
 * fills (TASK413): a driver that has stopped never gives it back.
 * scripts/test.sh asks before the checks (FIX438): where the answer is yes, a
 * gate in which tests/metal/rmb_light_probe.m did not run is red. No Metal
 * device is a no. scripts/lib/rt-device.sh bounds the question. Run by hand, a
 * driver that gives no answer in 60 s ends this program by SIGALRM, unless it
 * holds the program where no signal ends it.
 */
#import <Metal/Metal.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

/* has the GPU filled a buffer, and is the byte there? This waits for as long as the driver does */
static int
answers(id<MTLDevice> dev)
{
	id<MTLBuffer> buf = [dev newBufferWithLength:4096 options:MTLResourceStorageModeShared];
	id<MTLCommandBuffer> cmd = [[dev newCommandQueue] commandBuffer];
	id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];

	if (!buf || !blit)
	{
		return 0;
	}

	[blit fillBuffer:buf range:NSMakeRange(0, 4096) value:7];
	[blit endEncoding];
	[cmd commit];
	[cmd waitUntilCompleted];

	return cmd.status == MTLCommandBufferStatusCompleted && ((const unsigned char *)buf.contents)[4095] == 7;
}

int
main(void)
{
	sigset_t s;

	signal(SIGALRM, SIG_DFL); /* a caller's SIG_IGN is inherited, and so is its mask: the limit would not hold */
	sigemptyset(&s);
	sigaddset(&s, SIGALRM);
	sigprocmask(SIG_UNBLOCK, &s, NULL);
	alarm(60);

	@autoreleasepool
	{
		id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); /* the device the light probe takes */
		int compute = dev.supportsRaytracing ? 1 : 0;

		if (dev && !answers(dev))
		{
			fprintf(stderr, "rt_device: the GPU did not fill a buffer\n");
			return 1;
		}

		printf("compute=%d render=%d\n", compute, (compute && dev.supportsRaytracingFromRender) ? 1 : 0);
	}

	return 0;
}
