#!/bin/bash
# Checks the Mac download of Portmanbeau Quake II on this Mac, and writes a
# short report that you can send back (TASK396, docs/runbook/TASK396.md). It
# needs a minute or two by itself, and then about five minutes of you. When you
# do not answer for five minutes, it leaves out the questions that are left.
#
# Before you start: open the disk image, drag the app onto Applications and
# open it there, as "Read me first.txt" in the image says. How that went is a
# question at the end, and this script cannot do it for you.
#
# Then type this in the Terminal, with your own two paths:
#   bash check-mac-download.sh IMAGE.dmg GAMEFOLDER [CHECKSUM]
# IMAGE.dmg    the file that you downloaded
# GAMEFOLDER   the folder that has the folder baseq2 in it, of the full game or
#              of the free demo
# CHECKSUM     the SHA-256 in the text of the release, 64 characters.
#              Without it that step is SKIPPED
# --automatic  in front of them: no questions, and nothing in full screen
# --not-installed  in front of them: you did not install the app from the image,
#              so there is no question about that
#
# What it does. It looks at the image, copies the app out of it into a
# temporary folder, and starts that copy a few times, in a window: a map, a
# save, a restart, and a demo with each graphics preset. Then it asks you a few
# questions. Before the game fills the screen it says so and waits for a key.
#
# What it leaves alone. The game gets a temporary folder as its home, so your
# own settings and saves are not used and not changed; the last automatic step
# looks at that. From your game folder it takes only pak0, pak1, pak2 and the
# recordings demos/demo1.dm2 and demos/q2demo1.dm2, so no setting in there has a
# say in the result.
# The temporary folder, the image and the game are gone at the end, after Ctrl-C too.
# It removes nothing but that temporary folder. macOS itself notes that an app
# ran (Launch Services, Spaces) and keeps a small cache for it, as for any app.
# Both stay.
#
# macOS marks a downloaded image, and every copy of the app out of it, until you
# have allowed the app. This script does not touch that mark. If the copy has it
# and the same app is in Applications, it runs a copy of that one, which you have
# allowed. The report says which one it was.
#
# It needs only programs that are part of macOS, no password, and no network:
# it sends nothing. The report is one text file in the folder that you are in.
# Your name, the names of this Mac, your home folder and the serial number are
# taken out of it. Three things may stay:
# - a part of your full name with one or two letters;
# - a name, or a part of your full name, of up to three letters where it touches
#   another letter or digit, such as "m1" in "m1max";
# - a name with a letter outside A to Z, such as an e with an accent, where that
#   letter is a capital in one place and small in the other.
# Read the report before you send it.
#
# Exit status: 0 no step failed, 1 one did, 2 it could not start, 130 stopped.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
PATH=/usr/bin:/bin:/usr/sbin:/sbin
LC_ALL=C
export PATH LC_ALL
unset CDPATH GREP_OPTIONS
name='Portmanbeau Quake II'
stop() { echo "$*" >&2; exit 2; }

automatic=0 installed=1
while :; do
	case ${1:-} in
	--automatic) automatic=1; shift ;;
	--not-installed) installed=0; shift ;;
	*) break ;;
	esac
done
nl='
'
case $# in 2 | 3) ;; *) stop "usage: bash check-mac-download.sh [--automatic] [--not-installed] IMAGE.dmg GAMEFOLDER [CHECKSUM]" ;; esac
[ "$(uname -s)" = Darwin ] || stop "This checks a Mac app, and needs a Mac."
case "$1$2${HOME:-}${TMPDIR:-}$PWD" in *"$nl"*) stop "A file or folder has a line end in its name. Give it another name first." ;; esac
[ -f "$1" ] || stop "There is no file $1"
[ -f "$2/baseq2/pak0.pak" ] || stop "There is no baseq2/pak0.pak in $2. Choose the folder that has baseq2 in it."
[ -n "${HOME:-}" ] && [ -d "$HOME" ] || stop "This account has no home folder."
[ -w . ] || stop "The report goes into the folder that you are in, and that cannot be written. Type cd and Return first."
image=$(cd "$(dirname "$1")" && pwd -P)/$(basename "$1")
given=$(cd "$2" && pwd -P)
case $image$given in *"$nl"*) stop "A file or folder has a line end in its name. Give it another name first." ;; esac
want=$(printf '%s' "${3:-}" | tr -d ' ' | tr 'A-F' 'a-f')
report=$(pwd)/quake2-check.txt
n=1
while [ -e "$report" ]; do n=$((n + 1)); report=$(pwd)/quake2-check-$n.txt; done

# every step, in the order of the report
steps='checksum
image opens
signature
processor and macOS
the app starts
a map is drawn
a save loads after a restart
settings survive a restart
the second start is clean
demo, preset performance
demo, preset balanced
demo, preset quality
your own files are as before
first opening
picture
sound
mouse and keyboard
controller
full screen'

# ---- the end, whatever happens --------------------------------------------

# The one folder that is removed is the one that mktemp makes below. Its name is
# set once and cannot change (readonly), and no other line removes anything
# (tests/check-mac-download.sh reads this file for that).
temporary=$(cd "${TMPDIR:-/tmp}" && pwd -P) || exit 2
: & wait	# so that $! is set
work='' game='' starting=0 last='' attached=0 tty=''
app='' id='' version='' commit='' sum='' copy='none'
# the first map and the recording of the full game. The first start of the game
# finds out whether the folder has those of the free demo
map=base1 recording=demo1

end_game()
{
	local i=0
	# a signal came after the start, and before its process id was kept
	[ "$starting" = 0 ] || [ "$!" = "$last" ] || game=$!
	[ -n "$game" ] || return 0
	kill -TERM "$game" 2> /dev/null
	while kill -0 "$game" 2> /dev/null && [ "$i" -lt 25 ]; do sleep 0.2; i=$((i + 1)); done # bounded-run: allowed: one file for a Mac without the repository: waits for the game that it started
	kill -KILL "$game" 2> /dev/null # bounded-run: allowed: one file for a Mac without the repository: ends the game that it started, five seconds after TERM
}
clean_up()
{
	local i=0 st=0
	[ -z "$tty" ] || stty "$tty" 2> /dev/null
	end_game
	# After a signal the image may be open, not open, or about to be. rmdir fails
	# on a folder with something mounted in it, and nothing can be mounted in one
	# that is gone. So only then is the rest removed
	while [ "$attached" = 1 ]; do
		hdiutil detach -quiet "${work:?}/open" 2> /dev/null || hdiutil detach -quiet -force "${work:?}/open" 2> /dev/null
		rmdir "${work:?}/open" 2> /dev/null && break
		i=$((i + 1))
		[ "$i" -lt 5 ] || break
		sleep 1
	done
	[ ! -s "${work:?}/names" ] || write_report || st=2
	if [ "$i" -ge 5 ]; then
		echo "The image is still open at ${work:?}/open: restart the Mac to close it." >&2
	else
		rm -rf "${work:?}"
	fi
	return "$st"
}
finish()
{
	local i=0 st
	trap : HUP INT TERM PIPE
	[ -n "$work" ] || return 0
	while :; do
		# A second Ctrl-C is ignored in a shell of its own: bash 3.2 complains
		# when a trap is set to nothing while its signal is still being handled.
		# PIPE: the output may go to a program that has ended. Then bash 3.2 keeps
		# the text that it could not write, and puts it into the next file that
		# it writes: here into nothing, and not into the report
		(trap '' HUP INT TERM PIPE; echo 2> /dev/null || { exec > /dev/null; echo; }; clean_up)
		st=$?
		# ended by a signal before it could ignore one: once more
		[ "$st" -gt 128 ] && [ "$i" -lt 9 ] || return "$st"
		i=$((i + 1))
	done
}
# quit: it cannot go on. From here to the end a signal changes nothing
quit() { trap : HUP INT TERM PIPE; exit 2; }
_ok=0
trap '_rc=$?; finish || exit 2; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'trap : HUP INT TERM PIPE; echo; echo "Stopped."; exit 130' HUP INT TERM PIPE

work=$(trap '' HUP INT TERM; mktemp -d "$temporary/quake2 check.XXXXXX") || quit
readonly work
mkdir "$work/image" "$work/open" "$work/data" "$work/data/baseq2" "$work/data/baseq2/demos" || quit
: > "$work/results"

# ---- the report -----------------------------------------------------------

# names: what must not be in the report, a label and the text on each line. A
# serial number, a name of the Mac, the name of the account
names()
{
	local w
	printf 'folder\t%s\n' "$work" "$image" "$given"
	# as it was typed, but not a short one such as "quake2", which is a word of the game's text too
	for w; do case $w in /*) printf 'folder\t%s\n' "$w" ;; esac; done
	printf 'home\t%s\n' "$HOME" "$(cd "$HOME" && pwd -P)"
	printf 'user\t%s\n' "$(id -un)" "$(id -F)"
	# "Jane Doe": each of the two alone, too
	for w in $(id -F); do [ "${#w}" -lt 3 ] || printf 'user\t%s\n' "$w"; done
	for w in ComputerName LocalHostName HostName; do printf 'computer\t%s\n' "$(scutil --get "$w" 2> /dev/null)"; done
	printf 'computer\t%s\n' "$(hostname)" "$(hostname -s)"
	ioreg -rd1 -c IOPlatformExpertDevice | sed -n -e 's/.*"IOPlatformSerialNumber" = "\(.*\)"/serial number	\1/p' \
		-e 's/.*"IOPlatformUUID" = "\(.*\)"/serial number	\1/p'
	# more of them, for tests/check-mac-download.sh
	[ -z "${CHECK_DOWNLOAD_NAMES:-}" ] || cat "$CHECK_DOWNLOAD_NAMES"
}
set -f
names "$1" "$2" > "$work/all names"
set +f
[ -n "$(id -un)" ] && cp "$work/all names" "$work/names" || quit

# clean: standard input without those names, in any letter case, the longest
# first; one of three letters or less only where it stands alone. The name of the
# chip stays, for a person may be called Max. scripts/mac-run.sh takes names and
# clean out of this file, from the line of the name to the first } alone on one
clean()
{
	tr -d '\000-\010\013-\037\177' | awk -v chip="$(sysctl -n machdep.cpu.brand_string)" '
		function alone(s, at, len) {
			return substr(s, at - 1, at > 1) !~ /[A-Za-z0-9]/ && substr(s, at + len, 1) !~ /[A-Za-z0-9]/
		}
		BEGIN { FS = "\t" }
		NR == FNR { if (length($2)) { n++; label[n] = $1; word[n] = tolower($2) } next }
		FNR == 1 {
			for (i = 1; i <= n; i++) for (j = i + 1; j <= n; j++) if (length(word[j]) > length(word[i])) {
				t = word[i]; word[i] = word[j]; word[j] = t; t = label[i]; label[i] = label[j]; label[j] = t }
		}
		{
			rest = $0
			for (i = 1; i <= n; i++) {
				out = ""; len = length(word[i])
				if (chip != "" && len <= length(chip)) gsub(chip, "\003", rest)
				# the name of the game stays where a name is a part of it, and goes with a longer one that holds it
				if (len <= length("Portmanbeau")) { gsub(/Portmanbeau/, "\001", rest); gsub(/portmanbeau/, "\002", rest) }
				while (at = index(tolower(rest), word[i])) {
					put = (len > 3 || alone(rest, at, len)) ? "(" label[i] ")" : substr(rest, at, len)
					out = out substr(rest, 1, at - 1) put
					rest = substr(rest, at + len)
				}
				rest = out rest
			}
			gsub(/\001/, "Portmanbeau", rest); gsub(/\002/, "portmanbeau", rest); gsub(/\003/, chip, rest)
			print rest
		}' "${work:?}/names" -
}
# result STATUS STEP DETAIL [LOG]: the last lines of LOG go with a FAIL
result()
{
	{
		printf '%-8s %s' "$1" "$2"
		[ -z "$3" ] || printf ': %s' "$(printf '%s\n' "$3" | clean | cut -c 1-300)"
		echo
		if [ "$1" = FAIL ] && [ -s "${4:-}" ]; then
			grep -v '^r_md5: ' "$4" | tail -n 20 | clean | cut -c 1-300 | sed 's/^/         | /'
		fi
	} > "${work:?}/result"
	cat "${work:?}/result"
	cat "${work:?}/result" >> "${work:?}/results"
}
write_report()
{
	local s
	printf '%s\n' "$steps" | while IFS= read -r s; do
		grep -E "^(PASS|FAIL|SKIPPED) +$s(:|\$)" "${work:?}/results" > /dev/null || result SKIPPED "$s" "not reached" > /dev/null
	done
	{
		echo "$name: a check of the Mac download"
		echo
		echo "Date:      $(date +%Y-%m-%d)"
		{
			echo "Chip:      $(sysctl -n machdep.cpu.brand_string)"
			echo "macOS:     $(sw_vers -productVersion) ($(sw_vers -buildVersion))"
			echo "App:       version ${version:-not known}, commit ${commit:-not known}"
			echo "SHA-256:   ${sum:-not known}"
			echo "The app that ran: $copy"
		} | clean
		[ "$_ok" = 1 ] || { echo; echo "The check was stopped before its end."; }
		echo
		cat "${work:?}/results"
		echo
		echo "The frame rates are the median of three plays of $recording as fast as it goes, in a"
		echo "window of 1280x720 points, without waiting for the display. They are no benchmark:"
		echo "a play can take under a second, and nothing else on the Mac was stopped."
	} > "${work:?}/report"
	cp "${work:?}/report" "$report" || { echo "The report cannot be written: $report" >&2; return 1; }
	echo "The report is $report"
	echo "Read it before you send it."
	return 0	# it is written, whether or not somebody reads this
}

# ---- the image ------------------------------------------------------------

if [ "$automatic" = 1 ]; then
	echo "This takes a minute or two, and nobody is needed. Ctrl-C stops it."
else
	echo "The first minute or two run by themselves. Then you play twice, for a minute each, and answer"
	echo "$((5 + installed)) short questions: about five minutes of your time. Ctrl-C stops it."
	echo "A question that waits for five minutes is taken as nobody there, and the rest is left out."
fi
echo "macOS keeps a small cache for the app afterwards, as it does for any app."
echo
cp "$image" "$work/image/image.dmg" || quit	# opening an image writes into its attributes
sum=$(shasum -a 256 "$work/image/image.dmg")
sum=${sum%% *}
if [ -z "$want" ]; then
	result SKIPPED checksum "none was given. The SHA-256 of this file is $sum: compare it with the text of the release"
elif [ "$sum" = "$want" ]; then
	result PASS checksum "it is the one that was given"
else
	result FAIL checksum "the file is not the one of the release, or was damaged. The sum that was given is $want"
fi

attached=1
if hdiutil attach -quiet -nobrowse -readonly -noautoopen -mountpoint "$work/open" "$work/image/image.dmg" < /dev/null 2> "$work/log" &&
	cp -R "$work/open/$name.app" "$work/$name.app" 2>> "$work/log"; then
	app="$work/$name.app"
	copy="a copy of the app in the image"
	result PASS "image opens" ""
else
	result FAIL "image opens" "the app cannot be copied out of it" "$work/log"
fi
! hdiutil detach -quiet "$work/open" 2> /dev/null || attached=0

info() { plutil -extract "$1" raw -o - "$app/Contents/Info.plist" 2> /dev/null; }
if [ -n "$app" ]; then
	if codesign --verify --deep --strict "$app" > "$work/log" 2>&1; then
		result PASS signature "nothing in the app was changed after it was signed"
	else
		result FAIL signature "the app was changed after it was signed, or was not signed" "$work/log"
	fi
	version=$(info CFBundleShortVersionString) || version=''
	commit=$(info SourceCommit) || commit=''
	id=$(info CFBundleIdentifier) || id=''
	least=$(info LSMinimumSystemVersion) || least=''
	have=$(sw_vers -productVersion)
	older=$(printf '%s\n%s\n' "$least" "$have" | sort -t . -k 1,1n -k 2,2n -k 3,3n | head -n 1)
	if [ "$(sysctl -n hw.optional.arm64 2> /dev/null)" = 1 ] && [ -n "$least" ] && [ "$older" = "$least" ]; then
		result PASS "processor and macOS" "Apple silicon, and macOS $have; the app asks for $least or later"
	else
		result FAIL "processor and macOS" "the app needs Apple silicon and macOS ${least:-(not said)}; this is macOS $have"
	fi

	marked() { ls -ld@ "$1" | grep com.apple.quarantine > /dev/null; }
	hash() { codesign -dvvv "$1" 2>&1 | sed -n 's/^CDHash=//p'; }
	if marked "$app"; then
		copy="$copy, which has the mark of a download"
		for own in "/Applications/$name.app" "$HOME/Applications/$name.app"; do
			[ -d "$own" ] && [ -n "$(hash "$app")" ] && [ "$(hash "$own")" = "$(hash "$app")" ] || continue
			codesign --verify --deep --strict "$own" 2> /dev/null || continue
			mkdir "$work/own" && cp -R "$own" "$work/own/$name.app" || quit
			app="$work/own/$name.app"
			copy="a copy of the app in Applications, which is the same as in the image"
			break
		done
	fi
	echo "         (The app that runs now: $copy)"
fi

# ---- the game -------------------------------------------------------------

for f in pak0.pak pak1.pak pak2.pak demos/demo1.dm2 demos/q2demo1.dm2; do
	[ ! -f "$given/baseq2/$f" ] || ln -s "$given/baseq2/$f" "$work/data/baseq2/$f" || quit
done

# own_files: names, sizes and times of all that a game could change here. A
# folder or a file that is a link is looked at where it leads (-H, -L). It
# fails when something cannot be read
own_files()
{
	local p st=0
	if [ -n "$id" ]; then
		for p in "Application Support/Portmanbeau" "Preferences/$id.plist" "Saved Application State/$id.savedState" "Caches/$id" "HTTPStorages/$id"; do
			p=$HOME/Library/$p
			[ -x "${p%/*}" ] || [ ! -e "${p%/*}" ] || st=1
			[ ! -e "$p" ] || find -H "$p" -exec stat -L -f '%N %Sp %z %m' {} + || st=1
		done
	fi
	find -H "$given/baseq2" -exec stat -L -f '%N %Sp %z %m' {} + || st=1
	return "$st"
}
unread=0
own_files > "$work/before" 2>&1 || unread=1

# lines HOME FILE: standard input becomes a file of commands for the game.
# "wait" is one frame of 16 ms; w1 is 10 of them, w2 100
lines()
{
	local d="$work/$1/Library/Application Support/Portmanbeau/baseq2"
	mkdir -p "$d" && {
		echo 'alias w1 "wait;wait;wait;wait;wait;wait;wait;wait;wait;wait"'
		echo 'alias w2 "w1;w1;w1;w1;w1;w1;w1;w1;w1;w1"'
		cat
	} > "$d/$2.cfg"
}
# start HOME FILE ARGUMENT...: one start of the game, that runs FILE. Its text is in $log
start()
{
	local home=$work/$1 file=$2 i=0
	log=$work/$2.log ended=''
	shift 2
	last=$! starting=1
	env -i PATH="$PATH" HOME="$home" CFFIXED_USER_HOME="$home" TMPDIR="$work" \
		"$app/Contents/MacOS/quake2" -datadir "$work/data" "$@" +exec "$file.cfg" > "$log" 2>&1 < /dev/null &
	game=$!
	starting=0
	while [ -n "$(jobs -pr)" ]; do
		if [ "$i" -ge $((limit * 5)) ]; then
			ended="it did not end within $limit seconds"
			end_game
			break
		fi
		sleep 0.2
		i=$((i + 1))
	done
	wait "$game" 2> /dev/null
	i=$?
	game=''
	[ -z "$ended" ] && [ "$i" != 0 ] || return 0
	ended="it ended with status $i"
	[ "$i" != 137 ] || [ -s "$log" ] ||
		ended="macOS did not let it start. Open the app in Applications first, as the read-me in the image says"
}
# clean_end: the last start ended by itself, well, and with no error in its text
clean_end()
{
	[ -n "$ended" ] || ! grep -E '^(ERROR|Error): |crashed! ' "$log" > /dev/null || ended="there is an error in its text"
	[ -z "$ended" ]
}
window="+set vid_fullscreen 0 +set r_mode -1 +set r_customwidth 1280 +set r_customheight 720"
quiet="+set s_volume 0 +set ogg_volume 0"

# sample FILE: the colour of one pixel in 176, a line each, of a screenshot
sample() { od -An -v -tx1 -j18 "$1" | awk 'NF && NR % 33 == 1 { print $1 $2 $3 }'; }
# drawn: whether the two screenshots are pictures of a map. One colour on most
# of it is none, and the view must change when the player turns
drawn()
{
	local d="$work/one/Library/Application Support/Portmanbeau/baseq2/scrnshot" f colours most moved
	for f in 0 1; do
		[ -s "$d/q2_000$f.tga" ] || { why="the game made no screenshot"; return 1; }
		sample "$d/q2_000$f.tga" > "$work/sample$f"
		colours=$(sort -u "$work/sample$f" | wc -l | tr -d ' ')
		most=$(sort "$work/sample$f" | uniq -c | sort -rn | awk -v n="$(wc -l < "$work/sample$f")" 'NR == 1 { print int(100 * $1 / n) }')
		why="$colours colours in the points looked at, one of them on ${most:-100} % of the picture"
		[ "$colours" -ge 100 ] && [ "${most:-100}" -lt 50 ] || return 1
	done
	moved=$(paste -d ' ' "$work/sample0" "$work/sample1" | awk '$1 != $2 { n++ } END { print int(100 * n / NR) }')
	why="$why; $moved % of it changed as the player turned"
	[ "$moved" -ge 30 ]
}

if [ -n "$app" ]; then
	echo
	echo "The game opens in a window now, a few times, without sound. Please do not touch it."

	# seconds for one start; a test makes them fewer
	limit=${CHECK_DOWNLOAD_LIMIT:-90}
	lines one map <<-'END'
	set sensitivity 4.25
	set crosshair 2
	map demo1
	map base1
	w2;w2
	viewpos
	mapname
	screenshot
	w1
	+right
	+forward
	w1;w1;w1;w1;w1;w1
	-right
	-forward
	w2
	echo saved here
	viewpos
	screenshot
	w1
	save check
	w1
	quit
	END
	# shellcheck disable=SC2086
	start one map $window $quiet
	places() { sed -n 's/.*\(position: .*\)/\1/p' "$log"; }
	first=$(places | sed -n 1p) saved=$(places | sed -n 2p)
	if clean_end && grep -F "Quake II v$version " "$log" > /dev/null && grep 'Initialized ====' "$log" > /dev/null; then
		result PASS "the app starts" "version $version, and it ended by itself"
	else
		result FAIL "the app starts" "${ended:-it does not say that it is version $version}" "$log"
	fi
	# a map that the folder does not have is left out, and the game says so
	! grep '^"mapname" is "demo1"' "$log" > /dev/null || map=demo1 recording=q2demo1
	if [ "$(grep -c -e "^Can't find maps/base1.bsp" -e "^Can't find maps/demo1.bsp" "$log")" = 2 ]; then
		result FAIL "a map is drawn" "the game folder has neither base1, the first map of the full game, nor demo1, that of the free demo" "$log"
	elif drawn && [ -n "$first" ]; then
		result PASS "a map is drawn" "two screenshots of $map: $why"
	else
		result FAIL "a map is drawn" "$why" "$log"
	fi

	lines one load <<-'END'
	load check
	w2;w2
	viewpos
	mapname
	sensitivity
	crosshair
	quit
	END
	# without the window's settings: they are among those that were saved
	start one load
	clean_end || true
	loaded=$(places | sed -n 1p)
	if [ -n "$saved" ] && [ "$saved" != "$first" ] && [ "$saved" = "$loaded" ] && grep "^\"mapname\" is \"$map\"" "$log" > /dev/null; then
		result PASS "a save loads after a restart" "the player stands where the game was saved, which is not the start of the map"
	else
		result FAIL "a save loads after a restart" "saved at ${saved:-no place}, loaded at ${loaded:-no place}" "$log"
	fi
	if grep '^"sensitivity" is "4.25"' "$log" > /dev/null && grep '^"crosshair" is "2"' "$log" > /dev/null &&
		grep 'Setting mode -1: 1280x720 (vid_fullscreen 0)' "$log" > /dev/null; then
		result PASS "settings survive a restart" "mouse speed, crosshair and the window's size"
	else
		result FAIL "settings survive a restart" "mouse speed, crosshair or the window's size is another one" "$log"
	fi
	if [ -z "$ended" ]; then
		result PASS "the second start is clean" "it ended by itself, with no error in its text"
	else
		result FAIL "the second start is clean" "$ended" "$log"
	fi

	limit=${CHECK_DOWNLOAD_LIMIT:-240}
	demo=0
	for f in "$work/data/baseq2"/*.pak; do ! grep -a -F "demos/$recording.dm2" "$f" > /dev/null || demo=1; done
	[ ! -f "$work/data/baseq2/demos/$recording.dm2" ] || demo=1
	number=-1	# the game's number of the preset, VIDGFX_PERFORMANCE and so on
	for preset in performance balanced quality; do
		number=$((number + 1))
		[ "$demo" = 1 ] || { result SKIPPED "demo, preset $preset" "the game folder has no $recording.dm2"; continue; }
		# vid_preset is the preset's row of the video page, and vid_preset_saved
		# has the look that the page chose. Each play tells its
		# rate as the server ends
		lines "$preset" "$preset" <<-END
		w2
		vid_preset $preset
		w2
		vid_preset_saved
		set timedemo 1
		alias d3 "killserver;w1;set nextdemo quit;demomap $recording.dm2"
		alias d2 "killserver;w1;set nextdemo d3;demomap $recording.dm2"
		alias d1 "set nextdemo d2;demomap $recording.dm2"
		d1
		END
		# shellcheck disable=SC2086
		start "$preset" "$preset" $window $quiet +set r_vsync 0
		look=$(sed -n 's/^"vid_preset_saved" is "preset='"$number"':\([^ "]*\).*/\1/p' "$log" | head -n 1)
		sed -n 's/^[1-9][0-9]* frames, .* seconds: \([0-9.]*\) fps$/\1/p' "$log" | sort -n > "$work/rates"
		if clean_end && [ -n "$look" ] && [ "$(wc -l < "$work/rates")" -eq 3 ]; then
			result PASS "demo, preset $preset" "median $(sed -n 2p "$work/rates") frames a second; ray tracing and view size: $look"
		else
			result FAIL "demo, preset $preset" "${ended:-this preset was not set, or the demo was not played three times}" "$log"
		fi
	done

	own_files > "$work/after" 2>&1 || unread=1
	if cmp -s "$work/before" "$work/after" && [ "$unread" = 1 ]; then
		result SKIPPED "your own files are as before" "a folder of yours cannot be read, so this is not known"
	elif cmp -s "$work/before" "$work/after"; then
		result PASS "your own files are as before" "settings, saves and the game folder"
	else
		result FAIL "your own files are as before" "$(diff "$work/before" "$work/after" | sed -n 2p)"
	fi
fi

# ---- the questions --------------------------------------------------------

# forget: what was typed before a question is no answer to it. The clean-up puts
# the terminal back as it was if Ctrl-C comes here or in key
forget()
{
	[ -t 0 ] && tty=$(stty -g) || return 0
	stty -icanon min 0 time 0 && cat > /dev/null
	stty "$tty"
}
# Nobody answers for five minutes: then nobody is there, and no other question
# waits (scripts/mac-run.sh goes on after this script)
gone=0 patience=${CHECK_DOWNLOAD_PATIENCE:-300} number=0
# ask STEP QUESTION
ask()
{
	local a
	number=$((number + 1))
	while :; do
		[ "$gone" = 0 ] || { result SKIPPED "$1" "no answer"; return; }
		forget
		printf '\nQuestion %s of %s. %s\n(y = yes, n = no, s = skip, then Return) ' "$number" "$((5 + installed))" "$2"
		read -r -t "$patience" a || { echo; gone=1; continue; }
		case $a in
		[Yy]*) result PASS "$1" "the person said yes to: $2"; return ;;
		[Nn]*) result FAIL "$1" "the person said no to: $2"; return ;;
		[Ss]*) result SKIPPED "$1" "the person skipped it"; return ;;
		esac
	done
}
key()
{
	local k
	[ "$gone" = 0 ] || return 1
	forget
	printf '\n%s\n' "$1"
	read -r -s -n 1 -t "$patience" k || { gone=1; return 1; }
}

if [ "$automatic" = 1 ]; then
	for s in "first opening" picture sound "mouse and keyboard" controller "full screen"; do
		result SKIPPED "$s" "--automatic asks no questions and takes no full screen"
	done
elif [ -n "$app" ]; then
	limit=${CHECK_DOWNLOAD_LIMIT:-300}
	echo
	echo "Now it is your turn, for about five minutes."
	if [ "$installed" = 0 ]; then
		result SKIPPED "first opening" "--not-installed: the app was not installed from this image"
	else
		ask "first opening" "You opened the app in Applications by the steps of the read-me. Did it open in the end, as they say?"
	fi
	echo "map $map" | lines play play
	key "Part 1 of 2. The game opens in a window, with sound. Walk, look around and shoot, for a minute.
If you have a controller, connect it and try it too. To end: Esc, then Quit, then Y.
After $((limit / 60)) minutes it ends by itself. Press a key to start." && {
		# shellcheck disable=SC2086
		start play play $window
		[ -z "$ended" ] || echo "(The game: $ended.)"
	}
	ask picture "Did the picture look right, with no flicker and nothing missing?"
	ask sound "Did you hear the sounds of the game, clean and at the right moment?"
	ask "mouse and keyboard" "Did mouse and keyboard work, for walking, looking, shooting and in the menu?"
	ask controller "Did the controller work? (s if you have none)"
	echo "map $map" | lines full full
	if key "Part 2 of 2. THE GAME FILLS THE WHOLE SCREEN NEXT. Look at it, press Command-Tab once to leave it and once to come back.
Then end it: Esc, then Quit, then Y. After $((limit / 60)) minutes it ends by itself. Press a key when you are ready."; then
		start full full
		[ -z "$ended" ] || echo "(The game: $ended.)"
		ask "full screen" "Did the game fill the screen, sharp, and was the desktop as before when it ended?"
	else
		result SKIPPED "full screen" "no key was pressed"
	fi
fi

failed=0
! grep '^FAIL ' "$work/results" > /dev/null || failed=1
trap : HUP INT TERM PIPE
_ok=1
exit "$failed"
