#!/bin/sh
# Invariant: the two identity checks are immune to the git environment and
# configuration of whoever runs them, and the real scan still reads the index
# it is handed.
#
# A pre-commit hook runs the checks with GIT_INDEX_FILE (and in some cases
# GIT_DIR, GIT_WORK_TREE, GIT_PREFIX) exported; a caller can also export
# GIT_CONFIG_* and GIT_AUTHOR_*/GIT_COMMITTER_* or have global or system
# configuration that turns on hooks, signing or colour. This runs
# tests/check-no-local-identity.sh and tests/check-pre-push-hook.sh with all
# of that set to hostile values: GIT_INDEX_FILE names a copy of the index in
# a temporary directory, the configuration points hooks at scripts that fail,
# signs with a program that fails, forces colour, and the author identity
# holds the self-tests' synthetic host name. Both must pass and the index
# copy must be byte-identical afterwards. Last, the real part of the gate
# check is run with synthetic names added to the real ones (its test-only
# YQ2_IDENTITY_TEST_HOST and YQ2_IDENTITY_TEST_USER), to show that a hit
# fails without printing the value, that a `hostname` on PATH is not read
# (the check runs /bin/hostname and /usr/bin/id by absolute path), that an
# unreadable name fails closed (YQ2_IDENTITY_TEST_TOOL), that a user name
# equal to origin's GitHub owner is skipped with a note that does not print
# it, and that another user name is not skipped even when the home ends in
# it. The same cases run again in a scratch repository whose origin names
# this host's login as its owner, so a host whose login is the owner handle
# (the M6 host) is tested on every host. Nothing in the repository is written.
#
# CHECK_IDENTITY_ENV_PRE_PUSH=0 leaves out the run of check-pre-push-hook.sh,
# which takes most of the time and reads no file of the documentation: the
# short check of a change of text sets it (scripts/test.sh, PERF16). It is
# ignored when that check left its cases to this one (GATE_PRE_PUSH_IN_IDENTITY_ENV,
# below), so they run in every gate that has them.
#
# Usage: tests/check-identity-env.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-identity-env

top=$(pwd -P)
gitdir=$(cd "$(git rev-parse --git-dir)" && pwd -P)
index=${GIT_INDEX_FILE:-$(git rev-parse --git-path index)}
[ -f "$index" ] || { echo "$me: cannot find the index"; exit 1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/identenv.XXXXXX")
# A shell error must not exit 0 (bash 3.2 loses the status in an EXIT trap).
_ok=0
trap 'rm -rf "$tmp"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
cp "$index" "$tmp/index"
cp "$index" "$tmp/index.orig"
mkdir "$tmp/hooks"
for h in pre-commit commit-msg pre-push post-commit; do
	printf '#!/bin/sh\necho hostile-hook-ran >&2\nexit 1\n' > "$tmp/hooks/$h"
	chmod +x "$tmp/hooks/$h"
done
cat > "$tmp/hostile.gitconfig" <<EOF
[core]
	hooksPath = $tmp/hooks
[commit]
	gpgSign = true
[tag]
	gpgSign = true
[gpg]
	program = false
[color]
	ui = always
[init]
	templateDir = $tmp/hooks-template
[grep]
	column = true
	lineNumber = true
[core]
	excludesFile = $tmp/excludes
EOF
printf '*\n' > "$tmp/excludes"
# The same configuration as the caller's own global files, for git to find
# if a check let it fall back to them. The home directory ends in the user
# name, as a real one does (the owner-handle skip of the gate check needs
# that; see home_is there).
hhome=$tmp/home/$(/usr/bin/id -un 2>/dev/null || true)
mkdir -p "$hhome" "$tmp/xdg/git"
cp "$tmp/hostile.gitconfig" "$hhome/.gitconfig"
cp "$tmp/hostile.gitconfig" "$tmp/xdg/git/config"

# redact: paths of this checkout and the temp directory become placeholders;
# a line holding the host or user name or the home path is withheld whole.
redact() {
	YQ2_P="$tmp
$top
$gitdir" YQ2_R="$(/bin/hostname -s 2>/dev/null || true)
$(/usr/bin/id -un 2>/dev/null || true)
${HOME:-}" awk '
	BEGIN { np = split(ENVIRON["YQ2_P"], p, "\n"); nr = split(ENVIRON["YQ2_R"], r, "\n") }
	{
		for (i = 1; i <= np; i++)
			while (p[i] != "" && (k = index($0, p[i])) > 0) $0 = substr($0, 1, k - 1) "<path>" substr($0, k + length(p[i]))
		l = tolower($0)
		for (i = 1; i <= nr; i++)
			if (length(r[i]) >= 3 && index(l, tolower(r[i]))) { print "  <line withheld: it holds an identity value>"; next }
		print "  " $0
	}'
}

fails=0
prepush=1
if [ "${CHECK_IDENTITY_ENV_PRE_PUSH:-}" = 0 ] && [ "${GATE_PRE_PUSH_IN_IDENTITY_ENV:-}" != 1 ]; then prepush=0; fi
# The gate sets this for the checks it runs (scripts/test.sh, TASK305), and
# check-pre-push-hook then leaves its cases to this check. Set it here too, so
# the `env -u` below is what makes the inner run execute them: with that `-u`
# dropped, or the skip made unconditional, the inner run prints the skip line
# and this check fails.
GATE_PRE_PUSH_IN_IDENTITY_ENV=1
export GATE_PRE_PUSH_IN_IDENTITY_ENV
for check in tests/check-no-local-identity.sh tests/check-pre-push-hook.sh; do
	[ "$prepush:$check" != 0:tests/check-pre-push-hook.sh ] || continue
	rc=0
	env -u GATE_PRE_PUSH_IN_IDENTITY_ENV GIT_INDEX_FILE="$tmp/index" GIT_DIR="$gitdir" GIT_WORK_TREE="$top" GIT_PREFIX=src/ \
		GIT_CONFIG_GLOBAL="$tmp/hostile.gitconfig" GIT_CONFIG_SYSTEM="$tmp/hostile.gitconfig" \
		GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0="$tmp/hooks" \
		GIT_CONFIG_KEY_1=commit.gpgSign GIT_CONFIG_VALUE_1=true \
		GIT_AUTHOR_NAME=zzq-synthetic-box GIT_AUTHOR_EMAIL=zzqa@zzq-synthetic-box.zzq \
		GIT_COMMITTER_NAME=zzq-synthetic-box GIT_COMMITTER_EMAIL=zzqa@zzq-synthetic-box.zzq \
		GIT_ALTERNATE_OBJECT_DIRECTORIES="$tmp/none" HOME="$hhome" XDG_CONFIG_HOME="$tmp/xdg" \
		"$check" > "$tmp/out" 2>&1 || rc=$?
	if [ "$rc" -ne 0 ]; then
		echo "$me: FAIL: $check failed under a hostile git environment; its output:"
		redact < "$tmp/out"
		fails=1
	fi
	if grep -q 'left to check-identity-env' "$tmp/out"; then
		echo "$me: FAIL: $check skipped its cases (the gate's skip handshake reached the inner run)"
		fails=1
	fi
	if ! cmp -s "$tmp/index" "$tmp/index.orig"; then
		echo "$me: FAIL: $check changed the index named by GIT_INDEX_FILE"
		fails=1
		cp "$tmp/index.orig" "$tmp/index"
	fi
done
# The real part of the gate check, with synthetic names added to the real
# ones: a hit fails and is reported without the value; a `hostname` on PATH
# is not read; an unreadable name fails closed.
mkdir "$tmp/bin"
shim() { # $1 = command, $2 = what it prints ("" = fails)
	if [ -n "$2" ]; then
		printf '#!/bin/sh\necho %s\n' "$2" > "$tmp/bin/$1"
	else
		printf '#!/bin/sh\nexit 1\n' > "$tmp/bin/$1"
	fi
	chmod +x "$tmp/bin/$1"
}
gate() { # $1 = label, $2 = wanted status, $3 = text the output must hold, [$4 = HOME]
	# HOME defaults to one ending in the real login, as a real run has: the
	# check's owner-handle skip of the real user name needs that (home_is), so
	# on a host whose login is origin's owner handle any other HOME makes the
	# real name a hit in the tree, whatever the case tests.
	# $chk: the check to run, tests/check-no-local-identity.sh unless the
	# owner-handle host fixture below names its copy. That copy runs with the
	# git environment unset, so it scans its own repository. Its self-test,
	# most of its time, ran in the loop above.
	rc=0
	if [ -n "${chk:-}" ]; then
		( unset $(git rev-parse --local-env-vars); PATH="$tmp/bin:$PATH" HOME="${4:-$hhome}" "$chk" --no-selftest ) > "$tmp/out" 2>&1 || rc=$?
	else
		PATH="$tmp/bin:$PATH" HOME="${4:-$hhome}" tests/check-no-local-identity.sh --no-selftest > "$tmp/out" 2>&1 || rc=$?
	fi
	if [ "$rc" -ne "$2" ] || ! grep -q "$3" "$tmp/out"; then
		echo "$me: FAIL: $1: status $rc, wanted $2 and \"$3\"; its output:"
		redact < "$tmp/out"
		fails=1
	fi
	if grep -qi zzq-synthetic-box "$tmp/out"; then
		echo "$me: FAIL: $1: the output printed the matched value"
		fails=1
	fi
}
names() { # $1 = host name, $2 = user name: added to the real ones
	YQ2_IDENTITY_TEST_HOST=$1
	YQ2_IDENTITY_TEST_USER=$2
	export YQ2_IDENTITY_TEST_HOST YQ2_IDENTITY_TEST_USER
}
# The self-tests of these checks hold the synthetic host name, so it is a hit.
# The other two values are split in this file so the tree does not hold them.
names zzq-synthetic-box "zzqno""body"
gate "a host name found in tracked files" 1 "tracked files contain this machine's identity"
# The same name from a `hostname` (and a `whoami`) on PATH is not read.
names "zzqno""host" "zzqno""body"
shim hostname zzq-synthetic-box
shim whoami zzq-synthetic-box
gate "a host name from a hostname on PATH is not read" 0 "check-no-local-identity: ok"
rm -f "$tmp/bin/hostname" "$tmp/bin/whoami"
YQ2_IDENTITY_TEST_TOOL=host-missing
export YQ2_IDENTITY_TEST_TOOL
gate "host name unreadable" 1 "cannot read this machine's host name"
YQ2_IDENTITY_TEST_TOOL=user-empty
gate "user name unreadable" 1 "cannot read the local user name"
unset YQ2_IDENTITY_TEST_TOOL
# A user name that is not origin's owner, with a home ending in it: nothing is
# skipped, so no note (the note needs owner_is as well as home_is). That home
# does not end in the real login, so where the login is origin's owner handle
# the real name is word-tested, and the tree holds it: the run reports hits.
owner=$(git remote get-url origin 2>/dev/null | sed -nE 's#^.*github\.com[:/]([A-Za-z0-9-]+)/[^/]+$#\1#p') || owner=
login=$(/usr/bin/id -un 2>/dev/null || true)
if [ -n "$owner" ] && [ "$(printf '%s' "$login" | tr 'A-Z' 'a-z')" = "$(printf '%s' "$owner" | tr 'A-Z' 'a-z')" ]; then
	gate "a user name that is not the owner, home ending in it (the login is the owner)" 1 "tracked files contain this machine's identity" "/zzqno""home/zzqno""body"
else
	gate "a user name that is not the owner, home ending in it" 0 "check-no-local-identity: ok" "/zzqno""home/zzqno""body"
fi
if grep -q "skipped" "$tmp/out"; then
	echo "$me: FAIL: a user name that is not the owner, home ending in it: the skip note was printed"
	fails=1
fi
# The user name is the owner handle of origin's GitHub address and the last
# component of the home path: the user-name word test is skipped and a note
# says so, without the value. When origin names no GitHub owner these tests
# are not run, and a line says so.
if [ -n "$owner" ]; then
	names "zzqno""host" "$owner"
	gate "the user name is the owner handle" 0 "the user-name word test is skipped" "/zzqno""home/$owner"
	if grep -qiF -e "$owner" "$tmp/out"; then
		echo "$me: FAIL: the user name is the owner handle: the output printed the user name"
		fails=1
	fi
	# A home path that does not end in the user name: nothing is skipped.
	gate "the owner handle, home elsewhere" 1 "tracked files contain this machine's identity" "/zzqno""home"
	if grep -q "skipped" "$tmp/out"; then
		echo "$me: FAIL: the owner handle, home elsewhere: the skip note was printed"
		fails=1
	fi
else
	echo "$me: not run: the owner-handle note tests (origin names no GitHub owner)"
fi

# A host whose login is origin's GitHub owner handle (the M6 host's case), made
# on any host: a scratch repository whose origin names the login as its owner
# and whose one tracked file holds it, both built at run time and never
# printed. The check copied there scans that repository. The login is the
# real one, read by absolute path like the check reads it ($login, above).
case $login in
'' | ? | ?? | *[!A-Za-z0-9-]*)
	# the check skips a word shorter than 3 characters, so such a login is not tested
	echo "$me: not run: the owner-handle host tests (the login is not a GitHub handle of 3 or more characters)"
	;;
*)
	# The fixture's one tracked file holds the login alone; a host name found
	# in it would be a hit too, so then the fixture cannot judge the user-name
	# rule and is not run.
	fhost=$(/bin/hostname -s 2>/dev/null || true)
	if [ -n "$fhost" ] && printf '%s' "$login" | grep -qiF -e "$fhost"; then
		echo "$me: not run: the owner-handle host tests (the host name is part of the login)"
		login=
	fi
	if [ -n "$login" ]; then
		ofx=$tmp/ownerhost
		if ! (
			unset $(git rev-parse --local-env-vars)
			GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 HOME=$tmp XDG_CONFIG_HOME=$tmp/noxdg
			export GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM HOME XDG_CONFIG_HOME
			git init -q --template= "$ofx" && git -C "$ofx" config maintenance.auto false &&
				mkdir -p "$ofx/tests" &&
				cp tests/check-no-local-identity.sh "$ofx/tests/" &&
				printf '%s\n' "$login" > "$ofx/README.md" &&
				git -C "$ofx" add README.md tests/check-no-local-identity.sh &&
				git -C "$ofx" remote add origin "https://github.com/$login/quake2.git"
		); then
			echo "$me: FAIL: cannot build the owner-handle host fixture"
			fails=1
		fi
		chk=$ofx/tests/check-no-local-identity.sh
		names "zzqno""host" "zzqno""body"
		shim hostname zzq-synthetic-box
		shim whoami zzq-synthetic-box
		gate "owner-handle login: a hostname on PATH is not read" 0 "check-no-local-identity: ok"
		rm -f "$tmp/bin/hostname" "$tmp/bin/whoami"
		gate "owner-handle login, home ending in it: the login's word test is skipped" 0 "the user-name word test is skipped" "$hhome"
		gate "owner-handle login, home elsewhere: the login is word-tested" 1 "tracked files contain this machine's identity" "/zzqno""home"
		gate "owner-handle login, another word with the home ending in it: the login is word-tested" 1 "tracked files contain this machine's identity" "/zzqno""home/zzqno""body"
		if grep -q "skipped" "$tmp/out"; then
			echo "$me: FAIL: owner-handle login, another word with the home ending in it: the skip note was printed"
			fails=1
		fi
		chk=
	fi
	;;
esac

[ "$fails" -eq 0 ] || exit 1
[ "$prepush" = 1 ] || echo "$me: tests/check-pre-push-hook.sh not run here: CHECK_IDENTITY_ENV_PRE_PUSH=0, no file of the change is one it reads"
echo "$me: ok"
_ok=1
