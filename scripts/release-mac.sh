#!/bin/bash
# Makes the Mac download: one disk image with the app, the licences and a
# short read-me (TASK395, docs/runbook/TASK395.md; doc/070_packaging.md,
# "Making a release"). It publishes nothing: with --draft it makes a draft
# release on GitHub, which only the owner publishes, and without it it prints
# the command.
#
# Usage: scripts/release-mac.sh [--test] [--draft] FOLDER
#   FOLDER   where the image and the text of the release go; not in the checkout
#   --test   also for a commit that scripts/release-tag.sh does not accept.
#            The image has TEST and the commit in its name, and its read-me
#            says so. Not together with --draft
#   --draft  makes the draft. The tag v<version> must be on origin, on this commit
#
# It works on the commit that is checked out, in a clean checkout, and only
# when scripts/release-tag.sh accepts that commit. It builds from git's own
# copy of the commit (git archive) in a folder below $TMPDIR, so nothing in the
# checkout is written, and removes that folder at the end, after a failure
# and after Ctrl-C too. FOLDER gets the image as the last thing, whole. After
# Ctrl-C it says what there is: no image, the image in FOLDER, or perhaps a draft.
#
# Signing. Without an identity the app is signed ad hoc, inside out. With
# both of these variables it is signed with a Developer ID, notarized by
# Apple and stapled, and so is the image:
#   RELEASE_MAC_IDENTITY  the name of the identity in the keychain
#   RELEASE_MAC_NOTARY    the keychain profile of "notarytool store-credentials"
# Neither value is stored or printed. When macOS asks for the key, choose
# "Allow", never "Always Allow". This way has not been run yet: there is no
# Developer ID. tests/check-release-mac.sh holds its order with stand-ins.
#
# Making the image has a limit of two minutes and is tried twice, because macOS's
# newfs_hfs sometimes stands still for ever (FIX546, docs/runbook/FIX546.md).
#
# Needs only macOS and Xcode's command line tools; gh, logged in, for
# release-tag.sh and --draft.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
me=release-mac
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GH_HOST CDPATH
name='Portmanbeau Quake II'
home=https://github.com/BeauBender/quake2
identity=${RELEASE_MAC_IDENTITY:-} profile=${RELEASE_MAC_NOTARY:-}
unset RELEASE_MAC_IDENTITY RELEASE_MAC_NOTARY
usage() { echo "usage: scripts/release-mac.sh [--test] [--draft] FOLDER" >&2; exit 2; }

test=0 draft=0
while :; do
	case ${1:-} in
	--test) test=1; shift ;;
	--draft) draft=1; shift ;;
	-*) usage ;;
	*) break ;;
	esac
done
[ $# -eq 1 ] && [ -n "$1" ] || usage

work='' part='' placing=0 drafting=0
# leftovers: ends what an hdiutil that was ended leaves. newfs_hfs and a helper
# of macOS put themselves into groups of their own, which the supervisor names
# ("escaped") and does not end; a disk of the image may still be attached
leftovers()
{
	local n p left=
	[ -s "${work:?}/events" ] || return 0
	for n in newfs_hfs diskimage; do
		for p in $(sed -n 's/^escaped pid=//p' "${work:?}/events"); do
			[ "$(ps -o ucomm= -p "$p" | cut -c 1-9)" != "$n" ] ||
				kill -KILL "$p" 2> /dev/null # bounded-run: allowed: ends newfs_hfs and the helper of its own hdiutil, which are in groups of their own
		done
		sv_run --timeout 60 --name hdiutil -- hdiutil info > "${work:?}/disks" 2> /dev/null && left=
		for p in $(awk -v w="/$(basename "${work:?}")/" '/^=/ { m = 0 } /^image-path/ { m = index($0, w) } m && /^\/dev\/disk/ { print $1; m = 0 }' "${work:?}/disks"); do
			sv_run --timeout 60 --name hdiutil -- hdiutil detach -quiet -force "$p" || left="$left $p"
		done
	done
	[ -z "$left" ] || echo "$me: cannot detach$left" >&3
	rm -f "${work:?}/events"
}
cleanup()
{
	trap : HUP INT TERM
	[ -z "$work" ] || { sv_stop; leftovers; }
	# a second Ctrl-C is ignored in a shell of its own: bash 3.2 complains when
	# a trap is set to nothing while its signal is still being handled
	(
		trap '' HUP INT TERM
		# the text without its image would make the next run refuse
		[ "$placing" = 0 ] || [ -e "${out:?}/$base.dmg" ] || rm -f "${out:?}/$base.txt"
		[ -z "$work" ] || rm -rf "${work:?}"
		[ -z "$part" ] || rm -f "${part:?}"
	)
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
# the image is in the folder from the moment that its name is there. It speaks on
# descriptor 3: a signal can come while step has the output in its log
exec 3>&2
stopped()
{
	local what="no image was made"
	[ "$placing" = 0 ] || [ ! -e "$out/$base.dmg" ] || what="the image is in $out"
	[ "$drafting" = 0 ] || what="$what; a draft release may be on GitHub: look there"
	echo "$me: stopped; $what" >&3
	exit 1
}
trap stopped HUP INT TERM
refuse() { echo "$me: refused: $*" >&2; exit 1; }

[ "$(uname -s)" = Darwin ] || refuse "this makes a Mac app, and needs a Mac"
[ "$test$draft" != 11 ] || refuse "a test build is never a draft release"
[ -d "$1" ] || refuse "there is no folder $1"
out=$(cd "$1" && pwd -P) || exit 1
cd "$(dirname "$0")/.." || exit 1
top=$(pwd -P)
case $out/ in "$top"/*) refuse "the folder is in the checkout, which stays as it is" ;; esac
if [ -n "$identity" ]; then
	[ -n "$profile" ] || refuse "RELEASE_MAC_IDENTITY is set and RELEASE_MAC_NOTARY is not"
	[ "$identity" != - ] || refuse "RELEASE_MAC_IDENTITY names no identity; leave it out to sign ad hoc"
elif [ -n "$profile" ]; then
	refuse "RELEASE_MAC_NOTARY is set and RELEASE_MAC_IDENTITY is not"
fi
for tool in cc codesign ditto git hdiutil make otool plutil shasum xcrun; do
	command -v "$tool" > /dev/null 2>&1 || refuse "$tool is not there"
done

. scripts/lib/supervise.sh
SV_BIN=$(sv_path) || refuse "there is no process supervisor"

# ---- the commit -----------------------------------------------------------

[ "$(git rev-parse --show-toplevel 2> /dev/null)" = "$top" ] || refuse "this is no git checkout"
sha=$(git rev-parse --verify HEAD) || exit 1
dirty=$(git status --porcelain) || exit 1
[ -z "$dirty" ] || refuse "the checkout is not clean (git status)"
version=$(git show "$sha:src/common/header/common.h" | sed -n 's/^#define APPVERSION "\([0-9][0-9.]*\)"$/\1/p')
[ -n "$version" ] || refuse "no APPVERSION in src/common/header/common.h"
tag=v$version
if [ "$test" = 0 ]; then
	# release-tag.sh refuses a tag that exists, and here the tag may be made
	# already: so it is asked about the commit, under a name that is no tag
	bash scripts/release-tag.sh "mac-image-$sha" "$sha" > /dev/null ||
		refuse "scripts/release-tag.sh does not accept $sha (--test makes a test build)"
	base=Portmanbeau-Quake-II-$version
	title="$name $version"
else
	base=Portmanbeau-Quake-II-$version-TEST-$(printf '%.12s' "$sha")
	title="$name $version TEST"
fi
if [ "$draft" = 1 ]; then
	GH_REPO=$(git remote get-url origin) || refuse "this clone has no remote origin"
	export GH_REPO
	at=$(git ls-remote origin "refs/tags/$tag" "refs/tags/$tag^{}") || refuse "the tags of origin cannot be read"
	at=$(printf '%s\n' "$at" | tail -n 1)
	[ "${at%%[!0-9a-f]*}" = "$sha" ] || refuse "origin has no tag $tag on $sha (doc/070_packaging.md)"
fi
for f in "$out/$base.dmg" "$out/$base.txt"; do
	[ ! -e "$f" ] || refuse "$f is there already"
done

# ---- the build ------------------------------------------------------------

work=$(mktemp -d "${TMPDIR:-/tmp}/release-mac.XXXXXX") || exit 1

# step WHAT COMMAND...: runs it, and stops with its last lines when it fails.
# What a tool says can hold the identity or the profile, which are withheld
step()
{
	local what=$1 said
	shift
	echo "$me: $what"
	"$@" > "$work/log" 2>&1 < /dev/null && return 0
	said=$(tail -n 20 "$work/log")
	[ -z "$identity" ] || said=${said//"$identity"/(identity)}
	[ -z "$profile" ] || said=${said//"$profile"/(profile)}
	printf '%s\n%s: failed: %s; no image was made\n' "$said" "$me" "$what" >&2
	exit 1
}

tree=$work/tree
unpack() { mkdir "$tree" && git archive -o "$work/tree.tar" "$sha" && tar -xf "$work/tree.tar" -C "$tree"; }
# an environment of its own: no flag or setting of the caller gets in
build()
{
	env -i PATH=/usr/bin:/bin:/usr/sbin:/sbin HOME="$HOME" TMPDIR="$work" LC_ALL=C \
		${DEVELOPER_DIR:+"DEVELOPER_DIR=$DEVELOPER_DIR"} \
		make -C "$tree" -j"$(sysctl -n hw.ncpu)" macos-app
}
step "unpacking $sha" unpack
step "building the app" build
built="$tree/build/release/$name.app"
[ -d "$built" ] || refuse "the build made no $name.app"
img=$work/image
app="$img/$name.app"
mkdir "$img" && cp -R "$built" "$app" || exit 1

# Contents/MacOS is for signed programs, and codesign refuses the shader
# library there. The renderer opens it beside itself: there a link stays
mv "$app/Contents/MacOS/ref_metal.metallib" "$app/Contents/Resources/ref_metal.metallib" &&
	ln -s ../Resources/ref_metal.metallib "$app/Contents/MacOS/ref_metal.metallib" ||
	refuse "the app has no shader library"
plutil -insert SourceCommit -string "$sha" "$app/Contents/Info.plist" || exit 1
# the oldest macOS of the app (MACOS_MIN of the Makefile), "14" for 14.0
oldest=$(plutil -extract LSMinimumSystemVersion raw -o - "$app/Contents/Info.plist") && [ -n "$oldest" ] || refuse "the app names no oldest macOS"
oldest=${oldest%.0}

# ---- the texts ------------------------------------------------------------

# notices: what LICENSE does not say of the parts that are built in. The
# compiler's own lists (*.d) name each file that was read
notices()
{
	local f v=third_party/SDL3/src/video
	cat <<-END
	LICENSE.txt has the licence of the game and of the parts that are built into
	it. This file adds the notices of single files inside SDL 3.

	stb_image ($v/stb_image.h):

	END
	sed -n '/^ALTERNATIVE A - MIT License/,/^SOFTWARE\./p' "$tree/$v/stb_image.h"
	printf '\nSDL_gfx (%s/SDL_rotate.c):\n\n' "$v"
	sed -n '/^Copyright (C) 2001/,/^Andreas Schiffler --/p' "$tree/$v/SDL_rotate.c"
	printf '\nThe headers of OpenGL ES and EGL by the Khronos Group (%s/khronos):\n\n' "$v"
	sed -n '/^\*\* Copyright (c)/,/^\*\* MATERIALS OR/s/^\*\* \{0,1\}//p' "$tree/$v/khronos/KHR/khrplatform.h"
	printf '\nThe header of OpenGL by the Mesa project (include/SDL3/SDL_opengl.h):\n\n'
	sed -n '/^ \* Copyright (C) 1999-2006  Brian Paul/,/^ \* OTHER DEALINGS/s/^ \* \{0,1\}//p' "$tree/third_party/SDL3/include/SDL3/SDL_opengl.h"
	cat <<-END

	The Vulkan headers of the Khronos Group ($v/khronos) have the Apache License 2.0
	(https://www.apache.org/licenses/LICENSE-2.0).

	The files of SDL 3 that were read for this app and name an owner besides or
	in place of Sam Lantinga, as they stand in the source:

	END
	find "$tree/build" -path '*/sdl3/*' -name '*.d' -exec cat {} + | tr ' \\' '\n\n' | grep '^third_party/' | sed -e 's/:$//' \
		-e ':a' -e 's|/\./|/|' -e 's|/[^/.][^/]*/\.\./|/|' -e ta | sort -u > "$work/read"
	while IFS= read -r f; do
		sed -nE '/[Cc]opyright (\([Cc]\) *)?[12][0-9]{3}|[Cc]opyright \([Cc]\) *[A-Z]/{/Sam Lantinga|MojoWorkshop/!{s|^[^A-Za-z]*||;p;};}' "$tree/$f" | sort -u > "$work/own"
		[ ! -s "$work/own" ] || { echo "${f#third_party/SDL3/}"; sed 's/^/    /' "$work/own"; }
	done < "$work/read"
}
first_start()
{
	if [ -n "$identity" ]; then
		cat <<-END
		1. Drag "$name" onto "Applications".
		2. Open it there. macOS asks if you want to open it. Click "Open".
		END
	else
		cat <<-END
		This app is not registered with Apple. So macOS does not open it at first,
		and cannot tell you who made it. Go on only if you got it from
		$home

		1. Drag "$name" onto "Applications".
		2. Open it there. macOS shows a warning and does not open it. Close the
		   warning.
		3. Open System Settings and click "Privacy & Security". Scroll down to
		   "Security" and click "Open Anyway". The button is there for about an
		   hour after step 2.
		4. macOS asks once more. Confirm, and enter your password if it asks.

		You do this once. After that the app opens like any other. Apple describes it
		here: https://support.apple.com/guide/mac-help/mh40616/mac
		END
	fi
}
needs()
{
	cat <<-END
	- A Mac with Apple silicon. The app is built for macOS $oldest or later. The game
	  was run on macOS 27 only, on a Mac with an M6 and on one with an M1 Max. On
	  the M1 Max sound, mouse, keyboard and controller were not tested.
	- The files of Quake II: the free demo, or your own copy. They are not
	  included. How to get them:
	  $home/blob/$sha/doc/020_installation.md#game-data-on-a-mac

	The mission packs The Reckoning and Ground Zero do not work with this download.
	END
}
readme()
{
	echo "$name $version"
	[ "$test" = 0 ] || printf '\nTHIS IS A TEST BUILD. It is not a release.\n'
	cat <<-END

	Quake II for Macs with Apple silicon.

	WHAT YOU NEED

	END
	needs
	cat <<-END

	HOW TO OPEN IT THE FIRST TIME

	END
	first_start
	cat <<-END

	The game then asks for the folder with the files of Quake II. Choose the folder
	that has the folder "baseq2" in it.

	THE KEYS

	W, A, S and D walk, the mouse looks around, its left button shoots, and Space
	jumps. The game of 1997 walked with the arrow keys. To walk with them again,
	choose "options" in the main menu, then "mouse and keys...", "classic Quake II" and
	"apply". If your copy of the game brings other keys to walk with, those stay.

	YOUR SETTINGS AND SAVED GAMES

	They are in a folder that the Finder does not show at first. To open it, choose
	"Go" and "Go to Folder" in the menu bar of the Finder, type this path and press
	Return:

	    ~/Library/Application Support/Portmanbeau

	IF IT DOES NOT START

	END
	[ -n "$identity" ] || cat <<-END
	- macOS does not open it: do steps 2 to 4 above once more.
	END
	cat <<-END
	- It does not find the game's files: the folder that you choose must have the
	  folder "baseq2" in it, and that one the file "pak0.pak".
	- To choose another folder: quit the game, delete the file "datadir.path" in the
	  Portmanbeau folder, and open the game again.
	- To start afresh: quit the game and move the Portmanbeau folder to the desktop.
	  Your settings and saved games go with it. To have them again, quit the game,
	  move the new Portmanbeau folder away, and only then move the old one back.
	  Each of the two folders has its own saved games.
	- The log of the last start is the file "qconsole.log" in the folder "baseq2" of
	  the Portmanbeau folder. Its last lines may say what went wrong.

	HOW TO REMOVE IT

	Move the app to the Trash. The Portmanbeau folder stays until you delete it.

	LICENCE

	The program is free software under the GNU General Public License, version 2.
	The folder "Licences" has the text, and those of the parts built into it. The
	app holds a copy of that folder. There is no warranty.
	This program was built from this source:
	$home/tree/$sha

	The game's files belong to id Software. This project is not affiliated with id
	Software, Bethesda or Microsoft.
	END
}
mkdir "$img/Licences" && cp "$tree/LICENSE" "$img/Licences/LICENSE.txt" &&
	notices > "$img/Licences/Other notices.txt" && cp -R "$img/Licences" "$app/Contents/Resources/Licences" &&
	readme > "$img/Read me first.txt" && ln -s /Applications "$img/Applications" || exit 1
for f in 'Sean Barrett' 'Andreas Schiffler --' '^SOFTWARE\.$' '^MATERIALS OR THE USE' '^OTHER DEALINGS IN THE SOFTWARE\.$' '^src/hidapi/mac/hid.c'; do
	grep -q -e "$f" "$img/Licences/Other notices.txt" || refuse "a notice of SDL is not where it was: $f"
done

# ---- signing: the inner files first, the app last -------------------------

programs=("$app/Contents/MacOS/baseq2/game.dylib" "$app/Contents/MacOS/ref_metal.dylib")
verify_app() { codesign --verify --deep --strict "$app"; }
# notarize FILE: sends it to Apple and waits, an hour at most. notarytool can end
# well on a file that Apple refused, so the status is read
notarize()
{
	xcrun notarytool submit "$1" --keychain-profile "$profile" --wait --timeout 1h --output-format plist > "$work/answer" ||
		{ cat "$work/answer"; return 1; }
	[ "$(plutil -extract status raw -o - "$work/answer")" = Accepted ] || { cat "$work/answer"; return 1; }
}
staple() { xcrun stapler staple "$1" && xcrun stapler validate "$1"; }
if [ -n "$identity" ]; then
	step "signing the libraries" codesign --force --options runtime --timestamp --sign "$identity" "${programs[@]}"
	step "signing the app" codesign --force --options runtime --timestamp \
		--entitlements "$tree/stuff/macos/download.entitlements" --sign "$identity" "$app"
	step "checking the signature" verify_app
	step "packing the app for Apple" ditto -c -k --keepParent "$app" "$work/app.zip"
	step "having the app notarized" notarize "$work/app.zip"
	step "stapling the app" staple "$app"
	step "checking the stapled app" verify_app
else
	step "signing the libraries (ad hoc)" codesign --force --timestamp=none --sign - "${programs[@]}"
	step "signing the app (ad hoc)" codesign --force --timestamp=none \
		--entitlements "$tree/stuff/macos/download.entitlements" --sign - "$app"
	step "checking the signature" verify_app
fi

# ---- the image ------------------------------------------------------------

dmg=$work/$base.dmg limit=120
make_image()
{
	local try
	for try in 1 2; do
		rm -f "${dmg:?}"
		sv_run --timeout "$limit" --name hdiutil --events 9 -- \
			hdiutil create -srcfolder "$img" -volname "$title" -fs HFS+ -format UDZO "$dmg" 9> "$work/events" &&
			{ rm -f "$work/events"; return 0; }
		[ "$SV_STATUS" = 124 ] || return 1
		leftovers
		echo "hdiutil stood still, and was ended after $limit seconds (try $try of 2)"
	done
	return 1
}
step "making the disk image" make_image
if [ -n "$identity" ]; then
	step "signing the image" codesign --timestamp --sign "$identity" "$dmg"
	step "having the image notarized" notarize "$dmg"
	step "stapling the image" staple "$dmg"
	step "checking the signature of the image" codesign --verify --strict "$dmg"
fi
# an opening that is ended may leave the disk attached and not mounted: then leftovers detaches it
echo opening > "$work/events"
step "checking the image" bash "$tree/scripts/release-mac-check.sh" "$dmg" "$version" "$sha"
rm -f "$work/events"
# what the check did not look for
grep '^release-mac-check: note: ' "$work/log"
sum=$(shasum -a 256 "$dmg") && sum=${sum%% *} && [ "${#sum}" -eq 64 ] || exit 1

release_text()
{
	[ "$test" = 0 ] || printf 'THIS IS A TEST BUILD. It is not a release.\n\n'
	cat <<-END
	Quake II for Macs with Apple silicon.

	## What you need

	END
	needs
	cat <<-END

	Download \`$base.dmg\` and open it.

	## How to open it the first time

	END
	first_start
	cat <<-END

	## Source and checksum

	Source commit: [\`$sha\`]($home/tree/$sha)

	SHA-256 of \`$base.dmg\`:

	    $sum

	To compare it, type \`shasum -a 256\` and the path of the file in the Terminal.
	END
}
release_text > "$work/$base.txt" || exit 1

# the image last, and under its own name only when it is whole
part=$out/.$base.part placing=1
cp "$dmg" "$part" && cp "$work/$base.txt" "$out/$base.txt" && mv "$part" "$out/$base.dmg" ||
	refuse "the image cannot be written into the folder"
echo "$me: made $base.dmg"
echo "$me: SHA-256 $sum"
[ "$test" = 0 ] || { echo "$me: a test build: not for a release"; _ok=1; exit 0; }
if [ "$draft" = 1 ]; then
	drafting=1
	gh release create "$tag" --draft --verify-tag --title "$title" --notes-file "$out/$base.txt" "$out/$base.dmg" < /dev/null ||
		{ echo "$me: gh failed; the image is in the folder; a draft release may be on GitHub: look there" >&2; exit 1; }
	echo "$me: made a draft release. Players do not see it until the owner publishes it"
	_ok=1
	exit 0
fi
echo "$me: nothing was published. With --draft, and the tag $tag on origin, it would run:"
echo "gh release create $tag --draft --verify-tag --title '$title' --notes-file $base.txt $base.dmg" && _ok=1
