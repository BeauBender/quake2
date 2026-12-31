#!/bin/bash
# scripts/pins/bloom-limit.sh -- a room with nothing bright in it is the same with the bloom (TASK425).
# bash 3.2; needs python3 (standard library only).
#
#   bloom-limit.sh               record the pin scenarios rt-ao-entities and bloom, then compare their frames
#   bloom-limit.sh <off> <on>    compare two folders of such frames, <off> without the bloom and <on> with it
#
# The two scenarios differ in r_bloom alone and are recorded with one seed, so a frame of the one is the frame of
# the other without and with the bloom. The limit, for each pair of frames:
#   dim      no pixel of the frame without the bloom is above the byte 195, the last one that spreads nothing
#            (common/mtl_bloom_math.h): the two frames are the same, byte for byte;
#   bright   any other frame: no channel of any pixel is darker with the bloom.
# The status bar counts as part of the frame, so a frame whose only bright pixels are its digits is a bright one.
# One line a frame that breaks the limit, then a line of counts. Exit status: 0 the limit holds; 1 a frame breaks it,
# or none was dim, or none of the bright ones had a halo, since the limit was then held to nothing; 2 the usage, a
# record that failed, or folders that do not fit each other.
#
# The records are scripts/pins.sh's, with its settings (PINS_BASEDIR, PINS_STORE, PINS_BIN, BENCH_LOCK), a window of
# 640 x 480, and here by default PINS_SEED 1 and every 3rd frame of the demo (PINS_EVERY), which finds a few dim ones.
set -u
LC_ALL=C; export LC_ALL
here=$(cd "$(dirname "$0")" && pwd -P)
command -v python3 > /dev/null 2>&1 || { echo "bloom-limit: python3 is not on PATH" >&2; exit 2; }

case $# in
2) off=$1 on=$2 ;;
0)
	export PINS_SEED="${PINS_SEED:-1}" PINS_EVERY="${PINS_EVERY:-3}"
	for s in rt-ao-entities bloom; do
		said=$("$here/../pins.sh" record metal "$s" --replace) || { printf '%s\n' "$said"; echo "bloom-limit: $s was not recorded" >&2; exit 2; }
		dir=$(printf '%s\n' "$said" | sed -n 's/^recorded [0-9]* frames: //p')
		[ -d "$dir" ] || { printf '%s\n' "$said"; echo "bloom-limit: the record of $s named no folder" >&2; exit 2; }
		echo "$s: $dir"
		if [ "$s" = bloom ]; then on=$dir; else off=$dir; fi
	done
	;;
*) sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac

# the frames by name, in the order they were captured; the names differ only in the scenario's
frames=()
for f in "$off"/*.tga "$on"/*.tga; do
	[ -f "$f" ] || { echo "bloom-limit: no frames: $f" >&2; exit 2; }
	frames+=("$f")
done

python3 -I - "${frames[@]}" <<'EOF'
import os
import struct
import sys

DIM = 195


def fail(text):
    print('bloom-limit: ' + text, file=sys.stderr)
    raise SystemExit(2)


def tga(path):
    with open(path, 'rb') as f:
        b = f.read()
    if len(b) < 18:
        fail(path + ': not a TGA file')
    w, h, bpp = struct.unpack('<HHB', b[12:17])
    n = bpp // 8
    px = b[18 + b[0]:18 + b[0] + w * h * n]
    if b[2] != 2 or n not in (3, 4) or not px or len(px) != w * h * n:
        fail(path + ': not an uncompressed TGA of 24 or 32 bits')
    return w, h, [px[c::n] for c in range(3)]


def number(path):
    return os.path.basename(path).rsplit('-', 1)[-1]


paths = sys.argv[1:]
half = len(paths) // 2
off, on = paths[:half], paths[half:]
if len(paths) % 2 or [number(p) for p in off] != [number(p) for p in on]:
    fail('the two folders do not hold the same frames')

dim = halo = broken = 0
for a, b in zip(off, on):
    wa, ha, ca = tga(a)
    wb, hb, cb = tga(b)
    if (wa, ha) != (wb, hb):
        fail(a + ' and ' + b + ' differ in size')
    top = max(max(c) for c in ca)
    differ = [(x, y) for p, q in zip(ca, cb) if p != q for x, y in zip(p, q) if x != y]
    darker = sum(y < x for x, y in differ)
    if top <= DIM:
        dim += 1
    elif differ:
        halo += 1
    if darker or (top <= DIM and differ):
        broken += 1
        print('%s: its brightest byte is %d; with the bloom %d channels differ, %d of them darker' %
              (os.path.basename(a), top, len(differ), darker))
print('bloom-limit: %d frames, %d dim, %d bright and %d of those with a halo; %d break the limit' %
      (len(off), dim, len(off) - dim, halo, broken))
sys.exit(0 if dim and halo and not broken else 1)
EOF
