#!/bin/sh
# Invariant (FIX217): an incremental build rebuilds an object whose header
# changed, for the client, the server and the game module on every host. The
# Makefile adds -MMD to CFLAGS, each object's compile then writes its .d file,
# and -include reads it. On macOS the flag was once left out ("unsupported by
# the Clang shipped with OS X"), so an edit to a header rebuilt ref_metal but
# kept a stale vidrules.o.
#
# Every make runs in a scratch tree (FIX243): the Makefile, src, third_party
# and config.mk linked from this one, and no build/ or release/, so what is
# built or not built here changes no answer.
#
# For one client object (src/client/menu/vidrules.c), one server object
# (src/server/sv_main.c), one game object (src/game/g_main.c) and one ref_soft
# object (src/client/refresh/soft/sw_main.c), the compile command of the dry
# run must carry -MMD -MP, so its .d file is written and a deleted header
# cannot break the next make; and the Makefile must -include the .d files of
# the four object sets (a .d file nobody reads tracks nothing). Then the one
# thing built: vidrules.o, alone, in the scratch tree. `make -n` must not name
# its compile again, and `make -n -W <header>`, for a header vidrules.c
# includes, must. (`make -n -W <header> client` proved nothing: in a clean tree
# every object is named, and in a built one -W does not reach the sub-make.)
#
# Mutant: the Makefile with its `override CFLAGS += -MMD -MP` line removed, in
# the scratch tree, must fail both the flag check and the -W probe, so neither
# can pass without the flag doing the work.
set -u
cd "$(dirname "$0")/.." || exit 1

fail=0
ok() { printf 'ok   %s\n' "$1"; }
bad() { printf 'FAIL %s\n' "$1"; fail=1; }

T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
S=$T/tree
mkdir "$S" && ln -s "$PWD/Makefile" "$PWD/src" "$PWD/third_party" "$S" || exit 1
[ ! -f config.mk ] || ln -s "$PWD/config.mk" "$S" || exit 1

# make in the scratch tree with the Makefile $1 (a name in that tree)
mk() {
	f=$1
	shift
	make -C "$S" -f "$f" MAKE="make -f $f" "$@"
}

# The objects whose compile lines lack -MMD under the Makefile $1, one per
# word; empty when every one carries it.
missing() {
	for pair in client:src/client/menu/vidrules server:src/server/sv_main game:src/game/g_main ref_soft:src/client/refresh/soft/sw_main; do
		tgt=${pair%%:*}
		obj=${pair#*:}
		line=$(mk "$1" -n -B "$tgt" 2>&1 | grep -e "$obj\\.c" | grep -e ' -c ' | head -1)
		case $line in
		"") printf '%s(no-compile-line) ' "$obj" ;;
		*" -MMD"*" -MP"*) ;;
		*) printf '%s ' "$obj" ;;
		esac
	done
}

m=$(missing Makefile)
if [ -n "$m" ]; then
	bad "compiled without -MMD -MP: $m"
else
	ok "vidrules.o, sv_main.o, g_main.o and sw_main.o compile with -MMD -MP"
fi

for set in CLIENT SERVER GAME REFSOFT; do
	if grep -q "^-include \$(${set}_DEPS)" Makefile; then
		ok "-include \$(${set}_DEPS)"
	else
		bad "the Makefile does not -include \$(${set}_DEPS)"
	fi
done

hdr=src/client/menu/header/vidrules.h
# Compiles vidrules.o in the scratch tree with the Makefile $1, then prints
# "tracked" when -W on the header names its compile, "untracked" when it does
# not, else what went wrong.
probe() {
	rm -rf "${S:?}/build"
	if [ -z "$obj" ]; then
		echo "make -n names no compile of vidrules.o: $(tail -3 "$T/obj.err")"
	elif ! mk "$1" "$obj" > "$T/compile.log" 2>&1; then
		echo "vidrules.o did not compile: $(tail -3 "$T/compile.log")"
	elif mk "$1" -n "$obj" 2>&1 | grep -q 'vidrules\.c'; then
		echo "vidrules.o is out of date as soon as it is compiled"
	elif mk "$1" -n -W "$hdr" "$obj" 2>&1 | grep -q 'vidrules\.c'; then
		echo tracked
	else
		echo untracked
	fi
}

# the object's path, from its compile line (build/release, or build/debug)
obj=$(mk Makefile -n -B client 2> "$T/obj.err" | grep -e ' -c ' |
	sed -n 's/.* -o \([^ ]*menu\/vidrules\.o\).*/\1/p' | head -1)

if ! grep -q 'header/vidrules\.h' src/client/menu/vidrules.c; then
	bad "vidrules.c no longer includes header/vidrules.h"
else
	got=$(probe Makefile)
	case $got in
	tracked) ok "touching vidrules.h names vidrules.o" ;;
	untracked) bad "touching vidrules.h does not name vidrules.o" ;;
	*) bad "$got" ;;
	esac
fi

sed -e 's/^override CFLAGS += -MMD -MP$/override CFLAGS += -DNO_MMD_MUTANT/' Makefile > "$S/Makefile.mut"
if cmp -s Makefile "$S/Makefile.mut"; then
	bad "mutant: the Makefile has no 'override CFLAGS += -MMD -MP' line to remove"
else
	if [ -z "$(missing Makefile.mut)" ]; then
		bad "mutant: a Makefile without -MMD passed the flag check"
	else
		ok "mutant: a Makefile without -MMD fails the flag check"
	fi
	got=$(probe Makefile.mut)
	if [ "$got" = untracked ]; then
		ok "mutant: a Makefile without -MMD fails the -W probe"
	else
		bad "mutant: the -W probe of a Makefile without -MMD gave: $got"
	fi
fi

[ "$fail" -eq 0 ] && echo "check-build-deps: ok"
exit "$fail"
