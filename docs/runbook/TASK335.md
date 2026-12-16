# TASK335: Vulkan and OpenGL 4.6 leave the menus, slice A

The owner asked on 2026-12-13 (card #1273) that every menu setting apply without quitting the app, and that the
settings for renderers this fork does not have be removed. The card is split: this slice removes the two renderers
the fork does not build, upstream's OpenGL 4.6 (`gl4`) and Vulkan (`vk`), from the menus. The engine is unchanged.

## What was removed

- The renderer list of the video menu (`Renderer_FillRenderdef` in `src/client/menu/videomenu.c`) no longer has
  `[OpenGL 4.6]` and `[Vulkan    ]`; `MAXRENDERERS` is 4 (gl1, gl3, soft and, on Apple platforms, metal), and the
  menu's `renderer_type` and `CurrentRendererByCvar` lose `ref_gl4` and `ref_vk`.
- The rules (`src/client/menu/vidrules.c`, `header/vidrules.h`) lose `VIDREF_GL4` and `VIDREF_VK`, and with them the
  `gl4_*` and `vk_*` cvar names of the intensity, overbright and color light items. Color light is "OpenGL 3.2 only".
- Two items of the renderer page existed only for those renderers and are gone with their rules, their cvars'
  reads and their apply: "bloom" (`VIDITEM_BLOOM`, `r_bloom`, OpenGL 4.6 only) and "dynamic light"
  (`VIDITEM_DYNLIGHT`, `vk_dynamic`, greyed "Vulkan only" under every other renderer). The intensity slider's Vulkan
  range went too. Every other item serves gl1, gl3, soft or metal and stays.
- `doc/040_cvarlist.md`: `vid_gamma` names the OpenGL 3.2 renderer alone; `vid_renderer` says what an old `gl4` or
  `vk` does; the `gl4_*`/`vk_*` entry says nothing reads them. `tests/baselines/undocumented-cvars.txt` loses
  `gl4_colorlight`, `r_bloom` and `vk_dynamic`, as `tests/check-cvar-docs.sh` asked once nothing in `src` names
  them. `tests/baselines/upstream-names.txt` is upstream's frozen list and keeps its rows; the check asks nothing
  of it.

No module API, savegame field, network message or engine cvar registration changed; `VID_LoadRenderer` and the
fallback in `VID_CheckChanges` (`src/client/vid/vid.c`) are untouched.

## What an old configuration does now

A `config.cfg` with `vid_renderer vk` or `vid_renderer gl4`: in the default build no `ref_vk` or `ref_gl4` library
is found and `VID_CheckChanges` tries its order from `gl3` and writes the one that loads, as before. When the menu
still meets such a name (a static build, which never rewrites `vid_renderer`, or a name typed in the console), it
is unknown to the menu like any other: the renderer item opens on its last entry, `[Custom    ]` (on iOS the one
greyed entry, `metal`), never an index out of the list; the renderer's items are greyed with their reasons; apply
leaves `vid_renderer` as it was and writes none of the old renderers' cvars. The `gl4_*` and `vk_*` cvars of such a
file load as unused cvars.

The tests:

- `test_old_renderer_names` in `tests/menu/videomenu_test.c` (run by `tests/check-video-menu.sh`, desktop and iOS
  builds) opens the menu with `vk`, `gl4` and `mylib`, with every renderer library present. On main it failed 21
  checks: `vk` opened on index 3 of 7, `[Vulkan    ]`, with intensity and overbrights enabled, and the list offered
  both renderers and the bloom and dynamic light items. On main an unknown name already landed on `[Custom    ]`,
  in range; only the two old names were special. At this slice's head it passes.
- `vidrules_old_renderer_names_are_unknown` in `tests/unit/test_vidrules.c` (`make test TEST_ARGS=vidrules`):
  `vk`, `gl4` and `VK` are `VIDREF_UNKNOWN`, with the rules and cvars of an unknown name.

## Slice B: the audit table

[`docs/menus/AUDIT.md`](../menus/AUDIT.md) has one row for each of the 297 items the menu code builds (29 pages): its
cvar or command, the `file:function` that reads it, how it is applied today and what the card asks for. Where a
reader is not in this repository (the CTF, rogue and xatrix game modules) or was not found, the cell says "not
traced". `tests/check-menu-audit.sh` (in the `fast` CI group and run by the gate through `tests/ci-checks.txt`) reads the items from the
`Menu_AddItem` statements of `src/client/menu/*.c`, expands the loops over the key-binding, ray-tracing, tuning and
optimizer tables into one item per entry, and fails, naming the item, on an item with no row, a row with no item,
or two rows for one item. Shown failing on a new `Menu_AddItem` with no row (`s_options_menu/s_options_new_box`) and
on a deleted row (`s_rt_menu/rt_controls:sun floor`). No menu behaviour changed.

It fails closed where it could miss a new item:

- any mention of `Menu_AddItem` (outside its definition) that is not a statement `Menu_AddItem(&<page>, <item>);`
  alone on its line, a space before the parenthesis included;
- a second `Menu_AddItem` with the page and argument of one of the table loops or of the three helpers
  (`TuneAddAction`, `OptAddAction`, `OptAddField`), such as a second loop that adds `g` to `s_rt_menu`: its items
  would be read from the first one's table and need no row;
- a function, other than those three helpers, whose `Menu_AddItem` adds one of its own parameters: a new helper
  would be one row for every item it adds, so it has to be named in the check;
- a call of a known helper whose first argument is not a plain `&<identifier>`, and a row of `rt_controls` or
  `rt_tune` whose two strings do not follow its brace on the same line.

Each run ends with four self-tests on a copy of `src/client/menu` in a temporary directory, which must fail with
their messages: a second `Menu_AddItem(&s_opt_menu, a)`, a new helper `TuneAddSlider`, and a `Menu_AddItem` with a
space before its parenthesis, and a helper that casts its parameter with `(void*)`. The copies are made with
`cp -RL` and rewritten before the append, so a symlink never leads a write into the real sources, and the self-tests run
even when `MENU_AUDIT_SELFTEST` is set in the environment. The check, self-tests included, takes under a second. It still cannot see an item
added through another function, a helper that adds a local copy of its parameter, or whether the cells other than
the key are true.

What the table found, for the slices to come: besides `in_touch` (read at start), five settings show only after a
renderer restart that the item does not start: brightness under gl1 and Metal and "min. light level" say "apply
required" in the status bar alone, "color intensity" (gl1 and Metal) says nothing, and multisampling and the
presentation wait for "apply" or "apply (restart)". Several items behind "apply" are read each frame and could
apply at once (ui scale, vertical sync, aniso filtering, color light, the MetalFX, denoiser, water and AO lists,
colour space).

## Slices still to come

- `in_touch` switched at once, without quitting the app.
- One slice for each way of applying: at once, a renderer restart by itself, and "apply" only where a change can
  leave an unusable screen, with the old setting back unless confirmed; a change that could not be applied says why
  in the menu; `doc/040_cvarlist.md` says for each menu setting when it applies.
