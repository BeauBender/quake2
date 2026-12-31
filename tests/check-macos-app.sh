#!/bin/sh
# Invariant: every program in the macOS app bundle runs on the system its
# Info.plist promises (FIX356): "make macos-app" compiles and links for
# MACOS_MIN, and LSMinimumSystemVersion says the same.
#
# Every decision is taken from the build's artifacts (LC_BUILD_VERSION in
# otool -l, the header of the Metal library, plutil), from the commands of
# make -n or from a compiler's exit, never from a line make prints.
#
# The bundle is built for real, SDL and the link included, in a scratch tree
# (DEBUG=1: the same flags, less optimizing), and:
#   (a) every Mach-O found by walking the bundle, and every object of its
#       build, those libSDL3.a is made of too, has platform 1 (MACOS) and the plist's LSMinimumSystemVersion as minos; quake2,
#       ref_metal.dylib and baseq2/game.dylib are among them. A newer object
#       links with a warning only, so the objects are read too;
#   (b) every Metal library in it names that version as its target (skipped
#       without a Metal compiler: the bundle then holds no library);
#   (c) make -n: the plain build (all, ref_metal) writes no file the
#       bundle's build writes, so neither can link the other's objects, and
#       its commands carry no deployment target; every compile of the
#       bundle's carries -Werror=unguarded-availability-new and no -w; with
#       MACOS_MIN=15.0 every compile and every shader compile names 15.0, and
#       an empty or blank MACOS_MIN or MACOS_BUNDLE_ID is refused;
#   (d) through the Makefile's own rules for the client, the renderer, the
#       game and SDL, a function newer than MACOS_MIN fails to compile
#       without a guard and compiles with one.
# Mutants: the Makefile without the deployment target, with the game alone
# built again (one Mach-O of the bundle, and its objects); a Metal library
# for a newer system; an output both builds write; a Makefile that gives the
# compiles a version of its own, and one that leaves the shaders out; one that
# leaves an old picture in the icon. The next make macos-app
# puts the bundle right, and removes a ref_*.dylib an older build left in it.
#   (e) the bundle has the game's own name, APPVERSION of common.h as its
#       version, and the icon the plist names (TASK394), with seven pictures of
#       64, 128, 256, 256, 512, 512 and 1024 pixels and no other, also when an
#       older build left one of 32 pixels (TASK409, FIX569).
#
# Only macOS builds the bundle; on another OS the check says so and exits 0.
# On macOS a missing tool or a failed build is a failure.
#
# Usage: tests/check-macos-app.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C
unset MAKEFLAGS GNUMAKEFLAGS MFLAGS STATIC_MODULES STATIC_RENDERER STATIC_ROOT MACOS_MIN MACOS_BUNDLE_ID MACOS_APP_MODE MACOSX_DEPLOYMENT_TARGET DEBUG ASAN UBSAN CFLAGS LDFLAGS

if [ "$(uname -s)" != Darwin ]; then
	[ "${CHECK_MACOS_APP_REQUIRE:-0}" != 1 ] || { echo "check-macos-app: CHECK_MACOS_APP_REQUIRE=1 and this is not macOS"; exit 1; }
	echo "check-macos-app: skipped: the bundle is for macOS only (docs/decisions/0008)"
	exit 0
fi
for tool in make iconutil sips otool od plutil awk sort comm find sed xargs; do
	command -v "$tool" >/dev/null 2>&1 || { echo "check-macos-app: $tool not found: a missing tool is a failure"; exit 1; }
done

fail=0
bad() { echo "check-macos-app: $*"; fail=1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-macos-app.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
jobs=${CHECK_JOBS:-4}
tree=$tmp/tree
app="$tree/build/debug/Portmanbeau Quake II.app"
own=build/macos-14.0/debug

# ---- the assertions; each prints its cause and returns 1 ----------------

# every Mach-O named in <list> is for macOS <min>, in each of its slices
assert_minos() # <list file> <min>
{
	[ -s "$1" ] || { echo "no Mach-O to read"; return 1; }
	tr '\n' '\0' < "$1" | xargs -0 otool -l | awk -v want="1 $2" -v n="$(grep -c . "$1")" '
		/^[^ \t].*:$/ { f = substr($0, 1, length($0) - 1); sub(/ \(architecture [^)]*\)$/, "", f); sub(/\([^()]*\)$/, "", f); seen[f] }
		$1 == "cmd" { c = $2 }
		c == "LC_BUILD_VERSION" && $1 == "platform" { p = $2 }
		c == "LC_BUILD_VERSION" && $1 == "minos" { got[f] = got[f] (got[f] == "" ? "" : ", ") p " " $2; if (p " " $2 != want) wrong[f] }
		END {
			for (f in seen) {
				m++
				if (got[f] == "" || f in wrong) { print f " is built for platform/minos \"" got[f] "\", not \"" want "\" (1 is macOS)"; rc = 1 }
			}
			if (m != n) { print "otool read " m + 0 " of " n " files"; rc = 1 }
			exit rc
		}'
}

# every Mach-O and every Metal library in the bundle is for the version its
# Info.plist names
assert_bundle() # <the bundle>
{
	rc=0
	min=$(plutil -extract LSMinimumSystemVersion raw -o - "$1/Contents/Info.plist") || { echo "$1 names no LSMinimumSystemVersion"; return 1; }
	for f in quake2 ref_metal.dylib baseq2/game.dylib; do
		[ -f "$1/Contents/MacOS/$f" ] || { echo "the bundle has no Contents/MacOS/$f"; rc=1; }
	done
	: > "${tmp:?}/machos"
	find -L "$1" -type f > "${tmp:?}/files"
	while IFS= read -r f; do
		case $(od -An -tx1 -N4 "$f" | tr -d ' \n') in
		cffaedfe | cefaedfe | cafebabe | cafebabf) printf '%s\n' "$f" >> "${tmp:?}/machos" ;;
		4d544c42)
			# "MTLB"; the target's major and minor are the 16-bit words at 12
			got=$(od -An -tu2 -j12 -N4 "$f" | awk 'NF { print $1 "." $2 }')
			[ "$got" = "$min" ] || { echo "$f is a Metal library for macOS $got, not $min"; rc=1; }
			;;
		esac
	done < "${tmp:?}/files"
	assert_minos "${tmp:?}/machos" "$min" || rc=1
	return $rc
}

# the name, the version and the icon a player sees (TASK394)
assert_look() # <the bundle>
{
	rc=0
	plist=$1/Contents/Info.plist
	want=$(sed -n 's/^#define APPVERSION "\(.*\)"$/\1/p' src/common/header/common.h)
	for key in "CFBundleName Portmanbeau Quake II" "CFBundleDisplayName Portmanbeau Quake II" \
		"CFBundleShortVersionString $want" "CFBundleVersion $want" "CFBundleIconFile AppIcon"; do
		v=$(plutil -extract "${key%% *}" raw -o - "$plist" 2>/dev/null) || v="(none)"
		[ "$v" = "${key#* }" ] || { echo "${key%% *} is \"$v\", not \"${key#* }\""; rc=1; }
	done
	rm -rf "${tmp:?}/icon.iconset"
	iconutil --convert iconset --output "${tmp:?}/icon.iconset" "$1/Contents/Resources/AppIcon.icns" 2>/dev/null ||
		{ echo "Contents/Resources/AppIcon.icns is no icon"; return 1; }
	# with those of 32 pixels or less the icon is in a grey frame at these sizes
	# where a point is one pixel, not on a Retina screen (TASK409)
	sizes=$(sips -g pixelWidth "${tmp:?}"/icon.iconset/icon_*.png 2>/dev/null | awk '$1 == "pixelWidth:" { print $2 }' | sort -n | tr '\n' ' ')
	[ "$sizes" = "64 128 256 256 512 512 1024 " ] ||
		{ echo "the icon's pictures have ${sizes:-no }pixels, not 64 128 256 256 512 512 1024"; rc=1; }
	return $rc
}

# every object the bundle's build made; libSDL3.a holds SDL's
assert_objects()
{
	find "$tree/$own" -name '*.o' > "${tmp:?}/objects"
	grep /sdl3/ "${tmp:?}/objects" >/dev/null || { echo "no SDL object under $own"; return 1; }
	assert_minos "${tmp:?}/objects" 14.0
}

# the files a make -n output writes: "-o <file>" and the archive
outputs() { awk '{ for (i = 1; i < NF; i++) if ($i == "-o" || $i == "rcs") print $(i + 1) }' "$1" | sort -u; }
assert_apart() # <make -n of the plain build> <make -n of the bundle's>
{
	rc=0
	outputs "$1" > "${tmp:?}/plain.out"
	outputs "$2" > "${tmp:?}/bundle.out"
	for f in plain bundle; do
		grep '/libSDL3\.a$' "${tmp:?}/$f.out" >/dev/null || { echo "the $f build's commands name no libSDL3.a"; rc=1; }
	done
	both=$(comm -12 "${tmp:?}/plain.out" "${tmp:?}/bundle.out" | head -n 3 | tr '\n' ' ')
	[ -z "$both" ] || { echo "both builds write $both"; rc=1; }
	if grep -E -e '-mmacosx-version-min|-mmacos-version-min|-target|unguarded-availability' "$1" >/dev/null; then
		echo "the plain build's commands carry a deployment target or the bundle's warning"
		rc=1
	fi
	awk '/ -c / && !/ metal / { n++; w = " " $0 " "; if (w !~ / -Werror=unguarded-availability-new / || w ~ / -w /) { print "a compile of the bundle lets a newer symbol pass: " substr($0, 1, 160); rc = 1; exit } }
		END { if (!n) print "no compile in the bundle commands"; exit rc || !n }' "$2" || rc=1
	return $rc
}

# every compile in a make -n output, the shaders' too, is for macOS <min>
assert_target() # <make -n of the bundle's build> <min>
{
	awk -v want=" -mmacosx-version-min=$2 " '/ -c / { n++; if ($0 ~ / metal /) m++; if (!index($0 " ", want)) { print "a compile not for" want ": " substr($0, 1, 160); rc = 1; exit } }
		END { if (!rc && (!n || !m)) { print n + 0 " compiles, " m + 0 " of them shaders"; rc = 1 } exit rc }' "$1"
}

accepted() # <name> <function> <arguments>...
{
	name=$1
	shift
	out=$("$@" 2>&1) || bad "$name: $out"
}
refused() # <name> <text its cause must hold> <function> <arguments>...
{
	name=$1
	want=$2
	shift 2
	if out=$("$@" 2>&1); then
		bad "$name: accepted"
	else
		case $out in *"$want"*) ;; *) bad "$name: refused, but not for \"$want\": $out" ;; esac
	fi
}

# ---- the tree -------------------------------------------------------------

mkdir -p "$tree/third_party" "$tree/stuff" "$tree/scripts/rt" "$tree/probe/src"
cp -R Makefile src "$tree/"
cp -R stuff/macos "$tree/stuff/"
cp scripts/rt/sun-angles.txt "$tree/scripts/rt/"
cp third_party/sdl3.make "$tree/third_party/"
ln -s "$PWD/third_party/SDL3" "$tree/third_party/SDL3"
mk() { make -C "$tree" DEBUG=1 "$@"; }

shaders=yes
if ! xcrun -sdk macosx metal --version >/dev/null 2>&1; then
	[ "${CHECK_MACOS_APP_REQUIRE:-0}" != 1 ] || { echo "check-macos-app: CHECK_MACOS_APP_REQUIRE=1 and there is no Metal compiler"; exit 1; }
	echo "check-macos-app: (b) skipped: no Metal compiler (xcrun metal)"
	shaders=no
fi

# (c)
mk -n -B VERBOSE=1 all ref_metal > "${tmp:?}/plain.n" 2>&1 || bad "make -n all ref_metal failed: $(tail -n 1 "${tmp:?}/plain.n")"
mk -n -B VERBOSE=1 macos-app > "${tmp:?}/bundle.n" 2>&1 || bad "make -n macos-app failed: $(tail -n 1 "${tmp:?}/bundle.n")"
accepted "the two builds" assert_apart "${tmp:?}/plain.n" "${tmp:?}/bundle.n"
{ cat "${tmp:?}/plain.n"; echo "ar rcs $own/obj/sdl3/libSDL3.a x.o"; } > "${tmp:?}/bad.n"
at15() # <Makefile>: the commands of a bundle for macOS 15.0
{
	mk -f "$1" -n -B VERBOSE=1 MAKE="make -f $1" METAL_SHADERS=yes MACOS_MIN=15.0 macos-app > "${tmp:?}/b15.n" 2>&1 ||
		bad "make -n MACOS_MIN=15.0 macos-app failed: $(tail -n 1 "${tmp:?}/b15.n")"
}
at15 Makefile
accepted "a bundle for macOS 15.0" assert_target "${tmp:?}/b15.n" 15.0
sed -e 's/^MACOS_MIN_FLAGS := .*/MACOS_MIN_FLAGS := -mmacosx-version-min=14.0/' Makefile > "$tree/Makefile.const"
! cmp -s Makefile "$tree/Makefile.const" || bad "the mutant with a constant version changed nothing"
at15 Makefile.const
refused "a constant version" "a compile not for -mmacosx-version-min=15.0" assert_target "${tmp:?}/b15.n" 15.0
sed -e '/^REFMETAL_MATH_FLAGS += /s/ \$(MACOS_MIN_FLAGS)//' Makefile > "$tree/Makefile.shaders"
! cmp -s Makefile "$tree/Makefile.shaders" || bad "the mutant without the shaders' version changed nothing"
at15 Makefile.shaders
refused "shaders without the version" " metal " assert_target "${tmp:?}/b15.n" 15.0
refused "an empty MACOS_MIN" "MACOS_MIN must be a version" mk -n MACOS_MIN= macos-app
# make drops a blank on its command line, so the blank comes from the environment;
# unset after the case, since sh keeps an assignment in front of a function call
export MACOS_MIN=" "
refused "a blank MACOS_MIN" "MACOS_MIN must be a version such as 14.0, not \" \"" mk -n macos-app
unset MACOS_MIN
refused "an empty MACOS_BUNDLE_ID" "MACOS_BUNDLE_ID may hold letters" mk -n MACOS_BUNDLE_ID= macos-app
export MACOS_BUNDLE_ID=" "
refused "a blank MACOS_BUNDLE_ID" "MACOS_BUNDLE_ID may hold letters, digits, dots and hyphens only, not \" \"" mk -n macos-app
unset MACOS_BUNDLE_ID
refused "a plain build that writes the bundle's SDL" "both builds write $own/obj/sdl3/libSDL3.a" assert_apart "${tmp:?}/bad.n" "${tmp:?}/bundle.n"

# (d): os_sync_wait_on_address is macOS 14.4's
printf '%s\n' '#include <os/os_sync_wait_on_address.h>' 'int probe(void *p);' 'int probe(void *p)' '{' \
	'	return os_sync_wait_on_address(p, 0, 4, OS_SYNC_WAIT_ON_ADDRESS_NONE);' '}' > "$tree/probe/src/bare.c"
sed -e 's/^	return .*/	if (__builtin_available(macOS 14.4, *)) {&}return 0;/' "$tree/probe/src/bare.c" > "$tree/probe/src/guarded.c"
for f in bare guarded; do cp "$tree/probe/src/$f.c" "$tree/probe/src/$f-m.m"; done
for o in client/probe/src/@.o client/probe/src/@-m.o ref_metal/probe/src/@.o ref_metal/probe/src/@-m.o \
	baseq2/probe/src/@.o sdl3/@.o sdl3/@-m.o; do
	b=$own/obj/$(printf '%s' "$o" | sed 's/@/bare/')
	g=$own/obj/$(printf '%s' "$o" | sed 's/@/guarded/')
	accepted "a guarded newer function, $o" mk MACOS_APP_MODE=1 SDL3_DIR=probe INCLUDE=-Ithird_party/SDL3/include "$g"
	refused "an unguarded newer function, $o" "is only available on macOS 14.4 or newer" mk MACOS_APP_MODE=1 SDL3_DIR=probe "$b"
done

# (a), (b)
start=$(date +%s)
bundle() { mk -j"$jobs" QUIET=1 METAL_SHADERS="$shaders" macos-app > "${tmp:?}/build.log" 2>&1; }
if ! bundle; then
	tail -n 30 "${tmp:?}/build.log"
	echo "check-macos-app: the build failed (make DEBUG=1 macos-app)"
	exit 1
fi
elapsed=$(($(date +%s) - start))
accepted "the bundle" assert_bundle "$app"
accepted "the bundle's name, version and icon" assert_look "$app"
mkdir -p "${tmp:?}/look/Contents/Resources"
now=$(sed -n 's/^#define APPVERSION "\(.*\)"$/\1/p' src/common/header/common.h | sed 's/[.]/[.]/g')
sed -e "s/>$now</>8.71</" "$app/Contents/Info.plist" > "${tmp:?}/look/Contents/Info.plist"
echo x > "${tmp:?}/look/Contents/Resources/AppIcon.icns"
refused "a bundle without an icon" "AppIcon.icns is no icon" assert_look "${tmp:?}/look"
cp "$app/Contents/Resources/AppIcon.icns" "${tmp:?}/look/Contents/Resources/"
refused "a bundle with another version" 'CFBundleVersion is "8.71", not' assert_look "${tmp:?}/look"
# seven pictures, the smallest of them made one of 32 pixels
sips -z 32 32 --out "${tmp:?}/old.png" "${tmp:?}/icon.iconset/icon_512x512@2x.png" >/dev/null
rm -f "${tmp:?}/icon.iconset/icon_32x32@2x.png"
cp "${tmp:?}/old.png" "${tmp:?}/icon.iconset/icon_32x32.png"
iconutil --convert icns --output "${tmp:?}/look/Contents/Resources/AppIcon.icns" "${tmp:?}/icon.iconset"
refused "seven pictures, one of 32 pixels" "pictures have 32 128 256 256 512 512 1024 pixels" assert_look "${tmp:?}/look"
accepted "the bundle's objects" assert_objects
nmacho=$(grep -c . "${tmp:?}/machos") || nmacho=0
nobj=$(grep -c . "${tmp:?}/objects") || nobj=0

# the mutants, then the bundle put right by the next make
if [ "$shaders" = yes ]; then
	lib=$app/Contents/MacOS/ref_metal.metallib
	[ -s "$lib" ] || bad "the bundle has no ref_metal.metallib"
	cp "$lib" "${tmp:?}/lib"
	printf '\143' | dd of="$lib" bs=1 seek=12 conv=notrunc 2>/dev/null
	refused "a Metal library for macOS 99" "ref_metal.metallib is a Metal library for macOS 99.0, not 14.0" assert_bundle "$app"
	cp "${tmp:?}/lib" "$lib"
fi
rebuild_game() { rm -rf "${tree:?}/$own/obj/baseq2" "${tree:?}/$own/bin/baseq2" && bundle; }
# an old picture lies there before both builds: this one leaves it, the next must not
cp "${tmp:?}/old.png" "$tree/$own/obj/icon/AppIcon.iconset/icon_32x32.png"
sed -e 's/^MACOS_MIN_FLAGS := .*/MACOS_MIN_FLAGS :=/' -e '/rm -f .*icon_\*\.png$/d' Makefile > "$tree/Makefile"
! cmp -s Makefile "$tree/Makefile" || bad "the mutant of the Makefile changed nothing"
rebuild_game || bad "the mutant's build failed: $(tail -n 3 "${tmp:?}/build.log")"
refused "the bundle with a game built without the flag" "baseq2/game.dylib is built for platform/minos" assert_bundle "$app"
refused "objects built without the flag" "g_main.o is built for platform/minos" assert_objects
refused "an icon with an old picture" "pictures have 32 64 128 256 256 512 512 1024 pixels" assert_look "$app"
cp "$app/Contents/MacOS/baseq2/game.dylib" "$app/Contents/MacOS/ref_other.dylib"
cp Makefile "$tree/Makefile"
rebuild_game || bad "the build after the mutant failed: $(tail -n 3 "${tmp:?}/build.log")"
accepted "the bundle built again" assert_bundle "$app"
accepted "the icon built again beside an old picture" assert_look "$app"

[ "$fail" = 0 ] || exit 1
echo "check-macos-app: ok ($nmacho Mach-O files of the bundle and $nobj objects for macOS 14.0, shader library: $shaders, build ${elapsed}s)"
_ok=1
