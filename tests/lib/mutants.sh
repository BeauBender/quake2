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
# MUT_ROOT (default: the current directory, the check having cd'd to the tree
# root) is the tree; MUT_PATHS (default: everything tracked but third_party)
# is the pathspec list copied, space separated, so a check that reads little
# copies little.
#
# The check run inside the copy has MUTANTS_NESTED=1, and mutants_on is then
# false: a check's mutant list does not run its own mutants again. CHECK_MUTANTS=0
# turns the lists off for a run that wants the plain cases alone.

# mutants_on: true when this run is to run its declared mutants
mutants_on() {
	[ -z "${MUTANTS_NESTED:-}" ] && [ "${CHECK_MUTANTS:-1}" != 0 ]
}

mutant_run() {
	(
		_mc=$1
		_ml=$2
		_mp=$3
		_me=$4
		_mx=$5
		_root=${MUT_ROOT:-$(pwd)}
		_paths=${MUT_PATHS:-". :(exclude)third_party"}
		case $_mp in
		/* | ../* | */../* | */.. | ..) echo "mutant $_ml: path '$_mp' is not inside the tree"; exit 1 ;;
		esac
		unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY
		_mt=$(mktemp -d "${TMPDIR:-/tmp}/mutant.XXXXXX") || { echo "mutant $_ml: no scratch directory"; exit 1; }
		trap 'rm -rf "${_mt:?}"' EXIT
		trap 'exit 130' HUP INT TERM
		_t=${_mt:?}/t
		mkdir "${_t:?}" || exit 1
		# shellcheck disable=SC2086
		(cd "$_root" && git ls-files -z -- $_paths) > "${_mt:?}/list" || { echo "mutant $_ml: git ls-files failed"; exit 1; }
		(cd "$_root" && tar -cf - --null -T "${_mt:?}/list") | tar -xf - -C "${_t:?}" || { echo "mutant $_ml: the copy failed"; exit 1; }
		cd "${_t:?}" || exit 1
		git init -q . || { echo "mutant $_ml: git init failed"; exit 1; }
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
		_out=$(MUTANTS_NESTED=1 "./tests/$_mc" 2>&1) || _rc=$?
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
