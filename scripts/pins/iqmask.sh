#!/bin/bash
# The region masks of one planned frame (TASK110 slice 3b; scripts/iqdrive.sh, step 4).
#
#   scripts/pins/iqmask.sh <imgq> <material frame> <region frame> <prefix> <error file>
#
# Makes <prefix>-textured.tga, -silhouettes.tga, -water.tga, -sky.tga, -particles.tga and -weapon.tga from the
# frame of the material capture (iq-mask-mat: textured, silhouettes, sky) and the frame of the region capture
# (iq-mask-region: water, particles, weapon) with imgq
# --matmask, --edge and --minus. imgq's standard error goes to <error file>. Fails closed: when any imgq call exits
# non-zero (imgq exits 2 when a pixel is no material id), the mask it should have made is removed, the region and
# imgq's first line are named on standard error, and the exit status is 1 after every region was tried.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
export LC_ALL=C
[ $# -eq 5 ] || { echo "usage: iqmask.sh <imgq> <material frame> <region frame> <prefix> <error file>" >&2; exit 2; }
imgq=$1 mat=$2 reg=$3 p=$4 err=$5
rc=0
# one <region> <imgq arguments...>
one() {
	local r=$1
	shift
	if ! "$imgq" "$@" 2> "$err"; then
		echo "iqmask: the $r mask failed: $(head -n 1 "$err")" >&2
		rm -f "$p-$r.tga"
		rc=1
	fi
}
one solid --matmask "$mat" "$p-solid.tga" 1,2
# the water is region 3 of the region view, not material id 3 of the material view: the material view marks only an opaque
# warped surface (its raster's id), and the translucent water of the game (base1's pool) is a forward draw there, so the
# material view holds the surface behind it (TASK246, docs/runbook/TASK246.md)
one water --matmask "$reg" "$p-water.tga" 3
one sky --matmask "$mat" "$p-sky.tga" 4
one silhouettes --edge "$mat" "$p-silhouettes.tga"
if [ -f "$p-solid.tga" ] && [ -f "$p-silhouettes.tga" ]; then
	one textured --minus "$p-solid.tga" "$p-silhouettes.tga" "$p-textured.tga"
fi
one particles --matmask "$reg" "$p-particles.tga" 5
one weapon --matmask "$reg" "$p-weapon.tga" 6
rm -f "$p-solid.tga"
_ok=1
exit "$rc"
