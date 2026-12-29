#!/bin/bash
# Invariant (TASK211): the invariants job of .github/workflows/macos.yml runs
# as a matrix of three groups, fast, fast2 (PERF13: the checks that run on
# every change, in two jobs) and ios, with the harness group a job of
# its own that a pull request skips when its change selects no harness
# check (PERF4), and a pull request still runs every check its change can
# affect. scripts/ci-checks.sh runs a group's checks; scripts/ci-select.sh
# chooses them from tests/ci-map.txt.
#
# (a) The map. Every tests/check-*.sh is in the map (a "fast", "fast2",
#     "harness" or "ios" line) or in tests/ci-local-only.txt, so a new check
#     in no group fails here. Every check the map names exists, is in
#     tests/ci-checks.txt and not in tests/ci-local-only.txt, and is in one
#     group; every name of tests/ci-checks.txt is in the map. The harness
#     group holds at least check-metalfx-report, check-bench,
#     check-bounded-run, check-gate-parallel, check-require-guards and
#     check-bench-entry; the ios group is check-ios.sh alone; the harness
#     group never holds check-identity-env (FIX307: the gate's selection
#     could leave it out, and check-pre-push-hook hands it its cases). The selector
#     reads the map without an error. TASK326: the names of
#     tests/ci-checks.txt, and those of the map's "fast" and "fast2" lines
#     taken as the one list they are, are in LC_ALL=C order, so a missing or
#     a second line is seen by eye. The map's "harness", "mutants", "all",
#     "full" and "product" lines are not held to an order: they stand in
#     sections, each under the comment that says why.
# (b) The workflows. macos.yml runs on a push to main, on a pull request and
#     on a schedule; its invariants_macos job has the matrix group [fast,
#     fast2, ios], with no include or exclude and fail-fast false, and the step
#     that runs scripts/ci-checks.sh sets CI_CHECKS_GROUP to the matrix
#     group. The harness group is the job invariants_macos_harness (PERF4):
#     named "invariants_macos (harness)", no strategy, its steps those of
#     invariants_macos with CI_CHECKS_GROUP harness, needing
#     harness_select and with the if: below, which skips it only on a pull
#     request whose harness_select wrote run=false, and with the other
#     macOS jobs on a push whose same_tree wrote run=false; harness_select
#     runs on ubuntu-latest, and its one step select runs
#     .github/scripts/harness-select.sh, whose cases are in (d). TASK355:
#     same_tree runs on a push and, TASK365, on a pull request, looks on the
#     first attempt alone and with the script of HEAD^1, and gated runs on a
#     pull request that same_tree did not skip,
#     each with the script tests/check-full-suite.sh checks and only the
#     read permissions it needs, and gated
#     waits at most 60 minutes, less than its timeout; the build job
#     needs same_tree, the invariants jobs gated too, each macOS job with
#     the if: below; full_suite_passed has the needs: and the if: below
#     and the step name that ci-same-tree.sh reads;
#     codeql runs on the schedule alone (TASK356), its C analysis on
#     macos-latest at every attempt: its runs-on: is the runner of its
#     matrix, which is include: alone, actions on ubuntu-latest and c-cpp on
#     macos-latest. PERF15: every other macOS job of macos.yml has the one
#     runs-on: below, macos-latest on an odd attempt and macos-15 on an even
#     one, but macos-latest at every attempt of the schedule (TASK356: a
#     night that passed left nothing out for macos-15), so no other image
#     and no larger or paid runner; and the step after its checkout is the
#     Xcode step below, whose script is run on stub tools in (d). No step of
#     a macOS job has a continue-on-error:, and none an if: but those below.
#     PERF16: for a change of texts only (text=true of same_tree) the build,
#     the harness job and gated are skipped, and so is full_suite_passed,
#     which wants the output of gated. The matrix job runs, since a skipped
#     one does not report its legs: fast on macOS, with the checks that read a
#     text, fast2 and ios on ubuntu-latest, with no check and without the
#     steps Xcode and Toolchain. The build is no matrix, and is named as the
#     ruleset requires it. macos.yml and
#     cppcheck.yml have the concurrency group below, with
#     cancel-in-progress true: a push to main shares one group, so a newer
#     push cancels the older main run; a pull request has a group of its own
#     number, so only its own newer push cancels it; any other run (the
#     schedule) has a group of its own run id. The committed ruleset
#     requires the four groups' jobs by name. Read with ruby's yaml, as
#     tests/check-workflow-pins.sh reads the workflows.
# (c) The selector, run on lists of changed paths (NUL-ended, as git diff
#     -z writes them): a path no map entry accounts for, a change to the
#     map, the selector, scripts/ci-checks.sh, the two lists or .github/
#     (even when a map says such a path is "product"), an "all" path, an
#     empty list and a list not ended by a NUL all run every harness check;
#     a harness check's own file runs that check and check-require-guards,
#     the one that reads the others (PERF5); a Markdown file at the top runs none; a change under
#     src/client/refresh/metal/ runs the harness checks whose globs match
#     it; names with blanks, a newline, a leading "-" or glob characters
#     are each one path; letter case does not hide a path. FIX320: with
#     standard output closed, with no byte of the answer written and with
#     the answer cut short at its end, it exits 2 with one line on standard
#     error; and it reads the map where no temporary file can be written.
#     PERF5, in a scratch repository with --base: a change that only adds
#     lines to the map and to tests/ci-checks.txt selects what the base's map
#     selects and the checks the added lines name, with their mutants; a glob
#     only an added line holds accounts for no path; a removed, an edited and
#     a moved line of either list, an added "product", "all" or "full" line,
#     a copy that is not HEAD's, a commit git does not have, no --base and
#     a change to the selector beside it each run every harness check and
#     every mutant. (d) and (e) hold that both callers pass the base.
# (d) scripts/ci-checks.sh --select, in a scratch git repository with a
#     merge commit as a pull request checkout is: the harness group reads
#     HEAD^1..HEAD, a push or a HEAD that is not a merge commit runs every
#     harness check, and a selector that fails or prints a name it was not
#     given runs every check of tests/ci-checks.txt. With CI_CHECKS_TEXT=true
#     (PERF16) fast runs the checks of scripts/text-select.sh but the
#     local-only ones, or every check when that list is in doubt, and the
#     other groups run none.
#     .github/scripts/harness-select.sh
#     there (PERF4) writes run=false only for a pull request whose selection
#     succeeds and chooses no harness check, and run=true for a push, the
#     schedule, no event, a selector or list that fails, a choice and a HEAD
#     that is not a merge commit. Then two runs through
#     scripts/gate-checks.sh on stub checks (a push, and the pull request)
#     pass, with the long checks named first.
# (e) scripts/test.sh (TASK227), in scratch repositories with a stub
#     scheduler: a change under src/ alone, a staged, an unstaged and an
#     untracked change each with a committed src/ change, and untracked
#     names with a blank, a newline or a leading "-" leave out exactly
#     the harness checks the selector does not choose, from the checks and
#     from gate_first, on one line that names them and no path; a changed
#     harness path leaves out none; a path a commit since the merge base
#     changed and the lane set back (a stale origin/main) still counts;
#     neither a GLOBIGNORE from the environment nor the gate's own (under
#     SHELLOPTS=allexport) reaches the scheduler's environment; a serial
#     check left out is left out of gate_serial;
#     FIX312: a change of "product" paths alone (docs-only: doc/ and
#     docs/; top-md: README.md), or a selector that prints none on the
#     change (sel-none: it runs the real selector for every path, -),
#     leaves every harness check out, on one line that says so; a change
#     under src/game/ alone (src-game) leaves out every harness check but
#     check-require-guards; a path in no map entry (path-unmapped) runs
#     every check and every mutant, as the selector fails closed;
#     GATE_ALL=1, no origin/main, no merge base, a git error, no scratch
#     directory (no-scratch), a check name the selection does not take
#     (odd-name), no selector (sel-missing), a selector that fails or
#     prints a name it was not given or a name twice, a map that names no
#     harness check (map-noharness: the selector fails, FIX337, the one
#     place of that doubt, which harness-select.sh and ci-checks.sh reach
#     too), and an empty or missing map run every check, on one line that
#     says why. FIX337: HEAD at the merge base with an untracked doc alone
#     (untracked-doc) runs every harness check: an untracked path counts
#     only beside a committed, staged or unstaged one.
# (f) The mutants (TASK257). The map: each of check-metalfx-report,
#     check-bench, check-bounded-run and check-require-guards has a
#     "mutants" line for its own file, reads its switch CHECK_<NAME>_MUTANTS
#     on one line, as [ "${CHECK_<NAME>_MUTANTS:-}" = 0 ] (unset runs every
#     mutant), and every file its mutants change (read from the check) is
#     matched by one of its "mutants" globs or a "full" glob; so is each
#     file the mutants of check-grant (FIX316 round 1) and of check-ios
#     (TASK326) change. TASK271: those four checks print the list
#     themselves (--mutant-inputs), with the files their mutants read; and
#     each file that check-ref-metal names by its path, tests/lib/sanitize.sh
#     among them, is matched too.
#     FIX316: a check that reads its switch has a "mutants" line; one whose
#     tests copy a scripts/lib/ file into a tree has a "mutants" or "full"
#     glob for it; every file of scripts/lib/ is named by a glob of a named
#     check that is not a catch-all. Every
#     "mutants" glob is textually under a "harness" glob of its check, an
#     "all" or a "full" glob (equal to one, or starting with the text of one
#     that ends in its only "*"), so a "mutants" line is never a harness
#     trigger of its own (review round 1, N2). The selector's
#     mutants mode leaves out the mutants of each of them on a change under
#     src/, and none with "-", on a fixed path, a "full" path
#     (scripts/gate-checks.sh, scripts/lib/gate-env.sh, scripts/lib/supervise*,
#     the lock), a path in no entry, an empty list or one not ended by a NUL; a check's own file
#     and a file its mutants change turn its mutants on; an "all" path does
#     not; a "mutants" path runs its check too; a "mutants" line for a check
#     that is not a harness check is refused. check-gate-parallel no longer
#     runs on another check's file, and runs on tests/lib/. In (d)
#     scripts/ci-checks.sh --mutants sets CHECK_<NAME>_MUTANTS=0 for a pull
#     request's chosen harness checks alone, none on a push, the schedule, a
#     selector that fails or prints a stranger or a name twice, and drops
#     one from the environment; in (e) scripts/test.sh does the same for the
#     checks that run, sets none whenever every check runs, and drops one
#     from the environment.
# (g) The stated policy (TASK287), the one line below. The main-push
#     group's cancel-in-progress in macos.yml and cppcheck.yml must equal its
#     cancel= value, and required_status_checks.
#     strict_required_status_checks_policy of .github/rulesets/main-protect.json
#     its strict= value, so changing either takes a change to this line.
#     Today's policy, until the INFORM card for it resolves.
# policy: cancel=true strict=false
# Then each mutant below must be refused by (a) to (g).
#
# Needs bash, awk, git and ruby (its yaml and json).
# Usage: tests/check-ci-map.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
me=check-ci-map
export LC_ALL=C
unset RUBYOPT RUBYLIB

fail=0
bad() {
	printf '%s: %s\n' "$me" "$*"
	fail=1
}

# the stated policy, from the header line "# policy: cancel=<b> strict=<b>"
POLICY=$(sed -n 's/^# policy: \(cancel=[a-z]* strict=[a-z]*\)$/\1/p' "$0")
POL_CANCEL=${POLICY#cancel=}
POL_CANCEL=${POL_CANCEL%% *}
POL_STRICT=${POLICY##*strict=}
case $POL_CANCEL:$POL_STRICT in
	true:true | true:false | false:true | false:false) ;;
	*) bad "the header has no line '# policy: cancel=<true|false> strict=<true|false>'" ;;
esac

MAP=tests/ci-map.txt
SEL=scripts/ci-select.sh
REQ_HARNESS="check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-gate-parallel.sh check-require-guards.sh check-bench-entry.sh"
# the checks whose mutants run only on a change they read (TASK257)
MUT_CHECKS="check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-require-guards.sh check-gate-parallel.sh check-bench-entry.sh"
# the fast, fast2 and ios checks with a "mutants" line (TASK310): they run on every
# change, so their lines are no trigger and need no "harness" glob over them
FAST_MUT_CHECKS="check-ref-metal.sh check-ci-map.sh check-ios.sh check-grant.sh"
# of those, the ones whose mutated files mutfiles reads from the check, so
# that (f)'s glob rule holds for them as for MUT_CHECKS (FIX316 round 1);
# the mutants of the others edit scratch copies, mapped by hand
FAST_MUTFILES="check-grant.sh check-ios.sh check-ref-metal.sh"
# the one concurrency group of both workflows
GROUP="\${{ github.workflow }}-\${{ github.event_name == 'push' && 'main' || github.event.pull_request.number || github.run_id }}"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ci-map.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

# names <file> <ci|local>: the names of a list, as tests/check-ci-parity.sh
# reads them
names() {
	awk -v kind="$2" '
		/\r/ { next }
		{
			sub(/#.*/, "")
			if (kind != "ci")
				sub(/:.*/, "")
			sub(/^[ \t]+/, "")
			sub(/[ \t]+$/, "")
			if ($0 != "")
				print
		}' "$1"
}

# mapped <map>: "<group> <check>" for every fast, fast2, harness and ios line
mapped() {
	awk '
		{
			sub(/#.*/, "")
			if (($1 == "fast" || $1 == "fast2" || $1 == "ios" || $1 == "harness") && $2 != "")
				print $1, $2
		}' "$1" | sort -u
}

# mvar <check>: its switch, CHECK_<NAME>_MUTANTS
mvar() {
	printf '%s_MUTANTS' "$(printf '%s' "${1%.sh}" | tr 'a-z-' 'A-Z_')"
}

# mutfiles <root> <check>: the files the mutants of <check> change, as
# paths from the root (one a line; only files that exist). The checks of
# the first case print their own list, every file their mutants edit or read
# (--mutant-inputs, TASK271); the others are read from their source
mutfiles() {
	local r=$1 n=$2 f
	case $n in
		check-bench.sh | check-require-guards.sh | check-bounded-run.sh | check-metalfx-report.sh)
			# the check's own list (TASK271): every file its mutants edit or read,
			# printed by the check without building or running anything. A check
			# without the mode would run whole, so it is not asked.
			if grep -qxF 'if [ "${1:-}" = --mutant-inputs ]; then' "$r/tests/$n"; then
				bash "$r/tests/$n" --mutant-inputs
			fi
			;;
		check-ref-metal.sh)
			# the files it names in full or under $rm_dir (TASK271); one it
			# makes a name for, or copies with a directory, is not seen here
			grep -v '^[[:space:]]*#' "$r/tests/$n" | sed 's|\${*rm_dir}*|src/client/refresh/metal|g' |
				grep -oE '(src|tests|scripts|third_party)/[A-Za-z0-9_./-]+|Makefile' | sort -u |
				while IFS= read -r f; do [ ! -f "$r/$f" ] || printf '%s\n' "$f"; done
			;;
		check-gate-parallel.sh)
			# (AR-10: a call of a *mut* function that no rule names is
			# unknown-shape, not a file nobody checks; intmut wraps a mutant)
			awk '
				/^mutant / { print "scripts/gate-checks.sh"; next }
				/^cmutant / { print "scripts/lib/" $4; next }
				/^wmut / { print "scripts/test.sh"; next }
				/^smut / { print "tests/check-gate-parallel.sh"; next }
				/^intmut mutant / { print "scripts/gate-checks.sh"; next }
				/^[ \t]*[A-Za-z_]*mut[A-Za-z_]*[ \t]/ && !/^[ \t]*#/ { print "unknown-shape-" NR }
			' "$r/tests/$n"
			;;
		check-bench-entry.sh)
			awk '
				/^\tmutant "\$_f-/ { print "scripts/test.sh"; print "scripts/coverage.sh"; print "scripts/pins.sh"; next }
				/^\tmutant "pins-\$_c-no-lock" pins\.sh / { print "scripts/pins.sh"; next }
				/^mutant / && $3 ~ /^[a-z.-]+\.sh$/ { print "scripts/" $3; next }
				/^[ \t]*[A-Za-z_]*mut[A-Za-z_]*[ \t]/ && !/^[ \t]*#/ { print "unknown-shape-" NR }
			' "$r/tests/$n"
			;;
		check-grant.sh)
			# each mutant is a sed of $src, the grant's source (src=$root/...)
			awk '/^src=\$root\// { s = substr($0, 11) } /^\tmutant / { print s }' "$r/tests/$n"
			;;
		check-ios.sh)
			# the plist templates it fills or refuses, the SDL 3 rules it
			# copies, and the Makefile mk_refused parses
			awk '
				/^[[:space:]]*#/ { next }
				/^mk_refused / { print "Makefile" }
				{
					l = $0
					while (match(l, /(stuff\/[A-Za-z0-9_.\/-]+\.plist\.in|third_party\/sdl3\.make)/)) {
						print substr(l, RSTART, RLENGTH)
						l = substr(l, RSTART + RLENGTH)
					}
				}
			' "$r/tests/$n"
			;;
	esac | sort -u | while IFS= read -r f; do
		# (a directory is one mutant's own scratch entry, not a file it changes)
		if [ -f "$r/$f" ]; then printf '%s\n' "$f"; elif [ ! -d "$r/$f" ]; then printf 'missing:%s\n' "$f"; fi
	done
}

# mut_unreached <map> <check>: of the paths on standard input, those that no
# "mutants" glob of <check> and no "full" glob matches, as the selector
# matches; the paths the selector always runs everything for are left out
mut_unreached() {
	(
		globs=$(sed 's/#.*//' "$1" | awk -v c="$2" '$1 == "mutants" && $2 == c { print $3 } $1 == "full" { print $2 }')
		shopt -s nocasematch
		set -f
		grep -vxE 'tests/ci-(map|checks|local-only)\.txt|scripts/ci-(checks|select)\.sh|\.github/.*' |
			while IFS= read -r p; do
				for gl in $globs; do
					# shellcheck disable=SC2254 # the glob is the pattern
					case $p in $gl) continue 2 ;; esac
				done
				printf '%s\n' "$p"
			done
	)
}
# mut_reached <map> <check> <path>: true when that one is matched
mut_reached() {
	[ -z "$(printf '%s\n' "$3" | mut_unreached "$1" "$2")" ]
}

# mut_under <map> <check> <glob>: true when <glob> is textually under a
# "harness <check>", an "all" or a "full" glob, so every path it matches
# already runs <check>: equal to one, or starting with one's text before a
# "*" that ends it and is its only glob character. Letter case is ignored,
# as the selector ignores it. Inclusion of two globs is not judged beyond
# that: a glob that is not textually under one is refused (TASK257 review
# round 1, N2)
mut_under() {
	local kind c gl x hp
	(
		shopt -s nocasematch
		set -f
		while read -r kind c gl x; do
			case $kind in
				harness) [ "$c" = "$2" ] || continue ;;
				all | full) gl=$c ;;
				*) continue ;;
			esac
			[ -n "$gl" ] || continue
			[[ $3 == "$gl" ]] && exit 0
			case $gl in
				*'*')
					hp=${gl%'*'}
					case $hp in *['*?[\']*) continue ;; esac
					case $3 in "$hp"*) exit 0 ;; esac
					;;
			esac
		done < <(sed 's/#.*//' "$1")
		exit 1
	)
}

# mutfiles_reached <root> <check>: each file the mutants of <check> change
# (mutfiles, at least one) is matched by a "mutants <check>" or a "full"
# glob of the map under <root>
mutfiles_reached() {
	local r=$1 n=$2 f rf=0 rw=
	# those that list their own inputs, and check-ref-metal, name the files they read too
	case $n in check-bench.sh | check-require-guards.sh | check-bounded-run.sh | check-metalfx-report.sh | check-ref-metal.sh) rw=' or read' ;; esac
	f=$(mutfiles "$r" "$n")
	[ -n "$f" ] || { echo "no file the mutants of $n change was found in tests/$n"; return 1; }
	while IFS= read -r f; do
		[ -n "$f" ] || continue
		case $f in
			missing:unknown-shape-*) echo "tests/$n line ${f#missing:unknown-shape-}: unknown-shape: a *mut* call that no rule of mutfiles matched"; rf=1; continue ;;
			missing:*) echo "tests/$n mutates ${f#missing:}, which is not a file"; rf=1; continue ;;
		esac
		echo "the mutants of $n change${rw} $f, which no \"mutants $n\" or \"full\" glob of $MAP matches"
		rf=1
	done <<< "$(printf '%s\n' "$f" | mut_unreached "$r/$MAP" "$n")"
	return $rf
}

# mut_static <root>: (f)'s rules on the map and the four checks
mut_static() {
	local r=$1 m=$1/$MAP n v rd f k gl x mf=0
	# a "mutants" glob under no glob that already runs its check would run
	# the check on that line alone: a harness trigger no "harness" line shows
	while read -r k n gl x; do
		[ "$k" = mutants ] && [ -n "$gl" ] || continue
		case " $FAST_MUT_CHECKS " in *" $n "*) continue ;; esac
		mut_under "$m" "$n" "$gl" ||
			{ echo "the line \"mutants $n $gl\" of $MAP is under no \"harness $n\", \"all\" or \"full\" glob: a path it matches would run $n by that line alone"; mf=1; }
	done < <(sed 's/#.*//' "$m")
	for n in $MUT_CHECKS; do
		grep -qxF "mutants $n tests/$n" "$m" ||
			{ echo "$MAP has no \"mutants $n tests/$n\" line: a change to the check would not run its mutants"; mf=1; }
		v=$(mvar "$n")
		rd=$(grep -v '^[[:space:]]*#' "$r/tests/$n" | grep -F -e "\${$v" -e "\$$v" || true)
		if [ "$(printf '%s\n' "$rd" | grep -c .)" -ne 1 ] ||
			! printf '%s\n' "$rd" | grep -qF "[ \"\${$v:-}\" = 0 ]"; then
			echo "tests/$n does not read $v on one line as [ \"\${$v:-}\" = 0 ] (unset must run every mutant)"
			mf=1
		fi
		mutfiles_reached "$r" "$n" || mf=1
	done
	# TASK310: each fast or ios check with mutants has its own-file line and
	# reads its switch as the others do; FIX316 round 1: one whose mutated
	# files mutfiles reads (FAST_MUTFILES) has a glob for each, as above
	for n in $FAST_MUT_CHECKS; do
		case " $FAST_MUTFILES " in *" $n "*) mutfiles_reached "$r" "$n" || mf=1 ;; esac
		grep -qxF "mutants $n tests/$n" "$m" ||
			{ echo "$MAP has no \"mutants $n tests/$n\" line: a change to the check would not run its mutants"; mf=1; }
		v=$(mvar "$n")
		rd=$(grep -v '^[[:space:]]*#' "$r/tests/$n" | grep -F -e "\${$v" -e "\$$v" || true)
		if [ "$(printf '%s\n' "$rd" | grep -c .)" -ne 1 ] ||
			! printf '%s\n' "$rd" | grep -qF "[ \"\${$v:-}\" = 0 ]"; then
			echo "tests/$n does not read $v on one line as [ \"\${$v:-}\" = 0 ] (unset must run every mutant)"
			mf=1
		fi
	done
	return $mf
}

# fix316_static <root>: FIX316's two rules (docs/runbook/FIX316.md). A check
# that reads its CHECK_<NAME>_MUTANTS switch has a "mutants" line in the map
# (else the gate cannot say when its mutants run, and they run every time).
# Every file under scripts/lib/ is claimed by a "harness", "mutants" or
# "full" glob that names only some of the directory's files: a glob that
# matches every file of scripts/lib/ (scripts/lib/*, scripts/*, *) is a
# catch-all and claims none, so a new file there must be named by a check
fix316_static() {
	local r=$1 m=$1/$MAP f n v k gl x ff=0 lib nf nm hit
	for f in "$r"/tests/check-*.sh; do
		[ -f "$f" ] || continue
		n=${f##*/}
		v=$(mvar "$n")
		grep -v '^[[:space:]]*#' "$f" | grep -qF "$v" || continue
		grep -q "^mutants $n " "$m" ||
			{ echo "tests/$n reads $v but $MAP has no \"mutants $n\" line: its mutants would run on every change"; ff=1; }
	done
	# a check whose tests copy a scripts/lib/ file into a tree (or copy all of
	# scripts/) has a "mutants" or "full" glob for that file, with no
	# exemption for a tree the plain cases build: a mutant can run that case
	# (FIX316 round 1: check-metalfx-report's lock mutants run the e2e-lock
	# trees, which copy the grant)
	for n in $MUT_CHECKS; do
		[ -f "$r/tests/$n" ] || continue
		x=$(grep -v '^[[:space:]]*#' "$r/tests/$n" | grep -E '(^|[[:space:]])cp ' |
			grep -oE "lib/(supervise|supervise_group|grant|bounded|outpath)\.(sh|c|h|py)" | sort -u)
		if grep -v '^[[:space:]]*#' "$r/tests/$n" | grep -qE 'cp -R "\$(here|root)/scripts"'; then
			x=$(cd "$r" && find scripts/lib -type f | sed 's|^scripts/||' | sort -u)
		fi
		for f in $x; do
			mut_reached "$m" "$n" "scripts/$f" ||
				{ echo "tests/$n copies scripts/$f into a tree, which no \"mutants $n\" or \"full\" glob of $MAP matches"; ff=1; }
		done
	done
	lib=$(cd "$r" 2> /dev/null && find scripts/lib -type f 2> /dev/null | sort)
	[ -n "$lib" ] || { echo "no file under $r/scripts/lib (the guard fails closed)"; return 1; }
	nf=$(printf '%s\n' "$lib" | grep -c .)
	while IFS= read -r f; do
		hit=0
		while read -r k n gl x; do
			case $k in
				harness | mutants) [ -n "$gl" ] || continue ;;
				full) gl=$n ;;
				*) continue ;;
			esac
			(
				shopt -s nocasematch
				set -f
				# shellcheck disable=SC2254 # the glob is the pattern
				case $f in $gl) ;; *) exit 1 ;; esac
				nm=0
				while IFS= read -r x; do
					# shellcheck disable=SC2254
					case $x in $gl) nm=$((nm + 1)) ;; esac
				done <<< "$lib"
				[ "$nm" -lt "$nf" ]
			) && { hit=1; break; }
		done < <(sed 's/#.*//' "$m")
		[ "$hit" = 1 ] ||
			{ echo "$f is claimed by no named check of $MAP: a \"harness\", \"mutants\" or \"full\" glob that is not a catch-all must name it (a change to it would otherwise run every check or none)"; ff=1; }
	done <<< "$lib"
	return $ff
}

# perf5_static <root>: a harness self-test that names another one's file
# outside a comment is run by a change to that file (PERF5: such a file is no
# "all" path). The trace by reading is in docs/runbook/PERF5.md; this holds
# the part of it that a name shows
perf5_static() {
	local r=$1 a b pf=0
	for a in $REQ_HARNESS; do
		[ -f "$r/tests/$a" ] || continue
		for b in $REQ_HARNESS; do
			[ "$a" != "$b" ] && grep -v '^[[:space:]]*#' "$r/tests/$a" | grep -qF "$b" || continue
			printf '%s\0' "tests/$b" > "$tmp/s.one"
			[ "$(bash "$r/$SEL" "$r/$MAP" harness "$tmp/s.one" "$a" 2> /dev/null)" = "$a" ] ||
				{ echo "tests/$a names $b, but no line of $MAP runs it when tests/$b changes"; pf=1; }
		done
	done
	return $pf
}

# ---- (a) and (b): static_ok <root> ----------------------------------------
wf_prog='
begin
  require "yaml"
  require "json"
rescue LoadError
  puts "ruby cannot load its yaml library; nothing was checked"
  exit 3
end
GROUP = ARGV[0]
CANCEL = ARGV[3] == "true"
STRICT = ARGV[4] == "true"
$bad = false
def err(m)
  puts m
  $bad = true
end
def map(v)
  v.is_a?(Hash) ? v : {}
end
def load(f)
  YAML.safe_load(File.read(f), permitted_classes: [], aliases: true)
rescue StandardError => e
  puts f + ": cannot be read as YAML (" + e.class.to_s + ")"
  exit 1
end
def conc(t, f)
  c = map(map(t)["concurrency"])
  err(f + ": the concurrency group is not the one of tests/check-ci-map.sh") unless c["group"] == GROUP
  err(f + ": concurrency cancel-in-progress is not " + CANCEL.to_s + ", the stated policy of tests/check-ci-map.sh") unless c["cancel-in-progress"] == CANCEL
end
mac = ARGV[1]
t = load(mac)
on = map(t)["on"] || map(t)[true]
on = map(on)
br = map(on["push"])["branches"]
err(mac + ": push is not on main alone") unless br == ["main"]
err(mac + ": no pull_request trigger") unless on.key?("pull_request")
s = on["schedule"]
unless s.is_a?(Array) && !s.empty? && s.all? { |x| map(x)["cron"].is_a?(String) }
  err(mac + ": no schedule with a cron (the nightly run of every check)")
end
conc(t, mac)
job = map(map(t)["jobs"])["invariants_macos"]
if !job.is_a?(Hash)
  err(mac + ": no invariants_macos job")
else
  st = map(job["strategy"])
  m = map(st["matrix"])
  err(mac + ": invariants_macos: the matrix group is not [fast, fast2, ios]") unless m["group"] == ["fast", "fast2", "ios"]
  err(mac + ": invariants_macos: the matrix has other keys than group") unless m.keys.map(&:to_s) == ["group"]
  err(mac + ": invariants_macos: fail-fast is not false") unless st["fail-fast"] == false
  steps = job["steps"].is_a?(Array) ? job["steps"] : []
  run = steps.select { |x| map(x)["run"].is_a?(String) && x["run"].strip == "scripts/ci-checks.sh" }
  if run.length != 1
    err(mac + ": invariants_macos: not one step whose run is scripts/ci-checks.sh")
  else
    v = map(run[0]["env"])["CI_CHECKS_GROUP"]
    err(mac + ": invariants_macos: CI_CHECKS_GROUP is not ${{ matrix.group }}") unless v.is_a?(String) && v.strip == "${{ matrix.group }}"
    err(mac + ": invariants_macos: CI_CHECKS_TEXT is not the output text of same_tree") unless map(run[0]["env"])["CI_CHECKS_TEXT"] == "${{ needs.same_tree.outputs.text }}"
  end
end
# the harness group, a job of its own that a pull request may skip (PERF4)
HIF = "${{ !cancelled() && needs.same_tree.outputs.run != \x27false\x27 && needs.same_tree.outputs.text != \x27true\x27 && (github.event_name != \x27pull_request\x27 || needs.harness_select.outputs.run != \x27false\x27) }}"
jobs = map(map(t)["jobs"])
hj = jobs["invariants_macos_harness"]
if !hj.is_a?(Hash)
  err(mac + ": no invariants_macos_harness job (the harness group)")
else
  hp = mac + ": invariants_macos_harness: "
  err(hp + "it is not named \"invariants_macos (harness)\", the context the ruleset requires") unless hj["name"] == "invariants_macos (harness)"
  err(hp + "it has a strategy (a skipped matrix job may report under another name)") if hj.key?("strategy")
  err(hp + "it does not need [same_tree, gated, harness_select]") unless hj["needs"] == ["same_tree", "gated", "harness_select"]
  err(hp + "the if: is not the one of tests/check-ci-map.sh (the nightly run and a missing decision run it)") unless hj["if"] == HIF
  if job.is_a?(Hash) && job["steps"].is_a?(Array)
    want = Marshal.load(Marshal.dump(job["steps"]))
    want.each { |x| e = map(map(x)["env"]); e["CI_CHECKS_GROUP"] = "harness" if e.key?("CI_CHECKS_GROUP") }
    err(hp + "its steps are not those of invariants_macos with CI_CHECKS_GROUP harness") unless hj["steps"] == want
  end
end
sj = map(jobs["harness_select"])
sp = mac + ": harness_select: "
err(sp + "it does not run on ubuntu-latest (it builds nothing, record 0008)") unless sj["runs-on"] == "ubuntu-latest"
err(sp + "its output run is not the select step\x27s") unless map(sj["outputs"])["run"] == "${{ steps.select.outputs.run }}"
ss = (sj["steps"].is_a?(Array) ? sj["steps"] : []).select { |x| map(x)["id"] == "select" }
err(sp + "not one step select whose run is sh .github/scripts/harness-select.sh") unless ss.length == 1 && ss[0]["run"].to_s.strip == "sh .github/scripts/harness-select.sh"
# the full suite once per landed change (TASK355)
MIF = "${{ !cancelled() && needs.same_tree.outputs.run != \x27false\x27 }}"
{ "build_macos_aarch64" => ["same_tree", MIF.sub(" }}", " && needs.same_tree.outputs.text != \x27true\x27 }}"), "run=false and text=true"],
  "invariants_macos" => [["same_tree", "gated"], MIF, "run=false"] }.each do |n, (need, cond, by)|
  j = map(jobs[n])
  err(mac + ": " + n + ": it does not need " + need.inspect) unless j["needs"] == need
  err(mac + ": " + n + ": the if: is not the one of tests/check-ci-map.sh (only " + by + " of same_tree skip it)") unless j["if"] == cond
end
bj = map(jobs["build_macos_aarch64"])
err(mac + ": build_macos_aarch64: it is not named \"build_macos_aarch64 (macos)\", the context the ruleset requires, or has a strategy (a skipped matrix job reports under another name)") unless bj["name"] == "build_macos_aarch64 (macos)" && !bj.key?("strategy")
macs = jobs.select { |_, j| !map(j)["runs-on"].to_s.start_with?("ubuntu-") }.keys
err(mac + ": a job runs on macOS with no if: held here: " + macs.join(", ")) unless macs.sort == %w[build_macos_aarch64 codeql invariants_macos invariants_macos_harness]
err(mac + ": codeql: it runs on something else than the schedule") unless map(jobs["codeql"])["if"] == "github.event_name == \x27schedule\x27"
# the runner of codeql: the row names it, and nothing else does (TASK356)
cq = map(map(map(jobs["codeql"])["strategy"])["matrix"])
err(mac + ": codeql: its runs-on: is not ${{ matrix.runner }}") unless map(jobs["codeql"])["runs-on"] == "${{ matrix.runner }}"
err(mac + ": codeql: its matrix is not include: alone, with actions on ubuntu-latest and c-cpp on macos-latest") unless cq.keys == ["include"] && cq["include"].is_a?(Array) && cq["include"].map { |x| map(x).values_at("language", "runner") } == [%w[actions ubuntu-latest], %w[c-cpp macos-latest]]
# the image of a macOS job of the suite, by the event (TASK356) and the
# attempt, and its Xcode (PERF15)
RUNS = "${{ github.event_name != \x27schedule\x27 && (" + %w[2 4 6 8 0].map { |d| "endsWith(github.run_attempt, \x27" + d + "\x27)" }.join(" || ") + ") && \x27macos-15\x27 || \x27macos-latest\x27 }}"
XCODE = { "name" => "Xcode", "run" => "sh .github/scripts/macos-xcode.sh" }
# a leg that has nothing to run for a change of texts only is on Linux, where
# the two steps that need Xcode are left out (PERF16)
IDLE = RUNS.sub("${{ ", "${{ needs.same_tree.outputs.text == \x27true\x27 && matrix.group != \x27fast\x27 && \x27ubuntu-latest\x27 || ")
ONMAC = "runner.os == \x27macOS\x27"
# (the steps of the harness job are those of invariants_macos, above)
{ "build_macos_aarch64" => {}, "codeql" => { "Build" => "matrix.build-mode == \x27manual\x27" },
  "invariants_macos" => { "Xcode" => ONMAC, "Toolchain" => ONMAC } }.each do |n, want|
  js = map(jobs[n])["steps"].to_a.map { |x| map(x) }
  err(mac + ": " + n + ": its steps with an if: are not " + want.inspect) unless js.select { |x| x.key?("if") }.map { |x| [x["name"], x["if"]] } == want.to_a
  err(mac + ": " + n + ": a step has a continue-on-error:") if js.any? { |x| x.key?("continue-on-error") }
end
(macs - %w[codeql]).each do |n|
  j = map(jobs[n])
  js = j["steps"].is_a?(Array) ? j["steps"] : []
  err(mac + ": " + n + ": its runs-on: is not the one of tests/check-ci-map.sh (macos-latest on an odd attempt and for the schedule, macos-15 on an even one, ubuntu-latest for a leg with nothing to run)") unless j["runs-on"] == (n == "invariants_macos" ? IDLE : RUNS)
  err(mac + ": " + n + ": its first two steps are not the checkout and the step " + XCODE.inspect) unless map(js[0])["uses"].to_s.start_with?("actions/checkout@") && js[1] == (n == "build_macos_aarch64" ? XCODE : XCODE.merge("if" => ONMAC))
end
LOOK = "if git show HEAD^1:.github/scripts/ci-same-tree.sh > \"$RUNNER_TEMP/look.sh\" &&\n  bash \"$RUNNER_TEMP/look.sh\" \"$GITHUB_SHA\" --workflow macos.yml --job full_suite_passed --branch \"${GITHUB_BASE_REF:-main}\" ${PULL:+--pull \"$PULL\"}; then\n  echo run=false >> \"$GITHUB_OUTPUT\"\nfi"
{ "same_tree" => ["github.event_name != \x27schedule\x27", %w[run relies_on text], "look", LOOK, "github.run_attempt == 1", %w[contents actions pull-requests]],
  "gated" => ["${{ !cancelled() && github.event_name == \x27pull_request\x27 && needs.same_tree.outputs.run != \x27false\x27 && needs.same_tree.outputs.text != \x27true\x27 }}", %w[head_tree], "wait", "sh .github/scripts/wait-gated.sh", nil, %w[contents]] }.each do |n, (cond, outs, id, run, sif, perm)|
  j = map(jobs[n])
  jp = mac + ": " + n + ": "
  err(jp + "its if: is not " + cond) unless j["if"] == cond
  err(jp + "its outputs are not " + outs.join(", ") + " of the step " + id) unless j["outputs"] == outs.to_h { |o| [o, "${{ steps." + id + ".outputs." + o + " }}"] }
  err(jp + "its permissions are not " + perm.join(", ") + ", each read") unless j["permissions"] == perm.to_h { |x| [x, "read"] }
  js = (j["steps"].is_a?(Array) ? j["steps"] : []).select { |x| map(x)["id"] == id }
  err(jp + "not one step " + id + " whose run is: " + run) unless js.length == 1 && js[0]["run"].to_s.strip == run
  err(jp + "the if: of the step " + id + " is not " + sif.inspect) unless js.length == 1 && js[0]["if"] == sif
end
err(mac + ": same_tree: PULL is not the number of the pull request") unless (map(jobs["same_tree"])["steps"] || []).any? { |x| map(map(x)["env"])["PULL"] == "${{ github.event.pull_request.number }}" }
gj = map(jobs["gated"])
err(mac + ": gated: it does not need same_tree") unless gj["needs"] == ["same_tree"]
gw = (gj["steps"].is_a?(Array) ? gj["steps"] : []).map { |x| map(map(x)["env"])["GATE_WAIT_MINUTES"] }.compact
# a lane whose queue pushes no gated ref loses this much on every push
WAIT_MAX = 60
err(mac + ": gated: GATE_WAIT_MINUTES is not a number of at most " + WAIT_MAX.to_s) unless gw.length == 1 && gw[0].is_a?(Integer) && gw[0] <= WAIT_MAX
err(mac + ": gated: GATE_WAIT_MINUTES is not under timeout-minutes") unless gw[0].to_i < gj["timeout-minutes"].to_i
pj = map(jobs["full_suite_passed"])
pp = mac + ": full_suite_passed: "
PIF = "${{ !cancelled() && github.event_name == \x27pull_request\x27 && (needs.same_tree.outputs.run == \x27false\x27 || (needs.gated.outputs.head_tree == \x27true\x27 && needs.build_macos_aarch64.result == \x27success\x27 && needs.invariants_macos.result == \x27success\x27 && (needs.invariants_macos_harness.result == \x27success\x27 || (needs.invariants_macos_harness.result == \x27skipped\x27 && needs.harness_select.result == \x27success\x27 && needs.harness_select.outputs.run == \x27false\x27)))) }}"
err(pp + "it has a name of its own (ci-same-tree.sh looks for the job id)") if pj.key?("name")
err(pp + "it does not need every macOS job, same_tree, gated and harness_select") unless pj["needs"] == %w[same_tree gated harness_select build_macos_aarch64 invariants_macos invariants_macos_harness]
err(pp + "the if: is not the one of tests/check-ci-map.sh (same_tree found a run, or every macOS job passed on the head\x27s own tree)") unless pj["if"] == PIF
RAN = "The suite ran in run ${{ needs.same_tree.outputs.relies_on || github.run_id }}"
err(pp + "its one step is not named " + RAN + " (ci-same-tree.sh reads it)") unless pj["steps"].is_a?(Array) && pj["steps"].map { |x| map(x)["name"] } == [RAN]
conc(load(ARGV[2]), ARGV[2])
rs = ARGV[5]
begin
  rj = JSON.parse(File.read(rs))
rescue StandardError => e
  err(rs + ": cannot be read as JSON (" + e.class.to_s + ")")
  rj = {}
end
rules = map(rj)["rules"].is_a?(Array) ? rj["rules"] : []
rsc = rules.select { |x| map(x)["type"] == "required_status_checks" }
if rsc.length != 1
  err(rs + ": not one required_status_checks rule")
else
  sv = map(rsc[0]["parameters"])["strict_required_status_checks_policy"]
  err(rs + ": strict_required_status_checks_policy is not " + STRICT.to_s + ", the stated policy of tests/check-ci-map.sh") unless sv == STRICT
end
exit($bad ? 1 : 0)
'

# static_ok <root> [<clean>]: (a), (b), (f) and (g) on the tree <root>. The
# rules read two halves of it: the lists (everything but .github/) and the
# flows (.github/); but mut_static asks whether macos.yml is there, and static_flows
# refuses a tree without it. With <clean>, the copy of this tree that a mutant was made
# from, a half that is the clean one's byte for byte is not read again when
# the clean one passed it (PERF8): the same bytes give the same answer
static_ok() {
	local r=$1 sf=0
	if [ ! -f "$r/$MAP" ]; then
		echo "$MAP is missing: no check is in a group"
		return 1
	fi
	half_passed lists "$r" "${2-}" || static_lists "$r" || sf=1
	half_passed flows "$r" "${2-}" || static_flows "$r" || sf=1
	return $sf
}

# half_same <lists|flows> <root> <clean>: that half of <root> is the one of
# <clean>: the same names, the same bytes
half_same() {
	case $1 in
		lists) diff -r -q -x .github "$3" "$2" > /dev/null 2>&1 ;;
		flows) diff -r -q "$3/.github" "$2/.github" > /dev/null 2>&1 ;;
		*) return 1 ;;
	esac
}

# half_passed <lists|flows> <root> <clean>: half_same, and <clean> passes it,
# which is found out once (its file is beside <clean>). No <clean>: false
half_passed() {
	[ -n "$3" ] && half_same "$1" "$2" "$3" || return 1
	[ -f "$3.$1" ] || { "static_$1" "$3" > /dev/null 2>&1; echo $? > "$3.$1"; }
	[ "$(cat "$3.$1")" = 0 ]
}

# status_static <this check>: every case line, and every call of a function of
# cases, hands its status on (|| cf=1 or the like, or the function ends there).
# A mutant judged with STOP does not see one that does not (PERF8)
status_static() {
	awk 'BEGIN { c = "((^|[;({]|then|else|do)[ \t]*(expect|member|base_run|gt_left|gt_all|gt_clean|[a-z0-9]+_cases) |\\{ +say )" }
	bad != "" { if ($0 !~ /^}/) { print bad; e = 1 }; bad = "" }
	l == "" && ($0 !~ c || /^[ \t]*#/) { next }
	{ l = l $0 }
	gsub(/"/, "&", l) % 2 { next }
	{ t = l; if (gsub(c, "", t) > gsub(/(\|\||;) *[a-z]+=1/, "", l)) bad = "tests/check-ci-map.sh line " NR " drops the status of a case: " $0; l = "" }
	END { exit e || l != "" }' "$1"
}

static_lists() {
	local r=$1 m=$1/$MAP n g c
	local sf=0
	names "$r/tests/ci-checks.txt" ci > "$tmp/s.ci"
	names "$r/tests/ci-local-only.txt" local > "$tmp/s.lo"
	mapped "$m" > "$tmp/s.map"
	# the order of the two lists (TASK326)
	n=$(sed 's/#.*//' "$r/tests/ci-checks.txt" | awk 'NF { print $1 }' | LC_ALL=C sort -c 2>&1) ||
		{ echo "tests/ci-checks.txt is not in LC_ALL=C order at ${n##*disorder: }"; sf=1; }
	n=$(sed 's/#.*//' "$m" | awk '$1 == "fast" || $1 == "fast2" { print $2 }' | LC_ALL=C sort -c 2>&1) ||
		{ echo "the fast and fast2 lines of $MAP are not in LC_ALL=C order at ${n##*disorder: }"; sf=1; }
	# the selector reads the map
	# shellcheck disable=SC2046 # the names have no blank
	if ! bash "$r/$SEL" "$m" ios - $(cat "$tmp/s.ci") > /dev/null 2> "$tmp/s.err"; then
		sed 's/^/the selector refuses the map: /' "$tmp/s.err"
		sf=1
	fi
	for c in "$r"/tests/check-*.sh; do
		n=${c##*/}
		if ! grep -qxF "$n" "$tmp/s.lo" && ! awk -v n="$n" '$2 == n { f = 1 } END { exit !f }' "$tmp/s.map"; then
			echo "tests/$n is in no group: no fast, fast2, harness or ios line of $MAP, and not in tests/ci-local-only.txt"
			sf=1
		fi
	done
	while read -r g n; do
		[ -f "$r/tests/$n" ] || { echo "$MAP names $n, which is not a check (no tests/$n)"; sf=1; }
		grep -qxF "$n" "$tmp/s.ci" || { echo "$MAP names $n, which is not in tests/ci-checks.txt"; sf=1; }
		! grep -qxF "$n" "$tmp/s.lo" || { echo "$MAP names $n, which is in tests/ci-local-only.txt"; sf=1; }
	done < "$tmp/s.map"
	awk '{ print $2 }' "$tmp/s.map" | sort | uniq -d | while read -r n; do
		echo "$MAP puts $n in more than one group"
	done | grep . && sf=1
	while read -r n; do
		awk -v n="$n" '$2 == n { f = 1 } END { exit !f }' "$tmp/s.map" || { echo "$n of tests/ci-checks.txt is not in $MAP"; sf=1; }
	done < "$tmp/s.ci"
	for n in $REQ_HARNESS; do
		grep -qxF "harness $n" "$tmp/s.map" || { echo "$n is not in the harness group of $MAP"; sf=1; }
	done
	# FIX307: check-pre-push-hook leaves its cases to check-identity-env in
	# the gate, which hands them off only when identity-env is scheduled; a
	# harness line would let the selection leave it out of a gate
	! awk '$1 == "harness" && $2 == "check-identity-env.sh" { f = 1 } END { exit !f }' "$tmp/s.map" ||
		{ echo "check-identity-env.sh is in the harness group of $MAP: the gate's selection could leave it out, and check-pre-push-hook leaves its cases to it"; sf=1; }
	if [ "$(awk '$1 == "ios" { print $2 }' "$tmp/s.map")" != check-ios.sh ]; then
		echo "the ios group of $MAP is not check-ios.sh alone"
		sf=1
	fi
	status_static "$r/tests/check-ci-map.sh" || sf=1
	mut_static "$r" || sf=1
	fix316_static "$r" || sf=1
	perf5_static "$r" || sf=1
	return $sf
}

# (b) and (g)
static_flows() {
	local r=$1 g st sf=0
	if ! command -v ruby > /dev/null 2>&1; then
		echo "no ruby on PATH (its yaml reads the workflows); nothing was checked"
		sf=1
	else
		st=0
		ruby --disable-gems -e "$wf_prog" -- "$GROUP" "$r/.github/workflows/macos.yml" "$r/.github/workflows/cppcheck.yml" "$POL_CANCEL" "$POL_STRICT" "$r/.github/rulesets/main-protect.json" || st=$?
		[ "$st" -eq 0 ] || sf=1
	fi
	for g in fast fast2 harness ios; do
		grep -qF "\"context\": \"invariants_macos ($g)\"" "$r/.github/rulesets/main-protect.json" ||
			{ echo ".github/rulesets/main-protect.json does not require invariants_macos ($g)"; sf=1; }
	done
	! grep -qF '"context": "invariants_macos"' "$r/.github/rulesets/main-protect.json" ||
		{ echo ".github/rulesets/main-protect.json requires invariants_macos, a job name the matrix no longer has"; sf=1; }
	return $sf
}

if [ ! -f "$SEL" ]; then
	bad "$SEL is missing"
fi
if ! static_ok "$root" > "$tmp/static.out" 2>&1; then
	sed "s/^/$me: /" "$tmp/static.out"
	fail=1
fi
if [ ! -f "$MAP" ] || [ ! -f "$SEL" ]; then
	exit 1
fi

# ---- (c) the selector on lists of paths ------------------------------------
CI_NAMES=$(names tests/ci-checks.txt ci | tr '\n' ' ')
# the harness checks of the list, in its order
mapped "$MAP" > "$tmp/root.map"
HALL=$(for n in $CI_NAMES; do grep -qxF "harness $n" "$tmp/root.map" && printf '%s ' "$n"; done)
HALL=${HALL% }
[ -n "$HALL" ] || bad "the map has no harness check"

# paths <file> <path>...: writes the paths, each ended by a NUL
paths() {
	local f=$1
	shift
	: > "$f"
	[ $# -eq 0 ] || printf '%s\0' "$@" > "$f"
}

# sel <selector> <map> <group> <changed>: the selector's output on one line
sel() {
	local o
	# shellcheck disable=SC2086 # the names have no blank
	o=$(bash "$1" "$2" "$3" "$4" $CI_NAMES 2> /dev/null) || { printf 'STATUS%s' "$?"; return; }
	printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//'
}

# MALL: the checks of MUT_CHECKS, in the order of tests/ci-checks.txt
MALL=
for n in $CI_NAMES; do
	case " $MUT_CHECKS $FAST_MUT_CHECKS " in *" $n "*) MALL="$MALL${MALL:+ }$n" ;; esac
done

# minus <list> <words>: the words of <list> that are not in <words>, in order
minus() {
	local n o=""
	for n in $1; do
		case " $2 " in *" $n "*) ;; *) o="$o $n" ;; esac
	done
	printf '%s' "${o# }"
}

# say <line>: a failed case's line. With STOP set (refused, below), the subshell
# of a mutant ends at the first line that holds that text, with status 1: the
# rest of its cases could not take the line back (PERF8). That the case's own
# status reaches the end is not seen then: status_static and whole: hold that
STOP=
say() {
	printf '%s\n' "$1"
	[ -z "$STOP" ] || case $1 in *"$STOP"*) exit 1 ;; esac
}

# member <label> <list> <want> <name>...: each <name> is in <list> (<want>
# in) or not (<want> out)
member() {
	local lb=$1 li=$2 w=$3 n lf=0
	shift 3
	for n; do
		case " $li " in
			*" $n "*) [ "$w" = in ] || { say "case $lb: [$li] holds $n"; lf=1; } ;;
			*) [ "$w" = out ] || { say "case $lb: [$li] lacks $n"; lf=1; } ;;
		esac
	done
	return $lf
}

# expect <label> <want> <got>
expect() {
	if [ "$3" != "$2" ]; then
		say "case $1: want [$2], got [$3]"
		return 1
	fi
	return 0
}

# sel_cases <selector> <map>: every case of (c); prints the failures
sel_cases() {
	local s=$1 m=$2 cf=0 l=$tmp/l
	# a map that names the fixed paths as product: the selector's own list
	# must win over it
	cp "$m" "$tmp/m.product"
	printf '%s\n' 'product .github/*' 'product tests/*' 'product scripts/*' >> "$tmp/m.product"
	paths "$l" README.md
	expect top-md "" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" README.md CLAUDE.md docs/runbook/INDEX.md
	expect docs "" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" docs/runbook/INDEX.md doc/040_cvarlist.md
	expect cvar-docs "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" src/client/refresh/metal/metal_rt.m src/client/refresh/metal/header/local.h
	expect metal "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" src/client/refresh/metal/metal_rt.m zz-unmapped/new.txt
	expect unmapped "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" .gitattributes
	expect unmapped-top "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	local p n
	for p in .github/workflows/macos.yml tests/ci-map.txt tests/ci-checks.txt tests/ci-local-only.txt scripts/ci-checks.sh scripts/ci-select.sh; do
		paths "$l" README.md "$p"
		expect "fixed:$p" "$HALL" "$(sel "$s" "$tmp/m.product" harness "$l")" || cf=1
	done
	paths "$l" .GitHub/workflows/x.yml
	expect fixed-case "$HALL" "$(sel "$s" "$tmp/m.product" harness "$l")" || cf=1
	for p in scripts/test.sh scripts/bench/core/common.sh scripts/gate-checks.sh; do
		paths "$l" "$p"
		expect "harness-script:$p" "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	done
	# PERF5: a self-test's own file runs that self-test and
	# check-require-guards, which reads every tests/check-*.sh, and no other
	for n in $REQ_HARNESS; do
		paths "$l" "tests/$n"
		p=$(minus "$HALL" "$(minus "$HALL" "$n check-require-guards.sh")")
		expect "self:$n" "$p" "$(sel "$s" "$m" harness "$l")" || cf=1
	done
	# one path each: a blank, a newline, a leading -, glob characters
	paths "$l" 'README.md' 'src/a b.c' "src/x
.github/y" 'src/-n' 'src/*' 'src/[a]?.c'
	expect odd-names "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" '*'
	expect star "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" '-'
	expect dash "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	# letter case: scripts/PINS.sh is checked out over scripts/pins.sh
	paths "$l" scripts/PINS.sh
	case " $(sel "$s" "$m" harness "$l") " in
		*" check-metalfx-report.sh "*) ;;
		*) echo "case fold: scripts/PINS.sh does not run check-metalfx-report.sh"; cf=1 ;;
	esac
	paths "$l"
	expect empty "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	printf 'README.md\0CLAUDE.md' > "$l"
	expect unterminated "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	expect every "$HALL" "$(sel "$s" "$m" harness -)" || cf=1
	expect nofile STATUS2 "$(sel "$s" "$m" harness "$tmp/none")" || cf=1
	expect ios check-ios.sh "$(sel "$s" "$m" ios -)" || cf=1
	# fast2: the checks its lines name; fast: every candidate in no other
	# group, a name the map does not have included
	expect fast2 "$(for n in $CI_NAMES; do grep -qxF "fast2 $n" "$tmp/root.map" && printf '%s ' "$n"; done | sed 's/ $//')" "$(sel "$s" "$m" fast2 -)" || cf=1
	local want=""
	for n in $CI_NAMES check-zz-new.sh; do
		grep -qxE "(harness|fast2|ios) $n" "$tmp/root.map" || want="$want $n"
	done
	# shellcheck disable=SC2086
	expect fast "${want# }" "$(bash "$s" "$m" fast - $CI_NAMES check-zz-new.sh 2> /dev/null | tr '\n' ' ' | sed 's/ $//')" || cf=1
	# a map that would match every path, or that names a check twice
	cp "$m" "$tmp/m.bad"
	echo 'product *' >> "$tmp/m.bad"
	expect map-star STATUS2 "$(sel "$s" "$tmp/m.bad" harness -)" || cf=1
	cp "$m" "$tmp/m.bad"
	echo 'fast check-ios.sh' >> "$tmp/m.bad"
	expect map-twice STATUS2 "$(sel "$s" "$tmp/m.bad" ios -)" || cf=1
	write_cases "$s" "$m" || cf=1
	mut_cases "$s" "$m" || cf=1
	return $cf
}

# write_cases <selector> <map>: FIX320, an answer that cannot be written. No
# /dev/full on macOS: a file size limit (SIGXFSZ ignored) makes the write
# fail, at once (0) or, for the longer fast answer, after 1 KiB of it
write_cases() {
	local s=$1 m=$2 cf=0 o want="2 [ci-select: cannot write the answer]"
	# shellcheck disable=SC2086 # the names have no blank
	{
		o=$(bash "$s" "$m" harness - $CI_NAMES 2>&1 >&-; echo " $?")
		expect write-closed "$want" "${o##* } [${o%
*}]" || cf=1
		paths "$tmp/l" src/a.c
		o=$(bash "$s" "$m" mutants "$tmp/l" $CI_NAMES 2>&1 >&-; echo " $?")
		expect write-closed:mutants "$want" "${o##* } [${o%
*}]" || cf=1
		o=$( (trap '' XFSZ; ulimit -f 0; exec bash "$s" "$m" harness - $CI_NAMES) 2>&1 > "$tmp/w.out"; echo " $?")
		expect write-none "$want" "${o##* } [${o%
*}]" || cf=1
		o=$( (trap '' XFSZ; ulimit -f 1; exec bash "$s" "$m" fast - $CI_NAMES) 2>&1 > "$tmp/w.out"; echo " $?")
		expect write-cut "$want" "${o##* } [${o%
*}]" || cf=1
		[ -s "$tmp/w.out" ] || { echo "case write-cut: no part of the answer was written, so the case does not show a failure at the end"; cf=1; }
		# the answer goes to a pipe: only a temporary file would fail here
		expect no-temp-file "$HALL" "$( (trap '' XFSZ; ulimit -f 0; exec bash "$s" "$m" harness - $CI_NAMES) 2> /dev/null | tr '\n' ' ' | sed 's/ $//')" || cf=1
	}
	return $cf
}

# kind_cases <selector> <map>: the lines of an unknown kind
kind_cases() {
	local s=$1 m=$2 cf=0 n p
	# (PERF5) a kind in another letter case, or one there is not, is refused in
	# every group, so the caller runs every check
	for n in 'Fast check-zz-new.sh' 'Mutants check-bench.sh zz-only/*' 'ALL zz-only/*' 'nightly check-zz-new.sh'; do
		cp "$m" "$tmp/m.kind"
		echo "$n" >> "$tmp/m.kind"
		for p in fast harness mutants; do
			expect "map-kind:${n%% *}:$p" STATUS2 "$(sel "$s" "$tmp/m.kind" "$p" -)" || cf=1
		done
	done
	return $cf
}

# mut_cases <selector> <map>: (f)'s cases of the selector
mut_cases() {
	local s=$1 m=$2 cf=0 l=$tmp/l p n
	# a change under src/ alone: every mutant left out
	paths "$l" src/game/g_main.c
	expect mut-src "$MALL" "$(sel "$s" "$m" mutants "$l")" || cf=1
	# a harness check with no "mutants" line is never named: its mutants always run
	grep -v '^mutants check-bench-entry.sh ' "$m" > "$tmp/m.nomut"
	expect mut-none "$(minus "$MALL" check-bench-entry.sh)" "$(sel "$s" "$tmp/m.nomut" mutants "$l")" || cf=1
	# every doubt: none left out
	expect mut-every "" "$(sel "$s" "$m" mutants -)" || cf=1
	# (TASK310) the renderer's sources turn on check-ref-metal's mutants alone
	paths "$l" src/client/refresh/metal/metal_rt.m
	expect mut-metal "$(minus "$MALL" check-ref-metal.sh)" "$(sel "$s" "$m" mutants "$l")" || cf=1
	paths "$l" src/a.c zz-unmapped/new.txt
	expect mut-unmapped "" "$(sel "$s" "$m" mutants "$l")" || cf=1
	paths "$l"
	expect mut-empty "" "$(sel "$s" "$m" mutants "$l")" || cf=1
	printf 'src/a.c\0src/b.c' > "$l"
	expect mut-unterminated "" "$(sel "$s" "$m" mutants "$l")" || cf=1
	for p in .github/workflows/macos.yml tests/ci-map.txt scripts/ci-select.sh; do
		paths "$l" src/a.c "$p"
		expect "mut-fixed:$p" "" "$(sel "$s" "$m" mutants "$l")" || cf=1
	done
	# rubric item 5: every harness check and every mutant
	for p in scripts/gate-checks.sh scripts/lib/gate-env.sh scripts/lib/supervise.c scripts/lib/supervise_group.h scripts/lib/supervise.sh scripts/bench/core/lock.sh; do
		paths "$l" src/a.c "$p"
		expect "full:$p" "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
		expect "full-mutants:$p" "" "$(sel "$s" "$m" mutants "$l")" || cf=1
	done
	# a check's own file turns its mutants on; an "all" path turns on only
	# the mutants a "mutants" glob matches
	for n in $MUT_CHECKS $FAST_MUT_CHECKS; do
		paths "$l" "tests/$n"
		member "own:$n" "$(sel "$s" "$m" mutants "$l")" out "$n" || cf=1
	done
	paths "$l" scripts/bench/zz-new.md
	member all-not-full "$(sel "$s" "$m" mutants "$l")" in check-bench.sh check-bounded-run.sh check-require-guards.sh || cf=1
	# a file the mutants change
	paths "$l" scripts/bench/core/common.sh
	member bench-core "$(sel "$s" "$m" mutants "$l")" out check-bench.sh check-bounded-run.sh check-metalfx-report.sh || cf=1
	member bench-core:rg "$(sel "$s" "$m" mutants "$l")" in check-require-guards.sh || cf=1
	# FIX316: a grant change runs check-grant's mutants and the checks whose
	# trees copy and run the grant, with their mutants
	paths "$l" scripts/lib/grant.c
	member grant "$(sel "$s" "$m" harness "$l")" in check-metalfx-report.sh check-bench.sh check-bench-entry.sh check-bounded-run.sh || cf=1
	member grant:mutants "$(sel "$s" "$m" mutants "$l")" out check-grant.sh check-metalfx-report.sh check-bench.sh check-bench-entry.sh check-bounded-run.sh || cf=1
	paths "$l" scripts/metalfx-report/ssim.c
	expect ssim "$(minus "$MALL" check-metalfx-report.sh)" "$(sel "$s" "$m" mutants "$l")" || cf=1
	paths "$l" tests/check-ref-metal.sh
	expect require-case "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	expect require-case:mutants "$(minus "$MALL" "check-require-guards.sh check-ref-metal.sh check-ci-map.sh")" "$(sel "$s" "$m" mutants "$l")" || cf=1
	# check-gate-parallel: not on another check's file, and on tests/lib/
	paths "$l" tests/check-doc-links.sh
	expect other-check "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" tests/lib/proc.sh
	member tests-lib "$(sel "$s" "$m" harness "$l")" in check-gate-parallel.sh check-bounded-run.sh || cf=1
	# a path only a "mutants" line names runs that check, with its mutants
	cp "$m" "$tmp/m.mut"
	echo 'mutants check-bench.sh zz-only/*' >> "$tmp/m.mut"
	paths "$l" zz-only/x
	expect mut-runs "check-bench.sh" "$(sel "$s" "$tmp/m.mut" harness "$l")" || cf=1
	member mut-runs:mutants "$(sel "$s" "$tmp/m.mut" mutants "$l")" out check-bench.sh || cf=1
	kind_cases "$s" "$m" || cf=1
	# a "mutants" line for a check that is in no group, or short
	cp "$m" "$tmp/m.bad"
	echo 'mutants check-no-such.sh tests/x' >> "$tmp/m.bad"
	expect map-mutants-fast STATUS2 "$(sel "$s" "$tmp/m.bad" mutants -)" || cf=1
	cp "$m" "$tmp/m.bad"
	echo 'mutants check-bench.sh' >> "$tmp/m.bad"
	expect map-mutants-short STATUS2 "$(sel "$s" "$tmp/m.bad" harness -)" || cf=1
	return $cf
}

if ! sel_cases "$SEL" "$MAP" > "$tmp/sel.out" 2>&1; then
	sed "s/^/$me: selector: /" "$tmp/sel.out"
	fail=1
fi

# ---- (d) scripts/ci-checks.sh --select in a scratch repository -------------
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_CEILING_DIRECTORIES
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TEMPLATE_DIR=$tmp/tpl
export HOME=$tmp/home XDG_CONFIG_HOME=$tmp/home/.config
mkdir -p "$HOME" "$GIT_TEMPLATE_DIR"
# The scheduler runs each check under the process supervisor beside it
# (scripts/lib/, TASK221): built once here, with the cc on PATH, into a tool
# cache of this check's own, which every scratch repository's run shares.
SUPERVISE_CACHE=$tmp/svcache
export SUPERVISE_CACHE
(. scripts/lib/supervise.sh && sv_path > /dev/null) || bad "cannot build the process supervisor"

# base_run <selector> <want harness> <want mutants> <label> [<path>...]: the
# selector in $tmp/base on those paths, against the commit $BB; nothing when
# $BONLY names another case
base_run() {
	[ -z "$BONLY" ] || [ "$BONLY" = "$4" ] || return 0
	local s=$1 wh=$2 wm=$3 lb=$4 c=0 o n
	# shellcheck disable=SC2206 # the names have no blank
	local names=($CI_NAMES check-zz-new.sh) opt=(--base "$BB")
	shift 4
	[ -n "$BB" ] || opt=()
	paths "$tmp/l" "$@"
	for n in harness mutants; do
		o=$(cd "$tmp/base" && bash "$s" tests/ci-map.txt $n "$tmp/l" ${opt[@]+"${opt[@]}"} "${names[@]}" 2> /dev/null) || o="STATUS$?"
		o=$(printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//')
		if [ $n = harness ]; then expect "$lb" "$wh" "$o" || c=1; else expect "$lb:mutants" "$wm" "$o" || c=1; fi
	done
	return $c
}

# base_cases <selector> [<case>]: PERF5's cases of --base, or the one named
base_cases() {
	BONLY=${2-}
	local s=$root/$SEL d=$tmp/base cf=0 rg=check-require-guards.sh new=check-zz-new.sh k hall mall l="tests/ci-map.txt tests/ci-checks.txt"
	case $1 in /*) s=$1 ;; esac
	# one line of each list, to remove, to edit and to move
	local ml='harness check-bench.sh scripts/lib/grant*' cl=check-doc-links.sh
	rm -rf "${d:?}"
	mkdir -p "$d/tests"
	cp tests/ci-checks.txt "$MAP" "$d/tests/"
	g "$d" init -q -b main && g "$d" config maintenance.auto false && g "$d" add -A && g "$d" commit -q -m base || { echo "cannot make the repository"; return 1; }
	BB=$(g "$d" rev-parse HEAD)
	# again <map line>...: the two lists of the base, the new check's name in
	# one and the lines at the end of the other
	again() {
		cp tests/ci-checks.txt "$MAP" "$d/tests/"
		echo "$new" >> "$d/tests/ci-checks.txt"
		printf '%s\n' "$@" >> "$d/tests/ci-map.txt"
	}
	ci() { g "$d" commit -q -a --allow-empty -m lane; }
	mall=$(minus "$MALL" check-ci-map.sh)
	# a fast check added, its file beside the lists (check-require-guards'
	# accounting reads every tests/check-*.sh, so its mutants run, TASK271)
	again "fast $new" && ci
	# shellcheck disable=SC2086 # the two paths of $l
	base_run "$s" "$rg" "$(minus "$mall" "$rg")" base-add-fast $l "tests/$new" || cf=1
	again "fast2 $new" && ci
	# shellcheck disable=SC2086
	base_run "$s" "$rg" "$(minus "$mall" "$rg")" base-add-fast2 $l "tests/$new" || cf=1
	# a harness check with mutants added, in the middle of the lists too, and
	# a new line for a check the map has: both run, with their mutants
	again "harness $new zz-new/*" "mutants $new tests/$new" '# a comment' '' 'mutants check-bench.sh scripts/bench/zz*'
	awk '{ print } NR == 40 { print "# in the middle" }' "$d/tests/ci-map.txt" > "$d/m" && mv "$d/m" "$d/tests/ci-map.txt" && ci
	base_run "$s" "check-bench.sh $rg $new" "$(minus "$mall" "check-bench.sh $rg")" base-add-harness $l "tests/$new" || cf=1
	# a doubt: every harness check (the new one is in the lane's group) and
	# every mutant
	hall="$HALL $new"
	base_run "$s" "$hall" "" base-added-glob $l zz-new/x || cf=1
	base_run "$s" "$hall" "" base-selector $l scripts/ci-select.sh || cf=1
	base_run "$s" "$hall" "" base-local-only $l tests/ci-local-only.txt || cf=1
	base_run "$s" "$hall" "" base-spelling $l tests/CI-MAP.txt || cf=1
	echo '# not committed' >> "$d/tests/ci-map.txt"
	base_run "$s" "$hall" "" base-not-head $l || cf=1
	g "$d" checkout -q -- tests
	(BB=""; base_run "$s" "$hall" "" base-none $l) || cf=1
	(BB=0123456789012345678901234567890123456789; base_run "$s" "$hall" "" base-unknown $l) || cf=1
	for k in 'product zz-new/*' 'all zz-new/*' 'full zz-new/*'; do
		again "fast $new" "$k" && ci
		base_run "$s" "$HALL" "" "base-add-${k%% *}" $l || cf=1
	done
	for k in remove edit move; do
		again "fast $new"
		awk -v o="$ml" -v k="$k" '$0 == o { if (k == "edit") print o " # y"; next } { print } END { if (k == "move") print o }' "$d/tests/ci-map.txt" > "$d/m" &&
			mv "$d/m" "$d/tests/ci-map.txt" && ci
		base_run "$s" "$HALL" "" "base-$k-map" $l || cf=1
		again "fast $new"
		awk -v o="$cl" -v k="$k" '$0 == o { if (k == "edit") print o " # y"; next } { print } END { if (k == "move") print o }' "$d/tests/ci-checks.txt" > "$d/m" &&
			mv "$d/m" "$d/tests/ci-checks.txt" && ci
		base_run "$s" "$HALL" "" "base-$k-checks" $l || cf=1
	done
	return $cf
}

# repo <dir> <ci-checks.sh> <ci-select.sh>: a scratch repository whose HEAD
# is a merge commit: main adds .github/x after the base, the branch pr adds
# a file under src/client/refresh/metal/ and one with odd characters under
# src/, and main merges pr with --no-ff
repo() {
	local d=$1 n
	mkdir -p "$d/scripts" "$d/tests" "$d/src"
	cp "$2" "$d/scripts/ci-checks.sh"
	cp "$3" "$d/scripts/ci-select.sh"
	cp scripts/gate-checks.sh "$d/scripts/"
	mkdir -p "$d/scripts/bench/core" "$d/scripts/lib"
	cp scripts/bench/core/common.sh "$d/scripts/bench/core/"
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$d/scripts/lib/"
	cp scripts/text-select.sh "$d/scripts/"
	cp tests/ci-checks.txt tests/ci-local-only.txt "$MAP" "$d/tests/"
	for n in $CI_NAMES; do
		case $n in
			# two stubs say what their switch is (TASK257)
			check-require-guards.sh | check-bench.sh)
				printf '#!/bin/sh\necho "%s=${%s-unset}"\nexit 0\n' "$(mvar "$n")" "$(mvar "$n")" > "$d/tests/$n"
				;;
			*) printf '#!/bin/sh\nexit 0\n' > "$d/tests/$n" ;;
		esac
		chmod +x "$d/tests/$n"
	done
	chmod +x "$d/scripts/ci-checks.sh"
	echo base > "$d/README.md"
	g "$d" init -q -b main && g "$d" config maintenance.auto false && g "$d" add -A && g "$d" commit -q -m base &&
		g "$d" checkout -q -b pr && mkdir -p "$d/src/client/refresh/metal" &&
		echo x > "$d/src/client/refresh/metal/x.m" &&
		echo y > "$d/src/-x y
.github" && g "$d" add -A && g "$d" commit -q -m pr &&
		g "$d" checkout -q main && mkdir "$d/.github" && echo m > "$d/.github/x" &&
		g "$d" add -A && g "$d" commit -q -m main && g "$d" merge -q --no-ff -m merge pr
}
g() {
	local d=$1
	shift
	git -C "$d" -c core.hooksPath=/dev/null -c commit.gpgsign=false -c user.name=ci-map \
		-c user.email=ci-map@example.invalid "$@"
}
# cs <dir> <event> <group>: ci-checks.sh --select there, on one line
cs() {
	local o
	o=$(cd "$1" && env GITHUB_EVENT_NAME="$2" CI_CHECKS_GROUP="$3" "${CS_SH:-sh}" scripts/ci-checks.sh --select 2> /dev/null) ||
		{ printf 'STATUS%s' "$?"; return; }
	printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//'
}

# hs1 <shell> <dir> <event>: .github/scripts/harness-select.sh there under one
# shell (PERF4), the values of its run= lines on one line
HSEL=$(pwd)/.github/scripts/harness-select.sh
hs1() {
	local o
	o=$(cd "$2" && env GITHUB_EVENT_NAME="$3" GITHUB_OUTPUT= "$1" "$HSEL" 2> /dev/null) ||
		{ printf 'STATUS%s' "$?"; return; }
	printf '%s\n' "$o" | sed -n 's/^run=//p' | tr '\n' ' ' | sed 's/ $//'
}
# The ubuntu runner runs the script under dash: every case runs under sh and,
# where there is one, dash. A case's value is the one shell's value when the
# shells agree and "sh=<v> dash=<v>" when they differ, so it fails the case.
HS_SHELLS=sh
command -v dash > /dev/null 2>&1 && HS_SHELLS="sh dash"
hs() {
	local a b
	a=$(hs1 sh "$1" "$2")
	case $HS_SHELLS in
	*dash*)
		b=$(hs1 dash "$1" "$2")
		[ "$a" = "$b" ] || a="sh=[$a] dash=[$b]"
		;;
	esac
	printf '%s' "$a"
}

# cm <dir> <event> <group> [<env>...]: ci-checks.sh --mutants there, on one
# line
cm() {
	local o d=$1 e=$2 gr=$3
	shift 3
	o=$(cd "$d" && env GITHUB_EVENT_NAME="$e" CI_CHECKS_GROUP="$gr" "$@" sh scripts/ci-checks.sh --mutants 2> /dev/null) ||
		{ printf 'STATUS%s' "$?"; return; }
	printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//'
}

# nh_map <map>: the map with every "harness" line a "fast" line of the same
# check, so that it names no harness check and stays a valid map (FIX337)
nh_map() {
	awk '$1 == "harness" { if (!s[$2]++) print "fast " $2; next } { print }' "$1" > "$1.nh" && mv "$1.nh" "$1"
}

# e2e_cases <ci-checks.sh> <ci-select.sh>: every case of (d)
e2e_cases() {
	local d=$tmp/e2e cf=0 all n
	rm -rf "${d:?}"
	repo "$d" "$1" "$2" > "$tmp/repo.out" 2>&1 || { cat "$tmp/repo.out"; echo "cannot make the scratch repository"; return 1; }
	all=$(printf '%s' "$CI_NAMES" | sed 's/ $//')
	expect pr-merge check-require-guards.sh "$(cs "$d" pull_request harness)" || cf=1
	expect push "$HALL" "$(cs "$d" push harness)" || cf=1
	expect schedule "$HALL" "$(cs "$d" schedule harness)" || cf=1
	expect ios check-ios.sh "$(cs "$d" pull_request ios)" || cf=1
	expect unset "$all" "$(cs "$d" pull_request "")" || cf=1
	expect bogus STATUS2 "$(cs "$d" pull_request bogus)" || cf=1
	g "$d" checkout -q pr
	expect pr-not-merge "$HALL" "$(cs "$d" pull_request harness)" || cf=1
	g "$d" checkout -q main
	# a selector that fails, prints a name it was not given, or prints none
	# for fast or fast2: every check of the list
	cp "$d/scripts/ci-select.sh" "$tmp/sel.keep"
	printf '#!/bin/bash\nexit 1\n' > "$d/scripts/ci-select.sh"
	expect sel-fails "$all" "$(cs "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\necho check-nope.sh\n' > "$d/scripts/ci-select.sh"
	expect sel-stranger "$all" "$(cs "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\nexit 0\n' > "$d/scripts/ci-select.sh"
	expect sel-none-fast "$all" "$(cs "$d" pull_request fast)" || cf=1
	expect sel-none-fast2 "$all" "$(cs "$d" pull_request fast2)" || cf=1
	cp "$tmp/sel.keep" "$d/scripts/ci-select.sh"
	# a change of texts only (PERF16), under each shell of the two runners
	local e s want
	names tests/ci-local-only.txt local > "$tmp/lo"
	want=$(bash scripts/text-select.sh --checks | grep -vxF -f "$tmp/lo" | tr '\n' ' ')
	for s in $HS_SHELLS; do
		for e in pull_request push; do
			expect text-fast "${want% }" "$(CS_SH=$s CI_CHECKS_TEXT=true cs "$d" $e fast)" || cf=1
			for n in fast2 ios harness; do
				expect text-idle "" "$(CS_SH=$s CI_CHECKS_TEXT=true cs "$d" $e $n)" || cf=1
			done
		done
		(cd "$d" && CI_CHECKS_TEXT=true CI_CHECKS_GROUP=ios "$s" scripts/ci-checks.sh > /dev/null 2>&1) || { echo "case text-idle-run: a leg with nothing to run fails under $s"; cf=1; }
	done
	expect text-not "$(cs "$d" push fast)" "$(CI_CHECKS_TEXT=false cs "$d" push fast)" || cf=1
	for e in 'echo check-doc-links.sh; exit 1' 'echo check-doc-links.sh; echo check-nope.sh' ''; do
		echo "$e" > "$d/scripts/text-select.sh"
		expect "text-doubt '$e'" "$all" "$(CI_CHECKS_TEXT=true cs "$d" push fast)" || cf=1
	done
	g "$d" checkout -q -- scripts/text-select.sh
	printf '#!/bin/bash\nexit 0\n' > "$d/scripts/ci-select.sh"
	# harness-select.sh (PERF4): false only for a pull request whose
	# selection succeeds and chooses no harness check
	expect hsel-none false "$(hs "$d" pull_request)" || cf=1
	expect hsel-none-push true "$(hs "$d" push)" || cf=1
	expect hsel-none-schedule true "$(hs "$d" schedule)" || cf=1
	printf '#!/bin/bash\nexit 1\n' > "$d/scripts/ci-select.sh"
	expect hsel-sel-fails true "$(hs "$d" pull_request)" || cf=1
	cp "$tmp/sel.keep" "$d/scripts/ci-select.sh"
	expect hsel-pr true "$(hs "$d" pull_request)" || cf=1
	expect hsel-push true "$(hs "$d" push)" || cf=1
	expect hsel-no-event true "$(hs "$d" "")" || cf=1
	cp "$d/tests/ci-checks.txt" "$tmp/cc.keep"
	echo check-not-there.sh >> "$d/tests/ci-checks.txt"
	expect hsel-list-fails true "$(hs "$d" pull_request)" || cf=1
	cp "$tmp/cc.keep" "$d/tests/ci-checks.txt"
	g "$d" checkout -q pr
	expect hsel-not-merge true "$(hs "$d" pull_request)" || cf=1
	g "$d" checkout -q main
	# the mutants (TASK257): the chosen harness checks alone, on a pull
	# request alone
	expect mut-pr CHECK_REQUIRE_GUARDS_MUTANTS=0 "$(cm "$d" pull_request harness)" || cf=1
	expect mut-push "" "$(cm "$d" push harness)" || cf=1
	expect mut-schedule "" "$(cm "$d" schedule harness)" || cf=1
	# (TASK310) the fast group's check-grant, the fast2 group's check-ci-map
	# and the ios group's check-ios have a "mutants" line, and this change
	# reaches no mutant of theirs
	expect mut-fast "CHECK_GRANT_MUTANTS=0" "$(cm "$d" pull_request fast)" || cf=1
	expect mut-fast2 "CHECK_CI_MAP_MUTANTS=0" "$(cm "$d" pull_request fast2)" || cf=1
	expect mut-ios "CHECK_IOS_MUTANTS=0" "$(cm "$d" pull_request ios)" || cf=1
	printf '#!/bin/bash\n[ "$2" != mutants ] || exit 1\nexec bash "${0%%/*}/ci-select-real.sh" "$@"\n' > "$d/scripts/ci-select.sh"
	cp "$tmp/sel.keep" "$d/scripts/ci-select-real.sh"
	expect mut-sel-fails "" "$(cm "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\nif [ "$2" = mutants ]; then echo check-require-guards.sh; echo check-nope.sh; exit 0; fi\nexec bash "${0%%/*}/ci-select-real.sh" "$@"\n' > "$d/scripts/ci-select.sh"
	expect mut-sel-stranger "" "$(cm "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\nif [ "$2" = mutants ]; then echo check-require-guards.sh; echo check-require-guards.sh; exit 0; fi\nexec bash "${0%%/*}/ci-select-real.sh" "$@"\n' > "$d/scripts/ci-select.sh"
	expect mut-sel-twice "" "$(cm "$d" pull_request harness)" || cf=1
	cp "$tmp/sel.keep" "$d/scripts/ci-select.sh"
	rm -f "$d/scripts/ci-select-real.sh"
	# PERF5: the branch pr adds a line to the map: the base's choice and the
	# check the line names, with its mutants
	g "$d" checkout -q -b pr-add main && echo 'mutants check-bench.sh scripts/bench/zz*' >> "$d/tests/ci-map.txt" &&
		g "$d" commit -q -am add && g "$d" checkout -q -b merged main && g "$d" merge -q --no-ff -m merge pr-add ||
		{ echo "cannot make the branch pr-add"; return 1; }
	expect pr-add-line "check-bench.sh check-require-guards.sh" "$(cs "$d" pull_request harness)" || cf=1
	expect pr-add-line:mutants CHECK_REQUIRE_GUARDS_MUTANTS=0 "$(cm "$d" pull_request harness)" || cf=1
	expect pr-add-line:push "$HALL" "$(cs "$d" push harness)" || cf=1
	g "$d" checkout -q main
	# FIX337: a map that names no harness check is a doubt of the selector,
	# for CI as for the local gate: every check of the list, the harness
	# job runs
	cp "$d/tests/ci-map.txt" "$tmp/map.keep"
	nh_map "$d/tests/ci-map.txt"
	expect map-noharness "$all" "$(cs "$d" pull_request harness)" || cf=1
	expect map-noharness:push "$all" "$(cs "$d" push harness)" || cf=1
	expect map-noharness:hsel true "$(hs "$d" pull_request)" || cf=1
	cp "$tmp/map.keep" "$d/tests/ci-map.txt"
	# a run through the scheduler, the long checks named first
	local o
	o=$(cd "$d" && env GITHUB_EVENT_NAME=push CI_CHECKS_GROUP=harness GATE_JOBS=2 CHECK_BENCH_MUTANTS=0 sh scripts/ci-checks.sh 2>&1) ||
		{ printf '%s\n' "$o" | tail -n 3; echo "case run-harness: the run failed"; cf=1; }
	n=$(printf '%s\n' $HALL | wc -l | tr -d ' ')
	case $o in
		*"gate: checks: all $n passed"*) ;;
		*) echo "case run-harness: no 'all $n passed' line"; cf=1 ;;
	esac
	# a CHECK_BENCH_MUTANTS=0 from the environment does not reach the check
	case $o in
		*"CHECK_BENCH_MUTANTS=unset"*) ;;
		*) echo "case run-harness-env: the check did not see CHECK_BENCH_MUTANTS unset"; cf=1 ;;
	esac
	o=$(cd "$d" && env GITHUB_EVENT_NAME=pull_request CI_CHECKS_GROUP=harness GATE_JOBS=2 sh scripts/ci-checks.sh 2>&1) ||
		{ printf '%s\n' "$o" | tail -n 3; echo "case run-pr: the run failed"; cf=1; }
	case $o in
		*"gate: checks: all 1 passed"*) ;;
		*) echo "case run-pr: no 'all 1 passed' line"; cf=1 ;;
	esac
	case $o in
		*"CHECK_REQUIRE_GUARDS_MUTANTS=0"*) ;;
		*) echo "case run-pr-mutants: the check did not see CHECK_REQUIRE_GUARDS_MUTANTS=0"; cf=1 ;;
	esac
	return $cf
}

# xcode_cases <script>: the script of the Xcode step (PERF15), its Xcode
# moved into a scratch directory, with stub tools that say which developer
# directory they were given; the xcrun of a macOS 26.9 fails
xcode_cases() {
	local d=$tmp/xcode os app want o st xf=0
	grep -qE '^XCODE=/Applications/Xcode_26\.[0-9.]+\.app$' "$1" ||
		{ echo "case xcode-name: $1 names no Xcode 26 on a line XCODE=/Applications/Xcode_26.<n>.app"; return 1; }
	rm -rf "${d:?}"
	mkdir -p "$d/bin" "$d/there.app/Contents/Developer"
	printf '#!/bin/sh\necho "$STUB_OS"\n' > "$d/bin/sw_vers"
	printf '#!/bin/sh\necho "Xcode of ${DEVELOPER_DIR:-the image}"\n' > "$d/bin/xcodebuild"
	printf '#!/bin/sh\necho "sdk of ${DEVELOPER_DIR:-the image}"\n[ "$STUB_OS" != 26.9 ]\n' > "$d/bin/xcrun"
	chmod +x "$d/bin/"*
	while read -r os app want; do
		sed "s|^XCODE=.*|XCODE=$d/$app|" "$1" > "$d/run.sh"
		: > "$d/env"
		st=0
		o=$(unset DEVELOPER_DIR; STUB_OS=$os ImageOS=stub-image GITHUB_ENV=$d/env PATH="$d/bin:$PATH" sh "$d/run.sh" 2>&1) || st=$?
		case $want:$st:$o in
			named:0:*"stub-image"*"macOS $os"*"Xcode of $d/$app/Contents/Developer"*"sdk of $d/$app/Contents/Developer"*)
				[ "$(cat "$d/env")" = "DEVELOPER_DIR=$d/$app/Contents/Developer" ] ;;
			default:0:*"stub-image"*"macOS $os"*"Xcode of the image"*"sdk of the image"*) [ ! -s "$d/env" ] ;;
			no-sdk:1:*"Xcode of the image"*) [ ! -s "$d/env" ] ;;
			missing:1:"::error::"*"$d/$app is not on this image"*) [ ! -s "$d/env" ] ;;
			*) false ;;
		esac || { echo "case xcode-$want: macOS $os, $app: status $st, printed '$o', left '$(cat "$d/env")' for the next steps"; xf=1; }
	done <<- EOF
		15.8.3 there.app named
		15.8.3 gone.app missing
		26.2 there.app default
		26.2 gone.app default
		26.9 there.app no-sdk
	EOF
	return $xf
}
if ! xcode_cases .github/scripts/macos-xcode.sh > "$tmp/xcode.out" 2>&1; then
	sed "s/^/$me: macos-xcode.sh: /" "$tmp/xcode.out"
	fail=1
fi

if ! command -v git > /dev/null 2>&1; then
	bad "no git on PATH; the end-to-end cases were not run"
elif ! base_cases "$SEL" > "$tmp/base.out" 2>&1; then
	sed "s/^/$me: selector: /" "$tmp/base.out"
	fail=1
elif ! e2e_cases scripts/ci-checks.sh "$SEL" > "$tmp/e2e.out" 2>&1; then
	sed "s/^/$me: ci-checks.sh: /" "$tmp/e2e.out"
	fail=1
fi

# ---- (e) scripts/test.sh selects the harness checks as CI does -------------
# Each case is a scratch repository with a copy of scripts/test.sh, the real
# selector and map, an empty tests/check-*.sh for every name of
# tests/ci-checks.txt, of the gate's long-check list and check-zz-local.sh
# (a check the map does not name, as tests/ci-local-only.txt's are), a stub
# scheduler that records what test.sh gives it, and a make that does
# nothing; its main is its own origin/main and HEAD is the branch work.
GFIRST=$(sed -n 's/^gate_first="\(.*\)"$/\1/p' scripts/test.sh)
[ -n "$GFIRST" ] || bad "scripts/test.sh has no gate_first line"
# shellcheck disable=SC2086 # the names have no blank
GNAMES=$(printf '%s\n' $CI_NAMES $GFIRST check-zz-local.sh | sort -u | tr '\n' ' ')
GNAMES=${GNAMES% }
REALGIT=$(command -v git)
mkdir -p "$tmp/gbin" "$tmp/gitbad"
printf '#!/bin/sh\nexit 0\n' > "$tmp/gbin/make"
# a git that fails to list the untracked files and works otherwise
printf '#!/bin/sh\ncase " $* " in *" ls-files "*) exit 128 ;; esac\nexec "%s" "$@"\n' "$REALGIT" > "$tmp/gitbad/git"
cat > "$tmp/gstub" << 'EOF'
#!/bin/sh
# records what scripts/test.sh gives the scheduler; refuses a serial or
# long-check word it is not given, as scripts/gate-checks.sh does
serial=$1
first=$2
shift 2
for w in $serial $first; do
	case " $* " in *" tests/$w "*) ;; *) echo "stub scheduler: $w names no check" >&2; exit 2 ;; esac
done
{
	printf 'serial %s\n' "$serial"
	printf 'first %s\n' "$first"
	printf 'globignore %s\n' "${GLOBIGNORE-(unset)}"
	printf 'mutants %s\n' "$(env | sed -n 's/^\(CHECK_[A-Z0-9_]*_MUTANTS=.*\)$/\1/p' | sort | tr '\n' ' ' | sed 's/ $//')"
	for t; do printf '%s\n' "${t#tests/}"; done
} > "$GATE_REC"
EOF
chmod +x "$tmp/gbin/make" "$tmp/gitbad/git" "$tmp/gstub"

# gt_repo <dir> <test.sh>: the scratch repository of a case
gt_repo() {
	local d=$1 n
	rm -rf "${d:?}" "$d.rec" "$d.out"
	mkdir -p "$d/scripts" "$d/tests" "$d/src"
	cp "$2" "$d/scripts/test.sh"
	cp "$SEL" "$d/scripts/ci-select.sh"
	cp "$MAP" "$d/tests/ci-map.txt"
	cp tests/ci-checks.txt "$d/tests/"
	cp "$tmp/gstub" "$d/scripts/gate-checks.sh"
	for n in $GNAMES; do : > "$d/tests/$n"; done
	echo base > "$d/README.md"
	echo base > "$d/src/a.c"
	echo 'scratch/' > "$d/.gitignore"
	echo base > "$d/scripts/coverage.sh"
	g "$d" init -q -b main && g "$d" config maintenance.auto false && g "$d" add -A && g "$d" commit -q -m base &&
		g "$d" update-ref refs/remotes/origin/main HEAD && g "$d" checkout -q -b work
}

# gt_run <dir> [<env>...]: runs that test.sh there; GR is what the scheduler
# was given (the checks on one line), GF its long checks, GS its serial
# checks, GI the
# GLOBIGNORE of its environment, GM its CHECK_*_MUTANTS (sorted), GO the
# output
gt_run() {
	local d=$1 st=0
	shift
	mkdir -p "$tmp/gtd"
	(cd "$d" && env -u GATE_ALL -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN PATH="$tmp/gbin:$PATH" BENCH_LOCK=0 \
		TMPDIR="$tmp/gtd" GATE_REC="$d.rec" "$@" sh scripts/test.sh) > "$d.out" 2>&1 || st=$?
	GO=$(cat "$d.out")
	if [ "$st" -ne 0 ] || [ ! -f "$d.rec" ]; then
		GR="STATUS$st" GF="" GS="" GI="" GM=""
		return
	fi
	GM=$(sed -n 's/^mutants //p' "$d.rec")
	GF=$(sed -n 's/^first //p' "$d.rec")
	GI=$(sed -n 's/^globignore //p' "$d.rec")
	GS=$(sed -n 's/^serial //p' "$d.rec")
	GR=$(grep -v -e '^first ' -e '^serial ' -e '^globignore ' -e '^mutants ' -e '^mutants$' "$d.rec" | tr '\n' ' ' | sed 's/ $//')
}

# gt_left <label> <dir> <left out>: the run left out those harness checks
# and no other, gave the scheduler only the long checks that run, and said
# so on one line that names each one left out and no scratch path
gt_left() {
	local c=0 n line
	expect "$1" "$(minus "$GNAMES" "$3")" "$GR" || c=1
	expect "$1:first" "$(minus "$GFIRST" "$3")" "$GF" || c=1
	line=$(printf '%s\n' "$GO" | grep '^test\.sh: .*left out')
	if [ "$(printf '%s\n' "$GO" | grep -c '^test\.sh: .*left out')" -ne 1 ]; then
		echo "case $1: not one 'left out' line: $(printf '%s' "$GO" | tr '\n' ' ')"
		c=1
	fi
	for n in $3; do
		case " $line " in *" $n"[\ ,.]*) ;; *) echo "case $1: the line does not name $n: $line"; c=1 ;; esac
	done
	case $GO in *"$tmp"*) echo "case $1: the output holds a scratch path"; c=1 ;; esac
	gt_clean "$1" || c=1
	return $c
}

# gt_all <label> <dir> <reason>: the run ran every check, gave the scheduler
# every long check, and said why on one line, with no scratch path
gt_all() {
	local c=0
	expect "$1" "$GNAMES" "$GR" || c=1
	expect "$1:first" "$GFIRST" "$GF" || c=1
	# every check runs: so does every mutant
	expect "$1:mutants" "" "$GM" || c=1
	if [ "$(printf '%s\n' "$GO" | grep -c "^test\\.sh: every check runs: .*$3")" -ne 1 ]; then
		echo "case $1: not one 'every check runs: ...$3' line: $(printf '%s' "$GO" | tr '\n' ' ')"
		c=1
	fi
	case $GO in *"$tmp"*) echo "case $1: the output holds a scratch path"; c=1 ;; esac
	gt_clean "$1" || c=1
	return $c
}

# gt_clean <label>: the run left nothing in its TMPDIR
gt_clean() {
	if [ -n "$(ls -A "$tmp/gtd")" ]; then
		echo "case $1: test.sh left its scratch directory"
		rm -rf "${tmp:?}/gtd"
		return 1
	fi
}

# gt_cases <test.sh> [<case>]: every case of (e), or the one named
gt_cases() {
	local t=$1 only=${2-} d=$tmp/gt cf=0 rg=check-require-guards.sh
	want() { [ -z "$only" ] || [ "$only" = "$1" ]; }
	mk() { gt_repo "$d" "$t" || { echo "case $1: cannot make the repository"; return 1; }; }
	# a change under src/ alone: the harness checks that read nothing
	# there are left out
	if want src-only; then
		mk src-only && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d"
		gt_left src-only "$d" "$(minus "$HALL" $rg)" || cf=1
		# TASK257: the mutants of the one that runs are not run, and said
		expect src-only:mutants "CHECK_CI_MAP_MUTANTS=0 CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0 CHECK_REQUIRE_GUARDS_MUTANTS=0" "$GM" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: mutants not run, .*: check-ci-map\.sh check-grant\.sh check-ios\.sh check-ref-metal\.sh check-require-guards\.sh$' ||
			{ echo "case src-only:mutants: no 'mutants not run' line naming check-require-guards.sh"; cf=1; }
	fi
	# each of the other three sources with a committed src/ change (which
	# selects check-require-guards alone), so that a source not read leaves
	# out a check it selects: a staged change (.gitignore, read by
	# check-metalfx-report only), an unstaged one (scripts/coverage.sh:
	# check-bench-entry, and scripts/* of check-bounded-run) and an
	# untracked file (scripts/coverage-floor: the same two)
	if want staged; then
		mk staged && echo y > "$d/src/a.c" && g "$d" commit -q -am src &&
			echo y >> "$d/.gitignore" && g "$d" add .gitignore || return 1
		gt_run "$d"
		gt_left staged "$d" "$(minus "$HALL" "check-metalfx-report.sh $rg")" || cf=1
	fi
	if want unstaged; then
		mk unstaged && echo y > "$d/src/a.c" && g "$d" commit -q -am src &&
			echo y >> "$d/scripts/coverage.sh" || return 1
		gt_run "$d"
		gt_left unstaged "$d" "$(minus "$HALL" "check-bench-entry.sh check-bounded-run.sh $rg")" || cf=1
	fi
	if want untracked; then
		mk untracked && echo y > "$d/src/a.c" && g "$d" commit -q -am src &&
			echo y > "$d/scripts/coverage-floor" || return 1
		gt_run "$d"
		gt_left untracked "$d" "$(minus "$HALL" "check-bench-entry.sh check-bounded-run.sh $rg")" || cf=1
	fi
	# one untracked name each: a blank, a newline (whose second line, split
	# off, would be a .github/ path that runs every check), a leading "-"
	if want name-blank; then
		mk name-blank && echo y > "$d/src/a.c" && g "$d" commit -q -am src && echo y > "$d/src/a b.c" || return 1
		gt_run "$d"
		gt_left name-blank "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	if want name-newline; then
		mk name-newline && echo y > "$d/src/a.c" && g "$d" commit -q -am src && echo y > "$d/src/x
.github" || return 1
		gt_run "$d"
		gt_left name-newline "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	if want name-dash; then
		mk name-dash && echo y > "$d/src/a.c" && g "$d" commit -q -am src && echo y > "$d/src/-n" && echo y > "$d/src/--output=.github" || return 1
		gt_run "$d"
		gt_left name-dash "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	# PERF5: a self-test's own file changed: that check, with its mutants, and
	# check-require-guards, whose mutants read check-bench.sh; as CI chooses
	if want self-test; then
		mk self-test && echo '# y' >> "$d/tests/check-bench.sh" && g "$d" commit -q -am self || return 1
		gt_run "$d"
		gt_left self-test "$d" "$(minus "$HALL" "check-bench.sh $rg")" || cf=1
		expect self-test:mutants "CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0" "$GM" || cf=1
	fi
	# PERF5: a line added to the map: the base's choice and the check the
	# line names, with its mutants, as CI chooses; a line removed: every one
	if want add-line; then
		mk add-line && echo 'mutants check-bench.sh scripts/bench/zz*' >> "$d/tests/ci-map.txt" && g "$d" commit -q -am add || return 1
		gt_run "$d"
		gt_left add-line "$d" "$(minus "$HALL" "check-bench.sh $rg")" || cf=1
		expect add-line:mutants "CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0 CHECK_REQUIRE_GUARDS_MUTANTS=0" "$GM" || cf=1
	fi
	if want remove-line; then
		mk remove-line && grep -v '^product doc/' "$MAP" > "$d/tests/ci-map.txt" && g "$d" commit -q -am remove || return 1
		gt_run "$d"
		expect remove-line "$GNAMES" "$GR" || cf=1
		expect remove-line:mutants "" "$GM" || cf=1
		gt_clean remove-line || cf=1
	fi
	# a harness path changed: every check
	if want harness-path; then
		mk harness-path && echo y > "$d/src/a.c" && mkdir -p "$d/scripts/bench" && echo y > "$d/scripts/bench/zz-new.md" &&
			g "$d" add -A && g "$d" commit -q -m harness || return 1
		gt_run "$d"
		# (the selector chooses every harness check: none is left out)
		expect harness-path "$GNAMES" "$GR" || cf=1
		expect harness-path:first "$GFIRST" "$GF" || cf=1
		# only check-bench-entry's "mutants" lines take all of scripts/bench/
		expect harness-path:mutants "CHECK_BENCH_MUTANTS=0 CHECK_BOUNDED_RUN_MUTANTS=0 CHECK_CI_MAP_MUTANTS=0 CHECK_GATE_PARALLEL_MUTANTS=0 CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_METALFX_REPORT_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0 CHECK_REQUIRE_GUARDS_MUTANTS=0" "$GM" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: no harness check is left out' ||
			{ echo "case harness-path: no 'no harness check is left out' line"; cf=1; }
		gt_clean harness-path || cf=1
	fi
	# a stale origin/main: main changed scripts/coverage.sh after it, and
	# the lane holds that commit, sets the path back and changes src/; CI
	# sees both paths, so the checks that read scripts/coverage.sh run
	if want stale-base; then
		mk stale-base && g "$d" checkout -q main && echo B > "$d/scripts/coverage.sh" &&
			g "$d" commit -q -am main && g "$d" checkout -q work && g "$d" merge -q --ff-only main &&
			echo base > "$d/scripts/coverage.sh" && echo y > "$d/src/a.c" &&
			g "$d" commit -q -am lane || return 1
		gt_run "$d"
		gt_left stale-base "$d" "$(minus "$HALL" "check-bench-entry.sh check-bounded-run.sh $rg")" || cf=1
	fi
	# GLOBIGNORE: one from the environment is dropped (this host's bash 3.2
	# does not filter a glob by it, but would pass it on to the scheduler),
	# and the gate's own is not exported, even under allexport
	if want env-globignore; then
		mk env-globignore && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d" GLOBIGNORE=tests/check-pins.sh:tests/check-require-guards.sh
		gt_left env-globignore "$d" "$(minus "$HALL" $rg)" || cf=1
		expect env-globignore:env "(unset)" "$GI" || cf=1
	fi
	if want allexport; then
		mk allexport && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d" SHELLOPTS=allexport
		gt_left allexport "$d" "$(minus "$HALL" $rg)" || cf=1
		expect allexport:env "(unset)" "$GI" || cf=1
	fi
	# a serial check that is left out is left out of gate_serial too (the
	# gate's list is empty today: the case sets one in its copy)
	if want serial-filtered; then
		sed 's/^gate_serial=""$/gate_serial="check-bench.sh check-pins.sh"/' "$t" > "$tmp/test-serial.sh" &&
			gt_repo "$d" "$tmp/test-serial.sh" && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d"
		gt_left serial-filtered "$d" "$(minus "$HALL" $rg)" || cf=1
		expect serial-filtered:serial check-pins.sh "$GS" || cf=1
	fi
	# a CHECK_*_MUTANTS from the environment reaches no check
	if want env-mutants; then
		mk env-mutants && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d" GATE_ALL=1 CHECK_BENCH_MUTANTS=0 CHECK_ZZ_MUTANTS=0
		gt_all env-mutants "$d" "GATE_ALL=1" || cf=1
	fi
	# a mutants mode that fails, prints a stranger or a name twice: the
	# harness choice holds, and every mutant runs (the stub is in the base,
	# origin/main, so that the change is the src/ commit alone)
	for s in fails stranger twice; do
		want "mut-$s" || continue
		mk "mut-$s" || return 1
		mv "$d/scripts/ci-select.sh" "$d/scripts/ci-select-real.sh"
		{
			printf '#!/bin/bash\n'
			printf 'if [ "$2" = mutants ]; then\n'
			case $s in
				fails) printf 'exit 2\n' ;;
				stranger) printf 'echo check-nope.sh\nexit 0\n' ;;
				twice) printf 'echo check-require-guards.sh\necho check-require-guards.sh\nexit 0\n' ;;
			esac
			printf 'fi\nexec bash "${0%%/*}/ci-select-real.sh" "$@"\n'
		} > "$d/scripts/ci-select.sh"
		g "$d" add -A && g "$d" commit -q -m stub && g "$d" update-ref refs/remotes/origin/main HEAD &&
			echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d"
		gt_left "mut-$s" "$d" "$(minus "$HALL" $rg)" || cf=1
		expect "mut-$s:mutants" "" "$GM" || cf=1
	done
	# fail closed
	if want gate-all; then
		mk gate-all && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d" GATE_ALL=1
		gt_all gate-all "$d" "GATE_ALL=1" || cf=1
	fi
	if want no-origin; then
		mk no-origin && echo y > "$d/src/a.c" && g "$d" commit -q -am src &&
			g "$d" update-ref -d refs/remotes/origin/main || return 1
		gt_run "$d"
		gt_all no-origin "$d" "no origin/main" || cf=1
	fi
	if want no-base; then
		# origin/main an orphan: HEAD and it share no commit
		mk no-base && echo y > "$d/src/a.c" && g "$d" commit -q -am src &&
			g "$d" update-ref refs/remotes/origin/main "$(printf 'orphan\n' | g "$d" commit-tree "$(g "$d" mktree < /dev/null)")" || return 1
		gt_run "$d"
		gt_all no-base "$d" "no merge base" || cf=1
	fi
	if want git-error; then
		mk git-error && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		gt_run "$d" PATH="$tmp/gitbad:$tmp/gbin:$PATH"
		gt_all git-error "$d" "git failed" || cf=1
	fi
	# FIX312: the selector, with no doubt, chooses no harness check (every
	# path is a "product" one): every harness check is left out, as CI
	# leaves them out, on one line that says so, and the checks that run
	# get their mutant switches as on any other choice
	local s
	for s in docs-only top-md; do
		want "$s" || continue
		mk "$s" || return 1
		if [ "$s" = docs-only ]; then
			mkdir -p "$d/doc" "$d/docs/runbook" && echo y > "$d/doc/020_installation.md" &&
				echo y > "$d/docs/runbook/X.md" && g "$d" add -A && g "$d" commit -q -m docs || return 1
		else
			echo y > "$d/README.md" && g "$d" commit -q -am md || return 1
		fi
		gt_run "$d"
		gt_left "$s" "$d" "$HALL" || cf=1
		expect "$s:mutants" "CHECK_CI_MAP_MUTANTS=0 CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0" "$GM" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: no harness check runs, as in CI: the selector chose none' ||
			{ echo "case $s: no 'no harness check runs, as in CI: the selector chose none' line"; cf=1; }
		printf '%s\n' "$GO" | grep -q '^test\.sh: mutants not run, .*: check-ci-map\.sh check-grant\.sh check-ios\.sh check-ref-metal\.sh$' ||
			{ echo "case $s:mutants: no 'mutants not run' line naming the three checks that run"; cf=1; }
	done
	# a change under src/game/ alone: the map sends every src/ path to
	# check-require-guards (its globs reach every path but the product
	# ones), which runs its plain cases; every other harness check is left out
	if want src-game; then
		mk src-game && mkdir -p "$d/src/game" && echo y > "$d/src/game/g_main.c" &&
			g "$d" add -A && g "$d" commit -q -m game || return 1
		gt_run "$d"
		gt_left src-game "$d" "$(minus "$HALL" $rg)" || cf=1
		expect src-game:mutants "CHECK_CI_MAP_MUTANTS=0 CHECK_GRANT_MUTANTS=0 CHECK_IOS_MUTANTS=0 CHECK_REF_METAL_MUTANTS=0 CHECK_REQUIRE_GUARDS_MUTANTS=0" "$GM" || cf=1
	fi
	# FIX337: HEAD is the merge base and nothing is committed, staged or
	# unstaged: an untracked doc (a "product" path) is no change, so every
	# harness check runs, as a push to main runs them
	if want untracked-doc; then
		mk untracked-doc && mkdir -p "$d/docs" && echo y > "$d/docs/x.md" || return 1
		gt_run "$d"
		expect untracked-doc "$GNAMES" "$GR" || cf=1
		expect untracked-doc:first "$GFIRST" "$GF" || cf=1
		expect untracked-doc:mutants "" "$GM" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: no harness check is left out' ||
			{ echo "case untracked-doc: no 'no harness check is left out' line"; cf=1; }
		gt_clean untracked-doc || cf=1
	fi
	# FIX337: a map that gives the harness group no check (and a docs-only
	# change) is a doubt of the selector, the one place that holds it: every
	# check runs
	if want map-noharness; then
		mk map-noharness && nh_map "$d/tests/ci-map.txt" && echo y > "$d/README.md" &&
			g "$d" add -A && g "$d" commit -q -m map && g "$d" update-ref refs/remotes/origin/main HEAD &&
			echo z > "$d/README.md" && g "$d" commit -q -am md || return 1
		gt_run "$d"
		gt_all map-noharness "$d" "the selector failed on the map" || cf=1
	fi
	# a path in no map entry: the selector chooses every harness check and
	# its mutants mode none, so every check and every mutant runs
	if want path-unmapped; then
		mk path-unmapped && echo y > "$d/zz-unmapped" && g "$d" add -A && g "$d" commit -q -m zz || return 1
		gt_run "$d"
		expect path-unmapped "$GNAMES" "$GR" || cf=1
		expect path-unmapped:first "$GFIRST" "$GF" || cf=1
		expect path-unmapped:mutants "" "$GM" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: no harness check is left out' ||
			{ echo "case path-unmapped: no 'no harness check is left out' line"; cf=1; }
		gt_clean path-unmapped || cf=1
	fi
	# no scratch directory for the selection
	if want no-scratch; then
		mk no-scratch && echo y > "$d/README.md" && g "$d" commit -q -am md || return 1
		gt_run "$d" TMPDIR="$tmp/gtd/none"
		gt_all no-scratch "$d" "no scratch directory" || cf=1
	fi
	# a check name the selection does not take: every check, the odd one too
	if want odd-name; then
		mk odd-name && echo y > "$d/README.md" && g "$d" commit -q -am md && : > "$d/tests/check-a+b.sh" || return 1
		gt_run "$d"
		expect odd-name:first "$GFIRST" "$GF" || cf=1
		expect odd-name:mutants "" "$GM" || cf=1
		case " $GR " in *" check-a+b.sh "*) ;; *) echo "case odd-name: the odd check was not run: $GR"; cf=1 ;; esac
		expect odd-name "$GNAMES" "$(printf '%s\n' $GR | grep -v -x 'check-a+b\.sh' | tr '\n' ' ' | sed 's/ $//')" || cf=1
		printf '%s\n' "$GO" | grep -q '^test\.sh: every check runs: no check, or a check name' ||
			{ echo "case odd-name: no 'every check runs: no check, or a check name' line"; cf=1; }
		gt_clean odd-name || cf=1
	fi
	# a selector that is missing or fails on the map, one that chooses no
	# harness check for every path (-), and one that on the changed paths
	# fails, prints a name it was not given or a name twice: every check
	# (each a docs-only change, which the real selector leaves every harness
	# check out of); one that chooses none on the changed paths is trusted
	# as CI trusts it (FIX312). A map with no harness check is the selector's
	# own doubt (FIX337, map-noharness above)
	for s in missing fails-map fails stranger twice none; do
		want "sel-$s" || continue
		mk "sel-$s" && echo y > "$d/README.md" && g "$d" commit -q -am md || return 1
		mv "$d/scripts/ci-select.sh" "$d/scripts/ci-select-real.sh"
		if [ "$s" != missing ]; then
			{
				printf '#!/bin/bash\n'
				case $s in
					fails-map) ;;
					*) printf '[ "$3" != - ] || exec bash "${0%%/*}/ci-select-real.sh" "$@"\n' ;;
				esac
				case $s in
					fails*) printf 'exit 2\n' ;;
					stranger) printf 'echo check-nope.sh\n' ;;
					twice) printf 'echo check-bench.sh\necho check-bench.sh\n' ;;
					none) printf 'exit 0\n' ;;
				esac
			} > "$d/scripts/ci-select.sh"
		fi
		gt_run "$d"
		if [ "$s" = none ]; then
			# (its mutants mode prints nothing too: every mutant runs)
			gt_left sel-none "$d" "$HALL" || cf=1
			expect sel-none:mutants "" "$GM" || cf=1
		elif [ "$s" = missing ]; then
			gt_all sel-missing "$d" "no selector" || cf=1
		else
			gt_all "sel-$s" "$d" "the selector" || cf=1
		fi
	done
	for s in empty missing; do
		want "map-$s" || continue
		mk "map-$s" && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		if [ "$s" = empty ]; then : > "$d/tests/ci-map.txt"; else rm "$d/tests/ci-map.txt"; fi
		gt_run "$d"
		gt_all "map-$s" "$d" "map" || cf=1
	done
	return $cf
}

if ! command -v git > /dev/null 2>&1; then
	:
elif ! gt_cases scripts/test.sh > "$tmp/gtcases.out" 2>&1; then
	sed "s/^/$me: test.sh: /" "$tmp/gtcases.out"
	fail=1
fi

# ---- the mutants -----------------------------------------------------------
# CHECK_CI_MAP_MUTANTS=0 (TASK310) runs every case above and leaves the mutants
# below out (the block is not re-indented, to keep the diff small); unset runs
# them all
mutants=0
mskip=0
if [ "${CHECK_CI_MAP_MUTANTS:-}" = 0 ]; then mskip=1; fi
if [ "$mskip" != 1 ]; then
# swap <file> <old line> <new line>: replaces the one line equal to <old>
swap() {
	awk -v o="$2" -v n="$3" '$0 == o { print n; c++; next } { print } END { exit c != 1 }' "$1" > "$1.new" &&
		mv "$1.new" "$1"
}
# tree <dir>: a copy of what static_ok reads, gathered once
tree() {
	[ -d "$tmp/tree0" ] || tree_new "$tmp/tree0"
	mkdir -p "$1" && cp -R "$tmp/tree0/." "$1/"
}
tree_new() {
	mkdir -p "$1/tests" "$1/scripts" "$1/.github/workflows" "$1/.github/rulesets"
	cp tests/check-*.sh tests/ci-checks.txt tests/ci-local-only.txt "$MAP" "$1/tests/"
	cp "$SEL" scripts/ci-checks.sh "$1/scripts/"
	mkdir -p "$1/scripts/lib" && cp scripts/lib/* "$1/scripts/lib/"
	# the files the mutants of MUT_CHECKS and FAST_MUTFILES change, for (f)'s
	# rule
	local n f
	for n in $MUT_CHECKS $FAST_MUTFILES; do
		mutfiles . "$n"
	done | sort -u | while IFS= read -r f; do
		case $f in missing:* | tests/check-*) continue ;; esac
		case $f in */*) mkdir -p "$1/${f%/*}" ;; esac
		cp "$f" "$1/$f"
	done
	cp .github/workflows/macos.yml .github/workflows/cppcheck.yml "$1/.github/workflows/"
	cp .github/rulesets/main-protect.json "$1/.github/rulesets/"
	mkdir -p "$1/.github/scripts" && cp .github/scripts/macos-xcode.sh "$1/.github/scripts/"
}
# told <name> <output> <text>: the line that says the mutant was refused,
# with the first line of <output> that holds <text>
told() {
	printf '%s: mutant %s: refused (%s)\n' "$me" "$1" "$(printf '%s\n' "$2" | grep -F -e "$3" | head -n 1 | cut -c1-200)"
}
# sel_first <cases> <selector> <map>: one function of the cases of (c) first,
# then all of them: STOP ends the first run where the mutant is refused by it.
# With no STOP (whole:), all of them alone, as the real run has them
sel_first() {
	[ -z "$STOP" ] || "$1" "$2" "$3"
	sel_cases "$2" "$3"
}
# refused <name> <part> <text>: the mutant in $tmp/mut is refused by the
# part, with <text> in what it prints. sel:<cases> and selmap:<cases> name the
# function that has the case (sel_first).
# whole:<part>: judged by all the cases of the part, with no STOP and nothing
# run first. The short way cannot see a group that sel_cases or mut_cases (or
# bundle_test, in check-bench-quake2) no longer calls, or a status dropped
# inside a group; one mutant of each group does, and the check is red when a
# part judged the short way has none (after the last mutant). That the real run
# calls sel_cases, base_cases and e2e_cases at all is not checked
short='' whole=''
refused() {
	local o st=0 stop=$3
	mutants=$((mutants + 1))
	case $2 in
		whole:*)
			stop=
			set -- "$1" "${2#whole:}" "$3"
			whole="$whole $2 ${2%%:*}"
			;;
		static | xcode) ;;
		*) short="$short $2" ;;
	esac
	case $2 in
		static) o=$(static_ok "$tmp/mut" "$tmp/tree0" 2>&1) || st=1 ;;
		sel) o=$(STOP=$stop; sel_cases "$tmp/mut/$SEL" "$MAP" 2>&1) || st=1 ;;
		sel:*) o=$(STOP=$stop; sel_first "${2#*:}" "$tmp/mut/$SEL" "$MAP" 2>&1) || st=1 ;;
		selmap) o=$(STOP=$stop; sel_cases "$SEL" "$tmp/mut/$MAP" 2>&1) || st=1 ;;
		selmap:*) o=$(STOP=$stop; sel_first "${2#*:}" "$SEL" "$tmp/mut/$MAP" 2>&1) || st=1 ;;
		base)
			# (the one case the mutant names: a whole pass for each is slow)
			o=${3#case }
			o=$(STOP=$stop; base_cases "$tmp/mut/$SEL" "${stop:+${o%%:*}}" 2>&1) || st=1
			;;
		e2e) o=$(STOP=$stop; e2e_cases "$tmp/mut/scripts/ci-checks.sh" "$SEL" 2>&1) || st=1 ;;
		xcode) o=$(xcode_cases "$tmp/mut/.github/scripts/macos-xcode.sh" 2>&1) || st=1 ;;
		e2esel) o=$(STOP=$stop; e2e_cases scripts/ci-checks.sh "$tmp/mut/$SEL" 2>&1) || st=1 ;;
	esac
	if [ "$st" -eq 0 ]; then
		bad "mutant $1 passed"
	else
		case $o in
			*"$3"*) told "$1" "$o" "$3" ;;
			*) bad "mutant $1 refused, but not for '$3': $(printf '%s' "$o" | head -n 3 | tr '\n' ' ')" ;;
		esac
	fi
	rm -rf "${tmp:?}/mut"
}
# mut <file> <old> <new>: a tree copy with one line of <file> swapped
mut() {
	rm -rf "${tmp:?}/mut"
	tree "$tmp/mut"
	[ -z "${1-}" ] || swap "$tmp/mut/$1" "$2" "$3" || bad "mutant: no single line '$2' in $1"
}

# half_same, which lets a mutant's half go unread: true on a plain copy, and
# false for a byte changed, a file added and a file gone in that half alone
half_cases() {
	local h o f c=0
	for h in lists flows; do
		if [ $h = lists ]; then f=$tmp/mut/$MAP o=flows; else f=$tmp/mut/.github/workflows/macos.yml o=lists; fi
		mut "" "" ""
		half_same $h "$tmp/mut" "$tmp/tree0" || { echo "half $h: a plain copy is not the same"; c=1; }
		tr '#' '%' < "$f" > "$f.n" && mv "$f.n" "$f"
		! half_same $h "$tmp/mut" "$tmp/tree0" || { echo "half $h: changed bytes are not seen"; c=1; }
		half_same $o "$tmp/mut" "$tmp/tree0" || { echo "half $o: it reads a file of the half $h"; c=1; }
		rm "$f"
		! half_same $h "$tmp/mut" "$tmp/tree0" || { echo "half $h: a file that is gone is not seen"; c=1; }
		mut "" "" ""
		: > "${f%/*}/zz-new"
		! half_same $h "$tmp/mut" "$tmp/tree0" || { echo "half $h: a new file is not seen"; c=1; }
	done
	return $c
}
half_cases > "$tmp/half.out" 2>&1 || { sed "s/^/$me: /" "$tmp/half.out"; fail=1; }

mut "" "" ""
awk '!/^mutants check-bench-entry\.sh scripts\/lib\/grant\*/' "$tmp/mut/$MAP" > "$tmp/mut/m" && mv "$tmp/mut/m" "$tmp/mut/$MAP"
refused fix316-lib-copy-unmatched static 'tests/check-bench-entry.sh copies scripts/lib/grant.c into a tree'
# FIX316 round 1: check-metalfx-report's lock mutants run the trees that copy
# the grant, so its grant copies have no exemption either
mut "" "" ""
awk '!/^mutants check-metalfx-report\.sh scripts\/lib\/grant\*$/' "$tmp/mut/$MAP" > "$tmp/mut/m" && mv "$tmp/mut/m" "$tmp/mut/$MAP"
refused fix316-metalfx-grant-unmapped static 'tests/check-metalfx-report.sh copies scripts/lib/grant.c into a tree'
# FIX316: a check that reads its CHECK_<NAME>_MUTANTS switch with no "mutants"
# line, and a file of scripts/lib/ that only a catch-all glob names
mut "" "" ""
awk '!/^mutants check-grant\.sh /' "$tmp/mut/$MAP" > "$tmp/mut/m" && mv "$tmp/mut/m" "$tmp/mut/$MAP"
refused fix316-no-mutants-line static 'reads CHECK_GRANT_MUTANTS but'
# FIX316 round 1: the fast check-grant keeps a "mutants" line for the file
# its mutants change (FAST_MUTFILES), not only for its own file
mut "" "" ""
awk '!/^mutants check-grant\.sh scripts\/lib\/grant\.c$/' "$tmp/mut/$MAP" > "$tmp/mut/m" && mv "$tmp/mut/m" "$tmp/mut/$MAP"
refused fix316-grant-src-unmapped static 'the mutants of check-grant.sh change scripts/lib/grant.c'
mut "" "" ""
printf '%s\n' '#!/bin/sh' > "$tmp/mut/scripts/lib/zz-new.sh"
refused fix316-lib-unclaimed static 'scripts/lib/zz-new.sh is claimed by no named check'
# TASK309 (AR-10): a *mut* call that no mutfiles rule names is unknown-shape,
# not a line that prints nothing: a bench-entry mutant on a path with a "/",
# and a gate-parallel mutant keyword with no rule
mut "" "" ""
printf '%s\n' "mutant zz-slash scripts/lib/zz.sh 'old' 'new' t_gate" >> "$tmp/mut/tests/check-bench-entry.sh"
refused ar10-bench-entry-slash static 'tests/check-bench-entry.sh line '
mut "" "" ""
printf '%s\n' "zmut zz-keyword scripts/gate-checks.sh 'old' 'new'" >> "$tmp/mut/tests/check-gate-parallel.sh"
refused ar10-gate-parallel-keyword static 'tests/check-gate-parallel.sh line '
mut "" "" ""
printf '%s\n' 'harness check-gate-parallel.sh scripts/lib/*' >> "$tmp/mut/$MAP"
printf '%s\n' '#!/bin/sh' > "$tmp/mut/scripts/lib/zz-new.sh"
refused fix316-lib-catch-all static 'scripts/lib/zz-new.sh is claimed by no named check'
# a fail-open selector: a path no entry accounts for runs nothing
mut "$SEL" '	if [ "$acc" != 1 ]; then' '	if false; then'
refused fail-open sel "case unmapped:"
# a check in no group, in either half of the fast checks (PERF13), one in
# both halves, and one in a group that does not exist
mut "$MAP" 'fast check-doc-links.sh' ''
refused neither static "tests/check-doc-links.sh is in no group"
mut "$MAP" 'fast2 check-scenario-parsers.sh' ''
refused neither-fast2 static "tests/check-scenario-parsers.sh is in no group"
mut "" "" ""
echo 'fast2 check-doc-links.sh' >> "$tmp/mut/$MAP"
refused both-halves static "tests/ci-map.txt puts check-doc-links.sh in more than one group"
# FIX307: check-identity-env in the harness group
mut "" "" ""
echo 'harness check-identity-env.sh' >> "$tmp/mut/$MAP"
refused identity-env-harness static "check-identity-env.sh is in the harness group of"
mut "$MAP" 'fast2 check-scenario-parsers.sh' 'fast3 check-scenario-parsers.sh'
refused no-such-group static "an unknown kind (fast, fast2, ios"
# a check the map does not name (a pull request of its own adds the line)
# left out of both halves, and a fast2 job that runs the fast checks
mut "$SEL" '		[ -n "$_w" ] || _w=fast' '		[ -n "$_w" ] || continue'
refused unnamed-dropped sel "case fast:"
mut "$SEL" '		[ "$_w" = "$1" ] || continue' '		[ "$_w" = "${1%2}" ] || continue'
refused fast2-as-fast sel "case fast2:"
# a kind taken in any letter case, and a line of an unknown kind left out (PERF5)
mut "$SEL" 'k=()' 'shopt -s nocasematch; k=()'
refused kind-any-case sel:kind_cases "case map-kind:Fast:fast:"
mut "$SEL" '		*) die "map line $ln: an unknown kind (fast, fast2, ios, harness, mutants, all, full, product)" ;;' '		*) continue ;;'
refused kind-unknown-skipped whole:sel:kind_cases "case map-kind:nightly:fast:"
# a map entry naming a check that does not exist
mut "$MAP" 'fast check-doc-links.sh' 'fast check-doc-linkz.sh'
refused no-such-check static "names check-doc-linkz.sh, which is not a check"
# a harness check removed from the map
mut "" "" ""
awk '!/^harness check-bench\.sh /' "$tmp/mut/$MAP" > "$tmp/mut/m" && mv "$tmp/mut/m" "$tmp/mut/$MAP"
refused harness-removed static "check-bench.sh is not in the harness group"
# no map at all (the tree before TASK211)
mut "" "" ""
rm "$tmp/mut/$MAP"
refused no-map static "$MAP is missing"
# the changed paths split on blanks and newlines
mut "$SEL" "while IFS= read -r -d '' p; do" 'for p in $(tr "\0" "\n" < "$changed"); do'
refused word-split sel "case odd-names:"
# the fixed list left to the map
mut "$SEL" '			scripts/ci-checks.sh | scripts/ci-select.sh | .github/*)' '			scripts/ci-checks.sh | scripts/ci-select.sh)'
refused fixed-github sel "case fixed:.github/workflows/macos.yml:"
mut "$SEL" '			scripts/ci-checks.sh | scripts/ci-select.sh | .github/*)' '			scripts/ci-checks.sh | .github/*)'
refused fixed-selector sel "case fixed:scripts/ci-select.sh:"
# an empty list, and one not ended by a NUL, run nothing
mut "$SEL" 'if [ -z "$fwhy" ] && [ "$np" -eq 0 ]; then' 'if false; then'
refused empty sel "case empty:"
mut "$SEL" 'if [ -z "$fwhy" ] && [ -n "$p" ]; then' 'if false; then'
refused unterminated sel "case unterminated:"
# PERF5, the added lines: a removed line, a moved or an edited one, an added
# "product" line or a copy that is not HEAD's taken for an added line; the
# lane's globs used; the checks the lines name not run, or without their
# mutants; another spelling of the path
if command -v git > /dev/null 2>&1; then
	mut "$SEL" '		[ "$i" -eq "${#bl[@]}" ] || return 1' '		:'
	refused added-line-removed whole:base "case base-remove-checks:"
	mut "$SEL" '					fast | fast2 | ios | harness | mutants) ;;' '					fast | ios | harness | mutants) ;;'
	refused added-fast2-refused base "case base-add-fast2:"
	mut "$SEL" '					*) return 1 ;;' '					*) continue ;;'
	refused added-product base "case base-add-product:"
	mut "$SEL" '		git cat-file blob "$h" 2> /dev/null | cmp -s - "$l" || return 1' '		:'
	refused added-not-head base "case base-not-head:"
	mut "$SEL" '		case $anew in *" ${e[i]} "*) k[i]=added ;; esac' '		:'
	refused added-glob-used base "case base-added-glob:"
	mut "$SEL" '	sel=$added' '	:'
	refused added-unnamed base "case base-add-harness:"
	mut "$SEL" '	msel=$added' '	:'
	refused added-mutants-out base "case base-add-harness:mutants:"
	mut "$SEL" '			if [ "$grown" != 1 ] || { [ "$p" != tests/ci-map.txt ] && [ "$p" != tests/ci-checks.txt ]; }; then' '			if [ "$grown" != 1 ]; then'
	refused added-spelling base "case base-spelling:"
	mut "$SEL" '			if [ "$grown" != 1 ] || { [ "$p" != tests/ci-map.txt ] && [ "$p" != tests/ci-checks.txt ]; }; then' '			if false; then'
	refused added-always base "case base-edit-map:"
	# the base taken from the lane: CI's caller
	mut scripts/ci-checks.sh '			base=HEAD^1' '			base=HEAD'
	refused added-base-lane e2e "case pr-add-line:"
fi
# letter case
mut "$SEL" 'shopt -s nocasematch' ':'
refused case-fold sel "case fold:"
# FIX320: the status of the write not taken, and the map read through a
# here-string, which is a temporary file
mut "$SEL" '	(printf '"'%s'"' "$out") 2> /dev/null || die "cannot write the answer"' '	(printf '"'%s'"' "$out") 2> /dev/null'
refused write-status-dropped whole:sel:write_cases "case write-cut:"
mut "$SEL" '	f=($line)' '	f=(); IFS=$'"' \\t'"' read -r -a f <<< "$line"'
refused map-temp-file sel:write_cases "case no-temp-file:"
# ci-checks.sh: the wrong parent, and a fallback that runs nothing
mut scripts/ci-checks.sh "			git diff --no-renames --no-relative --name-only -z 'HEAD^1' HEAD > \"\$tmp/changed\" 2> /dev/null; then" "			git diff --no-renames --no-relative --name-only -z 'HEAD^2' HEAD > \"\$tmp/changed\" 2> /dev/null; then"
refused wrong-parent e2e "case pr-merge:"
mut scripts/ci-checks.sh '		for n in $cands; do set -- "$@" "tests/$n"; done' '		:'
refused fallback-none e2e "case sel-fails:"
mut scripts/ci-checks.sh '	case " $* " in *" tests/$n "*) first="$first${first:+ }$n" ;; esac' '	first="$first${first:+ }$n"'
refused first-unfiltered e2e "case run-pr:"
# PERF16: a change of texts only that gets the checks of every change, a leg
# that runs its group, and the local-only names not left out
mut scripts/ci-checks.sh '	true:fast) text=1 ;;' ''
refused text-full e2e "case text-fast:"
mut scripts/ci-checks.sh '	true:?*) set --; group= ;;' ''
refused text-leg-runs e2e "case text-idle:"
mut scripts/ci-checks.sh '			[ -z "$text" ] || ! grep -q "^$n:" tests/ci-local-only.txt || continue' ''
refused text-local-only e2e "case text-fast:"
# the workflow: a group that cancels across events, the harness group in the
# matrix, a group no job runs (PERF13) and a job for a group there is not
mut .github/workflows/macos.yml "  group: $GROUP" '  group: ${{ github.workflow }}'
refused group-workflow static "macos.yml: the concurrency group"
mut .github/workflows/cppcheck.yml "  group: $GROUP" '  group: ${{ github.workflow }}-${{ github.event.pull_request.number || github.sha }}'
refused group-cppcheck static "cppcheck.yml: the concurrency group"
mut .github/workflows/macos.yml '        group: [fast, fast2, ios]' '        group: [fast, fast2, harness, ios]'
refused matrix static "the matrix group is not"
mut .github/workflows/macos.yml '        group: [fast, fast2, ios]' '        group: [fast, ios]'
refused group-without-job static "the matrix group is not"
mut .github/workflows/macos.yml '        group: [fast, fast2, ios]' '        group: [fast, fast2, fast3, ios]'
refused job-without-group static "the matrix group is not"
mut .github/rulesets/main-protect.json '          { "context": "invariants_macos (fast2)", "integration_id": 15368 },' ''
refused fast2-not-required static "does not require invariants_macos (fast2)"
# the harness job (PERF4): an if: that skips a push or a missing decision,
# another group, a matrix name, a selection on macOS
mut .github/workflows/macos.yml "    if: \${{ !cancelled() && needs.same_tree.outputs.run != 'false' && needs.same_tree.outputs.text != 'true' && (github.event_name != 'pull_request' || needs.harness_select.outputs.run != 'false') }}" "    if: \${{ needs.harness_select.outputs.run != 'false' }}"
refused harness-if static "invariants_macos_harness: the if: is not"
mut .github/workflows/macos.yml '        CI_CHECKS_GROUP: harness' '        CI_CHECKS_GROUP: fast'
refused harness-group static "its steps are not those of invariants_macos"
mut .github/workflows/macos.yml '    name: invariants_macos (harness)' '    name: invariants_macos_harness'
refused harness-name static "it is not named"
mut .github/workflows/macos.yml '    runs-on: ubuntu-latest' '    runs-on: macos-latest'
refused select-runner static "harness_select: it does not run on ubuntu-latest"
# TASK355: a pull request whose suite does not wait, a build job that does,
# a lookup and a wait on another event, a wait the job cuts short, a longer
# wait, a passed job that a failed or a skipped suite or another tree reaches, CodeQL on a
# push again
mut .github/workflows/macos.yml '    needs: [same_tree, gated]' '    needs: same_tree'
refused suite-not-gated static 'invariants_macos: it does not need'
mut .github/workflows/macos.yml '    needs: same_tree' '    needs: [same_tree, gated]'
refused build-gated static 'build_macos_aarch64: it does not need'
mut .github/workflows/macos.yml "    if: github.event_name != 'schedule'" ''
refused lookup-nightly static "same_tree: its if: is not"
LOOK='          bash "$RUNNER_TEMP/look.sh" "$GITHUB_SHA" --workflow macos.yml --job full_suite_passed --branch "${GITHUB_BASE_REF:-main}" ${PULL:+--pull "$PULL"}; then'
mut .github/workflows/macos.yml "$LOOK" "${LOOK/full_suite_passed/gated}"
refused lookup-job static "same_tree: not one step look"
# TASK365: a lookup by the script a pull request may have changed, one on a
# re-run by hand, one that does not know its pull request, a wait beside a
# skipped suite, a passed job that names no run
mut .github/workflows/macos.yml '        if git show HEAD^1:.github/scripts/ci-same-tree.sh > "$RUNNER_TEMP/look.sh" &&' '        if cp .github/scripts/ci-same-tree.sh "$RUNNER_TEMP/look.sh" &&'
refused lookup-own-script static "same_tree: not one step look"
mut .github/workflows/macos.yml '      if: github.run_attempt == 1' ''
refused lookup-again static "same_tree: the if: of the step look"
mut .github/workflows/macos.yml '        PULL: ${{ github.event.pull_request.number }}' ''
refused lookup-no-pull static "same_tree: PULL is not the number"
mut .github/workflows/macos.yml "    if: \${{ !cancelled() && github.event_name == 'pull_request' && needs.same_tree.outputs.run != 'false' && needs.same_tree.outputs.text != 'true' }}" "    if: \${{ !cancelled() && github.event_name == 'pull_request' }}"
refused wait-beside-skip static "gated: its if: is not"
mut .github/workflows/macos.yml '    - name: The suite ran in run ${{ needs.same_tree.outputs.relies_on || github.run_id }}' '    - name: Report'
refused passed-names-none static "full_suite_passed: its one step is not named"
mut .github/workflows/macos.yml '      pull-requests: read' '      pull-requests: write'
refused lookup-token static "same_tree: its permissions are not contents, actions, pull-requests"
mut .github/workflows/macos.yml '      # actions/checkout; the gated refs are read without a token.' '      actions: read'
refused wait-token static "gated: its permissions are not contents, each read"
mut .github/workflows/macos.yml '    timeout-minutes: 70' '    timeout-minutes: 60'
refused wait-cut static "GATE_WAIT_MINUTES is not under timeout-minutes"
mut .github/workflows/macos.yml '        GATE_WAIT_MINUTES: 60' '        GATE_WAIT_MINUTES: 61'
refused wait-raised static "GATE_WAIT_MINUTES is not a number of at most 60"
mut .github/workflows/macos.yml "      (needs.gated.outputs.head_tree == 'true' &&" '      ('
refused passed-other-tree static "full_suite_passed: the if: is not"
mut .github/workflows/macos.yml "      needs.invariants_macos.result == 'success' &&" ''
refused passed-suite-failed static "full_suite_passed: the if: is not"
mut .github/workflows/macos.yml "    if: github.event_name == 'schedule'" "    if: github.event_name != 'pull_request'"
refused codeql-push static "codeql: it runs on something else than the schedule"
mut .github/workflows/macos.yml '        CI_CHECKS_GROUP: ${{ matrix.group }}' '        CI_CHECKS_GROUP: fast'
refused group-env static "CI_CHECKS_GROUP is not"
mut .github/workflows/macos.yml '      fail-fast: false # a failing group stops no other' '      fail-fast: true'
refused fail-fast static "fail-fast is not false"
# PERF15: a job with the second image switched off, the two swapped, a third
# image, a larger runner (for codeql in a row of its matrix), the second image
# for the schedule too (TASK356); the Xcode step missing, after the build,
# with a condition; and its script, with the choice not handed on,
# a missing Xcode let through, the choice made on every image, an xcrun that
# fails let through, and an Xcode 16 named
# jobmut <job> <sed command>: a tree copy with that job of macos.yml edited
jobmut() {
	local f=$tmp/mut/.github/workflows/macos.yml
	mut "" "" ""
	sed "/^  $1:\$/,/^  [a-z_]*:\$/ { $2
	}" "$f" > "$f.new"
	! cmp -s "$f" "$f.new" || bad "mutant: '$2' changes nothing in the job $1"
	mv "$f.new" "$f"
}
for j in build_macos_aarch64 invariants_macos invariants_macos_harness; do
	jobmut "$j" "s/'macos-15'/'macos-latest'/"
	refused "image-off:$j" static "$j: its runs-on: is not"
	jobmut "$j" '/^    - name: Xcode$/,/^      run: /d'
	refused "xcode-missing:$j" static "$j: its first two steps are not"
done
jobmut invariants_macos "s/'macos-15' || 'macos-latest'/'macos-latest' || 'macos-15'/"
refused images-swapped static "invariants_macos: its runs-on: is not"
jobmut invariants_macos_harness "s/'macos-15'/'macos-14'/"
refused image-third static "invariants_macos_harness: its runs-on: is not"
jobmut build_macos_aarch64 "s/'macos-latest'/'macos-latest-xlarge'/"
refused image-larger static "build_macos_aarch64: its runs-on: is not"
jobmut codeql 's/runner: macos-latest/runner: macos-latest-xlarge/'
refused image-codeql static "codeql: its matrix is not"
# TASK356: the runner of codeql by another way than a row: the runs-on: line,
# an axis beside include:, and the two languages swapped
for x in macos-latest-xlarge '[self-hosted, macOS]'; do
	jobmut codeql "s/^    runs-on: .*/    runs-on: $x/"
	refused "codeql-runs-on:$x" static "codeql: its runs-on: is not"
done
jobmut codeql 's/^      matrix:$/&\
        runner: [macos-latest-xlarge]/'
refused codeql-axis static "codeql: its matrix is not"
jobmut codeql 's/language: actions/language: C/;s/language: c-cpp/language: actions/;s/language: C$/language: c-cpp/'
refused codeql-swapped static "codeql: its matrix is not"
jobmut invariants_macos "s/github.event_name != 'schedule' && //"
refused image-nightly static "invariants_macos: its runs-on: is not"
jobmut build_macos_aarch64 's/^    - name: Xcode$/    - run: make -j3\
&/'
refused xcode-after-build static "build_macos_aarch64: its first two steps are not"
jobmut invariants_macos "s/if: runner.os == 'macOS'/if: github.run_attempt != 1/"
refused xcode-if static "invariants_macos: its first two steps are not"
# PERF16: the build as a matrix, or with no name, a change of texts only that
# builds, runs the harness checks, waits for the gate or skips the matrix, its
# fast leg on Linux, a leg always on Linux, the answer not handed on or taken
# for given, and a step that fails on Linux
jobmut build_macos_aarch64 's/^    needs: same_tree$/&\
    strategy: { matrix: { env: [macos] } }/'
refused build-matrix static "build_macos_aarch64: it is not named"
jobmut build_macos_aarch64 '/^    name: /d'
refused build-no-name static "build_macos_aarch64: it is not named"
for j in 'build_macos_aarch64: the' 'invariants_macos_harness: the' 'gated: its'; do
	jobmut "${j%:*}" "s/ && needs.same_tree.outputs.text != 'true'//"
	refused "text-runs:${j%:*}" static "$j if: is not"
done
jobmut invariants_macos "s/run != 'false' }}/run != 'false' \&\& needs.same_tree.outputs.text != 'true' }}/"
refused text-names-lost static "invariants_macos: the if: is not"
jobmut invariants_macos "s/ && matrix.group != 'fast'//"
refused text-on-linux static "invariants_macos: its runs-on: is not"
jobmut invariants_macos "s/needs.same_tree.outputs.text == 'true' && //"
refused suite-on-linux static "invariants_macos: its runs-on: is not"
mut .github/workflows/macos.yml '      text: ${{ steps.look.outputs.text }}' ''
refused text-not-handed-on static "same_tree: its outputs are not"
jobmut invariants_macos 's/CI_CHECKS_TEXT: .*/CI_CHECKS_TEXT: true/'
refused text-always static "CI_CHECKS_TEXT is not"
jobmut invariants_macos '/^    - name: Toolchain$/,/^      run: /{ /^      if: /d
	}'
refused text-toolchain static "invariants_macos: its steps with an if: are not"
# a step of the build or of CodeQL that is left out, or fails unseen
for j in 'build_macos_aarch64 Unit tests' 'codeql Perform CodeQL Analysis'; do
	jobmut "${j%% *}" "s/^    - name: ${j#* }\$/&\\
      if: false/"
	refused "step-if:${j%% *}" static "${j%% *}: its steps with an if: are not"
	jobmut "${j%% *}" "s/^    - name: ${j#* }\$/&\\
      continue-on-error: true/"
	refused "step-coe:${j%% *}" static "${j%% *}: a step has a continue-on-error:"
done
mut .github/scripts/macos-xcode.sh '	echo "DEVELOPER_DIR=$DEVELOPER_DIR" >> "$GITHUB_ENV"' '	:'
refused xcode-not-handed-on xcode "case xcode-named:"
mut .github/scripts/macos-xcode.sh '	if [ ! -d "$XCODE/Contents/Developer" ]; then' '	if false; then'
refused xcode-gone-passes xcode "case xcode-missing:"
mut .github/scripts/macos-xcode.sh '15.*)' '*)'
refused xcode-on-both xcode "case xcode-default:"
mut .github/scripts/macos-xcode.sh 'sdk=$(xcrun --show-sdk-version)' 'sdk=$(xcrun --show-sdk-version) || :'
refused xcode-no-sdk-passes xcode "case xcode-no-sdk:"
mut "" "" ""
sed 's/Xcode_26/Xcode_16/' .github/scripts/macos-xcode.sh > "$tmp/mut/.github/scripts/macos-xcode.sh"
refused xcode-too-old xcode "case xcode-name:"
# (g) the stated policy (TASK287): the ruleset's strictness and each
# workflow's cancel-in-progress flipped from the header's policy line
mut .github/rulesets/main-protect.json '        "strict_required_status_checks_policy": false,' '        "strict_required_status_checks_policy": true,'
refused policy-strict static "strict_required_status_checks_policy is not false"
mut .github/workflows/macos.yml '  cancel-in-progress: true' '  cancel-in-progress: false'
refused policy-cancel-macos static "macos.yml: concurrency cancel-in-progress is not true"
mut .github/workflows/cppcheck.yml '  cancel-in-progress: true' '  cancel-in-progress: false'
refused policy-cancel-cppcheck static "cppcheck.yml: concurrency cancel-in-progress is not true"
# (f) the mutants (TASK257): the selector leaves mutants out on a doubt,
# takes an "all" path for a "full" one, does not record a check's mutant
# path, or names a check that has no mutants line
mut "$SEL" '	if [ -n "$fwhy" ]; then' '	if false; then'
refused mut-doubt-open whole:sel:mut_cases "case mut-unmapped:"
mut "$SEL" '			full)' '			full | all)'
refused all-as-full sel:mut_cases "case all-not-full:"
mut "$SEL" '				case $msel in *" ${c[i]} "*) ;; *) msel="$msel${c[i]} " ;; esac' '				:'
refused mutants-unrecorded sel:mut_cases "case own:"
mut "$SEL" '		case $hasmut in *" ${cand[j]} "*) ;; *) continue ;; esac' '		:'
refused hasmut-ignored sel:mut_cases "case mut-none:"
# the map: rubric item 5's paths dropped, the narrowed glob put back, a
# check's own file or a file its mutants change dropped from its triggers
for p in scripts/gate-checks.sh scripts/lib/gate-env.sh 'scripts/lib/supervise*' scripts/bench/core/lock.sh; do
	mut "$MAP" "full $p" ''
	refused "full-dropped:$p" selmap:mut_cases "case full"
done
mut "$MAP" 'harness check-gate-parallel.sh tests/lib/*' 'harness check-gate-parallel.sh tests/check-*.sh'
refused gate-parallel-wide whole:selmap:mut_cases "case other-check:"
# PERF5: a self-test's own file on an "all" line again, and the line of the
# self-test that reads all of them dropped
mut "$MAP" 'harness check-bounded-run.sh tests/check-bounded-run.sh' 'all tests/check-bounded-run.sh'
refused self-test-all selmap "case self:check-bounded-run.sh:"
mut "" "" ""
echo 'sh tests/check-bench.sh t_freq' >> "$tmp/mut/tests/check-bounded-run.sh"
refused self-test-new-reader static "tests/check-bounded-run.sh names check-bench.sh, but no line"
mut "$MAP" 'harness check-require-guards.sh tests/*' ''
refused self-test-reader-dropped static 'the line "mutants check-require-guards.sh tests/check-*.sh" of tests/ci-map.txt is under no'
mut "$MAP" 'mutants check-bench.sh tests/check-bench.sh' ''
refused own-file-dropped static "no \"mutants check-bench.sh tests/check-bench.sh\" line"
mut "$MAP" 'mutants check-bench.sh scripts/bench/core/*' ''
refused mutated-file-dropped static "the mutants of check-bench.sh change or read scripts/bench/core/"
mut "$MAP" 'mutants check-require-guards.sh tests/check-*.sh' ''
refused case-check-dropped static "the mutants of check-require-guards.sh change or read tests/check-ref-metal.sh"
# TASK271: a file the check's own --mutant-inputs list names, edited by a
# mutant or only read by one, that no glob covers is refused
mut "$MAP" 'mutants check-bench.sh scripts/bench/cases/*' ''
refused read-file-dropped static "the mutants of check-bench.sh change or read scripts/bench/cases/"
mut "$MAP" 'mutants check-require-guards.sh scripts/test.sh' ''
refused read-test-sh-dropped static "the mutants of check-require-guards.sh change or read scripts/test.sh"
# review round (I2): the grant's shell, which core/lock.sh's bench_grant
# sources in the lock mutants, read and not edited
mut "$MAP" 'mutants check-bench.sh scripts/lib/grant*' 'mutants check-bench.sh scripts/lib/grant.c'
refused grant-sh-read static "the mutants of check-bench.sh change or read scripts/lib/grant.sh"
# a file added to the list is refused: a file the mutants read that no glob
# names (every tests/check-*.sh is under one, so the file is the Makefile)
mut tests/check-require-guards.sh '		for _p in tests/check-*.sh; do' '		for _p in tests/check-*.sh Makefile; do'
refused list-grew static "the mutants of check-require-guards.sh change or read Makefile"
# the same for check-bounded-run and check-metalfx-report: a file their
# mutants edit, one they only read, a list that grew, and no such mode
mut "$MAP" 'mutants check-bounded-run.sh scripts/ios-sim.sh' ''
refused bounded-edit-dropped static "the mutants of check-bounded-run.sh change or read scripts/ios-sim.sh"
mut "$MAP" 'mutants check-bounded-run.sh tests/lib/*' ''
refused bounded-read-dropped static "the mutants of check-bounded-run.sh change or read tests/lib/proc.sh"
mut tests/check-bounded-run.sh '		scripts/pins.sh scripts/pins/scenario-cases.txt scripts/test.sh | sort -u' '		scripts/pins.sh scripts/pins/scenario-cases.txt scripts/test.sh Makefile | sort -u'
refused bounded-list-grew static "the mutants of check-bounded-run.sh change or read Makefile"
mut "$MAP" 'mutants check-metalfx-report.sh scripts/metalfx-report/*' ''
refused metalfx-edit-dropped static "the mutants of check-metalfx-report.sh change or read scripts/metalfx-report/ssim.c"
mut "$MAP" 'mutants check-metalfx-report.sh scripts/pins/scenarios/world-metalfx3.cfg' ''
refused metalfx-read-dropped static "the mutants of check-metalfx-report.sh change or read scripts/pins/scenarios/world-metalfx3.cfg"
mut tests/check-metalfx-report.sh 'if [ "${1:-}" = --mutant-inputs ]; then' 'if false; then'
refused metalfx-no-list static "no file the mutants of check-metalfx-report.sh change was found"
# and a file that check-ref-metal sources
mut "$MAP" 'mutants check-ref-metal.sh tests/lib/sanitize.sh' ''
refused ref-metal-sourced-dropped static "the mutants of check-ref-metal.sh change or read tests/lib/sanitize.sh"
# a "mutants" glob wider than every glob that runs its check, or under
# another check's "harness" glob only (review round 1, N2)
mut "$MAP" 'mutants check-bench.sh scripts/bench/adapters/*' 'mutants check-bench.sh scripts/*'
refused mutants-wider static 'the line "mutants check-bench.sh scripts/*" of tests/ci-map.txt is under no'
mut "$MAP" 'mutants check-bench.sh scripts/bench/adapters/*' 'mutants check-bench.sh scripts/pins/*'
refused mutants-other-check static 'the line "mutants check-bench.sh scripts/pins/*" of tests/ci-map.txt is under no'
# a check whose switch is off when it is unset
mut tests/check-bench.sh 'if [ "${CHECK_BENCH_MUTANTS:-}" = 0 ]; then mskip=1; fi' 'if [ "${CHECK_BENCH_MUTANTS:-0}" = 0 ]; then mskip=1; fi'
refused default-off static "tests/check-bench.sh does not read CHECK_BENCH_MUTANTS"
# TASK310: the same two rules for a fast, fast2 or ios check with mutants: its
# switch must run every mutant when unset, and its own-file line must exist
mut tests/check-ios.sh 'if [ "${CHECK_IOS_MUTANTS:-}" = 0 ]; then mskip=1; fi' 'if [ "${CHECK_IOS_MUTANTS:-0}" = 0 ]; then mskip=1; fi'
refused ios-default-off static "tests/check-ios.sh does not read CHECK_IOS_MUTANTS"
mut "$MAP" 'mutants check-ios.sh tests/check-ios.sh' ''
refused ios-own-file-dropped static 'no "mutants check-ios.sh tests/check-ios.sh" line'
# TASK326: a file check-ios's mutants read that no glob matches, and each of
# the two lists out of order (the map's two groups are one list)
mut "$MAP" 'mutants check-ios.sh stuff/macos/*' ''
refused ios-macos-unmapped static 'the mutants of check-ios.sh change stuff/macos/Info.plist.in, which no'
mut "$MAP" 'mutants check-ios.sh Makefile' ''
refused ios-makefile-unmapped static 'the mutants of check-ios.sh change Makefile, which no'
# late <file> <line>: that one line moved to the end of the file
late() {
	mut "$1" "$2" ''
	printf '%s\n' "$2" >> "$tmp/mut/$1"
}
late tests/ci-checks.txt check-autorelease-pool.sh
refused checks-unsorted static 'tests/ci-checks.txt is not in LC_ALL=C order at check-autorelease-pool.sh'
late "$MAP" 'fast check-autorelease-pool.sh'
refused map-unsorted static 'are not in LC_ALL=C order at check-autorelease-pool.sh'
late "$MAP" 'fast2 check-macos-app.sh'
refused map-unsorted-fast2 static 'are not in LC_ALL=C order at check-macos-app.sh'
# ci-checks.sh: the environment's switch kept, a stranger or a name twice
# trusted
mut scripts/ci-checks.sh '	unset "$v"' '	:'
refused env-kept e2e "case run-harness-env:"
mut scripts/ci-checks.sh '				case $cands in *" $n "*) ;; *) muts=-; break ;; esac' '				:'
refused mut-stranger-trusted e2e "case mut-sel-stranger:"
mut scripts/ci-checks.sh '				case " $muts " in *" $n "*) muts=-; break ;; esac' '				:'
refused mut-twice-trusted whole:e2e "case mut-sel-twice:"

# FIX337: the selector's one doubt of a map with no harness check, dropped:
# CI trusts an empty choice and skips the harness job, the local gate runs
# no harness check
mut scripts/ci-select.sh '	[ "$nh" -gt 0 ] || die "the map names no harness check among the candidates (fail closed)"' '	:'
refused noharness-trusted-ci whole:e2esel "case map-noharness:"
for p in $(printf '%s\n' $short | sort -u); do
	case " $whole " in *" $p "*) ;; *) bad "no mutant of $p is judged by the whole of the cases (whole:$p)" ;; esac
done
# PERF8: a case line whose status goes nowhere
mut tests/check-ci-map.sh '	expect unmapped-top "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1' '	expect unmapped-top "$HALL" "$(sel "$s" "$m" harness "$l")"'
refused case-status-dropped static "drops the status of a case"
smut() {
	local o st=0
	mutants=$((mutants + 1))
	cp "$SEL" "$tmp/sel-mut.sh"
	if ! swap "$tmp/sel-mut.sh" "$2" "$3"; then
		bad "mutant $1: no single line '$2' in $SEL"
		return
	fi
	o=$(SEL=$tmp/sel-mut.sh; gt_cases scripts/test.sh map-noharness 2>&1) || st=1
	if [ "$st" -eq 0 ]; then
		bad "mutant $1 passed"
	else
		told "$1" "$o" "case map-noharness"
	fi
}

# scripts/test.sh (e): tmut <name> <case> <old line> <new line>: the gate
# with that one line swapped must fail the case
tmut() {
	local o st=0
	mutants=$((mutants + 1))
	cp scripts/test.sh "$tmp/test-mut.sh"
	if ! swap "$tmp/test-mut.sh" "$3" "$4"; then
		bad "mutant $1: no single line '$3' in scripts/test.sh"
		return
	fi
	o=$(gt_cases "$tmp/test-mut.sh" "$2" 2>&1) || st=1
	if [ "$st" -eq 0 ]; then
		bad "mutant $1 passed"
	else
		case $o in
			*"case $2"*) told "$1" "$o" "case $2" ;;
			*) bad "mutant $1 refused, but not by case $2: $(printf '%s' "$o" | head -n 3 | tr '\n' ' ')" ;;
		esac
	fi
}
if command -v git > /dev/null 2>&1; then
	# PERF5: the base taken from the lane, and none given
	tmut gate-added-base-lane add-line 'elif ! bash scripts/ci-select.sh tests/ci-map.txt harness "$gate_tmp/changed" --base "$gate_base" $gate_names > "$gate_tmp/sel" 2> /dev/null ||' 'elif ! bash scripts/ci-select.sh tests/ci-map.txt harness "$gate_tmp/changed" --base HEAD $gate_names > "$gate_tmp/sel" 2> /dev/null ||'
	tmut gate-added-mutants-lane add-line '	if ! bash scripts/ci-select.sh tests/ci-map.txt mutants "$gate_tmp/changed" --base "$gate_base" $gate_names > "$gate_tmp/mut" 2> /dev/null ||' '	if ! bash scripts/ci-select.sh tests/ci-map.txt mutants "$gate_tmp/changed" --base HEAD $gate_names > "$gate_tmp/mut" 2> /dev/null ||'
	# fail open: a missing merge base runs no harness check
	tmut no-base-open no-base '	gate_why="no merge base of HEAD and origin/main"' '	gate_skip=$gate_hall'
	tmut gate-all-ignored gate-all 'if [ "${GATE_ALL:-}" = 1 ]; then' 'if false; then'
	tmut git-error-ignored git-error '	gate_why="git failed to list the changed paths"' '	:'
	# FIX312: "chose none" made a doubt again (every check would run), the
	# harness checks dropped on a selector failure, and a selector that
	# chooses none for every path trusted: the branch dropped, so the gate
	# goes on to the change, takes its empty choice and switches mutants
	# off (refused by what runs, review round 1), or the reason not said
	smut noharness-trusted-gate '	[ "$nh" -gt 0 ] || die "the map names no harness check among the candidates (fail closed)"' '	:'
	tmut none-doubt docs-only '	gate_none=1' '	gate_why="the selector chose no harness check"'
	tmut fails-dropped sel-fails '	gate_why="the selector failed on the changed paths, or printed a name it was not given"' '	gate_none=1'
	# FIX337: an untracked path counted on an empty change, the one doubt
	# of a map with no harness check taken from the selector
	tmut untracked-on-empty untracked-doc '	{ [ -s "$gate_tmp/changed" ] && ! gate_untracked >> "$gate_tmp/changed" 2> /dev/null; }; then' '	! gate_untracked >> "$gate_tmp/changed" 2> /dev/null; then'
	tmut stranger-trusted sel-stranger '	! gate_hsel=$(gate_list "$gate_tmp/sel" "$gate_hall"); then' '	! gate_hsel=$(cat "$gate_tmp/sel"); then'
	tmut no-log stale-base '		git log --format= --name-only -z --no-renames --no-relative --no-ext-diff --no-color --cc "$1..HEAD" -- &&' '		: &&'
	tmut no-untracked untracked '	git ls-files -z --others --exclude-standard --full-name' '	:'
	tmut no-staged staged '		git diff --cached --no-renames --no-relative --no-ext-diff --no-color --name-only -z -- &&' '		: &&'
	tmut no-unstaged unstaged '		git diff --no-renames --no-relative --no-ext-diff --no-color --name-only -z --' '		:'
	tmut newline-delimited name-newline '	git ls-files -z --others --exclude-standard --full-name' '	git ls-files --others --exclude-standard --full-name | tr "\n" "\0"'
	tmut first-unfiltered src-only 'gate_first=$gate_keep' ':'
	tmut env-globignore-kept env-globignore 'unset GLOBIGNORE' ':'
	tmut serial-unfiltered serial-filtered 'gate_serial=$gate_keep' ':'
	tmut allexport-kept allexport '	set +a' '	:'
	# TASK257: the environment's switch kept, a stranger trusted, a check
	# left out given a switch
	tmut env-mutants-kept env-mutants '	unset "$gate_v"' '	:'
	tmut gate-mut-stranger-trusted mut-stranger '		! gate_mut=$(gate_list "$gate_tmp/mut" "$gate_names"); then' '		! gate_mut=$(tr "\n" " " < "$gate_tmp/mut"); then'
	tmut mut-skip-unfiltered src-only '		case " $gate_skip " in *" $gate_t "*) continue ;; esac' '		:'
fi
fi

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
if [ "$mskip" = 1 ]; then
	echo "$me: ok ($(wc -l < "$tmp/s.map" | tr -d ' ') checks in the map, every test, harness-select under $HS_SHELLS; the mutants made and not run: CHECK_CI_MAP_MUTANTS=0, no file they edit changed)"
else
	echo "$me: ok ($(wc -l < "$tmp/s.map" | tr -d ' ') checks in the map, harness-select under $HS_SHELLS, $mutants mutants refused)"
fi && _ok=1
