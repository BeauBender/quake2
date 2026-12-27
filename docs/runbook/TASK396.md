# TASK396: one script checks the download on another Mac

Card: TASK396 (#1690). `scripts/check-mac-download.sh` is one file that runs alone. Its header says how a person starts it.

## What it needs

bash 3.2 and these programs: awk, basename, cat, cmp, codesign, cp, cut, date, diff, dirname, env, find, getconf, grep, hdiutil,
head, hostname, id, ioreg, ln, ls, mkdir, mktemp, mount, od, paste, plutil, rm, scutil, sed, shasum, sleep, sort, stat, sw_vers,
sysctl, tail, tr, uname, uniq and wc. Each is part of macOS itself: on macOS 27.3.1 `otool -L` shows `libxcselect` in none of
them, the library through which `git` and the other stand-ins open the window that installs the developer tools. `shasum` is a
Perl script, and that Perl is macOS's own. On an older macOS nobody looked.

The checksum is in the text of the release. The person gives it as the third argument.

## What each step rests on

| step | evidence |
|---|---|
| signature | `codesign --verify --deep --strict` on the copy. It says that nothing changed, not who signed |
| processor and macOS | `hw.optional.arm64`, and `LSMinimumSystemVersion` of the app |
| the app starts | its version line, "Initialized", exit 0, no error in its text |
| a map is drawn | two screenshots, before and after the player walks and turns. One pixel in 176 is read: at least 100 colours, no colour on half of them, and 30 % of them changed. The runs below had about 2,400 colours, 2 % and 99 % |
| a save loads | `viewpos` after the load, in a new process, is the place of the save, which is not the start of the map |
| settings survive | `sensitivity`, `crosshair` and the window's size, which the second start is not given |
| the second start | exit 0 in time, no `ERROR:`, `Error:` or crash in its text |
| demo | the engine's own line "688 frames, ... fps" for each of three plays of `demo1.dm2` with `timedemo 1` and `r_vsync 0`; the middle one is noted |
| your own files | names, modes, sizes and times of the player's folder, the app's preferences, saved windows and caches, and the game folder, before and after |

Each start has a time limit: 90 seconds, 240 for a demo, five minutes for the person's own two. Then the game gets SIGTERM by its
process id, and SIGKILL five seconds later. A wrong checksum is a FAIL and the rest still runs, as the card asks.

## The presets

No console command chose a graphics preset, only keys on the video page. So this change adds `vid_preset performance|balanced|quality`
(`VID_Preset_f`, `src/client/menu/videomenu.c`): it opens the page, moves the row and leaves. The look, the save and the restart
are the page's own (`gfxleave_vid_preset_is_the_pages_way`). Only the player may give it. An app without this command, such as an
image of TASK395, gets FAIL for the three demos.

Each demo starts in an empty home. The game folder is not given to the game: a temporary folder has links to `pak0.pak`, `pak1.pak`,
`pak2.pak` and `demos/demo1.dm2` alone, so no `config.cfg`, `autoexec.cfg` or `yq2.cfg` in the person's folder is read.

## What stays as it was

Listed before and after the runs below, in all of `~/Library` (three levels) and the user's cache folder:

- Nothing with the app's id was made in the real home. `HOME` and `CFFIXED_USER_HOME` name the temporary one.
- Metal keeps compiled shaders in the user's cache folder below the app's id, whatever `HOME` says. The script removes that folder
  when it was not there before. Tried with an app of another id: it came and was gone. One that was there stays, and may grow.
- macOS wrote its own lists, as it does when any app runs: Launch Services, Spaces, the menu bar and the cache of services. The
  script does not touch them, and its header says so.
- Opening an image writes attributes on its file. So a copy is opened.

## The mark of a download

An image that carries `com.apple.quarantine` gives it to every file that is copied out of it (tried). macOS may then refuse to
start the copy. The script does not touch the mark. When its copy has it, and the same app (the same CDHash) is in Applications,
where the person has opened it by the read-me, it runs a copy of that one. The report names which app ran.

**Not tried:** a start of a marked copy, and whether a copy of an app that was allowed starts without a question. If it does not,
the steps say "macOS did not let it start". This is the first thing to look at in the run on the second Mac.

## The report

Only the details and the game's last 20 lines can hold a name, and they all go through one function. It takes out, in any letter
case and as plain text: the account's name and full name (and each word of that), the three names of the Mac, the host name, the serial number and hardware
UUID, the home folder, and the paths that the person gave. A name of up to three letters goes only where it stands alone. What it
does not see: a letter outside ASCII in the other case, and a name that is none of these.

## Tests

`tests/check-mac-download.sh`, about 40 seconds, with a stand-in app and the real `hdiutil` and `codesign`. Its header has the
cases. The preset command: `tests/unit/test_gfx_saved.c` and `test_cmd_playeronly.c`.

## Run

On 2026-12-26, in a virtual machine with macOS 27.3.1 on an M6, whose GPU has no ray tracing, with a test image of this change and the full game's data,
`--automatic`, in a window: every automatic step PASS, in about 30 seconds. The three presets are the same look there, ray tracing off, with
medians between 2,300 and 3,800 frames a second in several runs. That is no benchmark: a play takes a third of a second.

Not shown: the questions with the real game, a controller, the full screen, a downloaded image, and any other Mac.
