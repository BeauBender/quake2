# A leftover scratch scenario names itself in the pins error (TASK292)

`scripts/pins/rtvar.py` (the rt-variations tool) and the MetalFX report (`scripts/metalfx-report/mfx.py`)
write `rtvar-*.cfg` and `mfxr-*.cfg` scenarios into the tracked folder `scripts/pins/scenarios/` and remove
them afterwards. A killed run leaves one behind. Both patterns are git-ignored, so `git status` is clean and
the pins content check failed with only `scenario rtvar-x has no row in the Content table`.

## The change

`check_content` in `scripts/pins.sh`, when it refuses, lists each `rtvar-*.cfg` and `mfxr-*.cfg` in the
scenario folder and the line that clears it:

```
content: leftover scratch scenario <dir>/rtvar-x.cfg (a killed run left it); remove it with: rm '<dir>/rtvar-x.cfg'
```

A plain glob loop with an `[ -e ]` guard; nothing is deleted. The larger option of TASK238 item 11 (writing
scratch scenarios outside the tracked folder) is left alone: the naming was enough.

## The `mfxr-` prefix exists

`git grep -n "mfxr-"` finds it in `.gitignore:20`, `scripts/metalfx-report/mfx.py:1013` (writes
`mfxr-<scenario>-<tag>`) and `:1127`, so both halves are done.

## Test

`st_content_tags` in `scripts/pins.sh` (run by `scripts/pins.sh selftest content_tags`, no engine, no game
data) plants `rtvar-x.cfg` and `mfxr-x.cfg` in a scratch copy of the scenario folder and requires the error
to name the file and the `rm` line, the file to survive the check, and the tree to pass once they are gone.

- Red (before the fix): `FAIL: a leftover rtvar-x.cfg must be named with its rm line, got: content: scenario rtvar-x has no row in the Content table`
- Green: `ok   content_tags`
