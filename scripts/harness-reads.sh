#!/bin/sh
# The reads of the harness self-tests under doc/ and docs/, proven (FIX249).
#
# Two hand-kept tables say which files under doc/ and docs/ a check reads:
# the "harness <check> <glob>" lines of tests/ci-map.txt (a change to a
# file a check reads must select it) and merge.allowedDrift of
# .claude/dev-loop.json (paths no check reads, so main may drift there under
# a gated lane, FIX233). This runs each harness check of the map under
# sandbox-exec (macOS's, no other tool) with a profile that denies reading
# any file or directory under doc/ and docs/ of this tree, except the paths
# the map's harness lines declare for that check, and then reads the
# kernel's sandbox reports for the run's time window (log show). A denied
# read is reported even when the check swallowed the error, so:
#   - a check that reads an undeclared file under doc/ or docs/ fails here,
#     with the path, whatever its own status;
#   - a check that fails under the sandbox fails here too (with its log);
#   - a path the map declares for a check and merge.allowedDrift also
#     admits fails before any run: the two tables would disagree.
# Every run first proves the reporting (the plant, a positive control): a
# scratch script that reads docs/plans/metal-shim-design.md and swallows
# the error must be reported under the profile of check-bench-entry.sh
# (which declares no doc path) and must not be under that of
# check-require-guards.sh (which declares it). If the planted read is not
# seen, or log show fails, nothing is run and the run fails: a run can
# never say ok without having just seen a planted undeclared read. With
# --plant alone, only the plant runs.
#
# Usage: scripts/harness-reads.sh [--plant] [<check>...]
#   with no check, every harness check of tests/ci-map.txt, one at a time
#   (the reports carry a pid, not a check, so runs never overlap).
# HARNESS_READS_WALL bounds each run (seconds, default 3600); the checks'
# own variables (CHECK_<NAME>_MUTANTS and so on) pass through.
# HARNESS_READS_MAP names another copy of the map to take the declared
# paths from (an older map, to show a read it left out); the checks
# themselves always run on this tree.
#
# A sandboxed process cannot run a setuid tool: /bin/ps fails with
# "Operation not permitted". check-require-guards.sh runs no ps and is
# proven whole; the checks that watch processes with ps (check-bench-entry,
# check-gate-parallel, check-bounded-run, check-bench and
# check-metalfx-report) fail under the sandbox, so their runs show only the
# reads of the parts that ran (docs/runbook/FIX249.md).
#
# Not seen: a dependency that only stats a file ([ -f doc/x ], ls of one
# name): the profile denies file-read-data, the contents and a directory's
# listing, not file-read-metadata (FIX278 owns widening that). Nor a
# read through git's object store (git show, git archive) and a
# read of a copy made outside the tree; a copy made from the tree is a read
# and is seen. Reads are matched on the path the kernel reports, so a link
# into the tree (check-require-guards' scratch trees) counts as the tree.
set -eu
cd "$(dirname "$0")/.."
root=$(pwd -P)
me=harness-reads
export LC_ALL=C

wall=${HARNESS_READS_WALL:-3600}
case $wall in '' | *[!0-9]*) echo "$me: HARNESS_READS_WALL is a number of seconds" >&2; exit 2 ;; esac
for _t in sandbox-exec log ruby perl; do
	command -v "$_t" > /dev/null 2>&1 || { echo "$me: $_t is not on PATH (macOS ships it); nothing was run" >&2; exit 2; }
done

plant=""
if [ "${1:-}" = --plant ]; then plant=1; shift; fi

map=${HARNESS_READS_MAP:-tests/ci-map.txt}
[ -f "$map" ] || { echo "$me: $map is missing" >&2; exit 2; }
cfg=.claude/dev-loop.json
tmp=$(mktemp -d "${TMPDIR:-/tmp}/harness-reads.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM

fail=0
bad() { echo "$me: $*"; fail=1; }

# The checks and the doc paths each declares.
awk '$1 == "harness" { print $2 }' "$map" | sort -u > "${tmp:?}/checks"
[ -s "${tmp:?}/checks" ] || { echo "$me: $map names no harness check"; exit 1; }
declared() { # declared <check>: its harness globs under doc/ or docs/
	awk -v c="$1" '$1 == "harness" && $2 == c && ($3 ~ /^[dD][oO][cC][sS]?\//) { print $3 }' "$map"
}

# merge.allowedDrift, read as JSON.
ruby --disable-gems -rjson -e '
	d = JSON.parse(File.read(ARGV[0]))
	a = (d["merge"] || {})["allowedDrift"]
	abort "no merge.allowedDrift list" unless a.is_a?(Array)
	a.each { |g| puts g }
' "$cfg" > "${tmp:?}/drift" || { echo "$me: $cfg: cannot read merge.allowedDrift"; exit 1; }

# A declared path that the drift list admits: the tables disagree. The
# match is the merge guard's own, a shell case pattern over the path.
# The declared paths are read a line at a time, never word-split or
# globbed against the tree.
while IFS= read -r _c; do
	declared "$_c" > "${tmp:?}/decl"
	while IFS= read -r _p; do
		while IFS= read -r _g; do
			# shellcheck disable=SC2254 # the glob is the pattern
			case $_p in $_g) bad "$map declares $_p for $_c, and merge.allowedDrift admits it ($_g)" ;; esac
		done < "${tmp:?}/drift"
	done < "${tmp:?}/decl"
done < "${tmp:?}/checks"

# glob <glob>: the same set as an extended regular expression ("*" crosses
# "/", as in the map and the merge guard).
glob() {
	printf '%s\n' "$1" | sed -e 's/[.+(){}|^$\\]/\\&/g' -e 's/\*/.*/g' -e 's/?/./g' -e 's/\[!/[^/g'
}
rroot=$(printf '%s\n' "$root" | sed -e 's/[.+(){}|^$\\*?[]/\\&/g')
# sbstr <text>: <text> as the body of an SBPL string literal ("..."):
# each backslash and double quote escaped. A raw #"..." literal cannot
# hold a double quote at all, so the profile uses plain strings.
sbstr() {
	printf '%s\n' "$1" | sed -e 's/[\\"]/\\&/g'
}

# profile <check> <file>: every read of data under doc/ and docs/ denied
# (a file's contents, a directory's listing), the check's declared paths
# allowed; everything else allowed.
profile() {
	{
		echo '(version 1)'
		echo '(allow default)'
		printf '(deny file-read-data (regex "%s"))\n' "$(sbstr "^$rroot/[dD][oO][cC][sS]?(/|\$)")"
		declared "$1" > "${tmp:?}/decl"
		while IFS= read -r _p; do
			printf '(allow file-read-data (regex "%s"))\n' "$(sbstr "^$rroot/$(glob "$_p")\$")"
		done < "${tmp:?}/decl"
	} > "${2:?}"
}

# reports <start> <file>: the sandbox's read denials under doc/ and docs/
# of this tree since <start>, one path a line.
# A log show that fails ends the whole run (status 2): with no reports, no
# read could be seen.
reports() {
	sleep 2 # the kernel's reports reach the log store a moment later
	_ls=0
	log show --start "$1" --style compact \
		--predicate "eventMessage CONTAINS \"deny\" AND eventMessage CONTAINS \"$root/\"" \
		> "${tmp:?}/log.out" 2> "${tmp:?}/log.err" || _ls=$?
	if [ "$_ls" -ne 0 ]; then
		sed 's/^/  log: /' "${tmp:?}/log.err" | tail -n 5
		echo "$me: log show failed (status $_ls): the sandbox reports cannot be read, so no read can be seen; FAILED" >&2
		exit 2
	fi
	awk -v r="$root/" '
			/Sandbox: .* deny\([0-9]+\) file-read/ {
				p = $0
				sub(/.* deny\([0-9]+\) file-read[a-z-]* /, "", p)
				if (substr(p, 1, length(r)) != r) next
				q = tolower(substr(p, length(r) + 1))
				if (q ~ /^docs?(\/|$)/) print p
			}' "${tmp:?}/log.out" |
		sort -u > "${2:?}"
}

# confined <name> <profile> <command>...: the command's status under the
# profile, bounded; its output in $tmp/<name>.log, its denials in
# $tmp/<name>.denied.
confined() {
	_n=$1 _pr=$2
	shift 2
	_start=$(date '+%Y-%m-%d %H:%M:%S')
	_s=0
	sandbox-exec -f "$_pr" perl -e 'alarm shift @ARGV; exec @ARGV or exit 127' "$wall" "$@" \
		> "${tmp:?}/$_n.log" 2>&1 < /dev/null || _s=$?
	reports "$_start" "${tmp:?}/$_n.denied"
	return "$_s"
}

# The plant, in every run, before any check.
{
	printf '#!/bin/sh\ncat %s/docs/plans/metal-shim-design.md > /dev/null 2>&1 || :\nexit 0\n' "$root" > "${tmp:?}/plant.sh"
	chmod +x "${tmp:?}/plant.sh"
	profile check-bench-entry.sh "${tmp:?}/p.plant-undeclared"
	profile check-require-guards.sh "${tmp:?}/p.plant-declared"
	_s=0; confined plant-undeclared "${tmp:?}/p.plant-undeclared" "${tmp:?}/plant.sh" || _s=$?
	if grep -qx "$root/docs/plans/metal-shim-design.md" "${tmp:?}/plant-undeclared.denied"; then
		echo "$me: plant: an undeclared read swallowed by its script (status $_s) is reported"
	else
		echo "$me: plant: the undeclared read of docs/plans/metal-shim-design.md is not reported (status $_s): the sandbox reports are not visible here, so no check can be proven; nothing was run; FAILED" >&2
		exit 1
	fi
	_s=0; confined plant-declared "${tmp:?}/p.plant-declared" "${tmp:?}/plant.sh" || _s=$?
	if [ -s "${tmp:?}/plant-declared.denied" ]; then
		sed 's/^/  denied: /' "${tmp:?}/plant-declared.denied"
		bad "plant: the same read under a profile that declares it is reported"
	else
		echo "$me: plant: the same read, declared for check-require-guards.sh, is not reported"
	fi
}

if [ $# -eq 0 ] && [ -z "$plant" ]; then
	set -f # check names, never globbed against the tree
	# shellcheck disable=SC2046 # one check name a line, split on purpose
	set -- $(cat "${tmp:?}/checks")
	set +f
fi
for _c; do
	grep -qx "$_c" "${tmp:?}/checks" || { bad "$_c is no harness check of $map"; continue; }
	profile "$_c" "${tmp:?}/p.$_c"
	_t0=$(date +%s)
	_s=0; confined "$_c" "${tmp:?}/p.$_c" "tests/$_c" || _s=$?
	_t1=$(date +%s)
	_d=$(declared "$_c" | tr '\n' ' ')
	if [ -s "${tmp:?}/$_c.denied" ]; then
		sed 's/^/  undeclared read: /' "${tmp:?}/$_c.denied"
		bad "$_c read under doc/ or docs/ outside what $map declares for it (${_d:-nothing})"
	fi
	if [ "$_s" -ne 0 ]; then
		tail -n 15 "${tmp:?}/$_c.log"
		bad "$_c failed under the sandbox (status $_s)"
	fi
	echo "$me: $_c: status $_s, $(wc -l < "${tmp:?}/$_c.denied" | tr -d ' ') undeclared reads, declared: ${_d:-none} ($((_t1 - _t0))s)"
done

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok"
