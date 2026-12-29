#!/bin/sh
# Invariant (TASK110 slice 3b): scripts/pins/iqplan.sh, the decisions of the image-quality driver
# (scripts/iqdrive.sh; docs/runbook/TASK110.md, "Slice 3b"), makes the decisions it says it makes, and the
# scenarios of the program agree with it.
#
# (a) Cases on the tree's own iqplan.sh, each printing "ok <case>" or "FAIL <case>":
#     - which frames of a case are captured at each rate, from iqcases's output (f-*): the rate's own lines, the
#       replay frame's demo frame (the first demo frame at or after its time, at 60 and 120 and at another step),
#       the thinning of a long case to the cap (first and last kept, evenly spaced), the demo frame captured
#       once, an empty or pending case holding none, and the refusals (a count that does not match its list, a
#       range that does not rise, a rate, a cap, a list that is no list);
#     - which candidates run on this GPU, from r_metalfx_modes (c-*): C and E on every GPU, A, A at 0.5 and H on the
#       mode 4 alone, B on the mode 8 alone, D absent, and the refusals;
#     - which settings a mask capture forces (m-*): native scale, no curve, the G-buffer on and the view, for
#       each of the three masks;
#     - the scenarios (s-*): every scenario of the program sets the 2D layer apart, the three mask scenarios set
#       exactly what iqplan.sh says a mask forces, the reference sets the converged mode with no scaler (r_metalfx 0, r_metalfx_scale 1; the masks too), and each
#       candidate its own scaler mode, scale and effect scale (A: 2, 0, 1; A at 0.5: 2, 0.5, 1; C: 0, 1, 1; E: 0, 1, 0.5;
#       H: 2, 0.5, 0.5; B: 3, 0, 1).
#     - the disocclusion case (d-*, TASK246 slice 2): the frames whose RT7 rejection share in the effect's r_rt_stats 2
#       lines is above the share iqcases's thresholds line states (exactly it is not), each line's renderer frame mapped
#       to its captured frame by the capture's metal_stats line (the first for a readback count), the effect's own lines,
#       a count of 0 pixels never above, the replay frame at each rate, the case as "frames" takes and caps it, an effect
#       with no count naming none, and the refusals (no share, a rate, an effect, a step, a step that folds frames);
#       the reference scenario prints those lines (s-ref);
#     - the mask step (q-*), scripts/pins/iqmask.sh, against a stand-in imgq: a clean run makes the six masks, and an imgq
#       that exits 2 on a --matmask, an --edge or a --minus makes the step exit 1, name the region and imgq's line and
#       leave no mask of that region (it fails closed: a region never goes missing from the scores unseen).
# (b) Each mutant below, a copy of iqplan.sh (or of iqmask.sh) with one rule broken, must still run and be refused by the case its
#     line names: that case prints FAIL. Each mutant's target text occurs exactly once in iqplan.sh, so a mutant
#     never lands on another line than the one it means, and a target edited away fails here.
#
# The cases run under the process supervisor (scripts/lib/supervise.sh), one run of them a program, bounded at 60 s.
# IQPLAN_SRC names another iqplan.sh to hold the cases against (the red run of the slice's first commit); the
# mutants are made from the tree's own.
#
# Usage: tests/check-iqplan.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
me=check-iqplan
export LC_ALL=C

# ---- the cases: tests/check-iqplan.sh --cases <iqplan.sh> ----------------------------------------------------
if [ "${1:-}" = --cases ]; then
	plan=${2:?}
	iqmask=${IQMASK:-$root/scripts/pins/iqmask.sh}
	t=$(mktemp -d "${TMPDIR:-/tmp}/iqplan-cases.XXXXXX") || exit 1
	_ok=0
	trap '_rc=$?; rm -rf "${t:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	scen=$root/scripts/pins/scenarios

	# the sample of iqcases's output: three rate lines of one trace, and the two replay rates
	cat > "${t:?}/in" << 'EOF'
iqcases: x.q2r: 41 demo frames, 1000..5000 ms
iqcases thresholds still-from=30 turn-deg-per-60th=5 flash-units=64 style-held-ms=1000 disocclusion-reject-pct=10
iqcases rate=trace case=still count=1 frames=34
iqcases rate=trace case=moving count=41 frames=0..40
iqcases rate=60 replay-frames=241 turn-deg-per-frame=5.000
iqcases rate=60 case=still count=1 frames=204
iqcases rate=60 case=moving count=41 frames=0..40
iqcases rate=60 case=turn count=7 frames=7..12,19
iqcases rate=60 case=flash count=0 frames=empty
iqcases rate=60 case=lightstyle count=2 frames=132,168
iqcases rate=60 case=disocclusion count=pending frames=slice3
iqcases rate=120 replay-frames=481 turn-deg-per-frame=2.500
iqcases rate=120 case=still count=1 frames=408
iqcases rate=120 case=lightstyle count=1 frames=264
EOF
	P() { bash "$plan" "$@"; }
	# case <name> <expected file> <actual file>
	check() {
		if cmp -s "$2" "$3"; then echo "ok $1"; else
			echo "FAIL $1"
			echo "  expected: $(tr '\n' '|' < "$2" | cut -c1-300)" >&2
			echo "  actual:   $(tr '\n' '|' < "$3" | cut -c1-300)" >&2
		fi
	}
	# refused <name> <status wanted 1> <stderr must hold> <command...>
	refused() {
		n=$1 w=$2
		shift 2
		rc=0
		"$@" > "${t:?}/ro" 2> "${t:?}/re" || rc=$?
		if [ "$rc" = 1 ] && grep -q "$w" "${t:?}/re" && [ ! -s "${t:?}/ro" ]; then echo "ok $n"; else echo "FAIL $n"; fi
	}

	printf '%s\n' "still 204 34" "moving 0 0" "moving 1 1" "moving 7 2" "moving 13 3" "moving 19 4" "moving 25 5" "moving 31 6" \
		"moving 37 7" "turn 7 2" "turn 19 4" "lightstyle 132 22" "lightstyle 168 28" > "${t:?}/e60"
	P frames 60 100 < "${t:?}/in" > "${t:?}/a60" 2> /dev/null
	check f-60 "${t:?}/e60" "${t:?}/a60"

	printf '%s\n' "still 408 34" "lightstyle 264 22" > "${t:?}/e120"
	P frames 120 100 < "${t:?}/in" > "${t:?}/a120" 2> /dev/null
	check f-rate "${t:?}/e120" "${t:?}/a120"

	# the demo frame of a replay frame: ceil(k * 1000 / (rate * step))
	printf '%s\n' "iqcases rate=60 case=moving count=6 frames=0,6,7,12,13,360" > "${t:?}/d60"
	printf '%s\n' "moving 0 0" "moving 6 1" "moving 7 2" "moving 13 3" "moving 360 60" > "${t:?}/ed60"
	P frames 60 100 < "${t:?}/d60" > "${t:?}/ad60" 2> /dev/null
	check f-demo "${t:?}/ed60" "${t:?}/ad60"
	printf '%s\n' "iqcases rate=120 case=moving count=4 frames=0,12,13,24" > "${t:?}/d120"
	printf '%s\n' "moving 0 0" "moving 12 1" "moving 13 2" > "${t:?}/ed120"
	P frames 120 100 < "${t:?}/d120" > "${t:?}/ad120" 2> /dev/null
	check f-demo120 "${t:?}/ed120" "${t:?}/ad120"
	# another step: demo frames 200 ms apart
	P frames 60 100 200 < "${t:?}/d60" > "${t:?}/av" 2> /dev/null
	printf '%s\n' "moving 0 0" "moving 6 1" "moving 13 2" "moving 360 30" > "${t:?}/ev"
	check f-step "${t:?}/ev" "${t:?}/av"

	# one demo frame captured once, under the first replay frame that names it
	printf '%s\n' "iqcases rate=60 case=flash count=3 frames=7..9" > "${t:?}/dd"
	printf '%s\n' "flash 7 2" > "${t:?}/edd"
	P frames 60 100 < "${t:?}/dd" > "${t:?}/add" 2> /dev/null
	check f-dedupe "${t:?}/edd" "${t:?}/add"

	# a replay frame after the last demo frame is captured as the last one: the water trace (95 demo frames, 4300..13609
	# ms, step 99 rounded) at 120 Hz lists replay frame 1117, which ceil(1117 * 1000 / (120 * 99)) = 95 would name
	printf '%s\n' "iqcases: water.q2r: 95 demo frames, 4300..13609 ms" "iqcases rate=120 case=moving count=1118 frames=0..1117" > "${t:?}/wi"
	P frames 120 8 99 < "${t:?}/wi" > "${t:?}/aw" 2> /dev/null
	if [ "$(awk 'BEGIN { m = -1 } { if ($3 > m) m = $3 } END { print m }' "${t:?}/aw")" = 94 ] && [ "$(tail -n 1 "${t:?}/aw")" = "moving 1117 94" ]; then
		echo "ok f-last-demo"
	else
		echo "FAIL f-last-demo"
		echo "  actual: $(tr '\n' '|' < "${t:?}/aw" | cut -c1-300)" >&2
	fi

	# the cap: five of 41, the first and the last kept, evenly spaced (frames 0, 10, 20, 30, 40 of the list)
	printf '%s\n' "moving 0 0" "moving 10 2" "moving 20 4" "moving 30 5" "moving 40 7" > "${t:?}/ec"
	P frames 60 5 < "${t:?}/in" 2> /dev/null | grep '^moving ' > "${t:?}/ac"
	check f-cap "${t:?}/ec" "${t:?}/ac"
	# a case one frame over the cap is thinned, one at the cap is not
	printf '%s\n' "iqcases rate=60 case=moving count=6 frames=6,12,18,24,30,36" > "${t:?}/c6"
	printf '%s\n' "moving 6 1" "moving 12 2" "moving 18 3" "moving 24 4" "moving 36 6" > "${t:?}/ec6"
	P frames 60 5 < "${t:?}/c6" > "${t:?}/ac6" 2> /dev/null
	check f-cap-edge "${t:?}/ec6" "${t:?}/ac6"
	printf '%s\n' "moving 6 1" "moving 12 2" "moving 18 3" "moving 24 4" "moving 30 5" "moving 36 6" > "${t:?}/ec6w"
	P frames 60 6 < "${t:?}/c6" > "${t:?}/ac6w" 2> /dev/null
	check f-cap-whole "${t:?}/ec6w" "${t:?}/ac6w"

	# an empty or pending case holds none, whatever the rate (the sample's flash and disocclusion)
	rc=0
	P frames 60 100 < "${t:?}/in" > "${t:?}/fe" 2> /dev/null || rc=$?
	if [ "$rc" = 0 ] && ! grep -q '^flash \|^disocclusion ' "${t:?}/fe"; then echo "ok f-empty"; else echo "FAIL f-empty"; fi
	# the other rates' lines are not this rate's (the trace's and 120's lines never reach 60)
	if [ "$(P frames 60 100 < "${t:?}/in" 2> /dev/null | grep -c '^still ')" = 1 ]; then echo "ok f-only-rate"; else echo "FAIL f-only-rate"; fi

	printf '%s\n' "iqcases rate=60 case=turn count=3 frames=7..12" > "${t:?}/bc"
	refused f-refuse-count "count=3" P frames 60 100 < "${t:?}/bc"
	printf '%s\n' "iqcases rate=60 case=turn count=1 frames=12..7" > "${t:?}/br"
	refused f-refuse-range "does not rise" P frames 60 100 < "${t:?}/br"
	printf '%s\n' "iqcases rate=60 case=turn count=1 frames=x" > "${t:?}/bl"
	refused f-refuse-list "not a frame list" P frames 60 100 < "${t:?}/bl"
	refused f-refuse-rate "rate is 60 or 120" P frames 90 100 < "${t:?}/in"
	refused f-refuse-cap "cap is" P frames 60 1 < "${t:?}/in"
	refused f-refuse-step "step is" P frames 60 100 0 < "${t:?}/in"

	# the candidates
	printf '%s\n' "run iq-c" "run iq-e" "run iq-a" "run iq-a-half" "run iq-h" "run iq-b" "absent d r_metalfx_interp 1 reads 0" > "${t:?}/ca"
	P candidates 29 > "${t:?}/aca" 2> /dev/null
	check c-all "${t:?}/ca" "${t:?}/aca"
	printf '%s\n' "run iq-c" "run iq-e" "run iq-a" "run iq-a-half" "run iq-h" "skip iq-b r_metalfx 3 is not supported" \
		"absent d r_metalfx_interp 1 reads 0" > "${t:?}/c5"
	P candidates 5 > "${t:?}/ac5" 2> /dev/null
	check c-no3 "${t:?}/c5" "${t:?}/ac5"
	printf '%s\n' "run iq-c" "run iq-e" "skip iq-a r_metalfx 2 is not supported" "skip iq-a-half r_metalfx 2 is not supported" \
		"skip iq-h r_metalfx 2 is not supported" "skip iq-b r_metalfx 3 is not supported" \
		"absent d r_metalfx_interp 1 reads 0" > "${t:?}/c1"
	P candidates 3 > "${t:?}/ac1" 2> /dev/null
	check c-no2 "${t:?}/c1" "${t:?}/ac1"
	printf '%s\n' "run iq-c" "run iq-e" "skip iq-a r_metalfx 2 is not supported" "skip iq-a-half r_metalfx 2 is not supported" \
		"skip iq-h r_metalfx 2 is not supported" "run iq-b" "absent d r_metalfx_interp 1 reads 0" > "${t:?}/c9"
	P candidates 9 > "${t:?}/ac9" 2> /dev/null
	check c-only3 "${t:?}/c9" "${t:?}/ac9"
	if [ "$(P candidates 0 2> /dev/null | head -n 1)" = "run iq-c" ]; then echo "ok c-c0"; else echo "FAIL c-c0"; fi
	if [ "$(P candidates 0 2> /dev/null | tail -n 1)" = "absent d r_metalfx_interp 1 reads 0" ]; then echo "ok c-d"; else echo "FAIL c-d"; fi
	refused c-refuse-high "0 to 31" P candidates 32
	refused c-refuse-word "0 to 31" P candidates x

	# the masks
	for m in mat:3 region:7 depth:8; do
		printf '%s\n' "r_metalfx 0" "r_rt_gbuffer 1" "r_rt_gbuffer_scale 1" "r_hdr 0" "r_rt_gbuffer_show ${m#*:}" > "${t:?}/em"
		P mask "${m%%:*}" > "${t:?}/am" 2> /dev/null
		check "m-${m%%:*}" "${t:?}/em" "${t:?}/am"
	done
	refused m-refuse "mat, region or depth" P mask sky

	# the scenarios: the last set of a cvar in a file is the one that counts
	val() { awk -v c="$2" '$1 == "set" && $2 == c { v = $3 } END { print v }' "$1"; }
	ok=1
	for s in iq-ref iq-a iq-a-half iq-c iq-e iq-h iq-b iq-mask-mat iq-mask-region iq-mask-depth; do
		[ -f "$scen/$s.cfg" ] || { ok=0; continue; }
		[ "$(val "$scen/$s.cfg" r_hudscale)" = 0 ] && [ "$(val "$scen/$s.cfg" scr_centertime)" = 0 ] &&
			[ "$(val "$scen/$s.cfg" con_notifytime)" = -1 ] && [ "$(val "$scen/$s.cfg" crosshair)" = 0 ] || ok=0
	done
	if [ "$ok" = 1 ]; then echo "ok s-2d"; else echo "FAIL s-2d"; fi

	ok=1
	for m in mat region depth; do
		f=$scen/iq-mask-$m.cfg
		[ -f "$f" ] || { ok=0; continue; }
		P mask "$m" > "${t:?}/fm" 2> /dev/null || ok=0
		while read -r c v; do
			[ "$(val "$f" "$c")" = "$v" ] || ok=0
		done < "${t:?}/fm"
		# native scale stated, not left to the default
		[ "$(val "$f" r_metalfx_scale)" = 1 ] || ok=0
		# no effect on, so the mask is the G-buffer's alone
		for c in r_rt_shadows r_rt_ao r_rt_sun r_rt_water; do
			[ -z "$(val "$f" "$c")" ] || [ "$(val "$f" "$c")" = 0 ] || ok=0
		done
	done
	if [ "$ok" = 1 ]; then echo "ok s-mask"; else echo "FAIL s-mask"; fi

	ok=1
	f=$scen/iq-ref.cfg
	[ "$(val "$f" r_metalfx)" = 0 ] && [ "$(val "$f" r_metalfx_scale)" = 1 ] && [ "$(val "$f" r_rt_temporal_reference)" = 1 ] &&
		[ "$(val "$f" r_rt_temporal)" != 0 ] || ok=0
	# TASK246 slice 2: the reference prints each frame's RT7 rejections and a metal_stats line at each capture, which the
	# disocclusion case is named from
	[ "$(val "$f" r_rt_stats)" = 2 ] && [ "$(val "$f" metal_stats)" = 1 ] || ok=0
	for c in r_rt_shadows_scale r_rt_sun_scale r_rt_water_scale r_rt_ao_scale; do [ "$(val "$f" "$c")" = 1 ] || ok=0; done
	if [ "$ok" = 1 ]; then echo "ok s-ref"; else echo "FAIL s-ref"; fi

	ok=1
	# scenario:r_metalfx:r_metalfx_scale:effect scale
	for row in iq-a:2:0:1 iq-a-half:2:0.5:1 iq-c:0:1:1 iq-e:0:1:0.5 iq-h:2:0.5:0.5 iq-b:3:0:1; do
		IFS=: read -r s mf sc es << EOR
$row
EOR
		f=$scen/$s.cfg
		[ "$(val "$f" r_metalfx)" = "$mf" ] && [ "$(val "$f" r_metalfx_scale)" = "$sc" ] || ok=0
		[ "$(val "$f" r_rt_temporal_reference)" = "" ] || ok=0
		for c in r_rt_shadows_scale r_rt_sun_scale r_rt_water_scale r_rt_ao_scale; do [ "$(val "$f" "$c")" = "$es" ] || ok=0; done
	done
	if [ "$ok" = 1 ]; then echo "ok s-candidates"; else echo "FAIL s-candidates"; fi

	# the mask step (scripts/pins/iqmask.sh) fails closed: a stand-in imgq exits 2 on one kind of call, and the step must
	# exit 1, name the region and imgq's line, and leave no mask of that region
	cat > "${t:?}/imgq" << 'EOF'
#!/bin/sh
mode=$1
echo "$*" >> "${IQ_CALLS:-/dev/null}"
case $mode in --matmask | --edge) out=$3 ;; --minus) out=$4 ;; esac
: > "$out"
if [ "$mode" = "${FAIL_MODE:-}" ] && { [ "$mode" != --matmask ] || [ "$4" = "${FAIL_IDS:-}" ]; }; then
	echo "imgq: boom" >&2
	exit 2
fi
EOF
	chmod +x "${t:?}/imgq"
	# maskcase <name> <FAIL_MODE> <FAIL_IDS> <region that must be named, or "" for a run that succeeds>
	maskcase() {
		rm -rf "${t:?}/mk"
		mkdir "${t:?}/mk"
		: > "${t:?}/mk/mat.tga"
		: > "${t:?}/mk/reg.tga"
		rc=0
		FAIL_MODE=$2 FAIL_IDS=$3 bash "$iqmask" "${t:?}/imgq" "${t:?}/mk/mat.tga" "${t:?}/mk/reg.tga" "${t:?}/mk/p" "${t:?}/mk/err" \
			> /dev/null 2> "${t:?}/mk.err" || rc=$?
		if [ -z "$4" ]; then
			if [ "$rc" = 0 ] && [ -f "${t:?}/mk/p-textured.tga" ] && [ -f "${t:?}/mk/p-silhouettes.tga" ] && [ -f "${t:?}/mk/p-water.tga" ] &&
				[ -f "${t:?}/mk/p-sky.tga" ] && [ -f "${t:?}/mk/p-particles.tga" ] && [ -f "${t:?}/mk/p-weapon.tga" ] &&
				[ ! -f "${t:?}/mk/p-solid.tga" ]; then echo "ok $1"; else echo "FAIL $1"; fi
		elif [ "$rc" = 1 ] && grep -q "the $4 mask failed: imgq: boom" "${t:?}/mk.err" && [ ! -f "${t:?}/mk/p-$4.tga" ]; then
			echo "ok $1"
		else
			echo "FAIL $1"
		fi
	}
	maskcase q-ok "" "" ""
	maskcase q-matmask --matmask 3 water
	maskcase q-edge --edge "" silhouettes
	maskcase q-minus --minus "" textured
	# the sources (TASK246): the water is region 3 of the region capture (the material capture's id 3 is an opaque warped
	# surface alone, and the game's water is translucent), the sky material id 4 of the material capture, the particles and
	# the weapon regions 5 and 6 of the region capture
	rm -rf "${t:?}/mk"
	mkdir "${t:?}/mk"
	: > "${t:?}/mk/mat.tga"
	: > "${t:?}/mk/reg.tga"
	: > "${t:?}/mk/calls"
	IQ_CALLS=${t:?}/mk/calls bash "$iqmask" "${t:?}/imgq" "${t:?}/mk/mat.tga" "${t:?}/mk/reg.tga" "${t:?}/mk/p" "${t:?}/mk/err" > /dev/null 2>&1
	if grep -q -x -e "--matmask ${t:?}/mk/reg.tga ${t:?}/mk/p-water.tga 3" "${t:?}/mk/calls" &&
		grep -q -x -e "--matmask ${t:?}/mk/mat.tga ${t:?}/mk/p-sky.tga 4" "${t:?}/mk/calls" &&
		grep -q -x -e "--matmask ${t:?}/mk/reg.tga ${t:?}/mk/p-particles.tga 5" "${t:?}/mk/calls" &&
		grep -q -x -e "--matmask ${t:?}/mk/reg.tga ${t:?}/mk/p-weapon.tga 6" "${t:?}/mk/calls"; then
		echo "ok q-sources"
	else
		echo "FAIL q-sources"
	fi

	# the runs (TASK246), iqplan.sh runs: consecutive demo frames, K = 6 here. The sample's still frame is demo frame 34
	# (replay frame 204 at 60, 408 at 120), its lightstyle event demo frame 22 (replay 132 at 60, 264 at 120), no flash
	P runs 60 6 < "${t:?}/in" > "${t:?}/ru60" 2> /dev/null
	printf '%s\n' "still-run 204 34" "still-run 210 35" "still-run 216 36" "still-run 222 37" "still-run 228 38" "still-run 234 39" \
		"lightstyle-run 126 21" "lightstyle-run 132 22" "lightstyle-run 138 23" "lightstyle-run 144 24" "lightstyle-run 150 25" \
		"lightstyle-run 156 26" "lightstyle-run 162 27" "lightstyle-run 168 28" > "${t:?}/eru60"
	check r-60 "${t:?}/eru60" "${t:?}/ru60"
	# 120: a replay frame is 1/120 s and a demo frame 100 ms, so consecutive demo frames are 12 replay frames apart
	P runs 120 3 < "${t:?}/in" > "${t:?}/ru120" 2> /dev/null
	printf '%s\n' "still-run 408 34" "still-run 420 35" "still-run 432 36" \
		"lightstyle-run 252 21" "lightstyle-run 264 22" "lightstyle-run 276 23" "lightstyle-run 288 24" "lightstyle-run 300 25" > "${t:?}/eru120"
	check r-120 "${t:?}/eru120" "${t:?}/ru120"
	# the event is the first listed frame whose demo frame is 1 or later (frame 0 has no frame before it), the flash's own
	# replay frame is kept (7 is demo frame 2, between replay frames 6 and 12), and a run is cut at the last demo frame
	printf '%s\n' "iqcases: x.q2r: 5 demo frames, 0..400 ms" "iqcases rate=60 case=still count=1 frames=204" \
		"iqcases rate=60 case=flash count=3 frames=0,7,9" > "${t:?}/rs"
	P runs 60 6 100 < "${t:?}/rs" > "${t:?}/ars" 2> /dev/null
	printf '%s\n' "flash-run 6 1" "flash-run 7 2" "flash-run 18 3" "flash-run 24 4" > "${t:?}/ers"
	grep '^flash-run ' "${t:?}/ars" > "${t:?}/ars2"
	check r-event "${t:?}/ers" "${t:?}/ars2"
	if [ "$(grep -c '^still-run ' "${t:?}/ars")" = 0 ]; then echo "ok r-cut"; else echo "FAIL r-cut"; fi
	# an empty or pending case holds no run; the rate's own lines only; the run is bounded: at most K + K + 2 + K + 2 frames
	rc=0
	P runs 60 6 < "${t:?}/in" > "${t:?}/ru60e" 2> /dev/null || rc=$?
	if [ "$rc" = 0 ] && ! grep -q '^flash-run ' "${t:?}/ru60e" && [ "$(wc -l < "${t:?}/ru60e" | tr -d ' ')" -le 22 ]; then echo "ok r-empty"; else echo "FAIL r-empty"; fi
	refused r-refuse-len "run length is 2 to 16" P runs 60 1 < "${t:?}/in"
	refused r-refuse-long "run length is 2 to 16" P runs 60 17 < "${t:?}/in"
	refused r-refuse-rate "rate is 60 or 120" P runs 90 6 < "${t:?}/in"
	printf '%s\n' "iqcases rate=60 case=flash count=2 frames=0,x" > "${t:?}/rl"
	refused r-refuse-list "not a list of frames" P runs 60 6 < "${t:?}/rl"
	refused r-refuse-step "step is" P runs 60 6 0 < "${t:?}/in"

	# the disocclusion case (TASK246 slice 2), iqplan.sh disocclusion: the reference record's engine.log after iqcases's
	# lines. Each capture's metal_stats line maps a renderer frame (the N it had ended, plus 1) to the captured frame (its
	# readback count less 1); the shadows' lines give the rejected share: frame 18 (demo 0) 100 %, 19 (demo 1) exactly
	# 10 %, 20 (demo 2) 10.1 %, 21 (demo 3) a count of 0 pixels, 25 (demo 4) 5 %, 7 (demo 5, with the traced suffix)
	# 20 %; 40 and 31 have no capture (31 is the frame of the second line for readback 5, the shutdown's, which the
	# first names), 22 carries no count; the AO's frame 20 90 %
	ms() { echo "ref_metal: metal_stats: $1 frames, 0 without a drawable, 0 skipped, 0 failed command buffers, $2 readbacks, 0 no-op calls, 9 draws"; }
	sh_() { echo "ref_metal: rt shadows: frame $1: 1000 pixels, 1 in range, 1 traced, 0 shadowed, 1 rays, - ms$2"; }
	{
		head -n 2 "${t:?}/in"
		ms 17 1
		sh_ 18 ", rejected 1000 of 1000 (100.000 %)"
		ms 18 2
		sh_ 19 ", rejected 100 of 1000 (10.000 %)"
		ms 19 3
		sh_ 20 ", rejected 101 of 1000 (10.100 %)"
		echo "ref_metal: rt ao: frame 20: 1000 pixels, 9 traced, 1 occluded, 0 at the floor, 1 up (0 occluded), 9 rays, 1 hits, - ms, rejected 900 of 1000 (90.000 %)"
		ms 20 4
		sh_ 21 ", rejected 5 of 0"
		sh_ 22 ""
		sh_ 40 ", rejected 500 of 1000 (50.000 %)"
		ms 24 5
		sh_ 25 ", rejected 50 of 1000 (5.000 %)"
		ms 30 5
		sh_ 31 ", rejected 300 of 1000 (30.000 %)"
		ms 6 6
		sh_ 7 ", traced at 320x240, 0 upsample fallbacks, rejected 200 of 1000 (20.000 %)"
	} > "${t:?}/din"
	printf '%s\n' "iqplan disocclusion effect=shadows rate=60 pct=10 lines=8 captured=6 above=3 demo-frames=0,2,5" \
		"iqcases rate=60 case=disocclusion count=3 frames=0,12,30" > "${t:?}/ed60"
	P disocclusion 60 shadows < "${t:?}/din" > "${t:?}/ad60" 2> /dev/null
	check d-60 "${t:?}/ed60" "${t:?}/ad60"
	# 120: the replay frame of demo frame i is floor(i * 120 * 100 / 1000)
	printf '%s\n' "iqcases rate=120 case=disocclusion count=3 frames=0,24,60" > "${t:?}/ed120"
	P disocclusion 120 shadows < "${t:?}/din" 2> /dev/null | grep '^iqcases ' > "${t:?}/ad120"
	check d-120 "${t:?}/ed120" "${t:?}/ad120"
	# the share is the thresholds line's: at 20 % demo frame 5 (exactly 20 %) and 2 drop out
	sed 's/disocclusion-reject-pct=10/disocclusion-reject-pct=20/' "${t:?}/din" > "${t:?}/dp"
	printf '%s\n' "iqcases rate=60 case=disocclusion count=1 frames=0" > "${t:?}/edp"
	P disocclusion 60 shadows < "${t:?}/dp" 2> /dev/null | grep '^iqcases ' > "${t:?}/adp"
	check d-pct "${t:?}/edp" "${t:?}/adp"
	# the effect's own lines only: the AO's frame 20 is demo frame 2
	printf '%s\n' "iqplan disocclusion effect=ao rate=60 pct=10 lines=1 captured=1 above=1 demo-frames=2" \
		"iqcases rate=60 case=disocclusion count=1 frames=12" > "${t:?}/ede"
	P disocclusion 60 ao < "${t:?}/din" > "${t:?}/ade" 2> /dev/null
	check d-effect "${t:?}/ede" "${t:?}/ade"
	# an effect whose lines carry no count names none, an empty case
	printf '%s\n' "iqplan disocclusion effect=water rate=60 pct=10 lines=0 captured=0 above=0 demo-frames=empty" \
		"iqcases rate=60 case=disocclusion count=0 frames=empty" > "${t:?}/edn"
	P disocclusion 60 water < "${t:?}/din" > "${t:?}/adn" 2> /dev/null
	check d-none "${t:?}/edn" "${t:?}/adn"
	# the frames command takes the case after iqcases's pending one and caps it like the others (first and last kept)
	{
		cat "${t:?}/in"
		P disocclusion 60 shadows < "${t:?}/din" 2> /dev/null
	} > "${t:?}/dpl"
	printf '%s\n' "disocclusion 0 0" "disocclusion 30 5" > "${t:?}/edpl"
	P frames 60 2 < "${t:?}/dpl" 2> /dev/null | grep '^disocclusion ' > "${t:?}/adpl"
	check d-plan "${t:?}/edpl" "${t:?}/adpl"
	grep -v '^iqcases thresholds' "${t:?}/din" > "${t:?}/dnp"
	refused d-refuse-pct "disocclusion-reject-pct" P disocclusion 60 shadows < "${t:?}/dnp"
	refused d-refuse-rate "rate is 60 or 120" P disocclusion 90 shadows < "${t:?}/din"
	refused d-refuse-effect "the effect is" P disocclusion 60 sky < "${t:?}/din"
	refused d-refuse-step "step is" P disocclusion 60 shadows 0 < "${t:?}/din"
	# a step at which a demo frame has no replay frame of its own (1 ms: demo frame 2 is replay frame 0) is refused
	refused d-refuse-fold "has no replay frame" P disocclusion 60 shadows 1 < "${t:?}/din"
	# a reference log whose metal_stats line reports skipped frames is refused (a renderer frame is no longer a demo frame plus one)
	sed 's/^\(ref_metal: metal_stats: 20 frames, 0 without a drawable, \)0 skipped/\12 skipped/' "${t:?}/din" > "${t:?}/dsk"
	cmp -s "${t:?}/din" "${t:?}/dsk" && echo "FAIL d-refuse-skipped (the fixture did not change)"
	refused d-refuse-skipped "skipped frames" P disocclusion 60 shadows < "${t:?}/dsk"
	_ok=1
	exit 0
fi

# ---- the check ------------------------------------------------------------------------------------------------
fail=0
bad() {
	printf '%s: %s\n' "$me" "$*"
	fail=1
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/iqplan.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor"; exit 1; }

SRC=$root/scripts/pins/iqplan.sh
# the file the mutants below are made from: iqplan.sh, and from the mutants of the mask step on, iqmask.sh
msrc=$SRC mfile=iqplan.sh mrel=scripts/pins/iqplan.sh
[ -f "$SRC" ] || { bad "no scripts/pins/iqplan.sh"; exit 1; }

# suite <iqplan.sh> <out>: the cases of (a) on it, in <out>
suite() {
	rc=0
	"$sv" --timeout 60 --grace 2 --name iqplan -- /bin/sh "$root/tests/check-iqplan.sh" --cases "$1" > "$2" 2> "$2.err" || rc=$?
	case $rc in 0) ;; *) echo "STOPPED $rc" >> "$2" ;; esac
}

suite "${IQPLAN_SRC:-$SRC}" "${tmp:?}/clean.out"
cases=$(grep -c '^ok ' "${tmp:?}/clean.out")
if grep -v '^ok ' "${tmp:?}/clean.out" | grep -q .; then
	grep -v '^ok ' "${tmp:?}/clean.out" | sed "s/^/$me: /"
	sed "s/^/$me: /" "${tmp:?}/clean.out.err" | head -n 20
	bad "a case fails on iqplan.sh"
fi
[ "$cases" = 61 ] || bad "$cases cases passed, not the 61 of this check (one did not run, or a case was added without this count)"

# (b) mutant <name> <case> <target> <replacement>: iqplan.sh with the one occurrence of <target> replaced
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
		END { exit n == 1 ? 0 : 4 }' "$msrc" > "${tmp:?}/m-$name/$mfile" || n=$?
	if [ "$n" != 0 ]; then
		bad "the target of the mutant $name does not occur exactly once in $mrel: $3"
		return
	fi
	if [ "$mfile" = iqmask.sh ]; then
		IQMASK=${tmp:?}/m-$name/iqmask.sh suite "$SRC" "${tmp:?}/m-$name.out"
	else
		suite "${tmp:?}/m-$name/iqplan.sh" "${tmp:?}/m-$name.out"
	fi
	if grep -q -E "^FAIL $want\$" "${tmp:?}/m-$name.out"; then
		mutants=$((mutants + 1))
		printf '%s: mutant %s refused: FAIL %s\n' "$me" "$name" "$want"
	elif grep -q '^STOPPED' "${tmp:?}/m-$name.out"; then
		bad "the mutant $name stopped the cases ($(grep -m 1 '^STOPPED' "${tmp:?}/m-$name.out")), so no case refused it"
	else
		bad "the mutant $name is not refused by the case $want"
	fi
}

# the frames
mutant rate-lines f-rate 'if (r != rate) next' 'if (0) next'
mutant demo-ceil f-demo '+ rate * step - 1)' ')'
mutant demo-time f-demo 'int((k * 1000 +' 'int((k * 100 +'
mutant demo-rate f-demo120 '/ (rate * step))' '/ (60 * step))'
mutant step-use f-step '/ (rate * step))' '/ (rate * 100))'
mutant step-default f-demo 'step=${3:-100}' 'step=${3:-50}'
mutant last-demo f-last-demo 'if (nd > 0 && i >= nd) i = nd - 1' 'i = i'
mutant dedupe f-dedupe 'if (i in seen) continue' 'if (0) continue'
mutant cap-edge f-cap-edge 'if (total > cap) take = cap' 'if (total > cap + 1) take = cap'
mutant cap-last f-cap '1 + int(j * (total - 1) / (take - 1))' '1 + int(j * total / take)'
mutant cap-spread f-cap '1 + int(j * (total - 1) / (take - 1))' '1 + j'
mutant empty-word f-empty 'if (f == "empty" ||' 'if ('
mutant slice3-word f-empty '|| f == "slice3") next' ') next'
mutant count-guard f-refuse-count 'if (total != n + 0)' 'if (0)'
mutant range-guard f-refuse-range 'if (ab[2] + 0 <= ab[1] + 0)' 'if (0)'
mutant list-guard f-refuse-list 'else { print "iqplan: not a frame list: "' 'else if (0) { print "iqplan: not a frame list: "'
mutant rate-refuse f-refuse-rate '60 | 120) ;;' '60 | 90 | 120) ;;'
mutant cap-refuse f-refuse-cap '[ "$cap" -ge 2 ]' '[ "$cap" -ge 1 ]'
mutant step-refuse f-refuse-step '[ "$step" -ge 1 ]' '[ "$step" -ge 0 ]'
# the runs (TASK246)
mutant run-spacing r-120 'int(i * rate * step / 1000)' 'int(i * 60 * step / 1000)'
mutant run-before r-60 'for (i = e - 1; i <= e + len; i++)' 'for (i = e; i <= e + len; i++)'
mutant run-after r-60 'i <= e + len' 'i < e + len'
mutant run-still r-60 'i < e + len; i++) emit("still-run"' 'i <= e + len; i++) emit("still-run"'
mutant run-own r-event 'k = (i == own) ? ownk :' 'k ='
mutant run-cut r-cut 'if (nd > 0 && i >= nd) return' 'if (0) return'
mutant run-first r-event 'demo(cand) >= 1' 'demo(cand) >= 0'
mutant run-rate r-60 'if (r + 0 != rate + 0) next' 'if (0) next'
mutant run-len-low r-refuse-len '[ "$k" -ge 2 ]' '[ "$k" -ge 1 ]'
mutant run-len-high r-refuse-long '[ "$k" -le 16 ]' '[ "$k" -le 17 ]'
mutant run-rate-refuse r-refuse-rate '[ "$rate" = 120 ]' '[ "$rate" = 90 ] || [ "$rate" = 120 ]'
mutant run-list r-refuse-list 'else { print "iqplan: not a list of frames: "' 'else if (0) { print "iqplan: not a list of frames: "'
mutant run-step-refuse r-refuse-step '[ "$step" -gt 0 ]' '[ "$step" -ge 0 ]'
mutant run-empty r-empty 'if (f !~ /^[0-9]/) next' 'if (0) next'
# the disocclusion case (TASK246 slice 2)
mutant dis-above d-60 '(p[1] + 0) * 100 > (p[2] + 0) * pct' '(p[1] + 0) * 100 >= (p[2] + 0) * pct'
mutant dis-pct d-pct 'pct = substr($j, 25) + 0' 'pct = 10'
mutant dis-map d-60 'cap[n + 1] = k - 1' 'cap[n] = k - 1'
mutant dis-index d-60 '{ seen[k] = 1; cap[n + 1] = k - 1 }' '{ seen[k] = 1; cap[n + 1] = k }'
mutant dis-first d-60 'if (!(k in seen) && k >= 1)' 'if (k >= 1)'
mutant dis-unmapped d-60 'if (!(f in cap)) next' 'if (0) next'
mutant dis-zero d-60 'if (p[2] + 0 > 0 && ' 'if ('
mutant dis-effect d-effect 'index($0, head) == 1 && ' ''
mutant dis-rate d-120 'k = int(i * step * rate / 1000)' 'k = int(i * step * 60 / 1000)'
mutant dis-empty d-none 'else printf "iqcases rate=%d case=disocclusion count=0 frames=empty\n", rate' 'else printf ""'
mutant dis-refuse-pct d-refuse-pct 'if (pct < 0) {' 'if (0) {'
mutant dis-rate-refuse d-refuse-rate '120 | 60) ;;' '120 | 90 | 60) ;;'
mutant dis-effect-refuse d-refuse-effect 'shadows | ao | sun | water | models | "direct temporal") ;;' '*) ;;'
mutant dis-step-refuse d-refuse-step '[ "$step" -ne 0 ]' '[ "$step" -ge 0 ]'
mutant dis-skipped d-refuse-skipped 'if (skipped > 0) {' 'if (0) {'
mutant dis-skipped-read d-refuse-skipped 'if ($j + 0 > 0) skipped = $j + 0; break' 'break'
mutant dis-fold d-refuse-fold 'if (back(k) != i)' 'if (0)'
# the candidates
mutant mode-a c-no2 '$((m & 4))' '$((m & 2))'
mutant mode-b c-no3 '$((m & 8))' '$((m & 4))'
mutant mode-a-bits c-only3 '$((m & 4))' '$((m & 12))'
mutant e-always c-all 'echo "run iq-e"' ':'
mutant c-always c-c0 'echo "run iq-c"' ':'
mutant d-absent c-d 'echo "absent d r_metalfx_interp 1 reads 0"' ':'
mutant modes-high c-refuse-high '-le 31 ]' '-le 63 ]'
# the masks
mutant show-mat m-mat 'mat) show=3 ;;' 'mat) show=4 ;;'
mutant show-region m-region 'region) show=7 ;;' 'region) show=6 ;;'
mutant show-depth m-depth 'depth) show=8 ;;' 'depth) show=6 ;;'
mutant force-fx m-mat '"r_metalfx 0"' '"r_metalfx 1"'
mutant force-gbuffer m-region '"r_rt_gbuffer 1"' '"r_rt_gbuffer 0"'
mutant force-scale m-depth '"r_rt_gbuffer_scale 1"' '"r_rt_gbuffer_scale 0.5"'
mutant force-hdr m-mat '"r_hdr 0"' '"r_hdr 1"'
mutant mask-name m-refuse '*) die "the mask is mat, region or depth' 'sky) show=3 ;; *) die "the mask is mat, region or depth'

# the mask step: each rule that makes it fail closed
msrc=$root/scripts/pins/iqmask.sh mfile=iqmask.sh mrel=scripts/pins/iqmask.sh
[ -f "$msrc" ] || { bad "no scripts/pins/iqmask.sh"; exit 1; }
mutant mask-rm-only q-matmask 'if ! "$imgq" "$@" 2> "$err"; then' '"$imgq" "$@" 2> "$err" || rm -f "$p-$r.tga"; if false; then'
mutant mask-status q-edge 'rc=1' 'rc=0'
mutant mask-exit q-minus 'exit "$rc"' 'exit 0'
mutant mask-stderr q-matmask '2> "$err"; then' '2> /dev/null; then'
mutant water-source q-sources 'one water --matmask "$reg"' 'one water --matmask "$mat"'
mutant sky-source q-sources 'one sky --matmask "$mat"' 'one sky --matmask "$reg"'
mutant weapon-source q-sources 'one weapon --matmask "$reg"' 'one weapon --matmask "$mat"'
mutant mask-keep q-edge 'rm -f "$p-$r.tga"' ':'

[ "$fail" = 0 ] || exit 1
echo "$me: OK ($cases cases pass; $mutants mutants, each refused by its own case)" && _ok=1
