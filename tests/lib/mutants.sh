# tests/lib/mutants.sh -- declared mutants of a gate check (FIX120, review
# finding AR-05). Sourced by a tests/check-*.sh; it has no check of its own.
# POSIX sh, so it runs under /bin/sh and under bash 3.2.
#
# A check that guards a property says which edits of the tree it must refuse,
# one mutant_run line each. mutant_run copies the tracked files into a scratch
# git repository, applies the one declared edit there, runs the check in the
# copy and wants it to fail with the expected text. The real tree is never
# edited and the copy is removed when mutant_run returns, however it ends.
#
#   mutant_run <check> <label> <path> <edit> <expect>
#     <check>   the check's file name, e.g. check-removed-deps.sh (run from
#               tests/ of the copy)
#     <label>   what the mutant is, for the failure message
#     <path>    a path relative to the tree root, with no leading / and no
#               .. component; the file is created when the edit appends
#     <edit>    append:<text>   adds <text> and a newline to <path>
#               sed:<expr>      runs sed -e <expr> over <path>; an edit that
#                               changes nothing is itself a failure
#     <expect>  a fixed string the check's output must hold
#   It returns 0 when the check refused the mutant with <expect>, and 1, with
#   a line on stdout, when it passed it, refused it with other text, or the
#   mutant could not be built.
#
# The tree is the current directory (the check has cd'd to the tree root);
# nothing from the environment names another one (FIX120 review round 1, I1:
# an inherited MUT_ROOT pointed the mutants at another checkout's check).
# MUT_PATHS (default: everything tracked but third_party) is the pathspec list
# copied, space separated, so a check that reads little copies little; each
# check that declares mutants sets it itself before its first mutant_run.
#
# Nesting is a marker file, never an environment variable: mutant_run writes
# .git/mutant-copy into the copy, holding the copy's physical path, and
# mutant_copy is true only in a tree whose .git/mutant-copy holds that tree's
# own path. The marker sits in .git, so no tracked file can bring it. Inside a
# copy mutants_on is false (a check's mutant list does not run its own mutants
# again), and a check may skip work the outer run has just done. An inherited
# MUTANTS_NESTED decides nothing. CHECK_MUTANTS=0 turns the lists off for a
# standalone run that wants the plain cases alone; the gate and CI unset it.

# mutant_copy: true in a tree that mutant_run built
mutant_copy() {
	[ -f .git/mutant-copy ] && [ "$(cat .git/mutant-copy)" = "$(pwd -P)" ]
}

# mutants_on: true when this run is to run its declared mutants
mutants_on() {
	! mutant_copy && [ "${CHECK_MUTANTS:-1}" != 0 ]
}

# mutant_tree <dest>: copies the tracked files under MUT_PATHS of the current
# directory into the existing empty directory <dest>, through an archive
# written to a file beside it, so that a failure on either side fails the copy
mutant_tree() {
	_md=$1
	_paths=${MUT_PATHS:-". :(exclude)third_party"}
	# shellcheck disable=SC2086
	git ls-files -z -- $_paths > "${_md:?}.list" || return 1
	tar -cf "${_md:?}.tar" --null -T "${_md:?}.list" || return 1
	tar -xf "${_md:?}.tar" -C "${_md:?}" || return 1
	rm -f "${_md:?}.list" "${_md:?}.tar"
}

mutant_run() {
	(
		_mc=$1
		_ml=$2
		_mp=$3
		_me=$4
		_mx=$5
		case $_mp in
		/* | ../* | */../* | */.. | ..) echo "mutant $_ml: path '$_mp' is not inside the tree"; exit 1 ;;
		esac
		unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY MUTANTS_NESTED
		_mt=$(mktemp -d "${TMPDIR:-/tmp}/mutant.XXXXXX") || { echo "mutant $_ml: no scratch directory"; exit 1; }
		trap 'rm -rf "${_mt:?}"' EXIT
		trap 'exit 130' HUP INT TERM
		_t=${_mt:?}/t
		mkdir "${_t:?}" || exit 1
		mutant_tree "${_t:?}" || { echo "mutant $_ml: the copy failed"; exit 1; }
		cd "${_t:?}" || exit 1
		git init -q . || { echo "mutant $_ml: git init failed"; exit 1; }
		pwd -P > .git/mutant-copy || { echo "mutant $_ml: no marker"; exit 1; }
		# An edit never goes through a symbolic link (the tree tracks one,
		# AGENTS.md): neither the target nor a directory above it may be one.
		_mq=$_mp
		while [ "$_mq" != . ] && [ "$_mq" != / ]; do
			if [ -L "$_mq" ]; then
				echo "mutant $_ml: $_mq is a symbolic link in the copy"
				exit 1
			fi
			_mq=$(dirname "$_mq")
		done
		mkdir -p "$(dirname "$_mp")"
		case $_me in
		append:*)
			printf '%s\n' "${_me#append:}" >> "$_mp"
			;;
		sed:*)
			[ -f "$_mp" ] || { echo "mutant $_ml: $_mp is not a file of the tree"; exit 1; }
			sed -e "${_me#sed:}" "$_mp" > "${_mt:?}/edited" || { echo "mutant $_ml: sed failed"; exit 1; }
			if cmp -s "${_mt:?}/edited" "$_mp"; then
				echo "mutant $_ml: the edit changed nothing in $_mp"
				exit 1
			fi
			cat "${_mt:?}/edited" > "$_mp"
			;;
		*)
			echo "mutant $_ml: unknown edit '$_me' (append:<text> or sed:<expr>)"
			exit 1
			;;
		esac
		git add -A -f . || { echo "mutant $_ml: git add failed"; exit 1; }
		_rc=0
		_out=$("./tests/$_mc" 2>&1) || _rc=$?
		if [ "$_rc" -eq 0 ]; then
			echo "$_mc: mutant '$_ml' was not refused"
			exit 1
		fi
		case $_out in
		*"$_mx"*) exit 0 ;;
		esac
		echo "$_mc: mutant '$_ml' was refused (status $_rc) without the expected text '$_mx'; it said:"
		printf '%s\n' "$_out" | tail -n 5 | sed 's/^/  /'
		exit 1
	)
}
