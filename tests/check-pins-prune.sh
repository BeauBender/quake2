#!/bin/sh
# Invariant (TASK319): scripts/pins-prune.sh deletes <root>/<ID>/pins only
# for a card id whose issue is CLOSED, keeps everything else and fails
# closed; the PostToolUse hook .claude/hooks/pins-prune-after-merge.sh runs
# it after a successful `gh pr merge` when PINS_CARD_ROOT is set, does
# nothing otherwise, and never fails.
#
# Each case runs on its own folder under one mktemp -d, with a fake gh on
# PATH (it reads the cards' states from a file, answers CLOSED for a card it
# does not list, and logs its calls) and HOME set to a folder of the case.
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
#   settle    a card that reads OPEN on the first gh call and CLOSED after:
#             kept without --settle, deleted with --settle 1 (two calls);
#             a card that stays OPEN with --settle 2: one kept line and
#             exactly two calls [settle-skipped, settle-forgets-kept,
#             settle-overruns]
# The hook, copied beside a stub scripts/pins-prune.sh that logs its call:
#   hrun      root set and a merge that succeeded, in each form: a compound
#             command, gh by a path, flags between pr and merge, and the
#             merge queue's process-one: the stub runs with --apply
#             --settle 10 and the root, the hook exits 0 and writes nothing
#             to stderr [hook-never-runs, hook-no-settle, gh-path-missed,
#             gh-flags-missed, queue-missed]
#   hunset    PINS_CARD_ROOT unset, or empty: no run, no output
#             [hook-ignores-root]
#   hfail     the prune exits 1: the hook exits 0 with one stderr line;
#             input that is not JSON: the same, no run [hook-passes-status]
#   hslow     the prune outlives the bound (a copy with bound=1, a stub
#             that sleeps 5 s): one stderr line, exit 0 [hook-unbounded]
#   hother    gh pr view, git merge, gh pr mergeable, merge-queue.sh add,
#             merge-queue.sh process-one-x, a Read tool call: no run
#             [any-command]
#   hfailed   a merge interrupted, is_error, success false, exit_code 1, a
#             PostToolUseFailure event, no tool_response: no run
#             [interrupt-ignored, exit-code-ignored, event-ignored]
# Then each mutant, a one-line change to a temp copy of the script or the
# hook, must fail its case.
#
# Needs sh, bash, git, python3, perl, awk and find; no network.
# Usage: tests/check-pins-prune.sh
set -u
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
for f in "$PRUNE" "$HOOK"; do
	[ -f "$f" ] || { echo "$me: missing $f" >&2; exit 1; }
done
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pinsprune.XXXXXX") || exit 1
tmp=$(cd "${tmp:?}" && /bin/pwd -P) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM
unset PINS_CARD_ROOT PINS_PRUNE_REPO GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_CEILING_DIRECTORIES
mkdir "$tmp/tpl"
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TEMPLATE_DIR="$tmp/tpl"
if ! (. "$top/scripts/bench/core/common.sh" && bench_outside_repo "$tmp" "the temporary folder") 2> /dev/null; then
	echo "$me: the temporary folder is inside a git work tree; set TMPDIR outside one" >&2
	exit 1
fi
fail=0
say() { echo "$me: $*"; }

# the fake gh: "issue list ... --label id:<ID> ...", the state from
# $FAKE_STATES ("<ID> <STATE>" lines; FAIL prints CLOSED and exits 1, ODD
# prints closed, LATE prints OPEN on the first call for <ID> and CLOSED
# after; a card not listed is CLOSED); every call goes to $GH_LOG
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
st=$(awk -v i="$id" '$1 == i { print $2 }' "$FAKE_STATES")
case $st in
FAIL) echo CLOSED; exit 1 ;;
ODD) echo closed ;;
LATE)
	if [ "$(grep -c -- "id:$id " "$GH_LOG")" -gt 1 ]; then echo CLOSED; else echo OPEN; fi
	;;
'') echo CLOSED ;;
*) echo "$st" ;;
esac
EOF
# the racing gh: runs the case's $RACE script, as a writer racing the
# prune would act during the network call, then answers CLOSED
cat > "$tmp/racebin/gh" << 'EOF'
#!/bin/sh
echo "gh $*" >> "$GH_LOG"
/bin/sh "$RACE"
echo CLOSED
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
}
# prune [args...]: the script under test on the case's folder; out, rc
prune() {
	rc=0
	env -u PINS_CARD_ROOT PATH="$tmp/bin:$PATH" HOME="$d/home" PINS_PRUNE_REPO=o/r \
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
	git init -q "$d/root/TASK8" || { say "storegit: git init failed"; return 1; }
	prune --apply "$d/root"
	[ "$rc" -eq 1 ] || { say "storegit: status $rc: $(show)"; return 1; }
	[ -f "$d/root/TASK8/pins/world/soft/run-1/f0001.tga" ] || { say "storegit: a store in a work tree was deleted"; return 1; }
	has "refused: inside a git work tree" || { say "storegit: not refused: $(show)"; return 1; }
}
c_rootgit() {
	newcase || return 1
	git init -q "$d/repo" || { say "rootgit: git init failed"; return 1; }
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
	mkdir -p "$d/bench/core" && cp "$top/scripts/bench/core/common.sh" "$d/bench/core/" ||
		{ say "slashhome: cannot copy the shared library"; return 1; }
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
# calls <id>: how many gh calls asked about <id>
calls() { grep -c -- "id:$1 " "$d/gh.log"; }
c_settle() {
	newcase || return 1
	mkstore "$d/root" TASK13
	echo "TASK13 LATE" > "$d/states"
	prune --apply "$d/root"
	[ "$rc" -eq 0 ] && has "kept: TASK13/pins (" && has "the card is OPEN" && [ -d "$d/root/TASK13/pins" ] ||
		{ say "settle: without --settle: status $rc: $(show)"; return 1; }
	: > "$d/gh.log"
	prune --apply --settle 1 "$d/root"
	[ "$rc" -eq 0 ] && has "deleted: TASK13/pins (" && has "1 deleted, 0 kept" && [ ! -e "$d/root/TASK13/pins" ] ||
		{ say "settle: --settle 1 did not delete a card that closed: status $rc: $(show)"; return 1; }
	[ "$(calls TASK13)" -eq 2 ] || { say "settle: $(calls TASK13) gh calls, not 2"; return 1; }
	mkstore "$d/root" TASK14
	echo "TASK14 OPEN" > "$d/states"
	: > "$d/gh.log"
	prune --apply --settle 2 "$d/root"
	[ "$rc" -eq 0 ] && [ "$(grep -c '^kept: TASK14/pins (.*): the card is OPEN$' "$d/out/all")" -eq 1 ] &&
		has "0 deleted, 1 kept" && [ -d "$d/root/TASK14/pins" ] ||
		{ say "settle: a card that stays OPEN: status $rc: $(show)"; return 1; }
	[ "$(calls TASK14)" -eq 2 ] || { say "settle: --settle 2 made $(calls TASK14) gh calls, not 2"; return 1; }
}

# ---- the hook -----------------------------------------------------------
# hookcase [stub-body]: a tree with the hook under test and a stub prune
hookcase() {
	newcase || return 1
	mkdir -p "$d/tree/.claude/hooks" "$d/tree/scripts"
	cp "$HOOK" "$d/tree/.claude/hooks/h.sh"
	printf '#!/bin/bash\necho "ran $* root=${PINS_CARD_ROOT-unset}" >> "%s/ran"\n%s\n' "$d" \
		"${1:-exit 0}" > "$d/tree/scripts/pins-prune.sh"
}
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
	printf '%s' "$_in" | env -u PINS_CARD_ROOT "$@" /bin/bash "$d/tree/.claude/hooks/h.sh" > "$d/out/o" 2> "$d/out/e" || rc=$?
}
lines() { wc -l < "$1" | tr -d ' '; }

c_hrun() {
	hookcase || return 1
	for _hc in 'cd /x && gh pr merge 12 --squash -R o/r' '/usr/local/bin/gh pr merge 12 --squash' \
		'gh pr -R o/r merge 12' '"$CLAUDE_PLUGIN_ROOT"/scripts/merge-queue.sh process-one'; do
		rm -f "$d/ran"
		hook "$(json "$_hc")" PINS_CARD_ROOT="$d/root"
		[ "$rc" -eq 0 ] || { say "hrun: '$_hc': status $rc"; return 1; }
		grep -qxF "ran --apply --settle 10 root=$d/root" "$d/ran" 2> /dev/null ||
			{ say "hrun: '$_hc' did not run the prune with --apply --settle 10"; return 1; }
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
	hookcase 'exec sleep 5' || return 1
	sed 's/^bound=90$/bound=1/' "$HOOK" > "$d/tree/.claude/hooks/h.sh"
	grep -qx 'bound=1' "$d/tree/.claude/hooks/h.sh" || { say "hslow: the hook has no bound=90 line"; return 1; }
	hook "$(json 'gh pr merge 12')" PINS_CARD_ROOT="$d/root"
	[ "$rc" -eq 0 ] || { say "hslow: status $rc"; return 1; }
	[ "$(lines "$d/out/e")" -eq 1 ] && grep -q 'did not finish' "$d/out/e" ||
		{ say "hslow: no bound line: $(tr '\n' '|' < "$d/out/e")"; return 1; }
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

cases='closed open ghfail pinslink innerlink cardlink storegit rootgit slash home homeup dry noncard envroot slashhome perm race settle hrun hunset hfail hslow hother hfailed'
for _case in $cases; do
	if "c_$_case"; then echo "  ok   $_case"; else echo "  FAIL $_case"; fail=1; fi
done

# mutants (lit is defined above, with the helpers)
mutants=0
mkdir "$tmp/mut"
# a mutant copy sources bench/core/common.sh from beside itself, as the script does
mkdir -p "$tmp/mut/bench/core" && cp "$top/scripts/bench/core/common.sh" "$tmp/mut/bench/core/" || exit 1
# mutant <name> <case> <var> <file> <old> <new>: the case, run with <var>
# naming the mutated copy of <file>, must fail
mutant() {
	_mf=$tmp/mut/$1.sh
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
mutant open-deleted open PRUNE "$PRUNE" 'if [ "$st" != CLOSED ]; then' 'if false; then'
mutant gh-fail-ignored ghfail PRUNE "$PRUNE" "--jq '.[].state' < /dev/null 2> /dev/null) || {" "--jq '.[].state' < /dev/null 2> /dev/null) || true || {"
mutant state-unchecked ghfail PRUNE "$PRUNE" 'case $_l in OPEN | CLOSED) ;; *) _bad=1 ;; esac' 'case $_l in *) _l=CLOSED ;; esac'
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
mutant settle-skipped settle PRUNE "$PRUNE" 'while [ -n "$pending" ] && [ "$SECONDS" -lt "$deadline" ]; do' 'while false; do'
mutant settle-forgets-kept settle PRUNE "$PRUNE" 'kept "$id/pins" "$(size "$rroot/$id/pins")" "the card is OPEN"' ':'
mutant settle-overruns settle PRUNE "$PRUNE" 'deadline=$((SECONDS + settle))' 'deadline=$((SECONDS + settle + 4))'
mutant hook-never-runs hrun HOOK "$HOOK" 'merge) ;;' 'merge) exit 0 ;;'
mutant hook-no-settle hrun HOOK "$HOOK" '--apply --settle "$settle" <' '--apply <'
mutant gh-path-missed hrun HOOK "$HOOK" '" + path + r"gh' '" + r"gh'
mutant gh-flags-missed hrun HOOK "$HOOK" '" + flags + r"merge(' '" + r"merge('
mutant queue-missed hrun HOOK "$HOOK" 'or re.search(queue, cmd)' 'or False'
mutant hook-ignores-root hunset HOOK "$HOOK" '[ -n "${PINS_CARD_ROOT:-}" ] || exit 0' 'true || exit 0'
mutant hook-passes-status hfail HOOK "$HOOK" '*) say "the prune exited $rc;' '*) exit "$rc"; say "'
mutant hook-unbounded hslow HOOK "$HOOK" "perl -e 'alarm shift; exec @ARGV or exit 127'" "perl -e 'shift; exec @ARGV or exit 127'"
mutant any-command hother HOOK "$HOOK" 'or not (re.search(merge, cmd)' 'or False and (re.search(merge, cmd)'
mutant interrupt-ignored hfailed HOOK "$HOOK" 'if r.get("interrupted") is True or r.get("is_error") is True or r.get("success") is False:' 'if False:'
mutant exit-code-ignored hfailed HOOK "$HOOK" '    if r.get(k) not in (None, 0):' '    if False:'
mutant event-ignored hfailed HOOK "$HOOK" 'd.get("hook_event_name", "PostToolUse") != "PostToolUse" or ' ''

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok ($(echo $cases | tr ' ' ','); $mutants mutants caught)"
