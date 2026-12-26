# Decision records

One file per decision, numbered in order: `NNNN-short-title.md`. Each says
what was decided, why, what it costs, and how to reverse it. A later
decision that changes an earlier one is a new record that names the old one;
records are not rewritten.

Decisions the loop has taken and wants the owner to be able to see and
redirect are tracked as INFORM cards (GitHub Issues). Nothing waits for
them (record 0004); one becomes a record here when it is settled.

| Record | Decision |
|---|---|
| [0001](0001-remove-optional-dependencies.md) | Remove optional external and vendored dependencies |
| [0002](0002-gnu-make-only.md) | GNU Make is the only build system |
| [0003](0003-no-local-identity.md) | Agent telemetry is not published to the remote |
| [0004](0004-no-human-tier.md) | No change waits for a person: the loop merges everything that passes review and the gates |
| [0005](0005-push-identity-hook.md) | Keep the working machine's identity out of what is published: a push hook and gate checks |
| [0006](0006-port-first.md) | Port first: review depth by path, stacked shim cards, parked non-port cards |
| [0007](0007-pr-evidence-frames.md) | Rendered frames and short clips may be published as pull-request evidence |
| [0008](0008-apple-platforms-only.md) | Apple platforms only: Linux test builds dropped, other platforms unmaintained |
| [0009](0009-no-shared-memory.md) | Agent memory is not synced through the repository: shared memory off (addendum: the tracked notes are removed, TASK103) |
| [0010](0010-imageio-decoder.md) | ImageIO decodes PNG, JPEG and TGA on Apple platforms; the vendored `stb_image` is removed (redirects INFORM2) |
| [0011](0011-metalfx-framework.md) | MetalFX is linked, weak, into `ref_metal` only, on Apple platforms, for the selectable scalers and frame generation |
| [0012](0012-metalfx-in-the-client.md) | MetalFX is also linked, weak, into the macOS client, used only by `upscale_textures <2\|4> metalfx` (extends 0011) |
| [0013](0013-videotoolbox-in-the-client.md) | VideoToolbox is linked, weak, into the macOS client, used only by `upscale_textures <2\|4> vt` (follows 0012) |
| [0014](0014-no-performance-gating.md) | No feature is gated on performance: capability only, no performance target as acceptance, no card needs an M1-class Mac (supersedes the RT7 apple7 target and RT-primary's apple9-only limit) |
| [0015](0015-acceptance-verdicts.md) | A card closes as completed only when every acceptance criterion has a verdict (met, moved to #N, dropped: reason), checked by a script; a card closed without them is reopened |
| [0016](0016-harness-supervision.md) | Harness process control lives in one native supervisor; the bench core supports bash 3.2 only, and the shell primitive is frozen while it is replaced (supersedes the "Language" line of the bench plan; a use of wall time in a self-test is counted in `tests/baselines/wallclock-selftests.txt`; FIX367 excepts a self-test's last clean-up) |
| [0017](0017-declared-lock-needs.md) | The heavy-job lock grants each job the resources it declares (timing, display, simulator, cpu, exclusive) as one atomic set, built on the native supervisor (amends 0016; proposed while INFORM21, #1043, is open; its mkdir bridge is the lock-safety exception to 0016's freeze, FIX324) |
| [0018](0018-ci-once-per-change.md) | CI runs the full macOS suite once per landed change: on the head the merge gate passed (or after a 60-minute wait), not again on `main` for changes that pull requests passed, nor on a new head whose tree and base already passed; a change of texts only gets the checks that read a text, in one macOS job; CodeQL runs nightly only, in the same run, and a release tag needs that run on its commit (amends 0008: in its decision 2 Cppcheck is its own workflow and a pull request runs no CodeQL, in its decision 3 a push to `main` runs no CodeQL) |
| [0019](0019-owner-decision-sla.md) | A reversible owner-gated call's stated default applies after 72 hours unless the owner objects (with exclusions); a weekly digest of gated cards; a waiting card carries `blocked:owner` (limits 0004: such a default is not applied before the 72 hours, and an excluded decision waits for the owner) |
| [0020](0020-metal-only.md) | Metal is the only renderer: the OpenGL renderers, the layer that ran OpenGL on Metal and the software renderer are removed (replaces the sentence of 0008 that keeps `ref_gl1`, `ref_gl3` and `ref_soft` as references) |
| [0021](0021-who-owns-a-line-and-a-setting.md) | Who owns a console line and a setting: ten rules, what a menu reads and writes, what a new kind of writer does, where the code differs today, and the slices and the check that bring it there (TASK379) |
