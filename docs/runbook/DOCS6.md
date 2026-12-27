# DOCS6: the first texts of the download answer what a newcomer asks

Card: DOCS6 (#1702). Texts only: README, the read-me of the disk image and the text of the release
(`scripts/release-mac.sh`), and `doc/020_installation.md`.

## What was checked

On 2026-12-27, with the app of an earlier test image, in a window, with a scratch home:

- The log is `baseq2/qconsole.log` in the settings folder, written with no switch. Each start writes it anew.
- The settings folder has `datadir.path`, `console_history.txt`, and in `baseq2` the settings (`config.cfg`), the log and the
  saved games (`save`).
- With that folder moved away, the next start did not know the folder with the game's files, and wrote a new log.
- The words of the menu were read in `src/client/menu/menu.c`: "mouse speed...", "WASD and mouse", "apply". The layout is
  written only by "apply".
- `unzip` was run on an archive made for this, with other bytes in front as in a self-extracting one: it warns of "extra bytes" and unpacks.
- [innoextract's page](https://constexpr.org/innoextract/) says that it has no finished program for macOS, and names MacPorts
  and Homebrew. Its manual has `--output-dir`.

## What was not

- The demo's own file, a GOG installer, innoextract and SteamCMD were not run. The guide says so at each.
- Valve's page on SteamCMD refuses automated readers. Its steps for macOS, and that `force_install_dir` comes before the login, are
  known from a search engine's extract of it. So the guide links to the page and does not repeat how to install it.
- The windows of the first start, and "Open Anyway", were not clicked.

## Where a thing is said

Whether the patch is needed stands only at the start of "The Full Version". How to choose another folder stands with the game's
data. `needs` in `scripts/release-mac.sh` is one text for the image and the release.

`tests/check-release-mac.sh` holds that the image's text names the settings folder, `qconsole.log` and `datadir.path`.
