---
paths:
  - "src/client/cl_upscale_vt.m"
  - "src/client/header/upscale_vt.h"
  - "src/client/header/upscale_half.h"
  - "tests/metal/upscale_vt_test.m"
  - "tests/check-upscale-vt.sh"
---

# The VideoToolbox backend: which CI pass counts

A pull request that changes a file of the list `paths:` above needs a pass of
`invariants_macos (fast)` on an odd attempt, which asks for `macos-latest`.
An even attempt asks for `macos-15`, where `tests/check-upscale-vt.sh` leaves
out its fake cases and still ends ok. A head whose macOS jobs the job
`same_tree` skipped has no pass of its own: the one in the run that its job
`full_suite_passed` names counts, by the same rule. How to see the image of a
pass: [PERF15](../../docs/runbook/PERF15.md), "An even attempt proves less".
