# scripts/lib/mutants-switch.sh -- the gate's mutants switch, in one place (TASK275).
#
# Sourced with `.` by scripts/test.sh and scripts/ci-checks.sh; never run. POSIX
# sh, dash safe, builtins and `tr` only. It defines two functions and runs
# nothing. Contract: docs/runbook/TASK257.md (the switch) and TASK275.md (this file).
#
#   mutants_scrub       unsets every CHECK_*_MUTANTS in the environment
#   mutants_var <check> prints the switch's name for a check file name
#
# A switch from the environment would leave a check's mutants out without the
# selection having chosen it; only the selection sets one (TASK257).

# The names come from the shell's own set, read through a here-document: no
# command is found on PATH. A line that is not one whole name of the shape
# CHECK_*_MUTANTS made of A-Z0-9_ is skipped, so a forged line inside another
# value (CHECK_A=B_MUTANTS=0 is a value of CHECK_A) and a lower-case name stay.
# POSIX: dash refuses bash's ${!CHECK_@} (TASK257 review round 1, N3).
mutants_scrub()
{
	while IFS= read -r mutants_sv; do
		mutants_sv=${mutants_sv%%=*}
		case $mutants_sv in
			CHECK_*_MUTANTS) ;;
			*) continue ;;
		esac
		case $mutants_sv in *[!A-Z0-9_]*) continue ;; esac
		unset "$mutants_sv"
	done << mutants_sv_end
$(set)
mutants_sv_end
	unset mutants_sv
	return 0
}

# mutants_var check-bench.sh prints CHECK_BENCH_MUTANTS (a path with a
# directory is refused: pass the file name). Fails, printing nothing, when the
# name is empty or the result is not made only of A-Z0-9_ (a slash, a dot, a
# space, any character tr leaves alone).
mutants_var()
{
	[ $# -eq 1 ] || return 1
	[ -n "$1" ] || return 1
	mutants_mv=$(printf '%s' "${1%.sh}" | tr 'abcdefghijklmnopqrstuvwxyz-' 'ABCDEFGHIJKLMNOPQRSTUVWXYZ_')_MUTANTS || return 1
	case $mutants_mv in *[!A-Z0-9_]*) unset mutants_mv; return 1 ;; esac
	printf '%s\n' "$mutants_mv"
	unset mutants_mv
	return 0
}
