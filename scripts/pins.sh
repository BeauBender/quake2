#!/bin/bash
# scripts/pins.sh -- the renderer-API pin harness driver (TASK27; INFORM8/9).
# bash 3.2. Records reference frames from a renderer over a scenario, compares
# a candidate renderer against them, and self-tests without game data.
#
#   pins.sh record  <renderer> <scenario> [--run N] [--replace]
#   pins.sh compare <renderer> <scenario> [--ref <renderer>] [--ref-id <dir>]
#                   [--run N | --cand-id <dir>] [--threshold T] [--bad-threshold B]
#   pins.sh references <set> [--ref <renderer>] [--scenario <s>] [--record]
#   pins.sh replay  <renderer> <scenario> [--trace-of <renderer>] [--ref-id <dir>]
#                   [--run N] [--replace]
#   pins.sh footprint <scenario> --off <dir|id> --on <dir|id> [--renderer r] [--mask-dir d]
#                   [--delta n] [--band 'metric lo..hi']... [--out dir]
#   pins.sh where   <scenario> --off <dir|id> --on <dir|id> --out <dir> [--renderer r]
#                   [--mask-dir d] [--top N] [--delta n]
#   pins.sh check-content                      the scenarios README's content tags, against the cfg files
#   pins.sh check-text <trace> [demo [every]]  a captured frame with text the demo's table does not declare (FIX157)
#   pins.sh scenario-args <file.cfg>           a scenario's cvars, "<cvar> <value>" a line, or its refusal (FIX122)
#   pins.sh judge-log <file.cfg> <log> [line...]   whether the engine's log of a run of the scenario is accepted (FIX372)
#   pins.sh timing-refusals                    the renderer lines that a timed run of the bench refuses, a text a line (FIX388)
#   pins.sh make-demo <name> [--replace]       make demos/<name>.dm2 beside the binary
#   pins.sh list                               what the store holds
#   pins.sh selftest [case...]                 no engine, no game data
#   pins.sh evidence <renderer> <scenario> [--ref r] [--ref-id d] [--run N | --cand-id d] [--card ID] | --synthetic [--card ID] [--noise BYTES]
#   pins.sh evidence-publish <manifest> [file...]   upload one evidence set to the pr-evidence pre-release
#   pins.sh evidence-selftest                  the evidence encoder and the publish refusals, offline
#
# Names (renderer, scenario) match [a-z0-9_][a-z0-9_-]*, e.g. metal, rt-ao.
#
# Environment:
#   PINS_STORE    the pin store, never inside this repository or any other
#                 git work tree (INFORM9; record and compare refuse it).
#                 Default: ~/.quake2-pins
#   PINS_BASEDIR  the directory holding baseq2/ (owner game data, never committed)
#   PINS_BIN      engine binary. Default: release/quake2 of this checkout, which
#                 record refuses when "make -q" says it or its renderer
#                 module is out of date with the source. A binary named here
#                 adds its checksum to the pin id; compare needs the same value.
#   PINS_DEMO     what every scenario plays: a demo, a file name under demos/
#                 ([A-Za-z0-9_][A-Za-z0-9_.-]*.dm2), or a cinematic, a file
#                 name under video/ (the same pattern ending in .cin, for the
#                 cinematic scenario, which needs a .cin and refuses a .dm2;
#                 every other scenario refuses a .cin). Default: demo1.dm2
#   PINS_WIDTH, PINS_HEIGHT   capture size. Default: 640 x 480
#   PINS_EVERY    capture every Nth rendered frame. Default: 30
#   PINS_TIMEOUT  seconds before a run is killed. Default: 600
#   PINS_DIFF     comparator. Default: scripts/pins/framediff.c, built on demand.
#                 Contract: "<diff> a.tga b.tga --threshold T --bad-threshold B"
#                 prints score=... bad=..., exit 0 when both are at or under
#                 their thresholds, 2 when either is over.
#   PINS_DRYRUN   print the engine command line for "record" and stop
#   PINS_TRACE    0: record no renderer-API trace. Default: record writes
#                 trace.q2r beside the frames (the engine's pins_record)
#   PINS_SEED     1 to 9 digits, no leading zero (0 itself is accepted):
#                 the engine's pins_seed, a fixed PRNG seed
#                 applied at each map registration, so particles and
#                 explosions draw the same random numbers on every record.
#                 Needs the trace (not PINS_TRACE=0). Default: unset, the
#                 seed comes from OS entropy as in a normal client
#   PINS_HIDPI    1: the engine runs with vid_highdpiaware 1, so on a display
#                 of pixel density 2 the PINS_WIDTH x PINS_HEIGHT window
#                 draws and captures twice that size in pixels (record and
#                 make-demo; replay refuses it, a trace is replayed at
#                 PINS_WIDTH x PINS_HEIGHT). Default: unset or 0, the engine
#                 runs with vid_highdpiaware 0 and captures PINS_WIDTH x
#                 PINS_HEIGHT on any display. Only 1 is part of the pin id,
#                 so a pin made without it keeps its id. The value is
#                 written as "hidpi 0" or "hidpi 1" into the pin's
#                 settings.txt (a record) or replay.txt (a replay)
#   PINS_EVIDENCE_DIR     where evidence writes its sets, never inside the
#                 pin store. Default: evidence/ of this checkout (git-ignored)
#   PINS_EVIDENCE_REPO    owner/name evidence-publish uploads to. Default: the
#                 GitHub repository of the origin remote
#   PINS_EVIDENCE_BUDGET  bytes per evidence file. Default: 4000000. A larger
#                 value raises the size cap: evidence writes it into the
#                 manifest's budget, and publish allows the smaller of the two
#   PINS_EVIDENCE_UPLOADER  a program run as "<it> <repo> <tag> -- <file>..."
#                 in place of the built-in gh upload, INCLUDING its check that
#                 the release is an existing pre-release: nothing is checked
#                 on the release then. It exists for the self-test's stand-in
#                 uploader; leave it unset to publish
#   BENCH_LOCK    0: no host lock. Otherwise record, compare, references, replay,
#                 footprint, where, make-demo, selftest and evidence run
#                 under "scripts/bench/bench.sh lock run pins-<command>"
#                 (BENCH_STATE and the other BENCH_LOCK_* settings are
#                 bench.sh's). A dry run takes no lock, nor does GitHub
#                 Actions (CI=true with GITHUB_ACTIONS=true); when the
#                 lock is off, one line on stderr says why
#
# Every path and value handed to the engine (store, PINS_BASEDIR, PINS_DEMO,
# scenario values) may hold only A-Z a-z 0-9 _ . / - : the engine re-joins
# its command line unquoted, so anything else would be mangled or run as a
# command. record refuses such values.
#
# record writes <store>/<scenario>/<renderer>/<id>, where <id> is
# <engine>-<settings hash> for this checkout and these PINS_* settings, with
# "-r<N>" appended for --run N (N >= 2), so a second run of the same engine
# and scenario does not replace the first. <engine> is the commit, plus
# "-d<hash>" when src/ or the Makefile hold uncommitted changes and
# "-b<hash>" when PINS_BIN is set. A complete pin of the same id is never
# overwritten unless --replace is given; an incomplete one is. A record is
# complete only when the engine exited 0 within PINS_TIMEOUT, captured at
# least one frame, manifest.txt holds no FAILED line (the engine's mark for a
# frame it could not write) and every frame in it was rendered by the
# requested renderer (the engine refuses renderer fallback while capturing);
# the file "complete" is then written last. A failed record leaves
# "incomplete" with the reason instead.
#
# compare: the candidate is the directory of this checkout and settings
# (--run N for a later run, or --cand-id <dir>). The reference is --ref-id
# <dir>, else the most recently modified complete directory of
# <store>/<scenario>/<ref>/ other than the candidate. Both must be complete,
# must not be the same directory and must hold the same number of frames. A
# frame passes when its mean difference is at or under --threshold
# (default 0.02) and its fraction of differing pixels at or under
# --bad-threshold (default 0.005); both values are printed with the result.
# Two runs of one renderer: record metal world; record metal world --run 2;
# compare metal world --run 2 --ref metal.
#
# references (TASK382) compares metal with a stored set of reference frames:
# <set>/sets.txt holds one line for each recording,
#   <scenario> <renderer> <dir> <demo> <every> <width>x<height> <seed|-> <frames> <score> <bad>
# whose frames are <set>/<scenario>/<renderer>/<dir>/, <set>/SHA256SUMS the
# checksum of every file, <set>/demos/ the demos make-demo made for it. The
# renderer of a line need not exist in this tree: only its stored files are read.
# Each line (--ref and --scenario narrow them) has its checksums verified (shasum
# must say OK for each file once, and end with status 0) and is compared, frame by frame, with the metal record that this checkout has in
# PINS_STORE for the line's settings, at the line's two thresholds. --record
# makes a metal record that is not there yet. It ends with one row for each line
# and exits non-zero when a file is damaged, a record is missing or a frame is over.
#
# replay (TASK46) feeds the trace.q2r of a complete record of --trace-of
# <renderer> (default: the renderer replayed into) to <renderer>, with the
# engine's pins_replay: no demo, server or game module runs. The record is
# --ref-id <dir>, else the most recently modified complete record of
# <store>/<scenario>/<trace-of>/ that holds a trace. The trace must lie in the
# store by its physical path (no symbolic link on the way) and its header
# must be finished, not cut short, of this engine's format and renderer API,
# and of PINS_WIDTH x PINS_HEIGHT and PINS_EVERY; PINS_SEED and PINS_TIMEOUT
# apply as for record. The frames land in
# <store>/<scenario>/<renderer>/<engine>-replay-<trace-of>-<record dir>[-s<PINS_SEED>][-r<N>]
# with replay.txt, the replay manifest (which trace, its size and checksum,
# and whether a game module lay on the engine's search path), written
# first; the pin is complete only as a record is, and when it holds the
# record's frame count. A complete replay is replaced only with --replace,
# and a directory without replay.txt never. compare takes a replay as the
# candidate by --cand-id and as the reference only by --ref-id, and prints
# whether each side is live or a replay. From one trace, across renderers:
# record metal world; replay mylib world --trace-of metal;
# compare mylib world --cand-id <the printed id> --ref mylib.
#
# A scenario is a list of "set <cvar> <value>" lines
# (scripts/pins/scenarios/*.cfg); any other line, and a line setting a cvar
# the driver sets itself (pins_*, vid_renderer, vid_fullscreen, r_mode,
# r_customwidth, r_customheight, s_initsound, vid_highdpiaware) or one that chooses a directory
# or the game module (basedir, cddir, game, datadir, cfgdir), is refused, as
# is a value holding ".." or starting with "-" that is not a number. The driver passes
# each line to the engine as a "+set" argument, then its own settings, then
# starts the demo with +demomap. scenario-args is that reader alone: it prints
# the accepted lines of a file as "<cvar> <value>", one a line, or refuses the
# file with status 1 and the reason. Two kinds of comment above the first set
# line say what a run must give, and a run that does not is left incomplete:
# "// frames <demo> <count>", the frames the engine renders, and "// log-line
# <text>", a text that a line of the engine's log must hold (record, replay,
# and compare for both sides). A log that says that something was not drawn, or
# was drawn by a fallback (fallback_lines), is refused by the same three, unless
# the log-line is that line (FIX365). The bench harness's quake2 adapter and
# the MetalFX report generator read every scenario through scenario-args (FIX122).
# judge-log is that judgement alone, for the adapter: it prints "pins: the log is
# accepted" with status 0, or the reason with status 3; any other status is a
# failure of its own. Each further argument is one more line, or the start of
# one, that the caller names as the log-line names its own, but the log need not
# hold it. It takes no lock, and it builds and writes nothing. Nothing is written into the game data: with
# -portable the engine writes beside its binary (qconsole.log,
# console_history.txt), and with pin capture on it neither reads nor writes
# config.cfg or autoexec.cfg. A demo that cannot be opened, or whose file
# ends before its end marker, makes the engine exit non-zero at once, as
# does a cinematic that cannot be opened. A cinematic is captured every
# Nth cinematic frame, not every Nth rendered frame.
#
# footprint (TASK133) measures what an effect changes: it runs framediff
# --footprint over the frames of two records of one scenario (--off the effect
# off, --on on; each a directory path, or an id under <store>/<scenario>/<renderer>/,
# renderer default metal) and prints one line per frame (the share of pixels
# changed by more than --delta levels, default 8, split into darker and brighter,
# the largest change and the mean change, in levels) and a summary. A band
# bounds a metric (changed, darker, brighter, max, mean): from "--band 'darker
# 0..0.05'" (repeatable), else from the "// footprint <metric> <lo>..<hi>" lines
# in the scenario's cfg header. A frame outside the band is named, and the
# command exits non-zero; with no band it reports and never fails. --mask-dir
# limits the count to the pixels of the same-named frame there, --out also
# writes footprint-<scenario>.txt there. where writes, for the --top N frames
# (default 8) that changed most, a highlight (the off frame grey, darker
# pixels red, brighter green) and a zoom of the busiest window (off and on side
# by side) as TGA into --out; the owner opens them in Preview. --out (of
# footprint and where) must be an absolute path outside every git work tree
# and outside this tree (a git archive extract too), with no . or ..
# segment and no control character; anything else is refused before a file
# is written. check-content checks that every
# scenario has its row in the "Content" table of scripts/pins/scenarios/README.md,
# that its tags follow its cvars, and that a scenario setting cl_entities 0 names
# a companion that sets it to 1 (the selftest runs it too).
#
# make-demo (TASK70) plays scripts/pins/demos/<name>.cfg, a console script,
# in a local single-player game (no network game is joined, pin capture is
# off, the Metal renderer at PINS_WIDTH x PINS_HEIGHT) and leaves the demo it
# records as demos/<name>.dm2 in the engine's portable write directory,
# <binary dir>/baseq2, where PINS_DEMO=<name>.dm2 finds it. The script may
# use only commands that exist in src/, must record <name> once, hold one
# "// pins: messages <low> <high>" line and end with stop and quit. The
# write directory and its demos/, by their physical paths, must not be
# inside PINS_BASEDIR, nor inside this repository unless git ignores them
# (release/ is), and the demo, the script copy and the log must not be
# symbolic links. An existing demo is replaced only with --replace. The run
# fails at once when the script's map is not in the game data, and fails
# when the engine times out (PINS_TIMEOUT) or exits non-zero, or when the
# demo is missing, cut short, or holds a number of messages outside the
# script's range (renamed <name>.dm2.failed). A wait is a lower bound on
# time, so on a busy host each place is held longer and the demo holds more
# messages. A script may also hold one "// pins: move <low> <high>" line: the
# run then reads the demo (demo_move) and fails it, the same way, when the last
# frame message that carries the pmove origin is not on rendered frames <low>
# to <high> (message index less 5), so the move falls between the captures
# whatever the host's pace; make it again. The script copy and pins_make_<name>.log
# are written into that directory too; the run also reads and rewrites
# config.cfg there, as any portable run without pin capture does. A demo
# beside the binary adds its checksum to the pin id of every scenario
# recorded from it, so pins of a demo made again never share an id.
set -eu
# character ranges such as [a-z] in patterns mean ASCII only in the C locale
export LC_ALL=C
root=$(cd "$(dirname "$0")/.." && pwd)
scen_dir="$root/scripts/pins/scenarios"
# the bounded-run primitive (FIX122), named once from this checkout: a selftest that points root at a toy tree still runs it
pins_lib_file="$root/scripts/bench/core/common.sh"
die() { echo "pins: $*" >&2; exit 1; }
# usage: the header comment of this file, from line 2 to the first line that is not a comment
usage() { awk 'NR == 1 { next } !/^#/ { exit } { sub(/^# ?/, ""); print }' "$root/scripts/pins.sh"; }

check_name() { case $2 in ''|-*|*[!a-z0-9_-]*) die "$1 must match [a-z0-9_][a-z0-9_-]*, got '$2'";; esac; }
check_run() { case $1 in [1-9]|[1-9][0-9]|[1-9][0-9][0-9]) ;; *) die "--run must be a number from 1 to 999, got '$1'";; esac; }
check_number() { [[ $2 =~ ^([0-9]+(\.[0-9]*)?|\.[0-9]+)$ ]] || die "$1 must be a non-negative decimal number, got '$2'"; }
check_count() { case $2 in ''|0*|*[!0-9]*) die "$1 must be a positive integer, got '$2'";; esac; }
# check_arg <what> <value> <path|value>: refuse what the engine command line cannot carry
check_arg() {
    case $2 in ''|*[!A-Za-z0-9_./-]*) die "$1 must hold only A-Z a-z 0-9 _ . / - (the engine re-joins its command line unquoted), got '$2'";; esac
    if [ "$3" = path ]; then case $2 in *..*) die "$1 must not contain '..', got '$2'";; esac; fi
}

store() {
    if [ -n "${PINS_STORE:-}" ]; then echo "$PINS_STORE"; return; fi
    echo "$HOME/.quake2-pins"
}
# phys_dir <dir>: the physical path of an existing directory in the
# filesystem's own spelling. /bin/pwd -P asks the filesystem; the shell's
# pwd -P keeps the letter case it was given, which on a case-insensitive
# volume names one directory in several ways
phys_dir() { (cd "$1" && /bin/pwd -P); }
# phys_path <path>: sets phys_result to the physical path, resolving symbolic
# links through the nearest ancestor that exists, and phys_existing to that
# ancestor; phys_dangling names a dangling symbolic link met on the way
phys_path() {
    local p=$1 rest=""
    phys_dangling=""
    while [ ! -d "$p" ]; do
        if [ -L "$p" ] && [ -z "$phys_dangling" ]; then phys_dangling=$p; fi
        rest="/$(basename "$p")$rest"; p=$(dirname "$p")
    done
    phys_existing=$(phys_dir "$p")
    phys_result=$(printf '%s%s' "$phys_existing" "$rest" | tr -s /)
}
# check_store_path <path>: refuse a place inside this repository or any git
# work tree, and a dangling symbolic link (it could later be made into a
# directory inside one)
check_store_path() {
    local s r; phys_path "$1"; s=$phys_result; r=$(phys_dir "$root")
    [ -z "$phys_dangling" ] || die "the pin store path $1 holds a dangling symbolic link ($phys_dangling)"
    case "$s/" in "$r/"*) die "the pin store $s is inside this repository; set PINS_STORE outside it (INFORM9)";; esac
    if git -C "$phys_existing" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
        die "the pin store $s is inside a git work tree; set PINS_STORE outside any repository (INFORM9)"
    fi
}
# check_store [<scenario> <renderer>...]: the pin store is never inside this
# repository or any other git work tree (INFORM9), and neither is each
# <store>/<scenario>/<renderer> it is about to use, which a link in the store
# could send elsewhere
check_store() {
    local scen=${1:-} rend
    check_store_path "$(store)"
    if [ $# -ge 1 ]; then shift; fi
    for rend in "$@"; do check_store_path "$(store)/$scen/$rend"; done
}
# a demo file name under demos/ ([A-Za-z0-9_][A-Za-z0-9_.-]*.dm2) or a
# cinematic under video/ (the same, ending in .cin), no path; +demomap plays both
check_demo() {
    case $1 in
        *[!A-Za-z0-9_.-]*|*..*) ;;
        [A-Za-z0-9_]*.dm2|[A-Za-z0-9_]*.cin) return 0;;
    esac
    die "PINS_DEMO must be a demo file name [A-Za-z0-9_][A-Za-z0-9_.-]*.dm2 or a cinematic name ending in .cin (no path, no leading - or .), got '$1'"
}
# The engine part of a pin id: the commit, then "-d<hash>" when src/ or the
# Makefile differ from it (tracked changes and untracked files), then
# "-b<hash>" of the binary when PINS_BIN names one, so a pin from a modified
# tree or from another tree's binary never shares an id with this commit's.
engine_sha() {
    local sha dirty f
    sha=$(git -C "$root" rev-parse --short=12 HEAD 2>/dev/null) || sha=nogit
    if [ "$sha" != nogit ]; then
        dirty=$(git -C "$root" status --porcelain --untracked-files=all -- src Makefile 2>/dev/null || true)
        if [ -n "$dirty" ]; then
            sha="$sha-d$( { git -C "$root" diff HEAD -- src Makefile
                git -C "$root" ls-files -o --exclude-standard -- src Makefile | while IFS= read -r f; do echo "$f"; cat "$root/$f"; done
            } | cksum | awk '{print $1}')"
        fi
    fi
    if [ -n "${PINS_BIN:-}" ]; then sha="$sha-b$(cksum < "$PINS_BIN" 2>/dev/null | awk '{print $1}')"; fi
    echo "$sha"
}
# stale_engine <bin> <renderer>: names the binary or renderer module of this
# checkout that "make -q" says is out of date with its sources, or that is
# older than a header under src/, empty when the build is current (or make is
# missing).
stale_engine() {
    local m r=$2
    command -v make >/dev/null 2>&1 || return 0
    for m in "$1" "$(dirname "$1")/ref_$r".so "$(dirname "$1")/ref_$r".dylib "$(dirname "$1")/ref_$r".dll; do
        [ -f "$m" ] || continue
        case $m in "$root"/*) ;; *) continue;; esac
        if ! make -C "$root" -q "${m#"$root"/}" >/dev/null 2>&1; then echo "${m#"$root"/} is out of date"; return; fi
        # the Makefile has no header dependencies on macOS, so make -q cannot see a header edit
        if [ -n "$(find "$root/src" -name '*.h' -newer "$m" -print 2>/dev/null | head -n 1)" ]; then
            echo "${m#"$root"/} is older than a header under src/"; return
        fi
    done
}
scenario_hash() {
    local hd; hd=$(hidpi) || exit 1
    { cat "$scen_dir/$1.cfg"; echo "${PINS_DEMO:-demo1.dm2} ${PINS_WIDTH:-640}x${PINS_HEIGHT:-480} every=${PINS_EVERY:-30}"; demo_sum
      if [ -n "${PINS_SEED:-}" ]; then echo "seed=$PINS_SEED"; fi
      if [ "$hd" = 1 ]; then echo "hidpi=1"; fi; } | cksum | awk '{print $1}'
}
# hidpi: the vid_highdpiaware the engine runs with: 1 for PINS_HIDPI=1, 0
# when it is unset, empty or 0. Any other value dies here, whether or not
# the caller ran check_hidpi; callers take the value into a variable with
# "|| exit 1", so that a death inside $(...) stops them as well.
hidpi() {
    case ${PINS_HIDPI-} in
        ''|0) echo 0 ;;
        1) echo 1 ;;
        *) die "PINS_HIDPI must be 0 or 1, got '$PINS_HIDPI'" ;;
    esac
}
# check_hidpi: PINS_HIDPI is unset, empty, 0 or 1 (hidpi's own test)
check_hidpi() { hidpi > /dev/null; }
# demo_sum: the checksum of PINS_DEMO when it lies beside the engine binary,
# where make-demo writes it, so a demo made again never shares a pin id with
# the one it replaced; nothing for a demo found only in the game data
demo_sum() {
    local f; f="$(dirname "${PINS_BIN:-$root/release/quake2}")/baseq2/demos/${PINS_DEMO:-demo1.dm2}"
    if [ -f "$f" ]; then echo "demo $(cksum < "$f" | awk '{print $1, $2}')"; fi
}
# run_id <scenario> <run>
run_id() {
    # scenario_hash dies on a bad PINS_HIDPI; "|| exit 1" passes that on
    # to run_id's own caller, which is a $(...) too
    local id sh; sh=$(scenario_hash "$1") || exit 1
    id="$(engine_sha)-$sh"
    if [ "$2" -gt 1 ]; then id="$id-r$2"; fi
    echo "$id"
}
frame_count() { ls "$1"/*.tga 2>/dev/null | wc -l | tr -d ' '; }
# is_count <value>: a count a tool printed, digits only; an empty value is a
# tool that did not run, never zero
is_count() { case $1 in ''|*[!0-9]*) return 1;; esac; }
# need_tools <command> <tool>...: dies unless every tool is on PATH. Without
# one a command substitution prints nothing and the script, without
# pipefail, would go on with an empty count or checksum
need_tools() {
    local what=$1 t; shift
    for t in "$@"; do command -v "$t" >/dev/null 2>&1 || die "$what needs $t, which is not on PATH"; done
}
# the external tools record and replay call (make and cc are optional: a
# missing make skips the staleness check, compare alone builds framediff)
pins_tools="awk basename cat cksum date dirname find git grep head ls mkdir ps rm sleep tr wc"
# build_tool <name> <what> <source>...: prints the path of <name> in the store's
# bin/, built with cc when missing, older than any source (the first is the
# program) or built by another scripts/pins/build-tool.sh: the helper's
# checksum, which covers its flags and its whole command, is kept beside it in
# <name>.key (FIX309; charscan keys on charscan_flags). It builds to a
# temporary name and moves the binary, then the key, into
# place, so a concurrent first build never runs a half-written binary. Dies if
# cc fails.
charscan_flags="-std=gnu99 -O1"
build_tool() {
    local name=$1 what=$2 bin tmp s key stale=0; shift 2
    bin="$(store)/bin/$name"
    if [ "$name" = charscan ]; then key=$charscan_flags
    else key=$(cksum < "$root/scripts/pins/build-tool.sh") && [ -n "$key" ] || die "cannot build $what: cannot read scripts/pins/build-tool.sh"; fi
    [ -x "$bin" ] || stale=1
    for s in "$@"; do if [ "$s" -nt "$bin" ]; then stale=1; fi; done
    [ "$(cat "$bin.key" 2>/dev/null)" = "$key" ] || stale=1
    if [ "$stale" = 1 ]; then
        mkdir -p "$(dirname "$bin")"
        tmp="$bin.$$.tmp"
        if [ "$name" = charscan ]; then
            cc $charscan_flags -DYQ2OSTYPE='"pins"' -DYQ2ARCH='"pins"' -o "$tmp" "$1" "$root/src/client/vid/refrecord.c" -lm ||
                { rm -f "$tmp"; die "cannot build $what"; }
        else
            # framediff decides whether a pin passes: scripts/pins/build-tool.sh builds it with warnings as errors; make is not needed
            sh "$root/scripts/pins/build-tool.sh" "$tmp" "$1" || { rm -f "$tmp"; die "cannot build $what"; }
        fi
        printf '%s\n' "$key" > "$tmp.key" || { rm -f "$tmp" "$tmp.key"; die "cannot write the build key of $what"; }
        mv -f "$tmp" "$bin" || { rm -f "$tmp" "$tmp.key"; die "cannot move $what into place"; }
        mv -f "$tmp.key" "$bin.key" || { rm -f "$tmp.key"; die "cannot move the build key of $what into place"; }
    fi
    echo "$bin"
}
difftool() {
    if [ -n "${PINS_DIFF:-}" ]; then echo "$PINS_DIFF"; return; fi
    build_tool framediff framediff "$root/scripts/pins/framediff.c"
}

# textscan: the path of the trace's character-draw counter (FIX157),
# tests/refrecord/charscan.c built against the real src/client/vid/refrecord.c
textscan() {
    build_tool charscan "the scanner (charscan)" "$root/tests/refrecord/charscan.c" \
        "$root/src/client/vid/refrecord.c" "$root/src/client/vid/header/refrecord.h"
}

# check_trace_text <trace> <demo> <every>: a demo frame that the run captured
# and that holds a character draw must be declared in
# scripts/pins/text/<demo>-every<every>.txt ("pin <k> <count>", k the capture
# number); no such file declares none. A character draw nobody declared is text
# whose appearance can depend on the wall clock (console notify lines, FIX155),
# so the pin would flip from run to run. Prints the difference and returns 1.
check_trace_text() {
    local trace=$1 demo=$2 every=$3 decl got want bin scan
    decl="$root/scripts/pins/text/$demo-every$every.txt"
    bin=$(textscan) || { echo "pins: $trace: could not build the scanner" >&2; return 1; }
    scan=$("$bin" "$trace") || { echo "pins: $trace: charscan could not read the trace (bad header, unfinished or damaged), so no text check was made" >&2; return 1; }
    got=$(printf '%s\n' "$scan" | grep '^pin ' || true)
    want=""
    if [ -f "$decl" ]; then want=$(grep '^pin ' "$decl" || true); fi
    if [ "$got" != "$want" ]; then
        echo "pins: $trace: a captured demo frame draws characters the scenario does not declare (found on the left, declared in $demo-every$every.txt on the right; \"pin <capture> <characters>\"):" >&2
        diff <(if [ -n "$got" ]; then printf '%s\n' "$got"; fi) <(if [ -n "$want" ]; then printf '%s\n' "$want"; fi) >&2 || true
        return 1
    fi
}

cmd_check_text() {
    need_tools check-text cc diff grep
    local trace=${1:-} demo=${2:-demo1.dm2} every=${3:-30}
    [ -f "$trace" ] || die "usage: pins.sh check-text <trace.q2r> [demo [every]]"
    check_demo "$demo"; check_count every "$every"
    check_trace_text "$trace" "$demo" "$every" || exit 1
    echo "pins: $trace: no undeclared text in a captured frame"
}

# scenario_sets <file> <label>: the one reader of the scenario format (FIX122).
# Every line is exactly "set <cvar> <value>"; an empty line and a "//" comment
# are skipped. Refused, with "<label> line <n>: <why>" and status 1: a file it
# cannot read, any other line, the cvars the driver sets itself and the ones
# that choose a data or config directory or the game module, a value holding
# "..", and a value starting with "-" unless it is a plain number. That is all
# the filter guarantees; the cvars that remain are the scenario author's to
# reason about. Prints "<cvar> <value>", a line for each set line in order,
# and only once the whole file is accepted. build_args and "pins.sh
# scenario-args" read here, and through scenario-args so do
# scripts/bench/adapters/quake2.sh and scripts/metalfx-report/mfx.py; those
# two add restrictions of their own, never an allowance
# (tests/check-scenario-parsers.sh).
scenario_sets() {
    local file=$1 label=$2 line verb name value extra n=0 sets=""
    [ -f "$file" ] && [ -r "$file" ] || die "$label: not a readable file"
    set -f
    while IFS= read -r line || [ -n "$line" ]; do
        n=$((n+1))
        case $line in ''|//*) continue ;; esac
        case $line in *[[:cntrl:]]*) die "$label line $n: a tab or other control character in the line (FIX122): $line";; esac
        [[ $line =~ ^set\ [^\ ]+\ [^\ ]+$ ]] || die "$label line $n: not 'set <cvar> <value>' with single spaces: $line"
        read -r verb name value extra <<< "$line"
        [ "$verb" = set ] && [ -n "$value" ] && [ -z "$extra" ] || die "$label line $n: not 'set <cvar> <value>': $line"
        case $name in ''|*[!a-z0-9_]*) die "$label line $n: the cvar must match [a-z0-9_]+, got '$name'";; esac
        case $name in pins_*|vid_renderer|vid_fullscreen|r_mode|r_customwidth|r_customheight|s_initsound|vid_highdpiaware)
            die "$label line $n: $name is set by the driver, a scenario may not set it";; esac
        case $name in basedir|cddir|game|datadir|cfgdir)
            die "$label line $n: $name chooses a directory or the game module, a scenario may not set it";; esac
        case $value in *..*) die "$label line $n: the value must not contain '..': $value";; esac
        case $value in -*) [[ $value =~ ^-([0-9]+\.?[0-9]*|\.[0-9]+)$ ]] || die "$label line $n: a value starting with - must be a number: $value";; esac
        check_arg "$label line $n: the value of $name" "$value" value
        sets="$sets$name $value"$'\n'
    done < "$file"
    set +f
    printf '%s' "$sets"
}

# original_look <renderer>: the settings that ref_metal has on by default and
# the original renderers lack (TASK382), off, as "<cvar> <value>" lines. The
# recorded references are without them. A scenario's own lines come after
# these, so one can turn them on. Not part of the pin id: a run without these
# lines, of an engine from before the settings, draws the same.
original_look() { if [ "$1" = metal ]; then printf '%s\n' 'r_pixel_dlights 0' 'r_particle_fade 0' 'r_water_ripple 0'; fi; }

# Fills the global array engine_args for <renderer> <scenario> <outdir>.
build_args() {
    local renderer=$1 scenario=$2 out=$3 sets name value
    engine_args=(-datadir "${PINS_BASEDIR:-}" -portable)
    sets=$(scenario_sets "$scen_dir/$scenario.cfg" "$scenario.cfg") || exit 1
    sets=$(original_look "$renderer"; printf '%s' "$sets")
    if [ -n "$sets" ]; then
        set -f
        while read -r name value; do
            engine_args+=(+set "$name" "$value")
        done <<< "$sets"
        set +f
    fi
    local hd; hd=$(hidpi) || exit 1
    engine_args+=(+set vid_renderer "$renderer" +set vid_fullscreen 0 +set r_mode -1
        +set r_customwidth "${PINS_WIDTH:-640}" +set r_customheight "${PINS_HEIGHT:-480}"
        +set con_notifytime -1
        +set s_initsound 0 +set vid_highdpiaware "$hd"
        +set pins_dir "$out" +set pins_scenario "$scenario" +set pins_capture "${PINS_EVERY:-30}")
    if [ "${PINS_TRACE:-1}" != 0 ]; then engine_args+=(+set pins_record trace.q2r); fi
    if [ -n "${PINS_SEED:-}" ]; then engine_args+=(+set pins_seed "$PINS_SEED"); fi
    engine_args+=(+demomap "${PINS_DEMO:-demo1.dm2}")
}

# pins_bounded <limit> <log> <until> <bin>: runs <bin> with engine_args,
# its output and errors in <log>, through the one bounded-run primitive
# (bench_bounded, scripts/bench/core/common.sh; FIX122): in its own process
# group, the whole group stopped past <limit> seconds (TERM, 5 s of grace,
# then SIGKILL), or once the function <until> (empty for none) is true. Sets
# pb_status (the engine's status, or the primitive's) and pb_how
# (BENCH_BOUNDED_HOW: exit, wall, until or untold). An INT, TERM or
# HUP to this script while it runs stops the group first, then exits 130,
# 143 or 129 (pins_on_signal).
pins_lib=
pins_bounded() {
    local limit=$1 log=$2 until=$3 bin=$4 l
    if [ -z "$pins_lib" ]; then
        [ -r "$pins_lib_file" ] || die "no bounded-run primitive at scripts/bench/core/common.sh"
        . "$pins_lib_file"
        exec 8>&-
        pins_lib=1
    fi
    # leading zeros are dropped (the primitive reads 08 as no number); more than 9 digits is refused
    l=${limit#"${limit%%[!0]*}"}; [ -n "$l" ] || l=0
    bench_is_uint "$l" || die "PINS_TIMEOUT must be a number of seconds of at most 9 digits, got '$limit'"
    pb_status=0
    BENCH_STOP_GRACE=5
    BENCH_BOUNDED_UNTIL=$until
    trap 'pins_on_signal 129' HUP
    trap 'pins_on_signal 130' INT
    trap 'pins_on_signal 143' TERM
    bench_bounded "$l" bench_to "$log" "$log" "$bin" "${engine_args[@]}" || pb_status=$?
    trap - HUP INT TERM
    BENCH_BOUNDED_UNTIL=
    pb_how=$BENCH_BOUNDED_HOW
}
# pins_on_signal <status>: the trap while the engine runs: the engine's
# whole process group is stopped (bench_stop_group), then this script exits
# with <status> (its EXIT trap, when it has one, runs then)
pins_on_signal() {
    if bench_deferred "$1"; then return 0; fi
    trap '' HUP INT TERM
    if [ -n "${BENCH_BOUNDED_PID:-}" ]; then
        bench_stop_group "$BENCH_BOUNDED_PID" "" "${BENCH_BOUNDED_REAPED:-}" ||
            echo "pins: the engine (pid $BENCH_BOUNDED_PID) may still run" >&2
    fi
    exit "$1"
}

# run_engine <bin> <out> <limit>: runs the engine with engine_args, its
# output in <out>/engine.log, stopped after <limit> seconds (pins_bounded);
# sets run_status (its exit status) and run_timedout (1 when it was stopped
# past the limit, or could not be told about then)
run_engine() {
    local bin=$1 out=$2 limit=$3
    run_status=0; run_timedout=0
    pins_bounded "$limit" "$out/engine.log" "" "$bin"
    case $pb_how in
    exit) run_status=$pb_status ;;
    *)
        run_timedout=1
        echo "pins: engine killed after ${limit}s (PINS_TIMEOUT)" >> "$out/engine.log" ;;
    esac
    grep -E 'frames,.*fps' "$out/engine.log" > "$out/timedemo.txt" || true
}
# pins_map_missing: make-demo's until test: the engine's log says a map is not in the game data
pins_demo_log=
pins_map_missing() { grep -q "^Can't find maps/" "$pins_demo_log" 2>/dev/null; }
# judge_pin <out> <renderer> <limit>: after run_engine, sets reason to why
# the pin in <out> is not complete (empty when it is) and n to its frames
judge_pin() {
    local out=$1 renderer=$2 limit=$3 bad nman=""
    reason=""
    n=$(frame_count "$out")
    if [ -f "$out/manifest.txt" ]; then nman=$(wc -l < "$out/manifest.txt" | tr -d ' '); fi
    if [ "$run_timedout" -ne 0 ]; then reason="engine timed out after ${limit}s"
    elif [ "$run_status" -ne 0 ]; then reason="engine exited with status $run_status"
    elif ! is_count "$n"; then reason="the frames written could not be counted (got '$n')"
    elif [ "$n" -eq 0 ]; then reason="no frames captured"
    elif [ ! -f "$out/manifest.txt" ]; then reason="no manifest.txt"
    elif grep -q '^FAILED ' "$out/manifest.txt"; then reason="the engine could not write a frame ($(grep -m1 '^FAILED ' "$out/manifest.txt"))"
    elif ! is_count "$nman"; then reason="the lines of manifest.txt could not be counted (got '$nman')"
    elif [ "$nman" -ne "$n" ]; then reason="manifest.txt does not list the $n frames"
    else
        bad=$(awk -v r="$renderer" '$2 != r {print $2; exit}' "$out/manifest.txt")
        [ -z "$bad" ] || reason="frames were rendered by '$bad', not '$renderer' (renderer fallback)"
    fi
}
# ---- what a scenario's header expects of a run (FIX48, FIX357) ----
# cfg_expect <cfg> frames <demo>: the number of frames the scenario expects the
# engine to render when it plays <demo>, from the "// frames <demo> <count>"
# line of its header comment; empty when it names none for <demo>.
# cfg_expect <cfg> log-line: the text the engine's log must hold, from the
# "// log-line <text>" line of the same comment; empty when there is none.
# Both keys are read on every call. A line that looks like one ("//", "frames",
# then a word ending in .dm2 or .cin; "//" then "log-line"; in any case) and
# does not parse, one below the header (after the first line that is not a
# comment), or a second one (of frames: for the same demo) is an error, never
# skipped. The callers take the value with "|| exit 1", so a death inside
# $(...) stops them as well.
cfg_expect() {
    local line want="" log="" fr d c body=0
    while IFS= read -r line || [ -n "$line" ]; do
        case $line in
            ''|//*) ;;
            *) body=1;;
        esac
        if [[ $line =~ ^[[:space:]]*//[[:space:]]*[Ff][Rr][Aa][Mm][Ee][Ss][[:space:]]+[^[:space:]]+\.([Dd][Mm]2|[Cc][Ii][Nn]) ]]; then
            [ "$body" -eq 0 ] ||
                die "$1: a frames line belongs in the header comment, above the first line that is not a comment, got: $line"
            [[ $line =~ ^//\ frames\ [a-z0-9_][a-z0-9_.-]*\.(dm2|cin)\ [1-9][0-9]{0,8}$ ]] && [[ $line != *..* ]] ||
                die "$1: a frames line is '// frames <demo> <count>' in lower case with single spaces, got: $line"
            read -r fr fr d c <<< "$line"
            if [ "$d" = "${3:-}" ]; then
                [ -z "$want" ] || die "$1: two frames lines for $3"
                want=$c
            fi
        elif [[ $line =~ ^[[:space:]]*//[[:space:]]*[Ll][Oo][Gg]-[Ll][Ii][Nn][Ee]([^A-Za-z0-9_-]|$) ]]; then
            [ "$body" -eq 0 ] ||
                die "$1: a log-line line belongs in the header comment, above the first line that is not a comment, got: $line"
            [[ $line =~ ^//\ log-line\ [[:graph:]]([[:print:]]*[[:graph:]])?$ ]] ||
                die "$1: a log-line line is '// log-line <text>' in lower case, one space after 'log-line', the text printable ASCII, got: $line"
            [ -z "$log" ] || die "$1: two log-line lines"
            log=${line#// log-line }
        fi
    done < "$1"
    case $2 in frames) printf '%s\n' "$want" ;; log-line) printf '%s\n' "$log" ;; esac
}
# rendered_frames <timedemo.txt>: the count of the one "<n> frames, <s>
# seconds: <f> fps" line the engine printed when the demo ended (the
# timedemo, cl_network.c); empty when there is not exactly one, or when its
# count is not what the engine's %i prints for a frame count: 1 to 9 digits
# without a leading zero, so [ can always compare it (a 20-digit count is
# no count, never a pass)
rendered_frames() {
    [ -f "$1" ] || return 0
    awk '/^[0-9]+ frames, [0-9.]+ seconds: [0-9.]+ fps$/ { n++; c = $1 }
        END { if (n == 1 && c ~ /^[1-9][0-9]*$/ && length(c) <= 9) print c }' "$1"
}
# judge_frames <timedemo.txt> <scenario> <demo> <what>: sets reason when the
# rendered-frame count in <timedemo.txt> is not the one the scenario expects
# for <demo>; <what> names the run in the reason ("the engine", "the record
# x"). With no "// frames" line for <demo> nothing is checked, and one line
# on stderr says so.
judge_frames() {
    local want got
    want=$(cfg_expect "$scen_dir/$2.cfg" frames "$3") || exit 1
    got=$(rendered_frames "$1")
    if [ -z "$want" ]; then
        echo "pins: $2.cfg names no rendered-frame count for $3 ('// frames $3 <count>'); the ${got:-uncounted} rendered frames are not checked" >&2
    elif [ -z "$got" ]; then
        reason="$4 printed no rendered-frame count (exactly one 'N frames, ... fps' line), $2.cfg expects $want for $3"
    elif [ "$got" -ne "$want" ]; then
        reason="$4 rendered $got frames, $2.cfg expects $want for $3 (input reached the run, or the demo paused)"
    fi
}
# fallback_lines: what the Metal renderer logs where something a scenario asked
# for is not drawn, or is drawn another way, a row "<cvars it is about>|<text>",
# the text as it stands in the renderer's source (FIX365). fallback_may, beside
# the selftest, names the messages that look like one and that a run may hold.
fallback_lines='r_metalfx r_metalfx_scale|the view is stretched
r_metalfx r_metalfx_interp|is not supported on this device, it reads
r_metalfx|runs without a ray-traced effect as
r_metalfx_interp|has no frame generation in this build, it reads
r_metalfx r_rt_denoiser|where the denoiser spoils it
r_presentation|r_metalfx reads 0 (off): no MetalFX temporal scaler
r_presentation|not in this build
r_presentation r_rt_ao r_rt_shadows r_rt_sun r_rt_water|reads 0: no ray tracing on this device
r_presentation r_rt_ao r_rt_shadows r_rt_sun r_rt_water|no acceleration structure is built
r_presentation r_rt_ao r_rt_shadows r_rt_sun r_rt_water|no structure is built
r_presentation r_rt_ao r_rt_shadows r_rt_sun r_rt_water|the structures could not be built
r_rt_gbuffer r_rt_gbuffer_show|pipeline cannot be made
r_rt_gbuffer r_rt_gbuffer_scale|pipelines cannot be made
r_presentation|no direct light
r_presentation|the lights cannot be uploaded
r_rt_direct_exposure|line tests passed
r_rt_direct_models|models stay stock-lit
r_rt_live|no live returned light
r_rt_adapt r_rt_live|no tone pass
r_rt_adapt|light cannot be measured
r_rt_ao r_rt_ao_scale|no ambient occlusion
r_rt_shadows r_rt_shadows_scale|the dynamic lights stay in the lightmaps
r_rt_shadows|base axes only
r_rt_shadows|the eye ray only
r_rt_sun|; no sun
r_rt_sun r_rt_sun_scale|the sun is not traced
r_rt_sun_angles|(0 to 90, 0 to 360);
r_rt_water r_rt_water_scale|no water reflections
r_rt_water_hits|no world-space shading
r_rt_water_hits|r_rt_water_hits 1 refused
r_water_ripple|r_water_ripple is off: its pipeline was not built
r_bloom|r_bloom is off: its pipeline
r_detail|r_detail is off
r_particle_soft|r_particle_soft is off
r_refract|r_refract is off
r_burst|r_burst is off
r_screens|r_screens is off
r_rt_screens|screens'"'"' lights cannot be uploaded
r_rt_mood|r_rt_mood is off
r_rt_caustics|r_rt_caustics is off
r_rt_glass|r_rt_glass is off
r_rt_glass|has no kernel for the glass
r_rt_air|; no light in the air
r_rt_dust|; no dust in the air
r_skin_detail|r_skin_detail is off: its pipelines were not built
r_rt_temporal|no reflection blur pipeline
r_rt_temporal|cannot make the reflection blur
r_rt_temporal|rt temporal: no
r_rt_temporal|histories cannot be made
r_rt_temporal|model pixels are not accumulated
r_rt_temporal|r_rt_temporal reads 0 for the shadows
r_rt_stage|compute dispatch (r_rt_stage 1:
r_rt_stage|the compute dispatch runs
r_hdr|r_hdr is off
r_hdr|hdr: off: Retro
r_marks|so none is drawn
r_msaa_samples|r_msaa_samples is off for this view
r_msaa_samples|the GPU lacks that count
r_msaa_samples|the GPU has no such count
r_msaa_samples|samples was not built
r_md5|no room in the frame ring: drawn from its MD2'
# said_fallback <log> <text>: the first row of fallback_lines whose text <log>
# holds, outside <text>, the lines the scenario or the caller names (empty for
# none), each of which counts only when it holds such a text itself. The
# engine's console lines reach the log in blocks and its stderr lines at once,
# so a stderr line can stand inside a console line: the two parts are read
# together too, round stderr lines that start with "ref_metal: ".
said_fallback() {
    rows=$fallback_lines want=$2 awk '
        function look(l,  i, j, p) {
            for (j in w) while (p = index(l, w[j])) l = substr(l, 1, p - 1) "\n" substr(l, p + length(w[j]))
            for (i = 1; i <= n; i++) if (index(l, t[i])) { print row[i]; exit } }
        BEGIN { n = split(ENVIRON["rows"], row, "\n"); m = split(ENVIRON["want"], x, "\n")
            for (i = 1; i <= n; i++) { t[i] = substr(row[i], index(row[i], "|") + 1)
                for (j = 1; j <= m; j++) if (index(x[j], t[i])) w[j] = x[j] } }
        { look($0); if (cut != "") look(cut $0)
            p = 0; while (q = index(substr($0, p + 1), "ref_metal: ")) p += q
            if (p > 1) cut = substr($0, 1, p - 1); else if (p == 0) cut = "" }' "$1"
}
# judge_log <log> <scenario> <what> [lines]: sets reason when the scenario names a text
# its engine log must hold ("// log-line") and no line of <log> holds it, byte
# for byte, anywhere in the line: the engine's own progress words can stand
# before it. Before that, when the log holds a text of fallback_lines (FIX365),
# whatever the scenario's cvars are: a scenario that is for a fallback names that
# line; [lines] are more such lines, which need not be there. <what> names the
# run in the reason. The renderer and the host make no
# difference: what the scenario is for was not drawn there (FIX357).
judge_log() {
    local want said; want=$(cfg_expect "$scen_dir/$2.cfg" log-line) || exit 1
    [ -f "$1" ] || { reason="$3 has no engine.log, so what it drew is not known"; return 0; }
    said=$(said_fallback "$1" "$want"$'\n'"${4:-}") || die "cannot read $1"
    [ -z "$said" ] || { reason="$3 logged '${said#*|}' (${said%%|*}): something $2.cfg asks for was not drawn, or was drawn another way; a scenario that is for this fallback names the whole line (log-line)"; return 0; }
    [ -n "$want" ] || return 0
    grep -qF -e "$want" "$1" 2>/dev/null ||
        reason="$3 logged no '$want', which $2.cfg names (log-line): its frames do not show what the scenario is for"
}
# judge-log <file.cfg> <log> [line...]: judge_log for a caller that keeps no pin
# (FIX372). The scenario is a file, since the bench's is the measured commit's.
cmd_judge_log() {
    local scen_dir log=$2 name reason=""
    case $1 in *.cfg) ;; *) die "$1: a scenario file is named <name>.cfg";; esac
    [ -f "$1" ] && [ -r "$1" ] || die "$1: not a readable file"
    scen_dir=$(dirname "$1"); name=$(basename "$1" .cfg); shift 2
    judge_log "$log" "$name" "the engine" "$(printf '%s\n' "$@")"
    [ -z "$reason" ] || { echo "pins: $reason"; exit 3; }
    echo "pins: the log is accepted"
}
# feature_lines: the features with a fallback that draws the same picture, or
# one close to it, a row "<cvar> <rule>|<cvar> <rule>|<pattern>": where the
# scenario's values hold both rules (cvar_reads; the second may be empty), it
# names a line of the pattern, which the code that drew prints at the first frame
# it draws. A line printed by a loader, or by the rule that chose the path,
# holds when the fallback ran and is not one (FIX362). An "@" in a pattern is an
# effect the scenario turns on (r_rt_@, the rule effect).
feature_lines='r_md5 on||r_md5: models/*/tris.md2: drawn from its MD5
r_rt_stage one||ref_metal: rt @: render stage (r_rt_stage 1): the queries in *
r_presentation retro|r_retro_filter off|ref_metal: retro: drawn in one pass, *
r_presentation retro|r_retro_filter on|ref_metal: retro: drawn in two passes, *'
# cvar_reads <cfg> <cvar> <rule>: whether the engine reads the value the
# scenario sets (none: the default, 1 for r_retro_filter and 0 for the others of the table) that way. The
# engine takes strtod of the text as a float (Cvar_SetVar, src/common/cvar.c), so
# the number the text starts with counts and the rest of it does not: 1.0, 01,
# 0x1 and 1abc are 1, 1e is 1, 0x is 0, and abc is 0. The shell's printf refuses
# a text with such a rest, so it gets the number alone (FIX368). on: not 0 (a NaN
# is not); off: 0; one: 1 or more and finite (rm_rtg_stage); retro: 2 and below
# 3 (rm_pres_decide); effect: not 0 and finite (rm_rt_wanted)
cvar_reads() {
    local LC_ALL=C v num='^[-+]?(0[xX]([0-9a-fA-F]+[.]?[0-9a-fA-F]*|[.][0-9a-fA-F]+)([pP][-+]?[0-9]+)?|([0-9]+[.]?[0-9]*|[.][0-9]+)([eE][-+]?[0-9]+)?|[iI][nN][fF]|[nN][aA][nN])'
    v=$(cfg_value "$1" "$2")
    if [ -z "$v" ] && [ "$2" = r_retro_filter ] && ! grep -q "^set $2 " "$1"; then v=1; fi   # a line that sets it to "" is 0
    if [[ $v =~ $num ]]; then v=$(printf '%.17g' "${BASH_REMATCH[0]}" 2>/dev/null); else v=0; fi
    # shellcheck disable=SC2194  # the pair is what is matched
    case "$3 $v" in
        'on '*nan*|'on '*inf*) return 0;;
        *nan*|*inf*) return 1;;
    esac
    awk -v r="$3" -v v="$v" '
        # the float nearest to v, as the cvar holds it: 24 bits
        function f32(v,  s, u) {
            s = (v < 0) ? -1 : 1; v *= s
            if (v < 7.1e-46) return 0
            u = 1; while (v / u >= 16777216) u *= 2; while (v / u < 8388608 && u > 1.5e-45) u /= 2
            return s * int(v / u + 0.5) * u }
        BEGIN { v = f32(v + 0)
        if (r == "on") exit !(v != 0)
        if (r == "off") exit !(v == 0)
        if (r == "one") exit !((v >= 1) && (v < 2 ^ 128))
        if (r == "retro") exit !((v >= 2) && (v < 3))
        if (r == "effect") exit !((v != 0) && (v < 2 ^ 128) && (v > -2 ^ 128))
        exit 1 }'
}
# check_feature_lines <scenario dir>: each scenario for which a row of
# feature_lines holds names a line (log-line) of its pattern
check_feature_lines() {
    local cfg row rule also pat want fx bad=0
    for cfg in "$1"/*.cfg; do
        [ -f "$cfg" ] || continue
        while IFS= read -r row; do
            rule=${row%%|*}; pat=${row##*|}; also=${row#*|}; also=${also%%|*}
            cvar_reads "$cfg" "${rule% *}" "${rule#* }" || continue
            [ -z "$also" ] || cvar_reads "$cfg" "${also% *}" "${also#* }" || continue
            want=$(cfg_expect "$cfg" log-line) || { bad=1; continue; }
            case $pat in *@*)
                fx=${want#"${pat%%@*}"}; fx=${fx%%:*}
                case $fx in shadows|ao|sun|water) ! cvar_reads "$cfg" "r_rt_$fx" effect || pat=${pat%%@*}$fx${pat#*@};; esac;;
            esac
            # shellcheck disable=SC2254  # the table's text is a pattern
            case $want in ${pat}) ;;
                *) echo "pins: $(basename "$cfg") sets ${rule% *} $(cfg_value "$cfg" "${rule% *}") and names no line '$pat' (log-line), got '${want:-none}'"; bad=1;; esac
        done <<< "$feature_lines"
    done
    return $bad
}
# no_fallback: the renderers' cvars of the scenarios that need no line, a row
# "<cvars>|<why>" (FIX365)
no_fallback='gl1_waterwarp gl_polyblend r_clear r_drawworld r_fixsurfsky r_fullbright r_scale8bittextures|a value or a switch of the passes and images the renderer cannot start without
metal_2d_sharp metal_lightmap_filter metal_particle_cap r_hdr_peak|the same: an amount, read where the frame is drawn anyway
metal_stats r_rt_stats|prints, and draws nothing
r_retro_filter r_retro_gamma|read by the Retro pass, whose line names the route (feature_lines)
r_rt_ao_min r_rt_ao_range r_rt_ao_seed r_rt_ao_show|read by the pass of r_rt_ao alone
r_rt_direct_seed r_rt_direct_show|read by the direct light alone, which r_presentation 3 turns on
r_rt_gunshadow|puts the weapon into the traced scene, whose own lines are in fallback_lines
r_rt_shadows_show|read by the pass of r_rt_shadows alone
r_rt_sun_show r_rt_sunfloor r_rt_sunscale|read by the pass of r_rt_sun alone
r_rt_temporal_reference|read by the accumulation of r_rt_temporal alone
r_rt_water_normal r_rt_water_reflect r_rt_water_show|read by the pass of r_rt_water alone
viewsize|the view rectangle, computed by the client; ref_metal reads it at a map load, where below 100 it leaves the scaler to the first view and logs nothing'
# check_fallback_cvars <scenario dir>: each cvar that a scenario there sets and
# the source of the renderers or of the client's video code names is in
# fallback_lines or feature_lines, or else in no_fallback, and in one of the two
# alone; and no_fallback holds no cvar that no scenario sets
check_fallback_cvars() {
    local set name have none rc bad=0
    set=$(sed -n 's/^set \([a-z0-9_]*\) .*/\1/p' "$1"/*.cfg | sort -u)
    have=" $(printf '%s\n' "$fallback_lines" "$feature_lines" | sed 's/|.*//; s/ on$//; s/ one$//; s/ retro$//' | tr '\n' ' ') "
    none=" $(printf '%s\n' "$no_fallback" | sed 's/|.*//' | tr '\n' ' ') "
    for name in $set; do
        case "$none" in *" $name "*)
            case "$have" in *" $name "*) echo "pins: $name is in no_fallback and has a line too"; bad=1;; esac
            continue;; esac
        case "$have" in *" $name "*) continue;; esac
        rc=0; grep -rqF "\"$name\"" "$root/src/client/refresh" "$root/src/client/vid" || rc=$?
        [ "$rc" -le 1 ] || { echo "pins: cannot search the renderers' source for $name"; bad=1; continue; }
        [ "$rc" -eq 0 ] || continue
        echo "pins: a scenario sets $name, a renderer's cvar with no line in fallback_lines or feature_lines and no reason in no_fallback"; bad=1
    done
    for name in $none; do
        case " $(echo $set) " in *" $name "*) ;; *) echo "pins: no_fallback names $name, which no scenario sets"; bad=1;; esac
    done
    return $bad
}
# check_seed: PINS_SEED, when set, is 1 to 9 digits without a leading zero
# (but 0 itself): 01 and 1 are one engine seed and would be two pin ids
check_seed() {
    [ -n "${PINS_SEED:-}" ] || return 0
    [[ $PINS_SEED =~ ^(0|[1-9][0-9]{0,8})$ ]] || die "PINS_SEED must be 1 to 9 digits without a leading zero, got '$PINS_SEED'"
}

cmd_record() {
    need_tools record $pins_tools
    if [ "${PINS_TRACE:-1}" != 0 ]; then need_tools record cc diff; fi
    local renderer=$1 scenario=$2 run=1 replace=0; shift 2
    local bin="${PINS_BIN:-$root/release/quake2}" limit="${PINS_TIMEOUT:-600}"
    check_name renderer "$renderer"; check_name scenario "$scenario"
    while [ $# -gt 0 ]; do case $1 in
        --run) [ $# -ge 2 ] || die "--run needs a value"; run=$2; check_run "$run"; shift 2;;
        --replace) replace=1; shift;;
        *) die "unknown option $1";; esac; done
    case $limit in ''|*[!0-9]*) die "PINS_TIMEOUT must be a number of seconds, got '$limit'";; esac
    check_count PINS_WIDTH "${PINS_WIDTH:-640}"; check_count PINS_HEIGHT "${PINS_HEIGHT:-480}"; check_count PINS_EVERY "${PINS_EVERY:-30}"
    check_demo "${PINS_DEMO:-demo1.dm2}"
    check_seed; check_hidpi
    if [ -n "${PINS_SEED:-}" ]; then
        [ "${PINS_TRACE:-1}" != 0 ] || die "PINS_SEED needs the trace: the engine takes pins_seed only beside pins_record"
    fi
    case ${PINS_DEMO:-demo1.dm2} in
        *.cin) [ "$scenario" = cinematic ] || die "PINS_DEMO '${PINS_DEMO}' is a cinematic; only the cinematic scenario plays one, not $scenario";;
        *) [ "$scenario" != cinematic ] || die "the cinematic scenario needs PINS_DEMO naming a cinematic ending in .cin, got '${PINS_DEMO:-demo1.dm2}'";;
    esac
    [ -f "$scen_dir/$scenario.cfg" ] || die "no scenario $scenario (see $scen_dir)"
    [ -z "${PINS_BIN:-}" ] || [ -f "$PINS_BIN" ] || die "no engine binary at $PINS_BIN (build the client, or set PINS_BIN)"
    check_store "$scenario" "$renderer"
    # a frames or log-line line that does not parse stops the record before an engine runs (FIX48)
    cfg_expect "$scen_dir/$scenario.cfg" frames "${PINS_DEMO:-demo1.dm2}" > /dev/null
    local rid; rid=$(run_id "$scenario" "$run") || exit 1
    local out; out=$(printf '%s' "$(store)/$scenario/$renderer/$rid" | tr -s /)
    check_arg "the pin store path" "$out" path
    if [ -n "${PINS_BASEDIR:-}" ]; then check_arg PINS_BASEDIR "$PINS_BASEDIR" path; fi
    build_args "$renderer" "$scenario" "$out"
    if [ -n "${PINS_DRYRUN:-}" ]; then echo "$bin ${engine_args[*]}"; return 0; fi
    [ -x "$bin" ] || die "no engine binary at $bin (build the client, or set PINS_BIN)"
    [ -n "${PINS_BASEDIR:-}" ] && [ -d "$PINS_BASEDIR/baseq2" ] || die "PINS_BASEDIR must hold baseq2/ (owner game data, never committed)"
    if [ -z "${PINS_BIN:-}" ]; then
        local stale; stale=$(stale_engine "$bin" "$renderer")
        [ -z "$stale" ] || die "the build is out of date ($stale); rebuild before recording"
    fi
    if [ -f "$out/complete" ] && [ "$replace" -ne 1 ]; then
        die "a complete pin already exists at $out; record with --run N for another run, or --replace to overwrite it"
    fi
    local reason="" n=0 run_status=0 run_timedout=0
    rm -rf "$out"; mkdir -p "$out"
    # the settings the pin id does not spell out, written before the engine runs
    local hd; hd=$(hidpi) || exit 1
    { echo "hidpi $hd"; echo "demo ${PINS_DEMO:-demo1.dm2}"; } > "$out/settings.txt"
    run_engine "$bin" "$out" "$limit"
    judge_pin "$out" "$renderer" "$limit"
    if [ -z "$reason" ]; then judge_frames "$out/timedemo.txt" "$scenario" "${PINS_DEMO:-demo1.dm2}" "the engine"; fi
    if [ -z "$reason" ]; then judge_log "$out/engine.log" "$scenario" "the engine"; fi
    if [ -z "$reason" ] && [ "${PINS_TRACE:-1}" != 0 ]; then
        # the engine exits 0 when it cannot open the trace; a record without one was not text-checked
        if [ ! -f "$out/trace.q2r" ]; then
            reason="the engine wrote no trace.q2r, so no text check was made"
        else
            check_trace_text "$out/trace.q2r" "${PINS_DEMO:-demo1.dm2}" "${PINS_EVERY:-30}" 2> "$out/text.txt" ||
                reason="a captured frame draws text the scenario does not declare, or the trace could not be read (see $out/text.txt)"
        fi
    fi
    if [ -n "$reason" ]; then
        echo "$reason" > "$out/incomplete"
        die "$reason; the pin in $out is incomplete (see $out/engine.log)"
    fi
    date -u '+%Y-%m-%dT%H:%M:%SZ' > "$out/complete"
    echo "recorded $n frames: $out"
    if [ -f "$out/trace.q2r" ]; then echo "trace: $out/trace.q2r ($(wc -c < "$out/trace.q2r" | tr -d ' ') bytes)"; fi
}

cmd_compare() {
    local renderer=$1 scenario=$2 ref=metal threshold=0.02 bad_threshold=0.005 ref_id="" cand_id="" run=1; shift 2
    # references_dir: cmd_references' alone, a reference outside the store
    check_name renderer "$renderer"; check_name scenario "$scenario"
    while [ $# -gt 0 ]; do
        [ $# -ge 2 ] || die "$1 needs a value"
        case $1 in
            --ref) ref=$2; check_name reference "$ref";;
            --threshold) threshold=$2; check_number --threshold "$threshold";;
            --bad-threshold) bad_threshold=$2; check_number --bad-threshold "$bad_threshold";;
            --ref-id) ref_id=$2; case $ref_id in ''|*/*|.*) die "--ref-id must be a directory name";; esac;;
            --cand-id) cand_id=$2; case $cand_id in ''|*/*|.*) die "--cand-id must be a directory name";; esac;;
            --run) run=$2; check_run "$run";;
            *) die "unknown option $1";;
        esac
        shift 2
    done
    [ -f "$scen_dir/$scenario.cfg" ] || die "no scenario $scenario (see $scen_dir)"
    check_hidpi
    check_store "$scenario" "$renderer" "$ref"
    local s; s=$(store)
    local cand ref_dir
    [ -n "$cand_id" ] || cand_id=$(run_id "$scenario" "$run") || exit 1
    cand="$s/$scenario/$renderer/$cand_id"
    [ -d "$cand" ] || die "no candidate frames at $cand (run: pins.sh record $renderer $scenario, with this engine and these PINS_* settings)"
    [ -f "$cand/complete" ] || die "the candidate $cand is incomplete (no 'complete' marker; record it again)"
    if [ -n "${references_dir:-}" ]; then
        ref_dir=$references_dir
    elif [ -n "$ref_id" ]; then
        ref_dir="$s/$scenario/$ref/$ref_id"
        [ -d "$ref_dir" ] || die "no reference $ref_dir"
    else
        ref_dir=$(ls -dt "$s/$scenario/$ref"/*/ 2>/dev/null | while IFS= read -r d; do
            d=${d%/}; [ "$d" != "$cand" ] && [ -f "$d/complete" ] && [ ! -e "$d/replay.txt" ] && { echo "$d"; break; }; done || true)
        [ -n "$ref_dir" ] || die "no complete live reference for $ref/$scenario other than the candidate (a replay is a reference only by --ref-id)"
    fi
    [ "$ref_dir" != "$cand" ] || die "the reference and the candidate are the same directory ($cand)"
    [ -f "$ref_dir/complete" ] || die "the reference $ref_dir is incomplete (no 'complete' marker)"
    # both sides, a record made before the scenario named its line among them (FIX357)
    local reason=""
    judge_log "$ref_dir/engine.log" "$scenario" "the reference $ref_dir"
    [ -n "$reason" ] || judge_log "$cand/engine.log" "$scenario" "the candidate $cand"
    [ -z "$reason" ] || die "$reason; nothing is compared"
    local diff; diff=$(difftool)
    local worst=0 worst_bad=0 fails=0 total=0 f base r out verdict score badf nref ncand
    nref=$(frame_count "$ref_dir"); ncand=$(frame_count "$cand")
    printf '%-24s %-10s %-10s %s\n' frame score bad verdict
    for f in "$ref_dir"/*.tga; do
        [ -f "$f" ] || continue
        base=$(basename "$f"); r="$cand/$base"; total=$((total+1))
        if [ ! -f "$r" ]; then printf '%-24s %-10s %-10s %s\n' "$base" - - MISSING; fails=$((fails+1)); continue; fi
        if out=$("$diff" "$f" "$r" --threshold "$threshold" --bad-threshold "$bad_threshold"); then verdict=ok; else verdict=OVER; fails=$((fails+1)); fi
        score=${out#score=}; score=${score%% *}; [ -n "$score" ] || score=-
        case $out in *" bad="*) badf=${out#* bad=}; badf=${badf%% *};; *) badf=-;; esac
        printf '%-24s %-10s %-10s %s\n' "$base" "$score" "$badf" "$verdict"
        worst=$(printf '%s\n%s\n' "$worst" "$score" | awk '{v=$1+0; if (v>m) m=v} END {print m+0}')
        worst_bad=$(printf '%s\n%s\n' "$worst_bad" "$badf" | awk '{v=$1+0; if (v>m) m=v} END {print m+0}')
    done
    for f in "$cand"/*.tga; do
        [ -f "$f" ] || continue
        base=$(basename "$f")
        if [ ! -f "$ref_dir/$base" ]; then printf '%-24s %-10s %-10s %s\n' "$base" - - EXTRA; fi
    done
    if [ "$nref" -ne "$ncand" ]; then echo "frame count differs: reference $nref, candidate $ncand"; fails=$((fails+1)); fi
    if [ "$total" -eq 0 ]; then echo "the reference holds no frames"; fails=$((fails+1)); fi
    echo "ref=$ref_dir"; echo "candidate=$cand"
    # live or replayed, from the pin's replay manifest being there, never from its text
    local k; for k in ref:"$ref_dir" candidate:"$cand"; do
        if [ -e "${k#*:}/replay.txt" ]; then echo "${k%%:*}-kind=replay"; else echo "${k%%:*}-kind=live"; fi
    done
    echo "frames=$total failed=$fails worst=$worst worst_bad=$worst_bad threshold=$threshold bad_threshold=$bad_threshold"
    [ "$fails" -eq 0 ]
}

# references_dir: the reference directory that cmd_references hands to cmd_compare; never the caller's
references_dir=""
# ref_verify <set> <dir> <frames>: the files of one recording of a stored set
# against SHA256SUMS: every listed file is there and unchanged, every picture
# there is listed, and there are <frames> of them. Only a file that shasum calls OK is
# verified: of a line that it cannot read it only warns, and a shasum that
# cannot start prints nothing
ref_verify() {
    local set=$1 dir=$2 frames=$3 sums listed out ok f rc=0
    [ -d "$set/$dir" ] || { echo "$dir is not in the set"; return 1; }
    sums=$(awk -v d="$dir/" 'length($1) == 64 && index(substr($0, 67), d) == 1' "$set/SHA256SUMS")
    listed=$(printf '%s\n' "$sums" | grep -c '\.tga$' || true)
    [ "$listed" = "$frames" ] || { echo "SHA256SUMS lists $listed pictures of $dir, sets.txt says $frames"; return 1; }
    [ "$(frame_count "$set/$dir")" = "$frames" ] || { echo "$dir holds $(frame_count "$set/$dir") pictures, sets.txt says $frames"; return 1; }
    out=$(cd "$set" && printf '%s\n' "$sums" | shasum -a 256 -c 2>/dev/null) || rc=$?
    f=$(printf '%s\n' "$out" | grep -v ': OK$' | head -n 1 || true)
    [ -z "$f" ] || { echo "damaged or missing: $f"; return 1; }
    ok=$(printf '%s\n' "$out" | grep ': OK$' | sort -u || true)
    f=$(printf '%s\n' "$ok" | grep -c '\.tga: OK$' || true)
    [ "$f" = "$frames" ] || { echo "$f of $frames pictures of $dir verified (shasum ended with status $rc)"; return 1; }
    [ "$(printf '%s\n' "$ok" | wc -l)" -eq "$(printf '%s\n' "$sums" | wc -l)" ] || { echo "a file of $dir that is no picture was not verified"; return 1; }
    [ "$rc" -eq 0 ] || { echo "shasum ended with status $rc on $dir"; return 1; }
}
cmd_references() {
    need_tools references awk grep shasum
    local given=$1 set only_ref="" only_scen="" record=0; shift
    while [ $# -gt 0 ]; do case $1 in
        --ref) [ $# -ge 2 ] || die "--ref needs a value"; only_ref=$2; check_name reference "$2"; shift 2;;
        --scenario) [ $# -ge 2 ] || die "--scenario needs a value"; only_scen=$2; check_name scenario "$2"; shift 2;;
        --record) record=1; shift;;
        *) die "unknown option $1";; esac; done
    set=$(cd "$given" 2>/dev/null && pwd) || die "no reference set at $given"
    [ -f "$set/sets.txt" ] && [ -f "$set/SHA256SUMS" ] || die "$set holds no sets.txt and SHA256SUMS: it is not a reference set"
    local line n=0 done_=0 bad=0 rows="" scen ref dir demo every size seed frames score badf rest out why verdict made
    while IFS= read -r line || [ -n "$line" ]; do
        n=$((n+1))
        case $line in ''|'#'*) continue;; esac
        read -r scen ref dir demo every size seed frames score badf rest <<< "$line"
        [ -n "$badf" ] && [ -z "$rest" ] || die "sets.txt line $n: needs ten fields: $line"
        check_name scenario "$scen"; check_name renderer "$ref"; check_pin_id "the directory of sets.txt line $n" "$dir"
        check_demo "$demo"; check_count every "$every"; check_count width "${size%x*}"; check_count height "${size#*x}"
        check_count frames "$frames"; check_number score "$score"; check_number bad "$badf"
        if [ "$seed" = - ]; then seed=""; fi
        if [ -n "$only_ref" ] && [ "$ref" != "$only_ref" ]; then continue; fi
        if [ -n "$only_scen" ] && [ "$scen" != "$only_scen" ]; then continue; fi
        done_=$((done_+1)); out=""; verdict=ok
        echo "== $scen $demo $size: metal against $ref"
        if ! why=$(ref_verify "$set" "$scen/$ref/$dir" "$frames"); then
            verdict="REFUSED: $why"
        else
            made="$(dirname "${PINS_BIN:-$root/release/quake2}")/baseq2/demos/$demo"
            if [ -f "$set/demos/$demo" ] && ! cmp -s "$set/demos/$demo" "$made"; then
                verdict="NOT COMPARED: copy the set's demos/$demo to $made first"
            else
                # each in a shell of its own: the line's settings, and a die that ends this line alone
                out=$(
                    export PINS_DEMO="$demo" PINS_EVERY="$every" PINS_WIDTH="${size%x*}" PINS_HEIGHT="${size#*x}" PINS_SEED="$seed"
                    # a cinematic draws as fast as the host can, and its trace, with every picture in it, reaches the
                    # recorder's limit; it needs no seed either
                    if [ "${demo%.cin}" != "$demo" ]; then export PINS_TRACE=0; fi
                    check_seed
                    id=$(run_id "$scen" 1) || exit 1
                    if [ "$record" -eq 1 ] && [ ! -f "$(store)/$scen/metal/$id/complete" ]; then
                        cmd_record metal "$scen" >&2 || exit 1
                    fi
                    references_dir="$set/$scen/$ref/$dir"
                    cmd_compare metal "$scen" --threshold "$score" --bad-threshold "$badf"
                ) || verdict=OVER
                [ -z "$out" ] || printf '%s\n' "$out"
                case $out in *"frames="*" worst="*) ;; *) verdict="NOT COMPARED";; esac
            fi
        fi
        [ "$verdict" = ok ] || bad=$((bad+1))
        rows="$rows$(printf '%s\n' "$out" | awk -v head="$scen $demo $size $ref" -v v="$verdict" '
            $1 ~ /\.tga$/ && $2 + 0 >= w + 0 { w = $2; f = $1 }
            /^frames=/ { split($0, a, " "); for (i in a) { split(a[i], b, "="); t[b[1]] = b[2] } }
            END { printf "%s frames=%s worst=%s worst_bad=%s at=%s %s", head, t["frames"], t["worst"], t["worst_bad"], f, v }')"$'\n'
    done < "$set/sets.txt"
    [ "$done_" -gt 0 ] || die "no line of sets.txt matches"
    echo "== all"; printf '%s' "$rows"
    echo "references=$done_ failed=$bad"
    [ "$bad" -eq 0 ]
}

# src_define <file> <name>: the number a "#define <name> <n>" of a source
# header holds, so the trace format the driver accepts follows the engine's
src_define() {
    sed -n "s/^#define[[:space:]][[:space:]]*$2[[:space:]][[:space:]]*\([0-9][0-9]*\).*/\1/p" "$root/$1" 2>/dev/null | head -n 1
}
# trace_header <file>: reads the 64-byte header of a trace (section 3 of
# docs/plans/refapi-record-replay.md, little-endian) into th_version, th_api,
# th_flags, th_stoff, th_frames, th_w, th_h, th_every; fails with th_why for
# a file shorter than the header or without the magic. Only numbers are read.
trace_header() {
    local b
    th_why=""
    b=$(od -An -v -tu1 -N64 "$1" 2>/dev/null | tr -s ' \n' '  ') || { th_why="cannot read the trace"; return 1; }
    local h=(); set -f; h=($b); set +f
    [ ${#h[@]} -eq 64 ] || { th_why="the trace is shorter than its 64-byte header"; return 1; }
    [ "${h[*]:0:8}" = "81 50 82 69 70 82 69 67" ] || { th_why="the trace does not start with the magic Q2REFREC"; return 1; }
    th_u32() { echo $(( h[$1] + h[$1+1]*256 + h[$1+2]*65536 + h[$1+3]*16777216 )); }
    th_version=$(th_u32 8); th_api=$(th_u32 12); th_flags=$(th_u32 16); th_stoff=$(th_u32 20)
    th_frames=$(th_u32 28); th_w=$(( h[52] + h[53]*256 )); th_h=$(( h[54] + h[55]*256 )); th_every=$(th_u32 56)
}
# game_module <bin>: "absent" when no game module of any platform's name lies
# in a directory the engine would load one from for this run (<binary
# dir>/baseq2 and PINS_BASEDIR/baseq2; -portable leaves out the home
# directory), "present" otherwise. Decided from the files, not from a log.
game_module() {
    local d f
    for d in "$(dirname "$1")/baseq2" "${PINS_BASEDIR:-}/baseq2"; do
        for f in game.so game.dylib game.dll; do
            if [ -e "$d/$f" ] || [ -L "$d/$f" ]; then echo present; return; fi
        done
    done
    echo absent
}
# The smallest MAX_OSPATH the engine is built with (Windows, shared.h): the
# trace path and every frame path the engine forms must fit it
pins_ospath=256

# replay <renderer> <scenario>: replays the trace of a complete record into
# <renderer>, its frames a pin of their own beside that renderer's records
cmd_replay() {
    need_tools replay $pins_tools od sed
    local renderer=$1 scenario=$2 from="" trace_id="" run=1 replace=0; shift 2
    local bin="${PINS_BIN:-$root/release/quake2}" limit="${PINS_TIMEOUT:-600}"
    check_name renderer "$renderer"; check_name scenario "$scenario"
    while [ $# -gt 0 ]; do case $1 in
        --trace-of) [ $# -ge 2 ] || die "--trace-of needs a value"; from=$2; check_name --trace-of "$from"; shift 2;;
        --ref-id) [ $# -ge 2 ] || die "--ref-id needs a value"; trace_id=$2; check_pin_id --ref-id "$trace_id"; shift 2;;
        --run) [ $# -ge 2 ] || die "--run needs a value"; run=$2; check_run "$run"; shift 2;;
        --replace) replace=1; shift;;
        *) die "unknown option $1";; esac; done
    [ -n "$from" ] || from=$renderer
    case $limit in ''|*[!0-9]*) die "PINS_TIMEOUT must be a number of seconds, got '$limit'";; esac
    check_count PINS_WIDTH "${PINS_WIDTH:-640}"; check_count PINS_HEIGHT "${PINS_HEIGHT:-480}"; check_count PINS_EVERY "${PINS_EVERY:-30}"
    check_seed; check_hidpi
    # a trace is replayed into a window of its own size in pixels, PINS_WIDTH x PINS_HEIGHT
    [ "$(hidpi)" = 0 ] || die "replay takes no PINS_HIDPI=1: a trace is replayed at PINS_WIDTH x PINS_HEIGHT pixels, with vid_highdpiaware 0"
    [ -f "$scen_dir/$scenario.cfg" ] || die "no scenario $scenario (see $scen_dir)"
    [ -z "${PINS_BIN:-}" ] || [ -f "$PINS_BIN" ] || die "no engine binary at $PINS_BIN (build the client, or set PINS_BIN)"
    if [ -n "${PINS_BASEDIR:-}" ]; then check_arg PINS_BASEDIR "$PINS_BASEDIR" path; fi
    check_store "$scenario" "$renderer" "$from"
    [ -d "$(store)" ] || die "the pin store $(store) does not exist; record $from $scenario first"
    local s; s=$(phys_dir "$(store)") || die "cannot resolve the pin store $(store)"
    check_arg "the pin store path" "$s" path
    # the trace: a complete live record of <from>, by --ref-id or the newest
    local tdir pick=""
    if [ -n "$trace_id" ]; then
        tdir="$s/$scenario/$from/$trace_id"
        [ -d "$tdir" ] || die "no record $scenario/$from/$trace_id in the pin store"
        # on a case-insensitive volume another spelling finds the record; name the cause
        if [ ! -L "$tdir" ]; then
            local pt; pt=$(phys_dir "$tdir") || die "cannot resolve the record $scenario/$from/$trace_id"
            [ "${pt##*/}" = "$trace_id" ] ||
                die "no record $scenario/$from/$trace_id in the pin store (it holds ${pt##*/}, the same name in another letter case; name it as stored)"
        fi
    else
        pick="; that is the newest record of $from $scenario with a trace, name another with --ref-id"
        tdir=$(ls -dt "$s/$scenario/$from"/*/ 2>/dev/null | while IFS= read -r d; do
            d=${d%/}; [ -f "$d/complete" ] && [ ! -e "$d/replay.txt" ] && [ -f "$d/trace.q2r" ] && { echo "$d"; break; }; done || true)
        [ -n "$tdir" ] || die "no complete record of $from $scenario with a trace (record it: pins.sh record $from $scenario)"
        trace_id=${tdir##*/}; check_pin_id "the record's directory" "$trace_id"
    fi
    [ -f "$tdir/complete" ] && [ ! -e "$tdir/incomplete" ] || die "the record $scenario/$from/$trace_id is incomplete; its trace is not replayed"
    [ ! -e "$tdir/replay.txt" ] || die "$scenario/$from/$trace_id is a replay, not a record; a replay writes no trace"
    local trace="$tdir/trace.q2r"
    [ ! -L "$trace" ] && [ -f "$trace" ] || die "the record $scenario/$from/$trace_id holds no trace.q2r (a regular file, not a link)"
    # the physical path, every component of it, is the one inside the store
    phys_path "$trace"
    [ "$phys_result" = "$trace" ] || die "the trace of $scenario/$from/$trace_id leaves the pin store through a symbolic link; it is not replayed"
    check_arg "the trace path" "$trace" path
    [ ${#trace} -lt $pins_ospath ] || die "the trace path is ${#trace} bytes, the engine takes at most $((pins_ospath - 1))"
    # the header, checked before an engine starts: unfinished, cut short, another format or size
    local want_version want_api
    want_version=$(src_define src/client/vid/header/refrecord.h REFREC_VERSION)
    want_api=$(src_define src/client/vid/header/ref.h API_VERSION)
    [ -n "$want_version" ] && [ -n "$want_api" ] || die "cannot read REFREC_VERSION and API_VERSION from the source headers"
    trace_header "$trace" || die "$th_why: $scenario/$from/$trace_id/trace.q2r"
    [ "$th_version" -eq "$want_version" ] || die "the trace is format version $th_version, this engine reads $want_version"
    [ "$th_api" -eq "$want_api" ] || die "the trace is of renderer API $th_api, this engine has $want_api"
    [ "$th_stoff" -ne 0 ] || die "the trace was never finished (its engine died or a write failed); record $from $scenario again"
    [ $((th_flags & 1)) -eq 0 ] || die "the trace was cut short by a recorder limit (REFREC_FLAG_TRUNCATED); it is not replayed"
    [ "$th_frames" -gt 0 ] || die "the trace holds no frame"
    [ "$th_w" -eq "${PINS_WIDTH:-640}" ] && [ "$th_h" -eq "${PINS_HEIGHT:-480}" ] ||
        die "the trace is ${th_w}x${th_h}, PINS_WIDTH x PINS_HEIGHT is ${PINS_WIDTH:-640}x${PINS_HEIGHT:-480}$pick"
    [ "$th_every" -eq "${PINS_EVERY:-30}" ] || die "the trace was captured every $th_every frames, PINS_EVERY is ${PINS_EVERY:-30}$pick"
    # the record's rendered-frame count, judged as record judges it (FIX48), by
    # the demo its settings.txt names; a record made before FIX48 names none
    # (written into replay.txt as its frames-check line: checked, with the
    # count, or unchecked, with why)
    local reason="" rdemo rwant fcheck="unchecked: the record names no demo (made before FIX48)"
    rdemo=$(sed -n 's/^demo \([A-Za-z0-9_][A-Za-z0-9_.-]*\)$/\1/p' "$tdir/settings.txt" 2>/dev/null | tail -n 1)
    if [ -n "$rdemo" ]; then
        rwant=$(cfg_expect "$scen_dir/$scenario.cfg" frames "$rdemo") || exit 1
        if [ -n "$rwant" ]; then
            fcheck="$rdemo against $scenario.cfg ($rwant)"
        else
            fcheck="unchecked: $scenario.cfg names no count for $rdemo"
        fi
        judge_frames "$tdir/timedemo.txt" "$scenario" "$rdemo" "the record $scenario/$from/$trace_id"
        [ -z "$reason" ] || die "$reason; it is not replayed"
    else
        # said on stderr once the replay goes ahead, below
        rwant=$(rendered_frames "$tdir/timedemo.txt")
        rwant="pins: the record $scenario/$from/$trace_id names no demo (made before FIX48); its ${rwant:-uncounted} rendered frames are not checked"
    fi
    # the replay's own pin: never a live record's directory, never through a link
    # the seed is part of the id, as it is of a record's: two seeds are two pins
    local rid; rid="$(engine_sha)-replay-$from-$trace_id"
    if [ -n "${PINS_SEED:-}" ]; then rid="$rid-s$PINS_SEED"; fi
    if [ "$run" -gt 1 ]; then rid="$rid-r$run"; fi
    check_pin_id "the replay's directory" "$rid"
    local out="$s/$scenario/$renderer/$rid"
    check_arg "the replay pin path" "$out" path
    [ $(( ${#out} + ${#scenario} + 12 )) -lt $pins_ospath ] ||
        die "the replay's frame paths would be over $((pins_ospath - 1)) bytes (the pin directory is ${#out}); use a shorter PINS_STORE"
    if [ -d "$s/$scenario/$renderer" ]; then
        [ "$(phys_dir "$s/$scenario/$renderer")" = "$s/$scenario/$renderer" ] || die "$scenario/$renderer in the pin store is a symbolic link; nothing is written through it"
    fi
    if [ -e "$out" ] || [ -L "$out" ]; then
        [ ! -L "$out" ] && [ -d "$out" ] || die "$out is not a directory; nothing is written there"
        [ -f "$out/replay.txt" ] && [ ! -L "$out/replay.txt" ] || die "$out exists and is not a replay; it is never replaced"
        if [ -f "$out/complete" ] && [ "$replace" -ne 1 ]; then
            die "a complete replay already exists at $out; replay with --run N for another run, or --replace to overwrite it"
        fi
    fi
    engine_args=(-datadir "${PINS_BASEDIR:-}" -portable +set vid_renderer "$renderer" +set vid_fullscreen 0
        +set r_mode -1 +set r_customwidth "${PINS_WIDTH:-640}" +set r_customheight "${PINS_HEIGHT:-480}" +set s_initsound 0
        +set vid_highdpiaware 0
        +set pins_dir "$out" +set pins_scenario "$scenario" +set pins_capture "${PINS_EVERY:-30}" +set pins_replay "$trace")
    local lk lv
    while read -r lk lv; do
        if [ -n "$lk" ]; then engine_args+=(+set "$lk" "$lv"); fi
    done <<< "$(original_look "$renderer")"
    if [ -n "${PINS_SEED:-}" ]; then engine_args+=(+set pins_seed "$PINS_SEED"); fi
    if [ -n "${PINS_DRYRUN:-}" ]; then echo "$bin ${engine_args[*]}"; return 0; fi
    [ -x "$bin" ] || die "no engine binary at $bin (build the client, or set PINS_BIN)"
    [ -n "${PINS_BASEDIR:-}" ] && [ -d "$PINS_BASEDIR/baseq2" ] || die "PINS_BASEDIR must hold baseq2/ (owner game data, never committed)"
    if [ -z "${PINS_BIN:-}" ]; then
        local stale; stale=$(stale_engine "$bin" "$renderer")
        [ -z "$stale" ] || die "the build is out of date ($stale); rebuild before replaying"
    fi
    local reason="" n=0 run_status=0 run_timedout=0 nlive tbytes tsum
    nlive=$(frame_count "$tdir"); tbytes=$(wc -c < "$trace" | tr -d ' '); tsum=$(cksum < "$trace" | awk '{print $1}')
    is_count "$nlive" || die "the frames of the record $scenario/$from/$trace_id could not be counted (got '$nlive')"
    is_count "$tbytes" && is_count "$tsum" || die "the size and checksum of the trace could not be taken (got '$tbytes' and '$tsum')"
    if [ -z "$rdemo" ]; then echo "$rwant" >&2; fi
    rm -rf "${out:?}"; mkdir -p "$out"
    # the replay manifest is written first, so even a failed replay is never taken for a record
    { echo "replay of $scenario/$from/$trace_id/trace.q2r"
      echo "trace-bytes $tbytes"; echo "trace-cksum $tsum"
      echo "trace-frames $th_frames"; echo "record-frames $nlive"
      echo "renderer $renderer"; echo "engine $(engine_sha)"; echo "seed ${PINS_SEED:-none}"; echo "hidpi 0"
      echo "frames-check $fcheck"
      echo "game-module $(game_module "$bin")"; } > "$out/replay.txt"
    run_engine "$bin" "$out" "$limit"
    judge_pin "$out" "$renderer" "$limit"
    if [ -z "$reason" ] && [ "$n" -ne "$nlive" ]; then reason="the replay wrote $n frames, the record of the trace holds $nlive"; fi
    [ -n "$reason" ] || judge_log "$out/engine.log" "$scenario" "the engine"
    if [ -n "$reason" ]; then
        echo "$reason" > "$out/incomplete"
        die "$reason; the replay in $out is incomplete (see $out/engine.log)"
    fi
    date -u '+%Y-%m-%dT%H:%M:%SZ' > "$out/complete"
    echo "replayed $n frames of $scenario/$from/$trace_id into $renderer: $out"
    echo "game module: $(game_module "$bin")"
    echo "compare: pins.sh compare $renderer $scenario --cand-id $rid --ref <renderer>"
}

# ---- footprint (TASK133) ----
# fp_metrics: the metrics a band may bound
fp_metrics='changed darker brighter max mean'
# check_out_dir <path>: a place to write images and tables to (footprint
# and where --out), never inside this repository or any git work tree
# (frames are game data). The refusal is the one shell form,
# bench_outside_repo (scripts/bench/core/common.sh; FIX308): a relative
# path, a . or .. segment, a .git at the nearest existing directory or
# above (links resolved) and a git that fails are all refused. It runs in
# a subshell, so the library's names stay out of this script. A dangling
# symbolic link on the way is refused too: it could later be made into a
# directory inside a work tree. So is a path under this tree's own
# directory, links resolved, by text: a tree with no .git (a git archive
# extract) is no work tree, and bench_outside_repo would accept it. A
# control character anywhere in the path is refused first, before any
# resolution: $(dirname ...) strips a trailing newline, so a component
# ending in one would be judged as another path
check_out_dir() {
    local r
    case $1 in *[[:cntrl:]]*) die "the output directory (--out) must not hold a control character";; esac
    [ -r "$pins_lib_file" ] || die "no output-path refusal at scripts/bench/core/common.sh"
    ( . "$pins_lib_file" && bench_outside_repo "$1" "the output directory (--out)" ) || exit 1
    phys_path "$1"
    [ -z "$phys_dangling" ] || die "the output path $1 holds a dangling symbolic link ($phys_dangling)"
    r=$(phys_dir "$root")
    case "$phys_result/" in "$r/"*) die "the output directory (--out) is inside this repository; name one outside it (frames never enter the repository)";; esac
}
# parse_band <text>: "<metric> <lo>..<hi>" as the argument framediff takes,
# "<metric>=<lo>..<hi>", or dies
parse_band() {
    local m r
    [[ $1 =~ ^([a-z]+)[\ =]([0-9]+(\.[0-9]*)?|\.[0-9]+)\.\.([0-9]+(\.[0-9]*)?|\.[0-9]+)$ ]] || die "a band is '<metric> <lo>..<hi>' (for example 'darker 0..0.05'), got '$1'"
    m=${BASH_REMATCH[1]}; r="${BASH_REMATCH[2]}..${BASH_REMATCH[4]}"
    case " $fp_metrics " in *" $m "*) ;; *) die "a band's metric is one of: $fp_metrics; got '$m'";; esac
    echo "$m=$r"
}
# check_out_file <path>: a file this command writes is never an existing
# symbolic link (dangling or not) or anything but a regular file
check_out_file() {
    if [ -L "$1" ] || { [ -e "$1" ] && [ ! -f "$1" ]; }; then
        die "$1 is a symbolic link or not a regular file; nothing is written through it"
    fi
}
# check_frame_name <name> <dir>: a frame name never holds a control character
# (a newline would forge a line of the table)
check_frame_name() {
    case $1 in *[[:cntrl:]]*) die "a frame name in $2 holds a control character; nothing is compared";; esac
}
# cfg_bands <cfg>: one "<metric>=<lo>..<hi>" per "// footprint ..." line of the
# scenario file's leading comment block (the lines before its first "set").
# A line that looks like a band ("//" then "footprint") and does not parse is
# an error, never skipped
cfg_bands() {
    local line
    while IFS= read -r line || [ -n "$line" ]; do
        case $line in
            ''|//*) ;;
            *) break;;
        esac
        if [[ $line =~ ^[[:space:]]*//[[:space:]]*footprint ]]; then
            case $line in
                '// footprint '*) parse_band "${line#// footprint }";;
                *) die "$1: a footprint line is '// footprint <metric> <lo>..<hi>' with single spaces, got: $line";;
            esac
        fi
    done < "$1"
}
# scenario_bands <scenario>: the bands of the scenario's cfg (the caller has checked it exists)
scenario_bands() {
    cfg_bands "$scen_dir/$1.cfg"
}
# fp_dir <scenario> <renderer> <value>: a directory of frames, named by path
# (a value holding "/") or as an id under <store>/<scenario>/<renderer>/
fp_dir() {
    local d=$3
    case $d in */*) ;; .*) die "an id is a directory name not starting with '.', got '$d'";; *) check_store "$1" "$2"; d="$(store)/$1/$2/$d";; esac
    [ -d "$d" ] || die "no frames at $d"
    echo "${d%/}"
}
# fp_field <line> <key>: the value of key=value in a footprint line
fp_field() { local v=${1#* "$2"=}; echo "${v%% *}"; }

# footprint <scenario> --off <dir|id> --on <dir|id> [--renderer r] [--mask-dir d] [--delta n] [--band "m lo..hi"]... [--out dir]
cmd_footprint() {
    local scenario=$1 renderer=metal off="" on="" maskdir="" delta=8 out="" bands=() b; shift
    check_name scenario "$scenario"
    while [ $# -gt 0 ]; do
        [ $# -ge 2 ] || die "$1 needs a value"
        case $1 in
            --off) off=$2;; --on) on=$2;; --renderer) renderer=$2; check_name renderer "$renderer";;
            --mask-dir) maskdir=$2;; --delta) delta=$2; check_number --delta "$delta";;
            --band) bands+=("$(parse_band "$2")");; --out) out=$2;;
            *) die "unknown option $1";;
        esac
        shift 2
    done
    [ -n "$off" ] && [ -n "$on" ] || die "usage: pins.sh footprint <scenario> --off <dir|id> --on <dir|id> [--renderer r] [--mask-dir d] [--delta n] [--band 'metric lo..hi']... [--out dir]"
    [ -f "$scen_dir/$scenario.cfg" ] || die "no scenario $scenario (see $scen_dir)"
    local src=flags
    if [ ${#bands[@]} -eq 0 ]; then
        src="$scenario.cfg"
        local blist; blist=$(scenario_bands "$scenario") || exit 1
        while IFS= read -r b; do [ -n "$b" ] && bands+=("$b"); done <<< "$blist"
    fi
    if [ -n "$out" ]; then check_out_dir "$out"; check_out_file "$out/footprint-$scenario.txt"; fi
    local offd ond diff; offd=$(fp_dir "$scenario" "$renderer" "$off"); ond=$(fp_dir "$scenario" "$renderer" "$on")
    [ -z "$maskdir" ] || [ -d "$maskdir" ] || die "no mask directory $maskdir"
    check_store
    diff=$(PINS_DIFF= difftool)
    local bargs=() band_text="none"
    if [ ${#bands[@]} -gt 0 ]; then
        for b in "${bands[@]}"; do bargs+=(--band "$b"); done
        band_text="${bands[*]} (from $src)"
    fi
    local report="" f base line rc nfr=0 nout=0 outframes="" worst_dark=0 worst_chg=0 sum_dark=0 worst_max=0 worst_ch=0 miss=0 ncmp=0 v mask_args
    report=$(printf '%-24s %-9s %-9s %-9s %-7s %-7s %-8s %s\n' frame changed darker brighter max chmax mean band)
    for f in "$offd"/*.tga; do
        [ -f "$f" ] || continue
        base=$(basename "$f"); check_frame_name "$base" "$offd"; nfr=$((nfr+1))
        if [ ! -f "$ond/$base" ]; then
            report="$report"$'\n'$(printf '%-24s %s' "$base" "MISSING in the on record"); miss=$((miss+1)); continue
        fi
        ncmp=$((ncmp+1))
        mask_args=()
        if [ -n "$maskdir" ]; then
            [ -f "$maskdir/$base" ] || die "the mask directory has no $base"
            mask_args=(--mask "$maskdir/$base")
        fi
        rc=0; line=$("$diff" --footprint "$f" "$ond/$base" --delta "$delta" ${mask_args[@]+"${mask_args[@]}"} ${bargs[@]+"${bargs[@]}"}) || rc=$?
        case $rc in 0|2) ;; *) die "framediff --footprint failed on $base (exit $rc)";; esac
        v=$(fp_field "$line" band)
        report="$report"$'\n'$(printf '%-24s %-9s %-9s %-9s %-7s %-7s %-8s %s' "$base" "$(fp_field "$line" changed)" "$(fp_field "$line" darker)" "$(fp_field "$line" brighter)" "$(fp_field "$line" max)" "$(fp_field "$line" chmax)" "$(fp_field "$line" mean)" "$v")
        if [ "$rc" = 2 ]; then nout=$((nout+1)); outframes="$outframes $base"; fi
        worst_dark=$(awk -v a="$worst_dark" -v b="$(fp_field "$line" darker)" 'BEGIN{print (b>a)?b:a}')
        worst_chg=$(awk -v a="$worst_chg" -v b="$(fp_field "$line" changed)" 'BEGIN{print (b>a)?b:a}')
        worst_max=$(awk -v a="$worst_max" -v b="$(fp_field "$line" max)" 'BEGIN{print (b>a)?b:a}')
        worst_ch=$(awk -v a="$worst_ch" -v b="$(fp_field "$line" chmax)" 'BEGIN{print (b>a)?b:a}')
        sum_dark=$(awk -v a="$sum_dark" -v b="$(fp_field "$line" darker)" 'BEGIN{printf "%.6f", a+b}')
    done
    for f in "$ond"/*.tga; do
        [ -f "$f" ] || continue
        check_frame_name "$(basename "$f")" "$ond"
        [ -f "$offd/$(basename "$f")" ] || { report="$report"$'\n'$(printf '%-24s %s' "$(basename "$f")" "EXTRA in the on record"); miss=$((miss+1)); }
    done
    local summary
    summary="scenario=$scenario off=$offd on=$ond"$'\n'"delta=$delta${maskdir:+ mask=$maskdir}"$'\n'"band: $band_text"$'\n'
    summary="${summary}frames=$nfr out_of_band=$nout unmatched=$miss worst_changed=$worst_chg worst_darker=$worst_dark worst_max=$worst_max worst_chmax=$worst_ch"
    [ "$ncmp" -eq 0 ] || summary="$summary mean_darker=$(awk -v s="$sum_dark" -v n="$ncmp" 'BEGIN{printf "%.6f", s/n}')"
    # the verdict line is decided last, from the same checks as the exit code
    local rc_fp=0
    if [ "$nfr" -eq 0 ]; then summary="$summary"$'\n'"the off record holds no frames: nothing was compared"; rc_fp=1
    elif [ "$miss" -gt 0 ]; then
        summary="$summary"$'\n'"UNMATCHED: $miss frame(s) missing from the on record or only in it"; rc_fp=1
        [ "$nout" -eq 0 ] || summary="$summary"$'\n'"OUT OF BAND:$outframes"
    elif [ ${#bands[@]} -eq 0 ]; then summary="$summary"$'\n'"no band declared: the footprint is reported and never fails"
    elif [ "$nout" -gt 0 ]; then summary="$summary"$'\n'"OUT OF BAND:$outframes"; rc_fp=1
    else summary="$summary"$'\n'"all frames inside the band"; fi
    printf '%s\n' "$report"; printf '%s\n' "$summary"
    if [ -n "$out" ]; then
        mkdir -p "$out"
        printf '%s\n%s\n' "$report" "$summary" > "$out/footprint-$scenario.txt"
        echo "written: $out/footprint-$scenario.txt"
    fi
    return "$rc_fp"
}

# where <scenario> --off <dir|id> --on <dir|id> --out <dir> [--renderer r] [--mask-dir d] [--top N] [--delta n]
# For the N frames that changed most (changed share, then name), writes
# <frame>-highlight.tga and <frame>-zoom.tga into --out. The owner opens
# them (Preview opens TGA); nobody else looks at frames.
cmd_where() {
    local scenario=$1 renderer=metal off="" on="" maskdir="" delta=8 out="" top=8; shift
    check_name scenario "$scenario"
    while [ $# -gt 0 ]; do
        [ $# -ge 2 ] || die "$1 needs a value"
        case $1 in
            --off) off=$2;; --on) on=$2;; --renderer) renderer=$2; check_name renderer "$renderer";;
            --mask-dir) maskdir=$2;; --delta) delta=$2; check_number --delta "$delta";;
            --out) out=$2;; --top) top=$2; check_count --top "$top";;
            *) die "unknown option $1";;
        esac
        shift 2
    done
    [ -n "$off" ] && [ -n "$on" ] && [ -n "$out" ] || die "usage: pins.sh where <scenario> --off <dir|id> --on <dir|id> --out <dir> [--renderer r] [--mask-dir d] [--top N] [--delta n]"
    [ -f "$scen_dir/$scenario.cfg" ] || die "no scenario $scenario (see $scen_dir)"
    check_out_dir "$out"
    local offd ond diff; offd=$(fp_dir "$scenario" "$renderer" "$off"); ond=$(fp_dir "$scenario" "$renderer" "$on")
    [ -z "$maskdir" ] || [ -d "$maskdir" ] || die "no mask directory $maskdir"
    check_store
    diff=$(PINS_DIFF= difftool)
    local f base line rc list="" mask_args n=0 win chosen
    for f in "$offd"/*.tga; do
        [ -f "$f" ] || continue
        base=$(basename "$f"); check_frame_name "$base" "$offd"; [ -f "$ond/$base" ] || die "the on record has no $base"
        mask_args=(); if [ -n "$maskdir" ]; then [ -f "$maskdir/$base" ] || die "the mask directory has no $base"; mask_args=(--mask "$maskdir/$base"); fi
        rc=0; line=$("$diff" --footprint "$f" "$ond/$base" --delta "$delta" ${mask_args[@]+"${mask_args[@]}"}) || rc=$?
        [ "$rc" = 0 ] || die "framediff --footprint failed on $base (exit $rc)"
        list="$list$(fp_field "$line" changed) $base"$'\n'
    done
    [ -n "$list" ] || die "the off record holds no frames"
    chosen=$(printf '%s' "$list" | sort -k1,1gr -k2,2 | head -n "$top")
    # nothing is written through a link: every file is judged before the first is written
    while IFS=' ' read -r _ base; do
        [ -n "$base" ] || continue
        base=${base%.tga}
        check_out_file "$out/$base-highlight.tga"; check_out_file "$out/$base-zoom.tga"
    done <<< "$chosen"
    mkdir -p "$out"
    while IFS=' ' read -r _ base; do
        [ -n "$base" ] || continue
        mask_args=(); if [ -n "$maskdir" ]; then mask_args=(--mask "$maskdir/$base"); fi
        base=${base%.tga}
        "$diff" --highlight "$offd/$base.tga" "$ond/$base.tga" "$out/$base-highlight.tga" ${mask_args[@]+"${mask_args[@]}"} || die "highlight failed on $base"
        win=$("$diff" --zoom "$offd/$base.tga" "$ond/$base.tga" "$out/$base-zoom.tga" ${mask_args[@]+"${mask_args[@]}"}) || die "zoom failed on $base"
        echo "$base: $out/$base-highlight.tga, $out/$base-zoom.tga ($win)"
        n=$((n+1))
    done <<< "$chosen"
    echo "wrote $n frame pairs into $out (TGA; open them in Preview)"
}

# ---- content tags (TASK133) ----
content_tags='world entities alias-models particles dynamic-lights 2d cinematic'
# The cvars that decide what the scene contains. A companion of a scenario with
# a footprint band may differ from it in these (that is the point of a
# companion: the same scene with entities on) and in the demo and frame
# settings, and in nothing else.
content_cvars='cl_entities cl_particles cl_lights cl_gun cl_blend gl_polyblend'
frame_cvars='timedemo scr_conspeed cl_showfps viewsize crosshair'
# cfg_value <cfg> <cvar>: the value a scenario file sets, empty when it does
# not. The last "set" wins, as it does in the engine's argument list
cfg_value() { sed -n "s/^set $2 \([A-Za-z0-9_.-]*\)\$/\1/p" "$1" | tail -n 1; }
# cfg_sets <cfg>: "<cvar> <value>" for every cvar the file sets, the last value of each
cfg_sets() { awk '/^set [^ ]+ [^ ]+$/ { v[$2] = $3 } END { for (k in v) print k, v[k] }' "$1" | sort; }
# check_content <readme> <scenario dir>: every scenario file has one row in the
# README's "Content" table with tags that match what its cvars draw, and a
# scenario that sets cl_entities 0 names a companion that sets it to 1. When
# that scenario declares a footprint band, the companion also declares the same
# bands and sets every other cvar of the scenario to the same value (the content
# and frame cvars above excepted), so that the companion carries the effect.
# Prints each problem, returns non-zero when there is one.
check_content() {
    local readme=$1 dir=$2 bad=0 cfg name row tags comp t want e rows bands cbands k v cv cfgs
    cfgs=("$dir"/*.cfg)   # the README's names and tags are read literally below, never as globs
    # the rows of the Content table: scenario, tags, companion
    rows=$(awk -F'|' '/^## / { on=0 } /^\| Scenario \| Tags \| Companion \|/ { on=1; next } on && /^\| `/ { n=$2; gsub(/[ `]/, "", n); t=$3; gsub(/ /, "", t); c=$4; gsub(/[ `]/, "", c); print n " " t " " c }' "$readme")
    [ -n "$rows" ] || { echo "content: $readme has no '| Scenario | Tags | Companion |' table of scenario rows"; return 1; }
    for cfg in "${cfgs[@]}"; do
        [ -f "$cfg" ] || continue
        name=$(basename "$cfg" .cfg)
        row=$(printf '%s\n' "$rows" | awk -v n="$name" '$1 == n')
        if [ -z "$row" ]; then echo "content: scenario $name has no row in the Content table"; bad=1; continue; fi
        [ "$(printf '%s\n' "$row" | wc -l | tr -d ' ')" = 1 ] || { echo "content: scenario $name has more than one row"; bad=1; continue; }
        read -r _ tags comp <<< "$row"
        while IFS= read -r t; do
            case " $content_tags " in *" $t "*) ;; *) echo "content: $name carries the unknown tag '$t' (one of: $content_tags)"; bad=1;; esac
        done <<< "$(echo "$tags" | tr , '\n')"
        # the tags follow the scenario's cvars
        e=$(cfg_value "$cfg" cl_entities)
        for want in "world:$([ "$(cfg_value "$cfg" r_drawworld)" = 1 ] && [ "$name" != cinematic ] && echo y || echo n)" "entities:$([ "$e" = 1 ] && echo y || echo n)" "alias-models:$([ "$e" = 1 ] && echo y || echo n)" \
                    "particles:$([ "$(cfg_value "$cfg" cl_particles)" = 1 ] && echo y || echo n)" \
                    "dynamic-lights:$([ "$(cfg_value "$cfg" cl_lights)" = 1 ] && echo y || echo n)" \
                    "2d:$([ "$(cfg_value "$cfg" r_drawworld)" = 0 ] && echo y || echo n)"; do
            t=${want%%:*}
            case ",$tags," in *",$t,"*) [ "${want#*:}" = y ] || { echo "content: $name is tagged $t but its cvars do not draw it"; bad=1; };;
                *) [ "${want#*:}" = n ] || { echo "content: $name draws $t (see its cvars) but is not tagged $t"; bad=1; };; esac
        done
        case ",$tags," in *",cinematic,"*) [ "$name" = cinematic ] || { echo "content: only the cinematic scenario is tagged cinematic"; bad=1; };; esac
        # a header line that looks like a band and does not parse is an error here too
        bands=$(cfg_bands "$cfg" 2>&1) || { echo "content: $bands"; bad=1; bands=""; }
        # a scenario without entities names a companion that has them
        if [ "$e" = 0 ]; then
            if [ -z "$comp" ] || [ "$comp" = - ]; then echo "content: $name sets cl_entities 0 and names no full-content companion"; bad=1
            elif [ ! -f "$dir/$comp.cfg" ]; then echo "content: $name names the companion $comp, which is not a scenario"; bad=1
            elif [ "$(cfg_value "$dir/$comp.cfg" cl_entities)" != 1 ]; then echo "content: the companion $comp of $name does not set cl_entities 1"; bad=1
            elif [ -n "$bands" ]; then
                # a scenario with a band: the companion carries the band and the effect
                cbands=$(cfg_bands "$dir/$comp.cfg" 2>&1)
                [ "$(printf '%s\n' "$bands" | sort)" = "$(printf '%s\n' "$cbands" | sort)" ] || { echo "content: the companion $comp of $name does not declare the same footprint band as $name"; bad=1; }
                while read -r k v; do
                    [ -n "$k" ] || continue
                    case " $content_cvars $frame_cvars " in *" $k "*) continue;; esac
                    cv=$(cfg_value "$dir/$comp.cfg" "$k")
                    [ "$cv" = "$v" ] || { echo "content: the companion $comp of $name does not set $k $v (it has '${cv:-nothing}'): it would not carry the effect"; bad=1; }
                done <<< "$(cfg_sets "$cfg")"
            fi
        fi
    done
    while IFS= read -r name; do
        [ -f "$dir/$name.cfg" ] || { echo "content: the Content table names $name, which is not a scenario"; bad=1; }
    done <<< "$(printf '%s\n' "$rows" | awk '{print $1}')"
    return $bad
}

cmd_list() {
    local s line; s=$(store); echo "store: $s"
    # the prefix is stripped by parameter expansion: the store path is never part of a program text
    find "$s" -name '*.tga' 2>/dev/null | while IFS= read -r line; do echo "${line#"$s"/}"; done |
        awk -F/ '{print $1"/"$2"/"$3}' | sort | uniq -c
    # trace coverage: complete records holding a trace, and replays, per scenario and renderer
    echo "traces (complete records with trace.q2r, per scenario/renderer):"
    find "$s" -mindepth 4 -maxdepth 4 -name trace.q2r -type f 2>/dev/null | while IFS= read -r line; do
        line=${line%/trace.q2r}; [ -f "$line/complete" ] && [ ! -e "$line/replay.txt" ] && echo "${line#"$s"/}"; done |
        awk -F/ '{print $1"/"$2}' | sort | uniq -c
    echo "replays (per scenario/renderer):"
    find "$s" -mindepth 4 -maxdepth 4 -name replay.txt -type f 2>/dev/null | while IFS= read -r line; do echo "${line#"$s"/}"; done |
        awk -F/ '{print $1"/"$2}' | sort | uniq -c
}

# ---- evidence (TASK73; docs/decisions/0007) ---------------------------------
# evidence writes, from frames already in the store, a side-by-side still of
# the worst-scoring frame, a short clip as animated PNG and GIF, and a
# manifest, into <evidence>/<card>-<commit>-<renderer>-<scenario>/, where
# <evidence> is PINS_EVIDENCE_DIR (default: evidence/ of this checkout,
# git-ignored) and <commit> the engine part of the candidate pin id. It writes
# nothing into the store. evidence-publish uploads the files of one such set,
# validated and staged by scripts/pins/evidence.py ("stage"), to the
# pre-release pr-evidence of PINS_EVIDENCE_REPO (default: the GitHub
# repository of the origin remote), then prints the Markdown for the
# pull-request body. PINS_EVIDENCE_UPLOADER names a program run as
# "<it> <repo> <tag> -- <file>..." instead of gh (the self-test's stand-in).
# PINS_EVIDENCE_BUDGET is the size budget per file in bytes (default 4000000).

evidence_root() { echo "${PINS_EVIDENCE_DIR:-$root/evidence}"; }
ev_py() {
    command -v python3 >/dev/null 2>&1 || die "evidence needs python3 (standard library only)"
    python3 -I "$root/scripts/pins/evidence.py" "$@"
}
check_card() { case $1 in ''|*[!A-Za-z0-9]*) die "--card must match [A-Za-z0-9]+, got '$1'";; esac; }
check_pin_id() { case $2 in ''|[.-]*|*[!A-Za-z0-9_.-]*) die "$1 must be a pin directory name [A-Za-z0-9_][A-Za-z0-9_.-]*, got '$2'";; esac; }
# ev_outdir <prefix>: a fresh <evidence>/<prefix>, never inside the pin store
ev_outdir() {
    local ev; ev=$(evidence_root)
    mkdir -p "$ev"
    phys_path "$ev"; local e=$phys_result; phys_path "$(store)"
    case "$e/" in "$phys_result/"*) die "the evidence folder $ev is inside the pin store; evidence writes nothing there";; esac
    [ ! -L "$ev/$1" ] || die "$ev/$1 is a symbolic link"
    rm -rf "${ev:?}/${1:?}"; mkdir -p "$ev/$1"
    echo "$ev/$1"
}
ev_commit() { git -C "$root" rev-parse --short=12 HEAD 2>/dev/null || echo nogit; }
# ev_cleanup_trap: on every exit of the subshell that runs it, die included,
# remove the scratch folder named by wd (never local: bash drops the locals
# before an EXIT trap runs), keeping the exit status
ev_cleanup_trap() { wd=""; _ok=0; trap '_rc=$?; [ -z "$wd" ] || rm -rf "${wd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT; }

# cmd_evidence and cmd_evidence_publish run in a subshell of their own, so
# that their EXIT trap removes the scratch folder however they end
cmd_evidence() (
    local card=adhoc args="$*" out prefix
    ev_cleanup_trap
    if [ "${1:-}" = --synthetic ]; then
        local noise=""; shift
        while [ $# -gt 0 ]; do
            [ $# -ge 2 ] || die "$1 needs a value"
            case $1 in --card) card=$2; check_card "$card";; --noise) noise=$2; check_count --noise "$noise";; *) die "unknown option $1";; esac
            shift 2
        done
        prefix="$card-$(ev_commit)-synthetic-${noise:+noise$noise}"; [ -n "$noise" ] || prefix="${prefix}pattern"
        out=$(ev_outdir "$prefix") || exit 1
        ev_py synth --out "$out" --prefix "$prefix" ${noise:+--noise "$noise"} --meta "card=$card" --meta "commit=$(ev_commit)" \
            --meta "command=pins.sh evidence $args"
        echo "folder: ${out#"$root"/}" && _ok=1
        return
    fi
    [ $# -ge 2 ] || die "usage: pins.sh evidence <renderer> <scenario> [--ref r] [--ref-id d] [--run N | --cand-id d] [--card ID]"
    local renderer=$1 scenario=$2 ref=metal; shift 2
    check_name renderer "$renderer"; check_name scenario "$scenario"
    local cmp_args=()
    while [ $# -gt 0 ]; do
        [ $# -ge 2 ] || die "$1 needs a value"
        case $1 in
            --card) card=$2; check_card "$card";;
            --ref) ref=$2; check_name reference "$ref"; cmp_args+=("$1" "$2");;
            --ref-id|--cand-id) check_pin_id "$1" "$2"; cmp_args+=("$1" "$2");;
            --run|--threshold|--bad-threshold) cmp_args+=("$1" "$2");;
            *) die "unknown option $1";;
        esac
        shift 2
    done
    # compare's own framediff would be built into the store; evidence writes nothing there
    local cmp rc=0 diffbin=${PINS_DIFF:-}
    wd=$(mktemp -d "${TMPDIR:-/tmp}/pins-evidence.XXXXXX"); cmp="$wd/compare.txt"
    if [ -z "$diffbin" ]; then
        diffbin="$wd/framediff"; sh "$root/scripts/pins/build-tool.sh" "$diffbin" "$root/scripts/pins/framediff.c" || { rm -rf "${wd:?}"; die "cannot build framediff"; }
    fi
    # ${a[@]+"${a[@]}"}: bash 3.2 under set -u calls an empty array unbound
    ( PINS_DIFF=$diffbin cmd_compare "$renderer" "$scenario" --ref "$ref" ${cmp_args[@]+"${cmp_args[@]}"} ) > "$cmp" || rc=$?
    local ref_dir cand
    ref_dir=$(sed -n 's/^ref=//p' "$cmp"); cand=$(sed -n 's/^candidate=//p' "$cmp")
    if [ -z "$ref_dir" ] || [ -z "$cand" ]; then rm -rf "${wd:?}"; die "compare found no pair of pins to show (see the message above)"; fi
    local cand_id=${cand##*/} ref_id=${ref_dir##*/}
    prefix="$card-${cand_id%%-*}-$renderer-$scenario"
    out=$(ev_outdir "$prefix") || exit 1
    ev_py build --ref-dir "$ref_dir" --cand-dir "$cand" --compare "$cmp" --out "$out" --prefix "$prefix" \
        --meta "card=$card" --meta "commit=$(ev_commit)" --meta "command=pins.sh evidence $args" \
        --meta "renderer=$renderer" --meta "scenario=$scenario" \
        --meta "reference=$scenario/$ref/$ref_id" --meta "candidate=$scenario/$renderer/$cand_id" \
        --meta "compare-exit=$rc" --meta "ref-caption=REFERENCE $ref" --meta "cand-caption=CANDIDATE $renderer" \
        || { rm -rf "${wd:?}"; die "the evidence step failed"; }
    rm -rf "${wd:?}"
    echo "folder: ${out#"$root"/}" && _ok=1
)

# ev_repo: owner/name of the GitHub repository evidence is published to
ev_repo() {
    local r=${PINS_EVIDENCE_REPO:-}
    if [ -z "$r" ]; then
        r=$(git -C "$root" remote get-url origin 2>/dev/null || true)
        r=${r%.git}; r=${r#*github.com[:/]}
    fi
    [[ $r =~ ^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$ ]] || die "cannot tell the GitHub repository (set PINS_EVIDENCE_REPO=owner/name)"
    echo "$r"
}
# ev_gh_upload <repo> <tag> -- <file>...: only into an existing pre-release, never over an asset
ev_gh_upload() {
    local repo=$1 tag=$2 pre; shift 2
    [ "${1:-}" = -- ] || die "ev_gh_upload: the file names must follow --"
    command -v gh >/dev/null 2>&1 || die "evidence-publish needs gh"
    pre=$(gh release view "$tag" -R "$repo" --json isPrerelease --jq .isPrerelease) ||
        die "no release $tag on $repo; the owner creates it once, as a pre-release that is not marked latest"
    [ "$pre" = true ] || die "the release $tag on $repo is not a pre-release; nothing was uploaded"
    gh release upload "$tag" -R "$repo" "$@"
}

# ev_stage_list <dir>: sets ev_files to the files in the stage folder dir and
# ev_total to their bytes; fails, with the reason in ev_why, unless each is a
# regular file (no link) with an evidence name, lying in dir by physical
# path, and there are at least an image and the manifest
ev_stage_list() {
    local pdir f n size
    ev_files=(); ev_total=0; ev_why=""
    pdir=$(phys_dir "$1") || { ev_why="the stage folder cannot be resolved"; return 1; }
    for f in "$1"/* "$1"/.*; do
        n=${f##*/}
        case $n in .|..) continue;; esac
        [ -e "$f" ] || [ -L "$f" ] || continue
        case $n in [A-Za-z0-9_]*[a-z0-9]) ;; *) n="";; esac
        case $n in *[!A-Za-z0-9_.-]*) n="";; esac
        case $n in *.png|*.gif|*-evidence.txt) ;; *) n="";; esac
        if [ -n "$n" ] && [ -f "$f" ] && [ ! -L "$f" ]; then phys_path "$f"; else phys_result=""; fi
        [ "$phys_result" = "$pdir/$n" ] || { ev_why="the stage folder holds a file it should not"; return 1; }
        size=$(wc -c < "$f") || { ev_why="cannot size a staged file"; return 1; }
        ev_total=$((ev_total + size)); ev_files+=("$f")
    done
    [ ${#ev_files[@]} -ge 2 ] || { ev_why="the stage folder holds no image and manifest"; return 1; }
}

# evidence-publish: scripts/pins/evidence.py ("stage") reads the manifest and
# each image once, checks those bytes and writes them, with a manifest it
# regenerates from the validated fields, into a fresh stage folder, and
# writes the Markdown beside it. What is uploaded is what this function finds
# in the stage folder, each file checked to lie in it by physical path; no
# text another program printed becomes an argument, and every file name
# follows "--".
cmd_evidence_publish() (
    [ $# -ge 1 ] || die "usage: pins.sh evidence-publish <manifest> [file...]"
    ev_cleanup_trap
    local arg
    for arg in "$@"; do
        case $arg in -*) die "evidence-publish: refused: an argument starts with '-' (it takes file names, no option); nothing was uploaded";; esac
    done
    local manifest=$1 tag=pr-evidence repo stage; shift
    repo=$(ev_repo)
    wd=$(mktemp -d "${TMPDIR:-/tmp}/pins-publish.XXXXXX") || die "evidence-publish: no scratch folder; nothing was uploaded"
    stage="$wd/stage"; mkdir "$stage" || { rm -rf "${wd:?}"; die "evidence-publish: no stage folder; nothing was uploaded"; }
    if ! ev_py stage --root "$(evidence_root)" --store "$(store)" --manifest "$manifest" --stage "$stage" \
        --repo "$repo" --markdown "$wd/body.md" -- ${1+"$@"}; then
        rm -rf "${wd:?}"; die "nothing was uploaded"
    fi
    ev_stage_list "$stage" || { rm -rf "${wd:?}"; die "evidence-publish: refused: $ev_why; nothing was uploaded"; }
    echo "evidence-publish: uploading ${#ev_files[@]} files, $ev_total bytes, to the $tag pre-release of $repo; an uploaded asset is public at once and cannot be recalled" >&2
    if [ -n "${PINS_EVIDENCE_UPLOADER:-}" ]; then "$PINS_EVIDENCE_UPLOADER" "$repo" "$tag" -- "${ev_files[@]}"
    else ev_gh_upload "$repo" "$tag" -- "${ev_files[@]}"; fi ||
        { rm -rf "${wd:?}"; die "the upload failed; any file sent before the failure is public (check the release)"; }
    echo "uploaded ${#ev_files[@]} files to the $tag pre-release of $repo"
    echo
    cat "$wd/body.md"
    rm -rf "${wd:?}" && _ok=1
)

# ---- evidence self-test: no network, no game data --------------------------

ev_fail() { echo "  FAIL: $*" >&2; return 1; }
# ev_list <manifest> <file> <kind>: list a file with its true size and digest
ev_list() {
    python3 -I -c 'import hashlib,os,sys; p=sys.argv[2]; d=open(p,"rb").read()
open(sys.argv[1],"a").write("file %s %d %s %s 1x1 1/1\n" % (os.path.basename(p), len(d), hashlib.sha256(d).hexdigest(), sys.argv[3]))' "$@"
}
# ev_craft <how> <file> [text]: rewrite an image the way an adversary would, and
# give its line in the manifest m its true size and digest
ev_craft() {
    python3 -I -c 'import hashlib, os, struct, sys, zlib
sys.path.insert(0, sys.argv[1]); import evidence as e
m, how, p = sys.argv[2], sys.argv[3], sys.argv[4]; d = open(p, "rb").read(); t = sys.argv[5].encode() if len(sys.argv) > 5 else b""
if how == "after-iend": d += b"PACK" + b"GAMEDATA" * 512
elif how == "sig-data": d = e.PNG_SIG + b"PACK" + b"GAMEDATA" * 512
elif how == "gif-junk": d = b"GIF89a" + b"Q2DEMO.." * 512
elif how == "gif-after-trailer": d += b"PACK" + b"GAMEDATA" * 64
elif how == "ztxt": d = d[:-12] + e._chunk(b"zTXt", b"Comment\0\0" + zlib.compress(t)) + d[-12:]
elif how == "pixels":  # a valid PNG of the same size whose stored (uncompressed) pixels hold t
    w, h = struct.unpack(">II", d[16:24]); rows = b"\0" + t.ljust(3 * w, b"\0") + (b"\0" * (1 + 3 * w)) * (h - 1)
    d = e.PNG_SIG + e._ihdr(w, h) + e._chunk(b"IDAT", zlib.compress(rows, 0)) + e._chunk(b"IEND", b"")
elif how == "content": d = t
elif how == "bad-sig": d = b"\x88" + d[1:]
elif how.startswith("gif-"):
    w = 800  # the end of the header, palette and loop block
    if how == "gif-palette": d = d[:13] + bytes([d[13] ^ 1]) + d[14:]
    elif how == "gif-comment": d = d[:w] + b"\x21\xfe\x05hello\x00" + d[w:]
    elif how == "gif-subblock":  # one more sub-block of data after the LZW stream of the first frame
        q = w + 19
        while d[q]: q += 1 + d[q]
        d = d[:q] + b"\x05PACK!" + d[q:]
    else: raise SystemExit("ev_craft: " + how)
else:  # a change to one chunk of a PNG, its CRC made right again
    ch = e.png_chunks(d); kinds = [k for k, _ in ch]
    def at(kind): return kinds.index(kind)
    if how == "actl": i = at(b"acTL"); ch[i] = (b"acTL", ch[i][1][:4] + struct.pack(">I", 1))
    elif how == "fctl": i = at(b"fcTL"); ch[i] = (b"fcTL", ch[i][1][:20] + struct.pack(">H", 250) + ch[i][1][22:])
    elif how == "fdat-seq": i = at(b"fdAT"); ch[i] = (b"fdAT", struct.pack(">I", 99) + ch[i][1][4:])
    elif how == "idat-junk": i = at(b"IDAT"); ch[i] = (b"IDAT", ch[i][1] + b"PACKjunk")
    elif how == "idat-short": i = at(b"IDAT"); raw = zlib.decompress(ch[i][1]); ch[i] = (b"IDAT", zlib.compress(raw[:len(raw) // 2], 9))
    elif how == "fdat-junk": i = at(b"fdAT"); ch[i] = (b"fdAT", ch[i][1] + b"PACKjunk")
    elif how == "idat-noend":
        i = at(b"IDAT"); c = zlib.compressobj(9); ch[i] = (b"IDAT", c.compress(zlib.decompress(ch[i][1])) + c.flush(zlib.Z_SYNC_FLUSH))
    elif how == "filter3":
        i = at(b"IDAT"); raw = bytearray(zlib.decompress(ch[i][1])); raw[0] = 3; ch[i] = (b"IDAT", zlib.compress(bytes(raw), 9))
    else: raise SystemExit("ev_craft: " + how)
    d = e.PNG_SIG + b"".join(e._chunk(k, b) for k, b in ch)
open(p, "wb").write(d)
out = []
for line in open(m).read().split("\n")[:-1]:
    w = line.split(" ")
    if w[0] == "file" and w[1] == os.path.basename(p):
        w[2], w[3] = str(len(d)), hashlib.sha256(d).hexdigest()
    out.append(" ".join(w))
open(m, "w").write("\n".join(out) + "\n")' "$root/scripts/pins" "$m" "$@"
}
# ev_case [build|synth]: a fresh copy of an evidence set; sets d (its folder),
# p (its prefix), m (its manifest), still, clip and gif
ev_case() {
    local t; t=$(ls -d "$tmp/tpl/${1:-build}"/*)
    rm -rf "${PINS_EVIDENCE_DIR:?}"; mkdir -p "$PINS_EVIDENCE_DIR"; cp -R "$t" "$PINS_EVIDENCE_DIR/"
    p=${t##*/}; d="$PINS_EVIDENCE_DIR/$p"; m="$d/$p-evidence.txt"
    still="$d/$p-still.png"; clip="$d/$p-clip.png"; gif="$d/$p-clip.gif"
    rm -rf "${tmp:?}/got"; mkdir "$tmp/got"; : > "$tmp/uploaded"; : > "$tmp/upload-args"
}
# ev_refused <reason> [publish args]: publish must fail naming the reason,
# print neither the scratch path nor the test identity, and upload nothing
ev_refused() {
    local why=$1 rep; shift
    rep=$( (cmd_evidence_publish "$@") 2>&1 ) && { ev_fail "publish must be refused ($why): $rep"; return 1; }
    case $rep in *"refused: "*"$why"*) ;; *) ev_fail "the refusal must say '$why', got: $rep"; return 1;; esac
    case $rep in *"$tmp"*|*evidencetestuser*) ev_fail "the refusal prints what it hides: $rep"; return 1;; esac
    [ ! -s "$tmp/uploaded" ] && [ ! -s "$tmp/upload-args" ] || ev_fail "a refused publish uploaded: $(cat "$tmp/uploaded")" || return 1
}
ev_count() { [ "$(wc -l < "$tmp/uploaded" | tr -d ' ')" -eq "$1" ] || ev_fail "$2: $(cat "$tmp/uploaded")"; }
# ev_td / ev_td_empty <what>: a fresh, empty TMPDIR for the next refused call,
# and the check that the call left nothing in it (no scratch or stage folder)
ev_td() { rm -rf "${tmp:?}/td"; mkdir "$tmp/td"; }
ev_td_empty() { [ -z "$(ls -A "$tmp/td")" ] || ev_fail "$1 left scratch files behind: $(cd "$tmp/td" && find . | sort | tr '\n' ' ')"; }
ev_st_publish_ok() {
    ev_case build
    local rep; rep=$(cmd_evidence_publish "$m" 2>"$tmp/err") || ev_fail "publish of a built set must pass: $rep $(cat "$tmp/err")" || return 1
    ev_count 4 "publish must upload the 3 images and the manifest" || return 1
    [ "$(cat "$tmp/upload-args")" = "example/repo pr-evidence" ] || ev_fail "the uploader must get the repository, the tag and -- before the files" || return 1
    grep -q "uploading 4 files, [0-9]* bytes, to the pr-evidence pre-release of example/repo; an uploaded asset is public at once and cannot be recalled" "$tmp/err" ||
        ev_fail "publish must say where, how much and that it cannot be recalled: $(cat "$tmp/err")" || return 1
    cmp -s "$tmp/got/$p-evidence.txt" "$m" || ev_fail "the regenerated manifest must equal the one evidence wrote" || return 1
    local u="https://github.com/example/repo/releases/download/pr-evidence/$p" line
    for line in '### Evidence: `world` on `soft`' "Reference \`world/metal/ref-1\`, candidate \`world/soft/" '; `frames=2 failed=' \
        "](${u}-still.png)" "![world: clip, 2 frames at 500 ms each](${u}-clip.png)" "[$p-clip.gif](${u}-clip.gif)" \
        '| `world-000001.tga` | 0.' "[$p-evidence.txt](${u}-evidence.txt)"; do
        case $rep in *"$line"*) ;; *) ev_fail "the Markdown must hold '$line': $rep"; return 1;; esac
    done
    ev_case build; rep=$(cmd_evidence_publish "$m" "$still" 2>/dev/null) || ev_fail "publishing one listed file must pass" || return 1
    ev_count 2 "one named file and the manifest must be uploaded" || return 1
    case $rep in *"-clip."*) ev_fail "the Markdown must name only what was uploaded: $rep"; return 1;; esac
    ev_case synth; rep=$(cmd_evidence_publish "$m" 2>/dev/null) || ev_fail "publish of the synthetic set must pass: $rep" || return 1
    ev_count 4 "the synthetic set has 3 images and the manifest" || return 1
    case $rep in *'### Evidence: synthetic test pattern (no game content)'*"![synthetic test pattern](https://"*) ;; *) ev_fail "synthetic Markdown: $rep"; return 1;; esac
}
ev_st_card_only() {
    # the build template was made by "evidence soft world --card T1" alone (see cmd_evidence_selftest)
    local o; o=$(ls -d "$tmp/tpl/build"/*); o="$o/${o##*/}"
    [ -f "$o-still.png" ] && [ -f "$o-clip.png" ] && [ -f "$o-clip.gif" ] || ev_fail "evidence with only --card must write the still, the clip and the GIF" || return 1
    grep -q '^worst-frame world-000001.tga$' "$o-evidence.txt" || ev_fail "the still must show the worst frame" || return 1
    grep -q '^reference world/metal/ref-1$' "$o-evidence.txt" || ev_fail "the default reference must be metal" || return 1
    grep -q "^candidate world/soft/$(run_id world 1)\$" "$o-evidence.txt" || ev_fail "the default candidate must be this checkout's run" || return 1
}
ev_st_synthetic() {
    # the command itself, in a shell of its own: its files, its line and its status
    local noise o st
    for noise in "" 1000; do
        o=$(cmd_evidence --synthetic --card T2 ${noise:+--noise "$noise"} 2>&1); st=$?
        [ "$st" -eq 0 ] || ev_fail "evidence --synthetic${noise:+ --noise} ended with status $st: $o" || return 1
        case $o in *"folder: "*"/T2-$(ev_commit)-synthetic-${noise:+noise}"*) ;; *) ev_fail "evidence --synthetic${noise:+ --noise} did not name its folder: $o"; return 1;; esac
    done
    # a value that is missing is refused, not a good end
    if o=$(cmd_evidence --synthetic --card 2>&1); then ev_fail "evidence --synthetic --card with no value must fail"; return 1; fi
}
ev_st_args() {
    # a file argument that is an option (it once overrode the evidence root)
    ev_case; mkdir -p "$tmp/elsewhere/$p"; cp "$m" "$tmp/elsewhere/$p/"
    ev_refused "starts with '-'" "$tmp/elsewhere/$p/$p-evidence.txt" --root "$tmp/elsewhere" || return 1
    ev_refused "starts with '-'" "$m" -- "$still" || return 1
    ev_refused "starts with '-'" --manifest "$m" || return 1
    # the Python entry point: only known options, each once, file names only after --
    local rep arg why
    for arg in "--root $tmp --root $tmp:given twice" "--bogus x:does not take" "stray:does not take" "--manifest:needs a value" \
        "--root $tmp:needs --manifest --markdown --repo --stage --store"; do
        why=${arg##*:}; arg=${arg%:*}
        # shellcheck disable=SC2086
        if rep=$(ev_py stage $arg 2>&1); then ev_fail "evidence.py stage $arg must be refused"; return 1; fi
        case $rep in *"$why"*) ;; *) ev_fail "evidence.py stage $arg must say '$why': $rep"; return 1;; esac
    done
    # a manifest name carrying a newline and uploader arguments
    ev_case; local evil="$d/$p-still.png"$'\n'"--clobber"$'\n'"pak0.pak"$'\n'"b-evidence.txt"
    cp "$m" "$evil"; printf 'PACK' > "$d/pak0.pak"
    ev_refused "manifest name" "$evil" || return 1
    ev_case; cp "$m" "$d/other-evidence.txt"
    ev_refused "not named after the set" "$d/other-evidence.txt" || return 1
    ev_case; mv "$d" "$PINS_EVIDENCE_DIR/other"
    ev_refused "not named after the set" "$PINS_EVIDENCE_DIR/other/$p-evidence.txt" || return 1
    # evidence.py itself refuses a file argument that starts with '-', even one that resolves into the set
    ev_case; mkdir -p "$PINS_EVIDENCE_DIR/-x" "$tmp/st2"
    if rep=$(cd "$PINS_EVIDENCE_DIR" && ev_py stage --root "$PINS_EVIDENCE_DIR" --store "$PINS_STORE" --manifest "$m" \
        --stage "$tmp/st2" --repo example/repo --markdown "$tmp/st2.md" -- "-x/../$p/$p-still.png" 2>&1); then
        ev_fail "evidence.py stage must refuse a file argument starting with '-'"; return 1
    fi
    case $rep in *"not one of the files of this set"*) ;; *) ev_fail "a file argument starting with '-': $rep"; return 1;; esac
}
ev_st_place() {
    ev_case; mkdir -p "$tmp/elsewhere/$p"; cp "$m" "$tmp/elsewhere/$p/"
    ev_refused "outside the evidence folder" "$tmp/elsewhere/$p/$p-evidence.txt" || return 1
    ev_case; mkdir -p "$PINS_EVIDENCE_DIR/deeper"; mv "$d" "$PINS_EVIDENCE_DIR/deeper/"
    ev_refused "outside the evidence folder" "$PINS_EVIDENCE_DIR/deeper/$p/$p-evidence.txt" || return 1
    ev_case; mv "$m" "$tmp/real-manifest"; ln -s "$tmp/real-manifest" "$m"
    ev_refused "the manifest cannot be opened" "$m" || return 1
    ev_case; mv "$still" "$tmp/real-still.png"; ln -s "$tmp/real-still.png" "$still"
    ev_refused "cannot be opened" "$m" || return 1
    if [ "$(id -u)" -ne 0 ]; then ev_case; chmod 000 "$still"; ev_refused "cannot be opened" "$m" || return 1; chmod 644 "$still"; fi
    ev_case; rm "$gif"; mkdir "$gif"
    ev_refused "not a regular file" "$m" || return 1
    ev_case; cp "$still" "$d/extra.png"
    ev_refused "not one of the files of this set" "$m" "$d/extra.png" || return 1
    ev_refused "not one of the files of this set" "$m" "$tmp/tpl/build/$p/$p-still.png" || return 1
    # an evidence folder inside the pin store
    ( PINS_EVIDENCE_DIR="$PINS_STORE/ev"; ev_case; ev_refused "inside the pin store" "$m" ) || { rm -rf "${PINS_STORE:?}/ev"; return 1; }
    rm -rf "${PINS_STORE:?}/ev"
}
ev_st_content() {
    ev_case; ev_craft after-iend "$still"
    ev_refused "not a whole PNG" "$m" || return 1
    ev_case; ev_craft bad-sig "$still"
    ev_refused "not a whole PNG" "$m" || return 1
    ev_case; ev_craft sig-data "$still"
    ev_refused "not a whole PNG" "$m" || return 1
    ev_case; ev_craft after-iend "$clip"
    ev_refused "not a whole PNG" "$m" || return 1
    ev_case; ev_craft gif-junk "$gif"
    ev_refused "GIF header" "$m" || return 1
    ev_case; ev_craft gif-after-trailer "$gif"
    ev_refused "does not end at its trailer" "$m" || return 1
    local how why
    for how in "actl:animation control" "fctl:frame control" "fdat-seq:out of sequence" "idat-junk:decompress to the stated size" "fdat-junk:decompress to the stated size" "idat-short:decompress to the stated size" \
        "idat-noend:decompress to the stated size" "filter3:filter the encoder does not write"; do
        why=${how#*:}; how=${how%%:*}
        ev_case; ev_craft "$how" "$clip"
        ev_refused "$why" "$m" || return 1
    done
    ev_case; ev_craft filter3 "$still"
    ev_refused "filter the encoder does not write" "$m" || return 1
    for how in "gif-palette:GIF header" "gif-comment:frame header" "gif-subblock:decode to the stated size"; do
        why=${how#*:}; how=${how%%:*}
        ev_case; ev_craft "$how" "$gif"
        ev_refused "$why" "$m" || return 1
    done
    # the manifest states a size the image does not have
    ev_case; sed -i.bak 's/^\(file [^ ]*-still.png [0-9]* [0-9a-f]* png \)[0-9]*x/\1999x/' "$m"; rm "$m.bak"
    ev_refused "PNG header" "$m" || return 1
    ev_case; ev_craft ztxt "$still" evidencetestuser
    LOGNAME=evidencetestuser ev_refused "chunks are not exactly" "$m" || return 1
    ev_case; printf 'x' >> "$gif"
    ev_refused "digest differs" "$m" || return 1
    # the same size, one byte changed
    ev_case; python3 -I -c 'import sys; p = sys.argv[1]; d = bytearray(open(p, "rb").read()); d[-2] ^= 1; open(p, "wb").write(d)' "$gif"
    ev_refused "digest differs" "$m" || return 1
    ev_case; PINS_EVIDENCE_BUDGET=1000 ev_refused "over the budget of 1000 bytes" "$m" || return 1
    ev_case; sed -i.bak 's/^budget .*/budget 1000/' "$m"; rm "$m.bak"
    ev_refused "over the budget of 1000 bytes" "$m" || return 1
    # game and store data, by name: named after the manifest, or listed in it
    # (ev_st_manifest lists each kind), and by content, as the still
    local name content
    for name in game.pak trace.q2r manifest.txt world-000000.tga; do
        case $name in
            *.pak) content='PACK';; *.q2r) content='Q2REFREC';;
            manifest.txt) content='world-000000.tga soft 640x480';; *) content='data';;
        esac
        ev_case; printf '%s\n' "$content" > "$d/$name"
        ev_refused "not one of the files of this set" "$m" "$d/$name" || return 1
        ev_list "$m" "$d/$name" png
        ev_refused "not the ones evidence writes" "$m" || return 1
        ev_case; ev_craft content "$still" "$content"
        ev_refused "not a whole PNG" "$m" || return 1
    done
}
ev_st_identity() {
    # in the pixels of a valid PNG: the raw bytes hold the user name, and a home path
    ev_case; ev_craft pixels "$still" evidencetestuser
    LOGNAME=evidencetestuser ev_refused "host name, user name or home path" "$m" || return 1
    ev_case; ev_craft pixels "$still" "$(printf '/%s/' Users)nobody"
    ev_refused "absolute home path" "$m" || return 1
    # in the manifest: a set made for a card that is the user name
    ev_case
    local q=evidencetestuser-c0ffee000000-synthetic-pattern
    ev_py synth --out "$PINS_EVIDENCE_DIR/$q" --prefix "$q" --size 32x24x2 --meta card=evidencetestuser \
        --meta commit=c0ffee000000 --meta 'command=pins.sh evidence --synthetic --card evidencetestuser' >/dev/null
    LOGNAME=evidencetestuser ev_refused "host name, user name or home path" "$PINS_EVIDENCE_DIR/$q/$q-evidence.txt" || return 1
    # in the asset names: an identity string that spans the card and the commit (the file lines carry the names)
    ev_case synth
    LOGNAME=T1-c0ffee000000 ev_refused "the manifest holds a host name, user name or home path" "$m" || return 1
}
# ev_variants <manifest> [<regex> <replacement> <reason>]...: every variant of the
# manifest (the first match of the regex, multi-line, replaced; "@md" puts
# Markdown-active text at the end of each line in turn) must be refused by the
# manifest parser of evidence-publish with the reason, printing none of it
ev_variants() {
    python3 -I -c 'import re, sys
sys.path.insert(0, sys.argv[1]); import evidence as e
base = open(sys.argv[2]).read(); a = sys.argv[3:]; bad = 0
md = "x` @team <img src=x> [l](https://example.invalid/a)"
lines = base[:-1].split("\n"); out = []
for pat, rep, why in zip(a[0::3], a[1::3], a[2::3]):
    if pat == "@md":
        out += [("Markdown at the end of line %d" % (i + 1), "\n".join(l + md * (j == i) for j, l in enumerate(lines)) + "\n", why) for i in range(len(lines))]
    else:
        out.append((pat, re.sub(pat, rep, base, count=1, flags=re.M), why))
for what, text, why in out:
    try:
        if text == base:
            raise ValueError("changed nothing")
        e.parse_manifest(text.encode("utf-8"))
        msg = "accepted"
    except SystemExit as x:
        msg = str(x)
        if "refused: " in msg and why in msg and not any(s in msg for s in ("example.invalid", "@team", "<img")):
            continue
    except ValueError as x:
        msg = str(x)
    print("  FAIL: the manifest variant %r must be refused with %r: %s" % (what, why, msg), file=sys.stderr); bad = 1
sys.exit(bad)' "$root/scripts/pins" "$@"
}
ev_st_manifest() {
    # end to end: a pin-store manifest line, free text, Markdown in a field
    ev_case; printf 'world-000000.tga soft 640x480\n' >> "$m"
    ev_refused "not a line evidence writes" "$m" || return 1
    ev_case; printf 'note free text\n' >> "$m"
    ev_refused "not a line evidence writes" "$m" || return 1
    ev_case; sed -i.bak 's/^renderer soft$/renderer soft[l](https:\/\/example.invalid\/a)/' "$m"; rm "$m.bak"
    ev_refused "not a line evidence writes" "$m" || return 1
    # the parser, one variant at a time: Markdown-active text in every field,
    # values and combinations the builder cannot write, and the form
    ev_case
    local s; s=$(sed -n 's/^file \([^ ]*-still.png\) \([0-9]*\) \([0-9a-f]*\) .*/\1 \2 \3/p' "$m")
    local listed=() n many=""
    for n in $(seq 10 57); do many="${many}score world-0000$n.tga 0.000000 0.000000 ok"$'\n'; done
    for n in game.pak game.pk3 game.zip game.dm2 intro.cin trace.q2r manifest.txt world-000000.tga engine.log timedemo.txt complete incomplete; do
        listed+=('\Z' "file $n 5 ${s##* } png 1x1 1/1"$'\n' "not the ones evidence writes")
    done
    ev_variants "$m" @md '' 'refused' \
        '\Z' $'world-000000.tga soft 640x480\n' 'not a line evidence writes' \
        '\Z' $'note free text\n' 'not a line evidence writes' \
        '^renderer soft$' 'renderer Soft' 'not a line evidence writes' \
        '^summary .*' 'summary frames=2 extra' 'not a line evidence writes' \
        '^score world-000000.tga .*' 'score world-000000.tga 1e-5 - ok' 'not a line evidence writes' \
        '^score world-000000.tga (\S+) (\S+) \S+' 'score world-000000.tga \1 \2 bad' 'not a line evidence writes' \
        '^commit .*' 'commit C0FFEE000000' 'not a line evidence writes' \
        ' 1/1$' ' 1/9' 'not a line evidence writes' \
        '^(file \S+ )\d+' '\g<1>x' 'not a line evidence writes' \
        '^card .*\n' '\g<0>\g<0>' 'not a line evidence writes' \
        '^ref-caption .*' 'ref-caption REFERENCE soft' 'do not agree' \
        '^cand-caption .*' 'cand-caption CANDIDATE metal' 'do not agree' \
        '^candidate world/soft/' 'candidate world/metal/' 'do not agree' \
        '^candidate world/' 'candidate skywater/' 'do not agree' \
        '^reference world/' 'reference skywater/' 'do not agree' \
        '^frames 2$' 'frames 3' 'do not agree' \
        '^worst-frame .*' 'worst-frame world-000009.tga' 'do not agree' \
        '^clip-frames 2$' 'clip-frames 3' 'do not agree' \
        '^diff-gain 8$' 'diff-gain 9' 'do not agree' \
        '^clip-delay-ms 500$' 'clip-delay-ms 501' 'do not agree' \
        '^budget .*' 'budget exempt: a size-limit probe' 'do not agree' \
        ' --card T1$' ' --card T2' 'do not agree' \
        '^card T1$' 'card T2' 'do not agree' \
        '^command pins.sh evidence soft world' 'command pins.sh evidence metal world' 'do not agree' \
        '^command pins.sh evidence soft world' 'command pins.sh evidence soft skywater' 'do not agree' \
        '^command .*' '\g<0> --ref soft' 'do not agree' \
        '^command .*' '\g<0> --cand-id other' 'do not agree' \
        '^command .*' '\g<0> --ref-id other' 'do not agree' \
        '^command .*' '\g<0> --bogus 1' 'command is not one' \
        '^command .*' '\g<0> --run 0' 'command is not one' \
        '^command .*' '\g<0> --card' 'command is not one' \
        '^summary .*\n' '' 'does not hold exactly the fields' \
        '^(card .*\n)(commit .*\n)' '\2\1' 'does not hold exactly the fields' \
        '^(file \S+-still.png .*\n)(file .*\n)' '\2\1' 'not the ones evidence writes' \
        '^(file \S+-still.png \d+ \S+ )png' '\1apng' 'not the ones evidence writes' \
        '^(file \S+-still.png \d+ \S+ png \d+x\d+ 1/1\n)' '' 'not the ones evidence writes' \
        '^(summary .*\n)(score .*\n)' '\1\2\2' 'do not agree' \
        '^(score .*\n)((?:score .*\n)+)(file .*\n)' '\2\3\1' 'not in the form' \
        '\n' $'\r\n' 'line endings' \
        '\n\Z' '' 'line endings' \
        '\Z' $'\xc3\xa9\n' 'not plain ASCII' \
        '^pins-evidence 1$' 'pins-evidence 2' 'does not start with' \
        '^frames 2\nclip-frames 2\n((?:.*\n){5})' "frames 50"$'\n'"clip-frames 49"$'\n''\1'"$many" 'do not agree' \
        "${listed[@]}" || return 1
    ev_case synth
    ev_variants "$m" @md '' 'refused' \
        '^clip-delay-ms 125$' 'clip-delay-ms 500' 'do not agree' \
        '^card T1$' 'card T2' 'do not agree' \
        '^command .*' '\g<0> --noise 5' 'do not agree' \
        '^(command .*)(\n(?:.*\n)*?)budget .*' '\1 --noise 5\2budget exempt: a size-limit probe' 'do not agree' \
        '^budget .*' 'budget exempt: a size-limit probe' 'do not agree' \
        '^command pins.sh evidence --synthetic' 'command pins.sh evidence soft world' 'does not hold exactly the fields' \
        '^(content .*\n)' '\1score world-000000.tga 0.1 0.1 ok\n' 'does not hold exactly the fields' || return 1
}
ev_st_fail_closed() {
    # an uploader that fails is a failure, and a crash of the stage step is a refusal
    ev_case; printf '#!/bin/sh\nexit 1\n' > "$tmp/fail-upload"; chmod +x "$tmp/fail-upload"
    local rep
    ev_td
    if rep=$( (TMPDIR="$tmp/td" PINS_EVIDENCE_UPLOADER="$tmp/fail-upload" cmd_evidence_publish "$m") 2>&1 ); then ev_fail "a failing uploader must fail the publish"; return 1; fi
    case $rep in *"the upload failed"*) ;; *) ev_fail "a failing upload must say so: $rep"; return 1;; esac
    ev_td_empty "a failing upload" || return 1
    mkdir -p "$tmp/st"
    if rep=$(ev_py stage --root "$PINS_EVIDENCE_DIR" --store "$PINS_STORE" --manifest "$m" --stage "$tmp/no-such-dir" \
        --repo example/repo --markdown "$tmp/st/md" 2>&1); then ev_fail "stage into a missing folder must fail"; return 1; fi
    case $rep in *"refused: unexpected FileNotFoundError; nothing was staged") ;; *) ev_fail "a crash must be a refusal that prints no path: $rep"; return 1;; esac
    : > "$tmp/st/x"
    if rep=$(ev_py stage --root "$PINS_EVIDENCE_DIR" --store "$PINS_STORE" --manifest "$m" --stage "$tmp/st" \
        --repo example/repo --markdown "$tmp/st/md" 2>&1); then ev_fail "stage into a used folder must fail"; return 1; fi
    case $rep in *"stage folder is not empty"*) ;; *) ev_fail "a used stage folder: $rep"; return 1;; esac
    if rep=$(ev_py stage --root "$PINS_EVIDENCE_DIR" --store "$PINS_STORE" --manifest "$m" --stage "$tmp/st" \
        --repo 'example/repo](x' --markdown "$tmp/st/md" 2>&1); then ev_fail "a bad repository must fail"; return 1; fi
    case $rep in *"not owner/name"*) ;; *) ev_fail "a bad repository: $rep"; return 1;; esac
    if rep=$( (PINS_EVIDENCE_REPO='example/repo x' cmd_evidence_publish "$m") 2>&1 ); then ev_fail "a bad PINS_EVIDENCE_REPO must fail"; return 1; fi
    case $rep in *"cannot tell the GitHub repository"*) ;; *) ev_fail "a bad PINS_EVIDENCE_REPO: $rep"; return 1;; esac
    [ ! -s "$tmp/uploaded" ] || ev_fail "a failed publish uploaded" || return 1
}
ev_st_stage_list() {
    local s="$tmp/sl" bad
    ev_sl() { rm -rf "${s:?}"; mkdir "$s"; printf 'a' > "$s/a-still.png"; printf 'bb' > "$s/a-evidence.txt"; }
    ev_sl; ev_stage_list "$s" || ev_fail "a stage folder of an image and a manifest must list: $ev_why" || return 1
    [ ${#ev_files[@]} -eq 2 ] && [ "$ev_total" -eq 3 ] || ev_fail "the listing must count 2 files and 3 bytes: ${ev_files[*]+"${ev_files[*]}"} $ev_total" || return 1
    for bad in link newline txt hidden dash dir one; do
        ev_sl
        case $bad in
            link) ln -s "$s/a-still.png" "$s/b-still.png";; newline) printf x > "$s/b"$'\n'"c.png";;
            txt) printf x > "$s/notes.txt";; hidden) printf x > "$s/.b.png";; dash) printf x > "$s/-b.png";;
            dir) mkdir "$s/b.png";; one) rm "$s/a-still.png";;
        esac
        if ev_stage_list "$s"; then ev_fail "a stage folder with $bad must not list"; return 1; fi
        case $ev_why in *"should not"*|*"no image and manifest"*) ;; *) ev_fail "stage folder with $bad: $ev_why"; return 1;; esac
    done
    # publish acts on that refusal: a file planted in the stage folder after the stage step
    ev_case
    ( ev_py() { python3 -I "$root/scripts/pins/evidence.py" "$@" && printf x > "$stage/.planted.png"; }
      ev_refused "the stage folder holds a file it should not" "$m" ) || return 1
}
# the gh path, through a stub gh first on PATH (never the real one): an
# existing pre-release, -R, and -- before the files; and a release that is
# not a pre-release refuses before any upload
ev_st_gh() {
    mkdir -p "$tmp/bin"
    printf '%s\n' '#!/bin/sh' "echo \"\$*\" >> '$tmp/gh-calls'" \
        'case "$1 $2" in "release view") echo "${GH_STUB_PRE:-true}";; "release upload") ;; *) exit 9;; esac' > "$tmp/bin/gh"
    chmod +x "$tmp/bin/gh"
    ev_case; : > "$tmp/gh-calls"
    ( PATH="$tmp/bin:$PATH"; unset PINS_EVIDENCE_UPLOADER; [ "$(command -v gh)" = "$tmp/bin/gh" ] || exit 1
      cmd_evidence_publish "$m" >/dev/null 2>&1 ) || ev_fail "publish through gh must pass: $(cat "$tmp/gh-calls")" || return 1
    grep -q "^release view pr-evidence -R example/repo --json isPrerelease" "$tmp/gh-calls" || ev_fail "publish must ask gh whether pr-evidence is a pre-release" || return 1
    grep -q "^release upload pr-evidence -R example/repo -- [^-]" "$tmp/gh-calls" || ev_fail "the gh upload must name the repository and put -- before the files: $(cat "$tmp/gh-calls")" || return 1
    ev_case; : > "$tmp/gh-calls"; ev_td
    local rep
    if rep=$( (PATH="$tmp/bin:$PATH"; unset PINS_EVIDENCE_UPLOADER; [ "$(command -v gh)" = "$tmp/bin/gh" ] || exit 0
        TMPDIR="$tmp/td" GH_STUB_PRE=false cmd_evidence_publish "$m") 2>&1 ); then ev_fail "a release that is not a pre-release must be refused"; return 1; fi
    case $rep in *"is not a pre-release"*) ;; *) ev_fail "a release that is not a pre-release: $rep"; return 1;; esac
    # the refusal comes from die inside the gh helper; the staged set must still go
    ev_td_empty "a refusal of the gh helper" || return 1
    if grep -q '^release upload' "$tmp/gh-calls"; then ev_fail "a release that is not a pre-release got an upload"; return 1; fi
}
ev_st_noise() {
    ev_case noise
    local rep; rep=$(cmd_evidence_publish "$m" 2>/dev/null) || ev_fail "publish of the noise probe must pass: $rep" || return 1
    ev_count 2 "the noise probe has one image and the manifest" || return 1
    case $rep in *"![synthetic: clip, 1 frames at 500 ms each](https://"*) ;; *) ev_fail "noise Markdown: $rep"; return 1;; esac
    ev_variants "$m" '^command (.*) --noise 1000$' 'command \1' 'do not agree' \
        '^budget .*' 'budget 4000000' 'do not agree' || return 1
    ev_case noise
    PINS_EVIDENCE_BUDGET=1000 ev_refused "over the budget of 1000 bytes" "$m" || return 1
}
ev_st_evidence() {
    local diff="$tmp/framediff" a="$PINS_STORE/world/soft/aaaa-1" b="$PINS_STORE/world/soft/aaaa-1-r2" i
    mkdir -p "$a" "$b"
    for i in 0 1 2; do "$diff" --gen "$a/world-00000$i.tga" 64 48 "$i"; cp "$a/world-00000$i.tga" "$b/"; done
    "$diff" --perturb "$a/world-000001.tga" "$b/world-000001.tga" 40
    touch "$a/complete" "$b/complete" "$a/engine.log" "$b/engine.log"
    local rep; rep=$(cmd_evidence soft world --ref soft --ref-id aaaa-1 --cand-id aaaa-1-r2 --card T1) || ev_fail "evidence over two fixture pins must pass: $rep" || return 1
    local o="$PINS_EVIDENCE_DIR/T1-aaaa-soft-world"
    [ -f "$o/T1-aaaa-soft-world-still.png" ] && [ -f "$o/T1-aaaa-soft-world-clip.png" ] && [ -f "$o/T1-aaaa-soft-world-clip.gif" ] || ev_fail "evidence must write the still, the clip and the GIF: $(ls "$o")" || return 1
    grep -q '^worst-frame world-000001.tga$' "$o/T1-aaaa-soft-world-evidence.txt" || ev_fail "the still must show the worst frame" || return 1
    grep -q '^reference world/soft/aaaa-1$' "$o/T1-aaaa-soft-world-evidence.txt" || ev_fail "the manifest must name the pins relative to the store" || return 1
    if grep -qF "$tmp" "$o"/*; then ev_fail "an output holds the scratch path"; return 1; fi
    ls "$b" | grep -qv -e '\.tga$' -e '^complete$' -e '^engine\.log$' && { ev_fail "evidence wrote into the pin store"; return 1; }
    [ "$(ls "$PINS_STORE")" = world ] || ev_fail "evidence wrote into the pin store: $(ls "$PINS_STORE")" || return 1
    ev_td
    rep=$( (TMPDIR="$tmp/td" PINS_EVIDENCE_DIR="$PINS_STORE/ev" cmd_evidence soft world --ref soft --ref-id aaaa-1 --cand-id aaaa-1-r2) 2>&1 ) &&
        { ev_fail "an evidence folder inside the store must be refused"; return 1; }
    case $rep in *"inside the pin store"*) ;; *) ev_fail "an evidence folder inside the store: $rep"; return 1;; esac
    ev_td_empty "a refused evidence folder" || return 1
    rep=$( (cmd_evidence soft world --ref soft --ref-id aaaa-1 --cand-id aaaa-1-r2 --card 'a/b') 2>&1 ) && { ev_fail "a card with a slash must be refused"; return 1; }
    case $rep in *"--card must match"*) ;; *) ev_fail "a card with a slash: $rep"; return 1;; esac
    rep=$( (cmd_evidence soft world --ref soft --ref-id aaaa-1 --cand-id -aaaa) 2>&1 ) && { ev_fail "a pin id starting with '-' must be refused"; return 1; }
    case $rep in *"--cand-id must be a pin directory name"*) ;; *) ev_fail "a pin id starting with '-': $rep"; return 1;; esac
    rm -rf "${a:?}" "${b:?}" "${PINS_EVIDENCE_DIR:?}/T1-aaaa-soft-world"
}

cmd_evidence_selftest() {
    command -v python3 >/dev/null 2>&1 || { echo "evidence selftest: python3 not found, skipped"; return 0; }
    # the self-test must not depend on, or act on, the caller's environment: a
    # git hook's GIT_INDEX_FILE or GIT_DIR, or any PINS_ setting
    unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_COMMON_DIR \
        GIT_NAMESPACE GIT_CEILING_DIRECTORIES GIT_DISCOVERY_ACROSS_FILESYSTEM
    unset PINS_EVIDENCE_BUDGET PINS_EVIDENCE_UPLOADER PINS_EVIDENCE_REPO PINS_EVIDENCE_DIR \
        PINS_BIN PINS_BASEDIR PINS_DEMO PINS_WIDTH PINS_HEIGHT PINS_EVERY PINS_TIMEOUT PINS_DRYRUN PINS_STORE PINS_DIFF PINS_TRACE PINS_SEED \
        PINS_HIDPI
    ev_py selftest
    scratch_outside_git pins-ev
    _ok=0
    trap '_rc=$?; rm -rf "$tmp"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
    export PINS_STORE="$tmp/store" PINS_EVIDENCE_DIR="$tmp/ev" PINS_EVIDENCE_REPO=example/repo PINS_EVIDENCE_UPLOADER="$tmp/fake-upload"
    # the stand-in uploader: "<it> <repo> <tag> -- <file>..."; keeps a copy of what it was given
    printf '%s\n' '#!/bin/sh' '[ "$3" = -- ] || { echo "fake-upload: no -- before the files" >&2; exit 3; }' \
        "echo \"\$1 \$2\" > '$tmp/upload-args'; shift 3" "for f; do echo \"\$f\" >> '$tmp/uploaded'; cp \"\$f\" '$tmp/got/'; done" > "$tmp/fake-upload"
    chmod +x "$tmp/fake-upload"
    # the templates: a synthetic set, and a built set from "evidence" with no option beyond --card,
    # over a fixture store holding the default reference (metal) and this checkout's candidate
    local diff="$tmp/framediff" id i a b q=T1-c0ffee000000-synthetic-pattern
    sh "$root/scripts/pins/build-tool.sh" "$diff" "$root/scripts/pins/framediff.c" || die "cannot build framediff"
    id=$(run_id world 1); a="$PINS_STORE/world/metal/ref-1"; b="$PINS_STORE/world/soft/$id"
    mkdir -p "$a" "$b" "$tmp/tpl/build" "$tmp/tpl/synth"
    for i in 0 1; do "$diff" --gen "$a/world-00000$i.tga" 32 24 "$i"; cp "$a/world-00000$i.tga" "$b/"; done
    "$diff" --perturb "$a/world-000001.tga" "$b/world-000001.tga" 40
    touch "$a/complete" "$b/complete" "$a/engine.log" "$b/engine.log"
    cmd_evidence soft world --card T1 >/dev/null || die "evidence selftest failed: card_only (evidence soft world --card T1)"
    mv "$PINS_EVIDENCE_DIR"/* "$tmp/tpl/build/"
    rm -rf "${PINS_STORE:?}/world/metal" "${b:?}"
    ev_py synth --out "$tmp/tpl/synth/$q" --prefix "$q" --size 96x64x4 --meta card=T1 --meta commit=c0ffee000000 \
        --meta 'command=pins.sh evidence --synthetic --card T1' >/dev/null
    q=T1-c0ffee000000-synthetic-noise1000
    ev_py synth --out "$tmp/tpl/noise/$q" --prefix "$q" --noise 1000 --meta card=T1 --meta commit=c0ffee000000 \
        --meta 'command=pins.sh evidence --synthetic --card T1 --noise 1000' >/dev/null
    export PINS_DIFF="$diff"
    local c failed=""
    for c in card_only synthetic publish_ok args place content identity manifest fail_closed stage_list gh noise evidence; do
        if ( set -e; "ev_st_$c" ); then echo "  ok   $c"; else echo "  FAIL $c"; failed="$failed $c"; fi
    done
    [ -z "$failed" ] || die "evidence selftest failed:$failed"
    echo "evidence selftest: ok"
}

# ---- make-demo (TASK70) ---------------------------------------------------

demo_dir="$root/scripts/pins/demos"
# demo_cmds: the console commands this tree registers, Cmd_AddCommand("<name>"
# or Cmd_AddLocalCommand("<name>" (map and its like, FIX455) under src/ and the game module's own, Q_stricmp(cmd, "<name>") in g_cmds.c
demo_cmds() {
    { grep -rhoE 'Cmd_Add(Local)?Command\("[^"]+"' "$root/src/" | sed 's/^[^"]*"//; s/"$//'
      grep -hoE 'Q_stricmp\(cmd, "[^"]+"\)' "$root/src/game/g_cmds.c" | sed 's/^Q_stricmp(cmd, "//; s/")$//'
    } | sort -u
}
# check_demo_script <file> <name>: every line is a comment, an alias of
# commands, or "<command> [<argument>...]" whose command exists in src/ (or
# is an alias defined above it); one "map <map>" line, exactly one
# "record <name>", and the script ends with stop, then quit. Every line
# beginning "// pins:" must be the one range line; it sets demo_lo and demo_hi
check_demo_script() {
    local file=$1 name=$2 line n=0 cmd piece known aliases=" " records=0 maps=0 last="" prev="" aname body
    local re_alias='^alias ([a-z0-9_]+) "([a-z0-9_]+(;[a-z0-9_]+)*)"$'
    local re_range='^// pins: messages ([1-9][0-9]{0,8}) ([1-9][0-9]{0,8})$' ranges=0
    local re_move='^// pins: move ([1-9][0-9]{0,8}) ([1-9][0-9]{0,8})$' moves=0
    demo_lo=""; demo_hi=""; demo_mlo=""; demo_mhi=""
    known=$(demo_cmds)
    [ -n "$known" ] || die "cannot read the console commands from $root/src"
    while IFS= read -r line || [ -n "$line" ]; do
        n=$((n+1))
        case $line in
            '') continue;;
            //*) case $line in *\;*|*\"*) die "$name.cfg line $n: a comment must not hold ; or a quote (the engine splits commands on them): $line";; esac
                case $line in '// pins: move'*)
                    [[ $line =~ $re_move ]] ||
                        die "$name.cfg line $n: a '// pins: move' line must be exactly '// pins: move <low> <high>', two positive integers without a leading zero, single spaces: $line"
                    [ "${BASH_REMATCH[1]}" -le "${BASH_REMATCH[2]}" ] ||
                        die "$name.cfg line $n: the move window must not end below its start: $line"
                    moves=$((moves+1)); demo_mlo=${BASH_REMATCH[1]}; demo_mhi=${BASH_REMATCH[2]};;
                '// pins:'*)
                    [[ $line =~ $re_range ]] ||
                        die "$name.cfg line $n: a '// pins:' line must be exactly '// pins: messages <low> <high>' or '// pins: move <low> <high>', two positive integers without a leading zero, single spaces: $line"
                    [ "${BASH_REMATCH[1]}" -ge 10 ] && [ "${BASH_REMATCH[1]}" -le "${BASH_REMATCH[2]}" ] ||
                        die "$name.cfg line $n: the message range must start at 10 or more and not end below its start: $line"
                    ranges=$((ranges+1)); demo_lo=${BASH_REMATCH[1]}; demo_hi=${BASH_REMATCH[2]};;
                esac
                continue;;
        esac
        case $line in *..*) die "$name.cfg line $n: must not contain '..': $line";; esac
        if [[ $line =~ $re_alias ]]; then
            aname=${BASH_REMATCH[1]}; body=${BASH_REMATCH[2]}
            for piece in ${body//;/ }; do
                case $aliases in *" $piece "*) continue;; esac
                printf '%s\n' "$known" | grep -qxF -e "$piece" || die "$name.cfg line $n: alias $aname runs $piece, which is not a command in src/"
            done
            aliases="$aliases$aname "
            continue
        fi
        [[ $line =~ ^[+-]?[a-z0-9_]+(\ [A-Za-z0-9_.-]+)*$ ]] || die "$name.cfg line $n: not '<command> [<argument>...]' with single spaces, or 'alias <name> \"<command>;...\"': $line"
        cmd=${line%% *}
        case $aliases in *" $cmd "*) ;; *)
            printf '%s\n' "$known" | grep -qxF -e "$cmd" || die "$name.cfg line $n: $cmd is not a command in src/";;
        esac
        case $cmd in
            record) [ "$line" = "record $name" ] || die "$name.cfg line $n: must record $name, the script's own name: $line"; records=$((records+1));;
            map) [[ $line =~ ^map\ [a-z0-9_]+$ ]] || die "$name.cfg line $n: not 'map <map>': $line"; maps=$((maps+1));;
            exec) die "$name.cfg line $n: a demo script runs no other script: $line";;
        esac
        prev=$last; last=$line
    done < "$file"
    [ "$maps" -eq 1 ] || die "$name.cfg: needs exactly one 'map <map>' line, has $maps"
    [ "$records" -eq 1 ] || die "$name.cfg: needs exactly one 'record $name' line, has $records"
    [ "$ranges" -eq 1 ] || die "$name.cfg: needs exactly one '// pins: messages <low> <high>' line, has $ranges"
    [ "$moves" -le 1 ] || die "$name.cfg: has $moves '// pins: move <low> <high>' lines, at most one"
    [ "$prev" = stop ] && [ "$last" = quit ] || die "$name.cfg: must end with 'stop', then 'quit'"
}
# demo_in_range <messages> <low> <high>: true only when all three are integers
# and low <= messages <= high; a comparison that errors is false, never a pass
demo_in_range() { [ "$1" -ge "$2" ] && [ "$1" -le "$3" ]; }
# demo_blocks <file>: the number of message blocks before the end marker
# (a length of -1), or "cut" when the file ends first
demo_blocks() {
    od -An -v -tu1 "$1" | awk '{for (i = 1; i <= NF; i++) b[n++] = $i}
        END {p = 0; c = 0
            while (p + 4 <= n) {
                l = b[p] + 256 * b[p+1] + 65536 * b[p+2] + 16777216 * b[p+3]
                if (l == 4294967295) {print c; exit}
                p += 4 + l; if (p > n) break; c++
            }
            print "cut"}'
}
# demo_move <file>: "<frames> <last> <first z> <last z>" for the frame messages
# (svc_frame, after any leading print, stufftext or configstring) whose
# player state carries the pmove origin (PS_M_ORIGIN): how many there are, the
# index of the last one among the message blocks (0 is the first), and the z
# of the first and of the last, in 1/8 units. A camera that is teleported once
# after the first frame gives two such frames, and the last is the move. The
# demo is read, never the engine's clock, so the result is a property of the
# demo whatever the pace it was made at. "cut" when the file ends first.
demo_move() {
    od -An -v -tu1 "$1" | awk '{for (i = 1; i <= NF; i++) b[nb++] = $i}
        END {p = 0; c = 0; cnt = 0; last = -1; z1 = ""; z2 = ""
            while (p + 4 <= nb) {
                l = b[p] + 256 * b[p+1] + 65536 * b[p+2] + 16777216 * b[p+3]
                if (l == 4294967295) {print cnt, last, z1, z2; exit}
                q = p + 4; e = q + l; if (e > nb) break
                while (q < e && (b[q] == 13 || b[q] == 10 || b[q] == 11)) {
                    q += (b[q] == 13) ? 3 : ((b[q] == 10) ? 2 : 1)
                    while (q < e && b[q] != 0) q++
                    q++
                }
                if (q + 16 < e && b[q] == 20) {
                    q += 10; q += 1 + b[q]
                    if (q + 3 < e && b[q] == 17) {
                        fl = b[q+1] + 256 * b[q+2]; r = q + 3
                        if (fl % 2) r += 1
                        if (int(fl / 2) % 2 && r + 5 < e) {
                            z = b[r+4] + 256 * b[r+5]; if (z >= 32768) z -= 65536
                            if (cnt == 0) z1 = z
                            z2 = z; last = c; cnt++
                        }
                    }
                }
                p = e; c++
            }
            print "cut"}'
}
# demo_move_ok <frames> <last> <low> <high>: true when there are two origin
# frames and the last, at message index <last>, falls on rendered frame
# <last> - 5 (a demo of N messages renders N - 5 frames) within <low> to
# <high>; a comparison that errors is false, never a pass
demo_move_ok() { [ "$1" -ge 2 ] && [ $(($2 - 5)) -ge "$3" ] && [ $(($2 - 5)) -le "$4" ]; }
# check_demo_place <physical dir> <file>: make-demo writes <file> into <dir>
# (the write directory beside the binary, or its demos/, which a link may
# send elsewhere); that is never inside PINS_BASEDIR, and inside this
# repository only where git ignores it (release/, for the default binary)
check_demo_place() {
    local w=$1 b r
    if [ -n "${PINS_BASEDIR:-}" ]; then
        phys_path "$PINS_BASEDIR"; b=$phys_result
        case "$w/" in "$b/"*) die "make-demo would write $w/$2 inside PINS_BASEDIR; use an engine binary outside the game data";; esac
    fi
    r=$(phys_dir "$root")
    case "$w/" in "$r/"*)
        git -C "$root" check-ignore -q "${w#"$r"/}/$2" 2>/dev/null ||
            die "make-demo would write $w/$2 inside this repository, where git does not ignore it";;
    esac
}
# make-demo's renderer: the one that it runs, and whose library must be up to date
demo_renderer=metal
# Fills engine_args for the make-demo run of <script copy name>: a local,
# windowed, silent single-player game that execs the script; pin capture is off
build_demo_args() {
    local hd; hd=$(hidpi) || exit 1
    engine_args=(-datadir "${PINS_BASEDIR:-}" -portable +set vid_renderer "$demo_renderer" +set vid_fullscreen 0 +set r_mode -1
        +set r_customwidth "${PINS_WIDTH:-640}" +set r_customheight "${PINS_HEIGHT:-480}" +set s_initsound 0
        +set vid_highdpiaware "$hd"
        +set vid_pauseonfocuslost 0 +set deathmatch 0 +set coop 0 +exec "$1")
}

cmd_make_demo() {
    local name=$1 replace=0; shift
    local bin="${PINS_BIN:-$root/release/quake2}" limit="${PINS_TIMEOUT:-600}"
    check_name demo "$name"
    while [ $# -gt 0 ]; do case $1 in
        --replace) replace=1; shift;;
        *) die "unknown option $1";; esac; done
    case $limit in ''|*[!0-9]*) die "PINS_TIMEOUT must be a number of seconds, got '$limit'";; esac
    check_count PINS_WIDTH "${PINS_WIDTH:-640}"; check_count PINS_HEIGHT "${PINS_HEIGHT:-480}"; check_hidpi
    local script="$demo_dir/$name.cfg"
    [ -f "$script" ] || die "no demo script $name (see $demo_dir)"
    check_demo_script "$script" "$name"
    local map lo=$demo_lo hi=$demo_hi mlo=${demo_mlo:-} mhi=${demo_mhi:-} mv="" mvf=""; map=$(sed -n 's/^map \([a-z0-9_]*\)$/\1/p' "$script")
    [[ $lo =~ ^[1-9][0-9]{0,8}$ ]] && [[ $hi =~ ^[1-9][0-9]{0,8}$ ]] && [ "$lo" -le "$hi" ] ||
        die "$name.cfg: the message range must be two positive integers, low first, got '$lo' and '$hi'"
    [ -z "${PINS_BIN:-}" ] || [ -f "$PINS_BIN" ] || die "no engine binary at $PINS_BIN (build the client, or set PINS_BIN)"
    if [ -n "${PINS_BASEDIR:-}" ]; then check_arg PINS_BASEDIR "$PINS_BASEDIR" path; fi
    # with -portable the engine writes into <binary dir>/baseq2
    phys_path "$(dirname "$bin")/baseq2"; local wdir=$phys_result
    [ -z "$phys_dangling" ] || die "the write directory $(dirname "$bin")/baseq2 holds a dangling symbolic link ($phys_dangling)"
    check_demo_place "$wdir" "pins_make_$name.log"
    # demos/ may be a link: check where it leads, and write there
    phys_path "$wdir/demos"; local ddir=$phys_result
    [ -z "$phys_dangling" ] || die "the demo directory $wdir/demos holds a dangling symbolic link ($phys_dangling)"
    check_demo_place "$ddir" "$name.dm2"
    local demo="$ddir/$name.dm2" copy="pins_make_$name.cfg" log="$wdir/pins_make_$name.log" f
    build_demo_args "$copy"
    if [ -n "${PINS_DRYRUN:-}" ]; then echo "$bin ${engine_args[*]}"; return 0; fi
    [ -x "$bin" ] || die "no engine binary at $bin (build the client, or set PINS_BIN)"
    [ -n "${PINS_BASEDIR:-}" ] && [ -d "$PINS_BASEDIR/baseq2" ] || die "PINS_BASEDIR must hold baseq2/ (owner game data, never committed)"
    if [ -z "${PINS_BIN:-}" ]; then
        local stale; stale=$(stale_engine "$bin" "$demo_renderer")
        [ -z "$stale" ] || die "the build is out of date ($stale); rebuild before making a demo"
    fi
    if [ -f "$demo" ] && [ "$replace" -ne 1 ]; then
        die "a demo already exists at $demo; give --replace to make it again (pins recorded from the old one then have another id)"
    fi
    for f in "$demo" "$demo.failed" "$wdir/$copy" "$log"; do
        [ ! -L "$f" ] || die "$f is a symbolic link; make-demo writes only plain files there"
    done
    mkdir -p "$wdir"; rm -f "$demo"; cp "$script" "$wdir/$copy"
    # a map that is not in the game data: the engine stays up, so it is stopped at once (pins_map_missing)
    local status=0 timedout=0 missing=0
    pins_demo_log=$log
    pins_bounded "$limit" "$log" pins_map_missing "$bin"
    case $pb_how in
    exit) status=$pb_status ;;
    until) missing=1 ;;
    *) timedout=1 ;;
    esac
    rm -f "$wdir/$copy"
    if grep -q "^Can't find maps/" "$log" 2>/dev/null; then missing=1; fi
    local reason="" blocks=""
    [ ! -f "$demo" ] || blocks=$(demo_blocks "$demo")
    if [ "$missing" -ne 0 ]; then reason="the map $map is missing from PINS_BASEDIR ($(grep -m1 "^Can't find maps/" "$log"))"
    elif [ "$timedout" -ne 0 ]; then reason="engine timed out after ${limit}s (PINS_TIMEOUT)"
    elif [ "$status" -ne 0 ]; then reason="engine exited with status $status"
    elif [ ! -f "$demo" ]; then reason="the engine wrote no demo at $demo"
    elif [ "$blocks" = cut ]; then reason="the demo $demo ends before its end marker"
    elif [ "$blocks" -lt 10 ]; then reason="the demo $demo holds only $blocks messages"
    elif ! demo_in_range "$blocks" "$lo" "$hi"; then
        reason="the demo holds $blocks messages, outside $lo to $hi ($name.cfg): its waits lasted longer than the script means, so a record of it would not capture the frames documented; make it again on a quieter host"
    elif [ -n "$mlo" ]; then
        # the move of the camera must fall on rendered frames mlo to mhi, so the captures split around it
        mv=$(demo_move "$demo"); mvf=$(echo "$mv" | awk '{print $2 - 5}')
        # shellcheck disable=SC2086
        set -- $mv
        if [ "$mv" = cut ] || ! demo_move_ok "${1:-}" "${2:-}" "$mlo" "$mhi" 2>/dev/null; then
            reason="the move of the camera is not on rendered frames $mlo to $mhi ($name.cfg): ${1:-0} frames with an origin (two wanted), the last on message ${2:--1}, so rendered frame $mvf; the captures at PINS_EVERY 30 would not split around it; make it again"
        fi
    fi
    if [ -n "$reason" ]; then
        if [ -f "$demo" ]; then mv -f "$demo" "$demo.failed"; fi
        die "$reason (see $log)"
    fi
    [ -z "$mlo" ] || mvf=", the move on rendered frame $mvf, $mlo to $mhi wanted"
    echo "made $demo ($blocks messages, $lo to $hi wanted$mvf); record it with PINS_DEMO=$name.dm2"
}

# ---- selftest -------------------------------------------------------------

# fake_engine <path> <renderer to report or "-"> <final command>: copies a.tga
# as one frame with its manifest line into the pins_dir it is given (reporting the
# vid_renderer it was given, or the renderer named), prints the
# timedemo's rendered-frame line (FAKE_FRAMES frames, default 689, none for
# no line), then runs the command
fake_engine() {
    printf '%s\n' '#!/bin/bash' \
        'while [ $# -gt 0 ]; do case $1 in pins_dir) d=$2;; vid_renderer) r=$2;; pins_scenario) s=$2;; pins_record) rec=$2;; esac; shift; done' \
        "[ \"$2\" = - ] || r=$2" \
        "cp '$tmp/a.tga' \"\$d/\$s-000000.tga\"" 'echo "$s-000000.tga $r 64x48" >> "$d/manifest.txt"' \
        '[ -z "${rec-}" ] || [ -n "${FAKE_NOTRACE-}" ] || cp "$FAKE_TRACE" "$d/$rec"' \
        '[ "${FAKE_FRAMES-689}" = none ] || printf "%s frames, 0.3 seconds: 2296.7 fps\\n\\n" "${FAKE_FRAMES-689}"' \
        "$3" > "$1"
    chmod +x "$1"
}

# st_fail <message>: a selftest case failed
st_fail() { echo "  FAIL: $*" >&2; return 1; }
# fixture <renderer> <dir id> <tga>...: a complete pin directory with the given frames as world-00000N.tga
fixture() {
    local d="$PINS_STORE/world/$1/$2" i=0; shift 2
    rm -rf "$d"; mkdir -p "$d"
    for f in "$@"; do cp "$f" "$d/world-00000$i.tga"; i=$((i+1)); done
    touch "$d/complete" "$d/engine.log"
}

st_framediff() {
    "$diff" "$tmp/a.tga" "$tmp/a.tga" | grep -q '^score=0.000000' || st_fail "identical frames must score 0" || return 1
    "$diff" "$tmp/a.tga" "$tmp/b.tga" --threshold 0.02 >/dev/null || st_fail "a 3/255 shift must pass at 0.02" || return 1
    if "$diff" "$tmp/a.tga" "$tmp/c.tga" --threshold 0.02 >/dev/null; then st_fail "a 60/255 shift must fail at 0.02"; return 1; fi
    if "$diff" "$tmp/a.tga" "$tmp/d.tga" >/dev/null 2>&1; then st_fail "size mismatch must fail"; return 1; fi
}
st_framediff_block() { # C-I3: a 77x77 block of 255 in 640x480 keeps the mean low but must fail
    if "$diff" "$tmp/big.tga" "$tmp/bigblock.tga" >/dev/null; then st_fail "a 77x77 defect in 640x480 must fail at the default thresholds"; return 1; fi
    "$diff" "$tmp/big.tga" "$tmp/bigblock.tga" --bad-threshold 0.05 >/dev/null || st_fail "the 77x77 defect must pass with --bad-threshold 0.05 (the mean is under 0.02)" || return 1
}
st_framediff_mask() { # RT2 (TASK54): --mask limits the comparison to the pixels the mask marks
    "$diff" --block "$tmp/a.tga" "$tmp/mdefect.tga" 8 8 16 16 255
    "$diff" --block "$tmp/a.tga" "$tmp/mall.tga" 0 0 64 48 255
    "$diff" --block "$tmp/mall.tga" "$tmp/mout.tga" 8 8 16 16 0
    "$diff" --block "$tmp/a.tga" "$tmp/mnone.tga" 0 0 64 48 0
    "$diff" --block "$tmp/mnone.tga" "$tmp/min.tga" 8 8 16 16 255
    if "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" >/dev/null; then st_fail "a 16x16 defect in 64x48 must fail unmasked"; return 1; fi
    "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/mout.tga" | grep -q '^score=0.000000 .*bad=0.000000 .*masked=2816$' ||
        st_fail "the defect must not count where the mask leaves it out (2816 pixels marked)" || return 1
    if "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/min.tga" >/dev/null; then st_fail "the defect must fail where the mask marks it"; return 1; fi
    "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/min.tga" | grep -q 'bad=1.000000 .*masked=256$' ||
        st_fail "every marked pixel of the defect is bad" || return 1
    # the score is the mean over the marked pixels, not over the frame: 0.73 over the 256, 0.06 over all 3072
    if "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/min.tga" --threshold 0.5 --bad-threshold 1 >/dev/null; then
        st_fail "the masked score is the mean over the marked pixels"; return 1; fi
    "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/mall.tga" | grep -q 'masked=3072$' || st_fail "a full mask marks every pixel" || return 1
    "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/mnone.tga" | grep -q '^score=0.000000 .*masked=0$' ||
        st_fail "an empty mask compares nothing and passes" || return 1
    local rc=0; "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask "$tmp/d.tga" >/dev/null 2>&1 || rc=$?
    [ "$rc" = 3 ] || st_fail "a mask of another size must be a size mismatch (3), not $rc" || return 1
    rc=0; "$diff" "$tmp/a.tga" "$tmp/mdefect.tga" --mask >/dev/null 2>&1 || rc=$?
    [ "$rc" = 1 ] || st_fail "--mask without a file must be a usage error (1), not $rc" || return 1
}
# fp_frames: makes uniform frames of 64x48 (u100 = every channel 100, so every change is exact):
# u100.tga; fpdark.tga with a 16x16 block of 40 at 8,8 (256 px, 60 levels darker);
# fpmix.tga that block plus an 8x8 block of 160 at 40,24 (64 px, 60 levels brighter);
# fpsmall.tga with a 4x4 block of 105 at 0,0 (16 px, 5 levels brighter);
# fpmask.tga marking only the dark block
fp_frames() {
    "$diff" --block "$tmp/a.tga" "$tmp/u100.tga" 0 0 64 48 100
    "$diff" --block "$tmp/u100.tga" "$tmp/fpdark.tga" 8 8 16 16 40
    "$diff" --block "$tmp/fpdark.tga" "$tmp/fpmix.tga" 40 24 8 8 160
    "$diff" --block "$tmp/u100.tga" "$tmp/fpsmall.tga" 0 0 4 4 105
    "$diff" --block "$tmp/a.tga" "$tmp/fpz.tga" 0 0 64 48 0
    "$diff" --block "$tmp/fpz.tga" "$tmp/fpmask.tga" 8 8 16 16 255
}
# fp_has <line> <fragment>: the footprint line holds the fragment
fp_has() { case " $1 " in *" $2 "*) return 0;; esac; st_fail "expected '$2' in: $1"; }
st_footprint() { # TASK133: the footprint numbers, exact on uniform frames
    local l rc=0
    fp_frames
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/u100.tga") || st_fail "identical frames: exit 0" || return 1
    fp_has "$l" changed=0.000000 && fp_has "$l" max=0.00 && fp_has "$l" mean=0.0000 && fp_has "$l" band=none || return 1
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga") || st_fail "a footprint with no band exits 0 however much changed" || return 1
    # 256 px darker and 64 px brighter by 60 levels in 3072: 0.083333, 0.020833, 0.104167; mean 60 * 320 / 3072
    fp_has "$l" changed=0.104167 && fp_has "$l" darker=0.083333 && fp_has "$l" brighter=0.020833 || return 1
    fp_has "$l" max=60.00 && fp_has "$l" maxdark=60.00 && fp_has "$l" maxbright=60.00 && fp_has "$l" mean=6.2500 || return 1
    fp_has "$l" w=64 && fp_has "$l" h=48 && fp_has "$l" delta=8 || return 1
    # B darker than A is "darker": swapping the frames swaps the directions
    l=$("$diff" --footprint "$tmp/fpmix.tga" "$tmp/u100.tga")
    fp_has "$l" darker=0.020833 && fp_has "$l" brighter=0.083333 || return 1
    # a change of 5 levels is under the default delta of 8, and over a delta of 4
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpsmall.tga")
    fp_has "$l" changed=0.000000 && fp_has "$l" max=5.00 || return 1
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpsmall.tga" --delta 4)
    fp_has "$l" changed=0.005208 && fp_has "$l" brighter=0.005208 && fp_has "$l" delta=4 || return 1
    # exactly 8 levels is not "more than" the default delta of 8, and is over a delta of 7
    "$diff" --block "$tmp/u100.tga" "$tmp/fpeight.tga" 0 0 4 4 108
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpeight.tga"); fp_has "$l" changed=0.000000 || return 1
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpeight.tga" --delta 7); fp_has "$l" changed=0.005208 || return 1
    # --mask counts only the marked pixels: all 256 of the dark block are darker
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" --mask "$tmp/fpmask.tga")
    fp_has "$l" darker=1.000000 && fp_has "$l" brighter=0.000000 && fp_has "$l" masked=256 && fp_has "$l" mean=60.0000 || return 1
    l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" --mask "$tmp/fpz.tga")
    fp_has "$l" changed=0.000000 && fp_has "$l" masked=0 || return 1
    "$diff" --footprint "$tmp/u100.tga" "$tmp/d.tga" >/dev/null 2>&1 || rc=$?
    [ "$rc" = 3 ] || st_fail "a size mismatch must exit 3, not $rc" || return 1
    rc=0; "$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" --mask "$tmp/d.tga" >/dev/null 2>&1 || rc=$?
    [ "$rc" = 3 ] || st_fail "a mask of another size must exit 3, not $rc" || return 1
    rc=0; "$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" --delta x >/dev/null 2>&1 || rc=$?
    [ "$rc" = 1 ] || st_fail "a bad --delta must exit 1, not $rc" || return 1
    # the compare mode is untouched
    "$diff" "$tmp/u100.tga" "$tmp/fpdark.tga" | grep -q '^score=0.019608 max=60 bad=0.083333 w=64 h=48 threshold=0.020000 bad_threshold=0.005000$' ||
        st_fail "the compare line must be unchanged" || return 1
}
st_footprint_band() { # TASK133: a band is inclusive, names the metrics outside it, and exits 2
    local l rc
    fp_frames
    band_rc() { rc=0; l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" "$@") || rc=$?; }
    band_rc --band darker=0..0.1; [ "$rc" = 0 ] && fp_has "$l" band=ok || st_fail "darker 0.083 is inside 0..0.1 ($rc)" || return 1
    band_rc --band darker=0..0.05; [ "$rc" = 2 ] && fp_has "$l" band=OUT:darker || st_fail "darker 0.083 is outside 0..0.05 ($rc)" || return 1
    band_rc --band brighter=0.05..1; [ "$rc" = 2 ] && fp_has "$l" band=OUT:brighter || st_fail "brighter 0.021 is under the lower bound 0.05 ($rc)" || return 1
    band_rc --band max=0..60; [ "$rc" = 0 ] || st_fail "max 60 is inside 0..60: the bounds are inclusive ($rc)" || return 1
    band_rc --band max=0..59.99; [ "$rc" = 2 ] && fp_has "$l" band=OUT:max || st_fail "max 60 is outside 0..59.99 ($rc)" || return 1
    band_rc --band mean=0..6.25; [ "$rc" = 0 ] || st_fail "mean 6.25 is inside 0..6.25 ($rc)" || return 1
    band_rc --band changed=0..0.1; [ "$rc" = 2 ] && fp_has "$l" band=OUT:changed || st_fail "changed 0.104 is outside 0..0.1 ($rc)" || return 1
    band_rc --band darker=0..0.1 --band brighter=0..0.01 --band max=0..50; [ "$rc" = 2 ] && fp_has "$l" band=OUT:brighter,max ||
        st_fail "every metric outside a repeated band is named, the ones inside are not ($rc: $l)" || return 1
    # 8x6 = 48 px of 3072 is exactly 1/64: the bound is inclusive at the number itself
    "$diff" --block "$tmp/u100.tga" "$tmp/fpedge.tga" 0 0 8 6 40
    rc=0; l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpedge.tga" --band darker=0..0.015625) || rc=$?
    [ "$rc" = 0 ] || st_fail "darker 0.015625 is inside 0..0.015625 ($rc)" || return 1
    rc=0; l=$("$diff" --footprint "$tmp/u100.tga" "$tmp/fpedge.tga" --band darker=0..0.015624) || rc=$?
    [ "$rc" = 2 ] || st_fail "darker 0.015625 is outside 0..0.015624 ($rc)" || return 1
    local bad
    for bad in darker bogus=0..1 darker=0.5..0.1 darker=0..x darker=-1..1 =0..1 darker=0.1; do
        rc=0; "$diff" --footprint "$tmp/u100.tga" "$tmp/fpmix.tga" --band "$bad" >/dev/null 2>&1 || rc=$?
        [ "$rc" = 1 ] || st_fail "--band $bad must be a usage error (1), not $rc" || return 1
    done
}
# fp_records: $tmp/foff and $tmp/fon, each three frames x-00000N.tga: 0 unchanged, 1 a 48 px
# block darker (1/64 of the frame), 2 a 256 px block darker (0.083333)
fp_records() {
    local d
    fp_frames
    rm -rf "$tmp/foff" "$tmp/fon"; mkdir -p "$tmp/foff" "$tmp/fon"
    for d in 0 1 2; do cp "$tmp/u100.tga" "$tmp/foff/x-00000$d.tga"; done
    cp "$tmp/u100.tga" "$tmp/fon/x-000000.tga"
    "$diff" --block "$tmp/u100.tga" "$tmp/fon/x-000001.tga" 0 0 8 6 40
    cp "$tmp/fpdark.tga" "$tmp/fon/x-000002.tga"
    rm -rf "$tmp/scen"; mkdir -p "$tmp/scen"
    printf '%s\n' '// a scenario with a band' '// footprint darker 0..0.05' 'set timedemo 1' > "$tmp/scen/x.cfg"
    printf '%s\n' 'set timedemo 1' > "$tmp/scen/nobandx.cfg"
}
st_footprint_cmd() { # TASK133: pins.sh footprint prints per frame, names the frames outside the band, exits non-zero
    local out rc
    fp_records
    scen_dir=$tmp/scen
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" 2>&1) || rc=$?
    [ "$rc" != 0 ] || st_fail "a frame outside the cfg band must fail the command" || return 1
    case $out in *"band: darker=0..0.05 (from x.cfg)"*) ;; *) st_fail "the band of the cfg header must be named: $out"; return 1;; esac
    case $out in *"OUT OF BAND: x-000002.tga"$'\n'*|*"OUT OF BAND: x-000002.tga") ;; *) st_fail "exactly x-000002.tga is outside the band: $out"; return 1;; esac
    printf '%s\n' "$out" | grep -q '^x-000001.tga  *0.015625  *0.015625  *0.000000  *60.00 *.* ok$' || st_fail "x-000001.tga is a row of ok: $out" || return 1
    printf '%s\n' "$out" | grep -q '^x-000002.tga  *0.083333 .*OUT:darker$' || st_fail "x-000002.tga is a row of OUT:darker: $out" || return 1
    printf '%s\n' "$out" | grep -q '^x-000001.tga  *0.015625  *0.015625  *0.000000  *60.00  *60.00 ' || st_fail "x-000001.tga has the chmax column: $out" || return 1
    printf '%s\n' "$out" | grep -q '^frame .* max  *chmax  *mean ' || st_fail "the table has a chmax column: $out" || return 1
    printf '%s\n' "$out" | grep -q 'worst_max=60.00 worst_chmax=60.00 ' || st_fail "the summary has worst_chmax: $out" || return 1
    printf '%s\n' "$out" | grep -q 'frames=3 out_of_band=1 unmatched=0 worst_changed=0.083333 worst_darker=0.083333 worst_max=60.00 ' || st_fail "the summary counts: $out" || return 1
    # --band replaces the header: a wide one passes
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --band 'darker 0..0.1' 2>&1) || rc=$?
    [ "$rc" = 0 ] || st_fail "--band 'darker 0..0.1' must pass (rc $rc): $out" || return 1
    case $out in *"all frames inside the band"*) ;; *) st_fail "a pass says so"; return 1;; esac
    # a scenario without a band reports and never fails
    rc=0; out=$(cmd_footprint nobandx --off "$tmp/foff" --on "$tmp/fon" 2>&1) || rc=$?
    [ "$rc" = 0 ] || st_fail "no band must never fail (rc $rc)" || return 1
    case $out in *"no band declared"*) ;; *) st_fail "no band must be said: $out"; return 1;; esac
    # a mask directory limits the count: the mask marks nothing of frame 2
    mkdir -p "$tmp/fmask"; cp "$tmp/fpz.tga" "$tmp/fmask/x-000000.tga"; cp "$tmp/fpz.tga" "$tmp/fmask/x-000001.tga"; cp "$tmp/fpz.tga" "$tmp/fmask/x-000002.tga"
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --mask-dir "$tmp/fmask" 2>&1) || rc=$?
    [ "$rc" = 0 ] || st_fail "an empty mask counts nothing, so every frame is inside the band (rc $rc)" || return 1
    # a frame the on record lacks, or only it has, fails
    rm -rf "$tmp/fon2"; cp -R "$tmp/fon" "$tmp/fon2"; rm "$tmp/fon2/x-000001.tga"
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon2" --band 'darker 0..1' 2>&1) || rc=$?
    [ "$rc" != 0 ] || st_fail "a frame missing from the on record must fail" || return 1
    case $out in *"MISSING"*) ;; *) st_fail "the missing frame is named: $out"; return 1;; esac
    # an id names a record in the store
    mkdir -p "$PINS_STORE/x/metal"; cp -R "$tmp/foff" "$PINS_STORE/x/metal/offid"; cp -R "$tmp/fon" "$PINS_STORE/x/metal/onid"
    rc=0; out=$(cmd_footprint x --off offid --on onid 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"OUT OF BAND: x-000002.tga"*) ;; *) false;; esac || st_fail "ids resolve under <store>/<scenario>/<renderer>: $out" || return 1
    # a header line that starts '// footprint' and does not parse is an error, not skipped
    printf '%s\n' '// footprint darker 0-0.05' 'set timedemo 1' > "$tmp/scen/badx.cfg"
    rc=0; out=$( (cmd_footprint badx --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"a band is"*) ;; *) false;; esac || st_fail "a malformed band line must be refused: $out" || return 1
    printf '%s\n' '// footprint volume 0..1' 'set timedemo 1' > "$tmp/scen/badx.cfg"
    rc=0; out=$( (cmd_footprint badx --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"metric is one of"*) ;; *) false;; esac || st_fail "an unknown metric must be refused: $out" || return 1
    # the table goes only outside the repository
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$root/fp-out-test") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$root/fp-out-test" ] && case $out in *"inside a git work tree"*|*"inside this repository"*) ;; *) false;; esac || st_fail "--out inside the repository must be refused: $out" || return 1
    rc=0; cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/fpout" >/dev/null 2>&1 || rc=$?
    [ -s "$tmp/fpout/footprint-x.txt" ] || st_fail "--out writes footprint-x.txt" || return 1
}
st_where() { # TASK133: highlight and zoom images of the frames that changed most, outside the repository
    local out rc px
    fp_records
    scen_dir=$tmp/scen
    # the pixels: darker red, brighter green, unchanged grey of the off frame (B G R order in a TGA)
    "$diff" --highlight "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/hl.tga"
    [ "$(wc -c < "$tmp/hl.tga" | tr -d ' ')" = 9234 ] || st_fail "a 64x48 highlight is 18 + 64*48*3 bytes" || return 1
    px() { od -An -tu1 -j $((18 + ($2 * 64 + $1) * 3)) -N3 "$tmp/hl.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//'; }
    [ "$(px 10 10)" = "0 0 255" ] || st_fail "a darker pixel is red (got $(px 10 10))" || return 1
    [ "$(px 42 26)" = "0 255 0" ] || st_fail "a brighter pixel is green (got $(px 42 26))" || return 1
    [ "$(px 0 40)" = "100 100 100" ] || st_fail "an unchanged pixel is the off frame in grey (got $(px 0 40))" || return 1
    # a small change is a faint tint: 5 levels at gain 8 is 5*8/255 = 16 % green
    "$diff" --highlight "$tmp/u100.tga" "$tmp/fpsmall.tga" "$tmp/hl2.tga"
    [ "$(od -An -tu1 -j 18 -N3 "$tmp/hl2.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')" = "84 124 84" ] || st_fail "5 levels brighter at gain 8 tints 16 % green (got $(od -An -tu1 -j 18 -N3 "$tmp/hl2.tga"))" || return 1
    "$diff" --highlight "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/hl3.tga" --mask "$tmp/fpz.tga"
    [ "$(od -An -tu1 -j $((18 + (10 * 64 + 10) * 3)) -N3 "$tmp/hl3.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')" = "100 100 100" ] || st_fail "a pixel the mask leaves out is not highlighted" || return 1
    # the origin flag of the frame is kept: a top-left TGA (descriptor 0x20) stays one
    printf '\000\000\002\000\000\000\000\000\000\000\000\000\002\000\002\000\030\040%s' 'abcdefghijkl' > "$tmp/top.tga"
    "$diff" --highlight "$tmp/top.tga" "$tmp/top.tga" "$tmp/top-hl.tga"
    [ "$(od -An -tu1 -j 17 -N1 "$tmp/top-hl.tga" | tr -d ' ')" = 32 ] || st_fail "--highlight must keep the descriptor byte of the frame (top-left origin)" || return 1
    "$diff" --zoom "$tmp/top.tga" "$tmp/top.tga" "$tmp/top-zm.tga" --window 1x1 --scale 1 >/dev/null
    [ "$(od -An -tu1 -j 17 -N1 "$tmp/top-zm.tga" | tr -d ' ')" = 32 ] || st_fail "--zoom must keep the descriptor byte of the frame" || return 1
    # the zoom: the busiest 16x12 window (a quarter of the frame each way), off then on, each 3x
    [ "$("$diff" --zoom "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/zm.tga")" = "window=8,8,16,12" ] || st_fail "the zoom window is the block's: 8,8,16,12" || return 1
    [ "$(wc -c < "$tmp/zm.tga" | tr -d ' ')" = 10386 ] || st_fail "a 2 x 16 x 3 by 12 x 3 zoom is 18 + 96*36*3 bytes" || return 1
    [ "$(od -An -tu1 -j $((18 + (5 * 96 + 3) * 3)) -N3 "$tmp/zm.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')" = "100 100 100" ] || st_fail "the zoom's left half is the off frame" || return 1
    [ "$(od -An -tu1 -j $((18 + (5 * 96 + 51) * 3)) -N3 "$tmp/zm.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')" = "40 40 40" ] || st_fail "the zoom's right half is the on frame" || return 1
    [ "$("$diff" --zoom "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/zm2.tga" --window 8x8 --scale 2 --mask "$tmp/fpz.tga")" = "window=0,0,8,8" ] || st_fail "with nothing marked the window is the first" || return 1
    # the command: the --top frames that changed most, by name
    out=$(cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/wout" --top 2) || st_fail "where must pass" || return 1
    [ -s "$tmp/wout/x-000002-highlight.tga" ] && [ -s "$tmp/wout/x-000002-zoom.tga" ] && [ -s "$tmp/wout/x-000001-highlight.tga" ] && [ -s "$tmp/wout/x-000001-zoom.tga" ] ||
        st_fail "the two frames that changed most get a highlight and a zoom: $out" || return 1
    [ ! -e "$tmp/wout/x-000000-highlight.tga" ] || st_fail "--top 2 leaves the unchanged frame out" || return 1
    [ "$(ls "$tmp/wout" | wc -l | tr -d ' ')" = 4 ] || st_fail "exactly four files" || return 1
    rc=0; out=$( (cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$root/where-out-test") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$root/where-out-test" ] && case $out in *"inside a git work tree"*|*"inside this repository"*) ;; *) false;; esac || st_fail "--out inside the repository must be refused: $out" || return 1
    rc=0; (cmd_where x --off "$tmp/foff" --on "$tmp/fon") >/dev/null 2>&1 || rc=$?
    [ "$rc" != 0 ] || st_fail "where without --out must be refused" || return 1
}
st_footprint_guards() { # TASK133 rework: every refusal of footprint, where and framediff is reached by a test
    local out rc l g
    fp_records
    scen_dir=$tmp/scen
    # --- framediff: a colour-only shift, red down and blue up, leaves changed and mean at 0 and shows in chmax
    printf '\000\000\002\000\000\000\000\000\000\000\000\000\001\000\001\000\030\000\144\144\144' > "$tmp/c1a.tga"
    printf '\000\000\002\000\000\000\000\000\000\000\000\000\001\000\001\000\030\000\202\144\106' > "$tmp/c1b.tga"
    l=$("$diff" --footprint "$tmp/c1a.tga" "$tmp/c1b.tga" --band changed=0..0) || st_fail "a colour-only shift has no mean change ($l)" || return 1
    fp_has "$l" changed=0.000000 && fp_has "$l" mean=0.0000 && fp_has "$l" chmax=30.00 || return 1
    # --- framediff: a frame with no pixels is refused (3), never read past
    printf '\000\000\002\000\000\000\000\000\000\000\000\000\000\000\005\000\030\000' > "$tmp/w0.tga"
    printf '\000\000\002\000\000\000\000\000\000\000\000\000\005\000\000\000\030\000' > "$tmp/h0.tga"
    for g in w0 h0; do
        rc=0; "$diff" --footprint "$tmp/$g.tga" "$tmp/$g.tga" >/dev/null 2>&1 || rc=$?
        [ "$rc" = 3 ] || st_fail "--footprint on a $g frame must exit 3, not $rc" || return 1
        rc=0; "$diff" --zoom "$tmp/$g.tga" "$tmp/$g.tga" "$tmp/$g-zm.tga" >/dev/null 2>&1 || rc=$?
        [ "$rc" = 3 ] && [ ! -e "$tmp/$g-zm.tga" ] || st_fail "--zoom on a $g frame must exit 3 and write nothing, not $rc" || return 1
        rc=0; "$diff" "$tmp/$g.tga" "$tmp/$g.tga" >/dev/null 2>&1 || rc=$?
        [ "$rc" = 3 ] || st_fail "a compare of $g frames must exit 3, not $rc" || return 1
    done
    # --- framediff: an output over 65535 pixels either way does not fit a TGA
    "$diff" --gen "$tmp/wide.tga" 2048 4 1; "$diff" --gen "$tmp/tall.tga" 4 4370 1
    out=$("$diff" --zoom "$tmp/wide.tga" "$tmp/wide.tga" "$tmp/wide-zm.tga" --window 2048x1 --scale 16 2>&1) && rc=0 || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/wide-zm.tga" ] && case $out in *"the zoom image would be 65536x16"*) ;; *) false;; esac || st_fail "a zoom 65536 wide must be refused before it is drawn (rc $rc: $out)" || return 1
    out=$("$diff" --zoom "$tmp/tall.tga" "$tmp/tall.tga" "$tmp/tall-zm.tga" --window 1x4370 --scale 15 2>&1) && rc=0 || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/tall-zm.tga" ] && case $out in *"the zoom image would be 30x65550"*) ;; *) false;; esac || st_fail "a zoom 65550 high must be refused before it is drawn (rc $rc: $out)" || return 1
    for g in "65536 1" "1 65536" "0 4"; do
        rc=0; "$diff" --gen "$tmp/toobig.tga" $g 0 >/dev/null 2>&1 || rc=$?
        [ "$rc" != 0 ] && [ ! -e "$tmp/toobig.tga" ] || st_fail "an image of $g pixels does not fit a TGA and is not written (rc $rc)" || return 1
    done
    rc=0; "$diff" --zoom "$tmp/tall.tga" "$tmp/tall.tga" "$tmp/tall-zm.tga" --window 1x4369 --scale 15 >/dev/null 2>&1 || rc=$?
    [ "$rc" = 0 ] && [ "$(od -An -tu1 -j 14 -N2 "$tmp/tall-zm.tga" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')" = "255 255" ] || st_fail "a zoom exactly 65535 high is written (rc $rc)" || return 1
    rm -f "$tmp/tall-zm.tga"
    rc=0; "$diff" --zoom "$tmp/wide.tga" "$tmp/wide.tga" "$tmp/wide-zm.tga" --window 2047x1 --scale 16 >/dev/null 2>&1 || rc=$?
    [ "$rc" = 0 ] || st_fail "a zoom 65504 wide is written (rc $rc)" || return 1
    rm -f "$tmp/wide-zm.tga"
    # --- framediff: an image is never written through a link or over a non-regular file
    mkdir -p "$tmp/lk"; printf 'KEEP' > "$tmp/lk/target"; ln -s "$tmp/lk/target" "$tmp/lk/link"; ln -s "$tmp/lk/nowhere" "$tmp/lk/dangling"; mkdir -p "$tmp/lk/dir"
    for g in link dangling dir; do
        rc=0; "$diff" --highlight "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/lk/$g" >/dev/null 2>&1 || rc=$?
        [ "$rc" != 0 ] || st_fail "--highlight must refuse $g (rc $rc)" || return 1
        rc=0; "$diff" --zoom "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/lk/$g" >/dev/null 2>&1 || rc=$?
        [ "$rc" != 0 ] || st_fail "--zoom must refuse $g (rc $rc)" || return 1
    done
    rc=0; "$diff" --highlight "$tmp/u100.tga" "$tmp/fpmix.tga" /dev/null >/dev/null 2>&1 || rc=$?
    [ "$rc" != 0 ] || st_fail "--highlight must refuse a device in place of a file" || return 1
    rc=0; "$diff" --gen "$tmp/lk/link" 4 4 1 >/dev/null 2>&1 || rc=$?
    [ "$rc" != 0 ] && [ "$(cat "$tmp/lk/target")" = KEEP ] && [ ! -e "$tmp/lk/nowhere" ] || st_fail "framediff wrote through a link (rc $rc)" || return 1
    printf 'OLD' > "$tmp/lk/plain"; "$diff" --highlight "$tmp/u100.tga" "$tmp/fpmix.tga" "$tmp/lk/plain" || st_fail "a regular file is replaced" || return 1
    [ "$(wc -c < "$tmp/lk/plain" | tr -d ' ')" = 9234 ] || st_fail "a regular file is replaced whole" || return 1
    # --- pins.sh: the table and the images are never written through a link either
    rm -rf "$tmp/lo"; mkdir -p "$tmp/lo"; printf 'KEEP' > "$tmp/lo/victim"; ln -s "$tmp/lo/victim" "$tmp/lo/footprint-x.txt"
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/lo") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ "$(cat "$tmp/lo/victim")" = KEEP ] && case $out in *"nothing is written through it"*) ;; *) false;; esac || st_fail "footprint must refuse a linked table and leave its target ($rc: $out)" || return 1
    rm -f "$tmp/lo/footprint-x.txt"; ln -s "$tmp/lo/nowhere" "$tmp/lo/footprint-x.txt"
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/lo") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/lo/nowhere" ] || st_fail "footprint must refuse a dangling linked table ($rc: $out)" || return 1
    rm -f "$tmp/lo/footprint-x.txt"; mkdir "$tmp/lo/footprint-x.txt"
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/lo") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"nothing is written through it"*) ;; *) false;; esac || st_fail "footprint must refuse a directory in place of the table ($rc: $out)" || return 1
    rm -rf "$tmp/lo"; mkdir -p "$tmp/lo"; printf 'KEEP' > "$tmp/lo/victim"
    for g in x-000001-zoom x-000002-highlight; do
        rm -f "$tmp/lo"/*.tga; ln -s "$tmp/lo/victim" "$tmp/lo/$g.tga"
        rc=0; out=$( (cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/lo" --top 2) 2>&1) || rc=$?
        [ "$rc" != 0 ] && [ "$(cat "$tmp/lo/victim")" = KEEP ] || st_fail "where must refuse a linked $g and leave its target ($rc: $out)" || return 1
        # every file is judged before the first is written
        [ ! -e "$tmp/lo/x-000002-highlight.tga" ] || [ -L "$tmp/lo/x-000002-highlight.tga" ] || st_fail "where wrote an image before it had judged them all ($g)" || return 1
    done
    # --- the output directory: never inside a git work tree, never a dangling link
    rm -rf "$tmp/gitd"; mkdir -p "$tmp/gitd"; git init -q "$tmp/gitd" >/dev/null 2>&1 && git -C "$tmp/gitd" config maintenance.auto false || { st_fail "git init failed"; return 1; }
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/gitd/o") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/gitd/o" ] && case $out in *"inside a git work tree"*) ;; *) false;; esac || st_fail "footprint --out inside a git work tree must be refused ($rc: $out)" || return 1
    rc=0; out=$( (cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/gitd/o") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/gitd/o" ] && case $out in *"inside a git work tree"*) ;; *) false;; esac || st_fail "where --out inside a git work tree must be refused ($rc: $out)" || return 1
    rm -rf "$tmp/dl"; ln -s "$tmp/dl-nowhere" "$tmp/dl"
    rc=0; out=$( (cmd_footprint x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/dl") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/dl-nowhere" ] && case $out in *"dangling"*) ;; *) false;; esac || st_fail "footprint --out through a dangling link must be refused ($rc: $out)" || return 1
    rc=0; out=$( (cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/dl") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/dl-nowhere" ] && case $out in *"dangling"*) ;; *) false;; esac || st_fail "where --out through a dangling link must be refused ($rc: $out)" || return 1
    # --- the store is checked before framediff is compiled into it
    rc=0; out=$( (PINS_STORE="$tmp/gitd/store" cmd_footprint x --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/gitd/store" ] || st_fail "footprint with a store inside a git work tree must be refused and compile nothing there ($rc: $out)" || return 1
    rc=0; out=$( (PINS_STORE="$tmp/gitd/store" cmd_where x --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/wo2") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/gitd/store" ] || st_fail "where with a store inside a git work tree must be refused and compile nothing there ($rc: $out)" || return 1
    # --- a scenario that has no cfg is a typo, not a scenario without a band
    rc=0; out=$( (cmd_footprint xx --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"no scenario xx"*) ;; *) false;; esac || st_fail "footprint of an unknown scenario must be refused ($rc: $out)" || return 1
    rc=0; out=$( (cmd_footprint xx --off "$tmp/foff" --on "$tmp/fon" --band 'darker 0..1') 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"no scenario xx"*) ;; *) false;; esac || st_fail "footprint of an unknown scenario is refused with --band too ($rc: $out)" || return 1
    rc=0; out=$( (cmd_where xx --off "$tmp/foff" --on "$tmp/fon" --out "$tmp/wo3") 2>&1) || rc=$?
    [ "$rc" != 0 ] && [ ! -e "$tmp/wo3" ] && case $out in *"no scenario xx"*) ;; *) false;; esac || st_fail "where of an unknown scenario must be refused ($rc: $out)" || return 1
    # --- a header line that looks like a band and does not parse is an error; only the leading comment block counts
    printf '%s\n' '//footprint darker 0..0.05' 'set timedemo 1' > "$tmp/scen/nospx.cfg"
    rc=0; out=$( (cmd_footprint nospx --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"a footprint line is"*) ;; *) false;; esac || st_fail "'//footprint' without the space must be refused ($rc: $out)" || return 1
    printf '%s\n' '// Footprint-free' '//  footprint darker 0..0.05' 'set timedemo 1' > "$tmp/scen/nospx.cfg"
    rc=0; out=$( (cmd_footprint nospx --off "$tmp/foff" --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] || st_fail "'//  footprint' with two spaces must be refused" || return 1
    printf '%s\n' '// a header' '' 'set timedemo 1' '// footprint darker 0..0.05' > "$tmp/scen/late.cfg"
    rc=0; out=$(cmd_footprint late --off "$tmp/foff" --on "$tmp/fon" 2>&1) || rc=$?
    [ "$rc" = 0 ] && case $out in *"no band declared"*) ;; *) false;; esac || st_fail "a footprint line after the first set is not a band ($rc: $out)" || return 1
    printf '%s\n' '// a header' '' '// footprint darker 0..0.05' 'set timedemo 1' > "$tmp/scen/lead.cfg"
    rc=0; out=$(cmd_footprint lead --off "$tmp/foff" --on "$tmp/fon" 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"band: darker=0..0.05 (from lead.cfg)"*) ;; *) false;; esac || st_fail "a footprint line in the leading block (blank lines allowed) is a band ($rc: $out)" || return 1
    # --- the off record holds no frames: refused, and the summary does not say the frames are inside the band
    rm -rf "$tmp/fempty"; mkdir -p "$tmp/fempty"
    rc=0; out=$(cmd_footprint x --off "$tmp/fempty" --on "$tmp/fon" --band 'darker 0..1' 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"holds no frames"*) ;; *) false;; esac || st_fail "an empty off record must fail ($rc: $out)" || return 1
    case $out in *"all frames inside"*) st_fail "an empty off record must not say all frames are inside the band: $out"; return 1;; esac
    rc=0; out=$( (cmd_where x --off "$tmp/fempty" --on "$tmp/fon" --out "$tmp/wo4") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"holds no frames"*) ;; *) false;; esac || st_fail "where on an empty off record must fail ($rc: $out)" || return 1
    # --- a frame only the on record has, and one the on record lacks: refused, named, and the mean counts compared frames
    rm -rf "$tmp/fon3"; cp -R "$tmp/fon" "$tmp/fon3"; cp "$tmp/u100.tga" "$tmp/fon3/x-000009.tga"
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon3" --band 'darker 0..1' 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"EXTRA in the on record"*"UNMATCHED: 1 "*) ;; *) false;; esac || st_fail "an extra frame in the on record must fail and be named ($rc: $out)" || return 1
    case $out in *"all frames inside"*) st_fail "the summary must not contradict the exit code: $out"; return 1;; esac
    rm -rf "$tmp/fon2"; cp -R "$tmp/fon" "$tmp/fon2"; rm "$tmp/fon2/x-000001.tga"
    rc=0; out=$(cmd_footprint x --off "$tmp/foff" --on "$tmp/fon2" --band 'darker 0..1' 2>&1) || rc=$?
    case $out in *"mean_darker=0.041667"*) ;; *) st_fail "the mean darker is over the two compared frames: $out"; return 1;; esac
    # --- ids are directory names: '.' and '..' name no record
    rc=0; out=$( (cmd_footprint x --off .. --on "$tmp/fon") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"an id is a directory name"*) ;; *) false;; esac || st_fail "an id starting with '.' must be refused ($rc: $out)" || return 1
    rc=0; out=$( (cmd_where x --off "$tmp/foff" --on .hidden --out "$tmp/wo5") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"an id is a directory name"*) ;; *) false;; esac || st_fail "where: an id starting with '.' must be refused ($rc: $out)" || return 1
    # --- a frame name with a control character forges no line of the table
    rm -rf "$tmp/cn"; mkdir -p "$tmp/cn/off" "$tmp/cn/on"
    cp "$tmp/u100.tga" "$tmp/cn/off/a"$'\n'"b.tga"; cp "$tmp/u100.tga" "$tmp/cn/on/a.tga"
    rc=0; out=$( (cmd_footprint x --off "$tmp/cn/off" --on "$tmp/cn/on") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"control character"*) ;; *) false;; esac || st_fail "a frame name with a newline in the off record must be refused ($rc: $out)" || return 1
    rm -rf "$tmp/cn"; mkdir -p "$tmp/cn/off" "$tmp/cn/on"
    cp "$tmp/u100.tga" "$tmp/cn/off/a.tga"; cp "$tmp/u100.tga" "$tmp/cn/on/a.tga"; cp "$tmp/u100.tga" "$tmp/cn/on/b"$'\n'"c.tga"
    rc=0; out=$( (cmd_footprint x --off "$tmp/cn/off" --on "$tmp/cn/on") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"control character"*) ;; *) false;; esac || st_fail "a frame name with a newline in the on record must be refused ($rc: $out)" || return 1
    rm -rf "$tmp/cn"; mkdir -p "$tmp/cn/off" "$tmp/cn/on"
    cp "$tmp/u100.tga" "$tmp/cn/off/a"$'\n'"b.tga"; cp "$tmp/u100.tga" "$tmp/cn/on/a"$'\n'"b.tga"
    rc=0; out=$( (cmd_where x --off "$tmp/cn/off" --on "$tmp/cn/on" --out "$tmp/wo6") 2>&1) || rc=$?
    [ "$rc" != 0 ] && case $out in *"control character"*) ;; *) false;; esac || st_fail "where: a frame name with a newline must be refused ($rc: $out)" || return 1
    # --- a frame with no pixels in a record fails the command
    rm -rf "$tmp/ze"; mkdir -p "$tmp/ze/off" "$tmp/ze/on"; cp "$tmp/w0.tga" "$tmp/ze/off/a.tga"; cp "$tmp/w0.tga" "$tmp/ze/on/a.tga"
    rc=0; out=$( (cmd_where x --off "$tmp/ze/off" --on "$tmp/ze/on" --out "$tmp/wo7") 2>&1) || rc=$?
    [ "$rc" != 0 ] || st_fail "where on frames with no pixels must fail ($out)" || return 1
}
st_content_tags() { # TASK133: every scenario has its tags, and one without entities names a companion that has them
    local d="$tmp/ct" out rc
    check_content "$scen_dir/README.md" "$scen_dir" || st_fail "the tree's content table must pass" || return 1
    # the command, by its status: the scripts as they are, then with a scenario that has no row
    mkdir "$tmp/tagtree"; cp -R "$root/scripts" "$tmp/tagtree/"
    out=$(/bin/bash "$tmp/tagtree/scripts/pins.sh" check-content 2>&1) || st_fail "check-content must pass on the tree's scenarios: $out" || return 1
    echo 'set cl_gun 0' > "$tmp/tagtree/scripts/pins/scenarios/zz_no_row.cfg"
    rc=0; out=$(/bin/bash "$tmp/tagtree/scripts/pins.sh" check-content 2>&1) || rc=$?
    [ "$rc" = 1 ] || st_fail "check-content must end with status 1 for a scenario without a row, not $rc: $out" || return 1
    ct_fresh() { rm -rf "$d"; mkdir -p "$d"; cp "$scen_dir"/*.cfg "$d/"; cp "$scen_dir/README.md" "$d/README.md"; }
    # ct_no <message fragment> <readme edit as sed script>: the edited table must fail with the fragment
    ct_no() {
        local why=$1; shift
        sed -e "$1" "$scen_dir/README.md" > "$d/README.md"
        rc=0; out=$(check_content "$d/README.md" "$d") || rc=$?
        [ "$rc" != 0 ] || { st_fail "must fail ($why)"; return 1; }
        case $out in *"$why"*) ;; *) st_fail "must fail with '$why', got: $out"; return 1;; esac
    }
    ct_fresh
    ct_no "world has no row" '/^| `world` |/d' || return 1
    ct_no "sets cl_entities 0 and names no full-content companion" 's/^\(| `world` | world | \)`models` |/\1`-` |/' || return 1
    ct_no "names no full-content companion" 's/^\(| `world` | world | \)`models` |/\1 |/' || return 1
    ct_no "names the companion nosuch, which is not a scenario" 's/^\(| `world` | world | \)`models` |/\1`nosuch` |/' || return 1
    ct_no "the companion hud2d of world does not set cl_entities 1" 's/^\(| `world` | world | \)`models` |/\1`hud2d` |/' || return 1
    ct_no "world draws world" 's/^| `world` | world |/| `world` | 2d |/' || return 1
    ct_no "world is tagged particles but its cvars do not draw it" 's/^| `world` | world |/| `world` | world,particles |/' || return 1
    ct_no "models draws entities" 's/^| `models` | world,entities,alias-models |/| `models` | world,alias-models |/' || return 1
    ct_no "unknown tag 'shiny'" 's/^| `world` | world |/| `world` | world,shiny |/' || return 1
    ct_no "only the cinematic scenario is tagged cinematic" 's/^| `world` | world |/| `world` | world,cinematic |/' || return 1
    # the table is read literally: a * is a name and a tag, never a glob of the working directory
    ct_no "the Content table names *, which is not a scenario" 's/^| `world` | world | `models` |$/&\
| `*` | world | `models` |/' || return 1
    ct_no "carries the unknown tag '*'" 's/^| `world` | world |/| `world` | world,* |/' || return 1
    ct_no "the Content table names ghost, which is not a scenario" 's/^| `world` | world | `models` |$/&\
| `ghost` | world | `models` |/' || return 1
    # a new scenario that sets cl_entities 0 and has a row without a companion
    printf '%s\n' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' > "$d/newfx.cfg"
    sed -e '/^| `world` |/{p;s/`world`/`newfx`/;s/`models`/`-`/;}' "$scen_dir/README.md" > "$d/README.md"
    rc=0; out=$(check_content "$d/README.md" "$d") || rc=$?
    [ "$rc" != 0 ] && case $out in *"newfx sets cl_entities 0 and names no full-content companion"*) ;; *) false;; esac || st_fail "a new cl_entities 0 scenario without a companion must fail: $out" || return 1
    # and one without any row
    sed -e '/^| `world` |/d' "$scen_dir/README.md" > "$d/README.md"; cp "$scen_dir/world.cfg" "$d/world.cfg"
    rc=0; out=$(check_content "$d/README.md" "$d") || rc=$?
    [ "$rc" != 0 ] || st_fail "a scenario without a row must fail" || return 1
    # the last set of a cvar is the one the engine runs with
    ct_fresh
    printf '%s\n' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' > "$d/lastset.cfg"
    sed -e '/^| `world` |/{p;s/`world`/`lastset`/;s/`models`/`-`/;}' "$scen_dir/README.md" > "$d/README.md"
    rc=0; out=$(check_content "$d/README.md" "$d") || rc=$?
    [ "$rc" != 0 ] && case $out in *"lastset sets cl_entities 0 and names no full-content companion"*) ;; *) false;; esac || st_fail "the last set of cl_entities decides: $out" || return 1
    # a scenario with a band: the companion carries the band and the effect (every cvar but the content and frame ones)
    ct_fresh
    sed -e '/^| `world` |/a\
| `fxa` | world | `fxb` |\
| `fxb` | world,entities,alias-models | `-` |' "$scen_dir/README.md" > "$d/README.md"
    # ct_fx <fragment|ok> <fxa line>... -- <fxb line>...: fxa and fxb are written from the lines, then checked
    ct_fx() {
        local want=$1 a=() b=() side=a x; shift
        for x in "$@"; do if [ "$x" = -- ]; then side=b; elif [ $side = a ]; then a+=("$x"); else b+=("$x"); fi; done
        printf '%s\n' "${a[@]}" > "$d/fxa.cfg"; printf '%s\n' "${b[@]}" > "$d/fxb.cfg"
        rc=0; out=$(check_content "$d/README.md" "$d") || rc=$?
        if [ "$want" = ok ]; then [ "$rc" = 0 ] || { st_fail "must pass ($*): $out"; return 1; }
        else
            [ "$rc" != 0 ] || { st_fail "must fail with '$want' ($*)"; return 1; }
            case $out in *"$want"*) ;; *) st_fail "must fail with '$want', got: $out"; return 1;; esac
        fi
    }
    local fxa=('// fxa' '// footprint darker 0..0.05' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.5')
    local fxb=('// fxb' '// footprint darker 0..0.05' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.5')
    ct_fx ok "${fxa[@]}" -- "${fxb[@]}" || return 1
    ct_fx "the companion fxb of fxa does not declare the same footprint band as fxa" "${fxa[@]}" -- '// fxb' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.5' || return 1
    ct_fx "does not declare the same footprint band" "${fxa[@]}" -- '// fxb' '// footprint darker 0..0.1' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.5' || return 1
    ct_fx "does not declare the same footprint band" "${fxa[@]}" -- '// fxb' '// footprint darker 0..0.05' '// footprint max 0..90' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.5' || return 1
    # a band line after the first set is not a band: the companion without it declares the same (none) as a scenario that has it only there
    ct_fx ok '// fxa' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' '// footprint darker 0..0.05' -- "${fxb[@]}" || return 1
    ct_fx "the companion fxb of fxa does not set r_metalfx 1 (it has 'nothing')" "${fxa[@]}" -- '// fxb' '// footprint darker 0..0.05' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx_scale 0.5' || return 1
    ct_fx "does not set r_metalfx_scale 0.5 (it has '0.25')" "${fxa[@]}" -- '// fxb' '// footprint darker 0..0.05' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' 'set r_metalfx_scale 0.25' || return 1
    ct_fx "does not set r_metalfx 1 (it has '0')" "${fxa[@]}" -- "${fxb[@]}" 'set r_metalfx 0' || return 1
    ct_fx "does not set r_drawworld 1 (it has '0')" "${fxa[@]}" -- "${fxb[@]}" 'set r_drawworld 0' || return 1
    # the content and frame cvars may differ, and an extra cvar of the companion does not matter
    ct_fx "does not set cl_entities 1" "${fxa[@]}" -- "${fxb[@]}" 'set cl_entities 0' || return 1
    ct_fx ok "${fxa[@]}" -- "${fxb[@]}" 'set cl_gun 2' 'set cl_blend 0' 'set gl_polyblend 0' 'set viewsize 90' 'set crosshair 1' 'set scr_conspeed 1' 'set cl_showfps 1' 'set metal_particle_cap 5' || return 1
    ct_fx ok "${fxa[@]}" 'set cl_gun 0' 'set cl_blend 0' 'set gl_polyblend 0' 'set viewsize 100' 'set crosshair 0' -- "${fxb[@]}" 'set cl_gun 2' 'set cl_blend 1' 'set gl_polyblend 1' 'set viewsize 90' 'set crosshair 1' || return 1
    ct_fx ok "${fxa[@]}" -- "${fxb[@]}" 'set timedemo 0' || return 1
    # a scenario without a band: its companion stays nominal
    ct_fx ok '// fxa' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' 'set r_metalfx 1' -- '// fxb' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 1' 'set cl_particles 0' 'set cl_lights 0' || return 1
    # a band line that does not parse is a problem of the check too
    ct_fx "fxa.cfg: a footprint line is" '// fxa' '//footprint darker 0..0.05' 'set timedemo 1' 'set r_drawworld 1' 'set cl_entities 0' 'set cl_particles 0' 'set cl_lights 0' -- "${fxb[@]}" || return 1
}
st_compare_basic() {
    fixture base ref "$tmp/a.tga"; fixture metal "$cid" "$tmp/b.tga"
    cmd_compare metal world --ref base >/dev/null || st_fail "compare must pass on a near-identical frame" || return 1
    local rep; rep=$(cmd_compare metal world --ref base)
    case $rep in *"ref=$PINS_STORE/world/base/ref"*) ;; *) st_fail "compare must print the chosen reference path"; return 1;; esac
    case $rep in *"threshold=0.02 bad_threshold=0.005"*) ;; *) st_fail "compare must print both thresholds: $rep"; return 1;; esac
    fixture metal zzzz-1 "$tmp/c.tga"
    cmd_compare metal world --ref base >/dev/null || st_fail "compare must use the candidate of this engine and scenario, not the lexically last directory" || return 1
    fixture metal "$cid" "$tmp/c.tga"
    if cmd_compare metal world --ref base >/dev/null; then st_fail "compare must fail on a far frame"; return 1; fi
    rm -rf "$PINS_STORE/world/metal/$cid"
    if (cmd_compare metal world --ref base) >/dev/null 2>&1; then st_fail "compare must fail when this engine has no recorded candidate"; return 1; fi
    fixture metal "$cid" "$tmp/a.tga"
    rep=$(cmd_compare metal world --ref base)
    case $rep in *"worst=0 "*) ;; *) st_fail "compare must print worst=0 when every score is 0: $rep"; return 1;; esac
    case $rep in *"world-000000.tga"*"0.000000 "*" ok"*) ;; *) st_fail "score column must hold the number: $rep"; return 1;; esac
    case $rep in *"max="*frame*|*"score=0.000000 max"*) st_fail "score column carries the comparator line"; return 1;; esac
}
st_compare_bad_threshold() { # C-I3: compare gates on the bad fraction and passes --bad-threshold through
    fixture base ref "$tmp/big.tga"; fixture metal "$cid" "$tmp/bigblock.tga"
    if cmd_compare metal world --ref base >/dev/null; then st_fail "compare must fail on a large localized defect"; return 1; fi
    local rep; rep=$(cmd_compare metal world --ref base --bad-threshold 0.05) || st_fail "--bad-threshold 0.05 must reach the comparator" || return 1
    case $rep in *"bad_threshold=0.05"*) ;; *) st_fail "compare must print the bad threshold it used: $rep"; return 1;; esac
}
st_ref_mtime() { # C-I2a: the mtime-newest reference sorts neither first nor last
    fixture metal "$cid" "$tmp/a.tga"
    fixture base aaa-old "$tmp/a.tga"; fixture base mmm-new "$tmp/c.tga"; fixture base zzz-old "$tmp/a.tga"
    touch -t 202001010000 "$PINS_STORE/world/base/aaa-old" "$PINS_STORE/world/base/zzz-old"; touch -t 202101010000 "$PINS_STORE/world/base/mmm-new"
    local rep; rep=$(cmd_compare metal world --ref base) && { st_fail "compare must default to the most recently modified reference (mmm-new, far)"; return 1; }
    case $rep in *"ref=$PINS_STORE/world/base/mmm-new"*) ;; *) st_fail "default reference must be mmm-new: $rep"; return 1;; esac
    cmd_compare metal world --ref base --ref-id aaa-old >/dev/null || st_fail "--ref-id must select that reference" || return 1
    if (cmd_compare metal world --ref base --ref-id nosuch) >/dev/null 2>&1; then st_fail "an unknown --ref-id must fail"; return 1; fi
}
st_missing_frame() { # C-I2b
    fixture base ref "$tmp/a.tga" "$tmp/a.tga"; fixture metal "$cid" "$tmp/a.tga" "$tmp/a.tga"
    cmd_compare metal world --ref base --ref-id ref >/dev/null || st_fail "equal two-frame pins must pass" || return 1
    mv "$PINS_STORE/world/metal/$cid/world-000001.tga" "$PINS_STORE/world/metal/$cid/world-000009.tga"
    local rep; rep=$(cmd_compare metal world --ref base --ref-id ref) && { st_fail "a reference frame missing from the candidate must fail"; return 1; }
    case $rep in *"world-000001.tga"*MISSING*) ;; *) st_fail "the missing frame must be reported: $rep"; return 1;; esac
}
st_self_compare() { # C-B1: the candidate is never its own reference
    rm -rf "$PINS_STORE/world/soft"; fixture soft "$cid" "$tmp/a.tga"
    if (cmd_compare soft world --ref soft) >/dev/null 2>&1; then st_fail "compare with only the candidate recorded must not pass against itself"; return 1; fi
    if (cmd_compare soft world --ref soft --ref-id "$cid") >/dev/null 2>&1; then st_fail "--ref-id naming the candidate must fail"; return 1; fi
    fixture soft "$cid-r2" "$tmp/c.tga"; touch -t 203001010000 "$PINS_STORE/world/soft/$cid-r2"
    local rep; rep=$(cmd_compare soft world --ref soft) && { st_fail "the newest other run (far) must be the default reference"; return 1; }
    case $rep in *"ref=$PINS_STORE/world/soft/$cid-r2"*) ;; *) st_fail "default reference must skip the candidate: $rep"; return 1;; esac
}
st_two_runs() { # C-B1: two consecutive records coexist and compare
    rm -rf "$PINS_STORE/world/base"
    PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world >/dev/null || st_fail "first record must pass" || return 1
    PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world --run 2 >/dev/null || st_fail "record --run 2 must pass" || return 1
    [ -f "$PINS_STORE/world/base/$cid/complete" ] && [ -f "$PINS_STORE/world/base/$cid-r2/complete" ] || st_fail "both runs must be kept, complete" || return 1
    local rep; rep=$(cmd_compare base world --run 2 --ref base) || st_fail "run 2 against run 1 must pass: $rep" || return 1
    case $rep in *"ref=$PINS_STORE/world/base/$cid"$'\n'*"candidate=$PINS_STORE/world/base/$cid-r2"*) ;; *) st_fail "compare --run 2 must take run 1 as reference: $rep"; return 1;; esac
    if (cmd_record base world --run 0) >/dev/null 2>&1; then st_fail "--run 0 must be refused"; return 1; fi
}
st_references() { # TASK382: metal against a stored set whose renderer this tree no longer has
    local s="$tmp/refset" rep id
    rm -rf "$s" "$PINS_STORE/world"; mkdir -p "$s/world/oldgl/first" "$s/world/oldsoft/first"
    cp "$tmp/a.tga" "$s/world/oldgl/first/world-000000.tga"; cp "$tmp/a.tga" "$s/world/oldgl/first/world-000001.tga"
    cp "$tmp/c.tga" "$s/world/oldsoft/first/world-000000.tga"; cp "$tmp/a.tga" "$s/world/oldsoft/first/world-000001.tga"
    touch "$s/world/oldgl/first/complete" "$s/world/oldgl/first/engine.log" "$s/world/oldsoft/first/complete" "$s/world/oldsoft/first/engine.log"
    (cd "$s" && find world -type f | sort | xargs shasum -a 256 > SHA256SUMS)
    printf '%s\n' '# a set' 'world oldgl first demo2.dm2 7 320x240 5 2 0.02 0.005' 'world oldsoft first demo2.dm2 7 320x240 5 2 0.02 0.005' > "$s/sets.txt"
    rep=$( (cmd_references "$tmp/no-such-set") 2>&1 ) && { st_fail "a set that is not there must be refused"; return 1; }
    case $rep in *"no reference set at $tmp/no-such-set"*) ;; *) st_fail "the set that is not there must be named: $rep"; return 1;; esac
    # no record of metal yet
    rep=$(cmd_references "$s" 2>/dev/null) && { st_fail "a set without a metal record must not pass"; return 1; }
    case $rep in *"NOT COMPARED"*"references=2 failed=2") ;; *) st_fail "a missing metal record must be named: $rep"; return 1;; esac
    id=$(PINS_DEMO=demo2.dm2 PINS_EVERY=7 PINS_WIDTH=320 PINS_HEIGHT=240 PINS_SEED=5 run_id world 1)
    fixture metal "$id" "$tmp/b.tga" "$tmp/a.tga"
    rep=$(cmd_references "$s" --ref oldgl) || st_fail "metal near the stored frames must pass: $rep" || return 1
    case $rep in *"world-000000.tga"*" ok"*"world-000001.tga"*"at=world-000000.tga ok"*"references=1 failed=0") ;; *) st_fail "every frame and the worst one must be printed: $rep"; return 1;; esac
    rep=$(cmd_references "$s") && { st_fail "one frame over the limit must fail the set"; return 1; }
    case $rep in *"world-000000.tga"*OVER*"at=world-000000.tga OVER"*"references=2 failed=1") ;; *) st_fail "the frame over the limit must be named: $rep"; return 1;; esac
    # a wider limit in the set lets it through
    sed -i.bak 's/^world oldsoft \(.*\) 0.02 0.005$/world oldsoft \1 1 1/' "$s/sets.txt"
    cmd_references "$s" >/dev/null || st_fail "the limits of sets.txt must be used" || return 1
    if (cmd_references "$s" --ref nosuch) >/dev/null 2>&1; then st_fail "a set of which nothing is compared must fail"; return 1; fi
    # --record makes the missing record, and only that (the stub writes one frame, of the two)
    rm -rf "$PINS_STORE/world"
    PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_references "$s" --ref oldgl --record >/dev/null 2>&1 || true
    [ -d "$PINS_STORE/world/metal/$id" ] || st_fail "--record must record metal with the settings of the set" || return 1
    [ ! -d "$PINS_STORE/world/oldgl" ] || st_fail "--record must record metal only" || return 1
    fixture metal "$id" "$tmp/b.tga" "$tmp/a.tga"
    # another demo of the same name beside the binary
    mkdir -p "$s/demos"; echo made > "$s/demos/demo2.dm2"
    rep=$(cmd_references "$s" --ref oldgl) && { st_fail "a demo of the set that is not beside the binary must be refused"; return 1; }
    case $rep in *"copy the set's demos/demo2.dm2"*) ;; *) st_fail "the missing demo must be named: $rep"; return 1;; esac
    rm -rf "$s/demos"
    # damage: a changed picture, one that is gone, one that is not listed
    cp "$tmp/b.tga" "$s/world/oldgl/first/world-000001.tga"
    rep=$(cmd_references "$s" --ref oldgl) && { st_fail "a changed reference picture must be refused"; return 1; }
    case $rep in *"REFUSED: damaged or missing: world/oldgl/first/world-000001.tga"*) ;; *) st_fail "the damaged picture must be named: $rep"; return 1;; esac
    cp "$tmp/a.tga" "$s/world/oldgl/first/world-000001.tga"; rm "$s/world/oldgl/first/world-000000.tga"
    if cmd_references "$s" --ref oldgl >/dev/null; then st_fail "a missing reference picture must be refused"; return 1; fi
    cp "$tmp/a.tga" "$s/world/oldgl/first/world-000000.tga"; cp "$tmp/a.tga" "$s/world/oldgl/first/world-000002.tga"
    if cmd_references "$s" --ref oldgl >/dev/null; then st_fail "a picture that is not in SHA256SUMS must be refused"; return 1; fi
    rm "$s/world/oldgl/first/world-000002.tga"
    # no proof is no "ok": a digest that cannot be read (of a picture, of the log), a picture listed twice and the other
    # not at all, a checksum tool that cannot start, and one that fails after its lines
    cp "$s/SHA256SUMS" "$tmp/sums"
    cmd_references "$s" --ref oldgl >/dev/null || st_fail "the set must pass again before the sums are changed" || return 1
    awk '/oldgl.first.world-000001/ { sub(/^./, "z") } { print }' "$tmp/sums" > "$s/SHA256SUMS"
    rep=$(cmd_references "$s" --ref oldgl) && { st_fail "a picture whose digest cannot be read must be refused"; return 1; }
    case $rep in *"REFUSED: 1 of 2 pictures of world/oldgl/first verified"*) ;; *) st_fail "the unread digest must be counted: $rep"; return 1;; esac
    awk '/oldgl.first.engine.log/ { sub(/^./, "z") } { print }' "$tmp/sums" > "$s/SHA256SUMS"
    if cmd_references "$s" --ref oldgl >/dev/null; then st_fail "a log whose digest cannot be read must be refused"; return 1; fi
    awk '/oldgl.first.world-000001/ { next } { print } /oldgl.first.world-000000/ { print }' "$tmp/sums" > "$s/SHA256SUMS"
    rep=$(cmd_references "$s" --ref oldgl) && { st_fail "a picture listed twice must not stand for the one that is not listed"; return 1; }
    case $rep in *"REFUSED: 1 of 2 pictures of world/oldgl/first verified"*) ;; *) st_fail "the picture listed twice must count once: $rep"; return 1;; esac
    cp "$tmp/sums" "$s/SHA256SUMS"
    rep=$(shasum() { echo "shasum: cannot start" >&2; return 2; }; cmd_references "$s" --ref oldgl) &&
        { st_fail "a checksum tool that cannot start must refuse the set"; return 1; }
    case $rep in *"REFUSED: 0 of 2 pictures of world/oldgl/first verified"*) ;; *) st_fail "the tool that cannot start must be named: $rep"; return 1;; esac
    rep=$(shasum() { command shasum "$@"; return 3; }; cmd_references "$s" --ref oldgl) &&
        { st_fail "a checksum tool that fails must refuse the set, whatever it printed"; return 1; }
    case $rep in *"REFUSED: shasum ended with status 3"*) ;; *) st_fail "the status of the tool must be named: $rep"; return 1;; esac
    printf '%s\n' 'world oldgl first demo2.dm2 7 320x240 5 2 0.02' > "$s/sets.txt"
    if (cmd_references "$s") >/dev/null 2>&1; then st_fail "a line of nine fields must be refused"; return 1; fi
    printf '%s\n' 'world oldgl ../first demo2.dm2 7 320x240 5 2 0.02 0.005' > "$s/sets.txt"
    if (cmd_references "$s") >/dev/null 2>&1; then st_fail "a directory with .. must be refused"; return 1; fi
}
st_incomplete() { # C-I1
    fixture base ref "$tmp/a.tga"; fixture metal "$cid" "$tmp/a.tga"
    rm "$PINS_STORE/world/base/ref/complete"
    if (cmd_compare metal world --ref base --ref-id ref) >/dev/null 2>&1; then st_fail "an incomplete reference must be refused"; return 1; fi
    rm -rf "$PINS_STORE/world/base"/*; fixture base ref "$tmp/a.tga"
    rm "$PINS_STORE/world/metal/$cid/complete"
    if (cmd_compare metal world --ref base) >/dev/null 2>&1; then st_fail "an incomplete candidate must be refused"; return 1; fi
    fixture metal "$cid" "$tmp/a.tga" "$tmp/a.tga"
    local rep; rep=$(cmd_compare metal world --ref base) && { st_fail "a candidate with more frames than the reference must fail"; return 1; }
    case $rep in *"frame count differs"*) ;; *) st_fail "the frame count mismatch must be printed: $rep"; return 1;; esac
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-crash" cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when the engine crashes after a frame"; return 1; fi
    local crash; crash=$(PINS_BIN="$tmp/fake-crash" run_id world 1)
    [ ! -f "$PINS_STORE/world/base/$crash/complete" ] && [ -f "$PINS_STORE/world/base/$crash/incomplete" ] || st_fail "a failed record must leave 'incomplete' and no 'complete'" || return 1
}
st_record_engine() {
    PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world >/dev/null || st_fail "record must pass with an engine that exits 0" || return 1
    # FIX157: an engine that exits 0 but wrote no trace is refused (it was not text-checked), unless no trace was asked for
    if (FAKE_NOTRACE=1 PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world --replace) >/dev/null 2>&1; then st_fail "record must fail when the engine wrote no trace.q2r"; return 1; fi
    grep -q 'no trace.q2r' "$PINS_STORE/world/base/$cid/incomplete" || st_fail "the reason must say the engine wrote no trace.q2r" || return 1
    [ ! -f "$PINS_STORE/world/base/$cid/complete" ] || st_fail "a record with no trace must not be complete" || return 1
    FAKE_NOTRACE=1 PINS_TRACE=0 PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world --replace >/dev/null || st_fail "PINS_TRACE=0 asks for no trace, so none is not a refusal" || return 1
    cp "$tmp/ok.q2r" "$tmp/trunc.q2r"; printf '\001' | dd of="$tmp/trunc.q2r" bs=1 seek=16 count=1 conv=notrunc 2>/dev/null
    if (FAKE_TRACE="$tmp/trunc.q2r" PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base world --replace) >/dev/null 2>&1; then st_fail "record must fail on a truncated trace"; return 1; fi
    local rep; rep=$( (PINS_BIN="$tmp/no-such-engine" cmd_record base world) 2>&1 ) && { st_fail "record must refuse without an engine binary"; return 1; }
    case $rep in "pins: no engine binary at $tmp/no-such-engine"*) ;; *) st_fail "a missing PINS_BIN must give the clean error, got: $rep"; return 1;; esac
    rep=$( (PINS_BIN="$tmp/no-such-engine" PINS_DRYRUN=1 cmd_record base world) 2>&1 ) && { st_fail "a dry run must refuse a missing PINS_BIN too"; return 1; }
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" PINS_TIMEOUT=abc cmd_record base world) >/dev/null 2>&1; then st_fail "a non-numeric PINS_TIMEOUT must be refused"; return 1; fi
}
st_frame_count() { # FIX48: a run whose rendered-frame count is not the scenario's fails, in one line
    local rep id d line
    id=$(run_id world 1); d="$PINS_STORE/world/base/$id"
    # the count a key press gave (TASK83: 9560, 794, 1064 where demo1.dm2 renders 689)
    rep=$( (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=9560 cmd_record base world) 2>&1 ) && { st_fail "a record of 9560 rendered frames where world expects 689 must fail"; return 1; }
    [ "$rep" = "pins: the engine rendered 9560 frames, world.cfg expects 689 for demo1.dm2 (input reached the run, or the demo paused); the pin in $d is incomplete (see $d/engine.log)" ] ||
        st_fail "the mismatch must be one line naming both counts, got: $rep" || return 1
    [ -f "$d/incomplete" ] && [ ! -f "$d/complete" ] || st_fail "a record of the wrong count must be left incomplete" || return 1
    if (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=688 cmd_record base world) >/dev/null 2>&1; then st_fail "one frame short must fail too"; return 1; fi
    rep=$( (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=none cmd_record base world) 2>&1 ) && { st_fail "a record with no rendered-frame count must fail when the scenario expects one"; return 1; }
    case $rep in *"printed no rendered-frame count"*"expects 689 for demo1.dm2"*) ;; *) st_fail "a missing count must be named, got: $rep"; return 1;; esac
    # a count [ cannot compare, or one the engine's %i never prints, is no count (r1 security N1)
    for line in 99999999999999999999 0689 1234567890; do
        rep=$( (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=$line cmd_record base world) 2>&1 ) && { st_fail "a count of '$line' frames must fail, not pass"; return 1; }
        case $rep in *"printed no rendered-frame count"*) ;; *) st_fail "a count of '$line' frames must be no count, got: $rep"; return 1;; esac
    done
    # two count lines are not one count
    fake_engine "$tmp/fake-twice" - 'echo "689 frames, 0.3 seconds: 2296.7 fps"; exit 0'
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-twice" cmd_record base world) >/dev/null 2>&1; then st_fail "two rendered-frame counts must fail"; return 1; fi
    # the expected count passes, and the demo played is written beside the frames
    rep=$( (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=689 cmd_record base world) 2>&1 ) || { st_fail "a record of 689 frames must pass: $rep"; return 1; }
    [ -f "$d/complete" ] && grep -qx 'demo demo1.dm2' "$d/settings.txt" || st_fail "settings.txt must name the demo played" || return 1
    # a replay checks the record it replays: one whose count is not the scenario's is not replayed
    trace_fixture base rec1
    printf '%s\n' 'hidpi 0' 'demo demo1.dm2' > "$PINS_STORE/world/base/rec1/settings.txt"
    printf '%s\n\n' '794 frames, 0.4 seconds: 1985.0 fps' > "$PINS_STORE/world/base/rec1/timedemo.txt"
    replay_no "the record world/base/rec1 rendered 794 frames, world.cfg expects 689 for demo1.dm2" soft world --trace-of base --ref-id rec1 || return 1
    printf '%s\n\n' '689 frames, 0.4 seconds: 1722.5 fps' > "$PINS_STORE/world/base/rec1/timedemo.txt"
    PINS_BASEDIR="$tmp/gd" replay_ok soft world --trace-of base --ref-id rec1 || return 1
    # replay.txt says whether the count was checked, and against what (r1 I1)
    local rp; rp="$PINS_STORE/world/soft/$(engine_sha)-replay-base-rec1/replay.txt"
    grep -qx 'frames-check demo1.dm2 against world.cfg (689)' "$rp" ||
        st_fail "a checked replay must say so with the count, got: $(grep frames-check "$rp")" || return 1
    printf '%s\n' 'hidpi 0' 'demo water.dm2' > "$PINS_STORE/world/base/rec1/settings.txt"
    PINS_BASEDIR="$tmp/gd" replay_ok soft world --trace-of base --ref-id rec1 --replace || return 1
    grep -qx 'frames-check unchecked: world.cfg names no count for water.dm2' "$rp" ||
        st_fail "a replay of a demo world.cfg has no count for must say it was not checked, got: $(grep frames-check "$rp")" || return 1
    # a record that names no demo: stderr gives its own count (r1 security N2)
    printf '%s\n' 'hidpi 0' > "$PINS_STORE/world/base/rec1/settings.txt"
    printf '%s\n\n' '794 frames, 0.4 seconds: 1985.0 fps' > "$PINS_STORE/world/base/rec1/timedemo.txt"
    rep=$( (PINS_BASEDIR="$tmp/gd" cmd_replay soft world --trace-of base --ref-id rec1 --replace) 2>&1 >/dev/null ) || { st_fail "a record that names no demo must replay: $rep"; return 1; }
    case $rep in *"the record world/base/rec1 names no demo (made before FIX48); its 794 rendered frames are not checked"*) ;; *) st_fail "an unchecked record must give its count on stderr, got: $rep"; return 1;; esac
    grep -qx 'frames-check unchecked: the record names no demo (made before FIX48)' "$rp" ||
        st_fail "a replay of a record that names no demo must say it was not checked, got: $(grep frames-check "$rp")" || return 1
    # a scenario with no count for the demo played: nothing checks it, and stderr says so
    mkdir -p "$tmp/scen"; local scen_dir="$tmp/scen"
    grep -v '^// frames ' "$root/scripts/pins/scenarios/world.cfg" > "$tmp/scen/world.cfg"
    rep=$( (PINS_BASEDIR="$tmp/gd" FAKE_FRAMES=1234 cmd_record base world --run 2) 2>&1 >/dev/null ) || { st_fail "a scenario with no frames line must record: $rep"; return 1; }
    case $rep in *"world.cfg names no rendered-frame count for demo1.dm2"*"1234 rendered frames are not checked"*) ;; *) st_fail "an unchecked count must be said on stderr, got: $rep"; return 1;; esac
    # a frames line that does not parse is an error, never skipped
    for line in '// frames demo1.dm2' '// frames demo1.dm2 0' '// frames demo1.dm2 68x' '//frames demo1.dm2 689' '// frames  demo1.dm2 689' '// frames ../x.dm2 689' \
            '// Frames demo1.dm2 689' '// FRAMES demo1.dm2 689' '// frames DEMO1.dm2 689' '// frames demo1.DM2 689' '// frames demo1.Cin 689'; do
        { printf '%s\n' '// a scenario' "$line"; cat "$tmp/scen/world.cfg"; } > "$tmp/scen/badx.cfg"
        rep=$( (cfg_expect "$tmp/scen/badx.cfg" frames demo1.dm2) 2>&1 ) && { st_fail "the frames line '$line' must be refused"; return 1; }
        case $rep in *"a frames line is '// frames <demo> <count>'"*) ;; *) st_fail "'$line' must be refused by name, got: $rep"; return 1;; esac
    done
    { printf '%s\n' '// frames demo1.dm2 689' '// frames demo1.dm2 690'; cat "$tmp/scen/world.cfg"; } > "$tmp/scen/badx.cfg"
    if (cfg_expect "$tmp/scen/badx.cfg" frames demo1.dm2) >/dev/null 2>&1; then st_fail "two frames lines for one demo must be refused"; return 1; fi
    [ "$(cfg_expect "$tmp/scen/badx.cfg" frames water.dm2)" = "" ] || st_fail "a demo with no line has no count" || return 1
    # a frames line below the header is refused, not skipped (r1 security N3, correctness N2)
    for line in '// frames demo1.dm2 689' '  // frames demo2.dm2 100' '// Frames demo1.dm2 689'; do
        { cat "$tmp/scen/world.cfg"; printf '%s\n' "$line"; } > "$tmp/scen/badx.cfg"
        rep=$( (cfg_expect "$tmp/scen/badx.cfg" frames demo1.dm2) 2>&1 ) && { st_fail "the frames line '$line' below the header must be refused"; return 1; }
        case $rep in *"a frames line belongs in the header comment"*) ;; *) st_fail "'$line' below the header must be refused by name, got: $rep"; return 1;; esac
    done
    rm -f "$tmp/scen/badx.cfg" "$tmp/scen/world.cfg"
}
st_log_line() { # FIX357: a run whose log lacks the text its scenario names fails, and says which
    mkdir -p "$tmp/scen"; local scen_dir="$tmp/scen" rep id d line
    local want='r_md5: models/a[b]*/tris.md2: MD5 loaded'
    { printf '%s\n' "// log-line $want"; cat "$root/scripts/pins/scenarios/world.cfg"; } > "$tmp/scen/world.cfg"
    # the line present, after a progress word and a carriage return as the engine prints it
    fake_engine "$tmp/fake-log" - 'printf "models\r%s: 12 vertices\n" "$FAKE_LOG"; exit 0'
    export PINS_BIN="$tmp/fake-log" PINS_BASEDIR="$tmp/gd"
    id=$(run_id world 1); d="$PINS_STORE/world/metal/$id"
    (FAKE_LOG=$want cmd_record metal world) >/dev/null 2>&1 || st_fail "a record whose log holds the line must pass" || return 1
    [ -f "$d/complete" ] || st_fail "the record must be complete" || return 1
    # missing, cut short, and a line the text would match only as a pattern: the same failure, naming both
    for line in '' 'r_md5: models/a[b]*/tris.md2: drawn as MD2' 'r_md5: models/ab/trisxmd2: MD5 loaded'; do
        rep=$( (FAKE_LOG=$line cmd_record metal world --run 2) 2>&1 ) && { st_fail "a record whose log holds only '$line' must fail"; return 1; }
        case $rep in *"pins: the engine logged no '$want', which world.cfg names (log-line)"*"the pin in $d-r2 is incomplete"*) ;;
            *) st_fail "the failure must name the scenario and the missing line, got: $rep"; return 1;; esac
        [ -f "$d-r2/incomplete" ] && [ ! -f "$d-r2/complete" ] || st_fail "the record must be left incomplete" || return 1
    done
    # compare: each side, and a side with no log
    (FAKE_LOG=$want cmd_record metal world --run 3) >/dev/null 2>&1 || st_fail "the third record must pass" || return 1
    (cmd_compare metal world --ref metal --ref-id "$id-r3") >/dev/null 2>&1 || st_fail "compare must pass when both logs hold the line" || return 1
    cp "$d/engine.log" "$tmp/log-ok"
    echo "other" > "$d/engine.log"
    rep=$( (cmd_compare metal world --ref metal --ref-id "$id-r3") 2>&1 ) && { st_fail "compare must fail on a candidate without the line"; return 1; }
    case $rep in *"the candidate $d logged no '$want', which world.cfg names"*) ;; *) st_fail "compare must name the candidate and the line, got: $rep"; return 1;; esac
    cp "$tmp/log-ok" "$d/engine.log"; rm "$d-r3/engine.log"
    rep=$( (cmd_compare metal world --ref metal --ref-id "$id-r3") 2>&1 ) && { st_fail "compare must fail on a reference without its log"; return 1; }
    case $rep in *"the reference $d-r3 has no engine.log"*) ;; *) st_fail "compare must name the reference and the log, got: $rep"; return 1;; esac
    # replay
    trace_fixture metal rec1
    (FAKE_LOG=$want cmd_replay metal world --ref-id rec1) >/dev/null 2>&1 || st_fail "a replay whose log holds the line must pass" || return 1
    rep=$( (FAKE_LOG='' cmd_replay metal world --ref-id rec1 --run 2) 2>&1 ) && { st_fail "a replay whose log lacks the line must fail"; return 1; }
    case $rep in *"the engine logged no '$want', which world.cfg names"*) ;; *) st_fail "the replay must name the line, got: $rep"; return 1;; esac
    # a line that does not parse is an error, never skipped, and stops the record before the engine
    for line in '// log-line' '// log-line ' '//log-line x' '// log-line  x' '// log-line x ' '// Log-Line x' $'// log-line x\ty'; do
        { printf '%s\n' "$line"; cat "$root/scripts/pins/scenarios/world.cfg"; } > "$tmp/scen/world.cfg"
        rep=$( (PINS_DRYRUN=1 cmd_record metal world) 2>&1 ) && { st_fail "the line '$line' must be refused"; return 1; }
        case $rep in *"a log-line line is '// log-line <text>'"*) ;; *) st_fail "'$line' must be refused by name, got: $rep"; return 1;; esac
    done
    { printf '%s\n' '// log-line x' '// log-line y'; cat "$root/scripts/pins/scenarios/world.cfg"; } > "$tmp/scen/world.cfg"
    rep=$( (cfg_expect "$tmp/scen/world.cfg" log-line) 2>&1 ) && { st_fail "two log-line lines must be refused"; return 1; }
    case $rep in *"two log-line lines"*) ;; *) st_fail "two lines must be refused by name, got: $rep"; return 1;; esac
    { cat "$root/scripts/pins/scenarios/world.cfg"; echo '// log-line x'; } > "$tmp/scen/world.cfg"
    rep=$( (cfg_expect "$tmp/scen/world.cfg" log-line) 2>&1 ) && { st_fail "a log-line line below the header must be refused"; return 1; }
    case $rep in *"a log-line line belongs in the header comment"*) ;; *) st_fail "a line below the header must be refused by name, got: $rep"; return 1;; esac
    # every scenario that asks for a feature with a fallback names the line of what drew, as feature_lines has it:
    # no line, a loader's line, the fallback's, the other Retro route's, and the line of an effect the scenario
    # does not turn on are each refused, whatever text the engine reads as on; a value it reads as off is free.
    # The table knows the three cvars it lists, and one effect's line is enough where several are on.
    # The number a text starts with is what strtod gives the engine, whatever follows it (FIX368)
    check_feature_lines "$root/scripts/pins/scenarios" >&2 || st_fail "a scenario names no line of the code that drew" || return 1
    rm -rf "$tmp/feat"; mkdir -p "$tmp/feat"
    local verdict sets one='ref_metal: retro: drawn in one pass, through framebuffer fetch' two='ref_metal: retro: drawn in two passes, through a scratch target'
    local md5='r_md5: models/monsters/soldier/tris.md2: drawn from its MD5' rs='render stage (r_rt_stage 1): the queries in the lighting resolve'
    while IFS='|' read -r verdict sets line; do
        { [ -z "$line" ] || printf '// log-line %s\n' "$line"; printf '%s\n' "$sets" | tr , '\n' | sed 's/^/set /'; } > "$tmp/feat/x.cfg"
        if check_feature_lines "$tmp/feat" > "$tmp/feat/out"; then rep=pass; else rep=refuse; fi
        [ "$rep" = "$verdict" ] || st_fail "the scenario '$sets' with the line '${line:-none}' must ${verdict}, got: $rep $(cat "$tmp/feat/out")" || return 1
        [ "$rep" = pass ] || grep -qF "x.cfg sets ${sets%%,*} and names no line" "$tmp/feat/out" || st_fail "the refusal must name the scenario and the cvar, got: $(cat "$tmp/feat/out")" || return 1
    done <<< "refuse|r_md5 1|
refuse|r_md5 1|r_md5: models/monsters/soldier/tris.md2: MD5 loaded
pass|r_md5 1|$md5
refuse|r_md5 2|
refuse|r_md5 1.0|
refuse|r_md5 01|
refuse|r_md5 0x1|
refuse|r_md5 0.5|
refuse|r_md5 -1|
refuse|r_md5 nan|
pass|r_md5 01|$md5
pass|r_md5 0|
pass|r_md5 0.0|
pass|r_md5 no|
refuse|r_md5 1abc|
refuse|r_md5 0x10|
refuse|r_md5 1e2|
refuse|r_md5 .5|
pass|r_md5 -0|
pass|r_md5 abc|
pass|r_md5 |
pass|r_md5 0abc|
pass|r_md5 0x|
pass|r_md5 x1|
refuse|r_md5 0x.8|
refuse|r_md5 infx|
refuse|r_md5 nano|
refuse|r_rt_stage 1e,r_rt_ao 1|
refuse|r_rt_stage 0x1p,r_rt_ao 1|
pass|r_rt_stage 0x.8,r_rt_ao 1|
pass|r_rt_stage 1e-1x,r_rt_ao 1|
refuse|r_presentation 2x|
pass|r_presentation 2e1x|
refuse|r_rt_stage 1,r_rt_water 1|
refuse|r_rt_stage 1,r_rt_water 1|ref_metal: rt water: compute dispatch (r_rt_stage 0)
pass|r_rt_stage 1,r_rt_water 1|ref_metal: rt water: $rs
refuse|r_rt_stage 1,r_rt_water 1|ref_metal: rt shadows: $rs
refuse|r_rt_stage 1,r_rt_water 1,r_rt_shadows 0|ref_metal: rt shadows: $rs
pass|r_rt_stage 1,r_rt_water 1,r_rt_shadows 01|ref_metal: rt shadows: $rs
refuse|r_rt_stage 1|ref_metal: rt sun: $rs
refuse|r_rt_stage 2,r_rt_ao 1|
refuse|r_rt_stage 0.99999999,r_rt_ao 1|
refuse|r_rt_stage 1,r_rt_ao inf|ref_metal: rt ao: $rs
refuse|r_rt_stage 1.0,r_rt_ao 1|
refuse|r_rt_stage 01,r_rt_ao 1|
pass|r_rt_stage 01,r_rt_ao 1|ref_metal: rt ao: $rs
pass|r_rt_stage 0,r_rt_ao 1|
pass|r_rt_stage 0.5,r_rt_ao 1|
pass|r_rt_stage inf,r_rt_ao 1|
refuse|r_presentation 2|
refuse|r_presentation 2|r_presentation: retro
refuse|r_presentation 2|$one
pass|r_presentation 2|$two
pass|r_presentation 2,r_retro_filter 0|$one
refuse|r_presentation 2,r_retro_filter 0|$two
refuse|r_presentation 2,r_retro_filter 1|$one
refuse|r_presentation 2,r_retro_filter 2|$one
pass|r_presentation 2,r_retro_filter 1|$two
pass|r_presentation 2,r_retro_filter \"\"|$one
refuse|r_presentation 2,r_retro_filter \"\"|$two
refuse|r_presentation 2.5|
refuse|r_presentation 02|
pass|r_presentation 1|
pass|r_presentation 3|"
    rm -f "$tmp/scen/world.cfg"
}
# the lines of the renderer, each as it is logged and caught by one row of
# fallback_lines, in the order of the rows; then lines a good run may hold
fallback_said='3 ref_metal: the MetalFX temporal scaler from 320x240 to 640x480 cannot be made; the view is stretched
3 ref_metal: r_metalfx 3 (temporal denoised) is not supported on this device, it reads 2 (temporal)
1 ref_metal: r_metalfx 3 (temporal denoised) runs without a ray-traced effect as 2 (temporal)
1 ref_metal: r_metalfx_interp 1 has no frame generation in this build, it reads 0
1 ref_metal: metalfx: a hit'"'"'s colour stays in the small view, where the denoiser spoils it: its pipeline was not built
1 ref_metal: presentation: ray traced: r_metalfx reads 0 (off): no MetalFX temporal scaler on this device
1 ref_metal: presentation: stock; r_presentation 4 reads 0: not in this build
1 ref_metal: r_rt_sun reads 0: no ray tracing on this device (no supportsRaytracing)
2 ref_metal: rt: no library; no acceleration structure is built
2 ref_metal: rt: maps/base1.bsp: the surface records do not cover the index buffer; no structure is built
1 ref_metal: rt: maps/base1.bsp: the structures could not be built
1 ref_metal: the region view'"'"'s pipeline cannot be made: a function is missing
2 ref_metal: the G-buffer'"'"'s pipelines cannot be made: a function is missing
1 ref_metal: rt direct: no pipeline; no direct light
1 ref_metal: rt direct: maps/base1.bsp: the lights cannot be uploaded; none
1 ref_metal: rt direct: maps/base1.bsp: the exposure fit'"'"'s line tests passed 9 node visits; exposure 1
1 ref_metal: rt models: no pipeline; models stay stock-lit
1 ref_metal: rt direct: no live returned light; the bounce stays
1 ref_metal: rt direct: no tone pass; r_rt_adapt and r_rt_live do nothing
1 ref_metal: rt direct: the view'"'"'s light cannot be measured; r_rt_adapt keeps its head room and its contrast, at a brightness of 1
1 ref_metal: rt ao: no pipeline; no ambient occlusion
2 ref_metal: rt shadows: no pipeline; the dynamic lights stay in the lightmaps
1 ref_metal: rt shadows: the surfaces do not map the index buffer; base axes only
1 ref_metal: rt shadows: the surfaces do not map the vertex buffer; the eye ray only
2 ref_metal: rt sun: no pipeline; no sun
1 ref_metal: rt sun: no pipelines for r_rt_sun_scale below 1; the sun is not traced
1 ref_metal: rt sun: r_rt_sun_angles "x" is not "pitch yaw" (0 to 90, 0 to 360); 45 90
2 ref_metal: rt water: no pipeline; no water reflections
1 ref_metal: rt water: maps/base1.bsp: no world-space shading (-1 images)
1 ref_metal: rt water: no kernel; r_rt_water_hits 1 refused, its hits shaded as 0'"'"'s
1 ref_metal: r_water_ripple is off: its pipeline was not built
1 ref_metal: r_bloom is off: its pipeline rm_fragment_bloom_first was not built
4 ref_metal: r_detail is off for textures/e1u1/metal2_1.wal: no memory
1 ref_metal: r_particle_soft is off: its pipeline was not built
1 ref_metal: r_refract is off: its pipelines were not built
2 ref_metal: r_burst is off: its pipeline was not built
1 ref_metal: r_screens is off: no memory for its picture
1 ref_metal: r_rt_screens: maps/base1.bsp: the screens'"'"' lights cannot be uploaded; none
1 ref_metal: r_rt_mood is off: its pipeline was not built
2 ref_metal: r_rt_caustics is off: the function is missing
1 ref_metal: r_rt_glass is off: the function is missing
1 ref_metal: r_rt_glass: the denoised scaler has no kernel for the glass: the signs in it may be tinted
2 ref_metal: rt air: cannot build its pipelines; no light in the air
1 ref_metal: rt dust: cannot build its pipelines; no dust in the air
1 ref_metal: r_skin_detail is off: its pipelines were not built: a function is missing
1 ref_metal: rt water: no reflection blur pipeline
1 ref_metal: rt water: cannot make the reflection blur'"'"'s 640x480 output
7 ref_metal: rt temporal: no sun denoise pipeline
4 ref_metal: rt temporal 640x480: the sun'"'"'s histories cannot be made
1 ref_metal: rt models: no temporal pipeline; model pixels are not accumulated
1 ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve; r_rt_temporal reads 0 for the shadows (no history on the render stage)
1 ref_metal: rt water: compute dispatch (r_rt_stage 1: the pass is not open)
1 ref_metal: rt water: no render-stage pass: the pass could not be bound; the compute dispatch runs
2 ref_metal: hdr: the rm_fragment_tone pipeline was not built; r_hdr is off
1 ref_metal: hdr: off: Retro is a 16-bit SDR look
1 ref_metal: cannot build the shot marks'"'"' pipelines, so none is drawn: a function is missing
1 ref_metal: r_msaa_samples is off for this view: r_hdr is on
1 ref_metal: r_msaa_samples 8: the GPU lacks that count, the 3D view has 4
1 ref_metal: r_msaa_samples 4: the GPU has no such count, the 3D view has 0
1 ref_metal: a pipeline of 4 samples was not built: a function is missing
1 r_md5: models/a/tris.md2: no room in the frame ring: drawn from its MD2, as every model without room on this map'
fallback_free='ref_metal: MetalFX supportsDevice: spatial yes, temporal no, temporal denoised no, frame interpolator no (r_metalfx_modes 3)
ref_metal: ray tracing: none (apple5: no supportsRaytracing); the ray-tracing effects read 0
ref_metal: ray tracing: none on this device: the effect scales do nothing
ref_metal: rt sun: fact2: sky 12 of 5000 square units (0.2 %), under 2 %: the pass is skipped; the sun at pitch 45 yaw 90 (r_rt_sun_angles)
ref_metal: rt sun: render stage (r_rt_stage 1): the queries in a fragment pass at the effect size
ref_metal: presentation: ray traced: r_metalfx reads 2 (temporal) where the internal size is below the output, r_metalfx_scale the user'"'"'s
ref_metal: rt temporal 640x480: 4915200 bytes allocated
ref_metal: the retro pass takes two passes for one: its rm_fragment_retro_fetch pipeline was not built
ref_metal: no alpha pass (its pipeline was not built): the window shows the frame'"'"'s own alpha
r_md5: models/a/tris.md2: drawn as MD2: no md5mesh: models/a/md5/tris.md5mesh'
# fallback_may: the messages that check_fallback_strings takes for such a line
# and that a run may hold, a row "<text>|<why>|<timing>", the start of the message as it
# stands in the source, from its prefix on; a quote at its end stands for the end of the literal (FIX373).
# <timing> is refuse or ok (FIX388): refuse for a line that says the GPU dropped or did not present a
# frame, which a pin accepts but a timed run of the bench refuses, since a frame time is then biased.
# The bench reads the refuse rows through "pins.sh timing-refusals", and a row with no verdict fails it.
fallback_may='ref_metal: retro: 3D layer drawn at |Retro draws without MetalFX and without anisotropy, and a scenario asks for Retro|ok
ref_metal: hdr: probe: no drawable was presented|about the window, which the command metal_hdr_probe reads, not the captured frame|ok
ref_metal: hdr: probe (%d, %d) of the drawable, %s: not read|the same|ok
ref_metal: hdr: off"|printed on a live change to r_hdr 0 or to Retro, which has its own line; float16 that failed has its own line|ok
ref_metal: hdr: on, shown at SDR: the display|about the display, not the captured frame, and printed on a live change only|ok
ref_metal: hdr: on, shown at SDR: this display|about the display, not the captured frame, and printed on a live change only|ok
ref_metal: cannot keep the module mapped|about the unloading of the library; everything is drawn|ok
ref_metal: the device floor (apple%d) is not checked in the simulator|about the GPU families; the renderer starts|ok
ref_metal: the Metal device supports no Apple GPU family from|the renderer does not start, so it draws no frame that could be taken for a good one|ok
r_md5: %s: drawn as MD2: |from the loader, for a model the view may not hold; the -md5 scenarios name the model they are for|ok
r_md5: %s: no %s: parts its MD2 hides are drawn|the same: the model is drawn from its MD5, without the file that hides its parts|ok
r_md5: %s: skin %s: no glow: |from the loader under r_md5_glow, for each skin without a glow picture that can be drawn, as most have none; the model is drawn as without the switch|ok
ref_metal: metal_stats: md5: %lu frames skinned, |counts, printed when they are 0 too|ok
ref_metal: metal_stats: %lu frames, |counts, printed when they are 0 too|ok
ref_metal: menu: %lu scenes drawn, |counts of metal_stats at the end, printed only when a menu held the view; a kept picture is no fallback|ok
ref_metal: rt: frame %lu: %lu instances|counts of r_rt_stats, printed when they are 0 too|ok
ref_metal: rt water: frame %lu: %lu pixels, |counts of r_rt_stats, printed when they are 0 too|ok
ref_metal: rt direct: %s: %ld lights uploaded (|counts, printed when they are 0 too; the map decides them, the same on every GPU|ok
ref_metal: rt direct: %s: %ld emissive faces uploaded (|counts, printed when they are 0 too; the map decides them, the same on every GPU|ok
ref_metal: rt-data: %s: lights |counts, printed when they are 0 too; the map decides them, the same on every GPU|ok
ref_metal: ray tracing: none (|each start on such a device prints it; an effect that was asked for has its own line|ok
ref_metal: ray tracing: none on this device: |each start on such a device prints it; an effect that was asked for has its own line|ok
ref_metal: presentation: ray traced (r_presentation %d): the lightmap off at the visible world surface|what r_presentation 3 asks for|ok
ref_metal: presentation: %s; r_presentation %s reads 0: %s|the format alone; fallback_lines holds the two reasons that fill it|ok
ref_metal: A/B: %.*s (%d settings overlaid, no cvar written|names the side of the A/B switch|ok
ref_metal: rt sun: scripts/rt/sun-angles.txt: %d bad lines|a fault of the table compiled in; it does not say that the line of this map is one of them|ok
ref_metal: a frame is still on the GPU after %d ms, not presented|about the window, not the captured frame|refuse
ref_metal: a command buffer failed|about the GPU, not about something a cvar turns on|refuse
ref_metal: the GPU still holds every frame slot after %ld ms, skipping a frame|about the GPU, not about something a cvar turns on|refuse
ref_metal: MTL_RETRO_TIME: this device samples no timestamps |a time that a developer asks for in the environment; it draws nothing|ok
ref_metal: MTL_RT_STAGE_FAIL takes all, shadows, ao, sun or water; |a test switch that a developer sets, told of a value it does not know; it leaves nothing out of the frame|ok
ref_metal: no alpha pass (|about the window, not the captured frame|ok
ref_metal: the retro pass %s: its %s pipeline was not built|the retro scenarios name the line of the pass that drew (feature_lines); retro-filter never uses the first pipeline|ok
ref_metal: metalfx: no denoised scaler input kernel|the line "the view is stretched" follows it|ok'
# fallback_timing: the text of each refuse row of fallback_may up to its first %, a line each, the
# fixed part that the bench looks for in a timed run's log (FIX388); fails, naming the row, for a row
# that is not <text>|<why>|refuse or ok, and for none that is refuse
fallback_timing() {
    printf '%s\n' "$fallback_may" | awk -F'|' '
        NF == 0 { next }
        NF != 3 || ($3 != "refuse" && $3 != "ok") { print "pins: fallback_may row \047" $1 "\047 does not end in |<why>|refuse or |<why>|ok, the timing verdict of the bench" > "/dev/stderr"; bad = 1; next }
        $3 == "refuse" { t = $1; sub(/%.*/, "", t); print t; n++ }
        END { if (!n) { print "pins: no row of fallback_may says refuse" > "/dev/stderr"; bad = 1 }; exit bad }'
}
# source_strings <dir>: the string literals of the C and Objective-C files under
# <dir>, one a line as <file>: "<text>", the escapes as they stand. Literals that
# the compiler joins are one: between them stand only blanks, comments, an @ or a
# macro, whose own text is left out. What stands in a comment is not a literal;
# what stands under #if 0 is one, since no preprocessor runs.
source_strings() {
    find "$1" -name '*.[cm]' -exec awk '
        function out() { if (f != "") print f ": \"" s "\""; f = s = "" }
        FNR == 1 { out(); c = 0; cut = "" }
        { l = cut $0; cut = ""
            if (sub(/\\$/, "", l)) { cut = l; next }
            while (l != "") {
                if (c) { if (!(p = index(l, "*/"))) break; l = substr(l, p + 2); c = 0; continue }
                if (!match(l, /"([^"\\]|\\.)*"|'"'([^'\\\\]|\\\\.)*'"'|\/\*|\/\//)) { if (l ~ /[^A-Za-z0-9_@ \t]/) out(); break }
                if (substr(l, 1, RSTART - 1) ~ /[^A-Za-z0-9_@ \t]/) out()
                t = substr(l, RSTART, RLENGTH); l = substr(l, RSTART + RLENGTH)
                if (t == "//") break
                if (t == "/*") c = 1; else if (t ~ /^"/) { f = FILENAME; sub(/.*\//, "", f); s = s substr(t, 2, length(t) - 2) } else out() } }
        END { out() }' {} +
}
# check_fallback_strings <strings>: each message of the renderer in <strings>, the
# output of source_strings, that says that something was not made or not drawn
# holds a text of fallback_lines or starts with one of fallback_may (FIX373).
# A message is a literal that holds "ref_metal: " or "r_md5: ", and it says so with one of the
# words below. An entry of fallback_may that starts no such message is refused,
# and so is one whose message holds a text of fallback_lines. Prints what is wrong.
check_fallback_strings() {
    rows=$fallback_lines may=$fallback_may awk '
        BEGIN { word = "(^|[^a-z])(no|not|none|nothing|cannot|[a-z]+n\047t|without|missing|off|only|stays?|instead|refused|failed|skipped|skipping|unavailable|unsupported|disabled|unable|ignored|dropped|fails|failure|never|falls back|left out|reads 0|drawn as)([^a-z]|$)"
            n = split(ENVIRON["rows"], row, "\n"); for (i = 1; i <= n; i++) row[i] = substr(row[i], index(row[i], "|") + 1)
            m = split(ENVIRON["may"], may, "\n"); for (i = 1; i <= m; i++) sub(/\|.*/, "", may[i]) }
        /(ref_metal|r_md5): / {
            l = tolower(substr($0, index($0, ": ") + 2)); gsub(/\\./, " ", l)
            if (l !~ word) next
            r = ""; a = 0
            for (i = 1; i <= n; i++) if (index($0, row[i])) r = row[i]
            for (i = 1; i <= m; i++) if (index($0, ": \"" may[i])) { a = used[i] = 1
                if (r != "") { print "pins: fallback_may names \047" may[i] "\047, but the row \047" r "\047 of fallback_lines catches " $0; bad = 1 } }
            if (r == "" && !a) { print "pins: " $0 " says that something was not made or not drawn, and holds no text of fallback_lines and starts with none of fallback_may"; bad = 1 } }
        END { for (i = 1; i <= m; i++) if (!used[i]) { print "pins: fallback_may names \047" may[i] "\047, which starts no such message of the renderer"; bad = 1 }
            exit bad }' "$1"
}
st_fallback_line() { # FIX365: a run whose log says that something was not drawn fails, whatever its scenario names
    mkdir -p "$tmp/scen"; local scen_dir="$tmp/scen" rep id d line row n=0 reason prints found
    cp "$root/scripts/pins/scenarios/world.cfg" "$tmp/scen/world.cfg"
    source_strings "$root/src/client/refresh/metal" > "$tmp/strings" || st_fail "cannot read the renderer's source" || return 1
    fake_engine "$tmp/fake-log" - 'printf "models\r%b\n" "$FAKE_LOG"; exit 0'
    export PINS_BIN="$tmp/fake-log" PINS_BASEDIR="$tmp/gd"
    local s='ref_metal: the MetalFX temporal scaler from 320x240 to 640x480 cannot be made; the view is stretched'
    # each line is caught by the row in its place, whose text the renderer prints as often as the list says; a good run's lines by none
    while IFS= read -r row <&3; do
        read -r prints line <&4 || { st_fail "the row '$row' has no line here"; return 1; }
        printf 'other\n%s\nother\n' "$line" > "$tmp/log"
        [ "$(said_fallback "$tmp/log" "")" = "$row" ] || { st_fail "'$line' must be caught by the row '$row', got '$(said_fallback "$tmp/log" "")'"; return 1; }
        [ -z "$(said_fallback "$tmp/log" "$line")" ] || { st_fail "'$line' must pass when the scenario names it"; return 1; }
        found=$(grep -cF -e "${row#*|}" "$tmp/strings")
        [ "$found" = "$prints" ] || { st_fail "the renderer's source holds '${row#*|}' in $found strings, fallback_said says $prints: a print was reworded, added or removed"; return 1; }
        n=$((n+1))
    done 3<<< "$fallback_lines" 4<<< "$fallback_said"
    [ "$n" -eq "$(printf '%s\n' "$fallback_said" | wc -l)" ] || st_fail "a line has no row: $n rows" || return 1
    # and back: each message of the renderer that says so has a row or an entry of fallback_may (FIX373)
    check_fallback_strings "$tmp/strings" >&2 || st_fail "a message of the renderer is in neither table, or an entry of fallback_may is wrong" || return 1
    # every row has a timing verdict, and the refuse rows are the three GPU lines the bench refuses (FIX388)
    rep=$(fallback_timing 2>&1) || st_fail "a row of fallback_may has no timing verdict: $rep" || return 1
    [ "$rep" = "ref_metal: a frame is still on the GPU after 
ref_metal: a command buffer failed
ref_metal: the GPU still holds every frame slot after " ] || st_fail "the refuse rows must be the three GPU lines, got: $rep" || return 1
    rep=$(fallback_may="$fallback_may"$'\n''ref_metal: a frame is lost|about the GPU' fallback_timing 2>&1 >/dev/null) && { st_fail "a row of fallback_may with no timing verdict must be refused"; return 1; }
    [ "$rep" = "pins: fallback_may row 'ref_metal: a frame is lost' does not end in |<why>|refuse or |<why>|ok, the timing verdict of the bench" ] || st_fail "the refusal must name the row, got: $rep" || return 1
    mkdir -p "$tmp/gi"
    cat > "$tmp/gi/gi.m" <<'EOF'
f("ref_metal: rt gi: no pipeline; no bounce light\n"); // "ref_metal: rt gi: no line comment"
#define M @"ref_metal: rt gi: " /* "no" */ FMT \
  @"no pipeline; no bounce light\n", "ref_metal: rt gi: 1 bounce"
f("ref_metal: rt gi: the bounce light: its pipeline is\nmissing"); /* f("ref_metal: rt gi: no
  block comment"); */
#if 0
f("ref_metal: rt gi: the bounce wasn't made");
#endif
p("ref_metal: rt gi: no sky",
  "ref_metal: no alpha pass (its pipeline was not built)");
f("ref_metal: rt sun: a command buffer failed; the sun is left out of this view");
f("ref_metal: rt ao: the trace is not ready, skipping a frame of it");
f(x ? "ref_metal: rt gi: " : "no reason");
EOF
    source_strings "$tmp/gi" > "$tmp/gi.strings"; cat "$tmp/strings" "$tmp/gi.strings" > "$tmp/both"
    rep=$(check_fallback_strings "$tmp/both") && { st_fail "a new message in neither table must be refused"; return 1; }
    line=' says that something was not made or not drawn, and holds no text of fallback_lines and starts with none of fallback_may'
    d='pins: gi.m: "ref_metal: rt gi: '
    [ "$rep" = "${d}no pipeline; no bounce light\\n\"$line
${d}no pipeline; no bounce light\\n\"$line
${d}the bounce light: its pipeline is\\nmissing\"$line
${d}the bounce wasn't made\"$line
${d}no sky\"$line
${d/gi: /sun: }a command buffer failed; the sun is left out of this view\"$line
${d/gi: /ao: }the trace is not ready, skipping a frame of it\"$line" ] || st_fail "the refusal must name the seven new messages, whole and joined, and no other, got: $rep" || return 1
    rep=$(fallback_may="$fallback_may"$'\n''a command buffer failed|x'; check_fallback_strings "$tmp/strings") && { st_fail "an entry of fallback_may that starts no message must be refused"; return 1; }
    [ "$rep" = "pins: fallback_may names 'a command buffer failed', which starts no such message of the renderer" ] || st_fail "the refusal must name the entry that starts no message, got: $rep" || return 1
    rep=$(fallback_may="$fallback_may"$'\n''ref_metal: rt ao: %s; no|x'; check_fallback_strings "$tmp/strings") && { st_fail "an entry of fallback_may that a row catches must be refused"; return 1; }
    case $rep in "pins: fallback_may names 'ref_metal: rt ao: %s; no', but the row 'no ambient occlusion' of fallback_lines catches rm_rtaoscene.c: "*) ;; *) st_fail "the refusal must name the entry and the row, got: $rep"; return 1;; esac
    # each word, in capitals, is taken, and inside a longer word it is not
    printf '%s\n' no not none nothing cannot without missing off only stay stays instead refused failed skipped skipping unavailable \
        unsupported disabled unable ignored dropped fails failure never 'falls back' 'left out' 'reads 0' 'drawn as' > "$tmp/words"
    awk '{ print "gi.m: \"ref_metal: a " toupper($0) "\""; print "gi.m: \"ref_metal: a x" $0 " " $0 "x\"" }' "$tmp/words" > "$tmp/both"
    rep=$(fallback_may=; check_fallback_strings "$tmp/both")
    [ "$rep" = "$(tr a-z A-Z < "$tmp/words" | sed "s/.*/pins: gi.m: \"ref_metal: a &\"$line/")" ] || st_fail "each word must be taken, and only as a word, got: $rep" || return 1
    printf '%s\n' "$fallback_free" > "$tmp/log"
    rep=$(said_fallback "$tmp/log" "")
    [ -z "$rep" ] || st_fail "a good run's lines must pass, caught by '$rep'" || return 1
    # a stderr line, or two, inside the console line; and no line made of two that only follow each other
    printf 'x\rref_metal: cannot be made; the view is strref_metal: rt ao 1x1: 2 bytes allocated\nref_metal: more\netched\n' > "$tmp/log"
    [ -n "$(said_fallback "$tmp/log" "")" ] || st_fail "a line cut in two by stderr lines must be caught" || return 1
    printf 'the view is \nstretched\nthe view is ref_metal: a\nb\nstretched\n' > "$tmp/log"
    [ -z "$(said_fallback "$tmp/log" "")" ] || st_fail "lines that only follow each other must pass" || return 1
    # the scenario's own text hides nothing else on its line, and a part of the fallback's text is no declaration
    printf '%s%s\n' 'own text' "$s" > "$tmp/log"
    [ -n "$(said_fallback "$tmp/log" "own text")" ] && [ -n "$(said_fallback "$tmp/log" "the view is")" ] ||
        st_fail "a fallback beside the scenario's text must be caught" || return 1
    line='ref_metal: r_metalfx 3 (temporal denoised) runs without a ray-traced effect as 2 (temporal)'
    printf '%s%s\n' "$line" "$s" > "$tmp/log"
    [ "$(said_fallback "$tmp/log" "$line")" = "$(head -n 1 <<< "$fallback_lines")" ] || st_fail "another fallback beside the one the scenario names must be caught" || return 1
    # judge-log (FIX372): the scenario is the file given; each named line passes where it is, alone or not, and nothing else does
    set -- 'rt ao: compute dispatch (r_rt_stage 1: a' 'rt sun: compute dispatch (r_rt_stage 1: b'
    printf 'ref_metal: %s)\nref_metal: %s)\n' "$@" > "$tmp/log"; echo '// log-line own text' > "$tmp/scen/own.cfg"
    for n in "0|world|the log is accepted|$1|$2|no such line" "3|world|the engine logged 'compute dispatch (r_rt_stage 1:'|$1" "3|world|the engine logged 'comp|$2" \
        "3|own|the engine logged no 'own text'|$1|$2" "1|none|not a readable file"; do
        IFS='|' read -r -a line <<< "$n"; d=0
        rep=$( (cmd_judge_log "$tmp/scen/${line[1]}.cfg" "$tmp/log" "${line[@]:3}") 2>&1 ) || d=$?
        case "$d $rep" in "${line[0]} pins: "*"${line[2]}"*) ;; *) st_fail "judge-log must give ${line[0]}, '${line[2]}', got: $d $rep"; return 1;; esac
    done
    # record, replay and both sides of compare
    id=$(run_id world 1); d="$PINS_STORE/world/metal/$id"
    for n in 1 2; do (FAKE_LOG=fine cmd_record metal world --run $n) >/dev/null 2>&1 || st_fail "a run that says nothing must pass" || return 1; done
    rep=$( (FAKE_LOG=$s cmd_record metal world --run 3) 2>&1 ) && { st_fail "a record whose log says that the view is stretched must fail"; return 1; }
    case $rep in *"pins: the engine logged 'the view is stretched' (r_metalfx r_metalfx_scale): something world.cfg asks for"*) ;;
        *) st_fail "the failure must name the text, the cvars and the scenario, got: $rep"; return 1;; esac
    [ -f "$d-r3/incomplete" ] && [ ! -f "$d-r3/complete" ] || st_fail "the record must be left incomplete" || return 1
    (cmd_compare metal world --ref metal --ref-id "$id-r2") >/dev/null 2>&1 || st_fail "compare must pass on two such runs" || return 1
    for n in "$d" "$d-r2"; do
        cp "$n/engine.log" "$tmp/log-ok"; echo "$s" >> "$n/engine.log"
        rep=$( (cmd_compare metal world --ref metal --ref-id "$id-r2") 2>&1 ) && { st_fail "compare must refuse a side that says so: $n"; return 1; }
        case $rep in *" $n logged 'the view is stretched'"*) ;; *) st_fail "compare must name the side $n, got: $rep"; return 1;; esac
        rm "$n/engine.log"
        rep=$( (cmd_compare metal world --ref metal --ref-id "$id-r2") 2>&1 ) && { st_fail "compare must refuse a side without its log: $n"; return 1; }
        case $rep in *" $n has no engine.log"*) ;; *) st_fail "compare must name the side without a log, got: $rep"; return 1;; esac
        cp "$tmp/log-ok" "$n/engine.log"
    done
    trace_fixture metal rec1
    rep=$( (FAKE_LOG=$s cmd_replay metal world --ref-id rec1) 2>&1 ) && { st_fail "a replay whose log says so must fail"; return 1; }
    case $rep in *"the engine logged 'the view is stretched'"*) ;; *) st_fail "the replay must name the text, got: $rep"; return 1;; esac
    # the scenarios that are for a fallback name its line; a cvar that is in no table is refused, whichever it is
    for n in "world-metalfx3|r_metalfx" "world-metalfx-interp|r_metalfx_interp"; do
        line=$(cfg_expect "$root/scripts/pins/scenarios/${n%|*}.cfg" log-line); printf '%s\n' "$line" > "$tmp/log"
        case $(said_fallback "$tmp/log" "") in "${n#*|}|"?*) ;; *) st_fail "${n%|*}.cfg must name its fallback, got '$line'"; return 1;; esac
    done
    check_fallback_cvars "$root/scripts/pins/scenarios" >&2 || st_fail "a cvar of a scenario is in no table, or in two" || return 1
    rm -rf "$tmp/feat"; mkdir -p "$tmp/feat"; cp "$root"/scripts/pins/scenarios/*.cfg "$tmp/feat/"
    echo "set r_vsync 1" >> "$tmp/feat/world.cfg"
    rep=$(check_fallback_cvars "$tmp/feat") && { st_fail "a renderer's cvar in no table must be refused"; return 1; }
    case $rep in *"a scenario sets r_vsync, a renderer's cvar with no line"*) ;; *) st_fail "the refusal must name the cvar, got: $rep"; return 1;; esac
    rep=$(root="$tmp/none"; check_fallback_cvars "$tmp/feat" 2>/dev/null) && { st_fail "a source that cannot be searched must be refused"; return 1; }
    case $rep in *"cannot search the renderers' source for r_vsync"*) ;; *) st_fail "the refusal must say that the source cannot be searched, got: $rep"; return 1;; esac
    cp "$root/scripts/pins/scenarios/world.cfg" "$tmp/feat/"; rm "$tmp/feat"/rt-water*.cfg
    rep=$(check_fallback_cvars "$tmp/feat") && { st_fail "a no_fallback cvar that no scenario sets must be refused"; return 1; }
    case $rep in *"no_fallback names r_rt_water_normal, which no scenario sets"*) ;; *) st_fail "the refusal must name the cvar no scenario sets, got: $rep"; return 1;; esac
    local no_fallback="$no_fallback"$'\n''r_md5|x'
    rep=$(check_fallback_cvars "$root/scripts/pins/scenarios") && { st_fail "a cvar in two tables must be refused"; return 1; }
    [ "$rep" = "pins: r_md5 is in no_fallback and has a line too" ] || st_fail "the refusal must name the cvar in both, got: $rep" || return 1
    rm -f "$tmp/scen/world.cfg"
}
st_timeout() { # C-I2c: fake-hang exits 0 on TERM, like the engine; only the timeout flag can fail the record
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-hang" PINS_TIMEOUT=2 cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when the engine hangs until PINS_TIMEOUT"; return 1; fi
}
st_frame_failed() { # R3-N3: a failed frame write is a FAILED manifest line; record must not complete
    fake_engine "$tmp/fake-failed" - 'echo "FAILED $s-000001.tga" >> "$d/manifest.txt"; exit 0'
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-failed" cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when manifest.txt holds a FAILED line"; return 1; fi
    local fid; fid=$(PINS_BIN="$tmp/fake-failed" run_id world 1)
    [ ! -f "$PINS_STORE/world/base/$fid/complete" ] && grep -q 'FAILED' "$PINS_STORE/world/base/$fid/incomplete" || st_fail "the pin must be marked incomplete, naming the failed frame" || return 1
    # the manifest itself unwritable: the frame exists but no line was appended
    fake_engine "$tmp/fake-nomanifest" - 'rm -f "$d/manifest.txt"; exit 0'
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-nomanifest" cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when the manifest is missing"; return 1; fi
    # a frame of two where the manifest line of the first is missing: the counts disagree
    fake_engine "$tmp/fake-shifted" - 'cp "$d/$s-000000.tga" "$d/$s-000001.tga"; exit 0'
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-shifted" cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when a frame has no manifest line"; return 1; fi
}
st_list() { # R3-N2: the store path is data, whatever characters it holds
    local d="$tmp/s|a&b"; mkdir -p "$d/world/base/x"; touch "$d/world/base/x/a.tga" "$d/world/base/x/b.tga"
    local rep; rep=$(PINS_STORE="$d" cmd_list 2>&1) || st_fail "list must work with a store path holding | and &: $rep" || return 1
    case $rep in *"2 world/base/x"*) ;; *) st_fail "list must count the frames under the store: $rep"; return 1;; esac
}
st_fallback() { # C-B2
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-other" cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when the frames were rendered by another renderer"; return 1; fi
}
st_names() { # C-I4
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record ../evil world) >/dev/null 2>&1; then st_fail "a renderer with .. must be refused"; return 1; fi
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base ../world) >/dev/null 2>&1; then st_fail "a scenario with .. must be refused"; return 1; fi
    if (cmd_compare 'a/b' world) >/dev/null 2>&1; then st_fail "compare must refuse a renderer with a slash"; return 1; fi
    if (cmd_compare -x world) >/dev/null 2>&1; then st_fail "a leading - must be refused"; return 1; fi
    (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-ok" cmd_record base-two world) >/dev/null 2>&1 || st_fail "renderer base-two must be accepted" || return 1
    fixture base ref "$tmp/a.tga"; fixture base-two "$cid" "$tmp/a.tga"
    (cmd_compare base-two world --ref base) >/dev/null 2>&1 || st_fail "compare base-two world --ref base must parse and pass" || return 1
    (check_name scenario rt-ao) || st_fail "scenario rt-ao must be accepted" || return 1
    if (check_name scenario World) >/dev/null 2>&1; then st_fail "an upper-case name must be refused"; return 1; fi
}
st_cmdline() { # C-I5: what the engine's command line cannot carry is refused
    local p
    for p in "$tmp/a b" "$tmp/a;quit" "$tmp/a\"b" "$tmp/a+quit" "$tmp/a\$b"; do
        if (PINS_STORE="$p" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "store path '$p' must be refused"; return 1; fi
    done
    if (PINS_STORE="$tmp/x/../y" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "store path with .. must be refused"; return 1; fi
    if (PINS_BASEDIR="$tmp/g+quit" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_BASEDIR with + must be refused"; return 1; fi
    if (PINS_DEMO='demo1.dm2;quit' PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_DEMO with ; must be refused"; return 1; fi
    if (PINS_EVERY=x PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_EVERY=x must be refused"; return 1; fi
    (PINS_STORE="$tmp/ok.dir/s-1_2" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1 || st_fail "a plain store path must be accepted" || return 1
}
st_thresholds() { # C-N1
    fixture base ref "$tmp/a.tga"; fixture metal "$cid" "$tmp/a.tga"
    local t
    for t in abc -1 1e3 '' 0.1.2 0x1; do
        if (cmd_compare metal world --ref base --threshold "$t") >/dev/null 2>&1; then st_fail "--threshold '$t' must be refused"; return 1; fi
        if (cmd_compare metal world --ref base --bad-threshold "$t") >/dev/null 2>&1; then st_fail "--bad-threshold '$t' must be refused"; return 1; fi
    done
    for t in 0 0.02 1 .5 2.; do
        (cmd_compare metal world --ref base --threshold "$t" --bad-threshold "$t") >/dev/null 2>&1 || st_fail "threshold '$t' must be accepted" || return 1
    done
}
st_scenarios() {
    # every scenario: timedemo on, no demo line of its own (the driver adds
    # +demomap), and every cvar it sets exists in this source tree
    local s name
    for s in "$scen_dir"/*.cfg; do
        grep -q '^set timedemo 1$' "$s" || st_fail "$(basename "$s") lacks 'set timedemo 1'" || return 1
        if grep -q -E '^(demo|demomap) ' "$s"; then st_fail "$(basename "$s") names a demo; the driver adds +demomap"; return 1; fi
        if grep -v -E '^(//|$)' "$s" | grep -q -v -E '^set [a-z0-9_]+ [A-Za-z0-9_.-]+$'; then st_fail "$(basename "$s") has a line that is not 'set <cvar> <value>'"; return 1; fi
        for name in $(sed -n 's/^set \([a-z0-9_]*\) .*/\1/p' "$s"); do
            grep -rqF "\"$name\"" "$root/src" || st_fail "$(basename "$s") sets $name, which is not a cvar in src/" || return 1
        done
    done
    # the commands, cvars and pin arguments the driver itself passes exist in this tree
    grep -qF 'Cmd_AddLocalCommand("demomap"' "$root/src/server/sv_cmd.c" || st_fail "demomap is not a command in src/server/sv_cmd.c" || return 1
    for name in vid_renderer vid_fullscreen r_mode r_customwidth r_customheight s_initsound vid_highdpiaware; do
        grep -rqF "\"$name\"" "$root/src" || st_fail "the driver sets $name, which is not a cvar in src/" || return 1
    done
    for name in pins_dir pins_scenario pins_capture pins_record pins_seed; do
        grep -qF "\"$name\"" "$root/src/client/cl_pins.c" || st_fail "the driver passes $name, which CL_PinsLatch in src/client/cl_pins.c does not read" || return 1
    done
    local line; line=$(PINS_DRYRUN=1 cmd_record base world)
    for name in '-portable' '+set r_customwidth 640' '+set pins_capture 30' '+set pins_record trace.q2r' '+set cl_entities 0' '+set timedemo 1' '+demomap demo1.dm2'; do
        case $line in *"$name"*) ;; *) st_fail "record command line lacks: $name"; return 1;; esac
    done
    # the trace lands in the pin directory beside the frames, and PINS_TRACE=0 records none
    case $line in *"+set pins_dir $PINS_STORE/world/base/"*" +set pins_record trace.q2r +demomap "*) ;; *) st_fail "the trace must be pins_record inside pins_dir: $line"; return 1;; esac
    line=$(PINS_TRACE=0 PINS_DRYRUN=1 cmd_record base world)
    case $line in *pins_record*) st_fail "PINS_TRACE=0 must not pass pins_record"; return 1;; esac
    # PINS_SEED passes pins_seed beside pins_record, and is part of the pin id
    case $(PINS_SEED=42 PINS_DRYRUN=1 cmd_record base world) in *"+set pins_record trace.q2r +set pins_seed 42 +demomap "*) ;;
        *) st_fail "PINS_SEED=42 must pass pins_seed 42 after pins_record"; return 1;; esac
    case $line in *pins_seed*) st_fail "pins_seed passed without PINS_SEED"; return 1;; esac
    [ "$(scenario_hash world)" != "$(PINS_SEED=42 scenario_hash world)" ] || st_fail "PINS_SEED must change the pin id" || return 1
    [ "$(PINS_SEED=1 scenario_hash world)" != "$(PINS_SEED=2 scenario_hash world)" ] || st_fail "two seeds must have two pin ids" || return 1
    local sd
    for sd in x -1 1234567890 '1 2' '4;quit' 01 00 007; do
        if (PINS_SEED="$sd" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_SEED='$sd' must be refused"; return 1; fi
    done
    if (PINS_SEED=1 PINS_TRACE=0 PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_SEED with PINS_TRACE=0 must be refused"; return 1; fi
    [ "$(HOME=/h/x PINS_STORE= store)" = "/h/x/.quake2-pins" ] || st_fail "store default must be \$HOME/.quake2-pins, whatever .claude/maxine-agents.json holds" || return 1
}

st_argcount() { # R3-B1: the engine refuses an argv longer than MAX_NUM_ARGVS (src/common/argproc.c)
    local limit s line n worst=0 d
    limit=$(sed -n 's/^#define MAX_NUM_ARGVS \([0-9]*\).*/\1/p' "$root/src/common/argproc.c")
    case $limit in ''|*[!0-9]*) st_fail "cannot read MAX_NUM_ARGVS from src/common/argproc.c"; return 1;; esac
    for s in "$scen_dir"/*.cfg; do
        d=demo1.dm2; [ "$(basename "$s" .cfg)" != cinematic ] || d=idlog.cin
        # seeded, as tests/check-scenario-parsers.sh counts it (t_argcount, which compares the two): the most the driver adds
        line=$(PINS_SEED=1 PINS_DEMO=$d PINS_BASEDIR="$tmp/gd" PINS_DRYRUN=1 cmd_record metal "$(basename "$s" .cfg)") || st_fail "dry run failed for $(basename "$s")" || return 1
        set -f; set -- $line; set +f
        n=$#   # the binary is argv[0], the rest are the arguments
        # a dry run that prints nothing counts 0 and would pass the limit: a real record line is never this short
        [ "$n" -ge 10 ] || st_fail "$(basename "$s"): the dry run printed $n words, fewer than the 10 of any real record line" || return 1
        echo "       argc-count $(basename "$s" .cfg) $n"
        [ "$n" -gt "$worst" ] && worst=$n
        [ "$n" -le "$limit" ] || st_fail "$(basename "$s"): the engine command line has $n words, MAX_NUM_ARGVS is $limit" || return 1
    done
    echo "       argc: worst scenario $worst of $limit, headroom $((limit - worst))"
}

st_scenario_lines() { # TASK39 (b, c): only "set <cvar> <value>", never a driver-owned cvar
    mkdir -p "$tmp/scen"; local scen_dir="$tmp/scen" bad
    printf '%s\n' '// ok' 'set timedemo 1' 'set cl_gun 0' > "$tmp/scen/good.cfg"
    local line; line=$(PINS_DRYRUN=1 cmd_record base good) || st_fail "a plain scenario must pass" || return 1
    case $line in *"+set cl_gun 0 "*"+set pins_dir "*"+set pins_capture 30 +set pins_record trace.q2r +demomap demo1.dm2") ;; *) st_fail "the driver's own arguments must follow the scenario's: $line"; return 1;; esac
    printf '%s\n' 'set timedemo 1' 'set cl_gun -1' 'set cl_gun -0.5' 'set cl_gun -.5' > "$tmp/scen/neg.cfg"
    PINS_DRYRUN=1 cmd_record base neg >/dev/null || st_fail "negative numbers must be accepted" || return 1
    # TASK382: Metal is recorded without the effects that it has on by default, ahead of the scenario's lines, which win
    local look='+set r_pixel_dlights 0 +set r_particle_fade 0 +set r_water_ripple 0'
    case $(PINS_DRYRUN=1 cmd_record metal good) in *" -portable $look +set timedemo 1 +set cl_gun 0 +set vid_renderer metal "*) ;; *) st_fail "metal must be recorded with the original look"; return 1;; esac
    case $line in *r_pixel_dlights*|*r_particle_fade*|*r_water_ripple*) st_fail "another renderer has none of the settings: $line"; return 1;; esac
    # the cases every reader of the format is held to (tests/check-scenario-parsers.sh)
    local cases="$root/scripts/pins/scenario-cases.txt" c verdict nr=0 na=0
    [ -f "$cases" ] || st_fail "no $cases" || return 1
    while IFS= read -r c || [ -n "$c" ]; do
        case $c in ''|'#'*) continue;; refuse$'\t'*) verdict=refuse;; accept$'\t'*) verdict=accept;; *) st_fail "scenario-cases.txt: not '<refuse|accept><tab><line>': $c"; return 1;; esac
        printf '%s\n' 'set timedemo 1' "${c#*$'\t'}" > "$tmp/scen/case.cfg"
        if [ "$verdict" = refuse ]; then
            nr=$((nr+1))
            if (PINS_DRYRUN=1 cmd_record base case) >/dev/null 2>&1; then st_fail "scenario line '${c#*$'\t'}' must be refused"; return 1; fi
        else
            na=$((na+1))
            (PINS_DRYRUN=1 cmd_record base case) >/dev/null 2>&1 || st_fail "scenario line '${c#*$'\t'}' must be accepted" || return 1
        fi
    done < "$cases"
    [ "$nr" -ge 30 ] && [ "$na" -ge 1 ] || st_fail "scenario-cases.txt holds $nr refuse and $na accept cases, too few" || return 1
    # scenario-args, the reader the other harness scripts call, says the same
    [ "$(PINS_DRYRUN=1 cmd_record base good | sed 's/.* -portable //; s/ +set vid_renderer .*//')" = "+set timedemo 1 +set cl_gun 0" ] ||
        st_fail "record must pass on the scenario's own lines" || return 1
    [ "$(scenario_sets "$tmp/scen/good.cfg" good)" = "timedemo 1
cl_gun 0" ] || st_fail "scenario_sets must print '<cvar> <value>' a line" || return 1
    if (scenario_sets "$tmp/scen/no-such.cfg" x) >/dev/null 2>&1; then st_fail "a scenario that cannot be read must be refused"; return 1; fi
}
st_store_place() { # TASK39 (d): the store is never inside this repository or another work tree
    if (PINS_STORE="$root/pins-store" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "a store inside the repository must be refused"; return 1; fi
    if (PINS_STORE="$root" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "the repository itself must be refused as the store"; return 1; fi
    ln -s "$root/scripts" "$tmp/into-repo"
    if (PINS_STORE="$tmp/into-repo/x" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "a store reached through a link into the repository must be refused"; return 1; fi
    local rep; rep=$( (PINS_STORE="$root/pins-store" cmd_compare metal world --ref base) 2>&1 ) && { st_fail "compare must refuse a store inside the repository"; return 1; }
    case $rep in *"inside this repository"*|*"inside a git work tree"*) ;; *) st_fail "compare must refuse the store for its place, got: $rep"; return 1;; esac
    mkdir -p "$tmp/lnkstore"; ln -s "$root/newstore" "$tmp/lnkstore/dangling"
    rep=$( (PINS_STORE="$tmp/lnkstore/dangling" PINS_DRYRUN=1 cmd_record base world) 2>&1 ) && { st_fail "a store that is a dangling link must be refused"; return 1; }
    case $rep in *dangling*) ;; *) st_fail "the dangling link must be named, got: $rep"; return 1;; esac
    mkdir -p "$tmp/subst"; ln -s "$root/scripts" "$tmp/subst/world"
    rep=$( (PINS_STORE="$tmp/subst" PINS_DRYRUN=1 cmd_record soft world) 2>&1 ) && { st_fail "a scenario directory linked into the repository must be refused"; return 1; }
    case $rep in *"inside this repository"*) ;; *) st_fail "the linked scenario directory must be refused for its place, got: $rep"; return 1;; esac
    mkdir -p "$tmp/subst2/world"; ln -s "$root/scripts" "$tmp/subst2/world/soft"
    (PINS_STORE="$tmp/subst2" PINS_DRYRUN=1 cmd_record soft world) >/dev/null 2>&1 && { st_fail "a renderer directory linked into the repository must be refused"; return 1; }
    if command -v git >/dev/null 2>&1; then
        git init -q "$tmp/other-repo"
        git -C "$tmp/other-repo" config maintenance.auto false
        if (PINS_STORE="$tmp/other-repo/a/b" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "a store inside another git work tree must be refused"; return 1; fi
    fi
    (PINS_STORE="$tmp/not-yet/made" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1 || st_fail "a store outside any repository must be accepted" || return 1
}
st_fast_fail() { # TASK39 (f): an engine that exits non-zero at once (a demo it cannot open) fails the record at once
    local t0=$SECONDS
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-drop" PINS_TIMEOUT=60 cmd_record base world) >/dev/null 2>&1; then st_fail "record must fail when the engine exits 1"; return 1; fi
    [ $((SECONDS - t0)) -lt 10 ] || st_fail "record must not wait for PINS_TIMEOUT when the engine exits at once" || return 1
    grep -q 'status 1' "$PINS_STORE/world/base/$(PINS_BIN="$tmp/fake-drop" run_id world 1)/incomplete" || st_fail "the reason must name the exit status" || return 1
}
st_demo_name() { # TASK39 (g): PINS_DEMO is a demo file name the engine keeps
    local d
    for d in -x.dm2 -demo1.dm2 .hidden.dm2 a/demo1.dm2 ../demo1.dm2 demo1 demo1.dm2x 'demo 1.dm2' 'x..dm2' .dm2 \
        .cin -idlog.cin video/idlog.cin ../idlog.cin idlog.cinx 'x..cin' idlog.pcx 'idlog.cin;quit'; do
        if (PINS_DEMO="$d" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_DEMO '$d' must be refused"; return 1; fi
    done
    for d in demo2.dm2 my_demo-1.dm2 X.dm2; do
        (PINS_DEMO="$d" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1 || st_fail "PINS_DEMO '$d' must be accepted" || return 1
    done
    for d in idlog.cin eou1_.cin; do
        (PINS_DEMO="$d" PINS_DRYRUN=1 cmd_record base cinematic) >/dev/null 2>&1 || st_fail "PINS_DEMO '$d' must be accepted for cinematic" || return 1
        if (PINS_DEMO="$d" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "a cinematic '$d' must be refused for world"; return 1; fi
    done
    # the cinematic scenario needs a .cin: the default demo and a named demo are refused
    if (PINS_DRYRUN=1 cmd_record base cinematic) >/dev/null 2>&1; then st_fail "cinematic with the default demo must be refused"; return 1; fi
    if (PINS_DEMO=demo2.dm2 PINS_DRYRUN=1 cmd_record base cinematic) >/dev/null 2>&1; then st_fail "cinematic with a .dm2 must be refused"; return 1; fi
    # a cinematic is played the same way as a demo: +demomap, last on the line
    local line; line=$(PINS_DEMO=idlog.cin PINS_DRYRUN=1 cmd_record base cinematic) || st_fail "a dry run of the cinematic scenario must pass" || return 1
    case $line in *" +demomap idlog.cin") ;; *) st_fail "PINS_DEMO=idlog.cin must reach +demomap: $line"; return 1;; esac
}
st_replace() { # TASK39 (h): a complete pin is never replaced silently
    PINS_BASEDIR="$tmp/gd" cmd_record base world >/dev/null || st_fail "first record must pass" || return 1
    echo keep > "$PINS_STORE/world/base/$cid/marker"
    if (PINS_BASEDIR="$tmp/gd" cmd_record base world) >/dev/null 2>&1; then st_fail "recording the same id over a complete pin must be refused"; return 1; fi
    [ -f "$PINS_STORE/world/base/$cid/marker" ] || st_fail "the refused record must leave the pin untouched" || return 1
    PINS_BASEDIR="$tmp/gd" cmd_record base world --replace >/dev/null || st_fail "--replace must overwrite the pin" || return 1
    [ ! -f "$PINS_STORE/world/base/$cid/marker" ] && [ -f "$PINS_STORE/world/base/$cid/complete" ] || st_fail "--replace must leave a fresh complete pin" || return 1
    rm "$PINS_STORE/world/base/$cid/complete"; echo failed > "$PINS_STORE/world/base/$cid/incomplete"
    PINS_BASEDIR="$tmp/gd" cmd_record base world >/dev/null || st_fail "an incomplete pin must be re-recorded without --replace" || return 1
}
st_engine_id() { # TASK39 (h): the id sees uncommitted source, untracked source and another binary
    command -v git >/dev/null 2>&1 || { echo "       engine_id: no git, skipped"; return 0; }
    local r="$tmp/tree" a b c d
    mkdir -p "$r/src"; printf 'int a;\n' > "$r/src/a.c"; printf 'all:\n' > "$r/Makefile"
    git -C "$r" init -q; git -C "$r" config maintenance.auto false; git -C "$r" add src/a.c Makefile
    git -C "$r" -c user.name=pins -c user.email=pins@example.invalid commit -q -m t
    a=$(root="$r" PINS_BIN= engine_sha)
    case $a in *-*) st_fail "a clean tree's id must be the bare commit: $a"; return 1;; esac
    printf 'int b;\n' > "$r/src/a.c"; b=$(root="$r" PINS_BIN= engine_sha)
    case $b in "$a"-d*) ;; *) st_fail "a modified source file must add -d<hash>: $a -> $b"; return 1;; esac
    printf 'int a;\n' > "$r/src/a.c"; printf 'int n;\n' > "$r/src/new.c"; c=$(root="$r" PINS_BIN= engine_sha)
    case $c in "$a"-d*) [ "$c" != "$b" ] || st_fail "different changes must give different ids" || return 1;; *) st_fail "an untracked source file must add -d<hash>: $c"; return 1;; esac
    rm "$r/src/new.c"; [ "$(root="$r" PINS_BIN= engine_sha)" = "$a" ] || st_fail "a reverted tree must give the commit's id again" || return 1
    d=$(root="$r" PINS_BIN="$tmp/fake-ok" engine_sha)
    case $d in "$a"-b*) ;; *) st_fail "PINS_BIN must add -b<hash>: $d"; return 1;; esac
    [ "$d" != "$(root="$r" PINS_BIN="$tmp/fake-crash" engine_sha)" ] || st_fail "two binaries must give two ids" || return 1
    command -v make >/dev/null 2>&1 || { echo "       stale build: no make, skipped"; return 0; }
    local m="$tmp/mk" rep
    mkdir -p "$m/src"; printf 'int a;\n' > "$m/src/a.c"; printf 'int r;\n' > "$m/src/r.c"
    printf 'quake2: src/a.c\n\ttouch quake2\nref_base.so: src/r.c\n\ttouch ref_base.so\n' > "$m/Makefile"
    printf 'x' > "$m/quake2"; printf 'x' > "$m/ref_base.so"
    touch -t 202001010000 "$m/quake2" "$m/ref_base.so"
    [ -n "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "a binary older than its sources must be stale" || return 1
    touch -t 203001010000 "$m/quake2"
    [ -n "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "a renderer module older than its sources must be stale" || return 1
    touch -t 203001010000 "$m/ref_base.so"
    [ -z "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "a current build must not be stale" || return 1
    touch -t 202501010000 "$m/src/a.c"; touch -t 202601010000 "$m/ref_base.so"; touch -t 202801010000 "$m/src/r.c" "$m/quake2"
    [ -n "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "the module's own source newer than the module must be stale" || return 1
    # a header the Makefile does not list: make -q calls the build current, the header test must not
    touch -t 202501010000 "$m/src/a.c" "$m/src/r.c"; touch -t 203001010000 "$m/quake2" "$m/ref_base.so"
    printf 'int h;\n' > "$m/src/h.h"; touch -t 202501010000 "$m/src/h.h"
    [ -z "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "a build newer than every source and header must not be stale" || return 1
    touch -t 203501010000 "$m/src/h.h"
    [ -n "$(root="$m" stale_engine "$m/quake2" base)" ] || st_fail "a binary older than a header under src/ must be stale" || return 1
    # record reaches that check when PINS_BIN is not set (root points at the toy tree)
    mkdir -p "$m/release"; printf 'release/quake2: src/a.c\n\ttouch release/quake2\n' > "$m/Makefile"
    fake_engine "$m/release/quake2" - 'exit 0'; touch -t 203001010000 "$m/release/quake2"
    rep=$( (root="$m" PINS_BIN= PINS_BASEDIR="$tmp/gd" cmd_record base world) 2>&1 ) && { st_fail "record must refuse a binary older than a header"; return 1; }
    case $rep in *"the build is out of date"*"older than a header"*) ;; *) st_fail "record must report the stale build, got: $rep"; return 1;; esac
    touch -t 203601010000 "$m/release/quake2"
    (root="$m" PINS_TRACE=0 PINS_BIN= PINS_BASEDIR="$tmp/gd" cmd_record base world) >/dev/null 2>&1 || st_fail "record must pass with a build newer than every header" || return 1
}
st_usage() { # the usage text is the whole header comment, its last line included
    local out last
    out=$(bash "$root/scripts/pins.sh" 2>/dev/null) && { st_fail "pins.sh without a command must exit non-zero"; return 1; }
    last=$(awk 'NR > 1 && !/^#/ { print prev; exit } { prev = $0 }' "$root/scripts/pins.sh" | sed 's/^# \{0,1\}//')
    [ -n "$last" ] || st_fail "the header comment has no last line" || return 1
    [ "$(printf '%s\n' "$out" | tail -n 1)" = "$last" ] || st_fail "the usage text must end with the header's last line: $last" || return 1
    [ "$(printf '%s\n' "$out" | head -n 1)" = "$(sed -n 2p "$root/scripts/pins.sh" | sed 's/^# \{0,1\}//')" ] || st_fail "the usage text must start with line 2 of the file" || return 1
}

# le_bytes <value> <count>: the value as <count> little-endian bytes
le_bytes() {
    local v=$1 i=0
    while [ "$i" -lt "$2" ]; do printf "\\$(printf %03o $((v & 255)))"; v=$((v >> 8)); i=$((i+1)); done
}
# trace_fixture <renderer> <id> [version api flags stoff frames w h every magic]: a
# complete record holding one frame and a trace whose header has those fields
# (default: a finished 640x480 trace of this engine's format, every 30)
trace_fixture() {
    local d="${PINS_STORE:?}/world/$1/$2"
    fixture "$1" "$2" "${tmp:?}/a.tga"
    { printf '%s' "${11:-Q2REFREC}"; le_bytes "${3:-$tver}" 4; le_bytes "${4:-$tapi}" 4; le_bytes "${5:-0}" 4
      le_bytes "${6:-100}" 4; le_bytes 112 4; le_bytes "${7:-3}" 4; le_bytes 0 20
      le_bytes "${8:-640}" 2; le_bytes "${9:-480}" 2; le_bytes "${10:-30}" 4; le_bytes 0 4; } > "$d/trace.q2r"
}
# replay_ok <args>: the replay must pass; replay_no <message> <args>: a dry
# run of it, which would otherwise pass, must be refused with that message
replay_ok() { (cmd_replay "$@") >/dev/null 2>&1 || st_fail "replay $* must pass"; }
replay_no() {
    local why=$1 rep; shift
    rep=$( (PINS_DRYRUN=1 PINS_BASEDIR="${tmp:?}/gd" cmd_replay "$@") 2>&1 ) && { st_fail "replay $* must be refused ($why)"; return 1; }
    case $rep in "pins: "*"$why"*) ;; *) st_fail "replay $* must be refused with '$why', got: $rep"; return 1;; esac
}
st_replay_args() { # TASK46: what replay passes to the engine
    trace_fixture base rec1
    local line t; t="$(phys_dir "$PINS_STORE")/world/base/rec1/trace.q2r"
    line=$(PINS_DRYRUN=1 cmd_replay soft world --trace-of base) || st_fail "a dry run of replay must pass" || return 1
    case $line in "${tmp:?}/fake-ok -datadir  -portable +set vid_renderer soft +set vid_fullscreen 0 +set r_mode -1 +set r_customwidth 640 +set r_customheight 480 +set s_initsound 0 +set vid_highdpiaware 0 +set pins_dir $(phys_dir "$PINS_STORE")/world/soft/$(engine_sha)-replay-base-rec1 +set pins_scenario world +set pins_capture 30 +set pins_replay $t") ;;
        *) st_fail "the replay command line is not the expected one: $line"; return 1;; esac
    case $(PINS_SEED=7 PINS_DRYRUN=1 cmd_replay soft world --trace-of base) in *"/world/soft/$(engine_sha)-replay-base-rec1-s7 "*"+set pins_replay $t +set pins_seed 7") ;; *) st_fail "PINS_SEED=7 must pass pins_seed 7 and name the replay -s7"; return 1;; esac
    case $(PINS_SEED=7 PINS_DRYRUN=1 cmd_replay soft world --trace-of base --run 2) in *"-replay-base-rec1-s7-r2 "*) ;; *) st_fail "PINS_SEED=7 --run 2 must name the replay -s7-r2"; return 1;; esac
    local sd; for sd in x -1 1234567890 01 '4;quit'; do
        if (PINS_SEED="$sd" PINS_DRYRUN=1 cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "PINS_SEED='$sd' must be refused"; return 1; fi
    done
    case $(PINS_DRYRUN=1 cmd_replay soft world --trace-of base --run 2) in *"-replay-base-rec1-r2 "*) ;; *) st_fail "--run 2 must add -r2 to the replay id"; return 1;; esac
    trace_fixture base-two rec2
    case $(PINS_DRYRUN=1 cmd_replay base-two world) in *"+set vid_renderer base-two "*"world/base-two/rec2/trace.q2r") ;; *) st_fail "base-two must replay its own trace as vid_renderer base"; return 1;; esac
}
st_replay_pick() { # TASK46: the default trace is the newest complete record with a trace
    trace_fixture base old; trace_fixture base new; trace_fixture base nocomplete; trace_fixture base isreplay; fixture base notrace "${tmp:?}/a.tga"
    rm "${PINS_STORE:?}/world/base/nocomplete/complete"; echo x > "${PINS_STORE:?}/world/base/isreplay/replay.txt"
    touch -t 202001010000 "${PINS_STORE:?}/world/base/old"; touch -t 202101010000 "${PINS_STORE:?}/world/base/new"
    touch -t 203001010000 "${PINS_STORE:?}/world/base/nocomplete" "${PINS_STORE:?}/world/base/isreplay" "${PINS_STORE:?}/world/base/notrace"
    case $(PINS_DRYRUN=1 cmd_replay soft world --trace-of base) in *"/world/base/new/trace.q2r") ;; *) st_fail "the default trace must be the newest complete record with one (new)"; return 1;; esac
    case $(PINS_DRYRUN=1 cmd_replay soft world --trace-of base --ref-id old) in *"/world/base/old/trace.q2r") ;; *) st_fail "--ref-id must select that record"; return 1;; esac
}
st_replay_refused() { # TASK46: options, and records that are not a finished live record
    replay_no "no complete record of base world with a trace" soft world --trace-of base || return 1
    trace_fixture base rec1
    local v; for v in ../x a/b .x '-x' 'a b' '$(x)'; do replay_no "--ref-id must be a pin directory name" soft world --trace-of base --ref-id "$v" || return 1; done
    for v in ../x A 'a/b' -x; do replay_no "--trace-of must match" soft world --trace-of "$v" || return 1; done
    replay_no "no record world/base/nosuch" soft world --trace-of base --ref-id nosuch || return 1
    if [ -d "${PINS_STORE:?}/world/base/REC1" ]; then
        replay_no "the same name in another letter case" soft world --trace-of base --ref-id REC1 || return 1
    else echo "       replay_refused: a case-sensitive volume, the letter case is skipped"; fi
    replay_no "unknown option --bogus" soft world --trace-of base --bogus || return 1
    replay_no "renderer must match" ../x world || return 1
    replay_no "no scenario nosuch" soft nosuch || return 1
    for v in x 1.5 -1; do PINS_TIMEOUT=$v replay_no "PINS_TIMEOUT must be a number" soft world --trace-of base || return 1; done
    rm "${PINS_STORE:?}/world/base/rec1/complete"; replay_no "is incomplete; its trace is not replayed" soft world --trace-of base --ref-id rec1 || return 1
    trace_fixture base rec1; echo failed > "${PINS_STORE:?}/world/base/rec1/incomplete"
    replay_no "is incomplete; its trace is not replayed" soft world --trace-of base --ref-id rec1 || return 1
    trace_fixture base rec1; echo x > "${PINS_STORE:?}/world/base/rec1/replay.txt"
    replay_no "is a replay, not a record" soft world --trace-of base --ref-id rec1 || return 1
    trace_fixture base rec1; rm "${PINS_STORE:?}/world/base/rec1/trace.q2r"
    replay_no "holds no trace.q2r" soft world --trace-of base --ref-id rec1 || return 1
    mkdir -p "${PINS_STORE:?}/world/base/rec1/trace.q2r"; replay_no "holds no trace.q2r" soft world --trace-of base --ref-id rec1 || return 1
}
st_replay_header() { # TASK46: the trace header is checked before an engine starts
    trace_fixture base rec1; PINS_DRYRUN=1 replay_ok soft world --trace-of base || return 1
    local c
    for c in "2 $tapi 0 100 3 640 480 30 Q2REFREC:format version" "257 $tapi 0 100 3 640 480 30 Q2REFREC:format version" \
        "$tver 7 0 100 3 640 480 30 Q2REFREC:renderer API" \
        "$tver $tapi 0 0 3 640 480 30 Q2REFREC:never finished" "$tver $tapi 1 100 3 640 480 30 Q2REFREC:cut short" \
        "$tver $tapi 0 100 0 640 480 30 Q2REFREC:no frame" "$tver $tapi 0 100 3 320 480 30 Q2REFREC:PINS_WIDTH" \
        "$tver $tapi 0 100 3 640 240 30 Q2REFREC:PINS_WIDTH" "$tver $tapi 0 100 3 640 480 15 Q2REFREC:PINS_EVERY" \
        "$tver $tapi 0 100 3 640 480 30 Q2REFRED:magic"; do
        set -f; trace_fixture base rec1 ${c%%:*}; set +f
        local rep; rep=$( (PINS_DRYRUN=1 cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a trace with header '${c%%:*}' must be refused"; return 1; }
        case $rep in *"${c#*:}"*) ;; *) st_fail "the refusal must name '${c#*:}': $rep"; return 1;; esac
    done
    # a refusal of the default record for its size or cadence says how to name another; one named by --ref-id does not
    local why; for why in "$tver $tapi 0 100 3 320 480 30" "$tver $tapi 0 100 3 640 480 15"; do
        set -f; trace_fixture base rec1 $why; set +f
        rep=$( (PINS_DRYRUN=1 cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a trace with header '$why' must be refused"; return 1; }
        case $rep in *"newest record of base world with a trace, name another with --ref-id") ;; *) st_fail "the refusal of the newest record must point to --ref-id: $rep"; return 1;; esac
        rep=$( (PINS_DRYRUN=1 cmd_replay soft world --trace-of base --ref-id rec1) 2>&1 ) && { st_fail "a trace with header '$why' must be refused by --ref-id too"; return 1; }
        case $rep in *"--ref-id"*) st_fail "a record named by --ref-id needs no hint: $rep"; return 1;; esac
    done
    trace_fixture base rec1; head -c 63 "${PINS_STORE:?}/world/base/rec1/trace.q2r" > "${tmp:?}/short"; cp "${tmp:?}/short" "${PINS_STORE:?}/world/base/rec1/trace.q2r"
    local rep; rep=$( (PINS_DRYRUN=1 cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a 63-byte trace must be refused"; return 1; }
    case $rep in *"shorter than its 64-byte header"*) ;; *) st_fail "the short trace must be named: $rep"; return 1;; esac
    # every byte of a u32 counts: a string table at 65536, 707 frames
    trace_fixture base rec1 "$tver" "$tapi" 0 65536 707; PINS_DRYRUN=1 replay_ok soft world --trace-of base || return 1
    # the 320x240 trace replays at PINS_WIDTH=320 PINS_HEIGHT=240, every 15 at PINS_EVERY=15
    trace_fixture base rec1 "$tver" "$tapi" 0 100 3 320 240 15
    case $(PINS_WIDTH=320 PINS_HEIGHT=240 PINS_EVERY=15 PINS_DRYRUN=1 cmd_replay soft world --trace-of base) in
        *"+set r_customwidth 320 +set r_customheight 240 "*"+set pins_capture 15 "*) ;; *) st_fail "a 320x240 trace must replay at PINS_WIDTH=320"; return 1;; esac
}
st_replay_place() { # TASK46: the trace is read and the frames written only inside the store, by physical path
    trace_fixture base rec1
    mkdir -p "${tmp:?}/outside/rec2"; cp -R "${PINS_STORE:?}/world/base/rec1/." "${tmp:?}/outside/rec2/"
    ln -s "${tmp:?}/outside/rec2" "${PINS_STORE:?}/world/base/rec2"
    replay_no "leaves the pin store through a symbolic link" soft world --trace-of base --ref-id rec2 || return 1
    rm "${PINS_STORE:?}/world/base/rec2"; mkdir "${PINS_STORE:?}/world/base/rec2"; cp "${PINS_STORE:?}/world/base/rec1/complete" "${PINS_STORE:?}/world/base/rec2/"
    ln -s "${tmp:?}/outside/rec2/trace.q2r" "${PINS_STORE:?}/world/base/rec2/trace.q2r"
    replay_no "holds no trace.q2r (a regular file, not a link)" soft world --trace-of base --ref-id rec2 || return 1
    rm "${PINS_STORE:?}/world/base/rec2/trace.q2r"; ln -s ../rec1/trace.q2r "${PINS_STORE:?}/world/base/rec2/trace.q2r"
    replay_no "holds no trace.q2r (a regular file, not a link)" soft world --trace-of base --ref-id rec2 || return 1
    rm -rf "${PINS_STORE:?}/world/base/rec2"
    # the renderer directory written into, linked elsewhere
    mkdir -p "${tmp:?}/outside/soft"; ln -s "${tmp:?}/outside/soft" "${PINS_STORE:?}/world/soft"
    replay_no "is a symbolic link; nothing is written through it" soft world --trace-of base || return 1
    rm "${PINS_STORE:?}/world/soft"
    local rep; rep=$( (PINS_STORE="$root/pins-store" cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a store inside the repository must be refused"; return 1; }
    case $rep in *"inside this repository"*) ;; *) st_fail "replay must refuse the store for its place: $rep"; return 1;; esac
    mkdir -p "${tmp:?}/a b"; rep=$( (PINS_STORE="${tmp:?}/a b" PINS_DRYRUN=1 cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a store path with a space must be refused"; return 1; }
    case $rep in *"engine re-joins its command line"*) ;; *) st_fail "the store path must be refused for its characters: $rep"; return 1;; esac
    # the paths the engine forms must fit its smallest MAX_OSPATH (256): a store
    # of 200 to 209 bytes fits the trace path but not the frame paths, one of
    # 235 to 244 neither
    local deep="${tmp:?}/d1" what s=$PINS_STORE
    for what in "frame paths would be over 255" "trace path is"; do
        while [ ${#deep} -lt 200 ]; do deep="$deep/aaaaaaaaa"; done
        [ "$what" = "frame paths would be over 255" ] || while [ ${#deep} -lt 235 ]; do deep="$deep/aaaaaaaaa"; done
        mkdir -p "$deep"; PINS_STORE=$deep; trace_fixture base rec1; PINS_STORE=$s
        rep=$( (PINS_STORE="$deep" PINS_DRYRUN=1 cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "a store of ${#deep} bytes must be refused ($what)"; return 1; }
        case $rep in *"$what"*) ;; *) st_fail "a store of ${#deep} bytes must be refused for '$what': $rep"; return 1;; esac
    done
}
st_replay_run() { # TASK46: a replay is a pin of its own, with its manifest, complete like a record
    trace_fixture base rec1
    local rid out; rid="$(engine_sha)-replay-base-rec1"; out="$(phys_dir "$PINS_STORE")/world/soft/$rid"
    PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base || return 1
    [ -f "$out/complete" ] && [ ! -e "$out/incomplete" ] || st_fail "the replay must be complete" || return 1
    grep -qx 'replay of world/base/rec1/trace.q2r' "$out/replay.txt" && grep -qx 'game-module absent' "$out/replay.txt" &&
        grep -qx "trace-cksum $(cksum < "${PINS_STORE:?}/world/base/rec1/trace.q2r" | awk '{print $1}')" "$out/replay.txt" ||
        st_fail "replay.txt must name the trace, its checksum and the absent game module: $(cat "$out/replay.txt")" || return 1
    [ ! -e "${PINS_STORE:?}/world/base/rec1/replay.txt" ] && [ "$(ls "${PINS_STORE:?}/world/base/rec1" | wc -l | tr -d ' ')" -eq 4 ] ||
        st_fail "the record replayed must be left as it was" || return 1
    mkdir -p "${tmp:?}/baseq2"; : > "${tmp:?}/baseq2/game.dylib"
    PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base --run 2 || return 1
    rm -rf "${tmp:?}/baseq2"
    grep -qx 'game-module present' "$out-r2/replay.txt" || st_fail "a game module beside the binary must be reported present" || return 1
    [ -f "$out/complete" ] || st_fail "--run 2 must keep the first replay" || return 1
}
st_replay_keep() { # TASK46: nothing complete is replaced silently, and a directory that is not a replay never
    trace_fixture base rec1
    local out; out="$(phys_dir "$PINS_STORE")/world/soft/$(engine_sha)-replay-base-rec1"
    PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base || return 1
    echo keep > "$out/marker"
    replay_no "a complete replay already exists" soft world --trace-of base || return 1
    if (PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "a replay over a complete one must be refused"; return 1; fi
    [ -f "$out/marker" ] || st_fail "the refused replay must leave the pin untouched" || return 1
    PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base --replace || return 1
    [ ! -e "$out/marker" ] && [ -f "$out/complete" ] || st_fail "--replace must leave a fresh complete replay" || return 1
    rm -rf "${out:?}"; mkdir -p "$out"; echo keep > "$out/marker"
    replay_no "exists and is not a replay; it is never replaced" soft world --trace-of base --replace || return 1
    if (PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base --replace) >/dev/null 2>&1; then st_fail "--replace over a directory that is not a replay must be refused"; return 1; fi
    [ -f "$out/marker" ] || st_fail "a directory without replay.txt must never be replaced" || return 1
    echo x > "${tmp:?}/outside-replay.txt"; ln -s "${tmp:?}/outside-replay.txt" "$out/replay.txt"
    replay_no "exists and is not a replay; it is never replaced" soft world --trace-of base --replace || return 1
    if (PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base --replace) >/dev/null 2>&1; then st_fail "--replace over a replay.txt that is a link must be refused"; return 1; fi
    [ -f "$out/marker" ] && [ -L "$out/replay.txt" ] || st_fail "a directory whose replay.txt is a link must never be replaced" || return 1
    rm -rf "${out:?}"; ln -s "${tmp:?}/gd" "$out"
    replay_no "is not a directory; nothing is written there" soft world --trace-of base --replace || return 1
    [ -d "${tmp:?}/gd/baseq2" ] || st_fail "the link's target must be left alone" || return 1
    rm "${out:?}"
    # two seeds are two replays: neither collides with the other, nor --replace of one with the other
    PINS_SEED=7 PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base || return 1
    PINS_SEED=8 PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base || return 1
    echo keep > "$out-s8/marker"
    PINS_SEED=7 PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base --replace || return 1
    [ -f "$out-s7/complete" ] && [ -f "$out-s8/marker" ] && grep -qx 'seed 8' "$out-s8/replay.txt" ||
        st_fail "a replay with PINS_SEED=7 must never touch the one with PINS_SEED=8" || return 1
}
st_replay_fail() { # TASK46: a failed replay is left incomplete, never looking complete
    trace_fixture base rec1
    local out; out="$(phys_dir "$PINS_STORE")/world/soft"
    local e r id; for e in fake-crash:soft fake-drop:soft fake-other:base; do
        r=${e#*:}; e=${e%%:*}; id="$(PINS_BIN="${tmp:?}/$e" engine_sha)-replay-base-rec1"
        if (PINS_BASEDIR="${tmp:?}/gd" PINS_BIN="${tmp:?}/$e" cmd_replay "$r" world --trace-of base) >/dev/null 2>&1; then st_fail "replay into $r with $e must fail"; return 1; fi
        [ ! -e "$out/../$r/$id/complete" ] && [ -s "$out/../$r/$id/incomplete" ] && [ -f "$out/../$r/$id/replay.txt" ] || st_fail "a replay with $e must be left incomplete" || return 1
    done
    id="$(PINS_BIN="${tmp:?}/fake-hang" engine_sha)-replay-base-rec1"
    if (PINS_BASEDIR="${tmp:?}/gd" PINS_BIN="${tmp:?}/fake-hang" PINS_TIMEOUT=2 cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "a replay that hangs must fail"; return 1; fi
    grep -q 'timed out' "$out/$id/incomplete" && [ ! -e "$out/$id/complete" ] || st_fail "the timeout must leave the replay incomplete" || return 1
    # fewer frames than the record (two here, the fake engine writes one)
    fixture base rec2 "${tmp:?}/a.tga" "${tmp:?}/a.tga"; cp "${PINS_STORE:?}/world/base/rec1/trace.q2r" "${PINS_STORE:?}/world/base/rec2/"
    if (PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base --ref-id rec2) >/dev/null 2>&1; then st_fail "a replay with fewer frames than its record must fail"; return 1; fi
    grep -q 'wrote 1 frames, the record of the trace holds 2' "$out/$(engine_sha)-replay-base-rec2/incomplete" || st_fail "the frame count must be named" || return 1
    # an engine that is not executable, and no game data, are refused before an engine runs
    local rep; cp "${tmp:?}/fake-ok" "${tmp:?}/noexec"; chmod -x "${tmp:?}/noexec"
    rep=$( (PINS_BASEDIR="${tmp:?}/gd" PINS_BIN="${tmp:?}/noexec" cmd_replay soft world --trace-of base --ref-id rec1) 2>&1 ) && { st_fail "a replay with an engine that is not executable must fail"; return 1; }
    case $rep in "pins: no engine binary at ${tmp:?}/noexec"*) ;; *) st_fail "a binary that is not executable must be named: $rep"; return 1;; esac
    rm -rf "${out:?}"/*
    mkdir -p "${tmp:?}/nogd"; local bd
    for bd in "" "${tmp:?}/nogd"; do
        rep=$( (PINS_BASEDIR="$bd" cmd_replay soft world --trace-of base --ref-id rec1) 2>&1 ) && { st_fail "a replay with PINS_BASEDIR='$bd' must fail"; return 1; }
        case $rep in "pins: PINS_BASEDIR must hold baseq2/"*) ;; *) st_fail "PINS_BASEDIR='$bd' must be refused for the game data: $rep"; return 1;; esac
        [ ! -e "$out/$(engine_sha)-replay-base-rec1" ] || st_fail "a replay refused for PINS_BASEDIR must write nothing" || return 1
    done
}
st_replay_compare() { # TASK46: compare names replays and takes one as a reference only by --ref-id
    trace_fixture base-two rec1; fixture soft live1 "${tmp:?}/a.tga"; touch -t 202001010000 "${PINS_STORE:?}/world/soft/live1"
    PINS_BASEDIR="${tmp:?}/gd" replay_ok soft world --trace-of base-two || return 1
    local rid rep; rid="$(engine_sha)-replay-base-two-rec1"
    rep=$(cmd_compare soft world --cand-id "$rid" --ref soft) || st_fail "the replay must compare against the live soft pin: $rep" || return 1
    case $rep in *"ref=$PINS_STORE/world/soft/live1"*"ref-kind=live"*"candidate-kind=replay"*) ;; *) st_fail "compare must name live and replay: $rep"; return 1;; esac
    rep=$(cmd_compare soft world --cand-id "$rid" --ref base-two) || st_fail "the replay must compare against the base-two record: $rep" || return 1
    fixture base "$cid" "${tmp:?}/a.tga"
    rep=$(cmd_compare base world --ref soft) || st_fail "compare base against soft must pass: $rep" || return 1
    case $rep in *"ref=$PINS_STORE/world/soft/live1"*) ;; *) st_fail "the default reference must skip the newer replay: $rep"; return 1;; esac
    rep=$(cmd_compare base world --ref soft --ref-id "$rid") || st_fail "--ref-id must take a replay as the reference: $rep" || return 1
    case $rep in *"ref-kind=replay"*"candidate-kind=live"*) ;; *) st_fail "compare must name the replay reference: $rep"; return 1;; esac
    # an incomplete record holding a trace is no trace coverage
    trace_fixture base-two inc; rm "${PINS_STORE:?}/world/base-two/inc/complete"
    rep=$(cmd_list)
    printf '%s\n' "$rep" | sed -n '/^traces/,/^replays/p' | grep -qxE ' *1 world/base-two' &&
        printf '%s\n' "$rep" | sed -n '/^replays/,$p' | grep -qxE ' *1 world/soft' || st_fail "list must show trace coverage and replays: $rep" || return 1
}
st_replay_tools() { # TASK46: a missing tool, or one that prints nothing, never leaves a complete pin
    trace_fixture base rec1
    local t u d rep f
    no_complete() { for f in "${PINS_STORE:?}"/world/soft/*/complete; do [ ! -e "$f" ] || { st_fail "$1 left $f"; return 1; }; done; }
    for t in cksum wc grep od; do
        d="${tmp:?}/path-no-$t"; rm -rf "${d:?}"; mkdir "$d"
        for u in $pins_tools od sed cp; do [ "$u" = "$t" ] || ln -s "$(command -v "$u")" "$d/$u"; done
        rep=$( (PATH="$d" PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base) 2>&1 ) && { st_fail "replay without $t must fail"; return 1; }
        case $rep in "pins: replay needs $t, which is not on PATH"*) ;; *) st_fail "replay without $t must say so, got: $rep"; return 1;; esac
        no_complete "replay without $t" || return 1
        [ "$t" != od ] || continue
        rep=$( (PATH="$d" PINS_BASEDIR="${tmp:?}/gd" cmd_record soft world) 2>&1 ) && { st_fail "record without $t must fail"; return 1; }
        case $rep in "pins: record needs $t, which is not on PATH"*) ;; *) st_fail "record without $t must say so, got: $rep"; return 1;; esac
        no_complete "record without $t" || return 1
    done
    # a tool that is there but prints nothing: an empty count or checksum is a failure, never zero
    if (frame_count() { :; }; PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "replay must fail when the frames cannot be counted"; return 1; fi
    no_complete "an uncounted replay" || return 1
    if (cksum() { :; }; PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "replay must fail without the trace checksum"; return 1; fi
    no_complete "a replay without a checksum" || return 1
    if (wc() { :; }; PINS_BASEDIR="${tmp:?}/gd" cmd_replay soft world --trace-of base) >/dev/null 2>&1; then st_fail "replay must fail when wc prints nothing"; return 1; fi
    no_complete "a replay without wc output" || return 1
    if (wc() { :; }; PINS_BASEDIR="${tmp:?}/gd" cmd_record soft world) >/dev/null 2>&1; then st_fail "record must fail when wc prints nothing"; return 1; fi
    no_complete "a record without wc output" || return 1
    if (frame_count() { echo 1; }; wc() { :; }; PINS_BASEDIR="${tmp:?}/gd" cmd_record soft world) >/dev/null 2>&1; then st_fail "record must fail when the manifest lines cannot be counted"; return 1; fi
    no_complete "a record with an uncounted manifest" || return 1
}

# fake_demo_engine <path> <body>: stands in for the engine in make-demo. It
# finds the script copy it was told to exec in <its dir>/baseq2 (exit 3 if
# absent), then runs <body>, which may write the demo "$f"
fake_demo_engine() {
    printf '%s\n' '#!/bin/bash' \
        'd=$(dirname "$0")/baseq2; c=""' \
        'while [ $# -gt 0 ]; do [ "$1" = +exec ] && c=$2; shift; done' \
        '[ -n "$c" ] && [ -f "$d/$c" ] || { echo "no script copy $d/$c"; exit 3; }' \
        'mkdir -p "$d/demos"; f="$d/demos/water.dm2"; echo "recording to $f."' \
        "$2" > "$1"
    chmod +x "$1"
}
st_make_demo_args() { # TASK70: what make-demo accepts and passes to the engine
    local n rep
    for n in ../water Water -x 'wa ter' ''; do
        if (PINS_DRYRUN=1 cmd_make_demo "$n") >/dev/null 2>&1; then st_fail "make-demo name '$n' must be refused"; return 1; fi
    done
    mkdir -p "$tmp/dn"; printf '%s\n' '// pins: messages 10 20' 'map base1' 'record Up' 'stop' 'quit' > "$tmp/dn/Up.cfg"
    if (demo_dir="$tmp/dn" PINS_DRYRUN=1 cmd_make_demo Up) >/dev/null 2>&1; then st_fail "an upper-case name must be refused even when its script exists"; return 1; fi
    if (PINS_DRYRUN=1 cmd_make_demo nosuch) >/dev/null 2>&1; then st_fail "a name with no script must be refused"; return 1; fi
    if (PINS_DRYRUN=1 cmd_make_demo water --run 2) >/dev/null 2>&1; then st_fail "an unknown option must be refused"; return 1; fi
    if (PINS_DRYRUN=1 PINS_TIMEOUT=abc cmd_make_demo water) >/dev/null 2>&1; then st_fail "a non-numeric PINS_TIMEOUT must be refused"; return 1; fi
    if (PINS_DRYRUN=1 PINS_WIDTH=x cmd_make_demo water) >/dev/null 2>&1; then st_fail "PINS_WIDTH=x must be refused"; return 1; fi
    if (PINS_DRYRUN=1 PINS_BASEDIR="$tmp/g+quit" cmd_make_demo water) >/dev/null 2>&1; then st_fail "PINS_BASEDIR with + must be refused"; return 1; fi
    rep=$( (PINS_BIN="$tmp/no-such-engine" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "make-demo must refuse a missing PINS_BIN"; return 1; }
    rep=$(PINS_BASEDIR="$tmp/gd" PINS_DRYRUN=1 cmd_make_demo water) || st_fail "a dry run of make-demo water must pass: $rep" || return 1
    for n in "$tmp/fake-ok -datadir $tmp/gd -portable " '+set vid_renderer metal ' '+set s_initsound 0 ' '+set deathmatch 0 +set coop 0 ' ' +exec pins_make_water.cfg'; do
        case $rep in *"$n"*) ;; *) st_fail "the make-demo command line lacks '$n': $rep"; return 1;; esac
    done
    case $rep in *pins_*capture*|*pins_dir*|*+demomap*) st_fail "make-demo must not turn pin capture on or play a demo: $rep"; return 1;; esac
    case $rep in *" +exec pins_make_water.cfg") ;; *) st_fail "+exec must come last: $rep"; return 1;; esac
    # what make-demo passes exists in this tree
    for n in vid_pauseonfocuslost deathmatch coop; do
        grep -rqF "\"$n\"" "$root/src" || st_fail "make-demo sets $n, which is not a cvar in src/" || return 1
    done
    grep -qF 'Cmd_AddCommand("exec"' "$root/src/common/cmdparser.c" || st_fail "exec is not a command in src/common/cmdparser.c" || return 1
    grep -qF '"-portable"' "$root/src/backends/unix/main.c" || st_fail "-portable is not an argument of src/backends/unix/main.c" || return 1
}
st_make_demo_script() { # TASK70: a demo script holds only commands of this tree
    local s
    for s in "$demo_dir"/*.cfg; do
        (check_demo_script "$s" "$(basename "$s" .cfg)") || st_fail "the committed $(basename "$s") must pass the script check" || return 1
    done
    mkdir -p "$tmp/ds"; local demo_dir="$tmp/ds" bad good
    good=$(printf '%s\n' '// ok' '// pins: messages 10 20' 'alias w2 "wait;wait"' 'alias w4 "w2;w2"' 'map base1' 'w4' 'record good' '+lookdown' 'teleport 1 -2 3.5' '-lookdown' 'stop' 'quit')
    printf '%s\n' "$good" > "$tmp/ds/good.cfg"
    (check_demo_script "$tmp/ds/good.cfg" good) || st_fail "a plain demo script must pass" || return 1
    # each case: the good script recording "bad", with the teleport line replaced
    printf '%s\n' "$good" | sed 's/^record good$/record bad/' > "$tmp/ds/bad.cfg"
    (check_demo_script "$tmp/ds/bad.cfg" bad) || st_fail "the unchanged script recording its own name must pass" || return 1
    for bad in 'nosuchcmd' 'record other' 'record bad' 'map base2' 'map ../x' 'exec x.cfg' '// a; quit' '// a "b' 'teleport ../x' ' wait' 'wait  ' 'echo "x"' \
        'alias w8 "w2;nosuchcmd"' 'alias w8 "w2; wait"' 'bind x "quit"' 'wait;quit' '// pins: messages 10 20' \
        '// pins: messages 0 999' '// pins: messages 097 124' '// pins: messages  97 124' '// pins: messages 97  124' '// pins: messages 97 124 ' \
        '// pins: messages 97' '// pins: messages' '// pins: messages  ' '// pins:messages 97 124' '// pins: message 97 124' '// pins: messages 1234567890 1234567891' \
        '// pins: move 40 30' '// pins: move 0 30' '// pins: move 033 57' '// pins: move 33  57' '// pins: move 33' '// pins: move' '// pins: moves 33 57' '// pins: move 33 57 '; do
        printf '%s\n' "$good" | sed 's/^record good$/record bad/' | awk -v b="$bad" '$0 == "teleport 1 -2 3.5" {print b; next} {print}' > "$tmp/ds/bad.cfg"
        if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "demo script line '$bad' must be refused"; return 1; fi
    done
    printf '%s\n' "$good" | grep -v '^map ' | sed 's/^record good$/record bad/' > "$tmp/ds/bad.cfg"
    if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script without a map line must be refused"; return 1; fi
    printf '%s\n' "$good" | grep -v '^record ' > "$tmp/ds/bad.cfg"
    if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script that records nothing must be refused"; return 1; fi
    printf '%s\n' "$good" | sed 's/^record good$/record bad/' | grep -v '^stop$' > "$tmp/ds/bad.cfg"
    if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script without stop before quit must be refused"; return 1; fi
    { printf '%s\n' "$good" | sed 's/^record good$/record bad/'; echo wait; } > "$tmp/ds/bad.cfg"
    if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script that does not end with quit must be refused"; return 1; fi
    for s in '/^\/\/ pins: messages/d' 's/^\/\/ pins: messages 10 20$/\/\/ pins: messages 20 10/' 's/^\/\/ pins: messages 10 20$/\/\/ pins: messages 5 20/' \
        's/^\/\/ pins: messages 10 20$/\/\/ pins: messages 10 1234567890/'; do
        printf '%s\n' "$good" | sed 's/^record good$/record bad/' | sed "$s" > "$tmp/ds/bad.cfg"
        if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script whose message range is edited by '$s' must be refused"; return 1; fi
    done
    # the move window: optional, at most one, and set by the check as the message range is
    printf '%s\n' "$good" | sed 's/^record good$/record bad/' | awk '{print} $0 == "// pins: messages 10 20" {print "// pins: move 3 9"}' > "$tmp/ds/bad.cfg"
    (check_demo_script "$tmp/ds/bad.cfg" bad; [ "$demo_mlo $demo_mhi" = "3 9" ]) || st_fail "a script with one move line must pass and set its window" || return 1
    (check_demo_script "$tmp/ds/good.cfg" good; [ -z "$demo_mlo$demo_mhi" ]) || st_fail "a script without a move line has no window" || return 1
    printf '%s\n' "$good" | sed 's/^record good$/record bad/' | awk '{print} $0 == "// pins: messages 10 20" {print "// pins: move 3 9"; print "// pins: move 3 9"}' > "$tmp/ds/bad.cfg"
    if (check_demo_script "$tmp/ds/bad.cfg" bad) >/dev/null 2>&1; then st_fail "a script with two move lines must be refused"; return 1; fi
    # demo_move_ok: the frame of the move is the index of its message less 5, inside the window, with two origin frames
    demo_move_ok 2 38 33 57 && demo_move_ok 2 62 33 57 || st_fail "message 38 and 62 (frames 33 and 57) are inside 33 to 57" || return 1
    for s in '2|37|33|57' '2|63|33|57' '1|40|33|57' '0|-1|33|57' 'x|40|33|57' '2||33|57' '2|40||57'; do
        IFS='|' read -r m l a b <<< "$s"
        if demo_move_ok "$m" "$l" "$a" "$b" 2>/dev/null; then st_fail "demo_move_ok must be false for '$s'"; return 1; fi
    done
    # the committed water.cfg carries exactly one move line: a script without it would switch the move check off (FIX47)
    [ "$(grep -c '^// pins: move ' "$root/scripts/pins/demos/water.cfg")" = 1 ] || st_fail "the committed water.cfg must carry exactly one '// pins: move' line" || return 1
    sed '/^\/\/ pins: move /d' "$root/scripts/pins/demos/water.cfg" > "$tmp/ds/water-nomove.cfg"
    [ "$(grep -c '^// pins: move ' "$tmp/ds/water-nomove.cfg")" != 1 ] || st_fail "a water.cfg without its move line must fail the assertion" || return 1
    # the range make-demo compares with comes from the check, and is verified again before the engine starts
    (check_demo_script "$tmp/ds/good.cfg" good; [ "$demo_lo $demo_hi" = "10 20" ]) || st_fail "the script check must set the range it accepted" || return 1
    for s in '96|147' 'x|124' '097|124' '124|97' '0|999' "97 124
0|124" '|' '97|'; do
        if (demo_dir="$root/scripts/pins/demos"; check_demo_script() { demo_lo=${s%|*}; demo_hi=${s#*|}; }
            PINS_DRYRUN=1 PINS_BASEDIR="$tmp/gd" cmd_make_demo water) >/dev/null 2>&1; then
            [ "$s" = '96|147' ] && continue
            st_fail "make-demo must refuse the message range '$s' before the engine starts"; return 1
        elif [ "$s" = '96|147' ]; then st_fail "a dry run with the range 96 147 must pass"; return 1
        fi
    done
    # a comparison that errors is never in range
    demo_in_range 100 97 124 && demo_in_range 97 97 124 && demo_in_range 124 97 124 || st_fail "100, 97 and 124 are in 97 to 124" || return 1
    for s in '96|97|124' '125|97|124' "500|97 124
0|124" '500|97|124
0 999' 'cut|97|124' '|97|124' '100|x|124' '100|97|'; do
        local m=${s%%|*} l=${s#*|}; l=${l%|*}
        if demo_in_range "$m" "$l" "${s##*|}" 2>/dev/null; then st_fail "demo_in_range must be false for '$s'"; return 1; fi
    done
}
# st_demo_file <out> <blocks> <first> <move> [prefix]: a demo of <blocks> message
# blocks of one byte each, but the block at index <first> and the one at <move>
# are frame messages carrying the pmove origin, z -250 and z -298 (what water
# records); with a fifth argument the move's block starts with a configstring
st_demo_file() {
    local out=$1 n=$2 first=$3 mv=$4 i
    { for ((i = 0; i < n; i++)); do
        if [ "$i" = "$mv" ]; then
            if [ "${5:-}" = print ]; then printf '\030\000\000\000\012\002\000'
            elif [ -n "${5:-}" ]; then printf '\032\000\000\000\015\001\000a\000'; else printf '\025\000\000\000'; fi
            printf '\024\000\000\000\000\000\000\000\000\000\001\002\021\002\000\040\015\050\030\260\366'
        elif [ "$i" = "$first" ]; then
            printf '\025\000\000\000\024\000\000\000\000\000\000\000\000\000\001\002\021\002\000\040\015\050\030\060\370'
        else printf '\001\000\000\000x'; fi
    done; printf '\377\377\377\377'; } > "$out"
}
st_make_demo_run() { # TASK70: make-demo passes only with a whole demo, and fails fast on a missing map
    local rep t0 d="$tmp/baseq2/demos/water.dm2" ok mvr
    st_demo_file "$tmp/demo-ok.bin" 100 6 41
    ok='cp "'$tmp'/demo-ok.bin" "$f"; exit 0'
    # the demo helper and demo_move agree: two origin frames, the last at message 41, z -250 then -298 (in 1/8 units)
    [ "$(demo_move "$tmp/demo-ok.bin")" = "2 41 -2000 -2384" ] || st_fail "demo_move must read two origin frames, the last at 41: $(demo_move "$tmp/demo-ok.bin")" || return 1
    st_demo_file "$tmp/demo-pre.bin" 100 6 41 prefix
    [ "$(demo_move "$tmp/demo-pre.bin")" = "2 41 -2000 -2384" ] || st_fail "demo_move must read a frame behind a configstring: $(demo_move "$tmp/demo-pre.bin")" || return 1
    # a print (svc_print, level, empty string) in front of the frame: the skip of 2 bytes then the NUL must land on the frame
    st_demo_file "$tmp/demo-print.bin" 100 6 41 print
    [ "$(demo_move "$tmp/demo-print.bin")" = "2 41 -2000 -2384" ] || st_fail "demo_move must read a frame behind a print: $(demo_move "$tmp/demo-print.bin")" || return 1
    rm -rf "$tmp/baseq2"
    fake_demo_engine "$tmp/fake-demo" "$ok"
    rep=$(PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo" cmd_make_demo water 2>&1) || st_fail "make-demo must pass with a whole demo: $rep" || return 1
    [ -f "$d" ] && [ ! -f "$tmp/baseq2/pins_make_water.cfg" ] || st_fail "the demo must be left and the script copy removed" || return 1
    case $rep in *"(100 messages, 96 to 147 wanted, the move on rendered frame 36, 33 to 57 wanted)"*"PINS_DEMO=water.dm2"*) ;; *) st_fail "make-demo must report the demo and how to record it: $rep"; return 1;; esac
    echo keep >> "$d"
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo" cmd_make_demo water) >/dev/null 2>&1; then st_fail "an existing demo must not be replaced without --replace"; return 1; fi
    grep -q keep "$d" || st_fail "the refused make-demo must leave the demo untouched" || return 1
    (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo" cmd_make_demo water --replace) >/dev/null 2>&1 || st_fail "--replace must make the demo again" || return 1
    if grep -q keep "$d"; then st_fail "--replace must leave a fresh demo"; return 1; fi
    if (PINS_BIN="$tmp/fake-demo" cmd_make_demo water --replace) >/dev/null 2>&1; then st_fail "make-demo must refuse without PINS_BASEDIR"; return 1; fi
    # a map missing from the game data: the engine stays up, the driver must not wait for PINS_TIMEOUT
    fake_demo_engine "$tmp/fake-demo-nomap" 'echo "Can'"'"'t find maps/base1.bsp"; trap "exit 0" TERM; while :; do sleep 1; done'
    t0=$SECONDS
    rep=$( (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo-nomap" PINS_TIMEOUT=60 cmd_make_demo water --replace) 2>&1 ) && { st_fail "make-demo must fail when the map is missing"; return 1; }
    [ $((SECONDS - t0)) -lt 10 ] || st_fail "a missing map must fail at once, not after PINS_TIMEOUT" || return 1
    case $rep in *"map base1 is missing"*) ;; *) st_fail "a missing map must be named: $rep"; return 1;; esac
    local body why
    # the move on rendered frame 32 and 58 are one frame outside the window, 60 is the third capture; one origin frame is no move
    st_demo_file "$tmp/demo-m37.bin" 100 6 37; st_demo_file "$tmp/demo-m63.bin" 100 6 63; st_demo_file "$tmp/demo-m65.bin" 120 6 65
    st_demo_file "$tmp/demo-none.bin" 100 6 -1
    for body in 'exit 0|wrote no demo' \
        'printf "\001\000\000\000x\001\000\000" > "$f"; exit 0|ends before its end marker' \
        'printf "\001\000\000\000x\377\377\377\377" > "$f"; exit 0|holds only 1 messages' \
        'for i in $(seq 95); do printf "\001\000\000\000x"; done > "$f"; printf "\377\377\377\377" >> "$f"; exit 0|holds 95 messages, outside 96 to 147' \
        'for i in $(seq 148); do printf "\001\000\000\000x"; done > "$f"; printf "\377\377\377\377" >> "$f"; exit 0|holds 148 messages, outside 96 to 147' \
        "cp \"$tmp/demo-m37.bin\" \"\$f\"; exit 0|the move of the camera is not on rendered frames 33 to 57 (water.cfg): 2 frames with an origin (two wanted), the last on message 37, so rendered frame 32" \
        "cp \"$tmp/demo-m63.bin\" \"\$f\"; exit 0|so rendered frame 58" \
        "cp \"$tmp/demo-m65.bin\" \"\$f\"; exit 0|so rendered frame 60" \
        "cp \"$tmp/demo-none.bin\" \"\$f\"; exit 0|1 frames with an origin (two wanted), the last on message 6" \
        "${ok% exit 0} exit 139|status 139"; do
        why=${body##*|}; fake_demo_engine "$tmp/fake-demo-bad" "${body%|*}"
        rep=$( (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo-bad" cmd_make_demo water --replace) 2>&1 ) && { st_fail "make-demo must fail when it $why"; return 1; }
        case $rep in *"$why"*) ;; *) st_fail "make-demo must say it $why: $rep"; return 1;; esac
        [ ! -f "$d" ] || st_fail "a failed make-demo must not leave $d where PINS_DEMO finds it ($why)" || return 1
        case $why in *outside*|*"rendered frame"*) [ -f "$d.failed" ] || st_fail "a demo outside its range must be kept as $d.failed" || return 1;; esac
    done
    # the edges of the window, frames 33 and 57, are accepted
    for mvr in 38 62; do
        st_demo_file "$tmp/demo-edge.bin" 100 6 "$mvr"; fake_demo_engine "$tmp/fake-demo-edge" 'cp "'$tmp'/demo-edge.bin" "$f"; exit 0'
        (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo-edge" cmd_make_demo water --replace) >/dev/null 2>&1 || st_fail "a move on rendered frame $((mvr - 5)) is inside 33 to 57 and must pass" || return 1
    done
    fake_demo_engine "$tmp/fake-demo-hang" 'trap "exit 0" TERM; while :; do sleep 1; done'
    rep=$( (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/fake-demo-hang" PINS_TIMEOUT=2 cmd_make_demo water --replace) 2>&1 ) && { st_fail "make-demo must fail when the engine hangs"; return 1; }
    case $rep in *"timed out after 2s"*) ;; *) st_fail "the timeout must be named: $rep"; return 1;; esac
}
st_make_demo_place() { # TASK70: the demo is never written into the game data or a tracked part of the repository
    local rep r="$tmp/rp"
    mkdir -p "$tmp/gd/bin"; cp "$tmp/fake-ok" "$tmp/gd/bin/quake2"
    rep=$( (PINS_BASEDIR="$tmp/gd" PINS_BIN="$tmp/gd/bin/quake2" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "a binary inside PINS_BASEDIR must be refused"; return 1; }
    case $rep in *"inside PINS_BASEDIR"*) ;; *) st_fail "the refusal must name PINS_BASEDIR: $rep"; return 1;; esac
    ln -s "$tmp/gd" "$tmp/gd-link"
    if (PINS_BASEDIR="$tmp/gd-link" PINS_BIN="$tmp/gd/bin/quake2" PINS_DRYRUN=1 cmd_make_demo water) >/dev/null 2>&1; then st_fail "PINS_BASEDIR reached through a link must be refused too"; return 1; fi
    # a demos/ beside the binary that is a link into the game data
    local p="$tmp/pl" f
    mkdir -p "$p/baseq2" "$tmp/gd/baseq2/demos"; cp "$tmp/fake-ok" "$p/quake2"; ln -s "$tmp/gd/baseq2/demos" "$p/baseq2/demos"
    rep=$( (PINS_BASEDIR="$tmp/gd" PINS_BIN="$p/quake2" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "a demos/ linked into PINS_BASEDIR must be refused"; return 1; }
    case $rep in *"demos/water.dm2 inside PINS_BASEDIR"*) ;; *) st_fail "the linked demos/ must be refused for its place: $rep"; return 1;; esac
    rm "$p/baseq2/demos"; ln -s "$tmp/no-such-dir" "$p/baseq2/demos"
    if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$p/quake2" PINS_DRYRUN=1 cmd_make_demo water) >/dev/null 2>&1; then st_fail "a dangling demos/ link must be refused"; return 1; fi
    # the demo, the script copy or the log as a link: nothing is written through it
    rm "$p/baseq2/demos"; mkdir -p "$p/baseq2/demos" "$tmp/elsewhere"
    st_demo_file "$tmp/demo-ok.bin" 100 6 41
    fake_demo_engine "$p/quake2" 'cp "'$tmp'/demo-ok.bin" "$f"; exit 0'
    (PINS_BASEDIR="$tmp/gd" PINS_BIN="$p/quake2" cmd_make_demo water --replace) >/dev/null 2>&1 || st_fail "make-demo must pass beside a plain demos/" || return 1
    for f in demos/water.dm2 demos/water.dm2.failed pins_make_water.cfg pins_make_water.log; do
        echo x > "$tmp/elsewhere/x"; rm -f "$p/baseq2/$f"; ln -s "$tmp/elsewhere/x" "$p/baseq2/$f"
        if (PINS_BASEDIR="$tmp/gd" PINS_BIN="$p/quake2" cmd_make_demo water --replace) >/dev/null 2>&1; then st_fail "make-demo must refuse when $f is a link"; return 1; fi
        [ "$(cat "$tmp/elsewhere/x")" = x ] || st_fail "make-demo must not write through the link $f" || return 1
        rm "$p/baseq2/$f"
    done
    command -v git >/dev/null 2>&1 || { echo "       make_demo_place: no git, skipped"; return 0; }
    mkdir -p "$r/bin" "$r/release"; git -C "$r" init -q; git -C "$r" config maintenance.auto false; printf '/release/\n' > "$r/.gitignore"; ln -s "$root/src" "$r/src"
    cp "$tmp/fake-ok" "$r/bin/quake2"; cp "$tmp/fake-ok" "$r/release/quake2"
    rep=$( (root="$r" PINS_BIN="$r/bin/quake2" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "a write directory the repository tracks must be refused"; return 1; }
    case $rep in *"git does not ignore"*) ;; *) st_fail "the refusal must say git does not ignore it: $rep"; return 1;; esac
    (root="$r" PINS_BIN="$r/release/quake2" PINS_DRYRUN=1 cmd_make_demo water) >/dev/null 2>&1 || st_fail "the git-ignored release/ must be accepted" || return 1
    # a demos/ in the ignored release/ linked into a tracked directory of the repository
    mkdir -p "$r/release/baseq2" "$r/tracked"; ln -s "$r/tracked" "$r/release/baseq2/demos"
    rep=$( (root="$r" PINS_BIN="$r/release/quake2" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "a demos/ linked into a tracked directory must be refused"; return 1; }
    case $rep in *"tracked/water.dm2 inside this repository"*) ;; *) st_fail "the linked demos/ must be refused for its place: $rep"; return 1;; esac
    rm "$r/release/baseq2/demos"
}
st_make_demo_case() { # TASK70: a place spelled in another letter case is the same place
    local rep c="$tmp/case" ok='cp "'$tmp'/demo-ok.bin" "$f"; exit 0'; st_demo_file "$tmp/demo-ok.bin" 100 6 41
    mkdir -p "$c/GDCASE/baseq2/demos" "$c/GDCASE/bin" "$c/e3/baseq2"
    if [ ! -d "$c/gdcase" ]; then echo "       make_demo_case: $c is on a case-sensitive volume, skipped"; return 0; fi
    # the reviewers' fixtures: demos/ linked into the game data under another spelling, then no link
    fake_demo_engine "$c/e3/quake2" "$ok"; ln -s "$c/gdcase/baseq2/demos" "$c/e3/baseq2/demos"
    rep=$( (PINS_BASEDIR="$c/GDCASE" PINS_BIN="$c/e3/quake2" cmd_make_demo water) 2>&1 ) && { st_fail "a demos/ linked into PINS_BASEDIR in another case must be refused: $rep"; return 1; }
    case $rep in *"inside PINS_BASEDIR"*) ;; *) st_fail "the refusal must name PINS_BASEDIR: $rep"; return 1;; esac
    [ ! -e "$c/GDCASE/baseq2/demos/water.dm2" ] || st_fail "nothing may land in the game data" || return 1
    fake_demo_engine "$c/GDCASE/bin/quake2" "$ok"
    rep=$( (PINS_BASEDIR="$c/gdcase" PINS_BIN="$c/GDCASE/bin/quake2" cmd_make_demo water) 2>&1 ) && { st_fail "a binary inside PINS_BASEDIR in another case must be refused: $rep"; return 1; }
    case $rep in *"inside PINS_BASEDIR"*) ;; *) st_fail "the refusal must name PINS_BASEDIR: $rep"; return 1;; esac
    [ ! -e "$c/GDCASE/bin/baseq2" ] || st_fail "nothing may be written beside a binary in the game data" || return 1
    # the repository root spelled in another case
    command -v git >/dev/null 2>&1 || { echo "       make_demo_case: no git, repository case skipped"; return 0; }
    mkdir -p "$c/RP/bin"; git -C "$c/RP" init -q; git -C "$c/RP" config maintenance.auto false; printf '/release/\n' > "$c/RP/.gitignore"; ln -s "$root/src" "$c/RP/src"
    cp "$tmp/fake-ok" "$c/RP/bin/quake2"
    rep=$( (root="$c/rp" PINS_BIN="$c/RP/bin/quake2" PINS_DRYRUN=1 cmd_make_demo water) 2>&1 ) && { st_fail "a tracked write directory under another spelling of the repository must be refused: $rep"; return 1; }
    case $rep in *"git does not ignore"*) ;; *) st_fail "the refusal must say git does not ignore it: $rep"; return 1;; esac
}
st_demo_sum() { # TASK70: a demo beside the binary is part of the pin id
    rm -rf "$tmp/baseq2"
    local a b c w
    a=$(PINS_DEMO=water.dm2 run_id skywater 1); w=$(run_id world 1)
    mkdir -p "$tmp/baseq2/demos"; printf 'one' > "$tmp/baseq2/demos/water.dm2"
    b=$(PINS_DEMO=water.dm2 run_id skywater 1)
    printf 'two' > "$tmp/baseq2/demos/water.dm2"
    c=$(PINS_DEMO=water.dm2 run_id skywater 1)
    [ "$a" != "$b" ] && [ "$b" != "$c" ] || st_fail "the pin id must change with the demo beside the binary: $a $b $c" || return 1
    [ "$w" = "$(run_id world 1)" ] && [ "$w" = "$cid" ] || st_fail "a demo found only in the game data must keep its id" || return 1
    rm -rf "$tmp/baseq2"
}

# scratch_outside_git <name>: sets tmp to a fresh directory that check_store
# accepts, not inside a git work tree (TMPDIR may be in one), so it tries
# TMPDIR, then /tmp, then /var/tmp
scratch_outside_git() {
    local base t
    tmp=""
    for base in "${TMPDIR:-/tmp}" /tmp /var/tmp; do
        [ -d "$base" ] || continue
        t=$(mktemp -d "$base/$1.XXXXXX") || continue
        t=$(cd "$t" && pwd -P)
        if ! git -C "$t" rev-parse --is-inside-work-tree >/dev/null 2>&1; then tmp=$t; break; fi
        rm -rf "${t:?}"
    done
    [ -n "$tmp" ] || die "no scratch directory outside a git work tree under TMPDIR, /tmp or /var/tmp"
}

st_hidpi() { # TASK118: vid_highdpiaware 0 unless PINS_HIDPI=1, which alone changes the pin id
    local line v d1
    line=$(PINS_DRYRUN=1 cmd_record base world) || st_fail "a dry run of record must pass" || return 1
    case $line in *" +set s_initsound 0 +set vid_highdpiaware 0 +set pins_dir "*) ;; *) st_fail "record must pass vid_highdpiaware 0 without PINS_HIDPI: $line"; return 1;; esac
    case $(PINS_HIDPI=0 PINS_DRYRUN=1 cmd_record base world) in *" +set vid_highdpiaware 0 +set pins_dir "*) ;; *) st_fail "PINS_HIDPI=0 must pass vid_highdpiaware 0"; return 1;; esac
    case $(PINS_HIDPI=1 PINS_DRYRUN=1 cmd_record base world) in *" +set vid_highdpiaware 1 +set pins_dir "*) ;; *) st_fail "PINS_HIDPI=1 must pass vid_highdpiaware 1"; return 1;; esac
    # a pin made before PINS_HIDPI keeps its id: the hash input is the old one unless PINS_HIDPI=1
    [ "$(scenario_hash world)" = "$( { cat "$scen_dir/world.cfg"; echo "demo1.dm2 640x480 every=30"; demo_sum; } | cksum | awk '{print $1}')" ] ||
        st_fail "without PINS_HIDPI the pin id must be the one made before it" || return 1
    [ "$(PINS_HIDPI=0 scenario_hash world)" = "$(scenario_hash world)" ] && [ "$(PINS_HIDPI= scenario_hash world)" = "$(scenario_hash world)" ] ||
        st_fail "PINS_HIDPI=0 or empty must keep the pin id" || return 1
    [ "$(PINS_HIDPI=1 scenario_hash world)" != "$(scenario_hash world)" ] || st_fail "PINS_HIDPI=1 must change the pin id" || return 1
    for v in 2 yes true -1 01 00 ' 1' '1 ' '1;quit'; do
        if (PINS_HIDPI="$v" PINS_DRYRUN=1 cmd_record base world) >/dev/null 2>&1; then st_fail "PINS_HIDPI='$v' must be refused by record"; return 1; fi
        # hidpi fails closed by itself, for a caller that skips check_hidpi
        if (PINS_HIDPI="$v" hidpi) >/dev/null 2>&1; then st_fail "hidpi must die on PINS_HIDPI='$v'"; return 1; fi
        if (PINS_HIDPI="$v" scenario_hash world) >/dev/null 2>&1; then st_fail "scenario_hash must die on PINS_HIDPI='$v'"; return 1; fi
        if (PINS_HIDPI="$v" run_id world 1) >/dev/null 2>&1; then st_fail "run_id must die on PINS_HIDPI='$v'"; return 1; fi
        if (PINS_HIDPI="$v" build_args base world /x; echo "${engine_args[*]}") >/dev/null 2>&1; then
            st_fail "build_args must die on PINS_HIDPI='$v'"; return 1; fi
        if (PINS_HIDPI="$v" build_demo_args water; echo "${engine_args[*]}") >/dev/null 2>&1; then
            st_fail "build_demo_args must die on PINS_HIDPI='$v'"; return 1; fi
    done
    [ "$(PINS_HIDPI= hidpi)" = 0 ] && [ "$(PINS_HIDPI=0 hidpi)" = 0 ] && [ "$(PINS_HIDPI=1 hidpi)" = 1 ] &&
        [ "$(unset PINS_HIDPI; hidpi)" = 0 ] || st_fail "hidpi must give 0 unset, empty or 0 and 1 for 1" || return 1
    # the record writes the value beside its frames, the id tells the two apart
    PINS_BASEDIR="$tmp/gd" cmd_record base world >/dev/null || st_fail "record must pass" || return 1
    PINS_HIDPI=1 PINS_BASEDIR="$tmp/gd" cmd_record base world >/dev/null || st_fail "record with PINS_HIDPI=1 must pass" || return 1
    d1="$PINS_STORE/world/base/$(PINS_HIDPI=1 run_id world 1)"
    grep -qx "hidpi 0" "$PINS_STORE/world/base/$cid/settings.txt" && grep -qx "hidpi 1" "$d1/settings.txt" &&
        [ -f "$PINS_STORE/world/base/$cid/complete" ] && [ -f "$d1/complete" ] ||
        st_fail "settings.txt must hold hidpi 0 and hidpi 1 in two complete pins" || return 1
    # compare finds the candidate of these settings, and refuses a value it cannot place
    fixture soft ref "$tmp/a.tga"
    (cmd_compare base world --ref soft --ref-id ref) >/dev/null 2>&1 || st_fail "compare without PINS_HIDPI must pass" || return 1
    (PINS_HIDPI=1 cmd_compare base world --ref soft --ref-id ref) >/dev/null 2>&1 || st_fail "compare with PINS_HIDPI=1 must pass" || return 1
    for v in 2 yes ' 1'; do
        if (PINS_HIDPI="$v" cmd_compare base world --ref soft --ref-id ref) >/dev/null 2>&1; then st_fail "PINS_HIDPI='$v' must be refused by compare"; return 1; fi
    done
    # replay: never PINS_HIDPI=1, always vid_highdpiaware 0, and says so in replay.txt
    trace_fixture base rec1
    PINS_HIDPI=1 replay_no "replay takes no PINS_HIDPI=1" soft world --trace-of base || return 1
    PINS_HIDPI=2 replay_no "PINS_HIDPI must be 0 or 1" soft world --trace-of base || return 1
    case $(PINS_HIDPI=0 PINS_DRYRUN=1 cmd_replay soft world --trace-of base) in *" +set s_initsound 0 +set vid_highdpiaware 0 +set pins_dir "*) ;;
        *) st_fail "replay must pass vid_highdpiaware 0"; return 1;; esac
    PINS_BASEDIR="$tmp/gd" cmd_replay soft world --trace-of base >/dev/null || st_fail "the replay must pass" || return 1
    grep -qx 'hidpi 0' "$(phys_dir "$PINS_STORE")/world/soft/$(engine_sha)-replay-base-rec1/replay.txt" || st_fail "replay.txt must say hidpi 0" || return 1
    # make-demo passes the same value
    case $(PINS_BASEDIR="$tmp/gd" PINS_DRYRUN=1 cmd_make_demo water) in *" +set s_initsound 0 +set vid_highdpiaware 0 +set vid_pauseonfocuslost 0 "*) ;;
        *) st_fail "make-demo must pass vid_highdpiaware 0 without PINS_HIDPI"; return 1;; esac
    case $(PINS_HIDPI=1 PINS_BASEDIR="$tmp/gd" PINS_DRYRUN=1 cmd_make_demo water) in *" +set vid_highdpiaware 1 +set vid_pauseonfocuslost 0 "*) ;;
        *) st_fail "make-demo must pass vid_highdpiaware 1 with PINS_HIDPI=1"; return 1;; esac
    if (PINS_HIDPI=yes PINS_BASEDIR="$tmp/gd" PINS_DRYRUN=1 cmd_make_demo water) >/dev/null 2>&1; then st_fail "make-demo must refuse PINS_HIDPI=yes"; return 1; fi
}

cmd_selftest() {
    export SUPERVISE_LEDGER=/dev/null # what the selftest starts is no use of the supervisor (TASK232)
    # the selftest must not depend on, or act on, the caller's environment
    unset PINS_BIN PINS_BASEDIR PINS_DEMO PINS_WIDTH PINS_HEIGHT PINS_EVERY PINS_TIMEOUT PINS_DRYRUN PINS_STORE PINS_DIFF PINS_TRACE PINS_SEED PINS_HIDPI
    unset $(git rev-parse --local-env-vars 2>/dev/null) # nor on an inherited GIT_DIR
    scratch_outside_git pins
    _ok=0
    trap '_rc=$?; rm -rf "$tmp"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
    export PINS_STORE="$tmp/store"
    diff=$(difftool)
    "$diff" --gen "$tmp/a.tga" 64 48 1 && "$diff" --perturb "$tmp/a.tga" "$tmp/b.tga" 3 && "$diff" --perturb "$tmp/a.tga" "$tmp/c.tga" 60
    "$diff" --gen "$tmp/d.tga" 32 32 1
    "$diff" --gen "$tmp/big.tga" 640 480 1
    "$diff" --block "$tmp/big.tga" "$tmp/bigblock.tga" 100 100 77 77 255 2>/dev/null || cp "$tmp/big.tga" "$tmp/bigblock.tga"
    mkdir -p "$tmp/gd/baseq2"
    # the trace a fake engine writes beside its frame (FAKE_NOTRACE=1: none), one that draws exactly what demo1's table declares
    mkdir -p "$(store)/bin"
    local ts; ts=$(textscan) && "$ts" --make-table "$tmp/ok.q2r" "$root/scripts/pins/text/demo1.dm2-every30.txt" >/dev/null 2>&1 || die "selftest: cannot make the stub trace"
    export FAKE_TRACE="$tmp/ok.q2r"
    fake_engine "$tmp/fake-ok" - 'exit 0'
    fake_engine "$tmp/fake-crash" - 'exit 139'
    fake_engine "$tmp/fake-other" soft 'exit 0'
    fake_engine "$tmp/fake-hang" - 'trap "exit 0" TERM; while :; do sleep 1; done'
    fake_engine "$tmp/fake-drop" - 'echo "Error: Couldn'"'"'t open demos/x.dm2"; exit 1'
    export PINS_BIN="$tmp/fake-ok"
    cid=$(run_id world 1)
    tver=$(src_define src/client/vid/header/refrecord.h REFREC_VERSION); tapi=$(src_define src/client/vid/header/ref.h API_VERSION)
    [ -n "$tver" ] && [ -n "$tapi" ] || die "selftest: cannot read REFREC_VERSION and API_VERSION"
    local c failed="" cases="framediff framediff_block framediff_mask compare_basic compare_bad_threshold ref_mtime missing_frame self_compare
        two_runs references incomplete record_engine frame_count log_line fallback_line timeout fallback names cmdline thresholds scenarios argcount frame_failed list
        scenario_lines store_place fast_fail demo_name replace engine_id usage hidpi
        replay_args replay_pick replay_refused replay_header replay_place replay_run replay_keep replay_fail replay_compare
        replay_tools
        make_demo_args make_demo_script make_demo_run make_demo_place make_demo_case demo_sum
        footprint footprint_band footprint_cmd where footprint_guards content_tags"
    # "selftest <case>..." runs only those cases (each must be one of the list)
    if [ $# -gt 0 ]; then
        for c in "$@"; do case " $(echo $cases) " in *" $c "*) ;; *) die "no selftest case '$c'";; esac; done
        cases="$*"
    fi
    for c in $cases; do
        rm -rf "$PINS_STORE/world"
        if ( set -e; "st_$c" ); then echo "  ok   $c"; else echo "  FAIL $c"; failed="$failed $c"; fi
    done
    [ -z "$failed" ] || die "selftest failed:$failed"
    echo "pins selftest: ok"
}

# lock_self <label> <command> [args...]: the host lock (docs/plans/bench-harness.md,
# "The host lock"). Unless it is off, runs this script again with <command>
# [args...] as one hold of "scripts/bench/bench.sh lock run <label>", so no
# timing run on this host shares the machine with the engine runs and builds
# below. It is off, with one line on stderr that names why, with
# BENCH_LOCK=0, on GitHub Actions (CI=true and GITHUB_ACTIONS=true: a runner
# has no other lanes), with no scripts/bench/bench.sh in this tree, and with
# no directory for its state (BENCH_STATE, XDG_CACHE_HOME and HOME all
# unset). Under a caller that holds the lock already (BENCH_LOCK_TOKEN: the
# gate running the selftest) bench.sh passes straight through. The run under
# the lock comes back here with BENCH_LOCK_ENTRY=<label> (cleared at once)
# and goes on. A dry run (PINS_DRYRUN) builds and runs nothing and takes no
# lock; neither do check-content, list and the evidence encoder's commands.
lock_self() {
    local label=$1 entry=${BENCH_LOCK_ENTRY:-} off; shift
    unset BENCH_LOCK_ENTRY
    if [ "$entry" = "$label" ] && [ -n "${BENCH_LOCK_TOKEN:-}" ]; then return 0; fi
    if [ "${BENCH_LOCK:-}" = 0 ]; then
        off="BENCH_LOCK=0"
    elif [ "${CI:-}" = true ] && [ "${GITHUB_ACTIONS:-}" = true ]; then
        off="CI (GITHUB_ACTIONS=true)"
    elif [ ! -f "$root/scripts/bench/bench.sh" ]; then
        off="no bench core (scripts/bench/bench.sh)"
    elif [ -z "${BENCH_STATE:-}${XDG_CACHE_HOME:-}${HOME:-}" ]; then
        off="no state directory (BENCH_STATE, XDG_CACHE_HOME and HOME unset)"
    else
        exec sh "$root/scripts/bench/bench.sh" lock run "$label" -- env BENCH_LOCK_ENTRY="$label" /bin/bash "$root/scripts/pins.sh" "$@"
    fi
    echo "pins: the host lock is off: $off" >&2
}

case "${1:-}" in
    record)   [ $# -ge 3 ] || die "usage: pins.sh record <renderer> <scenario> [--run N] [--replace]"; [ -n "${PINS_DRYRUN:-}" ] || lock_self pins-record "$@"; shift; cmd_record "$@";;
    compare)  [ $# -ge 3 ] || die "usage: pins.sh compare <renderer> <scenario> [--ref r] [--ref-id d] [--run N | --cand-id d] [--threshold t] [--bad-threshold b]"; lock_self pins-compare "$@"; shift; cmd_compare "$@";;
    references) [ $# -ge 2 ] || die "usage: pins.sh references <set> [--ref <renderer>] [--scenario <s>] [--record]"; lock_self pins-references "$@"; shift; cmd_references "$@";;
    replay)   [ $# -ge 3 ] || die "usage: pins.sh replay <renderer> <scenario> [--trace-of r] [--ref-id d] [--run N] [--replace]"; [ -n "${PINS_DRYRUN:-}" ] || lock_self pins-replay "$@"; shift; cmd_replay "$@";;
    footprint) [ $# -ge 4 ] || die "usage: pins.sh footprint <scenario> --off <dir|id> --on <dir|id> [--renderer r] [--mask-dir d] [--delta n] [--band 'metric lo..hi']... [--out dir]"; lock_self pins-footprint "$@"; shift; cmd_footprint "$@";;
    where)    [ $# -ge 4 ] || die "usage: pins.sh where <scenario> --off <dir|id> --on <dir|id> --out <dir> [--renderer r] [--mask-dir d] [--top N] [--delta n]"; lock_self pins-where "$@"; shift; cmd_where "$@";;
    check-content) check_content "$scen_dir/README.md" "$scen_dir" || exit 1; echo "pins: content tags ok";;
    make-demo) [ $# -ge 2 ] || die "usage: pins.sh make-demo <name> [--replace]"; [ -n "${PINS_DRYRUN:-}" ] || lock_self pins-make-demo "$@"; shift; cmd_make_demo "$@";;
    check-text) shift; cmd_check_text "$@";;
    scenario-args) [ $# -eq 2 ] || die "usage: pins.sh scenario-args <scenario.cfg>"; scenario_sets "$2" "$2";;
    judge-log) [ $# -ge 3 ] || die "usage: pins.sh judge-log <scenario.cfg> <log> [line...]"; shift; cmd_judge_log "$@";;
    timing-refusals) [ $# -eq 1 ] || die "usage: pins.sh timing-refusals"; fallback_timing;;
    list)     cmd_list;;
    selftest) lock_self pins-selftest "$@"; shift; cmd_selftest "$@";;
    evidence) lock_self pins-evidence "$@"; shift; cmd_evidence "$@";;
    evidence-publish) shift; cmd_evidence_publish "$@";;
    evidence-selftest) cmd_evidence_selftest;;
    *) usage; exit 1;;
esac
_ok=1
