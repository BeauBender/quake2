# scripts/lib/rt-device.sh: does this Mac's GPU trace rays, so that the gate
# needs the HDR light's GPU probe, and with it the Metal compiler (FIX438)?
# And does it answer at all (TASK413)? scripts/test.sh and scripts/setup.sh
# source it on macOS, at the top of the tree, so there is one rule (FIX469);
# scripts/gate-checks.sh, which has the supervisor already, asks again with it.
command -v sv_run > /dev/null || {
	. scripts/lib/supervise.sh
	SV_SRC_DIR=$PWD/scripts/lib
}

# rt_question <program> <file>: the program run, with its answer in <file> and
# its errors in <file>.err. With no end in rt_ask_s seconds the graphics of this
# Mac have stopped: <program>.stopped is made, and the status is 2; any other
# failure is 1. The driver can hold such a program where not even KILL ends it.
# Then the supervisor gives it up 4 s later with 126, and nobody else waits for
# it: it writes to files, since the reader of a pipe would wait for its end.
# 45 s: a busy GPU answers late, and a wrong "stopped" costs a restart; it is
# below the program's own 60 s, so 124 and 126 are the only ends that mean it.
rt_ask_s=45
rt_question() {
	_rq=0
	sv_run --timeout "$rt_ask_s" --grace 2 --after-kill 2 --name graphics -- "$1" > "$2" 2> "$2.err" || _rq=$?
	case $_rq in
		0) return 0 ;;
		124 | 126)
			# (not ":", whose failed redirection ends dash)
			true > "$1.stopped" || echo "rt-device.sh: the graphics chip gave no answer, and the file that says so cannot be made" >&2
			return 2
			;;
	esac
	return 1
}

# rt_ask <directory>: builds tests/metal/rt_device.m there and asks it. Sets
# rt_answer, and rt_need, what the probe's line in the gate must start with:
# "ran:" is a whole run, "ran" also one without the render stage, which that
# GPU lacks, and nothing where no probe is needed. No answer is a failure, not
# a no; where the graphics have stopped, <directory>/rt_device.stopped is there.
rt_ask() {
	rt_need= rt_answer=
	${CC:-cc} -fobjc-arc -o "${1:?}/rt_device" tests/metal/rt_device.m -framework Foundation -framework Metal -framework CoreGraphics || return 1
	_ra=0
	rt_question "${1:?}/rt_device" "${1:?}/answer" || _ra=1
	cat "${1:?}/answer.err" >&2
	[ "$_ra" = 0 ] && IFS= read -r rt_answer < "${1:?}/answer" || return 1
	case $rt_answer in
		"compute=1 render=1") rt_need=ran: ;;
		"compute=1 render=0") rt_need=ran ;;
		"compute=0 render=0") ;;
		*) return 1 ;;
	esac
}
