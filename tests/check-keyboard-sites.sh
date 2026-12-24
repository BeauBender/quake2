#!/bin/sh
# Invariant (FIX162): the call sites in src/client/cl_keyboard.c that FIX156
# and the key-index fix made safe stay safe. The unit suite does not link
# cl_keyboard.c (it needs the input, menu and video layers; only
# tests/unit/test_cbuf_lines.c includes it), so the sites are
# held here, as source rules over the real file. Each rule reads a
# comment-stripped, whitespace-collapsed copy, so a reformat passes and a
# revert fails:
#
#  1. no Cbuf_AddText( or Cbuf_AddLine( keybindings[ ... ) anywhere in the file, and Key_Event
#     queues bound text only through Key_AddBindingText (the three calls the
#     file has today are counted, three are required; each queues a whole
#     line, FIX487), with no
#     Cbuf_AddText or Cbuf_AddLine on kb, cmd or keybindings;
#  2. Key_WriteBindings calls Key_WriteBindingLines(f) and writes no bind
#     line itself (no keybindings, no "bind literal, no Key_KeynumToString);
#  3. Key_Unbindall_f calls Key_UnbindAll();
#  4. Key_StringToKeynum's single-character return casts to unsigned char;
#  5. Key_Bind_f and Key_Unbind_f each refuse a key number below 0 or at
#     K_LAST and above;
#  6. the controller autobind (FIX383): Key_PadAutoBind's first statement
#     leaves the fill pending and returns while server text runs, and only
#     then calls Key_PadDefaultsFill(physical) (keybind.c, unit-tested), as
#     its last statement and under no condition (TASK344);
#     Key_PadAutoBindPending's first statement returns while server text
#     runs;
#  7. the iOS first start (TASK342): Key_DefaultPadBinds, compiled only
#     under TARGET_OS_IPHONE and so reached by no unit test. Every test reads
#     the whole body, with each string and character literal emptied (the
#     string "config.cfg" alone is kept):
#     - it is #if defined(__APPLE__) && TARGET_OS_IPHONE, declarations only
#       (names, * and commas: no =, call or other operator), then
#       if (done) { return; }, the rest, #endif;
#       no other # is in the body (no #ifdef, #if 0 or #define);
#     - that if and that return are its only if and return; it has no else,
#       switch, case, ?, goto, for, while or do, and no PadMap_Default call;
#     - the statements have_config = FS_LoadFile("config.cfg", NULL) >= 0;,
#       C = PadMap_TouchKeys(&P); and done = true; are each in it once, as
#       is Key_PadDefaultsWrite(P, C, PADDEF_FIRST_START, have_config);
#       (keybind.c, unit-tested), the one Key_PadDefaultsWrite in the body;
#       P and C are read from the body, differ, and neither is
#       have_config or done; the have_config statement comes before the
#       count, and the count before the call;
#     - outside those four statements nothing writes have_config, done, P or
#       C: no =, compound assignment, ++ or -- (either side), and no &.
#     What a text rule cannot hold is left to review: a block that shadows
#     one of the names, a call that never returns (Com_Error) before the
#     write, a call through a function pointer, and a macro defined outside
#     the body;
#
#  8. the whole tree under src (FIX418): PadMap_Default, PadMap_DefaultFor,
#     Key_SetBinding and Key_PadDefaultsWrite are named only in the files and
#     functions listed at tree() below. So a loop of its own in sdl3.c, which
#     no rule above reads, is refused. One of those functions is held as rule
#     6 holds Key_PadAutoBind: KeyPreset_Apply (keypreset.c) first returns 0
#     while server text runs. Its opening text, up to that return, is held
#     word for word, so another way to write the same test is refused too.
#
# It then copies the file, reverts each site in the copy, and requires the
# rules to refuse every copy; the number of mutants is printed.
#
# Usage: tests/check-keyboard-sites.sh [file]
# With a file, rules 1 to 7 read that file; rule 8 and the mutants do not run.
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

src=${1:-src/client/cl_keyboard.c}

if [ ! -f "$src" ]; then
	echo "check-keyboard-sites: $src is missing"
	exit 1
fi

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/kbsites.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

# strip FILE: the file with comments removed, line by line
strip() {
	awk '
	{
		line = $0
		n = length(line)
		out = ""
		i = 1
		while (i <= n) {
			c = substr(line, i, 1)
			if (incom) {
				if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
			} else if (c == "\"" || c == "\047") {
				# a string or character literal: kept, and no comment opens in it
				q = c; out = out c; i++
				while (i <= n) {
					d = substr(line, i, 1)
					out = out d
					if (d == "\\") { out = out substr(line, i + 1, 1); i += 2; continue }
					i++
					if (d == q) break
				}
			} else if (substr(line, i, 2) == "//") {
				# a line comment: the rest of the line goes, before any /* in it
				i = n + 1
			} else if (substr(line, i, 2) == "/*") {
				out = out " "; incom = 1; i += 2
			} else {
				out = out c; i++
			}
		}
		print out
	}' "$1"
}

# flat FILE: the file with comments removed and every run of white space a
# single space, as one line
flat() {
	strip "$1" | tr '\n\t' '  ' | sed 's/  */ /g'
}

# body FILE NAME: the flattened body of the function NAME, which starts at a
# line "NAME(" in column 0 and ends at the next line "}" in column 0
body() {
	awk -v n="$2" '
	index($0, n "(") == 1 { on = 1 }
	on { print }
	on && /^}/ { exit }' "$1" > "${tmpd:?}/body"
	flat "${tmpd:?}/body"
}

# blank: stdin with every string and character literal emptied to "" or '',
# except the string "config.cfg", which is kept
blank() {
	awk '
	{
		s = $0
		n = length(s)
		out = ""
		i = 1
		while (i <= n) {
			c = substr(s, i, 1)
			if (c == "\"" || c == "\047") {
				lit = ""
				j = i + 1
				while (j <= n && substr(s, j, 1) != c) {
					if (substr(s, j, 1) == "\\") { lit = lit substr(s, j, 2); j += 2 } else { lit = lit substr(s, j, 1); j++ }
				}
				if (c == "\"" && lit == "config.cfg") { out = out c lit c } else { out = out c c }
				i = j + 1
			} else {
				out = out c; i++
			}
		}
		print out
	}'
}

# Rule 8 (FIX418): the whole source tree, not three bodies. The controller's
# default bindings go only through the consent-guarded writers. Paths are
# whole, so a file or a function of the same name elsewhere is not listed:
#  - PadMap_Default is named only in src/client/input/padmap.c, its header
#    header/padmap.h and src/client/keybind.c;
#  - PadMap_DefaultFor only in those, and in src/client/input/keypreset.c
#    inside the reader KeyPreset_Target;
#  - Key_SetBinding only inside Key_Bind_f of src/client/cl_keyboard.c,
#    Key_ClearForPlayer, Key_UnbindAll and Key_PadDefaultsWrite of
#    src/client/keybind.c and KeyPreset_Apply of keypreset.c, besides
#    "void Key_SetBinding" in keybind.c (the definition) and in
#    src/client/header/keyboard.h (the prototype);
#  - Key_PadDefaultsWrite only inside its callers Key_DefaultPadBinds of
#    cl_keyboard.c, Key_PadDefaultsFill of keybind.c and KeyPreset_Apply,
#    besides its definition and prototype in the same two files.
# The name alone counts, called or not, so the layout of a use does not
# matter. A function is the name before the ( ) that a { at file scope
# follows, up to the brace that closes it; a preprocessor directive is in no
# function. A string literal that names a symbol is taken for a use, which
# fails closed. A file whose braces or parentheses do not balance, a search
# that finds no file and one that fails are each refused.
# tree DIR: reads DIR/src, prints a line per use out of place, returns 1 if any
tree() {
	gst=0
	grep -rlE 'PadMap_Default|Key_SetBinding|Key_PadDefaultsWrite' "$1/src" > "${tmpd:?}/tree.list" || gst=$?
	if [ "$gst" -gt 1 ]; then
		echo "check-keyboard-sites: src could not be searched (grep status $gst)"
		return 1
	fi
	if [ ! -s "${tmpd:?}/tree.list" ]; then
		echo "check-keyboard-sites: no file under src names PadMap_Default, Key_SetBinding or Key_PadDefaultsWrite"
		return 1
	fi
	while IFS= read -r tf; do
		{ strip "$tf" > "${tmpd:?}/tree.src" && awk -v path="${tf#"$1"/}" '
		function use(sym) {
			print path ":" NR ": " sym " used in " (pp ? "a preprocessor line" : fn == "" ? "no function" : fn)
		}
		BEGIN {
			kb = "src/client/keybind.c"
			table = path == kb || path == "src/client/input/padmap.c" || path == "src/client/input/header/padmap.h"
			decl = path == kb || path == "src/client/header/keyboard.h"
			reader["src/client/input/keypreset.c:KeyPreset_Target"]
			writer["src/client/cl_keyboard.c:Key_Bind_f"]
			writer[kb ":Key_ClearForPlayer"]
			writer[kb ":Key_UnbindAll"]
			writer[kb ":Key_PadDefaultsWrite"]
			writer["src/client/input/keypreset.c:KeyPreset_Apply"]
			caller["src/client/cl_keyboard.c:Key_DefaultPadBinds"]
			caller[kb ":Key_PadDefaultsFill"]
			caller["src/client/input/keypreset.c:KeyPreset_Apply"]
		}
		{
			pp = cont || /^[ \t]*#/
			cont = pp && /\\[ \t\r]*$/
			s = $0
			# a token: a name, a literal, or any other character
			while (match(s, /[A-Za-z_][A-Za-z0-9_]*|"([^"\\]|\\.)*"|\047([^\047\\]|\\.)*\047|[^ \t\r]/)) {
				t = substr(s, RSTART, RLENGTH)
				s = substr(s, RSTART + RLENGTH)
				at = pp ? "" : path ":" fn
				if (t ~ /(^|[^A-Za-z0-9_])PadMap_Default([^A-Za-z0-9_]|$)/ && !table) use("PadMap_Default")
				if (t ~ /(^|[^A-Za-z0-9_])PadMap_DefaultFor([^A-Za-z0-9_]|$)/ && !table && !(at in reader)) use("PadMap_DefaultFor")
				if (t ~ /(^|[^A-Za-z0-9_])Key_SetBinding([^A-Za-z0-9_]|$)/ && !(at in writer) \
				    && (!decl || prev != "void")) use("Key_SetBinding")
				if (t ~ /(^|[^A-Za-z0-9_])Key_PadDefaultsWrite([^A-Za-z0-9_]|$)/ && !(at in caller) \
				    && (!decl || prev != "void")) use("Key_PadDefaultsWrite")
				if (pp) continue
				if (t == "(") { if (!par) cand = prev; par++ }
				else if (t == ")") par--
				else if (t == "{") { if (!depth) fn = (prev == ")") ? cand : ""; depth++ }
				else if (t == "}") { depth--; if (!depth) fn = "" }
				prev = t
			}
		}
		END { if (depth || par) print path ":" NR ": its braces or parentheses do not balance, so no function is known" }
		' "${tmpd:?}/tree.src"; } || echo "$tf could not be read"
		if [ "${tf#"$1"/}" = src/client/input/keypreset.c ] && ! body "${tmpd:?}/tree.src" KeyPreset_Apply |
			grep -qE '^KeyPreset_Apply ?\( ?keyplan_t ?\* ?plan ?\) ?\{ ?keychange_t ?\* ?c ?; ?if ?\( ?Cbuf_ExecutingServerText ?\( ?\) ?\|\| ?plan->applied ?\) ?\{ ?return 0 ?; ?\}'; then
			echo "${tf#"$1"/}: KeyPreset_Apply does not first return 0 under server text, in the opening text held word for word"
		fi
	done < "${tmpd:?}/tree.list" > "${tmpd:?}/tree.out" || {
		echo "check-keyboard-sites: rule 8 could not open its list of files or its result"
		return 1
	}
	if [ -s "${tmpd:?}/tree.out" ]; then
		sed 's/^/check-keyboard-sites: /' "${tmpd:?}/tree.out"
		return 1
	fi
	return 0
}

check() { # file: prints a line per broken rule, returns 1 if any
	f=$1
	bad=0
	whole=$(flat "$f")

	if printf '%s' "$whole" | grep -qE 'Cbuf_Add(Text|Line) ?\( ?keybindings ?\['; then
		echo "check-keyboard-sites: $f queues keybindings[] with Cbuf_AddText or Cbuf_AddLine"
		bad=1
	fi

	b=$(body "$f" Key_Event)
	if [ -z "$b" ]; then
		echo "check-keyboard-sites: Key_Event is not found in $f"
		bad=1
	else
		n=$(printf '%s' "$b" | grep -oE 'Key_AddBindingText ?\(' | wc -l | tr -d ' ')
		if [ "$n" -lt 3 ]; then
			echo "check-keyboard-sites: Key_Event has $n Key_AddBindingText calls, wants 3 or more"
			bad=1
		fi
		k=$(printf '%s' "$b" | grep -oE 'Key_AddBindingText ?\( ?key ?,' | wc -l | tr -d ' ')
		if [ "$k" != "$n" ]; then
			echo "check-keyboard-sites: a Key_AddBindingText call in Key_Event does not take key first ($k of $n do)"
			bad=1
		fi
		if printf '%s' "$b" | grep -qE 'Cbuf_Add(Text|Line) ?\( ?(kb|cmd|keybindings)'; then
			echo "check-keyboard-sites: Key_Event queues bound text with Cbuf_AddText or Cbuf_AddLine"
			bad=1
		fi
	fi

	b=$(body "$f" Key_WriteBindings)
	if ! printf '%s' "$b" | grep -qE 'Key_WriteBindingLines ?\( ?f ?\)'; then
		echo "check-keyboard-sites: Key_WriteBindings does not call Key_WriteBindingLines(f)"
		bad=1
	fi
	if printf '%s' "$b" | grep -qE 'keybindings|"bind|Key_KeynumToString'; then
		echo "check-keyboard-sites: Key_WriteBindings writes a bind line itself"
		bad=1
	fi

	b=$(body "$f" Key_Unbindall_f)
	if ! printf '%s' "$b" | grep -qE 'Key_UnbindAll ?\( ?\) ?;'; then
		echo "check-keyboard-sites: Key_Unbindall_f does not call Key_UnbindAll()"
		bad=1
	fi

	b=$(body "$f" Key_StringToKeynum)
	if ! printf '%s' "$b" | grep -qE 'if ?\( ?! ?str ?\[ ?1 ?\] ?\) ?\{ ?return ?\( ?unsigned char ?\) ?str ?\[ ?0 ?\] ?; ?\}'; then
		echo "check-keyboard-sites: Key_StringToKeynum's single-character return is not cast to unsigned char"
		bad=1
	fi

	for fn in Key_Bind_f Key_Unbind_f; do
		b=$(body "$f" "$fn")
		# the block is one Com_Printf statement, then an unconditional return;
		if ! printf '%s' "$b" | grep -qE 'if ?\( ?\(? ?b ?< ?0 ?\)? ?\|\| ?\(? ?b ?>= ?K_LAST ?\)? ?\) ?\{ ?Com_Printf ?\([^;{}]*\) ?; ?return ?; ?\}'; then
			echo "check-keyboard-sites: $fn does not refuse a key number below 0 or at K_LAST and above with one Com_Printf and an unconditional return"
			bad=1
		fi
	done

	b=$(body "$f" Key_PadAutoBind)
	if ! printf '%s' "$b" | grep -qE '^Key_PadAutoBind ?\( ?qboolean physical ?\) ?\{ ?if ?\( ?Cbuf_ExecutingServerText ?\( ?\) ?\) ?\{ ?pad_autobind_pending ?= ?true ?; ?return ?; ?\}'; then
		echo "check-keyboard-sites: Key_PadAutoBind does not first defer and return under server text"
		bad=1
	fi
	# the fill is the body's last statement, after a ';' or a '}', so no
	# condition (an 'if (0)', say) or other block holds it
	if ! printf '%s' "$b" | grep -qE '[;}] ?Key_PadDefaultsFill ?\( ?physical ?\) ?; ?\} ?$'; then
		echo "check-keyboard-sites: Key_PadAutoBind does not end with an unconditional Key_PadDefaultsFill(physical)"
		bad=1
	fi

	b=$(body "$f" Key_PadAutoBindPending)
	if ! printf '%s' "$b" | grep -qE '^Key_PadAutoBindPending ?\([^)]*\) ?\{ ?if ?\( ?! ?pad_autobind_pending ?\|\| ?Cbuf_ExecutingServerText ?\( ?\) ?\) ?\{ ?return ?; ?\}'; then
		echo "check-keyboard-sites: Key_PadAutoBindPending does not first return under server text"
		bad=1
	fi

	# rule 7: every test below reads the whole body, with each string and
	# character literal emptied ("config.cfg" alone is kept), so text in a
	# literal is never taken for code
	t=$(body "$f" Key_DefaultPadBinds | blank)
	id='[A-Za-z_][A-Za-z0-9_]*'
	# the head: the #if, declarations alone (no =, call or operator), then
	# the one guard; the tail: the #endif; no other # anywhere in the body
	if ! printf '%s' "$t" | grep -qE '^Key_DefaultPadBinds ?\( ?void ?\) ?\{ ?#if defined ?\( ?__APPLE__ ?\) ?&& ?TARGET_OS_IPHONE ( ?[A-Za-z_][A-Za-z0-9_ ,*]*;)* ?if ?\( ?done ?\) ?\{ ?return ?; ?\}' ||
		! printf '%s' "$t" | grep -qE '#endif ?\} ?$' ||
		[ "$(printf '%s' "$t" | grep -oE '#' | wc -l | tr -d ' ')" != 2 ]; then
		echo "check-keyboard-sites: Key_DefaultPadBinds is not #if TARGET_OS_IPHONE, declarations, if (done) { return; }, then the rest and #endif, with no other preprocessor directive"
		bad=1
	fi
	# the guard's if and return are the only ones (#if and #endif are not if)
	if [ "$(printf '%s' "$t" | grep -oE '(^|[^A-Za-z0-9_#])if([^A-Za-z0-9_]|$)' | wc -l | tr -d ' ')" != 1 ] ||
		[ "$(printf '%s' "$t" | grep -oE '(^|[^A-Za-z0-9_])return([^A-Za-z0-9_]|$)' | wc -l | tr -d ' ')" != 1 ] ||
		printf '%s' "$t" | grep -qE '(^|[^A-Za-z0-9_])(else|switch|case|goto)([^A-Za-z0-9_]|$)|\?'; then
		echo "check-keyboard-sites: Key_DefaultPadBinds has an if, else, switch, case, ?, goto or return besides its leading if (done) { return; }"
		bad=1
	fi
	if printf '%s' "$t" | grep -qE '(^|[^A-Za-z0-9_])(for|while|do)([^A-Za-z0-9_]|$)|PadMap_Default ?\('; then
		echo "check-keyboard-sites: Key_DefaultPadBinds has a loop of its own or a PadMap_Default call"
		bad=1
	fi
	# the names are read from the body, not fixed: the list pointer and
	# its count are whatever PadMap_TouchKeys's statement names
	names=$(printf '%s' "$t" | sed -nE "s/.*[;{}] ?($id) ?= ?PadMap_TouchKeys ?\\( ?& ?($id) ?\\) ?;.*/\\1 \\2/p")
	nk=${names%% *}
	kp=${names##* }
	cfgre='([;{}]) ?have_config ?= ?FS_LoadFile ?\( ?"config.cfg" ?, ?NULL ?\) ?>= ?0 ?;'
	cntre="([;{}]) ?$nk ?= ?PadMap_TouchKeys ?\\( ?& ?$kp ?\\) ?;"
	callre="([;{}]) ?Key_PadDefaultsWrite ?\\( ?$kp ?, ?$nk ?, ?PADDEF_FIRST_START ?, ?have_config ?\\) ?;"
	donere='([;{}]) ?done ?= ?true ?;'
	# nstmt RE: how many times the statement RE is in the body
	nstmt() {
		printf '%s' "$t" | grep -oE "$1" | wc -l | tr -d ' '
	}
	# soff RE: the offset of the statement RE in the body
	soff() {
		printf '%s' "$t" | grep -boE "$1" | head -n 1 | cut -d: -f1
	}
	# the body less the four statements; nothing in it may write a name
	# they hold (=, +=, <<= and so on, not ==; ++ or --, either side; or
	# its address taken with &)
	r=$(printf '%s' "$t" | sed -E -e "s/$cfgre/\\1/" -e "s/$cntre/\\1/" -e "s/$callre/\\1/" -e "s/$donere/\\1/")
	nwrite() {
		printf '%s' "$r" | grep -oE "(^|[^A-Za-z0-9_.>])$1 ?([-+*/%&|^]|<<|>>)?= ?([^=]|\$)|(\\+\\+|--) ?$1([^A-Za-z0-9_]|\$)|(^|[^A-Za-z0-9_.>])$1 ?(\\+\\+|--)|(^|[^&])& ?$1([^A-Za-z0-9_]|\$)" | wc -l | tr -d ' '
	}
	if [ -z "$names" ] || [ "$nk" = "$kp" ] ||
		[ "$nk" = have_config ] || [ "$nk" = done ] || [ "$kp" = have_config ] || [ "$kp" = done ] ||
		[ "$(nstmt "$cntre")" != 1 ] || [ "$(nstmt "$callre")" != 1 ] ||
		[ "$(printf '%s' "$t" | grep -oE 'Key_PadDefaultsWrite ?\(' | wc -l | tr -d ' ')" != 1 ] ||
		[ "$(nwrite "$nk")" != 0 ] || [ "$(nwrite "$kp")" != 0 ]; then
		echo "check-keyboard-sites: Key_DefaultPadBinds does not take PadMap_TouchKeys's list into its count once, write neither again (no =, ++, -- or &), and hand both to its one Key_PadDefaultsWrite call with PADDEF_FIRST_START"
		bad=1
	fi
	if [ "$(nstmt "$cfgre")" != 1 ] || [ "$(nwrite have_config)" != 0 ]; then
		echo "check-keyboard-sites: Key_DefaultPadBinds does not assign have_config once, as FS_LoadFile(\"config.cfg\", NULL) >= 0;, and write it nowhere else (no =, ++, -- or &)"
		bad=1
	fi
	if [ "$(nstmt "$donere")" != 1 ] || [ "$(nwrite done)" != 0 ]; then
		echo "check-keyboard-sites: Key_DefaultPadBinds does not set done = true; once and write it nowhere else (no =, ++, -- or &)"
		bad=1
	fi
	ocfg=$(soff "$cfgre")
	ocnt=$(soff "$cntre")
	ocall=$(soff "$callre")
	if [ -z "$ocfg" ] || [ -z "$ocnt" ] || [ -z "$ocall" ] ||
		[ "$ocfg" -ge "$ocnt" ] || [ "$ocnt" -ge "$ocall" ]; then
		echo "check-keyboard-sites: Key_DefaultPadBinds does not assign have_config, then the count, then make the call, in that order"
		bad=1
	fi

	return $bad
}

fail=0
check "$src" || fail=1
if [ -z "${1:-}" ]; then
	tree . || fail=1
fi

m=0
mutant() { # name, sed script: the copy must be refused
	m=$((m + 1))
	cp "$src" "${tmpd:?}/mut.c"
	sed -i.bak -e "$2" "${tmpd:?}/mut.c"
	if cmp -s "$src" "${tmpd:?}/mut.c"; then
		echo "check-keyboard-sites: mutant $1 did not change the file"
		fail=1
	elif check "${tmpd:?}/mut.c" >/dev/null; then
		echo "check-keyboard-sites: mutant $1 was NOT refused"
		fail=1
	fi
}

accept() { # name, sed script: an equivalent form, the copy must pass
	cp "$src" "${tmpd:?}/acc.c"
	sed -i.bak -e "$2" "${tmpd:?}/acc.c"
	if cmp -s "$src" "${tmpd:?}/acc.c"; then
		echo "check-keyboard-sites: form $1 did not change the file"
		fail=1
	elif ! check "${tmpd:?}/acc.c" >/dev/null; then
		echo "check-keyboard-sites: equivalent form $1 was refused"
		fail=1
	fi
}

# The self-check mutates the real file only: a file argument (a reflowed
# input, say) is checked against the rules alone.
if [ -z "${1:-}" ]; then
mutant press-plain-cbuf 's/Key_AddBindingText(key, kb);/Cbuf_AddText(keybindings[key]);/'
mutant press-button-cbuf '/"%s %i %i/{n;s/Key_AddBindingText(key, cmd);/Cbuf_AddText(cmd);/;}'
mutant release-cbuf '/"-%s %i %i/{n;s/Key_AddBindingText(key, cmd);/Cbuf_AddText(cmd);/;}'
mutant stray-keybindings-cbuf 's/^Key_WriteBindings(FILE \*f)$/Key_WriteBindingsX(void) { Cbuf_AddText(keybindings[0]); }\nvoid\nKey_WriteBindings(FILE *f)/'
mutant stray-keybindings-line 's/^Key_WriteBindings(FILE \*f)$/Key_WriteBindingsX(void) { Cbuf_AddLine(keybindings[0]); }\nvoid\nKey_WriteBindings(FILE *f)/'
mutant press-line-too 's/Key_AddBindingText(key, kb);/Key_AddBindingText(key, kb); Cbuf_AddLine(kb);/'
mutant writebindings-no-helper 's/Key_WriteBindingLines(f);/fprintf(f, "x\\n");/'
mutant writebindings-inline 's/Key_WriteBindingLines(f);/fprintf(f, "bind %s %s\\n", Key_KeynumToString(0), keybindings[0]);/'
mutant unbindall-no-helper 's/^\tKey_UnbindAll();/\t;/'
mutant keynum-signed 's/return (unsigned char)str\[0\];/return str[0];/'
bounds='if *( *( *b *< *0 *) *|| *( *b *>= *K_LAST *) *)'
mutant bind-no-low-bound "/^Key_Bind_f/,/^}/s/$bounds/if (b >= K_LAST)/"
mutant bind-no-high-bound "/^Key_Bind_f/,/^}/s/$bounds/if (b < 0)/"
mutant unbind-no-low-bound "/^Key_Unbind_f/,/^}/s/$bounds/if (b >= K_LAST)/"
mutant unbind-no-high-bound "/^Key_Unbind_f/,/^}/s/$bounds/if (b < 0)/"
mutant bind-dead-return-0 "/^Key_Bind_f/,/^}/{/isn't a valid key/{n;s/return *;/if (0) return;/;};}"
mutant unbind-dead-return-0 "/^Key_Unbind_f/,/^}/{/isn't a valid key/{n;s/return *;/if (0) return;/;};}"
mutant bind-dead-return-b "/^Key_Bind_f/,/^}/{/isn't a valid key/{n;s/return *;/if (b == -5) return;/;};}"
mutant unbind-dead-return-b "/^Key_Unbind_f/,/^}/{/isn't a valid key/{n;s/return *;/if (b == -5) return;/;};}"
mutant hidden-by-line-comment 's/Key_AddBindingText(key, kb);/Key_AddBindingText(key, kb); \/\/ see \/*\
\tCbuf_AddText(keybindings[key]);/'
mutant bind-no-return "/^Key_Bind_f/,/^}/{/isn't a valid key/{n;s/return *;/;/;};}"
mutant unbind-no-return "/^Key_Unbind_f/,/^}/{/isn't a valid key/{n;s/return *;/;/;};}"
mutant press-key-zero 's/Key_AddBindingText(key, kb);/Key_AddBindingText(0, kb);/'
mutant release-key-zero '/"-%s %i %i/{n;s/Key_AddBindingText(key, cmd);/Key_AddBindingText(0, cmd);/;}'
mutant hidden-by-string-literal 's/Key_AddBindingText(key, kb);/Key_AddBindingText(key, kb); Cbuf_AddText("\/*"); Cbuf_AddText(kb); Cbuf_AddText("*\/");/'
mutant hidden-by-char-literal "s/Key_AddBindingText(key, kb);/Key_AddBindingText(key, kb); if (key == '\"') {} Cbuf_AddText(\"\/*\"); Cbuf_AddText(kb); Cbuf_AddText(\"*\/\");/"
mutant autobind-no-defer '/^Key_PadAutoBind(/,/^}/s/if (Cbuf_ExecutingServerText())/if (0)/'
mutant autobind-defer-no-return '/^Key_PadAutoBind(/,/^}/{/pad_autobind_pending = true;/{n;s/return;/;/;};}'
mutant autobind-fill-first '/^Key_PadAutoBind(/,/^}/s/^{$/{ Key_PadDefaultsFill(physical);/'
mutant autobind-no-fill '/^Key_PadAutoBind(/,/^}/s/Key_PadDefaultsFill(physical);/;/'
mutant autobind-fill-dead '/^Key_PadAutoBind(/,/^}/s/Key_PadDefaultsFill(physical);/if (0) Key_PadDefaultsFill(physical);/'
mutant pending-no-check '/^Key_PadAutoBindPending(/,/^}/s/ || Cbuf_ExecutingServerText()//'
mutant first-start-autobind-rule '/^Key_DefaultPadBinds(/,/^}/s/PADDEF_FIRST_START/PADDEF_AUTOBIND/'
mutant first-start-null-keys '/^Key_DefaultPadBinds(/,/^}/s/Key_PadDefaultsWrite(keys,/Key_PadDefaultsWrite(NULL,/'
mutant first-start-second-call '/^Key_DefaultPadBinds(/,/^}/s/PADDEF_FIRST_START, have_config);/&\
\tKey_PadDefaultsWrite(NULL, 0, PADDEF_AUTOBIND, false);/'
mutant first-start-done-return '/^Key_DefaultPadBinds(/,/^}/s/done = true;/done = true; return;/'
mutant first-start-have-config-const '/^Key_DefaultPadBinds(/,/^}/s/have_config = FS_LoadFile("config.cfg", NULL) >= 0;/have_config = 1;/'
mutant first-start-dead-count '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys/if (0) nkeys = PadMap_TouchKeys/'
mutant first-start-dead-call '/^Key_DefaultPadBinds(/,/^}/s/Key_PadDefaultsWrite(keys/if (0) Key_PadDefaultsWrite(keys/'
mutant first-start-braced-dead-call '/^Key_DefaultPadBinds(/,/^}/s/Key_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);/if (0) { & }/'
mutant first-start-braced-dead-count '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/if (0) { & }/'
mutant first-start-braced-dead-done '/^Key_DefaultPadBinds(/,/^}/s/done = true;/if (0) { done = true; }/'
mutant first-start-call-if-config '/^Key_DefaultPadBinds(/,/^}/s/Key_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);/if (have_config) { & }/'
mutant first-start-have-config-overridden '/^Key_DefaultPadBinds(/,/^}/s/have_config = FS_LoadFile("config.cfg", NULL) >= 0;/& have_config = 1;/'
mutant first-start-have-config-zeroed '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys/have_config = 0; &/'
mutant first-start-have-config-inverted '/^Key_DefaultPadBinds(/,/^}/s/>= 0;/== -1;/'
mutant first-start-done-return-done '/^Key_DefaultPadBinds(/,/^}/s/done = true;/done = true; return; done = true;/'
mutant first-start-count-zeroed '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/& nkeys = 0;/'
mutant first-start-early-return-before-done '/^Key_DefaultPadBinds(/,/^}/s/done = true;/if (FS_LoadFile("config.cfg", NULL) == -1) return; done = true;/'
mutant first-start-own-loop '/^Key_DefaultPadBinds(/,/^}/s/PADDEF_FIRST_START, have_config);/PADDEF_FIRST_START, have_config); for (i = 0; PadMap_Default(i, \&k, \&cmd); i++) { Key_SetBinding(k, cmd); }/'
mutant first-start-second-guard-hides-return '/^Key_DefaultPadBinds(/,/^}/s/if (done)/if (!done) { return; } if (done)/'
mutant first-start-have-config-increment '/^Key_DefaultPadBinds(/,/^}/s/NULL) >= 0;/& have_config++;/'
mutant first-start-have-config-decrement '/^Key_DefaultPadBinds(/,/^}/s/NULL) >= 0;/& have_config--;/'
mutant first-start-have-config-through-address '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys/*(\&have_config) = 0; &/'
mutant first-start-nkeys-decrement '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/& nkeys--;/'
mutant first-start-nkeys-through-address '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/& (\&nkeys)[0] = 0;/'
mutant first-start-nkeys-increment-in-comma '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/& (void)(nkeys++, 0);/'
mutant first-start-keys-null-after-count '/^Key_DefaultPadBinds(/,/^}/s/nkeys = PadMap_TouchKeys(&keys);/& keys = NULL;/'
mutant first-start-ifdef-dead-call '/^Key_DefaultPadBinds(/,/^}/s/^\tKey_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);$/#ifdef NEVER_DEFINED_X\
;&\
#endif/'
mutant first-start-call-in-string '/^Key_DefaultPadBinds(/,/^}/s/^\tKey_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);$/\tCom_DPrintf("; Key_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);");/'
mutant first-start-call-before-count '/^Key_DefaultPadBinds(/,/^}/{
s/^\tnkeys = PadMap_TouchKeys(&keys);$/@CALL@/
s/^\tKey_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);$/\tnkeys = PadMap_TouchKeys(\&keys);/
s/^@CALL@$/\tKey_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);/
}'
mutant first-start-done-guard-not-leading '/^Key_DefaultPadBinds(/,/^}/s/^\tif (done)$/\tKey_PadDefaultsWrite(NULL, 0, PADDEF_AUTOBIND, false);\
&/'
mutant first-start-loop-before-guard '/^Key_DefaultPadBinds(/,/^}/s/^\tif (done)$/\tfor (int i = 0; PadMap_Default(i, \&k, \&cmd); i++) { Key_SetBinding(k, cmd); }\
&/'
mutant first-start-autobind-write-before-2nd-guard '/^Key_DefaultPadBinds(/,/^}/s/^\tdone = true;$/\tKey_PadDefaultsWrite(NULL, 0, PADDEF_AUTOBIND, false);\
\tif (done) { return; }\
&/'

# rule 8: a tree that holds one changed file of src alone. What the rule
# prints, less the line numbers, must be the text WANT and nothing else, so
# no mutant counts as refused for another reason than its own
trefuse() { # name, tree, want
	m=$((m + 1))
	if tree "$2" > "${tmpd:?}/tmut.out" 2>/dev/null; then
		echo "check-keyboard-sites: mutant $1 was NOT refused"
		fail=1
	elif [ "$(sed -e 's/^check-keyboard-sites: //' -e 's/:[0-9][0-9]*: /: /' "${tmpd:?}/tmut.out")" != "$3" ]; then
		echo "check-keyboard-sites: mutant $1 was refused, but not for: $3"
		fail=1
	fi
}
tcopy() { # name, path under src, sed script: the tree is left in $tdir
	tdir=${tmpd:?}/tree-$1
	mkdir -p "$tdir/src/${2%/*}"
	sed -e "$3" "src/$2" > "$tdir/src/$2"
	if cmp -s "src/$2" "$tdir/src/$2"; then
		echo "check-keyboard-sites: mutant $1 did not change the file"
		fail=1
	fi
}
tmutant() { # name, path under src, want (after "src/PATH: "), sed script
	tcopy "$1" "$2" "$4"
	trefuse "$1" "$tdir" "src/$2: $3"
}
# a function of its own appended to the controller input file: the card's
# loop, a lone default lookup, a pointer to the list
tcopy sdl3-default-loop client/input/sdl3.c '$a\
void\
IN_X(void)\
{\
	int i, k;\
	const char *c;\
	for (i = 0; PadMap_Default(i, \&k, \&c); i++)\
		Key_SetBinding(k, (char *)c);\
}'
trefuse sdl3-default-loop "$tdir" 'src/client/input/sdl3.c: PadMap_Default used in IN_X
src/client/input/sdl3.c: Key_SetBinding used in IN_X'
tmutant sdl3-default-for client/input/sdl3.c 'PadMap_DefaultFor used in IN_X' '$a\
void\
IN_X(void)\
{\
	(void)PadMap_DefaultFor(0);\
}'
tmutant sdl3-default-pointer client/input/sdl3.c 'PadMap_Default used in no function' '$a\
int (*in_x)(int, int *, const char **) = PadMap_Default;'
tmutant keypreset-default-elsewhere client/input/keypreset.c 'PadMap_DefaultFor used in KeyPreset_X' '$a\
void\
KeyPreset_X(int k)\
{\
	(void)PadMap_DefaultFor(k);\
}'
# the one writer of the defaults, called from a function that is not listed
tmutant sdl3-defaults-write client/input/sdl3.c 'Key_PadDefaultsWrite used in IN_X' '$a\
void\
IN_X(void)\
{\
	Key_PadDefaultsWrite(NULL, 0, PADDEF_RESTORE, false);\
}'
# Key_SetBinding alone, in each layout a call can have
tmutant sdl3-set-binding client/input/sdl3.c 'Key_SetBinding used in IN_X' '$a\
void\
IN_X(void)\
{\
	Key_SetBinding(0, "");\
}'
tmutant sdl3-one-line client/input/sdl3.c 'Key_SetBinding used in IN_X' '$a\
void\
IN_X(void) { Key_SetBinding(0, ""); }'
tmutant sdl3-line-break client/input/sdl3.c 'Key_SetBinding used in IN_X' '$a\
void\
IN_X(void)\
{\
	Key_SetBinding\
		(0, "");\
}'
tmutant sdl3-spaces client/input/sdl3.c 'Key_SetBinding used in IN_X' '$a\
void\
IN_X(void)\
{\
	Key_SetBinding  (0, "");\
}'
tmutant sdl3-bracketed client/input/sdl3.c 'Key_SetBinding used in IN_X' '$a\
void\
IN_X(void)\
{\
	(Key_SetBinding)(0, "");\
}'
tmutant sdl3-alias-macro client/input/sdl3.c 'Key_SetBinding used in a preprocessor line' '$a\
#define IN_BIND Key_SetBinding'
tmutant sdl3-pointer client/input/sdl3.c 'Key_SetBinding used in no function' '$a\
void (*in_x)(int, char *) = Key_SetBinding;'
# the exempt definition and prototype, and nothing that looks like them
tmutant keybind-pointer client/keybind.c 'Key_SetBinding used in no function' '$a\
void (*kb_x)(int, char *) = Key_SetBinding;'
tmutant sdl3-own-prototype client/input/sdl3.c 'Key_SetBinding used in no function' '$a\
void Key_SetBinding(int keynum, char *binding);'
# a listed function: in its own file only, and only between its own braces
tmutant sdl3-listed-name client/input/sdl3.c 'Key_SetBinding used in Key_Bind_f' '$a\
static void\
Key_Bind_f(void)\
{\
	Key_SetBinding(0, "");\
}'
tmutant keyboard-set-binding-elsewhere client/cl_keyboard.c 'Key_SetBinding used in Key_Unbind_f' '/^Key_Unbind_f(/,/^}/s/^{$/{ Key_SetBinding(0, "");/'
tmutant keybind-set-binding-elsewhere client/keybind.c 'Key_SetBinding used in Key_FreeBindings' '/^Key_FreeBindings(/,/^}/s/^{$/{ Key_SetBinding(0, "");/'
tmutant keypreset-set-binding-elsewhere client/input/keypreset.c 'Key_SetBinding used in KeyPreset_Undo' '/^KeyPreset_Undo(/,/^}/s/^{$/{ Key_SetBinding(0, "");/'
# KeyPreset_Apply without its test for server text, and with a write before it
apply='KeyPreset_Apply does not first return 0 under server text, in the opening text held word for word'
tmutant keypreset-apply-no-server-test client/input/keypreset.c "$apply" '/^KeyPreset_Apply(/,/^}/s/Cbuf_ExecutingServerText() || //'
tmutant keypreset-apply-write-first client/input/keypreset.c "$apply" '/^KeyPreset_Apply(/,/^}/s/^	keychange_t \*c;$/& Key_SetBinding(0, "");/'
tmutant keyboard-after-one-line-listed client/cl_keyboard.c 'Key_SetBinding used in KB_X' '$a\
Key_Bind_f(void) { }\
static void KB_X(void) { Key_SetBinding(0, ""); }'
tmutant keyboard-listed-parameter client/cl_keyboard.c 'Key_SetBinding used in KB_X' '$a\
static void KB_X(void Key_Bind_f(void)) { Key_SetBinding(0, ""); }'
tmutant keyboard-table-after-listed client/cl_keyboard.c 'Key_SetBinding used in no function' '/^Key_Bind_f(/,/^}/s/^}$/}\
static kb_fn kb_x[] = { Key_SetBinding };/'
tmutant keyboard-macro-in-listed client/cl_keyboard.c 'Key_SetBinding used in a preprocessor line' '/^Key_Bind_f(/,/^}/s/^{$/{\
#define KB_X { \\\
	Key_SetBinding/'
unbalanced='its braces or parentheses do not balance, so no function is known'
tmutant keyboard-unbalanced client/cl_keyboard.c "$unbalanced" '$a\
#ifdef KB_X\
{\
#endif'
# a ( never closed: KB_X would be read as part of the listed Key_Bind_f
tmutant keyboard-unbalanced-parenthesis client/cl_keyboard.c "$unbalanced" '$a\
#ifdef KB_X\
Key_Bind_f(\
#endif\
static void KB_X(void) { Key_SetBinding(0, ""); }'
# a scan that reads nothing, or cannot read, is no pass
mkdir -p "${tmpd:?}/tree-empty/src"
trefuse scan-empty "${tmpd:?}/tree-empty" 'no file under src names PadMap_Default, Key_SetBinding or Key_PadDefaultsWrite'
trefuse scan-no-tree "${tmpd:?}/tree-none" 'src could not be searched (grep status 2)'
# a listed function and the definition laid out another way still pass, and
# a brace in a literal is no brace
tcopy form-listed client/keybind.c '/^void$/{
N
s/\n/ /
}
/^void Key_UnbindAll(/,/^}/s/i = 0;/i = 0 * '"'{'"' * "{"[0];/'
if ! tree "$tdir"; then
	echo "check-keyboard-sites: equivalent form form-listed was refused"
	fail=1
fi

# equivalent forms must pass
accept bounds-unparenthesised "s/$bounds/if (b < 0 || b >= K_LAST)/"
accept first-start-split-call '/^Key_DefaultPadBinds(/,/^}/{
s/nkeys = PadMap_TouchKeys(&keys);/nkeys = PadMap_TouchKeys(\&keys);\
\t\/* the list is written next *\/\
\t(void)keys;/
s/Key_PadDefaultsWrite(keys, nkeys, PADDEF_FIRST_START, have_config);/Key_PadDefaultsWrite(keys,\
\t\tnkeys,\
\t\tPADDEF_FIRST_START,\
\t\thave_config);/
}'
fi

if [ "$fail" != 0 ]; then
	exit 1
fi
if [ -z "${1:-}" ]; then
	echo "check-keyboard-sites: ok, $m mutants refused"
else
	echo "check-keyboard-sites: ok, rules only"
fi
