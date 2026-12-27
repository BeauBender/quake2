#!/bin/sh
# Decides whether the harness job of .github/workflows/macos.yml
# (invariants_macos_harness, reported as "invariants_macos (harness)") takes
# a macOS runner (PERF4), and writes run=true or run=false to
# $GITHUB_OUTPUT, or to stdout when GITHUB_OUTPUT is unset or empty.
#
# run=false only when the event is pull_request and scripts/ci-checks.sh
# --select, with CI_CHECKS_GROUP=harness, exits 0 and prints no check name:
# the selector chose no harness check for the change (HEAD^1..HEAD of the
# merge commit), so the job would run none and pass. Everything else writes
# run=true: any other event (the nightly run runs every harness check, and
# so does a push to main, unless pull requests already passed the suite on
# what it brings: then the workflow's if: skips the job, TASK355), a
# selection that fails, and one that prints a name. The
# harness job, when it runs, chooses again from the same change. The
# workflow's if: also runs the job when this decision is missing.
#
# Run in the checkout's top directory, as the workflow runs it. Only check
# names and counts are printed, never a changed path. It exits 0 once the
# decision is written, and non-zero only when it cannot be written; the
# harness job then runs. Tested by tests/check-ci-map.sh.
#
# Usage: sh .github/scripts/harness-select.sh
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
me=harness-select

# decide <true|false>: write the decision and exit.
decide()
{
	if [ -n "${GITHUB_OUTPUT:-}" ]; then
		printf 'run=%s\n' "$1" >> "$GITHUB_OUTPUT" || exit 1
	else
		printf 'run=%s\n' "$1" || exit 1
	fi
	_ok=1
	exit 0
}

if [ "${GITHUB_EVENT_NAME:-}" != pull_request ]; then
	echo "$me: not a pull_request event; the harness job runs every check"
	decide true
fi
if ! sel=$(CI_CHECKS_GROUP=harness sh scripts/ci-checks.sh --select); then
	echo "$me: the selection failed; the harness job runs"
	decide true
fi
if [ -z "$sel" ]; then
	echo "$me: the selector chose no harness check; the harness job is skipped"
	decide false
fi
echo "$me: the selector chose $(printf '%s\n' "$sel" | wc -l | tr -d ' ') harness checks; the harness job runs:" $sel
decide true && _ok=1
