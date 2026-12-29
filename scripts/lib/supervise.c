/*
 * scripts/lib/supervise.c -- the harness's process supervisor (TASK218).
 *
 *   supervise [--timeout S] [--grace S] [--after-kill S] [--events FD]
 *             [--name LABEL] [--stopped S] -- cmd args...
 *
 * Runs cmd as the leader of a process group of its own (posix_spawn with
 * POSIX_SPAWN_SETPGROUP, every signal at its default, an empty mask) and
 * owns its reap: the leader stays unreaped (waitid with WNOWAIT) until no
 * other member of its group is left, so its pid, and so the group's id,
 * cannot go to another process while anything of the group runs. One
 * kqueue watches the leader and every member it can see (EVFILT_PROC,
 * NOTE_EXIT and NOTE_FORK), the deadline (EVFILT_TIMER) and INT, TERM, HUP,
 * QUIT and PROF (EVFILT_SIGNAL; all five are blocked here). The members are
 * listed with proc_listpgrppids, never with ps. Which signals stop a group,
 * how it is stopped and when it is gone are in supervise_group.h beside
 * this file, shared with the heavy-job lock's grant (TASK372). The two files
 * need nothing else of this repository.
 *
 * A stop sends TERM (or the forwarded signal) and CONT to the group, waits
 * --grace seconds (10) for it to empty, sends KILL to what is left and
 * waits --after-kill seconds (2) more. A stop starts at the deadline
 * (--timeout; none by default), at a forwarded signal, and when the leader
 * exits while members of its group are left. A process that moved itself
 * into another session or group is named (escaped) and never signalled; a
 * process that does so before this program sees it is not seen at all.
 * PROF is a TERM by another name (FIX550), named TERM in the events and
 * ignored when TERM is: supervise.sh sends it for a stop, since no handler
 * of a shell takes it in the child before the exec of this program.
 * A signal ignored when this program starts stays ignored: it is named
 * (ignored) and not forwarded. The caller (the parent) is watched too: its
 * exit starts a stop as a TERM does (parent-gone, TASK221), so a caller
 * that is KILLed leaves nothing of the group running.
 *
 * A stopped command (FIX239). With --stopped S (none by default: a stopped
 * command is waited for like any other), SIGCHLD is watched too
 * (EVFILT_SIGNAL, set before the spawn). At each one, while the command
 * runs and no stop is due, the leader is asked whether it is stopped now
 * (waitid with WSTOPPED, WNOHANG and WNOWAIT, which leaves the report), and
 * if so a timer of S seconds starts, anew at each such look. When it ends
 * and the leader is stopped then too, "stopped" is said and a stop starts
 * as a TERM does. So a leader that is continued within S seconds of its
 * last stop is left alone (a CONT posts no SIGCHLD here; the look at the
 * end tells), and one that stays stopped holds its caller no longer than
 * S seconds and the stop. Only the leader is asked: a stop of another
 * member alone is not seen (a terminal's stop goes to the whole group).
 * With or without --stopped a stop is never taken for the end (sv_ended).
 *
 * Status: the command's own (128+n when a signal this program did not send
 * ended it); 124 when the deadline stopped it; 128+n when a forwarded
 * signal n stopped it; 143 when it stayed stopped (--stopped; the event
 * tells it from a TERM); 125 when it cannot be run (or the usage is wrong,
 * or its caller is gone before the command starts: re-parented, or gone
 * before its exit is watched; nothing is run then);
 * 126 when the group is not empty --after-kill seconds after the KILL, or
 * this program cannot go on watching: the command may still run, and the
 * caller must not free what it holds.
 *
 * Events, with --events FD, one line each: "spawned pid=P pgid=P",
 * "exited status=S" (the leader's exit, seen), "deadline",
 * "signal name=N", "ignored name=N", "term-sent name=N", "grace-end",
 * "kill-sent", "escaped pid=Q", "parent-gone pid=Q", "stopped pid=P sig=N" (N the stop
 * signal's number), "group-empty",
 * "group-left count=K" and
 * "reaped status=S". On standard error it writes only its own lines, each
 * starting "supervise: " (a control byte in an argument it names is
 * written as \ooo), and never a job notice: it exits with a status and is
 * never ended by INT, TERM, HUP, QUIT or PROF once it has blocked them.
 * A closed standard descriptor is opened on /dev/null first, for this program and the command.
 *
 * The run ledger (TASK232, docs/runbook/TASK232.md). At its end each run
 * checks itself and appends one line, "<utc> <label> ok" or "<utc> <label>
 * anomaly:<kind>", to supervise-ledger beside this program's own binary (the
 * tool cache), or to the file SUPERVISE_LEDGER names; /dev/null there is no
 * ledger. The label is --name's, else "unnamed". The kinds: order (the events
 * above did not come in their order, or are not all there), status (it is not
 * the one that the events call for), left (a member of the group could still
 * run just before the reap) and escaped (a signal went to something other
 * than the group). A run that started no command writes nothing. The file is
 * never waited for, and takes no "ok" past SV_LEDGER_MAX. A line that cannot
 * be written is said once on standard error, with its anomaly, and the status
 * stays as it is; so is a SUPERVISE_LEDGER that does not begin with a slash.
 *
 * The test build (-DSUPERVISE_TEST) reads the timers from the descriptor
 * SUPERVISE_TEST_CLOCK_FD when it is set: the byte D ends the deadline, G
 * the grace, A the after-kill wait and Z the --stopped time (a byte that comes before its timer
 * is set is kept for it), and P answers "probe" once everything the kernel
 * posted before it has been handled; a probe only observes, so a batch of
 * probes alone does not count the group again. The other bytes, which hold a
 * step of a stop or make one fail, are the shared header's. With
 * SUPERVISE_TEST_PARENT_HOLD, a descriptor, it says "parent-hold pid=Q"
 * between its read of the caller's pid and the watch, and waits there for a
 * byte (the case parent-race). SUPERVISE_TEST_FAULT names a fault to stage for
 * the ledger: order, stops, status, left or escaped (sv_fault). SV_MAXPIDS, the size of the watch table
 * (4096), can be set smaller for a test. Built on first use by
 * scripts/lib/supervise.sh; tested by tests/check-supervise.sh.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/proc_info.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void sv_say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void sv_emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#ifdef SUPERVISE_TEST
static void sv_byte(char c);
#endif
static void sv_sent(pid_t to);
#define SG_SAY sv_say
#define SG_EMIT sv_emit
#define SG_BYTE sv_byte
#define SG_SENT sv_sent
#include "supervise_group.h"

extern char **environ;

#ifndef SV_MAXPIDS
#define SV_MAXPIDS 4096
#endif
#define SV_DEADLINE 124
/* the shell wrapper's stop: a TERM by another name (sv_signal); a command gets it as TERM */
#define SV_STOP SIGPROF
/* the signals watched and blocked here: the forwarded ones and SV_STOP */
#define SV_NWATCH (SG_NFORWARD + 1)
#define SV_WATCH(i) ((i) < SG_NFORWARD ? sg_forward[i] : SV_STOP)

enum { T_DEADLINE, T_GRACE, T_AFTER, T_STOPPED, T_COUNT };
enum { PH_RUN, PH_GRACE, PH_AFTER };

/* the run ledger: its name, the size up to which it takes an "ok", and what an anomaly may take beyond it */
#define SV_LEDGER "supervise-ledger"
#ifndef SV_LEDGER_MAX
#define SV_LEDGER_MAX (4 * 1024 * 1024)
#endif
#define SV_LEDGER_MORE (64 * 1024)

static char sv_label[65] = "supervise";
static int sv_events = -1;
static int sv_kq = -1;
static pid_t sv_leader;
static long long sv_ms[T_COUNT] = { 0, 10000, 2000, 0 };
static int sv_has_timeout;
static int sv_fired[T_COUNT];
static int sv_ignored[NSIG];
static int sv_phase = PH_RUN;
static int sv_why;         /* 0, SV_DEADLINE, or 128+n: what started the stop */
static int sv_exited;      /* the leader's exit has been seen */
static int sv_status;      /* and its status: the exit code, or 128+n */
static int sv_lost;        /* the errno of a failed peek at the leader's exit */
static int sv_woke = 1;    /* the last batch held more than probes: the state is looked at again */
static pid_t sv_parent;    /* the caller, watched for its exit; 0 once gone (TASK221) */
static int sv_restopped;   /* this batch saw the leader stopped: its --stopped time begins anew */

/* the processes watched: the leader and the members seen; gone once their exit is seen */
static pid_t sv_known[SV_MAXPIDS];
static unsigned char sv_gone[SV_MAXPIDS];
static unsigned char sv_named[SV_MAXPIDS];
static int sv_nknown;

#ifdef SUPERVISE_TEST
static int sv_armed[T_COUNT];
static int sv_pending[T_COUNT];
static int sv_probes;
#endif

static int
sv_write_all(int fd, const char *p, size_t n)
{
	while (n > 0)
	{
		ssize_t w = write(fd, p, n);

		if (w < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			return -1;
		}
		p += w;
		n -= (size_t)w;
	}
	return 0;
}

static int
sv_vline(char *line, size_t size, size_t used, const char *fmt, va_list ap)
{
	int m = vsnprintf(line + used, size - used - 1, fmt, ap);

	if (m < 0)
	{
		m = 0;
	}
	if (used + (size_t)m > size - 2)
	{
		m = (int)(size - 2 - used);
	}
	line[used + (size_t)m] = '\n';
	return (int)used + m + 1;
}

/*
 * sv_say: one line on standard error, "supervise: <label>: ...", with each
 * control byte of the message written as \ooo, so an argument cannot end
 * the line and start one that is not this program's
 */
static void
sv_say(const char *fmt, ...)
{
	char msg[400], line[512];
	va_list ap;
	size_t n, i;

	va_start(ap, fmt);
	if (vsnprintf(msg, sizeof(msg), fmt, ap) < 0)
	{
		msg[0] = '\0';
	}
	va_end(ap);
	n = (size_t)snprintf(line, sizeof(line), "supervise: %s: ", sv_label);
	for (i = 0; msg[i] != '\0' && n + 5 < sizeof(line); i++)
	{
		unsigned char c = (unsigned char)msg[i];

		if (c < 0x20 || c == 0x7f)
		{
			n += (size_t)snprintf(line + n, sizeof(line) - n, "\\%03o", c);
		}
		else
		{
			line[n++] = (char)c;
		}
	}
	line[n++] = '\n';
	(void)sv_write_all(STDERR_FILENO, line, n);
}

/*
 * What the ledger's verdict goes by: the event lines, read as a caller reads
 * them (sv_saw), and not the state that sv_step decides with. sv_at is the
 * last event of the order below. A cause is an event that starts a stop, and
 * counts while the command runs and no stop was sent.
 */
enum { AT_NONE, AT_RUNS, AT_STOP, AT_GRACE, AT_KILL, AT_EMPTY, AT_REAPED, AT_LEFT };
static const struct
{
	const char *event;
	unsigned after;
	int at;
} sv_order[] = {
	{ "spawned ", 1 << AT_NONE, AT_RUNS },
	{ "term-sent ", 1 << AT_RUNS, AT_STOP },
	{ "grace-end", 1 << AT_STOP, AT_GRACE },
	{ "kill-sent", 1 << AT_GRACE, AT_KILL },
	{ "group-empty", 1 << AT_RUNS | 1 << AT_STOP | 1 << AT_KILL, AT_EMPTY },
	{ "reaped ", 1 << AT_EMPTY, AT_REAPED },
	{ "group-left ", 1 << AT_KILL, AT_LEFT },
};
static int sv_at = AT_NONE;
static int sv_cause;         /* the status that the first cause calls for */
static int sv_own = -1;      /* the command's own status, from "exited" */
static int sv_disorder;      /* an event out of its order */
static int sv_remained;      /* a member could still run just before the reap */
static int sv_astray;        /* a signal went to something other than the group */
static const char *sv_caller = "unnamed";

static void
sv_saw(const char *line)
{
	char name[8];
	size_t i;
	int v, cause = 0;

	for (i = 0; i < sizeof(sv_order) / sizeof(sv_order[0]); i++)
	{
		if (strncmp(line, sv_order[i].event, strlen(sv_order[i].event)) == 0)
		{
			sv_disorder |= (sv_order[i].after >> sv_at & 1) == 0;
			sv_at = sv_order[i].at;
			sv_disorder |= sv_own < 0 && (sv_at == AT_EMPTY || (sv_at == AT_STOP && sv_cause == 0));
		}
	}
	if (sscanf(line, "exited status=%d", &v) == 1)
	{
		sv_disorder |= sv_own >= 0 || sv_at < AT_RUNS || sv_at > AT_KILL;
		sv_own = v;
	}
	else if (sscanf(line, "reaped status=%d", &v) == 1)
	{
		sv_disorder |= v != sv_own;
	}
	else if (strcmp(line, "deadline\n") == 0)
	{
		cause = SV_DEADLINE;
	}
	else if (strncmp(line, "parent-gone ", 12) == 0 || strncmp(line, "stopped ", 8) == 0)
	{
		cause = 128 + SIGTERM;
	}
	else if (sscanf(line, "signal name=%7s", name) == 1)
	{
		for (i = 0; i < SG_NFORWARD; i++)
		{
			cause = strcmp(name, sg_signame(sg_forward[i])) == 0 ? 128 + sg_forward[i] : cause;
		}
	}
	if (cause != 0 && sv_cause == 0 && sv_own < 0 && sv_at == AT_RUNS)
	{
		sv_cause = cause;
	}
}

/* sv_sent: a signal goes to to (sg_send): nothing but the command's group may get one */
static void
sv_sent(pid_t to)
{
	sv_astray |= to != -sv_leader;
}

/* sv_verdict: the ledger's word for this run, which ends with the status st */
static const char *
sv_verdict(int st)
{
	if (sv_disorder || (sv_at != AT_REAPED && sv_at != AT_LEFT))
	{
		return "anomaly:order";
	}
	if (st != (sv_at == AT_LEFT ? 126 : sv_cause != 0 ? sv_cause : sv_own))
	{
		return "anomaly:status";
	}
	if (sv_remained)
	{
		return "anomaly:left";
	}
	return sv_astray ? "anomaly:escaped" : "ok";
}

/* sv_ledger: this run's line; -1 when it could not be written, which is said here */
static int
sv_ledger(const char *verdict)
{
	char path[PROC_PIDPATHINFO_MAXSIZE + sizeof(SV_LEDGER)], line[160], when[32];
	const char *env = getenv("SUPERVISE_LEDGER"), *why = NULL;
	int bad = strcmp(verdict, "ok") != 0;
	long long most = SV_LEDGER_MAX + (bad ? SV_LEDGER_MORE : 0);
	time_t now = time(NULL);
	struct stat st;
	int fd = -1, len;

	if (env != NULL && strcmp(env, "/dev/null") == 0)
	{
		return 0;
	}
	if (env == NULL || env[0] == '\0')
	{
		if (proc_pidpath(getpid(), path, PROC_PIDPATHINFO_MAXSIZE) <= 0 || strrchr(path, '/') == NULL)
		{
			why = "this program's own path cannot be read";
		}
		else
		{
			memcpy(strrchr(path, '/') + 1, SV_LEDGER, sizeof(SV_LEDGER));
			env = path;
		}
	}
	else if (env[0] != '/')
	{
		why = "SUPERVISE_LEDGER is not an absolute path";
	}
	strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
	len = snprintf(line, sizeof(line), "%s %s %s\n", when, sv_caller, verdict);
	/* a caller's limit on the size of a file is an error of the write, not a signal */
	signal(SIGXFSZ, SIG_IGN);
	if (why == NULL && ((fd = open(env, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600)) < 0 || fstat(fd, &st) < 0))
	{
		why = strerror(errno);
	}
	if (why == NULL && (!S_ISREG(st.st_mode) || st.st_uid != geteuid() || st.st_nlink != 1))
	{
		why = "not a regular file of this user's with one name";
	}
	if (why == NULL && st.st_size + len <= most)
	{
		ssize_t w = write(fd, line, (size_t)len);

		why = w == len ? NULL : w < 0 ? strerror(errno) : "only a part of the line went in";
	}
	if (why != NULL)
	{
		sv_say("cannot write the run ledger%s%s%s: %s", bad ? " (" : "", bad ? verdict : "", bad ? ")" : "", why);
	}
	if (fd >= 0)
	{
		(void)close(fd);
	}
	return why != NULL ? -1 : 0;
}

#ifdef SUPERVISE_TEST
/* sv_fault: SUPERVISE_TEST_FAULT names this fault */
static int
sv_fault(const char *name)
{
	const char *f = getenv("SUPERVISE_TEST_FAULT");

	return f != NULL && strcmp(f, name) == 0;
}
#else
#define sv_fault(name) 0
#endif

/* sv_emit: one event line on --events; a reader that went away ends the events, not the run */
static void
sv_emit(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = sv_vline(line, sizeof(line), 0, fmt, ap);
	va_end(ap);
	line[n] = '\0';
	sv_saw(line);
	if (sv_events >= 0 && sv_write_all(sv_events, line, (size_t)n) < 0)
	{
		sv_events = -1;
	}
}

/* sv_seconds: "N" or "N.f" (9 digits, 3 decimals at most) as milliseconds */
static int
sv_seconds(const char *s, long long *ms)
{
	long long v = 0, f = 100;
	int digits = 0;

	for (; *s >= '0' && *s <= '9'; s++)
	{
		if (++digits > 9)
		{
			return -1;
		}
		v = v * 10 + (*s - '0');
	}
	if (digits == 0)
	{
		return -1;
	}
	v *= 1000;
	if (*s == '.')
	{
		s++;
		if (*s < '0' || *s > '9')
		{
			return -1;
		}
		for (digits = 0; *s >= '0' && *s <= '9'; s++)
		{
			if (++digits > 3)
			{
				return -1;
			}
			v += (*s - '0') * f;
			f /= 10;
		}
	}
	if (*s != '\0')
	{
		return -1;
	}
	*ms = v;
	return 0;
}

/* sv_fd: a descriptor number above 2 that is open, or -1 */
static int
sv_fd(const char *s)
{
	long v = 0;
	const char *p;

	for (p = s; *p >= '0' && *p <= '9' && v < 100000; p++)
	{
		v = v * 10 + (*p - '0');
	}
	if (p == s || *p != '\0' || v < 3 || v >= 100000 || fcntl((int)v, F_GETFD) < 0)
	{
		return -1;
	}
	return (int)v;
}

static int
sv_is_label(const char *s)
{
	size_t n = strlen(s);

	return n >= 1 && n <= 64 && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._:@+-") == n;
}

static int
sv_index(pid_t pid)
{
	int i;

	for (i = 0; i < sv_nknown; i++)
	{
		if (sv_known[i] == pid)
		{
			return i;
		}
	}
	return -1;
}

/* sv_alive: pid runs (a zombie does not), with its group in *pgid */
static int
sv_alive(pid_t pid, pid_t *pgid)
{
	struct proc_bsdinfo bi;

	if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &bi, (int)sizeof(bi)) != (int)sizeof(bi))
	{
		return 0;
	}
	*pgid = (pid_t)bi.pbi_pgid;
	return 1;
}

/* sv_forget: entry k leaves the table, so its pid can be a new process */
static void
sv_forget(int k)
{
	sv_nknown--;
	sv_known[k] = sv_known[sv_nknown];
	sv_gone[k] = sv_gone[sv_nknown];
	sv_named[k] = sv_named[sv_nknown];
}

/* sv_torn: entry k is a member whose exit was seen and that is torn down */
static int
sv_torn(int k)
{
	pid_t g;

	return sv_known[k] != sv_leader && sv_gone[k] && !sv_alive(sv_known[k], &g);
}

/* sv_compact: forget every member that is torn down */
static void
sv_compact(void)
{
	int i;

	for (i = 0; i < sv_nknown; i++)
	{
		if (sv_torn(i))
		{
			sv_forget(i);
			i--;
		}
	}
}

/*
 * sv_track: watch pid and every child of it not yet watched (they may have
 * forked before the watch was set). A pid whose watch cannot be set is gone.
 * A pid whose exit was seen and that is listed again is a new process.
 */
static void
sv_track(pid_t pid)
{
	static pid_t stack[SV_MAXPIDS], kids[SV_MAXPIDS];
	int top = 0, i, n, k;
	struct kevent ev;

	stack[top++] = pid;
	while (top > 0)
	{
		pid_t p = stack[--top];

		k = p > 0 ? sv_index(p) : -1;
		if (p <= 0 || (k >= 0 && !sv_gone[k]))
		{
			continue;
		}
		if (k < 0 && sv_nknown >= SV_MAXPIDS)
		{
			sv_compact();
		}
		if (k < 0 && sv_nknown >= SV_MAXPIDS)
		{
			continue;
		}
		EV_SET(&ev, p, EVFILT_PROC, EV_ADD, NOTE_EXIT | NOTE_FORK, 0, NULL);
		if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
		{
			continue;
		}
		if (k < 0)
		{
			k = sv_nknown++;
			sv_known[k] = p;
		}
		sv_gone[k] = 0;
		sv_named[k] = 0;
		n = proc_listchildpids(p, kids, (int)sizeof(kids));
		for (i = 0; i < n && i < SV_MAXPIDS && top < SV_MAXPIDS; i++)
		{
			stack[top++] = kids[i];
		}
	}
}

/*
 * sv_scan: the members of the group other than the leader that still run,
 * each one watched; names each watched process that runs outside the group.
 * A process whose exit was seen is not counted, even while it is still
 * being torn down: it exited before this listing, so what it forked is
 * listed. A watched process whose exit has not been read is counted even
 * when it no longer answers, since it may have forked after the listing.
 * A listed process that could not be watched and does not count is put in
 * sv_fail. A list that fills the buffer counts one more, and a listing
 * that fails counts one.
 */
static pid_t sv_fail[SV_MAXPIDS];
static int sv_nfail;

static int
sv_scan(void)
{
	static pid_t list[SV_MAXPIDS];
	int n, i, k, live = 0;
	pid_t g;

	sv_nfail = 0;
	n = sg_list(sv_leader, list, sizeof(list));
	if (n < 0)
	{
		return 1;
	}
#ifdef SUPERVISE_TEST
	sg_hold(&sg_holds, "held");
#endif
	for (i = 0; i < n && i < SV_MAXPIDS; i++)
	{
		pid_t p = list[i];

		if (p == sv_leader || p <= 0)
		{
			continue;
		}
		sv_track(p);
		k = sv_index(p);
		if (k >= 0 && sv_gone[k])
		{
			continue;
		}
		if (sv_alive(p, &g) ? g == sv_leader : k >= 0)
		{
			live++;
		}
		else if (k < 0)
		{
			sv_fail[sv_nfail++] = p;
		}
	}
	if (n >= SV_MAXPIDS)
	{
		live++;
	}
	sv_compact();
	for (i = 0; i < sv_nknown; i++)
	{
		if (sv_known[i] == sv_leader || sv_named[i] || !sv_alive(sv_known[i], &g))
		{
			continue;
		}
		if (!sv_gone[i] && g != sv_leader)
		{
			sv_named[i] = 1;
			sv_emit("escaped pid=%d", (int)sv_known[i]);
			if (sv_fault("escaped"))
			{
				(void)sg_send(sv_known[i], SIGCONT);
			}
		}
	}
	return live;
}

static void
sv_arm(int t)
{
	struct kevent ev;

#ifdef SUPERVISE_TEST
	if (sg_clock >= 0)
	{
		if (sv_pending[t] > 0)
		{
			sv_pending[t]--;
			sv_fired[t] = 1;
		}
		else
		{
			sv_armed[t] = 1;
		}
		return;
	}
#endif
	EV_SET(&ev, t, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, (intptr_t)sv_ms[t], NULL);
	if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
	{
		sv_say("cannot set a timer: %s", strerror(errno));
		sv_fired[t] = 1;
	}
}

/*
 * sv_ended: waitid for the leader's end, the report in *si: 1 once it has ended,
 * 0 not yet (WNOHANG), -1 for an error. XNU reports a stopped child too, though
 * only WEXITED is asked (FIX553, docs/runbook/FIX553.md), so the code of the
 * report is read, and only that of an end counts. With WNOHANG the report of a
 * stop is left for sv_stopped. Without, it is taken, so that the next call
 * waits. That wait has an end: it is made only of a leader whose exit the
 * kernel has posted, on the way to the zombie, that could not be watched, since
 * it is that far already (sv_track), or whose end was seen (sv_finish).
 */
static int
sv_ended(siginfo_t *si, int options)
{
	siginfo_t was;

	for (;;)
	{
		memset(si, 0, sizeof(*si));
		if (waitid(P_PID, (id_t)sv_leader, si, options) < 0)
		{
			if (errno != EINTR)
			{
				return -1;
			}
		}
		else if (si->si_code == CLD_EXITED || si->si_code == CLD_KILLED || si->si_code == CLD_DUMPED)
		{
			return 1;
		}
		else if (options & WNOHANG)
		{
			return 0;
		}
		else
		{
			(void)waitid(P_PID, (id_t)sv_leader, &was, WSTOPPED | WCONTINUED | WNOHANG);
		}
	}
}

/* sv_peek: the leader's status, leaving it unreaped; 1 once it has exited, 0 not yet (WNOHANG) */
static int
sv_peek(int options)
{
	siginfo_t si;
	int ended = sv_ended(&si, WEXITED | WNOWAIT | options);

	if (ended <= 0)
	{
		return ended;
	}
	sv_status = (si.si_code == CLD_EXITED) ? si.si_status : 128 + si.si_status;
	if (!sv_exited)
	{
		sv_exited = 1;
		sv_emit("exited status=%d", sv_status);
	}
	return 1;
}

/* sv_finish: the group is empty: reap the leader, and the final status */
static int
sv_finish(void)
{
	char desc[SG_DESC];
	siginfo_t si;

	if (!sv_fault("order"))
	{
		sv_emit("group-empty");
	}
	/* for the ledger: the group as the kernel's process table has it, not as the events said */
	sv_remained = sg_left(sv_leader, NULL, desc, sizeof(desc)) > 0;
	if (sv_ended(&si, WEXITED) < 0)
	{
		sv_say("cannot reap the command %d: %s", (int)sv_leader, strerror(errno));
		return 126;
	}
	sv_emit("reaped status=%d", sv_status);
	if (sv_why == SV_DEADLINE)
	{
		return 124;
	}
	if (sv_why != 0)
	{
		return sv_why;
	}
	return sv_status;
}

static void
sv_stop(int sig)
{
	sv_phase = PH_GRACE;
	sg_stop(sv_leader, sig);
	sv_emit("term-sent name=%s", sg_signame(sig));
	if (sv_fault("stops"))
	{
		sv_emit("term-sent name=%s", sg_signame(sig));
	}
	sv_arm(T_GRACE);
}

static void sv_batch(const struct kevent *evs, int n);

/*
 * sv_count: sv_scan, and once the leader has exited, a count of 0 is taken
 * only when it holds: every process in sv_fail was also gone at the listing
 * before (one more listing sees what it forked before it went), and no exit
 * or fork of a watched member is pending in the kqueue. Else the group is
 * listed again. The events read here are handled as any batch is.
 */
static int
sv_count(void)
{
	static pid_t seen[SV_MAXPIDS];
	static const struct timespec zero = { 0, 0 };
	struct kevent evs[64];
	int nseen = 0, live, i, j, k, more, n;

	if (sv_fault("left"))
	{
		return 0;
	}
	for (;;)
	{
		live = sv_scan();
		if (live > 0 || !sv_exited)
		{
			return live;
		}
		more = 0;
		for (i = 0; i < sv_nfail; i++)
		{
			for (j = 0; j < nseen && seen[j] != sv_fail[i]; j++)
			{
			}
			more |= j == nseen;
		}
		memcpy(seen, sv_fail, (size_t)sv_nfail * sizeof(seen[0]));
		nseen = sv_nfail;
		n = kevent(sv_kq, NULL, 0, evs, (int)(sizeof(evs) / sizeof(evs[0])), &zero);
		if (n < 0)
		{
			if (errno != EINTR)
			{
				/* nothing can be told: count one, and the wait on the kqueue says why */
				return 1;
			}
			n = 0;
			more = 1;
		}
		for (i = 0; i < n; i++)
		{
			k = evs[i].filter == EVFILT_PROC ? sv_index((pid_t)evs[i].ident) : -1;
			more |= k >= 0 && !sv_named[k] && (pid_t)evs[i].ident != sv_leader;
		}
		if (n > 0)
		{
			sv_batch(evs, n);
		}
		if (!more)
		{
			return 0;
		}
	}
}

/* sv_step: the state after a batch of events; -1 to go on, else the status */
static int
sv_step(void)
{
	int live;

	if (sv_lost != 0)
	{
		sv_say("cannot read the status of the command %d: %s; the group is killed", (int)sv_leader, strerror(sv_lost));
		(void)kill(-sv_leader, SIGKILL);
		return 126;
	}
	/* while the leader runs and no stop is due, the forks are watched and nothing is counted */
	if (sv_phase == PH_RUN && !sv_exited && sv_why == 0)
	{
		return -1;
	}
	live = sv_count();
	if (sv_exited && live == 0)
	{
		return sv_finish();
	}
	if (sv_phase == PH_RUN && (sv_why != 0 || sv_exited))
	{
		sv_stop((sv_why == 0 || sv_why == SV_DEADLINE) ? SIGTERM : sv_why - 128);
	}
	if (sv_phase == PH_GRACE && sv_fired[T_GRACE])
	{
		sv_fired[T_GRACE] = 0;
		sv_emit("grace-end");
		sg_group(sv_leader, SIGKILL);
		sv_emit("kill-sent");
		sv_phase = PH_AFTER;
		sv_arm(T_AFTER);
	}
	if (sv_phase == PH_AFTER && sv_fired[T_AFTER])
	{
		live = sv_count();
		if (live == 0 && sv_exited)
		{
			return sv_finish();
		}
		live += !sv_exited;
		sg_survived(sv_leader, live, sv_ms[T_AFTER], "it may still run");
		return 126;
	}
	return -1;
}

#ifdef SUPERVISE_TEST
/* sv_tick: the bytes on the test clock */
static void
sv_tick(void)
{
	char buf[64];
	ssize_t n, i;
	struct kevent ev;

	n = read(sg_clock, buf, sizeof(buf));
	if (n < 0)
	{
		if (errno == EINTR || errno == EAGAIN)
		{
			return;
		}
		n = 0;
	}
	if (n == 0)
	{
		EV_SET(&ev, sg_clock, EVFILT_READ, EV_DELETE, 0, 0, NULL);
		(void)kevent(sv_kq, &ev, 1, NULL, 0, NULL);
		sg_clock = -2;
		sv_woke = 1;
		return;
	}
	for (i = 0; i < n; i++)
	{
		sv_byte(buf[i]);
	}
}

/* sv_byte: one byte of the test clock */
static void
sv_byte(char c)
{
	int t = c == 'D' ? T_DEADLINE : c == 'G' ? T_GRACE : c == 'A' ? T_AFTER : c == 'Z' ? T_STOPPED : -1;

	if (c == 'P')
	{
		/* a probe only observes: it wakes nothing */
		sv_probes++;
		return;
	}
	sv_woke = 1;
	if (sg_byte(c))
	{
		return;
	}
	if (t >= 0 && sv_armed[t])
	{
		sv_armed[t] = 0;
		sv_fired[t] = 1;
	}
	else if (t >= 0)
	{
		sv_pending[t]++;
	}
}

#endif

/*
 * sv_stopped: the signal that has the leader stopped now, 0 when it is not
 * (or has exited: without WEXITED an exit is not reported here). WNOWAIT
 * leaves the report for the next look, WNOHANG does not wait (FIX239).
 */
static int
sv_stopped(void)
{
	siginfo_t si;

	memset(&si, 0, sizeof(si));
	while (waitid(P_PID, (id_t)sv_leader, &si, WSTOPPED | WNOHANG | WNOWAIT) < 0)
	{
		if (errno != EINTR)
		{
			return 0;
		}
	}
	return (si.si_pid == sv_leader && si.si_code == CLD_STOPPED) ? si.si_status : 0;
}

/* sv_signal: one of sg_forward, or SV_STOP, to this program; the first one, while the command runs, starts a stop */
static void
sv_signal(int sig)
{
	if (sig == SV_STOP)
	{
		sig = SIGTERM;
	}
	if (sv_ignored[sig])
	{
		sv_emit("ignored name=%s", sg_signame(sig));
		return;
	}
	sv_emit("signal name=%s", sg_signame(sig));
	if (sv_phase == PH_RUN && !sv_exited && sv_why == 0)
	{
		sv_why = 128 + sig;
	}
}

/* sv_batch: one batch of events, the leader's and members' first, the clock's last */
static void
sv_batch(const struct kevent *evs, int n)
{
	int i, pass;

	for (pass = 0; pass < 3; pass++)
	{
		for (i = 0; i < n; i++)
		{
			const struct kevent *e = &evs[i];

			if (pass == 0 && e->filter != EVFILT_READ)
			{
				sv_woke = 1;
			}
			if (pass == 0 && e->filter == EVFILT_PROC)
			{
				pid_t p = (pid_t)e->ident;
				int k = sv_index(p);

				if (p == sv_parent && sv_parent > 0)
				{
					/* the caller is gone: the group is stopped as on a TERM */
					sv_emit("parent-gone pid=%d", (int)p);
					sv_parent = 0;
					if (sv_phase == PH_RUN && !sv_exited && sv_why == 0)
					{
						sv_why = 128 + SIGTERM;
					}
					continue;
				}
				if ((e->fflags & NOTE_FORK) && !(e->fflags & NOTE_EXIT))
				{
					static pid_t kids[SV_MAXPIDS];
					int c, j = proc_listchildpids(p, kids, (int)sizeof(kids));

					for (c = 0; c < j && c < SV_MAXPIDS; c++)
					{
						sv_track(kids[c]);
					}
				}
				if ((e->fflags & NOTE_EXIT) && k >= 0)
				{
					sv_gone[k] = 1;
					/* torn down already: forget it now, so the table does not fill while the leader runs */
					if (sv_torn(k))
					{
						sv_forget(k);
					}
				}
				if ((e->fflags & NOTE_EXIT) && p == sv_leader && sv_peek(0) < 0)
				{
					sv_lost = errno;
				}
			}
			else if (pass == 1 && e->filter == EVFILT_SIGNAL && (int)e->ident == SIGCHLD)
			{
				/* --stopped: the time runs from the leader's last stop */
				sv_restopped = sv_phase == PH_RUN && !sv_exited && sv_why == 0 && sv_stopped() != 0;
			}
			else if (pass == 1 && e->filter == EVFILT_SIGNAL)
			{
				sv_signal((int)e->ident);
			}
			else if (pass == 2 && e->filter == EVFILT_TIMER)
			{
				if ((int)e->ident >= 0 && (int)e->ident < T_COUNT)
				{
					sv_fired[e->ident] = 1;
				}
			}
#ifdef SUPERVISE_TEST
			else if (pass == 2 && e->filter == EVFILT_READ && (int)e->ident == sg_clock)
			{
				sv_tick();
			}
#endif
		}
	}
	if (sv_restopped)
	{
		/* a time that ended in this batch was the stop before's */
		sv_restopped = 0;
		sv_fired[T_STOPPED] = 0;
		sv_arm(T_STOPPED);
	}
	else if (sv_fired[T_STOPPED])
	{
		int sig = 0;

		sv_fired[T_STOPPED] = 0;
		if (sv_phase == PH_RUN && !sv_exited && sv_why == 0 && (sig = sv_stopped()) != 0)
		{
			/* stopped for the whole --stopped time: the group is stopped as on a TERM */
			sv_emit("stopped pid=%d sig=%d", (int)sv_leader, sig);
			sv_why = 128 + SIGTERM;
		}
	}
	if (sv_fired[T_DEADLINE])
	{
		sv_fired[T_DEADLINE] = 0;
		if (sv_phase == PH_RUN && !sv_exited && sv_why == 0)
		{
			sv_emit("deadline");
			sv_why = SV_DEADLINE;
		}
	}
}

static int
sv_usage(const char *why)
{
	sv_say("%s; usage: supervise [--timeout S] [--grace S] [--after-kill S] [--events FD] [--name LABEL] [--stopped S] -- cmd args...", why);
	return 125;
}

static int
sv_supervise(int argc, char **argv)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	sigset_t block, none, dfl, pend;
	struct sigaction sa;
	struct kevent ev;
	const char *base;
	int i, fd, err, st;
	size_t w;

	/* a closed standard descriptor is opened on /dev/null, so nothing below lands on it */
	for (fd = 0; fd <= 2; fd++)
	{
		if (fcntl(fd, F_GETFD) < 0 && errno == EBADF)
		{
			int nfd = open("/dev/null", O_RDWR);

			if (nfd >= 0 && nfd != fd)
			{
				(void)dup2(nfd, fd);
				(void)close(nfd);
			}
		}
	}

	for (i = 1; i < argc && strcmp(argv[i], "--") != 0; i += 2)
	{
		long long *ms = NULL;

		if (i + 1 >= argc)
		{
			return sv_usage("an option has no value");
		}
		if (strcmp(argv[i], "--timeout") == 0)
		{
			ms = &sv_ms[T_DEADLINE];
		}
		else if (strcmp(argv[i], "--grace") == 0)
		{
			ms = &sv_ms[T_GRACE];
		}
		else if (strcmp(argv[i], "--after-kill") == 0)
		{
			ms = &sv_ms[T_AFTER];
		}
		else if (strcmp(argv[i], "--stopped") == 0)
		{
			ms = &sv_ms[T_STOPPED];
		}
		else if (strcmp(argv[i], "--events") == 0)
		{
			if (sv_events >= 0)
			{
				return sv_usage("--events is given twice");
			}
			if ((sv_events = sv_fd(argv[i + 1])) < 0)
			{
				return sv_usage("--events is no open descriptor above 2");
			}
			continue;
		}
		else if (strcmp(argv[i], "--name") == 0)
		{
			if (!sv_is_label(argv[i + 1]))
			{
				return sv_usage("--name is 1 to 64 of A-Z a-z 0-9 . _ : @ + -");
			}
			snprintf(sv_label, sizeof(sv_label), "%s", argv[i + 1]);
			sv_caller = argv[i + 1];
			continue;
		}
		else
		{
			return sv_usage("an unknown option");
		}
		if (sv_seconds(argv[i + 1], ms) < 0)
		{
			return sv_usage("a time is seconds, N or N.fff");
		}
		if (ms == &sv_ms[T_DEADLINE])
		{
			sv_has_timeout = *ms > 0;
		}
	}
	if (i >= argc - 1)
	{
		return sv_usage("no command after --");
	}
	argv += i + 1;
	if (strcmp(sv_label, "supervise") == 0)
	{
		base = strrchr(argv[0], '/');
		base = base != NULL ? base + 1 : argv[0];
		w = strlen(base);
		if (sv_is_label(base) && w < sizeof(sv_label))
		{
			memcpy(sv_label, base, w + 1);
		}
	}

	/*
	 * the stop signals: their disposition at entry; then watched on the
	 * kqueue, then blocked, and one look at what was already pending, so no
	 * signal falls between the block and the watch
	 */
	sigemptyset(&block);
	for (i = 0; i < SV_NWATCH; i++)
	{
		sigaddset(&block, SV_WATCH(i));
		if (sigaction(SV_WATCH(i), NULL, &sa) == 0 && sa.sa_handler == SIG_IGN)
		{
			sv_ignored[SV_WATCH(i)] = 1;
		}
	}
	/*
	 * SIGCHLD at its default, with no SA_NOCLDWAIT: whatever the caller left,
	 * no child of this program is reaped but by its own waitid
	 */
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_DFL;
	sigemptyset(&sa.sa_mask);
	if (sigaction(SIGCHLD, &sa, NULL) < 0)
	{
		sv_say("cannot set SIGCHLD to its default: %s", strerror(errno));
		return 125;
	}
	signal(SIGPIPE, SIG_IGN);
	if ((sv_kq = kqueue()) < 0)
	{
		sv_say("cannot make a kqueue: %s", strerror(errno));
		return 125;
	}
	for (i = 0; i < SV_NWATCH; i++)
	{
		EV_SET(&ev, SV_WATCH(i), EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
		if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
		{
			sv_say("cannot watch %s: %s", sg_signame(SV_WATCH(i)), strerror(errno));
			return 125;
		}
	}
	/*
	 * --stopped: SIGCHLD, at its default (above) and never blocked, is
	 * watched before the spawn, so no stop of the leader comes before the
	 * watch (FIX239)
	 */
	if (sv_ms[T_STOPPED] > 0)
	{
		EV_SET(&ev, SIGCHLD, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
		if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
		{
			sv_say("cannot watch CHLD: %s", strerror(errno));
			return 125;
		}
	}
	/*
	 * the caller's exit: watched before the spawn, so a caller that dies at
	 * any point after this stops the group; one gone already (re-parented
	 * to launchd, pid 1: macOS has no other reaper) or that cannot be
	 * watched runs nothing (review round 1, security I1)
	 */
	sv_parent = getppid();
	if (sv_parent <= 1)
	{
		sv_say("the caller is gone already");
		return 125;
	}
#ifdef SUPERVISE_TEST
	if (getenv("SUPERVISE_TEST_PARENT_HOLD") != NULL)
	{
		/* the case parent-race: a hold here, until a byte comes */
		char b;
		int hfd = sv_fd(getenv("SUPERVISE_TEST_PARENT_HOLD"));

		if (hfd < 0)
		{
			return sv_usage("SUPERVISE_TEST_PARENT_HOLD is no open descriptor above 2");
		}
		sv_emit("parent-hold pid=%d", (int)sv_parent);
		while (read(hfd, &b, 1) < 0 && errno == EINTR)
		{
		}
	}
#endif
	EV_SET(&ev, sv_parent, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
	if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0 || getppid() != sv_parent)
	{
		sv_say("the caller %d is gone, or cannot be watched", (int)sv_parent);
		return 125;
	}
	if (sigprocmask(SIG_BLOCK, &block, NULL) < 0 || sigpending(&pend) < 0)
	{
		sv_say("cannot block the stop signals: %s", strerror(errno));
		return 125;
	}
#ifdef SUPERVISE_TEST
	if (getenv("SUPERVISE_TEST_CLOCK_FD") != NULL)
	{
		if ((sg_clock = sv_fd(getenv("SUPERVISE_TEST_CLOCK_FD"))) < 0)
		{
			return sv_usage("SUPERVISE_TEST_CLOCK_FD is no open descriptor above 2");
		}
		EV_SET(&ev, sg_clock, EVFILT_READ, EV_ADD, 0, 0, NULL);
		if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
		{
			sv_say("cannot watch the test clock: %s", strerror(errno));
			return 125;
		}
	}
#endif

	/* the command: a group of its own, every signal at its default, nothing blocked */
	sigemptyset(&none);
	sigfillset(&dfl);
	sigdelset(&dfl, SIGKILL);
	sigdelset(&dfl, SIGSTOP);
	if ((err = posix_spawnattr_init(&attr)) != 0 || (err = posix_spawn_file_actions_init(&fa)) != 0)
	{
		sv_say("cannot set up the spawn: %s", strerror(err));
		return 125;
	}
	err = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);
	if (err == 0)
	{
		err = posix_spawnattr_setpgroup(&attr, 0);
	}
	if (err == 0)
	{
		err = posix_spawnattr_setsigdefault(&attr, &dfl);
	}
	if (err == 0)
	{
		err = posix_spawnattr_setsigmask(&attr, &none);
	}
	if (err == 0 && sv_events >= 0)
	{
		err = posix_spawn_file_actions_addclose(&fa, sv_events);
	}
#ifdef SUPERVISE_TEST
	if (err == 0 && sg_clock >= 0)
	{
		err = posix_spawn_file_actions_addclose(&fa, sg_clock);
	}
#endif
	if (err != 0)
	{
		sv_say("cannot set up the spawn: %s", strerror(err));
		return 125;
	}
	err = posix_spawnp(&sv_leader, argv[0], &fa, &attr, argv, environ);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);
	if (err != 0)
	{
		sv_say("cannot run %s: %s", argv[0], strerror(err));
		return 125;
	}

	/*
	 * the group named just after the spawn, before the watch (TASK221 slice
	 * 3, review round 2), so a caller's lock is held by it from here on; the
	 * window left is from posix_spawnp's return to this write
	 */
	sv_emit("spawned pid=%d pgid=%d", (int)sv_leader, (int)sv_leader);
	/* the leader watched before anything else is said; one that is already gone is seen by the peek */
	sv_track(sv_leader);
	if (sv_peek(sv_index(sv_leader) < 0 ? 0 : WNOHANG) < 0)
	{
		sv_say("cannot watch the command %d: %s", (int)sv_leader, strerror(errno));
		(void)kill(-sv_leader, SIGKILL);
		return 126;
	}
	if (sv_has_timeout)
	{
		sv_arm(T_DEADLINE);
	}
	/* a stop signal pending at entry was never posted to the kqueue */
	for (i = 0; i < SV_NWATCH; i++)
	{
		if (sigismember(&pend, SV_WATCH(i)) == 1)
		{
			sv_signal(SV_WATCH(i));
		}
	}

	for (;;)
	{
		struct kevent evs[64];
		int n;

		st = sv_woke ? sv_step() : -1;
		if (st >= 0)
		{
			return st;
		}
#ifdef SUPERVISE_TEST
		for (; sv_probes > 0; sv_probes--)
		{
			sv_emit("probe");
		}
#endif
		sv_woke = 0;
		n = kevent(sv_kq, NULL, 0, evs, (int)(sizeof(evs) / sizeof(evs[0])), NULL);
		if (n < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			sv_say("cannot wait on the kqueue: %s; the command is killed", strerror(errno));
			(void)kill(-sv_leader, SIGKILL);
			return 126;
		}
		sv_batch(evs, n);
	}
}

int
main(int argc, char **argv)
{
	int st = sv_supervise(argc, argv);

	if (sv_fault("status"))
	{
		st ^= 1;
	}
	/* no command was started: there is no run to judge */
	if (sv_at != AT_NONE)
	{
		(void)sv_ledger(sv_verdict(st));
	}
	return st;
}
