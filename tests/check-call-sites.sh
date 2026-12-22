#!/bin/sh
# Invariant (TASK362): the one line of product code that applies a tested
# helper stays in place. Each helper has its own unit test, which calls the
# helper itself, so the product's call could go and everything stayed green.
# The table below holds them, in the manner of tests/check-input-sites.sh.
#
# A row is  file@function@fix@guard@text
#   function  starts exactly one column-0 "NAME(" line of the file; its body
#             ends at the next column-0 "}"
#   fix       named in every message
#   guard     the one preprocessor conditional the body may hold, or "-"
#   text      what the body must hold. Comments are removed and all white
#             space dropped from both, so spaces, line breaks and comments do
#             not matter; "..." stands for any code without a brace
# Adding a line to guard is adding a row; its mutants come from the row.
#
# Refused: a row whose file or function is gone, or whose function is defined
# twice; a body without the text (removed, commented out, its result ignored);
# "if (0)" or "if (false)" anywhere in the body; and any "#if", "#ifdef",
# "#ifndef", "#elif" or "#else" in the body other than the row's guard
# ("#if 0" among them).
# NOT caught: an early "return" or a "goto" before the site, "if (1 == 2)",
# "while (0)", a further "if (...)" written before the site, the site moved
# under or away from the row's own guard where the text does not hold the
# guard, an "#if 0" around the whole function, a macro that redefines a held
# name, and a second, unguarded copy of a guarded line elsewhere. A renamed
# local turns the check red; edit the row.
#
# Usage: tests/check-call-sites.sh [root]
#   With a root (a scratch copy of the tree) the rows are checked there and
#   no mutant runs.
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-call-sites

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/callsites.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

cat > "${tmpd:?}/table" <<'EOF'
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; }
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisDecoded(info, read_frames)) { ... return; }
src/client/cl_main.c@CL_Precache_f@FIX262@-@return; } CL_StartPrecache();
src/client/refresh/metal/common/rm_safe_window.h@rm_safe_window@FIX421@#if defined(__APPLE__) && TARGET_OS_IOS@if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner)) { rm_safe_area_corners(w, h, &safe, corner); r->x = safe.x; r->y = safe.y; r->w = safe.w; r->h = safe.h;
src/client/menu/qmenu.c@Menu_DrawStatusBar@FIX421@#if !defined(__APPLE__) || !TARGET_OS_IOS@#if !defined(__APPLE__) || !TARGET_OS_IOS else { Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0); } #endif
EOF

# the analysis of one row: prints what is wrong and exits 1, or prints the
# numbers of the source lines that hold the row's text
cat > "${tmpd:?}/site.awk" <<'EOF'
function squeeze(s) { gsub(/[ \t\r]/, "", s); return s }
function strip(line,    n, i, c, d, q, out) {
	n = length(line); out = ""; i = 1
	while (i <= n) {
		c = substr(line, i, 1)
		if (incom) {
			if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else i++
		} else if (c == "\"" || c == "\047") {
			q = c; out = out c; i++
			while (i <= n) {
				d = substr(line, i, 1); out = out d
				if (d == "\\") { out = out substr(line, i + 1, 1); i += 2; continue }
				i++
				if (d == q) break
			}
		} else if (substr(line, i, 2) == "//") {
			i = n + 1
		} else if (substr(line, i, 2) == "/*") {
			out = out " "; incom = 1; i += 2
		} else { out = out c; i++ }
	}
	return out
}
function die(msg) { print msg; failed = 1; exit 1 }
# the line that holds position p of the flattened body
function lineof(p,    i) {
	for (i = last; i > first; i--)
		if (start[i] <= p && len[i] > 0) break
	return i
}
function mark(p, n,    i, a, b) {
	a = lineof(p); b = lineof(p + n - 1)
	for (i = a; i <= b; i++) if (len[i] > 0) held[i] = 1
}
{ src[NR] = strip($0) }
END {
	if (failed) exit 1
	head = ENVIRON["FUNC"] "("
	for (i = 1; i <= NR; i++)
		if (index(src[i], head) == 1) { defs++; first = i }
	if (defs == 0) die("the function is gone")
	if (defs > 1) die("the function is defined " defs " times")
	guard = ENVIRON["GUARD"] == "-" ? "" : squeeze(ENVIRON["GUARD"])
	body = ""
	for (i = first; i <= NR; i++) {
		s = squeeze(src[i])
		if (s ~ /^#(if|ifdef|ifndef|elif|else)/ && s != guard)
			die("a preprocessor conditional that is not the row's guard: " src[i])
		start[i] = length(body) + 1; len[i] = length(s)
		body = body s; last = i
		if (src[i] ~ /^}/) break
	}
	if (body ~ /if\((0|false)\)/) die("the body holds if (0)")
	text = squeeze(ENVIRON["TEXT"])
	gap = index(text, "...")
	a = gap ? substr(text, 1, gap - 1) : text
	b = gap ? substr(text, gap + 3) : ""
	from = 1
	while ((at = index(substr(body, from), a)) > 0) {
		p = from + at - 1
		from = p + 1
		if (gap) {
			rest = substr(body, p + length(a))
			q = index(rest, b)
			if (!q || substr(rest, 1, q - 1) ~ /[{}]/) continue
			mark(p + length(a) + q - 1, length(b))
		}
		mark(p, length(a))
		out = ""
		for (i = first; i <= last; i++) if (i in held) out = out " " i
		print substr(out, 2)
		exit 0
	}
	die("the body no longer holds: " ENVIRON["TEXT"])
}
EOF

# row ROOT: the row in $file $func $fix $guard $text, read under ROOT. Sets
# $lines, or prints the refusal and returns 1
row() {
	lines=
	if [ ! -f "$1/$file" ]; then
		echo "$me: $fix: $file: $func: the file is gone"
		return 1
	fi
	if ! lines=$(FUNC=$func GUARD=$guard TEXT=$text awk -f "${tmpd:?}/site.awk" "$1/$file"); then
		echo "$me: $fix: $file: $func: ${lines:-awk failed}"
		return 1
	fi
}

root=${1:-.}
fail=0
while IFS=@ read -r file func fix guard text; do
	row "$root" || fail=1
done < "${tmpd:?}/table"

if [ -n "${1:-}" ]; then
	[ "$fail" = 0 ] || exit 1
	echo "$me: ok, rules only"
	exit 0
fi
[ "$fail" = 0 ] || exit 1

# edit MODE: the row's file on stdin, changed at the row's lines, on stdout.
# "drop" removes line $at; the others act on the lines from $a to $b
edit() {
	FUNC=$func awk -v mode="$1" -v at="${at:-0}" -v a="$a" -v b="$b" '
	mode == "drop" && NR == at { next }
	mode == "gone" && index($0, ENVIRON["FUNC"] "(") == 1 { sub(/\(/, "_gone(") }
	NR == a && mode == "if0" { print "\tif (0) {" }
	NR == a && mode == "hashif0" { print "#if 0" }
	NR >= a && NR <= b && mode == "comment" { $0 = "//" $0 }
	NR == a && mode == "ignored" { sub(/if \(/, "(void)(") }
	NR >= a && NR <= b && mode == "reflow" && $0 !~ /^[ \t]*#|\/\*/ {
		gsub(/ /, "  ")
		gsub(/\(/, "( /* a comment */\n\t\t")
		gsub(/,/, ",\n\t\t")
	}
	{ print }
	NR == b && mode == "if0" { print "\t}" }
	NR == b && mode == "hashif0" { print "#endif" }
	END { if (mode == "twice") print "static void\n" ENVIRON["FUNC"] "(void)\n{\n}" }
	'
}

m=0
mut=${tmpd:?}/tree

# fresh: an unchanged copy of the row's file under $mut
fresh() {
	mkdir -p "$mut/$(dirname "$file")"
	cp "$file" "$mut/$file"
}

# refused NAME: the copy under $mut differs, and the row refuses it with a
# message that names the fix, the file and the function
refused() {
	m=$((m + 1))
	if [ -f "$mut/$file" ] && cmp -s "$file" "$mut/$file"; then
		echo "$me: mutant $1 of $fix $func did not change the file"
		fail=1
	elif got=$(row "$mut"); then
		echo "$me: mutant $1 of $fix $func was NOT refused"
		fail=1
	else
		case $got in
		"$me: $fix: $file: $func: "*) ;;
		*)
			echo "$me: mutant $1 of $fix $func: the message does not name the row: $got"
			fail=1
			;;
		esac
	fi
}

# the mutants of each row, made from the row
while IFS=@ read -r file func fix guard text; do
	row .
	held=$lines
	a=${held%% *}
	b=${held##* }
	for at in $held; do
		fresh
		edit drop < "$file" > "$mut/$file"
		refused "drop-line-$at"
	done
	at=0
	for mode in comment if0 hashif0 gone twice; do
		fresh
		edit "$mode" < "$file" > "$mut/$file"
		refused "$mode"
	done
	if sed -n "${a}p" "$file" | grep -q 'if ('; then
		fresh
		edit ignored < "$file" > "$mut/$file"
		refused result-ignored
	fi
	rm -f "${mut:?}/$file"
	refused file-gone

	# spaces, line breaks and a comment inside the site do not matter
	fresh
	edit reflow < "$file" > "$mut/$file"
	if cmp -s "$file" "$mut/$file"; then
		echo "$me: the reflow of $fix $func did not change the file"
		fail=1
	elif ! row "$mut"; then
		echo "$me: a reflowed $fix $func was refused"
		fail=1
	fi
done < "${tmpd:?}/table"

# hand-made mutants, for what a row cannot make by itself
# hand NAME PATTERN SCRIPT: the sed script applied to the file of the first
# row that holds PATTERN
hand() {
	IFS=@ read -r file func fix guard text <<EOF
$(grep -F -m 1 "$2" "${tmpd:?}/table")
EOF
	fresh
	sed -e "$3" "$file" > "$mut/$file"
	refused "$1"
}
# the call moved inside the old-demo branch, before its return
hand precache-in-old-demo-branch CL_StartPrecache '/^CL_Precache_f(/,/^}/{s/^\tCL_StartPrecache();$//;s/^\(\t\tCL_PrepRefresh();\)$/\1 CL_StartPrecache();/;}'
# the result read the wrong way round
hand wavinfo-inverted S_VorbisWavinfo 's/if (!S_VorbisWavinfo(/if (S_VorbisWavinfo(/'
# the call left in place but no longer a refusal
hand decoded-no-return S_VorbisDecoded '/S_VorbisDecoded(/,/return;/s/return;/;/'
# the site moved to the other branch of the row's own guard
hand statusbar-else-branch Draw_Fill '/^Menu_DrawStatusBar(/,/^}/s/^#endif$/#else\
#endif/'
hand corners-if-false rm_safe_area_corners 's/^\([[:space:]]*\)rm_safe_area_corners(/\1if (false) rm_safe_area_corners(/'

[ "$fail" = 0 ] || exit 1
echo "$me: ok, $(grep -c . "${tmpd:?}/table") rows, $m mutants refused"
