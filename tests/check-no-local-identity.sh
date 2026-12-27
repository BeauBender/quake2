#!/bin/sh
# Invariant: no tracked file, text or binary, carries the working machine's
# identity.
#
# The repository is public. The words looked for are read at run time and
# never written anywhere: the output of `/bin/hostname -s` (substring), the
# output of `/usr/bin/id -un` (whole word or path component only, so a short
# common user name does not flag ordinary prose) and the path in $HOME
# (substring). The two tools are run by absolute path, never looked up on
# PATH, so the identity shim's `hostname` and `whoami` cannot stand in for
# them (see real_names). All are
# fixed strings compared case-insensitively; a word shorter than three
# characters is skipped. The content scanned is the staged content (the
# index blobs), not the working tree: regular files through `git grep
# --cached`, and the target of every tracked symbolic link (mode 120000)
# read from its blob with `git cat-file`. Binary files (a NUL byte in the
# index blob) are scanned like text, as bytes (`git grep -a`, lines split at
# newlines, so the user name is still a whole word or path component), and
# git's own binary test is not used, so a committed .gitattributes (`-diff`,
# `binary`) cannot take a file out of the scan. A link target is reported as line 1 of the link. An index blob
# that cannot be read (missing or corrupt) refuses: the check never reports
# clean on what it could not read.
# File contents are reported as file:line and the kind of value, file names
# only as a count; a file whose own name holds a value is reported as
# "<withheld file name>:line". Nothing printed carries the matched text. If
# the host name or the user name cannot be read (the tool is missing, fails
# or prints nothing) the check fails, as the push hook does.
#
# Test-only environment (the hooks' self-tests): YQ2_IDENTITY_TEST_HOST and
# YQ2_IDENTITY_TEST_USER name one more host name and user name to look for,
# under the same rules (the owner-handle skip is judged for each user name on
# its own); they are only ever added to the real names. YQ2_IDENTITY_TEST_TOOL
# breaks one tool (see real_names), which can only make the check fail.
#
# The real scan reads the index git hands it, so from a pre-commit hook it
# sees the blobs being committed, whatever the working tree holds. The names
# are read first (an unreadable one fails at once); the self-test runs next, in a subshell
# with every GIT_* variable unset and no global or system configuration, on a
# throwaway repository under mktemp -d with synthetic names.
#
# The owner handle: when the user name equals, case-insensitively, the owner
# segment of the GitHub address of the remote "origin" (see owner_is; read
# from the repository's configuration, never from tracked content), it is a
# public handle and is in the tree by necessity (links, credits), so the
# user-name word test is skipped and a note says so (without the value). The
# host-name and home-path tests still run, and the user name is still
# withheld from any file name printed. The skip also needs the last path
# component of $HOME to be the user name (see home_is for what that does
# and does not cover); otherwise, or if the owner cannot be determined,
# nothing is skipped. The push hook applies the same rule.
#
# Limit: a machine whose host or user name is an ordinary word of this
# repository's text (for example a generic container or CI name) cannot
# pass; give the machine another name (see
# docs/decisions/0005-push-identity-hook.md).
#
# The push-time twin of this check is .githooks/pre-push; its self-test is
# tests/check-pre-push-hook.sh.
#
# Usage: tests/check-no-local-identity.sh [--no-selftest]
# --no-selftest leaves out the self-test, never the scan: for the cases of
# tests/check-identity-env.sh, which runs the check whole once before them.
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-no-local-identity
case $#:${1:-} in 0: | 1:--no-selftest) ;; *) echo "$me: usage: tests/check-no-local-identity.sh [--no-selftest]"; exit 2 ;; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/noident.XXXXXX")
# A shell error must not exit 0 (bash 3.2 loses the status in an EXIT trap).
_ok=0
trap 'rm -rf "$tmp"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
us=$(printf '\037')
nl='
'

# ---- owner_is: the same text in tests/check-no-local-identity.sh and in
# .githooks/pre-push (tests/check-pre-push-hook.sh compares them). ----------
# owner_is <dir> <user>: true when <user> equals, ASCII case-insensitively,
# the owner segment of the GitHub address of the remote "origin" of the
# repository at <dir>. The address is the one git itself resolves (`git
# remote get-url`, so a url.<base>.insteadOf rewrite applies) from the
# repository's own configuration, which no commit or push can change. Only
# https://, ssh:// and git:// URLs and the scp-like form whose host is
# github.com and whose path is exactly <owner>/<repository> count. Anything
# else is undeterminable and false: no origin, more than one URL, a local path
# or file:// URL, another host (an ssh alias included), or a git error.
owner_is() {
	_ou=$(git -C "$1" remote get-url --all origin 2>/dev/null) || return 1
	case $_ou in
	*"$nl"*) return 1 ;;
	esac
	_oo=$(printf '%s\n' "$_ou" | tr 'A-Z' 'a-z' | sed -nE \
		-e 's#^(https|ssh|git)://([^/@]*@)?github\.com(:[0-9]+)?/([a-z0-9-]+)/[a-z0-9._-]+/?$#\4#p' \
		-e 's#^([^/@:]*@)?github\.com:([a-z0-9-]+)/[a-z0-9._-]+/?$#\2#p') || return 1
	[ -n "$_oo" ] && [ "$_oo" = "$(printf '%s' "$2" | tr 'A-Z' 'a-z')" ]
}
# home_is <home> <user>: true only when the last path component of <home>
# equals <user>, ASCII case-insensitively; nothing else about <home> is
# checked. <home> is $HOME, which the threat model of
# docs/decisions/0005-push-identity-hook.md trusts to be this account's home
# directory, so the home-path test then refuses a path under it as $HOME
# spells it. False for an empty <user> and for a <home> that is empty, `/`,
# ends in `/` or has another last component; the user-name word test is then
# not skipped. Not covered (with the skip on, such a path is not refused): a
# $HOME elsewhere that ends in the user name, a symlinked or non-canonical
# spelling of the home, and the dash-encoded form of the home path (as some
# tools write it in directory names). The follow-up card "Identity check:
# take the home directory from the user database and catch its dash-encoded
# form" tracks them.
home_is() {
	[ -n "$2" ] && [ "$(printf '%s' "${1##*/}" | tr 'A-Z' 'a-z')" = "$(printf '%s' "$2" | tr 'A-Z' 'a-z')" ]
}
# ---- end of owner_is. ------------------------------------------------------

# ---- real_names: the same text in tests/check-no-local-identity.sh and in
# .githooks/pre-push (tests/check-pre-push-hook.sh compares them). ----------
# real_names: sets yq2_host to the output of `/bin/hostname -s` and yq2_user
# to that of `/usr/bin/id -un`, each empty when its tool is missing, fails or
# prints nothing (the caller then refuses). The tools are run by absolute
# path, never looked up on PATH: the identity shim
# (.claude/rules/no-machine-names.md) puts a `hostname` that prints the
# machine token and a `whoami` that prints `agent` first on PATH for every
# call that writes a marker, so a PATH lookup would compare a marker against
# its own pseudonym, and refuse it, and would compare nothing against the
# real names. `/bin/hostname -s` is the program `hostname -s` ran without the
# shim, so the host name compared is the same one; `id -un` is the POSIX
# spelling of `whoami`. Test-only: YQ2_IDENTITY_TEST_TOOL=host-missing,
# host-empty, user-missing or user-empty runs, in place of that tool, a path
# that cannot exist (below /dev/null) or /usr/bin/true, which prints nothing;
# any other value is ignored. Either way that name comes out empty, so the
# seam can only make the caller refuse.
real_names() {
	_ht=/bin/hostname
	_ut=/usr/bin/id
	case ${YQ2_IDENTITY_TEST_TOOL:-} in
	host-missing) _ht=/dev/null/hostname ;;
	host-empty) _ht=/usr/bin/true ;;
	user-missing) _ut=/dev/null/id ;;
	user-empty) _ut=/usr/bin/true ;;
	esac
	yq2_host=$("$_ht" -s 2>/dev/null) || yq2_host=
	yq2_user=$("$_ut" -un 2>/dev/null) || yq2_user=
}
# ---- end of real_names. ----------------------------------------------------

# scan_repo <dir> <host> <user> <home> [<host> <user>]: prints "path:line
# (kind)" for each hit in the staged files (text or binary) and link targets of the
# repository at <dir>, and "N tracked file name(s) (kind)" for file names;
# never the matched text. Returns 1 if any hit, 2 if <dir> is not a repository
# or a git or grep call fails (said on stderr). The optional second host and
# user name (the test-only words) are looked for under the same rules. The
# word test of a user name is skipped when owner_is <dir> <user> and home_is
# <home> <user>, for each user name on its own; that name is then still
# withheld from the file names printed, as every word is.
scan_repo() {
	_hits=0
	: > "$tmp/hits"
	: > "$tmp/words"
	# One listing gives the names and the symbolic links (mode 120000):
	# "<mode> <id> <stage><TAB><path>", each entry ended by NUL.
	git -C "$1" ls-files -s -z > "$tmp/ls.z" 2>/dev/null || { echo "$me: git ls-files failed" >&2; return 2; }
	tr '\000' '\n' < "$tmp/ls.z" > "$tmp/ls"
	sed 's/^[0-7]* [0-9a-f]* [0-3]	//' "$tmp/ls" > "$tmp/names"
	sed -n "s/^120000 \([0-9a-f]*\) [0-3]	/\1$us/p" "$tmp/ls" > "$tmp/links"
	# Every blob the index names must be readable: git grep reports a missing
	# one on stderr and exits 1, its no-match status. The ids of all entries
	# but gitlinks (mode 160000, a commit of another repository, which git
	# grep does not read) go to `git cat-file --batch-check`, which prints
	# "<id> missing" for one it cannot find or whose header it cannot read;
	# anything but a blob refuses. Stderr is not judged: git also warns there
	# about a configured alternate object directory that does not exist,
	# which loses no object. A blob whose header reads but whose body is
	# corrupt makes git grep die (status 128), which refuses below.
	sed -nE 's/^(100644|100755|120000) ([0-9a-f]+) [0-3]	.*/\2/p' "$tmp/ls" > "$tmp/ids" 2>/dev/null ||
		{ echo "$me: cannot list the index blobs" >&2; return 2; }
	git -C "$1" cat-file --batch-check='%(objecttype) %(objectname)' < "$tmp/ids" > "$tmp/types" 2>/dev/null ||
		{ echo "$me: git cat-file failed" >&2; return 2; }
	# One answer per id: a short output would hide a blob from the check.
	[ "$(wc -l < "$tmp/types")" -eq "$(wc -l < "$tmp/ids")" ] ||
		{ echo "$me: git cat-file answered for fewer blobs than asked" >&2; return 2; }
	_st=0
	grep -qvE '^blob [0-9a-f]+$' "$tmp/types" || _st=$?
	[ "$_st" -eq 1 ] || { echo "$me: an index blob is missing or not a blob" >&2; return 2; }
	for _spec in "host:-iF:$2" "user:-iwF:$3" "home:-iF:$4" "host:-iF:${5:-}" "user:-iwF:${6:-}"; do
		_kind=${_spec%%:*}
		_rest=${_spec#*:}
		_mode=${_rest%%:*}
		_word=${_rest#*:}
		[ "${#_word}" -ge 3 ] || continue
		printf '%s\n' "$_word" >> "$tmp/words"
		if [ "$_kind" = user ] && owner_is "$1" "$_word" && home_is "$4" "$_word"; then continue; fi
		# -z ends the path and the line number with NUL, so a colon in a path
		# cannot shift the fields; awk keeps the first two fields only. -a:
		# git's own binary test honours .gitattributes, so it is not used.
		_st=0
		git -C "$1" -c color.ui=false grep --cached --no-color -a -nz "$_mode" -e "$_word" -- . > "$tmp/grep" 2>/dev/null || _st=$?
		case $_st in
		0) tr '\000' '\037' < "$tmp/grep" | awk -F '\037' -v k="$_kind" '{ print $1 "\037" $2 "\037" k }' >> "$tmp/hits" ;;
		1) ;;
		*) echo "$me: git grep failed" >&2; return 2 ;;
		esac
		# git grep skips symbolic links; their target is the link's blob.
		while IFS=$us read -r _id _lp; do
			git -C "$1" cat-file blob "$_id" > "$tmp/link" 2>/dev/null || { echo "$me: git cat-file failed" >&2; return 2; }
			_st=0
			grep -q "$_mode" -e "$_word" < "$tmp/link" || _st=$?
			case $_st in
			0) printf '%s\037%s\037%s\n' "$_lp" 1 "$_kind" >> "$tmp/hits" ;;
			1) ;;
			*) echo "$me: grep failed" >&2; return 2 ;;
			esac
		done < "$tmp/links"
		# File names count too; only how many, never which.
		_st=0
		_n=$(grep -c "$_mode" -e "$_word" < "$tmp/names") || _st=$?
		case $_st in
		0) echo "$_n tracked file name(s) ($_kind)"; _hits=1 ;;
		1) ;;
		*) echo "$me: grep failed" >&2; return 2 ;;
		esac
	done
	# Contents, binary blobs included (git grep -a reads them as bytes): each
	# hit's path must name an index entry, so a path git printed in a form
	# this loop cannot read back refuses; withhold a path that itself holds a
	# value. ":0:" names the stage-0 entry, so no path is read as a stage.
	while IFS=$us read -r _p _l _k; do
		git -C "$1" cat-file -e ":0:$_p" 2>/dev/null || { echo "$me: git cat-file failed" >&2; return 2; }
		_shown=$_p
		_st=0
		printf '%s\n' "$_p" | grep -qiF -f "$tmp/words" || _st=$?
		case $_st in
		0) _shown='<withheld file name>' ;;
		1) ;;
		*) echo "$me: grep failed" >&2; return 2 ;;
		esac
		echo "$_shown:$_l ($_k)"
		_hits=1
	done < "$tmp/hits"
	return "$_hits"
}

# ---- The real names, read first: an unreadable one fails at once. ---------
real_names
host=$yq2_host
user=$yq2_user
if [ -z "$host" ]; then
	echo "$me: cannot read this machine's host name (/bin/hostname -s); refusing rather than checking less"
	exit 1
fi
if [ -z "$user" ]; then
	echo "$me: cannot read the local user name (/usr/bin/id -un); refusing rather than checking less"
	exit 1
fi

# ---- Self-test: a synthetic identity in a throwaway repository. ----------
if [ $# -eq 0 ]; then
(
	for _v in $(env | sed -n 's/^\(GIT_[A-Za-z0-9_]*\)=.*/\1/p'); do
		unset "$_v"
	done
	mkdir "$tmp/tpl"
	export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TEMPLATE_DIR="$tmp/tpl" XDG_CONFIG_HOME="$tmp/xdg"
	r=$tmp/r
	syn=zzq-synthetic-box
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	expect() { # $1 = want status, $2 = label, $3 = file of wanted output; rest = scan args
		_want=$1; _label=$2; _wantf=$3; shift 3
		_got=0
		scan_repo "$r" "$@" > "$tmp/out" 2> "$tmp/err" || _got=$?
		[ "$_got" -eq "$_want" ] || { echo "$me: self-test '$_label' wanted status $_want, got $_got"; exit 1; }
		sort "$tmp/out" > "$tmp/out.s"
		sort "$_wantf" | cmp -s - "$tmp/out.s" || { echo "$me: self-test '$_label' printed other lines than wanted"; exit 1; }
	}
	: > "$tmp/none"
	printf 'ordinary text\nthe zzquserless sentence\n' > "$r/clean.txt"
	git -C "$r" add clean.txt
	expect 0 "clean tree" "$tmp/none" "$syn" zzquser /home/zzqhome

	printf 'built on ZZQ-Synthetic-Box today\n' > "$r/leak.txt"
	printf 'line one\nbuilt in /home/zzqhome/src\n' > "$r/notes:v2.txt"
	printf 'path /srv/zzquser/data\n' > "$r/comp.txt"
	printf 'zzquserful and zzquser_x and xzzquser\n' > "$r/longer.txt"
	printf 'inzzq-synthetic-box2 and x/home/zzqhomey\n' > "$r/sub.txt"
	printf 'clean\n' > "$r/$syn.txt"
	mkdir "$r/$syn"
	printf 'built on %s\n' "$syn" > "$r/$syn/notes.txt"
	printf 'clean\n' > "$r/$(printf '\303\251')zzquser.txt"
	printf 'binary \000 %s\n' "$syn" > "$r/blob.bin"
	printf 'attr.txt -diff\nattr2.txt binary\n' > "$r/.gitattributes"
	printf 'on %s\n' "$syn" > "$r/attr.txt"
	printf 'on %s\n' "$syn" > "$r/attr2.txt"
	git -C "$r" add -A
	cat > "$tmp/want" <<-EOF
	leak.txt:1 (host)
	notes:v2.txt:2 (home)
	comp.txt:1 (user)
	sub.txt:1 (host)
	sub.txt:1 (home)
	<withheld file name>:1 (host)
	attr.txt:1 (host)
	attr2.txt:1 (host)
	blob.bin:1 (host)
	2 tracked file name(s) (host)
	1 tracked file name(s) (user)
	EOF
	expect 1 "every kind of hit, nothing else" "$tmp/want" "$syn" zzquser /home/zzqhome
	# The second host and user name (the test-only words): the same rules.
	expect 1 "the second host and user name, under the same rules" "$tmp/want" zzqnone zzqnone /home/zzqhome "$syn" zzquser
	cat > "$tmp/want" <<-EOF
	notes:v2.txt:2 (home)
	sub.txt:1 (home)
	EOF
	expect 1 "content hits alone" "$tmp/want" zzqnone zzqnone /home/zzqhome
	expect 0 "words shorter than three characters are skipped" "$tmp/none" zz zz zz
	expect 0 "empty words are skipped" "$tmp/none" '' '' ''

	# Binary blobs (a NUL byte) are scanned as bytes: the host name and the
	# home path as substrings, the user name as a path component, as in text.
	r=$tmp/r6
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	printf '\000\001\002zzquserful and xzzquser zzq-synthetic-bo \377\n' > "$r/clean.bin"
	git -C "$r" add -A
	expect 0 "a clean binary" "$tmp/none" "$syn" zzquser /home/zzqhome
	printf '\000built in /home/zzqhome/src\n' > "$r/lead.bin"
	printf '\177ELF\000\000\001on ZZQ-SYNTHETIC-BOX\000\n' > "$r/host.bin"
	printf 'zzq\000\001/srv/zzquser/data\000\n' > "$r/comp.bin"
	git -C "$r" add -A
	cat > "$tmp/want" <<-EOF
	lead.bin:1 (home)
	host.bin:1 (host)
	comp.bin:1 (user)
	EOF
	expect 1 "binary blobs, scanned as bytes" "$tmp/want" "$syn" zzquser /home/zzqhome
	r=$tmp/r

	# Staged content counts, not the working tree; and link targets count.
	r=$tmp/r2
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	printf 'clean\n' > "$r/clean.txt"
	ln -s ../zzquserful/x "$r/clean-link"
	git -C "$r" add -A
	expect 0 "a clean symbolic link" "$tmp/none" "$syn" zzquser /home/zzqhome
	ln -s "/srv/zzquser/$syn" "$r/leak-link"
	git -C "$r" add -A
	cat > "$tmp/want" <<-EOF
	leak-link:1 (host)
	leak-link:1 (user)
	EOF
	expect 1 "a symbolic link whose target holds a value" "$tmp/want" "$syn" zzquser /home/zzqhome
	git -C "$r" rm -q --cached leak-link
	rm "$r/leak-link"
	for _f in staged staged-nul staged-gone 1:staged; do
		printf 'built on %s\n' "$syn" > "$r/$_f.txt"
	done
	git -C "$r" add -A
	printf 'clean\n' > "$r/staged.txt"
	printf 'clean \000\n' > "$r/staged-nul.txt"
	rm "$r/staged-gone.txt"
	cat > "$tmp/want" <<-EOF
	staged.txt:1 (host)
	staged-nul.txt:1 (host)
	staged-gone.txt:1 (host)
	1:staged.txt:1 (host)
	EOF
	expect 1 "staged blobs, working files cleaned or removed" "$tmp/want" "$syn" zzquser /home/zzqhome
	r=$tmp/r3
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	_id=$(printf 'zzq/target' | git -C "$r" hash-object -w --stdin)
	git -C "$r" update-index --add --cacheinfo "120000,$_id,dangling-link"
	rm -f "$r/.git/objects/$(printf '%s' "$_id" | cut -c1-2)/$(printf '%s' "$_id" | cut -c3-)"
	expect 2 "an unreadable link blob" "$tmp/none" "$syn" zzquser /home/zzqhome
	# A regular file's blob missing or corrupt: git grep says so on stderr
	# and, for a missing one, exits 1 as for no match. Refused either way; the
	# same index with the blob readable again is accepted.
	rm -f "$r/.git/index"
	_id=$(printf 'zzq gone\n' | git -C "$r" hash-object -w --stdin)
	_of="$r/.git/objects/$(printf '%s' "$_id" | cut -c1-2)/$(printf '%s' "$_id" | cut -c3-)"
	git -C "$r" update-index --add --cacheinfo "100644,$_id,zzq-gone.txt"
	rm -f "$_of"
	expect 2 "a missing index blob" "$tmp/none" "$syn" zzquser /home/zzqhome
	printf 'zzq not a zlib stream\n' > "$_of"
	expect 2 "a corrupt index blob" "$tmp/none" "$syn" zzquser /home/zzqhome
	# A header that decodes over a zlib stream cut short: --batch-check
	# still says "blob", so only git grep dying (status 128) can refuse it.
	rm -f "$_of"
	printf 'zzq gone\n' | git -C "$r" hash-object -w --stdin > /dev/null
	_sz=$(wc -c < "$_of")
	head -c $((_sz - 8)) "$_of" > "$tmp/cut"
	rm -f "$_of"
	cp "$tmp/cut" "$_of"
	_ty=$(printf '%s\n' "$_id" | git -C "$r" cat-file --batch-check='%(objecttype)' 2>/dev/null) || _ty=
	[ "$_ty" = blob ] || { echo "$me: self-test 'a truncated blob' is built wrong: --batch-check says '$_ty'"; exit 1; }
	expect 2 "a truncated index blob (header reads, body does not)" "$tmp/none" "$syn" zzquser /home/zzqhome
	rm -f "$_of"
	printf 'zzq gone\n' | git -C "$r" hash-object -w --stdin > /dev/null
	expect 0 "the same index, the blob readable again" "$tmp/none" "$syn" zzquser /home/zzqhome
	rm -f "$r/.git/index"
	printf 'built on %s\n' "$syn" > "$r/zzq
nl.txt"
	git -C "$r" add -A
	expect 2 "an index blob not found by its path" "$tmp/none" "$syn" zzquser /home/zzqhome

	# Which addresses name an owner. "y <url>": the owner is zzquser. sed keeps
	# the unmatched text, so "zzq" before an owner "user" would spell zzquser
	# if a pattern lost its leading anchor, and an owner "zzq" before a
	# leftover "/user" if it lost its trailing one. A userinfo part holds no
	# "/" (nor ":" in the scp-like form), so the host cannot be skipped over.
	r=$tmp/r5
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	while read -r _want _url; do
		git -C "$r" config remote.origin.url "$_url"
		_got=n
		if owner_is "$r" zzquser; then _got=y; fi
		[ "$_got" = "$_want" ] || { echo "$me: self-test 'owner of an address' wanted $_want, got $_got for $_url"; exit 1; }
	done <<-EOF
	y https://github.com/zzquser/zzqrepo
	y https://github.com/zzquser/zzqrepo.git
	y HTTPS://GitHub.COM/ZZQUSER/zzqrepo.git/
	y https://zzqtoken@github.com/zzquser/zzqrepo.git
	y ssh://zzqgit@github.com/zzquser/zzqrepo.git
	y ssh://zzqgit@github.com:22/zzquser/zzqrepo.git
	y git://github.com/zzquser/zzqrepo.git
	y zzqgit@github.com:zzquser/zzqrepo.git
	y github.com:zzquser/zzq.repo
	n https://github.com/zzqother/zzqrepo.git
	n https://github.com/zzquserx/zzqrepo.git
	n https://github.com/xzzquser/zzqrepo.git
	n https://zzquser@github.com/zzqother/zzqrepo.git
	n https://github.com/zzqother/zzquser.git
	n https://github.com/zzquser
	n https://github.com/zzquser/zzqrepo/zzqmore
	n https://github.com//zzquser/zzqrepo
	n http://github.com/zzquser/zzqrepo.git
	n https://zzq.example/zzquser/zzqrepo.git
	n https://github.com.zzq.example/zzquser/zzqrepo.git
	n https://zzqgithub.com/zzquser/zzqrepo.git
	n https://github.com/zzqo/zzqrepo#github.com/zzquser/zzqrepo
	n zzqalias:zzquser/zzqrepo.git
	n /home/zzquser/zzqrepo
	n file:///home/zzquser/zzqrepo
	n ../zzquser/zzqrepo
	n zzquser/zzqrepo
	n zzqhttps://github.com/user/zzqrepo
	n zzqext::https://github.com/zzquser/zzqrepo.git
	n zzqgithub.com:user/zzqrepo
	n /zzq/github.com:zzquser/zzqrepo
	n https://githubxcom/zzquser/zzqrepo
	n zzqgit@githubxcom:zzquser/zzqrepo.git
	n https://github.com/zzq/zzqrepo/user
	n github.com:zzq/zzqrepo/user
	n https://zzq.example/@github.com/zzquser/zzqrepo
	n zzqalias:x@github.com:zzquser/zzqrepo
	EOF
	# Two URLs, the owner's first: `get-url` without --all would give only it.
	git -C "$r" config remote.origin.url https://github.com/zzquser/zzqrepo.git
	git -C "$r" config --add remote.origin.url zzqalias:zzquser/zzqrepo.git
	if owner_is "$r" zzquser; then echo "$me: self-test 'origin with two URLs' named an owner"; exit 1; fi
	git -C "$r" config --unset-all remote.origin.url
	git -C "$r" config remote.zzqup.url https://github.com/zzquser/zzqrepo.git
	if owner_is "$r" zzquser; then echo "$me: self-test 'no origin, another remote' named an owner"; exit 1; fi
	git -C "$r" config remote.origin.url zzqgh:zzquser/zzqrepo
	git -C "$r" config url.https://github.com/.insteadOf zzqgh:
	owner_is "$r" zzquser || { echo "$me: self-test 'an insteadOf rewrite' named no owner"; exit 1; }
	owner_is "$r" ZZQUSER || { echo "$me: self-test 'the user name in other case' named no owner"; exit 1; }
	if owner_is "$r" ''; then echo "$me: self-test 'an empty user name' matched"; exit 1; fi
	git -C "$r" config remote.origin.url zzqalias:zzquser/zzqrepo
	if owner_is "$r" ''; then echo "$me: self-test 'an empty user name, no owner' matched"; exit 1; fi
	if owner_is "$tmp/plain-none" zzquser; then echo "$me: self-test 'not a repository' named an owner"; exit 1; fi

	# The user name that is the owner handle of origin's GitHub address is
	# public: only the user-name word test is skipped.
	r=$tmp/r4
	git init -q "$r"
	git -C "$r" config maintenance.auto false
	printf 'see github.com/zzquser/zzqrepo, by zzquser\n' > "$r/credits.txt"
	git -C "$r" add -A
	printf 'credits.txt:1 (user)\n' > "$tmp/want"
	expect 1 "no origin: the user name is checked" "$tmp/want" "$syn" zzquser /home/zzquser
	git -C "$r" remote add origin https://github.com/ZzqUser/zzqrepo.git
	expect 0 "the user name is the owner handle: skipped" "$tmp/none" "$syn" zzquser /home/zzquser
	# Each user name is judged on its own: a second one that is the owner
	# handle skips only itself.
	expect 0 "the second user name is the owner handle: skipped" "$tmp/none" "$syn" zzqnone /home/zzquser '' zzquser
	expect 1 "the second user name is the owner handle: the first is checked" "$tmp/want" "$syn" zzqrepo /home/zzquser '' zzquser
	# Skipped only when the last component of the home is the user name.
	expect 1 "the owner handle, home unset: checked" "$tmp/want" "$syn" zzquser ''
	expect 1 "the owner handle, home elsewhere: checked" "$tmp/want" "$syn" zzquser /home/zzqhome
	expect 1 "the owner handle, home is /: checked" "$tmp/want" "$syn" zzquser /
	expect 1 "the owner handle, home ends in /: checked" "$tmp/want" "$syn" zzquser /home/zzquser/
	expect 0 "the owner handle, home in other case: skipped" "$tmp/none" "$syn" zzquser /home/ZzqUser
	git -C "$r" remote set-url origin https://github.com/zzqother/zzqrepo.git
	expect 1 "the owner handle is another name: checked" "$tmp/want" "$syn" zzquser /home/zzquser
	git -C "$r" remote set-url origin zzqalias:zzquser/zzqrepo.git
	expect 1 "the owner is undeterminable: checked" "$tmp/want" "$syn" zzquser /home/zzquser
	git -C "$r" remote set-url origin https://github.com/zzquser/zzqrepo.git
	printf 'built in /home/zzquser/src\n' > "$r/zzquser-notes.txt"
	printf 'built on %s\n' "$syn" > "$r/host.txt"
	git -C "$r" add -A
	cat > "$tmp/want" <<-EOF
	<withheld file name>:1 (home)
	host.txt:1 (host)
	EOF
	expect 1 "skipped: the home path and the host name are still refused" "$tmp/want" "$syn" zzquser /home/zzquser
	r=$tmp/r

	mkdir "$tmp/plain"
	_got=0
	GIT_CEILING_DIRECTORIES=$tmp scan_repo "$tmp/plain" "$syn" zzquser /home/zzqhome > "$tmp/out" 2> "$tmp/err" || _got=$?
	[ "$_got" -eq 2 ] || { echo "$me: self-test 'not a repository' wanted status 2, got $_got"; exit 1; }
	printf 'zzq garbage\n' > "$r/.git/index"
	_got=0
	scan_repo "$r" "$syn" zzquser /home/zzqhome > "$tmp/out" 2> "$tmp/err" || _got=$?
	[ "$_got" -eq 2 ] || { echo "$me: self-test 'git fails' wanted status 2, got $_got"; exit 1; }
)
fi

# ---- The real check on this tree. -----------------------------------------
home=${HOME:-}
thost=${YQ2_IDENTITY_TEST_HOST:-}
tuser=${YQ2_IDENTITY_TEST_USER:-}
for _u in "$user" "$tuser"; do
	if [ "${#_u}" -ge 3 ] && owner_is . "$_u" && home_is "$home" "$_u"; then
		echo "$me: note: the user name is the owner handle of this repository's GitHub address (remote origin), which is public, and the last component of the home path; the user-name word test is skipped, the host name and home path are still checked"
	fi
done
real_st=0
scan_repo . "$host" "$user" "$home" "$thost" "$tuser" > "$tmp/real" 2> "$tmp/realerr" || real_st=$?
case $real_st in
0) echo "$me: ok" ;;
1)
	echo "$me: tracked files contain this machine's identity (values not shown); remove them:"
	sed 's/^/  /' "$tmp/real"
	exit 1
	;;
*)
	echo "$me: the scan could not run:"
	sed 's/^/  /' "$tmp/realerr"
	exit 1
	;;
esac
_ok=1
