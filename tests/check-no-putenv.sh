#!/bin/sh
# Invariant (FIX413): no source file under src/ calls putenv(3). putenv keeps
# the pointer it is given, so a call with a stack buffer (cl_main.c's setenv
# command, FIX405; the sound backend's SDL_AUDIODRIVER, FIX407) leaves environ
# pointing into a dead frame; setenv(3) copies. Both are reachable by a
# server, through svc_stufftext and an archived cvar. Comments and string
# and character literals are blanked before the search, so a word in a
# message or a comment is not a call. Vendored code is not checked
# (stb_*.h, refresh/gl3/glad/, input/gyro.c; third_party/ is outside src/).
#
# The check then copies cl_main.c and sdl.c, puts the old putenv call into
# each copy, and requires the check to refuse it; the mutants are printed.
#
# Usage: tests/check-no-putenv.sh
set -u
cd "$(dirname "$0")/.."
export LC_ALL=C

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/noputenv.XXXXXX") || exit 1
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

# strip FILE: the file with comments and literal contents blanked, one output
# line per input line, each prefixed with its line number
strip() {
	awk '
	{
		line = $0; n = length(line); out = ""; i = 1
		while (i <= n) {
			c = substr(line, i, 1)
			if (incom) {
				if (substr(line, i, 2) == "*/") { incom = 0; i += 2 } else { i++ }
			} else if (c == "\"" || c == "\047") {
				q = c; out = out c; i++
				while (i <= n) {
					d = substr(line, i, 1)
					if (d == "\\") { i += 2; continue }
					i++
					if (d == q) { out = out q; break }
				}
			} else if (substr(line, i, 2) == "//") {
				i = n + 1
			} else if (substr(line, i, 2) == "/*") {
				out = out " "; incom = 1; i += 2
			} else {
				out = out c; i++
			}
		}
		print NR ": " out
	}' "$1"
}

# check FILE LABEL: prints a line per putenv call, returns 1 if any
check() {
	hits=$(strip "$1" | grep -E '(^|[^A-Za-z0-9_])putenv[[:space:]]*\(')
	if [ -n "$hits" ]; then
		printf '%s\n' "$hits" | while IFS= read -r l; do
			echo "check-no-putenv: $2:${l%%:*}: putenv() keeps its pointer; use setenv(name, value, 1)"
		done
		return 1
	fi
	return 0
}

fail=0
count=0
for f in $(find src -type f \( -name '*.c' -o -name '*.h' -o -name '*.m' -o -name '*.mm' \) \
	! -name 'stb_*.h' ! -path 'src/client/refresh/gl3/glad/*' ! -path 'src/client/input/gyro.c' | sort); do
	count=$((count + 1))
	check "$f" "$f" || fail=1
done

m=0
mutant() { # name, file, sed script: the copy must be refused
	m=$((m + 1))
	cp "$2" "${tmpd:?}/mut.c"
	sed -i.bak -e "$3" "${tmpd:?}/mut.c"
	if cmp -s "$2" "${tmpd:?}/mut.c"; then
		echo "check-no-putenv: mutant $1 did not change the file"
		fail=1
	elif check "${tmpd:?}/mut.c" mutant >/dev/null; then
		echo "check-no-putenv: mutant $1 was NOT refused"
		fail=1
	fi
}

mutant cl-main-putenv src/client/cl_main.c 's/setenv(Cmd_Argv(1), value, 1)/putenv(value)/'
mutant sdl-putenv src/client/sound/sdl.c 's/if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,/if (putenv(reqdriver) \&\& !SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,/'
mutant spaced-putenv src/client/cl_main.c 's/setenv(Cmd_Argv(1), value, 1)/putenv (value)/'

if [ "$fail" != 0 ]; then
	exit 1
fi
echo "check-no-putenv: ok, $count files, $m mutants refused"
