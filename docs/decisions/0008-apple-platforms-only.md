# 0008. Apple platforms only

Status: decided by the owner, 2026-11-14.
Amended by [record 0018](0018-ci-once-per-change.md) (decision 2: Cppcheck is
the workflow `cppcheck.yml`, and a pull request runs no CodeQL; decision 3: a
push to `main` runs no CodeQL, which runs nightly only, and no macOS job when
pull requests passed the suite on what it brings).
Amended by [record 0020](0020-metal-only.md): the sentence "`ref_gl1`,
`ref_gl3` and `ref_soft` stay as references" no longer holds.

Number 0007 is the pull-request evidence record. The card that asked for
this record (TASK95) named the file 0007, which was already taken.

## Context

This fork targets Apple platforms. Metal is the primary renderer, and the
code is to run on macOS, iOS, iPadOS, tvOS and visionOS. Linux, the BSDs and
Windows have no Metal and are not targets. Once the conversion is done,
OpenGL may stay as a switch for comparison.

CI still carried the two Linux test builds inherited from upstream
(`linux_x86_64.yml`, `linux_aarch64.yml`). They compile none of the Metal
code. The workflows also triggered on pushes to `master`, a branch this
repository does not have, so nothing ran on `main` after a merge.

## Decision

1. Only Apple platforms are built and tested by this fork. Other platforms
   are unmaintained: nothing tests them or runs them. No CI job
   compiles the engine on Linux.
2. The two Linux test workflows are removed. A pull request runs the macOS
   test build (build, unit tests, coverage), CodeQL and Cppcheck.
   Cppcheck is a job of `codeql.yml`, on a free standard runner, and still
   uploads its SARIF to code scanning.
3. The remaining workflows trigger on pushes to `main`.
4. Review effort goes to Apple platform code and to the code shared with it.

## What this does not change

- No non-Apple source is removed: `src/backends/windows`, the Linux and BSD
  paths in the Makefile and the build instructions in `doc/` stay.
- `ref_gl1`, `ref_gl3` and `ref_soft` stay as references.
- iOS, tvOS and visionOS build targets are separate cards.

## Consequences

- No Linux unit tests, coverage or package run in CI. BSD and Windows are
  compiled nowhere.
- The CodeQL `c-cpp` job (`.github/workflows/macos.yml`, job `codeql`)
  runs on `macos-latest`, with no container and no package install. It builds
  `client server game ref_gl1 ref_gl3 ref_soft ref_metal`, then builds
  `ref_gl1` again with `WITH_METAL_SHIM=yes`, both with `METAL_SHADERS=no`, so
  both `ref_gl1` variants (the OpenGL one and the Metal shim one) and
  `ref_metal` are compiled and their C files analysed. The shaders are not
  compiled in CI: the hosted runner has Xcode but not the Metal shader
  compiler, and nothing is installed, so no `.metallib` is built. CodeQL does
  not analyse Objective-C, so the `.m` files are compiled but outside the
  analysis.
  The Linux-only preprocessor branches (`#if defined(__linux__)` and the
  non-Darwin arms) are no longer seen by the analysis; this is a stated loss.
  The vendored SDL3 under `third_party/SDL3` is now compiled inside the
  analysed build, so code scanning may report on it; those findings are
  upstream's code and are not acted on here.
  The `actions` entry of the job runs on `ubuntu-latest`.
- Cppcheck also runs on a Linux runner, because it analyses the source and
  does not build for that platform.

## Reversal

Restore the two workflow files from the history before this record and add
a record that names this one.
