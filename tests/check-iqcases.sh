#!/bin/sh
# Invariant (TASK110 slice 2): tests/refrecord/iqcases.c, the case reader of
# the design's image-quality program (section 2 of
# docs/plans/metal-raytracing-design.md; docs/runbook/TASK110.md, "Slice 2:
# the cases, picked from the traces"), names the frames it says it names.
#
# (a) The reader and its host test, tests/refrecord/iqcases-test.c, build
#     with the toolchain alone (cc, no install) against the real
#     src/client/vid/refrecord.c, with no warning, and every case of the
#     test passes. The test writes its traces through the real recorder and
#     holds each rule at its boundary: the still frame at demo frame 30 and
#     the origin's part of the view change, a turn of exactly 5 degrees a
#     1/60 s (not fast) and one of 31 degrees a server frame (fast), the yaw
#     across 180 / -180, a dlight exactly 64 units from the view (a flash)
#     and 65 (none), the same light at another radius (a new one), a
#     lightstyle change in any channel of any style after the style held its
#     value 1000 ms of demo time (999 is not enough, twelve demo frames
#     inside 999 ms are not either, one demo frame of 1000 ms is, and a style
#     that changes on every frame never counts), the replay frames inside a
#     fast turn and the replay frame that holds an event at 60 and 120 Hz, an
#     event on the last demo frame between two replay frames (in no replay
#     frame), an empty case printed as empty, the thresholds, a trace with no
#     demo frame, and the refusals: a truncated trace, junk, half a trace, a
#     clock that runs backwards, a view origin, a view angle, a dlight
#     origin, a dlight colour, a lightstyle's white or its green that is not
#     a number, a time before 0 or after REFREC_REPLAY_MAX_TIME, and no file.
# (b) The command line: a trace prints its cases and exits 0 (cli-ok), a
#     trace it refuses exits 1 with its message (cli-refused), and a wrong
#     argument count exits 2 (cli-usage).
# (c) Each mutant below, a copy of iqcases.c with one rule or guard broken,
#     must still build and be refused by the case its line names: that case
#     prints FAIL. A mutant whose test crashes or reaches the bound before
#     its case prints FAIL is not refused, and fails the check. Each
#     mutant's target text occurs exactly once in iqcases.c, so a mutant
#     never lands on another line than the one it means, and a target
#     edited away fails here.
#
# Every program runs under the process supervisor (scripts/lib/supervise.sh)
# with a bound of 60 s. On the tree's own source a host test that crashes
# or reaches the bound (any exit status but 0 or 1) prints "STOPPED
# <status>", which fails the check, as its cases that never ran do.
#
# Usage: tests/check-iqcases.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
me=check-iqcases
export LC_ALL=C

fail=0
bad() {
	printf '%s: %s\n' "$me" "$*"
	fail=1
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/iqcases.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor"; exit 1; }

# bounded <command...>: the command under a 60 s bound; status 124 at the bound
bounded() {
	"$sv" --timeout 60 --grace 2 --name iqcases -- "$@"
}

SRC=$root/tests/refrecord/iqcases.c
TEST=$root/tests/refrecord/iqcases-test.c
CFLAGS="-std=gnu99 -O1 -Wall -Wextra"

# cc_ <args...>: cc with the flags and the two names common.h needs from the
# build; -iquote resolves the reader's "../../src/..." include for a mutant
# copy outside the tree too
cc_() {
	# shellcheck disable=SC2086
	cc $CFLAGS -DYQ2OSTYPE='"test"' -DYQ2ARCH='"test"' -iquote "$root/tests/refrecord" "$@"
}

# the recorder is never mutated: one object for every build
cc_ -c -o "${tmp:?}/refrecord.o" "$root/src/client/vid/refrecord.c" ||
	{ echo "$me: src/client/vid/refrecord.c does not build"; exit 1; }

# suite <source> <dir>: builds the reader and the test from <source> in
# <dir> and runs (a) and (b); prints "ok <case>" or "FAIL <case>" lines,
# "warning" when the build warns, "STOPPED <status>" when the host test
# crashes or reaches the bound, and "BUILD-FAIL" when either does not build
suite() {
	s=$1
	d=$2
	mkdir -p "${d:?}/run" || return 1
	if ! cc_ -o "${d:?}/iqcases" "$s" "${tmp:?}/refrecord.o" -lm 2> "${d:?}/build.log" ||
		! cc_ -DIQCASES_NO_MAIN -include "$s" -o "${d:?}/iqcases-test" "$TEST" "${tmp:?}/refrecord.o" -lm 2>> "${d:?}/build.log"; then
		echo BUILD-FAIL
		return 0
	fi
	grep -q 'warning:' "${d:?}/build.log" && echo "warning"
	trc=0
	bounded "${d:?}/iqcases-test" "${d:?}/run" > "${d:?}/test.out" 2> /dev/null || trc=$?
	grep -E '^(ok|FAIL) ' "${d:?}/test.out"
	case $trc in 0 | 1) ;; *) echo "STOPPED $trc" ;; esac
	q="${d:?}/iqcases"

	# the test leaves its traces in run/: one read, one refused
	rc=0
	bounded "$q" "${d:?}/run/turn.q2r" > "${d:?}/cli.out" 2> /dev/null || rc=$?
	if [ "$rc" = 0 ] && grep -q '^iqcases rate=60 case=turn count=12 frames=7\.\.12,19\.\.24$' "${d:?}/cli.out" &&
		[ "$(grep -c '^iqcases rate=[a-z0-9]* case=' "${d:?}/cli.out")" = 18 ]; then
		echo "ok cli-ok"
	else
		echo "FAIL cli-ok"
	fi

	rc=0
	bounded "$q" "${d:?}/run/truncated.q2r" > /dev/null 2> "${d:?}/err" || rc=$?
	if [ "$rc" = 1 ] && grep -q 'REFREC_FLAG_TRUNCATED' "${d:?}/err"; then echo "ok cli-refused"; else echo "FAIL cli-refused"; fi

	u=0
	for args in "" "${d:?}/run/turn.q2r ${d:?}/run/turn.q2r"; do
		rc=0
		# shellcheck disable=SC2086
		bounded "$q" $args > /dev/null 2>&1 || rc=$?
		[ "$rc" = 2 ] || u=1
	done
	if [ "$u" = 0 ]; then echo "ok cli-usage"; else echo "FAIL cli-usage"; fi
}

# (a) and (b) on the tree's own source
suite "$SRC" "${tmp:?}/clean" > "${tmp:?}/clean.out"
cases=$(grep -c '^ok ' "${tmp:?}/clean.out")
if grep -v '^ok ' "${tmp:?}/clean.out" | grep -q .; then
	grep -v '^ok ' "${tmp:?}/clean.out" | sed "s/^/$me: /"
	bad "the reader or its host test fails, or warns, on the tree's own source"
fi
[ "$cases" = 30 ] || bad "$cases cases passed, not the 30 of the test and the command line (one did not run, or a case was added without this count)"

# (c) mutant <name> <case> <target> <replacement>: iqcases.c with the one
# occurrence of <target> replaced, refused by <case>
mutants=0
names=" "
mutant() {
	name=$1 want=$2
	case $names in *" $name "*) bad "the mutant $name is named twice" ;; esac
	names="$names$name "
	grep -q "^ok $want\$" "${tmp:?}/clean.out" || bad "the mutant $name names $want, which is no passing case"
	mkdir -p "${tmp:?}/m-$name" || exit 1
	n=0
	FROM=$3 TO=$4 awk '
		BEGIN { f = ENVIRON["FROM"]; t = ENVIRON["TO"]; n = 0 }
		{
			line = $0; out = ""
			while ((i = index(line, f)) > 0) {
				n++; out = out substr(line, 1, i - 1) t; line = substr(line, i + length(f))
			}
			print out line
		}
		END { exit n == 1 ? 0 : 4 }' "$SRC" > "${tmp:?}/m-$name/iqcases.c" || n=$?
	if [ "$n" != 0 ]; then
		bad "the target of the mutant $name does not occur exactly once in tests/refrecord/iqcases.c: $3"
		return
	fi
	suite "${tmp:?}/m-$name/iqcases.c" "${tmp:?}/m-$name" > "${tmp:?}/m-$name.out"
	if grep -q '^BUILD-FAIL$' "${tmp:?}/m-$name.out"; then
		bad "the mutant $name does not build, so no case refuses it"
	elif grep -q -E "^FAIL $want(:|\$)" "${tmp:?}/m-$name.out"; then
		mutants=$((mutants + 1))
		printf '%s: mutant %s refused: %s\n' "$me" "$name" "$(grep -m 1 -E "^FAIL $want(:|\$)" "${tmp:?}/m-$name.out" | cut -c 1-160)"
	elif ! grep -q "^ok $want\$" "${tmp:?}/m-$name.out"; then
		bad "the mutant $name stopped the test before its case $want printed FAIL ($(grep -m 1 '^STOPPED' "${tmp:?}/m-$name.out" || echo 'no ok and no FAIL')), so no case refused it"
	else
		bad "the mutant $name is not refused by the case $want"
	fi
}

# the still frame
mutant still-from still-frame30 'n >= IQC_STILL_FROM &&' 'n >= IQC_STILL_FROM - 1 &&'
mutant still-first still-frame30 'f->change < best' 'f->change <= best'
mutant still-origin still-origin 'sqrt(dx * dx + dy * dy + dz * dz) +' ''
mutant still-held still-frame30 'k = rt ? IQC_Held(off, n, (size_t)still, last) : still;' 'k = still;'
# fast turns
mutant turn-threshold turn-boundary 'fabs(dyaw) * 1000 > IQC_TURN_DEG' 'fabs(dyaw) * 1000 >= IQC_TURN_DEG'
mutant turn-abs turn-boundary 'f->turn = fabs(dyaw) * 1000' 'f->turn = dyaw * 1000'
mutant turn-yaw turn-boundary 'rd->viewangles[1] - prevang[1]' 'rd->viewangles[0] - prevang[0]'
mutant wrap-high turn-wrap 'if (d > 180)' 'if (0)'
mutant wrap-low turn-wrap 'else if (d < -180)' 'else if (0)'
mutant turn-case turn-boundary 'if (!fr[i].turn)' 'if (!fr[i].flash)'
mutant turn-replay turn-boundary 'IQC_Add(&l, off[i - 1] / 1000 + 1,' 'IQC_Add(&l, off[i - 1] / 1000,'
mutant turn-step thresholds 'IQC_TURN_DEG * 60.0 / rt' 'IQC_TURN_DEG * 1.0'
# the replay rates
mutant rate moving '(fr[i].ms - fr[0].ms) * rt' '(fr[i].ms - fr[0].ms) * 60'
mutant rate-origin moving '(fr[i].ms - fr[0].ms) * rt' 'fr[i].ms * rt'
mutant replay-last moving 'last = n ? off[n - 1] / 1000 : -1;' 'last = n ? off[n - 1] / 1000 + 1 : -1;'
mutant held-next replay-held '(i + 1 == n || k * 1000 < off[i + 1])' '1'
mutant held-ceil replay-held '(off[i] + 999) / 1000' 'off[i] / 1000'
mutant held-last replay-last 'k <= last && ' ''
mutant demo-frames moving 'if (type != REC_RENDERFRAME)' 'if (0)'
# muzzle flashes
mutant flash-distance flash-boundary '<= IQC_FLASH_UNITS * IQC_FLASH_UNITS' '< IQC_FLASH_UNITS * IQC_FLASH_UNITS'
mutant flash-z flash-boundary '+ lz * lz' '+ 0 * lz'
mutant flash-view flash-boundary '(double)d->origin[0] - rd->vieworg[0]' '(double)d->origin[0]'
mutant flash-absent flash-boundary '!IQC_Present(prevdl, nprevdl, d)' '1'
mutant flash-colour flash-boundary '!memcmp(prev[j].color, d->color, sizeof(d->color))' '1'
mutant flash-origin flash-boundary '!memcmp(prev[j].origin, d->origin, sizeof(d->origin))' '1'
mutant flash-radius flash-boundary 'prev[j].intensity == d->intensity' '1'
mutant flash-held flash-boundary 'k = rt ? IQC_Held(off, n, i, last) : (int64_t)i;' 'k = (int64_t)i;'
# lightstyles
mutant style-rgb lightstyle 'if (a->rgb[k] != b->rgb[k])' 'if (0)'
mutant style-green lightstyle 'k < 3; k++)' 'k < 3; k += 2)'
mutant style-white lightstyle 'return a->white != b->white;' 'return 0;'
mutant style-held lightstyle-held 'f->ms - from[s] >= IQC_STYLE_HELD_MS' 'f->ms - from[s] > IQC_STYLE_HELD_MS'
mutant style-held-short lightstyle-held-ms 'f->ms - from[s] >= IQC_STYLE_HELD_MS' 'f->ms - from[s] >= IQC_STYLE_HELD_MS - 1'
mutant style-any lightstyle-held 'if (f->ms - from[s] >= IQC_STYLE_HELD_MS)' 'if (1)'
mutant style-reset lightstyle-held 'from[s] = f->ms;' ''
mutant style-since lightstyle-held 'f->ms - from[s] >=' 'f->ms - fr[n - 1].ms >='
mutant style-from-first lightstyle-held 'from[j] = f->ms;' 'from[j] = 0;'
mutant style-all lightstyle 's < MAX_LIGHTSTYLES;' 's < MAX_LIGHTSTYLES - 1;'
# an empty case
mutant empty-word empty-case 'fprintf(out, "empty");' 'fprintf(out, "0");'
# the guards
mutant truncated refuse-truncated 'if (h.flags & REFREC_FLAG_TRUNCATED)' 'if (0)'
mutant layout refuse-half ' || !RefRec_CheckLayout(&h, len, NULL)' ''
mutant backwards refuse-backwards 'if (dt < 0)' 'if (0)'
mutant finite refuse-nonfinite '!IQC_Finite3(rd->vieworg) ||' ''
mutant angles-finite refuse-nonfinite-angle '!IQC_Finite3(rd->viewangles) ||' ''
mutant dlight-origin-finite refuse-nonfinite-dlight-origin '!IQC_Finite3(frame.dlights[j].origin) ||' ''
mutant dlight-colour-finite refuse-nonfinite-dlight-colour ' || !IQC_Finite3(frame.dlights[j].color)' ''
mutant time-low refuse-negative-time 't >= 0 && t <=' 't <='
mutant time-high refuse-late-time ' && t <= REFREC_REPLAY_MAX_TIME)' ')'
mutant style-white-finite refuse-nonfinite-style ' || !isfinite(rd->lightstyles[j].white)' ''
mutant style-rgb-finite refuse-nonfinite-style-rgb '!IQC_Finite3(rd->lightstyles[j].rgb) || ' ''
mutant usage cli-usage 'if (argc != 2)' 'if (argc < 2)'

[ "$fail" = 0 ] || exit 1
echo "$me: OK ($cases cases pass; $mutants mutants, each refused by its own case)" && _ok=1
