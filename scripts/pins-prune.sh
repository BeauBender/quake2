#!/bin/bash
# scripts/pins-prune.sh -- delete the pin stores of closed cards (TASK319).
# bash 3.2.
#
# Renderer lanes set PINS_STORE to a per-card folder, <root>/<ID>/pins,
# outside the repository. This deletes <root>/<ID>/pins when <ID> is a card
# id (^[A-Z]+[0-9]+$) and that card's GitHub issue (the one issue labelled
# id:<ID>) was CLOSED as COMPLETED more than 30 minutes ago (FIX349).
# Everything else in <root>/<ID> stays (frames sent to the owner, logs,
# tools), and so does every folder whose name is no card id. It writes
# nothing but the deletion (and the host lock's own state).
#
# A close is not final at once: the "Acceptance verdicts" job of
# .github/workflows/card-acceptance.yml reopens a card closed as completed
# whose criteria have no verdict. That job has timeout-minutes: 5
# (accept_min below; tests/check-pins-prune.sh fails when the workflow's
# grows past it). The margin of 25 minutes is for the job's wait for a
# runner and for this host's clock.
#
# Usage: scripts/pins-prune.sh [--apply] [ROOT]
#   ROOT      the folder of per-card folders; default $PINS_CARD_ROOT. There
#             is no other default; an empty ROOT argument is a usage error.
#   --apply   delete. Without it, a dry run: it prints what it would delete.
#
# It prints one line a store, its size and what it did with it:
#   would delete: <ID>/pins (<size>)
#   deleted: <ID>/pins (<size>)
#   kept: <ID>/pins (<size>): <reason>
# then one summary line. Paths are printed relative to the root.
#
# It fails closed. Nothing is deleted when
#   - the root is /, $HOME, a folder that holds $HOME, inside a git work
#     tree, or git cannot tell, or the root is not owned by the user running
#     this or is group- or other-writable (exit 2, before any store is
#     looked at);
#   - the repository cannot be named (exit 2);
#   - for one store: <ID>/pins is a symbolic link, holds one anywhere, is
#     inside a git work tree, or resolves to a path other than
#     <root>/<ID>/pins (a link on the way); <ID> or <ID>/pins is not owned
#     by the user or is group- or other-writable; gh fails, or prints a
#     state that is neither OPEN nor CLOSED, or no readable closing time;
#     the host lock cannot be used. That store is kept and the exit is 1.
# Kept by the rule, with exit 0: a card with no issue, or more than one; one
# that is OPEN, closed as anything but COMPLETED, or closed less than 30
# minutes ago or in the future; and, with --apply, a store while any job
# holds the host lock, or with anything in it written in the last 30
# minutes. A dry run does not look at the last two.
#
# A pins run may be writing the store (a card reworked after its close).
# scripts/pins.sh record holds the host lock (scripts/bench/bench.sh lock
# run) from before its first write to after its last, so each deletion runs
# as a hold of that lock that needs every resource, asked for without
# waiting: a held lock keeps the store for the next run. A record started
# with BENCH_LOCK=0 holds no lock; the 30 minutes since the last write
# are for that one (a record writes frames as it draws them, and is
# stopped after PINS_TIMEOUT, 10 minutes by default).
#
# The deletion does not trust a path checked before the gh call (a network
# round trip). After gh's answer, under the lock, a shell changes into <root>/<ID>
# physically, checks that /bin/pwd -P is <root>/<ID>, that the folder and
# ./pins are owned by the user and not group- or other-writable, that
# ./pins is a real directory and holds no link, and only then runs
# rm -rf -- ./pins from there. So another user who can write into no folder
# from the root down cannot point the deletion elsewhere, by a link or a
# swap during the gh call. Out of scope: a process running as the same user
# (it can delete the files itself), and the folders above the root (a
# writer there can move the whole root; keep the root under folders only
# the user can write).
#
# gh has no request timeout, so run by hand this can wait on one. The
# after-merge hook runs it under scripts/lib/supervise.c, which stops this
# shell and every child with it.
#
# Environment:
#   PINS_CARD_ROOT   the root, when no ROOT argument is given
#   PINS_PRUNE_REPO  owner/name of the repository whose issues are read.
#                    Default: the origin remote of this checkout, then
#                    "gh repo view" in it. gh's own variables (GH_HOST,
#                    GH_TOKEN) decide which host and account answer.
#   BENCH_STATE      the host lock's state, as for pins.sh. The caller's
#                    BENCH_LOCK_* are not used, so a hold of the caller's
#                    own keeps the stores too.
#
# Exit: 0 every store done or kept by the rule, 1 a store refused or a gh
# error, 2 a usage error or a refused root (nothing looked at).
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
unset CDPATH LANGUAGE GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_CEILING_DIRECTORIES GIT_DISCOVERY_ACROSS_FILESYSTEM \
	BENCH_LOCK_TOKEN BENCH_LOCK_CPU
me=pins-prune
idre='^[A-Z]+[0-9]+$'
# the minutes a close, and a write, must be old (see the top)
accept_min=5
min_age=$((accept_min + 25))
# a closing time gh prints: UTC, to the second, from 2000 on
timere='^20[0-9][0-9]-(0[1-9]|1[0-2])-(0[1-9]|[12][0-9]|3[01])T([01][0-9]|2[0-3]):[0-5][0-9]:[0-5][0-9]Z$'
# The work-tree refusal is the shell one, bench_outside_repo (FIX308), from
# scripts/bench/core/common.sh beside this script; without it nothing runs.
_bench=${BASH_SOURCE[0]%/*}/bench
_lib=$_bench/core/common.sh
[ -r "$_lib" ] || { echo "$me: refused: no $_lib; nothing deleted" >&2; exit 2; }
# shellcheck source=bench/core/common.sh
. "$_lib"

usage() {
	echo "usage: scripts/pins-prune.sh [--apply] [ROOT]   (ROOT defaults to \$PINS_CARD_ROOT)" >&2
	exit 2
}
refuse_root() {
	echo "$me: refused: the root $*; nothing deleted" >&2
	exit 2
}
# phys <dir>: the physical path of an existing directory, in the
# filesystem's own spelling (/bin/pwd -P asks the filesystem)
phys() { (cd -P -- "$1" 2> /dev/null && /bin/pwd -P); }
# size <path>: its disk use, human readable, links not followed
size() {
	_k=$(du -P -s -k -- "$1" 2> /dev/null | awk 'NR == 1 { print $1 }')
	case $_k in
	'' | *[!0-9]*) echo '? size' ;;
	*) awk -v k="$_k" 'BEGIN {
		if (k >= 1048576) printf "%.1f GB", k / 1048576
		else if (k >= 1024) printf "%.1f MB", k / 1024
		else printf "%d KB", k }' ;;
	esac
}
# in_work_tree <dir>: status 0 when <dir> is inside a git work tree, under
# a .git, or git cannot tell; 1 only when it is outside every repository.
# bench_outside_repo decides, in a subshell so its exit is the answer.
in_work_tree() {
	(bench_outside_repo "$1" "the folder") 2> /dev/null && return 1
	return 0
}
# owned_safe <path>: status 0 when <path> itself (a link is not followed)
# is owned by this user and is neither group- nor other-writable
owned_safe() {
	_f=$(find -P "$1" -maxdepth 0 -user "$uid" ! -perm -020 ! -perm -002 -print 2> /dev/null) || return 1
	[ -n "$_f" ]
}

apply=0
root=
nroot=0
while [ $# -gt 0 ]; do
	case $1 in
	--apply) apply=1 ;;
	-h | --help) usage ;;
	'') echo "$me: the ROOT argument is empty" >&2; usage ;;
	-*) echo "$me: unknown option $1" >&2; usage ;;
	*) root=$1; nroot=$((nroot + 1)) ;;
	esac
	shift
done
[ "$nroot" -le 1 ] || usage
[ -n "$root" ] || root=${PINS_CARD_ROOT:-}
[ -n "$root" ] || { echo "$me: no root: pass ROOT or set PINS_CARD_ROOT" >&2; exit 2; }
uid=$(id -u 2> /dev/null) || uid=
case $uid in '' | *[!0-9]*) echo "$me: cannot tell the user id; nothing deleted" >&2; exit 2 ;; esac
# two times of this form compare as text
cutoff=$(date -u -v-"$min_age"M +%Y-%m-%dT%H:%M:%SZ 2> /dev/null) || cutoff=
[[ $cutoff =~ $timere ]] || { echo "$me: cannot tell the time; nothing deleted" >&2; exit 2; }

# ---- the root -----------------------------------------------------------
[ -d "$root" ] || refuse_root "is not a directory"
rroot=$(phys "$root") || refuse_root "cannot be resolved"
[ -n "$rroot" ] || refuse_root "cannot be resolved"
[ "$rroot" != / ] || refuse_root "is /"
[ -n "${HOME:-}" ] || refuse_root "cannot be checked: HOME is not set"
rhome=$(phys "$HOME") || rhome=$HOME
[ -n "$rhome" ] || rhome=$HOME
if [ "$rroot" = "$rhome" ] || [ "$root" = "$HOME" ]; then refuse_root "is \$HOME"; fi
case "${rhome%/}/" in "${rroot%/}/"*) refuse_root "holds \$HOME" ;; esac
owned_safe "$rroot" || refuse_root "is not owned by you, or is group- or other-writable"
if in_work_tree "$rroot"; then refuse_root "is inside a git work tree (or git cannot tell)"; fi

# ---- the repository -----------------------------------------------------
repo=${PINS_PRUNE_REPO:-}
top=$(cd -P -- "$(dirname -- "$0")/.." 2> /dev/null && /bin/pwd -P) || top=
if [ -z "$repo" ] && [ -n "$top" ]; then
	_u=$(git -C "$top" remote get-url origin 2> /dev/null) || _u=
	case $_u in
	git@github.com:*) repo=${_u#git@github.com:} ;;
	ssh://git@github.com/*) repo=${_u#ssh://git@github.com/} ;;
	https://github.com/*) repo=${_u#https://github.com/} ;;
	esac
	repo=${repo%.git}
	repo=${repo%/}
fi
if [ -z "$repo" ] && [ -n "$top" ]; then
	repo=$(cd "$top" && gh repo view --json nameWithOwner --jq .nameWithOwner 2> /dev/null < /dev/null) || repo=
fi
slugre='^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$'
if ! [[ $repo =~ $slugre ]]; then
	echo "$me: cannot tell the repository whose issues to read (set PINS_PRUNE_REPO=owner/name); nothing deleted" >&2
	exit 2
fi

# ---- the stores ---------------------------------------------------------
ndel=0 nkept=0 nbad=0
if [ "$apply" = 1 ]; then verb=deleted sum=deleted; else verb='would delete' sum='to delete (dry run)'; fi
# kept <rel> <size> <reason> [bad]
kept() {
	echo "kept: $1 ($2): $3"
	nkept=$((nkept + 1))
	[ -z "${4:-}" ] || nbad=$((nbad + 1))
}
# ask <id>: status 0 when the card's one issue was CLOSED as COMPLETED before
# $cutoff; else status 1 with the reason in $why, and $isbad set when that
# is an error rather than the rule
ask() {
	why= isbad=
	_s=$(gh issue list -R "$repo" --state all --label "id:$1" --limit 10 --json state,stateReason,closedAt \
		--jq '.[] | [.state, .stateReason, .closedAt] | join(" ")' < /dev/null 2> /dev/null) || {
		why="gh could not read the card's issue" isbad=bad
		return 1
	}
	_n=0 _bad= st= as= at=
	while read -r _st _as _at; do
		[ -n "$_st" ] || continue
		case $_st in OPEN | CLOSED) ;; *) _bad=1 ;; esac
		_n=$((_n + 1))
		st=$_st as=$_as at=$_at
	done <<EOF
$_s
EOF
	if [ -n "$_bad" ]; then
		why="gh printed an issue state that is neither OPEN nor CLOSED" isbad=bad
		return 1
	fi
	if [ "$_n" -eq 0 ]; then
		why="no issue is labelled id:$1"
		return 1
	fi
	if [ "$_n" -gt 1 ]; then
		why="$_n issues are labelled id:$1"
		return 1
	fi
	if [ "$st" != CLOSED ]; then
		why="the card is $st"
		return 1
	fi
	if [ "$as" != COMPLETED ]; then
		why="the card was closed as ${as:-nothing}, not as COMPLETED"
		return 1
	fi
	if ! [[ $at =~ $timere ]]; then
		why="gh printed no readable closing time" isbad=bad
		return 1
	fi
	if ! [[ $at < $cutoff ]]; then
		why="the card was closed less than $min_age minutes ago, or in the future"
		return 1
	fi
	return 0
}
# remove <id>: delete <root>/<id>/pins without resolving that path again
# after the gh call. It changes into the card folder physically, checks it
# there and deletes ./pins relative to it. Status: 0 deleted; 3 the folder
# moved or is a link now; 4 the folder is not owned or is writable by
# others; 5 ./pins is no real directory; 6 ./pins is not owned or is
# writable by others; 7 it holds a link or cannot be read through; 8 rm
# failed; 9 something in it was written in the last $min_age minutes
remove() {
	cd -P -- "$rroot/${1:?}" || exit 3
	[ "$(/bin/pwd -P)" = "$rroot/$1" ] || exit 3
	owned_safe . || exit 4
	[ -d ./pins ] && [ ! -L ./pins ] || exit 5
	owned_safe ./pins || exit 6
	_ln=$(find -P ./pins -type l -print) || exit 7
	[ -z "$_ln" ] || exit 7
	_new=$(find -P ./pins -mmin "-$min_age" -print) || exit 7
	[ -z "$_new" ] || exit 9
	rm -rf -- ./pins || exit 8
}
# locked_remove <id>: remove, in a shell of its own that holds the host
# lock for it. The lock is asked for once, not waited for: 75 when any
# other job holds it
locked_remove() {
	BENCH_LOCK_WAIT=0 sh "$_bench/bench.sh" lock run --needs exclusive pins-prune -- \
		/bin/bash -c "$(declare -f owned_safe remove)"'
set -u
uid=$1 rroot=$2 min_age=$3
remove "$4"' pins-prune "$uid" "$rroot" "$min_age" "$1" > /dev/null 2>&1 < /dev/null
}
# drop <id> <size>: a store whose card ask passed: delete it (with --apply) and
# print its line
drop() {
	if [ "$apply" = 1 ]; then
		_rc=0
		locked_remove "$1" || _rc=$?
		case $_rc in
		0) ;;
		3) kept "$1/pins" "$2" "refused after the gh call: $1 moved or is a symbolic link now" bad; return ;;
		4) kept "$1/pins" "$2" "refused after the gh call: $1 is not owned by you, or is group- or other-writable" bad; return ;;
		5) kept "$1/pins" "$2" "refused after the gh call: pins is no longer a real directory" bad; return ;;
		6) kept "$1/pins" "$2" "refused after the gh call: pins is not owned by you, or is group- or other-writable" bad; return ;;
		7) kept "$1/pins" "$2" "refused after the gh call: it holds a symbolic link, or cannot be read through" bad; return ;;
		8) kept "$1/pins" "$2" "rm failed; part of it may be gone" bad; return ;;
		9) kept "$1/pins" "$2" "something in it was written in the last $min_age minutes"; return ;;
		75) kept "$1/pins" "$2" "the host lock is held, and a pins run may be writing it"; return ;;
		*) kept "$1/pins" "$2" "the deletion under the host lock ended with status $_rc; part of it may be gone" bad; return ;;
		esac
	fi
	echo "$verb: $1/pins ($2)"
	ndel=$((ndel + 1))
}
for card in "$rroot"/*; do
	id=${card##*/}
	[[ $id =~ $idre ]] || continue
	store=$rroot/$id/pins
	rel=$id/pins
	if [ -L "$store" ]; then
		kept "$rel" link "refused: a symbolic link" bad
		continue
	fi
	[ -e "$store" ] || continue
	if [ ! -d "$store" ]; then
		kept "$rel" '? size' "refused: not a directory" bad
		continue
	fi
	real=$(phys "$store") || real=
	if [ "$real" != "$store" ]; then
		kept "$rel" '? size' "refused: it resolves outside <root>/$id/pins (a symbolic link on the way)" bad
		continue
	fi
	if ! owned_safe "$rroot/$id"; then
		kept "$rel" '? size' "refused: $id is not owned by you, or is group- or other-writable" bad
		continue
	fi
	if ! owned_safe "$store"; then
		kept "$rel" '? size' "refused: pins is not owned by you, or is group- or other-writable" bad
		continue
	fi
	if in_work_tree "$store"; then
		kept "$rel" '? size' "refused: inside a git work tree (or git cannot tell)" bad
		continue
	fi
	links=$(find -P "$store" -type l -print 2> /dev/null) || {
		kept "$rel" '? size' "refused: it cannot be read through" bad
		continue
	}
	if [ -n "$links" ]; then
		kept "$rel" '? size' "refused: it holds a symbolic link" bad
		continue
	fi
	sz=$(size "$store")
	if ! ask "$id"; then
		kept "$rel" "$sz" "$why" $isbad
		continue
	fi
	drop "$id" "$sz"
done

echo "$me: $ndel $sum, $nkept kept, $nbad refused or failed"
[ "$nbad" -eq 0 ] || exit 1
_ok=1
exit 0
