#!/bin/sh
# Invariant (TASK167): the vt backend of upscale_textures
# (src/client/cl_upscale_vt.m, VideoToolbox's super-resolution scaler)
# scales only inside a run, reads as unsupported with its reason when
# isSupported says no (and the menu's check then gives that reason), and
# scales a synthetic tile at 2x and 4x to the same bytes twice, with alpha
# 255 everywhere, which is why CL_UpscaleRGBA sets the alpha from the
# indices, and keeps the colour of flat tiles (TASK167 round 1: a
# half-float copy that read the bytes back near white). The menu's check
# greys by the factor only, remembering nothing a run found.
#
# Reading the model's status can make macOS fetch the model (FIX261,
# docs/runbook/FIX261.md), so the real scaling cases depend on the host: on
# a virtual machine (kern.hv_vmm_present is 1) a default run asks nothing and
# skips them; on real hardware a default run asks, and the status read can
# make macOS start the model fetch; UPSCALE_VT_REQUIRE=1 forces them anywhere
# (see the host list below). Always, the same cases run against a
# fake scaler, which shows that (a) unsupported here and (b) no session
# can start pass with one line, and fail under UPSCALE_VT_REQUIRE=1, and
# that (c) wrong pixels or none fail, each with a mutant. Before building,
# it checks that nothing but the menu item (src/client/menu/menu.c) can
# start the model's fetch (decision 0013), and that nothing but the cases
# that were asked for reads the status, and proves both checks on mutants:
# the two guards below say exactly what they cover.
#
# It builds tests/metal/upscale_vt_test.m with the backend file alone
# and the test-only switch UPSCALE_VT_TEST (with ASAN and UBSAN where the
# compiler has them), and runs it under a time bound. What a run does
# with the checks (CL_UpscaleVTState) and the forced fallback line are
# unit tests (tests/unit/test_cl_upscale.c). Only on macOS: elsewhere
# the backend is not built and the check says it skipped.
#
# UPSCALE_VT_REQUIRE=1 runs the real scaling cases, and makes
# "unsupported here", "the model is not on this machine" and "no session
# can start" fail the check: set it only on a host known to have the
# model (elsewhere its status read can make macOS fetch it), so a run that
# quietly tested nothing is red.
# Real scaling cases by host (FIX261, issue #964): with UPSCALE_VT_REQUIRE=1
# they run and a session that cannot start fails; unset, they are skipped on
# a virtual machine (sysctl kern.hv_vmm_present is 1: there startSession
# refuses with -19730) with one line, and on real hardware the check asks
# (UPSCALE_VT_ASK=1 for the test), so they run and a session that cannot
# start still passes with its "skipped:" line. A default run on real
# hardware without the model can therefore start macOS's model fetch (its
# status read can). A sysctl that cannot be read counts as real hardware,
# so nothing is hidden. The fake cases run with UPSCALE_VT_ASK=0 set
# explicitly, so an exported UPSCALE_VT_ASK=1 cannot change them.
# UPSCALE_VT_CHECK_SECONDS bounds each run of the test (default 120).

set -u

cd "$(dirname "$0")/.." || exit 1
# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. tests/lib/sanitize.sh

tmp=$(mktemp -d "${TMPDIR:-/tmp}/upscale-vt.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; chmod -R u+rwX "${tmp:?}" 2>/dev/null; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# The fetch guard. The model's download starts from the menu item only
# (decision 0013), so no command, stuffed text among them, can start one.
# What it proves, over every file under src:
# - the bare word CL_UpscaleVTFetchStart (a call, a pointer to it, a macro
#   alias, a call split across lines or at column 0, a comment) appears
#   only in src/client/menu/menu.c, and else once in each of three files
#   as an exact line: the declaration in header/upscale_vt.h, the
#   definition in cl_upscale_vt.m and the stub in cl_upscale_cmd.c;
# - downloadConfigurationModel appears exactly once under src, inside the
#   body of CL_UpscaleVTFetchStart in cl_upscale_vt.m (from its
#   definition line to the first "}" at column 0);
# - a tool that fails (grep, awk, wc) fails the guard: it never reads as
#   "no call".
# It does not prove what menu.c does with the name, nor anything outside
# src. fetch_guard DIR runs it on DIR/src and returns 0 (clean), 1 (a
# finding, printed with paths relative to DIR) or 2 (a tool failed).
fg_decl='int CL_UpscaleVTFetchStart(int factor, char *reason, size_t size);'
fg_def='CL_UpscaleVTFetchStart(int factor, char *reason, size_t size)'

fetch_guard()
(
	cd "$1" || exit 2
	grep -rnw -- CL_UpscaleVTFetchStart src > "${tmp:?}/fg.hits"
	rc=$?
	if [ "$rc" -gt 1 ]; then
		echo "check-upscale-vt: grep failed (exit $rc) looking for the fetch's name"
		exit 2
	fi
	awk -v decl="$fg_decl" -v def="$fg_def" '
		{
			i = index($0, ":"); f = substr($0, 1, i - 1)
			r = substr($0, i + 1); t = substr(r, index(r, ":") + 1)
			if (f == "src/client/menu/menu.c")
				next
			if ((f == "src/client/header/upscale_vt.h") && (t == decl) && !seen[f]++)
				next
			if ((f == "src/client/cl_upscale_vt.m" || f == "src/client/cl_upscale_cmd.c") &&
				(t == def) && !seen[f]++)
				next
			print
			bad = 1
		}
		END { exit bad }' "${tmp:?}/fg.hits"
	rc=$?
	if [ "$rc" -gt 1 ]; then
		echo "check-upscale-vt: awk failed (exit $rc) reading the fetch's uses"
		exit 2
	fi
	if [ "$rc" = 1 ]; then
		echo "check-upscale-vt: the model's fetch is named outside the menu item"
		exit 1
	fi

	grep -rnoF -- downloadConfigurationModel src > "${tmp:?}/fg.dl"
	rc=$?
	if [ "$rc" -gt 1 ]; then
		echo "check-upscale-vt: grep failed (exit $rc) looking for the model's download"
		exit 2
	fi
	total=$(wc -l < "${tmp:?}/fg.dl") || exit 2
	inside=$(awk -v def="$fg_def" '
		$0 == def { body = 1 }
		body { n += gsub(/downloadConfigurationModel/, "&") }
		body && ($0 == "}") { body = 0 }
		END { print n + 0 }' src/client/cl_upscale_vt.m) || exit 2
	total=$((total + 0)) && inside=$((inside + 0)) || exit 2
	if [ "$total" -ne 1 ] || [ "$inside" -ne 1 ]; then
		cat "${tmp:?}/fg.dl"
		echo "check-upscale-vt: the model's download is named $total times, $inside of them in the fetch; it must be once, in the fetch"
		exit 1
	fi
	exit 0
)

# The guard's mutants: a copy of the four files that may name the fetch
# must pass, and each shape below put into it must be refused (1), or,
# for the unreadable file, fail as a tool error (2). Nothing is compiled.
fg_files='src/client/header/upscale_vt.h src/client/cl_upscale_vt.m src/client/cl_upscale_cmd.c src/client/menu/menu.c'
mkdir -p "${tmp:?}/ctl" || exit 1
for f in $fg_files; do
	{ mkdir -p "${tmp:?}/ctl/${f%/*}" && cp "$f" "${tmp:?}/ctl/$f"; } || exit 1
done

fetch_guard "${tmp:?}/ctl" > "${tmp:?}/fg.out" 2>&1
rc=$?
if [ "$rc" != 0 ]; then
	echo "check-upscale-vt: the fetch guard refused an unchanged copy of the tree (exit $rc), so its mutants prove nothing"
	exit 1
fi

# fg_mutant NAME WANT FILE TEXT: TEXT added to FILE (- for none) in a
# fresh copy; the guard must exit WANT
fg_refused=
fg_mutant()
{
	{ rm -rf "${tmp:?}/mut" && cp -R "${tmp:?}/ctl" "${tmp:?}/mut"; } || exit 1
	if [ "$3" != - ]; then
		{ mkdir -p "${tmp:?}/mut/${3%/*}" && printf '%s\n' "$4" >> "${tmp:?}/mut/$3"; } || exit 1
	fi
	case $1 in
		"download outside the fetch")
			{ sed '/downloadConfigurationModelWithCompletionHandler/d' \
				"${tmp:?}/ctl/src/client/cl_upscale_vt.m" > "${tmp:?}/mut/src/client/cl_upscale_vt.m" &&
				printf '%s\n' "$4" >> "${tmp:?}/mut/src/client/cl_upscale_vt.m"; } || exit 1
			;;
		"grep error")
			chmod 000 "${tmp:?}/mut/src/client/menu/menu.c" || exit 1
			;;
	esac
	fetch_guard "${tmp:?}/mut" > "${tmp:?}/fg.out" 2>&1
	rc=$?
	if [ "$rc" != "$2" ]; then
		echo "check-upscale-vt: the fetch guard let a mutant through: $1 (exit $rc, wanted $2)"
		exit 1
	fi
	fg_refused="$fg_refused, $1"
}

fg_mutant "pointer" 1 src/client/cl_upscale_cmd.c \
	'static int (*vt_go)(int, char *, size_t) = CL_UpscaleVTFetchStart;'
fg_mutant "macro alias" 1 src/client/cl_upscale.c '#define VT_GO CL_UpscaleVTFetchStart'
fg_mutant "call at column 0" 1 src/client/cl_upscale_cmd.c 'CL_UpscaleVTFetchStart(4, NULL, 0);'
fg_mutant "split call" 1 src/client/cl_upscale_cmd.c 'static int vt_x = CL_UpscaleVTFetchStart
	(4, NULL, 0);'
fg_mutant "a second definition line" 1 src/client/cl_upscale_cmd.c "$fg_def"
fg_mutant "raw download" 1 src/client/vid/vt_other.m \
	'[c downloadConfigurationModelWithCompletionHandler:^(NSError *e) { (void)e; }];'
fg_mutant "download outside the fetch" 1 - \
	'static void vt_other(id c) { [c downloadConfigurationModelWithCompletionHandler:nil]; }'
fg_mutant "grep error" 2 - ''

fetch_guard . || exit 1
echo "check-upscale-vt: the fetch guard refused its mutants (${fg_refused#, })"

# The status guard (FIX261). Reading the model's status can make macOS
# fetch the model, so a default run of the host test must not read it and
# makes no configuration. What it proves, by the function each line is in
# (from a line at column 0 with a "(" and no ";" to the "}" at column 0):
# - configurationModelStatus is named once under src, in
#   CL_UpscaleVTFacts, and configurationModelPercentageAvailable once, in
#   CL_UpscaleVTFetchPercent in cl_upscale_vt.m (TASK331 slice C: it reads
#   the download's progress from the configuration of the fetch the menu
#   started, while that fetch runs, which the code shows and this does not);
# - the configuration is allocated once under src, in CL_UpscaleVTConfig,
#   which only CL_UpscaleVTFacts, CL_UpscaleVTFetchStart and
#   CL_UpscaleVTSession call;
# - CL_UpscaleVTFacts and CL_UpscaleVTBegin are named under src only in
#   their header, cl_upscale_vt.m and cl_upscale_cmd.c, and in menu.c in
#   UpscaleVTFunc, the press of the item, so not where the menu is drawn;
# - the host test names CL_UpscaleVTFacts, CL_UpscaleVTBegin and
#   CL_UpscaleVTFetchStart only in switched (whose calls return before a
#   configuration is made), no_session and asked, names those two only
#   there and on main's one line, allocates no configuration (alloc or
#   new, on the class, on [X class] or as a property), sets ask on
#   exactly its two lines, and names the status only in the fake scaler.
# That main's line runs only when asked is a result, not read here: the
# fake scaler counts (the fake cases below). It reads names, not meaning.
# status_guard DIR: 0 clean, 1 a finding, 2 a tool failed.
sg_awk='
	function bad(what) { print FILENAME ":" FNR ": " what ": " $0; found = 1 }
	BEGIN {
		cfg = "VTSuperResolutionScalerConfiguration[ \t]*([.]?class[ \t]*[])]*)?[ \t]*[.]?[ \t]*(alloc|new)"
		ask1 = "\tint ask = require || (getenv(\"UPSCALE_VT_ASK\") && !strcmp(getenv(\"UPSCALE_VT_ASK\"), \"1\"));"
		ask2 = "\task = ask || ((argc > 2) && !strcmp(argv[2], \"ask\"));"
	}
	FNR == 1 { fn = "" }
	/^@implementation/ { fn = "@fake" }
	/^@end/ { fn = "" }
	(fn != "@fake") && /^[A-Za-z_].*\(/ && !/;/ {
		fn = $0; sub(/\(.*/, "", fn); sub(/.*[ *]/, "", fn); def = 1
	}
	test && /CL_UpscaleVT(Facts|Begin|FetchStart)/ && !(fn ~ /^(switched|no_session|asked)$/) {
		bad("the host test asks outside its asked cases")
	}
	test && /configurationModel(Status|Percent)/ && (fn != "@fake") {
		bad("the host test reads the model status")
	}
	test && ($0 ~ cfg) {
		bad("the host test makes a configuration")
	}
	test && /(^|[^A-Za-z_])ask[ \t]*[-+*|&^]?=([^=]|$)/ {
		nask++
		if ((($0 != ask1) && ($0 != ask2)) || asks[$0]++)
			bad("the host test sets ask elsewhere")
	}
	test && /(^|[^a-z_])asked[ \t]*\(/ && !def {
		if (($0 != "\t\t\tasked(require);") || calls++)
			bad("the host test calls its asked cases elsewhere")
	}
	test && /no_session[ \t]*\(/ && !def && (fn != "asked") {
		bad("the host test tries a session elsewhere")
	}
	!test && /configurationModelPercentageAvailable/ {
		pcts++
		if ((FILENAME != "src/client/cl_upscale_vt.m") || (fn != "CL_UpscaleVTFetchPercent"))
			bad("the download progress is read outside CL_UpscaleVTFetchPercent")
	}
	!test && /configurationModelStatus/ {
		reads++
		if ((FILENAME != "src/client/cl_upscale_vt.m") || (fn != "CL_UpscaleVTFacts"))
			bad("the model status is read outside CL_UpscaleVTFacts")
	}
	!test && ($0 ~ cfg) {
		allocs++
		if ((FILENAME != "src/client/cl_upscale_vt.m") || (fn != "CL_UpscaleVTConfig"))
			bad("a configuration is made outside CL_UpscaleVTConfig")
	}
	!test && /CL_UpscaleVTConfig/ && !/^CL_UpscaleVTConfig\(int w, int h, int factor\)/ &&
		!(fn ~ /^CL_UpscaleVT(Facts|FetchStart|Session)$/) {
		bad("a configuration is asked for elsewhere")
	}
	!test && /(^|[^A-Za-z_])CL_UpscaleVT(Facts|Begin)([^A-Za-z_]|$)/ &&
		!((FILENAME == "src/client/menu/menu.c") && (fn == "UpscaleVTFunc")) &&
		(FILENAME !~ /^src\/client\/(header\/upscale_vt\.h|cl_upscale_vt\.m|cl_upscale_cmd\.c)$/) {
		bad("a status read is called elsewhere")
	}
	{ def = 0 }
	(fn != "@fake") && /^}/ { fn = "" }
	END {
		if (test && (calls != 1)) { print "the asked cases are called " calls + 0 " times"; found = 1 }
		if (test && (nask != 2)) { print "the host test sets ask in " nask + 0 " lines, not its two"; found = 1 }
		if (!test && ((reads != 1) || (allocs != 1) || (pcts != 1))) {
			print "the model status is named " reads + 0 " times, its download progress " pcts + 0 \
				" times and a configuration made in " allocs + 0 " places"
			found = 1
		}
		exit found
	}'

status_guard()
(
	cd "$1" || exit 2
	grep -rlE -- 'configurationModel|VTSuperResolutionScalerConfiguration|CL_UpscaleVT' src > "${tmp:?}/sg.files"
	rc=$?
	if [ "$rc" != 0 ]; then
		echo "check-upscale-vt: grep failed (exit $rc) looking for the model's status"
		exit 2
	fi
	set -f
	IFS='
'
	# shellcheck disable=SC2046
	set -- $(cat "${tmp:?}/sg.files") || exit 2
	awk -v test=0 "$sg_awk" "$@"
	rc=$?
	if [ "$rc" = 0 ]; then
		awk -v test=1 "$sg_awk" tests/metal/upscale_vt_test.m
		rc=$?
	fi
	if [ "$rc" -gt 1 ]; then
		echo "check-upscale-vt: awk failed (exit $rc) reading who asks for the model's status"
		exit 2
	fi
	[ "$rc" = 0 ] || echo "check-upscale-vt: the model's status is asked for where no run was asked for"
	exit "$rc"
)

{ mkdir -p "${tmp:?}/ctl/tests/metal" &&
	cp tests/metal/upscale_vt_test.m "${tmp:?}/ctl/tests/metal/"; } || exit 1
status_guard "${tmp:?}/ctl" > "${tmp:?}/sg.out" 2>&1
rc=$?
if [ "$rc" != 0 ]; then
	cat "${tmp:?}/sg.out"
	echo "check-upscale-vt: the status guard refused an unchanged copy of the tree (exit $rc), so its mutants prove nothing"
	exit 1
fi

# sg_mutant NAME WANT LINE FILE TEXT: TEXT added to FILE (- for none) in a
# fresh copy; the guard must exit WANT and say LINE
sg_refused=
sg_mutant()
{
	{ rm -rf "${tmp:?}/mut" && cp -R "${tmp:?}/ctl" "${tmp:?}/mut"; } || exit 1
	case $1 in
		"unreadable file") chmod 000 "${tmp:?}/mut/src/client/menu/menu.c" || exit 1 ;;
		"unreadable test") chmod 000 "${tmp:?}/mut/tests/metal/upscale_vt_test.m" || exit 1 ;;
		"no status read")
			sed 's/configurationModelStatus/hash/' "${tmp:?}/ctl/src/client/cl_upscale_vt.m" \
				> "${tmp:?}/mut/src/client/cl_upscale_vt.m" || exit 1
			;;
		"no progress read")
			sed 's/configurationModelPercentageAvailable/hash/' "${tmp:?}/ctl/src/client/cl_upscale_vt.m" \
				> "${tmp:?}/mut/src/client/cl_upscale_vt.m" || exit 1
			;;
		*) printf '%s\n' "$5" >> "${tmp:?}/mut/$4" || exit 1 ;;
	esac
	status_guard "${tmp:?}/mut" > "${tmp:?}/sg.out" 2>&1
	rc=$?
	if [ "$rc" != "$2" ] || ! grep -qF -- "$3" "${tmp:?}/sg.out"; then
		cat "${tmp:?}/sg.out"
		echo "check-upscale-vt: the status guard let a mutant through: $1 (exit $rc, wanted $2 and \"$3\")"
		exit 1
	fi
	sg_refused="$sg_refused, $1"
}

t=tests/metal/upscale_vt_test.m
m=src/client/menu/menu.c
sg_mutant "test facts" 1 'the host test asks outside its asked cases' $t \
	'static void other(upscale_vt_facts_t *f) { CL_UpscaleVTFacts(4, f); }'
sg_mutant "test begin alias" 1 'the host test asks outside its asked cases' $t '#define GO CL_UpscaleVTBegin'
sg_mutant "test status" 1 'the host test reads the model status' $t \
	'static int other(id c) { return (int)[c configurationModelStatus]; }'
sg_mutant "test configuration" 1 'the host test makes a configuration' $t \
	'static id other(void) { return [VTSuperResolutionScalerConfiguration alloc]; }'
sg_mutant "test class alloc" 1 'the host test makes a configuration' $t \
	'static id other(void) { return [[VTSuperResolutionScalerConfiguration class] alloc]; }'
sg_mutant "test property alloc" 1 'the host test makes a configuration' $t \
	'static id other(void) { return VTSuperResolutionScalerConfiguration.alloc; }'
sg_mutant "test new" 1 'the host test makes a configuration' $t \
	'static id other(void) { return VTSuperResolutionScalerConfiguration.new; }'
sg_mutant "test ask set" 1 'the host test sets ask elsewhere' $t '	ask = 1;'
sg_mutant "test ask or-set" 1 'the host test sets ask elsewhere' $t '	ask |= 1;'
sg_mutant "test second call" 1 'the host test calls its asked cases elsewhere' $t \
	'static void other(void) { int x; asked(1); }'
sg_mutant "test session" 1 'the host test tries a session elsewhere' $t \
	'static int other(const int *s) { return no_session(s); }'
sg_mutant "client status" 1 'the model status is read outside CL_UpscaleVTFacts' src/client/cl_upscale_cmd.c \
	'static int other(id c) { return (int)[c configurationModelStatus]; }'
sg_mutant "client percentage" 1 'the download progress is read outside CL_UpscaleVTFetchPercent' src/client/cl_upscale_vt.m \
	'static float other(id c) { return [c configurationModelPercentageAvailable]; }'
sg_mutant "menu percentage" 1 'the download progress is read outside CL_UpscaleVTFetchPercent' $m \
	'static float other(id c) { return [c configurationModelPercentageAvailable]; }'
sg_mutant "client configuration" 1 'a configuration is made outside CL_UpscaleVTConfig' src/client/cl_upscale_vt.m \
	'static id other(void) { return [VTSuperResolutionScalerConfiguration alloc]; }'
sg_mutant "client class alloc" 1 'a configuration is made outside CL_UpscaleVTConfig' src/client/cl_upscale_vt.m \
	'static id other(void) { return [[VTSuperResolutionScalerConfiguration class] alloc]; }'
sg_mutant "client property alloc" 1 'a configuration is made outside CL_UpscaleVTConfig' src/client/cl_upscale_vt.m \
	'static id other(void) { return VTSuperResolutionScalerConfiguration.alloc; }'
sg_mutant "client configuration call" 1 'a configuration is asked for elsewhere' src/client/cl_upscale_vt.m \
	'static id other(void) { return CL_UpscaleVTConfig(64, 64, 4); }'
sg_mutant "menu facts" 1 'a status read is called elsewhere' $m \
	'static void other(upscale_vt_facts_t *f) { CL_UpscaleVTFacts(4, f); }'
sg_mutant "menu each frame" 1 'a status read is called elsewhere' $m 'static void
UpscaleVTUpdate(void)
{
	CL_UpscaleVTFacts(4, &facts);
}'
sg_mutant "no status read" 1 'the model status is named 0 times' - ''
sg_mutant "no progress read" 1 'its download progress 0 times' - ''
sg_mutant "unreadable file" 2 'grep failed' - ''
sg_mutant "unreadable test" 2 'awk failed' - ''

status_guard . || exit 1
echo "check-upscale-vt: the status guard refused its mutants (${sg_refused#, })"

# The decision. vt_decide REQUIRE VMM prints "run" or "vm"; VMM is the
# value of kern.hv_vmm_present, or anything else (empty) when unreadable.
# Its lines sit between the markers so the self-cases can mutate them.
# vt-decide-begin
vt_decide()
{
	[ "$1" = 1 ] && { echo run; return; }
	[ "$2" = 1 ] && { echo vm; return; }
	echo run
}
# vt-decide-end

vt_skip_line='scaling cases skipped: this host is a virtual machine (kern.hv_vmm_present=1); set UPSCALE_VT_REQUIRE=1 to force'

# vd_case NAME FILE REQUIRE VMM WANT
vd_case()
{
	vd_got=$(. "$2" && vt_decide "$3" "$4")
	[ "$vd_got" = "$5" ] || { echo "check-upscale-vt: decision case $1: got \"$vd_got\", wanted \"$5\""; return 1; }
}

sed -n '/^# vt-decide-begin$/,/^# vt-decide-end$/p' "$0" > "${tmp:?}/decide.sh"
vd_all()
{
	vd_case "VM, unset" "$1" '' 1 vm &&
	vd_case "VM, REQUIRE=1" "$1" 1 1 run &&
	vd_case "real hardware, unset" "$1" '' 0 run &&
	vd_case "sysctl unreadable, unset" "$1" '' '' run &&
	vd_case "sysctl unreadable, REQUIRE=1" "$1" 1 '' run
}
vd_all "${tmp:?}/decide.sh" || exit 1
# revert proof of the VM rule: without it a VM runs the cases, and the
# VM case must catch that
sed 's/\[ "\$2" = 1 \] && { echo vm; return; }//' "${tmp:?}/decide.sh" > "${tmp:?}/decide-mut.sh"
cmp -s "${tmp:?}/decide.sh" "${tmp:?}/decide-mut.sh" && { echo "check-upscale-vt: the decision mutant changes nothing"; exit 1; }
if vd_all "${tmp:?}/decide-mut.sh" > "${tmp:?}/vd.out" 2>&1; then
	echo "check-upscale-vt: the decision mutant (no VM rule) was not caught"
	exit 1
fi
echo "check-upscale-vt: the decision cases held, and the mutant without the VM rule was caught ($(cat "${tmp:?}/vd.out"))"

if [ "$(uname -s)" != Darwin ]; then
	[ "${UPSCALE_VT_REQUIRE:-0}" != 1 ] || { echo "check-upscale-vt: UPSCALE_VT_REQUIRE=1 and this is not macOS"; exit 1; }
	echo "check-upscale-vt: skipped: not macOS"
	_ok=1
	exit 0
fi

cc=${CC:-cc}
bound=${UPSCALE_VT_CHECK_SECONDS:-120}

case $bound in
	''|*[!0-9]*)
		echo "check-upscale-vt: UPSCALE_VT_CHECK_SECONDS is not a whole number of seconds"
		exit 1
		;;
esac

san="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
printf 'int main(void){return 0;}\n' > "${tmp:?}/probe.c"

if ! { $cc $san -o "${tmp:?}/probe" "${tmp:?}/probe.c" >/dev/null 2>&1 && "${tmp:?}/probe" >/dev/null 2>&1; }; then
	echo "check-upscale-vt: $cc cannot build with ASAN and UBSAN; running without them"
	san=
fi

# The fake cases: the same test and backend, built with VideoToolbox's
# classes renamed to the fake scaler in the test, and linked without
# VideoToolbox, so nothing here can reach the real one.
# build_fake OUT TEST BACKEND FLAGS...
build_fake()
{
	bf_out=$1 bf_test=$2 bf_back=$3
	shift 3
	$cc -fobjc-arc -std=gnu11 -g -O1 "$@" -DUPSCALE_VT_TEST -DUPSCALE_VT_FAKE \
		-DVTSuperResolutionScalerConfiguration=VTFakeScaler \
		-DVTSuperResolutionScalerParameters=VTFakeParameters \
		-DVTFrameProcessor=VTFakeProcessor -DVTFrameProcessorFrame=VTFakeFrame \
		-Isrc/client -o "$bf_out" "$bf_test" "$bf_back" \
		-framework Foundation -framework CoreVideo -framework CoreMedia > "${tmp:?}/cc.out" 2>&1
}

# fake_case BIN NAME: runs one case; 0, or 1 and one line that says which
# case and why. The table: the fake's mode, "ask" or "", UPSCALE_VT_REQUIRE,
# the exit status, how many "skipped:" lines, a text the output must have,
# and more texts it must have.
fake_case()
{
	fc_name=$2
	nofc='no session can start (4 starts refused, the last with error -19730)'
	case $2 in
		default) set -- "$1" "$2" good '' 0 0 1 'neither the model nor a session was tried' ;;
		default-unsupported) set -- "$1" "$2" unsupported '' 0 0 1 'skipped: no VideoToolbox scaler on this device' ;;
		require-asks) set -- "$1" "$2" good '' 1 0 0 'ok: a run starts' ;;
		good) set -- "$1" "$2" good ask 0 0 0 'ok: a flat (16, 128, 240) tile at 4x' ;;
		unsupported) set -- "$1" "$2" unsupported ask 0 0 1 'skipped: unsupported here' ;;
		unsupported-require) set -- "$1" "$2" unsupported '' 1 1 1 'FAIL: UPSCALE_VT_REQUIRE is not 1 (unsupported here)' ;;
		nomodel) set -- "$1" "$2" nomodel ask 0 0 1 'skipped: the model is not on this machine' \
			'ok: the model is not ready: a run does not start' ;;
		nomodel-require) set -- "$1" "$2" nomodel '' 1 1 1 'FAIL: UPSCALE_VT_REQUIRE is not 1 (no model)' \
			'ok: the model is not ready: a run does not start' ;;
		only4) set -- "$1" "$2" only4 ask 0 0 1 'skipped: VideoToolbox has no 2x here' \
			'ok: a run at a factor it lacks does not start' 'ok: the menu greys a factor it lacks' \
			'isSupported 1, factor 0, config 0, model -1' 'ok: a flat (16, 128, 240) tile at 4x' ;;
		refuse) set -- "$1" "$2" refuse ask 0 0 1 "skipped: the scaler is supported and $nofc" ;;
		refuse-require) set -- "$1" "$2" refuse '' 1 1 1 'FAIL: UPSCALE_VT_REQUIRE is not 1 (no session can start)' ;;
		partial) set -- "$1" "$2" partial ask 0 1 0 'FAIL: 24 x 24 at 2x: 0000000000000000' ;;
		noformat) set -- "$1" "$2" noformat ask 0 1 0 'FAIL: 24 x 24 at 2x: 0000000000000000' ;;
		black) set -- "$1" "$2" black ask 0 1 0 'FAIL: a flat (128, 128, 128) tile at 2x comes back near itself: (0, 0, 0)' ;;
		black-require) set -- "$1" "$2" black '' 1 1 0 'FAIL: a flat (128, 128, 128) tile at 2x comes back near itself: (0, 0, 0)' ;;
		drift) set -- "$1" "$2" drift ask 0 1 0 'FAIL: 72 x 72 at 4x' ;;
		none) set -- "$1" "$2" none ask 0 1 0 'FAIL: 72 x 72 at 4x: 0000000000000000' ;;
		none-require) set -- "$1" "$2" none '' 1 1 0 'FAIL: 72 x 72 at 4x: 0000000000000000' ;;
		*) echo "fake case $2: not in the table"; return 1 ;;
	esac
	fc_rc=0
	UPSCALE_VT_ASK=0 UPSCALE_VT_REQUIRE=$5 ASAN_OPTIONS=symbolize=0:abort_on_error=0 \
		perl -e 'alarm shift; exec @ARGV or exit 127' "$bound" "$1" "$3" ${4:+"$4"} \
		> "${tmp:?}/fake.out" 2>&1 || fc_rc=$?
	if [ "$fc_rc" != "$6" ]; then
		echo "fake case $2: exit $fc_rc, wanted $6"
		return 1
	fi
	grep -c '^skipped: ' "${tmp:?}/fake.out" > "${tmp:?}/fake.n"
	[ $? -le 1 ] || { echo "fake case $2: grep failed"; return 1; }
	read -r fc_n < "${tmp:?}/fake.n" || { echo "fake case $2: no count"; return 1; }
	if [ "$fc_n" != "$7" ]; then
		echo "fake case $2: $fc_n skipped lines, wanted $7"
		return 1
	fi
	if ! grep -qF -- "$8" "${tmp:?}/fake.out"; then
		echo "fake case $2: its line is missing: $8"
		return 1
	fi
	fc_want=$6
	shift 8
	for fc_t in "$@"; do
		if ! grep -qF -- "$fc_t" "${tmp:?}/fake.out"; then
			echo "fake case $fc_name: its line is missing: $fc_t"
			return 1
		fi
	done
	set -- x x x x x "$fc_want"
	case $(tail -n 1 "${tmp:?}/fake.out") in
		*" passed, 0 failed") [ "$6" = 0 ] && return 0 ;;
		*" failed") [ "$6" = 1 ] && return 0 ;;
	esac
	echo "fake case $2: its result line does not match its exit status"
	return 1
}

fk_cases='default default-unsupported require-asks good only4 unsupported unsupported-require nomodel nomodel-require refuse refuse-require partial noformat black black-require drift none none-require'

# shellcheck disable=SC2086
if ! build_fake "${tmp:?}/fake" tests/metal/upscale_vt_test.m src/client/cl_upscale_vt.m -Wall -Wextra -Werror $san; then
	cat "${tmp:?}/cc.out"
	echo "check-upscale-vt: the fake build of the host test does not build"
	exit 1
fi

rc=0
perl -e 'alarm shift; exec @ARGV or exit 127' "$bound" "${tmp:?}/fake" probe || rc=$?

if [ "$rc" = 3 ]; then
	[ "${UPSCALE_VT_REQUIRE:-0}" != 1 ] || { echo "check-upscale-vt: UPSCALE_VT_REQUIRE=1 and the backend needs macOS 26"; exit 1; }
	echo "check-upscale-vt: the fake cases skipped: the backend needs macOS 26"
elif [ "$rc" != 0 ]; then
	echo "check-upscale-vt: the fake build's probe failed (exit $rc)"
	exit 1
else
	for c in $fk_cases; do
		if ! fake_case "${tmp:?}/fake" "$c"; then
			cat "${tmp:?}/fake.out"
			echo "check-upscale-vt: the fake cases failed"
			exit 1
		fi
	done

	# fk_mutant NAME FILE SED CASE LINE [LINES]: SED changes LINES (default
	# one) lines of FILE (test or backend); the case must then fail with
	# exactly LINE, its own
	fk_caught=
	fk_mutant()
	{
		{ cp tests/metal/upscale_vt_test.m "${tmp:?}/mt.m" && cp src/client/cl_upscale_vt.m "${tmp:?}/mb.m"; } || exit 1
		case $2 in
			test) fk_to=${tmp:?}/mt.m fk_from=tests/metal/upscale_vt_test.m ;;
			*) fk_to=${tmp:?}/mb.m fk_from=src/client/cl_upscale_vt.m ;;
		esac
		sed -e "$3" "$fk_from" > "$fk_to" || exit 1
		fk_n=0
		diff "$fk_from" "$fk_to" > "${tmp:?}/mut.diff" || fk_n=$?
		if [ "$fk_n" != 1 ] || [ "$(grep -c '^>' "${tmp:?}/mut.diff")" != "${6:-1}" ]; then
			echo "check-upscale-vt: the mutant \"$1\" does not change ${6:-1} line(s), so it proves nothing"
			exit 1
		fi
		if ! build_fake "${tmp:?}/fakemut" "${tmp:?}/mt.m" "${tmp:?}/mb.m" -w; then
			cat "${tmp:?}/cc.out"
			echo "check-upscale-vt: the mutant \"$1\" does not build"
			exit 1
		fi
		fk_line=$(fake_case "${tmp:?}/fakemut" "$4")
		if [ "$fk_line" != "fake case $4: $5" ]; then
			echo "check-upscale-vt: the mutant \"$1\" was not caught by its line (got \"$fk_line\", wanted \"fake case $4: $5\")"
			exit 1
		fi
		fk_caught="$fk_caught, $1"
	}

	fk_mutant "asks by default" test 's/int ask = require || .*;$/int ask = 1;/' default '0 skipped lines, wanted 1'
	fk_mutant "reads the status by default" test 's/^		switched();/		switched(); no_session((const int[]){ 24, 72 });/' \
		default 'exit 1, wanted 0'
	fk_mutant "REQUIRE does not ask" test 's/int ask = require || .*;$/int ask = 0;/' require-asks '1 skipped lines, wanted 0'
	fk_mutant "unsupported is a failure" test 's/check(!require, "UPSCALE_VT_REQUIRE is not 1 (unsupp/check(0, "(unsupp/' \
		unsupported 'exit 1, wanted 0'
	fk_mutant "unsupported passes REQUIRE" test 's/check(!require, "UPSCALE_VT_REQUIRE is not 1 (unsupp/check(1, "(unsupp/' \
		unsupported-require 'exit 0, wanted 1'
	fk_mutant "no model is a failure" test 's/check(!require, "UPSCALE_VT_REQUIRE is not 1 (no model/check(0, "(no model/' \
		nomodel 'exit 1, wanted 0'
	fk_mutant "no model passes REQUIRE" test 's/check(!require, "UPSCALE_VT_REQUIRE is not 1 (no model/check(1, "(no model/' \
		nomodel-require 'exit 0, wanted 1'
	fk_mutant "a refused session is a failure" test 's/if (no_session(sides))/if (0)/' refuse 'exit 1, wanted 0'
	fk_mutant "a refused session passes REQUIRE" test 's/check(!require, "UPSCALE_VT_REQUIRE is not 1 (no sess/check(1, "(no sess/' \
		refuse-require 'exit 0, wanted 1'
	fk_mutant "refusals uncounted" backend 's/upscale_vt_test_refused++;//' refuse 'exit 1, wanted 0'
	fk_mutant "wrong pixels read as no session" test 's/if (no_session(sides))/if (1)/' black 'exit 0, wanted 1'
	fk_mutant "no pixels read as no session" test 's/return (tries > 0) \&\& .*/return (tries > 0) ||/' none 'exit 0, wanted 1'
	fk_mutant "one refusal is no session" test 's/(upscale_vt_test_refused == tries);/1;/' noformat 'exit 0, wanted 1'
	fk_mutant "a missing format counted as refused" backend \
		's/^	if (!format)$/	upscale_vt_test_refused += !format; if (!format)/' noformat 'exit 0, wanted 1'
	fk_mutant "some starts refused" test 's/if (no_session(sides))/if (no_session(sides) || upscale_vt_test_refused)/' \
		partial 'exit 0, wanted 1'
	fk_mutant "wrong colours unjudged" test 's/check(ok, what);/check(1, what);/' black 'exit 0, wanted 1'
	fk_mutant "drift unjudged" test 's/check(h1 \&\& (h1 == h2), what);/check(1, what);/' drift 'exit 0, wanted 1'
	fk_mutant "no check of the model before a run" backend \
		's/^		(facts.model != UPSCALE_VT_MODEL_READY))$/		0)/' nomodel 'exit 1, wanted 0'
	fk_mutant "the missing-factor text reworded" backend 's/scaler has no %dx/scaler lacks %dx/' only4 'exit 1, wanted 0'
	fk_mutant "a missing factor is not returned from the facts" backend 's/^			if (!facts->factor)$/			if (0)/' only4 \
		'its line is missing: isSupported 1, factor 0, config 0, model -1'
	# Begin's own factor test is the third guard of this refusal (the facts
	# return and facts.config are the others), so it is removed with the
	# facts' return: two lines
	fk_mutant "a run starts at a factor it lacks" backend \
		's/if (!facts.supported || !facts.factor || !facts.config ||/if (!facts.supported || !facts.config ||/;s/^			if (!facts->factor)$/			if (0)/' \
		only4 'exit 1, wanted 0' 2
	fk_mutant "a session of any size answers" backend \
		's/if (vt_processor \&\& (iw == vt_iw) \&\& (ih == vt_ih))/if (vt_processor)/' good 'exit 1, wanted 0'
	echo "check-upscale-vt: the fake cases held ($fk_cases) and caught their mutants (${fk_caught#, })"
fi

# the real build
if ! $cc -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 $san \
	-DUPSCALE_VT_TEST -Isrc/client -o "${tmp:?}/upscale_vt_test" \
	tests/metal/upscale_vt_test.m src/client/cl_upscale_vt.m \
	-framework Foundation -framework CoreVideo -framework CoreMedia \
	-weak_framework VideoToolbox > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	echo "check-upscale-vt: the host test does not build"
	exit 1
fi

vmm=$(sysctl -n kern.hv_vmm_present 2>/dev/null) || vmm=
vt_ask=0
if [ "$(vt_decide "${UPSCALE_VT_REQUIRE:-0}" "$vmm")" = run ]; then
	vt_ask=1
else
	echo "check-upscale-vt: $vt_skip_line"
fi

status=0
UPSCALE_VT_ASK=$vt_ask ASAN_OPTIONS=symbolize=0:abort_on_error=0 perl -e 'alarm shift; exec @ARGV or exit 127' \
	"$bound" "${tmp:?}/upscale_vt_test" > "${tmp:?}/run.out" 2>&1 || status=$?

sed 's/^/upscale_vt_test: /' "${tmp:?}/run.out"

if [ "$status" = 142 ]; then
	echo "check-upscale-vt: the host test outlived its $bound s bound and was stopped"
	exit 1
fi

if [ "$status" != 0 ]; then
	echo "check-upscale-vt: the host test failed (exit $status)"
	exit 1
fi

last=$(tail -n 1 "${tmp:?}/run.out")

case $last in
	*" passed, 0 failed") ;;
	*)
		echo "check-upscale-vt: the host test printed no result line"
		exit 1
		;;
esac

echo "check-upscale-vt: OK ($last)" && _ok=1
