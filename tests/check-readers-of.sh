#!/bin/bash
# Invariant (FIX378): scripts/readers-of.sh prints every check, self-test and
# workflow that names what a change touches, and every script that copies it.
#
# A scratch tree holds a copy of the script, a check that names a file, one
# that names an environment variable, one that calls a function, one that
# names a cvar, a script that cp's a file, a workflow that sets a variable and
# a check whose name only contains the file's name (check-pins.sh against
# pins.sh, which must not match). The cases:
#   (file)    --path scripts/pins.sh prints the check that names it
#   (dir)     --path docs/runbook/X.md prints the check that names docs/runbook/
#   (env)     --env NAME prints the check and the workflow step that name it
#   (func)    --name fn_name prints the check that names it
#   (cvar)    a git range that adds Cvar_Get("r_sample_cvar" prints the check that names it;
#             the same range's added shell function and variable are found too
#   (copier)  --path scripts/tool.sh prints the script that cp's it, as "copier"
#   (bound)   check-pins.sh is not a reader of pins.sh
#   (clean)   the output holds no absolute path and no home directory; a
#             sorted, unique, three-field line each; an absolute --path is a usage error
#   (indent)  an indented function definition is not a name to look for
#   (stop)    a stoplist name (check) is not a name to look for
#   (many)    a name that 16 readers match is one summary line, not 16 rows
#   (scrub)   with GIT_DIR and GIT_INDEX_FILE naming a decoy repository (no GIT_WORK_TREE) the range
#             case stays green and the decoy's HEAD and index are unchanged
#   (hdr)     a removed line that starts with "-- " is a line, not a diff header
#   (child)   child mode is only the argument --child; the environment variable CHECK_READERS_OF_CHILD
#             changes nothing (the check does not read it), and another argument exits 2
#   (caller)  the check run as a child under a hook's GIT_DIR and GIT_INDEX_FILE naming a caller
#             repository passes and leaves the caller's HEAD, commit count and index unchanged
# Mutants, each of which must make its own case fail (its tag among the failure
# messages; failing only other cases is "not caught"): the file matcher dropped,
# the directory matcher dropped, the name boundary dropped, the env matcher
# dropped, the function matcher dropped, the cvar matcher dropped, the copier
# matcher dropped, the column-0 rule dropped, the stoplist dropped, the reader
# limit dropped, the header rule dropped. The mutant copy is executable, so it
# runs. A mutant that passes the cases is a case that does not test its matcher.
# Two mutants of the check itself: the range case's unset dropped must fail
# (scrub), and the decoy variables back as prefix assignments with the clear at
# the top dropped must fail (caller).
# No network, no build, no lock; needs git.
set -u
# child mode is the parent's own call, `bash "$0" --child` (the caller case): never an environment
# variable, which a stray export would carry into a run and turn the caller case and the mutants off
child=0
case ${1:-} in
	'') :;;
	--child) child=1;;
	*) echo "usage: tests/check-readers-of.sh   (no argument; --child is the caller case's own)" >&2; exit 2;;
esac
[ "$child" = 0 ] || echo "check-readers-of: child mode: the caller case and the mutants are not run here" >&2
# scrub: clears every git variable a hook exports (the list of check-ci-map.sh), so the
# scratch repository's init, add and commit never reach the repository the check runs from.
# It runs once here, before anything else, so no later unset can uncover a caller's value
scrub() {
	unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
		GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
		GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_CEILING_DIRECTORIES
}

scrub
me=check-readers-of
root=$(cd "$(dirname "$0")/.." && pwd) || exit 1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/readers-of-check.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
fail=0
bad() { echo "$me: $*"; fail=1; }

# mktree <dir> <script>: the scratch tree
mktree() {
	local d=$1
	mkdir -p "${d:?}/scripts" "${d:?}/tests" "${d:?}/.github/workflows" "${d:?}/docs/runbook"
	install -m 755 "$2" "${d:?}/scripts/readers-of.sh"
	printf '%s\n' 'x=scripts/pins.sh' > "${d:?}/tests/check-file.sh"
	printf '%s\n' 'ls docs/runbook/' > "${d:?}/tests/check-dir.sh"
	printf '%s\n' 'echo "${SAMPLE_REQUIRE:-}"' > "${d:?}/tests/check-env.sh"
	printf '%s\n' 'sample_fn arg' 'grep r_sample_cvar x' > "${d:?}/tests/check-func.sh"
	printf '%s\n' 'x=check-pins.sh' > "${d:?}/tests/check-pins.sh"
	for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16; do printf '%s\n' 'common_fn' > "${d:?}/tests/check-many-$i.sh"; done
	printf '%s\n' 'cp "$root/scripts/tool.sh" "$tmp/"' > "${d:?}/scripts/run-copy.sh"
	printf '%s\n' 'jobs:' ' a:' '  steps:' '   - run: x' '     env:' '       SAMPLE_REQUIRE: 1' > "${d:?}/.github/workflows/w.yml"
}

# cases <dir>: runs every case against the tree at <dir>, prints the failures
cases() {
	local d=$1 o
	o=$(cd "$d" && scripts/readers-of.sh --path scripts/pins.sh 2>&1)
	case $o in *"tests/check-file.sh	file	scripts/pins.sh"*) :;; *) echo "(file) check-file.sh is not a reader of scripts/pins.sh";; esac
	case $o in *check-pins.sh*) echo "(bound) check-pins.sh is listed as a reader of pins.sh";; esac
	o=$(cd "$d" && scripts/readers-of.sh --path docs/runbook/X.md 2>&1)
	case $o in *"tests/check-dir.sh	file	docs/runbook/"*) :;; *) echo "(dir) check-dir.sh is not a reader of docs/runbook/X.md";; esac
	o=$(cd "$d" && scripts/readers-of.sh --env SAMPLE_REQUIRE 2>&1)
	case $o in *"tests/check-env.sh	env	SAMPLE_REQUIRE"*) :;; *) echo "(env) check-env.sh is not a reader of SAMPLE_REQUIRE";; esac
	case $o in *".github/workflows/w.yml	env	SAMPLE_REQUIRE"*) :;; *) echo "(env) the workflow is not a reader of SAMPLE_REQUIRE";; esac
	o=$(cd "$d" && scripts/readers-of.sh --name sample_fn 2>&1)
	case $o in *"tests/check-func.sh	func	sample_fn"*) :;; *) echo "(func) check-func.sh is not a reader of sample_fn";; esac
	o=$(cd "$d" && scripts/readers-of.sh --path scripts/tool.sh 2>&1)
	case $o in *"scripts/run-copy.sh	copier	scripts/tool.sh"*) :;; *) echo "(copier) run-copy.sh is not listed as a copier of scripts/tool.sh";; esac
	# the clean output
	o=$(cd "$d" && scripts/readers-of.sh --path scripts/pins.sh --env SAMPLE_REQUIRE --name sample_fn --path scripts/tool.sh 2>&1)
	case $o in *"$d"*|*"$HOME"*|*/Users/*|*/private/*|*/var/folders/*) echo "(clean) the output names an absolute or home path";; esac
	printf '%s\n' "$o" | LC_ALL=C sort -u | cmp -s - <(printf '%s\n' "$o") || echo "(clean) the output is not sorted and unique"
	printf '%s\n' "$o" | awk -F'\t' 'NF != 3 { exit 1 }' || echo "(clean) a line has not three tab-separated fields"
	( cd "$d" && scripts/readers-of.sh --path /etc/passwd >/dev/null 2>&1 ); [ $? = 2 ] || echo "(clean) an absolute --path is not a usage error"
	# a range: a function, a variable and a cvar added by a commit
	(
		cd "$d" || exit 1
		$scrub
		export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
		git init -q . && git config maintenance.auto false && git add -A && git -c user.name=t -c user.email=t@t commit -q -m base || exit 1
		printf '%s\n' 'added_fn() { :; }' 'export NEWVAR_FLAG=1' 'check() { :; }' '	indented_helper() { :; }' 'common_fn() { :; }' > scripts/new.sh
		printf '%s\n' '-- a/x.md' > scripts/hdr.sh
		git add -A && git -c user.name=t -c user.email=t@t commit -q -m hdr || exit 1
		printf '%s\n' 'export HDRVAR_FLAG=1' > scripts/hdr.sh
		printf '%s\n' 'x = Cvar_Get("r_sample_cvar", "0", 0);' > scripts/new.c
		printf '%s\n' 'added_fn' 'echo "${NEWVAR_FLAG}"' 'indented_helper' 'echo "${HDRVAR_FLAG}"' >> tests/check-func.sh
		git add -A && git -c user.name=t -c user.email=t@t commit -q -m change || exit 1
		o=$(scripts/readers-of.sh HEAD~2..HEAD 2>&1)
		case $o in *"tests/check-func.sh	func	added_fn"*) :;; *) echo "(func) the range's added function is not found";; esac
		case $o in *"tests/check-func.sh	env	NEWVAR_FLAG"*) :;; *) echo "(env) the range's added variable is not found";; esac
		case $o in *"tests/check-func.sh	cvar	r_sample_cvar"*) :;; *) echo "(cvar) the range's added cvar is not found";; esac
		case $o in *"tests/check-func.sh	env	HDRVAR_FLAG"*) :;; *) echo "(hdr) a removed line that starts with -- is read as a diff header";; esac
		case $o in *"	func	check"*|*"check	func	"*) echo "(stop) a stoplist name (check) is listed as a function";; esac
		case $o in *indented_helper*) echo "(indent) an indented function is listed";; esac
		case $o in *"common_fn	func	16 readers, too common to list"*) :;; *) echo "(many) a name with 16 readers is not one summary line";; esac
		case $o in *"tests/check-many-1.sh	func	common_fn"*) echo "(many) a too-common name still lists its readers";; esac
	)
}

scrub=scrub
mktree "$tmp/real" "$root/scripts/readers-of.sh"
out=$(cases "$tmp/real")
[ -z "$out" ] || { printf '%s\n' "$out" | sed "s/^/$me: /"; fail=1; }

# decoycase <scrub command>: the range case with GIT_DIR and GIT_INDEX_FILE naming a decoy repository
# and no GIT_WORK_TREE (the shape a hook exports) must stay green and leave the decoy's HEAD and index
# as they were. The decoy variables are exported inside the command substitution, not set as prefix
# assignments on the call to cases: unsetting a prefix assignment in bash uncovers the caller's value
decoycase() {
	local dc="$tmp/decoy" b a r
	mkdir -p "${dc:?}"
	(
		cd "${dc:?}" || exit 1
		scrub
		export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
		git init -q . && git config maintenance.auto false && printf '%s\n' decoy > a.txt && git add a.txt &&
			git -c user.name=t -c user.email=t@t commit -q -m decoy
	) || { echo "(scrub) the decoy repository could not be made"; return; }
	b=$(scrub; git -C "$dc" rev-parse HEAD && cksum "$dc/.git/index")
	mktree "$tmp/dc-tree" "$root/scripts/readers-of.sh"
	r=$(export GIT_DIR="$dc/.git" GIT_INDEX_FILE="$dc/.git/index"; scrub=$1 cases "$tmp/dc-tree" 2>&1)
	a=$(scrub; git -C "$dc" rev-parse HEAD && cksum "$dc/.git/index")
	[ -z "$r" ] || echo "(scrub) with GIT_DIR naming a decoy the range case failed: $(printf '%s' "$r" | head -3 | tr '\n' ' ')"
	[ "$a" = "$b" ] || echo "(scrub) with GIT_DIR naming a decoy the decoy's HEAD or index changed"
	rm -rf "${tmp:?}/dc-tree" "${tmp:?}/decoy"
}
out=$(decoycase scrub)
[ -z "$out" ] || { printf '%s\n' "$out" | sed "s/^/$me: /"; fail=1; }

# callercase <check>: <check> run as a child, from a caller repository's root with a hook's GIT_DIR
# and GIT_INDEX_FILE naming that caller (--child: the range and decoy cases only,
# no mutants, no caller case), must pass and leave the caller's HEAD, commit count and index as they were
callercase() {
	local c="$tmp/caller" b a r
	mkdir -p "${c:?}"
	(
		cd "${c:?}" || exit 1
		scrub
		export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
		git init -q . && git config maintenance.auto false && printf '%s\n' caller > c.txt && git add c.txt &&
			git -c user.name=c -c user.email=c@c commit -q -m caller
	) || { echo "(caller) the caller repository could not be made"; return; }
	b=$(scrub; git -C "$c" rev-parse HEAD && git -C "$c" rev-list --count HEAD && cksum "$c/.git/index")
	r=$(cd "$c" && env GIT_DIR="$c/.git" GIT_INDEX_FILE="$c/.git/index" bash "$1" --child 2>&1)
	a=$(scrub; git -C "$c" rev-parse HEAD && git -C "$c" rev-list --count HEAD && cksum "$c/.git/index")
	case $r in *"check-readers-of: ok") :;; *) echo "(caller) the child run did not pass: $(printf '%s' "$r" | head -3 | tr '\n' ' ')";; esac
	[ "$a" = "$b" ] || echo "(caller) the child run changed the caller's HEAD, commit count or index"
	rm -rf "${tmp:?}/caller"
}
if [ "$child" = 0 ]; then
	out=$(callercase "$root/tests/check-readers-of.sh")
	[ -z "$out" ] || { printf '%s\n' "$out" | sed "s/^/$me: /"; fail=1; }
fi

# (child) the environment variable no longer selects child mode, and any argument but --child is refused
if grep -v '^[[:space:]]*#' "$root/tests/check-readers-of.sh" | grep -q 'CHECK_READERS_OF_CH''ILD'; then
	bad "(child) the check reads the child-mode environment variable"
fi
bash "$root/tests/check-readers-of.sh" --bogus >/dev/null 2>&1
[ $? = 2 ] || bad "(child) an unknown argument is not refused with exit 2"

# mutant <name> <sed script>: the script with one matcher broken must fail a case
mutant() {
	local n=$1 s=$2 m="$tmp/mut-$1.sh" r
	sed "$s" "$root/scripts/readers-of.sh" > "$m"
	chmod 755 "$m"
	if cmp -s "$m" "$root/scripts/readers-of.sh"; then bad "mutant $n: the sed script changed nothing"; return; fi
	mktree "$tmp/m-$n" "$m"
	r=$(cases "$tmp/m-$n")
	[ -n "$r" ] || { bad "mutant $n: every case passes with the matcher broken"; return; }
	# the failure must be the mutant's own case, not every case failing for another reason
	case $r in *"($n)"*) :;; *) bad "mutant $n: not caught by its own case ($n); it failed only: $(printf '%s' "$r" | sed -n 's/^(\([a-z]*\)).*/\1/p' | sort -u | tr '\n' ' ')";; esac
	[ -z "${CHECK_READERS_OF_VERBOSE:-}" ] || echo "$me: mutant $n fails: $(printf '%s\n' "$r" | sed -n 's/^(\([a-z]*\)).*/\1/p' | sort | uniq -c | tr -s ' \n' ' ')"
}
if [ "$child" = 0 ]; then
	mutant file 's/match file "\$p"/: file "$p"/'
	mutant dir 's/match file "\$d\/"/: file "$d\/"/'
	mutant bound 's/(^|\[^A-Za-z0-9_.-\])\$(esc "\$b")/$(esc "$b")/'
	mutant env 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != env ] || continue/'
	mutant func 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != func ] || continue/'
	mutant cvar 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != cvar ] || continue/'
	mutant copier "s/printf '%s\\\\tcopier\\\\t%s\\\\n'/: '%s'/"
	mutant indent 's/\^(function/^[[:space:]]*(function/'
	mutant stop 's/ | grep -vxE "\$stoplist"//'
	mutant many 's/^toocommon=15/toocommon=9999/'
	mutant hdr 's/hdr \&\& \/^@@\/ { hdr = 0; next }/hdr \&\& \/^@@\/ { next }/'
	# the scrub mutant: the unset dropped, the decoy case must fail
	r=$(decoycase :)
	case $r in *"(scrub)"*) :;; *) bad "mutant scrub: dropping the unset passes the decoy case";; esac
	[ -z "${CHECK_READERS_OF_VERBOSE:-}" ] || echo "$me: mutant scrub fails: $(printf '%s' "$r" | head -1)"
	# the export mutant: the decoy variables back as prefix assignments on the call to cases and the
	# clear at the top dropped (a54d09a's shape; either change alone is harmless while the other
	# holds), the caller case must fail
	cm="$tmp/cm"
	mkdir -p "${cm:?}/tests" "${cm:?}/scripts"
	cp "$root/scripts/readers-of.sh" "${cm:?}/scripts/readers-of.sh"
	sed -e 's/^scrub$/:/' -e 's/export \(GIT_DIR=[^;]*\); scrub=\$1 cases/scrub=$1 \1 cases/' "$root/tests/check-readers-of.sh" > "${cm:?}/tests/check-readers-of.sh"
	if [ "$(grep -c -e '^:$' -e 'scrub=\$1 GIT_DIR=' "${cm:?}/tests/check-readers-of.sh")" != 2 ]; then
		bad "mutant export: the sed script did not make both changes"
	else
		r=$(callercase "${cm:?}/tests/check-readers-of.sh")
		case $r in *"(caller) the child run changed"*) :;; *) bad "mutant export: the prefix assignments leave the caller unchanged";; esac
		[ -z "${CHECK_READERS_OF_VERBOSE:-}" ] || echo "$me: mutant export fails: $(printf '%s' "$r" | tail -1)"
	fi
fi

[ "$fail" = 0 ] || exit 1
echo "$me: ok" && _ok=1
