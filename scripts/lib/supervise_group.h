/*
 * scripts/lib/supervise_group.h -- how the harness stops a command's
 * process group: the one rule of the two programs that own such a group,
 * the supervisor (supervise.c) and the heavy-job lock's grant (grant.c).
 * TASK372, docs/runbook/TASK372.md. It needs nothing but the system's
 * headers and what the program that includes it defines first:
 *
 *   SG_SAY(fmt, ...)    one line on standard error, in the program's name
 *   SG_EMIT(fmt, ...)   one event line
 *   SG_BYTE(c)          with SUPERVISE_TEST: one byte of the test clock
 *   SG_SENT(to)         if it is there: a signal goes to to, as in kill(2)
 *
 * The rule:
 *
 *   signals   sg_forward: each of them, sent to the program, stops the
 *             command, unless it was ignored when the program started.
 *   stop      sg_stop: the signal, then CONT, since a stopped process
 *             handles no signal until it goes on; a grace; then KILL
 *             (sg_group) and a second, shorter wait.
 *   refused   sg_group: kill(2) answers EPERM for a group of zombies, and
 *             for one whose members are still being torn down, so a refusal
 *             says nothing by itself: the members are read again for at
 *             most SG_RECHECK_MS, and it is said only if one still runs.
 *   gone      sg_left: no member of the group can still run its program. A
 *             zombie (it only waits to be reaped) and a process past the
 *             start of its exit cannot; a process that cannot be read, or a
 *             group that cannot be listed (sg_list), is taken to run. A
 *             process that is still being torn down is waited for within
 *             the bounds of the stop, and holds nothing past them: no
 *             signal ends it, and it may stay so.
 *   left      sg_survived: a member outlived the KILL, or nothing tells that
 *             it did not (the line then says that the process table cannot
 *             be read). It is said and emitted, and what the program holds
 *             for the command stays held.
 *
 * A caller keeps the group's leader unreaped until the group is gone, so
 * the group's id names no other group meanwhile, and it never passes a
 * group id of 0 or 1 or its own group (sg_group refuses them).
 *
 * Where the two programs differ, and why:
 *
 *   - The supervisor waits on one kqueue, for the deadline, the caller's
 *     exit and each member's, and names what leaves the group, so it counts
 *     the group from those events (sv_count) and asks sg_left only after a
 *     refusal. The grant has one child to wait for, and polls sg_left.
 *   - The supervisor sends the signal it got to the whole group. The grant
 *     sends cmd alone TERM first, since cmd may be a shell that stops its
 *     own command (the lock shell; with --self-stop it is not KILLed after
 *     the grace either), and stops the group once cmd has ended.
 *   - After a KILL that a member outlived the supervisor exits (126), and
 *     its caller keeps what it holds. The grant is itself what holds the
 *     lock's units, so it stays, KILLs again and frees them once the group
 *     is gone.
 *
 * The test build (-DSUPERVISE_TEST) takes these bytes of the test clock
 * (sg_clock) in both programs: H makes the next listing of the group say
 * "held" and wait for the byte L (never a re-check's listing); S makes the
 * next stop say "held-stop" between its signal and its CONT and wait for L;
 * R makes the next re-check of a refused group say "held-recheck" after its
 * first read and wait for L; E makes the next signal to the group sent as
 * ever but taken as refused with EPERM. Until the same byte comes again, K
 * withholds each KILL of a stop, taken as sent, N makes every listing of the
 * group fail, and U every read of a member (sg_read). With the test clock
 * the re-check's time passes at once, a poll at a time, so no case waits on
 * time.
 */
#ifndef SUPERVISE_GROUP_H
#define SUPERVISE_GROUP_H

#include <sys/types.h>
#include <sys/sysctl.h>
#include <errno.h>
#include <libproc.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SG_MAXPIDS 4096
/* the re-check of a refused signal, and its poll */
#define SG_RECHECK_MS 100
#define SG_POLL_MS 5
/* the listings of one look at the group (sg_left) */
#define SG_LOOKS 100
/* room for the members as last read, in a line */
#define SG_DESC 320

/* the signals that stop the command when they reach the program */
static const int sg_forward[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
#define SG_NFORWARD ((int)(sizeof(sg_forward) / sizeof(sg_forward[0])))

/* inline, since the grant names no signal */
static inline const char *
sg_signame(int sig)
{
	switch (sig)
	{
		case SIGINT: return "INT";
		case SIGTERM: return "TERM";
		case SIGHUP: return "HUP";
		case SIGQUIT: return "QUIT";
		default: return "?";
	}
}

#ifdef SUPERVISE_TEST
static int sg_clock = -1;
static long long sg_vnow;
static int sg_holds;
static int sg_stops;
static int sg_rechecks;
static int sg_eperms;
static int sg_nokill;
static int sg_nolist;
static int sg_noread;

/* sg_byte: a byte of the test clock that both programs take; 0 for another */
static int
sg_byte(char c)
{
	switch (c)
	{
		case 'H': sg_holds++; return 1;
		case 'S': sg_stops++; return 1;
		case 'R': sg_rechecks++; return 1;
		case 'E': sg_eperms++; return 1;
		case 'K': sg_nokill = !sg_nokill; return 1;
		case 'N': sg_nolist = !sg_nolist; return 1;
		case 'U': sg_noread = !sg_noread; return 1;
		default: return 0;
	}
}

/*
 * sg_hold: once armed (*count), says event and waits for the byte L, so a
 * test can change the group at that point; the other bytes that come first
 * are taken as they come
 */
static void
sg_hold(int *count, const char *event)
{
	char c;
	ssize_t n;

	if (*count == 0 || sg_clock < 0)
	{
		return;
	}
	(*count)--;
	SG_EMIT("%s", event);
	for (;;)
	{
		n = read(sg_clock, &c, 1);
		if (n < 0 && errno == EINTR)
		{
			continue;
		}
		if (n <= 0 || c == 'L')
		{
			return;
		}
		SG_BYTE(c);
	}
}
#endif

/* sg_now: a monotonic time in ms; with the test clock, the time sg_pause has passed */
static long long
sg_now(void)
{
	struct timespec ts;

#ifdef SUPERVISE_TEST
	if (sg_clock != -1)
	{
		return sg_vnow;
	}
#endif
	if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
	{
		return 0;
	}
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* sg_pause: ms to pass; with the test clock, passed at once */
static void
sg_pause(long long ms)
{
	struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000 };

#ifdef SUPERVISE_TEST
	if (sg_clock != -1)
	{
		sg_vnow += ms;
		return;
	}
#endif
	while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
	{
	}
}

/* sg_exiting: the process kp describes runs no more of its program: a zombie, or past the start of its exit */
static int
sg_exiting(const struct kinfo_proc *kp)
{
	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag & P_WEXIT) != 0;
}

/* sg_note: text appended to desc, while it fits; "..." once it does not */
static void __attribute__((format(printf, 4, 5)))
sg_note(char *desc, size_t size, size_t *used, const char *fmt, ...)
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

/* the last look at the group could not list it, or could not read a member of it */
static int sg_blind;

/* sg_list: the processes of the group into list, and how many; -1 when they cannot be listed, for which the system gives 0 and errno */
static int
sg_list(pid_t pgid, pid_t *list, size_t size)
{
	int n;

	errno = 0;
	n = proc_listpgrppids(pgid, list, (int)size);
#ifdef SUPERVISE_TEST
	if (sg_nolist)
	{
		n = 0;
		errno = EPERM;
	}
#endif
	sg_blind = n < 0 || (n == 0 && errno != 0);
	return sg_blind ? -1 : n;
}

/* sg_read: the kernel's entry of the process pid into kp: 1, 0 when there is none, -1 when it cannot be read */
static int
sg_read(pid_t pid, struct kinfo_proc *kp)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid };
	size_t len = sizeof(*kp);

#ifdef SUPERVISE_TEST
	if (sg_noread)
	{
		return -1;
	}
#endif
	memset(kp, 0, sizeof(*kp));
	return pid <= 0 || sysctl(mib, 4, kp, &len, NULL, 0) < 0 ? -1 : len != 0;
}

/*
 * sg_left: the members of the group, its leader included, that can still
 * run their program, as the kernel's process table says; 0 when the group
 * is gone. A process it cannot read counts, and so does a listing it cannot
 * make. (proc_pidinfo cannot tell: it fails alike for a zombie and for a
 * process of another user.)
 *
 * A listing is read one member at a time, so a member may fork and then
 * exit after the listing and before it is read: nothing listed runs, and
 * its child does. So 0 is an answer only when every process of the listing
 * was read as ended before that listing was made; else the group is listed
 * again, which shows the child.
 *
 * *torn, which only a wait for the group asks for, gets the members past
 * the start of their exit that are no zombies yet: they run no more of
 * their program, but the kernel still frees what they had. desc gets each
 * member as last read: its pid and its p_stat, P_WEXIT and p_flag, or
 * "gone" or "unread".
 */
static int
sg_left(pid_t pgid, int *torn, char *desc, size_t size)
{
	static pid_t list[SG_MAXPIDS], ended[SG_MAXPIDS];
	int n, i, j, got, left, down, more, look, nended = 0;
	struct kinfo_proc kp;
	size_t used;

	for (look = 0; look < SG_LOOKS; look++)
	{
		desc[0] = '\0';
		used = 0;
		left = down = more = 0;
		n = sg_list(pgid, list, sizeof(list));
		if (n < 0 || n >= SG_MAXPIDS)
		{
			sg_note(desc, size, &used, " no listing: %s", n < 0 ? strerror(errno) : "too many");
			return 1;
		}
#ifdef SUPERVISE_TEST
		if (torn != NULL)
		{
			sg_hold(&sg_holds, "held");
		}
#endif
		for (i = 0; i < n; i++)
		{
			got = sg_read(list[i], &kp);
			if (got < 0)
			{
				sg_note(desc, size, &used, " %d unread", (int)list[i]);
				sg_blind = 1;
				left++;
				continue;
			}
			if (got == 0)
			{
				sg_note(desc, size, &used, " %d gone", (int)list[i]);
			}
			else
			{
				sg_note(desc, size, &used, " %d stat=%d wexit=%d flag=%#x", (int)list[i], (int)kp.kp_proc.p_stat,
					(kp.kp_proc.p_flag & P_WEXIT) != 0, (unsigned)kp.kp_proc.p_flag);
				if (!sg_exiting(&kp))
				{
					left++;
				}
				else if (kp.kp_proc.p_stat != SZOMB)
				{
					down++;
				}
			}
			for (j = 0; j < nended && ended[j] != list[i]; j++)
			{
			}
			more |= j == nended;
		}
		if (torn != NULL)
		{
			*torn = down;
		}
		if (left > 0 || !more)
		{
			return left;
		}
		memcpy(ended, list, (size_t)n * sizeof(ended[0]));
		nended = n;
	}
	return 1;
}

/*
 * sg_recheck: after a signal refused with EPERM, the group read again every
 * SG_POLL_MS for at most SG_RECHECK_MS: 1 as soon as it is gone, 0 when a
 * member still runs at the end, desc holding the members as last read. Only
 * this error path waits, so a stop that is not refused takes no longer.
 */
static int
sg_recheck(pid_t pgid, char *desc, size_t size)
{
	long long end = sg_now() + SG_RECHECK_MS;

	for (;;)
	{
		if (sg_left(pgid, NULL, desc, size) == 0)
		{
			return 1;
		}
#ifdef SUPERVISE_TEST
		sg_hold(&sg_rechecks, "held-recheck");
#endif
		if (sg_now() >= end)
		{
			return 0;
		}
		sg_pause(SG_POLL_MS);
	}
}

/* sg_send: the kill(2) of a stop: to is a process, or the negative of a group */
static int
sg_send(pid_t to, int sig)
{
	int r;

#ifdef SUPERVISE_TEST
	if (sig == SIGKILL && sg_nokill)
	{
		return 0;
	}
#endif
#ifdef SG_SENT
	SG_SENT(to);
#endif
	r = kill(to, sig);
#ifdef SUPERVISE_TEST
	if (to < 0 && sg_eperms > 0)
	{
		sg_eperms--;
		r = -1;
		errno = EPERM;
	}
#endif
	return r;
}

/*
 * sg_group: sig to the group, and one line when it is refused while a
 * member still runs. ESRCH, an empty group, is no refusal. EPERM is
 * macOS's answer for a group of zombies too (the unreaped leader alone, or
 * a stop's TERM that ended every member before its CONT) and, seen on a CI
 * runner, for one whose members are still being torn down: nothing is said
 * once the group is gone within the re-check. Else the line names each
 * member as last read.
 */
static void
sg_group(pid_t pgid, int sig)
{
	char desc[SG_DESC];
	int e;

	if (pgid <= 1 || pgid == getpgrp() || sg_send(-pgid, sig) == 0 || errno == ESRCH)
	{
		return;
	}
	e = errno;
	if (e == EPERM && sg_recheck(pgid, desc, sizeof(desc)))
	{
		return;
	}
	if (e != EPERM)
	{
		(void)sg_left(pgid, NULL, desc, sizeof(desc));
	}
	SG_SAY("cannot signal the group %d: %s (members:%s)", (int)pgid, strerror(e), desc);
}

/* sg_stop: the start of a stop: sig, then CONT, to the group */
static void
sg_stop(pid_t pgid, int sig)
{
	sg_group(pgid, sig);
#ifdef SUPERVISE_TEST
	sg_hold(&sg_stops, "held-stop");
#endif
	sg_group(pgid, SIGCONT);
}

/*
 * sg_survived: left members of the group outlived the KILL by ms, as far as
 * can be told: the event and the line; then says what follows
 */
static void
sg_survived(pid_t pgid, int left, long long ms, const char *then)
{
	SG_EMIT("group-left count=%d", left);
	SG_SAY("%d process%s of the group %d left %lld ms after the KILL: %s%s", left, left == 1 ? "" : "es", (int)pgid, ms,
		sg_blind ? "the process table cannot be read, so " : "", then);
}

#endif
