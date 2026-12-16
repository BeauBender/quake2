#!/bin/sh
# scripts/pins/build-tool.sh -- builds a report tool, scripts/pins/*.c or
# scripts/metalfx-report/*.c, with the one set of flags they share (FIX309).
# Those tools decide whether a pin or a report passes, so a warning is an
# error. Every build of them goes through this file, and the pins harness
# keeps this file's checksum in the rebuild key of its stored tools
# (build_tool in scripts/pins.sh), so any change here rebuilds them.
# tests/check-tool-builds.sh refuses a build of them anywhere else.
#
# Usage: build-tool.sh <output> <cc argument>...   runs cc <flags> -o <output> <cc argument>... -lm
#        build-tool.sh --flags                     prints the flags
flags="-std=gnu99 -O2 -Wall -Wextra -Werror"
case ${1:-} in
    --flags) printf '%s\n' "$flags"; exit 0;;
    ''|-*) echo "usage: build-tool.sh <output> <cc argument>... | --flags" >&2; exit 2;;
esac
[ $# -ge 2 ] || { echo "usage: build-tool.sh <output> <cc argument>... | --flags" >&2; exit 2; }
out=$1; shift
# shellcheck disable=SC2086
exec cc $flags -o "$out" "$@" -lm
