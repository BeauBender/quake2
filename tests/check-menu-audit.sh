#!/bin/sh
# Invariant (TASK335 slice B): the menu audit table, docs/menus/AUDIT.md, has
# one row for each item the menu code builds, and no row for an item it does
# not build. A new menu item without a row fails, naming the item; so does a
# row whose item is gone.
#
# The items are read from the source, not from a running menu: every
# Menu_AddItem(&<page>, <item>) statement in src/client/menu/*.c. Each item
# has a key, written in the table's "key" column in backticks:
#
#   <page>/<item>            a named item, Menu_AddItem(&s_x_menu, &s_x_box);
#                            an item added twice under different conditions
#                            (the deathmatch page's rogue and xatrix boxes) is
#                            one row;
#   <page>/<table>:<label>   an item a loop builds from one entry of a table:
#                            the key and binding tables of menu.c (bindnames,
#                            multiplayer_key_bindnames, controller_bindnames,
#                            controller_alt_bindnames, whose label is the last
#                            string of an entry), the ray tracing and tuning
#                            tables of vidrules.c (rt_controls, rt_tune, whose
#                            label is the second string of a row), the
#                            optimizer's opt_labels (its first VIDOPT_NPRI) and
#                            optres_labels;
#   <page>/<item>            an item a helper adds (TuneAddAction,
#                            OptAddAction, OptAddField): the helper's first
#                            argument;
#   <page>/<expression>      any other loop, as written in the call (the save
#                            and load slots, the server list, the address
#                            book): one row for the whole loop.
#
# What it cannot see: an item added any other way than a Menu_AddItem
# statement at the start of a line (one is refused: any other Menu_AddItem( in
# a .c file but the definition fails the check); whether an item is built
# only under some condition (#ifdef, a mod, a platform: the table has a row
# for each); a new entry of a table the loop of the fourth kind reads (a save
# slot is one row); and whether the other cells of a row (the cvar, its
# reader, how it applies) are true: only the key column is compared.
#
# Usage: tests/check-menu-audit.sh [menu-source-dir] [table]
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

dir=${1:-src/client/menu}
table=${2:-docs/menus/AUDIT.md}

for f in "$dir/menu.c" "$dir/videomenu.c" "$dir/vidrules.c" "$dir/header/vidrules.h" "$table"; do
	if [ ! -f "$f" ]; then
		echo "check-menu-audit: $f is missing"
		exit 1
	fi
done

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/menuaudit.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

# bindlabels NAME: the label (last string) of each entry of menu.c's NAME[][2]
bindlabels() {
	awk -v name="$1" '
	$0 ~ "^char \\*" name "\\[\\]\\[2\\] =" { on = 1; next }
	on && /^};/ { on = 0 }
	on { text = text " " $0 }
	END {
		while (match(text, /"[^"]*"[ \t]*}/)) {
			s = substr(text, RSTART, RLENGTH)
			sub(/"[ \t]*}$/, "", s)
			print substr(s, 2)
			text = substr(text, RSTART + RLENGTH)
		}
	}' "$dir/menu.c"
}

# rtlabels NAME: the label (second string) of each row of vidrules.c's NAME[]
rtlabels() {
	awk -v name="$1" '
	$0 ~ "^static const vidrt_control_t " name "\\[\\] = \\{" { on = 1; next }
	on && /^};/ { on = 0 }
	on && /^[ \t]*\{ *"[^"]*", *"[^"]*"/ {
		s = $0
		sub(/^[ \t]*\{ *"[^"]*", *"/, "", s)
		sub(/".*$/, "", s)
		print s
	}' "$dir/vidrules.c"
}

# strlabels NAME [N]: the strings of vidrules.c's const char *const NAME[...],
# the first N of them when N is given
strlabels() {
	awk -v name="$1" -v max="${2:-0}" '
	$0 ~ "^static const char \\*const " name "\\[[A-Z_]*\\] = \\{" { on = 1 }
	on { text = text " " $0 }
	on && /};/ { on = 0 }
	END {
		n = 0
		sub(/^[^{]*\{/, "", text)
		while (match(text, /"[^"]*"/)) {
			if (max > 0 && n >= max) { break }
			print substr(text, RSTART + 1, RLENGTH - 2)
			n++
			text = substr(text, RSTART + RLENGTH)
		}
	}' "$dir/vidrules.c"
}

# helper NAME FILE: the first argument of each NAME(&<item>, ...) call
helper() {
	sed -n "s/^[[:space:]]*$1(&\\([A-Za-z_][A-Za-z_0-9]*\\),.*/\\1/p" "$2"
}

npri=$(sed -n 's/^#define VIDOPT_NPRI \([0-9][0-9]*\).*/\1/p' "$dir/header/vidrules.h")
if [ -z "$npri" ]; then
	echo "check-menu-audit: no VIDOPT_NPRI in $dir/header/vidrules.h"
	exit 1
fi

# every Menu_AddItem( of a .c file: a statement (page TAB argument) or the definition
: > "$tmpd/sites"
for f in "$dir"/*.c; do
	awk -v f="$f" '
	/Menu_AddItem\(/ {
		if ($0 ~ /^Menu_AddItem\(menuframework_s \*menu, void \*item\)$/) { next }
		s = $0
		if (s !~ /^[ \t]*Menu_AddItem\(&[A-Za-z_][A-Za-z_0-9]*, .*\);[ \t]*$/) {
			printf "BAD\t%s:%d: %s\n", f, FNR, s
			next
		}
		sub(/^[ \t]*Menu_AddItem\(&/, "", s)
		sub(/\);[ \t]*$/, "", s)
		page = s
		sub(/,.*$/, "", page)
		arg = s
		sub(/^[^,]*, */, "", arg)
		sub(/^\(void \*\) */, "", arg)
		printf "%s\t%s\n", page, arg
	}' "$f" >> "$tmpd/sites"
done

bad=0
if grep -q '^BAD	' "$tmpd/sites"; then
	sed -n 's/^BAD	/check-menu-audit: not a Menu_AddItem statement it can read: /p' "$tmpd/sites"
	bad=1
fi

: > "$tmpd/code"
# addkeys PAGE: print PAGE/<label> for each label on standard input
addkeys() {
	while IFS= read -r l; do
		printf '%s/%s\n' "$1" "$l"
	done >> "$tmpd/code"
}

grep -v '^BAD	' "$tmpd/sites" | while IFS='	' read -r page arg; do
	case "$page|$arg" in
	"s_keys_menu|&s_keys_actions[i]")
		bindlabels bindnames | sed 's/^/bindnames:/' | addkeys "$page" ;;
	"s_multiplayer_keys_menu|&s_multiplayer_keys_actions[i]")
		bindlabels multiplayer_key_bindnames | sed 's/^/multiplayer_key_bindnames:/' | addkeys "$page" ;;
	"s_controller_buttons_menu|&s_controller_buttons_actions[i]")
		bindlabels controller_bindnames | sed 's/^/controller_bindnames:/' | addkeys "$page" ;;
	"s_controller_alt_buttons_menu|&s_controller_alt_buttons_actions[i]")
		bindlabels controller_alt_bindnames | sed 's/^/controller_alt_bindnames:/' | addkeys "$page" ;;
	"s_rt_menu|g")
		rtlabels rt_controls | sed 's/^/rt_controls:/' | addkeys "$page" ;;
	"s_tune_menu|g")
		rtlabels rt_tune | sed 's/^/rt_tune:/' | addkeys "$page" ;;
	"s_opt_menu|l")
		strlabels opt_labels "$npri" | sed 's/^/opt_labels:/' | addkeys "$page" ;;
	"s_optres_menu|a")
		strlabels optres_labels | sed 's/^/optres_labels:/' | addkeys "$page" ;;
	"s_tune_menu|a")
		helper TuneAddAction "$dir/videomenu.c" | addkeys "$page" ;;
	"s_opt_menu|a")
		helper OptAddAction "$dir/videomenu.c" | addkeys "$page" ;;
	"s_opt_menu|f")
		helper OptAddField "$dir/videomenu.c" | addkeys "$page" ;;
	*)
		case "$arg" in
		\&*) printf '%s/%s\n' "$page" "${arg#&}" >> "$tmpd/code" ;;
		*) printf '%s/%s\n' "$page" "$arg" >> "$tmpd/code" ;;
		esac ;;
	esac
done
sort -u "$tmpd/code" > "$tmpd/code.s"

# the table: the key column (the third) of each row, in backticks
awk -F'|' '/^\|/ {
	k = $4
	if (k !~ /`/) { next }
	sub(/^[^`]*`/, "", k)
	sub(/`.*$/, "", k)
	print k
}' "$table" > "$tmpd/rows"
sort "$tmpd/rows" > "$tmpd/rows.s"
sort -u "$tmpd/rows" > "$tmpd/rows.u"

if ! cmp -s "$tmpd/rows.s" "$tmpd/rows.u"; then
	comm -23 "$tmpd/rows.s" "$tmpd/rows.u" | sed 's/^/check-menu-audit: two rows for the item /'
	bad=1
fi
comm -23 "$tmpd/code.s" "$tmpd/rows.u" | sed "s|^|check-menu-audit: a menu item with no row in $table: |"
comm -13 "$tmpd/code.s" "$tmpd/rows.u" | sed "s|^|check-menu-audit: a row in $table with no menu item: |"
if [ -n "$(comm -3 "$tmpd/code.s" "$tmpd/rows.u")" ]; then
	bad=1
fi

if [ "$bad" -ne 0 ]; then
	echo "check-menu-audit: FAIL"
	exit 1
fi
echo "check-menu-audit: ok, $(wc -l < "$tmpd/code.s" | tr -d ' ') menu items, each with one row"
