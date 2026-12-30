#!/bin/sh
# Pull one image, named by its digest, from the first of three public
# registries that gives it (FIX564, docs/runbook/FIX564.md). Called by
# .github/workflows/cppcheck.yml; tests/check-pull-image.sh runs it with a
# stand-in docker.
#
# The digest names the bytes, and docker refuses any others, so it does not
# matter which registry answers. The order is that of "sources". A registry
# that refuses, or has not given the whole image after "try" seconds, is left
# for the next one; after the last one all are asked once more. No try outlives
# its limit by more than "grace" seconds, so the whole takes at most
# 2 x 3 x (60 + 5) + 10 = 400 seconds.
#
# On success the full reference goes to the job's later steps as PULLED_IMAGE.
# Else the last line is one ::error:: line, and the status is 1. An argument
# that is no name with a sha256 digest is refused with status 2, and nothing is
# pulled.
#
# Needs docker, timeout, mktemp, tail, tr, cut and rm.
# Usage: sh .github/scripts/pull-image.sh NAME@sha256:<64 hex digits>
set -u
LC_ALL=C
export LC_ALL
me=pull-image
sources='public.ecr.aws/docker/library mirror.gcr.io/library docker.io/library'
rounds=2
try=60
grace=5
pause=10

[ $# -eq 1 ] || { echo "$me: usage: $0 NAME@sha256:DIGEST" >&2; exit 2; }
image=$1
name=${image%%@*}
hex=${image#*@sha256:}
case $name in '' | -* | *[!a-z0-9-]*) name= ;; esac
case $hex in *[!0-9a-f]*) hex= ;; esac
if [ -z "$name" ] || [ "${#hex}" -ne 64 ] || [ "$image" != "$name@sha256:$hex" ]; then
	echo "$me: refused: the image is not NAME@sha256: and 64 lowercase hex digits" >&2
	exit 2
fi
: "${GITHUB_ENV:?}"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/pull-image.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

round=1
while :; do
	for source in $sources; do
		# into a file: a pipe would stay open as long as anything holds it
		if timeout -k "$grace" "$try" docker pull -q "$source/$image" \
			> "$tmp/out" 2>&1 < /dev/null; then
			printf 'PULLED_IMAGE=%s\n' "$source/$image" >> "$GITHUB_ENV" || exit 1
			echo "$me: $source gave $image"
			_ok=1
			exit 0
		else
			st=$?
		fi
		case $st in
		124 | 137) why="no image after $try seconds" ;;
		*)
			# The registry's own words, printable and with no "#": a
			# line that begins with "::" or holds "##[" is a command to
			# the runner. printf, since dash's echo turns a written
			# "\n" or "\043" in them into the character.
			why="status $st: $(tail -n 1 "$tmp/out" | tr -cd ' -"$-~' | cut -c 1-200)"
			;;
		esac
		printf '%s\n' "$me: $source, round $round of $rounds: $why"
	done
	[ "$round" -lt "$rounds" ] || break
	round=$((round + 1))
	sleep "$pause"
done
echo "::error::$me: no registry gave $image; asked $rounds times each: $sources"
exit 1
