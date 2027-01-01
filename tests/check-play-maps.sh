#!/bin/bash
# scripts/play-maps.sh (TASK408): a run is green when the game did all of it,
# and red, with the right words, when it did not.
#
# It runs the real script with a stand-in for the game, which reads the files of
# commands as the game does and answers in its words. The first line of the game
# folder's pak0.pak says what it does wrong:
#   - good: every line is ok, also with the harmless lines in the console. The
#     game got a home of its own, no loudspeaker, and the skins of the folder
#     players, and the person's home and the game folder are as before;
#   - wrong, all in one run, and no line but theirs is red: a map that the game
#     does not have, and one that the script does not know, which is started all
#     the same; another preset than the one asked for; a save that is not written,
#     and one without its file server.ssv; a load that ends in another place, one at
#     the right place that looks another way, and one at that place in another map;
#     a player who does not walk away; a crash; a start without a window; an error
#     in the text of a start that ends well; a picture of one colour; a skin that is
#     missing, but not the two of the player, since this game folder has no folder
#     players; in the campaign a level that is not there, one that forgot what was left in
#     it, and a film with the wrong level behind it; the last save read wrongly in
#     a new start; a write into the person's own settings;
#   - screen: the game leaves settings that would fill the screen. It is not
#     started again;
#   - window: the game says that its window is another one. No more is started. The
#     lines that sound like a fault are named, of this start and of the one before
#     it: one is a skin of the player that is missing in a folder players;
#   - late: the first start does not end, with a limit of one second, in a copy of
#     the script. So the game lists no map, and no more is started;
#   - twice: a start that does not end, a good one, another that does not end, one
#     that ends with a status, then two in a row that do not come to their end: one
#     that the supervisor gives up, and one at its limit. No more is started;
#   - open: others can write to the folder for temporary files. Nothing is started;
#   - an app without an id in its bundle is refused;
#   - hang: TERM, which the script takes as it takes Ctrl-C, ends the game too,
#     status 130, and a line of that start that sounds like a fault is named.
# After each: the temporary folder is empty. A run that ended early says that it
# did not compare the person's files.
# Not here: the real game (docs/runbook/TASK408.md), and what drawn, own_files
# and the others that the script takes from scripts/check-mac-download.sh find
# (tests/check-mac-download.sh).
# Usage: tests/check-play-maps.sh
set -u
T=
_ok=0
trap '_rc=$?; [ -z "$T" ] || rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.." || exit 1
[ "$(uname -s)" = Darwin ] || { echo "check-play-maps: this needs a Mac" >&2; exit 1; }
T=$(mktemp -d "${TMPDIR:-/tmp}/check-play-maps.XXXXXX") || exit 1
T=$(cd "$T" && pwd -P)
fails=0
bad() { echo "check-play-maps: $*" >&2; fails=$((fails + 1)); }
. scripts/lib/supervise.sh
SUPERVISE_CACHE=$(sv_cache) || exit 1 # the person of a run has another home
export SUPERVISE_CACHE

app="$T/Stand In.app/Contents"
mkdir -p "$app/MacOS" || exit 1
plutil -create xml1 "$app/Info.plist" && plutil -insert CFBundleIdentifier -string org.example.check-play-maps "$app/Info.plist" || exit 1
cat > "$app/MacOS/quake2" <<'END'
#!/usr/bin/perl
use strict;
$| = 1;
my ($data, $file) = ($ARGV[1], $ARGV[-1]);
open(my $pak, '<', "$data/baseq2/pak0.pak") or die;
chomp(my ($mode, $T) = <$pak>);
my $d = "$ENV{HOME}/Library/Application Support/Portmanbeau/baseq2";
my %set = (vid_fullscreen => 2, r_mode => -2);
for (0 .. $#ARGV) { $set{$ARGV[$_ + 1]} = $ARGV[$_ + 2] if $ARGV[$_] eq '+set' }
$file =~ s/\.cfg$//;
sub put { my ($how, $f, $text) = @_; open(my $o, $how, $f) or die "$f"; print $o $text; close $o }
put('>>', "$T/starts", "$file $ENV{HOME} $ENV{SDL_AUDIO_DRIVER} $set{s_volume}\n");
put('>', "$T/pid", $$);
if ($mode eq 'hang') { print "R_FindImage: can't load pics/hang.pcx\n"; put('>', "$T/hangs", "here\n") }
exit 3 if $mode eq 'twice' && $file eq 'train';
exit 126 if $mode eq 'twice' && $file eq 'bunk1';
if ($mode eq 'hang' || $mode eq 'late' && $file eq 'maps' || $mode eq 'twice' && $file =~ /^(base1|base3|ware1)$/) { open(my $n, '+<', "$T/never"); <$n> }
print "Portmanbeau Quake II v1.0.0 (based on id Software's Quake II)\ncouldn't exec yq2.cfg\ncouldn't exec autoexec.cfg\n";
my $size = $set{r_mode} != 4 ? '2560x1440' : $mode eq 'window' && $file eq 'base1' ? '1280x960' : '640x480';
print "Metal device: Stand-in\n";
print "Setting mode $set{r_mode}: $size (vid_fullscreen $set{vid_fullscreen})\n" if $mode ne 'wrong' || $file ne 'mintro';
print "R_FindImage: can't load pics/window.pcx\n" if $mode eq 'window' && $file eq 'base1';
# the game names a skin that is missing only with this setting
my $names = $set{r_validation};
if ($names) { -f "$data/baseq2/players/male/$_.pcx" or print "clientsR_FindImage: can't load players/male/$_.pcx\n" for 'grunt', 'grunt_i' }
my $wrong = $mode eq 'wrong';
my $here = $wrong ? $file : ''; # what is wrong in one start alone
my %maps = map { $_ => 1 } qw(base1 base2 base3 train bunk1 ware1 ware2 jail1 jail2 jail3 jail4 jail5 security
	mintro mine1 mine2 mine3 mine4 fact1 fact2 fact3 power1 power2 cool1 waste1 waste2 waste3 biggun hangar1 hangar2
	lab command strike space city1 city2 city3 boss1 boss2 q2dm1 q2dm2 q2dm3 q2dm4 q2dm5 q2dm6 q2dm7 q2dm8);
# one that is not there, and one whose name is a pattern for a folder of the repository
if ($wrong) { delete $maps{base2}; $maps{'test?'} = 1 }
put('>>', "$T/home/Library/Application Support/Portmanbeau/baseq2/config.cfg", "x\n") if $wrong;
my ($map, $x, $yaw, $next, $shells, $picture) = ('', 0, 0, '', 3, 0);
sub enter # an exit's text
{
	my ($to) = @_;
	if ($to =~ s/^\w+\.cin\+//) { $next = "gamemap \"$to\""; return }
	$to =~ s/^\*|\$.*//g;
	if (!$maps{$to}) { print "Can't find maps/$to.bsp\n"; return }
	($map, $x, $yaw) = ($to, 100, 0);
	print "sky", q(Refusing to download a path containing '..' or ':' or starting with '.', '/' or '\': models/monsters/tank/../ctank/skin.pcx), "\n";
	print "R_FindImage: can't load models/monsters/tank/../ctank/skin.pcx\n" if $names && $here eq 'ware1';
	print "Stand-in crashed! \n" if $here eq 'jail3';
}
sub command
{
	my ($c, $a) = $_[0] =~ /^(\S+)\s*(.*)$/ or return;
	my $s = "$d/save/$a";
	if ($c eq 'echo') { print "$a \n" }
	elsif ($c eq 'exec') { run($a) }
	elsif ($c =~ /^(game)?map$/) { $a =~ tr/"//d; enter($a) }
	elsif ($c eq 'listmaps') { print "\n", map { "$_\n" } sort keys %maps }
	elsif ($c eq 'vid_preset') { put('>', "$T/preset", $a) }
	elsif ($c eq 'vid_preset_saved') { print "\"$c\" is \"preset=2:off:1\"\n" if -e "$T/preset" }
	elsif ($c eq 'viewpos') { print "picssky" if $x == 100; print "position: $x -20 30, angles: 0 $yaw 0\n" }
	elsif ($c eq 'mapname') { print "\"mapname\" is \"$map\"\n" }
	elsif ($c eq 'nextserver') { print "\"$c\" is \"", $wrong && $next =~ /mintro/ ? 'gamemap "mine1"' : $next, "\"\n" }
	elsif ($c eq 'set' && $a =~ /^nextserver "(.*)"$/) { $next = $1 }
	elsif ($c eq '+forward') { $x += 100 if $here ne 'ware2' }
	elsif ($c eq '+left') { $yaw += 90 if $here ne 'ware2' }
	elsif ($c eq 'drop') { $shells++ if !$wrong }
	elsif ($c eq 'save' && $here ne 'base3')
	{
		mkdir "$d/save"; mkdir $s;
		put('>', "$s/server.ssv", "x") if $here ne 'security';
		put('>', "$s/at", "$map $x $yaw");
		put('>', "$s/$map.sav", "ammo_shells\0" x $shells);
	}
	elsif ($c eq 'load')
	{
		kill 'SEGV', $$ if $here eq 'bunk1';
		open(my $i, '<', "$s/at") or return print "Savegame not there\n";
		($map, $x, $yaw) = split ' ', <$i>;
		$x += 500 if $here =~ /^(train|again)$/;
		$yaw += 90 if $here eq 'jail1';
		$map = 'jail4' if $here eq 'jail5';
		print "R_FindImage: can't load pics/again.pcx\n" if $here eq 'again';
	}
	elsif ($c eq 'screenshot')
	{
		mkdir "$d/scrnshot";
		put('>', "$d/scrnshot/q2_000" . $picture++ . '.tga', "\0" x 18 .
			join '', map { pack('C3', map { $here eq 'jail2' ? 9 : rand 256 } 1 .. 3) . "\0" x 525 } 1 .. 200);
	}
	elsif ($c eq 'quit')
	{
		put('>', "$d/config.cfg", 'set vid_fullscreen "' . ($mode eq 'screen' ? 2 : 0) . "\"\n");
		exit 0;
	}
}
sub run
{
	open(my $i, '<', "$d/$_[0]") or die "no $_[0]";
	for (<$i>) { command($1) while /\G\s*((?:"[^"]*"|[^;"\n])+);?/g }
}
run("$file.cfg");
while ($next) { my $n = $next; $next = ''; command($n) }
print "the commands are at their end, and the game is not\n";
exit 3;
END
chmod +x "$app/MacOS/quake2"

# go MODE ARGUMENT...: the script on that, with its process id in a file. $script
# and $bundle are another script and another app than the usual ones
go()
{
	local c=$T/$1
	mkdir -p "$c/tmp" "$c/home/Library/Application Support/Portmanbeau/baseq2" "$c/game folder/baseq2" || exit 1
	printf '%s\n%s\n' "$1" "$c" > "$c/game folder/baseq2/pak0.pak"
	echo 'set mine 1' > "$c/home/Library/Application Support/Portmanbeau/baseq2/config.cfg"
	(cd "$c" && find home "game folder" -exec stat -f '%N %z %m' {} +) > "$c/before"
	shift
	HOME="$c/home" TMPDIR="$c/tmp" /bin/bash -c 'echo $$ > "$0"; exec /bin/bash "$@"' "$c/script" \
		"${script:-scripts/play-maps.sh}" --app "${bundle:-$T/Stand In.app}" "$@" "$c/game folder" > "$c/said" 2>&1
	echo $? > "$c/status"
}
# is MODE STATUS: it ended with that, and left nothing
is()
{
	[ "$(cat "$T/$1/status")" = "$2" ] || { bad "$1: status $(cat "$T/$1/status"), not $2"; tail -n 30 "$T/$1/said" >&2; }
	[ -z "$(ls -A "$T/$1/tmp")" ] || bad "$1: a temporary folder is left"
}
# says MODE TEXT
says() { grep -F -e "$2" "$T/$1/said" > /dev/null || { bad "$1 does not say: $2"; grep -E '^(FAIL|[0-9]+ starts)' "$T/$1/said" >&2; }; }

# its FILE: the program whose number the file holds is of the case in that folder.
# The number alone does not say so, for it may be another program's by now: the
# command with that number has to name a file in the folder (FIX576)
its()
{
	[ -s "$1" ] && ps -ww -o command= -p "$(cat "$1")" 2> /dev/null | grep -F "${1%/*}/" > /dev/null
}

for f in good/grunt good/grunt_i window/grunt_i; do
	d="$T/${f%/*}/game folder/baseq2/players/male"
	mkdir -p "$d" && : > "$d/${f#*/}.pcx" || exit 1
done
go good --preset quality &
go wrong --preset performance &
go screen &
go window &
copy=$T/late/copy/scripts
mkdir -p "$copy/lib" && mkfifo "$T/late/never" && cp scripts/check-mac-download.sh scripts/mac-run.sh "$copy/" &&
	cp scripts/lib/supervise* "$copy/lib/" && sed 's/^play maps 60$/play maps 1/' scripts/play-maps.sh > "$copy/play-maps.sh" || exit 1
script=$copy/play-maps.sh go late &
mkdir "$T/twice" && mkfifo "$T/twice/never" &&
	sed 's/^	play "$m" 60$/	case $m in base1 | base3 | ware1) play "$m" 1 ;; *) play "$m" 60 ;; esac/' scripts/play-maps.sh > "$copy/twice.sh" || exit 1
script=$copy/twice.sh go twice &
mkdir -p "$T/open/tmp" && chmod 777 "$T/open/tmp" && go open &
cp -R "$T/Stand In.app" "$T/No Id.app" && plutil -replace CFBundleIdentifier -string '' "$T/No Id.app/Contents/Info.plist" || exit 1
bundle="$T/No Id.app" go noid &
wait

is good 0
[ "$(grep -c '^ok  ' "$T/good/said")" = 51 ] && ! grep '^FAIL' "$T/good/said" || bad "good: not 51 lines that are ok"
says good "50 starts, 57 saves, 58 loads, 0 failed"
! grep "ended early" "$T/good/said" || bad "good: it did not end early"
[ "$(sort -u -k 2 "$T/good/starts" | wc -l | tr -d ' ')" = 1 ] &&
	grep "^maps $T/good/tmp/play-maps\.[A-Za-z0-9]*/one dummy 0\$" "$T/good/starts" > /dev/null || bad "good: the game got another home, or is heard"
(cd "$T/good" && find home "game folder" -exec stat -f '%N %z %m' {} +) | cmp -s - "$T/good/before" || bad "good: the person's files changed"
[ "$(cat "$T/good/preset")" = quality ] || bad "good: the preset was not asked for"

is wrong 1
want='maps base2 base3 train bunk1 ware1 ware2 jail1 jail2 jail3 jail5 security mintro campaign again your '
[ "$(sed -n 's/^FAIL  \([a-z0-9]*\).*/\1/p' "$T/wrong/said" | tr '\n' ' ')" = "$want" ] || bad "wrong: other lines than these are red: $want"
says wrong "maps      the game does not have base2; the game has maps that the table of this script does not: test?; the preset was not set"
says wrong "ok    test?     drawn, saved and loaded"
says wrong "base2     the game is not in base2; the save was not written"
says wrong "base3     the save was not written; the load ended in another place"
says wrong "train     the load ended in another place"
says wrong "bunk1     it ended with status 139; "
says wrong "ware1     a line sounds like a fault: see the end"
says wrong "  R_FindImage: can't load models/monsters/tank/../ctank/skin.pcx   (first in ware1, 1 times)"
says wrong "ware2     the player did not walk away"
says wrong "jail1     the load ended in another place"
says wrong "jail2     the pictures are not those of a map: 1 colours"
says wrong "jail3     there is an error in its text"
says wrong "jail5     the load ended in another place"
says wrong "security  the save was not written"
says wrong "mintro    it opened no window"
says wrong "campaign  visit 1.2 is not in base2; visit 1.6 is not in base2; no *mintro\$start behind its film; what was left in base2"
says wrong "again     the load ended in another place"
says wrong "  R_FindImage: can't load pics/again.pcx   (first in again, 1 times)"
says wrong "your settings or saves, or the game folder, are not as before"
says wrong ", 16 failed"

early="This run ended early: your settings and saves and the game folder were not compared with before."
is screen 1
says screen "base1: not started: with these settings the game would fill the screen (set vid_fullscreen \"2\")"
says screen "$early"
[ "$(wc -l < "$T/screen/starts")" -eq 1 ] || bad "screen: the game was started again"

is window 1
says window "base1: the game was not in its window of 640x480, so no more is started: Setting mode 4: 1280x960 (vid_fullscreen 0)"
says window "  clientsR_FindImage: can't load players/male/grunt.pcx   (first in maps, 2 times)"
says window "  R_FindImage: can't load pics/window.pcx   (first in base1, 1 times)"
says window "$early"
[ "$(wc -l < "$T/window/starts")" -eq 2 ] || bad "window: the game was started again"

is late 1
says late "maps      it did not end within 1 seconds; the game does not have any map"
[ "$(wc -l < "$T/late/starts")" -eq 1 ] || bad "late: the game was started again"

is twice 1
says twice "base1     it did not end within 1 seconds"
says twice "ok    base2 "
says twice "base3     it did not end within 1 seconds"
says twice "train     it ended with status 3"
says twice "bunk1     it could not be started, or not be ended"
says twice "ware1     it did not end within 1 seconds"
says twice "FAIL  ware2: not started, and no other: the last two starts did not come to their end"
[ "$(wc -l < "$T/twice/starts")" -eq 7 ] || bad "twice: other starts than maps and the first six maps"

is open 2
says open "somebody else could write to the folder for temporary files"
is noid 2
says noid "that is no app"
[ ! -e "$T/open/starts" ] && [ ! -e "$T/noid/starts" ] || bad "open, noid: the game was started"

mkdir "$T/hang" && mkfifo "$T/hang/never" "$T/hang/hangs" || exit 1
go hang &
if read -r -t 60 _ <> "$T/hang/hangs"; then
	its "$T/hang/pid" || bad "hang: the stand-in is not known"
	echo $$ > "$T/hang/foreign" # this check
	! its "$T/hang/foreign" || bad "hang: another program is taken for the stand-in"
	! its "$T/hang/script" || kill -TERM "$(cat "$T/hang/script")"
	wait
	is hang 130
	says hang Stopped.
	says hang "  R_FindImage: can't load pics/hang.pcx   (first in maps, 1 times)"
	says hang "$early"
	n=0
	while its "$T/hang/pid" && [ "$n" -lt 20 ]; do
		n=$((n + 1))
		sleep 0.1 # 2 seconds in all: a process that was ended can still be listed
	done
	[ "$n" -lt 20 ] || bad "hang: the game still runs"
else
	bad "hang: the game was not started in 60 seconds"
	! its "$T/hang/script" || kill -TERM "$(cat "$T/hang/script")"
	wait
fi

[ "$fails" = 0 ] || exit 1
echo "check-play-maps: ok"
_ok=1
exit 0
