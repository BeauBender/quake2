# TASK291: every top-level entry of scripts/ and tests/ is named in docs/README.md

Source: AR-13 of `docs/reviews/2026-11-26-window-140.md`. `docs/README.md` had no line for the
scripts and test directories the recent windows added, so a reader of the map could not find them.

## What changed

- **`tests/check-readme-map.sh`** refuses a top-level entry of `scripts/` or `tests/` that
  `docs/README.md` does not name. A file is named by its path (`scripts/ci-select.sh`); a
  directory by its path with the trailing slash (`scripts/upscale-report/`), so the directory is
  not covered by the script beside it that shares a prefix. An entry on the allow list
  `tests/baselines/doc-map-allow.txt` is skipped. The allow list has one line,
  `tests:check-*.sh`, with its reason: `tests/ci-map.txt` already lists every check with its group.
  A list line with no reason, a name with a slash, or a name that matches no entry (a gone entry)
  is refused.
- **`docs/README.md`** gains a row per missing entry, each written from the script's own header:
  the check runners, `card-acceptance.sh`, `dedupe-runbook-index.sh`, `prune-branches.sh`,
  `ios-device.sh`, `iqdrive.sh`, `rt-variations.sh` with `rt/`, `upscale-report.sh` with
  `upscale-report/`, the four `tests/ci-*.txt` files, and the `tests/` row now names every
  helper directory by its full path.
- The check is in `tests/ci-checks.txt` and the `fast` group of `tests/ci-map.txt`. It prints no
  skip line, so `tests/ci-skip-allow.txt` is unchanged.

## Self-cases

The default run ends with three cases on a scratch tree that mirrors the real entries as empty
files and directories, running the real check on it. Each is run twice: refused with its rule on,
accepted with the rule off (`DOCMAP_DISABLE=readme|stale`), so none passes without its rule.

| Case | Change to the scratch tree | Rule it proves |
|---|---|---|
| `unnamed-entry` | adds `scripts/brand-new-script.sh` | every entry is named |
| `removed-mention` | replaces the README mention of `scripts/setup.sh` | every entry is named |
| `stale-allow` | adds an allow line for `gone-script.sh` | an allow line for a gone entry is refused |

## Red first

Before the README rows the check refused the tree for 25 entries: 11 of `scripts/` (nine files, `rt/` and
`upscale-report/`) and 14 of `tests/` (the four `ci-*.txt` files, `baselines/`, `fixtures/`, `image/`,
`imgq/`, `lib/`, `menu/`, `metal/`, `refrecord/`, `supervise/` and `metalfx-report-helper.py`).
