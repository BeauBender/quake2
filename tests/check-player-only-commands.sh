#!/bin/sh
# Invariant (TASK284): what refuses a line that holds a server's bytes is one
# registry, and the registry equals tests/baselines/player-only-commands.txt.
#
# A server's svc_stufftext text enters the command buffer through
# Cbuf_AddServerText (src/client/cl_parse.c), and Cbuf_ExecutingServerText()
# is true while a line holding any of it runs. A command that a server may
# not run is registered with Cmd_AddPlayerCommand (or one first argument of
# it with Cmd_AddPlayerSubcommand), and Cmd_ExecuteLine refuses it in one
# place; a cvar a server line may not write is an entry of cvar_playeronly[]
# in src/common/cvar.c. This check reads every .c, .h and .m file under src/,
# with comments removed, and fails when:
#
#  1. the registrations (command, subcommand and cvar lines) differ from the
#     baseline: a command dropped from the registry, or added without a
#     baseline line;
#  2. a registration does not name its command (and argument) as a string
#     literal on the call's own line, so the check cannot read it;
#  3. a function calls Cbuf_ExecutingServerText() and is not a reader line
#     of the baseline, or calls it more times than its line counts: a
#     refusal written inline, outside the registry. The reader lines are
#     the registry itself and the provenance marks that refuse nothing (an
#     alias, a bind, a cvar's value a server wrote). A function is named
#     by the first name( on a line that starts at column 0, a definition
#     on one line included, and ends at a } in column 0;
#  4. the name Cbuf_ExecutingServerText appears, with or without a (, in
#     any form other than a call with its ( and ) on one line or its own
#     declaration and definition (column 0, "(void)"): a call split over
#     lines, a macro or a function pointer, which 3 could not count.
#
#  5. a command whose handler writes the environment or a file is neither
#     player-only nor an "open" line of the baseline (FIX414), or an
#     "open" line names a command that is no longer such a writer. The
#     derivation is deliberately plain: every Cmd_AddCommand and
#     Cmd_AddPlayerCommand line in src/ outside src/game (a name literal and
#     a handler name on one line) names a handler; the handler is the
#     definition of that name in its own file, else in its own directory,
#     else the only one in src/, and the check fails when it finds none or
#     several. A handler writes when its body, or the body of a function of
#     its own file that it calls, transitively, calls setenv, putenv or
#     unsetenv, or calls fopen or Q_fopen with anything but a literal
#     "r"/"rb" mode (Com_Printf and Com_Error are not followed: they write
#     the logfile). What it cannot see: a write behind a function of another
#     file or a function pointer (screenshot, through ri.Vid_WriteScreenshot).
#     A new writer is a decision: Cmd_AddPlayerCommand, or an "open" line of
#     the baseline with the reason.
#
# It then copies src/ to a scratch directory, applies each mutant below to
# the copy, requires the check to refuse it, restores the file and requires
# the check to pass again (the revert proof); one mutant, a comment that
# names the call, must pass. The number of mutants is printed.
#
# Usage: tests/check-player-only-commands.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

baseline=tests/baselines/player-only-commands.txt

if [ ! -f "$baseline" ] || [ ! -d src ]; then
	echo "check-player-only-commands: $baseline or src/ is missing"
	exit 1
fi

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/playeronly.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

# the writer derivation of 5, read by writers ROOT
writers_awk='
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
FNR == 1 { incom = 0; fn = ""; file = FILENAME }
{
	code = strip($0)
	if (code ~ /^[A-Za-z_]/ && code !~ /;[ \t]*$/ && match(code, /[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
		fn = substr(code, RSTART, RLENGTH); sub(/[ \t]*\($/, "", fn)
		defs[fn] = defs[fn] " " file
		isdef[file SUBSEP fn] = 1
	}
	if (fn != "") {
		k = file SUBSEP fn
		rest = code
		while (match(rest, /(^|[^A-Za-z0-9_])[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
			t = substr(rest, RSTART, RLENGTH)
			sub(/^[^A-Za-z_]/, "", t); sub(/[ \t]*\($/, "", t)
			after = substr(rest, RSTART + RLENGTH)
			if (t ~ /^(setenv|putenv|unsetenv)$/) {
				wr[k] = t
			} else if (t ~ /^(fopen|Q_fopen|_wfopen)$/) {
				# a literal mode with no w, a or + is a read; anything else is a write
				if (!(match(after, /^[^;]*"[rb]+"[ \t]*\)/))) { wr[k] = t }
			}
			calls[k] = calls[k] " " t
			rest = after
		}
	}
	if (code ~ /^}/) { fn = "" }
	# a registration: the name and the handler on the call own line
	if (code ~ /(^|[^A-Za-z0-9_])Cmd_Add(Player)?Command[ \t]*\(/ && code ~ /^[ \t]/) {
		kind = (code ~ /Cmd_AddPlayerCommand/) ? "player" : "plain"
		if (match(code, /Cmd_Add(Player)?Command[ \t]*\([ \t]*"[^"]*"[ \t]*,[ \t]*[A-Za-z_0-9]+/)) {
			s = substr(code, RSTART, RLENGTH)
			h = s; sub(/^.*,[ \t]*/, "", h)
			nm = s; sub(/^[^"]*"/, "", nm); sub(/".*$/, "", nm)
			nreg++; rname[nreg] = nm; rh[nreg] = h; rfile[nreg] = file; rkind[nreg] = kind
		} else {
			print "error " file ":" FNR ": a command registration without a literal name and a handler name"
		}
	}
}
# the definition of name used from file: its own file, else its directory, else the only one
function resolve(name, from,    n, a, i, dir, hit, cnt) {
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
# does the function k reach a write through the functions it calls
function reach(k,    n, a, i, c, f, kk, from) {
	if (k in wr) { return wr[k] }
	if (k in seen) { return "" }
	seen[k] = 1
	split(k, kp, SUBSEP); from = kp[1]
	n = split(calls[k], a, " ")
	for (i = 1; i <= n; i++) {
		if (a[i] ~ /^(Com_Printf|Com_VPrintf|Com_DPrintf|Com_Error|Sys_Error)$/) { continue }
		# only the functions of the handler file are followed
		if (!((from SUBSEP a[i]) in isdef)) { continue }
		f = from
		kk = f SUBSEP a[i]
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

# writers ROOT: "writer <player|plain> <command> <file> <handler> <why>" for
# each command whose handler writes, and "error ..." lines
writers() {
	(cd "$1" && find src -type f \( -name '*.c' -o -name '*.m' \) ! -path 'src/game/*' | sort) > "${tmpd:?}/wfiles"

	if ! grep -qx 'src/client/cl_main.c' "${tmpd:?}/wfiles"; then
		echo "error $1: no client sources to read the registrations from"
		return 0
	fi

	if ! (cd "$1" && xargs awk "$writers_awk" < "${tmpd:?}/wfiles") > "${tmpd:?}/wout"; then
		echo "error $1: the writer scan failed"
		return 0
	fi

	sort -u "${tmpd:?}/wout"

	# a scan that finds no writer at all, with setenv one of them, read nothing
	if ! grep -q '^writer [a-z]* setenv ' "${tmpd:?}/wout"; then
		echo "error $1: the writer scan did not find setenv"
	fi
}

# scan ROOT: the registrations and readers under ROOT/src, one baseline-form
# line each, and an "error ..." line for each registration it cannot read
scan() {
	# only the files that name the call, a registration or the cvar
	# table are read character by character; the registry's own file
	# always names them, so an empty list is an error, never a pass
	(cd "$1" && find src -type f \( -name '*.c' -o -name '*.h' -o -name '*.m' \) | sort |
		xargs grep -l -E 'Cbuf_ExecutingServerText|Cmd_AddPlayer|cvar_playeronly' |
		sort) > "${tmpd:?}/files" || true

	if ! grep -qx 'src/common/cmdparser.c' "${tmpd:?}/files"; then
		echo "error $1: no source files name the registry"
		return 0
	fi

	# one awk over every file; a failed awk is an error line, never a pass
	if ! (cd "$1" && xargs awk '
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
			if (code ~ /^[ \t]/ && code ~ /(^|[^A-Za-z0-9_])Cmd_AddPlayerCommand[ \t]*\(/) {
				if (match(code, /Cmd_AddPlayerCommand[ \t]*\([ \t]*"[^"]*"/)) {
					s = substr(code, RSTART, RLENGTH)
					sub(/^[^"]*"/, "", s); sub(/"$/, "", s)
					print "command " s
				} else {
					print "error " file ":" NR ": Cmd_AddPlayerCommand without a literal name"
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
		END { for (k in calls) print "reader " k " " calls[k] }' < "${tmpd:?}/files") > "${tmpd:?}/scan"; then
		echo "error $1: the scan failed"
		return 0
	fi

	sort -u "${tmpd:?}/scan"
}

# check ROOT BASELINE: 0 when ROOT/src matches BASELINE, else prints why
check() {
	scan "$1" > "${tmpd:?}/found"
	grep -v '^#' "$2" | grep -v '^[[:space:]]*$' | grep -v '^open ' | sort -u > "${tmpd:?}/want"
	rc=0

	# 5: every writer is player-only or open by design, and nothing open is stale
	writers "$1" > "${tmpd:?}/wfound"
	grep '^error ' "${tmpd:?}/wfound" && rc=1
	grep '^open ' "$2" | awk '{ print $2 }' | sort -u > "${tmpd:?}/wopen"
	grep '^writer plain ' "${tmpd:?}/wfound" | awk '{ print $3 }' | sort -u > "${tmpd:?}/wplain"
	comm -13 "${tmpd:?}/wopen" "${tmpd:?}/wplain" |
		sed 's/^/  writes the environment or a file, and is neither player-only nor an open line: /'
	comm -13 "${tmpd:?}/wopen" "${tmpd:?}/wplain" | grep -q . && rc=1
	comm -23 "${tmpd:?}/wopen" "${tmpd:?}/wplain" |
		sed 's/^/  open line for a command that is not a plain-registered writer: /'
	comm -23 "${tmpd:?}/wopen" "${tmpd:?}/wplain" | grep -q . && rc=1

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

if ! check . "$baseline"; then
	echo "check-player-only-commands: FAIL: src/ and $baseline differ (see TASK284: a command that refuses server text is registered with Cmd_AddPlayerCommand)"
	exit 1
fi

# The mutants, on a scratch copy of src/.
copy="${tmpd:?}/tree"
mkdir -p "${copy:?}"
cp -R src "${copy:?}/src"
mutants=0
failed=0

# mutant NAME EXPECT FILE AWKPROG: apply AWKPROG to FILE in the copy; EXPECT
# is fail or pass; then restore FILE and require a pass
mutant() {
	name=$1 expect=$2 file=$3 prog=$4
	mutants=$((mutants + 1))
	cp "${copy:?}/$file" "${tmpd:?}/orig"
	awk "$prog" "${tmpd:?}/orig" > "${copy:?}/$file"

	if cmp -s "${tmpd:?}/orig" "${copy:?}/$file"; then
		echo "check-player-only-commands: selftest: mutant $name changed nothing"
		failed=1
	fi

	if check "$copy" "$baseline" > "${tmpd:?}/out" 2>&1; then
		got=pass
	else
		got=fail
	fi

	if [ "$got" != "$expect" ]; then
		echo "check-player-only-commands: selftest: mutant $name: want $expect, got $got"
		cat "${tmpd:?}/out"
		failed=1
	fi

	cp "${tmpd:?}/orig" "${copy:?}/$file"

	if ! check "$copy" "$baseline" > "${tmpd:?}/out" 2>&1; then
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

# the in_probe script refusal dropped
mutant subcommand-dropped fail src/client/input/sdl3.c '
{ sub(/Cmd_AddPlayerSubcommand\("in_probe", "script",/, "Cmd_AddPlayerSubcommand(\"in_probe\", \"scripts\","); print }'

# a player-only command with no baseline line
mutant extra-command fail src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddPlayerCommand(\"t_extra\", CL_MD5Import_f, \"x\\n\");" }'

# a registration the check cannot read
mutant nonliteral fail src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddPlayerCommand(name, CL_MD5Import_f, \"x\\n\");" }'

# nextdemo dropped from the cvar table
mutant cvar-dropped fail src/common/cvar.c '
!/^\t"nextdemo",$/ { print }'

# the registry no longer asks the source in Cmd_ExecuteLine
mutant registry-gone fail src/common/cmdparser.c '
{ sub(/if \(Cbuf_ExecutingServerText\(\) &&/, "if (0 \\&\\&"); print }'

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
mutant env-writer-plain fail src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_env\", T_Env_f);" }
END { print "static void"; print "T_Env_f(void)"; print "{"; print "\tputenv(\"T_A=b\");"; print "}" }'

# setenv itself back on the plain call
mutant setenv-plain fail src/client/cl_main.c '
{ sub(/Cmd_AddPlayerCommand\("setenv", CL_Setenv_f, CL_SETENV_SERVER_REFUSAL\)/, "Cmd_AddCommand(\"setenv\", CL_Setenv_f)"); print }'

# a handler that opens a file for writing, one helper away in its own file
mutant file-writer-plain fail src/client/cl_main.c '
{ print }
/Cmd_AddPlayerCommand\("import_md5"/ { print "\tCmd_AddCommand(\"t_file\", T_File_f);" }
END { print "static void"; print "T_Open_(void)"; print "{"; print "\tFILE *f = Q_fopen(\"x\", \"w\");"; print "\tfclose(f);"; print "}"; print "static void"; print "T_File_f(void)"; print "{"; print "\tT_Open_();"; print "}" }'

# a handler the check cannot find fails closed
mutant handler-unknown fail src/client/cl_main.c '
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

if [ "$failed" -ne 0 ]; then
	echo "check-player-only-commands: FAIL: selftest"
	exit 1
fi

echo "check-player-only-commands: ok ($(grep -c '^command \|^subcommand \|^cvar ' "$baseline") registrations, $(grep -c '^reader ' "$baseline") readers, $(grep -c '^open ' "$baseline") open writers, $mutants mutants)"
