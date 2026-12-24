# tests/lib/cases.sh -- a self-test runs every case it defines (TASK320).
# Sourced by check-bench, check-grant and check-bounded-run: a case missing
# from a hand-kept list never runs, and its check still says ok.

# cases_called <file> <prefix> [<list>]: every function <prefix>... that
# <file> defines at the start of a line is a case that runs: a word of
# <list>, or, with no list, named outside comments on a line that is not its
# own definition; or a part of one ("parts <test> <part>..." runs
# <test>_<part>).
# Here-documents are not read. In the same pass <file> gets one more function,
# <prefix>unlisted, that nothing calls: it alone must be found, so a rule that
# sees nothing fails too. False, with one line, otherwise.
cases_called() {
	_cc_o=$({ cat "$1" && echo "${2}unlisted() { :; }"; } | awk -v p="$2" -v l="${3:-}" '
		function words(s,   n, i, a) {
			n = split(s, a, /[^A-Za-z0-9_]+/)
			for (i = 1; i <= n; i++) called[a[i]] = 1
		}
		BEGIN { words(l) }
		here != "" { if ($0 == here) here = ""; next }
		/^[ \t]*#/ { next }
		match($0, /<< *[^A-Za-z0-9 ]?[A-Z_]+/) { here = substr($0, RSTART, RLENGTH); gsub(/[^A-Z_]/, "", here) }
		match($0, /parts [a-z0-9_]+( [a-z0-9_]+)+/) {
			n = split(substr($0, RSTART, RLENGTH), a, " ")
			for (i = 3; i <= n; i++) called[a[2] "_" a[i]] = 1
		}
		index($0, p) == 1 && match($0, /^[A-Za-z0-9_]+\(\)/) { def[substr($0, 1, RLENGTH - 2)] = 1; next }
		l == "" { sub(/[ \t]# .*/, ""); words($0) }
		END { for (f in def) if (!(f in called)) print f }') || _cc_o="${_cc_o:-} (the file was not read)"
	[ "$_cc_o" != "${2}unlisted" ] || return 0
	echo "${1##*/}: defined, and never run: $(printf '%s\n' "$_cc_o" | grep -vx "${2}unlisted" | sort | tr '\n' ' ')(${2}unlisted, which this adds, must be found, and alone)"
	return 1
}
