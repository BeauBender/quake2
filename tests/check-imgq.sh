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
#     option, a bad region name, a name given twice and the reserved name
#     all exit 1 (cli-usage); an output that is a symbolic link is refused
#     and its target left as it was (cli-link), one that is a device is
#     refused as no regular file (cli-nonreg), one that is a FIFO or a
#     directory is not opened and never hangs (cli-noopen), and a shorter
#     image over a longer file leaves no tail (cli-shrink).
# (b2) Hostile inputs, made here from a frame of framediff --gen with printf,
#     dd and tail, are each a format error, exit 3, with the message that
#     names the guard that refused it: a read that ends early, from a pipe
#     (cli-short), another type (cli-type), no pixels (cli-zero), a colour
#     map (cli-cmap), a depth of 25 (cli-depth), a header that promises
#     17 GB in an 18-byte file (cli-bigsize) and another row origin
#     (cli-origin); an image ID field is skipped and the same pixels score
#     psnr=inf (cli-idlen); a bad --matmask list, 7, 1,,2, 1, and the
#     empty one, exits 1 (cli-badlist).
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
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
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
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor"; exit 1; }

# bounded <command...>: the command under a 60 s bound; status 124 at the bound
bounded() {
	"$sv" --timeout 60 --grace 2 --name imgq -- "$@"
}

SRC=$root/scripts/pins/imgq.c
TEST=$root/tests/imgq/imgq_test.c

sh "$root/scripts/pins/build-tool.sh" "${tmp:?}/framediff" "$root/scripts/pins/framediff.c" || { echo "$me: framediff does not build"; exit 1; }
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
	if ! sh "$root/scripts/pins/build-tool.sh" "${d:?}/imgq" "$s" 2> "${d:?}/build.log" ||
		! sh "$root/scripts/pins/build-tool.sh" "${d:?}/imgq_test" -DIMGQ_NO_MAIN -include "$s" "$TEST" 2>> "${d:?}/build.log"; then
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
	for args in "--bogus x" "--mask all=${tmp:?}/m64.tga" "--mask Bad/Name=${tmp:?}/m64.tga" "--mask a=${tmp:?}/m64.tga --mask a=${tmp:?}/m64.tga" "--mask =${tmp:?}/m64.tga" "--mask"; do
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

	# an output that is a device passes the open and is refused as no regular file
	rc=0
	bounded "$q" --minus "${tmp:?}/m64.tga" "${tmp:?}/m64.tga" /dev/null > /dev/null 2> "${d:?}/err" || rc=$?
	if [ "$rc" = 1 ] && grep -q 'is not a regular file' "${d:?}/err"; then echo "ok cli-nonreg"; else echo "FAIL cli-nonreg"; fi

	# a FIFO nobody reads and a directory are refused at the open, with no hang
	mkfifo "${d:?}/fifo" 2> /dev/null
	mkdir -p "${d:?}/dir"
	u=0
	for o in "${d:?}/fifo" "${d:?}/dir"; do
		rc=0
		bounded "$q" --minus "${tmp:?}/m64.tga" "${tmp:?}/m64.tga" "$o" > /dev/null 2> "${d:?}/err" || rc=$?
		{ [ "$rc" = 1 ] && grep -q 'cannot open' "${d:?}/err"; } || u=1
	done
	if [ "$u" = 0 ]; then echo "ok cli-noopen"; else echo "FAIL cli-noopen"; fi

	# a shorter image over a longer file: the file is the image and no more (18 + 64 * 48 * 3)
	head -c 100000 /dev/zero > "${d:?}/long.tga"
	rc=0
	bounded "$q" --minus "${tmp:?}/m64.tga" "${tmp:?}/m64.tga" "${d:?}/long.tga" > /dev/null 2>&1 || rc=$?
	if [ "$rc" = 0 ] && [ "$(($(wc -c < "${d:?}/long.tga")))" = 9234 ]; then echo "ok cli-shrink"; else echo "FAIL cli-shrink"; fi

	# hostile inputs: refused with exit 3 and the message of the guard
	f=${tmp:?}/f64.tga
	# refuses <case> <message> <frame>: the frame as the candidate is a format error with that message
	refuses() {
		rc=0
		bounded "$q" "$f" "$3" > /dev/null 2> "${d:?}/err" || rc=$?
		if [ "$rc" = 3 ] && grep -q "$2" "${d:?}/err"; then echo "ok $1"; else echo "FAIL $1"; fi
	}
	rc=0
	head -c 100 "$f" | bounded "$q" "$f" /dev/stdin > /dev/null 2> "${d:?}/err" || rc=$?
	if [ "$rc" = 3 ] && grep -q 'short read' "${d:?}/err"; then echo "ok cli-short"; else echo "FAIL cli-short"; fi
	{ printf '\000\000\012'; tail -c +4 "$f"; } > "${d:?}/h-type.tga"
	refuses cli-type 'not an uncompressed truecolor' "${d:?}/h-type.tga"
	{ head -c 12 "$f"; printf '\000\000\000\000'; tail -c +17 "$f"; } > "${d:?}/h-zero.tga"
	refuses cli-zero 'has no pixels' "${d:?}/h-zero.tga"
	{ printf '\000\001'; tail -c +3 "$f"; } > "${d:?}/h-cmap.tga"
	refuses cli-cmap 'has a colour map' "${d:?}/h-cmap.tga"
	{ head -c 16 "$f"; printf '\031'; tail -c +18 "$f"; } > "${d:?}/h-depth.tga"
	refuses cli-depth 'unsupported depth' "${d:?}/h-depth.tga"
	printf '\000\000\002\000\000\000\000\000\000\000\000\000\377\377\377\377\040\000' > "${d:?}/h-big.tga"
	refuses cli-bigsize 'shorter than its header says' "${d:?}/h-big.tga"
	{ head -c 17 "$f"; printf '\040'; tail -c +19 "$f"; } > "${d:?}/h-origin.tga"
	refuses cli-origin 'differ in row origin' "${d:?}/h-origin.tga"

	# an image ID field is skipped: the same pixels, 5 ID bytes ahead of them
	{ printf '\005'; dd if="$f" bs=1 skip=1 count=17 2> /dev/null; printf 'abcde'; tail -c +19 "$f"; } > "${d:?}/h-id.tga"
	rc=0
	bounded "$q" "$f" "${d:?}/h-id.tga" > "${d:?}/out" 2> /dev/null || rc=$?
	if [ "$rc" = 0 ] && grep -q '^imgq region=all .* psnr=inf ssim=1\.000000000 ' "${d:?}/out"; then echo "ok cli-idlen"; else echo "FAIL cli-idlen"; fi

	# a bad --matmask list is a usage error, before any file is read
	u=0
	for l in 7 1,,2 1, 1,7 a; do
		rc=0
		bounded "$q" --matmask "$f" "${d:?}/ml.tga" "$l" > /dev/null 2>&1 || rc=$?
		[ "$rc" = 1 ] || u=1
	done
	rc=0
	bounded "$q" --matmask "$f" "${d:?}/ml.tga" "" > /dev/null 2>&1 || rc=$?
	[ "$rc" = 1 ] || u=1
	if [ "$u" = 0 ]; then echo "ok cli-badlist"; else echo "FAIL cli-badlist"; fi
}

# (a) and (b) on the tree's own source
suite "$SRC" "${tmp:?}/clean" > "${tmp:?}/clean.out"
cases=$(grep -c '^ok ' "${tmp:?}/clean.out")
if grep -v '^ok ' "${tmp:?}/clean.out" | grep -q .; then
	grep -v '^ok ' "${tmp:?}/clean.out" | sed "s/^/$me: /"
	bad "the tool or its host test fails on the tree's own source"
fi
[ "$cases" = 31 ] || bad "$cases cases passed, not the 18 of the test and the command line (one did not run, or a case was added without this count)"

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
mutant window-mask regions 'masks[k - 1], ic)) continue;' 'masks[k - 1], ic * 0)) continue;'
mutant material-tol material 'd > 4 || d < -4' 'd > 8 || d < -8'
mutant material-grey material 'p[1] != p[0] || p[2] != p[0] || ' ''
mutant edge-sides edge 'n >= 0 && n != id' 'n >= 0 && n > id'
mutant minus minus 'iq_marked(&a, i) && !iq_marked(&b, i)' 'iq_marked(&a, i)'
mutant unknown-mask matmask-unknown 'if (unknown) {' 'if (0) {'
mutant nofollow cli-link 'O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK' 'O_WRONLY | O_CREAT | O_NONBLOCK'
mutant size-check cli-size 'if (a->w != b->w || a->h != b->h) {' 'if (0) {'
mutant origin cli-origin 'if ((a->desc ^ b->desc) & 0x20) {' 'if (0) {'
mutant short-read cli-short 'fread(f->px, 1, n, fp) != n' '(fread(f->px, 1, n, fp), 0)'
mutant tga-type cli-type ' || hdr[2] != 2' ''
mutant no-pixels cli-zero 'if (f->w < 1 || f->h < 1) {' 'if (0) {'
mutant colour-map cli-cmap 'if (hdr[1] != 0) {' 'if (0) {'
mutant depth cli-depth 'if (hdr[16] != 24 && hdr[16] != 32) {' 'if (hdr[16] / 8 != 3 && hdr[16] / 8 != 4) {'
mutant file-size cli-bigsize '(unsigned long long)st.st_size < 18ull + hdr[0] + n' '0'
mutant id-skip cli-idlen 'fseek(fp, hdr[0], SEEK_CUR)' 'fseek(fp, 0, SEEK_CUR)'
mutant regular-file cli-nonreg '!S_ISREG(st.st_mode)' '0'
mutant truncate cli-shrink 'if (ftruncate(fd, 0) != 0) {' 'if (0) {'
mutant id-list matmask-ids 'if (!*s) return bits;' 'return bits;'
mutant list-digit cli-badlist "if (*s < '0' || *s > '6') return 0;" "if (*s < '0') return 0;"
mutant all-name cli-usage 'if (!strcmp(names[nm], "all")) {' 'if (0) {'
mutant name-check cli-usage '!iq_valid_name(argv[i], (size_t)(eq - argv[i])) || ' '(iq_valid_name(argv[i], (size_t)(eq - argv[i])) && 0) || '
mutant region-order cli-identical 'iq_print(names[k], &r[k + 1], a.w, a.h);' 'iq_print(names[k], &r[nm - k], a.w, a.h);'

[ "$fail" = 0 ] || exit 1
echo "$me: OK ($cases cases pass; $mutants mutants, each refused by its own case)" && _ok=1
