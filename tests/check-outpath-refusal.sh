#!/bin/bash
# Invariant (FIX308, AR-06): one output-path refusal per language. A shell
# caller refuses an output inside a git work tree with bench_outside_repo
# (scripts/bench/core/common.sh), a Python caller with check_out_path
# (scripts/lib/outpath.py); nobody writes a third copy.
#
# Guard. In every .sh and .py file under scripts/ and tests/ (this file
# aside: it spells the patterns), each line that holds
# - probe: a git work-tree probe, the text is-inside-work-tree;
# - walk: a .git existence test, a shell test ([ or test, -e -d -f -h -L -r
#   or -w, a "!" allowed) of a path ending in /.git, or a Python exists(,
#   lexists(, isdir(, isfile(, is_dir( or is_file( call on a line naming
#   ".git" (either quote), or ".git").exists( and the like
# is counted under its file, kind and enclosing function (a shell function
# runs from its "name()" line to the next "}" in column 0; a Python one from
# its "def" to the next line in column 0; "-" is top level). The counts must
# equal allow_list below, entry for entry: a hit it does not name fails, and
# so does an entry with no hit or another count (a removed walk or probe is
# as visible as a new one). The scan fails closed: no file to read is an
# error.
#
# Cases. scripts/pins.sh footprint --out and where --out are run (with
# BENCH_LOCK=0: they stop at the path check or just after it, nothing is
# read, built or locked) on a relative path, a path under a directory
# holding a .git that is no repository, a link into it, a path outside
# every repository with a git that fails, and a path holding a control
# character (a component ending in a newline, its name a link into that
# .git directory, and a DEL): each is refused with
# bench_outside_repo's message, nothing is made there, and the run does not
# carry on (its output never holds "no frames at", the next step's
# message, so a refusal that prints and goes on fails). A link into the
# tree under test and a path in it are refused too: by bench_outside_repo
# when the tree is a git work tree, by pins.sh's own text refusal ("is
# inside this repository") when it is not (the scratch trees below, or this
# check run from a git archive extract). An absolute path outside every
# repository passes the check (the run then stops at "no frames at", the
# next step).
#
# Mutants, each required to fail, on a scratch tree (no .git) that holds
# the allow-listed files and one scenario (the same tree unmutated must pass
# the guard and every case first):
# - check-out-path-restored: pins.sh's deleted check_out_path, and its two
#   calls, come back: the guard fails and the relative path is accepted;
# - new-probe-sh, new-probe-py: a work-tree probe in another script;
# - new-walk-sh, new-walk-py: a .git existence test in another script;
# - second-probe-in-allowed: a second probe in an allowed function;
# - dotgit-walk-removed: bench_outside_repo's .git walk is gone: the guard
#   fails and the path under a .git directory is accepted;
# - intree-refusal-removed: pins.sh's text refusal of a path in its own tree
#   is gone: the guard passes (it is neither a probe nor a walk), the path
#   in the tree is accepted;
# - fail-open: "|| exit 1" after pins.sh's bench_outside_repo call becomes
#   "|| :": the guard passes, the refusal is printed and the run carries on
#   to "no frames at", so the dotgit case fails;
# - cntrl-allowed: pins.sh's control-character refusal is gone: the guard
#   passes, the path through the newline link is accepted.
# The check exits non-zero when any mutant survives.
#
# Usage: tests/check-outpath-refusal.sh (from anywhere; no argument).
set -eu
export LC_ALL=C
repo=$(cd "$(dirname "$0")/.." && pwd -P)
self=tests/check-outpath-refusal.sh

# allow_list: <count> <file> <kind> <function> <reason>. The only places a
# work-tree probe or a .git existence test may appear.
allow_list='
1 scripts/bench/core/common.sh probe bench_outside_repo the shell refusal
1 scripts/bench/core/common.sh walk bench_outside_repo the shell refusal
1 scripts/lib/outpath.py probe _git_says_inside the Python refusal
1 scripts/lib/outpath.py walk check_out_path the Python refusal
1 scripts/pins.sh probe check_store_path the pin store check, not an output path (FIX308 left it alone)
1 scripts/pins.sh probe scratch_outside_git the selftest picks a scratch directory check_store accepts
1 tests/check-removed-deps.sh probe - asserts the scan runs inside the checkout, the opposite question
1 tests/check-cvar-docs.sh walk - asserts a self-test archive holds no .git
2 tests/check-metalfx-report.sh walk - mutant texts of outpath.py walk
'

sq=\'
P_PROBE='is-inside-work-tree'
P_WALK_SH='(\[|test)[[:space:]]+(![[:space:]]+)?-[edfhLrw][[:space:]]+"?[^[:space:]]*/\.git"?([[:space:]]|;|$)'
P_WALK_PY='(exists|lexists|isdir|isfile|is_dir|is_file)\(.*["'$sq']\.git["'$sq']|["'$sq']\.git["'$sq']\)*\.(exists|is_dir|is_file)\('
export P_PROBE P_WALK_SH P_WALK_PY

# the scratch directory lies outside every git work tree (TMPDIR may be in
# one, and every case but the refused ones needs it outside), picked as
# pins.sh's scratch_outside_git picks its own: under TMPDIR, then /tmp,
# then /var/tmp, the first that bench_outside_repo accepts
T=
_ok=0
trap '_rc=$?; [ -z "${T:-}" ] || rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
for base in "${TMPDIR:-/tmp}" /tmp /var/tmp; do
	[ -d "$base" ] || continue
	d=$(mktemp -d "$base/check-outpath.XXXXXX") || continue
	t=$(cd "${d:?}" && pwd -P) || t=
	if [ -n "$t" ] && (. "$repo/scripts/bench/core/common.sh" && bench_outside_repo "$t" "the scratch directory") > /dev/null 2>&1; then
		T=$t
		break
	fi
	rm -rf "${d:?}"
done
[ -n "$T" ] || {
	echo "check-outpath-refusal: no scratch directory outside a git work tree under TMPDIR, /tmp or /var/tmp" >&2
	exit 1
}

fails=0
fail() { echo "check-outpath-refusal: $*" >&2; fails=$((fails + 1)); }

# hits <root>: "<file> <kind> <function>" per hit, one line each
hits() {
	_h_root=$1
	_h_n=0
	_h_list=$(cd "$_h_root" && find scripts tests -type f \( -name '*.sh' -o -name '*.py' \) 2> /dev/null | sort) || :
	for _h_f in $_h_list; do
		[ "$_h_f" != "$self" ] || continue
		_h_n=$((_h_n + 1))
		case $_h_f in *.py) _h_py=1 ;; *) _h_py=0 ;; esac
		REL=$_h_f PY=$_h_py awk '
			BEGIN { fn = "-" }
			{
				line = $0; one = 0
				if (ENVIRON["PY"] == "1") {
					if (match(line, /^[ \t]*def[ \t]+[A-Za-z_][A-Za-z0-9_]*/)) {
						s = substr(line, RSTART, RLENGTH); sub(/^[ \t]*def[ \t]+/, "", s); fn = s
					} else if (line ~ /^[^ \t#]/ && line !~ /^@/) fn = "-"
				} else if (match(line, /^[ \t]*(function[ \t]+)?[A-Za-z_][A-Za-z0-9_]*[ \t]*\(\)/)) {
					s = substr(line, RSTART, RLENGTH); sub(/^[ \t]*(function[ \t]+)?/, "", s); sub(/[ \t]*\(\)$/, "", s)
					fn = s; one = (line ~ /\}[ \t]*$/)
				}
				if (line ~ ENVIRON["P_PROBE"]) print ENVIRON["REL"], "probe", fn
				if (line ~ ENVIRON["P_WALK_SH"] || line ~ ENVIRON["P_WALK_PY"]) print ENVIRON["REL"], "walk", fn
				if (ENVIRON["PY"] != "1" && (one || line ~ /^\}/)) fn = "-"
			}' "$_h_root/$_h_f" || return 1
	done
	[ "$_h_n" -gt 0 ] || { echo "check-outpath-refusal: no .sh or .py file under $_h_root/scripts or tests" >&2; return 1; }
}

# guard <root>: prints what differs from allow_list; status 1 when anything does
guard() {
	_g_found=$(hits "$1") || return 2
	_g_found=$(printf '%s\n' "$_g_found" | sed '/^$/d' | sort | uniq -c | awk '{ print $1, $2, $3, $4 }')
	_g_allow=$(printf '%s\n' "$allow_list" | awk 'NF { print $1, $2, $3, $4 }' | sort)
	_g_found=$(printf '%s\n' "$_g_found" | sort)
	printf '%s\n' "$_g_found" > "${T:?}/found"
	printf '%s\n' "$_g_allow" > "${T:?}/allow"
	_g_bad=$(comm -23 "${T:?}/found" "${T:?}/allow" | sed 's/^/  not on the allow list: /')
	_g_stale=$(comm -13 "${T:?}/found" "${T:?}/allow" | sed 's/^/  allow-list entry with no such hit: /')
	[ -z "$_g_bad$_g_stale" ] && return 0
	printf '%s\n' "$_g_bad" "$_g_stale" | sed '/^$/d'
	return 1
}

# pins_run <tree> <cmd> <out> [<PATH>]: runs <tree>/scripts/pins.sh <cmd>
# (footprint or where) on --out <out> from the scratch directory; sets rc
# and msg (its standard error)
pins_run() {
	_p_path=${4:-$PATH}
	case $2 in
	footprint) set -- "$1" footprint world --off "${T:?}/nooff" --on "${T:?}/noon" --band 'darker 0..0.05' --out "$3" ;;
	*) set -- "$1" where world --off "${T:?}/nooff" --on "${T:?}/noon" --out "$3" ;;
	esac
	_p_tree=$1
	shift
	rc=0
	msg=$(cd "${T:?}" && env -u BENCH_LOCK_ENTRY -u PINS_STORE PATH="$_p_path" BENCH_LOCK=0 /bin/bash "$_p_tree/scripts/pins.sh" "$@" 2>&1 > /dev/null) || rc=$?
}

# tree_text <tree>: the refusal a path in <tree> meets: bench_outside_repo's
# in a git work tree, pins.sh's own text refusal in a tree with no .git
tree_text() {
	if [ -e "$1/.git" ]; then echo "lies inside a git work tree"; else echo "is inside this repository"; fi
}

# case_refused <tree> <cmd> <name> <out> <text> [<PATH>]: refused, with
# <text>, nothing made at <out>, and the run did not carry on to the next
# step ("no frames at")
case_refused() {
	pins_run "$1" "$2" "$4" "${6:-}"
	if [ "$rc" -ne 0 ] && [ ! -e "$T/$4" ] && [ ! -e "$4" ]; then
		case $msg in
		*"no frames at"*) ;;
		*"the output directory (--out)"*"$5"*) return 0 ;;
		esac
	fi
	echo "  case $2 $3: expected refused ($5) and stopped there, got exit $rc: $msg"
	return 1
}

# case_accepted <tree> <cmd> <name> <out>: past the path check, stopped at the next step
case_accepted() {
	pins_run "$1" "$2" "$4"
	case $msg in *"the output directory (--out)"*) ;; *"no frames at"*) [ "$rc" -ne 0 ] && return 0 ;; esac
	echo "  case $2 $3: expected accepted (then no frames at), got exit $rc: $msg"
	return 1
}

# fixtures: a directory holding a .git that is no repository (the fixture
# repository), a link into it, and a git that fails; cases makes a link
# into each tree it runs on
mkdir -p "${T:?}/fakegit/.git" "${T:?}/fakegit/sub" "${T:?}/fakebin" "${T:?}/gitfail" "${T:?}/accepted" "${T:?}/links"
ln -s "${T:?}/fakegit/sub" "${T:?}/gitlink"
# a name ending in a newline, a link into the fixture repository:
# $(dirname ...) strips the newline, so a walk up from <it>/new would start
# at a path that does not exist and skip the link
nl_link="${T:?}/a
"
ln -s "${T:?}/fakegit/sub" "${nl_link:?}"
printf '%s\n' '#!/bin/sh' 'echo "fatal: a simulated git failure (check-outpath-refusal)" >&2' 'exit 128' > "${T:?}/fakebin/git"
chmod +x "${T:?}/fakebin/git"

# cases <tree>: every case on footprint and where; status 1 when one fails
# (case_only, when set, names the one case to run)
cases() {
	_c_st=0
	_c_text=$(tree_text "$1")
	_c_link=$(mktemp -u "${T:?}/links/l.XXXXXX")
	ln -s "$1/tests" "${_c_link:?}"
	for _c_cmd in footprint where; do
		if [ -z "${case_only:-}" ] || [ "$case_only" = relative ]; then
			case_refused "$1" "$_c_cmd" relative rel/out "must be an absolute path" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = repolink ]; then
			case_refused "$1" "$_c_cmd" link-into-tree "${_c_link:?}/fix308-out" "$_c_text" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = intree ]; then
			case_refused "$1" "$_c_cmd" in-tree "$1/fix308-out" "$_c_text" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = gitlink ]; then
			case_refused "$1" "$_c_cmd" link-into-git "${T:?}/gitlink/out" "lies inside a git work tree" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = dotgit ]; then
			case_refused "$1" "$_c_cmd" dotgit-ancestor "${T:?}/fakegit/sub/out" "lies inside a git work tree" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = gitfail ]; then
			case_refused "$1" "$_c_cmd" git-fails "${T:?}/gitfail/out" "git failed" "${T:?}/fakebin:$PATH" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = cntrl ]; then
			case_refused "$1" "$_c_cmd" newline-link "${nl_link:?}/new" "must not hold a control character" || _c_st=1
			case_refused "$1" "$_c_cmd" del "${T:?}/accepted/d$(printf '\177')/new" "must not hold a control character" || _c_st=1
		fi
		if [ -z "${case_only:-}" ] || [ "$case_only" = accepted ]; then
			case_accepted "$1" "$_c_cmd" absolute-outside "${T:?}/accepted/out" || _c_st=1
		fi
	done
	return "$_c_st"
}

# the guard on this checkout
out=$(guard "$repo") && echo "  ok   guard: probes and .git walks only where allow_list names them" || {
	fail "guard: a work-tree probe or a .git walk outside the allow list, or a stale entry"
	printf '%s\n' "$out" >&2
}
# the cases on this checkout's pins.sh
out=$(cases "$repo") && echo "  ok   cases: footprint and where --out refuse a relative path, a link into the tree, a path in it, a .git ancestor, a link into it, a failing git and a control character, and pass an outside path" || {
	fail "cases: pins.sh footprint or where --out"
	printf '%s\n' "$out" >&2
}

# tree <dir>: a scratch tree of the allow-listed files and one scenario
tree() {
	for _t_f in $(printf '%s\n' "$allow_list" | awk 'NF { print $2 }' | sort -u) scripts/pins/scenarios/world.cfg; do
		mkdir -p "${1:?}/$(dirname "$_t_f")"
		cp "$repo/$_t_f" "${1:?}/$_t_f"
	done
}
# subst <file> <from> <to>: every literal <from> becomes <to>; status 1 when there is none
subst() {
	FROM=$2 TO=$3 awk '
		{ out = ""; rest = $0
		  while ((i = index(rest, ENVIRON["FROM"])) > 0) { out = out substr(rest, 1, i - 1) ENVIRON["TO"]; rest = substr(rest, i + length(ENVIRON["FROM"])); n++ }
		  print out rest }
		END { exit n ? 0 : 1 }' "$1" > "$1.new" && mv "$1.new" "$1"
}

old_check_out_path='check_out_path() {
    local s r; phys_path "$1"; s=$phys_result; r=$(phys_dir "$root")
    [ -z "$phys_dangling" ] || die "the output path $1 holds a dangling symbolic link ($phys_dangling)"
    case "$s/" in "$r/"*) die "the output directory $s is inside this repository; name one outside it (frames never enter the repository)";; esac
    if git -C "$phys_existing" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
        die "the output directory $s is inside a git work tree; name one outside any repository"
    fi
}'

# the scratch tree unmutated: the guard and every case pass on it
tree "${T:?}/base"
if out=$(guard "${T:?}/base") && out=$(cases "${T:?}/base"); then
	echo "  ok   scratch tree: the guard and every case pass unmutated"
else
	fail "the unmutated scratch tree fails, so no mutant can be judged"
	printf '%s\n' "$out" >&2
	exit 1
fi

# mutant <name> <guard|-> <case|-> <apply...>: <apply> mutates the tree in
# $m; the guard must fail on it unless "-", and so must <case> (one case
# name) unless "-"
mutant() {
	_m_name=$1 _m_guard=$2 _m_case=$3
	shift 3
	m=${T:?}/m-$_m_name
	tree "${m:?}"
	if ! "$@"; then
		fail "mutant $_m_name: did not apply"
		return
	fi
	if [ "$_m_guard" != - ]; then
		_m_g=0
		_m_why=$(guard "${m:?}") || _m_g=$?
		if [ "$_m_g" -ne 1 ]; then
			fail "mutant $_m_name survived: the guard passed (status $_m_g)"
			return
		fi
		echo "  ok   mutant $_m_name: the guard fails:"
		printf '%s\n' "$_m_why" | sed 's/^/       /'
	fi
	if [ "$_m_case" != - ]; then
		if _m_why=$(case_only=$_m_case cases "${m:?}"); then
			fail "mutant $_m_name survived: the $_m_case case passed"
			return
		fi
		echo "  ok   mutant $_m_name: the $_m_case case fails:"
		printf '%s\n' "$_m_why" | sed 's/^/       /'
	fi
}

mut_restore() {
	OLD=$old_check_out_path awk '$0 == "check_out_dir() {" { print ENVIRON["OLD"]; n++ } { print } END { exit n ? 0 : 1 }' \
		"${m:?}/scripts/pins.sh" > "${m:?}/scripts/pins.sh.new" && mv "${m:?}/scripts/pins.sh.new" "${m:?}/scripts/pins.sh" &&
		subst "${m:?}/scripts/pins.sh" 'check_out_dir "$out"' 'check_out_path "$out"'
}
mut_new_file() {
	mkdir -p "$(dirname "${m:?}/$1")"
	printf '%s\n' "$2" "$3" "$4" > "${m:?}/$1"
}
mut_second_probe() {
	subst "${m:?}/scripts/pins.sh" 'check_store_path() {' 'check_store_path() {
    git rev-parse --is-inside-work-tree >/dev/null 2>&1 || :'
}
mut_no_walk() {
	subst "${m:?}/scripts/bench/core/common.sh" 'if [ -e "$_or_a/.git" ]; then' 'if false; then'
}
mut_fail_open() {
	subst "${m:?}/scripts/pins.sh" 'bench_outside_repo "$1" "the output directory (--out)" ) || exit 1' 'bench_outside_repo "$1" "the output directory (--out)" ) || :'
}
mut_cntrl_allowed() {
	subst "${m:?}/scripts/pins.sh" 'case $1 in *[[:cntrl:]]*) die "the output directory (--out)' 'case $1 in *no-such-text*) die "the output directory (--out)'
}
mut_no_intree() {
	subst "${m:?}/scripts/pins.sh" 'case "$phys_result/" in "$r/"*) die' 'case "$phys_result/" in "$r/"*/no-such-dir/) die'
}

mutant check-out-path-restored guard relative mut_restore
mutant new-probe-sh guard - mut_new_file scripts/newtool.sh 'probe() {' '	git -C "$1" rev-parse --is-inside-work-tree > /dev/null 2>&1' '}'
mutant new-probe-py guard - mut_new_file tests/newtool.py 'def probe(d):' '    return subprocess.run(["git", "-C", d, "rev-parse", "--is-inside-work-tree"]).returncode == 0' ''
mutant new-walk-sh guard - mut_new_file tests/newtool.sh 'walk() {' '	[ -e "$1/.git" ] && return 1' '}'
mutant new-walk-py guard - mut_new_file scripts/newtool.py 'def walk(d):' '    return os.path.lexists(os.path.join(d, ".git"))' ''
mutant second-probe-in-allowed guard - mut_second_probe
mutant dotgit-walk-removed guard dotgit mut_no_walk
mutant intree-refusal-removed - intree mut_no_intree
mutant fail-open - dotgit mut_fail_open
mutant cntrl-allowed - cntrl mut_cntrl_allowed

if [ "$fails" -ne 0 ]; then
	echo "check-outpath-refusal: $fails failure(s)" >&2
	exit 1
fi
echo "check-outpath-refusal: one output-path refusal per language; every case and mutant ok"
_ok=1
