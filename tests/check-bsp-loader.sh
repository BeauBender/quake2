#!/bin/sh
# Invariant: the renderer's BSP loader runs the shared checks (FIX118).
#
# Metal, the only renderer, has its own Mod_LoadBrushModel.
# The lump, visibility, node, face-edge and leaf checks live once, in
# src/client/refresh/files/models.c (Mod_CheckLumps, Mod_CheckVis,
# Mod_CheckNodes, Mod_CheckFaceEdges, and FIX134's Mod_CheckLeafs), so a
# hostile map is refused before a lump of it is read. This fails when
# - a Mod_LoadBrushModel body does not call all five checks, or calls one
#   after its first lump read (a Mod_Load* or Mod_CalcLumpHunkSize call),
#   or discards a check's result (a call that is not !Mod_Check...(), such
#   as (void)Mod_CheckNodes(...) or a bare statement);
# - a Mod_LoadBrushModel, Mod_LoadFaces or Mod_LoadLeafs definition appears
#   outside the known loader file (a second one would skip the checks);
# - the shared checks are not defined in models.c.
# Calls in comments (one line or several) and in #if 0 regions do not count.
#
# Metal takes a refused load back with a function of its own,
# RM_FreeUnfinished (FIX135, FIX140, TASK382). metal_slots holds it to
# these rules, so that a refused map leaves no named empty slot:
# - RM_FreeUnfinished frees every slot that is RM_SLOT_UNFINISHED;
# - Mod_ForName and RI_BeginRegistration call it before they look at a name;
# - the lookup in Mod_ForName returns a slot only when it is RM_SLOT_LOADED;
# - Mod_ForName records the file (mod_filebuf) before a loader reads it, and
#   empties the slot's name when there is no file;
# - a slot is marked loaded in one place, after the hunk is closed and the
#   file is freed.
# tests/unit/test_rm_model.c runs such loads (rm_model_a_refused_load_*).
#
# Then it proves itself on scratch copies, each with one of these broken,
# and each must be refused.
#
# Usage: tests/check-bsp-loader.sh [root]   (root defaults to the repo)
set -eu
export LC_ALL=C

here=$(cd "$(dirname "$0")/.." && pwd)
root=${1:-$here}

loaders="src/client/refresh/metal/rm_model.c"
checks="Mod_CheckLumps Mod_CheckVis Mod_CheckNodes Mod_CheckFaceEdges Mod_CheckLeafs"
shared=src/client/refresh/files/models.c

# stdin to stdout with only the code the compiler sees: /* */ comments
# removed across lines, // comments removed, and every #if 0 region (nested
# #if, #ifdef and #ifndef inside it included) dropped up to its #endif, or
# up to an #else or #elif of its own level, whose branch is kept. A line
# keeps its place (a dropped line is printed empty). String literals are
# not parsed: none in a loader body holds a comment marker.
strip_dead() {
	awk '
	{
		line = $0
		out = ""
		while (line != "") {
			if (incomment) {
				e = index(line, "*/")
				if (!e) { line = ""; break }
				line = substr(line, e + 2)
				incomment = 0
				continue
			}
			s = index(line, "/*")
			d = index(line, "//")
			if (d && (!s || d < s)) { out = out substr(line, 1, d - 1); line = ""; break }
			if (!s) { out = out line; line = ""; break }
			out = out substr(line, 1, s - 1) " "
			line = substr(line, s + 2)
			incomment = 1
		}
		if (dead) {
			if (out ~ /^[ \t]*#[ \t]*if/) depth++
			else if (out ~ /^[ \t]*#[ \t]*endif/) { if (--depth == 0) dead = 0 }
			else if (depth == 1 && out ~ /^[ \t]*#[ \t]*(else|elif)/) dead = 0
			print ""
			next
		}
		if (out ~ /^[ \t]*#[ \t]*if[ \t]+0([^0-9A-Za-z_xX]|$)/) { dead = 1; depth = 1; print ""; next }
		print out
	}'
}

metal=src/client/refresh/metal/rm_model.c

# line of the first match of a pattern in the text, empty for none
line_of() { # text pattern
	printf '%s\n' "$1" | grep -nE "$2" | head -n 1 | cut -d: -f1
}

# ordered "what" a b ...: each line number is there and none is below the one before it
ordered() {
	what=$1
	shift
	last=0
	for n in "$@"; do
		if [ -z "$n" ] || [ "$n" -lt "$last" ]; then
			echo "check-bsp-loader: $metal: $what"
			return 1
		fi
		last=$n
	done
}

metal_slots() { # root: 0 when Metal takes a refused load back, 1 with the reasons printed
	if [ ! -f "$1/$metal" ]; then
		echo "check-bsp-loader: $metal is missing"
		return 1
	fi
	mrc=0
	mlive=$(strip_dead < "$1/$metal")
	fn=$(printf '%s\n' "$mlive" | sed -n '/^RM_FreeUnfinished[[:space:]]*(/,/^}/p')
	ordered "RM_FreeUnfinished must free every slot of mod_known that is RM_SLOT_UNFINISHED" \
		"$(line_of "$fn" 'for \(i = 0; i < mod_numknown; i\+\+\)')" \
		"$(line_of "$fn" 'if \(RM_SlotState\(&mod_known\[i\]\) == RM_SLOT_UNFINISHED\)')" \
		"$(line_of "$fn" 'Mod_Free\(&mod_known\[i\]\)')" || mrc=1

	fn=$(printf '%s\n' "$mlive" | sed -n '/^RI_BeginRegistration[[:space:]]*(/,/^}/p')
	ordered "RI_BeginRegistration must call RM_FreeUnfinished before it looks at a slot" \
		"$(line_of "$fn" '^	RM_FreeUnfinished\(\);')" "$(line_of "$fn" 'strcmp[[:space:]]*\(')" \
		"$(line_of "$fn" 'Mod_ForName[[:space:]]*\(')" || mrc=1

	fn=$(printf '%s\n' "$mlive" | sed -n '/^Mod_ForName[[:space:]]*(/,/^}/p')
	ordered "Mod_ForName must call RM_FreeUnfinished before its first strcmp" \
		"$(line_of "$fn" '^	RM_FreeUnfinished\(\);')" "$(line_of "$fn" 'strcmp[[:space:]]*\(')" || mrc=1
	ordered "Mod_ForName must return a slot of that name only when it is RM_SLOT_LOADED" \
		"$(line_of "$fn" 'RM_SlotState\(mod\) == RM_SLOT_LOADED\) && !strcmp\(mod->name, name\)')" || mrc=1

	load=$(line_of "$fn" 'FS_LoadFile[[:space:]]*\(')
	after=$(printf '%s\n' "$fn" | sed "1,${load:-1}s/.*//")
	ordered "Mod_ForName must empty the slot's name between its FS_LoadFile and the return NULL of a missing file" \
		"$load" "$(line_of "$after" 'memset\(mod->name, 0, sizeof\(mod->name\)\)')" "$(line_of "$after" 'return[[:space:]]+NULL')" || mrc=1
	ordered "Mod_ForName must record the file in mod_filebuf before a loader reads it, and mark the slot loaded after Hunk_End and the end of the file" \
		"$load" "$(line_of "$after" '^	mod_filebuf = buf;')" "$(line_of "$after" '^	switch[[:space:]]*\(')" \
		"$(line_of "$after" 'Hunk_End\(\);')" "$(line_of "$after" 'FS_FreeFile\(buf\);')" \
		"$(line_of "$after" '^	mod_filebuf = NULL;')" "$(line_of "$after" '^	mod->loaded = true;')" || mrc=1
	if [ "$(printf '%s\n' "$mlive" | grep -cE -- '->loaded[[:space:]]*=[^=]')" != 1 ]; then
		echo "check-bsp-loader: $metal: a slot must be marked loaded in one place, the end of Mod_ForName"
		mrc=1
	fi
	return $mrc
}

check_tree() { # root: 0 when the tree keeps the invariant, 1 with the reasons printed
	r=$1
	bad=0

	for c in $checks; do
		if ! grep -qE "^$c[[:space:]]*\(" "$r/$shared"; then
			echo "check-bsp-loader: $shared does not define $c"
			bad=1
		fi
	done

	for f in $loaders; do
		if [ ! -f "$r/$f" ]; then
			echo "check-bsp-loader: $f is missing"
			bad=1
			continue
		fi

		n=$(grep -cE '^Mod_LoadBrushModel[[:space:]]*\(' "$r/$f" || true)
		if [ "$n" != 1 ]; then
			echo "check-bsp-loader: $f defines Mod_LoadBrushModel $n times, not once"
			bad=1
			continue
		fi

		# the body, from the definition to the first closing brace in column 1,
		# with its live code only (strip_dead)
		body=$(sed -n '/^Mod_LoadBrushModel[[:space:]]*(/,/^}/p' "$r/$f" | strip_dead)
		first_read=$(printf '%s\n' "$body" |
			grep -nE '(Mod_Load[A-Za-z0-9_]*|Mod_CalcLumpHunkSize|calcTexinfoAndFacesSize)[[:space:]]*\(' |
			grep -vE ':Mod_LoadBrushModel' | head -n 1 | cut -d: -f1)

		for c in $checks; do
			at=$(printf '%s\n' "$body" | grep -nE "(^|[^A-Za-z0-9_])$c[[:space:]]*\(" | head -n 1 | cut -d: -f1)
			if [ -z "$at" ]; then
				echo "check-bsp-loader: $f: Mod_LoadBrushModel does not call $c"
				bad=1
			elif [ -n "$first_read" ] && [ "$at" -gt "$first_read" ]; then
				echo "check-bsp-loader: $f: Mod_LoadBrushModel calls $c after its first lump read"
				bad=1
			fi

			# every call's result feeds the refusal: each call is negated, !Mod_Check...(
			if printf '%s\n' "$body" | sed -E "s/![[:space:]]*$c[[:space:]]*\(//g" |
				grep -qE "(^|[^A-Za-z0-9_])$c[[:space:]]*\("; then
				echo "check-bsp-loader: $f: Mod_LoadBrushModel discards the result of $c (call it as !$c(...) in the refusal's condition)"
				bad=1
			fi
		done
	done

	metal_slots "$r" || bad=1

	# no definition of the forked loaders outside the two known files
	extra=$(cd "$r" && grep -rlE '^Mod_Load(BrushModel|Faces|Leafs)[[:space:]]*\(' src | sort)
	for x in $extra; do
		case " $(echo $loaders) " in
		*" $x "*) ;;
		*)
			echo "check-bsp-loader: $x defines a BSP loader outside the two known files"
			bad=1
			;;
		esac
	done

	return $bad
}

if ! check_tree "$root"; then
	exit 1
fi

if [ "$#" -gt 0 ]; then
	echo "check-bsp-loader: OK ($root)"
	exit 0
fi

# selftest on scratch copies of the tree's loader files
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-bsp-loader.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

copy() { # dir: a scratch tree with the loader files and models.c
	for f in $loaders $shared; do
		mkdir -p "$1/$(dirname "$f")"
		cp "$root/$f" "$1/$f"
	done
}

expect_refused() { # what dir
	if check_tree "$2" > "${tmp:?}/out" 2>&1; then
		echo "check-bsp-loader: selftest: $1 was not refused"
		exit 1
	fi
}

copy "${tmp:?}/same"
if ! check_tree "${tmp:?}/same" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	echo "check-bsp-loader: selftest: an unchanged copy was refused"
	exit 1
fi

copy "${tmp:?}/dropped"
sed 's/!Mod_CheckNodes(mod_base, header, why, sizeof(why)) ||//' \
	"$root/src/client/refresh/metal/rm_model.c" > "${tmp:?}/dropped/src/client/refresh/metal/rm_model.c"
expect_refused "metal without Mod_CheckNodes" "${tmp:?}/dropped"
grep -q "rm_model.c: Mod_LoadBrushModel does not call Mod_CheckNodes" "${tmp:?}/out" ||
	{ echo "check-bsp-loader: selftest: wrong reason: $(cat "${tmp:?}/out")"; exit 1; }

copy "${tmp:?}/late"
# a lump read before the checks
awk '/^Mod_LoadBrushModel/ { inb = 1 }
	inb && /the shared BSP checks/ && !done { print "\tMod_CalcLumpHunkSize(&header->lumps[0], 1, 1, 0);"; done = 1 }
	{ print }' "$root/src/client/refresh/metal/rm_model.c" > "${tmp:?}/late/src/client/refresh/metal/rm_model.c"
expect_refused "metal reading a lump before the checks" "${tmp:?}/late"

copy "${tmp:?}/third"
mkdir -p "${tmp:?}/third/src/client/refresh/vk"
printf 'static void\nMod_LoadFaces(model_t *m, byte *b, lump_t *l)\n{\n}\n' > "${tmp:?}/third/src/client/refresh/vk/vk_model.c"
expect_refused "a second loader" "${tmp:?}/third"

# mutate file in a copy at dir: the Mod_CheckNodes line of its condition
# replaced by the lines of repl, and before printed ahead of the
# condition's first line when it is not empty
mutate() { # dir file repl before
	# through the environment: awk -v refuses a value with a newline
	REPL=$3 BEFORE=$4 awk '
		index($0, "!Mod_CheckLumps(mod_base, header, modfilelen, why, sizeof(why)) ||") && ENVIRON["BEFORE"] != "" { print ENVIRON["BEFORE"] }
		index($0, "!Mod_CheckNodes(mod_base, header, why, sizeof(why)) ||") { print ENVIRON["REPL"]; next }
		{ print }' "$root/$2" > "$1/$2"
	cmp -s "$root/$2" "$1/$2" &&
		{ echo "check-bsp-loader: selftest: the mutant of $2 changed nothing"; exit 1; }
	return 0
}

expect_reason() { # what reason
	grep -qF "$2" "${tmp:?}/out" ||
		{ echo "check-bsp-loader: selftest: $1: wrong reason: $(cat "${tmp:?}/out")"; exit 1; }
}

# the call inside a comment that spans two lines
copy "${tmp:?}/comment"
mutate "${tmp:?}/comment" src/client/refresh/metal/rm_model.c \
	"$(printf '\t\t/* no node check:\n\t\t!Mod_CheckNodes(mod_base, header, why, sizeof(why)) */')" ""
expect_refused "metal with Mod_CheckNodes in a multi-line comment" "${tmp:?}/comment"
expect_reason "the multi-line comment" "rm_model.c: Mod_LoadBrushModel does not call Mod_CheckNodes"

# the call inside #if 0, after a nested #ifdef ... #endif
copy "${tmp:?}/ifzero"
mutate "${tmp:?}/ifzero" src/client/refresh/metal/rm_model.c \
	"$(printf '#if 0\n#ifdef NODES\n#endif\n\t\t!Mod_CheckNodes(mod_base, header, why, sizeof(why)) ||\n#endif')" ""
expect_refused "metal with Mod_CheckNodes under #if 0" "${tmp:?}/ifzero"
expect_reason "#if 0" "rm_model.c: Mod_LoadBrushModel does not call Mod_CheckNodes"

# the call made before the condition, its result cast away
copy "${tmp:?}/void"
mutate "${tmp:?}/void" src/client/refresh/metal/rm_model.c "" \
	"$(printf '\t(void)Mod_CheckNodes(mod_base, header, why, sizeof(why));')"
expect_refused "metal discarding Mod_CheckNodes" "${tmp:?}/void"
expect_reason "(void)" "rm_model.c: Mod_LoadBrushModel discards the result of Mod_CheckNodes"

# Metal's slots: what, the reason's words, and the sed or awk that breaks the file
slots=0
slot_mutant() { # what reason tool program
	copy "${tmp:?}/slot"
	"$3" "$4" "$root/$metal" > "${tmp:?}/slot/$metal"
	if cmp -s "$root/$metal" "${tmp:?}/slot/$metal"; then
		echo "check-bsp-loader: selftest: the mutant '$1' changed nothing"
		exit 1
	fi
	expect_refused "metal: $1" "${tmp:?}/slot"
	expect_reason "$1" "rm_model.c: $2"
	slots=$((slots + 1))
}
slot_mutant "frees no slot" "RM_FreeUnfinished must free every slot" sed '/^RM_FreeUnfinished/,/^}/s/Mod_Free(&mod_known\[i\]);/;/'
slot_mutant "frees the empty ones" "RM_FreeUnfinished must free every slot" sed '/^RM_FreeUnfinished/,/^}/s/RM_SLOT_UNFINISHED/RM_SLOT_EMPTY/'
slot_mutant "leaves the first slot" "RM_FreeUnfinished must free every slot" sed '/^RM_FreeUnfinished/,/^}/s/i = 0;/i = 1;/'
slot_mutant "Mod_ForName takes nothing back" "Mod_ForName must call RM_FreeUnfinished before" sed '/^Mod_ForName/,/^}/s/^	RM_FreeUnfinished();//'
slot_mutant "Mod_ForName takes it back in a comment" "Mod_ForName must call RM_FreeUnfinished before" sed '/^Mod_ForName/,/^}/s:^	RM_FreeUnfinished();:/* & */:'
slot_mutant "Mod_ForName takes it back after the lookup" "Mod_ForName must call RM_FreeUnfinished before" awk '
	/^Mod_ForName/ { inb = 1 }
	inb && /^\tRM_FreeUnfinished\(\);/ { next }
	inb && /^\t\/\* find a free model slot spot \*\// { print "\tRM_FreeUnfinished();"; inb = 0 }
	{ print }'
slot_mutant "a map's start takes nothing back" "RI_BeginRegistration must call RM_FreeUnfinished before" sed '/^RI_BeginRegistration/,/^}/s/^	RM_FreeUnfinished();//'
slot_mutant "any slot of the name is a hit" "Mod_ForName must return a slot of that name only when" sed 's/(RM_SlotState(mod) == RM_SLOT_LOADED) && !strcmp(mod->name, name)/!strcmp(mod->name, name)/'
slot_mutant "a missing file keeps its name" "Mod_ForName must empty the slot's name between" sed '/^Mod_ForName/,/^}/s/memset(mod->name, 0, sizeof(mod->name));//'
slot_mutant "the file is not recorded" "Mod_ForName must record the file in mod_filebuf before" sed 's/^	mod_filebuf = buf;//'
slot_mutant "loaded before the loader" "Mod_ForName must record the file in mod_filebuf before" awk '
	/^\tmod->loaded = true;/ { next }
	{ print }
	/^\tmod_filebuf = buf;/ { print "\tmod->loaded = true;" }'
slot_mutant "loaded in a second place" "a slot must be marked loaded in one place" sed 's/^	mod->numframes = 2;.*/&\
	mod->loaded = true;/'

# a renderer's loader file missing
copy "${tmp:?}/nofile"
rm "${tmp:?}/nofile/src/client/refresh/metal/rm_model.c"
expect_refused "a missing loader file" "${tmp:?}/nofile"
expect_reason "missing file" "rm_model.c is missing"

echo "check-bsp-loader: OK (the loader calls the shared checks first; $((7 + slots)) mutants refused)"
_ok=1
