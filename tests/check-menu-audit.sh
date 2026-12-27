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
#                            controller_alt_bindnames, the last two for one
#                            loop, whose label is the last
#                            string of an entry), the ray tracing and tuning
#                            tables of vidrules.c (rt_controls, rt_tune, whose
#                            label is the second string of a row; the row's
#                            place, VIDAT_*, says on which of three pages), the
#                            optimizer's opt_labels (its first VIDOPT_NPRI) and
#                            optres_labels;
#   <page>/<item>            an item a helper adds (OptAddAction,
#                            OptAddField): the helper's first
#                            argument at each call; a call whose first
#                            argument is not a plain &<identifier> fails;
#   <page>/<expression>      any other loop, as written in the call (the save
#                            and load slots, the server list, the address
#                            book): one row for the whole loop.
#
# It fails closed on what it cannot read:
#   - any mention of Menu_AddItem in a .c file but the definition that is not
#     a statement Menu_AddItem(&<page>, <item>); alone on its line;
#   - a second Menu_AddItem with the page and argument of one of the loops or
#     helpers above (s_rt_menu and g, s_opt_menu and a, ...): its items would
#     be read from the first one's table or helper and need no row of their
#     own, so it must use its own variable;
#   - a helper the check does not know: a function whose Menu_AddItem adds
#     one of its own parameters. A new helper would otherwise be one row for
#     every item it adds, like a loop; name it in the check instead;
#   - a row of rt_controls or rt_tune whose opening brace is not followed, on
#     the same line, by its first two strings (or a line with two rows).
#
# What it cannot see: an item added through a function other than
# Menu_AddItem; a helper that adds a local copy of its parameter, not the
# parameter itself; whether an item is built only under some condition
# (#ifdef, a mod, a platform: the table has a row for each); a new entry of a
# table the loop of the fourth kind reads (a save slot is one row); and
# whether the other cells of a row (the cvar, its reader, how it applies) are
# true: only the key column is compared.
#
# It holds one more rule about the items (TASK358). A flag by which the next
# select, or the next key, does another thing than the last one did (a
# warning that the next select confirms, a question, a wait for a key) is
# changed by M_SetArmed (menu.c) alone, which counts as a new page, so that a
# finger that was down before the warning does not confirm it. Such a flag is
#   - a variable at file scope, or a static one, or a member of a structure,
#     whose name has "armed" in it or begins with "menukeyitem_";
#   - any variable given to M_SetArmed(&<identifier>, ...) somewhere.
# An assignment to one of them, ++ or -- fails; its definition, a comparison,
# a local variable of that name, a string and a comment do not. A name with
# "armed" in it is for such flags only: an initialiser of a member,
# .armed = 0, and a string at file scope named ..._armed_... that is given
# its text are refused too, and need another name. What the rule cannot see: a
# flag with another name that M_SetArmed is never given, a write through a
# pointer, and an assignment whose operator is on the next line. The finger
# itself is tested in tests/menu/menukey_test.c.
#
# And one about the manual (TASK335 slice G). Each cvar that a menu item
# changes has an entry in doc/040_cvarlist.md that says when the change takes
# effect: "In the menu it applies ...", "In the video menu it waits for",
# "applies from the next frame" or "restarts by itself when the page is left",
# or, at the head of the entry's section,
# "In the menu each setting of this section that the menu has applies ...". The cvars are the
# names in backticks (the first word of each) of the table's "cvar or command"
# column that the source knows as cvars, but for the rows that are "not a
# setting"; and a name that
# menu.c or videomenu.c writes as a literal must be in that column. A name of
# small letters, digits and _ in that column that the source knows neither as a
# cvar nor as a command is refused, so that a misspelled cvar does not drop out.
# What it cannot see: whether the statement is true, a cvar that the menu writes
# by a name out of a variable and that no row names, and a misspelling that has
# a capital letter or is the name of another cvar or of a command.
#
# And one about the settings (TASK388): one setting, one row. A cvar that the
# "cvar or command" column names in more than one row fails, but for the rows
# in the list tworows, each with its reason; an exception that no row needs
# fails too. What it cannot see: a row that changes a cvar which its cell does
# not name.
#
# No item for the next start (TASK335): a row whose "applied today" cell says
# "read at start" fails: no setting of a menu needs the game to be quit.
# What it cannot see: whether the cell is true.
#
# No setting lost (TASK388): each name of the list at the table's end, the
# settings that the pages had before slice 5, is still in that column of some
# row.
#
# And one about the words (TASK391): "preset" is a graphics preset and nothing
# else, and "presentation", "enhanced" and "stock" are in no text of a menu.
# Every string of the client's sources but the renderers', the format of a text
# that is built at run time too, is read, but for those of a comment, of a
# Com_Printf, Com_DPrintf or Com_Error (the console keeps its words) and of a
# _Static_assert; one with such a word fails unless the list "wordsok" has it,
# with its reason, and an entry that nothing needs fails too. What it cannot
# see: a word that is put together out of parts, or that comes out of a cvar;
# tests/menu/menuwalk.h reads the letters that are drawn.
#
# Each run ends with self-tests: eight mutated copies of the menu sources (a
# second Menu_AddItem(&s_opt_menu, a), a new helper, a Menu_AddItem with a
# space before its parenthesis, a helper that casts its parameter with
# (void*), and four flags changed by an assignment) must each fail with their
# message, and one with correct code about such flags must pass; a cvar written
# that no row names, a table with a misspelled cvar, two with a second row for a
# setting, one that leaves an exception without its row and one that lost a setting, seven copies with a retired word (a
# row's name, a value, a help line, a title, a text built at run time, a box and a header's text), a manual without an entry
# and two with an entry that does not say when (one of them behind a section
# whose head does) must fail too. The copies are
# made with cp -RL and the appended file is rewritten, so no write follows a
# symlink into the real sources; the child run is told apart by a value only its
# parent sets (child-<parent pid>), so a MENU_AUDIT_SELFTEST in the environment
# skips nothing.
#
# Usage: tests/check-menu-audit.sh [menu-source-dir] [table] [cvar-list]
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

dir=${1:-src/client/menu}
table=${2:-docs/menus/AUDIT.md}
manual=${3:-doc/040_cvarlist.md}

for f in "$dir/menu.c" "$dir/videomenu.c" "$dir/vidrules.c" "$dir/header/vidrules.h" "$table" "$manual"; do
	if [ ! -f "$f" ]; then
		echo "check-menu-audit: $f is missing"
		exit 1
	fi
done

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/menuaudit.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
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

# rtlabels NAME PLACE: the label (second string) of each row of vidrules.c's NAME[] whose place is PLACE
# (VIDAT_RT, VIDAT_AMOUNTS, VIDAT_ADVANCED), which may be on a later line of the row
rtlabels() {
	awk -v name="$1" -v place="$2" '
	function flush() { if (label != "" && row ~ (place "[^A-Z_]")) { print label } label = "" }
	$0 ~ "^static const vidrt_control_t " name "\\[\\] = \\{" { on = 1; next }
	on && /^};/ { flush(); on = 0 }
	on && /^[ \t]*\{ *"[^"]*", *"[^"]*"/ {
		flush()
		s = $0
		sub(/^[ \t]*\{ *"[^"]*", *"/, "", s)
		sub(/".*$/, "", s)
		label = s
		row = ""
	}
	on { row = row " " $0 }' "$dir/vidrules.c"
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

# every mention of Menu_AddItem in a .c file: a statement (page TAB argument
# TAB enclosing function TAB 1 when the argument is one of its parameters TAB
# file:line), or BAD; and every call of a known helper that is not
# helper(&<identifier>, ...
: > "$tmpd/sites"
for f in "$dir"/*.c; do
	awk -v f="$f" '
	inparams { params = params " " $0; if ($0 ~ /\)/) { inparams = 0 } }
	/^[A-Za-z_]/ && /[A-Za-z_0-9][ \t]*\(/ && !/;[ \t]*$/ {
		s = $0
		sub(/[ \t]*\(.*$/, "", s)
		sub(/^.*[^A-Za-z_0-9]/, "", s)
		fname = s
		params = $0
		sub(/^[^(]*\(/, "", params)
		inparams = ($0 !~ /\)/)
	}
	/(OptAddAction|OptAddField)/ && !/^(OptAddAction|OptAddField)\(/ {
		if ($0 !~ /^[ \t]*(OptAddAction|OptAddField)\(&[A-Za-z_][A-Za-z_0-9]*,/) {
			printf "BAD\t%s:%d: %s\n", f, FNR, $0
		}
	}
	/Menu_AddItem/ {
		if ($0 ~ /^Menu_AddItem\(menuframework_s \*menu, void \*item\)$/) { next }
		s = $0
		if (s !~ /^[ \t]*Menu_AddItem\(&[A-Za-z_][A-Za-z_0-9]*, .*\);[ \t]*$/ || s ~ /Menu_AddItem.*Menu_AddItem/) {
			printf "BAD\t%s:%d: %s\n", f, FNR, s
			next
		}
		sub(/^[ \t]*Menu_AddItem\(&/, "", s)
		sub(/\);[ \t]*$/, "", s)
		page = s
		sub(/,.*$/, "", page)
		arg = s
		sub(/^[^,]*, */, "", arg)
		sub(/^\([^)]*\)[ \t]*/, "", arg)
		id = arg
		sub(/^[&( \t]*/, "", id)
		sub(/[^A-Za-z_0-9].*$/, "", id)
		isparam = (id != "" && (" " params " ") ~ ("[^A-Za-z_0-9]" id "[^A-Za-z_0-9]"))
		printf "%s\t%s\t%s\t%d\t%s:%d\n", page, arg, fname, isparam, f, FNR
	}' "$f" >> "$tmpd/sites"
done

bad=0
if grep -q '^BAD	' "$tmpd/sites"; then
	sed -n 's/^BAD	/check-menu-audit: not a Menu_AddItem statement or helper call it can read: /p' "$tmpd/sites"
	bad=1
fi
grep -v '^BAD	' "$tmpd/sites" > "$tmpd/stmts" || :

# the pairs whose items come from a table or a helper, not from the argument
printf '%s\t%s\n' \
	s_keys_menu '&s_keys_actions[i]' \
	s_multiplayer_keys_menu '&s_multiplayer_keys_actions[i]' \
	s_controller_buttons_menu '&s_controller_buttons_actions[i]' \
	s_rt_menu g s_amounts_menu g s_adv_menu g s_opt_menu l s_optres_menu a \
	s_opt_menu a s_opt_menu f > "$tmpd/special"
cut -f1,2 "$tmpd/stmts" | sort | uniq -d | grep -Fx -f "$tmpd/special" > "$tmpd/dup" || :
while IFS='	' read -r page arg; do
	echo "check-menu-audit: a second Menu_AddItem(&$page, $arg): its items would need no row; give it its own variable or name it in the check"
	bad=1
done < "$tmpd/dup"

# a helper: a function whose Menu_AddItem adds one of its parameters
while IFS='	' read -r page arg func isparam loc; do
	[ "$isparam" = 1 ] || continue
	case "$func|$page|$arg" in
	"OptAddAction|s_opt_menu|a"|"OptAddField|s_opt_menu|f") ;;
	*)
		echo "check-menu-audit: a helper the check does not know: $func adds its parameter $arg to $page ($loc); name it in the check"
		bad=1 ;;
	esac
done < "$tmpd/stmts"

# rt_controls and rt_tune: a line with a brace has one row's opener and its two strings
for t in rt_controls rt_tune; do
	awk -v name="$t" -v f="$dir/vidrules.c" '
	$0 ~ "^static const vidrt_control_t " name "\\[\\] = \\{" { on = 1; next }
	on && /^};/ { on = 0 }
	on {
		s = $0
		gsub(/\/\*.*\*\//, "", s)
		n = gsub(/\{/, "{", s)
		if (n > 1 || (n == 1 && s !~ /^[ \t]*\{ *"[^"]*", *"[^"]*"/)) {
			printf "check-menu-audit: a row of %s it cannot read (its strings must follow the brace on its line): %s:%d: %s\n", name, f, FNR, $0
		}
	}' "$dir/vidrules.c"
done > "$tmpd/rtbad"
if [ -s "$tmpd/rtbad" ]; then
	cat "$tmpd/rtbad"
	bad=1
fi

: > "$tmpd/code"
# addkeys PAGE: print PAGE/<label> for each label on standard input
addkeys() {
	while IFS= read -r l; do
		printf '%s/%s\n' "$1" "$l"
	done >> "$tmpd/code"
}

cut -f1,2 "$tmpd/stmts" | while IFS='	' read -r page arg; do
	case "$page|$arg" in
	"s_keys_menu|&s_keys_actions[i]")
		bindlabels bindnames | sed 's/^/bindnames:/' | addkeys "$page" ;;
	"s_multiplayer_keys_menu|&s_multiplayer_keys_actions[i]")
		bindlabels multiplayer_key_bindnames | sed 's/^/multiplayer_key_bindnames:/' | addkeys "$page" ;;
	"s_controller_buttons_menu|&s_controller_buttons_actions[i]")
		bindlabels controller_bindnames | sed 's/^/controller_bindnames:/' | addkeys "$page"
		bindlabels controller_alt_bindnames | sed 's/^/controller_alt_bindnames:/' | addkeys "$page" ;;
	"s_rt_menu|g" | "s_amounts_menu|g" | "s_adv_menu|g")
		case "$page" in
		s_rt_menu) place=VIDAT_RT ;;
		s_amounts_menu) place=VIDAT_AMOUNTS ;;
		*) place=VIDAT_ADVANCED ;;
		esac
		for t in rt_controls rt_tune; do
			rtlabels "$t" "$place" | sed "s/^/$t:/" | addkeys "$page"
		done ;;
	"s_opt_menu|l")
		strlabels opt_labels "$npri" | sed 's/^/opt_labels:/' | addkeys "$page" ;;
	"s_optres_menu|a")
		strlabels optres_labels | sed 's/^/optres_labels:/' | addkeys "$page" ;;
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

awk -F'|' '/^\|/ && $4 ~ /`/ && $7 ~ /read at start/ { print $4 }' "$table" > "$tmpd/atstart"
if [ -s "$tmpd/atstart" ]; then
	sed "s|^|check-menu-audit: an item in $table that needs the game to be quit: |" "$tmpd/atstart"
	bad=1
fi

# code FILE: its lines, without what strings and character constants hold and without comments
code() {
	sed -E "s/'(\\\\.|[^'\\\\])'/' '/g; s/\"(\\\\.|[^\"\\\\])*\"/\"\"/g" "$1" | awk '
	{
		s = $0
		out = ""
		while (s != "") {
			if (inc) {
				i = index(s, "*/")
				if (!i) { break }
				s = substr(s, i + 2)
				inc = 0
				continue
			}
			a = index(s, "/*")
			b = index(s, "//")
			if (b && (!a || b < a)) { s = substr(s, 1, b - 1); a = 0 }
			if (!a) { out = out s; break }
			out = out substr(s, 1, a - 1) " "
			s = substr(s, a + 2)
			inc = 1
		}
		print out
	}'
}

# the flags M_SetArmed alone may change, then each other change of one
armed='[A-Za-z_0-9]*[Aa]rmed[A-Za-z_0-9]*|menukeyitem_[A-Za-z_0-9]*'
: > "$tmpd/given"
: > "$tmpd/flags"
for f in "$dir"/*.c; do
	code "$f" > "$tmpd/code.c"
	grep -oE 'M_SetArmed ?\(&[A-Za-z_][A-Za-z_0-9]*' "$tmpd/code.c" | sed 's/^.*&//' >> "$tmpd/given" || :
	grep -E '^([A-Za-z_]|[[:space:]]+static[[:space:]])[^(]*[;=]' "$tmpd/code.c" | sed 's/=.*$//' | grep -oE "$armed" >> "$tmpd/flags" || :
done
if [ ! -s "$tmpd/given" ]; then
	echo "check-menu-audit: no flag is given to M_SetArmed in $dir: the rule about them holds nothing"
	bad=1
fi
flags=$(sort -u "$tmpd/given" "$tmpd/flags" | tr '\n' '|' | sed 's/|$//')
types='int|qboolean|bool|unsigned|char|short|long'
op='([-+*|&^]?=([^=]|$)|\+\+|--)'
name="((^|[^A-Za-z_0-9.>])(${flags:-armed})|(\\.|->)($armed|${flags:-armed}))"
for f in "$dir"/*.c; do
	code "$f" | sed -E "s/($types)[[:space:]]+(${flags:-armed})[[:space:]]*=/\1 =/" |
		grep -nE "$name[[:space:]]*$op|(\+\+|--)[[:space:]]*(${flags:-armed})([^A-Za-z_0-9]|\$)" > "$tmpd/unarmed" || :
	if [ -s "$tmpd/unarmed" ]; then
		sed "s|^|check-menu-audit: a flag changed without M_SetArmed, so a finger that was down before still acts: $f:|" "$tmpd/unarmed"
		bad=1
	fi
done

# the names the source knows as cvars: the literal first argument of a call
# whose name has "cvar" in it, and the rows of vidrules.c's tables
{
	grep -rhoE '[Cc]var[A-Za-z_]*\("[A-Za-z0-9_]+"' src "$dir" | sed 's/^.*("//; s/"$//'
	sed -n 's/^[[:space:]]*{ "\([a-z0-9_]*\)",.*/\1/p' "$dir/vidrules.c"
	awk 'BEGIN { for (i = 0; i < 9; i++) print "adr" i }'
} | sort -u > "$tmpd/cvars"
awk -F'|' '/^\|/ && $4 ~ /`/ && $7 !~ /^ not a setting/ {
	n = split($5, t, "`")
	for (i = 2; i <= n; i += 2) { split(t[i], w, " "); print w[1] }
}' "$table" | sort -u > "$tmpd/named"
comm -12 "$tmpd/named" "$tmpd/cvars" > "$tmpd/changed"
# TASK388: no setting lost: the list under this heading, against the rows
awk '/^## / { on = /^## Every setting that the pages could change before slice 5$/ } on && /^```/ { in_list = !in_list; next } on && in_list' \
	"$table" | tr -s ' ' '\n' | sort -u > "$tmpd/before"
if [ ! -s "$tmpd/before" ] || [ -n "$(comm -23 "$tmpd/before" "$tmpd/changed")" ]; then
	comm -23 "$tmpd/before" "$tmpd/changed" | sed "s|^|check-menu-audit: a setting that no row of $table changes any more: |"
	[ -s "$tmpd/before" ] || echo "check-menu-audit: $table has no list of the settings that the pages had"
	bad=1
fi
# TASK388: one setting, one row. A cvar that more than one row names fails, but for the rows that tworows lists
tworows() {
	for c in r_presentation r_rt_shadows r_rt_sun r_rt_ao r_rt_water r_rt_gunshadow r_rt_denoiser r_hdr r_metalfx \
		r_metalfx_scale r_retexturing r_md5 r_anisotropic; do
		echo "$c|s_video_menu/s_gfx_list|a preset sets it; its own row is another"
	done
	for c in r_rt_shadows r_rt_sun r_rt_ao r_rt_water r_rt_gunshadow; do
		echo "$c|s_video_menu/s_rt_list|the summary row of Video: it sets the five switches together"
	done
	for c in skill deathmatch coop; do
		echo "$c|s_game_menu/*|each skill of a new game writes its own value"
	done
	cat << 'EOF'
r_metalfx|s_video_menu/s_mfx_list|the summary row of Video: on or off; which scaler is on the page behind it
metal_colorspace|s_adv_menu/s_colorspace_list|on the platforms that have no page "HDR", which has it elsewhere
r_rt_sun_angles|s_amounts_menu/rt_tune:sun direction|the second of its two numbers
vid_preset_saved|s_video_menu/s_gfx_restore|the values from before a preset: "go back to" empties what the preset kept
r_mode|s_ask_menu/s_ask_no|the question after "apply" puts the old value back
vid_fullscreen|s_ask_menu/s_ask_no|the question after "apply" puts the old value back
dmflags|s_dmoptions_menu/*|each box is one bit of the number
skin|s_player_config_menu/s_player_skin_box|a model and its skin are the two halves of one name
optimize_rank|s_opt_menu/opt_labels:*|each row is one place of the ranking
optimize_target|s_opt_menu/s_opt_run|"run" starts with the target that its own row holds
joy_pitchspeed|s_joy_menu/s_joy_invertpitch_box|its sign; the speed is on Stick tuning
joy_sensitivity|s_options_menu/s_options_joy_box|in place of the slider, where the speeds of the sticks match none of its steps
EOF
}
tworows > "$tmpd/tworows"
awk -F'|' -v excf="$tmpd/tworows" -v cvf="$tmpd/changed" -v table="$table" '
BEGIN {
	while ((getline l < cvf) > 0) { known[l] = 1 }
	while ((getline l < excf) > 0) { split(l, e, "|"); ne++; ec[ne] = e[1]; ek[ne] = e[2]; if (e[3] == "") { print "check-menu-audit: an exception with no reason: " l } }
}
/^\|/ && $4 ~ /`/ && $7 !~ /^ not a setting/ {
	k = $4
	sub(/^[^`]*`/, "", k)
	sub(/`.*$/, "", k)
	n = split($5, t, "`")
	split("", seen)
	for (i = 2; i <= n; i += 2) {
		split(t[i], w, " ")
		if (!(w[1] in known) || (w[1] in seen)) { continue }
		seen[w[1]] = 1
		free = 0
		for (j = 1; j <= ne; j++) {
			p = ek[j]
			if (ec[j] == w[1] && (p == k || (sub(/\*$/, "", p) && index(k, p) == 1))) { free = used[j] = 1 }
		}
		if (!free) { rows[w[1]] = rows[w[1]] (count[w[1]]++ ? ", " : "") k }
	}
}
END {
	for (c in count) { if (count[c] > 1) { print "check-menu-audit: a setting with two rows in " table ": " c " (" rows[c] ")" } }
	for (j = 1; j <= ne; j++) { if (!used[j]) { print "check-menu-audit: an exception that no row of " table " needs: " ec[j] " in " ek[j] } }
}' "$table" | sort > "$tmpd/two"
if [ -s "$tmpd/two" ]; then
	cat "$tmpd/two"
	bad=1
fi
# a name that is no cvar is a command's; force is a word of one, rt_controls a table
{
	grep -rhoE '(Cmd_Add[A-Za-z]*\(|stricmp\(cmd, )"[a-z0-9_]+"' src | sed 's/"$//; s/^.*"//'
	printf '%s\n' force rt_controls
} | sort -u > "$tmpd/commands"
comm -23 "$tmpd/named" "$tmpd/cvars" | comm -23 - "$tmpd/commands" | grep -xE '[a-z0-9_]+' > "$tmpd/unknown" || :
if [ -s "$tmpd/unknown" ]; then
	sed "s|^|check-menu-audit: a name in $table that is neither a cvar nor a command: |" "$tmpd/unknown"
	bad=1
fi
# (paused is the menu's own, no item's)
grep -hoE '(Cvar_(Set|ForceSet)[A-Za-z]*\(|\.cvar = )"[A-Za-z0-9_]+"|(ItemWrite|M_FieldToCvar)\(.*, "[A-Za-z0-9_]+"' "$dir/menu.c" "$dir/videomenu.c" |
	sed 's/"$//; s/^.*"//' | sort -u | grep -vx paused | comm -23 - "$tmpd/changed" > "$tmpd/unnamed"
if [ -s "$tmpd/unnamed" ]; then
	sed "s|^|check-menu-audit: a cvar the menu writes that no row of $table names: |" "$tmpd/unnamed"
	bad=1
fi
# the manual: each entry's names, with 1 when it or its section's head says when
awk '
function flush(  h, i) {
	i = index(e, "**:")
	h = i ? substr(e, 1, i + 1) : ""
	while (match(h, /\*\*[A-Za-z0-9_]+\*\*/)) {
		print substr(h, RSTART + 2, RLENGTH - 4) "\t" (sect || e ~ says)
		h = substr(h, RSTART + RLENGTH)
	}
	if (!i && e ~ /In the menu each setting of this section that the menu has applies /) { sect = 1 }
	e = ""
}
BEGIN { says = "In the menu it applies |In the video menu it waits for |[Aa]pplies from the next frame|by itself when the page is left" }
/^#/ { flush(); sect = 0; next }
/^(\* |  [-*] )\*\*/ { flush() }
{ sub(/^ +/, ""); e = e " " $0 }
END { flush() }' "$manual" > "$tmpd/entries"
while IFS= read -r c; do
	case $(awk -F'\t' -v c="$c" '$1 == c { s = s $2 } END { print s }' "$tmpd/entries") in
	'') echo "check-menu-audit: a menu setting with no entry in $manual: $c" ;;
	*1*) continue ;;
	*) echo "check-menu-audit: an entry in $manual that does not say when the menu's change applies: $c" ;;
	esac
	bad=1
done < "$tmpd/changed"

# TASK391: strings_of FILE...: each string of the files, "file:line<TAB>string", but for those of comments, of what the
# console prints and of _Static_assert
strings_of() {
	awk '
	function code(t,   part, n) { n = split(t, part, /[;{}]/); if (n) { stmt = (n > 1 ? "" : stmt) part[n] } }
	FNR == 1 { inc = 0; stmt = "" }
	/^[ \t]*#[ \t]*define/ { stmt = "" }
	{
		s = $0
		while (s != "") {
			if (inc) {
				i = index(s, "*/")
				if (!i) { break }
				s = substr(s, i + 2)
				inc = 0
				continue
			}
			if (!match(s, /\/\*|\/\/|"|\047/)) { code(s); break }
			b = substr(s, 1, RSTART - 1)
			t = substr(s, RSTART, RLENGTH)
			s = substr(s, RSTART + RLENGTH)
			code(b)
			if (t == "/*") { inc = 1; continue }
			if (t == "//") { break }
			if (!match(s, (t == "\"") ? "^([^\"\\\\]|\\\\.)*\"" : "^([^\047\\\\]|\\\\.)*\047")) { break }
			if (t == "\"" && stmt !~ /(Com_D?Printf|Com_Error|_Static_assert)[ \t]*\(/) {
				printf "%s:%d\t%s\n", FILENAME, FNR, substr(s, 1, RLENGTH - 1)
			}
			s = substr(s, RLENGTH + 1)
		}
		stmt = stmt " "
	}' "$@"
}
# the strings with a retired word that may stay: file, string, reason
wordsok() {
	cat << 'EOF'
videomenu.c|\nThe graphics preset stays.|a graphics preset
videomenu.c|your own settings; no preset chosen|a graphics preset
videomenu.c|graphics preset|a graphics preset
videomenu.c|no preset was chosen yet|a graphics preset
videomenu.c|your values from before the preset|a graphics preset
videomenu.c|choose a preset first|a graphics preset
videomenu.c|this preset draws at full size|a graphics preset
vidrules.c|unknown preset|a graphics preset
vidrules.c|presets are Metal renderer settings|a graphics preset
vidrules.h|preset=|the first word of the cvar vid_preset_saved
videomenu.c|B: preset |what the label in r_rt_ab begins with; read, not drawn
videomenu.c|rt_ab stock\n|a command
optimize.h|rt resolution hdr upscale denoise presentation|the words of optimize_rank
optsearch.c|presentation|a word of optimize_rank
optsearch.c|set by the presentation|the report that the console prints
optsearch.c|Stock|the report
optsearch.c|Enhanced|the report
optsearch.c|presentation: not turned (%s; r_presentation needs a vid_restart)|the report
optsearch.c| (%s); Stock would let the search try it|the report
optsearch.c|limit: every ranked setting is at its cheapest; the cost left is the stock raster at this output |the report
rtpreset.c|// rt preset %s: |the first line of a set's file
rtpreset.c|preset |the label in r_rt_ab, which the console prints too
rtpreset.c|stock|the same, and the word of the command rt_ab
EOF
}
wordsok > "$tmpd/wordsok"
{
	find src/client \( -path src/client/refresh -o -path src/client/menu \) -prune -o -name '*.[chm]' -print
	find "$dir" -name '*.[ch]'
} | sort -u > "$tmpd/wordfiles"
while IFS= read -r f; do
	strings_of "$f"
done < "$tmpd/wordfiles" > "$tmpd/strings"
nstrings=$(wc -l < "$tmpd/strings" | tr -d ' ')
if [ "$nstrings" -lt 3000 ]; then
	echo "check-menu-audit: only $nstrings strings read in src/client: the rule about the words holds nothing"
	bad=1
fi
awk -v okf="$tmpd/wordsok" '
BEGIN {
	while ((getline l < okf) > 0) {
		i = index(l, "|"); f = substr(l, 1, i - 1); l = substr(l, i + 1)
		match(l, /\|[^|]*$/)
		n++; key[n] = f "\t" substr(l, 1, RSTART - 1); ok[key[n]] = 1
	}
}
{
	i = index($0, "\t")
	at = substr($0, 1, i - 1); text = substr($0, i + 1)
	low = " " tolower(text) " "
	gsub(/\\[nt]/, " ", low)
	gsub(/presets\/rt-/, " ", low)	# the files of the sets
	if (low !~ /[^a-z_](presets?|presentations?|enhanced|stock)[^a-z_]/) { next }
	base = at; sub(/:[0-9]*$/, "", base); sub(/^.*\//, "", base)
	k = base "\t" text
	if (k in ok) { used[k] = 1; next }
	print "check-menu-audit: a retired word in a text of the menus: " at ": \"" text "\""
}
END { for (j = 1; j <= n; j++) { if (!(key[j] in used)) { print "check-menu-audit: a text in wordsok that no source has: " key[j] } } }
' "$tmpd/strings" > "$tmpd/words"
if [ -s "$tmpd/words" ]; then
	cat "$tmpd/words"
	bad=1
fi

# selfrun FILE TEXT: this check on a copy of the sources with TEXT appended to FILE; its status in rc
selfrun() {
	rm -rf "${tmpd:?}/self"
	cp -RL "$dir" "${tmpd:?}/self"
	cat "$dir/$1" > "${tmpd:?}/self.tmp"
	rm -f "${tmpd:?}/self/$1"
	cat "${tmpd:?}/self.tmp" > "${tmpd:?}/self/$1"
	printf '%s\n' "$2" >> "${tmpd:?}/self/$1"
	rc=0
	MENU_AUDIT_SELFTEST="child-$$" sh tests/check-menu-audit.sh "$tmpd/self" "$selftab" "$selfman" > "${tmpd:?}/self.out" 2>&1 || rc=$?
}

# selfcase NAME FILE TEXT MESSAGE: a copy of the sources with TEXT appended
# to FILE must fail with MESSAGE
nself=0
selfman=$manual
selftab=$table
selfcase() {
	selfrun "$2" "$3"
	if [ "$rc" -ne 1 ] || ! grep -qF "$4" "$tmpd/self.out"; then
		echo "check-menu-audit: self-test $1 did not fail with: $4 (rc $rc)"
		sed 's/^/  | /' "$tmpd/self.out"
		bad=1
	fi
	nself=$((nself + 1))
}
if [ "${MENU_AUDIT_SELFTEST:-}" != "child-$PPID" ]; then
	nl='
'
	selfcase second-pair videomenu.c "${nl}static void${nl}AuditSelfSecond(void)${nl}{${nl}	menuaction_s *a = &s_opt_more[0];${nl}${nl}	Menu_AddItem(&s_opt_menu, (void *)a);${nl}}" \
		'a second Menu_AddItem(&s_opt_menu, a)'
	selfcase new-helper videomenu.c "${nl}static void${nl}TuneAddSlider(menuaction_s *x, int y)${nl}{${nl}	Menu_AddItem(&s_adv_menu, (void *)x);${nl}}" \
		'a helper the check does not know: TuneAddSlider adds its parameter x'
	selfcase space videomenu.c "${nl}static void${nl}AuditSelfSpace(void)${nl}{${nl}	Menu_AddItem (&s_video_menu, (void *)&s_new_box);${nl}}" \
		'not a Menu_AddItem statement or helper call it can read'
	selfcase cast videomenu.c "${nl}static void${nl}AuditSelfCast(menuaction_s *a, int y)${nl}{${nl}	Menu_AddItem(&s_video_menu, (void*)a);${nl}}" \
		'a helper the check does not know: AuditSelfCast adds its parameter a'
	unarmed='a flag changed without M_SetArmed'
	selfcase armed-flag videomenu.c "${nl}static int s_self_armed;${nl}${nl}static void${nl}AuditSelfArm(void *unused)${nl}{${nl}	s_self_armed = 1;${nl}}" \
		"$unarmed"
	selfcase question-flag menu.c "${nl}static void${nl}AuditSelfAsk(void)${nl}{${nl}	menukeyitem_delete = true;${nl}}" \
		"$unarmed"
	selfcase flag-of-another-name videomenu.c "${nl}static int s_self_sure;${nl}${nl}static void${nl}AuditSelfSure(void *unused)${nl}{${nl}	M_SetArmed(&s_self_sure, 1);${nl}	s_self_sure ^= 1;${nl}}" \
		"$unarmed"
	selfcase armed-member videomenu.c "${nl}static void${nl}AuditSelfMember(selfpage_t *p)${nl}{${nl}	p->armed++;${nl}}" \
		"$unarmed"

	selfcase unnamed-cvar menu.c "${nl}static void${nl}AuditSelfWrite(void *unused)${nl}{${nl}	Cvar_SetValueByPlayer(\"self_new_cvar\", 1);${nl}}" \
		"a cvar the menu writes that no row of $table names: self_new_cvar"
	selftab=$tmpd/self-audit.md
	sed 's/`r_rt_ao_range`/`r_rt_ao_rangee`/' "$table" > "$selftab"
	selfcase unknown-name menu.c "" "a name in $selftab that is neither a cvar nor a command: r_rt_ao_rangee"
	# TASK388: a second row for a setting, one of them the row that slice 5 took off "Render options"; an exception with no row
	awk -F'|' -v OFS='|' '$4 ~ /`s_video_menu\/s_hdr_list`/ { $5 = " `r_hdr`, `r_rt_ao_rays` " } { print }' "$table" > "$selftab"
	selfcase two-rows menu.c "" "a setting with two rows in $selftab: r_rt_ao_rays ("
	awk -F'|' -v OFS='|' '$4 ~ /`s_video_menu\/s_hdr_list`/ { $5 = " `r_hdr`, `r_rt_sun` " } { print }' "$table" > "$selftab"
	selfcase two-rows-beside-the-exceptions menu.c "" "a setting with two rows in $selftab: r_rt_sun ("
	awk -F'|' -v OFS='|' '$4 ~ /`s_player_config_menu\/s_player_skin_box`/ { gsub(/`skin/, "`name", $5) } { print }' "$table" > "$selftab"
	selfcase exception-with-no-row menu.c "" "an exception that no row of $selftab needs: skin in s_player_config_menu/s_player_skin_box"
	sed 's/`r_rt_flatlight`/`rt_ab`/' "$table" > "$selftab"
	selfcase setting-lost menu.c "" "a setting that no row of $selftab changes any more: r_rt_flatlight"
	awk -F'|' -v OFS='|' '$4 ~ /`s_options_menu\/s_options_touch_box`/ { $7 = " read at start " } { print }' "$table" > "$selftab"
	selfcase read-at-start menu.c "" "an item in $selftab that needs the game to be quit:  \`s_options_menu/s_options_touch_box"
	selftab=$table
	# TASK391: a retired word in each kind of text
	word='a retired word in a text of the menus: '
	selfcase word-name videomenu.c "${nl}static void${nl}AuditSelfName(void)${nl}{${nl}	s_tune_name.generic.name = \"preset name\";${nl}}" "$word"
	selfcase word-value menu.c "${nl}static const char *self_names[] = { \"off\", \"Enhanced\", NULL };" "$word"
	selfcase word-help vidrules.c "${nl}static vidrule_t${nl}AuditSelfHelp(void)${nl}{${nl}	return (vidrule_t){ 1, /* a comment */${nl}		\"compares with the stock look\" };${nl}}" "$word"
	selfcase word-title menu.c "${nl}static void${nl}AuditSelfTitle(void)${nl}{${nl}	s_joy_menu.title = \"Presentation\";${nl}}" "$word"
	selfcase word-built videomenu.c "${nl}static void${nl}AuditSelfBuilt(char *t, size_t n, int on)${nl}{${nl}	Com_Printf(\"x\"); snprintf(t, n, \"%s\\npreset: %s\", \"a\", on ? \"b\" : \"c\");${nl}}" "$word"
	selfcase word-box videomenu.c "${nl}static void${nl}AuditSelfBox(void)${nl}{${nl}	Say(\"The presets are gone.\", \"\");${nl}}" "$word"
	selfcase word-header header/vidrules.h "${nl}#define SELF_ARMED \"presets: select again\"" "$word"
	selfman=$tmpd/self.md
	sed 's/^\* \*\*fov\*\*:/* fov:/' "$manual" > "$selfman"
	selfcase no-entry menu.c "" "a menu setting with no entry in $selfman: fov"
	awk '/^\* \*\*/ { on = /^\* \*\*crosshair\*\*:/ } !(on && /In the menu it applies/)' "$manual" > "$selfman"
	selfcase no-statement menu.c "" "an entry in $selfman that does not say when the menu's change applies: crosshair"
	# r_vsync is behind the Audio section, whose head must not speak for it
	awk '/^\* \*\*/ { on = /^\* \*\*r_vsync\*\*:/ } !(on && /In the menu it applies/)' "$manual" > "$selfman"
	selfcase no-statement-after-section menu.c "" "an entry in $selfman that does not say when the menu's change applies: r_vsync"
	selfman=$manual

	# correct code about such flags passes, where the sources do
	selfrun videomenu.c "${nl}static int s_self_armed = 0;${nl}${nl}static int${nl}AuditSelfReads(const selfpage_t *p)${nl}{${nl}	int armed;${nl}	const int was_armed = s_opt_armed; /* armed = 1 */${nl}${nl}	/* s_opt_armed = 1 is${nl}	   s_opt_armed = 2 */${nl}	armed = s_opt_armed == 1 || s_self_armed != 0 || p->armed >= 2; // s_opt_armed = 1${nl}	Com_Printf(\"a preset\", /* the stock */${nl}		\"Enhanced\");${nl}	Com_Printf(\"s_opt_armed = %d, \\\"%c\\\"\", s_opt_armed, '\"');${nl}	M_SetArmed(&s_self_armed, armed);${nl}	return armed && was_armed;${nl}}"
	if [ "$bad" -eq 0 ] && [ "$rc" -ne 0 ]; then
		echo "check-menu-audit: self-test armed-reads: correct code was refused (rc $rc)"
		sed 's/^/  | /' "$tmpd/self.out"
		bad=1
	fi
fi

if [ "$bad" -ne 0 ]; then
	echo "check-menu-audit: FAIL"
	exit 1
fi
echo "check-menu-audit: ok, $(wc -l < "$tmpd/code.s" | tr -d ' ') menu items, each with one row; $(wc -l < "$tmpd/changed" | tr -d ' ') cvars, each with an entry that says when it applies; $(sort -u "$tmpd/given" | wc -l | tr -d ' ') flags changed by M_SetArmed alone; $nstrings strings without a retired word; $nself self-tests refused"
_ok=1
