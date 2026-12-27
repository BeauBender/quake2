#!/bin/sh
# Invariant: the game keeps its settings and saves in a folder of its own,
# ~/Library/Application Support/Portmanbeau, and never touches another Quake
# II's, ~/.yq2 and ~/.local/share/YamagiQ2 (TASK392).
#
# The real dedicated server and game module, built in a scratch tree, start
# in a scratch home that holds both of those folders, each with a config and
# a save. It loads a small map, changes a setting, saves and quits; a second
# start loads that save. Three homes: as it is, with XDG_DATA_HOME set to
# where the second folder is, and with a config.cfg of the game's own that
# names both folders in each way a config can. After each:
#   - every file and directory in the two folders is as it was: names, modes,
#     sizes, times of change and contents;
#   - no line of a config in them has run;
#   - the save is in the game's own folder, and nothing else is in the home;
#   - with -cfgdir and -portable the save is where those say.
# The programs also hold neither folder's name, nor Yamagi's.
#
# What it cannot see: the client, which needs a window. The client gets its
# folder from the same function, and tests/unit has the settings a client
# saves (test_gfx_saved.c, test_config_kept.c). docs/runbook/TASK392.md has
# a run of the client.
#
# Mutants: an engine that takes ~/.yq2 when it is there, and one that follows
# XDG_DATA_HOME, each refused.
#
# Usage: tests/check-own-folder.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
unset MAKEFLAGS GNUMAKEFLAGS MFLAGS STATIC_MODULES STATIC_RENDERER STATIC_ROOT DEBUG ASAN UBSAN CFLAGS LDFLAGS XDG_DATA_HOME

fail=0
bad() { echo "check-own-folder: $*"; fail=1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-own-folder.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
own="Library/Application Support/Portmanbeau"
tree=$tmp/tree

build() # <name>: q2ded and the game of $tree, to $tmp/<name>
{
	make -C "$tree" -j"${CHECK_JOBS:-4}" server game > "${tmp:?}/build.out" 2>&1 ||
		{ tail -n 20 "${tmp:?}/build.out"; echo "check-own-folder: the build failed"; exit 1; }
	mkdir -p "${tmp:?}/$1/baseq2/maps"
	cp "$tree/release/q2ded" "$tmp/$1/"
	cp "$tree/release/baseq2/game.dylib" "$tmp/$1/baseq2/"
	cp "$tmp/tiny.bsp" "$tmp/$1/baseq2/maps/"
}

state() # <home>: all that a write in the two folders changes
{
	(cd "$1" && find .yq2 .local -exec stat -f '%N %Sp %z %Fm %Fc' {} + | sort &&
		find .yq2 .local -type f -exec cksum {} + | sort)
}

# one start. It types on the server's console: each "<line>=<text>" is typed,
# and the next one waits until the server has printed the text, or ended.
# Then "quit". A server that does not end is ended by its alarm.
cat > "${tmp:?}/console.pl" <<'PERL'
use IPC::Open2;
my ($typed, @server) = @ARGV;
my ($said, $from, $to) = ("");
$SIG{PIPE} = "IGNORE";
$| = 1;
my $pid = open2($from, $to, $^X, "-e", "alarm 60; exec \@ARGV", @server);
sub hear { sysread($from, my $part, 4096) or return 0; print $part; $said .= $part; 1 }
for (split /\n/, $typed) {
	my ($line, $text) = /^([^=]*)=(.*)/;
	syswrite($to, "$line\n") if $line ne "";
	1 while index($said, $text) < 0 && hear();
}
syswrite($to, "quit\n");
1 while hear();
waitpid($pid, 0);
exit($? != 0);
PERL
run() # <binary directory> <home> <lines, a newline between them> <arguments>...: its text in $tmp/out
{
	r_bin=$1
	r_home=$2
	r_typed=$3
	shift 3
	(cd "${tmp:?}/empty" && HOME=$r_home exec perl "${tmp:?}/console.pl" "$r_typed" \
		"$r_bin/q2ded" "$@" +set ip 127.0.0.1 +set coop 1 +set deathmatch 0 +set maxclients 4) > "${tmp:?}/out" 2>&1 ||
		{ echo "a start failed: $(tail -n 3 "${tmp:?}/out")"; return 1; }
}
up='=0 teams with 0 entities'

# a start, a changed setting, a save, a quit, and a start that loads it
played() # <binary directory> <home>
{
	rm -rf "${2:?}"
	mkdir -p "$2/.yq2/baseq2/save/mine" "$2/.local/share/YamagiQ2/baseq2/save/mine" "$2/$own/baseq2"
	for p_d in .yq2 .local/share/YamagiQ2; do
		echo 'set t_folder theirs' > "$2/$p_d/baseq2/config.cfg"
		cp "$2/$p_d/baseq2/config.cfg" "$2/$p_d/baseq2/autoexec.cfg"
		echo 'their save' > "$2/$p_d/baseq2/save/mine/server.ssv"
	done
	echo 'set t_folder own' > "$2/$own/baseq2/config.cfg"
	[ -z "${names:-}" ] || cat "$names" >> "$2/$own/baseq2/config.cfg"
	state "$2" > "${tmp:?}/before"
	p_rc=0
	run "$1" "$2" "$up
set t_setting 7=
t_setting=\"t_setting\" is \"7\"
t_folder=\"t_folder\" is
save mine=Done." +map tiny || return 1
	grep '^"t_folder" is "own"' "${tmp:?}/out" >/dev/null || { echo "the config that ran is not the game's own"; p_rc=1; }
	grep '^Done\.' "${tmp:?}/out" >/dev/null || { echo "no save was made: $(tail -n 3 "${tmp:?}/out")"; p_rc=1; }
	[ -s "$2/$own/baseq2/save/mine/server.ssv" ] || { echo "the save is not in $own"; p_rc=1; }
	run "$1" "$2" "$up
mapname=\"mapname\" is" +load mine || return 1
	grep '^"mapname" is "tiny"' "${tmp:?}/out" >/dev/null || { echo "the save did not load: $(tail -n 3 "${tmp:?}/out")"; p_rc=1; }
	state "$2" > "${tmp:?}/after"
	cmp -s "${tmp:?}/before" "${tmp:?}/after" ||
		{ echo "another game's folder changed: $(diff "${tmp:?}/before" "${tmp:?}/after" | sed -n 2p)"; p_rc=1; }
	p_more=$(cd "$2" && find . -mindepth 1 -maxdepth 1 ! -name .yq2 ! -name .local ! -name Library &&
		find Library -mindepth 1 -maxdepth 2 ! -path 'Library/Application Support' ! -path "$own")
	[ -z "$p_more" ] || { echo "the game wrote $p_more"; p_rc=1; }
	return $p_rc
}

accepted() # <name> <function> <arguments>...
{
	a_name=$1
	shift
	a_out=$("$@" 2>&1) || bad "$a_name: $a_out"
}
refused() # <name> <text its cause must hold> <function> <arguments>...
{
	a_name=$1
	a_want=$2
	shift 2
	if a_out=$("$@" 2>&1); then
		bad "$a_name: accepted"
	else
		case $a_out in *"$a_want"*) ;; *) bad "$a_name: refused, but not for \"$a_want\": $a_out" ;; esac
	fi
}

mkdir -p "$tree/third_party" "$tmp/empty"
cp -R Makefile src "$tree/"
cp third_party/sdl3.make "$tree/third_party/"
cat > "$tmp/map.c" <<'MAP'
#include <stdio.h>
#include <stdlib.h>
#include "src/common/header/common.h"
#include "src/common/header/files.h"
#include "tests/unit/placedmap.h"
int
main(void)
{
	int len;
	byte *map = pm_map(0, &len);

	return fwrite(map, 1, len, stdout) != (size_t)len;
}
MAP
cc -w -I . -DYQ2ARCH='"x"' -DYQ2OSTYPE='"x"' -o "$tmp/map" "$tmp/map.c" || { echo "check-own-folder: the map's program does not compile"; exit 1; }
"$tmp/map" > "$tmp/tiny.bsp"

build bin
for f in q2ded baseq2/game.dylib; do
	! strings -a "$tmp/bin/$f" | grep -iE 'yamagi|\.yq2' || bad "$f holds another game's name"
done

accepted "a home with both folders" played "$tmp/bin" "$tmp/home"
XDG_DATA_HOME=$tmp/xdg/.local/share
export XDG_DATA_HOME
accepted "XDG_DATA_HOME is set" played "$tmp/bin" "$tmp/xdg"

names=$tmp/names.cfg
: > "$names"
for d in "$tmp/names/.yq2" "$tmp/names/.local/share/YamagiQ2" ../../../.yq2 ../.yq2 .yq2 .local/share/YamagiQ2 YamagiQ2; do
	for c in cfgdir game basedir cddir datadir gamedir; do
		echo "set $c \"$d\"" >> "$names"
	done
	for c in baseq2/config.cfg baseq2/autoexec.cfg config.cfg; do
		echo "exec \"$d/$c\"" >> "$names"
	done
done
echo 'game ""' >> "$names"
accepted "a config that names both folders" played "$tmp/bin" "$tmp/names"
names=

# the two options, as before: a name below HOME, and beside the program
if run "$tmp/bin" "$tmp/home" "$up
save cfg=Done." -cfgdir mine +map tiny; then
	[ -s "$tmp/home/mine/baseq2/save/cfg/server.ssv" ] || bad "-cfgdir: no save in it"
else
	bad "-cfgdir: the start failed"
fi
if run "$tmp/bin" "$tmp/home" "$up
save port=Done." -portable +map tiny; then
	[ -s "$tmp/bin/baseq2/save/port/server.ssv" ] || bad "-portable: no save beside the program"
else
	bad "-portable: the start failed"
fi

# ---- mutants --------------------------------------------------------------

mutant() # <name> <file> <perl expression> <text its cause must hold> <home>
{
	cp "$2" "$tree/$2"
	perl -0pi -e "$3" "$tree/$2"
	! cmp -s "$2" "$tree/$2" || bad "the mutant $1 changed nothing"
	# make sees no change within one second of the build before
	find "$tree/build" "$tree/release" -type f ! -name '*.d' \( -name "$(basename "$2" .c).o" -o -name q2ded \) -exec rm {} +
	build "$1"
	refused "the mutant $1" "$4" played "$tmp/$1" "$5"
	cp "$2" "$tree/$2"
}
sys=src/backends/unix/system.c
mutant old-home $sys 's|(#ifdef __APPLE__\n)(\t\t/\* The place macOS)|$1\t\tCom_sprintf(dir, MAX_OSPATH, "%s/.yq2/", home);\n\t\tif (Sys_IsDir(dir)) { return dir; }\n$2|' \
	"the config that ran is not the game's own" "$tmp/m1"
XDG_DATA_HOME=$tmp/m2/.local/share
mutant xdg $sys 's|(home, cfgdir\);\n)(#elif defined\(USE_XDG\))|$1\t\tif (getenv("XDG_DATA_HOME")) { Com_sprintf(dir, MAX_OSPATH, "%s/YamagiQ2/", getenv("XDG_DATA_HOME")); }\n$2|' \
	"another game's folder changed" "$tmp/m2"

[ $fail = 0 ] && echo "check-own-folder: settings and saves are in $own; another Quake II's two folders are untouched"
_ok=1
exit $fail
