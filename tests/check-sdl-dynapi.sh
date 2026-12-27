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
# The proof is by behaviour, a marker library for each variable, in two runs of
# the client with SDL's offscreen video driver, which needs no window, no
# display and no OpenGL context:
#   window a renderer this check builds, which asks SDL for an OpenGL window,
#          as a renderer library of another's could; this driver goes through
#          video/SDL_egl.c: it reads SDL_OPENGL_LIBRARY and, only when that
#          names a library that loads, SDL_EGL_LIBRARY. SDL has no default name
#          for OpenGL there on macOS, so with no hint the run ends in SDL's
#          error "Could not initialize OpenGL / GLES library", which the log
#          must hold: it is set after the load, and nowhere else.
#   probe  another one, which asks SDL for an OpenGL ES window
#          and for Vulkan. With no hint SDL loads libGLESv2.dylib, libEGL.dylib
#          and vulkan.framework/vulkan by their default names, and marker
#          libraries of those names in the working directory must be loaded.
# So a renderer that is missing or does not load, or a client that stops
# before SDL looks for the library, fails the check, and so does an unsetenv
# that is gone, commented out or too late (SDL copies the environment once, at
# its first use).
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
# writes a marker file when SDL calls it, and runs the client twice with the
# variable naming that dylib, with the offscreen video driver:
#   none     the client as it is: the marker must not exist afterwards, and the
#            run must have reached the refresher initialisation, which comes
#            after SDL_Init, so a client that exits before SDL starts cannot
#            pass.
#   control  the same binary with an unsetenv that leaves this one variable
#            alone (FIX417): the marker must exist. Without it the first run
#            proves nothing: the dylib is broken, SDL has no dynamic API, or
#            the client clears the variable in another way.
# These two runs find no renderer (there is no ref_none and no ref_control)
# and quit. No run needs game data: the data directory holds the marker
# libraries of the FIX406 runs and a baseq2/pak0.pak this check makes, with one
# made-up byte as pics/colormap.pcx. Without that file the client ends before
# it looks for a renderer (FS_RequireGameData, FIX543). Every run uses a copy
# of the binary in the scratch directory.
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
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'rm -rf "${tmp:?}"' INT TERM

tree="${tmp:?}/tree"
mkdir -p "${tree:?}/third_party"
cp -R Makefile src "${tree:?}/"
cp third_party/sdl3.make "${tree:?}/third_party/"
ln -s "$PWD/third_party/SDL3" "${tree:?}/third_party/SDL3"

if ! BENCH_LOCK="${BENCH_LOCK:-0}" make -C "${tree:?}" -j4 QUIET=1 DEBUG= STATIC_MODULES= client >"$tmp/build.log" 2>&1; then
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
# the control's unsetenv, which dyld puts in place of the C library's
cat >"$tmp/keep.c" <<'CEOF'
#include <stdlib.h>
#include <string.h>
static int keep(const char *name)
{
	return strcmp(name, "SDL3_DYNAMIC_API") ? unsetenv(name) : 0;
}
__attribute__((used, section("__DATA,__interpose"))) static const struct
{
	int (*put)(const char *), (*in_place_of)(const char *);
} interpose = { keep, unsetenv };
CEOF
cc -dynamiclib -o "$tmp/keep.dylib" "$tmp/keep.c"
# marker_lib FILE NAME: a library that, when it is loaded, makes the file NAME
# in the directory LIB_MARKS names
cat >"$tmp/lib.c" <<'CEOF'
#include <stdio.h>
#include <stdlib.h>
__attribute__((constructor)) static void loaded(void)
{
	const char *dir = getenv("LIB_MARKS");
	char path[1024];
	FILE *f;
	if (!dir) return;
	snprintf(path, sizeof(path), "%s/%s.loaded", dir, NAME);
	f = fopen(path, "w");
	if (f) { fputs("loaded\n", f); fclose(f); }
}
CEOF
marker_lib()
{
	cc -dynamiclib -DNAME="\"$2\"" -o "$1" "$tmp/lib.c"
}
hints="SDL_OPENGL_LIBRARY SDL_VULKAN_LIBRARY SDL_EGL_LIBRARY"
for v in $hints; do
	marker_lib "$tmp/$v.dylib" "$v"
done

# the probe: the client calls GetRefAPI after it has initialised SDL's video
cat >"$tmp/probe.c" <<'CEOF'
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <stdlib.h>
__attribute__((visibility("default"))) void GetRefAPI(void)
{
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_CreateWindow("probe", 64, 64, SDL_WINDOW_OPENGL);
	SDL_Vulkan_LoadLibrary(NULL);
	_Exit(0);
}
CEOF
cat >"$tmp/window.c" <<'CEOF'
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
__attribute__((visibility("default"))) void GetRefAPI(void)
{
	if (!SDL_CreateWindow("window", 64, 64, SDL_WINDOW_OPENGL)) fprintf(stderr, "%s\n", SDL_GetError());
	_Exit(0);
}
CEOF
for l in probe window; do
	cc -dynamiclib -undefined dynamic_lookup -Ithird_party/SDL3/include \
		-o "${tree:?}/release/ref_$l.dylib" "$tmp/$l.c"
done

mkdir -p "$tmp/data/baseq2"
# header, a directory of one entry at 12, the byte at 76
perl -e 'print pack("a4VV a56VV a1", "PACK", 12, 64, "pics/colormap.pcx", 76, 1, "x")' >"$tmp/data/baseq2/pak0.pak"
# SDL's default names, looked for in the working directory
defaults="libGLESv2.dylib libEGL.dylib vulkan.framework/vulkan"
mkdir "$tmp/data/vulkan.framework"
for l in $defaults; do
	marker_lib "$tmp/data/$l" "$(basename "$l")"
done

# The scratch directory is the data directory and the working directory, and
# the client runs from a copy in it: with -portable the binary's own
# directory is searched and written to (baseq2/, qconsole.log, console_history.txt,
# renderer libraries), so running release/quake2 would read and write the
# checkout. A renderer is loaded from the binary's own directory, so each run
# has a directory of its own with the one renderer it tests. The client is
# bounded at 60 seconds.
#
# client NAME VARIABLE=VALUE...: runs it with vid_renderer NAME in $tmp/NAME,
# where the log (run.log) and the marks of the marker libraries go. DYNAPI_KEEP
# names a library for dyld to insert; perl sets the DYLD_ variable, since macOS
# takes it away from env and perl themselves.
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
		env LIB_MARKS="$tmp/$name" "$@" perl -e 'alarm 60; $ENV{DYLD_INSERT_LIBRARIES} = $ENV{DYNAPI_KEEP} if $ENV{DYNAPI_KEEP}; exec @ARGV' "$tmp/$name/quake2" -portable \
			-datadir "$tmp/data" +set vid_renderer "$name" +quit \
			</dev/null >"$tmp/$name/run.log" 2>&1
	) || true
}

bad=0
missed=
fail()
{
	echo "check-sdl-dynapi: FAIL: $1"
	bad=1
}

set -- SDL_VIDEO_DRIVER=offscreen SDL3_DYNAMIC_API="$tmp/dyn.dylib"
client none "$@" DYNAPI_MARK="$tmp/marker"
client control "$@" DYNAPI_MARK="$tmp/control.marker" DYNAPI_KEEP="$tmp/keep.dylib"
if [ -e "$tmp/marker" ]; then
	fail "SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named"
elif ! grep -q 'refresher initialization' "$tmp/none/run.log"; then
	tail -20 "$tmp/none/run.log"
	fail "the client did not reach SDL initialisation"
fi
if [ ! -e "$tmp/control.marker" ]; then
	# SDL's own words when it could not load the library, else the log's end
	grep -A1 'SDL Dynamic API Failure' "$tmp/control/run.log" || tail -20 "$tmp/control/run.log"
	fail "control run: SDL did not call the library SDL3_DYNAMIC_API named with the variable left set, so the first run proves nothing"
fi

set -- SDL_VIDEO_DRIVER=offscreen
for v in $hints; do
	set -- "$@" "$v=$tmp/$v.dylib"
done
client window "$@"
client probe "$@"

for run in window probe; do
	loaded=0
	for v in $hints; do
		if [ -e "$tmp/$run/$v.loaded" ]; then
			fail "$run run: SDL loaded the library $v named"
			loaded=1
		fi
	done
	# Did the run reach the loads? One that loaded a named library did, and it
	# is red already.
	if [ "$loaded" -eq 1 ]; then
		continue
	fi
	if [ "$run" = window ]; then
		grep -q 'Could not initialize OpenGL / GLES library' "$tmp/window/run.log" ||
			missed="the OpenGL library"
	else
		for l in $defaults; do
			[ -e "$tmp/probe/$(basename "$l").loaded" ] || missed=$l
		done
	fi
	if [ -n "$missed" ]; then
		tail -20 "$tmp/$run/run.log"
		fail "$run run: the client did not reach SDL's load of $missed"
		missed=
	fi
done
if [ "$bad" -ne 0 ]; then
	exit 1
fi
echo "check-sdl-dynapi: OK"
_ok=1
