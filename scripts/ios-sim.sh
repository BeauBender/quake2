#!/bin/bash
# scripts/ios-sim.sh -- the iOS simulator app on a throwaway device (TASK146).
#
#   scripts/ios-sim.sh smoke --out DIR
#   scripts/ios-sim.sh run --out DIR [--data DIR | --no-data] [--launch "ARGS"]... [--shot SECONDS] [--background SECONDS] [--toggle N]
#   scripts/ios-sim.sh selftest
#
# smoke: writes the synthetic data (scripts/ios/smokepak.py, no id Software
# content) to a scratch directory, builds "make ios IOS_BUNDLE_DATA=<it>"
# with IOS_ROOT=DIR/build, creates a device of its own with "simctl create"
# (IOS_SIM_TYPE, default "iPhone 17", on IOS_SIM_RUNTIME, default the newest
# available iOS runtime that lists that device type; on a version tie the
# one that lists the most types, and a runtime with no list counts as
# general; a version or name in IOS_SIM_RUNTIME is picked the same way
# among the runtimes it matches, a runtime that does not list the type is
# skipped, and a candidate with no numeric version is refused by name;
# IOS_SIM_SDK=appletvsimulator, TASK23, builds for the Apple TV simulator
# and picks among the tvOS runtimes, the default type "Apple TV 4K (4th
# generation)"; IOS_SIM_SDK=xrsimulator, TASK175, builds for the Apple
# Vision Pro simulator and picks among the visionOS (xrOS) runtimes, the
# default type "Apple Vision Pro"; any IOS_SIM_SDK but iphonesimulator or
# those is refused),
# boots it, installs the app and launches it with
# --console-pty and Metal's validation layer (SIMCTL_CHILD_MTL_DEBUG_LAYER=1)
# on "+set vid_renderer metal" and "+exec smoke.cfg" (written into the
# data: about 30 frames, "screenshot tga", then a loop at the console that
# runs what this script writes for it, FIX207): once the engine's log shows
# the frame written it takes the simulator's screenshot of the app
# (DIR/app.png), then on an iPhone or iPad has the app ask for landscape
# and for portrait again (ios_orientation), each once the log shows the
# last one done, then has it quit (TASK147; one that has not by the run's
# limit is terminated, and fails). Every wait is wall time. It then copies the
# engine's own log (qconsole.log, logfile 2) and frame from the app's data
# container to DIR/engine.log and DIR/q2_0000.tga and decides from those,
# from the simulator's own screenshot (its screen size) and from the
# device lists:
#   - the linked-in ref_metal, the Metal device and family lines (with
#     no family from apple5 on, ref_metal's line that the simulator does
#     not check that floor), a Drawable size of the screen in pixels
#     and "Wrote q2_0000.tga" are in engine.log;
#   - the window opened as the screen was before the launch, which on a
#     new iPhone or iPad is portrait; there each of the two turns left the
#     window turned, a live Drawable size that is the window less the
#     insets, and no vid_restart; the second brought back the start's
#     window and, within 2 pixels, its insets (FIX207; one line for each
#     turn gives its window, insets and drawable);
#   - the frame is that size and not one colour;
#   - the screen's safe area (TASK147): engine.log's "safe area" line
#     gives the window in pixels, which is the screen's size, and the
#     insets; "Drawable size:" is the window less the insets; the frame
#     is the window's size on an iPhone or iPad (TASK352) and the safe
#     rectangle's elsewhere; in DIR/app.png every pixel outside the safe
#     rectangle is black while the rectangle holds the console (not
#     black; the console has no world to show in the insets); and the
#     frame's part of it is the frame q2_0000.tga pixel for pixel, each
#     channel within 8 (a colour conversion), so a stretched, cropped or
#     shifted present fails (the smoke data's console is its background
#     alone, scripts/ios/smokepak.py);
#   - the app ended through its own quit path (TASK147): engine.log has
#     Com_Quit's "shutting down" line and after it the renderer's close
#     (its metal_stats line); a signal or a crash leaves neither;
#   - at most one vid_restart (each loads the renderer again, so its
#     "refresher initialization" line is counted): a fresh window that is
#     measured before UIKit's first layout gets its insets in one later
#     SDL_EVENT_WINDOW_SAFE_AREA_CHANGED (safeAreaInsetsDidChange in
#     SDL_uikitview.m), which may restart the video once; more is a loop;
#   - Metal's validation layer was on (its line in the app's own output,
#     DIR/console.log), no validation message, and 0 failed command
#     buffers in ref_metal's metal_stats line;
#   - the device lists (DIR/devices.{before,created,after}.json, each
#     "simctl list devices -j"): this run's device is in the list taken
#     after "simctl create", not in the one before and not in the one
#     after. Other devices come and go (the owner's Xcode Previews
#     devices): one listed before the run and missing after it is a
#     warning naming its UDID, never a failure. This script's own
#     mutating simctl calls (shutdown, delete, erase, uninstall,
#     terminate, boot, bootstatus -b, install, launch, and the lookup of
#     a lost device) name only this run's
#     UDID, never one of the others. A list that fails, cannot be read or
#     names no device is a failure.
#
# run (TASK149): what smoke does up to the launch, without the scripted
# quit and the decisions: the app on the throwaway device for a person to
# look at (the device is shut down and deleted when the app ends, or past
# IOS_SIM_RUN_SECONDS). The paks go where a person puts them on a device,
# the app's data container, Documents/baseq2/ (simctl get_app_container
# <udid> <id> data); the engine finds them there with no option:
#   without --data: the synthetic data in the bundle, as smoke does;
#   --data DIR: DIR/baseq2/*.pak, and players/, video/ and music/ of
#     DIR/baseq2 when present, are copied into Documents/baseq2/; the
#     bundle holds no data; nothing is copied anywhere else. DIR must hold
#     baseq2/ with at least one .pak, or the run does not start;
#   --no-data: no data at all (the missing-data alert).
# Each --launch "ARGS" is one start of the app, in order, on the same
# device and container (a setting or a save is read back by the next
# one); ARGS are engine arguments, split at spaces. With none, one start
# with no argument, the app until the person quits it. Each word of ARGS
# is passed as it is (a * or ? matches no file). Each start's log is its
# own: Documents/baseq2/qconsole.log is removed before each start, so a
# start that writes none fails rather than being judged by the last one's.
# A start that ended on its own must show its own quit path, each line
# whole: Com_Quit's "shutting down" line in its engine log (engine.<n>.log,
# the engine's own, not the launcher's output), or, for a start with no
# game data, the alert's whole text there (VID_CheckGameData, which quits
# through Sys_Quit and never prints that line) and, in the app's own
# output (console.<n>.log), the alert's text and then Sys_Quit's last line
# ("------------------------------------") as the last line of the
# engine's output (Com_Printf prints the same dashes at startup and in
# the shutdown; empty lines and the launch client's pid line do not
# count), which a crash in the shutdown after the alert never reaches.
# Without either the app was killed or crashed, and the run fails. --shot SECONDS:
# a simctl screenshot that long after each start (DIR/screen.<n>.png),
# then simctl terminate (that start needs no quit path; an app that ended
# before the shot says so and takes none). After each start DIR/engine.<n>.log is the
# engine's own log (qconsole.log), DIR/documents.<n>.list the files of
# Documents/baseq2/ with their sizes (names, never contents) and
# DIR/frames.<n>/ its scrnshot/ files. With --data these hold the
# owner's data: DIR is the artifacts folder, never published.
# --background SECONDS (TASK148): simctl has no Home button, so a start of
# the app is sent to the background the way a person leaves it: another
# app (com.apple.Preferences; on tvOS com.apple.TVSettings; IOS_SIM_BACKGROUND_APP
# names another) is launched IOS_SIM_BACKGROUND_AFTER (15)
# seconds after the start, the script waits SECONDS of wall time, and
# launches the app again, which brings the running process back to the
# front. --shot then counts from that return. What the app saw is in its
# own log (engine.<n>.log), not in this script's output; with --background
# the shot is always taken (0 s after the return when none is given), and
# DIR/oslog.<n>.txt is the system's log of the app (simctl spawn log show).
# --toggle N (TASK200, the iPhone Duo; needs --shot): after the shot, N times
# the outer display ("primary") is powered off and on again (simctl io
# screenConfig, the only lever on the two screens), and after each switch the
# display that is on is shot as a BMP and its lit pixels counted; a state
# under 10% lit, a launcher crash (unless IOS_SIM_LAUNCHER_CRASH_OK=1) or an
# ended app fails the run; N is at most 999 (toggle_screens;
# docs/runbook/TASK200.md).
#
# selftest: runs "smoke" against a fake xcrun and a fake make (no
# simulator, no build, seconds) and checks its rules: a hung "simctl
# list" is timed out, a failed or empty device list fails, another device
# appearing meanwhile passes, a device from before that disappears warns and passes,
# a mutating simctl call naming any UDID but this run's fails,
# this run's device left behind fails, the device of a create that timed
# out is deleted, a create whose UDID is not listed after it, or was
# listed before it, fails (and leaves that device alone), ref_metal's
# floor refusal fails, a drawable that is not the window less the insets
# fails, a screenshot with a lit pixel outside the safe rectangle fails,
# one with nothing inside it fails, a stretched, cropped or shifted one
# fails and one within the colour tolerance passes, a window that opened
# turned from the screen, that does not turn, that turns by a vid_restart,
# whose drawable stays or whose insets do not come back fails (3 pixels off;
# 2 off passes), a window line with a field that is not digits is no window
# line (and its text is not run), and so does fail a
# screenshot taken after the app was let on, a hung get_app_container is
# timed out within the run's limit, an app killed, crashed, not quitting or
# not closing its renderer fails, one vid_restart passes and two fail, and a
# limit that is not digits is refused; for run:
# the synthetic data without --data, the pak and the three folders of
# --data copied into Documents/baseq2 and nothing else (not a stray file,
# not another folder, not the bundle), a --data without baseq2 or without
# a pak refused before a device is made, a container that cannot be found
# fails and still deletes the device, an app that outlives
# IOS_SIM_RUN_SECONDS is terminated and fails, each --launch is a start
# with its own log and listing, --shot ends the app and keeps the frame,
# --background launches the other app and the app again, in that order; a
# --launch word is not glob-expanded; a start that ended on its own with no
# quit path in its log fails, one the shot ended does not, and an app that
# ended before the shot says so; the missing-data quit passes, with or
# without the rename sentence, while that text's opening sentence alone or
# inside a longer line fails, and so does a crash after the alert (no
# Sys_Quit line, or a shutdown dash line followed by more output), and so does an alert whose text never reached the app's stdout; a second start that dies before it prints fails, not
# judged by the first one's log; the runtime pick follows one rule, in the
# default and within a version or name given; a bad version names its
# runtime and a runtime that cannot be a candidate is skipped; --toggle shoots
# the display that is on after each switch and fails on one that shows nothing,
# a launcher crash (passes with IOS_SIM_LAUNCHER_CRASH_OK=1), an app that ended
# during the switch's wait, a compressed BMP or one whose pixels start inside
# its header, and switches that pass the run's limit; refuses a count over 999
# and a wait over 4 digits; and five mutants of it (a switch skipped, a
# lit-pixel check that always passes, no cap on the count, no check of the app,
# no limit) are each caught by their own case.
# tests/check-ios.sh runs it.
#
# Limits, in seconds (digits only, or the script refuses):
# --background and IOS_SIM_SETTLE_SECONDS (at most 4 digits each),
# IOS_SIM_BOOT_SECONDS (300), IOS_SIM_SMOKE_SECONDS (180, the app's run),
# IOS_SIM_LIST_SECONDS (60, each "simctl list"), IOS_SIM_CREATE_SECONDS
# (120), IOS_SIM_RUN_SECONDS (3600, each start of "run"), IOS_SIM_TOGGLE_SECONDS
# (8, at most 4 digits, each --toggle switch's wait before its shot; the
# switches count against IOS_SIM_RUN_SECONDS).
#
# The launcher (TASK180, both modes, every SDK): before the device is deleted
# the script prints one line about the device's launcher process (SpringBoard
# on iOS, PineBoard on tvOS, SurfBoard on visionOS), read from the device's own launchd
# ("simctl spawn <udid> launchctl list", this run's UDID only): a baseline
# after the boot against the same read at the end.
#   launcher: no crash
#   launcher: <n> crash(es): <process>, pid <old> -> <new>, last exit status <s>, seen at <time>
#   launcher: 1 crash(es) before the run: <process>, pid <n>, last exit status <s>, seen at <time>
#   launcher: unknown (<reason>)
# A crash (a device this run created boots with last exit status 0, so any
# other baseline is a crash before the run), and an unknown (the device did
# not boot, cannot be queried, the baseline could
# not be read, the launcher is not listed or not running at the start), fail
# the run, as bad as a missing frame: an unknown is never a pass.
# IOS_SIM_LAUNCHER_CRASH_OK=1 reports the line and lets every failing line pass. The count
# is 1: launchd keeps the last exit only. A run that stops early prints the
# line too, and the device is shut down and deleted on every path.
# IOS_SIM_DISPLAY (TASK172): the display each "simctl io screenshot" takes,
# passed as --display. A device with two integrated displays (the iPhone
# Duo: "primary", the outer, and "primary-1", the inner) has no default one
# and simctl refuses a screenshot without it. Unset, no --display is given.
#
# Rules: every wait is bounded; the app is watched by its PID; nothing is
# killed but a PID this script started, and the app only through "simctl
# terminate" on this script's device; no other device is touched (the
# trap shuts down and deletes this one by its UDID); DIR must be outside
# the checkout, and the build goes to DIR/build, never to release/ or
# debug/. A failed build, list, create, install or launch is a failure,
# not a skip.
set -u
set -o pipefail
export LC_ALL=C

repo=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
self=$(cd "$(dirname "$0")" && pwd -P)/$(basename "$0") || exit 1
. "$repo/scripts/lib/ios-data.sh" || exit 1
die() { echo "ios-sim: $*" >&2; exit 1; }
usage()
{
	echo "usage: scripts/ios-sim.sh smoke --out DIR" >&2
	echo "       scripts/ios-sim.sh run --out DIR [--data DIR | --no-data] [--launch \"ARGS\"]... [--shot SECONDS] [--background SECONDS] [--toggle N]" >&2
	echo "       scripts/ios-sim.sh selftest" >&2
	exit 2
}
uuid_re='[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}'

# mono_s: whole seconds since the boot, a clock that a step of the wall clock does not move
# (FIX342). bash 3.2's SECONDS and "date +%s" are wall time, and on a loaded VM timed sets the wall
# clock ahead by hundreds of seconds at once when the guest's clock has fallen behind (402 s and
# 944 s on 2026-12-10); the kernel moves kern.boottime by the same step, so the wall time less the
# boot time is the uptime, the clock the supervisor's deadlines run on. The boot time is read on
# both sides of the date, and a step between the reads reads again (5 tries); false when it cannot
# be read. /usr/sbin is searched last, so a PATH without it still finds sysctl
mono_s()
{
	local b1 b2 now n=0
	while [ "$n" -lt 5 ]; do
		b1=$(PATH="$PATH:/usr/sbin" sysctl -n kern.boottime 2>/dev/null) || return 1
		now=$(date +%s) || return 1
		b2=$(PATH="$PATH:/usr/sbin" sysctl -n kern.boottime 2>/dev/null) || return 1
		if [ "$b1" = "$b2" ]; then
			b1=${b1#*sec = }
			b1=${b1%%,*}
			case $b1$now in
			''|*[!0-9]*) return 1 ;;
			esac
			echo $((now - b1))
			return 0
		fi
		n=$((n + 1))
	done
	return 1
}

# The one bounded-run primitive (FIX122): bench_bounded and
# bench_stop_group, and the process supervisor under them (TASK221), run a
# command in its own process group and stop that whole group, so a child
# that simctl leaves behind is stopped too, and no pid this script did not
# start is signalled.
[ -r "$repo/scripts/bench/core/common.sh" ] || die "no bounded-run primitive at scripts/bench/core/common.sh"
. "$repo/scripts/bench/core/common.sh"
exec 8>&-

# bounded <seconds> <log> [-e <err>] <command>...: runs it through
# bench_bounded: past the bound its group gets TERM, 5 s of grace, then
# SIGKILL, and it fails with 124; its output goes to <log>, its errors there
# too or to <err>. The child's PID is BENCH_BOUNDED_PID while it runs, so
# the trap's cleanup stops its group when a signal ends the script mid-call
# (FIX131)
bounded()
{
	local limit=$1 log=$2 err=$2 status=0 given=$1
	shift 2
	if [ "${1:-}" = -e ]; then
		err=$2
		shift 2
	fi
	case $limit in
	''|*[!0-9]*) echo "ios-sim: bounded: not a number of seconds: $limit" >&2; return 2 ;;
	esac
	limit=${limit#"${limit%%[!0]*}"}
	[ -n "$limit" ] || limit=0
	bench_is_uint "$limit" || { echo "ios-sim: bounded: not a number of seconds of at most 9 digits: $given" >&2; return 2; }
	BENCH_STOP_GRACE=5
	bench_bounded "$limit" bench_to "$log" "$err" "$@" || status=$?
	case $BENCH_BOUNDED_HOW in
	wall|untold)
		echo "ios-sim: timed out after $limit s: $*" >&2
		return 124
		;;
	esac
	return $status
}

# spawn_launch <log> <command>...: the launch client under the process
# supervisor (TASK221 slice 3), in the background, its output and the
# supervisor's own lines to <log>; lpid is the supervisor's pid, which lives
# while anything of the client's process group runs. A signal that comes
# before lpid is stored leaves the supervisor to its parent watch: it stops
# the group once this script has exited (parent-gone)
spawn_launch()
{
	local log=$1
	shift
	bench_sv
	"$BENCH_SV" --grace 5 -- "$@" < /dev/null > "$log" 2>&1 &
	lpid=$!
}

# await_launch <seconds>: waits that long at most (whole seconds) for the
# launch client's supervisor to end, and collects it; false while it runs.
# Once it is collected lpid is cleared at once, so the EXIT trap's cleanup
# never signals a pid this script has reaped (review round 1, security N1)
await_launch()
{
	local n=0
	while bench_pid_alive "$lpid"; do
		[ "$n" -lt "$1" ] || return 1
		sleep 1
		n=$((n + 1))
	done
	wait "$lpid" 2>/dev/null || :
	lpid=
}

# stop_spawned <pid>: ends the launch client spawn_launch started as <pid>,
# with its whole process group: the stop to its supervisor, which sends the
# group TERM, 5 s of grace, then SIGKILL, and a wait for it (sv_stop)
stop_spawned()
{
	SV_PID=$1
	sv_stop || [ "$?" -ne 126 ] || echo "ios-sim: the launch client's process group could not be emptied; it may still run" >&2
}

# on_signal <status>: the INT, TERM and HUP trap; the EXIT trap's cleanup
# stops what this script started
on_signal()
{
	if bench_deferred "$1"; then return 0; fi
	exit "$1"
}

# ---- selftest: the smoke against a fake xcrun and make -------------------

selftest()
{
	export SUPERVISE_LEDGER=/dev/null # what the selftest starts is no use of the supervisor (TASK232)
	unset ST_SELF ST_CMD ST_CWD ST_OUTER # set by a case for its own run, never by the caller
	sroot=$(mktemp -d "${TMPDIR:-/tmp}/ios-sim-selftest.XXXXXX") || die "no scratch directory"
	_ok=0
	trap '_rc=$?; rm -rf "${sroot:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	mkdir -p "${sroot:?}/bin" || die "cannot create $sroot/bin"
	cat > "${sroot:?}/bin/xcrun" <<'EOF'
#!/bin/bash
# the fake xcrun of "scripts/ios-sim.sh selftest": simctl on the device
# list in $FAKE_STATE/devices ("<udid> <name>" lines), FAKE_SCENARIO
st=${FAKE_STATE:?}
sc=${FAKE_SCENARIO:-extra}
printf '%s\n' "$*" >> "$st/calls"
[ "${1:-}" = simctl ] || { echo "fake xcrun: simctl only" >&2; exit 1; }
shift
drop() { awk -v u="$1" '$1 != u' "$st/devices" > "$st/devices.new" && mv "$st/devices.new" "$st/devices"; }
# hang <seconds>: this call hangs: it becomes a sleep whose command line, unique to its pid, is in
# hang.cmd, written before hang.pid, so that the selftest signals that pid only while it still runs it
hang() { echo "sleep $1.$$" > "$st/hang.cmd"; echo $$ > "$st/hang.pid"; exec sleep "$1.$$"; }
# decoy: fakedecoy, a stand-in the selftest starts that is not the hung call, alive until the case
# releases it (FIX189). It is in a process group of its own from the fork on: with job control, bash
# sets the child's group in the parent too, before $! is known, so a stop of the hung call's group can
# never reach it (decoy.pgid holds the group read then). It is named only once its traps are set
# (decoy.ready): its command line, unique to this call's pid, in decoy.cmd and its pid in decoy.pid; and
# hang.pid names it next, so that the selftest's check of the hung call must leave it running (FIX171).
# FAKE_DECOY=term, a mutant, then sends it a TERM
decoy() {
	local w=0 dpid
	set -m
	/bin/bash "${0%/*}/fakedecoy" "decoy.$$" < /dev/null > /dev/null 2>&1 &
	dpid=$!
	set +m
	ps -o pgid= -p "$dpid" | tr -d ' ' > "$st/decoy.pgid"
	while [ ! -e "$st/decoy.ready" ] && [ "$w" -lt 300 ]; do sleep 0.05; w=$((w + 1)); done
	echo "/bin/bash ${0%/*}/fakedecoy decoy.$$" > "$st/decoy.cmd"; echo "$dpid" > "$st/decoy.pid"
	[ "${FAKE_DECOY:-}" != term ] || kill -TERM "$dpid" # bounded-run: allowed: selftest: the term mutant signals the decoy the fake started
}
case ${1:-} in
list)
	case ${2:-} in
	devices)
		case $sc in
		hang) hang 30 ;;
		hangdecoy) [ -e "$st/decoy.pid" ] || { decoy; echo "sleep 30.$$" > "$st/hang.cmd"; cat "$st/decoy.pid" > "$st/hang.pid"; } ;;
		samename)
			# the run's device is yq2-ios-sim-<the pid of the ios-sim.sh under test>: this call runs
			# under bench_bounded's supervisor (TASK221), so that is the first ancestor whose command
			# runs ios-sim.sh, not always the parent; none within five steps fails the call
			if ! grep -q '^55555555-' "$st/devices"; then
				p=$PPID i=0
				until ps -o command= -p "$p" 2>/dev/null | grep -q 'ios-sim\.sh'; do
					i=$((i + 1))
					p=$(ps -o ppid= -p "$p" 2>/dev/null | tr -d ' ')
					if [ "$i" -ge 5 ] || [ -z "$p" ] || [ "$p" -le 1 ]; then
						echo "fake xcrun: samename: no ios-sim.sh among this call's ancestors" >&2
						exit 1
					fi
				done
				printf '%s\n' "55555555-5555-5555-5555-555555555555 yq2-ios-sim-$p" >> "$st/devices"
			fi
			;;
		empty) exit 0 ;;
		listfail) echo "fake xcrun: CoreSimulatorService is not running" >&2; exit 1 ;;
		esac
		python3 -I -c 'import json, sys
devs = []
for l in open(sys.argv[1]):
    u, n = l.rstrip("\n").split(" ", 1)
    devs.append({"udid": u, "name": n, "state": "Shutdown"})
print(json.dumps({"devices": {"com.apple.CoreSimulator.SimRuntime.iOS-27-2": devs}}))' "$st/devices" ;;
	devicetypes)
		i='{"name": "iPhone 17", "identifier": "com.apple.CoreSimulator.SimDeviceType.iPhone-17"}'
		tv='{"name": "Apple TV 4K (4th generation)", "identifier": "com.apple.CoreSimulator.SimDeviceType.Apple-TV-4K-4th-generation"}'
		# simctl's two Apple Vision Pro types (TASK175): the name is matched whole, so the default
		# "Apple Vision Pro" is the 4K one, which the visionOS runtime lists, not the 2732x2048 one first
		xr='{"name": "Apple Vision Pro (at 2732x2048)", "identifier": "com.apple.CoreSimulator.SimDeviceType.Apple-Vision-Pro"}, {"name": "Apple Vision Pro", "identifier": "com.apple.CoreSimulator.SimDeviceType.Apple-Vision-Pro-4K"}'
		case $sc in
		tvos|tvtypes) echo "{\"devicetypes\": [$i, $tv]}" ;;
		xros|xrtypes) echo "{\"devicetypes\": [$i, $xr]}" ;;
		*) echo "{\"devicetypes\": [$i]}" ;;
		esac ;;
	runtimes)
		g='{"isAvailable": true, "platform": "iOS", "version": "27.2", "name": "iOS 27.2", "identifier": "com.apple.CoreSimulator.SimRuntime.iOS-27-2", "supportedDeviceTypes": [{"identifier": "com.apple.CoreSimulator.SimDeviceType.iPhone-17"}, {"identifier": "com.apple.CoreSimulator.SimDeviceType.iPad-Pro"}]}'
		b='{"isAvailable": true, "platform": "iOS", "version": "%s", "name": "iOS %s bound", "identifier": "com.apple.CoreSimulator.SimRuntime.iOS-bound-%s", "supportedDeviceTypes": [{"identifier": "com.apple.CoreSimulator.SimDeviceType.iPhone19-4"}]}'
		case $sc in
		rttie) echo "{\"runtimes\": [$(printf "$b" 27.2 27.2 27.2), $g]}" ;;
		rtnewer) echo "{\"runtimes\": [$(printf "$b" 27.10 27.10 27.10), $g]}" ;;
		rttielist) echo "{\"runtimes\": [$(printf "$b" 27.2 27.2 27.2 | sed 's/iPhone19-4/iPhone-17/'), $g]}" ;;
		rtnolist) echo "{\"runtimes\": [$(printf "$b" 27.2 27.2 27.2 | sed 's/iPhone19-4/iPhone-17/'), $(printf '%s' "$g" | sed 's/, "supportedDeviceTypes.*}$/}/')]}" ;;
		rtnum) echo "{\"runtimes\": [$(printf '%s' "$g" | sed 's/27\.2/27.10/g'), $(printf '%s' "$g" | sed 's/27\.2/27.9/g; s/iOS-27-2/iOS-27-9/')]}" ;;
		rtnone) echo "{\"runtimes\": [$(printf "$b" 27.2 27.2 27.2)]}" ;;
		rtempty) echo '{"runtimes": []}' ;;
		rtbadnon) echo "{\"runtimes\": [$(printf "$b" x x x), $g]}" ;;
		rtbadver) echo '{"runtimes": [{"isAvailable": true, "platform": "iOS", "version": "x", "name": "iOS x", "identifier": "com.apple.CoreSimulator.SimRuntime.iOS-x"}]}' ;;
		# the Apple TV runtime next to the iOS one (TASK23); tvtypes: the Apple TV type, only iOS runtimes
		tvos) echo "{\"runtimes\": [$g, {\"isAvailable\": true, \"platform\": \"tvOS\", \"version\": \"27.2\", \"name\": \"tvOS 27.2\", \"identifier\": \"com.apple.CoreSimulator.SimRuntime.tvOS-27-2\", \"supportedDeviceTypes\": [{\"identifier\": \"com.apple.CoreSimulator.SimDeviceType.Apple-TV-4K-4th-generation\"}]}]}" ;;
		tvtypes) echo "{\"runtimes\": [$g]}" ;;
		# the visionOS runtime next to the iOS one (TASK175; its platform is "xrOS"); xrtypes: the
		# Apple Vision Pro type, only iOS runtimes
		xros) echo "{\"runtimes\": [$g, {\"isAvailable\": true, \"platform\": \"xrOS\", \"version\": \"27.2\", \"name\": \"visionOS 27.2\", \"identifier\": \"com.apple.CoreSimulator.SimRuntime.xrOS-27-2\", \"supportedDeviceTypes\": [{\"identifier\": \"com.apple.CoreSimulator.SimDeviceType.Apple-Vision-Pro-4K\"}]}]}" ;;
		xrtypes) echo "{\"runtimes\": [$g]}" ;;
		*) echo '{"runtimes": [{"isAvailable": true, "platform": "iOS", "version": "27.2", "name": "iOS 27.2", "identifier": "com.apple.CoreSimulator.SimRuntime.iOS-27-2", "supportedDeviceTypes": [{"identifier": "com.apple.CoreSimulator.SimDeviceType.iPhone-17"}]}]}' ;;
		esac ;;
	*) exit 1 ;;
	esac ;;
create)
	u=$(printf 'AAAAAAAA-0000-0000-0000-%012d' $$)
	# the UDID this create hands out is this run's: the case checks every
	# mutating call against it
	case $sc in
	ghost) u=BBBBBBBB-0000-0000-0000-000000000000 ;;
	reuse) u=11111111-1111-1111-1111-111111111111 ;;
	esac
	echo "$u" > "$st/created"
	case $sc in
	ghost|reuse) echo "$u"; exit 0 ;;
	esac
	printf '%s %s\n' "$u" "$2" >> "$st/devices"
	if [ "$sc" = extra ]; then
		printf '%s\n' "33333333-3333-3333-3333-333333333333 Previews kept" \
			"44444444-4444-4444-4444-444444444444 Previews gone" >> "$st/devices"
	fi
	if [ "$sc" = createhang ] || [ "$sc" = samename ]; then
		hang 30
	fi
	echo "$u" ;;
terminate)
	# only the process this fake started: the PID in app.pid still runs the command recorded in app.cmd
	# (a PID that is gone may belong to anyone by now)
	if [ -f "$st/app.pid" ] && [ -f "$st/app.cmd" ] && [ "$(ps -o command= -p "$(cat "$st/app.pid")" 2>/dev/null)" = "$(cat "$st/app.cmd")" ]; then
		kill "$(cat "$st/app.pid")" 2>/dev/null # bounded-run: allowed: selftest: the fake xcrun terminate, only the app it started
	fi
	echo "$*" >> "$st/terminates"; exit 0 ;;
bootstatus) [ "$sc" = bootfail ] && exit 1; true ;;
install|shutdown) ;;
spawn)
	# simctl spawn <udid> launchctl list (TASK180): the device's launchd, "PID Status Label" per job, of
	# this run's device only; FAKE_LAUNCHER picks the outcome: the first call is the baseline, later
	# ones are the check: crash (a new pid, last exit status -11), restart (a new pid, status 0), crashdead (no pid, -11), crashstatus
	# (the same pid, a new status), qfail (the check cannot query), qfailbase (the baseline cannot),
	# nolabel (the launcher is not listed), garbage (a line that cannot be read), norun (not running
	# at the baseline), bootcrash (the baseline already reads a new pid and status -11: it crashed
	# during the boot), hang1 (the baseline hangs), hang2 (the check hangs)
	if [ "${3:-}" = launchctl ] && [ "${4:-}" = list ]; then
		[ "${2:-}" = "$(cat "$st/created" 2>/dev/null)" ] || { echo "fake xcrun: not the device this run created" >&2; exit 1; }
		n=$(cat "$st/lcalls" 2>/dev/null || echo 0); n=$((n + 1)); echo "$n" > "$st/lcalls"
		lab=com.apple.SpringBoard
		[ "${IOS_SIM_SDK:-}" = appletvsimulator ] && lab=com.apple.PineBoard
		[ "${IOS_SIM_SDK:-}" = xrsimulator ] && lab=com.apple.SurfBoard
		lp=100; ls=0
		case ${FAKE_LAUNCHER:-ok} in
		crash) [ "$n" -gt 1 ] && { lp=200; ls=-11; } ;;
		crashdead) [ "$n" -gt 1 ] && { lp=-; ls=-11; } ;;
		crashstatus) [ "$n" -gt 1 ] && ls=-11 ;;
		restart) [ "$n" -gt 1 ] && lp=200 ;;
		bootcrash) lp=200; ls=-11 ;;
		hang1) [ "$n" -eq 1 ] && { hang 180; } ;;
		hang1decoy) [ "$n" -eq 1 ] && { decoy; echo "sleep 180.$$" > "$st/hang.cmd"; cat "$st/decoy.pid" > "$st/hang.pid"; exec sleep "180.$$"; } ;;
		hang2) [ "$n" -gt 1 ] && { hang 180; } ;;
		qfail) [ "$n" -gt 1 ] && { echo "fake xcrun: the device is not booted" >&2; exit 1; } ;;
		qfailbase) [ "$n" -eq 1 ] && { echo "fake xcrun: the device is not booted" >&2; exit 1; } ;;
		nolabel) lab=com.apple.other ;;
		garbage) lp=x ;;
		norun) [ "$n" -eq 1 ] && lp=- ;;
		esac
		printf 'PID\tStatus\tLabel\n-\t0\tcom.apple.Board.other\n%s\t%s\t%s\n' "$lp" "$ls" "$lab"
		exit 0
	fi
	echo "fake log: quake2 line" ;;
io)
		# io <udid> screenConfig --display=<d> power <on|off> (TASK200): the display's power, in power.<d>
		if [ "${3:-}" = screenConfig ]; then
			[ "${5:-}" = power ] && [ -n "${6:-}" ] || { echo "fake xcrun: screenConfig --display=<d> power <on|off> only" >&2; exit 1; }
			echo "$6" > "$st/power.${4#--display=}"
			# toggleends: the app ends at the power off, and the call returns once it has (end of file on app.end)
			[ "$sc $6" != "toggleends off" ] || { mkfifo "$st/app.end" 2>/dev/null; cat "$st/app.end"; }
			exit 0
		fi
		# io <udid> screenshot --type=bmp --display=<d> <file> (TASK200): the game draws on the display that
		# is on, "primary" first, and on "primary-1" while "primary" is off; toggledark: on none once a
		# display has been switched. A display that is off is not shot (the simulator's screenshot hangs)
		if [ "${4:-}" = --type=bmp ]; then
			d=${5#--display=}
			[ "$(cat "$st/power.$d" 2>/dev/null)" != off ] || { echo "fake xcrun: a screenshot of $d, which is off" >&2; exit 1; }
			g=primary
			[ "$(cat "$st/power.primary" 2>/dev/null)" != off ] || g=primary-1
			lit=dark
			[ "$d" != "$g" ] || lit=lit
			[ "$sc" != toggledark ] || ! ls "$st"/power.* >/dev/null 2>&1 || lit=dark
			[ "$sc" != togglerle ] || [ "$lit" != lit ] || lit=rle
			[ "$sc" != togglehdr ] || [ "$lit" != lit ] || lit=hdr
			python3 -I "$(dirname "$0")/fakepix.py" bmp "$6" "$lit"
			exit
		fi
		case $4 in
		*/app.png)
			# the app holds its frame until this script lets it on (FIX207), which is after this shot
			[ ! -e "$st/container/Documents/baseq2/smoke_next.cfg" ] || { echo "fake xcrun: app.png after the app was let on" >&2; exit 1; }
			# the app's screenshot (fakepix.py): the frame in the safe rectangle, unless the scenario says otherwise
			python3 -I "$(dirname "$0")/fakepix.py" png "$4" "$sc" ;;
		*)
			# io <udid> screenshot <png>: the head of a 16x8 PNG; openedturned: of an 8x16 one
			wh='\020\000\000\000\010'
			[ "$sc" != openedturned ] || wh='\010\000\000\000\020'
			printf "\\211PNG\\r\\n\\032\\n\\000\\000\\000\\015IHDR\\000\\000\\000$wh" > "$4" ;;
		esac ;;
launch)
	# launch <udid> <bundle id>: another app, or the running app brought back (no --console-pty)
	if [ "${2:-}" != --console-pty ]; then
		printf '%s\n' "$*" >> "$st/relaunches"
		[ "$sc" = bgfail ] && [ "${3:-}" = com.apple.Preferences ] && exit 1
		# bgdies: this launch of the other app ends the app (the flag file background), and returns only
		# once its launch client has ended (gone, or a zombie not yet reaped), at most 20 s: the run's
		# check after the return then finds it ended however slow the host is (FIX122 slice 2)
		if [ "$sc" = bgdies ] && [ "${3:-}" = com.apple.Preferences ]; then
			: > "$st/background"
			w=0
			while [ "$w" -lt 200 ]; do
				c=$(cat "$st/client.pid" 2>/dev/null)
				if [ -n "$c" ]; then
					s=$(ps -o stat= -p "$c" 2>/dev/null) || break
					case $s in Z*) break ;; esac
				fi
				sleep 0.1
				w=$((w + 1))
			done
		fi
		exit 0
	fi
	# launch --console-pty <udid> <bundle id> <args>...
	printf '%s\n' "$*" >> "$st/launches"
	c=$st/container/Documents/baseq2
	# seconddies (FIX88): the second start dies before its first print, so it writes no log of its own;
	# it ends on the count of starts in launches, not on a time
	if [ "$sc" = seconddies ] && [ "$(wc -l < "$st/launches")" -ge 2 ]; then
		echo "Received signal 11, exiting..."
		exit 1
	fi
	mkdir -p "$c/scrnshot"
	skip="ref_metal: the device floor (apple5) is not checked in the simulator"
		drawable=12x7
		[ "$sc" = wrongdrawable ] && drawable=16x8
		safeline="ref_metal: safe area: window 16x8 pixels, insets left 2 top 0 right 2 bottom 1"
		[ "$sc" = nosafeline ] && safeline="ref_metal: nothing"
	[ "$sc" = floorrefused ] && skip="ref_metal: the Metal device supports no Apple GPU family from apple5 on; ref_metal needs one"
	loads=1
	[ "$sc" = restartonce ] && loads=2
	[ "$sc" = restartloop ] && loads=3
	# the app's own quit path (Com_Quit, then the renderer's close), unless it was killed, crashed or stays
	ending() {
		case $sc in
		killed|appstays) ;;
		crashed) printf '%s\n' "Received signal 11, exiting..." ;;
		noclose) printf '%s\n' "" "----------- shutting down ----------" ;;
		*) printf '%s\n' "" "----------- shutting down ----------" \
			"ref_metal: metal_stats: 31 frames, 0 without a drawable, 0 skipped, 0 failed command buffers, " ;;
		esac
	}
	smoke=
	case " $* " in *" +exec smoke.cfg "*) smoke=1 ;; esac
	{
		for _ in $(seq "$loads"); do
			printf '%s\n' "----- refresher initialization -----" "Using the linked-in renderer: ref_metal (linked in)" \
				"Metal device: Fake GPU" "Metal supportsFamily (apple5 to apple11): none" "$skip" "$safeline" "Drawable size: $drawable"
		done
		printf '%s\n' "Wrote q2_0000.tga" "ref_metal: metal_stats: 30 frames, 0 without a drawable, 0 skipped, 0 failed command buffers, "
		# smoke's app ends when it is told to (below)
		[ -n "$smoke" ] || ending
	} > "$c/qconsole.log"
	# no game data: the engine writes only the missing-data text, shows the alert and ends (VID_CheckGameData, Sys_Quit)
	nodatatext="Quake II needs its game data. Copy pak0.pak from the baseq2 folder of Quake II into Files > On My iPhone (or iPad) > Quake II > baseq2, then start the game again."
	case $sc in
	nodata|alertcrash|alertdashmore|alertnoecho) printf '%s\n' "$nodatatext" > "$c/qconsole.log" ;;
	# a pak named in the wrong case: the alert's text ends with the rename sentence
	nodatarename) printf '%s\n' "$nodatatext The file PAK0.PAK must be renamed with lower case letters, for example pak0.pak." > "$c/qconsole.log" ;;
	# the opening sentence on a line of its own (--launch "+echo Quake II needs its game data."), then a quit
	# through Sys_Quit that is not Com_Quit's: not the alert's whole text (FIX88)
	echodata) printf '%s\n' "Quake II needs its game data." > "$c/qconsole.log" ;;
	# the alert's whole text inside a longer line: not a line of its own (FIX88)
	inlinedata) printf '%s\n' "]say $nodatatext" > "$c/qconsole.log" ;;
	esac
	python3 -I "$(dirname "$0")/fakepix.py" tga "$c/scrnshot/q2_0000.tga" "$sc"
	[ "$sc" = launchterm ] && trap "" TERM
	# an app that stays at the console: appstays, and containerhang (the frame wait must end at its limit, not on the app's end);
	# the launch client is the app (--console-pty), so a terminate ends it
	if [ "$sc" = appstays ] || [ "$sc" = containerhang ]; then
		echo "Metal API Validation Enabled"
		echo $$ > "$st/app.pid"
		echo "sleep 30.$$" > "$st/app.cmd"
		exec sleep "30.$$"
	fi
	# bgdies: the app that ends during the background. It runs until the launch of the other app writes
	# the flag file background (at most 30 s), not for a time of its own: a life of 1 s raced the run's
	# 2 s background, and a slow host (the fake's own python3 above) let it outlive it (FIX122 slice 2)
	if [ "$sc" = bgdies ]; then
		echo $$ > "$st/client.pid"
		echo "$4: $$"
		echo "Metal API Validation Enabled"
		w=0
		while [ ! -f "$st/background" ] && [ "$w" -lt 300 ]; do sleep 0.1; w=$((w + 1)); done
		exit 0
	fi
	# toggleends: the app that ends at a switch. The open waits until the power off call opens app.end to
	# read; whichever of the two comes first makes it. No life of its own races the run's wait (FIX369)
	if [ "$sc" = toggleends ]; then
		echo "$4: $$"
		echo "Metal API Validation Enabled"
		mkfifo "$st/app.end" 2>/dev/null
		exec 7> "$st/app.end"
		exit 0
	fi
	# smoke.cfg's loop (FIX207): the app's window turned to 8x16 and back, and its quit, each when the
	# script asks, until the script terminates it; noturn: it stays, turnrestart: by a vid_restart,
	# turnstale: its drawable stays, turnback: the second turn leaves a bottom inset 3 pixels off,
	# turnnear: 2 pixels off, turntext: a window field that is a command substitution, turnhang: it hangs
	# once it is asked for the first turn
	if [ -n "$smoke" ]; then
		echo "$4: $$"
		echo "Metal API Validation Enabled"
		said=
		while [ -d "$st" ] && [ ! -e "$st/terminates" ]; do
			sleep 0.1
			next=$(cat "$c/smoke_next.cfg" 2>/dev/null)
			[ "$next" != "$said" ] || continue
			said=$next
			case $next in
			smoke_landscape)
				[ "$sc" != turnhang ] || hang 60
				w="8x16 pixels, insets left 0 top 2 right 0 bottom 2" d=8x12 ;;
			smoke_portrait)
				w="16x8 pixels, insets left 2 top 0 right 2 bottom 1" d=12x7
				[ "$sc" != turnback ] || w="16x8 pixels, insets left 2 top 0 right 2 bottom 4" d=12x4
				[ "$sc" != turnnear ] || w="16x8 pixels, insets left 2 top 0 right 2 bottom 3" d=12x5 ;;
			*)
				ending >> "$c/qconsole.log"
				break ;;
			esac
			[ "$sc" != turnstale ] || d=12x7
			[ "$sc" != turntext ] || w="8x16 pixels, insets left a[\$(touch\${IFS}$st/ran)] top 2 right 0 bottom 2"
			{
				echo "Orientation: asking for mask 1"
				[ "$sc" != turnrestart ] || echo "----- refresher initialization -----"
				[ "$sc" = noturn ] || printf '%s\n' "ref_metal: safe area: window $w" "Drawable size: $d (live)"
			} >> "$c/qconsole.log"
		done
		# a launch client that ignores TERM and outlives the app
		[ "$sc" = launchterm ] && hang 60
		exit 0
	fi
	# a run with --background (IOS_SIM_BACKGROUND_AFTER is set) keeps the app alive through the background
	life=1
	[ -n "${IOS_SIM_BACKGROUND_AFTER-}" ] && life=4
	[ "$sc" = bgshot ] && life=5
	case $sc in toggleok|toggledark|togglerle|togglehdr) life=20 ;; esac
	sleep "$life.$$" &
	p=$!
	echo $p > "$st/app.pid"
	echo "sleep $life.$$" > "$st/app.cmd"
	# nodatarename's launch client prints its pid line only when the app ends (after Sys_Quit's line)
	[ "$sc" = nodatarename ] || echo "$4: $p"
	echo "Metal API Validation Enabled"
	# no game data: the app's stdout as the engine's: Com_Printf's own 36-dash lines at startup
	# (VID_Init, the sound and input init), then the alert's text (Com_Printf), before the alert ends
	# it (FIX88). nodatarename ends its lines as a terminal does (\r\n, the --console-pty output)
	dash="------------------------------------"
	eol='\n'
	[ "$sc" = nodatarename ] && eol='\r\n'
	alert=
	case $sc in
	nodata|alertcrash|alertdashmore) alert=$nodatatext ;;
	nodatarename) alert="$nodatatext The file PAK0.PAK must be renamed with lower case letters, for example pak0.pak." ;;
	esac
	# alertnoecho: the alert's text is in qconsole.log but never on the app's stdout
	[ "$sc" = alertnoecho ] && printf '%s\n' "------- sound initialization -------" "sound sampling rate: 44100" "$dash" "$dash"
	[ -z "$alert" ] || printf "%s$eol" "------- sound initialization -------" "sound sampling rate: 44100" "$dash" "$dash" "$alert"
	wait "$p"
	# Sys_Quit's last line, on the app's stdout, after the missing-data alert, and nothing of the engine's
	# after it; alertcrash crashed in the shutdown before it; alertdashmore printed a Com_Printf dash line
	# in the shutdown (the sound's) and more after it, then crashed
	case $sc in
	nodata|echodata|inlinedata|alertnoecho) printf '%s\n' "$dash" ;;
	nodatarename) printf '%s\r\n' "$dash" "" "$4: $p" ;;
	alertcrash) echo "Received signal 11, exiting..." ;;
	alertdashmore) printf '%s\n' "$dash" "Shutting down the input." "Received signal 11, exiting..." ;;
	esac
	exit 0 ;;
get_app_container)
	[ "$sc" = nocontainer ] && { echo "fake xcrun: no such container" >&2; exit 1; }
	# containerhang: the first call hangs
	if [ "$sc" = containerhang ] && [ ! -f "$st/hung" ]; then
		: > "$st/hung"
		hang 30
	fi
	mkdir -p "$st/container"; echo "$st/container" ;;
delete)
	[ "$sc" = leftover ] || drop "$2"
	[ "$sc" = vanish ] && drop 22222222-2222-2222-2222-222222222222
	[ "$sc" = extra ] && drop 44444444-4444-4444-4444-444444444444
	exit 0 ;;
*) exit 1 ;;
esac
EOF
	cat > "${sroot:?}/bin/fakedecoy" <<'EOF'
#!/bin/bash
# the decoy of "scripts/ios-sim.sh selftest" (FIX171, FIX189), "fakedecoy decoy.<pid>": not the hung
# call. It lives until the case releases it (decoy.release in $FAKE_STATE) or its state directory goes,
# never on a fixed lifetime; a TERM, HUP or INT that ends it is recorded in decoy.sig, and its own end
# in decoy.end. FAKE_DECOY=early, a mutant, ends it on its own once the fake has named it
st=${FAKE_STATE:?}
for s in TERM HUP INT; do trap "echo $s > \"\$st/decoy.sig\"; exit 1" "$s"; done
: > "$st/decoy.ready"
n=0
while [ ! -e "$st/decoy.release" ]; do
	[ -d "$st" ] || exit 0
	if [ "${FAKE_DECOY:-}" = early ] && [ -s "$st/decoy.pid" ]; then
		echo "the early mutant ended it" > "$st/decoy.end"
		exit 0
	fi
	# a selftest that was killed before its release removes no state directory: a cap far past any case
	n=$((n + 1))
	if [ "$n" -gt 6000 ]; then
		echo "its cap of 6000 polls ran out" > "$st/decoy.end"
		exit 0
	fi
	sleep 0.1
done
echo released > "$st/decoy.end"
EOF
	cat > "${sroot:?}/bin/make" <<'EOF'
#!/bin/bash
# the fake make of "scripts/ios-sim.sh selftest": an app with an Info.plist
r=
for a; do case $a in IOS_ROOT=*) r=${a#IOS_ROOT=} ;; esac; done
[ -n "$r" ] || { echo "fake make: no IOS_ROOT" >&2; exit 2; }
mkdir -p "$r/Quake2.app" || exit 1
printf '%s\n' "$*" > "$r/make.args"
for a; do case $a in IOS_BUNDLE_DATA=*) cp -R "${a#IOS_BUNDLE_DATA=}/." "$r/Quake2.app/" || exit 1 ;; esac; done
printf '#!/bin/sh\nexit 0\n' > "$r/Quake2.app/quake2" && chmod +x "$r/Quake2.app/quake2" || exit 1
printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
	'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
	'<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>org.example.selftest</string></dict></plist>' \
	> "$r/Quake2.app/Info.plist"
EOF
	cat > "${sroot:?}/bin/fakepix.py" <<'EOF'
import os, struct, sys, zlib
# fakepix.py tga|png <path> <scenario>: the engine's frame (q2_0000.tga) and the simulator's
# screenshot of the app (app.png) of "scripts/ios-sim.sh selftest": a 16x8 window whose safe
# rectangle (insets 2 left, 0 top, 2 right, 1 bottom) is 12x7; the frame is the window on an iPhone
# (TASK352) and the rectangle on the other platforms and with the scenario safeframe
mode, path, sc = sys.argv[1:4]
sw, sh, L, T, R, B = 16, 8, 2, 0, 2, 1
fw, fh = sw - L - R, sh - T - B


def frame(x, y):
    """the frame: every pixel lit and of its own colour"""
    if not (0 <= x < fw and 0 <= y < fh):
        return (0, 0, 0)
    return (40 + 17 * x, 40 + 23 * y, 40 + (7 * x + 11 * y) % 150)


def screen(x, y):
    """the window: the frame at the safe rectangle's place, black around it, unless the scenario says otherwise"""
    if sc == "litoutside" and (x, y) == (0, 0):
        return (200, 200, 200)
    if sc == "blackapp" or not (L <= x < sw - R and T <= y < sh - B):
        return (0, 0, 0)
    fx, fy = x - L, y - T
    if sc == "stretched":
        fx = fx * (fw - 2) // fw        # the frame shown wider: its right two columns lost
    elif sc == "cropped" and (fx >= fw - 2 or fy < 1):
        return (0, 0, 0)                # its right two columns and its top row not copied
    elif sc == "shifted":
        fx -= 1                         # one column to the right
    c = frame(fx, fy)
    if sc == "colourshift" and c != (0, 0, 0):
        c = tuple(min(255, v + 3) for v in c)   # a colour conversion, within the tolerance
    return c


if mode == "tga":
    # as VID_WriteTGA writes it: uncompressed, 24 bits, rows top down
    full = os.environ.get("IOS_SIM_SDK", "iphonesimulator") == "iphonesimulator" and sc != "safeframe"
    tw, th, dx, dy = (sw, sh, L, T) if full else (fw, fh, 0, 0)
    px = bytearray()
    for y in range(th):
        for x in range(tw):
            r, g, b = frame(x - dx, y - dy)
            px += bytes((b, g, r))
    open(path, "wb").write(bytes([0, 0, 2] + [0] * 9) + struct.pack("<HHBB", tw, th, 24, 0x20) + bytes(px))
elif mode == "png":
    rows = []
    for y in range(sh):
        row = bytearray()
        for x in range(sw):
            row += bytes(screen(x, y)) + b"\xff"
        rows.append(b"\0" + bytes(row))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", sw, sh, 8, 6, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))
elif mode == "bmp":
    # TASK200: the simulator's screenshot of a display as a BMP, 32 bits a pixel, rows bottom up; with
    # "lit" the window's safe rectangle lit (84 of 128 pixels), with "dark" nothing
    px = bytearray()
    for y in range(sh - 1, -1, -1):
        for x in range(sw):
            on = sc in ("lit", "rle", "hdr") and L <= x < sw - R and T <= y < sh - B
            px += bytes((200, 180, 160, 255) if on else (0, 0, 0, 255))
    # "rle": the same pixels with the header's compression field BI_RLE8 (1), which lit_count refuses;
    # "hdr": the same file with the pixel offset inside the header, refused too
    open(path, "wb").write(b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 30 if sc == "hdr" else 54)
                           + struct.pack("<IiiHHIIiiII", 40, sw, sh, 1, 32, 1 if sc == "rle" else 0, len(px), 2835, 2835, 0, 0) + bytes(px))
else:
    sys.exit("fakepix: tga, png or bmp")
EOF
	chmod +x "${sroot:?}/bin/xcrun" "${sroot:?}/bin/make" || die "cannot make the fakes executable"
	# the wall clock that timed steps (FIX342): with FAKE_CLOCK, a file, "date +%s" reads 400 s ahead from
	# its second call on, and "sysctl -n kern.boottime" moves with it, as the kernel moves the boot time
	# when the wall clock is set; without FAKE_CLOCK (the smoke under test: st_case unsets it), the real ones
	mkdir -p "${sroot:?}/clockbin" || die "cannot create $sroot/clockbin"
	cat > "${sroot:?}/clockbin/date" <<'EOF'
#!/bin/bash
[ -n "${FAKE_CLOCK:-}" ] && [ "$*" = +%s ] || exec /bin/date "$@"
n=$(cat "$FAKE_CLOCK" 2>/dev/null) || n=0
n=$((n + 1))
echo "$n" > "$FAKE_CLOCK"
s=$(/bin/date +%s) || exit 1
[ "$n" -lt 2 ] || s=$((s + 400))
echo "$s"
EOF
	cat > "${sroot:?}/clockbin/sysctl" <<'EOF'
#!/bin/bash
[ -n "${FAKE_CLOCK:-}" ] && [ "$*" = "-n kern.boottime" ] || exec /usr/sbin/sysctl "$@"
b=$(/usr/sbin/sysctl -n kern.boottime) || exit 1
n=$(cat "$FAKE_CLOCK" 2>/dev/null) || n=0
if [ "$n" -ge 2 ]; then
	s=${b#*sec = }
	s=${s%%,*}
	b="${b%%sec = *}sec = $((s + 400))${b#*sec = "$s"}"
fi
echo "$b"
EOF
	chmod +x "${sroot:?}/clockbin/date" "${sroot:?}/clockbin/sysctl" || die "cannot make the fake clock executable"

	nfail=0
	ncase=0
	# <name> <scenario> <ok|fail> <text the output must hold> <max seconds> [VAR=value]...
	st_case()
	{
		local name=$1 sc=$2 want=$3 text=$4 max=$5 d rc=0 t0 t1 why= other= hpid hcmd
		shift 5
		ncase=$((ncase + 1))
		d=$sroot/$name
		mkdir -p "${d:?}/state" || die "cannot create $d"
		printf '%s\n' "11111111-1111-1111-1111-111111111111 Owner iPhone" \
			"22222222-2222-2222-2222-222222222222 Owner iPad" > "${d:?}/state/devices"
		t0=$(mono_s) || die "selftest: cannot read the clock"
		cmd=${ST_CMD:-smoke --out @D@/out}; cmd=${cmd//@D@/$d}
		# ST_CWD: the directory the script runs in; no pathname expansion of the words of the command
		( set -f; cd "${ST_CWD:-.}" && bounded "${ST_OUTER:-60}" "${d:?}/run.log" env -u IOS_SIM_SDK -u IOS_SIM_BACKGROUND_APP -u IOS_SIM_LAUNCHER_CRASH_OK -u FAKE_LAUNCHER -u FAKE_DECOY -u FAKE_CLOCK PATH="$sroot/bin:$PATH" FAKE_STATE="$d/state" FAKE_SCENARIO="$sc" \
			IOS_SIM_SETTLE_SECONDS=0 IOS_SIM_LIST_SECONDS=20 IOS_SIM_CREATE_SECONDS=20 IOS_SIM_BOOT_SECONDS=10 IOS_SIM_SMOKE_SECONDS=20 "$@" \
			bash "${ST_SELF:-$self}" $cmd ) || rc=$?
		t1=$(mono_s) || die "selftest: cannot read the clock"
		t0=$((t1 - t0))
		if [ "$rc" = 124 ]; then
			why="the smoke outlived ${ST_OUTER:-60} s"
		elif [ "$want" = ok ] && [ "$rc" != 0 ]; then
			why="the smoke failed ($rc)"
		elif [ "$want" = fail ] && [ "$rc" = 0 ]; then
			why="the smoke passed"
		elif ! grep -F -e "$text" "${d:?}/run.log" >/dev/null; then
			why="its output does not hold \"$text\""
		elif [ "$t0" -gt "$max" ]; then
			why="it took $t0 s, more than $max s"
		elif other=$(awk '$1 == "simctl" && ($2 == "shutdown" || $2 == "delete" || $2 == "erase" || $2 == "uninstall" || $2 == "terminate" || $2 == "boot" || $2 == "bootstatus" || $2 == "install" || $2 == "launch") { x = ($2 == "launch" && $3 ~ /^--/) ? $4 : $3; if (x != u) print $2 " " x }' u="$(cat "${d:?}/state/created" 2>/dev/null)" "${d:?}/state/calls" 2>/dev/null) && [ -n "$other" ]; then
			why="a mutating simctl call names a device that is not this run's: $other"
		elif [ "$sc" != leftover ] && grep '^AAAAAAAA-' "${d:?}/state/devices" >/dev/null; then
			why="this run's device is left in the fake's device list"
		elif ! grep '^11111111-' "${d:?}/state/devices" >/dev/null \
			|| { [ "$sc" != vanish ] && ! grep '^22222222-' "${d:?}/state/devices" >/dev/null; }; then
			why="an owner's device was deleted"
		fi
		if [ "$sc" = samename ] && ! grep '^55555555-' "${d:?}/state/devices" >/dev/null; then
			why="${why:+$why; }a device named like this run's, listed before it, was deleted"
		fi
		# only the fake's hung call: the PID in hang.pid still runs the command in hang.cmd (FIX171); a PID
		# that runs but that ps gives no command line for is a failure of its own
		if [ -f "${d:?}/state/hang.pid" ] && [ -s "${d:?}/state/hang.cmd" ]; then
			hpid=$(cat "${d:?}/state/hang.pid")
			hcmd=$(ps -o command= -p "$hpid" 2>/dev/null)
			if [ "$hcmd" = "$(cat "${d:?}/state/hang.cmd")" ]; then
				kill -9 "$hpid" 2>/dev/null # bounded-run: allowed: selftest: ends the fake hung call it checked
				why="${why:+$why; }the hung simctl call was left running"
			elif [ -z "$hcmd" ] && kill -0 "$hpid" 2>/dev/null; then # bounded-run: allowed: selftest: a hung call ps cannot name
				why="${why:+$why; }ps gave no command line for the pid in hang.pid ($hpid), which runs"
			fi
		fi
		if [ -n "$why" ]; then
			echo "ios-sim: selftest: FAIL $name: $why"
			tail -n 4 "${d:?}/run.log" | sed 's/^/    /'
			nfail=$((nfail + 1))
		else
			# the time it took, against its limit: the evidence a limit is sized from (FIX342)
			echo "ios-sim: selftest: ok $name ($t0 s of $max)"
		fi
	}
	# st_must_fail <reason> <st_case arguments>... (FIX342): a mutant: the case must fail, and for that
	# reason; that FAIL is the expected outcome and is not counted, any other outcome is
	st_must_fail()
	{
		local reason=$1 out
		shift
		out=$(st_case "$@")
		ncase=$((ncase + 1))
		# its own FAIL line, and the reason anywhere in what that line says
		if printf '%s\n' "$out" | awk -v p="ios-sim: selftest: FAIL $1: " -v r="$reason" \
			'index($0, p) == 1 && index(substr($0, length(p) + 1), r) { f = 1 } END { exit !f }'; then
			echo "ios-sim: selftest: ok $1 fails: $reason"
		else
			echo "ios-sim: selftest: FAIL $1: the mutant was not caught as \"$reason\""
			printf '%s\n' "$out" | sed 's/^/    /'
			nfail=$((nfail + 1))
		fi
	}
	# st_signal <name> <TERM|HUP|INT> (FIX131): the smoke, its first launcher read hung (FAKE_LAUNCHER=hang1),
	# is sent the signal during that bounded read; it must exit, not 0, its device must be shut down and
	# deleted, and the read's child must be gone 3 s after it exited. A non-interactive bash starts its async
	# children with SIGINT ignored (docs/runbook/FIX131.md), so for INT the script is started through python3
	# with SIGINT reset to the default first, as a terminal's foreground job has it; the case is skipped, with
	# its reason, only when that reset did not take, and fails when INT was deliverable but never sent. A third
	# argument is the FAKE_LAUNCHER (hang1 when not given), a fourth the FAKE_SCENARIO: turnhang, whose app
	# hangs in the first turn, so the signal comes in app_turn's wait (FIX458). The smoke's limit is longer
	# than the 20 s that the script has to end in, so that wait is not over by itself. HUP is not reset: when
	# the selftest was started with it ignored (under nohup, say), the script cannot trap it, and the case fails
	# at once and says so (FIX369). It is no skip: tests/check-ios.sh shows nothing of a selftest that passed.
	st_signal()
	{
		local name=$1 sig=$2 launcher=${3:-hang1} scenario=${4:-extra} d spid hp hcmd w rc=0 why= sent= intdisp=default
		local hung="bounded launcher read"
		[ "$scenario" != turnhang ] || hung="app in its turn"
		local dfl='import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
open(sys.argv[1], "w").write("default\n" if signal.getsignal(signal.SIGINT) == signal.SIG_DFL else "ignored\n")
os.execvp(sys.argv[2], sys.argv[2:])'
		ncase=$((ncase + 1))
		if [ "$sig" = HUP ] && [ "$(python3 -I -c 'import signal; print(signal.getsignal(signal.SIGHUP) == signal.SIG_IGN)')" = True ]; then
			echo "ios-sim: selftest: FAIL $name: SIGHUP was ignored when this selftest started (as under nohup), so the script cannot trap it: start the selftest with SIGHUP at its default"
			nfail=$((nfail + 1))
			return 0
		fi
		d=$sroot/$name
		mkdir -p "${d:?}/state" || die "cannot create $d"
		printf '%s\n' "11111111-1111-1111-1111-111111111111 Owner iPhone" \
			"22222222-2222-2222-2222-222222222222 Owner iPad" > "${d:?}/state/devices"
		set -- env -u IOS_SIM_SDK -u IOS_SIM_BACKGROUND_APP -u IOS_SIM_LAUNCHER_CRASH_OK -u FAKE_DECOY PATH="$sroot/bin:$PATH" FAKE_STATE="$d/state" FAKE_SCENARIO="$scenario" FAKE_LAUNCHER="$launcher" \
			IOS_SIM_SETTLE_SECONDS=0 IOS_SIM_LIST_SECONDS=20 IOS_SIM_CREATE_SECONDS=20 IOS_SIM_BOOT_SECONDS=10 IOS_SIM_SMOKE_SECONDS=60
		if [ "$sig" = INT ]; then
			"$@" python3 -I -c "$dfl" "${d:?}/intdisp" bash "$self" smoke --out "${d:?}/out" > "${d:?}/run.log" 2>&1 &
		else
			"$@" bash "$self" smoke --out "${d:?}/out" > "${d:?}/run.log" 2>&1 &
		fi
		spid=$!
		w=0; while [ ! -s "${d:?}/state/hang.pid" ] && kill -0 "$spid" 2>/dev/null && [ "$w" -lt 300 ]; do sleep 0.1; w=$((w + 1)); done # bounded-run: allowed: selftest: waits for the fake hung read
		hp=$(cat "${d:?}/state/hang.pid" 2>/dev/null)
		[ "$sig" != INT ] || intdisp=$(cat "${d:?}/intdisp" 2>/dev/null)
		if [ -z "$hp" ]; then
			why="the $hung did not start within 30 s"
		elif [ "$intdisp" != default ]; then
			:
		else
			kill -s "$sig" "$spid" 2>/dev/null && sent=1 # bounded-run: allowed: selftest: sends the signal under test
			w=0; while kill -0 "$spid" 2>/dev/null && [ "$w" -lt 200 ]; do sleep 0.1; w=$((w + 1)); done # bounded-run: allowed: selftest: waits for the script under test
		fi
		if kill -0 "$spid" 2>/dev/null; then # bounded-run: allowed: selftest: the script under test outlived the signal
			[ -n "$why" ] || [ "$intdisp" != default ] || why="the script did not exit within 20 s of $sig"
			kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: ends the script under test that hung
		fi
		wait "$spid" 2>/dev/null || rc=$?
		sleep 3
		# only the fake's hung call: the PID in hang.pid still runs the command in hang.cmd (FIX171); a PID
		# that runs but that ps gives no command line for is a failure of its own
		if [ -n "$hp" ] && [ -s "${d:?}/state/hang.cmd" ]; then
			hcmd=$(ps -o command= -p "$hp" 2>/dev/null)
			if [ "$hcmd" = "$(cat "${d:?}/state/hang.cmd")" ]; then
				kill -9 "$hp" 2>/dev/null # bounded-run: allowed: selftest: ends the fake hung launcher read it checked
				[ "$intdisp" != default ] || why="${why:+$why; }the $hung (pid $hp) still ran 3 s after the script exited on $sig"
			elif [ -z "$hcmd" ] && kill -0 "$hp" 2>/dev/null; then # bounded-run: allowed: selftest: a hung launcher read ps cannot name
				why="${why:+$why; }ps gave no command line for the pid in hang.pid ($hp), which runs"
			fi
		fi
		if [ -z "$why" ] && [ "$intdisp" = default ]; then
			if [ -z "$sent" ]; then
				why="$sig was deliverable but was not sent"
			elif [ "$rc" = 0 ]; then
				why="the script exited 0 on $sig"
			elif grep '^AAAAAAAA-' "${d:?}/state/devices" >/dev/null; then
				why="this run's device is left in the fake's device list"
			elif ! grep '^simctl shutdown AAAAAAAA-' "${d:?}/state/calls" >/dev/null; then
				why="this run's device was not shut down"
			fi
		fi
		if [ -n "$why" ]; then
			echo "ios-sim: selftest: FAIL $name: $why"
			tail -n 4 "${d:?}/run.log" | sed 's/^/    /'
			nfail=$((nfail + 1))
		elif [ "$intdisp" != default ]; then
			echo "ios-sim: selftest: skip $name: SIGINT could not be reset to the default for the script (${intdisp:-no reading}), so INT cannot reach it"
		else
			echo "ios-sim: selftest: ok $name"
		fi
	}
	# st_decoy <case dir name> [<reason>] (FIX171, FIX189): the decoy the fake started in that case, which
	# is not the hung call although hang.pid names it, was in a group of its own when it was named, got no
	# signal, and still runs its own command until the case releases it, so the check of the hung call
	# left it alone. Three outcomes: it was signalled (decoy.sig names the signal), it ended before the
	# release (its own record in decoy.end, or none), or it ran until it was released, which is the pass.
	# With a reason (a mutant case), the check must fail with that reason
	st_decoy()
	{
		local name=$1 want=${2:-} d=$sroot/$1 dp dc dg pc w why=
		ncase=$((ncase + 1))
		dp=$(cat "${d:?}/state/decoy.pid" 2>/dev/null)
		dc=$(cat "${d:?}/state/decoy.cmd" 2>/dev/null)
		dg=$(cat "${d:?}/state/decoy.pgid" 2>/dev/null)
		if [ -z "$dp" ] || [ -z "$dc" ]; then
			why="the fake started no decoy"
		else
			pc=$(ps -ww -o command= -p "$dp" 2>/dev/null)
			if [ ! -s "${d:?}/state/decoy.sig" ] && [ "$pc" = "$dc" ]; then
				: > "${d:?}/state/decoy.release"
				w=0; while [ ! -s "${d:?}/state/decoy.end" ] && [ ! -s "${d:?}/state/decoy.sig" ] && [ "$w" -lt 300 ]; do sleep 0.1; w=$((w + 1)); done
				if [ ! -s "${d:?}/state/decoy.sig" ] && [ "$(cat "${d:?}/state/decoy.end" 2>/dev/null)" != released ]; then
					why="the decoy (pid $dp) did not end within 30 s of its release"
					[ "$(ps -ww -o command= -p "$dp" 2>/dev/null)" != "$dc" ] || kill -TERM "$dp" 2>/dev/null # bounded-run: allowed: selftest: ends the decoy it checked
				fi
			elif [ ! -s "${d:?}/state/decoy.sig" ] && [ -z "$pc" ] && kill -0 "$dp" 2>/dev/null; then # bounded-run: allowed: selftest: a decoy ps cannot name
				why="ps gave no command line for the decoy (pid $dp), which runs"
			elif [ ! -s "${d:?}/state/decoy.sig" ] && [ -s "${d:?}/state/decoy.end" ]; then
				why="the decoy (pid $dp), which is not the hung call, ended on its own before the release ($(cat "${d:?}/state/decoy.end"))"
			elif [ ! -s "${d:?}/state/decoy.sig" ]; then
				why="the decoy (pid $dp), which is not the hung call, ended before the release and recorded neither a signal nor an end of its own (a SIGKILL, or a crash)"
			fi
			# read last: a signal its trap recorded while the case waited on the release
			if [ -s "${d:?}/state/decoy.sig" ]; then
				why="the decoy (pid $dp), which is not the hung call, was signalled ($(cat "${d:?}/state/decoy.sig"))"
			fi
			if [ "$dg" != "$dp" ]; then
				why="${why:+$why; }the decoy (pid $dp) was not in a process group of its own when the fake named it (its group: ${dg:-none read})"
			fi
		fi
		if [ -n "$want" ]; then
			case $why in
			*"$want"*) why= ;;
			*) why="the mutant's decoy check gave \"${why:-no failure}\", not \"$want\"" ;;
			esac
		fi
		if [ -n "$why" ]; then
			echo "ios-sim: selftest: FAIL $name decoy: $why"
			nfail=$((nfail + 1))
		else
			echo "ios-sim: selftest: ok $name decoy"
		fi
	}
	# st_has <case dir name> <file|nofile|grep|nogrep> <path under the case dir> <text> <why>:
	# a check on what a case left behind
	st_has()
	{
		local name=$1 kind=$2 f=$sroot/$1/$3 text=${4:-} why=
		ncase=$((ncase + 1))
		case $kind in
		file) [ -f "$f" ] || why="$3 is missing" ;;
		nofile) [ ! -e "$f" ] || why="$3 exists" ;;
		grep) grep -F -e "$text" "$f" >/dev/null 2>&1 || why="$3 does not hold \"$text\"" ;;
		nogrep) ! grep -F -e "$text" "$f" >/dev/null 2>&1 || why="$3 holds \"$text\"" ;;
		line1) sed -n 1p "$f" 2>/dev/null | grep -F -e "$text" >/dev/null || why="$3's first line does not hold \"$text\"" ;;
		line2) sed -n 2p "$f" 2>/dev/null | grep -F -e "$text" >/dev/null || why="$3's second line does not hold \"$text\"" ;;
		esac
		if [ -n "$why" ]; then
			echo "ios-sim: selftest: FAIL $name: $why"
			nfail=$((nfail + 1))
		else
			echo "ios-sim: selftest: ok $name $kind $3"
		fi
	}
	# st_mutant <mutant> <replacement> <case> <scenario> <ok|fail> <case's reason> <mutant's output> <command>
	# [VAR=value]... (TASK200): a copy of this script in which the one line marked "TASK200 mutant
	# <mutant>" is <replacement>, run as <case> with that case's expectation, must fail that case with
	# that reason, and the mutant's own output must hold <mutant's output>. The copy runs from a tree of
	# its own whose scripts/bench, scripts/ios and scripts/lib are this tree's, so it sources the same primitives
	st_mutant()
	{
		local m=$1 with=$2 cname=$3 sc=$4 want=$5 reason=$6 says=$7 cmd=$8 mt line why=
		shift 8
		mt=$sroot/mutant-$m
		mkdir -p "${mt:?}/scripts" || die "cannot create $mt"
		ln -s "$repo/scripts/bench" "${mt:?}/scripts/bench" && ln -s "$repo/scripts/ios" "${mt:?}/scripts/ios" && ln -s "$repo/scripts/lib" "${mt:?}/scripts/lib" || die "cannot link $mt/scripts"
		if ! python3 -I - "$self" "${mt:?}/scripts/ios-sim.sh" "# TASK200 mutant $m" "$with" <<'EOF'
import sys
src, dst, mark, rep = sys.argv[1:5]
lines = open(src).read().split("\n")
hits = [i for i, l in enumerate(lines) if l.endswith(mark)]
if len(hits) != 1:
    sys.exit("%d lines end with %r" % (len(hits), mark))
lines[hits[0]] = "\t\t\t" + rep
open(dst, "w").write("\n".join(lines))
EOF
		then
			why="its marked line is not found exactly once"
		else
			line=$(ST_SELF="${mt:?}/scripts/ios-sim.sh" ST_CMD=$cmd st_case "mutant-$m-run" "$sc" "$want" "" 60 "$@")
			case $line in
			*"FAIL mutant-$m-run: $reason"*) grep -F -e "$says" "$sroot/mutant-$m-run/run.log" >/dev/null || why="its output does not hold \"$says\"" ;;
			*) why="$cname did not fail it with \"$reason\": $line" ;;
			esac
		fi
		ncase=$((ncase + 1))
		if [ -n "$why" ]; then
			echo "ios-sim: selftest: FAIL mutant $m: $why"
			nfail=$((nfail + 1))
		else
			echo "ios-sim: selftest: ok mutant $m caught by $cname ($reason)"
		fi
	}
	mkdata()
	{
		mkdir -p "$sroot/$1/baseq2/players/male" "$sroot/$1/baseq2/video" "$sroot/$1/baseq2/music" "$sroot/$1/baseq2/maps" "$sroot/$1/baseq2/other"
		printf 'pak' > "$sroot/$1/baseq2/pak0.pak"
		printf 'pak' > "$sroot/$1/baseq2/pak1.pak"
		printf 'x' > "$sroot/$1/baseq2/players/male/tris.md2"
		printf 'x' > "$sroot/$1/baseq2/video/idlog.cin"
		printf 'x' > "$sroot/$1/baseq2/music/02.ogg"
		printf 'x' > "$sroot/$1/baseq2/maps/stray.bsp"
		printf 'x' > "$sroot/$1/baseq2/other/stray.txt"
		printf 'x' > "$sroot/$1/baseq2/stray.cfg"
		printf 'x' > "$sroot/$1/stray.pak"
	}
	st_case extra-device-meanwhile extra ok "smoke ok" 30
	# the smoke gives no write-directory option: the engine finds Documents
	st_has extra-device-meanwhile nogrep state/launches -cfgdir
	st_has extra-device-meanwhile nogrep state/launches -portable
	st_has extra-device-meanwhile grep out/build/make.args IOS_BUNDLE_DATA=
	# run without --data: the synthetic data in the bundle, one start
	ST_CMD="run --out @D@/out" st_case run-synthetic extra ok "run ok, 1 start(s)" 30
	st_has run-synthetic grep out/build/make.args IOS_BUNDLE_DATA=
	# its smoke.cfg ends by itself; only smoke's waits for the script (FIX207)
	st_has run-synthetic grep out/build/Quake2.app/baseq2/smoke.cfg quit
	st_has extra-device-meanwhile grep out/build/Quake2.app/baseq2/smoke.cfg smoke_loop
	st_has run-synthetic file out/engine.1.log
	st_has run-synthetic file out/documents.1.list
	st_has run-synthetic nogrep state/launches -cfgdir
	# run --data: the paks and the three folders land in Documents/baseq2
	mkdir -p "$sroot/run-data" && mkdata run-data-src
	# a pak that is a link to a file is copied as that file, not as the link (TASK345)
	printf 'linked pak' > "$sroot/run-data-src/linked.bin" && ln -s "$sroot/run-data-src/linked.bin" "$sroot/run-data-src/baseq2/pak2.pak" || die "cannot link pak2.pak"
	ST_CMD="run --out @D@/out --data $sroot/run-data-src" st_case run-data extra ok "run ok, 1 start(s)" 30
	st_has run-data nogrep out/build/make.args IOS_BUNDLE_DATA=
	st_has run-data file state/container/Documents/baseq2/pak0.pak
	st_has run-data file state/container/Documents/baseq2/pak1.pak
	st_has run-data file state/container/Documents/baseq2/players/male/tris.md2
	st_has run-data file state/container/Documents/baseq2/video/idlog.cin
	st_has run-data file state/container/Documents/baseq2/music/02.ogg
	st_has run-data nofile state/container/Documents/baseq2/stray.cfg
	st_has run-data nofile state/container/Documents/baseq2/maps
	st_has run-data nofile state/container/Documents/baseq2/other
	st_has run-data nofile state/container/Documents/stray.pak
	st_has run-data nofile state/container/Documents/baseq2/baseq2
	st_has run-data grep out/documents.1.list "pak0.pak"
	ncase=$((ncase + 1))
	rule_f=$sroot/run-data/state/container/Documents/baseq2/pak2.pak
	if [ -L "$rule_f" ] || [ ! -f "$rule_f" ] || ! cmp -s "$rule_f" "$sroot/run-data-src/linked.bin"; then
		nfail=$((nfail + 1)); echo "ios-sim: selftest: FAIL run-data: pak2.pak, a link to a pak, is not a file with its bytes in Documents/baseq2"
	fi
	# the data is in no other place of the case: not in the build, the bundle
	if [ -n "$(find "$sroot/run-data/out/build" -name '*.pak' 2>/dev/null)" ]; then
		ncase=$((ncase + 1)); nfail=$((nfail + 1)); echo "ios-sim: selftest: FAIL run-data: a pak in the build tree"
	fi
	# the rule of which data is copied, scripts/lib/ios-data.sh (TASK345): the paks and the three folders,
	# and a config file, a game library, a stray or upper case pak and the other folders refused
	mkdata rule-src
	: > "$sroot/rule-src/baseq2/config.cfg"; : > "$sroot/rule-src/baseq2/game.dylib"; : > "$sroot/rule-src/baseq2/PAK2.PAK"
	rule_got=$(ios_data_list "$sroot/rule-src" 2>&1 | tr '\n' ' ')
	rule_bad=
	[ "$rule_got" = "pak0.pak pak1.pak players video music " ] || rule_bad="copies \"$rule_got\""
	for rule_n in pak0.pak players video music; do
		ios_data_refusal "$rule_n" > /dev/null 2>&1 && rule_bad="$rule_bad, refuses $rule_n"
	done
	for rule_n in config.cfg game.dylib PAK2.PAK maps other stray.pak.txt $'pak0.pak\n..\npak1.pak'; do
		[ -n "$(ios_data_refusal "$rule_n" 2>&1)" ] || rule_bad="$rule_bad, accepts $rule_n"
	done
	ncase=$((ncase + 1))
	if [ -n "$rule_bad" ]; then
		nfail=$((nfail + 1)); echo "ios-sim: selftest: FAIL data-rule: $rule_bad"
	fi
	# a pak whose name holds line breaks is refused, and nothing outside baseq2/ is copied: read as
	# lines it would name "..", the data folder (TASK345)
	mkdata run-data-nl-src
	printf 'pak' > "$sroot/run-data-nl-src/baseq2/"$'pak0.pak\n..\npak1.pak' || die "cannot make the pak with line breaks"
	ST_CMD="run --out @D@/out --data $sroot/run-data-nl-src" st_case run-data-newline extra ok "is not copied: a name with a line break in it is not copied" 30
	st_has run-data-newline file state/container/Documents/baseq2/pak0.pak
	st_has run-data-newline nofile state/container/Documents/stray.pak
	st_has run-data-newline nofile state/container/Documents/baseq2/stray.cfg
	st_has run-data-newline nofile state/container/Documents/baseq2/maps
	# run --no-data: no data in the bundle, the engine alone
	ST_CMD="run --out @D@/out --no-data --shot 0" st_case run-no-data extra ok "run ok, 1 start(s)" 30
	st_has run-no-data nogrep out/build/make.args IOS_BUNDLE_DATA=
	st_has run-no-data file out/screen.1.png
	st_has run-no-data file out/documents.1.list
	st_has run-no-data grep state/terminates terminate
	# --data refused before a device is made
	mkdir -p "$sroot/run-data-no-baseq2/src"
	ST_CMD="run --out @D@/out --data @D@/src" st_case run-data-no-baseq2 extra fail "holds no baseq2/ directory" 10
	st_has run-data-no-baseq2 nofile state/calls
	mkdir -p "$sroot/run-data-no-pak/src/baseq2" && printf x > "$sroot/run-data-no-pak/src/baseq2/readme.txt"
	ST_CMD="run --out @D@/out --data @D@/src" st_case run-data-no-pak extra fail "holds no .pak file" 10
	st_has run-data-no-pak nofile state/calls
	# a container that cannot be found: a failure, and the device is deleted
	mkdata run-no-container/src
	ST_CMD="run --out @D@/out --data $sroot/run-no-container/src" st_case run-no-container nocontainer fail "simctl get_app_container failed" 30
	# an app that outlives the bound is terminated and fails
	ST_CMD="run --out @D@/out" st_case run-app-stays appstays fail "did not quit within 2 s (IOS_SIM_RUN_SECONDS); terminated it" 30 IOS_SIM_RUN_SECONDS=2
	st_has run-app-stays grep state/terminates terminate
	# each --launch is a start, in order, with its own log and listing
	ST_CMD="run --out @D@/out --launch +map_base1 --launch +set_a_1" st_case run-two-launches extra ok "run ok, 2 start(s)" 30
	st_has run-two-launches file out/engine.1.log
	st_has run-two-launches file out/engine.2.log
	st_has run-two-launches file out/documents.2.list
	st_has run-two-launches grep state/launches "+map_base1"
	st_has run-two-launches grep state/launches "+set_a_1"
	# the usage: no --out, both data options, a limit that is not digits
	ST_CMD="run" st_case run-no-out extra fail "usage: scripts/ios-sim.sh" 5
	ST_CMD="run --out @D@/out --data /x --no-data" st_case run-data-and-no-data extra fail "usage: scripts/ios-sim.sh" 5
	ST_CMD="run --out @D@/out --no-data --data /x" st_case run-no-data-and-data extra fail "usage: scripts/ios-sim.sh" 5
	# --background: the other app, then the app again, in that order, once each
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background extra ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=0
	st_has run-background grep state/relaunches "com.apple.Preferences"
	st_has run-background file out/screen.1.png
	st_has run-background grep out/oslog.1.txt "fake log: quake2 line"
	ST_CMD="run --out @D@/out --no-data --background 1" st_case run-background-default-shot extra ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=0
	st_has run-background-default-shot file out/oslog.1.txt
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background-order extra ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=0
	st_has run-background-order line1 state/relaunches "com.apple.Preferences"
	st_has run-background-order line2 state/relaunches "org.example.selftest"
	# the shot is after the return, not before the background (the app lives 5 s here)
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background-before-shot bgshot ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=2
	st_has run-background-before-shot grep state/relaunches "com.apple.Preferences"
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background-fails bgfail fail "simctl launch of the other app (com.apple.Preferences) failed" 30 IOS_SIM_BACKGROUND_AFTER=0
	# the app ends during the background: the return is a restart, the run fails before any shot
	ST_CMD="run --out @D@/out --no-data --background 2 --shot 0" st_case run-background-app-dies bgdies fail "the app did not survive the background" 30 IOS_SIM_BACKGROUND_AFTER=0
	st_has run-background-app-dies nofile out/screen.1.png
	ST_CMD="run --out @D@/out --no-data" st_case run-no-background extra ok "run ok, 1 start(s)" 30
	st_has run-no-background nofile state/relaunches
	ST_CMD="run --out @D@/out --background 3s" st_case run-background-not-digits extra fail "--background must be a number of seconds" 5
	# the other app is the SDK's: tvOS has no com.apple.Preferences (TASK23 slice 3); IOS_SIM_BACKGROUND_APP overrides
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background-tvos tvos ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=0 IOS_SIM_SDK=appletvsimulator
	st_has run-background-tvos line1 state/relaunches "com.apple.TVSettings"
	ST_CMD="run --out @D@/out --no-data --background 1 --shot 0" st_case run-background-app-set extra ok "run ok, 1 start(s)" 30 IOS_SIM_BACKGROUND_AFTER=0 IOS_SIM_BACKGROUND_APP=org.example.other
	st_has run-background-app-set line1 state/relaunches "org.example.other"
	ST_CMD="run --out @D@/out --no-data --background 1" st_case run-background-app-bad extra fail "IOS_SIM_BACKGROUND_APP must be a bundle identifier" 5 IOS_SIM_BACKGROUND_AFTER=0 'IOS_SIM_BACKGROUND_APP=x;y'
	# the value is judged only when --background uses it
	ST_CMD="run --out @D@/out --no-data" st_case run-background-app-bad-unused extra ok "run ok, 1 start(s)" 30 'IOS_SIM_BACKGROUND_APP=x;y'
	ST_CMD="run --out @D@/out --no-data --background 1" st_case run-background-after-not-digits extra fail "IOS_SIM_BACKGROUND_AFTER must be" 5 IOS_SIM_BACKGROUND_AFTER=x
	ST_CMD="run --out @D@/out --shot 3s" st_case run-shot-not-digits extra fail "--shot must be a number of seconds" 5
	ST_CMD="run --out @D@/out" st_case run-limit-not-digits extra fail "IOS_SIM_RUN_SECONDS must be" 5 IOS_SIM_RUN_SECONDS=1h
	# a --launch word is split at spaces and never matched against the files of the directory the script runs in
	mkdir -p "$sroot/glob-cwd" && : > "$sroot/glob-cwd/+xfile"
	ST_CWD="$sroot/glob-cwd" ST_CMD="run --out @D@/out --no-data --launch +x*" st_case run-launch-no-glob extra ok "run ok, 1 start(s)" 30
	st_has run-launch-no-glob grep state/launches "+x*"
	st_has run-launch-no-glob nogrep state/launches "+xfile"
	# a start that ended on its own must show the engine's own quit path in its log, or it was killed or it crashed
	ST_CMD="run --out @D@/out --no-data" st_case run-app-killed killed fail "does not show its own quit path" 30
	# no game data: the app writes only the missing-data text and quits; that is its own quit path
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-quits nodata ok "run ok, 1 start(s)" 30
	# FIX88: the alert's text with the rename sentence is its whole line too, and a \r\n output is read as lines
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-rename nodatarename ok "run ok, 1 start(s)" 30
	# FIX88: the missing-data text is the alert's whole line: its opening sentence alone (an +echo), or the
	# whole text inside a longer line, is not that quit path
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-echoed echodata fail "does not show its own quit path" 30
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-inline inlinedata fail "does not show its own quit path" 30
	# FIX88: after the alert the app must reach Sys_Quit's last line: one that crashed in the shutdown fails
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-crash-after-alert alertcrash fail "does not show Sys_Quit's last line" 30
	# FIX88: Sys_Quit's line is the last of the engine's output: a Com_Printf dash line after the alert
	# (the shutdown's own) followed by more of the engine's output is not it
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-dash-then-more alertdashmore fail "does not show Sys_Quit's last line" 30
	# FIX88: the alert's text must be on the app's stdout too: a final dash line alone is not enough
	ST_CMD="run --out @D@/out --no-data" st_case run-missing-data-alert-not-echoed alertnoecho fail "does not show Sys_Quit's last line" 30
	# FIX88: each start is judged by its own log: a second start that dies before it prints is not judged by
	# the first one's log, which holds the shutdown line
	ST_CMD="run --out @D@/out --no-data --launch +a --launch +b" st_case run-second-start-dies-unprinted seconddies fail "the engine wrote no qconsole.log in Documents/baseq2 after start 2" 30
	st_has run-second-start-dies-unprinted file out/engine.1.log
	st_has run-second-start-dies-unprinted nofile out/engine.2.log
	ST_CMD="run --out @D@/out --no-data" st_case run-app-crashed crashed fail "does not show its own quit path" 30
	ST_CMD="run --out @D@/out --no-data --launch +a --launch +b" st_case run-second-start-killed killed fail "start 1: the app ended and engine.1.log does not show" 30
	# with --shot the script ends the app itself: no quit path is due; an app that ended before the shot is said so
	ST_CMD="run --out @D@/out --no-data --shot 0" st_case run-shot-ends-app-no-quit-path killed ok "run ok, 1 start(s)" 30
	st_has run-shot-ends-app-no-quit-path file out/screen.1.png
	ST_CMD="run --out @D@/out --no-data --shot 6" st_case run-ended-before-shot extra ok "the app ended before the screenshot" 30
	st_has run-ended-before-shot nofile out/screen.1.png
	ST_CMD="run --out @D@/out --no-data --shot 6" st_case run-killed-before-shot killed fail "does not show its own quit path" 30
	# the fake's terminate kills only the process it started: a PID in app.pid that now runs something else survives
	ncase=$((ncase + 1))
	mkdir -p "$sroot/fake-terminate-stale/state"
	sleep 30 &
	spid=$!
	printf '%s\n' "$spid" > "$sroot/fake-terminate-stale/state/app.pid"
	printf '%s\n' "sleep 31.1" > "$sroot/fake-terminate-stale/state/app.cmd"
	FAKE_STATE="$sroot/fake-terminate-stale/state" "$sroot/bin/xcrun" simctl terminate AAAAAAAA-0000-0000-0000-000000000001 com.example
	# a signal and its reap are asynchronous: give a wrongly sent signal up to 3 s to show before deciding
	i=0
	while kill -0 "$spid" 2>/dev/null && [ "$i" -lt 6 ]; do # bounded-run: allowed: selftest: waits for a wrongly sent signal to show
		sleep 0.5
		i=$((i + 1))
	done
	if kill -0 "$spid" 2>/dev/null; then # bounded-run: allowed: selftest: the stale pid must still run
		echo "ios-sim: selftest: ok fake-terminate-stale"
	else
		echo "ios-sim: selftest: FAIL fake-terminate-stale: the fake's terminate killed a PID that is not its app"
		nfail=$((nfail + 1))
	fi
	kill "$spid" 2>/dev/null; wait "$spid" 2>/dev/null # bounded-run: allowed: selftest: ends its own sleep
	# the runtime pick: the newest runtime that lists the device type, the general one on a tie
	st_case runtime-tie-picks-general rttie ok "iOS 27.2)" 30
	st_case runtime-newer-bound-picks-general rtnewer ok "iOS 27.2)" 30
	st_case runtime-tie-both-list-picks-most rttielist ok "iOS 27.2)" 30
	st_case runtime-tie-unlisted-picks-unlisted rtnolist ok "iOS 27.2)" 30
	st_case runtime-version-numeric rtnum ok "iOS 27.10)" 30
	st_case runtime-none-lists-type rtnone fail "iPhone 17 is not supported by any available iOS runtime; tried iOS 27.2 bound (com.apple.CoreSimulator.SimRuntime.iOS-bound-27.2)" 30
	st_case runtime-list-empty rtempty fail "no available iOS runtime" 30
	st_case runtime-bad-version rtbadver fail "the iOS runtime iOS x (com.apple.CoreSimulator.SimRuntime.iOS-x) has no numeric version" 30
	st_case runtime-bad-version-not-candidate-skipped rtbadnon ok "iOS 27.2)" 30
	st_case runtime-set-version-tie-picks-general rttie ok "iOS 27.2)" 30 IOS_SIM_RUNTIME=27.2
	st_case runtime-set-name-picks-general rttie ok "iOS 27.2)" 30 "IOS_SIM_RUNTIME=iOS 27.2"
	st_case runtime-set-version-tie-both-list-picks-most rttielist ok "iOS 27.2)" 30 IOS_SIM_RUNTIME=27.2
	st_case runtime-set-bound-refused rttie fail "iPhone 17 is not supported by iOS 27.2 bound" 30 IOS_SIM_RUNTIME=com.apple.CoreSimulator.SimRuntime.iOS-bound-27.2
	st_case runtime-set-general rttie ok "iOS 27.2)" 30 IOS_SIM_RUNTIME=com.apple.CoreSimulator.SimRuntime.iOS-27-2
	# the Apple TV build (TASK23): IOS_SIM_SDK=appletvsimulator builds for that SDK and picks the
	# tvOS runtime and the Apple TV type; unset, the same lists give the iPhone on iOS
	st_case tvos-picks-tvos-runtime tvos ok "(com.apple.CoreSimulator.SimDeviceType.Apple-TV-4K-4th-generation, tvOS 27.2)" 30 IOS_SIM_SDK=appletvsimulator
	st_has tvos-picks-tvos-runtime grep state/calls "com.apple.CoreSimulator.SimRuntime.tvOS-27-2"
	st_has tvos-picks-tvos-runtime grep out/build/make.args " IOS_SDK=appletvsimulator "
	st_case tvos-lists-default-is-iphone tvos ok "(com.apple.CoreSimulator.SimDeviceType.iPhone-17, iOS 27.2)" 30
	st_has tvos-lists-default-is-iphone grep out/build/make.args " IOS_SDK=iphonesimulator "
	st_case tvos-without-tvos-runtime tvtypes fail "no available tvOS runtime" 30 IOS_SIM_SDK=appletvsimulator
	# the Apple Vision Pro build (TASK175): IOS_SIM_SDK=xrsimulator builds for that SDK and picks
	# the visionOS (xrOS) runtime and the Apple Vision Pro type; unset, the same lists give the
	# iPhone on iOS; the tvOS build on them finds no Apple TV type
	st_case xros-picks-xros-runtime xros ok "(com.apple.CoreSimulator.SimDeviceType.Apple-Vision-Pro-4K, visionOS 27.2)" 30 IOS_SIM_SDK=xrsimulator
	st_has xros-picks-xros-runtime grep state/calls "com.apple.CoreSimulator.SimRuntime.xrOS-27-2"
	st_has xros-picks-xros-runtime grep out/build/make.args " IOS_SDK=xrsimulator "
	st_case xros-lists-default-is-iphone xros ok "(com.apple.CoreSimulator.SimDeviceType.iPhone-17, iOS 27.2)" 30
	st_has xros-lists-default-is-iphone grep out/build/make.args " IOS_SDK=iphonesimulator "
	st_case xros-lists-tvos-no-type xros fail "no device type Apple TV 4K (4th generation)" 30 IOS_SIM_SDK=appletvsimulator
	st_case xros-without-xros-runtime xrtypes fail "no available visionOS runtime" 30 IOS_SIM_SDK=xrsimulator
	st_case sdk-iphoneos-refused extra fail "IOS_SIM_SDK must be iphonesimulator (the default), appletvsimulator or xrsimulator" 5 IOS_SIM_SDK=iphoneos
	st_has sdk-iphoneos-refused line1 run.log "IOS_SIM_SDK must be"
	st_has sdk-iphoneos-refused nofile out/build/make.args
	st_case sdk-xros-refused extra fail "IOS_SIM_SDK must be iphonesimulator (the default), appletvsimulator or xrsimulator" 5 IOS_SIM_SDK=xros
	st_has sdk-xros-refused nofile out/build/make.args
	st_case sdk-shell-text-refused extra fail "IOS_SIM_SDK must be iphonesimulator (the default), appletvsimulator or xrsimulator" 5 'IOS_SIM_SDK=$(touch sdk-ran)'
	st_has sdk-shell-text-refused line1 run.log "IOS_SIM_SDK must be"
	st_has sdk-shell-text-refused nofile out/build/make.args
	st_case list-empty empty fail "simctl list devices: no device list" 30
	st_case list-fails listfail fail "simctl list devices failed" 30
	st_case list-hangs hang fail "timed out after 2 s: xcrun simctl list devices" 10 IOS_SIM_LIST_SECONDS=2
	st_case device-from-before-gone vanish ok "not a failure): 22222222-2222-2222-2222-222222222222" 30
	ST_CMD="run --out @D@/out" st_case run-device-from-before-gone vanish ok "not a failure): 22222222-2222-2222-2222-222222222222" 30
	# the launcher of the device (TASK180): one line before the device is deleted, from the device's own
	# launchd (simctl spawn on this run's UDID), for each SDK: no crash, a crash, a query that fails
	for sdk in iphonesimulator:extra:SpringBoard appletvsimulator:tvos:PineBoard xrsimulator:xros:SurfBoard; do
		l_sdk=${sdk%%:*}; l_rest=${sdk#*:}; l_sc=${l_rest%%:*}; l_lab=${l_rest#*:}; l_n=${l_sdk%simulator}
		st_case launcher-no-crash-$l_n "$l_sc" ok "launcher: no crash" 30 IOS_SIM_SDK="$l_sdk"
		st_case launcher-crash-$l_n "$l_sc" fail "launcher: 1 crash(es): com.apple.$l_lab, pid 100 -> 200, last exit status -11" 30 IOS_SIM_SDK="$l_sdk" FAKE_LAUNCHER=crash
		st_has launcher-crash-$l_n grep state/calls "simctl delete AAAAAAAA-"
		st_case launcher-unknown-$l_n "$l_sc" fail "launcher: unknown (launchctl list failed in the device)" 30 IOS_SIM_SDK="$l_sdk" FAKE_LAUNCHER=qfail
	done
	# the same in run, and the device is shut down and deleted after a crash, on each path
	ST_CMD="run --out @D@/out" st_case launcher-run-no-crash extra ok "launcher: no crash" 30
	ST_CMD="run --out @D@/out" st_case launcher-run-crash extra fail "launcher: 1 crash(es): com.apple.SpringBoard" 30 FAKE_LAUNCHER=crash
	st_has launcher-run-crash grep state/calls "simctl shutdown AAAAAAAA-"
	st_has launcher-run-crash grep state/calls "simctl delete AAAAAAAA-"
	st_has launcher-run-crash nogrep out/devices.after.json "AAAAAAAA-"
	ST_CMD="run --out @D@/out" st_case launcher-run-unknown extra fail "launcher: unknown (the device's launchd lists no com.apple.SpringBoard)" 30 FAKE_LAUNCHER=nolabel
	# a crash by its other signs: no pid, or the same pid with a new status
	st_case launcher-crash-no-pid extra fail "pid 100 -> -, last exit status -11" 30 FAKE_LAUNCHER=crashdead
	st_case launcher-crash-new-pid-clean-exit extra fail "pid 100 -> 200, last exit status 0" 30 FAKE_LAUNCHER=restart
	st_case launcher-crash-new-status extra fail "launcher: 1 crash(es)" 30 FAKE_LAUNCHER=crashstatus
	# the baseline that cannot be read, a line that cannot be read, a launcher not running at the start
	st_case launcher-unknown-baseline extra fail "launcher: unknown (launchctl list failed in the device)" 30 FAKE_LAUNCHER=qfailbase
	st_case launcher-unknown-garbage extra fail "launcher: unknown (the device's launchd line for com.apple.SpringBoard cannot be read)" 30 FAKE_LAUNCHER=garbage
	st_case launcher-unknown-not-running extra fail "launcher: unknown (com.apple.SpringBoard was not running at the start)" 30 FAKE_LAUNCHER=norun
	# IOS_SIM_LAUNCHER_CRASH_OK=1 lets a crash pass (the line stays), and an unknown too; nothing else does
	st_case launcher-crash-ok extra ok "launcher: 1 crash(es)" 30 FAKE_LAUNCHER=crash IOS_SIM_LAUNCHER_CRASH_OK=1
	st_case launcher-unknown-ok extra ok "launcher: unknown (" 30 FAKE_LAUNCHER=qfail IOS_SIM_LAUNCHER_CRASH_OK=1
	st_case launcher-crash-ok-not-one extra fail "launcher: 1 crash(es)" 30 FAKE_LAUNCHER=crash IOS_SIM_LAUNCHER_CRASH_OK=yes
	# a run that dies on another failure after the boot still says what its launcher did and deletes its device
	st_case launcher-line-on-early-failure nocontainer fail "launcher: no crash" 30
	# a launcher that crashed during the boot: the baseline already reads a new pid and status -11; a boot that fails
	# still prints the line; a check that hangs is killed at its 30 s bound (the generic check below finds a
	# hung call left running) and is an unknown
	st_case launcher-crash-before-run extra fail "launcher: 1 crash(es) before the run: com.apple.SpringBoard, pid 200, last exit status -11" 30 FAKE_LAUNCHER=bootcrash
	ST_CMD="run --out @D@/out" st_case launcher-run-crash-before-run extra fail "launcher: 1 crash(es) before the run: com.apple.SpringBoard" 30 FAKE_LAUNCHER=bootcrash
	st_case launcher-boot-fails bootfail fail "launcher: unknown (the device did not boot)" 30
	st_has launcher-boot-fails grep state/calls "simctl delete AAAAAAAA-"
	ST_OUTER=150 st_case launcher-check-hangs extra fail "timed out after 30 s: xcrun simctl spawn" 100 FAKE_LAUNCHER=hang2
	st_has launcher-check-hangs grep run.log "launcher: unknown (launchctl list failed in the device)"
	# the first read (the baseline) has its own hang case (FIX131), so a split of the call site keeps its bound
	ST_OUTER=150 st_case launcher-baseline-hangs extra fail "timed out after 30 s: xcrun simctl spawn" 100 FAKE_LAUNCHER=hang1
	st_has launcher-baseline-hangs grep run.log "launcher: unknown (launchctl list failed in the device)"
	st_has launcher-baseline-hangs line1 state/lcalls 1
	# a signal during a bounded call stops that call's child too (FIX131)
	st_signal launcher-term-stops-read TERM
	st_signal launcher-hup-stops-read HUP
	st_signal launcher-int-stops-read INT
	# and one during the wait for a turn, which no bounded call holds, ends the app and the device (FIX458)
	st_signal turn-term-stops-app TERM ok turnhang
	# each check of the hung call KILLs the pid in hang.pid only while it runs hang.cmd: a decoy the fake
	# started, named in hang.pid but running another command, is left running (FIX171)
	st_case hung-call-decoy hangdecoy ok "launcher: no crash" 30
	st_decoy hung-call-decoy
	st_signal launcher-term-decoy TERM hang1decoy
	st_decoy launcher-term-decoy
	# the decoy check tells a signal from an end of its own, and neither from a decoy left alone (FIX189):
	# two mutants of the fake's decoy, each caught by its own reason
	st_case hung-call-decoy-term hangdecoy ok "launcher: no crash" 30 FAKE_DECOY=term
	st_decoy hung-call-decoy-term "which is not the hung call, was signalled (TERM)"
	st_case hung-call-decoy-early hangdecoy ok "launcher: no crash" 30 FAKE_DECOY=early
	st_decoy hung-call-decoy-early "ended on its own before the release (the early mutant ended it)"
	# only this run's device is asked
	st_has launcher-no-crash-iphone nogrep state/calls "spawn 11111111-"
	st_has launcher-no-crash-iphone grep state/calls "simctl spawn AAAAAAAA-"
	st_case own-device-left leftover fail "is still listed after its delete" 30
	ST_CMD="run --out @D@/out" st_case run-own-device-left leftover fail "is still listed after its delete" 30
	st_case create-times-out createhang fail "deleting AAAAAAAA-0000-0000-0000-" 30 IOS_SIM_CREATE_SECONDS=2
	st_case created-device-not-listed ghost fail "is not in the device list taken after simctl create" 30
	st_case created-device-listed-before reuse fail "was already listed before simctl create" 30
	st_case lost-device-listed-before samename fail "not deleting 55555555-5555-5555-5555-555555555555" 30 IOS_SIM_CREATE_SECONDS=2
	st_case launch-ignores-term launchterm ok "the launch client did not exit after the app" 40
	st_case family-refused floorrefused fail "ref_metal refused it (its floor)" 30
	# FIX207: the window opens as the screen is, turns live and comes back; tvOS has no turn
	st_has extra-device-meanwhile grep run.log "turn 1: window 8x16, insets left 0 top 2 right 0 bottom 2 pixels, drawable 8x12 live"
	st_has extra-device-meanwhile grep run.log "turn 2: window 16x8, insets left 2 top 0 right 2 bottom 1 pixels, drawable 12x7 live"
	st_has launcher-no-crash-appletv nogrep out/engine.log "Orientation: asking"
	st_case window-opened-turned openedturned fail "the window 16x8 is not the screen's 8x16 pixels" 30
	st_case window-does-not-turn noturn fail "turn 1: the window is ?x?, not 8x16" 30 IOS_SIM_SMOKE_SECONDS=5
	st_case turn-by-vid-restart turnrestart fail "a turn restarted the video" 30
	st_case turn-drawable-stays turnstale fail "turn 1: Drawable size 12x7 live is not 8x12 live, the window less the insets" 30
	st_case turn-back-other-insets turnback fail "turn 2 did not bring back the start's insets" 30
	st_case turn-back-insets-2-pixels-off turnnear ok "smoke ok" 30
	st_has turn-back-insets-2-pixels-off grep run.log "turn 2: window 16x8, insets left 2 top 0 right 2 bottom 3 pixels, drawable 12x5 live"
	st_case turn-line-is-not-run turntext fail "turn 1: the window is ?x?, not 8x16" 30 IOS_SIM_SMOKE_SECONDS=5
	st_has turn-line-is-not-run grep out/engine.log 'insets left a[$(touch${IFS}'
	st_has turn-line-is-not-run nofile state/ran
	st_case drawable-not-window-less-insets wrongdrawable fail "is not the window less the insets" 30
	st_case frame-of-the-safe-rectangle safeframe fail "the frame is 12x7, not 16x8" 30
	st_case no-safe-area-line nosafeline fail "engine.log has no safe area line" 30 IOS_SIM_SMOKE_SECONDS=5
	st_case lit-pixel-outside-safe-area litoutside fail "outside the safe rectangle" 30
	st_case nothing-inside-safe-area blackapp fail "nothing inside the safe rectangle" 30
	st_case present-stretched stretched fail "is not the frame q2_0000.tga pixel for pixel" 30
	st_case present-cropped cropped fail "is not the frame q2_0000.tga pixel for pixel" 30
	st_case present-shifted shifted fail "is not the frame q2_0000.tga pixel for pixel" 30
	st_case present-colour-within-tolerance colourshift ok "smoke ok" 30
	st_case container-hangs containerhang fail "s: xcrun simctl get_app_container" 25 IOS_SIM_SMOKE_SECONDS=10
	st_case app-killed killed fail "it was killed or it crashed" 30
	st_case app-crashed crashed fail "it was killed or it crashed" 30
	st_case app-does-not-quit appstays fail "it was killed or it crashed" 40 IOS_SIM_SMOKE_SECONDS=10
	st_case quit-without-renderer-close noclose fail "it was killed or it crashed" 30
	st_case one-vid-restart restartonce ok "smoke ok" 30
	st_case vid-restart-loop restartloop fail "a restart loop" 30
	# FIX342: a step of the wall clock during a case (timed set it 402 s and 944 s ahead on a loaded VM,
	# 2026-12-10) is not time the case took; a case that really hangs still fails at the outer bound, and
	# one that takes longer than its limit still fails the limit
	FAKE_CLOCK=$sroot/clock-step PATH="$sroot/clockbin:$PATH" st_case clock-step-not-counted extra ok "smoke ok" 30
	ST_OUTER=5 st_must_fail "the smoke outlived 5 s" hang-past-outer-bound extra fail "timed out after 30 s: xcrun simctl spawn" 100 FAKE_LAUNCHER=hang1
	st_must_fail "more than 1 s" slower-than-limit createhang fail "deleting AAAAAAAA-0000-0000-0000-" 1 IOS_SIM_CREATE_SECONDS=2
	st_case smoke-limit-not-digits extra fail "IOS_SIM_SMOKE_SECONDS must be" 5 IOS_SIM_SMOKE_SECONDS=3m
	st_case boot-limit-not-digits extra fail "IOS_SIM_BOOT_SECONDS must be" 5 IOS_SIM_BOOT_SECONDS=1e3
	st_case list-limit-not-digits extra fail "IOS_SIM_LIST_SECONDS must be" 5 IOS_SIM_LIST_SECONDS=-1
	st_case create-limit-not-digits extra fail "IOS_SIM_CREATE_SECONDS must be" 5 "IOS_SIM_CREATE_SECONDS= 9"
	st_case settle-limit-not-digits extra fail "IOS_SIM_SETTLE_SECONDS must be" 5 IOS_SIM_SETTLE_SECONDS=x
	# TASK200: --toggle, the iPhone Duo's screens switched after the shot. The game follows the screen
	# that is on: passes, and each state is shot from the display that is on
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 2" st_case run-toggle toggleok ok "toggle 2/2: primary on: primary 84 of 128 pixels lit" 30 IOS_SIM_TOGGLE_SECONDS=0
	st_has run-toggle grep run.log "toggle 1/2: primary off: primary-1 84 of 128 pixels lit, launcher no crash"
	st_has run-toggle file out/toggle.1.2.primary-off.primary-1.bmp
	st_has run-toggle grep state/calls "screenConfig --display=primary power off"
	# the game drawing nothing after a switch, and a launcher crash at one, fail the run
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-dark toggledark fail "toggle 1/1: primary off: FAIL: the game drew nothing on primary-1 (0 of 128 pixels lit" 30 IOS_SIM_TOGGLE_SECONDS=0
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-launcher-crash toggleok fail "toggle 1/1: primary off: FAIL: a launcher crash: com.apple.SpringBoard" 30 IOS_SIM_TOGGLE_SECONDS=0 FAKE_LAUNCHER=crash
	ST_CMD="run --out @D@/out --no-data --toggle 1" st_case run-toggle-no-shot extra fail "--toggle needs --shot" 5
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 0" st_case run-toggle-not-a-count extra fail "--toggle must be a number of cycles" 5
	# a count too big for a bash integer is refused at the parse, not run as no toggle at all
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 99999999999999999999" st_case run-toggle-too-many toggleok fail "--toggle must be at most 999 cycles" 5 IOS_SIM_TOGGLE_SECONDS=0
	# a wait too long to be meant is refused before a device is made
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-wait-too-long toggleok fail "IOS_SIM_TOGGLE_SECONDS must be a number of seconds of at most 4 digits" 5 IOS_SIM_TOGGLE_SECONDS=10000
	ST_CMD="run --out @D@/out --no-data --shot 0 --background 10000" st_case run-background-too-long extra fail "--background must be a number of seconds of at most 4 digits" 5
	# the toggles count against the start's limit: a wait as long as the limit, so the second switch is never begun,
	# however the whole seconds of SECONDS fall
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-limit toggleok fail "the app did not quit within 3 s (IOS_SIM_RUN_SECONDS): at toggle 1/1; terminated it" 40 IOS_SIM_TOGGLE_SECONDS=3 IOS_SIM_RUN_SECONDS=3
	# the app that ends at a switch (the fake's power off returns once it has) fails that switch: the home
	# screen is lit and the shot ended the start, so no other check sees it. The wait of 1 s, and the shot
	# after it, are for the app's supervisor, which ends just after the app
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-app-ends toggleends fail "toggle 1/1: primary off: FAIL: the app has ended" 40 IOS_SIM_TOGGLE_SECONDS=1
	# IOS_SIM_LAUNCHER_CRASH_OK=1 reports a launcher crash at a switch and lets it pass, as at the end
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-launcher-crash-ok toggleok ok "toggle 1/1: primary off: a launcher crash: com.apple.SpringBoard" 30 IOS_SIM_TOGGLE_SECONDS=0 FAKE_LAUNCHER=crash IOS_SIM_LAUNCHER_CRASH_OK=1
	# a compressed BMP (BI_RLE8 in its header) is refused, not miscounted
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-compressed togglerle fail "a compressed BMP (compression 1)" 30 IOS_SIM_TOGGLE_SECONDS=0
	# a pixel offset inside the header is refused: the header's own bytes would be counted as pixels
	ST_CMD="run --out @D@/out --no-data --shot 0 --toggle 1" st_case run-toggle-offset togglehdr fail "a BMP whose pixels start at byte 30, inside its header" 30 IOS_SIM_TOGGLE_SECONDS=0
	# the mutants of the toggle, each a copy of this script with one marked line replaced, each caught by
	# its own case for its own reason: a switch skipped (the outer display stays on, so the inner one
	# shows nothing) fails run-toggle; a lit-pixel check that always passes lets run-toggle-dark pass
	st_mutant toggle-power 'true' run-toggle toggleok ok "the smoke failed" "FAIL: the game drew nothing on primary-1" \
		"run --out @D@/out --no-data --shot 0 --toggle 2" IOS_SIM_TOGGLE_SECONDS=0
	st_mutant toggle-lit ':' run-toggle-dark toggledark fail "the smoke passed" "toggle 1/1: primary off: primary-1 0 of 128 pixels lit" \
		"run --out @D@/out --no-data --shot 0 --toggle 1" IOS_SIM_TOGGLE_SECONDS=0
	# no cap lets the 20-digit count through: the cycle's test errs, no toggle runs and the run passes
	st_mutant toggle-cap ':' run-toggle-too-many toggleok fail "the smoke passed" "run ok, 1 start(s)" \
		"run --out @D@/out --no-data --shot 0 --toggle 99999999999999999999" IOS_SIM_TOGGLE_SECONDS=0
	# no app check lets the ended app's lit home screen pass
	st_mutant toggle-alive ':' run-toggle-app-ends toggleends fail "the smoke passed" "toggle 1/1: primary off: primary-1 84 of 128 pixels lit" \
		"run --out @D@/out --no-data --shot 0 --toggle 1" IOS_SIM_TOGGLE_SECONDS=1
	# no limit on the toggles' time lets a start run past IOS_SIM_RUN_SECONDS
	st_mutant toggle-limit ':' run-toggle-limit toggleok fail "the smoke passed" "toggle 1/1: primary on: primary 84 of 128 pixels lit" \
		"run --out @D@/out --no-data --shot 0 --toggle 1" IOS_SIM_TOGGLE_SECONDS=3 IOS_SIM_RUN_SECONDS=3
	if [ "$nfail" -ne 0 ]; then
		echo "ios-sim: selftest: $nfail of $ncase cases failed"
		exit 1
	fi
	echo "ios-sim: selftest: ok ($ncase cases)"
	_ok=1
	exit 0
}

if [ $# -eq 1 ] && [ "$1" = selftest ]; then
	selftest
fi
mode=${1:-}
[ $# -ge 1 ] && shift
out=
data=
nodata=0
shot=
bg=
toggle=
toggle_bad=0
launches=()
case $mode in
smoke)
	[ $# -eq 2 ] && [ "$1" = --out ] || usage
	out=$2 ;;
run)
	while [ $# -gt 0 ]; do
		case $1 in
		--out) [ $# -ge 2 ] && [ -z "$out" ] || usage; out=$2; shift 2 ;;
		--data) [ $# -ge 2 ] && [ -z "$data" ] && [ "$nodata" = 0 ] || usage; data=$2; shift 2 ;;
		--no-data) [ -z "$data" ] && [ "$nodata" = 0 ] || usage; nodata=1; shift ;;
		--launch) [ $# -ge 2 ] || usage; launches+=("$2"); shift 2 ;;
		--shot) [ $# -ge 2 ] && [ -z "$shot" ] || usage; shot=$2; shift 2 ;;
		--background) [ $# -ge 2 ] && [ -z "$bg" ] || usage; bg=$2; shift 2 ;;
		--toggle) [ $# -ge 2 ] && [ -z "$toggle" ] || usage; toggle=$2; shift 2 ;;
		*) usage ;;
		esac
	done ;;
*) usage ;;
esac
[ -n "$out" ] || usage

digits() # <name> <value> [most digits]
{
	case $2 in
	''|*[!0-9]*) die "$1 must be a number of seconds, digits only, not \"$2\"" ;;
	esac
	[ -z "${3-}" ] || [ "${#2}" -le "$3" ] || die "$1 must be a number of seconds of at most $3 digits, not \"$2\""
}
boot_s=${IOS_SIM_BOOT_SECONDS-300}
smoke_s=${IOS_SIM_SMOKE_SECONDS-180}
list_s=${IOS_SIM_LIST_SECONDS-60}
create_s=${IOS_SIM_CREATE_SECONDS-120}
run_s=${IOS_SIM_RUN_SECONDS-3600}
digits IOS_SIM_BOOT_SECONDS "$boot_s"
digits IOS_SIM_SMOKE_SECONDS "$smoke_s"
digits IOS_SIM_LIST_SECONDS "$list_s"
digits IOS_SIM_CREATE_SECONDS "$create_s"
digits IOS_SIM_RUN_SECONDS "$run_s"
[ -z "$shot" ] || digits "--shot" "$shot"
# --background and IOS_SIM_TOGGLE_SECONDS are slept through in one piece, with no limit around the sleep
[ -z "$bg" ] || digits "--background" "$bg" 4
if [ -n "$toggle" ]; then
	case $toggle in
	''|*[!0-9]*|0*) die "--toggle must be a number of cycles from 1, digits only, not \"$toggle\"" ;;
	esac
	# at most 3 digits: a count too big for a bash integer would make the cycle's test an error, run no
	# toggle and pass the run
	[ "${#toggle}" -le 3 ] || die "--toggle must be at most 999 cycles, not \"$toggle\"" # TASK200 mutant toggle-cap
	[ -n "$shot" ] || die "--toggle needs --shot: the screens are switched after the shot"
	toggle_s=${IOS_SIM_TOGGLE_SECONDS-8}
	digits IOS_SIM_TOGGLE_SECONDS "$toggle_s" 4
fi
bgafter=${IOS_SIM_BACKGROUND_AFTER-15}
digits IOS_SIM_BACKGROUND_AFTER "$bgafter"
# the SDK of the build (TASK23): the iOS simulator's, or the Apple TV simulator's; nothing else
# reaches make or the runtime pick
case ${IOS_SIM_SDK:-} in
''|iphonesimulator) ;;
appletvsimulator) ;;
xrsimulator) ;;
*) die "IOS_SIM_SDK must be iphonesimulator (the default), appletvsimulator or xrsimulator" ;;
esac
# TASK23 slice 3: the other app --background launches. com.apple.Preferences is the iPhone's and iPad's
# (and visionOS's); the Apple TV simulator has its own settings app
if [ -n "$bg" ]; then
	bg_app=${IOS_SIM_BACKGROUND_APP-}
	if [ -z "$bg_app" ]; then
		case ${IOS_SIM_SDK:-} in
		appletvsimulator) bg_app=com.apple.TVSettings ;;
		*) bg_app=com.apple.Preferences ;;
		esac
	fi
	case $bg_app in
	''|[!A-Za-z0-9]*|*[!A-Za-z0-9.-]*) die "IOS_SIM_BACKGROUND_APP must be a bundle identifier (letters, digits, dots and hyphens), not \"$bg_app\"" ;;
	esac
fi

# the owner's data: checked before anything is built or created
if [ -n "$data" ]; then
	[ -d "$data/baseq2" ] || die "--data $data holds no baseq2/ directory"
	data=$(cd "$data" && pwd -P) || die "cannot enter --data"
	ios_data_has_pak "$data" || die "--data $data/baseq2 holds no .pak file"
fi
digits IOS_SIM_SETTLE_SECONDS "${IOS_SIM_SETTLE_SECONDS-3}" 4

for tool in xcrun python3 make plutil; do
	command -v "$tool" >/dev/null 2>&1 || die "$tool not found: a missing tool is a failure"
done

# outside the checkout before anything is made, and again once resolved
case "$out" in /*) ;; *) out=$PWD/$out ;; esac
case "$out/" in "$repo/"*|"$(cd "$(dirname "$0")/.." && pwd -L)/"*) die "--out must be outside the checkout ($repo), not $out" ;; esac
mkdir -p "${out:?}" || die "cannot create $out"
out=$(cd "${out:?}" && pwd -P) || die "cannot enter $out"
case "$out/" in "$repo/"*) die "--out must be outside the checkout ($repo), not $out" ;; esac

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ios-sim.XXXXXX") || die "no scratch directory"
udid=
lpid=
late=
# late_signal: the INT, TERM and HUP trap while cleanup's own bounded calls
# run (a second signal): the bounded call it cut short is stopped with its
# whole group, the scratch directory goes, and the script ends; the device
# is left, and said
late_signal()
{
	if bench_deferred 1; then return 0; fi
	trap '' INT TERM HUP
	if [ -n "${BENCH_BOUNDED_PID:-}" ]; then
		bench_stop_group "$BENCH_BOUNDED_PID" 5 "${BENCH_BOUNDED_REAPED:-}" ||
			echo "ios-sim: could not tell whether pid $BENCH_BOUNDED_PID is still the command this script started; it may still run" >&2
		BENCH_BOUNDED_PID=
	fi
	[ -z "$udid" ] || echo "ios-sim: a second signal in cleanup: the device $udid is left; delete it with: xcrun simctl delete $udid" >&2
	rm -rf "${tmp:?}"
	exit 1
}
cleanup()
{
	# a second signal must not cut a group stop short (as pins.sh and ios-device.sh do)
	trap '' INT TERM HUP
	# a bounded call a signal cut short: its child's whole group, before cleanup's own bounded calls
	if [ -n "${BENCH_BOUNDED_PID:-}" ]; then
		bench_stop_group "$BENCH_BOUNDED_PID" 5 "${BENCH_BOUNDED_REAPED:-}" ||
			echo "ios-sim: could not tell whether pid $BENCH_BOUNDED_PID is still the command this script started; it may still run" >&2
		BENCH_BOUNDED_PID=
	fi
	if [ -n "$lpid" ]; then
		stop_spawned "$lpid"
		lpid=
	fi
	# those stops are done: INT, TERM and HUP caught again (late_signal),
	# not ignored, since a command started while they are ignored inherits
	# that, and the bounded calls below could then never stop it with TERM
	# (only with SIGKILL); a caught one is the default in the command
	late=1
	trap late_signal INT TERM HUP
	if [ -n "$udid" ]; then
		# a run that stopped early still says what its launcher did (its exit status is already a failure)
		[ -z "$launcher_booted" ] || launcher_report || true
		bounded 60 "${tmp:?}/shutdown.out" xcrun simctl shutdown "$udid" || true
		bounded 60 "${tmp:?}/delete.out" xcrun simctl delete "$udid" || echo "ios-sim: could not delete the device $udid" >&2
		udid=
	fi
	rm -rf "${tmp:?}"
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'on_signal 1' INT TERM HUP

# list_devices <file>: "simctl list devices -j" into <file>.json (bounded,
# its status checked), then the default device set's devices, one
# "<udid> <name>" per line, sorted, into <file>; a list that cannot be
# read or names no device is an error
list_devices()
{
	local f=$1 rc=0
	bounded "$list_s" "$f.json" -e "$f.err" xcrun simctl list devices -j || rc=$?
	if [ "$rc" -ne 0 ]; then
		echo "ios-sim: simctl list devices failed ($rc): $(head -n 2 "$f.err" 2>/dev/null | tr '\n' ' ')" >&2
		return 1
	fi
	if ! python3 -I - "$f.json" > "$f" 2> "$f.err" <<'EOF'
import json, sys
try:
    lists = json.load(open(sys.argv[1]))["devices"]
    lines = sorted(d["udid"] + " " + d["name"] for devs in lists.values() for d in devs)
except (ValueError, KeyError, TypeError, AttributeError) as e:
    sys.exit("unreadable JSON: %s" % e)
if not lines:
    sys.exit("it names no device")
print("\n".join(lines))
EOF
	then
		echo "ios-sim: simctl list devices: no device list ($(tail -n 1 "$f.err" 2>/dev/null))" >&2
		return 1
	fi
}
udids() { cut -d ' ' -f 1 "$1" | sort -u; }

# lost_device <name>: a create that failed (or timed out) may still have
# made the device: delete every listed device of that name by its UDID,
# except one that was already listed before the run (not ours)
lost_device()
{
	local u
	if ! list_devices "${tmp:?}/devices.lost"; then
		echo "ios-sim: cannot list the devices to find $1; delete it by hand if it exists" >&2
		return 1
	fi
	awk -v n="$1" '{ u = $1; sub(/^[^ ]+ /, ""); if ($0 == n) print u }' "${tmp:?}/devices.lost" > "${tmp:?}/lost"
	while read -r u; do
		printf '%s\n' "$u" | grep -E -x "$uuid_re" >/dev/null || continue
		if udids "$out/devices.before" | grep -F -x -e "$u" >/dev/null; then
			echo "ios-sim: not deleting $u ($1): it was listed before the run" >&2
			continue
		fi
		echo "ios-sim: deleting $u ($1), made by the create that failed" >&2
		bounded 60 "${tmp:?}/lost-shutdown.out" xcrun simctl shutdown "$u" || true
		bounded 60 "${tmp:?}/lost-delete.out" xcrun simctl delete "$u" || echo "ios-sim: could not delete the device $u ($1)" >&2
	done < "${tmp:?}/lost"
}

# ---- the data and the build --------------------------------------------

build=$out/build
makeargs=(-C "$repo" -j"${IOS_SIM_JOBS:-3}" QUIET=1 ios IOS_SDK="${IOS_SIM_SDK:-iphonesimulator}" IOS_ROOT="$build")
# the bundle's data: the synthetic paks (smoke, run without --data); with
# --data or --no-data the bundle holds none
if [ -z "$data" ] && [ "$nodata" = 0 ]; then
	python3 -I "$repo/scripts/ios/smokepak.py" --out "${tmp:?}/data" > "${tmp:?}/smokepak.out" 2>&1 \
		|| { cat "${tmp:?}/smokepak.out" >&2; die "smokepak.py failed"; }
	# the smoke's commands (TASK147): about 30 frames to the console, the frame written, then a loop
	# (FIX207) that every 20 frames runs smoke_next.cfg: the bundle's, which does nothing, until app_next
	# writes one in Documents/baseq2, which the engine finds first. So the app holds its frame until the
	# simulator's screenshot of it is taken, however long that takes. A turn's alias asks once: the loop
	# runs the same file again. smoke runs it (+exec smoke.cfg); in a run, which writes no next command, an
	# --launch of it holds the frame for 900 frames of 16 ms (about 15 s) and quits
	{
		echo 'alias smoke_landscape "ios_orientation landscapeleft;alias smoke_landscape wait"'
		echo 'alias smoke_portrait "ios_orientation portrait;alias smoke_portrait wait"'
		echo "alias smoke_loop \"$(printf 'wait;%.0s' $(seq 20))exec smoke_next.cfg;smoke_loop\""
		for _ in $(seq 30); do echo wait; done
		echo "screenshot tga"
		if [ "$mode" = smoke ]; then
			echo smoke_loop
		else
			for _ in $(seq 900); do echo wait; done
			echo quit
		fi
	} > "${tmp:?}/data/baseq2/smoke.cfg" || die "cannot write smoke.cfg"
	echo wait > "${tmp:?}/data/baseq2/smoke_next.cfg" || die "cannot write smoke_next.cfg"
	makeargs+=(IOS_BUNDLE_DATA="$tmp/data")
fi
echo "ios-sim: make ios (into $build)"
if ! (unset MAKEFLAGS GNUMAKEFLAGS MFLAGS; make "${makeargs[@]}") > "$out/build.log" 2>&1; then
	tail -n 20 "$out/build.log" >&2
	die "make ios failed (log: $out/build.log)"
fi
app=$build/Quake2.app
[ -x "$app/quake2" ] || die "make ios wrote no $app/quake2"
bid=$(plutil -extract CFBundleIdentifier raw -o - "$app/Info.plist" 2>/dev/null) || die "no CFBundleIdentifier in $app/Info.plist"

# ---- the device ----------------------------------------------------------

list_devices "$out/devices.before" || die "no device list before the run"
bounded "$list_s" "${tmp:?}/types.json" -e "${tmp:?}/types.err" xcrun simctl list devicetypes -j || die "simctl list devicetypes failed"
bounded "$list_s" "${tmp:?}/runtimes.json" -e "${tmp:?}/runtimes.err" xcrun simctl list runtimes -j || die "simctl list runtimes failed"
# the runtime: the newest that lists the device type, on a version tie the one that lists the
# most types (a runtime with no list counts as general); IOS_SIM_RUNTIME narrows the set, then
# the same rule picks within it
# TASK23: IOS_SIM_SDK=appletvsimulator runs the tvOS build on a tvOS runtime and an Apple TV device type
case ${IOS_SIM_SDK:-iphonesimulator} in
appletvsimulator) sim_platform=tvOS; sim_osname=tvOS; sim_type_default="Apple TV 4K (4th generation)" ;;
# TASK175: IOS_SIM_SDK=xrsimulator, a visionOS runtime (simctl's platform "xrOS") and the Apple Vision Pro type
xrsimulator) sim_platform=xrOS; sim_osname=visionOS; sim_type_default="Apple Vision Pro" ;;
*) sim_platform=iOS; sim_osname=iOS; sim_type_default="iPhone 17" ;;
esac
pick=$(python3 -I - "${tmp:?}/types.json" "${tmp:?}/runtimes.json" "${IOS_SIM_TYPE:-$sim_type_default}" "${IOS_SIM_RUNTIME:-}" "$sim_platform" "$sim_osname" <<'EOF'
import json, sys
types = json.load(open(sys.argv[1]))["devicetypes"]
runtimes = json.load(open(sys.argv[2]))["runtimes"]
want_type, want_rt, want_platform, osname = sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6]
t = [d for d in types if want_type in (d["name"], d["identifier"])]
if not t:
    sys.exit("no device type " + want_type)
ios = [r for r in runtimes if r.get("isAvailable") and r.get("platform", "") == want_platform]
if want_rt:
    ios = [r for r in ios if want_rt in (r.get("identifier"), r.get("version"), r.get("name"))]
if not ios:
    sys.exit("no available " + osname + " runtime" + (" " + want_rt if want_rt else ""))
tid = t[0]["identifier"]
def label(r):
    return str(r.get("name")) + " (" + str(r.get("identifier")) + ")"
def lists(r):
    # a runtime with no list of device types stays a candidate
    ok = [s["identifier"] for s in r.get("supportedDeviceTypes", [])]
    return not ok or tid in ok
def ver(r):
    try:
        return [int(x) for x in r["version"].split(".")]
    except (KeyError, ValueError, AttributeError):
        sys.exit("the " + osname + " runtime " + label(r) + " has no numeric version")
# the same rule for the default and for a version or name given: only a runtime that lists the
# device type is a candidate (the others are skipped, whatever their version says); newest first;
# on a version tie the runtime that lists the most device types (the general one)
cand = [r for r in ios if lists(r)]
if not cand:
    if want_rt:
        sys.exit(t[0]["name"] + " is not supported by " + ", ".join(r["name"] for r in ios))
    sys.exit(t[0]["name"] + " is not supported by any available " + osname + " runtime; tried " + ", ".join(label(r) for r in ios))
rt = max(cand, key=lambda r: (ver(r), len(r["supportedDeviceTypes"]) if r.get("supportedDeviceTypes") else 1 << 30))
print(t[0]["identifier"], rt["identifier"], rt["name"])
EOF
) || die "no device for the run"
read -r type_id rt_id rt_name <<< "$pick"
# TASK180: did the launcher of this run's device crash or restart while the run was in progress?
# The launcher is SpringBoard on iOS, PineBoard on tvOS and SurfBoard on visionOS (the label launchd of the
# device knows it by, found from "simctl spawn <udid> launchctl list" on a throwaway device of each
# platform, docs/runbook/TASK180.md). The device's own launchd keeps, per job, its pid and the last
# exit status: a baseline taken once the device has booted and the same read before the device is
# deleted differ if the launcher exited in between (a new pid, or a last exit status that is not
# the baseline's: -11 is a SIGSEGV), whatever the engine's log says. One "simctl spawn" on this
# run's UDID, bounded; nothing on the host is read. Any read that fails is "unknown", never a pass.
case ${IOS_SIM_SDK:-iphonesimulator} in
appletvsimulator) launcher_label=com.apple.PineBoard ;;
xrsimulator) launcher_label=com.apple.SurfBoard ;;
*) launcher_label=com.apple.SpringBoard ;;
esac
launcher_booted=
launcher_base=
launcher_base_why=
launcher_done=
launcher_early=
launcher_bad=0
# launcher_state: "<pid> <last exit status>" of the launcher into launcher_cur, or launcher_why
launcher_state()
{
	launcher_cur=
	launcher_why=
	bounded 30 "${tmp:?}/launchctl.out" xcrun simctl spawn "$udid" launchctl list || { launcher_why="launchctl list failed in the device"; return 1; }
	launcher_cur=$(awk -v l="$launcher_label" '$3 == l { print $1, $2; exit }' "${tmp:?}/launchctl.out")
	[ -n "$launcher_cur" ] || { launcher_why="the device's launchd lists no $launcher_label"; return 1; }
	printf '%s\n' "$launcher_cur" | grep -E -x '([0-9]+|-) -?[0-9]+' >/dev/null || { launcher_why="the device's launchd line for $launcher_label cannot be read"; launcher_cur=; return 1; }
	return 0
}
# launcher_baseline: once the device has booted
launcher_baseline()
{
	launcher_booted=1
	if launcher_state; then
		launcher_base=$launcher_cur
		case $launcher_base in
		# a device created by this run boots with its launcher's last exit status 0 (observed on iOS, tvOS
		# and visionOS, docs/runbook/TASK180.md): any other status is an exit before the baseline
		*\ 0) ;;
		*) launcher_early=1 ;;
		esac
		case $launcher_base in
		-\ 0) launcher_base=; launcher_base_why="$launcher_label was not running at the start" ;;
		esac
	else
		launcher_base_why=$launcher_why
	fi
}
# launcher_report: the one line, before the device is deleted (once); launcher_bad=1 when it
# decides against the run: a crash, or unknown, unless IOS_SIM_LAUNCHER_CRASH_OK=1
launcher_report()
{
	local bp bs cp cs line
	[ -z "$launcher_done" ] || return 0
	if [ -n "$launcher_early" ]; then
		read -r bp bs <<< "$launcher_base"
		line="launcher: 1 crash(es) before the run: $launcher_label, pid $bp, last exit status $bs, seen at $(date -u +%H:%M:%SZ)"
		launcher_bad=1
	elif [ -z "$launcher_base" ]; then
		line="launcher: unknown (${launcher_base_why:-no baseline})"
		launcher_bad=1
	elif ! launcher_state; then
		line="launcher: unknown ($launcher_why)"
		launcher_bad=1
	else
		read -r bp bs <<< "$launcher_base"
		read -r cp cs <<< "$launcher_cur"
		if [ "$cp" = "$bp" ] && [ "$cs" = "$bs" ]; then
			line="launcher: no crash"
		else
			line="launcher: 1 crash(es): $launcher_label, pid $bp -> $cp, last exit status $cs, seen at $(date -u +%H:%M:%SZ)"
			launcher_bad=1
		fi
	fi
	echo "ios-sim: $line"
	launcher_done=1
	if [ "${IOS_SIM_LAUNCHER_CRASH_OK-}" = 1 ] && [ "$launcher_bad" = 1 ]; then
		echo "ios-sim: IOS_SIM_LAUNCHER_CRASH_OK=1: the launcher line does not fail the run"
		launcher_bad=0
	fi
	return 0
}
name="yq2-ios-sim-$$"
if ! bounded "$create_s" "${tmp:?}/create.out" xcrun simctl create "$name" "$type_id" "$rt_id"; then
	cat "${tmp:?}/create.out" >&2
	lost_device "$name"
	die "simctl create failed"
fi
udid=$(tail -n 1 "${tmp:?}/create.out")
printf '%s\n' "$udid" | grep -E -x "$uuid_re" >/dev/null || { udid=; lost_device "$name"; die "simctl create gave no UDID"; }
run_udid=$udid
echo "ios-sim: device $udid ($type_id, $rt_name)"
udids "$out/devices.before" > "${tmp:?}/udids.before"
if grep -F -x -e "$run_udid" "${tmp:?}/udids.before" >/dev/null; then
	udid=
	die "the device $run_udid that simctl create gave was already listed before simctl create: not this run's, left alone"
fi
list_devices "$out/devices.created" || die "no device list after simctl create"
udids "$out/devices.created" > "${tmp:?}/udids.created"
grep -F -x -e "$run_udid" "${tmp:?}/udids.created" >/dev/null || die "this run's device $run_udid is not in the device list taken after simctl create"
launcher_booted=1
launcher_base_why="the device did not boot"
bounded "$boot_s" "$out/boot.log" xcrun simctl bootstatus "$udid" -b || die "the device did not boot (log: $out/boot.log)"
launcher_baseline
bounded 60 "${tmp:?}/shot.out" xcrun simctl io "$udid" screenshot ${IOS_SIM_DISPLAY:+"--display=$IOS_SIM_DISPLAY"} "$out/screen.png" || die "simctl io screenshot failed"
bounded 180 "${tmp:?}/install.out" xcrun simctl install "$udid" "$app" || { cat "${tmp:?}/install.out" >&2; die "simctl install failed"; }

# ---- the run ---------------------------------------------------------------

# Com_Quit's line in the engine's log: the app ended through its own quit path
shutdown_line='----------- shutting down ----------'
# a start with no game data ends through VID_CheckGameData: it prints the alert's text, shows the alert and
# quits (Sys_Quit, never Com_Quit), so that whole line is its quit path in the log. The text is
# Sys_MissingDataMessage's on every SDK (tvOS opens with a comma), with the rename sentence when a pak is
# named in the wrong case; only the whole line counts, not its opening sentence alone (an +echo) (FIX88)
missing_data_re='^Quake II needs its game data[.,] .*then start the game again\.( The file .* must be renamed with lower case letters, for example pak0\.pak\.)?$'
# Sys_Quit's last line, printf to stdout just before exit(0): after the alert the app's own output
# (--console-pty, console.<n>.log) must reach it, or it crashed in the shutdown (FIX88)
sys_quit_line='------------------------------------'
# sys_quit_last <console log>: the app's output, read with any \r of a terminal's line end removed, holds
# the alert's whole text as a line of its own (Com_Printf echoes it to stdout), and its last line is
# Sys_Quit's, leaving out empty lines and the launch client's own pid line ("<bundle id>: <pid>", which
# it may print only when the app ends). Com_Printf prints the same 36 dashes at startup (VID_Init, the
# sound and input init) and in the shutdown, so a dash line anywhere is not Sys_Quit's; Sys_Quit prints
# its line just before exit(0), and the engine registers no atexit handler, so nothing of the engine's
# comes after it. The last line is not the alert's, so the alert's line comes before it (FIX88)
sys_quit_last()
{
	local f=${tmp:?}/console.lines
	tr -d '\r' < "$1" | BID=$bid awk 'BEGIN { b = ENVIRON["BID"] ": " }
		$0 == "" { next }
		index($0, b) == 1 && substr($0, length(b) + 1) ~ /^[0-9]+$/ { next }
		{ print }' > "$f" || return 1
	grep -E -e "$missing_data_re" "$f" >/dev/null || return 1
	[ "$(tail -n 1 "$f")" = "$sys_quit_line" ]
}
# data_container: the app's data container into $container (fail closed)
data_container()
{
	bounded 60 "${tmp:?}/container.out" xcrun simctl get_app_container "$udid" "$bid" data || die "simctl get_app_container failed"
	container=$(tail -n 1 "${tmp:?}/container.out")
	[ -d "$container" ] || die "no data container: $container"
}

# launch_app <limit seconds> <what the limit is> <shot seconds or empty>
# <n> <engine argument>...: one start of the app for run, the engine's output
# in $out/console.<n>.log; waits for the app to end (smoke has its own
# bounded frame wait and quit handling, TASK147)
# lit_count <bmp>: "<lit> <total>", the pixels of a simulator screenshot (simctl io screenshot
# --type=bmp, 24 or 32 bits a pixel, uncompressed: BI_RGB or BI_BITFIELDS, any other compression is
# refused) with any colour channel above 0, and all its pixels
lit_count()
{
	python3 -I - "$1" <<'EOF'
import struct, sys
b = open(sys.argv[1], "rb").read()
if b[:2] != b"BM" or len(b) < 54:
    sys.exit("not a BMP")
off = struct.unpack("<I", b[10:14])[0]
w, h = struct.unpack("<ii", b[18:26])
bpp = struct.unpack("<H", b[28:30])[0]
comp = struct.unpack("<I", b[30:34])[0]
if comp not in (0, 3):
    sys.exit("a compressed BMP (compression %d): only BI_RGB (0) and BI_BITFIELDS (3) are counted" % comp)
if bpp not in (24, 32) or w <= 0 or h == 0:
    sys.exit("a BMP of %d bits a pixel, %dx%d" % (bpp, w, h))
if off < 14 + max(40, struct.unpack("<I", b[14:18])[0]):
    sys.exit("a BMP whose pixels start at byte %d, inside its header" % off)
n, h = bpp // 8, abs(h)
stride = (w * n + 3) & ~3
if len(b) < off + stride * h:
    sys.exit("short BMP data")
px = b"".join(b[off + y * stride:off + y * stride + w * n] for y in range(h))
# each channel as one bit a pixel: 1 where it is above 0; a pixel is lit when any of the three is
t = bytes([0] + [1] * 255)
lit = 0
for c in range(3):
    lit |= int.from_bytes(px[c::n].translate(t), "little")
print(bin(lit).count("1"), w * h)
EOF
}

# toggle_screens <n> (TASK200, --toggle N): the iPhone Duo's two screens switched during start n, by
# the only lever simctl has on them: N times "primary" (the outer display) off, then on again. After
# each switch and IOS_SIM_TOGGLE_SECONDS (8) the display that is on is shot (DIR/toggle.<n>.<k>.
# <display>-<on|off>.<shot display>.bmp; a powered-off display is never shot, its screenshot hangs):
# "primary-1" with the outer off, "primary" with both on. Each state prints one line; it fails the run
# (toggle_bad) when under 10% of the shot's pixels are lit (the game drew nothing there), when the
# launcher's launchd line is not the boot's baseline (a crash at that switch; IOS_SIM_LAUNCHER_CRASH_OK=1
# reports it and lets it pass, as launcher_report does), or when the app has ended. The toggles count
# against the start's limit (launch_app's, IOS_SIM_RUN_SECONDS): no switch begins once it has passed
toggle_in_time() { [ "$((SECONDS - t0))" -lt "$limit" ]; } # launch_app's start and limit

toggle_screens()
{
	local n=$1 k=0 step d p shotd f res lit total why lw lok
	while [ "$k" -lt "$toggle" ]; do
		k=$((k + 1))
		for step in "primary off primary-1" "primary on primary"; do
			read -r d p shotd <<< "$step"
			toggle_in_time || { bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true; die "the app did not quit within $limit s ($what): at toggle $k/$toggle; terminated it"; } # TASK200 mutant toggle-limit
			bounded 30 "${tmp:?}/power.out" xcrun simctl io "$udid" screenConfig --display="$d" power "$p" || die "simctl io screenConfig --display=$d power $p failed" # TASK200 mutant toggle-power
			sleep "$toggle_s"
			f=$out/toggle.$n.$k.$d-$p.$shotd.bmp
			bounded 60 "${tmp:?}/shot.out" xcrun simctl io "$udid" screenshot --type=bmp --display="$shotd" "$f" || die "simctl io screenshot --display=$shotd failed (toggle $k)"
			res=$(lit_count "$f") || die "cannot count the lit pixels of $f"
			read -r lit total <<< "$res"
			why=
			[ "$((lit * 100))" -ge "$((total * 10))" ] || why="the game drew nothing on $shotd ($lit of $total pixels lit, under 10%)" # TASK200 mutant toggle-lit
			lw=
			lok=
			if [ -z "$launcher_base" ]; then
				lw="launcher unknown (${launcher_base_why:-no baseline})"
			elif ! launcher_state; then
				lw="launcher unknown ($launcher_why)"
			elif [ "$launcher_cur" != "$launcher_base" ]; then
				lw="a launcher crash: $launcher_label, pid and last exit status $launcher_base -> $launcher_cur"
			fi
			# IOS_SIM_LAUNCHER_CRASH_OK=1 reports the launcher and lets it pass, as launcher_report does
			if [ -n "$lw" ] && [ "${IOS_SIM_LAUNCHER_CRASH_OK-}" = 1 ]; then
				echo "ios-sim: toggle $k/$toggle: $d $p: $lw; IOS_SIM_LAUNCHER_CRASH_OK=1: it does not fail the run"
				lw=
				lok="launcher accepted (IOS_SIM_LAUNCHER_CRASH_OK=1)"
			fi
			why="${why:+$why${lw:+; }}$lw"
			bench_pid_alive "$apid" || why="${why:+$why; }the app has ended" # TASK200 mutant toggle-alive
			if [ -n "$why" ]; then
				toggle_bad=1
				echo "ios-sim: toggle $k/$toggle: $d $p: FAIL: $why"
			else
				echo "ios-sim: toggle $k/$toggle: $d $p: $shotd $lit of $total pixels lit, ${lok:-launcher no crash}"
			fi
		done
	done
}

launch_app()
{
	local limit=$1 what=$2 shotat=$3 n=$4 log t t0 w=0 shotbase=0 bgdone=0
	shift 4
	shot_taken=0
	log=$out/console.$n.log
	spawn_launch "$log" env SIMCTL_CHILD_MTL_DEBUG_LAYER=1 xcrun simctl launch --console-pty "$udid" "$bid" "$@"
	# the launch client lives as long as the app (--console-pty) and
	# its pid line may come only when the app ends: watch the client
	apid=$lpid
	echo "ios-sim: app $bid pid $apid"
	t=0
	t0=$SECONDS
	while bench_pid_alive "$apid"; do
		if [ -n "$bg" ] && [ "$bgdone" = 0 ] && [ "$t" -ge "$bgafter" ]; then
			# the app goes to the background as a person's Home does: another app takes the screen
			bounded 30 "${tmp:?}/bg.out" xcrun simctl launch "$udid" "$bg_app" || die "simctl launch of the other app ($bg_app) failed"
			sleep "$bg"
			t=$((t + bg))
			bounded 30 "${tmp:?}/fg.out" xcrun simctl launch "$udid" "$bid" || die "simctl launch of the app (the return) failed"
			bgdone=1
			shotbase=$t
			# the same process must have lived through the background: a launch of a dead app starts a new one, which is a restart, not a resume
			bench_pid_alive "$apid" || die "the app did not survive the background (the process $apid ended; the return started it again)"
			# the system's own log of the app (a command buffer submitted in the background is reported there)
			[ -n "$shotat" ] || shotat=0
		fi
		# with --background the shot waits for the return
		if [ -n "$shotat" ] && { [ -z "$bg" ] || [ "$bgdone" = 1 ]; } && [ "$t" -ge $((shotat + shotbase)) ]; then
			bounded 60 "${tmp:?}/shot.out" xcrun simctl io "$udid" screenshot ${IOS_SIM_DISPLAY:+"--display=$IOS_SIM_DISPLAY"} "$out/screen.$n.png" || die "simctl io screenshot failed"
			if [ -n "$bg" ]; then
				bounded 90 "$out/oslog.$n.txt" xcrun simctl spawn "$udid" log show --last 5m --predicate 'process == "quake2"' || die "simctl spawn log show failed"
			fi
			shot_taken=1
			[ -z "$toggle" ] || toggle_screens "$n"
			bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true
			break
		fi
		if [ "$t" -ge "$limit" ]; then
			bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true
			die "the app did not quit within $limit s ($what); terminated it"
		fi
		sleep 1
		t=$((t + 1))
	done
	echo "ios-sim: start $n: the app ran $((SECONDS - t0)) s"
	# the app ended on its own before the screenshot was due
	if [ -n "$shotat" ] && [ "$shot_taken" = 0 ]; then
		echo "ios-sim: start $n: the app ended before the screenshot (due $shotat s after the start or the return): none was taken" >&2
	fi
	if ! await_launch 10; then
		echo "ios-sim: the launch client did not exit after the app; stopping it" >&2
		stop_spawned "$lpid"
	fi
	lpid=
}

# the owner's data goes into Documents/baseq2 of the app's data container,
# where a person puts it on a device, and nowhere else
if [ -n "$data" ]; then
	data_container
	docs=$container/Documents/baseq2
	mkdir -p "$docs" || die "cannot make $docs"
	# a pak is copied as a file, a link followed; a folder as it is, the links in it kept
	while IFS= read -r -u 3 f; do
		case $f in
		*.pak) cp "$data/baseq2/$f" "$docs/" || die "cannot copy $f into $docs" ;;
		*) cp -R "$data/baseq2/$f" "$docs/" || die "cannot copy $f/ into $docs" ;;
		esac
	done 3< <(ios_data_list "$data")
fi

if [ "$mode" = run ]; then
	[ "${#launches[@]}" -gt 0 ] || launches=("")
	n=0
	for l in "${launches[@]}"; do
		n=$((n + 1))
		# no write-directory option: the engine finds Documents by itself
		# split at spaces by read, not by an unquoted expansion: a * or ? is not a pattern here
		words=()
		read -r -a words <<< "$l"
		# each start is judged by its own log: the last start's is removed first, so one that dies
		# before its first print (the engine opens the log only then) leaves none (FIX88)
		data_container
		rm -f "$container/Documents/baseq2/qconsole.log"
		[ ! -e "$container/Documents/baseq2/qconsole.log" ] || die "cannot remove the last start's qconsole.log before start $n"
		launch_app "$run_s" "IOS_SIM_RUN_SECONDS" "$shot" "$n" +set vid_renderer metal +set logfile 2 ${words[@]+"${words[@]}"}
		data_container
		docs=$container/Documents/baseq2
		[ -d "$docs" ] || die "no Documents/baseq2 in the data container after start $n"
		( cd "$docs" && find . -type f | sort | while read -r f; do printf '%s %s\n' "$(wc -c < "$f" | tr -d ' ')" "$f"; done ) > "$out/documents.$n.list" || die "cannot list $docs"
		[ -f "$docs/qconsole.log" ] || die "the engine wrote no qconsole.log in Documents/baseq2 after start $n"
		cp "$docs/qconsole.log" "$out/engine.$n.log"
		# a start the script ended itself (the shot, then terminate) has no quit path to show; one that
		# ended on its own did, or it was killed or it crashed (decided from the engine's own log)
		if [ "$shot_taken" = 0 ] && ! grep -F -x -e "$shutdown_line" "$out/engine.$n.log" >/dev/null; then
			if ! grep -E -e "$missing_data_re" "$out/engine.$n.log" >/dev/null; then
				die "start $n: the app ended and engine.$n.log does not show its own quit path (\"$shutdown_line\", or the missing-data alert's whole text, each a line of its own): it was killed or it crashed"
			fi
			# Sys_Quit's line as the last of the engine's output, after the alert's text (sys_quit_last)
			if ! sys_quit_last "$out/console.$n.log"; then
				die "start $n: the app showed the missing-data alert and console.$n.log does not show Sys_Quit's last line (\"$sys_quit_line\") as the last of the engine's output after the alert's text: it crashed in the shutdown"
			fi
		fi
		if [ -d "$docs/scrnshot" ]; then
			mkdir -p "$out/frames.$n" && cp "$docs/scrnshot/"* "$out/frames.$n/" 2>/dev/null
		fi
	done
	launcher_report
	bounded 60 "${tmp:?}/shutdown.out" xcrun simctl shutdown "$udid" || true
	bounded 60 "${tmp:?}/delete.out" xcrun simctl delete "$udid" || die "could not delete the device $udid"
	udid=
	list_devices "$out/devices.after" || die "no device list after the run"
	udids "$out/devices.after" > "${tmp:?}/udids.after"
	gone=$(comm -23 "${tmp:?}/udids.before" "${tmp:?}/udids.after" | tr '\n' ' ')
	[ -z "$gone" ] || echo "ios-sim: warning: devices listed before the run are gone after it (not this run's, not a failure): $gone" >&2
	grep -F -x -e "$run_udid" "${tmp:?}/udids.after" >/dev/null && die "this run's device $run_udid is still listed after its delete"
	[ "$launcher_bad" = 0 ] || die "the launcher line above fails the run (IOS_SIM_LAUNCHER_CRASH_OK=1 accepts it)"
	[ "$toggle_bad" = 0 ] || die "a toggle line above fails the run"
	echo "ios-sim: run ok, $n start(s) (artifacts in $out)"
	_ok=1
	exit 0
fi

# The engine finds Documents/baseq2 by itself: no write-directory option.
# r_mode 4 and vid_fullscreen 1 are what the real data's default.cfg sets: the screen is its own size whatever they say (TASK147)
args=(+set vid_renderer metal +set logfile 2 +set metal_stats 1 +set r_mode 4 +set vid_fullscreen 1 +exec smoke.cfg)
spawn_launch "$out/console.log" env SIMCTL_CHILD_MTL_DEBUG_LAYER=1 xcrun simctl launch --console-pty "$udid" "$bid" "${args[@]}"
# TASK147: the app stays at the console until app_next has it quit (the launch
# client prints the app's pid only when it ends, so the app is watched through the launch client).
# Once the engine's log shows the frame written, the simulator's own screenshot of it; then the app
# is waited for. Every wait is to the run's deadline, on the clock a step of the wall clock does
# not move (mono_s, FIX342: bash 3.2's SECONDS is wall time, and a step ahead ended these waits
# early), and every simctl call is bounded by the time left
deadline=$(mono_s) || die "cannot read the clock"
deadline=$((deadline + smoke_s))
# before_deadline: the deadline is not reached (false when the clock cannot be read)
before_deadline() { local n; n=$(mono_s) || return 1; [ "$n" -lt "$deadline" ]; }
left() { local n l=1; n=$(mono_s) && l=$((deadline - n)); [ "$l" -ge 1 ] || l=1; echo "$l"; }
# engine_log_has <line>: the engine's log in the app's data container holds that whole line
engine_log_has()
{
	local c
	bounded "$(left)" "${tmp:?}/container.out" -e "${tmp:?}/container.err" xcrun simctl get_app_container "$udid" "$bid" data || return 1
	c=$(tail -n 1 "${tmp:?}/container.out")
	[ -d "$c" ] && find "$c" -name qconsole.log -type f -exec grep -l -F -x -e "$1" {} + 2>/dev/null | grep . >/dev/null
}
# app_next <command>: the app's next command (smoke.cfg's loop), written whole: a rename
app_next()
{
	local d=$container/Documents/baseq2
	{ printf '%s\n' "$1" > "$d/.smoke_next" && mv -f "$d/.smoke_next" "$d/smoke_next.cfg"; } || die "cannot write $d/smoke_next.cfg"
}
# turn_state <log> <n>: the screen as the engine's log has it last after its n-th orientation request (0:
# before the first) and before the next: "<window w> <h> <insets left> <top> <right> <bottom> <drawable>[ live]",
# digits all, since the reader puts them in $(( )), which would run a command substitution in one
turn_state()
{
	awk -v n="$2" '/^Orientation: asking for mask / { k++ }
		k + 0 != n { next }
		/^ref_metal: safe area: window [0-9]+x[0-9]+ pixels, insets left [0-9]+ top [0-9]+ right [0-9]+ bottom [0-9]+$/ { split($5, w, "x"); s = w[1] " " w[2] " " $9 " " $11 " " $13 " " $15 }
		/^Drawable size: [0-9]+x[0-9]+( \(live\))?$/ { d = $3 ($4 == "(live)" ? " live" : "") }
		END { if (s != "" && d != "") print s, d }' "$1"
}
# app_turn <n> <command> <window w> <h>: the app's n-th turn, until its log has it live and it has settled
app_turn()
{
	app_next "$2"
	while bench_pid_alive "$lpid" && before_deadline; do
		case $(turn_state "$applog" "$1") in
		"$3 $4 "*" live") sleep "${IOS_SIM_SETTLE_SECONDS:-3}"; return 0 ;;
		esac
		sleep 0.2
	done
	return 1
}
framed=
quit_seen=
while before_deadline; do
	if engine_log_has 'Wrote q2_0000.tga'; then
		framed=1
		break
	fi
	bench_pid_alive "$lpid" || break
	sleep 1
done
if [ -n "$framed" ]; then
	sleep "${IOS_SIM_SETTLE_SECONDS:-3}"   # the console is drawn and presented
	bounded 60 "${tmp:?}/appshot.out" xcrun simctl io "$udid" screenshot ${IOS_SIM_DISPLAY:+"--display=$IOS_SIM_DISPLAY"} "$out/app.png" || die "simctl io screenshot of the app failed"
	data_container
	applog=$container/Documents/baseq2/qconsole.log
	if [ "${IOS_SIM_SDK:-iphonesimulator}" = iphonesimulator ]; then
		read -r sw sh _ <<< "$(turn_state "$applog" 0)"
		app_turn 1 smoke_landscape "$sh" "$sw" && app_turn 2 smoke_portrait "$sw" "$sh"
	fi
	# the app quits by itself: its shutdown line, or its end
	app_next quit
	while bench_pid_alive "$lpid" && before_deadline; do
		if grep -F -x -e "$shutdown_line" "$applog" >/dev/null; then
			quit_seen=1
			break
		fi
		sleep 0.2
	done
elif bench_pid_alive "$lpid"; then
	bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true
	die "the engine did not write its frame within $smoke_s s; terminated the app"
fi
# an app that has not quit by itself is terminated (this device only; engine.log then shows no quit
# path, which fails below); the launch client ends with the app
if [ -z "$quit_seen" ] && bench_pid_alive "$lpid"; then
	echo "ios-sim: the app did not quit by itself within $smoke_s s; terminating it" >&2
	bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true
fi
lgone=
if await_launch 10; then lgone=1; fi
apid=$(sed -n "s/^$bid: \([0-9][0-9]*\).*/\1/p" "$out/console.log" | head -n 1)
[ -n "$apid" ] || echo "ios-sim: no pid line from the launch client (log: $out/console.log)" >&2
echo "ios-sim: app $bid pid ${apid:-?}"
if [ -z "$lgone" ]; then
	bounded 30 "${tmp:?}/term.out" xcrun simctl terminate "$udid" "$bid" || true
	echo "ios-sim: the launch client did not exit after the app; stopping it" >&2
	stop_spawned "$lpid"
fi
lpid=

bounded 60 "${tmp:?}/container.out" xcrun simctl get_app_container "$udid" "$bid" data || die "simctl get_app_container failed"
container=$(tail -n 1 "${tmp:?}/container.out")
[ -d "$container" ] || die "no data container: $container"
log=$(find "$container" -name qconsole.log -type f | head -n 1)
[ -n "$log" ] || die "the engine wrote no qconsole.log in its data container"
cp "$log" "$out/engine.log"
tga=$(find "$container" -name 'q2_0000.tga' -type f | head -n 1)
[ -n "$tga" ] && cp "$tga" "$out/q2_0000.tga"

cleanup_device()
{
	launcher_report
	bounded 60 "${tmp:?}/shutdown.out" xcrun simctl shutdown "$udid" || true
	bounded 60 "${tmp:?}/delete.out" xcrun simctl delete "$udid" || die "could not delete the device $udid"
	udid=
}
cleanup_device
list_devices "$out/devices.after" || die "no device list after the run"
udids "$out/devices.after" > "${tmp:?}/udids.after"

# ---- the smoke's decisions, from the artifacts --------------------------

fail=0
bad() { echo "ios-sim: smoke: $*"; fail=1; }
has() { grep -F -e "$1" "$out/engine.log" >/dev/null; }

gone=$(comm -23 "${tmp:?}/udids.before" "${tmp:?}/udids.after" | tr '\n' ' ')
[ -z "$gone" ] || echo "ios-sim: warning: devices listed before the run are gone after it (not this run's, not a failure): $gone" >&2
grep -F -x -e "$run_udid" "${tmp:?}/udids.after" >/dev/null && bad "this run's device $run_udid is still listed after its delete"
[ "$launcher_bad" = 0 ] || bad "the launcher line above fails the run (IOS_SIM_LAUNCHER_CRASH_OK=1 accepts it)"

has "Using the linked-in renderer: ref_metal (linked in)" || bad "engine.log does not show the linked-in ref_metal"
dev=$(grep -E '^Metal device: ' "$out/engine.log" | head -n 1)
fam=$(grep -E '^Metal supportsFamily ' "$out/engine.log" | head -n 1)
[ -n "$dev" ] || bad "engine.log has no Metal device line"
[ -n "$fam" ] || bad "engine.log has no Metal supportsFamily line"
case $fam in
*": none")
	has "is not checked in the simulator" \
		|| bad "the Metal device supports no Apple GPU family from apple5 on, and ref_metal refused it (its floor): the run stops at renderer init" ;;
esac
grep -E '^Wrote q2_0000\.tga$' "$out/engine.log" >/dev/null || bad "engine.log does not show Wrote q2_0000.tga"
# the screen as the app opened it: before the first turn (FIX207)
sed '/^Orientation: asking for mask /,$d' "$out/engine.log" > "${tmp:?}/opened.log"
size=$(sed -n -e 's/ (live)$//' -e 's/^Drawable size: \([0-9]*x[0-9]*\)$/\1/p' "${tmp:?}/opened.log" | tail -n 1)
[ -n "$size" ] || bad "engine.log has no Drawable size line"
screen=$(python3 -I - "$out/screen.png" <<'EOF'
import struct, sys
b = open(sys.argv[1], "rb").read(32)
if b[:8] != b"\x89PNG\r\n\x1a\n" or b[12:16] != b"IHDR":
    sys.exit("not a PNG")
w, h = struct.unpack(">II", b[16:24])
print("%dx%d" % (w, h))
EOF
) || bad "the simulator's screenshot is not a PNG"
# the frame: the window on an iPhone or iPad (TASK352), viddef (the Drawable size) on the other platforms
want_frame=$size
safe=$(sed -n 's/^ref_metal: safe area: window \([0-9]*\)x\([0-9]*\) pixels, insets left \([0-9]*\) top \([0-9]*\) right \([0-9]*\) bottom \([0-9]*\)$/\1 \2 \3 \4 \5 \6/p' "${tmp:?}/opened.log" | tail -n 1)
if [ -z "$safe" ]; then
	bad "engine.log has no safe area line"
else
	read -r sw sh sl st sr sb <<< "$safe"
	[ "${IOS_SIM_SDK:-iphonesimulator}" != iphonesimulator ] || want_frame=${sw}x${sh}
	[ "${sw}x${sh}" = "${screen:-}" ] || bad "the window ${sw}x${sh} is not the screen's ${screen:-?} pixels"
	[ -n "$size" ] && [ "$size" != "$((sw - sl - sr))x$((sh - st - sb))" ] \
		&& bad "Drawable size $size is not the window less the insets, $((sw - sl - sr))x$((sh - st - sb))"
	# FIX207: an iPhone's or iPad's two live turns
	if [ "${IOS_SIM_SDK:-iphonesimulator}" = iphonesimulator ]; then
		for n in 1 2; do
			want=${sh}x${sw}
			[ "$n" = 1 ] || want=${sw}x${sh}
			state=$(turn_state "$out/engine.log" "$n")
			read -r tw th tl tt tr tb drawn <<< "$state"
			echo "ios-sim: turn $n: window ${tw:-?}x${th:-?}, insets left ${tl:-?} top ${tt:-?} right ${tr:-?} bottom ${tb:-?} pixels, drawable ${drawn:-?}"
			[ "${tw:-?}x${th:-?}" = "$want" ] || bad "turn $n: the window is ${tw:-?}x${th:-?}, not $want"
			want="$((tw - tl - tr))x$((th - tt - tb)) live"
			[ "$drawn" = "$want" ] || bad "turn $n: Drawable size ${drawn:-?} is not $want, the window less the insets"
		done
		# within 2 pixels: an iPad's insets are 10 points at the start (UIKit gives 9.5) and 9 after a turn, at
		# 2 pixels a point (docs/runbook/FIX207.md). An iPhone's point is 3 pixels, so there a point off fails
		awk -v a="$safe" -v b="$state" 'BEGIN { split(a, x); split(b, y); for (i = 3; i <= 6; i++) if ((x[i] - y[i]) ^ 2 > 4) exit 1 }' \
			|| bad "turn 2 did not bring back the start's insets"
		if sed -n '/^Orientation: asking for mask /,$p' "$out/engine.log" | grep -F -x -e '----- refresher initialization -----' >/dev/null; then
			bad "a turn restarted the video"
		fi
	fi
	# the screenshot of the app: black outside the safe rectangle, the console inside it
	if [ -f "$out/app.png" ]; then
		shot=$(python3 -I - "$out/app.png" "$sw" "$sh" "$sl" "$st" "$sr" "$sb" "$out/q2_0000.tga" 8 <<'EOF'
import struct, sys, zlib
b = open(sys.argv[1], "rb").read()
if b[:8] != b"\x89PNG\r\n\x1a\n":
    sys.exit("not a PNG")
w = h = ct = None
idat = b""
i = 8
while i + 8 <= len(b):
    n, t = struct.unpack(">I4s", b[i:i + 8])
    d = b[i + 8:i + 8 + n]
    if t == b"IHDR":
        w, h, depth, ct, _, _, il = struct.unpack(">IIBBBBB", d)
        if depth != 8 or ct not in (2, 6) or il:
            sys.exit("not an 8-bit non-interlaced RGB or RGBA PNG")
    elif t == b"IDAT":
        idat += d
    i += 12 + n
if w is None:
    sys.exit("no IHDR")
sw, sh, l, t, r, bt = [int(x) for x in sys.argv[2:8]]
if (w, h) != (sw, sh):
    sys.exit("the screenshot is %dx%d, not the window's %dx%d" % (w, h, sw, sh))
bpp = 3 if ct == 2 else 4
raw = zlib.decompress(idat)
stride = w * bpp
if len(raw) != h * (stride + 1):
    sys.exit("short PNG data")
prev = bytearray(stride)
rows = []
for y in range(h):
    f = raw[y * (stride + 1)]
    row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
    for x in range(stride):
        a = row[x - bpp] if x >= bpp else 0
        u = prev[x]
        c = prev[x - bpp] if x >= bpp else 0
        if f == 1:
            row[x] = (row[x] + a) & 255
        elif f == 2:
            row[x] = (row[x] + u) & 255
        elif f == 3:
            row[x] = (row[x] + (a + u) // 2) & 255
        elif f == 4:
            p = a + u - c
            pa, pb, pc = abs(p - a), abs(p - u), abs(p - c)
            pr = a if pa <= pb and pa <= pc else (u if pb <= pc else c)
            row[x] = (row[x] + pr) & 255
        elif f != 0:
            sys.exit("bad PNG filter")
    prev = row
    rows.append(row)
out_lit = in_lit = in_n = 0
for y in range(sh):
    for x in range(sw):
        o = x * bpp
        lit = rows[y][o] or rows[y][o + 1] or rows[y][o + 2]
        if l <= x < sw - r and t <= y < sh - bt:
            in_n += 1
            in_lit += 1 if lit else 0
        elif lit:
            out_lit += 1
# TASK147: the engine's frame against its part of the screen, pixel for pixel, each
# channel within tol (a colour conversion): the whole window for a frame of its size (TASK352), else
# the safe rectangle; -1 when the frame is of neither size
tol = int(sys.argv[9])
ndiff, ncmp, maxd = -1, 0, -1
try:
    g = open(sys.argv[8], "rb").read()
except OSError:
    g = b""
if len(g) >= 18 and g[1] == 0 and g[2] == 2 and g[16] in (24, 32):
    fw, fh = struct.unpack("<HH", g[12:16])
    n = g[16] // 8
    top = g[17] & 0x20
    base = 18 + g[0]
    if (fw, fh) == (sw, sh):
        l = t = r = bt = 0
    if (fw, fh) == (sw - l - r, sh - t - bt) and len(g) >= base + fw * fh * n:
        ndiff = maxd = 0
        for y in range(fh):
            q = base + (y if top else fh - 1 - y) * fw * n
            for x in range(fw):
                o = (l + x) * bpp
                row = rows[t + y]
                d = max(abs(row[o] - g[q + 2]), abs(row[o + 1] - g[q + 1]), abs(row[o + 2] - g[q]))
                q += n
                ncmp += 1
                if d > maxd:
                    maxd = d
                if d > tol:
                    ndiff += 1
print(out_lit, in_lit, in_n, ndiff, ncmp, maxd)
EOF
) || bad "app.png cannot be read: $shot"
		read -r out_lit in_lit in_n ndiff ncmp maxd <<< "${shot:-0 0 0 -1 0 -1}"
		[ "${out_lit:-1}" -eq 0 ] || bad "app.png has $out_lit lit pixels outside the safe rectangle"
		[ "${in_lit:-0}" -gt 0 ] || bad "app.png has nothing inside the safe rectangle (the console is not drawn there)"
		case ${ndiff:--1} in
		0) ;;
		-1) bad "app.png cannot be compared with the frame q2_0000.tga (neither the window's size nor the safe rectangle's)" ;;
		*) bad "app.png is not the frame q2_0000.tga pixel for pixel: $ndiff of $ncmp pixels differ by more than 8 (the largest by $maxd): a stretched, cropped or shifted present" ;;
		esac
	else
		bad "no app.png: the app's screenshot was not taken"
	fi
fi
if [ -f "$out/q2_0000.tga" ]; then
	frame=$(python3 -I - "$out/q2_0000.tga" <<'EOF'
import struct, sys
b = open(sys.argv[1], "rb").read()
idlen, cmap, kind = b[0], b[1], b[2]
w, h, bpp = struct.unpack("<HHB", b[12:17])
if cmap or kind != 2 or bpp not in (24, 32):
    sys.exit("not an uncompressed true-colour TGA")
n = bpp // 8
px = b[18 + idlen:18 + idlen + w * h * n]
if len(px) != w * h * n:
    sys.exit("short TGA")
colours = len(set(px[i:i + 3] for i in range(0, len(px), n * 7)))
print("%dx%d %d" % (w, h, colours))
EOF
) || bad "q2_0000.tga cannot be read"
	fsize=${frame%% *}
	ncol=${frame##* }
	[ -n "$want_frame" ] && [ "${fsize:-}" != "$want_frame" ] && bad "the frame is ${fsize:-?}, not $want_frame"
	[ "${ncol:-0}" -ge 2 ] || bad "the frame is one colour"
else
	bad "the engine wrote no q2_0000.tga in its data container"
fi
grep -F 'Metal API Validation Enabled' "$out/console.log" >/dev/null || bad "the app's output does not show Metal's validation layer on"
if grep -E -i 'failed assertion|MTLDebug|validation error' "$out/console.log" "$out/engine.log" > "${tmp:?}/val" 2>/dev/null; then
	bad "a Metal validation message: $(head -n 2 "${tmp:?}/val" | tr '\n' ' ')"
fi
# TASK147: the app ended through its own quit path (smoke.cfg's quit): Com_Quit's line, then the
# renderer's close (its metal_stats line); a signal or a crash leaves neither
awk -v s="$shutdown_line" '$0 == s { q = 1; next } q && /^ref_metal: metal_stats: / { m = 1 } END { exit !(q && m) }' "$out/engine.log" \
	|| bad "engine.log does not show the app's own quit path (\"$shutdown_line\", then the renderer's metal_stats line): it was killed or it crashed"
# TASK147: every vid_restart loads the renderer again (VID_CheckChanges); one is allowed (the header says why)
loads=$(grep -c -F -x -e '----- refresher initialization -----' "$out/engine.log") || loads=0
[ "$loads" -le 2 ] || bad "engine.log shows $((loads - 1)) vid_restarts, more than one: a restart loop"
stats=$(grep -E 'ref_metal: metal_stats: ' "$out/engine.log" | tail -n 1)
case $stats in
*" 0 failed command buffers"*) ;;
"") bad "engine.log has no metal_stats line" ;;
*) bad "failed command buffers: $stats" ;;
esac

printf '%s\n' "ios-sim: ${dev:-no Metal device}" "ios-sim: ${fam:-no family line}" "ios-sim: drawable ${size:-?}, screen ${screen:-?}, frame ${frame:-?}, safe area ${safe:-?}, app.png outside ${out_lit:-?} inside ${in_lit:-?}/${in_n:-?}, against the frame ${ndiff:-?} of ${ncmp:-?} differ (largest ${maxd:-?}), vid_restarts $((${loads:-1} - 1))" \
	"ios-sim: devices before $(grep -c . "${tmp:?}/udids.before"), after create $(grep -c . "${tmp:?}/udids.created"), after $(grep -c . "${tmp:?}/udids.after")"
[ "$fail" -eq 0 ] || exit 1
echo "ios-sim: smoke ok (artifacts in $out)" && _ok=1
