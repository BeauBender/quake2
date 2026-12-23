# tests/lib/sanitize.sh -- the sanitizers' options of a check that builds and
# runs a program with -fsanitize= (FIX358). Sourced by the check.
#
# To name the frames of a report, the runtime starts "atos -p <pid>", which on
# a Mac with Developer mode off waits for ever: the check would hang at the
# first error. symbolize=0 leaves the names out (each frame has its file and
# offset). Every check builds with address,undefined, whose one runtime takes
# the word from ASAN_OPTIONS whatever UBSAN_OPTIONS says; a check that sets
# ASAN_OPTIONS for one command repeats it there. The engine and yq2test carry
# the same default themselves (src/backends/unix/system.c).
#
# On GitHub's macos-15 image the system's malloc cannot reserve its nano zone
# in a program built with the address sanitizer and says so on standard error,
# which a check that compares a program's whole output reads as the program's
# (tests/check-grant.sh, tostop-unrun). MallocNanoZone=0 turns the zone off;
# the sanitizer's allocator serves such a program anyway (FIX506).
#
# tests/check-sanitizer-options.sh holds every check to this.
ASAN_OPTIONS=symbolize=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}
UBSAN_OPTIONS=symbolize=0${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}
export ASAN_OPTIONS UBSAN_OPTIONS
export MallocNanoZone=0
