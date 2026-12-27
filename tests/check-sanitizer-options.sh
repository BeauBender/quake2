#!/bin/sh
# Invariant: an error a sanitizer finds ends the program with its report; it
# never waits for atos (FIX358). To name the frames, the runtime starts
# "atos -p <pid>", and on a Mac with Developer mode off that waits for ever.
#
#   (a) every script in tests/ and scripts/ that builds with -fsanitize=
#       sources tests/lib/sanitize.sh above the first line with that flag and
#       does not undo it (FIX366): where its text spells ASAN_OPTIONS, that is
#       ASAN_OPTIONS= or $ASAN_OPTIONS, so not an unset of it, and no "env" is
#       followed directly, on its line, by an option (env -i, env -u).
#       In every script there, a line that sets ASAN_OPTIONS says symbolize=0
#       and no line gives symbolize= another value. This file is not scanned;
#   (b) on macOS: a heap overflow and an undefined overflow, each built as the
#       checks build (address,undefined, not recovering), end with a status, a
#       report and no atos under the options of that file, also with a
#       UBSAN_OPTIONS of the command's own, and under the defaults the engine
#       and yq2test carry (the block of src/backends/unix/system.c, compiled
#       here with the engine's -fvisibility=hidden), each sanitizer alone
#       included. atos is a stand-in, first in PATH, that says it was called
#       and returns, so nothing here can hang and Developer mode does not
#       matter. The same program with symbolize=1 must call it: that shows the
#       stand-in is found;
#   (c) the file of (a), sourced, gives a child MallocNanoZone=0, without
#       which a sanitizer build prints a line of malloc's on some systems
#       (FIX506).
# Mutants: a script without the source line, one with it at the end, one whose
# options lack the word, one that says symbolize=1 after it, two that unset
# the options, two that run through env -i, and a new one that builds and
# echoes on one line, and the file of (a) without its MallocNanoZone export.
# What (a) cannot see: docs/runbook/FIX366.md.
#
# Usage: tests/check-sanitizer-options.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
unset ASAN_OPTIONS UBSAN_OPTIONS MallocNanoZone

fail=0
bad() { echo "check-sanitizer-options: $*"; fail=1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-sanitizer-options.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# (a)
# <script>: it builds with a sanitizer. A comment or an echo line may name the flag; an echo after a command does not hide it
builds() { grep -vE '^[[:space:]]*(#|echo )' "$1" | grep -q -e '-fsanitize='; }
assert_script() # <script>: prints the first fault
{
	grep -v '^[[:space:]]*#' "$1" > "${tmp:?}/code" || :
	if builds "$1"; then
		src=$(grep -nE '^\. ("\$root/)?tests/lib/sanitize\.sh"?$' "${tmp:?}/code" | head -n 1 | cut -d: -f1)
		first=$(grep -n -e '-fsanitize=' "${tmp:?}/code" | grep -vE '^[0-9]+:[[:space:]]*echo ' | head -n 1 | cut -d: -f1)
		if [ -z "$src" ]; then
			echo "$1 builds with -fsanitize= and does not source tests/lib/sanitize.sh"
			return 1
		fi
		if [ "$src" -gt "$first" ]; then
			echo "$1 sources tests/lib/sanitize.sh below its first line with -fsanitize="
			return 1
		fi
		if grep -E '(^|[^A-Za-z_${]|[^$]\{)ASAN_OPTIONS([^A-Za-z0-9_=]|$)' "${tmp:?}/code" > "${tmp:?}/set"; then
			echo "$1 names ASAN_OPTIONS and does not set it (tests/lib/sanitize.sh exports it: drop an unset or an export of it): $(head -n 1 "${tmp:?}/set")"
			return 1
		fi
		if grep -E "(^|[^A-Za-z0-9_])env[[:space:]]+[\"']?-" "${tmp:?}/code" > "${tmp:?}/set"; then
			echo "$1 gives env an option, which can drop ASAN_OPTIONS: $(head -n 1 "${tmp:?}/set")"
			return 1
		fi
	fi
	if grep -E 'symbolize=([^0]|$)' "${tmp:?}/code" > "${tmp:?}/set"; then
		echo "$1 turns symbolize on: $(head -n 1 "${tmp:?}/set")"
		return 1
	fi
	if grep -E '(^|[^A-Za-z_])ASAN_OPTIONS=' "${tmp:?}/code" | grep -v 'symbolize=0' > "${tmp:?}/set"; then
		echo "$1 sets ASAN_OPTIONS without symbolize=0: $(head -n 1 "${tmp:?}/set")"
		return 1
	fi
}
n=0
# the scripts that hold a word the rules look for
find tests scripts -name '*.sh' ! -path tests/check-sanitizer-options.sh \
	-exec grep -lE -e '-fsanitize=|ASAN_OPTIONS=|symbolize=' {} + | sort > "${tmp:?}/scripts"
while IFS= read -r f; do
	why=$(assert_script "$f") || bad "$why"
	if builds "$f"; then n=$((n + 1)); fi
done < "${tmp:?}/scripts"
[ "$n" -gt 0 ] || bad "no script with -fsanitize= was found"
refused() # <name> <text> <script>
{
	if why=$(assert_script "$3"); then bad "the mutant ($1) was accepted"; return; fi
	case $why in *"$2"*) ;; *) bad "the mutant ($1) was refused for another reason: $why" ;; esac
}
grep -v '^\. tests/lib/sanitize\.sh$' tests/check-refrecord.sh > "${tmp:?}/m1.sh"
refused "no source line" "does not source" "${tmp:?}/m1.sh"
sed 's/symbolize=0://' tests/check-refrecord.sh > "${tmp:?}/m2.sh"
refused "options without the word" "without symbolize=0" "${tmp:?}/m2.sh"
printf '%s\n' 'cc -fsanitize=address -o "$1/p" p.c || { echo "no build"; exit 1; }' '"$1/p"' > "${tmp:?}/m3.sh"
refused "a build with an echo on its line" "does not source" "${tmp:?}/m3.sh"
{ cat "${tmp:?}/m1.sh"; echo '. tests/lib/sanitize.sh'; } > "${tmp:?}/m4.sh"
refused "the source line at the end" "below its first line" "${tmp:?}/m4.sh"
{ cat tests/check-refrecord.sh; echo 'unset CFLAGS ASAN_OPTIONS'; } > "${tmp:?}/m5.sh"
refused "unset among other names" "does not set it" "${tmp:?}/m5.sh"
{ cat tests/check-refrecord.sh; echo 'env -i "$tmp/refrecord"'; } > "${tmp:?}/m6.sh"
refused "a run through env -i" "gives env an option" "${tmp:?}/m6.sh"
{ cat tests/check-refrecord.sh; echo 'unset {ASAN_OPTIONS,UBSAN_OPTIONS}'; } > "${tmp:?}/m8.sh"
refused "unset with braces" "does not set it" "${tmp:?}/m8.sh"
{ cat tests/check-refrecord.sh; echo 'env "-i" "$tmp/refrecord"'; } > "${tmp:?}/m9.sh"
refused "a run through env with a quoted -i" "gives env an option" "${tmp:?}/m9.sh"
sed 's/symbolize=0:/&symbolize=1:/' tests/check-refrecord.sh > "${tmp:?}/m7.sh"
refused "symbolize=1 after the word" "turns symbolize on" "${tmp:?}/m7.sh"

# (c)
nano_off() # <file>: sourced, it gives a child MallocNanoZone=0
{
	[ "$(. "$1"; sh -c 'printf %s "${MallocNanoZone-}"')" = 0 ]
}
nano_off tests/lib/sanitize.sh || bad "tests/lib/sanitize.sh does not export MallocNanoZone=0"
grep -v '^export MallocNanoZone=0$' tests/lib/sanitize.sh > "${tmp:?}/m10.sh"
! nano_off "${tmp:?}/m10.sh" || bad "the mutant (no MallocNanoZone export) was accepted"

# (b)
ran="not macOS, the programs were not run"
if [ "$(uname -s)" = Darwin ]; then
	cc=${CC:-cc}
	mkdir "${tmp:?}/path"
	printf '%s\n' '#!/bin/sh' ': > "$ATOS_CALLED"' 'exit 0' > "${tmp:?}/path/atos"
	chmod +x "${tmp:?}/path/atos"
	printf '%s\n' '#include <stdio.h>' '#include <stdlib.h>' 'int main(int argc, char **argv)' '{' \
		'	volatile int big = 2147483647, at = 4;' '	char *p = malloc(4);' '	(void)argv;' \
		'	if (argc > 1) { printf("%d\n", big + argc); return 0; }' '	p[at] = 1;' '	printf("%d\n", p[at]);' '	return 0;' '}' > "${tmp:?}/plain.c"
	# the engine's own defaults, as they are in its file
	sed -n '/^#if defined(USE_SANITIZER) && defined(__APPLE__)$/,/^#endif$/p' src/backends/unix/system.c > "${tmp:?}/engine.c"
	grep -q __asan_default_options "${tmp:?}/engine.c" || bad "src/backends/unix/system.c has no default options for the sanitizers"
	cat "${tmp:?}/plain.c" >> "${tmp:?}/engine.c"
	# hidden, as the Makefile builds the engine: there the runtime sees an exported function only
	grep -q -e '-fvisibility=hidden' Makefile || bad "the Makefile has no -fvisibility=hidden any more: build here as it does"
	build() # <source> <sanitizers> <program>
	{
		"$cc" -g -O0 -fvisibility=hidden -DUSE_SANITIZER -fsanitize="$2" -fno-sanitize-recover=undefined -o "$3" "$1" > "${tmp:?}/cc.out" 2>&1 ||
			{ cat "${tmp:?}/cc.out"; bad "$1 does not build with -fsanitize=$2"; }
	}
	run() # <name> <atos: no|yes> <report> <command...>: an error with its report, and atos called or not
	{
		name=$1 atos=$2 report=$3
		shift 3
		rm -f "${tmp:?}/called"
		rc=0
		(
			PATH=${tmp:?}/path:$PATH ATOS_CALLED=${tmp:?}/called
			# an exit status, not a signal: the system writes a crash report for that
			ASAN_OPTIONS=${ASAN_OPTIONS:+$ASAN_OPTIONS:}abort_on_error=0
			UBSAN_OPTIONS=${UBSAN_OPTIONS:+$UBSAN_OPTIONS:}abort_on_error=0
			export PATH ATOS_CALLED ASAN_OPTIONS UBSAN_OPTIONS
			exec perl -e 'alarm 30; exec @ARGV or exit 127' "$@"
		) > "${tmp:?}/out" 2>&1 || rc=$?
		called=no
		[ ! -e "${tmp:?}/called" ] || called=yes
		[ "$rc" != 0 ] && [ "$rc" != 142 ] && grep -q "$report" "${tmp:?}/out" || bad "$name: status $rc, no \"$report\": $(head -n 3 "${tmp:?}/out")"
		[ "$called" = "$atos" ] || bad "$name: atos called: $called, not $atos"
	}
	heap='heap-buffer-overflow' ub='signed integer overflow'
	build "${tmp:?}/plain.c" address,undefined "${tmp:?}/plain"
	run "symbolize=1 (the stand-in is found)" yes "$heap" env ASAN_OPTIONS=symbolize=1:abort_on_error=0 "${tmp:?}/plain"
	(
		. tests/lib/sanitize.sh
		run "the checks' options, a heap overflow" no "$heap" "${tmp:?}/plain"
		run "the checks' options, an undefined overflow" no "$ub" "${tmp:?}/plain" u
		run "a command's own UBSAN_OPTIONS, a heap overflow" no "$heap" env UBSAN_OPTIONS=print_stacktrace=1:abort_on_error=0 "${tmp:?}/plain"
		run "a command's own UBSAN_OPTIONS, an undefined overflow" no "$ub" env UBSAN_OPTIONS=print_stacktrace=1:abort_on_error=0 "${tmp:?}/plain" u
		exit "$fail"
	) || fail=1
	for s in address,undefined address undefined; do
		build "${tmp:?}/engine.c" "$s" "${tmp:?}/engine"
		[ "$s" = undefined ] || run "the engine's defaults ($s), a heap overflow" no "$heap" "${tmp:?}/engine"
		[ "$s" = address ] || run "the engine's defaults ($s), an undefined overflow" no "$ub" env UBSAN_OPTIONS=print_stacktrace=1:abort_on_error=0 "${tmp:?}/engine" u
	done
	ran="8 planted errors reported, none through atos"
fi

[ "$fail" = 0 ] || exit 1
echo "check-sanitizer-options: ok ($n scripts build with a sanitizer; $ran)"
_ok=1
