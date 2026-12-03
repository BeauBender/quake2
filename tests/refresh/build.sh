#!/bin/sh
# Builds tests/refresh/refresh_bounds_test.c for one renderer (gl1, gl3 or
# soft) with ASAN and UBSAN into the given directory, as <dir>/t_<name>.
# Usage: tests/refresh/build.sh <name> <dir>   (run from the repo root)
# The renderers' loaders are compiled whole; what they name and the test does
# not reach is in tests/refresh/refresh_stubs.c.
set -eu
name=$1
out=$2
upper=$(printf '%s' "$name" | tr '[:lower:]' '[:upper:]')
cc=${CC:-cc}
# shellcheck disable=SC2086 # CFLAGS_EXTRA is a word list
exec $cc -g -O0 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wno-everything \
	"-DT_$upper" '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' \
	-Isrc -Isrc/client/refresh -Isrc/client/refresh/gl3/glad/include ${CFLAGS_EXTRA:-} \
	-o "$out/t_$name" tests/refresh/refresh_bounds_test.c tests/refresh/refresh_stubs.c src/common/shared/shared.c -lm
