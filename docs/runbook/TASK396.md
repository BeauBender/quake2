# TASK396: one script checks the download on another Mac

Card: TASK396 (#1690). `scripts/check-mac-download.sh` is one file that runs alone. Its header says how a person starts it.

## What it needs

bash 3.2 and these programs: awk, basename, cat, cmp, codesign, cp, cut, date, diff, dirname, env, find, grep, hdiutil,
head, hostname, id, ioreg, ln, ls, mkdir, mktemp, od, paste, plutil, rm, rmdir, scutil, sed, shasum, sleep, sort, stat, stty, sw_vers,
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
| your own files | names, modes, sizes and times of the player's folder, the app's preferences, saved windows and caches, and `baseq2` of the game folder, every level, before and after. One of them that is itself a link is looked at where it leads, a link further down is not. SKIPPED when one of them cannot be read |

Each start has a time limit: 90 seconds, 240 for a demo, five minutes for the person's own two. Then the game gets SIGTERM by its
process id, and SIGKILL five seconds later. A wrong checksum is a FAIL and the rest still runs, as the card asks.

## The presets

No console command chose a graphics preset, only keys on the video page. So this change adds `vid_preset performance|balanced|quality`
(`VID_Preset_f`, `src/client/menu/videomenu.c`): it opens the page, moves the row and leaves. The look, the save and the restart
are the page's own (`gfxleave_vid_preset_is_the_pages_way`), and with `ogg_pausewithgame 1` the music goes on as after Esc
(`menu_vid_preset_lets_the_music_go_on`). Only the player may give it. An app without this command, such as an
image of TASK395, gets FAIL for the three demos.

Each demo starts in an empty home. The game folder is not given to the game: a temporary folder has links to `pak0.pak`, `pak1.pak`,
`pak2.pak`, `demos/demo1.dm2` and `demos/q2demo1.dm2` alone, so no `config.cfg`, `autoexec.cfg` or `yq2.cfg` in the person's folder is read.

## What stays as it was

Listed before and after the runs below, in all of `~/Library` (three levels) and the user's cache folder:

- Nothing with the app's id was made in the real home. `HOME` and `CFFIXED_USER_HOME` name the temporary one.
- Metal keeps compiled shaders in the user's cache folder below the app's id, whatever `HOME` says. The script leaves them there,
  and says so. An earlier version removed that folder. For a moment its variable held the cache folder of all apps, and Ctrl-C
  in that moment removed the whole of it.
- macOS wrote its own lists, as it does when any app runs: Launch Services, Spaces, the menu bar and the cache of services. The
  script does not touch them, and its header says so.
- Opening an image writes attributes on its file. So a copy is opened.

## What it removes, and Ctrl-C

The script removes one folder, the one that its own `mktemp` made: `rm -rf "${work:?}"`, and before it `rmdir` of the empty folder
in it on which the image was open. `work` is set once and is `readonly`. The test reads the script for any other removal.

A signal ends the script through one clean-up:

- The first command of the signal's trap makes further signals harmless, before the exit trap starts. The clean-up runs in a
  shell of its own that ignores them, and so do the programs that it starts. This is the form of `scripts/release-mac-check.sh`.
- The image may still be opening when `hdiutil attach` was ended. So it is closed until `rmdir` of the folder below it works; in a
  folder that is gone nothing can be opened.
- The game may have started before the script had its process id. Then the clean-up takes `$!`.
- The report says "The check was stopped before its end."
- At "Press a key" bash 3.2 has switched the terminal's echo off, and leaves it so after Ctrl-C. The script keeps `stty -g` and
  puts it back in the clean-up, only when standard input is a terminal.
- When the output goes through a pipe to a program that has ended, the script stops as after Ctrl-C. The clean-up ignores
  SIGPIPE, so the folder goes and the report is written. bash 3.2 keeps a line that it could not write and puts it into the next
  file, so the clean-up first writes to nothing. If the program that starts the script already ignores SIGPIPE, which a normal
  Terminal does not do, the script does not stop there: it runs on, and lines of its own text can stand in the report. The folder
  goes then too.

At a terminal, what was typed before a question is thrown away and is not its answer.

The two lines that wait for the game and end it by force carry the mark `bounded-run: allowed`, because the script runs without
the repository's process supervisor. The wait for the game's own end needs none: it asks bash (`jobs -pr`). That does not work in
the clean-up, which is a shell of its own and does not know the job.

A path with a line end in it is refused at the start, because the filter for names works line by line.

## The mark of a download

An image that carries `com.apple.quarantine` gives it to every file that is copied out of it (tried). macOS may then refuse to
start the copy. The script does not touch the mark. When its copy has it, and the same app (the same CDHash) is in Applications,
where the person has opened it by the read-me, it runs a copy of that one. The report names which app ran.

**Not tried:** a start of a marked copy, and whether a copy of an app that was allowed starts without a question. If it does not,
the steps say "macOS did not let it start". This is the first thing to look at in the run on the second Mac.

## The report

Only the details and the game's last 20 lines can hold a name, and they all go through one function. It takes out, in any letter
case and as plain text: the account's name and full name (and each word of that), the three names of the Mac, the host name, the serial number and hardware
UUID, the home folder, and the paths of the image and the game folder, in full. A short path as it was typed, such as `quake2`, stays,
for it is a word of the game's text. Three things may stay, and the script's header names them: a part of the full name with one or
two letters; a name, or a part of the full name, of up to three letters where it touches another letter or digit ("m1" in "m1max");
and a name with a letter outside ASCII, where that letter is in the other case. It also does not see a name that is none of those
in the list above.

## Tests

`tests/check-mac-download.sh`, about 25 seconds, with a stand-in app and the real `hdiutil` and `codesign`. Its header has the
cases. The moments of Ctrl-C are held by copies of the script, or a stand-in `hdiutil`, that wait there until the signal was
sent. The terminal is a pseudo-terminal of Python's. It makes its images
with `hdiutil makehybrid`, and each of those commands has a limit of 60 seconds: `hdiutil create` stood still in macOS's `newfs_hfs` in two runs. The preset command: `tests/unit/test_gfx_saved.c`, `test_menu_saved.c` and `test_cmd_playeronly.c`.

## Run

On 2026-12-26, in a virtual machine with macOS 27.3.1 on an M6, whose GPU has no ray tracing, with a test image of this change and the full game's data,
`--automatic`, in a window: every automatic step PASS, in about 30 seconds. The three presets are the same look there, ray tracing off, with
medians between 2,300 and 3,800 frames a second in several runs. That is no benchmark: a play takes a third of a second.

Not shown: the questions with the real game, a controller, the full screen, a downloaded image, and any other Mac.
