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
# Mutants, each of which must make a case fail: the file matcher dropped, the
# directory matcher dropped, the name boundary dropped, the env matcher dropped, the
# function matcher dropped, the cvar matcher dropped, the copier matcher dropped.
# A mutant that passes the cases is a case that does not test its matcher.
# No network, no build, no lock; needs git.
set -u
me=check-readers-of
root=$(cd "$(dirname "$0")/.." && pwd) || exit 1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/readers-of-check.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
fail=0
bad() { echo "$me: $*"; fail=1; }

# mktree <dir> <script>: the scratch tree
mktree() {
	local d=$1
	mkdir -p "${d:?}/scripts" "${d:?}/tests" "${d:?}/.github/workflows" "${d:?}/docs/runbook"
	cp "$2" "${d:?}/scripts/readers-of.sh"
	printf '%s\n' 'x=scripts/pins.sh' > "${d:?}/tests/check-file.sh"
	printf '%s\n' 'ls docs/runbook/' > "${d:?}/tests/check-dir.sh"
	printf '%s\n' 'echo "${SAMPLE_REQUIRE:-}"' > "${d:?}/tests/check-env.sh"
	printf '%s\n' 'sample_fn arg' 'grep r_sample_cvar x' > "${d:?}/tests/check-func.sh"
	printf '%s\n' 'x=check-pins.sh' > "${d:?}/tests/check-pins.sh"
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
		export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
		git init -q . && git add -A && git -c user.name=t -c user.email=t@t commit -q -m base || exit 1
		printf '%s\n' 'added_fn() { :; }' 'export NEWVAR_FLAG=1' > scripts/new.sh
		printf '%s\n' 'x = Cvar_Get("r_sample_cvar", "0", 0);' > scripts/new.c
		printf '%s\n' 'added_fn' 'echo "${NEWVAR_FLAG}"' >> tests/check-func.sh
		git add -A && git -c user.name=t -c user.email=t@t commit -q -m change || exit 1
		o=$(scripts/readers-of.sh HEAD~1..HEAD 2>&1)
		case $o in *"tests/check-func.sh	func	added_fn"*) :;; *) echo "(func) the range's added function is not found";; esac
		case $o in *"tests/check-func.sh	env	NEWVAR_FLAG"*) :;; *) echo "(env) the range's added variable is not found";; esac
		case $o in *"tests/check-func.sh	cvar	r_sample_cvar"*) :;; *) echo "(cvar) the range's added cvar is not found";; esac
	)
}

mktree "$tmp/real" "$root/scripts/readers-of.sh"
out=$(cases "$tmp/real")
[ -z "$out" ] || { printf '%s\n' "$out" | sed "s/^/$me: /"; fail=1; }

# mutant <name> <sed script>: the script with one matcher broken must fail a case
mutant() {
	local n=$1 s=$2 m="$tmp/mut-$1.sh" r
	sed "$s" "$root/scripts/readers-of.sh" > "$m"
	if cmp -s "$m" "$root/scripts/readers-of.sh"; then bad "mutant $n: the sed script changed nothing"; return; fi
	mktree "$tmp/m-$n" "$m"
	r=$(cases "$tmp/m-$n")
	[ -n "$r" ] || bad "mutant $n: every case passes with the matcher broken"
}
if [ "${CHECK_READERS_OF_MUTANTS:-}" != 0 ]; then
	mutant file 's/match file "\$p"/: file "$p"/'
	mutant dir 's/match file "\$d\/"/: file "$d\/"/'
	mutant bound 's/(^|\[^A-Za-z0-9_.-\])\$(esc "\$b")/$(esc "$b")/'
	mutant env 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != env ] || continue/'
	mutant func 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != func ] || continue/'
	mutant cvar 's/\[ -n "\$n" \] || continue$/[ -n "$n" ] || continue; [ "$k" != cvar ] || continue/'
	mutant copier "s/printf '%s\\\\tcopier\\\\t%s\\\\n'/: '%s'/"
fi

[ "$fail" = 0 ] || exit 1
echo "$me: ok"
