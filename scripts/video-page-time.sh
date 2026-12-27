#!/bin/bash
# scripts/video-page-time.sh: how long a frame takes with a Video page open, at two commits (TASK390).
#
# Usage: video-page-time.sh --take-screen <before> <after>
#   It opens a window of the game again and again for about ten minutes, after two builds, and holds the bench
#   lock as a timing: nobody may use the Mac meanwhile. --take-screen says that they know.
#   PINS_BASEDIR names the directory that holds baseq2/, the game data (doc/100_renderpins.md).
#
# Each run loads base1, opens the page "Video" and leaves it alone; the picture behind it stands still (FIX533), so a
# frame is the menu over a kept picture. Before and after take turns, three runs each, at 640x360 and 1920x1080. The
# frames that the renderer presented in a second are read from metal_stats, and printed with the milliseconds that one took.
# vid_maxfps is 999: near 1.0 ms a figure says only that the frame is no slower than that.
# The display can hold a window at its own rate even with r_vsync 0 (8.3 ms at 120 Hz): there the same is true of that.
#
# It writes into a scratch directory of its own, which it removes: no picture is taken and nothing is kept.
#
# Exit status: 0 the table is complete; 1 a build or a run failed; 2 a usage error; else bench.sh's lock run's.
set -u
export LC_ALL=C
here=$(cd "$(dirname "$0")/.." && pwd -P) && cd "$here" || exit 2
die() { echo "video-page-time: $1" >&2; exit "${2:-1}"; }
if [ "${1:-}" != --take-screen ] || [ $# -ne 3 ]; then
	sed -n '/^# Usage: /,/^#$/s/^# \{0,1\}//p' "$here/scripts/video-page-time.sh" >&2
	exit 2
fi
before=$(git rev-parse -q --verify "$2^{commit}") || die "no commit $2" 2
after=$(git rev-parse -q --verify "$3^{commit}") || die "no commit $3" 2
[ -d "${PINS_BASEDIR:-}/baseq2" ] || die "PINS_BASEDIR must name the directory that holds baseq2/" 2
if [ -z "${VIDEO_PAGE_LOCKED:-}" ]; then
	VIDEO_PAGE_LOCKED=1 exec scripts/bench/bench.sh lock run --quiet video-page -- "$here/scripts/video-page-time.sh" "$@"
fi

# shellcheck source=/dev/null
. scripts/lib/supervise.sh
sv=$(sv_path) || die "no process supervisor"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/video-page.XXXXXX") || die "no scratch directory"
_ok=0
trap '_rc=$?; rm -rf "${scratch:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 143' INT TERM HUP

build() { # <commit> <name>
	mkdir -p "$scratch/$2" && git archive "$1" | tar -xf - -C "$scratch/$2" || return 1
	"$sv" --timeout 1800 --grace 10 -- make -C "$scratch/$2" -j4 client game ref_metal > "$scratch/$2.log" 2>&1 < /dev/null ||
		{ tail -n 20 "$scratch/$2.log" >&2; return 1; }
	# the level is up long before the last of these frames
	{
		echo 'map base1'
		echo 'alias w1 "wait;wait;wait;wait;wait;wait;wait;wait;wait;wait"'
		echo 'alias w2 "w1;w1;w1;w1;w1;w1;w1;w1;w1;w1"'
		echo 'alias w3 "w2;w2;w2;w2;w2"'
		echo 'w3'
		echo 'menu_video'
	} > "$scratch/$2/release/baseq2/video_page.cfg"
}

SECONDS_A_RUN=40
run() { # <name> <w> <h>: the frames presented in a second, with the page open
	log=$scratch/run.log
	"$sv" --timeout "$SECONDS_A_RUN" --grace 10 -- "$scratch/$1/release/quake2" -datadir "$PINS_BASEDIR" -portable \
		+set vid_renderer metal +set vid_fullscreen 0 +set r_mode -1 +set r_customwidth "$2" +set r_customheight "$3" \
		+set r_vsync 0 +set vid_maxfps 999 +set s_initsound 0 +set metal_stats 1 +set metal_rate_start 20 \
		+exec video_page.cfg > "$log" 2>&1 < /dev/null
	# the menu was open, and over a picture that stood still
	grep -Eq 'menu: [0-9]+ scenes drawn, [1-9][0-9]{2,} frames without one' "$log" || { tail -n 20 "$log" >&2; return 1; }
	sed -n 's/.* \([0-9.]*\) presented a second over .*/\1/p' "$log" | tail -n 1 | grep .
}

build "$before" before || die "the commit before does not build"
build "$after" after || die "the commit after does not build"
printf '%-10s %-7s %10s %9s\n' size commit frames/s ms/frame
for size in 640x360 1920x1080; do
	for turn in 1 2 3; do
		for name in before after; do
			fps=$(run "$name" "${size%x*}" "${size#*x}") || die "run $turn of $name at $size gave no figure"
			awk -v s="$size" -v n="$name" -v f="$fps" 'BEGIN { printf "%-10s %-7s %10.1f %9.3f\n", s, n, f, (f > 0) ? 1000 / f : 0 }'
		done
	done
done && _ok=1
