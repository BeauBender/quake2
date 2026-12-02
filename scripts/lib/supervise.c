/*
 * scripts/lib/supervise.c -- the harness's process supervisor (TASK218).
 *
 *   supervise [--timeout S] [--grace S] [--after-kill S] [--events FD]
 *             [--name LABEL] [--on-stop wait|end] -- cmd args...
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
 * A stopped command (FIX239): with --on-stop end, SIGCHLD is watched too
 * (EVFILT_SIGNAL, set before the spawn), and at each one, while the
 * command runs and no stop is due, the leader is asked whether it is
 * stopped now (waitid with WSTOPPED, WNOHANG and WNOWAIT); if so, "stopped"
 * is said and a stop starts as a TERM does. A leader that was continued
 * before the look is not reported. The other members are no children of
 * this program, so their stops post it no SIGCHLD: with --on-stop end, a
 * timer (EVFILT_TIMER, every SV_TICK_MS) reads each member of the group
 * from the process table while the command runs and no stop is due, and a
 * member stopped then starts the same stop (FIX275). With --on-stop wait
 * (the default) no timer is set and a stopped command is waited for as
 * any other.
 *
 * Status: the command's own (128+n when a signal this program did not send
 * ended it); 124 when the deadline stopped it; 128+n when a forwarded
 * signal n stopped it, and when a stop signal n stopped the command
 * (--on-stop end); 125 when it cannot be run (or the usage is wrong,
 * or its caller is gone before the command starts: re-parented, or gone
 * before its exit is watched; nothing is run then);
 * 126 when the group is not empty --after-kill seconds after the KILL, or
 * this program cannot go on watching: the command may still run, and the
 * caller must not free what it holds.
 *
 * Events, with --events FD, one line each: "spawned pid=P pgid=P",
 * "exited status=S" (the leader's exit, seen), "deadline",
 * "signal name=N", "ignored name=N", "term-sent name=N", "grace-end",
 * "kill-sent", "escaped pid=Q", "parent-gone pid=Q", "stopped pid=P name=N",
 * "group-empty",
 * "group-left count=K" and
 * "reaped status=S". On standard error it writes only its own lines, each
 * starting "supervise: " (a control byte in an argument it names is
 * written as \ooo), and never a job notice: it exits with a status
 * and is never ended by INT, TERM or HUP. A closed standard descriptor is
 * opened on /dev/null first, for this program and the command.
 *
 * The test build (-DSUPERVISE_TEST) reads the timers from the descriptor
 * SUPERVISE_TEST_CLOCK_FD when it is set: the byte D ends the deadline, G
 * the grace, A the after-kill wait and T the members' tick of --on-stop end
 * (a byte that comes before its timer is set is kept for it), and P answers "probe" once everything the kernel
 * posted before it has been handled; a probe only observes, so a batch of
 * probes alone does not count the group again. H makes the next listing of
 * the group say "held" and wait for the byte L; S makes the next stop say
 * "held-stop" between its signal and its CONT and wait for L there; E
 * makes the next signal to the group sent as ever but taken as refused
 * with EPERM (the case eperm-live). R makes the next re-check of a refused
 * group say "held-recheck" after its first read and wait for L there (the
 * case eperm-exiting). U makes every process but the leader one this
 * program can neither watch nor read from then on, as a member of
 * another user in a full watch table would be (the case unread, FIX226).
 * With the test clock the re-check's 100 ms pass at
 * once, a poll at a time, so no case waits on time. With
 * SUPERVISE_TEST_PARENT_HOLD, a descriptor, it says "parent-hold pid=Q"
 * between its read of the caller's pid and the watch, and waits there for
 * a byte (the case parent-race). SV_MAXPIDS, the size of the
 * watch table (4096), can be set smaller for a test. Built on first use by
 * scripts/lib/supervise.sh; tested by tests/check-supervise.sh.
 */

#include <sys/types.h>
#include <sys/event.h>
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

enum { T_DEADLINE, T_GRACE, T_AFTER, T_TICK, T_COUNT };
enum { PH_RUN, PH_GRACE, PH_AFTER };

static const int sv_watch[] = { SIGINT, SIGTERM, SIGHUP };

static char sv_label[65] = "supervise";
static int sv_events = -1;
static int sv_kq = -1;
static pid_t sv_leader;
/*
 * SV_TICK_MS: the members' tick of --on-stop end (FIX275). A stopped member
 * holds a caller's lock at most this long more; each tick lists the group
 * once and reads each member once, so its cost is a few kernel calls a
 * second, and nothing at all with --on-stop wait.
 */
#define SV_TICK_MS 1000

static long long sv_ms[T_COUNT] = { 0, 10000, 2000, SV_TICK_MS };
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
static int sv_onstop;      /* --on-stop end: a stopped leader or member starts a stop (FIX239, FIX275) */
static int sv_stopsig;     /* the stop signal that stopped the leader or a member, once seen */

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
static int sv_unreads;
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

/* sv_emit: one event line on --events; a reader that went away ends the events, not the run */
static void __attribute__((format(printf, 1, 2)))
sv_emit(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	int n;

	if (sv_events < 0)
	{
		return;
	}
	va_start(ap, fmt);
	n = sv_vline(line, sizeof(line), 0, fmt, ap);
	va_end(ap);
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
		case SIGSTOP: return "STOP";
		case SIGTSTP: return "TSTP";
		case SIGTTIN: return "TTIN";
		case SIGTTOU: return "TTOU";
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

/*
 * sv_read: pid as the kernel's process table says (sysctl KERN_PROC_PID,
 * which reads a process of another user as it reads one's own): 1 with *kp
 * filled, 0 when there is no such process (ESRCH, or an empty answer), or
 * SV_UNREAD when it cannot be read. Every read of a process's state goes
 * through it (FIX226), and each caller takes SV_UNREAD as a process that
 * runs: proc_pidinfo, read before, fails alike for a zombie and for a
 * running process of another user, so a member that became another user's
 * (setuid) could be counted gone and the group taken as empty.
 */
#define SV_UNREAD (-1)

static int
sv_read(pid_t pid, struct kinfo_proc *kp)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid };
	size_t len = sizeof(*kp);
	int r;

	memset(kp, 0, sizeof(*kp));
	if (pid <= 0)
	{
		return SV_UNREAD;
	}
	r = sysctl(mib, 4, kp, &len, NULL, 0);
#ifdef SUPERVISE_TEST
	if (sv_unreads && pid != sv_leader)
	{
		/* the byte U: the read is refused, as for a process this program may not read */
		r = -1;
		errno = EPERM;
	}
#endif
	if (r < 0)
	{
		return errno == ESRCH ? 0 : SV_UNREAD;
	}
	if (len == 0)
	{
		return 0;
	}
	return len == sizeof(*kp) ? 1 : SV_UNREAD;
}

/*
 * sv_alive: 0 when pid is gone (no such process, or a zombie); else 1, with
 * its group in *pgid, or -1 there when it cannot be read: a process that
 * cannot be read is taken to run (FIX226)
 */
static int
sv_alive(pid_t pid, pid_t *pgid)
{
	struct kinfo_proc kp;
	int r = sv_read(pid, &kp);

	*pgid = -1;
	if (r == SV_UNREAD)
	{
		return 1;
	}
	if (r == 0 || kp.kp_proc.p_stat == SZOMB)
	{
		return 0;
	}
	*pgid = kp.kp_eproc.e_pgid;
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
#ifdef SUPERVISE_TEST
		if (sv_unreads && p != sv_leader)
		{
			/* the byte U: the watch is not set, as in a full table */
			continue;
		}
#endif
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
 * A listed process that cannot be read is counted, watched or not, and
 * never named (FIX226). A listed process that could not be watched and
 * does not count is put in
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
		if (sv_alive(p, &g) ? g == sv_leader || g == -1 : k >= 0)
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
		if (!sv_gone[i] && g != sv_leader && g != -1)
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
 * Each is read by sv_read. desc gets each member as read: its pid and its
 * p_stat, P_WEXIT and p_flag, or "gone" or "unread".
 */
static int
sv_zombies(char *desc, size_t size)
{
	static pid_t list[SV_MAXPIDS];
	int n, i, r, all = 1;
	struct kinfo_proc kp;
	size_t used = 0;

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
		r = sv_read(list[i], &kp);
		if (r == SV_UNREAD)
		{
			sv_note(desc, size, &used, " %d unread", (int)list[i]);
			all = 0;
			continue;
		}
		if (r == 0)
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
	int r = sig != 0 ? kill(-sv_leader, sig) : 0;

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
			return 126;
		}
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
		sv_stop((sv_why == 0 || sv_why == SV_DEADLINE || sv_stopsig != 0) ? SIGTERM : sv_why - 128);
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
	int t = c == 'D' ? T_DEADLINE : c == 'G' ? T_GRACE : c == 'A' ? T_AFTER : c == 'T' ? T_TICK : -1;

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
	else if (c == 'U')
	{
		sv_unreads = 1;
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

/*
 * sv_stopped: at a SIGCHLD, with --on-stop end, while the command runs and
 * no stop is due: the leader stopped now starts a stop as a TERM does, and
 * the status is 128+n, n the stop signal (FIX239). WNOWAIT leaves the
 * report, WNOHANG does not wait, and without WEXITED an exit is not
 * reported here (sv_peek's).
 */
static void
sv_stopped(void)
{
	siginfo_t si;

	if (!sv_onstop || sv_phase != PH_RUN || sv_exited || sv_why != 0)
	{
		return;
	}
	memset(&si, 0, sizeof(si));
	while (waitid(P_PID, (id_t)sv_leader, &si, WSTOPPED | WNOHANG | WNOWAIT) < 0)
	{
		if (errno != EINTR)
		{
			return;
		}
	}
	if (si.si_pid != sv_leader || si.si_code != CLD_STOPPED)
	{
		return;
	}
	sv_stopsig = si.si_status;
	sv_emit("stopped pid=%d name=%s", (int)sv_leader, sv_signame(sv_stopsig));
	sv_why = 128 + sv_stopsig;
}

/*
 * sv_members: at the tick of --on-stop end, while the command runs and no
 * stop is due: a member of the group other than the leader (the leader's
 * stop is sv_stopped's) stopped now starts the stop a stopped leader does,
 * and the status is 128+n, n the signal that stopped it (FIX275). Each
 * listed pid is read from the process table (sv_read, which also reads a
 * member of another user; one it cannot read is not taken as stopped) and
 * taken only when it is still in the group:
 * the leader is unreaped while it runs, so no other process can hold the
 * group's id, and a pid that went to another process since the listing is
 * a member only if it is in the group. A member continued before the read
 * is not reported. Else the tick is set again.
 */
static void
sv_members(void)
{
	static pid_t list[SV_MAXPIDS];
	int n, i, sig;
	struct kinfo_proc kp;

	/* the tick is set only with --on-stop end (main), so the default never comes here */
	if (sv_phase != PH_RUN || sv_exited || sv_why != 0)
	{
		return;
	}
	n = proc_listpgrppids(sv_leader, list, (int)sizeof(list));
	for (i = 0; i < n && i < SV_MAXPIDS; i++)
	{
		if (list[i] == sv_leader || list[i] <= 0)
		{
			continue;
		}
		if (sv_read(list[i], &kp) != 1 || kp.kp_eproc.e_pgid != sv_leader || kp.kp_proc.p_stat != SSTOP)
		{
			continue;
		}
		sig = kp.kp_proc.p_xstat;
		sv_stopsig = sig > 0 && sig < NSIG ? sig : SIGSTOP;
		sv_emit("stopped pid=%d name=%s", (int)list[i], sv_signame(sv_stopsig));
		sv_why = 128 + sv_stopsig;
		return;
	}
	sv_arm(T_TICK);
}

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
			else if (pass == 1 && e->filter == EVFILT_SIGNAL && (int)e->ident == SIGCHLD)
			{
				sv_stopped();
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
	if (sv_fired[T_TICK])
	{
		sv_fired[T_TICK] = 0;
		sv_members();
	}
}

static int
sv_usage(const char *why)
{
	sv_say("%s; usage: supervise [--timeout S] [--grace S] [--after-kill S] [--events FD] [--name LABEL] [--on-stop wait|end] -- cmd args...", why);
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
			continue;
		}
		else if (strcmp(argv[i], "--on-stop") == 0)
		{
			if (strcmp(argv[i + 1], "end") != 0 && strcmp(argv[i + 1], "wait") != 0)
			{
				return sv_usage("--on-stop is wait or end");
			}
			sv_onstop = strcmp(argv[i + 1], "end") == 0;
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
	 * --on-stop end: SIGCHLD, at its default (above) and never blocked, is
	 * watched before the spawn, so no stop of the leader comes before the
	 * watch (FIX239)
	 */
	if (sv_onstop)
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
	/* --on-stop end: the members' tick (FIX275); none with wait */
	if (sv_onstop)
	{
		sv_arm(T_TICK);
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
