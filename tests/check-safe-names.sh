#!/bin/sh
# Invariant: the commands that write a file named by a console argument
# (condump in src/client/cl_console.c, record in src/client/cl_main.c) call
# FS_SafeRelativeName(Cmd_Argv(1)) before their first Q_fopen. FS_CreatePath
# refuses "..", but Q_fopen does not (CLAUDE.md, security boundaries). Those
# two client files are not in the unit suite, so the commands cannot be
# driven there; this is a source rule. It runs the rule on scratch mutants
# (call deleted, moved after Q_fopen, bare call with its result ignored,
# disabled condition, guard in a comment, return removed, function renamed,
# guard falling through to an unrelated later return),
# each of which must be refused. Needs no compiler, no SDL and no game data.
set -eu
cd "$(dirname "$0")/.."

fail=0
bad() { echo "check-safe-names: $*"; fail=1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/safenames.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# rule FILE FUNCTION: prints nothing when every write open in FUNCTION is
# preceded by the line
#   if (!FS_SafeRelativeName(Cmd_Argv(1)))
# and a return within the next lines, else a reason. The rule itself lives in
# tests/check-qfopen-sites.sh (TASK283), which enumerates every write-mode
# open in src; comment lines do not count, so a bare call whose result is
# ignored, a disabled condition or a commented-out guard does not satisfy it.
rule()
{
	sh tests/check-qfopen-sites.sh --rule "$1" "$2" FS_SafeRelativeName
}

check()
{
	_msg=$(rule "$1" "$2")
	if [ -n "$_msg" ]; then
		bad "$1: $_msg"
	fi
}

check src/client/cl_console.c Con_Dump_f
check src/client/cl_main.c CL_Record_f

# mutant LABEL FILE FUNCTION AWKPROGRAM: the rewritten file must be refused.
mutant()
{
	awk "$4" "$2" > "${tmp:?}/m.c"
	if [ -z "$(rule "${tmp:?}/m.c" "$3")" ]; then
		bad "mutant '$1' of $3 was accepted"
	fi
}

for pair in "src/client/cl_console.c Con_Dump_f" "src/client/cl_main.c CL_Record_f"; do
	set -- $pair
	f=$1
	fn=$2
	mutant "call deleted" "$f" "$fn" \
		'!index($0, "FS_SafeRelativeName(Cmd_Argv(1))")'
	mutant "function renamed" "$f" "$fn" \
		"{ sub(/^$fn[ \\t]*\\(/, \"Renamed_f(\"); print }"
	mutant "call moved after Q_fopen" "$f" "$fn" \
		'index($0, "FS_SafeRelativeName(Cmd_Argv(1))") { next }
		 { print }
		 index($0, "Q_fopen") { print "\tFS_SafeRelativeName(Cmd_Argv(1));" }'
	mutant "result ignored" "$f" "$fn" \
		'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "\tFS_SafeRelativeName(Cmd_Argv(1));"; next }
		 { print }'
	mutant "disabled condition" "$f" "$fn" \
		'{ sub(/if \(!FS_SafeRelativeName/, "if (0 \\&\\& !FS_SafeRelativeName"); print }'
	mutant "guard in a line comment" "$f" "$fn" \
		'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "\t// " $0; next }
		 { print }'
	mutant "guard in a block comment" "$f" "$fn" \
		'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "\t/*"; print; print "\t*/"; next }
		 { print }'
	mutant "return removed" "$f" "$fn" \
		'seen && !gone && /^[ \t]*return;/ { gone = 1; next }
		 index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { seen = 1 }
		 { print }'
	mutant "guard falls through to a later unrelated return" "$f" "$fn" \
		'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { seen = 1 }
		 seen == 1 && /^[ \t]*return;/ { seen = 2; next }
		 { print }
		 seen == 2 && /^\t}$/ { print "\n\tif (Cmd_Argc() > 9)\n\t{\n\t\treturn;\n\t}"; seen = 3 }'
done

if [ "$fail" -ne 0 ]; then
	exit 1
fi
echo "check-safe-names: ok (Con_Dump_f and CL_Record_f check the name before Q_fopen, 18 mutants refused)"
_ok=1
