# Repository map

Where things live, and where to start. `doc/` is the user documentation that
ships with releases; `docs/` (this directory) is for working on the code.

## Start here

- `CLAUDE.md` (also `AGENTS.md`): build commands, the gate, architecture,
  security boundaries and the working rules for agents.
- `scripts/setup.sh`: checks the toolchain and wires the commit and push hooks.
- `scripts/test.sh`: the gate. Every commit must pass it. It runs
  `tests/check-*.sh` through `scripts/gate-checks.sh`, `GATE_JOBS` at a time
  (default half the CPUs; `GATE_JOBS=1` runs them one after another), each
  check's log printed whole with its wall time, the quick checks' first and
  each group in the glob's order (self-test `tests/check-gate-parallel.sh`), then builds `q2ded` and the game module and
  ends with `make test`, the unit-test suite. The quick text checks run first
  and a red one stops the gate before the slow stage (`gate_quick`); of the
  slow harness self-tests it runs only those a changed path can affect, as a
  pull request's CI does (`tests/ci-map.txt`; `GATE_ALL=1` runs them all). Each run appends one
  line (wall time, outcome, selection, load) to `gate-times.jsonl` in the git
  common directory, outside the tracked tree; `scripts/gate-times.sh --since
  <time>` summarises it (`doc/085_unittests.md`).
- Platforms: only Apple platforms are built and tested; other platforms are
  unmaintained (`docs/decisions/0008-apple-platforms-only.md`). CI runs the
  macOS test build, CodeQL and Cppcheck. The full macOS suite runs once per
  landed change ([record 0018](decisions/0018-ci-once-per-change.md)): a pull
  request's invariants jobs wait until the merge gate passed its head, or 60
  minutes have passed (`.github/scripts/wait-gated.sh`; a change of texts only
  does not wait, and takes one short macOS job, `docs/runbook/PERF16.md`), and a push to `main`
  runs no macOS job when pull requests passed the suite on every change since the last commit
  whose push run passed, nor does a pull request whose tree and base an earlier
  run passed (`.github/scripts/ci-same-tree.sh`; both scripts tested by
  `tests/check-full-suite.sh`). CodeQL runs in the nightly run
  only, Cppcheck on every pull request and push. A newer
  push to a pull request cancels the older run (`docs/runbook/FIX66.md`).
  The harness group of the invariants (`invariants_macos (harness)`) is a
  job of its own: a pull request whose change selects no harness check
  skips it, so it takes no macOS runner, decided on an `ubuntu-latest`
  runner by `.github/scripts/harness-select.sh`; the nightly run always runs
  it, and so does a push to `main` that runs the suite.
- Card labels: `.github/workflows/card-close-labels.yml` runs when the owner
  closes an issue, by any route (the ship path, `gh issue close`, the web
  UI), and edits it only if it is still closed when the run starts. A card
  closed as completed, and not `state:promoted`, gets `state:done`; any
  closed card loses `state:backlog`, `state:staged`, `state:in-progress` and
  `state:review`; an issue with no `state:*` label is left alone. It has
  `issues: write` only, uses no action, and takes nothing from the event but
  the issue number and close reason. A close made with another workflow's
  `GITHUB_TOKEN` starts no workflow, so it is not covered.
  `tests/check-card-close-labels.sh` checks its shape with an allow-list
  lint and runs its whole run block against a stub `gh`, offline
  ([FIX108](runbook/FIX108.md)).

## Workflows (`.github/workflows/`)

| Workflow | What starts it | What it does |
|---|---|---|
| `card-acceptance-pr.yml` | A pull request that is opened, edited, pushed to or reopened | Red until every criterion of the card it closes has a verdict ([record 0015](decisions/0015-acceptance-verdicts.md)) |
| `card-acceptance.yml` | An issue that is closed | Reopens a card closed as completed that has a criterion without a verdict (record 0015) |
| `card-command.yml` | An issue that is opened or edited | Comments on an open card that needs hardware, one comment for each set of findings, when its criteria name no command, or one that is not on `main` (record 0015) |
| `card-close-labels.yml` | An issue that the owner closes | Sets the labels of a closed card (see "Card labels" above) |
| `ci-capacity-rerun.yml` | A finished run of `macos.yml` | Runs the failed jobs again when no hosted runner took them, at most 10 times ([PERF9](runbook/PERF9.md)) |
| `cppcheck.yml` | A pull request that is opened or pushed to, a push to `main` | Cppcheck |
| `macos.yml` | A pull request that is opened or pushed to, a push to `main`, and every night | Build, unit tests, coverage and invariants on macOS; CodeQL at night only ([record 0018](decisions/0018-ci-once-per-change.md)) |
| `prune-branches.yml` | Every Monday, and the owner by hand | Prints which remote branches have their work on `main`; deletes them only when the owner starts it by hand with `apply` set |

## Source (`src/`)

| Path | What it is |
|---|---|
| `src/common/` | Engine core shared by client and server: cvars, command buffer, filesystem, network channel and messages, collision BSP |
| `src/server/` | Server side of the engine, linked into `quake2` and `q2ded` |
| `src/client/` | Client: parsing server messages (`cl_parse.c`), downloads (`cl_download.c`), input, menus, sound, video |
| `src/client/refresh/` | The renderer, `metal`, built as a module of its own, and `files/` with the asset loaders behind it (`imgdecode.c`, the PNG, JPEG and TGA decoder over ImageIO, is also linked into the client) |
| `src/client/refresh/metal/` | `ref_metal`, the native Metal renderer, macOS only, built by `make` there (design and as-built record: `docs/plans/ref-metal-native.md`); the only renderer (record 0020); C with an Objective-C back end behind `header/rmb.h` (its `rmb_*.m` files call each other through `header/rmb_internal.h`), checked by `tests/check-ref-metal.sh` |
| `src/game/` | The game module: gameplay, monsters, weapons, savegames (`savegame/`) |
| `src/backends/` | OS specifics: `unix`, `windows`, `generic` |
| `src/win-wrapper/` | Windows launcher wrapper |

- To time anything (a frame rate, a frame time, GPU time): the timing protocol,
  defined in [`doc/100_renderpins.md`](../doc/100_renderpins.md#the-timing-protocol);
  `scripts/bench/bench.sh cases` lists what can be measured.

## Everything else

| Path | What it is |
|---|---|
| `doc/` | User documentation, numbered in reading order; cvars in `040_cvarlist.md`, commands in `050_commands.md` |
| `docs/plans/` | Plan anchors for multi-card work; cards cite them. The presentation modes of `ref_metal` (stock, enhanced, retro, RT-primary): [`docs/plans/presentation-modes.md`](plans/presentation-modes.md). HDR output on EDR displays (`r_hdr`): [`docs/plans/hdr-output.md`](plans/hdr-output.md). The settings optimizer (the player's ranked priorities and target; decision 0014), removed since: [`docs/plans/settings-optimizer.md`](plans/settings-optimizer.md). The light of *Ray traced* beside Quake II RTX: [`docs/plans/rtx-look.md`](plans/rtx-look.md) |
| `docs/runbook/` | What each card measured, one file per card (`<CARD>.md`). A card writes its results there and adds only its one line to [`docs/runbook/INDEX.md`](runbook/INDEX.md), which is merged by union; the shared runbook, `docs/plans/metal-port-harness.md`, keeps the method; see its [README](runbook/README.md) |
| `docs/decisions/` | Decision records: what was decided, why, and what it costs. The owner-decision rule (a reversible call's stated default applies after 72 hours unless the owner objects, the weekly digest of gated cards): [record 0019](decisions/0019-owner-decision-sla.md) |
| `docs/menus/` | The plan of the menus, page by page and slice by slice: [`docs/menus/STRUCTURE.md`](menus/STRUCTURE.md) (TASK384). The menu audit: [`docs/menus/AUDIT.md`](menus/AUDIT.md), each item of each menu page, its cvar, its reader and when it applies (TASK335), held to the menu code by `tests/check-menu-audit.sh` |
| `docs/audits/` | Audit write-ups: the [small vendored files](audits/small-vendored.md), the [asset-loader malformed-input audit](audits/asset-loaders.md) the [network message parser audit](audits/network-parsers.md) and the [ray-traced effects' GPU time](audits/rt-performance.md) (a skeleton until the TASK243 window) |
| `docs/analysis/` | Measured inventories of existing code that plans and cards cite |
| `docs/reviews/` | Architecture reviews over a window of merges (`/dev-loop:arch-review`), one file per review; each finding has a stable `AR-##` id that its card cites. The document lands with the next change or in a joined documentation change, and gets a pull request of its own only when it records a Blocker |
| `docs/DEPENDENCIES.md` | Every external library and vendored file, and its status |
| `third_party/SDL3/` | SDL 3 source, byte-identical to the upstream release tarball and verified against `MANIFEST.sha256` by `scripts/check-vendored.sh`; built on macOS by `third_party/sdl3.make`. Provenance and update procedure in its `README.md` |
| `scripts/ios-sim.sh` | The iOS simulator app on a throwaway device: `smoke` builds it with synthetic data and checks from the engine's log and frame that it reaches the console; see `doc/020_installation.md` |
| `scripts/ios-device.sh`, `.claude/skills/ios-deploy/` | The iPhone or iPad app: `deploy` builds, signs and installs it and copies the game data; `sign`, `install` and `launch` each do one step; the `ios-deploy` skill runs it; procedure in `doc/020_installation.md`, self-test `scripts/ios-device.sh --selftest` |
| `scripts/upscale-report.sh`, `scripts/upscale-report/` | Compares the `upscale_textures` backends (scale2x, MetalFX, VideoToolbox) on the Mac it runs on; procedure in `docs/runbook/TASK167.md`; offline self-test `tests/check-upscale-report.sh` |
| `scripts/ios/` | `smokepak.py`, the synthetic pak of the iOS smoke run (a palette, a console font with transparent glyphs and a console background, made from formulas) |
| `stuff/ios/` | `Info.plist.in`, `Info-tvos.plist.in` and `Info-visionos.plist.in`, the app bundles' templates for iPhone and iPad, Apple TV and Vision Pro, filled in by `make ios`; `profile-app/`, an empty app that `scripts/ios-device.sh deploy --renew-profile` builds so that Xcode makes the provisioning profile (never installed) |
| `stuff/macos/` | `Info.plist.in`, the template of the bundle `make macos-app` builds |
| `scripts/pins.sh`, `scripts/pins/` | The renderer pin harness: record frames per scenario, compare them, make and publish pull-request evidence (`evidence.py`); user page `doc/100_renderpins.md`, procedure in `docs/plans/metal-port-harness.md` |
| `scripts/bench/` | The bench harness: `bench.sh`, its one entry point (a host-wide lock for heavy work, granted by `scripts/lib/grant.c` for the resources a job declares ([record 0017](decisions/0017-declared-lock-needs.md)), the host token and build-inputs id, a per-host store of measured baselines outside the repository, drift and compare); `core/` names no game, `adapters/` and `cases/` do (the `null` ones are for the self-test `tests/check-bench.sh`); `presets.sh` times the graphics presets' cases in a row and prints their table (`docs/runbook/TASK354.md`); plan [`docs/plans/bench-harness.md`](plans/bench-harness.md), commands in `doc/085_unittests.md` |
| `scripts/lib/` | `bounded.py`, the bounded-run primitive of the Python scripts, a wrapper over the process supervisor `supervise.c`, which starts the command in a process group of its own and stops it TERM first, KILL after a grace (`docs/runbook/TASK225.md`); the guard and probe in `tests/check-bounded-run.sh`, see `docs/runbook/FIX186.md`. `outpath.py`, the one output-path refusal of the report tools. `ios-data.sh`, the one rule of which game data goes onto an iOS device or simulator (the `.pak` files and the `players`, `video` and `music` folders of `baseq2/`), sourced by `scripts/ios-sim.sh` and `scripts/ios-device.sh`. `supervise.c` and `supervise.sh`, the process supervisor, built on first use into a tool cache ([record 0016](decisions/0016-harness-supervision.md)). `grant.c` and `grant.sh`, the grant behind the bench lock, built the same way; self-test `tests/check-grant.sh`. `supervise_group.h`, the one rule by which both programs stop a command's process group ([TASK372](runbook/TASK372.md)). `gate-env.sh`, the one list of the variables that reach the gate's checks and builds ([FIX442](runbook/FIX442.md)). `rt-device.sh`, the question whether this Mac's GPU still answers and whether it traces rays, for the gate and `scripts/setup.sh` ([FIX438](runbook/FIX438.md), [TASK413](runbook/TASK413.md)). `gpu_ms.awk`, the one reader of the Metal renderer's `gpu_ms` lines ([TASK267](runbook/TASK267.md)) |
| `scripts/wide-claims.sh` | Lists the sentences with a universal word or a count that a change adds to `docs/runbook/` and `doc/`; run it on the final commit, before the review ([TASK378](runbook/TASK378.md)) |
| `scripts/supervise-ready.sh` | Says in one line, from the ledger to which the process supervisor adds a line for each run, whether it has earned its promotion; the gate prints it ([TASK232](runbook/TASK232.md)), self-test `tests/check-supervise-ready.sh` |
| `scripts/lane-checks.sh` | Runs the quick checks and the slow steps that a path rule names for the change, and names what it left out; run it before the review and the gate ([TASK397](runbook/TASK397.md)), self-test `tests/check-lane-checks.sh` |
| `scripts/mac-run.sh`, `scripts/mac-run-push.sh` | Checks the app and times it on a Mac without a coding agent, and sends the results to a private repository of the person (`doc/100_renderpins.md`, self-test `tests/check-mac-run.sh`) |
| `scripts/md5-starts.py` | Real starts of the game beside a copy of the re-release: which of them copy its models, and whether a later start takes longer for it; takes the screen for minutes ([TASK422](runbook/TASK422.md)) |
| `scripts/md5-models.py` | Makes `src/client/refresh/metal/header/rm_md5files.h`, the sizes and checksums of the models that the re-release's stand for, from a person's own game data, the demo and the patch ([FIX575](runbook/FIX575.md)) |
| `scripts/play-maps.sh` | Plays each map of the full game through a build, with a save and a load, and one game through the campaign; for the person who makes a release (`doc/070_packaging.md`, [TASK408](runbook/TASK408.md)), self-test `tests/check-play-maps.sh` |
| `scripts/metalfx-report.sh`, `scripts/metalfx-report/` | A local HTML report comparing the MetalFX scalers, frame generation and the denoiser on the Mac it runs on; never committed or uploaded; procedure in `docs/runbook/TASK114.md`, self-test `tests/check-metalfx-report.sh` |
| `scripts/release-mac.sh`, `scripts/release-mac-check.sh` | Makes the Mac download, a disk image, from a releasable commit, and refuses an image that a player must not get (`doc/070_packaging.md`, self-test `tests/check-release-mac.sh`) |
| `scripts/release-tag.sh` | The one way to make a release tag: refuses a commit that no nightly run verified in full (`doc/070_packaging.md`, self-test `tests/check-release-tag.sh`) |
| `tests/` | Repo invariants (`check-*.sh`), run by the gate and each runnable on its own; `baselines/` freezes the upstream gaps they tolerate, and the uses of wall time in the self-tests (`wallclock-selftests.txt`); `pins/` holds the C driver `check-pins-latch.sh` builds; `refrecord/` holds the record-format test `check-refrecord.sh` builds; `metal/` holds the `ref_metal` host test `check-ref-metal.sh` builds; `image/` holds the image decoder host test `check-image-decoder.sh` builds; `menu/` holds the video menu host test `check-video-menu.sh` builds |
| `tests/unit/` | The unit-test suite: hand-written runner (`test.h`, `main.c`), one `test_*.c` per area, the client stubs (`stub_client.c`, `stub_client_full.c`; `stub_client_cmds.c` includes `cl_console.c` and `cl_main.c` whole for `condump` and `record`, TASK301) that let `cl_download.c`, the message parser, handshake, entity, HUD and sound-frontend files link without SDL; built and run by `make test` (in the gate); see `doc/085_unittests.md` |
| `tests/pins/unit/` | Unit-test pins: committed expected outputs with a provenance header, rewritten by `make test UPDATE_PINS=1` (not the renderer frame pins of `scripts/pins.sh`) |
| `scripts/coverage.sh`, `scripts/coverage-floor` | Line coverage of the suite with the compiler's own tools, and the floors it must not drop below, nor pass by two points without raising them |
| `stuff/` | Maintainer tools: savegame table generators (`fngen/`, `mmgen/`), map entity fixes (`mapfixes/`), icons, the Dockerfile and the uncrustify style file (`misc/`) |
| `.claude/rules/harness-proofs.md` | What a change to `scripts/`, `tests/` or a hook has to show in its hand-back, each line with the find behind it (TASK78) |
| `.claude/` | Agent configuration: settings and hooks, path-scoped rules (`rules/`), skills (`skills/`), and `memory/`, a leftover location from older checkouts that is ignored and never committed (`tests/check-no-tracked-memory.sh` keeps it out of the index); agent memory lives outside the tree, see `CLAUDE.md` and [decision 0009](decisions/0009-no-shared-memory.md) |
| `.githooks/` | The commit hook (runs the identity and memory checks on every commit, refuses staged secrets) and the push hook (refuses a ref name, commit, tag, or a file or file name a pushed commit adds that carries the working machine's host name, user name or home path, under any ref name), wired by `scripts/setup.sh`; self-tests `tests/check-pre-commit-hook.sh` and `tests/check-pre-push-hook.sh`; see [decision 0005](decisions/0005-push-identity-hook.md) |
| `.github/` | CI workflows, the scripts they run (`scripts/`), the PR template, the `main` branch ruleset |
| `CHANGELOG` | Upstream release notes, updated per release |
