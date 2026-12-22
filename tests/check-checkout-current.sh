#!/bin/sh
# Invariant: the SessionStart hook .claude/hooks/checkout-current.sh keeps
# the main checkout current with origin/main by fast-forward only, refuses
# every other case without moving HEAD or the working tree, and is
# registered in .claude/settings.json beside permission rules that are
# exactly the expected ones.
#
# The self-test runs in a subshell with the GIT_* repository and
# configuration variables unset, no global or system configuration, no git
# hooks, no signing, a synthetic author and committer, and HOME inside a
# private mktemp -d, on throwaway repositories there: a bare origin and
# clones of it. The hook must fast-forward a clean main that is behind
# (also with a hostile GIT_DIR, GIT_WORK_TREE and GIT_INDEX_FILE), writing
# nothing outside that clone, also over a tracked file that becomes a
# directory and, on a case-insensitive volume, a case-only rename; merge
# the commit it counted when a fetch lands at the merge (a shim); and
# report a current main. It must refuse, leaving HEAD and the working tree
# as they were, on tracked changes, a diverged main, a main ahead (never
# reported as updated), another branch, a HEAD that tracks
# .claude/memory/x.md, a failed fetch, a held index lock, a failing git
# status, ls-tree, symbolic-ref or rev-list (a shim), and a local file or
# link it does not track in the update's way: ignored at an added path or
# where a directory is needed, or ignored or untracked inside a directory
# that becomes a file. In a linked worktree it prints nothing. Every run
# must exit 0 and print no scratch path, so no remote URL.
#
# The real check then reads the hook and the settings file in this
# checkout: the hook holds no reset, rebase, checkout, switch, restore,
# stash, clean or pull, and each merge holds --ff-only and
# --no-overwrite-ignore in the command, not in a trailing comment;
# .claude/settings.json registers the hook for the startup and resume
# matchers with a timeout of at most 30 seconds, keeps the compact and
# Stop hooks and the PostToolUse pin-store prune of TASK319
# (pins-prune-after-merge.sh on Bash, timeout 120, tested by
# tests/check-pins-prune.sh), and its allow and deny lists are exactly
# the ones main had before the hook (this card adds no permission rule),
# each read with jq as a JSON value equal to its pin; and python3 parses it
# as JSON with NaN, Infinity and -Infinity refused, as ECMAScript's
# JSON.parse refuses them (FIX296), with no key given twice, and with no key
# at the top level or in permissions outside known_keys, so none that
# switches off the hooks or the permission rules (FIX394). check_settings
# holds all of these, and runs on bad copies too. It never runs the hook on
# this checkout, so it needs no network.
#
# Usage: tests/check-checkout-current.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
hook=$(pwd)/.claude/hooks/checkout-current.sh
settings=.claude/settings.json
me=check-checkout-current
tmp=$(mktemp -d "${TMPDIR:-/tmp}/ckcur.XXXXXX")
chmod 700 "${tmp:?}"
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
	echo "$me: $*" >&2
	exit 1
}

selftest()
{
	unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
		GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
		GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_DEFAULT_HASH GIT_TEMPLATE_DIR \
		GIT_AUTHOR_DATE GIT_COMMITTER_DATE GIT_SSH GIT_SSH_COMMAND GIT_ASKPASS \
		GIT_EDITOR GIT_SEQUENCE_EDITOR
	HOME=$tmp/home
	XDG_CONFIG_HOME=$tmp/home/.config
	GIT_CONFIG_GLOBAL=/dev/null
	GIT_CONFIG_NOSYSTEM=1
	GIT_CEILING_DIRECTORIES=$tmp
	GIT_AUTHOR_NAME=selftest
	GIT_AUTHOR_EMAIL=selftest@example.invalid
	GIT_COMMITTER_NAME=selftest
	GIT_COMMITTER_EMAIL=selftest@example.invalid
	GIT_MERGE_AUTOEDIT=no
	export HOME XDG_CONFIG_HOME GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM \
		GIT_CEILING_DIRECTORIES GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL \
		GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL GIT_MERGE_AUTOEDIT
	mkdir -p "${tmp:?}/home"

	g()
	{
		git -c core.hooksPath=/dev/null -c commit.gpgSign=false "$@"
	}
	# put <repo> <file> <text>: commit <file> holding <text>.
	put()
	{
		mkdir -p "$(dirname "${tmp:?}/$1/$2")"
		printf '%s\n' "$3" > "${tmp:?}/$1/$2"
		g -C "${tmp:?}/$1" add -- "$2"
		g -C "${tmp:?}/$1" commit -q -m "$3"
	}
	rev()
	{
		g -C "${tmp:?}/$1" rev-parse HEAD
	}
	clone()
	{
		for c in "$@"; do
			g clone -q --template= "${tmp:?}/origin.git" "${tmp:?}/$c"
		done
	}
	# run <repo> [NAME=value...]: run the hook on <repo>; it must exit 0
	# and print no scratch path, so no remote URL.
	run()
	{
		r=$1
		shift
		rc=0
		out=$(env "$@" CLAUDE_PROJECT_DIR="${tmp:?}/$r" "$hook" 2>&1 < /dev/null) || rc=$?
		[ "$rc" -eq 0 ] || fail "selftest: $r: the hook exited $rc"
		case $out in
		*ckcur.* | *origin.git* | *nowhere*) fail "selftest: $r: the hook printed a path or a remote URL" ;;
		esac
	}
	says()
	{
		case $out in
		*"$2"*) ;;
		*) fail "selftest: $1: expected \"$2\" in the hook's line, got: $out" ;;
		esac
	}
	still()
	{
		[ "$(rev "$1")" = "$2" ] || fail "selftest: $1: HEAD moved"
	}

	# origin: A (a.txt), M (adds .claude/memory/x.md), B (removes it, adds
	# b.txt and newdir/c.txt).
	g init -q --bare --template= "${tmp:?}/origin.git"
	g -C "${tmp:?}/origin.git" symbolic-ref HEAD refs/heads/main
	g init -q --template= "${tmp:?}/seed"
	g -C "${tmp:?}/seed" symbolic-ref HEAD refs/heads/main
	g -C "${tmp:?}/seed" remote add origin "${tmp:?}/origin.git"
	put seed a.txt one
	g -C "${tmp:?}/seed" push -q origin main
	a=$(rev seed)
	clone behind hostile dirty diverged other fetchfail wtmain shims inway leading \
		inlink leadlink locked
	put seed .claude/memory/x.md note
	g -C "${tmp:?}/seed" push -q origin main
	clone mem
	m=$(rev mem)
	g -C "${tmp:?}/seed" rm -q .claude/memory/x.md
	mkdir -p "${tmp:?}/seed/newdir"
	printf '%s\n' three > "${tmp:?}/seed/newdir/c.txt"
	g -C "${tmp:?}/seed" add -- newdir/c.txt
	put seed b.txt two
	g -C "${tmp:?}/seed" push -q origin main
	b=$(rev seed)
	clone current ahead

	# Making the marker touches the scratch directory itself, so that one
	# entry is left out; any file written under it still shows.
	touch "${tmp:?}/marker"
	run behind
	says behind "updated main from"
	still behind "$b"
	[ -z "$(find "${tmp:?}" -newer "${tmp:?}/marker" ! -path "${tmp:?}" ! -path "${tmp:?}/behind" ! -path "${tmp:?}/behind/*")" ] ||
		fail "selftest: behind: the hook wrote outside the checkout"

	g init -q --template= "${tmp:?}/decoy"
	g -C "${tmp:?}/decoy" symbolic-ref HEAD refs/heads/main
	put decoy a.txt decoy
	d=$(rev decoy)
	run hostile GIT_DIR="${tmp:?}/decoy/.git" GIT_WORK_TREE="${tmp:?}/decoy" \
		GIT_INDEX_FILE="${tmp:?}/decoy/.git/index"
	says hostile "updated main from"
	still hostile "$b"
	still decoy "$d"

	run current
	says current "already current"
	still current "$b"

	printf '%s\n' changed > "${tmp:?}/dirty/a.txt"
	run dirty
	says dirty "not updated, 2 commit(s) behind origin/main: tracked changes"
	still dirty "$a"
	[ "$(cat "${tmp:?}/dirty/a.txt")" = changed ] || fail "selftest: dirty: the change was lost"

	put diverged c.txt local
	c=$(rev diverged)
	run diverged
	says diverged "not updated, 2 commit(s) behind origin/main: main has diverged"
	still diverged "$c"

	put ahead c.txt ahead
	h=$(rev ahead)
	run ahead
	says ahead "not updated, 0 commit(s) behind origin/main: main has 1 local commit(s) not on origin/main"
	still ahead "$h"

	g -C "${tmp:?}/other" checkout -q -b feature
	run other
	says other "not updated, 2 commit(s) behind origin/main: the checkout is not on branch main"
	still other "$a"
	[ "$(g -C "${tmp:?}/other" symbolic-ref HEAD)" = refs/heads/feature ] ||
		fail "selftest: other: the branch changed"

	run mem
	says mem "not updated, 1 commit(s) behind origin/main: HEAD tracks files under .claude/memory/"
	still mem "$m"
	[ -f "${tmp:?}/mem/.claude/memory/x.md" ] || fail "selftest: mem: the memory file was deleted"

	# ign <repo> <path> [<target>]: an ignored local file at <path>, or an
	# ignored link there to <target>.
	ign()
	{
		mkdir -p "${tmp:?}/$1/.git/info"
		printf '%s\n' "$2" >> "${tmp:?}/$1/.git/info/exclude"
		if [ -n "${3:-}" ]; then
			ln -s "$3" "${tmp:?}/$1/$2"
		else
			printf 'local %s\n' "$2" > "${tmp:?}/$1/$2"
		fi
	}
	# keep <repo> <path> <behind> <sha>: with a local file or link at <path>,
	# the hook refuses, <behind> commit(s) behind, without naming <path>;
	# HEAD stays <sha> and the file stays byte for byte, or the link as it was.
	keep()
	{
		if [ -L "${tmp:?}/$1/$2" ]; then
			readlink "${tmp:?}/$1/$2" > "${tmp:?}/$1.keep"
		else
			cp -p "${tmp:?}/$1/$2" "${tmp:?}/$1.keep"
		fi
		run "$1"
		says "$1" "not updated, $3 commit(s) behind origin/main: local untracked or ignored files would be overwritten; update by hand"
		case $out in
		*"$2"*) fail "selftest: $1: the hook named the path: $out" ;;
		esac
		still "$1" "$4"
		if [ -L "${tmp:?}/$1/$2" ]; then
			readlink "${tmp:?}/$1/$2" | cmp -s "${tmp:?}/$1.keep" -
		else
			cmp -s "${tmp:?}/$1.keep" "${tmp:?}/$1/$2"
		fi || fail "selftest: $1: the local $2 was changed"
	}
	# b.txt, which the update starts tracking, and newdir, where the update
	# needs a directory for newdir/c.txt: a file, a dangling link, and a
	# link to an empty directory that must stay empty.
	ign inway b.txt
	keep inway b.txt 2 "$a"
	ign leading newdir
	keep leading newdir 2 "$a"
	ign inlink b.txt nowhere
	keep inlink b.txt 2 "$a"
	mkdir -p "${tmp:?}/linked"
	ign leadlink newdir "${tmp:?}/linked"
	keep leadlink newdir 2 "$a"
	[ -z "$(ls -A "${tmp:?}/linked")" ] || fail "selftest: leadlink: the update wrote through the link"

	# Another git process holds the index lock: the merge fails for a reason
	# other than a file in the way.
	: > "${tmp:?}/locked/.git/index.lock"
	run locked
	says locked "not updated, 2 commit(s) behind origin/main: git merge --ff-only failed (another git process may be running); update by hand"
	still locked "$a"

	g -C "${tmp:?}/fetchfail" fetch -q origin
	g -C "${tmp:?}/fetchfail" remote set-url origin "${tmp:?}/nowhere.git"
	run fetchfail
	says fetchfail "not updated, 2 commit(s) behind origin/main as of the last fetch: git fetch origin main failed"
	still fetchfail "$a"
	[ "$(g -C "${tmp:?}/fetchfail" rev-parse refs/remotes/origin/main)" = "$b" ] ||
		fail "selftest: fetchfail: origin/main moved"

	g -C "${tmp:?}/wtmain" checkout -q -b side
	g -C "${tmp:?}/wtmain" worktree add -q "${tmp:?}/wt" main
	run wt
	[ -z "$out" ] || fail "selftest: wt: the hook printed in a linked worktree: $out"
	still wt "$a"

	# A git subcommand that fails while the rest work: a shim first on PATH
	# exits 128 when its arguments hold <word> and runs git otherwise. The
	# range $a..$b fails only the count behind, and $b..$a only the count
	# of local commits after it.
	realgit=$(command -v git)
	i=0
	for w in status ls-tree symbolic-ref rev-list "$a..$b" "$b..$a"; do
		i=$((i + 1))
		mkdir -p "${tmp:?}/shim-$i"
		printf '#!/bin/sh\ncase " $* " in *" %s "*) exit 128 ;; esac\nexec "%s" "$@"\n' \
			"$w" "$realgit" > "${tmp:?}/shim-$i/git"
		chmod 755 "${tmp:?}/shim-$i/git"
		run shims PATH="${tmp:?}/shim-$i:$PATH"
		says "shims ($w)" "not updated"
		still shims "$a"
	done

	# Last, as they move origin/main past B. A tracked file the update
	# turns into a directory is not in the way (C: a.txt becomes
	# a.txt/d.txt).
	clone typechange
	g -C "${tmp:?}/seed" rm -q a.txt
	put seed a.txt/d.txt four
	g -C "${tmp:?}/seed" push -q origin main
	t=$(rev seed)
	run typechange
	says typechange "updated main from"
	still typechange "$t"

	# E turns the tracked directory newdir into a file, with an ignored and
	# an untracked file inside it.
	clone dirign dirmix
	ign dirign newdir/keep.o
	printf '%s\n' untracked > "${tmp:?}/dirmix/newdir/u.txt"
	g -C "${tmp:?}/seed" rm -q -r newdir
	put seed newdir five
	g -C "${tmp:?}/seed" push -q origin main
	keep dirign newdir/keep.o 1 "$t"
	keep dirmix newdir/u.txt 1 "$t"

	# G renames readme.txt (F) to README.txt. On a case-insensitive volume
	# the old file answers to the new name, and the update still goes on.
	put seed readme.txt six
	g -C "${tmp:?}/seed" push -q origin main
	clone case
	g -C "${tmp:?}/seed" mv readme.txt README.txt
	g -C "${tmp:?}/seed" commit -q -m rename
	g -C "${tmp:?}/seed" push -q origin main
	rn=$(rev seed)
	: > "${tmp:?}/CaseProbe"
	if [ -e "${tmp:?}/caseprobe" ]; then
		run case
		says case "updated main from"
		still case "$rn"
	else
		echo "$me: selftest: case: skipped, the scratch volume is case-sensitive"
	fi

	# The race: origin/main is at H when the hook counts, and a shim pushes
	# I and fetches it as the merge starts. The hook merges H, the commit
	# it counted, and says so.
	clone race
	put seed h.txt seven
	g -C "${tmp:?}/seed" push -q origin main
	h=$(rev seed)
	put seed i.txt eight
	mkdir -p "${tmp:?}/raceshim"
	printf '#!/bin/sh\ncase " $* " in *" merge "*) "%s" -C "%s" push -q origin main > /dev/null 2>&1; "%s" fetch -q origin main > /dev/null 2>&1 ;; esac\nexec "%s" "$@"\n' \
		"$realgit" "${tmp:?}/seed" "$realgit" "$realgit" > "${tmp:?}/raceshim/git"
	chmod 755 "${tmp:?}/raceshim/git"
	run race PATH="${tmp:?}/raceshim:$PATH"
	says race "updated main from $(printf '%.12s' "$rn") to $(printf '%.12s' "$h") (1 commit(s))"
	still race "$h"
	[ "$(g -C "${tmp:?}/race" rev-parse refs/remotes/origin/main)" = "$(rev seed)" ] ||
		fail "selftest: race: the shim did not fetch the newer commit"
}

# Not on the left of ||, so set -e holds inside: a failed setup step stops it.
( selftest )

# The hook runs no git command that can rewrite history or drop changes,
# and merges only by fast-forward, refusing to touch local files it does
# not track: a git subcommand (after any -c, -C or --option) on a line
# that is not a comment. A grep failure fails.
[ -f "$hook" ] || fail "the hook .claude/hooks/checkout-current.sh is missing"
grep -v '^[[:space:]]*#' "$hook" > "${tmp:?}/code" || fail "cannot read the hook"
pre='(^|[^A-Za-z0-9_-])git( +-c +[^ ]+| +-C +[^ ]+| +--[a-z-]+)* +'
rc=0
grep -Eq "${pre}(reset|rebase|checkout|switch|restore|stash|clean|pull)([^A-Za-z0-9-]|\$)" "${tmp:?}/code" || rc=$?
[ "$rc" -eq 1 ] || fail "the hook runs a git command it must never run (reset, rebase, checkout, switch, restore, stash, clean, pull), or grep failed"
# Every line that names a git merge, outside quoted text that expands
# nothing (a message), with its trailing comment cut: the merge command
# itself must hold both flags. There must be one.
sed -e 's/"[^"$`]*"//g' -e "s/'[^']*'//g" "${tmp:?}/code" > "${tmp:?}/lit" || fail "sed failed on the hook"
rc=0
grep -E "${pre}merge([^A-Za-z0-9-]|\$)" "${tmp:?}/lit" > "${tmp:?}/merges" || rc=$?
[ "$rc" -eq 0 ] || fail "the hook runs no merge, or grep failed"
sed 's/[[:space:]]#.*//' "${tmp:?}/merges" > "${tmp:?}/cut" || fail "sed failed on the hook"
for flag in --ff-only --no-overwrite-ignore; do
	rc=0
	grep -Evq -e "${pre}merge( +[^ ;&|()]+)* +$flag([^A-Za-z0-9-]|\$)" "${tmp:?}/cut" || rc=$?
	[ "$rc" -eq 1 ] || fail "the hook runs a merge without $flag in the command, or grep failed"
done

# The allow list is pinned once, in tests/pins/settings-allow.txt (one rule per line); tests/check-memory-rules.sh
# reads the same file. The memory-store rules in it are TASK127's; that check pins and justifies them.
# The deny list is written only in tests/pins/settings-deny.txt. Each list is
# read with jq, as Claude Code reads it, and compared, as a whole JSON value,
# with its pin: an array of one-line strings equal to the pin's lines.
pin=tests/pins/settings-allow.txt
[ -f "$pin" ] || fail "$pin is missing"
command -v jq > /dev/null 2>&1 || fail "jq is needed to read $settings the way Claude Code does"
deny_pin=tests/pins/settings-deny.txt
[ -f "$deny_pin" ] || fail "$deny_pin is missing"
# pin_ok <file> <key> <pin>: status 0 when permissions.<key>, as jq decodes
# it, is exactly the rules in <pin>.
pin_ok()
{
	jq -e --arg k "$2" --rawfile p "$3" '.permissions[$k] | type == "array"
		and all(type == "string" and (test("[\r\n]") | not))
		and . == ($p | rtrimstr("\n") | split("\n"))' "$1" > /dev/null 2>&1
}
# jq_list <file> <key>: permissions.<key> as jq decodes it, one quoted rule
# per line.
jq_list()
{
	jq -r --arg k "$2" '.permissions[$k][] | "\"" + . + "\""' "$1"
}
# The keys the settings may hold, at the top level (top.) and in permissions
# (permissions.). Any other key is refused, so one that switches off what
# this check pins ("disableAllHooks", or a "defaultMode" in permissions) is
# too. Add a key here on purpose only, and one that can switch something off
# only with a check of its value.
known_keys='top.permissions top.hooks permissions.allow permissions.deny'
# json_ok <file>: status 0 when python3 parses <file> as JSON, no object in
# it gives a key twice (a parser keeps one of the two values, so the other
# is hidden), and its keys are in known_keys; otherwise the reason is on
# standard error, for a parse error with its line and column. It refuses the
# bare constants NaN, Infinity and -Infinity, which python3's json module and
# jq accept and ECMAScript's JSON.parse refuses.
json_ok()
{
	python3 -I -c 'import json, sys
def refuse(c):
	raise ValueError("not JSON: " + c)
def once(pairs):
	d = {}
	for k, v in pairs:
		if k in d:
			raise ValueError("the key %s is given twice" % json.dumps(k))
		d[k] = v
	return d
try:
	with open(sys.argv[1], encoding="utf-8") as f:
		top = json.load(f, parse_constant=refuse, object_pairs_hook=once)
except ValueError as e:
	sys.exit(str(e))
for name, keys in (("top", top), ("permissions", top.get("permissions", {}))):
	for k in keys:
		if name + "." + k not in sys.argv[2].split():
			sys.exit("%s is not in known_keys, the pinned set in tests/check-checkout-current.sh" % json.dumps(name + "." + k))' "$1" "$known_keys"
}
command -v python3 > /dev/null 2>&1 || fail "python3 is needed to parse $settings strictly"
# check_settings <file>: every check of the settings file, on <file>. The
# self-cases below run it on bad copies, one for each line of it.
check_settings()
{
	why=$(json_ok "$1" 2>&1) || fail "$1 is refused: $why"
	# Every hook command, as "<event> <matcher> <script> <timeout>".
	hooks=$(awk '
		/^[[:space:]]*"[A-Za-z]+": \[[[:space:]]*$/ {
			k = $0; sub(/^[[:space:]]*"/, "", k); sub(/".*/, "", k)
			if (k != "hooks" && k != "allow" && k != "deny") { ev = k; m = "-" }
		}
		/"matcher":/ { m = $0; sub(/.*"matcher":[[:space:]]*"/, "", m); sub(/".*/, "", m) }
		/"command":/ {
			c = $0; sub(/.*\.claude\/hooks\//, "", c); sub(/[^A-Za-z0-9._-].*/, "", c)
			t = "-"
			if (match($0, /"timeout":[[:space:]]*[0-9]+/)) { t = substr($0, RSTART, RLENGTH); sub(/.*[^0-9]/, "", t) }
			print ev, m, c, t
		}' "$1")
	want=$(printf '%s\n' 'SessionStart compact session-context.sh -' \
		'SessionStart startup checkout-current.sh 30' \
		'SessionStart resume checkout-current.sh 30' \
		'PostToolUse Bash pins-prune-after-merge.sh 120' \
		'Stop - stop-invariants.sh 60')
	[ "$hooks" = "$want" ] || fail "the hooks in $1 are not the expected ones (checkout-current.sh for startup and resume, timeout 30; compact, PostToolUse and Stop unchanged); got: $hooks"
	pin_ok "$1" deny "$deny_pin" || fail "permissions.deny in $1 is not an array equal to the list pinned in $deny_pin"
	pin_ok "$1" allow "$pin" || fail "permissions.allow in $1 is not an array equal to the list pinned in $pin"
}
check_settings "$settings"

# Self-cases on copies of $settings, each built at one anchor.
# at_anchor <in> <line> <out> [<anchor>]: <in> with <line> inserted before its
# one line <anchor>, by default "  }," (the end of "permissions"; "}" is the
# end of the file's object), so a key on <line> comes after the real one; jq
# must still read the copy. The anchor on no line or on more than one fails,
# so a change of layout cannot make a case insert twice or not at all.
at_anchor()
{
	anchor=${4:-}
	[ -n "$anchor" ] || anchor='  },'
	n=$(grep -cxF -e "$anchor" "$1") || n=0
	[ "$n" -eq 1 ] || fail "selftest anchor not found: \"$anchor\" is on $n lines of $1, not one"
	INS=$2 ANCHOR=$anchor awk '$0 == ENVIRON["ANCHOR"] { print ENVIRON["INS"] } { print }' "$1" > "$3" || fail "awk failed"
	jq -e . "$3" > /dev/null 2>&1 || fail "selftest: $3 is not valid JSON to jq"
}
printf '%s\n' '{' '  "a": {' '  },' '  "b": {' '  },' '  "c": 1' '}' > "${tmp:?}/two.json"
printf '{}\n' > "${tmp:?}/none.json"
for f in two none; do
	out=$( (at_anchor "${tmp:?}/$f.json" '    , "x": 1' "${tmp:?}/$f.out") 2>&1) &&
		fail "selftest: the anchor was taken in $f.json"
	case $out in
	*"selftest anchor not found"*) ;;
	*) fail "selftest: $f.json: expected \"selftest anchor not found\", got: $out" ;;
	esac
done
# differs <name>: <name>.json is not the live file as data (its spelling
# aside); a case on a copy that is would test nothing.
differs()
{
	! jq -es '.[0] == .[1]' "$settings" "${tmp:?}/$1.json" > /dev/null 2>&1 ||
		fail "selftest: $1.json equals $settings as data, so its case is empty"
}
# A second key after the real one is refused, for each list: an empty
# array; one element with newlines in it; an object of strings. The last
# two decode, element by element and quoted, to the pinned rules' lines, so a
# check that compares text lines rather than JSON values passes them.
for key in deny allow; do
	[ "$key" = deny ] && p=$deny_pin || p=$pin
	smug=$(awk 'BEGIN { printf "[\"" } NR > 1 { printf "\\\"\\n\\\"" } { printf "%s", $0 } END { printf "\"]" }' "$p") ||
		fail "cannot read $p"
	obj=$(awk 'BEGIN { printf "{" } NR > 1 { printf ", " } { printf "\"%d\": \"%s\"", NR - 1, $0 } END { printf "}" }' "$p") ||
		fail "cannot read $p"
	at_anchor "$settings" "    , \"$key\": []" "${tmp:?}/dup$key.json"
	at_anchor "$settings" "    , \"$key\": $smug" "${tmp:?}/smug$key.json"
	at_anchor "$settings" "    , \"$key\": $obj" "${tmp:?}/obj$key.json"
	for f in "${tmp:?}/smug$key.json" "${tmp:?}/obj$key.json"; do
		[ "$(jq_list "$f" "$key")" = "$(sed 's/.*/"&"/' "$p")" ] ||
			fail "selftest: $f does not decode to the pinned rules' text"
	done
	jq -e --arg k "$key" '.permissions[$k] | type == "array" and length == 1' "${tmp:?}/smug$key.json" > /dev/null ||
		fail "selftest: smug$key.json is not a one-element $key array"
	jq -e --arg k "$key" '.permissions[$k] | type == "object"' "${tmp:?}/obj$key.json" > /dev/null ||
		fail "selftest: obj$key.json is not an object $key"
	for c in dup smug obj; do
		differs "$c$key"
		! pin_ok "${tmp:?}/$c$key.json" "$key" "$p" || fail "selftest: a duplicate $key key ($c) was accepted"
	done
done
# refused <name> <words>: check_settings refuses <name>.json and says <words>,
# so a line taken out of check_settings, or a copy refused for another
# reason, fails here.
refused()
{
	differs "$1"
	out=$( (check_settings "${tmp:?}/$1.json") 2>&1) && fail "selftest: $1.json was accepted"
	case $out in
	*"$2"*) ;;
	*) fail "selftest: $1.json: expected \"$2\", got: $out" ;;
	esac
}
# added <name> <line> <words> [<anchor>]: refused, on a copy at_anchor builds.
added()
{
	at_anchor "$settings" "$2" "${tmp:?}/$1.json" "${4:-}"
	refused "$1" "$3"
}
# changed <name> <filter> <words>: refused, on a copy jq makes of $settings,
# whatever its lists and hooks hold.
changed()
{
	jq "$2" "$settings" > "${tmp:?}/$1.json" || fail "selftest: jq failed on $1"
	refused "$1" "$3"
}
# The live file as jq writes it passes, so each copy jq makes below is
# refused for its change, not for its layout.
jq . "$settings" > "${tmp:?}/live.json"
( check_settings "${tmp:?}/live.json" )
changed deny '.permissions.deny += ["x"]' "permissions.deny in"
changed allow '.permissions.allow += ["x"]' "permissions.allow in"
# The hooks: all of them under an unknown key; a new event, its hook of
# another type; a hook less; a changed type; and a hook more, spelled with a
# blank before a colon, which jq does not write.
changed wrap '.hooks |= {x: .}' "the hooks in"
changed event '.hooks.x = [{hooks: [{type: "http", url: "x"}]}]' "the hooks in"
changed gone 'del(first(.hooks[][].hooks[]))' "the hooks in"
changed type 'first(.hooks[][].hooks[]).type += "x"' "the hooks in"
jq 'first(.hooks[][].hooks) += [{x: 1}]' "$settings" > "${tmp:?}/more.json"
at_anchor "${tmp:?}/more.json" '"type": "command", "command" : "x",' "${tmp:?}/blank.json" '            "x": 1'
refused blank "the hooks in"
# A top level or a permissions that is no object, and Python's own message
# for a syntax error, with the line and the column.
echo '[]' > "${tmp:?}/list.json"
refused list "is refused: the top level is not an object"
changed null '.permissions = null' "is refused: permissions is not an object"
printf '{\nx\n' > "${tmp:?}/syntax.json"
refused syntax "line 2 column 1 (char 2)"
# A bare NaN, Infinity or -Infinity, which jq reads as a number.
for v in NaN Infinity -Infinity; do
	added const "    , \"x\": $v" "not JSON: $v"
done
# A key outside known_keys, in permissions and at the top level.
changed bypass '.permissions.defaultMode = "bypassPermissions"' '"permissions.defaultMode" is not in known_keys'
changed newperm '.permissions.x = 1' '"permissions.x" is not in known_keys'
changed nohooks '.disableAllHooks = true' '"top.disableAllHooks" is not in known_keys'
changed newtop '.x = 1' '"top.x" is not in known_keys'
# A key given twice, whichever value a reader takes.
refused dupallow 'the key "allow" is given twice'
added dupmode '    , "defaultMode": "bypassPermissions", "defaultMode": "default"' 'the key "defaultMode" is given twice'
added dupperm '  , "permissions": {"defaultMode": "bypassPermissions"}' 'the key "permissions" is given twice' '}'
added duphooks '  , "hooks": {}' 'the key "hooks" is given twice' '}'
[ "${checked:-}" = "$settings" ] || fail "check_settings did not run on $settings"
echo "$me: ok"
