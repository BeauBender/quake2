---
paths:
  - "scripts/**"
  - "tests/**"
  - ".githooks/**"
  - ".claude/hooks/**"
---

# Shell, hook, harness and test work: properties to show

Reviews of this repository keep finding the same defect classes. Each bullet
is a property the change must show, and the report names the evidence for it.

- **Isolated self-tests.** A self-test runs with the caller's git hook
  environment, global and system git config, `core.hooksPath`, commit signing
  and colour all neutralised, so it gives the same result in a hook, in CI and
  by hand. Show the isolation in the test's setup.
- **Physical paths.** A path check judges the physical path and refuses a
  symbolic link at every component written through, not only the last.
- **Every test has a mutant.** Show each new test failing against a mutant of
  the line it covers, and list the mutants in the report. A test that never
  failed has not been shown to test anything.
- **Measured numbers.** A number in a doc is measured over several runs and
  given as a range with the host load, or stated relative to the capture it
  came from. One run is not a figure.
- **No leaked secrets.** Output never prints a value the check exists to hide.
- **Fail closed.** A guard fails closed on a tool error (a missing tool, a
  non-zero exit, empty output) and cannot be switched off by a committed
  config or attribute file.
- **Fixed-size buffers.** A fixed-size buffer that receives a changed string
  is checked for the longest value it can now hold.
- **Untrusted tool output.** A check that judges a tool's output does not
  trust text an input file can make the tool print first (a file name, a
  commit message, a log line).
- **Dependencies recorded.** A new linked library or build tool gets its row
  in `docs/DEPENDENCIES.md`, and is not installed without the owner's approval.

The gate invariants `tests/check-pre-push-hook.sh` (the push hook) and
`tests/check-no-local-identity.sh` (no host or account name in anything
pushed) cover two of these classes for the hooks; a change to either keeps
its mutants.

## How this list grows

A review that finds a new class of defect adds it here, in the same pull
request or in a follow-up card, as one short bullet in the same form.
