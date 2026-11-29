#!/bin/bash
# The candidate runs of the image-quality program (TASK110 slice 3b; docs/runbook/TASK110.md, "Slice 3b";
# docs/plans/metal-raytracing-design.md, section 2).
#
#   scripts/iqdrive.sh <output directory>
#
# Needs the client and ref_metal built (make), the game data (PINS_BASEDIR, a directory holding baseq2/), a GPU
# and a free display. It is a local run: the frames come from the game data and stay in <output directory>, which
# lies outside this repository (scripts/pins.sh refuses a store inside a git work tree). Nothing is written
# anywhere else but the scratch directory inside it, removed on exit.
#
# For each of two sets of cases, the demo (the traces of rt-shadows on demo1.dm2: still, moving, fast turns, muzzle
# flashes, lightstyle changes) and the water (rt-water on water.dm2), it:
#   1. records the set's probe scenario through scripts/pins.sh, reads its trace with tests/refrecord/iqcases and
#      the GPU's r_metalfx_modes from its engine.log;
#   2. asks scripts/pins/iqplan.sh which frames each case captures at 60 and at 120 replay frames a second, and
#      which candidates this GPU runs (E on every GPU, A, A at 0.5 and H where it has r_metalfx 2, B where it has 3,
#      D recorded as absent);
#   3. records the reference (iq-ref), each candidate that runs (iq-a, iq-a-half, iq-e, iq-h, iq-b) and the three
#      masks (iq-mask-mat, iq-mask-region, iq-mask-depth) through scripts/pins.sh on the same demo, seeded, with
#      every frame captured (PINS_EVERY=1), keeps only the planned frames and removes the rest;
#   4. makes the regions from the masks (imgq --matmask and --edge: textured surfaces, silhouettes, water, sky,
#      particles and the view weapon) and runs imgq and framediff of each candidate's frame against the reference's;
#   5. records what ran, from the metal_stats lines of each candidate's engine.log.
#
# Environment: PINS_BASEDIR (required); IQ_CAP, the most frames a case captures at a rate (default 8); IQ_SEED, the
# pins seed (default 1); IQ_TIMEOUT, seconds a record may take (default 1800). Every external program runs under the
# process supervisor with a bound: a record at IQ_TIMEOUT + 300 s, imgq, framediff and the readers at 120 s.
#
# Output, under <output directory>:
#   run.txt                      what ran: the commit, the modes, the candidates run, skipped and absent, the settings
#   cases/<set>.txt              iqcases's output for the set's trace
#   plan/<set>-<rate>.txt        "<case> <replay frame> <demo frame>", iqplan's captured frames at the rate
#   frames/<set>/<config>/<demo frame>.tga   the planned frames of each configuration
#   masks/<set>/<demo frame>-<region>.tga    the region masks of each planned frame
#   scores/<set>-<rate>-<candidate>.txt      per planned frame: the imgq lines and the framediff line
#   stats/<set>-<config>.txt     the metal_stats lines of the configuration's run, counted
#   disocclusion.txt             what the reference's log says about RT7's rejections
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
trap cleanup EXIT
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
cc -std=c99 -O2 -o "${scratch:?}/imgq" scripts/pins/imgq.c -lm || die "scripts/pins/imgq.c does not build"
cc -O2 -o "${scratch:?}/framediff" scripts/pins/framediff.c -lm || die "scripts/pins/framediff.c does not build"
iqcases=${scratch:?}/iqcases
imgq=${scratch:?}/imgq
framediff=${scratch:?}/framediff
plan=scripts/pins/iqplan.sh

# record <scenario> <demo or ""> <every> <log name>: sets REC_DIR
REC_DIR=
record() {
	local s=$1 demo=$2 every=$3 log="${OUT:?}/logs/rec-$4.log"
	REC_DIR=
	(
		export BENCH_LOCK=0 PINS_STORE="${OUT:?}/store" PINS_SEED="$seed" PINS_EVERY="$every" PINS_TIMEOUT="$timeout"
		unset PINS_DEMO
		[ -z "$demo" ] || export PINS_DEMO="$demo"
		bound $((timeout + 300)) scripts/pins.sh record metal "$s" --replace
	) > "$log" 2>&1 || return 1
	REC_DIR=$(sed -n 's/^recorded [0-9]* frames: //p' "$log" | tail -n 1)
	[ -n "$REC_DIR" ] && [ -d "$REC_DIR" ]
}

# the water demo, made once by pins.sh when the game directory has none
if [ ! -f release/baseq2/demos/water.dm2 ]; then
	(export BENCH_LOCK=0; bound 900 scripts/pins.sh make-demo water) > "${OUT:?}/logs/make-demo.log" 2>&1 || die "pins.sh make-demo water failed (see logs/make-demo.log)"
fi

{
	echo "commit $(git rev-parse --short=12 HEAD)"
	echo "seed $seed cap $cap timeout $timeout"
	echo "scenarios iq-ref iq-a iq-a-half iq-e iq-h iq-b iq-mask-mat iq-mask-region iq-mask-depth"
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
	rm -f "${probedir:?}"/*.tga

	# 2. the frames
	for rate in 60 120; do
		BOUND_IN="${OUT:?}/cases/$set.txt" bound 60 bash "$plan" frames "$rate" "$cap" > "${OUT:?}/plan/$set-$rate.txt" ||
			{ fail "iqplan refused the cases of $set at $rate"; continue 2; }
	done
	awk '{ print $3 }' "${OUT:?}/plan/$set-60.txt" "${OUT:?}/plan/$set-120.txt" | sort -n -u > "${OUT:?}/plan/$set-frames.txt"
	echo "set $set: $ndemo demo frames, $(wc -l < "${OUT:?}/plan/$set-frames.txt" | tr -d ' ') captured" >> "${OUT:?}/run.txt"

	# 3. the records: the reference, each candidate that runs, the three masks
	for cfg in iq-ref $cands iq-mask-mat iq-mask-region iq-mask-depth; do
		if ! record "$cfg" "$demo" 1 "$cfg-$set"; then
			fail "the record of $cfg on $set failed (logs/rec-$cfg-$set.log)"
			[ -z "$REC_DIR" ] || rm -rf "${REC_DIR:?}"
			continue
		fi
		d=$REC_DIR
		n=$(ls "$d" | grep -c "^$cfg-[0-9]*\.tga$")
		if [ "$n" != "$ndemo" ]; then
			fail "$cfg on $set captured $n frames, the trace has $ndemo demo frames"
			rm -rf "${d:?}"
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
		# 5. what ran
		grep 'metal_stats: metalfx' "$d/engine.log" 2> /dev/null | sed 's/^[^:]*: //' | sort | uniq -c > "${OUT:?}/stats/$set-$cfg.txt"
		if [ "$cfg" = iq-ref ]; then
			{
				echo "set $set: engine.log lines naming RT7's rejections: $(grep -ci 'reject' "$d/engine.log" 2> /dev/null || true)"
				echo "r_rt_stats prints resets and upsample fallbacks, no per-frame rejection count: the disocclusion frames are not named here"
			} >> "${OUT:?}/disocclusion.txt"
		fi
		rm -rf "${d:?}"
	done

	# 4. the regions of each planned frame, from the masks
	mdir=${OUT:?}/masks/$set
	mkdir -p "${mdir:?}"
	while read -r i; do
		mat=${OUT:?}/frames/$set/iq-mask-mat/$i.tga
		reg=${OUT:?}/frames/$set/iq-mask-region/$i.tga
		p=$mdir/$i
		if [ -f "$mat" ]; then
			bound 120 "$imgq" --matmask "$mat" "$p-solid.tga" 1,2 2> /dev/null || rm -f "$p-solid.tga"
			bound 120 "$imgq" --matmask "$mat" "$p-water.tga" 3 2> /dev/null || rm -f "$p-water.tga"
			bound 120 "$imgq" --matmask "$mat" "$p-sky.tga" 4 2> /dev/null || rm -f "$p-sky.tga"
			bound 120 "$imgq" --edge "$mat" "$p-silhouettes.tga" 2> /dev/null || rm -f "$p-silhouettes.tga"
			if [ -f "$p-solid.tga" ] && [ -f "$p-silhouettes.tga" ]; then
				bound 120 "$imgq" --minus "$p-solid.tga" "$p-silhouettes.tga" "$p-textured.tga" 2> /dev/null || rm -f "$p-textured.tga"
			fi
		fi
		if [ -f "$reg" ]; then
			bound 120 "$imgq" --matmask "$reg" "$p-particles.tga" 5 2> /dev/null || rm -f "$p-particles.tga"
			bound 120 "$imgq" --matmask "$reg" "$p-weapon.tga" 6 2> /dev/null || rm -f "$p-weapon.tga"
		fi
		rm -f "$p-solid.tga"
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
[ "$fails" -eq 0 ]
