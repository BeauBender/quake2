#!/bin/sh
# Invariant: the game goes by its own name, and what a savegame, a server or
# a mod compares stays as it was.
#
# The owner decided on 2026-12-26 (TASK392, #1686) that the name is
# Portmanbeau and that references to Yamagi go. That replaced the rule this
# check held before, that the folder of settings and saves keeps the name it
# had. So:
#  - the display name, the folder and the Mac app's id are the new ones, and
#    no line of the source, the build files, stuff/ or the player's
#    documentation holds an old one, but for the lines allowed() lists: the
#    inherited notices, the credits screen, the iPhone app's id, and the line
#    that says how to copy an old folder;
#  - the identifiers other things compare are byte-identical: the savegame
#    version tags, baseq2, the exec of the startup config, yq2.cfg, the names
#    of the programs and the layout of the `version` serverinfo cvar.
# Each pin below is one literal line in the source (a macro is also required
# to be defined exactly once); this fails and names the pin when the line is
# changed or gone. The Stop hook runs it, so it stays under a second; its
# mutants are in tests/check-compat-names-selftest.sh.
#
# Usage: tests/check-compat-names.sh
set -eu
export LC_ALL=C
cd "$(dirname "$0")/.."

fail=0
pin() { # file, fixed string that must occur as a whole line (after trim)
	if ! sed 's/^[[:space:]]*//; s/[[:space:]]*$//' "$1" | grep -qxF -- "$2"; then
		echo "check-compat-names: $1 no longer contains: $2"
		fail=1
	fi
}

# count FILE REGEX: number of lines in FILE matching the extended regex
count() { grep -cE -- "$2" "$1" || true; }

# one_define FILE MACRO: the macro has exactly one #define and no #undef,
# indented or not. A second define (or an #undef and a redefinition) after
# the pinned line would silently win.
one_define() {
	d=$(count "$1" "^[[:space:]]*#[[:space:]]*define[[:space:]]+$2([[:space:]]|\$)")
	u=$(count "$1" "^[[:space:]]*#[[:space:]]*undef[[:space:]]+$2([[:space:]]|\$)")
	if [ "$d" != 1 ] || [ "$u" != 0 ]; then
		echo "check-compat-names: $1 must define $2 exactly once, no #undef (defines $d, undefs $u)"
		fail=1
	fi
}

# allowed: drops the lines, "path:number:text", that may hold an old name
allowed() {
	grep -vE \
		-e '^[^:]+:[0-9]+: \* Copyright \(C\) [0-9, ]+ Yamagi Burmeister$' \
		-e '^src/common/shared/rand\.c:[0-9]+: \* and modified by the Yamagi Quake II developers\.$' \
		-e '^src/game/savegame/savegame\.c:[0-9]+: \* This is the Quake 2 savegame system, fixed by Yamagi$' \
		-e '^src/client/menu/menu\.c:[0-9]+:	"\+YAMAGI QUAKE II BY",$' \
		-e '^src/client/menu/menu\.c:[0-9]+:	"Yamagi Burmeister",$' \
		-e '^Makefile:[0-9]+:IOS_BUNDLE_ID \?= org\.yquake2\.quake2$' \
		-e '^doc/020_installation\.md:[0-9]+:  \(`IOS_BUNDLE_ID`, `org\.yquake2\.quake2` unless the build sets another\)$' \
		-e '^doc/010_index\.md:[0-9]+:  `cp -R ~/\.yq2 ~/Library/Application\\ Support/Portmanbeau` \(or$' \
		-e '^doc/010_index\.md:[0-9]+:  \*~/\.local/share/YamagiQ2\* in place of \*~/\.yq2\*\)\.$' || true
}
old=$(grep -rnIiE 'yamagi|yquake2|\.yq2' src stuff doc Makefile | allowed)
if [ -n "$old" ]; then
	echo "check-compat-names: an old name:"
	printf '%s\n' "$old" | cut -c1-200
	fail=1
fi

sg=src/game/savegame/savegame.c
pin $sg '#define SAVEGAMEVER "YQ2-5"'
one_define $sg SAVEGAMEVER
for n in 1 2 3 4 5; do
	pin $sg "{\"YQ2-$n\", $n},"
done

cm=src/common/header/common.h
# The version is a number (e.g. 8.71pre), never a name.
if [ "$(count $cm '^#define YQ2VERSION "[0-9]+\.[0-9]+[A-Za-z0-9.]*"$')" != 1 ]; then
	echo "check-compat-names: $cm: YQ2VERSION must be a plain version number"
	fail=1
fi
pin $cm '#define CFGDIRNAME "Portmanbeau"'
pin $cm '#define BASEDIRNAME "baseq2"'
one_define $cm YQ2VERSION
one_define $cm CFGDIRNAME
one_define $cm BASEDIRNAME
one_define $cm DISPLAYNAME
one_define $cm APPVERSION
one_define $cm DISPLAYCREDIT

# The folder of settings and saves is the game's own. What a start does with
# it, and with another Quake II's: tests/check-own-folder.sh.
pin src/backends/unix/system.c 'Com_sprintf(dir, MAX_OSPATH, "%s/Library/Application Support/%s/", home, cfgdir);'
pin src/backends/unix/system.c 'char cfgdir[MAX_OSPATH] = CFGDIRNAME;'

pin src/common/frame.c 's = va("%s %s %s %s", YQ2VERSION, YQ2ARCH, BUILD_DATE, YQ2OSTYPE);'
pin src/common/frame.c 'Cvar_Get("version", s, CVAR_SERVERINFO | CVAR_NOSET);'
# Queued as the player's text (FIX156), held when a server is why it runs
# (FIX454).
pin src/common/frame.c 'const char *start = "exec default.cfg\nexec yq2.cfg\nexec config.cfg\n";'
pin src/client/menu/menu.c '#define RESET_LINES "exec default.cfg\nexec yq2.cfg\nbind_gamepad\nbind_wasd look\n"'
pin src/common/cmdparser.c 'if(Cmd_Argc() > 1 && Q_strcasecmp(cmd_argv[0], "exec") == 0 && Q_strcasecmp(cmd_argv[1], "yq2.cfg") == 0)'

pin Makefile 'MACOS_BUNDLE_ID ?= io.github.beaubender.portmanbeau'
# An installed app with another id is another app, without the saves.
pin Makefile 'IOS_BUNDLE_ID ?= org.yquake2.quake2'

# Binary names: the Windows wrapper starts portmanbeau.exe; the Makefile
# builds the engine under these names.
pin src/win-wrapper/wrapper.c 'static const WCHAR WRAPPED_EXE[] = L"portmanbeau.exe";'
pin Makefile '$(BINDIR)/portmanbeau.exe : $(CLIENT_OBJS) icon'
pin Makefile '$(BINDIR)/quake2.exe : src/win-wrapper/wrapper.c icon'
pin Makefile '$(BINDIR)/quake2 : $(CLIENT_OBJS)'
pin Makefile '$(BINDIR)/quake2 : $(CLIENT_OBJS) $(SDL3_LIB)'
pin Makefile '$(MAKE) $(BINDIR)/quake2'
pin Makefile '$(BINDIR)/q2ded.exe : $(SERVER_OBJS) icon'
pin Makefile '$(BINDIR)/q2ded : $(SERVER_OBJS)'

# The game's own version is in one place, and in no text of its own.
if [ "$(count $cm '^#define APPVERSION "[0-9]+\.[0-9]+\.[0-9]+"$')" != 1 ]; then
	echo "check-compat-names: $cm: APPVERSION must be three numbers with dots"
	fail=1
fi

# The display strings must not leak into compared or stored identifiers
# (the defines may be indented inside #if chains).
if grep -nE '^[[:space:]]*#[[:space:]]*define[[:space:]]+(YQ2VERSION|CFGDIRNAME|SAVEGAMEVER|BASEDIRNAME)[[:space:]].*(DISPLAY|APPVERSION)' \
	$cm $sg; then
	echo "check-compat-names: a compatibility constant is derived from a display string"
	fail=1
fi
pin $cm '#define DISPLAYNAME "Portmanbeau Quake II"'
pin $cm "#define DISPLAYCREDIT \"based on id Software's Quake II\""

exit $fail
