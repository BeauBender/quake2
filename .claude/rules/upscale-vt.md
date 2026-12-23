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
out its fake cases and still ends ok. A head that skipped the suite has no
`fast` job: look at the run that its `full_suite_passed` names, and if the `fast`
job there passed on an even attempt, re-run that job until it passes on an odd
one. How to see the image of a pass:
[PERF15](../../docs/runbook/PERF15.md), "An even attempt proves less".
