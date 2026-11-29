#!/bin/bash
# The decisions of the image-quality driver (scripts/iqdrive.sh, TASK110 slice 3b, docs/runbook/TASK110.md), apart
# from it so that a host test can hold each one without an engine or game data. No file is read or written but
# standard input.
#
#   iqplan.sh frames <rate> <cap> [<step-ms>]
#       stdin: the output of tests/refrecord/iqcases. stdout: "<case> <replay-frame> <demo-frame>", one line for each
#       frame captured at <rate> (60 or 120), the cases in iqcases's order, the frames ascending.
#       A case holds the frames iqcases lists for the rate; one with more than <cap> is thinned to <cap> frames spaced
#       evenly along its list, first and last kept (the moving camera lists every frame: a 4,123-frame replay is not
#       captured whole). A case that iqcases prints as empty or pending holds none. The engine has no replay rate
#       (RefRec_ReplayNextFrame plays each frame once, and a timedemo renders one frame for each demo frame), so a
#       replay frame is captured as the demo frame it lies up to: its time k * 1000 / <rate> ms, the demo frame i
#       (spaced <step-ms>, default 100) that is the first at or after it, i = ceil(k * 1000 / (<rate> * <step-ms>)).
#       The first line of iqcases ("<N> demo frames, <t0>..<t1> ms"), when it is on stdin, bounds the demo frame: a
#       replay frame after the last demo frame (the rounded step can put it there) is captured as the last, which is
#       the frame the engine shows. Several replay frames of one case may name one demo frame; it is captured once, under the first.
#   iqplan.sh runs <rate> <k> [<step-ms>]
#       stdin as for frames. stdout: "<case> <replay-frame> <demo-frame>", the short runs of consecutive demo frames that
#       still-camera stability and event response are measured on (TASK246): "still-run", the <k> demo frames from the
#       still case's frame on; "flash-run" and "lightstyle-run", for the first event of the case (its first listed frame
#       whose demo frame is 1 or later), the demo frame before it through the <k> demo frames after it, so <k> + 2 frames,
#       the event's own the second. A run is consecutive demo frames, the engine's consecutive captured frames (the replay
#       rates are finer than the demo's steps, so consecutive replay frames name one demo frame); a frame after the last
#       demo frame is dropped, not repeated. A case with no frame at the rate holds no run. The replay frame is the
#       event's own for its frame and floor(i * <rate> * <step-ms> / 1000) for the others. <k> is 2 to 16.
#   iqplan.sh candidates <modes>
#       <modes> is the r_metalfx_modes the engine printed: the sum of 1 (off), 2 (r_metalfx 1), 4 (r_metalfx 2),
#       8 (r_metalfx 3), 16 (the frame interpolator). stdout: "run <scenario>" for each candidate the GPU can run and
#       "skip <scenario> <reason>" for each it cannot, in the order iq-c, iq-e, iq-a, iq-a-half, iq-h, iq-b, then
#       "absent d r_metalfx_interp 1 reads 0": option D is not selectable. E needs no scaler; A, A at 0.5 and H need
#       r_metalfx 2 (the mode 4), and B r_metalfx 3 (the mode 8): a mode the GPU lacks falls back to a lower one, which
#       would record another candidate under the name. C (r_metalfx 0, every effect scale at 1) and E need no scaler.
#   iqplan.sh mask <name>
#       <name> is mat, region or depth. stdout: "<cvar> <value>", the settings a mask capture forces, which the
#       scenarios iq-mask-<name> set: native scale and no curve, so the levels and the bytes are the renderer's own
#       (r_metalfx 0, r_rt_gbuffer_scale 1, r_hdr 0), the G-buffer on, and the view: r_rt_gbuffer_show 3, 7 or 8.
# Exit 0, 1 on a refused argument or input (one line on stderr).
set -u
export LC_ALL=C

die() {
	echo "iqplan: $*" >&2
	exit 1
}

is_uint() {
	case $1 in '' | *[!0-9]*) return 1 ;; esac
	[ ${#1} -le 9 ]
}

cmd_frames() {
	[ $# -ge 2 ] && [ $# -le 3 ] || die "usage: iqplan.sh frames <rate> <cap> [<step-ms>]"
	local rate=$1 cap=$2 step=${3:-100}
	case $rate in 60 | 120) ;; *) die "the rate is 60 or 120, not '$rate'" ;; esac
	is_uint "$cap" && [ "$cap" -ge 2 ] || die "the cap is a number of frames, 2 or more, not '$cap'"
	is_uint "$step" && [ "$step" -ge 1 ] || die "the step is a number of milliseconds, 1 or more, not '$step'"
	awk -v rate="$rate" -v cap="$cap" -v step="$step" '
		function demo(k) { return int((k * 1000 + rate * step - 1) / (rate * step)) }
		BEGIN { bad = 0; nd = 0 }
		$1 == "iqcases:" && $0 ~ /: [0-9]+ demo frames/ { match($0, /: [0-9]+ demo frames/); nd = substr($0, RSTART + 2, RLENGTH - 14) + 0; next }
		$1 != "iqcases" || $2 !~ /^rate=/ || $3 !~ /^case=/ { next }
		{
			r = substr($2, 6); c = substr($3, 6)
			if (r != rate) next
			if ($4 !~ /^count=/ || $5 !~ /^frames=/) { print "iqplan: not an iqcases case line: " $0 > "/dev/stderr"; bad = 1; exit }
			n = substr($4, 7); f = substr($5, 8)
			if (f == "empty" || f == "slice3") next
			m = split(f, part, ",")
			total = 0
			for (i = 1; i <= m; i++) {
				if (part[i] ~ /^[0-9]+$/) { total++; fr[total] = part[i] + 0 }
				else if (part[i] ~ /^[0-9]+\.\.[0-9]+$/) {
					split(part[i], ab, /\.\./)
					if (ab[2] + 0 <= ab[1] + 0) { print "iqplan: a range that does not rise: " part[i] > "/dev/stderr"; bad = 1; exit }
					for (k = ab[1] + 0; k <= ab[2] + 0; k++) { total++; fr[total] = k }
				} else { print "iqplan: not a frame list: " f > "/dev/stderr"; bad = 1; exit }
			}
			if (total != n + 0) { print "iqplan: " c ": count=" n " but " total " frames listed" > "/dev/stderr"; bad = 1; exit }
			take = total
			if (total > cap) take = cap
			delete seen
			for (j = 0; j < take; j++) {
				pos = (take == 1) ? 1 : 1 + int(j * (total - 1) / (take - 1))
				k = fr[pos]; i = demo(k)
				if (nd > 0 && i >= nd) i = nd - 1
				if (i in seen) continue
				seen[i] = 1
				print c, k, i
			}
		}
		END { exit bad }'
}

cmd_runs() {
	[ $# -ge 2 ] && [ $# -le 3 ] || die "usage: iqplan.sh runs <rate> <k> [<step-ms>]"
	local rate=$1 k=$2 step=100
	[ $# -lt 3 ] || step=$3
	[ "$rate" = 60 ] || [ "$rate" = 120 ] || die "the rate is 60 or 120, not '$rate'"
	is_uint "$k" && [ "$k" -ge 2 ] && [ "$k" -le 16 ] || die "the run length is 2 to 16 frames, not '$k'"
	is_uint "$step" && [ "$step" -gt 0 ] || die "the step is a number of milliseconds, 1 or more, not '$step'"
	awk -v rate="$rate" -v len="$k" -v step="$step" '
		function demo(k,   d) { d = rate * step; return int((1000 * k + d - 1) / d) }
		function emit(c, i, own,   k) {
			if (nd > 0 && i >= nd) return
			k = (i == own) ? ownk : int(i * rate * step / 1000)
			print c, k, i
		}
		BEGIN { bad = 0; nd = 0 }
		$1 == "iqcases:" && $0 ~ /: [0-9]+ demo frames/ { match($0, /: [0-9]+ demo frames/); nd = substr($0, RSTART + 2, RLENGTH - 14) + 0; next }
		$1 != "iqcases" || $2 !~ /^rate=/ || $3 !~ /^case=/ { next }
		{
			r = substr($2, 6); c = substr($3, 6)
			if (r + 0 != rate + 0) next
			if (c != "still" && c != "flash" && c != "lightstyle") next
			if ($4 !~ /^count=/ || $5 !~ /^frames=/) { print "iqplan: not an iqcases case line: " $0 > "/dev/stderr"; bad = 1; exit }
			f = substr($5, 8)
			if (f !~ /^[0-9]/) next
			m = split(f, part, ",")
			first = -1
			for (j = 1; j <= m && first < 0; j++) {
				if (part[j] ~ /^[0-9]+$/) cand = part[j] + 0
				else if (part[j] ~ /^[0-9]+\.\.[0-9]+$/) { split(part[j], ab, /\.\./); cand = ab[1] + 0 }
				else { print "iqplan: not a list of frames: " f > "/dev/stderr"; bad = 1; exit }
				if (c == "still" || demo(cand) >= 1) first = cand
			}
			if (first < 0) next
			e = demo(first); ownk = first
			if (c == "still") { for (i = e; i < e + len; i++) emit("still-run", i, e) }
			else { for (i = e - 1; i <= e + len; i++) emit(c "-run", i, e) }
		}
		END { exit bad }'
}

cmd_candidates() {
	[ $# -eq 1 ] || die "usage: iqplan.sh candidates <modes>"
	is_uint "$1" && [ "$1" -le 31 ] || die "r_metalfx_modes is a number from 0 to 31, not '$1'"
	local m=$1 s
	echo "run iq-c"
	echo "run iq-e"
	for s in iq-a iq-a-half iq-h; do
		if [ $((m & 4)) -ne 0 ]; then echo "run $s"; else echo "skip $s r_metalfx 2 is not supported"; fi
	done
	if [ $((m & 8)) -ne 0 ]; then echo "run iq-b"; else echo "skip iq-b r_metalfx 3 is not supported"; fi
	echo "absent d r_metalfx_interp 1 reads 0"
}

cmd_mask() {
	[ $# -eq 1 ] || die "usage: iqplan.sh mask <name>"
	local show
	case $1 in
		mat) show=3 ;;
		region) show=7 ;;
		depth) show=8 ;;
		*) die "the mask is mat, region or depth, not '$1'" ;;
	esac
	printf '%s\n' "r_metalfx 0" "r_rt_gbuffer 1" "r_rt_gbuffer_scale 1" "r_hdr 0" "r_rt_gbuffer_show $show"
}

[ $# -ge 1 ] || die "usage: iqplan.sh frames|runs|candidates|mask ..."
c=$1
shift
case $c in
	frames) cmd_frames "$@" ;;
	runs) cmd_runs "$@" ;;
	candidates) cmd_candidates "$@" ;;
	mask) cmd_mask "$@" ;;
	*) die "unknown command '$c'" ;;
esac
