#!/bin/sh
# Invariant (FIX564): the Cppcheck job does not fail because one image registry
# refuses. .github/scripts/pull-image.sh gets the image, by its digest, from
# the first of its registries that gives it, and .github/workflows/cppcheck.yml
# runs Cppcheck in that image as the job did when it was a job container.
#
#   cases     the script against a stand-in docker, timeout and sleep, first
#             on PATH. docker does what the case's plan says for each registry,
#             in each round: gives the image, refuses with the words of
#             public.ecr.aws, is slow, hangs, or hangs and ignores TERM. No case
#             waits: docker says how long it would have taken, and timeout and
#             sleep add that up on a clock in a file.
#               first       the first registry gives it: one pull
#               refused     the first refuses, the second gives it; the log
#                           holds the registry's words
#               hangs       the first does not answer, the second gives it
#               deaf        the same with a docker that ignores TERM
#               slow        the first gives it just before the limit: used
#               third       only the third gives it
#               round2      all refuse once, then the first gives it
#               none        all refuse, both rounds: status 1, no image, and
#                           one ::error:: line, the last, that says so
#               nonedeaf    all hang and ignore TERM: the same, and the clock
#                           stands at the most the script can take, which is
#                           under the step's timeout-minutes and under 10
#                           minutes with a minute to spare
#               words       a registry answers with shell code and with
#                           commands to the runner, plain and behind a written
#                           \n or \043: nothing runs, and no line holds a
#                           command but the script's own. sh must be a shell
#                           whose echo turns those two into characters, as
#                           macOS's and the runner's (dash) do
#             In each, the pulls are exactly the ones expected, every one of
#             the digest asked for, and PULLED_IMAGE names the one that worked;
#   argument  a name without a digest, a short, long or upper-case one, a
#             registry in the name, shell text, an option, none, two: status 2
#             and no pull. No GITHUB_ENV: a failure and no pull;
#   workflow  the run: steps of cppcheck.yml, read by ruby's yaml and run by
#             sh -e, with the first registry refusing. The stand-in docker run
#             takes only the image that was pulled, and runs the command with a
#             stand-in apt and cppcheck. apt gets its two calls, and cppcheck
#             the arguments that it had as a job container, one by one; the file
#             that it writes is where the upload looks; the upload's category is
#             the old one; a cppcheck that fails fails the step;
#   mutants   copies of the script that ask one registry only, or one round
#             only, or set no limit, or no KILL after it, or take any argument,
#             or drop the digest, or the error line, or the cleaning of the
#             registry's words, or print them with echo, or name another image
#             than the one pulled, or end well with no image: each must fail a
#             case. So must four
#             copies of the workflow: one with an argument of Cppcheck left out,
#             one with the quotes of an argument lost,
#             one with the category changed, one with a step limit under the
#             script's.
#
# What a stand-in cannot show: that the registries hold the image, and that
# the runner's docker and timeout do as documented (docs/runbook/FIX564.md).
#
# Every write stays under one mktemp -d directory, removed on exit. Needs sh,
# ruby (its yaml), sed, grep, cmp and mktemp; no network and no docker.
# Usage: tests/check-pull-image.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
unset GITHUB_ENV RUBYOPT RUBYLIB IMAGE PULLED_IMAGE
me=check-pull-image
script=$PWD/.github/scripts/pull-image.sh
wf=$PWD/.github/workflows/cppcheck.yml
for f in "$script" "$wf"; do
	[ -f "$f" ] || { echo "$me: missing $f" >&2; exit 1; }
done
command -v ruby > /dev/null 2>&1 || { echo "$me: ruby is needed to read the workflow" >&2; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pull-image-check.XXXXXX")
_ok=0
trap 'rm -rf "${tmp:?}"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)

fails=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# ── the stand-ins ───────────────────────────────────────────────────────
# Each works in the directory W: plan (a line for each registry: its name and
# what it does in round 1, in round 2), pulls (the references asked for),
# clock (seconds, one number a line), took (of the last docker), ran.
mkdir "${tmp:?}/bin" "${tmp:?}/inside"
cat > "${tmp:?}/bin/docker" << 'EOF'
#!/bin/sh
if [ "$1" = run ]; then
	shift
	never=0 vol= dir=
	while :; do
		case $1 in
		--pull=never) never=1; shift ;;
		--rm) shift ;;
		-v) vol=$2; shift 2 ;;
		-w) dir=$2; shift 2 ;;
		-*) echo "docker: an option the check does not know: $1" >&2; exit 125 ;;
		*) break ;;
		esac
	done
	[ "$never" = 1 ] && grep -Fqx "$1" "$W/have" || { echo "docker: no such image: $1" >&2; exit 125; }
	[ "$vol" = "$dir:$dir" ] || { echo "docker: $dir is not mounted" >&2; exit 125; }
	shift
	cd "$dir" || exit 125
	PATH=$INSIDE:/usr/bin:/bin exec "$@"
fi
[ "$#" = 3 ] && [ "$1 $2" = "pull -q" ] || { echo "docker: not a pull: $*" >&2; exit 64; }
echo "$3" >> "$W/pulls"
name=${3%/*}
round=$(grep -Fc "$name/" "$W/pulls")
does=$(sed -n "s|^$name ||p" "$W/plan" | cut -d ' ' -f "$round")
echo 0 > "$W/took"
case $does in
gives) ;;
slow) echo 59 > "$W/took" ;;
hangs | deaf)
	# Without a limit nobody would ever see the end of it.
	[ -n "${LIMITED:-}" ] || echo "for ever" >> "$W/clock"
	echo "$does" > "$W/took"
	exit 1
	;;
refuses)
	echo "Error response from daemon: error from registry: Data limit exceeded" >&2
	exit 1
	;;
words)
	printf '%s\n' '::error::planted' \
		'x\n::warning::y\n\043\043[error]z '"##[error]\$(touch $W/ran) \`touch $W/ran\`; touch $W/ran ::warning::x" >&2
	exit 1
	;;
*) echo "docker: no plan for $3, round $round" >&2; exit 64 ;;
esac
echo "$3" >> "$W/have"
echo "$3"
EOF
cat > "${tmp:?}/bin/timeout" << 'EOF'
#!/bin/sh
# timeout -k GRACE LIMIT COMMAND..., and no other form
case $1 in
-k) grace=$2; shift 2 ;;
*) grace="for ever" ;;
esac
limit=$1
shift
st=0
LIMITED=1 "$@" || st=$?
took=$(cat "$W/took")
case $took in
hangs) took=$limit st=124 ;;
deaf)
	echo "$grace" >> "$W/clock"
	took=$limit st=137
	;;
*) [ "$took" -le "$limit" ] || { took=$limit st=124; } ;;
esac
echo "$took" >> "$W/clock"
exit "$st"
EOF
printf '%s\n' '#!/bin/sh' 'echo "$1" >> "$W/clock"' > "${tmp:?}/bin/sleep"
printf '%s\n' '#!/bin/sh' 'echo "apt $*" >> "$W/ran"' > "${tmp:?}/inside/apt"
cat > "${tmp:?}/inside/cppcheck" << 'EOF'
#!/bin/sh
printf '%s\n' "$@" > "$W/args"
echo '{}' > cppcheck_results.sarif
exit "${CPPCHECK_ENDS:-0}"
EOF
chmod +x "$tmp"/bin/* "$tmp"/inside/*

ecr=public.ecr.aws/docker/library
gcr=mirror.gcr.io/library
hub=docker.io/library
digest=sha256:2d46f43b677a047cfab870549eea0d83d0a9bea2f55b3f481efc901043916c2a
img=debian@$digest
n=0

# fresh PLAN: a new directory W with that plan, "ecr1 ecr2, gcr1 gcr2, hub1 hub2".
fresh()
{
	n=$((n + 1))
	W=$tmp/w$n
	mkdir "$W"
	: > "$W/pulls"
	: > "$W/clock"
	: > "$W/have"
	: > "$W/env"
	printf '%s\n' "$ecr ${1%%,*}" > "$W/plan"
	_p=${1#*, }
	printf '%s\n' "$gcr ${_p%%,*}" "$hub ${_p#*, }" >> "$W/plan"
}

# run_script SCRIPT ARG...: its status in st, its output in $W/log.
run_script()
{
	_s=$1
	shift
	st=0
	env PATH="$tmp/bin:$PATH" W="$W" GITHUB_ENV="$W/env" TMPDIR="$W" sh "$_s" "$@" \
		> "$W/log" 2>&1 < /dev/null || st=$?
}

# seconds: what the clock adds up to, or "for ever".
seconds()
{
	awk '/[^0-9]/ { e = 1 } { s += $1 } END { print e ? "for ever" : s + 0 }' "$W/clock"
}

# expect CASE STATUS "PULLED FROM" "SOURCES ASKED": the last run.
expect()
{
	[ "$st" -eq "$2" ] || bad "$1: status $st, not $2: $(tail -n 1 "$W/log")"
	: > "$W/want"
	for _r in $4; do printf '%s\n' "$_r/$img" >> "$W/want"; done
	cmp -s "$W/want" "$W/pulls" || bad "$1: the pulls are not the ones expected: $(tr '\n' ' ' < "$W/pulls")"
	: > "$W/want"
	[ -z "$3" ] || printf 'PULLED_IMAGE=%s\n' "$3/$img" > "$W/want"
	cmp -s "$W/want" "$W/env" || bad "$1: the later steps get: $(cat "$W/env")"
	[ "$(grep -c '^::' "$W/log" || true)" -eq "$2" ] || bad "$1: not $2 line(s) for the runner"
	if [ "$2" -ne 0 ]; then
		tail -n 1 "$W/log" | grep -q "^::error::pull-image: no registry gave $img; " ||
			bad "$1: the last line does not say that no registry gave the image"
	fi
}

all="$ecr $gcr $hub"
cases()
{
	fresh "gives x, gives x, gives x"
	run_script "$1" "$img"
	expect first 0 "$ecr" "$ecr"
	fresh "refuses x, gives x, gives x"
	run_script "$1" "$img"
	expect refused 0 "$gcr" "$ecr $gcr"
	grep -q "$ecr, .*error from registry: Data limit exceeded" "$W/log" || bad "refused: the log lacks the registry's words"
	fresh "hangs x, gives x, gives x"
	run_script "$1" "$img"
	expect hangs 0 "$gcr" "$ecr $gcr"
	[ "$(seconds)" != "for ever" ] || bad "hangs: a pull has no limit"
	fresh "deaf x, gives x, gives x"
	run_script "$1" "$img"
	expect deaf 0 "$gcr" "$ecr $gcr"
	[ "$(seconds)" != "for ever" ] || bad "deaf: a pull that ignores TERM has no limit"
	fresh "slow x, gives x, gives x"
	run_script "$1" "$img"
	expect slow 0 "$ecr" "$ecr"
	fresh "refuses x, hangs x, gives x"
	run_script "$1" "$img"
	expect third 0 "$hub" "$all"
	fresh "refuses gives, refuses x, refuses x"
	run_script "$1" "$img"
	expect round2 0 "$ecr" "$all $ecr"
	fresh "refuses refuses, refuses refuses, refuses refuses"
	run_script "$1" "$img"
	expect none 1 "" "$all $all"
	fresh "deaf deaf, deaf deaf, deaf deaf"
	run_script "$1" "$img"
	expect nonedeaf 1 "" "$all $all"
	most=$(seconds)
	case $most in
	*[!0-9]*) bad "nonedeaf: no limit" ;;
	*) [ "$most" -le 540 ] || bad "nonedeaf: $most seconds" ;;
	esac
	fresh "words x, gives x, gives x"
	run_script "$1" "$img"
	expect words 0 "$gcr" "$ecr $gcr"
	[ ! -e "$W/ran" ] || bad "words: the registry's text ran"
	! grep -F '##[' "$W/log" > /dev/null || bad "words: the registry's text reached the runner as a command"
	grep -q 'touch' "$W/log" || bad "words: the log lacks the registry's text"

	# argument
	hex=${digest#sha256:}
	for _a in debian debian:testing "$hex" "@$digest" "debian@sha256:${hex%?}" "debian@sha256:${hex}0" \
		"debian@sha256:2D${hex#2d}" "debian:testing@$digest" "example.org/debian@$digest" \
		"--all-tags@$digest" "\$(touch ran)@$digest" "debian@$digest@$digest" "debian $img" ""; do
		fresh "gives x, gives x, gives x"
		run_script "$1" "$_a"
		[ "$st" -eq 2 ] && [ ! -s "$W/pulls" ] && [ ! -s "$W/env" ] || bad "argument '$_a': status $st, not refused"
	done
	fresh "gives x, gives x, gives x"
	run_script "$1"
	[ "$st" -eq 2 ] && [ ! -s "$W/pulls" ] || bad "no argument: status $st, not refused"
	run_script "$1" "$img" "$img"
	[ "$st" -eq 2 ] && [ ! -s "$W/pulls" ] || bad "two arguments: status $st, not refused"
	st=0
	env PATH="$tmp/bin:$PATH" W="$W" TMPDIR="$W" sh "$1" "$img" > "$W/log" 2>&1 < /dev/null || st=$?
	[ "$st" -ne 0 ] && [ ! -s "$W/pulls" ] || bad "no GITHUB_ENV: status $st"
}

# ── the workflow ────────────────────────────────────────────────────────
# The arguments that Cppcheck had in the job container. Code scanning keeps
# its alerts only while they and the category stay (the comment there).
cat > "${tmp:?}/args" << 'EOF'
-j
4
--enable=all
--output-format=sarif
--output-file=cppcheck_results.sarif
--inconclusive
--library=posix
--check-level=exhaustive
--suppress=missingIncludeSystem
-DYQ2OSTYPE="Linux"
src
EOF
printf '%s\n' 'apt update' 'apt install -y cppcheck' > "${tmp:?}/apt"

# read_wf FILE: pull.sh, check.sh, image, minutes, sarif and category in $W.
read_wf()
{
	ruby --disable-gems -ryaml -e '
		j = YAML.safe_load(File.read(ARGV[0]))["jobs"]["cppcheck"]
		put = lambda { |n, v| File.write(File.join(ARGV[1], n), v.to_s) }
		runs = j["steps"].select { |s| s["run"] }
		up = j["steps"].select { |s| s["uses"].to_s.start_with?("github/codeql-action/upload-sarif@") }
		abort "not two run: steps, and the upload" unless runs.length == 2 && up.length == 1 && j["steps"].last.equal?(up[0])
		abort "a container: or a condition" if j["container"] || j["if"] || j["steps"].any? { |s| s["if"] || s["continue-on-error"] }
		put["pull.sh", runs[0]["run"]]
		put["check.sh", runs[1]["run"]]
		put["image", j["env"]["IMAGE"]]
		put["minutes", runs[0]["timeout-minutes"]]
		put["sarif", up[0]["with"]["sarif_file"]]
		put["category", up[0]["with"]["category"]]
	' "$1" "$W"
}

# workflow FILE: the steps of FILE, one after the other, as the runner does.
workflow()
{
	fresh "refuses x, gives x, gives x"
	mkdir -p "$W/tree/.github/scripts" "$W/tree/src"
	cp "$script" "$W/tree/.github/scripts/"
	read_wf "$1" || { bad "workflow: cannot read it"; return 0; }
	IMAGE=$(cat "$W/image")
	for _e in 0 3; do
		: > "$W/env"
		: > "$W/pulls"
		rm -f "$W/ran" "$W/args" "$W/tree/cppcheck_results.sarif"
		st=0
		(
			cd "$W/tree"
			export IMAGE W INSIDE="$tmp/inside" GITHUB_ENV="$W/env" TMPDIR="$W" CPPCHECK_ENDS="$_e"
			PATH=$tmp/bin:$PATH
			sh -e "$W/pull.sh" || exit 9
			PULLED_IMAGE=$(sed -n 's/^PULLED_IMAGE=//p' "$GITHUB_ENV")
			export PULLED_IMAGE
			sh -e "$W/check.sh"
		) > "$W/log" 2>&1 < /dev/null || st=$?
		[ "$st" -eq "$_e" ] || bad "workflow: status $st, not $_e: $(tail -n 1 "$W/log")"
		printf '%s\n' "$ecr/$IMAGE" "$gcr/$IMAGE" | cmp -s - "$W/pulls" || bad "workflow: the pulls are not the ones expected"
		cmp -s "$tmp/apt" "$W/ran" || bad "workflow: apt did not get its two calls"
		cmp -s "$tmp/args" "$W/args" || bad "workflow: the arguments of Cppcheck are not as they were"
		[ -f "$W/tree/$(cat "$W/sarif")" ] || bad "workflow: the results are not where the upload looks"
	done
	[ "$(cat "$W/category")" = .github/workflows/codeql.yml:cppcheck ] || bad "workflow: the category of the upload is not as it was"
	_m=$(cat "$W/minutes")
	case $_m in
	'' | *[!0-9]*) bad "workflow: the pull has no timeout-minutes" ;;
	*) [ "$((_m * 60))" -gt "$most" ] && [ "$_m" -lt 10 ] || bad "workflow: timeout-minutes $_m does not fit the script's $most seconds" ;;
	esac
}

[ "$(sh -c "echo 'a\\nb'" | wc -l)" -eq 2 ] || bad "sh is a shell whose echo leaves a written newline as it is: the case words shows nothing"
most=0
cases "$script"
workflow "$wf"
[ "$fails" -ne 0 ] || echo "$me: 10 cases, 16 wrong arguments and the workflow ok; no registry: ends after at most $most seconds"

# ── mutants ─────────────────────────────────────────────────────────────
# mutant NAME FILE LINE SED: a copy of FILE, whose line LINE (there once)
# SED changes, fails a case.
mutant()
{
	_c=$(grep -cF -- "$3" "$2" || true)
	[ "$_c" -eq 1 ] || { bad "mutant $1: '$3' found $_c times, want 1"; return 0; }
	sed "$4" "$2" > "${tmp:?}/mutant"
	! cmp -s "$2" "$tmp/mutant" || { bad "mutant $1: no change made"; return 0; }
	_before=$fails
	case $2 in
	*.yml) workflow "$tmp/mutant" 2> "$tmp/why" ;;
	*) cases "$tmp/mutant" 2> "$tmp/why" ;;
	esac
	if [ "$fails" -eq "$_before" ]; then
		bad "mutant $1: not caught"
	else
		fails=$_before
		echo "$me: mutant $1 caught: $(sed -n "1s/^$me: //p" "$tmp/why" | cut -c 1-90)"
	fi
}
real=$most
mutant one-registry "$script" "sources='" "s/^\(sources='[^ ]*\).*/\1'/"
mutant one-round "$script" 'rounds=2' 's/^rounds=2/rounds=1/'
mutant no-limit "$script" 'if timeout -k "$grace" "$try" docker' 's/if timeout -k "$grace" "$try" docker/if docker/'
mutant no-kill "$script" 'if timeout -k "$grace" "$try" docker' 's/timeout -k "$grace"/timeout/'
mutant long-limit "$script" 'try=60' 's/^try=60/try=120/'
mutant any-argument "$script" 'if [ -z "$name" ]' 's/^if \[ -z "$name" \].*/if false; then/'
mutant no-digest "$script" 'docker pull -q "$source/$image"' 's,pull -q "$source/$image",pull -q "$source/$name",'
mutant no-error-line "$script" 'echo "::error::$me' '/^echo "::error::/d'
mutant ends-well "$script" 'asked $rounds times each: $sources"' '/^echo "::error::/{n;s/exit 1/_ok=1; exit 0/;}'
mutant raw-words "$script" "| tr -cd ' -\"\$-~'" "s/ | tr -cd ' -\"\$-~'//"
mutant echo-words "$script" "printf '%s\n' \"\$me: \$source, round" "s/printf '%s.n' \(\"\$me: \$source, round\)/echo \1/"
mutant wrong-name "$script" "printf 'PULLED_IMAGE=%s" "s,PULLED_IMAGE=%s\\\\n' \"\$source/,PULLED_IMAGE=%s\\\\n' \"\${sources%% *}/,"
most=$real
mutant wf-argument "$wf" '--library=posix' 's/ --library=posix//'
mutant wf-quotes "$wf" '-DYQ2OSTYPE=\"Linux\"' 's/-DYQ2OSTYPE=\\"Linux\\"/-DYQ2OSTYPE="Linux"/'
mutant wf-category "$wf" 'category: ' 's/codeql.yml:cppcheck/cppcheck.yml:cppcheck/'
mutant wf-short-step "$wf" 'timeout-minutes: 8' 's/timeout-minutes: 8/timeout-minutes: 6/'

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails failure(s)" >&2
	exit 1
fi
echo "$me: ok"
_ok=1
