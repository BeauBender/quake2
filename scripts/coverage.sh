#!/bin/sh
# Line coverage of the engine code the unit-test suite links (tests/unit,
# see doc/085_unittests.md), with the floors of scripts/coverage-floor.
#
# Builds an instrumented copy of the test binary under build/coverage
# (make COVERAGE=1), runs the suite, and prints line coverage per source
# directory, per top-level directory, for cl_download.c, cl_parse.c and
# cl_tempentities.c, and in total. Uses only what the compiler's own
# toolchain ships, nothing is installed or downloaded:
#   clang on macOS:  -fprofile-instr-generate -fcoverage-mapping,
#                    xcrun llvm-profdata, xcrun llvm-cov
#   clang elsewhere: the same, llvm-profdata / llvm-cov from PATH
#                    (optionally with clang's major version as suffix)
#   gcc:             --coverage and the gcov that comes with gcc
# The script fails with a message when a tool is missing; it never skips.
#
# The floor is scripts/coverage-floor: one total line per tool ("llvm-cov N",
# "gcov N"), because the two count lines differently, and optional
# per-directory lines ("llvm-cov src/common N"). scripts/coverage-check.sh
# exits 1 when the total or a listed directory is below its floor for the
# tool in use, when a listed directory was not measured, when a row of the
# report is not one printed here, and, for llvm-cov, when the total or a
# listed directory is two points or more above its floor. It prints the line
# to write when a higher floor holds the measurement.
#
# Usage: scripts/coverage.sh            (from anywhere)
#        CC=gcc scripts/coverage.sh     (pick the compiler, as for make)
set -eu

# MAKEFLAGS=-i or -n from the environment would turn a failing or empty run
# into success; the command-line overrides below are kept.
unset MAKEFLAGS GNUMAKEFLAGS MFLAGS

cd "$(dirname "$0")/.."

# The host lock (docs/plans/bench-harness.md, "The host lock"): everything
# below runs as one hold of "scripts/bench/bench.sh lock run coverage", so
# no timing run on this host shares the machine with the instrumented build
# and run. Under a caller that holds the lock already (BENCH_LOCK_TOKEN),
# bench.sh passes straight through. The lock is off, with one line on
# stderr that names why, with BENCH_LOCK=0, on GitHub Actions (CI=true and
# GITHUB_ACTIONS=true: a runner has no other lanes), in a tree without
# scripts/bench/bench.sh, and with no directory for its state (BENCH_STATE,
# XDG_CACHE_HOME and HOME all unset). The run under the lock comes back
# here with BENCH_LOCK_ENTRY=coverage (cleared at once) and with the
# caller's LC_ALL, which bench.sh sets to C.
lock_entry=${BENCH_LOCK_ENTRY:-}
unset BENCH_LOCK_ENTRY
lock_off=
if [ "$lock_entry" != coverage ] || [ -z "${BENCH_LOCK_TOKEN:-}" ]; then
	if [ "${BENCH_LOCK:-}" = 0 ]; then
		lock_off="BENCH_LOCK=0"
	elif [ "${CI:-}" = true ] && [ "${GITHUB_ACTIONS:-}" = true ]; then
		lock_off="CI (GITHUB_ACTIONS=true)"
	elif [ ! -f scripts/bench/bench.sh ]; then
		lock_off="no bench core (scripts/bench/bench.sh)"
	elif [ -z "${BENCH_STATE:-}${XDG_CACHE_HOME:-}${HOME:-}" ]; then
		lock_off="no state directory (BENCH_STATE, XDG_CACHE_HOME and HOME unset)"
	else
		set -- BENCH_LOCK_ENTRY=coverage sh "$PWD/scripts/coverage.sh" "$@"
		if [ -n "${LC_ALL+x}" ]; then set -- LC_ALL="$LC_ALL" "$@"; else set -- -u LC_ALL "$@"; fi
		exec sh scripts/bench/bench.sh lock run coverage -- env "$@"
	fi
	echo "coverage.sh: the host lock is off: $lock_off" >&2
fi

jobs=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
cc=${CC:-cc}
outdir=build/coverage
floorfile=scripts/coverage-floor

fail() {
	echo "coverage: $*" >&2
	exit 1
}

if "$cc" -v 2>&1 | grep -q "clang version"; then
	tool=llvm-cov
	if [ "$(uname -s)" = Darwin ]; then
		profdata=$(xcrun -f llvm-profdata 2>/dev/null) || fail "xcrun cannot find llvm-profdata (install the Xcode command line tools)"
		llvmcov=$(xcrun -f llvm-cov 2>/dev/null) || fail "xcrun cannot find llvm-cov (install the Xcode command line tools)"
	else
		major=$("$cc" -dumpversion | cut -d. -f1)
		profdata=
		llvmcov=
		for suffix in "" "-$major"; do
			if [ -z "$profdata" ] && command -v "llvm-profdata$suffix" >/dev/null 2>&1; then
				profdata=$(command -v "llvm-profdata$suffix")
			fi
			if [ -z "$llvmcov" ] && command -v "llvm-cov$suffix" >/dev/null 2>&1; then
				llvmcov=$(command -v "llvm-cov$suffix")
			fi
		done
		[ -n "$profdata" ] || fail "no llvm-profdata or llvm-profdata-$major in PATH for $cc"
		[ -n "$llvmcov" ] || fail "no llvm-cov or llvm-cov-$major in PATH for $cc"
	fi
elif "$cc" -v 2>&1 | grep -qE "gcc version|gcc-Version"; then
	tool=gcov
	# gcov must match the compiler: gcc-13 pairs with gcov-13.
	case $(basename "$cc") in
		*gcc*) gcov=$(echo "$cc" | sed 's/gcc\([^/]*\)$/gcov\1/') ;;
		*) gcov=gcov ;;
	esac
	command -v "$gcov" >/dev/null 2>&1 || fail "no $gcov for $cc"
else
	fail "unknown compiler '$cc': need clang or gcc"
fi

[ -r "$floorfile" ] || fail "$floorfile is missing"
# Validate the floor file now, not after the full instrumented build.
for t in llvm-cov gcov; do
	sh scripts/coverage-check.sh --floor-only "$floorfile" "$t" || exit 1
done
# A clean tree on every run: stale profiles or .gcda counters would
# inflate the result. The build is a full one anyway (-B below).
case $outdir in
	build/coverage) rm -rf "$outdir" ;;
	*) fail "refusing to clean unexpected directory '$outdir'" ;;
esac
mkdir -p "$outdir/profiles"

# -B for the same reason as in scripts/test.sh: no header dependencies
# on Darwin. %m merges the profiles of the forked children (t_expect_exit)
# into the parent's file. UPDATE_PINS= TEST_ARGS= as in scripts/test.sh:
# the environment cannot turn the run into a pin rewrite or a subset.
LLVM_PROFILE_FILE="$PWD/$outdir/profiles/yq2test-%m.profraw" \
	make -B -j"$jobs" COVERAGE=1 CC="$cc" UPDATE_PINS= TEST_ARGS= test

# From here on the awks read and print percents. In a locale with a decimal
# comma macOS's awk takes gcov's 95.87 for 95.
LC_ALL=C
export LC_ALL

# Per-file "<path> <lines> <missed>" for engine sources (not tests/).
summary="$outdir/profiles/files.txt"
if [ "$tool" = llvm-cov ]; then
	"$profdata" merge -sparse -o "$outdir/profiles/merged.profdata" "$outdir"/profiles/*.profraw
	# To a file first: behind a pipe a failure of llvm-cov would be lost, and
	# the files it did not get to would only be missing from the report.
	"$llvmcov" export -format=lcov -summary-only "$outdir/yq2test" \
		-instr-profile="$outdir/profiles/merged.profdata" \
		-ignore-filename-regex='(^|/)tests/' > "$outdir/profiles/lcov.txt" || fail "llvm-cov export failed"
	awk -v root="$PWD/" '
		/^SF:/ { f = substr($0, 4); if (index(f, root) == 1) f = substr(f, length(root) + 1) }
		/^LF:/ { n = substr($0, 4) }
		/^LH:/ { if (f ~ /^src\/.*\.c$/) print f, n, n - substr($0, 4) }' "$outdir/profiles/lcov.txt" > "$summary"
else
	# One gcov run per object, over the .gcno notes files: an object whose
	# code never ran still counts (gcov reports it at 0%). LC_ALL=C: gcov's
	# report is translated otherwise. The awk is POSIX (mawk on Debian).
	: > "$summary"
	find "$outdir/src" -name '*.gcno' | LC_ALL=C sort | while IFS= read -r gcno; do
		obj=${gcno%.gcno}
		src=${obj#"$outdir"/}.c
		# To a file first, as above. The fail ends the loop, and set -e the run.
		LC_ALL=C "$gcov" -n -o "$(dirname "$gcno")" "$src" 2>/dev/null > "$outdir/profiles/gcov.txt" || fail "gcov failed for $src"
		awk -v want="$src" -v root="$PWD/" -v q="'" '
				/^File / {
					f = substr($0, 6); gsub(q, "", f)
					if (index(f, root) == 1) f = substr(f, length(root) + 1)
					next
				}
				/^Lines executed:/ && f == want {
					pct = $2; sub(/^executed:/, "", pct); sub(/%$/, "", pct)
					n = $NF
					hit = int(pct * n / 100 + 0.5)
					print f, n, n - hit
					f = ""
				}' "$outdir/profiles/gcov.txt" >> "$summary"
	done
fi

[ -s "$summary" ] || fail "no coverage data was produced"

# The report on a summary file. tests/check-coverage-floor.sh takes this
# function out of the script and runs it on summaries of its own.
report() {
awk '
	function dir(p) { sub(/\/[^\/]*$/, "", p); return p }
	function top(p,  a) { split(p, a, "/"); return a[1] "/" a[2] }
	{
		d = dir($1); t = top($1)
		lines[d] += $2; missed[d] += $3
		tl[t] += $2; tm[t] += $3
		all += $2; allm += $3
	}
	# The three files that read the downloads of a server, its messages and the
	# temporary entities in them have a row, and a floor, of their own: the
	# floor of src/client/** may lag by more than all the covered lines of one.
	$1 ~ /^src\/client\/cl_(download|parse|tempentities)\.c$/ { own[++o] = $1; ol[o] = $2; om[o] = $3 }
	function pct(l, m) { return l ? 100 * (l - m) / l : 0 }
	END {
		printf "  %-28s %8s %8s %8s\n", "directory", "lines", "covered", "percent"
		n = 0
		for (d in lines) keys[n++] = d
		for (i = 0; i < n; i++)
			for (j = i + 1; j < n; j++)
				if (keys[j] < keys[i]) { s = keys[i]; keys[i] = keys[j]; keys[j] = s }
		for (i = 0; i < n; i++)
			printf "  %-28s %8d %8d %7.2f%%\n", keys[i], lines[keys[i]], lines[keys[i]] - missed[keys[i]], pct(lines[keys[i]], missed[keys[i]])
		print "  by top-level directory:"
		n = 0
		for (d in tl) tk[n++] = d
		for (i = 0; i < n; i++)
			for (j = i + 1; j < n; j++)
				if (tk[j] < tk[i]) { s = tk[i]; tk[i] = tk[j]; tk[j] = s }
		for (i = 0; i < n; i++)
			printf "  %-28s %8d %8d %7.2f%%\n", tk[i] "/**", tl[tk[i]], tl[tk[i]] - tm[tk[i]], pct(tl[tk[i]], tm[tk[i]])
		for (i = 1; i <= o; i++)
			printf "  %-28s %8d %8d %7.2f%%\n", own[i], ol[i], ol[i] - om[i], pct(ol[i], om[i])
		printf "  %-28s %8d %8d %7.2f%%\n", "TOTAL", all, all - allm, pct(all, allm)
	}' "$1"
}

echo
echo "Line coverage of the code linked into the unit-test binary ($tool):"
report "$summary" | tee "$outdir/profiles/report.txt"

sh scripts/coverage-check.sh "$floorfile" "$tool" "$outdir/profiles/report.txt"
