#!/bin/sh
# Invariant: the client ignores SDL3_DYNAMIC_API (TASK64).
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
mkdir "$tmp/data"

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

if [ -e "$tmp/marker" ]; then
	echo "check-sdl-dynapi: FAIL: SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named"
	exit 1
fi
if ! grep -q 'refresher initialization' "$tmp/run.log"; then
	tail -20 "$tmp/run.log"
	echo "check-sdl-dynapi: FAIL: the client did not reach SDL initialisation"
	exit 1
fi
echo "check-sdl-dynapi: OK"
