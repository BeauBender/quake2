#!/bin/bash
# scripts/notify-lines.sh: which lines the Metal renderer draws over the game, in each look (FIX558).
#
# Usage: PINS_BASEDIR=<the directory that holds baseq2/> scripts/notify-lines.sh [--build]
#   It opens a window of 640x360 seven times, for about 15 seconds each, and ends by itself.
#   --build builds the game first (make client game ref_metal); without it release/ is run as it is.
#
# Each run starts base1 in one look, changes the scaler, HDR, the ray-traced effects and the player's skin while the
# map runs, goes on to base2 and asks for one answer (metal_hdr_probe, whose usage line is one). The characters
# that the console draws over the game are read from the record of the renderer's calls (pins_record).
#
# A run is ok when no line of the renderer is drawn but that answer and what says that this Mac cannot do something
# (printed as "told"), and the console's text has the reports. The last line says ok or FAIL. A Mac without ray
# tracing has no lines of the sun and the structures; the run says so and proves nothing of them.
#
# It writes into a scratch directory of its own, which it removes: no picture is taken and nothing is kept.
#
# Exit status: 0 ok; 1 a line is drawn, or a run failed; 2 a usage error.
set -u
export LC_ALL=C
here=$(cd "$(dirname "$0")/.." && pwd -P) && cd "$here" || exit 2
die() { echo "notify-lines: $1" >&2; exit "${2:-1}"; }
build=0
if [ "${1:-}" = --build ]; then build=1; shift; fi
[ $# = 0 ] && [ -d "${PINS_BASEDIR:-}/baseq2" ] || { sed -n '/^# Usage: /,/^#$/s/^# \{0,1\}//p' "$here/scripts/notify-lines.sh" >&2; exit 2; }
data=$(cd "$PINS_BASEDIR" && pwd -P) || exit 2
if [ "$build" = 1 ]; then
	scripts/bench/bench.sh lock run --quiet build -- make -j4 client game ref_metal > /dev/null || die "the game does not build"
fi

# shellcheck source=/dev/null
. scripts/lib/supervise.sh
sv=$(sv_path) || die "no process supervisor"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/notify-lines.XXXXXX") || die "no scratch directory"
_ok=0
trap '_rc=$?; rm -rf "${scratch:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 143' INT TERM HUP
mkdir -p "$scratch/game/baseq2" "$scratch/home" "$scratch/pins" &&
	cp release/quake2 release/ref_metal.dylib release/ref_metal.metallib "$scratch/game/" &&
	cp release/baseq2/game.dylib "$scratch/game/baseq2/" || die "release/ has no whole build: run it with --build"

{
	echo 'alias w10 "wait;wait;wait;wait;wait;wait;wait;wait;wait;wait"'
	echo 'alias w60 "w10;w10;w10;w10;w10;w10"'
	echo 'map base1'
	echo 'w60;w60;w60'
	for set in 'r_metalfx 1' 'r_metalfx_scale 0.5' 'r_metalfx 2' 'r_metalfx 0' 'r_hdr 1' 'r_hdr_peak 3' 'r_hdr 0' \
		'r_rt_sun 1' 'r_rt_shadows 1;r_rt_ao 1;r_rt_water 1' 'r_rt_sun 0;r_rt_shadows 0;r_rt_ao 0;r_rt_water 0' \
		'r_md5 1' 'skin female/jezebel' 'skin cyborg/oni911'; do
		echo "$set;w10;w10;w10"
	done
	echo 'map base2'
	echo 'w60;w60;w60'
	echo 'metal_hdr_probe'
	echo 'w10'
	echo 'condump notify'
	echo 'quit'
} > "$scratch/game/baseq2/notify.cfg"

# the rows of characters drawn in a frame with a view of the game, each once, in the order they came
cat > "$scratch/rows.py" <<'EOF'
import struct
import sys

# the types of the record's first version (refrec_type_t, src/client/vid/header/refrecord.h)
BEGINFRAME, RENDERFRAME, ENDFRAME, CHAR = 7, 8, 10, 15
data = open(sys.argv[1], "rb").read()
magic, version, _api, flags, end = struct.unpack_from("<8s4I", data)
if magic != b"Q2REFREC" or version != 1 or flags & 1 or not 64 <= end <= len(data):
    sys.exit("the record is not whole, or of another version")
pos, frames, seen, view, chars = 64, 0, {}, False, []
while pos + 8 <= end:
    kind, _, size = struct.unpack_from("<HHI", data, pos)
    if kind == BEGINFRAME:
        view, chars = False, []
    elif kind == RENDERFRAME:
        view = True
    elif kind == CHAR:
        chars.append(struct.unpack_from("<3i", data, pos + 8))
    elif kind == ENDFRAME and view:
        frames += 1
        row, at = "", None
        for x, y, num in chars + [(-1, None, 32)]:
            if at is not None and (y != at[1] or x <= at[0]):
                seen.setdefault(row.strip(), frames)
                row = ""
            row += chr(num & 127) if num & 127 >= 32 else " "
            at = (x, y)
    pos += (8 + size + 3) & ~3
print("frames", frames)
for row in seen:
    if row:
        print("row", row)
EOF
bad=0 rt=0
run() { # <name> <the lines that the text must hold on a Mac that traces rays> <+set arguments>
	local name=$1 want=$2 log=$scratch/run.log text=$scratch/game/baseq2/notify.txt rows=$scratch/rows drawn told w
	shift 2
	rm -f "$text" "$scratch/pins/trace.q2r" "$scratch/game/baseq2/config.cfg"
	HOME=$scratch/home "$sv" --timeout 120 --grace 10 -- "$scratch/game/quake2" -datadir "$data" -portable \
		+set vid_renderer metal +set vid_fullscreen 0 +set r_mode -1 +set r_customwidth 640 +set r_customheight 360 \
		+set r_hudscale 1 +set r_consolescale 1 +set vid_maxfps 60 +set s_initsound 0 \
		+set pins_dir "$scratch/pins" +set pins_record trace.q2r "$@" +exec notify.cfg > "$log" 2>&1 < /dev/null
	if ! [ -s "$text" ] || ! python3 -I "$scratch/rows.py" "$scratch/pins/trace.q2r" > "$rows"; then
		tail -n 5 "$log" >&2
		echo "$name: FAIL: the run did not end as it should"
		bad=1
		return
	fi
	drawn=$(sed -n 's/^row //p' "$rows" | grep -E '^(ref_metal|r_md5):' || true)
	told=$(printf '%s\n' "$drawn" | grep -E 'not supported|cannot be made|shown at SDR|no ray tracing|16-bit SDR look' || true)
	drawn=$(printf '%s\n' "$drawn" | grep -vE 'not supported|cannot be made|shown at SDR|no ray tracing|16-bit SDR look' || true)
	if grep -q 'ref_metal: ray tracing: [a-z-]* path' "$log"; then rt=1; else want=; fi
	echo "$name: $(sed -n 's/^frames //p' "$rows") frames of the game, $(grep -cE '^(ref_metal|r_md5):' "$text") lines of the renderer in the console's text"
	[ -z "$told" ] || printf '%s\n' "$told" | sed 's/^/  told: /'
	if [ -n "$drawn" ]; then
		printf '%s\n' "$drawn" | sed 's/^/  FAIL: drawn over the game: /'
		bad=1
	fi
	grep -q '^row usage: metal_hdr_probe' "$rows" || { echo "  FAIL: the answer to a command is not drawn"; bad=1; }
	for w in r_md5: $want; do
		grep -q "^$w" "$text" || { echo "  FAIL: the console's text has no line $w"; bad=1; }
	done
}

built='ref_metal:.rt:.maps' sun='ref_metal:.rt.sun:'
run "Stock" "$built $sun" +set r_presentation 0
run "Enhanced" "$built $sun" +set r_presentation 1
run "Retro" "" +set r_presentation 2
run "Ray traced" "$built" +set r_presentation 3
# what the graphics presets write (gfx_rows and gfx_looks, src/client/menu/vidrules.c), for each kind of look
fine='+set r_anisotropic 16 +set r_md5 1 +set r_retexturing 1'
light='+set r_rt_shadows 1 +set r_rt_sun 1 +set r_rt_ao 1 +set r_rt_water 1 +set r_rt_gunshadow 1'
# shellcheck disable=SC2086 # word lists
{
	run "a preset with Stock" "$built $sun" +set r_presentation 0 $fine
	run "a preset with Enhanced" "$built $sun" +set r_presentation 0 $light +set r_metalfx 2 +set r_metalfx_scale 0.5 $fine
	run "a preset with Ray traced" "$built" +set r_presentation 3 $light +set r_metalfx 2 +set r_metalfx_scale 0.75 +set r_hdr 1 $fine
}
[ "$rt" = 1 ] || echo "notify-lines: this Mac traces no rays: nothing is shown here of the sun's and the structures' lines"
if [ "$bad" != 0 ]; then
	echo "notify-lines: FAIL"
	exit 1
fi
echo "notify-lines: ok: no report of the renderer is drawn over the game" && _ok=1
