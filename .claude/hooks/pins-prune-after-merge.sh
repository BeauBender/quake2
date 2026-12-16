#!/bin/bash
# PostToolUse hook (matcher: Bash, TASK319). After a Bash call that merges
# a pull request, deletes the pin stores of closed cards on a host that
# keeps per-card stores: it runs scripts/pins-prune.sh --apply of the
# checkout that holds this hook, on the root $PINS_CARD_ROOT names (see
# doc/100_renderpins.md). The prune takes only the stores of cards closed
# as completed more than 30 minutes ago, so the merged card's own store
# goes at a later merge (FIX349).
#
# With PINS_CARD_ROOT unset or empty it does nothing and prints nothing. It
# acts only when the hook JSON on stdin is a PostToolUse event of the Bash
# tool (python3 -I reads it) whose tool_response is an object that marks no
# failure (interrupted or is_error true, success false, or a non-zero
# exit_code, exitCode, returncode or return_code), and whose command holds
# one of the merge entry points:
#   - gh, bare or by a path (/usr/local/bin/gh), then pr, then merge, with
#     flags allowed between them (gh pr -R owner/name merge 12);
#   - a merge-queue.sh run with process-one (the dev-loop merge queue,
#     which runs its gh pr merge inside the script, where no hook sees it).
# The match is on the command's text, not a shell parse: gh pr merge --help,
# or the words inside an echo or a commit message, also run the prune.
# That is harmless, because what it deletes depends only on which cards
# are closed, never on what ran it. A merge by a command of another name (a
# renamed merge-queue.sh or process-one, say) runs no prune, and nothing
# says so: the stores wait for the next merge the match knows.
#
# It deletes only with reviewed code. The prune runs when this hook is in a
# main checkout (.git is a directory; a linked worktree, where a lane's
# unreviewed prune would run, has a file) and this hook, the prune and
# every file the prune runs (scripts/lib, scripts/bench) hold what
# origin/main holds, after a fetch, whatever HEAD and the branch are. So a
# dirty script, and a checkout behind a main that changed one of them, do
# not prune until the checkout is current. The same comparison with the
# origin/main of the last fetch comes first, before any file of the checkout
# is sourced, built or run. A failed fetch prunes nothing.
# Otherwise it prints one line. (A lane's copy of this hook could drop the
# check; nothing here can stop that.)
#
# It never changes the merge's outcome: the merge has run when a PostToolUse
# hook starts, and every path here exits 0. A failure (the JSON cannot be
# read, the prune exits non-zero, outlives its bound or cannot start) prints
# one line to stderr. The prune's own lines go to stdout.
#
# The bound: the fetch and the prune each run under the process supervisor
# (scripts/lib/supervise.c, record 0016), which stops the whole process
# group of a command at its deadline, TERM then KILL after the grace, and
# returns once the group is empty. So no gh, find or rm of the prune is
# left running. At most 15 + 2 + 2 s for the fetch and 75 + 10 + 2 s for
# the prune: 106 s of the 120 s the PostToolUse entry in
# .claude/settings.json gives the hook. The first run after a change of
# supervise.c or of the compiler also builds the supervisor, with no bound
# of its own.
#
# Usage: registered in .claude/settings.json; tested by
# tests/check-pins-prune.sh.
bound=75

input=$(cat) || input=
[ -n "${PINS_CARD_ROOT:-}" ] || exit 0

# say <text>: the one line, then stop
say() {
	echo "pins-prune-after-merge: $*" >&2
	exit 0
}

case $input in
*merge*) ;;
*) exit 0 ;;
esac

verdict=$(printf '%s' "$input" | python3 -I -c '
import json, re, sys
try:
    d = json.load(sys.stdin)
except Exception:
    print("unreadable")
    sys.exit(0)
if not isinstance(d, dict):
    print("unreadable")
    sys.exit(0)
if d.get("hook_event_name", "PostToolUse") != "PostToolUse" or d.get("tool_name") != "Bash":
    print("skip")
    sys.exit(0)
ti = d.get("tool_input")
cmd = ti.get("command") if isinstance(ti, dict) else None
# gh, bare or by a path, at the start of a word; flags (with a value or
# not) between gh, pr and merge; merge ends a word
path = r"(?:[^\s;&|()`\x22\x27]*/)?"
ghcmd = r"(?:^|[\s;&|(`])" + path + r"gh\s+"
flags = r"(?:-\S+\s+(?:[^\s;&|()`-]\S*\s+)?)*"
merge = ghcmd + flags + r"pr\s+" + flags + r"merge(?=$|[\s;&|)`])"
# the dev-loop merge queue: merge-queue.sh, then process-one
queue = r"merge-queue\.sh[\x22\x27]?\s+(?:[^;&|\n]*\s)?process-one(?![\w-])"
if not isinstance(cmd, str) or not (re.search(merge, cmd) or re.search(queue, cmd)):
    print("skip")
    sys.exit(0)
r = d.get("tool_response")
if not isinstance(r, dict):
    print("skip")
    sys.exit(0)
if r.get("interrupted") is True or r.get("is_error") is True or r.get("success") is False:
    print("skip")
    sys.exit(0)
for k in ("exit_code", "exitCode", "returncode", "return_code"):
    if r.get(k) not in (None, 0):
        print("skip")
        sys.exit(0)
print("merge")
' 2> /dev/null) || say "the hook input could not be read (python3 failed); no prune"

case $verdict in
merge) ;;
skip) exit 0 ;;
*) say "the hook input is not the JSON of a tool call; no prune" ;;
esac

here=$(CDPATH='' cd -P -- "$(dirname -- "$0")/../.." 2> /dev/null && /bin/pwd -P) ||
	say "cannot find the checkout that holds this hook; no prune"
cd "$here" || say "cannot enter the checkout that holds this hook; no prune"
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT
[ -d .git ] || say "this is not the main checkout; no prune"
[ -f scripts/pins-prune.sh ] && [ -f scripts/lib/supervise.sh ] ||
	say "there is no scripts/pins-prune.sh or scripts/lib/supervise.sh beside this hook; no prune"
# current: this hook, the prune and all it runs are origin/main's, as this
# checkout knows it ("command": no shell function stands in for git)
current() {
	command git --no-optional-locks diff --quiet --no-ext-diff refs/remotes/origin/main -- \
		.claude/hooks/pins-prune-after-merge.sh scripts/pins-prune.sh scripts/lib scripts/bench > /dev/null 2>&1
}
other="this checkout's prune, or a file it runs, is not origin/main's; no prune"
current || say "$other" # nothing of the checkout has run yet
# shellcheck source=../../scripts/lib/supervise.sh
. scripts/lib/supervise.sh
GIT_TERMINAL_PROMPT=0 sv_run --timeout 15 --grace 2 -- git -c core.hooksPath=/dev/null fetch -q --no-tags --no-auto-gc \
	origin +refs/heads/main:refs/remotes/origin/main > /dev/null 2>&1 ||
	say "git fetch origin main failed or could not run; no prune"
current || say "$other" # against the main just fetched

rc=0
sv_run --timeout "$bound" --grace 10 -- /bin/bash "$here/scripts/pins-prune.sh" --apply 2>&1 || rc=$?
case $rc in
0) ;;
124) say "the prune did not finish in $bound s; the rest waits for the next merge" ;;
*) say "the prune exited $rc; nothing it refused was deleted" ;;
esac
exit 0
