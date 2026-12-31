# TASK409: the Mac app's icon is a numeral II of two halves

Card: TASK409 (#1779). The drawing: `stuff/macos/icon.c`; how it gets into the app: [TASK394](TASK394.md).

## Why

The icon was an open suitcase. In the Dock and in a notification people did not see what it was. The owner of the project looked
at four drafts beside it on 2026-12-30, large and small, on a light and on a dark ground, and chose the numeral.

## Against the draft

The picture of 512 pixels differs from the chosen draft in 923 of its 262,144 pixels, all of them at the right ends of the
numeral. The draft's right half was 8 of 1024 units wider than its left one; here both halves have the same size. The seven
pictures in the `AppIcon.icns` of the built app are, pixel for pixel, those that the program writes.

## No picture of 32 pixels or less

Until now the icon had ten pictures, from 16 to 1024 pixels. Asked for the app's icon at 16, 18, 20, 24 and 32 pixels (`NSWorkspace`,
`iconForFile:`), macOS 27.3.1 gave the old icon, and the new one with ten pictures, made smaller and in a grey frame. At 36, 48
and 64 pixels there was no frame. A ground on whole pixels, a larger ground and one that fills the whole picture did not help.
Without the three pictures of 16 and 32 pixels the frame is gone, and the numeral is larger: the system scales another picture
down. `tests/check-macos-app.sh` fails when the icon of the app has not exactly seven pictures.

`iconutil` takes every picture in the directory, so a build beside an older one would put the three back. `make macos-app` removes
the old pictures first. Once seen, an icon stays in the system's memory for the same path: look at a copy of the app under another
name.

Not looked at: the icon on an older macOS, and in the Dock while the game runs.
