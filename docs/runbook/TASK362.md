# TASK362: the lines that apply a tested helper are held by a check

## What was missing

FIX105, FIX262 and FIX421 each added a pure helper with a unit test that calls
the helper itself. The product's own call could be deleted with everything
green (architecture review of 2026-12-21, AR-3).

## The check

`tests/check-call-sites.sh` holds one table, a row per site: file, function,
fix, the preprocessor conditional the body may hold, and the text the body
must hold, with comments and white space removed from both. Its header says
what it refuses and what it does not catch. A new site is a new row; the
mutants of a row are made from it.

It reads source only: no compiler, no lock, under 10 s with its mutants on an
8-core host. `scripts/test.sh` runs it with the other checks, and CI runs it
in the `fast` group. It is not in the quick stage of `scripts/test.sh`.

## Each line undone by hand

Each block is a scratch copy of the four files with one product line undone or
moved, then `tests/check-call-sites.sh <copy>`. Each exited 1.

FIX105, the result of `S_VorbisWavinfo` ignored (the call stays, the refusal
goes):

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short)); (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX105, `if (!S_VorbisDecoded(info, read_frames))` replaced by `if (0)` (one
line per row of the function):

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body holds if (0) (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body holds if (0) (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX105, the `S_VorbisWavinfo` block moved below the `Z_Malloc` it bounds:

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisWavinfo(stb_vorbis_stream_length_in_samples(ogg2wav_file), ogg2wav_file->sample_rate, ogg2wav_file->channels, info)) { ... return; } final_buffer = Z_Malloc(info->samples * sizeof(short)); (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX105, the `S_VorbisDecoded` block moved below `*buffer = final_buffer;`:

```
check-call-sites: FIX105: src/client/sound/ogg.c: OGG_LoadAsWav: the body no longer holds: if (!S_VorbisDecoded(info, read_frames)) { ... return; } *buffer = final_buffer; (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX262, `CL_StartPrecache();` removed:

```
check-call-sites: FIX262: src/client/cl_main.c: CL_Precache_f: the body no longer holds: return; } CL_StartPrecache(); (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX421, `rm_safe_area_corners(w, h, &safe, corner);` removed:

```
check-call-sites: FIX421: src/client/refresh/metal/common/rm_safe_window.h: rm_safe_window: the body no longer holds: if (SDL_GetWindowSize(win, &w, &h) && rm_corner_insets(win, corner)) { rm_safe_area_corners(w, h, &safe, corner); r->x = safe.x; r->y = safe.y; r->w = safe.w; r->h = safe.h; (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

FIX421, the iOS condition around the menu's empty bar removed:

```
check-call-sites: FIX421: src/client/menu/qmenu.c: Menu_DrawStatusBar: the body no longer holds: #if !defined(__APPLE__) || !TARGET_OS_IOS else { Draw_Fill(0, VID_HEIGHT - 8 * scale, VID_WIDTH, 8 * scale, 0); } #endif (if the site still applies the helper, edit its row in tests/check-call-sites.sh)
```

## Each rule weakened by hand

Each line is a scratch copy of the check with one refusal rule weakened, run
whole. The first red line of its output is given; each exited 1. `#ifdef` and
`#ifndef` are refused by the `if` of the pattern, so their weakened copies
narrow that `if`.

| Rule weakened | First red line, after `check-call-sites: mutant ` |
| --- | --- |
| #else out | `#else was NOT refused` |
| #elif out | `#elif X was NOT refused` |
| #ifdef not matched | `#ifdef X was NOT refused` |
| #ifndef not matched | `#ifndef X was NOT refused` |
| #if out | `hashif0 was NOT refused` |
| defs > 1 line | `twice: wanted 'the function is defined 2 times'` |
| defs == 0 line | `gone: wanted 'the function is gone'` |
| false out | `corners-if-false: wanted 'the body holds if (false)'` |
| no-brace rule | `decoded-return-in-else was NOT refused` |
| missing-field rule | `missing-field: wanted 'a row is missing a field', got: accepted` |
| empty-table rule | `empty-table: wanted 'the table is empty', got: accepted` |
