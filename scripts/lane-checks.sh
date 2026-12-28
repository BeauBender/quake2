#!/bin/sh
# Before a review and the gate: runs the quick checks, and the slow steps that
# a rule names for the change (TASK397, docs/runbook/TASK397.md). It is no
# gate, and takes nothing out of the gate or of CI.
#
# Usage: scripts/lane-checks.sh [--list] [<base>]
#   <base>  the commit the change is against (default: the merge base of HEAD
#           and origin/main). The change is every path that differs from it,
#           committed or not, and the untracked files.
#   --list  prints what would run and what is left out, and runs nothing.
#
# It runs
#   - each step that a rule below names for a changed path;
#   - each tests/check-*.sh whose last green time in the gate's record
#     (scripts/gate-times.sh) is 20 s or less. The time of a red run is not
#     taken: a check that fails at once is not a quick one;
#   - each check of gate_quick in scripts/test.sh, whatever its time;
#   - each one with no such time. Without a record that is every check.
# One line names what is left out: every other check, the rules' other steps,
# the gate's builds and "make test", and the mutants of each check that has a
# "mutants" line in tests/ci-map.txt. One more line names those of them that
# belong to the change, with the command that runs them: a changed file is the
# check itself, or scripts/ci-select.sh, which reads that map for the gate,
# chooses the check or its mutants for the change. A check that runs here
# without its mutants is not named. No such check, no line.
#
# The checks run through scripts/gate-checks.sh, GATE_JOBS at a time (default
# 4). The whole output is in build/lane-checks.log; printed are the last lines
# of each red check, the time and what a check says it skipped. Where a rule
# matches, the run takes the host lock, as the gate does (BENCH_LOCK=0: no
# lock), and so can wait for a gate.
#
# Exit status: 0 all green, 1 a check is red, 2 it could not run.
set -euf

# <glob> <step> [<argument>]: a changed path that matches the glob (a case
# pattern, "*" matches "/" too) runs the step. A step that is not here ends
# every run with status 2 (tests/check-lane-checks.sh). A gate or a GitHub step
# that is red after this command was green adds a line.
rules='src/client/refresh/metal/* tests/check-scenario-parsers.sh
src/client/vid/* tests/check-scenario-parsers.sh
src/client/* tests/check-sdl-dynapi.sh
src/common/filesystem.c tests/check-sdl-dynapi.sh
src/common/* tests/check-unit-sanitizers.sh
src/game/* tests/check-unit-sanitizers.sh
src/server/* tests/check-unit-sanitizers.sh
scripts/*.sh tests/check-bounded-run.sh
tests/unit/* tests/check-unit-sanitizers.sh
tests/unit/* scripts/coverage.sh
src/client/* scripts/coverage.sh
Makefile tests/check-static-modules.sh --full
src/client/vid/* tests/check-static-modules.sh --full
tests/check-*.sh tests/check-stop-invariants.sh
tests/check-*.sh tests/check-wallclock-selftests.sh
scripts/*.sh tests/check-wallclock-selftests.sh'

die() {
	echo "lane-checks: $1" >&2
	exit 2
}
CDPATH='' cd "$(dirname "$0")/.."
# the checks get the environment the gate gives them
. scripts/lib/gate-env.sh
gate_env_only lane-checks.sh "$@"

list=
[ "${1:-}" != --list ] || { list=1 && shift; }
[ $# -le 1 ] || die "usage: scripts/lane-checks.sh [--list] [<base>]"
base=${1:-$(git merge-base HEAD refs/remotes/origin/main)} || die "no merge base with origin/main; name a base commit"
base=$(git rev-parse -q --verify "$base^{commit}") || die "the base is not a commit"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/lane-checks.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
{
	git diff --name-only --no-renames --no-relative --no-ext-diff -z "$base" -- &&
		git ls-files -z --others --exclude-standard
} > "$tmp/paths" || die "git cannot list the changed paths"
tr '\0' '\n' < "$tmp/paths" > "$tmp/changed"

# "<name> <seconds>" of each check's last green run
record=$(git rev-parse --git-common-dir)/gate-times.jsonl
if [ ! -f "$record" ]; then
	echo "lane-checks: this machine has no gate record, so no check has a time and every one runs"
	record=/dev/null
fi
awk '{
	red = all = $0
	if (!sub(/.*"checks":[{]/, "", all)) next
	sub(/[}].*/, "", all)
	gsub(/"/, "", all)
	sub(/.*"failed":\[/, "", red)
	sub(/\].*/, "", red)
	n = split(all, c, ",")
	for (i = 1; i <= n; i++)
		if (split(c[i], p, ":") == 2 && !index(red, "\"" p[1] "\"")) t[p[1]] = p[2]
}
END { for (k in t) print k, t[k] }' "$record" > "$tmp/times"

# the steps to run become the arguments; $slow has the names of the rules' own
set --
slow= name=
while read -r glob step arg; do
	[ -f "$step" ] && [ -x "$step" ] || die "a rule names $step, which is not here or cannot be run"
	name=${step##*/}$arg
	case " $slow " in *" $name "*) continue ;; esac
	while IFS= read -r path; do
		# shellcheck disable=SC2254 # the rule's glob is a pattern
		case $path in $glob) ;; *) continue ;; esac
		if [ -n "$arg" ]; then
			# the scheduler takes files, not arguments
			printf '#!/bin/sh\nexec %s %s\n' "$step" "$arg" > "$tmp/$name"
			chmod +x "$tmp/$name"
			step=$tmp/$name
		fi
		set -- "$@" "$step"
		slow="$slow $name"
		break
	done < "$tmp/changed"
done << EOF
$rules
EOF
[ -n "$name" ] || die "the rules cannot be read"
quick=$(sed -n 's/^gate_quick="\(.*\)"$/\1/p' scripts/test.sh) && [ -n "$quick" ] ||
	die "scripts/test.sh has no gate_quick list that can be read"
: > "$tmp/own"
left= own=
# what the map chooses for the change: harness checks, and checks with mutants
if [ -s "$tmp/paths" ]; then
	names=$(set +f && cd tests && printf '%s\n' check-*.sh)
	# shellcheck disable=SC2086 # names, one word each
	{
		bash scripts/ci-select.sh tests/ci-map.txt harness "$tmp/paths" --base "$base" $names > "$tmp/own" &&
			bash scripts/ci-select.sh tests/ci-map.txt mutants "$tmp/paths" --base "$base" $names > "$tmp/unmoved"
	} 2> "$tmp/err" || die "$(cat "$tmp/err")"
	awk 'FILENAME == ARGV[1] { off[$1] = 1; next }
		$1 == "mutants" && !($2 in off) { print $2 }' "$tmp/unmoved" tests/ci-map.txt >> "$tmp/own"
	sed -n 's/^tests\///p' "$tmp/changed" >> "$tmp/own"
fi
for name in coverage.sh check-static-modules.sh--full; do
	case " $slow " in *" $name "*) ;; *) left="$left $name" ;; esac
done
for step in $(set +f && printf '%s\n' tests/check-*.sh); do
	name=${step#tests/}
	case " $slow " in *" $name "*) continue ;; esac
	secs=$(awk -v n="$name" '$1 == n { print $2 }' "$tmp/times")
	case " $quick " in *" $name "*) secs=0 ;; esac
	if [ "${secs:-0}" -le 20 ]; then
		set -- "$@" "$step"
	else
		left="$left $name ($secs s)"
		! grep -qxF "$name" "$tmp/own" || own="$own${own:+; }$step"
	fi
done

if [ -n "$list" ]; then
	printf '%s\n' "$@" | sed 's/^.*\//would run: /'
elif [ -n "$slow" ] && [ "${BENCH_LOCK:-}" != 0 ] && [ -z "${BENCH_LOCK_TOKEN:-}" ]; then
	rm -rf "${tmp:?}"
	# (bench.sh sets LC_ALL; an empty one is as good as none)
	exec sh scripts/bench/bench.sh lock run lane-checks -- env "LC_ALL=${LC_ALL:-}" sh scripts/lane-checks.sh "$base"
fi
echo "lane-checks: $# steps; by a rule:${slow:- none}"
echo "lane-checks: left out, the gate or GitHub runs them: the builds, make test,$left; and the mutants of the checks that have a mutants line in tests/ci-map.txt"
[ -z "$own" ] || echo "lane-checks: left out, and a changed file belongs to them; to run them: $own"
rc=0
if [ -z "$list" ]; then
	for name in $(awk '$1 == "mutants" { print $2 }' tests/ci-map.txt | sort -u); do
		export "$(printf '%s' "${name%.sh}" | tr 'a-z-' 'A-Z_')_MUTANTS=0"
	done
	mkdir -p build
	GATE_PARENT=$$ GATE_JOBS=${GATE_JOBS:-4} scripts/gate-checks.sh "" "$slow" "$@" > build/lane-checks.log 2>&1 || rc=$?
	awk '/^gate: .*: ok, [0-9]+ s$/ { n = 0; next }
		/^gate: .*: FAILED \(.*\), [0-9]+ s$/ {
			print "---- red: " substr($0, 7)
			for (i = n > 15 ? n - 15 : 0; i < n; i++) print l[i]
			n = 0
			next
		}
		{ l[n++] = $0 }' build/lane-checks.log
	tail -n 1 build/lane-checks.log | sed 's/^gate: /lane-checks: /'
	grep '^check-[a-z0-9-]*: \(.* \)\{0,1\}skipped\(:\|$\)' build/lane-checks.log || :
fi
_ok=1
exit "$rc"
