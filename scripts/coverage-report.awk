# The report of scripts/coverage.sh, as an awk program over the per-file
# summary "<path> <lines> <missed>" (one line a file). Kept in one file so
# scripts/coverage.sh and tests/check-coverage-floor.sh print and read the
# same format (FIX305): a change here that scripts/coverage-check.sh cannot
# read fails that check. Rows are "<name> <lines> <covered> <pct>%", the
# top-level rows end in "/**", the last line is
# "TOTAL <pct>% of <lines> lines (<covered> covered)".
function dir(p) { sub(/\/[^\/]*$/, "", p); return p }
function top(p,  a) { split(p, a, "/"); return a[1] "/" a[2] }
{
	d = dir($1); t = top($1)
	lines[d] += $2; missed[d] += $3
	tl[t] += $2; tm[t] += $3
	all += $2; allm += $3
}
function pct(l, m) { return l ? 100 * (l - m) / l : 0 }
END {
	printf "  %-28s %8s %8s %8s\n", "directory", "lines", "covered", "percent"
	n = 0
	for (d in lines) keys[n++] = d
	for (i = 0; i < n; i++)
		for (j = i + 1; j < n; j++)
			if (keys[j] < keys[i]) { s = keys[i]; keys[i] = keys[j]; keys[j] = s }
	for (i = 0; i < n; i++)
		printf "  %-28s %8d %8d %7.2f%%\n", keys[i], lines[keys[i]], lines[keys[i]] - missed[keys[i]], pct(lines[keys[i]], missed[keys[i]])
	print "  by top-level directory:"
	n = 0
	for (d in tl) tk[n++] = d
	for (i = 0; i < n; i++)
		for (j = i + 1; j < n; j++)
			if (tk[j] < tk[i]) { s = tk[i]; tk[i] = tk[j]; tk[j] = s }
	for (i = 0; i < n; i++)
		printf "  %-28s %8d %8d %7.2f%%\n", tk[i] "/**", tl[tk[i]], tl[tk[i]] - tm[tk[i]], pct(tl[tk[i]], tm[tk[i]])
	printf "TOTAL %.2f%% of %d lines (%d covered)\n", pct(all, allm), all, all - allm
}
