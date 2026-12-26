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
#   guard     the preprocessor conditionals the body holds, all and in order,
#             joined by ";" ("#else" is one of them), or "-"; never "#if 0",
#             which a mutant adds
#   text      code the body must hold, more than braces and without comments:
#             the body's are taken out, so a "//" or a "/*" outside a string
#             is refused. White space does not matter. The first " ... ", with
#             its spaces, stands for any code without a brace. The body holds
#             the text once ("i++;" is in "vi++;" too): with a second copy the
#             row's mutants are not refused.
# Adding a line to guard is adding a row at the end of the table, since the
# hand-made mutants take the first row that fits; its mutants come from the row.
#
# Refused: an empty table; a row with a missing field; a row whose file or
# function is gone, or whose function is defined twice; a body without the
# text (removed, commented out, its result ignored);
# "if (0)" or "if (false)" anywhere in the body; and any "#if", "#ifdef",
# "#ifndef", "#elif" or "#else" in the body that is not the next one of the
# row's guard ("#if 0" among them); a conditional of the guard that the body
# no longer holds.
# NOT caught: an early "return" or a "goto" before the site, a conditional
# "return" inside the code "..." stands for, "if (1 == 2)",
# "while (0)", a further "if (...)" written before the site, the site moved
# under or away from the row's own guard (or into another branch) where the
# text does not hold the guard, an "#if 0" around the whole function, a macro that redefines a held
# name, a second, unguarded copy of a guarded line elsewhere, an argument
# changed before the site, a later statement that undoes the site or overwrites
# its result, and a "//" comment line ending in a backslash just above the
# site. A renamed local turns the check red; edit the row.
#
# And a rule that needs no row (FIX523): each function of the client that shows
# a picture by itself, with R_EndFrame, draws the menu in it (M_Draw) or says
# that the menu is gone from the screen (M_Covered), or a page of the menu
# counts as seen meanwhile. The few that may do neither are listed below with
# the reason, and one that shows no picture any more leaves the list. NOT
# caught: which of its pictures has the menu, and a call through a macro or
# through the renderer's own table (re.EndFrame).
#
# Usage: tests/check-call-sites.sh [root]
#   With a root (a scratch copy of the tree) the rows and the rule are checked
#   there and no mutant runs.
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-call-sites

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/callsites.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

cat > "${tmpd:?}/table" <<'EOF'
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short));
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisDecoded(info, read_frames)) { ... return; } *buffer = final_buffer;
src/client/cl_main.c@CL_Precache_f@FIX262@-@return; } CL_StartPrecache();
src/client/refresh/metal/common/rm_safe_window.h@rm_safe_window@FIX421@#if defined(__APPLE__) && TARGET_OS_IOS@if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner)) { rm_safe_area_corners(w, h, &safe, corner); r->x = safe.x; r->y = safe.y; r->w = safe.w; r->h = safe.h;
src/client/menu/qmenu.c@Menu_DrawStatusBar@FIX421@#if !defined(__APPLE__) || !TARGET_OS_IOS@#if !defined(__APPLE__) || !TARGET_OS_IOS else { Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0); } #endif
src/client/vid/vid.c@VID_LoadRenderer@FIX435@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@if (!VID_HasRenderer(vid_renderer->string)) { ... return false; } GetRefAPI = (GetRefAPI_t)Sys_LoadLibrary(reflib_path, "GetRefAPI", &reflib_handle);
src/common/filesystem.c@FS_InitFilesystem@TASK361@#if defined(FS_CHOSEN_DATADIR) && !defined(DEDICATED_ONLY);#ifndef DEDICATED_ONLY@FS_BuildGenericSearchPath(); ... FS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir);
src/client/vid/vid.c@VID_LoadRenderer@FIX432@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@Q_strlcpy(vid_loaded_renderer, STATIC_RENDERER_NAME, sizeof(vid_loaded_renderer));
src/client/vid/vid.c@VID_LoadRenderer@FIX432@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@Q_strlcpy(vid_loaded_renderer, vid_renderer->string, sizeof(vid_loaded_renderer));
src/client/cl_console.c@Con_DrawConsole@FIX432@-@int keep43 = Con_BackKeep43(con_backaspect->value, VID_RunningRenderer()); Con_BackRect(viddef.width, viddef.height, lines, keep43,
src/client/refresh/metal/rm_main.c@R_SetupGL@TASK375@-@&r_view.vp); ... &r_view.ext); r_view_out = r_view.vp;
src/client/refresh/metal/rm_main.c@RI_RenderFrame@TASK375@-@RM_MD5_ViewEnd(); if (!(fd->rdflags & RDF_NOWORLDMODEL)) { R_ViewSize(&r_view.vp, &r_view_out); }
src/client/vid/vid.c@VID_CheckChanges@FIX523@#ifdef STATIC_MODULES;#else;#ifdef __APPLE__;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES@cls.disable_screen = true; M_Covered(); while (!VID_LoadRenderer()) {
src/client/vid/vid.c@VID_LoadRenderer@TASK193@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@ri.Cvar_Get = Cvar_Get; ri.Cvar_Set = Cvar_SetByRenderer; ri.Cvar_SetValue = Cvar_SetValueByRenderer;
EOF

# file@function@why it may show a picture with no menu in it
cat > "${tmpd:?}/shown" <<'EOF'
src/client/menu/menu.c@CalibrateGyroFunc@one picture, its own message box, for a key of the player's on the page
src/client/menu/menu.c@CalibrationFinishedCallback@one picture, its own message box, at the end of what that began
src/client/menu/menu.c@SearchLocalGames@one picture, its own message box, before the page opens or for a key of the player's on it
src/client/vid/vid.c@VID_ReplayCall@a recorded run of the pins, which reads no key
EOF

# a line of source without its comments; incom is true inside one
cat > "${tmpd:?}/strip.awk" <<'EOF'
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
			incom = 1; i += 2
		} else { out = out c; i++ }
	}
	return out
}
EOF

# prints file@function for each function that calls R_EndFrame and neither M_Draw nor M_Covered
cat > "${tmpd:?}/shown.awk" <<'EOF'
function done() {
	if (shows && !says) print file "@" (name ? name : "(no function)")
	shows = says = 0; name = ""
}
FNR == 1 { done(); incom = 0; file = FILENAME }
{ line = strip($0) }
match(line, /^[A-Za-z_][A-Za-z_0-9]*[ \t]*\(/) {
	done()
	name = substr(line, 1, RLENGTH); sub(/[ \t]*\($/, "", name)
	line = substr(line, RLENGTH + 1)
}
line ~ /(^|[^A-Za-z_0-9])R_EndFrame[ \t]*\(/ { shows = 1 }
line ~ /(^|[^A-Za-z_0-9])(M_Draw|M_Covered)[ \t]*\(/ { says = 1 }
line ~ /^}/ { done() }
END { done() }
EOF

# the analysis of one row: prints what is wrong and exits 1, or prints the
# numbers of the source lines that hold the row's text
cat > "${tmpd:?}/site.awk" <<'EOF'
function squeeze(s) { gsub(/[ \t\r]/, "", s); return s }
function die(msg) { print msg; exit 1 }
# the line that holds position p of the flattened body
function lineof(p,    i) {
	for (i = last; i > first; i--)
		if (start[i] <= p) break
	return i
}
function mark(p, n,    i, a, b) {
	a = lineof(p); b = lineof(p + n - 1)
	for (i = a; i <= b; i++)
		if (substr(body, start[i], len[i]) ~ /[^{}]/) held[i] = 1
}
{ src[NR] = strip($0) }
END {
	head = ENVIRON["FUNC"] "("
	for (i = 1; i <= NR; i++)
		if (index(src[i], head) == 1) { defs++; first = i }
	if (defs == 0) die("the function is gone")
	if (defs > 1) die("the function is defined " defs " times")
	n = split(ENVIRON["GUARD"], guard, ";")
	body = ""
	for (i = first; i <= NR; i++) {
		s = squeeze(src[i])
		# "if" covers #ifdef and #ifndef too
		if (s ~ /^#(if|elif|else)/ && s != squeeze(guard[++k]))
			die("a preprocessor conditional that is not the next of the row's guard: " src[i])
		start[i] = length(body) + 1; len[i] = length(s)
		body = body s; last = i
		if (src[i] ~ /^}/) break
	}
	if (match(body, /if\((0|false)\)/))
		die("the body holds if (" substr(body, RSTART + 3, RLENGTH - 4) ")")
	text = ENVIRON["TEXT"]
	gap = index(text, " ... ")
	a = squeeze(gap ? substr(text, 1, gap - 1) : text)
	b = squeeze(gap ? substr(text, gap + 5) : "")
	from = 1
	while ((a b) ~ /[^{}]/ && (at = index(substr(body, from), a)) > 0) {
		p = from + at - 1
		from = p + 1
		if (gap) {
			rest = substr(body, p + length(a))
			q = index(rest, b)
			if (!q || substr(rest, 1, q - 1) ~ /[{}]/) continue
			mark(p + length(a) + q - 1, length(b))
		}
		mark(p, length(a))
		if (k < n && ENVIRON["GUARD"] != "-")
			die("a preprocessor conditional of the row's guard is gone: " guard[k + 1])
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
	hint=" (the header of tests/check-call-sites.sh says what a row holds and what is refused)"
	case "@$file@$func@$fix@$guard@$text@" in
	*@@*) echo "$me: a row is missing a field (file@function@fix@guard@text): $file@$func@$fix@$guard@$text"; return 1 ;;
	esac
	if [ ! -f "$1/$file" ]; then
		echo "$me: $fix: $file: $func: the file is gone$hint"
		return 1
	fi
	if ! lines=$(FUNC=$func GUARD=$guard TEXT=$text awk -f "${tmpd:?}/strip.awk" -f "${tmpd:?}/site.awk" "$1/$file"); then
		printf '%s\n' "$me: $fix: $file: $func: ${lines:-awk failed}$hint"
		return 1
	fi
}

# rows TABLE ROOT: every row of TABLE read under ROOT, and at least one
rows() {
	n=0
	bad=0
	while IFS=@ read -r file func fix guard text; do
		n=$((n + 1))
		row "$2" || bad=1
	done < "$1"
	[ "$n" -gt 0 ] || { echo "$me: the table is empty"; return 1; }
	return "$bad"
}

# shown ROOT: the pictures without the menu under ROOT are those of the list
shown() {
	files=$(cd "$1" && find src/client -name refresh -prune -o -name '*.[cm]' -print)
	[ -n "$files" ] || { echo "$me: FIX523: no source file under src/client"; return 1; }
	# shellcheck disable=SC2086
	(cd "$1" && awk -f "${tmpd:?}/strip.awk" -f "${tmpd:?}/shown.awk" $files) | sort -u > "${tmpd:?}/got"
	cut -d@ -f1,2 "${tmpd:?}/shown" | sort > "${tmpd:?}/may"
	comm -23 "${tmpd:?}/got" "${tmpd:?}/may" | sed "s/@/: /;s/^/$me: FIX523: /;s/\$/: shows a picture without the menu: draw it (M_Draw), or say that it is gone (M_Covered)/" > "${tmpd:?}/wrong"
	comm -13 "${tmpd:?}/got" "${tmpd:?}/may" | sed "s/@/: /;s/^/$me: FIX523: /;s/\$/: is listed as one that shows a picture without the menu, and does not/" >> "${tmpd:?}/wrong"
	cat "${tmpd:?}/wrong"
	[ ! -s "${tmpd:?}/wrong" ]
}

rows "${tmpd:?}/table" "${1:-.}" || exit 1
shown "${1:-.}" || exit 1
if [ -n "${1:-}" ]; then
	echo "$me: ok, rules only"
	exit 0
fi
fail=0

# edit MODE: the row's file on stdin, changed at the row's lines, on stdout.
# "drop" removes line $at; the others act on the lines from $a to $b
edit() {
	FUNC=$func awk -v mode="$1" -v at="${at:-0}" -v a="$a" -v b="$b" -v held=" $held " '
	mode == "drop" && NR == at { next }
	mode == "gone" && index($0, ENVIRON["FUNC"] "(") == 1 { sub(/\(/, "_gone(") }
	NR == a && mode == "if0" { print "\tif (0) {" }
	NR == a && mode == "hashif0" { print "#if 0" }
	NR == a && mode ~ /^#/ { print mode }
	NR >= a && NR <= b && mode == "comment" && $0 !~ /^[ \t]*#/ { $0 = "//" $0 }
	NR == a && mode == "ignored" { sub(/if *\(/, "(void)(") }
	mode == "reflow" && index(held, " " NR " ") && $0 !~ /^[ \t]*#|["\047]|\/[\/*]|\*\// {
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

# refused NAME REASON: the copy under $mut differs, and the row refuses it with
# a message that names the fix, the file and the function and gives REASON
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
		"$me: $fix: $file: $func: $2"*) ;;
		*)
			echo "$me: mutant $1 of $fix $func: wanted '$fix: $file: $func: $2', got: $got"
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
		refused "drop-line-$at" "the body no longer holds"
	done
	at=0
	for mode in comment if0 hashif0 "#ifdef X" "#ifndef X" "#elif X" "#else" gone twice; do
		case $mode in
		comment) why="the body no longer holds" ;;
		if0) why="the body holds if (0)" ;;
		gone) why="the function is gone" ;;
		twice) why="the function is defined 2 times" ;;
		*) why="a preprocessor conditional" ;;
		esac
		fresh
		edit "$mode" < "$file" > "$mut/$file"
		refused "$mode" "$why"
	done
	case $text in "if ("* | "if("*)
		fresh
		edit ignored < "$file" > "$mut/$file"
		refused result-ignored "the body no longer holds"
	esac
	rm -f "${mut:?}/$file"
	refused file-gone "the file is gone"

	# spaces, line breaks and a comment inside the site do not matter
	fresh
	edit reflow < "$file" > "$mut/$file"
	cmp -s "$file" "$mut/$file" || reflowed=1
	row "$mut" || { echo "$me: a reflowed $fix $func was refused"; fail=1; }
	# nor does a CR at every line end
	fresh
	awk '{ print $0 "\r" }' "$file" > "$mut/$file"
	row "$mut" || { echo "$me: a CR copy of $fix $func was refused"; fail=1; }
done < "${tmpd:?}/table"
[ "${reflowed:-}" ] || { echo "$me: the reflow changed no file"; fail=1; }

# hand-made mutants, for what a row cannot make by itself
# hand NAME PATTERN SCRIPT [REASON]: the sed script applied to the file of the
# first row that holds PATTERN
hand() {
	IFS=@ read -r file func fix guard text <<EOF
$(grep -F -m 1 "$2" "${tmpd:?}/table")
EOF
	fresh
	sed -e "$3" "$file" > "$mut/$file"
	refused "$1" "${4:-the body no longer holds}"
}
# the call moved inside the old-demo branch, before its return
hand precache-in-old-demo-branch CL_StartPrecache '/^CL_Precache_f(/,/^}/{s/^\tCL_StartPrecache();$//;s/^\(\t\tCL_PrepRefresh();\)$/\1 CL_StartPrecache();/;}'
# the result read the wrong way round
hand wavinfo-inverted S_VorbisWavinfo 's/if (!S_VorbisWavinfo(/if (S_VorbisWavinfo(/'
# the call left in place but no longer a refusal
hand decoded-no-return S_VorbisDecoded '/S_VorbisDecoded(/,/return;/s/return;/;/'
# the refusal made to return only on an "else": braces inside "..."
hand decoded-return-in-else S_VorbisDecoded '/S_VorbisDecoded(/,/return;/s/return;/} else { return;/'
# an empty "#else" added before the row's own "#endif"
hand statusbar-else-branch Menu_DrawStatusBar '/^Menu_DrawStatusBar(/,/^}/s/^#endif$/#else\
#endif/' "a preprocessor conditional"
# only "//" refuses one commented-out line, only the body's end a moved site
hand decoded-line-commented S_VorbisDecoded 's/if (!S_VorbisDecoded(/\/\/ &/'
hand precache-in-next-function CL_StartPrecache '/^CL_Precache_f(/,/^}/{s/^\tCL_StartPrecache();$//;s/^}$/}\
void\
CL_Other(void)\
{ if (cls.state) { return; } CL_StartPrecache();\
}/;}'
hand corners-if-false rm_safe_area_corners 's/^\([[:space:]]*\)rm_safe_area_corners(/\1if (false) rm_safe_area_corners(/' "the body holds if (false)"

# the call that loads the renderer library moved in front of the refusal
hand load-before-refusal VID_HasRenderer '/\/\/ Check if the renderer libs exists\./s/.*/	GetRefAPI = (GetRefAPI_t)Sys_LoadLibrary(reflib_path, "GetRefAPI", \&reflib_handle);/;/\/\/ Mkay, /{n;d;}'
# a conditional of the row's guard, once more than the guard holds it
hand guard-listed-twice VID_HasRenderer '/\/\/ Check if the renderer libs exists\./s/.*/#ifdef STATIC_MODULES/' "a preprocessor conditional"

# the last conditional of the guard gone, the text still there
hand guard-last-gone VID_HasRenderer '/STATIC_RENDERER_NAME, sizeof(vid_loaded_renderer));/{n;d;}' "a preprocessor conditional of the row's guard is gone"
# the window asked before there is a search path to look in
hand choose-before-search-path FS_ChooseGameData 's/^\tFS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir);$//;s/^\tFS_BuildGenericSearchPath();$/\tFS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir); FS_BuildGenericSearchPath();/'
hand console-result-ignored Con_BackKeep43 's/int keep43 = Con_BackKeep43(/int keep43 = 0; (void)Con_BackKeep43(/'

# accepted PATTERN LINE: LINE put just above the site of the first row that
# holds PATTERN is harmless
accepted() {
	IFS=@ read -r file func fix guard text <<EOF
$(grep -F -m 1 "$1" "${tmpd:?}/table")
EOF
	row .
	fresh
	ADD=$2 awk -v a="${lines%% *}" 'NR == a { print ENVIRON["ADD"] } { print }' "$file" > "$mut/$file"
	row "$mut" || { echo "$me: a harmless line was refused: $2"; fail=1; }
}
accepted CL_StartPrecache 'Com_Printf("CL_Precache_f( #if /*");'
accepted CL_StartPrecache 'Com_Printf("\"/*");'
accepted CL_StartPrecache "c = '\"'; /* if (0) */"
accepted CL_StartPrecache '/* no longer
if (0) */'
# the text is found past an earlier line that only starts like it
accepted S_VorbisDecoded 'if (!S_VorbisDecoded(info, read_frames)) { x(); }'

# unrowed NAME REASON GOT: a refusal that no row of the table makes
unrowed() {
	m=$((m + 1))
	case $3 in
	"$me: $2"*accepted) echo "$me: mutant $1 was NOT refused"; fail=1 ;;
	"$me: $2"*) ;;
	*)
		echo "$me: mutant $1: wanted '$2', got: ${3:-accepted}"
		fail=1
		;;
	esac
}
# one refused row fails the run, whatever follows it
{ echo 'gone.c@f@X@-@t'; sed -n 1p "${tmpd:?}/table"; } > "${tmpd:?}/two"
unrowed bad-row-first "X: gone.c: f: the file is gone" "$(rows "${tmpd:?}/two" . && echo accepted)"
sed -n '1s/^\([^@]*@[^@]*\)@[^@]*@/\1@@/p' "${tmpd:?}/table" > "${tmpd:?}/two"
unrowed missing-field "a row is missing a field" "$(rows "${tmpd:?}/two" . && echo accepted)"
unrowed empty-table "the table is empty" "$(rows /dev/null . && echo accepted)"
for text in 'CL_StartPrecache(); // x();' 'CL_StartPrecache(); /* x */' ' ' '}' 'CL_PrepRefresh();...return;'; do
	unrowed "text '$text'" "X: src/client/cl_main.c: CL_Precache_f: the body no longer holds" "$(echo "src/client/cl_main.c@CL_Precache_f@X@-@$text" | rows /dev/stdin . && echo accepted)"
done

# pictures NAME FILE SCRIPT REASON: the rule refuses the sed script's change of FILE
pictures() {
	rm -rf "${mut:?}"
	mkdir -p "$mut/src/client/menu" "$mut/src/client/vid"
	for file in src/client/cl_screen.c src/client/menu/menu.c src/client/vid/vid.c; do
		cp "$file" "$mut/$file"
	done
	shown "$mut" || { echo "$me: the rule refused an unchanged copy"; fail=1; }
	sed -e "$3" "$2" > "$mut/$2"
	unrowed "$1" "FIX523: $2: $4" "$(shown "$mut" && echo accepted)"
}
screen=src/client/cl_screen.c
alone=": shows a picture without the menu"
pictures timerefresh-says-nothing "$screen" '/^SCR_TimeRefresh_f(/,/^}/s/M_Covered();//' "SCR_TimeRefresh_f$alone"
pictures timerefresh-commented "$screen" '/^SCR_TimeRefresh_f(/,/^}/s/M_Covered();/\/* & *\//' "SCR_TimeRefresh_f$alone"
pictures screen-without-menu "$screen" '/^SCR_UpdateScreen(/,/^}/s/M_Draw();//' "SCR_UpdateScreen$alone"
pictures another-function "$screen" '$a\
void\
SCR_Other(void)\
{\
	R_EndFrame();\
}' "SCR_Other$alone"
pictures another-in-one-line "$screen" '$a\
void SCR_Other(void) { R_EndFrame(); }' "(no function)$alone"
pictures listed-for-nothing src/client/menu/menu.c '/^SearchLocalGames(/,/^}/s/R_EndFrame();//' "SearchLocalGames: is listed"

[ "$fail" = 0 ] || exit 1
echo "$me: ok, $(grep -c . "${tmpd:?}/table") rows, $m mutants refused"
