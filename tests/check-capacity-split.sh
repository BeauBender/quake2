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
#   - a mutant that guesses a class for an unlabelled card must be caught;
#   - a kind: the table does not class (kind:decision, even with
#     origin:review), two kind: labels, and an origin: not in the live label
#     set are refused; a mutant without the unclassed refusal must be caught;
#   - a card id at the start of the title wins over the body, and the body's
#     keyword needs a word boundary ("prefixes #13" is not "fixes #13");
#   - --range is a merge-time window: an older-numbered PR merged inside it
#     is included;
#   - with no fixture, a gh shim that prints one page and fails ends the run
#     with exit 2 and no split;
#   - a failed per-card lookup ends the run with exit 2, and a mutant that
#     sends it back to the labelling path must be caught;
#   - a TERM during a gh call ends the run with 143 and no scratch left.
set -u

root=$(cd "$(dirname "$0")/.." && pwd)
script=$root/scripts/capacity-split.sh
me=check-capacity-split
fail=0

tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-split-check.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'rm -rf "${tmp:?}"' HUP INT TERM

# The gh shim: it logs every call; with GH_FIXTURE unset it fails (exit 99).
# With GH_FIXTURE set it serves the recorded files for the endpoint, applies
# --jq as gh does, and GH_MODE=pagefail makes the pulls call fail after its
# page, GH_MODE=term sends TERM to its caller.
mkdir -p "${tmp:?}/bin"
printf '%s\n' '#!/bin/sh' \
	"echo called >> \"$tmp/gh-called\"" \
	'[ -n "${GH_FIXTURE:-}" ] || exit 99' \
	'[ "${GH_MODE:-}" = term ] && { kill -TERM "$PPID"; exit 0; }' \
	'ep=""; jqx=""' \
	'while [ $# -gt 0 ]; do' \
	'	case $1 in' \
	'	api|--paginate) ;;' \
	'	--jq) jqx=$2; shift ;;' \
	'	-*) ;;' \
	'	*) [ -n "$ep" ] || ep=$1 ;;' \
	'	esac' \
	'	shift' \
	'done' \
	'[ "${GH_MODE:-}" = idfail ] && case $ep in *labels=id:*) exit 1 ;; esac' \
	'case $ep in' \
	'*labels=id:*) x=${ep#*labels=id:}; f=labelled-${x%%&*}.json ;;' \
	'*/labels*) f=labels.json ;;' \
	'*/pulls\?*) f=pulls.json ;;' \
	'*/issues/*) f=issue-${ep##*/}.json ;;' \
	'repos/*) f=repo.json ;;' \
	'*) exit 98 ;;' \
	'esac' \
	'if [ -n "$jqx" ]; then jq -r "$jqx" < "$GH_FIXTURE/$f"; else cat "$GH_FIXTURE/$f"; fi' \
	'case $ep in */pulls\?*) [ "${GH_MODE:-}" = pagefail ] && exit 1 ;; esac' \
	'exit 0' > "${tmp:?}/bin/gh"
chmod +x "${tmp:?}/bin/gh"

bad() { echo "$me: FAIL: $*"; fail=1; }

# mkfix <dir>: ten merges. Cards: C1..C7 feature, C8 fix, C9 and C10 follow-up.
# #101..#103 close by body, #104 names its card in the body "Part of", #105 to
# #110 by the title; one closed-unmerged PR and one merge to another branch
# that must be ignored. labels.json is the repository's label set.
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
			case $i in [1-4]) title="title $i" ;; *) title="C$i: title $i" ;; esac
			printf '{"number":%d,"merged_at":"2026-12-01T00:%02d:00Z","base":{"ref":"main"},"title":"%s","body":"%s"}' "$pr" "$i" "$title" "$body"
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
	printf '[{"name":"origin:owner"},{"name":"origin:ci"},{"name":"origin:review"},{"name":"kind:fix"}]\n' > "${d:?}/labels.json"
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
sed -e 's/^\tif \[ -n "\$why" \]; then$/\tif false; then/' \
	-e 's/^\tclass=""$/\tclass=fix/' "$script" > "$mut"
chmod +x "$mut"
cmp -s "$script" "$mut" && bad "the guessing mutant is the script itself"
run "$mut" "$unl" --last 10
[ "$rc" -eq 0 ] || bad "the guessing mutant did not guess (rc=$rc): $out"
if check_unlabelled "$mut"; then bad "the guessing mutant was not refused: the check cannot tell"; fi

# 7. unclassed and conflicting labels are refused, naming PR and card.
cls=${tmp:?}/cls
mkfix "$cls"
check_refused() { # <script> <label json list> <what> -> 0 when refused as it must
	nolabel "$cls" 203 "$2"
	run "$1" "$cls" --last 10
	[ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'PR #103' && printf '%s\n' "$out" | grep -q 'C3' && ! printf '%s\n' "$out" | grep -q '^due:'
}
decision='{"name":"id:C3"},{"name":"kind:decision"},{"name":"origin:review"}'
check_refused "$script" "$decision" || bad "kind:decision with origin:review was not refused (rc=$rc): $out"
check_refused "$script" '{"name":"id:C3"},{"name":"kind:feature"},{"name":"kind:fix"},{"name":"origin:owner"}' ||
	bad "a card with two kind: labels was not refused (rc=$rc): $out"
check_refused "$script" '{"name":"id:C3"},{"name":"kind:feature"},{"name":"origin:nowhere"}' ||
	bad "an origin: not in the label set was not refused (rc=$rc): $out"
mut2=${tmp:?}/capacity-split-mutant2.sh
sed '/the unclassed refusal/d' "$script" > "$mut2"
chmod +x "$mut2"
cmp -s "$script" "$mut2" && bad "the unclassed-refusal mutant is the script itself"
if check_refused "$mut2" "$decision"; then bad "the mutant without the unclassed refusal was not caught"; fi

# 8. the title's card id wins, and "prefixes #13" is no keyword.
ttl=${tmp:?}/ttl
mkfix "$ttl"
jq -c '. + [{"number":111,"merged_at":"2026-12-01T00:11:00Z","base":{"ref":"main"},"title":"T2: b","body":"This prefixes #13 in names. Closes #12"}]' \
	"${good:?}/pulls.json" > "${ttl:?}/pulls.json"
printf '[{"labels":[{"name":"id:T2"},{"name":"kind:feature"},{"name":"origin:owner"}]}]\n' > "${ttl:?}/labelled-T2.json"
printf '{"labels":[{"name":"id:X12"},{"name":"kind:fix"},{"name":"origin:ci"}]}\n' > "${ttl:?}/issue-12.json"
printf '{"labels":[{"name":"id:X13"},{"name":"kind:fix"},{"name":"origin:ci"}]}\n' > "${ttl:?}/issue-13.json"
run "$script" "$ttl" --last 1
{ [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -qx 'PR #111  T2  feature'; } || bad "PR #111 was not classed by its title card T2 (rc=$rc): $out"
printf '%s\n' '{"number":112,"merged_at":"2026-12-01T00:12:00Z","base":{"ref":"main"},"title":"b","body":"This prefixes #13 in names. Closes #12"}' > "${tmp:?}/p112"
jq -c --slurpfile p "${tmp:?}/p112" '. + $p' "${ttl:?}/pulls.json" > "${tmp:?}/pulls" && mv "${tmp:?}/pulls" "${ttl:?}/pulls.json"
run "$script" "$ttl" --last 1
{ [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -qx 'PR #112  X12  fix'; } || bad "PR #112 was not classed by Closes #12 (rc=$rc): $out"

# 9. --range is a merge-time window: #90, merged between #102 and #103, is in.
rng=${tmp:?}/rng
mkfix "$rng"
jq -c '. + [{"number":90,"merged_at":"2026-12-01T00:02:30Z","base":{"ref":"main"},"title":"C1: late","body":""}]' \
	"${good:?}/pulls.json" > "${rng:?}/pulls.json"
run "$script" "$rng" --range 101..104
{ [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -qx 'merges: 5' && printf '%s\n' "$out" | grep -qx 'PR #90  C1  feature'; } ||
	bad "--range 101..104 did not include #90, merged inside the window (rc=$rc): $out"

# 10. with no fixture, gh failing after one page ends the run: exit 2, no split.
out=$(PATH="${tmp:?}/bin:$PATH" GH_FIXTURE=$good GH_MODE=pagefail "$script" --repo fixture/repo --last 10 2>&1)
rc=$?
{ [ "$rc" -eq 2 ] && printf '%s\n' "$out" | grep -q 'capacity-split: gh api failed' && ! printf '%s\n' "$out" | grep -q '^due:'; } ||
	bad "a failed paginated gh call was not refused (rc=$rc): $out"
out=$(PATH="${tmp:?}/bin:$PATH" GH_FIXTURE=$good "$script" --repo fixture/repo --last 10 2>&1)
rc=$?
{ [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -qx 'due: fix'; } || bad "the gh shim run without failure did not give the split (rc=$rc): $out"

# 10b. a failed per-card lookup is a gh failure (exit 2), not a labelling one.
out=$(PATH="${tmp:?}/bin:$PATH" GH_FIXTURE=$good GH_MODE=idfail "$script" --repo fixture/repo --last 10 2>&1)
rc=$?
{ [ "$rc" -eq 2 ] && printf '%s\n' "$out" | grep -q 'gh api failed' && ! printf '%s\n' "$out" | grep -q '^due:'; } ||
	bad "a failed card lookup was not a gh failure (rc=$rc): $out"
mut3=${tmp:?}/capacity-split-mutant3.sh
sed 's/^\t\t\[ "\$st" -ne 2 \] || ghfail "issues?labels=id:.*$/\t\t:/' "$script" > "$mut3"
chmod +x "$mut3"
cmp -s "$script" "$mut3" && bad "the lookup mutant is the script itself"
out=$(PATH="${tmp:?}/bin:$PATH" GH_FIXTURE=$good GH_MODE=idfail "$mut3" --repo fixture/repo --last 10 2>&1)
rc=$?
if [ "$rc" -eq 2 ] && printf '%s\n' "$out" | grep -q 'gh api failed'; then bad "the mutant that drops the lookup failure was not caught"; fi

# 11. a TERM during a gh call: exit 143 and the scratch directory removed.
# TERM, not INT: the merge gate starts the gate with INT ignored.
mkdir -p "${tmp:?}/td"
out=$(PATH="${tmp:?}/bin:$PATH" TMPDIR="${tmp:?}/td" GH_FIXTURE=$good GH_MODE=term "$script" --repo fixture/repo 2>&1)
rc=$?
[ "$rc" -eq 143 ] || bad "TERM did not end the run with 143 (rc=$rc): $out"
[ -z "$(ls -A "${tmp:?}/td")" ] || bad "TERM left the scratch directory: $(ls -A "${tmp:?}/td")"

[ "$fail" -eq 0 ] && echo "$me: ok"
_ok=1
exit "$fail"
