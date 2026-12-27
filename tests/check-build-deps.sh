#!/bin/sh
# Invariant (FIX217): an incremental build rebuilds an object whose header
# changed, for the client, the server and the game module on every host. The
# Makefile adds -MMD to CFLAGS, each object's compile then writes its .d file,
# and -include reads it. On macOS the flag was once left out ("unsupported by
# the Clang shipped with OS X"), so an edit to a header rebuilt ref_metal but
# kept a stale vidrules.o.
#
# Every make runs in a scratch tree (FIX243): the Makefile, src, scripts,
# third_party and config.mk linked from this one, and no build/ or release/, so
# what is built or not built here changes no answer.
#
# For one client object (src/client/menu/vidrules.c), one server object
# (src/server/sv_main.c), one game object (src/game/g_main.c) and one ref_metal
# object (src/client/refresh/metal/rm_model.c), the compile command of the dry
# run must carry -MMD -MP, so its .d file is written and a deleted header
# cannot break the next make; and the Makefile must -include every *_DEPS
# variable it defines (a .d file nobody reads tracks nothing). Then the one
# thing built: vidrules.o, alone, in the scratch tree. `make -n` must not name
# its compile again, and `make -n -W <header>`, for a header vidrules.c
# includes, must. (`make -n -W <header> client` proved nothing: in a clean tree
# every object is named, and in a built one -W does not reach the sub-make.)
#
# The shaders of ref_metal.metallib (TASK263), on macOS: the dry run must
# compile every .metal file of src/client/refresh/metal with -MMD -MP, and
# rm_gbuf.air, built alone, is probed like vidrules.o with mtl_iq_math.h, a
# header no other .metal file includes. Its .d file must name no file outside
# the tree: the compiler adds its own module map, in the toolchain's mount
# point, and all shaders would be out of date once that path is gone. Without a
# Metal compiler a stand-in writes the object and the .d file, so
# the Makefile's part is proven there too; that the compiler names the header
# is not, and a line says so.
#
# Mutants, each a Makefile in the scratch tree: without its `override CFLAGS
# += -MMD -MP` line, or without the shaders' -MMD, it must fail both the flag
# check and the -W probe, so neither can pass without the flag doing the work;
# without the shaders' .d files in REFMETAL_DEPS it must fail the -W probe;
# without one of the -include lines (each in turn), or with the module map left
# in the .d file, it must fail the rule for that.
set -u
cd "$(dirname "$0")/.." || exit 1

fail=0
ok() { printf 'ok   %s\n' "$1"; }
bad() { printf 'FAIL %s\n' "$1"; fail=1; }

T=$(mktemp -d) || exit 1
_ok=0
trap '_rc=$?; rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
S=$T/tree
mkdir "$S" && ln -s "$PWD/Makefile" "$PWD/src" "$PWD/third_party" "$PWD/scripts" "$S" || exit 1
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
	for pair in client:src/client/menu/vidrules server:src/server/sv_main game:src/game/g_main ref_metal:src/client/refresh/metal/rm_model; do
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
	ok "vidrules.o, sv_main.o, g_main.o and rm_model.o compile with -MMD -MP"
fi

sets=$(sed -n 's/^\([A-Za-z0-9_]*_DEPS\)[[:space:]]*[:+?]*=.*/\1/p' Makefile)
# Whether the Makefile $1 includes the .d files of the variable $2
included() { grep -qxF -e "-include \$($2)" "$1"; }

[ -n "$sets" ] || bad "the Makefile defines no *_DEPS variable"
for set in $sets; do
	if included Makefile "$set"; then
		ok "-include \$($set)"
	else
		bad "the Makefile does not -include \$($set)"
	fi
	grep -vxF -e "-include \$($set)" Makefile > "$S/Makefile.mut"
	if included "$S/Makefile.mut" "$set"; then
		bad "mutant: a Makefile without -include \$($set) passed"
	else
		ok "mutant: a Makefile without -include \$($set) is found"
	fi
done

# Compiles the object $2 in the scratch tree with the Makefile $1, then prints
# "tracked" when -W on the header $4 names the compile of its source $3,
# "untracked" when it does not, else what went wrong.
probe() {
	rm -rf "${S:?}/build"
	if [ -z "$2" ]; then
		echo "make -n names no compile of $3: $(tail -3 "$T/obj.err")"
	elif ! mk "$1" "$2" > "$T/compile.log" 2>&1; then
		echo "$3 did not compile: $(tail -3 "$T/compile.log")"
	elif mk "$1" -n "$2" 2>&1 | grep -qF " $3"; then
		echo "$3 is out of date as soon as it is compiled"
	elif mk "$1" -n -W "$4" "$2" 2>&1 | grep -qF " $3"; then
		echo tracked
	else
		echo untracked
	fi
}

src=src/client/menu/vidrules.c
hdr=src/client/menu/header/vidrules.h
# the object's path, from its compile line (build/release, or build/debug)
obj=$(mk Makefile -n -B client 2> "$T/obj.err" | grep -e ' -c ' |
	sed -n 's/.* -o \([^ ]*menu\/vidrules\.o\).*/\1/p' | head -1)

if ! grep -q 'header/vidrules\.h' src/client/menu/vidrules.c; then
	bad "vidrules.c no longer includes header/vidrules.h"
else
	got=$(probe Makefile "$obj" "$src" "$hdr")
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
	got=$(probe Makefile.mut "$obj" "$src" "$hdr")
	if [ "$got" = untracked ]; then
		ok "mutant: a Makefile without -MMD fails the -W probe"
	else
		bad "mutant: the -W probe of a Makefile without -MMD gave: $got"
	fi
fi

# The shaders whose compile lines lack -MMD -MP under the Makefile $1, one per
# word; the dry run stays in shaders.n
metal_missing() {
	mk "$1" -n -B METAL_SHADERS=yes ref_metal > "$T/shaders.n" 2> "$T/obj.err"
	for f in src/client/refresh/metal/*.metal; do
		grep -F -e " -c $f " "$T/shaders.n" | grep -q -e ' -MMD -MP ' || printf '%s ' "$f"
	done
}
# In $T/bin: an xcrun that writes an empty object and, where -MF asks for it,
# the .d file that the Metal compiler writes for rm_gbuf.metal, cut short
standin() {
	mkdir "$T/bin" && cat > "$T/bin/xcrun" <<'END' && chmod +x "$T/bin/xcrun"
#!/bin/sh
o= d=
while [ $# -gt 0 ]; do
	case $1 in -o) o=$2 ;; -MF) d=$2 ;; esac
	shift
done
[ -z "$o" ] || : > "$o"
[ -z "$d" ] || printf '%s: \\\n  %s \\\n  %s\n' "$o" /mnt/module.modulemap \
	src/client/refresh/metal/common/mtl_iq_math.h > "$d"
END
}
# Whether the .d file of the object $1, just built, names files of the tree only
inside() { [ -s "$S/$1.d" ] && ! grep -q '^[[:space:]]*/' "$S/$1.d"; }

if [ "$(uname -s)" = Darwin ]; then
	src=src/client/refresh/metal/rm_gbuf.metal
	hdr=src/client/refresh/metal/common/mtl_iq_math.h
	m=$(metal_missing Makefile)
	if [ -n "$m" ]; then
		bad "compiled for ref_metal.metallib without -MMD -MP, or not at all: $m"
	else
		ok "every .metal file of ref_metal.metallib compiles with -MMD -MP"
	fi
	air=$(sed -n 's/.* -o \([^ ]*\/rm_gbuf\.air\).*/\1/p' "$T/shaders.n" | head -1)
	sed -e 's/ -MMD -MP -MF \$@\.d -c / -c /' -e '/\.modulemap/d' Makefile > "$S/Makefile.mut"
	if [ -z "$(metal_missing Makefile.mut)" ]; then
		bad "mutant: a Makefile without the shaders' -MMD passed the flag check"
	else
		ok "mutant: a Makefile without the shaders' -MMD fails the flag check"
	fi
	if ! xcrun -sdk macosx metal --version > /dev/null 2>&1; then
		echo "skip the Metal compiler's own .d file: no Metal compiler (xcrun metal), a stand-in writes it"
		standin || bad "the stand-in for the Metal compiler was not written"
		PATH=$T/bin:$PATH
	fi
	got=$(probe Makefile "$air" "$src" "$hdr")
	case $got in
	tracked) ok "touching mtl_iq_math.h names rm_gbuf.metal" ;;
	untracked) bad "touching mtl_iq_math.h does not name rm_gbuf.metal" ;;
	*) bad "$got" ;;
	esac
	if inside "$air"; then
		ok "rm_gbuf.air depends on files of the tree only"
	else
		bad "rm_gbuf.air.d is missing or names a file outside the tree"
	fi
	got=$(probe Makefile.mut "$air" "$src" "$hdr")
	if [ "$got" = untracked ]; then
		ok "mutant: a Makefile without the shaders' -MMD fails the -W probe"
	else
		bad "mutant: the -W probe of a Makefile without the shaders' -MMD gave: $got"
	fi
	sed -e '/^REFMETAL_DEPS=/s/ \$(REFMETAL_AIRS:=\.d)//' Makefile > "$S/Makefile.mut"
	got=$(probe Makefile.mut "$air" "$src" "$hdr")
	if [ "$got" = untracked ]; then
		ok "mutant: a Makefile that does not include the shaders' .d files fails the -W probe"
	else
		bad "mutant: the -W probe of a Makefile that does not include the shaders' .d files gave: $got"
	fi
	sed -e '/\.modulemap/d' Makefile > "$S/Makefile.mut"
	rm -rf "${S:?}/build"
	mk Makefile.mut "$air" > /dev/null 2>&1
	if [ -s "$S/$air.d" ] && ! grep -q '\.modulemap' "$S/$air.d"; then
		ok "the Metal compiler lists no module map, so there is none to take out"
	elif [ -s "$S/$air.d" ] && ! inside "$air"; then
		ok "mutant: a module map left in the .d file is found"
	else
		bad "mutant: a module map left in the .d file passed"
	fi
fi

[ "$fail" -eq 0 ] && echo "check-build-deps: ok"
_ok=1
exit "$fail"
