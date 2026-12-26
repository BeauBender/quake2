# Pushed markers name no machine

This repository is public. Nothing an agent pushes names the machine it runs
on or the account it runs under.

- **What this covers.** The claim markers (`claim/<ID>`), the gate-clear
  markers (`gate-clear/<ID>`), the cadence locks, and every other ref an agent
  pushes. A ref name, a commit message, and an author or committer address
  never hold a host name or an account name. Git's `user.email` is the GitHub
  noreply address.
- **The holder.** A marker records its holder as `<token>/agent/<session>`.
  The token is letters and digits only. It is random rather than derived from
  any name, stable per machine, and kept only on that machine, outside this
  repository. Go by the whole holder, session included, and not by the token
  alone: a marker that another session holds belongs to another agent.
- **The loop tooling writes the token itself.** The `maxine-agents` plugin
  makes the token when the machine has none, and refuses to claim a card or clear
  a gate when it can read none. Run its scripts with no identity shim on `PATH` (a
  directory whose `hostname` prints a token and whose `whoami` prints `agent`).
  An earlier form of this rule asked for the shim. It is no longer needed, and
  with it a hook that looks for the account name looks for the word `agent`,
  which stands in every holder and in the name of every marker ref. The
  markers are under `refs/maxine-agents/`: `claim/<ID>`, `gate-clear/<ID>`,
  `cadence/` and `cadence-lock/`. Refs under `refs/heads/claim/` and
  `refs/heads/gate-clear/` are from older versions.
- **The plugin version this needs.** The loop's settings are in
  `.claude/maxine-agents.json`. Versions 0.33.7 and 0.38.0 of the plugin read
  that name. Version 0.30.1 does not: it takes this repository for one that
  does not use the loop, and prints nothing about it. If the installed
  `maxine-agents` plugin is older than 0.33.7 (`claude plugin list` shows the
  version), do not claim, push or merge anything: tell the owner to update it
  with
  `claude plugin update maxine-agents@<marketplace>`, then `/reload-plugins`.
- **How to check.** Compare against `hostname -s` and `whoami`, read at the
  time you check, with the shim off `PATH`. Never write the values down.
  - `git ls-remote origin` shows neither name in any ref name.
  - For each marker ref, `git log -1 --format='%s%n%ae%n%ce' <ref>` shows the
    token form and the noreply address.
- **Removing an old marker.** A marker that still names a machine is removed
  by the agent on that machine, and by no one else. It releases the marker, or
  it deletes the ref and writes the marker again under its token. An agent
  never deletes another agent's marker.
