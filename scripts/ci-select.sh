#!/bin/bash
# The check selector of the invariants job (TASK211). scripts/ci-checks.sh
# runs it, with CI_CHECKS_GROUP set, to choose the checks one job of the
# matrix in .github/workflows/macos.yml runs; tests/check-ci-map.sh tests it.
#
# Usage: scripts/ci-select.sh <map> <group> <changed> [--base <commit>] <check>...
#   <map>      tests/ci-map.txt, or a copy of it
#   <group>    fast, fast2, harness or ios; or mutants (below)
#   <changed>  a file of the paths a pull request changes, each one ended by
#              a NUL (git diff -z --name-only), or - for every path (a push,
#              the nightly run, or a change that could not be read)
#   <commit>   what the change is against (HEAD^1 of a pull request's merge,
#              the merge base in the local gate): see "Added lines" below
#   <check>    the candidates: the names of tests/ci-checks.txt, in order
# Prints the candidates the group runs, one name a line, in the order given,
# and on standard error one line that says why. Prints a path never, only
# counts: a name a pull request chose is not echoed into the log.
#
# The groups. The map puts every check of tests/ci-checks.txt in one group:
#   ios      the checks named by an "ios" line (tests/check-ios.sh);
#   harness  the checks named by a "harness" line, the slow self-tests of the
#            harness, each with the path globs that can change its result;
#   fast2    the checks named by a "fast2" line, the second half of the
#            checks that run on every change (PERF13);
#   fast     every other candidate, a "fast" line or no line at all, so a
#            check the map does not name still runs, in the fast job.
# fast, fast2 and ios do not depend on the change. harness does:
#   - with <changed> -, every harness check; the map must name at least one
#     harness check among the candidates, or the script exits 2 (fail closed, FIX337);
#   - otherwise every harness check when the list holds no path, when it is
#     not ended by a NUL, or when one path is the map or tests/ci-checks.txt
#     (but see "Added lines" below),
#     tests/ci-local-only.txt, scripts/ci-checks.sh, this script or under
#     .github/ (those are fixed here, so a change to the map cannot remove
#     them), or matches a "full" or an "all" glob, or matches no "harness",
#     "mutants" or "product" glob (a path no harness check reads): fail
#     closed;
#   - otherwise the harness checks whose "harness" or "mutants" globs match
#     a path.
# mutants (TASK257, TASK310) prints the candidates that have a "mutants" line
# and whose mutants a change may leave out: those none of whose "mutants"
# globs matches a path. It prints none (every mutant runs) with <changed> -
# and on every fail-closed reason above but an "all" glob: no path, no NUL
# at the end, a fixed path, a "full" glob, a path in no entry. The caller
# sets CHECK_<NAME>_MUTANTS=0 for each name printed, and the check then runs
# its plain cases alone; a failure or no output leaves every mutant on.
# Added lines (PERF5). With --base, a change to tests/ci-map.txt or
# tests/ci-checks.txt is no fixed path when all it does is add lines: every
# line of the two files at <commit>, read from git, is still there in its
# order. The globs are then those of the map at <commit>, so no added line
# takes a check or a mutant away, and the checks the added lines name are
# chosen too, with their mutants. The two fixed paths stay fixed on a removed,
# edited or moved line (a comment too), an added "all", "full" or "product"
# line (it names no check), a file git cannot give at <commit> or HEAD, a
# work tree copy that is not HEAD's, another spelling of the path, and
# without --base.
# A glob is a shell case pattern over the whole path ("*" matches "/" too),
# compared without regard to letter case: the macOS runner's file system
# folds case, so scripts/PINS.sh would be checked out over scripts/pins.sh.
# Each path is data: it is read NUL-delimited, never split, never expanded,
# never evaluated.
#
# The map, one entry a line; a "#" starts a comment, blanks (space, tab)
# separate the fields, a blank line is skipped, a carriage return anywhere
# is refused, and so is a kind that is not spelled as here, in small letters:
#   fast <check>            fast2 <check>    ios <check>
#   harness <check> <glob>  all <glob>  product <glob>
#   mutants <check> <glob>  full <glob>
# A <check> is a tests/check-*.sh name (no "/"); a check is in one group
# only, and a harness check may have many lines. A "mutants" line names a
# check of any group, and puts it in no group; for a fast, fast2 or ios check, which
# runs on every change, it only says when its mutants run. A <glob> starts with a letter, a
# digit, "." or "_", so no glob matches every path.
#
# Exits 2 on a usage error, an unreadable map or changes file, or a map that
# breaks a rule above (this includes group harness when the map names no
# harness check among the candidates, FIX337), and prints nothing on standard output then: the
# caller runs every candidate. Exits 2 too when the answer cannot be written
# (FIX320: a closed standard output, a full disk); part of it may be there
# then, so a caller takes the status first.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
set -f
me=ci-select

die() {
	printf '%s: %s\n' "$me" "$1" >&2
	exit 2
}

[ $# -ge 3 ] || die "usage: scripts/ci-select.sh <map> <group> <changed> [--base <commit>] <check>..."
map=$1
group=$2
changed=$3
shift 3
base=""
if [ "${1-}" = --base ]; then
	[ -n "${2-}" ] || die "--base without a commit"
	base=$2
	shift 2
fi
case $group in
	fast | fast2 | harness | ios | mutants) ;;
	*) die "unknown group (fast, fast2, harness, ios or mutants)" ;;
esac
[ -f "$map" ] && [ -r "$map" ] || die "cannot read the map"
cr=$(printf '\r')
nl='
'

# ---- The map, as parallel arrays: kind, check name (or ""), glob (or ""),
# line number. --
k=()
c=()
g=()
e=()
ln=0
while IFS= read -r line || [ -n "$line" ]; do
	ln=$((ln + 1))
	case $line in
		*"$cr"*) die "map line $ln holds a carriage return" ;;
	esac
	line=${line%%#*}
	# split by the shell (set -f: no glob is expanded), not by a here-string:
	# bash 3.2 writes one to a file, and on a full disk each line came back
	# empty, a map of no checks (FIX320)
	# shellcheck disable=SC2206
	f=($line)
	[ ${#f[@]} -gt 0 ] || continue
	case ${f[0]} in
		fast | fast2 | ios) [ ${#f[@]} -eq 2 ] || die "map line $ln: '${f[0]} <check>'" ;;
		harness | mutants) [ ${#f[@]} -eq 3 ] || die "map line $ln: '${f[0]} <check> <glob>'" ;;
		all | product | full) [ ${#f[@]} -eq 2 ] || die "map line $ln: '${f[0]} <glob>'" ;;
		*) die "map line $ln: an unknown kind (fast, fast2, ios, harness, mutants, all, full, product)" ;;
	esac
	n="" p=""
	case ${f[0]} in
		fast | fast2 | ios) n=${f[1]} ;;
		harness | mutants) n=${f[1]} p=${f[2]} ;;
		*) p=${f[1]} ;;
	esac
	if [ -n "$n" ]; then
		case $n in
			*/*) die "map line $ln: a check name holds a '/'" ;;
			check-*.sh) ;;
			*) die "map line $ln: not a tests/check-*.sh name" ;;
		esac
	fi
	if [ -n "$p" ]; then
		case ${p:0:1} in
			[A-Za-z0-9._]) ;;
			*) die "map line $ln: a glob starts with a letter, a digit, '.' or '_'" ;;
		esac
	fi
	k[${#k[@]}]=${f[0]}
	c[${#c[@]}]=$n
	g[${#g[@]}]=$p
	e[${#e[@]}]=$ln
done < "$map"
# from here on, so that the globs mind no letter case and a kind does: a
# "Fast" line would put its check in a group no job runs (PERF5)
shopt -s nocasematch

# The checks the map puts in a group and their groups, one entry a check, in
# parallel arrays (PERF8: built once; a scan of the whole map in a subshell
# for every line and every candidate was most of this script's time). Names
# are compared with "[ = ]", which minds letter case whatever nocasematch says
gn=()
gk=()
# group_of <check>: sets _r to fast, fast2, ios or harness, or "" for none
group_of() {
	_r=""
	for ((i = 0; i < ${#gn[@]}; i++)); do
		[ "${gn[i]}" = "$1" ] || continue
		_r=${gk[i]}
		return 0
	done
}
# every named check's, so a conflict is an error whatever the candidates
for ((j = 0; j < ${#c[@]}; j++)); do
	[ -n "${c[j]}" ] || continue
	[ "${k[j]}" != mutants ] || continue
	group_of "${c[j]}"
	if [ -z "$_r" ]; then
		gn[${#gn[@]}]=${c[j]}
		gk[${#gk[@]}]=${k[j]}
	elif [ "$_r" != "${k[j]}" ]; then
		die "the map puts ${c[j]} in two groups ($_r, ${k[j]})"
	fi
done
# the checks that have a "mutants" line, each in a group (TASK310: a fast,
# fast2 or ios check may have one too: it runs on every change, and a mutants line only
# says when its mutants run)
hasmut=" "
for ((j = 0; j < ${#k[@]}; j++)); do
	[ "${k[j]}" = mutants ] || continue
	group_of "${c[j]}"
	[ -n "$_r" ] || die "the map has a mutants line for ${c[j]}, which is in no group"
	case $hasmut in *" ${c[j]} "*) ;; *) hasmut="$hasmut${c[j]} " ;; esac
done
cand=()
cgrp=()
for n; do
	case $n in
		*/* | *[[:space:]]*) die "a candidate is not a check name" ;;
		check-*.sh) ;;
		*) die "a candidate is not a check name" ;;
	esac
	group_of "$n"
	cand[${#cand[@]}]=$n
	cgrp[${#cgrp[@]}]=$_r
done
[ ${#cand[@]} -gt 0 ] || die "no candidate"

# lists_added: true when the change only adds lines to the two lists ("Added
# lines" above); $added is then the checks those lines name, and $anew the
# numbers of the map's added lines. No here-string and no process
# substitution (the gate's shell can pass its posix mode on)
lists_added() {
	local l b h line i n bl
	[ -n "$base" ] && [ "$map" = tests/ci-map.txt ] || return 1
	added=" "
	anew=" "
	for l in tests/ci-map.txt tests/ci-checks.txt; do
		b=$(git cat-file blob "$base:$l" 2> /dev/null) && [ -n "$b" ] || return 1
		h=$(git rev-parse -q --verify "HEAD:$l" 2> /dev/null) && [ -n "$h" ] || return 1
		git cat-file blob "$h" 2> /dev/null | cmp -s - "$l" || return 1
		# the lines, blank ones dropped
		IFS=$nl
		bl=($b)
		IFS=$' \t\n'
		i=0
		n=0
		while IFS= read -r line || [ -n "$line" ]; do
			n=$((n + 1))
			[ -n "$line" ] || continue
			if [ "$i" -lt "${#bl[@]}" ] && [ "$line" = "${bl[i]}" ]; then
				i=$((i + 1))
				continue
			fi
			f=(${line%%#*})
			[ ${#f[@]} -gt 0 ] || continue
			if [ "$l" = tests/ci-map.txt ]; then
				case ${f[0]} in
					fast | fast2 | ios | harness | mutants) ;;
					*) return 1 ;;
				esac
				f=("${f[1]}")
				anew="$anew$n "
			fi
			added="$added${f[0]} "
		done < "$l"
		[ "$i" -eq "${#bl[@]}" ] || return 1
	done
}

# answer: writes the collected names, $out, in one printf, and ends the run
# when that fails (FIX320). bash flushes standard output before the printf
# returns, so its status covers the last byte too. The subshell takes along
# the bytes a failed write leaves in bash's buffer, which the next printf,
# die's, would send to standard error; bash's own message is dropped
answer() {
	[ -n "$out" ] || return 0
	(printf '%s' "$out") 2> /dev/null || die "cannot write the answer"
}

# emit <want>: prints the candidates whose group is <want> ("fast" also takes
# those with none); for harness, only those in $sel unless $every is 1
emit() {
	_o=0
	out=""
	for ((j = 0; j < ${#cand[@]}; j++)); do
		_w=${cgrp[j]}
		[ -n "$_w" ] || _w=fast
		[ "$_w" = "$1" ] || continue
		if [ "$1" = harness ] && [ "$every" != 1 ]; then
			case $sel in *" ${cand[j]} "*) ;; *) continue ;; esac
		fi
		out=$out${cand[j]}$nl
		_o=$((_o + 1))
	done
	answer
	count=$_o
}

# mutes: prints the candidates (of any group) that have a "mutants" line and
# are not in $msel
mutes() {
	_o=0
	out=""
	for ((j = 0; j < ${#cand[@]}; j++)); do
		case $hasmut in *" ${cand[j]} "*) ;; *) continue ;; esac
		case $msel in *" ${cand[j]} "*) continue ;; esac
		out=$out${cand[j]}$nl
		_o=$((_o + 1))
	done
	answer
	count=$_o
}

# One doubt, for the local gate and for CI (FIX337): a map that gives the
# harness group no candidate is a map that chooses no harness check for every
# path, which is no answer: fail, and the caller runs every check
if [ "$group" = harness ]; then
	nh=0
	for ((j = 0; j < ${#cand[@]}; j++)); do
		[ "${cgrp[j]}" = harness ] && nh=$((nh + 1))
	done
	[ "$nh" -gt 0 ] || die "the map names no harness check among the candidates (fail closed)"
fi
every=1
sel=" "
msel=" "
count=0
if [ "$group" != harness ] && [ "$group" != mutants ]; then
	emit "$group"
	printf '%s: %s: %d checks\n' "$me" "$group" "$count" >&2
	_ok=1
	exit 0
fi
if [ "$changed" = - ]; then
	if [ "$group" = mutants ]; then
		printf '%s: mutants: every mutant runs: no list of changed paths (a push, the schedule, or a change that could not be read)\n' "$me" >&2
		_ok=1
		exit 0
	fi
	emit harness
	printf '%s: harness: every harness check (%d): no list of changed paths (a push, the schedule, or a change that could not be read)\n' "$me" "$count" >&2
	_ok=1
	exit 0
fi
[ -f "$changed" ] && [ -r "$changed" ] || die "cannot read the changed paths"
grown=0
if lists_added; then
	grown=1
	sel=$added
	msel=$added
	# what is left is the map at $base: an added line's glob matches no path
	for ((i = 0; i < ${#k[@]}; i++)); do
		case $anew in *" ${e[i]} "*) k[i]=added ;; esac
	done
fi

# ---- The changed paths. ---------------------------------------------------
# why: every harness check runs; fwhy: every harness check and every mutant
# run (a fixed path, a "full" glob, a path in no entry, no path, no NUL)
why=""
fwhy=""
np=0
p=""
while IFS= read -r -d '' p; do
	np=$((np + 1))
	case $p in
		tests/ci-map.txt | tests/ci-checks.txt)
			if [ "$grown" != 1 ] || { [ "$p" != tests/ci-map.txt ] && [ "$p" != tests/ci-checks.txt ]; }; then
				fwhy="path $np changes the map or the list of checks, and not by added lines alone"
				break
			fi
			;;
		tests/ci-local-only.txt | \
			scripts/ci-checks.sh | scripts/ci-select.sh | .github/*)
			fwhy="path $np changes the selector, its lists or .github/"
			break
			;;
	esac
	acc=0
	for ((i = 0; i < ${#k[@]}; i++)); do
		case $p in
			${g[i]}) ;;
			*) continue ;;
		esac
		case ${k[i]} in
			full)
				fwhy="path $np matches a \"full\" glob of the map (line kind full)"
				break 2
				;;
			all)
				[ -n "$why" ] || why="path $np matches an \"all\" glob of the map (line kind all)"
				acc=1
				;;
			harness)
				case $sel in *" ${c[i]} "*) ;; *) sel="$sel${c[i]} " ;; esac
				acc=1
				;;
			mutants)
				case $sel in *" ${c[i]} "*) ;; *) sel="$sel${c[i]} " ;; esac
				case $msel in *" ${c[i]} "*) ;; *) msel="$msel${c[i]} " ;; esac
				acc=1
				;;
			product) acc=1 ;;
		esac
	done
	if [ "$acc" != 1 ]; then
		fwhy="path $np is in no map entry (fail closed)"
		break
	fi
	p=""
done < "$changed"
if [ -z "$fwhy" ] && [ -n "$p" ]; then
	fwhy="the list of changed paths is not ended by a NUL"
fi
if [ -z "$fwhy" ] && [ "$np" -eq 0 ]; then
	fwhy="the change holds no path"
fi
if [ "$group" = mutants ]; then
	if [ -n "$fwhy" ]; then
		printf '%s: mutants: every mutant runs: %s\n' "$me" "$fwhy" >&2
		_ok=1
		exit 0
	fi
	mutes
	printf '%s: mutants: the mutants of %d checks left out for the %d changed paths\n' "$me" "$count" "$np" >&2
	_ok=1
	exit 0
fi
[ -z "$fwhy" ] || why=$fwhy
if [ -n "$why" ]; then
	every=1
	emit harness
	printf '%s: harness: every harness check (%d): %s\n' "$me" "$count" "$why" >&2
	_ok=1
	exit 0
fi
every=0
emit harness
printf '%s: harness: %d checks for the %d changed paths\n' "$me" "$count" "$np" >&2
_ok=1
exit 0
