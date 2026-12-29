# TASK402: one command checks and times the game on a Mac without a coding agent

Card: TASK402 (#1752). `scripts/mac-run.sh` and `scripts/mac-run-push.sh`; how to run them is in
[`doc/100_renderpins.md`](../../doc/100_renderpins.md), what they do in their headers, the self-test is
`tests/check-mac-run.sh`. A person starts it, walks away and hands on the numbers. So no number stands without its
conditions, no `PASS` without a result, and the names are taken out, but for the three things that the header of
`scripts/check-mac-download.sh` lists.

## Decided

| What | Why |
|---|---|
| The power is asked for before and after each look, and a look waits for the plug as long as there is time | the harness records Low Power Mode, but not the battery. A plug that is out and in again during one look is not seen |
| Low Power Mode is read from the line `lowpowermode` or `powermode` of `pmset -g`. With neither the summary says "not known", never "off" | it was `unknown` in all 66 files of the run on the M1 Max. `powermode` is most likely the name there, but no output of that Mac was seen |
| `PASS` for the better textures needs status 0, the game's own end line with `0 failed` and `4x with metalfx`, and no line that says it stopped | a part of the textures gives the cost of another set. A run that the player quits ends with status 0 too |
| The table is made from the harness's own files, for looks that are `PASS`. The files that are kept go through the rule for the names, what stands before a `=` does not | a name such as Ric or Max took the numbers or the chip's name away |
| The rule for the names is read out of `scripts/check-mac-download.sh` (`names` and `clean`) | that file must work alone, on a Mac without the repository, so it cannot read the rule from another one |
| No checksum goes to the check of the image: the step is `SKIPPED` and prints the sum | a sum that the script makes itself compares the file with itself |
| One run at a time: each writes its process id into its scratch folder, then looks at those of the others | no lock is left behind: a process that is gone, or is another program now, is no run |
| The harness's builds are in the scratch folder | a second run on the same commit builds the game again |

## Shown

- The real game, on the virtual Mac of the development host, a build of 2026-12-29 before this card: `upscale_textures 4
  metalfx quit` ended with status 0 and `2400 written, 0 skipped, 2 refused, 0 failed, 516560471 bytes, 4x with metalfx`,
  `import_md5` with `copied 614 files [...] refused 2, failed 0`. So refused files are not held against it.
- Ctrl-C typed in a pseudo-terminal, and twice more 0.1 and 0.2 s later, with stand-ins: at the builds, the check of the
  image, the textures, the third look, and the second look through `tee`. Status 130, a whole summary and no scratch
  folder each time; and once while it looks at the Mac.
- `tests/check-mac-download.sh` was red by chance with `m-attach: the mutant was not caught`. With an image that takes 25 s
  to open it was red (one run); now the second Ctrl-C waits up to 60 s for the open image, and one run with the same delay
  is green.

## Limits

- The run on an M1 Max ([#1751](https://github.com/BeauBender/quake2/issues/1751)) was made with commit 30dfe8d8b, before the
  better textures, the `fine-*` looks and the changes above. This version has not run on a real Mac yet.
- A name of digits only, such as `120`, can still take a number out of a file in `runs/`; the table keeps it.
