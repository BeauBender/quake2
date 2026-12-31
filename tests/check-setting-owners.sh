#!/bin/sh
# Invariant (TASK379): each write of a setting (a cvar) outside src/common/cvar.c
# follows record 0021: who chose the
# value decides which function writes it. A wrong choice compiles and looks
# right, so tests/baselines/setting-owners.txt has a row for each writer:
#
#   <word> <file> <function> <name> <count> <reason>
#
#   word    who chose the value. The names that go with it are in words() below:
#           line, player, nobody, derived, back, lent, server, module. And
#           "player-reads": a player's write in a function that also reads a
#           value in force; the reason says why no server's number gets in.
#           And "line-reads" (FIX549): a line's write in a function that reads one,
#           which the engine may have lent. A command that counts from a value asks
#           Cvar_ValueAfterLoan or Cvar_AfterLoan and stays "line"; the reason says why not.
#   name    the function of cvar.c, "ri.Cvar_Set" for a renderer's, or
#           "->value", "->string", "->latched_string" for a write
#           into the structure itself
#   count   how often the function names it. A mention counts, not only a call,
#           so a pointer to a write and a macro that holds one need a row too.
#           "-" is the function of a mention outside every function.
#   reason  what the value is. It starts with "known: " where the name does not
#           go with the word: a write that does not follow the record yet.
#
# Refused: a write with no row; another count; a row for nothing, or twice; a
# row with no reason; a name that does not go with its word, but for a "known:";
# a "known:" where it does; "player" where the function reads a value in force
# (Cvar_VariableValue, Cvar_VariableString, Cvar_AfterLoan, "->value", "->string", also behind
# an array's element with one plain index or a function's result, and Held and Shown of
# the video pages), and
# "player-reads" where it does not; "line" and "line-reads" the same way; Cvar_Inc_f and
# Cvar_Toggle_f of cvar.c with "var->value" or "var->string"; a word that the place may not have (place());
# a function of cvar.c with "Set" in its name that goes with no word.
#
# And who SAVES (FIX548): a function that writes a file (fprintf, fwrite, fputs, fputc,
# putc, or a fopen that writes) or a setting named "..._saved" or ..._SAVED_CVAR, and
# reads a value in force, has a row "saves <file> <function> reads <count> <reason>".
# The player's own value for a file comes from Cvar_OwnString, which counts as no such
# read. The count is of the reads, so one more is red; it is "-" where the function
# writes no value of a setting at all.
#
# NOT seen: whether a word or a reason is true, which the reviewer and the unit
# tests say; a value in force that another function read or saves (the walk of slice 1 of
# the record is for that); a read of one behind a nested or a second index
# ("a[b[i]]->value", "a[i][j]->value"), as "(*name).value", with blanks before
# the arrow, or with "->value" alone on the next line; a call through a pointer
# or a macro, whose own row is where the name stands; a name that "##" puts together; a write into the
# structure through a pointer that is not declared "cvar_t *name" or stands in
# brackets, through the result of a function other than Cvar_Get and Cvar_FindVar
# or of a call that began on an earlier line, as "(*name).value", or into its flags; and
# "->modified", which every reader of a setting clears. NOT read: the game
# module (src/game), whose gi.cvar_set and gi.cvar_forceset come out in the two
# rows of sv_game.c; a "set" in a text that is queued, which belongs to its line;
# Cvar_Get, whose default is a new setting's; and Cvar_RestoreGame,
# Cvar_GetLatchedVars and Cvar_SavedApply, which take no value and find the
# owner themselves.
#
# Then one wrong write of each writer is made in a copy of its file, and must be
# refused (the table under "The check" of the record), and other mutants.
#
# Usage: tests/check-setting-owners.sh [--list]
#   --list prints what the source has: file, function, name, count, and "reads"
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-setting-owners
table=tests/baselines/setting-owners.txt

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/setowners.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# prints "file function name count reads|-" for each name that writes a setting
cat > "${tmpd:?}/scan.awk" <<'AWK'
# the line without comments, its strings and characters empty
function strip(line,    n, i, c, two, out) {
	if (!incom && line !~ /["\047\/]/) return line
	if (incom && !index(line, "*/")) return ""
	n = length(line); out = ""; i = 1
	while (i <= n) {
		c = substr(line, i, 1); two = substr(line, i, 2)
		if (incom) {
			if (two == "*/") { incom = 0; i += 2 } else i++
		} else if (c == "\"" || c == "\047") {
			for (i++; i <= n && substr(line, i, 1) != c; i++)
				if (substr(line, i, 1) == "\\") i++
			out = out c c; i++
		} else if (two == "//") {
			break
		} else if (two == "/*") {
			incom = 1; i += 2
		} else { out = out c; i++ }
	}
	return out
}
function done(    k) {
	for (k in seen) {
		row[++rows] = file " " (fn == "" ? "-" : fn) " " k " " seen[k] " " (reads > after ? "reads" : reads ? "after" : "-")
		if (k in field) of[rows] = field[k]
	}
	if (saves && reads) row[++rows] = file " " (fn == "" ? "-" : fn) " reads " reads " reads"
	split("", seen); split("", field); reads = after = saves = 0; fn = ""; body = 0
}
# the result of Cvar_Get or Cvar_FindVar is a setting
BEGIN { cvar[")"] = 1 }
FNR == 1 { done(); incom = 0; held = ""; file = FILENAME; sub(/^.*\/tree\//, "", file) }
{ line = held strip($0); held = "" }
# what is done with it stands on the next line
line ~ /->(value|string|latched_string)[ \t\r]*$/ && line !~ /^[ \t]*#/ { held = line " "; next }
line ~ /cvar_t/ {
	s = substr(line, index(line, "cvar_t"))
	while (match(s, /\*[ \t]*[A-Za-z_][A-Za-z_0-9]*/)) {
		w = substr(s, RSTART + 1, RLENGTH - 1); gsub(/[ \t]/, "", w)
		cvar[(file ~ /\.h$/) ? w : file " " w] = 1; s = substr(s, RSTART + RLENGTH)
	}
}
fn == "" && line ~ /^[A-Za-z_]/ && match(line, /[A-Za-z_][A-Za-z_0-9]*[ \t]*\(/) {
	done()
	fn = substr(line, RSTART, RLENGTH); sub(/[ \t]*\($/, "", fn)
	# the name of what is declared or defined here is no mention
	line = substr(line, RSTART + RLENGTH)
}
line ~ /Cvar_/ {
	s = line
	gsub(/IMPORT \*Cvar_/, "", s)
	while (match(s, /(ri(\.|->))?[A-Za-z_][A-Za-z_0-9]*/)) {
		w = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
		sub(/^ri->/, "ri.", w)
		if (w ~ /^Cvar_(Variable(Value|String)|(Value)?AfterLoan)$/) { reads++; after += (w ~ /AfterLoan/) }
		else if (w ~ /^(ri\.)?Cvar_([A-Za-z0-9]*Set|PutBack|Borrow$|GiveBack$|SavedAdd$)/) seen[w]++
	}
}
line ~ /->(value|string|latched_string)/ {
	s = line
	gsub(/\[[^][]*\][ \t]*->/, "->", s)
	while (match(s, /([A-Za-z_][A-Za-z_0-9]*|\)[ \t]*)->(value|string|latched_string)/)) {
		w = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
		sub(/^\)[ \t]*/, ")", w)
		if (s ~ /^[ \t]*(=[^=]|=$|\+\+|--|[-+*\/|&^]=)/) {
			if (w ~ /^\)/ && line !~ /Cvar_(Get|FindVar)[ \t]*\(/) continue
			at = index(w, "->")
			seen[substr(w, at)]++
			field[substr(w, at)] = field[substr(w, at)] " " substr(w, 1, at - 1)
		} else if (w ~ /->(value|string)$/) reads++
	}
}
# the video pages' own names for a value in force
line ~ /(^|[^A-Za-z_0-9])(Held|Shown)(Value)?[ \t]*\(/ { reads++ }
# it writes a file, or a setting that keeps others: their names stand in $0, for the strings of line are empty
line ~ /(^|[^A-Za-z_0-9])(v?fprintf|fwrite|fputs|fputc|putc)[ \t]*\(/ && line !~ /\([ \t]*std(err|out)|,[ \t]*std(err|out)[ \t]*\)/ { saves = 1 }
line ~ /fopen[ \t]*\(/ && $0 ~ /"[wa][b+x]*"/ { saves = 1 }
line ~ /Cvar_[A-Za-z]*(Set|Put)[A-Za-z]*[ \t]*\(/ && $0 ~ /SAVED_CVAR|_saved"/ { saves = 1 }
index(line, "{") { body = 1 }
# a declaration over several lines ends with its ";"
fn != "" && !body && line ~ /;[ \t\r]*$/ { done() }
line ~ /^}/ || (line ~ /^[^ \t#].*[;}][ \t\r]*$/) { done() }
END {
	done()
	for (i = 1; i <= rows; i++) {
		if (i in of) {
			n = split(of[i], v, " "); split(row[i], f, " "); hit = 0
			for (k = 1; k <= n; k++) if (v[k] in cvar || (f[1] " " v[k]) in cvar) hit++
			if (!hit) continue
			row[i] = f[1] " " f[2] " " f[3] " " hit " " f[5]
		}
		print row[i]
	}
}
AWK

# compares the table (first file) with what scan.awk printed (second)
cat > "${tmpd:?}/judge.awk" <<'AWK'
function words() {
	go["line"] = "Cvar_Set Cvar_SetValue Cvar_ForceSet Cvar_FullSet"
	go["player"] = "Cvar_SetByPlayer Cvar_SetValueByPlayer Cvar_ForceSetByPlayer"
	go["nobody"] = "Cvar_SetByNobody Cvar_SetByRenderer Cvar_SetValueByRenderer ri.Cvar_Set ri.Cvar_SetValue"
	go["derived"] = "Cvar_SetFrom Cvar_SetValueFrom"
	go["back"] = "Cvar_PutBackWhole Cvar_SetBack Cvar_PutBack Cvar_PutBackAfterLoan"
	go["lent"] = "Cvar_Borrow Cvar_GiveBack"
	go["server"] = "Cvar_SetByServer Cvar_SavedAdd"
	go["module"] = "Cvar_SetByGame"
	go["player-reads"] = go["player"]
	go["line-reads"] = go["line"]
	go["saves"] = "reads"
}
function goes(word, name) { return index(" " go[word] " ", " " name " ") > 0 }
function first(list) { sub(/ .*/, "", list); return list }
# the words that a file may not have
function place(file, word) {
	if (file ~ /^src\/client\/refresh\// || file == "src/client/vid/glimp_sdl3.c") return word == "nobody"
	if (file ~ /^src\/client\/menu\// && word ~ /^line/) return 0
	if (word == "module") return file == "src/server/sv_game.c"
	if (word == "server") return file ~ /^src\/(client\/cl_parse|server\/sv_save)\.c$/
	return 1
}
function use(file) {
	if (file ~ /^src\/client\/refresh\//) return "ri.Cvar_Set, which writes in nobody's name"
	if (file == "src/client/vid/glimp_sdl3.c") return "Cvar_SetByNobody, or Cvar_SetByRenderer for what the renderer refuses"
	return ((file ~ /^src\/client\/menu\//) ? "" : "Cvar_Set for the text of the line that runs, ") \
		"Cvar_SetByPlayer for a choice of the player's, Cvar_SetByNobody for a limit, a report or a state, Cvar_SetFrom for what comes from another setting, Cvar_PutBackWhole for an old value, Cvar_Borrow for a while"
}
function bad(text) { print "check-setting-owners: " text; n++ }
BEGIN { words() }
FNR == NR {
	if ($0 ~ /^#/ || NF == 0) next
	key = $2 " " $3 " " $4; at = $2 ": " $3 ": " $4 ": "
	rows++
	if (!($1 in go)) { bad(at "no such writer as \"" $1 "\""); next }
	if (NF < 6 || ($6 == "known:" && NF < 7)) bad(at "the row gives no reason")
	if (key in word) bad(at "two rows")
	word[key] = $1; count[key] = $5
	if (!place($2, $1)) bad(at "\"" $1 "\" is no writer for this file: use " use($2))
	known = ($6 == "known:")
	nknown += known
	if (!goes($1, $4) && !known) bad(at "is not how \"" $1 "\" writes: use " first(go[$1]))
	if (goes($1, $4) && known) bad(at "is how \"" $1 "\" writes: the row is not \"known:\" any more")
	next
}
{
	key = $1 " " $2 " " $3; at = $1 ": " $2 ": " $3 ": "
	found++
	named = 0
	for (w in go) if (goes(w, $3)) named = 1
	if (!named && $3 !~ /^->/) bad(at "goes with no writer: give it a word in the check and in Decision 3")
	if (!(key in word) && $3 == "reads") { bad(at "it saves, and reads a value in force, which a server or the engine may have put there: use Cvar_OwnString, or give it a row \"saves\" with the reason"); next }
	if (!(key in word)) { bad(at "a write with no row. Who chose the value? Use " use($1)); next }
	got[key] = 1
	if ($4 != count[key] && !($3 == "reads" && count[key] == "-")) bad(at $4 " in the source, " count[key] " in the row")
	if (word[key] == "player" && goes("player", $3) && $5 != "-")
		bad(at "the function reads a value in force, which may be a server's: use Cvar_PlayersNumber or Cvar_OwnString, or say \"player-reads\" and why it is right")
	if (word[key] == "player-reads" && $5 == "-") bad(at "reads no value in force any more: \"player\"")
	if (word[key] == "line" && goes("line", $3) && $5 == "reads")
		bad(at "the function reads a value in force, which the engine may have lent: use Cvar_ValueAfterLoan or Cvar_AfterLoan, or say \"line-reads\" and why it is right")
	if (word[key] == "line-reads" && $5 != "reads") bad(at "reads no value in force any more: \"line\"")
}
END {
	if (!rows) bad("the table is empty")
	if (!found) bad("no write was found in src/")
	for (key in word) if (!(key in got)) { split(key, k, " "); bad(k[1] ": " k[2] ": " k[3] ": a row for nothing") }
	if (n) { print "check-setting-owners: a row is a line of tests/baselines/setting-owners.txt; Decision 3 of record 0021 says which function to use"; exit 1 }
	print rows " rows, " nknown " known"
}
AWK

find src \( -path src/game -o -path src/common/cvar.c \) -prune -o -type f \
	\( -name '*.c' -o -name '*.h' -o -name '*.m' -o -name '*.mm' -o -name '*.inc' -o -name '*.cpp' \) -print | sort > "${tmpd:?}/files"
[ -s "${tmpd:?}/files" ] || { echo "$me: no source under src/"; exit 1; }
# no file of src/ has a space in its name
xargs awk -f "${tmpd:?}/scan.awk" < "${tmpd:?}/files" | sort > "${tmpd:?}/got"
if [ "${1:-}" = --list ]; then
	cat "${tmpd:?}/got"
	_ok=1
	exit 0
fi
[ -f "$table" ] || { echo "$me: $table is missing"; exit 1; }
# the two commands of cvar.c that count from a value: what they do with one that is lent is in the unit tests
counts() { awk '/^Cvar_(Inc|Toggle)_f\(/, /^}/ { if (/^Cvar_/) at[$1] = 1; if (/var->(value|string)|Cvar_Variable(Value|String)/) bad = 1 }
	END { exit bad || !(("Cvar_Inc_f(void)" in at) && ("Cvar_Toggle_f(void)" in at)) }' "$1"; }
counts src/common/cvar.c || { echo "$me: Cvar_Inc_f or Cvar_Toggle_f reads the value in force, or is gone: use Cvar_AfterLoan"; exit 1; }
sum=$(awk -f "${tmpd:?}/judge.awk" "$table" "${tmpd:?}/got") || { printf '%s\n' "$sum"; exit 1; }

# The mutants. Only the changed file is read again, with the headers, which
# declare settings for others.
fail=0
m=0
xargs grep -l cvar_t < "${tmpd:?}/files" | grep '\.h$' > "${tmpd:?}/headers"

# judged TABLE FILE: the verdict with the copy of FILE under tree/
judged() {
	{
		awk -v f="$2" '$1 != f' "${tmpd:?}/got"
		xargs sh -c 'awk -f "$0" "$@"' "${tmpd:?}/scan.awk" "${tmpd:?}/tree/$2" < "${tmpd:?}/headers" | awk -v f="$2" '$1 == f'
	} > "${tmpd:?}/new"
	awk -f "${tmpd:?}/judge.awk" "$1" "${tmpd:?}/new"
}
# want NAME REASON VERDICT-FILE STATUS
want() {
	m=$((m + 1))
	if [ "$4" = 0 ]; then
		echo "$me: mutant $1 was NOT refused"; fail=1
	elif ! grep -qF -- "$2" "$3"; then
		echo "$me: mutant $1: wanted \"$2\", got:"; cat "$3"; fail=1
	fi
}
# wrong NAME FILE SED-SCRIPT REASON: the changed copy of FILE is refused
wrong() {
	mkdir -p "${tmpd:?}/tree/$(dirname "$2")"
	sed -e "$3" "$2" > "${tmpd:?}/tree/$2"
	if cmp -s "$2" "${tmpd:?}/tree/$2"; then
		echo "$me: mutant $1 did not change $2"; fail=1
	fi
	rc=0
	judged "$table" "$2" > "${tmpd:?}/said" || rc=$?
	want "$1" "$2: $4" "${tmpd:?}/said" "$rc"
}
# row NAME SED-SCRIPT REASON: the changed table is refused
row() {
	sed -e "$2" "$table" > "${tmpd:?}/table"
	if cmp -s "$table" "${tmpd:?}/table"; then
		echo "$me: mutant $1 did not change the table"; fail=1
	fi
	rc=0
	awk -f "${tmpd:?}/judge.awk" "${tmpd:?}/table" "${tmpd:?}/got" > "${tmpd:?}/said" || rc=$?
	want "$1" "$3" "${tmpd:?}/said" "$rc"
}

menu=src/client/menu/menu.c
screen=src/client/cl_screen.c
new="a write with no row. Who chose the value? Use "
# one wrong write of each writer, as the record has them
wrong player "$menu" '/^GyroModeFunc(/,/^}/s/SetValueByPlayer/SetValue/' "GyroModeFunc: Cvar_SetValue: ${new}Cvar_SetByPlayer"
wrong player-reads-in-force "$menu" 's/Cvar_PlayersNumber("gyro_accel_lower_thresh")/Cvar_VariableValue("gyro_accel_lower_thresh")/' "GyroAcceThreshFunc: Cvar_SetValueByPlayer: the function reads a value in force"
wrong player-reads-after-loan "$menu" 's/Cvar_PlayersNumber("gyro_accel_lower_thresh")/atof(Cvar_AfterLoan("gyro_accel_lower_thresh", NULL, NULL))/' "GyroAcceThreshFunc: Cvar_SetValueByPlayer: the function reads a value in force"
# the value in force through a function's result and through an array
for v in 'Cvar_Get("crosshair", "0", CVAR_ARCHIVE)->value' 'Cvar_FindVar("crosshair")->value' 'atof(Cvar_FindVar("crosshair")->string)' 'm_cvars[i]->value'; do
	wrong "player-reads $v" "$menu" "/^CrosshairFunc(/,/^}/s/\(Cvar_SetValueByPlayer(\"crosshair\", \).*;/\1$v);/" "CrosshairFunc: Cvar_SetValueByPlayer: the function reads a value in force"
done
wrong server src/client/cl_parse.c 's/Cvar_SetByServer("game"/Cvar_Set("game"/' "CL_ParseServerData: Cvar_Set: $new"
wrong module src/server/sv_game.c '/^PF_CvarSet(/,/^}/s/Cvar_SetByGame(var_name, value, false)/Cvar_Set(var_name, value)/' "PF_CvarSet: Cvar_Set: $new"
wrong nobody "$screen" 's/Cvar_SetByNobody("viewsize", "100")/Cvar_Set("viewsize", "100")/' "SCR_CalcVrect: Cvar_Set: $new"
wrong nobody-renderer src/client/vid/vid.c 's/ri.Cvar_Set = Cvar_SetByRenderer/ri.Cvar_Set = Cvar_Set/' "VID_LoadRenderer: Cvar_Set: $new"
wrong derived src/client/input/sdl3.c 's/Cvar_SetValueFrom("joy_yawspeed", \(.*\), "joy_sensitivity")/Cvar_SetValueByPlayer("joy_yawspeed", \1)/' "IN_WriteJoyPreset: Cvar_SetValueByPlayer: $new"
wrong back "$menu" '/^M_FieldToCvar(/,/^}/s/Cvar_SetBack(/Cvar_Set(/' "M_FieldToCvar: Cvar_Set: $new"
wrong lent src/client/menu/optimize.c '/^Opt_Speed(/,/^}/s/Cvar_Borrow("timedemo"/Cvar_Set("timedemo"/' "Opt_Speed: Cvar_Set: 4 in the source, 3 in the row"
wrong line "$screen" '$a\
static void\
SCR_New_f(void)\
{\
	Cvar_SetByPlayer("viewsize", Cmd_Argv(1));\
}' "SCR_New_f: Cvar_SetByPlayer: ${new}Cvar_Set for the text of the line"
# other places and forms
wrong another-in-a-line "$screen" '$a\
static void SCR_New(void) { Cvar_SetValue("viewsize", 1); }' "SCR_New: Cvar_SetValue: $new"
wrong pointer "$screen" '$a\
static cvar_t *(*scr_set)(const char *, const char *) = Cvar_Set;' "-: Cvar_Set: $new"
wrong macro "$screen" '$a\
#define SCR_SET(v) Cvar_Set("viewsize", v)' "-: Cvar_Set: $new"
wrong direct "$screen" '/^SCR_CalcVrect(/,/^}/s/Cvar_SetByNobody("viewsize", "100")/scr_viewsize->value = 100/' "SCR_CalcVrect: ->value: $new"
wrong direct-found "$screen" '/^SCR_CalcVrect(/,/^}/s/Cvar_SetByNobody("viewsize", "100")/Cvar_FindVar("viewsize")->value = 100/' "SCR_CalcVrect: ->value: $new"
wrong direct-next-line "$screen" '/^SCR_CalcVrect(/,/^}/s/Cvar_SetByNobody("viewsize", "100")/scr_viewsize->value \/* the limit *\/\
			= 100/' "SCR_CalcVrect: ->value: $new"
wrong new-setter "$screen" 's/Cvar_SetByNobody("viewsize", "100")/Cvar_SetLimit("viewsize", "100")/' "SCR_CalcVrect: Cvar_SetLimit: goes with no writer"
wrong window src/client/vid/glimp_sdl3.c 's/Cvar_SetValueByRenderer("r_mode", 4)/Cvar_SetValue("r_mode", 4)/' "GLimp_InitGraphics: Cvar_SetValue: ${new}Cvar_SetByNobody, or Cvar_SetByRenderer"
wrong metal src/client/refresh/metal/rm_image.c '$a\
static void R_New(void) { ri.Cvar_Set("r_new", "1"); }' "R_New: ri.Cvar_Set: ${new}ri.Cvar_Set"
wrong gone "$screen" 's/Cvar_SetByNobody("scr_conspeed", "0.1")/;/' "SCR_RunConsole: Cvar_SetByNobody: a row for nothing"
wrong reads-no-more src/client/cl_keyboard.c '/^Key_Event(/,/^}/s/->value//g' "Key_Event: Cvar_SetByPlayer: reads no value in force any more"
# a command that counts from the value in force (FIX549)
wrong line-reads "$screen" 's/Cvar_ValueAfterLoan("viewsize") + 10/scr_viewsize->value + 10/' "SCR_SizeUp_f: Cvar_SetValue: the function reads a value in force"
for s in 's/!strcmp(text, "0")/!strcmp(var->string, "0")/' 's/^Cvar_Inc_f(/Cvar_Step_f(/' 's/^Cvar_Toggle_f(/Cvar_Step_f(/' \
	's/Cvar_ValueAfterLoan(var->name) + value/Cvar_VariableValue(var->name) + value/' \
	'/^Cvar_Toggle_f(/,/^}/s/Cvar_AfterLoan(var->name, NULL, NULL)/Cvar_VariableString(var->name)/'; do
	sed "$s" src/common/cvar.c > "${tmpd:?}/cvar.c"
	m=$((m + 1))
	if cmp -s src/common/cvar.c "${tmpd:?}/cvar.c" || counts "${tmpd:?}/cvar.c"; then
		echo "$me: mutant $s of cvar.c was NOT refused"; fail=1
	fi
done
# who saves: the two old faults (FIX541, FIX544), and a new place
in_force="reads: it saves, and reads a value in force"
wrong saves-again src/client/menu/videomenu.c '/^GfxSave(/,/^}/s/Cvar_OwnString(/Cvar_VariableString(/' "GfxSave: reads: 2 in the source, 1 in the row"
wrong saves-held src/client/menu/videomenu.c '/^GfxSave(/,/^}/s/Cvar_OwnString(/Held(/' "GfxSave: reads: 2 in the source, 1 in the row"
wrong saves-a-set src/client/menu/rtpreset.c '/^RTPreset_Save(/,/^}/s/Cvar_OwnString(/Cvar_VariableString(/' "RTPreset_Save: $in_force"
wrong saves-a-file "$screen" '$a\
static void SCR_New(FILE *f) { fputs(Cvar_VariableString("viewsize"), f); }' "SCR_New: $in_force"
wrong saves-a-setting "$screen" '$a\
static void SCR_New(void) { Cvar_SetByNobody("scr_saved", scr_viewsize->string); }' "SCR_New: $in_force"
# the table
row empty 's/^/#/' "the table is empty"
row no-reason 's/\( SCR_SizeUp_f Cvar_SetValue 1\) .*/\1/' "SCR_SizeUp_f: Cvar_SetValue: the row gives no reason"
row known-no-reason 's/\( ConsoleFunc Cvar_Set 1 known:\) .*/\1/' "ConsoleFunc: Cvar_Set: the row gives no reason"
row twice '/ SCR_SizeUp_f /{p;}' "SCR_SizeUp_f: Cvar_SetValue: two rows"
row no-such-word 's/^line \(.* SCR_SizeUp_f \)/engine \1/' 'SCR_SizeUp_f: Cvar_SetValue: no such writer as "engine"'
row wrong-word 's/^line \(.* SCR_SizeUp_f \)/player \1/' 'SCR_SizeUp_f: Cvar_SetValue: is not how "player" writes: use Cvar_SetByPlayer'
row menu-line 's/^nobody \(.* ConsoleFunc .* 1 \)known: /line \1/' 'ConsoleFunc: Cvar_Set: "line" is no writer for this file'
row module-elsewhere 's/^line \(.* SCR_SizeUp_f \)/module \1/' 'SCR_SizeUp_f: Cvar_SetValue: "module" is no writer for this file'
row known-for-nothing 's/\( SCR_SizeUp_f Cvar_SetValue 1\) /\1 known: /' 'SCR_SizeUp_f: Cvar_SetValue: is how "line" writes'

# harmless: a comment, a string, a comparison, a declaration, a read; and a
# declaration over two lines before a function that writes
mkdir -p "${tmpd:?}/tree/src/client"
{
	sed 's/^SCR_SizeUp_f(void)/SCR_New2(int a,\
	int b);\
void\
&/' "$screen"
	cat <<'EOC'
extern cvar_t *Cvar_Set(const char *var_name, const char *value);
static void
SCR_New(void)
{
	/* Cvar_Set("a", "1");
	   scr_viewsize->value = 1; */
	Com_Printf("Cvar_Set(\"a\") /*"); // Cvar_Set("a", "1");
	if (scr_viewsize->value == 1) { scr_viewsize->modified = false; }
	if (scr_viewsize->value
		== 1 || Cvar_FindVar("viewsize")->value == 1) { return; }
}
EOC
} > "${tmpd:?}/tree/$screen"
judged "$table" "$screen" > "${tmpd:?}/said" || { echo "$me: harmless lines were refused:"; cat "${tmpd:?}/said"; fail=1; }

[ "$fail" = 0 ] || exit 1
echo "$me: ok, $sum, $m mutants refused"
_ok=1
