#!/bin/sh
# Invariant (TASK344): the call sites in src/client/input/sdl3.c that apply
# the unit-tested rules of TASK330, TASK278, FIX374, TASK333, FIX376,
# TASK335, FIX399, TASK358, FIX457, FIX443, FIX505 and FIX513 stay in place. The unit suite cannot link sdl3.c (it needs SDL), so the sites
# are held here, as source rules over the real file, in the manner of
# tests/check-keyboard-sites.sh (which holds cl_keyboard.c). Each rule reads
# the comment-stripped, whitespace-collapsed body of the function that holds
# the call, so a reformat or a renamed local passes and a revert fails:
#
#  0. each function a rule reads ($held_fns) starts exactly one column-0
#     "NAME(" line, so a decoy copy above the real one is refused;
#  1. TASK330: IN_TouchEvent, IN_TouchOverlay and IN_TouchSend each call
#     IN_TouchShown() before they use the controls (Touch_Down,
#     Touch_Drawables, Touch_Output); FIX505: IN_TouchEvent right before
#     IN_TouchSync, whose number for the menu's look is also of whether the
#     pad is shown;
#  2. FIX374: IN_TouchAttach sets SDL_HINT_MOUSE_TOUCH_EVENTS to "0";
#  3. FIX374: IN_PointerEvent goes on only for SDL_EVENT_MOUSE_REMOVED and
#     SDL_EVENT_WINDOW_FOCUS_LOST, and then releases every held button
#     (a loop from 0 to K_MOUSE5 - K_MOUSE1 whose GLimp_ButtonChanged(...,
#     <index>, false) is followed by a K_MOUSE1 + <index> release), and
#     IN_Update's event loop calls IN_PointerEvent first, before its switch,
#     with "#if defined(__APPLE__) && TARGET_OS_IOS" the line right before
#     the call and "#endif" right after it;
#  4. TASK278: IN_HardwareKey asks Touch_CommandTap, sends an Esc press and
#     release under "if (<result> == TOUCH_TAP_ESCAPE)", and returns the tap's result against TOUCH_TAP_PASS; IN_Update
#     calls it first in its key case and breaks when it says so, with that
#     same guard the line right before the if and "#endif" right after its
#     block, and no other preprocessor line between the case's brace and
#     the guard;
#  5. TASK333: IN_Controller_Init calls Key_PadAutoBind(!touch_in_use) when
#     a controller is open, and IN_Update calls
#     Key_PadAutoBindPending(controller != NULL, !touch_in_use);
#  6. FIX376: IN_TouchSend passes each of the four stick values through
#     Touch_StickKept(touch_in_use, <axes>[TOUCH_AXIS_...], <the value>)
#     after Touch_Output;
#  7. no body the rules above read holds "if (0)" (any spacing), or a
#     preprocessor conditional ("#if", "#ifdef", "#ifndef", "#elif") other
#     than the guards listed in $guards below, compared after comments are
#     removed and white space collapsed: "#if 0" and "#ifdef NEVER_DEFINED"
#     are refused, and so is a listed guard reworded. It does not catch other
#     dead code: a "return;" or a "goto" before a site, "if (false)",
#     "if (1 == 2)", "while (0)", a listed guard (a "#ifdef YQ2_INPUT_PROBE",
#     say) moved around a site, an "#else" branch of a listed guard, a call
#     made unreachable by a branch, and so on. The guard rules in 3 and 4
#     hold the two iOS sites' "#if" exactly;
#  8. TASK335: IN_TouchShown reads in_touch and gives it to Touch_SetOn and
#     Touch_Shown, and IN_TouchAttach has no "!in_touch->", so a switch
#     needs no restart; the gamepad button case of IN_Update gives the Start
#     button of the touch pad, and of no other controller, to
#     IN_TouchMenuKey (ingate.c, unit-tested) with in_touch, and leaves;
#  9. FIX399: IN_TouchSync takes SDL's safe rectangle, all 0 when there is
#     none, passes it through Touch_SafeRect (touch.c, held by
#     tests/metal/rm_safe_area_parity_test.c) with the density and the size
#     in pixels, and gives the result to Touch_SetLayout, with no statement
#     between, so the window in whole points cannot come back as a fallback;
#     it passes the window's own *w and *h last, in that order, and calls
#     Touch_SetLayout once;
# 10. TASK358: IN_TouchEvent asks IN_TouchTapped for a finger that lifts, never
#     for a cancelled one, lets the finger go and then gives the place to
#     M_Tap; IN_TouchTapped refuses a Pencil and a pin run, brings the shown
#     state and the layout up to date, asks Touch_Tapped, only in a menu, and
#     gives the place through Touch_ToViddef with that layout's safe rectangle
#     (the place, pt.x and pt.y, and the window's pixels, pw and ph, by these
#     names, for either pair the other way round is a wrong place that
#     compiles);
#     IN_TouchSync tells the touch layer the mode and M_PageNumber(), once;
# 11. FIX458, FIX505: IN_TouchState, which tells the menu where it and the
#     touch pad lie, brings the shown state and the layout up to date when
#     asked for them now, and only then (the menu asks again from inside
#     IN_TouchSync), and gives the touch layer's state;
# 12. FIX457: IN_Update writes the four results of the gyro calibration with
#     Cvar_SetValueByPlayer, between Cbuf_BeginKey() and Cbuf_EndKey(): the
#     countdown may end while a server's line runs;
# 13. FIX443, FIX482: IN_WriteJoyPreset gives each of the five speeds the
#     owner of joy_sensitivity (Cvar_SetValueFrom), so a server's number
#     leaves the player's speeds in config.cfg, and takes the sign of
#     joy_pitchspeed from the player's own number (Cvar_PlayersNumber), also
#     where a server's is in force, never from that one,
#     which the menu's "gamepad..." does not show. That item (IN_ApplyJoyPreset)
#     first makes joy_sensitivity the player's where it is a server's, and
#     IN_Update hands a changed one to IN_JoySensitivityChanged, which
#     applies a server's. What they do is held by the unit tests joy_*;
# 14. FIX505: IN_Update leaves a button press of the touch pad, by its joystick's
#     id and of no other controller, in a menu alone, when Touch_PressedOn says
#     that the finger went down on another page than M_PageNumber() gives now:
#     M_UnseenPress gets its key, which lets Back through (FIX513), and the
#     press goes no further; the release goes on. It is asked
#     right after the Start button, for the button of the event (btn, by this
#     name, for another number is a wrong button that compiles), and right
#     before the one call that sends a button on. An axis of the touch pad is
#     at rest in a menu, for it has none there, and every other controller's
#     is as it came, read right before the triggers and never again but for
#     the IMU's own event. A press or a key sent elsewhere in the file is not
#     looked for, nor a macro over one of these names, nor the value of an axis
#     read through another member of the event (event.jaxis.value), nor a value
#     kept from an earlier event;
# 15. FIX513: which of a controller's two buttons is Enter in a menu and which
#     is Esc (japanese_confirm) is written by IN_GamepadConfirm_Changed alone,
#     which asks first that the touch pad is not in use: its two are drawn as
#     "OK" and "Back". IN_Controller_Init calls it once it has set touch_in_use,
#     and opens one controller at a time, so that no other one's button comes
#     while the touch pad is in use. What the two then do in the menus is held by
#     tests/menu/menukey_test.c, which runs that function. A write through a
#     pointer, or in another file, is not looked for.
#
# It then copies the file, reverts each site in the copy, and requires the
# rules to refuse every copy, and requires equivalent forms (a call split
# over lines with a comment, renamed locals) to pass; the number of mutants
# is printed.
#
# Usage: tests/check-input-sites.sh [file]
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

src=${1:-src/client/input/sdl3.c}

if [ ! -f "$src" ]; then
	echo "check-input-sites: $src is missing"
	exit 1
fi

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/insites.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# uncomment FILE: the file with comments removed, line by line
uncomment() {
	awk '
	{
		line = $0
		n = length(line)
		out = ""
		i = 1
		while (i <= n) {
			c = substr(line, i, 1)
			if (incom) {
				if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
			} else if (c == "\"" || c == "\047") {
				# a string or character literal: kept, and no comment opens in it
				q = c; out = out c; i++
				while (i <= n) {
					d = substr(line, i, 1)
					out = out d
					if (d == "\\") { out = out substr(line, i + 1, 1); i += 2; continue }
					i++
					if (d == q) break
				}
			} else if (substr(line, i, 2) == "//") {
				# a line comment: the rest of the line goes, before any /* in it
				i = n + 1
			} else if (substr(line, i, 2) == "/*") {
				out = out " "; incom = 1; i += 2
			} else {
				out = out c; i++
			}
		}
		print out
	}' "$1"
}

# flat FILE: the file with comments removed and every run of white space a
# single space, as one line (as in tests/check-keyboard-sites.sh)
flat() {
	uncomment "$1" | tr '\n\t' '  ' | sed 's/  */ /g'
}

# body FILE NAME: the flattened body of the function NAME, which starts at a
# line "NAME(" in column 0 and ends at the next line "}" in column 0
body() {
	awk -v n="$2" '
	index($0, n "(") == 1 { on = 1 }
	on { print }
	on && /^}/ { exit }' "$1" > "${tmpd:?}/body"
	flat "${tmpd:?}/body"
}

# grepto OUT ARGS...: grep ARGS into OUT; no match is fine, an error (exit
# 2 or more) is reported and sets bad
grepto() {
	o=$1
	shift
	rc=0
	grep "$@" > "$o" || rc=$?
	if [ "$rc" -gt 1 ]; then
		echo "check-input-sites: grep failed ($rc) reading the held bodies"
		bad=1
	fi
}

# has BODY ERE: the body matches
has() {
	printf '%s' "$1" | grep -qE "$2"
}

id='[A-Za-z_][A-Za-z0-9_]*'
# the functions whose bodies the rules read (rule 0)
held_fns='IN_TouchShown IN_TouchEvent IN_TouchOverlay IN_TouchSend IN_TouchAttach IN_PointerEvent IN_Update IN_HardwareKey IN_Controller_Init IN_TouchSync IN_TouchTapped IN_TouchState IN_WriteJoyPreset IN_JoySensitivityChanged IN_ApplyJoyPreset IN_GamepadConfirm_Changed'
# the guard that compiles the iOS sites in: a different condition (#if 0,
# #ifdef NEVER_DEFINED) compiles them out
ios='# ?if defined ?\( ?__APPLE__ ?\) ?&& ?TARGET_OS_IOS'
# every preprocessor conditional the held bodies may hold, as it reads with
# comments removed and white space collapsed (rule 7): another one, or one of
# these reworded, is refused
guards='#if defined(__APPLE__) && TARGET_OS_IOS
#if defined(__APPLE__) && TARGET_OS_IPHONE
#if defined(__APPLE__) && (TARGET_OS_IOS || (defined(TARGET_OS_VISION) && TARGET_OS_VISION))
#if defined(__APPLE__) && (TARGET_OS_TV || (defined(TARGET_OS_VISION) && TARGET_OS_VISION && TARGET_OS_SIMULATOR))
#ifndef NO_SDL_GYRO
#ifdef YQ2_INPUT_PROBE'

check() { # file: prints a line per broken rule, returns 1 if any
	f=$1
	bad=0

	# 0. each held function is defined once: a second column-0 "NAME(" line
	# (a decoy under "#ifdef NEVER_DEFINED" above the real one, say) would
	# be the body the rules read
	for fn in $held_fns; do
		n=$(grep -c "^$fn(" "$f") || true
		if [ "$n" != 1 ]; then
			echo "check-input-sites: $fn( starts $n lines in column 0, not exactly one"
			bad=1
		fi
	done

	# 1. the shown state is updated before the controls are used
	for site in IN_TouchEvent:Touch_Down IN_TouchOverlay:Touch_Drawables IN_TouchSend:Touch_Output; do
		fn=${site%%:*}
		use=${site#*:}
		b=$(body "$f" "$fn")
		if ! has "$b" "IN_TouchShown ?\( ?\) ?;.*$use ?\("; then
			echo "check-input-sites: $fn does not call IN_TouchShown() before $use"
			bad=1
		fi
	done

	if ! has "$(body "$f" IN_TouchEvent)" "IN_TouchShown ?\( ?\) ?; ?if ?\( ?! ?IN_TouchSync ?\("; then
		echo "check-input-sites: IN_TouchEvent does not call IN_TouchShown() right before IN_TouchSync"
		bad=1
	fi

	# 2. a click is not a touch as well
	b=$(body "$f" IN_TouchAttach)
	if ! has "$b" 'SDL_SetHint ?\( ?SDL_HINT_MOUSE_TOUCH_EVENTS ?, ?"0" ?\) ?;'; then
		echo "check-input-sites: IN_TouchAttach does not set SDL_HINT_MOUSE_TOUCH_EVENTS to \"0\""
		bad=1
	fi

	# 3. held buttons are let go on a removed mouse and a lost focus
	b=$(body "$f" IN_PointerEvent)
	if ! has "$b" "if ?\( ?$id ?-> ?type ?!= ?SDL_EVENT_MOUSE_REMOVED ?&& ?$id ?-> ?type ?!= ?SDL_EVENT_WINDOW_FOCUS_LOST ?\) ?\{ ?return ?; ?\}"; then
		echo "check-input-sites: IN_PointerEvent does not go on for exactly a removed mouse and a lost focus"
		bad=1
	fi
	if ! has "$b" "for ?\( ?$id ?= ?0 ?; ?$id ?<= ?K_MOUSE5 ?- ?K_MOUSE1 ?;[^{]*\{ ?if ?\( ?GLimp_ButtonChanged ?\([^;{},]*, ?$id ?, ?false ?\) ?\) ?\{ ?IN_KeyEvent ?\( ?K_MOUSE1 ?\+ ?$id ?, ?false ?, ?true ?\) ?; ?\}"; then
		echo "check-input-sites: IN_PointerEvent does not release every held mouse button"
		bad=1
	fi

	b=$(body "$f" IN_Update)
	if ! has "$b" "while ?\( ?SDL_PollEvent ?\( ?&$id ?\) ?\) ?\{ ?$ios ?IN_PointerEvent ?\( ?&$id ?\) ?; ?# ?endif ?switch"; then
		echo "check-input-sites: IN_Update's event loop does not call IN_PointerEvent, under the iOS guard alone, before its switch"
		bad=1
	fi

	# 4. a hardware Command tap is Esc
	if ! has "$b" "case SDL_EVENT_KEY_UP ?: ?\{[^{}#]*$ios ?if ?\( ?IN_HardwareKey ?\( ?&$id ?\. ?key ?\) ?\) ?\{ ?break ?; ?\} ?# ?endif"; then
		echo "check-input-sites: IN_Update's key case does not first ask IN_HardwareKey, under the iOS guard alone, and break"
		bad=1
	fi

	# 5. the controller autobind, at once or when server text has ended
	if ! has "$b" 'Key_PadAutoBindPending ?\( ?controller ?!= ?NULL ?, ?! ?touch_in_use ?\) ?;'; then
		echo "check-input-sites: IN_Update does not call Key_PadAutoBindPending(controller != NULL, !touch_in_use)"
		bad=1
	fi

	b=$(body "$f" IN_HardwareKey)
	if ! has "$b" 'Touch_CommandTap ?\('; then
		echo "check-input-sites: IN_HardwareKey does not ask Touch_CommandTap"
		bad=1
	fi
	if ! has "$b" "if ?\( ?$id ?== ?TOUCH_TAP_ESCAPE ?\) ?\{ ?IN_KeyEvent ?\( ?K_ESCAPE ?, ?true ?, ?true ?\) ?; ?IN_KeyEvent ?\( ?K_ESCAPE ?, ?false ?, ?true ?\) ?; ?\}"; then
		echo "check-input-sites: IN_HardwareKey does not send an Esc press and release on TOUCH_TAP_ESCAPE"
		bad=1
	fi
	if ! has "$b" "return ?$id ?!= ?TOUCH_TAP_PASS ?;"; then
		echo "check-input-sites: IN_HardwareKey does not return the tap's result against TOUCH_TAP_PASS"
		bad=1
	fi

	b=$(body "$f" IN_Controller_Init)
	if ! has "$b" 'if ?\( ?controller ?\) ?\{ ?Key_PadAutoBind ?\( ?! ?touch_in_use ?\) ?; ?\}'; then
		echo "check-input-sites: IN_Controller_Init does not call Key_PadAutoBind(!touch_in_use) for an open controller"
		bad=1
	fi

	# 6. a stick with no finger on it rests
	b=$(body "$f" IN_TouchSend)
	for v in left_x:LEFTX left_y:LEFTY right_x:RIGHTX right_y:RIGHTY; do
		var=joystick_${v%%:*}
		axis=TOUCH_AXIS_${v#*:}
		if ! has "$b" "Touch_Output ?\(.*$var ?= ?Touch_StickKept ?\( ?touch_in_use ?, ?$id ?\[ ?$axis ?\] ?, ?$var ?\) ?;"; then
			echo "check-input-sites: IN_TouchSend does not pass $var through Touch_StickKept after Touch_Output"
			bad=1
		fi
	done

	# 7. no plain dead-code form in a body the rules read
	# (the bodies are read in one pass, each flattened to a line of its own)
	if ! awk -v re="^($(printf '%s' "$held_fns" | tr ' ' '|'))[(]" '
	$0 ~ re { on = 1 }
	on { print }
	on && /^}/ { on = 0; print "\001" }' "$f" > "${tmpd:?}/held"; then
		echo "check-input-sites: awk failed reading the held bodies"
		bad=1
	fi
	flat "${tmpd:?}/held" | tr '\001' '\n' > "${tmpd:?}/heldflat"
	grepto "${tmpd:?}/if0" -E '(^|[^A-Za-z0-9_])if ?\( ?0 ?\)' "${tmpd:?}/heldflat"
	held=$(sed -n 's/^ \{0,1\}\([A-Za-z0-9_][A-Za-z0-9_]*\).*/\1/p' "${tmpd:?}/if0" | tr '\n' ' ' | sed 's/ $//')
	if [ -n "$held" ]; then
		echo "check-input-sites: if (0) in $held"
		bad=1
	fi
	# and no preprocessor conditional but the listed guards
	printf '%s\n' "$guards" > "${tmpd:?}/guards"
	uncomment "${tmpd:?}/held" | tr '\t' ' ' | sed -e 's/  */ /g' -e 's/^ //' -e 's/ $//' -e 's/^# /#/' > "${tmpd:?}/heldlines"
	grepto "${tmpd:?}/conds" -E '^#(if|ifdef|ifndef|elif)([^A-Za-z0-9_]|$)' "${tmpd:?}/heldlines"
	grepto "${tmpd:?}/unlisted" -Fxv -f "${tmpd:?}/guards" "${tmpd:?}/conds"
	while IFS= read -r line; do
		echo "check-input-sites: a preprocessor conditional that is not a listed guard: $line"
		bad=1
	done < "${tmpd:?}/unlisted"

	# 8. TASK335: in_touch is read there on every use, and nothing at the start depends on it
	b=$(body "$f" IN_TouchShown)
	if ! has "$b" "const int on ?= ?in_touch ?-> ?value ?!= ?0 ?;.*Touch_SetOn ?\( ?&touch ?, ?on ?\) ?;.*Touch_Shown ?\( ?on ?,"; then
		echo "check-input-sites: IN_TouchShown does not read in_touch and give it to Touch_SetOn and Touch_Shown"
		bad=1
	fi
	b=$(body "$f" IN_TouchAttach)
	if has "$b" '! ?in_touch ?->'; then
		echo "check-input-sites: IN_TouchAttach depends on in_touch being on: a switch would need a restart"
		bad=1
	fi
	b=$(body "$f" IN_Update)
	if ! has "$b" "case SDL_EVENT_GAMEPAD_BUTTON_DOWN ?: ?\{ ?unsigned char $id ?= ?$id ?\. ?gbutton ?\. ?button ?; ?if ?\( ?$id ?== ?SDL_GAMEPAD_BUTTON_START ?&& ?touch_in_use ?\) ?\{ ?IN_TouchMenuKey ?\( ?in_touch ?-> ?value ?!= ?0 ?, ?$id ?\. ?type ?== ?SDL_EVENT_GAMEPAD_BUTTON_DOWN ?\) ?; ?break ?; ?\}"; then
		echo "check-input-sites: IN_Update does not first give the touch pad's Start button to IN_TouchMenuKey with in_touch, and break"
		bad=1
	fi

	# 9. FIX399: no safe rectangle is the window in pixels (read without white space; a BRE, for the back references)
	v="\\($id\\)"
	if ! body "$f" IN_TouchSync | tr -d ' ' | grep -q "SDL_GetWindowSize($id,$v,$v)||.*if(!rm_safe_window($id,&$v)){SDL_zero(\\3);}$v\\.x=\\3\\.x;\\4\\.y=\\3\\.y;\\4\\.w=\\3\\.w;\\4\\.h=\\3\\.h;SDL_GetWindowSizeInPixels($id,&$v,&$v);\\4=Touch_SafeRect(\\4,SDL_GetWindowPixelDensity($id),\\5,\\6,[*]\\1,[*]\\2);Touch_SetLayout(&touch,\\4,"; then
		echo "check-input-sites: IN_TouchSync does not give Touch_SetLayout SDL's safe rectangle, or 0, through Touch_SafeRect"
		bad=1
	fi
	for fn in Touch_SetLayout Touch_SetPage; do
		n=$(body "$f" IN_TouchSync | grep -o "$fn *(" | grep -c .) || true
		if [ "$n" != 1 ]; then
			echo "check-input-sites: IN_TouchSync calls $fn $n times, not once"
			bad=1
		fi
	done

	# 10. TASK358: a finger's tap in a menu
	b=$(body "$f" IN_TouchEvent)
	if ! has "$b" "if ?\( ?type ?== ?SDL_EVENT_FINGER_UP ?\|\| ?type ?== ?SDL_EVENT_FINGER_CANCELED ?\) ?\{ ?touch_rect_t $id ?; ?const qboolean $id ?= ?\( ?type ?== ?SDL_EVENT_FINGER_UP ?\) ?&& ?IN_TouchTapped ?\( ?$id ?, ?&$id ?\) ?; ?Touch_Up ?\( ?&touch ?, ?$id ?-> ?fingerID ?\) ?; ?if ?\( ?$id ?\) ?\{ ?M_Tap ?\( ?$id ?\. ?x ?, ?$id ?\. ?y ?\) ?; ?\} ?return ?; ?\}"; then
		echo "check-input-sites: IN_TouchEvent does not ask IN_TouchTapped for a lifted finger alone, let it go and then call M_Tap"
		bad=1
	fi
	b=$(body "$f" IN_TouchTapped)
	if ! has "$b" "if ?\( ?! ?touch_joy ?\|\| ?$id ?-> ?touchID ?== ?SDL_PEN_TOUCHID ?\|\| ?! ?IN_InputOpen ?\( ?\) ?\) ?\{ ?return false ?; ?\} ?IN_TouchShown ?\( ?\) ?; ?if ?\( ?! ?IN_TouchSync ?\([^;{}]*\) ?\|\| ?! ?Touch_Tapped ?\( ?&touch ?, ?$id ?-> ?fingerID ?, ?&pt ?\. ?x ?, ?&pt ?\. ?y ?\) ?\|\| ?cls ?\. ?key_dest ?!= ?key_menu ?\|\| ?! ?SDL_GetWindowSizeInPixels ?\( ?$id ?, ?&pw ?, ?&ph ?\) ?\) ?\{ ?return false ?; ?\}"; then
		echo "check-input-sites: IN_TouchTapped does not leave for a Pencil or a pin run, update the state and ask Touch_Tapped, in a menu alone"
		bad=1
	fi
	if ! has "$b" "\* ?$id ?= ?Touch_ToViddef ?\( ?pt ?, ?touch ?\. ?layout ?\. ?safe ?, ?SDL_GetWindowPixelDensity ?\( ?$id ?\) ?, ?pw ?, ?ph ?, ?viddef ?\. ?width ?, ?viddef ?\. ?height ?\) ?;.*return $id ?-> ?w ?> ?0 ?;"; then
		echo "check-input-sites: IN_TouchTapped does not give the place through Touch_ToViddef"
		bad=1
	fi
	b=$(body "$f" IN_TouchSync)
	if ! has "$b" "Touch_SetLayout ?\( ?&touch ?,.*Touch_SetMode ?\( ?&touch ?, ?cls ?\. ?key_dest ?!= ?key_game ?\) ?; ?Touch_SetPage ?\( ?&touch ?, ?M_PageNumber ?\( ?\) ?\) ?;"; then
		echo "check-input-sites: IN_TouchSync does not tell the touch layer the mode and the menu's page"
		bad=1
	fi

	# 11. FIX458, FIX505: where the menu and the touch pad lie
	b=$(body "$f" IN_TouchState)
	if ! has "$b" "\{ ?int $id ?, ?$id ?; ?if ?\( ?now ?&& ?touch_joy ?\) ?\{ ?IN_TouchShown ?\( ?\) ?; ?IN_TouchSync ?\( ?IN_TouchWindow ?\( ?\) ?, ?&$id ?, ?&$id ?\) ?; ?\} ?return ?&touch ?;"; then
		echo "check-input-sites: IN_TouchState does not read the shown state and the layout again when asked to, and then alone, and give the touch layer's state"
		bad=1
	fi

	# 12. FIX457: the calibration's results are the player's in any line
	if ! has "$(body "$f" IN_Update)" "$id ?= ?Cbuf_BeginKey ?\( ?\) ?;( ?Cvar_SetValueByPlayer ?\( ?\"gyro_calibration_[axyz]\" ?,[^;]*;){4} ?Cbuf_EndKey ?\( ?$id ?\) ?;"; then
		echo "check-input-sites: IN_Update does not write the four results of the gyro calibration as the player's, between Cbuf_BeginKey and Cbuf_EndKey"
		bad=1
	fi

	# 13. FIX443, FIX482: the speeds are whose joy_sensitivity is, with no sign of a server's
	b=$(body "$f" IN_WriteJoyPreset)
	if ! has "$b" "[^A-Za-z0-9_]sign ?= ?Q_signf ?\( ?Cvar_PlayersNumber ?\( ?\"joy_pitchspeed\" ?\) ?\) ?;" ||
		! has "$b" "\"joy_pitchspeed\" ?, ?joy_presets ?\[ ?$id ?\] ?\. ?pitchspeed ?\* ?sign ?,"; then
		echo "check-input-sites: IN_WriteJoyPreset does not give joy_pitchspeed the sign of the player's own number"
		bad=1
	fi
	for speed in yawspeed pitchspeed extra_yawspeed extra_pitchspeed ramp_time; do
		if ! has "$b" "[;}] ?Cvar_SetValueFrom ?\( ?\"joy_$speed\" ?, ?joy_presets ?\[ ?$id ?\] ?\. ?$speed( ?\* ?sign)? ?, ?\"joy_sensitivity\" ?\) ?;"; then
			echo "check-input-sites: IN_WriteJoyPreset does not give joy_$speed the owner of joy_sensitivity"
			bad=1
		fi
	done
	if ! has "$(body "$f" IN_ApplyJoyPreset)" "\{ ?if ?\( ?Cvar_ServerWrote ?\( ?\"joy_sensitivity\" ?\) ?\) ?\{ ?Cvar_SetValueByPlayer ?\( ?\"joy_sensitivity\" ?, ?joy_own_sensitivity ?\) ?; ?\} ?IN_WriteJoyPreset ?\( ?\) ?;"; then
		echo "check-input-sites: IN_ApplyJoyPreset does not make joy_sensitivity the player's before it applies it"
		bad=1
	fi
	if ! has "$(body "$f" IN_Update)" "if ?\( ?joy_sensitivity ?-> ?modified ?\) ?\{ ?IN_JoySensitivityChanged ?\( ?\) ?; ?\}" ||
		! has "$(body "$f" IN_JoySensitivityChanged)" "\{ ?if ?\( ?Cvar_ServerWrote ?\( ?\"joy_sensitivity\" ?\) ?\|\| ?joy_sensitivity ?-> ?value ?!= ?joy_own_sensitivity ?\) ?\{ ?IN_WriteJoyPreset ?\( ?\) ?; ?return ?; ?\}"; then
		echo "check-input-sites: a changed joy_sensitivity is not applied (IN_Update, IN_JoySensitivityChanged)"
		bad=1
	fi

	# 14. FIX505: the touch pad's press is for what the menu showed when the finger went down
	b=$(body "$f" IN_Update)
	if ! has "$b" "BUTTON_DOWN ?\) ?; ?break ?; ?\} ?if ?\( ?$id ?\. ?type ?== ?SDL_EVENT_GAMEPAD_BUTTON_DOWN ?&& ?$id ?\. ?gbutton ?\. ?which ?== ?touch_joy_id ?&& ?cls ?\. ?key_dest ?== ?key_menu ?&& ?! ?Touch_PressedOn ?\( ?&touch ?, ?btn ?, ?M_PageNumber ?\( ?\) ?\) ?\) ?\{ ?M_UnseenPress ?\( ?K_JOY_FIRST_BTN ?\+ ?btn ?\) ?; ?break ?; ?\} ?IN_KeyEvent ?\( ?\( ?btn ?=="; then
		echo "check-input-sites: IN_Update does not leave a press of the touch pad that began on another page of the menu, and that alone, right between the Start button and the call that sends a button on, and to M_UnseenPress"
		bad=1
	fi
	if ! has "$b" "const qboolean gone ?= ?$id ?\. ?gaxis ?\. ?which ?== ?touch_joy_id ?&& ?cls ?\. ?key_dest ?== ?key_menu ?; ?int axis_value ?= ?gone ?\? ?0 ?: ?$id ?\. ?gaxis ?\. ?value ?; ?switch ?\("; then
		echo "check-input-sites: IN_Update does not take an axis of the touch pad, and of it alone, as at rest in a menu"
		bad=1
	fi
	n=$(printf '%s' "$b" | grep -oE "gaxis ?\. ?value" | grep -c .) || true
	if [ "$n" != 2 ]; then
		echo "check-input-sites: IN_Update reads the raw value of an axis $n times, not once for a controller and once for the IMU"
		bad=1
	fi

	# 15. FIX513: the touch pad's "OK" and "Back" are that whatever joy_confirm says
	b=$(body "$f" IN_GamepadConfirm_Changed)
	n=$(flat "$f" | grep -oE "[^A-Za-z0-9_]japanese_confirm ?=[^=]" | grep -c .) || true
	if [ "$n" != 3 ] || ! has "$b" "japanese_confirm ?= ?false ?; ?if ?\( ?! ?touch_in_use ?&& ?\(.*\) ?\) ?\{ ?japanese_confirm ?= ?true ?; ?\} ?\}"; then
		echo "check-input-sites: IN_GamepadConfirm_Changed alone does not write japanese_confirm, or not for a controller alone, never for the touch pad"
		bad=1
	fi
	if ! has "$(body "$f" IN_Controller_Init)" "touch_in_use ?= ?\( ?touch_joy_id ?&& ?joysticks ?\[ ?i ?\] ?== ?touch_joy_id ?\) ?;.*while ?\( ?i ?!= ?joy_num ?\) ?;.*[^A-Za-z0-9_]IN_GamepadConfirm_Changed ?\( ?\) ?;"; then
		echo "check-input-sites: IN_Controller_Init does not call IN_GamepadConfirm_Changed once it has found the controller in use"
		bad=1
	fi
	n=$(flat "$f" | grep -oE "SDL_OpenGamepad ?\(" | grep -c .) || true
	if [ "$n" != 1 ] || ! has "$(body "$f" IN_Controller_Init)" "if ?\( ?is_controller ?&& ?! ?controller ?\) ?\{ ?controller ?= ?SDL_OpenGamepad ?\("; then
		echo "check-input-sites: a second controller is opened beside the one in use"
		bad=1
	fi

	return $bad
}

fail=0
check "$src" || fail=1

m=0
mutant() { # name, sed script: the copy must be refused
	m=$((m + 1))
	cp "$src" "${tmpd:?}/mut.c"
	sed -i.bak -e "$2" "${tmpd:?}/mut.c"
	if cmp -s "$src" "${tmpd:?}/mut.c"; then
		echo "check-input-sites: mutant $1 did not change the file"
		fail=1
	elif check "${tmpd:?}/mut.c" >/dev/null; then
		echo "check-input-sites: mutant $1 was NOT refused"
		fail=1
	fi
}

accept() { # name, sed script: an equivalent form, the copy must pass
	cp "$src" "${tmpd:?}/acc.c"
	sed -i.bak -e "$2" "${tmpd:?}/acc.c"
	if cmp -s "$src" "${tmpd:?}/acc.c"; then
		echo "check-input-sites: form $1 did not change the file"
		fail=1
	elif ! check "${tmpd:?}/acc.c" >/dev/null; then
		echo "check-input-sites: equivalent form $1 was refused"
		fail=1
	fi
}

# The self-check mutates the real file only: a file argument (a reflowed
# input, say) is checked against the rules alone.
if [ -z "${1:-}" ]; then
mutant shown-event-gone '/^IN_TouchEvent(/,/^}/s/IN_TouchShown();//'
mutant shown-event-late '/^IN_TouchEvent(/,/^}/{s/^\tIN_TouchShown();$/\t;/;s/^\tif (type == SDL_EVENT_FINGER_DOWN)$/\tIN_TouchShown();\
&/;}'
mutant shown-overlay-gone '/^IN_TouchOverlay(/,/^}/s/IN_TouchShown();//'
mutant shown-send-gone '/^IN_TouchSend(/,/^}/s/IN_TouchShown();//'
mutant shown-overlay-late '/^IN_TouchOverlay(/,/^}/{s/^\tIN_TouchShown();$/\t;/;s/^\(\t.*Touch_Drawables(.*\)$/\1 IN_TouchShown();/;}'
mutant switch-not-read '/^IN_TouchShown(/,/^}/s/in_touch->value != 0/1/'
mutant switch-not-applied '/^IN_TouchShown(/,/^}/s/Touch_SetOn(&touch, on);/;/'
mutant switch-not-shown '/^IN_TouchShown(/,/^}/s/Touch_Shown(on,/Touch_Shown(1,/'
mutant switch-at-start '/^IN_TouchAttach(/,/^}/s/^\t\(SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");\)$/\tif (!in_touch->value) return; \1/'
mutant menu-button-plain '/^IN_Update(/,/^}/s/IN_TouchMenuKey(in_touch->value != 0, /IN_KeyEvent(K_ESCAPE, /'
mutant menu-button-switch-not-read '/^IN_Update(/,/^}/s/IN_TouchMenuKey(in_touch->value != 0, /IN_TouchMenuKey(1, /'
mutant menu-button-any-pad '/^IN_Update(/,/^}/s/if (btn == SDL_GAMEPAD_BUTTON_START && touch_in_use)/if (btn == SDL_GAMEPAD_BUTTON_START)/'
mutant menu-button-falls-through '/^IN_Update(/,/^}/{/IN_TouchMenuKey(/{n;s/break;/;/;};}'
mutant tap-of-a-cancelled-finger '/^IN_TouchEvent(/,/^}/s/(type == SDL_EVENT_FINGER_UP) && IN_TouchTapped/IN_TouchTapped/'
mutant tap-not-delivered '/^IN_TouchEvent(/,/^}/s/M_Tap(at.x, at.y);/;/'
mutant tap-as-a-mouse-button '/^IN_TouchEvent(/,/^}/s/M_Tap(at.x, at.y);/M_PointerPos(true, at.x, at.y); IN_KeyEvent(K_MOUSE1, true, true);/'
mutant tap-before-the-finger-goes '/^IN_TouchEvent(/,/^}/{s/^\t\tTouch_Up(&touch, f->fingerID);$/\t\t;/;s/M_Tap(at.x, at.y);/M_Tap(at.x, at.y); Touch_Up(\&touch, f->fingerID);/;}'
mutant tap-of-a-pencil '/^IN_TouchTapped(/,/^}/s/ || f->touchID == SDL_PEN_TOUCHID//'
mutant tap-in-a-pin-run '/^IN_TouchTapped(/,/^}/s/ || !IN_InputOpen()//'
mutant tap-shown-not-asked '/^IN_TouchTapped(/,/^}/s/IN_TouchShown();/;/'
mutant tap-not-synced '/^IN_TouchTapped(/,/^}/s/!IN_TouchSync(win, &w, &h) || //'
mutant tap-always '/^IN_TouchTapped(/,/^}/s/!Touch_Tapped(&touch, f->fingerID, &pt.x, &pt.y) ||//'
mutant tap-outside-a-menu '/^IN_TouchTapped(/,/^}/s/cls.key_dest != key_menu || //'
mutant tap-in-points '/^IN_TouchTapped(/,/^}/s/Touch_ToViddef(pt, touch.layout.safe,/Touch_Identity(pt, touch.layout.safe,/'
mutant tap-sizes-swapped '/^IN_TouchTapped(/,/^}/s/SDL_GetWindowPixelDensity(win), pw, ph,/SDL_GetWindowPixelDensity(win), ph, pw,/'
mutant tap-sizes-read-swapped '/^IN_TouchTapped(/,/^}/s/SDL_GetWindowSizeInPixels(win, &pw, &ph)/SDL_GetWindowSizeInPixels(win, \&ph, \&pw)/'
mutant tap-place-swapped '/^IN_TouchTapped(/,/^}/s/Touch_Tapped(&touch, f->fingerID, &pt.x, &pt.y)/Touch_Tapped(\&touch, f->fingerID, \&pt.y, \&pt.x)/'
mutant tap-with-no-picture '/^IN_TouchTapped(/,/^}/s/return at->w > 0;/return true;/'
mutant page-not-told '/^IN_TouchSync(/,/^}/s/Touch_SetPage(&touch, M_PageNumber());/;/'
mutant page-told-twice '/^IN_TouchSync(/,/^}/s/Touch_SetPage(&touch, M_PageNumber());/& Touch_SetPage(\&touch, 0);/'
mutant state-not-read-again '/^IN_TouchState(/,/^}/s/IN_TouchSync(IN_TouchWindow(), &w, &h);/;/'
mutant state-shown-not-asked '/^IN_TouchState(/,/^}/s/IN_TouchShown();/;/'
mutant state-read-for-ever '/^IN_TouchState(/,/^}/s/now && touch_joy/touch_joy/'
mutant state-without-controls '/^IN_TouchState(/,/^}/s/now && touch_joy/now/'
mutant state-of-nothing '/^IN_TouchState(/,/^}/s/return &touch;/static const touch_t none; return \&none;/'
mutant mouse-touch-hint-gone '/^IN_TouchAttach(/,/^}/s/SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");/;/'
mutant mouse-touch-hint-on '/^IN_TouchAttach(/,/^}/s/SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");/SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");/'
mutant pointer-no-release '/^IN_PointerEvent(/,/^}/s/IN_KeyEvent(K_MOUSE1 + i, false, true);/;/'
mutant pointer-no-focus-lost '/^IN_PointerEvent(/,/^}/s/ && event->type != SDL_EVENT_WINDOW_FOCUS_LOST//'
mutant pointer-first-button-only '/^IN_PointerEvent(/,/^}/s/i <= K_MOUSE5 - K_MOUSE1/i < 1/'
mutant pointer-from-second-button '/^IN_PointerEvent(/,/^}/s/for (i = 0;/for (i = 1;/'
mutant pointer-releases-button-zero '/^IN_PointerEvent(/,/^}/s/GLimp_ButtonChanged(\(.*\), i, false)/GLimp_ButtonChanged(\1, 0, false)/'
mutant pointer-not-called '/^IN_Update(/,/^}/s/IN_PointerEvent(&event);//'
mutant pointer-compiled-out '/^IN_Update(/,/^}/{/^#if defined(__APPLE__) && TARGET_OS_IOS$/{N;/IN_PointerEvent(/s/^#if defined(__APPLE__) && TARGET_OS_IOS/#ifdef NEVER_DEFINED/;};}'
mutant hardware-key-compiled-out '/^IN_Update(/,/^}/{/^#if defined(__APPLE__) && TARGET_OS_IOS$/{N;/IN_HardwareKey(/s/^#if defined(__APPLE__) && TARGET_OS_IOS/#ifdef NEVER_DEFINED/;};}'
mutant hardware-key-not-asked '/^IN_Update(/,/^}/s/if (IN_HardwareKey(&event.key))/if (0)/'
mutant hardware-key-no-break '/^IN_Update(/,/^}/{/if (IN_HardwareKey(&event.key))/{n;n;s/break;/;/;};}'
mutant hardware-key-no-tap '/^IN_HardwareKey(/,/^}/s/r = Touch_CommandTap(/r = TOUCH_TAP_PASS; (void)(/'
mutant hardware-key-no-escape '/^IN_HardwareKey(/,/^}/s/IN_KeyEvent(K_ESCAPE, true, true);/;/'
mutant hardware-key-escape-unconditional '/^IN_HardwareKey(/,/^}/s/if (r == TOUCH_TAP_ESCAPE)//'
mutant hardware-key-passes '/^IN_HardwareKey(/,/^}/s/return r != TOUCH_TAP_PASS;/return false;/'
mutant autobind-not-called '/^IN_Controller_Init(/,/^}/s/Key_PadAutoBind(!touch_in_use);/;/'
mutant autobind-always-physical '/^IN_Controller_Init(/,/^}/s/Key_PadAutoBind(!touch_in_use);/Key_PadAutoBind(true);/'
mutant autobind-pending-not-called '/^IN_Update(/,/^}/s/Key_PadAutoBindPending(controller != NULL, !touch_in_use);/;/'
mutant stick-kept-left-x-gone '/^IN_TouchSend(/,/^}/{/joystick_left_x = Touch_StickKept/d;}'
mutant stick-kept-left-y-gone '/^IN_TouchSend(/,/^}/{/joystick_left_y = Touch_StickKept/d;}'
mutant stick-kept-right-x-gone '/^IN_TouchSend(/,/^}/{/joystick_right_x = Touch_StickKept/d;}'
mutant stick-kept-right-y-gone '/^IN_TouchSend(/,/^}/{/joystick_right_y = Touch_StickKept/d;}'
mutant stick-kept-wrong-axis '/^IN_TouchSend(/,/^}/s/axes\[TOUCH_AXIS_RIGHTY\], joystick_right_y/axes[TOUCH_AXIS_RIGHTX], joystick_right_y/'
mutant calibration-in-the-line '/^IN_Update(/,/^}/s/= Cbuf_BeginKey();/= {0};/'
mutant calibration-line-lost '/^IN_Update(/,/^}/s/Cbuf_EndKey(line);/;/'
mutant calibration-the-engines '/^IN_Update(/,/^}/s/Cvar_SetValueByPlayer("gyro_calibration_z"/Cvar_SetValue("gyro_calibration_z"/'
mutant preset-sign-of-a-server '/^IN_WriteJoyPreset(/,/^}/s/Cvar_PlayersNumber("joy_pitchspeed")/joy_pitchspeed->value/'
mutant preset-no-sign '/^IN_WriteJoyPreset(/,/^}/s/pitchspeed \* sign,/pitchspeed,/'
mutant preset-the-engines '/^IN_WriteJoyPreset(/,/^}/s/Cvar_SetValueFrom("joy_ramp_time", \(.*\), "joy_sensitivity")/Cvar_SetValue("joy_ramp_time", \1)/'
mutant preset-the-players '/^IN_WriteJoyPreset(/,/^}/s/Cvar_SetValueFrom("joy_yawspeed", \(.*\), "joy_sensitivity")/Cvar_SetValueByPlayer("joy_yawspeed", \1)/'
mutant preset-of-itself '/^IN_WriteJoyPreset(/,/^}/s/extra_pitchspeed, "joy_sensitivity"/extra_pitchspeed, "joy_extra_pitchspeed"/'
mutant preset-speed-gone '/^IN_WriteJoyPreset(/,/^}/{/Cvar_SetValueFrom("joy_extra_yawspeed"/d;}'
mutant preset-of-the-menu-plain '/^IN_ApplyJoyPreset(/,/^}/s/Cvar_SetValueByPlayer/Cvar_SetValue/'
mutant preset-of-the-menu-a-servers '/^IN_ApplyJoyPreset(/,/^}/s/joy_own_sensitivity/joy_sensitivity->value/'
mutant preset-not-applied '/^IN_Update(/,/^}/s/IN_JoySensitivityChanged();/joy_sensitivity->modified = false;/'
mutant preset-of-a-server-not-applied '/^IN_JoySensitivityChanged(/,/^}/s/Cvar_ServerWrote("joy_sensitivity") || //'
mutant pad-press-of-any-page '/^IN_Update(/,/^}/s/!Touch_PressedOn(&touch, btn, M_PageNumber())/0/'
mutant pad-press-of-the-same-page '/^IN_Update(/,/^}/s/!Touch_PressedOn(/Touch_PressedOn(/'
mutant pad-press-of-any-controller '/^IN_Update(/,/^}/s/event.gbutton.which == touch_joy_id &&$//'
mutant pad-press-of-another-controller '/^IN_Update(/,/^}/s/event.gbutton.which == touch_joy_id/event.gbutton.which != touch_joy_id/'
mutant pad-press-in-the-game '/^IN_Update(/,/^}/s/cls.key_dest == key_menu && !Touch_PressedOn/!Touch_PressedOn/'
mutant pad-press-with-its-release '/^IN_Update(/,/^}/s/if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which/if (event.gbutton.which/'
mutant pad-press-of-the-old-page '/^IN_Update(/,/^}/s/Touch_PressedOn(&touch, btn, M_PageNumber())/Touch_PressedOn(\&touch, btn, touch.page)/'
mutant pad-press-goes-on '/^IN_Update(/,/^}/{/!Touch_PressedOn(/{n;n;n;s/break;/;/;};}'
mutant pad-press-back-not-told '/^IN_Update(/,/^}/s/M_UnseenPress(K_JOY_FIRST_BTN + btn);/;/'
mutant pad-press-told-as-the-button '/^IN_Update(/,/^}/s/M_UnseenPress(K_JOY_FIRST_BTN + btn);/M_UnseenPress(btn);/'
mutant pad-press-of-another-button '/^IN_Update(/,/^}/s/Touch_PressedOn(&touch, btn, /Touch_PressedOn(\&touch, key, /'
mutant pad-press-told-as-another-button '/^IN_Update(/,/^}/s/M_UnseenPress(K_JOY_FIRST_BTN + btn);/M_UnseenPress(K_JOY_FIRST_BTN + key);/'
mutant pad-press-sent-behind '/^IN_Update(/,/^}/s/^\(\t*\)IN_KeyEvent( (btn == SDL_GAMEPAD_BUTTON_START)/\1IN_KeyEvent(K_JOY_FIRST_BTN + btn, true, true); &/'
mutant pad-press-never-asked '/^IN_Update(/,/^}/s/^\(\t*\)if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which/\1if (false) &/'
mutant pad-press-sent-before '/^IN_Update(/,/^}/s/^\(\t*\)if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which/\1if (touch_in_use) { IN_KeyEvent(K_JOY_FIRST_BTN + btn, event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, true); break; } &/'
mutant pad-press-page-written-before '/^IN_Update(/,/^}/s/^\(\t*\)if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which/\1touch.pressed_on[btn] = M_PageNumber(); &/'
mutant pad-press-of-a-local-id '/^IN_Update(/,/^}/s/^\(\t*\)if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.which/\1const SDL_JoystickID touch_joy_id = 0; &/'
mutant pad-stick-in-a-menu '/^IN_Update(/,/^}/s/gone ? 0 : event.gaxis.value/event.gaxis.value/'
mutant pad-stick-of-any-controller '/^IN_Update(/,/^}/s/event.gaxis.which == touch_joy_id && cls/cls/'
mutant pad-stick-read-again '/^IN_Update(/,/^}/s/^\(.*gone ? 0 : event.gaxis.value;\)$/\1 axis_value = event.gaxis.value;/'
mutant pad-stick-read-late '/^IN_Update(/,/^}/s/^\t*\/\/ Virtual keys to navigate menus with left stick$/axis_value = event.gaxis.value;/'
mutant pad-stick-read-raw '/^IN_Update(/,/^}/s/&left_stick\[0\], axis_value/\&left_stick[0], event.gaxis.value/'
mutant pad-trigger-read-raw '/^IN_Update(/,/^}/s/&right_trigger, axis_value/\&right_trigger, event.gaxis.value/'
mutant pad-stick-in-the-game '/^IN_Update(/,/^}/s/event.gaxis.which == touch_joy_id && cls.key_dest == key_menu/event.gaxis.which == touch_joy_id/'
mutant confirm-of-the-touch-pad '/^IN_GamepadConfirm_Changed(/,/^}/s/!touch_in_use && //'
mutant confirm-of-the-touch-pad-alone '/^IN_GamepadConfirm_Changed(/,/^}/s/!touch_in_use && /touch_in_use \&\& /'
mutant confirm-of-the-touch-pad-by-one '/^IN_GamepadConfirm_Changed(/,/^}/s/!touch_in_use && ((/((!touch_in_use \&\& /'
mutant confirm-written-again '/^IN_Update(/,/^}/s/^\t\tIN_GamepadConfirm_Changed();/&\
\t\tjapanese_confirm = joy_confirm->value == 1;/'
mutant confirm-not-by-the-controller '/^IN_Controller_Init(/,/^}/s/^\tIN_GamepadConfirm_Changed();$/\t;/'
mutant confirm-before-the-controller '/^IN_Controller_Init(/,/^}/{s/^\tIN_GamepadConfirm_Changed();$/\t;/;s/^\ti = joy_num;$/&\
\tIN_GamepadConfirm_Changed();/;}'
mutant second-controller-opened '/^IN_Controller_Init(/,/^}/s/if (is_controller \&\& !controller)/if (is_controller)/'
mutant second-controller-elsewhere '/^IN_Update(/,/^}/s/^\t\tIN_GamepadConfirm_Changed();/&\
\t\tSDL_OpenGamepad(touch_joy_id);/'
# the fallback before FIX399, whole, then each half of it alone
safe_old='s/if (!rm_safe_window(win, &r))/if (!rm_safe_window(win, \&r) || r.w <= 0 || r.h <= 0)/;s/SDL_zero(r);/r.x = r.y = 0; r.w = *w; r.h = *h;/'
mutant safe-rect-old-fallback "/^IN_TouchSync(/,/^}/{$safe_old;/safe = Touch_SafeRect(/d;}"
mutant safe-rect-not-called '/^IN_TouchSync(/,/^}/{/safe = Touch_SafeRect(/d;}'
mutant safe-rect-old-before-call "/^IN_TouchSync(/,/^}/{$safe_old;}"
mutant safe-rect-sizes-swapped '/^IN_TouchSync(/,/^}/s/, pw, ph, \*w/, ph, pw, *w/'
mutant safe-rect-window-swapped '/^IN_TouchSync(/,/^}/s/, pw, ph, \*w, \*h)/, pw, ph, *h, *w)/'
mutant safe-rect-second-layout '/^IN_TouchSync(/,/^}/s/^\tTouch_SetMode(/\tsafe.x = safe.y = 0; safe.w = *w; safe.h = *h; Touch_SetLayout(\&touch, safe, in_touch_scale->value, 0); &/'
mutant dead-if-0 '/^IN_TouchSend(/,/^}/s/^\tIN_TouchShown();$/\tif (0) IN_TouchShown();/'
mutant dead-hash-if-0 '/^IN_TouchAttach(/,/^}/s/^\([[:space:]]*\)\(SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");\)$/#if 0\
\1\2\
#endif/'
mutant hint-compiled-out '/^IN_TouchAttach(/,/^}/s/^\([[:space:]]*\)\(SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");\)$/#ifdef NEVER_DEFINED\
\1\2\
#endif/'
mutant decoy-above-real '/SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");/s/SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");/;/
/^static void$/{N;/\nIN_TouchAttach(/s/^/#ifdef NEVER_DEFINED\
static void\
IN_TouchAttach(void)\
{\
\tSDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");\
}\
#endif\
\
/;}'
mutant hidden-by-comment '/^IN_TouchSend(/,/^}/s/^\tIN_TouchShown();$/\t\/* IN_TouchShown(); *\//'

# equivalent forms must pass
accept stick-call-reflowed '/^IN_TouchSend(/,/^}/s/Touch_StickKept(touch_in_use, axes\[TOUCH_AXIS_LEFTX\]/Touch_StickKept( \/* the move stick *\/ touch_in_use,\
\t\t\taxes[TOUCH_AXIS_LEFTX]/'
accept locals-renamed '/^IN_TouchSend(/,/^}/s/axes/ax/g
/^IN_Update(/,/^}/s/[[:<:]]event[[:>:]]/ev/g
/^IN_HardwareKey(/,/^}/s/[[:<:]]r[[:>:]]/res/g
/^IN_TouchTapped(/,/^}/s/[[:<:]]win[[:>:]]/window/g
/^IN_TouchEvent(/,/^}/s/[[:<:]]tapped[[:>:]]/hit/g
/^IN_PointerEvent(/,/^}/s/[[:<:]]i[[:>:]]/b/g
/^IN_TouchSync(/,/^}/{s/[[:<:]]safe[[:>:]]/area/g;s/[[:<:]]r[[:>:]]/got/g;s/[[:<:]]pw[[:>:]]/across/g;}'
fi

if [ "$fail" != 0 ]; then
	exit 1
fi
if [ -z "${1:-}" ]; then
	echo "check-input-sites: ok, $m mutants refused"
else
	echo "check-input-sites: ok, rules only"
fi
_ok=1
