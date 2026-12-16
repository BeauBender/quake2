#!/bin/sh
# Invariant: scripts/capacity-split.sh (TASK341, docs/runbook/TASK341.md)
# computes the 70/15/15 split from recorded API responses and never guesses.
#
# Offline: CAPACITY_SPLIT_FIXTURE_DIR points the script at recorded JSON, and
# a gh shim first on PATH records any call, so a call made with the fixture
# set fails the check. Cases:
#   - a labelled set gives a known split and the due class, in merge order,
#     over a body "Closes #N", a body "Part of #N" and a title card id;
#   - --last and --range pick the merges they name;
#   - a card with no kind: or no origin: exits non-zero naming PR and card;
#   - a PR naming no card exits non-zero naming the PR;
#   - a mutant that guesses a class for an unlabelled card must be caught.
set -u

root=$(cd "$(dirname "$0")/.." && pwd)
script=$root/scripts/capacity-split.sh
me=check-capacity-split
fail=0

tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-split-check.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT HUP INT TERM

mkdir -p "${tmp:?}/bin"
printf '#!/bin/sh\necho called >> "%s/gh-called"\nexit 99\n' "$tmp" > "${tmp:?}/bin/gh"
chmod +x "${tmp:?}/bin/gh"

bad() { echo "$me: FAIL: $*"; fail=1; }

# mkfix <dir>: ten merges. Cards: C1..C7 feature, C8 fix, C9 and C10 follow-up.
# #101..#103 close by body, #104 names its card in the body "Part of", #105 by
# the title alone; one closed-unmerged PR and one merge to another branch
# that must be ignored.
mkfix() {
	d=$1
	mkdir -p "${d:?}"
	printf '{"default_branch":"main"}\n' > "${d:?}/repo.json"
	{
		printf '['
		i=1
		while [ $i -le 10 ]; do
			pr=$((100 + i))
			case $i in
			4) body="Part of #$((200 + i))" ;;
			5) body="no card here" ;;
			*) body="Closes #$((200 + i))" ;;
			esac
			[ $i -eq 1 ] || printf ','
			printf '{"number":%d,"merged_at":"2026-12-01T00:%02d:00Z","base":{"ref":"main"},"title":"C%d: title %d","body":"%s"}' "$pr" "$i" "$i" "$i" "$body"
			i=$((i + 1))
		done
		printf ',{"number":150,"merged_at":null,"base":{"ref":"main"},"title":"X1: closed","body":"Closes #299"}'
		printf ',{"number":151,"merged_at":"2026-12-02T00:00:00Z","base":{"ref":"other"},"title":"X2: other","body":"Closes #299"}'
		printf ']\n'
	} > "${d:?}/pulls.json"
	i=1
	while [ $i -le 10 ]; do
		case $i in
		[1-7]) k=kind:feature; o=origin:owner ;;
		8) k=kind:fix; o=origin:ci ;;
		*) k=kind:fix; o=origin:review ;;
		esac
		lab="{\"name\":\"id:C$i\"},{\"name\":\"$k\"},{\"name\":\"$o\"},{\"name\":\"model:sonnet\"}"
		printf '{"labels":[%s]}\n' "$lab" > "${d:?}/issue-$((200 + i)).json"
		printf '[{"labels":[%s]}]\n' "$lab" > "${d:?}/labelled-C$i.json"
		i=$((i + 1))
	done
}

# run <script> <fixture dir> <args...>: sets rc and out (stdout and stderr).
run() {
	s=$1; fx=$2; shift 2
	out=$(PATH="${tmp:?}/bin:$PATH" CAPACITY_SPLIT_FIXTURE_DIR=$fx "$s" --repo fixture/repo "$@" 2>&1)
	rc=$?
}

good=${tmp:?}/good
mkfix "$good"

# 1. a labelled set: 7 features, 1 fix, 2 follow-ups; the fix is due.
run "$script" "$good" --last 10
[ "$rc" -eq 0 ] || bad "labelled set exited $rc: $out"
printf '%s\n' "$out" | head -n 1 | grep -q '^PR #101  C1  feature$' || bad "first line is not PR #101 C1 feature: $out"
printf '%s\n' "$out" | grep -q '^PR #108  C8  fix$' || bad "PR #108 is not a fix: $out"
printf '%s\n' "$out" | grep -q '^PR #110  C10  followup$' || bad "PR #110 is not a follow-up: $out"
printf '%s\n' "$out" | grep -q '^feature     7   70.0%' || bad "feature count or percent wrong: $out"
printf '%s\n' "$out" | grep -q '^fix         1   10.0%' || bad "fix count or percent wrong: $out"
printf '%s\n' "$out" | grep -q '^followup    2   20.0%' || bad "follow-up count or percent wrong: $out"
printf '%s\n' "$out" | grep -qx 'due: fix' || bad "due class is not fix: $out"
printf '%s\n' "$out" | grep -c '^PR #15[01]' | grep -qx 0 || bad "an unmerged or other-branch PR was counted: $out"

# 2. --last and --range pick merges; the default last is 20 (all ten here).
run "$script" "$good" --last 3
printf '%s\n' "$out" | grep -qx 'merges: 3' || bad "--last 3 did not give three merges: $out"
run "$script" "$good" --range 101..104
printf '%s\n' "$out" | grep -qx 'merges: 4' || bad "--range 101..104 did not give four merges: $out"
run "$script" "$good"
printf '%s\n' "$out" | grep -qx 'merges: 10' || bad "default did not give the ten merges: $out"

# 3. no network with the fixture set.
[ ! -e "${tmp:?}/gh-called" ] || bad "gh was called with the fixture directory set"

# 4. a card with no origin: exits non-zero, naming PR and card; no split.
nolabel() { # <dir> <issue> <label json list>
	printf '{"labels":[%s]}\n' "$3" > "${1:?}/issue-$2.json"
}
unl=${tmp:?}/unl
mkfix "$unl"
nolabel "$unl" 203 '{"name":"id:C3"},{"name":"kind:feature"}'
check_unlabelled() { # <script> -> 0 when it refuses as it must
	run "$1" "$unl" --last 10
	[ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'PR #103' && printf '%s\n' "$out" | grep -q 'C3' && ! printf '%s\n' "$out" | grep -q '^due:'
}
check_unlabelled "$script" || bad "unlabelled card was not refused with PR #103 and C3 named (rc=$rc): $out"
nolabel "$unl" 203 '{"name":"id:C3"},{"name":"origin:owner"}'
check_unlabelled "$script" || bad "card with no kind: was not refused (rc=$rc): $out"

# 5. a PR naming no card exits non-zero.
nocard=${tmp:?}/nocard
mkfix "$nocard"
sed 's/"title":"C5: title 5"/"title":"no id here"/' "${good:?}/pulls.json" > "${nocard:?}/pulls.json"
run "$script" "$nocard" --last 10
{ [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q 'PR #105 names no card'; } || bad "PR naming no card was not refused (rc=$rc): $out"

# 6. the mutant: a script that guesses a class for an unlabelled card must be
# caught by case 4's assertion.
mut=${tmp:?}/capacity-split-mutant.sh
sed -e 's/^\tif \[ "\$haskind" -eq 0 \] || \[ "\$hasorigin" -eq 0 \]; then$/\tif false; then/' \
	-e 's/^\tclass=""$/\tclass=fix/' "$script" > "$mut"
chmod +x "$mut"
cmp -s "$script" "$mut" && bad "the guessing mutant is the script itself"
run "$mut" "$unl" --last 10
[ "$rc" -eq 0 ] || bad "the guessing mutant did not guess (rc=$rc): $out"
if check_unlabelled "$mut"; then bad "the guessing mutant was not refused: the check cannot tell"; fi

[ "$fail" -eq 0 ] && echo "$me: ok"
exit "$fail"
