#!/bin/sh
# Invariant: the gl1, gl3 and software renderers refuse a face whose edge count
# or light offset the map makes out of range (FIX17, defects D10 and D12 of
# docs/audits/asset-loaders.md).
#
# tests/refresh/refresh_bounds_test.c compiles the real loader of each renderer
# whole (gl1_model.c with gl1_warp.c, gl3_model.c with gl3_warp.c, sw_model.c)
# and feeds its Mod_LoadFaces a crafted face, with ASAN and UBSAN. A warp face
# of more than 60 edges and a lightofs whose run of samples leaves the
# lighting lump must come back as an ERR_DROP refusal, never as an overrun of
# vec3_t verts[64] or a read past lightdata. ref_metal's equivalent is in
# tests/metal/rm_host_test.c (check-ref-metal.sh).
#
# Usage: tests/check-refresh-bounds.sh   (from anywhere)
set -eu
export LC_ALL=C

here=$(cd "$(dirname "$0")/.." && pwd)
cd "$here"

tmp=$(mktemp -d)
trap 'rm -rf "${tmp:?}"' EXIT INT TERM

fail=0
for r in gl1 gl3 soft; do
	if ! tests/refresh/build.sh "$r" "$tmp" > "$tmp/cc.out" 2>&1; then
		cat "$tmp/cc.out"
		echo "check-refresh-bounds: tests/refresh/refresh_bounds_test.c does not build for $r" >&2
		fail=1
	elif ! "$tmp/t_$r" > "$tmp/out" 2>&1; then
		cat "$tmp/out"
		echo "check-refresh-bounds: the $r loader took a bad face" >&2
		fail=1
	else
		echo "check-refresh-bounds: $r: $(tail -n 1 "$tmp/out")"
	fi
done

[ "$fail" = 0 ] || exit 1
echo "check-refresh-bounds: ok"
