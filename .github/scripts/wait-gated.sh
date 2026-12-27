#!/bin/sh
# Holds a pull request's full macOS suite back until the merge gate passed
# its head (TASK355, docs/decisions/0018-ci-once-per-change.md). Called by
# the gated job of .github/workflows/macos.yml on a pull request; the jobs
# of the full suite wait for that job, whatever its result.
#
# It returns, so the suite starts, as soon as a ref under
# refs/maxine-agents/gated/ names the head: the merge queue pushes one when
# its gate has passed the head, and anyone who merges without that queue can
# push one by hand. The refs are read again every minute, because a ref
# pushed alone, to a head that is already there, starts no run. It returns
# at once for a pull request from a fork and on anything unclear (a
# malformed head, refs that cannot be read), and in any case after
# GATE_WAIT_MINUTES, so a lane that never gets a ref still ends in a full
# suite. It decides only when the suite starts, never that it does not run.
#
# Before it waits it writes head_tree=true or false to $GITHUB_OUTPUT:
# whether the checked-out merge commit, which every job of the run tests,
# has the tree of the head itself. Only then may a later push to main count
# this run as a test of that tree (ci-same-tree.sh).
#
# Needs git, date, grep, sleep and timeout(1), and a checkout of the merge
# commit with both parents. Tested by tests/check-full-suite.sh.
# Usage: PR_HEAD_SHA=... PR_HEAD_REPO=... GATE_WAIT_MINUTES=... \
#            sh .github/scripts/wait-gated.sh
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
me=wait-gated
head=${PR_HEAD_SHA:-}
tab=$(printf '\t')

go()
{
	echo "$me: $1; the full suite runs"
	_ok=1
	exit 0
}

same=false
if tested=$(git rev-parse -q --verify 'HEAD^{tree}') &&
	own=$(git rev-parse -q --verify "HEAD^2^{tree}") &&
	[ "$(git rev-parse -q --verify 'HEAD^2')" = "$head" ] &&
	[ "$tested" = "$own" ]; then
	same=true
fi
echo "$me: the tested tree is the head's own: $same"
echo "head_tree=$same" >> "${GITHUB_OUTPUT:-/dev/null}"

[ "${PR_HEAD_REPO:-}" = "${GITHUB_REPOSITORY:-}" ] || go "a pull request from another repository"
case $head in '' | *[!0-9a-f]*) go "no head commit" ;; esac
[ "${#head}" -eq 40 ] || go "no head commit"
case ${GATE_WAIT_MINUTES:-} in '' | *[!0-9]*) go "GATE_WAIT_MINUTES is not a number" ;; esac

GIT_TERMINAL_PROMPT=0
export GIT_TERMINAL_PROMPT
end=$(($(date +%s) + GATE_WAIT_MINUTES * 60))
echo "$me: waiting at most $GATE_WAIT_MINUTES min for a ref under refs/maxine-agents/gated/ at $head"
while :; do
	refs=$(timeout 30 git ls-remote "$GITHUB_SERVER_URL/$GITHUB_REPOSITORY" 'refs/maxine-agents/gated/*') ||
		go "the gated refs cannot be read"
	if printf '%s\n' "$refs" | grep -q "^$head${tab}refs/maxine-agents/gated/"; then
		go "the merge gate passed $head"
	fi
	[ "$(date +%s)" -lt "$end" ] || go "no gated ref after $GATE_WAIT_MINUTES min"
	sleep 60
done && _ok=1
