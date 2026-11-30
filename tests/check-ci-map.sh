#!/bin/bash
# Invariant (TASK211): the invariants job of .github/workflows/macos.yml runs
# as a matrix of three groups, fast, harness and ios, and a pull request
# still runs every check its change can affect. scripts/ci-checks.sh runs a
# group's checks; scripts/ci-select.sh chooses them from tests/ci-map.txt.
#
# (a) The map. Every tests/check-*.sh is in the map (a "fast", "harness" or
#     "ios" line) or in tests/ci-local-only.txt, so a new check in neither
#     group fails here. Every check the map names exists, is in
#     tests/ci-checks.txt and not in tests/ci-local-only.txt, and is in one
#     group; every name of tests/ci-checks.txt is in the map. The harness
#     group holds at least check-metalfx-report, check-bench,
#     check-bounded-run, check-gate-parallel, check-require-guards and
#     check-bench-entry; the ios group is check-ios.sh alone. The selector
#     reads the map without an error.
# (b) The workflows. macos.yml runs on a push to main, on a pull request and
#     on a schedule; its invariants_macos job has the matrix group [fast,
#     harness, ios], with no include or exclude and fail-fast false, and the
#     step that runs scripts/ci-checks.sh sets CI_CHECKS_GROUP to the matrix
#     group. macos.yml and codeql.yml have the concurrency group below, with
#     cancel-in-progress true: a push to main shares one group, so a newer
#     push cancels the older main run; a pull request has a group of its own
#     number, so only its own newer push cancels it; any other run (the
#     schedule) has a group of its own run id. The committed ruleset
#     requires the three matrix jobs by name. Read with ruby's yaml, as
#     tests/check-workflow-pins.sh reads the workflows.
# (c) The selector, run on lists of changed paths (NUL-ended, as git diff
#     -z writes them): a path no map entry accounts for, a change to the
#     map, the selector, scripts/ci-checks.sh, the two lists or .github/
#     (even when a map says such a path is "product"), a harness check's own
#     file, an empty list and a list not ended by a NUL all run every
#     harness check; a Markdown file at the top runs none; a change under
#     src/client/refresh/metal/ runs the harness checks whose globs match
#     it; names with blanks, a newline, a leading "-" or glob characters
#     are each one path; letter case does not hide a path. The docs-only
#     rule (TASK248), on a map with a known docs set: a docs-only list
#     makes group docs print docs-only and fast and ios print only the
#     checks whose reads globs match a path (fast also a check the map does
#     not name); a path outside the set, a name with a newline, no list, an
#     empty list, one not ended by a NUL, a fixed path or scripts/test.sh
#     (even when the map calls it docs) and a path of an all glob print
#     every and run every fast and ios check; a reads line for a harness
#     check is refused. On the real map, each doc a check reads (the cvar
#     and command docs that check-cvar-docs compares with the source among
#     them) runs that check, and no docs-only change runs check-ref-metal.
# (d) scripts/ci-checks.sh --select, in a scratch git repository with a
#     merge commit as a pull request checkout is: the harness group reads
#     HEAD^1..HEAD, a push or a HEAD that is not a merge commit runs every
#     harness check, and a selector that fails or prints a name it was not
#     given runs every check of tests/ci-checks.txt. Then two runs through
#     scripts/gate-checks.sh on stub checks (a push, and the pull request)
#     pass, with the long checks named first. A docs-only pull request runs
#     in fast the checks the selector chooses for its paths, in ios none
#     (and that job passes), in harness the checks of its globs; a push runs
#     every fast check; a selector that prints nothing, or fails for ios,
#     runs every check of the list.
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
#     GATE_ALL=1, no origin/main, no merge base, a git error, a change for
#     which the selector chooses no harness check, a selector that fails or
#     prints a name it was not given, a name twice or none, and an empty or
#     missing map run every check, on one line that says why, and both
#     makes. A docs-only change (a committed and an untracked doc) runs the
#     checks the selector chooses for fast, ios and harness and those the
#     map does not name, runs no make, and says so on one line that names
#     each check left out; with GATE_ALL=1 or a source path beside it, or a
#     selector that fails or prints a stranger, garbage or no check for it,
#     every check and both makes run.
# Then each mutant below must be refused by (a) to (e).
#
# Needs bash, awk, git and ruby (its yaml).
# Usage: tests/check-ci-map.sh
set -u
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

MAP=tests/ci-map.txt
SEL=scripts/ci-select.sh
REQ_HARNESS="check-metalfx-report.sh check-bench.sh check-bounded-run.sh check-gate-parallel.sh check-require-guards.sh check-bench-entry.sh"
# the one concurrency group of both workflows
GROUP="\${{ github.workflow }}-\${{ github.event_name == 'push' && 'main' || github.event.pull_request.number || github.run_id }}"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ci-map.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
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

# mapped <map>: "<group> <check>" for every fast, harness and ios line
mapped() {
	awk '
		{
			sub(/#.*/, "")
			if (($1 == "fast" || $1 == "ios" || $1 == "harness") && $2 != "")
				print $1, $2
		}' "$1" | sort -u
}

# ---- (a) and (b): static_ok <root> ----------------------------------------
wf_prog='
begin
  require "yaml"
rescue LoadError
  puts "ruby cannot load its yaml library; nothing was checked"
  exit 3
end
GROUP = ARGV[0]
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
  err(f + ": concurrency cancel-in-progress is not true") unless c["cancel-in-progress"] == true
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
  err(mac + ": invariants_macos: the matrix group is not [fast, harness, ios]") unless m["group"] == ["fast", "harness", "ios"]
  err(mac + ": invariants_macos: the matrix has other keys than group") unless m.keys.map(&:to_s) == ["group"]
  err(mac + ": invariants_macos: fail-fast is not false") unless st["fail-fast"] == false
  steps = job["steps"].is_a?(Array) ? job["steps"] : []
  run = steps.select { |x| map(x)["run"].is_a?(String) && x["run"].strip == "scripts/ci-checks.sh" }
  if run.length != 1
    err(mac + ": invariants_macos: not one step whose run is scripts/ci-checks.sh")
  else
    v = map(run[0]["env"])["CI_CHECKS_GROUP"]
    err(mac + ": invariants_macos: CI_CHECKS_GROUP is not ${{ matrix.group }}") unless v.is_a?(String) && v.strip == "${{ matrix.group }}"
  end
end
conc(load(ARGV[2]), ARGV[2])
exit($bad ? 1 : 0)
'

static_ok() {
	local r=$1 m=$1/$MAP n g c st
	if [ ! -f "$m" ]; then
		echo "$MAP is missing: no check is in a group"
		return 1
	fi
	local sf=0
	names "$r/tests/ci-checks.txt" ci > "$tmp/s.ci"
	names "$r/tests/ci-local-only.txt" local > "$tmp/s.lo"
	mapped "$m" > "$tmp/s.map"
	# the selector reads the map
	# shellcheck disable=SC2046 # the names have no blank
	if ! bash "$r/$SEL" "$m" ios - $(cat "$tmp/s.ci") > /dev/null 2> "$tmp/s.err"; then
		sed 's/^/the selector refuses the map: /' "$tmp/s.err"
		sf=1
	fi
	for c in "$r"/tests/check-*.sh; do
		n=${c##*/}
		if ! grep -qxF "$n" "$tmp/s.lo" && ! awk -v n="$n" '$2 == n { f = 1 } END { exit !f }' "$tmp/s.map"; then
			echo "tests/$n is in neither group: no fast, harness or ios line of $MAP, and not in tests/ci-local-only.txt"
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
	if [ "$(awk '$1 == "ios" { print $2 }' "$tmp/s.map")" != check-ios.sh ]; then
		echo "the ios group of $MAP is not check-ios.sh alone"
		sf=1
	fi
	# (b)
	if ! command -v ruby > /dev/null 2>&1; then
		echo "no ruby on PATH (its yaml reads the workflows); nothing was checked"
		sf=1
	else
		st=0
		ruby --disable-gems -e "$wf_prog" -- "$GROUP" "$r/.github/workflows/macos.yml" "$r/.github/workflows/codeql.yml" || st=$?
		[ "$st" -eq 0 ] || sf=1
	fi
	for g in fast harness ios; do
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

# expect <label> <want> <got>
expect() {
	if [ "$3" != "$2" ]; then
		printf 'case %s: want [%s], got [%s]\n' "$1" "$2" "$3"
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
	expect docs "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" src/client/refresh/metal/metal_rt.m src/client/refresh/metal/header/local.h
	expect metal "check-require-guards.sh" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" src/client/refresh/metal/metal_rt.m zz-unmapped/new.txt
	expect unmapped "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	paths "$l" .gitattributes
	expect unmapped-top "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
	local p
	for p in .github/workflows/macos.yml tests/ci-map.txt tests/ci-checks.txt tests/ci-local-only.txt scripts/ci-checks.sh scripts/ci-select.sh; do
		paths "$l" README.md "$p"
		expect "fixed:$p" "$HALL" "$(sel "$s" "$tmp/m.product" harness "$l")" || cf=1
	done
	paths "$l" .GitHub/workflows/x.yml
	expect fixed-case "$HALL" "$(sel "$s" "$tmp/m.product" harness "$l")" || cf=1
	for p in tests/check-bench.sh tests/check-metalfx-report.sh scripts/bench/core/common.sh scripts/gate-checks.sh; do
		paths "$l" "$p"
		expect "harness-script:$p" "$HALL" "$(sel "$s" "$m" harness "$l")" || cf=1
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
	# fast: every candidate that is neither harness nor ios, a name the map
	# does not have included
	local want="" n
	for n in $CI_NAMES check-zz-new.sh; do
		grep -qxF "harness $n" "$tmp/root.map" || [ "$n" = check-ios.sh ] || want="$want $n"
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
	docs_cases "$s" "$m" "${want# }" || cf=1
	return $cf
}

# self <selector> <map> <group> <changed>: the selector's output on one
# line, for the candidates of the list and check-zz-new.sh (a check the map
# does not name)
self() {
	local o
	# shellcheck disable=SC2086 # the names have no blank
	o=$(bash "$1" "$2" "$3" "$4" $CI_NAMES check-zz-new.sh 2> /dev/null) || { printf 'STATUS%s' "$?"; return; }
	printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//'
}
# inorder <words>: the names of the list that are among <words>, in the
# list's order
inorder() {
	local n o=""
	for n in $CI_NAMES; do
		case " $1 " in *" $n "*) o="$o $n" ;; esac
	done
	printf '%s' "${o# }"
}

# docs_cases <selector> <map> <every fast check>: the docs-only rule
# (TASK248); prints the failures
docs_cases() {
	local s=$1 m=$2 fall=$3 cf=0 l=$tmp/l p o n
	# a map whose docs set and reads lines are known here
	grep -v -E '^[[:space:]]*(docs|reads)[[:space:]]' "$m" > "$tmp/m.docs"
	printf '%s\n' 'docs doc/*.md' 'docs docs/*.md' 'docs README.md' \
		'reads check-doc-links.sh doc/*' 'reads check-doc-links.sh docs/*' \
		'reads check-doc-links.sh README.md' 'reads check-cvar-docs.sh doc/040_cvarlist.md' \
		'reads check-ios.sh docs/ios.md' >> "$tmp/m.docs"
	# the same with the fixed paths and an all glob in the docs set: the
	# selector's own rule must refuse them whatever the map says
	cp "$tmp/m.docs" "$tmp/m.wide"
	printf '%s\n' 'docs tests/*' 'docs scripts/*' 'docs .github/*' >> "$tmp/m.wide"
	# docs-only: only the checks that read a changed path, and the check
	# the map does not name
	paths "$l" README.md
	expect docs-top docs-only "$(self "$s" "$tmp/m.docs" docs "$l")" || cf=1
	expect docs-top:fast "$(inorder check-doc-links.sh) check-zz-new.sh" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	expect docs-top:ios "" "$(self "$s" "$tmp/m.docs" ios "$l")" || cf=1
	expect docs-top:harness "" "$(self "$s" "$tmp/m.docs" harness "$l")" || cf=1
	paths "$l" README.md doc/040_cvarlist.md
	expect docs-cvar:fast "$(inorder 'check-doc-links.sh check-cvar-docs.sh') check-zz-new.sh" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	paths "$l" docs/ios.md
	expect docs-ios:ios check-ios.sh "$(self "$s" "$tmp/m.docs" ios "$l")" || cf=1
	expect docs-ios:fast "$(inorder check-doc-links.sh) check-zz-new.sh" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	# letter case does not take a path out of the docs set
	paths "$l" ReadMe.MD
	expect docs-case docs-only "$(self "$s" "$tmp/m.docs" docs "$l")" || cf=1
	# any doubt runs every fast and ios check: one path outside the docs
	# set (a source file, a file of another kind under docs/), a name with
	# a newline whose second line alone would be docs, no list, an empty
	# list and one not ended by a NUL
	paths "$l" README.md src/a.c
	expect docs-mixed every "$(self "$s" "$tmp/m.docs" docs "$l")" || cf=1
	expect docs-mixed:fast "$fall" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	expect docs-mixed:ios check-ios.sh "$(self "$s" "$tmp/m.docs" ios "$l")" || cf=1
	paths "$l" README.md docs/x.yml
	expect docs-other-kind:fast "$fall" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	paths "$l" "src/x
README.md"
	expect docs-newline:fast "$fall" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	expect docs-none every "$(self "$s" "$tmp/m.docs" docs -)" || cf=1
	expect docs-none:fast "$fall" "$(self "$s" "$tmp/m.docs" fast -)" || cf=1
	paths "$l"
	expect docs-empty every "$(self "$s" "$tmp/m.docs" docs "$l")" || cf=1
	expect docs-empty:fast "$fall" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	printf 'README.md\0doc/a.md' > "$l"
	expect docs-unterminated every "$(self "$s" "$tmp/m.docs" docs "$l")" || cf=1
	expect docs-unterminated:fast "$fall" "$(self "$s" "$tmp/m.docs" fast "$l")" || cf=1
	# the selector, the map, the two lists, scripts/test.sh and .github/
	# are never docs, whatever the map says; nor is a path of an all glob
	for p in tests/ci-map.txt tests/ci-checks.txt tests/ci-local-only.txt scripts/ci-checks.sh scripts/ci-select.sh scripts/test.sh .github/x.md .GitHub/x.md scripts/gate-checks.sh; do
		paths "$l" README.md "$p"
		expect "docs-fixed:$p" every "$(self "$s" "$tmp/m.wide" docs "$l")" || cf=1
		expect "docs-fixed:$p:fast" "$fall" "$(self "$s" "$tmp/m.wide" fast "$l")" || cf=1
	done
	# a reads line must name a fast or ios check
	cp "$tmp/m.docs" "$tmp/m.bad"
	echo 'reads check-bench.sh doc/*' >> "$tmp/m.bad"
	expect docs-reads-harness STATUS2 "$(self "$s" "$tmp/m.bad" fast -)" || cf=1
	cp "$tmp/m.docs" "$tmp/m.bad"
	echo 'docs *' >> "$tmp/m.bad"
	expect docs-star STATUS2 "$(self "$s" "$tmp/m.bad" docs -)" || cf=1
	# the real map: every check that reads a doc of the docs set runs when
	# it changes, a check that compares a doc against the code among them;
	# and check-no-tracked-memory.sh for every docs glob, since the changed
	# path list has no mode and a docs path may have become a gitlink
	for p in 'doc/040_cvarlist.md check-cvar-docs.sh check-rt-variations.sh' \
		'doc/050_commands.md check-cvar-docs.sh' 'CLAUDE.md check-memory-rules.sh' \
		'docs/runbook/TASK1.md check-runbook-headings.sh check-runbook-index.sh' \
		'docs/plans/metal-port-harness.md check-runbook-index.sh' \
		'docs/DEPENDENCIES.md check-vendored.sh' 'docs/plans/metal-shim-design.md check-metal-shim.sh' \
		'README.md check-removed-deps.sh' 'docs/plans/x.md check-no-tracked-memory.sh' \
		'doc/x.md check-no-tracked-memory.sh' \
		'README.md check-no-tracked-memory.sh' 'CLAUDE.md check-no-tracked-memory.sh' \
		'AGENTS.md check-no-tracked-memory.sh' 'FORK.md check-no-tracked-memory.sh'; do
		set -f
		# shellcheck disable=SC2086 # a path and names, no blank in any
		set -- $p
		set +f
		paths "$l" "$1"
		shift
		expect "docs-real:$1" docs-only "$(self "$s" "$m" docs "$l")" || cf=1
		o=" $(self "$s" "$m" fast "$l") "
		for n in check-doc-links.sh "$@"; do
			case $o in *" $n "*) ;; *) echo "case docs-real: $n does not run when $(tr '\0' ' ' < "$l")changes"; cf=1 ;; esac
		done
		case $o in *" check-ref-metal.sh "*) echo "case docs-real: a docs-only change runs check-ref-metal.sh"; cf=1 ;; esac
	done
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
	cp scripts/lib/supervise.sh scripts/lib/supervise.c "$d/scripts/lib/"
	cp tests/ci-checks.txt "$MAP" "$d/tests/"
	for n in $CI_NAMES; do
		printf '#!/bin/sh\nexit 0\n' > "$d/tests/$n"
		chmod +x "$d/tests/$n"
	done
	chmod +x "$d/scripts/ci-checks.sh"
	echo base > "$d/README.md"
	g "$d" init -q -b main && g "$d" add -A && g "$d" commit -q -m base &&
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
	o=$(cd "$1" && env GITHUB_EVENT_NAME="$2" CI_CHECKS_GROUP="$3" sh scripts/ci-checks.sh --select 2> /dev/null) ||
		{ printf 'STATUS%s' "$?"; return; }
	printf '%s' "$o" | tr '\n' ' ' | sed 's/ $//'
}

# e2e_cases <ci-checks.sh> <ci-select.sh>: every case of (d)
e2e_cases() {
	local d=$tmp/e2e cf=0 all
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
	# for fast: every check of the list
	cp "$d/scripts/ci-select.sh" "$tmp/sel.keep"
	printf '#!/bin/bash\nexit 1\n' > "$d/scripts/ci-select.sh"
	expect sel-fails "$all" "$(cs "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\necho check-nope.sh\n' > "$d/scripts/ci-select.sh"
	expect sel-stranger "$all" "$(cs "$d" pull_request harness)" || cf=1
	printf '#!/bin/bash\nexit 0\n' > "$d/scripts/ci-select.sh"
	expect sel-none-fast "$all" "$(cs "$d" pull_request fast)" || cf=1
	cp "$tmp/sel.keep" "$d/scripts/ci-select.sh"
	# a run through the scheduler, the long checks named first
	local o n
	o=$(cd "$d" && env GITHUB_EVENT_NAME=push CI_CHECKS_GROUP=harness GATE_JOBS=2 sh scripts/ci-checks.sh 2>&1) ||
		{ printf '%s\n' "$o" | tail -n 3; echo "case run-harness: the run failed"; cf=1; }
	n=$(printf '%s\n' $HALL | wc -l | tr -d ' ')
	case $o in
		*"gate: checks: all $n passed"*) ;;
		*) echo "case run-harness: no 'all $n passed' line"; cf=1 ;;
	esac
	o=$(cd "$d" && env GITHUB_EVENT_NAME=pull_request CI_CHECKS_GROUP=harness GATE_JOBS=2 sh scripts/ci-checks.sh 2>&1) ||
		{ printf '%s\n' "$o" | tail -n 3; echo "case run-pr: the run failed"; cf=1; }
	case $o in
		*"gate: checks: all 1 passed"*) ;;
		*) echo "case run-pr: no 'all 1 passed' line"; cf=1 ;;
	esac
	# a docs-only pull request (TASK248): main merges a branch that changes
	# README.md and adds docs/runbook/X.md. fast runs the checks the selector
	# chooses for those paths, fewer than every fast check; ios runs none,
	# and its job passes; harness is chosen by its globs; a push runs every
	# fast check. A selector that prints nothing for docs and ios: every
	# check of the list.
	local dl=$tmp/e2e.dl fall fdoc
	g "$d" checkout -q -b doc main && echo z >> "$d/README.md" && mkdir -p "$d/docs/runbook" &&
		echo z > "$d/docs/runbook/X.md" && g "$d" add -A && g "$d" commit -q -m doc &&
		g "$d" checkout -q -b docpr main && g "$d" merge -q --no-ff -m merge doc ||
		{ echo "case docs-pr: cannot make the merge"; return 1; }
	paths "$dl" README.md docs/runbook/X.md
	# shellcheck disable=SC2086 # the names have no blank
	fdoc=$(bash "$2" "$MAP" fast "$dl" $CI_NAMES 2> /dev/null | tr '\n' ' ' | sed 's/ $//')
	# shellcheck disable=SC2086
	fall=$(bash "$2" "$MAP" fast - $CI_NAMES 2> /dev/null | tr '\n' ' ' | sed 's/ $//')
	if [ -z "$fdoc" ] || [ "$fdoc" = "$fall" ]; then
		echo "case docs-pr: the selector chooses [$fdoc] for a docs-only change"
		cf=1
	fi
	expect docs-pr:fast "$fdoc" "$(cs "$d" pull_request fast)" || cf=1
	expect docs-pr:ios "" "$(cs "$d" pull_request ios)" || cf=1
	expect docs-pr:harness check-require-guards.sh "$(cs "$d" pull_request harness)" || cf=1
	expect docs-pr:push "$fall" "$(cs "$d" push fast)" || cf=1
	o=$(cd "$d" && env GITHUB_EVENT_NAME=pull_request CI_CHECKS_GROUP=ios GATE_JOBS=2 sh scripts/ci-checks.sh 2>&1) ||
		{ printf '%s\n' "$o" | tail -n 3; echo "case docs-pr-run: the ios job failed"; cf=1; }
	case $o in
		*"ios: no check of this group reads a path this change touches"*) ;;
		*) echo "case docs-pr-run: no 'no check of this group' line: $(printf '%s' "$o" | tr '\n' ' ')"; cf=1 ;;
	esac
	printf '#!/bin/bash\nexit 0\n' > "$d/scripts/ci-select.sh"
	expect docs-pr:sel-none-ios "$all" "$(cs "$d" pull_request ios)" || cf=1
	printf '#!/bin/bash\n[ "$2" != docs ] || { echo docs-only; exit 0; }\nexit 2\n' > "$d/scripts/ci-select.sh"
	expect docs-pr:sel-fails-ios "$all" "$(cs "$d" pull_request ios)" || cf=1
	cp "$tmp/sel.keep" "$d/scripts/ci-select.sh"
	g "$d" checkout -q main
	return $cf
}

if ! command -v git > /dev/null 2>&1; then
	bad "no git on PATH; the end-to-end cases were not run"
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
# a make that does nothing and records that it ran
printf '#!/bin/sh\necho "$*" >> "$GATE_REC.make"\nexit 0\n' > "$tmp/gbin/make"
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
	for t; do printf '%s\n' "${t#tests/}"; done
} > "$GATE_REC"
EOF
chmod +x "$tmp/gbin/make" "$tmp/gitbad/git" "$tmp/gstub"

# minus <list> <words>: the words of <list> that are not in <words>, in order
minus() {
	local n o=""
	for n in $1; do
		case " $2 " in *" $n "*) ;; *) o="$o $n" ;; esac
	done
	printf '%s' "${o# }"
}

# gt_repo <dir> <test.sh>: the scratch repository of a case
gt_repo() {
	local d=$1 n
	rm -rf "${d:?}" "$d.rec" "$d.rec.make" "$d.out"
	mkdir -p "$d/scripts" "$d/tests" "$d/src"
	cp "$2" "$d/scripts/test.sh"
	cp "$SEL" "$d/scripts/ci-select.sh"
	cp "$MAP" "$d/tests/ci-map.txt"
	cp "$tmp/gstub" "$d/scripts/gate-checks.sh"
	for n in $GNAMES; do : > "$d/tests/$n"; done
	echo base > "$d/README.md"
	echo base > "$d/src/a.c"
	echo 'scratch/' > "$d/.gitignore"
	echo base > "$d/scripts/coverage.sh"
	g "$d" init -q -b main && g "$d" add -A && g "$d" commit -q -m base &&
		g "$d" update-ref refs/remotes/origin/main HEAD && g "$d" checkout -q -b work
}

# gt_run <dir> [<env>...]: runs that test.sh there; GR is what the scheduler
# was given (the checks on one line), GF its long checks, GS its serial
# checks, GI the
# GLOBIGNORE of its environment, GO the output, GM the make commands it ran
# (on one line, "" for none)
gt_run() {
	local d=$1 st=0
	shift
	mkdir -p "$tmp/gtd"
	(cd "$d" && env -u GATE_ALL -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN PATH="$tmp/gbin:$PATH" BENCH_LOCK=0 \
		TMPDIR="$tmp/gtd" GATE_REC="$d.rec" "$@" sh scripts/test.sh) > "$d.out" 2>&1 || st=$?
	GO=$(cat "$d.out")
	GM=""
	[ ! -f "$d.rec.make" ] || GM=$(tr '\n' ' ' < "$d.rec.make")
	if [ "$st" -ne 0 ] || [ ! -f "$d.rec" ]; then
		GR="STATUS$st" GF="" GS="" GI=""
		return
	fi
	GF=$(sed -n 's/^first //p' "$d.rec")
	GI=$(sed -n 's/^globignore //p' "$d.rec")
	GS=$(sed -n 's/^serial //p' "$d.rec")
	GR=$(grep -v -e '^first ' -e '^serial ' -e '^globignore ' "$d.rec" | tr '\n' ' ' | sed 's/ $//')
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
	gt_made "$1" || c=1
	gt_clean "$1" || c=1
	return $c
}

# gt_made <label>: the run built the two targets and ran make test
gt_made() {
	case $GM in
		*" server game "*" test "*) ;;
		*) echo "case $1: the builds or make test did not run: [$GM]"; return 1 ;;
	esac
}

# gt_docs <label> <dir> <left out>: a docs-only run (TASK248): it left out
# those checks and no other, ran neither make, and said so on one line that
# names the rule, each check left out, make test and GATE_ALL=1, and no
# scratch path
gt_docs() {
	local c=0 n line
	expect "$1" "$(minus "$GNAMES" "$3")" "$GR" || c=1
	expect "$1:first" "$(minus "$GFIRST" "$3")" "$GF" || c=1
	expect "$1:make" "" "$GM" || c=1
	line=$(printf '%s\n' "$GO" | grep '^test\.sh: a docs-only change')
	if [ "$(printf '%s\n' "$GO" | grep -c '^test\.sh: a docs-only change')" -ne 1 ]; then
		echo "case $1: not one 'a docs-only change' line: $(printf '%s' "$GO" | tr '\n' ' ')"
		c=1
	fi
	case $line in
		*"make test"*"GATE_ALL=1"*) ;;
		*) echo "case $1: the line names neither make test nor GATE_ALL=1: $line"; c=1 ;;
	esac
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
	if [ "$(printf '%s\n' "$GO" | grep -c "^test\\.sh: every check runs: .*$3")" -ne 1 ]; then
		echo "case $1: not one 'every check runs: ...$3' line: $(printf '%s' "$GO" | tr '\n' ' ')"
		c=1
	fi
	case $GO in *"$tmp"*) echo "case $1: the output holds a scratch path"; c=1 ;; esac
	gt_made "$1" || c=1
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
		mk name-blank && echo y > "$d/src/a b.c" || return 1
		gt_run "$d"
		gt_left name-blank "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	if want name-newline; then
		mk name-newline && echo y > "$d/src/x
.github" || return 1
		gt_run "$d"
		gt_left name-newline "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	if want name-dash; then
		mk name-dash && echo y > "$d/src/-n" && echo y > "$d/src/--output=.github" || return 1
		gt_run "$d"
		gt_left name-dash "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	# a harness path changed: every check
	if want harness-path; then
		mk harness-path && echo y > "$d/src/a.c" && echo '# y' >> "$d/tests/check-bench.sh" &&
			g "$d" commit -q -am harness || return 1
		gt_run "$d"
		# (the selector chooses every harness check: none is left out)
		expect harness-path "$GNAMES" "$GR" || cf=1
		expect harness-path:first "$GFIRST" "$GF" || cf=1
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
	if want product-only; then
		# the selector chooses no harness check for a path outside the docs
		# set: every check, as a selector that prints nothing never means none
		mk product-only && echo y > "$d/CHANGELOG" && g "$d" add CHANGELOG && g "$d" commit -q -m cl || return 1
		gt_run "$d"
		gt_all product-only "$d" "chose no harness check" || cf=1
	fi
	# a docs-only change (TASK248): the checks the selector chooses for each
	# group, as CI chooses them, every check the map does not name, and no
	# build; a committed doc and an untracked one
	local dl=$tmp/dl dkeep dskip grp
	paths "$dl" README.md docs/runbook/X.md
	# shellcheck disable=SC2086 # the names have no blank
	dkeep=$(for grp in fast ios harness; do bash "$SEL" "$MAP" "$grp" "$dl" $GNAMES 2> /dev/null || echo FAILED; done | tr '\n' ' ')
	dskip=$(minus "$GNAMES" "$dkeep")
	case " $dkeep " in *" FAILED "*) echo "case docs-only: the selector failed"; return 1 ;; esac
	case " $dkeep " in
		*" check-doc-links.sh "*" check-zz-local.sh "*) ;;
		*) echo "case docs-only: the selector keeps [$dkeep]"; return 1 ;;
	esac
	case " $dskip " in *" check-ref-metal.sh "*) ;; *) echo "case docs-only: the selector leaves out [$dskip]"; return 1 ;; esac
	if want docs-only; then
		mk docs-only && echo y > "$d/README.md" && g "$d" commit -q -am md && mkdir -p "$d/docs/runbook" &&
			echo y > "$d/docs/runbook/X.md" || return 1
		gt_run "$d"
		gt_docs docs-only "$d" "$dskip" || cf=1
	fi
	if want docs-gate-all; then
		mk docs-gate-all && echo y > "$d/README.md" && g "$d" commit -q -am md || return 1
		gt_run "$d" GATE_ALL=1
		gt_all docs-gate-all "$d" "GATE_ALL=1" || cf=1
	fi
	# one source path beside the doc: the harness rule alone, and the builds
	if want docs-mixed; then
		mk docs-mixed && echo y > "$d/README.md" && echo y > "$d/src/a.c" && g "$d" commit -q -am mixed || return 1
		gt_run "$d"
		gt_left docs-mixed "$d" "$(minus "$HALL" $rg)" || cf=1
	fi
	# a selector that, on a docs-only change, fails or prints neither word
	# for docs, or fails, prints a name it was not given or none for fast
	# and ios: every check. The stub is in origin/main, so the change is
	# README.md alone.
	local s
	for s in docs-fails docs-garbage fast-fails fast-stranger fast-none; do
		want "dsel-$s" || continue
		mk "dsel-$s" || return 1
		mv "$d/scripts/ci-select.sh" "$d/scripts/ci-select-real.sh"
		{
			printf '#!/bin/bash\n'
			case $s in
				docs-fails) printf '[ "$2" != docs ] || exit 2\n' ;;
				docs-garbage) printf '[ "$2" != docs ] || { echo docs-only; echo every; exit 0; }\n' ;;
				fast-fails) printf '[ "$2" != fast ] || exit 2\n' ;;
				fast-stranger) printf '[ "$2" != fast ] || { echo check-nope.sh; exit 0; }\n' ;;
				fast-none) printf 'case $2 in fast | ios) exit 0 ;; esac\n' ;;
			esac
			printf 'exec bash "${0%%/*}/ci-select-real.sh" "$@"\n'
		} > "$d/scripts/ci-select.sh"
		g "$d" add -A && g "$d" commit -q -m stub && g "$d" update-ref refs/remotes/origin/main HEAD &&
			echo y > "$d/README.md" && g "$d" commit -q -am md || return 1
		gt_run "$d"
		gt_all "dsel-$s" "$d" "the selector" || cf=1
	done
	# a selector that fails on the map, and one that on the changed paths
	# fails, prints a name it was not given, a name twice, or none
	for s in fails-map fails stranger twice none; do
		want "sel-$s" || continue
		mk "sel-$s" && echo y > "$d/src/a.c" && g "$d" commit -q -am src || return 1
		mv "$d/scripts/ci-select.sh" "$d/scripts/ci-select-real.sh"
		{
			printf '#!/bin/bash\n'
			[ "$s" = fails-map ] || printf '[ "$3" != - ] || exec bash "${0%%/*}/ci-select-real.sh" "$@"\n'
			# (the docs group is the real one's, so each stub reaches the
			# harness choice it is about: TASK248)
			[ "$s" = fails-map ] || printf '[ "$2" != docs ] || exec bash "${0%%/*}/ci-select-real.sh" "$@"\n'
			case $s in
				fails*) printf 'exit 2\n' ;;
				stranger) printf 'echo check-nope.sh\n' ;;
				twice) printf 'echo check-bench.sh\necho check-bench.sh\n' ;;
				none) printf 'exit 0\n' ;;
			esac
		} > "$d/scripts/ci-select.sh"
		gt_run "$d"
		gt_all "sel-$s" "$d" "the selector" || cf=1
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
mutants=0
# swap <file> <old line> <new line>: replaces the one line equal to <old>
swap() {
	awk -v o="$2" -v n="$3" '$0 == o { print n; c++; next } { print } END { exit c != 1 }' "$1" > "$1.new" &&
		mv "$1.new" "$1"
}
# tree <dir>: a copy of what static_ok reads
tree() {
	mkdir -p "$1/tests" "$1/scripts" "$1/.github/workflows" "$1/.github/rulesets"
	cp tests/check-*.sh tests/ci-checks.txt tests/ci-local-only.txt "$MAP" "$1/tests/"
	cp "$SEL" "$1/scripts/"
	cp .github/workflows/macos.yml .github/workflows/codeql.yml "$1/.github/workflows/"
	cp .github/rulesets/main-protect.json "$1/.github/rulesets/"
}
# refused <name> <part> <text>: the mutant in $tmp/mut is refused by the
# part, with <text> in what it prints
refused() {
	local o st=0
	mutants=$((mutants + 1))
	case $2 in
		static) o=$(static_ok "$tmp/mut" 2>&1) || st=1 ;;
		sel) o=$(sel_cases "$tmp/mut/$SEL" "$MAP" 2>&1) || st=1 ;;
		e2e) o=$(e2e_cases "$tmp/mut/scripts/ci-checks.sh" "$SEL" 2>&1) || st=1 ;;
	esac
	if [ "$st" -eq 0 ]; then
		bad "mutant $1 passed"
	else
		case $o in
			*"$3"*) ;;
			*) bad "mutant $1 refused, but not for '$3': $(printf '%s' "$o" | head -n 3 | tr '\n' ' ')" ;;
		esac
	fi
	rm -rf "${tmp:?}/mut"
}
# mut <file> <old> <new>: a tree copy with one line of <file> swapped
mut() {
	rm -rf "${tmp:?}/mut"
	tree "$tmp/mut"
	cp scripts/ci-checks.sh "$tmp/mut/scripts/"
	[ -z "${1-}" ] || swap "$tmp/mut/$1" "$2" "$3" || bad "mutant: no single line '$2' in $1"
}

# a fail-open selector: a path no entry accounts for runs nothing
mut "$SEL" '	if [ "$acc" != 1 ]; then' '	if false; then'
refused fail-open sel "case unmapped:"
# a check in neither group
mut "$MAP" 'fast check-doc-links.sh' ''
refused neither static "tests/check-doc-links.sh is in neither group"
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
# an empty list, and one not ended by a NUL, run nothing
mut "$SEL" 'if [ "$done_all" != 1 ] && [ "$np" -eq 0 ]; then' 'if false; then'
refused empty sel "case empty:"
mut "$SEL" 'if [ "$done_all" != 1 ] && [ -n "$p" ]; then' 'if false; then'
refused unterminated sel "case unterminated:"
# letter case
mut "$SEL" 'shopt -s nocasematch' ':'
refused case-fold sel "case fold:"
# ci-checks.sh: the wrong parent, and a fallback that runs nothing
mut scripts/ci-checks.sh "			git diff --no-renames --no-relative --name-only -z 'HEAD^1' HEAD > \"\$tmp/changed\" 2> /dev/null; then" "			git diff --no-renames --no-relative --name-only -z 'HEAD^2' HEAD > \"\$tmp/changed\" 2> /dev/null; then"
refused wrong-parent e2e "case pr-merge:"
mut scripts/ci-checks.sh '		for n in $cands; do set -- "$@" "tests/$n"; done' '		:'
refused fallback-none e2e "case sel-fails:"
mut scripts/ci-checks.sh '	case " $* " in *" tests/$n "*) first="$first${first:+ }$n" ;; esac' '	first="$first${first:+ }$n"'
refused first-unfiltered e2e "case run-pr:"
# the workflow: a group that cancels across events, a matrix without harness
mut .github/workflows/macos.yml "  group: $GROUP" '  group: ${{ github.workflow }}'
refused group-workflow static "macos.yml: the concurrency group"
mut .github/workflows/codeql.yml "  group: $GROUP" '  group: ${{ github.workflow }}-${{ github.event.pull_request.number || github.sha }}'
refused group-codeql static "codeql.yml: the concurrency group"
mut .github/workflows/macos.yml '        group: [fast, harness, ios]' '        group: [fast, ios]'
refused matrix static "the matrix group is not"
mut .github/workflows/macos.yml '        CI_CHECKS_GROUP: ${{ matrix.group }}' '        CI_CHECKS_GROUP: fast'
refused group-env static "CI_CHECKS_GROUP is not"
mut .github/workflows/macos.yml '      fail-fast: false # a failing group stops no other' '      fail-fast: true'
refused fail-fast static "fail-fast is not false"
# the docs-only rule (TASK248): any doubt must run everything
mut "$SEL" '		if [ "$hit" != 1 ]; then' '		if false; then'
refused docs-any-doubt sel "case docs-mixed"
mut "$SEL" '			tests/ci-map.txt | tests/ci-checks.txt | tests/ci-local-only.txt | scripts/ci-checks.sh | scripts/ci-select.sh | scripts/test.sh | .github/*)' '			__none__)'
refused docs-fixed sel "case docs-fixed:tests/ci-map.txt"
mut "$SEL" '				all)' '				__all__)'
refused docs-all-glob sel "case docs-fixed:scripts/gate-checks.sh"
mut "$SEL" '	if [ "$dnp" -eq 0 ]; then' '	if false; then'
refused docs-empty sel "case docs-empty"
mut "$SEL" '	if [ -n "$p" ]; then # a docs pass'"'"'s last path with no NUL' '	if false; then'
refused docs-unterminated sel "case docs-unterminated"
mut scripts/ci-checks.sh '	if [ "${GITHUB_EVENT_NAME-}" = pull_request ]; then' '	if [ "$group" = harness ] && [ "${GITHUB_EVENT_NAME-}" = pull_request ]; then'
refused docs-pr-harness-only e2e "case docs-pr:fast"
mut scripts/ci-checks.sh '		[ $# -gt 0 ] || [ "$group" = harness ] || [ -n "$docsonly" ] || ok=0' '		[ $# -gt 0 ] || [ "$group" != fast ] || ok=0'
refused docs-pr-ios-empty e2e "case docs-pr:sel-none-ios"
mut scripts/ci-checks.sh '		[ "$(cat "$tmp/docs")" = docs-only ]; then' '		:; then'
refused docs-pr-word-trusted e2e "case docs-pr:sel-none-ios"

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
			*"case $2"*) ;;
			*) bad "mutant $1 refused, but not by case $2: $(printf '%s' "$o" | head -n 3 | tr '\n' ' ')" ;;
		esac
	fi
}
if command -v git > /dev/null 2>&1; then
	# fail open: a missing merge base runs no harness check
	tmut no-base-open no-base '	gate_why="no merge base of HEAD and origin/main"' '	gate_skip=$gate_hall'
	tmut gate-all-ignored gate-all 'if [ "${GATE_ALL:-}" = 1 ]; then' 'if false; then'
	tmut git-error-ignored git-error '	gate_why="git failed to list the changed paths"' '	:'
	tmut none-trusted product-only '	gate_why="the selector chose no harness check"' '	:'
	tmut stranger-trusted sel-stranger '	! gate_hsel=$(gate_list "$gate_tmp/sel" "$gate_hall"); then' '	! gate_hsel=$(cat "$gate_tmp/sel"); then'
	tmut no-log stale-base '		git log --format= --name-only -z --no-renames --no-relative --no-ext-diff --no-color --cc "$1..HEAD" -- &&' '		: &&'
	tmut no-untracked untracked '		git ls-files -z --others --exclude-standard --full-name' '		:'
	tmut no-staged staged '		git diff --cached --no-renames --no-relative --no-ext-diff --no-color --name-only -z -- &&' '		: &&'
	tmut no-unstaged unstaged '		git diff --no-renames --no-relative --no-ext-diff --no-color --name-only -z -- &&' '		: &&'
	tmut newline-delimited name-newline '		git ls-files -z --others --exclude-standard --full-name' '		git ls-files --others --exclude-standard --full-name | tr "\n" "\0"'
	tmut first-unfiltered src-only 'gate_first=$gate_keep' ':'
	tmut env-globignore-kept env-globignore 'unset GLOBIGNORE' ':'
	tmut serial-unfiltered serial-filtered 'gate_serial=$gate_keep' ':'
	tmut allexport-kept allexport '	set +a' '	:'
	# the docs-only gate (TASK248)
	tmut docs-stranger-trusted dsel-fast-stranger '		! gate_fsel=$(gate_list "$gate_tmp/fast" "$gate_names") ||' '		! gate_fsel=$(cat "$gate_tmp/fast") ||'
	tmut docs-none-trusted dsel-fast-none '		gate_why="the selector chose no check for a docs-only change"' '		:'
	tmut docs-harness-dropped docs-only '		case " $gate_fsel $gate_isel $gate_hsel " in *" $gate_t "*) ;; *) gate_skip="$gate_skip${gate_skip:+ }$gate_t" ;; esac' '		case " $gate_fsel $gate_isel " in *" $gate_t "*) ;; *) gate_skip="$gate_skip${gate_skip:+ }$gate_t" ;; esac'
	tmut make-always-skipped docs-mixed 'if [ -n "$gate_docsonly" ]; then' 'if true; then'
fi

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok ($(wc -l < "$tmp/s.map" | tr -d ' ') checks in the map, $mutants mutants refused)"
