#!/bin/sh
# Invariant (TASK284): what refuses a line that holds a server's bytes is one
# registry, and the registry equals tests/baselines/player-only-commands.txt.
#
# A server's svc_stufftext text enters the command buffer through
# Cbuf_AddServerText (src/client/cl_parse.c), and Cbuf_ExecutingServerText()
# is true while a line holding any of it runs, and while rcon runs a command
# in a game the client program hosts (Cmd_ExecuteServerString, FIX435).
# A command that a server may
# not run is registered with Cmd_AddPlayerCommand (or one first argument of
# it with Cmd_AddPlayerSubcommand), and Cmd_ExecuteLine refuses it in one
# place; a cvar a server line may not write is an entry of cvar_playeronly[]
# in src/common/cvar.c, or a row of cvar_reports[] in
# src/common/header/cvar_reports.h that says so (TASK381). This check reads every .c, .h, .m, .mm, .inc and .cpp
# file under src/, with comments removed, and fails when:
#
#  1. the registrations (command, local, subcommand and cvar lines) differ from the
#     baseline: a command dropped from the registry, or added without a
#     baseline line;
#  2. a registration does not name its command (and argument) as a string
#     literal on the call's own line, so the check cannot read it;
#  3. a function calls Cbuf_ExecutingServerText() and is not a reader line
#     of the baseline, or calls it more times than its line counts: a
#     refusal written inline, outside the registry. A reader line also
#     carries a kind (mark, defer or refuse) and a reason, and fails
#     without either, or as a second line for one function (FIX415); the
#     check does not read the function to see that the kind is true. A
#     function is named by the first name( on a line that starts at column 0,
#     a definition on one line included, and ends at a } in column 0;
#  4. the name Cbuf_ExecutingServerText appears, with or without a (, in
#     any form other than a call with its ( and ) on one line or its own
#     declaration and definition (column 0, "(void)"): a call split over
#     lines, a macro or a function pointer, which 3 could not count.
#
#  5. a command is not decided (FIX436): each one registered in src/ outside
#     src/game, in the engine or in a renderer, has one line of the baseline,
#     "command" (player-only), "local <name> <reason>" (Cmd_AddLocalCommand:
#     the text of the game that runs here may run it, that of a server on
#     another computer and of a demo may not, FIX455) or "open <name>
#     <reason>". It fails on a command
#     in no list, with its name and file, on a line for a command that nobody
#     registers or that another call registers, on a second line and on an
#     open or local line with no reason. The
#     names come from the calls of Cmd_AddCommand, Cmd_AddPlayerCommand,
#     Cmd_AddLocalCommand and Cmd_AddFunction, which those three wrap, so
#     every other use of the four
#     names in the files read (a name from a table or a macro, a pointer, a
#     call without its name and handler on one line, a fourth wrapper) fails
#     too: write one literal line for each command. A limit: the preprocessor
#     is not run, so a registration inside #if 0 counts as one, and its line
#     is not reported as gone.
#
#     A reason is a reviewer's reading of the handler. A second guard asks one
#     thing of it: when the check finds that the handler of an open or local command
#     writes the environment or a file, the reason starts with "writes"
#     (FIX414). The handler is the
#     definition of that name in its own file, else in its own directory,
#     else the only one in src/, and the check fails when it finds none or
#     several. A handler writes when its body, or the body of a function of
#     its own file that it calls, transitively, calls setenv, putenv or
#     unsetenv, or calls fopen or Q_fopen with anything but a literal
#     "r"/"rb" mode (freopen always, its mode never closes the call), or calls creat, or calls open (openat,
#     on its third argument) with anything but a literal O_RDONLY, optionally
#     OR'd with O_NOFOLLOW, O_NONBLOCK, O_CLOEXEC or O_DIRECTORY, on the
#     call's own line (a flags variable or a split call is a write)
#     (Com_Printf and Com_Error are not followed: they write the logfile).
#     A mode counts as a read only when the mode argument itself is a literal
#     "r" or "rb" that closes the call, so a conditional or an "a" before a
#     later "r" is a write. A function-like macro of the file is a
#     function of it.
#
#     What this guard cannot see: a write behind a function of another file,
#     the usual layout here (optimize, in optimize.c, wrote its presets in
#     rtpreset.c and passed), or behind a function pointer (screenshot);
#     rename, remove and unlink, which change files without opening one; an
#     object-like macro that stands for a writer; and a handler that ends the
#     game or changes a setting. Those are the reviewer's, with the list.
#
#  6. VID_HasRenderer (src/client/vid/vid.c) does not return false for a
#     name that is not a single file name (FS_GameDirValid) before it builds
#     the path (FIX435): a server may write vid_renderer, and vid.c is not in
#     the unit-test suite. The rule reads that function alone; that
#     VID_LoadRenderer asks it before it opens a library is the FIX435 row
#     of tests/check-call-sites.sh.
#
#  7. a function of src/client/menu/menu.c queues Cbuf_AddText(va())
#     or Cbuf_AddLine(va()) with a
#     name (%s) in it that M_NameFitsCommand did not pass before, in the same
#     function: a map or a mod whose name would be a second command (FIX435).
#
#  8. a function outside src/common/cvar.c writes a cvar (Cvar_Set, _ForceSet,
#     _FullSet, _SetByPlayer, _SetByServer, _SetByNobody, _SetBack, _SetByGame,
#     _PutBack, _PutBackWhole, _SetAfterLoan, _PutBackAfterLoan, _Borrow, Cbuf_SetCvarHeld) with a value that is no literal, no choice
#     of two and no va() of one number, and no "write" line of the baseline says whose
#     that value is, or the line counts fewer or more of them (FIX454). A value
#     that a server wrote must not count as the player's after it. The value is
#     read on the call's own line, or on the next one where the first ends
#     after the name; a constant anywhere else counts as none. The check holds
#     the list; that what a line says is true is the reviewer's and the unit
#     tests'.
#
#  9. the cvars that doc/050_commands.md says these texts may not set ("may set
#     the cvars ... , or take the value") are not those of cvar_playeronly[]
#     (FIX531).
#
# It then copies src/ to a scratch directory, applies each mutant below to
# the copy, requires the check to refuse it, restores the file and requires
# the check to pass again (the revert proof). Four harmless ones must pass: a
# comment that names the call, and three handlers that only read a file. The
# number of mutants is printed.
#
# Usage: tests/check-player-only-commands.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

baseline=tests/baselines/player-only-commands.txt
manual=doc/050_commands.md

if [ ! -f "$baseline" ] || [ ! -d src ]; then
	echo "check-player-only-commands: $baseline or src/ is missing"
	exit 1
fi

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/playeronly.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# The writer derivation of 5, in two stages so that a mutant rescans only the
# file it changes. The extract stage reads one file at a time and prints facts:
#   def FILE FN                  a function (or a function-like macro) defined
#   wr FILE FN WHY               its own body writes
#   calls FILE FN T1 T2 ...      the functions of FILE it calls
#   reg FILE KIND NAME HANDLER   a Cmd_AddCommand, Cmd_AddPlayerCommand,
#                                Cmd_AddLocalCommand or Cmd_AddFunction line
#   set FILE FN N                it writes a cvar N times with no constant (8)
#   ferr FILE LINE MESSAGE       a registration it cannot read
extract_awk='
function strip(line,    n, i, c, d, q, code) {
	n = length(line); code = ""; i = 1
	while (i <= n) {
		c = substr(line, i, 1)
		if (incom) {
			if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
		} else if (c == "\"" || c == "\047") {
			q = c; code = code c; i++
			while (i <= n) {
				d = substr(line, i, 1)
				code = code d
				if (d == "\\") { code = code substr(line, i + 1, 1); i += 2; continue }
				i++
				if (d == q) break
			}
		} else if (substr(line, i, 2) == "/*") {
			incom = 1; i += 2; code = code " "
		} else if (substr(line, i, 2) == "//") {
			break
		} else {
			code = code c; i++
		}
	}
	return code
}
# is the mode, the call second argument, itself a literal "r" or "rb" that
# closes the call: no conditional, no other literal, nothing after it
function readmode(after,    n, i, c, d, q, depth) {
	n = length(after); depth = 0; i = 1
	while (i <= n) {
		c = substr(after, i, 1)
		if (c == "\"" || c == "\047") {
			q = c; i++
			while (i <= n) {
				d = substr(after, i, 1)
				if (d == "\\") { i += 2; continue }
				i++
				if (d == q) break
			}
			continue
		}
		if (c == "(") { depth++ }
		else if (c == ")") { if (depth == 0) { return 0 }; depth-- }
		else if (c == "," && depth == 0) {
			return (substr(after, i + 1) ~ /^[ \t]*"[rb]+"[ \t]*\)/)
		}
		i++
	}
	return 0
}
# is the flags argument of open (the second) or openat (the third) a literal
# O_RDONLY set on the call own line: no write flag, no variable, no split
function openread(after, skip,    n, i, c, d, q, depth, fl, k) {
	n = length(after); depth = 0; k = 0
	i = 1
	while (i <= n) {
		c = substr(after, i, 1)
		if (c == "\"" || c == "\047") {
			q = c; i++
			while (i <= n) {
				d = substr(after, i, 1)
				if (d == "\\") { i += 2; continue }
				i++
				if (d == q) break
			}
			continue
		}
		if (c == "(") { depth++ }
		else if (c == ")") { if (depth == 0) { return 0 }; depth-- }
		else if (c == "," && depth == 0) {
			if (++k < skip) { i++; continue }
			# the flags must end in , or ) on this line: no match is a write
			fl = substr(after, i + 1)
			if (fl !~ /[,)]/) { return 0 }
			sub(/[,)].*$/, "", fl)
			return (fl ~ /^[ \t]*O_RDONLY([ \t]*[|][ \t]*O_(NOFOLLOW|NONBLOCK|CLOEXEC|DIRECTORY))*[ \t]*$/)
		}
		i++
	}
	return 0
}
# is the second argument of a cvar write a constant or one number
function constant(after) {
	sub(/^[^,]*,[ \t]*/, "", after)
	return (after ~ /^("[^"]*"|NULL|va\("%[id]",[^"]*\)|[^,"]*[?] "[^"]*" : "[^"]*")[ \t]*[,)]/)
}
function flush(    f, n, a, i, out) {
	for (f in isdef) {
		print "def " file " " f
		if (f in sets) { print "set " file " " f " " sets[f] }
		if (f in wr) { print "wr " file " " f " " wr[f] }
		n = split(calls[f], a, " "); out = ""
		for (i = 1; i <= n; i++) {
			if ((a[i] in isdef) && a[i] !~ /^(Com_Printf|Com_VPrintf|Com_DPrintf|Com_Error|Sys_Error)$/) {
				out = out " " a[i]
			}
		}
		if (out != "") { print "calls " file " " f out }
	}
	split("", isdef); split("", calls); split("", wr); split("", sets)
}
FNR == 1 { if (file != "") { flush() }; incom = 0; fn = ""; mac = ""; cont = 0; split_write = ""; file = FILENAME }
{
	code = strip($0)
	rest = code
	owner = fn
	# a function-like macro is the definition of its name, so a write behind it is seen
	if (code ~ /^[ \t]*#[ \t]*define[ \t]+[A-Za-z_][A-Za-z0-9_]*\(/ && !cont) {
		match(code, /define[ \t]+[A-Za-z_][A-Za-z0-9_]*\(/)
		mac = substr(code, RSTART, RLENGTH); sub(/^define[ \t]+/, "", mac); sub(/\($/, "", mac)
		isdef[mac] = 1
		rest = substr(code, RSTART + RLENGTH)
	} else if (code ~ /^[A-Za-z_]/ && !cont && code !~ /;[ \t]*$/ && match(code, /[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
		fn = substr(code, RSTART, RLENGTH); sub(/[ \t]*\($/, "", fn)
		isdef[fn] = 1
		owner = fn; rest = code
	}
	if (mac != "" && (cont || code ~ /^[ \t]*#[ \t]*define/)) { owner = mac }
	# the value of a cvar write whose name ended the line before
	if (split_write != "") {
		if (!constant("," code)) { sets[split_write]++ }
		split_write = ""
	}
	if (owner != "") {
		while (match(rest, /(^|[^A-Za-z0-9_])[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
			t = substr(rest, RSTART, RLENGTH)
			sub(/^[^A-Za-z_]/, "", t); sub(/[ \t]*\($/, "", t)
			after = substr(rest, RSTART + RLENGTH)
			if (t ~ /^(setenv|putenv|unsetenv)$/) {
				wr[owner] = t
			} else if (t == "creat") {
				wr[owner] = t
			} else if (t ~ /^(fopen|Q_fopen|_wfopen|freopen)$/) {
				# only a mode that is itself a literal "r" or "rb" is a read
				if (!readmode(after)) { wr[owner] = t }
			} else if (t == "open" || t == "openat") {
				if (!openread(after, (t == "open") ? 1 : 2)) { wr[owner] = t }
			} else if (t ~ /^(Cvar_(Set|ForceSet|FullSet|SetByPlayer|SetByServer|SetByNobody|SetBack|SetByGame|PutBack|PutBackWhole|SetAfterLoan|PutBackAfterLoan|Borrow)|Cbuf_SetCvarHeld)$/) {
				if (code !~ /^[ \t]/ || file == "src/common/cvar.c") { }
				else if (after ~ /^[^,]*,[ \t]*$/) { split_write = owner }
				else if (!constant(after)) { sets[owner]++ }
			}
			calls[owner] = calls[owner] " " t
			rest = after
		}
	}
	if (code ~ /\\[ \t]*$/) { cont = 1 } else { cont = 0; mac = "" }
	if (code ~ /^}/) { fn = "" }
	# a registration: the name and the handler on the call own line. What is
	# left of the four names after those, but for a declaration, the
	# renderers own pointer and the three calls that wrap Cmd_AddFunction, is
	# one that the check cannot read
	rest = code
	if (fn ~ /^Cmd_Add(Player|Local)?Command$/ && file == "src/common/cmdparser.c") {
		sub(/^\tCmd_AddFunction\(cmd_name, function\);$/, "", rest)
	}
	while (match(rest, /Cmd_Add((Player|Local)?Command|Function)[ \t]*\([ \t]*"[^"]*"[ \t]*,[ \t]*[A-Za-z_0-9]+/)) {
		s = substr(rest, RSTART, RLENGTH)
		rest = substr(rest, 1, RSTART - 1) substr(rest, RSTART + RLENGTH)
		kind = (s ~ /^Cmd_AddPlayerCommand/) ? "player" : (s ~ /^Cmd_AddLocalCommand/) ? "local" : "plain"
		h = s; sub(/^.*,[ \t]*/, "", h)
		nm = s; sub(/^[^"]*"/, "", nm); sub(/".*$/, "", nm)
		print "reg " file " " kind " " nm " " h
	}
	gsub(/"[^"]*"/, "", rest)
	if (rest ~ /Cmd_Add((Player|Local)?Command|Function)([^A-Za-z0-9_]|$)/ &&
		rest !~ /Cmd_Add((Player|Local)?Command|Function)\)?[ \t]*\(const char \*/ &&
		rest !~ /^\tri\.Cmd_AddCommand = Cmd_AddCommand;/) {
		print "ferr " file " " FNR " a command registration without a literal name and a handler name"
	}
}
END { if (file != "") { flush() } }
'

# The combine stage reads the facts of every file: "writer <kind> <command>
# <file> <handler> <why>" for each command whose handler writes, and "error"
# lines
combine_awk='
$1 == "def" { defs[$3] = defs[$3] " " $2; isdef[$2 SUBSEP $3] = 1 }
$1 == "wr" { wr[$2 SUBSEP $3] = $4 }
$1 == "calls" { c = $0; sub(/^calls [^ ]* [^ ]* /, "", c); calls[$2 SUBSEP $3] = c }
$1 == "reg" { nreg++; rfile[nreg] = $2; rkind[nreg] = $3; rname[nreg] = $4; rh[nreg] = $5 }
$1 == "ferr" { m = $0; sub(/^ferr [^ ]* [^ ]* /, "", m); print "error " $2 ":" $3 ": " m }
# the definition of name used from file: its own file, else its directory, else the only one
function resolve(name, from,    n, a, i, dir, hit, cnt, d) {
	if ((from SUBSEP name) in isdef) { return from }
	n = split(defs[name], a, " ")
	if (n == 0) { return "" }
	dir = from; sub(/[^\/]*$/, "", dir)
	cnt = 0
	for (i = 1; i <= n; i++) {
		d = a[i]; sub(/[^\/]*$/, "", d)
		if (d == dir) { cnt++; hit = a[i] }
	}
	if (cnt == 1) { return hit }
	if (cnt == 0 && n == 1) { return a[1] }
	return "?"
}
# does the function k reach a write through the functions of its file it calls
function reach(k,    n, a, i, c, kk, from) {
	if (k in wr) { return wr[k] }
	if (k in seen) { return "" }
	seen[k] = 1
	split(k, kp, SUBSEP); from = kp[1]
	n = split(calls[k], a, " ")
	for (i = 1; i <= n; i++) {
		kk = from SUBSEP a[i]
		c = reach(kk)
		if (c != "") { return c " via " a[i] }
	}
	return ""
}
END {
	for (r = 1; r <= nreg; r++) {
		h = rh[r]
		if (h == "NULL" || h == "0") { continue }
		f = resolve(h, rfile[r])
		if (f == "") {
			print "error " rfile[r] ": the handler " h " of " rname[r] " is defined nowhere, so the check cannot read it"
			continue
		}
		if (f == "?") {
			print "error " rfile[r] ": the handler " h " of " rname[r] " is defined more than once, so the check cannot read it"
			continue
		}
		delete seen
		w = reach(f SUBSEP h)
		if (w != "") { print "writer " rkind[r] " " rname[r] " " f " " h " " w }
	}
}
'

# sources: the files under src/ that hold code, but for the headers
sources() {
	find src -type f \( -name '*.c' -o -name '*.m' -o -name '*.mm' -o -name '*.inc' -o -name '*.cpp' \)
}

# facts ROOT OUT: the facts of every source file under ROOT/src outside src/game
facts() {
	(cd "$1" && {
		sources | grep -v '^src/game/'
		find src -type f -name '*.h' ! -path 'src/game/*' -exec grep -l -E 'Cmd_Add((Player|Local)?Command|Function)' {} +
	} | sort) > "${tmpd:?}/wfiles"

	if ! grep -qx 'src/client/cl_main.c' "${tmpd:?}/wfiles"; then
		echo "ferr $1 0 no client sources to read the registrations from" > "$2"
		return 0
	fi

	if ! (cd "$1" && xargs awk "$extract_awk" < "${tmpd:?}/wfiles") > "$2"; then
		echo "ferr $1 0 the writer scan failed" > "$2"
	fi
}

# refacts ROOT BASE FILE OUT: the facts BASE with those of FILE read again
refacts() {
	awk -v f="$3" '$2 != f' "$2" > "$4"
	if ! (cd "$1" && awk "$extract_awk" "$3") >> "$4"; then
		echo "ferr $3 0 the writer scan failed" >> "$4"
	fi
}

# writers FACTS: the combined writers and errors
writers() {
	if ! awk "$combine_awk" "$1" > "${tmpd:?}/wout"; then
		echo "error the writer scan failed"
		return 0
	fi

	sort -u "${tmpd:?}/wout"

	# a scan that finds no writer at all, with setenv one of them, read nothing
	if ! grep -q '^writer [a-z]* setenv ' "${tmpd:?}/wout"; then
		echo "error the writer scan did not find setenv"
	fi
}

# the registrations and readers of one file, one baseline-form line each, and
# an "error ..." line for each registration it cannot read; read by scandir
scan_awk='
		FNR == 1 { incom = 0; fn = "?"; intable = 0; file = FILENAME }
		{
			line = $0
			n = length(line)
			code = ""
			i = 1
			while (i <= n) {
				c = substr(line, i, 1)
				if (incom) {
					if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
				} else if (c == "\"" || c == "\047") {
					q = c; code = code c; i++
					while (i <= n) {
						d = substr(line, i, 1)
						code = code d
						if (d == "\\") { code = code substr(line, i + 1, 1); i += 2; continue }
						i++
						if (d == q) break
					}
				} else if (substr(line, i, 2) == "/*") {
					incom = 1; i += 2; code = code " "
				} else if (substr(line, i, 2) == "//") {
					break
				} else {
					code = code c; i++
				}
			}

			# a definition starts at column 0, and its name is the first
			# name( on that line, so a definition on one line is its own
			# reader; a } at column 0 ends it
			if (code ~ /^[A-Za-z_]/ && match(code, /[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
				fn = substr(code, RSTART, RLENGTH)
				sub(/[ \t]*\($/, "", fn)
			}

			# each call counts, so a second call in a listed reader fails
			rest = code
			ncall = 0
			while (match(rest, /Cbuf_ExecutingServerText[ \t]*\([ \t]*\)/)) {
				calls[file " " fn]++
				ncall++
				rest = substr(rest, RSTART + RLENGTH)
			}

			# every other use of the name is an error: only its
			# declaration and definition, at column 0, take (void)
			if (code ~ /^[A-Za-z_]/ && code ~ /Cbuf_ExecutingServerText[ \t]*\([ \t]*void[ \t]*\)/) {
				ncall++
			}
			rest = code
			ntok = 0
			while (match(rest, /(^|[^A-Za-z0-9_])Cbuf_ExecutingServerText([^A-Za-z0-9_]|$)/)) {
				ntok++
				rest = substr(rest, RSTART + RLENGTH)
			}
			if (ntok > ncall) {
				print "error " file ":" NR ": Cbuf_ExecutingServerText not called on one line (a split call, a macro or a pointer)"
			}

			if (code ~ /^}/) {
				fn = "?"
			}

			# calls are indented; a declaration or definition is not
			if (code ~ /^[ \t]/ && code ~ /(^|[^A-Za-z0-9_])Cmd_Add(Player|Local)Command[ \t]*\(/) {
				if (match(code, /Cmd_Add(Player|Local)Command[ \t]*\([ \t]*"[^"]*"/)) {
					s = substr(code, RSTART, RLENGTH)
					kind = (s ~ /^Cmd_AddLocal/) ? "local " : "command "
					sub(/^[^"]*"/, "", s); sub(/"$/, "", s)
					print kind s
				} else {
					print "error " file ":" NR ": Cmd_AddPlayerCommand or Cmd_AddLocalCommand without a literal name"
				}
			}

			if (code ~ /^[ \t]/ && code ~ /(^|[^A-Za-z0-9_])Cmd_AddPlayerSubcommand[ \t]*\(/) {
				if (match(code, /Cmd_AddPlayerSubcommand[ \t]*\([ \t]*"[^"]*"[ \t]*,[ \t]*"[^"]*"/)) {
					s = substr(code, RSTART, RLENGTH)
					sub(/^[^"]*"/, "", s); sub(/"$/, "", s)
					sub(/"[ \t]*,[ \t]*"/, " ", s)
					print "subcommand " s
				} else {
					print "error " file ":" NR ": Cmd_AddPlayerSubcommand without a literal name and argument"
				}
			}

			if (code ~ /cvar_playeronly\[\][ \t]*=/) {
				intable = 1
			}

			# the reports of the renderer: a row whose first answer, "server", is 1 (TASK381)
			if (code ~ /cvar_reports\[\][ \t]*=/) {
				inreports = 1
			}

			if (inreports) {
				if (match(code, /"[^"]*"[ \t]*,[ \t]*1[ \t]*,/)) {
					rest = substr(code, RSTART + 1)
					sub(/".*/, "", rest)
					print "cvar " rest
				}
				if (code ~ /}[ \t]*;/) {
					inreports = 0
				}
			}

			if (intable) {
				rest = code
				while (match(rest, /"[^"]*"/)) {
					print "cvar " substr(rest, RSTART + 1, RLENGTH - 2)
					rest = substr(rest, RSTART + RLENGTH)
				}
				if (code ~ /}[ \t]*;/) {
					intable = 0
				}
			}
		}
		END { for (k in calls) print "reader " k " " calls[k] }'

# scandir ROOT DIR: the registrations and readers under ROOT/src, one baseline-form
# line each, in DIR, one file for each source file that names them
scandir() {
	rm -rf "${2:?}"
	mkdir -p "${2:?}"
	# only the files that name the call, a registration or the cvar
	# table are read character by character; the registry's own file
	# always names them, so an empty list is an error, never a pass
	(cd "$1" && { sources; find src -type f -name '*.h'; } | sort |
		xargs grep -l -E 'Cbuf_ExecutingServerText|Cmd_Add(Player|Local)|cvar_playeronly|cvar_reports' |
		sort) > "${tmpd:?}/files" || true

	if ! grep -qx 'src/common/cmdparser.c' "${tmpd:?}/files"; then
		echo "error $1: no source files name the registry" > "${2:?}/_error"
		return 0
	fi

	while read -r f; do
		rescan "$1" "$2" "$f"
	done < "${tmpd:?}/files"
}

# rescan ROOT DIR FILE: DIR holds the scan of FILE as it is under ROOT
rescan() {
	out="${2:?}/$(echo "$3" | tr / _)"
	rm -f "${out:?}"

	if ! (cd "$1" && grep -q -E 'Cbuf_ExecutingServerText|Cmd_Add(Player|Local)|cvar_playeronly|cvar_reports' "$3"); then
		return 0
	fi

	# a failed awk is an error line, never a pass
	if ! (cd "$1" && awk "$scan_awk" "$3") > "${out:?}"; then
		echo "error $1: the scan failed" > "${out:?}"
	fi
}

# scanread DIR: the scan of every file in DIR
scanread() {
	cat "${1:?}"/* | sort -u
}

# check ROOT BASELINE FACTS SCANDIR: 0 when ROOT/src matches BASELINE, else
# prints why; FACTS are the writer facts of ROOT, SCANDIR its scan
check() {
	scanread "$4" > "${tmpd:?}/found"
	# a reader line's kind and reason are words for people: src/ says the rest
	grep -v '^#' "$2" | grep -v '^[[:space:]]*$' | grep -v -E '^(open|write) ' |
		awk '$1 == "local" { print $1, $2; next }
			$1 == "reader" { print $1, $2, $3, $4; next }
			{ print }' | sort -u > "${tmpd:?}/want"
	rc=0

	# a reader line says what the reader does with server text, and it is the
	# only one of that function (FIX415)
	awk '$1 == "reader" && ($5 !~ /^(mark|defer|refuse)$/ || NF < 6) {
		print "  reader line without a kind (mark, defer or refuse) and a reason: " $0
		bad = 1
	}
	$1 == "reader" && seen[$2, $3]++ {
		print "  two reader lines for one function: " $2 " " $3
		bad = 1
	}
	END { exit bad }' "$2" || rc=1

	# 5: every command has one line, and a writer that is open says so; 8: every
	# write of a cvar with a value from elsewhere has one that says whose it is
	writers "$3" > "${tmpd:?}/wfound"
	grep '^error ' "${tmpd:?}/wfound" && rc=1
	awk '
		FILENAME == ARGV[1] && ($1 == "open" || $1 == "command" || $1 == "local") {
			if (++lines[$2] > 1) { say("two lines for one command: " $2) }
			if ($1 == "command") { player[$2] = 1 } else { open[$2] = $3; kind[$2] = $1 }
			if ($1 != "command" && NF < 3) { say($1 " line without a reason: " $2) }
		}
		FILENAME == ARGV[2] && $1 == "reg" {
			reg[$4] = 1
			if (($3 == "player") ? !($4 in player) : kind[$4] != (($3 == "local") ? "local" : "open")) {
				say("a command in no list: " $4 " (" $2 ")")
			}
		}
		FILENAME == ARGV[3] && $1 == "writer" && $2 != "player" && ($3 in open) && open[$3] != "writes" {
			say("writes the environment or a file, and its line does not start with that: " $3 " (" $4 ")")
		}
		FILENAME == ARGV[1] && $1 == "write" {
			if (NF < 5) { say("write line that does not say whose the value is: " $3) }
			sets[$2 " " $3] = $4
		}
		FILENAME == ARGV[2] && $1 == "set" {
			k = $2 " " $3; found[k] = 1
			if (!(k in sets)) { say("writes a cvar with no constant on the call\047s own line, and no write line says whose the value is: " k " " $4) }
			else if (sets[k] != $4) { say("writes a cvar with no constant on the call\047s own line " $4 " times, and its write line counts " sets[k] ": " k) }
		}
		function say(m) { print "  " m; bad = 1 }
		END {
			for (k in sets) { if (!(k in found)) { say("write line for a write that is gone: " k) } }
			for (n in open) { if (!(n in reg)) { say(kind[n] " line for a command that is gone: " n) } }
			exit bad
		}' "$2" "$3" "${tmpd:?}/wfound" || rc=1

	# 6: the renderer name a server may write is a file name, not a path: the
	# refusal is the if and, in its braces, a return false and nothing else
	if ! awk '/^VID_HasRenderer\(/ { fn = 1 }
		fn && step == 1 && /^\t\{$/ { step = 2; next }
		fn && step == 2 && /^\t\treturn false;$/ { step = 3; next }
		fn && step == 3 && /^\t\}$/ { held = 1 }
		fn { step = 0 }
		fn && /^\tif \(!FS_GameDirValid\(renderer\)\)$/ { step = 1 }
		fn && /VID_GetRendererLibPath\(/ { exit }
		END { exit !held }' "$1/src/client/vid/vid.c"; then
		echo "  VID_HasRenderer builds a path from a name FS_GameDirValid did not pass"
		rc=1
	fi

	# 7: in menu.c a name goes into a command after the if, with a return in its
	# braces and nothing else, that asked about that very name
	if ! awk '/^[A-Za-z]/ { held = "" }
		step == 1 && /^\t\{$/ { step = 2; next }
		step == 2 && /^\t\treturn;$/ { step = 3; next }
		step == 3 && /^\t\}$/ { held = name }
		{ step = 0 }
		/^\tif \(!M_NameFitsCommand\(.*\)\)$/ { name = $0; gsub(/^.*Command\(|\)\)$/, "", name); step = 1 }
		/Cbuf_Add(Text|Line)\(va\(.*%s/ && (held == "" || !index($0, held)) { print "  " $0; bad = 1 }
		END { exit bad }' "$1/src/client/menu/menu.c"; then
		echo "  menu.c puts a name into a command that M_NameFitsCommand did not pass"
		rc=1
	fi

	# 9: the manual's list of the cvars; none found is a difference too
	sed -n 's/^cvar //p' "${tmpd:?}/found" > "${tmpd:?}/cvars"
	tr '\n' ' ' < "$manual" | sed -n 's/.* may set the cvars \(.*\), or take the value of .*/\1/p' |
		grep -o '`[^`]*`' | tr -d '`' | sort > "${tmpd:?}/listed" || true

	if ! cmp -s "${tmpd:?}/cvars" "${tmpd:?}/listed"; then
		comm -23 "${tmpd:?}/cvars" "${tmpd:?}/listed" | sed "s|^|  a player-only cvar that $manual does not list: |"
		comm -13 "${tmpd:?}/cvars" "${tmpd:?}/listed" | sed "s|^|  $manual lists a cvar that is not player-only: |"
		rc=1
	fi

	if grep '^error ' "${tmpd:?}/found"; then
		rc=1
	fi

	grep -v '^error ' "${tmpd:?}/found" > "${tmpd:?}/got" || true

	if ! cmp -s "${tmpd:?}/want" "${tmpd:?}/got"; then
		comm -23 "${tmpd:?}/want" "${tmpd:?}/got" | sed 's/^/  missing from src: /'
		comm -13 "${tmpd:?}/want" "${tmpd:?}/got" | sed 's/^/  not in the baseline: /'
		rc=1
	fi

	return $rc
}

facts . "${tmpd:?}/facts-base"
scandir . "${tmpd:?}/scan-base"

if ! check . "$baseline" "${tmpd:?}/facts-base" "${tmpd:?}/scan-base"; then
	echo "check-player-only-commands: FAIL: src/ and $baseline, or $manual, differ (see TASK284: a command that refuses server text is registered with Cmd_AddPlayerCommand; FIX436: every other command has an open line with what it does; FIX454: a function that writes a cvar with a value that is no constant has a write line with their number and whose the value is)"
	exit 1
fi

# The mutants, on a scratch copy of src/.
copy="${tmpd:?}/tree"
mkdir -p "${copy:?}"
cp -R src "${copy:?}/src"
mutants=0
failed=0

# mutant NAME EXPECT FILE AWKPROG: apply AWKPROG to FILE in the copy; EXPECT
# is pass, fail, or the text of the line that refuses it; then restore FILE and
# require a pass. A command t_... that the mutant registers has an open line
# whose reason names no write, so that what refuses it is the rule under test.
mutant() {
	name=$1 expect=$2 file=$3 prog=$4
	mutants=$((mutants + 1))
	cp "${copy:?}/$file" "${tmpd:?}/orig"
	awk "$prog" "${tmpd:?}/orig" > "${copy:?}/$file"

	if cmp -s "${tmpd:?}/orig" "${copy:?}/$file"; then
		echo "check-player-only-commands: selftest: mutant $name changed nothing"
		failed=1
	fi

	refacts "$copy" "${tmpd:?}/facts-base" "$file" "${tmpd:?}/facts-mut"
	rm -rf "${tmpd:?}/scan-mut"
	cp -R "${tmpd:?}/scan-base" "${tmpd:?}/scan-mut"
	rescan "$copy" "${tmpd:?}/scan-mut" "$file"

	{
		cat "$baseline"
		sed -n 's/.*Cmd_AddCommand("\(t_[a-z]*\)".*/open \1 a mutant/p' "${copy:?}/$file"
	} > "${tmpd:?}/base-mut"

	if check "$copy" "${tmpd:?}/base-mut" "${tmpd:?}/facts-mut" "${tmpd:?}/scan-mut" > "${tmpd:?}/out" 2>&1; then
		got=pass
	elif [ "$expect" != pass ] && grep -qF -- "$expect" "${tmpd:?}/out"; then
		got=$expect
	else
		got=fail
	fi

	if [ "$got" != "$expect" ]; then
		echo "check-player-only-commands: selftest: mutant $name: want $expect, got $got"
		cat "${tmpd:?}/out"
		failed=1
	fi

	cp "${tmpd:?}/orig" "${copy:?}/$file"

	refacts "$copy" "${tmpd:?}/facts-base" "$file" "${tmpd:?}/facts-mut"
	rm -rf "${tmpd:?}/scan-mut"
	cp -R "${tmpd:?}/scan-base" "${tmpd:?}/scan-mut"
	rescan "$copy" "${tmpd:?}/scan-mut" "$file"

	if ! check "$copy" "$baseline" "${tmpd:?}/facts-mut" "${tmpd:?}/scan-mut" > "${tmpd:?}/out" 2>&1; then
		echo "check-player-only-commands: selftest: revert of $name does not pass"
		cat "${tmpd:?}/out"
		failed=1
	fi
}

# a new command that refuses server text inline
mutant inline-reader fail src/client/keybind.c '
{ print }
END { print "static int"; print "T_Leak_f(void)"; print "{"; print "\treturn Cbuf_ExecutingServerText();"; print "}" }'

# FIX153's inline refusal back in in_probe
mutant in-probe-inline fail src/client/input/sdl3.c '
{ print }
/^IN_Probe_f\(void\)/ { want = 1; next }
want && /^\{/ { print "\tif (Cbuf_ExecutingServerText())"; print "\t\treturn;"; want = 0 }'

# upscale_textures registered without the registry
mutant upscale-plain fail src/client/cl_main.c '
{ sub(/Cmd_AddPlayerCommand\("upscale_textures"/, "Cmd_AddCommand(\"upscale_textures\""); print }'

# upscale_cancel registered without the registry (FIX409)
mutant upscale-cancel-plain fail src/client/cl_main.c '
{ sub(/Cmd_AddPlayerCommand\("upscale_cancel"/, "Cmd_AddCommand(\"upscale_cancel\""); print }'

# the rt_preset save refusal dropped, and in_probe open again (FIX455)
mutant subcommand-dropped fail src/client/menu/rtpreset.c '
{ sub(/Cmd_AddPlayerSubcommand\("rt_preset", "save",/, "Cmd_AddPlayerSubcommand(\"rt_preset\", \"saves\","); print }'
mutant in-probe-plain 'a command in no list: in_probe (src/client/input/sdl3.c)' src/client/input/sdl3.c '
{ sub(/Cmd_AddPlayerCommand\("in_probe"/, "Cmd_AddCommand(\"in_probe\""); print }'

# a command that starts or saves a game open to every server again, and one
# that this list does not hold (FIX455)
mutant map-plain 'a command in no list: map (src/server/sv_cmd.c)' src/server/sv_cmd.c '
{ sub(/Cmd_AddLocalCommand\("map"/, "Cmd_AddCommand(\"map\""); print }'
mutant save-plain 'missing from src: local save' src/server/sv_cmd.c '
{ sub(/Cmd_AddLocalCommand\("save"/, "Cmd_AddCommand(\"save\""); print }'
mutant extra-local 'a command in no list: t_local (src/server/sv_cmd.c)' src/server/sv_cmd.c '
{ print }
/Cmd_AddLocalCommand\("map"/ { print "\tCmd_AddLocalCommand(\"t_local\", SV_Map_f, \"x\\n\");" }'
mutant nonliteral-local 'Cmd_AddLocalCommand without a literal name' src/server/sv_cmd.c '
{ print }
/Cmd_AddLocalCommand\("map"/ { print "\tCmd_AddLocalCommand(name, SV_Map_f, \"x\\n\");" }'

# a player-only command with no baseline line, then two that rule 1 does not
# read: a call in column 0, and the second call on a line (FIX436)
mutant extra-command 'a command in no list: t_extra (src/client/cl_main.c)' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddPlayerCommand(\"t_extra\", CL_MD5Import_f, \"x\\n\");" }'
mutant extra-column-0 'a command in no list: t_col (src/client/cl_main.c)' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "Cmd_AddPlayerCommand(\"t_col\", CL_MD5Import_f, \"x\\n\");" }'
mutant extra-second-call 'a command in no list: t_second (src/client/cl_main.c)' src/client/cl_main.c '
/Cmd_AddPlayerCommand\("import_md5"/ { $0 = $0 " Cmd_AddPlayerCommand(\"t_second\", CL_MD5Import_f, \"x\\n\");" }
{ print }'

# a registration the check cannot read
mutant nonliteral fail src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddPlayerCommand(name, CL_MD5Import_f, \"x\\n\");" }'

# nextdemo dropped from the cvar table
mutant cvar-dropped fail src/common/cvar.c '
!/^\t"nextdemo",$/ { print }'

# a report of the renderer that a server may write, and one left out (TASK381)
mutant report-open fail src/common/header/cvar_reports.h '
{ sub(/"r_gpu", 1,/, "\"r_gpu\", 0,"); print }'
mutant report-dropped fail src/common/header/cvar_reports.h '
!/"r_hdr_headroom"/ { print }'

# the renderer name no longer held to a file name (FIX435)
mutant renderer-any-name fail src/client/vid/vid.c '
{ sub(/if \(!FS_GameDirValid\(renderer\)\)/, "if (!renderer[0])"); print }'

# the renderer name asked, and then let through (FIX435)
mutant renderer-refusal-true fail src/client/vid/vid.c '
/if \(!FS_GameDirValid\(renderer\)\)/ { want = 1 }
want && /return false;/ { sub(/false/, "true"); want = 0 }
{ print }'

# a menu that no longer asks about the name, the start-server one, then the
# Mods one (FIX435)
mutant map-any-name fail src/client/menu/menu.c '
{ sub(/if \(!M_NameFitsCommand\(startmap\)\)/, "if (!startmap[0])"); print }'
mutant mod-any-name fail src/client/menu/menu.c '
{ sub(/if \(!M_NameFitsCommand\(modnames.data\[i\]\)\)/, "if (!modnames.data[i][0])"); print }'

# the registry no longer asks the source in Cmd_ExecuteLine
mutant registry-gone fail src/common/cmdparser.c '
{ sub(/const int owner = Cbuf_ExecutingServerText\(\);/, "const int owner = TEXT_PLAYER;"); print }'

# a one-line definition after a baseline reader (review round 1, I1)
mutant one-line-reader fail src/common/cvar.c '
{ print }
/^Cvar_RefusedFromServer\(/ { want = 1 }
want && /^}/ { print "static qboolean Cvar_Leak(void) { return Cbuf_ExecutingServerText(); }"; want = 0 }'

# a second call inside a reader the baseline lists (review round 1, N3)
mutant second-call fail src/common/cmdparser.c '
{ print }
/^Cmd_ExecuteLine\(/ { want = 1; next }
want && /^\{/ { print "\tif (Cbuf_ExecutingServerText())"; print "\t\treturn;"; want = 0 }'

# a call split over two lines (review round 2, N2)
mutant split-call fail src/client/keybind.c '
{ print }
END { print "static int"; print "T_Split_f(void)"; print "{"; print "\treturn Cbuf_ExecutingServerText("; print "\t\t);"; print "}" }'

# a call through a macro (review round 2, N2)
mutant macro-call fail src/client/keybind.c '
{ print }
END { print "#define T_SRV Cbuf_ExecutingServerText"; print "static int"; print "T_Macro_f(void)"; print "{"; print "\treturn T_SRV();"; print "}" }'

# a new handler that sets the environment, registered with the plain call
# (FIX414)
mutant env-writer-plain 'does not start with that: t_env ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_env\", T_Env_f);" }
END { print "static void"; print "T_Env_f(void)"; print "{"; print "\tputenv(\"T_A=b\");"; print "}" }'

# setenv itself back on the plain call
mutant setenv-plain 'a command in no list: setenv (src/client/cl_main.c)' src/client/cl_main.c '
{ sub(/Cmd_AddPlayerCommand\("setenv", CL_Setenv_f, CL_SETENV_SERVER_REFUSAL\)/, "Cmd_AddCommand(\"setenv\", CL_Setenv_f)"); print }'

# a handler that opens a file for writing, one helper away in its own file
mutant file-writer-plain 'does not start with that: t_file ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_file\", T_File_f);" }
END { print "static void"; print "T_Open_(void)"; print "{"; print "\tFILE *f = Q_fopen(\"x\", \"w\");"; print "\tfclose(f);"; print "}"; print "static void"; print "T_File_f(void)"; print "{"; print "\tT_Open_();"; print "}" }'

# a handler the check cannot find fails closed
mutant handler-unknown 'the handler T_Nowhere_f of t_none is defined nowhere' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_none\", T_Nowhere_f);" }'

# a handler that only reads a file is no writer
mutant file-reader pass src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_read\", T_Read_f);" }
END { print "static void"; print "T_Read_f(void)"; print "{"; print "\tFILE *f = Q_fopen(\"x\", \"rb\");"; print "\tfclose(f);"; print "}" }'

# a comment that names the call is no reader
mutant comment-only pass src/client/keybind.c '
{ print }
END { print "/* Cbuf_ExecutingServerText() */"; print "// Cbuf_ExecutingServerText()" }'

# a handler that opens a file for writing with open(2) (FIX414, review round 1)
mutant open-writer-plain 'does not start with that: t_open ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_open\", T_Open_f);" }
END { print "static void"; print "T_Open_f(void)"; print "{"; print "\topen(\"x\", O_WRONLY | O_CREAT | O_TRUNC, 0644);"; print "}" }'

# a write behind a function-like macro of the same file
mutant macro-writer-plain 'does not start with that: t_macro ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_macro\", T_Macro_f);" }
END { print "#define T_WRITE(p) Q_fopen((p), \"w\")"; print "static void"; print "T_Macro_f(void)"; print "{"; print "\tT_WRITE(\"x\");"; print "}" }'

# a mode that is a conditional is no read, even with a "rb" literal in it
mutant mode-ternary 'does not start with that: t_tern ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_tern\", T_Tern_f);" }
END { print "static void"; print "T_Tern_f(void)"; print "{"; print "\tFILE *f = Q_fopen(\"x\", Cmd_Argc() - 2 ? \"w\" : \"rb\");"; print "\tfclose(f);"; print "}" }'

# an append, with a later "r" literal on the same line
mutant mode-append-later-r 'does not start with that: t_app ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_app\", T_App_f);" }
END { print "static void"; print "T_App_f(void)"; print "{"; print "\tFILE *f;"; print "\tif ((f = fopen(\"x\", \"a\")) && strcmp(Cmd_Argv(1), \"r\"))"; print "\t\tfclose(f);"; print "}" }'

# a read through a function-like macro stays a read
mutant macro-reader pass src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_mread\", T_MRead_f);" }
END { print "#define T_READ(p) Q_fopen((p), \"rb\")"; print "static void"; print "T_MRead_f(void)"; print "{"; print "\tT_READ(\"x\");"; print "}" }'

# open with a flags variable is a write, the check fails closed (FIX414, round 2)
mutant open-flags-var 'does not start with that: t_ofv ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_ofv\", T_Ofv_f);" }
END { print "static void"; print "T_Ofv_f(void)"; print "{"; print "\tint fl = O_WRONLY | O_CREAT;"; print "\topen(\"x\", fl, 0644);"; print "}" }'

# creat, freopen and openat are writers
mutant creat-plain 'does not start with that: t_creat ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_creat\", T_Creat_f);" }
END { print "static void"; print "T_Creat_f(void)"; print "{"; print "\tcreat(\"x\", 0644);"; print "}" }'

mutant freopen-plain 'does not start with that: t_freo ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_freo\", T_Freo_f);" }
END { print "static void"; print "T_Freo_f(void)"; print "{"; print "\tfreopen(\"x\", \"w\", stdout);"; print "}" }'

mutant openat-plain 'does not start with that: t_opat ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_opat\", T_Opat_f);" }
END { print "static void"; print "T_Opat_f(void)"; print "{"; print "\topenat(AT_FDCWD, \"x\", O_WRONLY | O_CREAT, 0644);"; print "}" }'

# a literal read-only open stays a read
mutant open-readonly pass src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_ord\", T_Ord_f);" }
END { print "static void"; print "T_Ord_f(void)"; print "{"; print "\topen(\"x\", O_RDONLY | O_NOFOLLOW);"; print "}" }'

# a flags argument that continues on the next line is a write (FIX414, round 3)
mutant split-flags 'does not start with that: t_spf ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_spf\", T_Spf_f);" }
END { print "static void"; print "T_Spf_f(void)"; print "{"; print "\topen(\"x\", O_RDONLY"; print "\t\t| O_WRONLY | O_CREAT | O_TRUNC, 0644);"; print "}" }'

# a comma inside the path literal does not end the first argument
mutant open-path-comma 'does not start with that: t_opc ' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_opc\", T_Opc_f);" }
END { print "static void"; print "T_Opc_f(void)"; print "{"; print "\topen(\"a, O_RDONLY)\", O_WRONLY | O_CREAT, 0644);"; print "}" }'

# a reader line says what the reader does: a kind and a reason (FIX415)
# unsaid NAME AWKPROG: the baseline changed by AWKPROG is refused for it
unsaid() {
	mutants=$((mutants + 1))
	awk "$2" "$baseline" > "${tmpd:?}/unsaid"

	if cmp -s "$baseline" "${tmpd:?}/unsaid"; then
		echo "check-player-only-commands: selftest: mutant $1 changed nothing"
		failed=1
	fi

	if check . "${tmpd:?}/unsaid" "${tmpd:?}/facts-base" "${tmpd:?}/scan-base" > "${tmpd:?}/out" 2>&1 ||
		! grep -q 'reader line without a kind' "${tmpd:?}/out"; then
		echo "check-player-only-commands: selftest: mutant $1 was not refused"
		failed=1
	fi
}

unsaid reader-no-kind '$3 == "Key_SetBinding" { $5 = "" } { print }'
unsaid reader-no-reason '$3 == "Key_SetBinding" { print $1, $2, $3, $4, $5; next } { print }'
unsaid reader-unknown-kind '$3 == "Key_SetBinding" { $5 = "notes" } { print }'

# optimize open again (FIX436)
mutant optimize-plain 'a command in no list: optimize (src/client/menu/optimize.c)' src/client/menu/optimize.c '
{ sub(/Cmd_AddPlayerCommand\("optimize", Optimize_f, OPTIMIZE_SERVER_REFUSAL\)/, "Cmd_AddCommand(\"optimize\", Optimize_f)"); print }'

# a new command that nobody listed, in the client and in a renderer (FIX436)
mutant new-command 'a command in no list: new (src/client/cl_main.c)' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"new\", CL_Skins_f);" }'
mutant new-renderer-command 'a command in no list: new (src/client/refresh/metal/rm_main.c)' src/client/refresh/metal/rm_main.c '
{ print }
/ri.Cmd_AddCommand\("screenshot"/ { print "\tri.Cmd_AddCommand(\"new\", R_ScreenShot);" }'

# names out of a table, and a registration behind a macro (FIX436)
mutant table-names 'a command registration without a literal name' src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tfor (i = 0; i < 2; i++) { Cmd_AddCommand(t_cmds[i].name, t_cmds[i].fn); }" }'
mutant macro-registration 'a command registration without a literal name' src/client/cl_main.c '
{ print }
END { print "#define T_ADD(n) Cmd_AddCommand(n, CL_Skins_f)" }'

# a cvar written with a value from elsewhere, in a new function, once more in
# one that has a line, and over two lines; then constants, one of them on the
# next line, which pass (FIX454)
mutant new-write 'no write line says whose the value is: src/client/cl_main.c T_Copy_f 1' src/client/cl_main.c '
{ print } END { print "static void\nT_Copy_f(void)\n{\n\tCvar_Set(\"t_a\", Cvar_VariableString(\"t_b\"));\n}" }'
mutant second-write 'own line 2 times, and its write line counts 1: src/client/cl_parse.c CL_ParseServerData' src/client/cl_parse.c '
/^\t*if \(!Cvar_SetByServer\("game", str\)\)$/ { print "\tCvar_Set(\"t_a\", str);" } { print }'
mutant split-write 'no write line says whose the value is: src/client/cl_main.c T_Copy_f 1' src/client/cl_main.c '
{ print } END { print "static void\nT_Copy_f(void)\n{\n\tCvar_Set(\"t_a\",\n\t\tCvar_VariableString(\"t_b\"));\n}" }'
mutant put-back-write 'no write line says whose the value is: src/client/cl_main.c T_Back_f 1' src/client/cl_main.c '
{ print } END { print "static void\nT_Back_f(void)\n{\n\tCvar_PutBack(\"t_a\", t_old, false);\n}" }'
mutant put-back-whole-write 'no write line says whose the value is: src/client/cl_main.c T_Whole_f 1' src/client/cl_main.c '
{ print } END { print "static void\nT_Whole_f(void)\n{\n\tCvar_PutBackWhole(\"t_a\", t_old, false, &t_own);\n}" }'
mutant after-loan-writes 'no write line says whose the value is: src/client/cl_main.c T_Loan_f 2' src/client/cl_main.c '
{ print } END { print "static void\nT_Loan_f(void)\n{\n\tCvar_SetAfterLoan(\"t_a\", t_old);\n\tCvar_PutBackAfterLoan(\"t_a\", t_old, 0, &t_own);\n}" }'
mutant nobodys-write 'no write line says whose the value is: src/client/cl_main.c T_Limit_f 1' src/client/cl_main.c '
{ print } END { print "static void\nT_Limit_f(void)\n{\n\tCvar_SetByNobody(\"t_a\", t_old);\n}" }'
mutant constant-write pass src/client/cl_main.c '
{ print } END { print "static void\nT_Set_f(void)\n{\n\tCvar_Set(\"t_a\", num ? \"1\" : \"0\");\n\tCvar_Set(\"t_a\",\n\t\tva(\"%d\", num));\n}" }'

# a command linked in by Cmd_AddFunction itself, and a third function that
# wraps it: only the two registering functions may hand it a variable (FIX436)
mutant direct-registration 'a command in no list: new (src/common/cmdparser.c)' src/common/cmdparser.c '
{ print }
/Cmd_AddCommand\("wait"/ { print "\tCmd_AddFunction(\"new\", Cmd_Wait_f);" }'
mutant new-wrapper 'a command registration without a literal name' src/common/cmdparser.c '
{ print }
END { print "void"; print "T_Add(const char *cmd_name, xcommand_t function)"; print "{"; print "\tCmd_AddFunction(cmd_name, function);"; print "}" }'

# registrations in the kinds of file that src/ has none of today: read by the
# file lists, so both scans run whole (FIX436)
mutants=$((mutants + 1))
echo '	Cmd_AddCommand("t_mm", T_f);' > "${copy:?}/src/client/t_new.mm"
echo '	Cmd_AddCommand("t_cpp", T_f);' > "${copy:?}/src/client/t_new.cpp"
echo '	Cmd_AddPlayerCommand("t_inc", T_f, "no");' > "${copy:?}/src/client/t_new.inc"
facts "$copy" "${tmpd:?}/facts-mut"
scandir "$copy" "${tmpd:?}/scan-mut"
if check "$copy" "$baseline" "${tmpd:?}/facts-mut" "${tmpd:?}/scan-mut" > "${tmpd:?}/out" 2>&1 ||
	! grep -qF 'a command in no list: t_mm (src/client/t_new.mm)' "${tmpd:?}/out" ||
	! grep -qF 'a command in no list: t_cpp (src/client/t_new.cpp)' "${tmpd:?}/out" ||
	! grep -qF 'a command in no list: t_inc (src/client/t_new.inc)' "${tmpd:?}/out"; then
	echo "check-player-only-commands: selftest: mutant other-files: want t_mm, t_cpp and t_inc refused, got:"
	cat "${tmpd:?}/out"
	failed=1
fi
rm -f "${copy:?}/src/client/t_new.mm" "${copy:?}/src/client/t_new.cpp" "${copy:?}/src/client/t_new.inc"

# baseline NAME LINE AWKPROG: the baseline changed by AWKPROG is refused with LINE
baseline() {
	mutants=$((mutants + 1))
	awk "$3" "$baseline" > "${tmpd:?}/base-mut"
	if check . "${tmpd:?}/base-mut" "${tmpd:?}/facts-base" "${tmpd:?}/scan-base" > "${tmpd:?}/out" 2>&1 ||
		! grep -qF -- "$2" "${tmpd:?}/out"; then
		echo "check-player-only-commands: selftest: baseline $1: want \"$2\", got:"
		cat "${tmpd:?}/out"
		failed=1
	fi
}

baseline write-stale 'write line for a write that is gone: src/client/cl_main.c CL_Gone' '
{ print } END { print "write src/client/cl_main.c CL_Gone 1 fixed" }'
baseline write-no-owner 'write line that does not say whose the value is: CL_ParseServerData' '
$3 == "CL_ParseServerData" { print $1, $2, $3, $4; next } { print }'
baseline stale-line 'open line for a command that is gone: t_stale' '
{ print } END { print "open t_stale prints" }'
baseline no-reason 'open line without a reason: record' '
$1 == "open" && $2 == "record" { print "open record"; next } { print }'
baseline local-no-reason 'local line without a reason: map' '
$1 == "local" && $2 == "map" { print "local map"; next } { print }'
baseline local-as-open 'a command in no list: map (src/server/sv_cmd.c)' '
$1 == "local" && $2 == "map" { $1 = "open" } { print }'
baseline local-reason-no-write 'writes the environment or a file, and its line does not start with that: save' '
$1 == "local" && $2 == "save" { print "local save keeps a game"; next } { print }'
baseline no-line 'a command in no list: echo (src/common/cmdparser.c)' '
!($1 == "open" && $2 == "echo") { print }'
baseline two-lines 'two lines for one command: optimize' '
{ print } END { print "open optimize prints" }'
baseline two-readers 'two reader lines for one function: src/client/keybind.c Key_SetBinding' '
{ print } $1 == "reader" && $3 == "Key_SetBinding" { $5 = "refuse"; print }'

# listed NAME LINE SEDPROG: the manual changed by SEDPROG is refused with LINE (FIX531)
listed() {
	mutants=$((mutants + 1))
	sed "$3" "$manual" > "${tmpd:?}/manual"
	manual=${tmpd:?}/manual
	if check . "$baseline" "${tmpd:?}/facts-base" "${tmpd:?}/scan-base" > "${tmpd:?}/out" 2>&1 ||
		! grep -q -- "$2" "${tmpd:?}/out"; then
		echo "check-player-only-commands: selftest: manual $1: want \"$2\", got:"
		cat "${tmpd:?}/out"
		failed=1
	fi
	manual=doc/050_commands.md
}

listed cvar-missing 'does not list: allow_download_maps$' 's/`allow_download_maps`,//'
listed cvar-extra 'lists a cvar that is not player-only: t_extra$' 's/may set the cvars /&`t_extra`, /'
listed list-gone 'does not list: nextserver$' 's/may set the cvars/may write the cvars/'

if [ "$failed" -ne 0 ]; then
	echo "check-player-only-commands: FAIL: selftest"
	exit 1
fi

echo "check-player-only-commands: ok ($(grep -c '^command \|^local \|^subcommand \|^cvar ' "$baseline") registrations, $(grep -c '^reader ' "$baseline") readers, $(grep -c '^open ' "$baseline") open commands, $(grep -c '^write ' "$baseline") writes, $mutants mutants)"
_ok=1
