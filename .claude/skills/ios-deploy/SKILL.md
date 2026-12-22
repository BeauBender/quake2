---
name: ios-deploy
description: Builds Quake II for a connected iPhone or iPad, signs it, installs it and copies the game data onto it, with one command. Use when asked to deploy, install, update or renew the game on an iPhone or iPad, or to put the game data on one.
---

# Put the game on an iPhone or iPad

Run `scripts/ios-device.sh deploy` from the checkout. It prints one line for
each step and, when it refuses, the option that is missing. The options and
their meaning are in `doc/020_installation.md`, "Build, sign, install and copy
the data in one command", and in the header of the script. It signs the app that
its own build wrote, also where `DEBUG`, `ASAN`, `UBSAN` or `IOS_ROOT` moves it.

Run it only when the person asks for it. It changes their device.

## On a host that other agents use

Hold the bench lock for the build only, never for `deploy`: it can wait for a
person and copies data for minutes. Run these from the top of the checkout, the
second only after the first succeeded, with the options of `deploy` after it.
The first command ends with `&&`, because after a build that failed or a lock
wait that ran out the second would sign an older app. Check first that
`IOS_BUNDLE_ID` and `IOS_DATA` are known and the device is connected: the script
refuses these only after the build here.

```sh
scripts/bench/bench.sh lock run build -- make -j8 ios IOS_SDK=iphoneos &&
scripts/ios-device.sh deploy --skip build
```

- `make` reads `IOS_BUNDLE_ID` from `config.mk` itself. An identifier from
  `--bundle-id` always has to be on the `make` line too, as `IOS_BUNDLE_ID=`;
  one from the environment only when `config.mk` sets another, and adding it is
  right in both cases. Without it the second command can refuse the app.
- The second command does not build, so it signs
  `build/ios-iphoneos/release/Quake2.app`. When `config.mk` or the environment
  sets `DEBUG`, `ASAN`, `UBSAN` or `IOS_ROOT`, `make` puts the new app elsewhere,
  and an older one in the release folder would be signed.
  `make -n ios IOS_SDK=iphoneos | grep APP` builds nothing and prints the path of
  the new app. When that is not the path above, pass the printed path with `--app`.
- With `--app` or `IOS_APP` given for an app that was built before, skip the
  first command.

## First-time setup

The person writes `IOS_BUNDLE_ID`, `IOS_TEAM` and `IOS_DATA` into `config.mk`
at the top of the checkout. Git ignores that file. Never commit its values, and
never put them, a device's name or its identifier in a file, a commit, an issue
or a pull request. A new worktree has no `config.mk`.

## Ask first

`--renew-profile` registers the device with the person's developer team. Give
the option only after the person has agreed to that.

## What the person has to do

- Connect the device, unlock it, trust the Mac, and turn on Developer Mode
  (Settings > Privacy & Security).
- Add their Apple account in Xcode's settings, once.
- Answer the keychain prompt on the Mac's screen while the script signs. Tell
  them when the script says that a prompt may be there.
- Choose a device when the script lists several. Pass the choice with
  `--device`.
- Trust the developer on the device before the first start (Settings > General >
  VPN & Device Management).
- With a free team, ask for this again after 7 days: the profile ends then, and
  the app no longer starts.
