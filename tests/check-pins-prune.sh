#!/bin/sh
# Invariant (TASK319): scripts/pins-prune.sh deletes <root>/<ID>/pins only
# for a card id whose one issue was CLOSED as COMPLETED more than 30
# minutes ago, while no job holds the host lock and nothing in the store
# was written in the last 30 minutes (FIX349); it keeps everything else and
# fails closed. The PostToolUse hook .claude/hooks/pins-prune-after-merge.sh runs
# it after a successful `gh pr merge` when PINS_CARD_ROOT is set, from a
# main checkout whose files are origin/main's, does nothing otherwise, and
# never fails.
#
# Each case runs on its own folder under one mktemp -d, with a fake gh on
# PATH (it reads the cards' issues from a file, answers CLOSED as COMPLETED
# in 2020 for a card it does not list, and logs its calls), HOME set to a
# folder of the case, and the host lock's state in a folder of this run.
# The stores' files are dated 2020.
#
# The prune (a mutant that each case catches in brackets):
#   closed    --apply on a CLOSED card: its pins go, its notes and sent
#             frames stay, the line says deleted [rm-card-folder]
#   open      an OPEN card's pins stay [open-deleted]
#   ghfail    gh exits 1 after printing CLOSED, and gh prints a state that
#             is neither OPEN nor CLOSED: both stores stay, status 1
#             [gh-fail-ignored, state-unchecked]
#   pinslink  <ID>/pins a symbolic link: refused as a link, its target and
#             the link stay, status 1 [pins-link-followed]
#   innerlink a link inside a store: refused, the store stays, status 1
#             [inner-link-ignored]
#   cardlink  <ID> a link to a folder outside the root: refused as
#             resolving outside, the outside pins stay [resolve-skipped]
#   storegit  <ID> a git work tree: refused, the store stays
#             [store-git-skipped]
#   rootgit   a root inside a git work tree: status 2, nothing deleted, no
#             gh call [root-git-skipped]
#   slash     the root /: status 2 "is /" before any gh, find, du or rm
#             (each a logging stub ahead of PATH) [slash-allowed]
#   home      the root $HOME (a folder of the case): status 2 "is $HOME"
#             before any gh, find, du or rm; its stores stay [home-allowed]
#   homeup    a root that holds $HOME: status 2 [holds-home-allowed]
#   dry       no --apply: "would delete", nothing deleted [dry-deletes]
#   noncard   foo, task1, TASK, 1TASK and TASK1x with pins (gh would say
#             CLOSED): untouched, never asked about [any-name]
#   envroot   PINS_CARD_ROOT is the root when no ROOT is given; neither
#             gives status 2; an empty ROOT argument is status 2, not the
#             PINS_CARD_ROOT root [empty-root-fallback]
#   slashhome a copy without the "is /" guard still refuses the root / as
#             holding $HOME, before any tool runs [slash-home-uncovered]
#   perm      a root that is other-writable, or not owned by the user (a
#             fake id prints another uid): status 2, no gh call; a card
#             folder group-writable, or a pins folder other-writable: kept,
#             status 1, no gh call [root-mode-ignored, owner-unchecked,
#             card-mode-ignored, store-mode-ignored]
#   race      a gh that changes the store while it answers CLOSED (the
#             swap a writer would race in): the card folder swapped for a
#             link to a victim folder, or for an other-writable folder;
#             pins swapped for a link to the victim's pins, or for an
#             other-writable folder; a link put inside pins. Each is
#             refused after the gh call with its own line, status 1, and
#             the victim and the store stay [late-path-unchecked,
#             late-card-mode-unchecked, late-pins-link-unchecked,
#             late-pins-mode-unchecked, late-inner-link-unchecked]
#   none      a card with no issue: kept for that reason [none-ignored]
#   multi     a card with an OPEN and a CLOSED issue: kept [multi-ignored]
#   reason    cards closed as NOT_PLANNED, as DUPLICATE and with no reason:
#             kept [reason-ignored]
#   recent    cards closed just now, 28 minutes ago and in a day: kept; one
#             closed 32 minutes ago: deleted [recent-deleted,
#             margin-dropped]
#   badtime   a CLOSED card with no closing time, one that is no time, and
#             the year 1: kept, status 1 [time-unchecked]
#   locked    a job holds the host lock (with the token of its hold in the
#             prune's environment): kept while it does; deleted once the job
#             ended [lock-not-taken, lock-token-kept, lock-waited]; the same
#             when the hold is of the display alone, which an ask for a cpu
#             unit does not conflict with [needs-dropped]
#   written   a file in the store written now, as by a record that runs
#             with BENCH_LOCK=0, and one written 29 minutes and 10 seconds
#             ago: kept [write-ignored]
#   timeout   accept_min in the prune is at least the timeout-minutes of
#             each job of card-acceptance.yml [accept-min-low,
#             timeout-grown, timeout-gone]
# The hook, in a git checkout with an origin of its own, beside the real
# scripts/lib and a stub scripts/pins-prune.sh that logs its call:
#   hrun      root set and a merge that succeeded, in each form: a compound
#             command, gh by a path, flags between pr and merge, and the
#             merge queue's process-one: the stub runs with --apply and the
#             root, the hook exits 0 and writes nothing to stderr
#             [hook-never-runs, gh-path-missed, gh-flags-missed,
#             queue-missed]
#   hlinked   the hook of a linked worktree at origin/main: one stderr line,
#             no run, exit 0 [linked-allowed]
#   hstale    the prune changed and not committed, changed in a local commit,
#             and changed on the origin since the last fetch; scripts/lib
#             changed, scripts/bench, the hook; an origin that is gone: the
#             same [content-unchecked, prune-unchecked, lib-unchecked,
#             bench-unchecked, hook-unchecked, fetch-skipped,
#             late-compare-dropped, fetch-failure-ignored]
#   hearly    a supervise.sh that writes a file when sourced: refused, and
#             there is no file; a git function in the environment does not
#             answer for git [early-compare-dropped, git-function-used]
#   hunset    PINS_CARD_ROOT unset, or empty: no run, no output
#             [hook-ignores-root]
#   hfail     the prune exits 1: the hook exits 0 with one stderr line;
#             input that is not JSON: the same, no run [hook-passes-status]
#   hslow     the prune outlives the bound (a copy with a short one) in a gh it
#             started: one stderr line, exit 0, and that gh is gone
#             [hook-unbounded, hook-leaves-gh]
#   hother    gh pr view, git merge, gh pr mergeable, merge-queue.sh add,
#             merge-queue.sh process-one-x, a Read tool call: no run
#             [any-command]
#   hfailed   a merge interrupted, is_error, success false, exit_code 1, a
#             PostToolUseFailure event, no tool_response: no run
#             [interrupt-ignored, exit-code-ignored, event-ignored]
# Then each mutant, a one-line change to a temp copy of the script or the
# hook, must fail its case.
#
# Needs sh, bash, git, python3, perl, cc, awk and find; no network.
# Usage: tests/check-pins-prune.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
CDPATH='' cd "$(dirname "$0")/.." || exit 1
# the prune refuses group- or other-writable folders; the cases make
# their folders with mkdir and set the modes they test by hand
umask 022
LC_ALL=C
export LC_ALL
me=check-pins-prune
top=$(pwd -P)
PRUNE=$top/scripts/pins-prune.sh
HOOK=$top/.claude/hooks/pins-prune-after-merge.sh
WORKFLOW=$top/.github/workflows/card-acceptance.yml
for f in "$PRUNE" "$HOOK" "$WORKFLOW"; do
	[ -f "$f" ] || { echo "$me: missing $f" >&2; exit 1; }
done
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pinsprune.XXXXXX") || exit 1
tmp=$(cd "${tmp:?}" && /bin/pwd -P) || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
unset PINS_CARD_ROOT PINS_PRUNE_REPO BENCH_LOCK BENCH_LOCK_TOKEN BENCH_LOCK_CPU BENCH_LOCK_WAIT GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_CEILING_DIRECTORIES
mkdir "$tmp/tpl"
# a host lock of this run's own, and one tool cache for every HOME
BENCH_STATE=$tmp/lockstate
. "$top/scripts/lib/supervise.sh"
SV_BIN=$(sv_path) && SUPERVISE_CACHE=${SV_BIN%/*} ||
	{ echo "$me: no process supervisor" >&2; exit 1; }
export BENCH_STATE SUPERVISE_CACHE
GRANT=$(cd "$top" && . scripts/lib/grant.sh && gr_path) || { echo "$me: no grant" >&2; exit 1; }
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TEMPLATE_DIR="$tmp/tpl"
if ! (. "$top/scripts/bench/core/common.sh" && bench_outside_repo "$tmp" "the temporary folder") 2> /dev/null; then
	echo "$me: the temporary folder is inside a git work tree; set TMPDIR outside one" >&2
	exit 1
fi
fail=0
say() { echo "$me: $*"; }

# the fake gh: "issue list ... --label id:<ID> ...", an issue for each line
# "<ID> <STATE> [<reason> [<closing time>]]" of $FAKE_STATES, printed as
# the prune's --jq prints it. A CLOSED with no reason was COMPLETED, with no
# time on 2020-01-01; "-" is an empty field. NONE prints no issue, FAIL a
# CLOSED one and exits 1, ODD the state closed; a card not listed is CLOSED.
# Every call goes to $GH_LOG
mkdir "$tmp/bin" "$tmp/stubs" "$tmp/racebin" "$tmp/idbin"
cat > "$tmp/bin/gh" << 'EOF'
#!/bin/sh
echo "gh $*" >> "$GH_LOG"
[ "$1 $2" = "issue list" ] || exit 1
id=
for a in "$@"; do
	case $a in id:*) id=${a#id:} ;; esac
done
[ -n "$id" ] || exit 1
case "$*" in *"--json state,stateReason,closedAt "*) ;; *) exit 1 ;; esac
grep -q "^$id " "$FAKE_STATES" || echo "$id CLOSED" >> "$FAKE_STATES"
awk -v i="$id" '
	$1 != i || $2 == "NONE" { next }
	$2 == "OPEN" { print "OPEN  "; next }
	$2 == "ODD" { $2 = "closed" }
	$2 == "FAIL" { $2 = "CLOSED"; bad = 1 }
	{
		w = $3 == "" ? "COMPLETED" : $3; t = $4 == "" ? "2020-01-01T00:00:00Z" : $4
		print $2, (w == "-" ? "" : w), (t == "-" ? "" : t)
	}
	END { exit bad }' "$FAKE_STATES"
EOF
# the racing gh: runs the case's $RACE script, as a writer racing the
# prune would act during the network call, dates what it left 2020, so that
# only the check each race names can refuse it, then answers CLOSED
cat > "$tmp/racebin/gh" << 'EOF'
#!/bin/sh
echo "gh $*" >> "$GH_LOG"
/bin/sh "$RACE"
find "$R" "$V" -exec touch -h -t 202001010000 {} +
echo CLOSED COMPLETED 2020-01-01T00:00:00Z
EOF
# a fake id: another user's uid
printf '#!/bin/sh\necho 4242\n' > "$tmp/idbin/id"
# the stubs of the root cases: each logs its call and fails
for s in gh find du rm; do
	printf '#!/bin/sh\necho "%s $*" >> "$STUB_LOG"\nexit 1\n' "$s" > "$tmp/stubs/$s"
done
chmod +x "$tmp/bin/gh" "$tmp/racebin/gh" "$tmp/idbin/id" "$tmp/stubs/"*

newcase() {
	d=$(mktemp -d "$tmp/case.XXXXXX") || return 1
	mkdir "$d/root" "$d/home" "$d/out"
	: > "$d/states"
	: > "$d/gh.log"
}
# mkstore <root> <ID>: <root>/<ID>/pins with frames, and siblings
mkstore() {
	mkdir -p "$1/$2/pins/world/soft/run-1" "$1/$2/sent" || return 1
	echo frame > "$1/$2/pins/world/soft/run-1/f0001.tga"
	echo notes > "$1/$2/notes.txt"
	echo png > "$1/$2/sent/a.png"
	find "$1/$2/pins" -exec touch -t 202001010000 {} +
}
# prune [args...]: the script under test on the case's folder; out, rc. The
# supervisor's bound is against a hang: rc is 124 then
prune_bound=120
prune() {
	rc=0
	sv_run --timeout "$prune_bound" --grace 5 -- env -u PINS_CARD_ROOT PATH="$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r \
		FAKE_STATES="$d/states" GH_LOG="$d/gh.log" /bin/bash "$PRUNE" "$@" > "$d/out/all" 2>&1 < /dev/null || rc=$?
}
# stubbed <home> [args...]: the same with the logging stubs first on PATH
stubbed() {
	_h=$1
	shift
	rc=0
	env -u PINS_CARD_ROOT PATH="$tmp/stubs:$PATH" HOME="$_h" PINS_PRUNE_REPO=o/r \
		STUB_LOG="$d/stub.log" /bin/bash "$PRUNE" "$@" > "$d/out/all" 2>&1 < /dev/null || rc=$?
}
# racer [args...]: the script under test with the racing gh, which runs
# $d/race.sh (R is the root, V the victim folder, both of the case)
racer() {
	rc=0
	env -u PINS_CARD_ROOT PATH="$tmp/racebin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r RACE="$d/race.sh" \
		R="$d/root" V="$d/victim" GH_LOG="$d/gh.log" /bin/bash "$PRUNE" "$@" > "$d/out/all" 2>&1 < /dev/null || rc=$?
}
has() { grep -qF -- "$1" "$d/out/all"; }
# lit <file> <old> <new>: <file> with the one line holding <old> changed
# (fails unless exactly one line holds it); the mutants below and the
# slashhome case use it
lit() {
	awk -v o="$2" -v n="$3" '
		{ p = index($0, o); if (p) { c++; $0 = substr($0, 1, p - 1) n substr($0, p + length(o)) } print }
		END { exit c != 1 }' "$1"
}
show() { tr '\n' '|' < "$d/out/all"; }

# ---- the prune ----------------------------------------------------------
c_closed() {
	newcase || return 1
	mkstore "$d/root" TASK1
	echo "TASK1 CLOSED" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] || { say "closed: status $rc: $(show)"; return 1; }
	[ ! -e "$d/root/TASK1/pins" ] || { say "closed: TASK1/pins is still there"; return 1; }
	[ -f "$d/root/TASK1/notes.txt" ] && [ -f "$d/root/TASK1/sent/a.png" ] ||
		{ say "closed: a sibling of TASK1/pins was deleted"; return 1; }
	has "deleted: TASK1/pins (" || { say "closed: no deleted line: $(show)"; return 1; }
}
c_open() {
	newcase || return 1
	mkstore "$d/root" TASK2
	echo "TASK2 OPEN" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] || { say "open: status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK2/pins/world/soft/run-1/f0001.tga" ] || { say "open: an OPEN card's pins were deleted"; return 1; }
	has "kept: TASK2/pins (" && has "the card is OPEN" || { say "open: no kept line: $(show)"; return 1; }
}
c_ghfail() {
	newcase || return 1
	mkstore "$d/root" TASK3
	echo "TASK3 FAIL" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "ghfail: a gh failure gave status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK3/pins/world/soft/run-1/f0001.tga" ] || { say "ghfail: deleted on a gh failure"; return 1; }
	has "gh could not read" || { say "ghfail: no gh line: $(show)"; return 1; }
	newcase || return 1
	mkstore "$d/root" TASK4
	echo "TASK4 ODD" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "ghfail: an unreadable state gave status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK4/pins/world/soft/run-1/f0001.tga" ] || { say "ghfail: deleted on an unreadable state"; return 1; }
	has "neither OPEN nor CLOSED" || { say "ghfail: no state line: $(show)"; return 1; }
}
c_pinslink() {
	newcase || return 1
	mkstore "$d" outside
	mkdir "$d/root/TASK5"
	ln -s "$d/outside/pins" "$d/root/TASK5/pins"
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "pinslink: status $rc: $(show)"; return 1; }
	[ -L "$d/root/TASK5/pins" ] && [ -f "$d/outside/pins/world/soft/run-1/f0001.tga" ] ||
		{ say "pinslink: the link or its target was deleted"; return 1; }
	has "kept: TASK5/pins (link): refused: a symbolic link" || { say "pinslink: not refused as a link: $(show)"; return 1; }
}
c_innerlink() {
	newcase || return 1
	mkstore "$d/root" TASK6
	echo target > "$d/target"
	ln -s "$d/target" "$d/root/TASK6/pins/world/soft/link.tga"
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "innerlink: status $rc: $(show)"; return 1; }
	[ -L "$d/root/TASK6/pins/world/soft/link.tga" ] && [ -f "$d/root/TASK6/pins/world/soft/run-1/f0001.tga" ] &&
		[ -f "$d/target" ] || { say "innerlink: a store holding a link was deleted"; return 1; }
	has "refused: it holds a symbolic link" || { say "innerlink: not refused: $(show)"; return 1; }
}
c_cardlink() {
	newcase || return 1
	mkstore "$d" outside
	ln -s "$d/outside" "$d/root/TASK7"
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "cardlink: status $rc: $(show)"; return 1; }
	[ -f "$d/outside/pins/world/soft/run-1/f0001.tga" ] || { say "cardlink: the pins outside the root were deleted"; return 1; }
	has "refused: it resolves outside" || { say "cardlink: not refused: $(show)"; return 1; }
}
c_storegit() {
	newcase || return 1
	mkstore "$d/root" TASK8
	git init -q "$d/root/TASK8" && git -C "$d/root/TASK8" config maintenance.auto false || { say "storegit: git init failed"; return 1; }
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "storegit: status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK8/pins/world/soft/run-1/f0001.tga" ] || { say "storegit: a store in a work tree was deleted"; return 1; }
	has "refused: inside a git work tree" || { say "storegit: not refused: $(show)"; return 1; }
}
c_rootgit() {
	newcase || return 1
	git init -q "$d/repo" && git -C "$d/repo" config maintenance.auto false || { say "rootgit: git init failed"; return 1; }
	mkstore "$d/repo/cards" TASK9
	prune --apply "$d/repo/cards"
	[ "$rc" -eq 2 ] || { say "rootgit: status $rc: $(show)"; return 1; }
	[ -f "$d/repo/cards/TASK9/pins/world/soft/run-1/f0001.tga" ] || { say "rootgit: deleted inside a work tree"; return 1; }
	[ ! -s "$d/gh.log" ] || { say "rootgit: gh was called"; return 1; }
	has "is inside a git work tree" || { say "rootgit: not refused: $(show)"; return 1; }
}
c_slash() {
	newcase || return 1
	stubbed "$d/home" --apply /
	[ "$rc" -eq 2 ] || { say "slash: status $rc: $(show)"; return 1; }
	[ ! -e "$d/stub.log" ] || { say "slash: called before the refusal: $(tr '\n' '|' < "$d/stub.log")"; return 1; }
	has "the root is /;" || { say "slash: not refused as /: $(show)"; return 1; }
}
c_home() {
	newcase || return 1
	mkstore "$d/home" TASK10
	stubbed "$d/home" --apply "$d/home"
	[ "$rc" -eq 2 ] || { say "home: status $rc: $(show)"; return 1; }
	[ ! -e "$d/stub.log" ] || { say "home: called before the refusal: $(tr '\n' '|' < "$d/stub.log")"; return 1; }
	has 'the root is $HOME;' || { say "home: not refused as \$HOME: $(show)"; return 1; }
	# and with the real tools: the store stays
	echo "TASK10 CLOSED" > "$d/states"
	rc=0
	env -u PINS_CARD_ROOT PATH="$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r FAKE_STATES="$d/states" \
		GH_LOG="$d/gh.log" /bin/bash "$PRUNE" --apply "$d/home" > /dev/null 2>&1 < /dev/null || rc=$?
	[ "$rc" -eq 2 ] && [ -f "$d/home/TASK10/pins/world/soft/run-1/f0001.tga" ] ||
		{ say "home: status $rc, or the store in \$HOME went"; return 1; }
}
c_homeup() {
	newcase || return 1
	mkdir -p "$d/root/users/me"
	stubbed "$d/root/users/me" --apply "$d/root"
	[ "$rc" -eq 2 ] || { say "homeup: status $rc: $(show)"; return 1; }
	[ ! -e "$d/stub.log" ] || { say "homeup: called before the refusal"; return 1; }
	has 'the root holds $HOME;' || { say "homeup: not refused: $(show)"; return 1; }
}
c_dry() {
	newcase || return 1
	mkstore "$d/root" TASK11
	prune "$d/root"
	[ "$rc" -eq 0 ] || { say "dry: status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK11/pins/world/soft/run-1/f0001.tga" ] || { say "dry: a dry run deleted"; return 1; }
	has "would delete: TASK11/pins (" || { say "dry: no would-delete line: $(show)"; return 1; }
}
c_noncard() {
	newcase || return 1
	for n in foo task1 TASK 1TASK TASK1x; do mkstore "$d/root" "$n"; done
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] || { say "noncard: status $rc: $(show)"; return 1; }
	for n in foo task1 TASK 1TASK TASK1x; do
		[ -f "$d/root/$n/pins/world/soft/run-1/f0001.tga" ] || { say "noncard: $n/pins was deleted"; return 1; }
	done
	[ ! -s "$d/gh.log" ] || { say "noncard: gh was asked: $(tr '\n' '|' < "$d/gh.log")"; return 1; }
}
c_envroot() {
	newcase || return 1
	mkstore "$d/root" TASK12
	rc=0
	env PINS_CARD_ROOT="$d/root" PATH="$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r FAKE_STATES="$d/states" \
		GH_LOG="$d/gh.log" /bin/bash "$PRUNE" --apply > "$d/out/all" 2>&1 < /dev/null || rc=$?
	[ "$rc" -eq 0 ] && [ ! -e "$d/root/TASK12/pins" ] || { say "envroot: status $rc: $(show)"; return 1; }
	prune --apply
	[ "$rc" -eq 2 ] && has "no root" || { say "envroot: no root gave status $rc: $(show)"; return 1; }
	mkstore "$d/root" TASK12
	rc=0
	env PINS_CARD_ROOT="$d/root" PATH="$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r FAKE_STATES="$d/states" \
		GH_LOG="$d/gh.log" /bin/bash "$PRUNE" --apply "" > "$d/out/all" 2>&1 < /dev/null || rc=$?
	[ "$rc" -eq 2 ] && has "the ROOT argument is empty" && [ -d "$d/root/TASK12/pins" ] ||
		{ say "envroot: an empty ROOT gave status $rc, or the PINS_CARD_ROOT store went: $(show)"; return 1; }
}
c_slashhome() {
	newcase || return 1
	_keep=$PRUNE
	ln -s "$top/scripts/bench" "$d/bench"
	lit "$PRUNE" '[ "$rroot" != / ] || refuse_root' 'true || refuse_root' > "$d/noslash.sh" ||
		{ say "slashhome: the / guard is not one line"; return 1; }
	PRUNE=$d/noslash.sh
	stubbed "$d/home" --apply /
	PRUNE=$_keep
	[ "$rc" -eq 2 ] || { say "slashhome: status $rc: $(show)"; return 1; }
	[ ! -e "$d/stub.log" ] || { say "slashhome: called before the refusal: $(tr '\n' '|' < "$d/stub.log")"; return 1; }
	has 'the root holds $HOME;' || { say "slashhome: / not refused as holding \$HOME: $(show)"; return 1; }
}
c_perm() {
	newcase || return 1
	mkstore "$d/root" TASK15
	chmod 777 "$d/root"
	prune --apply "$d/root"
	chmod 755 "$d/root"
	[ "$rc" -eq 2 ] && has "is not owned by you, or is group- or other-writable" ||
		{ say "perm: an other-writable root gave status $rc: $(show)"; return 1; }
	[ ! -s "$d/gh.log" ] && [ -f "$d/root/TASK15/pins/world/soft/run-1/f0001.tga" ] ||
		{ say "perm: an other-writable root was used"; return 1; }
	rc=0
	env -u PINS_CARD_ROOT PATH="$tmp/idbin:$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r FAKE_STATES="$d/states" \
		GH_LOG="$d/gh.log" /bin/bash "$PRUNE" --apply "$d/root" > "$d/out/all" 2>&1 < /dev/null || rc=$?
	[ "$rc" -eq 2 ] && has "is not owned by you" && [ ! -s "$d/gh.log" ] ||
		{ say "perm: a root another uid owns gave status $rc: $(show)"; return 1; }
	chmod 775 "$d/root/TASK15"
	prune --apply "$d/root"
	chmod 755 "$d/root/TASK15"
	[ "$rc" -eq 1 ] && has "refused: TASK15 is not owned by you" && [ ! -s "$d/gh.log" ] ||
		{ say "perm: a group-writable card folder gave status $rc: $(show)"; return 1; }
	chmod 757 "$d/root/TASK15/pins"
	prune --apply "$d/root"
	chmod 755 "$d/root/TASK15/pins"
	[ "$rc" -eq 1 ] && has "refused: pins is not owned by you" && [ ! -s "$d/gh.log" ] ||
		{ say "perm: an other-writable pins gave status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK15/pins/world/soft/run-1/f0001.tga" ] || { say "perm: the store went"; return 1; }
}
# race1 <name> <race-script> <expected line>: one swap during the gh call;
# the victim's file and the store's frame (where race.sh left it) stay
race1() {
	newcase || return 1
	mkstore "$d/root" TASK16
	mkdir -p "$d/victim/pins"
	echo keep > "$d/victim/pins/precious.txt"
	printf '%s\n' "$2" > "$d/race.sh"
	racer --apply "$d/root"
	[ "$rc" -eq 1 ] && has "kept: TASK16/pins" && has "$3" ||
		{ say "race $1: status $rc: $(show)"; return 1; }
	[ -f "$d/victim/pins/precious.txt" ] || { say "race $1: the victim's file was deleted"; return 1; }
	[ -s "$d/gh.log" ] || { say "race $1: gh was not called"; return 1; }
}
c_race() {
	race1 cardlink 'mv "$R/TASK16" "$R/TASK16.orig" && ln -s "$V" "$R/TASK16"' \
		"refused after the gh call: TASK16 moved or is a symbolic link now" || return 1
	[ -f "$d/root/TASK16.orig/pins/world/soft/run-1/f0001.tga" ] || { say "race cardlink: the moved store went"; return 1; }
	race1 cardmode 'mv "$R/TASK16" "$R/TASK16.orig" && mkdir -p "$R/TASK16/pins" && echo x > "$R/TASK16/pins/f" && chmod 777 "$R/TASK16"' \
		"refused after the gh call: TASK16 is not owned by you" || return 1
	[ -f "$d/root/TASK16/pins/f" ] || { say "race cardmode: the swapped-in pins went"; return 1; }
	race1 pinslink 'mv "$R/TASK16/pins" "$R/TASK16/pins.orig" && ln -s "$V/pins" "$R/TASK16/pins"' \
		"refused after the gh call: pins is no longer a real directory" || return 1
	[ -L "$d/root/TASK16/pins" ] || { say "race pinslink: the link went"; return 1; }
	race1 pinsmode 'mv "$R/TASK16/pins" "$R/TASK16/pins.orig" && mkdir "$R/TASK16/pins" && echo x > "$R/TASK16/pins/f" && chmod 777 "$R/TASK16/pins"' \
		"refused after the gh call: pins is not owned by you" || return 1
	[ -f "$d/root/TASK16/pins/f" ] || { say "race pinsmode: the swapped-in pins went"; return 1; }
	race1 innerlink 'ln -s "$V/pins/precious.txt" "$R/TASK16/pins/l"' \
		"refused after the gh call: it holds a symbolic link" || return 1
	[ -f "$d/root/TASK16/pins/world/soft/run-1/f0001.tga" ] || { say "race innerlink: the store went"; return 1; }
}
# keeps <ID> <status> <reason>: the store of <ID> is there, with that status
# and reason
keeps() {
	[ "$rc" -eq "$2" ] || { say "$1: status $rc, not $2: $(show)"; return 1; }
	[ -f "$d/root/$1/pins/world/soft/run-1/f0001.tga" ] || { say "$1: its store was deleted: $(show)"; return 1; }
	grep -F -- "kept: $1/pins (" "$d/out/all" | grep -qF -- "$3" || { say "$1: not kept for '$3': $(show)"; return 1; }
}
# kcase <status> <reason> <issue line>...: each card's store is kept so
kcase() {
	_kr=$1 _kw=$2
	shift 2
	for _kl in "$@"; do
		newcase || return 1
		mkstore "$d/root" TASK20
		printf '%b\n' "$_kl" > "$d/states"
		prune --apply "$d/root"
		keeps TASK20 "$_kr" "$_kw" || return 1
	done
}
# ago <date -v adjustment>: that time, as gh prints one
ago() { date -u -v"$1" +%Y-%m-%dT%H:%M:%SZ; }
c_none() { kcase 0 "no issue is labelled id:TASK20" "TASK20 NONE"; }
c_multi() { kcase 0 "2 issues are labelled id:TASK20" "TASK20 OPEN\nTASK20 CLOSED"; }
c_reason() {
	kcase 0 "closed as NOT_PLANNED, not as COMPLETED" "TASK20 CLOSED NOT_PLANNED" &&
		kcase 0 "closed as DUPLICATE, not as COMPLETED" "TASK20 CLOSED DUPLICATE" &&
		kcase 0 "not as COMPLETED" "TASK20 CLOSED -"
}
c_recent() {
	kcase 0 "minutes ago, or in the future" "TASK20 CLOSED COMPLETED $(ago -0M)" \
		"TASK20 CLOSED COMPLETED $(ago -28M)" "TASK20 CLOSED COMPLETED $(ago +1d)" || return 1
	echo "TASK20 CLOSED COMPLETED $(ago -32M)" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] && [ ! -e "$d/root/TASK20/pins" ] ||
		{ say "recent: a card closed 32 minutes ago: status $rc: $(show)"; return 1; }
}
c_badtime() {
	kcase 1 "no readable closing time" "TASK20 CLOSED COMPLETED -" "TASK20 CLOSED COMPLETED 1970" \
		"TASK20 CLOSED COMPLETED 0001-01-01T00:00:00Z"
}
# lockcase <ID> <command...>: the store of <ID> is kept while that
# command holds the lock for the job given to it, and goes once it ended.
# The job says in a fifo that it runs, with its hold's token, and ends when
# the other fifo is written
lockcase() {
	_lc=$1
	shift
	newcase || return 1
	mkstore "$d/root" "$_lc"
	mkfifo "$d/up" "$d/down"
	{
		"$@" /bin/sh -c ': > "$1.held"; echo "${BENCH_LOCK_TOKEN:-unset}" > "$1"; read -r _ < "$2"' sh "$d/up" "$d/down" ||
			{ [ -e "$d/up.held" ] || echo none > "$d/up"; exit 1; }
	} > "$d/out/lock" 2>&1 &
	_lp=$!
	read -r _tok < "$d/up"
	[ "$_tok" != none ] || { say "$_lc: no lock for the job: $(cat "$d/out/lock")"; return 1; }
	# the job ends only after the prune, so a prune that waits for the lock
	# never ends by itself. Stopped at the bound, it leaves its ticket in the
	# lock's queue, which tells a wait from any other hang
	rc=0
	(
		if [ "$_tok" != unset ]; then BENCH_LOCK_TOKEN=$_tok; export BENCH_LOCK_TOKEN; fi
		prune --apply "$d/root"
		exit "$rc"
	) || rc=$?
	_lr=0
	if [ "$rc" -ne 124 ]; then
		keeps "$_lc" 0 "the host lock is held" || _lr=1
	elif ls "$BENCH_STATE/grant/"q.[0-9]* > /dev/null 2>&1; then
		say "$_lc: the prune waited for the lock"
		_lr=1
	else
		say "$_lc: the prune did not end within $prune_bound s, and not in the lock's queue: $(show)"
		_lr=1
	fi
	echo end > "$d/down"
	wait "$_lp" || { say "$_lc: the job that held the lock failed: $(cat "$d/out/lock")"; return 1; }
	[ "$_lr" -eq 0 ] || return 1
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] && [ ! -e "$d/root/$_lc/pins" ] || { say "$_lc: kept after the job ended: status $rc: $(show)"; return 1; }
}
c_locked() {
	lockcase TASK21 sh "$top/scripts/bench/bench.sh" lock run pins-record -- || return 1
	# the grant itself, as lock run would also leave the older tree's lock
	# directory, which any ask conflicts with
	lockcase TASK23 "$GRANT" --dir "$BENCH_STATE/grant" --needs display --wait 0 --
}
c_written() {
	newcase || return 1
	mkstore "$d/root" TASK22
	echo frame > "$d/root/TASK22/pins/world/soft/run-1/f0002.tga"
	touch -t 202001010000 "$d/root/TASK22/pins/world/soft/run-1"
	prune --apply "$d/root"
	keeps TASK22 0 "something in it was written in the last 30 minutes" || return 1
	# find(1) says -mmin rounds an age up to a minute, which would let this one
	# go; macOS's find does not
	touch -t "$(date -v-1750S +%Y%m%d%H%M.%S)" "$d/root/TASK22/pins/world/soft/run-1/f0002.tga"
	prune --apply "$d/root"
	keeps TASK22 0 "something in it was written in the last 30 minutes"
}
c_timeout() {
	_tt=$(sed -n 's/^ *timeout-minutes: *\([0-9][0-9]*\) *$/\1/p' "$WORKFLOW" | sort -n)
	_ta=$(sed -n 's/^accept_min=\([0-9][0-9]*\)$/\1/p' "$PRUNE")
	[ "$(echo "$_tt" | grep -c .)" -eq "$(grep -c '^ *runs-on:' "$WORKFLOW")" ] && [ -n "$_tt" ] && [ -n "$_ta" ] ||
		{ say "timeout: a job of card-acceptance.yml has no timeout-minutes, or the prune no accept_min"; return 1; }
	_tt=$(echo "$_tt" | tail -n 1)
	[ "$_tt" -le "$_ta" ] ||
		{ say "timeout: card-acceptance.yml may reopen a card for $_tt minutes, and accept_min is $_ta"; return 1; }
}

# ---- the hook -----------------------------------------------------------
# hookcase [stub-body]: a checkout, $d/tree, with the hook under test, the
# real scripts/lib and a stub prune, on main at origin/main of $d/origin
hookcase() {
	newcase || return 1
	mkdir -p "$d/tree/.claude/hooks" "$d/tree/scripts/bench"
	cp "$HOOK" "$d/tree/.claude/hooks/pins-prune-after-merge.sh"
	cp -R "$top/scripts/lib" "$d/tree/scripts/lib"
	echo bench > "$d/tree/scripts/bench/bench.sh"
	printf '#!/bin/bash\necho "ran $* root=${PINS_CARD_ROOT-unset}" >> "%s/ran"\n%s\n' "$d" \
		"${1:-exit 0}" > "$d/tree/scripts/pins-prune.sh"
	{
		git init -q "$d/tree" && g config maintenance.auto false && g symbolic-ref HEAD refs/heads/main && g add . && g commit -q -m one &&
			git clone -q --bare -c maintenance.auto=false "$d/tree" "$d/origin" && g remote add origin "$d/origin" && g fetch -q origin
	} > "$d/out/git" 2>&1 || { say "hookcase: git failed: $(cat "$d/out/git")"; return 1; }
}
# g [args...]: git in that checkout
g() { git -C "$d/tree" -c user.name=t -c user.email=t@example.invalid -c commit.gpgsign=false "$@"; }
# json <command> [response-json] [event] [tool]: the hook input; a
# response of none leaves tool_response out
okresp='{"stdout": "", "stderr": "", "interrupted": false}'
json() {
	python3 -I -c '
import json, sys
r = sys.argv[2]
d = {"session_id": "s", "hook_event_name": sys.argv[3], "tool_name": sys.argv[4],
     "tool_input": {"command": sys.argv[1], "description": "x"}}
if r != "none":
    d["tool_response"] = json.loads(r)
print(json.dumps(d))' "$1" "${2:-$okresp}" "${3:-PostToolUse}" "${4:-Bash}"
}
# hook <input> [env...]: run the hook; rc, $d/out/o and $d/out/e
hook() {
	_in=$1
	shift
	rc=0
	printf '%s' "$_in" | env -u PINS_CARD_ROOT "$@" /bin/bash "${tree:-$d/tree}/.claude/hooks/pins-prune-after-merge.sh" > "$d/out/o" 2> "$d/out/e" || rc=$?
}
lines() { wc -l < "$1" | tr -d ' '; }

c_hrun() {
	hookcase || return 1
	for _hc in 'cd /x && gh pr merge 12 --squash -R o/r' '/usr/local/bin/gh pr merge 12 --squash' \
		'gh pr -R o/r merge 12' '"$CLAUDE_PLUGIN_ROOT"/scripts/merge-queue.sh process-one'; do
		rm -f "$d/ran"
		hook "$(json "$_hc")" PINS_CARD_ROOT="$d/root"
		[ "$rc" -eq 0 ] || { say "hrun: '$_hc': status $rc"; return 1; }
		grep -qxF "ran --apply root=$d/root" "$d/ran" 2> /dev/null ||
			{ say "hrun: '$_hc' did not run the prune with --apply: $(cat "$d/out/e")"; return 1; }
		[ ! -s "$d/out/e" ] || { say "hrun: '$_hc': stderr: $(cat "$d/out/e")"; return 1; }
	done
}
c_hunset() {
	hookcase || return 1
	for r in unset empty; do
		case $r in
		unset) hook "$(json 'gh pr merge 12')" ;;
		empty) hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT= ;;
		esac
		[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] && [ ! -s "$d/out/o" ] && [ ! -s "$d/out/e" ] ||
			{ say "hunset: root $r: status $rc, a run or output"; return 1; }
	done
}
c_hfail() {
	hookcase 'exit 1' || return 1
	hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT="$d/root"
	[ "$rc" -eq 0 ] || { say "hfail: a failing prune gave the hook status $rc"; return 1; }
	[ -e "$d/ran" ] || { say "hfail: the prune did not run"; return 1; }
	[ "$(lines "$d/out/e")" -eq 1 ] || { say "hfail: stderr is not one line: $(tr '\n' '|' < "$d/out/e")"; return 1; }
	hookcase || return 1
	hook 'not json, but merge' PINS_CARD_ROOT="$d/root"
	[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] && [ "$(lines "$d/out/e")" -eq 1 ] ||
		{ say "hfail: unreadable input gave status $rc, a run, or not one line"; return 1; }
}
c_hslow() {
	# the bound grows until the stub's gh had the time to start
	_gl=
	for _hb in 1 4 10; do # retry-loop: the stub's gh may not have started inside the bound
		_keep=$HOOK
		sed "s/^bound=75\$/bound=$_hb/" "$HOOK" > "$tmp/hslow.sh"
		grep -qx "bound=$_hb" "$tmp/hslow.sh" || { say "hslow: the hook has no bound=75 line"; return 1; }
		HOOK=$tmp/hslow.sh
		hookcase '_s=$(gh issue list < /dev/null 2> /dev/null)' || { HOOK=$_keep; return 1; }
		HOOK=$_keep
		mkdir "$d/bin"
		# gh holds the fifo open while it runs, and writes its start and its
		# own end there. Opened to read first, so that no open waits
		mkfifo "$d/life"
		exec 5<> "$d/life" 6< "$d/life" 5>&-
		printf '#!/bin/sh\nexec 5> "%s/life"\necho start >&5\nsleep 15 && echo end >&5\n' "$d" > "$d/bin/gh"
		chmod +x "$d/bin/gh"
		hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT="$d/root" PATH="$d/bin:$PATH"
		# up to the end of file: no gh, and no sleep of its, is left then
		_gl=$(tr '\n' ' ' <&6)
		exec 6<&-
		[ -z "$_gl" ] || break
	done
	[ -n "$_gl" ] || { say "hslow: the prune started no gh: $(cat "$d/out/e")"; return 1; }
	[ "$_gl" = "start " ] || { say "hslow: the prune's gh was not stopped: it ran to its own end"; return 1; }
	[ "$rc" -eq 0 ] || { say "hslow: status $rc"; return 1; }
	[ "$(lines "$d/out/e")" -eq 1 ] && grep -q 'did not finish' "$d/out/e" ||
		{ say "hslow: no bound line: $(tr '\n' '|' < "$d/out/e")"; return 1; }
}
# refuses <what> <reason>: the hook runs no prune, says why in one line of
# stderr and exits 0
refuses() {
	rm -f "$d/ran"
	hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT="$d/root"
	[ ! -e "$d/ran" ] || { say "$1: the prune ran"; return 1; }
	[ "$rc" -eq 0 ] && [ "$(lines "$d/out/e")" -eq 1 ] && grep -qF -- "$2" "$d/out/e" ||
		{ say "$1: status $rc, not refused for '$2': $(tr '\n' '|' < "$d/out/e")"; return 1; }
}
c_hlinked() {
	hookcase || return 1
	g worktree add -q --detach "$d/lane" origin/main > /dev/null 2>&1 || { say "hlinked: git worktree failed"; return 1; }
	tree=$d/lane
	_hl=0
	refuses hlinked "this is not the main checkout" || _hl=1
	tree=
	return "$_hl"
}
c_hstale() {
	hookcase || return 1
	_no="is not origin/main's"
	echo '# edited' >> "$d/tree/scripts/pins-prune.sh"
	refuses "hstale dirty" "$_no" || return 1
	g commit -q -a -m local || return 1
	refuses "hstale local commit" "$_no" || return 1
	# main moves on to another prune; this checkout has not heard of it
	g push -q origin HEAD:main 2> /dev/null && g reset -q --hard HEAD~1 && g update-ref refs/remotes/origin/main HEAD ||
		{ say "hstale: git failed"; return 1; }
	refuses "hstale unfetched" "$_no" || return 1
	g reset -q --hard origin/main || return 1
	hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT="$d/root"
	[ -e "$d/ran" ] || { say "hstale: no run once current: $(cat "$d/out/e")"; return 1; }
	echo '# edited' >> "$d/tree/scripts/lib/supervise.sh"
	refuses "hstale lib" "$_no" || return 1
	g reset -q --hard origin/main || return 1
	echo '# edited' >> "$d/tree/scripts/bench/bench.sh"
	refuses "hstale bench" "$_no" || return 1
	g reset -q --hard origin/main || return 1
	echo '# edited' >> "$d/tree/.claude/hooks/pins-prune-after-merge.sh"
	refuses "hstale hook" "$_no" || return 1
	g reset -q --hard origin/main && mv "$d/origin" "$d/gone" || return 1
	refuses "hstale no origin" "git fetch origin main failed"
}
c_hearly() {
	hookcase || return 1
	printf ': > "%s/sourced"\n' "$d" >> "$d/tree/scripts/lib/supervise.sh"
	refuses hearly "is not origin/main's" || return 1
	[ ! -e "$d/sourced" ] || { say "hearly: supervise.sh was sourced before it was compared"; return 1; }
	json 'gh pr merge 12' > "$d/in"
	PINS_CARD_ROOT=$d/root /bin/bash -c 'git() { return 0; }; export -f git; exec /bin/bash "$1"' sh \
		"$d/tree/.claude/hooks/pins-prune-after-merge.sh" < "$d/in" > "$d/out/o" 2> "$d/out/e"
	[ ! -e "$d/sourced" ] && [ ! -e "$d/ran" ] || { say "hearly: a git function answered for git"; return 1; }
}
c_hother() {
	hookcase || return 1
	for _hc in 'gh pr view 12' 'git merge topic' 'gh pr mergeable 12' 'echo ghpr merge' \
		'"$P"/scripts/merge-queue.sh add 12' 'merge-queue.sh process-one-x'; do
		hook "$(json "$_hc")" PINS_CARD_ROOT="$d/root"
		[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] || { say "hother: '$_hc' ran the prune (status $rc)"; return 1; }
	done
	hook "$(json 'gh pr merge 12' '{}' PostToolUse Read)" PINS_CARD_ROOT="$d/root"
	[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] || { say "hother: a Read call ran the prune"; return 1; }
}
c_hfailed() {
	hookcase || return 1
	for r in '{"interrupted": true}' '{"is_error": true}' '{"success": false}' '{"exit_code": 1}' none; do
		hook "$(json 'gh pr merge 12' "$r")" PINS_CARD_ROOT="$d/root"
		[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] || { say "hfailed: response $r ran the prune (status $rc)"; return 1; }
	done
	hook "$(json 'gh pr merge 12' '{}' PostToolUseFailure)" PINS_CARD_ROOT="$d/root"
	[ "$rc" -eq 0 ] && [ ! -e "$d/ran" ] || { say "hfailed: a PostToolUseFailure event ran the prune"; return 1; }
}

cases='closed open ghfail pinslink innerlink cardlink storegit rootgit slash home homeup dry noncard envroot slashhome perm race none multi reason recent badtime locked written timeout hrun hunset hfail hslow hlinked hstale hearly hother hfailed'
tree=
for _case in $cases; do
	if "c_$_case"; then echo "  ok   $_case"; else echo "  FAIL $_case"; fail=1; fi
done

# mutants (lit is defined above, with the helpers)
mutants=0
mkdir "$tmp/mut"
# a mutant copy runs the bench core beside itself, as the script does, and
# that one runs scripts/lib
mkdir "$tmp/mut/scripts" && cp -R "$top/scripts/bench" "$top/scripts/lib" "$tmp/mut/scripts/" || exit 1
# mutant <name> <case> <var> <file> <old> <new>: the case, run with <var>
# naming the mutated copy of <file>, must fail
mutant() {
	_mf=$tmp/mut/scripts/$1.sh
	lit "$4" "$5" "$6" > "$_mf" || { echo "$me: mutant $1 does not apply"; fail=1; return 0; }
	if (eval "$3=\$_mf"; "c_$2") > "$tmp/mout" 2>&1; then
		echo "$me: mutant $1 was not caught by case $2"
		fail=1
	else
		mutants=$((mutants + 1))
		echo "  caught $1 ($2): $(head -n 1 "$tmp/mout" | sed "s/^$me: //")"
	fi
}
mutant rm-card-folder closed PRUNE "$PRUNE" 'rm -rf -- ./pins || exit 8' 'rm -rf -- "$rroot/$1" || exit 8'
mutant open-deleted open PRUNE "$PRUNE" 'if [ "$st" != CLOSED ]; then' 'if [ "$st" = OPEN ] && as=COMPLETED at=2020-01-01T00:00:00Z && false; then'
mutant gh-fail-ignored ghfail PRUNE "$PRUNE" '| join(" ")'"'"' < /dev/null 2> /dev/null) || {' '| join(" ")'"'"' < /dev/null 2> /dev/null) || true || {'
mutant state-unchecked ghfail PRUNE "$PRUNE" 'case $_st in OPEN | CLOSED) ;; *) _bad=1 ;; esac' 'case $_st in *) _st=CLOSED ;; esac'
mutant pins-link-followed pinslink PRUNE "$PRUNE" 'if [ -L "$store" ]; then' 'if false; then'
mutant inner-link-ignored innerlink PRUNE "$PRUNE" 'if [ -n "$links" ]; then' 'if false; then'
mutant resolve-skipped cardlink PRUNE "$PRUNE" 'if [ "$real" != "$store" ]; then' 'if false; then'
mutant store-git-skipped storegit PRUNE "$PRUNE" 'if in_work_tree "$store"; then' 'if false; then'
mutant root-git-skipped rootgit PRUNE "$PRUNE" 'if in_work_tree "$rroot"; then' 'if false; then'
mutant slash-allowed slash PRUNE "$PRUNE" '[ "$rroot" != / ] || refuse_root' 'true || refuse_root'
mutant home-allowed home PRUNE "$PRUNE" 'if [ "$rroot" = "$rhome" ] || [ "$root" = "$HOME" ]; then' 'if false; then'
mutant holds-home-allowed homeup PRUNE "$PRUNE" 'case "${rhome%/}/" in "${rroot%/}/"*) refuse_root' 'case "${rhome%/}/" in "${rroot%/}/"*) : '
mutant dry-deletes dry PRUNE "$PRUNE" '	if [ "$apply" = 1 ]; then' '	if true; then'
mutant any-name noncard PRUNE "$PRUNE" '[[ $id =~ $idre ]] || continue' 'true || continue'
mutant empty-root-fallback envroot PRUNE "$PRUNE" "'') echo \"\$me: the ROOT argument is empty\" >&2; usage ;;" "'') ;;"
mutant slash-home-uncovered slashhome PRUNE "$PRUNE" 'case "${rhome%/}/" in "${rroot%/}/"*)' 'case "$rhome/" in "$rroot/"*)'
mutant root-mode-ignored perm PRUNE "$PRUNE" 'owned_safe "$rroot" || refuse_root' 'true || refuse_root'
mutant owner-unchecked perm PRUNE "$PRUNE" '-maxdepth 0 -user "$uid" !' '-maxdepth 0 !'
mutant card-mode-ignored perm PRUNE "$PRUNE" 'if ! owned_safe "$rroot/$id"; then' 'if false; then'
mutant store-mode-ignored perm PRUNE "$PRUNE" 'if ! owned_safe "$store"; then' 'if false; then'
mutant late-path-unchecked race PRUNE "$PRUNE" '[ "$(/bin/pwd -P)" = "$rroot/$1" ] || exit 3' 'true || exit 3'
mutant late-card-mode-unchecked race PRUNE "$PRUNE" 'owned_safe . || exit 4' 'true || exit 4'
mutant late-pins-link-unchecked race PRUNE "$PRUNE" '[ -d ./pins ] && [ ! -L ./pins ] || exit 5' 'true || exit 5'
mutant late-pins-mode-unchecked race PRUNE "$PRUNE" 'owned_safe ./pins || exit 6' 'true || exit 6'
mutant late-inner-link-unchecked race PRUNE "$PRUNE" '[ -z "$_ln" ] || exit 7' 'true || exit 7'
mutant none-ignored none PRUNE "$PRUNE" 'if [ "$_n" -eq 0 ]; then' 'if false; then'
mutant multi-ignored multi PRUNE "$PRUNE" 'if [ "$_n" -gt 1 ]; then' 'if false; then'
mutant reason-ignored reason PRUNE "$PRUNE" 'if [ "$as" != COMPLETED ]; then' 'if false; then'
mutant recent-deleted recent PRUNE "$PRUNE" 'if ! [[ $at < $cutoff ]]; then' 'if false; then'
mutant margin-dropped recent PRUNE "$PRUNE" 'min_age=$((accept_min + 25))' 'min_age=$accept_min'
mutant time-unchecked badtime PRUNE "$PRUNE" 'if ! [[ $at =~ $timere ]]; then' 'if false; then'
mutant lock-not-taken locked PRUNE "$PRUNE" 'BENCH_LOCK_WAIT=0 sh "$_bench/bench.sh" lock run --needs exclusive pins-prune -- ' ''
mutant lock-token-kept locked PRUNE "$PRUNE" 'BENCH_LOCK_TOKEN BENCH_LOCK_CPU' 'BENCH_LOCK_CPU'
prune_bound=15 # the wait for the lock has no other end
mutant lock-waited locked PRUNE "$PRUNE" 'BENCH_LOCK_WAIT=0 sh' 'sh'
prune_bound=120
mutant needs-dropped locked PRUNE "$PRUNE" 'lock run --needs exclusive pins-prune' 'lock run pins-prune'
mutant write-ignored written PRUNE "$PRUNE" '[ -z "$_new" ] || exit 9' 'true || exit 9'
mutant accept-min-low timeout PRUNE "$PRUNE" 'accept_min=5' 'accept_min=4'
mutant timeout-grown timeout WORKFLOW "$WORKFLOW" 'timeout-minutes: 5' 'timeout-minutes: 6'
mutant timeout-gone timeout WORKFLOW "$WORKFLOW" 'timeout-minutes: 5' ''
mutant hook-never-runs hrun HOOK "$HOOK" 'merge) ;;' 'merge) exit 0 ;;'
mutant gh-path-missed hrun HOOK "$HOOK" '" + path + r"gh' '" + r"gh'
mutant gh-flags-missed hrun HOOK "$HOOK" '" + flags + r"merge(' '" + r"merge('
mutant queue-missed hrun HOOK "$HOOK" 'or re.search(queue, cmd)' 'or False'
mutant hook-ignores-root hunset HOOK "$HOOK" '[ -n "${PINS_CARD_ROOT:-}" ] || exit 0' 'true || exit 0'
mutant hook-passes-status hfail HOOK "$HOOK" '*) say "the prune exited $rc;' '*) exit "$rc"; say "'
mutant hook-unbounded hslow HOOK "$HOOK" 'sv_run --timeout "$bound" --grace 10 --' 'sv_run --grace 10 --'
mutant hook-leaves-gh hslow HOOK "$HOOK" 'sv_run --timeout "$bound" --grace 10 --' "perl -e 'alarm shift; exec @ARGV or exit 127' \"\$bound\""
mutant linked-allowed hlinked HOOK "$HOOK" '[ -d .git ] || say' 'true || say'
mutant content-unchecked hstale HOOK "$HOOK" 'command git --no-optional-locks diff --quiet' 'true'
mutant prune-unchecked hstale HOOK "$HOOK" 'after-merge.sh scripts/pins-prune.sh scripts/lib' 'after-merge.sh scripts/lib'
mutant lib-unchecked hstale HOOK "$HOOK" 'scripts/lib scripts/bench >' 'scripts/bench >'
mutant bench-unchecked hstale HOOK "$HOOK" 'scripts/lib scripts/bench >' 'scripts/lib >'
mutant hook-unchecked hstale HOOK "$HOOK" '.claude/hooks/pins-prune-after-merge.sh scripts/pins-prune.sh' 'scripts/pins-prune.sh'
mutant late-compare-dropped hstale HOOK "$HOOK" 'current || say "$other" # against' ': # against'
mutant early-compare-dropped hearly HOOK "$HOOK" 'current || say "$other" # nothing' ': # nothing'
mutant git-function-used hearly HOOK "$HOOK" 'command git --no-opt' 'git --no-opt'
mutant fetch-skipped hstale HOOK "$HOOK" '-- git -c core.hooksPath=/dev/null fetch -q' '-- true'
mutant fetch-failure-ignored hstale HOOK "$HOOK" 'say "git fetch origin main failed' ': "'
mutant any-command hother HOOK "$HOOK" 'or not (re.search(merge, cmd)' 'or False and (re.search(merge, cmd)'
mutant interrupt-ignored hfailed HOOK "$HOOK" 'if r.get("interrupted") is True or r.get("is_error") is True or r.get("success") is False:' 'if False:'
mutant exit-code-ignored hfailed HOOK "$HOOK" '    if r.get(k) not in (None, 0):' '    if False:'
mutant event-ignored hfailed HOOK "$HOOK" 'd.get("hook_event_name", "PostToolUse") != "PostToolUse" or ' ''

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok ($(echo $cases | tr ' ' ','); $mutants mutants caught)" && _ok=1
