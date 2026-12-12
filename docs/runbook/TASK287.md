# TASK287: the stated CI policy

`tests/check-ci-map.sh` carries one stated policy line in its header:

    # policy: cancel=true strict=false

The check compares two values with it:

- `cancel-in-progress` of the concurrency group in `.github/workflows/macos.yml`
  and `.github/workflows/codeql.yml` must equal `cancel=`;
- `required_status_checks.strict_required_status_checks_policy` of
  `.github/rulesets/main-protect.json` must equal `strict=`.

The stated policy is today's value, `cancel=true strict=false`, until the
INFORM card for the policy (AR-08 item 5) resolves. No workflow and no ruleset
file changed with this card. If the owner's decision (or its 72-hour default)
picks another value, one change edits the header line, the workflow or the
ruleset, and the check together; an edit to only one of them is refused.

Three mutants hold it: the ruleset's strictness flipped to `true`, and
`cancel-in-progress` flipped to `false` in `macos.yml` and in `codeql.yml`.
Each is refused by the static part of the check, with the text
`strict_required_status_checks_policy is not false` or
`concurrency cancel-in-progress is not true`.
