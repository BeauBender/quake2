#!/bin/sh
# Invariant (TASK343, architecture review AR-03 and AR-08): the client's
# layers keep the include edges they have, and no new one comes in unseen.
# The layers under src/client are the core (src/client/*.c and header/), and
# each of input/, menu/, sound/ and vid/; refresh/ holds the renderers, which
# are separate modules, and is read only as the target of an edge. Reading
# every quoted #include of those files and resolving it:
#
#   edge     an include that crosses from one layer to another (or to a file
#            of refresh/) must be on the list below, with its reason; an
#            include of src/common is the shared engine header and needs no
#            line. A new edge fails, so does a listed edge no file includes
#            any more (the list stays what the tree has), and so does a line
#            with no reason;
#   vidrules no file of src/client/*.c or src/client/vid/*.c includes
#            menu/header/vidrules.h, the menu's rules header, even if a line
#            allowed it: the core and the video layer reach the menu through
#            the client's own header (header/client.h) and the pure
#            src/client/header/perfdisplay.h;
#   call     no src/client/cl_*.c calls an M_* function that only a menu
#            header declares (one that header/client.h does not), or that a
#            menu/*.c defines and does not make static: the menu's own symbols
#            are the menu's. A call may be listed with
#            "#call <file> | <symbol> | <reason>". The one M_ call the
#            screen code makes, M_UpscalePageShown (cl_screen.c), is
#            declared in header/client.h as the client-side query of TASK331,
#            and M_OptimizeText is the same for the optimizer's text.
#            This rule covers calls from src/client/cl_*.c to M_* names and
#            nothing else: other menu-layer names (OptSearch_*, Optimize_*)
#            and other core files are out of its reach, and a follow-up card
#            covers them.
#
# It then runs twelve mutants in a scratch copy, each of which must be refused:
# a new include of menu/header/vidrules.h in cl_view.c (and one in
# vid/vid.c), a new call of a menu-only M_* function in cl_view.c (also one
# whose line starts with "*", one between two comments on a line, one after a comment-closing "*/" on a
# "*" line, and one of a
# function that only a .c file of the menu declares), and an
# allowlist line with its reason removed; also a new unlisted edge and two stale
# lines, one of which starts with a dash (FIX469). The number of mutants is printed. A control runs first: the unmutated copy
# must pass with no output.
#
# Usage: tests/check-include-edges.sh [root]   (root: a tree holding src/client)
set -eu
me=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
cd "$(dirname "$0")/.."
export LC_ALL=C

self=$me
root=${1:-.}

# The edges that exist, each with its reason: #allow <from> | <to> | <reason>
#allow src/client/cl_cin.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_cinsize.c | src/client/refresh/files/imgdecode.h | the shared image loaders (decision 0010), pure code any client file may call
#allow src/client/cl_console.c | src/client/sound/header/local.h | the S_* calls of the sound layer, whose one header the client files share
#allow src/client/cl_image.c | src/client/refresh/files/imgdecode.h | the shared image loaders (decision 0010), pure code any client file may call
#allow src/client/cl_input.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_keyboard.c | src/client/input/header/keypreset.h | the keyboard layouts' API: Key_Init registers their command bind_wasd (TASK400)
#allow src/client/cl_keyboard.c | src/client/input/header/padmap.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_keyboard.c | src/client/input/header/touch.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_main.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_main.c | src/client/menu/header/optsearch.h | the job seam (AR-08) calls Optimize_Tick and Optimize_Shutdown (defined in menu/optimize.c)
#allow src/client/cl_network.c | src/client/sound/header/local.h | the S_* calls of the sound layer, whose one header the client files share
#allow src/client/cl_network.c | src/client/menu/header/optsearch.h | calls Optimize_DemoEnd, the settings optimizer's demo-end hook (defined in menu/optimize.c)
#allow src/client/cl_parse.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_screen.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_tempentities.c | src/client/sound/header/local.h | the S_* calls of the sound layer, whose one header the client files share
#allow src/client/cl_upscale.c | src/client/refresh/files/imgscale.h | the shared image loaders (decision 0010), pure code any client file may call
#allow src/client/cl_upscale_cmd.c | src/client/refresh/files/imgdecode.h | the shared image loaders (decision 0010), pure code any client file may call
#allow src/client/cl_upscale_cmd.c | src/client/refresh/files/skyorder.h | the size in a sky's .tga header as the loader of the skies reads it (FIX562), pure code with no engine header
#allow src/client/cl_view.c | src/client/input/header/input.h | the input layer's API, called by the client's frame and key code
#allow src/client/cl_view.c | src/client/menu/header/optsearch.h | calls Optimize_Frame, the settings optimizer's frame hook (defined in menu/optimize.c)
#allow src/client/header/client.h | src/client/sound/header/sound.h | the sound layer's public API, which the client's one header re-exports
#allow src/client/header/client.h | src/client/sound/header/vorbis.h | the sound layer's public API, which the client's one header re-exports
#allow src/client/header/client.h | src/client/vid/header/ref.h | the renderer API and the video layer's API that the client's one header re-exports
#allow src/client/header/client.h | src/client/vid/header/vid.h | the renderer API and the video layer's API that the client's one header re-exports
#allow src/client/input/ingate.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/input/keypreset.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/input/padmap.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/input/pointer.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/input/sdl3.c | src/client/header/keyboard.h | the key names and numbers, shared by the input and video layers
#allow src/client/input/sdl3.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/input/sdl3.c | src/client/refresh/metal/common/rm_safe_window.h | the one reader of SDL's safe area with the corner insets, shared with the Metal renderer so that all its readers agree
#allow src/client/input/touch.c | src/client/refresh/metal/common/rm_safe_area.h | the safe-area rule, one copy shared with the Metal renderer
#allow src/client/keybind.c | src/client/input/header/padmap.h | the input layer's API, called by the client's frame and key code
#allow src/client/keybind.c | src/client/input/header/touch.h | the input layer's API, called by the client's frame and key code
#allow src/client/menu/menu.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/menu/menu.c | src/client/input/header/gyro.h | the input layer's API, called by the client's frame and key code
#allow src/client/menu/menu.c | src/client/input/header/input.h | the input layer's API: IN_TouchState, where the menus and the touch pad lie on the glass (FIX458, FIX505)
#allow src/client/menu/menu.c | src/client/input/header/keypreset.h | the input layer's API, called by the client's frame and key code
#allow src/client/menu/menu.c | src/client/input/header/touch.h | the input layer's API, called by the client's frame and key code
#allow src/client/menu/menu.c | src/client/sound/header/local.h | the S_* calls of the sound layer, whose one header the client files share
#allow src/client/menu/menu.c | src/client/header/upscale.h | the texture upscaler's API, which the menu's progress page and options call
#allow src/client/menu/menu.c | src/client/header/upscale_metalfx.h | the texture upscaler's API, which the menu's progress page and options call
#allow src/client/menu/menu.c | src/client/header/upscale_vt.h | the texture upscaler's API, which the menu's progress page and options call
#allow src/client/menu/optdisplay.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/menu/optimize.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/menu/optsearch.c | src/client/refresh/metal/common/rm_fx_fallback.h | the Metal renderer's own fallback to a scaler the GPU has, so that a candidate counts the mode that runs (FIX490, FIX439)
#allow src/client/menu/optsearch.c | src/client/refresh/metal/common/rm_fx_reader.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/optsearch.c | src/client/refresh/metal/common/rm_gun_reader.h | the Metal renderer's rule for the view weapon in the ray-traced scene, so that the optimizer tries no r_rt_gunshadow the renderer ignores (FIX474)
#allow src/client/menu/optsearch.c | src/client/refresh/metal/common/rm_pres_table.h | the Metal renderer's table of what a presentation decides, so that the optimizer tries no setting the renderer overrides (FIX449)
#allow src/client/menu/qmenu.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/menu/videomenu.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/menu/videomenu.c | src/client/header/upscale.h | the texture upscaler's API, as menu.c has it: whether a copy is there and whether a run is on (TASK387)
#allow src/client/menu/videomenu.c | src/client/header/md5import.h | what a start did about the re-release's models by itself, which the page Textures and models says (TASK422)
#allow src/client/menu/videomenu.c | src/client/header/perfdisplay.h | the performance display's pure rule (TASK343), shared by the menu's item and perfdisplay_next
#allow src/client/menu/videomenu.c | src/client/refresh/metal/common/rm_ab_value.h | the one parser of the A/B harness's spec, whose label the tuning page shows (FIX419)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_ab_value.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_ao_reader.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_dn_reader.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_fx_fallback.h | the Metal renderer's own fallback to a scaler the GPU has, so that a preset sets the mode that runs (FIX439)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_fx_reader.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_pres_table.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/menu/vidrules.c | src/client/refresh/metal/common/rm_show_reader.h | the Metal renderer's pure value readers, so that the menu reads a cvar as the renderer does (FIX247 parity)
#allow src/client/sound/ogg.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/sound/sdl.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/sound/sound.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/sound/wave.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/vid/glimp_sdl3.c | src/client/refresh/metal/common/rm_safe_window.h | the one reader of SDL's safe area with the corner insets, shared with the Metal renderer so that all its readers agree
#allow src/client/vid/vid.c | src/client/header/client.h | the client's own API, the one header the layers below the frame code share
#allow src/client/vid/vid.c | src/client/header/keyboard.h | the key names and numbers, shared by the input and video layers
# The calls of a menu-only M_* function from a cl_*.c: #call <file> | <symbol> | <reason>
# (none)

# edges ROOT: "from|to" for every layer-crossing quoted include
edges() {
	(
		cd "$1"
		find src/client -path src/client/refresh -prune -o -type f \( -name '*.c' -o -name '*.h' -o -name '*.m' \) -print | sort |
		while IFS= read -r f; do
			grep -E '^[[:space:]]*#[[:space:]]*include[[:space:]]*"' "$f" | sed -E 's/^[^"]*"([^"]*)".*/\1/' |
			while IFS= read -r inc; do
				printf '%s|%s\n' "$f" "$inc"
			done
		done
	) | awk -F'|' '
	function layer(p,   q, n, a) {
		if (p ~ /^src\/client\/refresh\//) { return "refresh" }
		if (p ~ /^src\/client\//) {
			q = substr(p, 12)
			n = split(q, a, "/")
			if (n == 1) { return "core" }
			if (a[1] == "header") { return "core" }
			return a[1]
		}
		return "ext"
	}
	function norm(p,   n, a, i, m, out) {
		n = split(p, a, "/"); m = 0
		for (i = 1; i <= n; i++) {
			if (a[i] == "." || a[i] == "") { continue }
			if (a[i] == ".." && m > 0 && out[m] != "..") { m--; continue }
			out[++m] = a[i]
		}
		p = ""
		for (i = 1; i <= m; i++) { p = p (i > 1 ? "/" : "") out[i] }
		return p
	}
	{
		f = $1; d = f; sub(/\/[^\/]*$/, "", d)
		t = norm(d "/" $2)
		if (t ~ /^src\/common\//) { next }
		if (layer(f) != layer(t)) { print f "|" t }
	}' | sort -u
}

# listed KIND: the lines of the list, "a|b|reason" with the blanks around the bars cut
listed() {
	grep -E "^#$1 " "$self" | sed -E "s/^#$1 //; s/[[:space:]]*\\|[[:space:]]*/|/g"
}

# menuonly ROOT: the M_* names the menu declares in a header or defines (not static) in
# menu/*.c, that header/client.h does not declare
menuonly() {
	local hdr
	{
		for hdr in "$1"/src/client/menu/header/*.h; do
			sed -nE 's/^[A-Za-z][^;(]*[ *](M_[A-Za-z0-9_]+)[[:space:]]*\(.*/\1/p' "$hdr"
		done
		for hdr in "$1"/src/client/menu/*.c; do
			awk '/^M_[A-Za-z0-9_]+[ \t]*\(/ { if (prev !~ /^static/) { s = $0; sub(/[ \t]*\(.*/, "", s); print s } } { prev = $0 }' "$hdr"
		done
	} | sort -u | while IFS= read -r sym; do
		grep -Eq "(^|[^A-Za-z0-9_])$sym[[:space:]]*\(" "$1/src/client/header/client.h" || echo "$sym"
	done
}

# check ROOT: the violations, one line each, none when the tree holds
check() {
	local e from to f sym n
	e=$(edges "$1")
	# the list: every line has a reason
	listed allow | awk -F'|' 'NF < 3 || $1 == "" || $2 == "" || $3 == "" { print "no reason on the allowlist line: " $0 }'
	listed call | awk -F'|' 'NF < 3 || $1 == "" || $2 == "" || $3 == "" { print "no reason on the call line: " $0 }'
	# every edge is listed, the forbidden ones never
	printf '%s\n' "$e" | while IFS='|' read -r from to; do
		[ -n "$from" ] || continue
		case $to in
		*menu/header/vidrules.h)
			case $from in
			src/client/vid/*) echo "$from includes menu/header/vidrules.h: the core and the video layer do not reach the menu's rules header" ;;
			src/client/*)
				# a file of the core: no further "/" after src/client/
				case ${from#src/client/} in
				*/*) ;;
				*) echo "$from includes menu/header/vidrules.h: the core and the video layer do not reach the menu's rules header" ;;
				esac ;;
			esac ;;
		esac
		listed allow | awk -F'|' -v k="$from|$to" '$1 "|" $2 == k { found = 1 } END { exit !found }' ||
			echo "new include edge $from -> $to: add it to tests/check-include-edges.sh with its reason, or remove it"
	done
	# no listed edge is stale
	listed allow | awk -F'|' '{ print $1 "|" $2 }' | while IFS= read -r k; do
		printf '%s\n' "$e" | grep -cxF -e "$k" > /dev/null || echo "the allowlist names an edge no file has: $k"
	done
	# the calls
	for f in "$1"/src/client/cl_*.c; do
		[ -f "$f" ] || continue
		n=${f#"$1"/}
		menuonly "$1" | while IFS= read -r sym; do
			[ -n "$sym" ] || continue
			# comments out: each /* */ on a line, the end of a comment a "*" line closes (its code stays), then a line that starts a comment or continues one (a "*" and a blank, "/" or the end)
			if sed -E 's#/\*([^*]|\*+[^*/])*\*+/##g; s#^[[:space:]]*(\*([^*]|\*+[^*/])*)?\*+/##; /^[[:space:]]*\/\*/d; /^[[:space:]]*\*([[:space:]/]|$)/d' "$f" | grep -cE "(^|[^A-Za-z0-9_])$sym[[:space:]]*\(" > /dev/null; then
				listed call | awk -F'|' -v k="$n|$sym" '$1 "|" $2 == k { found = 1 } END { exit !found }' ||
					echo "$n calls $sym, which only a menu header declares: list it with its reason, or go through header/client.h"
			fi
		done
	done
}

fail=0
out=$(check "$root")
if [ -n "$out" ]; then
	printf '%s\n' "$out" | sed 's/^/check-include-edges: /'
	exit 1
fi
nedges=$(edges "$root" | wc -l | tr -d ' ')
echo "check-include-edges: $nedges edges, all listed with a reason"

[ "$root" = . ] || exit 0

tmp=$(mktemp -d "${TMPDIR:-/tmp}/incedges.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# the scratch copy: the client's sources but refresh/, which is read as a target only
find src/client -path src/client/refresh -prune -o -type f \( -name '*.c' -o -name '*.h' -o -name '*.m' \) -print |
	tar -cf - -T - | tar -xf - -C "${tmp:?}"

mutants=0
mutant() { # name: the tree in $tmp/m is refused
	local name=$1 r
	r=$(check "${tmp:?}/m" 2> /dev/null || true)
	if [ -z "$r" ]; then
		echo "check-include-edges: the check passes the mutant ($name)"
		fail=1
	else
		mutants=$((mutants + 1))
	fi
}
fresh() { rm -rf "${tmp:?}/m"; mkdir "${tmp:?}/m"; cp -R "${tmp:?}/src" "${tmp:?}/m/src"; }

# the control: the unmutated copy passes with nothing printed
fresh
r=$(check "${tmp:?}/m" 2>&1 || true)
if [ -n "$r" ]; then echo "check-include-edges: the unmutated copy is refused: $r"; fail=1; fi

fresh; sed -i.bak '1i\
#include "menu/header/vidrules.h"' "${tmp:?}/m/src/client/cl_view.c"
mutant vidrules-in-core
fresh; sed -i.bak '1i\
#include "../menu/header/vidrules.h"' "${tmp:?}/m/src/client/vid/vid.c"
mutant vidrules-in-vid
fresh; printf '\nstatic void mutant_call(void) { M_PushMenu(0); }\n' >> "${tmp:?}/m/src/client/cl_view.c"
mutant menu-call-in-core
fresh; printf '\nstatic void mutant_star(void **slot)\n{\n\t*slot = M_GetActiveMenu();\n}\n' >> "${tmp:?}/m/src/client/cl_view.c"
mutant call-after-star
fresh; printf '\nstatic void mutant_one(void) { /* a */ M_PushMenu(0); /* b */ }\n' >> "${tmp:?}/m/src/client/cl_view.c"
mutant call-between-comments
fresh; printf '\n/*\n * that ends here */ M_PushMenu(0);\n' >> "${tmp:?}/m/src/client/cl_view.c"
mutant call-after-closing-star-line
fresh; printf '\nextern void M_Menu_Video_f(void);\nstatic void mutant_undeclared(void) { M_Menu_Video_f(); }\n' >> "${tmp:?}/m/src/client/cl_view.c"
mutant call-of-an-undeclared-menu-function
fresh; sed -i.bak '1i\
#include "sound/header/local.h"' "${tmp:?}/m/src/client/cl_view.c"
mutant new-edge

# an allowlist line without its reason, and one for an edge nobody has: the copy of the script
fresh
awk '/^#allow / && !done { sub(/\|[^|]*$/, "|"); done = 1 } { print }' "$me" > "${tmp:?}/noreason.sh"
if cmp -s "$me" "${tmp:?}/noreason.sh"; then
	echo "check-include-edges: the no-reason mutant changed nothing"
	fail=1
else
	r=$(self="${tmp:?}/noreason.sh"; check "$root" 2> /dev/null || true)
	if [ -z "$r" ]; then echo "check-include-edges: the check passes a line with no reason"; fail=1; else mutants=$((mutants + 1)); fi
fi
# (as an option of grep, -V prints its version and succeeds)
for l in 'src/client/cl_view.c|src/client/sound/header/sound.h' '-V|x'; do
	{ cat "$me"; echo "#allow $l|a line no file has"; } > "${tmp:?}/stale.sh"
	r=$(self="${tmp:?}/stale.sh"; check "$root" 2> /dev/null || true)
	if [ "$r" != "the allowlist names an edge no file has: $l" ]; then echo "check-include-edges: a stale line, $l, gives '$r'"; fail=1; else mutants=$((mutants + 1)); fi
done

# the vidrules rule alone: a line allows the edge, so only the rule can refuse it
fresh; sed -i.bak '1i\
#include "menu/header/vidrules.h"' "${tmp:?}/m/src/client/cl_view.c"
{ cat "$me"; echo '#allow src/client/cl_view.c | src/client/menu/header/vidrules.h | allowed by a line'; } > "${tmp:?}/vidrules.sh"
r=$(self="${tmp:?}/vidrules.sh"; check "${tmp:?}/m" 2> /dev/null || true)
case $r in
*"includes menu/header/vidrules.h"*) mutants=$((mutants + 1)) ;;
*) echo "check-include-edges: the vidrules rule does not refuse an allowed edge"; fail=1 ;;
esac

# a header named with a space is seen whole, not cut at the blank
fresh; sed -i.bak '1i\
#include "sound/header/a b.h"' "${tmp:?}/m/src/client/cl_view.c"
edges "${tmp:?}/m" | grep -qxF 'src/client/cl_view.c|src/client/sound/header/a b.h' || {
	echo "check-include-edges: an include with a space in its name is not seen whole"; fail=1; }

[ "$fail" = 0 ] || exit 1
[ "$mutants" = 12 ] || { echo "check-include-edges: $mutants of 12 mutants refused"; exit 1; }
echo "check-include-edges: $mutants of 12 mutants refused"
_ok=1
