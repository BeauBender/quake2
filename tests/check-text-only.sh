#!/bin/bash
# Invariant (PERF16, docs/runbook/PERF16.md): a change of text only, and
# nothing else, gets the short check in place of the full gate.
#
# (a) scripts/text-select.sh: each of its globs is one of merge.allowedDrift in
#     .claude/maxine-agents.json, whose readers tests/check-allowed-drift.sh looks
#     for, and matches a tracked file; each check it names is there, once.
# (b) Its decision, one scratch repository a case: texts edited, added, staged
#     and untracked are a text-only change; everything else is none, for the
#     reason it prints: a path of another kind (committed, not committed or
#     untracked), a deletion, a rename, a link or an executable on any side, a
#     conflict, an odd name, a CLAUDE.md, AGENTS.md or dot-file at any depth, no
#     path, a list with no NUL at its end, a base, a list or a git that fails.
# (c) scripts/test.sh, with a stub scheduler and a stub make: a text-only
#     change gives the scheduler exactly those checks and builds nothing; every
#     check and both makes run with GATE_ALL=1, on a path of another kind, on
#     no change, with a selector at the merge base that is missing, prints
#     nothing or prints a stranger, and when the change edits the selector so
#     that it says yes: the copy of the merge base decides. A red check is red.
#     A shell that ignores GLOBIGNORE (dash) runs them all. The record says
#     "short", and check-identity-env.sh is told to leave out its run of
#     check-pre-push-hook.sh by the short check alone, whatever the caller has.
# (d) tests/check-identity-env.sh, with stubs of the checks it runs, leaves that
#     run out only when told, and never when its cases were left to it.
# (e) Mutants: each rule taken out is refused by the case named with it.
#
# Usage: tests/check-text-only.sh (from any directory; seconds)
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.." || exit 1
# shellcheck disable=SC2046 # the names have no blank
unset $(git rev-parse --local-env-vars 2> /dev/null)
export LC_ALL=C GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
me=check-text-only
S=$PWD/scripts/text-select.sh
G=$PWD/scripts/test.sh
I=$PWD/tests/check-identity-env.sh
T=$(mktemp -d "${TMPDIR:-/tmp}/text-only.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
fails=0
bad() { echo "$me: $*" >&2; fails=$((fails + 1)); }
CHECKS=$(bash "$S" --checks) && GLOBS=$(bash "$S" --globs) && [ -n "$CHECKS" ] && [ -n "$GLOBS" ] || { bad "text-select.sh lists nothing"; exit 1; }

# ---- (a) -------------------------------------------------------------------
/usr/bin/python3 -I -c 'import json, sys
print("\n".join(json.load(open(sys.argv[1]))["merge"]["allowedDrift"]))' .claude/maxine-agents.json > "${T:?}/drift" || bad "cannot read merge.allowedDrift"
git ls-files > "${T:?}/tracked"
while IFS= read -r g; do
	grep -qxF -e "$g" "${T:?}/drift" || bad "the glob $g is not in merge.allowedDrift: nothing looks for its readers"
	hit=
	# shellcheck disable=SC2254 # a pattern
	while IFS= read -r p; do case $p in $g) hit=1; break ;; esac; done < "${T:?}/tracked"
	[ -n "$hit" ] || bad "the glob $g matches no tracked file"
done <<< "$GLOBS"
[ "$CHECKS" = "$(sort -u <<< "$CHECKS")" ] || bad "the checks are not sorted, or one is there twice"
for c in $CHECKS; do [ -x "tests/$c" ] || bad "tests/$c is no check"; done

# ---- (b) -------------------------------------------------------------------
g() { git -c user.name=t -c user.email=t@example.invalid -c commit.gpgSign=false "$@"; }
B=$T/base
mkdir -p "$B/docs/runbook" "$B/src" && cd "$B" || exit 1
for f in README.md CLAUDE.md docs/runbook/A.md docs/runbook/B.md docs/runbook/X.md src/a.c; do echo base > "$f"; done
chmod +x docs/runbook/X.md && ln -s A.md docs/runbook/L.md &&
	g init -q --template= . && g config maintenance.auto false && g add . && g commit -q -m base && g tag base || { bad "the scratch repository"; exit 1; }

# change <case>: makes the change of the case in the repository it stands in
change() {
	case $1 in
	text) echo x >> README.md; echo x > docs/runbook/C.md; g add . && g commit -q -m c ;;
	dirty) echo x >> README.md; g commit -qam c; echo x >> docs/runbook/A.md; echo x >> docs/runbook/B.md; g add docs/runbook/B.md; echo x > docs/runbook/C.md ;;
	beside) echo x | tee -a README.md >> src/a.c; g commit -qam c ;;
	beside-dirty) echo x >> README.md; g commit -qam c; echo x >> src/a.c ;;
	beside-new) echo x >> README.md; echo x > notes.txt ;;
	set-back) echo x >> src/a.c; g commit -qam c; g revert --no-edit HEAD > /dev/null; echo x >> README.md; g commit -qam d ;;
	delete) g rm -q docs/runbook/B.md; g commit -qm c ;;
	delete-index) g rm -q --cached docs/runbook/B.md ;;
	rename) g mv docs/runbook/B.md docs/runbook/A2.md; g commit -qm c ;;
	rename-in) g mv src/a.c docs/runbook/A2.md; g commit -qm c ;;
	link) rm docs/runbook/A.md; ln -s B.md docs/runbook/A.md; g commit -qam c ;;
	link-was) rm docs/runbook/L.md; echo x > docs/runbook/L.md; g commit -qam c ;;
	link-head) ln -s B.md docs/runbook/N.md; g add .; g commit -qm c; rm docs/runbook/N.md; echo x > docs/runbook/N.md; g add . ;;
	link-index) ln -s B.md docs/runbook/N.md; g add .; rm docs/runbook/N.md; echo x > docs/runbook/N.md ;;
	link-tree) rm docs/runbook/A.md; ln -s B.md docs/runbook/A.md ;;
	exec) chmod +x docs/runbook/A.md; g commit -qam c ;;
	exec-was) chmod -x docs/runbook/X.md; g commit -qam c ;;
	exec-tree) chmod +x docs/runbook/A.md ;;
	conflict) g checkout -q -b o; echo o > README.md; g commit -qam o; g checkout -q -; echo x > README.md; g commit -qam c; ! g merge -q o > /dev/null 2>&1 ;;
	odd-name) echo x > 'docs/runbook/a b.md' ;;
	none | never | no-*) ;;
	esac
}
# sel_case <case> <reason, or "text"> [<selector>]: prints what is wrong
sel_case() {
	local s=${3:-$S} d=$T/r l=$T/l b=base out st=0 p path=$PATH
	rm -rf "${d:?}" && cp -R "$B" "$d" && cd "$d" || { echo "$1: no repository"; return; }
	change "$1" 2> "${T:?}/err" || { echo "$1: the change cannot be made: $(cat "${T:?}/err")"; return; }
	{
		g diff --no-renames --name-only -z base HEAD
		g log --format= --name-only -z --no-renames base..HEAD
		g diff --cached --no-renames --name-only -z
		g diff --no-renames --name-only -z
		g ls-files -z --others
	} > "$l"
	case $1 in
	never)
		# each path alone, as a plain new file; the list comes on fd 3
		while IFS= read -r p <&3; do
			mkdir -p "$(dirname "$p")"; echo x > "$p"; printf '%s\0' "$p" > "$l"
			bash "$s" base "$l" > /dev/null 2>&1 && echo "never: $p is taken for a text"
		done 3< "${T:?}/never"
		return
		;;
	no-nul) printf README.md > "$l" ;;
	no-base) b=zz ;;
	no-list) l=$T/zz ;;
	no-git)
		printf 'README.md\0' > "$l"
		mkdir -p "${T:?}/bin" && printf '#!/bin/sh\ncase " $* " in *" ls-tree "*) exit 128 ;; esac\nexec "%s" "$@"\n' "$(command -v git)" > "${T:?}/bin/git" && chmod +x "${T:?}/bin/git"
		path=$T/bin:$PATH
		;;
	esac
	out=$(PATH=$path bash "$s" "$b" "$l" 2> "${T:?}/err") || st=$?
	if [ "$2" = text ]; then
		[ "$st" -eq 0 ] && [ "$out" = "$CHECKS" ] || echo "$1: want the checks, got status $st, $(cat "${T:?}/err")"
	else
		[ "$st" -eq 1 ] && [ -z "$out" ] && grep -q -- "$2" "${T:?}/err" || echo "$1: want '$2', got status $st, '$out' $(cat "${T:?}/err")"
	fi
}
cat > "${T:?}/never" << 'END'
AGENTS.md
CHANGELOG
LICENSE
.claude/rules/savegame.md
.claude/memory/x.md
.github/pull_request_template.md
tests/ci-map.txt
tests/x.md
scripts/pins/scenarios/README.md
src/README.md
third_party/SDL3/README.md
doc/020_installation.md
doc/040_cvarlist.md
doc/050_commands.md
docs/DEPENDENCIES.md
docs/menus/AUDIT.md
docs/plans/metal-shim-design.md
docs/plans/Metal-shim-design.md
docs/images/a.png
docs/images/a.md
docs/runbook/a.sh
docs/runbook/a.MD
Docs/runbook/a.md
docs/a.md
CLAUDE.md
docs/runbook/CLAUDE.md
docs/runbook/Claude.local.md
docs/reviews/x/AGENTS.md
docs/runbook/.claude/rules/r.md
docs/runbook/.github/x.md
docs/runbook/.x.md
END
n=0
while IFS='|' read -r c why; do
	o=$(sel_case "$c" "$why")
	if [ -z "$o" ]; then echo "  ok   $c: $why"; else bad "$o"; fi
	n=$((n + 1))
done << 'END'
text|text
dirty|text
never|is none, each
beside|not in the list of texts
beside-dirty|not in the list of texts
beside-new|not in the list of texts
set-back|not in the list of texts
rename-in|not in the list of texts
delete|is deleted$
rename|is deleted$
delete-index|is deleted in the index
link|a link, an executable
link-was|a link, an executable
link-head|a link, an executable
link-index|a link, an executable
exec|a link, an executable
exec-was|a link, an executable
link-tree|no plain file in the work tree
exec-tree|no plain file in the work tree
conflict|is unmerged
odd-name|a character that no text's name has
none|the change holds no path
no-nul|not ended by a NUL
no-base|the base cannot be read
no-list|the changed paths cannot be read
no-git|git failed
END

# ---- (c) -------------------------------------------------------------------
# a tree with the real gate, selectors and map, a stub for each check of the
# short list and two more, a scheduler that records its checks, and a make that
# says it ran. check-bench.sh is there for the map, which must name a harness
# check; whether the full gate leaves it out is for tests/check-ci-map.sh
mkdir -p "${T:?}/make"
printf '#!/bin/sh\necho make >> "$REC"\n' > "${T:?}/make/make"
cat > "${T:?}/sched" << 'END'
#!/bin/sh
shift 2
for t; do echo "${t#tests/}"; done >> "$REC"
echo "handed ${GATE_PRE_PUSH_IN_IDENTITY_ENV:--} pre-push ${CHECK_IDENTITY_ENV_PRE_PUSH:--} ${GATE_QUICK:+quick}" > "$REC.env"
exit "${SCHED:-0}"
END
DASH=$(command -v dash)
chmod +x "${T:?}/make/make" "${T:?}/sched"
ALL="$(printf '%s\n' "$CHECKS" check-zz.sh | sort)"
# gate_case <case> <short|full|red> [<test.sh>]
gate_case() {
	local d=$T/r st=0 got want text=$S sh=sh env='handed - pre-push 0 ' end=short
	[ "$1" != dash ] || sh=$DASH
	rm -rf "${d:?}" && cp -R "$B" "$d" && cd "$d" && mkdir scripts tests || { echo "$1: no repository"; return; }
	case $1 in
	stranger) printf 'echo check-none.sh\n' > "${T:?}/other"; text=$T/other ;;
	silent) : > "${T:?}/other"; text=$T/other ;;
	esac
	cp "${3:-$G}" scripts/test.sh && cp "${S%/*}/ci-select.sh" scripts/ && cp "${T:?}/sched" scripts/gate-checks.sh &&
		cp "${S%/*}/../tests/ci-map.txt" tests/ && cp "$text" scripts/text-select.sh || { echo "$1: no tree"; return; }
	[ "$1" != missing ] || rm scripts/text-select.sh
	# (a short check that asked the graphics chip, TASK413, would miss rt-device.sh here)
	[ "$2" = full ] || { mkdir tests/metal && : > tests/metal/rmb_light_probe.m; }
	for c in $ALL check-bench.sh; do : > "tests/$c"; done
	chmod +x tests/check-identity-env.sh
	echo 'echo "$2" > "$REC.outcome"' > scripts/gate-times.sh
	g add . && g commit -q -m tree && g update-ref refs/remotes/origin/main HEAD && g checkout -q -b lane || { echo "$1: no lane"; return; }
	case $1 in
	no-change) ;;
	beside) change beside ;;
	untracked) change beside-new ;;
	own) echo x >> src/a.c; printf 'printf "check-zz.sh\\n"\n' > scripts/text-select.sh; g commit -qam c ;;
	*) change text ;;
	esac
	rm -f "${T:?}/rec" "${T:?}/rec.outcome"
	got=$(REC=$T/rec SCHED=$([ "$1" = red ] && echo 1) GATE_ALL=$([ "$1" = gate-all ] && echo 1) CHECK_IDENTITY_ENV_PRE_PUSH=0 \
		BENCH_LOCK=0 PATH="$T/make:$PATH" "$sh" scripts/test.sh 2>&1) || st=$?
	case $2 in
	full) want="$ALL"$'\n'make$'\n'make env='handed 1 pre-push - quick' end=pass ;;
	red) want=$CHECKS end=fail ;;
	*) want=$CHECKS ;;
	esac
	[ "$(cat "${T:?}/rec.env")" = "$env" ] || echo "$1: the scheduler got '$(cat "${T:?}/rec.env")', not '$env'"
	[ "$2" = full ] || ! grep -q bench "${T:?}/rec" || echo "$1: ran check-bench.sh"
	[ "$(grep -v bench "${T:?}/rec")" = "$want" ] || echo "$1: ran $(tr '\n' ' ' < "${T:?}/rec")"
	[ "$(cat "${T:?}/rec.outcome")" = "$end" ] || echo "$1: the gate's record says $(cat "${T:?}/rec.outcome")"
	case $2:$st:$got in
	short:0:*"test.sh: the short check: "*"test.sh: the gate passed in "*" s: the short check of a change of text only"*"HDR GPU probe: not part of the short check"*) ;;
	full:0:*"the short check"*) echo "$1: a full gate says that it is short" ;;
	full:0:*"test.sh: the gate passed in "*) ;;
	red:[1-9]*:*"the gate passed"*) echo "$1: a red gate says that it passed" ;;
	red:[1-9]*) ;;
	*) echo "$1: status $st, $got" ;;
	esac
}
while read -r c want; do
	[ "$c$DASH" != dash ] || { echo "  --   test.sh dash: not run, no dash here"; continue; }
	o=$(gate_case "$c" "$want")
	if [ -z "$o" ]; then echo "  ok   test.sh $c: $want"; else bad "test.sh $o"; fi
	n=$((n + 1))
done << 'END'
text short
red red
gate-all full
beside full
untracked full
no-change full
own full
missing full
silent full
stranger full
dash full
END

# ---- (d) -------------------------------------------------------------------
H=$T/hook
mkdir -p "$H/tests" && cd "$H" && printf '#!/bin/sh\nexit 0\n' > tests/check-no-local-identity.sh &&
	printf '#!/bin/sh\necho ran >> "$REC"\n' > tests/check-pre-push-hook.sh && chmod +x tests/check-*.sh &&
	g init -q --template= . && g config maintenance.auto false && g add . || bad "the scratch repository of (d)"
# hook_case <"handed", "told", "neither" or both> <times the hook's check runs> [<check-identity-env.sh>]
# (its other cases fail on the stub, so its status says nothing here)
hook_case() {
	cd "$H" && cp "${3:-$I}" tests/check-identity-env.sh && : > "${T:?}/rec" || { echo "$1: no scratch"; return; }
	REC=$T/rec GATE_PRE_PUSH_IN_IDENTITY_ENV=$([[ $1 = *handed* ]] && echo 1) CHECK_IDENTITY_ENV_PRE_PUSH=$([[ $1 = *told* ]] && echo 0) \
		sh tests/check-identity-env.sh > /dev/null 2>&1
	[ "$(grep -c ran "${T:?}/rec")" = "$2" ] || echo "$1: check-pre-push-hook.sh ran $(grep -c ran "${T:?}/rec") times, not $2"
}
for c in 'told 0' 'told-and-handed 1' 'neither 1'; do
	# shellcheck disable=SC2086 # a case and its number
	o=$(hook_case $c)
	if [ -z "$o" ]; then echo "  ok   check-identity-env.sh $c"; else bad "check-identity-env.sh $o"; fi
	n=$((n + 1))
done

# ---- (e) -------------------------------------------------------------------
# mutant <sel|gate|hook> <case> <want> <sed expression>
mutant() {
	local f=$S o
	[ "$1" != gate ] || f=$G
	[ "$1" != hook ] || f=$I
	sed "$4" "$f" > "${T:?}/mutant.sh"
	n=$((n + 1))
	if cmp -s "$f" "${T:?}/mutant.sh"; then bad "the mutant $4 changes nothing"; return; fi
	o=$("$1_case" "$2" "$3" "${T:?}/mutant.sh")
	if [ -n "$o" ]; then echo "  ok   refused by $2: $4"; else bad "a mutant passes $2: $4"; fi
}
if [ "$fails" -eq 0 ]; then
	mutant sel never - 's|^docs/runbook/\*\.md$|docs/*|'
	mutant sel never - 's|^doc/0\[!45\]|doc/0|'
	mutant sel never - '/^	case $1 in doc\/020\*) return 1 ;; esac$/d'
	mutant sel never - 's|^docs/plans/metal-\[!sS\]|docs/plans/metal-|'
	mutant sel never - 's|^docs/plans/\[!mM\]|docs/plans/[!m]|'
	mutant sel never - "s|^globs='README|globs='*|"
	mutant sel beside 'not in the list' 's/named "$p" || full/named "$p" || : full/'
	mutant sel odd-name 'a character' 's/^	case $p in \*\[.*/	:/'
	mutant sel delete 'is deleted$' 's/\[ -z "$old" \] ||.*/:/'
	mutant sel delete-index 'deleted in' 's/\[ -z "$new" \] ||.*/:/'
	mutant sel link-was 'a link' 's/"${old:-100644 }" //'
	mutant sel link-head 'a link' 's/"${new:-100644 }" //'
	mutant sel link-index 'a link' 's/ "${idx:-100644 }"//'
	mutant sel exec 'a link' 's/"100644 "\*)/"100"*)/'
	mutant sel conflict 'is unmerged' "s/full \"path \$n is unmerged\"/:/"
	mutant sel link-tree 'no plain' 's/ && \[ ! -L "$p" \]//'
	mutant sel exec-tree 'no plain' 's/ && \[ ! -x "$p" \]//'
	mutant sel never - 's/ in \*\/\.\* | / in /'
	mutant sel never - 's/\*\/\[Cc\][^ ]* | //'
	mutant sel never - 's/ | \*\/\[Aa\][^ ]*) full/) full/'
	mutant sel none 'no path' 's/^\[ "$n" -gt 0 \].*//'
	mutant sel no-nul 'NUL' 's/^\[ -z "$p" \].*/n=1/'
	mutant sel no-base 'the base' 's/ || full "the base cannot be read"//'
	mutant sel no-list 'the changed paths' 's/^\[ -f "$2" \].*//'
	mutant sel no-git 'git failed' 's/|| full "git failed on path $n"/|| :/'
	mutant gate own full 's|git show "$gate_base:scripts/text-select.sh"|cat scripts/text-select.sh|'
	mutant gate gate-all full 's/"${GATE_ALL:-}" = 1/"" = 1/'
	mutant gate text short 's/^	exit 0$/	:/'
	mutant gate text short 's/^	gate_passed=short$/	:/'
	mutant gate text short 's/gate_record short/gate_record pass/'
	mutant gate text short 's/^	\[ -n "$gate_hdr" \] || \[ -z "$gate_text" \].*//'
	mutant gate text short 's/ CHECK_IDENTITY_ENV_PRE_PUSH=0$//'
	mutant gate text short 's/^	GATE_PRE_PUSH_IN_IDENTITY_ENV= /	/'
	mutant gate text short 's/|| GATE_QUICK= /|| : /'
	[ "$(uname -s)" != Darwin ] || mutant gate text short 's/^if \[ -z "$gate_text" \] && \[ "$(uname/if [ "$(uname/'
	mutant gate gate-all full 's/^unset CHECK_IDENTITY_ENV_PRE_PUSH$//'
	[ -z "$DASH" ] || mutant gate dash full 's/^		gate_text=$/		:/'
	mutant hook told-and-handed 1 's/ && \[ "${GATE_PRE_PUSH_IN_IDENTITY_ENV:-}" != 1 \]//'
	mutant hook neither 1 's/^prepush=1$/prepush=0/'
	mutant hook told 0 's/^	\[ "$prepush:$check" .*//'
	mutant gate stranger full 's/! gate_text=$(gate_list "$gate_tmp\/text" "$gate_names")/! gate_text=$(cat "$gate_tmp\/text")/'
fi

[ "$fails" -eq 0 ] || { echo "$me: $fails of $n cases failed" >&2; exit 1; }
echo "$me: ok, $n cases" && _ok=1
