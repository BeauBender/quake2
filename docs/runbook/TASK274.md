# A bounded mutation test for the MD5 parser (TASK274)

Card: TASK274 (#954). The security review of
[TASK268](TASK268.md) ran a 600,000-input mutation fuzzer once, outside the
repository. This card keeps a bounded, deterministic version in the unit suite.

## Change

One test, `md5_mutations`, in `tests/unit/test_md5.c` (tests only; `md5.c` and
`md5.h` are unchanged).

- **Seed and generator.** A fixed seed (`0x2f6e2b1`) and an inline xorshift32,
  so the sequence is the same on every libc (`rand()` is not used).
- **Inputs.** The file's valid mesh and animation texts, and the
  general-turns pair.
- **Mutations.** Each input gets 1 to 6 edits: a byte flip, an inserted token
  (edge integers, `1e39`, `nan`, `inf`, comment openers, quotes, braces,
  newlines), a deleted span, a truncation or a duplicated span. The result is
  copied into an exact-length heap buffer with no NUL after it.
- **Checks.** A refusal leaves its output zeroed with a NUL-terminated reason.
  An accepted mesh gives finite joints and, in bind pose, finite skinned
  positions and normals. A mutant mesh and a mutant animation that
  `MD5_CheckPair` matches (also each against the unmutated partner) give
  finite joints and finite skinned positions and normals in every frame
  (`isfinite` on each value).
- **Reach.** The run asserts that it accepted meshes, animations and pairs, so
  it cannot pass by refusing everything. At 100,000 iterations of each of the
  two families it parses 19,736 meshes and 19,736 animations and checks
  19,122 pairs. (The mesh and animation counts are equal because each
  accepted mutant also parses its unmutated partner.)

## Budget

100,000 iterations per family (200,000 mutant meshes and 200,000 mutant
animations): 0.18 s in the normal build, 1.9 s with `ASAN=1 UBSAN=1`.

## Properties shown

- **One byte past the buffer.** In a scratch change, never committed, the
  whitespace skip of `MD5_Next` read `p <= lex->end` instead of `p <
  lex->end`. The new test alone (`make ASAN=1 UBSAN=1 test
  TEST_ARGS=md5_mutations`, after deleting `md5.o`, `test_md5.o` and the
  binary) stopped with:

  `ERROR: AddressSanitizer: heap-buffer-overflow ... READ of size 1 ... #0 in MD5_Next md5.c:162 #1 MD5_ExpectEof md5.c:357 #2 MD5_ReadAnimation md5.c:1147 #3 MD5_ParseAnim ... #4 t_fz_check_anim test_md5.c:1485 #5 md5_mutations`
- **Suites.** `make test` and `make ASAN=1 UBSAN=1 test`: 626 tests, 0 failed.
- **Findings.** The fuzz case found no defect in `md5.c`.

## Round after main

Main brought in `MD5_ParseScale` (TASK270), which `md5_mutations` did not
call, so criterion 2 no longer held.

- **Tripwire.** `md5_mutation_covers_header` reads
  `src/client/refresh/files/md5.h` at run time (relative to the source root,
  the working directory of `make test` and of the scratch tree of
  `tests/check-unit-sanitizers.sh`, which copies `src/`) and compares each
  declared `MD5_Parse*` name with `t_fz_parsers`, the case's own table of
  mutated parsers. A declared parser the table lacks fails the test. Shown at
  the old head, it failed with `md5.h declares 1 MD5_Parse* function(s) that
  md5_mutations does not exercise (first: MD5_ParseScale)`. With a fake
  `MD5_ParseFoo` declaration added to the header (not committed) it failed the
  same way, naming `MD5_ParseFoo`.
- **Scale family.** `md5_mutations` now also makes 100,000 mutants of the
  md5scale text (one to six edits each, the same generator and fixed seed
  stream, run after the mesh and animation families) for the plain
  animation and feeds them to `MD5_ParseScale`. A refusal leaves the result
  zeroed with a NUL-terminated reason. An accepted scale has the animation's
  frame and joint counts and every value finite from 0 to `MD5_MAX_SCALE`.
  The run asserts it accepted some (4,467 of 100,000).
