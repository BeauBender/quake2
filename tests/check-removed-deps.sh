#!/bin/sh
# Invariant: dependencies this fork removed stay removed.
#
# The trust-boundary epic (docs/plans/trust-boundary.md, decision record
# docs/decisions/0001-remove-optional-dependencies.md) deleted OpenAL,
# libcurl, minizip/miniz, stb_image_write, the GLES renderers, the CMake build and SDL2 (and
# with it the WITH_SDL3 switch); decision 0010 removed stb_image (ImageIO
# decodes, src/client/refresh/files/imgdecode.c); record 0020 removed the
# OpenGL renderers and the software renderer, and stb_image_resize with it
# (the last scan below).
# This fails if any of them comes back into the build: a source directory or
# file, a Makefile switch, an include, a call or a CI install line. SDL2 is
# matched case-insensitively for the name SDL2, SDL_VERSION_ATLEAST(2 and a
# bare <SDL.h> include, over src, Makefile, .github and stuff/misc.
#
# Usage: tests/check-removed-deps.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

fail=0

# git grep exits 0 on a match and 1 on none; any other status (not a git
# repository, a bad pattern) is a failed scan, never a clean one.
grep_status()
{
	if [ "$1" -gt 1 ]; then
		echo "check-removed-deps: git grep failed (status $1): the scan did not run"
		exit 1
	fi
}

for path in src/client/curl src/common/unzip src/client/sound/openal.c src/client/sound/qal.c src/client/vid/header/stb_image_write.h \
	src/client/refresh/files/stb_image.h \
	src/client/refresh/files/stb_image_resize.h \
	src/client/refresh/gl1 src/client/refresh/gl3 src/client/refresh/soft CMakeLists.txt; do
	if [ -e "$path" ]; then
		echo "check-removed-deps: $path is back"
		fail=1
	fi
done

# Word-bounded on purpose: "angles", "triangles_max" and stb's "unzigzag"
# must not match. stb_image is its header in any directory, its functions
# (stbi_) and its macros (STBI_, STB_IMAGE_IMPLEMENTATION); stb_image_resize the same (stbir_, STBIR_).
pattern='USE_CURL|WITH_CURL|curl/curl\.h|libcurl|USE_OPENAL|WITH_OPENAL|AL/alc?\.h|libopenal|WITH_SYSTEM_MINIZIP|unzip\.h|miniz\.h|-lminizip|ref_gles[0-9]|YQ2_GL3_GLES|USE_GLES|WITH_SDL3|USE_SDL3|stb_image_write|stbi_write_|STB_IMAGE_WRITE|stb_image\.h|stbi_|STBI_|STB_IMAGE_IMPLEMENTATION|stb_image_resize|stbir_|STBIR_'
rc=0
hits=$(git grep -nE "$pattern" -- src Makefile .github stuff/misc 2>/dev/null) || rc=$?
grep_status "$rc"
if [ -n "$hits" ]; then
	echo "check-removed-deps: references to removed dependencies:"
	echo "$hits" | sed 's/^/  /'
	fail=1
fi

# WITH_RPATH put '@executable_path/lib' (or $ORIGIN/lib) on the client's
# runpath, so a lib/ next to the binary shadowed a system library: a library
# injection point. The switch and any -rpath linker flag stay out of the
# Makefile.
rc=0
hits=$(git grep -nE 'WITH_RPATH|-rpath' -- Makefile 2>/dev/null) || rc=$?
grep_status "$rc"
if [ -n "$hits" ]; then
	echo "check-removed-deps: an rpath (library injection point) in the Makefile:"
	echo "$hits" | sed 's/^/  /'
	fail=1
fi

# SDL2 has to be caught by every route, so this scan ignores case: the name
# in any spelling (sdl2-config, libSDL2, -lSDL2, WITH_SDL2, glimp_sdl2,
# input/sdl2, sdl2-compat), a version test written for 2.x
# (SDL_VERSION_ATLEAST(2, ...)) and SDL2's bare <SDL.h> include (SDL3 headers
# are <SDL3/SDL.h>, which this does not match).
sdl2='SDL2|SDL_VERSION_ATLEAST[[:space:]]*\([[:space:]]*2|[<"]SDL\.h[>"]'
rc=0
hits=$(git grep -niE "$sdl2" -- src Makefile .github stuff/misc 2>/dev/null) || rc=$?
grep_status "$rc"
if [ -n "$hits" ]; then
	echo "check-removed-deps: references to SDL2:"
	echo "$hits" | sed 's/^/  /'
	fail=1
fi
# Homebrew: the owner has not approved it anywhere, CI included, and macOS
# needs nothing beyond Xcode's toolchain and its Metal compiler. The scan covers every tracked file,
# so every place CI can run something from (workflows, local actions wherever
# they live, scripts, tests, the Makefile) and a symlink's target is scanned
# as itself; untracked files are ignored, like the rest of this check. Only
# Markdown prose (*.md under doc/ and docs/, at any depth, and CLAUDE.md) and
# this file are left out; a script, action or YAML under doc/ or docs/ is
# scanned. third_party/ is left out whole: it is vendored and checked against
# its manifest (scripts/check-vendored.sh). Deliberately loose (any case, no word bounds): an over-refusal
# is fixed by rewording, a false pass is not.
brew='brew|gmake'
brew_excludes=':(exclude,glob)doc/**/*.md :(exclude,glob)docs/**/*.md :(exclude)third_party :(exclude)CLAUDE.md :(exclude)tests/check-removed-deps.sh'
# brew_scan_tree DIR: DIR is the repository (tracked files) or, for a mutant,
# a scratch tree scanned with --no-index.
brew_scan_tree()
{
	rc=0
	if [ "$1" = . ]; then
		out=$(git grep -I -i -n -E "$brew" -- . $brew_excludes 2>/dev/null) || rc=$?
	else
		out=$(cd "$1" && git grep --no-index -I -i -n -E "$brew" -- . $brew_excludes 2>/dev/null) || rc=$?
	fi
	if [ "$rc" -gt 1 ]; then
		echo "check-removed-deps: git grep failed (status $rc): the Homebrew scan did not run" >&2
		exit 1
	fi
	printf '%s' "$out"
}

git rev-parse --is-inside-work-tree >/dev/null 2>&1 || { echo "check-removed-deps: not a git work tree: the Homebrew scan did not run"; exit 1; }
hits=$(brew_scan_tree .)
if [ -n "$hits" ]; then
	echo "check-removed-deps: Homebrew (brew, gmake) in a tracked file:"
	echo "$hits" | sed 's/^/  /'
	fail=1
fi

# Mutants: the same scan over a scratch tree with one Homebrew line added in
# each place CI can run it from; the scan must refuse every one.
mut=$(mktemp -d)
_ok=0
trap '_rc=$?; rm -rf "$mut"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'rm -rf "$mut"' INT TERM
mutant_tree()
{
	rm -rf "$mut/t"
	mkdir -p "$mut/t/.github/actions/x" "$mut/t/stuff/x" "$mut/t/scripts" "$mut/t/tests"
	cp -R .github/workflows "$mut/t/.github/"
	cp scripts/coverage.sh "$mut/t/scripts/"
	: > "$mut/t/stuff/x/action.yml"
	: > "$mut/t/scripts/ci-x.sh"
	: > "$mut/t/.github/actions/x/action.yml"
}
expect_refused()
{
	if [ -z "$(brew_scan_tree "$mut/t")" ]; then
		echo "check-removed-deps: mutant $1 was not refused"
		fail=1
	fi
}
for m in 'brew install make' 'brew update' '/opt/homebrew/bin/brew install make' '/usr/local/bin/brew install make' 'gmake -j3'; do
	for where in .github/workflows/macos.yml .github/actions/x/action.yml stuff/x/action.yml scripts/coverage.sh; do
		mutant_tree
		printf '    - run: |\n        %s\n' "$m" >> "$mut/t/$where"
		expect_refused "'$m' in $where"
	done
done
mutant_tree
printf 'brew install make\n' >> "$mut/t/stuff/x/action.yml"
ln -s ../../stuff/x/action.yml "$mut/t/.github/actions/x/link.yml"
rm "$mut/t/.github/actions/x/action.yml"
expect_refused "in a symlinked action"
mutant_tree
printf '    - uses: Homebrew/actions/setup-homebrew@%s\n' 0123456789012345678901234567890123456789 >> "$mut/t/.github/workflows/macos.yml"
expect_refused "uses: Homebrew/actions"
mutant_tree
mkdir -p "$mut/t/docs/x"
printf '    - run: brew install make\n' > "$mut/t/docs/x/action.yml"
printf '    - uses: ./docs/x\n' >> "$mut/t/.github/workflows/macos.yml"
expect_refused "in an action under docs/"
mutant_tree
mkdir -p "$mut/t/docs"
printf 'brew install make\n' > "$mut/t/docs/x.sh"
expect_refused "in a script under docs/"
mutant_tree
mkdir -p "$mut/t/docs"
printf 'brew install make\n' > "$mut/t/docs/real.yml"
ln -s ../../../docs/real.yml "$mut/t/.github/actions/x/link.yml"
rm "$mut/t/.github/actions/x/action.yml"
expect_refused "in an action symlinked into docs/"
mutant_tree
mkdir -p "$mut/t/docs/a/b" "$mut/t/doc/c"
printf 'brew install make\n' > "$mut/t/docs/a/b/note.md"
printf 'brew install make\n' > "$mut/t/doc/c/note.md"
if [ -n "$(brew_scan_tree "$mut/t")" ]; then
	echo "check-removed-deps: a nested prose file under doc/ or docs/ was not excluded"
	fail=1
fi

# The OpenGL renderers, the layer that ran OpenGL on Metal and the software
# renderer (TASK382, record 0020). In the build: their targets, switches, headers and settings. In what a
# player or a builder reads (the README, doc/, stuff/, the Makefile, the menus
# and the strings of the engine): the name of any graphics system this fork
# does not support. History (docs/, CHANGELOG), the tests that load an old
# configuration and src/backends/unix/main.c, which clears the variables that
# name such libraries, are not read. Some settings of the OpenGL 3.2 renderer
# live on under their names: Metal reads gl3_colorlight, and takes the others
# over once from an old configuration (VID_TakeOverGL3). Those names are taken
# out of a line before it is judged, and so are the library of the original
# game that the installation guide says to delete, the system's command
# sw_vers and the name that a virtual machine's GPU gives itself. The software
# renderer's own name is a plain word, soft. It is looked for in those texts and
# in the map of the tree (docs/README.md), and soft_kept has the places where it
# may stand: what the manual says of the renderers that are gone, the
# measurements in doc/100_renderpins.md, which are older than that, and one comment.
# Nor do the texts speak as if there were a choice between renderers: gl_choice has
# the wordings that were found when the last ones went, and is looked for in the
# manual alone (gl_texts), also where a line ends inside one. A library of the
# player's own (vid_renderer) is "another renderer" there, which is none of them.
gl_kept='vid_gl3_taken|gl3_(colorlight|particle_size|particle_square|particle_fade_factor|intensity_2D|intensity|usefbo)|[*]ref_soft[.]dll[*]|sw_vers|Apple Software Renderer'
gl_build='WITH_METAL_SHIM|REFGL[13]_|ref_gl[0-9]|<OpenGL/|glad/glad\.h|"gl3_[a-z]|"gl4_[a-z]|"vk_[a-z]|REFSOFT_|ref_soft|refresh/soft|VIDREF_SOFT|"sw_[a-z]|STATIC_RENDERER[[:space:]]*[:?]?='
gl_words='Vulkan|OpenGL|libGL([^a-z]|$)|GLES|ref_gl[0-9]|gl[34]_[a-z]|(^|[^a-z])vk_[a-z]|MGL_|ref_soft|[Ss]oftware,? ((and|or) ([a-z]+ )*[A-Za-z]+ )?[Rr]enderer|(^|[^a-z_])sw_([^a-zA-Z]|[a-z]|$)|STATIC_RENDERER[[:space:]]*[:?]?='
gl_soft='(^|[^[:alnum:]_-])soft([^[:alnum:]_-]|$)'
soft_kept='soft edge|original soft($| renderer)|`gl3` and `soft`, three|[(]soft registers few of them[)]|`gl1-metal` and `soft` in the measurements|[|] `soft` [|] `gl1-metal` [|]|records [(]soft[)] or 2 [(]gl1-metal|each of `soft` and `gl1-metal`|`soft` from (its own|the `gl1-metal`) trace [|] live `(soft|gl1-metal)`|from the `soft` trace|`soft` [(]6 runs each[)]'
gl_read='README.md doc stuff Makefile src/client/menu docs/README.md'
gl_texts='README.md doc docs/README.md'
# more renderers than one; what "the others" draw; one chosen in the menu; one that takes over; one for macOS only.
# A wording that is also right of something else counts with the word "renderer" in its sentence alone
gl_choice='([Ee]very|[Ee]ach|[Ww]hichever) renderer[^a-z]|([Aa]ll|[Oo]ther|[Oo]ld|[Tt]wo|[Tt]he|[Tt]heir|[Tt]hese|Metal) renderers|renderer (libraries|dylibs)'
gl_choice="$gl_choice|[Tt]he others draw"
gl_choice="$gl_choice|renderer, (video )?mode(,| and | or )|(mode|fullscreen|sync) (and|or) ((a|another) )?renderer"
gl_choice="$gl_choice|(mode|fullscreen|sync) (and|or) the renderer([^a-z ]| (items?|are|that|you)[^a-z])"
gl_choice="$gl_choice|renderer[^.]*another one runs|another one runs[^.]*renderer|back to another renderer|the next (one )?that loads"
gl_choice="$gl_choice|(default|primary) (renderer|engine) (on|for) macOS|primary engine"
gl_choice="$gl_choice|renderer[^.]*[Oo]n macOS it is the default|[Oo]n macOS it is the default[^.]*renderer"
gl_choice="$gl_choice|renderer[^.]*built on macOS only|built on macOS only[^.]*renderer"
# two sentences of the measurements in doc/100_renderpins.md; the renderer starts more than once; those that are gone
choice_kept='cross-renderer rows are two renderers on|hands the renderer the same calls whichever renderer is'
choice_kept="$choice_kept|([Ee]very|[Ee]ach) renderer (re)?start[^a-z]|[Tt]he renderers that (were|are) (removed|gone)"
# gl_scan DIR: as brew_scan_tree, one line per hit, and one per place without a file, in which git grep finds
# nothing and says nothing
gl_scan()
{
	(
		cd "$1"
		index=
		[ "$1" = . ] || index=--no-index
		for place in $gl_read .github src; do
			[ -n "$(find "$place" -type f 2>/dev/null | head -n 1)" ] || echo "$place is not there or empty: the scan read nothing in it"
		done
		for part in build words soft strings choice; do
			rc=0
			lines=$(case $part in
			(build) git grep $index -I -n -E "$gl_build" -- Makefile .github ':(glob)src/**/*.[chm]' ':(exclude)src/client/refresh/metal' 2>/dev/null ;;
			(words) git grep $index -I -n -E "$gl_words" -- $gl_read 2>/dev/null ;;
			(soft) git grep $index -I -n -E "$gl_soft" -- $gl_read 2>/dev/null ;;
			(strings) git grep $index -I -n -E "\"[^\"]*($gl_words)" -- ':(glob)src/**/*.[chm]' ':(exclude)src/backends/unix/main.c' 2>/dev/null ;;
			(choice) find $gl_texts -type f -exec env GL_ANY="$gl_choice" GL_KEPT="$choice_kept" awk '
				# a wording that begins in the line was, and may end in the next one, l
				function look(l,    w, fill) {
					w = was " " l
					while (match(w, ENVIRON["GL_KEPT"])) {
						fill = substr(w, RSTART, RLENGTH)
						gsub(/./, "_", fill)
						w = substr(w, 1, RSTART - 1) fill substr(w, RSTART + RLENGTH)
					}
					if (match(w, ENVIRON["GL_ANY"]) && RSTART <= length(was))
						print file ":" at ":" was " " l
				}
				FNR == 1 { if (file != "") look(""); file = FILENAME; was = "" }
				{ l = $0; sub(/^[[:space:]]+/, "", l); if (FNR > 1) look(l); was = l; at = FNR }
				END { look("") }' {} + 2>/dev/null || exit 2 ;;
			esac) || rc=$?
			kept=$gl_kept any="$gl_build|$gl_words"
			case $part in
			(soft) kept=$soft_kept any=$gl_soft ;;
			(choice) kept=$choice_kept any=$gl_choice ;;
			esac
			[ -z "$lines" ] || printf '%s\n' "$lines" | GL_KEPT="$kept" GL_ANY="$any" awk '
				{ l = $0; gsub(ENVIRON["GL_KEPT"], "", l) }
				l ~ ENVIRON["GL_ANY"]'
			if [ "$rc" -gt 1 ]; then
				echo "check-removed-deps: the $part scan did not run (status $rc)"
			fi
		done
	)
}
hits=$(gl_scan .)
if [ -n "$hits" ]; then
	echo "check-removed-deps: a renderer that was removed, the name of a graphics system this fork does not support, or a text that speaks of a choice between renderers:"
	echo "$hits" | sed 's/^/  /'
	fail=1
fi
gl_tree()
{
	rm -rf "$mut/g"
	mkdir -p "$mut/g/.github/workflows" "$mut/g/doc" "$mut/g/stuff" "$mut/g/src/client/menu" "$mut/g/src/common" "$mut/g/src/backends/unix" "$mut/g/docs"
	cp Makefile README.md "$mut/g/"
	cp doc/040_cvarlist.md doc/100_renderpins.md "$mut/g/doc/"
	cp docs/README.md "$mut/g/docs/"
	cp src/client/menu/videomenu.c src/client/menu/rtpreset.c "$mut/g/src/client/menu/"
	cp src/common/frame.c "$mut/g/src/common/"
	cp src/backends/unix/main.c "$mut/g/src/backends/unix/"
	: > "$mut/g/.github/workflows/x.yml"
	: > "$mut/g/stuff/x.txt"
}
# What is right passes, in one scan: the copied texts, a line of history, and the sentences below with a line end
# at every word
gl_tree
echo 'OpenGL and Vulkan, as they were, and `soft`' > "$mut/g/docs/history.md"
awk '{ for (b = 0; b < NF; b++) for (i = 1; i <= NF; i++) printf "%s%s", $i, (i == NF ? "\n\n" : i == b ? "\n  " : " ") }' \
	>> "$mut/g/doc/040_cvarlist.md" <<'EOF'
The command is refused while another one runs.
The backend uses VideoToolbox and is built on macOS only.
On macOS it is the default of `vid_highdpiaware`.
It changes the video mode and the renderer restarts once.
With the Metal renderer, mode `-1` is a size of your own.
The cvar is read at every renderer start.
The renderers that were removed start Metal.
EOF
right=$(gl_scan "$mut/g")
if [ -n "$right" ]; then
	echo "check-removed-deps: a tree without a mutant, or a sentence that is right, was refused:"
	printf '%s\n' "$right" | head -n 3
	fail=1
fi
# The mutants are planted together, an empty line before each, and one scan reads them all: each has to be found in
# its own file, at a line of its own. With a scan for each this check took 20 s of processor time, not 4, and the
# Stop hook of every session runs it. An @ is the end of a line.
gl_tree
awk -v tree="$mut/g/" -v planted="$mut/planted" '{
	bar = index($0, "|")
	where = substr($0, 1, bar - 1)
	line = substr($0, bar + 1)
	file = tree where
	if (!(where in last)) {
		last[where] = 0
		while ((getline got < file) > 0)
			last[where]++
		close(file)
	}
	n = split(line, part, "@")
	print "" >> file
	for (i = 1; i <= n; i++)
		print part[i] >> file
	print (where "|" (last[where] + 2) "|" (last[where] + 1 + n) "|" line) > planted
	last[where] += 1 + n
}' <<'EOF'
Makefile|ref_gl1:
Makefile|WITH_METAL_SHIM := no
Makefile|#  - Vulkan headers
Makefile|#  - libGL
.github/workflows/x.yml|      - run: make ref_gl3
src/common/frame.c|#include <OpenGL/gl3.h>
src/common/frame.c|static const char *x = "the OpenGL 3.2 renderer";
src/common/frame.c|	Cvar_Get("gl3_libgl", "", 0);
src/client/menu/videomenu.c|/* [Vulkan    ] */
README.md|* the OpenGL ES renderers
doc/040_cvarlist.md|* **gl4_intensity**: nothing
doc/040_cvarlist.md|* **gl3_libgl**: with `gl3_colorlight`, nothing
doc/040_cvarlist.md|* **vk_intensity**: nothing
stuff/x.txt|needs OpenGL 4.6
Makefile|ref_soft:
Makefile|REFSOFT_OBJS_ :=
Makefile|STATIC_RENDERER ?= soft
.github/workflows/x.yml|      - run: make -j4 client game ref_soft
src/common/frame.c|#include "../client/refresh/soft/header/local.h"
src/common/frame.c|	Cvar_Get("sw_waterwarp", "1", 0);
src/common/frame.c|static const char *x = "'soft' (the software renderer)";
src/client/menu/videomenu.c|	if (ref == VIDREF_SOFT)
README.md|* the software renderer, for old machines
doc/040_cvarlist.md|* **sw_gunzposition**: nothing
doc/040_cvarlist.md|`make STATIC_MODULES=1 STATIC_RENDERER=soft client`
stuff/x.txt|copy ref_soft.dylib
Makefile|#  - Renderer libraries (soft, metal)                    #
README.md|the renderers soft and metal
docs/README.md|| `src/client/refresh/` | Renderers built as separate modules: `soft`, `metal` |
docs/README.md|the software renderer
doc/040_cvarlist.md|  Set `vid_renderer` to `soft` for the old look.
doc/040_cvarlist.md|  like the original soft renderer, which `soft` still is
doc/100_renderpins.md|- `soft` draws no MD5, so it cannot record one.
doc/100_renderpins.md|scripts/pins.sh record soft world
src/client/menu/videomenu.c|/* not under soft */
stuff/x.txt|set vid_renderer soft
doc/040_cvarlist.md|  The software and the Metal renderer do not use it.
doc/040_cvarlist.md|  renderer cvars a replay may restore (`r_`, `sw_` or `vid_`)
doc/100_renderpins.md|cvars the live run had (`r_*`, `gl_*`, `sw_*`,
doc/040_cvarlist.md|  Every renderer takes a change without `vid_restart`.
doc/040_cvarlist.md|  configuration. Other@  renderers do not have it.
doc/040_cvarlist.md|the `ref_*.dylib` renderer libraries
doc/100_renderpins.md|The upscaler runs on the GPU, whichever renderer is@loaded.
doc/100_renderpins.md|the cubic lightmap filter (the others draw it as `world`)
doc/040_cvarlist.md|With another renderer, video mode or fullscreen chosen too, "apply" writes
doc/040_cvarlist.md|  shows the mode, vertical@  sync and renderer items greyed
doc/040_cvarlist.md|If the renderer cannot start@again, another one runs and a message says so.
doc/040_cvarlist.md|  instead of falling@  back to another renderer.
README.md|  On macOS it is the default@  renderer.
README.md|Metal@renderer as its primary engine.
docs/README.md|record frames per scenario, for all renderers
README.md|The native renderer is@built on macOS only.
README.md|It is built on macOS only,@as the renderer of the game.
doc/040_cvarlist.md|  Every renderer starts with it.
doc/040_cvarlist.md|  Asks before the mode or the renderer@  that you chose is kept.
doc/100_renderpins.md|The upscaler hands the renderer the same calls whichever renderer is loaded. Other@renderers do not have it.
doc/100_renderpins.md|The cross-renderer rows are two renderers on one device. Every@renderer has it.
doc/100_renderpins.md|The renderers that were removed drew it as the other@renderers do.
EOF
gl_scan "$mut/g" > "$mut/hits"
missed=$(awk '
	FILENAME == ARGV[1] { if (split($0, hit, ":") > 2) found[hit[1] ":" hit[2]] = 1; next }
	{
		split($0, m, "|")
		for (n = m[2] + 0; n <= m[3] + 0; n++)
			if ((m[1] ":" n) in found)
				next
		sub(/^[^|]*[|][^|]*[|][^|]*[|]/, "")
		print "check-removed-deps: mutant \047" $0 "\047 in " m[1] " was not refused"
	}' "$mut/hits" "$mut/planted")
if [ -n "$missed" ]; then
	printf '%s\n' "$missed"
	fail=1
fi
gl_mutants=$(($(wc -l < "$mut/planted")))
# a place that is gone or is empty is not a clean one: a tree without any of them, and one where each is empty
for how in gone empty; do
	rm -rf "$mut/g"
	mkdir "$mut/g"
	[ "$how" = gone ] || (cd "$mut/g" && mkdir -p $gl_read .github src)
	gl_scan "$mut/g" > "$mut/hits"
	for place in $gl_read .github src; do
		if ! grep -qxF "$place is not there or empty: the scan read nothing in it" "$mut/hits"; then
			echo "check-removed-deps: a tree whose $place is $how was not refused"
			fail=1
		fi
		gl_mutants=$((gl_mutants + 1))
	done
done
[ "$fail" -eq 0 ] && echo "check-removed-deps: ok ($gl_mutants renderer mutants refused)"
_ok=1
exit "$fail"
