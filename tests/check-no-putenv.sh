#!/bin/sh
# Invariant (FIX413): no source file under src/ calls or names putenv(3). putenv
# keeps the pointer it is given, so a call with a stack buffer (cl_main.c's
# setenv command, FIX405; the sound backend's SDL_AUDIODRIVER, FIX407) leaves
# environ pointing into a dead frame; setenv(3) copies. Both are reachable by a
# server, through svc_stufftext and an archived cvar.
#
# What is checked: every *.c, *.h, *.m and *.mm file under src/, vendored code
# included (a vendor update must not be able to add one unseen). Comments and
# string and character literal contents are blanked, then the bare identifier
# putenv is searched for, so a call split over two lines, a macro alias, a
# parenthesised name and a function pointer are refused, and a word in a
# comment or a message is not. Only files holding the letters putenv are
# stripped (the awk pass is the slow part). A file that cannot be read, a failed awk, a failed find, or a
# scan of zero files fails the check; the file name is not searched, only the
# stripped text, and a hit prints the file name and line.
#
# The check then runs the same scan on copies of src/ with the old call put
# back into cl_main.c and sdl.c, a split-line call, a macro alias and a call in
# a file whose name holds a space, and requires each to be refused; and a copy
# with putenv only in a comment and a string, and files named putenv.c and
# putenv.h holding only comments, which must pass; an empty src and an
# unreadable source file (skipped as root) must be refused. A mutant that
# is not refused, or a pass that is refused, is printed and fails the check;
# a hit in the real tree is printed with its file and line.
#
# Usage: tests/check-no-putenv.sh
set -u
cd "$(dirname "$0")/.." || exit 1
export LC_ALL=C

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/noputenv.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# The awk program: each file with comments and literal contents blanked, one
# output line per input line, "file:line<TAB>text"; the comment state restarts at
# every file
cat > "${tmpd:?}/strip.awk" <<'AWK'
FNR == 1 { incom = 0 }
{
	line = $0; n = length(line); out = ""; i = 1
	while (i <= n) {
		c = substr(line, i, 1)
		if (incom) {
			if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
		} else if (c == "\"" || c == "\047") {
			q = c; out = out c; i++
			while (i <= n) {
				d = substr(line, i, 1)
				if (d == "\\") { i += 2; continue }
				i++
				if (d == q) { out = out q; break }
			}
		} else if (substr(line, i, 2) == "//") {
			i = n + 1
		} else if (substr(line, i, 2) == "/*") {
			out = out " "; incom = 1; i += 2
		} else {
			out = out c; i++
		}
	}
	print FILENAME ":" FNR "\t" out
}
AWK

# scan ROOT: strip and search every source file under ROOT/src; sets count,
# returns 1 on any hit, read error (awk failed) or an empty list
scan() {
	( cd "$1" || exit 2
	find src -type f \( -name '*.c' -o -name '*.h' -o -name '*.m' -o -name '*.mm' \) > "${tmpd:?}/list.raw" || exit 3
	sort "${tmpd:?}/list.raw" > "${tmpd:?}/list" ) || { echo "check-no-putenv: could not list the source files under $1/src"; return 1; }
	count=$(wc -l < "${tmpd:?}/list" | tr -d ' ')
	if [ "$count" = 0 ]; then
		echo "check-no-putenv: no source file found under $1/src"
		return 1
	fi
	# only a file that holds the letters putenv can hold the identifier; the
	# others are not stripped (awk is the slow part); grep exit 1 is no match
	if ! ( cd "$1" && tr '\n' '\0' < "${tmpd:?}/list" | xargs -0 sh -c 'grep -l putenv "$@" || [ $? = 1 ]' _ ) > "${tmpd:?}/cand"; then
		echo "check-no-putenv: a source file could not be read (grep failed) under $1/src"
		return 1
	fi
	: > "${tmpd:?}/stripped"
	if [ -s "${tmpd:?}/cand" ] && ! ( cd "$1" && tr '\n' '\0' < "${tmpd:?}/cand" | xargs -0 awk -f "${tmpd:?}/strip.awk" ) > "${tmpd:?}/stripped"; then
		echo "check-no-putenv: a source file could not be read whole (awk failed) under $1/src"
		return 1
	fi
	# search only the stripped text (after the first tab), not the file name
	tab=$(printf '\t')
	sed "s/^[^$tab]*$tab//" "${tmpd:?}/stripped" > "${tmpd:?}/text"
	grep -nE '(^|[^A-Za-z0-9_])putenv([^A-Za-z0-9_]|$)' "${tmpd:?}/text" | cut -d: -f1 > "${tmpd:?}/hits"
	if [ -s "${tmpd:?}/hits" ]; then
		while IFS= read -r ln; do
			echo "check-no-putenv: $(sed -n "${ln}p" "${tmpd:?}/stripped" | cut -f1): putenv() keeps its pointer; use setenv(name, value, 1)"
		done < "${tmpd:?}/hits"
		return 1
	fi
	return 0
}

fail=0
scan . || fail=1
tree_count=$count

# mutants run through the real scan on a copy of src
mroot="${tmpd:?}/m"
mkdir "$mroot" && cp -R src "$mroot/src" || { echo "check-no-putenv: cannot copy src"; exit 1; }

m=0
# mutant NAME WANT FILE SEDSCRIPT: edit FILE (relative to src copy) with sed, scan, restore
mutant() {
	m=$((m + 1))
	cp "$mroot/$3" "${tmpd:?}/orig"
	sed -i.bak -e "$4" "$mroot/$3"
	if cmp -s "${tmpd:?}/orig" "$mroot/$3"; then
		echo "check-no-putenv: mutant $1 did not change the file"
		fail=1
	elif scan "$mroot" >/dev/null; then
		echo "check-no-putenv: mutant $1 was NOT refused"
		fail=1
	fi
	cp "${tmpd:?}/orig" "$mroot/$3"; rm -f "$mroot/$3.bak"
}
# addfile NAME WANT FILE CONTENT: add FILE with CONTENT; WANT is refuse or pass
addfile() {
	m=$((m + 1))
	mkdir -p "$(dirname "$mroot/$3")"
	printf '%s\n' "$4" > "$mroot/$3"
	if scan "$mroot" >/dev/null; then got=pass; else got=refuse; fi
	if [ "$got" != "$2" ]; then
		echo "check-no-putenv: case $1 was ${got} (refuse or pass), wanted $2"
		fail=1
	fi
	rm -f "$mroot/$3"
}

mutant cl-main-putenv x src/client/cl_main.c 's/setenv(Cmd_Argv(1), value, 1)/putenv(value)/'
mutant sdl-putenv x src/client/sound/sdl.c 's/if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,/if (putenv(reqdriver) \&\& !SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,/'
mutant spaced-putenv x src/client/cl_main.c 's/setenv(Cmd_Argv(1), value, 1)/putenv (value)/'
addfile split-line refuse src/zz_split.c 'void f(char *b) { putenv
(b); }'
addfile macro-alias refuse src/zz_alias.c '#define PE putenv
void f(char *b) { PE(b); }'
addfile paren-name refuse src/zz_paren.c 'void f(char *b) { (putenv)(b); }'
addfile fn-pointer refuse src/zz_fnptr.c 'int (*g)(char *) = putenv;'
addfile space-in-name refuse "src/zz/p space.c" 'void f(char *b) { putenv(b); }'
addfile comment-string-only pass src/zz_ok.c '/* putenv(x)
   putenv(y) */
// putenv(z)
const char *s = "putenv(w)"; char c = 0;'

addfile name-only pass src/compat/putenv.c '/* nothing but a comment */
int putenv_unused_marker;'
addfile name-with-comment pass src/compat/putenv.h '// putenv is banned'

# empty src: the scan must refuse a list of zero files
m=$((m + 1))
mkdir "${tmpd:?}/e" "${tmpd:?}/e/src"
if scan "${tmpd:?}/e" >/dev/null; then
	echo "check-no-putenv: case empty-src was pass, wanted refuse"
	fail=1
fi

# a source file that cannot be read must be refused, not skipped
printf '%s\n' 'int zz_unread;' > "$mroot/src/zz_unread.c"
chmod 000 "$mroot/src/zz_unread.c"
if [ -r "$mroot/src/zz_unread.c" ]; then
	[ "${CHECK_NO_PUTENV_REQUIRE:-0}" != 1 ] || { echo "check-no-putenv: CHECK_NO_PUTENV_REQUIRE=1 and the file is readable at mode 000, as root"; exit 1; }
	echo "check-no-putenv: case unreadable-file skipped (the file is readable at mode 000, as root)"
else
	m=$((m + 1))
	if scan "$mroot" >/dev/null 2>&1; then
		echo "check-no-putenv: case unreadable-file was pass, wanted refuse"
		fail=1
	fi
fi
chmod 644 "$mroot/src/zz_unread.c"; rm -f "$mroot/src/zz_unread.c"

if [ "$fail" != 0 ]; then
	exit 1
fi
echo "check-no-putenv: ok, $tree_count files, $m mutants and cases as wanted" && _ok=1
