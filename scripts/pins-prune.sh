#!/bin/bash
# scripts/pins-prune.sh -- delete the pin stores of closed cards (TASK319).
# bash 3.2.
#
# Renderer lanes set PINS_STORE to a per-card folder, <root>/<ID>/pins,
# outside the repository. This deletes <root>/<ID>/pins when <ID> is a card
# id (^[A-Z]+[0-9]+$) and that card's GitHub issue (the one issue labelled
# id:<ID>) is CLOSED. Everything else in <root>/<ID> stays (frames sent to
# the owner, logs, tools), and so does every folder whose name is no card
# id. It writes nothing but the deletion.
#
# Usage: scripts/pins-prune.sh [--apply] [--settle SECONDS] [ROOT]
#   ROOT      the folder of per-card folders; default $PINS_CARD_ROOT. There
#             is no other default; an empty ROOT argument is a usage error.
#   --apply   delete. Without it, a dry run: it prints what it would delete.
#   --settle  0 to 99 (default 0). A store kept only because its card read
#             OPEN is asked about again, every 2 s (every SECONDS when it is
#             less), until the card reads CLOSED or SECONDS have passed; the
#             last round may run one gh call past them. GitHub closes a
#             merged pull request's card a second or two after the merge, so
#             the after-merge hook passes 10.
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
#     state that is neither OPEN nor CLOSED. That store is kept and the exit
#     is 1.
# A card with no issue, or more than one, is kept (exit 0 for that).
#
# The deletion does not trust a path checked before the gh call (a network
# round trip). After gh says CLOSED, a subshell changes into <root>/<ID>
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
# Every child that may still run when the after-merge hook's alarm ends
# this shell (gh, git, find, du, rm, sleep) writes to a pipe of this shell
# or to /dev/null, never to its stdout, so none holds the hook's output.
#
# Environment:
#   PINS_CARD_ROOT   the root, when no ROOT argument is given
#   PINS_PRUNE_REPO  owner/name of the repository whose issues are read.
#                    Default: the origin remote of this checkout, then
#                    "gh repo view" in it. gh's own variables (GH_HOST,
#                    GH_TOKEN) decide which host and account answer.
#
# Exit: 0 every store done or kept by the rule, 1 a store refused or a gh
# error, 2 a usage error or a refused root (nothing looked at).
set -u
LC_ALL=C
export LC_ALL
unset CDPATH LANGUAGE GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_CEILING_DIRECTORIES GIT_DISCOVERY_ACROSS_FILESYSTEM
me=pins-prune
idre='^[A-Z]+[0-9]+$'
# The work-tree refusal is the shell one, bench_outside_repo (FIX308), from
# scripts/bench/core/common.sh beside this script; without it nothing runs.
_lib=${BASH_SOURCE[0]%/*}/bench/core/common.sh
[ -r "$_lib" ] || { echo "$me: refused: no $_lib; nothing deleted" >&2; exit 2; }
# shellcheck source=bench/core/common.sh
. "$_lib"

usage() {
	echo "usage: scripts/pins-prune.sh [--apply] [--settle SECONDS] [ROOT]   (ROOT defaults to \$PINS_CARD_ROOT)" >&2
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
settle=0
root=
nroot=0
while [ $# -gt 0 ]; do
	case $1 in
	--apply) apply=1 ;;
	--settle)
		[ $# -ge 2 ] || usage
		shift
		case $1 in
		[0-9] | [0-9][0-9]) settle=$((10#$1)) ;;
		*) echo "$me: --settle takes 0 to 99 seconds" >&2; usage ;;
		esac
		;;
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
pending=
if [ "$apply" = 1 ]; then verb=deleted sum=deleted; else verb='would delete' sum='to delete (dry run)'; fi
# kept <rel> <size> <reason> [bad]
kept() {
	echo "kept: $1 ($2): $3"
	nkept=$((nkept + 1))
	[ -z "${4:-}" ] || nbad=$((nbad + 1))
}
# ask <id>: status 0 with the state of the card's one issue in $st (OPEN
# or CLOSED); else status 1 with the reason in $why, and $isbad set when
# that is an error rather than the rule
ask() {
	st= why= isbad=
	_s=$(gh issue list -R "$repo" --state all --label "id:$1" --limit 10 --json state --jq '.[].state' < /dev/null 2> /dev/null) || {
		why="gh could not read the card's issue" isbad=bad
		return 1
	}
	_n=0 _bad=
	while IFS= read -r _l; do
		[ -n "$_l" ] || continue
		case $_l in OPEN | CLOSED) ;; *) _bad=1 ;; esac
		_n=$((_n + 1))
		st=$_l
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
	return 0
}
# remove <id>: delete <root>/<id>/pins without resolving that path again
# after the gh call. A subshell changes into the card folder physically,
# checks it there and deletes ./pins relative to it; its output goes to
# /dev/null, so an rm still running after the hook's alarm holds none of
# the hook's output. Status: 0 deleted; 3 the folder moved or is a link
# now; 4 the folder is not owned or is writable by others; 5 ./pins is no
# real directory; 6 ./pins is not owned or is writable by others; 7 it
# holds a link or cannot be read through; 8 rm failed
remove() {
	(
		cd -P -- "$rroot/${1:?}" || exit 3
		[ "$(/bin/pwd -P)" = "$rroot/$1" ] || exit 3
		owned_safe . || exit 4
		[ -d ./pins ] && [ ! -L ./pins ] || exit 5
		owned_safe ./pins || exit 6
		_ln=$(find -P ./pins -type l -print) || exit 7
		[ -z "$_ln" ] || exit 7
		rm -rf -- ./pins || exit 8
	) > /dev/null 2>&1 < /dev/null
}
# drop <id> <size>: a CLOSED card's store: delete it (with --apply) and
# print its line
drop() {
	if [ "$apply" = 1 ]; then
		_rc=0
		remove "$1" || _rc=$?
		case $_rc in
		0) ;;
		3) kept "$1/pins" "$2" "refused after the gh call: $1 moved or is a symbolic link now" bad; return ;;
		4) kept "$1/pins" "$2" "refused after the gh call: $1 is not owned by you, or is group- or other-writable" bad; return ;;
		5) kept "$1/pins" "$2" "refused after the gh call: pins is no longer a real directory" bad; return ;;
		6) kept "$1/pins" "$2" "refused after the gh call: pins is not owned by you, or is group- or other-writable" bad; return ;;
		7) kept "$1/pins" "$2" "refused after the gh call: it holds a symbolic link, or cannot be read through" bad; return ;;
		*) kept "$1/pins" "$2" "rm failed; part of it may be gone" bad; return ;;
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
	if [ "$st" != CLOSED ]; then
		if [ "$settle" -gt 0 ]; then
			pending="$pending $id"
			continue
		fi
		kept "$rel" "$sz" "the card is $st"
		continue
	fi
	drop "$id" "$sz"
done

# ---- the settle ---------------------------------------------------------
# The stores kept only because their card read OPEN are asked about again,
# every $step s, until none is left or $settle s have passed. A round that
# starts in time asks about every store left, unless it runs $step s past
# the end. A card id is one word, so the list splits on spaces.
if [ -n "$pending" ]; then
	step=2
	[ "$settle" -ge "$step" ] || step=$settle
	deadline=$((SECONDS + settle))
	while [ -n "$pending" ] && [ "$SECONDS" -lt "$deadline" ]; do
		_w=$((deadline - SECONDS))
		[ "$_w" -le "$step" ] || _w=$step
		sleep "$_w" > /dev/null 2>&1 < /dev/null
		left=
		for id in $pending; do
			if [ "$SECONDS" -gt $((deadline + step)) ] || ! ask "$id" || [ "$st" != CLOSED ]; then
				left="$left $id"
				continue
			fi
			drop "$id" "$(size "$rroot/$id/pins")"
		done
		pending=$left
	done
	for id in $pending; do
		kept "$id/pins" "$(size "$rroot/$id/pins")" "the card is OPEN"
	done
fi

echo "$me: $ndel $sum, $nkept kept, $nbad refused or failed"
[ "$nbad" -eq 0 ] || exit 1
exit 0
