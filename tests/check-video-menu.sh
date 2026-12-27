#!/bin/sh
# Invariant: the video menu's glue (src/client/menu/videomenu.c, qmenu.c and
# the rules of vidrules.c) does what the menu shows. tests/menu/videomenu_test.c
# links the three real files against stubs for the cvar system and the
# drawing, and drives them with key presses and "apply": the MetalFX scale
# item gets its choices back when a scaler is turned on and apply writes only
# a scale the player chose; apply names every cvar under the renderer the menu
# was built for; a greyed item cannot be changed by Left, Right or Enter; the
# scale item's "custom" entry is not a step; on iOS (TASK147, TASK384) the
# mode, fullscreen, vertical sync and "apply" are not there, and
# nothing writes a cvar of theirs; the line with the size
# the view is drawn at says what the Metal renderer's own scaler rules
# (rm_metalfx.c) give, and fits every window (TASK375). No SDL, no engine, no game data.
# tests/menu/menukey_test.c links the real menu.c with qmenu.c and holds what
# a press at a place answers there (TASK175): the delete question is yes only
# on the save it is about, a popup closes, a waiting key binding takes the
# button, and a press with no place is Enter; that an open menu follows a turn
# of the window (FIX207), with the real touch.c's controls over it; where the
# items of each menu with a layout function stand, as numbers, and that a menu
# scale which is no number is the smallest one (FIX458); and what a
# finger's tap does (TASK358), through touch.c too: the item drawn under it, in
# landscape and in portrait with safe-area insets; no key bound, no place kept,
# and nothing from a finger that was down before a frame had shown what it
# would select, the warnings of videomenu.c's two items that end the game
# among it; and the same for a button of the touch pad (FIX505), also where the
# pad is another one than the last frame drew, with no item under the middle of
# the pad, behind a message box that has just ended by its time, or under the
# loading picture. Back alone goes on, and selects nothing in any menu; it and OK
# do what they are named, whatever "joy_confirm" says and with the alternate set of buttons selected (FIX513).
# And that visionOS's pinch, through sdl3.c's IN_MenuPointer, does nothing on a
# page no frame has shown (FIX467).
# tests/menu/menuwalk.h, in menukey_test, opens every page as a Mac, an iPhone,
# an Apple TV and a Vision Pro draw it (TASK384): each item and value is there
# or not as its table says, names, values, help lines and pages are no longer
# than docs/menus/STRUCTURE.md allows, every letter is inside the window, also
# after an item was pressed that asks or warns first, and opening and closing a
# page writes nothing. Only a page that shows the same letters twice is walked
# once. tests/menu/menurows.h and menupads.h use the rows by key, gamepad,
# a pinch and a tap: those with a page behind them, and those of a gamepad, with
# what it lacks greyed (IN_Devices, which tests/unit/test_menu_saved.c tests).
# tests/menu/optsearch_pres_test.c links the settings optimizer's search with
# the Metal renderer's own presentation, scaler, denoiser and weapon's shadow
# rules (FIX449, FIX474, FIX490): no two candidates of a search render the same, and
# what decides that is the renderer's table, whatever its rows are.
#
# Built with ASAN and UBSAN when the compiler has them. Each of the eight
# runs (desktop, iOS, menu.c, the search with five tables) has a wall bound
# of VIDEOMENU_CHECK_SECONDS (default 120); a watchdog kills the test it
# started once the bound has passed and the check fails.
set -eu
cd "$(dirname "$0")/.."

# refuse <text> <pattern> <file>...: fails with the text where a file has the pattern, and where a file cannot be read:
# grep says that with a status above 1, and the search has not seen that file (TASK384)
refuse()
{
	say=$1
	pattern=$2
	shift 2
	found=0
	grep -nE "$pattern" "$@" || found=$?
	case $found in
		0) echo "check-video-menu: $say" ;;
		1) return 0 ;;
		*) echo "check-video-menu: a file to search cannot be read; so nothing is known of it: $say" ;;
	esac
	exit 1
}
if (refuse self-test '^M_Init\(' src/client/menu/menu.c) > /dev/null 2>&1 ||
	(refuse self-test 'x' src/client/menu/no_such_file.c) > /dev/null 2>&1; then
	echo "check-video-menu: a search passes a file that has its pattern, or one that it cannot read"
	exit 1
fi

# FIX389: the optimizer's pass rule is OptSearch_Meets, in optsearch.c alone. A comparison of a measure with the
# target (in->, s->in. or opt_ target_ms) anywhere else in the menu code is a second copy of it. It sees only those
# spellings: a comparison through another name for the target, or a macro, is not caught.
# shellcheck disable=SC2046 # a list of files
refuse "a comparison with target_ms outside optsearch.c; call OptSearch_Meets (FIX389)" \
	'(^|[^-])(<=|<|>=|>)[[:space:]]*(in->|s->in\.|opt_)target_ms|(in->|s->in\.|opt_)target_ms[[:space:]]*(<=|<|>=|>)' \
	$(ls src/client/menu/*.c | grep -v '/optsearch\.c$')

# TASK384: a help line has 40 letters at the most, all that the smallest panel holds. The walk of menukey_test sees the
# lines that a page shows in its two states; this sees each one written in the source in one of these ways: as a rule's
# text, as an item's statusbar and as a page's; and the reasons that the scalers of files give. A line made with a format, or chosen by a "?", is not seen here.
long_help='(statusbar = |SetStatusBar\([^"]*|(Say|Refuse)\(reason, size, |\{ *[01], *)"[^"]{41,}"'
if ! printf '%s\n' 'x.statusbar = "twelve words of a help line that is too long";' 'return (vidrule_t){ 0, "twelve words of a help line that is too long" };' \
	'Menu_SetStatusBar(&menu, "twelve words of a help line that is too long");' | grep -cE "$long_help" | grep -qx 3; then
	echo "check-video-menu: the search for long help lines does not find one"
	exit 1
fi
refuse "a help line of more than 40 letters; the smallest panel cuts it (TASK384)" "$long_help" src/client/menu/*.c \
	src/client/cl_upscale.c src/client/cl_upscale_metalfx.m src/client/cl_upscale_vt.m

# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. tests/lib/sanitize.sh

tmp=$(mktemp -d "${TMPDIR:-/tmp}/video-menu.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

bound=${VIDEOMENU_CHECK_SECONDS:-120}
case $bound in
	'' | *[!0-9]*)
		echo "check-video-menu: VIDEOMENU_CHECK_SECONDS is not a whole number of seconds"
		exit 1
		;;
esac
if [ "$bound" -lt 1 ]; then
	echo "check-video-menu: VIDEOMENU_CHECK_SECONDS is 0"
	exit 1
fi

cc=${CC:-cc}
flags="-std=gnu99 -Wall -Wextra -g -O1 -fno-strict-aliasing -fwrapv"
san="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
inc="-I. -Isrc/client -Isrc/common/header -Isrc/client/header -Isrc/client/menu/header -Isrc/client/vid/header -Isrc/client/refresh/header -Isrc/game/header"
defs="-DYQ2OSTYPE=\"test\" -DYQ2ARCH=\"test\""

printf 'int main(void){return 0;}\n' > "${tmp:?}/probe.c"
sflags=$flags
# shellcheck disable=SC2086 # san is a word list
if $cc $san -o "${tmp:?}/probe" "${tmp:?}/probe.c" >/dev/null 2>&1 && "${tmp:?}/probe" >/dev/null 2>&1; then
	sflags="$flags $san"
else
	echo "check-video-menu: $cc cannot build with ASAN and UBSAN; running without them"
fi

# shellcheck disable=SC2086 # sflags, inc and defs are word lists
if ! $cc $sflags $inc $defs -Wno-unused-parameter -Wno-sign-compare -o "${tmp:?}/videomenu_test" \
	tests/menu/videomenu_test.c src/client/menu/videomenu.c src/client/menu/qmenu.c \
	src/client/menu/vidrules.c src/client/menu/optsearch.c src/client/perfdisplay.c \
	src/client/refresh/metal/rm_metalfx.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-video-menu: the host test does not build"
	exit 1
fi

# TASK147: the same menu built for iOS, where the screen's own items are not there (TASK384)
# shellcheck disable=SC2086 # sflags, inc and defs are word lists
if ! $cc $sflags $inc $defs -DTEST_IOS=1 -Wno-unused-parameter -Wno-sign-compare \
	-o "${tmp:?}/videomenu_test_ios" \
	tests/menu/videomenu_test.c src/client/menu/videomenu.c src/client/menu/qmenu.c \
	src/client/menu/vidrules.c src/client/menu/optsearch.c src/client/perfdisplay.c \
	src/client/refresh/metal/rm_metalfx.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-video-menu: the host test does not build for iOS"
	exit 1
fi

# FIX449: the settings optimizer's search under the presentations against the renderer's own rules (rm_rtgate.c and
# rm_metalfx.c, built for the host as tests/check-ref-metal.sh builds them), once with the shipped overlay table and
# once with each of these other rows for it, which the search follows with no change of its own: the settings of every
# kind (with the spatial scaler, which a device may lack), a scaler that is off in a smaller view, a view kept at full
# size, and (FIX474) Retro without its r_metalfx row beside an Enhanced look that draws at half size
pres_rows='{ "r_rt_direct", 1.0f }, { "r_rt_shadows", 0.0f }, { "r_rt_sun", 0.0f }, { "r_rt_ao", 0.0f }, { "r_rt_water", 1.0f },'
: > "${tmp:?}/shipped.h"
printf '%s\n' '#define TEST_ROWS' '#define TEST_LOOKS 10' "#define RM_PRES_RTPRIMARY_ROWS $pres_rows \\" \
	'	{ "r_rt_water_hits", 0.0f }, { "r_rt_gunshadow", 0.0f }, { "r_hdr", 1.0f }, { "r_metalfx", 1.0f },' \
	'#define RM_PRES_ENHANCED_ROWS { "r_rt_sun", 1.0f }, { "r_rt_ao_rays", 1.0f }, { "r_metalfx", 1.0f }, \' \
	'	{ "r_metalfx_scale", 0.5f },' > "${tmp:?}/many.h"
printf '%s\n' '#define TEST_LOOKS 8' "#define RM_PRES_RTPRIMARY_ROWS $pres_rows { \"r_metalfx\", 0.0f }," > "${tmp:?}/noscaler.h"
printf '%s\n' '#define TEST_LOOKS 8' \
	"#define RM_PRES_RTPRIMARY_ROWS $pres_rows { \"r_metalfx\", 2.0f }, { \"r_metalfx_scale\", 1.0f }," > "${tmp:?}/fullsize.h"
printf '%s\n' '#define TEST_LOOKS 6' '#define RM_PRES_RETRO_ROWS { "r_rt_shadows", 0.0f }, { "r_rt_sun", 0.0f }, { "r_rt_ao", 0.0f }, \' \
	'	{ "r_rt_water", 0.0f }, { "r_rt_gunshadow", 0.0f },' \
	'#define RM_PRES_ENHANCED_ROWS { "r_rt_shadows", 1.0f }, { "r_rt_sun", 1.0f }, { "r_rt_ao", 1.0f }, \' \
	'	{ "r_rt_water", 1.0f }, { "r_metalfx_scale", 0.5f },' > "${tmp:?}/half.h"
tables='shipped many noscaler fullsize half'
for rows in $tables; do
	# shellcheck disable=SC2086 # sflags, inc and defs are word lists
	if ! $cc $sflags $inc $defs -DRM_RTFX_HOST -Itests/metal -include "${tmp:?}/$rows.h" -Wno-unused-parameter \
		-Wno-sign-compare -Wno-missing-field-initializers -o "${tmp:?}/optsearch_pres_test_$rows" \
		tests/menu/optsearch_pres_test.c src/client/menu/optsearch.c src/client/menu/vidrules.c \
		src/client/refresh/metal/rm_rtgate.c src/client/refresh/metal/rm_rtfx.c \
		src/client/refresh/metal/rm_metalfx.c src/client/refresh/metal/rm_rt.c src/client/refresh/metal/rm_pure.c \
		src/client/refresh/metal/common/mtl_matrix.c src/client/refresh/metal/common/mtl_ring.c \
		src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		echo "check-video-menu: the host test of the optimizer's search does not build ($rows)"
		exit 1
	fi
done

# TASK175: menu.c, which the two above do not link; its stubs repeat no type, so they are built without warnings.
# TASK358: with videomenu.c, whose items a tap arms. Two of its names are other ones here, for the test has stubs of
# them that count
# FIX458: the test has a row of places for each layout function that a menu is given, by these names
layouts=$(sed -n 's/.*[.>]layout = \([A-Za-z_0-9]*\);.*/\1/p' src/client/menu/*.c | awk '!seen[$0]++' | tr '\n' ' ')
# FIX458: the menu scale is the engine's own rule, and FIX505: so are the start and the end of the loading picture. The
# rest of cl_screen.c needs the whole client, so its functions are cut out by name
{
	printf '#include "src/client/header/client.h"\nstatic const qboolean scr_initialized = true;\n'
	printf 'extern cvar_t *r_menuscale;\nint scr_draw_loading;\n'
	awk '/^SCR_(ClampScale|GetDefaultScale|CvarScale|GetMenuScale|BeginLoadingPlaque|EndLoadingPlaque)\(/ { print type; on = 1 }
		on { print }
		/^}/ { on = 0 }
		{ type = $0 }' src/client/cl_screen.c
} > "${tmp:?}/menukey_scale.c"
# FIX467: visionOS's way of a pinch into the menus, sdl3.c's IN_MenuPointer, with its platform guard taken for true; and
# FIX513: which of a controller's two buttons is Enter, IN_GamepadConfirm_Changed. The test includes them and stands in
# for what they ask of SDL
awk '/^IN_(MenuPointer|GamepadConfirm_Changed)\(/ { print type; on = 1 }
	on { print }
	/^}/ { on = 0 }
	{ type = $0 }' src/client/input/sdl3.c |
	sed 's/^#if .*TARGET_OS_VISION$/#if 1/' > "${tmp:?}/menukey_pointer.inc"
# FIX513: and what IN_Update does with a quit, the last case of its events
awk '/^\t\t\tcase SDL_EVENT_QUIT :/ { on = 1; next }
	on && /^\t\t}/ { exit }
	on { print }' src/client/input/sdl3.c > "${tmp:?}/menukey_quit.inc"
# FIX513: and what becomes of a button before a menu gets it, where the alternate set of a controller's buttons is selected
awk '/^Key_(Event|MarkAllUp)\(/ { print type; on = 1 }
	on { print }
	/^}/ { on = 0 }
	{ type = $0 }' src/client/cl_keyboard.c > "${tmp:?}/menukey_event.inc"
awk '/^static char \*gamepadbtns\[\] =/, /^};/' src/client/cl_keyboard.c > "${tmp:?}/menukey_names.inc"
# shellcheck disable=SC2086 # sflags, inc and defs are word lists
if ! { $cc $sflags $inc $defs -I"${tmp:?}" -Wno-unused-parameter -Wno-sign-compare -DLAYOUTS="\"${layouts% }\"" -c \
	-o "${tmp:?}/menukey_test.o" tests/menu/menukey_test.c &&
	$cc -w -fno-builtin -c -o "${tmp:?}/menukey_stubs.o" tests/menu/menukey_stubs.c &&
	$cc $sflags $inc $defs -Wno-unused-parameter -Wno-sign-compare -DM_Menu_Video_f=Video_Open \
	-DM_Menu_OptimizeResult_f=Video_Result -c -o "${tmp:?}/menukey_video.o" src/client/menu/videomenu.c &&
	$cc $sflags $inc $defs -Wno-unused-parameter -Wno-sign-compare -o "${tmp:?}/menukey_test" \
	"${tmp:?}/menukey_test.o" "${tmp:?}/menukey_stubs.o" "${tmp:?}/menukey_video.o" "${tmp:?}/menukey_scale.c" \
	src/client/menu/qmenu.c src/client/keybind.c src/client/input/keypreset.c src/client/input/padmap.c \
	src/client/menu/vidrules.c src/client/menu/optsearch.c src/client/perfdisplay.c src/client/input/touch.c -lm; } > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-video-menu: the host test of menu.c does not build"
	exit 1
fi
# TASK390: the walk by the six inputs of a remote is in test builds alone, which nothing else compiles
# shellcheck disable=SC2086 # inc and defs are word lists
if ! $cc -w $inc $defs -DYQ2_INPUT_PROBE -fsyntax-only src/client/menu/menu.c > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-video-menu: menu.c does not build with YQ2_INPUT_PROBE"
	exit 1
fi

# run_bounded <binary>: runs one host test as a simple background command
# (so the pid the watchdog kills is the test's own, never a subshell that
# would leave the test running) under the bound; the status is the test's
run_bounded()
{
	rm -f "${tmp:?}/expired"
	"$1" > "${tmp:?}/run.out" 2>&1 &
	run=$!
	(
		n=0
		while [ "$n" -lt "$bound" ]; do
			sleep 1
			n=$((n + 1))
		done
		if kill -0 "$run" 2>/dev/null; then
			: > "${tmp:?}/expired"
			kill "$run" 2>/dev/null
		fi
	) < /dev/null > /dev/null 2>&1 &
	dog=$!
	status=0
	wait "$run" || status=$?
	kill "$dog" 2>/dev/null || :
	wait "$dog" 2>/dev/null || :

	cat "${tmp:?}/run.out"
	if [ -e "${tmp:?}/expired" ]; then
		echo "check-video-menu: the host test $(basename "$1") outlived its $bound s bound and was killed"
		exit 1
	fi
	if [ "$status" -ne 0 ]; then
		echo "check-video-menu: the host test $(basename "$1") failed"
		exit 1
	fi
}

# Options greys "gamepad..." where no gamepad is. The touch sticks of an iPhone
# and iPad are a gamepad to the engine, and show_gamepad is set for them also
# where the player turned them off: menu.c asks IN_Devices, which tells the
# three apart (TASK384).
refuse "menu.c reads show_gamepad, which is set for the touch sticks too: ask IN_Devices" 'show_gamepad' \
	src/client/menu/menu.c
# and of what a gamepad has, a motor and a gyro, one place says it too, asked at every drawing
refuse "menu.c reads what a gamepad has from sdl3.c's own flags: ask IN_Devices" 'show_(haptic|gyro)' \
	src/client/menu/menu.c

# the desktop build first, then iOS, then menu.c, then the optimizer's search, each under the bound
run_bounded "${tmp:?}/videomenu_test"
run_bounded "${tmp:?}/videomenu_test_ios"
run_bounded "${tmp:?}/menukey_test"
for rows in $tables; do
	run_bounded "${tmp:?}/optsearch_pres_test_$rows"
done

echo "check-video-menu: ok"
_ok=1
