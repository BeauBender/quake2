#!/bin/bash
# Invariant (TASK293): a default a runbook claims for a cvar, written as
# `cvar` (default `N` or `cvar` (archived, default `N` (no ")" or backtick
# between the name and "default"), equals the Cvar_Get("cvar", "N" default in
# src. A claim of a cvar with no Cvar_Get is refused. A claim immediately
# followed by " (was default " is a dated history note and is skipped; any
# other claim on the same line is still checked.
# Self-cases run first on scratch copies (a changed default, a marked claim,
# an unknown cvar, the old TASK158 text, a second unmarked claim on a marked
# line), so a rule that stops failing is caught by the gate.
# Usage: check-runbook-defaults.sh [runbook-dir] [src-dir]. Needs bash, grep, sed.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
pat='`[a-z_0-9]+` \([^)`]*default `[^`]*`'

# check_dir <runbook-dir> <src-dir>: prints FAIL lines and a final ok line,
# returns 1 on any failure.
check_dir() {
	local rb=$1 src=$2 fail=0 n=0 hits line file rest lno text claims claim name want got
	hits=$(grep -rnE "$pat" "${rb:?}" --include='*.md' 2>/dev/null || true)
	if [ -z "$hits" ]; then
		echo "FAIL: no default claim found in $rb: pattern stale"
		return 1
	fi
	while IFS= read -r line; do
		[ -n "$line" ] || continue
		file=${line%%:*}
		rest=${line#*:}
		lno=${rest%%:*}
		text=${rest#*:}
		# drop each claim that a history marker follows directly
		text=$(printf '%s\n' "$text" | sed -E "s/$pat \\(was default //g")
		claims=$(printf '%s\n' "$text" | grep -oE "$pat" | sed -E 's/` \(.*default `/|/; s/`$//; s/^`//')
		for claim in $claims; do
			name=${claim%%|*}
			want=${claim#*|}
			n=$((n + 1))
			if ! grep -rqE "Cvar_Get\( *\"$name\" *," "${src:?}" 2>/dev/null; then
				echo "FAIL: $file:$lno: \`$name\` has no Cvar_Get in src"
				fail=1
				continue
			fi
			got=$(grep -rhoE "Cvar_Get\( *\"$name\" *, *\"[^\"]*\"" "${src:?}" 2>/dev/null | head -1 | sed -E 's/.*, *"([^"]*)"$/\1/')
			if [ "$got" != "$want" ]; then
				echo "FAIL: $file:$lno: \`$name\` claims default $want, Cvar_Get says $got (history: add \"(was default \`$want\`, ...)\")"
				fail=1
			fi
		done
	done <<< "$hits"
	[ $fail -eq 0 ] && echo "ok: $n runbook default claims match Cvar_Get"
	return $fail
}

# selfcase <name> <runbook line> <want rc> <want message substring>
selfcase() {
	local name=$1 text=$2 wantrc=$3 wantmsg=$4 out rc
	printf '%s\n' "$text" > "${T:?}/rb/case.md"
	out=$(check_dir "$T/rb" "$T/src")
	rc=$?
	if [ "$rc" -ne "$wantrc" ]; then
		echo "FAIL: self-case '$name': rc $rc, wanted $wantrc: $out"
		exit 1
	fi
	case $out in
	*"$wantmsg"*) ;;
	*)
		echo "FAIL: self-case '$name': message lacks '$wantmsg': $out"
		exit 1
		;;
	esac
}

T=$(mktemp -d "${TMPDIR:-/tmp}/runbook-defaults.XXXXXX") || exit 1
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/rb" "$T/src"
printf '%s\n' 'x = Cvar_Get("r_selfcase", "1", CVAR_ARCHIVE);' 'y = Cvar_Get("r_other", "2", 0);' > "$T/src/s.c"
selfcase "right default" '`r_selfcase` (default `1`), prose.' 0 "ok: 1 runbook"
selfcase "changed default" '`r_selfcase` (default `9`), prose.' 1 "claims default 9, Cvar_Get says 1"
selfcase "marked line" '`r_selfcase` (default `9` (was default `9` when written; `1` since X), prose.' 0 "ok: 0 runbook"
selfcase "unknown cvar" '`r_nosuchcvar` (default `0`), prose.' 1 "has no Cvar_Get in src"
selfcase "TASK158 text, unmarked" '`r_selfcase` (default `0`, the old pass: frames byte-identical).' 1 "claims default 0, Cvar_Get says 1"
selfcase "second claim on a marked line" '`r_selfcase` (default `9` (was default `9` when written), `r_other` (default `7`), prose.' 1 "r_other\` claims default 7, Cvar_Get says 2"
trap - EXIT
rm -rf "${T:?}"

rb=${1:-$root/docs/runbook}
src=${2:-$root/src}
check_dir "$rb" "$src"
exit $?
