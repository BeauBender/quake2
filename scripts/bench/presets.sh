#!/bin/bash
# scripts/bench/presets.sh: times the graphics presets (TASK354, TASK374) and prints one table.
#
# Usage: presets.sh --take-screen <commit> [<case>...]
#   It takes the whole screen, for about 55 minutes (all nine cases, an estimate; 3.6 hours at most by
#   the bounds of its runs, pre-warms and waits for a quiet Mac, after the build): the game starts and
#   ends again and again, and nobody may use the keyboard or the mouse. --take-screen says that they know.
#   <case> is the name of a scripts/bench/cases/preset-5k-<case>.case; with none, every one runs.
#   BENCH_Q2_BASEDIR names the game data (docs/runbook/TASK354.md).
#
# Each case is a bench.sh baseline put, all inside one hold of the bench lock; one that has a
# baseline at the commit is left out. The first case bench.sh refuses ends the set. The table
# has the cases up to there that have a baseline, measured now or before.
#
# Exit status: 0 every case has its baseline; 2 a usage error, and nothing ran; else bench.sh's
# for the case that ended the set: 3 a run was refused or failed, 1 a run was not quiet, 75 the
# wait for the lock ran out. An interrupt (Ctrl-C too) ends it with 143 and no table; the cases
# finished before it keep their baselines.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
export LC_ALL=C
here=$(cd "$(dirname "$0")" && pwd -P) && cd "$here/../.." || exit 2
bench() { "$here/bench.sh" "$@"; }
if [ "${1:-}" != --take-screen ] || [ $# -lt 2 ]; then
	sed -n '/^# Usage: /,/^#$/s/^# \{0,1\}//p' "$here/presets.sh" >&2
	exit 2
fi
# the commit by its id: HEAD may move while the set runs
commit=$(git rev-parse -q --verify "$2^{commit}") || { echo "presets: no commit $2" >&2; exit 2; }
shift 2
if [ $# -eq 0 ]; then
	for f in "$here"/cases/preset-5k-*.case; do
		f=${f##*/preset-5k-}
		set -- "$@" "${f%.case}"
	done
fi
for c; do bench case "preset-5k-$c" > /dev/null || exit 2; done
if [ -z "${PRESETS_LOCKED:-}" ]; then
	# the quiet marker lasts an hour by default, and the set may take longer
	export PRESETS_LOCKED=1 BENCH_QUIET_TTL="${BENCH_QUIET_TTL:-14400}"
	exec "$here/bench.sh" lock run --quiet presets -- "$here/presets.sh" --take-screen "$commit" "$@"
fi

# row <case>: its row, from the run files of its baseline; nothing without one
row() {
	files=()
	while IFS= read -r f; do files+=("$f"); done < <(bench baseline runs "preset-5k-$1" "$commit")
	[ ${#files[@]} -eq 0 ] || awk -F= -v c="$1" '
		function med(k,   i, j, n, t, a) {
			n = split(v[k], a, " ")
			for (i = 2; i <= n; i++) for (j = i; j > 1 && a[j - 1] + 0 > a[j] + 0; j--) { t = a[j]; a[j] = a[j - 1]; a[j - 1] = t }
			return n ? (a[int((n + 1) / 2)] + a[int(n / 2) + 1]) / 2 : "-"
		}
		{ v[$1] = v[$1] " " $2 }
		END {
			f = med("metric.fps")
			printf "%-20s %-20s %8s %11s %10s %8s\n", c, substr(v["metric.fps"], 2), (f > 0 ? sprintf("%.2f", 1000 / f) : "-"),
				med("metric.presented_rate"), med("metric.drawable_w") "x" med("metric.drawable_h"), med("freq.gpu.mhz")
		}' "${files[@]}"
}

st=0
seen=()
for c; do
	seen+=("$c")
	bench baseline get "preset-5k-$c" "$commit" > /dev/null 2>&1 && continue
	bench baseline put "preset-5k-$c" "$commit" || { st=$?; echo "presets: stopped at the case $c: bench.sh ended with status $st" >&2; break; }
done
# ms/frame and what follows are medians of the runs; presented/s leaves out the frames drawn with no drawable to show them
printf '%-20s %-20s %8s %11s %10s %8s\n' case 'fps of each run' ms/frame presented/s drawn 'gpu MHz'
for c in "${seen[@]}"; do row "$c"; done
_ok=1
exit "$st"
