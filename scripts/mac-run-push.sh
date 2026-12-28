#!/bin/bash
# Sends the newest results of scripts/mac-run.sh: it shows them, asks once, and
# then commits them on a branch of their own, results/mac-<date>, and pushes it.
# The repository is public, and so are the results from then on.
#
# Usage: scripts/mac-run-push.sh
#
# The commit is made in a temporary worktree, so your checkout and its branch
# stay as they are, and never on main. It goes through the repository's commit
# and push hooks, which refuse a file that names this Mac or your account.
#
# Exit status: 0 pushed, 1 not pushed.
set -u
work=
_ok=0
trap '_rc=$?; [ -z "$work" ] || { git worktree remove --force "${work:?}/tree" 2> /dev/null; rm -rf "${work:?}"; }; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 130' HUP INT TERM
LC_ALL=C
export LC_ALL
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE CDPATH
stop() { echo "mac-run-push: $*" >&2; exit 1; }
cd "$(dirname "$0")/.." || exit 1

run=
for f in build/mac-run/*/summary.txt; do [ ! -f "$f" ] || run=$(dirname "$f"); done
[ -n "$run" ] || stop "there are no results yet: run scripts/mac-run.sh first"
name=$(basename "$run")
branch=results/mac-$name
mail=$(git log -1 --format=%ae)
case $mail in *@users.noreply.github.com) ;; *) mail=mac-run@users.noreply.github.com ;; esac

cat "$run/summary.txt"
echo
echo "These files become public on GitHub, on the branch $branch:"
(cd "$run" && find . -type f | sed 's,^\./,  ,' | sort)
printf 'Send them? (y = yes) '
read -r answer || answer=
case $answer in [Yy]*) ;; *) stop "nothing was sent. The results stay in $run" ;; esac

work=$(mktemp -d "${TMPDIR:-/tmp}/mac-run-push.XXXXXX") || exit 1
git worktree add -q --detach "$work/tree" HEAD || stop "git made no worktree"
mkdir -p "$work/tree/mac-runs" && cp -R "$run" "$work/tree/mac-runs/$name" || exit 1
send() { git -C "$work/tree" -c core.hooksPath=.githooks -c user.name="Mac test run" -c user.email="$mail" "$@"; }
send add mac-runs && send commit -q -m "Test results of a real Mac, $name" ||
	stop "the commit was refused, for the reason above; nothing was sent. The results stay in $run"
send push -q origin "HEAD:refs/heads/$branch" ||
	stop "the push was refused, for the reason above. The results stay in $run"
echo "Sent. Tell the agent: the results are on the branch $branch"
_ok=1
exit 0
