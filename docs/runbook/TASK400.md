# TASK400: a first start walks with W, A, S and D

The owner on the newest build: it "doesn't seem to use WASD keyboard controls, which feels off" (#1748). Since #1686 the game
has a folder of its own, so a first start finds no older settings, and the `default.cfg` of 1997 walks with the arrow keys.

## What happens

- **One line behind the files.** `Qcommon_LoadConfigs` (`src/common/frame.c`) puts `bind_wasd look` between `config.cfg` and
  `autoexec.cfg` when nothing is saved. That is `Qcommon_FirstStart`, as it was for the screen (TASK394): no `config.cfg` in the
  folder that the game writes, of the mod that starts or of the game, no `yq2.cfg`, no dedicated server.
- **The keys are not the screen's.** `+set r_mode`, `gl_mode` and `vid_fullscreen` still keep a first start out of full screen,
  and only the Mac app fills it (`Qcommon_FirstStartFillsScreen`). For the keys neither the platform nor the command line is asked.
- **`bind_wasd`** (`KeyPreset_BindWasd`, `src/client/input/keypreset.c`) applies the layout "WASD and mouse" by the layout's own
  plan, as the menu does, if the player walks with the keys of 1997 and no `yq2.cfg` is there. It is a command because a `wait`
  can hold the files back: a function called behind `Cbuf_Execute` would see half of them. It is player-only, as `bind_gamepad`.
- **"Walks with the keys of 1997"** is asked of the bindings, not of a file: of the keyboard and the mouse, the keys that walk,
  turn or look are those of the classic table, all of them and no other. `default.cfg` binds one more, MOUSE3 to `+forward`, which
  the table of TASK337 leaves out; it counts as 1997's. A key for jumping, crouching or running, or for a weapon, does not count,
  and neither does a line with several commands (`+forward; wave 1`): the whole text of a binding is compared.
- **Mouse look comes with the layout.** The old game's default was `freelook 0`, and it saved it. With the `config.cfg` that it
  left beside the game data, W, A, S and D would come with a mouse that walks. The word `look` sets `freelook` to 1 where the
  layout is given, and nowhere else: own walking keys, a `yq2.cfg`, an `autoexec.cfg` and `+set freelook 0` keep theirs. The
  menu's layouts bind keys only, as before. The rest of the mouse needs nothing. The `default.cfg` of the licensed data sets
  `sensitivity` 3, `m_pitch` and `m_yaw` 0.022, `m_side` 0.8, `m_forward` 1 and `lookstrafe` 0, which are today's defaults,
  and `lookspring`, which this engine does not read. A `config.cfg` with other values has them by choice: a negative `m_pitch`
  looks the other way round, and `lookstrafe` counts only while `+mlook` is held.
- **A mod in the first session.** The change runs the files again. Between the two the engine writes the old directory's
  `config.cfg`, and a mod with no `config.cfg` of its own reads that one, so the keys come along. The line is needed once
  more for a mod with a `config.cfg` of 1997 beside the game data, and for the way from the mod that started to a directory with nothing
  saved. It is added only while the player walks with exactly what the first start gave (`KeyPreset_WalksWasd`), and only where
  the new directory has nothing saved. The first change that finds other keys ends it for the rest of the session.
- **Why so, and not "unless 1997's keys are in force".** That would give the layout to somebody who chose "classic Quake II":
  in a mod with keys of its own, or with one key more, 1997's keys are not in force, the next mod reads the saved classic keys,
  and they pass for untouched ones. What is in force at one moment does not say what the files that come hold, so a choice counts
  from then on. Mouse look follows the same rule: once it was off at a change, the line has no `look` at a later one.
- **"reset to defaults"** has the same line behind `default.cfg` and `yq2.cfg`, and so turns mouse look on. Before, it left that
  as it was. Its help line says "controls as at a first start; asks first", 40 letters, which is the limit.

## Which keys a folder gives

Read with `bindlist` from the game itself, on macOS 27.3, in a window of 320x240, with the licensed game data.

| what is there at a first start | the keys |
|---|---|
| the paks alone, without a mod and with `xatrix`, `rogue` and `ctf` | W, A, S and D |
| a data folder whose `config.cfg` walks with W, A, S and D and with the arrow keys | that file's, as before |
| `stuff/yq2.cfg` | that file's, as before |
| a `config.cfg` with 1997's keys and `freelook "0"` | W, A, S and D, and `freelook` is 1, at the next start too |
| the same with a `yq2.cfg` that binds nothing | that `config.cfg`'s, and `freelook` is 0 |

The mission packs lose what the layout puts another command on, as in the menu: in `xatrix` W was "use trap", in `rogue` D was
"use double damage". The menu's "key bindings..." has neither; the console and the inventory reach both.

A change of the mod in the first session, in the game: `ctf` to `xatrix`, `ctf` to `rogue`, `xatrix` to `ctf`, `xatrix` to the
game without a mod, and from that to `ctf`. `bindlist` had the layout's keys behind each of the five.

W pressed for 60 input updates in `base1`, by the probe of a test build (`in_probe script`): the player went from 128 -319 to
5 -197, the way they look. With `exec default.cfg` in front, the same press moved nobody. A pin run (`pins_capture`) had
the bindings that the unchanged engine gives.

## Tests

| what | test |
|---|---|
| each start, and the start behind it | `config_first_start_walks_with_wasd` |
| what the player changes, 1997's keys chosen, mods in the first session, a server that names one, mouse look | `config_first_start_keys_are_the_players` |
| which bindings are 1997's, and which a first start's, key by key | `keypreset_walks_with_the_keys_of_1997` |
| the reset, with text of a server in the buffer and with a `wait` | `menu_reset_gives_the_keys_of_a_first_start`, `menu_reset_ends_as_a_new_start` |
| the command from a server, a level, an alias and a key of theirs | `menu_reset_step_is_refused_to_a_server` |
| the reset's text | `tests/menu/menurows.h`, in `tests/check-video-menu.sh` |

36 mutants, each with one condition taken out or moved, turn at least one of them red.

## Limits

- **A mod whose `default.cfg` has no `unbindall`.** That file's keys come over those that are there, as they always did. At a
  start none are there, and the player gets W, A, S and D. But the arrow keys do come back, and `a` looks up, when the player
  goes to such a mod from another one in the first session, and the game itself has saved nothing yet. The reset runs the same
  lines, so it does the same with such a mod (not run). `xatrix`, `rogue` and `ctf` are not of that kind, see above.
  An `unbindall` in front of the files would end this, but a server that fills the command buffer behind a `wait` could then
  keep the files out, and the player would have no keys at all.
- With `-portable` and the game data beside the program, the folder that the game writes and the one of the game data are the
  same, so a `config.cfg` of an older Quake II there counts as saved settings, as it does for the screen.
- **The arrow keys can come back in a mod, or in the game behind one,** after a choice of keys: the player binds one walking key
  more and goes to a mod with a `config.cfg` of 1997, or a mod with walking keys of its own starts and the player goes to the
  game. The player's choice was put before the layout here. With a `yq2.cfg` in the mod they come back too.
- Settings that only another mod has saved do not count: a start of the game itself is a first start then, also for somebody who
  chose "classic Quake II" in that mod. The mod's own keys stay.
- `config.cfg` is written at the end, at a change of the mod and at a disconnect. After a crash before any of these the next start
  is a first start again.
- The reset reads `default.cfg` and `yq2.cfg`, as before, and neither an `autoexec.cfg` nor a `config.cfg` beside the game data.
  With one of these a first start can have other keys than the reset gives.
- A `config.cfg` beside the game data that itself changes the game directory with `game` was not tried.
- A player with settings from an earlier build keeps the arrow keys. "WASD and mouse" or the reset gives them the others.
- Not run: an iPhone, an iPad, an Apple TV and a Vision Pro.
