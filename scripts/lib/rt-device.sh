# scripts/lib/rt-device.sh: does this Mac's GPU trace rays, so that the gate
# needs the HDR light's GPU probe, and with it the Metal compiler (FIX438)?
# scripts/test.sh and scripts/setup.sh source it on macOS, at the top of the
# tree, so there is one rule (FIX469).

# rt_ask <directory>: builds tests/metal/rt_device.m there and asks it. Sets
# rt_answer, and rt_need, what the probe's line in the gate must start with:
# "ran:" is a whole run, "ran" also one without the render stage, which that
# GPU lacks, and nothing where no probe is needed. No answer is a failure, not
# a no.
rt_ask() {
	rt_need= rt_answer=
	${CC:-cc} -fobjc-arc -o "${1:?}/rt_device" tests/metal/rt_device.m -framework Foundation -framework Metal -framework CoreGraphics || return 1
	rt_answer=$("${1:?}/rt_device") || return 1
	case $rt_answer in
		"compute=1 render=1") rt_need=ran: ;;
		"compute=1 render=0") rt_need=ran ;;
		"compute=0 render=0") ;;
		*) return 1 ;;
	esac
}
