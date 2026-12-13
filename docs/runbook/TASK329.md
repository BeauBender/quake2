# TASK329: one command puts the game and its data on a connected iPhone or iPad

Card: TASK329 (#1266). The command is `scripts/ios-device.sh deploy`; how a person uses it is in
`doc/020_installation.md`, "Build, sign, install and copy the data in one command". The skill
`.claude/skills/ios-deploy/` names the command and holds no logic.

## What an ended codesign leaves

Measured on a scratch bundle with a 300 MB executable, signed ad hoc and ended at several moments:

| Ended by | Left in the bundle | The next signing |
| --- | --- | --- |
| `TERM` | `_CodeSignature/` | verifies |
| `INT` or `KILL`, while the executable is written | `_CodeSignature/` and `quake2.cstemp` | exits 0, then `codesign --verify` fails: "a sealed resource is missing or invalid", "file missing: quake2.cstemp" |

`quake2.cstemp` is codesign's copy of the executable. The next codesign seals it as a resource of the bundle, then writes
its own copy over it and renames that to `quake2`, so the sealed file is gone. The third signing finds no such file and
works, which is what was seen by hand. `sign` removes `quake2.cstemp`, and no other file of that kind, before it signs and
when it ends without a signature. That the codesign which waited on the prompt was ended by `KILL`, after the grace, is an
inference: the signing with a real identity was not repeated.

## Decisions

- **The prompt.** `BENCH_BOUNDED_UNTIL` of `bench_bounded` names a test that is run at each poll, about once a second. The
  test used here never ends the command; its third run prints the line. No supervision code was added (record 0016).
- **Values.** `config.mk` serves as the untracked file: git ignores it, and `make` takes `IOS_BUNDLE_ID` from it, so a
  build by hand has the same identifier. The script reads a plain `NAME = value` line and no make text. An
  `IOS_BUNDLE_ID` there holds for the simulator's build of that checkout too.
- **Devices.** The list is read from `devicectl`'s JSON: a physical iPhone or iPad with a transport whose tunnel is not
  `unavailable`. The fields read are the older ones, which Xcode now calls deprecated and still writes. When a later Xcode
  drops them, the script says that no device is connected: read `properties.*` then.
- **Several identities.** codesign then prints the full names of the certificates that match, in one of three forms (taken
  from its text: `ambiguous (matches "..." and "..." in ...)`, the same with a keychain for each, and `ambiguous hash
  specification (... or ...)`). `forward` prints one fixed line for each.
- **The shape.** `deploy` is a command of `scripts/ios-device.sh` and not a script of its own, since it uses that script's
  bounded run, signal cleanup, output filter and fake tools.
- **Renewal.** `xcodebuild` builds a copy of `stuff/ios/profile-app`, an app with an empty `main`, with the bundle identifier
  and the team as build settings. It is never installed.
- **Sizes.** The layout of `devicectl device info files --json-output` is not documented, so each object that has a name and
  a size is taken. A list that cannot be read means that each pak is copied; `devicectl`'s help says that it skips a file
  that was not modified.

## Not shown

The self-test uses fake tools. Nothing here was run with a real identity, profile, account or device:

- whether the real list of files is read (a second run then says "is on the device with the same size");
- whether the copy makes `Documents/baseq2` before the app's first start. The help does not say. If it does not, the copy
  fails and the message says to start the app once;
- whether `xcodebuild` renews a profile with the template.

The template was built with `CODE_SIGNING_ALLOWED=NO`, which shows that the project is valid.
