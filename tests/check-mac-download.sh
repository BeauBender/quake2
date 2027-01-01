#!/bin/bash
# scripts/check-mac-download.sh (TASK396, docs/runbook/TASK396.md): what it
# says of a download is true, it cleans up, and its report names nobody.
#
# It runs the real script, with the real hdiutil and codesign, on an image
# with a stand-in app: a small script in a bundle, which answers as the game
# does, started by a program of one line. The lines of the game that the script
# reads are the format strings of the engine's source, so another wording there
# is red here. The preset that it names is the one that it was asked for. The game folder's pak0.pak says what is wrong with it. Each case needs
# one line of the report:
#   - a good app: every automatic step is PASS, and a game folder without a
#     demo gives SKIPPED;
#   - the folder of the free demo, which has demo1 and q2demo1.dm2 in place of
#     base1 and demo1.dm2: every automatic step is PASS too. A folder with
#     neither map: the report says so. Without --automatic, and with the
#     recording as a loose file: the person plays demo1 too, in both parts;
#   - FAIL for a wrong checksum, a broken signature, a file that is no image, a
#     game that does not start, one that hangs, a black picture, a view that
#     stands still, a save that loads elsewhere, lost settings, an error in the
#     second start, two plays of a demo in place of three, another
#     preset than the one asked for, an error or a crash in a demo that ends with status 0, and a game that
#     writes into the player's own settings, or into a save folder that lies in
#     the game folder. The steps after it still run;
#   - that own folder is a link: a write behind it is seen. It holds a folder
#     that cannot be read: the step is SKIPPED, and no PASS;
#   - Ctrl-C, to the whole process group as a Terminal sends it: as the game
#     runs; between the game's start and the line that keeps its process id; as
#     hdiutil attach runs, whose image comes only later; and a second one as the
#     clean-up begins, and one more in it. A copy of the script, or a stand-in,
#     waits at that moment until the signal was sent. The status is 130 and the
#     report is there;
#   - at a terminal: a line typed long before a question is not its answer, and
#     Ctrl-C at "Press a key" leaves the terminal as it was;
#   - the output goes to a program that ends after the line of the checksum: the
#     script stops, with its report, and cleans up. A copy of the script waits
#     after that line until the program has ended;
#   - planted names (user, computer, serial number, home, folders), and the
#     real ones of this machine, in the game's text and in folder names, are
#     not in the report, whose log lines are there. The name of the game stays,
#     also with an account that is a part of it (beau), and goes with a Mac or a
#     folder whose name holds it;
#   - an image with the mark of a download runs the same app out of
#     Applications, where the player has allowed it, and the report says so;
#   - a path with a line end in it is refused;
#   - without --automatic: the answers, and no full screen without a key.
# After each: no image is open, no file is left in the temporary folder, the
# stand-in does not run, and the player's home is as it was.
# The script is also read: it removes its own temporary folder and nothing else.
# Mutants: a script that cleans no text, one that does not end the game, one
# that leaves the image open, one for each moment of Ctrl-C, one each for the
# terminal, the early line and the depth of the game folder, two for the closed
# output,
# and, only read and never run, three that remove another folder are each caught.
# Making an image has a time limit, under the process supervisor
# (scripts/lib/supervise.sh), and a stand-in that hangs shows that it ends. It is
# made by "hdiutil makehybrid", because "hdiutil create" runs macOS's newfs_hfs,
# which stood still in two runs. That way loses extended attributes, where a
# script has its signature, so the app's program is a compiled one.
#
# Not here: the real game, a downloaded image, opening a compressed image, as
# the real download is one (those made here are not), and the way through System
# Settings (docs/runbook/TASK396.md).
#
# Only a Mac can open the image: on another system the check fails.
# Usage: tests/check-mac-download.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
me=check-mac-download
cd "$(dirname "$0")/.." || exit 1
[ "$(uname -s)" = Darwin ] || { echo "$me: the image is opened on a Mac only" >&2; exit 1; }
for tool in cc codesign hdiutil perl plutil python3 xattr; do
	command -v "$tool" > /dev/null 2>&1 || { echo "$me: $tool not found: a missing tool is a failure" >&2; exit 1; }
done
T=$(mktemp -d "${TMPDIR:-/tmp}/check-mac-download.XXXXXX") || exit 1
T=$(cd "$T" && pwd -P) || exit 1
# from here on it reads only what tests/ci-map.txt lists for it
. tests/lib/listed.sh
listed "$me.sh" "$T/listed" && cd "$T/listed" || { rm -rf "${T:?}"; exit 1; }
. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor" >&2; rm -rf "${T:?}"; exit 1; }
cleanup()
{
	local p
	# a script that still runs cleans up itself; it is in a group of its own
	for p in "${T:?}"/*/; do
		[ -s "${p:?}script" ] && [ ! -e "${p:?}status" ] || continue
		kill -INT -- "-$(cat "${p:?}script")" 2> /dev/null
	done
	wait
	# what a case that went wrong left
	for p in "${T:?}"/*/pid; do
		[ ! -s "$p" ] || kill -KILL "$(cat "$p")" 2> /dev/null
	done
	mount | sed -n "s|.* on \(${T:?}/.*\) (.*|\1|p" | while IFS= read -r p; do hdiutil detach -quiet -force "$p"; done
	rm -rf "${T:?}"
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
fails=0 cases=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# ---- the stand-in ---------------------------------------------------------

name='Portmanbeau Quake II'
app="$T/image/$name.app/Contents"
id=org.example.check-mac-download.$$
mkdir -p "$app/MacOS" "$app/Resources" || exit 1
echo one > "$app/Resources/part"
cat > "$app/Info.plist" <<END
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>quake2</string>
<key>CFBundleIdentifier</key><string>$id</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0.0</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>SourceCommit</key><string>0123456789012345678901234567890123456789</string>
</dict></plist>
END
cat > "$T/start.c" <<'END'
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv)
{
	char *end = strrchr(argv[0], '/'), script[4096];
	if (argc < 1 || !end) return 1;
	snprintf(script, sizeof(script), "%.*s/../Resources/game", (int)(end - argv[0]), argv[0]);
	execv(script, argv);
	return 1;
}
END
cc -o "$app/MacOS/quake2" "$T/start.c" || { echo "$me: the stand-in cannot be built" >&2; exit 1; }
# word NAME FILE AFTER: the first string constant of FILE from AFTER on, as NAME for the stand-in
word()
{
	local s
	s=$(AFTER=$3 perl -0777 -ne '
		if (@ARGV) { $is{$1} = $2 while /^#define (DISPLAY\w+|VIDGFX_WORD) (".*")$/mg; next }
		($at = index($_, $ENV{AFTER})) < 0 and exit 1;
		$_ = substr($_, $at);
		s/\b(DISPLAY\w+|VIDGFX_WORD)\b/$is{$1}/g;
		s/"\s+"//g;
		/"((?:[^"\\]|\\.)*)"/ and print $1' src/common/header/common.h src/client/menu/header/vidrules.h "$2") && [ -n "$s" ] ||
		{ echo "$me: $2 has no text after: $3" >&2; exit 1; }
	printf '%s=%q\n' "$1" "$s" >> "$app/Resources/words"
}
word version src/common/frame.c 'versionString = va('
word ready src/common/frame.c 'Com_Printf("==== "'
word nomap src/server/sv_cmd.c 'if (!FS_FileExists(expanded))'
word position src/client/cl_view.c 'V_Viewpos_f(void)'
word rate src/client/cl_network.c '- cl.timedemo_start;'
word is src/common/cvar.c '/* perform a variable print or set */'
word preset src/client/menu/vidrules.c 'const int n = l ? snprintf(out, len,'
word mode_is src/client/refresh/metal/rm_main.c 'SetMode_impl(int *pwidth'
word mode_size src/client/refresh/metal/rm_main.c 'R_Printf(PRINT_ALL, " %'
word dropped src/common/clientserver.c 'Com_Printf("********************'
word fatal src/backends/unix/system.c 'fprintf(stderr, "Error'
word crashed src/backends/unix/signalhandler.c 'printf("\n" DISPLAYNAME'
sed -nE 's/^#define VIDGFX_(PERFORMANCE|BALANCED|QUALITY) ([0-9])$/\1=\2/p' src/client/menu/header/vidrules.h >> "$app/Resources/words"
cat > "$app/Resources/game" <<'END'
#!/bin/bash
. "${0%/*}/words"
# shellcheck disable=SC2059
say() { printf "$@"; }
# the first line of pak0.pak is what is wrong, the second the folder of the case
{ read -r mode; IFS= read -r T; } < "$2/baseq2/pak0.pak"
for file; do :; done
file=${file%.cfg}
d="$HOME/Library/Application Support/Portmanbeau/baseq2"
[ -s "$d/$file.cfg" ] || { echo "Error: no $file.cfg"; exit 1; }
echo "$file $*" >> "$T/starts"
echo $$ > "$T/pid"
say "$version\n" 1.0.0
case $mode in
dead) echo "Error: the graphics of the game do not start"; exit 1 ;;
hang)	# it says so, and then waits for a line that never comes
	[ "$file" != map ] || trap '' TERM
	exec 3<> "$T/never" 4<> "$T/hangs"
	echo "$file" >&4
	read -r _ <&3 ;;
names) cat "$T/planted"; echo "Error: end of the names"; exit 1 ;;
deep) echo x >> "$T/game/baseq2/save/save0/server.ssv" ;;
meddle) echo x >> "$T/home/Library/Application Support/Portmanbeau/baseq2/config.cfg" ;;
esac
say "$ready"
picture() # NUMBER SEED: 1000 rows of 176 points
{
	mkdir -p "$d/scrnshot"
	perl -e 'srand($ARGV[0]); print "\0" x 18; for (1 .. 1000) { print $ARGV[1] ? "\1\1\1" : pack("C3", map { rand 256 } 1 .. 3), "\0" x 525 }' \
		"$2" "$([ "$mode" != black ] || echo 1)" > "$d/scrnshot/q2_000$1.tga"
}
# what the folder has: the free demo's map and recording, or the full game's
map=base1 recording=demo1
case $mode in
demo) map=demo1 recording=q2demo1 ;;
neither) map= ;;
esac
# goes MAP...: the player is in the folder's map, if the file of commands asks for it. As
# the game does, it says which of the others it does not have, and stays where it is
goes()
{
	local m in=
	for m; do [ "$m" = "$map" ] && in=$m || say "$nomap" "maps/$m.bsp"; done
	[ -n "$in" ]
}
case $file in
map)
	# shellcheck disable=SC2046
	if goes $(sed -n 's/^map //p' "$d/$file.cfg"); then
		say "Map: $map$position" 1 2 3 0 0 0
		! grep '^mapname$' "$d/$file.cfg" > /dev/null || say "$is" mapname "$map"
		say "$position" 4 5 6 0 9 0
	else
		say "$position$position" 0 0 0 0 0 0 0 0 0 0 0 0
	fi
	picture 0 1
	picture 1 "$([ "$mode" = still ] && echo 1 || echo 2)"
	echo 4.25 > "$d/config.cfg" ;;
load)
	[ -s "$d/config.cfg" ] || exit 1
	[ "$mode" = noload ] && say "$position" 1 2 3 0 0 0 || say "$position" 4 5 6 0 9 0
	[ -z "$map" ] || say "$is" mapname "$map"
	[ "$mode" = forget ] && say "$is" sensitivity 3 || say "$is" sensitivity 4.25
	say "$is" crosshair 2
	say "$mode_is$mode_size" -1 1280 720 0
	[ "$mode" != second ] || say "$dropped" "a bad thing" ;;
performance | balanced | quality)
	case $(sed -n 's/^vid_preset //p' "$d/$file.cfg") in
	performance) n=$PERFORMANCE ;;
	balanced) n=$BALANCED ;;
	quality) n=$QUALITY ;;
	esac
	[ "$mode" != other ] || n=$QUALITY
	say "$is" vid_preset_saved "$(say "$preset" "$n" off 1 '') r_hdr=0"
	# a recording that the folder does not have is never played
	[ "$(sed -n 's/.*;demomap \(.*\)\.dm2"$/\1/p' "$d/$file.cfg" | sort -u)" = "$recording" ] || exit 0
	say "$rate" 688 1 700.5
	say "$rate" 688 1 90
	[ "$mode" = twice ] || say "$rate" 688 1 1000
	case $mode:$file in
	errors:performance) say "$dropped" "a bad thing" ;;
	errors:balanced) say "$fatal" "a bad thing" ;;
	errors:quality) say "$crashed" ;;
	esac ;;
play | full)
	sed -n "s/^map /$file /p" "$d/$file.cfg" >> "$T/played" ;;
esac
exit 0
END
chmod +x "$app/Resources/game"
codesign --force --timestamp=none --sign - "$T/image/$name.app" 2> /dev/null || { echo "$me: the stand-in cannot be signed" >&2; exit 1; }
# image FILE [SECONDS]: each command has that limit. makehybrid gives every file
# a Finder type, which a strict signature does not allow: so that is taken off
image()
{
	local raw=$1.raw.dmg at=$T/mount
	mkdir -p "$at" || return 1
	bounded "${2:-60}" hdiutil makehybrid -quiet -hfs -hfs-volume-name t -o "$raw" "$T/image" &&
		bounded "${2:-60}" hdiutil convert -quiet -format UDRW -o "$1" "$raw" &&
		bounded "${2:-60}" hdiutil attach -quiet -nobrowse -noautoopen -mountpoint "$at" "$1" &&
		xattr -cr "$at/$name.app" &&
		bounded "${2:-60}" hdiutil detach -quiet "$at"
}
bounded() { local s=$1; shift; "$sv" --timeout "$s" --grace 2 --name hdiutil -- "$@" < /dev/null; }
image "$T/good.dmg" || { echo "$me: no image" >&2; exit 1; }
cp -R "$T/image/$name.app" "$T/allowed.app" || exit 1
echo two > "$app/Resources/part"
image "$T/broken.dmg" || { echo "$me: no image" >&2; exit 1; }
echo 'no image' > "$T/text.dmg"
good=$(shasum -a 256 "$T/good.dmg")
good=${good%% *}
# hdiutil, but its image opens late: attach waits, and is ended by Ctrl-C; the
# image comes as the script has tried to close it by force. One more Ctrl-C, in
# the clean-up, comes only when the image is really open: before that, a script
# that closes it once would find nothing to leave behind, and m-attach would not
# be caught
mkdir "$T/bin" || exit 1
cat > "$T/bin/hdiutil" <<'END'
#!/bin/bash
c=$CHECK_CASE
case "$* " in
attach*)
	(trap '' INT; echo here > "$c/at"; read -r -t 60 _ <> "$c/late"; /usr/bin/hdiutil "$@" && : > "$c/opened"; echo here > "$c/came") > /dev/null 2>&1 &
	read -r -t 60 _ <> "$c/never" ;;
*-force\ *)
	[ ! -e "$c/forced" ] || exec /usr/bin/hdiutil "$@"
	: > "$c/forced"
	echo now > "$c/late"
	read -r -t 60 _ <> "$c/came"
	kill -INT 0
	exit 1 ;;
esac
exec /usr/bin/hdiutil "$@"
END
chmod +x "$T/bin/hdiutil"
# hdiutil that never ends
mkdir "$T/stuck" && mkfifo "$T/stuck/never" || exit 1
printf '#!/bin/bash\nread -r _ <> "%s"\n' "$T/stuck/never" > "$T/stuck/hdiutil"
chmod +x "$T/stuck/hdiutil"

# ---- one run --------------------------------------------------------------

# each name in every place: a quote, characters that mean something to sed,
# grep and awk, letters outside ASCII, and one so short that it is in words
names="user	jd7
user	Zoë O'Neil & Söhne
computer	Zoës Mac*Book [x] \\1 .\$
serial number	C02PLANTED9"
real() # the names of this machine, one a line
{
	id -un; id -F
	scutil --get ComputerName; scutil --get LocalHostName; scutil --get HostName
	hostname; hostname -s
	ioreg -rd1 -c IOPlatformExpertDevice | sed -n -e 's/.*"IOPlatformSerialNumber" = "\(.*\)"/\1/p' -e 's/.*"IOPlatformUUID" = "\(.*\)"/\1/p'
} 2> /dev/null

# setup CASE MODE: the folders of a case
setup()
{
	c=$T/$1 data="$T/$1/game" own="$T/$1/home/Library/Application Support/Portmanbeau/baseq2"
	[ "$2" != names ] || data="$c/jd7 Zoë O'Neil C02PLANTED9 [x] Portmanbeau"
	mkdir -p "$c/tmp" "$c/out" "$own" "$data/baseq2" || exit 1
	printf '%s\n%s\n' "$2" "$c" > "$data/baseq2/pak0.pak"
	case $1 in
	nodemo | neither) ;;
	demo) echo 'demos/q2demo1.dm2' >> "$data/baseq2/pak0.pak" ;;
	person) mkdir "$data/baseq2/demos" && echo x > "$data/baseq2/demos/q2demo1.dm2" || exit 1 ;;
	*) echo 'demos/demo1.dm2' >> "$data/baseq2/pak0.pak" ;;
	esac
	echo 'set mine 1' > "$own/config.cfg"
	[ "$2" != deep ] || { mkdir -p "$data/baseq2/save/save0" && echo x > "$data/baseq2/save/save0/server.ssv"; } || exit 1
	mkfifo "$c/never" "$c/hangs" "$c/at" "$c/go" "$c/late" "$c/came" || exit 1
	printf '%s\n' "$names" 'user	beau' 'computer	Portmanbeau-Studio-of-Jane' > "$c/names"
	{
		printf '%s\n' "$names" | cut -f 2
		printf '%s\n' "$names" | cut -f 2 | tr 'a-z' 'A-Z'
		printf 'at %s/baseq2, home %s/home/x, on Portmanbeau-Studio-of-Jane, Portmanbeau Quake II by beau\n' "$data" "$c"
		real | sed 's/^/a machine: /; s/$/ ./'
	} > "$c/planted"
	(cd "$c/home" && find . -exec stat -f '%N %z %m' {} +) > "$c/before"
	image=$T/good.dmg sum=$good
}
# go SCRIPT ARGUMENT...: the script on that case, with SIGINT, SIGPIPE and a
# process group as a Terminal gives them
go()
{
	(cd "$c/out" && HOME="$c/home" TMPDIR="$c/tmp" CHECK_DOWNLOAD_LIMIT="${limit:-60}" CHECK_DOWNLOAD_NAMES="$c/names" \
		CHECK_CASE="$c" exec perl -e 'setpgrp; $SIG{INT} = $SIG{PIPE} = "DEFAULT"; open F, ">", "$ENV{CHECK_CASE}/script"; print F $$; close F; exec @ARGV' /bin/bash "$@") > "$c/said" 2>&1
	echo $? > "$c/status"
}
# running CASE: its stand-in still runs, more than 2 seconds after the script of
# the case ended. The number alone does not say so, for it may be another
# program's by now: the command with that number has to name a file in the
# folder of the case
running()
{
	local d=$T/$1
	[ -s "$d/pid" ] || return 1
	while ps -ww -o command= -p "$(cat "$d/pid")" 2> /dev/null | grep -F "$d/" > /dev/null; do
		[ $(($(date +%s) - $(stat -f %m "$d/status"))) -le 2 ] || return 0
		sleep 0.1
	done
	return 1
}
# left CASE: nothing is left of it
left()
{
	local d=$T/$1
	! mount | grep -F " on $d/" > /dev/null || { echo "an image is open"; return 1; }
	! hdiutil info | grep -F "$d/" > /dev/null || { echo "an image is still attached"; return 1; }
	[ -z "$(ls -A "$d/tmp")" ] || { echo "files are left: $(ls -A "$d/tmp")"; return 1; }
	! running "$1" || { echo "the game still runs"; return 1; }
	[ "$1" = meddle ] || (cd "$d/home" && find . -exec stat -f '%N %z %m' {} +) | cmp -s - "$d/before" ||
		{ echo "the player's home changed"; return 1; }
	[ -s "$d/out/quake2-check.txt" ] || { echo "there is no report"; return 1; }
	[ "$(grep -cE '^(PASS|FAIL|SKIPPED) ' "$d/out/quake2-check.txt")" -eq 19 ] || { echo "the report has not one line for each step"; return 1; }
	! grep "$d" "$d/out/quake2-check.txt" || { echo "a path is in the report"; return 1; }
}
# named CASE: no name is in its report, and the game's text is
named()
{
	local r=$T/$1/out/quake2-check.txt w
	grep '| Error: end of the names' "$r" > /dev/null || { echo "the game's text is not in the report"; return 1; }
	grep -F '| (user)' "$r" > /dev/null || { echo "the planted names did not get there"; return 1; }
	grep -F '| at (folder)/baseq2, home (home)/x, on (computer), Portmanbeau Quake II by (user)' "$r" > /dev/null ||
		{ echo "a name that holds the game's is in the report, or the game's is not: $(grep '| at ' "$r")"; return 1; }
	printf '%s\n' "$names" | cut -f 2 > "$T/$1/words"
	while IFS= read -r w; do
		! grep -i -F -e "$w" "$r" > /dev/null || { echo "a planted name is in the report"; return 1; }
	done < "$T/$1/words"
	real > "$T/$1/words"
	grep '^ *| a machine: ' "$r" | sed 's/^ *| a machine: //' > "$T/$1/lines"
	[ -s "$T/$1/lines" ] || { echo "the machine's names did not get there"; return 1; }
	while IFS= read -r w; do
		[ -z "$w" ] || ! grep -i -w -F -e "$w" "$T/$1/lines" > /dev/null || { echo "a name of this machine is in the report"; return 1; }
	done < "$T/$1/words"
}

# stopped CASE SCRIPT WHERE...: Ctrl-C at each WHERE, a pipe that says when it is
# time. After "at", the copy of the script goes on when the signal was sent
stopped()
{
	local pid n=$1 script=$2 w mode=hang
	case $n in *attach) mode=good ;; esac
	setup "$n" "$mode"
	shift 2
	exec 4<> "$c/hangs" 5<> "$c/at" 6<> "$c/go" 7<> "$c/late" 8<> "$c/came"
	go "$script" --automatic "$image" "$data" "$sum" &
	pid=$!
	for w; do
		case $w in hangs) read -r -t 60 _ <&4 ;; at) read -r -t 60 _ <&5 ;; esac || echo "$me: $n: not there in 60 seconds: $w" >&2
		kill -INT -- "-$(cat "$c/script")" 2> /dev/null
		[ "$w" != at ] || echo go >&6
	done
	wait "$pid"
}

# piped CASE SCRIPT: its output goes to a program that ends after the line of the
# checksum. The copy of the script goes on when that program has ended
piped()
{
	setup "$1" good
	mkfifo "$c/said" || exit 1
	exec 6<> "$c/go"
	{ sed '/^[A-Z]* *checksum/q' < "$c/said" > "$c/first"; echo go >&6; } &
	go "$2" --automatic "$image" "$data" "$sum"
	wait "$!"
	rm "${c:?}/said" && mv "$c/first" "$c/said"
}
# at_key CASE SCRIPT: a person at a terminal, who types n and Return at once, y
# at the first question, and Ctrl-C at "Press a key". $c/changed is there when
# the terminal is another one afterwards
cat > "$T/terminal.py" <<'END'
import fcntl, os, pty, select, signal, subprocess, sys, termios, time
case = os.environ["CHECK_CASE"]
os.setsid()		# the terminal belongs to this process, and outlives the script
signal.signal(signal.SIGINT, signal.SIG_IGN)
person, there = pty.openpty()
fcntl.ioctl(there, termios.TIOCSCTTY, 0)
with open(case + "/script", "w") as f:
	f.write(str(os.getpid()))
def state():
	a = termios.tcgetattr(there)
	return a[3] & (termios.ICANON | termios.ECHO | termios.ISIG), a[6][termios.VMIN], a[6][termios.VTIME]
def own():
	signal.signal(signal.SIGINT, signal.SIG_DFL)
	signal.signal(signal.SIGPIPE, signal.SIG_DFL)
before = state()
script = subprocess.Popen(["/bin/bash"] + sys.argv[1:], stdin=there, stdout=there, stderr=there, preexec_fn=own,
	env=dict(os.environ, HOME=case + "/home"))
said = b""
end = time.monotonic() + 100
def until(what, ready):
	global said
	while not ready():
		if time.monotonic() > end:
			print("not there in time: " + what)
			os.killpg(0, signal.SIGINT)
			script.wait()
			sys.exit(99)
		if select.select([person], [], [], 0.05)[0]:
			said += os.read(person, 65536)
os.write(person, b"n\n")
until("the question", lambda: b"then Return) " in said)
os.write(person, b"y\n")
until("the key", lambda: b"Press a key to start." in said and not state()[0] & termios.ECHO)
os.write(person, b"\x03")
until("the end", lambda: script.poll() is not None)
if state() != before:
	open(case + "/changed", "w").close()
sys.stdout.write(said.decode("utf-8", "replace"))
sys.exit(script.returncode if script.returncode >= 0 else 128 - script.returncode)
END
at_key()
{
	setup "$1" good
	(cd "$c/out" && TMPDIR="$c/tmp" CHECK_DOWNLOAD_LIMIT=60 CHECK_DOWNLOAD_NAMES="$c/names" CHECK_CASE="$c" \
		python3 "$T/terminal.py" "$2" "$image" "$data" "$sum") > "$c/said" 2>&1
	echo $? > "$c/status"
}

real_script=$PWD/scripts/check-mac-download.sh
# automatic CASE MODE [SCRIPT]
automatic() { setup "$1" "$2"; go "${3:-$real_script}" --automatic "$image" "$data" "$sum"; }

# mutant NAME OLD NEW [SCRIPT]: the script, or the copy $T/SCRIPT.sh, with one line changed, in $T/NAME.sh
mutant()
{
	OLD=$2 NEW=$3 perl -0pe 's/\Q$ENV{OLD}\E/$ENV{NEW}/ or die' "$([ -z "${4:-}" ] && echo "$real_script" || echo "$T/$4.sh")" > "$T/$1.sh" || bad "$1 cannot be made"
}
mutant m-clean "clean()
{" "clean() { cat; }
unused()
{"
mutant m-game '	kill -KILL "$game" 2> /dev/null #' '	#'
mutant m-image 'while [ "$attached" = 1 ]' 'while false'
# the image is closed early in a good run; here it stays open until the end
perl -0pi -e 's/\n! hdiutil detach [^\n]*\n/\n/ or die' "$T/m-image.sh" || bad "m-image cannot be made"
# the copies that wait at a moment, and what each moment needs taken out
here='echo here > "$CHECK_CASE/at"; read -r _ < "$CHECK_CASE/go"'
# first the game says that it runs: one that has not started yet would end by
# itself when the clean-up takes its files away, and m-fork would not be caught
mutant fork '	game=$!
	starting=0' '	read -r -t 60 _ < "$CHECK_CASE/hangs"
	'"$here"'
	game=$!
	starting=0'
mutant m-fork '	[ "$starting" = 0 ]' '	true' fork
mutant again '	local i=0 st
	trap : HUP INT TERM PIPE' '	local i=0 st
	'"$here"'
	trap : HUP INT TERM PIPE'
mutant m-again "trap 'trap : HUP INT TERM PIPE; " "trap '" again
mutant attach 'PATH=/usr/bin:' "PATH=$T/bin:/usr/bin:"
mutant m-attach 'rmdir "${work:?}/open" 2> /dev/null && break' 'break' attach
mutant m-key '	[ -z "$tty" ] || stty "$tty" 2> /dev/null
' ''
mutant m-away 'read -r -t "$patience" a' 'read -r a'
mutant m-early '		forget
' ''
mutant pipe 'attached=1
if ' 'read -r -t 60 _ < "$CHECK_CASE/go"
attached=1
if '
mutant m-pipe "(trap '' HUP INT TERM PIPE; " "(trap '' HUP INT TERM; trap - PIPE; " pipe
mutant m-text ' || { exec > /dev/null; echo; }' '' pipe
mutant m-deep '"$given/baseq2" -exec' '"$given/baseq2" -maxdepth 2 -exec'
# these are never run
mutant m-cache '	return "$st"
}
finish' '	rm -rf "${cache:?}"
	return "$st"
}
finish'
mutant m-work 'readonly work
' ''
mutant m-other '	starting=0
' '	starting=0
	find "$HOME/x" -delete
'

# four at a time, for they wait for hdiutil and not for the processor; the one
# that hangs takes the longest, and runs beside them
batch=''
also() { "$@" & batch="$batch $!"; }
# shellcheck disable=SC2086
together() { wait $batch; batch=''; }
hangs() { limit=2; automatic hang hang; }
checksum() { setup checksum good; go "$real_script" --automatic "$image" "$data" "$(printf %064d 0)"; }
signature() { setup signature good; image=$T/broken.dmg; go "$real_script" --automatic "$image" "$data"; }
noimage() { setup noimage good; image=$T/text.dmg; go "$real_script" --automatic "$image" "$data"; }
asked() { setup asked good; printf 'y\nxhello\nn\ns\ny\n' > "$c/answers"; go "$real_script" "$image" "$data" "$sum" < "$c/answers"; }
person() { setup person demo; printf 'y\nxy\ny\ny\ny\nxy\n' > "$c/answers"; go "$real_script" "$image" "$data" "$sum" < "$c/answers"; }
notmine() { setup notmine good; printf 'xy\n' > "$c/answers"; go "$real_script" --not-installed "$image" "$data" "$sum" < "$c/answers"; }
# away CASE SCRIPT: nobody answers, and the input stays open. A script that waits
# for ever finds it closed after 30 seconds, and $c/waited is there
away()
{
	setup "$1" good
	(read -r -t 30 _ <> "$c/late" || : > "$c/waited") | {
		export CHECK_DOWNLOAD_PATIENCE=1
		go "$2" "$image" "$data" "$sum"
		echo 1<> "$c/late"
	}
}
# the image has the mark of a download, and the player has allowed the same app,
# which has none here: the marked copy is never started
marked()
{
	setup marked good
	image=$c/marked.dmg
	cp "$T/good.dmg" "$image" && xattr -w com.apple.quarantine '0083;00000000;t;' "$image"
	mkdir "$c/home/Applications" && cp -R "$T/allowed.app" "$c/home/Applications/$name.app" || exit 1
	(cd "$c/home" && find . -exec stat -f '%N %z %m' {} +) > "$c/before"
	go "$real_script" --automatic "$image" "$data" "$sum"
}
# the player's own folder is a link
linked()
{
	setup linked meddle
	mkdir "$c/elsewhere" && cp -R "$own" "$c/elsewhere/" && rm -r "${c:?}/home/Library/Application Support/Portmanbeau" &&
		ln -s "$c/elsewhere" "$c/home/Library/Application Support/Portmanbeau" || exit 1
	(cd "$c/home" && find . -exec stat -f '%N %z %m' {} +) > "$c/before"
	go "$real_script" --automatic "$image" "$data" "$sum"
}
closed()
{
	setup closed good
	mkdir "$own/save" && chmod 000 "$own/save" || exit 1
	(cd "$c/home" && find . -exec stat -f '%N %z %m' {} + 2> /dev/null) > "$c/before"
	go "$real_script" --automatic "$image" "$data" "$sum"
	chmod 700 "$own/save"
}
# the game folder is given as "game", which is a word of the game's text
dead() { setup dead dead; ln -s ../game "$c/out/game"; go "$real_script" --automatic "$image" game "$sum"; }
hangs &
also stopped stopped "$real_script" hangs
also stopped fork "$T/fork.sh" at
also stopped again "$T/again.sh" hangs at
also stopped m-again "$T/m-again.sh" hangs at
also automatic good good
also automatic nodemo good
also automatic demo demo
also automatic neither neither
also checksum
also signature
also marked
together
also noimage
also dead
also stopped attach "$T/attach.sh" at
also stopped m-attach "$T/m-attach.sh" at
also stopped m-fork "$T/m-fork.sh" at
also automatic black black
also automatic still still
also automatic noload noload
together
also automatic forget forget
also automatic second second
also automatic twice twice
also automatic other other
also automatic errors errors
also automatic meddle meddle
also linked
also closed
together
also automatic names names
also automatic m-clean names "$T/m-clean.sh"
also asked
also person
also notmine
also away away "$real_script"
also away m-away "$T/m-away.sh"
also stopped m-game "$T/m-game.sh" hangs
also automatic m-image good "$T/m-image.sh"
also automatic deep deep
also automatic m-deep deep "$T/m-deep.sh"
together
also piped pipe "$T/pipe.sh"
also piped m-pipe "$T/m-pipe.sh"
also piped m-text "$T/m-text.sh"
also at_key key "$real_script"
also at_key m-key "$T/m-key.sh"
also at_key m-early "$T/m-early.sh"
wait

# ---- what they said -------------------------------------------------------

# expect CASE STATUS LINE...: the exit status, and lines that the report begins with
expect()
{
	local n=$1 st=$2 why line
	shift 2
	cases=$((cases + 1))
	why=$(left "$n") || bad "$n: $why"
	[ "$(cat "$T/$n/status")" = "$st" ] || bad "$n: status $(cat "$T/$n/status"), not $st: $(tail -n 3 "$T/$n/said")"
	for line; do
		grep "^$line" "$T/$n/out/quake2-check.txt" > /dev/null || bad "$n: the report has no line '$line'"
	done
}
no_fail_but() # CASE NUMBER
{
	[ "$(grep -c '^FAIL' "$T/$1/out/quake2-check.txt")" -eq "$2" ] || bad "$1: not $2 steps failed: $(grep '^FAIL' "$T/$1/out/quake2-check.txt")"
}
expect good 0 'PASS     checksum' 'PASS     image opens' 'PASS     signature' 'PASS     processor and macOS' 'PASS     the app starts' \
	'PASS     a map is drawn' 'PASS     a save loads' 'PASS     settings survive' 'PASS     the second start' \
	'PASS     demo, preset performance: median 700.5 ' 'PASS     demo, preset balanced' 'PASS     demo, preset quality' \
	'PASS     your own files' 'SKIPPED  full screen' 'App:       version 1.0.0, commit 0123456789012345678901234567890123456789$'
[ "$(cut -d ' ' -f 1 "$T/good/starts" | tr '\n' ' ')" = 'map load performance balanced quality ' ] || bad "good: other starts than expected"
grep -v 'vid_fullscreen 0' "$T/good/starts" | grep -v '^load ' && bad "good: a start that is not in a window"
expect nodemo 0 'SKIPPED  demo, preset performance: the game folder has no demo1.dm2' 'SKIPPED  demo, preset balanced' 'SKIPPED  demo, preset quality'
expect demo 0 'PASS     a map is drawn: two screenshots of demo1' 'PASS     a save loads' 'PASS     demo, preset performance: median 700.5 ' \
	'PASS     demo, preset balanced' 'PASS     demo, preset quality' 'The frame rates are the median of three plays of q2demo1 '
expect neither 1 'FAIL     a map is drawn: the game folder has neither base1, the first map of the full game, nor demo1, that of the free demo' \
	'SKIPPED  demo, preset quality: the game folder has no demo1.dm2'
expect checksum 1 'FAIL     checksum' 'PASS     demo, preset quality'; no_fail_but checksum 1
expect signature 1 "SKIPPED  checksum: none was given. The SHA-256 of this file is $(shasum -a 256 "$T/broken.dmg" | cut -c 1-64)" 'FAIL     signature' 'PASS     demo, preset quality'; no_fail_but signature 1
expect marked 0 'The app that ran: a copy of the app in Applications, which is the same as in the image' 'PASS     the app starts'
[ ! -d "/Applications/$name.app" ] || echo "$me: note: this Mac has the app in /Applications" >&2
expect noimage 1 'FAIL     image opens' 'SKIPPED  the app starts'
expect dead 1 'FAIL     the app starts: it ended with status 1' '         | Error: the graphics of the game do not start' 'FAIL     a map is drawn' 'FAIL     demo, preset quality'
expect hang 1 'FAIL     the app starts: it did not end within 2 seconds' 'FAIL     the second start' 'FAIL     demo, preset quality'
expect black 1 'FAIL     a map is drawn: 1 colours'; no_fail_but black 1
expect still 1 'FAIL     a map is drawn'; no_fail_but still 1
expect noload 1 'FAIL     a save loads after a restart' 'PASS     settings survive'; no_fail_but noload 1
expect forget 1 'FAIL     settings survive'; no_fail_but forget 1
expect second 1 'FAIL     the second start is clean'; no_fail_but second 1
expect twice 1 'FAIL     demo, preset performance' 'FAIL     demo, preset balanced' 'FAIL     demo, preset quality'; no_fail_but twice 3
expect other 1 'FAIL     demo, preset performance: this preset was not set' 'FAIL     demo, preset balanced' 'PASS     demo, preset quality'; no_fail_but other 2
expect errors 1 'FAIL     demo, preset performance: there is an error' 'FAIL     demo, preset balanced: there is' 'FAIL     demo, preset quality: there is'; no_fail_but errors 3
expect meddle 1 'FAIL     your own files are as before'; no_fail_but meddle 1
expect linked 1 'FAIL     your own files are as before'; no_fail_but linked 1
expect deep 1 'FAIL     your own files are as before'; no_fail_but deep 1
expect pipe 130 'The check was stopped before its end' 'PASS     checksum' 'SKIPPED  the app starts: not reached'
expect key 130 'The check was stopped before its end' 'PASS     first opening' 'SKIPPED  picture: not reached'
kept() { [ ! -e "$T/$1/changed" ] || { echo "the terminal is not as it was"; return 1; }; }
answered() { grep '^PASS     first opening' "$T/$1/out/quake2-check.txt" > /dev/null || { echo "a line typed before the question is its answer"; return 1; }; }
seen() { grep '^FAIL     your own files' "$T/$1/out/quake2-check.txt" > /dev/null || { echo "a write into a save folder is not seen"; return 1; }; }
why=$(kept key) || bad "key: $why"
cases=$((cases + 1))
why=$(PATH="$T/stuck:$PATH"; image "$T/stuck.dmg" 1 2>&1)
[ "$?" = 124 ] || bad "an hdiutil that hangs was not ended at the time limit: $why"
expect closed 0 'SKIPPED  your own files are as before: a folder of yours cannot be read'
for n in stopped fork again; do
	expect "$n" 130 'The check was stopped before its end' 'SKIPPED  a map is drawn: not reached' 'SKIPPED  full screen: not reached' 'PASS     signature'
done
expect attach 130 'The check was stopped before its end' 'PASS     checksum' 'SKIPPED  image opens: not reached' 'SKIPPED  signature: not reached'
for n in attach m-attach; do
	[ -e "$T/$n/opened" ] || bad "$n: the image did not come after the signal"
done
! grep 'stopped before' "$T/good/out/quake2-check.txt" || bad "good: the report says that it was stopped"
# x is the key that starts the window; hello is no answer, and the question comes again. No key is left for the full screen
expect asked 1 'PASS     first opening' 'FAIL     picture' 'SKIPPED  sound' 'PASS     mouse and keyboard' 'SKIPPED  controller: no answer' \
	'SKIPPED  full screen: no key was pressed'
grep '^Question 5 of 6\. Did the controller' "$T/asked/said" > /dev/null || bad "asked: the questions are not counted"
grep "^6 short questions: about five minutes" "$T/asked/said" > /dev/null || bad "asked: it does not say how long it takes"
grep 'nobody is needed' "$T/good/said" > /dev/null || bad "good: it does not say that nobody is needed"
[ "$(cat "$T/asked/played")" = 'play base1' ] || bad "asked: another map than base1 to play: $(cat "$T/asked/played")"
expect person 0 'PASS     demo, preset quality' 'PASS     picture' 'PASS     full screen'
[ "$(cat "$T/person/played")" = "play demo1
full demo1" ] || bad "person: not demo1 to play in both parts: $(cat "$T/person/played")"
expect away 0 'SKIPPED  first opening: no answer' 'SKIPPED  controller: no answer' 'SKIPPED  full screen: no key was pressed'
left_alone() { [ ! -e "$T/$1/waited" ] || { echo "it waits for an answer for ever"; return 1; }; }
why=$(left_alone away) || bad "away: $why"
expect notmine 0 'SKIPPED  first opening: --not-installed' 'PASS     picture' 'SKIPPED  sound: no answer'
grep '^Question 1 of 5\. Did the picture' "$T/notmine/said" > /dev/null || bad "notmine: the questions are not counted"
grep '^full ' "$T/asked/starts" && bad "asked: the full screen came without a key"
expect names 1
why=$(named names) || bad "names: $why"
mkdir "$T/line
end" && cp -R "$T/good/game/baseq2" "$T/line
end/"
cases=$((cases + 1))
(cd "$T" && HOME="$T/good/home" /bin/bash "$real_script" --automatic "$T/good.dmg" "$T/line
end") > "$T/said" 2>&1
[ "$?" = 2 ] && grep '^A file or folder has a line end' "$T/said" > /dev/null && [ ! -e "$T/quake2-check.txt" ] || bad "a path with a line end was not refused"

# removes SCRIPT: it removes only its own folder: the two lines that do it name
# that folder, whose name comes from mktemp and is fixed in the next line
removes()
{
	local why
	why=$(grep -v '^[[:space:]]*#' "$1" | sed -e 's|rm -rf "${work:?}"$||' -e 's|rmdir "${work:?}/open" 2> /dev/null &&||' |
		grep -nE '(^|[^[:alnum:]_])(rm|rmdir|unlink|mv|rsync|trash|srm)([^[:alnum:]_]|$)|-delete|remove|(^|[^[:alnum:]_])eval ') &&
		{ echo "it removes something else: $why"; return 1; }
	why=$(grep -nE '(^|[^[:alnum:]_])work=' "$1" | cut -d : -f 2-)
	[ "$why" = "work='' game='' starting=0 last='' attached=0 tty=''
work=\$(trap '' HUP INT TERM; mktemp -d \"\$temporary/quake2 check.XXXXXX\") || quit" ] ||
		{ echo "its folder is not the one of mktemp alone: $why"; return 1; }
	grep -A 1 '^work=\$(' "$1" | grep '^readonly work$' > /dev/null || { echo "the name of its folder can change"; return 1; }
}
why=$(removes "$real_script") || bad "$why"

# on a Mac without developer tools these names are stand-ins that open a window
grep -v '^[[:space:]]*#' "$real_script" | grep -nwE '(python|python3|perl|git|make|cc|clang|gcc|otool|strings|nm|lipo|swift|xcrun|xcodebuild|sudo)' &&
	bad "the script uses a program that macOS does not have by itself"

caught() # MUTANT COMMAND...
{
	local n=$1
	cases=$((cases + 1))
	shift
	! "$@" "$n" > /dev/null || bad "$n: the mutant was not caught"
}
caught m-clean named
# for this reason and no other
runs_on() { [ "$(left "$1")" != 'the game still runs' ]; }
caught m-game runs_on
caught m-image left
caught m-fork left
caught m-again left
caught m-attach left
caught m-pipe left
caught m-text left
caught m-key kept
caught m-away left_alone
caught m-early answered
caught m-deep seen
removed() { removes "$T/$1.sh"; }
# a program with the number that ends in time, and one that is not the stand-in
# (this check itself), are not a game that still runs
mkdir "$T/ended" "$T/foreign" && mkfifo "$T/ended/up" || exit 1
printf 'echo > "$1"\nsleep 0.3\n:\n' > "$T/ended/game"
/bin/bash "$T/ended/game" "$T/ended/up" &
echo $! > "$T/ended/pid"
read -r _ < "$T/ended/up"
: > "$T/ended/status" # its script ends now
echo $$ > "$T/foreign/pid"
for n in ended foreign; do
	cases=$((cases + 1))
	! running "$n" || bad "$n: it is taken for a game that still runs"
done
# cleanup ends what the numbers of the cases name: not these two
rm "${T:?}/ended/pid" "${T:?}/foreign/pid"
caught m-cache removed
caught m-work removed
caught m-other removed

[ "$fails" = 0 ] || { echo "$me: $fails failures" >&2; exit 1; }
echo "$me: ok ($cases cases)" && _ok=1
