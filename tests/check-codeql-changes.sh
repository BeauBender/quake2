#!/bin/sh
# Invariant: .github/scripts/codeql-changes.sh, which decides which analyses
# the CodeQL workflow runs, writes analyze=, cpp= and matrix= as its header
# says:
#   analyze (the actions analysis, as before PERF4) is false only for a
#   pull_request event whose HEAD is a two-parent merge with a non-empty diff
#   in which every changed path is Markdown under doc/ or docs/ or at the top
#   level;
#   cpp (the c-cpp analysis, PERF4) is false only for that pull request, or
#   for a push whose HEAD has one parent that is CODEQL_PUSH_BEFORE, when the
#   diff HEAD^1..HEAD is non-empty and every changed path is on the list of
#   paths the Build step does not read (and none is scripts/rt/ or a .mk or
#   .make file);
#   matrix holds the actions leg, and the c-cpp leg unless cpp is false.
# On a push the diff starts from the commit of main's last c-cpp analysis, read
# through a stub gh (FIX322). Every other case writes true and true.
#
# Each case builds a throwaway repository under a private mktemp -d with the
# GIT_* repository and configuration variables unset, no global or system
# configuration, no hooks, no signing and a synthetic author: a base commit,
# a change commit on a branch, and, for the merge shape, a git merge --no-ff
# of it into main, the shape of the pull request checkout in Actions (HEAD^1
# is the base). The script runs there with GITHUB_EVENT_NAME, GITHUB_OUTPUT
# set to a file and, for a push, CODEQL_PUSH_BEFORE, and the case checks the
# three lines in that file, an exit status of 0, a log that names no file,
# and no file list left behind in TMPDIR.
#
# The mutants: each named mutant swaps one line of a copy of the script,
# the line of one rule, and must make the one case that holds that rule
# write the wrong decision (not merely exit non-zero). The trace: every
# .incbin path in src/ and every prerequisite outside src/ and third_party/
# of a $(BUILDDIR)/ object in the Makefile must analyse (cpp=true), and the
# Makefile and third_party/sdl3.make include only the files the script's
# header places, so a new Build input outside src/ fails here until the
# script places it. The workflow: the analyze job's fallback matrix, used
# when the changes job wrote nothing, is the script's two legs, and the
# changes step passes CODEQL_PUSH_BEFORE from github.event.before.
#
# Usage: tests/check-codeql-changes.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
realscript=$(pwd)/.github/scripts/codeql-changes.sh
script=$realscript
me=check-codeql-changes
tmp=$(mktemp -d "${TMPDIR:-/tmp}/codeqlchg.XXXXXX")
chmod 700 "${tmp:?}"
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)
# A shell error must not exit 0 (bash 3.2 loses the status in an EXIT trap).
trap 'rm -rf "${tmp:?}"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

[ -f "$script" ] || { echo "$me: missing $script" >&2; exit 1; }

unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GIT_DEFAULT_HASH GIT_TEMPLATE_DIR \
	GIT_AUTHOR_DATE GIT_COMMITTER_DATE GIT_EXTERNAL_DIFF GIT_DIFF_OPTS \
	GITHUB_OUTPUT GITHUB_EVENT_NAME RUNNER_TEMP CODEQL_PUSH_BEFORE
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
mkdir -p "${tmp:?}/home" "${tmp:?}/scratch"

failed=0
cases=0
mutants=0

bad()
{
	echo "$me: $*" >&2
	failed=$((failed + 1))
}

g()
{
	git -c core.hooksPath=/dev/null -c commit.gpgSign=false \
		-c init.defaultBranch=main "$@"
}

# The base tree every repository starts from.
base_tree()
{
	mkdir -p src docs/sub doc tests/unit third_party scripts/rt stuff \
		.claude .githooks .github/workflows .github/scripts
	echo 'int a;' > src/a.c
	echo 'int b;' > src/b.c
	echo '# x' > docs/x.md
	echo '# old' > docs/old.md
	echo '# y' > doc/y.md
	echo '# readme' > README.md
	echo 'all:' > Makefile
	echo 'X = 1' > third_party/x.make
	echo 'int t;' > tests/unit/t.c
	echo 'exit 0' > tests/check-x.sh
	echo 'exit 0' > scripts/s.sh
	echo '0 0' > scripts/rt/sun-angles.txt
	echo 'x' > stuff/x.cfg
	echo '{}' > .claude/x.json
	echo 'exit 0' > .githooks/pre-push
	echo 'v1' > CHANGELOG
	echo '* text' > .gitattributes
	echo 'name: w' > .github/workflows/w.yml
	echo 'exit 0' > .github/scripts/c.sh
	echo '# template' > .github/pull_request_template.md
}

# The changes a pull request or a push makes, one function per case, run in
# the repository on the change branch.
ch_docs() { echo more >> docs/x.md; }
ch_doc() { echo more >> doc/y.md; }
ch_top() { echo more >> README.md; }
ch_alldocs()
{
	echo more >> docs/x.md
	echo '# z' > docs/sub/z.md
	echo more >> doc/y.md
	echo '# notes' > NOTES.md
	rm docs/old.md
}
ch_docsdata() { echo '{}' > docs/sub/data.json; }
ch_src() { echo 'int a2;' >> src/a.c; }
ch_unit() { echo 'int t2;' >> tests/unit/t.c; }
ch_makefile() { echo 'x:' >> Makefile; }
ch_make() { echo 'Y = 2' >> third_party/x.make; }
ch_mk() { echo 'Y = 2' > tests/x.mk; }
ch_workflow() { echo 'on: push' >> .github/workflows/w.yml; }
ch_ghscript() { echo 'exit 1' >> .github/scripts/c.sh; }
ch_ghmd() { echo more >> .github/pull_request_template.md; }
ch_scripts() { echo 'exit 1' >> scripts/s.sh; }
ch_rt() { echo '1 1' >> scripts/rt/sun-angles.txt; }
ch_testsh() { echo 'exit 1' >> tests/check-x.sh; }
ch_stuff() { echo y >> stuff/x.cfg; }
ch_dot()
{
	echo '{"a":1}' > .claude/x.json
	echo 'exit 1' >> .githooks/pre-push
	echo v2 >> CHANGELOG
}
ch_attr() { echo '*.c -text' >> .gitattributes; }
ch_tooling()
{
	echo 'exit 1' >> scripts/s.sh
	echo 'exit 1' >> tests/check-x.sh
	echo more >> docs/x.md
	echo y >> stuff/x.cfg
}
ch_tooling_src() { ch_tooling; ch_src; }
ch_unplaced() { echo 'x' > tools.txt; }
ch_gnumake() { echo 'all:' > GNUmakefile; }
ch_configmk()
{
	echo 'CFLAGS += -include docs/payload.h' > config.mk
	echo 'int payload;' > docs/payload.h
	echo more >> docs/x.md
}
ch_rename_c() { g mv src/a.c docs/a.c; }
ch_rename_md() { g mv src/a.c docs/a.md; }
ch_rename_sh() { g mv src/a.c scripts/a.sh; }
ch_nonascii() { echo 'int e;' > "$(printf 'src/b\303\251.c')"; }
ch_nonascii_sh() { echo 'exit 0' > "$(printf 'scripts/b\303\251.sh')"; }
ch_quote_src() { echo 'int q;' > 'src/a"b.c'; }
ch_quote_doc() { echo '# q' > 'docs/a"b.md'; }
ch_quote_sh() { echo 'exit 0' > 'scripts/a"b.sh'; }
ch_delete() { rm src/b.c; }
ch_empty() { :; }
# ch_path: the file named by $tpath created (the trace cases)
ch_path() { mkdir -p "$(dirname "$tpath")"; echo x >> "$tpath"; }

# build <dir> <shape> <change>: a repository in <dir> whose HEAD has the
# <shape>: merge (the change merged --no-ff into main), commit (HEAD is the
# change's own commit, one parent), multi (HEAD is the change's commit, one
# parent, on top of a commit that changes src/), root (HEAD is the base
# commit, no parent, the change is not made), octopus (the change and a
# second documentation change merged into main at once, three parents; git
# merge with two heads runs the shell script git-merge-octopus, which on
# macOS lies inside Xcode.app and was named in an app-modification denial,
# so the tree comes of two plain merges and git commit-tree makes the commit,
# FIX353), nobase (a merge whose first parent's tree object is removed, so
# the diff fails). A failure here exits the check.
build()
{
	(
		mkdir "$1"
		cd "$1"
		g init -q
		base_tree
		g add --all
		g commit -q -m base
		if [ "$2" = root ]; then
			exit 0
		fi
		g checkout -q -b side
		echo s > side.txt
		g add side.txt
		g commit -q -m side
		g checkout -q main
		g checkout -q -b pr
		if [ "$2" = multi ]; then
			ch_src
			g add --all
			g commit -q -m first
		fi
		"$3"
		g add --all
		g commit -q --allow-empty -m pr
		case $2 in
		merge|nobase)
			g checkout -q main
			g merge -q --no-ff -m merge pr
			;;
		octopus)
			g checkout -q -b pr2 main
			echo other >> docs/old.md
			g add --all
			g commit -q -m pr2
			g checkout -q main
			main=$(g rev-parse HEAD)
			g merge -q --no-ff -m merge pr
			g merge -q --no-ff -m merge pr2
			g reset -q --hard "$(g commit-tree -p "$main" -p pr -p pr2 -m merge 'HEAD^{tree}')"
			;;
		esac
		if [ "$2" = nobase ]; then
			tree=$(g rev-parse 'HEAD^1^{tree}')
			obj=.git/objects/$(printf '%s' "$tree" | cut -c1-2)/$(printf '%s' "$tree" | cut -c3-)
			[ -f "$obj" ]
			rm -f "$obj"
		fi
	)
}

# The gh stub (no network): `gh api` for main's code scanning analyses
# answers what FAKE_GH_MODE says: fail (status 1), empty (an empty array),
# junk, or sha: a JSON array in the API's newest-first order, an
# /language:actions entry (FAKE_GH_ACTIONS_SHA) first, then the
# /language:c-cpp entry of FAKE_GH_SHA, then an older c-cpp entry
# (FAKE_GH_OLD_SHA). The stub applies the script's own --jq argument with
# /usr/bin/jq, so the category filter and the pick of the newest entry are
# run, not assumed. It fails on any other API path or arguments, so the path,
# the ref and the tool the script asks for are pinned here.
[ -x /usr/bin/jq ] || { echo "$me: /usr/bin/jq is missing; the gh stub needs it" >&2; exit 1; }
mkdir "${tmp:?}/fakegh"
cat > "${tmp:?}/fakegh/gh" <<'GHEOF'
#!/bin/sh
want="api -X GET repos/o/r/code-scanning/analyses -f ref=refs/heads/main -f tool_name=CodeQL -f per_page=100 --jq"
if [ $# -ne 12 ]; then
	echo "fake gh: unexpected arguments" >&2
	exit 1
fi
case "$1 $2 $3 $4 $5 $6 $7 $8 $9 ${10} ${11}" in
"$want") ;;
*) echo "fake gh: unexpected arguments" >&2; exit 1 ;;
esac
filter=${12}
case ${FAKE_GH_MODE:-} in
fail) exit 1 ;;
empty) json='[]' ;;
junk) echo 'not a sha'; exit 0 ;;
sha) json=$(printf '[{"category":"/language:actions","commit_sha":"%s"},{"category":"/language:c-cpp","commit_sha":"%s"},{"category":"/language:c-cpp","commit_sha":"%s"}]' \
	"$FAKE_GH_ACTIONS_SHA" "$FAKE_GH_SHA" "$FAKE_GH_OLD_SHA") ;;
*) exit 1 ;;
esac
printf '%s' "$json" | /usr/bin/jq -r "$filter"
GHEOF
chmod 755 "${tmp:?}/fakegh/gh"

# The stubs: a git whose diff writes its list and then fails, and a grep
# that fails (status 2) without reading.
mkdir "${tmp:?}/failgit" "${tmp:?}/failgrep"
realgit=$(command -v git)
printf '%s\n' '#!/bin/sh' "real='$realgit'" 'for a in "$@"; do' \
	'	[ "$a" = diff ] && { "$real" "$@"; exit 1; }' 'done' \
	'exec "$real" "$@"' > "${tmp:?}/failgit/git"
printf '%s\n' '#!/bin/sh' 'exit 2' > "${tmp:?}/failgrep/grep"
chmod 755 "${tmp:?}/failgit/git" "${tmp:?}/failgrep/grep"

# run <dir> <event> <output> <before> <stub> [<ghmode> [<ghsha> [<actions> <old>]]]: run $script in <dir>, its
# stdout and stderr into $log. "-" as <event>, <output> or <before> leaves
# GITHUB_EVENT_NAME, GITHUB_OUTPUT or CODEQL_PUSH_BEFORE unset; <stub> is
# failgit, failgrep or "-".
run()
{
	(
		cd "$1" || exit 1
		if [ "$2" != - ]; then
			GITHUB_EVENT_NAME=$2
			export GITHUB_EVENT_NAME
		fi
		if [ "$3" != - ]; then
			GITHUB_OUTPUT=$3
			export GITHUB_OUTPUT
		fi
		if [ "$4" != - ]; then
			CODEQL_PUSH_BEFORE=$4
			export CODEQL_PUSH_BEFORE
		fi
		if [ "$5" != - ]; then
			PATH=$tmp/$5:$PATH
			export PATH
		fi
		PATH=$tmp/fakegh:$PATH
		GITHUB_REPOSITORY=o/r
		FAKE_GH_MODE=${6:-fail}
		FAKE_GH_SHA=${7:-}
		FAKE_GH_ACTIONS_SHA=${8:-}
		FAKE_GH_OLD_SHA=${9:-}
		export PATH GITHUB_REPOSITORY FAKE_GH_MODE FAKE_GH_SHA \
			FAKE_GH_ACTIONS_SHA FAKE_GH_OLD_SHA
		TMPDIR=$tmp/scratch
		export TMPDIR
		exec bash "$script"
	) > "$log" 2>&1
}

# want_lines <analyze> <cpp>: the three lines the script must write.
want_lines()
{
	if [ "$2" = false ]; then
		m='{"include":[{"language":"actions","build-mode":"none","runner":"ubuntu-latest"}]}'
	else
		m='{"include":[{"language":"actions","build-mode":"none","runner":"ubuntu-latest"},{"language":"c-cpp","build-mode":"manual","runner":"macos-latest"}]}'
	fi
	printf 'analyze=%s\ncpp=%s\nmatrix=%s' "$1" "$2" "$m"
}

# verify <name> <analyze> <cpp> <event> <before> <stub> <last>: run $script on the
# repository of case <name> and print what is wrong, one line each; the
# status is 1 when anything is. <before> is p1 (HEAD^1), p2 (HEAD^1^1),
# zero (forty zeros) or "-". <last> is the commit the stub gh names as main's
# last c-cpp analysis: p1, p2 (as above), zero, side (a commit on another
# branch, a non-ancestor), or fail, empty or junk (the stub's other modes).
verify()
{
	vd=$tmp/repo.$1
	out=$tmp/$1.out
	log=$tmp/$1.log
	: > "$out"
	case $5 in
	p1) vb=$(git -C "$vd" rev-parse 'HEAD^1') ;;
	p2) vb=$(git -C "$vd" rev-parse 'HEAD^1^1') ;;
	zero) vb=0000000000000000000000000000000000000000 ;;
	*) vb=- ;;
	esac
	gm=sha
	case $7 in
	p1) gs=$(git -C "$vd" rev-parse 'HEAD^1') ;;
	p2) gs=$(git -C "$vd" rev-parse 'HEAD^1^1') ;;
	zero) gs=0000000000000000000000000000000000000000 ;;
	side) gs=$(git -C "$vd" rev-parse side) ;;
	*) gm=$7; gs= ;;
	esac
	# The other entries of the sha answer: the newest /language:actions
	# entry is at HEAD^1 and an older c-cpp entry at the side commit, so a
	# filter that takes either of them instead of the newest c-cpp entry
	# changes the decision of push-cancelled and push-analysed.
	ga=
	go=
	if [ "$gm" = sha ]; then
		ga=$(git -C "$vd" rev-parse 'HEAD^1')
		go=$(git -C "$vd" rev-parse side)
	fi
	vs=0
	run "$vd" "$4" "$out" "$vb" "$6" "$gm" "$gs" "$ga" "$go" || vs=$?
	vr=0
	if [ "$vs" -ne 0 ]; then
		echo "case $1: exit status $vs"
		vr=1
	fi
	if [ "$(cat "$out")" != "$(want_lines "$2" "$3")" ]; then
		echo "case $1: want analyze=$2 cpp=$3, got '$(tr '\n' ' ' < "$out" | cut -c1-60)'"
		vr=1
	fi
	if grep -qF -e / -e .md -e .mk -e .c -e .h -e .sh -e .txt -e Makefile \
		-e README -e CHANGELOG "$log"; then
		echo "case $1: the log names a file"
		vr=1
	fi
	if [ -n "$(ls -A "$tmp/scratch")" ]; then
		echo "case $1: a file list was left in TMPDIR"
		rm -f "${tmp:?}"/scratch/*
		vr=1
	fi
	return $vr
}

# check <name> <analyze> <cpp> <event> <shape> <change> [<before> [<stub> [<last>]]]
# <last> defaults to p1 (the commit before HEAD).
check()
{
	cases=$((cases + 1))
	build "$tmp/repo.$1" "$5" "$6"
	printf '%s %s %s %s %s %s %s\n' "$1" "$2" "$3" "$4" "${7:--}" "${8:--}" "${9:-p1}" >> "$tmp/cases"
	if ! o=$(verify "$1" "$2" "$3" "$4" "${7:--}" "${8:--}" "${9:-p1}"); then
		bad "$o"
	fi
}

# Documentation only: nothing to analyse.
check docs false false pull_request merge ch_docs
check doc false false pull_request merge ch_doc
check top false false pull_request merge ch_top
check alldocs false false pull_request merge ch_alldocs
# Not Markdown, but under docs/: the actions analysis runs, c-cpp does not.
check docs-data true false pull_request merge ch_docsdata

# Paths the Build step does not read: c-cpp is left out.
check scripts true false pull_request merge ch_scripts
check tests-sh true false pull_request merge ch_testsh
check unit true false pull_request merge ch_unit
check stuff true false pull_request merge ch_stuff
check dot true false pull_request merge ch_dot
check tooling true false pull_request merge ch_tooling

# Build inputs, and paths the trace does not place: c-cpp analyses.
check src true true pull_request merge ch_src
check makefile true true pull_request merge ch_makefile
check make true true pull_request merge ch_make
check mk true true pull_request merge ch_mk
check rt true true pull_request merge ch_rt
check workflow true true pull_request merge ch_workflow
check gh-script true true pull_request merge ch_ghscript
check github-md true true pull_request merge ch_ghmd
check attributes true true pull_request merge ch_attr
check tooling-src true true pull_request merge ch_tooling_src
check unplaced true true pull_request merge ch_unplaced
check gnumakefile true true pull_request merge ch_gnumake
check config-mk true true pull_request merge ch_configmk
check rename-c true true pull_request merge ch_rename_c
check rename-md true true pull_request merge ch_rename_md
check rename-sh true true pull_request merge ch_rename_sh
check non-ascii true true pull_request merge ch_nonascii
check non-ascii-sh true true pull_request merge ch_nonascii_sh
check quote-src true true pull_request merge ch_quote_src
check quote-doc true true pull_request merge ch_quote_doc
check quote-sh true true pull_request merge ch_quote_sh
check delete true true pull_request merge ch_delete
check empty true true pull_request merge ch_empty

# The shape of a pull request's HEAD, and a diff that fails.
check not-merge true true pull_request commit ch_scripts
check root true true pull_request root ch_docs - - fail
check octopus true true pull_request octopus ch_docs
check diff-fails true true pull_request nobase ch_docs
check diff-partial true true pull_request merge ch_docs - failgit
check grep-fails true true pull_request merge ch_docs - failgrep

# A push to main: the actions analysis always runs; c-cpp only when the
# one commit the push added changes a Build input.
check push-docs true false push commit ch_docs p1
check push-scripts true false push commit ch_scripts p1
check push-src true true push commit ch_src p1
check push-workflow true true push commit ch_workflow p1
check push-multi true true push multi ch_scripts p2
check push-no-before true true push commit ch_scripts
check push-zero-before true true push commit ch_scripts zero
check push-merge true true push merge ch_scripts p1
check push-root true true push root ch_docs - - fail
check push-empty true true push commit ch_empty p1

# The cancelled-push sequence (FIX322): push A changed src/ and its run was
# cancelled by push B, which changed scripts/ only. B's HEAD^1 is A, so the
# diff from HEAD^1 leaves c-cpp out; the base is main's last analysed commit,
# the one before A (p2), so c-cpp runs. The multi shape is A then B.
check push-cancelled true true push multi ch_scripts p1 - p2
# The last analysis is A's own commit (HEAD^1): the diff is B alone.
check push-analysed true false push multi ch_scripts p1 - p1
# Every doubt analyses.
check push-gh-fails true true push commit ch_scripts p1 - fail
check push-gh-empty true true push commit ch_scripts p1 - empty
check push-gh-junk true true push commit ch_scripts p1 - junk
check push-gh-unknown true true push commit ch_scripts p1 - zero
check push-gh-side true true push commit ch_scripts p1 - side
# A pull request never asks the API: a failing gh changes nothing.
check pr-no-gh true false pull_request merge ch_scripts - - fail

# Any other event, and none.
check schedule true true schedule commit ch_scripts p1
check no-event true true - merge ch_docs

# GITHUB_OUTPUT unset: the decision is the last three lines of stdout.
cases=$((cases + 1))
log=$tmp/stdout.log
if run "$tmp/repo.docs" pull_request - - -; then
	if [ "$(tail -n 3 "$log")" != "$(want_lines false false)" ]; then
		bad "stdout: want the three lines as the last lines of stdout"
	fi
else
	bad "stdout: exit status $?"
fi

# The trace: what the Build step reads outside src/ and third_party/ must
# analyse. The .incbin paths of src/ and the prerequisites of the objects
# ($(BUILDDIR)/ targets, not their target-specific variables) that are
# plain paths outside src/ and third_party/.
grep -rhoE '\.incbin \\"[^\\"]+' src | sed 's/^\.incbin \\"//' > "$tmp/trace"
awk '/^\$\(BUILDDIR\)\/[^ ]*[ ]*:/ {
	sub(/^[^:]*:/, "")
	if ($0 ~ /=/)
		next
	for (i = 1; i <= NF; i++)
		if ($i !~ /[$%]/ && $i !~ /^(src|third_party)\// && $i != "|")
			print $i
}' Makefile >> "$tmp/trace"
grep -qx 'scripts/rt/sun-angles.txt' "$tmp/trace" ||
	bad "trace: scripts/rt/sun-angles.txt (rm_rtsunscene.c's .incbin) was not found"
tn=0
sort -u "$tmp/trace" > "$tmp/trace.u"
while IFS= read -r tpath; do
	tn=$((tn + 1))
	export tpath
	check "trace-$tn" true true pull_request merge ch_path < /dev/null
done < "$tmp/trace.u"
# The include lines of the two makefiles: config.mk through CONFIG_FILE, the
# vendored SDL3 makefile, and the dependency files the compiler writes under
# the build directory. Anything else is a Build input the script must place.
grep -nE '^[[:space:]]*-?s?include[[:space:]]' Makefile third_party/sdl3.make |
	grep -vE ':[[:space:]]*include \$\(CONFIG_FILE\)$|:include third_party/sdl3\.make$|:-include \$\([A-Z0-9_]+_DEPS\)$|:-include \$\([A-Z0-9_]+_OBJS:\.o=\.d\)$' \
	> "$tmp/includes" || :
if [ -s "$tmp/includes" ]; then
	bad "trace: an include the script's header does not place: $(head -n 1 "$tmp/includes")"
fi
grep -qE '^CONFIG_FILE[[:space:]]*:?=[[:space:]]*config\.mk$' Makefile ||
	bad "trace: CONFIG_FILE is not config.mk"

# The workflow: its fallback matrix (no decision) is the script's two legs,
# and a push passes github.event.before.
cases=$((cases + 1))
wf=.github/workflows/codeql.yml
both=$(want_lines true true | sed -n 's/^matrix=//p')
grep -qF "outputs.matrix || '$both')" "$wf" ||
	bad "$wf: the fallback matrix is not the script's two legs"
grep -qxF '        CODEQL_PUSH_BEFORE: ${{ github.event.before }}' "$wf" ||
	bad "$wf: the changes step does not pass CODEQL_PUSH_BEFORE from github.event.before"

# The workflow: the changes job asks for security-events: read, and the
# analyze job does not get it from this job's permissions.
awk '/^  changes:/ {on=1; next} /^  analyze:/ {on=0} on' "$wf" > "$tmp/changes.yml"
grep -qxF '      security-events: read' "$tmp/changes.yml" ||
	bad "$wf: the changes job does not hold security-events: read"
grep -qE '^ +(security-events|actions|packages|pull-requests|issues|checks|statuses): write' "$tmp/changes.yml" &&
	bad "$wf: the changes job holds a write permission"
# The push-only lines: fetch-depth must be the strings '0' and '2' (a bare 0
# is falsy in an expression, which gives 2), and the token only on a push.
depth="        fetch-depth: \${{ github.event_name == 'push' && '0' || '2' }}"
tokln="        GH_TOKEN: \${{ github.event_name == 'push' && github.token || '' }}"
wfpins()
{
	grep -qxF -- "$depth" "$1" || echo "a push does not fetch the full history ('0' as a string)"
	grep -qxF -- "$tokln" "$1" || echo "the changes step gives the token on a pull request, or not on a push"
}
wfmsg=$(wfpins "$tmp/changes.yml")
[ -z "$wfmsg" ] || bad "$wf: $wfmsg"
# Mutants of the workflow: each must be refused by wfpins.
wfmutant()
{
	mutants=$((mutants + 1))
	OLD=$2 NEW=$3 awk '$0 == ENVIRON["OLD"] { print ENVIRON["NEW"]; next } { print }' \
		"$tmp/changes.yml" > "$tmp/wfmut.yml"
	if cmp -s "$tmp/changes.yml" "$tmp/wfmut.yml"; then
		bad "workflow mutant $1: changed nothing"
	elif [ -z "$(wfpins "$tmp/wfmut.yml")" ]; then
		bad "workflow mutant $1 passed"
	else
		echo "$me: workflow mutant $1 refused"
	fi
}
wfmutant bare-zero "$depth" "        fetch-depth: \${{ github.event_name == 'push' && 0 || 2 }}"
wfmutant token-always "$tokln" "        GH_TOKEN: \${{ github.token }}"

# The mutants. mutant <name> <case> <old line> <new line>: a copy of the
# script with the one line <old> swapped for <new> must make <case> write
# the wrong decision.
mutant()
{
	mutants=$((mutants + 1))
	mn=$(grep -cxF -- "$3" "$realscript" || :)
	if [ "$mn" != 1 ]; then
		bad "mutant $1: not one line '$3' in the script"
		return 0
	fi
	OLD=$3 NEW=$4 awk '$0 == ENVIRON["OLD"] { print ENVIRON["NEW"]; next } { print }' \
		"$realscript" > "$tmp/mut.sh"
	ml=$(grep "^$2 " "$tmp/cases") || { bad "mutant $1: no case $2"; return 0; }
	# shellcheck disable=SC2086
	set -- "$1" $ml
	script=$tmp/mut.sh
	if mo=$(verify "$2" "$3" "$4" "$5" "$6" "$7" "$8"); then
		bad "mutant $1 passed case $2"
	else
		case $mo in
		*"case $2: want"*) echo "$me: mutant $1 refused: $(printf '%s\n' "$mo" | grep -F "case $2: want" | head -n 1)" ;;
		*) bad "mutant $1 refused, but not by the decision of case $2: $(printf '%s' "$mo" | head -n 1)" ;;
		esac
	fi
	script=$realscript
}

T='	'
# the events: only a pull request and a push may leave an analysis out
mutant any-event schedule "${T}*) echo \"\$me: not a pull_request or push event; analysing\"; decide true true ;;" "${T}*) shape=\$single ;;"
# a pull request's HEAD is the two-parent merge
mutant pr-shape not-merge "${T}pull_request) shape=\$merge ;;" "${T}pull_request) shape=\$single ;;"
# a push's HEAD has one parent
mutant push-shape push-merge "${T}push) shape=\$single ;;" "${T}push) shape='.*' ;;"
# a push added exactly HEAD: its before is HEAD^1
mutant push-before push-multi "if [ \"\$GITHUB_EVENT_NAME\" = push ] && [ \"\${CODEQL_PUSH_BEFORE:-}\" != \"\$base\" ]; then" "if false; then"
# a push's c-cpp diff starts from main's last analysed commit, not HEAD^1
mutant head1-base push-cancelled "${T}diffbase=\$last" "${T}diffbase='HEAD^1'"
# the code scanning entry is the newest one of the c-cpp category
mutant category push-cancelled "${T}${T}--jq '[.[] | select(.category == \"/language:c-cpp\")] | .[0].commit_sha // empty' \\" "${T}${T}--jq '.[0].commit_sha // empty' \\"
mutant wrong-category push-cancelled "${T}${T}--jq '[.[] | select(.category == \"/language:c-cpp\")] | .[0].commit_sha // empty' \\" "${T}${T}--jq '[.[] | select(.category == \"/language:actions\")] | .[0].commit_sha // empty' \\"
mutant oldest-first push-analysed "${T}${T}--jq '[.[] | select(.category == \"/language:c-cpp\")] | .[0].commit_sha // empty' \\" "${T}${T}--jq '[.[] | select(.category == \"/language:c-cpp\")] | .[-1].commit_sha // empty' \\"
# every doubt about that commit analyses
mutant gh-unusable push-gh-junk "${T}if ! [[ \$last =~ ^[0-9a-f]{40}\$ ]]; then" "${T}if ! last=\$(git rev-parse 'HEAD^1'); then"
mutant gh-unknown push-gh-unknown "${T}if ! git cat-file -e \"\$last^{commit}\" 2>/dev/null; then" "${T}if ! last=\$(git rev-parse 'HEAD^1'); then"
mutant gh-side push-gh-side "${T}if ! git merge-base --is-ancestor \"\$last\" 'HEAD^1' 2>/dev/null; then" "${T}if ! last=\$(git rev-parse 'HEAD^1'); then"
mutant gh-fails push-gh-fails "${T}${T}2>/dev/null) || last=" "${T}${T}2>/dev/null) || last=\$(git rev-parse 'HEAD^1')"
# a diff that fails analyses, whatever it wrote
mutant diff-fails diff-partial "${T}${T}> \"\$list\" 2>/dev/null; then" "${T}${T}> \"\$list\" 2>/dev/null && false; then"
# an empty diff analyses
mutant empty-diff push-empty "if [ ! -s \"\$list\" ]; then" "if false; then"
# a grep that fails analyses
mutant grep-fails grep-fails "if [ \"\$dst\" -eq 1 ] && [ \"\$ndocs\" = 0 ] && [ \"\$GITHUB_EVENT_NAME\" = pull_request ]; then" "if [ \"\$dst\" -ne 0 ] && [ \"\$GITHUB_EVENT_NAME\" = pull_request ]; then"
# the actions analysis on a push is not left out for documentation
mutant push-actions push-docs "if [ \"\$dst\" -eq 1 ] && [ \"\$ndocs\" = 0 ] && [ \"\$GITHUB_EVENT_NAME\" = pull_request ]; then" "if [ \"\$dst\" -eq 1 ] && [ \"\$ndocs\" = 0 ]; then"
# the list of paths the Build step does not read: scripts/ is on it, and
# src/ and .github/ are not
mutant no-scripts scripts "trees='scripts|tests|stuff|doc|docs|\\.claude|\\.githooks'" "trees='tests|stuff|doc|docs|\\.claude|\\.githooks'"
mutant src-on-list src "trees='scripts|tests|stuff|doc|docs|\\.claude|\\.githooks'" "trees='src|scripts|tests|stuff|doc|docs|\\.claude|\\.githooks'"
mutant github-on-list workflow "trees='scripts|tests|stuff|doc|docs|\\.claude|\\.githooks'" "trees='\\.github|scripts|tests|stuff|doc|docs|\\.claude|\\.githooks'"
# the Build inputs inside those trees: scripts/rt/ and the makefiles
mutant no-rt rt "inputs='^scripts/rt/|\\.(mk|make)\$'" "inputs='\\.(mk|make)\$'"
mutant no-mk mk "inputs='^scripts/rt/|\\.(mk|make)\$'" "inputs='^scripts/rt/'"
# a name outside the plain ASCII set analyses
mutant charset non-ascii-sh "name='[A-Za-z0-9._-]+'" "name='[^/]+'"
# the c-cpp decision needs both counts zero and both greps clean
mutant cpp-inputs mk "if [ \"\$ost\" -eq 1 ] && [ \"\$nother\" = 0 ] && [ \"\$ist\" -eq 1 ] && [ \"\$ninputs\" = 0 ]; then" "if [ \"\$ost\" -eq 1 ] && [ \"\$nother\" = 0 ]; then"

if [ "$failed" -ne 0 ]; then
	echo "$me: $failed failures in $cases cases and $mutants mutants" >&2
	exit 1
fi
echo "$me: ok ($cases cases, $mutants mutants)"
_ok=1
