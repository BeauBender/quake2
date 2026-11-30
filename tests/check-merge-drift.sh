#!/bin/bash
# Invariant: merge.allowedDrift in .claude/dev-loop.json classifies paths as the
# dev-loop plugin's merge guard does. A lane merges without a fresh gate when
# main drifted only on allowed paths, so docs/runbook/INDEX.md (one line added by
# every lane) must be allowed, and a code path or the config itself must not be.
#
# No second matcher: the list is read from the committed config as JSON, and each path is tested with the guard's own rule, a shell
# `case "$path" in $glob)` (a `*` crosses `/`; brackets work; no `**`). Source of
# both: _devloop_first_non_doc_with, lib/doc-only.sh of the dev-loop plugin's
# merge guard (the function is not callable from a repo test, so the rule is
# copied here).
#
# Self-case: the same classification with every entry that covers the index
# removed from the list (a mutant) must refuse INDEX.md, so the check cannot
# pass without the list doing the work.
set -u
cd "$(dirname "$0")/.." || exit 1
cfg=${MERGE_DRIFT_CONFIG:-.claude/dev-loop.json}
[ -f "$cfg" ] || { echo "FAIL: $cfg missing"; exit 1; }

# The list, one entry per line. The guard reads the value as JSON and splits it
# into its quoted strings; ruby's JSON (tests/check-workflow-pins.sh uses ruby
# too) gives the same strings and survives a `]` inside a bracket glob.
list_of() {
	ruby -rjson -e 'puts JSON.parse(File.read(ARGV[0])).dig("merge", "allowedDrift")' "$1"
}

# The guard's matcher: 0 when the path matches an entry of the list.
allowed() { # <path> <globs, one per line>
	local path="$1" glob
	while IFS= read -r glob; do
		[ -n "$glob" ] || continue
		# shellcheck disable=SC2254 # $glob is a pattern by design
		case "$path" in
			$glob) return 0 ;;
		esac
	done <<EOT
$2
EOT
	return 1
}

globs=$(list_of "$cfg")
[ -n "$globs" ] || { echo "FAIL: no merge.allowedDrift entries read from $cfg"; exit 1; }

fail=0
expect() { # <allowed|refused> <path> <globs>
	local want="$1" path="$2" got=refused
	allowed "$path" "$3" && got=allowed
	if [ "$got" != "$want" ]; then
		echo "FAIL: $path is $got, expected $want"
		fail=1
	fi
}

for p in docs/runbook/INDEX.md docs/runbook/FIX246.md; do
	expect allowed "$p" "$globs"
done
for p in src/client/cl_main.c scripts/test.sh tests/check-x.sh .claude/dev-loop.json \
	.github/workflows/macos.yml Makefile CLAUDE.md doc/040_cvarlist.md doc/050_commands.md docs/DEPENDENCIES.md; do
	expect refused "$p" "$globs"
done

# Mutant: drop every entry that covers the index; the index must then be refused.
mutant=
while IFS= read -r g; do
	# shellcheck disable=SC2254
	case "docs/runbook/INDEX.md" in
		$g) ;;
		*) mutant="$mutant$g
" ;;
	esac
done <<EOT
$globs
EOT
if allowed docs/runbook/INDEX.md "$mutant"; then
	echo "FAIL: mutant list without an index entry still allows docs/runbook/INDEX.md"
	fail=1
fi

[ "$fail" -eq 0 ] || exit 1
echo "check-merge-drift: ok ($(printf '%s\n' "$globs" | wc -l | tr -d ' ') entries)"
