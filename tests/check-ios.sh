#!/bin/sh
# Invariant: the iOS mode of the Makefile (TASK146: "make ios", "make
# ios_objects") builds the engine for the iOS simulator, with the game
# and ref_metal linked in (STATIC_MODULES=1, TASK20), and leaves the
# macOS build as it was.
#
# Every decision here is taken from the build's artifacts (LC_BUILD_VERSION
# in otool -l, nm, otool -L, codesign --verify, plutil), never from a line
# make or the engine prints.
#
# Default (the gate): in a scratch copy of the tree (Makefile,
# third_party/sdl3.make, stuff/ios/, src/; third_party/SDL3 linked, not
# copied) "make ios_objects IOS_SDK=iphonesimulator METAL_SHADERS=no"
# compiles the client, game and ref_metal objects for the simulator and
# writes the Info.plist (no SDL, no link). Then:
#   (a) every object the build was to write exists, and every object in
#       the iOS tree has LC_BUILD_VERSION platform 7 (IOSSIMULATOR) and
#       minos 17.0;
#   (b) the combined game and renderer objects define only their entry
#       point (_GetGameAPI, _GetRefAPI);
#   (c) no object references an AppKit class (nm -u against the class
#       list of the macOS SDK's AppKit.tbd; Cocoa is AppKit's umbrella);
#   (d) the Info.plist passes plutil -lint, names quake2 as its
#       CFBundleExecutable, iPhoneSimulator and 17.0, and holds no
#       template key, and holds UIFileSharingEnabled and
#       LSSupportsOpeningDocumentsInPlace as true (TASK149: the Files
#       app shows the app's Documents folder only with them), and
#       UIApplicationSupportsIndirectInputEvents as a boolean true (FIX374:
#       SDL asks for a trackpad's pointer lock only with it);
#   (e) "make -n -B VERBOSE=1 client ref_metal" without the iOS mode
#       prints no -target, iPhone or ios token (assert_macos_cmds);
#   (f) the objects of ios_objects are compiled with the commands ios
#       links them from (make -n of both goals);
#   (k) the client's main.o defines _SDL_main and references
#       _SDL_RunApp: main.c includes SDL_main.h, whose main runs
#       UIApplicationMain (assert_sdl_main);
#   (l) the simulator's rm_main.o holds ref_metal's line that the
#       simulator does not check the apple5 floor; the device build's
#       rm_main.o (o) holds the floor's refusal and not that line
#       (assert_floor);
#   (m) make refuses an IOS_ROOT under release/ or debug/ however it is
#       spelled, and an IOS_ROOT or IOS_BUNDLE_DATA with a make or shell
#       metacharacter, without evaluating it (make -n ios_objects), and an
#       empty or blank IOS_BUNDLE_ID or IOS_MIN;
#   (n) scripts/ios-sim.sh selftest: the smoke's device, list and limit
#       rules against a fake xcrun and make (no simulator);
#   (o) TASK152, with the device SDK (xcrun --sdk iphoneos): "make
#       ios_objects IOS_SDK=iphoneos" compiles the same objects for a
#       device: every object the build was to write exists, every object
#       of its tree has platform 2 (IOS) and minos 17.0, the Info.plist
#       passes (d) with iPhoneOS, (f) holds for the device's commands, and
#       (l) is taken on its rm_main.o;
#   (p) scripts/ios-device.sh --selftest: the signing seam's refusals and
#       its codesign and devicectl calls against a fake security, codesign
#       and xcrun (no keychain, no device, no real codesign), and those of
#       its deploy (TASK329) against a fake make and xcodebuild too, with
#       mutants of the script that one named case each must refuse.
#   (r) TASK247, the macOS bundle: stuff/macos/Info.plist.in, filled as the
#       Makefile does, carries the three game keys, NSHighResolutionCapable
#       and a minimum of 14.0, and "make -n macos-app" (also with DEBUG=1)
#       lays Quake2.app out under build/<release|debug>/ with quake2,
#       baseq2/game.dylib and the ref_* libraries in Contents/MacOS/ and
#       never in release/, and never removes the bundle, Contents or
#       Contents/MacOS recursively (a -portable player's saves are there);
#       the default make names no Quake2.app; with the default
#       MACOS_BUNDLE_ID and MACOS_MIN it runs, and a quote in either is
#       refused (both go into the sed that fills Info.plist). The tvOS
#       and visionOS templates carry the game keys too (the iOS one, in (d)).
#   (s) FIX207: the built glimp_sdl3.o, the simulator's and the device's,
#       names SDL_ORIENTATIONS and holds its whole value, the plist's three
#       orientations (assert_hint): SDL's view controller refuses a turn
#       the hint does not name, whatever the plist lists.
#   (t) TASK407: the built frame.o, the simulator's and the device's, holds
#       the line that gives a first start its keys (assert_first_keys). The
#       unit tests have that code on every platform and do not see it go.
# --full (by hand): additionally "make ios" (the
# vendored SDL3 for the simulator, the link, the bundle, the ad hoc
# signature; METAL_SHADERS from the environment, default yes) and:
#   (g) the executable has platform 7, defines _GetGameAPI and
#       _GetRefAPI, and passes (k);
#   (h) otool -L names no game or renderer library and no AppKit, Cocoa,
#       Carbon or IOKit;
#   (i) codesign --verify --strict passes on the bundle;
#   (j) the bundle's Info.plist passes (d), and the bundle holds
#       ref_metal.metallib (METAL_SHADERS=yes) and no .pak and no
#       baseq2/, as no IOS_BUNDLE_DATA was given;
#   (q) with the device SDK, "make ios IOS_SDK=iphoneos": the device's
#       executable passes (g) with platform 2 and (h), links MetalFX weak
#       (otool -L), the bundle has no signature (_CodeSignature) and no
#       embedded.mobileprovision (scripts/ios-device.sh signs it), and it
#       passes (j) with iPhoneOS.
# Each assertion first runs on scratch mutants that it must refuse,
# naming the cause, and on a good sample it must accept, so an assertion
# that passes everything fails here.
#
# Build time, measured here (6 cores, -j3): the default about 8 s; --full
# about 25 s more, most of it the 231 vendored SDL3 sources, which the
# default does not compile. So the gate runs the default, and --full is
# run by hand (a CI step for it is left to a later card). TASK152, with
# other work sharing the host: the simulator's objects 7 to 16 s over
# three runs and the device's 13 s; under --full 59 s and 54 s (one run);
# the whole check 377 to 481 s over three runs, of which
# scripts/ios-device.sh --selftest was about 25 s; with its interrupt
# cases (round 2) 32 to 35 s over 20 runs, 19 of them mutants run five at
# a time.
#
# Without the iOS simulator SDK (another OS, or Xcode without its iOS
# platform) the check prints one "skipped" line and exits 0. With the
# SDK a missing tool or a failed build is a failure, never a skip.
# Without the device SDK (iphoneos) the device parts, (l)'s device half,
# (o) and (q), print one "skipped" line and the rest runs.
#
# IOS_CHECK_MAKE_ARGS adds make arguments, to run the check against a
# deliberately broken build.
#
# Usage: tests/check-ios.sh [--full]
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
export LC_ALL=C
unset MAKEFLAGS GNUMAKEFLAGS MFLAGS

full=0
case "${1:-}" in
"") ;;
--full) full=1 ;;
*) echo "usage: tests/check-ios.sh [--full]" >&2; exit 2 ;;
esac

if [ "$(uname -s)" != Darwin ]; then
	[ "${CHECK_IOS_REQUIRE:-0}" != 1 ] || { echo "check-ios: CHECK_IOS_REQUIRE=1 and this is not macOS"; exit 1; }
	echo "check-ios: skipped: the iOS mode builds on macOS only (docs/decisions/0008)"
	exit 0
fi
sdk=
if command -v xcrun >/dev/null 2>&1; then
	sdk=$(xcrun --sdk iphonesimulator --show-sdk-path 2>/dev/null) || sdk=
fi
if [ -z "$sdk" ] || [ ! -f "$sdk/SDKSettings.plist" ]; then
	[ "${CHECK_IOS_REQUIRE:-0}" != 1 ] || { echo "check-ios: CHECK_IOS_REQUIRE=1 and there is no iOS simulator SDK (xcrun --sdk iphonesimulator --show-sdk-path)"; exit 1; }
	echo "check-ios: skipped: no iOS simulator SDK (xcrun --sdk iphonesimulator --show-sdk-path)"
	exit 0
fi

dsdk=$(xcrun --sdk iphoneos --show-sdk-path 2>/dev/null) || dsdk=
[ -f "$dsdk/SDKSettings.plist" ] || dsdk=

fail=0
bad() { echo "check-ios: $*"; fail=1; }
# CHECK_IOS_MUTANTS=0 (TASK310) runs every assertion on its good sample and
# every real build and self-test, and leaves out the scratch mutants that each
# assertion must refuse (refused and mk_refused); unset runs them all
mskip=0
if [ "${CHECK_IOS_MUTANTS:-}" = 0 ]; then mskip=1; fi
nskip=0

tools="make nm otool plutil awk sort comm find grep sed strings bash python3"
[ "$full" = 1 ] && tools="$tools codesign"
for tool in $tools; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "check-ios: $tool not found: a missing tool is a failure"
		exit 1
	fi
done

tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-ios.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
jobs=${CHECK_JOBS:-4}
extra=${IOS_CHECK_MAKE_ARGS:-}
minos=17.0
target=arm64-apple-ios$minos-simulator

# ---- the assertions; each prints its cause and returns 1 ----------------

# "<platform> <minos>" of LC_BUILD_VERSION, empty without one
platform_of()
{
	otool -l "$1" 2>/dev/null | awk '$1 == "cmd" { c = $2 } c == "LC_BUILD_VERSION" && $1 == "platform" { p = $2 }
		c == "LC_BUILD_VERSION" && $1 == "minos" { print p, $2; exit }'
}

# every file named in <list> is built for the platform (7, the simulator,
# by default; 2, a device) at the minimum version
assert_platform() # <list file> [2]
{
	rc=0
	want="7 (IOSSIMULATOR)"
	[ "${2:-7}" = 2 ] && want="2 (IOS)"
	while read -r f; do
		got=$(platform_of "$f")
		if [ -z "$got" ]; then
			echo "$f has no LC_BUILD_VERSION, so no platform $want"
			rc=1
		elif [ "$got" != "${want%% *} $minos" ]; then
			echo "$f is built for platform ${got%% *} minos ${got#* }, not platform $want minos $minos"
			rc=1
		fi
	done < "$1"
	return $rc
}

# the object's only global definition is its entry point
assert_exports() # <object> <entry point>
{
	got=$(nm -g -U "$1" | awk 'NF == 3 { print $3 }' | sort)
	if [ "$got" != "$2" ]; then
		echo "$1 defines $(printf '%s\n' "$got" | grep -c .) globals, not only $2: $(printf '%s\n' "$got" | head -n 6 | tr '\n' ' ')"
		return 1
	fi
}

# no object in <list> references a class of <AppKit class list>
assert_no_appkit() # <list file> <class list>
{
	rc=0
	while read -r f; do
		nm -u "$f" | sed -n 's/^_OBJC_CLASS_\$_//p' | sort -u > "${tmp:?}/used"
		hit=$(comm -12 "${tmp:?}/used" "$2" | tr '\n' ' ')
		if [ -n "$hit" ]; then
			echo "$f references AppKit classes: $hit"
			rc=1
		fi
	done < "$1"
	return $rc
}

assert_plist() # <Info.plist> [iPhoneOS]
{
	wplat=${2:-iPhoneSimulator}
	if ! plutil -lint -s "$1" > "${tmp:?}/lint" 2>&1; then
		echo "$1 fails plutil -lint: $(head -n 1 "${tmp:?}/lint")"
		return 1
	fi
	rc=0
	exe=$(plutil -extract CFBundleExecutable raw -o - "$1" 2>/dev/null) || exe="(none)"
	[ "$exe" = quake2 ] || { echo "$1: CFBundleExecutable is $exe, not quake2"; rc=1; }
	plat=$(plutil -extract CFBundleSupportedPlatforms.0 raw -o - "$1" 2>/dev/null) || plat="(none)"
	[ "$plat" = "$wplat" ] || { echo "$1: CFBundleSupportedPlatforms is $plat, not $wplat"; rc=1; }
	min=$(plutil -extract MinimumOSVersion raw -o - "$1" 2>/dev/null) || min="(none)"
	[ "$min" = "$minos" ] || { echo "$1: MinimumOSVersion is $min, not $minos"; rc=1; }
	id=$(plutil -extract CFBundleIdentifier raw -o - "$1" 2>/dev/null) || id=
	[ -n "$id" ] || { echo "$1: no CFBundleIdentifier"; rc=1; }
	for key in UIFileSharingEnabled LSSupportsOpeningDocumentsInPlace; do
		v=$(plutil -extract "$key" raw -o - "$1" 2>/dev/null) || v="(none)"
		[ "$v" = true ] || { echo "$1: $key is $v, not true (the Files app shows Documents only with it)"; rc=1; }
	done
	# FIX374: without this key SDL takes no GCMouse and never asks for the
	# pointer lock
	key=UIApplicationSupportsIndirectInputEvents
	v=$(plutil -extract "$key" raw -o - "$1" 2>/dev/null) || v="(none)"
	[ "$v" = true ] || { echo "$1: $key is $v, not true (SDL asks for the pointer lock only with it)"; rc=1; }
	t=$(plutil -type "$key" "$1" 2>/dev/null) || t="(none)"
	[ "$t" = bool ] || { echo "$1: $key is of type $t, not bool"; rc=1; }
	# FIX331: the keys of Xcode's Game Controllers capability, in the shape it writes them
	v=$(plutil -extract GCSupportsControllerUserInteraction raw -o - "$1" 2>/dev/null) || v="(none)"
	t=$(plutil -type GCSupportsControllerUserInteraction "$1" 2>/dev/null) || t="(none)"
	[ "$v $t" = "true bool" ] || { echo "$1: GCSupportsControllerUserInteraction is $v of type $t, not a boolean true"; rc=1; }
	v=$(plutil -extract GCSupportedGameControllers json -o - "$1" 2>/dev/null) || v="(none)"
	[ "$v" = '[{"ProfileName":"ExtendedGamepad"}]' ] || { echo "$1: GCSupportedGameControllers is $v, not the extended gamepad"; rc=1; }
	# TASK247: the keys that let the system know this is a game (Game Mode)
	for key in GCSupportsGameMode LSSupportsGameMode; do
		v=$(plutil -extract "$key" raw -o - "$1" 2>/dev/null) || v="(none)"
		[ "$v" = true ] || { echo "$1: $key is $v, not true (Game Mode)"; rc=1; }
	done
	cat=$(plutil -extract LSApplicationCategoryType raw -o - "$1" 2>/dev/null) || cat="(none)"
	[ "$cat" = public.app-category.action-games ] || { echo "$1: LSApplicationCategoryType is $cat, not public.app-category.action-games"; rc=1; }
	# TASK147: ProMotion phones present above 60 Hz. FIX207: the screen turns between portrait and landscape, either way up
	fr=$(plutil -extract CADisableMinimumFrameDurationOnPhone raw -o - "$1" 2>/dev/null) || fr="(none)"
	[ "$fr" = true ] || { echo "$1: CADisableMinimumFrameDurationOnPhone is $fr, not true"; rc=1; }
	ori=$(plutil -extract UISupportedInterfaceOrientations xml1 -o - "$1" 2>/dev/null | grep -o '<string>[^<]*</string>' | sed -e 's/<string>//' -e 's/<\/string>//' | sort | tr '\n' ' ') || ori=
	[ "$ori" = "UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait " ] || { echo "$1: UISupportedInterfaceOrientations are '$ori', not landscape left and right and portrait"; rc=1; }
	if grep -E '@[A-Z_]+@' "$1" >/dev/null; then
		echo "$1 holds a template key: $(grep -E -o '@[A-Z_]+@' "$1" | sort -u | tr '\n' ' ')"
		rc=1
	fi
	return $rc
}

# assert_hint <glimp_sdl3.o>: the orientation hint's name and its whole value are among the object's
# string literals (FIX207)
assert_hint()
{
	xcrun otool -X -v -s __TEXT __cstring "$1" > "${tmp:?}/cstr" 2>&1 || { echo "$1: otool cannot read its string literals"; return 1; }
	grep -F -x -e SDL_ORIENTATIONS "${tmp:?}/cstr" >/dev/null || { echo "$1: the orientation hint is not set"; return 1; }
	grep -F -x -e "LandscapeLeft LandscapeRight Portrait" "${tmp:?}/cstr" >/dev/null || { echo "$1: the orientation hint is not LandscapeLeft LandscapeRight Portrait"; return 1; }
}

# the commands of a macOS build name no iOS target or SDK: no word that
# is -target or ios, or holds iPhone (the SDKs, iPhoneSimulator.sdk, the
# iOS build root) or apple-ios. Not a path through an ios/ directory:
# the vendored SDL3's source list is multi-platform (main/ios/, hidapi/ios/).
assert_macos_cmds() # <make -n output>
{
	hit=$(tr -s ' \t' '\n\n' < "$1" | grep -E -e '^-target$' -e '^[iI][oO][sS]$' -e '[iI][pP][hH][oO][nN][eE]' -e 'apple-ios' \
		| sort -u | head -n 5 | tr '\n' ' ') || true
	if [ -n "$hit" ]; then
		echo "$1: the macOS build's commands carry iOS tokens: $hit"
		return 1
	fi
}

# the compile command of every object of ios_objects is the one of ios
assert_same_compiles() # <make -n ios_objects> <make -n ios>
{
	grep -E ' -c .* -o [^ ]*/obj-metal/[^ ]+\.o( |$)|/obj-metal/[^ ]+\.o$' "$1" | sort -u > "${tmp:?}/c.objects"
	grep -E ' -c .* -o [^ ]*/obj-metal/[^ ]+\.o( |$)|/obj-metal/[^ ]+\.o$' "$2" | sort -u > "${tmp:?}/c.ios"
	n=$(grep -c . "${tmp:?}/c.objects") || n=0
	if [ "$n" -lt 1 ]; then
		echo "$1 holds no compile command of an iOS object"
		return 1
	fi
	only=$(comm -23 "${tmp:?}/c.objects" "${tmp:?}/c.ios" | head -n 2 | cut -c 1-300)
	if [ -n "$only" ]; then
		echo "ios_objects compiles an object with another command than ios: $only"
		return 1
	fi
}

# otool -L output: no module library, no macOS-only framework
assert_libs() # <otool -L output>
{
	hit=$(grep -E -o '(game|ref_[a-z0-9_]+)\.(dylib|so)|/(AppKit|Cocoa|Carbon|IOKit)\.framework/' "$1" | sort -u | tr '\n' ' ') || true
	if [ -n "$hit" ]; then
		echo "the executable links $hit"
		return 1
	fi
}

assert_entry_points() # <executable>
{
	rc=0
	for sym in _GetGameAPI _GetRefAPI; do
		if ! nm -g -U "$1" | awk -v s="$sym" 'NF == 3 && $3 == s { f = 1 } END { exit !f }'; then
			echo "$sym is not defined in $1"
			rc=1
		fi
	done
	return $rc
}

# main.c is SDL's on iOS: SDL_main.h renames its main SDL_main and adds
# SDL's main, which calls SDL_RunApp (UIApplicationMain). In the linked
# executable both mains are local (t), -fvisibility=hidden.
assert_sdl_main() # <object or executable>
{
	if ! nm "$1" > "${tmp:?}/nm" 2>&1; then
		echo "nm failed on $1: $(head -n 1 "${tmp:?}/nm")"
		return 1
	fi
	if ! awk 'NF == 3 && ($2 == "T" || $2 == "t") && $3 == "_SDL_main" { f = 1 } END { exit !f }' "${tmp:?}/nm"; then
		echo "$1 defines no _SDL_main: main.c does not include SDL_main.h, so UIApplicationMain never runs"
		return 1
	fi
	if ! awk '$NF == "_SDL_RunApp" { f = 1 } END { exit !f }' "${tmp:?}/nm"; then
		echo "$1 has no _SDL_RunApp: its main is not SDL's, so UIApplicationMain never runs"
		return 1
	fi
}

# assert_first_keys <frame.o>: the line of Qcommon_LoadConfigs is among the object's strings
assert_first_keys()
{
	strings -a "$1" > "${tmp:?}/strings" 2>&1 || { echo "$1: strings failed"; return 1; }
	grep -F -x -e "bind_wasd look" "${tmp:?}/strings" >/dev/null || { echo "$1: a first start gets no W, A, S and D: there is no line \"bind_wasd look\""; return 1; }
}
# rm_main.o: the simulator's skips the apple5 floor (and says so), the
# device's refuses a device below it
assert_floor() # <object> sim|device
{
	if ! strings -a "$1" > "${tmp:?}/strings" 2>&1; then
		echo "strings failed on $1"
		return 1
	fi
	skip=0
	grep -F 'is not checked in the simulator' "${tmp:?}/strings" >/dev/null && skip=1
	refuse=0
	grep -F 'supports no Apple GPU family from apple' "${tmp:?}/strings" >/dev/null && refuse=1
	if [ "$2" = sim ] && [ "$skip" != 1 ]; then
		echo "$1 has no line that the simulator does not check the apple5 floor: RI_Init refuses the simulator's device"
		return 1
	fi
	if [ "$2" = device ] && [ "$skip" = 1 ]; then
		echo "$1 skips the apple5 floor in the device build: the simulator's guard leaks into it"
		return 1
	fi
	if [ "$2" = device ] && [ "$refuse" != 1 ]; then
		echo "$1 has no apple5 floor refusal in the device build"
		return 1
	fi
}

assert_signed() # <bundle>
{
	if ! codesign --verify --strict "$1" > "${tmp:?}/sig" 2>&1; then
		echo "$1 fails codesign --verify --strict: $(head -n 2 "${tmp:?}/sig" | tr '\n' ' ')"
		return 1
	fi
}

# otool -L output: MetalFX, and weak (the device's ref_metal runs on an
# iOS without it: rmb_metalfx.m checks for its classes)
assert_weak_metalfx() # <otool -L output>
{
	line=$(grep -F '/MetalFX.framework/MetalFX ' "$1") || line=
	if [ -z "$line" ]; then
		echo "the executable links no MetalFX"
		return 1
	fi
	case $line in
	*", weak)"*) ;;
	*) echo "the executable links MetalFX, but not weak: $line"; return 1 ;;
	esac
}

# the device's bundle as make leaves it: no signature, no profile
assert_unsigned() # <bundle>
{
	hit=$(cd "$1" && find . \( -name _CodeSignature -o -name embedded.mobileprovision \) | sort | tr '\n' ' ')
	if [ -n "$hit" ]; then
		echo "$1 is not the unsigned device bundle: it holds $hit"
		return 1
	fi
}

assert_no_data() # <bundle>
{
	hit=$(cd "$1" && find . \( -iname '*.pak' -o -name baseq2 \) | sort | head -n 5 | tr '\n' ' ')
	if [ -n "$hit" ]; then
		echo "$1 holds game data although no IOS_BUNDLE_DATA was given: $hit"
		return 1
	fi
}

# AR-11 (TASK345): which game data is copied is said in scripts/lib/ios-data.sh
# alone. A copy is a glob for the paks of baseq2, or a loop over the folders
assert_data_rule() # <iOS script>...
{
	hit=$(grep -nE '^[^#]*(baseq2["}]*/\*\.|in "?players video music)' "$@" /dev/null | head -n 1)
	[ -z "$hit" ] || { echo "a second copy of the data rule of scripts/lib/ios-data.sh: $hit"; return 1; }
}

# ---- the assertions on scratch mutants -----------------------------------

mutants=0
refused() # <name> <text its cause must hold> <assertion> <args>...
{
	name=$1
	want=$2
	shift 2
	if [ "$mskip" = 1 ]; then
		nskip=$((nskip + 1))
		return 0
	fi
	mutants=$((mutants + 1))
	if "$@" > "${tmp:?}/mut.out" 2>&1; then
		bad "mutant $name passed $1"
	elif ! grep -F -e "$want" "${tmp:?}/mut.out" >/dev/null; then
		bad "mutant $name was refused by $1 without naming its cause ($want): $(head -n 1 "${tmp:?}/mut.out")"
	fi
}
accepted() # <name> <assertion> <args>...
{
	name=$1
	shift
	if ! "$@" > "${tmp:?}/mut.out" 2>&1; then
		bad "the good sample $name was refused by $1: $(head -n 1 "${tmp:?}/mut.out")"
	fi
}

m=$tmp/mut
assert_data_rule scripts/ios-*.sh || bad "an iOS script does not take the data rule from the library"
# shellcheck disable=SC2016 # the script's text
for l in 'for f in "$data"/baseq2/*.pak; do' 'for d in players video music; do'; do
	echo "$l" > "${tmp:?}/rule.sh"
	refused "data rule: $l" "a second copy of the data rule" assert_data_rule "${tmp:?}/rule.sh"
done
mkdir -p "${m:?}/good.app" "${m:?}/data.app/baseq2" "${m:?}/signed.app"
cc_ios() { xcrun -sdk iphonesimulator clang -target "$target" -isysroot "$sdk" "$@"; }

printf 'int GetRefAPI(void) { return 1; }\nint rm_helper(void) { return 2; }\n' > "${m:?}/two.c"
printf 'extern char OBJC_CLASS_$_NSWindow;\nvoid *w(void) { return &OBJC_CLASS_$_NSWindow; }\n' > "${m:?}/appkit.c"
printf 'extern char OBJC_CLASS_$_NSString;\nvoid *s(void) { return &OBJC_CLASS_$_NSString; }\n' > "${m:?}/foundation.c"
printf 'int main(void) { return 0; }\n' > "${m:?}/main.c"
printf 'int SDL_main(int c, char **v) { (void)c; (void)v; return 0; }\n' > "${m:?}/sdlmain-only.c"
printf '%s\n' 'int SDL_RunApp(int c, char **v, int (*f)(int, char **), void *r);' \
	'int SDL_main(int c, char **v) { (void)c; (void)v; return 0; }' \
	'int main(int c, char **v) { return SDL_RunApp(c, v, SDL_main, 0); }' > "${m:?}/sdlmain.c"
printf '%s\n' 'const char *skip = "ref_metal: the device floor (apple%d) is not checked in the simulator";' \
	'const char *refuse = "ref_metal: the Metal device supports no Apple GPU family from apple%d on";' > "${m:?}/leak.c"
printf '%s\n' 'const char *refuse = "ref_metal: the Metal device supports no Apple GPU family from apple%d on";' > "${m:?}/floor.c"
printf '%s\n' 'const char *skip = "ref_metal: the device floor (apple%d) is not checked in the simulator";' > "${m:?}/skip.c"
if ! cc_ios -c "${m:?}/two.c" -o "${m:?}/two.o" > "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/appkit.c" -o "${m:?}/appkit.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/foundation.c" -o "${m:?}/foundation.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios "${m:?}/main.c" -o "${m:?}/signed.app/quake2" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/main.c" -o "${m:?}/main.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/sdlmain-only.c" -o "${m:?}/sdlmain-only.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/sdlmain.c" -o "${m:?}/sdlmain.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! cc_ios -c "${m:?}/skip.c" -o "${m:?}/skip.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! xcrun -sdk macosx clang -target arm64-apple-macos13.0 -c "${m:?}/two.c" -o "${m:?}/macos.o" >> "${m:?}/cc.out" 2>&1 \
	|| ! xcrun -sdk iphonesimulator ld -r -arch arm64 -exported_symbol _GetRefAPI "${m:?}/two.o" -o "${m:?}/one.o" >> "${m:?}/cc.out" 2>&1; then
	tail -n 5 "${m:?}/cc.out"
	echo "check-ios: the mutants could not be compiled for the simulator"
	exit 1
fi
cc_dev() { xcrun -sdk iphoneos clang -target "arm64-apple-ios$minos" -isysroot "$dsdk" "$@"; }
if [ -n "$dsdk" ]; then
	if ! cc_dev -c "${m:?}/leak.c" -o "${m:?}/leak.o" >> "${m:?}/cc.out" 2>&1 \
		|| ! cc_dev -c "${m:?}/floor.c" -o "${m:?}/floor.o" >> "${m:?}/cc.out" 2>&1; then
		tail -n 5 "${m:?}/cc.out"
		echo "check-ios: the mutants could not be compiled for a device"
		exit 1
	fi
else
	[ "${CHECK_IOS_REQUIRE:-0}" != 1 ] || bad "CHECK_IOS_REQUIRE=1 and there is no iOS device SDK (xcrun --sdk iphoneos --show-sdk-path)"
	echo "check-ios: device parts skipped: no iOS device SDK (xcrun --sdk iphoneos --show-sdk-path)"
fi

# (a)
printf '%s\n' "${m:?}/two.o" "${m:?}/macos.o" > "${m:?}/mixed.list"
printf '%s\n' "${m:?}/two.o" "${m:?}/one.o" > "${m:?}/ios.list"
refused "macOS object in the iOS tree" "macos.o is built for platform 1 " assert_platform "${m:?}/mixed.list"
accepted "simulator objects" assert_platform "${m:?}/ios.list"
# (b)
refused "renderer exporting a helper" "not only _GetRefAPI" assert_exports "${m:?}/two.o" _GetRefAPI
accepted "renderer exporting its entry point" assert_exports "${m:?}/one.o" _GetRefAPI
# (c)
mac_sdk=$(xcrun --sdk macosx --show-sdk-path 2>/dev/null) || mac_sdk=
tbd=$mac_sdk/System/Library/Frameworks/AppKit.framework/AppKit.tbd
appkit=$tmp/appkit.classes
if [ -n "$mac_sdk" ] && [ -f "$tbd" ]; then
	awk '/objc-classes:/ { f = 1; sub(/.*objc-classes:/, "") }
		f { l = $0; gsub(/[][,'"'"']/, " ", l); n = split(l, w, " "); for (i = 1; i <= n; i++) print w[i]; if ($0 ~ /\]/) f = 0 }' \
		"$tbd" | sort -u > "${appkit:?}"
fi
if [ ! -s "$appkit" ] || ! grep -x NSWindow "$appkit" >/dev/null; then
	echo "check-ios: no AppKit class list (NSWindow) from the macOS SDK's AppKit.tbd ($tbd)"
	exit 1
fi
printf '%s\n' "${m:?}/appkit.o" > "${m:?}/appkit.list"
printf '%s\n' "${m:?}/foundation.o" > "${m:?}/foundation.list"
refused "object referencing NSWindow" "references AppKit classes: NSWindow" assert_no_appkit "${m:?}/appkit.list" "$appkit"
accepted "object referencing NSString" assert_no_appkit "${m:?}/foundation.list" "$appkit"
# (d), on the template filled in here as the Makefile does
sed -e 's/@BUNDLE_ID@/org.example.check/g' -e 's/@VERSION@/1.0/g' -e "s/@PLATFORM@/iPhoneSimulator/g" \
	-e "s/@MIN_OS@/$minos/g" stuff/ios/Info.plist.in > "${m:?}/good.app/Info.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/noexe.plist"
plutil -remove CFBundleExecutable "${m:?}/noexe.plist"
refused "Info.plist without CFBundleExecutable" "CFBundleExecutable is (none)" assert_plist "${m:?}/noexe.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/nogm.plist"
plutil -remove GCSupportsGameMode "${m:?}/nogm.plist"
refused "Info.plist without GCSupportsGameMode" "GCSupportsGameMode is (none)" assert_plist "${m:?}/nogm.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/nolsgm.plist"
plutil -replace LSSupportsGameMode -bool NO "${m:?}/nolsgm.plist"
refused "Info.plist with LSSupportsGameMode off" "LSSupportsGameMode is false" assert_plist "${m:?}/nolsgm.plist"
for how in none false string nolist name flat; do
	cp "${m:?}/good.app/Info.plist" "${m:?}/pads.plist"
	case $how in
	none) plutil -remove GCSupportsControllerUserInteraction "${m:?}/pads.plist"; want="GCSupportsControllerUserInteraction is (none)" ;;
	false) plutil -replace GCSupportsControllerUserInteraction -bool NO "${m:?}/pads.plist"; want="GCSupportsControllerUserInteraction is false" ;;
	string) plutil -replace GCSupportsControllerUserInteraction -string true "${m:?}/pads.plist"; want="GCSupportsControllerUserInteraction is true of type string" ;;
	nolist) plutil -remove GCSupportedGameControllers "${m:?}/pads.plist"; want="GCSupportedGameControllers is (none)" ;;
	name) plutil -replace GCSupportedGameControllers -json '[{"ProfileName":"GCExtendedGamepad"}]' "${m:?}/pads.plist"; want='GCSupportedGameControllers is [{"ProfileName":"GCExtendedGamepad"}]' ;;
	flat) plutil -replace GCSupportedGameControllers -json '["ExtendedGamepad"]' "${m:?}/pads.plist"; want='GCSupportedGameControllers is ["ExtendedGamepad"]' ;;
	esac
	refused "Info.plist, game controllers: $how" "$want" assert_plist "${m:?}/pads.plist"
done
for how in none false string; do
	cp "${m:?}/good.app/Info.plist" "${m:?}/indirect.plist"
	case $how in
	none) plutil -remove UIApplicationSupportsIndirectInputEvents "${m:?}/indirect.plist" >/dev/null 2>&1 || true; want="is (none), not true" ;;
	false) plutil -replace UIApplicationSupportsIndirectInputEvents -bool NO "${m:?}/indirect.plist"; want="is false, not true" ;;
	string) plutil -replace UIApplicationSupportsIndirectInputEvents -string true "${m:?}/indirect.plist"; want="is of type string, not bool" ;;
	esac
	refused "Info.plist, indirect input events: $how" "UIApplicationSupportsIndirectInputEvents $want" assert_plist "${m:?}/indirect.plist"
done
cp "${m:?}/good.app/Info.plist" "${m:?}/nocat.plist"
plutil -replace LSApplicationCategoryType -string public.app-category.utilities "${m:?}/nocat.plist"
refused "Info.plist with a non-game category" "LSApplicationCategoryType is public.app-category.utilities" assert_plist "${m:?}/nocat.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/nosharing.plist"
plutil -remove UIFileSharingEnabled "${m:?}/nosharing.plist"
refused "Info.plist without UIFileSharingEnabled" "UIFileSharingEnabled is (none)" assert_plist "${m:?}/nosharing.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/noinplace.plist"
plutil -remove LSSupportsOpeningDocumentsInPlace "${m:?}/noinplace.plist"
refused "Info.plist without LSSupportsOpeningDocumentsInPlace" "LSSupportsOpeningDocumentsInPlace is (none)" assert_plist "${m:?}/noinplace.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/sharingoff.plist"
plutil -replace UIFileSharingEnabled -bool NO "${m:?}/sharingoff.plist"
refused "Info.plist with file sharing off" "UIFileSharingEnabled is false, not true" assert_plist "${m:?}/sharingoff.plist"
refused "Info.plist template unfilled" "template key: @BUNDLE_ID@" assert_plist stuff/ios/Info.plist.in
cp "${m:?}/good.app/Info.plist" "${m:?}/nofr.plist"
plutil -remove CADisableMinimumFrameDurationOnPhone "${m:?}/nofr.plist"
refused "Info.plist without CADisableMinimumFrameDurationOnPhone" "CADisableMinimumFrameDurationOnPhone is (none)" assert_plist "${m:?}/nofr.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/fr0.plist"
plutil -replace CADisableMinimumFrameDurationOnPhone -bool NO "${m:?}/fr0.plist"
refused "Info.plist with CADisableMinimumFrameDurationOnPhone false" "CADisableMinimumFrameDurationOnPhone is false" assert_plist "${m:?}/fr0.plist"
# (r) TASK247, the macOS bundle (make macos-app): its Info.plist, made from
# stuff/macos/Info.plist.in as the Makefile does, names the game and says
# the system may turn Game Mode on, and the Makefile lays the bundle out
# as the loaders expect (Contents/MacOS/ is the binary's directory:
# quake2, baseq2/game.dylib, ref_*.dylib and .metallib), under
# build/<release|debug>/, never in release/
assert_mac_plist() # <Info.plist>
{
	if ! plutil -lint -s "$1" > "${tmp:?}/lint" 2>&1; then
		echo "$1 fails plutil -lint: $(head -n 1 "${tmp:?}/lint")"
		return 1
	fi
	rc=0
	exe=$(plutil -extract CFBundleExecutable raw -o - "$1" 2>/dev/null) || exe="(none)"
	[ "$exe" = quake2 ] || { echo "$1: CFBundleExecutable is $exe, not quake2"; rc=1; }
	plat=$(plutil -extract CFBundleSupportedPlatforms.0 raw -o - "$1" 2>/dev/null) || plat="(none)"
	[ "$plat" = MacOSX ] || { echo "$1: CFBundleSupportedPlatforms is $plat, not MacOSX"; rc=1; }
	min=$(plutil -extract LSMinimumSystemVersion raw -o - "$1" 2>/dev/null) || min="(none)"
	[ "$min" = 14.0 ] || { echo "$1: LSMinimumSystemVersion is $min, not 14.0 (Game Mode needs macOS 14)"; rc=1; }
	for key in GCSupportsGameMode LSSupportsGameMode NSHighResolutionCapable; do
		v=$(plutil -extract "$key" raw -o - "$1" 2>/dev/null) || v="(none)"
		[ "$v" = true ] || { echo "$1: $key is $v, not true"; rc=1; }
	done
	cat=$(plutil -extract LSApplicationCategoryType raw -o - "$1" 2>/dev/null) || cat="(none)"
	[ "$cat" = public.app-category.action-games ] || { echo "$1: LSApplicationCategoryType is $cat, not public.app-category.action-games"; rc=1; }
	if grep -E '@[A-Z_]+@' "$1" >/dev/null; then
		echo "$1 holds a template key: $(grep -E -o '@[A-Z_]+@' "$1" | sort -u | tr '\n' ' ')"
		rc=1
	fi
	return $rc
}
assert_mac_layout() # <make -n macos-app output> <root: release|debug>
{
	rc=0
	app="build/$2/Portmanbeau Quake II.app"
	grep -F "cp 'build/macos-14.0/$2/bin/quake2' '$app/Contents/MacOS/quake2'" "$1" >/dev/null || { echo "the bundle's executable is not copied to $app/Contents/MacOS/quake2"; rc=1; }
	grep -F "cp 'build/macos-14.0/$2/bin/baseq2/game.dylib' '$app/Contents/MacOS/baseq2/game.dylib'" "$1" >/dev/null || { echo "baseq2/game.dylib is not copied to $app/Contents/MacOS/baseq2/"; rc=1; }
	grep -F "$app/Contents/Info.plist" "$1" >/dev/null || { echo "no $app/Contents/Info.plist"; rc=1; }
	# the copy names the build's directory; the removal before it, the bundle's
	grep -F "'build/macos-14.0/$2/bin'/ref_*.dylib" "$1" >/dev/null || { echo "the renderer libraries are not copied beside the executable"; rc=1; }
	grep -F "'build/macos-14.0/$2/bin'/ref_*.metallib" "$1" >/dev/null || { echo "the shader library is not copied beside the executable"; rc=1; }
	grep -E "(^|[^/a-z])(release|debug)/Portmanbeau Quake II\.app" "$1" >/dev/null && { echo "the bundle is written into release/ or debug/"; rc=1; }
	# with -portable, Contents/MacOS/baseq2/ holds the player's config.cfg
	# and saves: a rebuild replaces files by name, never a directory, so no
	# rm with a recursive flag (-r, -R, in a combined flag, --recursive)
	# names anything in the bundle, whatever its quoting or path, nor rm's (/bin/rm)
	grep -E "(^|[[:space:];&|(/])rm([[:space:]]+-[^[:space:]]*)*[[:space:]]+(-[A-Za-z]*[rR][A-Za-z]*|--recursive)([[:space:]]|$)" "$1" |
		grep -F 'Portmanbeau Quake II.app' >/dev/null &&
		{ echo "the bundle or a directory in it is removed recursively (the -portable saves live there)"; rc=1; }
	return $rc
}
sed -e 's/@BUNDLE_ID@/org.example.check/g' -e 's/@VERSION@/1.0/g' -e 's/@MIN_OS@/14.0/g' stuff/macos/Info.plist.in > "${m:?}/mac.plist"
accepted "macOS Info.plist" assert_mac_plist "${m:?}/mac.plist"
for key in GCSupportsGameMode LSSupportsGameMode LSApplicationCategoryType NSHighResolutionCapable; do
	cp "${m:?}/mac.plist" "${m:?}/mac-no.plist"
	plutil -remove "$key" "${m:?}/mac-no.plist"
	refused "macOS Info.plist without $key" "$key is (none)" assert_mac_plist "${m:?}/mac-no.plist"
done
cp "${m:?}/mac.plist" "${m:?}/mac-off.plist"
plutil -replace LSSupportsGameMode -bool NO "${m:?}/mac-off.plist"
refused "macOS Info.plist with LSSupportsGameMode off" "LSSupportsGameMode is false" assert_mac_plist "${m:?}/mac-off.plist"
refused "macOS Info.plist template unfilled" "template key: @BUNDLE_ID@" assert_mac_plist stuff/macos/Info.plist.in
cp "${m:?}/mac.plist" "${m:?}/mac-min.plist"
plutil -remove LSMinimumSystemVersion "${m:?}/mac-min.plist"
refused "macOS Info.plist without LSMinimumSystemVersion" "LSMinimumSystemVersion is (none)" assert_mac_plist "${m:?}/mac-min.plist"
for root in release debug; do
	dbg=
	[ "$root" = debug ] && dbg=DEBUG=1
	if ! make -n $dbg macos-app > "${m:?}/mac-$root.make" 2>&1; then
		bad "make -n macos-app $dbg failed: $(tail -n 1 "${m:?}/mac-$root.make")"
		continue
	fi
	accepted "make -n $dbg macos-app" assert_mac_layout "${m:?}/mac-$root.make" "$root"
done
sed -e "s|'build/release/Portmanbeau Quake II.app/Contents/MacOS/quake2'|'release/Portmanbeau Quake II.app/Contents/MacOS/quake2'|" "${m:?}/mac-release.make" > "${m:?}/mac-bad.make"
refused "bundle written into release/" "the bundle's executable is not copied" assert_mac_layout "${m:?}/mac-bad.make" release
{ cat "${m:?}/mac-release.make"; echo "cp 'release/quake2' 'release/Portmanbeau Quake II.app/Contents/MacOS/quake2'"; } > "${m:?}/mac-bad.make"
refused "bundle also written into release/" "the bundle is written into release/ or debug/" assert_mac_layout "${m:?}/mac-bad.make" release
for root in release debug; do
	a="build/$root/Portmanbeau Quake II.app"
	for l in "rm -rf '$a'" "rm -rf '$a/Contents'" "rm -rf '$a/Contents/MacOS'" "rm -rf \"$a\"" \
		"rm -rf '$a'/Contents" "rm -rf '$a/Contents/MacOS/baseq2'" "rm --recursive --force '$a'" "rm -f -R '$a'" "/bin/rm -rf '$a'"; do
		{ printf '%s\n' "$l"; cat "${m:?}/mac-$root.make"; } > "${m:?}/mac-bad.make"
		refused "bundle removed recursively: $l" "is removed recursively" assert_mac_layout "${m:?}/mac-bad.make" "$root"
	done
done
sed -e "s|baseq2/game.dylib' 'build|baseq2/other.dylib' 'build|" "${m:?}/mac-release.make" > "${m:?}/mac-bad.make"
refused "bundle without game.dylib" "baseq2/game.dylib is not copied" assert_mac_layout "${m:?}/mac-bad.make" release
# the copy alone loses its file; the removal of an older one stays
sed -e "s|/bin'/ref_\*\.metallib|/bin'/ref_x.metallib|" "${m:?}/mac-release.make" > "${m:?}/mac-bad.make"
refused "bundle without the shader library" "the shader library is not copied" assert_mac_layout "${m:?}/mac-bad.make" release
sed -e "s|/bin'/ref_\*\.dylib|/bin'/ref_x.dylib|" "${m:?}/mac-release.make" > "${m:?}/mac-bad.make"
refused "bundle without the renderers" "the renderer libraries are not copied" assert_mac_layout "${m:?}/mac-bad.make" release
# both go into a single-quoted sed expression: a quote would end it
refused "MACOS_BUNDLE_ID with a quote" "MACOS_BUNDLE_ID may hold letters" make -n macos-app "MACOS_BUNDLE_ID=x'y"
refused "MACOS_MIN with a quote" "MACOS_MIN must be a version" make -n macos-app "MACOS_MIN=14.0'"
for t in Info-tvos Info-visionos; do
	sed -e 's/@BUNDLE_ID@/org.example.check/g' -e 's/@VERSION@/1.0/g' -e 's/@PLATFORM@/x/g' -e 's/@MIN_OS@/1.0/g' "stuff/ios/$t.plist.in" > "${m:?}/$t.plist"
	for key in GCSupportsGameMode LSSupportsGameMode; do
		v=$(plutil -extract "$key" raw -o - "${m:?}/$t.plist" 2>/dev/null) || v="(none)"
		[ "$v" = true ] || bad "$t.plist.in: $key is $v, not true"
	done
	cat=$(plutil -extract LSApplicationCategoryType raw -o - "${m:?}/$t.plist" 2>/dev/null) || cat="(none)"
	[ "$cat" = public.app-category.action-games ] || bad "$t.plist.in: LSApplicationCategoryType is $cat"
done
make -n > "${m:?}/default.make" 2>&1 || bad "make -n failed: $(tail -n 1 "${m:?}/default.make")"
if grep -E "(Portmanbeau Quake II|Quake2)\.app" "${m:?}/default.make" >/dev/null; then
	bad "the default make builds an app"
fi
cp "${m:?}/good.app/Info.plist" "${m:?}/noportrait.plist"
plutil -remove UISupportedInterfaceOrientations.2 "${m:?}/noportrait.plist"
refused "Info.plist without portrait" "not landscape left and right and portrait" assert_plist "${m:?}/noportrait.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/upsidedown.plist"
plutil -insert UISupportedInterfaceOrientations.3 -string UIInterfaceOrientationPortraitUpsideDown "${m:?}/upsidedown.plist"
refused "Info.plist offering portrait upside down" "not landscape left and right and portrait" assert_plist "${m:?}/upsidedown.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/oneside.plist"
plutil -remove UISupportedInterfaceOrientations.1 "${m:?}/oneside.plist"
refused "Info.plist offering one landscape only" "not landscape left and right and portrait" assert_plist "${m:?}/oneside.plist"
cp "${m:?}/good.app/Info.plist" "${m:?}/noori.plist"
plutil -remove UISupportedInterfaceOrientations "${m:?}/noori.plist"
refused "Info.plist with no orientations" "not landscape left and right and portrait" assert_plist "${m:?}/noori.plist"
accepted "Info.plist filled in" assert_plist "${m:?}/good.app/Info.plist"
# (e)
printf '%s\n' "cc -c -O2 -target $target -isysroot $sdk src/x.c -o build/x.o" > "${m:?}/ioscmds.txt"
printf '%s\n' "cc -c -O2 -arch arm64 src/x.c -o build/release/x.o" \
	"cc -c third_party/SDL3/src/main/ios/x.m -o build/release/sdl3/main/ios/x.o" > "${m:?}/maccmds.txt"
refused "iOS target in a macOS command" "-target" assert_macos_cmds "${m:?}/ioscmds.txt"
printf '%s\n' "xcrun -sdk iphonesimulator metal -c x.metal -o x.air" > "${m:?}/iosmetal.txt"
refused "iOS SDK in a macOS shader command" "iphonesimulator" assert_macos_cmds "${m:?}/iosmetal.txt"
accepted "macOS command" assert_macos_cmds "${m:?}/maccmds.txt"
# (f)
printf '%s\n' "cc -c -O2 -DUSE_XDG -o build/ios/obj-metal/client/a.o a.c" > "${m:?}/ios.n"
printf '%s\n' "cc -c -O2 -o build/ios/obj-metal/client/a.o a.c" > "${m:?}/objects.n"
refused "ios_objects compiling without a flag of ios" "another command than ios" assert_same_compiles "${m:?}/objects.n" "${m:?}/ios.n"
accepted "ios_objects compiling as ios" assert_same_compiles "${m:?}/ios.n" "${m:?}/ios.n"
# (g)
refused "executable without the entry points" "_GetRefAPI is not defined" assert_entry_points "${m:?}/signed.app/quake2"
# (h)
printf '%s\n' "x:" "	/System/Library/Frameworks/AppKit.framework/AppKit (compatibility version 45.0.0)" > "${m:?}/appkit.L"
printf '%s\n' "x:" "	@rpath/ref_metal.dylib (compatibility version 0.0.0)" > "${m:?}/ref.L"
printf '%s\n' "x:" "	/System/Library/Frameworks/UIKit.framework/UIKit (compatibility version 1.0.0)" > "${m:?}/uikit.L"
refused "executable linking AppKit" "/AppKit.framework/" assert_libs "${m:?}/appkit.L"
refused "executable linking ref_metal.dylib" "ref_metal.dylib" assert_libs "${m:?}/ref.L"
accepted "executable linking UIKit" assert_libs "${m:?}/uikit.L"
# (i): a bundle signed as the Makefile signs it, and the same bundle changed
# after signing. macOS guards a signed app against being modified, so nothing
# writes into signed.app: changed.app is put together from a plist that is
# already altered and the first bundle's signature and executable (FIX353)
cp "${m:?}/good.app/Info.plist" "${m:?}/signed.app/Info.plist"
if ! codesign --force --sign - --timestamp=none "${m:?}/signed.app" > "${m:?}/sign.out" 2>&1; then
	head -n 3 "${m:?}/sign.out"
	echo "check-ios: codesign cannot sign a bundle ad hoc"
	exit 1
fi
accepted "bundle signed ad hoc" assert_signed "${m:?}/signed.app"
cp "${m:?}/good.app/Info.plist" "${m:?}/changed.plist"
plutil -replace CFBundleName -string changed "${m:?}/changed.plist"
mkdir "${m:?}/changed.app"
cp "${m:?}/changed.plist" "${m:?}/changed.app/Info.plist"
cp -R "${m:?}/signed.app/_CodeSignature" "${m:?}/signed.app/quake2" "${m:?}/changed.app/"
refused "bundle changed after signing" "invalid Info.plist (plist or signature have been modified)" assert_signed "${m:?}/changed.app"
accepted "signed bundle, not written to after signing" assert_signed "${m:?}/signed.app"
# (j)
: > "${m:?}/data.app/baseq2/smoke.pak"
refused "bundle with a .pak but no IOS_BUNDLE_DATA" "smoke.pak" assert_no_data "${m:?}/data.app"
accepted "bundle without data" assert_no_data "${m:?}/good.app"
# (k)
refused "main.o built from int main(void)" "defines no _SDL_main" assert_sdl_main "${m:?}/main.o"
refused "main.o defining SDL_main without SDL's main" "has no _SDL_RunApp" assert_sdl_main "${m:?}/sdlmain-only.o"
accepted "main.o of SDL_main.h's shape" assert_sdl_main "${m:?}/sdlmain.o"
# (l)
refused "simulator rm_main.o without the floor line" "does not check the apple5 floor" assert_floor "${m:?}/two.o" sim
refused "device rm_main.o without the floor refusal" "no apple5 floor refusal" assert_floor "${m:?}/two.o" device
accepted "simulator rm_main.o" assert_floor "${m:?}/skip.o" sim
# (s): the literals of a CreateSDLWindow that sets the hint to <value>
hint_obj() # <name> <value>
{
	printf 'const char *n(void) { return "SDL_ORIENTATIONS"; }\nconst char *v(void) { return "%s"; }\n' "$2" > "${m:?}/$1.c"
	cc_ios -c "${m:?}/$1.c" -o "${m:?}/$1.o" > "${m:?}/cc.out" 2>&1 || bad "$1.c does not compile: $(head -n 1 "${m:?}/cc.out")"
}
hint_obj hint-good "LandscapeLeft LandscapeRight Portrait"
hint_obj hint-landscape "LandscapeLeft LandscapeRight"
hint_obj hint-upsidedown "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown"
refused "glimp_sdl3.o with no orientation hint" "the orientation hint is not set" assert_hint "${m:?}/two.o"
refused "orientation hint without Portrait" "the orientation hint is not LandscapeLeft LandscapeRight Portrait" assert_hint "${m:?}/hint-landscape.o"
refused "orientation hint with PortraitUpsideDown" "the orientation hint is not LandscapeLeft LandscapeRight Portrait" assert_hint "${m:?}/hint-upsidedown.o"
accepted "orientation hint" assert_hint "${m:?}/hint-good.o"
# (t)
printf 'const char *f(void) { return "bind_wasd look\\nexec autoexec.cfg\\n"; }\n' > "${m:?}/keys.c"
cc_ios -c "${m:?}/keys.c" -o "${m:?}/keys.o" > "${m:?}/cc.out" 2>&1 || bad "keys.c does not compile: $(head -n 1 "${m:?}/cc.out")"
refused "frame.o without the keys of a first start" "a first start gets no W, A, S and D" assert_first_keys "${m:?}/two.o"
accepted "frame.o with them" assert_first_keys "${m:?}/keys.o"
if [ -n "$dsdk" ]; then
	refused "device rm_main.o with the simulator's guard" "the simulator's guard leaks" assert_floor "${m:?}/leak.o" device
	accepted "device rm_main.o" assert_floor "${m:?}/floor.o" device
	# (o): a simulator object among the device's
	printf '%s\n' "${m:?}/floor.o" "${m:?}/two.o" > "${m:?}/devmixed.list"
	printf '%s\n' "${m:?}/floor.o" "${m:?}/leak.o" > "${m:?}/dev.list"
	refused "simulator object in the device tree" "two.o is built for platform 7 minos $minos, not platform 2 (IOS)" assert_platform "${m:?}/devmixed.list" 2
	refused "device object in the simulator tree" "floor.o is built for platform 2 minos $minos, not platform 7 (IOSSIMULATOR)" assert_platform "${m:?}/dev.list"
	accepted "device objects" assert_platform "${m:?}/dev.list" 2
	sed -e 's/@BUNDLE_ID@/org.example.check/g' -e 's/@VERSION@/1.0/g' -e "s/@PLATFORM@/iPhoneOS/g" \
		-e "s/@MIN_OS@/$minos/g" stuff/ios/Info.plist.in > "${m:?}/device.plist"
	refused "simulator Info.plist for a device" "is iPhoneSimulator, not iPhoneOS" assert_plist "${m:?}/good.app/Info.plist" iPhoneOS
	refused "device Info.plist for the simulator" "is iPhoneOS, not iPhoneSimulator" assert_plist "${m:?}/device.plist"
	accepted "device Info.plist" assert_plist "${m:?}/device.plist" iPhoneOS
fi
# (q)
printf '%s\n' "x:" "	/System/Library/Frameworks/Metal.framework/Metal (compatibility version 1.0.0, current version 1.0.0)" > "${m:?}/nofx.L"
printf '%s\n' "x:" "	/System/Library/Frameworks/MetalFX.framework/MetalFX (compatibility version 1.0.0, current version 1.0.0)" > "${m:?}/strongfx.L"
printf '%s\n' "x:" "	/System/Library/Frameworks/MetalFX.framework/MetalFX (compatibility version 1.0.0, current version 1.0.0, weak)" > "${m:?}/weakfx.L"
refused "device executable without MetalFX" "links no MetalFX" assert_weak_metalfx "${m:?}/nofx.L"
refused "device executable linking MetalFX strong" "MetalFX, but not weak" assert_weak_metalfx "${m:?}/strongfx.L"
accepted "device executable linking MetalFX weak" assert_weak_metalfx "${m:?}/weakfx.L"
mkdir -p "${m:?}/profiled.app"
: > "${m:?}/profiled.app/embedded.mobileprovision"
refused "device bundle signed by make" "holds ./_CodeSignature" assert_unsigned "${m:?}/signed.app"
refused "device bundle with a profile" "holds ./embedded.mobileprovision" assert_unsigned "${m:?}/profiled.app"
accepted "unsigned device bundle" assert_unsigned "${m:?}/good.app"

# ---- the build -----------------------------------------------------------

tree=$tmp/tree
mkdir -p "${tree:?}/third_party" "${tree:?}/stuff"
cp -R Makefile src "${tree:?}/"
cp -R stuff/ios "${tree:?}/stuff/"
# rm_rtsunscene.c .incbin's the sun table by a path from the top directory (TASK56)
mkdir -p "${tree:?}/scripts/rt"
cp scripts/rt/sun-angles.txt "${tree:?}/scripts/rt/"
cp third_party/sdl3.make "${tree:?}/third_party/"
ln -s "$PWD/third_party/SDL3" "${tree:?}/third_party/SDL3"
root=$tree/build/ios-iphonesimulator/release
mk() { make -C "${tree:?}" "$@"; }

# (m): each refused at parse time, naming its cause, never evaluated
mk_refused() # <name> <text its cause must hold> <make arguments>...
{
	name=$1
	want=$2
	shift 2
	if [ "$mskip" = 1 ]; then
		nskip=$((nskip + 1))
		return 0
	fi
	mutants=$((mutants + 1))
	if mk -n ios_objects IOS_SDK=iphonesimulator METAL_SHADERS=no "$@" > "${tmp:?}/mk.out" 2>&1; then
		bad "make accepted $name: $*"
	elif ! grep -F -e "$want" "${tmp:?}/mk.out" >/dev/null; then
		bad "make refused $name without naming its cause ($want): $(tail -n 1 "${tmp:?}/mk.out")"
	fi
	if grep -x EVALUATED "${tmp:?}/mk.out" >/dev/null; then
		bad "make evaluated $name as make text: $*"
	fi
}
under="must not be release/ or debug/"
meta="must be one path of letters"
mk_refused "IOS_ROOT release" "$under" IOS_ROOT=release
mk_refused "IOS_ROOT debug/x" "$under" IOS_ROOT=debug/x
mk_refused "IOS_ROOT \$PWD/release" "$under" IOS_ROOT="$tree/release"
mk_refused "IOS_ROOT ./build/../release" "$under" IOS_ROOT=./build/../release
mk_refused "IOS_ROOT ./././release" "$under" IOS_ROOT=./././release
# letter case: the default APFS volume ignores it, and release/ and debug/
# do not exist in this tree
[ ! -e "${tree:?}/release" ] && [ ! -e "${tree:?}/debug" ] || bad "the scratch tree holds a release/ or debug/"
mk_refused "IOS_ROOT RELEASE" "$under" IOS_ROOT=RELEASE
mk_refused "IOS_ROOT Release/sub" "$under" IOS_ROOT=Release/sub
mk_refused "IOS_ROOT Debug" "$under" IOS_ROOT=Debug
ln -s "$tree" "${tmp:?}/tree-link"
mk_refused "IOS_ROOT through a symlink" "$under" IOS_ROOT="$tmp/tree-link/debug/sub"
mk_refused "IOS_ROOT with make text" "$meta" IOS_ROOT="$tmp/a\$(info EVALUATED)b"
mk_refused "IOS_ROOT with a glob" "$meta" IOS_ROOT="$tmp/*"
mk_refused "IOS_ROOT with [" "$meta" IOS_ROOT="$tmp/a[b]"
mk_refused "IOS_ROOT with ;" "$meta" IOS_ROOT="$tmp/a;b"
mk_refused "IOS_ROOT with a quote" "$meta" IOS_ROOT="$tmp/a'b"
mk_refused "IOS_ROOT with a space" "$meta" IOS_ROOT="$tmp/a b"
mk_refused "IOS_ROOT as an option" "$meta" IOS_ROOT=-rf
mk_refused "IOS_BUNDLE_DATA with make text" "IOS_BUNDLE_DATA $meta" IOS_BUNDLE_DATA="$tmp/a\$(info EVALUATED)b"
mk_refused "IOS_BUNDLE_DATA with a glob" "IOS_BUNDLE_DATA $meta" IOS_BUNDLE_DATA="$tmp/a?b"
mk_refused "IOS_BUNDLE_DATA with a backquote" "IOS_BUNDLE_DATA $meta" IOS_BUNDLE_DATA="$tmp/a\`b"
mk_refused "IOS_BUNDLE_DATA with a quote" "IOS_BUNDLE_DATA $meta" IOS_BUNDLE_DATA="$tmp/a'b"
# an empty or blank one would give the Info.plist an empty value (TASK328);
# make drops a blank on its command line, so the blank comes from the environment;
# unset after the case, since sh keeps an assignment in front of a function call
mk_refused "an empty IOS_BUNDLE_ID" "IOS_BUNDLE_ID may hold letters, digits, dots and hyphens only, not \"\"" IOS_BUNDLE_ID=
mk_refused "an empty IOS_MIN" "IOS_MIN must be a version such as 17.0, not \"\"" IOS_MIN=
export IOS_BUNDLE_ID=" "
mk_refused "a blank IOS_BUNDLE_ID" "IOS_BUNDLE_ID may hold letters, digits, dots and hyphens only, not \" \""
unset IOS_BUNDLE_ID
export IOS_MIN=" "
mk_refused "a blank IOS_MIN" "IOS_MIN must be a version such as 17.0, not \" \""
unset IOS_MIN
if ! mk -n ios_objects IOS_SDK=iphonesimulator METAL_SHADERS=no IOS_ROOT="$tmp/elsewhere/ios" IOS_BUNDLE_DATA="$tmp/data-ok" > "${tmp:?}/mk.out" 2>&1; then
	bad "make refused an IOS_ROOT and IOS_BUNDLE_DATA outside the tree: $(tail -n 1 "${tmp:?}/mk.out")"
fi

# (n) and (p), side by side (PERF8): the smoke's self-test is one job of a
# make, and the device's self-test and then each of its mutants, one after
# another, are the other. Both mostly wait, for bounds and for fakes that hang,
# so the two keep less than one CPU busy. Each writes its output and, at its
# end, its status to files that are judged below in the order they always were;
# one with no status did not run to its end, and is a failure.
#
# deploy (TASK329): for each mutant a copy of the script with one line changed,
# and the one case of the self-test that must refuse it. dev is the tree a
# copy is made from
mkdir -p "${tmp:?}/dev/scripts/bench/core" "${tmp:?}/dev/stuff/ios" "${tmp:?}/dm"
cp -R scripts/lib "${tmp:?}/dev/scripts/"
cp scripts/bench/core/common.sh "${tmp:?}/dev/scripts/bench/core/"
cp -R stuff/ios/profile-app "${tmp:?}/dev/stuff/ios/"
cp Makefile "${tmp:?}/dev/" # the self-test takes the rules for the app's folder from it
cp scripts/ios-device.sh "${tmp:?}/dev/scripts/ios-device.sh"
# the resolved scratch directory: behind a link (/var) a path that a mutant
# prints is named by another message of the self-test
devtmp=$(cd "${tmp:?}" && pwd -P)
ndm=0
: > "${tmp:?}/dm/list"
# dev_item <case>: one more copy of dev for that case, dm/<ndm>, to be changed
dev_item()
{
	ndm=$((ndm + 1))
	cp -R "${tmp:?}/dev" "${tmp:?}/dm/$ndm"
	printf '%s\n' "$1" > "${tmp:?}/dm/$ndm.case"
}
# dev_judge <refused|accepted> <name> <text its cause must hold, or nothing>:
# how the last copy's run is judged; without the mutants no copy is run
dev_judge()
{
	[ "$1" = accepted ] && [ "$mskip" = 1 ] && return 0
	printf '%s\n' "$1" > "${tmp:?}/dm/$ndm.how"
	printf '%s\n' "$2" > "${tmp:?}/dm/$ndm.name"
	printf '%s\n' "$3" > "${tmp:?}/dm/$ndm.want"
	echo "$ndm" >> "${tmp:?}/dm/list"
}
dev_refused() # <case> <text its cause must hold> <old text> <new text>
{
	dev_item "$1"
	python3 -I -c 'import sys
s = open(sys.argv[1]).read()
if s.count(sys.argv[3]) != 1: sys.exit("not once in the script: " + sys.argv[3])
open(sys.argv[2], "w").write(s.replace(sys.argv[3], sys.argv[4]))' scripts/ios-device.sh "${tmp:?}/dm/$ndm/scripts/ios-device.sh" "$3" "$4" ||
		bad "the mutant for $1 cannot be made"
	dev_judge refused "device: $1" "FAIL $1: $2"
}
# ran <files>: the output and the status of a run of the make below
ran()
{
	[ -s "$1.st" ] || { echo "it did not run to its end"; return 1; }
	cat "$1.out"
	return "$(cat "$1.st")"
}
dev_item deploy-ok
dev_judge accepted "device: one case" ""
dev_item deploy-int-hang
dev_judge accepted "device: a case that needs another's folder" ""
dev_item no-such-case
dev_judge refused "device: an unknown case" "no case is named no-such-case"
# a cut whose rule would write to /Quake2.app: refused before the first case. The case asked for runs no make
dev_item no-command
sed 's/^IOS_APP := $(IOS_ROOT)/IOS_APP := $(IOS_OUT)/' Makefile > "${tmp:?}/dm/$ndm/Makefile"
dev_judge refused "device: the scratch Makefile" "would not write to"
# shellcheck disable=SC2016 # the script's text, not this one's variables
{
	dev_refused sign-after-killed-codesign "it exited 1" '	unsign=1
	rm -f "${app:?}/quake2.cstemp"' '	unsign=1'
	dev_refused sign-codesign-hangs "the bundle is left" '		rm -f "${app:?}/quake2.cstemp"
	fi' '	fi'
	dev_refused sign-says-prompt "its output does not hold" 'if ! prompting "$sign_s"' 'if ! bounded "$sign_s"'
	dev_refused deploy-two-devices "its output does not hold" 'if [ "$found" != 1 ]; then' 'if [ "$found" = 0 ]; then'
	dev_refused deploy-no-profile "it exited 0" '[[ "$end" > "$now" ]] || continue' ':'
	dev_refused deploy-longest-profile "its output does not hold" 'if [[ "$end" > "$profile_end" ]]; then' 'if true; then'
	dev_refused deploy-no-profile "its output does not hold" '[ -n "$renew" ] || die "no unexpired' 'true || die "no unexpired'
	dev_refused deploy-same-size "its output does not hold" '"$(stat -L -f %z "$f") $name"' '"0 $name"'
	# the folders it copies are the library's (TASK345): one more folder there is refused by the same case
	dev_item deploy-ok
	sed 's/echo "players video music"/echo "save players video music"/' scripts/lib/ios-data.sh > "${tmp:?}/dm/$ndm/scripts/lib/ios-data.sh" ||
		bad "the mutant for deploy-ok cannot be made"
	dev_judge refused "device: deploy-ok" "FAIL deploy-ok: its calls are not the expected ones"
	dev_refused deploy-skip-all "it exited" 'if skipped "$1"; then' 'if false; then'
	dev_refused deploy-debug-env "its output does not hold" '*) app=$repo/$built ;;' '*) ;;'
	dev_refused deploy-named-not-there "it exited 0" '|| die "the app that the build names is not there: nothing is signed"' '|| app=$repo/build/ios-iphoneos/release/Quake2.app'
	dev_refused deploy-root-names-id "its output does not hold" '*/Quake2.app|Quake2.app) appn=Quake2.app' '*/Quake2.app|Quake2.app) appn=${app#"$repo"/}'
	dev_refused deploy-app-names-team "its output does not hold" 'name_app #' 'appn=${app#"$repo"/} #'
	dev_refused deploy-fails-names-team "its output does not hold" '		hide_paths' '		:'
	dev_refused deploy-refused-names-team "it printed the identity" "rest=\${rest%%', not \"'*}" ':'
	dev_refused deploy-profile-not-copied "it printed the identity" 'embedded.mobileprovision" 2> /dev/null ||' 'embedded.mobileprovision" ||'
	dev_refused deploy-paths "a line is not the one expected" '*..*.[chm]|*..*.metal) m="<path>/${m##*/}" ;;' ''
	dev_refused deploy-paths "it printed the identity" '*..*.[chm]|*..*.metal) m="<path>/${m##*/}" ;;' '*..*.[chm]|*..*.metal) ;;'
	dev_refused deploy-paths "a line is not the one expected" "*..*) m='<path>' ;;" ''
	dev_refused deploy-paths "a line is not the one expected" '*.[chm]|*.metal|*.o|' '*.o|'
	dev_refused deploy-paths "it printed the identity" "'<app>'|'<app>'/*)" "'<app>'*)"
	dev_refused deploy-paths "it printed the identity" '"$appn"|"$appn"/*)' '"$appn"*)'
	dev_refused deploy-renew-no-template "it printed a path in the scratch root" '"${tmp:?}/profile-app" 2> /dev/null' '"${tmp:?}/profile-app"'
	dev_refused deploy-build-fails "it printed the identity" ' || hide "$IOS_BUNDLE_ID" '"'<bundle identifier>'" ''
	dev_refused deploy-copy-fails "the data folder is not printed" "do hide \"\$v\" '<data>'; done" 'do :; done'
	dev_refused deploy-data-spellings "a spelling of the data folder is printed" 'for v in "$data_p" "${data_p// /%20}" "$data"' 'for v in "$data"'
	dev_refused sign-unknown-text "it printed a certificate's name" '[ -n "$hidden" ] || echo '"'ios-device: codesign said" 'echo "$line"; [ -n "$hidden" ] || echo '"'ios-device: codesign said"
	dev_refused sign-resign-fails "its output does not hold" "'no identity found'|" ""
	dev_refused sign-ambiguous-1 "its output does not hold" "*'ambiguous (matches '*|" ""
	dev_refused deploy-renew-other-certificate "it printed a certificate's name" '	local log=$tmp/renew.out why' '	local log=$tmp/renew.out why; cat "$log"'
	dev_refused deploy-renew-hangs "it printed a certificate's name" '	local log=$tmp/renew.out why' '	local log=$tmp/renew.out why; cat "$log"'
	dev_refused deploy-unusable-identity "its output does not hold" "*'this identity cannot be used for signing code')" "'')"
	dev_refused deploy-relative-data "the relative data folder garbles" 'case $data in /*) ;; *) data=$data_p ;; esac' ':'
	dev_refused deploy-other-team "its output does not hold" 'if [ -n "$team" ] && [ "$(plutil' 'if false && [ "$(plutil'
	dev_refused deploy-no-profile-of-team "its output does not hold" "other_team=' for the team" "unused=' for the team"
	dev_refused deploy-renew-unregistered "its output does not hold" 'elif grep -q -F "registered in your developer account" "$log"' 'elif false'
	dev_refused deploy-renew-no-device "its output does not hold" 'elif grep -q -F "matching the provided destination specifier" "$log"' 'elif false'
	dev_refused deploy-renew-unregistered "its output does not hold" 'die "the profile was not renewed: $why. $by_hand"' 'die "the profile was not renewed: $why"'
	dev_refused deploy-renew-by-hand "the printed command did not build the copy" 'xcodebuild -project DIRECTORY/Placeholder.xcodeproj -scheme Placeholder -destination id=DEVICE' 'xcodebuild -project stuff/ios/profile-app/Placeholder.xcodeproj -scheme Placeholder -destination id=DEVICE'
	dev_refused deploy-install-names-team "its output does not hold" "hide \"\$team\" '<team>'" ':'
	dev_refused deploy-install-names-device "its output does not hold" "hide \"\$devname\" '<device>'" ':'
	dev_refused deploy-install-names-device-id "its output does not hold" "hide \"\$devid\" '<device>'" ':'
	dev_refused deploy-install-over-other-team "its output does not hold" '|| [ -z "$IOS_BUNDLE_ID" ] || hide_app_team' '|| :'
	dev_refused deploy-unpaired-device "its output does not hold" 'unpaired:*|' ''
}
[ "$mskip" != 1 ] || : > "${tmp:?}/dm/torun"
[ "$mskip" = 1 ] || cp "${tmp:?}/dm/list" "${tmp:?}/dm/torun"
# the two jobs. -j has no number, so make opens no pipe of job slots that a
# process a case leaves could hold (docs/runbook/PERF8.md, slice 3); there are
# two jobs, so two run at a time. No self-test sees the variables of this make
cat > "${tmp:?}/two.sh" <<'EOF'
# <sim|dev> <scratch directory>
unset MAKEFLAGS MFLAGS MAKELEVEL MAKEOVERRIDES D
tmp=$2
one() # <files> <command>...
{
	f=$1 st=0
	shift
	"$@" > "$f.out" 2>&1 || st=$?
	echo "$st" > "$f.st"
}
case $1 in
sim) one "${tmp:?}/sim" bash scripts/ios-sim.sh selftest ;;
dev)
	one "${tmp:?}/device" bash scripts/ios-device.sh --selftest
	while read -r n; do
		read -r c < "${tmp:?}/dm/$n.case"
		one "${tmp:?}/dm/$n" env TMPDIR="$tmp" bash "${tmp:?}/dm/$n/scripts/ios-device.sh" --selftest "$c" < /dev/null
	done < "${tmp:?}/dm/torun"
	;;
esac
EOF
# shellcheck disable=SC2016 # make's text
printf '%s\n' 'all: sim dev' 'sim dev: ; @sh "$(D)/two.sh" $@ "$(D)" < /dev/null 3>&- 4>&- 5>&- 6>&- 7>&- 8>&- 9>&-' '.PHONY: all sim dev' > "${tmp:?}/two.make"
make -k -j -f "${tmp:?}/two.make" D="$devtmp" > "${tmp:?}/two.log" 2>&1 || bad "the make of the self-tests failed: $(tail -n 1 "${tmp:?}/two.log")"
# (n)
nself=0
if ran "${tmp:?}/sim" > "${tmp:?}/selftest.log" 2>&1; then
	nself=$(grep -c '^ios-sim: selftest: ok [a-z]' "${tmp:?}/selftest.log") || nself=0
	[ "$nself" -ge 1 ] || bad "scripts/ios-sim.sh selftest passed with no case"
else
	grep -E 'FAIL|^    |cases failed|did not run' "${tmp:?}/selftest.log" | head -n 30
	bad "scripts/ios-sim.sh selftest failed"
fi
# (p)
ndev=0
if ran "${tmp:?}/device" > "${tmp:?}/devselftest.log" 2>&1; then
	ndev=$(grep -c '^ios-device: selftest: ok [a-z]' "${tmp:?}/devselftest.log") || ndev=0
	[ "$ndev" -ge 1 ] || bad "scripts/ios-device.sh --selftest passed with no case"
else
	grep -E 'FAIL|^    |cases failed|No such file|did not run' "${tmp:?}/devselftest.log" | head -n 30
	bad "scripts/ios-device.sh --selftest failed"
fi
while read -r n; do
	read -r how < "${tmp:?}/dm/$n.how"
	name=$(cat "${tmp:?}/dm/$n.name")
	if [ "$how" = accepted ]; then
		accepted "$name" ran "${tmp:?}/dm/$n"
	else
		refused "$name" "$(cat "${tmp:?}/dm/$n.want")" ran "${tmp:?}/dm/$n"
	fi
done < "${tmp:?}/dm/list"

# what the build is to write, and the commands ios would compile it with
# shellcheck disable=SC2086 # extra is a word list
if ! mk -n -B VERBOSE=1 ios_objects IOS_SDK=iphonesimulator METAL_SHADERS=no $extra > "${tmp:?}/objects.n" 2>&1 \
	|| ! mk -n -B VERBOSE=1 ios IOS_SDK=iphonesimulator METAL_SHADERS=no $extra > "${tmp:?}/ios.n" 2>&1; then
	tail -n 5 "${tmp:?}/objects.n" "${tmp:?}/ios.n" 2>/dev/null || true
	echo "check-ios: the iOS mode cannot be evaluated (make -n ios_objects, make -n ios)"
	exit 1
fi
grep -E -o ' -o [^ ]+\.o( |$)' "${tmp:?}/objects.n" | awk '{ print $2 }' | sort -u > "${tmp:?}/expected"

start=$(date +%s)
goal=ios_objects
[ "$full" = 1 ] && goal=ios
ms=no
[ "$full" = 1 ] && ms=${METAL_SHADERS:-yes}
# shellcheck disable=SC2086 # extra is a word list
if ! mk -j"$jobs" QUIET=1 $goal IOS_SDK=iphonesimulator METAL_SHADERS="$ms" $extra > "${tmp:?}/build.log" 2>&1; then
	tail -n 30 "${tmp:?}/build.log"
	echo "check-ios: the build failed (make $goal IOS_SDK=iphonesimulator METAL_SHADERS=$ms $extra)"
	exit 1
fi
elapsed=$(( $(date +%s) - start ))

# (a)
nexp=$(grep -c . "${tmp:?}/expected") || nexp=0
if [ "$nexp" -lt 100 ]; then
	bad "make -n ios_objects names $nexp objects, not the client, game and ref_metal"
fi
while read -r o; do
	[ -s "$tree/$o" ] || bad "the build did not write $o"
done < "${tmp:?}/expected"
# every object in the tree (the device build has not run yet, so all of
# it is the simulator's), SDL's too under --full
(cd "${tree:?}" && find build -name '*.o' | sort) > "${tmp:?}/objects.rel"
sed "s|^|$tree/|" "${tmp:?}/objects.rel" > "${tmp:?}/objects"
nobj=$(grep -c . "${tmp:?}/objects") || nobj=0
out=$(assert_platform "${tmp:?}/objects") || bad "$out"
# (b)
out=$(assert_exports "$root/obj-metal/static/game.o" _GetGameAPI) || bad "$out"
out=$(assert_exports "$root/obj-metal/static/ref_metal.o" _GetRefAPI) || bad "$out"
# (c)
out=$(assert_no_appkit "${tmp:?}/objects" "$appkit") || bad "$out"
# (d)
out=$(assert_plist "$root/Info.plist") || bad "$out"
# (e)
if ! mk -n -B VERBOSE=1 client ref_metal > "${tmp:?}/macos.n" 2>&1; then
	tail -n 5 "${tmp:?}/macos.n"
	bad "make -n client ref_metal failed"
fi
out=$(assert_macos_cmds "${tmp:?}/macos.n") || bad "$out"
# (f)
out=$(assert_same_compiles "${tmp:?}/objects.n" "${tmp:?}/ios.n") || bad "$out"
# (k)
out=$(assert_sdl_main "$root/obj-metal/client/src/backends/unix/main.o") || bad "$out"
# (s): the simulator's object; the device's under (o)
glimp=obj-metal/client/src/client/vid/glimp_sdl3.o
out=$(assert_hint "$root/$glimp") || bad "$out"
# (t): the simulator's object; the device's under (o)
frame=obj-metal/client/src/common/frame.o
out=$(assert_first_keys "$root/$frame") || bad "$out"
# (l): the simulator's object; the device's under (o)
out=$(assert_floor "$root/obj-metal/ref_metal/src/client/refresh/metal/rm_main.o" sim) || bad "$out"

# (o): the same objects for a device (and under --full the bundle, (q))
devroot=$tree/build/ios-iphoneos/release
ndevobj=0
delapsed=-
if [ -n "$dsdk" ]; then
	# shellcheck disable=SC2086 # extra is a word list
	if ! mk -n -B VERBOSE=1 ios_objects IOS_SDK=iphoneos METAL_SHADERS=no $extra > "${tmp:?}/devobjects.n" 2>&1 \
		|| ! mk -n -B VERBOSE=1 ios IOS_SDK=iphoneos METAL_SHADERS=no $extra > "${tmp:?}/devios.n" 2>&1; then
		tail -n 5 "${tmp:?}/devobjects.n" "${tmp:?}/devios.n" 2>/dev/null || true
		echo "check-ios: the device build cannot be evaluated (make -n ios_objects IOS_SDK=iphoneos, make -n ios IOS_SDK=iphoneos)"
		exit 1
	fi
	grep -E -o ' -o [^ ]+\.o( |$)' "${tmp:?}/devobjects.n" | awk '{ print $2 }' | sort -u > "${tmp:?}/devexpected"
	dstart=$(date +%s)
	# shellcheck disable=SC2086 # extra is a word list
	if ! mk -j"$jobs" QUIET=1 $goal IOS_SDK=iphoneos METAL_SHADERS="$ms" $extra > "${tmp:?}/devbuild.log" 2>&1; then
		tail -n 30 "${tmp:?}/devbuild.log"
		echo "check-ios: the device build failed (make $goal IOS_SDK=iphoneos METAL_SHADERS=$ms $extra)"
		exit 1
	fi
	delapsed=$(( $(date +%s) - dstart ))
	n=$(grep -c . "${tmp:?}/devexpected") || n=0
	[ "$n" -ge 100 ] || bad "make -n ios_objects IOS_SDK=iphoneos names $n objects, not the client, game and ref_metal"
	while read -r o; do
		[ -s "$tree/$o" ] || bad "the device build did not write $o"
	done < "${tmp:?}/devexpected"
	(cd "${tree:?}" && find build/ios-iphoneos -name '*.o' | sort) | sed "s|^|$tree/|" > "${tmp:?}/devobjects"
	ndevobj=$(grep -c . "${tmp:?}/devobjects") || ndevobj=0
	out=$(assert_platform "${tmp:?}/devobjects" 2) || bad "$out"
	out=$(assert_plist "$devroot/Info.plist" iPhoneOS) || bad "$out"
	out=$(assert_same_compiles "${tmp:?}/devobjects.n" "${tmp:?}/devios.n") || bad "$out"
	out=$(assert_floor "$devroot/obj-metal/ref_metal/src/client/refresh/metal/rm_main.o" device) || bad "$out"
	out=$(assert_hint "$devroot/$glimp") || bad "$out"
	out=$(assert_first_keys "$devroot/$frame") || bad "$out"
fi

if [ "$full" = 1 ]; then
	app=$root/Quake2.app
	exe=$app/quake2
	if [ ! -x "$exe" ]; then
		echo "check-ios: $exe was not produced"
		exit 1
	fi
	# (g)
	printf '%s\n' "$exe" > "${tmp:?}/exe.list"
	out=$(assert_platform "${tmp:?}/exe.list") || bad "$out"
	out=$(assert_entry_points "$exe") || bad "$out"
	out=$(assert_sdl_main "$exe") || bad "$out"
	# (h)
	otool -L "$exe" > "${tmp:?}/libs" || bad "otool -L failed on $exe"
	out=$(assert_libs "${tmp:?}/libs") || bad "$out"
	# (i)
	out=$(assert_signed "$app") || bad "$out"
	# (j)
	out=$(assert_plist "$app/Info.plist") || bad "$out"
	out=$(assert_no_data "$app") || bad "$out"
	if [ "$ms" = yes ] && [ ! -s "$app/ref_metal.metallib" ]; then
		bad "$app holds no ref_metal.metallib although METAL_SHADERS=yes"
	fi
	# (q)
	if [ -n "$dsdk" ]; then
		dapp=$devroot/Quake2.app
		dexe=$dapp/quake2
		if [ ! -x "$dexe" ]; then
			echo "check-ios: $dexe was not produced"
			exit 1
		fi
		printf '%s\n' "$dexe" > "${tmp:?}/dexe.list"
		out=$(assert_platform "${tmp:?}/dexe.list" 2) || bad "$out"
		out=$(assert_entry_points "$dexe") || bad "$out"
		out=$(assert_sdl_main "$dexe") || bad "$out"
		otool -L "$dexe" > "${tmp:?}/dlibs" || bad "otool -L failed on $dexe"
		out=$(assert_libs "${tmp:?}/dlibs") || bad "$out"
		out=$(assert_weak_metalfx "${tmp:?}/dlibs") || bad "$out"
		out=$(assert_unsigned "$dapp") || bad "$out"
		out=$(assert_plist "$dapp/Info.plist" iPhoneOS) || bad "$out"
		out=$(assert_no_data "$dapp") || bad "$out"
		if [ "$ms" = yes ] && [ ! -s "$dapp/ref_metal.metallib" ]; then
			bad "$dapp holds no ref_metal.metallib although METAL_SHADERS=yes"
		fi
	fi
fi

echo "check-ios: build $elapsed s, device $delapsed s ($goal)"
if [ "$fail" -ne 0 ]; then
	exit 1
fi
mtext="$mutants mutants refused"
if [ "$mskip" = 1 ]; then
	mtext="every test; $nskip mutants made and not run: CHECK_IOS_MUTANTS=0, no file they edit changed"
fi
echo "check-ios: ok ($mtext; $nself smoke selftest cases; $ndev device selftest cases; $nobj objects for the simulator; $ndevobj for a device; $goal)"
_ok=1
