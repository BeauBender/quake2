# TASK371: the lines that apply a fix of the last window are held by checks

## What was missing

Five product lines were each the only place that applied a tested fix, and
the checks that name the fix stayed green without them (architecture review
`docs/reviews/2026-12-23-window-6110bce3.md`, AR-2).

## The rows

`tests/check-call-sites.sh` has a row for each of: the renderer refusal of
`VID_LoadRenderer` with the library load after it (FIX435), the call of
`FS_ChooseGameData` (TASK361), the two writes of `vid_loaded_renderer`
(FIX432), and, found by reading the same ten merges, the console picture's
use of `Con_BackKeep43` (FIX432). The data folder row holds the call after
`FS_BuildGenericSearchPath`, and the console row holds the result up to its
use. The preset's `Cvar_SetByPlayer` in `GfxWrite` (FIX426) has no row:
`tests/unit/test_gfx_saved.c` already fails when it is `Cvar_Set`.

`VID_LoadRenderer` and `FS_InitFilesystem` hold more than one preprocessor
conditional, so a row's guard is now a `;`-separated list that the body
must hold all of, in order, and no other. Mutants cover a listed conditional
written once more and the last one gone.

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
happens. A plain case cannot turn red from a slow host, since the grant
never KILLs a sound lock shell. A mutant's run can: its wait is 60 s, and a
grant KILL later than that would leave the mutant not refused and the check
red.

A stop of the check while a case is open ends the command's group and the
lock run (`lk_end`, from the check's trap); the case `lock kill stopped`
sends TERM during the wait and wants end of file on what the case started.
