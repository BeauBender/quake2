#!/bin/sh
# Invariant (FIX227): the Unix main() line-buffers stdout and stderr before
# anything prints, so a redirected console log (stdout, fully buffered by
# default) and unbuffered stderr lines never split one another's lines.
#
# The check takes the setvbuf calls out of src/backends/unix/main.c, requires
# the first statement of main() to be one of them, builds a stand-in with cc
# that runs exactly those lines and then writes a long stdout line, a stderr
# line and a stdout line to one file, and requires that no line is split. The
# same stand-in without the setvbuf lines (a mutant) must be split.
set -eu
cd "$(dirname "$0")/.."
src=src/backends/unix/main.c
t=$(mktemp -d "${TMPDIR:-/tmp}/linebuf.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${t:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

first=$(awk '/^main\(int argc/ {m=1} m && /^\{/ {b=1; next} m && b && NF && $0 !~ /^[ \t]*(\/\/|\/\*)/ {print; exit}' "$src")
case "$first" in
	*setvbuf*stdout*) ;;
	*) echo "FAIL: $src main() does not start with setvbuf(stdout, ...)"; exit 1 ;;
esac
grep -E '^[[:space:]]*setvbuf\((stdout|stderr), .*_IOLBF' "$src" > "$t/setup.inc" || true
[ "$(wc -l < "$t/setup.inc")" -eq 2 ] || { echo "FAIL: expected setvbuf for stdout and stderr"; exit 1; }

for variant in fixed mutant; do
	{
		echo '#include <stdio.h>'
		echo 'int main(void)'
		echo '{'
		if [ "$variant" = fixed ]; then cat "$t/setup.inc"; fi
		echo '	for (int i = 0; i < 20000; i++) fputc(0x61 + i % 26, stdout);'
		printf '\tfputs(" tail\\n", stdout);\n'
		printf '\tfputs("ERR\\n", stderr);\n'
		printf '\tfputs("after\\n", stdout);\n'
		echo '	return 0;'
		echo '}'
	} > "$t/$variant.c"
	cc -o "$t/$variant" "$t/$variant.c"
	"$t/$variant" > "$t/$variant.log" 2>&1
	# every line must be whole: the long line is 20005 chars, ERR is alone
	if grep -qx 'ERR' "$t/$variant.log" && [ "$(awk 'length($0)==20005' "$t/$variant.log" | wc -l)" -eq 1 ]; then
		eval "$variant=ok"
	else
		eval "$variant=split"
	fi
done
[ "$fixed" = ok ] || { echo "FAIL: line-buffered stand-in still splits lines"; exit 1; }
[ "$mutant" = split ] || { echo "FAIL: unbuffered mutant was not split, the check proves nothing"; exit 1; }
echo "OK: stdout and stderr are line-buffered at the start of main()"
_ok=1
