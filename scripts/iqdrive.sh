#!/bin/bash
# The candidate runs of the image-quality program (TASK110 slice 3b; docs/runbook/TASK110.md, "Slice 3b";
# docs/plans/metal-raytracing-design.md, section 2).
#
#   scripts/iqdrive.sh <output directory>
#
# Needs the client and ref_metal built (make), the game data (PINS_BASEDIR, a directory holding baseq2/), a GPU
# and a free display. It is a local run: the frames come from the game data and stay in <output directory>, which
# lies outside this repository (scripts/pins.sh refuses a store inside a git work tree). It writes nothing else but
# the scratch directory inside it, removed on exit, and the process supervisor's build in the tool cache, as every
# bounded script of the repo does. It needs release/baseq2/demos/water.dm2 and refuses to run without it; make it
# first with "scripts/pins.sh make-demo water" (that writes beside the binary, which this driver never does).
#
# For each of two sets of cases, the demo (the traces of rt-shadows on demo1.dm2: still, moving, fast turns, muzzle
# flashes, lightstyle changes) and the water (rt-water on water.dm2), it:
#   1. records the set's probe scenario through scripts/pins.sh, reads its trace with tests/refrecord/iqcases and
#      the GPU's r_metalfx_modes from its engine.log;
#   2. records the reference (iq-ref, r_rt_stats 2) with every frame captured, and asks scripts/pins/iqplan.sh
#      disocclusion for the disocclusion case's frames from its log (TASK246 slice 2): the frames whose RT7 rejection
#      share is above iqcases's disocclusion-reject-pct in the effect the set's probe scenario traces (the shadows on
#      demo, the water reflections on water);
#   3. asks scripts/pins/iqplan.sh which frames each case captures at 60 and at 120 replay frames a second, the
#      disocclusion case's among them, and which candidates this GPU runs (C and E on every GPU, A, A at 0.5 and H where
#      it has r_metalfx 2, B where it has 3, D recorded as absent);
#   4. records each candidate that runs (iq-c, iq-a, iq-a-half, iq-e, iq-h, iq-b) and the three masks (iq-mask-mat,
#      iq-mask-region, iq-mask-depth) through scripts/pins.sh on the same demo, seeded, with every frame captured
#      (PINS_EVERY=1), keeps only the planned frames of each and of the reference and removes the rest;
#   5. makes the regions from the masks (imgq --matmask and --edge: textured surfaces, silhouettes, water, sky,
#      particles and the view weapon) and runs imgq and framediff of each candidate's frame against the reference's;
#   6. records what ran, from the metal_stats lines of each candidate's engine.log.
#
# Environment: PINS_BASEDIR (required); IQ_CAP, the most frames a case captures at a rate (default 8); IQ_RUN, the
# length of the runs of consecutive demo frames after the still frame and around one flash and one lightstyle event
# (default 6, cases still-run, flash-run and lightstyle-run; iqplan.sh runs); IQ_SEED, the
# pins seed (default 1); IQ_TIMEOUT, seconds a record may take (default 1800). Every external program runs under the
# process supervisor with a bound: a record at IQ_TIMEOUT + 300 s, imgq, framediff and the readers at 120 s.
#
# Output, under <output directory>:
#   run.txt                      what ran: the commit, the modes, the candidates run, skipped and absent, the settings
#   cases/<set>.txt              iqcases's output for the set's trace
#   cases/<set>-<rate>-disocclusion.txt   iqplan disocclusion's lines for the set's effect at the rate (the case line)
#   plan/<set>-<rate>.txt        "<case> <replay frame> <demo frame>", iqplan's captured frames at the rate, then its runs
#   frames/<set>/<config>/<demo frame>.tga   the planned frames of each configuration
#   masks/<set>/<demo frame>-<region>.tga    the region masks of each planned frame
#   scores/<set>-<rate>-<candidate>.txt      per planned frame: the imgq lines and the framediff line
#   stats/<set>-<config>.txt     the metal_stats lines of the configuration's run, counted
#   disocclusion.txt             the disocclusion case per set and rate: the effect, its lines counted and mapped to
#                                captured frames, the frames above the share; and the AO's and the shadows' for comparison
#   logs/ref-<set>-stats.log     the reference's r_rt_stats and metal_stats lines (counts only, no picture)
#   logs/                        each record's log
# Exit 0 when every record, mask and score was made, 1 otherwise (each failure is a line on standard error).
set -u
set -o pipefail
export LC_ALL=C
here=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
cd "${here:?}" || exit 1
me=iqdrive

die() {
	echo "$me: $*" >&2
	exit 1
}

OUT=${1:-}
[ $# -eq 1 ] && [ -n "$OUT" ] || die "usage: scripts/iqdrive.sh <output directory>"
case $OUT in /*) ;; *) die "the output directory must be an absolute path" ;; esac
case $OUT in *..*) die "the output directory must not contain '..'" ;; esac
case $OUT in *[!A-Za-z0-9_./-]*) die "the output directory may hold only A-Z a-z 0-9 _ . / -" ;; esac
case $OUT in "$here" | "$here"/*) die "the output directory must be outside this repository" ;; esac
[ ! -e "$OUT/run.txt" ] || die "$OUT already holds a run (run.txt); name another directory"
: "${PINS_BASEDIR:?PINS_BASEDIR must name the directory holding baseq2/}"
[ -d "$PINS_BASEDIR/baseq2" ] || die "PINS_BASEDIR has no baseq2/"

cap=${IQ_CAP:-8}
seed=${IQ_SEED:-1}
timeout=${IQ_TIMEOUT:-1800}
runlen=${IQ_RUN:-6}
case $runlen in '' | *[!0-9]*) die "IQ_RUN is a number" ;; esac
[ "$runlen" -ge 2 ] && [ "$runlen" -le 16 ] || die "IQ_RUN is from 2 to 16"
case $cap in '' | *[!0-9]*) die "IQ_CAP is a number" ;; esac
[ "$cap" -ge 2 ] && [ "$cap" -le 64 ] || die "IQ_CAP is from 2 to 64"
case $seed in '' | *[!0-9]*) die "IQ_SEED is a number" ;; esac
case $timeout in '' | *[!0-9]*) die "IQ_TIMEOUT is a number of seconds" ;; esac
[ "$timeout" -ge 60 ] && [ "$timeout" -le 86400 ] || die "IQ_TIMEOUT is from 60 to 86400 seconds"
[ -x release/quake2 ] || die "no release/quake2 (make)"
[ -f release/ref_metal.dylib ] || die "no release/ref_metal.dylib (make ref_metal)"

mkdir -p "$OUT" || die "cannot make $OUT"
OUT=$(cd "$OUT" && pwd -P) || die "cannot enter $OUT"
case $OUT in "$here" | "$here"/*) die "the output directory must be outside this repository" ;; esac
mkdir -p "${OUT:?}/logs" "${OUT:?}/cases" "${OUT:?}/plan" "${OUT:?}/frames" "${OUT:?}/masks" "${OUT:?}/scores" "${OUT:?}/stats" ||
	die "cannot make the output directories"
scratch=$(mktemp -d "${OUT:?}/scratch.XXXXXX") || die "cannot make a scratch directory"
cleanup() {
	[ -n "${scratch:-}" ] && [ -d "$scratch" ] && rm -rf "${scratch:?}"
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'cleanup; exit 130' INT
trap 'cleanup; exit 143' TERM HUP

. scripts/lib/supervise.sh
sv=$(sv_path) || die "no process supervisor"
# bound <seconds> <command...>
bound() {
	local s=$1
	shift
	"$sv" --timeout "$s" --grace 5 --name iqdrive -- "$@" < "${BOUND_IN:-/dev/null}"
}

fails=0
fail() {
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# the tools, built with the toolchain alone
cflags="-std=gnu99 -O1 -Wall -Wextra"
cc $cflags -DYQ2OSTYPE='"test"' -DYQ2ARCH='"test"' -iquote tests/refrecord -c -o "${scratch:?}/refrecord.o" src/client/vid/refrecord.c ||
	die "src/client/vid/refrecord.c does not build"
cc $cflags -DYQ2OSTYPE='"test"' -DYQ2ARCH='"test"' -iquote tests/refrecord -o "${scratch:?}/iqcases" tests/refrecord/iqcases.c \
	"${scratch:?}/refrecord.o" -lm || die "tests/refrecord/iqcases.c does not build"
sh scripts/pins/build-tool.sh "${scratch:?}/imgq" scripts/pins/imgq.c || die "scripts/pins/imgq.c does not build"
sh scripts/pins/build-tool.sh "${scratch:?}/framediff" scripts/pins/framediff.c || die "scripts/pins/framediff.c does not build"
iqcases=${scratch:?}/iqcases
imgq=${scratch:?}/imgq
framediff=${scratch:?}/framediff
plan=scripts/pins/iqplan.sh

# record <scenario> <demo or ""> <every> <log name>: sets REC_DIR
REC_DIR=
record() {
	local s=$1 d
	record_run "$@" && return 0
	# a failed record leaves its incomplete directory (up to about 635 MB): removed, inside the store only
	REC_DIR=
	for d in "${OUT:?}/store/$s/metal"/*/; do
		[ -d "$d" ] || continue
		[ -f "${d}complete" ] || rm_record "${d%/}"
	done
	return 1
}
record_run() {
	local s=$1 demo=$2 every=$3 log="${OUT:?}/logs/rec-$4.log"
	REC_DIR=
	(
		export BENCH_LOCK=0 PINS_STORE="${OUT:?}/store" PINS_SEED="$seed" PINS_EVERY="$every" PINS_TIMEOUT="$timeout"
		unset PINS_DEMO
		[ -z "$demo" ] || export PINS_DEMO="$demo"
		bound $((timeout + 300)) scripts/pins.sh record metal "$s" --replace
	) > "$log" 2>&1 || return 1
	REC_DIR=$(sed -n 's/^recorded [0-9]* frames: //p' "$log" | tail -n 1)
	[ -n "$REC_DIR" ] && [ -d "$REC_DIR" ] || return 1
	# the directory comes from a log line: it must be inside the store before anything is removed in it
	under_store "$REC_DIR" || return 1
}

# under_store <path>: the path is inside this run's store (no '..'), the check before any rm of a record's directory
under_store() {
	case $1 in
		*..*) return 1 ;;
		"${OUT:?}"/store/?*) return 0 ;;
		*) return 1 ;;
	esac
}
# rm_record <directory>: remove a record's directory, only inside the store
rm_record() {
	if under_store "$1"; then
		rm -rf "${1:?}"
	else
		fail "refusing to remove $1: it is not inside $OUT/store"
	fi
}

# the water demo is made by the operator, not here: pins.sh writes it beside the binary, outside the output directory
[ -f release/baseq2/demos/water.dm2 ] || die "release/baseq2/demos/water.dm2 is missing; make it first with: scripts/pins.sh make-demo water"

{
	echo "commit $(git rev-parse --short=12 HEAD)"
	echo "seed $seed cap $cap run $runlen timeout $timeout"
	echo "scenarios iq-ref iq-c iq-a iq-a-half iq-e iq-h iq-b iq-mask-mat iq-mask-region iq-mask-depth"
} > "${OUT:?}/run.txt"

modes=
cands=
total_frames=0
for set in demo water; do
	demo=
	probe=rt-shadows
	if [ "$set" = water ]; then
		demo=water.dm2
		probe=rt-water
	fi

	# 1. the probe: its trace gives the cases, its log the GPU's modes
	if ! record "$probe" "$demo" 30 "probe-$set"; then
		fail "the probe record of $probe failed (logs/rec-probe-$set.log)"
		continue
	fi
	probedir=$REC_DIR
	if ! bound 120 "$iqcases" "$probedir/trace.q2r" > "${OUT:?}/cases/$set.txt" 2> "${OUT:?}/logs/iqcases-$set.err"; then
		fail "iqcases refused the trace of $probe (logs/iqcases-$set.err)"
		continue
	fi
	ndemo=$(sed -n 's/^iqcases: .*: \([0-9][0-9]*\) demo frames.*/\1/p' "${OUT:?}/cases/$set.txt" | head -n 1)
	[ -n "$ndemo" ] || { fail "iqcases printed no demo frame count for $set"; continue; }
	# the demo's step, from the first and last times and the frame count in cases/<set>.txt: the mean step, rounded,
	# is what iqplan.sh frames maps replay frames to demo frames with (it is 100 ms for the demos of this program)
	read -r t0 t1 < <(sed -n 's/^iqcases: .*: [0-9][0-9]* demo frames, \([0-9][0-9]*\)\.\.\([0-9][0-9]*\) ms.*/\1 \2/p' "${OUT:?}/cases/$set.txt" | head -n 1)
	if [ -z "${t0:-}" ] || [ -z "${t1:-}" ] || [ "$ndemo" -lt 2 ] || [ "$t1" -le "$t0" ]; then
		fail "cases/$set.txt has no first and last time for $ndemo demo frames"
		continue
	fi
	step=$(((t1 - t0 + (ndemo - 1) / 2) / (ndemo - 1)))
	if [ "$step" -lt 1 ] || [ "$step" -gt 1000 ]; then
		fail "the demo step of $set is $step ms (first $t0, last $t1, $ndemo frames): not between 1 and 1000"
		continue
	fi
	if [ -z "$modes" ]; then
		modes=$(sed -n 's/.*r_metalfx_modes \([0-9][0-9]*\)).*/\1/p' "$probedir/engine.log" | head -n 1)
		[ -n "$modes" ] || die "the probe's engine.log has no r_metalfx_modes line: the renderer was not ref_metal, or it did not start"
		bound 60 bash "$plan" candidates "$modes" > "${OUT:?}/plan/candidates.txt" || die "iqplan refused r_metalfx_modes $modes"
		cands=$(sed -n 's/^run //p' "${OUT:?}/plan/candidates.txt" | tr '\n' ' ')
		{
			echo "r_metalfx_modes $modes"
			sed 's/^/candidate /' "${OUT:?}/plan/candidates.txt"
		} >> "${OUT:?}/run.txt"
	fi
	under_store "$probedir" || die "the probe record $probedir is not inside $OUT/store"
	rm -f "${probedir:?}"/*.tga

	# 2. the reference, first: its r_rt_stats 2 lines name the disocclusion case (TASK246 slice 2), which the plan takes
	if ! record iq-ref "$demo" 1 "iq-ref-$set"; then
		fail "the record of iq-ref on $set failed (logs/rec-iq-ref-$set.log)"
		continue
	fi
	refdir=$REC_DIR
	n=$(ls "$refdir" | grep -c "^iq-ref-[0-9]*\.tga$")
	if [ "$n" != "$ndemo" ]; then
		fail "iq-ref on $set captured $n frames, the trace has $ndemo demo frames"
		rm_record "$refdir"
		continue
	fi
	grep -E '^ref_metal: (metal_stats: [0-9]+ frames, |rt [a-z ]+: frame [0-9]+: )' "$refdir/engine.log" > "${OUT:?}/logs/ref-$set-stats.log"
	# the effect the set's probe scenario traces: rt-shadows the shadows, rt-water the water reflections
	eff=shadows
	[ "$set" = water ] && eff=water
	cat "${OUT:?}/cases/$set.txt" "${OUT:?}/logs/ref-$set-stats.log" > "${scratch:?}/dis-in.txt"
	dis_ok=1
	for rate in 60 120; do
		BOUND_IN="${scratch:?}/dis-in.txt" bound 60 bash "$plan" disocclusion "$rate" "$eff" "$step" \
			> "${OUT:?}/cases/$set-$rate-disocclusion.txt" 2> "${scratch:?}/dis.err" || {
			fail "iqplan refused the disocclusion case of $set at $rate: $(head -n 1 "${scratch:?}/dis.err")"
			dis_ok=0
		}
	done
	if [ "$dis_ok" != 1 ]; then
		rm_record "$refdir"
		continue
	fi
	{
		echo "set $set: effect $eff (the effect $probe traces), the share above iqcases's disocclusion-reject-pct"
		cat "${OUT:?}/cases/$set-60-disocclusion.txt" "${OUT:?}/cases/$set-120-disocclusion.txt"
		grep -q '^iqplan disocclusion .* lines=0 ' "${OUT:?}/cases/$set-60-disocclusion.txt" &&
			echo "set $set: no rt $eff line of the reference carries a rejected count, so the case names no frame"
		# the other passes with a counted history, for comparison only: not the case
		for e in shadows ao; do
			[ "$e" = "$eff" ] && continue
			BOUND_IN="${scratch:?}/dis-in.txt" bound 60 bash "$plan" disocclusion 60 "$e" "$step" 2> /dev/null |
				sed -n "s/^iqplan disocclusion /set $set: for comparison, not the case: /p"
		done
	} >> "${OUT:?}/disocclusion.txt"

	# 3. the frames
	for rate in 60 120; do
		cat "${OUT:?}/cases/$set.txt" "${OUT:?}/cases/$set-$rate-disocclusion.txt" > "${scratch:?}/plan-in.txt"
		BOUND_IN="${scratch:?}/plan-in.txt" bound 60 bash "$plan" frames "$rate" "$cap" "$step" > "${OUT:?}/plan/$set-$rate.txt" ||
			{ fail "iqplan refused the cases of $set at $rate"; rm_record "$refdir"; continue 2; }
		# the runs of consecutive demo frames, for stability and event response (TASK246), scored like the other cases
		BOUND_IN="${OUT:?}/cases/$set.txt" bound 60 bash "$plan" runs "$rate" "$runlen" "$step" >> "${OUT:?}/plan/$set-$rate.txt" ||
			{ fail "iqplan refused the runs of $set at $rate"; rm_record "$refdir"; continue 2; }
	done
	awk '{ print $3 }' "${OUT:?}/plan/$set-60.txt" "${OUT:?}/plan/$set-120.txt" | sort -n -u > "${OUT:?}/plan/$set-frames.txt"
	if [ ! -s "${OUT:?}/plan/$set-frames.txt" ]; then
		fail "the frame plan of $set is empty (no case lists a frame): nothing is recorded for it"
		rm_record "$refdir"
		continue
	fi
	echo "set $set: $ndemo demo frames, step $step ms, $(wc -l < "${OUT:?}/plan/$set-frames.txt" | tr -d ' ') captured" >> "${OUT:?}/run.txt"

	# 4. the records: the reference (made above), each candidate that runs, the three masks
	for cfg in iq-ref $cands iq-mask-mat iq-mask-region iq-mask-depth; do
		if [ "$cfg" = iq-ref ]; then
			d=$refdir
		elif ! record "$cfg" "$demo" 1 "$cfg-$set"; then
			fail "the record of $cfg on $set failed (logs/rec-$cfg-$set.log)"
			continue
		else
			d=$REC_DIR
		fi
		n=$(ls "$d" | grep -c "^$cfg-[0-9]*\.tga$")
		if [ "$n" != "$ndemo" ]; then
			fail "$cfg on $set captured $n frames, the trace has $ndemo demo frames"
			rm_record "$d"
			continue
		fi
		mkdir -p "${OUT:?}/frames/$set/$cfg"
		while read -r i; do
			f=$d/$cfg-$(printf '%06d' "$i").tga
			if [ -f "$f" ]; then
				cp "$f" "${OUT:?}/frames/$set/$cfg/$i.tga" || fail "cannot copy $f"
				total_frames=$((total_frames + 1))
			else
				fail "$cfg on $set has no frame $i"
			fi
		done < "${OUT:?}/plan/$set-frames.txt"
		# 6. what ran
		grep 'metal_stats: metalfx' "$d/engine.log" 2> /dev/null | sed 's/^[^:]*: //' | sort | uniq -c > "${OUT:?}/stats/$set-$cfg.txt"
		# a candidate under a scaler prints its metal_stats line on a view that resets and on every few; none means the scaler
		# did not run under that name. C, E and the reference run no scaler (r_metalfx 0) and print none.
		case $cfg in
			iq-a | iq-a-half | iq-h | iq-b)
				[ -s "${OUT:?}/stats/$set-$cfg.txt" ] || fail "$cfg on $set: engine.log has no metal_stats: metalfx line, so what ran is unknown (logs/rec-$cfg-$set.log)"
				;;
		esac
		rm_record "$d"
	done

	# 5. the regions of each planned frame, from the masks (scripts/pins/iqmask.sh: a mask imgq refuses fails the run)
	mdir=${OUT:?}/masks/$set
	mkdir -p "${mdir:?}"
	while read -r i; do
		mat=${OUT:?}/frames/$set/iq-mask-mat/$i.tga
		reg=${OUT:?}/frames/$set/iq-mask-region/$i.tga
		p=$mdir/$i
		if [ ! -f "$mat" ] || [ ! -f "$reg" ]; then
			fail "$set frame $i: no mask source frame (iq-mask-mat or iq-mask-region)"
			continue
		fi
		bound 900 bash scripts/pins/iqmask.sh "$imgq" "$mat" "$reg" "$p" "${scratch:?}/mask.err" 2> "${scratch:?}/iqmask.err" ||
			fail "the masks of $set frame $i failed (a region is missing from its scores): $(tr '\n' ' ' < "${scratch:?}/iqmask.err" | cut -c1-300)"
	done < "${OUT:?}/plan/$set-frames.txt"

	for rate in 60 120; do
		for cand in $cands; do
			sc=${OUT:?}/scores/$set-$rate-$cand.txt
			: > "$sc"
			while read -r c k i; do
				ref=${OUT:?}/frames/$set/iq-ref/$i.tga
				cf=${OUT:?}/frames/$set/$cand/$i.tga
				if [ ! -f "$ref" ] || [ ! -f "$cf" ]; then
					echo "case=$c replay=$k demo=$i missing" >> "$sc"
					fail "$set $cand frame $i: no frame to score"
					continue
				fi
				margs=()
				for r in textured silhouettes water sky particles weapon; do
					[ -f "$mdir/$i-$r.tga" ] && margs+=(--mask "$r=$mdir/$i-$r.tga")
				done
				bound 120 "$imgq" "$ref" "$cf" ${margs[@]+"${margs[@]}"} 2> "${scratch:?}/imgq.err" | sed "s/^/case=$c replay=$k demo=$i /" >> "$sc" ||
					fail "imgq failed on $set $cand frame $i: $(head -n 1 "${scratch:?}/imgq.err")"
				bound 120 "$framediff" "$ref" "$cf" --threshold 1 --bad-threshold 1 2> "${scratch:?}/fd.err" | sed "s/^/case=$c replay=$k demo=$i framediff /" >> "$sc" ||
					fail "framediff failed on $set $cand frame $i: $(head -n 1 "${scratch:?}/fd.err")"
			done < "${OUT:?}/plan/$set-$rate.txt"
		done
	done
done

echo "frames kept $total_frames, failures $fails" >> "${OUT:?}/run.txt"
echo "$me: $total_frames frames kept, $fails failures, output in $OUT"
[ "$fails" -eq 0 ] && _ok=1
