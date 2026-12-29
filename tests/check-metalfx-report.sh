#!/bin/bash
# tests/check-metalfx-report.sh -- gate check for the MetalFX report generator (TASK114).
# Offline: no engine, no game data. Feeds synthetic results, synthetic images and a
# fake engine to scripts/metalfx-report/mfx.py and ssim.c, and checks:
#   - the output path is refused inside a git work tree, through a symbolic link at any
#     component, and when unwritable; a failing git is an error, never a pass;
#   - an option row whose cvar the engine does not report produces no row, one it
#     reports does, and the engine's own cvarlist is the only source of that;
#   - a second host's numbers show beside the first, as a range, and its images never do;
#   - the HTML refers to nothing outside itself;
#   - the structural measure is 1 on identical images and less on different ones;
#   - a failing or silent engine run is an error, and an option whose probe fails is skipped;
#   - every engine run starts from the engine's defaults: the binary's config.cfg is set aside,
#     cleared before each run and put back after it (also after an error and on SIGTERM), and a
#     second run is not affected by the first;
#   - --bin: the quality records get the same binary (PINS_BIN), the freshness check and the
#     recorded commit are those of the binary's own tree, a binary outside one is said to be unchecked;
#   - one run per engine binary and per scenarios folder (a directory flock; a held lock is exit 3), a
#     config.cfg newer than a saved one is kept, pins.sh runs in a process group that SIGTERM ends;
#   - the cvars a run sets reach the engine through one console script (+exec of mfx-run.cfg in the
#     binary's baseq2), not as +set pairs: a scenario of 70 cvars runs with an argument count far under
#     the engine's 144, plan prints that count, a value that cannot be written into a console line is
#     refused with its cvar name, and the script is removed with the held config;
#   - a run split into chunks (one --out each) is combined by report --dir A --dir B: the same rows as
#     one run, a row two chunks both hold, a chunk of another engine commit or setting refused; the scenario
#     tables compared with the load note left out, since it measures the host (FIX204);
#   - the host lock (the real scripts/bench/bench.sh, a private BENCH_STATE, a stub pins.sh that takes it
#     as scripts/pins.sh does): the generator holds it once for its whole run, so while another job holds
#     it the generator waits, and no record times out on that wait, and each record and engine run passes
#     straight through; it is off, with its one line, for the entry points' reasons; a timeout, a SIGTERM,
#     a Ctrl-C, a second SIGTERM during the stop and a pins.sh that ignores TERM each end the run under the
#     lock, its grandchild included, and leave the lock free (TERM first, KILL after a wait that follows
#     BENCH_STOP_GRACE and lands before the lock shell's own KILL);
#   - the run end to end in a tree copy with a stub scripts/pins.sh: an option's SSIM is below 1, its crop
#     is not the native one, the crop frame is the middle one by number; nothing touches the checkout;
#   - the run paths: an existing results folder is refused, --replace empties the old crops, frames
#     are paired by number (and ordered numerically), the stats line is read with several reset words;
#   - names read from another host's results are plain names, a crop is read only as a plain file
#     of the local results folder and only for a row that ran, a FIFO is not waited on, a hard link
#     at the report path is replaced and not written through.
# Then every assertion is run against a mutant of the line it covers and must fail.
# CHECK_METALFX_REPORT_MUTANTS=0 (TASK257) runs the assertions on the real code and leaves out the mutants' runs
# (and the two copies of this check): each mutant's change is still made, and one that no longer applies still
# fails. Unset, or any other value, every mutant runs. Only the gate's selection sets it (scripts/test.sh and
# scripts/ci-checks.sh, from the "mutants" lines of tests/ci-map.txt), when no file the mutants edit changed; a push
# to main and the nightly run never set it.
# tests/check-metalfx-report.sh --mutant-inputs (TASK271) prints, one repo-relative path a line, sorted, every file the
# mutants edit or read, and runs nothing; tests/check-ci-map.sh compares it with the map. Every run of this check works
# on a copy that holds those files alone, so a file a helper edits or reads that is not listed is missing, and the run fails.
# Needs bash, cc, python3 (standard library) and git. Isolated from the caller's git
# environment (GIT_*, global and system config) and home directory.
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
root=$(pwd -P)
mutant_inputs() {
    printf '%s\n' tests/check-metalfx-report.sh tests/metalfx-report-helper.py .gitignore \
        scripts/metalfx-report/mfx.py scripts/metalfx-report/ssim.c scripts/metalfx-report/options.tsv \
        scripts/lib/bounded.py scripts/lib/outpath.py scripts/lib/gpu_ms.awk scripts/lib/supervise* scripts/lib/grant.* \
        scripts/bench/bench.sh scripts/bench/core/* scripts/pins.sh scripts/pins/framediff.c scripts/pins/build-tool.sh \
        scripts/pins/text/demo1.dm2-every*.txt scripts/pins/scenarios/models.cfg \
        scripts/pins/scenarios/world.cfg scripts/pins/scenarios/world-metalfx3.cfg scripts/pins/scenarios/world-metalfx-interp.cfg | sort -u
}
if [ "${1:-}" = --mutant-inputs ]; then
    [ $# -eq 1 ] || { echo "check-metalfx-report: --mutant-inputs takes no other argument" >&2; exit 2; }
    mutant_inputs; exit 0
fi

for v in $(env | sed -n 's/^\(GIT_[A-Za-z_]*\)=.*/\1/p'); do unset "$v"; done
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TERMINAL_PROMPT=0
tmp=$(cd "$(mktemp -d "${TMPDIR:-/tmp}/mfxtest.XXXXXX")" && pwd -P) || exit 1
# Test overrides of kill, ps and wait go first, should a signal end the check while one is defined (FIX171, round 2).
_ok=0
trap '_rc=$?; unset -f kill ps wait 2>/dev/null || true; chmod -R u+w "${tmp:?}" 2>/dev/null; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
export HOME="$tmp/home"; mkdir "$HOME" || exit 1
# from here on the checkout is a copy of the listed files (TASK271)
mutant_inputs > "$tmp/inputs"
while IFS= read -r f; do
    { mkdir -p "$tmp/in/$(dirname "$f")" && cp -p "$f" "$tmp/in/$f"; } || { echo "check-metalfx-report: cannot copy $f, which --mutant-inputs names"; exit 1; }
done < "$tmp/inputs"
root="$tmp/in"; cd "$root" || exit 1

HELP="$root/tests/metalfx-report-helper.py"
SRC="$root/scripts/metalfx-report"
msk=
if [ "${CHECK_METALFX_REPORT_MUTANTS:-}" = 0 ]; then msk=1; fi
ns=0
fail=0
FAILED=" "
bad() { echo "check-metalfx-report: $*"; fail=1; }
# ko <id> <reason>: the case failed; the reason is kept in KO_WHY, which the summary of the real code
# prints, so that a failure in CI says why (FIX186 slice 2, round 2), and with VERBOSE=1 shown at once
ko() {
    local why
    why="  failed: $1 ($(printf '%s' "$2" | tr '\n' ' ' | cut -c1-160))"
    FAILED="$FAILED$1 "; KO_WHY="$KO_WHY$why
"
    [ "${VERBOSE:-0}" = 0 ] || echo "$why"
}
KO_WHY=
# stray_why: the ids of the cases KO_WHY gives a reason for that FAILED does not name (FIX186 slice 2, round 3)
stray_why() {
    local l id
    while IFS= read -r l; do
        case $l in
            "  failed: "*) id=${l#  failed: }; id=${id%% *}; case $FAILED in *" $id "*) ;; *) printf '%s ' "$id";; esac;;
        esac
    done <<< "$KO_WHY"
}
want_rc() { [ "$3" -eq "$2" ] || ko "$1" "rc $3, want $2"; }
want_has() { case $3 in *"$2"*) ;; *) ko "$1" "no '$2' in: $3";; esac; }
want_not() { case $3 in *"$2"*) ko "$1" "'$2' found";; esac; }
# term_twice <pid>: two SIGTERMs to <pid>, 1 s apart, then 1 s; the second only while <pid> still has the
# start time and command line read before the first, since a pid that has ended may be given to another
# process (FIX171). Status 0: both were sent; 1: ps gave no answer for <pid> before the first, so the
# second was not sent; 2: <pid> had changed (it ended, or ran another program), so the second was not sent
# (FIX171, round 1) term_twice <pid> <start>: the first SIGTERM, too, goes only while <pid> still has <start>, the
# start time read along with it; status 3: it had not, or the check could not tell, so neither was sent
term_twice() {
    local id
    judge "$1" "${2:-}" || return 3
    id=$(tt_id "$1")
    kill -TERM "$1" 2>/dev/null; sleep 1
    if [ -z "$id" ]; then sleep 1; return 1; fi
    if [ "$(tt_id "$1")" != "$id" ]; then sleep 1; return 2; fi
    kill -TERM "$1" 2>/dev/null; sleep 1; return 0
}
# start_of <pid>: the start time ps prints for <pid>; empty when it is not a pid, does not run, or ps gives no answer
start_of() { case $1 in ''|*[!0-9]*) return 0;; esac; ps -o lstart= -p "$1" 2>/dev/null | awk '{ $1 = $1; print }'; }
# (FIX171, round 1) start_of prints the one form of a start time: its words with one blank between them and none
# around them (ps pads it with blanks at the end). Every start time here comes from it, term_twice's too:
# tt_id <pid>: the start time and the command line of <pid>; empty when ps gives no answer for either
tt_id() { local s a; s=$(start_of "$1"); a=$(ps -o args= -p "$1" 2>/dev/null); [ -n "$s" ] && [ -n "$a" ] && printf '%s|%s' "$s" "$a"; }
# judge <pid> <start>: 0 while <pid> still runs with <start>; 1 when it has gone or runs with another start time;
# 2 when the check cannot tell: no pid or no start time was read, or the pid answers kill -0 but ps gives no start
# time for it now
judge() {
    local s
    case $1 in ''|*[!0-9]*) return 2;; esac
    [ -n "$2" ] || return 2
    s=$(start_of "$1")
    if [ -z "$s" ]; then kill -0 "$1" 2>/dev/null && return 2; return 1; fi
    [ "$s" = "$2" ] || return 1
}
# group_left <pid> <start>: e2e-group's end: the child of pins.sh (MFX_STUB_CHILD), still the process read, is KILLed
# and fails the case; another process in its pid gets nothing
group_left() {
    local j=0; judge "$1" "$2" || j=$?
    case $j in
        0) kill -KILL "$1" 2>/dev/null; ko e2e-group "the child of pins.sh was left running after SIGTERM";;
        2) ko e2e-group "cannot tell whether pid $1 is still the child of pins.sh read (no start time from ps), so it gets no KILL";;
    esac
}
# lock_left <how> <pid> <start>: e2e-lock's end, for the stub's shell (MFX_STUB_SH) and its child (MFX_STUB_CHILD): the same
lock_left() {
    local j=0; judge "$2" "$3" || j=$?
    case $j in
        0) kill -KILL "$2" 2>/dev/null; ko e2e-lock "$1: the run under the lock was left running";;
        2) ko e2e-lock "$1: cannot tell whether pid $2 is still the process read (no start time from ps), so it gets no KILL";;
    esac
}
# standin <file>: starts a stand-in for a pid the system gave to another process (FIX171): a shell, a child of this
# check, that ends by itself within 20 s, or within 0.1 s once <file>.stop exists; its pid is written to <file>. Sets
# sp (the subshell to wait for), dp (the stand-in's pid) and ds (its start time)
standin() {
    local n=0
    rm -f "$1" "$1.stop"
    (bash -c 'n=0; while [ $n -lt 200 ] && [ ! -e "$0.stop" ]; do sleep 0.1; n=$((n+1)); done' "$1" & echo $! > "$1"; wait) > /dev/null 2>&1 &
    sp=$!
    while [ ! -s "$1" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
    dp=$(cat "$1" 2>/dev/null)
    n=0; while [ -z "$(start_of "$dp")" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
    ds=$(start_of "$dp")
}
# standin_end <file>: the stand-in ends by its stop file, and is waited for
standin_end() { : > "$1.stop"; wait $sp 2>/dev/null; }
# standin_hit <case> <text>: fails <case> with <text> when the stand-in has ended: gone, or a zombie, which kill -0
# still answers for. A signal sent to it has landed within 0.1 s
standin_hit() { local s; sleep 0.1; s=$(ps -o stat= -p "$dp" 2>/dev/null); case $s in ''|Z*) ko "$1" "$2";; esac; }
# The end-of-case sites (group_left, lock_left, the TERM2 term_twice) run first on the stand-in, once per word of
# $decoys ("other none nops" on the real code, empty for a mutant), then on the pids read (own) (FIX171, round 1).
decoys= din=
# decoy_id <how> <pid> <start>: sets dq and dqs, the pid and start time one run of the site is given: the stand-in
# (dp) read with another start time (other), with none (none), or with its own while ps gives no answer (nops); or
# <pid> and <start> (own). For each but own, FAILED and KO_WHY are kept in df and dk first, and VERBOSE is 0 until decoy_end (the case
# lines of a run on the stand-in are not the case's).
decoy_id() {
    if [ $1 != own ] && [ -z "$din" ]; then din=1; df=$FAILED; dk=$KO_WHY; dv=${VERBOSE:-0}; VERBOSE=0; fi
    dq=$dp
    case $1 in
        other) dqs='Thu Jan  1 00:00:00 2026';;
        none) dqs=;;
        nops) dqs=$ds; ps() { return 1; };;
        own) dq=$2; dqs=$3;;
    esac
}
# decoy_end <how> <case>: after that run, ps is the system's again and FAILED, KO_WHY and VERBOSE are what they were (the run judged the
# stand-in, not the case); a signal that ended the stand-in fails <case>
decoy_end() {
    [ $1 != own ] || return 0
    unset -f ps; FAILED=$df; KO_WHY=$dk; VERBOSE=$dv; din=
    standin_hit "$2" "$1: a signal went to a process that is not the one read (the stand-in)"
}

sh "$root/scripts/pins/build-tool.sh" "$tmp/framediff" "$root/scripts/pins/framediff.c" || { bad "cannot build framediff"; exit 1; }

# fixtures
mkdir "$tmp/repo" "$tmp/plain" "$tmp/fakegit" "$tmp/real" "$tmp/ro" "$tmp/stubfail" "$tmp/stubtrue" "$tmp/scen" "$tmp/out" \
    "$tmp/makefail" "$tmp/maketrue" "$tmp/quietup" "$tmp/basedir" "$tmp/basedir/baseq2"
git -C "$tmp/repo" init -q || { bad "git init failed"; exit 1; }
git -C "$tmp/repo" config maintenance.auto false
mkdir "$tmp/fakegit/.git"
ln -s "$tmp/real" "$tmp/link"
mkdir "$tmp/plain/dest"; ln -s "$tmp/plain/dest" "$tmp/plain/lnk"
chmod 555 "$tmp/ro"
printf '#!/bin/sh\necho boom >&2\nexit 1\n' > "$tmp/stubfail/git"
printf '#!/bin/sh\necho true\nexit 0\n' > "$tmp/stubtrue/git"
printf '#!/bin/sh\nexit 1\n' > "$tmp/makefail/make"
printf '#!/bin/sh\nexit 0\n' > "$tmp/maketrue/make"
# a quiet host for the chunk fixtures: load1() reads uptime, and the chunks and the full run must be read at one load
printf '#!/bin/sh\necho "up 1 day, load averages: 1.00 1.00 1.00"\n' > "$tmp/quietup/uptime"
chmod +x "$tmp/quietup/uptime"
chmod +x "$tmp/stubfail/git" "$tmp/stubtrue/git" "$tmp/makefail/make" "$tmp/maketrue/make"
printf 'set timedemo 1\nset r_drawworld 1\nset sw_waterwarp 1\n' > "$tmp/scen/world.cfg"
printf 'set timedemo 1\nset r_rt_shadows 1\n' > "$tmp/scen/rt-shadows.cfg"
{ echo 'set timedemo 1'; for i in $(seq 1 70); do echo "set r_rt_w$i 1"; done; } > "$tmp/scen/rt-wide.cfg"
# the engine's cvarlist: flags, name, "value". Mentions in other lines are not cvars.
cvl() { printf '%s\n' '*    r_metalfx "0"' "     r_metalfx_modes \"$1\"" '*    r_metalfx_scale "0"' '*    r_metalfx_interp "0"' \
    '     timedemo "0"' '     r_drawworld "1"'; }
{ cvl 3; echo 'ref_metal: warning r_rt_denoiser "1"'; echo 'Unknown command "r_rt_denoiser"'; echo '5 cvars'; } > "$tmp/cv-absent"
{ cvl 31; echo '*    r_validation "0"'; echo '     r_rt_denoiser "0"'; echo '     r_rt_shadows "0"'; echo '     r_rt_sun "0"'; echo '13 cvars'; } > "$tmp/cv-present"
{ cvl 1099511627779; echo '12 cvars'; } > "$tmp/cv-big"
{ cvl 31; echo '     r_rt_shadows "0"'; for i in $(seq 1 70); do echo "     r_rt_w$i \"0\""; done; } > "$tmp/cv-wide"
{ cvl 31; echo '     r_rt_other "5"'; echo '*    r_rt_arch "2"'; echo '*    r_metalfx_modes "7"'; echo '*  - r_rt_fixed "1"'; echo '     r_rt_shadows "0"'; echo '     r_rt_denoiser "0"'; } > "$tmp/cv-defaults"
printf 'bound\tbound\tstd\tr_metalfx=40\n' > "$tmp/opts-bound"
"$tmp/framediff" --gen "$tmp/a.tga" 64 48 1 || exit 1
"$tmp/framediff" --gen "$tmp/other.tga" 64 48 7 || exit 1
"$tmp/framediff" --perturb "$tmp/a.tga" "$tmp/shift.tga" 10 || exit 1
"$tmp/framediff" --block "$tmp/a.tga" "$tmp/block.tga" 0 0 32 24 255 || exit 1
"$tmp/framediff" --gen "$tmp/small.tga" 32 24 1 || exit 1
# a fake engine: prints what a real one does for the probe and the timing run
mkfake() { # name validation(yes|no) status fps(yes|no) [noexec]
    { echo '#!/bin/sh'
      [ "${5:-}" = noexec ] || echo 'echo "execing mfx-run.cfg."'
      [ "$2" = yes ] && echo 'echo "Metal API Validation Enabled"'
      echo 'echo "Metal supportsFamily (apple5 to apple11): apple5 apple6 apple7 apple8 apple9 apple10 apple11"'
      echo "cat '$tmp/cv-present'"
      [ "$4" = yes ] && echo 'echo "689 frames, 6.0 seconds: 114.9 fps"'
      echo "exit $3"; } > "$tmp/$1"
    chmod +x "$tmp/$1"
}
mkfake eng-good yes 0 yes
mkfake eng-fail yes 1 yes
mkfake eng-novalid no 0 yes
mkfake eng-nofps yes 0 no
mkfake eng-noexec yes 0 yes noexec
# a probe that fails for one option only
{ echo '#!/bin/sh'; echo 'case "$*" in *r_metalfx_interp*) exit 1;; esac'
  echo 'grep -q r_metalfx_interp "$(dirname "$0")/baseq2/mfx-run.cfg" 2>/dev/null && exit 1'; echo 'echo "execing mfx-run.cfg."'; echo 'echo "Metal API Validation Enabled"'
  echo "cat '$tmp/cv-present'"; echo 'exit 0'; } > "$tmp/eng-failopt"
# an engine that reads and rewrites <its dir>/baseq2/config.cfg as the real one does (it saves the +set
# arguments), and notes in $MFX_TRACE what config it found at each start
{ echo '#!/bin/sh'
  echo 'd=$(dirname "$0")'
  echo '[ -z "${MFX_TRACE:-}" ] || echo START >> "$MFX_TRACE"'
  echo 'if [ -f "$d/baseq2/config.cfg" ]; then cat "$d/baseq2/config.cfg"; [ -z "${MFX_TRACE:-}" ] || sed "s/^/seen: /" "$d/baseq2/config.cfg" >> "$MFX_TRACE"; fi'
  echo '[ -z "${MFX_ARGC:-}" ] || echo "$# $(grep -c "^set " "$d/baseq2/mfx-run.cfg" 2>/dev/null)" >> "$MFX_ARGC"'
  echo '[ ! -f "$d/baseq2/mfx-run.cfg" ] || echo "execing mfx-run.cfg."'
  echo '[ -z "${MFX_DEVICE:-}" ] || echo "Metal device: $MFX_DEVICE"'
  echo 'echo "Metal API Validation Enabled"'
  echo 'echo "Metal supportsFamily (apple5 to apple11): apple5 apple6 apple7 apple8 apple9 apple10 apple11"'
  echo 'mkdir -p "$d/baseq2"; : > "$d/baseq2/config.cfg.n"'
  echo 'while [ $# -gt 0 ]; do if [ "$1" = +set ]; then echo "set $2 \"$3\"" >> "$d/baseq2/config.cfg.n"; shift 3; elif [ "$1" = +exec ]; then sed -n "s/^set \([^ ]*\) \(.*\)\$/set \1 \"\2\"/p" "$d/baseq2/$2" >> "$d/baseq2/config.cfg.n"; shift 2; else shift; fi; done'
  # the cvarlist reports each cvar at the value the arguments set, as the engine does
  echo "awk 'NR==FNR { v[\$2] = \$3; next } { n = substr(\$0, 6); sub(/ .*/, \"\", n); if (n in v && substr(\$0, 5, 1) == \" \") \$0 = substr(\$0, 1, 5) n \" \" v[n]; print }' \"\$d/baseq2/config.cfg.n\" '$tmp/cv-present'"
  # a device without the denoised scaler (FIX365): the engine says so and leaves r_rt_denoiser at 2
  echo 'if [ -n "${MFX_NO_DENOISER:-}" ] && grep -q "^set r_rt_denoiser \"2\"" "$d/baseq2/config.cfg.n"; then echo "$MFX_NO_DENOISER"; fi'
  echo 'echo "689 frames, 6.0 seconds: 114.9 fps"'
  # one frame in two command buffers (TASK267), and with MFX_GPU_CUT a line that another writer cut
  echo 'echo "ref_metal: gpu_ms 1.0000"; echo "ref_metal: gpu_ms 0.2500 frame"'
  echo '[ -z "${MFX_GPU_CUT:-}" ] || echo "ref_metal: gpu_ms 0.25Map: base1"'
  echo 'mv "$d/baseq2/config.cfg.n" "$d/baseq2/config.cfg"'
  echo 'exit 0'; } > "$tmp/eng-cfg"
printf '#!/bin/sh\nexec sleep 60\n' > "$tmp/eng-slow"
chmod +x "$tmp/eng-failopt" "$tmp/eng-cfg" "$tmp/eng-slow"
# a stub scripts/pins.sh for a tree copy: what a complete record writes (the status, an engine.log with the
# validation line) and three frames, 60, 120 and 180, that differ between the native record and an option.
# scenario-args, the one reader of the scenario format that the generator calls (FIX122), is the real one
stub_reader="[ \"\${1:-}\" != scenario-args ] || exec /bin/bash '$root/scripts/pins.sh' \"\$@\""
# the engine's line of r_metalfx 3 without an effect, as scripts/pins.sh holds it (its selftest holds the text to the source)
mode3_line=$(sed -n 's/^1 \(ref_metal: r_metalfx 3 .* runs without a ray-traced effect as .*\)$/\1/p' "$root/scripts/pins.sh")
[ -n "$mode3_line" ] || bad "scripts/pins.sh has no logged line of r_metalfx 3 without an effect"
# and of frame generation, which world-metalfx-interp is for
interp_line=$(sed -n 's/^1 \(ref_metal: r_metalfx_interp 1 has no frame generation .*\)$/\1/p' "$root/scripts/pins.sh")
[ -n "$interp_line" ] || bad "scripts/pins.sh has no logged line of r_metalfx_interp 1"
{ echo '#!/bin/sh'
  echo "$stub_reader"
  echo '[ "$1" = record ] || exit 2'
  echo 'name=$3; d="$PINS_STORE/$name/metal/stub1"; mkdir -p "$d" || exit 1'
  # the real record puts every `set` line of the scratch scenario on the engine command line as three arguments,
  # besides 54 words of its own (eleven driver +set pairs and the original look's three among them), and the engine refuses more than 144
  echo 'n=$(grep -c "^set " "$(dirname "$0")/pins/scenarios/$name.cfg"); [ $((54 + 3 * n)) -le 144 ] || { echo "stub: the engine would get $((54 + 3 * n)) arguments" >&2; exit 1; }'
  echo 'if [ -n "${MFX_STUB_CHILD:-}" ]; then sleep 300 & echo $! > "$MFX_STUB_CHILD"; wait; fi'
  echo 'case $name in *-native) src=$MFX_NATIVE_TGA;; *) src=$MFX_OPT_TGA;; esac'
  echo 'for n in 60 120 180; do cp "$src" "$d/$name-$n.tga" || exit 1; done'
  echo 'echo "Metal API Validation Enabled" > "$d/engine.log"'
  # as the engine and the real record do (FIX365): mode 3 without an effect logs its line, which the scenario must name
  # word for word, and a scenario that names a line which is not logged is refused too. The sun is an effect (FIX370), but
  # not on a map with too little sky: MFX_STUB_LOWSKY=1. MFX_STUB_REFUSE: the records
  # (a case pattern) whose scaler cannot be made, with MFX_STUB_SAID for the words of the refusal
  echo 'cfg="$(dirname "$0")/pins/scenarios/$name.cfg"; want=$(sed -n "s|^// log-line ||p" "$cfg"); said='
  echo 'sun="^set r_rt_sun 1\$"; [ -z "${MFX_STUB_LOWSKY:-}" ] || sun="^no sun"'
  echo "if grep -q '^set r_metalfx 3\$' \"\$cfg\" && ! grep -q -e '^set r_rt_shadows 1\$' -e \"\$sun\" \"\$cfg\"; then said='$mode3_line'; fi"
  echo "if grep -q '^set r_metalfx_interp 1\$' \"\$cfg\"; then said=\"\${said:+\$said; }$interp_line\"; fi"
  echo '[ -z "$said" ] || echo "$said" >> "$d/engine.log"'
  echo 'case $name in ${MFX_STUB_REFUSE:-/}) want=; said=${MFX_STUB_SAID:-the view is stretched};; esac'
  echo 'if [ "$want" != "$said" ]; then'
  echo '    echo "pins: the engine logged '"'\$said'"', $name.cfg names '"'\$want'"' (log-line); $(printf "%0300d" 0)" >&2; exit 1'
  echo 'fi'
  echo 'echo complete > "$d/complete"'; } > "$tmp/pins-stub"
# the same stub run the way scripts/pins.sh runs itself: as the command of the real host lock
# (scripts/bench/bench.sh lock run pins-record, the bench harness copied into the tree). Under a generator
# that holds the lock itself, the lock passes straight through and the stub's pid is the generator's child;
# otherwise it is the lock shell, and the run under it is in a process group of the lock's own. Under the
# lock it writes its pid (MFX_STUB_SH), its parent's (MFX_STUB_PARENT), the holder it sees (MFX_STUB_LABEL)
# and, with MFX_STUB_DEAF, ignores TERM, HUP and INT (so does its child); then it records as the stub above
{ echo '#!/bin/sh'
  echo "$stub_reader"
  echo 'if [ "${BENCH_LOCK_ENTRY:-}" != pins-record ] || [ -z "${BENCH_LOCK_TOKEN:-}" ]; then'
  echo '    exec sh "$(dirname "$0")/bench/bench.sh" lock run pins-record -- env BENCH_LOCK_ENTRY=pins-record /bin/sh "$0" "$@"'
  echo 'fi'
  echo '[ -z "${MFX_STUB_SH:-}" ] || echo $$ > "$MFX_STUB_SH"'
  echo '[ -z "${MFX_STUB_PARENT:-}" ] || echo $PPID > "$MFX_STUB_PARENT"'
  echo '[ -z "${MFX_STUB_LABEL:-}" ] || sh "$(dirname "$0")/bench/bench.sh" lock status >> "$MFX_STUB_LABEL"'
  echo '[ -z "${MFX_STUB_DEAF:-}" ] || trap "" TERM HUP INT'
  sed 1d "$tmp/pins-stub"; } > "$tmp/pins-stub-locked"
# an engine like eng-cfg that first notes its LC_ALL and the holder of the host lock it runs under (MFX_ENG_LABEL)
{ echo '#!/bin/sh'
  echo '[ -z "${MFX_ENG_LABEL:-}" ] || { printf "lc=%s " "${LC_ALL-unset}"; sh "$MFX_BENCH" lock status; } >> "$MFX_ENG_LABEL"'
  sed 1d "$tmp/eng-cfg"; } > "$tmp/eng-lockseen"
chmod +x "$tmp/pins-stub" "$tmp/pins-stub-locked" "$tmp/eng-lockseen"
# starts python3 -I with SIGINT at its default, which a background job of this script ignores, so that a
# Ctrl-C (SIGINT) reaches the generator as KeyboardInterrupt
INTDFL='import os, signal, sys; signal.signal(signal.SIGINT, signal.SIG_DFL); os.execv(sys.executable, [sys.executable, "-I"] + sys.argv[1:])'
# a tree copy for the generator: its own scripts/pins/scenarios and a stub scripts/pins.sh, so that a run
# writes and deletes nothing in the caller's checkout
mktree() { # <tree> <mfx.py>: the generator imports the Python bounded-run primitive (scripts/lib/bounded.py) of its
    # own tree, copied from the tree <mfx.py> is in, so that a mutant of it reaches every tree made from its generator,
    # the process supervisor it runs commands under (supervise.sh, supervise.c and its header, TASK225) and the reader
    # of the gpu_ms lines (gpu_ms.awk, TASK267)
    mkdir -p "$1/scripts/metalfx-report" "$1/scripts/pins" "$1/scripts/lib" || return 1
    cp "$(dirname "$2")/../lib/bounded.py" "$(dirname "$2")/../lib/outpath.py" "$(dirname "$2")/../lib/supervise.sh" \
        "$(dirname "$2")/../lib/supervise.c" "$(dirname "$2")/../lib/supervise_group.h" "$(dirname "$2")/../lib/gpu_ms.awk" "$1/scripts/lib/" || return 1
    cp "$SRC/options.tsv" "$1/scripts/metalfx-report/"; cp "$2" "$1/scripts/metalfx-report/mfx.py"
    cp -R "$root/scripts/pins/scenarios" "$1/scripts/pins/scenarios"; cp "$tmp/pins-stub" "$1/scripts/pins.sh"
}
# an engine in a place: <dir>/quake2 with the owner's config.cfg beside it
mkeng() { # dir engine-script
    mkdir -p "$1/baseq2"; cp "$2" "$1/quake2"; chmod +x "$1/quake2"
    printf 'set owner_cvar "7"\n' > "$1/baseq2/config.cfg"
}

# assertions <dir holding mfx.py> <ssim.c> <scratch dir> [groups] [case]: appends the ids of the failed ones to FAILED;
# with a case, only the blocks that name it run (on, above)
has() { case " ${GROUPS_RUN:-path plan engine cfg frames report io run lock ssim} " in *" $1 "*) return 0;; esac; return 1; }
# on <id>...: whether a block of cases runs (TASK306). On the real code (ONLY empty) every block runs; for a mutant only
# the blocks that name its covered case (ONLY, matched against each <id> as a case pattern), each with the setup that
# case needs: a mutant runs the assertion it is written to fail, not its whole group. A covered case no block names
# runs nothing and so does not fail: the mutant is reported as survived
on() { local i; [ -z "${ONLY:-}" ] && return 0; for i in "$@"; do case $ONLY in $i) return 0;; esac; done; return 1; }
# the command line of a generator run on the fake engine (the caller sets PATH, MFX_TRACE)
e2e() { # <engine> <out dir> [more arguments]
    local eng=$1 o=$2; shift 2
    ${EXEC:-} python3 -I "$d/mfx.py" run --out "$o" --basedir "$tmp/basedir" --host-name t1 --runs 1 --gpu-runs 1 --scenarios world \
        --only fx1-s75 --timeout 20 --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$eng" "$@"
}
assertions() {
    local d=$1 ssrc=$2 w=$3 py out rc n
    GROUPS_RUN=${4:-} ONLY=${5:-}
    mkdir -p "$w/lw"
    py="python3 -I $d/mfx.py"
    sh "$root/scripts/pins/build-tool.sh" "$w/ssim" "$ssrc" 2>/dev/null || { ko ssim-build "cannot build"; return; }

    # the output path
    if has path; then
    if on git-tree; then
    out=$($py check-out "$tmp/repo/out" 2>&1); want_rc git-tree 3 $?
    out=$($py check-out "$tmp/repo/a/b/c" 2>&1); want_rc git-tree 3 $?
    fi
    if on git-dotgit; then
    out=$($py check-out "$tmp/fakegit/x" 2>&1); want_rc git-dotgit 3 $?
    fi
    if on git-true; then
    out=$(PATH="$tmp/stubtrue:$PATH" $py check-out "$tmp/plain/fresh" 2>&1); want_rc git-true 3 $?
    fi
    if on git-fail; then
    out=$(PATH="$tmp/stubfail:$PATH" $py check-out "$tmp/plain/fresh" 2>&1); want_rc git-fail 3 $?
    fi
    if on link-mid; then
    out=$($py check-out "$tmp/link/x" 2>&1); want_rc link-mid 3 $?
    fi
    if on link-last; then
    out=$($py check-out "$tmp/plain/lnk" 2>&1); want_rc link-last 3 $?
    fi
    if on unwritable; then
    if [ "$(id -u)" -ne 0 ]; then out=$($py check-out "$tmp/ro/new/dir" 2>&1); want_rc unwritable 3 $?; fi
    fi
    if on relative; then
    out=$($py check-out "relative/path" 2>&1); want_rc relative 3 $?
    fi
    if on path-ok; then
    out=$($py check-out "$tmp/plain/fresh/er" 2>&1); want_rc path-ok 0 $?
    want_has path-ok "$tmp/plain/fresh/er" "$out"
    fi
    if on write-link; then
    out=$(python3 -I "$HELP" "$d" write-link "$w/lw" 2>&1)
    want_has write-link refused "$out"
    fi

    fi

    # which rows run: the engine's own cvar list decides
    if has plan; then
    # the default capture cadence has a pin text file: scripts/pins.sh refuses a record whose demo frames draw text that
    # scripts/pins/text/<demo>-every<N>.txt does not declare, and no file declares none, so a cadence without one fails
    # every record. The run parser takes its default from the one constant.
    if on plan-every; then
    ev=$(python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import mfx; print(mfx.DEFAULT_EVERY)' "$d" 2>&1)
    [ -f "$root/scripts/pins/text/demo1.dm2-every$ev.txt" ] || ko plan-every "the default cadence '$ev' has no scripts/pins/text/demo1.dm2-every$ev.txt"
    grep -q 'add_argument("--every", type=int, default=DEFAULT_EVERY)' "$d/mfx.py" || ko plan-every "the --every default is not DEFAULT_EVERY"
    fi
    if on plan-absent plan-noise plan-present plan-modes; then
    out=$($py plan --options "$SRC/options.tsv" --cvarlist "$tmp/cv-absent" --scenarios-dir "$tmp/scen" --scenarios world,rt-shadows 2>&1)
    want_not plan-absent "den1" "$(printf '%s\n' "$out" | grep '^run')"
    want_has plan-noise "skip	den1	*	absent: the engine reports no cvar r_rt_denoiser" "$out"
    want_has plan-absent "skip	den1	*	absent" "$out"
    want_has plan-absent "skip	*	rt-shadows	absent cvar in the scenario" "$out"
    want_has plan-present "run	fx1-s50	world" "$out"
    want_not plan-modes "run	fx2-s50	world" "$out"
    want_has plan-modes "r_metalfx 2 is not in r_metalfx_modes 3" "$out"
    fi
    if on plan-present; then
    out=$($py plan --options "$SRC/options.tsv" --cvarlist "$tmp/cv-present" --scenarios-dir "$tmp/scen" --scenarios world,rt-shadows 2>&1)
    want_has plan-present "run	den1	rt-shadows" "$out"
    want_not plan-present "run	den1	world" "$out"
    want_has plan-present "run	fx3-s50	world" "$out"
    fi
    # the largest command line of any run is printed with its kind: 70 cvars in a scenario leave the timed runs
    # and the probes far under the engine's 144, and the record, whose line is pins.sh's, is the largest and over it
    if on plan-args; then
    out=$($py plan --options "$SRC/options.tsv" --cvarlist "$tmp/cv-wide" --scenarios-dir "$tmp/scen" --scenarios world,rt-wide 2>&1)
    want_has plan-args "run	fx1-s50	rt-wide" "$out"
    n=$(printf '%s\n' "$out" | sed -n 's/^args	\([0-9]*\)	limit 144	.*/\1/p'); [ -n "$n" ] && [ "$n" -gt 144 ] || ko plan-args "the count is '$n': $out"
    want_has plan-args "limit 144	record of rt-wide with " "$out"
    was=$(printf '%s\n' "$out" | sed -n 's/^args	.*would be \([0-9]*\)$/\1/p'); [ -n "$was" ] && [ "$was" -gt 144 ] || ko plan-args "the +set count is '$was': $out"
    fi
    # an option that only changes cvars its scenario already sets costs no argument (the later set wins, and a record puts every
    # set line on the engine's command line): a scenario of 27 lines with the three scaler cvars, with an option setting them,
    # is 27 lines of record, not 30, and what the option sets last is what the record sets
    if on plan-dupset; then
    { echo 'set timedemo 1'; echo 'set r_metalfx 2'; echo 'set r_metalfx_scale 0.5'; echo 'set r_metalfx_interp 0'
      for i in $(seq 1 23); do echo "set r_rt_d$i 1"; done; } > "$tmp/scen/rt-dup.cfg"
    out=$(python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import mfx
b = mfx.scenario_body(sys.argv[2], "rt-dup", [("r_metalfx", "3"), ("r_metalfx_scale", "0.75"), ("r_metalfx_interp", "1")])
print(mfx.record_argc(b)); print(b.count("set r_metalfx_scale")); print([l for l in b.splitlines() if l.startswith("set r_metalfx ")])' "$d" "$tmp/scen" 2>&1)
    want_has plan-dupset "135" "$(printf '%s\n' "$out" | sed -n 1p)"
    want_has plan-dupset "1" "$(printf '%s\n' "$out" | sed -n 2p)"
    want_has plan-dupset "['set r_metalfx 3']" "$out"
    rm -f "$tmp/scen/rt-dup.cfg"
    fi
    # the report records the highest appleN of the supportsFamily line, not its last token (FIX251)
    if on 'family-*'; then
    fam() { python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import mfx; print(mfx.highest_family(sys.argv[2]))' "$d" "$1" 2>&1; }
    want_has family-order "apple11" "$(fam 'Metal supportsFamily (apple5 to apple11): apple5 apple6 apple7 apple8 apple9 apple10 apple11')"
    want_has family-shuffled "apple11" "$(fam 'Metal supportsFamily (apple5 to apple11): apple9 apple11 apple5 apple10 apple7')"
    want_has family-truncated "apple9" "$(fam 'Metal supportsFamily (apple5 to apple11): apple5 apple6 apple7 apple8 apple9 apple1')"
    want_has family-none "unknown" "$(fam 'Metal supportsFamily (apple5 to apple11): none')"
    fi
    # a scenario of the real size: its largest is a record or a timed run, under the limit
    if on plan-args; then
    out=$($py plan --options "$SRC/options.tsv" --cvarlist "$tmp/cv-present" --scenarios-dir "$tmp/scen" --scenarios world 2>&1)
    n=$(printf '%s\n' "$out" | sed -n 's/^args	\([0-9]*\)	limit 144	.*/\1/p'); [ -n "$n" ] && [ "$n" -lt 144 ] && [ "$n" -gt 42 ] || ko plan-args "the count of world is '$n': $out"
    want_has plan-args "record of world with " "$out"
    fi
    if on plan-bound; then
    out=$($py plan --options "$tmp/opts-bound" --cvarlist "$tmp/cv-big" --scenarios-dir "$tmp/scen" --scenarios world 2>&1)
    want_not plan-bound "run	bound" "$out"
    want_has plan-bound "skip	bound" "$out"
    fi
    if on accepted-no; then
    out=$(python3 -I "$HELP" "$d" accepted 1 0 2>&1); want_has accepted-no "no: r_metalfx_interp 1 reads 0" "$out"
    fi
    if on accepted-yes; then
    out=$(python3 -I "$HELP" "$d" accepted 0.5 0.50 2>&1); want_has accepted-yes "ok" "$out"; want_not accepted-yes "no:" "$out"
    fi
    if on accepted-missing; then
    out=$(python3 -I "$HELP" "$d" accepted-missing 2>&1); want_has accepted-missing "no: the engine does not report r_rt_denoiser" "$out"
    fi

    fi

    # engine runs: a failure to run or to say what it did is an error
    if has engine; then
    mkdir -p "$w/logs"
    if on probe-ok; then
    out=$(python3 -I "$HELP" "$d" probe "$tmp/eng-good" "$w/logs" 2>&1); want_has probe-ok "ok 10 cvars" "$out"
    fi
    if on probe-status; then
    out=$(python3 -I "$HELP" "$d" probe "$tmp/eng-fail" "$w/logs" 2>&1); want_has probe-status "error: the probe run exited with status 1" "$out"
    fi
    if on probe-validation; then
    out=$(python3 -I "$HELP" "$d" probe "$tmp/eng-novalid" "$w/logs" 2>&1); want_has probe-validation "error: the Metal validation layer was not enabled" "$out"
    fi
    if on timed-ok; then
    out=$(python3 -I "$HELP" "$d" timed "$tmp/eng-good" "$w/logs" 2>&1); want_has timed-ok "ok 114.9" "$out"
    fi
    if on timed-nofps; then
    out=$(python3 -I "$HELP" "$d" timed "$tmp/eng-nofps" "$w/logs" 2>&1); want_has timed-nofps "error: no timedemo result" "$out"
    fi
    # an engine that never executed the run's console script: its cvars were not set, so the run is an error
    if on probe-noexec; then
    out=$(python3 -I "$HELP" "$d" probe "$tmp/eng-noexec" "$w/logs" 2>&1); want_has probe-noexec "error: the engine did not execute the console script mfx-run.cfg" "$out"
    fi
    if on timed-noexec; then
    out=$(python3 -I "$HELP" "$d" timed "$tmp/eng-noexec" "$w/logs" 2>&1); want_has timed-noexec "error: the engine did not execute the console script mfx-run.cfg" "$out"
    fi
    if on probe-skip; then
    out=$(python3 -I "$HELP" "$d" probe-opts "$tmp/eng-failopt" "$w/logs" 2>&1); want_has probe-skip "ok good skipped bad:probe failed:" "$out"
    fi

    fi

    # a run starts from the engine's defaults: config.cfg set aside, cleared, put back
    if has cfg; then
    if on cfg-defaults; then
    out=$(python3 -I "$HELP" "$d" defaults "$tmp/cv-defaults" 2>&1); want_has cfg-defaults "ok" "$out"; want_not cfg-defaults "leak" "$out"; 
    fi
    if on cfg-clear cfg-restored; then
    mkeng "$w/cfgbin" "$tmp/eng-cfg"; mkdir -p "$w/cfglogs"
    out=$(python3 -I "$HELP" "$d" cfg-run "$w/cfgbin/quake2" "$w/cfglogs" 2>&1)
    want_has cfg-clear "second run clean" "$out"
    want_has cfg-restored "restored" "$out"; want_not cfg-restored "not restored" "$out"
    fi
    if on cfg-recover; then
    out=$(python3 -I "$HELP" "$d" cfg-recover "$w/cfgrec" 2>&1); want_has cfg-recover "recovered" "$out"
    fi
    if on cfg-both; then
    out=$(python3 -I "$HELP" "$d" cfg-both "$w/cfgboth" 2>&1)
    want_has cfg-both "config.cfg 'owner" "$out"; want_has cfg-both "kept 'played since" "$out"; want_has cfg-both "files 2" "$out"
    fi
    # the cvars go through one console script: a scenario of 70 cvars (and defaults) is 32 arguments, however many
    # cvars there are; a command line over the limit is still an error
    if on cfg-many cfg-pairs cfg-limit; then
    out=$(python3 -I "$HELP" "$d" cfg-many "$w/cfgmany" 70 2>&1)
    want_has cfg-many "args 32" "$out"; want_has cfg-many "exec 1" "$out"; want_has cfg-many "script complete" "$out"
    want_has cfg-pairs "pairs fixed only" "$out"; want_has cfg-many "wide 32" "$out"; want_has cfg-limit "
limit" "$out"
    fi
    # a value or name that cannot be written into a console line is refused with its cvar name
    if on cfg-unsafe cfg-fixed; then
    out=$(python3 -I "$HELP" "$d" cfg-unsafe "$w/cfgunsafe" 2>&1)
    want_has cfg-unsafe "quote refused: the value 'a\"b' of the cvar r_rt_q " "$out"
    want_has cfg-unsafe "semicolon refused: the value '1;quit' of the cvar r_rt_s " "$out"
    want_has cfg-unsafe "newline refused: the value '1\\nquit' of the cvar r_rt_n " "$out"
    want_has cfg-unsafe "space refused: the value '1 2' of the cvar r_rt_p " "$out"
    want_has cfg-unsafe "empty refused: the value '' of the cvar r_rt_e " "$out"
    want_has cfg-unsafe "name refused: the cvar name 'r_rt_q;quit'" "$out"
    want_has cfg-fixed "fixed refused: the cvar vid_renderer is set by the generator" "$out"
    want_has cfg-fixed "width refused: the cvar r_customwidth is set by the generator" "$out"
    want_has cfg-unsafe "tailname refused: the cvar name 'r_rt_t\\n'" "$out"
    want_has cfg-unsafe "tailvalue refused: the value '1\\n' of the cvar r_rt_t " "$out"
    want_has cfg-unsafe "plain accepted" "$out"
    fi
    # a link at the script's path is replaced, never written through; the owner's config is put back even when
    # the script cannot be removed
    if on cfg-link; then
    out=$(python3 -I "$HELP" "$d" cfg-link "$w/cfglink" 2>&1)
    want_has cfg-link "victim intact" "$out"; want_has cfg-link "script written" "$out"
    fi
    if on cfg-restore-order; then
    out=$(python3 -I "$HELP" "$d" cfg-restore-order "$w/cfgorder" 2>&1)
    want_has cfg-restore-order "owner config back" "$out"; want_has cfg-restore-order "saved gone" "$out"
    fi
    # the console script goes when the held config is put back, and one a killed run left goes at the next hold
    if on cfg-script-hold cfg-script-restore; then
    out=$(python3 -I "$HELP" "$d" cfg-script-gone "$w/cfggone" 2>&1)
    want_has cfg-script-hold "after hold gone" "$out"; want_has cfg-script-restore "after restore gone" "$out"
    fi

    fi

    # frame pairing and order, the stats line
    if has frames; then
    if on 'frames-*'; then
    out=$(python3 -I "$HELP" "$d" frames "$w/fa" "$w/fb" 2>&1)
    want_has frames-pair "paired" "$out"; want_not frames-pair "not paired" "$out"
    want_has frames-order "order 60 180 1200" "$out"
    fi
    if on stats-multi; then
    out=$(python3 -I "$HELP" "$d" stats 2>&1); want_has stats-multi "matched 3 timed 2" "$out"
    fi

    fi

    # the report: two hosts side by side, ranges, images from the local host only, nothing external
    if has report; then
    mkdir -p "$w/out"
    if on 'host-*' report-rewrite 'load-*' ext-none ext-refuse report-path 'name-*' crop-status; then
    python3 -I "$HELP" "$d" make-host "$w/ha" hosta 100 140 "$tmp/a.tga" || ko host-both "make-host a"
    python3 -I "$HELP" "$d" make-host "$w/hb" hostbb 300 340 "$tmp/a.tga" || ko host-both "make-host b"
    python3 -I "$HELP" "$d" make-host "$w/hc" "http://evil.test/x" 1 2 "$tmp/a.tga" || ko ext-refuse "make-host c"
    out=$($py report --dir "$w/ha" --other "$w/hb" --html "$w/out/r.html" 2>&1); want_rc host-both 0 $?
    html=$(cat "$w/out/r.html" 2>/dev/null)
    out=$($py report --dir "$w/ha" --other "$w/hb" --html "$w/out/r.html" 2>&1); want_rc report-rewrite 0 $?
    want_has host-both "hosta" "$html"; want_has host-both "hostbb" "$html"
    want_has host-both "420.0 to 476.0 (5 runs)" "$html"      # host B, fx1-s50 (x1.4)
    want_has host-range "100.0 to 140.0 (5 runs)" "$html"
    want_has host-range "300.0 to 340.0 (5 runs)" "$html"
    want_has host-times "no evidence for a timing criterion" "$html"
    want_has host-both "not run: unsupported: r_metalfx 3 is not in r_metalfx_modes 3" "$html"
    want_has load-mark "300.0 to 340.0 (5 runs) [measured under load (1-minute load up to 60.0" "$html"
    want_not load-quiet "140.0 (5 runs) [measured" "$html"
    b64a=$(base64 < "$w/ha/crops/world__native.png" | tr -d '\n')
    b64b=$(base64 < "$w/hb/crops/world__native.png" | tr -d '\n')
    want_has host-images "$b64a" "$html"
    want_not host-images "$b64b" "$html"
    if printf '%s' "$html" | grep -Eiq 'https?://|//[a-z0-9]|<link|@import|<script|(src|href)="[^d#]'; then ko ext-none "external reference in the report"; fi
    [ -n "$html" ] || ko ext-none "no report"
    fi
    if on ext-b64; then
    out=$(python3 -I "$HELP" "$d" ext-b64 2>&1); want_has ext-b64 "b64 refs 0, outside refs" "$out"; want_not ext-b64 "outside refs 0" "$out"
    fi
    if on ext-refuse; then
    out=$($py report --dir "$w/hc" --html "$w/out/bad.html" 2>&1); rc=$?
    want_rc ext-refuse 3 $rc
    [ ! -e "$w/out/bad.html" ] || ko ext-refuse "a report with an external reference was written"
    fi
    if on report-path; then
    out=$($py report --dir "$w/ha" --html "$tmp/repo/r.html" 2>&1); want_rc report-path 3 $?
    fi
    # names and statuses read from another host are not trusted
    if on 'name-*'; then
    python3 -I "$HELP" "$d" craft-host "$w/ha" "$w/hx1" "$tmp/secret/holiday" y || ko name-abs "craft 1"
    python3 -I "$HELP" "$d" craft-host "$w/ha" "$w/hx2" "../../secret/holiday" y || ko name-abs "craft 2"
    for h in hx1 hx2; do
        out=$($py report --dir "$w/ha" --other "$w/$h" --html "$w/out/$h.html" 2>&1); want_rc name-abs 1 $?
        want_has name-abs "not a plain name" "$out"
        [ ! -e "$w/out/$h.html" ] || ko name-abs "a report was written from $h"
    done
    cp -R "$w/hb" "$w/hx3"
    awk -F'\t' 'BEGIN { OFS = "\t" } NR > 1 { $3 = "weird" } { print }' "$w/hb/results.tsv" > "$w/hx3/results.tsv"
    out=$($py report --dir "$w/ha" --other "$w/hx3" --html "$w/out/hx3.html" 2>&1); want_rc name-status 1 $?
    want_has name-status "the status 'weird'" "$out"
    fi
    if on crop-plain; then
    out=$(python3 -I "$HELP" "$d" read-crop "$w/rc" 2>&1)
    want_has crop-plain "b'CROP' None None None None None" "$out"
    fi
    # a rerun that skipped fx1-s50 does not show the crop an earlier run left for it
    if on crop-status; then
    python3 -I "$HELP" "$d" stale-crop "$w/ha" "$w/hs" || ko crop-status "stale-crop"
    out=$($py report --dir "$w/hs" --html "$w/out/hs.html" 2>&1); want_rc crop-status 0 $?
    html2=$(cat "$w/out/hs.html" 2>/dev/null)
    want_has crop-status "not run: unsupported: rerun" "$html2"
    b64s=$(printf 'STALE-CROP-BYTES' | base64 | tr -d '\n')
    want_not crop-status "$b64s" "$html2"
    want_has crop-status "$b64a" "$html2"
    fi

    fi

    # files a report reads or writes
    if has io; then
    if on 'io-*'; then
    [ -d "$w/ha" ] || python3 -I "$HELP" "$d" make-host "$w/ha" hosta 100 140 "$tmp/a.tga" || ko io-hardlink "make-host"
    cp -R "$w/ha" "$w/hf"; rm "$w/hf/results.tsv"; mkfifo "$w/hf/results.tsv"
    out=$(python3 -I "$HELP" "$d" read-fifo "$w/hf" 2>&1); want_has io-fifo "not a regular file" "$out"
    printf 'tracked\n' > "$w/tracked.html"; mkdir -p "$w/hl"; ln "$w/tracked.html" "$w/hl/h.html"
    out=$($py report --dir "$w/ha" --html "$w/hl/h.html" 2>&1); want_rc io-hardlink 0 $?
    [ "$(cat "$w/tracked.html")" = tracked ] || ko io-hardlink "the report was written through the hard link"
    case $(cat "$w/hl/h.html") in "<!doctype html>"*) ;; *) ko io-hardlink "no report at the linked path";; esac
    fi
    if on 'record-*'; then
    mkdir -p "$w/rs"; printf 'set timedemo 1\n' > "$w/rs/world.cfg"
    out=$(python3 -I "$HELP" "$d" record-env "$w/rs" /opt/other/quake2 2>&1)
    want_has record-bin "PINS_BIN /opt/other/quake2" "$out"
    want_has record-scratch "scratch ['mfxr-world-t.cfg'] left []" "$out"
    fi
    if on clear-scratch; then
    mkdir -p "$w/cs"; out=$(python3 -I "$HELP" "$d" clear-scratch "$w/cs" 2>&1); [ "$out" = "left keep.cfg" ] || ko clear-scratch "$out"
    fi

    fi

    # the run: --bin, the freshness check, the commit, an existing results folder, --replace, the quality and
    # the crops (through the stub pins.sh of the tree copy), the locks, a signal
    if has run; then
    export MFX_NATIVE_TGA="$tmp/a.tga" MFX_OPT_TGA="$tmp/other.tga"
    # (TASK306) setup of its own: build-unknown and run-lock-scen run the binary outside a build tree
    mkeng "$w/loose" "$tmp/eng-cfg"
    if on build-stale build-commit build-family e2e-run e2e-restored e2e-leak e2e-status e2e-gpu e2e-quality e2e-crop e2e-index rdir-exists crops-stale; then
    mkeng "$w/ft/release" "$tmp/eng-cfg"; mkdir -p "$w/ft/src"; touch "$w/ft/Makefile"
    git -C "$w/ft" init -q && git -C "$w/ft" config maintenance.auto false && git -C "$w/ft" -c user.name=t -c user.email=t@t commit -q --allow-empty -m x || ko build-commit "fixture"
    want=$(git -C "$w/ft" rev-parse --short=8 HEAD)
    out=$(PATH="$tmp/makefail:$PATH" e2e "$w/ft/release/quake2" "$w/oa" 2>&1); want_rc build-stale 3 $?
    want_has build-stale "out of date" "$out"
    mkdir -p "$w/oa" "$w/ob"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_TRACE="$w/trace1" e2e "$w/ft/release/quake2" "$w/oa" 2>&1); want_rc e2e-run 0 $?
    want_has e2e-run "results: " "$out"
    rd=$(ls -d "$w"/oa/metalfx-t1-* 2>/dev/null | head -1); [ -n "$rd" ] || { ko e2e-run "no results folder"; rd="$w/none"; }
    [ "$(cat "$w/ft/release/baseq2/config.cfg")" = 'set owner_cvar "7"' ] && [ ! -e "$w/ft/release/baseq2/config.cfg.mfx-saved" ] || ko e2e-restored "the owner's config.cfg was not put back"
    want_has build-commit "commit	$want" "$(cat "$rd/meta.tsv" 2>/dev/null)"
    want_has build-commit "build	checked" "$(cat "$rd/meta.tsv" 2>/dev/null)"
    # the probe's supportsFamily line lists apple5 to apple11: the run records the highest (FIX237)
    want_has build-family "family	apple11" "$(cat "$rd/meta.tsv" 2>/dev/null)"
    [ -s "$w/trace1" ] || ko e2e-leak "the fake engine left no trace"
    want_not e2e-leak "seen:" "$(cat "$w/trace1" 2>/dev/null)"
    # the quality and the crops of an option, from the records the stub wrote (frames 60, 120, 180)
    out=$(python3 -I "$HELP" "$d" check-run "$rd" fx1-s75 world 2>&1)
    want_has e2e-status "status ok" "$out"
    want_has e2e-quality "ssim_less_than_one yes" "$out"
    want_has e2e-crop "crop_differs yes" "$out"
    want_has e2e-index "index frame 120 " "$out"
    # the GPU column is the whole frame, both of its command buffers, not the last one (TASK267)
    out=$(awk -F'\t' '$1 == "fx1-s75" && $2 == "world" { print $7 }' "$rd/results.tsv" 2>/dev/null)
    [ "$out" = 1.2500 ] || ko e2e-gpu "the GPU column is '$out', not the 1.2500 ms of the frame's two command buffers"
    fi
    # a gpu_ms line that another writer cut: the scenario ends in an error that names the line, not in a number
    if on e2e-gpu-cut; then
    mkeng "$w/gc" "$tmp/eng-cfg"; mkdir -p "$w/ogc"
    out=$(MFX_GPU_CUT=1 e2e "$w/gc/quake2" "$w/ogc" 2>&1)
    want_has e2e-gpu-cut "fx1-s75	world	error	1 gpu_ms line(s) cannot be read, the first: ref_metal: gpu_ms 0.25Map: base1" "$(cut -f1-3,18 "$w"/ogc/metalfx-t1-*/results.tsv 2>/dev/null)"
    fi
    # the same day again: refused, then replaced, with the earlier crops gone
    if on rdir-exists crops-stale e2e-leak e2e-restored; then
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/ft/release/quake2" "$w/oa" 2>&1); want_rc rdir-exists 3 $?
    want_has rdir-exists "pass --replace" "$out"
    mkdir -p "$rd/crops"; printf 'old\n' > "$rd/crops/old__x.png"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_TRACE="$w/trace2" e2e "$w/ft/release/quake2" "$w/oa" --replace 2>&1); want_rc crops-stale 0 $?
    [ ! -e "$rd/crops/old__x.png" ] || ko crops-stale "the earlier run's crop is still there"
    want_not e2e-leak "seen:" "$(cat "$w/trace2" 2>/dev/null)"
    [ "$(cat "$w/ft/release/baseq2/config.cfg")" = 'set owner_cvar "7"' ] || ko e2e-restored "config.cfg after the second run"
    fi
    # a binary that is not in a build tree is not checked, its commit is unknown, and it says so
    if on build-unknown; then
    out=$(PATH="$tmp/makefail:$PATH" e2e "$w/loose/quake2" "$w/ob" 2>&1); want_rc build-unknown 0 $?
    want_has build-unknown "not checked for freshness" "$out"
    rl=$(ls -d "$w"/ob/metalfx-t1-* 2>/dev/null | head -1)
    want_has build-unknown "commit	unknown" "$(cat "$rl/meta.tsv" 2>/dev/null)"
    want_has build-unknown "build	not checked" "$(cat "$rl/meta.tsv" 2>/dev/null)"
    fi
    # the caller's checkout is not touched: the run's scratch scenarios were in the tree copy, and
    # a file of that name in the checkout (here: the real one) is still there
    if on e2e-tree; then
    [ -f "$root/scripts/pins.sh" ] || ko e2e-tree "no pins.sh in the checkout"
    case $d in "$root"/*) ko e2e-tree "the end-to-end run is not in a tree copy";; esac
    fi
    # one run per binary and per scenarios folder: while a run holds the binary, another is refused, and
    # after SIGTERM to the first the owner's config.cfg is back
    if on 'run-lock-*' e2e-sigterm; then
    mkeng "$w/slow" "$tmp/eng-slow"; mkdir -p "$w/oc" "$w/od" "$w/oe"
    printf 'set owner_cvar "7"\n' > "$w/slow/baseq2/config.cfg"
    # started directly, not through a function, so that $pid is the generator itself
    PATH="$tmp/maketrue:$PATH" python3 -I "$d/mfx.py" run --out "$w/oc" --basedir "$tmp/basedir" --host-name t1 --runs 1 --gpu-runs 1 \
        --scenarios world --only fx1-s75 --timeout 20 --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$w/slow/quake2" > "$w/slow.log" 2>&1 &
    pid=$!
    n=0; while [ ! -e "$w/slow/baseq2/config.cfg.mfx-saved" ] && [ $n -lt 100 ]; do sleep 0.1; n=$((n+1)); done
    sleep 1
    # a second run on the same binary (own results folder), and one on another binary of the same checkout
    for which in bin scen; do
        if [ $which = bin ]; then eng="$w/slow/quake2"; o="$w/od"; else eng="$w/loose/quake2"; o="$w/oe"; fi
        ( PATH="$tmp/maketrue:$PATH" EXEC=exec e2e "$eng" "$o" --timeout 3 > "$w/lock-$which.log" 2>&1 ) &
        p2=$!
        n=0; while kill -0 $p2 2>/dev/null && [ $n -lt 40 ]; do sleep 0.1; n=$((n+1)); done
        if kill -0 $p2 2>/dev/null; then kill -TERM $p2 2>/dev/null; n=0; while kill -0 $p2 2>/dev/null && [ $n -lt 100 ]; do sleep 0.1; n=$((n+1)); done; if kill -0 $p2 2>/dev/null; then kill -KILL $p2 2>/dev/null; fi; fi
        wait $p2 2>/dev/null; rc2=$?
        want_rc "run-lock-$which" 3 $rc2
        want_has "run-lock-$which" "another run holds" "$(cat "$w/lock-$which.log")"
    done
    want_has run-lock-bin "the engine binary directory" "$(cat "$w/lock-bin.log")"
    want_has run-lock-scen "the scenarios folder" "$(cat "$w/lock-scen.log")"
    [ -e "$w/slow/baseq2/config.cfg.mfx-saved" ] || ko run-lock-bin "the first run's saved config is gone while it runs"
    kill -TERM $pid 2>/dev/null
    n=0; while kill -0 $pid 2>/dev/null && [ $n -lt 100 ]; do sleep 0.1; n=$((n+1)); done
    if kill -0 $pid 2>/dev/null; then kill -KILL $pid 2>/dev/null; ko e2e-sigterm "the run did not end on SIGTERM"; fi
    wait $pid 2>/dev/null
    [ "$(cat "$w/slow/baseq2/config.cfg" 2>/dev/null)" = 'set owner_cvar "7"' ] && [ ! -e "$w/slow/baseq2/config.cfg.mfx-saved" ] || ko e2e-sigterm "the owner's config.cfg was not put back"
    fi
    # a SIGTERM during record() ends the engine pins.sh started: the stub's long-lived child is gone
    if on e2e-group; then
    mkeng "$w/nt" "$tmp/eng-cfg"; mkdir -p "$w/of"
    PATH="$tmp/maketrue:$PATH" MFX_STUB_CHILD="$w/childpid" python3 -I "$d/mfx.py" run --out "$w/of" --basedir "$tmp/basedir" --host-name t1 --runs 1 --gpu-runs 1 \
        --scenarios world --only fx1-s75 --timeout 20 --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$w/nt/quake2" > "$w/nt.log" 2>&1 &
    pid=$!
    # every kill and wait that names the run's pid is logged, so that a signal sent after the wait that
    # collected it fails the check (FIX171)
    : > "$w/nt-sig.log"
    kill() { case " $* " in *" $pid "*) echo "kill $*" >> "$w/nt-sig.log";; esac; builtin kill "$@"; }
    wait() { case " $* " in *" $pid "*) echo "wait $*" >> "$w/nt-sig.log";; esac; builtin wait "$@"; }
    n=0; while [ ! -s "$w/childpid" ] && kill -0 $pid 2>/dev/null && [ $n -lt 300 ]; do sleep 0.1; n=$((n+1)); done
    # the child's pid is read with its start time, and signalled only while it still has it (FIX171)
    cpid=$(cat "$w/childpid" 2>/dev/null); cst=$(start_of "$cpid")
    # $pid is signalled only before the wait that collects it: once collected, the system may give the
    # pid to another process (FIX171)
    if [ -z "$cpid" ]; then
        ko e2e-group "the stub pins.sh did not start"
        if kill -0 $pid 2>/dev/null; then kill -KILL $pid 2>/dev/null; fi
        wait $pid 2>/dev/null
    else
        [ -n "$cst" ] || ko e2e-group "ps gave no start time for the child of pins.sh when its pid was read"
        kill -TERM $pid 2>/dev/null
        n=0; while kill -0 $pid 2>/dev/null && [ $n -lt 100 ]; do sleep 0.1; n=$((n+1)); done
        if kill -0 $pid 2>/dev/null; then kill -KILL $pid 2>/dev/null; ko e2e-group "the run did not end on SIGTERM during record"; fi
        wait $pid 2>/dev/null
        sleep 1
        [ -z "$decoys" ] || standin "$w/sd-group"
        rcpid=$cpid rcst=$cst
        for dh in $decoys own; do
            decoy_id $dh "$rcpid" "$rcst"; cpid=$dq cst=$dqs
            group_left "$cpid" "$cst"
            decoy_end $dh e2e-group
        done
        [ -z "$decoys" ] || standin_end "$w/sd-group"
    fi
    unset -f kill wait
    grep -q '^wait ' "$w/nt-sig.log" || ko e2e-group "the run was never waited for"
    late=$(awk '$1 == "wait" { w = 1; next } w && $1 == "kill" && $2 != "-0"' "$w/nt-sig.log")
    [ -z "$late" ] || ko e2e-group "a signal went to the run's pid after the wait that collected it: $late"
    fi

    fi

    # the host lock (a private BENCH_STATE, the bench harness copied into the tree): the generator takes it
    # once for its whole run, pins.sh passes straight through, and every way out leaves the lock free. The
    # tree gets the process supervisor's library (scripts/lib/supervise.sh, supervise.c and its header, and the grant.sh and grant.c of the lock since TASK258 slice 3b-2) beside the bench
    # core, as the repository has it: since TASK221 slice 3 the lock runs its command under that supervisor,
    # and a core with no scripts/lib beside it refuses every lock run with 2
    if has lock; then
    export MFX_NATIVE_TGA="$tmp/a.tga" MFX_OPT_TGA="$tmp/other.tga"
    # the seconds stop_group gives pins.sh between TERM and KILL: when pins.sh may be the lock shell of a
    # hold of its own, the lock's grace plus 5 s (BENCH_STOP_GRACE=1: 6 s, so at most 11 s); under the
    # generator's own hold, BENCH_STOP_GRACE alone, so that its KILL lands before the lock shell's KILL of
    # the generator (the lock's grace, at least BENCH_STOP_GRACE + 5)
    if on e2e-lock-grace; then
    out=$(python3 -I "$HELP" "$d" stop-wait 2>&1); [ "$out" = "25 11 25 65 25 25 2000000003 25 25 / 10 1 10 30 10 10 999999999 10 10" ] || ko e2e-lock-grace "$out"
    fi
    if on e2e-lock; then
    lt="$w/lt"; mktree "$lt" "$d/mfx.py"; cp "$tmp/pins-stub-locked" "$lt/scripts/pins.sh"; cp -R "$root/scripts/bench" "$lt/scripts/bench"
    cp "$root/scripts/lib/supervise.sh" "$root/scripts/lib/supervise.c" "$root/scripts/lib/supervise_group.h" "$root/scripts/lib/grant.sh" "$root/scripts/lib/grant.c" "$lt/scripts/lib/"
    fi
    # the ways out during record(), each of which ends the run under the lock, the grandchild included,
    # and leaves the lock free:
    #   timeout  sh_group alone (no hold of its own), so the stub pins.sh is the lock shell of its own hold
    #            (20 s, the time that a busy host has to build the lock's tools and to start the stub: FIX501):
    #            the stop must be TERM, which the lock shell's trap passes on to its command's group (a KILL
    #            first ends the lock shell alone), and KILL only after the lock's grace;
    #   TERM, INT  to the generator, which is the lock shell of its own hold by then (a Ctrl-C reaches the
    #            lock shell): its trap stops the generator, which stops pins.sh;
    #   TERM2    two SIGTERMs to the generator's python itself, 1 s apart, with a stub that ignores TERM
    #            (BENCH_STOP_GRACE=5): the second must not cut the stop short, so the generator is still
    #            there 1 s later, and its KILL ends the stub;
    #   deaf     SIGTERM to the lock shell, the stub ignoring TERM: the generator's KILL of pins.sh must
    #            land before the lock shell's KILL of the generator, or pins.sh outlives the lock
    # First TERM2's term_twice on two processes this check starts (FIX171): one that runs another program
    # on the first SIGTERM (as a pid given to another process would be) gets no second, and is still there;
    # one that does not change gets both, and ends on the second. Each loop ends by itself within 20 s.
    if on e2e-lock-term2; then
    for how in exec same; do
        rm -f "$w/tt-ready"
        if [ $how = exec ]; then
            # the exec is in the loop, not in the trap: a program exec'd from a trap keeps TERM blocked
            bash -c 'x=; trap "x=1" TERM; : > "$0"; n=0; while [ $n -lt 200 ]; do [ -z "$x" ] || exec sleep 20; sleep 0.1; n=$((n+1)); done' "$w/tt-ready" &
        else
            bash -c 'c=0; trap "c=\$((c+1)); [ \$c -lt 2 ] || exit 0" TERM; : > "$0"; n=0; while [ $n -lt 200 ]; do sleep 0.1; n=$((n+1)); done' "$w/tt-ready" &
        fi
        tp=$!
        n=0; while [ ! -e "$w/tt-ready" ] && [ $n -lt 300 ]; do sleep 0.1; n=$((n+1)); done
        [ -e "$w/tt-ready" ] || ko e2e-lock-term2 "$how: the process did not start within 30 s"
        tt=0; term_twice "$tp" "$(start_of "$tp")" || tt=$?
        if [ $how = exec ]; then
            [ $tt = 2 ] || ko e2e-lock-term2 "a process that ran another program on the first SIGTERM was not seen changed (status $tt)"
            kill -0 $tp 2>/dev/null || ko e2e-lock-term2 "a second SIGTERM went to a process that had changed since it was read"
            # PIPE, which the shell prints no job notice for; the sleep ends by itself within 20 s
            if kill -0 $tp 2>/dev/null; then kill -PIPE $tp 2>/dev/null; fi
        else
            [ $tt = 0 ] || ko e2e-lock-term2 "a process that did not change did not get the second SIGTERM (status $tt)"
            n=0; while kill -0 $tp 2>/dev/null && [ $n -lt 30 ]; do sleep 0.1; n=$((n+1)); done
            if kill -0 $tp 2>/dev/null; then kill -TERM $tp 2>/dev/null; ko e2e-lock-term2 "a process that did not change was still there after the second SIGTERM"; fi
        fi
        wait $tp 2>/dev/null
    done
    fi
    if on e2e-lock; then
    for how in timeout TERM INT TERM2 deaf; do
        st="$w/lt-state-$how"; rm -f "$w/lt-sh" "$w/lt-child" "$w/lt-parent"
        g=1; deaf=; case $how in TERM2) g=5; deaf=1;; deaf) deaf=1;; esac
        lenv=(env -u BENCH_LOCK_TOKEN -u BENCH_LOCK_ENTRY -u BENCH_LOCK -u BENCH_LOCK_WAIT -u CI -u GITHUB_ACTIONS BENCH_STATE="$st"
              BENCH_STOP_GRACE=$g MFX_STUB_SH="$w/lt-sh" MFX_STUB_CHILD="$w/lt-child" MFX_STUB_PARENT="$w/lt-parent"
              MFX_STUB_DEAF=$deaf PINS_STORE="$w/lt-store-$how" PATH="$tmp/maketrue:$PATH")
        if [ $how = timeout ]; then
            "${lenv[@]}" python3 -I "$HELP" "$lt/scripts/metalfx-report" group-timeout "$lt" 20 > "$w/lt-$how.log" 2>&1 &
        else
            mkeng "$w/lt-eng-$how" "$tmp/eng-cfg"; mkdir -p "$w/lt-out-$how"
            "${lenv[@]}" python3 -I -c "$INTDFL" "$lt/scripts/metalfx-report/mfx.py" run --out "$w/lt-out-$how" --basedir "$tmp/basedir" \
                --host-name t1 --runs 1 --gpu-runs 1 --scenarios world --only fx1-s75 --timeout 20 --framediff "$tmp/framediff" \
                --ssim "$w/ssim" --bin "$w/lt-eng-$how/quake2" > "$w/lt-$how.log" 2>&1 &
        fi
        pid=$!
        n=0; while [ ! -s "$w/lt-child" ] && kill -0 $pid 2>/dev/null && [ $n -lt 300 ]; do sleep 0.1; n=$((n+1)); done
        spid=$(cat "$w/lt-sh" 2>/dev/null); cpid=$(cat "$w/lt-child" 2>/dev/null); ppid=$(cat "$w/lt-parent" 2>/dev/null); pst=$(start_of "$ppid")
        # the stub's two pids are read with their start times, and signalled only while they still have them (FIX171)
        sst=$(start_of "$spid"); cst=$(start_of "$cpid")
        [ -n "$cpid" ] || ko e2e-lock "$how: the stub pins.sh did not start under the lock: $(tail -3 "$w/lt-$how.log")"
        [ -z "$spid" ] || [ -n "$sst" ] || ko e2e-lock "$how: ps gave no start time for the stub's shell when its pid was read"
        [ -z "$cpid" ] || [ -n "$cst" ] || ko e2e-lock "$how: ps gave no start time for the stub's child when its pid was read"
        case $how in
            TERM|INT) kill -$how $pid 2>/dev/null;;
            deaf) kill -TERM $pid 2>/dev/null;;
            TERM2)
                [ "$ppid" != "$pid" ] || ko e2e-lock "TERM2: the generator holds no lock of its own (the stub's parent is its pid)"
                # the second TERM only while $ppid is still the generator read from the file (FIX171); a
                # generator that ps gives no answer for, or that has changed, is a failure of its own
                [ -z "$decoys" ] || standin "$w/sd-tt"
                rppid=$ppid rpst=$pst
                for dh in $decoys own; do
                    decoy_id $dh "$rppid" "$rpst"; ppid=$dq pst=$dqs
                    tt=0; term_twice "$ppid" "$pst" || tt=$?
                    decoy_end $dh e2e-lock
                    [ $dh = own ] || [ $tt = 3 ] || ko e2e-lock "TERM2: $dh: term_twice on the stand-in gave $tt, not 3"
                done
                [ -z "$decoys" ] || standin_end "$w/sd-tt"
                case $tt in
                    1) ko e2e-lock "TERM2: ps gave no start time or command line for the generator, so no second SIGTERM was sent";;
                    2) ko e2e-lock "TERM2: the generator had changed 1 s after the first SIGTERM, so no second SIGTERM was sent";;
                    3) ko e2e-lock "TERM2: the generator read from the file was not the process read, or ps gave no start time for it, so no SIGTERM was sent";;
                esac
                kill -0 "$ppid" 2>/dev/null || ko e2e-lock "TERM2: a second SIGTERM cut the stop short (the generator was gone 1 s later)";;
        esac
        n=0; while kill -0 $pid 2>/dev/null && [ $n -lt 600 ]; do sleep 0.1; n=$((n+1)); done
        if kill -0 $pid 2>/dev/null; then kill -KILL $pid 2>/dev/null; ko e2e-lock "$how: the generator did not end within 60 s"; fi
        wait $pid 2>/dev/null
        [ $how != timeout ] || want_has e2e-lock "timed out" "$(cat "$w/lt-$how.log")"
        [ -z "$decoys" ] || standin "$w/sd-lock"
        rspid=$spid rsst=$sst rcpid=$cpid rcst=$cst
        for dh in $decoys own; do
            decoy_id $dh "$rspid" "$rsst"; spid=$dq sst=$dqs
            decoy_id $dh "$rcpid" "$rcst"; cpid=$dq cst=$dqs
            [ -z "$spid" ] || lock_left "$how" "$spid" "$sst"
            [ -z "$cpid" ] || lock_left "$how" "$cpid" "$cst"
            decoy_end $dh e2e-lock
        done
        [ -z "$decoys" ] || standin_end "$w/sd-lock"
        ls=$(BENCH_STATE="$st" sh "$lt/scripts/bench/bench.sh" lock status 2>&1)
        [ "$ls" = lock=free ] || ko e2e-lock "$how: the lock is not free afterwards: $ls"
        case $FAILED in *" e2e-lock "*) break;; esac  # one way out failed: the others would wait their bound too
    done
    fi
    # one hold for the whole run: while another job holds the lock, the generator waits for it before it
    # runs anything, so a record's time limit (4 s in this copy) counts the record alone and not that wait;
    # under the generator's hold each record and each timed engine run passes straight through (the holder
    # they see is metalfx-report)
    if on e2e-lock-wait e2e-lock-off; then
    lk="$w/lk"; mktree "$lk" "$d/mfx.py"; cp "$tmp/pins-stub-locked" "$lk/scripts/pins.sh"; cp -R "$root/scripts/bench" "$lk/scripts/bench"
    cp "$root/scripts/lib/supervise.sh" "$root/scripts/lib/supervise.c" "$root/scripts/lib/supervise_group.h" "$root/scripts/lib/grant.sh" "$root/scripts/lib/grant.c" "$lk/scripts/lib/"
    python3 -I "$HELP" mutate "$d/mfx.py" "$lk/scripts/metalfx-report/mfx.py" 'env=env, timeout=900)' 'env=env, timeout=4)' > "$w/lk-mut.log" ||
        ko e2e-lock-wait "cannot shorten the record's limit: $(cat "$w/lk-mut.log")"
    st="$w/lk-state"; bsh="$lk/scripts/bench/bench.sh"
    lenv=(env -u BENCH_LOCK_TOKEN -u BENCH_LOCK_ENTRY -u BENCH_LOCK -u BENCH_STOP_GRACE -u CI -u GITHUB_ACTIONS BENCH_LOCK_WAIT=60 BENCH_LOCK_CPU=1
          BENCH_STATE="$st" PATH="$tmp/maketrue:$PATH")
    fi
    if on e2e-lock-wait; then
    "${lenv[@]}" sh "$bsh" lock run gate -- sleep 10 > "$w/lk-holder.log" 2>&1 &
    hp=$!
    n=0; until BENCH_STATE="$st" sh "$bsh" lock status 2>/dev/null | grep -q '^lock=held label=gate '; do
        [ $n -lt 300 ] || { ko e2e-lock-wait "the holder did not take the lock"; break; }; sleep 0.1; n=$((n+1)); done
    mkeng "$w/lk-eng" "$tmp/eng-lockseen"; mkdir -p "$w/lk-out"
    out=$("${lenv[@]}" LC_ALL=POSIX MFX_STUB_LABEL="$w/lk-labels" MFX_ENG_LABEL="$w/lk-eng-labels" MFX_BENCH="$bsh" python3 -I "$lk/scripts/metalfx-report/mfx.py" \
        run --out "$w/lk-out" --basedir "$tmp/basedir" --host-name t1 --runs 1 --gpu-runs 1 --scenarios world --only fx1-s75 --timeout 20 \
        --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$w/lk-eng/quake2" 2>&1); rc=$?
    want_rc e2e-lock-wait 0 $rc
    want_not e2e-lock-wait "timed out" "$out"
    want_not e2e-lock-wait "the host lock is off" "$out"
    # one holder line per record, and nothing else but the count line that lock status ends with while
    # cpu units are held ("cpu=N held=K", FIX323), which names no holder
    labs=$(cat "$w/lk-labels" 2>/dev/null)
    [ "$(printf '%s\n' "$labs" | grep -c 'label=metalfx-report ')" -eq 2 ] && [ "$(printf '%s\n' "$labs" | grep -vc '^cpu=')" -eq 2 ] ||
        ko e2e-lock-wait "the two records did not run under the generator's own hold: $labs"
    labs=$(cat "$w/lk-eng-labels" 2>/dev/null)
    [ -n "$labs" ] || ko e2e-lock-wait "the engine noted no holder"
    want_not e2e-lock-wait "lock=free" "$labs"; want_not e2e-lock-wait "label=gate" "$labs"
    # the caller's LC_ALL comes back under the hold (bench.sh sets C for its command)
    want_has e2e-lock-wait "lc=POSIX " "$labs"; want_not e2e-lock-wait "lc=C " "$labs"
    # the holder's sleep has ended by now (the records ran under the generator's own hold), so no signal is
    # sent: bash has already collected its exit and the PID could belong to another process (FIX171); only
    # the wait remains
    wait $hp 2>/dev/null
    [ "$(BENCH_STATE="$st" sh "$bsh" lock status 2>&1)" = lock=free ] || ko e2e-lock-wait "the lock is not free afterwards"
    fi
    # the lock is off, with one line on stderr that names why, as for the entry points: BENCH_LOCK=0, GitHub
    # Actions, no bench core in the tree, no state directory (each run is then refused as out of date)
    if on e2e-lock-off; then
    mkeng "$w/lo/release" "$tmp/eng-cfg"; mkdir -p "$w/lo/src" "$w/lo-out"; touch "$w/lo/Makefile"
    for why in "BENCH_LOCK=0" "CI (GITHUB_ACTIONS=true)" "no bench core (scripts/bench/bench.sh)" "no state directory (BENCH_STATE, XDG_CACHE_HOME and HOME unset)"; do
        t=$lk
        case $why in
            BENCH*) oenv=(BENCH_LOCK=0);; CI*) oenv=(CI=true GITHUB_ACTIONS=true);;
            no\ bench*) oenv=(BENCH_LOCK=1); t=$(dirname "$(dirname "$d")");; *) oenv=(-u BENCH_STATE -u XDG_CACHE_HOME -u HOME);;
        esac
        out=$("${lenv[@]}" env "${oenv[@]}" PATH="$tmp/makefail:$PATH" python3 -I "$t/scripts/metalfx-report/mfx.py" run --out "$w/lo-out" --basedir "$tmp/basedir" \
            --host-name t1 --scenarios world --only fx1-s75 --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$w/lo/release/quake2" 2>&1); rc=$?
        want_rc e2e-lock-off 3 $rc
        [ "$(printf '%s\n' "$out" | grep -c "^metalfx-report: the host lock is off: $why\$")" -eq 1 ] || ko e2e-lock-off "$why: $out"
    done
    out=$("${lenv[@]}" PATH="$tmp/makefail:$PATH" python3 -I "$lk/scripts/metalfx-report/mfx.py" run --out "$w/lo-out" --basedir "$tmp/basedir" \
        --host-name t1 --scenarios world --only fx1-s75 --framediff "$tmp/framediff" --ssim "$w/ssim" --bin "$w/lo/release/quake2" 2>&1); rc=$?
    want_rc e2e-lock-off 3 $rc; want_not e2e-lock-off "the host lock is off" "$out"
    fi

    fi

    if has run; then
    # a scenario of 70 cvars runs: the engine gets under 144 arguments and the cvars through the console script
    # (the fake engine counts its arguments and the `set` lines of mfx-run.cfg at each start)
    # (the scenario is as large as a record can be: pins.sh puts three arguments on the line for each cvar of it)
    # (as large as a record can be: 17 pad cvars and r_metalfx_scale make it 29 lines, 30 with the native record's r_metalfx, which
    # the option rows' r_metalfx and r_metalfx_scale do not add to)
    for i in $(seq 1 17); do printf 'set mfxpad%d 1\n' $i; done >> "$d/../pins/scenarios/world.cfg"
    printf 'set r_metalfx_scale 1\n' >> "$d/../pins/scenarios/world.cfg"
    if on e2e-args e2e-script e2e-quality; then
    mkeng "$w/lim" "$tmp/eng-cfg"; mkdir -p "$w/og"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_ARGC="$w/argc" e2e "$w/lim/quake2" "$w/og" 2>&1); want_rc e2e-args 0 $?
    rq=$(ls -d "$w"/og/metalfx-t1-* 2>/dev/null | head -1)
    res=$(cut -f1-3 "$rq/results.tsv" 2>/dev/null)
    want_has e2e-args "native	world	ok" "$res"; want_has e2e-args "fx1-s75	world	ok" "$res"
    mx=$(awk 'BEGIN { m = 0 } $1 > m { m = $1 } END { print m }' "$w/argc" 2>/dev/null)
    [ "${mx:-0}" -gt 10 ] && [ "$mx" -lt 144 ] || ko e2e-args "the largest argument count was '$mx'"
    ln=$(awk 'BEGIN { m = 0 } $2 > m { m = $2 } END { print m }' "$w/argc" 2>/dev/null)
    # TASK382: the timed runs draw the look that the record has, whatever the engine's defaults are, and a scenario's value wins
    look=$(python3 -I - "$d" <<'PY'
import sys, types
sys.path.insert(0, sys.argv[1])
import mfx
c = types.SimpleNamespace(defaults={"r_water_ripple": "1"})
print(" ".join(mfx.run_cfg_text(c, [("r_particle_fade", "2")], []).split("\n")[1:]))
PY
)
    [ "$look" = "set r_particle_fade 0 set r_pixel_dlights 0 set r_water_ripple 0 set r_particle_fade 2 " ] || ko e2e-script "the original look is not set first: '$look'"
    [ "${ln:-0}" -ge 26 ] || ko e2e-script "the console script held at most '$ln' set lines"
    [ ! -e "$w/lim/baseq2/mfx-run.cfg" ] || ko e2e-script "the console script is left after the run"
    out=$(python3 -I "$HELP" "$d" check-run "$rq" fx1-s75 world 2>&1)
    want_has e2e-quality "ssim_less_than_one yes" "$out"
    fi
    # a scenario value that cannot be written into a console line refuses the run with the cvar name
    if on e2e-unsafe e2e-unsafe-clean e2e-script; then
    printf 'set timedemo 1\nset r_drawworld 1;quit\n' > "$d/../pins/scenarios/unsafe.cfg"
    mkeng "$w/uns" "$tmp/eng-cfg"; mkdir -p "$w/ou"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/uns/quake2" "$w/ou" --scenarios unsafe 2>&1); want_rc e2e-unsafe 3 $?
    # (refused by scripts/pins.sh scenario-args, the one reader of the scenario format, FIX122)
    want_has e2e-unsafe "unsafe.cfg line 2: the value of r_drawworld must hold only" "$out"
    [ -f "$w/uns/baseq2/config.cfg" ] && [ ! -e "$w/uns/baseq2/config.cfg.mfx-saved" ] && grep -q owner_cvar "$w/uns/baseq2/config.cfg" \
        || ko e2e-unsafe-clean "the owner's config.cfg is not back: $(ls "$w/uns/baseq2")"
    [ ! -e "$w/uns/baseq2/mfx-run.cfg" ] || ko e2e-script "the console script is left after a refused run"
    rm -f "$d/../pins/scenarios/unsafe.cfg"
    fi
    # a record whose command line would be over the engine's limit (pins.sh passes every cvar as a +set pair)
    # refuses the run, naming the scenario and the option, before any engine run
    if on e2e-record-limit; then
    for i in $(seq 1 40); do printf 'set mfxlong%d 1\n' $i; done > "$d/../pins/scenarios/long.cfg"
    mkeng "$w/rl" "$tmp/eng-cfg"; mkdir -p "$w/orl"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_ARGC="$w/argc-rl" e2e "$w/rl/quake2" "$w/orl" --scenarios long 2>&1); want_rc e2e-record-limit 3 $?
    want_has e2e-record-limit "the record of scenario long with option native would put 177 arguments" "$out"
    [ ! -s "$w/argc-rl" ] || ko e2e-record-limit "an engine ran before the refusal"
    grep -q owner_cvar "$w/rl/baseq2/config.cfg" 2>/dev/null || ko e2e-record-limit "the owner's config.cfg is not back"
    rm -f "$d/../pins/scenarios/long.cfg"
    fi
    # an option whose record alone would be over the limit (the scenario with the option's cvars, 147 arguments) is skipped with
    # the reason and the run goes on; the scenario's own record (the native one, 144) is made
    if on e2e-record-skip; then
    for i in $(seq 1 29); do printf 'set mfxedge%d 1\n' $i; done > "$d/../pins/scenarios/edge.cfg"
    mkeng "$w/ed" "$tmp/eng-cfg"; mkdir -p "$w/oed"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/ed/quake2" "$w/oed" --scenarios edge 2>&1); want_rc e2e-record-skip 0 $?
    want_has e2e-record-skip "fx1-s75	edge	the record would put 147 arguments on the engine's command line (the limit is 144)" "$(cat "$w"/oed/metalfx-t1-*/skipped.tsv 2>/dev/null)"
    want_has e2e-record-skip "native	edge	ok" "$(cut -f1-3 "$w"/oed/metalfx-t1-*/results.tsv 2>/dev/null)"
    ! grep -qs "^fx1-s75	edge" "$w"/oed/metalfx-t1-*/results.tsv 2>/dev/null || ko e2e-record-skip "the skipped option has a row"
    rm -f "$d/../pins/scenarios/edge.cfg"
    fi
    # (FIX365) r_metalfx 3 runs as 2 in a scenario with no ray-traced effect: the scratch scenario names the engine's line, so
    # the record is made; with an effect, and in the native record, no line is logged and none is named
    printf 'set timedemo 1\nset r_rt_shadows 1\n' > "$d/../pins/scenarios/rt-one.cfg"
    if on e2e-mode3; then
    mkeng "$w/m3" "$tmp/eng-cfg"; mkdir -p "$w/om3"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/m3/quake2" "$w/om3" --scenarios models,rt-one --only fx3-s50 2>&1); want_rc e2e-mode3 0 $?
    res=$(cut -f1-3 "$w"/om3/metalfx-t1-*/results.tsv 2>/dev/null)
    for n in models rt-one; do want_has e2e-mode3 "native	$n	ok" "$res"; want_has e2e-mode3 "fx3-s50	$n	ok" "$res"; done
    fi
    # (FIX370) the sun as the only effect: no line is logged, none is named, and the row is measured
    printf 'set timedemo 1\nset r_rt_sun 1\n' > "$d/../pins/scenarios/rt-sunonly.cfg"
    if on e2e-mode3-sun; then
    mkeng "$w/ms" "$tmp/eng-cfg"; mkdir -p "$w/oms"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/ms/quake2" "$w/oms" --scenarios rt-sunonly --only fx3-s50 2>&1); want_rc e2e-mode3-sun 0 $?
    res=$(cut -f1-3 "$w"/oms/metalfx-t1-*/results.tsv 2>/dev/null)
    for n in native fx3-s50; do want_has e2e-mode3-sun "$n	rt-sunonly	ok" "$res"; done
    fi
    # on a map with too little sky the engine logs the line, which the scenario does not name: an error row with the line
    if on e2e-mode3-lowsky; then
    mkeng "$w/ml" "$tmp/eng-cfg"; mkdir -p "$w/oml"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_STUB_LOWSKY=1 e2e "$w/ml/quake2" "$w/oml" --scenarios rt-sunonly --only fx3-s50 2>&1); want_rc e2e-mode3-lowsky 1 $?
    res=$(cut -f1-3,18 "$w"/oml/metalfx-t1-*/results.tsv 2>/dev/null)
    want_has e2e-mode3-lowsky "native	rt-sunonly	ok" "$res"
    want_has e2e-mode3-lowsky "fx3-s50	rt-sunonly	error	pins.sh record mfxr-rt-sunonly-fx3-s50 failed: pins: the engine logged '$mode3_line'" "$res"
    fi
    # a device without the denoised scaler reads r_rt_denoiser 2 as 1 and leaves the cvar at 2: that option alone is skipped, with
    # the engine's words
    if on e2e-no-denoiser; then
    mkeng "$w/nd" "$tmp/eng-cfg"; mkdir -p "$w/ond"
    n='ref_metal: r_rt_denoiser 2 (MetalFX) is not supported on this device, it reads 1 (bilateral)'
    out=$(PATH="$tmp/maketrue:$PATH" MFX_NO_DENOISER="$n" e2e "$w/nd/quake2" "$w/ond" --scenarios rt-one --only den1,den2,den2-s50 2>&1); want_rc e2e-no-denoiser 0 $?
    res=$(cut -f1-3 "$w"/ond/metalfx-t1-*/results.tsv 2>/dev/null)
    want_has e2e-no-denoiser "native	rt-one	ok" "$res"; want_has e2e-no-denoiser "den1	rt-one	ok" "$res"; want_not e2e-no-denoiser "den2" "$res"
    res=$(cat "$w"/ond/metalfx-t1-*/skipped.tsv 2>/dev/null)
    want_has e2e-no-denoiser "den2	*	unsupported: $n" "$res"; want_has e2e-no-denoiser "den2-s50	*	unsupported: $n" "$res"
    fi
    # (FIX368) a tab in the engine's words is a space in skipped.tsv, and the report is written
    if on e2e-reason-tab; then
    mkeng "$w/rt" "$tmp/eng-cfg"; mkdir -p "$w/ort"
    n='ref_metal: r_rt_denoiser 2 (MetalFX) is not supported on this device, it reads 1'
    out=$(PATH="$tmp/maketrue:$PATH" MFX_NO_DENOISER="$n	(bilateral)" e2e "$w/rt/quake2" "$w/ort" --scenarios rt-one --only den1,den2 2>&1); want_rc e2e-reason-tab 0 $?
    want_has e2e-reason-tab "den2	*	unsupported: $n (bilateral)" "$(cat "$w"/ort/metalfx-t1-*/skipped.tsv 2>/dev/null)"
    want_has e2e-reason-tab "den1	rt-one	ok" "$(cut -f1-3 "$w"/ort/metalfx-t1-*/results.tsv 2>/dev/null)"
    fi
    # and so is one in the device's name in meta.tsv
    if on e2e-device-tab; then
    mkeng "$w/dt" "$tmp/eng-cfg"; mkdir -p "$w/odt"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_DEVICE="Apple	M0" e2e "$w/dt/quake2" "$w/odt" 2>&1); want_rc e2e-device-tab 0 $?
    want_has e2e-device-tab "device	Apple M0" "$(cat "$w"/odt/metalfx-t1-*/meta.tsv 2>/dev/null)"
    fi
    # and a tab or a line end in the reason of an error row
    if on e2e-error-tab; then
    mkeng "$w/et" "$tmp/eng-cfg"; mkdir -p "$w/oet"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_STUB_REFUSE='*-fx1-s50' MFX_STUB_SAID="the view	is
stretched" e2e "$w/et/quake2" "$w/oet" --scenarios models --only fx1-s50 2>&1); want_rc e2e-error-tab 1 $?
    want_has e2e-error-tab "fx1-s50	models	error	pins.sh record mfxr-models-fx1-s50 failed: pins: the engine logged 'the view is stretched'" "$(cut -f1-3,18 "$w"/oet/metalfx-t1-*/results.tsv 2>/dev/null)"
    fi
    # (FIX368) the two scenarios of the tree whose own log-line is a fallback of the scaler: where an option sets another mode
    # the record does not name the line of mode 3, and where a record would need two lines the option is skipped before any run
    if on e2e-own-line; then
    mkeng "$w/ow" "$tmp/eng-cfg"; mkdir -p "$w/oow"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/ow/quake2" "$w/oow" --scenarios world-metalfx3,world-metalfx-interp --only fx1-s50,fx3-s50 2>&1); want_rc e2e-own-line 0 $?
    res=$(cut -f1-3 "$w"/oow/metalfx-t1-*/results.tsv 2>/dev/null)
    for n in native fx1-s50 fx3-s50; do want_has e2e-own-line "$n	world-metalfx3	ok" "$res"; done
    for n in native fx1-s50; do want_has e2e-own-line "$n	world-metalfx-interp	ok" "$res"; done
    want_not e2e-own-line "fx3-s50	world-metalfx-interp" "$res"
    want_has e2e-own-line "fx3-s50	world-metalfx-interp	r_metalfx 3 runs as 2 there" "$(cat "$w"/oow/metalfx-t1-*/skipped.tsv 2>/dev/null)"
    fi
    # a record that is refused costs its option's row, with the reason, and not the scenario's others; without the native record
    # the scenario has no row
    if on e2e-refused; then
    mkeng "$w/rf" "$tmp/eng-cfg"; mkdir -p "$w/orf" "$w/orn"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_STUB_REFUSE='*-fx1-s50' e2e "$w/rf/quake2" "$w/orf" --scenarios models --only fx1-s50,fx2-s50 2>&1); want_rc e2e-refused 1 $?
    want_has e2e-refused "error: models fx1-s50: pins.sh record" "$out"
    res=$(cut -f1-3,18 "$w"/orf/metalfx-t1-*/results.tsv 2>/dev/null)
    want_has e2e-refused "native	models	ok" "$res"; want_has e2e-refused "fx2-s50	models	ok" "$res"
    want_has e2e-refused "fx1-s50	models	error	pins.sh record mfxr-models-fx1-s50 failed: pins: the engine logged 'the view is stretched'" "$res"
    out=$(PATH="$tmp/maketrue:$PATH" MFX_STUB_REFUSE='*-native' e2e "$w/rf/quake2" "$w/orn" --scenarios models --only fx2-s50 2>&1); want_rc e2e-refused 1 $?
    res=$(cut -f1-3 "$w"/orn/metalfx-t1-*/results.tsv 2>/dev/null)
    want_has e2e-refused "native	models	error" "$res"; want_has e2e-refused "fx2-s50	models	error" "$res"
    fi
    rm -f "$d/../pins/scenarios/rt-one.cfg"
    # an engine that does not execute the run's console script is an error, never a measured row
    if on e2e-noexec; then
    mkeng "$w/nx" "$tmp/eng-noexec"; mkdir -p "$w/onx"
    out=$(PATH="$tmp/maketrue:$PATH" e2e "$w/nx/quake2" "$w/onx" 2>&1); want_rc e2e-noexec 1 $?
    want_has e2e-noexec "did not execute the console script mfx-run.cfg" "$out"
    ! grep -qs "	ok	" "$w"/onx/metalfx-t1-*/results.tsv 2>/dev/null || ko e2e-noexec "a row was recorded as measured"
    fi
    # a relative --bin, from another directory, is the same binary: the script lands where the engine looks
    if on e2e-relative; then
    mkeng "$w/rel" "$tmp/eng-cfg"; mkdir -p "$w/orel"
    out=$(cd "$w/rel" && PATH="$tmp/maketrue:$PATH" e2e ./quake2 "$w/orel" 2>&1); want_rc e2e-relative 0 $?
    want_has e2e-relative "native	world	ok" "$(cut -f1-3 "$w"/orel/metalfx-t1-*/results.tsv 2>/dev/null)"
    fi

    # a run split into chunks, one --out each, is combined by report with one --dir each; the rows are those of
    # the one full run, and a row two chunks both hold, or a chunk of another commit or setting, is refused
    if on 'chunk-*'; then
    mkeng "$w/ck" "$tmp/eng-cfg"; mkdir -p "$w/c0" "$w/c1" "$w/c2" "$w/out"  # (TASK306) $w/out: the report group made it
    out=$(PATH="$tmp/quietup:$tmp/maketrue:$PATH" e2e "$w/ck/quake2" "$w/c0" --scenarios world,models 2>&1); want_rc chunk-full 0 $?
    out=$(PATH="$tmp/quietup:$tmp/maketrue:$PATH" e2e "$w/ck/quake2" "$w/c1" --scenarios world 2>&1); want_rc chunk-one 0 $?
    out=$(PATH="$tmp/quietup:$tmp/maketrue:$PATH" e2e "$w/ck/quake2" "$w/c2" --scenarios models 2>&1); want_rc chunk-two 0 $?
    r0=$(ls -d "$w"/c0/metalfx-t1-* 2>/dev/null | head -1); r1=$(ls -d "$w"/c1/metalfx-t1-* 2>/dev/null | head -1); r2=$(ls -d "$w"/c2/metalfx-t1-* 2>/dev/null | head -1)
    out=$($py report --dir "$r1" --dir "$r2" --html "$w/out/chunks.html" 2>&1); want_rc chunk-merge 0 $?
    full=$(cut -f1-5,7-17 "$r0/results.tsv" 2>/dev/null | sed 1d | sort)
    parts=$({ cut -f1-5,7-17 "$r1/results.tsv"; cut -f1-5,7-17 "$r2/results.tsv"; } 2>/dev/null | grep -v '^option	' | sort)
    [ -n "$full" ] && [ "$full" = "$parts" ] || ko chunk-merge "the chunks' rows are not the full run's"
    # the report of the chunks shows what the full run's own report shows: the scenario tables and every crop.
    # The one field left out is the load note, a measurement of the host and not of the run: host_cell appends
    # it to the fps cell as " [measured under load (...)]", and it goes with the blank before it (FIX204: with
    # the blank left in, a full run and its chunks read at loads on either side of LOAD_QUIET differed)
    sec() { sed -e 's/ \[measured under load[^]]*\]//g' "$1" 2>/dev/null | awk 'BEGIN { RS = "<h2>" } /^Scenario / { print }'; }
    [ -n "$(sec "$w/out/chunks.html")" ] && [ "$(sec "$w/out/chunks.html")" = "$(sec "$(ls "$w"/c0/metalfx-t1-*.html | head -1)")" ] || ko chunk-merge "the chunks' scenario tables differ from the full run's"
    nf=$(grep -o '<figure>' "$w/out/chunks.html" | wc -l | tr -d ' '); nf0=$(grep -o '<figure>' "$(ls "$w"/c0/metalfx-t1-*.html | head -1)" | wc -l | tr -d ' ')
    [ "$nf" -gt 0 ] && [ "$nf" = "$nf0" ] || ko chunk-merge "the crops of the chunks ($nf) are not the full run's ($nf0)"
    # (FIX204) the load readings are the host's, not the run's: the same rows read under a 1-minute load over
    # LOAD_QUIET (8.0) carry a load note that the same rows read on a quiet host do not, and the scenario tables
    # of the two are the same once that note is left out. Forced here: the full run's rows with every load at 20
    q0="$w/c0load"; cp -R "$r0" "$q0"
    awk -F'\t' 'BEGIN { OFS = "\t" } NR > 1 && $3 == "ok" { $6 = "20.00" } { print }' "$r0/results.tsv" > "$q0/results.tsv"
    out=$($py report --dir "$q0" --html "$w/out/c0load.html" 2>&1); want_rc chunk-load 0 $?
    want_has chunk-load "[measured under load (1-minute load up to 20.0" "$(cat "$w/out/c0load.html" 2>/dev/null)"
    [ -n "$(sec "$w/out/c0load.html")" ] && [ "$(sec "$w/out/chunks.html")" = "$(sec "$w/out/c0load.html")" ] || ko chunk-load "the chunks' scenario tables differ from those of the full run read under load"
    cp -R "$r1" "$w/c1dup"
    out=$($py report --dir "$r1" --dir "$w/c1dup" --html "$w/out/dup.html" 2>&1); want_rc chunk-dup 3 $?
    want_has chunk-dup "is in both" "$out"
    out=$($py report --dir "$r1" --dir "$r1" --html "$w/out/dup.html" 2>&1); want_rc chunk-dup 3 $?
    [ ! -e "$w/out/dup.html" ] || ko chunk-dup "a report was written from duplicate rows"
    for k in commit size; do
        cp -R "$r2" "$w/c2x-$k"
        awk -F'\t' -v k=$k 'BEGIN { OFS = "\t" } $1 == k { $2 = "changed" } { print }' "$r2/meta.tsv" > "$w/c2x-$k/meta.tsv"
        out=$($py report --dir "$r1" --dir "$w/c2x-$k" --html "$w/out/diff-$k.html" 2>&1); want_rc chunk-$k 3 $?
        want_has chunk-$k "not chunks of one run: $k is " "$out"
        [ ! -e "$w/out/diff-$k.html" ] || ko chunk-$k "a report was written from chunks that differ in $k"
    done
    fi

    fi

    # TASK225: run_engine writes the log, with the engine's line, wherever a TERM to the generator lands. The
    # generator sends the TERM to itself from a shim of os, at a staged point, so no leg waits on time: "hold"
    # lands it before the first read of the console, "read" between that read and the append of what it read,
    # and "free" after the engine has exited and the pty is closed, before the log is written (red on the code
    # before TASK225: there a TERM outside a hold raised at once, and the log was never written). The engine
    # writes its line and then blocks in the open of a FIFO no one writes, until it is stopped; in "free" it exits.
    # Each probe runs under the process supervisor with a wall time of 60 s of its own (review round 1, N4)
    if has engine; then
    esv=$(SV_SRC_DIR="$d/../lib" && . "$d/../lib/supervise.sh" && sv_path) || ko engine-held-log "no process supervisor"
    if on engine-held-log; then
    for how in hold read free; do
    rm -rf "$w/held"; mkdir -p "$w/held"; mkfifo "$w/held/eng.fifo"
    printf '%s\n' '#!/bin/sh' 'echo engine-ready' '[ "$1" != free ] || exit 0' 'exec cat "$0.fifo"' > "$w/held/eng"
    chmod +x "$w/held/eng"
    "$esv" --timeout 60 -- python3 -I -c 'import os, signal, sys, types
sys.path.insert(0, sys.argv[1])
import mfx
def h(s, f):
    raise SystemExit(143)
signal.signal(signal.SIGTERM, h)
class Ctx:
    bin, cfg = sys.argv[2], None
mfx.ENGINE_GRACE = 1
how = sys.argv[4]
real_read, real_close, real_openpty = os.read, os.close, mfx.pty.openpty
staged, pty = [True], []
def openpty():
    pty[:] = real_openpty()
    return tuple(pty)
def term():
    staged[0] = False
    os.kill(os.getpid(), signal.SIGTERM)
def staged_read(fd, n):  # the console is pty[0]
    if how == "hold" and staged[0] and fd == pty[0]:
        term()
    data = real_read(fd, n)
    if how == "read" and staged[0] and fd == pty[0] and data:
        term()
    return data
def staged_close(fd):
    real_close(fd)
    if how == "free" and staged[0] and fd == pty[0]:
        term()
shim = types.ModuleType("os")
shim.__dict__.update(os.__dict__)
shim.read, shim.close = staged_read, staged_close
mfx.os = shim
ptyshim = types.ModuleType("pty")
ptyshim.openpty = openpty
mfx.pty = ptyshim
try:
    mfx.run_engine(Ctx(), [how], sys.argv[3], timeout=30, debug=False)
    print("no exit")
except SystemExit as e:
    print("exit %s" % e.code)
if staged[0]:
    print("unsent")' "$d" "$w/held/eng" "$w/held/log" $how < /dev/null > "$w/held/out" 2>&1
    [ $? -ne 124 ] || ko engine-held-log "$how: the probe outlived its 60 s"
    grep -qx 'exit 143' "$w/held/out" || ko engine-held-log "$how: the run did not end on its TERM: $(cat "$w/held/out")"
    ! grep -qx unsent "$w/held/out" || ko engine-held-log "$how: the TERM was never sent at its point"
    grep -qx 'engine-ready' "$w/held/log" 2>/dev/null || ko engine-held-log "$how: no log, or not the engine's line, after a TERM: $(cat "$w/held/out")"
    done
    fi
    # review round 1, N1: run_engine puts its two handlers in inside its try, one at a time, each read before it is
    # replaced, so a TERM whose old handler raises between the two (staged from a shim of signal, when the second
    # is put in) leaves both handlers as they were. The run ends before the engine is started
    if on engine-install-term; then
    rm -rf "$w/inst"; mkdir -p "$w/inst"
    "$esv" --timeout 60 -- python3 -I -c 'import os, signal, sys, types
sys.path.insert(0, sys.argv[1])
import mfx
def h(s, f):
    raise SystemExit(143)
signal.signal(signal.SIGTERM, h)
class Ctx:
    bin, cfg = sys.argv[2], None
staged = [True]
def staged_signal(s, handler):
    if s == signal.SIGTERM and handler is not h and staged[0]:
        staged[0] = False
        os.kill(os.getpid(), signal.SIGTERM)
    return signal.signal(s, handler)
shim = types.ModuleType("signal")
shim.__dict__.update(signal.__dict__)
shim.signal = staged_signal
mfx.signal = shim
try:
    mfx.run_engine(Ctx(), [], sys.argv[3], timeout=30, debug=False)
    print("no exit")
except SystemExit as e:
    print("exit %s" % e.code)
if staged[0]:
    print("unsent")
print("int " + ("kept" if signal.getsignal(signal.SIGINT) is signal.default_int_handler else "changed"))
print("term " + ("kept" if signal.getsignal(signal.SIGTERM) is h else "changed"))' "$d" "$w/inst/none" "$w/inst/log" < /dev/null > "$w/inst/out" 2>&1
    [ $? -ne 124 ] || ko engine-install-term "the probe outlived its 60 s"
    for l in 'exit 143' 'int kept' 'term kept'; do
        grep -qx "$l" "$w/inst/out" || ko engine-install-term "no '$l' after a TERM between the two installs: $(tr '\n' ' ' < "$w/inst/out")"
    done
    fi
    # FIX186 slice 2, round 2; TASK225: an engine that has exited before the first read of its console still has
    # its line in the log: run_engine keeps its copy of the slave open until it has read the pty, since the last
    # close of a slave drops what the master has not read; and what the pty holds once the supervisor has exited
    # is read by the drain. The first read of the console waits for the supervisor's exit (the end of its event
    # pipe, read here, which stays at its end for run_engine), and every read of the console returns 5 bytes at
    # most, so the line is read in pieces and its end only by the drain
    if on engine-exit-log; then
    rm -rf "$w/gone"; mkdir -p "$w/gone"
    printf '%s\n' '#!/bin/sh' 'echo engine-done' > "$w/gone/eng"; chmod +x "$w/gone/eng"
    out=$(python3 -I -c 'import os, sys, types
sys.path.insert(0, sys.argv[1])
import mfx
class Ctx:
    bin, cfg = sys.argv[2], None
real_read, real_openpty, real_spawn = os.read, mfx.pty.openpty, mfx.bounded.spawn
pty, ev, first = [], [], [True]
def openpty():
    pty[:] = real_openpty()
    return tuple(pty)
def spawn(*a, **k):
    p = real_spawn(*a, **k)
    ev.append(p)
    return p
def short_read(fd, n):
    if fd != pty[0]:
        return real_read(fd, n)
    if first[0]:
        first[0] = False
        said = real_read(ev[0].exit_fd, 4096)
        while said:  # a reader keeps what the supervisor says, for bounded.result (FIX440)
            ev[0].events.extend(said)
            said = real_read(ev[0].exit_fd, 4096)
    return real_read(fd, min(n, 5))
shim = types.ModuleType("os")
shim.__dict__.update(os.__dict__)
shim.read = short_read
mfx.os = shim
ptyshim = types.ModuleType("pty")
ptyshim.openpty = openpty
mfx.pty = ptyshim
mfx.bounded.spawn = spawn
print("status %s" % mfx.run_engine(Ctx(), [], sys.argv[3], timeout=30, debug=False))' "$d" "$w/gone/eng" "$w/gone/log" < /dev/null 2>&1)
    [ "$out" = "status 0" ] || ko engine-exit-log "the run of an engine that exited at once: $out"
    grep -qx 'engine-done' "$w/gone/log" 2>/dev/null || ko engine-exit-log "no log, or not the engine's line, from an engine that exited before its console was read: $out"
    fi
    # FIX191: what run_engine reads after the engine exits ends within ENGINE_DRAIN however long a writer that left the
    # engine's session (its own setsid) keeps writing to the pty. It writes with no pause, and the drain's look at the
    # pty (its select with no wait) waits, from a shim of select, for the writer's next line, so the pty is never
    # empty for the drain and only the drain's bound ends it (review round 1, I2: a writer alone races that look,
    # and the mutant engine-drain-unbounded survived it). The probe has a wall time of 40 s of its own, under the
    # process supervisor, past which it is stopped and leaves no .done; the check waits for the probe's exit, under
    # that bound, and polls for nothing (review round 2, I2). The stand-in engine exits once the writer has left its
    # session, which it reads from a FIFO the writer opens. The writer ends on state: when its write fails (the
    # master closed), when the stop file appears (the check makes it once the probe has exited), or after 15 s of
    # its own, so it is never left running and the drain's buffer stays as small as before; the check sends it no
    # signal (FIX193: by then its pid may no longer be its), and opens the FIFO itself at the end, which frees a
    # writer that no engine read. ENGINE_DRAIN is 1 s here: the two reads take 2 s at most, and the run must end
    # within 10 s, with the engine's own line in the log
    if on engine-escaped-log; then
    rm -rf "$w/esc"; mkdir -p "$w/esc"; mkfifo "$w/esc/eng.up"
    printf '%s\n' 'import os, sys, time' 'os.setsid()' 'open(sys.argv[1] + ".up", "w").close()' \
        'end = time.monotonic() + 15' \
        'while time.monotonic() < end and not os.path.exists(sys.argv[1] + ".stop"):' '    try:' \
        '        os.write(1, b"escaped-writer\n")' '    except OSError:' '        break' > "$w/esc/writer.py"
    printf '%s\n' '#!/bin/sh' 'echo engine-ready' 'python3 -I "$0.py" "$0" &' ': < "$0.up"' 'exit 0' > "$w/esc/eng"
    mv "$w/esc/writer.py" "$w/esc/eng.py"; chmod +x "$w/esc/eng"
    "$esv" --timeout 40 -- python3 -I -c 'import select, sys, time, types
sys.path.insert(0, sys.argv[1])
import mfx
class Ctx:
    bin, cfg = sys.argv[2], None
mfx.ENGINE_DRAIN = 1
def look(r, w, x, t=None):
    return select.select(r, w, x, None if t == 0 else t)
shim = types.ModuleType("select")
shim.__dict__.update(select.__dict__)
shim.select = look
mfx.select = shim
t = time.monotonic()
st = mfx.run_engine(Ctx(), [], sys.argv[3], timeout=60, debug=False)
open(sys.argv[2] + ".done", "w").write("status %s in %.1f\n" % (st, time.monotonic() - t))' "$d" "$w/esc/eng" "$w/esc/log" < /dev/null > "$w/esc/out" 2>&1 &
    ep=$!
    wait $ep 2>/dev/null
    : > "$w/esc/eng.stop"
    : <> "$w/esc/eng.up"
    awk -v s="$(sed -n 's/.* in \([0-9.]*\)$/\1/p' "$w/esc/eng.done" 2>/dev/null)" 'BEGIN { exit !(s != "" && s < 10.0) }' || ko engine-escaped-log "the run did not end within its bound with a writer outside the engine's session: $(cat "$w/esc/eng.done" 2>/dev/null) $(cat "$w/esc/out")"
    grep -qx 'engine-ready' "$w/esc/log" 2>/dev/null || ko engine-escaped-log "no log, or not the engine's line, with an escaped writer"
    fi
    fi

    # the structural measure
    if has ssim; then
    if on ssim-one; then
    out=$("$w/ssim" "$tmp/a.tga" "$tmp/a.tga" 2>&1); want_rc ssim-one 0 $?; want_has ssim-one "ssim=1.000000" "$out"
    fi
    if on ssim-less ssim-lower ssim-order; then
    s_shift=$("$w/ssim" "$tmp/a.tga" "$tmp/shift.tga" | sed 's/^ssim=\([0-9.-]*\).*/\1/')
    s_block=$("$w/ssim" "$tmp/a.tga" "$tmp/block.tga" | sed 's/^ssim=\([0-9.-]*\).*/\1/')
    s_other=$("$w/ssim" "$tmp/a.tga" "$tmp/other.tga" | sed 's/^ssim=\([0-9.-]*\).*/\1/')
    awk -v v="$s_shift" 'BEGIN { exit !(v < 1.0 && v > 0.9) }' || ko ssim-less "shifted image scored '$s_shift'"
    awk -v v="$s_block" 'BEGIN { exit !(v < 0.9) }' || ko ssim-less "a changed block scored '$s_block'"
    awk -v v="$s_other" 'BEGIN { exit !(v < 0.9) }' || ko ssim-lower "a different image scored '$s_other'"
    awk -v a="$s_shift" -v b="$s_block" -v c="$s_other" 'BEGIN { exit !(a > b && a > c) }' || ko ssim-order "a small shift must score above a big change: $s_shift $s_block $s_other"
    fi
    if on ssim-mismatch; then
    out=$("$w/ssim" "$tmp/a.tga" "$tmp/small.tga" 2>&1); want_rc ssim-mismatch 3 $?
    fi
    if on ssim-missing; then
    out=$("$w/ssim" "$tmp/a.tga" "$tmp/nonexistent.tga" 2>&1); want_rc ssim-missing 3 $?
    fi
    fi
}

# the real code
FAILED=" "; KO_WHY=
mkdir "$tmp/real-run"; mktree "$tmp/real-tree" "$SRC/mfx.py" || exit 1
decoys="other none nops"
# MFX_GROUPS="lock": only these groups; MFX_ONLY=<case>: only the blocks of that case, as a mutant runs (while iterating)
assertions "$tmp/real-tree/scripts/metalfx-report" "$SRC/ssim.c" "$tmp/real-run" "${MFX_GROUPS:-}" "${MFX_ONLY:-}"
decoys=
# the KILLs at the end of e2e-group and e2e-lock (FIX171), each on a process this check starts that stands in for a
# pid the system gave to another process (a shell that ends by itself within 20 s), once and not per mutant, since
# they test this check and not the generator: read with another start time, or with none, or with ps giving no
# answer, it gets no KILL and fails no case; read with its own start time, it is KILLed and fails the case
for site in group lock; do
    standin "$tmp/sd.pid"
    [ -n "$ds" ] || ko e2e-$site-id "ps gave no start time for the stand-in"
    left() { if [ $site = group ]; then group_left "$@"; else lock_left id "$@"; fi; }
    for how in other none nops; do
        case $how in
            other) got=$(FAILED=" "; left $dp 'Thu Jan  1 00:00:00 2026' > /dev/null; printf '%s' "$FAILED");;
            none) got=$(FAILED=" "; left $dp '' > /dev/null; printf '%s' "$FAILED");;
            nops) got=$(ps() { return 1; }; FAILED=" "; left $dp "$ds" > /dev/null; printf '%s' "$FAILED");;
        esac
        # read with another start time it fails nothing; with none, or with ps giving no answer, the check cannot
        # tell, and that fails the case (FIX171, round 1); none of the three gets a KILL
        if [ $how = other ]; then want=" "; else want=" e2e-$site "; fi
        [ "$got" = "$want" ] || ko e2e-$site-id "$how: the case's failures were '$got', not '$want'"
        standin_hit e2e-$site-id "$how: a KILL went to a process that is not the one read"
    done
    got=$(FAILED=" "; left $dp "$ds" > /dev/null; printf '%s' "$FAILED")
    [ "$got" = " e2e-$site " ] || ko e2e-$site-id "own: the process read, left running, did not fail the case:$got"
    n=0; while kill -0 $dp 2>/dev/null && [ $n -lt 30 ]; do sleep 0.1; n=$((n+1)); done
    kill -0 $dp 2>/dev/null && ko e2e-$site-id "own: the process read, left running, was not KILLed"
    wait $sp 2>/dev/null
done
unset -f left
stray=$(stray_why)
[ -z "$stray" ] || bad "the reasons name cases that did not fail: $stray(a stand-in's reasons reached the summary)"
if [ "$FAILED" != " " ]; then bad "assertions failed on the real code:$FAILED"; [ "${VERBOSE:-0}" != 0 ] || printf '%s' "$KO_WHY"; fi
# the scratch scenarios the generator writes into scripts/pins/scenarios are ignored by git (and the check fails without the rule)
ign() { grep -qxF '/scripts/pins/scenarios/mfxr-*.cfg' "$1"; }
ign "$root/.gitignore" || bad "no .gitignore rule for the generator's scratch scenarios"
printf '/release/\n' > "$tmp/noign"; if ign "$tmp/noign"; then bad "the ignore check passes without the rule"; fi
[ "${MFX_REAL_ONLY:-0}" = 0 ] || { [ "$fail" -ne 0 ] || echo "check-metalfx-report: real code ok (mutants skipped)"; _ok=1; exit $fail; }

# the check on itself (FIX186 slice 2, round 3): a copy of this file whose decoy_end does not restore KO_WHY must fail the
# assertion that the reasons name only cases that failed (the decoys on the real code call ko on purpose); the copy runs
# the blocks of e2e-group, whose decoys are in the group "run", on the real code only (TASK306: not the whole group)
if [ -n "$msk" ]; then
    ns=$((ns+1))
elif python3 -I "$HELP" mutate "$0" "$tmp/self-mutant.sh" 'cd "$(dirname "$0")''/.."' "cd \"$root\"" 'FAILED=$df; KO_WHY''=$dk; VERBOSE=$dv' 'FAILED=$df; VERBOSE=$dv' > "$tmp/self-mutant.log"; then
    out=$(MFX_GROUPS=run MFX_ONLY=e2e-group MFX_REAL_ONLY=1 VERBOSE=0 bash "$tmp/self-mutant.sh" 2>&1); rc=$?
    { [ $rc -ne 0 ] && case $out in *"the reasons name cases that did not fail: e2e-"*) true;; *) false;; esac; } || bad "decoy-kowhy-kept: the copy that does not restore KO_WHY was not refused (rc $rc): $(printf '%s' "$out" | tail -3 | tr '\n' ' ' | cut -c1-300)"
else
    bad "decoy-kowhy-kept: $(cat "$tmp/self-mutant.log")"
fi
# the same for FIX204: a copy whose sec() leaves the blank before the load note in must fail chunk-load, the full run's
# rows read under load against the chunks read on this host (the copy runs the blocks of chunk-load on the real code only)
if [ -n "$msk" ]; then
    ns=$((ns+1))
elif python3 -I "$HELP" mutate "$0" "$tmp/self-mutant-load.sh" 'cd "$(dirname "$0")''/.."' "cd \"$root\"" "sed -e 's/ "'\[measured under'' load' "sed -e 's/"'\[measured under'' load' > "$tmp/self-mutant-load.log"; then
    out=$(MFX_GROUPS=run MFX_ONLY=chunk-load MFX_REAL_ONLY=1 VERBOSE=0 bash "$tmp/self-mutant-load.sh" 2>&1); rc=$?
    { [ $rc -ne 0 ] && case $out in *"failed: chunk-load ("*) true;; *) false;; esac; } || bad "chunk-load-blank-kept: the copy that keeps the blank before the load note was not refused (rc $rc): $(printf '%s' "$out" | tail -3 | tr '\n' ' ' | cut -c1-300)"
else
    bad "chunk-load-blank-kept: $(cat "$tmp/self-mutant-load.log")"
fi
# and for TASK271: a copy whose --mutant-inputs leaves out scripts/lib/outpath.py, which mutants edit, must fail
if [ -n "$msk" ]; then
    ns=$((ns+1))
elif python3 -I "$HELP" mutate "$0" "$tmp/self-mutant-inputs.sh" 'cd "$(dirname "$0")''/.."' "cd \"$root\"" 'scripts/lib/outpath.py scripts''/lib/gpu_ms.awk' 'scripts/lib/gpu_ms.awk' > "$tmp/self-mutant-inputs.log"; then
    out=$(MFX_GROUPS=path MFX_ONLY=relative MFX_REAL_ONLY=1 VERBOSE=0 bash "$tmp/self-mutant-inputs.sh" 2>&1); rc=$?
    { [ $rc -ne 0 ] && case $out in *"outpath.py: No such file"*) true;; *) false;; esac; } || bad "input-unlisted: the copy that does not list outpath.py was not refused (rc $rc): $(printf '%s' "$out" | tail -3 | tr '\n' ' ' | cut -c1-300)"
else
    bad "input-unlisted: $(cat "$tmp/self-mutant-inputs.log")"
fi

# mutants: one change of the line each assertion covers; the covered assertion must fail
nm=0
mutant() { # name covered-id file(py|c|lib|out) old new [old new]...: runs in the background, result in $tmp/res-<name>
    # (lib: the tree's copy of scripts/lib/bounded.py, which the generator imports, is the one changed;
    # out: the tree's copy of scripts/lib/outpath.py, its output-path check and sh_group, TASK289)
    local name=$1 id=$2 kind=$3; shift 3
    case " ${MFX_MUTANTS:-} " in "  "|*" $name "*) ;; *) return;; esac  # MFX_MUTANTS="a b": only these (while iterating)
    if [ -n "$msk" ]; then  # the mutants left out: the change is made, and nothing runs
        local from="$SRC/mfx.py"
        if [ "$kind" = lib ]; then from="$root/scripts/lib/bounded.py"; elif [ "$kind" = out ]; then from="$root/scripts/lib/outpath.py"; elif [ "$kind" = c ]; then from="$SRC/ssim.c"; fi
        python3 -I "$HELP" mutate "$from" "$tmp/skip.out" "$@" > "$tmp/skip.log" || bad "mutant $name: $(cat "$tmp/skip.log")"
        ns=$((ns+1))
        return
    fi
    nm=$((nm+1))
    # two at a time (TASK306): the check is one slot of the gate's pool, and more would slow the checks beside it
    while [ "$(jobs -r | wc -l | tr -d ' ')" -ge 2 ]; do sleep 0.2; done
    (
        # the mutant lives in a tree of its own (scripts/metalfx-report, scripts/pins/scenarios), so that
        # the generator's root is the mutant's and no two mutants share a scenarios folder
        mdir="$tmp/mut-$name"; sub="$mdir/scripts/metalfx-report"; ssrc="$SRC/ssim.c"
        mkdir -p "$mdir/w"; mktree "$mdir" "$SRC/mfx.py"
        if [ "$kind" = py ]; then
            python3 -I "$HELP" mutate "$SRC/mfx.py" "$sub/mfx.py" "$@" > "$mdir/log" || { echo "bad	mutant $name: $(cat "$mdir/log")" > "$tmp/res-$name"; exit 0; }
        elif [ "$kind" = lib ]; then
            python3 -I "$HELP" mutate "$root/scripts/lib/bounded.py" "$mdir/scripts/lib/bounded.py" "$@" > "$mdir/log" || { echo "bad	mutant $name: $(cat "$mdir/log")" > "$tmp/res-$name"; exit 0; }
        elif [ "$kind" = out ]; then
            python3 -I "$HELP" mutate "$root/scripts/lib/outpath.py" "$mdir/scripts/lib/outpath.py" "$@" > "$mdir/log" || { echo "bad	mutant $name: $(cat "$mdir/log")" > "$tmp/res-$name"; exit 0; }
        else
            python3 -I "$HELP" mutate "$SRC/ssim.c" "$mdir/ssim.c" "$@" > "$mdir/log" || { echo "bad	mutant $name: $(cat "$mdir/log")" > "$tmp/res-$name"; exit 0; }
            ssrc="$mdir/ssim.c"
        fi
        FAILED=" "
        case $id in
            git-*|link-*|unwritable|relative|write-link) g=path;;
            plan-*|accepted-*|family-*) g=plan;;
            probe-*|timed-*|engine-*) g=engine;;
            cfg-*) g=cfg;;
            frames-*|stats-*) g=frames;;
            name-*|crop-*|host-*|ext-*|report-*|load-*) g=report;;
            io-*|record-*|clear-*) g=io;;
            e2e-lock*) g=lock;;
            build-*|rdir-*|crops-*|e2e-*|run-*|chunk-*) g=run;;
            ssim-*) g=ssim;;
            *) g=report;;
        esac
        assertions "$sub" "$ssrc" "$mdir/w" "$g" "$id" > "$mdir/out" 2>&1
        case $FAILED in
            *" $id "*) echo "ok	mutant $name killed ($id)" > "$tmp/res-$name";;
            *) echo "bad	mutant $name survived: $id did not fail (failed:$FAILED)" > "$tmp/res-$name";;
        esac
    ) &
}

mutant git-dotgit-off git-dotgit out 'if os.path.lexists(os.path.join(d, ".git")):' 'if False:'
mutant git-tree-off git-tree out 'if os.path.lexists(os.path.join(d, ".git")):' 'if False:' 'if _git_says_inside(deepest):' 'if False:'
mutant git-answer-ignored git-true out 'return out == "true"' 'return False'
mutant git-fail-open git-fail out 'raise Refuse("git failed (%s): the output path cannot be checked" % p.stderr.strip()[:200])' 'return False'
mutant link-allowed-mid link-mid out 'if stat.S_ISLNK(st.st_mode):' 'if stat.S_ISLNK(st.st_mode) and i == len(parts) - 1:' 'if not stat.S_ISDIR(st.st_mode):' 'if False:'
mutant link-allowed-last link-last out 'if stat.S_ISLNK(st.st_mode):' 'if stat.S_ISLNK(st.st_mode) and i < len(parts) - 1:' 'if not stat.S_ISDIR(st.st_mode):' 'if False:'
mutant unwritable-allowed unwritable out 'if not os.access(deepest, os.W_OK | os.X_OK):' 'if False:'
mutant relative-allowed relative out 'if not path or "\0" in path or not os.path.isabs(path):' 'if not path:' 'if not os.access(deepest, os.W_OK | os.X_OK):' 'if False:'
mutant write-follows-link write-link py 'os.O_WRONLY | os.O_CREAT | os.O_NOFOLLOW' 'os.O_WRONLY | os.O_CREAT'
mutant every-default-60 plan-every py 'DEFAULT_EVERY = 30' 'DEFAULT_EVERY = 60'
mutant every-default-literal plan-every py 'default=DEFAULT_EVERY)' 'default=60)'
mutant dupset-all-kept plan-dupset py 'if not (SET_LINE_RE.fullmatch(l) and last[SET_LINE_RE.fullmatch(l).group(1)] != i)' 'if True'
mutant record-skip-kept e2e-record-skip py 'rows = [r for r in rows if (r[0], r[1]) not in long_rows]' 'rows = rows'
mutant record-fixed-stale e2e-record-skip py 'PINS_FIXED_WORDS = 1 + 3 + 9 + 33 + 3 + 3 + 2' 'PINS_FIXED_WORDS = 1 + 3 + 9 + 30 + 3 + 3 + 2'
mutant look-left-on e2e-script py '{**ctx.defaults, **ORIGINAL_LOOK}' 'ctx.defaults'
mutant dupset-first plan-dupset py 'last[m.group(1)] = i' 'last.setdefault(m.group(1), i)'
mutant absent-runs plan-absent py 'gone = [k for k, _ in o["set"] if k not in cvars]' 'gone = []'
mutant scenario-absent-runs plan-absent py 'gone = sorted(c for c in scenarios[sc] if c not in cvars and c.startswith(GATING_PREFIXES))' 'gone = []'
mutant present-skipped plan-present py 'gone = [k for k, _ in o["set"] if k not in cvars]' 'gone = [k for k, _ in o["set"]]'
mutant mode-unchecked plan-modes py 'elif not (0 <= m <= MAX_MODE) or not ((modes >> m) & 1):' 'elif not (0 <= m <= MAX_MODE):'
mutant mode-unbounded plan-bound py 'elif not (0 <= m <= MAX_MODE) or not ((modes >> m) & 1):' 'elif not ((modes >> m) & 1):'
mutant cvarlist-by-mention plan-noise py "CVARLIST_RE = re.compile(r'^[ *][ U][ S][ L-] ([A-Za-z0-9_]+) \"(.*)\"\$')" "CVARLIST_RE = re.compile(r'.*?([A-Za-z0-9_]+) \"(.*)\"\$')"
mutant readback-any accepted-no py 'return abs(float(asked) - float(got)) < 1e-6' 'return True'
mutant readback-none accepted-yes py 'return abs(float(asked) - float(got)) < 1e-6' 'return False'
mutant readback-missing accepted-missing py 'if k not in readback:' 'if False:'
mutant probe-status-ignored probe-status py 'if st != 0:
        raise RuntimeError("the probe run exited' 'if False:
        raise RuntimeError("the probe run exited'
mutant validation-unchecked probe-validation py 'if VALIDATION_ON not in text:' 'if False:'
mutant no-fps-passes timed-nofps py 'raise RuntimeError("no timedemo result (%s)" % log)' 'return 0.0, text'
mutant load-limit-high load-mark py 'LOAD_QUIET = 8.0 ' 'LOAD_QUIET = 800.0 '
mutant load-always load-quiet py 'if loads and max(loads) > LOAD_QUIET:' 'if loads:'
mutant rewrite-refused report-rewrite out 'if file and i == len(parts) - 1 and stat.S_ISREG(st.st_mode):' 'if False:'
mutant base64-scanned ext-b64 py 'doc = re.sub(r'"'"'(src="data:image/png;base64,)[A-Za-z0-9+/=]*'"'"', r"\1", doc)' 'pass'
mutant scenario-gated-by-any-cvar plan-present py 'if c not in cvars and c.startswith(GATING_PREFIXES))' 'if c not in cvars)'
mutant second-host-hidden host-both py 'cells, _ = host_cell(h, sc, oid)' 'cells, _ = host_cell(hosts[0], sc, oid)'
mutant range-collapsed host-range py 't = ("%.*f" % (nd, lo)) if lo == hi else' 't = ("%.*f" % (nd, lo)) if True else'
mutant other-host-images host-images py 'png = read_crop(local["where"][(oid, sc)], sc, oid)' 'png = read_crop(others[-1] if others else rdirs[0], sc, oid)'
mutant times-note-off host-times py '% TIMES_NOTE)' '% "")'
mutant external-allowed ext-refuse py 'raise Refuse("the report would refer outside itself: %r" % ext[:3])' 'pass'
mutant external-emitted ext-none py 'raise Refuse("the report would refer outside itself: %r" % ext[:3])' 'pass' 'p.append("</main></body></html>\n")' 'p.append("<link rel=stylesheet href=x.css></main></body></html>\n")'
mutant report-in-tree report-path py 'outp = check_out_path(os.path.abspath(out_html), file=True)' 'outp = os.path.abspath(out_html)'
mutant defaults-unemitted cfg-defaults py 'for k, v in sorted({**ctx.defaults, **ORIGINAL_LOOK}.items()) + list(scenario_sets) + list(extra_sets):' 'for k, v in list(scenario_sets) + list(extra_sets):'
mutant defaults-after cfg-defaults py 'for k, v in sorted({**ctx.defaults, **ORIGINAL_LOOK}.items()) + list(scenario_sets) + list(extra_sets):' 'for k, v in list(scenario_sets) + list(extra_sets) + sorted(ctx.defaults.items()):'
mutant args-set-pairs cfg-many py 'a += ["+exec", RUN_CFG]' 'a += ["+exec", RUN_CFG]
    for l in text.split("\n")[1:-1]:
        a += ["+set"] + l.split()[1:]'
mutant args-set-pairs-run e2e-args py 'a += ["+exec", RUN_CFG]' 'a += ["+exec", RUN_CFG]
    for l in text.split("\n")[1:-1]:
        a += ["+set"] + l.split()[1:]'
mutant script-not-exec e2e-args py 'a += ["+exec", RUN_CFG]' 'a += []'
mutant script-not-written e2e-script py 'write_atomic(run_cfg_path(ctx), text.encode())' 'pass'
mutant script-through-link cfg-link py 'write_atomic(run_cfg_path(ctx), text.encode())' 'write_file(run_cfg_path(ctx), text.encode())'
mutant script-not-checked-probe probe-noexec py 'check_script_ran(text, log)
    if st != 0:' 'if st != 0:'
mutant script-not-checked-timed timed-noexec py 'check_script_ran(text, log)
    m = TIMEDEMO_RE.search(text)' 'm = TIMEDEMO_RE.search(text)'
mutant script-not-checked-run e2e-noexec py 'def check_script_ran(text, log):' 'def check_script_ran(text, log):
    return'
mutant bin-relative e2e-relative py 'ctx.bin = os.path.abspath(a.bin or os.environ.get("PINS_BIN") or os.path.join(ROOT, "release", "quake2"))' 'ctx.bin = a.bin or os.environ.get("PINS_BIN") or os.path.join(ROOT, "release", "quake2")'
mutant record-limit-unchecked e2e-record-limit py 'check_records(ctx.scen_dir, options, scen)' 'pass'
mutant record-limit-lax e2e-record-limit py 'if n > RECORD_LIMIT:
            raise Refuse("the record' 'if n > 10 * RECORD_LIMIT:
            raise Refuse("the record'
mutant plan-record-uncounted plan-args py '(record_argc(scenario_body(scen_dir, sc, by[oid])), "record of %s with %s" % (sc, oid))' '(0, "record of %s with %s" % (sc, oid))'
mutant restore-script-first cfg-restore-order py "try:  # the owner's config goes back first; the run's console script goes after it, whatever happens
            self._remove(self.path)" "self._remove(os.path.join(os.path.dirname(self.path), RUN_CFG))
        try:
            self._remove(self.path)"
mutant name-prefix-match cfg-unsafe py 'if not CVAR_RE.fullmatch(k):' 'if not CVAR_RE.match(k):'
mutant value-prefix-match cfg-unsafe py 'if not VALUE_RE.fullmatch(v):' 'if not VALUE_RE.match(v):'
mutant script-kept-restore cfg-script-restore py 'self._remove(os.path.join(os.path.dirname(self.path), RUN_CFG))  # the console script of the run goes with it' 'pass'
mutant script-kept-hold cfg-script-hold py 'self._remove(os.path.join(os.path.dirname(self.path), RUN_CFG))  # one a killed run left' 'pass'
mutant script-value-unchecked cfg-unsafe py 'if not VALUE_RE.fullmatch(v):' 'if False:'
mutant script-name-unchecked cfg-unsafe py 'if not CVAR_RE.fullmatch(k):' 'if False:'
mutant script-fixed-settable cfg-fixed py 'if k in FIXED_NAMES:' 'if False:'
mutant chunk-dup-allowed chunk-dup py 'raise Refuse("the row %s %s is in both %s and %s" % (key[0], key[1], where[key], h["dir"]))' 'pass'
mutant family-first-name build-family py 'nums = [int(n) for n in re.findall(r"apple(\d+)", fm.group(1))] if fm else []' 'nums = [int(n) for n in re.findall(r"apple(\d+)", fm.group(1))][:1] if fm else []'
mutant family-last-token-shuffled family-shuffled py 'return "apple%d" % max(nums) if nums else "unknown"' 'return "apple%d" % nums[-1] if nums else "unknown"'
mutant family-last-token-truncated family-truncated py 'return "apple%d" % max(nums) if nums else "unknown"' 'return "apple%d" % nums[-1] if nums else "unknown"'
mutant chunk-commit-unchecked chunk-commit py 'if h["meta"].get(k, "") != first["meta"].get(k, ""):' 'if False:'
mutant chunk-size-unchecked chunk-size py 'CHUNK_SAME = ("host", "commit", "tree", "build", "device", "family", "modes", "size", ' 'CHUNK_SAME = ("host", "commit", "tree", "build", "device", "family", "modes", '
mutant chunk-crops-first chunk-merge py 'png = read_crop(local["where"][(oid, sc)], sc, oid)' 'png = read_crop(rdirs[0], sc, oid)'
mutant chunk-first-only chunk-merge py 'res.append(r)' 'res.append(r) if h is first else None'
mutant defaults-no-gating cfg-defaults py 'names = set(c for c in base_cv if c.startswith(GATING_PREFIXES) and c in archived)' 'names = set()'
mutant defaults-not-only-archived cfg-defaults py 'names = set(c for c in base_cv if c.startswith(GATING_PREFIXES) and c in archived)' 'names = set(c for c in base_cv if c.startswith(GATING_PREFIXES))'
mutant archived-any-flag cfg-defaults py "ARCHIVED_RE = re.compile(r'^\\*[ U]" "ARCHIVED_RE = re.compile(r'^[ *][ U]"
mutant defaults-noset cfg-defaults py 'if c in base_cv and c not in noset and c not in RENDERER_REPORTED' 'if c in base_cv and c not in RENDERER_REPORTED'
mutant defaults-modes cfg-defaults py 'if c in base_cv and c not in noset and c not in RENDERER_REPORTED' 'if c in base_cv and c not in noset'
mutant args-unbounded cfg-limit py 'if len(a) > MAX_ENGINE_ARGS:' 'if False:'
mutant cfg-not-cleared cfg-clear py 'ctx.cfg.clear()  # the run starts' 'pass  # the run starts'
mutant owner-not-set-aside cfg-restored py 'os.rename(self.path, self.saved)' 'pass'
mutant restore-noop cfg-restored py 'if not self.held:
            return' 'return'
mutant recover-off cfg-recover py 'belongs to a run that was killed
        if os.path.lexists(self.saved):' 'belongs to a run that was killed
        if False:'
mutant pair-by-name frames-pair py 'k = f[:-4].rsplit("-", 1)[-1]' 'k = f'
mutant order-by-string frames-order py 'return sorted(frames, key=int)' 'return sorted(frames)'
mutant stats-one-word stats-multi py 'reset [a-z ]+, scaler' 'reset \w+, scaler'
mutant gpu-last-buffer e2e-gpu py '(ms = gpu_ms_frame($0)) >= 0 { printf "%.10g\\n", ms }' '/ frame$/ { printf "%s\\n", $3 }'
mutant gpu-cut-line-dropped e2e-gpu-cut py '; exit 1 } }' ' } }'
mutant stats-timed-only stats-multi py 'scaler (?:([0-9.]+) ms|not timed)' 'scaler ([0-9.]+) ms'
mutant probe-failure-ends probe-skip py 'except RuntimeError as e:
            skipped.append((oid' 'except ZeroDivisionError as e:
            skipped.append((oid'
mutant record-bin-unset record-bin py ', "PINS_BIN": ctx.bin})' '})'
mutant scratch-left record-scratch py 'os.remove(cfg)' 'pass'
mutant scratch-kept clear-scratch py 'raise Refuse("%s is in the way and is not a regular file" % p)
            os.unlink(p)' 'raise Refuse("%s is in the way and is not a regular file" % p)
            pass'
mutant name-unchecked name-abs py 'if not NAME_RE.match(r["option"]) or not NAME_RE.match(r["scenario"]):' 'if False:'
mutant status-unchecked name-status py 'if r["status"] not in ("ok", "error"):' 'if False:'
mutant crop-name-unchecked crop-plain py 'if not NAME_RE.match(sc) or not NAME_RE.match(oid):
        return None' 'if False:
        return None'
mutant crop-follows-link crop-plain py 'os.path.join(cdir, "%s__%s.png" % (sc, oid)), os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)' 'os.path.join(cdir, "%s__%s.png" % (sc, oid)), os.O_RDONLY | os.O_NONBLOCK)'
mutant crop-dir-link crop-plain py 'if not stat.S_ISDIR(os.lstat(cdir).st_mode):' 'if False:'
mutant crop-fifo crop-plain py 'if not stat.S_ISREG(os.fstat(fd).st_mode):
            return None' 'if False:
            return None'
mutant crop-any-status crop-status py 'if not any(r["option"] == oid and r["scenario"] == sc and r["status"] == "ok" for r in local["res"]):' 'if False:'
mutant fifo-opened io-fifo py 'if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise ValueError("%s: not a regular file" % path)' 'if False:
            raise ValueError("%s: not a regular file" % path)'
mutant write-through-link io-hardlink py 'write_atomic(outp, doc.encode("utf-8"))' 'write_file(outp, doc.encode("utf-8"))'
mutant stale-build-passes build-stale py 'raise Refuse("the build in %s is out of date' 'print("the build in %s is out of date'
mutant build-unchecked build-stale py 'if ctx.tree is not None:
        check_build(ctx.tree)' 'if False:
        check_build(ctx.tree)'
mutant commit-of-checkout build-commit py 'commit, dirty = engine_commit(ctx.tree)' 'commit, dirty = engine_commit(os.path.dirname(os.path.dirname(HERE)))'
mutant unchecked-not-said build-unknown py 'ctx.build_note = "not checked: " + why' 'ctx.build_note = "checked"'
mutant rdir-replaced-silently rdir-exists py 'if os.path.lexists(rdir) and not replace:' 'if False:'
mutant crops-kept crops-stale py '            os.unlink(f)
    return rdir' '            pass
    return rdir'
mutant config-not-restored e2e-restored py 'ctx.cfg.restore()' 'pass'
mutant no-sigterm-handler e2e-sigterm py 'for s in (signal.SIGTERM, signal.SIGHUP):' 'for s in ():'
mutant ssim-no-covariance ssim-one c 's = ((2 * ma * mb + c1) * (2 * cov + c2))' 's = ((2 * ma * mb + c1) * (2 * cov * 0 + c2))'
mutant ssim-always-one ssim-less c 'sum += s;' 'sum += 1.0;'
mutant ssim-size-ignored ssim-mismatch c 'size mismatch %dx%d vs %dx%d\n", a.w, a.h, b.w, b.h); return 3;' 'size mismatch %dx%d vs %dx%d\n", a.w, a.h, b.w, b.h); return 0;'
mutant ssim-missing-ok ssim-missing c 'if (!read_luma(argv[1], &a) || !read_luma(argv[2], &b)) return 3;' 'if (!read_luma(argv[1], &a) || !read_luma(argv[2], &b)) return 0;'

mutant newer-config-deleted cfg-both py 'os.rename(self.path, newer)' 'os.unlink(self.path)'
mutant newer-config-overwritten cfg-both py 'os.rename(self.path, newer)' 'pass'
mutant lock-bin-off run-lock-bin py 'fds.append(take_lock(bindir, "the engine binary directory"))' 'pass'
mutant lock-scen-off run-lock-scen py 'fds.append(take_lock(ctx.pins_scen_dir, "the scenarios folder of this checkout"))' 'pass'
mutant lock-blocking run-lock-bin py 'fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)' 'fcntl.flock(fd, fcntl.LOCK_EX)'
mutant lock-fails-open run-lock-bin py 'raise Refuse("another run holds %s (%s), or it cannot be locked (%s): one run per %s at a time" % (what, path, e, what))' 'return -1'
mutant quality-vs-itself e2e-quality py 'diff_frames(ctx, nat[k], fr[k])' 'diff_frames(ctx, nat[k], nat[k])'
mutant crop-is-native e2e-crop py 'img = nimg if oid == "native" else read_tga(frames_by_index(pins[oid])[mid])' 'img = nimg'
mutant crop-frame-first e2e-index py 'mid = nkeys[len(nkeys) // 2]' 'mid = nkeys[0]'
mutant engine-drain-dropped engine-exit-log py 'while time.monotonic() < end and select.select([master], [], [], 0)[0]:' 'while False:'
mutant engine-slave-closed-early engine-exit-log py '            p.send_signal(signal.SIGTERM)  # a signal that came before p was set
' '            p.send_signal(signal.SIGTERM)  # a signal that came before p was set
        os.close(slave)
        slave = os.open(os.devnull, os.O_RDONLY)
'
mutant engine-log-unguarded engine-held-log py '        finally:  # the log is written, and a signal noted is raised, on any way out' '        except KeyboardInterrupt:  # the log is written on a Ctrl-C alone'
mutant engine-signal-raised engine-held-log py '            signal.signal(s, on_signal)
' '            pass
'
# review round 1: the handlers put in before the try (N1), and the drain with no bound but an empty pty (I2)
mutant engine-install-outside-try engine-install-term py '    old = {}
    try:
' '    old = {s: signal.signal(s, on_signal) for s in (signal.SIGINT, signal.SIGTERM)}
    try:
' '            old[s] = signal.getsignal(s)
            signal.signal(s, on_signal)
' '            pass
'
mutant engine-drain-unbounded engine-escaped-log py 'while time.monotonic() < end and select.select([master], [], [], 0)[0]:' 'while select.select([master], [], [], 0)[0]:'
mutant stop-wait-unfloored e2e-lock-grace out 'return max(2 * g, g + 5) + 5' 'return 2 * g + 5'
mutant stop-wait-leading-zero e2e-lock-grace out 're.match(r"(0|[1-9][0-9]{0,8})\Z", g)' 're.match(r"[0-9]{1,9}\Z", g)'
mutant stop-wait-cap9 e2e-lock-grace out 're.match(r"(0|[1-9][0-9]{0,8})\Z", g)' 're.match(r"(0|[1-9][0-9]*)\Z", g)'
mutant stop-wait-outlives-lock e2e-lock out 'if LOCK_HELD:' 'if False:'
mutant lock-self-off e2e-lock-wait py 'os.execv("/bin/sh", cmd)' 'off = "mutant"'
mutant lock-lc-all-lost e2e-lock-wait py 'lc = ["LC_ALL=" + e["LC_ALL"]] if "LC_ALL" in e else ["-u", "LC_ALL"]' 'lc = []'
mutant lock-off-silent e2e-lock-off py 'print("metalfx-report: the host lock is off: " + off, file=sys.stderr)' 'pass'
mutant mode3-undeclared e2e-mode3 py 'return "// log-line " + NO_EFFECT_LINE + "\n" + body' 'return body'
mutant mode3-any-effect e2e-mode3 py 'all(same_value("0", sets.get(c, "0")) for c in EFFECT_CVARS)' 'True'
mutant mode3-any-mode e2e-mode3 py 'return same_value("3", sets.get("r_metalfx", "0")) and' 'return'
mutant mode3-sun-forgotten e2e-mode3-sun py '"r_rt_sun", ' ''
mutant mode3-lowsky-named e2e-mode3-lowsky py '"r_rt_sun", ' ''
mutant own-line-kept e2e-own-line py 'body = body.replace("// log-line " + NO_EFFECT_LINE + "\n", "")' 'pass'
mutant own-line-two e2e-own-line py 'elif runs_as_two(body) and' 'elif False and'
mutant reason-tab e2e-reason-tab py 'cell(why)' 'why'
mutant error-tab e2e-error-tab py 'cell(r["error"][:300])' 'r["error"][:300]'
mutant device-tab e2e-device-tab py 'cell(dm.group(1).strip())' 'dm.group(1).strip()'
mutant mode3-line-stale e2e-mode3 py 'runs without a ray-traced effect as 2 (temporal)"' 'runs without an effect as 2 (temporal)"'
mutant denoiser-unread e2e-no-denoiser py 'if good and lacks:' 'if False:'
mutant denoiser-reason-lost e2e-no-denoiser py 'good, why = False, lacks.group(0).strip()' 'good, why = False, "the device"'
mutant refused-takes-all e2e-refused py 'if oid == "native":
                        raise' 'if True:
                        raise'
mutant refused-native-kept e2e-refused py 'if oid == "native":
                        raise' 'if False:
                        raise'
mutant refused-unsaid e2e-refused py 'errors.append("%s %s: %s" % (sc, oid, e))' 'pass'
mutant refused-tail-only e2e-refused py 'out[:200] + " ... " + out[-95:]' 'out[-300:]'
mutant pins-no-group e2e-group py 'rc, out = sh_group([os.path.join(ROOT, "scripts", "pins.sh"), "record", "metal", name], cwd=ROOT, env=env, timeout=900)' 'rc, out = sh([os.path.join(ROOT, "scripts", "pins.sh"), "record", "metal", name], cwd=ROOT, env=env)'

if [ -n "$msk" ]; then
    [ "$fail" -ne 0 ] || echo "check-metalfx-report: ok (real code; $ns mutants made and not run: CHECK_METALFX_REPORT_MUTANTS=0, no file they edit changed)"
    _ok=1
    exit $fail
fi
wait
for r in "$tmp"/res-*; do
    line=$(cat "$r")
    case $line in ok*) [ "${VERBOSE:-0}" = 0 ] || echo "${line#ok	}";; *) bad "${line#bad	}";; esac
done
[ "$(ls "$tmp"/res-* | wc -l | tr -d ' ')" -eq "$nm" ] || bad "a mutant run left no result"
if [ "$fail" -eq 0 ]; then echo "check-metalfx-report: ok ($nm mutants killed)"; fi
_ok=1
exit $fail
