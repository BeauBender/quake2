#!/bin/bash
# Sends the newest results of scripts/mac-run.sh to a PRIVATE repository of
# yours on GitHub: it shows them, says where they go, asks once, and pushes them
# as one commit on a branch of their own, quake2-results/mac-<date>. Nothing goes
# to the public repository of the game.
#
# Usage: scripts/mac-run-push.sh
#
# Which repository: the one that you typed the last time, else the one that
# ~/.config/agents/memory_repo names, a file with one line, owner/name. Without
# either it asks, and after a push remembers the answer in this checkout's own
# git settings, which are never sent (mac-run.results; "git config --unset
# mac-run.results" forgets it).
#
# It refuses a repository that can be read without signing in. The commit has no
# parent and holds the results alone, so the other branches there and your
# checkout here stay as they are. It has no name and no mail address of yours.
#
# Exit status: 0 pushed, 1 not pushed.
set -u
work=
_ok=0
trap '_rc=$?; [ -z "$work" ] || rm -rf "${work:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 130' HUP INT TERM
LC_ALL=C
export LC_ALL
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_PREFIX CDPATH
unset GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
stop() { echo "mac-run-push: $*" >&2; exit 1; }
cd "$(dirname "$0")/.." || exit 1

run=
for f in build/mac-run/*/summary.txt; do [ ! -f "$f" ] || run=$(dirname "$f"); done
[ -n "$run" ] || stop "there are no results yet: run scripts/mac-run.sh first"
name=$(basename "$run")
branch=quake2-results/mac-$name

cat "$run/summary.txt"
echo
to=$(git config mac-run.results)
[ -n "$to" ] || [ ! -f "$HOME/.config/agents/memory_repo" ] || to=$(cat "$HOME/.config/agents/memory_repo")
new=
if [ -z "$to" ]; then
	printf 'Which PRIVATE repository of yours on GitHub gets the results? (owner/name) '
	read -r to || to=
	new=1
fi
case $to in
*[!A-Za-z0-9._/-]* | */*/* | [-.]* | */[-.]* | /* | */) to= ;;
*/*) ;;
*) to= ;;
esac
[ -n "$to" ] || stop "that is no owner/name; nothing was sent. The results stay in $run"

# the same way in as this checkout's: ssh, or https
case $(git remote get-url origin) in
git@github.com:*) url=git@github.com:$to.git ;;
*) url=https://github.com/$to.git ;;
esac
work=$(mktemp -d "${TMPDIR:-/tmp}/mac-run-push.XXXXXX") && mkdir "$work/home" || exit 1
# without a question for a password, which GitHub would not take
GIT_TERMINAL_PROMPT=0 git ls-remote "$url" > /dev/null 2> "$work/why" ||
	{ cat "$work/why" >&2; stop "this Mac is not signed in to GitHub, or not as somebody who may see $to; nothing was sent.
Without signing in: copy the folder $run to the Mac with the agent, for example with AirDrop"; }
# as a stranger: no settings, no helper that knows a password, and nobody to ask
if (cd "$work/home" && env HOME="$work/home" GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null GIT_TERMINAL_PROMPT=0 GIT_ASKPASS=/usr/bin/false \
	git -c credential.helper= ls-remote "https://github.com/$to.git") > /dev/null 2> "$work/stranger"; then
	stop "$to is PUBLIC: anybody can read it. Nothing was sent. The results stay in $run"
fi
# GitHub hides a private repository from a stranger; a network that is down proves nothing
grep -iE 'could not read Username|Authentication failed|not found' "$work/stranger" > /dev/null ||
	{ cat "$work/stranger" >&2; stop "it is not certain that $to is private; nothing was sent"; }

echo "These files go to your private repository $to, on the branch $branch:"
(cd "$run" && find . -type f | sed 's,^\./,  ,' | sort)
printf 'Send them? (y = yes) '
read -r answer || answer=
case $answer in [Yy]*) ;; *) stop "nothing was sent. The results stay in $run" ;; esac

who="Mac test run" mail=mac-run@example.invalid # an address of nobody
git init -q "$work/repo" && mkdir "$work/repo/quake2-mac-runs" && cp -R "$run" "$work/repo/quake2-mac-runs/$name" || exit 1
send() { git -C "$work/repo" -c core.hooksPath=/dev/null -c commit.gpgsign=false -c user.name="$who" -c user.email="$mail" \
	-c author.name="$who" -c author.email="$mail" -c committer.name="$who" -c committer.email="$mail" "$@"; }
export GIT_TERMINAL_PROMPT=0
# -f: a file that the person's own git settings ignore was in the list, too
send add -f quake2-mac-runs && send commit -q -m "Quake II: test results of a real Mac, $name" ||
	stop "git made no commit; nothing was sent. The results stay in $run"
send push -q "$url" "HEAD:refs/heads/$branch" ||
	stop "the push was refused, for the reason above. The results stay in $run"
[ -z "$new" ] || git config mac-run.results "$to"
echo "Sent, to your private repository. Tell the agent: the results are on the branch $branch"
_ok=1
exit 0
