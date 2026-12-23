# TASK371: five lines that apply a fix of the last window are held by a check

## What was missing

Five product lines were each the only place that applied a tested fix, and
the checks that name the fix stayed green without them (architecture review
`docs/reviews/2026-12-23-window-6110bce3.md`, AR-2).

## The rows

`tests/check-call-sites.sh` has a row for each of: the renderer refusal of
`VID_LoadRenderer` with the library load after it (FIX435), the call of
`FS_ChooseGameData` (TASK361), the two writes of `vid_loaded_renderer`
(FIX432), and, found by reading the same ten merges, the console picture's
use of `Con_BackKeep43` (FIX432) and the preset's `Cvar_SetByPlayer`
(FIX426).

`VID_LoadRenderer` and `FS_InitFilesystem` hold more than one preprocessor
conditional, so a row's guard is now a `;`-separated list, each entry taken
by at most one conditional of the body, in order. Two mutants cover this:
a listed conditional written once more, and the library load moved in front
of the refusal.

## The stop

`--self-stop` in `bench_lock_run` (`scripts/bench/core/lock.sh`) keeps the
grant from killing a lock shell that holds the lock for a command it could
not stop. The cases `lock kill sv` and `lock kill held` of
`tests/check-bounded-run.sh` KILL the supervisor, send TERM to the lock run
and then wait 16 s, past the grant's `--grace` of 11 s with
`BENCH_STOP_GRACE=1`. `held` gives the lock run a token that names a holder
file nobody holds, which is the way to its other call. Each call has a mutant
that drops the option.

The wait is on time, which the other cases avoid: the pass is that nothing
happens. On a host so slow that the grant's KILL comes more than 5 s late,
the mutant would not be refused; a sound tree cannot turn red from it.
