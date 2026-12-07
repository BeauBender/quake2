/*
 * scripts/lib/grant.c -- the heavy-job lock's grant of declared resources
 * (TASK258 slice 2, record 0017 sections 1 to 3).
 *
 *   grant --dir STATE [--needs "WORDS"] [--cpu N] [--wait S] [--label L]
 *         [--events FD] -- cmd args...
 *
 * Asks for the set of resources WORDS names (timing, display, simulator,
 * cpu, exclusive; none, or no --needs, means cpu), all at once, runs cmd
 * once it holds all of them, and frees them when cmd has been reaped.
 *
 * The state is STATE, a directory owned by this user and not writable by
 * group or others (made with mode 0700 when it is not there). Every unit of
 * a resource is a file in it, "u.<resource>.<k>": one for timing, display,
 * simulator and exclusive, N for cpu (--cpu, 2 by default, at most 16). The
 * first call on a state records N in the file "cpu"; a later call that names
 * another --cpu is refused (78), and one that names none takes the recorded
 * N, so every call counts the same units. A
 * unit is held by an advisory lock (flock, LOCK_EX) on a descriptor of this
 * process, so the kernel frees it when this process ends, however it ends
 * (KILL included), with no pid read and no ps. Every descriptor this program
 * opens is opened close-on-exec, and cmd is started with posix_spawn, so
 * only this process holds the grant: cmd, and anything that escapes from
 * it, holds none of it.
 *
 * The guard. One file, "guard", is locked (LOCK_EX) for the whole of each
 * decision and of nothing else: the read of the queue, the try of every unit
 * the set needs (LOCK_NB), and either the grant or the release of every unit
 * just taken. So no other decision sees part of a set, the all-or-none
 * choice and the arrival order are one atomic step, and nothing is ever
 * held while waiting (record 0017, rules 1 and 2).
 *
 * The order (rule 3). A waiter holds a ticket, "q.<seq>", with seq from the
 * file "seq" (read and written under the guard) and its set in it, locked
 * LOCK_EX while it waits. A waiter is granted when every unit it needs is
 * free and no earlier live ticket wants any resource it wants; timing and
 * exclusive want every resource. A ticket whose lock can be taken belongs
 * to a waiter that is gone, and is removed by whoever reads it. Between two
 * decisions a waiter blocks on the lock of what holds it back (the earlier
 * ticket, or the first busy unit), woken by its release and at least every
 * GRANT_TICK_MS by a timer, and gives up after --wait seconds (3600). The
 * same bound covers the wait for the guard itself: it is tried (LOCK_NB),
 * then waited on with the same timer, until the deadline.
 *
 * Nested calls (rule 2). The holder sets GRANT_TOKEN in cmd's environment,
 * 16 hex digits naming its holder file "h.<token>", which it keeps locked
 * and which holds its set. A call that finds a live holder file for its
 * GRANT_TOKEN in STATE is nested: when its set lies inside the holder's
 * (timing and exclusive cover every resource) it runs cmd at once in its
 * own place (exec); otherwise it is refused at once, naming what is
 * missing, and never waits while its holder holds. A token whose holder
 * file is not locked (its holder is gone, KILL included) names no holder,
 * and the call asks for the grant like any other. A pass-through marks
 * cooperation between a holder and the commands it starts; it is not access
 * control: any process of this user that knows a live token can pass.
 *
 * Status: cmd's own (128+n when signal n ended it); 64 for a usage error;
 * 69 for a refused nested call; 70 when the state cannot be used; 75 when
 * the wait bound passed (for the units or for the guard); 78 when --cpu
 * names another count than the one the state records; 127 when cmd cannot
 * be run. INT, TERM and HUP are
 * sent on to cmd as TERM once it runs; before that they end this program.
 *
 * Events, with --events FD, one line each: "waiting behind" or "waiting
 * busy" (the first decision that did not grant: an earlier waiter, or a
 * busy unit), "granted WORDS", "passthrough WORDS", "refused WORDS" (what
 * a nested call lacks), "timeout" and "freed". WORDS are in the order of
 * the table below.
 */
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define GRANT_TICK_MS 200
#define GRANT_MAXCPU 16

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
static int g_events = -1;
static int g_guard = -1;
static int g_held[NRES * GRANT_MAXCPU];
static int g_nheld;
static volatile sig_atomic_t g_child;
static volatile sig_atomic_t g_stop;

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

static void
die(int status, const char *msg)
{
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

static int
path(char *buf, size_t size, const char *fmt, ...)
{
	char name[NAME_MAX + 1];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(name, sizeof(name), fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= sizeof(name))
	{
		die(70, "a state file's name is too long");
	}
	n = snprintf(buf, size, "%s/%s", g_dir, name);
	if (n < 0 || (size_t)n >= size)
	{
		die(70, "the state directory's path is too long");
	}
	return 0;
}

/* every file of the state, opened close-on-exec, never through a link */
static int
xopen(const char *p, int flags)
{
	return open(p, flags | O_NOFOLLOW | O_CLOEXEC, 0600);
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

/*
 * Under the guard: an earlier live ticket wants something this set wants
 * (its path in blk, 1), else 0. Tickets and holder files whose owners are
 * gone are removed on the way.
 */
static int
behind(long long mine, int need, char *blk, size_t size)
{
	char p[PATH_MAX];
	struct dirent *de;
	DIR *d;
	int fd, m, found = 0;
	long long seq;
	char *end;

	if ((d = opendir(g_dir)) == NULL)
	{
		die(70, "cannot read the state directory");
	}
	while ((de = readdir(d)) != NULL)
	{
		if (strncmp(de->d_name, "q.", 2) != 0 && strncmp(de->d_name, "h.", 2) != 0)
		{
			continue;
		}
		path(p, sizeof(p), "%s", de->d_name);
		if ((fd = xopen(p, O_RDONLY)) < 0)
		{
			continue;
		}
		if (gone(fd))
		{
			unlink(p);
			close(fd);
			continue;
		}
		m = read_set(fd);
		close(fd);
		if (de->d_name[0] != 'q')
		{
			continue;
		}
		seq = strtoll(de->d_name + 2, &end, 10);
		if (*end != '\0' || seq == mine)
		{
			continue;
		}
		if (seq < mine && (expand(m) & expand(need)) != 0 && !found)
		{
			found = 1;
			strlcpy(blk, p, size);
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
	char p[PATH_MAX];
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
			path(p, sizeof(p), "u.%s.%d", g_res[i].name, k);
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

static void
on_tick(int sig)
{
	(void)sig;
}

static void
on_stop(int sig)
{
	g_stop = sig;
	if (g_child > 0)
	{
		kill(g_child, SIGTERM);
	}
}

/* the tick: SIGALRM every GRANT_TICK_MS while on, which cuts a blocked flock short */
static void
tick(int on)
{
	struct itimerval it = { { 0, GRANT_TICK_MS * 1000 }, { 0, GRANT_TICK_MS * 1000 } };
	struct itimerval off = { { 0, 0 }, { 0, 0 } };

	setitimer(ITIMER_REAL, on ? &it : &off, NULL);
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

static long long
now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* the wait bound passed: the ticket (if any) goes, 75 */
static void
timed_out(const char *ticket)
{
	if (ticket != NULL)
	{
		unlink(ticket);
	}
	ev("timeout");
	die(75, "the wait bound passed");
}

/*
 * Takes the guard before the deadline, or ends with 75: a try (LOCK_NB),
 * then a wait on it that the tick cuts short, again until the deadline.
 */
static void
guard_lock(long long deadline, const char *ticket)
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
		if (deadline <= now_ms())
		{
			timed_out(ticket);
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

/*
 * Under the guard: the number of cpu units. The first call on the state
 * records its own in the file "cpu"; a later call that names another (given)
 * is refused with 78, and one that names none takes the recorded one.
 */
static void
cpu_units(int given)
{
	char p[PATH_MAX], buf[32], *end;
	ssize_t n;
	long rec;
	int fd;

	path(p, sizeof(p), "cpu");
	if ((fd = xopen(p, O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the state's cpu count");
	}
	n = pread(fd, buf, sizeof(buf) - 1, 0);
	if (n <= 0)
	{
		n = snprintf(buf, sizeof(buf), "%d\n", g_res[3].count);
		if (pwrite(fd, buf, (size_t)n, 0) != n || ftruncate(fd, n) != 0)
		{
			die(70, "cannot write the state's cpu count");
		}
		close(fd);
		return;
	}
	close(fd);
	buf[n] = '\0';
	rec = strtol(buf, &end, 10);
	if (end == buf || (*end != '\n' && *end != '\0') || rec < 1 || rec > GRANT_MAXCPU)
	{
		die(70, "the state's cpu count is not 1 to 16");
	}
	if (given && rec != g_res[3].count)
	{
		fprintf(stderr, "grant: refused: --cpu %d, but this state counts %ld cpu units\n",
			g_res[3].count, rec);
		exit(78);
	}
	g_res[3].count = (int)rec;
}

/* the set a live holder file names, or 0 */
static int
held_by(const char *tok)
{
	char p[PATH_MAX];
	int fd, m, i;

	if (strlen(tok) != 16)
	{
		return 0;
	}
	for (i = 0; i < 16; i++)
	{
		if (!strchr("0123456789abcdef", tok[i]))
		{
			return 0;
		}
	}
	path(p, sizeof(p), "h.%s", tok);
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

static void
state_dir(void)
{
	struct stat st;

	if (mkdir(g_dir, 0700) != 0 && errno != EEXIST)
	{
		die(70, "cannot make the state directory");
	}
	if (lstat(g_dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid() ||
		(st.st_mode & 022) != 0)
	{
		die(70, "the state directory is refused: not a directory owned by this user, or writable by group or others");
	}
}

int
main(int argc, char **argv)
{
	char p[PATH_MAX], blk[PATH_MAX], tok[17], hp[PATH_MAX], w[128];
	const char *label = "", *t;
	long long seq = 0, deadline;
	long wait_s = 3600;
	int need = 0, held, i, fd, tfd, hfd, first = 1, status, cpu_given = 0;
	unsigned char rnd[8];
	struct sigaction sa;
	posix_spawnattr_t at;
	sigset_t none, all;
	pid_t pid;

	for (i = 1; i < argc && strcmp(argv[i], "--") != 0; i += 2)
	{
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
		else if (strcmp(argv[i], "--cpu") == 0)
		{
			g_res[3].count = atoi(argv[i + 1]);
			cpu_given = 1;
			if (g_res[3].count < 1 || g_res[3].count > GRANT_MAXCPU)
			{
				die(64, "--cpu is not 1 to 16");
			}
		}
		else if (strcmp(argv[i], "--wait") == 0)
		{
			wait_s = atol(argv[i + 1]);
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
			die(64, "usage: grant --dir STATE [--needs WORDS] [--cpu N] [--wait S] [--label L] [--events FD] -- cmd args...");
		}
	}
	if (g_dir == NULL || g_dir[0] != '/' || i + 1 >= argc || wait_s < 1)
	{
		die(64, "usage: grant --dir /STATE [--needs WORDS] [--cpu N] [--wait S] [--label L] [--events FD] -- cmd args...");
	}
	argv += i + 1;
	if (need == 0)
	{
		need = R_CPU;
	}
	signal(SIGPIPE, SIG_IGN);
	state_dir();

	/* a nested call: inside its holder's grant, or refused at once */
	if ((t = getenv("GRANT_TOKEN")) != NULL && (held = held_by(t)) != 0)
	{
		if ((need & ~expand(held)) == 0)
		{
			ev("passthrough %s", words(need, w, sizeof(w)));
			execvp(argv[0], argv);
			die(127, "cannot run the command");
		}
		return refuse(need & ~expand(held));
	}

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_tick;
	sigaction(SIGALRM, &sa, NULL);
	path(p, sizeof(p), "guard");
	if ((g_guard = xopen(p, O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the guard");
	}
	deadline = now_ms() + wait_s * 1000;

	/* the ticket: the next seq, under the guard */
	guard_lock(deadline, NULL);
	cpu_units(cpu_given);
	path(p, sizeof(p), "seq");
	if ((fd = xopen(p, O_RDWR | O_CREAT)) < 0)
	{
		die(70, "cannot open the queue's counter");
	}
	{
		char buf[32];
		ssize_t n = pread(fd, buf, sizeof(buf) - 1, 0);

		buf[n > 0 ? n : 0] = '\0';
		seq = strtoll(buf, NULL, 10) + 1;
		n = snprintf(buf, sizeof(buf), "%lld\n", seq);
		if (pwrite(fd, buf, (size_t)n, 0) != n || ftruncate(fd, n) != 0)
		{
			die(70, "cannot write the queue's counter");
		}
	}
	close(fd);
	path(p, sizeof(p), "q.%lld", seq);
	if ((tfd = xopen(p, O_RDWR | O_CREAT | O_EXCL)) < 0 || flock(tfd, LOCK_EX | LOCK_NB) != 0 ||
		dprintf(tfd, "%d\n", need) < 0)
	{
		die(70, "cannot make a ticket");
	}

	for (;;)
	{
		const char *why;

		blk[0] = '\0';
		why = behind(seq, need, blk, sizeof(blk)) ? "behind" : take(need, blk, sizeof(blk)) ? NULL : "busy";
		if (why == NULL)
		{
			break;
		}
		if (now_ms() >= deadline)
		{
			timed_out(p);
		}
		unguard();
		if (first)
		{
			ev("waiting %s", why);
			first = 0;
		}
		wait_on(blk);
		guard_lock(deadline, p);
	}

	/* granted: the holder file, then the ticket goes, still under the guard */
	arc4random_buf(rnd, sizeof(rnd));
	for (i = 0; i < 8; i++)
	{
		snprintf(tok + 2 * i, 3, "%02x", rnd[i]);
	}
	path(hp, sizeof(hp), "h.%s", tok);
	if ((hfd = xopen(hp, O_RDWR | O_CREAT | O_EXCL)) < 0 || flock(hfd, LOCK_EX | LOCK_NB) != 0 ||
		dprintf(hfd, "%d\n%s\n", need, label) < 0)
	{
		die(70, "cannot make the holder file");
	}
	unlink(p);
	close(tfd);
	unguard();
	ev("granted %s", words(need, w, sizeof(w)));

	setenv("GRANT_TOKEN", tok, 1);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_stop;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sigemptyset(&none);
	sigfillset(&all);
	sigdelset(&all, SIGKILL);
	sigdelset(&all, SIGSTOP);
	posix_spawnattr_init(&at);
	posix_spawnattr_setsigmask(&at, &none);
	posix_spawnattr_setsigdefault(&at, &all);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	status = 127;
	if (!g_stop && posix_spawnp(&pid, argv[0], NULL, &at, argv, environ) == 0)
	{
		g_child = pid;
		if (g_stop)
		{
			kill(pid, SIGTERM);
		}
		while (waitpid(pid, &status, 0) < 0)
		{
			if (errno != EINTR)
			{
				die(70, "cannot wait for the command");
			}
		}
		status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
	}
	else if (g_stop)
	{
		status = 128 + g_stop;
	}
	else
	{
		fprintf(stderr, "grant: cannot run the command\n");
	}

	/* freed once the command is reaped */
	unlink(hp);
	close(hfd);
	release();
	ev("freed");
	return status;
}
