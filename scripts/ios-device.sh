#!/bin/bash
# scripts/ios-device.sh -- the device app: signed with the owner's identity,
# installed and launched on the owner's iPhone or iPad (TASK152).
#
#   scripts/ios-device.sh sign --identity NAME --profile FILE [--app DIR]
#   scripts/ios-device.sh install --device ID [--app DIR]
#   scripts/ios-device.sh launch --device ID [--app DIR] [ARG]...
#   scripts/ios-device.sh deploy [OPTION]...
#   scripts/ios-device.sh --selftest [CASE]
#
# The app is the bundle "make ios IOS_SDK=iphoneos" leaves unsigned,
# build/ios-iphoneos/release/Quake2.app (--app DIR or IOS_APP for another).
# DEBUG, ASAN, UBSAN and IOS_ROOT, in the environment or in config.mk, make
# "make" write it elsewhere: a deploy that builds takes the app its build
# names; every other run, "deploy --skip build" too, takes the path above.
#
# sign: NAME is a signing identity the owner's login keychain holds (an
# "Apple Development" certificate and its key), FILE a development
# provisioning profile (.mobileprovision) for the app's bundle identifier
# that lists the device. Both come from the command line (--identity,
# --profile) or the environment (IOS_SIGN_IDENTITY, IOS_PROFILE), are
# never stored in the repository, and are not printed. NAME must not start
# with a hyphen ("-" is codesign's ad hoc identity). In order:
#   - the app is a device bundle: its Info.plist names iPhoneOS in
#     CFBundleSupportedPlatforms and a CFBundleIdentifier, which is
#     IOS_BUNDLE_ID when that is set (the Makefile wrote it from there);
#   - the profile is decoded (security cms -D) into a scratch directory
#     only this user can read, and read with plutil: its
#     Entitlements.application-identifier must be its TeamIdentifier, a
#     dot and the app's bundle identifier, exactly. A profile that cannot
#     be decoded, has no application identifier or no team, or names
#     another bundle identifier (a wildcard one too) is refused, naming
#     the profile's identifier without its team and the app's;
#   - the profile's Entitlements go to a scratch file, the profile is
#     copied into the bundle as embedded.mobileprovision, and "codesign
#     --force --sign NAME --entitlements <scratch> --timestamp=none" signs
#     the bundle; "codesign --verify --strict" then checks it. When either
#     fails, or is interrupted, embedded.mobileprovision and _CodeSignature/
#     are removed again, so install refuses the bundle.
# Nothing of the decoded profile is printed (it holds the team's
# certificates), and the scratch directory is removed on exit.
#
# install: "xcrun devicectl device install app --device ID <app>"; the app
# must be signed (it holds embedded.mobileprovision and _CodeSignature/).
# launch: "xcrun devicectl device process launch --device ID
# --terminate-existing <bundle id> -- [ARG]..."; each ARG is an engine
# argument ("+map" "base1"), the bundle identifier is the app's. ID is the
# device's identifier as "xcrun devicectl list devices" shows it (its
# UDID or CoreDevice identifier), or IOS_DEVICE: letters, digits and
# hyphens, not starting with a hyphen.
#
# deploy (TASK329): builds the app, signs it, installs it and copies the game
# data, for a person who is at the Mac. doc/020_installation.md describes the
# options ("Build, sign, install and copy the data in one command"). A value
# comes from its option, else from the environment, else from a line
# "NAME = value" of config.mk, the untracked file the Makefile reads too (a
# plain value, no make text): IOS_BUNDLE_ID, IOS_DATA, IOS_TEAM, IOS_DEVICE,
# IOS_PROFILE, IOS_SIGN_IDENTITY. --app names an app that is built already, so
# the build is left out. The values, the device and the profile are checked
# before the build. The app it signs is the one of the Makefile's line
# "===> APP <path>" in the build's output, and without that line it ends
# before it signs (FIX485). The values are not printed, and nothing is
# removed from the device.
#
# sign removes the quake2.cstemp that a killed codesign leaves in the bundle,
# which would break the next signature (docs/runbook/TASK329.md).
#
# Limits, in seconds (digits only, or the script refuses):
# IOS_DEVICE_SIGN_SECONDS (300: codesign may wait on the keychain's
# prompt), IOS_DEVICE_INSTALL_SECONDS (300), IOS_DEVICE_LAUNCH_SECONDS
# (120), and for deploy IOS_DEVICE_BUILD_SECONDS (1800),
# IOS_DEVICE_RENEW_SECONDS (600) and IOS_DEVICE_COPY_SECONDS (900, for each
# pak or folder); security cms, codesign --verify and devicectl's lists have
# 60. A command past its
# limit is killed (by its PID, which this script started) and fails. An
# INT (Ctrl-C), QUIT (Ctrl-\) or TERM to the script ends the running
# command the same way (TERM, then SIGKILL after 2 s; the command ignores INT
# and QUIT, as every command a script starts in the background does) and
# exits 1; a HUP does too through the exit cleanup, and the script then
# ends by the HUP (status 129).
#
# A usage error exits 2 with one usage line; a refusal or a failed step
# exits 1. Messages name the app by name_app's rule and no other path (a
# refusal's text may be posted to a public issue, and a folder may be named
# after one of the person's values). Of a failed make or devicectl five
# lines are printed, with paths and the person's values replaced by "<path>", "<scratch>",
# "<home>", "<team>", "<device>" and the like (forward). codesign and
# xcodebuild name certificates in their messages: of codesign only a few known
# messages are printed, whole (forward_codesign), and of xcodebuild nothing
# (renew_failed). In place of the rest stands a sentence of this script.
#
# --selftest: runs sign, install and launch against a fake security,
# codesign and xcrun (no keychain, no device, no real codesign; seconds),
# on scratch bundles and scratch profiles it makes itself, and sends TERM,
# QUIT or HUP to the script, and INT to its process group, during a
# hanging step. The script is started with INT, QUIT and HUP at their default
# (through perl), so these cases run where the selftest itself was started
# with them ignored (a background job of a shell without job control, or
# nohup). With CASE only the case of that name runs (check-ios.sh's mutants).
# deploy runs against a fake make and a fake xcodebuild too.
# tests/check-ios.sh runs it.
set -u
set -o pipefail
export LC_ALL=C

repo=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
self=$(cd "$(dirname "$0")" && pwd -P)/$(basename "$0") || exit 1
. "$repo/scripts/lib/ios-data.sh" || exit 1
die() { echo "ios-device: $*" >&2; exit 1; }
usage()
{
	case ${1:-} in
	sign) echo "usage: scripts/ios-device.sh sign --identity NAME --profile FILE [--app DIR]" >&2 ;;
	install) echo "usage: scripts/ios-device.sh install --device ID [--app DIR]" >&2 ;;
	launch) echo "usage: scripts/ios-device.sh launch --device ID [--app DIR] [ARG]..." >&2 ;;
	deploy) echo "usage: scripts/ios-device.sh deploy [--bundle-id ID] [--data DIR] [--device NAME] [--identity NAME] [--profile FILE] [--team ID] [--renew-profile] [--skip build|sign|install|data]... [--app DIR]" >&2 ;;
	*) echo "usage: scripts/ios-device.sh sign|install|launch|deploy ... | --selftest" >&2 ;;
	esac
	exit 2
}

# The one bounded-run primitive (FIX122): bench_bounded and
# bench_stop_group run a command in its own process group and stop that
# whole group, by the identity recorded when it started. The command bounded
# runs is BENCH_BOUNDED_PID while it runs: the timeout and the EXIT, INT,
# TERM, QUIT and HUP handling end it, so the script never leaves it running.
[ -r "$repo/scripts/bench/core/common.sh" ] || die "no bounded-run primitive at scripts/bench/core/common.sh"
. "$repo/scripts/bench/core/common.sh"
exec 8>&-

# stop_child <grace>: ends the command bounded runs, with its whole process
# group: TERM, then SIGKILL when it outlives <grace> seconds (bench_stop_group).
# Never INT.
stop_child()
{
	[ -n "${BENCH_BOUNDED_PID:-}" ] || return 0
	bench_stop_group "$BENCH_BOUNDED_PID" "$1" "${BENCH_BOUNDED_REAPED:-}" ||
		echo "ios-device: could not tell whether the command (pid $BENCH_BOUNDED_PID) still runs; it may" >&2
	BENCH_BOUNDED_PID=
}

# bounded <seconds> <log> <command>...: runs it, its output and errors to
# <log>, through bench_bounded: past the bound its group gets TERM, 5 s of
# grace, then SIGKILL, and it fails with 124
bounded()
{
	local limit=$1 log=$2 status=0 given=$1
	shift 2
	limit=${limit#"${limit%%[!0]*}"}
	[ -n "$limit" ] || limit=0
	bench_is_uint "$limit" || { echo "ios-device: bounded: not a number of seconds of at most 9 digits: $given" >&2; return 2; }
	BENCH_STOP_GRACE=5
	bench_bounded "$limit" bench_to "$log" "$log" "$@" || status=$?
	case $BENCH_BOUNDED_HOW in
	wall|untold)
		echo "ios-device: timed out after $limit s: $1 $2" >&2
		return 124
		;;
	esac
	return $status
}

# on_signal <status>: the INT, TERM, QUIT and HUP trap: the running
# command's group is ended first (grace 2 s), then the script exits <status>
on_signal()
{
	if bench_deferred "$1"; then return 0; fi
	trap '' INT TERM QUIT HUP
	stop_child 2
	exit "$1"
}

# forward <log>: the first five lines of a failed make or devicectl to
# stderr, with the scratch directory, the app's path, the data folder (also
# resolved, and with %20 for a space), the repository and the home directory
# replaced first (so a value below cannot break their match), then the team,
# the device and deploy's bundle identifier (fixed strings). The two tools that
# sign do not come here, since their lines name certificates: codesign's go
# through forward_codesign, xcodebuild's through renew_failed.
hide() { [ -z "$1" ] || line=${line//"$1"/"$2"}; } # <value> <placeholder>, in forward's line
# hide_app_team: the team of every "<team>.<deploy's bundle identifier>" in forward's line, whoever's
# it is (an app of another team may stand on the device), with "<team>"
hide_app_team()
{
	local pre rest=$line out= n
	while case $rest in *".$IOS_BUNDLE_ID"*) true ;; *) false ;; esac; do
		pre=${rest%%".$IOS_BUNDLE_ID"*}
		rest=${rest#"$pre.$IOS_BUNDLE_ID"}
		n=${#pre}
		while [ "$n" -gt 0 ] && case ${pre:n-1:1} in [A-Za-z0-9]) true ;; *) false ;; esac; do n=$((n - 1)); done
		if [ "$n" = "${#pre}" ]; then out=$out$pre.$IOS_BUNDLE_ID; else out=$out${pre:0:n}"<team>.$IOS_BUNDLE_ID"; fi
	done
	line=$out$rest
}
# hide_paths: "<path>" for each path of forward's line, with the name of a source or a built file kept, but for the
# repository's sources, game data, the scratch directory and the app, "<app>" in forward's line until here (FIX469). A path
# with ".." keeps only a source's name. The value that ends a refusal of the Makefile (', not "<value>"') is cut off
hide_paths()
{
	local m pre out= rest=$line re='[A-Za-z0-9._+@%~<>-]*(/|<app>)[A-Za-z0-9._/+@%~<>-]*'
	case $rest in *'*** '*', not "'*) rest=${rest%%', not "'*} ;; esac
	while [[ $rest =~ $re ]]; do
		m=${BASH_REMATCH[0]}; pre=${rest%%"$m"*}; rest=${rest#"$pre$m"}
		case $m in
		*..*.[chm]|*..*.metal) m="<path>/${m##*/}" ;;
		*..*) m='<path>' ;;
		'<app>'|'<app>'/*) m=$appn${m#'<app>'} ;;
		/|release/|debug/|src/*.[chm]|src/*.metal|third_party/*.[chm]|'<data>'/baseq2*|Documents/baseq2*|'<scratch>'/*|"$appn"|"$appn"/*) ;;
		*.[chm]|*.metal|*.o|*.a|*.metallib|*/quake2) m="<path>/${m##*/}" ;;
		*) m='<path>' ;;
		esac
		out=$out$pre$m
	done
	line=$out$rest
}
forward()
{
	local line n=0 ph v
	while [ "$n" -lt 5 ] && { IFS= read -r line || [ -n "$line" ]; }; do
		ph='<scratch>'; line=${line//"$tmp"/"$ph"}
		hide "$app" '<app>'
		for v in "$data_p" "${data_p// /%20}" "$data" "${data// /%20}"; do hide "$v" '<data>'; done
		hide "$repo" '<repository>'
		if [ -n "${HOME-}" ] && [ "$HOME" != / ]; then ph='<home>'; line=${line//"$HOME"/"$ph"}; fi
		[ "$mode" != deploy ] || [ -z "$IOS_BUNDLE_ID" ] || hide_app_team
		hide "$team" '<team>'
		hide "$device" '<device>'
		hide "$devname" '<device>'
		hide "$devid" '<device>'
		hide_paths
		[ "$mode" != deploy ] || hide "$IOS_BUNDLE_ID" '<bundle identifier>'
		printf '%s\n' "$line" >&2
		n=$((n + 1))
	done < "$1"
}

# forward_codesign <log>: codesign's output to stderr. Its lines may name a
# certificate in ways nobody listed, so a line is shown only when its whole
# text, after "<app>: " or "<identity>: ", is one of the messages below (codesign's
# and Security's own). The two problems of an identity have a fixed line each,
# and all other lines together have one.
forward_codesign()
{
	local line text pre hidden=
	while IFS= read -r line || [ -n "$line" ]; do
		pre= text=$line
		case $line in
		'') continue ;;
		"$app: "*) pre="$appn: " text=${line#"$app: "} ;;
		"$identity: "*) pre='<identity>: ' text=${line#"$identity: "} ;;
		esac
		case $text in
		'no identity found'|\
		'errSecInternalComponent'|\
		'User interaction is not allowed.'|\
		'replacing existing signature'|\
		'resource fork, Finder information, or similar detritus not allowed'|\
		'bundle format unrecognized, invalid, or unsuitable'|\
		'code object is not signed at all'|\
		'a sealed resource is missing or invalid'|\
		'invalid signature (code or signature have been modified)'|\
		'The timestamp service is not available.'|\
		'A timestamp was expected but was not found.')
			echo "$pre$text" ;;
		*'ambiguous (matches '*|*'ambiguous hash specification '*)
			echo 'ios-device: more than one signing identity fits: "security find-identity -v -p codesigning" lists them, and --identity takes the SHA-1 of one' ;;
		*'this identity cannot be used for signing code')
			echo 'ios-device: the signing identity cannot be used for signing code' ;;
		*)
			[ -n "$hidden" ] || echo 'ios-device: codesign said something that is not shown, because it may name a certificate: sign the app by hand to see it'
			hidden=1 ;;
		esac
	done < "$1" >&2
}

digits() # <name> <value>
{
	case $2 in
	''|*[!0-9]*) die "$1 must be a number of seconds, digits only, not \"$2\"" ;;
	esac
}

# ---- selftest: sign, install and launch against fakes --------------------

selftest()
{
	local nfail=0 ncase=0
	sroot=$(mktemp -d "${TMPDIR:-/tmp}/ios-device-selftest.XXXXXX") || die "no scratch directory"
	_ok=0
	trap '_rc=$?; rm -rf "${sroot:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	mkdir -p "${sroot:?}/bin" || die "cannot create $sroot/bin"
	# the bounded path's supervisor (TASK221): the scratch repository holds
	# common.sh alone, so it finds scripts/lib here, and every case shares
	# one tool cache, built once, before any fake is on PATH
	BENCH_SV_LIB=$repo/scripts/lib
	SUPERVISE_CACHE=$sroot/svcache
	export BENCH_SV_LIB SUPERVISE_CACHE
	( . "$BENCH_SV_LIB/supervise.sh" && SV_SRC_DIR=$BENCH_SV_LIB && sv_path > /dev/null ) || die "cannot build the process supervisor"
	# every fake logs its arguments, "|" after each, to FAKE_STATE/calls
	cat > "${sroot:?}/bin/security" <<'EOF'
#!/bin/bash
# the fake security of "scripts/ios-device.sh --selftest": cms -D only; a
# scratch profile is the line FAKE-CMS and then the plist it carries
{ printf 'security|'; prev=; for a in "$@"; do if [ "$prev" = -o ]; then printf 'OUT|'; else printf '%s|' "$a"; fi; prev=$a; done; echo; } >> "$FAKE_STATE/calls"
[ "${1:-} ${2:-}" = "cms -D" ] || { echo "fake security: cms -D only" >&2; exit 1; }
shift 2
in= out=
while [ $# -gt 0 ]; do
	case $1 in
	-i) in=$2; shift 2 ;;
	-o) out=$2; shift 2 ;;
	*) echo "fake security: unknown option $1" >&2; exit 1 ;;
	esac
done
[ "$(head -n 1 "$in" 2>/dev/null)" = FAKE-CMS ] || { echo "security: failed to decode message" >&2; exit 1; }
# the decoded profile holds the team's certificates: only its owner reads its directory
[ "$(stat -f %Lp "$(dirname "$out")")" = 700 ] || { echo "fake security: $(dirname "$out") is readable by others" >&2; exit 1; }
tail -n +2 "$in" > "$out"
[ "$FAKE_SCENARIO" = cmsfail ] && { echo "security: the signer is not trusted" >&2; exit 1; }
exit 0
EOF
	cat > "${sroot:?}/bin/codesign" <<'EOF'
#!/bin/bash
# the fake codesign of "scripts/ios-device.sh --selftest": never a real
# signature; keeps the entitlements file it was given
{ printf 'codesign|'; prev=; for a in "$@"; do if [ "$prev" = --entitlements ]; then printf 'ENT|'; cp "$a" "$FAKE_STATE/entitlements.given"; else printf '%s|' "$a"; fi; prev=$a; done; echo; } >> "$FAKE_STATE/calls"
# its errors name the identity, the team and the bundle's path, as the real
# codesign's do; a hanging one records its PID (exec keeps it)
if [ "${1:-}" = --verify ]; then
	# a half-written copy that was there when it signed is sealed, then gone
	[ -e "$FAKE_STATE/sealed-cstemp" ] && { echo "${*: -1}: a sealed resource is missing or invalid" >&2; exit 1; }
	[ "$FAKE_SCENARIO" = verifyfail ] && { echo "${*: -1}: a sealed resource is missing or invalid" >&2; exit 1; }
	exit 0
fi
prev= sid= ent=
for a in "$@"; do
	[ "$prev" = --sign ] && sid=$a
	[ "$prev" = --entitlements ] && ent=$a
	prev=$a
done
case $FAKE_SCENARIO in
signfail)
	echo "$sid: no identity found" >&2
	echo "${*: -1}: the identity $sid is not of team $(plutil -extract application-identifier raw -o - "$ent" 2>/dev/null | cut -d . -f 1)" >&2
	# and the scratch file and a path in the home directory (HOME is the case's)
	echo "$ent: the entitlements could not be applied" >&2
	echo "the keychain $HOME/Library/Keychains/login.keychain-db is locked" >&2
	exit 1 ;;
# whatever the case says
signsays) printf '%s\n' "$FAKE_SAYS" >&2; exit 1 ;;
# an identity given as a hash or a part of the name: codesign names the
# certificate it resolved, FAKE_SIGNER
signchain)
	echo "Warning: unable to build chain to self-signed root for signer \"$FAKE_SIGNER\"" >&2
	echo "${*: -1}: errSecInternalComponent" >&2
	exit 1 ;;
signhang) : > "${*: -1}/quake2.cstemp"; echo $$ > "$FAKE_STATE/hang.pid"; exec sleep 30 ;;
signstuck) : > "${*: -1}/quake2.cstemp"; echo $$ > "$FAKE_STATE/hang.pid"; trap '' TERM; exec sleep 30 ;;
esac
app=${*: -1}
[ ! -e "$app/quake2.cstemp" ] || mv "$app/quake2.cstemp" "$FAKE_STATE/sealed-cstemp"
mkdir -p "$app/_CodeSignature" && : > "$app/_CodeSignature/CodeResources"
EOF
	cat > "${sroot:?}/bin/xcrun" <<'EOF'
#!/bin/bash
# the fake xcrun of "scripts/ios-device.sh --selftest": devicectl only
{ printf 'xcrun|'; prev=; for a in "$@"; do if [ "$prev" = --json-output ]; then printf 'OUT|'; out=$a; else printf '%s|' "$a"; fi; prev=$a; done; echo; } >> "$FAKE_STATE/calls"
[ "${1:-}" = devicectl ] || { echo "fake xcrun: devicectl only" >&2; exit 1; }
# its error names the device, as the real devicectl's does
prev= dev=
for a in "$@"; do
	[ "$prev" = --device ] && dev=$a
	prev=$a
done
case $FAKE_SCENARIO in
devsays) [ "$2 $3" != "device install" ] || { printf '%s\n' "$FAKE_SAYS" >&2; exit 1; } ;;
devhang) echo $$ > "$FAKE_STATE/hang.pid"; exec sleep 30 ;;
devfail)
	echo "ERROR: The specified device was not found. (DeviceIdentifier = $dev)" >&2
	echo "ERROR: a file in the home directory, $HOME/a, or in the scratch directory, $(echo "$TMPDIR"/ios-device.*)/b" >&2
	exit 1 ;;
devcopyfail) [ "$2 $3" != "device copy" ] || {
	echo "ERROR: cannot copy: $*" >&2
	# the source's folder as Apple's tools may spell it: a URL's, resolved, both
	while [ "$1" != --source ]; do shift; done
	src=${2%/*/*} real=$(cd "${2%/*/*}" && pwd -P)
	printf '%s\n' "${src// /%20}" "$real" "${real// /%20}" >&2
	exit 1
} ;;
esac
case "$2 $3" in
"list devices") cp "$FAKE_STATE/devices.json" "$out" ;;
"device info") cp "$FAKE_STATE/files.json" "$out" ;;
esac
EOF
	cat > "${sroot:?}/bin/make" <<'EOF'
#!/bin/bash
# the fake make: "make -C <repository> -j<n> ios ...", the real one on the
# scratch repository's Makefile, whose bundle is a copy of person.app
{ printf 'make|'; for a in "$@"; do case $a in -j*) ;; *) printf '%s|' "$a" ;; esac; done; echo; } >> "$FAKE_STATE/calls"
[ "$FAKE_SCENARIO" = devmakefail ] && { echo "cc x.c"; echo "x.c:1: error: broken, $*" >&2; exit 2; }
# PATH without the fakes; TMPDIR because Apple's make may keep a cache there
export TMPDIR="$FAKE_STATE" PATH="${PATH#*:}"
exec make "$@"
EOF
	cat > "${sroot:?}/bin/xcodebuild" <<'EOF'
#!/bin/bash
# the fake xcodebuild: the profile the case prepared appears where Xcode keeps them
{ printf 'xcodebuild|'; prev=; for a in "$@"; do case $prev in -project|-derivedDataPath) printf 'OUT|' ;; *) printf '%s|' "$a" ;; esac; prev=$a; done; echo; } >> "$FAKE_STATE/calls"
[ -f "$2/project.pbxproj" ] && [ -f "$2/../main.c" ] || { echo "error: no project" >&2; exit 1; }
: > "$2/../xcode-wrote-here" # Xcode may write into its project folder
case $FAKE_SCENARIO in
devrenewfail) printf '%s\n' "$FAKE_SAYS"; exit 65 ;;
# it waits on the keychain (the fake xcrun's wait)
devrenewhang) printf '%s\n' "$FAKE_SAYS"; FAKE_SCENARIO=devhang exec xcrun devicectl ;;
esac
[ ! -f "$FAKE_STATE/renewed" ] || cp "$FAKE_STATE/renewed" "$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles/renewed.mobileprovision"
EOF
	chmod +x "${sroot:?}/bin"/* || die "cannot make the fakes executable"

	# the bundle make leaves (a device's Info.plist), and the profiles
	local id=org.yquake2.quake2 team=SELFTEAM who="Selftest Identity Name" cert=U0VMRlRFU1QtQ0VSVElGSUNBVEU= dev=00000000-SELFTEST
	mkapp() # <dir> <platform> <bundle id>
	{
		mkdir -p "${1:?}" || die "cannot create $1"
		printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
			'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
			'<plist version="1.0"><dict>' '<key>CFBundleExecutable</key><string>quake2</string>' \
			"<key>CFBundleIdentifier</key><string>$3</string>" \
			"<key>CFBundleSupportedPlatforms</key><array><string>$2</string></array>" '</dict></plist>' > "$1/Info.plist"
		: > "$1/quake2"
		chmod +x "$1/quake2"
	}
	mkprofile() # <file> <application-identifier or -> <team or -> [<expiry> <device>]
	{
		{
			echo FAKE-CMS
			printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
				'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
				'<plist version="1.0"><dict>' "<key>DeveloperCertificates</key><array><data>$cert</data></array>"
			[ "$3" = - ] || printf '%s\n' "<key>TeamIdentifier</key><array><string>$3</string></array>"
			[ $# -lt 5 ] || printf '%s\n' "<key>ExpirationDate</key><date>$4</date>" "<key>ProvisionedDevices</key><array><string>00000000-ANOTHER</string><string>$5</string></array>"
			printf '%s\n' '<key>Entitlements</key><dict>' '<key>get-task-allow</key><true/>'
			[ "$2" = - ] || printf '%s\n' "<key>application-identifier</key><string>$2</string>"
			printf '%s\n' '</dict></dict></plist>'
		} > "${1:?}"
	}
	p=$sroot/profiles
	mkdir -p "${p:?}"
	mkprofile "$p/good" "$team.$id" "$team"
	mkprofile "$p/other" "$team.org.example.other" "$team"
	mkprofile "$p/wildcard" "$team.*" "$team"
	mkprofile "$p/otherteam" "OTHERTEAM.$id" "$team"
	mkprofile "$p/noappid" - "$team"
	mkprofile "$p/noteam" "$team.$id" -
	mkprofile "$p/appidchars" "$team.$id;x" "$team"
	mkprofile "$p/teamchars" "SELF.TEAM.$id" SELF.TEAM
	printf '%s\n' "not a CMS message" > "$p/garbage"
	printf '%s\n' FAKE-CMS "not a property list" > "$p/notplist"
	# deploy's: a bundle identifier of the person's own, and profiles for it
	local pid=org.selftest.person when=2999-01-01T00:00:00Z
	mkapp "$sroot/person.app" iPhoneOS "$pid"
	mkprofile "$p/fits" "$team.$pid" "$team" "$when" "$dev"
	mkprofile "$p/fits-longer" "$team.$pid" "$team" 2999-06-01T00:00:00Z "$dev"
	mkprofile "$p/fits-otherteam" "OTHERTEAM.$pid" OTHERTEAM 2999-06-01T00:00:00Z "$dev"
	mkprofile "$p/expired" "$team.$pid" "$team" 2001-01-01T00:00:00Z "$dev"
	mkprofile "$p/otherdevice" "$team.$pid" "$team" "$when" 00000000-THIRD
	mkprofile "$p/otherid" "$team.org.example.other" "$team" "$when" "$dev"
	mkapp "$sroot/device.app" iPhoneOS "$id"
	mkapp "$sroot/sim.app" iPhoneSimulator "$id"
	mkapp "$sroot/nobid.app" iPhoneOS ""
	mkapp "$sroot/noexe.app" iPhoneOS "$id"
	rm -f "${sroot:?}/noexe.app/quake2"
	mkapp "$sroot/noplist.app" iPhoneOS "$id"
	rm -f "${sroot:?}/noplist.app/Info.plist"
	# a bundle signed but with no profile (ad hoc), and one with a profile but no signature
	mkapp "$sroot/adhoc.app" iPhoneOS "$id"
	mkdir -p "$sroot/adhoc.app/_CodeSignature" && : > "$sroot/adhoc.app/_CodeSignature/CodeResources" || die "cannot make adhoc.app"
	mkapp "$sroot/profiled.app" iPhoneOS "$id"
	cp "$p/good" "$sroot/profiled.app/embedded.mobileprovision" || die "cannot make profiled.app"
	cp -R "$sroot/device.app" "$sroot/signed.app" || die "cannot copy the bundle"
	cp "$p/good" "$sroot/signed.app/embedded.mobileprovision" && mkdir -p "$sroot/signed.app/_CodeSignature" \
		&& : > "$sroot/signed.app/_CodeSignature/CodeResources" || die "cannot make the signed bundle"
	mkapp "$sroot/platchars.app" "iPhone;OS" "$id"
	# a copy of this script in a scratch repository, the signed bundle at its default path
	mkdir -p "$sroot/repo/scripts/bench/core" "$sroot/repo/scripts/lib" "$sroot/repo/build/ios-iphoneos/release" || die "cannot create the scratch repository"
	cp "$self" "$sroot/repo/scripts/ios-device.sh" && cp "$repo/scripts/bench/core/common.sh" "$sroot/repo/scripts/bench/core/common.sh" && cp "$repo/scripts/lib/ios-data.sh" "$sroot/repo/scripts/lib/ios-data.sh" && cp -R "$sroot/signed.app" "$sroot/repo/build/ios-iphoneos/release/Quake2.app" \
		&& mkdir -p "$sroot/repo/stuff/ios" && cp -R "$repo/stuff/ios/profile-app" "$sroot/repo/stuff/ios/" \
		|| die "cannot fill the scratch repository"
	# its Makefile, for the fake make: the real one's own lines for the folder the app goes to and for the start of
	# the rule "ios", which names the app, so that a change there which the script does not follow is red here
	{
		printf '%s\n' '-include config.mk' 'BUILDROOT := build' &&
			sed -n -e '/^# ASAN includes DEBUG$/,/^# -*$/p' -e '/^ifeq (\$(origin IOS_ROOT)/,/^ifeq (\$(call ios_path_ok/{/path_ok/!p;}' \
				-e '/^IOS_APP := /p' -e '/^ios: /,/mkdir/{s/^ios: .*/ios:/;p;}' "$repo/Makefile" &&
			printf '\t%s\n' "cp -R ../person.app/. '\$(IOS_APP)'"
	} > "$sroot/repo/Makefile" || die "cannot make the scratch Makefile"
	# and what its rule would run is these four commands on the folder expected, no other: with a name of the real
	# one's lost in the cut, say, it would remove and write /Quake2.app (FIX469)
	local a at
	for a in NOTHING=1 DEBUG=1 ASAN=1 UBSAN=1 IOS_ROOT=own; do
		case $a in NOTHING=1) at=build/ios-iphoneos/release ;; IOS_ROOT=own) at=own ;; *) at=build/ios-iphoneos/debug ;; esac
		at="'$at/Quake2.app'"
		[ "$(cd "$sroot/repo" && env -u DEBUG -u ASAN -u UBSAN -u IOS_ROOT -u MAKEFLAGS "$a" make -n ios IOS_SDK=iphoneos 2>&1)" = "echo \"===> APP ${at//\'/}\"
rm -rf $at
mkdir -p $at
cp -R ../person.app/. $at" ] || die "selftest: FAIL: the rule cut out of the Makefile would not write to $at alone ($a)"
	done
	# the scratch root as the script sees it (pwd -P); no message names it
	sroot_p=$(cd "$sroot" && pwd -P) || die "cannot resolve the scratch root"

	# dt_case <name> <status> <text the output holds> <scenario> <app> [VAR=value]... -- <arguments>...
	# runs the script on a copy of <app> (@APP@ in an argument is its
	# path, @P@ the profiles), with the fakes first on PATH, and checks:
	# the status; the text; a status 2 prints one line, a usage line; no
	# codesign, devicectl or embedded profile where the case refuses
	# before them; nothing of the identity, the team, the device or the
	# certificate printed, and no path in the scratch root; the scratch
	# directory gone. With dt_default set, the script is the scratch
	# repository's copy and IOS_APP is not set (@REPO@ in dt_expect is
	# that repository), but for dt_default=app, which sets it.
	dt_case()
	{
		local name=$1 want=$2 text=$3 sc=$4 app=$5 d rc=0 why= a t0 script=$self
		local -a envs=() args=() appenv=()
		[ -z "$dt_only" ] || [ "$dt_only" = "$name" ] || { dt_expect= dt_after= dt_default=; return 0; }
		shift 5
		d=$sroot/case/$name
		while [ $# -gt 0 ] && [ "$1" != -- ]; do a=${1//@P@/"$p"}; a=${a//@D@/"$d"}; envs+=("$a"); shift; done
		[ $# -gt 0 ] && shift
		ncase=$((ncase + 1))
		mkdir -p "${d:?}/state" "${d:?}/tmp" || die "cannot create $d"
		: > "${d:?}/state/calls"
		if [ "$app" != - ]; then
			cp -R "$sroot/$app" "${d:?}/Quake2.app" || die "cannot copy $app"
		fi
		for a in "$@"; do a=${a//@APP@/"$d/Quake2.app"}; a=${a//@P@/"$p"}; a=${a//@D@/"$d"}; args+=("$a"); done
		[ -z "${dt_default:-}" ] || script=$sroot/repo/scripts/ios-device.sh
		if [ "${dt_default:-app}" = app ]; then
			appenv=(IOS_APP="$d/Quake2.app")
		fi
		t0=$SECONDS
		bounded 60 "${d:?}/out" env -u IOS_SIGN_IDENTITY -u IOS_PROFILE -u IOS_DEVICE -u IOS_BUNDLE_ID -u IOS_APP -u IOS_TEAM -u IOS_DATA \
			-u DEBUG -u ASAN -u UBSAN -u IOS_ROOT -u MAKEFLAGS \
			PATH="$sroot/bin:$PATH" FAKE_STATE="$d/state" FAKE_SCENARIO="$sc" TMPDIR="$d/tmp" HOME="$d" \
			${appenv[@]+"${appenv[@]}"} ${envs[@]+"${envs[@]}"} bash "$script" ${args[@]+"${args[@]}"} || rc=$?
		t0=$((SECONDS - t0))
		if [ "$rc" = 124 ]; then
			why="it outlived 60 s"
		elif [ "$rc" != "$want" ]; then
			why="it exited $rc, not $want"
		elif ! grep -F -e "$text" "${d:?}/out" >/dev/null; then
			why="its output does not hold \"$text\""
		elif [ "$want" = 2 ] && { [ "$(grep -c . "${d:?}/out")" != 1 ] || ! grep -q '^usage: ' "${d:?}/out"; }; then
			why="a usage error that is not one usage line"
		elif [ "$t0" -gt 20 ]; then
			why="it took $t0 s"
		elif grep -F -e "$who" -e "$team" -e "$cert" -e SELFTEST-CERTIFICATE -e "$dev" -e "$pid" -e person@example.org "${d:?}/out" >/dev/null; then
			why="it printed the identity, the team, the device or the certificate"
		elif grep -F -e "$sroot" -e "$sroot_p" "${d:?}/out" >/dev/null; then
			why="it printed a path in the scratch root: $(grep -F -e "$sroot" -e "$sroot_p" "${d:?}/out" | head -n 1)"
		elif [ -n "$(ls -A "${d:?}/tmp")" ]; then
			why="it left its scratch files: $(ls -A "${d:?}/tmp" | head -n 3 | tr '\n' ' ')"
		elif [ "$want" != 0 ] && [ "$sc" = "${sc#sign}" ] && [ "$sc" = "${sc#verify}" ] && [ "$sc" = "${sc#dev}" ] && grep -E -q '^(codesign|xcrun)\|' "${d:?}/state/calls"; then
			why="it refused, but ran $(grep -E -o '^(codesign|xcrun)\|[^|]*' "${d:?}/state/calls" | head -n 1)"
		elif [ "$want" != 0 ] && [ "$sc" = "${sc#sign}" ] && [ "$sc" = "${sc#verify}" ] && [ "$app" = device.app ] && [ -e "${d:?}/Quake2.app/embedded.mobileprovision" ]; then
			why="it refused, but embedded the profile"
		fi
		if [ -z "$why" ] && [ "$rc" = 0 ] && [ -n "${dt_expect:-}" ]; then
			if ! printf '%s\n' "$dt_expect" | sed -e "s|@APP@|$d/Quake2.app|g" -e "s|@P@|$p|g" -e "s|@D@|$d|g" -e "s|@REPO@|$sroot_p/repo|g" | cmp -s - "${d:?}/state/calls"; then
				why="its calls are not the expected ones: $(tr '\n' ' ' < "${d:?}/state/calls" | cut -c 1-300)"
			fi
		fi
		if [ -z "$why" ] && [ -n "${dt_after:-}" ]; then
			why=$(cd "${d:?}" && eval "$dt_after")
		fi
		if [ -n "$why" ]; then
			echo "ios-device: selftest: FAIL $name: $why"
			sed 's/^/    /' "${d:?}/out" | head -n 8
			nfail=$((nfail + 1))
		else
			echo "ios-device: selftest: ok $name"
		fi
		dt_expect=
		dt_after=
		dt_default=
	}

	# dt_signal <name> <TERM|INT|QUIT|HUP> <scenario> <app> -- <arguments>...:
	# starts the script on a copy of <app> in its own process group (as a
	# terminal's foreground job is), with INT, QUIT and HUP reset to their
	# default first (perl, then exec: a shell that ignored them on entry,
	# as a background job of one without job control does, or one under
	# nohup, cannot), waits
	# for the fake's hanging step, sends INT to its process group (Ctrl-C),
	# or the signal to the script alone, and checks: it exits 1 (129 for
	# HUP, which the exit cleanup handles) within dt_bound seconds; the fake's recorded
	# PID is gone; no scratch file is left; an interrupted sign leaves no
	# profile and no signature in the bundle, an interrupted install or
	# launch leaves the signed bundle as it was.
	command -v perl > /dev/null 2>&1 || die "perl not found: the selftest's interrupt cases need it"
	# dt_bound: the script's stop is the supervisor's TERM to the step's
	# group, then the hard stop (signal 9) after the grace (BENCH_STOP_GRACE, 5 s, in bounded),
	# so a step that ignores TERM (signstuck) takes the grace and a little
	# more; the bound is that grace and 10 s beyond it (FIX206: 0.21 to
	# 0.23 s for install-int-hang, 5.0 to 5.2 s for sign-term-stuck). It is
	# counted in 0.2 s polls, so a loaded runner gets more wall time, never
	# less; a script that never acts on the signal still fails at the bound.
	dt_bound=15
	dt_signal()
	{
		local name=$1 sig=$2 sc=$3 app=$4 d why= a hp rc want=1 left script=$self
		local -a args=()
		shift 4
		[ "${1:-}" = -- ] && shift
		[ -z "$dt_only" ] || [ "$dt_only" = "$name" ] || { dt_default=; return 0; }
		[ -z "${dt_default:-}" ] || script=$sroot/repo/scripts/ios-device.sh
		dt_default=
		ncase=$((ncase + 1))
		[ "$sig" = HUP ] && want=129
		d=$sroot/case/$name
		mkdir -p "${d:?}/state" "${d:?}/tmp" || die "cannot create $d"
		: > "${d:?}/state/calls"
		cp -R "$sroot/$app" "${d:?}/Quake2.app" || die "cannot copy $app"
		for a in "$@"; do a=${a//@APP@/"$d/Quake2.app"}; a=${a//@P@/"$p"}; a=${a//@D@/"$d"}; args+=("$a"); done
		# a foreground subshell: the script inherits this shell's INT, and
		# set -m starts it in its own process group
		(
			set -m
			perl -e '$SIG{INT} = $SIG{QUIT} = $SIG{HUP} = "DEFAULT"; exec { $ARGV[0] } @ARGV or exit 127' \
				env -u IOS_SIGN_IDENTITY -u IOS_PROFILE -u IOS_DEVICE -u IOS_BUNDLE_ID -u IOS_APP -u IOS_TEAM -u IOS_DATA \
				PATH="$sroot/bin:$PATH" FAKE_STATE="$d/state" FAKE_SCENARIO="$sc" TMPDIR="$d/tmp" HOME="$d" \
				IOS_APP="$d/Quake2.app" bash "$script" "${args[@]}" > "$d/out" 2>&1 &
			spid=$!
			n=0
			while [ ! -s "$d/state/hang.pid" ] && [ "$n" -lt 50 ]; do sleep 0.2; n=$((n + 1)); done
			if [ "$sig" = INT ]; then
				kill -INT -- "-$spid" # bounded-run: allowed: selftest: sends INT under test to the group of the script
			else
				kill -"$sig" "$spid" # bounded-run: allowed: selftest: sends the signal under test
			fi
			n=0
			while kill -0 "$spid" 2>/dev/null && [ "$n" -lt $((dt_bound * 5)) ]; do sleep 0.2; n=$((n + 1)); done # bounded-run: allowed: selftest: waits for the script under test
			if kill -0 "$spid" 2>/dev/null; then # bounded-run: allowed: selftest: the script under test outlived the signal
				kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: ends the script under test that hung
				wait "$spid" 2>/dev/null
				echo hung
				exit 0
			fi
			wait "$spid"
			echo "$?"
		) > "${d:?}/rc" 2> "${d:?}/launcher.err"
		rc=$(cat "${d:?}/rc")
		hp=$(cat "${d:?}/state/hang.pid" 2>/dev/null) || hp=
		# a hung script, killed above, leaves the fake running: the verdict
		# names the hang first, so it is not read as a stop that missed (FIX192)
		left=
		if [ -n "$hp" ] && kill -0 "$hp" 2>/dev/null; then # bounded-run: allowed: selftest: the fake hanging step outlived the script
			left=1
			kill -9 "$hp" 2>/dev/null # bounded-run: allowed: selftest: ends the fake hanging step
		fi
		if [ -z "$hp" ]; then
			why="the fake never started its hanging step"
		elif [ "$rc" = hung ]; then
			why="it outlived $dt_bound s after the $sig${left:+, and so did the fake (PID $hp)}"
		elif [ -n "$left" ]; then
			why="the fake (PID $hp) still runs after the script exited"
		elif [ "$rc" != "$want" ]; then
			why="it exited $rc, not $want"
		elif [ -n "$(ls -A "${d:?}/tmp")" ]; then
			why="it left its scratch files: $(ls -A "${d:?}/tmp" | head -n 3 | tr '\n' ' ')"
		elif [ "$sc" != "${sc#sign}" ] && { [ -e "$d/Quake2.app/embedded.mobileprovision" ] || [ -e "$d/Quake2.app/_CodeSignature" ] || [ -e "$d/Quake2.app/quake2.cstemp" ]; }; then
			why="the interrupted sign left a profile, a signature or a quake2.cstemp in the bundle"
		elif [ "$sc" = "${sc#sign}" ] && ! { [ -f "$d/Quake2.app/embedded.mobileprovision" ] && [ -f "$d/Quake2.app/_CodeSignature/CodeResources" ]; }; then
			why="the interrupted $sc step unsigned the bundle"
		fi
		if [ -n "$why" ]; then
			echo "ios-device: selftest: FAIL $name: $why"
			sed 's/^/    /' "${d:?}/out" | head -n 8
			nfail=$((nfail + 1))
		else
			echo "ios-device: selftest: ok $name"
		fi
	}

	# sign: a missing or empty identity or profile is a usage error
	dt_case sign-no-identity 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --profile @P@/good
	dt_case sign-empty-identity 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --identity "" --profile @P@/good
	dt_case sign-empty-identity-env 2 "usage: scripts/ios-device.sh sign" "" device.app IOS_SIGN_IDENTITY= IOS_PROFILE=@P@/good -- sign
	dt_case sign-no-profile 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --identity "$who"
	dt_case sign-empty-profile 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --identity "$who" --profile ""
	dt_case sign-empty-profile-env 2 "usage: scripts/ios-device.sh sign" "" device.app IOS_SIGN_IDENTITY="$who" IOS_PROFILE= -- sign
	dt_case sign-stray-argument 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --identity "$who" --profile @P@/good extra
	# sign: an identity starting with a hyphen ("-" is codesign's ad hoc one) is a usage error
	dt_case sign-identity-ad-hoc 2 "usage: scripts/ios-device.sh sign" "" device.app -- sign --identity - --profile @P@/good
	dt_case sign-identity-hyphen-env 2 "usage: scripts/ios-device.sh sign" "" device.app IOS_SIGN_IDENTITY=-x IOS_PROFILE=@P@/good -- sign
	# sign: the profile is refused unless it is decoded and names this app
	dt_case sign-profile-missing 1 "is not a file" "" device.app -- sign --identity "$who" --profile @P@/missing
	dt_case sign-profile-undecodable 1 "cannot be decoded" "" device.app -- sign --identity "$who" --profile @P@/garbage
	dt_case sign-profile-not-plist 1 "cannot be decoded" "" device.app -- sign --identity "$who" --profile @P@/notplist
	dt_case sign-profile-cms-fails 1 "cannot be decoded" cmsfail device.app -- sign --identity "$who" --profile @P@/good
	dt_case sign-profile-appid-chars 1 "has no application identifier" "" device.app -- sign --identity "$who" --profile @P@/appidchars
	dt_case sign-profile-team-chars 1 "has no team identifier" "" device.app -- sign --identity "$who" --profile @P@/teamchars
	dt_case sign-profile-no-appid 1 "has no application identifier" "" device.app -- sign --identity "$who" --profile @P@/noappid
	dt_case sign-profile-no-team 1 "has no team identifier" "" device.app -- sign --identity "$who" --profile @P@/noteam
	dt_case sign-profile-other-team 1 "does not start with its team identifier" "" device.app -- sign --identity "$who" --profile @P@/otherteam
	dt_case sign-profile-other-bundle 1 "is for org.example.other, not the app's org.yquake2.quake2" "" device.app -- sign --identity "$who" --profile @P@/other
	dt_case sign-profile-wildcard 1 "is for *, not the app's org.yquake2.quake2" "" device.app -- sign --identity "$who" --profile @P@/wildcard
	# sign: the app must be the device's bundle, of IOS_BUNDLE_ID when set
	dt_case sign-no-app 1 "is not an app bundle" "" - -- sign --identity "$who" --profile @P@/good
	dt_case sign-app-no-executable 1 "is not an app bundle" "" noexe.app -- sign --identity "$who" --profile @P@/good
	dt_case sign-app-no-info-plist 1 "is not an app bundle" "" noplist.app -- sign --identity "$who" --profile @P@/good
	dt_case sign-app-no-bundle-id 1 "has no CFBundleIdentifier" "" nobid.app -- sign --identity "$who" --profile @P@/good
	dt_case sign-simulator-app 1 "is built for iPhoneSimulator, not iPhoneOS" "" sim.app -- sign --identity "$who" --profile @P@/good
	dt_after='! grep -q -F "iPhone;OS" out || echo "it printed the platform unfiltered"'
	dt_case sign-app-platform-chars 1 "Quake2.app/Info.plist names no CFBundleSupportedPlatforms of letters" "" platchars.app -- sign --identity "$who" --profile @P@/good
	dt_case sign-bundle-id-not-ios-bundle-id 1 "is org.yquake2.quake2, not IOS_BUNDLE_ID org.example.other" "" device.app IOS_BUNDLE_ID=org.example.other -- sign --identity "$who" --profile @P@/good
	dt_case sign-limit-not-digits 1 "IOS_DEVICE_SIGN_SECONDS must be" "" device.app IOS_DEVICE_SIGN_SECONDS=5m -- sign --identity "$who" --profile @P@/good
	# sign: the good profile, from the command line and from the environment
	sign_calls="security|cms|-D|-i|@P@/good|-o|OUT|
codesign|--force|--sign|$who|--entitlements|ENT|--timestamp=none|@APP@|
codesign|--verify|--strict|@APP@|"
	sign_after='cmp -s "'"$p"'/good" Quake2.app/embedded.mobileprovision || echo "embedded.mobileprovision is not the profile"
		[ "$(plutil -extract application-identifier raw -o - state/entitlements.given 2>/dev/null)" = '"$team.$id"' ] || echo "codesign was not given the profile'"'"'s entitlements"
		[ "$(plutil -extract get-task-allow raw -o - state/entitlements.given 2>/dev/null)" = true ] || echo "codesign was not given all of the profile'"'"'s entitlements"'
	dt_expect=$sign_calls dt_after=$sign_after
	dt_case sign-ok 0 "ios-device: signed" "" device.app -- sign --identity "$who" --profile @P@/good
	dt_expect=$sign_calls dt_after=$sign_after
	dt_case sign-ok-env 0 "ios-device: signed" "" device.app IOS_SIGN_IDENTITY="$who" IOS_PROFILE=@P@/good -- sign
	dt_expect=$sign_calls dt_after=$sign_after
	dt_case sign-ok-bundle-id-is-ios-bundle-id 0 "ios-device: signed" "" device.app IOS_BUNDLE_ID=$id -- sign --identity "$who" --profile @P@/good
	# sign: --app names the bundle (IOS_APP, a missing one, is not read)
	dt_expect=$sign_calls dt_after=$sign_after
	dt_case sign-ok-app-option 0 "ios-device: signed Quake2.app for $id" "" device.app IOS_APP=@P@/none.app -- sign --identity "$who" --profile @P@/good --app @APP@
	# sign: codesign failing, hanging, or the signature not verifying; the
	# errors it repeats the identity, the team and the path in are printed
	# with placeholders, and the bundle is left with no profile and no
	# signature (a bundle signed before too)
	unsigned_after='[ ! -e Quake2.app/embedded.mobileprovision ] && [ ! -e Quake2.app/_CodeSignature ] && [ ! -e Quake2.app/quake2.cstemp ] || echo "the bundle is left with a profile, a signature or a quake2.cstemp"'
	# an identity that is a part of the paths ("case") does not break them
	once_after='[ "$(grep -c "codesign said something that is not shown" out)" = 1 ] || echo "it does not say once that lines are not shown"'
	dt_after="$unsigned_after
		$once_after"
	dt_case sign-codesign-fails 1 "<identity>: no identity found" signfail device.app -- sign --identity "$who" --profile @P@/good
	dt_after="$unsigned_after
		$once_after"
	dt_case sign-resign-fails 1 "<identity>: no identity found" signfail signed.app -- sign --identity "$who" --profile @P@/good
	dt_after="$unsigned_after
		$once_after"
	dt_case sign-identity-in-paths 1 "<identity>: no identity found" signfail device.app -- sign --identity case --profile @P@/good
	dt_after="$unsigned_after
		$once_after"
	dt_case sign-identity-hash-signer 1 "Quake2.app: errSecInternalComponent" signchain device.app \
		FAKE_SIGNER="Apple Development: $who ($team)" -- sign --identity 0123456789ABCDEF0123456789ABCDEF01234567 --profile @P@/good
	# codesign's texts that name certificates, and one that nobody listed
	# with an allowed text in it: a fixed line, and nothing of the name
	local cert2="Apple Development: placeholder@example.org (PLACEHOLDR)" form=0 says
	local several="more than one signing identity fits: \"security find-identity -v -p codesigning\" lists them"
	noname_after='[ "$(grep -c -e placeholder@ -e PLACEHOLDR -e "Team Provisioning" out)" = 0 ] || echo "it printed a certificate'"'"'s name"'
	for says in "ambiguous (matches \"$cert2\" and \"$cert2 2\" in login.keychain-db)" "ambiguous (matches \"$cert2\" in a.keychain-db and \"$cert2 2\" in b.keychain-db)" \
		"ambiguous hash specification ($cert2 or $cert2 2)"; do
		form=$((form + 1))
		dt_after="$unsigned_after
			$noname_after"
		dt_case sign-ambiguous-$form 1 "$several" signsays device.app FAKE_SAYS="Apple Development: $says" -- sign --identity "Apple Development" --profile @P@/good
	done
	dt_after="$unsigned_after
		$noname_after"
	dt_case sign-unusable-identity 1 "the signing identity cannot be used for signing code" signsays device.app \
		FAKE_SAYS="$cert2: this identity cannot be used for signing code" -- sign --identity "Apple Development" --profile @P@/good
	dt_after="$noname_after
		$once_after"
	dt_case sign-unknown-text 1 "codesign failed on Quake2.app" signsays device.app FAKE_SAYS="a new text about $cert2
Apple Development: no identity found, $cert2" -- sign --identity "Apple Development" --profile @P@/good
	dt_after=$unsigned_after
	dt_case sign-codesign-hangs 1 "timed out after 2 s" signhang device.app IOS_DEVICE_SIGN_SECONDS=2 -- sign --identity "$who" --profile @P@/good
	dt_after=$unsigned_after
	dt_case sign-says-prompt 1 "a keychain prompt may be on the screen" signhang device.app IOS_DEVICE_SIGN_SECONDS=8 -- sign --identity "$who" --profile @P@/good
	# a quake2.cstemp that a killed codesign left; every other file of the bundle stays
	cp -R "$sroot/device.app" "$sroot/cstemp.app" && : > "$sroot/cstemp.app/quake2.cstemp" && : > "$sroot/cstemp.app/other.cstemp" || die "cannot make cstemp.app"
	dt_after='[ -e Quake2.app/other.cstemp ] && [ -e Quake2.app/quake2 ] || echo "sign removed another file of the bundle"'
	dt_case sign-after-killed-codesign 0 "ios-device: signed" "" cstemp.app -- sign --identity "$who" --profile @P@/good
	dt_after=$unsigned_after
	dt_case sign-verify-fails 1 "Quake2.app: a sealed resource is missing or invalid" verifyfail device.app -- sign --identity "$who" --profile @P@/good
	# an interrupt during a step: TERM, QUIT (Ctrl-\) or HUP to the script,
	# INT to its process group; a step that ignores TERM too is killed
	# after the grace
	dt_signal sign-term-hang TERM signhang device.app -- sign --identity "$who" --profile @P@/good
	dt_signal sign-term-stuck TERM signstuck device.app -- sign --identity "$who" --profile @P@/good
	dt_signal sign-int-hang INT signhang device.app -- sign --identity "$who" --profile @P@/good
	dt_signal sign-quit-hang QUIT signhang device.app -- sign --identity "$who" --profile @P@/good
	dt_signal sign-hup-hang HUP signhang device.app -- sign --identity "$who" --profile @P@/good
	dt_signal install-int-hang INT devhang signed.app -- install --device "$dev"
	dt_signal launch-term-hang TERM devhang signed.app -- launch --device "$dev"
	# install and launch
	dt_case install-no-device 2 "usage: scripts/ios-device.sh install" "" signed.app -- install
	dt_case install-empty-device 2 "usage: scripts/ios-device.sh install" "" signed.app -- install --device ""
	dt_case install-device-option 2 "usage: scripts/ios-device.sh install" "" signed.app -- install --device -x
	dt_case install-device-space 2 "usage: scripts/ios-device.sh install" "" signed.app -- install --device "a b"
	dt_case install-unsigned 1 "is not signed" "" device.app -- install --device 00000000-SELFTEST
	dt_case install-signed-ad-hoc 1 "is not signed" "" adhoc.app -- install --device 00000000-SELFTEST
	dt_case install-profile-not-signed 1 "is not signed" "" profiled.app -- install --device 00000000-SELFTEST
	dt_case install-limit-not-digits 1 "IOS_DEVICE_INSTALL_SECONDS must be" "" signed.app IOS_DEVICE_INSTALL_SECONDS=-1 -- install --device 00000000-SELFTEST
	dt_expect="xcrun|devicectl|device|install|app|--device|00000000-SELFTEST|@APP@|"
	dt_case install-ok 0 "ios-device: installed" "" signed.app -- install --device 00000000-SELFTEST
	dt_expect="xcrun|devicectl|device|install|app|--device|00000000-SELFTEST|@APP@|"
	dt_case install-ok-env 0 "ios-device: installed" "" signed.app IOS_DEVICE=00000000-SELFTEST -- install
	# the default app, build/ios-iphoneos/release/Quake2.app in the repository, named relative to it
	dt_default=1 dt_expect="xcrun|devicectl|device|install|app|--device|00000000-SELFTEST|@REPO@/build/ios-iphoneos/release/Quake2.app|"
	dt_case install-ok-default-app 0 "ios-device: installed build/ios-iphoneos/release/Quake2.app ($id)" "" - -- install --device 00000000-SELFTEST
	dt_after='grep -q -F "directory, <path>, or in the scratch directory, <scratch>/b" out || echo "the home or the scratch path is not printed as its placeholder"'
	dt_case install-fails 1 "(DeviceIdentifier = <device>)" devfail signed.app -- install --device 00000000-SELFTEST
	dt_case install-hangs 1 "timed out after 2 s" devhang signed.app IOS_DEVICE_INSTALL_SECONDS=2 -- install --device 00000000-SELFTEST
	dt_case launch-no-device 2 "usage: scripts/ios-device.sh launch" "" signed.app -- launch +map base1
	dt_case launch-no-app 1 "is not an app bundle" "" - -- launch --device 00000000-SELFTEST
	dt_expect="xcrun|devicectl|device|process|launch|--device|00000000-SELFTEST|--terminate-existing|$id|--|+set|vid_renderer|metal|+map|base1|"
	dt_case launch-ok 0 "ios-device: launched" "" signed.app -- launch --device 00000000-SELFTEST +set vid_renderer metal +map base1
	dt_expect="xcrun|devicectl|device|process|launch|--device|00000000-SELFTEST|--terminate-existing|$id|--|+map|base1|"
	dt_case launch-ok-dashdash 0 "ios-device: launched" "" signed.app -- launch --device 00000000-SELFTEST -- +map base1
	dt_case launch-fails 1 "(DeviceIdentifier = <device>)" devfail signed.app -- launch --device 00000000-SELFTEST
	dt_case launch-hangs 1 "timed out after 2 s" devhang signed.app IOS_DEVICE_LAUNCH_SECONDS=2 -- launch --device 00000000-SELFTEST
	dt_case no-command 2 "usage: scripts/ios-device.sh sign|install|launch" "" device.app --
	selftest_deploy
	[ "$ncase" -gt 0 ] || die "selftest: no case is named $dt_only"
	if [ "$nfail" -ne 0 ]; then
		echo "ios-device: selftest: $nfail of $ncase cases failed"
		exit 1
	fi
	echo "ios-device: selftest: ok ($ncase cases)"
	_ok=1
	exit 0
}

# deploy's cases, called by selftest (its variables are this function's too).
# Their scenarios start with "dev": a refusal after the device was looked up
# has called the fake xcrun.
selftest_deploy()
{
	local list files cms sign install copy pads opts="--bundle-id $pid --data @D@/data"
	device_json() # <name> <type> <reality> <transport> <tunnel> <udid> <identifier> [<pairing>]
	{
		printf '{"connectionProperties":{"pairingState":"%s","transportType":"%s","tunnelState":"%s"},"deviceProperties":{"name":"%s"},"hardwareProperties":{"deviceType":"%s","reality":"%s","udid":"%s"},"identifier":"%s"}' "${8:-paired}" "$4" "$5" "$1" "$2" "$3" "$6" "$7"
	}
	# dep_case <name> <status> <text> <scenario> <profiles> <devices> [VAR=value]... -- <arguments>...:
	# dt_case with the scratch repository's script, a data folder that holds
	# more than may be copied, the named profiles where Xcode keeps them (the
	# last in the older place), and the devices; dep_app is the bundle of
	# IOS_APP, "-" for the one the fake make leaves; dep_files the device's
	# list of files, dep_renewed the profile the fake xcodebuild makes
	dep_case()
	{
		local name=$1 want=$2 text=$3 sc=$4 profiles=$5 devices=$6 app=${dep_app:-person.app} f d=$sroot/case/$1 to
		shift 6
		[ -z "$dt_only" ] || [ "$dt_only" = "$name" ] || [ "$name $dt_only" = "deploy-sign-hangs deploy-int-hang" ] || { dt_expect= dt_after= dep_app= dep_files= dep_renewed=; return 0; }
		mkdir -p "${d:?}/state" "${d:?}/data/baseq2/players" "${d:?}/data/baseq2/video" "${d:?}/data/baseq2/music" "${d:?}/data/baseq2/save" "${d:?}/empty" || die "cannot create $d"
		for f in pak0.pak pak1.pak config.cfg autoexec.cfg game.dylib save/current; do echo data > "${d:?}/data/baseq2/$f"; done
		to="$d/Library/Developer/Xcode/UserData/Provisioning Profiles"
		mkdir -p "$to" "$d/Library/MobileDevice/Provisioning Profiles" || die "cannot create $d/Library"
		for f in $profiles; do
			cp "$p/$f" "$to/$f.mobileprovision" || die "cannot copy $f"
			to="$d/Library/MobileDevice/Provisioning Profiles"
		done
		printf '{"result":{"devices":[%s]}}' "$devices" > "${d:?}/state/devices.json"
		[ -z "${dep_files:-}" ] || printf '%s' "$dep_files" > "${d:?}/state/files.json"
		[ -z "${dep_renewed:-}" ] || cp "$p/$dep_renewed" "${d:?}/state/renewed"
		dt_default=app
		[ "$app" != - ] || dt_default=1
		dep_app= dep_files= dep_renewed=
		dt_case "$name" "$want" "$text" "$sc" "$app" "$@"
	}
	pads="$(device_json 'Selftest Sim' iPhone simulated sameMachine disconnected SIM SIM),$(device_json 'Selftest Off' iPhone physical '' unavailable OFF OFF),$(device_json 'Selftest Watch' appleWatch physical localNetwork connected WATCH WATCH)"
	local none=$pads
	pads="$pads,$(device_json 'Selftest Pad' iPad physical wired connected "$dev" CORE-SELFTEST)"
	local two="$pads,$(device_json 'Selftest Phone' iPhone physical localNetwork disconnected 00000000-PHONE CORE-PHONE)"
	list="xcrun|devicectl|list|devices|--json-output|OUT|"
	cms="security|cms|-D|-i|@D@/Library/Developer/Xcode/UserData/Provisioning Profiles/fits.mobileprovision|-o|OUT|"
	sign="$cms
codesign|--force|--sign|$who|--entitlements|ENT|--timestamp=none|@APP@|
codesign|--verify|--strict|@APP@|"
	install="xcrun|devicectl|device|install|app|--device|$dev|@APP@|"
	files="xcrun|devicectl|device|info|files|--device|$dev|--domain-type|appDataContainer|--domain-identifier|$pid|--subdirectory|Documents/baseq2|--no-recurse|--json-output|OUT|"
	copied() # <name>...: the calls that copy them
	{
		for f in "$@"; do
			echo "xcrun|devicectl|device|copy|to|--device|$dev|--domain-type|appDataContainer|--domain-identifier|$pid|--source|@D@/data/baseq2/$f|--destination|Documents/baseq2/$f|--timeout|900|"
		done
	}
	copy=$(copied pak0.pak pak1.pak players video music)

	# the whole run: every step, in order, the values from the options, from
	# the environment and from config.mk; nothing else of the data is copied
	local whole="$list
$cms
make|-C|@REPO@|ios|IOS_SDK=iphoneos|IOS_BUNDLE_ID=$pid|
${sign//@APP@/@REPO@/build/ios-iphoneos/release/Quake2.app}
${install//@APP@/@REPO@/build/ios-iphoneos/release/Quake2.app}
$files
$copy"
	dep_app=- dt_expect=$whole
	dep_case deploy-ok 0 "ios-device: copied music" devok fits "$pads" -- deploy $opts --identity "$who"
	dep_app=- dt_expect=$whole
	dep_case deploy-ok-env 0 "ios-device: copied music" devok fits "$pads" IOS_BUNDLE_ID=$pid IOS_DATA=@D@/data IOS_SIGN_IDENTITY="$who" -- deploy
	printf '%s\n' "IOS_BUNDLE_ID = org.example.older" "IOS_BUNDLE_ID = $pid" "IOS_DATA := $sroot/case/deploy-ok-config/data  " "IOS_SIGN_IDENTITY=$who" "IOS_TEAM ?= $team" > "$sroot/repo/config.mk"
	dep_app=- dt_expect=$whole
	dep_case deploy-ok-config 0 "ios-device: copied music" devok fits "$pads" -- deploy
	rm -f "${sroot:?}/repo/config.mk"
	# the app is the one the build wrote, wherever DEBUG, ASAN, UBSAN or IOS_ROOT puts it (FIX485): an older app of
	# the same bundle identifier lies in the release folder and in the build's own, and neither is signed
	older() # <folder>
	{
		mkdir -p "$1" && rm -rf "${1:?}/Quake2.app" && cp -R "$sroot/person.app" "$1/Quake2.app" && : > "$1/Quake2.app/older" || die "cannot make the older app"
	}
	built_case() # <name> <folder the build writes to> <line of config.mk, or nothing> [VAR=value]...
	{
		local name=$1 at=$2 line=$3 said=Quake2.app
		shift 3
		case $at in @REPO@/[!.]*) said=${at#@REPO@/}/Quake2.app ;; esac
		older "$sroot/repo/build/ios-iphoneos/release"
		older "${at/@REPO@/$sroot/repo}"
		printf '%s\n' "$line" > "$sroot/repo/config.mk"
		dep_app=- dt_expect=${whole//@REPO@\/build\/ios-iphoneos\/release/$at}
		dt_after='[ ! -e "${at/@REPO@/$sroot/repo}/Quake2.app/older" ] || echo "it signed an older app"'
		dep_case "$name" 0 "ios-device: signed $said for " devok fits "$pads" "$@" -- deploy $opts --identity "$who"
		rm -f "${sroot:?}/repo/config.mk"
	}
	local debug=@REPO@/build/ios-iphoneos/debug
	built_case deploy-debug-env "$debug" "" DEBUG=1
	built_case deploy-asan-env "$debug" "" ASAN=1
	built_case deploy-ubsan-env "$debug" "" UBSAN=1
	built_case deploy-root-env "$sroot_p/out.a+b@c-1" "" IOS_ROOT="$sroot_p/out.a+b@c-1"
	built_case deploy-debug-config "$debug" "DEBUG = 1"
	built_case deploy-asan-config "$debug" "ASAN := 1"
	built_case deploy-ubsan-config "$debug" "UBSAN ?= 1"
	built_case deploy-root-config "$sroot_p/rel.a+b@c-1" "IOS_ROOT = ../rel.a+b@c-1"
	built_case deploy-root-names-id "$sroot_p/repo/build/$pid" "" IOS_ROOT="build/$pid" IOS_TEAM="$team"
	built_case deploy-root-names-team "$sroot_p/repo/build/$team" "" IOS_ROOT="build/$team" IOS_TEAM="$team"
	built_case deploy-root-names-profile-team "$sroot_p/repo/build/$team" "" IOS_ROOT="build/$team"
	built_case deploy-root-names-device "$sroot_p/repo/build/$dev" "" IOS_ROOT="build/$dev" IOS_DEVICE="$dev"
	# no line names such a folder: of a build that fails there, of make's refusal of it, or when --app gives it. The
	# script does not know the profile's team before it signs
	printf '%s\n' 'ios: $(IOS_ROOT)/obj/x.o' '$(IOS_ROOT)/obj/x.o: ; false' > "$sroot/repo/config.mk"
	dep_app=- dep_case deploy-fails-names-team 1 "make: *** [<path>/x.o] Error 1" devok fits "$pads" IOS_ROOT="$sroot_p/repo/build/$team" -- deploy $opts
	printf '%s\n' '$(error IOS_ROOT must be one path, not "$(IOS_ROOT)")' > "$sroot/repo/config.mk"
	dep_app=- dep_case deploy-refused-names-team 1 "*** IOS_ROOT must be one path" devok fits "$pads" IOS_ROOT="~$team" -- deploy $opts
	rm -f "${sroot:?}/repo/config.mk"
	older "$sroot/repo/build/$team"
	dep_app=- dep_case deploy-app-names-team 0 "ios-device: signed Quake2.app for " devok fits "$pads" -- deploy $opts --identity "$who" --app "$sroot_p/repo/build/$team/Quake2.app"
	dep_app=- dep_case deploy-folder-names-team 1 "the app is not an app bundle" devok fits "$pads" -- deploy $opts --app "$sroot_p/repo/build/$team"
	older "$sroot/repo/build/$team" # and the profile cannot be copied there: a link to nowhere has its name
	ln -s nowhere/x "$sroot/repo/build/$team/Quake2.app/embedded.mobileprovision" || die "cannot make the link"
	dep_app=- dep_case deploy-profile-not-copied 1 "cannot copy the profile into Quake2.app" devok fits "$pads" -- deploy $opts --app "$sroot_p/repo/build/$team/Quake2.app"
	rm -rf "${sroot:?}/repo/build/$team/Quake2.app" && cp -R "$sroot/device.app" "$sroot/repo/build/$team/Quake2.app" || die "cannot make the app"
	dt_default=1 dt_case sign-app-names-team 0 "ios-device: signed Quake2.app for $id" "" - -- sign --identity "$who" --profile @P@/good --app "$sroot_p/repo/build/$team/Quake2.app"
	# a line before the rule's own does not count
	built_case deploy-false-line @REPO@/build/ios-iphoneos/release '$(info ===> APP /nowhere/Quake2.app)'
	dep_app=- dep_case deploy-unsigned-debug 1 "build/ios-iphoneos/debug/Quake2.app is not signed: scripts/ios-device.sh sign --app" devok fits "$pads" DEBUG=1 -- deploy $opts --skip sign
	# a build that ends well, writes nothing and names no app (make -n)
	dep_app=- dt_after='grep -q codesign state/calls && echo "it signed an older app"'
	dep_case deploy-build-names-no-app 1 "did not say which app it wrote" devok fits "$pads" MAKEFLAGS=n -- deploy $opts
	# a build that names an app which is not there (make -i, a folder that cannot be made), an older one in the release folder
	older "$sroot/repo/build/ios-iphoneos/release"
	dep_app=- dep_case deploy-named-not-there 1 "the app that the build names is not there" devok fits "$pads" MAKEFLAGS=i IOS_ROOT=Makefile/x -- deploy $opts --identity "$who"
	# without the build step nothing moves: the release folder's app, or the one named
	older "$sroot/repo/build/ios-iphoneos/release"
	dep_app=- dt_expect=$(printf '%s\n' "$whole" | grep -v '^make|')
	dep_case deploy-skip-build-debug 0 "ios-device: build left out" devok fits "$pads" DEBUG=1 -- deploy $opts --identity "$who" --skip build
	older "$sroot/named"
	dep_app=- dt_expect=$(printf '%s\n' "${whole//@REPO@\/build\/ios-iphoneos\/release/$sroot/named}" | grep -v '^make|')
	dep_case deploy-app-debug 0 "ios-device: build left out" devok fits "$pads" DEBUG=1 -- deploy $opts --identity "$who" --app "$sroot/named/Quake2.app"
	# steps left out: nothing of them is called
	dt_expect=$list
	dep_case deploy-skip-all 0 "ios-device: data left out" devok "" "$pads" -- deploy --bundle-id "$pid" --skip build --skip sign --skip install --skip data
	dt_expect="$list
$files
$copy" dt_after='for s in build sign install; do grep -q "^ios-device: $s left out\$" out || echo "it does not say that $s is left out"; done'
	dep_case deploy-data-only 0 "ios-device: copied pak0.pak" devok "" "$pads" -- deploy $opts --skip sign --skip install
	# the rule of which data is copied, scripts/lib/ios-data.sh (TASK345): the paks and the three folders,
	# and a config file, a game library, a stray or upper case pak and the other folders refused
	mkdir -p "$sroot/rule-src/baseq2/players" "$sroot/rule-src/baseq2/video" "$sroot/rule-src/baseq2/music" "$sroot/rule-src/baseq2/maps" && : > "$sroot/rule-src/baseq2/pak0.pak" && : > "$sroot/rule-src/baseq2/pak1.pak"
	: > "$sroot/rule-src/baseq2/config.cfg"; : > "$sroot/rule-src/baseq2/game.dylib"; : > "$sroot/rule-src/baseq2/PAK2.PAK"
	rule_got=$(ios_data_list "$sroot/rule-src" 2>&1 | tr '\n' ' ')
	rule_bad=
	[ "$rule_got" = "pak0.pak pak1.pak players video music " ] || rule_bad="copies \"$rule_got\""
	for rule_n in pak0.pak players video music; do
		ios_data_refusal "$rule_n" > /dev/null 2>&1 && rule_bad="$rule_bad, refuses $rule_n"
	done
	for rule_n in config.cfg game.dylib PAK2.PAK maps other stray.pak.txt $'pak0.pak\n..\npak1.pak'; do
		[ -n "$(ios_data_refusal "$rule_n" 2>&1)" ] || rule_bad="$rule_bad, accepts $rule_n"
	done
	# counted only when it is asked for: an unknown case name must leave no case (FIX469)
	case $dt_only in ''|data-rule) ncase=$((ncase + 1)) ;; *) rule_bad= ;; esac
	if [ -n "$rule_bad" ]; then
		nfail=$((nfail + 1)); echo "ios-device: selftest: FAIL data-rule: $rule_bad"
	fi
	# a pak whose name holds line breaks is refused and nothing outside baseq2/ is copied: read as lines
	# it would name "..", the data folder, and copy pak0.pak and pak1.pak twice (TASK345)
	mkdir -p "$sroot/case/deploy-data-newline/data/baseq2" && echo data > "$sroot/case/deploy-data-newline/data/baseq2/"$'pak0.pak\n..\npak1.pak' ||
		die "cannot make the pak with line breaks"
	dt_expect="$list
$files
$copy" dt_after='grep -q -F "is not copied: a name with a line break in it is not copied" out || echo "it does not refuse the name with line breaks"'
	dep_case deploy-data-newline 0 "ios-device: copied pak0.pak" devok "" "$pads" -- deploy $opts --skip sign --skip install
	# a pak with the same size is not copied again, one with another size is
	dep_files='{"result":{"files":[{"name":"pak0.pak","metadata":{"size":5},"x":null},{"relativePath":"Documents/baseq2/pak1.pak","size":4}]}}' dt_expect="$list
$files
$(copied pak1.pak players video music)"
	dep_case deploy-same-size 0 "pak0.pak is on the device with the same size" devok "" "$pads" -- deploy $opts --skip sign --skip install
	# the device
	dep_case deploy-no-device 1 "no iPhone or iPad is connected" devok fits "$none" -- deploy $opts
	dep_case deploy-unpaired-device 1 "no iPhone or iPad is connected (a cable, the device unlocked and paired with this Mac)" devok fits \
		"$none,$(device_json 'Selftest New' iPad physical wired disconnected 00000000-NEW CORE-NEW unpaired)" -- deploy $opts
	dt_after='grep -q -F "  Selftest Pad (iPad)" out && grep -q -F "  Selftest Phone (iPhone)" out || echo "it does not list both"; grep -q -e Sim -e Off -e Watch out && echo "it lists a device that cannot be used"'
	dep_case deploy-two-devices 1 "name one with --device" devok fits "$two" -- deploy $opts
	dep_case deploy-unknown-device 1 "is the one --device names" devok fits "$two" -- deploy $opts --device "Selftest Off"
	dt_expect=$list
	dep_case deploy-device-by-name 0 "the device is the connected iPad" devok "" "$two" -- deploy --bundle-id "$pid" --device "Selftest Pad" --skip sign --skip install --skip data
	dep_case deploy-list-fails 1 "devicectl list devices failed" devfail fits "$pads" -- deploy $opts
	# the profile: the one that fits and expires last, from both directories
	dt_after='cmp -s Quake2.app/embedded.mobileprovision "'"$p"'/fits-longer" || echo "it did not take the profile that expires last"'
	dep_case deploy-longest-profile 0 "valid until 2999-06-01" devok "otherdevice fits fits-longer expired otherid garbage" "$pads" -- deploy $opts --skip install --skip data
	dep_case deploy-other-team 0 "valid until $when" devok "fits fits-otherteam" "$pads" -- deploy $opts --team "$team" --skip install --skip data
	local noprofile="--renew-profile makes one through Xcode, which registers the device"
	dt_after='grep -q -e xcodebuild -e codesign state/calls && echo "it renewed or signed"'
	dep_case deploy-no-profile 1 "$noprofile" devok "expired otherdevice otherid" "$pads" -- deploy $opts --team "$team"
	dep_case deploy-no-profile-of-team 1 "lists the device for the team given" devok fits-otherteam "$pads" -- deploy $opts --team "$team"
	dep_case deploy-given-profile-other-team 1 "the given profile does not fit: it is not for the team given" devok fits "$pads" -- deploy $opts --team "$team" --profile @P@/fits-otherteam
	dep_case deploy-given-profile-unfit 1 "the given profile does not fit" devok fits "$pads" -- deploy $opts --renew-profile --team "$team" --profile @P@/expired
	dep_case deploy-renew-no-team 1 "needs the developer team's identifier" devok expired "$pads" -- deploy $opts --renew-profile
	dep_renewed=fits dt_after='[ "$(grep -n "will be registered with your developer team" out | cut -d : -f 1)" = 2 ] || echo "it does not say first that the device will be registered"
		grep -F "xcodebuild|-project|OUT|-scheme|Placeholder|-destination|id='"$dev"'|-derivedDataPath|OUT|-allowProvisioningUpdates|-allowProvisioningDeviceRegistration|PRODUCT_BUNDLE_IDENTIFIER='"$pid"'|DEVELOPMENT_TEAM='"$team"'|build|" state/calls > /dev/null || echo "xcodebuild was called in another way"'
	dep_case deploy-renews 0 "valid until $when" devok expired "$pads" -- deploy $opts --renew-profile --team "$team" --skip install --skip data
	dt_after='grep -q xcodebuild state/calls && echo "it renewed a valid profile"'
	dep_case deploy-valid-not-renewed 0 "valid until $when" devok fits "$pads" -- deploy $opts --renew-profile --team "$team" --skip install --skip data
	dep_case deploy-renews-nothing 1 "no profile that fits is there" devok expired "$pads" -- deploy $opts --renew-profile --team "$team"
	mv "$sroot/repo/stuff/ios/profile-app" "$sroot/profile-app" || die "cannot take the template away"
	dep_case deploy-renew-no-template 1 "cannot copy stuff/ios/profile-app" devok expired "$pads" -- deploy $opts --renew-profile --team "$team"
	mv "$sroot/profile-app" "$sroot/repo/stuff/ios/" || die "cannot put the template back"
	# nothing of a failed xcodebuild's text is printed
	local renew="deploy $opts --renew-profile --team $team"
	dt_after=$noname_after
	dep_case deploy-renew-hangs 1 "not renewed: the time limit passed" devrenewhang expired "$pads" IOS_DEVICE_RENEW_SECONDS=2 FAKE_SAYS="Signing Identity:     \"$cert2\"
Provisioning Profile: \"iOS Team Provisioning Profile: x\"
                      (00000000-0000-0000-0000-000000000000)
    /usr/bin/codesign --force --sign 0123 Placeholder.app" -- $renew
	dt_after=$noname_after
	dep_case deploy-renew-other-certificate 1 "run by hand: cp -R stuff/ios/profile-app DIRECTORY && xcodebuild -project DIRECTORY/Placeholder.xcodeproj" devrenewfail expired "$pads" \
		FAKE_SAYS="error: Provisioning profile \"iOS Team Provisioning Profile: x\" doesn't include signing certificate \"$cert2\"." -- $renew
	dt_after=$noname_after
	dep_case deploy-renew-unknown-text 1 "run by hand: cp -R stuff/ios/profile-app DIRECTORY && xcodebuild -project DIRECTORY/Placeholder.xcodeproj" devrenewfail expired "$pads" FAKE_SAYS="a new text about $cert2" -- $renew
	dt_after=$noname_after
	dep_case deploy-renew-no-account 1 "Xcode has no working account for the team" devrenewfail expired "$pads" \
		FAKE_SAYS="error: No Account for Team \"PLACEHOLDR\". Add a new account in Accounts settings or verify that your accounts have valid credentials." -- $renew
	dt_after=$noname_after
	dep_case deploy-renew-unregistered 1 "the device is not registered with the team, and Xcode could not register it. To see Xcode's own text" devrenewfail expired "$pads" \
		FAKE_SAYS="error: Your device is not registered in your developer account \"$cert2\"." -- $renew
	dt_after=$noname_after
	dep_case deploy-renew-no-device 1 "Xcode cannot use the device: connect it, unlock it and turn on Developer Mode. To see Xcode's own text" devrenewfail expired "$pads" \
		FAKE_SAYS="xcodebuild: error: Unable to find a destination matching the provided destination specifier: $cert2" -- $renew
	# the command printed by hand works on a copy: the fake Xcode writes into its project folder
	dt_after='mkdir -p stuff/ios && cp -R "${sroot:?}/repo/stuff/ios/profile-app" stuff/ios/ || echo "cannot copy the template"
		cmd=$(grep -o "run by hand: .*" out | head -n 1); cmd=${cmd#run by hand: }; cmd=${cmd% (DIRECTORY is a new folder)}
		[ -n "$cmd" ] || { echo "no command is printed"; exit 0; }
		cmd=${cmd//DIRECTORY/xc}; cmd=${cmd//DEVICE/dev}; cmd=${cmd//TEAM/tm}; cmd=${cmd//=ID/=x.y}
		(export PATH="$sroot/bin:$PATH" FAKE_STATE="$PWD/state" FAKE_SCENARIO=devok HOME="$PWD"; eval "$cmd") > by-hand.out 2>&1 || { echo "the printed command fails: $(head -n 3 by-hand.out | tr "\n" " ")"; exit 0; }
		[ -f xc/xcode-wrote-here ] || echo "the printed command did not build the copy"
		diff -r stuff/ios/profile-app "$sroot/repo/stuff/ios/profile-app" > /dev/null || echo "the printed command wrote into the template"'
	dep_case deploy-renew-by-hand 1 "run by hand: cp -R stuff/ios/profile-app DIRECTORY" devrenewfail expired "$pads" FAKE_SAYS="a new text" -- $renew
	# what a failing devicectl may print: the team, the device's name and identifier, any team's app
	local bad_install="--bundle-id $id --skip build --skip sign --skip data --team $team"
	dt_after='grep -F "<team>" out > /dev/null || echo "the team is not replaced"; grep -F "SELFTEAM" out > /dev/null && echo "the team is printed"'
	dep_app=signed.app dep_case deploy-install-names-team 1 "ERROR: no app of <team>" devsays fits "$pads" FAKE_SAYS="ERROR: no app of $team" -- deploy $bad_install
	dt_after='grep -F "ERROR: Selftest Pad was" out > /dev/null && echo "the device name is printed"; grep -F "ERROR: <device> was" out > /dev/null || echo "the name is not replaced"'
	dep_app=signed.app dep_case deploy-install-names-device 1 "ERROR: <device> was" devsays fits "$pads" FAKE_SAYS="ERROR: Selftest Pad was not found" -- deploy $bad_install
	dt_after='grep -F "CORE-SELFTEST" out > /dev/null && echo "the device identifier is printed"; grep -F "ERROR: <device> was" out > /dev/null || echo "the identifier is not replaced"'
	dep_app=signed.app dep_case deploy-install-names-device-id 1 "ERROR: <device> was" devsays fits "$pads" FAKE_SAYS="ERROR: CORE-SELFTEST was not found" -- deploy $bad_install
	dt_after='grep -F "OTHERTEAM" out > /dev/null && echo "another team is printed"'
	dep_app=signed.app dep_case deploy-install-over-other-team 1 "ERROR: <team>.<bundle identifier> and OTHER-TEAM-ID.org.example.other" devsays fits "$pads" FAKE_SAYS="ERROR: OTHERTEAM.$id and OTHER-TEAM-ID.org.example.other" -- deploy $bad_install
	# a failed tool's paths, whole lines (FIX469): a source's own name shows, also of a header that is missing, and no folder,
	# here one named after a team that the script was not told; the app's name shows for the app alone
	dt_after='[ "$(grep error: out)" = "<path>/common.h:1139:1: error: a <path>/b.metal
<path>: error: c
src/x.c:3:10: fatal error: '"'<path>/SDL.h'"' file not found
<path>/x.o: error: d <path>
Quake2.app/a: error: e Quake2.app Quake2.app/b" ] || echo "a line is not the one expected: $(grep error: out | tr "\n" "|")"'
	dep_app=signed.app dep_case deploy-paths 1 "devicectl device install app failed" devsays fits "$pads" \
		FAKE_SAYS="src/client/header/../../$team/common.h:1139:1: error: a src/../$team/b.metal
src/../$team.h/x.o: error: c
src/x.c:3:10: fatal error: '$team/SDL.h' file not found
Quake2.app-$team/x.o: error: d @D@/Quake2.app-$team
@D@/Quake2.app/a: error: e @D@/Quake2.app Quake2.app/b" -- deploy --bundle-id "$id" --skip build --skip sign --skip data
	# the values, the build, the bundle and the copy
	dt_after='[ ! -s state/calls ] || echo "it called a tool"'
	dep_case deploy-no-bundle-id 1 "no bundle identifier" devok fits "$pads" -- deploy --data @D@/data
	dt_after='[ ! -s state/calls ] || echo "it called a tool"'
	dep_case deploy-no-data 1 "no data folder" devok fits "$pads" -- deploy --bundle-id "$pid"
	dep_case deploy-empty-data 1 "the data folder has no baseq2/" devok fits "$pads" -- deploy --bundle-id "$pid" --data @D@/empty
	dep_case deploy-unknown-step 2 "usage: scripts/ios-device.sh deploy" devok fits "$pads" -- deploy $opts --skip launch
	dep_case deploy-identity-ad-hoc 2 "usage: scripts/ios-device.sh deploy" devok fits "$pads" -- deploy $opts --identity -
	dep_app=- dt_after='grep -q codesign state/calls && echo "it signed after a failed build"'
	dep_case deploy-build-fails 1 "x.c:1: error: broken" devmakefail fits "$pads" -- deploy $opts
	dep_app=device.app
	dep_case deploy-other-app 1 "has another bundle identifier than the one given" devok fits "$pads" -- deploy $opts
	dep_case deploy-unsigned 1 "is not signed" devok fits "$pads" -- deploy $opts --skip sign
	dt_after='grep -q -F "<data>/baseq2/pak0.pak" out || echo "the data folder is not printed as <data>"'
	dep_case deploy-copy-fails 1 "pak0.pak was not copied" devcopyfail fits "$pads" -- deploy $opts --skip sign --skip install
	# a data folder with a space, behind a link: each spelling is hidden
	if [ -z "$dt_only" ] || [ "$dt_only" = deploy-data-spellings ]; then
		mkdir -p "$sroot/case/deploy-data-spellings/real data/baseq2" && : > "$sroot/case/deploy-data-spellings/real data/baseq2/pak0.pak" \
			&& ln -s "real data" "$sroot/case/deploy-data-spellings/link dir" || die "cannot make the linked data folder"
	fi
	dt_after='[ "$(grep -c -x "<data>" out)" = 3 ] || echo "a spelling of the data folder is printed"'
	dep_case deploy-data-spellings 1 "pak0.pak was not copied" devcopyfail fits "$pads" -- deploy --bundle-id "$pid" --data "@D@/link dir" --skip sign --skip install
	dt_after=$noname_after
	dep_case deploy-unusable-identity 1 "the signing identity cannot be used for signing code" signsays fits "$pads" \
		FAKE_SAYS="$cert2: this identity cannot be used for signing code" -- deploy $opts
	# a relative data folder, whose name is a part of other words
	mkdir -p "$sroot/cwd/a/baseq2" && : > "$sroot/cwd/a/baseq2/pak0.pak" && cd "$sroot/cwd" || die "cannot make the relative data folder"
	dt_after=$noname_after
	dep_case deploy-ambiguous-identity 1 "$several" signsays fits "$pads" FAKE_SAYS="Apple Development: ambiguous (matches \"$cert2\" and \"$cert2 2\" in x)" -- deploy --bundle-id "$pid" --data a
	dt_after='grep -q -F -e "--source <data>/baseq2/pak0.pak --destination Documents/baseq2/pak0.pak" out || echo "the relative data folder garbles the line"'
	dep_case deploy-relative-data 1 "pak0.pak was not copied" devcopyfail fits "$pads" -- deploy --bundle-id "$pid" --data a --skip sign --skip install
	cd "$repo" || die "cannot go back to the repository"
	# ended while codesign waits: nothing is left of the signing (dt_signal). The second case takes the first's folder
	dep_case deploy-sign-hangs 1 "timed out after 2 s" signhang fits "$pads" IOS_DEVICE_SIGN_SECONDS=2 -- deploy $opts
	case $dt_only in ''|deploy-int-hang) ;; *) return 0 ;; esac
	cp -R "$sroot/case/deploy-sign-hangs" "$sroot/case/deploy-int-hang" && rm -rf "${sroot:?}/case/deploy-int-hang/Quake2.app" "${sroot:?}/case/deploy-int-hang/state/hang.pid" || die "cannot make deploy-int-hang"
	dt_default=app
	dt_signal deploy-int-hang INT signhang person.app -- deploy $opts
}

if [ $# -ge 1 ] && [ $# -le 2 ] && [ "$1" = --selftest ]; then
	dt_only=${2-}
	selftest
fi

# ---- the commands --------------------------------------------------------

mode=${1:-}
[ $# -ge 1 ] && shift
case $mode in
sign|install|launch|deploy) ;;
*) usage ;;
esac
identity=${IOS_SIGN_IDENTITY-}
profile=${IOS_PROFILE-}
device=${IOS_DEVICE-}
team=
tmp=
data= data_p= devname= devid= renew=
skip=${IOS_APP+ build}
app=${IOS_APP-$repo/build/ios-iphoneos/release/Quake2.app}
engine_args=()
while [ $# -gt 0 ]; do
	case $mode:$1 in
	sign:--identity|deploy:--identity) [ $# -ge 2 ] || usage "$mode"; identity=$2; shift 2 ;;
	sign:--profile|deploy:--profile) [ $# -ge 2 ] || usage "$mode"; profile=$2; shift 2 ;;
	install:--device|launch:--device|deploy:--device) [ $# -ge 2 ] || usage "$mode"; device=$2; shift 2 ;;
	deploy:--bundle-id) [ $# -ge 2 ] || usage deploy; IOS_BUNDLE_ID=$2; shift 2 ;;
	deploy:--data) [ $# -ge 2 ] || usage deploy; data=$2; shift 2 ;;
	deploy:--team) [ $# -ge 2 ] || usage deploy; team=$2; shift 2 ;;
	deploy:--renew-profile) renew=1; shift ;;
	deploy:--skip)
		case ${2-} in
		build|sign|install|data) skip="$skip $2"; shift 2 ;;
		*) usage deploy ;;
		esac ;;
	*:--app) [ $# -ge 2 ] || usage "$mode"; app=$2; skip="$skip build"; shift 2 ;;
	launch:--) shift; engine_args=("$@"); break ;;
	launch:*) engine_args=("$@"); break ;;
	*) usage "$mode" ;;
	esac
done
# conf <NAME> <value>: the value when an option gave one, else the
# environment's, else config.mk's last line for it
conf()
{
	local v=${2:-${!1-}}
	if [ -z "$v" ] && [ -f "$repo/config.mk" ]; then
		v=$(sed -n "s/^$1[[:space:]]*[:?]*=[[:space:]]*//p" "$repo/config.mk" | sed -n '$s/[[:space:]]*$//p')
	fi
	printf '%s\n' "$v"
}

case $mode in
deploy)
	IOS_BUNDLE_ID=$(conf IOS_BUNDLE_ID "${IOS_BUNDLE_ID-}")
	data=$(conf IOS_DATA "$data")
	team=$(conf IOS_TEAM "$team")
	device=$(conf IOS_DEVICE "$device")
	profile=$(conf IOS_PROFILE "$profile")
	identity=$(conf IOS_SIGN_IDENTITY "$identity")
	identity=${identity:-Apple Development}
	case $identity in
	-*) usage deploy ;;
	esac ;;
sign)
	[ -n "$identity" ] && [ -n "$profile" ] || usage sign
	case $identity in
	-*) usage sign ;;
	esac ;;
*)
	case $device in
	''|-*|*[!A-Za-z0-9-]*) usage "$mode" ;;
	esac ;;
esac

sign_s=${IOS_DEVICE_SIGN_SECONDS-300}
install_s=${IOS_DEVICE_INSTALL_SECONDS-300}
launch_s=${IOS_DEVICE_LAUNCH_SECONDS-120}
digits IOS_DEVICE_SIGN_SECONDS "$sign_s"
digits IOS_DEVICE_INSTALL_SECONDS "$install_s"
digits IOS_DEVICE_LAUNCH_SECONDS "$launch_s"
build_s=${IOS_DEVICE_BUILD_SECONDS-1800}
renew_s=${IOS_DEVICE_RENEW_SECONDS-600}
copy_s=${IOS_DEVICE_COPY_SECONDS-900}
digits IOS_DEVICE_BUILD_SECONDS "$build_s"
digits IOS_DEVICE_RENEW_SECONDS "$renew_s"
digits IOS_DEVICE_COPY_SECONDS "$copy_s"

for tool in plutil xcrun; do
	command -v "$tool" >/dev/null 2>&1 || die "$tool not found: a missing tool is a failure"
done
if [ "$mode" = sign ] || [ "$mode" = deploy ]; then
	for tool in security codesign; do
		command -v "$tool" >/dev/null 2>&1 || die "$tool not found: a missing tool is a failure"
	done
fi

# the app: a bundle with its Info.plist and executable
# name_app: appn, the app as messages name it. Only the two folders that the Makefile
# names are shown: one of the person's own may be named after a value (FIX469)
name_app()
{
	case ${app%/} in
	"$repo"/build/ios-iphoneos/release/Quake2.app|"$repo"/build/ios-iphoneos/debug/Quake2.app) appn=${app#"$repo"/} ;;
	*/Quake2.app|Quake2.app) appn=Quake2.app ;;
	*) appn="the app" ;;
	esac
}
name_app # the default's, --app's or IOS_APP's
read_app()
{
	[ -f "$app/Info.plist" ] && [ -f "$app/quake2" ] || die "$appn is not an app bundle (make ios IOS_SDK=iphoneos)"
	bid=$(plutil -extract CFBundleIdentifier raw -o - "$app/Info.plist" 2>/dev/null) || bid=
	case $bid in
	''|*[!A-Za-z0-9.-]*) die "$appn/Info.plist has no CFBundleIdentifier of letters, digits, dots and hyphens" ;;
	esac
	[ "$mode" = deploy ] || return 0
	[ "$bid" = "$IOS_BUNDLE_ID" ] || die "$appn has another bundle identifier than the one given"
	bid='<bundle identifier>'
}
[ "$mode" = deploy ] || read_app

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ios-device.XXXXXX" 2> /dev/null) || die "no scratch directory"
chmod 700 "${tmp:?}" || die "cannot make the scratch directory private"
# on any exit: the running command ended first, then a sign that did not
# finish undone, then the scratch directory removed; INT, TERM and QUIT
# exit 1 (bash runs no EXIT trap for an untrapped QUIT), HUP 129
unsign=
cleanup()
{
	stop_child 2
	if [ -n "$unsign" ]; then
		rm -f "${app:?}/embedded.mobileprovision"
		rm -rf "${app:?}/_CodeSignature"
		rm -f "${app:?}/quake2.cstemp"
	fi 2> /dev/null
	rm -rf "${tmp:?}"
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'on_signal 1' INT TERM QUIT
# HUP is trapped too, so one that comes while a command starts stops it
# (FIX192; the supervisor's fork window is sv_pid's since TASK221); it
# exits 129, as an untrapped HUP did through the EXIT cleanup
trap 'on_signal 129' HUP

# prompting <seconds> <log> <command>...: bounded, for a command that may
# wait on the keychain: its third poll, after about 3 s, says so
# (BENCH_BOUNDED_UNTIL: a test that never ends the command)
prompt_poll()
{
	polls=$((polls + 1))
	[ "$polls" != 3 ] || echo "ios-device: still waiting: a keychain prompt may be on the screen"
	return 1
}
prompting()
{
	local status=0
	polls=0
	BENCH_BOUNDED_UNTIL=prompt_poll
	bounded "$@" || status=$?
	BENCH_BOUNDED_UNTIL=
	return $status
}

do_sign()
{
	plat=$(plutil -extract CFBundleSupportedPlatforms.0 raw -o - "$app/Info.plist" 2>/dev/null) || plat=
	case $plat in
	iPhoneOS) ;;
	''|*[!A-Za-z0-9.-]*) die "$appn/Info.plist names no CFBundleSupportedPlatforms of letters, digits, dots and hyphens, not iPhoneOS: make ios IOS_SDK=iphoneos" ;;
	*) die "$appn is built for $plat, not iPhoneOS: make ios IOS_SDK=iphoneos" ;;
	esac
	if [ "$mode" = sign ] && [ -n "${IOS_BUNDLE_ID-}" ] && [ "$bid" != "$IOS_BUNDLE_ID" ]; then
		die "the app's CFBundleIdentifier is $bid, not IOS_BUNDLE_ID $IOS_BUNDLE_ID"
	fi
	[ -f "$profile" ] || die "the profile is not a file"
	dec=$tmp/profile.plist
	if ! bounded 60 "${tmp:?}/cms.out" security cms -D -i "$profile" -o "$dec" || ! plutil -lint -s "$dec" > /dev/null 2>&1; then
		die "the profile cannot be decoded (security cms -D, then plutil)"
	fi
	appid=$(plutil -extract Entitlements.application-identifier raw -o - "$dec" 2>/dev/null) || appid=
	case $appid in
	''|*[!A-Za-z0-9.*-]*) die "the profile has no application identifier (Entitlements.application-identifier)" ;;
	esac
	team=$(plutil -extract TeamIdentifier.0 raw -o - "$dec" 2>/dev/null) || team=
	case $team in
	''|*[!A-Za-z0-9]*) die "the profile has no team identifier (TeamIdentifier)" ;;
	esac
	case $appid in
	"$team".*) ;;
	*) die "the profile's application identifier does not start with its team identifier" ;;
	esac
	if [ "$mode" = sign ] && [ "${appid#"$team".}" != "$bid" ]; then # deploy's find_profile did
		die "the profile is for ${appid#"$team".}, not the app's $bid"
	fi
	ent=$tmp/entitlements.plist
	plutil -extract Entitlements xml1 -o "$ent" "$dec" > /dev/null 2>&1 || die "the profile's entitlements cannot be written to the scratch directory"
	# from here until "signed", any exit removes the profile and the signature again
	unsign=1
	rm -f "${app:?}/quake2.cstemp" 2> /dev/null
	cp "$profile" "$app/embedded.mobileprovision" 2> /dev/null || die "cannot copy the profile into $appn"
	if ! prompting "$sign_s" "${tmp:?}/codesign.out" codesign --force --sign "$identity" --entitlements "$ent" --timestamp=none "$app"; then
		forward_codesign "${tmp:?}/codesign.out"
		die "codesign failed on $appn"
	fi
	if ! bounded 60 "${tmp:?}/verify.out" codesign --verify --strict "$app"; then
		forward_codesign "${tmp:?}/verify.out"
		die "codesign --verify failed on $appn"
	fi
	unsign=
	echo "ios-device: signed $appn for $bid (embedded.mobileprovision, the profile's entitlements)"
}

do_install()
{
	[ -f "$app/embedded.mobileprovision" ] && [ -f "$app/_CodeSignature/CodeResources" ] \
		|| die "$appn is not signed: scripts/ios-device.sh sign --app DIR first (DIR is that app)"
	if ! bounded "$install_s" "${tmp:?}/install.out" xcrun devicectl device install app --device "$device" "$app"; then
		forward "${tmp:?}/install.out"
		die "devicectl device install app failed"
	fi
	echo "ios-device: installed $appn ($bid)"
}

# ---- deploy --------------------------------------------------------------

# the named tool failed: its error lines, or else its last ones
failed()
{
	grep -E 'error:|\*\*\* ' "$1" > "${tmp:?}/errors" || tail -n 5 "$1" > "${tmp:?}/errors"
	forward "${tmp:?}/errors"
	die "$2"
}

# pick_device: the one connected iPhone or iPad, or the one --device names, by
# its name, its UDID or its CoreDevice identifier; device becomes the UDID
dev() { plutil -extract "result.devices.$i.$1" raw -o - "$tmp/devices.json" 2>/dev/null | tr -d '[:cntrl:]'; }
pick_device()
{
	local i=0 n found=0 udid= kind= list= type name id
	if ! bounded 60 "${tmp:?}/list.out" xcrun devicectl list devices --json-output "${tmp:?}/devices.json"; then
		failed "${tmp:?}/list.out" "devicectl list devices failed"
	fi
	n=$(plutil -extract result.devices raw -o - "${tmp:?}/devices.json" 2>/dev/null) || n=
	bench_is_uint "$n" || die "the list of devicectl list devices cannot be read"
	while [ "$i" -lt "$n" ]; do
		type=$(dev hardwareProperties.deviceType) || type=
		case $(dev connectionProperties.pairingState):$type:$(dev hardwareProperties.reality):$(dev connectionProperties.transportType):$(dev connectionProperties.tunnelState) in
		unpaired:*|*:unavailable) ;;
		*:iPhone:physical:?*:*|*:iPad:physical:?*:*)
			name=$(dev deviceProperties.name) || name=
			id=$(dev identifier) || id=
			list="$list  $name ($type)
"
			if [ -z "$device" ] || [ "$device" = "$name" ] || [ "$device" = "$id" ] || [ "$device" = "$(dev hardwareProperties.udid)" ]; then
				found=$((found + 1)) devname=$name devid=$id kind=$type
				udid=$(dev hardwareProperties.udid) || udid=
			fi ;;
		esac
		i=$((i + 1))
	done
	[ -n "$list" ] || die "no iPhone or iPad is connected (a cable, the device unlocked and paired with this Mac)"
	if [ "$found" != 1 ]; then
		printf '%s' "$list" >&2
		[ "$found" = 0 ] || die "more than one iPhone or iPad fits: name one with --device (or its identifier, xcrun devicectl list devices)"
		die "no connected iPhone or iPad is the one --device names"
	fi
	case $udid in
	''|-*|*[!A-Za-z0-9-]*) die "the $kind has no identifier of letters, digits and hyphens" ;;
	esac
	device=$udid
	echo "ios-device: the device is the connected $kind"
}

# find_profile <file>...: profile and profile_end become those of the profile
# that fits and expires last; empty and false without one. With a team given,
# one of another team does not fit, and other_team says that one would have.
find_profile()
{
	local f end now dec=$tmp/found.plist
	now=$(date -u +%Y-%m-%dT%H:%M:%SZ)
	profile= profile_end= other_team=
	for f in "$@"; do
		[ -f "$f" ] || continue
		rm -f "${dec:?}"
		bounded 60 "${tmp:?}/cms.out" security cms -D -i "$f" -o "$dec" || continue
		end=$(plutil -extract Entitlements.application-identifier raw -o - "$dec" 2>/dev/null) || continue
		[ "${end#*.}" = "$IOS_BUNDLE_ID" ] || continue
		plutil -extract ProvisionedDevices xml1 -o - "$dec" 2>/dev/null | grep -F "<string>$device</string>" > /dev/null || continue
		end=$(plutil -extract ExpirationDate raw -o - "$dec" 2>/dev/null) || continue
		# both are UTC in one fixed form, so the order of the text is the order in time
		[[ "$end" > "$now" ]] || continue
		if [ -n "$team" ] && [ "$(plutil -extract TeamIdentifier.0 raw -o - "$dec" 2>/dev/null)" != "$team" ]; then
			other_team=' for the team given (one of another team does)'
			continue
		fi
		if [[ "$end" > "$profile_end" ]]; then profile=$f profile_end=$end; fi
	done
	[ -n "$profile" ]
}

xcode_profiles()
{
	find_profile "$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles"/*.mobileprovision \
		"$HOME/Library/MobileDevice/Provisioning Profiles"/*.mobileprovision
}

# renew_failed <status>: the cause, in words of this script. Nothing of
# xcodebuild's text is printed: it names certificates and accounts.
renew_failed()
{
	local log=$tmp/renew.out why
	# the command that shows Xcode's text, on a copy of the template: Xcode may write into its project folder
	local by_hand="To see Xcode's own text, which may name a certificate, run by hand: cp -R stuff/ios/profile-app DIRECTORY && xcodebuild -project DIRECTORY/Placeholder.xcodeproj -scheme Placeholder -destination id=DEVICE -derivedDataPath DIRECTORY/derived -allowProvisioningUpdates -allowProvisioningDeviceRegistration PRODUCT_BUNDLE_IDENTIFIER=ID DEVELOPMENT_TEAM=TEAM build (DIRECTORY is a new folder)"
	if [ "$1" = 124 ]; then
		why="the time limit passed (IOS_DEVICE_RENEW_SECONDS): a keychain prompt may have waited on the screen"
	elif grep -q -F -e 'No Account for Team' -e 'No Accounts' -e 'Add a new account in Accounts settings' "$log"; then
		why="Xcode has no working account for the team: add yours in Xcode's settings, Accounts"
	elif grep -q -F "registered in your developer account" "$log"; then
		why="the device is not registered with the team, and Xcode could not register it"
	elif grep -q -F "matching the provided destination specifier" "$log"; then
		why="Xcode cannot use the device: connect it, unlock it and turn on Developer Mode"
	else
		why="xcodebuild says something that this script does not know"
	fi
	die "the profile was not renewed: $why. $by_hand"
}

choose_profile()
{
	if [ -n "$profile" ]; then
		if ! find_profile "$profile"; then
			[ -z "$other_team" ] || die "the given profile does not fit: it is not for the team given"
			die "the given profile does not fit: it is for another bundle identifier, has expired or does not list the device"
		fi
	elif ! xcode_profiles; then
		[ -n "$renew" ] || die "no unexpired profile for the bundle identifier lists the device$other_team: --renew-profile makes one through Xcode, which registers the device with your developer team"
		case $team in
		''|*[!A-Za-z0-9]*) die "--renew-profile needs the developer team's identifier (--team, IOS_TEAM)" ;;
		esac
		echo "ios-device: renewing the profile through Xcode: the device will be registered with your developer team"
		cp -R "$repo/stuff/ios/profile-app" "${tmp:?}/profile-app" 2> /dev/null || die "cannot copy stuff/ios/profile-app"
		prompting "$renew_s" "${tmp:?}/renew.out" xcodebuild -project "${tmp:?}/profile-app/Placeholder.xcodeproj" -scheme Placeholder \
			-destination "id=$device" -derivedDataPath "${tmp:?}/derived" -allowProvisioningUpdates -allowProvisioningDeviceRegistration \
			"PRODUCT_BUNDLE_IDENTIFIER=$IOS_BUNDLE_ID" "DEVELOPMENT_TEAM=$team" build || renew_failed $?
		xcode_profiles || die "xcodebuild ended well, but no profile that fits is there$other_team"
	fi
	echo "ios-device: the profile is valid until $profile_end"
}

# do_build: app becomes the bundle that make says it wrote, relative to the
# repository or absolute: only the Makefile knows where DEBUG, ASAN, UBSAN and
# IOS_ROOT put it. Its rule "ios" names the bundle and makes it anew each time.
do_build()
{
	local built
	if ! bounded "$build_s" "${tmp:?}/build.out" make -C "$repo" -j"$(sysctl -n hw.ncpu)" ios IOS_SDK=iphoneos "IOS_BUNDLE_ID=$IOS_BUNDLE_ID"; then
		failed "${tmp:?}/build.out" "make ios IOS_SDK=iphoneos failed"
	fi
	built=$(sed -n 's/^===> APP //p' "${tmp:?}/build.out" | tail -n 1)
	case $built in
	'') die "make ios IOS_SDK=iphoneos ended well, but did not say which app it wrote: nothing is signed" ;;
	/*) app=$built ;;
	*) app=$repo/$built ;;
	esac
	# the physical path: messages and forward go by its spelling. cd's own error would name it whole.
	app=$(cd -P "$app" 2>/dev/null && pwd -P) || die "the app that the build names is not there: nothing is signed"
	name_app
	echo "ios-device: built $appn"
}

# on_device: "<size> <name>" of each file in the app's Documents/baseq2. The
# layout of devicectl's list is not documented, so every object that has a
# name and, itself or one level down, a size is taken. A list that cannot be
# had or read is empty, and then every pak is copied.
on_device()
{
	bounded 60 "${tmp:?}/files.out" xcrun devicectl device info files --device "$device" --domain-type appDataContainer \
		--domain-identifier "$IOS_BUNDLE_ID" --subdirectory Documents/baseq2 --no-recurse --json-output "${tmp:?}/files.json" || return 0
	perl -MJSON::PP -e 'local $/; my @q = (decode_json(<STDIN>));
		while (@q) {
			my $o = shift @q;
			if (ref $o eq "ARRAY") { push @q, @$o; next; }
			next unless ref $o eq "HASH";
			push @q, values %$o;
			my ($n) = grep { defined && !ref } @$o{qw(relativePath path name)};
			my ($s) = grep { defined && /^\d+$/ } map { @$_{qw(size fileSize)} } $o, grep { ref eq "HASH" } values %$o;
			print "$s $1\n" if defined $n && defined $s && $n =~ m{([^/]+)$};
		}' < "${tmp:?}/files.json" 2>/dev/null
}

do_data()
{
	local f name
	on_device > "${tmp:?}/there" || :
	while IFS= read -r -u 3 name; do
		f=$data/baseq2/$name
		case $name in
		*.pak)
			if grep -F -x -e "$(stat -L -f %z "$f") $name" "${tmp:?}/there" > /dev/null; then
				echo "ios-device: $name is on the device with the same size"
				continue
			fi ;;
		esac
		if ! bounded "$copy_s" "${tmp:?}/copy.out" xcrun devicectl device copy to --device "$device" --domain-type appDataContainer \
			--domain-identifier "$IOS_BUNDLE_ID" --source "$f" --destination "Documents/baseq2/$name" --timeout "$copy_s"; then
			failed "${tmp:?}/copy.out" "$name was not copied (an app that was never started may have no Documents/baseq2: start it once, then run this again with --skip build --skip sign --skip install)"
		fi
		echo "ios-device: copied $name"
	done 3< <(ios_data_list "$data")
}

skipped() { case "$skip " in *" $1 "*) ;; *) return 1 ;; esac; } # <step>
# step <name> <function>: runs it, or says that it is left out
step() { if skipped "$1"; then echo "ios-device: $1 left out"; else "$2"; fi; }

deploy()
{
	case $IOS_BUNDLE_ID in
	''|[!A-Za-z0-9]*|*[!A-Za-z0-9.-]*) die "no bundle identifier of letters, digits, dots and hyphens (--bundle-id, IOS_BUNDLE_ID)" ;;
	esac
	if skipped data; then
		data=
	else
		[ -n "$data" ] || die "no data folder (--data, IOS_DATA, or --skip data)"
		ios_data_has_pak "$data" || die "the data folder has no baseq2/ with a .pak in it (the name in lower case)"
		data_p=$(cd "$data" && pwd -P) || die "the data folder cannot be opened"
		# an absolute path from here: forward replaces it wherever it stands
		case $data in /*) ;; *) data=$data_p ;; esac
	fi
	pick_device
	skipped sign || choose_profile
	step build do_build
	{ skipped sign && skipped install; } || read_app
	step sign do_sign
	step install do_install
	step data do_data
}

case $mode in
sign) do_sign; _ok=1; exit 0 ;;
install) do_install; _ok=1; exit 0 ;;
deploy) deploy; _ok=1; exit 0 ;;
esac

if ! bounded "$launch_s" "${tmp:?}/launch.out" xcrun devicectl device process launch --device "$device" --terminate-existing "$bid" -- ${engine_args[@]+"${engine_args[@]}"}; then
	forward "${tmp:?}/launch.out"
	die "devicectl device process launch failed"
fi
echo "ios-device: launched $bid"
_ok=1
exit 0
