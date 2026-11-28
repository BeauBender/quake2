#!/bin/sh
# Invariant (TASK110 slice 1): scripts/pins/imgq.c, the image-quality metric
# tool of the design's image-quality program (section 2 of
# docs/plans/metal-raytracing-design.md), computes what it says.
#
# (a) The tool and its host test, tests/imgq/imgq_test.c, build with the
#     toolchain alone (cc, no install), and every case of the test passes:
#     identical frames give infinite PSNR and SSIM 1, a constant offset the
#     analytic PSNR, SSIM a hand-computed one-window case, and the regions,
#     the luma, the material view and the three mask modes their known
#     values.
# (b) The command line, on frames made by scripts/pins/framediff.c: a frame
#     against itself prints "region=all" and each region with psnr=inf and
#     ssim=1 (cli-identical); a size mismatch exits 3 (cli-size); an unknown
#     option, a bad region name and a name given twice exit 1 (cli-usage);
#     an output that is a symbolic link is refused and its target left as
#     it was (cli-link).
# (c) Each mutant below, a copy of imgq.c with one decision broken, must be
#     refused by the case its line names, and still build (so it is the
#     case that refuses it, not the compiler). Each mutant's target text
#     occurs exactly once in imgq.c, so a mutant never lands on another
#     line than the one it means, and a target edited away fails here.
#
# Every program runs under the process supervisor (scripts/lib/supervise.sh)
# with a bound of 60 s; one that reaches it fails the check.
#
# Usage: tests/check-imgq.sh
set -u
cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
me=check-imgq
export LC_ALL=C

fail=0
bad() {
	printf '%s: %s\n' "$me" "$*"
	fail=1
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/imgq.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT

. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor"; exit 1; }

# bounded <command...>: the command under a 60 s bound; status 124 at the bound
bounded() {
	"$sv" --timeout 60 --grace 2 --name imgq -- "$@"
}

SRC=$root/scripts/pins/imgq.c
TEST=$root/tests/imgq/imgq_test.c
CFLAGS="-std=c99 -O1 -Wall -Wextra"

cc -O2 -o "${tmp:?}/framediff" "$root/scripts/pins/framediff.c" -lm || { echo "$me: framediff does not build"; exit 1; }
bounded "${tmp:?}/framediff" --gen "${tmp:?}/f64.tga" 64 48 7 > /dev/null || { echo "$me: framediff --gen failed"; exit 1; }
bounded "${tmp:?}/framediff" --gen "${tmp:?}/f32.tga" 32 48 7 > /dev/null || { echo "$me: framediff --gen failed"; exit 1; }
bounded "${tmp:?}/framediff" --block "${tmp:?}/f64.tga" "${tmp:?}/z64.tga" 0 0 64 48 0 > /dev/null || { echo "$me: framediff --block failed"; exit 1; }
bounded "${tmp:?}/framediff" --block "${tmp:?}/z64.tga" "${tmp:?}/m64.tga" 0 0 32 48 255 > /dev/null || { echo "$me: framediff --block failed"; exit 1; }

# suite <source> <dir>: builds the tool and the test from <source> in <dir>
# and runs (a) and (b); prints "ok <case>" or "FAIL <case>" lines, and
# "BUILD-FAIL" when either does not build
suite() {
	s=$1
	d=$2
	mkdir -p "${d:?}/run" || return 1
	# shellcheck disable=SC2086
	if ! cc $CFLAGS -o "${d:?}/imgq" "$s" -lm 2> "${d:?}/build.log" ||
		! cc $CFLAGS -DIMGQ_NO_MAIN -include "$s" -o "${d:?}/imgq_test" "$TEST" -lm 2>> "${d:?}/build.log"; then
		echo BUILD-FAIL
		return 0
	fi
	grep -q 'warning:' "${d:?}/build.log" && echo "FAIL build-warning"
	bounded "${d:?}/imgq_test" "${d:?}/run" 2> /dev/null | grep -E '^(ok|FAIL) '
	q="${d:?}/imgq"

	out=$(bounded "$q" "${tmp:?}/f64.tga" "${tmp:?}/f64.tga" --mask left="${tmp:?}/m64.tga" --mask whole="${tmp:?}/f64.tga" 2> /dev/null)
	n=$(printf '%s\n' "$out" | grep -c -E '^imgq region=(all|left|whole) pixels=[0-9]+ mse=0\.000000 psnr=inf ssim=1\.000000000 windows=[0-9]+ mad=0\.000000 w=64 h=48$')
	if [ "$n" = 3 ] && printf '%s\n' "$out" | sed -n 2p | grep -q '^imgq region=left pixels=1536 .* windows=1026 '; then
		echo "ok cli-identical"
	else
		echo "FAIL cli-identical"
	fi

	rc=0
	bounded "$q" "${tmp:?}/f64.tga" "${tmp:?}/f32.tga" > /dev/null 2>&1 || rc=$?
	if [ "$rc" = 3 ]; then echo "ok cli-size"; else echo "FAIL cli-size"; fi

	u=0
	for args in "--bogus x" "--mask Bad/Name=${tmp:?}/m64.tga" "--mask a=${tmp:?}/m64.tga --mask a=${tmp:?}/m64.tga" "--mask =${tmp:?}/m64.tga" "--mask"; do
		rc=0
		# shellcheck disable=SC2086
		bounded "$q" "${tmp:?}/f64.tga" "${tmp:?}/f64.tga" $args > /dev/null 2>&1 || rc=$?
		[ "$rc" = 1 ] || u=1
	done
	if [ "$u" = 0 ]; then echo "ok cli-usage"; else echo "FAIL cli-usage"; fi

	printf 'victim\n' > "${d:?}/victim"
	rm -f "${d:?}/link.tga"
	ln -s "${d:?}/victim" "${d:?}/link.tga"
	rc=0
	bounded "$q" --minus "${tmp:?}/m64.tga" "${tmp:?}/m64.tga" "${d:?}/link.tga" > /dev/null 2>&1 || rc=$?
	if [ "$rc" != 0 ] && [ "$(cat "${d:?}/victim")" = victim ] && [ -L "${d:?}/link.tga" ]; then
		echo "ok cli-link"
	else
		echo "FAIL cli-link"
	fi
}

# (a) and (b) on the tree's own source
suite "$SRC" "${tmp:?}/clean" > "${tmp:?}/clean.out"
cases=$(grep -c '^ok ' "${tmp:?}/clean.out")
if grep -v '^ok ' "${tmp:?}/clean.out" | grep -q .; then
	grep -v '^ok ' "${tmp:?}/clean.out" | sed "s/^/$me: /"
	bad "the tool or its host test fails on the tree's own source"
fi
[ "$cases" = 18 ] || bad "$cases cases passed, not the 18 of the test and the command line (one did not run, or a case was added without this count)"

# (c) mutant <name> <case> <target> <replacement>: imgq.c with the one
# occurrence of <target> replaced, refused by <case>
mutants=0
names=" "
mutant() {
	name=$1 want=$2
	case $names in *" $name "*) bad "the mutant $name is named twice" ;; esac
	names="$names$name "
	grep -q "^ok $want\$" "${tmp:?}/clean.out" || bad "the mutant $name names $want, which is no passing case"
	mkdir -p "${tmp:?}/m-$name" || exit 1
	n=0
	FROM=$3 TO=$4 awk '
		BEGIN { f = ENVIRON["FROM"]; t = ENVIRON["TO"]; n = 0 }
		{
			line = $0; out = ""
			while ((i = index(line, f)) > 0) {
				n++; out = out substr(line, 1, i - 1) t; line = substr(line, i + length(f))
			}
			print out line
		}
		END { exit n == 1 ? 0 : 4 }' "$SRC" > "${tmp:?}/m-$name/imgq.c" || n=$?
	if [ "$n" != 0 ]; then
		bad "the target of the mutant $name does not occur exactly once in scripts/pins/imgq.c: $3"
		return
	fi
	suite "${tmp:?}/m-$name/imgq.c" "${tmp:?}/m-$name" > "${tmp:?}/m-$name.out"
	if grep -q '^BUILD-FAIL$' "${tmp:?}/m-$name.out"; then
		bad "the mutant $name does not build, so no case refuses it"
	elif ! grep -q -E "^FAIL $want(:|\$)" "${tmp:?}/m-$name.out"; then
		bad "the mutant $name is not refused by the case $want"
	else
		mutants=$((mutants + 1))
	fi
}

mutant luma-order luma '0.299 * p[2] + 0.587 * p[1] + 0.114 * p[0]' '0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]'
mutant luma-round luma '0.114 * p[0] + 0.5)' '0.114 * p[0])'
mutant mask-channel mask-channel 'return (p[0] | p[1] | p[2]) != 0;' 'return p[0] != 0;'
mutant sigma ssim-hand '#define IQ_SIGMA 1.5' '#define IQ_SIGMA 2.5'
mutant k1 ssim-luminance '#define IQ_K1 0.01' '#define IQ_K1 0.02'
mutant k2 ssim-hand '#define IQ_K2 0.03' '#define IQ_K2 0.02'
mutant covariance ssim-hand '(2 * cxy + c2)' '(2 * fabs(cxy) + c2)'
mutant ssim-mean ssim-hand 'r->ssim / r->windows : NAN' 'r->ssim / r->pixels : NAN'
mutant window-rows regions 'if (y + 1 < IQ_WIN) continue;' 'if (y + 2 < IQ_WIN) continue;'
mutant psnr-inf identical 'mse == 0 ? HUGE_VAL :' 'mse == 0 ? 0 :'
mutant psnr-db offset '10 * log10(IQ_L * IQ_L / mse)' '20 * log10(IQ_L * IQ_L / mse)'
mutant mad-abs mad 'r[k].abserr += d < 0 ? -d : d;' 'r[k].abserr += d;'
mutant pixel-mask regions 'masks[k - 1], i)) continue;' 'masks[k - 1], 0)) continue;'
mutant window-mask regions 'masks[k - 1], ic)) continue;' 'masks[k - 1], 0)) continue;'
mutant material-tol material 'd > 4 || d < -4' 'd > 8 || d < -8'
mutant material-grey material 'p[1] != p[0] || p[2] != p[0] || ' ''
mutant edge-sides edge 'n >= 0 && n != id' 'n >= 0 && n > id'
mutant minus minus 'iq_marked(&a, i) && !iq_marked(&b, i)' 'iq_marked(&a, i)'
mutant unknown-mask matmask-unknown 'if (unknown) {' 'if (0) {'
mutant nofollow cli-link 'O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK' 'O_WRONLY | O_CREAT | O_NONBLOCK'
mutant size-check cli-size 'if (a->w == b->w && a->h == b->h) return 1;' 'return 1;'
mutant name-check cli-usage '!iq_valid_name(argv[i], (size_t)(eq - argv[i])) || ' ''
mutant region-order cli-identical 'iq_print(names[k], &r[k + 1], a.w, a.h);' 'iq_print(names[k], &r[nm - k], a.w, a.h);'

[ "$fail" = 0 ] || exit 1
echo "$me: OK ($cases cases pass; $mutants mutants, each refused by its own case)"
