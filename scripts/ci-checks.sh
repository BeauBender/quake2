#!/bin/sh
# The gate's invariants in CI (FIX115): runs every check named in
# tests/ci-checks.txt through scripts/gate-checks.sh, the scheduler that
# scripts/test.sh runs tests/check-*.sh with. The invariants job of
# .github/workflows/macos.yml runs this, with the <NAME>_REQUIRE variables
# the runner satisfies set to 1. tests/ci-local-only.txt names the checks
# that run on the build host's gate only, each with its reason, and
# tests/check-ci-parity.sh keeps the two lists equal to tests/check-*.sh.
#
# Fails closed: a name in the list that is not an executable
# tests/check-*.sh, or an empty list, is an error (status 2); otherwise the
# status is that of scripts/gate-checks.sh. A line of tests/ci-checks.txt is
# read as tests/check-ci-parity.sh reads it: a "#" starts a comment, the
# blanks (space, tab) around the name are dropped, a blank line is skipped,
# and the rest is one name, with no blank and no ":" in it; a carriage return
# anywhere is refused. --list prints the names and runs nothing, for that
# check to compare.
#
# The invariants jobs are a matrix of three, fast, fast2 and ios, and
# the harness job of its own (TASK211, PERF4, PERF13): CI_CHECKS_GROUP is
# fast, fast2, harness or ios, and the job runs the checks of tests/ci-checks.txt
# that scripts/ci-select.sh chooses for that group from tests/ci-map.txt.
# On a pull request (GITHUB_EVENT_NAME pull_request), in every group, it
# passes the paths the change touches, HEAD^1..HEAD of the merge commit the
# checkout is, NUL-delimited; any other event, a HEAD that is not a merge
# commit or a git that fails passes "every path", so every check of the
# group runs (for harness, every harness check). Fails closed: a selector that fails, or prints a name it was not
# given or none for fast, fast2 or ios, makes the job run every check of the list.
# Only the harness group may run none, and then the job passes. Unset, every
# check runs, as before. --select prints the names the group would run and
# runs nothing, for tests/check-ci-map.sh.
#
# CI_CHECKS_TEXT=true, set by the workflow for a change of texts only (PERF16,
# .github/scripts/ci-same-tree.sh): fast runs the checks that
# scripts/text-select.sh names, but for those of tests/ci-local-only.txt, and
# any other group runs none. The list is that of the change's base, since no
# script is a text. A list that fails, is empty or names a stranger makes fast
# run every check of tests/ci-checks.txt.
#
# The mutants (TASK257, TASK310): for that pull request, in any group, once
# its checks were chosen from the change, the selector's mutants mode names
# the checks, harness, fast, fast2 or ios, whose mutants no changed path reaches
# (the "mutants" lines of tests/ci-map.txt), and each chosen one gets CHECK_<NAME>_MUTANTS=0: it
# runs its plain cases alone. Any other event, group or fallback, and a
# selector that fails or prints a name it was not given or one twice, sets
# none: every mutant runs. A CHECK_*_MUTANTS from the environment is
# dropped first. --mutants prints the variables set, NAME=0 a line, and
# runs nothing, for tests/check-ci-map.sh.
#
# Usage: scripts/ci-checks.sh [--list | --select | --mutants]
set -eu
me=ci-checks

# GATE_ALL, GATE_PRE_PUSH_IN_IDENTITY_ENV,
# GATE_QUICK and GATE_TIMES are the local gate's own (scripts/test.sh), never a
# CI run's (a nested run would take GATE_QUICK for its own quick stage, FIX304)
unset GATE_ALL GATE_PRE_PUSH_IN_IDENTITY_ENV GATE_QUICK GATE_TIMES
# only the selection below leaves a check's mutants out. The names come
# from the shell's own set, no command found on PATH; a line that is not
# one whole name of that shape is skipped. POSIX: dash refuses bash's
# ${!CHECK_@} (TASK257 review round 1, N3)
while IFS= read -r v; do
	v=${v%%=*}
	case $v in
		CHECK_*_MUTANTS) ;;
		*) continue ;;
	esac
	case $v in *[!A-Z0-9_]*) continue ;; esac
	unset "$v"
done << vars
$(set)
vars

list=
select=
mutants=
case ${1-} in
	--list) list=1 ;;
	--select) select=1 ;;
	--mutants) mutants=1 ;;
	"") ;;
	*) echo "$me: usage: scripts/ci-checks.sh [--list | --select | --mutants]" >&2; exit 2 ;;
esac
cr=$(printf '\r')

CDPATH='' cd "$(dirname "$0")/.."

# Only the variables of one keep list reach the checks (FIX442): not a check's
# test hook, nor a MAKEFLAGS=-i or -n, which would turn a failing or empty
# build into success. A tree with neither the list nor a Makefile is a check's
# scratch copy of this script.
if [ -s scripts/lib/gate-env.sh ]; then
	. scripts/lib/gate-env.sh
	gate_env_only ci-checks.sh "$@"
elif [ -e scripts/lib/gate-env.sh ] || [ -e Makefile ]; then
	echo "$me: scripts/lib/gate-env.sh is missing or empty, so a check could get any variable; nothing ran" >&2
	exit 2
fi

set --
while IFS= read -r line || [ -n "$line" ]; do
	case $line in
		*"$cr"*) echo "$me: a line of tests/ci-checks.txt holds a carriage return" >&2; exit 2 ;;
	esac
	n=${line%%#*}
	while :; do case $n in [" 	"]*) n=${n#?} ;; *) break ;; esac; done
	while :; do case $n in *[" 	"]) n=${n%?} ;; *) break ;; esac; done
	[ -n "$n" ] || continue
	case $n in
		*[" 	:"]* | */* | .*) echo "$me: '$n' in tests/ci-checks.txt is not a tests/check-*.sh name" >&2; exit 2 ;;
		check-*.sh) ;;
		*) echo "$me: '$n' in tests/ci-checks.txt is not a tests/check-*.sh name" >&2; exit 2 ;;
	esac
	if [ ! -f "tests/$n" ] || [ ! -x "tests/$n" ]; then
		echo "$me: tests/$n, named in tests/ci-checks.txt, is not an executable check" >&2
		exit 2
	fi
	set -- "$@" "tests/$n"
done < tests/ci-checks.txt
if [ $# -eq 0 ]; then
	echo "$me: tests/ci-checks.txt names no check" >&2
	exit 2
fi
if [ -n "$list" ]; then
	for t; do printf '%s\n' "${t#tests/}"; done
	exit 0
fi

# The group of the invariants job's matrix (TASK211), or none: every check.
group=${CI_CHECKS_GROUP-}
mvars=
case $group in
	"" | fast | fast2 | harness | ios) ;;
	*) echo "$me: CI_CHECKS_GROUP is fast, fast2, harness or ios, or unset" >&2; exit 2 ;;
esac
text=
case ${CI_CHECKS_TEXT-}:$group in
	true:fast) text=1 ;;
	true:?*) set --; group= ;;
esac
if [ -n "$group" ]; then
	set -f
	# the candidates by name, kept for the fallback
	for t do set -- "$@" "${t#tests/}"; shift; done
	cands=" $* "
	tmp=$(mktemp -d "${TMPDIR:-/tmp}/ci-checks.XXXXXX")
	changed=-
	base=
	if [ "${GITHUB_EVENT_NAME-}" = pull_request ]; then
		# the checkout of a pull request is the merge of its head into its
		# base: HEAD^1 is the base, and the change is HEAD^1..HEAD
		if git rev-parse -q --verify 'HEAD^2^{commit}' > /dev/null 2>&1 &&
			git diff --no-renames --no-relative --name-only -z 'HEAD^1' HEAD > "$tmp/changed" 2> /dev/null; then
			changed=$tmp/changed
			base=HEAD^1
		else
			echo "$me: $group: the change cannot be read (HEAD is not a merge commit, or git failed); every check of the group runs" >&2
		fi
	fi
	ok=1
	# (--base: a change that only adds lines to the two lists is judged by the
	# base's map, as in scripts/test.sh; PERF5)
	if [ -n "$text" ]; then
		set -- scripts/text-select.sh --checks
	else
		set -- scripts/ci-select.sh tests/ci-map.txt "$group" "$changed" ${base:+--base "$base"} "$@"
	fi
	if bash "$@" > "$tmp/sel"; then
		set --
		while IFS= read -r n || [ -n "$n" ]; do
			[ -z "$text" ] || ! grep -q "^$n:" tests/ci-local-only.txt || continue
			case $cands in *" $n "*) ;; *) ok=0; break ;; esac
			case " $* " in *" tests/$n "*) ok=0; break ;; esac
			set -- "$@" "tests/$n"
		done < "$tmp/sel"
		# only the harness group may be empty (no harness check reads a
		# path the change touches)
		[ $# -gt 0 ] || [ "$group" = harness ] || ok=0
	else
		ok=0
	fi
	# the mutants: names the selector was given, each once
	muts=
	if [ "$ok" = 1 ] && [ "$changed" != - ]; then
		# (the candidates go unquoted: set -f, and each holds no blank)
		# shellcheck disable=SC2086
		if bash scripts/ci-select.sh tests/ci-map.txt mutants "$changed" --base "$base" $cands > "$tmp/mut"; then
			while IFS= read -r n || [ -n "$n" ]; do
				case $cands in *" $n "*) ;; *) muts=-; break ;; esac
				case " $muts " in *" $n "*) muts=-; break ;; esac
				muts="$muts${muts:+ }$n"
			done < "$tmp/mut"
		else
			muts=-
		fi
		if [ "$muts" = - ]; then
			echo "$me: $group: the selector's mutants mode failed or printed a name it was not given; every mutant runs" >&2
			muts=
		fi
	fi
	rm -rf "${tmp:?}"
	for n in $muts; do
		case " $* " in *" tests/$n "*) ;; *) continue ;; esac
		v=$(printf '%s' "${n%.sh}" | tr 'abcdefghijklmnopqrstuvwxyz-' 'ABCDEFGHIJKLMNOPQRSTUVWXYZ_')_MUTANTS
		case $v in *[!A-Z0-9_]*) continue ;; esac
		export "$v=0"
		mvars="$mvars${mvars:+ }$v=0"
	done
	if [ -n "$mvars" ]; then
		echo "$me: $group: mutants left out (no changed path is one they edit, tests/ci-map.txt): $mvars" >&2
	fi
	if [ "$ok" != 1 ]; then
		# fail closed: never fewer checks than the list
		echo "$me: $group: the selector failed or printed a name it was not given; every check of tests/ci-checks.txt runs" >&2
		set --
		for n in $cands; do set -- "$@" "tests/$n"; done
	fi
	set +f
fi
if [ -n "$select" ]; then
	for t; do printf '%s\n' "${t#tests/}"; done
	exit 0
fi
if [ -n "$mutants" ]; then
	for v in $mvars; do printf '%s\n' "$v"; done
	exit 0
fi
if [ $# -eq 0 ]; then
	echo "$me: no check of this group reads a path this change touches"
	exit 0
fi
# The long checks start first, longest first by run 45683223193 and, for the
# five PERF13 and PERF18 added, docs/runbook/PERF13.md and PERF18.md, so a
# group ends near half its check time (the scheduler refuses a name it is not
# given, so only those given are named).
first=
for n in check-metalfx-report.sh check-bench.sh check-require-guards.sh \
	check-bounded-run.sh check-gate-parallel.sh check-ci-map.sh \
	check-scenario-parsers.sh check-bench-quake2.sh \
	check-image-decoder-selftest.sh check-ref-metal.sh \
	check-unit-sanitizers.sh check-bench-entry.sh check-pins.sh check-ci-parity.sh; do
	case " $* " in *" tests/$n "*) first="$first${first:+ }$n" ;; esac
done
exec scripts/gate-checks.sh "" "$first" "$@"
