#!/bin/sh
# Invariant: the pin scenario format has one reader (FIX122, AR-13).
#
# A pin scenario (scripts/pins/scenarios/*.cfg) is read on five paths: the
# record of scripts/pins.sh (build_args), "scripts/pins.sh scenario-args",
# the quake2 adapter of the bench harness (q2_scenario_args in
# scripts/bench/adapters/quake2.sh) and the MetalFX report generator
# (parse_scenario and scenario_cvars in scripts/metalfx-report/mfx.py).
# Every refusal of the format lives in scenario_sets in scripts/pins.sh;
# the adapter and the generator call scenario-args and keep no list of
# their own. On a copy of scripts/ this fails when
# - refuse: a reader accepts a refuse case of scripts/pins/scenario-cases.txt
#   (the pin selftest's own cases, which hold the card's: basedir, game,
#   datadir, cfgdir, cddir, pins_*, ".." in a value, a value starting with
#   "-" that is not a number, and every line that is not
#   "set <cvar> <value>");
# - accept: a reader refuses an accept case or a scenario of the tree, or
#   passes on other cvars or values than the file's set lines;
# - closed: a scenario file that is missing is not refused by every reader,
#   or the adapter or the generator does not refuse a scenario when the
#   shared reader is missing, exits non-zero (even with good output), or
#   prints a line that is not "<cvar> <value>";
# - shared: a cvar name added to the shared reader's refusals (a canary) is
#   not refused by every reader, as when one keeps a private copy of the
#   rules;
# - argcount: the record of a scenario of the tree, seeded with the trace on,
#   would start the engine with more arguments than MAX_NUM_ARGVS in
#   src/common/argproc.c of the same tree, which the engine refuses at once,
#   or the dry run prints fewer words than any real record line (FIX198);
# - argsame: the pins selftest's count (st_argcount) differs from argcount's
#   for a scenario;
# - mfxlimit: MAX_ENGINE_ARGS in scripts/metalfx-report/mfx.py is not
#   MAX_NUM_ARGVS less one;
# - logline: the pins selftest's case of the log-line key fails: a record, a
#   replay or a compare passes though a log lacks the text its scenario names,
#   or fails though the log holds it (FIX357).
# Then it runs its mutants, each a change to a copy that the test named
# must catch.
#
# Usage: tests/check-scenario-parsers.sh [root]   (root defaults to the repo;
# the cases are always this checkout's). Needs bash and python3; no engine
# and no game data.
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
export LC_ALL=C

here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "${1:-$here}" && pwd -P) || exit 1
me=check-scenario-parsers
cases=$here/scripts/pins/scenario-cases.txt
tab=$(printf '\t')
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-scenario-parsers.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
# dash runs no EXIT trap on a signal: the scratch directory goes on INT and TERM too
trap 'rm -rf "${tmp:?}"; exit 130' INT
trap 'rm -rf "${tmp:?}"; exit 143' TERM
for t in bash python3 awk; do
	command -v "$t" > /dev/null 2>&1 || {
		echo "$me: FAIL: no $t"
		exit 1
	}
done
[ -f "$cases" ] || {
	echo "$me: FAIL: no $cases"
	exit 1
}

bad=0
fail() {
	echo "$me: FAIL: $*"
	bad=1
}

# lit <file> <old> <new>: replaces each <old> in <file> by <new>, literally;
# fails when there is none
lit() {
	LIT_OLD=$2 LIT_NEW=$3 awk 'BEGIN { o = ENVIRON["LIT_OLD"]; n = ENVIRON["LIT_NEW"] }
		{ p = index($0, o); if (p) { $0 = substr($0, 1, p - 1) n substr($0, p + length(o)); c++ } print } END { exit !c }' \
		"$1" > "$1.new" && mv "$1.new" "$1"
}

# tree <dir> [<from>]: a copy of <from>'s (default: root's) scripts/ in <dir>, with links to its src/ and tests/
tree() {
	rm -rf "${1:?}"
	mkdir -p "$1"
	cp -R "${2:-$root}/scripts" "$1/scripts"
	# src/ and tests/ are links to the source's, but for the files of src/common: lit
	# replaces a file by a new one and never writes through a link, so a mutant of
	# argproc.c changes the copy's link only. The pins selftest, which t_argsame runs
	# on the copy, builds its trace scanner from them.
	mkdir -p "$1/src/common"
	for _e in "${2:-$root}"/src/*; do
		[ "$(basename "$_e")" = common ] || ln -s "$_e" "$1/src/$(basename "$_e")"
	done
	for _e in "${2:-$root}"/src/common/*; do
		ln -s "$_e" "$1/src/common/$(basename "$_e")"
	done
	ln -s "${2:-$root}/tests" "$1/tests"
}

# readers <tree> <list> <out>: runs each reader of <tree> on each file of
# <list> (one path a line). <out>/<reader>.<n> is "ok" then the
# "<cvar> <value>" lines it passes on (mfxcvars: the cvar names, sorted),
# or "refused" then why, or "error" then what failed otherwise.
readers() {
	_t=$1 _l=$2 _o=$3
	rm -rf "${_o:?}"
	mkdir -p "$_o/btmp"
	printf '#!/bin/sh\nexit 0\n' > "$_o/eng"
	chmod +x "$_o/eng"
	_n=0
	while IFS= read -r _f; do
		_n=$((_n + 1))
		if /bin/bash "$_t/scripts/pins.sh" scenario-args "$_f" > "$_o/p" 2> "$_o/e"; then
			{ echo ok; cat "$_o/p"; } > "$_o/pins.$_n"
		else
			{ echo refused; cat "$_o/e"; } > "$_o/pins.$_n"
		fi
		# the record's own path, as a dry run of a scenario of the tree
		_s=$_t/scripts/pins/scenarios/zzqcase.cfg
		rm -f "$_s"
		[ ! -f "$_f" ] || cp "$_f" "$_s"
		if PINS_BIN="$_o/eng" PINS_STORE="$_o/store" PINS_DRYRUN=1 /bin/bash "$_t/scripts/pins.sh" record soft zzqcase > "$_o/p" 2> "$_o/e"; then
			{
				echo ok
				awk '{ for (i = 1; i <= NF && $i != "-portable"; i++) ;
					for (i++; i + 2 <= NF && $i == "+set" && $(i + 1) != "vid_renderer"; i += 3) print $(i + 1), $(i + 2) }' "$_o/p"
			} > "$_o/record.$_n"
		else
			{ echo refused; cat "$_o/e"; } > "$_o/record.$_n"
		fi
		rm -f "$_s"
	done < "$_l"
	(
		BENCH_ROOT=$_t/scripts/bench
		. "$BENCH_ROOT/core/common.sh" || exit 1
		. "$BENCH_ROOT/adapters/quake2.sh" || exit 1
		BENCH_TMP=$_o/btmp
		_n=0
		while IFS= read -r _f; do
			_n=$((_n + 1))
			Q2_ARGS=$_o/q2args
			: > "$Q2_ARGS"
			if q2_scenario_args "$_f" 2> "$_o/e"; then
				{
					echo ok
					awk 'NR % 3 == 1 { if ($0 != "+set") { print "not +set: " $0; exit 1 } next }
						NR % 3 == 2 { k = $0; next } { print k " " $0 }' "$Q2_ARGS"
				} > "$_o/adapter.$_n"
			else
				{ echo refused; cat "$_o/e"; } > "$_o/adapter.$_n"
			fi
		done < "$_l"
	) > "$_o/adapter.log" 2>&1 || fail "the adapter of $_t could not be loaded: $(cat "$_o/adapter.log")"
	python3 -I -c '
import importlib.util, sys
t, o, l = sys.argv[1:4]
spec = importlib.util.spec_from_file_location("mfx", t + "/scripts/metalfx-report/mfx.py")
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
with open(l) as f:
    files = f.read().split("\n")[:-1]
for n, p in enumerate(files, 1):
    for name, fn in (("mfx", lambda: "".join("%s %s\n" % kv for kv in m.parse_scenario(p))),
                     ("mfxcvars", lambda: "".join(c + "\n" for c in sorted(m.scenario_cvars(p))))):
        try:
            r = "ok\n" + fn()
        except m.Refuse as e:
            r = "refused\n%s\n" % e
        except Exception as e:
            r = "error\n%r\n" % e
        with open("%s/%s.%d" % (o, name, n), "w") as w:
            w.write(r)
' "$_t" "$_o" "$_l" > "$_o/mfx.log" 2>&1 || fail "mfx.py of $_t could not be loaded: $(cat "$_o/mfx.log")"
}

# want <out> <n> <verdict> <what> <reader>...: each reader's verdict on file <n>
want() {
	_wo=$1 _wn=$2 _wv=$3 _ww=$4
	shift 4
	for _r; do
		_got=$(sed -n 1p "$_wo/$_r.$_wn" 2> /dev/null)
		[ "$_got" = "$_wv" ] || fail "$_r: $_ww must be ${_wv}, got ${_got:-nothing}: $(sed -n 2p "$_wo/$_r.$_wn" 2> /dev/null)"
	done
}

all="pins record adapter mfx mfxcvars"

# t_refuse <tree>: every refuse case is refused by every reader
t_refuse() {
	bad=0
	: > "$tmp/l-refuse"
	_i=0
	while IFS= read -r _c || [ -n "$_c" ]; do
		case $_c in
		'' | '#'*) continue ;;
		refuse"$tab"*) ;;
		accept"$tab"*) continue ;;
		*)
			fail "scenario-cases.txt: not '<refuse|accept><tab><line>': $_c"
			continue
			;;
		esac
		_i=$((_i + 1))
		printf 'set timedemo 1\n%s\n' "${_c#*"$tab"}" > "$tmp/refuse-$_i.cfg"
		echo "$tmp/refuse-$_i.cfg" >> "$tmp/l-refuse"
	done < "$cases"
	[ "$_i" -ge 30 ] || fail "scenario-cases.txt holds $_i refuse cases"
	readers "$1" "$tmp/l-refuse" "$tmp/o-refuse"
	_i=0
	while IFS= read -r _f; do
		_i=$((_i + 1))
		want "$tmp/o-refuse" "$_i" refused "the line '$(sed -n 2p "$_f")'" $all
	done < "$tmp/l-refuse"
	return $bad
}

# t_accept <tree>: every accept case and every scenario of the tree is
# accepted by every reader, which passes on just the file's set lines
t_accept() {
	bad=0
	: > "$tmp/l-accept"
	_i=0
	while IFS= read -r _c || [ -n "$_c" ]; do
		case $_c in accept"$tab"*) ;; *) continue ;; esac
		_i=$((_i + 1))
		printf 'set timedemo 1\n%s\n' "${_c#*"$tab"}" > "$tmp/accept-$_i.cfg"
		echo "$tmp/accept-$_i.cfg" >> "$tmp/l-accept"
	done < "$cases"
	[ "$_i" -ge 1 ] || fail "scenario-cases.txt holds no accept case"
	_k=0
	for _f in "$1"/scripts/pins/scenarios/*.cfg; do
		[ -f "$_f" ] || continue
		_k=$((_k + 1))
		echo "$_f" >> "$tmp/l-accept"
	done
	[ "$_k" -ge 20 ] || fail "the tree holds $_k scenarios"
	readers "$1" "$tmp/l-accept" "$tmp/o-accept"
	_i=0
	while IFS= read -r _f; do
		_i=$((_i + 1))
		want "$tmp/o-accept" "$_i" ok "$(basename "$_f")" $all
		{
			echo ok
			sed -n 's/^set //p' "$_f"
		} > "$tmp/want"
		{
			echo ok
			sed -n 's/^set \([^ ]*\) .*/\1/p' "$_f" | sort -u
		} > "$tmp/want-names"
		for _r in pins record adapter mfx; do
			cmp -s "$tmp/want" "$tmp/o-accept/$_r.$_i" || fail "$_r: $(basename "$_f") is passed on as: $(tr '\n' ' ' < "$tmp/o-accept/$_r.$_i")"
		done
		cmp -s "$tmp/want-names" "$tmp/o-accept/mfxcvars.$_i" || fail "mfxcvars: $(basename "$_f") gives: $(tr '\n' ' ' < "$tmp/o-accept/mfxcvars.$_i")"
	done < "$tmp/l-accept"
	return $bad
}

# t_closed <tree>: a missing scenario, and a shared reader that is missing,
# fails, or prints what is not "<cvar> <value>", are each refused
t_closed() {
	bad=0
	printf 'set timedemo 1\nset cl_gun 0\n' > "$tmp/good.cfg"
	echo "$tmp/no-such-scenario.cfg" > "$tmp/l-closed"
	readers "$1" "$tmp/l-closed" "$tmp/o-closed"
	want "$tmp/o-closed" 1 refused "a missing scenario" $all
	echo "$tmp/good.cfg" > "$tmp/l-good"
	tree "$tmp/t-closed" "$1"
	rm -f "$tmp/t-closed/scripts/pins.sh"
	readers "$tmp/t-closed" "$tmp/l-good" "$tmp/o-closed"
	want "$tmp/o-closed" 1 refused "a scenario with no scripts/pins.sh" adapter mfx mfxcvars
	# <what>|<the stub's commands>
	for _stub in 'a status of 1 with good output|printf "timedemo 1\\ncl_gun 0\\n"; exit 1' \
		'a "set" line|printf "timedemo 1\\nset cl_gun 0\\n"' \
		'a line of one word|printf "timedemo 1\\ncl_gun\\n"' \
		'two spaces|printf "timedemo 1\\ncl_gun  0\\n"' \
		'an empty line|printf "timedemo 1\\n\\ncl_gun 0\\n"' \
		'a capital|printf "timedemo 1\\nCl_gun 0\\n"' \
		'a leading space|printf " timedemo 1\\n"' \
		'no newline after the last line|printf "timedemo 1\\ncl_gun 0"; exit 0'; do
		printf '#!/bin/sh\n%s\n' "${_stub#*|}" > "$tmp/t-closed/scripts/pins.sh"
		readers "$tmp/t-closed" "$tmp/l-good" "$tmp/o-closed"
		want "$tmp/o-closed" 1 refused "a shared reader that gives ${_stub%%|*}" adapter mfx mfxcvars
	done
	return $bad
}

# t_shared <tree>: a canary added to the shared reader's refusals is refused
# by every reader, and accepted by each without it
t_shared() {
	bad=0
	printf 'set timedemo 1\nset zzqcanary 1\n' > "$tmp/canary.cfg"
	echo "$tmp/canary.cfg" > "$tmp/l-canary"
	readers "$1" "$tmp/l-canary" "$tmp/o-canary"
	want "$tmp/o-canary" 1 ok "the canary before it is refused" $all
	tree "$tmp/t-canary" "$1"
	lit "$tmp/t-canary/scripts/pins.sh" 'case $name in basedir|cddir|game|datadir|cfgdir)' 'case $name in basedir|cddir|game|datadir|cfgdir|zzqcanary)' ||
		{
			fail "the canary does not apply to scripts/pins.sh"
			return 1
		}
	readers "$tmp/t-canary" "$tmp/l-canary" "$tmp/o-canary"
	want "$tmp/o-canary" 1 refused "the canary the shared reader refuses" $all
	return $bad
}

# t_argcount <tree>: the record of each scenario of the tree fits the
# engine's command line. COM_InitArgv (src/common/argproc.c) stops the engine
# with "argc > MAX_NUM_ARGVS" when argc, the binary included, is above
# MAX_NUM_ARGVS; the record passes three words for each set line on top of its
# own. Each scenario is counted as a seeded dry run with the trace on, the
# most the driver adds (pins_record and pins_seed; under Metal the original look too, TASK382), from the words of the
# command line the dry run prints (no word of it holds a space: a scenario
# value cannot, and the scratch paths here hold none)
# ARGC_FLOOR: the fewest words of any real record line, rounded down. The driver's
# fixed words are the binary, the datadir, the demo, the trace and seed options
# and the three words of each set line on top of the scenario's own; the shortest
# seeded record line of the tree is 78 words (cinematic, dlights-lmcubic). A dry
# run cut well below that (a silent one counts 0) fails here.
ARGC_FLOOR=70
t_argcount() {
	bad=0
	_lim=$(sed -n 's/^#define MAX_NUM_ARGVS \([0-9][0-9]*\).*/\1/p' "$1/src/common/argproc.c")
	case $_lim in
	'' | *[!0-9]*)
		fail "cannot read MAX_NUM_ARGVS from $1/src/common/argproc.c"
		return 1
		;;
	esac
	_a=$tmp/argc
	rm -rf "${_a:?}"
	mkdir -p "$_a/gd/baseq2"
	printf '#!/bin/sh\nexit 0\n' > "$_a/eng"
	chmod +x "$_a/eng"
	_k=0 _worst=0 _wname=
	: > "$_a/counts"
	for _f in "$1"/scripts/pins/scenarios/*.cfg; do
		[ -f "$_f" ] || continue
		_k=$((_k + 1))
		_s=$(basename "$_f" .cfg)
		_d=demo1.dm2
		[ "$_s" != cinematic ] || _d=idlog.cin
		if ! PINS_BIN="$_a/eng" PINS_STORE="$_a/store" PINS_BASEDIR="$_a/gd" PINS_DEMO=$_d PINS_SEED=1 PINS_DRYRUN=1 \
			/bin/bash "$1/scripts/pins.sh" record metal "$_s" > "$_a/line" 2> "$_a/err"; then
			fail "the dry run of $_s failed: $(head -n 1 "$_a/err")"
			continue
		fi
		_n=$(awk '{ n += NF } END { print n + 0 }' "$_a/line")
		# a dry run that prints nothing counts 0 words and would pass the limit: a real record line is never short
		if [ "$_n" -lt "$ARGC_FLOOR" ]; then
			fail "$_s.cfg: the dry run printed $_n words, fewer than the $ARGC_FLOOR of any real record line"
			continue
		fi
		echo "$_s $_n" >> "$_a/counts"
		[ "$_n" -le "$_lim" ] || fail "$_s.cfg: the record's command line has $_n words, MAX_NUM_ARGVS is $_lim (the engine stops with 'argc > MAX_NUM_ARGVS')"
		if [ "$_n" -gt "$_worst" ]; then
			_worst=$_n
			_wname=$_s
		fi
	done
	[ "$_k" -ge 20 ] || fail "the tree holds $_k scenarios"
	echo "$me: argc: the most is $_worst of $_lim ($_wname), headroom $((_lim - _worst))"
	return $bad
}

# t_argsame <tree>: the pins selftest's own count (st_argcount, which runs
# on the tree's scripts/pins.sh) and t_argcount's give the same number of
# words for every scenario
t_argsame() {
	t_argcount "$1" > /dev/null || return 1
	_st=$tmp/argsame.out
	if ! BENCH_LOCK=0 /bin/bash "$1/scripts/pins.sh" selftest argcount > "$_st" 2>&1; then
		fail "the pins selftest case argcount failed: $(grep -m1 'FAIL' "$_st")"
		return 1
	fi
	sed -n 's/^ *argc-count \([^ ]*\) \([0-9][0-9]*\)$/\1 \2/p' "$_st" > "$tmp/argsame.st"
	if [ -s "$tmp/argsame.st" ] && cmp -s "$tmp/argsame.st" "$tmp/argc/counts"; then
		return 0
	fi
	fail "st_argcount and t_argcount count differently: $(diff "$tmp/argsame.st" "$tmp/argc/counts" | head -n 3 | tr '\n' '|')"
	return 1
}

# t_mfxlimit <tree>: the MetalFX generator's copy of the limit (MAX_ENGINE_ARGS,
# the arguments after the engine's own name) is MAX_NUM_ARGVS less one, read
# from the same tree
t_mfxlimit() {
	# each read must be exactly one number: a second definition or none is refused, never compared
	_lim=$(sed -n 's/^#define MAX_NUM_ARGVS \([0-9][0-9]*\).*/\1/p' "$1/src/common/argproc.c")
	_mfx=$(sed -n 's/^MAX_ENGINE_ARGS = \([0-9][0-9]*\).*/\1/p' "$1/scripts/metalfx-report/mfx.py")
	case $_lim in
	'' | *[!0-9]*)
		fail "cannot read exactly one MAX_NUM_ARGVS from argproc.c ('$_lim')"
		return 1
		;;
	esac
	case $_mfx in
	'' | *[!0-9]*)
		fail "cannot read exactly one MAX_ENGINE_ARGS from mfx.py ('$_mfx')"
		return 1
		;;
	esac
	if [ "$_mfx" -ne $((_lim - 1)) ]; then
		fail "mfx.py MAX_ENGINE_ARGS is $_mfx but argproc.c MAX_NUM_ARGVS is $_lim (it must be one less)"
		return 1
	fi
	return 0
}

# t_logline <tree>: the pins selftest's case of the key that names a text the engine's log must hold (st_log_line)
t_logline() {
	bad=0
	BENCH_LOCK=0 /bin/bash "$1/scripts/pins.sh" selftest log_line > "$tmp/logline.out" 2>&1 ||
		fail "the pins selftest case log_line failed: $(grep -m1 'FAIL' "$tmp/logline.out")"
	return $bad
}

# t_fallback <tree>: the pins selftest's case of the lines that say what was not drawn (st_fallback_line)
t_fallback() {
	bad=0
	BENCH_LOCK=0 /bin/bash "$1/scripts/pins.sh" selftest fallback_line > "$tmp/fallback.out" 2>&1 ||
		fail "the pins selftest case fallback_line failed: $(grep -m1 'FAIL' "$tmp/fallback.out")"
	return $bad
}

# ---- the tree ----------------------------------------------------------
tree "$tmp/real"
failed=
for _test in t_refuse t_accept t_closed t_shared t_argcount t_argsame t_mfxlimit t_logline t_fallback; do
	if "$_test" "$tmp/real"; then
		echo "$me: ok   $_test"
	else
		echo "$me: FAIL $_test"
		failed="$failed $_test"
	fi
done
if [ -n "$failed" ]; then
	echo "$me: failed:$failed"
	exit 1
fi
[ "$root" = "$here" ] || {
	echo "$me: ok ($root; no mutants)"
	_ok=1
	exit 0
}

# ---- the mutants: each must fail the test named ------------------------
# A mutant's tree is a copy of scripts/ whose src/ and tests/ paths are links into
# the real tree (see tree()). A mutant must replace a file by writing a new file and
# running mv (lit does), never by editing in place (sed -i, >>): that would write
# through the link into the real tree.
# own <tree> <file>: the directories of <file>, a path under src/, become the tree's own, with links to
# their entries, so that a file there is a link that lit replaces and not one of the real tree
own() {
	_d=$1/src
	_p=${2#src/}
	while [ "$_p" != "${_p#*/}" ]; do
		_d=$_d/${_p%%/*}
		_p=${_p#*/}
		[ -L "$_d" ] || continue
		_r=$(readlink "$_d")
		rm "$_d" && mkdir "$_d" && ln -s "$_r"/* "$_d/" || return 1
	done
}
# mutant <name> <file under scripts/, or src/...> <old> <new> <test> [<copy of pins.sh>]
mfail=0
nmut=0
mutant() {
	nmut=$((nmut + 1))
	_m=$tmp/mutant-$1
	tree "$_m"
	if [ -n "${6:-}" ]; then
		cp "$_m/scripts/pins.sh" "$_m/scripts/$6"
	fi
	_f=$_m/scripts/$2
	case $2 in src/*)
		own "$_m" "$2" || exit 1
		_f=$_m/$2
		;;
	esac
	lit "$_f" "$3" "$4" || {
		echo "$me: FAIL: mutant $1 does not apply to $2"
		mfail=1
		return
	}
	if "$5" "$_m" > "$tmp/mutant-$1.out" 2>&1; then
		echo "$me: FAIL: mutant $1 passed $5; the test does not catch it"
		mfail=1
		return
	fi
	echo "$me: mutant $1: caught by $5 ($(grep -m1 'FAIL: ' "$tmp/mutant-$1.out" | sed "s/^$me: FAIL: //"))"
}
mutant mfx-allows-basedir metalfx-report/mfx.py 'if p.returncode != 0:' \
	'if p.returncode != 0 and b" basedir " not in p.stderr:' t_refuse
mutant mfx-cvars-own-parse metalfx-report/mfx.py 'return set(k for k, _ in parse_scenario(path))' \
	'return set(l.split()[1] for l in open(path) if l.startswith("set ") and len(l.split()) == 3)' t_refuse
mutant dotdot-dropped pins.sh "case \$value in *..*) die \"\$label line \$n: the value must not contain '..': \$value\";; esac" ':' t_refuse
mutant mfx-skips-malformed metalfx-report/mfx.py \
	"raise Refuse(\"scripts/pins.sh scenario-args gave a line that is not '<cvar> <value>' for %s: %r\" % (path, line[:100]))" \
	'continue' t_closed
mutant mfx-ignores-status metalfx-report/mfx.py 'if p.returncode != 0:' 'if False:' t_closed
mutant adapter-skips-malformed bench/adapters/quake2.sh "*' '*' '* | ' '* | *' ') _qa_k= ;;" "*' '*' '* | ' '* | *' ') continue ;;" t_closed
mutant adapter-ignores-status bench/adapters/quake2.sh 'if ! /bin/bash "${BENCH_ROOT:?}/../pins.sh" scenario-args "$1" > "$_qa_out" 2> "$_qa_err"; then' \
	'if ! { /bin/bash "${BENCH_ROOT:?}/../pins.sh" scenario-args "$1" > "$_qa_out" 2> "$_qa_err" || :; }; then' t_closed
mutant adapter-private-copy bench/adapters/quake2.sh '/bin/bash "${BENCH_ROOT:?}/../pins.sh" scenario-args' \
	'/bin/bash "${BENCH_ROOT:?}/adapters/pins-copy.sh" scenario-args' t_shared bench/adapters/pins-copy.sh
mutant mfx-private-copy metalfx-report/mfx.py 'reader = os.path.join(ROOT, "scripts", "pins.sh")' \
	'reader = os.path.join(HERE, "pins-copy.sh")' t_shared metalfx-report/pins-copy.sh
mutant record-private-rules pins.sh 'sets=$(scenario_sets "$scen_dir/$scenario.cfg" "$scenario.cfg") || exit 1' \
	'sets=$(sed -n "s/^set //p" "$scen_dir/$scenario.cfg")' t_refuse
# rt-all-metalfx2 with the ten lines that restate a default put back, as it was committed first: 141 words
mutant argc-restated-defaults pins/scenarios/rt-all-metalfx2.cfg 'set r_rt_temporal 0' "$(printf '%s\n' \
	'set r_rt_shadows_show 0' 'set r_rt_ao_range 128' 'set r_rt_ao_min 0.4' 'set r_rt_ao_show 0' \
	'set r_rt_sunscale 0.35' 'set r_rt_sunfloor 0.5' 'set r_rt_sun_show 0' 'set r_rt_water_normal 0.08' \
	'set r_rt_water_reflect 0.5' 'set r_rt_water_show 0' 'set r_rt_temporal 0')" t_argcount
mutant argc-dryrun-silent pins.sh 'if [ -n "${PINS_DRYRUN:-}" ]; then echo "$bin ${engine_args[*]}"; return 0; fi' \
	'if [ -n "${PINS_DRYRUN:-}" ]; then return 0; fi' t_argcount
mutant argc-st-unseeded pins.sh 'line=$(PINS_SEED=1 PINS_DEMO=$d' 'line=$(PINS_DEMO=$d' t_argsame
mutant argc-limit-moved ../src/common/argproc.c '#define MAX_NUM_ARGVS 144' '#define MAX_NUM_ARGVS 146' t_mfxlimit
mutant mfx-limit-doubled metalfx-report/mfx.py 'MAX_ENGINE_ARGS = 143' "$(printf '%s\n' 'MAX_ENGINE_ARGS = 143' 'MAX_ENGINE_ARGS = 143')" t_mfxlimit
mutant argc-limit-doubled ../src/common/argproc.c '#define MAX_NUM_ARGVS 144' "$(printf '%s\n' '#define MAX_NUM_ARGVS 144' '#define MAX_NUM_ARGVS 144')" t_mfxlimit
# FIX357: the log-line key
mutant logline-record-passes pins.sh 'if [ -z "$reason" ]; then judge_log "$out/engine.log" "$scenario" "the engine"; fi' ':' t_logline
mutant logline-reference-unread pins.sh 'judge_log "$ref_dir/engine.log" "$scenario" "the reference $ref_dir"' ':' t_logline
mutant logline-candidate-unread pins.sh '[ -n "$reason" ] || judge_log "$cand/engine.log" "$scenario" "the candidate $cand"' ':' t_logline
mutant logline-pattern pins.sh 'grep -qF -e "$want" "$1"' 'grep -q -e "${want%%:*}" "$1"' t_logline
mutant logline-refuses-all pins.sh 'grep -qF -e "$want" "$1"' 'grep -qxF -e "$want" "$1"' t_logline
mutant logline-scenario-without pins/scenarios/models-md5.cfg '// log-line r_md5: ' '// r_md5: ' t_logline
# FIX362: the table of the lines that say what drew
mutant feature-loader-line pins/scenarios/models-md5.cfg ': drawn from its MD5' ': MD5 loaded' t_logline
mutant feature-stage-without pins/scenarios/rt-water-stage1.cfg '// log-line ref_metal' '// ref_metal' t_logline
mutant feature-other-effect pins/scenarios/rt-water-stage1.cfg '// log-line ref_metal: rt water' '// log-line ref_metal: rt shadows' t_logline
mutant feature-other-route pins/scenarios/retro.cfg 'drawn in one pass, through framebuffer fetch' 'drawn in two passes, through a scratch target' t_logline
mutant feature-table-md5 pins.sh "feature_lines='r_md5 on|" "feature_lines='r_md5x on|" t_logline
mutant feature-table-stage pins.sh 'r_rt_stage one||' 'r_rt_stagex one||' t_logline
mutant feature-table-one pins.sh 'r_presentation retro|r_retro_filter off|' 'r_presentationx retro|r_retro_filter off|' t_logline
mutant feature-table-two pins.sh 'r_presentation retro|r_retro_filter on|' 'r_presentationx retro|r_retro_filter on|' t_logline
mutant feature-text-value pins.sh 'if [[ $v =~ $num ]]; then' 'case $v in 1|2) ;; *) v=0;; esac; if [[ $v =~ $num ]]; then' t_logline
# FIX368: the number a text starts with, not the whole text alone
mutant feature-number-whole pins.sh '"${BASH_REMATCH[0]}"' '"$v"' t_logline
mutant feature-number-inside pins.sh "num='^[-+]?(" "num='[-+]?(" t_logline
mutant feature-number-hex-point pins.sh '[.]?[0-9a-fA-F]*|[.][0-9a-fA-F]+)' '[.]?[0-9a-fA-F]*)' t_logline
mutant feature-on-above-one pins.sh 'if (r == "on") exit !(v != 0)' 'if (r == "on") exit !(v >= 1)' t_logline
mutant feature-stage-any pins.sh 'if (r == "one") exit !((v >= 1) &&' 'if (r == "one") exit !((v != 0) &&' t_logline
mutant feature-effect-off pins.sh '! cvar_reads "$cfg" "r_rt_$fx" effect || pat=' 'pat=' t_logline
mutant feature-double pins.sh 'BEGIN { v = f32(v + 0)' 'BEGIN { v += 0' t_logline
mutant feature-any-line pins.sh 'case $want in ${pat}) ;;' 'case $want in ?*) ;;' t_logline
# FIX365: the lines that say that something was not drawn, and the cvars that need none
mutant fallback-row-first pins.sh "fallback_lines='r_metalfx r_metalfx_scale|the view is stretched" "fallback_lines='r_metalfx r_metalfx_scale|the view was stretched" t_fallback
mutant fallback-row-changed pins.sh 'r_rt_sun|; no sun' 'r_rt_sun|; no suns' t_fallback
mutant fallback-source-reworded src/client/refresh/metal/rm_metalfx.c '"%dx%d to %dx%d; the view is stretched"' '"%dx%d to %dx%d; the view is scaled"' t_fallback
mutant fallback-source-comments pins.sh 'if (t == "/*") c = 1; else if' 'if' t_fallback
mutant fallback-source-line-comments pins.sh 'if (t == "//") break' '' t_fallback
mutant fallback-unread pins.sh '[ -z "$said" ] || { reason=' '[ -n "" ] || : || { reason=' t_fallback
mutant fallback-no-log pins.sh '[ -f "$1" ] || { reason="$3 has no engine.log' '[ -f "$1" ] || return 0 || { reason="$3 has no engine.log' t_fallback
mutant fallback-record pins.sh 'if [ -z "$reason" ]; then judge_log "$out/engine.log" "$scenario" "the engine"; fi' ':' t_fallback
mutant fallback-replay pins.sh '[ -n "$reason" ] || judge_log "$out/engine.log" "$scenario" "the engine"' ':' t_fallback
mutant fallback-cut pins.sh 'if (cut != "") look(cut $0)' '' t_fallback
mutant fallback-cut-kept pins.sh 'else if (p == 0) cut = ""' '' t_fallback
mutant fallback-any-part pins.sh 'if (index(x[j], t[i])) w[j] = ' 'w[j] = ' t_fallback
mutant fallback-line-skipped pins.sh 'for (j in w) while (p = index(l, w[j])) l = substr(l, 1, p - 1) "\n" substr(l, p + length(w[j]))' 'for (j in w) if (index(l, w[j])) return' t_fallback
mutant fallback-one-line pins.sh 'for (j = 1; j <= m; j++) if' 'for (j = 1; j <= 2; j++) if' t_fallback
mutant judgelog-status pins.sh '{ echo "pins: $reason"; exit 3; }' 'echo "pins: $reason"' t_fallback
mutant fallback-undeclared-mode pins/scenarios/world-metalfx3.cfg '// log-line ref_metal' '// ref_metal' t_fallback
mutant fallback-undeclared-interp pins/scenarios/world-metalfx-interp.cfg '// log-line ref_metal' '// ref_metal' t_fallback
mutant fallback-cvar-forgotten pins.sh 'r_rt_gunshadow|puts' 'r_rt_gunshadows|puts' t_fallback
mutant fallback-source-unsearched pins.sh '[ "$rc" -le 1 ] ||' '[ "$rc" -le 2 ] ||' t_fallback
mutant fallback-cvar-passed pins.sh 'and no reason in no_fallback"; bad=1' 'and no reason in no_fallback"' t_fallback
mutant fallback-cvar-unset pins.sh 'which no scenario sets"; bad=1' 'which no scenario sets"' t_fallback
mutant fallback-cvar-twice pins.sh 'and has a line too"; bad=1' 'and has a line too"' t_fallback
# FIX373: a message of the renderer that says so is in one of the two tables
mutant fallback-new-message src/client/refresh/metal/rm_rtgate.c '"ref_metal: A/B: A: your settings"' '"ref_metal: rt gi: " "no pipeline; no bounce light"' t_fallback
mutant fallback-new-passed pins.sh 'if (r == "" && !a) {' 'if (0) {' t_fallback
mutant fallback-new-status pins.sh 'exit bad }'"'"' "$1"' '}'"'"' "$1"' t_fallback
mutant fallback-new-word pins.sh '[a-z]+n\047t|' '' t_fallback
mutant fallback-new-escape pins.sh 'gsub(/\\./, " ", l)' '' t_fallback
mutant fallback-new-apart pins.sh '{ f = FILENAME;' '{ out(); f = FILENAME;' t_fallback
mutant fallback-new-macro pins.sh 'if (substr(l, 1, RSTART - 1) ~ /[^A-Za-z0-9_@ \t]/) out()' 'if (substr(l, 1, RSTART - 1) ~ /[^@ \t]/) out()' t_fallback
mutant fallback-new-spliced pins.sh 'if (sub(/\\$/, "", l)) { cut = l; next }' '' t_fallback
mutant fallback-new-line-end pins.sh '{ if (l ~ /[^A-Za-z0-9_@ \t]/) out(); break }' 'break' t_fallback
mutant fallback-new-words pins.sh 'nothing|cannot' 'cannot' t_fallback
mutant fallback-new-case pins.sh 'l = tolower(substr($0, index($0, ": ") + 2));' 'l = substr($0, index($0, ": ") + 2);' t_fallback
mutant fallback-new-left pins.sh 'word = "(^|[^a-z])(' 'word = "(' t_fallback
mutant fallback-new-right pins.sh 'drawn as)([^a-z]|$)"' 'drawn as)"' t_fallback
mutant fallback-may-inside pins.sh 'index($0, ": \"" may[i])' 'index($0, may[i])' t_fallback
mutant fallback-may-forgotten pins.sh 'ref_metal: the GPU still holds every frame slot after %ld ms, skipping a frame|' 'ref_metal: the GPU holds every frame slot|' t_fallback
mutant fallback-may-unused pins.sh 'if (!used[i]) {' 'if (0) {' t_fallback
mutant fallback-may-caught pins.sh 'if (r != "") { print' 'if (0) { print' t_fallback
[ "$mfail" -eq 0 ] || {
	echo "$me: a mutant survived or did not apply"
	exit 1
}
echo "$me: ok (9 tests, $nmut mutants caught)" && _ok=1
