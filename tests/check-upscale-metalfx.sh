#!/bin/sh
# Invariant (TASK124, decision 0012): the metalfx backend of
# upscale_textures (src/client/cl_upscale_metalfx.m) scales only inside
# a run, refuses with its reason when unsupported (and the menu's check
# then gives that reason), and on a Metal device with MetalFX scales a
# synthetic tile at 2x and 4x to the same bytes every time, with
# MetalFX's alpha 255 everywhere, which is why CL_UpscaleRGBA sets the
# alpha from the indices.
#
# It builds tests/metal/upscale_metalfx_test.m with the backend file
# alone and the test-only switch UPSCALE_METALFX_TEST (with ASAN and
# UBSAN where the compiler has them), and runs it under a time bound.
# The padding, crop and alpha of the tile are unit tests
# (tests/unit/test_cl_upscale.c). Only on macOS: elsewhere the backend
# is not built and the check says it skipped.
#
# UPSCALE_METALFX_REQUIRE=1 (opt in) makes "no Metal device" and
# "unsupported here" (a device without MetalFX's spatial scaler) fail the
# check instead of passing it: set it on a host that is known to have
# MetalFX, the M6, so a run that quietly tested nothing is red. Without
# it those two outcomes pass, so the gate stays green elsewhere.

set -u

cd "$(dirname "$0")/.." || exit 1
# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. tests/lib/sanitize.sh

if [ "$(uname -s)" != Darwin ]; then
	[ "${UPSCALE_METALFX_REQUIRE:-0}" != 1 ] || { echo "check-upscale-metalfx: UPSCALE_METALFX_REQUIRE=1 and this is not macOS"; exit 1; }
	echo "check-upscale-metalfx: skipped: not macOS"
	exit 0
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/upscale-metalfx.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

cc=${CC:-cc}
bound=${UPSCALE_METALFX_CHECK_SECONDS:-120}

case $bound in
	''|*[!0-9]*)
		echo "check-upscale-metalfx: UPSCALE_METALFX_CHECK_SECONDS is not a whole number of seconds"
		exit 1
		;;
esac

san="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
printf 'int main(void){return 0;}\n' > "${tmp:?}/probe.c"

if ! { $cc $san -o "${tmp:?}/probe" "${tmp:?}/probe.c" >/dev/null 2>&1 && "${tmp:?}/probe" >/dev/null 2>&1; }; then
	echo "check-upscale-metalfx: $cc cannot build with ASAN and UBSAN; running without them"
	san=
fi

# shellcheck disable=SC2086 # san is a word list
if ! $cc -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 $san \
	-DUPSCALE_METALFX_TEST -Isrc/client -o "${tmp:?}/upscale_metalfx_test" \
	tests/metal/upscale_metalfx_test.m src/client/cl_upscale_metalfx.m \
	-framework Foundation -framework Metal -weak_framework MetalFX \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-upscale-metalfx: the host test does not build"
	exit 1
fi

# The test runs under perl's alarm: SIGALRM ends the test itself once the
# bound has passed (status 142), so there is no watchdog process and no
# pid to signal after it was reaped.
require=${UPSCALE_METALFX_REQUIRE:-0}
status=0
ASAN_OPTIONS=symbolize=0:abort_on_error=0 perl -e 'alarm shift; exec @ARGV or exit 127' \
	"$bound" "${tmp:?}/upscale_metalfx_test" > "${tmp:?}/run.out" 2>&1 || status=$?

cat "${tmp:?}/run.out"

if [ "$status" = 142 ]; then
	echo "check-upscale-metalfx: the host test outlived its $bound s bound and was stopped"
	exit 1
fi

if [ "$status" != 0 ]; then
	echo "check-upscale-metalfx: the host test failed (exit $status)"
	exit 1
fi

if [ "$require" = 1 ] && grep -q -e 'skipped: no Metal device' -e 'unsupported here' "${tmp:?}/run.out"; then
	echo "check-upscale-metalfx: UPSCALE_METALFX_REQUIRE=1 and MetalFX is not usable here"
	exit 1
fi

if grep -q 'skipped: no Metal device' "${tmp:?}/run.out"; then
	[ "${UPSCALE_METALFX_REQUIRE:-0}" != 1 ] || { echo "check-upscale-metalfx: UPSCALE_METALFX_REQUIRE=1 and there is no Metal device"; exit 1; }
	echo "check-upscale-metalfx: skipped: no Metal device"
	_ok=1
	exit 0
fi

last=$(tail -n 1 "${tmp:?}/run.out")

case $last in
	"upscale_metalfx_test: "*" passed, 0 failed") ;;
	*)
		echo "check-upscale-metalfx: the host test printed no result line"
		exit 1
		;;
esac

echo "check-upscale-metalfx: OK (${last#upscale_metalfx_test: })" && _ok=1
