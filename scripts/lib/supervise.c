/*
 * scripts/lib/supervise.c -- the harness's process supervisor (TASK218).
 *
 *   supervise [--timeout S] [--grace S] [--after-kill S] [--events FD]
 *             [--name LABEL] -- cmd args...
 *
 * Runs cmd as the leader of a process group of its own (posix_spawn with
 * POSIX_SPAWN_SETPGROUP, every signal at its default, an empty mask) and
 * owns its reap: the leader stays unreaped (waitid with WNOWAIT) until no
 * other member of its group is left, so its pid, and so the group's id,
 * cannot go to another process while anything of the group runs. One
 * kqueue watches the leader and every member it can see (EVFILT_PROC,
 * NOTE_EXIT and NOTE_FORK), the deadline (EVFILT_TIMER) and INT, TERM and
 * HUP (EVFILT_SIGNAL; the three are blocked here). The members are listed
 * with proc_listpgrppids, never with ps.
 *
 * A stop sends TERM (or the forwarded signal) and CONT to the group, waits
 * --grace seconds (10) for it to empty, sends KILL to what is left and
 * waits --after-kill seconds (2) more. A stop starts at the deadline
 * (--timeout; none by default), at a forwarded signal, and when the leader
 * exits while members of its group are left. A process that moved itself
 * into another session or group is named (escaped) and never signalled; a
 * process that does so before this program sees it is not seen at all.
 * A signal ignored when this program starts stays ignored: it is named
 * (ignored) and not forwarded. The caller (the parent) is watched too: its
 * exit starts a stop as a TERM does (parent-gone, TASK221), so a caller
 * that is KILLed leaves nothing of the group running.
 *
 * The run ledger (TASK232). When it ends, a run that was spawned checks its
 * own record and appends one line to the ledger: "<utc> <label> ok" or
 * "<utc> <label> anomaly:<kind>", the label being --name (as A-Z a-z 0-9 . _ -,
 * any other byte as _) or unnamed. The checks: the events came in the order
 * spawned, at most one stop sequence (term-sent, grace-end, kill-sent),
 * group-empty, reaped (order); the status is the one the events call for:
 * the command's own, 124, 128+n (status); no member of the group is left
 * at the reap, and the run did not end with group-left (left); no member
 * named escaped was signalled (escaped); the supervisor itself gave up with
 * 126 (fatal), never a command that exits 126 by itself.
 * The path is $SUPERVISE_LEDGER, else supervise-ledger in the directory of
 * this program, which is the tool cache for the one scripts/lib/supervise.sh
 * builds. One write of one line to a file opened O_APPEND (mode 0600, never
 * through a symbolic link, never blocking, only a regular file), so runs
 * side by side do not interleave. A write
 * that fails is said once, on a supervise: line, and the status is the
 * run's own all the same. The run only observes: nothing it does changes.
 *
 * Status: the command's own (128+n when a signal this program did not send
 * ended it); 124 when the deadline stopped it; 128+n when a forwarded
 * signal n stopped it; 125 when it cannot be run (or the usage is wrong,
 * or its caller is gone before the command starts: re-parented, or gone
 * before its exit is watched; nothing is run then);
 * 126 when the group is not empty --after-kill seconds after the KILL, or
 * this program cannot go on watching: the command may still run, and the
 * caller must not free what it holds.
 *
 * Events, with --events FD, one line each: "spawned pid=P pgid=P",
 * "exited status=S" (the leader's exit, seen), "deadline",
 * "signal name=N", "ignored name=N", "term-sent name=N", "grace-end",
 * "kill-sent", "escaped pid=Q", "parent-gone pid=Q", "group-empty",
 * "group-left count=K" and
 * "reaped status=S". On standard error it writes only its own lines, each
 * starting "supervise: " (a control byte in an argument it names is
 * written as \ooo), and never a job notice: it exits with a status
 * and is never ended by INT, TERM or HUP. A closed standard descriptor is
 * opened on /dev/null first, for this program and the command.
 *
 * The test build (-DSUPERVISE_TEST) reads the timers from the descriptor
 * SUPERVISE_TEST_CLOCK_FD when it is set: the byte D ends the deadline, G
 * the grace and A the after-kill wait (a byte that comes before its timer
 * is set is kept for it), and P answers "probe" once everything the kernel
 * posted before it has been handled; a probe only observes, so a batch of
 * probes alone does not count the group again. H makes the next listing of
 * the group say "held" and wait for the byte L; S makes the next stop say
 * "held-stop" between its signal and its CONT and wait for L there; E
 * makes the next signal to the group sent as ever but taken as refused
 * with EPERM (the case eperm-live). R makes the next re-check of a refused
 * group say "held-recheck" after its first read and wait for L there (the
 * case eperm-exiting). With the test clock the re-check's 100 ms pass at
 * once, a poll at a time, so no case waits on time. With
 * SUPERVISE_TEST_PARENT_HOLD, a descriptor, it says "parent-hold pid=Q"
 * between its read of the caller's pid and the watch, and waits there for
 * a byte (the case parent-race). SV_MAXPIDS, the size of the
 * watch table (4096), can be set smaller for a test. With SUPERVISE_TEST_FAULT
 * set to status, order or escaped, the end-of-run check is told it saw that
 * anomaly; SUPERVISE_TEST_TRACE, an event line, is fed to the record of
 * the order before the real ones, so the order check itself has a case. Built on first use by
 * scripts/lib/supervise.sh; tested by tests/check-supervise.sh.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/stat.h>
#include <mach-o/dyld.h>
#include <limits.h>
#include <sys/proc_info.h>
#include <sys/sysctl.h>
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

extern char **environ;

#ifndef SV_MAXPIDS
#define SV_MAXPIDS 4096
#endif
#define SV_DEADLINE 124

enum { T_DEADLINE, T_GRACE, T_AFTER, T_COUNT };
enum { PH_RUN, PH_GRACE, PH_AFTER };

static const int sv_watch[] = { SIGINT, SIGTERM, SIGHUP };

static char sv_label[65] = "supervise";
static char sv_caller[65] = "unnamed";  /* --name, for the run ledger */

/* what the run saw of itself, for the ledger (TASK232) */
static int sv_rank;          /* the last of spawned .. reaped seen, 1 to 6 */
static int sv_terms;         /* term-sent lines seen */
static int sv_order_bad;     /* an event out of order */
static int sv_group_left;    /* the group-left line was said */
static int sv_left;          /* members of the group at the reap */
static int sv_esc_signalled; /* a member named escaped was in the group when it was signalled */
static int sv_ledger_failed; /* the ledger write failed */
static int sv_fatal;         /* the supervisor itself gave up with 126 */
static int sv_events = -1;
static void sv_trace(const char *line);
static int sv_kq = -1;
static pid_t sv_leader;
static long long sv_ms[T_COUNT] = { 0, 10000, 2000 };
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

/* the processes watched: the leader and the members seen; gone once their exit is seen */
static pid_t sv_known[SV_MAXPIDS];
static unsigned char sv_gone[SV_MAXPIDS];
static unsigned char sv_named[SV_MAXPIDS];
static int sv_nknown;

#ifdef SUPERVISE_TEST
static int sv_clock = -1;
static int sv_armed[T_COUNT];
static int sv_pending[T_COUNT];
static int sv_probes;
static int sv_holds;
static int sv_stops;
static int sv_eperms;
static int sv_rechecks;
static void sv_byte(char c);
static void sv_hold(int *count, const char *event);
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
static void __attribute__((format(printf, 1, 2)))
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
 * sv_trace: the run ledger's record of the events, in order: spawned (1),
 * term-sent (2, once), grace-end (3), kill-sent (4), group-empty (5),
 * reaped (6), each no earlier than the one before; group-left is noted
 */
static void
sv_trace(const char *line)
{
	int r = 0;

	if (strncmp(line, "spawned ", 8) == 0)
	{
		r = 1;
	}
	else if (strncmp(line, "term-sent ", 10) == 0)
	{
		r = 2;
	}
	else if (strncmp(line, "grace-end", 9) == 0)
	{
		r = 3;
	}
	else if (strncmp(line, "kill-sent", 9) == 0)
	{
		r = 4;
	}
	else if (strncmp(line, "group-empty", 11) == 0)
	{
		r = 5;
	}
	else if (strncmp(line, "reaped ", 7) == 0)
	{
		r = 6;
	}
	else if (strncmp(line, "group-left ", 11) == 0)
	{
		sv_group_left = 1;
	}
	if (r == 0)
	{
		return;
	}
	if (r < sv_rank || (r == 1 && sv_rank != 0) || (r == 2 && sv_terms++ > 0))
	{
		sv_order_bad = 1;
	}
	sv_rank = r;
}

/* sv_emit: one event line on --events; a reader that went away ends the events, not the run */
static void __attribute__((format(printf, 1, 2)))
sv_emit(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = sv_vline(line, sizeof(line), 0, fmt, ap);
	va_end(ap);
	sv_trace(line);
	if (sv_events < 0)
	{
		return;
	}
	if (sv_write_all(sv_events, line, (size_t)n) < 0)
	{
		sv_events = -1;
	}
}

static const char *
sv_signame(int sig)
{
	switch (sig)
	{
		case SIGINT: return "INT";
		case SIGTERM: return "TERM";
		case SIGHUP: return "HUP";
		default: return "?";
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
 * sv_fail. A list that fills the buffer counts one more.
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
	n = proc_listpgrppids(sv_leader, list, (int)sizeof(list));
	if (n < 0)
	{
		return 1;
	}
#ifdef SUPERVISE_TEST
	sv_hold(&sv_holds, "held");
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
		}
	}
	return live;
}

/* sv_exiting: the process kp describes runs no more of its program: a zombie, or past the start of its exit */
static int
sv_exiting(const struct kinfo_proc *kp)
{
	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag & P_WEXIT) != 0;
}

/* sv_note: text appended to desc, while it fits; "..." once it does not */
static void __attribute__((format(printf, 4, 5)))
sv_note(char *desc, size_t size, size_t *used, const char *fmt, ...)
{
	va_list ap;
	int m;

	if (*used + 4 >= size)
	{
		return;
	}
	va_start(ap, fmt);
	m = vsnprintf(desc + *used, size - *used, fmt, ap);
	va_end(ap);
	if (m < 0 || *used + (size_t)m + 4 >= size)
	{
		(void)snprintf(desc + *used, size - *used, " ...");
		*used = size;
		return;
	}
	*used += (size_t)m;
}

/*
 * sv_zombies: every member of the group, the leader included, is a zombie,
 * exiting (P_WEXIT) or gone, as the kernel's process table says. A process
 * it cannot read, or a listing it cannot make, is taken to run.
 * proc_pidinfo cannot tell: it fails alike for a zombie and for a process
 * of another user. desc gets each member as read: its pid and its p_stat,
 * P_WEXIT and p_flag, or "gone" or "unread".
 */
static int
sv_zombies(char *desc, size_t size)
{
	static pid_t list[SV_MAXPIDS];
	int n, i, all = 1, mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, 0 };
	struct kinfo_proc kp;
	size_t len, used = 0;

	desc[0] = '\0';
	n = proc_listpgrppids(sv_leader, list, (int)sizeof(list));
	if (n < 0 || n >= SV_MAXPIDS)
	{
		if (n < 0)
		{
			sv_note(desc, size, &used, " no listing: %s", strerror(errno));
		}
		else
		{
			sv_note(desc, size, &used, " too many to list");
		}
		return 0;
	}
	for (i = 0; i < n; i++)
	{
		mib[3] = list[i];
		len = sizeof(kp);
		memset(&kp, 0, sizeof(kp));
		if (list[i] <= 0 || sysctl(mib, 4, &kp, &len, NULL, 0) < 0)
		{
			sv_note(desc, size, &used, " %d unread", (int)list[i]);
			all = 0;
			continue;
		}
		if (len == 0)
		{
			sv_note(desc, size, &used, " %d gone", (int)list[i]);
			continue;
		}
		sv_note(desc, size, &used, " %d stat=%d wexit=%d flag=%#x", (int)list[i], (int)kp.kp_proc.p_stat,
			(kp.kp_proc.p_flag & P_WEXIT) != 0, (unsigned)kp.kp_proc.p_flag);
		if (!sv_exiting(&kp))
		{
			all = 0;
		}
	}
	return all;
}

/* sv_now: a monotonic time in ms; in the test build with the test clock, the time sv_pause has passed */
#ifdef SUPERVISE_TEST
static long long sv_vnow;
#endif

static long long
sv_now(void)
{
	struct timespec ts;

#ifdef SUPERVISE_TEST
	if (sv_clock != -1)
	{
		return sv_vnow;
	}
#endif
	if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
	{
		return 0;
	}
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* sv_pause: ms to pass; with the test clock, passed at once */
static void
sv_pause(long long ms)
{
	struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000 };

#ifdef SUPERVISE_TEST
	if (sv_clock != -1)
	{
		sv_vnow += ms;
		return;
	}
#endif
	while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
	{
	}
}

/*
 * sv_recheck: after a group signal refused with EPERM, the group read again
 * every SV_POLL_MS for at most SV_RECHECK_MS: 1 as soon as every member is
 * a zombie, exiting or gone; 0 when one still runs at the end, desc holding
 * the members as last read. Only this error path waits, so a stop that is
 * not refused takes no longer.
 */
#define SV_RECHECK_MS 100
#define SV_POLL_MS 5

static int
sv_recheck(char *desc, size_t size)
{
	long long end = sv_now() + SV_RECHECK_MS;

	for (;;)
	{
		if (sv_zombies(desc, size))
		{
			return 1;
		}
#ifdef SUPERVISE_TEST
		sv_hold(&sv_rechecks, "held-recheck");
#endif
		if (sv_now() >= end)
		{
			return 0;
		}
		sv_pause(SV_POLL_MS);
	}
}

/* sv_group: sig to the group, with the event that says so */
static void
sv_group(int sig, const char *event)
{
	int r;

	if (sig != 0)
	{
		pid_t g;
		int i;

		/* the ledger's check: a member named escaped that is in the group again is signalled with it */
		for (i = 0; i < sv_nknown; i++)
		{
			if (sv_named[i] && sv_alive(sv_known[i], &g) && g == sv_leader)
			{
				sv_esc_signalled = 1;
			}
		}
	}
	r = sig != 0 ? kill(-sv_leader, sig) : 0;

#ifdef SUPERVISE_TEST
	if (sig != 0 && sv_eperms > 0)
	{
		/* the byte E: the signal is sent, and its result taken as a refusal */
		sv_eperms--;
		r = -1;
		errno = EPERM;
	}
#endif
	if (r < 0 && errno != ESRCH)
	{
		char desc[320];
		int e = errno;

		/*
		 * macOS answers EPERM for a group whose members are all zombies
		 * (the unreaped leader alone, or a stop's TERM that ended every
		 * member before its CONT), and, seen on a CI runner, for one whose
		 * members are still being torn down: once nothing of it runs,
		 * within the re-check's bound, nothing is said. Else the line
		 * names each member as last read.
		 */
		if (e != EPERM || !sv_recheck(desc, sizeof(desc)))
		{
			if (e != EPERM)
			{
				(void)sv_zombies(desc, sizeof(desc));
			}
			sv_say("cannot signal the group %d: %s (members:%s)", (int)sv_leader, strerror(e), desc);
		}
	}
	if (event != NULL)
	{
		sv_emit("%s", event);
	}
}

static void
sv_arm(int t)
{
	struct kevent ev;

#ifdef SUPERVISE_TEST
	if (sv_clock >= 0)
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

/* sv_peek: the leader's status, leaving it unreaped; 1 once it has exited, 0 not yet (WNOHANG) */
static int
sv_peek(int options)
{
	siginfo_t si;

	memset(&si, 0, sizeof(si));
	while (waitid(P_PID, (id_t)sv_leader, &si, WEXITED | WNOWAIT | options) < 0)
	{
		if (errno != EINTR)
		{
			return -1;
		}
	}
	if (si.si_pid != sv_leader)
	{
		return 0;
	}
	sv_status = (si.si_code == CLD_EXITED) ? si.si_status : 128 + si.si_status;
	if (!sv_exited)
	{
		sv_exited = 1;
		sv_emit("exited status=%d", sv_status);
	}
	return 1;
}

/* sv_left_members: the members of the group that run, read after the reap (the ledger's check) */
static int
sv_left_members(void)
{
	static pid_t list[SV_MAXPIDS];
	int n, i, left = 0;
	pid_t g;

	n = proc_listpgrppids(sv_leader, list, (int)sizeof(list));
	for (i = 0; i < n && i < SV_MAXPIDS; i++)
	{
		if (list[i] > 0 && list[i] != sv_leader && sv_alive(list[i], &g) && g == sv_leader)
		{
			left++;
		}
	}
	return left;
}

/*
 * sv_end: the run's end: its own check, then one line in the run ledger,
 * and the status, which nothing here changes
 */
static int
sv_end(int st)
{
	const char *kind = NULL, *fault = NULL;
	char path[PATH_MAX + 32], line[160], when[32], who[sizeof(sv_caller)];
	size_t i, n;
	struct tm tm;
	time_t now;
	struct stat sb;
	int fd, want, reg;

#ifdef SUPERVISE_TEST
	fault = getenv("SUPERVISE_TEST_FAULT");
#endif
	want = sv_why == SV_DEADLINE ? 124 : sv_why != 0 ? sv_why : sv_status;
	if (fault != NULL && strcmp(fault, "status") == 0)
	{
		want++;
	}
	if (sv_order_bad || (fault != NULL && strcmp(fault, "order") == 0))
	{
		kind = "order";
	}
	else if (sv_esc_signalled || (fault != NULL && strcmp(fault, "escaped") == 0))
	{
		kind = "escaped";
	}
	else if (sv_group_left || sv_left > 0)
	{
		kind = "left";
	}
	else if (sv_fatal)
	{
		kind = "fatal";
	}
	else if (st != want)
	{
		kind = "status";
	}
	else if (sv_rank != 6)
	{
		kind = "order";
	}
	for (i = 0; sv_caller[i] != '\0'; i++)
	{
		unsigned char c = (unsigned char)sv_caller[i];

		who[i] = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' ? (char)c : '_';
	}
	who[i] = '\0';
	now = time(NULL);
	if (gmtime_r(&now, &tm) == NULL || strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%SZ", &tm) == 0)
	{
		(void)snprintf(when, sizeof(when), "unknown");
	}
	n = (size_t)snprintf(line, sizeof(line), "%s %s %s%s\n", when, who, kind != NULL ? "anomaly:" : "ok", kind != NULL ? kind : "");
	path[0] = '\0';
	if (getenv("SUPERVISE_LEDGER") != NULL && getenv("SUPERVISE_LEDGER")[0] != '\0')
	{
		(void)snprintf(path, sizeof(path), "%s", getenv("SUPERVISE_LEDGER"));
	}
	else
	{
		uint32_t size = PATH_MAX;
		char *slash;

		if (_NSGetExecutablePath(path, &size) == 0 && (slash = strrchr(path, '/')) != NULL)
		{
			(void)snprintf(slash, sizeof(path) - (size_t)(slash - path), "/supervise-ledger");
		}
		else
		{
			path[0] = '\0';
		}
	}
	/* never blocks (a FIFO, say, after the run has ended), and only a regular file is written */
	fd = path[0] != '\0' ? open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600) : -1;
	reg = fd >= 0 && fstat(fd, &sb) == 0 && S_ISREG(sb.st_mode);
	if (!reg || n >= PIPE_BUF || write(fd, line, n) != (ssize_t)n)
	{
		sv_say("cannot append to the run ledger: %s", fd < 0 && path[0] == '\0' ? "no path" : fd >= 0 && !reg ? "not a regular file" : n >= PIPE_BUF ? "line too long" : strerror(errno));
		sv_ledger_failed = 1;
	}
	if (fd >= 0)
	{
		(void)close(fd);
	}
	return st;
}

/* sv_finish: the group is empty: reap the leader, and the final status */
static int
sv_finish(void)
{
	siginfo_t si;

	sv_emit("group-empty");
	memset(&si, 0, sizeof(si));
	while (waitid(P_PID, (id_t)sv_leader, &si, WEXITED) < 0)
	{
		if (errno != EINTR)
		{
			sv_say("cannot reap the command %d: %s", (int)sv_leader, strerror(errno));
			sv_fatal = 1;
			return 126;
		}
	}
	sv_emit("reaped status=%d", sv_status);
	sv_left = sv_left_members();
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
	sv_group(sig, NULL);
#ifdef SUPERVISE_TEST
	sv_hold(&sv_stops, "held-stop");
#endif
	sv_group(SIGCONT, NULL);
	sv_emit("term-sent name=%s", sv_signame(sig));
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
		sv_fatal = 1;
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
		sv_group(SIGKILL, "kill-sent");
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
		sv_emit("group-left count=%d", live);
		sv_say("%d process%s of the group %d left %lld ms after the KILL: it may still run",
			live, live == 1 ? "" : "es", (int)sv_leader, sv_ms[T_AFTER]);
		sv_fatal = 1;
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

	n = read(sv_clock, buf, sizeof(buf));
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
		EV_SET(&ev, sv_clock, EVFILT_READ, EV_DELETE, 0, 0, NULL);
		(void)kevent(sv_kq, &ev, 1, NULL, 0, NULL);
		sv_clock = -2;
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
	int t = c == 'D' ? T_DEADLINE : c == 'G' ? T_GRACE : c == 'A' ? T_AFTER : -1;

	if (c == 'P')
	{
		/* a probe only observes: it wakes nothing */
		sv_probes++;
		return;
	}
	sv_woke = 1;
	if (c == 'H')
	{
		sv_holds++;
	}
	else if (c == 'S')
	{
		sv_stops++;
	}
	else if (c == 'E')
	{
		sv_eperms++;
	}
	else if (c == 'R')
	{
		sv_rechecks++;
	}
	else if (t >= 0 && sv_armed[t])
	{
		sv_armed[t] = 0;
		sv_fired[t] = 1;
	}
	else if (t >= 0)
	{
		sv_pending[t]++;
	}
}

/*
 * sv_hold: after an H, the next listing of the group says "held" and waits
 * for the byte L, so a test can change the group between the listing and
 * the count (after an S, the next stop says "held-stop" between its signal
 * and its CONT); the other bytes that come first are taken as they come
 */
static void
sv_hold(int *count, const char *event)
{
	char c;
	ssize_t n;

	if (*count == 0 || sv_clock < 0)
	{
		return;
	}
	(*count)--;
	sv_emit("%s", event);
	for (;;)
	{
		n = read(sv_clock, &c, 1);
		if (n < 0 && errno == EINTR)
		{
			continue;
		}
		if (n <= 0 || c == 'L')
		{
			return;
		}
		sv_byte(c);
	}
}
#endif

/* sv_signal: INT, TERM or HUP to this program; the first one, while the command runs, starts a stop */
static void
sv_signal(int sig)
{
	if (sv_ignored[sig])
	{
		sv_emit("ignored name=%s", sv_signame(sig));
		return;
	}
	sv_emit("signal name=%s", sv_signame(sig));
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
			else if (pass == 2 && e->filter == EVFILT_READ && (int)e->ident == sv_clock)
			{
				sv_tick();
			}
#endif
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
	sv_say("%s; usage: supervise [--timeout S] [--grace S] [--after-kill S] [--events FD] [--name LABEL] -- cmd args...", why);
	return 125;
}

int
main(int argc, char **argv)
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
			snprintf(sv_caller, sizeof(sv_caller), "%s", argv[i + 1]);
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
	sigaddset(&block, SIGINT);
	sigaddset(&block, SIGTERM);
	sigaddset(&block, SIGHUP);
	for (i = 0; i < (int)(sizeof(sv_watch) / sizeof(sv_watch[0])); i++)
	{
		if (sigaction(sv_watch[i], NULL, &sa) == 0 && sa.sa_handler == SIG_IGN)
		{
			sv_ignored[sv_watch[i]] = 1;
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
	for (i = 0; i < (int)(sizeof(sv_watch) / sizeof(sv_watch[0])); i++)
	{
		EV_SET(&ev, sv_watch[i], EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
		if (kevent(sv_kq, &ev, 1, NULL, 0, NULL) < 0)
		{
			sv_say("cannot watch %s: %s", sv_signame(sv_watch[i]), strerror(errno));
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
		if ((sv_clock = sv_fd(getenv("SUPERVISE_TEST_CLOCK_FD"))) < 0)
		{
			return sv_usage("SUPERVISE_TEST_CLOCK_FD is no open descriptor above 2");
		}
		EV_SET(&ev, sv_clock, EVFILT_READ, EV_ADD, 0, 0, NULL);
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
	if (err == 0 && sv_clock >= 0)
	{
		err = posix_spawn_file_actions_addclose(&fa, sv_clock);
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
#ifdef SUPERVISE_TEST
	/* SUPERVISE_TEST_TRACE: one event line the ledger's record sees before the real ones */
	if (getenv("SUPERVISE_TEST_TRACE") != NULL)
	{
		sv_trace(getenv("SUPERVISE_TEST_TRACE"));
	}
#endif
	sv_emit("spawned pid=%d pgid=%d", (int)sv_leader, (int)sv_leader);
	/* the leader watched before anything else is said; one that is already gone is seen by the peek */
	sv_track(sv_leader);
	if (sv_peek(sv_index(sv_leader) < 0 ? 0 : WNOHANG) < 0)
	{
		sv_say("cannot watch the command %d: %s", (int)sv_leader, strerror(errno));
		(void)kill(-sv_leader, SIGKILL);
		sv_fatal = 1;
		return sv_end(126);
	}
	if (sv_has_timeout)
	{
		sv_arm(T_DEADLINE);
	}
	/* a stop signal pending at entry was never posted to the kqueue */
	for (i = 0; i < (int)(sizeof(sv_watch) / sizeof(sv_watch[0])); i++)
	{
		if (sigismember(&pend, sv_watch[i]) == 1)
		{
			sv_signal(sv_watch[i]);
		}
	}

	for (;;)
	{
		struct kevent evs[64];
		int n;

		st = sv_woke ? sv_step() : -1;
		if (st >= 0)
		{
			return sv_end(st);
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
			sv_fatal = 1;
			return sv_end(126);
		}
		sv_batch(evs, n);
	}
}
