#!/bin/sh
# Invariant: the client ignores SDL3_DYNAMIC_API (TASK64) and the three SDL
# hint variables that name a library to load (FIX406).
#
# FIX406: SDL_GetHint falls back to the environment, and SDL passes the value
# of SDL_OPENGL_LIBRARY (video/cocoa/SDL_cocoaopengl.m:232, video/SDL_egl.c:377),
# SDL_VULKAN_LIBRARY (video/cocoa/SDL_cocoavulkan.m:114,
# video/offscreen/SDL_offscreenvulkan.c:85) and SDL_EGL_LIBRARY
# (video/SDL_egl.c:437) to SDL_LoadObject. These are all the hints of the
# sources third_party/sdl3.make builds that name a library: the other
# SDL_LoadObject callers there (misc/SDL_libusb.c, SDL_egl.c's d3dcompiler
# and the Windows-only ones) take a compiled-in name or SDL_HINT_VIDEO_WIN_D3DCOMPILER
# (Windows, not built); SDL_HINT_OPENVR_LIBRARY is read by
# video/openvr/SDL_openvrvideo.c, which the build does not compile. main
# clears the three before the first SDL call. This check runs the client with
# vid_renderer gl1 and SDL_OPENGL_LIBRARY (and the other two) naming a scratch
# dylib whose constructor writes a marker file when dlopen loads it.
#
# The vendored SDL3 keeps its dynamic API (src/dynapi) enabled, and the
# statically linked SDL forwards every call to the library the environment
# variable SDL3_DYNAMIC_API names. The client's main clears the variable
# before the first SDL call (src/backends/unix/main.c). This builds the client
# in a scratch copy of the tree (as tests/check-unit-sanitizers.sh does, so
# the checkout's release/ and build/ are neither read nor written, and an
# untracked config.mk or a DEBUG or STATIC_MODULES in the environment cannot
# change the build)
# (macOS only: only there is SDL built from the vendored source with the
# dynamic API on), builds a scratch dylib that exports SDL_DYNAPI_entry and
# writes a marker file when SDL calls it, and runs the client with the
# variable naming that dylib. The client runs in an empty scratch data
# directory and quits: it initialises SDL, finds no renderer and no game, and
# exits, so no game data is read or needed. It runs from a copy of the
# binary in the scratch directory. The marker must not exist
# afterwards, and the run must have reached the refresher initialisation, so
# a client that exits before SDL starts cannot pass.
#
# Usage: tests/check-sdl-dynapi.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

if [ "$(uname -s)" != Darwin ]; then
	echo "check-sdl-dynapi: skipped, macOS only"
	exit 0
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-sdl-dynapi.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT INT TERM

tree="${tmp:?}/tree"
mkdir -p "${tree:?}/third_party"
cp -R Makefile src "${tree:?}/"
cp third_party/sdl3.make "${tree:?}/third_party/"
ln -s "$PWD/third_party/SDL3" "${tree:?}/third_party/SDL3"

if ! BENCH_LOCK="${BENCH_LOCK:-0}" make -C "${tree:?}" -j4 QUIET=1 DEBUG= STATIC_MODULES= client ref_gl1 >"$tmp/build.log" 2>&1; then
	tail -20 "$tmp/build.log"
	echo "check-sdl-dynapi: FAIL: the client did not build"
	exit 1
fi

cat >"$tmp/dyn.c" <<'CEOF'
#include <stdio.h>
#include <stdlib.h>
int SDL_DYNAPI_entry(unsigned version, void *table, unsigned size)
{
	const char *mark = getenv("DYNAPI_MARK");
	FILE *f = mark ? fopen(mark, "w") : NULL;
	(void)version; (void)table; (void)size;
	if (f) { fputs("called\n", f); fclose(f); }
	return -1;
}
CEOF
cc -dynamiclib -o "$tmp/dyn.dylib" "$tmp/dyn.c"
cat >"$tmp/lib.c" <<'CEOF'
#include <stdio.h>
#include <stdlib.h>
__attribute__((constructor)) static void loaded(void)
{
	const char *mark = getenv("LIB_MARK");
	FILE *f = mark ? fopen(mark, "w") : NULL;
	if (f) { fputs("loaded\n", f); fclose(f); }
}
CEOF
cc -dynamiclib -o "$tmp/lib.dylib" "$tmp/lib.c"
mkdir "$tmp/data"
# ref_gl1 reads pics/colormap.pcx before it creates its window and loads the
# OpenGL library, and no game data is present: a 2x2 8-bit PCX with a
# 768-byte palette stands in for it.
mkdir -p "$tmp/data/baseq2/pics"
perl -e 'print pack("CCCC v4 v2 x48 x C v v x58", 10, 5, 1, 8, 0, 0, 1, 1, 72, 72, 1, 2, 1), "\x00" x 4, "\x0c", "\x00" x 768' >"$tmp/data/baseq2/pics/colormap.pcx"

# The scratch directory is the data directory and the working directory, and
# the client runs from a copy in it: with -portable the binary's own
# directory is searched and written to (baseq2/, qconsole.log, console_history.txt,
# renderer libraries), so running release/quake2 would read and write the
# checkout. The client is bounded at 60 seconds.
mkdir "$tmp/bin"
cp "${tree:?}/release/quake2" "$tmp/bin/quake2"
bin=$tmp/bin/quake2
(
	cd "$tmp/data"
	DYNAPI_MARK="$tmp/marker" SDL3_DYNAMIC_API="$tmp/dyn.dylib" \
		perl -e 'alarm 60; exec @ARGV' "$bin" -portable -datadir "$tmp/data" +quit \
		</dev/null >"$tmp/run.log" 2>&1
) || true

# The renderer is loaded from the binary's own directory.
cp "${tree:?}/release/ref_gl1.dylib" "$tmp/bin/ref_gl1.dylib"
(
	cd "$tmp/data"
	LIB_MARK="$tmp/libmarker" SDL_OPENGL_LIBRARY="$tmp/lib.dylib" \
		SDL_VULKAN_LIBRARY="$tmp/lib.dylib" SDL_EGL_LIBRARY="$tmp/lib.dylib" \
		perl -e 'alarm 60; exec @ARGV' "$bin" -portable -datadir "$tmp/data" \
		+set vid_renderer gl1 +quit </dev/null >"$tmp/run-gl.log" 2>&1
) || true

if [ -e "$tmp/marker" ]; then
	echo "check-sdl-dynapi: FAIL: SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named"
	exit 1
fi
if ! grep -q 'refresher initialization' "$tmp/run.log"; then
	tail -20 "$tmp/run.log"
	echo "check-sdl-dynapi: FAIL: the client did not reach SDL initialisation"
	exit 1
fi
# The run above can reach only the OpenGL hint (the client calls neither
# SDL_Vulkan_LoadLibrary nor an EGL context), so every variable of the list is
# also required, by name, as an unsetenv in main.c.
for v in SDL3_DYNAMIC_API SDL_OPENGL_LIBRARY SDL_VULKAN_LIBRARY SDL_EGL_LIBRARY; do
	if ! grep -q "unsetenv(\"$v\")" src/backends/unix/main.c; then
		echo "check-sdl-dynapi: FAIL: src/backends/unix/main.c does not clear $v"
		exit 1
	fi
done

if [ -e "$tmp/libmarker" ]; then
	echo "check-sdl-dynapi: FAIL: SDL loaded the library SDL_OPENGL_LIBRARY, SDL_VULKAN_LIBRARY or SDL_EGL_LIBRARY named"
	exit 1
fi
if ! grep -q 'Loading library: ref_gl1' "$tmp/run-gl.log" || grep -q 'GetPCXPalette' "$tmp/run-gl.log"; then
	tail -20 "$tmp/run-gl.log"
	echo "check-sdl-dynapi: FAIL: the client did not reach the gl1 renderer"
	exit 1
fi
echo "check-sdl-dynapi: OK"
