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
#   --image FILE     a disk image to check, in place of one made here. Its
#                    SHA-256 is in download.txt, to compare with the release's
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
# and before each speed test but the first how much time is left. A second run
# beside it is refused.
#
# A test that fails is written down, and the next one starts. A speed test is no
# result when the Mac is on its battery before or after it; the next one waits
# for the plug. Speed tests are left out, and the summary says so and why:
#   - all of them, when the game does not build, or does not say in full screen
#     which size it draws;
#   - the others, when one cannot run, twice, or is too slow for its time limit,
#     and none before it gave a result. A Mac that was only busy, or on its
#     battery, is no such case;
#   - those that are left when the N minutes are over, also while it waits for
#     the plug.
# Not in the list of them at all are the looks with sharper textures or detailed
# models that could not be made, and on a display without extra pixels those
# that would be the same twice. Ctrl-C ends it all, and what was finished is
# kept.
#
# The results are text files in build/mac-run/<date>/, with summary.txt first.
# The names of this Mac and of your account, your home folder and the list of
# running programs are taken out of them. The three things that may stay, such as
# a part of your name with one or two letters, are in the header of
# scripts/check-mac-download.sh, whose rule this is. Look at them before you
# send them.
#
# What stays on this Mac: build/ in this checkout, and in ~/.cache the small
# tools and the lock of the test harness (quake2-tools, bench-state). The rest
# is in a scratch folder, which is removed at the end.
#
# Exit status: 0 every test gave a result, 1 some did not, 2 it could not start,
# 130 stopped.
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
typed=$1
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

# ---- the end, whatever happens --------------------------------------------

work= out= tmp=${MAC_RUN_TMP:-/private/tmp} # another one is for tests/check-mac-run.sh
finish()
{
	local i=0 st
	trap : HUP INT TERM PIPE
	[ -n "$work" ] || return 0
	[ -z "$out" ] || sv_stop
	while :; do
		# another Ctrl-C is ignored in a shell of its own, and a closed output does
		# no harm: scripts/check-mac-download.sh says why it is done this way
		(trap '' HUP INT TERM PIPE
			[ -z "$out" ] || { echo 2> /dev/null || { exec > /dev/null; echo; }; download; summary; }
			rm -rf "${work:?}")
		st=$?
		# ended by a signal before it could ignore one: once more
		[ "$st" -gt 128 ] && [ "$i" -lt 9 ] || return 0
		i=$((i + 1))
	done
}
_ok=0
trap '_rc=$?; finish; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'trap : HUP INT TERM PIPE; echo; echo "Stopped."; exit 130' HUP INT TERM PIPE

work=$(trap '' HUP INT TERM; mktemp -d "$tmp/mac-run.XXXXXX") || exit 2
# One run at a time. Each says who it is before it looks for others, so of two
# at least one sees the other; what a dead run left has no such process
echo $$ > "$work/pid" || exit 2
for f in "$tmp"/mac-run.*/pid; do
	p=$(cat "$f" 2> /dev/null)
	[ "$p" != $$ ] && ps -ww -o command= -p "$p" 2> /dev/null | grep '[/ ]mac-run\.sh' > /dev/null || continue
	echo "mac-run: another run of it is going on (process $p); nothing was started" >&2
	exit 2
done

# ---- 1. what this Mac has -------------------------------------------------

bad=0
miss() { echo "mac-run: $*" >&2; bad=1; }
on_mains() { pmset -g batt | grep "AC Power" > /dev/null; }
[ "$(uname -s)" = Darwin ] || { echo "mac-run: this needs a Mac" >&2; exit 2; }
[ "$(sysctl -n kern.hv_vmm_present 2> /dev/null)" = 0 ] || miss "this is a virtual machine; the tests need a real Mac"
[ -f "$game/baseq2/pak0.pak" ] || miss "there is no baseq2/pak0.pak in the game folder"
[ -z "$(git status --porcelain 2>&1)" ] || miss "the checkout has changes of its own (git status)"
if ! xcode-select -p > /dev/null 2>&1; then
	miss "Xcode is missing: install it from the App Store and open it once"
elif ! { echo 'kernel void probe() {}' > "$work/k.metal" &&
	xcrun -sdk macosx metal -c "$work/k.metal" -o "$work/k.air" > /dev/null 2>&1; }; then
	miss "the Metal compiler is missing: with Xcode installed, type  xcodebuild -downloadComponent MetalToolchain"
elif sdk=$(xcrun -sdk macosx --show-sdk-version 2> /dev/null) && [ "${sdk%%.*}" -lt 26 ]; then
	miss "Xcode is too old: it has the SDK of macOS $sdk, and the game needs 26 or later"
fi
on_mains || miss "the Mac runs on its battery: plug it in"
! ioreg -n Root -d1 | grep CGSSessionScreenIsLocked > /dev/null || miss "the screen is locked"
! pgrep -x quake2 > /dev/null || miss "a quake2 is running: quit it first"
disk=none # the scratch folder may be on another one than the checkout
for f in "$top" "$tmp"; do
	set -- $(df -g "$f" | awk 'NR == 2 { print $1, $4 }')
	[ "${1:-}" = "$disk" ] || [ "${2:-0}" -ge 10 ] || miss "less than 10 GB are free on the disk of $f"
	disk=${1:-}
done
[ "$bad" = 0 ] || { echo "mac-run: nothing was started" >&2; exit 2; }

. scripts/lib/supervise.sh
SV_BIN=$(sv_path) || { echo "mac-run: there is no process supervisor" >&2; exit 2; }
commit=$(git rev-parse HEAD) || exit 2
mkdir "$work/cases" "$work/logs" "$work/image" "$work/runs" || exit 2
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

# The rule for the names is that of the download check, and stands there: names
# lists them, and clean takes them out of what it reads
eval "$(sed -n -e '/^names()$/,/^}$/p' -e '/^clean()$/,/^}$/p' scripts/check-mac-download.sh)"
given=$game f=${TMPDIR:-$work}
set -f
names "$top" "$typed" "$(dirname "$rerelease")" "${f%/}" "$(cd "$f" && pwd -P)" > "$work/names"
set +f
[ -n "$(echo Portmanbeau | clean)" ] && [ -n "$(id -un)" ] || { echo "mac-run: the names of this Mac are not known" >&2; exit 2; }
# run_file FILE: a result file of the harness without the names, and without its
# list of the programs that were busy. What stands before a = is no name
run_file()
{
	grep = "$1" | grep -v '^snap\.[a-z]*\.top\.' > "$work/lines"
	cut -d = -f 2- "$work/lines" | clean | paste -d = <(cut -d = -f 1 "$work/lines") -
}
# step STATUS NAME DETAIL [LOG]: the end of LOG is kept with a failure. NAME and
# DETAIL are words of this script and numbers, so no name is looked for in them:
# somebody may be called Sun, or Max
step()
{
	printf '%-8s %s%s\n' "$1" "$2" "${3:+: $3}" | tee -a "${out:?}/steps.txt"
	if [ "$1" = FAIL ] && [ -s "${4:-}" ]; then
		{ echo "== $2"; tail -n 60 "$4" | clean; echo; } >> "${out:?}/failures.txt"
	fi
}
# value FILE KEY
value() { awk -F= -v k="$2" '$1 == k { print $2; exit }' "$1"; }
table() # from the harness's own files, and only for a look that is PASS
{
	local c
	printf '%-24s %-22s %8s %9s %11s %8s %s\n' case 'fps of each run' ms/frame shown/s drawn 'gpu MHz' 'Game Mode'
	while IFS='|' read -r c _; do
		grep "^PASS     speed, $c: " "${out:?}/steps.txt" > /dev/null || { printf '%-24s no result\n' "$c"; continue; }
		awk -F= -v c="$c" '
			function med(k,   i, j, n, t, a) {
				n = split(v[k], a, " ")
				for (i = 2; i <= n; i++) for (j = i; j > 1 && a[j - 1] + 0 > a[j] + 0; j--) { t = a[j]; a[j] = a[j - 1]; a[j - 1] = t }
				return n ? (a[int((n + 1) / 2)] + a[int(n / 2) + 1]) / 2 : "-"
			}
			{ v[$1] = v[$1] " " $2 }
			END {
				f = med("metric.fps")
				printf "%-24s %-22s %8s %9s %11s %8s %s%s\n", c, substr(v["metric.fps"], 2), (f > 0 ? sprintf("%.2f", 1000 / f) : "-"),
					med("metric.presented_rate"), med("metric.drawable_w") "x" med("metric.drawable_h"), med("freq.gpu.mhz"), substr(v["pre.game_mode"], 2),
					(v["snap.before.lowpower"] v["snap.after.lowpower"] ~ /1/ ? "  LOW POWER MODE" : "")
			}' "${work:?}/runs/$c"-[0-9].txt
	done < "${work:?}/list"
}
# lowpower: what the harness saw before and after each run that the table has
lowpower()
{
	cat "${work:?}"/runs/*.txt 2> /dev/null | awk -F= '
		/^snap\.(before|after)\.lowpower=/ { n++; on += $2 == 1; off += $2 == 0 }
		END { print (on ? "ON, in the looks with that mark" (on + off < n ? "; some readings are not known" : "") : n && off == n ? "off" : "not known") }'
}
# cores: how many the GPU has. That output also names the displays, so the number alone is taken
cores()
{
	system_profiler SPDisplaysDataType 2> /dev/null | awk '
		/^ *Total Number of Cores: [0-9]+/ && !n { n = $5 + 0 }
		END { print (n ? n : "not known") }'
}
summary()
{
	{
		echo "Portmanbeau Quake II: tests on a real Mac"
		echo
		echo "Date:     $(date +%Y-%m-%d)"
		echo "Chip:     $(sysctl -n machdep.cpu.brand_string) (GPU cores: $(cores)), $(sysctl -n hw.memsize | awk '{ print $1 / 1073741824 }') GB"
		echo "macOS:    $(sw_vers -productVersion) ($(sw_vers -buildVersion))"
		echo "Xcode:    $(xcodebuild -version 2> /dev/null | tr '\n' ' ')"
		echo "Commit:   $commit"
		echo "Display:  ${points:-not measured} points, ${pixels:-not measured} pixels"
		echo "Power:    plugged in before and after each speed test that has a result; Low Power Mode: $(lowpower)"
		echo "Minutes:  $((SECONDS / 60))${took:+ ($took)}"
		echo "Not here: the gate and its checks of the GPU (step 2 of Making a release, in the manual)"
		[ "$_ok" = 1 ] || { echo; echo "It was stopped before its end."; }
		echo
		cat "${out:?}/steps.txt"
		[ ! -s "${work:?}/list" ] || { echo; table; }
	} > "${out:?}/summary.new" && mv "${out:?}/summary.new" "${out:?}/summary.txt" ||
		{ echo "mac-run: the summary cannot be written" >&2; return; }
	echo "The results are in build/mac-run/$(basename "${out:?}"). To see them and send them:"
	echo "  scripts/mac-run-push.sh"
}
# download: the report of the download check, without the names. After Ctrl-C too
download()
{
	[ -f "${out:?}/quake2-check.txt" ] || return 0
	clean < "${out:?}/quake2-check.txt" > "${out:?}/download.txt"
	rm -f "${out:?}/quake2-check.txt"
}
points= pixels= took=
: > "$work/list"
f=$top/build/mac-run/$(date +%Y-%m-%d-%H%M%S)
mkdir -p "$f/runs" && : > "$f/steps.txt" || exit 2
out=$f	# from here on there are results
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
	if env -u RELEASE_MAC_IDENTITY -u RELEASE_MAC_NOTARY scripts/release-mac.sh --test "$work/image" > "$work/image.log" 2>&1 &&
		image=$(ls "$work"/image/*.dmg); then
		step PASS "the disk image builds"
	else
		step FAIL "the disk image builds" "" "$work/image.log"
	fi
fi
app="$top/build/release/Portmanbeau Quake II.app/Contents/MacOS/quake2"
if make -j"$(sysctl -n hw.ncpu)" macos-app > "$work/build.log" 2>&1 && [ -x "$app" ]; then
	step PASS "the game builds"
else
	app=
	step FAIL "the game builds" "" "$work/build.log"
fi

part building

# ---- 3. the download ------------------------------------------------------

echo
echo "2 of 3: the check of the app"
if [ -n "$image" ]; then
	# without a checksum: one made here would compare the file with itself
	set -- "$image" "$game"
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
else
	step SKIPPED "the download check" "there is no disk image"
fi

part "the check of the app"

# ---- 4. the better models and textures ------------------------------------

fine=0 models=0
if [ -n "$app" ]; then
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
	st=$?
	for f in models textures env players; do
		[ ! -d "$work/finehome/Library/Application Support/Portmanbeau/baseq2/$f" ] ||
			mv "$work/finehome/Library/Application Support/Portmanbeau/baseq2/$f" "$work/fine/baseq2/$f"
	done
	models=$(find "$work/fine/baseq2" -type f -name '*.md5mesh' | wc -l | tr -d ' ')
	n=$(find "$work/fine/baseq2/textures" -type f -name '*.png' 2> /dev/null | wc -l | tr -d ' ')
	# a part of them would give the cost of another set: the game ended by itself, and says that it is
	# through, and that no file failed. It refuses a few of the game's own files, which is no failure
	said() { grep -E "$1" "$work/fine.log" > /dev/null; }
	if [ "$st" = 0 ] && [ "$n" -gt 0 ] && ! said '^upscale_textures: .*( after [0-9]+ of [0-9]+; |; a listing was cut)' &&
		said '^upscale_textures: [0-9]+ written, [0-9]+ skipped, [0-9]+ refused, 0 failed, [0-9]+ bytes, 4x with metalfx, ' &&
		{ [ $# = 0 ] || { [ "$models" -gt 0 ] && said '^import_md5: copied .* failed 0, into '; }; }; then
		fine=1
		step PASS "the better models and textures" \
			"$models models, $n textures of the world, $(du -sm "$work/fine" | cut -f 1) MB, made in $((SECONDS - from)) seconds"
	else
		step FAIL "the better models and textures" "not all were made: $models models, $n textures of the world, status $st" "$work/fine.log"
	fi
fi
part "the better textures"

# ---- 5. the speed tests ---------------------------------------------------

if [ -z "$app" ]; then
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
	step SKIPPED "the speed tests" "the display's size is not known"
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
export BENCH_Q2_BASEDIR=$work/data BENCH_STORE=$work/store BENCH_Q2_LOGS=$work/logs BENCH_Q2_BUILDS=$work/builds BENCH_QUIET_TTL=14400
unset BENCH_Q2_CAPS
bench() { scripts/bench/bench.sh "$@"; }

# kept LOOK: its three result files are in the results, each with its number. The
# harness's own ones stay in $work/runs: a number is never read from a text that
# went through clean
kept()
{
	local f n=0
	bench baseline runs "$work/cases/$1.case" "$commit" > "$work/files" 3<&-
	while IFS= read -r f; do
		n=$((n + 1))
		cp "$f" "$work/runs/$1-$n.txt" && value "$f" metric.fps | grep -xE '[0-9]+(\.[0-9]+)?' > /dev/null &&
			run_file "$f" > "$out/runs/$1-$n.txt" && [ -n "$(value "$out/runs/$1-$n.txt" metric.fps)" ] || { n=0; break; }
	done < "$work/files"
	[ "$n" = 3 ] || { rm -f "${out:?}/runs/$1"-[0-9].txt "${work:?}/runs/$1"-[0-9].txt; return 1; }
}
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
	at=$((at + 1)) told=
	# the battery may give another speed: a look waits for the plug, while there is time for one
	while ! on_mains; do
		[ -n "$end" ] || end=$((SECONDS + minutes * 60))
		[ "$SECONDS" -lt "$end" ] || { told=1; break; }
		[ -n "$told" ] || echo "         the Mac runs on its battery: plug it in, and the tests go on"
		told=1
		sleep 20
	done
	if [ -n "$end" ] && [ "$SECONDS" -ge "$end" ]; then
		lost=1
		step SKIPPED "speed, $c" "the $minutes minutes were over${told:+, and the Mac runs on its battery}"
		continue
	fi
	case_file "$c" "$settings"
	case $c in fine-*) BENCH_Q2_BASEDIR=$work/fine ;; *) BENCH_Q2_BASEDIR=$work/data ;; esac
	echo "         test $at of $total: $c$(left "$SECONDS")"
	st=1
	for try in 1 2; do # a second time, as a run is refused when the Mac was busy
		bench baseline put "$work/cases/$c.case" "$commit" > "$work/$c.log" 2>&1 < /dev/null 3<&-
		st=$?
		[ "$st" != 0 ] && on_mains || break
		# too slow for its time limit: so it would be again
		! grep "did not end before the TERM" "$work/$c.log" > /dev/null || break
	done
	# the harness builds the game once more in the first case, which does not count
	[ -n "$end" ] || end=$((SECONDS + minutes * 60))
	if ! on_mains; then
		lost=1
		step FAIL "speed, $c" "no result: the Mac ran on its battery"
	elif [ "$st" = 0 ] && kept "$c"; then
		any=1
		step PASS "speed, $c" "fps $(for f in "$work/runs/$c"-[0-9].txt; do value "$f" metric.fps; done | tr '\n' ' ')"
	else
		lost=1
		[ "$st" != 0 ] || st="0, but not three files with a frame rate"
		step FAIL "speed, $c" "no result: status $st" "$work/$c.log"
		# status 1 is a Mac that was busy, which passes
		if [ "$any" = 0 ] && [ "${st%%,*}" -gt 1 ]; then
			step SKIPPED "the other speed tests" "the first and simplest one cannot run, so they would not either"
			break
		fi
	fi
done 3< "$work/list"

part "the speed tests"
! grep '^FAIL ' "$out/steps.txt" > /dev/null || lost=1
_ok=1
exit "$lost"
