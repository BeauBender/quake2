#!/bin/sh
# Invariant (FIX217): an incremental build rebuilds an object whose header
# changed, for the client, the server and the game module on every host. The
# Makefile adds -MMD to CFLAGS, each object's compile then writes its .d file,
# and -include reads it. On macOS the flag was once left out ("unsupported by
# the Clang shipped with OS X"), so an edit to a header rebuilt ref_metal but
# kept a stale vidrules.o.
#
# Builds nothing: every decision is read from `make -n` output. For one client
# object (src/client/menu/vidrules.c), one server object (src/server/sv_main.c)
# and one game object (src/game/g_main.c) and one ref_soft object
# (src/client/refresh/soft/sw_main.c), the compile command of the dry run
# must carry -MMD -MP, so its .d file is written and a deleted header
# cannot break the next make; the dry run uses -B, so it reads a compile line
# in a built tree as well as a fresh one; the Makefile must -include the
# .d files of the three object sets (a .d file nobody reads tracks nothing);
# and `make -n -W <header>`, for a header vidrules.c includes, must name the
# vidrules.o compile.
#
# TASK263: every *_DEPS set is -included (the list comes from the Makefile),
# and the ref_metal.metallib rule names every header its shaders reach.
#
# Mutant: the Makefile with its `override CFLAGS += -MMD -MP` line removed, in a
# scratch copy, must fail the flag check, so the check cannot pass without the
# flag doing the work.
set -u
cd "$(dirname "$0")/.." || exit 1

fail=0
ok() { printf 'ok   %s\n' "$1"; }
bad() { printf 'FAIL %s\n' "$1"; fail=1; }

# The objects whose compile lines lack -MMD under the Makefile $1, one per
# word; empty when every one carries it.
missing() {
	for pair in client:src/client/menu/vidrules server:src/server/sv_main game:src/game/g_main ref_soft:src/client/refresh/soft/sw_main; do
		tgt=${pair%%:*}
		obj=${pair#*:}
		line=$(make -n -B -f "$1" MAKE="make -f $1" "$tgt" 2>&1 | grep -e "$obj\\.c" | grep -e ' -c ' | head -1)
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

# Every *_DEPS set the Makefile defines is -included (TASK263): the list is
# read from the Makefile, so a new set is held to it without an edit here.
depsets() { sed -n 's/^\([A-Z0-9_]*_DEPS\)[[:space:]]*=.*/\1/p' "$1"; }
# The *_DEPS sets of the Makefile $1 that it does not -include, one per word.
notincluded() {
	for set in $(depsets "$1"); do
		grep -q "^-include \$(${set})\$" "$1" || printf '%s ' "$set"
	done
}
sets=$(depsets Makefile)
if [ -z "$sets" ]; then
	bad "the Makefile defines no *_DEPS set"
fi
for set in $sets; do
	case " $(notincluded Makefile) " in
	*" $set "*) bad "the Makefile does not -include \$(${set})" ;;
	*) ok "-include \$(${set})" ;;
	esac
done

# The metal shaders are not compiled with -MMD: the ref_metal.metallib rule
# lists its prerequisites by hand, so every file reachable by a quoted
# #include from a .metal file must be named in that rule (TASK263). Moving
# the shaders to -MMD would need one metal invocation per file with a depfile
# and the single metallib step reading them, a rewrite of the rule; the
# check is possible without it.
metal_rule() {
	awk '/^\$\(BINDIR\)\/ref_metal\.metallib : src\//{on=1} on{print; if ($0 !~ /\\$/) exit}' "$1"
}
# The files reachable from the .metal files of $1 (a directory), one per line.
metal_reach() {
	todo=$(ls "$1"/*.metal)
	seen=
	while [ -n "$todo" ]; do
		next=
		for f in $todo; do
			case " $seen " in *" $f "*) continue ;; esac
			seen="$seen $f"
			for inc in $(sed -n 's/^[[:space:]]*#[[:space:]]*include[[:space:]]*"\([^"]*\)".*/\1/p' "$f"); do
				next="$next $(dirname "$f")/$inc"
			done
		done
		todo=$next
	done
	for f in $seen; do echo "$f"; done
}
metal_missing() {
	rule=$(metal_rule "$1" | tr -d '\\' | tr -s ' \t' '\n\n')
	for f in $(metal_reach "${2:-src/client/refresh/metal}"); do
		echo "$rule" | grep -qx "$f" || printf '%s ' "$f"
	done
}
if [ -z "$(metal_rule Makefile)" ]; then
	bad "the Makefile has no ref_metal.metallib rule with prerequisites"
else
	mm=$(metal_missing Makefile)
	if [ -n "$mm" ]; then
		bad "ref_metal.metallib does not depend on: $mm"
	else
		ok "ref_metal.metallib depends on every .metal file and every header they include"
	fi
fi

hdr=src/client/menu/header/vidrules.h
if ! grep -q 'header/vidrules\.h' src/client/menu/vidrules.c; then
	bad "vidrules.c no longer includes header/vidrules.h"
elif make -n -W "$hdr" client 2>&1 | grep -q 'vidrules\.o'; then
	ok "touching vidrules.h names vidrules.o"
else
	bad "touching vidrules.h does not name vidrules.o"
fi

T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
sed -e 's/^override CFLAGS += -MMD -MP$/override CFLAGS += -DNO_MMD_MUTANT/' Makefile > "$T/Makefile.mut"
if cmp -s Makefile "$T/Makefile.mut"; then
	bad "mutant: the Makefile has no 'override CFLAGS += -MMD -MP' line to remove"
elif [ -z "$(missing "$T/Makefile.mut")" ]; then
	bad "mutant: a Makefile without -MMD passed the check"
else
	ok "mutant: a Makefile without -MMD is caught"
fi

# Mutants: each -include line deleted in turn, and one header dropped from the
# metallib prerequisites, must each fail their check.
for set in $sets; do
	grep -v "^-include \$(${set})\$" Makefile > "$T/Makefile.inc"
	if cmp -s Makefile "$T/Makefile.inc"; then
		bad "mutant: could not remove -include \$(${set})"
	else
		case " $(notincluded "$T/Makefile.inc") " in
		*" $set "*) ok "mutant: a Makefile without -include \$(${set}) is caught" ;;
		*) bad "mutant: a Makefile without -include \$(${set}) passed the check" ;;
		esac
	fi
done
sed -e '/^[[:space:]]*src\/client\/refresh\/metal\/common\/mtl_rtup_math\.h \\$/d' Makefile > "$T/Makefile.hdr"
if cmp -s Makefile "$T/Makefile.hdr"; then
	bad "mutant: the metallib rule has no mtl_rtup_math.h line to drop"
elif [ -z "$(metal_missing "$T/Makefile.hdr")" ]; then
	bad "mutant: a metallib rule without mtl_rtup_math.h passed the check"
else
	ok "mutant: a metallib rule without a header is caught"
fi

# Mutants for the include walk itself: a header reached only through a
# tab-indented #include, or through the "# include" spelling, and absent from
# the rule, must be reported (BSD sed does not read \t inside a bracket).
mkdir "$T/m"
printf 'x\n' > "$T/m/tab.h"
printf 'x\n' > "$T/m/sp.h"
printf '\t#include "tab.h"\n' > "$T/m/a.metal"
printf '# include "sp.h"\n' > "$T/m/b.metal"
printf '$(BINDIR)/ref_metal.metallib : src/x \\\n\t%s \\\n\t%s\n' "$T/m/a.metal" "$T/m/b.metal" > "$T/Makefile.walk"
walk=$(metal_missing "$T/Makefile.walk" "$T/m")
case " $walk " in
*" $T/m/tab.h "*) ok "mutant: a header behind a tab-indented #include is caught" ;;
*) bad "mutant: a header behind a tab-indented #include passed the check" ;;
esac
case " $walk " in
*" $T/m/sp.h "*) ok "mutant: a header behind '# include' is caught" ;;
*) bad "mutant: a header behind '# include' passed the check" ;;
esac

[ "$fail" -eq 0 ] && echo "check-build-deps: ok"
exit "$fail"
