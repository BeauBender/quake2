#!/bin/sh
# Invariant: the client ignores SDL3_DYNAMIC_API (TASK64) and the three SDL
# hint variables that name a library to load (FIX406).
#
# FIX406: SDL_GetHint falls back to the environment, and SDL passes the value
# of three hints to SDL_LoadObject. The callers of SDL_LoadObject in the
# sources third_party/sdl3.make builds, all of them, with what each loads
# (paths under third_party/SDL3/src):
#   SDL_OPENGL_LIBRARY  video/cocoa/SDL_cocoaopengl.m:232, video/SDL_egl.c:377
#   SDL_VULKAN_LIBRARY  video/cocoa/SDL_cocoavulkan.m:114,
#                       video/offscreen/SDL_offscreenvulkan.c:84,
#                       video/uikit/SDL_uikitvulkan.m:62 (iOS)
#   SDL_EGL_LIBRARY     video/SDL_egl.c:437
#   no hint             misc/SDL_libusb.c:45 (a compiled-in name, and
#                       HAVE_LIBUSB is not defined here),
#                       io/windows/SDL_asyncio_windows_ioring.c:113 (Windows)
#   not compiled here   SDL_VIDEO_WIN_D3DCOMPILER, video/SDL_egl.c:345 (Windows)
# SDL_OPENVR_LIBRARY and SDL_X11_XCB_LIBRARY are read by video/openvr and
# video/x11, which the build does not compile. main clears the three before
# the first SDL call.
#
# The proof is by behaviour, one marker library for each variable, in two runs
# with SDL's offscreen video driver, which needs no window, no display and no
# OpenGL context:
#   gl1   the window asks SDL for OpenGL, and the driver goes through
#         video/SDL_egl.c: it reads SDL_OPENGL_LIBRARY and, only when that
#         named a library that loads, SDL_EGL_LIBRARY. macOS has no default
#         there, so a run that found no hint ends in SDL's error "Could not
#         initialize OpenGL / GLES library", which the log must hold.
#   soft  SDL_CreateRenderer, told by SDL_RENDER_DRIVER to try opengles2 and
#         then gpu on Vulkan. With no hint SDL loads libGLESv2.dylib,
#         libEGL.dylib and vulkan.framework/vulkan by their default names, and
#         stand-ins in the working directory record that: each must be loaded.
# So a renderer that is missing or does not load, or a client that stops
# before SDL looks for the library, fails the check, and so does an unsetenv
# that is gone, commented out or too late (SDL copies the environment once).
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

if ! BENCH_LOCK="${BENCH_LOCK:-0}" make -C "${tree:?}" -j4 QUIET=1 DEBUG= STATIC_MODULES= client ref_gl1 ref_soft >"$tmp/build.log" 2>&1; then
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
# a library that writes MARK when it is loaded
cat >"$tmp/lib.c" <<'CEOF'
#include <stdio.h>
__attribute__((constructor)) static void loaded(void)
{
	FILE *f = fopen(MARK, "w");
	if (f) { fputs("loaded\n", f); fclose(f); }
}
CEOF
marker_lib()
{
	cc -dynamiclib -DMARK="\"$2\"" -o "$1" "$tmp/lib.c"
}
hints="SDL_OPENGL_LIBRARY SDL_VULKAN_LIBRARY SDL_EGL_LIBRARY"
for v in $hints; do
	marker_lib "$tmp/$v.dylib" "$tmp/$v.loaded"
done
mkdir "$tmp/data"
# The renderers read pics/colormap.pcx before they make a window, and no game
# data is present: a 2x2 8-bit PCX with a 768-byte palette stands in for it.
mkdir -p "$tmp/data/baseq2/pics"
perl -e 'print pack("CCCC v4 v2 x48 x C v v x58", 10, 5, 1, 8, 0, 0, 1, 1, 72, 72, 1, 2, 1), "\x00" x 4, "\x0c", "\x00" x 768' >"$tmp/data/baseq2/pics/colormap.pcx"

# SDL's default names, looked for in the working directory
defaults="libGLESv2.dylib libEGL.dylib vulkan.framework/vulkan"
mkdir "$tmp/data/vulkan.framework"
for l in $defaults; do
	marker_lib "$tmp/data/$l" "$tmp/data/$l.loaded"
done

# The scratch directory is the data directory and the working directory, and
# the client runs from a copy in it: with -portable the binary's own
# directory is searched and written to (baseq2/, qconsole.log, console_history.txt,
# renderer libraries), so running release/quake2 would read and write the
# checkout. A renderer is loaded from the binary's own directory, so each run
# has a directory of its own with the one renderer it tests. The client is
# bounded at 60 seconds.
#
# client NAME VARIABLE=VALUE...: runs it, vid_renderer NAME, log run-NAME.log
client()
{
	name=$1
	shift
	mkdir "$tmp/$name"
	cp "${tree:?}/release/quake2" "$tmp/$name/quake2"
	if [ -e "${tree:?}/release/ref_$name.dylib" ]; then
		cp "${tree:?}/release/ref_$name.dylib" "$tmp/$name/"
	fi
	(
		cd "$tmp/data"
		env "$@" perl -e 'alarm 60; exec @ARGV' "$tmp/$name/quake2" -portable \
			-datadir "$tmp/data" +set vid_renderer "$name" +quit \
			</dev/null >"$tmp/run-$name.log" 2>&1
	) || true
}

bad=0
fail()
{
	echo "check-sdl-dynapi: FAIL: $1"
	bad=1
}

client none DYNAPI_MARK="$tmp/marker" SDL3_DYNAMIC_API="$tmp/dyn.dylib"
if [ -e "$tmp/marker" ]; then
	fail "SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named"
elif ! grep -q 'refresher initialization' "$tmp/run-none.log"; then
	tail -20 "$tmp/run-none.log"
	fail "the client did not reach SDL initialisation"
fi

set -- SDL_VIDEO_DRIVER=offscreen
for v in $hints; do
	set -- "$@" "$v=$tmp/$v.dylib"
done
client gl1 "$@"
client soft "$@" SDL_RENDER_DRIVER=opengles2,gpu SDL_GPU_DRIVER=vulkan

loaded=0
for v in $hints; do
	if [ -e "$tmp/$v.loaded" ]; then
		fail "SDL loaded the library $v named"
		loaded=1
	fi
done
# What follows is the proof that the two runs reached the loads; a run that
# loaded a named library has reached them, and it is red already.
if [ "$loaded" -eq 0 ]; then
	if ! grep -q 'Could not initialize OpenGL / GLES library' "$tmp/run-gl1.log"; then
		tail -20 "$tmp/run-gl1.log"
		fail "the gl1 run did not reach SDL's load of the OpenGL library"
	fi
	for l in $defaults; do
		if [ ! -e "$tmp/data/$l.loaded" ]; then
			tail -20 "$tmp/run-soft.log"
			fail "the soft run did not reach SDL's load of $l"
		fi
	done
fi
if [ "$bad" -ne 0 ]; then
	exit 1
fi
echo "check-sdl-dynapi: OK"
