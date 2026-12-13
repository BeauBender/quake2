---
name: ios-deploy
description: Builds Quake II for a connected iPhone or iPad, signs it, installs it and copies the game data onto it, with one command. Use when asked to deploy, install, update or renew the game on an iPhone or iPad, or to put the game data on one.
---

# Put the game on an iPhone or iPad

Run `scripts/ios-device.sh deploy` from the checkout. It prints one line for
each step and, when it refuses, the option that is missing. The options and
their meaning are in `doc/020_installation.md`, "Build, sign, install and copy
the data in one command", and in the header of the script.

Run it only when the person asks for it. It changes their device.

On a host that other agents use, run it through the bench lock, which the
script does not take itself: `scripts/bench/bench.sh lock run build --
scripts/ios-device.sh deploy`, with the options after it.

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
