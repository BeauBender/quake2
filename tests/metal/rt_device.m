/*
 * Does this Mac's GPU trace rays, from a compute pass and from a render
 * stage? Prints one line, "compute=0|1 render=0|1"; it opens no window.
 * scripts/test.sh asks once per gate, before the checks (FIX438): where the
 * answer is yes, a gate in which tests/metal/rmb_light_probe.m did not run is
 * red. No Metal device is a no. A driver that gives no answer in 60 s ends
 * this program by SIGALRM, which the gate takes for no answer, not for a no.
 */
#import <Metal/Metal.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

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

		printf("compute=%d render=%d\n", compute, (compute && dev.supportsRaytracingFromRender) ? 1 : 0);
	}

	return 0;
}
