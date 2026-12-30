#!/bin/bash
# Plays every map of the game through a build, with a save and a load in each,
# and takes one game through the campaign (TASK408, docs/runbook/TASK408.md). It
# is for the person who makes a release: "Making a release" in the manual says
# when to run it, how long it takes and what it does not show.
#
# Usage: scripts/play-maps.sh [--app APP] [--preset NAME] GAMEFOLDER
#   GAMEFOLDER     the folder that has the folder baseq2 of the full game in it
#   --app APP      the app to test. Without it: release/quake2, which make builds
#   --preset NAME  with that graphics preset: performance, balanced or quality.
#                  Without it: the look of a game where nobody chose one, which
#                  has no ray tracing on any Mac
#
# What happens, in this order:
#   1. the game says which maps it has: those of the table below, and no other;
#   2. each map in a start of its own: it is drawn, the player saves, walks away,
#      loads, and stands where the save was made;
#   3. one game goes through the campaign by the exits of the levels, back into
#      levels that it left too, with a save and a load in each unit. The films
#      between the units are not played: they are not in the files that it uses;
#   4. a new start reads the last save of that game.
# It prints a line for each, then the lines of the console that sound like a fault
# and are not known as harmless. After two starts in a row without an end it stops.
#
# The game opens some 50 times, in a window of 640x480, and no sound reaches the
# loudspeakers. Leave the keyboard and the mouse alone. Before each start it looks
# at the settings, and starts nothing when they would fill the screen. The game
# has a temporary folder as its home, which is removed at the end, after Ctrl-C
# too. Of GAMEFOLDER it uses pak0 to pak2, demos/demo1.dm2 and players alone. At
# the end it looks whether your own settings and saves and that folder are as before;
# when it ends early it does not, and says so.
#
# Exit status: 0 all was good, 1 something was not, 2 it could not start,
# 130 stopped.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
PATH=/usr/bin:/bin:/usr/sbin:/sbin
LC_ALL=C
export PATH LC_ALL
unset CDPATH GREP_OPTIONS
stop() { echo "play-maps: $*" >&2; exit 2; }
usage() { sed -n '/^# Usage:/,/^#$/s/^# \{0,1\}//p' "$0" >&2; exit 2; }

# The way through the campaign: a line for each unit, with the texts of the exits
# as they are in the levels. cin: stands in front of one with a film before the level
units='base1 base2$base1 base3$base2a train$base3c base3$train base2$base3b
cin:eou1_.cin+*bunk1$start ware1 bunk1$ware1 ware2
cin:eou2_.cin+*jail1 jail2$jail1 jail3$jail2b jail5$jail3 jail3$jail5 jail4$jail3 jail3$jail4a security$jail3
cin:eou3_.cin+*mintro$start mine1$mintro mine2$mine1 mine3$mine2a mine4$mine3 mine3$mine4
cin:eou4_.cin+*fact1$start fact2 fact1$fact1_2 fact3$secret1 fact1$fact_sec
cin:eou5_.cin+*power1$pstart power2$power1 cool1$power2a power2$cool1 waste1$power2 waste2$waste1 waste3$waste2 waste1$waste3 power2$waste1
cin:eou6_.cin+*biggun$bstart
cin:eou7_.cin+*hangar1$unitstart space$hangar1 hangar1$space lab$lstart hangar1$lab hangar2$hangar1 command$entrance strike$enter
cin:eou8_.cin+*city1$unitstart city2$city2NH city3$city3NH
*boss1$bosstart boss2$start'
deathmatch='q2dm1 q2dm2 q2dm3 q2dm4 q2dm5 q2dm6 q2dm7 q2dm8'

# What sounds like a fault, and a part of each such line that is none, with the reason
words="error|warning|couldn't|can't|cannot|could not|can not|fail|not found|[[:<:]]bad[[:>:]]|unknown|assert|missing|invalid|no such|unable|refus|not drawn|left out|skipped|dropped|overflow|exceed|too many|too big|too long|damaged|not kept|not made|not loaded|free'd|leak|suspicious|corrupt|mismatch|wrong|ignored|illegal|no free"
harmless="couldn't exec yq2.cfg|a player may put that file there, and need not
couldn't exec autoexec.cfg|the same
Refusing to download a path containing '..' or ':' or starting with '.', '/' or '\': models/monsters/tank/../ctank/|two skins of the tank have .. in their names: the engine asks no server for those
R_FindImage: can't load players/male/grunt|two skins of the player. They lie in the folder players: this row holds only when GAMEFOLDER has none"

app='' preset='' number=''
while :; do
	case ${1:-} in
	--app) [ -n "${2:-}" ] || usage; app=$2; shift 2 ;;
	--preset)
		preset=${2:-}
		case $preset in performance) number=0 ;; balanced) number=1 ;; quality) number=2 ;; *) usage ;; esac
		shift 2 ;;
	-*) usage ;;
	*) break ;;
	esac
done
[ $# -eq 1 ] && [ -n "$1" ] || usage
[ "$(uname -s)" = Darwin ] || stop "this needs a Mac"
game=$(cd "$1" 2> /dev/null && pwd -P) && [ -f "$game/baseq2/pak0.pak" ] || stop "there is no baseq2/pak0.pak in $1"
id=quake2 # for the player's own files: a program without a bundle has its name there
if [ -n "$app" ]; then
	app=$(cd "$app" 2> /dev/null && pwd -P) && id=$(plutil -extract CFBundleIdentifier raw -o - "$app/Contents/Info.plist" 2> /dev/null) &&
		[ -n "$id" ] || stop "that is no app"
	app=$app/Contents/MacOS/quake2
fi
cd "$(dirname "$0")/.." || exit 2
app=${app:-$(pwd -P)/release/quake2}
[ -x "$app" ] || stop "there is no game at $app"
. scripts/lib/supervise.sh
SV_BIN=$(sv_path) || stop "there is no process supervisor"
# what those two scripts have already: the game's data as links, the player's own
# files, a file of commands for the game, how it ended, and whether a map was drawn
eval "$(sed -n -e '/^link_data()/,/^}$/p' scripts/mac-run.sh)"
eval "$(sed -n -e '/^own_files()$/,/^}$/p' -e '/^lines()$/,/^}$/p' -e '/^clean_end()$/,/^}$/p' -e '/^sample() /p' \
	-e '/^drawn()$/,/^}$/p' scripts/check-mac-download.sh)"
for f in link_data own_files lines clean_end sample drawn; do
	[ "$(type -t "$f")" = function ] || stop "$f is not where it was, in mac-run.sh or check-mac-download.sh"
done
given=$game
# The folder that is removed at the end lies in this one. Whoever can write to it
# could put a link there in its place
tmp=$(cd "${TMPDIR:-/tmp}" && pwd -P) && sv_parents "$tmp/x" ||
	stop "somebody else could write to the folder for temporary files: give TMPDIR another one"

# ---- the end, whatever happens --------------------------------------------

work='' starts=0 now='' compared=''
# faults: the lines in the text of $now, the start that ran last, that sound like a fault go into the list. 1: there is none
faults()
{
	grep -siE "$words" "$log" | grep -vFf "${work:?}/harmless" > "${work:?}/new" || return 1
	sed "s/^/$now	/" "${work:?}/new" >> "${work:?}/faults"
}
# report: the last lines of a run, also of one that ends early, in the middle of a start
report()
{
	[ -z "$now" ] || faults
	if [ -s "${work:?}/faults" ]; then
		echo "These lines sound like a fault, and the table in this script does not have them:"
		awk -F '\t' '!n[$2]++ { line[++k] = $2; first[k] = $1 }
			END { for (i = 1; i <= k; i++) printf "  %s   (first in %s, %d times)\n", line[i], first[i], n[line[i]] }' "${work:?}/faults"
	fi
	if [ -n "$compared" ]; then
		echo "$starts starts, $saves saves, $loads loads, $failed failed, $(((SECONDS + 30) / 60)) minutes"
	else
		echo "This run ended early: your settings and saves and the game folder were not compared with before."
	fi
}
finish()
{
	trap : HUP INT TERM PIPE
	[ -n "$work" ] || return 0
	sv_stop
	(trap '' HUP INT TERM PIPE; [ "$starts" = 0 ] || report >&3 2> /dev/null; rm -rf "${work:?}")
}
_ok=0
trap '_rc=$?; finish; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
exec 3>&1 # while the game runs, standard output is its log
trap 'trap : HUP INT TERM PIPE; printf "\nStopped.\n" >&3; exit 130' HUP INT TERM PIPE
work=$(trap '' HUP INT TERM; mktemp -d "$tmp/play-maps.XXXXXX") || exit 2
dir="$work/one/Library/Application Support/Portmanbeau/baseq2" # as lines and drawn have it
link_data "$work/data" && { [ ! -d "$game/baseq2/players" ] || ln -s "$game/baseq2/players" "$work/data/baseq2/players"; } && mkdir -p "$dir" &&
	printf 'set vid_fullscreen "0"\nset r_mode "4"\nset vid_pauseonfocuslost "1"\n' > "$dir/config.cfg" || exit 2
printf '%s\n' "$harmless" | cut -d '|' -f 1 | { [ -L "$work/data/baseq2/players" ] && grep -v players/ || cat; } > "$work/harmless"
: > "$work/faults"

# ---- one start, and what is read out of it --------------------------------

saves=0 loads=0 failed=0 late=0 bad=''
# play NAME SECONDS: one start, with the commands of NAME.cfg. $log has its text
play()
{
	local st w
	[ "$late" -lt 2 ] || { echo "FAIL  $1: not started, and no other: the last two starts did not come to their end"; exit 1; }
	w=$(grep '^set vid_fullscreen ' "$dir/config.cfg")
	if [ "$w" != 'set vid_fullscreen "0"' ]; then
		echo "FAIL  $1: not started: with these settings the game would fill the screen (${w:-no vid_fullscreen})"
		exit 1
	fi
	log=$work/$1.log now=$1 ended='' starts=$((starts + 1)) late=$((late + 1))
	sv_run --timeout "$2" --grace 5 --name quake2 -- \
		env -i PATH="$PATH" HOME="$work/one" CFFIXED_USER_HOME="$work/one" TMPDIR="$work" SDL_AUDIO_DRIVER=dummy \
		"$app" -datadir "$work/data" +set vid_fullscreen 0 +set r_mode 4 +set s_volume 0 +set ogg_volume 0 \
		+set r_validation 1 +exec "$1.cfg" > "$log" 2>&1 < /dev/null # r_validation: a skin that is missing is named
	st=$?
	case $st in 0) late=0 ;; 124) ended="it did not end within $2 seconds" ;; 126) ended="it could not be started, or not be ended" ;;
	*) late=0 ended="it ended with status $st" ;; esac
	w=$(grep -o 'Setting mode .*' "$log" | sort -u)
	case $w in
	'Setting mode 4: 640x480 (vid_fullscreen 0)') ;;
	'') ended="${ended:-it opened no window}" ;;
	*) echo "FAIL  $1: the game was not in its window of 640x480, so no more is started: $w"; exit 1 ;;
	esac
}
# at MARK: where the player is behind that mark: x y z pitch yaw roll map
at()
{
	awk -v mark="$1" '
		(i = index($0, "PLAY ")) { s = substr($0, i + 5); sub(/ *$/, "", s); on = s == mark }
		on && (i = index($0, "position: ")) { place = substr($0, i + 10); gsub(/[^-0-9 ]/, "", place) }
		on && match($0, /"mapname" is "[^"]*"/) { print place, substr($0, RSTART + 14, RLENGTH - 15); exit }' "$log"
}
# near PLACE PLACE: the same map, within 24 units, and the player looks the same way
near()
{
	awk -v a="$1" -v b="$2" 'BEGIN {
		if (split(a, p, " ") != 7 || split(b, q, " ") != 7 || p[7] != q[7]) exit 1
		for (i = 1; i <= 3; i++) d += (p[i] - q[i]) ^ 2
		turn = (p[5] - q[5] + 720) % 360
		exit !(d <= 24 * 24 && (turn <= 5 || turn >= 355)) }'
}
# save_and_load SLOT: the commands for that
save_and_load()
{
	cat <<-END
	echo PLAY $1 saved
	viewpos;mapname
	save $1
	w1
	+forward;+left;w1;w1;w1;w1;-forward;-left
	w1
	echo PLAY $1 moved
	viewpos;mapname
	load $1
	w1
	echo PLAY $1 loaded
	viewpos;mapname
	END
}
# saved_and_loaded SLOT MAP: whether it was
saved_and_loaded()
{
	local moved
	saved=$(at "$1 saved") moved=$(at "$1 moved")
	[ "${saved##* }" = "$2" ] || bad="$bad; the game is not in $2"
	if [ -s "$dir/save/$1/server.ssv" ] && [ -s "$dir/save/$1/$2.sav" ]; then saves=$((saves + 1)); else bad="$bad; the save was not written"; fi
	[ -n "$moved" ] && ! near "$saved" "$moved" || bad="$bad; the player did not walk away"
	if near "$saved" "$(at "$1 loaded")"; then loads=$((loads + 1)); else bad="$bad; the load ended in another place"; fi
}
# verdict NAME TEXT: the line of a start: TEXT, or what $bad and its console say
verdict()
{
	clean_end || bad="; $ended$bad"
	! faults || bad="$bad; a line sounds like a fault: see the end"
	now=''
	if [ -z "$bad" ]; then
		printf 'ok    %-9s %s\n' "$1" "$2"
	else
		printf 'FAIL  %-9s %s\n' "$1" "${bad#; }" | cut -c 1-400
		grep -v 'r_md5: ' "$log" | tail -n 12 | sed 's/^/      | /'
		failed=$((failed + 1))
	fi
	bad=''
}

# ---- 1. the maps ----------------------------------------------------------

echo "This takes six to ten minutes, and an hour and a quarter at the very most. The game opens some 50 times, in a small window."
echo "Please leave the keyboard and the mouse alone. Ctrl-C stops it."
caffeinate -d -i -w $$ &
own_files > "$work/before" 2>&1 || stop "your own files or the game folder cannot be read"
lines one maps <<END
w1
${preset:+vid_preset $preset}
w2
vid_preset_saved
echo PLAY maps
listmaps
echo PLAY end
quit
END
play maps 60
printf '%s\n' "$units" | tr ' ' '\n' | sed -e 's/.*\*//' -e 's/\$.*//' | awk '!n[$0]++' > "$work/table"
printf '%s\n' $deathmatch >> "$work/table"
awk '/PLAY maps/ { on = 1; next } /PLAY end/ { on = 0 } on && NF == 1 { print $1 }' "$log" > "$work/listed"
missing=$(grep -vxFf "$work/listed" "$work/table" | tr '\n' ' ') more=$(grep -vxFf "$work/table" "$work/listed" | tr '\n' ' ')
[ -s "$work/listed" ] || missing='any map'
[ -z "$missing" ] || bad="$bad; the game does not have ${missing% }"
[ -z "$more" ] || bad="$bad; the game has maps that the table of this script does not: ${more% }"
[ -z "$number" ] || grep "\"vid_preset_saved\" is \"preset=$number:" "$log" > /dev/null || bad="$bad; the preset was not set"
sed -n -e 's/^Portmanbeau Quake II v\([^ ]*\).*/      version \1/p' -e 's/^Metal device: \(.*\)/      on \1/p' \
	-e 's/^Metal supportsRaytracing: \([a-z]*\).*/      ray tracing: \1/p' -e 's/^"vid_preset_saved" is "\(preset=[^ "]*\).*/      \1/p' "$log" | awk '!n[$0]++'
verdict maps "$(wc -l < "$work/listed" | tr -d ' ') maps${preset:+, with the preset $preset}"
[ -s "$work/listed" ] || { echo "play-maps: without them nothing more is started"; exit 1; }

# ---- 2. each map ----------------------------------------------------------

set -f # no name below is a pattern
for m in $(cat "$work/table") $more; do
	lines one "$m" <<-END
	map $m
	w2;w1;w1
	screenshot tga
	w1
	$(save_and_load "$m")
	+left;w1;w1;w1;w1;-left
	screenshot tga
	w1
	quit
	END
	play "$m" 60
	saved_and_loaded "$m" "$m"
	drawn || bad="$bad; the pictures are not those of a map: $why"
	rm -rf "${work:?}/one/Library/Application Support/Portmanbeau/baseq2/scrnshot"
	verdict "$m" "drawn, saved and loaded"
done

# ---- 3. the campaign ------------------------------------------------------

unit=0 visits='' slots='' cinematics=''
while read -r exits; do
	unit=$((unit + 1)) i=0
	for e in $exits; do
		i=$((i + 1)) m=${e##*\*}
		m=${m%%\$*} visits="$visits $unit.$i:$m"
		case $unit.$i:$e in
		1.1:*) echo "map $e" ;;
		*:cin:*)
			# The film is not in $work/data, so it ends at once. The engine still goes
			# through its end to the level, and no command may wait behind that. So this
			# unit is a file, which runs where the engine would run its first gamemap
			printf 'gamemap "%s"\nnextserver\nset nextserver "exec unit%s.cfg"\n' "${e#cin:}" $unit >> "$dir/unit$((unit - 1)).cfg"
			cinematics="$cinematics ${e#cin:*+}"
			echo "gamemap \"${e#cin:*+}\"" ;;
		*.1:*) echo "exec unit$unit.cfg" >> "$dir/unit$((unit - 1)).cfg"; echo "gamemap \"$e\"" ;;
		*) echo "gamemap \"$e\"" ;;
		esac
		printf '%s\n' w1 "echo PLAY $unit.$i" 'viewpos;mapname'
		# in base2 something is left behind, which has to lie there on the return
		case $unit.$i in 1.1) echo 'give all' ;; 1.2) echo 'drop shells;w1' ;; 1.6) echo 'save back;w1' ;; esac
		echo '+left;+attack;w1;w1;-left;-attack;w1;w1;w1;w1'
		# on the second visit of a unit, or on its only one
		[ "$i" != 2 ] && [ "$e" != "$exits" ] || { save_and_load "unit$unit"; slots="$slots unit$unit:$m"; }
	done > "$dir/unit$unit.cfg"
done <<END
$units
END
echo quit >> "$dir/unit$unit.cfg"
echo 'exec unit1.cfg' | lines one campaign
play campaign 900
for v in $visits; do
	saved=$(at "${v%%:*}")
	[ "${saved##* }" = "${v#*:}" ] || bad="$bad; visit ${v%%:*} is not in ${v#*:}"
done
for e in $cinematics; do
	grep -F "\"nextserver\" is \"gamemap \"$e\"\"" "$log" > /dev/null || bad="$bad; no $e behind its film"
done
shells() { grep -a -o ammo_shells "$dir/save/$1/base2.sav" 2> /dev/null | wc -l; }
[ "$(shells back)" -gt "$(shells base2)" ] || bad="$bad; what was left in base2 is not there on the return"
for v in $slots; do saved_and_loaded "${v%%:*}" "${v#*:}"; done
i=$(echo $visits | tr ' ' '\n' | sed 's/.*://' | sort -u | wc -l | tr -d ' ')
verdict campaign "$i levels, entered $(echo $visits | wc -w | tr -d ' ') times, with a save and a load in each of $unit units"

# ---- 4. the last save in a new start --------------------------------------

lines one again <<END
load unit$unit
w1
echo PLAY again
viewpos;mapname
w2
quit
END
play again 60
if near "$saved" "$(at again)"; then loads=$((loads + 1)); else bad="$bad; the load ended in another place"; fi
verdict again "the last save of the campaign, in a new start"

# ---- the end --------------------------------------------------------------

if own_files > "$work/after" 2>&1 && cmp -s "$work/before" "$work/after"; then
	echo "ok    your settings and saves and the game folder are as before"
else
	echo "FAIL  your settings or saves, or the game folder, are not as before: $(diff "$work/before" "$work/after" | sed -n 2p)"
	failed=$((failed + 1))
fi
compared=1
[ "$failed" = 0 ] || exit 1
_ok=1
exit 0
