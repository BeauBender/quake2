#!/bin/sh
# Invariant: agent memory is not part of this public repository.
#
# Fails when any tracked path (an index entry, so a file only staged counts)
# is a .claude/memory directory or lies under one, in any letter case and at
# any depth (.claude/memory/x, .Claude/memory/x, .claude/Memory/x,
# sub/.claude/memory/x), including a symbolic link or a submodule at that
# path; when the index holds a gitlink anywhere (mode 160000: a submodule,
# or a clone made inside a checkout and staged as an embedded repository,
# whose path would name what was cloned; this repository has none); unless
# the top-level .gitignore itself ignores .claude/memory/ as a directory,
# that is, the rule that decides a file there is .claude/memory (with an
# optional leading and/or trailing /), so git excludes the directory and
# no later rule can re-include a file in it (a rule only in
# .git/info/exclude, a global ignore file or a nested .gitignore does not
# count, nor does one that ignores only some files there, such as
# .claude/memory/*.md, or .claude/memory/* with a negation after it, nor
# one that ignores all of .claude/); or when git, tr, grep or awk fails or the
# script is interrupted (nothing is counted as clean then). Memory is kept
# in the owner's private store (see CLAUDE.md), never in a commit.
#
# Nor can a tracked name stand in for another one (FIX495): a volume that
# folds case opens every spelling of a name as one file, and an update can
# leave one spelling's content live under another (docs/runbook/FIX495.md).
# An entry here is a tracked path or a folder on the way to one. The check
# fails, and names the entries, unless
#   - every path is printable ASCII with no " and no \, so that git prints it
#     unquoted. Such a volume folds more than ASCII (APFS opens U+017F as
#     s); in these names it has only A to Z to fold;
#   - no two entries have names that differ only in letter case;
#   - of .claude, .claude/settings.json and .claude/settings.local.json, in
#     any letter case, there are only the folder .claude and the regular file
#     .claude/settings.json, which tests/check-checkout-current.sh pins.
# Also fails unless a .gitignore of the tree ignores
# .claude/settings.local.json, so that git never offers a person's untracked
# copy, which is allowed.
#
# The self-test runs first, in a subshell with the GIT_* repository
# variables, GIT_DEFAULT_HASH and GIT_TEMPLATE_DIR unset, no global or
# system configuration, and HOME and XDG_CONFIG_HOME inside a private
# mktemp -d, on throwaway repositories there. It shows the check fails, each
# time with the message of the rule the case stands for, on
# each spelling above, on a symlink and a submodule at .claude/memory, on
# names that break each of the three rules on entries (in a repository with
# core.quotePath off, as a person may have it), on a
# nested clone staged with add -A, on either ignore rule missing, on negated or
# narrower rules that leave memory files not ignored (.claude/memory/*.md,
# .claude/memory/probe.md, .claude/memory/* with a negation after it), on
# a rule only in .git/info/exclude, a global ignore file or
# .claude/.gitignore, outside a repository, and when ls-files, ls-files -s,
# check-ignore, tr, awk or either grep alone fails (a shim first on PATH); that
# a TERM during the real scan ends it there, with status 1 and no message (the
# script re-run with NOMEM_SKIP_SELFTEST=1 under a git shim that signals it);
# and that it passes on a clean repository, also when a global ignore file or
# .git/info/exclude lists .claude/. The real check then reads the index git
# hands it.
#
# Usage: tests/check-no-tracked-memory.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
self=$(pwd)/tests/check-no-tracked-memory.sh
me=check-no-tracked-memory
tab=$(printf '\t')
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nomem.XXXXXX")
chmod 700 "${tmp:?}"
# Absolute, so a relative TMPDIR is not resolved again against a -C directory.
tmp=$(CDPATH='' cd "$tmp" && pwd)
# Cleanup runs only on exit; a signal exits non-zero (and so cleans up)
# instead of resuming with the scratch files gone.
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

# A throwaway git directory made without templates (so no info/exclude)
# for the ignore probe in check().
if ! (unset GIT_DIR GIT_WORK_TREE GIT_COMMON_DIR GIT_INDEX_FILE GIT_OBJECT_DIRECTORY
	git init -q --bare --template= "${tmp:?}/probe.git" && git -C "${tmp:?}/probe.git" config maintenance.auto false) > /dev/null 2>&1; then
	echo "$me: git init failed; cannot tell whether .claude/memory/ is ignored" >&2
	exit 1
fi

# ignored <repo-dir> <-v|-q> <path>: git check-ignore by the tree's own
# .gitignore files alone.
ignored()
{
	(unset GIT_COMMON_DIR GIT_INDEX_FILE GIT_OBJECT_DIRECTORY
		git -C "$1" --git-dir="${tmp:?}/probe.git" --work-tree=. \
			-c core.excludesFile=/dev/null check-ignore --no-index "$2" \
			-- "$3" 2>/dev/null)
}

# check <repo-dir>: prints a reason and returns 1 on a violation.
check()
{
	if ! git -C "$1" ls-files -z > "${tmp:?}/ls" 2>/dev/null; then
		echo "$me: git ls-files failed; cannot tell whether agent memory is tracked" >&2
		return 1
	fi
	if ! tr '\0' '\n' < "${tmp:?}/ls" > "${tmp:?}/paths" 2>/dev/null; then
		echo "$me: tr failed; cannot scan the tracked paths" >&2
		return 1
	fi
	# grep reads its input as an operand and prints only a count, so a
	# missing or unreadable file is status 2, never "no match".
	rc=0
	n=$(grep -Eic '(^|/)\.claude/memory(/|$)' "${tmp:?}/paths") || rc=$?
	case "$rc" in
	0)
		echo "$me: $n tracked path(s) under a .claude/memory directory (any case, any depth); agent memory belongs in the owner's private store (see CLAUDE.md), not in a commit (git rm -r --cached <path>)" >&2
		return 1
		;;
	1) ;;
	*)
		echo "$me: cannot scan the tracked paths" >&2
		return 1
		;;
	esac
	# Without -z, ls-files -s quotes a path that holds a newline, so each
	# entry is one line and starts with its mode.
	if ! git -C "$1" -c core.quotePath=true ls-files -s > "${tmp:?}/stage" 2>/dev/null; then
		echo "$me: git ls-files -s failed; cannot tell whether the index holds a gitlink" >&2
		return 1
	fi
	rc=0
	n=$(grep -c '^160000 ' "${tmp:?}/stage") || rc=$?
	case "$rc" in
	0)
		echo "$me: $n gitlink(s) (mode 160000, a submodule or an embedded repository) in the index; this repository has none, and a clone of the memory store belongs outside every checkout (see CLAUDE.md); find them with git ls-files -s and git rm --cached <path>" >&2
		return 1
		;;
	1) ;;
	*)
		echo "$me: cannot scan the index entries" >&2
		return 1
		;;
	esac
	# The rules on names. An entry that is a folder ends in /.
	if ! LC_ALL=C awk -F '\t' -v me="$me: " '
		function bad(what) { if (!told[what]++) print me what }
		$2 ~ /^"/ { bad($2 ": not printable ASCII, or it holds a \" or a \\"); next }
		{
			n = split($2, part, "/")
			e = ""
			for (i = 1; i <= n; i++) {
				e = e part[i] (i < n ? "/" : "")
				k = tolower(e)
				sub(/\/$/, "", k)
				if (!(k in entry)) entry[k] = e
				if (entry[k] != e)
					bad(entry[k] " and " e ": one name on a volume that folds case")
				else if (k ~ /^\.claude(\/settings(\.local)?\.json)?$/ && e != ".claude/" && (e != ".claude/settings.json" || $1 !~ /^100/))
					bad(e ": only the folder .claude and the regular file .claude/settings.json may be tracked under such a name")
			}
		}' "${tmp:?}/stage" > "${tmp:?}/odd" 2>/dev/null; then
		echo "$me: awk failed; cannot scan the names of the index entries" >&2
		return 1
	fi
	if [ -s "${tmp:?}/odd" ]; then
		cat "${tmp:?}/odd" >&2
		return 1
	fi
	# The rule must be in the tree's own top-level .gitignore. The probe
	# runs on the work tree with the throwaway git directory and no global
	# ignore file, which would otherwise stand in for a missing rule or
	# decide first (a global ".claude/" wins over the tree's rule); -v
	# names the deciding rule.
	rc=0
	rule=$(ignored "$1" -v .claude/memory/probe.md) || rc=$?
	case "$rc" in
	0) ;;
	1)
		echo "$me: .claude/memory/ is not ignored by .gitignore; add .claude/memory to .gitignore" >&2
		return 1
		;;
	*)
		echo "$me: git check-ignore failed; cannot tell whether .claude/memory/ is ignored" >&2
		return 1
		;;
	esac
	# -v prints "<source>:<line>:<pattern><TAB><path>" and exits 0 also when
	# the deciding pattern is a negation, which means "not ignored".
	case "$rule" in
	.gitignore:*) ;;
	*)
		echo "$me: .claude/memory/ is ignored only by a nested .gitignore; add .claude/memory to the top-level .gitignore" >&2
		return 1
		;;
	esac
	# The probe names one file, so a rule that ignores only some files
	# (.claude/memory/*.md, or .claude/memory/* with a negation after it)
	# could decide it. Only the directory rule itself counts: git then
	# excludes the whole directory, and no later rule can re-include a file
	# in it. The path holds no TAB, so the last TAB ends the pattern.
	line=${rule#*:}
	pat=${line#*:}
	line=${line%%:*}
	pat=${pat%"$tab"*}
	case "$pat" in
	.claude/memory | /.claude/memory | .claude/memory/ | /.claude/memory/) ;;
	*)
		echo "$me: the rule that decides .claude/memory/probe.md (.gitignore line $line) is not the directory rule .claude/memory this check requires (a narrower or negated rule can leave files there unignored); add .claude/memory to .gitignore" >&2
		return 1
		;;
	esac
	rc=0
	ignored "$1" -q .claude/settings.local.json || rc=$?
	case "$rc" in
	0) ;;
	1)
		echo "$me: .claude/settings.local.json is not ignored by .gitignore, so git offers a person's own copy for a commit; add it to .gitignore" >&2
		return 1
		;;
	*)
		echo "$me: git check-ignore failed; cannot tell whether .claude/settings.local.json is ignored" >&2
		return 1
		;;
	esac
	return 0
}

selftest()
{
	unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
		GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_CONFIG GIT_CONFIG_PARAMETERS \
		GIT_CONFIG_COUNT GIT_DEFAULT_HASH GIT_TEMPLATE_DIR
	HOME=$tmp/home
	XDG_CONFIG_HOME=$tmp/home/.config
	GIT_CONFIG_GLOBAL=/dev/null
	GIT_CONFIG_NOSYSTEM=1
	GIT_CEILING_DIRECTORIES=$tmp
	export HOME XDG_CONFIG_HOME GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM GIT_CEILING_DIRECTORIES
	mkdir -p "${tmp:?}/home"

	# mkrepo <name>: a repository with the ignore rule.
	mkrepo()
	{
		mkdir -p "${tmp:?}/$1"
		git -C "${tmp:?}/$1" init -q .
		git -C "${tmp:?}/$1" config maintenance.auto false
		printf '%s\n' .claude/memory .claude/settings.local.json > "${tmp:?}/$1/.gitignore"
	}

	# entry <name> <mode> <path>: an index entry with no file behind it, so
	# letter-case variants do not collide on a case-insensitive filesystem.
	# A gitlink's oid is not type-checked, so a blob's serves for every mode
	# and under either hash.
	entry()
	{
		oid=$(printf 'x\n' | git -C "${tmp:?}/$1" hash-object -w --stdin)
		git -C "${tmp:?}/$1" update-index --add --cacheinfo "$2,$oid,$3"
	}

	# rejects <name> <what> <text>: refused, and the last reason printed, the
	# one that refused, starts with <text>: another rule is no proof of this one.
	nl='
'
	rejects()
	{
		_out=$(check "$tmp/$1" 2>&1) && _out=accepted
		_out=${_out##*"$nl"}
		case "$_out" in
		"$me: $3"*) ;;
		*)
			echo "$me: selftest: $2: not refused for its own reason, but: $_out" >&2
			exit 1
			;;
		esac
	}
	tracked='1 tracked path(s) under a .claude/memory directory'
	unignored='.claude/memory/ is not ignored by .gitignore'
	narrow='the rule that decides .claude/memory/probe.md '

	# globalignore <name> <rule>: a global ignore file (the XDG default,
	# which GIT_CONFIG_GLOBAL does not turn off) holding <rule>.
	globalignore()
	{
		mkdir -p "${tmp:?}/$1/git"
		printf '%s\n' "$2" > "${tmp:?}/$1/git/ignore"
	}

	mkrepo clean
	check "$tmp/clean" 2>/dev/null ||
		{ echo "$me: selftest: a clean repository was rejected" >&2; exit 1; }

	globalignore xdg-claude .claude/
	(XDG_CONFIG_HOME=$tmp/xdg-claude; check "$tmp/clean") 2>/dev/null ||
		{ echo "$me: selftest: a global ignore of .claude/ hid the tree's rule" >&2; exit 1; }

	mkrepo excludeshadow
	mkdir -p "${tmp:?}/excludeshadow/.git/info"
	printf '%s\n' .claude/ >> "${tmp:?}/excludeshadow/.git/info/exclude"
	check "$tmp/excludeshadow" 2>/dev/null ||
		{ echo "$me: selftest: a .claude/ rule in .git/info/exclude hid the tree's rule" >&2; exit 1; }

	mkrepo staged
	mkdir -p "${tmp:?}/staged/.claude/memory"
	printf 'x\n' > "${tmp:?}/staged/.claude/memory/note.md"
	git -C "${tmp:?}/staged" add -f .claude/memory/note.md
	rejects staged "a staged .claude/memory/ file" "$tracked"

	i=0
	for p in .Claude/memory/MEMORY.md .claude/Memory/MEMORY.md .CLAUDE/MEMORY/x.md \
		sub/.claude/memory/MEMORY.md a/b/.Claude/Memory/x.md; do
		i=$((i + 1))
		mkrepo "case$i"
		entry "case$i" 100644 "$p"
		rejects "case$i" "a tracked $p" "$tracked"
	done

	mkrepo symlink
	entry symlink 120000 .claude/memory
	rejects symlink "a symbolic link at .claude/memory" "$tracked"

	mkrepo symlinkcase
	entry symlinkcase 120000 sub/.Claude/Memory
	rejects symlinkcase "a symbolic link at sub/.Claude/Memory" "$tracked"

	mkrepo submodule
	entry submodule 160000 .claude/memory
	rejects submodule "a submodule at .claude/memory" "$tracked"

	# A clone made inside a checkout and staged with add -A becomes a
	# gitlink at the clone's path.
	git init -q "${tmp:?}/origin"
	git -C "${tmp:?}/origin" config maintenance.auto false
	git -C "${tmp:?}/origin" -c user.name=selftest -c user.email=selftest@example.invalid \
		commit -q --allow-empty -m selftest
	mkrepo nested
	git clone -q -c maintenance.auto=false "${tmp:?}/origin" "${tmp:?}/nested/store" 2>/dev/null
	git -C "${tmp:?}/nested" add -A 2>/dev/null
	rejects nested "a nested clone staged as an embedded repository" "1 gitlink(s)"

	mkdir -p "${tmp:?}/noignore"
	git -C "${tmp:?}/noignore" init -q .
	git -C "${tmp:?}/noignore" config maintenance.auto false
	rejects noignore "a missing ignore rule" "$unignored"

	mkdir -p "${tmp:?}/excludeonly"
	git -C "${tmp:?}/excludeonly" init -q .
	git -C "${tmp:?}/excludeonly" config maintenance.auto false
	mkdir -p "${tmp:?}/excludeonly/.git/info"
	printf '%s\n' '.claude/memory' >> "${tmp:?}/excludeonly/.git/info/exclude"
	rejects excludeonly "an ignore rule only in .git/info/exclude" "$unignored"

	globalignore xdg-memory .claude/memory
	(XDG_CONFIG_HOME=$tmp/xdg-memory
		rejects noignore "an ignore rule only in a global ignore file" "$unignored") || exit 1

	mkdir -p "${tmp:?}/nestedignore/.claude"
	git -C "${tmp:?}/nestedignore" init -q .
	git -C "${tmp:?}/nestedignore" config maintenance.auto false
	printf '%s\n' memory > "${tmp:?}/nestedignore/.claude/.gitignore"
	rejects nestedignore "an ignore rule only in .claude/.gitignore" ".claude/memory/ is ignored only by a nested .gitignore"

	mkdir -p "${tmp:?}/negall"
	git -C "${tmp:?}/negall" init -q .
	git -C "${tmp:?}/negall" config maintenance.auto false
	printf '%s\n' '!*.md' > "${tmp:?}/negall/.gitignore"
	rejects negall "a .gitignore holding only a negated pattern" "$narrow"

	mkdir -p "${tmp:?}/negmem"
	git -C "${tmp:?}/negmem" init -q .
	git -C "${tmp:?}/negmem" config maintenance.auto false
	printf '%s\n' '.claude/memory/*' '!.claude/memory/*.md' > "${tmp:?}/negmem/.gitignore"
	rejects negmem "a negated rule re-including .claude/memory/*.md" "$narrow"

	# Rules that ignore the probed name but leave other memory files
	# unignored.
	# partial <name> <line>...: a repository whose .gitignore holds <line>s.
	partial()
	{
		mkdir -p "${tmp:?}/$1"
		git -C "${tmp:?}/$1" init -q .
		git -C "${tmp:?}/$1" config maintenance.auto false
		d=$1
		shift
		printf '%s\n' "$@" > "${tmp:?}/$d/.gitignore"
	}
	partial negone '.claude/memory/*' '!.claude/memory/MEMORY.md'
	rejects negone "a .claude/memory/* rule with MEMORY.md re-included" "$narrow"
	partial mdonly '.claude/memory/*.md'
	rejects mdonly "a rule ignoring only .claude/memory/*.md" "$narrow"
	partial probeonly '.claude/memory/probe.md'
	rejects probeonly "a rule ignoring only .claude/memory/probe.md" "$narrow"

	# The names (FIX495).
	live=.claude/settings.json
	mkrepo names
	git -C "${tmp:?}/names" config core.quotePath false
	for p in $live.md .claude/hooks/a.sh .claude/hooks/b.sh sub/$live 'a b/~$*[x]'; do
		entry names 100644 "$p"
	done
	for m in 100644 100755; do
		entry names "$m" $live
		check "$tmp/names" 2>/dev/null ||
			{ echo "$me: selftest: a normal tree with $live (mode $m) was rejected" >&2; exit 1; }
	done
	# odd <mode> <path> <beside> <text>: rejects, for an index of <path> and,
	# unless it is empty, <beside>.
	odd()
	{
		rm -f "${tmp:?}/names/.git/index"
		{ [ -z "$3" ] || printf '100644 %s 0\t%s\0' "$oid" "$3"; printf '%s %s 0\t%s\0' "$1" "$oid" "$2"; } |
			git -C "${tmp:?}/names" update-index -z --index-info
		rejects names "a tracked $2 (mode $1) beside '$3'" "$4"
	}
	only='only the folder .claude and'
	odd 100644 .claude/settings.local.json $live ".claude/settings.local.json: $only"
	odd 100644 .claude/Settings.Local.JSON/x $live ".claude/Settings.Local.JSON/: $only"
	odd 100644 .claude/Settings.json '' ".claude/Settings.json: $only"
	odd 120000 $live '' "$live: $only"
	odd 120000 .Claude '' ".Claude: $only"
	odd 100644 .Claude/hooks/a.sh '' ".Claude/: $only"
	one='one name on a volume that folds case'
	odd 100644 .claude/Hooks/a.sh .claude/hooks/b.sh ".claude/Hooks/ and .claude/hooks/: $one"
	odd 120000 .claude/Hooks .claude/hooks/a.sh ".claude/Hooks and .claude/hooks/: $one"
	odd 100644 src/A.c src/a.c "src/A.c and src/a.c: $one"
	odd 100644 ".claude/$(printf '\305\277')ettings.json" $live '".claude/\305\277ettings.json": not printable ASCII'
	odd 100644 "$(printf 'a\nb')" '' '"a\nb": not printable ASCII'
	partial nolocal .claude/memory
	rejects nolocal "a missing ignore rule for a person's settings" ".claude/settings.local.json is not ignored"

	mkdir -p "${tmp:?}/notarepo"
	rejects notarepo "a git failure (not a repository)" "git ls-files failed"

	# One command fails while the rest work, on the clean repository: a
	# shim first on PATH exits non-zero when its arguments hold <word> and
	# runs the real command otherwise.
	# shim <name> <command> <word> <status> <text>
	shim()
	{
		real=$(command -v "$2")
		mkdir -p "${tmp:?}/shim-$1"
		printf '#!/bin/sh\ncase " $* " in *"%s"*) exit %s ;; esac\nexec "%s" "$@"\n' \
			"$3" "$4" "$real" > "${tmp:?}/shim-$1/$2"
		chmod 755 "${tmp:?}/shim-$1/$2"
		(PATH=$tmp/shim-$1:$PATH; rejects clean "a failing $1" "$5") || exit 1
	}
	shim ls-files git ' ls-files -z ' 128 'git ls-files failed'
	shim ls-files-s git ' ls-files -s ' 128 'git ls-files -s failed'
	shim check-ignore git ' check-ignore ' 128 'git check-ignore failed'
	shim tr tr '' 1 'tr failed'
	shim awk awk '' 2 'awk failed'
	shim check-ignore-settings git ' -q -- .claude/settings.local.json ' 128 'git check-ignore failed; cannot tell whether .claude/settings.local.json'
	shim grep-paths grep 'claude/memory' 2 'cannot scan the tracked paths'
	shim grep-gitlinks grep '^160000' 2 'cannot scan the index entries'

	# A signal while the real scan runs ends it there: status 1, no reason, no "ok".
	mkdir -p "${tmp:?}/shim-sig"
	printf '%s\n' '#!/bin/sh' 'case " $* " in *" -C . ls-files -z "*) kill -TERM "$PPID" ;; esac' \
		"exec \"$(command -v git)\" \"\$@\"" > "${tmp:?}/shim-sig/git"
	chmod 755 "${tmp:?}/shim-sig/git"
	rc=0
	out=$(PATH=${tmp:?}/shim-sig:$PATH NOMEM_SKIP_SELFTEST=1 TMPDIR=${tmp:?} sh "$self" 2>&1) || rc=$?
	if [ "$rc:$out" != 1: ]; then
		echo "$me: selftest: a TERM during the scan did not end it there, but: status $rc, $out" >&2
		exit 1
	fi
}

# NOMEM_SKIP_SELFTEST skips only the self-test (its signal case re-runs this
# script with it set); the real check below always runs.
[ -n "${NOMEM_SKIP_SELFTEST:-}" ] || ( selftest ) || exit 1
check . || exit 1
echo "$me: ok"
_ok=1
