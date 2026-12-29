#!/bin/sh
# Invariant: the quake2 adapter of the bench harness
# (scripts/bench/adapters/quake2.sh) and every case it serves
# (scripts/bench/cases/*.case with adapter=quake2) parse and validate, and
# a case whose requires the host lacks is refused with its reason.
#
# Hermetic: no engine, no game data, no GPU, no real build. A temporary
# directory holds the lock state, the store, a stand-in game data
# directory, stand-ins for ioreg, pgrep, system_profiler, make, id and
# sysctl's kern.hv_vmm_present on PATH, a capability file in place of the
# system probe (BENCH_Q2_CAPS), a stand-in engine (a shell script) and a
# scratch git repository to build from. It covers:
#   - every quake2 case loads (bench.sh case), its settings and requires
#     validate, its targets build its renderer, its scenario exists, a
#     ray-traced or MetalFX case requires the capability, and a case that
#     runs the temporal scaler is refused on a device with the spatial one
#     only;
#   - a full-screen case has game_mode=1, or one line "# no game_mode=1: <why>"
#     in its file, and not both (TASK373);
#   - with display sync off a case runs at the engine's own pace or ends with
#     its demo, and there one judged by presented_rate runs at that pace; a
#     run whose demo was not there, broke off or ended before the TERM is
#     refused (FIX107);
#   - a key on the first line of a long text (FIX441): read with nothing on
#     the standard error, also where a write to a left pipe is reported;
#   - the settings refusals: an unknown word, a bad value, a word given
#     twice, a missing required word, a cvar the adapter sets itself or one
#     that picks a directory, a value with "..", a wall too short;
#   - the preflight: with every capability it prints its pre.* lines; it
#     refuses a missing capability (physical-gpu, raytracing, metalfx,
#     metalfx-temporal, display-hz>=N, an unknown one) with its reason, a
#     VM or a failing sysctl whatever the capability file says, a
#     display-hz requirement from a file, a locked screen, another quake2
#     running, an ioreg or pgrep that fails, the validation layer and
#     missing game data; through bench.sh baseline put the refusal exits 3
#     before any build;
#   - the run against the stand-in engine: the argument list in its order
#     (the scenario's set lines, then the adapter's, then the case's
#     cvars, then the seed's trace in the run's scratch directory, then the
#     demo), TERM after seconds=, the saved configuration removed before
#     the run, the scratch directory removed after it, a wrong renderer, a
#     missing engine support line (ray tracing, the temporal scaler), a
#     failing pgrep and a failing exit refused; an engine that names no
#     renderer refused as 'none' by its first run; a TERM that comes before
#     the stand-in's lines changes no verdict (FIX348), and a stand-in
#     without that property fails;
#   - the build against the stand-in make: the export and its marker in the
#     build cache, tree.tar removed, a cached export reused, a partial one
#     made again, make's arguments (-C, -j, the case's flags, the targets)
#     with the caller's build variables cleared, release/ copied over the
#     old one, the commit's own scenario; refused, before make: a target
#     starting with "-", a cache inside a repository, one writable by its
#     group or others, one another user owns;
#   - the metrics of a synthetic log against hand-computed values, and the
#     engine's own format strings in src/ still being the ones parsed;
#   - the frame GPU time and the window's other lines (TASK243): the
#     frame is the sum of the gpu_ms lines to the one that ends "frame",
#     the frames past skip= and before the timedemo line only (gpu_ms lines
#     after it are not counted), with p90 and p95; the temporal, model and
#     water passes' times and the render stage flags; env.MTL_GPU_TIME=1
#     reaches the engine and a caller's own is refused; demo= comes from
#     BENCH_Q2_DEMOS with its hash a pre. line, and a missing demo is
#     refused; mutants: the timedemo cut, skip and p95;
#   - one reader (TASK267): the adapter and the MetalFX report (its
#     gpu_frames, python3) give the same frames for one log of split frames
#     and joined lines; a gpu_ms line that cannot be read is said by the
#     adapter, whose numbers stay, and refused by the report; a joined mode
#     line is read alike by the log's check and the metrics; a mutant for each;
#   - the inputs paths name the case's pin scenario;
#   - the shader library's target (FIX363): each run records the version in
#     the header of the library beside the engine that ran, and bench.sh
#     compare says each pre. line in which the two sides differ; a mutant
#     for each rule; a run of these tests whose TERM came before the
#     stand-in's trap is tried again, up to 5 tries (FIX371);
#   - the judge of what was drawn (FIX372): a run whose log holds a line of
#     the table of scripts/pins.sh is refused with it, with a scenario and
#     without; a line the case names in fallback= passes, and no other; the
#     scenario is the measured commit's; a judge that is missing, fails or
#     says nothing refuses; a pre-warm piece is not judged; a mutant for each,
#     and the lines the cases name are the engine's;
#   - a run that was not what its case asked for (TASK354): with game_mode=1
#     a run whose pre.game_mode is not on is refused, and says so; a timedemo
#     line the engine printed at the TERM, for a demo that did not end, is
#     not the demo's, nor is one of fewer frames than the case's frames=; a
#     full screen case whose drawable is smaller than its
#     size fell back to a window; metric=fps, presented_rate or td_seconds
#     with env.MTL_GPU_TIME=1 is refused in the preflight; a mutant for each
#     of these rules;
#   - scripts/bench/presets.sh (TASK354), on the real bench.sh with an adapter
#     of its own: refused without --take-screen and for a case that is not
#     there, before anything runs; one hold of the lock; a case with a
#     baseline left out; the first refused case ends it, named, with
#     bench.sh's status; the table; a mutant for each but the status;
#   - mutants: the preflight with its requires check dropped must fail the
#     refusal test; adapter_build returning at once, the build cache's
#     privacy check dropped and make run without the environment cleared
#     must each fail the build test.
#
# Usage: tests/check-bench-quake2.sh
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-bench-quake2
ROOT=$(pwd -P)
REAL=$ROOT/scripts/bench

for _v in $(env | sed -n 's/^\(BENCH_[A-Za-z0-9_]*\)=.*/\1/p; s/^\(PINS_[A-Za-z0-9_]*\)=.*/\1/p; s/^\(FAKE_[A-Za-z0-9_]*\)=.*/\1/p'); do
	unset "$_v"
done
unset MTL_DEBUG_LAYER XDG_CACHE_HOME
# the scratch repository and the builds from it see none of the caller's git
# (a hook's GIT_DIR or GIT_INDEX_FILE would send them to the caller's repository)
for v in $(git rev-parse --local-env-vars 2> /dev/null || :); do
	unset "$v"
done

T=$(mktemp -d "${TMPDIR:-/tmp}/check-bench-quake2.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
# the working directory's top-level files before the run (FIX385); the end of
# the check compares. The assertion catches what a stray mutant write looks
# like: a new regular file at the top level whose name has a `$` in it or is
# one of this script's own temp variables (`_xx`), as `> $_qg_f` makes. It does
# not catch a write under a subdirectory, a changed existing file, or a file
# with a plain name: builds and other checks run beside this one and write
# there (`build/`, `release/`, objects), and that is not a fault of this check.
# The check's own temp directory is a directory, so the listing never has it,
# even when TMPDIR points inside the checkout.
find . -maxdepth 1 -type f | sort > "${T:?}/cwd.before"
fails=0
bad() {
	printf '%s: FAIL: %s\n' "$me" "$*" >&2
	fails=$((fails + 1))
}

# Stand-ins on PATH: an unlocked screen, no other quake2, a fast
# system_profiler, and a make that refuses, so nothing here ever builds. A
# test switches them with STUB_LOCKED and STUB_PIDS.
mkdir -p "${T:?}/bin" "${T:?}/data/baseq2"
{
	printf '#!/bin/sh\n'
	printf 'if [ -n "${STUB_IOREG_FAIL:-}" ]; then echo "ioreg: cannot read the registry" >&2; exit 1; fi\n'
	printf '[ -z "${STUB_IOREG_EMPTY:-}" ] || exit 0\n'
	printf 'echo "+-o Root  <class IORegistryEntry>"\n'
	# the real one goes on for 80 KB after its root node
	printf 'awk '"'"'BEGIN { for (i = 0; i < 2000; i++) print "    \\"Filler\\" = 0123456789012345678901234567890123456789" }'"'"'\n'
	printf 'if [ -n "${STUB_LOCKED:-}" ]; then echo "  \\"CGSSessionScreenIsLocked\\" = Yes"; fi\n'
} > "${T:?}/bin/ioreg"
{
	printf '#!/bin/sh\n'
	printf 'if [ -n "${STUB_PGREP_FAIL:-}" ]; then echo "pgrep: cannot read the process table" >&2; exit "$STUB_PGREP_FAIL"; fi\n'
	printf 'if [ -n "${STUB_PIDS:-}" ]; then printf "%%s\\n" $STUB_PIDS; exit 0; fi\nexit 1\n'
} > "${T:?}/bin/pgrep"
printf '#!/bin/sh\necho "      Chipset Model: Zzq GPU"\n' > "${T:?}/bin/system_profiler"
# sysctl: kern.hv_vmm_present is STUB_VMM (0, 1, or "fail" for a sysctl
# that fails); every other name goes to the real sysctl.
real_sysctl=$(command -v sysctl 2> /dev/null || echo /usr/sbin/sysctl)
{
	printf '#!/bin/sh\n'
	printf 'if [ "$*" = "-n kern.hv_vmm_present" ]; then\n'
	printf '\t[ "${STUB_VMM:-0}" != fail ] || { echo "sysctl: unknown oid" >&2; exit 1; }\n'
	printf '\techo "${STUB_VMM:-0}"\n\texit 0\nfi\n'
	printf 'exec "%s" "$@"\n' "$real_sysctl"
} > "${T:?}/bin/sysctl"
chmod +x "${T:?}/bin/sysctl"
# make refuses unless MAKE_LOG is set; then it logs its arguments (one a
# line) and its environment (MAKE_LOG.env), and "builds" release/quake2 in
# the -C directory, which must hold a Makefile.
{
	printf '#!/bin/sh\n'
	printf 'if [ -z "${MAKE_LOG:-}" ]; then echo "make is not run by this check" >&2; exit 99; fi\n'
	printf 'printf "%%s\\n" "$@" >> "$MAKE_LOG"\nenv > "$MAKE_LOG.env"\nd=\na=" $* "\n'
	printf 'while [ $# -gt 0 ]; do [ "$1" != -C ] || d=$2; shift; done\n'
	printf '[ -f "$d/Makefile" ] || { echo "make: no Makefile in -C" >&2; exit 2; }\n'
	printf 'mkdir -p "$d/release" && echo built > "$d/release/quake2"\n'
	printf 'case "$a" in *" macos-app "*) b="$d/build/release/${OLD_BUNDLE:-Portmanbeau Quake II}.app/Contents/MacOS"; mkdir -p "$b" && echo "bundled${OLD_BUNDLE:-}" > "$b/quake2" ;; esac\n'
} > "${T:?}/bin/make"
# id -u is STUB_UID when it is set
real_id=$(command -v id 2> /dev/null || echo /usr/bin/id)
printf '#!/bin/sh\nif [ "$*" = -u ] && [ -n "${STUB_UID:-}" ]; then echo "$STUB_UID"; exit 0; fi\nexec "%s" "$@"\n' "$real_id" > "${T:?}/bin/id"
chmod +x "${T:?}/bin/ioreg" "${T:?}/bin/pgrep" "${T:?}/bin/system_profiler" "${T:?}/bin/make" "${T:?}/bin/id"
PATH=${T:?}/bin:$PATH
export PATH
# the bounded path's process supervisor (TASK221): the mutants' copy of
# scripts/bench alone finds scripts/lib here
BENCH_SV_LIB=$(cd "$REAL/../lib" && pwd -P)
export BENCH_SV_LIB
printf 'physical-gpu=yes\nraytracing=yes\nmetalfx=yes\nmetalfx-temporal=yes\ndisplay-hz=60\n' > "${T:?}/caps-all"
printf 'physical-gpu=yes\nraytracing=no\nmetalfx=yes\nmetalfx-temporal=yes\ndisplay-hz=60\n' > "${T:?}/caps-nort"
printf 'physical-gpu=yes\nraytracing=yes\nmetalfx=yes\nmetalfx-temporal=no\ndisplay-hz=60\n' > "${T:?}/caps-spatial"
printf 'physical-gpu=no\nraytracing=unknown\ndisplay-hz=unknown\n' > "${T:?}/caps-vm"
printf 'physical-gpu=yes\nraytracing=yes\nmetalfx=yes\ndisplay-hz=120\n' > "${T:?}/caps-120"
# capability lines as the system probe prints them (q2_caps), for the
# display-hz checks, which a capabilities file cannot pass
printf 'physical-gpu=yes\ndisplay-hz=60\ncaps=probe\n' > "${T:?}/lines-60"
printf 'physical-gpu=yes\ndisplay-hz=unknown\ncaps=probe\n' > "${T:?}/lines-unknown"
BENCH_Q2_BASEDIR=${T:?}/data
BENCH_Q2_BUILDS=${T:?}/builds
export BENCH_Q2_BASEDIR BENCH_Q2_BUILDS

# q2h <case> <function> [args...]: runs the function in a subshell with the
# bench core and the quake2 adapter sourced (from Q2H_ROOT, else the real
# scripts/bench) and the case loaded.
q2h() {
	_hc=$1
	shift
	(
		BENCH_ROOT=${Q2H_ROOT:-$REAL}
		. "$BENCH_ROOT/core/common.sh"
		. "$BENCH_ROOT/core/case.sh"
		. "$BENCH_ROOT/core/inputs.sh"
		. "$BENCH_ROOT/core/stats.sh"
		. "$BENCH_ROOT/core/snap.sh"
		. "$BENCH_ROOT/core/measure.sh"
		. "$BENCH_ROOT/adapters/quake2.sh"
		bench_case_load "$_hc"
		_hst=0
		"$@" || _hst=$?
		rm -rf "${BENCH_TMP:?}"
		exit "$_hst"
	)
}

# mkcase <name> <settings> [requires] [wall] [metric]: a case file under T.
mkcase() {
	{
		printf 'adapter=quake2\ntargets=client game ref_metal\nruns=1\nmetric=%s\nabs_tol=1\nrel_tol=0\n' "${5:-fps}"
		printf 'settings=%s\n' "$2"
		[ -z "${3:-}" ] || printf 'requires=%s\n' "$3"
		printf 'wall=%s\n' "${4:-40}"
	} > "${T:?}/$1.case"
}

# ---- a key read from a long text (FIX441) ------------------------------------

# kv_test <bench root>: bench_kv, q2_word, q2_quiet, null_setting and bench_therm
# give their answers, a 0 and nothing on the standard error when the line they
# look for is one of the first two of a text longer than a pipe holds (64 KB;
# FIX441, the last two FIX469). In both shells below a write to a pipe
# whose reader has left fails and is reported, rather than ending the writer: one
# ignores SIGPIPE, the other has an EXIT trap, as bench.sh has (bash 3.2 then
# catches SIGPIPE itself).
{
	printf 'settings=pid=1st'
	awk 'BEGIN { for (i = 0; i < 6000; i++) printf " fill=0123456789012345678901234567890123456789"; print " pid=2nd" }'
} > "${T:?}/long.case"
cat > "${T:?}/kv.body" << 'EOF'
. "$1/core/common.sh"
. "$1/core/case.sh"
. "$1/adapters/quake2.sh"
BENCH_CASE_FILE=$2
t=$(bench_case_get settings | tr ' ' '\n')
v=$(bench_kv "$t" pid) && echo "kv $v"
v=$(bench_kv "$t" none) && echo "none $v"
v=$(q2_word pid) && echo "word $v"
v=$(q2_quiet) && echo "quiet" $v
. "$1/adapters/null.sh"
. "$1/core/snap.sh"
v=$(null_setting pid) && echo "null $v"
t="Note: No thermal warning level has been recorded
Performance Warning Level = 2
$t"
v=$(bench_therm thermal "$t") && echo "thermal $v"
v=$(bench_therm performance "$t") && echo "perf $v"
EOF
printf '%s\n' 'kv 1st' 'none ' 'word 1st' 'quiet pre.screen=unlocked pre.engines=0' 'null 1st' 'thermal none' 'perf 2' > "${T:?}/kv.want"
kv_test() {
	for _kt in "trap '' PIPE" 'trap : EXIT'; do
		{ printf '%s\n' "$_kt"; cat "${T:?}/kv.body"; } > "${T:?}/kv.sh"
		sh "${T:?}/kv.sh" "$1" "${T:?}/long.case" > "${T:?}/kv.out" 2> "${T:?}/kv.err" || { echo "$_kt: exited $?"; return 1; }
		cmp -s "${T:?}/kv.want" "${T:?}/kv.out" || { echo "$_kt: wrong values: $(cat "${T:?}/kv.out")"; return 1; }
		[ ! -s "${T:?}/kv.err" ] || { echo "$_kt: wrote on the standard error: $(cat "${T:?}/kv.err")"; return 1; }
	done
}
kv_test "$REAL" > "${T:?}/kv.why" || bad "a key read from a long text: $(cat "${T:?}/kv.why")"
# a mutant for each of the six: the awk leaves at the match again, and the match by a grep -q
cp -R "$REAL" "${T:?}/kvm"
for mu in 'core/common.sh@s/n = 1 }/exit }/' 'adapters/quake2.sh@s/n = 1 }/exit }/' \
	'adapters/null.sh@s/n = 1 }/exit }/' 'core/snap.sh@s/print "none"; n = 1 }/print "none"; exit }/' 'core/snap.sh@s/print $i; n = 1; break/print $i; exit/' \
	'adapters/quake2.sh@s/^	case $1 in \*"$2"\*) return 0 ;; esac$/	printf "%s\\n" "$1" | grep -qF -e "$2" \&\& return 0/'; do
	_mf=${mu%%@*}
	sed "${mu#*@}" "$REAL/$_mf" > "${T:?}/kvm/$_mf"
	if cmp -s "$REAL/$_mf" "${T:?}/kvm/$_mf"; then
		bad "the long text mutant ($mu) did not apply"
	elif kv_test "${T:?}/kvm" > "${T:?}/kv.why" || ! grep -q 'wrote on the standard error' "${T:?}/kv.why"; then
		bad "the long text mutant ($mu) was not caught: $(cat "${T:?}/kv.why")"
	fi
	cp "$REAL/$_mf" "${T:?}/kvm/$_mf"
done

# ---- every quake2 case -----------------------------------------------------

# game_mode_said <case file>: a full-screen case needs Game Mode (game_mode=1)
# or has one line "# no game_mode=1: <why>", not both; a windowed one, which
# macOS never gives Game Mode, does not need it. A comment is not in the case
# hash (core/case.sh), so the line leaves the stored baselines valid.
game_mode_said() {
	_gs_f=$(q2h "$1" q2_word fullscreen) && _gs_g=$(q2h "$1" q2_word game_mode) || return 1
	case ${_gs_f:-0}.${_gs_g:-0}.$(grep -c '^# no game_mode=1: [^ ]' "$1") in
	1.1.0 | 1.0.1 | 0.0.*) return 0 ;;
	esac
	return 1
}
gs_test() { # <name> <0 or 1: said> <settings> [line]
	mkcase "$1" "renderer=metal size=640x480 vsync=0 seconds=5 $3"
	printf '%s\n' "${4:-}" >> "${T:?}/$1.case"
	_gs_rc=0
	game_mode_said "${T:?}/$1.case" || _gs_rc=$?
	[ "$_gs_rc" -eq "$2" ] || bad "$1: game_mode_said gave $_gs_rc, not $2"
}
gs_test gs-needs 0 'fullscreen=1 bundle=1 game_mode=1'
gs_test gs-says 0 'fullscreen=1' '# no game_mode=1: a reason'
gs_test gs-window 0 'fullscreen=0'
gs_test gs-neither 1 'fullscreen=1 bundle=1'
gs_test gs-off 1 'fullscreen=1 bundle=1 game_mode=0'
gs_test gs-empty 1 'fullscreen=1' '# no game_mode=1: '
gs_test gs-both 1 'fullscreen=1 bundle=1 game_mode=1' '# no game_mode=1: a reason'
gs_test gs-window-needs 1 'bundle=1 game_mode=1'

# pace_holds <settings> <metric>: with display sync off nothing paces a
# timedemo: the engine draws as fast as it can, and after the demo's end it
# goes on with the console until the TERM (FIX107). So a case with vsync=0
# runs at the engine's own pace (pace=own) or ends with its demo
# (cvar.nextdemo=quit), and one with vsync=0 whose metric is presented_rate,
# which is counted over seconds, has pace=own.
pace_holds() {
	case " $1 " in
	*' vsync=1 '* | *' pace=own '*) return 0 ;;
	*' cvar.nextdemo=quit '*) [ "$2" != presented_rate ] ;;
	*) return 1 ;;
	esac
}
ph_test() { # <0 or 1: holds> <settings> <metric>
	_ph_rc=0
	pace_holds "renderer=metal size=640x480 $2 seconds=5" "$3" || _ph_rc=$?
	[ "$_ph_rc" -eq "$1" ] || bad "pace_holds gave $_ph_rc, not $1, for '$2' and metric=$3"
}
ph_test 0 'vsync=0 pace=own maxfps=999' presented_rate
ph_test 0 'vsync=0 pace=timedemo cvar.nextdemo=quit' fps
ph_test 0 'vsync=1 pace=timedemo' fps
ph_test 1 'vsync=0 pace=timedemo' fps
ph_test 1 'vsync=0' fps
ph_test 1 'vsync=0 pace=timedemo cvar.nextdemo=quit' presented_rate

n=0
temporal=0
for f in "$REAL"/cases/*.case; do
	grep -q '^adapter=quake2$' "$f" || continue
	c=$(basename "$f" .case)
	n=$((n + 1))
	sh "$REAL/bench.sh" case "$c" > /dev/null 2> "${T:?}/case.err" || bad "$c does not load: $(cat "${T:?}/case.err")"
	q2h "$f" q2_check_settings 2> "${T:?}/set.err" || bad "$c: its settings are refused: $(cat "${T:?}/set.err")"
	q2h "$f" q2_check_requires "${T:?}/caps-all" > /dev/null 2> "${T:?}/req.err" ||
		bad "$c: its requires are refused on a host with every capability: $(cat "${T:?}/req.err")"
	game_mode_said "$f" || bad "$c: a full-screen case has game_mode=1 in its settings, or one line '# no game_mode=1: <why>' in its file, and not both"
	s=$(sed -n 's/^settings=//p' "$f")
	pace_holds "$s" "$(sed -n 's/^metric=//p' "$f")" ||
		bad "$c: with vsync=0 a timedemo draws on, uncapped, after its demo: pace=own, or cvar.nextdemo=quit where the metric is not presented_rate (FIX107)"
	tg=$(sed -n 's/^targets=//p' "$f")
	fl=$(sed -n 's/^build_flags=//p' "$f")
	rq=$(sed -n 's/^requires=//p' "$f")
	case " $tg " in *" client "*) ;; *) bad "$c: the targets do not build the client" ;; esac
	case " $tg " in *" game "*) ;; *) bad "$c: the targets do not build the game" ;; esac
	case " $s " in
	*" renderer=metal "*) case " $tg " in *" ref_metal "*) ;; *) bad "$c: renderer=metal without the ref_metal target" ;; esac ;;
	esac
	case " $s " in *" cvar.r_rt_stats="*) case " $rq " in *" raytracing "*) ;; *) bad "$c: r_rt_stats without requires raytracing" ;; esac ;; esac
	case " $s " in *" cvar.r_metalfx="*) case " $rq " in *" metalfx "*) ;; *) bad "$c: r_metalfx without requires metalfx" ;; esac ;; esac
	# the temporal scaler needs its own support: refused on a device with
	# the spatial scaler only, which a spatial case still runs on
	case " $s " in
	*" cvar.r_metalfx=2 "*)
		temporal=$((temporal + 1))
		if q2h "$f" q2_check_requires "${T:?}/caps-spatial" > "${T:?}/req.out" 2> "${T:?}/req.err"; then
			bad "$c: runs r_metalfx 2 and is accepted on a device without the temporal scaler"
		elif ! grep -q 'requires metalfx-temporal, and this host has no' "${T:?}/req.err"; then
			bad "$c: refused without naming metalfx-temporal: $(cat "${T:?}/req.err")"
		fi
		grep -qx pre.metalfx-temporal=no "${T:?}/req.out" || bad "$c: no pre.metalfx-temporal=no line"
		;;
	*" cvar.r_metalfx=1 "*)
		q2h "$f" q2_check_requires "${T:?}/caps-spatial" > /dev/null 2> "${T:?}/req.err" ||
			bad "$c: a spatial case is refused on a device without the temporal scaler: $(cat "${T:?}/req.err")"
		;;
	esac
	sc=$(printf '%s\n' "$s" | tr ' ' '\n' | sed -n 's/^scenario=//p')
	[ -z "$sc" ] || [ -f "$ROOT/scripts/pins/scenarios/$sc.cfg" ] || bad "$c: no pin scenario $sc"
done
[ "$n" -ge 32 ] || bad "only $n quake2 cases (the four families have 32)"
[ "$temporal" -ge 6 ] || bad "only $temporal cases run the temporal scaler (the MetalFX family has 6)"

# ---- the settings refusals --------------------------------------------------

ok_set='renderer=metal size=640x480 vsync=0 seconds=5'
refuse_set() { # <label> <settings> <reason part> [wall]
	mkcase refuse "$2" '' "${4:-40}"
	if q2h "${T:?}/refuse.case" q2_check_settings 2> "${T:?}/refuse.err"; then
		bad "settings $1: accepted"
	elif ! grep -q -- "$3" "${T:?}/refuse.err"; then
		bad "settings $1: refused without saying '$3': $(cat "${T:?}/refuse.err")"
	fi
}
mkcase good "$ok_set scenario=world seed=1 skip=100 pace=own maxfps=999 hidpi=1 fullscreen=1 demo=demo2.dm2 cvar.r_metalfx=1 cvar.r_metalfx_scale=0.5"
q2h "${T:?}/good.case" q2_check_settings 2> "${T:?}/good.err" || bad "every setting word refused: $(cat "${T:?}/good.err")"
refuse_set unknown "$ok_set colour=red" 'unknown setting colour'
refuse_set renderer 'renderer=mylib size=640x480 vsync=0 seconds=5' 'renderer has a value'
refuse_set size "renderer=metal size=640 vsync=0 seconds=5" 'size has a value'
refuse_set twice "$ok_set vsync=1" 'vsync is given twice'
refuse_set missing 'renderer=metal size=640x480 seconds=5' 'have no vsync'
refuse_set reserved "$ok_set cvar.vid_renderer=mylib" 'cvar.vid_renderer has a value'
refuse_set directory "$ok_set cvar.basedir=x" 'cvar.basedir has a value'
refuse_set dotdot "$ok_set cvar.r_x=a..b" 'cvar.r_x has a value'
refuse_set seed "$ok_set seed=01" 'seed has a value'
refuse_set demo "$ok_set demo=../x.dm2" 'demo has a value'
refuse_set word "$ok_set novalue" 'is name=value'
for d in 0 -1 6x 1.5; do refuse_set "frames=$d" "$ok_set frames=$d" 'frames has a value'; done
refuse_set frames-own "$ok_set frames=688 pace=own" 'frames= needs pace=timedemo'
refuse_set game_mode-bundle "$ok_set fullscreen=1 game_mode=1" 'game_mode=1 needs bundle=1'
refuse_set wall "$ok_set" 'leaves less than 20 s' 24
mkcase gpu "$ok_set env.MTL_GPU_TIME=1" '' 40 gpu_frame_ms
q2h "${T:?}/gpu.case" q2_check_settings 2> "${T:?}/good.err" || bad "env.MTL_GPU_TIME=1 refused: $(cat "${T:?}/good.err")"
refuse_set env-value "$ok_set env.MTL_GPU_TIME=0" 'env.MTL_GPU_TIME has a value'
refuse_set env-other "$ok_set env.MTL_DEBUG_LAYER=1" 'unknown setting env.MTL_DEBUG_LAYER'
refuse_set env-twice "$ok_set env.MTL_GPU_TIME=1 env.MTL_GPU_TIME=1" 'env.MTL_GPU_TIME is given twice'

# ---- the preflight -----------------------------------------------------------

mkcase all "$ok_set cvar.r_metalfx=2" 'physical-gpu raytracing metalfx'
if BENCH_Q2_CAPS=${T:?}/caps-all q2h "${T:?}/all.case" adapter_preflight > "${T:?}/pre.out" 2> "${T:?}/pre.err"; then
	for l in pre.caps=file pre.physical-gpu=yes pre.raytracing=yes pre.metalfx=yes pre.metalfx-temporal=yes \
		pre.metal_debug_layer=off pre.basedir=ok pre.screen=unlocked pre.engines=0 pre.renderer=metal; do
		grep -qx "$l" "${T:?}/pre.out" || bad "the preflight did not print $l"
	done
	awk '!/^pre\.[A-Za-z0-9_][A-Za-z0-9._-]*=/ { exit 1 }' "${T:?}/pre.out" || bad "the preflight printed a line that is not pre.<name>=<value>"
else
	bad "the preflight refused a host with every capability: $(cat "${T:?}/pre.err")"
fi
# with_env <NAME=value...> -- <command...>: the command in a subshell with
# those variables exported.
with_env() {
	(
		while [ "$1" != -- ]; do
			export "$1"
			shift
		done
		shift
		"$@"
	)
}
refuse_pre() { # <label> <caps file> <requires> <reason part> [NAME=value...]
	_rl=$1 _rc=$2 _rr=$3 _rw=$4
	shift 4
	mkcase rp "$ok_set" "$_rr"
	if with_env BENCH_Q2_CAPS="$_rc" "$@" -- q2h "${T:?}/rp.case" adapter_preflight > /dev/null 2> "${T:?}/rp.err"; then
		bad "preflight $_rl: accepted"
	elif ! grep -q -- "$_rw" "${T:?}/rp.err"; then
		bad "preflight $_rl: refused without saying '$_rw': $(cat "${T:?}/rp.err")"
	fi
}
refuse_pre raytracing "${T:?}/caps-nort" 'raytracing' 'requires raytracing, and this host has no'
refuse_pre vm "${T:?}/caps-vm" 'physical-gpu' 'requires physical-gpu, and this host has no'
refuse_pre metalfx "${T:?}/caps-vm" 'metalfx' 'requires metalfx, and this host has unknown'
# r_metalfx 2 needs the temporal scaler; r_metalfx 1 runs without it
mkcase fx "$ok_set cvar.r_metalfx=2" metalfx
if with_env BENCH_Q2_CAPS="${T:?}/caps-spatial" -- q2h "${T:?}/fx.case" adapter_preflight > /dev/null 2> "${T:?}/fx.err"; then
	bad "preflight temporal: a case running r_metalfx 2 is accepted on a device without the temporal scaler"
elif ! grep -q 'requires metalfx-temporal, and this host has no' "${T:?}/fx.err"; then
	bad "preflight temporal: refused without naming metalfx-temporal: $(cat "${T:?}/fx.err")"
fi
mkcase fx1 "$ok_set cvar.r_metalfx=1" metalfx
with_env BENCH_Q2_CAPS="${T:?}/caps-spatial" -- q2h "${T:?}/fx1.case" adapter_preflight > "${T:?}/fx1.out" 2> "${T:?}/fx.err" ||
	bad "preflight spatial: refused on a device without the temporal scaler: $(cat "${T:?}/fx.err")"
grep -q '^pre.metalfx-temporal=' "${T:?}/fx1.out" && bad "preflight spatial: printed a temporal line"
# A capabilities file cannot make a VM pass (kern.hv_vmm_present is read
# whatever it says), nor vouch for the display's refresh rate.
refuse_pre vm-file "${T:?}/caps-all" 'physical-gpu' 'requires physical-gpu, and this host has no' STUB_VMM=1
refuse_pre vmm-fails "${T:?}/caps-all" 'physical-gpu' 'requires physical-gpu, and this host has unknown' STUB_VMM=fail
refuse_pre hz-file "${T:?}/caps-120" 'display-hz>=120' 'which a capabilities file cannot vouch for'
refuse_pre hz-file-60 "${T:?}/caps-all" 'display-hz>=60' 'which a capabilities file cannot vouch for'
# display-hz against the probe's lines
mkcase hz "$ok_set" 'display-hz>=60'
q2h "${T:?}/hz.case" q2_check_requires "${T:?}/lines-60" > "${T:?}/hz.out" 2> "${T:?}/hz.err" ||
	bad "display-hz>=60 refused on a 60 Hz display: $(cat "${T:?}/hz.err")"
grep -qx pre.display-hz=60 "${T:?}/hz.out" || bad "display-hz>=60: no pre.display-hz=60 line"
q2h "${T:?}/hz.case" q2_check_requires "${T:?}/lines-unknown" > /dev/null 2> "${T:?}/hz.err" && bad "display-hz>=60 accepted at an unknown rate"
grep -q 'refresh rate is unknown' "${T:?}/hz.err" || bad "an unknown refresh rate is not said: $(cat "${T:?}/hz.err")"
mkcase hz "$ok_set" 'display-hz>=120'
q2h "${T:?}/hz.case" q2_check_requires "${T:?}/lines-60" > /dev/null 2> "${T:?}/hz.err" && bad "display-hz>=120 accepted on a 60 Hz display"
grep -q 'at least 120 Hz, and this host.s runs at 60 Hz' "${T:?}/hz.err" || bad "a slow display is not said: $(cat "${T:?}/hz.err")"
refuse_pre unknown-cap "${T:?}/caps-all" 'teleport' 'unknown requirement teleport'
refuse_pre locked "${T:?}/caps-all" '' 'the screen is locked' STUB_LOCKED=1
refuse_pre engine "${T:?}/caps-all" '' 'another quake2 is running (pid 4242)' STUB_PIDS=4242
refuse_pre layer "${T:?}/caps-all" '' 'MTL_DEBUG_LAYER is set' MTL_DEBUG_LAYER=1
refuse_pre data "${T:?}/caps-all" '' 'holds no baseq2' BENCH_Q2_BASEDIR=${T:?}/bin
# MTL_GPU_TIME belongs in the case (its hash): a caller's, even 0, is refused
refuse_pre gpu-time "${T:?}/caps-all" '' 'MTL_GPU_TIME is set' MTL_GPU_TIME=1
refuse_pre gpu-time-0 "${T:?}/caps-all" '' 'MTL_GPU_TIME is set' MTL_GPU_TIME=0
# a frame rate is not taken with the aid (TASK354): refused in the preflight, so before a build or a run
aid_test() { # says the first fault; 1 when there is one
	for _am in fps presented_rate td_seconds; do
		mkcase aid "$ok_set env.MTL_GPU_TIME=1" '' 40 "$_am"
		! with_env BENCH_Q2_CAPS="${T:?}/caps-all" -- q2h "${T:?}/aid.case" adapter_preflight > /dev/null 2> "${T:?}/aid.err" || { echo "metric=$_am with env.MTL_GPU_TIME=1 was accepted"; return 1; }
		grep -q "env.MTL_GPU_TIME=1 makes every frame wait until the GPU has finished it, so metric=$_am would not be" "${T:?}/aid.err" || { echo "metric=$_am with the aid is refused without saying why: $(cat "${T:?}/aid.err")"; return 1; }
	done
}
aid_test > "${T:?}/aid.why" || bad "$(cat "${T:?}/aid.why")"
# demo=: from BENCH_Q2_DEMOS, its hash a pre. line, a missing one refused
mkdir -p "${T:?}/demos"
printf 'a demo' > "${T:?}/demos/water.dm2"
want_h=$(printf 'a demo' | shasum -a 256 | awk '{ print $1 }')
mkcase dm "$ok_set env.MTL_GPU_TIME=1 demo=water.dm2" '' 40 gpu_frame_ms
with_env BENCH_Q2_CAPS="${T:?}/caps-all" BENCH_Q2_DEMOS="${T:?}/demos" -- q2h "${T:?}/dm.case" adapter_preflight > "${T:?}/dm.out" 2> "${T:?}/dm.err" ||
	bad "the preflight refused a demo that BENCH_Q2_DEMOS holds: $(cat "${T:?}/dm.err")"
for l in pre.mtl_gpu_time=on pre.demo=water.dm2 "pre.demo_sha256=$want_h"; do
	grep -qx "$l" "${T:?}/dm.out" || bad "the preflight did not print $l: $(tr '\n' ' ' < "${T:?}/dm.out")"
done
mkcase dm "$ok_set demo=missing.dm2"
if with_env BENCH_Q2_CAPS="${T:?}/caps-all" BENCH_Q2_DEMOS="${T:?}/demos" -- q2h "${T:?}/dm.case" adapter_preflight > /dev/null 2> "${T:?}/dm.err"; then
	bad "the preflight accepted a demo that BENCH_Q2_DEMOS lacks"
elif ! grep -q 'BENCH_Q2_DEMOS holds no such file' "${T:?}/dm.err"; then
	bad "a missing demo is refused without saying so: $(cat "${T:?}/dm.err")"
fi
mkcase dm "$ok_set demo=water.dm2"
if with_env BENCH_Q2_CAPS="${T:?}/caps-all" -- q2h "${T:?}/dm.case" adapter_preflight > /dev/null 2> "${T:?}/dm.err"; then
	bad "the preflight accepted a demo with no BENCH_Q2_DEMOS"
elif ! grep -q 'BENCH_Q2_DEMOS names no directory' "${T:?}/dm.err"; then
	bad "a demo with no BENCH_Q2_DEMOS is refused without saying so: $(cat "${T:?}/dm.err")"
fi
# a demo the game data has needs no directory, and prints no hash
mkcase dm "$ok_set demo=demo2.dm2"
with_env BENCH_Q2_CAPS="${T:?}/caps-all" -- q2h "${T:?}/dm.case" adapter_preflight > "${T:?}/dm.out" 2> "${T:?}/dm.err" ||
	bad "the preflight refused demo2.dm2: $(cat "${T:?}/dm.err")"
grep -q '^pre.demo' "${T:?}/dm.out" && bad "the preflight hashed a demo of the game data"
refuse_pre nocaps "${T:?}/none" '' 'BENCH_Q2_CAPS names no file'
# A tool that fails is not a pass: ioreg failing or not listing the root,
# pgrep failing (any status but 0 and 1) refuse, and say unknown.
refuse_pre ioreg-fails "${T:?}/caps-all" '' 'cannot tell whether the screen is locked' STUB_IOREG_FAIL=1
refuse_pre ioreg-empty "${T:?}/caps-all" '' 'cannot tell whether the screen is locked' STUB_IOREG_EMPTY=1
refuse_pre pgrep-fails "${T:?}/caps-all" '' 'cannot tell whether another quake2 runs (pgrep exited 3)' STUB_PGREP_FAIL=3
with_env STUB_IOREG_FAIL=1 STUB_PGREP_FAIL=2 -- q2h "${T:?}/rp.case" q2_quiet > "${T:?}/quiet.out" 2> /dev/null &&
	bad "q2_quiet passed with ioreg and pgrep failing"
for l in pre.screen=unknown pre.engines=unknown; do
	grep -qx "$l" "${T:?}/quiet.out" || bad "q2_quiet with failing tools did not print $l: $(tr '\n' ' ' < "${T:?}/quiet.out")"
done

# Through bench.sh: the refusal exits 3, says why, and builds nothing.
e2e_refusal() { # <bench root>
	mkcase rt "$ok_set" 'physical-gpu raytracing'
	rm -rf "${T:?}/state" "${T:?}/store"
	_es=0
	# A build cache the adapter refuses (a relative path), so a preflight
	# that wrongly lets the run through stops before any export or build.
	BENCH_STATE=${T:?}/state BENCH_STORE=${T:?}/store BENCH_Q2_CAPS=${T:?}/caps-nort BENCH_LOCK_WAIT=60 \
		BENCH_Q2_BUILDS=relative/builds \
		sh "$1/bench.sh" baseline put "${T:?}/rt.case" HEAD > "${T:?}/e2e.out" 2> "${T:?}/e2e.err" || _es=$?
	[ "$_es" -eq 3 ] || { echo "status $_es, not 3"; return 1; }
	grep -q 'requires raytracing, and this host has no' "${T:?}/e2e.err" || { echo "no reason given"; return 1; }
	grep -q 'refused the run in its preflight' "${T:?}/e2e.err" || { echo "the core did not say the preflight refused"; return 1; }
	! grep -q 'build cache' "${T:?}/e2e.err" || { echo "the run reached the build"; return 1; }
}
e2e_refusal "$REAL" > "${T:?}/e2e.why" || bad "bench.sh baseline put on a host without ray tracing: $(cat "${T:?}/e2e.why")"

# ---- the run, against a stand-in engine ---------------------------------------

B=${T:?}/build
mkdir -p "$B/release/baseq2"
# The stand-in's TERM trap only notes the TERM, and the loop at its end reads
# the note: so it writes every line before it quits, whenever the TERM comes
# after the trap (FIX348; a trap that exits cuts the log at the line it
# reached, and the adapter then reads the renderer 'none'). Up to that loop it
# uses the shell's builtins alone: the TERM goes to the whole group, and would
# kill a cat or a $(...) and leave its line without the text.
cat > "$B/release/quake2" << 'EOF'
#!/bin/sh
trap 'standin_term=1' TERM
[ -z "${FAKE_READY:-}" ] || { : > "$FAKE_READY"; echo up >> "$FAKE_READY.all"; }
[ -z "${FAKE_LATE:-}" ] || while [ -z "${standin_term:-}" ]; do sleep 0.1; done
[ -z "${FAKE_EARLY:-}" ] || { read -r e r < "$FAKE_EARLY"; echo "$r" > "$FAKE_EARLY"; [ "$e" != early ] || { rm -f "$FAKE_READY"; trap - TERM; kill -TERM $$; }; }
for a; do printf 'arg %s\n' "$a"; done
echo "env MTL_GPU_TIME=${MTL_GPU_TIME-unset}"
[ -z "${FAKE_FS:-}" ] || printf 'Setting mode -1: 640x480 (vid_fullscreen %s)\nDrawable size: %s\n' "$FAKE_FS" "${FAKE_DRAW:-640x480}"
[ "${FAKE_TD:-}" != 1 ] || echo "689 frames, 12.3 seconds: 56.0 fps"
[ ! -f "${0%/*}/baseq2/demos/water.dm2" ] || { IFS= read -r d < "${0%/*}/baseq2/demos/water.dm2"; echo "demo water.dm2: $d"; }
[ ! -f "${0%/*}/baseq2/config.cfg" ] || echo "a saved configuration was read"
[ -z "${FAKE_SAY:-}" ] || echo "$FAKE_SAY"
[ -n "${FAKE_NOLIB:-}" ] || echo "Loading library: ${FAKE_LIB:-ref_metal.dylib}"
echo "Loading library: game.dylib"
[ -n "${FAKE_NORT:-}" ] || echo "Metal supportsRaytracing: yes, supportsRaytracingFromRender: yes"
echo "ref_metal: MetalFX supportsDevice: spatial yes, temporal ${FAKE_TEMPORAL:-yes}, temporal denoised no, frame interpolator no (r_metalfx_modes 7)"
[ -z "${FAKE_EXIT:-}" ] || exit "$FAKE_EXIT"
[ "${FAKE_DEMO:-}" != ended ] || echo "==== ShutdownGame ===="
while [ -z "${standin_term:-}" ]; do sleep 0.1; done
[ "${FAKE_DEMO:-}" = ended ] || echo "==== ShutdownGame ===="
[ "${FAKE_TD:-}" != late ] || echo "543 frames, 57.8 seconds: 9.4 fps"
echo "ref_metal: metal_stats: 10 frames, 2 without a drawable, 0 skipped, 0 failed command buffers, 0 readbacks"
EOF
chmod +x "$B/release/quake2"
# the guard: line 2 of a stand-in is its TERM trap; says why on stdout if not
standin_trap_first() {
	sed -n 2p "$1" | grep -q "^trap '.*' TERM$" || { echo "the stand-in engine's first command is not its TERM trap"; return 1; }
}
_sg=$(standin_trap_first "$B/release/quake2") || bad "$_sg"
printf '// a comment\nset timedemo 1\nset cl_lights 1\n' > "$B/scenario.cfg"
# The adapter sends the TERM seconds= after it starts the engine, by the
# clock, and cannot know the engine is up. On a loaded host the stand-in's
# shell can take longer than seconds= to start, and the TERM then arrives
# before its trap (FIX242). The stand-in writes the file FAKE_READY after
# its trap; a try whose log says a TERM was sent but whose file is missing
# says nothing about the run, and is tried again, up to 5 tries. A try that
# has the file is the answer, whatever its status: its stand-in writes every
# line whenever the TERM came (FIX348).
tried_before_trap() { # <log> <ready file>: the TERM was sent and the trap was not yet set
	[ ! -e "$2" ] && grep -q '^bench: quake2: TERM after ' "$1"
}
# The core runs the preflight in the process that then runs the engine, and keeps its lines in
# ${BENCH_TMP}/pre; the run reads the demo's hash from there (FIX248). A case with demo= gets the
# real preflight first (its refusal is not the run's to hide: the run then says it has no hash);
# with SWAP_DEMO set, the demo is replaced between the two. FAKE_GP is the log gp_stub puts in
# the place of gamepolicyd's, for a bundle.
pre_then_run() { # <case> <build dir> <log>
	[ -z "${FAKE_GP:-}" ] || gp_stub "$FAKE_GP"
	if [ -n "$(q2_word demo)" ]; then
		adapter_preflight "$1" > "${BENCH_TMP:?}/pre" || true
		[ -z "${SWAP_DEMO:-}" ] || printf 'a different demo' > "${BENCH_Q2_DEMOS:?}/$(q2_word demo)"
	fi
	adapter_run "$1" "$2" "$3"
}
run_fake() { # <case> [NAME=value...]: adapter_run (after the preflight, for demo=) into T/run.log
	_fc=$1
	shift
	for _fk in 1 2 3 4 5; do # retry-loop: the TERM may come before the stand-in's trap (FIX242)
		# a run refused before the engine starts writes no log: the last run's would say TERM
		rm -f "${T:?}/standin.ready"; : > "${T:?}/run.log"
		: > "$B/release/baseq2/config.cfg"
		_frc=0
		with_env BENCH_RUN_KIND=run BENCH_RUN_INDEX=1 BENCH_Q2_CAPS="${T:?}/caps-all" FAKE_READY="${T:?}/standin.ready" "$@" -- \
			q2h "$_fc" pre_then_run "$_fc" "$B" "${T:?}/run.log" 2> "${T:?}/run.err" || _frc=$?
		tried_before_trap "${T:?}/run.log" "${T:?}/standin.ready" || break
	done
	return "$_frc"
}
mkcase run 'renderer=metal size=1920x1080 vsync=1 seconds=1 pace=own scenario=rt-shadows seed=7 cvar.r_rt_stats=2' 'raytracing'
t0=$(date +%s)
if run_fake "${T:?}/run.case"; then
	t1=$(date +%s)
	[ $((t1 - t0)) -le 15 ] || bad "the run took $((t1 - t0)) s with seconds=1"
	grep -q '^bench: quake2: TERM after 1 s$' "${T:?}/run.log" || bad "the run did not send TERM after seconds="
	grep -q 'metal_stats: 10 frames' "${T:?}/run.log" || bad "the engine's teardown line is not in the log"
	grep -q 'a saved configuration was read' "${T:?}/run.log" && bad "the run kept the previous saved configuration"
	sed -n 's/^arg //p' "${T:?}/run.log" | tr '\n' ' ' > "${T:?}/args"
	want="-datadir ${T:?}/data -portable +set timedemo 1 +set cl_lights 1 +set vid_renderer metal +set vid_fullscreen 0 +set r_mode -1 +set r_customwidth 1920 +set r_customheight 1080 +set vid_highdpiaware 0 +set r_vsync 1 +set s_initsound 0 +set timedemo 0 +set r_rt_stats 2 +set pins_dir $B/run-run-1 +set pins_record trace.q2r +set pins_seed 7 +demomap demo1.dm2 "
	[ "$(cat "${T:?}/args")" = "$want" ] || bad "the engine's arguments: $(cat "${T:?}/args")"
	[ ! -e "$B/run-run-1" ] || bad "the run's scratch directory (the trace) was left behind"
else
	bad "a run of the stand-in engine failed: $(cat "${T:?}/run.err")"
fi
# a commit that has the three effects on by default (TASK382) is run without them, before the scenario's own lines
: > "$B/original-look"
run_fake "${T:?}/run.case" || bad "a run with the original look failed: $(cat "${T:?}/run.err")"
sed -n 's/^arg //p' "${T:?}/run.log" | tr '\n' ' ' > "${T:?}/args"
case $(cat "${T:?}/args") in
"-datadir ${T:?}/data -portable +set r_pixel_dlights 0 +set r_particle_fade 0 +set r_water_ripple 0 +set timedemo 1 +set cl_lights 1 +set vid_renderer metal "*) ;;
*) bad "the original look is not set first: $(cat "${T:?}/args")" ;;
esac
rm -f "${B:?}/original-look"
run_fake "${T:?}/run.case" FAKE_LIB=ref_mylib.dylib && bad "a run on another renderer was accepted"
grep -q "ran the renderer 'ref_mylib', not metal" "${T:?}/run.err" || bad "a wrong renderer is not named: $(cat "${T:?}/run.err")"
# an engine that names no renderer is refused as 'none', by its first run that was up (FIX348): never tried again
rm -f "${T:?}/standin.ready.all"
run_fake "${T:?}/run.case" FAKE_NOLIB=1 && bad "a run whose engine names no renderer was accepted"
grep -q "ran the renderer 'none', not metal" "${T:?}/run.err" || bad "an engine that names no renderer is not refused as 'none': $(cat "${T:?}/run.err")"
[ "$(grep -c '^up$' "${T:?}/standin.ready.all")" = 1 ] || bad "an engine that names no renderer was run again: $(grep -c '^up$' "${T:?}/standin.ready.all") runs"
run_fake "${T:?}/run.case" FAKE_NORT=1 && bad "a run whose engine reports no ray tracing was accepted"
grep -q 'reports no ray tracing' "${T:?}/run.err" || bad "the missing ray tracing line is not said: $(cat "${T:?}/run.err")"
run_fake "${T:?}/run.case" FAKE_EXIT=3 && bad "an engine that exits 3 was accepted"
grep -q 'exited with status 3' "${T:?}/run.err" || bad "the failing exit is not said: $(cat "${T:?}/run.err")"
run_fake "${T:?}/run.case" STUB_PIDS=99 && bad "a run beside another quake2 was accepted"
run_fake "${T:?}/run.case" STUB_PGREP_FAIL=3 && bad "a run whose pgrep failed was accepted"
# env.MTL_GPU_TIME=1 reaches the engine, and only a case that sets it (a
# caller's is refused in the preflight; the run clears it anyway); the demo
# is copied into the run's release/baseq2/demos/ from BENCH_Q2_DEMOS
mkcase envrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own env.MTL_GPU_TIME=1 demo=water.dm2'
run_fake "${T:?}/envrun.case" BENCH_Q2_DEMOS="${T:?}/demos" > /dev/null || bad "a run with env.MTL_GPU_TIME=1 and a demo failed: $(cat "${T:?}/run.err")"
grep -qx 'env MTL_GPU_TIME=1' "${T:?}/run.log" || bad "the engine of a case with env.MTL_GPU_TIME=1 did not get it: $(grep '^env ' "${T:?}/run.log")"
grep -qx 'demo water.dm2: a demo' "${T:?}/run.log" || bad "the demo was not copied into the run's release/baseq2/demos/"
grep -qx 'arg water.dm2' "${T:?}/run.log" || bad "the engine was not told to play water.dm2"
rm -f "$B/release/baseq2/demos/water.dm2"
mkcase envrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own'
run_fake "${T:?}/envrun.case" MTL_GPU_TIME=1 > /dev/null || bad "a run with no env setting failed: $(cat "${T:?}/run.err")"
grep -qx 'env MTL_GPU_TIME=unset' "${T:?}/run.log" || bad "the engine of a case without env.MTL_GPU_TIME got one: $(grep '^env ' "${T:?}/run.log")"
mkcase envrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own demo=water.dm2'
run_fake "${T:?}/envrun.case" > /dev/null && bad "a run of a demo that BENCH_Q2_DEMOS lacks was accepted"
grep -q 'BENCH_Q2_DEMOS names no directory' "${T:?}/run.err" || bad "the missing demo is not said: $(cat "${T:?}/run.err")"
# the demo is hashed where it is used (FIX248): one replaced between the preflight and the run is refused
mkcase swaprun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own demo=water.dm2'
printf 'a demo' > "${T:?}/demos/water.dm2"
run_fake "${T:?}/swaprun.case" BENCH_Q2_DEMOS="${T:?}/demos" > /dev/null || bad "a run of a demo that did not change failed: $(cat "${T:?}/run.err")"
if run_fake "${T:?}/swaprun.case" BENCH_Q2_DEMOS="${T:?}/demos" SWAP_DEMO=1 > /dev/null; then
	bad "a demo replaced between the preflight and the run was accepted"
elif ! grep -q 'is not the one the preflight hashed' "${T:?}/run.err"; then
	bad "a replaced demo is refused without saying so: $(cat "${T:?}/run.err")"
fi
printf 'a demo' > "${T:?}/demos/water.dm2"
# a timed run of a timedemo needs the engine's timedemo line before the TERM (FIX248)
mkcase tdrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=timedemo'
run_fake "${T:?}/tdrun.case" FAKE_TD=1 FAKE_EXIT=0 > /dev/null || bad "a timedemo run with its timedemo line was refused: $(cat "${T:?}/run.err")"
if run_fake "${T:?}/tdrun.case" > /dev/null; then
	bad "a timedemo run with no timedemo line before the TERM was accepted"
elif ! grep -q 'the timedemo did not end before the TERM (seconds=1)' "${T:?}/run.err"; then
	bad "a timedemo run with no timedemo line is refused without saying so: $(cat "${T:?}/run.err")"
fi
# the engine prints the line at a TERM too, for the part it played: that is not the demo's (TASK354)
if run_fake "${T:?}/tdrun.case" FAKE_TD=late > /dev/null; then
	bad "a timedemo run whose timedemo line came at the TERM was accepted"
elif ! grep -q 'the timedemo did not end before the TERM (seconds=1)' "${T:?}/run.err"; then
	bad "a timedemo line at the TERM is refused without saying so: $(cat "${T:?}/run.err")"
fi
# one that ended first is the demo's, though the engine ran on to its TERM and printed another
printf 'Loading library: ref_metal.dylib\n689 frames, 12.3 seconds: 56.0 fps\nbench: quake2: TERM after 60 s\n9 frames, 9.0 seconds: 1.0 fps\n' > "${T:?}/td.log"
q2h "${T:?}/tdrun.case" q2_check_log "${T:?}/td.log" 2> "${T:?}/run.err" || bad "a demo that ended before the TERM was refused: $(cat "${T:?}/run.err")"
# frames= (TASK354): Quit in the menu and a dropped connection end a demo with that line too, before the TERM.
# Fewer frames than the case's are refused, more are not (engines differ by one), a pre-warm piece is not asked
mkcase tdlen 'renderer=metal size=640x480 vsync=0 seconds=1 pace=timedemo frames=688'
for d in 543:1 688:0 689:0 543:0:prewarm; do
	IFS=: read -r _dn _dw _dk <<- EOF
		$d
	EOF
	printf 'Loading library: ref_metal.dylib\nclientssky  %s frames, 57.8 seconds: 9.4 fps\n' "$_dn" > "${T:?}/td.log"
	_dr=0
	q2h "${T:?}/tdlen.case" q2_check_log "${T:?}/td.log" "${_dk:-timed}" 2> "${T:?}/run.err" || _dr=1
	[ "$_dr" -eq "$_dw" ] || bad "frames=688, ${_dk:-timed}, a demo of $_dn frames: status $_dr, not $_dw: $(cat "${T:?}/run.err")"
	[ "$_dw" -eq 0 ] || grep -q 'ended after 543 frames, and the case says that the demo has 688' "${T:?}/run.err" || bad "the frames missing are not said: $(cat "${T:?}/run.err")"
done
# pace=own (FIX107): the demo is still playing at the TERM. The lines are the engine's, from a demo that is
# not there, one that breaks off, one that ended first and one that plays on: its game says ShutdownGame when
# the demo ends, and at the quit when it does not. An error is refused for both paces: a timedemo that breaks
# off prints its timedemo line. A pre-warm piece is not asked.
demo_test() { # says what is wrong
	_dt_n=0
	for _dt_p in own timedemo; do
		mkcase "demo-$_dt_p" "renderer=metal size=640x480 vsync=0 seconds=8 pace=$_dt_p"
	done
	# <name>|<pace>|<kind>|<what the refusal says, or - when it passes>|<the log after the library's line>
	while IFS='|' read -r _dt_c _dt_p _dt_k _dt_w _dt_l; do
		_dt_n=$((_dt_n + 1))
		{ echo 'Loading library: ref_metal.dylib' && printf "$_dt_l"; } > "${T:?}/demo.log"
		_dt_rc=0
		q2h "${T:?}/demo-$_dt_p.case" q2_check_log "${T:?}/demo.log" "$_dt_k" 2> "${T:?}/demo.err" || _dt_rc=1
		case $_dt_w.$_dt_rc in
		-.0) ;;
		-.1) echo "$_dt_c, $_dt_p: refused: $(cat "${T:?}/demo.err")" && return 1 ;;
		*.0) echo "$_dt_c, $_dt_p: accepted" && return 1 ;;
		*) grep -q "$_dt_w" "${T:?}/demo.err" || { echo "$_dt_c, $_dt_p: refused without '$_dt_w': $(cat "${T:?}/demo.err")" && return 1; } ;;
		esac
	done <<- 'EOF'
		playing|own|timed|-|Map: base2\nbench: quake2: TERM after 8 s\n\n----------- shutting down ----------\n==== ShutdownGame ====\n
		missing|own|timed|met an error before the TERM.*ERROR: Couldn't open demos/nosuch.dm2|********************\nERROR: Couldn't open demos/nosuch.dm2\n********************\n==== ShutdownGame ====\nbench: quake2: TERM after 8 s\n
		missing-joined|own|timed|met an error before the TERM.*gpu_ms 1.0ERROR: Couldn't open demos/nosuch.dm2|ref_metal: gpu_ms 1.0ERROR: Couldn't open demos/nosuch.dm2\nbench: quake2: TERM after 8 s\n==== ShutdownGame ====\n
		broken|own|timed|met an error before the TERM.*Illegible server message|********************\nERROR: CL_ParseServerMessage: Illegible server message\n********************\n==== ShutdownGame ====\nbench: quake2: TERM after 8 s\n
		broken|timedemo|timed|met an error before the TERM.*Illegible server message|********************\nERROR: CL_ParseServerMessage: Illegible server message\n********************\n==== ShutdownGame ====\n300 frames, 0.1 seconds: 3000.0 fps\nbench: quake2: TERM after 8 s\n
		ended|own|timed|the demo ended before the TERM (seconds=8)|Map: base1\n==== ShutdownGame ====\nServer was killed.\nServer disconnected\nbench: quake2: TERM after 8 s\n\n----------- shutting down ----------\n
		ended|timedemo|timed|-|Map: base1\n689 frames, 0.1 seconds: 6890.0 fps\n==== ShutdownGame ====\nServer was killed.\nbench: quake2: TERM after 8 s\n
		no-game|own|timed|no demo was playing at the TERM (seconds=8)|bench: quake2: TERM after 8 s\n\n----------- shutting down ----------\n
		quit-first|own|timed|the demo ended before the TERM (seconds=8)|Map: base2\n\n----------- shutting down ----------\n==== ShutdownGame ====\n
		late-error|own|timed|-|Map: base2\nbench: quake2: TERM after 8 s\n==== ShutdownGame ====\nERROR: at the quit\n
		ended|own|prewarm|-|==== ShutdownGame ====\nbench: quake2: TERM after 8 s\n
	EOF
	[ "$_dt_n" -eq 11 ] || { echo "$_dt_n cases were run, not 11" && return 1; }
}
demo_test > "${T:?}/demo.why" || bad "a demo that did not play to the TERM: $(cat "${T:?}/demo.why")"
mkcase ownrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own'
if run_fake "${T:?}/ownrun.case" FAKE_DEMO=ended > /dev/null; then
	bad "a run whose demo ended before the TERM was accepted"
elif ! grep -q 'the demo ended before the TERM (seconds=1)' "${T:?}/run.err"; then
	bad "a demo that ended before the TERM is refused without saying so: $(cat "${T:?}/run.err")"
fi
# fullscreen=1: the engine's last mode line must say vid_fullscreen 1; a window, or no line, is refused
mkcase fsrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1'
run_fake "${T:?}/fsrun.case" FAKE_FS=1 > /dev/null || bad "a full screen run whose engine made a full screen window failed: $(cat "${T:?}/run.err")"
run_fake "${T:?}/fsrun.case" FAKE_FS=0 > /dev/null && bad "a full screen case that ran in a window was accepted"
grep -q 'asks for full screen (vid_fullscreen 1) and the engine.s window was not: its last mode line says vid_fullscreen 0' "${T:?}/run.err" || bad "the window that was not full screen is not said: $(cat "${T:?}/run.err")"
run_fake "${T:?}/fsrun.case" > /dev/null && bad "a full screen case whose engine printed no mode line was accepted"
# the mode line comes before the window: a fall back to a window (640x480) shows in the drawable size alone (TASK354)
mkcase fsrun 'renderer=metal size=2560x1440 vsync=0 seconds=1 pace=own fullscreen=1 hidpi=1'
run_fake "${T:?}/fsrun.case" FAKE_FS=1 FAKE_DRAW=5120x2880 > /dev/null || bad "a full screen run that drew the whole display failed: $(cat "${T:?}/run.err")"
for d in 1280x960 5120x960 none; do
	run_fake "${T:?}/fsrun.case" FAKE_FS=1 FAKE_DRAW=$d > /dev/null && bad "a full screen case of 2560x1440 that drew $d was accepted"
done
run_fake "${T:?}/fsrun.case" FAKE_FS=1 FAKE_DRAW=1280x960 > /dev/null || :
grep -q 'asks for full screen at 2560x1440, and the engine drew 1280x960: it fell back to a window' "${T:?}/run.err" || bad "the smaller window is not said: $(cat "${T:?}/run.err")"
mkcase fsrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own'
run_fake "${T:?}/fsrun.case" FAKE_FS=0 > /dev/null || bad "a windowed case in a window failed: $(cat "${T:?}/run.err")"
# a temporal case on an engine without the temporal scaler (which would
# fall back to the spatial one) is refused; a spatial case runs there
mkcase fxrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own cvar.r_metalfx=2' 'metalfx'
run_fake "${T:?}/fxrun.case" > /dev/null || bad "a temporal run on an engine with the temporal scaler failed: $(cat "${T:?}/run.err")"
run_fake "${T:?}/fxrun.case" FAKE_TEMPORAL=no && bad "a temporal run on an engine without the temporal scaler was accepted"
grep -q 'reports no temporal MetalFX scaler' "${T:?}/run.err" || bad "the missing temporal scaler is not said: $(cat "${T:?}/run.err")"
mkcase fxrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own cvar.r_metalfx=1' 'metalfx'
run_fake "${T:?}/fxrun.case" FAKE_TEMPORAL=no || bad "a spatial run on an engine without the temporal scaler failed: $(cat "${T:?}/run.err")"

# ---- the bundle and Game Mode (TASK247) --------------------------------------

# bundle=1 runs the engine from Quake2.app/Contents/MacOS/ of the build
# directory (the saved configuration is removed there), and the run records
# what gamepolicyd logged as pre.game_mode. The adapter always reads the
# system's log (q2_gamepolicyd_log; no variable replaces it), so the
# stand-in log is the function redefined inside the q2h subshell (gp_stub).
BA=$B/Quake2.app/Contents/MacOS
mkdir -p "$BA/baseq2"
{
	head -n 2 "$B/release/quake2"
	echo 'echo "from the bundle"'
	tail -n +3 "$B/release/quake2"
} > "$BA/quake2"
chmod +x "$BA/quake2"
_sg=$(standin_trap_first "$BA/quake2") || bad "the bundle's $_sg"
printf 'x gamepolicyd: [com.apple.gamepolicyd:Common] Game mode is now available.\nx gamepolicyd: [com.apple.gamepolicyd:Common] Game mode status is now on.\nx gamepolicyd: [com.apple.gamepolicyd:Common] Game mode status is now off.\n' > "${T:?}/gp-on"
printf 'x gamepolicyd: [com.apple.gamepolicyd:Common] Game mode is on, with 1 user game processes\n' > "${T:?}/gp-on-old"
printf 'x gamepolicyd: [com.apple.gamepolicyd:Common] Game mode status is now paused.\nx gamepolicyd: [com.apple.gamepolicyd:Common] Game mode status is now off.\n' > "${T:?}/gp-off"
printf 'x gamepolicyd: [com.apple.gamepolicyd:Common] Found game quake2 labelReason=LSSupportsGameMode (Info.plist)\nx gamepolicyd: [com.apple.gamepolicyd:Common] Game mode status is now paused.\n' > "${T:?}/gp-paused"
printf 'x gamepolicyd: [com.apple.gamepolicyd:Common] Game mode is now unavailable.\n' > "${T:?}/gp-none"
: > "${T:?}/gp-empty"
cp "${T:?}/gp-on-old" "${T:?}/gp-onfail"
: > "${T:?}/gp-onfail.fails"
gp_stub() { # <gamepolicyd file>: the log is the file's lines (a missing file fails as an unreadable log; with <file>.fails beside it, the log fails after its lines)
	_gs=$1
	q2_gamepolicyd_log() { cat "$_gs" || return; [ ! -e "$_gs.fails" ]; }
}
gp_pre() { # <gamepolicyd file> <case>: adapter_run of B with the stand-in log, then the run's preflight file (empty when there is none)
	gp_stub "$1"
	adapter_run "$2" "$B" "${T:?}/run.log" || return
	if [ -f "${BENCH_TMP:?}/pre" ]; then cp "${BENCH_TMP:?}/pre" "${T:?}/run.pre"; else : > "${T:?}/run.pre"; fi
}
gp_run() { # <gamepolicyd file> <case> [function in gp_pre's place]: gp_pre, tried again as run_fake is when the TERM came before the stand-in's trap (FIX242)
	for _bk in 1 2 3 4 5; do # retry-loop: the TERM may come before the stand-in's trap (FIX242)
		rm -f "${T:?}/standin.ready" "${T:?}/run.pre"; : > "${T:?}/run.log"
		: > "$BA/baseq2/config.cfg"
		: > "$B/release/baseq2/config.cfg"
		_brc=0
		with_env BENCH_RUN_KIND=run BENCH_RUN_INDEX=1 BENCH_Q2_CAPS="${T:?}/caps-all" FAKE_READY="${T:?}/standin.ready" FAKE_FS=1 -- \
			q2h "$2" "${3:-gp_pre}" "$1" "$2" 2> "${T:?}/run.err" || _brc=$?
		tried_before_trap "${T:?}/run.log" "${T:?}/standin.ready" || break
	done
	return "$_brc"
}
mkcase brun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1 bundle=1' '' 40
mkcase nbrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1' '' 40
bundle_run() { # <gamepolicyd file>: a bundle=1 run
	gp_run "$1" "${T:?}/brun.case"
}
gp_twice() { # two verdicts recorded in one run's preflight that holds pre.game_mode=on: off, then unknown
	printf 'pre.renderer=metal\npre.game_mode=on\n' > "${BENCH_TMP:?}/pre"
	gp_stub "${T:?}/gp-off"
	q2_record_game_mode '2026-01-01 00:00:00' '2026-01-01 00:00:01' 2> /dev/null || return
	gp_stub "${T:?}/gp-none"
	q2_record_game_mode '2026-01-01 00:00:01' '2026-01-01 00:00:02' 2> /dev/null || return
	cp "${BENCH_TMP:?}/pre" "${T:?}/twice.pre"
}
gp_fail_after_on() { # the log prints an on line, then fails. Errexit is off, as in a caller without set -e: with it on, a
	# q2_game_mode without its branch for a failed log ends at the failure with no verdict, which reads as unknown, the
	# right answer; so the missing branch would not be seen
	set +e
	gp_stub "${T:?}/gp-onfail"
	: > "${BENCH_TMP:?}/pre"
	q2_record_game_mode '2026-01-01 00:00:00' '2026-01-01 00:00:01' 2> /dev/null
	cp "${BENCH_TMP:?}/pre" "${T:?}/onfail.pre"
}
gp_no_verdict() { # q2_game_mode gives nothing (bench_bounded killed inside it, say)
	q2_game_mode() { :; }
	: > "${BENCH_TMP:?}/pre"
	q2_record_game_mode '2026-01-01 00:00:00' '2026-01-01 00:00:01' 2> /dev/null || return
	cp "${BENCH_TMP:?}/pre" "${T:?}/noverdict.pre"
}
# the bundle's tests, in parts (PERF8): each says its first fault, 1 when there is one, and starts from
# nothing an earlier part left, so that a mutant can run the part that refuses it first
bt_status() {
	bundle_run "${T:?}/gp-on" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'from the bundle' "${T:?}/run.log" || { echo "the engine was not the bundle's"; return 1; }
	grep -q 'a saved configuration was read' "${T:?}/run.log" && { echo "the bundle's saved configuration was kept"; return 1; }
	grep -qx 'pre.game_mode=on' "${T:?}/run.pre" || { echo "no pre.game_mode=on from a log with the status on: $(cat "${T:?}/run.pre" 2> /dev/null)"; return 1; }
	bundle_run "${T:?}/gp-on-old" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=on' "${T:?}/run.pre" || { echo "the older 'Game mode is on' line is not on"; return 1; }
	bundle_run "${T:?}/gp-off" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=off' "${T:?}/run.pre" || { echo "a log with the status off is not off"; return 1; }
	bundle_run "${T:?}/gp-paused" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/run.pre" || { echo "a log with only 'paused' is not unknown: $(cat "${T:?}/run.pre")"; return 1; }
	bundle_run "${T:?}/gp-none" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/run.pre" || { echo "a log with no status line is not unknown"; return 1; }
	bundle_run "${T:?}/gp-empty" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/run.pre" || { echo "an empty log is not unknown"; return 1; }
	bundle_run "${T:?}/gp-missing" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/run.pre" || { echo "an unreadable log is not unknown"; return 1; }
}
bt_record() {
	rm -f "${T:?}/onfail.pre"
	q2h "${T:?}/brun.case" gp_fail_after_on 2> /dev/null || { echo "recording a failed log failed"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/onfail.pre" || { echo "a log that failed after an on line is not unknown: $(cat "${T:?}/onfail.pre")"; return 1; }
	# one line: a second verdict replaces the first, which replaced the preflight's
	rm -f "${T:?}/twice.pre"
	q2h "${T:?}/brun.case" gp_twice 2> /dev/null || { echo "recording two verdicts failed"; return 1; }
	[ "$(grep -c '^pre\.game_mode=' "${T:?}/twice.pre")" = 1 ] || { echo "more than one pre.game_mode line: $(tr '\n' ' ' < "${T:?}/twice.pre")"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/twice.pre" || { echo "the line is not the second verdict: $(tr '\n' ' ' < "${T:?}/twice.pre")"; return 1; }
	grep -qx 'pre.renderer=metal' "${T:?}/twice.pre" || { echo "the preflight's other lines were lost"; return 1; }
	# no verdict at all is unknown, never an empty value
	rm -f "${T:?}/noverdict.pre"
	q2h "${T:?}/brun.case" gp_no_verdict 2> /dev/null || { echo "recording no verdict failed"; return 1; }
	grep -qx 'pre.game_mode=unknown' "${T:?}/noverdict.pre" || { echo "an empty verdict is not recorded as unknown: $(cat "${T:?}/noverdict.pre")"; return 1; }
}
bt_without() {
	# a case without bundle=1 runs release/quake2 and records no Game Mode line
	gp_run "${T:?}/gp-on" "${T:?}/nbrun.case" || { echo "a run without the bundle failed: $(cat "${T:?}/run.err")"; return 1; }
	! grep -qx 'from the bundle' "${T:?}/run.log" || { echo "a case without bundle=1 ran the bundle"; return 1; }
	! grep -q '^pre\.game_mode=' "${T:?}/run.pre" || { echo "a case without bundle=1 recorded a Game Mode line"; return 1; }
}
bt_held() {
	# game_mode=1 (TASK354): only a run with Game Mode on counts; a pre-warm piece is not asked
	gp_run "${T:?}/gp-on" "${T:?}/gmrun.case" || { echo "a run with Game Mode on was refused: $(cat "${T:?}/run.err")"; return 1; }
	for _bg in off:off paused:unknown; do
		! gp_run "${T:?}/gp-${_bg%:*}" "${T:?}/gmrun.case" || { echo "a game_mode=1 run was accepted with pre.game_mode=${_bg#*:}"; return 1; }
		grep -q "asks for Game Mode (game_mode=1) and the run had pre.game_mode=${_bg#*:}" "${T:?}/run.err" || { echo "a run without Game Mode is refused without saying so: $(cat "${T:?}/run.err")"; return 1; }
	done
	gp_run "${T:?}/gp-off" "${T:?}/gmrun.case" gp_piece || { echo "a pre-warm piece was asked for Game Mode: $(cat "${T:?}/run.err")"; return 1; }
	! gp_run "${T:?}/gp-on" "${T:?}/gmnb.case" || { echo "a game_mode=1 run without the bundle was accepted"; return 1; }
}
bt_files() {
	# bundle=1 with no bundle in the build is refused
	rm -rf "${T:?}/nobundle"
	mkdir -p "${T:?}/nobundle/release"
	cp "$B/release/quake2" "${T:?}/nobundle/release/quake2"
	if with_env BENCH_RUN_KIND=run BENCH_RUN_INDEX=1 BENCH_Q2_CAPS="${T:?}/caps-all" -- \
		q2h "${T:?}/brun.case" adapter_run "${T:?}/brun.case" "${T:?}/nobundle" "${T:?}/run.log" 2> "${T:?}/run.err"; then
		echo "a bundle=1 run of a build without the bundle was accepted"
		return 1
	fi
	grep -q 'the build has no Quake2.app/Contents/MacOS/quake2' "${T:?}/run.err" || { echo "the missing bundle is not said: $(cat "${T:?}/run.err")"; return 1; }
	# a demo is copied beside the bundle's quake2 and hashed there (FIX359): release/ holds no copy for the
	# first run, and the preflight's own for the second, whose demo is replaced after the preflight
	rm -f "$B/release/baseq2/demos/water.dm2"
	printf 'a demo' > "${T:?}/demos/water.dm2"
	run_fake "${T:?}/bdrun.case" BENCH_Q2_DEMOS="${T:?}/demos" FAKE_GP="${T:?}/gp-on" FAKE_FS=1 > /dev/null || { echo "a bundle run with a demo failed: $(cat "${T:?}/run.err")"; return 1; }
	grep -qx 'demo water.dm2: a demo' "${T:?}/run.log" || { echo "the demo was not copied beside the bundle's quake2"; return 1; }
	mkdir -p "$B/release/baseq2/demos"
	printf 'a demo' > "$B/release/baseq2/demos/water.dm2"
	_bt=0
	run_fake "${T:?}/bdrun.case" BENCH_Q2_DEMOS="${T:?}/demos" FAKE_GP="${T:?}/gp-on" FAKE_FS=1 SWAP_DEMO=1 > /dev/null && _bt=1
	printf 'a demo' > "${T:?}/demos/water.dm2"
	rm -f "$B/release/baseq2/demos/water.dm2"
	[ "$_bt" = 0 ] || { echo "a bundle run of a demo replaced after the preflight was accepted"; return 1; }
	grep -q 'is not the one the preflight hashed' "${T:?}/run.err" || { echo "a bundle's replaced demo is refused without saying so: $(cat "${T:?}/run.err")"; return 1; }
}
bundle_test() { # every part, in order: says the first fault; 1 when there is one
	bt_status && bt_record && bt_without && bt_held && bt_files
}
gp_piece() { # gp_pre's place: a pre-warm piece
	gp_stub "$1"
	adapter_prewarm "$2" "$B" "${T:?}/run.log" 1
}
mkcase gmrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1 bundle=1 game_mode=1' '' 40
mkcase gmnb 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1 game_mode=1' '' 40
mkcase bdrun 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own fullscreen=1 bundle=1 demo=water.dm2' '' 40
bundle_test > "${T:?}/bundle.why" || bad "the bundle: $(cat "${T:?}/bundle.why")"
refuse_set bundle "$ok_set bundle=2" 'bundle has a value'
refuse_set game_mode "$ok_set game_mode=on" 'game_mode has a value'

# ---- the shader library's target (FIX363) --------------------------------------

# lib_file <file> <byte 12> <byte 14> [first byte]: the start of a Metal
# library for <byte 12>.<byte 14> (octal), as the compiler writes it: "MTLB"
# and the two 16-bit words; another first byte makes it no library.
lib_file() {
	printf "\\${4:-115}TLB\\001\\200\\002\\000\\007\\000\\000\\201\\$2\\000\\$3\\000rest" > "$1"
}
lib_pre() { # <what the line must be>: the run's file has that pre.metallib_target line, and no other
	[ "$(grep '^pre\.metallib_target=' "${T:?}/run.pre")" = "pre.metallib_target=$1" ]
}
lib_twice() { # a run whose preflight file holds a line of an earlier run
	printf 'pre.metallib_target=1.0\npre.renderer=metal\n' > "${BENCH_TMP:?}/pre"
	gp_pre "$@"
}
lib_test() { # says the first fault; 1 when there is one
	lib_file "$BA/ref_metal.metallib" 016 000
	lib_file "$B/release/ref_metal.metallib" 033 002
	lib_file "$B/release/ref_other.metallib" 032 001
	bundle_run "${T:?}/gp-on" || { echo "a bundle run failed: $(cat "${T:?}/run.err")"; return 1; }
	lib_pre 14.0 || { echo "a bundle run's library is not 14.0: $(cat "${T:?}/run.pre")"; return 1; }
	gp_run "${T:?}/gp-on" "${T:?}/nbrun.case" || { echo "a run without the bundle failed: $(cat "${T:?}/run.err")"; return 1; }
	lib_pre 27.2 || { echo "a run of release/ has not its library's 27.2: $(cat "${T:?}/run.pre")"; return 1; }
	# one line, whatever an earlier run of the set left
	gp_run "${T:?}/gp-on" "${T:?}/nbrun.case" lib_twice || { echo "a second run failed after $_bk tries: $(cat "${T:?}/run.err")"; return 1; }
	lib_pre 27.2 || { echo "a second run's line did not replace the first's: $(tr '\n' ' ' < "${T:?}/run.pre")"; return 1; }
	# the renderer's own library
	_lt=$(q2h "${T:?}/nbrun.case" q2_metallib_target "$B/release") || true
	[ "$_lt" = 27.2 ] || { echo "the target of ref_metal's library is not 27.2: $_lt"; return 1; }
	# what is no library, cut short or missing is unknown
	mkdir -p "${T:?}/lib"
	lib_file "${T:?}/lib/ref_metal.metallib" 016 000 130
	_lt=$(q2h "${T:?}/nbrun.case" q2_metallib_target "${T:?}/lib") || true
	[ "$_lt" = unknown ] || { echo "a file that is no Metal library is not unknown: $_lt"; return 1; }
	printf 'MTLB\001\200\002\000\007\000\000\201\016\000' > "${T:?}/lib/ref_metal.metallib"
	_lt=$(q2h "${T:?}/nbrun.case" q2_metallib_target "${T:?}/lib") || true
	[ "$_lt" = unknown ] || { echo "a library cut short is not unknown: $_lt"; return 1; }
	rm -f "${T:?}/lib/ref_metal.metallib"
	_lt=$(q2h "${T:?}/nbrun.case" q2_metallib_target "${T:?}/lib") || true
	[ "$_lt" = unknown ] || { echo "a missing library is not unknown: $_lt"; return 1; }
}
# lib_early <word...>: lib_test with each start of the stand-in as its word says (FIX371)
lib_early() {
	echo "$@" > "${T:?}/early"
	with_env FAKE_LATE=1 FAKE_EARLY="${T:?}/early" -- lib_test > "${T:?}/lib.why"
}
# the second run's first try ends early, and is tried again
lib_early up up early up || bad "the shader library's target: $(cat "${T:?}/lib.why")"
[ -z "$(cat "${T:?}/early")" ] || bad "the second run was not tried again: $(cat "${T:?}/early") left"
# five early tries are the bound: the run failed, and no line is blamed. With
# a sixth try the run would read the last word and pass
if lib_early up up early early early early early up; then
	bad "a second run whose 5 tries all got their TERM before the trap passed"
elif ! grep -q '^a second run failed after 5 tries: ' "${T:?}/lib.why" || ! grep -q 'exited with status 143$' "${T:?}/lib.why"; then
	bad "a second run whose 5 tries all ended early is not said to have failed after the fifth: $(cat "${T:?}/lib.why")"
fi
mkcase bgood "$ok_set bundle=1 fullscreen=1" '' 40
q2h "${T:?}/bgood.case" q2_check_settings 2> "${T:?}/set.err" || bad "bundle=1 is refused: $(cat "${T:?}/set.err")"

# ---- the pre-warm's piece (TASK166) -------------------------------------------

# prewarm_test <bench root>: a piece is the case's own run with display
# sync off and seconds= cut to the time left; with more time left than
# seconds=, it keeps seconds=.
pw_run() { # <run index> <seconds left>: adapter_prewarm, tried again as run_fake does (FIX242)
	for _pk in 1 2 3 4 5; do # retry-loop: the TERM may come before the stand-in's trap (FIX242)
		rm -f "${T:?}/standin.ready"
		_prc=0
		with_env BENCH_RUN_KIND=prewarm BENCH_RUN_INDEX="$1" BENCH_Q2_CAPS="${T:?}/caps-all" FAKE_READY="${T:?}/standin.ready" -- \
			q2h "${T:?}/pw.case" adapter_prewarm "${T:?}/pw.case" "$B" "${T:?}/pw.log" "$2" 2> "${T:?}/pw.err" || _prc=$?
		tried_before_trap "${T:?}/pw.log" "${T:?}/standin.ready" || break
	done
	return "$_prc"
}
prewarm_test() {
	Q2H_ROOT=$1
	export Q2H_ROOT
	mkcase pw 'renderer=metal size=640x480 vsync=1 seconds=9 pace=own'
	_pt0=$(date +%s)
	: > "$B/release/baseq2/config.cfg"
	pw_run 1 1 || { echo "a piece failed: $(cat "${T:?}/pw.err")"; return 1; }
	[ $(($(date +%s) - _pt0)) -le 7 ] || { echo "a piece with 1 s left ran $(($(date +%s) - _pt0)) s"; return 1; }
	grep -q '^bench: quake2: TERM after 1 s$' "${T:?}/pw.log" || { echo "a piece with 1 s left did not get TERM after 1 s"; return 1; }
	sed -n 's/^arg //p' "${T:?}/pw.log" | tr '\n' ' ' | grep -q ' +set r_vsync 0 ' || { echo "a piece kept display sync on"; return 1; }
	mkcase pw 'renderer=metal size=640x480 vsync=0 seconds=1 pace=own'
	pw_run 2 100 || { echo "a piece failed: $(cat "${T:?}/pw.err")"; return 1; }
	grep -q '^bench: quake2: TERM after 1 s$' "${T:?}/pw.log" || { echo "a piece with 100 s left did not keep seconds=1"; return 1; }
}
prewarm_test "$REAL" > "${T:?}/pw.why" || bad "the pre-warm: $(cat "${T:?}/pw.why")"
unset Q2H_ROOT

# ---- the TERM before the stand-in's lines (FIX348) -----------------------------

# late_test <path>: a stand-in that FAKE_LATE holds after its trap until the
# TERM has come, so before every line it writes, gives the same verdicts as
# one that had the time. One path for each function that starts a stand-in:
# run (run_fake), bundle (gp_run), prewarm (pw_run). Says the first fault; 1
# when there is one.
late_test() {
	_ll=${T:?}/run.log _le=${T:?}/run.err _lr=0
	case $1 in
	run)
		run_fake "${T:?}/run.case" FAKE_LATE=1 || _lr=$?
		;;
	bundle)
		with_env FAKE_LATE=1 -- bundle_run "${T:?}/gp-on" || _lr=$?
		;;
	prewarm)
		_ll=${T:?}/pw.log _le=${T:?}/pw.err
		with_env FAKE_LATE=1 -- pw_run 1 1 || _lr=$?
		;;
	esac
	[ -e "${T:?}/standin.ready" ] || { echo "the TERM came before the stand-in's trap in 5 tries"; return 1; }
	[ "$_lr" -eq 0 ] || { echo "a run failed: $(cat "$_le")"; return 1; }
	grep -q 'metal_stats: 10 frames' "$_ll" || { echo "the stand-in did not tear down"; return 1; }
	[ "$1" = run ] || return 0
	# the card's own case: the wrong renderer is named
	! run_fake "${T:?}/run.case" FAKE_LATE=1 FAKE_LIB=ref_mylib.dylib || { echo "a run on another renderer was accepted"; return 1; }
	grep -q "ran the renderer 'ref_mylib', not metal" "${T:?}/run.err" || { echo "a wrong renderer is not named: $(cat "${T:?}/run.err")"; return 1; }
}
for lp in run bundle prewarm; do
	late_test "$lp" > "${T:?}/late.why" || bad "a TERM before the stand-in's lines ($lp): $(cat "${T:?}/late.why")"
done

# ---- what was not drawn (FIX372) ------------------------------------------------

# judge_test <bench root>: says the first fault; 1 when there is one. The
# judge is <bench root>/../pins.sh, so a copy of the bench needs one beside it.
js='ref_metal: rt sun: no pipeline; no sun'
jw='ref_metal: rt water: no pipelines; no water reflections'
judge_run() { # <accepted, or the text the refusal must hold> <what> <settings> <fallback> [NAME=value...]
	_jt=$1 _jn=$2
	mkcase judge "renderer=metal size=640x480 vsync=0 seconds=1 pace=own $3"
	[ -z "$4" ] || printf 'fallback=%s\n' "$4" >> "${T:?}/judge.case"
	shift 4
	if run_fake "${T:?}/judge.case" "$@"; then
		[ "$_jt" = accepted ] || { echo "$_jn: accepted"; return 1; }
	else
		[ "$_jt" != accepted ] || { echo "$_jn: refused: $(cat "${T:?}/run.err")"; return 1; }
		grep -qF -- "$_jt" "${T:?}/run.err" || { echo "$_jn: refused without '$_jt': $(cat "${T:?}/run.err")"; return 1; }
	fi
}
judge_test() {
	Q2H_ROOT=$1
	export Q2H_ROOT
	judge_run accepted 'a clean log' scenario=rt-sun '' || return 1
	judge_run "the engine logged '; no sun'" 'a sun that is not drawn' scenario=rt-sun '' FAKE_SAY="$js" || return 1
	judge_run "the engine logged '; no sun'" 'the same without a scenario' cvar.r_rt_sun=1 '' FAKE_SAY="$js" || return 1
	judge_run accepted 'the lines the case names' scenario=rt-sun "$jw|$js" FAKE_SAY="$js $jw" || return 1
	judge_run "the engine logged 'no water reflections'" 'a line beside the one the case names' scenario=rt-sun "$js" FAKE_SAY="$js $jw" || return 1
	cp "$B/scenario.cfg" "${T:?}/scenario.keep"
	printf '// log-line zzq drew\n' > "$B/scenario.cfg"
	_jr=0
	judge_run "the engine logged no 'zzq drew'" "the line the commit's scenario names" scenario=rt-sun '' || _jr=1
	cp "${T:?}/scenario.keep" "$B/scenario.cfg"
	[ "$_jr" -eq 0 ] || return 1
	# the timedemo line is not asked of it either (FIX248)
	mkcase pw 'renderer=metal size=640x480 vsync=0 seconds=1 pace=timedemo'
	with_env FAKE_SAY="$js" -- pw_run 1 1 || { echo "a pre-warm piece was judged: $(cat "${T:?}/pw.err")"; return 1; }
}
judge_test "$REAL" > "${T:?}/judge.why" || bad "what was not drawn: $(cat "${T:?}/judge.why")"
# judge_broken <bench root>: no judge, one that fails and one that is cut short each refuse a clean log
judge_broken() {
	Q2H_ROOT=$1
	export Q2H_ROOT
	for _jb in '' 'echo "pins: boom" >&2; exit 1' ':'; do
		# only the judge is broken: timing-refusals (FIX388) still gives a table, and a missing judge is one that exits 127
		printf 'case $1 in timing-refusals) echo "ref_metal: a command buffer failed";; *) %s;; esac\n' "${_jb:-exit 127}" > "$1/../pins.sh"
		judge_run 'judge-log did not judge the log' "a judge that is '${_jb:-missing}'" cvar.r_rt_sun=1 '' || return 1
	done
}
mkdir -p "${T:?}/broken"
cp -R "$REAL" "${T:?}/broken/bench"
judge_broken "${T:?}/broken/bench" > "${T:?}/judge.why" || bad "a broken judge: $(cat "${T:?}/judge.why")"
unset Q2H_ROOT

# ---- a timed run whose GPU dropped a frame is refused (FIX384) ---------------
# pins.sh lets three GPU-failure lines through its log audit (fallback_may), and
# a dropped frame biases a frame time, so the bench's own table refuses them in
# a timed run. The pins judge still accepts them.
gpu_lines='ref_metal: a command buffer failed: 4
ref_metal: the GPU still holds every frame slot after 250 ms, skipping a frame
ref_metal: a frame is still on the GPU after 250 ms, not presented'
gpu_test() {
	Q2H_ROOT=$1
	export Q2H_ROOT
	judge_run accepted 'a clean log' scenario=rt-sun '' || return 1
	_gn=0 _gr=0
	while IFS= read -r _gl; do
		_gn=$((_gn + 1))
		judge_run "ref_metal: ${_gl#ref_metal: }" "GPU line $_gn" scenario=rt-sun '' FAKE_SAY="$_gl" || _gr=1
	done << EOT
$gpu_lines
EOT
	[ "$_gr" -eq 0 ] || return 1
	# a text beside the three is not one of them (a regex would take the x for any character)
	judge_run accepted 'a decoy' scenario=rt-sun '' FAKE_SAY='ref_metal: a command buffer fxiled' || return 1
	# a pre-warm piece is not measured, so it is not refused
	mkcase pw 'renderer=metal size=640x480 vsync=0 seconds=1 pace=timedemo'
	with_env FAKE_SAY="$(sed -n 2p << EOT
$gpu_lines
EOT
)" -- pw_run 1 1 || { echo "a pre-warm piece was refused for a GPU line: $(cat "${T:?}/pw.err")"; return 1; }
}
gpu_test "$REAL" > "${T:?}/gpu.why" || bad "the GPU lines: $(cat "${T:?}/gpu.why")"
unset Q2H_ROOT
# the pins judge still accepts the three, for pins
printf 'Loading library: ref_metal.dylib\n%s\n' "$gpu_lines" > "${T:?}/gpu-pins.log"
_gj=$(/bin/bash "$ROOT/scripts/pins.sh" judge-log "$ROOT/scripts/pins/scenarios/rt-sun.cfg" "${T:?}/gpu-pins.log" 2>&1) && [ "$_gj" = 'pins: the log is accepted' ] ||
	bad "scripts/pins.sh judge-log no longer accepts the GPU lines: $_gj"

# ---- the metrics --------------------------------------------------------------

L=${T:?}/metrics.log
{
	echo 'Loading library: ref_metal.dylib'
	echo 'ref_metal: metal_stats: metalfx spatial: input 960x540, output 1920x1080 at 0,0, reset first, scaler not timed'
	echo 'ref_metal: metal_stats: metalfx spatial: input 960x540, output 1920x1080 at 0,0, reset none, scaler 5.000 ms'
	echo 'ref_metal: metal_stats: metalfx spatial: input 960x540, output 1920x1080 at 0,0, reset none, scaler 0.800 ms'
	echo 'ref_metal: metal_stats: metalfx spatial: input 960x540, output 1920x1080 at 0,0, reset size, scaler 1.000 ms'
	echo 'ref_metal: metal_stats: metalfx spatial: input 960x540, output 1920x1080 at 0,0, reset none, scaler 0.900 ms'
	echo 'ref_metal: rt shadows: frame 1: 2073600 pixels, 0 in range, 0 traced, 0 shadowed, 0 rays, - ms'
	echo 'ref_metal: rt shadows: frame 2: 2073600 pixels, 9 in range, 9 traced, 1 shadowed, 36 rays, 9.000 ms'
	echo 'ref_metal: rt shadows: frame 3: 2073600 pixels, 0 in range, 0 traced, 0 shadowed, 0 rays, 1.300 ms'
	echo 'ref_metal: rt shadows: frame 4: 2073600 pixels, 5 in range, 5 traced, 2 shadowed, 20 rays, 1.700 ms'
	echo 'ref_metal: rt shadows: frame 5: 2073600 pixels, 7 in range, 7 traced, 3 shadowed, 28 rays, 2.100 ms, rejected 30 of 2073600 (0.001 %)'
	echo 'ref_metal: rt shadows: frame 6: 2073600 pixels, 7 in range, 7 traced, 3 shadowed, 28 rays, - ms'
	echo 'ref_metal: rt shadows: frame 7: 307200 pixels, 1000 in range, 900 traced, 300 shadowed, 1200 rays, 0.250 ms, traced at 320x240, 9 upsample fallbacks'
	echo 'ref_metal: rt shadows: frame 8: 307200 pixels, 1000 in range, 900 traced, 300 shadowed, 1200 rays, 1.800 ms, traced at 320x240, 9 upsample fallbacks, rejected 12 of 76800 (0.016 %)'
	echo 'ref_metal: rt ao: frame 1: 2073600 pixels, 9 traced, 1 occluded, 0 at the floor, 2 up (0 occluded), 18 rays, 1 hits, 8.000 ms'
	echo 'ref_metal: rt ao: frame 2: 2073600 pixels, 9 traced, 1 occluded, 0 at the floor, 2 up (0 occluded), 18 rays, 1 hits, 8.000 ms'
	echo 'Map: base2ref_metal: rt ao: frame 3: 2073600 pixels, 9 traced, 1 occluded, 0 at the floor, 2 up (0 occluded), 18 rays, 1 hits, 3.600 ms'
	echo 'ref_metal: rt ao: frame 4: 2073600 pixels, 9 traced, 1 occluded, 0 at the floor, 2 up (0 occluded), 18 rays, 1 hits, 3.700 ms, traced at 960x540, 3 upsample fallbacks'
	echo 'ref_metal: rt ao: frame 5: 2073600 pixels, 9 traced, 1 occluded, 0 at the floor, 2 up (0 occluded), 18 rays, 1 hits, 3.800 ms, traced at 960x540, 3 upsample fallbacks, rejected 51840 of 2073600 (2.500 %)'
	echo '689 frames, 0.1 seconds: 6890.0 fps'
	echo '12 frames, 9.0 seconds: 1.3 fps'
	echo 'ref_metal: metal_stats: 1000 frames, 400 without a drawable, 3 skipped, 1 failed command buffers, 0 readbacks'
	echo 'ref_metal: metal_rate: 407.3 presented a second over 7.02 s from 1.00 s, 2859 presented, 120 with every present slot held, 400 without a drawable'
} > "$L"
mkcase m "$ok_set skip=2"
q2h "${T:?}/m.case" adapter_metrics "${T:?}/m.case" "$L" > "${T:?}/m.out" 2> "${T:?}/m.err" || bad "the metrics failed: $(cat "${T:?}/m.err")"
cat > "${T:?}/m.want" << 'EOF'
metric.fps=6890.0
metric.td_frames=689
metric.td_seconds=0.1
metric.frames=1000
metric.no_drawable=400
metric.presented=600
metric.skipped=3
metric.failed=1
metric.presented_rate=407.3
metric.rate_window_s=7.02
metric.rate_presented=2859
metric.held=120
metric.scaler_ms=0.9
metric.scaler_ms_p90=1
metric.scaler_ms_n=3
metric.rts_ms=1.7
metric.rts_ms_p90=2.1
metric.rts_ms_n=5
metric.rts_traced_ms=1.75
metric.rts_traced_ms_p90=2.1
metric.rts_traced_ms_n=4
metric.rtao_ms=3.7
metric.rtao_ms_p90=3.8
metric.rtao_ms_n=3
EOF
cmp -s "${T:?}/m.want" "${T:?}/m.out" || bad "the metrics of the synthetic log: $(diff "${T:?}/m.want" "${T:?}/m.out" | tr '\n' ' ')"
# after_frame=3: the pass lines of frames 4 to 6 only ("-" not timed); the
# scaler's lines have no frame number and are all counted
mkcase m3 "$ok_set after_frame=3"
q2h "${T:?}/m3.case" adapter_metrics "${T:?}/m3.case" "$L" > "${T:?}/m3.out" 2> "${T:?}/m.err" || bad "the metrics failed: $(cat "${T:?}/m.err")"
for l in metric.rts_ms=1.75 metric.rts_ms_n=4 metric.rts_traced_ms_n=4 metric.rtao_ms=3.75 metric.rtao_ms_n=2 metric.scaler_ms=0.95 metric.scaler_ms_n=4; do
	grep -qx "$l" "${T:?}/m3.out" || bad "after_frame=3: no $l in $(tr '\n' ' ' < "${T:?}/m3.out")"
done
L=${T:?}/totals.log
printf 'ref_metal: metal_stats: 500 frames, 20 without a drawable, 0 skipped, 2 failed command buffers\n' > "$L"
q2h "${T:?}/m.case" adapter_metrics "${T:?}/m.case" "$L" > "${T:?}/m.out" 2> /dev/null || true
printf 'metric.frames=500\nmetric.no_drawable=20\nmetric.presented=480\nmetric.skipped=0\nmetric.failed=2\n' | cmp -s - "${T:?}/m.out" ||
	bad "the totals on their own: $(tr '\n' ' ' < "${T:?}/m.out")"
# the rate line (TASK161); a window of 0 s has no rate
printf 'ref_metal: metal_stats: 500 frames, 20 without a drawable, 0 skipped, 0 failed command buffers\nref_metal: metal_rate: 3967.0 presented a second over 7.00 s from 1.00 s, 27769 presented, 4 with every present slot held, 20 without a drawable\n' > "$L"
q2h "${T:?}/m.case" adapter_metrics "${T:?}/m.case" "$L" > "${T:?}/m.out" 2> /dev/null || true
printf 'metric.frames=500\nmetric.no_drawable=20\nmetric.presented=480\nmetric.skipped=0\nmetric.failed=0\nmetric.presented_rate=3967.0\nmetric.rate_window_s=7.00\nmetric.rate_presented=27769\nmetric.held=4\n' | cmp -s - "${T:?}/m.out" ||
	bad "the rate line: $(tr '\n' ' ' < "${T:?}/m.out")"
printf 'ref_metal: metal_rate: 0.0 presented a second over 0.00 s from 1.00 s, 0 presented, 0 with every present slot held, 3 without a drawable\n' > "$L"
q2h "${T:?}/m.case" adapter_metrics "${T:?}/m.case" "$L" > "${T:?}/m.out" 2> /dev/null || true
! grep -q 'presented_rate\|rate_window_s\|held' "${T:?}/m.out" || bad "a rate line with no window gave a rate: $(tr '\n' ' ' < "${T:?}/m.out")"


# The frame GPU time and the window's other lines (TASK243). Frames 1 and 2
# are before skip=2; frames 3 to 22 are the demo's (1 to 20 ms, frames 3
# and 20 split in two lines, as under metal_stats 2); a gpu_ms line with no
# "frame" after it, then the timedemo line, then gpu_ms lines of the frames
# the engine draws after the demo, which are not counted.
gpu_log() { # <file>
	{
		echo 'Loading library: ref_metal.dylib'
		echo 'ref_metal: rt shadows: compute dispatch (r_rt_stage 0)'
		echo 'ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve'
		echo 'ref_metal: rt ao: compute dispatch (r_rt_stage 0)'
		echo 'ref_metal: gpu_ms 0.5000'
		echo 'ref_metal: gpu_ms 90.0000 frame'
		echo 'ref_metal: gpu_ms 80.0000 frame'
		_gk=1
		while [ "$_gk" -le 20 ]; do
			if [ "$_gk" -eq 3 ]; then
				echo 'ref_metal: gpu_ms 1.2000'
				echo 'ref_metal: gpu_ms 1.8000 frame'
			elif [ "$_gk" -eq 20 ]; then
				echo 'ref_metal: gpu_ms 12.0000'
				echo 'ref_metal: gpu_ms 8.0000 frame'
			else
				echo "ref_metal: gpu_ms $_gk.0000 frame"
			fi
			_gk=$((_gk + 1))
		done
		echo 'Map: base1ref_metal: gpu_ms 7.0000'
		echo '689 frames, 0.1 seconds: 6890.0 fps'
		echo 'ref_metal: gpu_ms 500.0000 frame'
		echo 'ref_metal: gpu_ms 500.0000 frame'
		echo 'ref_metal: rt direct temporal: frame 1: 1.000 ms'
		echo 'ref_metal: rt direct temporal: frame 2: 2.000 ms'
		echo 'ref_metal: rt direct temporal: frame 3: 3.000 ms, rejected 30 of 2073600 (0.001 %)'
		echo 'ref_metal: rt direct temporal: frame 4: - ms'
		echo 'ref_metal: rt direct temporal: frame 5: 5.000 ms, rejected 1 of 0'
		echo 'ref_metal: rt models: frame 1: 100 model pixels, 5 shadow rays, 7 sky, sun and bounce rays, 1.000 ms'
		echo 'ref_metal: rt models: frame 2: 100 model pixels, 5 shadow rays, 7 sky, sun and bounce rays, 2.000 ms'
		echo 'ref_metal: rt models: frame 3: 100 model pixels, 5 shadow rays, 7 sky, sun and bounce rays, 4.000 ms, accumulated: 50 kept their history'
		echo 'ref_metal: rt models: frame 4: 100 model pixels, 5 shadow rays, 7 sky, sun and bounce rays, - ms'
		echo 'ref_metal: rt models: frame 5: 100 model pixels, 5 shadow rays, 7 sky, sun and bounce rays, 6.000 ms'
		_gw='1000 pixels, 10 listed, 5 opaque water, 2 translucent water, 7 eye rays, 4 lit, 3 world, 1 sky, 0 sky box, 2 none'
		echo "ref_metal: rt water: frame 1: $_gw, 0.500 ms"
		echo "ref_metal: rt water: frame 2: $_gw, 0.600 ms"
		echo "ref_metal: rt water: frame 3: $_gw, 0.800 ms, traced at 320x240, 9 upsample fallbacks"
		echo "ref_metal: rt water: frame 4: $_gw, - ms, world space: compaction -, trace -, span - ms"
		echo "ref_metal: rt water: frame 5: $_gw, 0.900 ms, world space: compaction 0.1, trace 0.5, span 0.7 ms"
	} > "$1"
}
gpu_log "${T:?}/gpu.log"
mkcase g "$ok_set skip=2"
cat > "${T:?}/g.want" << 'EOF'
metric.stage_shadows=1
metric.stage_ao=0
metric.fps=6890.0
metric.td_frames=689
metric.td_seconds=0.1
metric.gpu_frame_ms=10.5
metric.gpu_frame_ms_p90=18
metric.gpu_frame_ms_p95=19
metric.gpu_frame_ms_n=20
metric.rtdt_ms=4
metric.rtdt_ms_p90=5
metric.rtdt_ms_p95=5
metric.rtdt_ms_n=2
metric.rtmodels_ms=5
metric.rtmodels_ms_p90=6
metric.rtmodels_ms_p95=6
metric.rtmodels_ms_n=2
metric.rtwater_ms=0.85
metric.rtwater_ms_p90=0.9
metric.rtwater_ms_p95=0.9
metric.rtwater_ms_n=2
EOF
q2h "${T:?}/g.case" adapter_metrics "${T:?}/g.case" "${T:?}/gpu.log" > "${T:?}/g.out" 2> "${T:?}/g.err" || bad "the frame metrics failed: $(cat "${T:?}/g.err")"
cmp -s "${T:?}/g.want" "${T:?}/g.out" || bad "the frame metrics of the synthetic log: $(diff "${T:?}/g.want" "${T:?}/g.out" | tr '\n' ' ')"
# skip=0 counts the two frames before it (80 and 90.5 ms are the top two of 22)
mkcase g0 "$ok_set skip=0"
q2h "${T:?}/g0.case" adapter_metrics "${T:?}/g0.case" "${T:?}/gpu.log" > "${T:?}/g0.out" 2> "${T:?}/g.err" || bad "the frame metrics failed: $(cat "${T:?}/g.err")"
for l in metric.gpu_frame_ms_n=22 metric.gpu_frame_ms_p95=80 metric.gpu_frame_ms_p90=20 metric.rtdt_ms_n=4; do
	grep -qx "$l" "${T:?}/g0.out" || bad "skip=0: no $l in $(tr '\n' ' ' < "${T:?}/g0.out")"
done
# a timed run whose log has no timedemo line is refused by q2_check_log (FIX248), so no frame time is read
# from it; the metrics of a log with none are still a count of every frame, for a pace=own case, which
# has no timedemo
grep -v '^689 frames' "${T:?}/gpu.log" > "${T:?}/gpu-notd.log"
cp "${T:?}/gpu-notd.log" "${T:?}/gpu-notd-chk.log"
printf 'Loading library: ref_metal.dylib\n' >> "${T:?}/gpu-notd-chk.log"
mkcase gtd "$ok_set skip=2 pace=timedemo"
if q2h "${T:?}/gtd.case" q2_check_log "${T:?}/gpu-notd-chk.log" 2> "${T:?}/g.err"; then
	bad "a log with no timedemo line passed the run's check under pace=timedemo"
elif ! grep -q 'the timedemo did not end before the TERM' "${T:?}/g.err"; then
	bad "a log with no timedemo line is refused without saying so: $(cat "${T:?}/g.err")"
fi
# the window the engine made: the last mode line's vid_fullscreen (a fall back to a window is a later line
# with 0) and the last drawable size (the live one, with a suffix, is not one)
printf 'Setting mode -1: 2560x1440 (vid_fullscreen 1)\nDrawable size: 5120x2880\nDrawable size: 640x480 (live)\n' > "${T:?}/win.log"
q2h "${T:?}/g.case" adapter_metrics "${T:?}/g.case" "${T:?}/win.log" > "${T:?}/w.out" 2> /dev/null || true
printf 'metric.fullscreen=1\nmetric.drawable_w=5120\nmetric.drawable_h=2880\n' | cmp -s - "${T:?}/w.out" || bad "the window metrics: $(tr '\n' ' ' < "${T:?}/w.out")"
printf 'Setting mode -1: 2560x1440 (vid_fullscreen 1)\nSetting mode 4: 640x480 (vid_fullscreen 0)\nDrawable size: 640x480\n' > "${T:?}/win.log"
q2h "${T:?}/g.case" adapter_metrics "${T:?}/g.case" "${T:?}/win.log" > "${T:?}/w.out" 2> /dev/null || true
printf 'metric.fullscreen=0\nmetric.drawable_w=640\nmetric.drawable_h=480\n' | cmp -s - "${T:?}/w.out" || bad "the window metrics after a fall back to a window: $(tr '\n' ' ' < "${T:?}/w.out")"
# no gpu_ms line, no metric
q2h "${T:?}/g.case" adapter_metrics "${T:?}/g.case" "${T:?}/metrics.log" > "${T:?}/g2.out" 2> /dev/null || true
! grep -q 'gpu_frame_ms\|rtdt_ms\|rtmodels_ms\|rtwater_ms\|stage_' "${T:?}/g2.out" || bad "a log without them gave a frame metric: $(tr '\n' ' ' < "${T:?}/g2.out")"

# The frame GPU time split by the shadow pass (TASK265). Frames 1 and 2 are
# before skip=2; frames 3 to 10 are the demo's. The shadow pass's line for
# frame k comes after frame k's last gpu_ms line and before frame k+1's
# (FIX235: it is printed during frame k+1). Lit frames, by hand: 4 (10 ms), 6
# (12) and 8 (14, split 6 + 8): n 3, median 12, p90 and p95 the 3rd of 3 = 14.
# Unlit frames: 3 (4, split 1 + 3), 5 (6), 7 (8), 9 (2) and 10 (16): n 5,
# sorted 2 4 6 8 16, median 6, p90 and p95 16. Frame 10 is unlit because its
# only shadow line comes after the timedemo line, where it is ignored (a mutant
# that counts it would call frame 10 lit). Frame 2 is lit but skipped (its 80
# ms must not count), and the frame 11 drawn after the timedemo line is not
# the demo's. The all-frames count is 8. A line read as naming the frame before
# or after gives other sets.
split_log() { # <file>
	{
		_sh() { echo "ref_metal: rt shadows: frame $1: 100 pixels, 10 in range, 5 traced, 1 shadowed, 20 rays, 0.100 ms"; }
		echo 'ref_metal: gpu_ms 90.0000 frame'
		echo 'ref_metal: gpu_ms 80.0000 frame'
		_sh 2
		echo 'ref_metal: rt: frame 3: 1 instances'
		echo 'ref_metal: gpu_ms 1.0000'
		echo 'ref_metal: gpu_ms 3.0000 frame'
		echo 'ref_metal: rt: frame 4: 1 instances'
		echo 'ref_metal: gpu_ms 10.0000 frame'
		_sh 4
		echo 'ref_metal: rt: frame 5: 1 instances'
		echo 'ref_metal: gpu_ms 6.0000 frame'
		echo 'ref_metal: rt: frame 6: 1 instances'
		echo 'ref_metal: gpu_ms 12.0000 frame'
		_sh 6
		echo 'ref_metal: rt: frame 7: 1 instances'
		echo 'ref_metal: gpu_ms 8.0000 frame'
		echo 'ref_metal: rt: frame 8: 1 instances'
		echo 'ref_metal: gpu_ms 6.0000'
		echo 'ref_metal: gpu_ms 8.0000 frame'
		_sh 8
		echo 'ref_metal: rt: frame 9: 1 instances'
		echo 'ref_metal: gpu_ms 2.0000 frame'
		echo 'ref_metal: rt: frame 10: 1 instances'
		echo 'ref_metal: gpu_ms 16.0000 frame'
		echo '689 frames, 0.1 seconds: 6890.0 fps'
		echo 'ref_metal: gpu_ms 500.0000 frame'
		_sh 11
	} > "$1"
}
split_log "${T:?}/split.log"
mkcase sp "$ok_set skip=2"
cat > "${T:?}/sp.want" << 'EOF'
metric.gpu_frame_ms_lit=12
metric.gpu_frame_ms_lit_p90=14
metric.gpu_frame_ms_lit_p95=14
metric.gpu_frame_ms_lit_n=3
metric.gpu_frame_ms_unlit=6
metric.gpu_frame_ms_unlit_p90=16
metric.gpu_frame_ms_unlit_p95=16
metric.gpu_frame_ms_unlit_n=5
EOF
q2h "${T:?}/sp.case" adapter_metrics "${T:?}/sp.case" "${T:?}/split.log" > "${T:?}/sp.out" 2> "${T:?}/sp.err" || bad "the split metrics failed: $(cat "${T:?}/sp.err")"
grep '^metric.gpu_frame_ms_\(un\)\{0,1\}lit' "${T:?}/sp.out" > "${T:?}/sp.got" || true
cmp -s "${T:?}/sp.want" "${T:?}/sp.got" || bad "the lit and unlit frames of the synthetic log: $(diff "${T:?}/sp.want" "${T:?}/sp.got" | tr '\n' ' ')"
grep -qx metric.gpu_frame_ms_n=8 "${T:?}/sp.out" || bad "the split changed the all-frames metric: $(tr '\n' ' ' < "${T:?}/sp.out")"
# no shadow line, no split (a log of another pass is not all unlit)
grep -v 'rt shadows: frame' "${T:?}/split.log" > "${T:?}/split-none.log"
q2h "${T:?}/sp.case" adapter_metrics "${T:?}/sp.case" "${T:?}/split-none.log" > "${T:?}/sp.out" 2> /dev/null || true
! grep -q 'lit' "${T:?}/sp.out" || bad "a log without shadow lines gave a split: $(tr '\n' ' ' < "${T:?}/sp.out")"

# One reader of the gpu_ms lines (TASK267, scripts/lib/gpu_ms.awk): the adapter
# and the MetalFX report give the same frames for one log. Frames, by hand:
# 1 + 2 + 3 = 6, 4 and 5 + 6 = 11; the last line closes no frame. A line that
# cannot be read (each of the list at the end, put first in the log) counts in
# no frame: the adapter's numbers are the same without it, and it says so on
# the standard error; the report refuses the log.
{
	echo 'ref_metal: gpu_ms 1.0000'
	echo 'Map: base1ref_metal: gpu_ms 2.0000'
	echo 'ref_metal: gpu_ms 3.0000 frame'
	echo 'ref_metal: gpu_ms 4.0000 frame'
	echo 'ref_metal: gpu_ms 5.0000'
	echo 'Drawable size: 640x480'
	echo 'ref_metal: gpu_ms 6.0000 frame'
	echo 'ref_metal: gpu_ms 100.0000'
} > "${T:?}/same.log"
printf 'metric.gpu_frame_ms%s\n' =6 _p90=11 _p95=11 _n=3 > "${T:?}/same.want"
mkcase same "$ok_set skip=0"
gpu_same() { # <scripts directory>: says what is wrong
	_gs_l=
	while :; do
		{ [ -z "$_gs_l" ] || printf '%s\n' "$_gs_l"; cat "${T:?}/same.log"; } > "${T:?}/same1.log"
		_gs_e=
		_gs_r='frames 6.0 4.0 11.0'
		if [ -n "$_gs_l" ]; then
			_gs_e="1 gpu_ms line(s) cannot be read, the first: $_gs_l"
			_gs_r="refused: $_gs_e"
			_gs_e="quake2: $_gs_e"
		fi
		Q2H_ROOT=$1/bench
		export Q2H_ROOT
		q2h "${T:?}/same.case" adapter_metrics "${T:?}/same.case" "${T:?}/same1.log" > "${T:?}/same.out" 2> "${T:?}/same.err" || echo "exit $?" >> "${T:?}/same.err"
		unset Q2H_ROOT
		grep '^metric.gpu_frame_ms' "${T:?}/same.out" | cmp -s "${T:?}/same.want" - || { echo "the adapter's frames with the line '$_gs_l': $(tr '\n' ' ' < "${T:?}/same.out")"; return 1; }
		_gs_o=$(python3 -I "$ROOT/tests/metalfx-report-helper.py" "$1/metalfx-report" gpu-frames "${T:?}/same1.log" 2>&1) || :
		[ "$_gs_o" = "$_gs_r" ] || { echo "the report's frames with the line '$_gs_l': $_gs_o"; return 1; }
		[ "$(cat "${T:?}/same.err")" = "$_gs_e" ] || { echo "the adapter said of the line '$_gs_l': $(cat "${T:?}/same.err")"; return 1; }
		read -r _gs_l || break
	done << 'EOF'
ref_metal: gpu_ms 9.0000 frame trailing
ref_metal: gpu_ms 9.00Map: base1
ref_metal: gpu_ms nan frame
ref_metal: gpu_ms 1.2.3 frame
ref_metal: gpu_ms
al: gpu_ms 9.0000 frame
EOF
}
gpu_same "$ROOT/scripts" > "${T:?}/same.why" || bad "one reader of the gpu_ms lines: $(cat "${T:?}/same.why")"
# Two mode lines run together on one log line: q2_check_log and the metrics both
# take the first, so a case that asks for full screen passes with
# metric.fullscreen=1 (TASK267; the check took the last one, a window).
printf 'Loading library: ref_metal.dylib\n689 frames, 0.1 seconds: 6890.0 fps\nSetting mode -1: 640x480 (vid_fullscreen 1) Setting mode 4: 640x480 (vid_fullscreen 0)\nDrawable size: 640x480\n' > "${T:?}/mode.log"
mkcase mode "$ok_set fullscreen=1"
mode_same() { # <scripts directory>: says what is wrong
	Q2H_ROOT=$1/bench
	export Q2H_ROOT
	_ms_c=refused
	q2h "${T:?}/mode.case" q2_check_log "${T:?}/mode.log" 2> "${T:?}/mode.err" && _ms_c=passed
	q2h "${T:?}/mode.case" adapter_metrics "${T:?}/mode.case" "${T:?}/mode.log" > "${T:?}/mode.out" 2>&1 || :
	unset Q2H_ROOT
	grep -qx metric.fullscreen=1 "${T:?}/mode.out" || { echo "the metrics of the joined mode line: $(tr '\n' ' ' < "${T:?}/mode.out")"; return 1; }
	[ "$_ms_c" = passed ] || { echo "the log's check read the joined mode line otherwise: $(cat "${T:?}/mode.err")"; return 1; }
}
mode_same "$ROOT/scripts" > "${T:?}/same.why" || bad "one reading of the mode line: $(cat "${T:?}/same.why")"
# each mutant, "<file>@<sed>@<test>@<what the test says of it>", in a copy of the three directories
mkdir -p "${T:?}/same/scripts"
while IFS=@ read -r _mf _ms _mt _mw; do
	rm -rf "${T:?}/same/scripts/bench" "${T:?}/same/scripts/lib" "${T:?}/same/scripts/metalfx-report"
	cp -R "$REAL" "$ROOT/scripts/lib" "$ROOT/scripts/metalfx-report" "${T:?}/same/scripts/"
	sed "$_ms" "$ROOT/scripts/$_mf" > "${T:?}/same/scripts/$_mf"
	if cmp -s "$ROOT/scripts/$_mf" "${T:?}/same/scripts/$_mf"; then
		bad "the mutant '$_ms' of $_mf did not apply"
	elif "$_mt" "${T:?}/same/scripts" > "${T:?}/same.why"; then
		bad "the mutant '$_ms' of $_mf passed $_mt"
	elif ! grep -qF -- "$_mw" "${T:?}/same.why"; then
		bad "the mutant '$_ms' of $_mf was refused for another reason than '$_mw': $(cat "${T:?}/same.why")"
	else
		echo "$me: mutant ($_mf: $_ms): caught by $_mt: $(cat "${T:?}/same.why")"
	fi
done << 'EOF'
lib/gpu_ms.awk@s/gpu_ms_sum += f/gpu_ms_sum = f/@gpu_same@the adapter's frames with the line ''
lib/gpu_ms.awk@s/( frame)?\$/( frame)?/@gpu_same@the adapter's frames with the line 'ref_metal: gpu_ms 9.0000 frame trailing'
lib/gpu_ms.awk@s/!index(line, "gpu_ms")/!index(line, "ref_metal: gpu_ms ")/@gpu_same@the report's frames with the line 'ref_metal: gpu_ms': frames
bench/adapters/quake2.sh@s/if (gpu_ms_why() != "") print .*//@gpu_same@the adapter said of the line 'ref_metal: gpu_ms 9.0000 frame trailing':
metalfx-report/mfx.py@s/; exit 1 } }/ } }/@gpu_same@the report's frames with the line 'ref_metal: gpu_ms 9.0000 frame trailing': frames
bench/adapters/quake2.sh@s/{ i = index(\$0, "Setting mode ");/{ sub(".*Setting mode ", "Setting mode "); i = index($0, "Setting mode ");/@mode_same@the log's check read the joined mode line otherwise
EOF

# The engine still prints the lines the adapter reads.
fmt() { # <file> <fixed text>
	grep -qF -- "$2" "$ROOT/$1" || bad "$1 no longer prints: $2"
}
fmt src/client/cl_network.c '"%i frames, %3.1f seconds: %3.1f fps\n\n"'
fmt src/client/vid/vid.c 'Com_Printf("Loading library: %s\n", reflib_name);'
fmt src/client/refresh/metal/rm_main.c '"Metal supportsRaytracing: %s, supportsRaytracingFromRender: %s\n"'
fmt src/client/refresh/metal/rm_pure.c '"ref_metal: metal_stats: %lu frames, %lu without a drawable, "'
fmt src/client/refresh/metal/rm_pure.c '"%lu skipped, %lu failed command buffers, "'
fmt src/client/refresh/metal/common/mtl_rate.h '%s %.1f presented a second over %.2f s from %.2f s, %lu presented, '
fmt src/client/refresh/metal/common/mtl_rate.h '%lu with every present slot held, %lu without a drawable'
fmt src/client/refresh/metal/rm_main.c '"ref_metal: metal_rate:"'
fmt src/client/refresh/metal/rm_main.c 'ri.Cvar_Get("r_water_ripple", "1", CVAR_ARCHIVE);'   # the adapter's original-look
fmt src/client/refresh/metal/rm_metalfx.c '"ref_metal: metal_stats: metalfx %s: input %dx%d, output %dx%d at %d,%d, reset"'
fmt src/client/refresh/metal/rm_metalfx.c '", scaler %.3f ms"'
fmt src/client/refresh/metal/rm_metalfx.c '"ref_metal: MetalFX supportsDevice: spatial %s, temporal %s, "'
fmt src/client/refresh/metal/rmb_metalfx.m '[MTLFXTemporalScalerDescriptor supportsDevice:rmb_device]'
fmt scripts/bench/adapters/quake2-caps.m '[MTLFXTemporalScalerDescriptor supportsDevice:dev]'
fmt src/client/refresh/metal/rm_rtshadow.c '"ref_metal: rt shadows: frame %lu: %lu pixels, %lu in range, %lu traced, %lu shadowed, "'
fmt src/client/refresh/metal/rm_rtshadow.c '"%lu rays, %s ms"'
fmt src/client/refresh/metal/rm_rtao.c '"ref_metal: rt ao: frame %lu: %lu pixels, %lu traced, %lu occluded, %lu at the floor, "'
fmt src/client/refresh/metal/rm_rtao.c '"%lu up (%lu occluded), %lu rays, %lu hits, %s ms"'
fmt src/client/refresh/metal/rm_main.c 'R_Printf(PRINT_ALL, " %dx%d (vid_fullscreen %i)\n", *pwidth, *pheight, fullscreen);'
fmt src/client/refresh/metal/rm_main.c 'R_Printf(PRINT_ALL, "Setting mode %d:", mode);'
fmt src/client/vid/glimp_sdl3.c 'Com_Printf("Drawable size: %ix%i\n", viddef.width, viddef.height);'
fmt src/client/refresh/metal/rmb_device.m '"ref_metal: gpu_ms %.4f%s\n"'
fmt src/client/refresh/metal/rmb_device.m '[b.label isEqualToString:@"ref_metal frame"] ? " frame" : ""'
fmt src/client/refresh/metal/rmb_device.m 'getenv("MTL_GPU_TIME") != NULL'
fmt src/client/refresh/metal/rm_rtdir.c '"ref_metal: rt direct temporal: frame %lu: %s ms" "%s"'
fmt src/client/refresh/metal/rm_rtmodel.c '"ref_metal: rt models: frame %lu: %lu model pixels, %lu shadow rays, "'
fmt src/client/refresh/metal/rm_rtmodel.c '"%lu sky, sun and bounce rays, %.3f ms"'
fmt src/client/refresh/metal/rm_rtwater.c '"ref_metal: rt water: frame %lu: %lu pixels, %lu listed, %lu opaque water, "'
fmt src/client/refresh/metal/rm_rtwater.c '"%lu translucent water, %lu eye rays, %lu lit, %lu world, %lu sky, %lu sky box, %lu none, %s ms%s%s"'
fmt src/client/refresh/metal/rm_rtgate.c '"ref_metal: rt %s: render stage (r_rt_stage 1): %s%s"'
fmt src/client/refresh/metal/rm_rtgate.c '"ref_metal: rt %s: compute dispatch (r_rt_stage 0)"'
fmt src/client/refresh/metal/rm_rtgate.c 'return rtg_stage_line("shadows", stage, why, div, 0, buf, len);'
fmt src/client/refresh/metal/rm_rtgate.c 'return rtg_stage_line("ao", stage, why, div, 0, buf, len);'
# the lines the cases name in fallback= (FIX372)
fmt src/client/refresh/metal/rm_rtgate.c '"ref_metal: rt %s: compute dispatch (r_rt_stage 1: %s)"'
for t in "r_rt_sun adds its term to the AO's light" "the AO's denoiser runs in the compute pass" 'r_rt_temporal accumulates in the compute pass' \
	'the queries in the lighting resolve' '; r_rt_temporal reads 0 for the shadows (no history on the render stage)'; do
	fmt src/client/refresh/metal/rm_rtgate.c "\"$t"
	grep -qF -- "${t#; }" "$REAL"/cases/rtcost-5k-[ad]-all-s1.case || bad "no case names '$t'"
done
fmt src/backends/unix/signalhandler.c 'signal(SIGTERM, terminate);'
# the texts of the bench's table of GPU lines (FIX384)
fmt src/client/refresh/metal/rmb_device.m '"ref_metal: a command buffer failed: %s\n"'
fmt src/client/refresh/metal/rmb_encode.m '"ref_metal: the GPU still holds every frame slot after %ld ms, skipping a frame\n"'
fmt src/client/refresh/metal/rmb_device.m '"ref_metal: a frame is still on the GPU after %d ms, not presented\n"'

# ---- the inputs paths ---------------------------------------------------------

q2h "$REAL/cases/rt-shadows-gpu-1920x1080.case" adapter_inputs_paths HEAD > "${T:?}/paths" 2> /dev/null || bad "adapter_inputs_paths failed"
for p in Makefile src third_party scripts/pins/scenarios/rt-shadows.cfg; do
	grep -qx "$p" "${T:?}/paths" || bad "the inputs paths of rt-shadows-gpu-1920x1080 do not name $p"
done

# ---- the build, against a stand-in make -------------------------------------------

# A scratch repository with one commit (a Makefile and the world pin
# scenario), then a change to the scenario in its work tree that the build
# must not see. Git's hooks and signing are off for the commit.
G=${T:?}/repo
mkdir -p "$G/scripts/pins/scenarios"
printf 'all:\n' > "$G/Makefile"
printf 'set cl_lights 1\n' > "$G/scripts/pins/scenarios/world.cfg"
git -C "$G" init -q > /dev/null 2>&1
git -C "$G" config maintenance.auto false
git -C "$G" add Makefile scripts/pins/scenarios/world.cfg
git -C "$G" -c core.hooksPath=/dev/null -c commit.gpgsign=false -c user.name=bench -c user.email=bench@example.invalid \
	commit -q -m scratch > /dev/null
GC=$(git -C "$G" rev-parse HEAD)
printf 'set cl_lights 0\n' > "$G/scripts/pins/scenarios/world.cfg"
{
	printf 'adapter=quake2\ntargets=client game ref_metal\nbuild_flags=METAL_FAST_MATH=no\nruns=1\nmetric=fps\nabs_tol=1\nrel_tol=0\n'
	printf 'settings=%s scenario=world\n' "$ok_set"
} > "${T:?}/bld.case"
# qb <inputs id> <build dir> <targets...>: adapter_build of GC from the
# scratch repository, make logging into T/make.log, with Q2H_ROOT and the
# BLD_ENV words (NAME=value) in the environment.
BLD_ENV=
qb() {
	_qi=$1
	shift
	# shellcheck disable=SC2086 # BLD_ENV is words
	(cd "$G" && with_env MAKE_LOG="${T:?}/make.log" ${BLD_ENV:-} -- q2h "${T:?}/bld.case" with_inputs "$_qi" adapter_build "$GC" "$@")
}
# with_inputs <inputs id> <command...>: the command with BENCH_INPUTS set,
# inside q2h (sourcing the core clears it).
with_inputs() {
	BENCH_INPUTS=$1
	shift
	"$@"
}
# build_test <bench root>: says the first fault; 1 when there is one.
build_test() {
	Q2H_ROOT=$1
	export Q2H_ROOT
	E=${T:?}/builds/i-0123456789ab
	rm -rf "${T:?}/builds" "${T:?}/bd1" "${T:?}/bd2" "${T:?}/make.log" "${T:?}/make.log.env"
	BLD_ENV=
	mkdir -p "${T:?}/bd1" "${T:?}/bd2/release"
	echo old > "${T:?}/bd2/release/stale"
	# a caller whose environment would change the build
	BLD_ENV="CFLAGS=-DPOLLUTED CPPFLAGS=-DPOLLUTED LDFLAGS=-lpolluted CC=polluted-cc DEBUG=1 ASAN=1 UBSAN=1 WITH_XDG=no WITH_SYSTEMWIDE=yes MAKEFLAGS=DEBUG=1 MACOS_BUNDLE_ID=polluted.id MACOS_MIN=1.0 BENCH_Q2_JOBS=3"
	qb i-0123456789ab "${T:?}/bd1" client game ref_metal 2> "${T:?}/bld.err" || { echo "the build failed: $(cat "${T:?}/bld.err")"; return 1; }
	[ -f "$E/exported" ] && [ -f "$E/tree/Makefile" ] || { echo "no export with its exported marker in the build cache"; return 1; }
	[ ! -e "$E/tree.tar" ] || { echo "the export's tree.tar was left behind"; return 1; }
	grep -qx "commit=$GC" "$E/exported" || { echo "the exported marker does not name the commit"; return 1; }
	[ "$(cat "${T:?}/bd1/release/quake2" 2> /dev/null)" = built ] || { echo "release/ was not copied into the build directory"; return 1; }
	[ "$(cat "${T:?}/bd1/scenario.cfg" 2> /dev/null)" = 'set cl_lights 1' ] || { echo "the scenario is not the commit's own"; return 1; }
	tr '\n' ' ' < "${T:?}/make.log" > "${T:?}/make.args"
	[ "$(cat "${T:?}/make.args")" = "-C $E/tree -j3 METAL_FAST_MATH=no client game ref_metal " ] ||
		{ echo "make's arguments: $(cat "${T:?}/make.args")"; return 1; }
	for _bv in CFLAGS CPPFLAGS LDFLAGS CC DEBUG ASAN UBSAN WITH_XDG WITH_SYSTEMWIDE MAKEFLAGS MACOS_BUNDLE_ID MACOS_MIN; do
		! grep -q "^$_bv=" "${T:?}/make.log.env" || { echo "make saw the caller's $_bv"; return 1; }
	done
	# a second build of the same inputs reuses the export, replaces release/
	BLD_ENV=
	echo keep > "$E/tree/sentinel"
	: > "${T:?}/make.log"
	qb i-0123456789ab "${T:?}/bd2" client 2> "${T:?}/bld.err" || { echo "a cached build failed: $(cat "${T:?}/bld.err")"; return 1; }
	[ -f "$E/tree/sentinel" ] || { echo "a cached export was exported again"; return 1; }
	[ ! -e "${T:?}/bd2/release/stale" ] && [ -f "${T:?}/bd2/release/quake2" ] || { echo "release/ was not replaced"; return 1; }
	# an export without its marker (an interrupted one) is made again
	mkdir -p "${T:?}/builds/i-00000000000b/tree"
	echo stale > "${T:?}/builds/i-00000000000b/tree/partial"
	qb i-00000000000b "${T:?}/bd2" client 2> "${T:?}/bld.err" || { echo "the build over a partial export failed: $(cat "${T:?}/bld.err")"; return 1; }
	[ ! -e "${T:?}/builds/i-00000000000b/tree/partial" ] && [ -f "${T:?}/builds/i-00000000000b/exported" ] ||
		{ echo "a partial export was kept"; return 1; }
	# refusals, none of which runs make
	: > "${T:?}/make.log"
	! qb i-0123456789ab "${T:?}/bd2" -k 2> "${T:?}/bld.err" || { echo "a target starting with - was accepted"; return 1; }
	BLD_ENV="BENCH_Q2_BUILDS=$G/.bench-x"
	! qb i-0123456789ab "${T:?}/bd2" client 2> "${T:?}/bld.err" ||
		{ echo "a build cache inside the repository was accepted"; return 1; }
	[ ! -e "$G/.bench-x" ] || { echo "a build cache was made inside the repository"; return 1; }
	(umask 077 && mkdir -p "${T:?}/shared")
	chmod 770 "${T:?}/shared"
	BLD_ENV="BENCH_Q2_BUILDS=${T:?}/shared"
	! qb i-0123456789ab "${T:?}/bd2" client 2> "${T:?}/bld.err" ||
		{ echo "a group-writable build cache was accepted"; return 1; }
	grep -q 'writable by its group or by other users' "${T:?}/bld.err" || { echo "a group-writable cache is refused without its reason: $(cat "${T:?}/bld.err")"; return 1; }
	chmod 707 "${T:?}/shared"
	! qb i-0123456789ab "${T:?}/bd2" client 2> /dev/null ||
		{ echo "a build cache writable by others was accepted"; return 1; }
	chmod 700 "${T:?}/shared"
	BLD_ENV="BENCH_Q2_BUILDS=${T:?}/shared STUB_UID=4242424"
	! qb i-0123456789ab "${T:?}/bd2" client 2> "${T:?}/bld.err" ||
		{ echo "a build cache owned by another user was accepted"; return 1; }
	grep -q 'not owned by this user' "${T:?}/bld.err" || { echo "another user's cache is refused without its reason: $(cat "${T:?}/bld.err")"; return 1; }
	[ ! -s "${T:?}/make.log" ] || { echo "make ran for a refused build: $(tr '\n' ' ' < "${T:?}/make.log")"; return 1; }
	BLD_ENV="BENCH_Q2_BUILDS=${T:?}/shared"
	qb i-0123456789ab "${T:?}/bd2" client 2> "${T:?}/bld.err" ||
		{ echo "a private build cache was refused: $(cat "${T:?}/bld.err")"; return 1; }
}
bundle_build_test() { # <bench root>: says the first fault; 1 when there is one
	Q2H_ROOT=$1
	export Q2H_ROOT
	rm -rf "${T:?}/bb1" "${T:?}/bb2" "${T:?}/builds/i-0123456789cd"
	mkdir -p "${T:?}/bb1" "${T:?}/bb2"
	{
		printf 'adapter=quake2\ntargets=client game ref_metal macos-app\nruns=1\nmetric=fps\nabs_tol=1\nrel_tol=0\n'
		printf 'settings=%s bundle=1 fullscreen=1\n' "$ok_set"
	} > "${T:?}/bbl.case"
	(cd "$G" && with_env MAKE_LOG="${T:?}/make.log" -- q2h "${T:?}/bbl.case" with_inputs i-0123456789cd adapter_build "$GC" "${T:?}/bb1" client game ref_metal macos-app) 2> "${T:?}/bld.err" ||
		{ echo "the bundle build failed: $(cat "${T:?}/bld.err")"; return 1; }
	[ "$(cat "${T:?}/bb1/Quake2.app/Contents/MacOS/quake2" 2> /dev/null)" = bundled ] || { echo "Quake2.app was not copied into the build directory"; return 1; }
	# a revision before TASK394 names it Quake2.app
	rm -rf "${T:?}/builds/i-0123456789cd"
	(cd "$G" && with_env MAKE_LOG="${T:?}/make.log" OLD_BUNDLE=Quake2 -- q2h "${T:?}/bbl.case" with_inputs i-0123456789cd adapter_build "$GC" "${T:?}/bb1" client game ref_metal macos-app) 2> "${T:?}/bld.err" ||
		{ echo "the build of an older revision's bundle failed: $(cat "${T:?}/bld.err")"; return 1; }
	[ "$(cat "${T:?}/bb1/Quake2.app/Contents/MacOS/quake2" 2> /dev/null)" = bundledQuake2 ] || { echo "an older revision's Quake2.app was not copied"; return 1; }
	# the targets without macos-app build no bundle, and bundle=1 is refused
	rm -rf "${T:?}/builds/i-0123456789ce"
	if (cd "$G" && with_env MAKE_LOG="${T:?}/make.log" -- q2h "${T:?}/bbl.case" with_inputs i-0123456789ce adapter_build "$GC" "${T:?}/bb2" client game ref_metal) 2> "${T:?}/bld.err"; then
		echo "bundle=1 with targets that build no bundle was accepted"
		return 1
	fi
	grep -q 'the build made no build/release/Portmanbeau Quake II.app' "${T:?}/bld.err" || { echo "the missing bundle is not said: $(cat "${T:?}/bld.err")"; return 1; }
}
bundle_build_test "$REAL" > "${T:?}/bbuild.why" || bad "the bundle build: $(cat "${T:?}/bbuild.why")"
unset Q2H_ROOT
build_test "$REAL" > "${T:?}/build.why" || bad "the build: $(cat "${T:?}/build.why")"
unset Q2H_ROOT

# ---- compare and the pre. lines (FIX363) -------------------------------------------

# A store with one set of two runs for each side of a comparison, written here
# as baseline put writes it. The two commits differ in the Makefile, so they
# have two inputs ids; the case's adapter is the real one.
printf 'all: x\n' > "$G/Makefile"
git -C "$G" add Makefile
git -C "$G" -c core.hooksPath=/dev/null -c commit.gpgsign=false -c user.name=bench -c user.email=bench@example.invalid \
	commit -q -m second > /dev/null
GC2=$(git -C "$G" rev-parse HEAD)
mkcase cmp "$ok_set"
cmp_side() { # <bench root> <commit> <pre lines of run 1> <pre lines of run 2>: the live set of the case at the commit
	_cs=${T:?}/cstore/$(sh "$1/bench.sh" host | sed -n 1p)/$(sh "$1/bench.sh" inputs "$2" "${T:?}/cmp.case")/cmp/$(sh "$1/bench.sh" case "${T:?}/cmp.case" | sed -n '1s/.* hash=//p')/set-1
	rm -rf "${_cs:?}"
	mkdir -p "$_cs"
	for _ck in 1 2; do
		{
			printf 'quiet=yes\nsnap.source=system\nfreq.source=system\npre.renderer=metal\n'
			# shellcheck disable=SC2086 # the lines are words
			printf '%s\n' $3
			printf 'metric.fps=100\n'
		} > "$_cs/r-20260101T000000Z-7-$_ck.run"
		shift
	done
}
cmp_notes() { # <bench root> <the note lines wanted, or nothing>: compare of the two sides prints exactly these on its standard output, and nothing on its standard error
	sh "$1/bench.sh" compare "${T:?}/cmp.case" --before "$GC" --after "$GC2" > "${T:?}/cmp.out" 2> "${T:?}/cmp.err" || { echo "compare failed: $(cat "${T:?}/cmp.out" "${T:?}/cmp.err")"; return 1; }
	[ ! -s "${T:?}/cmp.err" ] || { echo "compare wrote on its standard error: $(cat "${T:?}/cmp.err")"; return 1; }
	grep -q '^fps  *after  *2  *100 ' "${T:?}/cmp.out" || { echo "compare read no runs: $(cat "${T:?}/cmp.out")"; return 1; }
	[ "$(grep '^note=' "${T:?}/cmp.out" || true)" = "$2" ]
}
compare_test() { # <bench root>: says the first fault; 1 when there is one
	(
		cd "$G"
		BENCH_STORE=${T:?}/cstore
		export BENCH_STORE
		_cd='note=the two sides differ in pre.'
		_c14='pre.metallib_target=14.0'
		_c27='pre.metallib_target=27.2'
		# the equal sides first: a note for what is equal would also fail each case below
		cmp_side "$1" "$GC" "$_c27" "$_c27"
		cmp_side "$1" "$GC2" "$_c27" "$_c27"
		cmp_notes "$1" '' || { echo "equal sides are said to differ: $(cat "${T:?}/cmp.out")"; exit 1; }
		cmp_side "$1" "$GC2" "$_c14" "$_c14"
		cmp_notes "$1" "${_cd}metallib_target: before=27.2 after=14.0" || { echo "two targets are not said: $(cat "${T:?}/cmp.out")"; exit 1; }
		cmp_side "$1" "$GC2" "$_c27" "$_c27"
		# a side measured before the line existed
		cmp_side "$1" "$GC" '' ''
		cmp_notes "$1" "${_cd}metallib_target: before=none after=27.2" || { echo "a side without the line is not said: $(cat "${T:?}/cmp.out")"; exit 1; }
		cmp_side "$1" "$GC" "$_c27" "$_c27"
		cmp_side "$1" "$GC2" '' ''
		cmp_notes "$1" "${_cd}metallib_target: before=27.2 after=none" || { echo "an after side without the line is not said: $(cat "${T:?}/cmp.out")"; exit 1; }
		# one run of a side is enough, and every line is compared
		cmp_side "$1" "$GC2" "$_c27 pre.game_mode=on" "$_c14 pre.game_mode=on"
		cmp_side "$1" "$GC" "$_c27 pre.game_mode=off" "$_c27 pre.game_mode=on"
		cmp_notes "$1" "${_cd}game_mode: before=off,on after=on
${_cd}metallib_target: before=27.2 after=14.0,27.2" || { echo "a set with two values is not said: $(cat "${T:?}/cmp.out")"; exit 1; }
	)
}
compare_test "$REAL" > "${T:?}/cmp.why" || bad "compare: $(cat "${T:?}/cmp.why")"

# ---- scripts/bench/presets.sh (TASK354) ----------------------------------------------

# presets.sh in the scratch repository, beside the real bench.sh, with three
# cases a, b and c of an adapter of its own: PS_BAD names the case it refuses.
{
	printf '#!/bin/sh\n'
	printf 'printf "%%s\\n" cpu.busy=5 gpu.device=0 gpu.renderer=0 gpu.tiler=0 gpu.mem=1 load=1 mem.free=80 swap.used=0 thermal=none perf=none lowpower=0\n'
} > "${T:?}/bin/ps-snap"
printf '#!/bin/sh\ncase $1 in dump) echo "dump.gpu=100 1000:100" ;; *) echo freq.gpu.mhz=1000 ;; esac\n' > "${T:?}/bin/ps-freq"
chmod +x "${T:?}/bin/ps-snap" "${T:?}/bin/ps-freq"
cat > "${T:?}/ps-adapter" << 'EOF'
adapter_preflight() { echo pre.ps=ok; }
adapter_build() { :; }
adapter_run() { [ "$BENCH_CASE_NAME" != "preset-5k-${PS_BAD:-}" ] || { echo "ps: not what the case asked for" >&2; return 1; }; }
adapter_metrics() {
	set -- 100:40 50:50 80:45
	shift $((BENCH_RUN_INDEX - 1))
	printf 'metric.fps=%s\nmetric.presented_rate=%s\nmetric.drawable_w=5120\nmetric.drawable_h=2880\n' "${1%:*}" "${1#*:}"
}
EOF
ps_run() { # <args...>: presets.sh, from another directory
	(cd / && BENCH_STATE=${T:?}/ps-state BENCH_STORE=${T:?}/ps-store BENCH_LOCK_WAIT=60 BENCH_SNAP_READER=${T:?}/bin/ps-snap \
		BENCH_FREQ_PROBE=${T:?}/bin/ps-freq "$G/scripts/bench/presets.sh" "$@") > "${T:?}/ps.out" 2> "${T:?}/ps.err" < /dev/null
}
ps_row() { # <case>: its row of the table, blanks squeezed
	awk -v c="$1" '$1 == c { $1 = $1; print }' "${T:?}/ps.out"
}
presets_test() { # <bench root>: says the first fault; 1 when there is one
	rm -rf "$G/scripts/bench" "${T:?}/ps-state" "${T:?}/ps-store"
	cp -R "$1" "$G/scripts/bench"
	rm -f "$G"/scripts/bench/cases/*.case
	cp "${T:?}/ps-adapter" "$G/scripts/bench/adapters/ps.sh"
	for _pc in a b c; do
		printf 'adapter=ps\nruns=3\nmetric=fps\nabs_tol=1\nrel_tol=0\nprewarm=0\ngate_hold=0\n' > "$G/scripts/bench/cases/preset-5k-$_pc.case"
	done
	_pw='100 50 80 12.50 45 5120x2880 1000'
	_ps=0; ps_run HEAD a || _ps=$?
	[ "$_ps" -eq 2 ] && grep -q 'whole screen' "${T:?}/ps.err" || { echo "without --take-screen: status $_ps: $(cat "${T:?}/ps.err")"; return 1; }
	_ps=0; ps_run --take-screen HEAD a zzq || _ps=$?
	[ "$_ps" -eq 2 ] || { echo "a case that is not there: status $_ps"; return 1; }
	[ ! -e "${T:?}/ps-state" ] && [ ! -e "${T:?}/ps-store" ] || { echo "a usage error ran something"; return 1; }
	_ps=0; with_env PS_BAD=b -- ps_run --take-screen HEAD || _ps=$?
	[ "$_ps" -eq 3 ] || { echo "a refused case: status $_ps, not 3: $(cat "${T:?}/ps.err")"; return 1; }
	grep -q '^presets: stopped at the case b: ' "${T:?}/ps.err" || { echo "the refused case is not named: $(cat "${T:?}/ps.err")"; return 1; }
	[ "$(ps_row a)" = "a $_pw" ] && [ -z "$(ps_row c)" ] || { echo "the table up to the refused case: $(cat "${T:?}/ps.out")"; return 1; }
	_ps=0; ps_run --take-screen HEAD || _ps=$?
	[ "$_ps" -eq 0 ] || { echo "the rest of the set: status $_ps: $(cat "${T:?}/ps.err")"; return 1; }
	for _pc in a b c; do
		[ "$(ps_row "$_pc")" = "$_pc $_pw" ] || { echo "the table: $(cat "${T:?}/ps.out")"; return 1; }
	done
	[ "$(grep -c ' granted label=presets ' "${T:?}/ps-state/lock.log")" -eq 2 ] && [ "$(grep -c ' granted ' "${T:?}/ps-state/lock.log")" -eq 2 ] ||
		{ echo "not one hold for each run of the script: $(cat "${T:?}/ps-state/lock.log")"; return 1; }
	ps_run --take-screen HEAD c && [ -z "$(ps_row a)" ] && [ "$(ps_row c)" = "c $_pw" ] || { echo "a named case: $(cat "${T:?}/ps.out" "${T:?}/ps.err")"; return 1; }
}
presets_test "$REAL" > "${T:?}/ps.why" || bad "presets.sh: $(cat "${T:?}/ps.why")"

# ---- the mutants ----------------------------------------------------------------

M=${T:?}/mutant
mkdir -p "$M"
cp -R "$REAL/." "$M/"
cp "$ROOT/scripts/pins.sh" "${T:?}/pins.sh" # where the mutants' adapter looks for the judge (FIX372)
sed 's/q2_check_requires "$_qp_caps" || _qp_bad=1/q2_check_requires "$_qp_caps" || true/' "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
	bad "the mutant did not apply"
elif e2e_refusal "$M" > /dev/null 2>&1; then
	bad "the mutant (the requires check dropped) passed the refusal test"
fi
# the build mutants: <sed expression>|<what it drops>
for mu in 's/^adapter_build() {$/adapter_build() { return 0/|adapter_build returning at once' \
	's/q2_private_dir "\$_qu"/true "$_qu"/|the build cache privacy check dropped' \
	's/bench_bounded 3600 env \$_qb_u make/bench_bounded 3600 make/|the build environment not cleared'; do
	sed "${mu%%|*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the build mutant (${mu#*|}) did not apply"
	elif build_test "$M" > /dev/null 2>&1; then
		bad "the mutant (${mu#*|}) passed the build test"
	fi
done
# the pre-warm mutants (TASK166): display sync left as the case has it, and
# seconds= not cut to the time left
for mu in 's/w\[i\] = "vsync=0"/w[i] = w[i]/|display sync kept' \
	's/ _qw_s=\$4$/ :/|seconds= not cut'; do
	sed "${mu%%|*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the pre-warm mutant (${mu#*|}) did not apply"
	elif prewarm_test "$M" > /dev/null 2>&1; then
		bad "the mutant (${mu#*|}) passed the pre-warm test"
	else
		echo "$me: mutant (${mu#*|}): caught by the pre-warm test"
	fi
done
# the pass-line mutants: the parser back to the 18-field shadows line only (TASK126) or the 25-field AO line only
# (TASK126 slice 6, r_rt_ao_scale's default traces at divisor 2), or without TASK246's rejected field, must lose
# a line of the synthetic log and so fail the metrics test
for mu in 's/fits(n, 18)/n == 18/@the divisor-2 shadows line dropped' \
	's/fits(n, 25)/n == 25/@the divisor-2 AO line dropped' \
	's/return n == e || (f\[e + 1\] == "rejected" \&\& (n == e + 6 || n == e + 4))/return n == e/@the lines with RT7 rejections dropped' \
	's/return n == e || (f\[e + 1\]/return n == b || (f[e + 1]/@the traced-only lines dropped'; do
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the pass-line mutant (${mu#*@}) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	L=${T:?}/metrics.log
	q2h "${T:?}/m.case" adapter_metrics "${T:?}/m.case" "$L" > "${T:?}/mut.out" 2> /dev/null || true
	if cmp -s "${T:?}/m.want" "${T:?}/mut.out"; then
		bad "the mutant (${mu#*@}) passed the metrics test"
	else
		echo "$me: mutant (${mu#*@}): caught by the metrics test"
	fi
	unset Q2H_ROOT
done
# the frame mutants (TASK243; the sum itself is gpu_ms.awk's, whose mutants are above): the
# frames after the timedemo line counted, skip= ignored, p95 as p90, the render
# stage line read as compute, and skip= ignored for the model pass, must each change the
# synthetic log's metrics
for mu in 's/!td \&\& (g = gpu_ms_frame/(g = gpu_ms_frame/@the frames after the timedemo line counted' \
	's/++gf > skip + 0/++gf > 0/@skip= ignored for the frames' \
	's/int((19 \* n + 19) \/ 20)/int((9 * n + 9) \/ 10)/@p95 as p90' \
	's/{ sts = 1 }/{ sts = 0 }/@the render stage line read as the compute dispatch' \
	's/++rm > skip + 0 \&\& //@skip= ignored for the model pass'; do
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the frame mutant (${mu#*@}) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	q2h "${T:?}/g.case" adapter_metrics "${T:?}/g.case" "${T:?}/gpu.log" > "${T:?}/mut.out" 2> /dev/null || true
	if cmp -s "${T:?}/g.want" "${T:?}/mut.out"; then
		bad "the mutant (${mu#*@}) passed the frame metrics test"
	else
		echo "$me: mutant (${mu#*@}): caught by the frame metrics test"
	fi
	unset Q2H_ROOT
done
# the refusal mutants (FIX248): the timedemo refusal dropped, the demo hash not compared. Each is
# run through the cases above that want the refusal.
for mu in 's/\[ "\${2:-}" != prewarm \] \&\& \[ "\$(q2_word pace)" != own \] \&\&/false \&\&/@the timedemo refusal dropped' \
	's/{ exit } # past the TERM/{ next }/@the TERM line passed over' \
	's/\[ "\${_ql_dr%x\*}" -lt .*; then$/false; then/@the drawable size not compared' \
	's/\[ "\$_ql_td" -lt "\$_ql_n" \]/false/@the frames of the demo not compared' \
	's/^	1\.fps | 1\.presented_rate | 1\.td_seconds)$/	none)/@a frame rate taken with the aid' \
	's/\[ -z "\$_qr_want" \] || \[ "\$_qr_h" != "\$_qr_want" \]/false/@the demo hash not compared'; do
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the refusal mutant (${mu#*@}) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	_mc=0
	case $mu in
	*TERM*)
		_mrc=0
		run_fake "${T:?}/tdrun.case" FAKE_TD=late > /dev/null 2>&1 || _mrc=$?
		[ "$_mrc" -ne 0 ] || _mc=1
		;;
	*_ql_td*)
		_mrc=0
		printf 'Loading library: ref_metal.dylib\n543 frames, 57.8 seconds: 9.4 fps\n' > "${T:?}/td.log"
		q2h "${T:?}/tdlen.case" q2_check_log "${T:?}/td.log" 2> /dev/null || _mrc=$?
		[ "$_mrc" -ne 0 ] || _mc=1
		;;
	*'the aid'*) aid_test > /dev/null || _mc=1 ;;
	*drawable*)
		_mrc=0
		mkcase fsrun 'renderer=metal size=2560x1440 vsync=0 seconds=1 pace=own fullscreen=1 hidpi=1'
		run_fake "${T:?}/fsrun.case" FAKE_FS=1 FAKE_DRAW=1280x960 > /dev/null 2>&1 || _mrc=$?
		[ "$_mrc" -ne 0 ] || _mc=1
		;;
	*timedemo*)
		_mrc=0
		run_fake "${T:?}/tdrun.case" > /dev/null 2>&1 || _mrc=$?
		[ "$_mrc" -ne 0 ] || _mc=1
		;;
	*)
		_mrc=0
		run_fake "${T:?}/swaprun.case" BENCH_Q2_DEMOS="${T:?}/demos" SWAP_DEMO=1 > /dev/null 2>&1 || _mrc=$?
		printf 'a demo' > "${T:?}/demos/water.dm2"
		[ "$_mrc" -ne 0 ] || _mc=1
		;;
	esac
	unset Q2H_ROOT
	if [ "$_mc" -eq 1 ]; then
		echo "$me: mutant (${mu#*@}): caught by the refusal cases"
	else
		bad "the mutant (${mu#*@}) passed the refusal cases"
	fi
done
# the demo mutants (FIX107), <sed>@<what>@<the fault demo_test must say>
for mu in 's/if (ended) print "ended"$/if (0) print "ended"/@a demo that ended is not refused@ended, own: refused without' \
	's/else if (!up) print "none"/else if (0) print "none"/@no sign of a game is not refused@no-game, own: accepted' \
	's/(\/^ERROR: \/ || /(/@an error block not refused@broken, own: refused without' \
	's/ || \/Couldn\.t open demos\\\/\/)/)/@a joined line not read@missing-joined, own: accepted' \
	's/{ t = 1; next } # the TERM/{ next } # the TERM/@the TERM line passed over for the demo@playing, own: refused' \
	's/if (f || own != "own") exit/if (f) exit/@a timedemo asked to play on@ended, timedemo: refused' \
	's/\[ "\${2:-}" = prewarm \] || q2_check_demo/q2_check_demo/@a pre-warm piece asked@ended, own: refused'; do
	_mr=${mu#*@}
	_mw=${_mr#*@}
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the demo mutant (${_mr%%@*}) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	if demo_test > "${T:?}/mut.why" || ! grep -qF "$_mw" "${T:?}/mut.why"; then
		bad "the demo mutant (${_mr%%@*}) was not caught with '$_mw': $(cat "${T:?}/mut.why")"
	else
		echo "$me: mutant (${_mr%%@*}): caught by the demo cases ($_mw)"
	fi
	unset Q2H_ROOT
done
# the judge mutants (FIX372), <sed>@<what>@<the fault the tests must say>: the call dropped, the line passed
# over, every log without a scenario passed, fallback= not read, read as one line, today's scenario in
# the place of the commit's, a pre-warm piece judged, or taken for a timed run, and a judge that gives no
# verdict believed
for mu in 's/ || q2_judge_log "\$1" "\${3:-}" || return 1$/ || :/@the judge not called@a sun that is not drawn: accepted' \
	"s/^	'3 pins: '?\*) q2_say/	'3 pins: '?*) return 0; q2_say/@a refusal passed over@a sun that is not drawn: accepted" \
	's/^		_qj_s=.*no-scenario.cfg$/		return 0/@a case without a scenario not judged@the same without a scenario: accepted' \
	's/set -- \$(bench_case_get fallback)/set --/@fallback= not read@the lines the case names: refused' \
	"s/IFS='|'/IFS=/@two lines read as one@the lines the case names: refused" \
	's/_qj_s=\$2\/scenario.cfg/_qj_s=$ROOT\/scripts\/pins\/scenarios\/rt-sun.cfg/@the scenario of today@names: accepted' \
	's/\[ "\${2:-}" = prewarm \] || q2_judge_log/q2_judge_log/@a pre-warm piece judged@a pre-warm piece was judged' \
	's/"\$_qr_log" "\$_qr_kind"/"$_qr_log" "$4"/@the kind of run lost@a pre-warm piece was judged' \
	"s/'0 pins: the log is accepted')/[!3]*)/@no verdict believed@a judge that is 'missing': accepted" \
	"s/'0 pins: the log is accepted')/0*)/@the status alone believed@a judge that is ':': accepted"; do
	_mr=${mu#*@}
	_mw=${_mr#*@}
	rm -rf "${M:?}"
	cp -R "$REAL" "$M"
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the judge mutant (${_mr%%@*}) did not apply"
		continue
	fi
	case $mu in
	*believed*)
		rm -rf "${T:?}/broken/bench"
		cp -R "$M" "${T:?}/broken/bench"
		judge_broken "${T:?}/broken/bench" > "${T:?}/mut.why" 2>&1 && _mc=0 || _mc=1
		;;
	*) judge_test "$M" > "${T:?}/mut.why" 2>&1 && _mc=0 || _mc=1 ;;
	esac
	unset Q2H_ROOT
	if [ "$_mc" -eq 0 ] || ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the judge mutant (${_mr%%@*}) was not caught with '$_mw': $(cat "${T:?}/mut.why")"
	else
		echo "$me: mutant (${_mr%%@*}): caught by the judge tests ($_mw)"
	fi
done
# the GPU-line mutants (FIX384), <sed>@<what>@<the fault the tests must say>: the table empty, a
# pre-warm piece refused too, one text's first word changed, and the match a regex on a text with a .
for mu in 's/printf .%s\\n. "\$_ql_tab" | grep -F -f -/: | grep -F -f -/@the table empty@GPU line 1: accepted' \
	's/^	if \[ "\${2:-}" != prewarm \]; then$/	if :; then/@a pre-warm piece refused too@a pre-warm piece was refused' \
	"s/grep -F -f - -m1/grep -f - -m1/;s/printf '%s\\\\n' \"\\\$_qt\"\$/&|sed 's|failed|f.iled|'/@a regex on a text with a dot@a decoy: refused"; do
	_mr=${mu#*@}
	_mw=${_mr#*@}
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the GPU-line mutant (${_mr%%@*}) did not apply"
		continue
	fi
	gpu_test "$M" > "${T:?}/mut.why" 2>&1 && _mc=0 || _mc=1
	unset Q2H_ROOT
	if [ "$_mc" -eq 0 ] || ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the GPU-line mutant (${_mr%%@*}) was not caught with '$_mw': $(cat "${T:?}/mut.why")"
	else
		echo "$me: mutant (${_mr%%@*}): caught by the GPU-line tests ($_mw)"
	fi
done
# the table's own mutants (FIX388), <awk program over pins.sh>@<what>: the table is the refuse rows of
# fallback_may in pins.sh, so a fourth GPU row that says no verdict, and a table whose rows all say ok, must
# leave the bench refusing every timed run, not accepting a line pins accepts
cp "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"
for mu in '/^fallback_may=/ { print; print "ref_metal: a frame is lost|about the GPU"; next } { print }@a fourth GPU row with no timing verdict@timing-refusals gave no GPU lines' \
	'{ sub(/\|refuse/, "|ok"); print }@every row ok, none refuse@timing-refusals gave no GPU lines' \
	'{ sub(/^ref_metal: a frame is still/, "refmetal: a frame is still"); print }@a first word changed@GPU line 3: accepted'; do
	_mr=${mu#*@}
	_mw=${_mr#*@}
	awk "${mu%%@*}" "$ROOT/scripts/pins.sh" > "${T:?}/pins.sh"
	if cmp -s "$ROOT/scripts/pins.sh" "${T:?}/pins.sh"; then
		bad "the table mutant (${_mr%%@*}) did not apply"
		continue
	fi
	gpu_test "$M" > "${T:?}/mut.why" 2>&1 && _mc=0 || _mc=1
	unset Q2H_ROOT
	if [ "$_mc" -eq 0 ] || ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the table mutant (${_mr%%@*}) was not caught with '$_mw': $(cat "${T:?}/mut.why")"
	else
		echo "$me: mutant (${_mr%%@*}): caught by the GPU-line tests ($_mw)"
	fi
done
cp "$ROOT/scripts/pins.sh" "${T:?}/pins.sh"
# the split mutants (TASK265): every frame counted as lit, and the line read as
# naming the next or the previous frame, and a shadow line after the timedemo
# line counted, must each change the split's metrics
for mu in 's/(lit\[k\] ? "\/gpu_frame_ms_lit" : "\/gpu_frame_ms_unlit")/"\/gpu_frame_ms_lit"/@every frame counted as lit' \
	's/lit\[gf\] = 1/lit[gf + 1] = 1/@the shadow line read as naming the next frame' \
	's/lit\[gf\] = 1/lit[gf - 1] = 1/@the shadow line read as naming the previous frame' \
	's/!td \&\& fits(n, 18)/fits(n, 18)/@a shadow line after the timedemo line counted'; do
	sed "${mu%%@*}" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the split mutant (${mu#*@}) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	q2h "${T:?}/sp.case" adapter_metrics "${T:?}/sp.case" "${T:?}/split.log" 2> /dev/null | grep '^metric.gpu_frame_ms_\(un\)\{0,1\}lit' > "${T:?}/mut.out" || true
	if cmp -s "${T:?}/sp.want" "${T:?}/mut.out"; then
		bad "the mutant (${mu#*@}) passed the split metrics test"
	else
		echo "$me: mutant (${mu#*@}): caught by the split metrics test"
	fi
	unset Q2H_ROOT
done
# the bundle mutants (TASK247), <sed>@<what>@<the fault the tests must say>:
# the bundle's engine not run, Game Mode read as on whatever the log says,
# a log that says only "paused" read as off, the bundle's saved
# configuration kept, the bundle not copied by the build, a second verdict
# appended (not replacing the first), no verdict recorded empty, a log that
# failed read for the lines it printed first, and a case
# without bundle=1 given a Game Mode line
_bs='' _bw=bundle_build_test # (which the real run calls itself)
for mu in 's/_qr_bin=\$_qr_home\/quake2/_qr_bin=$_qr_d\/release\/quake2/@the bundle engine not run@the engine was not the bundle'"'"'s' \
	's/^[[:space:]]*echo off$/echo on/@an off log read as on@a log with the status off is not off' \
	's/^[[:space:]]*echo unknown$/echo on/@an unknown log read as on@a log with only '"'"'paused'"'"' is not unknown' \
	"s/-e 'game mode status is now off'/-e 'game mode status is now'/@a paused log read as off@a log with only 'paused' is not unknown" \
	's/rm -f "\${_qr_home:?}\/baseq2\/config.cfg"/true/@the saved configuration kept@the bundle'"'"'s saved configuration was kept' \
	's/cp -R "\$_qb_a" "\$_qb_d\/Quake2.app"/true/@the bundle not copied@Quake2.app was not copied into the build directory' \
	's/grep -v .\^pre\\\.\$1=./cat/@a second verdict appended@more than one pre.game_mode line' \
	'/case \$_qg_v in on/d@no verdict recorded empty@an empty verdict is not recorded as unknown' \
	'/q2_gamepolicyd_log "\$1" "\$2" > "\$_qg_f" 2> \/dev\/null || {/{N;N;N;s/ || {.*}$//;}@a failed log read for its lines@a log that failed after an on line is not unknown' \
	's/\[ "\$_qr_gm" = on \]/:/@game_mode=1 not held@a game_mode=1 run was accepted with pre.game_mode=off' \
	's/\[ "\$_qr_gm" = on \]/[ "$_qr_gm" != off ]/@an unknown Game Mode held as on@a game_mode=1 run was accepted with pre.game_mode=unknown' \
	's/\[ "\$_qr_kind" = prewarm \] || \[ "\$(q2_word game_mode)" != 1 \]/[ "$(q2_word game_mode)" != 1 ]/@a pre-warm piece held to Game Mode@a pre-warm piece was asked for Game Mode' \
	's/ || \[ "\$(q2_word game_mode)" != 1 \]//@every bundle case held to Game Mode@a bundle run failed' \
	'/_qr_run:?/{n;s/if \[ "\$(q2_word bundle)" = 1 \]/if true/;}@the Game Mode line in every case@a case without bundle=1 recorded a Game Mode line'; do
	_me=${mu%%@*}
	_mr=${mu#*@}
	_ml=${_mr%%@*}
	_mw=${_mr#*@}
	sed "$_me" "$REAL/adapters/quake2.sh" > "$M/adapters/quake2.sh"
	if cmp -s "$REAL/adapters/quake2.sh" "$M/adapters/quake2.sh"; then
		bad "the bundle mutant ($_ml) did not apply"
		continue
	fi
	Q2H_ROOT=$M
	export Q2H_ROOT
	_mc=0
	# the part that has the fault, first and alone (PERF8): when it refuses the mutant with that fault,
	# the whole does. Any other answer, and every test is run, so a mutant is judged by all of them
	case $_mw in
	'Quake2.app was not copied'*) _mp="bundle_build_test $M" ;;
	'more than one pre.'* | 'an empty verdict'* | 'a log that failed after'*) _mp=bt_record ;;
	'a case without bundle=1'*) _mp=bt_without ;;
	'a game_mode=1 run was accepted'* | 'a pre-warm piece was asked'*) _mp=bt_held ;;
	*) _mp=bt_status ;;
	esac
	# one mutant of each part is judged by bundle_test alone, with no part first: the others cannot see
	# that bundle_test, which judges the real adapter, lost the part (after the loop: each part has one)
	case $_ml in
	'an off log read as on' | 'a second verdict appended' | 'the Game Mode line in every case' | 'game_mode=1 not held')
		_bw="$_bw $_mp"
		_mp=:
		;;
	*) _bs="$_bs ${_mp%% *}" ;;
	esac
	# run inside the check's own temp directory: a mutated quoting that
	# redirects to a literal name (FIX385) writes there, not into the checkout
	# shellcheck disable=SC2086 # a function and its argument
	if (cd "${T:?}" && $_mp) > "${T:?}/mut.why" 2>&1 || ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		(cd "${T:?}" && bundle_test) > "${T:?}/mut.why" 2>&1 || _mc=1
		(cd "${T:?}" && bundle_build_test "$M") >> "${T:?}/mut.why" 2>&1 || _mc=1
	else
		_mc=1
	fi
	if [ "$_mc" -eq 0 ]; then
		bad "the mutant ($_ml) passed the bundle tests"
	elif ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the mutant ($_ml) was caught without saying '$_mw': $(tr '\n' ' ' < "${T:?}/mut.why")"
	else
		echo "$me: mutant ($_ml): caught by the bundle tests ($_mw)"
	fi
	unset Q2H_ROOT
done
for _mp in $_bs; do
	case " $_bw " in *" $_mp "*) ;; *) bad "no bundle mutant of $_mp is judged by the whole bundle_test" ;; esac
done
# the library mutants (FIX363), <file under scripts/bench>@<sed>@<what>@<the
# fault the tests must say>: release/'s library read for a bundle run,
# another library than the renderer's, the magic not asked, a short file read, the
# words read as bytes 8 and 10, the line appended to an earlier one; and in
# compare: the notes not printed, printed on the standard error, a note for
# equal sides, a run without the line passed over, the before side's names not
# read, only a set's first run read
for mu in 'adapters/quake2.sh@s/q2_metallib_target "\$_qr_home"/q2_metallib_target "$_qr_d\/release"/@the library of release read for the bundle@library is not 14.0' \
	'adapters/quake2.sh@s/ref_\$(q2_word renderer)\.metallib/ref_other.metallib/@another library than the renderer has@library is not 14.0' \
	'adapters/quake2.sh@s/ \&\& b\[1\] == 77//@the magic not asked@no Metal library is not unknown' \
	'adapters/quake2.sh@s/n == 16 \&\& //@a short library read@cut short is not unknown' \
	'adapters/quake2.sh@s/b\[13\] + 256 \* b\[14\]/b[9] + 256 * b[10]/@another word read@library is not 14.0' \
	'adapters/quake2.sh@s/grep -v .\^pre\\\.\$1=./cat/@the line appended@did not replace the first' \
	'bench.sh@s/^	pre_differ "\$_cp_bd" "\$_cp_ad"$/	:/@the notes not printed@two targets are not said' \
	'bench.sh@s/^	pre_differ "\$_cp_bd" "\$_cp_ad"$/& >\&2/@the notes on the standard error@compare wrote on its standard error' \
	'bench.sh@s/\[ "\$_pd_b" = "\$_pd_a" \] || //@a note for equal sides@equal sides are said to differ' \
	'bench.sh@s/printf .%s\\n. "\${_po_v:-none}"/[ -z "$_po_v" ] || echo "$_po_v"/@a run without the line passed over@a side without the line is not said' \
	'bench.sh@s/pre_names "\$1" "\$2"/pre_names "$2"/@the names of one side read@an after side without the line is not said' \
	'bench.sh@s/^	bench_store_runs "\$2" | while/	bench_store_runs "$2" | head -n 1 | while/@only the first run read@a set with two values is not said'; do
	_mf=${mu%%@*}
	_mr=${mu#*@}
	_me=${_mr%%@*}
	_mr=${_mr#*@}
	_ml=${_mr%%@*}
	_mw=${_mr#*@}
	rm -rf "${M:?}"
	cp -R "$REAL" "$M"
	sed "$_me" "$REAL/$_mf" > "$M/$_mf"
	if cmp -s "$REAL/$_mf" "$M/$_mf"; then
		bad "the library mutant ($_ml) did not apply"
		continue
	fi
	_mc=0
	case $_mf in
	bench.sh) compare_test "$M" > "${T:?}/mut.why" 2>&1 || _mc=1 ;;
	*)
		Q2H_ROOT=$M
		export Q2H_ROOT
		lib_test > "${T:?}/mut.why" 2>&1 || _mc=1
		unset Q2H_ROOT
		;;
	esac
	if [ "$_mc" -eq 0 ]; then
		bad "the mutant ($_ml) passed the library tests"
	elif ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the mutant ($_ml) was caught without saying '$_mw': $(tr '\n' ' ' < "${T:?}/mut.why")"
	else
		echo "$me: mutant ($_ml): caught by the library tests ($_mw)"
	fi
done
# the presets.sh mutants (TASK354), <sed>@<what>@<the fault the tests must say>: the word not asked for, a case
# that is not there found after the lock, the set going on past a refusal, a baseline measured again, a hold for
# each case, and the middle run taken for the median
for mu in 's/\[ "\${1:-}" != --take-screen \] || //@the word not asked for@without --take-screen: status' \
	'/^for c; do bench case /d@the names not checked first@a usage error ran something' \
	's/ >\&2; break; }/ >\&2; }/@the set going on past a refusal@the table up to the refused case' \
	's/ \&\& continue$/ || :/@a baseline measured again@the rest of the set: status 1' \
	's/^if \[ -z "\${PRESETS_LOCKED:-}" \]; then/if false; then/@a hold for each case@not one hold for each run' \
	's/a\[j - 1\] + 0 > a\[j\] + 0/0/@the middle run taken for the median@the table up to the refused case'; do
	_mr=${mu#*@}
	_mw=${_mr#*@}
	rm -rf "${M:?}"
	cp -R "$REAL" "$M"
	sed "${mu%%@*}" "$REAL/presets.sh" > "$M/presets.sh"
	if cmp -s "$REAL/presets.sh" "$M/presets.sh"; then
		bad "the presets.sh mutant (${_mr%%@*}) did not apply"
	elif presets_test "$M" > "${T:?}/mut.why" 2>&1 || ! grep -qF -- "$_mw" "${T:?}/mut.why"; then
		bad "the presets.sh mutant (${_mr%%@*}) was not caught with '$_mw': $(cat "${T:?}/mut.why")"
	else
		echo "$me: mutant (${_mr%%@*}): caught by the presets.sh tests ($_mw)"
	fi
done
# the stand-in mutant (FIX221): the trap moved down one line, below the
# FAKE_LATE line (the only line that matches it, so it occurs once), is
# refused by the guard's own line and not by a non-zero exit alone
sed '2{N;N;s/^\(trap .*\)\n\(\[ -z "\${FAKE_READY:-}" \] .*\)\n\(\[ -z "\${FAKE_LATE:-}" \] .*\)$/\2\n\3\n\1/;}' "$B/release/quake2" > "${T:?}/standin.mut"
if cmp -s "$B/release/quake2" "${T:?}/standin.mut"; then
	bad "the stand-in mutant (the TERM trap below the FAKE_LATE line) did not apply"
else
	_sm=$(standin_trap_first "${T:?}/standin.mut" 2> /dev/null) && _smrc=0 || _smrc=$?
	if [ "$_smrc" -ne 0 ] && [ "$_sm" = "the stand-in engine's first command is not its TERM trap" ]; then
		echo "$me: mutant (the TERM trap below the FAKE_LATE line): refused by the stand-in guard"
	else
		bad "the mutant (the TERM trap below the FAKE_LATE line) was not refused by the stand-in guard"
	fi
fi

# the wait mutant (FIX348): a stand-in whose trap quits at once, not after its
# lines, must fail each path of late_test with the renderer read as 'none'.
# Both engines are edited in place, so this is the last test that runs one.
for e in "$B/release/quake2" "$BA/quake2"; do
	sed "2s/.*/trap 'exit 0' TERM/" "$e" > "${T:?}/standin.mut"
	! cmp -s "$e" "${T:?}/standin.mut" || bad "the wait mutant did not apply"
	cat "${T:?}/standin.mut" > "$e"
done
for lp in run bundle prewarm; do
	if late_test "$lp" > "${T:?}/late.why"; then
		bad "the mutant (the stand-in quits at the TERM, $lp) passed the late test"
	elif ! grep -q "ran the renderer 'none', not metal" "${T:?}/late.why"; then
		bad "the mutant (the stand-in quits at the TERM, $lp) was caught without the renderer 'none': $(tr '\n' ' ' < "${T:?}/late.why")"
	else
		echo "$me: mutant (the stand-in quits at the TERM, $lp): caught by the late test (the renderer 'none')"
	fi
done

# no stray file appeared at the top of the working directory (FIX385, see the
# note at the top of the run for what it does and does not catch)
find . -maxdepth 1 -type f | sort > "${T:?}/cwd.after"
comm -13 "${T:?}/cwd.before" "${T:?}/cwd.after" > "${T:?}/cwd.new"
grep -o '\b_[a-z][a-z]*=' "$0" | sed 's/=$//' | sort -u > "${T:?}/cwd.vars"
while IFS= read -r _nf; do
	_nb=${_nf#./}
	case $_nb in
	*'$'*) bad "the run left a new file in the working directory: $_nf" ;;
	*)
		if grep -qxF "$_nb" "${T:?}/cwd.vars"; then
			bad "the run left a new file in the working directory: $_nf"
		fi
		;;
	esac
done < "${T:?}/cwd.new"

if [ "$fails" -ne 0 ]; then
	printf '%s: %d failures\n' "$me" "$fails" >&2
	exit 1
fi
printf '%s: ok (%d cases)\n' "$me" "$n"
_ok=1
