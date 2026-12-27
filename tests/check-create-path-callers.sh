#!/bin/sh
# Invariant (TASK299): outside the table below, no caller ends the engine on
# a directory it cannot make. FS_CreatePath and Sys_Mkdir end in
# Com_Error(ERR_FATAL) for a file where a directory goes; FS_CreatePathTry
# says false instead, and a call that drops that answer on its own line, in
# one of the forms listed at ignored(), is refused. Another way to drop it
# (y && FS_CreatePathTry(x); or a variable that nobody reads) is not seen.
# This check counts the calls of the two fatal ones in src/ per file and
# holds them to the table below, one line a file with the reason it may stay
# fatal. A new call, or one more in a file,
# fails until a decision is written here: use FS_CreatePathTry and say what
# the caller does on false, or add the line with its reason.
# A scratch tree with one new call must be refused. Needs no compiler, no SDL
# and no game data.
set -eu
cd "$(dirname "$0")/.."

# file function count reason
ALLOW='
src/backends/unix/system.c Sys_Mkdir 3 start-up: the home, data and config directories, before any player input
src/common/filesystem.c FS_CreatePath 1 FS_AddDirToSearchPath: the search path is built whole or not at all (a half built one cannot be handed back)
src/common/filesystem.c Sys_Mkdir 5 the Windows branch of FS_MakeDirs, the walker of the three creators, and the game and scrnshot directories of the search path build at start-up (after it, FS_BuildGameSpecificSearchPath makes them with FS_CreatePathTry and reports a failure, FIX266)
src/server/sv_save.c Sys_Mkdir 2 save/current, written into a line earlier (its fopen succeeded), so the directory exists
'

fail=0
tmp=$(mktemp -d "${TMPDIR:-/tmp}/createpath.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# scan DIR: "file function count" for every call in DIR/src, comments and
# definitions left out (a call starts after leading white space)
scan()
{
	(cd "$1" && grep -rnE '[[:space:]](FS_CreatePath|Sys_Mkdir)\(' src \
		--include='*.c' --include='*.m' 2>/dev/null |
		grep -v '^src/backends/windows/' |
		grep -vE '^[^:]+:[0-9]+:[[:space:]]*(\*|/\*|//)' |
		sed -E 's/^([^:]+):[0-9]+:.*[[:space:]](FS_CreatePath|Sys_Mkdir)\(.*/\1 \2/' |
		sort | uniq -c | awk '{ print $2, $3, $1 }') || true
}

# verdict DIR: lines that differ from the table, none when it holds
verdict()
{
	printf '%s\n' "$ALLOW" | awk 'NF { print $1, $2, $3 }' | sort > "${tmp:?}/want"
	scan "$1" | sort > "${tmp:?}/got"
	diff "${tmp:?}/want" "${tmp:?}/got" || true
}

out=$(verdict .)

if [ -n "$out" ]; then
	echo "check-create-path-callers: the fatal directory makers are called outside the table:"
	echo "$out"
	echo "'<' is in the table, '>' is in src/. Use FS_CreatePathTry, or add the call with a reason."
	fail=1
fi

# the mutant: one more call in a scratch tree is refused
mkdir -p "${tmp:?}/m/src/client"
printf '%s\n' 'void' 'f(void)' '{' '	FS_CreatePath("x/y");' '}' > "${tmp:?}/m/src/client/x.c"
if [ -z "$(verdict "${tmp:?}/m")" ]; then
	echo "check-create-path-callers: a new FS_CreatePath call was not refused"
	fail=1
fi

# ignored DIR: each call of FS_CreatePathTry, FS_CreatePathTryKept or
# FS_CreatePathTryNamed in DIR/src whose result is
# dropped: at the start of a line, after ; { ) else, do or the colon of a case
# or default label on the same line, or cast to void (TASK326), which
# warn_unused_result would let through, as clang takes the cast for an answer.
# The colon of a ? : is not a label's: its result is read
ignored()
{
	(cd "$1" && grep -rnE '(^[[:space:]]+|\([[:space:]]*void[[:space:]]*\)[[:space:](]*|[;{)][[:space:]]*|(^|[^[:alnum:]_])((else|do)[[:space:]]+|(case[^[:alnum:]_:][^:]*|default[[:space:]]*):[[:space:]]*))FS_CreatePathTry(Kept|Named)?[[:space:]]*\(' src \
		--include='*.c' --include='*.m' || true)
}

bare=$(ignored .)
if [ -n "$bare" ]; then
	echo "check-create-path-callers: FS_CreatePathTry(Kept, Named) with its result ignored:"
	echo "$bare"
	fail=1
fi

# the mutants: each way to drop the result is refused, a read one is not
for call in 'FS_CreatePathTry(x);' '(void)FS_CreatePathTry(x);' '( void ) FS_CreatePathTry(x);' \
	'(void)(FS_CreatePathTry(x));' 'if (x) FS_CreatePathTry(x);' \
	'else FS_CreatePathTry(x);' 'do FS_CreatePathTry(x); while (y);' \
	'case 1: FS_CreatePathTry(x);' 'default: FS_CreatePathTry(x);' \
	'FS_CreatePathTryKept(x, &t);' '(void)FS_CreatePathTryKept(x, &t);' \
	'FS_CreatePathTryNamed(x);' '(void)FS_CreatePathTryNamed(x);'; do
	printf '\t%s\n' "$call" > "${tmp:?}/m/src/client/x.c"
	if [ -z "$(ignored "${tmp:?}/m")" ]; then
		echo "check-create-path-callers: an ignored result was not refused: $call"
		fail=1
	fi
done
printf '\t%s\n' 'if (!FS_CreatePathTry(x))' 'ok = y && FS_CreatePathTry(x);' 'return FS_CreatePathTry(x);' \
	'ok = y ? FS_CreatePathTry(x) : false;' 'ok = y ? false : FS_CreatePathTry(x);' \
	'case 1: ok = y ? false : FS_CreatePathTry(x);' 'default: return FS_CreatePathTry(x);' \
	'made = y && FS_CreatePathTryKept(x, &t);' 'if (!FS_CreatePathTryNamed(x))' > "${tmp:?}/m/src/client/x.c"
if [ -n "$(ignored "${tmp:?}/m")" ]; then
	echo "check-create-path-callers: a result that is read was refused: $(ignored "${tmp:?}/m")"
	fail=1
fi

if [ "$fail" -ne 0 ]; then
	exit 1
fi

echo "check-create-path-callers: ok"
_ok=1
