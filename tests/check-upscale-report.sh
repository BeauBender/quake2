#!/bin/sh
# Invariant (TASK167): the upscale_textures report generator
# (scripts/upscale-report.sh, scripts/upscale-report/report.py) works
# offline and keeps its report local. Against a fake engine (a script that
# writes a small PNG under the names a run writes, and for vt says the
# fallback line), with no game data and no network, it checks that:
#
# - a run of three backends writes one self-contained HTML report (the
#   images embedded, no script, no external URL) with every backend's
#   times, the fallback line and the matched crops;
# - an output inside a git work tree (a fresh repository, and this
#   checkout itself) is refused and nothing is made there, as is a path
#   with "..", a bad factor and a backend that does not exist;
# - a link planted in an existing output (the engine copy, a log) is
#   refused, not written through, and so is one there at the open itself
#   (O_NOFOLLOW: open_out and copy_out called with no check before them);
#   a --names entry with ".." or a leading separator is refused;
# - when the engine says vt's model is not on this machine (it fetches it
#   only from the client's menu), the generator stops with a line that
#   says so and writes no report;
# - the generator has no network or git code (it never uploads or
#   commits anything).

set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)

cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
# no inherited repository variable may point the scratch calls elsewhere
# shellcheck disable=SC2046 # the names have no blank
unset $(git rev-parse --local-env-vars 2>/dev/null)

tmp=$(mktemp -d "${TMPDIR:-/tmp}/upscale-report.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
tmp=$(cd "${tmp:?}" && pwd -P)
fail=0
bad() { echo "check-upscale-report: $*"; fail=1; }
gen="$root/scripts/upscale-report.sh"

if [ -n "$(cd "${tmp:?}" && git rev-parse --show-toplevel 2>/dev/null)" ]; then
	[ "${CHECK_UPSCALE_REPORT_REQUIRE:-0}" != 1 ] || { echo "check-upscale-report: CHECK_UPSCALE_REPORT_REQUIRE=1 and the temporary directory is inside a git work tree"; exit 1; }
	echo "check-upscale-report: skipped: the temporary directory is inside a git work tree"
	_ok=1
	exit 0
fi

# a 4 x 4 RGBA PNG the fake engine copies
python3 -I -c '
import struct, sys, zlib
def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
raw = b"".join(b"\0" + bytes(sum(([40 * x, 60 * y, 90, 255] for x in range(4)), [])) for y in range(4))
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)
' "${tmp:?}/tile.png" || { echo "check-upscale-report: cannot make the test PNG"; exit 1; }

mkdir -p "${tmp:?}/eng" "${tmp:?}/data/baseq2" || exit 1
cat > "${tmp:?}/eng/quake2" <<'EOF'
#!/bin/sh
game=; up=; f=; b=
while [ $# -gt 0 ]; do
	case $1 in
		+set) [ "$2" = game ] && game=$3; shift 3 ;;
		+upscale_textures) f=$2; b=$3; up=1
			# TASK331: the run's own quit word, and no +quit after it
			[ "${5:-}" = quit ] || { echo "fake engine: no quit word"; exit 3; }
			[ $# -eq 5 ] || { echo "fake engine: +quit after a run"; exit 3; }
			shift 5 ;;
		*) shift ;;
	esac
done
[ -n "$up" ] || exit 0
d=$(cd "$(dirname "$0")" && pwd -P)
by=" with $b"
if [ "$b" = vt ] && [ -n "${FAKE_VT_NO_MODEL:-}" ]; then
	echo "upscale_textures: vt: VideoToolbox's super-resolution model is not on this machine: fetch it from the menu (Textures and models, VideoToolbox ML); nothing written"
	exit 0
fi
if [ "$b" = vt ]; then
	echo "upscale_textures: vt is unsupported here (the self-test's fallback); using scale2x"
	by=
fi
for n in textures/e1u1/floor1_3 env/unit1_ft models/monsters/soldier/skin textures/e2u1/x; do
	mkdir -p "$d/$game/${n%/*}" && cp "$FAKE_TILE" "$d/$game/$n.png"
done
echo "upscale_textures: 4 written, 0 skipped, 0 refused, 0 failed, 400 bytes, ${f}x$by, in $d/$game"
EOF
chmod +x "${tmp:?}/eng/quake2"
export FAKE_TILE="${tmp:?}/tile.png"

# 1. a run of every backend
out="${tmp:?}/out"
if ! sh "$gen" run --out "$out" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" \
	--runs 3 --bound 60 > "${tmp:?}/run.log" 2>&1; then
	cat "${tmp:?}/run.log"
	bad "a run against the fake engine failed"
fi

rep="$out/upscale-report-2x.html"
if [ ! -f "$rep" ]; then
	bad "no report at $rep"
else
	for want in '<th>scale2x</th>' '<th>metalfx</th>' '<th>vt</th>' \
		'vt is unsupported here' 'data:image/png;base64,' '<td>start-up</td>' \
		'textures/e1u1/floor1_3.png' 'models/monsters/soldier/skin.png' 'Load average' \
		'no evidence for a timing criterion'; do
		grep -q -F "$want" "$rep" || bad "the report lacks: $want"
	done
	for no in 'http://' 'https://' '<script' '<link' 'src="'; do
		! grep -q -F "$no" "$rep" || bad "the report is not self-contained: $no"
	done
	[ "$(grep -o 'class="crop"' "$rep" | wc -l | tr -d ' ')" = 12 ] || bad "not 4 names by 3 backends of matched crops"
fi
grep -q 'scale2x: .* to .* s (median' "${tmp:?}/run.log" || bad "the run printed no time range"
grep -q 'no evidence for a timing criterion' "${tmp:?}/run.log" || bad "the run did not say what its times are for"
ls "$out" | grep -q '\.html$' || bad "no html in the output"

# 2. refusals: nothing is made
mkdir -p "${tmp:?}/repo" && git -C "${tmp:?}/repo" init -q && git -C "${tmp:?}/repo" config maintenance.auto false || exit 1
for o in "${tmp:?}/repo/sub/out" "$root/upscale-report-out" "${tmp:?}/a/../b"; do
	if sh "$gen" run --out "$o" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" \
		--runs 1 > "${tmp:?}/ref.log" 2>&1; then
		bad "an output was not refused: $o"
	fi
	grep -q -e 'inside a git work tree' -e "contain '..'" "${tmp:?}/ref.log" || bad "no refusal line for $o"
done
[ ! -e "${tmp:?}/repo/sub" ] || bad "something was made inside the work tree"
[ ! -e "$root/upscale-report-out" ] || bad "something was made inside this checkout"
sh "$gen" check-out "$root/x" > /dev/null 2>&1 && bad "check-out accepted this checkout"
sh "$gen" check-out "${tmp:?}/fine" > /dev/null 2>&1 || bad "check-out refused a path outside every work tree"
# the one output-path check (TASK289, scripts/lib/outpath.py check_out_path): a symbolic link on
# the way, into a work tree or out of every one, and a relative path, inside a work tree or not,
# are refused, by check-out and by run, and nothing is made
ln -s "${tmp:?}/repo" "${tmp:?}/link-in" && mkdir -p "${tmp:?}/plain" && ln -s "${tmp:?}/plain" "${tmp:?}/link-out" || exit 1
for o in "${tmp:?}/link-in/out" "${tmp:?}/link-out/out" "${tmp:?}/link-out"; do
	sh "$gen" check-out "$o" > /dev/null 2>&1 && bad "check-out accepted a path through a symbolic link: $o"
	if sh "$gen" run --out "$o" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" --runs 1 > "${tmp:?}/ref.log" 2>&1; then
		bad "run accepted a path through a symbolic link: $o"
	fi
done
[ ! -e "${tmp:?}/repo/out" ] && [ ! -e "${tmp:?}/plain/out" ] || bad "something was made through a symbolic link"
for rel in "${tmp:?}/repo:sub/out" "${tmp:?}:rel-out"; do
	d=${rel%%:*} o=${rel#*:}
	(cd "${d:?}" && sh "$gen" check-out "$o") > /dev/null 2>&1 && bad "check-out accepted the relative path $o in $d"
	if (cd "${d:?}" && sh "$gen" run --out "$o" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" --runs 1) > "${tmp:?}/ref.log" 2>&1; then
		bad "run accepted the relative path $o in $d"
	fi
	grep -q 'must be absolute' "${tmp:?}/ref.log" || bad "no refusal line for the relative path $o in $d"
	[ ! -e "${d:?}/$o" ] || bad "something was made at the relative path $o in $d"
done

for args in "--factor 3" "--backends scale2x,bogus" "--runs 0"; do
	# shellcheck disable=SC2086
	if sh "$gen" run --out "${tmp:?}/o2" --basedir "${tmp:?}/data" \
		--engine-dir "${tmp:?}/eng" $args > /dev/null 2>&1; then
		bad "not refused: $args"
	fi
done

# 3. a link planted in an existing output is refused, never written through
printf 'victim\n' > "${tmp:?}/victim"
mkdir -p "${tmp:?}/o3/engine" "${tmp:?}/o4/logs" || exit 1
ln -s "${tmp:?}/victim" "${tmp:?}/o3/engine/quake2"
ln -s "${tmp:?}/victim" "${tmp:?}/o4/logs/scale2x-1.log"
for o in o3 o4; do
	if sh "$gen" run --out "${tmp:?}/$o" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" \
		--runs 1 --backends scale2x --bound 60 > "${tmp:?}/link.log" 2>&1; then
		bad "a link in the output was written through ($o)"
	fi
	grep -q 'through a link' "${tmp:?}/link.log" || bad "no refusal line for the link in $o"
done
[ "$(cat "${tmp:?}/victim")" = victim ] || bad "the link's target was written"

# 3b. the open itself refuses a link (O_NOFOLLOW): the generator's
# open_out and copy_out, called with no check before them, as for a link
# made between a check and the open
ln -s "${tmp:?}/victim" "${tmp:?}/late.log"
ln -s "${tmp:?}/victim" "${tmp:?}/late.bin"
printf 'source\n' > "${tmp:?}/late.src"
for how in open copy; do
	if python3 -I -c '
import sys
sys.path.insert(0, sys.argv[1])
import report
if sys.argv[2] == "open":
    with report.open_out(sys.argv[3]) as f:
        f.write("written\n")
else:
    report.copy_out(sys.argv[4], sys.argv[3])
' "$root/scripts/upscale-report" "$how" "${tmp:?}/late.$([ "$how" = open ] && echo log || echo bin)" \
		"${tmp:?}/late.src" > "${tmp:?}/late.out" 2>&1; then
		bad "${how}_out wrote through a link"
	fi
	grep -q 'through a link' "${tmp:?}/late.out" || bad "no refusal line from ${how}_out"
done
[ "$(cat "${tmp:?}/victim")" = victim ] || bad "a link's target was written at the open"

for n in "../../victim.png" "/etc/x.png" "textures/../../x.png"; do
	if sh "$gen" run --out "${tmp:?}/o5" --basedir "${tmp:?}/data" --engine-dir "${tmp:?}/eng" \
		--runs 1 --backends scale2x --names "$n" --bound 60 > "${tmp:?}/names.log" 2>&1; then
		bad "a --names entry was not refused: $n"
	fi
	grep -q 'refusing a name' "${tmp:?}/names.log" || bad "no refusal line for the name $n"
done

# 4. vt's model not on this machine: a clear line, no report
if FAKE_VT_NO_MODEL=1 sh "$gen" run --out "${tmp:?}/o6" --basedir "${tmp:?}/data" \
	--engine-dir "${tmp:?}/eng" --runs 1 --backends scale2x,vt --bound 60 > "${tmp:?}/vt.log" 2>&1; then
	bad "a vt run without the model was not refused"
fi
grep -q "vt: VideoToolbox's model is not on this machine" "${tmp:?}/vt.log" || bad "no line that vt's model is missing"
! ls "${tmp:?}/o6" 2>/dev/null | grep -q '\.html$' || bad "a report was written without vt's model"

# 5. no network or git code in the generator
if grep -n -E 'urllib|http\.client|socket|requests|"git"|curl|scp|(^|[^a-z])gh ' \
	"$root/scripts/upscale-report/report.py" "$gen"; then
	bad "the generator has network or git code"
fi

if [ "$fail" != 0 ]; then
	exit 1
fi

echo "check-upscale-report: OK (a fake run of 3 backends, the refusals, links and names refused, vt without its model, no network or git code)" && _ok=1
