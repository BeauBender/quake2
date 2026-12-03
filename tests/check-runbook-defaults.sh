#!/bin/bash
# Invariant (TASK293): a default a runbook claims for a cvar, written as
# `cvar` (default `N` or `cvar` (archived, default `N` (no ")" or backtick
# between the name and "default"), equals the Cvar_Get("cvar", "N" default in
# src. A claim of a cvar with no Cvar_Get is refused. A line carrying the
# marker "(was default " is a dated history note and is skipped.
# Usage: check-runbook-defaults.sh [runbook-dir] [src-dir]. Needs no compiler.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
rb=${1:-$root/docs/runbook}
src=${2:-$root/src}
fail=0
n=0
pat='`[a-z_0-9]+` \([^)`]*default `[^`]*`'
hits=$(grep -rnE "$pat" "${rb:?}" --include='*.md' 2>/dev/null || true)
if [ -z "$hits" ]; then
	echo "FAIL: no default claim found in $rb: pattern stale"
	exit 1
fi
while IFS= read -r line; do
	[ -n "$line" ] || continue
	case $line in *"(was default "*) continue ;; esac
	file=${line%%:*}
	rest=${line#*:}
	lno=${rest%%:*}
	text=${rest#*:}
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
exit $fail
