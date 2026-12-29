#!/bin/bash
# Sends the newest results of scripts/mac-run.sh: it shows them, asks once, and
# then commits them on a branch of their own, results/mac-<date>, and pushes it.
# The repository is public, and so are the results from then on.
#
# Usage: scripts/mac-run-push.sh
#
# The commit is made in a temporary worktree on top of origin's main, so your
# checkout and its branch stay as they are, a commit of yours that is not
# pushed is not sent, and nothing goes to main. It goes through the
# repository's commit and push hooks, which refuse a file that names this Mac
# or your account. It has no name and no mail address of yours, unless that is
# GitHub's noreply address.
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
unset GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
stop() { echo "mac-run-push: $*" >&2; exit 1; }
cd "$(dirname "$0")/.." || exit 1

run=
for f in build/mac-run/*/summary.txt; do [ ! -f "$f" ] || run=$(dirname "$f"); done
[ -n "$run" ] || stop "there are no results yet: run scripts/mac-run.sh first"
name=$(basename "$run")
branch=results/mac-$name
mail=$(git config user.email)
case $mail in *@users.noreply.github.com) ;; *) mail=mac-run@example.invalid ;; esac # an address of nobody

cat "$run/summary.txt"
echo
echo "These files become public on GitHub, on the branch $branch:"
(cd "$run" && find . -type f | sed 's,^\./,  ,' | sort)
echo "Above is summary.txt alone. The others are in $run"
echo "Names that the script knows are taken out. To be sure, read failures.txt and download.txt there first."
printf 'Send them? (y = yes) '
read -r answer || answer=
case $answer in [Yy]*) ;; *) stop "nothing was sent. The results stay in $run" ;; esac

who="Mac test run"
work=$(mktemp -d "${TMPDIR:-/tmp}/mac-run-push.XXXXXX") || exit 1
git worktree add -q --detach "$work/tree" refs/remotes/origin/main || stop "git made no worktree"
mkdir -p "$work/tree/mac-runs" && cp -R "$run" "$work/tree/mac-runs/$name" || exit 1
send() { git -C "$work/tree" -c core.hooksPath=.githooks -c user.name="$who" -c user.email="$mail" \
	-c author.name="$who" -c author.email="$mail" -c committer.name="$who" -c committer.email="$mail" "$@"; }
send add mac-runs && send commit -q -m "Test results of a real Mac, $name" ||
	stop "the commit was refused, for the reason above; nothing was sent. The results stay in $run"
send push -q origin "HEAD:refs/heads/$branch" ||
	stop "the push was refused, for the reason above. The results stay in $run"
echo "Sent. Tell the agent: the results are on the branch $branch"
_ok=1
exit 0
