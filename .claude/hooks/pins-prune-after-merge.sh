#!/bin/bash
# PostToolUse hook (matcher: Bash, TASK319). After a successful
# `gh pr merge`, deletes the pin stores of closed cards on a host that keeps
# per-card stores: it runs scripts/pins-prune.sh --apply of the checkout that
# holds this hook, on the root $PINS_CARD_ROOT names (see
# doc/100_renderpins.md). The merged card's store goes, and so does any other
# closed card's store an earlier run missed.
#
# With PINS_CARD_ROOT unset or empty it does nothing and prints nothing. It
# acts only when the hook JSON on stdin is a PostToolUse event of the Bash
# tool whose command runs `gh pr merge` (python3 -I reads it), and whose
# tool_response is an object that marks no failure (interrupted or
# is_error true, success false, or a non-zero exit_code, exitCode,
# returncode or return_code).
#
# It never changes the merge's outcome: the merge has run when a PostToolUse
# hook starts, and every path here exits 0. A failure (the JSON cannot be
# read, the prune exits non-zero, outlives its bound or cannot start) prints
# one line to stderr. The prune's own lines go to stdout.
#
# The bound: the prune runs under perl's alarm (the bound below, in
# seconds), the wall-time idiom the repository's tests already use; the
# SIGALRM ends the prune's shell, and a gh or rm it started finishes on its
# own. The PostToolUse entry in .claude/settings.json gives the hook 120 s.
#
# Usage: registered in .claude/settings.json; tested by
# tests/check-pins-prune.sh.
bound=90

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
if not isinstance(cmd, str) or not re.search(r"(?:^|[\s;&|(`])gh\s+pr\s+merge(?=$|[\s;&|)`])", cmd):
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
prune=$here/scripts/pins-prune.sh
[ -f "$prune" ] || say "there is no scripts/pins-prune.sh beside this hook; no prune"

# (the group's stderr is /dev/null so that bash's own "Alarm clock" notice
# is not a second line; the prune's stderr goes to stdout with its lines)
rc=0
{ perl -e 'alarm shift; exec @ARGV or exit 127' "$bound" /bin/bash "$prune" --apply < /dev/null 2>&1 || rc=$?; } 2> /dev/null
case $rc in
0) ;;
142) say "the prune did not finish in $bound s; the rest waits for the next merge" ;;
*) say "the prune exited $rc; nothing it refused was deleted" ;;
esac
exit 0
