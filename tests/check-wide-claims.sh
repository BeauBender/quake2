#!/bin/sh
# Invariant (TASK378): scripts/wide-claims.sh lists, in a scratch repository,
# the sentences below with their lines and in their groups, and nothing else.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "${TMPDIR:-/tmp}/wideclaims.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
mkdir -p "$tmp/t/scripts" "$tmp/t/doc" "$tmp/t/docs/runbook"
cp scripts/wide-claims.sh "$tmp/t/scripts/"
cd "$tmp/t"
g() { git -c user.name=t -c user.email=t@example.invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
# is <case> <status> <line>...: the command's status and its whole output
is() {
	name=$1 want=$2 rc=0
	shift 2
	for l; do printf '%s\n' "$l"; done > "$tmp/want"
	scripts/wide-claims.sh ${args:-HEAD} > "$tmp/out" 2> "$tmp/err" || rc=$?
	[ "$rc" = "$want" ] && diff "$tmp/want" "$tmp/out" && return
	cat "$tmp/err"
	echo "check-wide-claims: $name: status $rc, or not the lines above"
	exit 1
}
g init -q .
git config maintenance.auto false
printf 'It never was so. The old part stays.\n' > doc/a.md
g add -A
g commit -q -m base
is "nothing found" 0 '== 0 that name no evidence' '== 0 in a paragraph that names evidence'
printf 'It never was so. The new\npart is\nthe only one. Plain.\n\n```\nall of it\n```\n\n    every bit\n\n- `all` is a word\n- two such cases, e.g. this\n' > doc/a.md
printf '| a | It is always \303\251. | `test_x` |\n' > 'docs/runbook/b c.md'
echo 'Nothing is left.' > "$tmp/card"
args="HEAD --text ../card"
is "each group" 0 '== 3 that name no evidence' "../card:1: Nothing is left." 'doc/a.md:1: The new part is the only one.' \
	'doc/a.md:12: two such cases, e.g. this' '== 1 in a paragraph that names evidence' "$(printf 'docs/runbook/b c.md:1: It is always \303\251.')"
args=nosuch
is "an unreadable base" 2
echo "check-wide-claims: ok"
_ok=1
