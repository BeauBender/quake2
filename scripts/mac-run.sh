#!/bin/bash
# Checks the app and times it on a real Mac, on one without a coding agent, and
# keeps the results for scripts/mac-run-push.sh. It is not the gate: what a
# release needs from a real Mac besides is step 2 of "Making a release" in the
# manual.
#
# Usage: scripts/mac-run.sh [--questions] [--minutes N] [--image FILE.dmg]
#                           [--rerelease FILE.pak] GAMEFOLDER
#   GAMEFOLDER       the folder that has the folder baseq2 in it
#   --rerelease FILE the pak0.pak of the re-release of 2023, for its detailed
#                    models. Without it: GAMEFOLDER/rerelease/baseq2/pak0.pak,
#                    if that is there
#   --questions      you also play for two minutes and say how it was: about
#                    five minutes of your time, before the speed tests
#   --minutes N      N minutes (60) after the first speed test, no new one
#                    starts. The most important ones come first
#   --image FILE     a disk image to check, in place of one made here
#
# What happens, in this order:
#   1. it looks at what the Mac has, and stops with one line for each thing
#      that is missing. It installs nothing;
#   2. it builds the disk image and the game (a few minutes, nothing on screen);
#   3. scripts/check-mac-download.sh checks the image: the game opens a few
#      times in a window;
#   4. the game makes sharper textures from its own, and takes the detailed
#      models from the re-release, into a scratch folder (some minutes, in a
#      window). The looks named fine-* are drawn with them;
#   5. the speed tests take the whole screen, again and again. Leave the
#      keyboard and the mouse alone, plugged in, with the screen unlocked.
#
# It needs nobody, but for --questions. It says at the start how long it takes,
# and before each speed test but the first how much time is left.
#
# A test that fails is written down, and the next one starts. Ctrl-C ends it,
# and what was finished is kept. The results are text files in
# build/mac-run/<date>/, with summary.txt first. The names of this Mac and of
# your account, your home folder and the list of running programs are taken out.
#
# Exit status: 0 every test gave a result, 1 some did not, 2 it could not start.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
unset CDPATH MTL_GPU_TIME MTL_DEBUG_LAYER
usage() { sed -n '/^# Usage:/,/^#$/s/^# \{0,1\}//p' "$0" >&2; exit 2; }

questions=0 minutes=60 image= rerelease=
while :; do
	case ${1:-} in
	--questions) questions=1; shift ;;
	--minutes) case ${2:-} in '' | *[!0-9]*) usage ;; esac; minutes=$((10#$2)); shift 2 ;;
	--image) [ -n "${2:-}" ] || usage; image=$2; shift 2 ;;
	--rerelease) [ -n "${2:-}" ] || usage; rerelease=$2; shift 2 ;;
	-*) usage ;;
	*) break ;;
	esac
done
[ $# -eq 1 ] && [ -n "$1" ] || usage
game=$(cd "$1" 2> /dev/null && pwd -P) || { echo "mac-run: there is no folder $1" >&2; exit 2; }
if [ -n "$image" ]; then
	[ -f "$image" ] || { echo "mac-run: there is no file $image" >&2; exit 2; }
	image=$(cd "$(dirname "$image")" && pwd -P)/$(basename "$image")
fi
if [ -n "$rerelease" ]; then
	[ -f "$rerelease" ] || { echo "mac-run: there is no file $rerelease" >&2; exit 2; }
	rerelease=$(cd "$(dirname "$rerelease")" && pwd -P)/$(basename "$rerelease")
else
	rerelease=$game/rerelease/baseq2/pak0.pak
fi
cd "$(dirname "$0")/.." || exit 2
top=$(pwd -P)

# ---- 1. what this Mac has -------------------------------------------------

bad=0 d= tmp=${MAC_RUN_TMP:-/private/tmp} # another one is for tests/check-mac-run.sh
miss() { echo "mac-run: $*" >&2; bad=1; }
[ "$(uname -s)" = Darwin ] || { echo "mac-run: this needs a Mac" >&2; exit 2; }
[ "$(sysctl -n kern.hv_vmm_present 2> /dev/null)" = 0 ] || miss "this is a virtual machine; the tests need a real Mac"
[ -f "$game/baseq2/pak0.pak" ] || miss "there is no baseq2/pak0.pak in the game folder"
[ -z "$(git status --porcelain 2>&1)" ] || miss "the checkout has changes of its own (git status)"
if ! xcode-select -p > /dev/null 2>&1; then
	miss "Xcode is missing: install it from the App Store and open it once"
elif ! { d=$(mktemp -d "$tmp/mac-run.XXXXXX") && echo 'kernel void probe() {}' > "$d/k.metal" &&
	xcrun -sdk macosx metal -c "$d/k.metal" -o "$d/k.air" > /dev/null 2>&1; }; then
	miss "the Metal compiler is missing: with Xcode installed, type  xcodebuild -downloadComponent MetalToolchain"
elif sdk=$(xcrun -sdk macosx --show-sdk-version 2> /dev/null) && [ "${sdk%%.*}" -lt 26 ]; then
	miss "Xcode is too old: it has the SDK of macOS $sdk, and the game needs 26 or later"
fi
[ -z "$d" ] || rm -rf "${d:?}"
pmset -g batt | grep "AC Power" > /dev/null || miss "the Mac runs on its battery: plug it in"
! ioreg -n Root -d1 | grep CGSSessionScreenIsLocked > /dev/null || miss "the screen is locked"
! pgrep -x quake2 > /dev/null || miss "a quake2 is running: quit it first"
[ "$(df -g "$top" | awk 'NR == 2 { print $4 }')" -ge 10 ] || miss "less than 10 GB of the disk are free"
# the push hook looks for this Mac's name in every file: a name such as "mac" is in many
tests/check-no-local-identity.sh --no-selftest > /dev/null 2>&1 ||
	miss "the results could not be sent from here: type  tests/check-no-local-identity.sh  to see why. If this Mac's name is a common word, give it another one in System Settings, General, Sharing"
[ "$bad" = 0 ] || { echo "mac-run: nothing was started" >&2; exit 2; }

. scripts/lib/supervise.sh
SV_BIN=$(sv_path) || { echo "mac-run: there is no process supervisor" >&2; exit 2; }
commit=$(git rev-parse HEAD) || exit 2
out=$top/build/mac-run/$(date +%Y-%m-%d-%H%M%S)
work=$(mktemp -d "$tmp/mac-run.XXXXXX") || exit 2
mkdir -p "$out/runs" "$work/cases" "$work/logs" "$work/image" || exit 2
: > "$out/steps.txt"
# the game folder may have a blank in its name, which the bench harness refuses,
# and settings of its own, which must have no say: so only the game's data
link_data() # FOLDER: that, in FOLDER/baseq2
{
	local f
	mkdir -p "$1/baseq2/demos" || return 1
	for f in pak0.pak pak1.pak pak2.pak demos/demo1.dm2; do
		[ ! -f "$game/baseq2/$f" ] || ln -s "$game/baseq2/$f" "$1/baseq2/$f" || return 1
	done
}
link_data "$work/data" || exit 2

# ---- what is kept ---------------------------------------------------------

{
	[ -z "${TMPDIR:-}" ] || printf '%s\n' "${TMPDIR%/}" "$(cd "$TMPDIR" && pwd -P)"
	printf '%s\n' "$work" "$game" "$(dirname "$rerelease")" "$top" "$HOME" "$(id -F)" "$(id -un)" "$(hostname)" "$(hostname -s)"
	id -F | tr ' ' '\n' # "Jane Doe": each of the two alone, too
	for f in ComputerName LocalHostName HostName; do scutil --get "$f" 2> /dev/null; done
	ioreg -rd1 -c IOPlatformExpertDevice | sed -n 's/.*"IOPlatform\(SerialNumber\|UUID\)" = "\(.*\)"/\2/p'
	ioreg -rd1 -c IOPlatformExpertDevice | awk -F'"' '/IOPlatformSerialNumber|IOPlatformUUID/ { print $4 }'
	[ -z "${MAC_RUN_NAMES:-}" ] || cat "$MAC_RUN_NAMES" # for tests/check-mac-run.sh
} | awk 'length($0) >= 3 { print length($0) "\t" $0 }' | sort -rn | cut -f 2- > "$work/names"

# clean: standard input without the names above, in any letter case, and
# without the harness's list of the programs that were busy
clean()
{
	tr -d '\000-\010\013-\037\177' | awk '
		NR == FNR { word[++n] = tolower($0); next }
		/^snap\.(before|after)\.top\./ { next }
		{
			rest = $0
			gsub(/Portmanbeau/, "\001", rest); gsub(/portmanbeau/, "\002", rest) # a name in the name of the game stays
			for (i = 1; i <= n; i++) {
				out = ""
				while (at = index(tolower(rest), word[i])) {
					out = out substr(rest, 1, at - 1) "(name)"
					rest = substr(rest, at + length(word[i]))
				}
				rest = out rest
			}
			gsub(/\001/, "Portmanbeau", rest); gsub(/\002/, "portmanbeau", rest)
			print rest
		}' "${work:?}/names" -
}
# step STATUS NAME DETAIL [LOG]: the end of LOG is kept with a failure
step()
{
	printf '%-8s %s%s\n' "$1" "$2" "${3:+: $3}" | clean | tee -a "${out:?}/steps.txt"
	if [ "$1" = FAIL ] && [ -s "${4:-}" ]; then
		{ echo "== $2"; tail -n 60 "$4"; echo; } | clean >> "${out:?}/failures.txt"
	fi
}
# value FILE KEY
value() { awk -F= -v k="$2" '$1 == k { print $2; exit }' "$1"; }
table()
{
	local c f files
	printf '%-24s %-22s %8s %9s %11s %8s %s\n' case 'fps of each run' ms/frame shown/s drawn 'gpu MHz' 'Game Mode'
	while IFS='|' read -r c _; do
		files=
		for f in "${out:?}/runs/$c"-[0-9].txt; do [ ! -f "$f" ] || files=1; done
		[ -n "$files" ] || { printf '%-24s no result\n' "$c"; continue; }
		awk -F= -v c="$c" '
			function med(k,   i, j, n, t, a) {
				n = split(v[k], a, " ")
				for (i = 2; i <= n; i++) for (j = i; j > 1 && a[j - 1] + 0 > a[j] + 0; j--) { t = a[j]; a[j] = a[j - 1]; a[j - 1] = t }
				return n ? (a[int((n + 1) / 2)] + a[int(n / 2) + 1]) / 2 : "-"
			}
			{ v[$1] = v[$1] " " $2 }
			END {
				f = med("metric.fps")
				printf "%-24s %-22s %8s %9s %11s %8s %s\n", c, substr(v["metric.fps"], 2), (f > 0 ? sprintf("%.2f", 1000 / f) : "-"),
					med("metric.presented_rate"), med("metric.drawable_w") "x" med("metric.drawable_h"), med("freq.gpu.mhz"), substr(v["pre.game_mode"], 2)
			}' "${out:?}/runs/$c"-[0-9].txt
	done < "${work:?}/list"
}
summary()
{
	{
		echo "Portmanbeau Quake II: tests on a real Mac"
		echo
		echo "Date:     $(date +%Y-%m-%d)"
		echo "Chip:     $(sysctl -n machdep.cpu.brand_string), $(sysctl -n hw.memsize | awk '{ print $1 / 1073741824 }') GB"
		echo "macOS:    $(sw_vers -productVersion) ($(sw_vers -buildVersion))"
		echo "Xcode:    $(xcodebuild -version 2> /dev/null | tr '\n' ' ')"
		echo "Commit:   $commit"
		echo "Display:  ${points:-not measured} points, ${pixels:-not measured} pixels"
		echo "Minutes:  $((SECONDS / 60))${took:+ ($took)}"
		echo "Not here: the gate and its checks of the GPU (step 2 of Making a release, in the manual)"
		[ "$_ok" = 1 ] || { echo; echo "It was stopped before its end."; }
		echo
		cat "${out:?}/steps.txt"
		[ ! -s "${work:?}/list" ] || { echo; table; }
	} | clean > "${out:?}/summary.txt"
}
# download: the report of the download check, without the names. After Ctrl-C too
download()
{
	[ -f "${out:?}/quake2-check.txt" ] || return 0
	clean < "${out:?}/quake2-check.txt" > "${out:?}/download.txt"
	rm -f "${out:?}/quake2-check.txt"
}
finish()
{
	trap : HUP INT TERM
	sv_stop
	download
	summary
	rm -rf "${work:?}"
	echo
	echo "The results are in build/mac-run/$(basename "${out:?}"). To see them and send them:"
	echo "  scripts/mac-run-push.sh"
}
_ok=0
trap '_rc=$?; finish; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'echo; echo "Stopped."; exit 130' HUP INT TERM

points= pixels= took=
: > "$work/list"
# part NAME: what the part that ends now took, for the summary
since=$SECONDS
part() { took="$took${took:+, }$1 $(((SECONDS - since + 30) / 60))"; since=$SECONDS; }
caffeinate -d -i -w $$ &

# ---- 2. the builds --------------------------------------------------------

echo "What happens now:"
echo "  1. Building: a few minutes, and nothing opens."
echo "  2. The check of the app: a minute or two. The game opens a few times in a window."
echo "     Then it makes sharper textures in a window: some minutes."
[ "$questions" = 0 ] || echo "     THEN YOU ARE NEEDED, for about five minutes: you play twice and answer five questions."
echo "  3. The speed tests: the whole screen, again and again. $minutes minutes after the first one, no new one starts."
[ "$questions" = 1 ] || echo "Nobody is needed. You can walk away now."
echo "Leave the keyboard and the mouse alone, keep the Mac plugged in, and do not lock the screen."
echo "Ctrl-C ends it at any time and keeps what is finished."
echo
echo "1 of 3: building"
if [ -z "$image" ]; then
	# a test build goes to nobody: no Developer ID, and nothing is sent to Apple
	if env -u RELEASE_MAC_IDENTITY -u RELEASE_MAC_NOTARY scripts/release-mac.sh --test "$work/image" > "$work/image.log" 2>&1; then
		image=$(ls "$work"/image/*.dmg)
		step PASS "the disk image builds"
	else
		step FAIL "the disk image builds" "" "$work/image.log"
	fi
fi
app=
if make -j"$(sysctl -n hw.ncpu)" macos-app > "$work/build.log" 2>&1; then
	app="$top/build/release/Portmanbeau Quake II.app/Contents/MacOS/quake2"
	step PASS "the game builds"
else
	step FAIL "the game builds" "" "$work/build.log"
fi

part building

# ---- 3. the download ------------------------------------------------------

echo
echo "2 of 3: the check of the app"
if [ -n "$image" ]; then
	set -- "$image" "$game" "$(shasum -a 256 "$image" | awk '{ print $1 }')"
	if [ "$questions" = 0 ]; then
		set -- --automatic "$@"
	else
		set -- --not-installed "$@"
	fi
	(cd "$out" && bash "$top/scripts/check-mac-download.sh" "$@")
	st=$?
	download
	case $st in
	0) step PASS "the download check" "download.txt" ;;
	1) step FAIL "the download check" "download.txt says which step" ;;
	130) exit 130 ;;
	*) step FAIL "the download check" "it could not run: status $st" ;;
	esac
fi

part "the check of the app"

# ---- 4. the better models and textures ------------------------------------

fine=0 models=0
if [ -n "$app" ] && [ -x "$app" ]; then
	echo
	echo "         making the better models and textures: some minutes, in a window"
	mkdir -p "$work/finehome" && link_data "$work/fine" || exit 1
	set --
	if [ -f "$rerelease" ]; then
		ln -s "$rerelease" "$work/rerelease.pak" && set -- +import_md5 "$work/rerelease.pak"
	else
		step SKIPPED "the detailed models" "there is no rerelease/baseq2/pak0.pak in the game folder (--rerelease)"
	fi
	from=$SECONDS
	sv_run --timeout 1500 --name quake2 -- env -i PATH="$PATH" HOME="$work/finehome" CFFIXED_USER_HOME="$work/finehome" TMPDIR="$work" \
		"$app" -datadir "$work/data" +set vid_renderer metal +set vid_fullscreen 0 +set s_initsound 0 +set r_vsync 0 \
		"$@" +upscale_textures 4 metalfx quit > "$work/fine.log" 2>&1 < /dev/null
	for f in models textures env players; do
		[ ! -d "$work/finehome/Library/Application Support/Portmanbeau/baseq2/$f" ] ||
			mv "$work/finehome/Library/Application Support/Portmanbeau/baseq2/$f" "$work/fine/baseq2/$f"
	done
	models=$(find "$work/fine/baseq2" -type f -name '*.md5mesh' | wc -l | tr -d ' ')
	n=$(find "$work/fine/baseq2/textures" -type f -name '*.png' 2> /dev/null | wc -l | tr -d ' ')
	if [ "$n" -gt 0 ] && { [ $# = 0 ] || [ "$models" -gt 0 ]; }; then
		fine=1
		step PASS "the better models and textures" \
			"$models models, $n textures of the world, $(du -sm "$work/fine" | cut -f 1) MB, made in $((SECONDS - from)) seconds"
	else
		step FAIL "the better models and textures" "$models models, $n textures of the world" "$work/fine.log"
	fi
fi
part "the better textures"

# ---- 5. the speed tests ---------------------------------------------------

if [ -z "$app" ] || [ ! -x "$app" ]; then
	step SKIPPED "the speed tests" "there is no game to run"
	_ok=1
	exit 1
fi
echo
echo "3 of 3: the speed tests. THE GAME TAKES THE WHOLE SCREEN IN 20 SECONDS, again and again."
echo "$minutes minutes after the first test, no new one starts; the one that runs then is finished."
echo "You can walk away. Please leave the keyboard and the mouse alone, and do not lock the screen."
sleep 20

# size_drawn HIDPI: in $drawn, what the game draws in full screen on this display. A Mac with a
# camera in its screen, or a scaled one, has a size that no list can know
size_drawn()
{
	drawn=
	mkdir -p "$work/home"
	sv_run --timeout 60 --name quake2 -- env -i PATH="$PATH" HOME="$work/home" CFFIXED_USER_HOME="$work/home" TMPDIR="$work" \
		"$app" -datadir "$work/data" +set vid_renderer metal +set vid_fullscreen 1 +set r_mode -2 \
		+set vid_highdpiaware "$1" +set s_initsound 0 +set nextdemo quit +set timedemo 1 +demomap demo1.dm2 \
		> "$work/drawn$1.log" 2>&1 < /dev/null
	# in a window it says a size too
	! grep "Reverting to windowed" "$work/drawn$1.log" > /dev/null || return 0
	drawn=$(sed -n 's/.*Drawable size: \([0-9][0-9]*x[0-9][0-9]*\)$/\1/p' "$work/drawn$1.log" | tail -n 1)
}
size_drawn 0
points=$drawn
size_drawn 1
pixels=$drawn
if [ -z "$points" ] || [ -z "$pixels" ]; then
	step FAIL "the display's size" "the game did not say it" "$work/drawn1.log"
	_ok=1
	exit 1
fi
step PASS "the display's size" "$points points, $pixels pixels"

# name|settings that differ from the stock look at the display's full pixels.
# The ones that matter most come first, since the time may run out
cat > "$work/list" <<'END'
stock|
enhanced-full|r_presentation=1
enhanced-3/4|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.75
enhanced-1/2|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.5
fine-stock|
fine-enhanced-full|r_presentation=1
fine-enhanced-1/2|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.5
fine-models-enhanced-1/2|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.5 r_retexturing=0
points-enhanced-full|hidpi=0 r_presentation=1
points-enhanced-3/4|hidpi=0 r_presentation=1 r_metalfx=2 r_metalfx_scale=0.75
points-enhanced-1/2|hidpi=0 r_presentation=1 r_metalfx=2 r_metalfx_scale=0.5
stock-shadows|r_rt_shadows=1
stock-sun|r_rt_sun=1
stock-ao|r_rt_ao=1
enhanced-2/3|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.6667
enhanced-2/3-spatial|r_presentation=1 r_metalfx=1 r_metalfx_scale=0.6667
enhanced-1/2-spatial|r_presentation=1 r_metalfx=1 r_metalfx_scale=0.5
enhanced-1/3|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.34
points-raytraced-1/2|hidpi=0 r_presentation=3 r_metalfx=2 r_metalfx_scale=0.5
stock-sun-half|r_rt_sun=1 r_rt_sun_scale=0.5
stock-ao-noaccum|r_rt_ao=1 r_rt_denoiser=0
stock-ao-rays1|r_rt_ao=1 r_rt_ao_rays=1
stock-ao-third|r_rt_ao=1 r_rt_ao_scale=0.33
enhanced-2/3-lean|r_presentation=1 r_metalfx=2 r_metalfx_scale=0.6667 r_rt_ao_rays=1 r_rt_sun_scale=0.5 r_rt_shadows_scale=0.5 r_rt_water_scale=0.5
enhanced-1/2-vsync|vsync=1 r_presentation=1 r_metalfx=2 r_metalfx_scale=0.5
raytraced-1/3|r_presentation=3 r_metalfx=2 r_metalfx_scale=0.34
END
# on a display without extra pixels these would be the same cases again
again=nothing
[ "$points" != "$pixels" ] || again='^points-enhanced'
# and those with the better textures or models, when there are none
[ "$fine" = 1 ] || again="$again\\|^fine-"
[ "$models" -gt 0 ] || again="$again\\|^fine-models-"
sed 's,/,of,' "$work/list" | grep -v "$again" > "$work/list.new" && mv "$work/list.new" "$work/list"

# The game's messages go to the log alone (con_notifytime -1), not over the picture.
# case_file NAME SETTINGS: the case as the bench harness takes it, as
# scripts/bench/cases/preset-5k-*.case
case_file()
{
	local hidpi=1 vsync=0 p=0 fx=0 scale=1 den=1 tex=1 rest= w
	for w in $2; do
		case $w in
		hidpi=*) hidpi=${w#*=} ;;
		vsync=*) vsync=${w#*=} ;;
		r_presentation=*) p=${w#*=} ;;
		r_metalfx=*) fx=${w#*=} ;;
		r_metalfx_scale=*) scale=${w#*=} ;;
		r_rt_denoiser=*) den=${w#*=} ;;
		r_retexturing=*) tex=${w#*=} ;;
		*) rest="$rest cvar.$w" ;;
		esac
	done
	cat > "$work/cases/$1.case" <<-END
	adapter=quake2
	description=mac-run: $1
	# no game_mode=1: a Mac that does not turn it on would give no result; each run says whether it was on
	targets=client game ref_metal macos-app
	settings=renderer=metal size=$points fullscreen=1 bundle=1 game_mode=0 hidpi=$hidpi vsync=$vsync maxfps=999 pace=timedemo frames=688 seconds=600 cvar.metal_stats=1 cvar.metal_rate_start=0.1 cvar.cl_maxfps=1000 cvar.cl_async=0 cvar.nextdemo=quit cvar.vid_pauseonfocuslost=0 cvar.con_notifytime=-1 cvar.r_presentation=$p cvar.r_metalfx=$fx cvar.r_metalfx_scale=$scale cvar.r_rt_denoiser=$den cvar.r_anisotropic=16 cvar.r_retexturing=$tex cvar.r_md5=1 cvar.r_hdr=0$rest
	requires=physical-gpu raytracing metalfx
	runs=3
	warmup=0
	prewarm=10
	wall=640
	metric=fps
	better=higher
	abs_tol=1
	rel_tol=0.05
	accept=0
	END
}
export BENCH_Q2_BASEDIR=$work/data BENCH_STORE=$work/store BENCH_Q2_LOGS=$work/logs BENCH_QUIET_TTL=14400
unset BENCH_Q2_CAPS
bench() { scripts/bench/bench.sh "$@"; }

# left NOW: what is left of the time, from what the cases behind the first one took
left()
{
	local l w
	[ -n "$end" ] || return 0
	l=$((end - $1))
	if [ "$at" -gt 2 ]; then
		w=$((($1 - end + minutes * 60) * (total - at + 1) / (at - 2)))
		[ "$w" -ge "$l" ] || l=$w
	fi
	echo ", about $(((l + 59) / 60)) minutes left"
}
total=$(awk 'END { print NR }' "$work/list")
lost=0 any=0 end= at=0
while IFS='|' read -r c settings <&3; do
	at=$((at + 1))
	if [ -n "$end" ] && [ "$SECONDS" -ge "$end" ]; then
		lost=1
		step SKIPPED "speed, $c" "the $minutes minutes were over"
		continue
	fi
	case_file "$c" "$settings"
	case $c in fine-*) BENCH_Q2_BASEDIR=$work/fine ;; *) BENCH_Q2_BASEDIR=$work/data ;; esac
	echo "         test $at of $total: $c$(left "$SECONDS")"
	st=1
	for try in 1 2; do # a second time, as a run is refused when the Mac was busy
		bench baseline put "$work/cases/$c.case" "$commit" > "$work/$c.log" 2>&1 < /dev/null 3<&-
		st=$?
		[ "$st" != 0 ] || break
		# too slow for its time limit: so it would be again
		! grep "did not end before the TERM" "$work/$c.log" > /dev/null || break
	done
	# the harness builds the game once more in the first case, which does not count
	[ -n "$end" ] || end=$((SECONDS + minutes * 60))
	if [ "$st" = 0 ]; then
		any=1 n=0
		bench baseline runs "$work/cases/$c.case" "$commit" > "$work/files" 3<&-
		while IFS= read -r f; do
			n=$((n + 1))
			clean < "$f" > "$out/runs/$c-$n.txt"
		done < "$work/files"
		step PASS "speed, $c" "fps $(for f in "$out/runs/$c"-[0-9].txt; do value "$f" metric.fps; done | tr '\n' ' ')"
	else
		lost=1
		step FAIL "speed, $c" "no result: status $st" "$work/$c.log"
		# status 1 is a Mac that was busy, which passes
		if [ "$any" = 0 ] && [ "$st" != 1 ]; then
			step SKIPPED "the other speed tests" "the first and simplest one cannot run, so they would not either"
			break
		fi
	fi
done 3< "$work/list"

part "the speed tests"
! grep '^FAIL ' "$out/steps.txt" > /dev/null || lost=1
_ok=1
exit "$lost"
