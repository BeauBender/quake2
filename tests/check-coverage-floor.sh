#!/bin/sh
# Invariant: scripts/coverage-check.sh (the floor check of scripts/coverage.sh,
# TASK304, FIX305) compares the covered lines with each floor, not the rounded
# percent; fails below a floor, on an llvm-cov floor two points or more below
# the measurement, on a floor line for a directory the run did not measure, on
# a report row that is not as coverage.sh prints it and on a malformed floor
# file; the floors it says to write pass, also when the next run differs by a
# few lines; and scripts/coverage-floor holds src/client, src/common and
# src/server, which parse what a server or a client sends, and cl_download.c,
# cl_parse.c and cl_tempentities.c themselves.
#
# The reports come out of coverage.sh's own report function, run on the small
# summaries below, so a change of the format in one script fails here until
# the other one follows. The cases of a whole run start coverage.sh itself,
# with stand-ins for the compiler, make, llvm's tools and gcov: its status is
# that of the floor check, it stops before make on a malformed floor file, it
# notices a suite, an llvm-profdata, an llvm-cov or a gcov that fails, and it
# leaves out no .c file of src/ that llvm-cov measured. Nothing is built. The
# mutants at the end each change one of the three files, and the case they name
# must then fail.
#
# Usage: tests/check-coverage-floor.sh
set -eu
cd "$(dirname "$0")/.."
# awk prints a decimal comma in some locales, and the cases hold a point.
LC_ALL=C
export LC_ALL

T=$(mktemp -d "${TMPDIR:-/tmp}/cov-floor.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

# stand_in <name> <line>...: a program for the cases that run coverage.sh whole
stand_in() {
	prog=${T:?}/bin/$1
	shift
	printf '%s\n' '#!/bin/sh' "$@" > "$prog"
	chmod +x "$prog"
}
mkdir "${T:?}/bin"
# The one that $STOP names fails, llvm-cov and gcov after the first file. The
# files that they measure are the lines of $SENT: a name, its lines, the covered.
stand_in cc 'echo "clang version 21.0.0"'
stand_in gcc 'echo "gcc version 15.2.0"'
stand_in xcrun 'echo "$2"'
stand_in make ': > made' \
	'while read -r f n hit; do o=build/coverage/${f%.c}.gcno; mkdir -p "${o%/*}"; : > "$o"; done < "$SENT"' \
	'[ "$STOP" != make ] || exit 2'
stand_in llvm-profdata '[ "$STOP" != llvm-profdata ] || exit 1'
stand_in llvm-cov 'case " $* " in *" -ignore-filename-regex=(^|/)tests/ "*) ;; *) exit 1 ;; esac' \
	'while read -r f n hit; do printf "SF:$PWD/$f\nLF:$n\nLH:$hit\nend_of_record\n"' \
	'[ "$STOP" != llvm-cov ] || exit 1; done < "$SENT"'
stand_in gcov '[ "$STOP" != gcov ] || [ "$4" = src/common/a.c ] || exit 1' \
	'awk -v f="$4" -v q="\047" '"'"'$1 == f { printf "File %s%s%s\nLines executed:%.2f%% of %d\n", q, f, q, 100 * $3 / $2, $2 }'"'"' "$SENT"'
printf '%s\n' 'src/common/a.c 1000 508' 'src/server/c.c 400 200' > "${T:?}/two"
find src -name '*.c' | sed 's/$/ 2 1/' > "${T:?}/all"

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

# judge <status> <status wanted> <output, a glob>
judge() {
	[ "$1" = "$2" ] || { failed "exit $1, want $2"; return 0; }
	case $(cat "${T:?}/out") in
		$3) ;;
		*) failed "the output is not '$3'" ;;
	esac
}

# check <status> <output, a glob> <argument of coverage-check.sh>...
check() {
	want=$1
	text=$2
	shift 2
	got=0
	sh "$dir/coverage-check.sh" "$@" > "${T:?}/out" 2>&1 || got=$?
	judge "$got" "$want" "$text"
}

# whole <name> <status> <output, a glob> <compiler> <"", or the tool that fails>
# <the files measured: two or all> <floor line>...: coverage.sh itself, in a tree
# of its own, in a locale with a decimal comma where the system has it. The file
# "made" says that make ran.
whole() {
	wanted "$1" || return 0
	want=$2 text=$3 comp=$4 stop=$5 sent=$6
	shift 6
	rm -rf "${T:?}/tree"
	mkdir -p "${T:?}/tree/scripts"
	cp "$dir/coverage.sh" "$dir/coverage-check.sh" "${T:?}/tree/scripts/"
	printf '%s\n' "$@" > "${T:?}/tree/scripts/coverage-floor"
	got=0
	STOP=$stop SENT=${T:?}/$sent CC=$comp PATH=${T:?}/bin:$PATH LC_ALL=de_DE.UTF-8 \
		sh "${T:?}/tree/scripts/coverage.sh" > "${T:?}/out" 2>&1 || got=$?
	judge "$got" "$want" "$text"
}

# rows <lines>: a report with a row for each count of covered lines of a file
# of 7, 750 and 2000 lines, each row with <lines> more: at most 3 of 750.
rows() {
	awk -v more="$1" 'BEGIN {
		n = split("7 750 2000", size)
		for (i = 1; i <= n; i++) {
			l = size[i]
			d = l == 7 ? 0 : l == 750 && more > 3 ? 3 : l == 750 && more < -3 ? -3 : more
			for (c = 0; c <= l; c++) {
				k = c + d < 0 ? 0 : c + d > l ? l : c + d
				printf "  src/%d/%d.c %d %d %.2f%%\n", l, c, l, k, 100 * k / l
			}
		}
		print "  TOTAL 1 1 100.00%"
	}'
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
	# cl_parse.c 110 of 200 lines, cl_download.c 90 of 100, cl_tempentities.c 80 of 200, src/client 1100 of 2000
	sample files 'src/client/cl_parse.c 200 90' 'src/client/cl_download.c 100 10' \
		'src/client/cl_tempentities.c 200 120' 'src/client/cl_main.c 1500 680'
	# 18.996% and 19.000%, both printed as 19.00%, and 9 and 10 lines more
	sample under 'src/server/c.c 4243 3437'
	sample exact 'src/server/c.c 4300 3483'
	sample nine 'src/server/c.c 4300 3474'
	sample ten 'src/server/c.c 4300 3473'
	: > "${T:?}/empty"
	grep -v TOTAL "${T:?}/good" > "${T:?}/cut" || true

	run "old one-line file" 0 'coverage: ok*' llvm-cov good 'llvm-cov 50' 'gcov 25'
	run "total below floor" 1 '*TOTAL covers 708 of 1400 lines (50.57%), below its floor of 51%*: doc/085_unittests.md, "Coverage"' \
		llvm-cov good 'llvm-cov 51'
	run "directory at floor" 0 'coverage: ok*' llvm-cov good 'llvm-cov 50' 'llvm-cov src/server 50'
	run "directory below floor" 1 '*src/common covers 508 of 1000 lines (50.80%), below its floor of 51%*' \
		llvm-cov good 'llvm-cov 50' 'llvm-cov src/common 51'

	run "file below floor" 1 '*src/client/cl_parse.c covers 110 of 200 lines (55.00%), below its floor of 56%*' \
		llvm-cov files 'llvm-cov 55' 'llvm-cov src/client 55' 'llvm-cov src/client/cl_parse.c 56'
	run "files at floor" 0 'coverage: ok*' \
		llvm-cov files 'llvm-cov 55' 'llvm-cov src/client/cl_download.c 90' 'llvm-cov src/client/cl_parse.c 55' \
		'llvm-cov src/client/cl_tempentities.c 40'

	# The lines, not the printed percent
	run "18.996% is below 19%" 1 '*src/server covers 806 of 4243 lines (19.00%), below its floor of 19%*' \
		llvm-cov under 'llvm-cov 18' 'llvm-cov src/server 19'
	run "a total of 18.996% is below 19%" 1 '*TOTAL covers 806 of 4243 lines (19.00%), below its floor of 19%*' \
		llvm-cov under 'llvm-cov 19'
	run "19.000% is not below 19%" 0 'coverage: ok*' llvm-cov exact 'llvm-cov 19' 'llvm-cov src/server 19'

	# The line to write is printed from one point and ten lines above a floor,
	# or in a small file one point and a half; two points fail
	run "total one point above" 0 "*RATCHET: TOTAL*replace 'llvm-cov 49' with 'llvm-cov 50'*coverage: ok*" \
		llvm-cov good 'llvm-cov 49'
	run "directory 1.996 points above" 0 \
		"*RATCHET: src/server*replace 'llvm-cov src/server 17' with 'llvm-cov src/server 18'*coverage: ok*" \
		llvm-cov under 'llvm-cov 18' 'llvm-cov src/server 17'
	run "one point and ten lines above" 0 \
		"*RATCHET: src/server*replace 'llvm-cov src/server 18' with 'llvm-cov src/server 19'*coverage: ok*" \
		llvm-cov ten 'llvm-cov 19' 'llvm-cov src/server 18'
	run "one point and nine lines above" 0 'coverage: ok*' llvm-cov nine 'llvm-cov 18' 'llvm-cov src/server 18'
	run "one point above" 0 'coverage: ok*' llvm-cov exact 'llvm-cov 18' 'llvm-cov src/server 18'
	run "total two points above" 1 "*FAIL: RATCHET: TOTAL*replace 'llvm-cov 17' with 'llvm-cov 18'" \
		llvm-cov exact 'llvm-cov 17'
	run "directory two points above" 1 \
		"*FAIL: RATCHET: src/server*replace 'llvm-cov src/server 48' with 'llvm-cov src/server 49'" \
		llvm-cov good 'llvm-cov 50' 'llvm-cov src/server 48'
	run "every line to write in one run" 1 \
		"*with 'llvm-cov 50'*with 'llvm-cov src/common 50'*with 'llvm-cov src/server 49'" \
		llvm-cov good 'llvm-cov 0' 'llvm-cov src/common 0' 'llvm-cov src/server 0'
	if wanted "the lines to write pass"; then
		rows 0 > "${T:?}/rows"
		awk 'BEGIN { print "llvm-cov 99" } $1 != "TOTAL" { print "llvm-cov", $1, 0 }' "${T:?}/rows" > "${T:?}/floor"
		check 1 '*' "${T:?}/floor" llvm-cov "${T:?}/rows"
		sed -n "s/.* replace '.*' with '\(.*\)'\$/\1/p" "${T:?}/out" > "${T:?}/written"
		awk 'NR == FNR { to[$2] = $0; next } { print ($2 in to ? to[$2] : $0) }' "${T:?}/written" "${T:?}/floor" > "${T:?}/floors"
		# with nothing more to write for the same run
		check 0 'coverage: ok*' "${T:?}/floors" llvm-cov "${T:?}/rows"
		# and still when 10 lines of 2000, or 3 of 750, come or go
		for more in -10 -3 3 10; do
			rows "$more" > "${T:?}/rows"
			check 0 '*coverage: ok*' "${T:?}/floors" llvm-cov "${T:?}/rows"
		done
	fi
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
	for d in src/client src/client/cl_download.c src/client/cl_parse.c src/client/cl_tempentities.c src/common src/server; do
		if wanted "a floor for $d"; then
			grep -qE "^llvm-cov $d [0-9]+\$" "$dir/coverage-floor" || failed "no 'llvm-cov $d N' line in coverage-floor"
		fi
	done

	# coverage.sh as a whole: 50.57% in total
	whole "a whole run" 0 '*coverage: ok (total 50.57%, llvm-cov)' cc '' two 'llvm-cov 50' 'llvm-cov src/server 49' 'gcov 25'
	whole "a whole run with gcc" 0 '*coverage: ok (total 50.57%, gcov)' gcc '' two 'llvm-cov 99' 'gcov 50'
	whole "a whole run below a floor" 1 '*src/server covers 200 of 400 lines (50.00%), below its floor of 51%*' \
		cc '' two 'llvm-cov 50' 'llvm-cov src/server 51' 'gcov 25'
	whole "every source file measured" 0 '*coverage: ok (total 50.00%, llvm-cov)' cc '' all 'llvm-cov 50' 'gcov 25'
	if wanted "every source file measured"; then
		# 1 line of 2 covered is 1 missed too, so the two files are the same
		diff "${T:?}/all" "${T:?}/tree/build/coverage/profiles/files.txt" >> "${T:?}/out" 2>&1 ||
			failed "coverage.sh left out a file that llvm-cov measured"
	fi
	whole "a suite that fails" 2 '*' cc make two 'llvm-cov 50' 'gcov 25'
	whole "an llvm-profdata that fails" 1 '*' cc llvm-profdata two 'llvm-cov 50' 'gcov 25'
	whole "an llvm-cov that fails" 1 '*coverage: llvm-cov export failed' cc llvm-cov two 'llvm-cov 50' 'gcov 25'
	whole "a gcov that fails" 1 '*coverage: gcov failed for src/server/c.c' gcc gcov two 'llvm-cov 50' 'gcov 25'
	whole "a malformed floor file" 1 "*the 'gcov' floor must be*" cc '' two 'llvm-cov 50' 'gcov x'
	if wanted "a malformed floor file"; then
		[ ! -e "${T:?}/tree/made" ] || failed "make ran before the floor file was read"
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
mutant "files at floor" coverage.sh '/own\[i\], ol\[i\]/d'
mutant "files at floor" coverage.sh 's/cl_(download|parse/cl_(parse/'
mutant "files at floor" coverage.sh 's/|tempentities)/)/'
mutant "files at floor" coverage.sh 's/ol\[i\] - om\[i\], pct(ol\[i\], om\[i\])/om[i], pct(ol[i], ol[i] - om[i])/'
mutant "files at floor" $c 's/$2 ~ [^ ]* ? $2 : $2/$2/'
mutant "a floor for src/client/cl_parse.c" coverage-floor '/cl_parse\.c [0-9]/d'
mutant "a floor for src/client/cl_tempentities.c" coverage-floor '/cl_tempentities\.c [0-9]/d'
# The other conditions on a row
mutant "a directory twice" $c 's/ || $1 in lines//'
mutant "lines not a number" $c 's/ $2 !~ [^ ]* ||//'
mutant "covered not a number" $c 's/ $3 !~ [^ ]* ||//'
mutant "no lines" $c 's/$2 + 0 == 0 || //'
mutant "covered above lines" $c 's/$3 + 0 > $2 + 0 || //'
mutant "an extra column" $c 's/" $0 "/a row/'
mutant "unknown directory (floor 0)" $c 's/if (!(r in lines)) {/if (0) {/'
mutant "total below floor" $c 's/if (below) print/if (0) print/'
# The ratchet: one point, two points, for a directory, unrounded, not for gcov
mutant "total one point above" $c 's/if (to <= f) continue/if (to <= f + 1) continue/'
mutant "directory two points above" $c 's/>= (f + 2) \* l/> (f + 2) * l/'
mutant "directory two points above" $c 's/tool == "llvm-cov" &&/name == "TOTAL" \&\&/'
mutant "directory 1.996 points above" $c 's/100 \* c >= (f + 2) \* l/percent[r] + 0 >= f + 2/'
mutant "gcov above floor only prints" $c 's/tool == "llvm-cov" && //'
# The floor to write: ten lines, half a percent of a small file, one less
mutant "one point and ten lines above" $c 's/ - to \* l < (/ - to * l <= (/'
mutant "one point and ten lines above" $c 's/(l < 2000 ? l \/ 2 : 1000)/l \/ 2/'
mutant "one point and nine lines above" $c 's/: 1000)/: 900)/'
mutant "the lines to write pass" $c 's/(l < 2000 ? l \/ 2 : 1000)/1000/'
mutant "the lines to write pass" $c 's/ to--$/ to++/'
# coverage.sh drops the status of the floor check or of llvm-cov, checks the
# file alone or the other tool, or reads the file too late or not for gcov
mutant "a whole run below a floor" coverage.sh '$d'
mutant "a whole run below a floor" coverage.sh '$s/$/ || true/'
mutant "a whole run below a floor" coverage.sh '$s/.*/sh scripts\/coverage-check.sh --floor-only "$floorfile" "$tool"/'
mutant "a whole run below a floor" coverage.sh '$s/"$tool"/gcov/'
mutant "a suite that fails" coverage.sh 's/ TEST_ARGS= test$/& || true/'
mutant "a suite that fails" coverage.sh 's/^set -eu$/set -u/'
mutant "an llvm-profdata that fails" coverage.sh 's/"$profdata" merge .*/& || true/'
mutant "an llvm-cov that fails" coverage.sh 's/ || fail "llvm-cov export failed"/ || true/'
mutant "a gcov that fails" coverage.sh 's/ || fail "gcov failed for $src"/ || true/'
mutant "a malformed floor file" coverage.sh 's/"$t" || exit 1$/"$t" || true/'
mutant "a malformed floor file" coverage.sh 's/^for t in llvm-cov gcov; do$/for t in llvm-cov; do/'
mutant "a malformed floor file" coverage.sh '/^for t in/,/^done$/{H;d;};/^export LC_ALL$/G'
# coverage.sh leaves files out of the measurement
mutant "a whole run" coverage.sh 's/(^|\/)tests\//(^|\/)(tests|sv_)\//'
mutant "every source file measured" coverage.sh 's/if (f ~ /if (f !~ "cl_temp" \&\& f ~ /'
# coverage.sh in the caller's locale, where the system has that of whole()
[ "$(LC_ALL=de_DE.UTF-8 awk 'BEGIN { printf "%.1f", 0.5 }')" != 0,5 ] || mutant "a whole run" coverage.sh '/^LC_ALL=C$/d'
[ "$mbad" -eq 0 ] || exit 1
echo "check-coverage-floor: ok"
_ok=1
