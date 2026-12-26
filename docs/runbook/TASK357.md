# The loop's config file is `.claude/maxine-agents.json` (TASK357)

The file was `.claude/dev-loop.json`. Older records keep that name, which was
true when they were written.

## What changed in the settings

Read as JSON, the two files differ in one value: the first entry of
`risk.highPaths`, which names the file itself. No other setting changed, and
none was added.

## `minPluginVersion` cannot reach the plugin that needs it

A scratch repository whose config held `"minPluginVersion": "9.9.9"`, and the
session-start hook `check-plugin-version.sh` of two plugin versions:

| Plugin | Config under the old name | Config under the new name |
|---|---|---|
| 0.30.1 | says to update | prints nothing |
| 0.33.7 | says to update | says to update |

Version 0.30.1 does not open the new file, so nothing in that file can speak to
it. The setting was left out. The rule `.claude/rules/no-machine-names.md`,
which every session loads whatever its plugin, names 0.33.7 as the oldest
version to work with and gives the update command.

## The markers need no identity shim

Read in the scripts of plugin 0.38.0: the claims, the gate-clear markers and the
cadence locks take their holder from `devloop_machine_token` in
`lib/session-id.sh`, a random value kept in a file on the machine. No script
that writes a marker calls `hostname`, `whoami` or `id`. With no readable token
the claim and the gate-clear marker are refused.

## The proof reads a clone until the merge

The plugin reads the config of the main checkout, also from a linked worktree.
So in a worktree of this change it still prints the notice about the old name,
until the main checkout holds the new file. In a clone of the change the
doctor's output names the old file nowhere.
