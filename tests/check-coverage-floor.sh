#!/bin/sh
# Invariant: scripts/coverage-check.sh (the floor check of scripts/coverage.sh,
# TASK304, FIX305) compares the covered lines with each floor, not the rounded
# percent; fails below a floor, on an llvm-cov floor two points or more below
# the measurement, on a floor line for a directory the run did not measure, on
# a report row that is not as coverage.sh prints it and on a malformed floor
# file; and scripts/coverage-floor holds the directories that read what a
# server or a client sends, and cl_download.c and cl_parse.c themselves.
#
# The reports come out of coverage.sh's own report function, run on the small
# summaries below, so a change of the format in one script fails here until
# the other one follows. Nothing is built. The mutants at the end each change
# one line of one of the three files, and the case they name must then fail.
#
# Usage: tests/check-coverage-floor.sh
set -eu
cd "$(dirname "$0")/.."

T=$(mktemp -d "${TMPDIR:-/tmp}/cov-floor.XXXXXX")
trap 'rm -rf "${T:?}"' EXIT INT TERM

# wanted <name>: does this case run? A mutant runs only the case it names.
wanted() {
	name=$1
	[ -z "$only" ] || [ "$only" = "$name" ]
}

failed() {
	echo "FAIL: $name: $*" >&2
	cat "${T:?}/out" >&2
	bad=1
}

# check <status> <output, a glob> <argument of coverage-check.sh>...
check() {
	want=$1
	text=$2
	shift 2
	got=0
	sh "$dir/coverage-check.sh" "$@" > "${T:?}/out" 2>&1 || got=$?
	[ "$got" = "$want" ] || { failed "exit $got, want $want"; return 0; }
	case $(cat "${T:?}/out") in
		$text) ;;
		*) failed "the output is not '$text'" ;;
	esac
}

# run <name> <status> <output, a glob> <tool> <report> <floor line>...
run() {
	wanted "$1" || return 0
	shift
	st=$1 out=$2 tl=$3 rep=$4
	shift 4
	printf '%s\n' "$@" > "${T:?}/floor"
	check "$st" "$out" "${T:?}/floor" "$tl" "${T:?}/$rep"
}

# floor_only <name> <status> <output, a glob> <tool> <floor line>...
floor_only() {
	wanted "$1" || return 0
	shift
	st=$1 out=$2 tl=$3
	shift 3
	printf '%s\n' "$@" > "${T:?}/floor"
	check "$st" "$out" --floor-only "${T:?}/floor" "$tl"
}

# refused <name> <sed expression>: the good report with one row changed is
# refused, and the message holds the row as it stands.
refused() {
	wanted "$1" || return 0
	sed "$2" "${T:?}/good" > "${T:?}/broken"
	row=$(diff "${T:?}/good" "${T:?}/broken" | sed -n 's/^> //p')
	[ -n "$row" ] || { failed "the edit changed no row"; return 0; }
	printf '%s\n' 'llvm-cov 50' > "${T:?}/floor"
	check 1 "coverage: FAIL: malformed report row '*" "${T:?}/floor" llvm-cov "${T:?}/broken"
	grep -qF "'$row'" "${T:?}/out" || failed "the message does not hold the row '$row'"
}

# sample <file> <"path lines missed">...: the report coverage.sh prints.
sample() {
	f=$1
	shift
	printf '%s\n' "$@" > "${T:?}/summary"
	sh "${T:?}/report.sh" "${T:?}/summary" > "${T:?}/$f"
}

# cases <directory of the three files> [<the one case to run>]
cases() {
	dir=$1
	only=${2:-}
	bad=0
	: > "${T:?}/out"
	{ sed -n '/^report() {$/,/^}$/p' "$dir/coverage.sh"; echo 'report "$1"'; } > "${T:?}/report.sh"
	# src/common 508 of 1000 lines, src/server 200 of 400, total 708 of 1400
	sample good 'src/common/a.c 600 300' 'src/common/shared/b.c 400 192' 'src/server/c.c 400 200'
	# cl_parse.c 100 of 200 lines, in 1000 of 1900 of src/client
	sample files 'src/client/cl_parse.c 200 100' 'src/client/cl_main.c 1700 800'
	# 18.996% and 19.000%, both printed as 19.00%
	sample under 'src/server/c.c 4243 3437'
	sample exact 'src/server/c.c 4300 3483'
	: > "${T:?}/empty"
	grep -v TOTAL "${T:?}/good" > "${T:?}/cut" || true

	run "old one-line file" 0 'coverage: ok*' llvm-cov good 'llvm-cov 50' 'gcov 25'
	run "total below floor" 1 '*TOTAL covers 708 of 1400 lines (50.57%), below its floor of 51%*' llvm-cov good 'llvm-cov 51'
	run "directory at floor" 0 'coverage: ok*' llvm-cov good 'llvm-cov 50' 'llvm-cov src/server 50'
	run "directory below floor" 1 '*src/common covers 508 of 1000 lines (50.80%), below its floor of 51%*' \
		llvm-cov good 'llvm-cov 50' 'llvm-cov src/common 51'

	run "file below floor" 1 '*src/client/cl_parse.c covers 100 of 200 lines (50.00%), below its floor of 51%*' \
		llvm-cov files 'llvm-cov 52' 'llvm-cov src/client 52' 'llvm-cov src/client/cl_parse.c 51'
	run "file at floor" 0 'coverage: ok*' llvm-cov files 'llvm-cov 52' 'llvm-cov src/client/cl_parse.c 50'

	# The lines, not the printed percent
	run "18.996% is below 19%" 1 '*src/server covers 806 of 4243 lines (19.00%), below its floor of 19%*' \
		llvm-cov under 'llvm-cov 18' 'llvm-cov src/server 19'
	run "a total of 18.996% is below 19%" 1 '*TOTAL covers 806 of 4243 lines (19.00%), below its floor of 19%*' \
		llvm-cov under 'llvm-cov 19'
	run "19.000% is not below 19%" 0 'coverage: ok*' llvm-cov exact 'llvm-cov 19' 'llvm-cov src/server 19'

	# One point prints the line to write, rounded down; two points fail
	run "total one point above" 0 "*RATCHET: TOTAL*replace 'llvm-cov 49' with 'llvm-cov 50'*coverage: ok*" \
		llvm-cov good 'llvm-cov 49'
	run "directory 1.996 points above" 0 \
		"*RATCHET: src/server*replace 'llvm-cov src/server 17' with 'llvm-cov src/server 18'*coverage: ok*" \
		llvm-cov under 'llvm-cov 18' 'llvm-cov src/server 17'
	run "total two points above" 1 "*FAIL: RATCHET: TOTAL*replace 'llvm-cov 17' with 'llvm-cov 19'" \
		llvm-cov exact 'llvm-cov 17'
	run "directory two points above" 1 \
		"*FAIL: RATCHET: src/server*replace 'llvm-cov src/server 48' with 'llvm-cov src/server 50'" \
		llvm-cov good 'llvm-cov 50' 'llvm-cov src/server 48'
	run "every line to write in one run" 1 \
		"*with 'llvm-cov 50'*with 'llvm-cov src/common 50'*with 'llvm-cov src/server 50'" \
		llvm-cov good 'llvm-cov 0' 'llvm-cov src/common 0' 'llvm-cov src/server 0'
	run "gcov above floor only prints" 0 "*RATCHET: TOTAL*replace 'gcov 25' with 'gcov 50'*coverage: ok*" \
		gcov good 'llvm-cov 99' 'gcov 25'

	# A report that cannot be read
	refused "an extra column" 's|50\.80%|& 7|'
	refused "a missing column" 's|\(src/common/\*\* .*\)  *[0-9.]*%$|\1|'
	refused "a percent of 7900%" 's|50\.80%|7900.00%|'
	refused "a percent that is not NN.NN%" 's|50\.80%|50.8%|'
	refused "a percent of other lines" 's|50\.80%|50.81%|'
	refused "covered above lines" 's|508  *50\.80%|1100 110.00%|'
	refused "no lines" 's|1000  *508  *50\.80%|0 0 0.00%|'
	refused "lines not a number" 's| 1000 | 1000x |'
	refused "covered not a number" 's| 508  *50| 508x 50|'
	refused "a directory twice" 's|src/server/\*\*|src/common/**|'
	refused "a line that is no row" 's|^  by top-level directory:$|awk: out of memory|'
	run "an empty report" 1 "*'TOTAL' (llvm-cov), which this run did not measure" llvm-cov empty 'llvm-cov 0'
	run "a report cut off" 1 "*'TOTAL' (llvm-cov), which this run did not measure" llvm-cov cut 'llvm-cov 0'

	# The floor file
	run "unknown directory (floor 0)" 1 "*'src/commmon' (llvm-cov), which this run did not measure" \
		llvm-cov good 'llvm-cov 50' 'llvm-cov src/commmon 0'
	run "gcov directory lines are not checked" 0 'coverage: ok*' llvm-cov good 'llvm-cov 50' 'gcov 25' 'gcov src/nowhere 99'
	run "missing total line" 1 '*exactly one*' llvm-cov good 'llvm-cov src/common 50'
	floor_only "a good file" 0 '' llvm-cov '# comment' '' 'llvm-cov 33' 'llvm-cov src/common 49'
	floor_only "non-numeric directory floor" 1 '*whole number*' llvm-cov 'llvm-cov 33' 'llvm-cov src/common x'
	floor_only "duplicate directory line" 1 '*two*lines' llvm-cov 'llvm-cov 33' 'llvm-cov src/common 10' 'llvm-cov src/common 11'
	floor_only "four-field directory line" 1 '*malformed line*' llvm-cov 'llvm-cov 33' 'llvm-cov src/common 49 extra'
	floor_only "four-field gcov line" 1 '*malformed line*' gcov 'llvm-cov 33' 'gcov 25' 'gcov src/common 1 2'
	for tl in llvm-cov gcov; do
		floor_only "unknown tool line ($tl)" 1 '*unknown tool*' "$tl" 'llvm-cov 33' 'gcov 25' 'llvn-cov src/common 49'
		if wanted "the repository's floor file ($tl)"; then
			check 0 '' --floor-only "$dir/coverage-floor" "$tl"
		fi
	done
	for d in src/client src/client/cl_download.c src/client/cl_parse.c src/common src/server; do
		if wanted "a floor for $d"; then
			grep -qE "^llvm-cov $d [0-9]+\$" "$dir/coverage-floor" || failed "no 'llvm-cov $d N' line in coverage-floor"
		fi
	done
	if wanted "the floor file is read before the build"; then
		awk '/--floor-only "\$floorfile"/ { f = 1 } /^\tmake -B / { exit !f } END { exit !f }' "$dir/coverage.sh" ||
			failed "coverage.sh does not validate the floor file before make"
	fi
	[ "$bad" -eq 0 ]
}

cases scripts || exit 1

# mutant <case that must fail> <file> <sed expression>
mutant() {
	mkdir -p "${T:?}/m"
	cp scripts/coverage.sh scripts/coverage-check.sh scripts/coverage-floor "${T:?}/m/"
	sed "$3" "scripts/$2" > "${T:?}/m/$2"
	if cmp -s "scripts/$2" "${T:?}/m/$2"; then
		echo "FAIL: mutant '$3' of $2 changed nothing" >&2
		mbad=1
	elif cases "${T:?}/m" "$1" 2> /dev/null; then
		echo "FAIL: mutant '$3' of $2 passes '$1'" >&2
		mbad=1
	fi
}

mbad=0
c=coverage-check.sh
# The card's five
mutant "a floor for src/client" coverage-floor '/^llvm-cov src\/client /d'
mutant "18.996% is below 19%" $c 's/if (100 \* c < f \* l)/if (percent[r] + 0 < f)/'
mutant "an extra column" $c 's/NF != 4 ||/NF < 4 ||/'
mutant "a percent of 7900%" $c 's/ || $4 != sprintf(.*) {$/ {/'
mutant "total two points above" $c 's/fail("RATCHET: " \(.*\) todo)$/print("RATCHET: " \1 todo)/'
# coverage.sh prints an extra column, another percent or the old total line
mutant "old one-line file" coverage.sh 's/%8d %7\.2f%%\\n", tk/%8d 7 %7.2f%%\\n", tk/'
mutant "old one-line file" coverage.sh 's/%7\.2f%%\\n", "TOTAL"/%7.1f%%\\n", "TOTAL"/'
mutant "old one-line file" coverage.sh 's/printf .*"TOTAL", .*/printf "TOTAL %.2f%% of %d lines\\n", pct(all, allm), all/'
mutant "the floor file is read before the build" coverage.sh '/--floor-only "/d'
mutant "file at floor" coverage.sh '/own\[i\], ol\[i\]/d'
mutant "file at floor" $c 's/$2 ~ [^ ]* ? $2 : $2/$2/'
mutant "a floor for src/client/cl_parse.c" coverage-floor '/cl_parse\.c [0-9]/d'
# The other conditions on a row
mutant "a directory twice" $c 's/ || $1 in lines//'
mutant "lines not a number" $c 's/ $2 !~ [^ ]* ||//'
mutant "covered not a number" $c 's/ $3 !~ [^ ]* ||//'
mutant "no lines" $c 's/$2 + 0 == 0 || //'
mutant "covered above lines" $c 's/$3 + 0 > $2 + 0 || //'
mutant "an extra column" $c 's/" $0 "/a row/'
mutant "unknown directory (floor 0)" $c 's/if (!(r in lines)) {/if (0) {/'
# The ratchet: one point, two points, for a directory, unrounded, not for gcov
mutant "total one point above" $c 's/(f + 1) \* l/(f + 2) * l/'
mutant "directory two points above" $c 's/>= (f + 2) \* l/> (f + 2) * l/'
mutant "directory two points above" $c 's/tool == "llvm-cov" &&/name == "TOTAL" \&\&/'
mutant "directory 1.996 points above" $c 's/100 \* c >= (f + 2) \* l/percent[r] + 0 >= f + 2/'
mutant "directory 1.996 points above" $c 's/int(100 \* c \/ l)/int(percent[r])/'
mutant "gcov above floor only prints" $c 's/tool == "llvm-cov" && //'
[ "$mbad" -eq 0 ] || exit 1
echo "check-coverage-floor: ok"
