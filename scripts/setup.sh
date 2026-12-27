#!/bin/sh
# One-time setup for a fresh checkout. Checks the toolchain the gate and the
# client need and wires the commit and push hooks in .githooks/. It installs nothing:
# a missing tool is reported with the command that would install it.
#
# Usage: scripts/setup.sh            (re-running it is harmless)
set -eu
cd "$(dirname "$0")/.."

missing=0
have() { command -v "$1" >/dev/null 2>&1; }
need() { # $1 = tool, $2 = why, $3 = install hint
	if have "$1"; then
		echo "setup: ok   $1"
	else
		echo "setup: miss $1 -- $2 (install: $3)"
		missing=1
	fi
}

need cc "the gate builds q2ded and the game module" "Xcode command line tools, or build-essential"
need make "GNU Make is the only build" "Xcode command line tools, or build-essential"
need git "worktrees and the commit hook" "your package manager"
need gh "cards are GitHub Issues; work lands through pull requests" "install gh from cli.github.com"

# The client and renderers need SDL3; the gate
# does not. On macOS it is built from the vendored
# source in third_party/SDL3, so nothing is needed.
if [ "$(uname -s)" = Darwin ]; then
	echo "setup: ok   SDL3 (vendored in third_party/SDL3, built by make)"
elif have sdl3-config || { have pkg-config && pkg-config --exists sdl3; } ||
	[ -d /usr/include/SDL3 ]; then
	echo "setup: ok   SDL3"
else
	echo "setup: miss SDL3 -- only the client and renderers need it; the gate does not (install: apt install libsdl3-dev, or your package manager's sdl3)"
fi

# make compiles the shaders of the Metal renderer on every Mac (TASK382), and
# where the GPU traces rays the gate is red without the Metal compiler
# (FIX438), so the GPU is asked as the gate asks it; a helper that cannot be
# sourced ends only its own subshell and leaves that half out. One kernel is
# compiled: "xcrun -f metal" names a path also when the toolchain, a download
# of its own, is missing. On any other system nothing is said, and the status
# never changes. xcode-select comes first: without the developer tools
# cc would open a window that offers to install them.
if [ "$(uname -s)" = Darwin ] && xcode-select -p > /dev/null 2>&1 && d=$(mktemp -d "${TMPDIR:-/tmp}/setup.XXXXXX" 2> /dev/null); then
	(
		_ok=0
		trap '_rc=$?; rm -rf "${d:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
		who="make needs it for the shaders of the Metal renderer"
		if (. scripts/lib/rt-device.sh && rt_ask "$d" && [ -n "$rt_need" ]) > /dev/null 2>&1; then
			who="the gate needs it, as this Mac's GPU traces rays, and $who"
		fi
		if echo 'kernel void setup_probe() {}' > "$d/k.metal"; then
			if xcrun -sdk macosx metal -c "$d/k.metal" -o "$d/k.air" > /dev/null 2>&1; then
				echo "setup: ok   the Metal compiler ($who)"
			else
				echo "setup: miss the Metal compiler -- $who (make METAL_SHADERS=no builds without it, and the Metal renderer then does not start); the owner installs it (Xcode, then: xcodebuild -downloadComponent MetalToolchain)"
			fi
		fi
		_ok=1
	) || :
fi

# Wire .githooks/ unless the checkout already uses another hooks path or
# has its own hooks in .git/hooks that a hooksPath would silently disable.
current=$(git config --get core.hooksPath || true)
if [ "$current" = ".githooks" ]; then
	echo "setup: ok   core.hooksPath=.githooks"
elif [ -n "$current" ]; then
	echo "setup: skip core.hooksPath is already '$current'; leaving it"
elif ls "$(git rev-parse --git-common-dir)/hooks" 2>/dev/null | grep -qv '\.sample$'; then
	echo "setup: skip .git/hooks has its own hooks; setting core.hooksPath would disable them"
else
	git config core.hooksPath .githooks
	echo "setup: set  core.hooksPath=.githooks (undo: git config --unset core.hooksPath)"
fi

exit "$missing"
