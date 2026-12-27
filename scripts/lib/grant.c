/*
 * scripts/lib/grant.c -- the heavy-job lock's grant of declared resources
 * (TASK258 slices 2 and 3a, record 0017 sections 1 to 3).
 *
 *   grant --dir STATE [--needs "WORDS"] [--cpu N | --cpu-default N] [--wait S]
 *         [--grace S] [--self-stop] [--label L] [--events FD] -- cmd args...
 *   grant --dir STATE --status [--wait S]
 *
 * Asks for the set of resources WORDS names (timing, display, simulator,
 * cpu, exclusive; none, or no --needs, means cpu), all at once, runs cmd
 * once it holds all of them, and frees them when cmd has exited and
 * cmd's process group is gone (FIX314, below).
 *
 * The state is STATE, a directory owned by this user and not writable by
 * group or others (made with mode 0700 when it is not there). STATE is an
 * absolute path that ends in neither '/' nor a last component "." or ".."
 * (64): its last component is the directory itself, and is never a link.
 * Links in the components before it are followed (macOS's /tmp is one). It
 * is opened once, with O_NOFOLLOW, and checked on that descriptor;
 * every file in it is opened with openat on that descriptor, so a path
 * renamed or replaced later cannot redirect an open. Every state file is
 * opened without blocking (O_NONBLOCK) and must be a regular file (fstat):
 * anything else (a fifo planted as a ticket, say) is skipped where the file
 * is only read, and refused (70) where it must be written, so no open can
 * hold a call past its --wait. A state file opened to be written (the
 * guard, seq, cpu, a unit, a ticket, a holder file) must also have exactly
 * one name (st_nlink 1), or it is refused (70): a hard link planted in
 * STATE cannot carry a write to a file elsewhere. A label is kept on one
 * line, with the C0 and C1 controls (U+0080 to U+009F as UTF-8, and a byte
 * 0x80 to 0x9f outside a valid sequence) shown as '?'.
 * Every unit of a resource is a file in it,
 * "u.<resource>.<k>": one for timing, display, simulator and exclusive, N
 * for cpu (--cpu, else --cpu-default, else 2; at most 16). N belongs to
 * the holds of cpu units, not to the state (FIX323): while a cpu unit is
 * held, or a live ticket of an older tree's grant wants cpu units, the N
 * in force is the one the file "cpu" records, which a call with no --cpu
 * takes and a call whose --cpu names another is refused for (78, until
 * those holds and that waiter end); otherwise nothing is in force, and a
 * call granted a set that takes cpu units records its own N. Every
 * decision decides N again, under the guard, so two holds that count
 * different N never overlap, and at most N cpu units are held at once. An
 * older tree's grant (before FIX323) reads the record once, when it takes
 * its ticket, and is granted by that N, so the record never changes under
 * its live ticket. This grant's tickets carry a mark (below) that an older
 * grant's lack: their waiters decide N again at each decision, so they bind
 * no N. A set that takes no cpu unit compares and records nothing.
 * A unit is held by an advisory lock (flock,
 * LOCK_EX) on a descriptor of this process, so the kernel frees it when
 * this process ends, however it ends (KILL included), with no pid read and
 * no ps. Every descriptor this program opens is opened close-on-exec, and
 * cmd is started with fork and exec, so only this process holds the grant:
 * cmd, and anything that escapes from it, holds none of it, and nor does
 * the watcher (below), which closes every descriptor it was forked with
 * before cmd may run.
 *
 * The guard. One file, "guard", is locked (LOCK_EX) for the whole of each
 * decision and of nothing else: the read of the queue, the try of every unit
 * the set needs (LOCK_NB), and either the grant or the release of every unit
 * just taken. So no other decision sees part of a set, the all-or-none
 * choice and the arrival order are one atomic step, and nothing is ever
 * held while waiting (record 0017, rules 1 and 2). No event, message or
 * --status line is written while it is held: a call that ends gives up its
 * units, its ticket and the guard first (let_go), so a reader that does not
 * read holds up that call alone (FIX315); a call whose "waiting" or
 * "granted" event is not read keeps its ticket or its units, past its
 * --wait, and holds later calls back until the reader reads or goes.
 *
 * The order (rule 3). A waiter holds a ticket, "q.<seq>", with seq from the
 * file "seq" (read and written under the guard) and its set, its pid, the
 * time it asked and its label in it, one a line, locked LOCK_EX while it
 * waits. The set's line is the set's number, a blank and the mark
 * "recounts" (FIX323); an older grant writes the number alone, and reads
 * the set with strtol, which stops at the blank, so it reads this grant's
 * tickets as before. Nothing but this grant writes that line (the label
 * is on a line of its own, and a newline in it is shown as '?'). A
 * waiter is granted when every unit it needs is free and no earlier live
 * ticket wants any resource it wants; timing and exclusive want every
 * resource. A ticket whose lock can be taken belongs to a waiter that is
 * gone, and is removed by whoever reads it. Only "q." and a plain decimal
 * number (digits, no leading zero, 1 to LLONG_MAX) names a ticket; any other
 * name is left alone, and a counter that is not such a number with room for
 * the next is refused (70) and not changed (FIX315). Between two decisions a waiter
 * blocks on the lock of what holds it back (the earlier ticket, or the
 * first busy unit), woken by its release and at least every GRANT_TICK_MS
 * by a timer, and gives up after --wait seconds (3600; 0 to 999999999, and
 * 0 is one try). The same bound covers the wait for the guard itself: it
 * is tried (LOCK_NB), then waited on with the same timer, until the
 * deadline.
 *
 * Nested calls (rule 2). The holder sets GRANT_TOKEN in cmd's environment,
 * 16 hex digits naming its holder file "h.<token>", which it keeps locked
 * and which holds its set, its pid, cmd's pid, the time it was granted (in
 * seconds since the epoch) and its label. A call that finds a live holder
 * file for its GRANT_TOKEN in STATE is nested: when its set lies inside the
 * holder's (timing and exclusive cover every resource) it runs cmd at once
 * in its own place (exec); otherwise it is refused at once, naming what is
 * missing, and never waits while its holder holds. A token whose holder
 * file is not locked (its holder is gone, KILL included) names no holder,
 * and the call asks for the grant like any other. A pass-through marks
 * cooperation between a holder and the commands it starts; it is not access
 * control: any process of this user that knows a live token can pass. So
 * the token is not a secret, and may be logged and shown (--status shows
 * it).
 *
 * --status takes the guard (within --wait) and prints one line per live
 * holder file, "held token=T needs=A,B pid=P child=C since=S label=L", then
 * one per live ticket in the order of the queue, "waiter=SEQ needs=A,B
 * pid=P since=S label=L", then, while K cpu units are held, "cpu=N held=K"
 * (N the count in force); it removes nothing, and prints nothing when
 * STATE is not there. It gathers under the guard and writes without it. What
 * a state file says is not trusted: a holder is shown only by a name of 16
 * hex digits, a pid or a time that is not digits alone as '?', and a label
 * cleaned as above (FIX315).
 *
 * The group (FIX314). cmd is started in a process group of its own
 * (setpgid, in cmd and here, before cmd's signal state is set), so
 * what cmd leaves running when it exits (a "sleep &", say) is still in
 * that group. Once cmd has exited,
 * however it ended (a stop included), the group is stopped before the
 * units are freed, by the rule that supervise_group.h beside this file
 * keeps for this program and the supervisor (TASK372): TERM and CONT to the
 * group, up to --grace S seconds (1 to 999999999, default 2) for it to be
 * gone, then KILL to the group and up to GRANT_GRACE_MS again. A caller
 * whose command runs a supervisor of its own in the group gives a --grace
 * longer than that supervisor's, so the KILL does not end the supervisor
 * before its own stop is done (the lock passes its grace plus 5). After a
 * stop the same --grace bounds cmd itself (below, the stop of cmd). cmd is
 * waited for without being reaped (waitid, WNOWAIT) and reaped only after
 * the stop, so while the group is stopped its id is still held by cmd and
 * cannot name another group. The group is gone when no member of it can
 * still run, as the kernel's process table says; a refused signal (EPERM)
 * is no proof of it, and a zombie that waits to be reaped (cmd, say) holds
 * nothing. A group id of 0 or 1, or the grant's own group, is never
 * signalled. A process that leaves the group (setsid, setpgid) is not
 * followed.
 *
 * A member that outlives the KILL (record 0017, section 3, rule 4) keeps
 * the units held: this program says so ("group-left", and a line on
 * standard error with the group's id), sends the KILL again every
 * GRANT_TICK_MS, and frees the units and ends once the group is gone,
 * however long that takes. A stop sent to it meanwhile changes nothing; a
 * KILL of it frees the units at once, as ever. Where the process table
 * cannot be read, nothing shows that the group is gone, so only that KILL
 * ends the hold, and the line says so and gives this program's pid. The
 * same line and event come for a cmd that outlives the KILL of its own
 * stop, below. They come once for a hold, for the first of the two, and
 * once more when only the second finds that the table cannot be read.
 *
 * A grant ended by KILL frees its units at once (the kernel), and its
 * watcher KILLs cmd's group: a
 * process the grant starts in that group, which holds the read end of a
 * pipe whose write end only the grant holds and KILLs the group, itself
 * with it, when it sees that end close (watch_group). A TERM to the group
 * ends the watcher too: this program's own, while it stops the group once
 * cmd has exited, or one that cmd or another process sends to the group
 * (cmd's own "kill 0", say). A KILL of the grant after it leaves a member
 * that ignores TERM running with the units free. This program does not
 * close that; the lock does, for its own command (FIX425, #1443): its
 * process group is on record before it starts, and the next lock run waits
 * while that group has a member, unless it was itself called from that
 * group (scripts/bench/core/lock.sh). The watcher holds
 * nothing else of the grant: it closes every descriptor it was forked
 * with (the units, the holder file, the events, stdio) but that read end
 * and the write end of a second pipe, go, then joins the group, then
 * sends cmd one byte on go and closes it. cmd, forked first, waits for
 * that byte before its exec, with every signal still blocked, so it runs
 * only once the watcher is in its group and holds none of the grant, at
 * any load and any open-file limit; a KILL of the grant at any moment
 * leaves no unit held past the watcher's own end. A watcher that cannot
 * be started or cannot join sends nothing: cmd reads go's end and exits
 * 127 without running, so cmd never starts with no watcher. Being in
 * a group of its own, cmd is not in the terminal's foreground group: a
 * terminal's INT or QUIT reaches it only as the stop this program sends
 * on, a TSTP (Ctrl-Z) stops this program alone, at any moment of the
 * start too, and a read from the terminal stops cmd (SIGTTIN) and leaves
 * it stopped, but not the watcher, which no terminal stops. A
 * stop is not an end (XNU's waitid reports one even when only WEXITED is
 * asked; it is taken with WSTOPPED and the wait goes on): this program
 * waits on, bounded only by its caller's stop, and kills nothing.
 *
 * The stop of cmd (stop_step). A stop (a TERM, HUP, INT or QUIT to this
 * program) is sent on to cmd as TERM. A stopped process takes no TERM
 * until it is continued, so what is stopped in cmd's group is then sent
 * CONT, each process by its pid (a terminal stops cmd with its children,
 * and a shell runs its trap only once the child it waits for goes on), at
 * once and again at every tick (GRANT_TICK_MS) that finds one stopped:
 * cmd, which may handle TERM, goes on as far as it can. A process that is
 * not stopped gets no CONT. When cmd has not ended --grace S seconds after
 * the stop, whether it runs or is stopped again (a write to a terminal set
 * to tostop, in its handler), it is KILLed (137), and its group is stopped
 * as after any end. So a stop frees the units within twice the --grace
 * plus GRANT_GRACE_MS, unless cmd or a member outlives its KILL. With
 * --self-stop cmd is continued the same way but not KILLed for passing the
 * --grace: it bounds its own stop, and may hold the units on purpose (the
 * lock shell, while a command that it could not stop may still run,
 * FIX184). One KILL stays: a caller that ignored TERM on entry gets its
 * stop as a KILL of cmd at once (Status, below), with --self-stop too,
 * since cmd keeps that ignore and can act on no TERM. It ends the lock
 * shell before its own release and frees the units, though a command that
 * the lock shell could not stop may still run.
 *
 * Signals. At start-up, before it changes any, the disposition of every
 * signal and the mask are recorded. Then SIGALRM (the timer) is unblocked
 * and caught, SIGCHLD is set to its default and SIGPIPE is ignored,
 * whatever was inherited, so neither an inherited mask nor an inherited
 * ignore can stop the timer or the wait for cmd. TERM, HUP, INT and QUIT
 * are unblocked there too, so an inherited mask cannot keep them from
 * being sent on to cmd. An inherited ignore on INT, TERM, HUP or QUIT is
 * kept: no handler is put over it (the merge gate runs the gate with INT
 * ignored, and nohup ignores HUP). cmd starts with the signal state its caller gave
 * this program (FIX313): one function, on the path that starts cmd and on
 * the pass-through, gives back the recorded disposition of each signal
 * this program changed, and the recorded mask; on the path that starts
 * cmd alone TERM stays unblocked, since it is how this program stops cmd
 * (a TERM blocked there would keep it waiting), while a passed-through
 * cmd, which this program never stops, gets the mask exactly as it came.
 * A signal it never changed (an ignored USR1, say) is never touched, and
 * goes through exec as it came. TSTP, TTIN and TTOU it changes in cmd's
 * child alone: ignored once the child is in its own group, which drops a
 * terminal's stop that came while it was still in the caller's (the CONT
 * goes to that group alone, and would never reach cmd), and given back
 * with the rest. When cmd cannot be run, TTOU is ignored again there, so a
 * terminal set to tostop does not stop the child at its message.
 *
 * Status: cmd's own (128+n when signal n ended it), also when a member of
 * its group outlived the KILL: this program then ends only once that member
 * is gone, so no status of it says "it may still run" (the supervisor's
 * 126); 64 for a usage error;
 * 69 for a refused nested call; 70 when the state cannot be used; 75 when
 * the wait bound passed (for the units or for the guard); 78 when --cpu
 * names another count than the holds of cpu units running now, or than
 * an older tree's call that waits for cpu units (it ends when they end);
 * 127 when cmd cannot be run, or its group cannot be watched. INT, TERM,
 * HUP and QUIT (each unless it was ignored) are sent on to cmd as TERM
 * once it is forked; before that they end this program. One sent to the
 * caller's group while cmd is still in it may also end cmd itself, before
 * its exec, so the status there is 143 or that signal's own.
 * From the reap of cmd to the clear of its pid they are blocked, so none
 * is sent on to a freed pid. When TERM was
 * ignored on entry, cmd keeps that ignore (no handler is put over it), so
 * a stop (INT, HUP or QUIT) is sent on to cmd as KILL instead, the one signal it
 * cannot ignore, under --self-stop too: a stop always ends cmd, and the
 * status is then 137 unless cmd had already ended (its own status then).
 *
 * Events, with --events FD, one line each: "waiting behind" or "waiting
 * busy" (the first decision that did not grant: an earlier waiter, or a
 * busy unit), "granted WORDS", "passthrough WORDS", "refused WORDS" (what
 * a nested call lacks), "timeout", "group-left count=K" (K processes
 * outlived the KILL: the units stay held) and "freed". WORDS are in the
 * order of the table below.
 *
 * The test build (-DSUPERVISE_TEST) reads the test clock from the
 * descriptor SUPERVISE_TEST_CLOCK_FD when it is set: the byte G ends the
 * --grace and A the wait after a KILL (one that comes before its wait is
 * kept for it), which no time ends then; the others are the shared
 * header's. tests/check-supervise.sh runs one table of cases against this
 * program and the supervisor; the rest is in tests/check-grant.sh.
 */
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void ev(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#ifdef SUPERVISE_TEST
static void clock_byte(char c);
#endif
#define SG_SAY say
#define SG_EMIT ev
#define SG_BYTE clock_byte
#include "supervise_group.h"

#define GRANT_TICK_MS 200
#define GRANT_MAXCPU 16
#define GRANT_MAXWAIT 999999999L
#define GRANT_CREATE_TRIES 100
/* the default --grace, the wait after a KILL, and the poll of both (FIX314) */
#define GRANT_GRACE_MS 2000
#define GRANT_MAXGRACE 999999999L
#define GRANT_POLL_MS 20
/* the mark on the set's line of this grant's tickets (FIX323): its waiter decides its count at each decision */
#define GRANT_MARK "recounts"

enum
{
	R_TIMING = 1,
	R_DISPLAY = 2,
	R_SIMULATOR = 4,
	R_CPU = 8,
	R_EXCLUSIVE = 16,
	R_ALL = 31
};

static struct
{
	const char *name;
	int bit;
	int count;
} g_res[] = {
	{ "timing", R_TIMING, 1 },
	{ "display", R_DISPLAY, 1 },
	{ "simulator", R_SIMULATOR, 1 },
	{ "cpu", R_CPU, 2 },
	{ "exclusive", R_EXCLUSIVE, 1 },
};
#define NRES ((int)(sizeof(g_res) / sizeof(g_res[0])))

static const char *g_dir;
static int g_dfd = -1;
static int g_events = -1;
static int g_guard = -1;
/* this call's ticket while it is in the queue, else "" */
static char g_ticket[NAME_MAX + 1];
static int g_held[NRES * GRANT_MAXCPU];
static int g_nheld;
static volatile sig_atomic_t g_child;
static volatile sig_atomic_t g_stop;
/* --grace in ms: the wait between the group's TERM and its KILL (FIX314) */
static long g_grace_ms = GRANT_GRACE_MS;
/* --self-stop: cmd bounds its own stop, so it is continued but never KILLed after the --grace */
static int g_self_stop;
/* the tick passed, or a stop came: a stop's next step is due (stop_step) */
static volatile sig_atomic_t g_due;
/* the signal state this program was given (FIX313), and the signals it changed */
static struct sigaction g_entry[NSIG];
static sigset_t g_entry_mask;
static sigset_t g_changed;

static void
ev(const char *fmt, ...)
{
	va_list ap;

	if (g_events < 0)
	{
		return;
	}
	va_start(ap, fmt);
	vdprintf(g_events, fmt, ap);
	va_end(ap);
	dprintf(g_events, "\n");
}

/* say: one line on standard error, in one write */
static void
say(const char *fmt, ...)
{
	char line[512];
	va_list ap;

	va_start(ap, fmt);
	if (vsnprintf(line, sizeof(line), fmt, ap) < 0)
	{
		line[0] = '\0';
	}
	va_end(ap);
	dprintf(STDERR_FILENO, "grant: %s\n", line);
}

static void release(void);

/*
 * Before a message of a call that ends: its units (unless cmd runs), its
 * ticket and the guard go, in that order, so that a reader that does not
 * read the message holds up no other call (FIX315). The exit follows.
 */
static void
let_go(void)
{
	if (g_child == 0)
	{
		release();
	}
	if (g_ticket[0])
	{
		unlinkat(g_dfd, g_ticket, 0);
		g_ticket[0] = '\0';
	}
	if (g_guard >= 0)
	{
		close(g_guard);
		g_guard = -1;
	}
}

static void
die(int status, const char *msg)
{
	let_go();
	fprintf(stderr, "grant: %s\n", msg);
	exit(status);
}

/* every resource a set wants: timing and exclusive want them all */
static int
expand(int m)
{
	return (m & (R_TIMING | R_EXCLUSIVE)) ? R_ALL : m;
}

static const char *
words(int m, char *buf, size_t size)
{
	int i;

	buf[0] = '\0';
	for (i = 0; i < NRES; i++)
	{
		if (m & g_res[i].bit)
		{
			if (buf[0])
			{
				strlcat(buf, " ", size);
			}
			strlcat(buf, g_res[i].name, size);
		}
	}
	return buf;
}

static int
parse_words(const char *s)
{
	char buf[256], *p, *w, *save = NULL;
	int i, m = 0;

	if (strlen(s) >= sizeof(buf))
	{
		die(64, "--needs is too long");
	}
	strlcpy(buf, s, sizeof(buf));
	for (p = buf; (w = strtok_r(p, " \t,", &save)) != NULL; p = NULL)
	{
		for (i = 0; i < NRES && strcmp(w, g_res[i].name) != 0; i++)
		{
		}
		if (i == NRES)
		{
			fprintf(stderr, "grant: no resource is named '%s'\n", w);
			exit(64);
		}
		m |= g_res[i].bit;
	}
	return m;
}

/* --wait: decimal digits, 0 to GRANT_MAXWAIT (as bench_is_uint allows) */
static long
parse_wait(const char *s)
{
	char *end;
	long v;

	errno = 0;
	v = strtol(s, &end, 10);
	if (s[0] < '0' || s[0] > '9' || *end != '\0' || errno != 0 || v > GRANT_MAXWAIT)
	{
		die(64, "--wait is not 0 to 999999999");
	}
	return v;
}

/* --grace: decimal digits, 1 to GRANT_MAXGRACE seconds; in ms */
static long
parse_grace(const char *s)
{
	long v;

	errno = 0;
	v = strtol(s, NULL, 10);
	if (s[0] == '\0' || s[strspn(s, "0123456789")] != '\0' || errno != 0 || v < 1 || v > GRANT_MAXGRACE)
	{
		die(64, "--grace is not 1 to 999999999");
	}
	return v * 1000;
}

/* a state file's name */
static void
name(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= size)
	{
		die(70, "a state file's name is too long");
	}
}

/*
 * every file of the state: opened in the state directory, never through a
 * link, close-on-exec and without blocking; -1 for anything but a regular
 * file, and for one opened to be written that has another name
 */
static int
xopen(const char *n, int flags)
{
	struct stat st;
	int fd, tries = 0;

	/*
	 * an openat with O_CREAT that races a create or an unlink in the same
	 * directory can fail with ENOENT on macOS (open with the whole path
	 * does not): tried again, at most GRANT_CREATE_TRIES times
	 */
	do
	{
		fd = openat(g_dfd, n, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
	} while (fd < 0 && errno == ENOENT && (flags & O_CREAT) && ++tries < GRANT_CREATE_TRIES);
	if (fd >= 0 && (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)))
	{
		close(fd);
		errno = EINVAL;
		return -1;
	}
	/* a file opened to be written must have no other name: a hard link would carry a write elsewhere */
	if (fd >= 0 && (flags & O_ACCMODE) != O_RDONLY && st.st_nlink != 1)
	{
		close(fd);
		errno = EMLINK;
		return -1;
	}
	return fd;
}

/* the state directory's entries, read through its descriptor */
static DIR *
list_state(void)
{
	int fd = openat(g_dfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	DIR *d = NULL;

	if (fd < 0 || (d = fdopendir(fd)) == NULL)
	{
		die(70, "cannot read the state directory");
	}
	return d;
}

static void
unguard(void)
{
	while (flock(g_guard, LOCK_UN) != 0)
	{
		if (errno != EINTR)
		{
			die(70, "cannot unlock the guard");
		}
	}
}

/* a file's lock is free (its holder is gone): 1; held: 0 */
static int
gone(int fd)
{
	if (flock(fd, LOCK_SH | LOCK_NB) == 0)
	{
		return 1;
	}
	if (errno != EWOULDBLOCK)
	{
		die(70, "cannot test a lock");
	}
	return 0;
}

/* the descriptor of a state file whose lock is held (it is live), or -1 */
static int
open_live(const char *n)
{
	int fd = xopen(n, O_RDONLY), live;

	if (fd < 0)
	{
		return -1;
	}
	live = !gone(fd);
	if (!live)
	{
		close(fd);
		return -1;
	}
	return fd;
}

static int
read_set(int fd)
{
	char buf[32];
	ssize_t n = pread(fd, buf, sizeof(buf) - 1, 0);

	if (n <= 0)
	{
		return 0;
	}
	buf[n] = '\0';
	return (int)strtol(buf, NULL, 10) & R_ALL;
}

/* s as a plain decimal number, 1 to LLONG_MAX: digits alone, no leading zero; 0 for anything else (FIX315) */
static long long
decimal(const char *s)
{
	long long v;

	errno = 0;
	v = strtoll(s, NULL, 10);
	return s[0] < '1' || s[0] > '9' || s[strspn(s, "0123456789")] != '\0' || errno != 0 ? 0 : v;
}

/* the number of the ticket the file n is, or 0: any other name is no ticket, and is left alone */
static long long
ticket_seq(const char *n)
{
	return strncmp(n, "q.", 2) == 0 ? decimal(n + 2) : 0;
}

/*
 * Under the guard: an earlier live ticket wants something this set wants
 * (its name in blk, 1), else 0. Tickets and holder files whose owners are
 * gone are removed on the way.
 */
static int
behind(long long mine, int need, char *blk, size_t size)
{
	struct dirent *de;
	DIR *d = list_state();
	int fd, m, found = 0;
	long long seq;

	while ((de = readdir(d)) != NULL)
	{
		if ((seq = ticket_seq(de->d_name)) == 0 && strncmp(de->d_name, "h.", 2) != 0)
		{
			continue;
		}
		if ((fd = xopen(de->d_name, O_RDONLY)) < 0)
		{
			continue;
		}
		if (gone(fd))
		{
			unlinkat(g_dfd, de->d_name, 0);
			close(fd);
			continue;
		}
		m = read_set(fd);
		close(fd);
		if (seq == 0)
		{
			continue;
		}
		if (seq < mine && (expand(m) & expand(need)) != 0 && !found)
		{
			found = 1;
			strlcpy(blk, de->d_name, size);
		}
	}
	closedir(d);
	return found;
}

static void
release(void)
{
	while (g_nheld > 0)
	{
		close(g_held[--g_nheld]);
	}
}

/*
 * Under the guard: takes every unit the set needs (any one unit of each
 * resource, or every unit of every resource for timing and exclusive) and
 * returns 1, or takes none and returns 0 with the first busy unit in blk.
 */
static int
take(int need, char *blk, size_t size)
{
	char p[NAME_MAX + 1];
	int all = (need & (R_TIMING | R_EXCLUSIVE)) != 0;
	int e = expand(need);
	int i, k, fd, got;

	for (i = 0; i < NRES; i++)
	{
		if (!(e & g_res[i].bit))
		{
			continue;
		}
		got = 0;
		for (k = 0; k < g_res[i].count; k++)
		{
			name(p, sizeof(p), "u.%s.%d", g_res[i].name, k);
			if ((fd = xopen(p, O_RDWR | O_CREAT)) < 0)
			{
				die(70, "cannot open a unit");
			}
			if (flock(fd, LOCK_EX | LOCK_NB) == 0)
			{
				g_held[g_nheld++] = fd;
				got++;
				if (!all)
				{
					break;
				}
				continue;
			}
			if (errno != EWOULDBLOCK)
			{
				die(70, "cannot lock a unit");
			}
			close(fd);
			if (!blk[0])
			{
				strlcpy(blk, p, size);
			}
			if (all)
			{
				break;
			}
		}
		if (all ? got < g_res[i].count : got == 0)
		{
			release();
			return 0;
		}
	}
	return 1;
}

/* the tick: SIGALRM every GRANT_TICK_MS while on, which cuts a blocked flock or waitid short */
static void
tick(int on)
{
	struct itimerval it = { { 0, GRANT_TICK_MS * 1000 }, { 0, GRANT_TICK_MS * 1000 } };
	struct itimerval off = { { 0, 0 }, { 0, 0 } };

	setitimer(ITIMER_REAL, on ? &it : &off, NULL);
}

static void
on_tick(int sig)
{
	(void)sig;
	g_due = 1;
}

/*
 * the stop: TERM to cmd, or KILL when TERM was ignored on entry (cmd keeps
 * that ignore). The tick is started here (setitimer is one system call), so
 * a stop that comes just before the wait for cmd blocks still wakes it
 */
static void
on_stop(int sig)
{
	g_stop = sig;
	if (g_child > 0)
	{
		kill(g_child, g_entry[SIGTERM].sa_handler == SIG_IGN ? SIGKILL : SIGTERM);
		g_due = 1;
		tick(1); /* the stop's own */
	}
}

/* records the state of every signal, before this program changes any */
static void
signals_record(void)
{
	int i;

	sigprocmask(SIG_BLOCK, NULL, &g_entry_mask);
	sigemptyset(&g_changed);
	for (i = 1; i < NSIG; i++)
	{
		sigaction(i, NULL, &g_entry[i]);
	}
}

/* was sig ignored when this program started */
static int
ignored(int sig)
{
	return g_entry[sig].sa_handler == SIG_IGN;
}

/* sets sig's disposition for this program, and marks it changed */
static void
signal_set(int sig, void (*handler)(int))
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sigaction(sig, &sa, NULL);
	sigaddset(&g_changed, sig);
}

/* sends sig on to cmd, unless it was ignored on entry: no handler over an inherited ignore */
static void
signal_stop(int sig)
{
	if (!ignored(sig))
	{
		signal_set(sig, on_stop);
	}
}

/*
 * the command's signal state, on both paths (spawn 1 for the start of
 * cmd, 0 for the pass-through): each signal this program changed as it
 * was on entry, and the mask it was given; on the start of cmd alone TERM
 * stays unblocked, since it is how this program stops cmd. A signal it
 * never changed is never touched
 */
static void
signals_for_cmd(int spawn)
{
	sigset_t mask = g_entry_mask;
	int i;

	for (i = 1; i < NSIG; i++)
	{
		if (sigismember(&g_changed, i) == 1)
		{
			sigaction(i, &g_entry[i], NULL);
		}
	}
	if (spawn)
	{
		sigdelset(&mask, SIGTERM);
	}
	sigprocmask(SIG_SETMASK, &mask, NULL);
}

/* blocks on blk's lock until it is freed, or one tick passes */
static void
wait_on(const char *blk)
{
	int fd = blk[0] ? xopen(blk, O_RDONLY) : -1;

	tick(1);
	if (fd >= 0)
	{
		flock(fd, LOCK_SH);
		close(fd);
	}
	else
	{
		pause();
	}
	tick(0);
}

/*
 * sends CONT to each member of the group pgid that is stopped now, and to
 * no other: a command that a terminal stopped is stopped with its children
 * (TTIN and TTOU go to the whole group), and a shell runs its TERM trap
 * only once the child it waits for goes on
 */
static void
cont_stopped(pid_t pgid)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PGRP, pgid };
	struct kinfo_proc *kp = NULL;
	size_t len = 0, i;

	if (sysctl(mib, 4, NULL, &len, NULL, 0) == 0 && len > 0 && (kp = malloc(len)) != NULL &&
		sysctl(mib, 4, kp, &len, NULL, 0) == 0)
	{
		for (i = 0; i < len / sizeof(*kp); i++)
		{
			if (kp[i].kp_proc.p_stat == SSTOP)
			{
				kill(kp[i].kp_proc.p_pid, SIGCONT);
			}
		}
	}
	free(kp);
}

/* the two waits of a stop that end: the --grace, and the one after a KILL */
enum { W_GRACE, W_AFTER };

#ifdef SUPERVISE_TEST
static int g_fired[2];

/* clock_byte: one byte of the test clock */
static void
clock_byte(char c)
{
	if (!sg_byte(c) && (c == 'G' || c == 'A'))
	{
		g_fired[c == 'G' ? W_GRACE : W_AFTER]++;
	}
}

/* clock_read: the bytes that are on the test clock now */
static void
clock_read(void)
{
	struct pollfd pf = { sg_clock, POLLIN, 0 };
	char c;

	while (sg_clock >= 0 && poll(&pf, 1, 0) == 1 && read(sg_clock, &c, 1) == 1)
	{
		clock_byte(c);
	}
}
#else
#define clock_read() ((void)0)
#endif

/* over: the wait w, which ends at end, is over; with the test clock, once its byte came */
static int
over(int w, long long end)
{
#ifdef SUPERVISE_TEST
	if (sg_clock >= 0)
	{
		if (g_fired[w] == 0)
		{
			return 0;
		}
		g_fired[w]--;
		return 1;
	}
#endif
	(void)w;
	return sg_now() >= end;
}

/* what outlived a KILL has been said for this hold: 1, and 2 once the line said that the process table cannot be read */
static int g_said;

/*
 * the line and the event for what outlived a KILL (the units stay held): cmd's own KILL, or its group's. Once for
 * a hold, and once more for a table that cannot be read, since then only a KILL of this grant ends the hold
 */
static void
survived(pid_t pgid, int left)
{
	char only_kill[128];

	if (g_said > sg_blind)
	{
		return;
	}
	g_said = 1 + sg_blind;
	snprintf(only_kill, sizeof(only_kill), "it may still run, and the units stay held until a KILL of this grant (pid %d)", (int)getpid());
	sg_survived(pgid, left, GRANT_GRACE_MS, sg_blind ? only_kill : "it may still run, so the units stay held until it is gone");
}

/*
 * One step of cmd's stop, once a stop was sent on to it (on_stop) and at
 * each tick until it has ended: what is stopped in its group is continued,
 * after the TERM as the supervisor does (a stopped process takes no TERM
 * until its CONT, and then takes the TERM first), again when it stopped
 * again; past the --grace cmd is KILLed, unless it bounds its own stop, and
 * said to be left when it outlives that by GRANT_GRACE_MS.
 * Never called from a handler, and only while cmd is not reaped.
 */
static void
stop_step(pid_t pid)
{
	static long long end, after;
	static int killed;

	clock_read();
	if (end == 0)
	{
		end = sg_now() + g_grace_ms;
	}
	if (!killed && !g_self_stop && over(W_GRACE, end))
	{
		killed = 1;
		after = sg_now() + GRANT_GRACE_MS;
	}
	if (!killed)
	{
		cont_stopped(pid);
		return;
	}
	(void)sg_send(pid, SIGKILL);
	if (!g_said && over(W_AFTER, after))
	{
		survived(pid, 1);
	}
}

/* one poll of the group's stop */
static void
rest(void)
{
	struct timespec ts = { 0, GRANT_POLL_MS * 1000000L };

	nanosleep(&ts, NULL);
	clock_read();
}

/*
 * waits for the group to be gone, at most ms (the wait w), and for what is
 * still being torn down of it; the members that may still run at the end
 */
static int
group_left(pid_t pgid, int w, long ms)
{
	long long end = sg_now() + ms;
	char desc[SG_DESC];
	int left, torn = 0;

	while (((left = sg_left(pgid, &torn, desc, sizeof(desc))) > 0 || torn > 0) && !over(w, end))
	{
		rest();
	}
	return left;
}

/*
 * Stops cmd's process group, whose id is cmd's pid (FIX314), and returns
 * only once it is gone (supervise_group.h says when that is): TERM and
 * CONT, the --grace, then KILL and GRANT_GRACE_MS; then a member outlived
 * the KILL, which is said, and the KILL is sent again at every tick, for a
 * member that it missed (one forked as it was sent), until none is left.
 * Never a group id of 0 or 1 (kill(-0) is this program's own group,
 * kill(-1) every process it may signal), nor this program's own group.
 */
static void
stop_group(pid_t pgid)
{
	int left;

	if (pgid <= 1 || pgid == getpgrp())
	{
		return;
	}
	clock_read();
	sg_stop(pgid, SIGTERM);
	if (group_left(pgid, W_GRACE, g_grace_ms) == 0)
	{
		return;
	}
	sg_group(pgid, SIGKILL);
	if ((left = group_left(pgid, W_AFTER, GRANT_GRACE_MS)) == 0)
	{
		return;
	}
	survived(pgid, left);
	do
	{
		(void)sg_send(-pgid, SIGKILL);
	} while (group_left(pgid, W_AFTER, GRANT_TICK_MS) > 0);
}

/*
 * closes every descriptor of this process but a and b, from the list in
 * /dev/fd (its own descriptor for the list kept until the end), so the
 * cost is the descriptors open, not the size of the table; the whole
 * table when /dev/fd cannot be listed to its end (FIX314)
 */
static void
keep_only(int a, int b)
{
	DIR *d = opendir("/dev/fd");
	struct dirent *e;
	int fd, max, listed = 0;

	while (d != NULL)
	{
		errno = 0;
		if ((e = readdir(d)) == NULL)
		{
			/* the end of the list, or an error */
			listed = errno == 0;
			closedir(d);
			break;
		}
		if (e->d_name[0] < '0' || e->d_name[0] > '9')
		{
			continue;
		}
		fd = atoi(e->d_name);
		if (fd != a && fd != b && fd != dirfd(d))
		{
			close(fd);
		}
	}
	max = listed ? 0 : getdtablesize();
	for (fd = 0; fd < max; fd++)
	{
		if (fd != a && fd != b)
		{
			close(fd);
		}
	}
}

/*
 * The watcher of cmd's group (FIX314): a process in that group that holds
 * the read end of a pipe whose write end only this program holds
 * (close-on-exec, and made after cmd was forked, so cmd never has it).
 * The kernel closes that end when this program ends, however it ends (KILL
 * included); the watcher's read then sees the end at once and it KILLs the
 * group, itself with it. Being a member, it keeps the group's id from
 * going to another group while it waits, and cannot outlive the group it
 * KILLs. It is no child of cmd or of this program (the child that starts
 * it ends at once and is reaped here), so neither waits for it.
 * cmd waits, before its exec, for one byte on the pipe go, and only the
 * watcher sends it: first the watcher closes every descriptor it has but
 * the read end and go (none of the units, the holder file, the events or
 * the caller's output stay open in it), then it joins the group, opens
 * TERM alone, at its default (so the TERM of the group's stop ends it
 * with the rest), and only then sends the byte and closes go. So cmd
 * never runs before the watcher is in its group and holds nothing of the
 * grant, at any load. A watcher that cannot be started, or cannot join
 * the group, sends nothing; cmd then reads the end of go (this program
 * closes its own end once the watcher is forked) and exits 127 without
 * running. Called with every signal blocked, and in the watcher every one
 * but TERM stays so: no stop but SIGSTOP stops it (a terminal's TSTP, or
 * the TTIN or TTOU that a background read or write sends the whole group),
 * and the HUP the kernel sends an orphaned group with a stopped member
 * does not end it before it KILLs the group. A TERM that came while it was
 * still in the caller's group was for this program, which sends it on:
 * the watcher drops it (an ignore discards a pending signal).
 */
static void
watch_group(pid_t pgid, int go)
{
	int p[2];
	pid_t w;
	char c = 'g';
	sigset_t term;

	if (pgid <= 1 || pipe(p) != 0)
	{
		return;
	}
	(void)fcntl(p[0], F_SETFD, FD_CLOEXEC);
	(void)fcntl(p[1], F_SETFD, FD_CLOEXEC);
	if ((w = fork()) == 0)
	{
		if (fork() != 0)
		{
			_exit(0);
		}
		keep_only(p[0], go);
		if (setpgid(0, pgid) != 0)
		{
			_exit(0);
		}
		signal(SIGTERM, SIG_IGN);
		signal(SIGTERM, SIG_DFL);
		sigemptyset(&term);
		sigaddset(&term, SIGTERM);
		sigprocmask(SIG_UNBLOCK, &term, NULL);
		while (write(go, &c, 1) < 0 && errno == EINTR)
		{
		}
		close(go);
		while (read(p[0], &c, 1) != 0 && errno == EINTR)
		{
		}
		kill(-pgid, SIGKILL);
		_exit(0);
	}
	close(p[0]);
	if (w < 0)
	{
		close(p[1]);
		return;
	}
	while (waitpid(w, NULL, 0) < 0 && errno == EINTR)
	{
	}
}

/* the wait bound passed: the ticket (if any) and the guard (if held) go, then the event and the message, 75 */
static void
timed_out(void)
{
	let_go(); /* before the event */
	ev("timeout");
	die(75, "the wait bound passed");
}

/*
 * Takes the guard before the deadline, or ends with 75: a try (LOCK_NB),
 * then a wait on it that the tick cuts short, again until the deadline.
 */
static void
guard_lock(long long deadline)
{
	int r;

	for (;;)
	{
		if (flock(g_guard, LOCK_EX | LOCK_NB) == 0)
		{
			return;
		}
		if (errno != EWOULDBLOCK && errno != EINTR)
		{
			die(70, "cannot lock the guard");
		}
		if (deadline <= sg_now())
		{
			timed_out();
		}
		tick(1);
		r = flock(g_guard, LOCK_EX);
		tick(0);
		if (r == 0)
		{
			return;
		}
		if (errno != EINTR)
		{
			die(70, "cannot lock the guard");
		}
	}
}

/* under the guard: the cpu units held now, whatever count they were granted under */
static int
cpu_held(void)
{
	char p[NAME_MAX + 1];
	int k, fd, n = 0;

	for (k = 0; k < GRANT_MAXCPU; k++)
	{
		name(p, sizeof(p), "u.cpu.%d", k);
		if ((fd = xopen(p, O_RDONLY)) < 0)
		{
			continue;
		}
		n += !gone(fd);
		close(fd);
	}
	return n;
}

/* the count the file "cpu" records: 0 when there is none, -1 when it is not 1 to 16 */
static long
cpu_recorded(void)
{
	char buf[32], *end;
	ssize_t n;
	long rec;
	int fd;

	if ((fd = xopen("cpu", O_RDONLY)) < 0)
	{
		return errno == ENOENT ? 0 : -1;
	}
	n = pread(fd, buf, sizeof(buf) - 1, 0);
	close(fd);
	if (n <= 0)
	{
		return 0;
	}
	buf[n] = '\0';
	rec = strtol(buf, &end, 10);
	return end == buf || (*end != '\n' && *end != '\0') || rec < 1 || rec > GRANT_MAXCPU ? -1 : rec;
}

/* a ticket this grant made: its set's line ends in the mark, 1; an older grant's (the number alone), 0 */
static int
marked(int fd)
{
	char buf[32], *end;
	ssize_t n = pread(fd, buf, sizeof(buf) - 1, 0);

	if (n <= 0)
	{
		return 0;
	}
	buf[n] = '\0';
	(void)strtol(buf, &end, 10);
	return end != buf && strncmp(end, " " GRANT_MARK "\n", strlen(GRANT_MARK) + 2) == 0;
}

/*
 * Under the guard: a live ticket of an older tree's grant (one with no
 * mark), not mine, whose set takes cpu units, 1; else 0. That grant read
 * the file "cpu" once, when it took the ticket (in the same hold of the
 * guard), and is granted by that count. A marked ticket's waiter decides
 * its count again at each decision, so it binds none.
 */
static int
cpu_waiters(const char *mine)
{
	struct dirent *de;
	DIR *d = list_state();
	int fd, found = 0;

	while (!found && (de = readdir(d)) != NULL)
	{
		if (ticket_seq(de->d_name) == 0 || strcmp(de->d_name, mine) == 0 ||
			(fd = open_live(de->d_name)) < 0)
		{
			continue;
		}
		found = (expand(read_set(fd)) & R_CPU) != 0 && !marked(fd);
		close(fd);
	}
	closedir(d);
	return found;
}

/*
 * Under the guard, at every decision: the number of cpu units this call
 * counts, from mine (its --cpu, its --cpu-default, or 2). The count the
 * file "cpu" records is in force while a cpu unit is held, and while a
 * live ticket of an older tree's grant wants cpu units (that grant read it
 * once, when it asked, and counts by it). A call with no --cpu takes it,
 * and one whose --cpu (given) is another is refused with 78, its ticket
 * removed. Otherwise nothing is in force (nor with no record: an older
 * grant writes one when it asks), however many of this grant's calls wait:
 * the call counts its own, and returns 1, so that it records it if it is
 * granted. A set that takes no cpu unit counts none, and is compared with
 * nothing.
 */
static int
cpu_units(int given, int mine, int need, const char *ticket)
{
	long rec;
	int held;

	g_res[3].count = mine;
	if ((expand(need) & R_CPU) == 0)
	{
		return 0;
	}
	rec = cpu_recorded();
	held = cpu_held();
	if (held == 0 && (rec == 0 || !cpu_waiters(ticket)))
	{
		return 1;
	}
	if (rec <= 0)
	{
		die(70, "cpu units are held or asked for, but the state's cpu count is not 1 to 16");
	}
	if (!given)
	{
		g_res[3].count = (int)rec;
	}
	else if (rec != mine)
	{
		let_go();
		if (held > 0)
		{
			fprintf(stderr, "grant: refused: --cpu %d, but the holds running now count %ld cpu units; "
				"run it again once they end (--status shows them and the count), or with no --cpu "
				"(bench.sh: BENCH_LOCK_CPU unset) to take their count\n", mine, rec);
		}
		else
		{
			fprintf(stderr, "grant: refused: --cpu %d, but an older tree's call waits for cpu units by a count "
				"of %ld (an older grant keeps the count it read when it asked); run it again once it ends "
				"(--status shows the waiters), or with no --cpu (bench.sh: BENCH_LOCK_CPU unset) to take "
				"its count\n", mine, rec);
		}
		exit(78);
	}
	return 0;
}

/* under the guard, granted while nothing is in force: this hold's count, in force until its units go */
static void
cpu_record(int count)
{
	char buf[32];
	int fd, n;

	if ((fd = xopen("cpu", O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the state's cpu count");
	}
	n = snprintf(buf, sizeof(buf), "%d\n", count);
	if (pwrite(fd, buf, (size_t)n, 0) != n || ftruncate(fd, n) != 0)
	{
		die(70, "cannot write the state's cpu count");
	}
	close(fd);
}

/* a holder's token: 16 lower-case hex digits */
static int
is_token(const char *tok)
{
	return strlen(tok) == 16 && strspn(tok, "0123456789abcdef") == 16;
}

/* the set a live holder file names, or 0 */
static int
held_by(const char *tok)
{
	char p[NAME_MAX + 1];
	int fd, m;

	if (!is_token(tok))
	{
		return 0;
	}
	name(p, sizeof(p), "h.%s", tok);
	if ((fd = xopen(p, O_RDONLY)) < 0)
	{
		return 0;
	}
	m = gone(fd) ? 0 : read_set(fd);
	close(fd);
	return m;
}

static int
refuse(int missing)
{
	char w[128];

	words(missing, w, sizeof(w));
	ev("refused %s", w);
	fprintf(stderr, "grant: refused: needs %s, which its holder's grant does not hold\n", w);
	return 69;
}

/* the state directory, opened once (never through a link) and checked on its descriptor */
static void
state_dir(int make)
{
	struct stat st;

	if (make && mkdir(g_dir, 0700) != 0 && errno != EEXIST)
	{
		die(70, "cannot make the state directory");
	}
	if ((g_dfd = open(g_dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) < 0)
	{
		if (!make && errno == ENOENT)
		{
			exit(0);
		}
	}
	if (g_dfd < 0 || fstat(g_dfd, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid() ||
		(st.st_mode & 022) != 0)
	{
		die(70, "the state directory is refused: not a directory owned by this user (and not a link), or writable by group or others");
	}
}

/* the length of the valid UTF-8 sequence of 2 to 4 bytes at u, or 0 */
static size_t
utf8_len(const unsigned char *u)
{
	size_t n = u[0] >= 0xc2 && u[0] <= 0xdf ? 2 : u[0] >= 0xe0 && u[0] <= 0xef ? 3 : u[0] >= 0xf0 && u[0] <= 0xf4 ? 4 : 0, k;

	for (k = 1; k < n; k++)
	{
		if ((u[k] & 0xc0) != 0x80)
		{
			return 0;
		}
	}
	/* overlong forms, surrogates and code points past U+10FFFF */
	if ((u[0] == 0xe0 && u[1] < 0xa0) || (u[0] == 0xed && u[1] > 0x9f) || (u[0] == 0xf0 && u[1] < 0x90) ||
		(u[0] == 0xf4 && u[1] > 0x8f))
	{
		return 0;
	}
	return n;
}

/*
 * a label as the state files keep it: one line, the C0 and C1 controls as
 * '?' (a byte 0x80 to 0x9f outside a valid UTF-8 sequence, and U+0080 to
 * U+009F as UTF-8, one '?' each); a sequence that does not fit is cut
 */
static void
clean_label(const char *s, char *out, size_t size)
{
	const unsigned char *u = (const unsigned char *)s;
	size_t i = 0, o = 0, n;

	while (u[i] != '\0' && o + 1 < size)
	{
		n = utf8_len(u + i);
		if (n == 2 && u[i] == 0xc2 && u[i + 1] <= 0x9f)
		{
			out[o++] = '?';
		}
		else if (n > 1)
		{
			if (o + n >= size)
			{
				break;
			}
			memcpy(out + o, u + i, n);
			o += n;
		}
		else
		{
			n = 1;
			out[o++] = (u[i] < 0x20 || u[i] == 0x7f || (u[i] >= 0x80 && u[i] <= 0x9f)) ? '?' : (char)u[i];
		}
		i += n;
	}
	out[o] = '\0';
}

/* the holder file: set, grant pid, command pid, since, label; 0, or -1 */
static int
holder_write(int fd, int need, pid_t child, long long since, const char *label)
{
	char buf[512];
	int n = snprintf(buf, sizeof(buf), "%d\n%ld\n%ld\n%lld\n%s\n", need, (long)getpid(),
		(long)child, since, label);

	if (n < 0 || (size_t)n >= sizeof(buf))
	{
		return -1;
	}
	return pwrite(fd, buf, (size_t)n, 0) == n && ftruncate(fd, n) == 0 ? 0 : -1;
}

/*
 * one --status line for the live state file fd: a holder (tok) or a ticket.
 * The file's bytes are not trusted (FIX315): a pid or a time that is not
 * digits alone shows as '?', and a label as clean_label keeps one
 */
static void
status_line(FILE *out, int fd, const char *tok, long long seq)
{
	char buf[512], w[128], lab[512], *f[5] = { "", "", "", "", "" }, *s = buf;
	ssize_t n = pread(fd, buf, sizeof(buf) - 1, 0);
	int k, nf = tok ? 5 : 4;

	buf[n > 0 ? n : 0] = '\0';
	for (k = 0; k < nf && s != NULL; k++)
	{
		f[k] = strsep(&s, "\n");
	}
	for (k = 1; k < nf - 1; k++)
	{
		if (f[k][0] == '\0' || f[k][strspn(f[k], "0123456789")] != '\0')
		{
			f[k] = "?";
		}
	}
	clean_label(f[nf - 1], lab, sizeof(lab));
	words((int)strtol(f[0], NULL, 10) & R_ALL, w, sizeof(w));
	for (s = w; (s = strchr(s, ' ')) != NULL; *s = ',')
	{
	}
	if (tok)
	{
		fprintf(out, "held token=%s needs=%s pid=%s child=%s since=%s label=%s\n", tok, w, f[1], f[2], f[3], lab);
	}
	else
	{
		fprintf(out, "waiter=%lld needs=%s pid=%s since=%s label=%s\n", seq, w, f[1], f[2], lab);
	}
}

static int
cmp_seq(const void *a, const void *b)
{
	long long x = *(const long long *)a, y = *(const long long *)b;

	return x < y ? -1 : x > y;
}

/* --status: the live holders, then the live tickets in queue order; gathered under the guard, written without it */
static int
show_status(long long deadline)
{
	char p[NAME_MAX + 1], *text = NULL;
	struct dirent *de;
	long long *seqs = NULL, *ns, seq;
	size_t n = 0, cap = 0, j, len = 0;
	FILE *out;
	DIR *d = NULL;
	long rec;
	int fd, k;

	if ((g_guard = xopen("guard", O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the guard");
	}
	out = open_memstream(&text, &len);
	if (out == NULL)
	{
		die(70, "out of memory");
	}
	guard_lock(deadline);
	d = list_state();
	while ((de = readdir(d)) != NULL)
	{
		if (strncmp(de->d_name, "h.", 2) == 0 && is_token(de->d_name + 2) && (fd = open_live(de->d_name)) >= 0)
		{
			status_line(out, fd, de->d_name + 2, 0);
			close(fd);
		}
		else if ((seq = ticket_seq(de->d_name)) != 0)
		{
			if (n == cap)
			{
				cap = cap ? cap * 2 : 16;
				if ((ns = realloc(seqs, cap * sizeof(*seqs))) == NULL)
				{
					die(70, "out of memory");
				}
				seqs = ns;
			}
			seqs[n++] = seq;
		}
	}
	closedir(d);
	if (n > 0)
	{
		qsort(seqs, n, sizeof(*seqs), cmp_seq);
	}
	for (j = 0; j < n; j++)
	{
		name(p, sizeof(p), "q.%lld", seqs[j]);
		if ((fd = open_live(p)) >= 0)
		{
			status_line(out, fd, NULL, seqs[j]);
			close(fd);
		}
	}
	if ((k = cpu_held()) > 0)
	{
		rec = cpu_recorded();
		if (rec > 0)
		{
			fprintf(out, "cpu=%ld held=%d\n", rec, k);
		}
		else
		{
			fprintf(out, "cpu=? held=%d\n", k);
		}
	}
	unguard();
	free(seqs);
	if (fclose(out) != 0)
	{
		die(70, "out of memory");
	}
	n = fwrite(text, 1, len, stdout);
	free(text);
	return n == len && fflush(stdout) == 0 ? 0 : 70;
}

int
main(int argc, char **argv)
{
	char p[NAME_MAX + 1], blk[NAME_MAX + 1], tok[17], hp[NAME_MAX + 1], w[128], lab[256];
	const char *label = "", *t;
	long long seq = 0, deadline, since;
	long wait_s = 3600;
	int need = 0, held, i, k, sfd, tfd, hfd, first = 1, status, cpu_given = 0, cpu_mine = 0, idle = 1, show = 0;
	size_t dl;
	unsigned char rnd[8];
	sigset_t all, unblk, was, stops;
	pid_t pid = -1, pgid = 0;
	int go[2] = { -1, -1 };
	ssize_t gn = 0;
	char gc;
	siginfo_t si, si2;

	for (i = 1; i < argc && strcmp(argv[i], "--") != 0; i++)
	{
		if (strcmp(argv[i], "--status") == 0)
		{
			show = 1;
			continue;
		}
		if (strcmp(argv[i], "--self-stop") == 0)
		{
			g_self_stop = 1;
			continue;
		}
		if (i + 1 >= argc)
		{
			die(64, "an option has no value");
		}
		if (strcmp(argv[i], "--dir") == 0)
		{
			g_dir = argv[i + 1];
		}
		else if (strcmp(argv[i], "--needs") == 0)
		{
			need |= parse_words(argv[i + 1]);
		}
		else if (strcmp(argv[i], "--cpu") == 0 || strcmp(argv[i], "--cpu-default") == 0)
		{
			k = atoi(argv[i + 1]);
			if (k < 1 || k > GRANT_MAXCPU)
			{
				die(64, "--cpu or --cpu-default is not 1 to 16");
			}
			/* --cpu is given: compared with the count in force; --cpu-default never is */
			if (argv[i][5] == '\0')
			{
				cpu_mine = k;
				cpu_given = 1;
			}
			else if (!cpu_given)
			{
				cpu_mine = k;
			}
		}
		else if (strcmp(argv[i], "--wait") == 0)
		{
			wait_s = parse_wait(argv[i + 1]);
		}
		else if (strcmp(argv[i], "--grace") == 0)
		{
			g_grace_ms = parse_grace(argv[i + 1]);
		}
		else if (strcmp(argv[i], "--label") == 0)
		{
			label = argv[i + 1];
		}
		else if (strcmp(argv[i], "--events") == 0)
		{
			g_events = atoi(argv[i + 1]);
			if (g_events < 3 || fcntl(g_events, F_SETFD, FD_CLOEXEC) != 0)
			{
				die(64, "--events is not an open descriptor above 2");
			}
		}
		else
		{
			die(64, "usage: grant --dir STATE [--needs WORDS] [--cpu N | --cpu-default N] [--wait S] [--grace S] [--self-stop] [--label L] [--events FD] -- cmd args... | grant --dir STATE --status [--wait S]");
		}
		i++;
	}
	dl = g_dir ? strlen(g_dir) : 0;
	if (g_dir == NULL || g_dir[0] != '/' || (dl > 1 && g_dir[dl - 1] == '/') || (show ? i < argc : i + 1 >= argc))
	{
		die(64, "usage: grant --dir /STATE [--needs WORDS] [--cpu N | --cpu-default N] [--wait S] [--grace S] [--self-stop] [--label L] [--events FD] -- cmd args... | grant --dir /STATE --status [--wait S]");
	}
	if (strcmp(strrchr(g_dir, '/') + 1, ".") == 0 || strcmp(strrchr(g_dir, '/') + 1, "..") == 0)
	{
		die(64, "--dir ends in . or ..: name the directory itself");
	}
	argv += i + 1;
	if (need == 0)
	{
		need = R_CPU;
	}
	if (cpu_mine == 0)
	{
		cpu_mine = g_res[3].count;
	}

	/* the signals, whatever was inherited, once what was inherited is recorded for cmd */
	signals_record();
	signal_set(SIGPIPE, SIG_IGN);
	signal_set(SIGCHLD, SIG_DFL);
	signal_set(SIGALRM, on_tick);
	sigemptyset(&unblk);
	sigaddset(&unblk, SIGALRM);
	for (i = 0; i < SG_NFORWARD; i++)
	{
		sigaddset(&unblk, sg_forward[i]);
	}
	sigprocmask(SIG_UNBLOCK, &unblk, NULL);
#ifdef SUPERVISE_TEST
	if ((t = getenv("SUPERVISE_TEST_CLOCK_FD")) != NULL &&
		((sg_clock = atoi(t)) < 3 || fcntl(sg_clock, F_SETFD, FD_CLOEXEC) != 0))
	{
		die(64, "SUPERVISE_TEST_CLOCK_FD is no open descriptor above 2");
	}
#endif
	deadline = sg_now() + wait_s * 1000;

	state_dir(!show);
	if (show)
	{
		return show_status(deadline);
	}

	/* a nested call: inside its holder's grant, or refused at once */
	if ((t = getenv("GRANT_TOKEN")) != NULL && (held = held_by(t)) != 0)
	{
		if ((need & ~expand(held)) == 0)
		{
			ev("passthrough %s", words(need, w, sizeof(w)));
			signals_for_cmd(0);
			execvp(argv[0], argv);
			die(127, "cannot run the command");
		}
		return refuse(need & ~expand(held));
	}

	clean_label(label, lab, sizeof(lab));
	if ((g_guard = xopen("guard", O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the guard");
	}

	/* the ticket: the next seq, under the guard */
	guard_lock(deadline);
	if ((sfd = xopen("seq", O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the queue's counter");
	}
	{
		char buf[32];
		ssize_t n = pread(sfd, buf, sizeof(buf) - 1, 0);

		/* empty (new): the first ticket is 1. Else a plain number and at most one newline, with room for the next */
		buf[n > 0 ? n : 0] = '\0';
		seq = n == 0 ? 0 : -1;
		if (n > 0 && strlen(buf) == (size_t)n)
		{
			buf[n - (buf[n - 1] == '\n')] = '\0';
			seq = decimal(buf);
			seq = seq == 0 || seq == LLONG_MAX ? -1 : seq;
		}
		if (seq < 0)
		{
			die(70, "the queue's counter (the state's file seq) is not a plain number; remove it once no call runs or waits");
		}
		seq++;
		n = snprintf(buf, sizeof(buf), "%lld\n", seq);
		if (pwrite(sfd, buf, (size_t)n, 0) != n || ftruncate(sfd, n) != 0)
		{
			die(70, "cannot write the queue's counter");
		}
	}
	close(sfd);
	name(p, sizeof(p), "q.%lld", seq);
	if ((tfd = xopen(p, O_RDWR | O_CREAT | O_EXCL)) >= 0)
	{
		strlcpy(g_ticket, p, sizeof(g_ticket));
	}
	if (tfd < 0 || flock(tfd, LOCK_EX | LOCK_NB) != 0 ||
		dprintf(tfd, "%d " GRANT_MARK "\n%ld\n%lld\n%s\n", need, (long)getpid(), (long long)time(NULL), lab) < 0)
	{
		die(70, "cannot make a ticket");
	}

	for (;;)
	{
		const char *why;

		blk[0] = '\0';
		/* the count, decided again at each decision: it may have come into force meanwhile */
		idle = cpu_units(cpu_given, cpu_mine, need, p);
		why = behind(seq, need, blk, sizeof(blk)) ? "behind" : take(need, blk, sizeof(blk)) ? NULL : "busy";
		if (why == NULL)
		{
			break;
		}
		if (sg_now() >= deadline)
		{
			timed_out();
		}
		unguard();
		if (first)
		{
			ev("waiting %s", why);
			first = 0;
		}
		wait_on(blk);
		guard_lock(deadline);
	}

	/* granted a set that takes cpu units, with nothing in force: this hold's count comes into force */
	if (idle)
	{
		cpu_record(g_res[3].count);
	}

	/* granted: the holder file, then the ticket goes, still under the guard */
	arc4random_buf(rnd, sizeof(rnd));
	for (i = 0; i < 8; i++)
	{
		snprintf(tok + 2 * i, 3, "%02x", rnd[i]);
	}
	since = (long long)time(NULL);
	name(hp, sizeof(hp), "h.%s", tok);
	if ((hfd = xopen(hp, O_RDWR | O_CREAT | O_EXCL)) < 0 || flock(hfd, LOCK_EX | LOCK_NB) != 0 ||
		holder_write(hfd, need, 0, since, lab) != 0)
	{
		die(70, "cannot make the holder file");
	}
	unlinkat(g_dfd, p, 0);
	g_ticket[0] = '\0';
	close(tfd);
	unguard();
	ev("granted %s", words(need, w, sizeof(w)));

	setenv("GRANT_TOKEN", tok, 1);
	for (k = 0; k < SG_NFORWARD; k++)
	{
		signal_stop(sg_forward[k]);
	}
	/*
	 * cmd: every signal blocked from before the fork until its pid is
	 * known here, so a stop that comes meanwhile is sent on to it, and in
	 * cmd until its signal state is set
	 */
	sigfillset(&all);
	sigprocmask(SIG_BLOCK, &all, &was);
	if (!g_stop && pipe(go) != 0)
	{
		go[0] = go[1] = -1;
	}
	(void)fcntl(go[0], F_SETFD, FD_CLOEXEC);
	(void)fcntl(go[1], F_SETFD, FD_CLOEXEC);
	if (!g_stop && go[0] >= 0 && (pid = fork()) == 0)
	{
		setpgid(0, 0);
		/*
		 * a terminal's stop that came while cmd was still in the caller's
		 * group stopped this program too, and its CONT goes to that group
		 * alone: dropped here (an ignore discards a pending signal), and
		 * signals_for_cmd gives the caller's disposition back
		 */
		signal_set(SIGTSTP, SIG_IGN);
		signal_set(SIGTTIN, SIG_IGN);
		signal_set(SIGTTOU, SIG_IGN);
		/* the watcher's byte, with every signal still blocked; its end (no byte): no watcher, cmd does not run */
		close(go[1]);
		while ((gn = read(go[0], &gc, 1)) < 0 && errno == EINTR)
		{
		}
		if (gn != 1)
		{
			dprintf(2, "grant: cannot watch the command's group, so it is not run\n");
			_exit(127);
		}
		signals_for_cmd(1);
		execvp(argv[0], argv);
		/* a background group by now: at TTOU's default a terminal set to tostop would stop the write, and the exit */
		signal(SIGTTOU, SIG_IGN);
		dprintf(2, "grant: cannot run the command\n");
		_exit(127);
	}
	close(go[0]);
	if (pid > 0)
	{
		/* here too, so the group is there for the watcher to join */
		(void)setpgid(pid, pid);
		g_child = pid;
		pgid = pid;
		watch_group(pgid, go[1]);
	}
	close(go[1]);
	sigprocmask(SIG_SETMASK, &was, NULL);
	status = 127;
	if (pid > 0)
	{
		(void)holder_write(hfd, need, pid, since, lab);
		/* not reaped yet: cmd keeps its group's id until its group is stopped */
		for (;;)
		{
			if (g_stop && g_due)
			{
				g_due = 0;
				stop_step(pid);
			}
			memset(&si, 0, sizeof(si));
			if (waitid(P_PID, (id_t)pid, &si, WEXITED | WNOWAIT) < 0)
			{
				if (errno != EINTR)
				{
					die(70, "cannot wait for the command");
				}
				continue;
			}
			if (si.si_code == CLD_EXITED || si.si_code == CLD_KILLED || si.si_code == CLD_DUMPED)
			{
				break;
			}
			/* XNU reports a stop (and keeps reporting it) though only
			   WEXITED is asked: a stop is not an end, so it is taken
			   and the wait goes on (stop_step continues cmd at its
			   next tick, once a stop was sent on to it) */
			memset(&si2, 0, sizeof(si2));
			while (waitid(P_PID, (id_t)pid, &si2, WSTOPPED | WCONTINUED | WNOHANG) < 0 && errno == EINTR)
			{
			}
		}
		status = si.si_code == CLD_EXITED ? si.si_status : 128 + si.si_status;
	}
	else if (g_stop)
	{
		status = 128 + g_stop;
	}
	else
	{
		fprintf(stderr, "grant: cannot run the command\n");
	}

	/* freed once the command's group is stopped and the command is reaped */
	stop_group(pgid);
	if (pgid > 0)
	{
		/* the stops blocked from the reap to the clear, so none is sent to a freed pid */
		sigemptyset(&stops);
		for (k = 0; k < SG_NFORWARD; k++)
		{
			sigaddset(&stops, sg_forward[k]);
		}
		sigprocmask(SIG_BLOCK, &stops, &was);
		while (waitpid(pid, NULL, 0) < 0 && errno == EINTR)
		{
		}
		g_child = 0;
		tick(0);
		sigprocmask(SIG_SETMASK, &was, NULL);
	}
	unlinkat(g_dfd, hp, 0);
	close(hfd);
	release();
	ev("freed");
	return status;
}
