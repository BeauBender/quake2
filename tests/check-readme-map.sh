#!/bin/bash
# Invariant: every top-level entry of scripts/ and tests/ is named in
# docs/README.md (TASK291, AR-13 of docs/reviews/2026-11-26-window-140.md), or is
# on the allow list tests/baselines/doc-map-allow.txt.
#
# An entry is named when the README holds its path as written here: scripts/<file>
# or tests/<file> for a file, scripts/<dir>/ or tests/<dir>/ with the trailing
# slash for a directory (so scripts/upscale-report/ is not covered by
# scripts/upscale-report.sh). A row that names a family in its own words does not
# count; name each entry.
#
# The allow list: one "<dir>:<name or glob>|<reason>" line per entry (dir is
# scripts or tests), a "#" line is a comment. It is refused when a line has no
# reason, when its name holds a slash, and when it matches no entry of its
# directory (an entry that is gone must leave the list).
#
# Self-test (the default run ends with it): the real rules run on a scratch tree
# that mirrors the real entries as empty files and directories. One case adds an
# unnamed entry and must be refused; one removes the README mention of an existing
# entry and must be refused; one adds an allow line for an entry that does not
# exist and must be refused. Each is run again with its rule switched off
# (DOCMAP_DISABLE=readme|stale) and must then pass, so no case passes without its
# rule. bash 3.2.
#
# Environment: DOCMAP_ROOT (the tree to check, default this repository; the
# self-test is skipped when it is set), DOCMAP_DISABLE=readme|stale (switch one
# rule off, for the self-test only).
set -u

here=$(cd "$(dirname "$0")" && pwd) || exit 2
root=${DOCMAP_ROOT:-$(cd "$here/.." && pwd)}
readme="$root/docs/README.md"
allow="$root/tests/baselines/doc-map-allow.txt"
disable=${DOCMAP_DISABLE:-}

fail=0
bad() { echo "FAIL: $*" >&2; fail=1; }

[ -f "$readme" ] || { echo "FAIL: no $readme" >&2; exit 1; }
[ -f "$allow" ] || { echo "FAIL: no $allow" >&2; exit 1; }

allowed() { # dir name
	local l pat
	while IFS= read -r l; do
		case "$l" in '#'* | '') continue ;; esac
		case "$l" in "$1:"*) ;; *) continue ;; esac
		pat=${l#"$1:"}
		pat=${pat%%|*}
		# shellcheck disable=SC2254
		case "$2" in $pat) return 0 ;; esac
	done < "$allow"
	return 1
}

named() { # path, with a trailing slash for a directory
	local esc
	esc=$(printf '%s' "$1" | sed 's/[.[\*^$+?(){}|]/\\&/g')
	case "$1" in
	*/) grep -qE "(^|[^A-Za-z0-9_.-])$esc" "$readme" ;;
	*) grep -qE "(^|[^A-Za-z0-9_.-])$esc([^A-Za-z0-9_.-]|\$)" "$readme" ;;
	esac
}

if [ "$disable" != readme ]; then
	for d in scripts tests; do
		for p in "$root/$d"/*; do
			[ -e "$p" ] || continue
			n=${p##*/}
			allowed "$d" "$n" && continue
			if [ -d "$p" ]; then
				named "$d/$n/" || bad "$d/$n/ is not named in docs/README.md (name it there, or allow it with a reason in tests/baselines/doc-map-allow.txt)"
			else
				named "$d/$n" || bad "$d/$n is not named in docs/README.md (name it there, or allow it with a reason in tests/baselines/doc-map-allow.txt)"
			fi
		done
	done
fi

while IFS= read -r l; do
	case "$l" in '#'* | '') continue ;; esac
	case "$l" in
	scripts:* | tests:*) ;;
	*) bad "allow line does not start with scripts: or tests: -- $l"; continue ;;
	esac
	case "$l" in *'|'?*) ;; *) bad "allow line has no reason -- $l"; continue ;; esac
	d=${l%%:*}
	pat=${l#*:}
	pat=${pat%%|*}
	case "$pat" in */*) bad "allow name holds a slash -- $l"; continue ;; esac
	[ "$disable" = stale ] && continue
	hit=0
	for p in "$root/$d"/*; do
		[ -e "$p" ] || continue
		# shellcheck disable=SC2254
		case "${p##*/}" in $pat) hit=1 ;; esac
	done
	[ "$hit" = 1 ] || bad "allow line matches no entry of $d/ (remove it) -- $l"
done < "$allow"

if [ -z "${DOCMAP_ROOT:-}" ]; then
	T=$(mktemp -d "${TMPDIR:-/tmp}/readme-map.XXXXXX") || exit 2
	trap 'rm -rf "${T:?}"' EXIT
	mk() { # a fresh scratch tree in $T/$1
		local d p
		mkdir -p "${T:?}/$1/docs" "${T:?}/$1/tests/baselines"
		cp "$readme" "${T:?}/$1/docs/README.md"
		cp "$allow" "${T:?}/$1/tests/baselines/doc-map-allow.txt"
		for d in scripts tests; do
			mkdir -p "${T:?}/$1/$d"
			for p in "$root/$d"/*; do
				[ -e "$p" ] || continue
				if [ -d "$p" ]; then mkdir -p "${T:?}/$1/$d/${p##*/}"; else : > "${T:?}/$1/$d/${p##*/}"; fi
			done
		done
	}
	run() { # tree [disabled rule]
		DOCMAP_ROOT="${T:?}/$1" DOCMAP_DISABLE=${2:-} "$here/check-readme-map.sh" > "${T:?}/out.$1" 2>&1
	}
	expect() { # case name, tree, the rule the case tests
		if run "$2"; then bad "selftest $1: the real rules passed a tree they must refuse"; return; fi
		if ! run "$2" "$3"; then bad "selftest $1: still refused with its rule off ($3); it does not test that rule: $(cat "${T:?}/out.$2")"; return; fi
		echo "ok selftest $1"
	}

	mk clean
	run clean || bad "selftest clean: the unchanged scratch tree was refused: $(cat "${T:?}/out.clean")"
	mk unnamed
	: > "${T:?}/unnamed/scripts/brand-new-script.sh"
	expect unnamed-entry unnamed readme
	mk dropped
	sed -i.bak 's#`scripts/setup.sh`#`the setup script`#' "${T:?}/dropped/docs/README.md"
	expect removed-mention dropped readme
	mk stale
	printf 'scripts:gone-script.sh|a script that no longer exists\n' >> "${T:?}/stale/tests/baselines/doc-map-allow.txt"
	expect stale-allow stale stale
fi

[ "$fail" = 0 ] && echo "ok readme-map: every top-level entry of scripts/ and tests/ is named in docs/README.md or allowed"
exit "$fail"
