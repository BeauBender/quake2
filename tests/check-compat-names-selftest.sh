#!/bin/sh
# The mutants of tests/check-compat-names.sh (TASK392): each puts an old name
# back, or moves a name that a savegame, a server or an installed app
# compares, in a copy, and has to be refused for its own cause.
#
# Usage: tests/check-compat-names-selftest.sh
set -eu
export LC_ALL=C
cd "$(dirname "$0")/.."

fail=0
cm=src/common/header/common.h
sg=src/game/savegame/savegame.c
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-compat-names-selftest.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
mkdir "$tmp/tests"
cp -R src stuff doc Makefile "$tmp/"
cp tests/check-compat-names.sh "$tmp/tests/"
mutant() { # file, sed script, text of the refusal
	sed "$2" "$1" > "${tmp:?}/$1"
	if cmp -s "$1" "${tmp:?}/$1"; then
		echo "check-compat-names-selftest: the mutant '$2' changes nothing in $1"
		fail=1
	fi
	if out=$(sh "${tmp:?}/tests/check-compat-names.sh"); then
		echo "check-compat-names-selftest: the mutant '$2' of $1 is accepted"
		fail=1
	else
		case $out in
			*"$3"*) ;;
			*) echo "check-compat-names-selftest: the mutant '$2' of $1 is refused, but not for: $3"; fail=1 ;;
		esac
	fi
	cp "$1" "${tmp:?}/$1"
}
gone='no longer contains'
out=$(sh "$tmp/tests/check-compat-names.sh") || { echo "check-compat-names-selftest: the copy as it is: $out"; exit 1; }
mutant $cm 's/CFGDIRNAME "Portmanbeau"/CFGDIRNAME "YamagiQ2"/' "$cm $gone"
mutant $cm 's/CFGDIRNAME "Portmanbeau"/CFGDIRNAME DISPLAYNAME/' 'derived from a display string'
mutant $cm 's/DISPLAYNAME "Portmanbeau Quake II"/DISPLAYNAME "Quake II"/' "$cm $gone"
mutant $cm 's/^#define DISPLAYCREDIT "based on/& Yamagi Quake II and/' 'an old name'
mutant src/backends/unix/system.c 's|%s/config/settings/%s/|%s/.yq2/|' 'an old name'
mutant src/backends/unix/system.c 's|%s/Library/Application Support/%s/|%s/.local/share/%s/|' "system.c $gone"
mutant src/client/menu/rtpreset.c 's/" DISPLAYNAME "/Yamagi Quake II/' 'an old name'
mutant Makefile 's/^MACOS_BUNDLE_ID .*/MACOS_BUNDLE_ID ?= org.quake2.quake2/' "Makefile $gone"
mutant Makefile 's/^IOS_BUNDLE_ID .*/IOS_BUNDLE_ID ?= io.github.beaubender.portmanbeau/' "Makefile $gone"
mutant doc/050_commands.md '3s/Portmanbeau/Yamagi/' 'an old name'
mutant $sg 's/"YQ2-5"/"PMB-5"/' "$sg $gone"
mutant src/common/frame.c 's/Cvar_Get("version", s/Cvar_Get("version", DISPLAYNAME/' "frame.c $gone"

_ok=1
exit $fail
