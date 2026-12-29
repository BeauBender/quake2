#!/bin/bash
# scripts/release-mac.sh and scripts/release-mac-check.sh (TASK395,
# docs/runbook/TASK395.md): the Mac download is made in the right order, and an
# image that a player must not get is refused.
#
# A small game is built in a scratch repository, by the real script with the real
# hdiutil, otool and plutil:
#   - ad hoc: the image passes, the SHA-256 and the commit are in the text of
#     the release, gh is not called; with --draft it is, with --draft only;
#   - with an identity, stand-ins for codesign, notarytool and stapler (which
#     sign ad hoc, so that no keychain is opened): the exact list of the calls,
#     then each call failing in its turn, and an answer of Apple's that is not
#     "Accepted" with exit 0: the script stops there and leaves no image. The
#     identity and the profile, which the stand-ins print, are never shown;
#   - a signal in the middle leaves nothing, one after the image is in the
#     folder leaves the image, and the message says which;
#   - an hdiutil that stands still, with a disk attached and a newfs_hfs in a
#     group of its own, is ended twice, and nothing of it is left (FIX546). The
#     time limit comes from the supervisor's test clock, once the stand-in waits.
#     The same after a signal, and after an opening that fails half way. A
#     process that it started under a name of its own lives on;
#   - every refusal before the build;
#   - the build has an environment of its own, tested with MACOS_MIN (HOME and
#     DEVELOPER_DIR are passed on purpose), and an image or a text that is in
#     the folder already stays as it is.
# No case leaves a file in the checkout or in $TMPDIR. Then the image's
# contents, each time with one fault, each refused for its own reason.
#
# Not here: a real identity, Apple's answer, and the real game, whose image the
# script itself checks each time it makes one.
#
# Only a Mac can make the image: on another system the check fails.
# Usage: tests/check-release-mac.sh
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
me=check-release-mac
cd "$(dirname "$0")/.." || exit 1
[ "$(uname -s)" = Darwin ] || { echo "$me: the image is made on a Mac only" >&2; exit 1; }
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GH_REPO GH_HOST RELEASE_MAC_IDENTITY RELEASE_MAC_NOTARY \
	RELEASE_CHECK_TEST_HOST RELEASE_CHECK_TEST_USER
GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid
GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
export GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
for tool in cc codesign ditto git hdiutil otool plutil xattr; do
	command -v "$tool" > /dev/null 2>&1 || { echo "$me: $tool not found: a missing tool is a failure" >&2; exit 1; }
done
disk() { sv_run --timeout 120 --name hdiutil -- /usr/bin/hdiutil "$@"; }
T=$(mktemp -d "${TMPDIR:-/tmp}/check-release-mac.XXXXXX") || exit 1
T=$(cd "$T" && pwd -P) || exit 1
# from here on it reads only what tests/ci-map.txt lists for it
. tests/lib/listed.sh
listed "$me.sh" "$T/listed" && cd "$T/listed" || { rm -rf "${T:?}"; exit 1; }
. scripts/lib/supervise.sh
SV_BIN=$(sv_path) || { echo "$me: no process supervisor" >&2; rm -rf "${T:?}"; exit 1; }
# a name of its own: release-mac.sh sets SV_BIN, to the supervisor with the test clock in one case
limiter=$SV_BIN
# every case has a TMPDIR of the check's own, which is empty at the end
mkdir "$T/outer" || { rm -rf "${T:?}"; exit 1; }
TMPDIR=$T/outer
export T TMPDIR limiter
mounted=0
# attached: the disks whose image is in $T, one a line
attached() { disk info 2> /dev/null | awk -v w="${T:?}/" '/^=/ { m = 0 } /^image-path/ { m = index($0, w) } m && /^\/dev\/disk/ { print $1; m = 0 }'; }
cleanup()
{
	local p
	sv_stop
	[ "$mounted" = 0 ] || disk detach -quiet "${T:?}/mnt" || disk detach -quiet -force "${T:?}/mnt" || return
	# what a case left, if it failed. The newfs_hfs of the hdiutil that stands
	# still ends when the folder is gone
	for p in $(attached); do
		disk detach -quiet -force "$p"
	done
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

# ---- the scratch repository -----------------------------------------------

R=$T/repo
mkdir -p "$R/scripts/lib" "$R/src/common/header" "$R/stuff/macos" "$T/bin" "$T/tmp" "$T/out" "$T/mnt" || exit 1
cp scripts/release-mac.sh scripts/release-mac-check.sh "$R/scripts/" &&
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$R/scripts/lib/" && cp LICENSE "$R/" && cp src/common/header/common.h "$R/src/common/header/" &&
	cp stuff/macos/download.entitlements stuff/macos/Info.plist.in "$R/stuff/macos/" || exit 1
for f in src/video/stb_image.h src/video/SDL_rotate.c src/video/khronos/KHR/khrplatform.h include/SDL3/SDL_opengl.h src/hidapi/mac/hid.c; do
	mkdir -p "$R/third_party/SDL3/${f%/*}" && cp "third_party/SDL3/$f" "$R/third_party/SDL3/$f" || exit 1
done
version=$(sed -n 's/^#define APPVERSION "\(.*\)"$/\1/p' src/common/header/common.h)
printf '#!/bin/sh\necho "$*" >> "$T/tag.log"\n[ ! -e "$T/no-tag" ]\n' > "$R/scripts/release-tag.sh"
printf '#include "common/header/version.h"\nconst char *volatile v = V;\nint main(void) { return v[0] == 0; }\n' > "$R/src/main.c"
printf 'int part(void);\nint part(void) { return 1; }\n' > "$R/src/part.c"
printf '#define V "%s"\n' "$version" > "$R/src/common/header/version.h"
cat > "$R/Makefile" <<'END'
MACOS_MIN ?= 13.1
A = build/release/Portmanbeau Quake II.app/Contents
macos-app:
	mkdir -p '$(A)/MacOS/baseq2' '$(A)/Resources' build/x/sdl3
	cc -Isrc -o '$(A)/MacOS/quake2' src/main.c
	cc -dynamiclib -install_name build/ref_metal.dylib -o '$(A)/MacOS/ref_metal.dylib' src/part.c
	cc -dynamiclib -install_name build/game.dylib -o '$(A)/MacOS/baseq2/game.dylib' src/part.c
	echo MTLB > '$(A)/MacOS/ref_metal.metallib'
	echo icns > '$(A)/Resources/AppIcon.icns'
	sed -e 's/@BUNDLE_ID@/org.example.t/' -e 's/@MIN_OS@/$(MACOS_MIN)/' -e "s/@VERSION@/$$(sed -n 's/^#define V "\(.*\)"/\1/p' src/common/header/version.h)/" \
		stuff/macos/Info.plist.in > '$(A)/Info.plist'
	echo 'a.o: third_party/SDL3/src/video/../video/stb_image.h third_party/SDL3/src/hidapi/mac/hid.c' > build/x/sdl3/a.d
END
printf 'build/\n' > "$R/.gitignore"
git init -q --bare "$T/origin" && git -C "$T/origin" config maintenance.auto false || exit 1
git init -q "$R" && git -C "$R" config maintenance.auto false || exit 1
git -C "$R" add -A && git -C "$R" commit -qm 1 && git -C "$R" remote add origin "$T/origin" || exit 1
sha=$(git -C "$R" rev-parse HEAD)

# the stand-ins. Each call is one line of calls.log, and the call number $FAIL
# fails and says all of its arguments, as a real tool may
cat > "$T/bin/call" <<'END'
#!/bin/bash
# call NAME ARGUMENT...
n=$1
shift
for a; do last=$a; done
line="$n ${last##*/}"
echo "$line" >> "$T/calls.log"
echo "$*"
[ "$(grep -c . "$T/calls.log")" != "${FAIL:-0}" ]
END
cat > "$T/bin/codesign" <<'END'
#!/bin/bash
case " $* " in
*" -d "*) exec /usr/bin/codesign "$@" ;;
*" --verify "*) call verify "$@" || exit 1; case ${FAKE:-}:$* in 1:*.dmg) exit 0 ;; esac; exec /usr/bin/codesign "$@" ;;
*" --sign - "*) n=adhoc ;;
*" --entitlements "*) n=sign-entitled ;;
*) n=sign ;;
esac
case $n: in sign*) case " $* " in *.dmg\ ) ;; *" --options runtime "*) ;; *) n=$n-without-runtime ;; esac
	case " $* " in *" --timestamp "*) ;; *) n=$n-without-timestamp ;; esac ;; esac
[ -z "${SIGNAL:-}" ] || kill "-$SIGNAL" "$PPID"
call "$n" "$@" || exit 1
case ${FAKE:-}:$* in 1:*.dmg) exit 0 ;; esac
files=() own=() before=
for a; do
	[ "$before" != --entitlements ] || own=(--entitlements "$a")
	before=$a
	case $a in "$T"/*.app | "$T"/*.dylib | "$T"/*.dmg) files+=("$a") ;; esac
done
exec /usr/bin/codesign --force --timestamp=none "${own[@]}" --sign - "${files[@]}"
END
cat > "$T/bin/xcrun" <<'END'
#!/bin/bash
case $1:$2 in
notarytool:submit)
	case " $* " in *" --wait --timeout 1h "*) ;; *) echo "no bound"; exit 1 ;; esac
	call notarize "$@" "${3}" >&2 || exit 1
	s=Accepted
	[ "$(grep -c . "$T/calls.log")" != "${REFUSE:-0}" ] || s=Invalid
	echo "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>status</key><string>$s</string></dict></plist>" ;;
stapler:*) call "$2" "$@" ;;
*) echo "xcrun: unexpected: $*" >&2; exit 1 ;;
esac
END
printf '#!/bin/sh\necho "$*" >> "$T/gh.log"\n[ "${AT:-}" != gh ] || kill -TERM "$PPID"\n' > "$T/bin/gh"
# a signal just before or just after the image gets its name in the folder
cat > "$T/bin/mv" <<'END'
#!/bin/bash
for a; do last=$a; done
case ${AT:-}:$last in
before:"$T/out/"*.dmg) kill -TERM "$PPID"; exit 1 ;;
after:"$T/out/"*.dmg) /bin/mv "$@" && kill -TERM "$PPID"; exit ;;
esac
exec /bin/mv "$@"
END
# an image is slow to make: with FAKE=1 it is an empty file, with FAKE=2 it cannot be made,
# with FAKE=3 it is the first good one. AT: a signal while an image is attached,
# before it is there or after; stuck: and no detach works.
# failed: it opens the image and fails; half: it fails with the disk attached and nothing
# mounted; held: and no detach works. FAKE=still: it
# attaches a disk, starts newfs_hfs, tells the test clock that the time is over (AT=term: sends a
# signal in its place), and waits for ever
cat > "$T/bin/hdiutil" <<'END'
#!/bin/bash
# the real one, with a limit of its own: the script's comes from the test clock in the case FAKE=still
real() { "$limiter" --timeout 110 --name hdiutil -- /usr/bin/hdiutil "$@" 3>&-; }
# the script is the parent of the supervisor
script() { ps -o ppid= -p "$PPID" | tr -d ' '; }
case $1:${AT:-} in
attach:not-there) kill -TERM "$(script)"; exit 1 ;;
attach:there | attach:stuck) real "$@"; kill -TERM "$(script)"; exit 0 ;;
attach:failed) real "$@"; exit 1 ;;
attach:half | attach:held) for a; do last=$a; done; real attach -quiet -nomount "$last"; exit 1 ;;
detach:stuck | detach:held) exit 1 ;;
esac
if [ "$1:${FAKE:-}" = create:still ]; then
	for a; do last=$a; done
	cp "$T/good.dmg" "$last"
	# no pipe: what an attach that was ended leaves could hold it open
	real attach -nomount "$last" < /dev/null > "$T/still.out"
	awk '/^\/dev\/disk/ && !n++ { print $1 }' "$T/still.out" >> "$T/still.disks"
	# and the same program under a name that is not the image step's to end
	for n in newfs_hfs bystander; do
		"$T/$n" > "$T/still.up" 3>&- &
		read -r p < "$T/still.up"
		echo "$p" >> "$T/$n.pids"
	done
	if [ "${AT:-}" = term ]; then kill -TERM "$(script)"; else printf D > "$T/clock"; fi
	read -r _ <> "$T/never"
fi
if [ "$1:${FAKE:-}" = create:3 ]; then
	for a; do last=$a; done
	exec cp "$T/good.dmg" "$last"
fi
[ "$1:${FAKE:-}" != create:2 ] || { echo "hdiutil: create failed"; exit 1; }
[ "$1:${FAKE:-}" = create:1 ] || { real "$@"; exit; }
for a; do last=$a; done
: > "$last"
END
chmod +x "$T/bin/"* || exit 1
PATH=$T/bin:$PATH
export PATH
id='Developer ID Application: Zzq Synthetic (ZZQTEAM000)' keep=zzq-profile

# run ARGUMENT...: the script, with its exit in $rc and what it says in $said.
# Afterwards nothing may be left but the image and its text
run()
{
	cases=$((cases + 1)) rc=0
	rm -f "$T/calls.log" "$T/gh.log" "$T/tag.log"
	[ "${KEEP:-0}" = 1 ] || rm -f "$T/out/"*
	: > "$T/calls.log"
	said=$(cd / && TMPDIR=$T/tmp bash "$R/scripts/release-mac.sh" "$@" 2>&1) || rc=$?
	[ -z "$(ls -A "$T/tmp")" ] || { bad "case $*: a file is left in TMPDIR"; rm -rf "${T:?}/tmp" && mkdir "$T/tmp"; }
	[ -z "$(git -C "$R" status --porcelain --ignored)" ] || [ "${DIRTY:-0}" = 1 ] || bad "case $*: the checkout was changed"
	case $said in *"$id"* | *"$keep"*) bad "case $*: the identity or the profile was shown" ;; esac
}
# no NAME TEXT ARGUMENT...: refused with TEXT and no image
no()
{
	local name=$1 want=$2
	shift 2
	run "$@"
	[ "$rc" != 0 ] || bad "$name: accepted"
	case $said in *"$want"*) ;; *) bad "$name: refused, but not for '$want': $said" ;; esac
	[ -z "$(ls -A "$T/out")" ] || bad "$name: a file is left in the folder"
}

# ---- ad hoc ---------------------------------------------------------------

file=Portmanbeau-Quake-II-$version
# the 12.0 of the caller's shell must not get into the build, whose Makefile says 13.1
MACOS_MIN=12.0 run "$T/out"
[ "$rc" = 0 ] || { bad "a good commit: $said"; exit 1; }
[ "$(cat "$T/tag.log")" = "mac-image-$sha $sha" ] || bad "release-tag.sh was asked about something else"
[ ! -e "$T/gh.log" ] || bad "gh was called without --draft"
sum=$(shasum -a 256 "$T/out/$file.dmg") && sum=${sum%% *}
for t in "$sha" "    $sum" "Open Anyway"; do
	grep -qF -e "$t" "$T/out/$file.txt" || bad "the text of the release does not say $t"
done
cp "$T/out/$file.dmg" "$T/good.dmg" || exit 1
printf '%s\n' "adhoc ref_metal.dylib" "adhoc Portmanbeau Quake II.app" "verify Portmanbeau Quake II.app" "verify Portmanbeau Quake II.app" |
	cmp -s - "$T/calls.log" || bad "ad hoc, the calls are: $(cat "$T/calls.log")"
disk attach -quiet -nobrowse -readonly -noautoopen -mountpoint "$T/mnt" "$T/out/$file.dmg" || { bad "the image does not open"; exit 1; }
mounted=1
mkdir "$T/good" && for f in "Portmanbeau Quake II.app" Applications Licences "Read me first.txt"; do cp -R "$T/mnt/$f" "$T/good/" || exit 1; done
disk detach -quiet "$T/mnt" && mounted=0 || exit 1

for f in "$T/good/Read me first.txt" "$T/out/$file.txt"; do
	grep -qF "built for macOS 13.1 or later" "$f" || bad "${f##*/} does not name the oldest macOS of the build, or a variable of the caller got into it"
done
for t in '^Copyright (C) 1999-2006  Brian Paul ' '^Permission is hereby granted, free of charge, to any person obtaining a$' '^OTHER DEALINGS IN THE SOFTWARE\.$'; do
	grep -q -e "$t" "$T/good/Licences/Other notices.txt" || bad "Other notices.txt has no line $t of SDL_opengl.h"
done
for t in '~/Library/Application Support/Portmanbeau' qconsole.log datadir.path; do
	grep -qF -e "$t" "$T/good/Read me first.txt" || bad "the read-me does not name $t"
done

FAKE=3 RELEASE_CHECK_TEST_USER=zz run --test "$T/out"
case $said in *"note: the account name is shorter than three characters, and was not looked for"*) ;; *) bad "a short name is skipped without a word: $said" ;; esac
[ "$rc" = 0 ] && [ -f "$T/out/$file-TEST-$(printf '%.12s' "$sha").dmg" ] || bad "--test made no image with TEST in its name: $said"
[ ! -e "$T/tag.log" ] || bad "--test asked release-tag.sh"
grep -q 'TEST BUILD' "$T/out/"*.txt || bad "the text of a test build does not say so"

# ---- refused before the build ---------------------------------------------

for f in "$file.dmg" "$file.txt"; do
	rm -f "$T/out/"*
	echo mine > "$T/out/$f"
	KEEP=1 FAKE=3 run "$T/out"
	[ "$rc" != 0 ] && [ "$(ls -A "$T/out")" = "$f" ] && [ "$(cat "$T/out/$f")" = mine ] || bad "$f was there already, and was written over"
	case $said in *"$f is there already"*) ;; *) bad "$f was there already: $said" ;; esac
done

: > "$T/no-tag"
no no-nightly "release-tag.sh does not accept $sha" "$T/out"
rm "$T/no-tag"
echo x > "$R/new"
DIRTY=1 no dirty "the checkout is not clean" "$T/out"
rm "$R/new"
no inside "the folder is in the checkout" "$R/src"
no test-draft "a test build is never a draft" --test --draft "$T/out"
no draft-no-tag "origin has no tag v$version" --draft "$T/out"
RELEASE_MAC_IDENTITY=$id no no-profile "RELEASE_MAC_NOTARY is not" "$T/out"
RELEASE_MAC_NOTARY=$keep no no-identity "RELEASE_MAC_IDENTITY is not" "$T/out"

# ---- the draft ------------------------------------------------------------

other=$(git -C "$R" commit-tree -m other "$sha^{tree}")
git -C "$R" push -q origin "$other:refs/tags/v$version" || exit 1
no draft-other-commit "origin has no tag v$version on $sha" --draft "$T/out"
git -C "$R" tag -a -m t "v$version" "$sha" && git -C "$R" push -qf origin "refs/tags/v$version" || exit 1
FAKE=3 run --draft "$T/out"
[ "$rc" = 0 ] || bad "--draft: $said"
case "$(cat "$T/gh.log" 2> /dev/null)" in
"release create v$version --draft --verify-tag "*"$file.txt $T/out/$file.dmg") ;;
*) bad "--draft ran gh with: $(cat "$T/gh.log" 2> /dev/null)" ;;
esac

# ---- a signal at the end --------------------------------------------------

AT=before FAKE=3 no "a stop before the image is in the folder" "stopped; no image was made" "$T/out"
# whole TEXT: after a signal the image and its text are there, and the message is TEXT
whole()
{
	[ "$rc" = 1 ] || bad "$1: exit $rc"
	[ "$(printf '%s\n' "$said" | tail -n 1)" = "release-mac: stopped; $1" ] || bad "a stop at the end says: $said"
	[ "$(ls -A "$T/out")" = "$file.dmg
$file.txt" ] || bad "$1: the folder has $(ls -A "$T/out")"
}
AT=after FAKE=3 run "$T/out"
whole "the image is in $T/out"
AT=gh FAKE=3 run --draft "$T/out"
whole "the image is in $T/out; a draft release may be on GitHub: look there"

# ---- with an identity -----------------------------------------------------

export RELEASE_MAC_IDENTITY=$id RELEASE_MAC_NOTARY=$keep
a="Portmanbeau Quake II.app"
printf '%s\n' "sign ref_metal.dylib" "sign-entitled $a" "verify $a" "notarize app.zip" "staple $a" "validate $a" "verify $a" \
	"sign $file.dmg" "notarize $file.dmg" "staple $file.dmg" "validate $file.dmg" "verify $file.dmg" "verify $a" > "$T/want"
run "$T/out"
[ "$rc" = 0 ] || bad "with an identity: $said"
cmp -s "$T/want" "$T/calls.log" || bad "with an identity, the calls are: $(cat "$T/calls.log")"
! cat "$T/out/$file.txt" "$T/out/$file.dmg" | grep -a -qF -e "$id" -e "$keep" || bad "the identity or the profile is in a file"
! grep -q "Open Anyway" "$T/out/$file.txt" || bad "the text of a notarized image names Open Anyway"
total=$(grep -c . "$T/want")
i=1
# the last call is that of release-mac-check.sh, whose failure has a case below
while [ "$i" -lt "$total" ]; do
	FAKE=1 FAIL=$i no "call $i of $total fails" "no image was made" "$T/out"
	[ "$(grep -c . "$T/calls.log")" = "$i" ] || bad "call $i failed, and the script went on"
	i=$((i + 1))
done
for i in $(grep -n '^notarize' "$T/want" | sed 's/:.*//'); do
	FAKE=1 REFUSE=$i no "Apple refuses at call $i" "notarized; no image was made" "$T/out"
	[ "$(grep -c . "$T/calls.log")" = "$i" ] || bad "Apple refused at call $i, and the script went on"
done
unset RELEASE_MAC_IDENTITY RELEASE_MAC_NOTARY
FAKE=2 no "no image can be made" "failed: making the disk image; no image was made" "$T/out"
FAKE=1 no "the image is damaged" "failed: checking the image; no image was made" "$T/out"

# hdiutil stands still. newfs_hfs is in a session of its own, as macOS's is
cat > "$T/newfs.c" <<'END'
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
int main(int n, char **v)
{
	if (n != 1) return 2;
	setsid();
	signal(SIGHUP, SIG_IGN);
	for (int i = 3; i < 64; i++) close(i);
	printf("%d\n", (int)getpid());
	fclose(stdout);
	/* until the check has removed its folder: none is left after a check that failed */
	while (access(v[0], F_OK) == 0) poll(0, 0, 1000);
	return 0;
}
END
cc -o "$T/newfs_hfs" "$T/newfs.c" && cp "$T/newfs_hfs" "$T/bystander" && mkfifo "$T/clock" "$T/never" "$T/still.up" || exit 1
sv=$(SUPERVISE_CACHE=$T/cache sv_path) && cc -DSUPERVISE_TEST -o "$sv" scripts/lib/supervise.c || exit 1
exec 7<> "$T/clock"
SUPERVISE_CACHE=$T/cache SUPERVISE_TEST_CLOCK_FD=7 FAKE=still no "hdiutil stands still" "failed: making the disk image; no image was made" "$T/out"
exec 7>&-
case $said in *"ended after 120 seconds (try 1 of 2)"*"ended after 120 seconds (try 2 of 2)"*) ;; *) bad "hdiutil stands still: $said" ;; esac
# gone TRIES NEW: the stand-in ran TRIES times by now, and nothing of it is left
# but the NEW bystanders, which the script must not end: the case does
gone()
{
	local p alive=0
	[ "$(grep -c . "$T/newfs_hfs.pids")" = "$1" ] && [ "$(grep -c '^/dev/disk' "$T/still.disks")" = "$1" ] || bad "hdiutil stands still: the stand-in did not run $1 times"
	for p in $(cat "$T/newfs_hfs.pids" "$T/bystander.pids"); do
		case $(ps -o ucomm= -p "$p") in
		newfs_hfs*) bad "hdiutil stands still: newfs_hfs is left" ;;
		bystander*) alive=$((alive + 1)); kill -KILL "$p" ;;
		esac
	done
	: > "$T/bystander.pids"
	[ "$alive" = "$2" ] || bad "hdiutil stands still: a process with another name was ended, $alive of $2 live"
	[ -z "$(attached)" ] || bad "hdiutil stands still: a disk is left"
}
gone 2 2
AT=term FAKE=still no "a stop while hdiutil stands still" "stopped; no image was made" "$T/out"
gone 3 1
AT=half FAKE=3 no "an opening that ends half way" "failed: checking the image; no image was made" "$T/out"
[ -z "$(attached)" ] || bad "an opening that ends half way: a disk is left"
AT=held FAKE=3 no "a disk that stays" "release-mac: cannot detach /dev/disk" "$T/out"
p=$(attached)
[ -n "$p" ] && disk detach -quiet -force "$p" || bad "a disk that stays: there was none"

# a signal while the app is signed. A caller can have SIGINT ignored, and then no script can catch it
skipped=
for s in TERM INT; do
	if bash -c "trap 'exit 0' $s; kill -$s \$\$; exit 1"; then
		SIGNAL=$s no "a SIG$s" "stopped; no image was made" "$T/out"
	else
		skipped=" (SIG$s is ignored here: not tried)"
	fi
done

# a signal while the image is attached to be checked, and an attach that fails after it opened the image
for i in not-there there stuck failed; do
	cases=$((cases + 1)) rc=0
	said=$(AT=$i TMPDIR=$T/tmp bash scripts/release-mac-check.sh "$T/good.dmg" 2>&1) || rc=$?
	[ "$rc" = 1 ] || bad "a stop, image $i: exit $rc: $said"
	left=$(ls -A "$T/tmp")
	if [ "$i" = stuck ]; then
		case $said in *"cannot detach "*) ;; *) bad "a stop, image $i: $said" ;; esac
		[ -d "$T/tmp/$left/mnt/$a" ] || bad "a stop, image $i: the folder was removed under the image"
		disk detach -quiet "$T/tmp/$left/mnt" || { bad "cannot detach the image of the case"; exit 1; }
		rm -rf "${T:?}/tmp" && mkdir "$T/tmp"
	else
		case $i:$said in failed:*"cannot be opened as a disk image"* | not-there:* | there:*) ;; *) bad "a stop, image $i: $said" ;; esac
		for p in $(attached); do
			bad "a stop, image $i: a disk is left"
			disk detach -quiet -force "$p"
		done
		[ -z "$left" ] || { bad "a stop, image $i: a folder is left in TMPDIR"; rm -rf "${T:?}/tmp" && mkdir "$T/tmp"; }
	fi
done

# ---- a bad image ----------------------------------------------------------

in="$a/Contents"
# the contents in $T/case, changed by the case, signed again when S is 1
fresh() { rm -rf "${T:?}/case" && cp -R "$T/good" "$T/case"; }
sign_again() { /usr/bin/codesign --force --timestamp=none --preserve-metadata=entitlements --sign - "$T/case/$in/MacOS/baseq2/game.dylib" "$T/case/$a" 2> "$T/err" || bad "cannot sign: $(cat "$T/err")"; }
look()
{
	cases=$((cases + 1)) rc=0
	said=$(bash scripts/release-mac-check.sh "$T/case" ${ARGS-"$version" "$sha"} 2>&1) || rc=$?
}
image() # <name> <text>: the case is refused, for this text
{
	look
	[ "$rc" = 1 ] || bad "image, $1: exit $rc"
	case $said in *"$2"*) ;; *) bad "image, $1: refused, but not for '$2': $said" ;; esac
}
# for two processors cc leaves empty folders, part-*, in its TMPDIR
game() { TMPDIR=$T cc -dynamiclib -install_name build/game.dylib "$@" -o "$T/case/$in/MacOS/baseq2/game.dylib" "$R/src/part.c" 2> "$T/err" || bad "cannot build: $(cat "$T/err")"; }

fresh
look
[ "$rc" = 0 ] || bad "the good contents are refused: $said"
rc=0
said=$(bash scripts/release-mac-check.sh "$T/case" 2>&1) || bad "without a version and a commit: $said"
printf 'int f(void);\nint f(void) { return 1; }\n' > "$T/f.c"
lib() { cc -dynamiclib -install_name "$1" -o "$T/libf.dylib" "$T/f.c" || bad "cannot build a library"; }
lib /opt/zz/lib/libf.dylib && fresh && game -Wl,-needed_library,"$T/libf.dylib" && sign_again && image library "loads a library outside the app and macOS: libf.dylib"
lib @rpath/libf.dylib && fresh && game -Wl,-needed_library,"$T/libf.dylib" && sign_again && image rpath-library "outside the app and macOS: libf.dylib"
lib @executable_path/libf.dylib && fresh && game -Wl,-weak_library,"$T/libf.dylib" && sign_again && image library-not-there "outside the app and macOS: libf.dylib"
lib /usr/lib/../../opt/libf.dylib && fresh && game -Wl,-needed_library,"$T/libf.dylib" && sign_again && image library-way-out "outside the app and macOS"
lib @executable_path/ref_metal.dylib && fresh && game -Wl,-needed_library,"$T/libf.dylib" && sign_again && look
[ "$rc" = 0 ] || bad "a library in the app is refused: $said"
fresh && game -Wl,-rpath,/opt/zz/lib && sign_again && image search-path "outside the app and macOS: lib"

fresh && game -arch x86_64 && sign_again && image intel "game.dylib is not built for Apple silicon (arm64) alone"
fresh && game -arch x86_64 -arch arm64 && sign_again && image two-processors "game.dylib is not built for Apple silicon (arm64) alone"

fresh && echo x >> "$T/case/$in/Resources/AppIcon.icns" && image changed-after-signing "not signed as a whole"
fresh && rm -r "${T:?}/case/$in/_CodeSignature" && cc -I"$R/src" -o "$T/case/$in/MacOS/quake2" "$R/src/main.c" && image linker-signature-only "not signed as a whole"
case $said in *"CodeResources is missing"*) ;; *) bad "a bundle without the list of its files: $said" ;; esac
fresh && /usr/bin/codesign --remove-signature "$T/case/$in/MacOS/baseq2/game.dylib" && image unsigned-library "not signed as a whole"

fresh && /usr/bin/codesign --force --timestamp=none --sign - "$T/case/$a" 2> "$T/err" && image no-permission "signed permissions are not the one of"
cp stuff/macos/download.entitlements "$T/more" && plutil -insert 'com\.apple\.security\.cs\.allow-jit' -bool true "$T/more" || exit 1
fresh && /usr/bin/codesign --force --timestamp=none --entitlements "$T/more" --sign - "$T/case/$a" 2> "$T/err" && image more-permissions "signed permissions are not the one of"

fresh && echo "built in /Users/zzq/src" >> "$T/case/Read me first.txt" && image home "Read me first.txt holds a path of a home folder"
fresh && printf 'const char *volatile z = "/var/folders/zz/x.c";\n' > "$T/z.c" && game "$T/z.c" && sign_again && image build-path "game.dylib holds a path of the build"
fresh && printf 'const char *volatile z = "on ZZQ-Synthetic-Box.";\n' > "$T/z.c" && game "$T/z.c" && sign_again &&
	RELEASE_CHECK_TEST_HOST=zzq-synthetic-box image host "game.dylib holds the host name"
fresh && RELEASE_CHECK_TEST_HOST=Mac image host-called-mac "give this Mac another host name"
fresh && echo "by zzquser." >> "$T/case/Licences/LICENSE.txt" && RELEASE_CHECK_TEST_USER=zzquser image user "LICENSE.txt holds the account name"
fresh && xattr -w org.example.from "/srv/zzquser/x" "$T/case/Read me first.txt" && RELEASE_CHECK_TEST_USER=zzquser image attribute "an extended attribute holds the account name"
fresh && ln -sf ../Resources/ref_metal.metallib "$T/case/$in/MacOS/ref_metal.metallib" && RELEASE_CHECK_TEST_USER=metallib image link-target "a link holds the account name"
fresh && RELEASE_CHECK_TEST_USER=beaubender look
[ "$rc" = 0 ] || bad "the project's public address is taken for an account: $said"

fresh && mkdir "$T/case/baseq2" && echo x > "$T/case/baseq2/pak0.pak" && image pak "a file that the download does not have: pak0.pak"
fresh && mkdir "$T/case/.fseventsd" && echo x > "$T/case/.fseventsd/fseventsd-uuid" && echo x > "$T/case/.fseventsd/00000000001a2b3c" && look
[ "$rc" = 0 ] || bad "what macOS puts into .fseventsd is refused: $said"
echo x > "$T/case/.fseventsd/pak0.pak" && image log-folder "a file that the download does not have: pak0.pak"
rm "$T/case/.fseventsd/pak0.pak" && echo /Users/zzq > "$T/case/.fseventsd/no_log" && image log-path ".fseventsd/no_log holds a path of a home folder"
fresh && echo 'bind x y' > "$T/case/$in/MacOS/baseq2/config.cfg" && image config "a file that the download does not have: config.cfg"
fresh && printf 'PACKxxxx' > "$T/case/Licences/Other notices.txt" && image pak-renamed "holds game data or an archive"
fresh && rm "$T/case/Applications" && ln -s /tmp "$T/case/Applications" && image link "is no link to /Applications"
fresh && rm "$T/case/Licences/LICENSE.txt" && image no-licence "LICENSE.txt is missing"

fresh && plutil -replace CFBundleShortVersionString -string 9.9.9 "$T/case/$in/Info.plist" && sign_again && image version "the app's version is '9.9.9'"
fresh && plutil -replace CFBundleShortVersionString -string 9.9.9 "$T/case/$in/Info.plist" && sign_again && ARGS='' image version-alone "the program does not hold the version '9.9.9'"
fresh && plutil -replace SourceCommit -string "$other" "$T/case/$in/Info.plist" && sign_again && image commit "source commit is not the one of the image"
fresh && sed "s/$sha/$other/" "$T/good/Read me first.txt" > "$T/case/Read me first.txt" && ARGS='' image commit-of-read-me "the read-me does not name the app's source commit"
fresh && sed "s/$version/9.9.9/" "$T/good/Read me first.txt" > "$T/case/Read me first.txt" && image version-of-read-me "the read-me does not name version '$version'"
fresh && sed "s/macOS 13.1 or/macOS 12 or/" "$T/good/Read me first.txt" > "$T/case/Read me first.txt" && image oldest-macos "the read-me does not name the app's oldest macOS, '13.1'"

cases=$((cases + 1)) left=$(ls -A "$T/outer") || bad "cannot read the check's TMPDIR"
[ -z "$left" ] || bad "left in TMPDIR: $left"

[ "$fails" = 0 ] || { echo "$me: $fails failed" >&2; exit 1; }
echo "$me: ok ($cases cases$skipped)" && _ok=1
