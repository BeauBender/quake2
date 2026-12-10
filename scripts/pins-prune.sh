#!/bin/bash
# scripts/pins-prune.sh -- delete the pin stores of closed cards (TASK319).
# bash 3.2.
#
# Renderer lanes set PINS_STORE to a per-card folder, <root>/<ID>/pins,
# outside the repository. This deletes <root>/<ID>/pins when <ID> is a card
# id (^[A-Z]+[0-9]+$) and that card's GitHub issue (the one issue labelled
# id:<ID>) is CLOSED. Everything else in <root>/<ID> stays (frames sent to
# the owner, logs, tools), and so does every folder whose name is no card
# id. It never follows a symbolic link and writes nothing but the deletion.
#
# Usage: scripts/pins-prune.sh [--apply] [ROOT]
#   ROOT     the folder of per-card folders; default $PINS_CARD_ROOT. There
#            is no other default.
#   --apply  delete. Without it, a dry run: it prints what it would delete.
#
# It prints one line a store, its size and what it did with it:
#   would delete: <ID>/pins (<size>)
#   deleted: <ID>/pins (<size>)
#   kept: <ID>/pins (<size>): <reason>
# then one summary line. Paths are printed relative to the root.
#
# It fails closed. Nothing is deleted when
#   - the root is /, $HOME, a folder that holds $HOME, or inside a git work
#     tree, or git cannot tell (exit 2, before any store is looked at);
#   - the repository cannot be named (exit 2);
#   - for one store: <ID>/pins is a symbolic link, holds one anywhere, is
#     inside a git work tree, or resolves to a path other than
#     <root>/<ID>/pins (a link on the way); gh fails, or prints a state
#     that is neither OPEN nor CLOSED. That store is kept and the exit is 1.
# A card with no issue, or more than one, is kept (exit 0 for that).
#
# Environment:
#   PINS_CARD_ROOT   the root, when no ROOT argument is given
#   PINS_PRUNE_REPO  owner/name of the repository whose issues are read.
#                    Default: the origin remote of this checkout, then
#                    "gh repo view" in it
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
# in_work_tree <dir>: status 0 when <dir> is inside a git work tree (or a
# .git directory), or git cannot tell; 1 only when git says it is not
in_work_tree() {
	_o=$(git -C "$1" rev-parse --is-inside-work-tree 2>&1) && return 0
	case $_o in *'not a git repository'*) return 1 ;; esac
	return 0
}

apply=0
root=
nroot=0
for a in "$@"; do
	case $a in
	--apply) apply=1 ;;
	-h | --help) usage ;;
	-*) echo "$me: unknown option $a" >&2; usage ;;
	*) root=$a; nroot=$((nroot + 1)) ;;
	esac
done
[ "$nroot" -le 1 ] || usage
[ -n "$root" ] || root=${PINS_CARD_ROOT:-}
[ -n "$root" ] || { echo "$me: no root: pass ROOT or set PINS_CARD_ROOT" >&2; exit 2; }

# ---- the root -----------------------------------------------------------
[ -d "$root" ] || refuse_root "is not a directory"
rroot=$(phys "$root") || refuse_root "cannot be resolved"
[ -n "$rroot" ] || refuse_root "cannot be resolved"
[ "$rroot" != / ] || refuse_root "is /"
[ -n "${HOME:-}" ] || refuse_root "cannot be checked: HOME is not set"
rhome=$(phys "$HOME") || rhome=$HOME
[ -n "$rhome" ] || rhome=$HOME
if [ "$rroot" = "$rhome" ] || [ "$root" = "$HOME" ]; then refuse_root "is \$HOME"; fi
case "$rhome/" in "$rroot/"*) refuse_root "holds \$HOME" ;; esac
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
	states=$(gh issue list -R "$repo" --state all --label "id:$id" --limit 10 --json state --jq '.[].state' < /dev/null 2> /dev/null) || {
		kept "$rel" "$sz" "gh could not read the card's issue" bad
		continue
	}
	n=0 st=
	bad=
	while IFS= read -r line; do
		[ -n "$line" ] || continue
		case $line in OPEN | CLOSED) ;; *) bad=1 ;; esac
		n=$((n + 1))
		st=$line
	done <<EOF
$states
EOF
	if [ -n "$bad" ]; then
		kept "$rel" "$sz" "gh printed an issue state that is neither OPEN nor CLOSED" bad
		continue
	fi
	if [ "$n" -eq 0 ]; then
		kept "$rel" "$sz" "no issue is labelled id:$id"
		continue
	fi
	if [ "$n" -gt 1 ]; then
		kept "$rel" "$sz" "$n issues are labelled id:$id"
		continue
	fi
	if [ "$st" != CLOSED ]; then
		kept "$rel" "$sz" "the card is $st"
		continue
	fi
	if [ "$apply" = 1 ]; then
		if ! rm -rf -- "${store:?}"; then
			kept "$rel" "$sz" "rm failed; part of it may be gone" bad
			continue
		fi
	fi
	echo "$verb: $rel ($sz)"
	ndel=$((ndel + 1))
done

echo "$me: $ndel $sum, $nkept kept, $nbad refused or failed"
[ "$nbad" -eq 0 ] || exit 1
exit 0
