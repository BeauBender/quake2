#!/bin/bash
# Looks at a finished disk image of the game, and refuses one that must not be
# given to a player (TASK395, docs/runbook/TASK395.md). It reads the image and
# changes nothing in it. scripts/release-mac.sh runs it on what it made; it can
# run on any image, and on a folder with the same contents. It needs cc and
# scripts/lib/supervise.sh, supervise.c and supervise_group.h beside it: the
# supervisor that limits hdiutil is built once, into the tool cache in the home folder.
#   - Every file in it is one that the download has. So there is no game data
#     and no file that a player or a build left; a file that starts as a game
#     data file does is refused under an allowed name too.
#   - The programs are for Apple silicon (arm64) and nothing else. A build in a
#     shell under Rosetta makes Intel ones.
#   - Every library that a program in it loads, and every search path, is in
#     the app or in macOS.
#   - The whole app is signed, inside out (codesign --verify --deep --strict).
#   - The app is signed with the one permission that the download needs, and
#     no other: that of stuff/macos/download.entitlements.
#   - No file, name, link or extended attribute holds a path of the build
#     machine, its host name, this account's name or its home folder. The names are read
#     when it runs, by absolute path, as tests/check-no-local-identity.sh
#     reads them, and never printed. So run it on the machine that built the
#     image. The project's own public address may stand anywhere.
#   - The app, the program in it and the read-me give the same version, and
#     the app and the read-me the same source commit: VERSION and COMMIT when
#     they are given. The read-me names the oldest macOS of the app's Info.plist.
# What it cannot see: text inside compressed data, such as the icon's
# pictures and the logs in .fseventsd. A host or account name shorter than
# three characters is not looked for, and a line that starts with "note:" says so.
# A host name of three or four letters can be found in a program by chance, and
# the image is then refused. A host called "Mac" is refused always, because the
# texts say "Macs": give the Mac another host name for the run.
#
# RELEASE_CHECK_TEST_HOST and RELEASE_CHECK_TEST_USER name one more host and
# user to look for (tests/check-release-mac.sh); they are only added.
#
# Usage: scripts/release-mac-check.sh IMAGE|FOLDER [VERSION COMMIT]
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
me=release-mac-check
name='Portmanbeau Quake II'
case $# in 1 | 3) ;; *) echo "usage: scripts/release-mac-check.sh IMAGE|FOLDER [VERSION COMMIT]" >&2; exit 2 ;; esac
image=$1 version=${2:-} commit=${3:-}
for tool in codesign hdiutil otool plutil xattr; do
	command -v "$tool" > /dev/null 2>&1 || { echo "$me: $tool not found" >&2; exit 1; }
done
. "$(dirname "$0")/lib/supervise.sh"
SV_BIN=$(sv_path) || { echo "$me: there is no process supervisor" >&2; exit 1; }
# disk ARGUMENT...: hdiutil, with a limit
disk() { sv_run --timeout 120 --name hdiutil -- hdiutil "$@"; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/release-check.XXXXXX") || exit 1
mounted=0
cleanup()
{
	trap : HUP INT TERM
	sv_stop
	# a second Ctrl-C is ignored in a shell of its own: bash 3.2 complains when
	# a trap is set to nothing while its signal is still being handled
	(
		trap '' HUP INT TERM
		try=1
		# after a signal the image may be attached, not attached, or about to be.
		# rmdir fails on a folder with something mounted in it, and nothing can be
		# mounted in one that is gone: so only then is the rest removed
		while [ "$mounted" = 1 ]; do
			disk detach -quiet "${tmp:?}/mnt" || disk detach -quiet -force "${tmp:?}/mnt"
			rmdir "${tmp:?}/mnt" 2> /dev/null && break
			[ "$try" -lt 3 ] || { echo "$me: cannot detach ${tmp:?}/mnt" >&2; exit 1; }
			try=$((try + 1))
			sleep 1
		done
		rm -rf "${tmp:?}"
	)
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
fails=0
bad()
{
	echo "$me: $*" >&2
	fails=1
}

if [ -d "$image" ]; then
	top=$image
else
	[ -f "$image" ] || { echo "$me: there is no $image" >&2; exit 1; }
	top=$tmp/mnt
	mkdir "$top" || exit 1
	mounted=1
	# an attach that was ended may have opened it: then rmdir fails, and cleanup closes it
	disk attach -quiet -nobrowse -readonly -noautoopen -mountpoint "$top" "$image" ||
		{ ! rmdir "$top" 2> /dev/null || mounted=0; echo "$me: $image cannot be opened as a disk image" >&2; exit 1; }
fi
app="$name.app"
in=$app/Contents

# ---- the files ------------------------------------------------------------

hex16='[0-9a-f][0-9a-f][0-9a-f][0-9a-f]' hex16=$hex16$hex16$hex16$hex16
# the names, one a line; a name with a line end in it gives a line that is not allowed
(cd "$top" && find . -mindepth 1 | sed 's|^\./||' | sort) > "$tmp/all" || exit 1
while IFS= read -r f; do
	case $f in
	.Trashes | .HFS+\ Private\ Directory\ Data$'\r' | .journal | .journal_info_block) continue ;;
	# the log of changes that macOS keeps on a volume: its files have these names only
	.fseventsd/fseventsd-uuid | .fseventsd/no_log | .fseventsd/$hex16)
		[ -f "$top/$f" ] && [ ! -L "$top/$f" ] || bad "$f is no plain file" ;;
	Applications)
		[ "$(readlink "$top/$f")" = /Applications ] || bad "$f is no link to /Applications"
		continue ;;
	"$in/MacOS/ref_metal.metallib")
		[ ! -L "$top/$f" ] || [ "$(readlink "$top/$f")" = ../Resources/ref_metal.metallib ] || bad "$f is a link to another place" ;;
	.fseventsd | "$app" | "$in" | "$in/MacOS" | "$in/MacOS/baseq2" | "$in/Resources" | "$in/_CodeSignature" | Licences | "$in/Resources/Licences")
		[ -d "$top/$f" ] && [ ! -L "$top/$f" ] || bad "$f is no folder"
		continue ;;
	"$in/Info.plist" | "$in/MacOS/quake2" | "$in/MacOS/ref_metal.dylib" | "$in/MacOS/baseq2/game.dylib" | \
		"$in/Resources/AppIcon.icns" | "$in/Resources/ref_metal.metallib" | "$in/_CodeSignature/CodeResources" | "$in/CodeResources" | \
		'Read me first.txt' | 'Licences/LICENSE.txt' | 'Licences/Other notices.txt' | \
		"$in/Resources/Licences/LICENSE.txt" | "$in/Resources/Licences/Other notices.txt")
		[ -f "$top/$f" ] && [ ! -L "$top/$f" ] || bad "$f is no plain file" ;;
	*) bad "a file that the download does not have: ${f##*/}"; continue ;;
	esac
	case $(od -An -tx1 -N4 "$top/$f" | tr -d ' \n') in
	5041434b | 504b0304 | 504b0506 | 49445032 | 49425350 | 49445332 | 4f676753 | 52494646 | 0a0*01*) bad "$f holds game data or an archive" ;;
	esac
done < "$tmp/all"
for f in "$in/Info.plist" "$in/MacOS/quake2" "$in/MacOS/ref_metal.dylib" "$in/MacOS/ref_metal.metallib" "$in/MacOS/baseq2/game.dylib" \
	"$in/Resources/AppIcon.icns" "$in/_CodeSignature/CodeResources" 'Read me first.txt' 'Licences/LICENSE.txt' 'Licences/Other notices.txt' \
	"$in/Resources/Licences/LICENSE.txt" "$in/Resources/Licences/Other notices.txt"; do
	[ -s "$top/$f" ] || bad "$f is missing or empty"
done

# ---- the programs and their libraries -------------------------------------

# a program for one processor, and that one arm64
for f in "$in/MacOS/quake2" "$in/MacOS/ref_metal.dylib" "$in/MacOS/baseq2/game.dylib"; do
	[ "$(od -An -tx1 -N8 "$top/$f" 2> /dev/null | tr -d ' \n')" = cffaedfe0c000001 ] ||
		bad "$f is not built for Apple silicon (arm64) alone; build it in a shell that does not run under Rosetta"
done

# here PATH: whether the library is in the app. The program is in Contents/MacOS, and so is $1's folder below it
here()
{
	local p
	case $2 in
	*/../* | */..) return 1 ;;
	@executable_path/*) p=$in/MacOS/${2#@executable_path/} ;;
	@loader_path/*) p=${1%/*}/${2#@loader_path/} ;;
	*) return 1 ;;
	esac
	grep -qxF -e "$p" "$tmp/all"
}
while IFS= read -r f; do
	[ -f "$top/$f" ] && [ ! -L "$top/$f" ] || continue
	case $(od -An -tx1 -N4 "$top/$f" | tr -d ' \n') in
	cffaedfe | cefaedfe | cafebabe | cafebabf) ;;
	*) continue ;;
	esac
	otool -l "$top/$f" > "$tmp/load" || { bad "otool cannot read $f"; continue; }
	# LC_ID_DYLIB is the library's own name, which nothing loads
	awk '$1 == "cmd" { c = $2 }
		(c ~ /^LC_.*DYLIB$/ && c != "LC_ID_DYLIB" && $1 == "name") || (c == "LC_RPATH" && $1 == "path") {
			sub(/^ *(name|path) /, ""); sub(/ \(offset [0-9]+\)$/, ""); print }' "$tmp/load" > "$tmp/libs"
	grep -q '^/usr/lib/libSystem' "$tmp/libs" || bad "$f: no libSystem among its libraries, so they were not read"
	while IFS= read -r l; do
		case $l in
		*/../* | */..) bad "$f loads a library outside the app and macOS" ;;
		/System/Library/* | /usr/lib/*) ;;
		*) here "$f" "$l" || bad "$f loads a library outside the app and macOS: ${l##*/}" ;;
		esac
	done < "$tmp/libs"
done < "$tmp/all"

# the linker signs each program alone, and that is no signature of the bundle: make macos-app leaves it so
codesign --verify --deep --strict "$top/$app" > "$tmp/sign" 2>&1 || bad "the app is not signed as a whole (codesign --verify --deep --strict)"

# without it a notarized app refuses the game library of a mod
[ "$(codesign -d --entitlements - --xml "$top/$app" 2> /dev/null | plutil -convert json -o - - 2> /dev/null)" = \
	'{"com.apple.security.cs.disable-library-validation":true}' ] ||
	bad "the app's signed permissions are not the one of stuff/macos/download.entitlements"

# ---- names of the machine -------------------------------------------------

host=$(/bin/hostname -s 2> /dev/null) user=$(/usr/bin/id -un 2> /dev/null)
if [ -z "$host" ] || [ -z "$user" ] || [ -z "${HOME:-}" ]; then
	echo "$me: cannot read this machine's names; refusing rather than checking less" >&2
	exit 1
fi
for spec in "home folder:$HOME" "host name:$host" "account name:$user" \
	"host name:${RELEASE_CHECK_TEST_HOST:-}" "account name:${RELEASE_CHECK_TEST_USER:-}"; do
	word=${spec#*:}
	[ -z "$word" ] || [ "${#word}" -ge 3 ] ||
		echo "$me: note: the ${spec%%:*} is shorter than three characters, and was not looked for"
done
hosted=0
# look NAME: the bytes on standard input, for every word
look()
{
	local spec word kind mode
	sed -e 's|github\.com/BeauBender/quake2||g' -e 's|io\.github\.beaubender\.portmanbeau||g' > "$tmp/bytes" || { bad "cannot read $1"; return; }
	for spec in "a path of a home folder:-F:/Users/" "a path of the build:-F:/var/folders/" "a path of the build:-F:/private/" \
		"a path of a tool:-F:/Applications/Xcode" "the home folder:-iF:$HOME" "the host name:-iF:$host" "the account name:-iwF:$user" \
		"the host name:-iF:${RELEASE_CHECK_TEST_HOST:-}" "the account name:-iwF:${RELEASE_CHECK_TEST_USER:-}"; do
		kind=${spec%%:*} word=${spec#*:}
		mode=${word%%:*} word=${word#*:}
		[ "${#word}" -ge 3 ] || continue
		grep -a -q "$mode" -e "$word" < "$tmp/bytes"
		case $? in
		0) bad "$1 holds $kind"
			[ "$kind" != "the host name" ] || hosted=1 ;;
		1) ;;
		*) bad "cannot search $1" ;;
		esac
	done
}
n=0
while IFS= read -r f; do
	[ -f "$top/$f" ] && [ ! -L "$top/$f" ] || continue
	n=$((n + 1))
	look "$f" < "$top/$f"
done < "$tmp/all"
look "a file name" < "$tmp/all"
# no pipe into look: what it finds would be lost with the pipe's own shell.
# Links are left out of the second: one of them goes to all of /Applications
(cd "$top" && find . -type l -exec readlink {} \;) > "$tmp/links" || bad "the links cannot be read"
look "a link" < "$tmp/links"
(cd "$top" && find . ! -type l -exec xattr -l {} +) > "$tmp/attributes" || bad "the extended attributes cannot be read"
look "an extended attribute" < "$tmp/attributes"
if [ "$mounted" = 1 ]; then
	diskutil info "$top" < /dev/null > "$tmp/volume" && grep '^ *Volume Name:' "$tmp/volume" > "$tmp/volname" || bad "the volume's name cannot be read"
	look "the volume's name" < "$tmp/volname"
fi

# ---- version and commit ---------------------------------------------------

v=$(plutil -extract CFBundleShortVersionString raw -o - "$top/$in/Info.plist" 2> /dev/null) || v=
c=$(plutil -extract SourceCommit raw -o - "$top/$in/Info.plist" 2> /dev/null) || c=
[ -n "$v" ] && [ "$v" = "${version:-$v}" ] || bad "the app's version is '$v', not '$version'"
case $c in *[!0-9a-f]* | '') bad "the app names no source commit" ;; esac
[ "${#c}" -eq 40 ] && [ "$c" = "${commit:-$c}" ] || bad "the app's source commit is not the one of the image"
grep -qF -e "$name $v" "$top/Read me first.txt" 2> /dev/null || bad "the read-me does not name version '$v'"
grep -qF -e "$c" "$top/Read me first.txt" 2> /dev/null && [ -n "$c" ] || bad "the read-me does not name the app's source commit"
m=$(plutil -extract LSMinimumSystemVersion raw -o - "$top/$in/Info.plist" 2> /dev/null) || m=
[ -n "$m" ] && grep -qF -e "built for macOS ${m%.0} or later" "$top/Read me first.txt" 2> /dev/null ||
	bad "the read-me does not name the app's oldest macOS, '$m'"
tr '\0' '\n' < "$top/$in/MacOS/quake2" 2> /dev/null | grep -a -qE -e "(^|[^0-9.])${v//./[.]}\$" || bad "the program does not hold the version '$v'"

[ "$hosted" = 0 ] || echo "$me: when the host name is also a word in these files, such as Mac in \"Macs\", it is always found:" \
	"give this Mac another host name (hostname -s shows it) and make the image again" >&2
[ "$fails" = 0 ] || { echo "$me: refused" >&2; exit 1; }
echo "$me: ok ($n files; version $v, commit $c)" && _ok=1
