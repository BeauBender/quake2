#!/bin/bash
# scripts/play-maps.sh (TASK408): a run is green when the game did all of it,
# and red, with the right words, when it did not.
#
# It runs the real script with a stand-in for the game, which reads the files of
# commands as the game does and answers in its words. The first line of the game
# folder's pak0.pak says what it does wrong:
#   - good: every line is ok, also with the harmless lines in the console. The
#     game got a home of its own and no loudspeaker, and the person's home and the
#     game folder are as before;
#   - wrong, all in one run, and no line but theirs is red: a map that the game
#     does not have, a save that is not written, a load that ends in another
#     place, a crash, a line that sounds like a fault; in the campaign a level
#     that is not there, one that forgot what was left in it, and a cinematic with
#     the wrong level behind it; the last save read wrongly in a new start; a
#     write into the person's own settings;
#   - screen: the game leaves settings that would fill the screen. It is not
#     started again;
#   - hang: Ctrl-C ends the game too, status 130.
# After each: the temporary folder is empty.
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
if ($mode eq 'hang') { put('>', "$T/hangs", "here\n"); open(my $n, '+<', "$T/never"); <$n> }
print "Portmanbeau Quake II v1.0.0 (based on id Software's Quake II)\ncouldn't exec yq2.cfg\ncouldn't exec autoexec.cfg\n";
print "Metal device: Stand-in\nSetting mode $set{r_mode}: ", $set{r_mode} == 4 ? '640x480' : '2560x1440', " (vid_fullscreen $set{vid_fullscreen})\n";
my $wrong = $mode eq 'wrong';
my %maps = map { $_ => 1 } qw(base1 base2 base3 train bunk1 ware1 ware2 jail1 jail2 jail3 jail4 jail5 security
	mintro mine1 mine2 mine3 mine4 fact1 fact2 fact3 power1 power2 cool1 waste1 waste2 waste3 biggun hangar1 hangar2
	lab command strike space city1 city2 city3 boss1 boss2 q2dm1 q2dm2 q2dm3 q2dm4 q2dm5 q2dm6 q2dm7 q2dm8);
delete $maps{base2} if $wrong;
put('>>', "$T/home/Library/Application Support/Portmanbeau/baseq2/config.cfg", "x\n") if $wrong;
my ($map, $x, $yaw, $next, $shells, $picture) = ('', 0, 0, '', 3, 0);
sub enter # an exit's text
{
	my ($to) = @_;
	if ($to =~ s/^\w+\.cin\+//) { $next = "gamemap \"$to\""; return }
	$to =~ s/^\*|\$.*//g;
	if (!$maps{$to}) { print "Can't find maps/$to.bsp\n"; return }
	($map, $x, $yaw) = ($to, 100, 0);
	print "Refusing to download a path: models/monsters/tank/../ctank/skin.pcx\n";
	print "models: the texture cannot be made\n" if $wrong && $file eq 'ware1';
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
	elsif ($c eq '+forward') { $x += 100 }
	elsif ($c eq '+left') { $yaw += 90 }
	elsif ($c eq 'drop') { $shells++ if !$wrong }
	elsif ($c eq 'save' && !($wrong && $file eq 'base3'))
	{
		mkdir "$d/save"; mkdir $s;
		put('>', "$s/server.ssv", "$map $x $yaw");
		put('>', "$s/$map.sav", "ammo_shells\0" x $shells);
	}
	elsif ($c eq 'load')
	{
		kill 'SEGV', $$ if $wrong && $file eq 'bunk1';
		open(my $i, '<', "$s/server.ssv") or return print "Savegame not there\n";
		($map, $x, $yaw) = split ' ', <$i>;
		$x += 500 if $wrong && $file =~ /^(train|again)$/;
	}
	elsif ($c eq 'screenshot')
	{
		mkdir "$d/scrnshot";
		put('>', "$d/scrnshot/q2_000" . $picture++ . '.tga', "\0" x 18 . join '', map { pack('C3', map { rand 256 } 1 .. 3) . "\0" x 525 } 1 .. 200);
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

# go MODE ARGUMENT...: the script on that, as a Terminal starts it: in a process
# group of its own, with SIGINT as it is by default
go()
{
	local c=$T/$1
	mkdir -p "$c/tmp" "$c/home/Library/Application Support/Portmanbeau/baseq2" "$c/game folder/baseq2" || exit 1
	printf '%s\n%s\n' "$1" "$c" > "$c/game folder/baseq2/pak0.pak"
	echo 'set mine 1' > "$c/home/Library/Application Support/Portmanbeau/baseq2/config.cfg"
	(cd "$c" && find home "game folder" -exec stat -f '%N %z %m' {} +) > "$c/before"
	shift
	HOME="$c/home" TMPDIR="$c/tmp" OUT="$c/group" perl -e 'setpgrp; $SIG{INT} = "DEFAULT"; open F, ">", $ENV{OUT}; print F $$; close F; exec @ARGV' \
		/bin/bash scripts/play-maps.sh --app "$T/Stand In.app" "$@" "$c/game folder" > "$c/said" 2>&1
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

go good --preset quality &
go wrong &
go screen &
wait

is good 0
[ "$(grep -c '^ok  ' "$T/good/said")" = 51 ] && ! grep '^FAIL' "$T/good/said" || bad "good: not 51 lines that are ok"
says good "50 starts, 57 saves, 58 loads, 0 not good"
[ "$(sort -u -k 2 "$T/good/starts" | wc -l | tr -d ' ')" = 1 ] &&
	grep "^maps $T/good/tmp/play-maps\.[A-Za-z0-9]*/one dummy 0\$" "$T/good/starts" > /dev/null || bad "good: the game got another home, or is heard"
(cd "$T/good" && find home "game folder" -exec stat -f '%N %z %m' {} +) | cmp -s - "$T/good/before" || bad "good: the person's files changed"
[ "$(cat "$T/good/preset")" = quality ] || bad "good: the preset was not asked for"

is wrong 1
want='maps base2 base3 train bunk1 ware1 campaign again your '
[ "$(sed -n 's/^FAIL  \([a-z0-9]*\).*/\1/p' "$T/wrong/said" | tr '\n' ' ')" = "$want" ] || bad "wrong: other lines than these are red: $want"
says wrong "maps      the game does not have base2"
says wrong "base2     the game is not in base2; the save was not written"
says wrong "base3     the save was not written; the load ended in another place"
says wrong "train     the load ended in another place"
says wrong "bunk1     it ended with status 139; "
says wrong "ware1     a line sounds like a fault: see the end"
says wrong "models: the texture cannot be made   (first in ware1, 1 times)"
says wrong "campaign  visit 1.2 is not in base2; visit 1.6 is not in base2; no *mintro\$start behind its cinematic; what was left in base2"
says wrong "again     the load ended in another place"
says wrong "your settings or saves, or the game folder, are not as before"
says wrong ", 9 not good"

is screen 1
says screen "base1: not started: with these settings the game would fill the screen (set vid_fullscreen \"2\")"
[ "$(wc -l < "$T/screen/starts")" -eq 1 ] || bad "screen: the game was started again"

mkdir "$T/hang" && mkfifo "$T/hang/never" "$T/hang/hangs" || exit 1
go hang &
if read -r -t 60 _ <> "$T/hang/hangs"; then
	kill -INT -- "-$(cat "$T/hang/group")"
	wait
	is hang 130
	says hang Stopped.
	! kill -0 "$(cat "$T/hang/pid")" 2> /dev/null || bad "hang: the game still runs"
else
	bad "hang: the game was not started in 60 seconds"
	kill -TERM -- "-$(cat "$T/hang/group")"
	wait
fi

[ "$fails" = 0 ] || exit 1
echo "check-play-maps: ok"
_ok=1
exit 0
