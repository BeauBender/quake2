# The Stop hook shows due cadences (TASK235)
<!-- index: two `probes.stillActionable` entries make the Stop hook print due cadences (cadence-due.sh all, reflect-due.sh check) until the loop tooling cadence nag (#771) ships; both are removed then -->

`probes.stillActionable` in `.claude/dev-loop.json` holds two stopgap probes: `cadence-due.sh all` (the groom, archReview and harvest due lines) and a reflect due line, so a due cadence refuses a Stop in pull mode. Remove both probes when the loop tooling's cadence nag (#771) lands.
