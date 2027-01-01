#!/bin/bash
# scripts/pins/bloom-limit.sh -- the bloom takes nothing from a frame and stays under its limit (TASK425).
# bash 3.2; needs python3 (standard library only).
#
#   bloom-limit.sh               record the pin scenarios rt-ao-entities and bloom, then compare their frames
#   bloom-limit.sh <off> <on>    compare two folders of such frames, <off> without the bloom and <on> with it
#
# The two scenarios differ in r_bloom alone and are recorded with one seed, so a frame of the one is the frame of
# the other without and with the bloom. For each pixel of each pair of frames:
#   - no channel is darker with the bloom;
#   - no channel gains more, in linear light, than 0.6 of what the pixel's brightest channel has below white
#     (MTL_BLOOM_TOP in common/mtl_bloom_math.h), rounded up to a byte: white stays white, and nothing is washed out.
# One line a frame that breaks one of them, then a line of counts, with the frames that are the same byte for byte
# (no light source is in view). Exit status: 0 both hold; 1 a frame breaks one, or no frame has a halo, since both
# were then held to nothing; 2 the usage, a record that failed, or folders that do not fit each other.
# That a view without a source does not change at all is held where the sources are known: tests/metal/
# rmb_look_probe.m and rm_bloom_test.c. A frame here does not say whether it has one.
#
# The records are scripts/pins.sh's, with its settings (PINS_BASEDIR, PINS_STORE, PINS_BIN, BENCH_LOCK), a window of
# 640 x 480, and here by default PINS_SEED 1 and every 3rd frame of the demo (PINS_EVERY).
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
*) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac

# the frames by name, in the order they were captured; the names differ only in the scenario's
frames=()
for f in "$off"/*.tga "$on"/*.tga; do
	[ -f "$f" ] || { echo "bloom-limit: no frames: $f" >&2; exit 2; }
	frames+=("$f")
done

python3 -I - "${frames[@]}" <<'EOF'
import math
import os
import struct
import sys

TOP = 0.6


def linear(b):
    c = b / 255
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def byte(v):
    return 255 * (v * 12.92 if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055)


LINEAR = [linear(b) for b in range(256)]
# MOST[m][c]: the most that a channel of the byte c may be with the bloom, in a pixel whose brightest channel is m
MOST = [[min(255, math.ceil(byte(LINEAR[c] + TOP * (1 - LINEAR[m])))) for c in range(256)] for m in range(256)]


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

same = halo = broken = 0
for a, b in zip(off, on):
    wa, ha, ca = tga(a)
    wb, hb, cb = tga(b)
    if (wa, ha) != (wb, hb):
        fail(a + ' and ' + b + ' differ in size')
    if ca == cb:
        same += 1
        continue
    halo += 1
    darker = over = 0
    for old, new in zip(zip(*ca), zip(*cb)):
        if old != new:
            most = MOST[max(old)]
            for x, y in zip(old, new):
                darker += y < x
                over += y > most[x]
    if darker or over:
        broken += 1
        print('%s: %d channels are darker with the bloom, %d brighter than its limit' % (os.path.basename(a), darker, over))
print('bloom-limit: %d frames, %d with a halo and %d the same byte for byte; %d break the limit' %
      (len(off), halo, same, broken))
sys.exit(0 if halo and not broken else 1)
EOF
