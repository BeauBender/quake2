# TASK305: cheap gate wins

From the read-only gate-time analysis of 2026-12-05 (a full local gate is about 47 minutes, up to 90 under load). Each change reorders work or drops an exact duplicate; none lowers what the gate proves.

## What changed

- **`gate_first`** in `scripts/test.sh` now starts `check-ios`, `check-ci-map`, `check-ci-parity` and `check-image-decoder-selftest` early, longest first. The timing comment above it holds the per-check wall seconds measured on this host's TASK299 full-gate run (a local log, not in the tree; a loaded 6-core host): metalfx-report 2221, bench 870, ref-metal 835, gate-parallel 661, ios 554, ci-map 523, identity-env 255, pins 237, ci-parity 169, image-decoder-selftest 86. Order only.
- **`mutants` lines** in `tests/ci-map.txt` for `check-gate-parallel` and `check-bench-entry` (TASK257 rubric item 3). Both checks read `CHECK_<NAME>_MUTANTS` on one line as `[ "${CHECK_<NAME>_MUTANTS:-}" = 0 ]` and, when it is 0, run every case and leave the mutants out. The gate sets it through the selector's mutants mode, as for the other four. `tests/check-ci-map.sh` holds both (`MUT_CHECKS`, `mutfiles`): every file their mutants change must match a `mutants` or `full` glob.
  - `check-gate-parallel` mutants edit `scripts/gate-checks.sh`, `scripts/test.sh`, `scripts/lib/supervise.c` and the self-test itself, and the cases read `scripts/bench/core/` and `tests/lib/`.
  - `check-bench-entry` mutants edit `scripts/test.sh`, `scripts/coverage.sh` and `scripts/pins.sh`, in a copy beside `coverage-check.sh`, `gate-checks.sh` and the real `scripts/bench/`.
  - Selector results: a `scripts/pins/*` change runs `check-bench-entry` with its mutants left out; `scripts/coverage.sh` runs `check-bench-entry` only, and `tests/lib/proc.sh` runs `check-gate-parallel` only, each with its mutants; a docs-only change runs neither.
- **One `check-pre-push-hook` run per gate.** The standalone run was clean, the one inside `check-identity-env` hostile (the check already unsets every `GIT_*` variable and uses a made-up HOME, so the hostile run is the stricter). `scripts/test.sh` now exports `GATE_PRE_PUSH_IN_IDENTITY_ENV=1`; `check-pre-push-hook` then passes at once when `tests/check-identity-env.sh` exists, and `check-identity-env` unsets the variable for its two runs. CI (which does not run identity-env) and a run by hand have it unset and run every case. Saves about 114 slot-seconds per gate.

## Merge-gate time box (no change made)

`MERGE_GATE_TIMEOUT` is read in the dev-loop plugin's `scripts/merge-gate.sh`, line 129 (`devloop_scrubbed_run "$wt" "${MERGE_GATE_TIMEOUT:-3600}" "$suite"`, documented at line 39), default 3600 s. `scripts/merge-queue.sh` calls `merge-gate.sh` (line 445) without setting it, and `.claude/dev-loop.json` has no key for it, so a 47 to 90 minute gate is cut off at 60 minutes unless the environment of the process that runs the queue exports `MERGE_GATE_TIMEOUT` (for example 6000). The repo-side options are an `env` entry in `.claude/settings.json` (a high-risk path, full review panel) or the operator's shell; the proper fix is a `dev-loop.json` knob in the plugin.

## Rework round 1: the skip handshake is guarded

`tests/check-identity-env.sh` now exports `GATE_PRE_PUSH_IN_IDENTITY_ENV=1` itself before its inner loop, so its own `env -u` is what lets `check-pre-push-hook` run its cases, and it fails if an inner run prints the skip line ("left to check-identity-env"). `scripts/ci-checks.sh` unsets the variable beside `MAKEFLAGS`. Proofs follow (scratch copies, never the tree).

check-identity-env has no mutant harness of its own, so the proof is by hand, on scratch clones of the rework head (each run alone, rc from the shell):

- Mutant 1, `-u GATE_PRE_PUSH_IN_IDENTITY_ENV` dropped from the inner `env` (tests/check-identity-env.sh): rc=1, `check-identity-env: FAIL: tests/check-pre-push-hook.sh skipped its cases (the gate's skip handshake reached the inner run)`.
- Mutant 2, the skip at the top of tests/check-pre-push-hook.sh made unconditional (`if [ -x tests/check-identity-env.sh ]`): rc=1, the same FAIL line.
- Spec I1, `.githooks/pre-push` broken (`exit 0` on line 2), check-identity-env run with `GATE_PRE_PUSH_IN_IDENTITY_ENV=1` in the environment: rc=1, and the inner check-pre-push-hook reports its cases failing, for example `check-pre-push-hook: FAIL: the host-name tool: host-missing: not refused` (also `host-empty`, `user-missing`, `user-empty`).
