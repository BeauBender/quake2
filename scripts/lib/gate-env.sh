# scripts/lib/gate-env.sh: the environment of the gate's checks (FIX442,
# docs/runbook/FIX442.md). scripts/test.sh and scripts/ci-checks.sh source it
# before they run anything. A check may read variables meant for its own
# self-cases (another tree to read, cases to leave out); from the caller's
# environment they would let it pass on nothing. So the checks and the builds
# get the variables named here and no other, whatever a check comes to read.
# A new switch that a person is told to set for the gate, or that CI sets,
# goes in this list with its reason; a test hook never does.

# gate_env_keep <name>: whether the caller's variable is handed on
gate_env_keep() {
	case $1 in
	PATH | HOME | TMPDIR | USER | LOGNAME | SHELL | TERM | TERM_* | COLORTERM | LANG | LC_* | TZ | COMMAND_MODE | XPC_* | __CF*) ;; # the system's
	_ | PWD | OLDPWD | SHLVL) ;; # every shell exports them again
	AWKPATH | AWKLIBPATH) ;; # GNU awk puts both into ENVIRON itself, set or not (untested: no GNU awk here)
	XDG_CACHE_HOME | XDG_CONFIG_HOME) ;; # the built tools and the host lock; git's configuration
	CC | DEVELOPER_DIR | SDKROOT | TOOLCHAINS) ;; # which toolchain
	GIT_CONFIG_GLOBAL | GIT_CONFIG_SYSTEM | GIT_CONFIG_NOSYSTEM | GIT_CONFIG_COUNT | GIT_CONFIG_KEY_* | GIT_CONFIG_VALUE_*) ;; # git's configuration (safe.directory); not GIT_DIR and its like, which name another repository
	GIT_ASKPASS | GIT_EDITOR | GIT_PAGER | GIT_SSH | GIT_SSH_COMMAND | GIT_TERMINAL_PROMPT | SSH_*) ;; # how git asks and connects
	CI | GITHUB_* | RUNNER_*) ;; # GitHub Actions: no host lock there, the event ci-checks.sh reads
	CI_CHECKS_GROUP | CI_CHECKS_TEXT | GATE_ALL | GATE_JOBS) ;; # which checks the two scripts run, and how many at a time (GATE_ALL: a question to test.sh, and neither hands it on, FIX557)
	BENCH_LOCK | BENCH_LOCK_CPU | BENCH_LOCK_ENTRY | BENCH_LOCK_TOKEN | BENCH_LOCK_WAIT | BENCH_STATE | BENCH_STOP_GRACE | GRANT_TOKEN) ;; # the host lock, which test.sh runs itself under
	SUPERVISE_LEDGER) ;; # where the supervisor notes each run: a self-test that runs these scripts keeps that out of the machine's ledger (TASK232)
	*_REQUIRE) ;; # 1 turns a check's skip into a failure
	CHECK_JOBS) ;; # how many jobs a check's build has
	CHECK_GRANT_BOUND | CHECK_GRANT_MUTANT_BOUND | IMGDEC_CHECK_SECONDS | PROC_BOUND | REQUIRE_GUARDS_WALL | UPSCALE_METALFX_CHECK_SECONDS | UPSCALE_VT_CHECK_SECONDS | VIDEOMENU_CHECK_SECONDS) ;; # wall bounds: a run that outlives one fails
	CHECK_READERS_OF_VERBOSE | HDR_MUTANT_SHOW | RM_CHECK_VERBOSE | VERBOSE) ;; # print more
	CLAUDE_PLUGIN_ROOT) ;; # check-allowed-drift also tries the installed plugin's matcher
	*) return 1 ;;
	esac
}

# gate_env_only <script> [<argument>...]: when the environment holds a name
# that is not kept, says which and runs scripts/<script> again without it, by
# exec, so with the same pid and parent. env -u takes what unset cannot: a name
# that is readonly in bash or is no shell name, a function of bash. The names
# are read by awk, not from the lines of env, where a value can hold a line
# that looks like an assignment. GATE_ENV_PID is this pid in the second run,
# which then ends, and does not loop, on a name that is still there. A
# shell that cannot write the here-document (bash, on a full disk) ends it too.
gate_env_only() {
	set +a # (allexport, from SHELLOPTS, would export the names below)
	_ge_s=$1 _ge_out= _ge_pid=${GATE_ENV_PID:-}
	unset GATE_ENV_PID
	shift
	set -- "GATE_ENV_PID=$$" sh "$PWD/scripts/$_ge_s" "$@"
	_ge_all=$(command awk 'BEGIN { for (n in ENVIRON) print n }' < /dev/null | LC_ALL=C command sort) || _ge_all=
	while IFS= read -r _ge_n; do
		if gate_env_keep "$_ge_n"; then continue; fi
		_ge_out="$_ge_out $_ge_n"
		set -- -u "$_ge_n" "$@"
	done << EOF || _ge_all=
$_ge_all
EOF
	if [ -z "$_ge_all" ] || { [ -n "$_ge_out" ] && [ "$_ge_pid" = "$$" ]; }; then
		echo "$_ge_s: the environment cannot be read, or not cleared of:$_ge_out; nothing ran" >&2
		exit 2
	fi
	[ -n "$_ge_out" ] || return 0
	echo "$_ge_s: not handed to the checks (scripts/lib/gate-env.sh lists what is):$_ge_out" >&2 || :
	exec env "$@"
}
