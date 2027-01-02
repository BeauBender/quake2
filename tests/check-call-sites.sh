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
# And two rules on the cvars that the renderer's side writes (TASK381):
#   window   src/client/vid/glimp_sdl3.c calls no function of cvar.c but
#            Cvar_Get, Cvar_Variable* and the two that write for the renderer
#            (Cvar_SetByRenderer, Cvar_SetValueByRenderer), so what the window
#            corrects is no line's (FIX508); Cvar_SetByNobody("vid_displayindex",
#            the client's own limit (TASK379), is the one exception.
#   reports  each cvar that a file of src/client/refresh/metal writes by its
#            name is declared in src/common/header/cvar_reports.h, or is one of
#            the settings in $corrected, not both; and each one declared there
#            is written. NOT caught: a name that is no string in the call (the
#            ray tracing switches), a call broken before the name.
#
# Usage: tests/check-call-sites.sh [root]
#   With a root (a scratch copy of the tree) the rows and the rule are checked
#   there and no mutant runs.
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-call-sites

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/callsites.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

cat > "${tmpd:?}/table" <<'EOF'
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short));
src/client/sound/ogg.c@OGG_LoadAsWav@FIX105@-@if (!S_VorbisDecoded(info, read_frames)) { ... return; } *buffer = final_buffer;
src/client/cl_main.c@CL_Precache_f@FIX262@-@return; } CL_StartPrecache();
src/client/refresh/metal/common/rm_safe_window.h@rm_safe_window@FIX421@#if defined(__APPLE__) && TARGET_OS_IOS@if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner)) { rm_safe_area_corners(w, h, &safe, corner); r->x = safe.x; r->y = safe.y; r->w = safe.w; r->h = safe.h;
src/client/menu/qmenu.c@Menu_DrawStatusBar@FIX421@-@else if (VidRules_Has(PLATITEM_EMPTYBAR)) { Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0); }
src/client/vid/vid.c@VID_LoadRenderer@FIX435@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@if (!VID_HasRenderer(vid_renderer->string)) { ... return false; } GetRefAPI = (GetRefAPI_t)Sys_LoadLibrary(reflib_path, "GetRefAPI", &reflib_handle);
src/common/filesystem.c@FS_InitFilesystem@TASK361@#if defined(FS_CHOSEN_DATADIR) && !defined(DEDICATED_ONLY);#ifndef DEDICATED_ONLY@FS_BuildGenericSearchPath(); ... FS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir);
src/client/vid/vid.c@VID_LoadRenderer@FIX432@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@Q_strlcpy(vid_loaded_renderer, VID_DEFAULT_RENDERER, sizeof(vid_loaded_renderer));
src/client/vid/vid.c@VID_LoadRenderer@FIX432@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@Q_strlcpy(vid_loaded_renderer, vid_renderer->string, sizeof(vid_loaded_renderer));
src/client/cl_console.c@Con_DrawConsole@FIX432@-@int keep43 = Con_BackKeep43(con_backaspect->value); Con_BackRect(viddef.width, viddef.height, lines, keep43,
src/client/refresh/metal/rm_main.c@R_SetupGL@TASK375@-@&r_view.vp); ... &r_view.ext); r_view_out = r_view.vp;
src/client/refresh/metal/rm_main.c@RI_RenderFrame@TASK375@-@RM_MD5_ViewEnd(); if (!(fd->rdflags & RDF_NOWORLDMODEL)) { R_ViewSize(&r_view.vp, &r_view_out); }
src/client/vid/vid.c@VID_CheckChanges@FIX523@#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@cls.disable_screen = true; M_Covered(); while (!VID_LoadRenderer()) {
src/client/vid/vid.c@VID_LoadRenderer@TASK193@#ifndef STATIC_MODULES;#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@ri.Cvar_Get = Cvar_Get; ri.Cvar_Set = Cvar_SetByRenderer; ri.Cvar_SetValue = Cvar_SetValueByRenderer;
src/client/input/sdl3.c@IN_TouchEvent@FIX533@-@int w, h; cls.input_time = cls.realtime; if (type == SDL_EVENT_FINGER_UP
src/client/refresh/metal/rm_main.c@R_HoldBegin@FIX533@-@if (what == RM_HOLD_SHOW) { rmb_keep_show(); RM_FX_Still(1); }
src/client/vid/vid.c@VID_CheckChanges@FIX508@#ifndef STATIC_MODULES;#ifdef STATIC_MODULES;#else;#ifdef STATIC_MODULES;#else@cls.disable_screen = false; Cvar_RendererRead(true); VID_MenuRestarted();
src/client/vid/vid.c@VID_Init@FIX543@#if defined(TARGET_OS_IOS) && TARGET_OS_IOS;#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE;#elif defined(TARGET_OS_OSX) && TARGET_OS_OSX@FS_RequireGameData(); ... VID_CheckChanges();
src/client/refresh/metal/rm_main.c@RI_RenderFrame@TASK425@-@R_WaterRipple(fd); } R_Bloom(fd); R_Mood(fd); if (rm_presentation == RM_PRES_RETRO) { R_RetroFinish(fd); } else if (rmb_hdr_on()) { R_HdrToneMap(fd); } if (hold == RM_HOLD_DRAW) { R_HoldEnd(fd); }
src/client/refresh/metal/rm_main.c@R_RenderViewDraw@TASK425@-@R_DrawAlphaSurfaces(&r_view); } R_PolyBlend(); R_DrawGlow(&r_view); }
src/client/refresh/metal/rm_main.c@R_RenderViewGB@TASK425@-@R_PolyBlend(); R_DrawGlow(&r_view); } RM_GB_End();
src/client/refresh/metal/rm_main.c@R_DrawEntitiesOnList@TASK425@-@R_DrawEntity(&r_newrefdef.entities[i], &depth_write); } } R_GlowKeep(); depth_write = 0;
src/client/refresh/metal/rm_main.c@R_DrawEntitiesSplit@TASK425@-@if (raster) { return; } R_GlowKeep(); depth_write = 0;
src/client/refresh/metal/rmb_gbuf.m@rmb_gbuf_pipe3d@TASK425@-@switch (rm_rtfx_pipe(pass_kind, pipe, view_surf, glow_target ? NULL : rm_rtfx_forward, &fx_fwd))
src/client/cl_main.c@CL_Init@TASK422@-@SCR_Init(); CL_MD5AutoBegin(); VID_Init();
src/client/cl_main.c@CL_Init@TASK422@-@CL_InitLocal(); CL_MD5AutoCopy(1000); Cbuf_Execute();
EOF

# the settings of the player's that the Metal renderer corrects; what else it writes is a report
corrected="gl1_intensity gl1_overbrightbits r_anisotropic r_metalfx r_metalfx_interp r_mode"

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

# window ROOT: what the window's code writes, it writes as the renderer
window() {
	f=src/client/vid/glimp_sdl3.c
	[ -f "$1/$f" ] || { echo "$me: FIX508: $f: the file is gone"; return 1; }
	awk -f "${tmpd:?}/strip.awk" -f /dev/stdin "$1/$f" > "${tmpd:?}/wrong" <<'EOF'
{
	line = strip($0)
	sub(/Cvar_SetByNobody\("vid_displayindex",/, "", line)
	while (match(line, /Cvar_[A-Za-z0-9_]+/)) {
		name = substr(line, RSTART, RLENGTH); line = substr(line, RSTART + RLENGTH)
		if (name !~ /^Cvar_(Get|Variable[A-Za-z]*|SetByRenderer|SetValueByRenderer)$/)
			print FNR ": " name
	}
}
EOF
	sed "s|^|$me: FIX508: $f: line |;s|\$|: a plain write counts as the running line's: use Cvar_SetByRenderer or Cvar_SetValueByRenderer|" "${tmpd:?}/wrong"
	[ ! -s "${tmpd:?}/wrong" ]
}

# reports ROOT: what the Metal renderer writes is declared as a report or is a setting that it corrects
reports() {
	h=src/common/header/cvar_reports.h
	sed -n 's/^[[:space:]]*{ "\([a-z0-9_]*\)", [01], [01] },$/\1/p' "$1/$h" | sort > "${tmpd:?}/may"
	(cd "$1" && find src/client/refresh/metal -name '*.[cmh]' -exec awk -f "${tmpd:?}/strip.awk" -f /dev/stdin {} + <<'EOF'
FNR == 1 { incom = 0 }
{
	line = strip($0)
	while (match(line, /ri\.Cvar_Set(Value)?[ \t]*\([ \t]*"[^"]*"/)) {
		name = substr(line, RSTART, RLENGTH); line = substr(line, RSTART + RLENGTH)
		sub(/^[^"]*"/, "", name); sub(/"$/, "", name); print name
	}
}
EOF
	) | sort -u > "${tmpd:?}/got"
	printf '%s\n' $corrected | sort > "${tmpd:?}/own"
	{
		comm -23 "${tmpd:?}/got" "${tmpd:?}/may" | comm -23 - "${tmpd:?}/own" | sed "s|\$|: the renderer writes it, and it is not declared in $h|"
		comm -13 "${tmpd:?}/got" "${tmpd:?}/may" | sed "s|\$|: declared in $h, and the renderer does not write it|"
		comm -12 "${tmpd:?}/may" "${tmpd:?}/own" | sed "s|\$|: declared in $h, and a setting that the renderer corrects|"
	} | sed "s|^|$me: TASK381: |" > "${tmpd:?}/wrong"
	cat "${tmpd:?}/wrong"
	[ -s "${tmpd:?}/may" ] || { echo "$me: TASK381: $h: declares nothing"; return 1; }
	[ ! -s "${tmpd:?}/wrong" ]
}

rows "${tmpd:?}/table" "${1:-.}" || exit 1
shown "${1:-.}" || exit 1
window "${1:-.}" || exit 1
reports "${1:-.}" || exit 1
if [ -n "${1:-}" ]; then
	echo "$me: ok, rules only"
	_ok=1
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
# the call that the row names, compiled out where it stands
hand statusbar-call-in-if Menu_DrawStatusBar '/^Menu_DrawStatusBar(/,/^}/s/^\t\tDraw_Fill(.*, 0);$/#if 0\
&\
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
hand guard-last-gone VID_HasRenderer '/VID_DEFAULT_RENDERER, sizeof(vid_loaded_renderer));/{n;d;}' "a preprocessor conditional of the row's guard is gone"
# the window asked before there is a search path to look in
hand choose-before-search-path FS_ChooseGameData 's/^\tFS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir);$//;s/^\tFS_BuildGenericSearchPath();$/\tFS_ChooseGameData(VID_OpenedByFinder, VID_AskDataDir); FS_BuildGenericSearchPath();/'
# the bloom after the tone map, after the kept picture of a menu is taken, and in the 2D layer that the client draws next
hand bloom-after-tonemap 'R_Bloom(fd)' '/^RI_RenderFrame(/,/^}/{s/^\tR_Bloom(fd);$//;s/^\t\tR_HdrToneMap(fd);$/& R_Bloom(fd);/;}'
hand bloom-after-hold 'R_Bloom(fd)' '/^RI_RenderFrame(/,/^}/{s/^\tR_Bloom(fd);$//;s/^\t\tR_HoldEnd(fd);$/& R_Bloom(fd);/;}'
hand bloom-in-2d 'R_Bloom(fd)' '/^RI_RenderFrame(/,/^}/s/^\tR_Bloom(fd);$//;s/^\trmb_pass_2d();$/& R_Bloom(fd);/'
# the sources drawn before the world has its depth, and after the view's pass is closed
hand glow-first 'R_DrawGlow(&r_view)' '/^R_RenderViewDraw(/,/^}/{s/^\tR_DrawGlow(&r_view);$//;s/^\tR_ClearNoWorld();$/R_DrawGlow(\&r_view); &/;}'
hand glow-after-view 'R_RenderViewGB@TASK425' '/^R_RenderViewGB(/,/^}/{s/^\t\tR_DrawGlow(&r_view);$//;s/^\tRM_GB_End();$/& R_DrawGlow(\&r_view);/;}'
# the depth kept after the translucent entities
hand glow-keep-late 'R_DrawEntitiesOnList@TASK425' '/^R_DrawEntitiesOnList(/,/^}/{s/^\tR_GlowKeep();$//;s/^}$/R_GlowKeep(); &/;}'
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

# writes NAME RULE FILE SCRIPT REASON: the rule refuses the sed script's change of FILE
writes() {
	rm -rf "${mut:?}"
	mkdir -p "$mut/src/client/vid" "$mut/src/client/refresh" "$mut/src/common/header"
	cp -R src/client/refresh/metal "$mut/src/client/refresh/"
	cp src/client/vid/glimp_sdl3.c "$mut/src/client/vid/"
	cp src/common/header/cvar_reports.h "$mut/src/common/header/"
	"$2" "$mut" || { echo "$me: the rule $2 refused an unchanged copy"; fail=1; }
	sed -e "$4" "$3" > "$mut/$3"
	unrowed "$1" "$5" "$("$2" "$mut" && echo accepted)"
}
glimp=src/client/vid/glimp_sdl3.c
for name in vid_rate r_mode vid_fullscreen r_msaa_samples; do
	writes "window-plain-$name" window "$glimp" "s/Cvar_SetValueByRenderer(\"$name\"/Cvar_SetValue(\"$name\"/" "FIX508: $glimp: line "
done
writes window-plain-set window "$glimp" '$a\
void X(void) { Cvar_Set("r_mode", "4"); }' "FIX508: $glimp: line "
writes window-another-name window "$glimp" 's/Cvar_SetByNobody("vid_displayindex"/Cvar_SetByNobody("vid_display"/' "FIX508: $glimp: line "
writes window-limit-plain window "$glimp" 's/Cvar_SetByNobody("vid_displayindex"/Cvar_SetValue("vid_displayindex"/' "FIX508: $glimp: line "
rmain=src/client/refresh/metal/rm_main.c
decl=src/common/header/cvar_reports.h
writes report-undeclared reports "$rmain" '$a\
void X(void) { ri.Cvar_Set("metal_new", "1"); }' "TASK381: metal_new: the renderer writes it"
writes report-row-gone reports "$decl" '/"metal_gpu_busy"/d' "TASK381: metal_gpu_busy: the renderer writes it"
writes report-for-nothing reports "$decl" 's/^\(.*\)"r_gpu"\(.*\)$/&\
\1"r_gone"\2/' "TASK381: r_gone: declared in"
writes report-and-setting reports "$decl" 's/^\(.*\)"r_gpu"\(.*\)$/&\
\1"r_mode"\2/' "TASK381: r_mode: declared in"
writes report-none reports "$decl" '/^\t{ "/d' "TASK381: "

[ "$fail" = 0 ] || exit 1
echo "$me: ok, $(grep -c . "${tmpd:?}/table") rows, $m mutants refused"
_ok=1
