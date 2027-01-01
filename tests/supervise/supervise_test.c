/*
 * tests/supervise/supervise_test.c -- the cases of scripts/lib/supervise.c
 * (TASK218), run by tests/check-supervise.sh.
 *
 *   supervise_test [--pids FILE] [--bound S] [--no-clock] [--grant DIR]
 *                  <supervise> <fake> <shell> [case...]
 *   supervise_test [--bound S] --left FILE
 *
 * With --grant the program is the heavy-job lock's grant
 * (scripts/lib/grant.c), and the cases are those marked "both" in the
 * table: how a command's process group is stopped is one rule of the two
 * programs (scripts/lib/supervise_group.h, TASK372). Each case then has a
 * state directory of its own under DIR, and asks for the timing unit, whose
 * lock tells whether a second exclusive job could start.
 *
 * Each case starts <shell> -c '... exec "$@"' with the supervisor and
 * tests/supervise/fake.c under it, so the caller is a real bash 3.2 or sh.
 * Every wait is on a line: an event on the supervisor's --events
 * descriptor (3), a line or end of file on a fake process's private
 * channel, or a fake's hello, which the runner answers with one byte on
 * that channel once it holds the channel (FIX240); a fake waiting for that
 * byte exits once the runner has closed the hello socket and with it the
 * write end of the live pipe (FAKE_LIVE_FD, 6). A timeout is a byte on the test clock
 * (SUPERVISE_TEST_CLOCK_FD, 4), written only when the supervisor cannot
 * go on without it, and the byte P is a barrier: its "probe" event comes
 * once the supervisor has handled everything the kernel posted before it.
 * Nothing waits on time and nothing reads ps. With --no-clock (the release
 * build) the cases that need the clock are skipped. Prints "ok <case>
 * (<shell>)" or "FAIL <case> (<shell>): <reason>"; exits 1 when any case
 * failed.
 *
 * What a case started ends with it. A fake exits when its channel closes.
 * After a case that failed, and after one that is not done within --bound
 * seconds (60), which ends the runner, the program, the command's group and
 * every fake are KILLed and waited for (end_run), so a program that never
 * ends is not left either. Each process that a case started is known by its
 * pid and its start time, so no later process of the same pid is taken for
 * it. With --pids they are added to FILE, and --left says which processes of
 * FILE still run --bound seconds on, ends those and exits 1:
 * tests/check-supervise.sh asks it last.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAXCH 32
#define MAXPR 128

/* a process that a case started: its start time tells it from a later one of the same pid */
struct proc
{
	pid_t pid;
	struct timeval start;
};

struct chan
{
	int fd;
	pid_t pid, ppid;
	char hello[256];
	char buf[512];
	size_t len;
	char line[256];
};

struct run
{
	pid_t shell;
	int ev, clk, hel, err, live;
	size_t held; /* bytes that fill the events pipe (hold_first) */
	char evq[4096];
	size_t evqlen;
	int ev_eof;
	char log[16384];
	size_t loglen;
	char last[256];
	struct chan ch[MAXCH];
	int nch;
	pid_t pgid;
	struct proc pr[MAXPR];
	int npr;
	int status;
	char errtxt[4096];
	size_t errlen;
	char why[512];
	int finished;
};

static const char *sv_bin, *fake_bin, *shell;
static int use_clock = 1;
static int bound = 60;
static const char *cur;
/* --grant: the program is the grant, and its state directories are made under this one */
static const char *grant_dir;
static char state[1024];
/* --pids: every process that a case started, one struct proc after the other */
static int pids_fd = -1;

static int
fail(struct run *r, const char *fmt, ...)
{
	va_list ap;

	if (r->why[0] == '\0')
	{
		va_start(ap, fmt);
		vsnprintf(r->why, sizeof(r->why), fmt, ap);
		va_end(ap);
	}
	return 1;
}

static void
cloexec(int fd)
{
	(void)fcntl(fd, F_SETFD, FD_CLOEXEC);
}

static ssize_t
rd(int fd, void *b, size_t n)
{
	ssize_t r;

	while ((r = read(fd, b, n)) < 0 && errno == EINTR)
	{
	}
	return r;
}

/* look: the start of the process pid into *start, and its state (p_stat); 0 when there is none */
static int
look(pid_t pid, struct timeval *start)
{
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid };
	struct kinfo_proc kp;
	size_t len = sizeof(kp);

	if (pid <= 0 || sysctl(mib, 4, &kp, &len, NULL, 0) < 0 || len == 0)
	{
		return 0;
	}
	*start = kp.kp_proc.p_starttime;
	return kp.kp_proc.p_stat;
}

/* there: the process p still has its pid: its state, SZOMB for one that has ended and is not reaped; else 0 */
static int
there(const struct proc *p)
{
	struct timeval t;
	int st = look(p->pid, &t);

	return st != 0 && t.tv_sec == p->start.tv_sec && t.tv_usec == p->start.tv_usec ? st : 0;
}

static int
runs(const struct proc *p)
{
	int st = there(p);

	return st != 0 && st != SZOMB;
}

/*
 * note: pid is a process of the case; one that has gone already needs no
 * note. The parent that a fake names is launchd (1) when its program has
 * gone, which is no process of the case.
 */
static void
note(struct run *r, pid_t pid)
{
	struct proc p = { pid, { 0, 0 } };
	int i;

	if (pid <= 1 || pid == getpid() || r->npr >= MAXPR || look(pid, &p.start) == 0)
	{
		return;
	}
	for (i = 0; i < r->npr; i++)
	{
		if (r->pr[i].pid == pid && there(&r->pr[i]))
		{
			return;
		}
	}
	r->pr[r->npr++] = p;
	if (pids_fd >= 0)
	{
		(void)!write(pids_fd, &p, sizeof(p));
	}
}

/* note_group: the members of the command's group, the grant's watcher among them, which says no hello */
static void
note_group(struct run *r)
{
	pid_t m[64];
	int i, n = proc_listpgrppids(r->pgid, m, (int)sizeof(m));

	for (i = 0; i < n; i++)
	{
		note(r, m[i]);
	}
}

/* all_gone: until none of the n processes of p runs, at most --bound seconds; how many still do */
static int
all_gone(const struct proc *p, int n)
{
	struct timespec left = { 0, 0 };
	struct timeval now, end;
	struct kevent ev;
	int i, k, kq = kqueue();

	gettimeofday(&end, NULL);
	end.tv_sec += bound;
	for (;;)
	{
		for (i = k = 0; i < n; i++)
		{
			if (runs(&p[i]))
			{
				EV_SET(&ev, p[i].pid, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
				/* ESRCH: it ended just now */
				k += kq < 0 || kevent(kq, &ev, 1, NULL, 0, NULL) == 0 || errno != ESRCH;
			}
		}
		gettimeofday(&now, NULL);
		left.tv_sec = end.tv_sec - now.tv_sec;
		left.tv_nsec = (end.tv_usec - now.tv_usec) * 1000L;
		if (left.tv_nsec < 0)
		{
			left.tv_sec--;
			left.tv_nsec += 1000000000L;
		}
		if (k == 0 || kq < 0 || left.tv_sec < 0 || (kevent(kq, NULL, 0, &ev, 1, &left) < 0 && errno != EINTR))
		{
			break;
		}
	}
	if (kq >= 0)
	{
		close(kq);
	}
	return k;
}

/*
 * end_run: ends what the case started and waits for it: KILL to the
 * command's group while the leader still holds its id, so before the KILL
 * of the program, which reaps the leader; and to each process of the case.
 * How many still run. Only calls of the kernel, since on_alarm calls it.
 */
static int
end_run(struct run *r)
{
	struct proc lead = { 0, { 0, 0 } };
	pid_t kids[64];
	int i, n;

	/* a program that has said nothing yet is the shell (noted first), or its child */
	n = r->npr > 0 && there(&r->pr[0]) ? proc_listchildpids(r->pr[0].pid, kids, (int)sizeof(kids)) : 0;
	for (i = 0; i < n; i++)
	{
		note(r, kids[i]);
	}
	for (i = 0; i < r->npr; i++)
	{
		if (r->pr[i].pid == r->pgid)
		{
			lead = r->pr[i];
		}
	}
	if (r->pgid > 1 && r->pgid != getpgrp() && there(&lead))
	{
		note_group(r);
		(void)kill(-r->pgid, SIGKILL);
	}
	for (i = 0; i < r->npr; i++)
	{
		if (runs(&r->pr[i]))
		{
			(void)kill(r->pr[i].pid, SIGKILL);
		}
	}
	return all_gone(r->pr, r->npr);
}

/* left_over: --left: the processes of the file that still run after the bound are said and ended; 1 when there was one, 2 when it cannot tell */
static int
left_over(const char *file)
{
	static struct proc p[8192];
	ssize_t n, got = 0;
	int i, st, fd = open(file, O_RDONLY | O_CLOEXEC);

	while (fd >= 0 && (n = read(fd, (char *)p + got, sizeof(p) - (size_t)got)) > 0)
	{
		got += n;
	}
	if (fd < 0 || got == 0 || got == (ssize_t)sizeof(p) || got % (ssize_t)sizeof(p[0]) != 0)
	{
		printf("left: %s does not say which processes were started\n", file);
		return 2;
	}
	close(fd);
	n = got / (ssize_t)sizeof(p[0]);
	st = all_gone(p, (int)n) != 0;
	for (i = 0; i < n; i++)
	{
		if (runs(&p[i]))
		{
			printf("left: the process %d still runs\n", (int)p[i].pid);
			(void)kill(p[i].pid, SIGKILL);
		}
	}
	if (st == 0)
	{
		printf("left: none of %d processes\n", (int)n);
	}
	else if (all_gone(p, (int)n) != 0)
	{
		printf("left: a KILL did not end it\n");
	}
	return st;
}

/*
 * hold_first: the held step of the "-first" cases (FIX553). The events pipe is
 * full when the supervisor starts, so it waits in its write of "spawned", after
 * the spawn and before its first look at the leader, until leader() has stopped
 * the leader and empties the pipe.
 */
static int hold_first;

/* fill: fd, the events pipe's write end, takes no byte more; it blocks again after */
static void
fill(struct run *r, int fd)
{
	static const char dots[512] = { '.' };
	size_t size;
	ssize_t n;

	(void)fcntl(fd, F_SETFL, O_NONBLOCK);
	for (size = sizeof(dots); size > 0; size /= sizeof(dots))
	{
		while ((n = write(fd, dots, size)) > 0)
		{
			r->held += (size_t)n;
		}
	}
	(void)fcntl(fd, F_SETFL, 0);
}

/* let_go: what fill wrote is read again, so the supervisor goes on */
static void
let_go(struct run *r)
{
	char b[512];
	ssize_t n;

	while (r->held > 0 && (n = rd(r->ev, b, r->held < sizeof(b) ? r->held : sizeof(b))) > 0)
	{
		r->held -= (size_t)n;
	}
}

/* start: the caller shell with the supervisor and the fake (or cmd) under it */
static int
start(struct run *r, const char *form, const char **opts, const char *cmd, const char **args)
{
	int evp[2], clkp[2], errp[2], hs[2], lv[2], i, n = 0;
	const char *argv[32];
	const char *script = "exec \"$@\"";
	/* the forms that set up a signal state a shell might change run the supervisor with no shell */
	int chldign = strcmp(form, "chldign") == 0, pendterm = strcmp(form, "pendterm") == 0;
	int direct = chldign || pendterm, hold = strcmp(form, "bghold") == 0;

	memset(r, 0, sizeof(*r));
	r->ev = r->clk = r->hel = r->err = r->live = -1;
	if (strcmp(form, "intign") == 0)
	{
		script = "(trap '' INT; exec \"$@\") & wait \"$!\"";
	}
	else if (strcmp(form, "closed") == 0)
	{
		script = "exec \"$@\" <&- >&- 2>&-";
	}
	else if (strcmp(form, "bg") == 0 || hold)
	{
		/* the supervisor a child of the caller shell, which the case can kill (parent-gone) */
		script = "\"$@\" & wait \"$!\"";
	}
	else if (strcmp(form, "orphan") == 0)
	{
		/*
		 * the caller gone before the supervisor starts: the shell exits at
		 * once and is reaped, its subshell waits for a line on the clock
		 * pipe (4), then execs the supervisor, re-parented (orphan).
		 * Nothing else tells the runner the subshell's pid, so the shell
		 * says it
		 */
		script = "(read x <&4; exec \"$@\") & echo \"orphan pid=$!\" >&3; exit 0";
	}
	else if (strcmp(form, "sandbox") == 0)
	{
		script = "exec /usr/bin/sandbox-exec -p '(version 1)(allow default)(deny signal)' \"$@\"";
	}
	if (!direct)
	{
		argv[n++] = shell;
		argv[n++] = "-c";
		argv[n++] = script;
		argv[n++] = "sh";
	}
	argv[n++] = sv_bin;
	argv[n++] = "--events";
	argv[n++] = "3";
	if (grant_dir != NULL)
	{
		snprintf(state, sizeof(state), "%s/%s", grant_dir, cur);
		argv[n++] = "--dir";
		argv[n++] = state;
		argv[n++] = "--needs";
		argv[n++] = "timing";
	}
	for (i = 0; opts != NULL && opts[i] != NULL; i++)
	{
		argv[n++] = opts[i];
	}
	argv[n++] = "--";
	argv[n++] = cmd != NULL ? cmd : fake_bin;
	for (i = 0; args != NULL && args[i] != NULL; i++)
	{
		argv[n++] = args[i];
	}
	argv[n] = NULL;
	if (pipe(evp) < 0 || pipe(clkp) < 0 || pipe(errp) < 0 || socketpair(AF_UNIX, SOCK_DGRAM, 0, hs) < 0 ||
		pipe(lv) < 0)
	{
		return fail(r, "pipe: %s", strerror(errno));
	}
	cloexec(evp[0]);
	cloexec(clkp[1]);
	cloexec(errp[0]);
	cloexec(hs[0]);
	cloexec(lv[1]);
	if (hold_first)
	{
		fill(r, evp[1]);
	}
	r->shell = fork();
	if (r->shell < 0)
	{
		return fail(r, "fork: %s", strerror(errno));
	}
	if (r->shell == 0)
	{
		int e = fcntl(evp[1], F_DUPFD, 20), c = fcntl(clkp[0], F_DUPFD, 20);
		int h = fcntl(hs[1], F_DUPFD, 20), o = fcntl(errp[1], F_DUPFD, 20);
		int v = fcntl(lv[0], F_DUPFD, 20), z = open("/dev/null", O_RDONLY);

		if (e < 0 || c < 0 || h < 0 || o < 0 || v < 0 || z < 0 || dup2(z, 0) < 0 || dup2(o, 1) < 0 ||
			dup2(o, 2) < 0 || dup2(e, 3) < 0 || dup2(c, 4) < 0 || dup2(h, 5) < 0 || dup2(v, 6) < 0)
		{
			_exit(120);
		}
		for (i = 7; i < 256; i++)
		{
			close(i);
		}
		if (use_clock)
		{
			setenv("SUPERVISE_TEST_CLOCK_FD", "4", 1);
		}
		else
		{
			unsetenv("SUPERVISE_TEST_CLOCK_FD");
		}
		setenv("FAKE_HELLO_FD", "5", 1);
		setenv("FAKE_LIVE_FD", "6", 1);
		if (hold)
		{
			/* the test build holds between its read of the caller's pid and the watch */
			setenv("SUPERVISE_TEST_PARENT_HOLD", "4", 1);
		}
		else
		{
			unsetenv("SUPERVISE_TEST_PARENT_HOLD");
		}
		/* no case depends on how the gate was started: dispositions and mask are set here */
		{
			sigset_t none;

			sigemptyset(&none);
			sigprocmask(SIG_SETMASK, &none, NULL);
		}
		signal(SIGPIPE, SIG_DFL);
		signal(SIGINT, SIG_DFL);
		signal(SIGTERM, SIG_DFL);
		signal(SIGHUP, SIG_DFL);
		signal(SIGQUIT, SIG_DFL);
		if (chldign)
		{
			signal(SIGCHLD, SIG_IGN);
		}
		if (pendterm)
		{
			sigset_t t;

			/* a TERM blocked and pending when the supervisor starts */
			sigemptyset(&t);
			sigaddset(&t, SIGTERM);
			sigprocmask(SIG_BLOCK, &t, NULL);
			kill(getpid(), SIGTERM);
		}
		execv(direct ? sv_bin : shell, (char *const *)argv);
		_exit(121);
	}
	note(r, r->shell);
	close(evp[1]);
	close(clkp[0]);
	close(errp[1]);
	close(hs[1]);
	close(lv[0]);
	r->live = lv[1];
	r->ev = evp[0];
	r->clk = clkp[1];
	r->err = errp[0];
	r->hel = hs[0];
	return 0;
}

/* ev_fill: more of the events into the queue; 0 at end of file */
static int
ev_fill(struct run *r)
{
	ssize_t n;

	if (r->ev_eof || r->evqlen >= sizeof(r->evq))
	{
		return 0;
	}
	n = rd(r->ev, r->evq + r->evqlen, sizeof(r->evq) - r->evqlen);
	if (n <= 0)
	{
		r->ev_eof = 1;
		return 0;
	}
	r->evqlen += (size_t)n;
	return 1;
}

/* ev_line: the next whole event line of the queue into the log and r->last; 0 when the queue holds none */
static int
ev_line(struct run *r)
{
	char *nl = memchr(r->evq, '\n', r->evqlen);
	size_t n;

	if (nl == NULL)
	{
		return 0;
	}
	n = (size_t)(nl - r->evq);
	if (r->loglen + n + 2 < sizeof(r->log))
	{
		memcpy(r->log + r->loglen, r->evq, n + 1);
		r->loglen += n + 1;
		r->log[r->loglen] = '\0';
	}
	snprintf(r->last, sizeof(r->last), "%.*s", (int)n, r->evq);
	memmove(r->evq, nl + 1, r->evqlen - n - 1);
	r->evqlen -= n + 1;
	return 1;
}

/* is_ev: the event line l starts with the word w */
static int
is_ev(const char *l, const char *w)
{
	size_t n = strlen(w);

	return strncmp(l, w, n) == 0 && (l[n] == ' ' || l[n] == '\0');
}

/* ev_first: the next event line that starts with the word a or b (logging every line), or NULL at end of file */
static const char *
ev_first(struct run *r, const char *a, const char *b)
{
	for (;;)
	{
		while (ev_line(r))
		{
			if (is_ev(r->last, a) || is_ev(r->last, b))
			{
				return r->last;
			}
		}
		if (!ev_fill(r))
		{
			return NULL;
		}
	}
}

/* ev_wait: the next event line that starts with the word w, or NULL at end of file */
static const char *
ev_wait(struct run *r, const char *w)
{
	return ev_first(r, w, w);
}

/* at: the offset in the log of the first line that is (or starts with) s, or -1 */
static long
at(struct run *r, const char *s)
{
	const char *p = r->log;
	size_t n = strlen(s);

	while (*p != '\0')
	{
		if (strncmp(p, s, n) == 0 && (p[n] == '\n' || p[n] == ' '))
		{
			return (long)(p - r->log);
		}
		p = strchr(p, '\n');
		if (p == NULL)
		{
			break;
		}
		p++;
	}
	return -1;
}

/*
 * seen: whether the event w has been read or is still to come. The
 * supervisor may have ended before the case looked (a probe that found
 * the events closed read them all into the log), so the log is asked first.
 */
static int
seen(struct run *r, const char *w)
{
	return at(r, w) >= 0 || ev_wait(r, w) != NULL;
}

static void send_line(struct chan *c, const char *s);

/*
 * hel_close: the hello socket and the live pipe's write end, together. A
 * fake waiting for its answer wakes when the live pipe has no writer left
 * (its read end reports end of file), and exits; a poll asleep on the
 * datagram socket itself is not woken when its peer closes (FIX240 review
 * round 1). The runner never writes on the pipe, and its own exit closes it.
 */
static void
hel_close(struct run *r)
{
	if (r->hel >= 0)
	{
		close(r->hel);
		r->hel = -1;
	}
	if (r->live >= 0)
	{
		close(r->live);
		r->live = -1;
	}
}

/*
 * take: a hello waiting on the hello socket into c, answered with one byte
 * on its channel (FIX240): the fake closes its own copy of the channel's far
 * end only once that byte comes, so the far end is never held by nothing
 * but the hello in flight, which macOS's collector of descriptors in flight
 * would take as unreachable and flush. -1 when no hello could be read.
 */
static int
take(struct run *r, struct chan *c)
{
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct msghdr mh;
	struct iovec iov;
	struct cmsghdr *cm;
	const char *p;
	ssize_t n;

	memset(c, 0, sizeof(*c));
	c->fd = -1;
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = c->hello;
	iov.iov_len = sizeof(c->hello) - 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	while ((n = recvmsg(r->hel, &mh, 0)) < 0 && errno == EINTR)
	{
	}
	cm = CMSG_FIRSTHDR(&mh);
	if (n <= 0 || cm == NULL || cm->cmsg_type != SCM_RIGHTS)
	{
		return -1;
	}
	memcpy(&c->fd, CMSG_DATA(cm), sizeof(int));
	cloexec(c->fd);
	c->hello[n] = '\0';
	p = strstr(c->hello, " pid=");
	c->pid = p != NULL ? (pid_t)atoi(p + 5) : 0;
	p = strstr(c->hello, " ppid=");
	c->ppid = p != NULL ? (pid_t)atoi(p + 6) : 0;
	note(r, c->pid);
	send_line(c, "+");
	return 0;
}

/* hello: the next fake's hello and its channel; NULL when the supervisor ended with none sent */
static struct chan *
hello(struct run *r)
{
	struct chan *c;
	struct pollfd pf[2];

	if (r->nch >= MAXCH)
	{
		return NULL;
	}
	c = &r->ch[r->nch];
	memset(c, 0, sizeof(*c));
	for (;;)
	{
		pf[0].fd = r->hel;
		pf[0].events = POLLIN;
		pf[1].fd = r->ev_eof || r->held > 0 ? -1 : r->ev;
		pf[1].events = POLLIN;
		if (poll(pf, 2, -1) < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			return NULL;
		}
		if (pf[0].revents & POLLIN)
		{
			break;
		}
		if ((pf[1].revents & (POLLIN | POLLHUP)) && !ev_fill(r))
		{
			pf[0].fd = r->hel;
			if (poll(pf, 1, 0) != 1)
			{
				return NULL;
			}
			break;
		}
	}
	if (take(r, c) < 0)
	{
		return NULL;
	}
	r->nch++;
	return c;
}

static int
has(const struct chan *c, const char *field)
{
	return strstr(c->hello, field) != NULL;
}

/* line: the next line from a fake's channel, or NULL at end of file (it has exited) */
static const char *
line(struct chan *c)
{
	for (;;)
	{
		char *nl = memchr(c->buf, '\n', c->len);
		ssize_t n;

		if (nl != NULL)
		{
			size_t k = (size_t)(nl - c->buf);

			snprintf(c->line, sizeof(c->line), "%.*s", (int)k, c->buf);
			memmove(c->buf, nl + 1, c->len - k - 1);
			c->len -= k + 1;
			return c->line;
		}
		if (c->fd < 0 || c->len >= sizeof(c->buf))
		{
			return NULL;
		}
		n = rd(c->fd, c->buf + c->len, sizeof(c->buf) - c->len);
		if (n <= 0)
		{
			close(c->fd);
			c->fd = -1;
			return NULL;
		}
		c->len += (size_t)n;
	}
}

static void
send_line(struct chan *c, const char *s)
{
	size_t n = strlen(s);

	while (c->fd >= 0 && n > 0)
	{
		ssize_t w = write(c->fd, s, n);

		if (w < 0 && errno == EINTR)
		{
			continue;
		}
		if (w < 0)
		{
			return;
		}
		s += w;
		n -= (size_t)w;
	}
}

/* ask: a command and its answer line */
static const char *
ask(struct chan *c, const char *cmd)
{
	char b[64];

	snprintf(b, sizeof(b), "%s\n", cmd);
	send_line(c, b);
	return line(c);
}

static void
tick(struct run *r, char t)
{
	while (write(r->clk, &t, 1) < 0 && errno == EINTR)
	{
	}
}

/* probe: a barrier; 0 when the supervisor ended first */
static int
probe(struct run *r)
{
	tick(r, 'P');
	return ev_wait(r, "probe") != NULL;
}

/*
 * hold_probe: the held step of the "-late" cases. The probe is a barrier
 * for a supervisor that is still running; a group stopped by what the case
 * did can end the supervisor first, on a slow host before the probe is sent.
 * Set, the probe waits until the supervisor has ended (its events closed),
 * so that order is the one that happens, not one a load may or may not cause.
 */
static int hold_probe;

/*
 * probe_or_end: the probe, or the end of the events when the supervisor has
 * ended first. Either way the log holds every event up to that point, and
 * the case judges the events, not the timing.
 */
static void
probe_or_end(struct run *r)
{
	if (hold_probe)
	{
		while (ev_wait(r, "") != NULL)
		{
		}
	}
	(void)probe(r);
}

/* watch_exit: a kqueue of the runner's own that fires at the exit of pid, which must still run */
static int
watch_exit(struct run *r, pid_t pid)
{
	struct kevent ev;
	int kq = kqueue();

	if (kq < 0)
	{
		fail(r, "kqueue: %s", strerror(errno));
		return -1;
	}
	EV_SET(&ev, pid, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
	if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0)
	{
		fail(r, "cannot watch %d: %s", (int)pid, strerror(errno));
		close(kq);
		return -1;
	}
	return kq;
}

/*
 * wait_exit: until that exit is read. The kernel posts an exit to every
 * watch of the process in one pass under its note lock, and reading the
 * runner's own note takes that lock too, so the supervisor's watch has
 * fired by the time this returns.
 */
static int
wait_exit(struct run *r, int kq, const char *who)
{
	struct kevent ev;
	int n;

	while ((n = kevent(kq, NULL, 0, &ev, 1, NULL)) < 0 && errno == EINTR)
	{
	}
	close(kq);
	if (n != 1 || !(ev.fflags & NOTE_EXIT))
	{
		return fail(r, "no exit read for %s", who);
	}
	return 0;
}

/* finish: closes every channel (each fake exits), reads the events and the output to their end, and the status */
static void
finish(struct run *r)
{
	int i, st;
	ssize_t n;

	if (r->finished)
	{
		return;
	}
	r->finished = 1;
	if (r->clk >= 0)
	{
		close(r->clk);
	}
	for (i = 0; i < r->nch; i++)
	{
		if (r->ch[i].fd >= 0)
		{
			close(r->ch[i].fd);
			r->ch[i].fd = -1;
		}
	}
	/*
	 * a fake keeps its channel's far end until its hello is answered
	 * (take), so a hello that comes while the events are read to their end
	 * is answered and its channel closed, and its fake exits; the hello
	 * socket is closed once the events have ended and no hello waits
	 */
	while (r->hel >= 0)
	{
		struct pollfd pf[2];
		struct chan extra;

		pf[0].fd = r->hel;
		pf[0].events = POLLIN;
		pf[1].fd = r->ev_eof ? -1 : r->ev;
		pf[1].events = POLLIN;
		if (poll(pf, 2, r->ev_eof ? 0 : -1) < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			break;
		}
		if (pf[0].revents & POLLIN)
		{
			if (take(r, &extra) < 0)
			{
				break;
			}
			close(extra.fd);
			continue;
		}
		if (r->ev_eof)
		{
			break;
		}
		if (pf[1].revents & (POLLIN | POLLHUP))
		{
			while (ev_line(r))
			{
			}
			if (!ev_fill(r))
			{
				r->ev_eof = 1;
			}
		}
	}
	hel_close(r);
	while (ev_wait(r, "") != NULL)
	{
	}
	if (r->ev >= 0)
	{
		close(r->ev);
	}
	while (r->err >= 0 && (n = rd(r->err, r->errtxt + r->errlen, sizeof(r->errtxt) - 1 - r->errlen)) > 0)
	{
		r->errlen += (size_t)n;
	}
	r->errtxt[r->errlen] = '\0';
	if (r->err >= 0)
	{
		close(r->err);
	}
	r->status = -1;
	if (r->shell > 0)
	{
		while (waitpid(r->shell, &st, 0) < 0)
		{
			if (errno != EINTR)
			{
				return;
			}
		}
		r->status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
	}
}

/* stderr_only_own: every line of the output is the program's */
static int
stderr_only_own(struct run *r)
{
	const char *p = r->errtxt, *own = grant_dir != NULL ? "grant: " : "supervise: ";

	while (*p != '\0')
	{
		const char *nl = strchr(p, '\n');

		if (strncmp(p, own, strlen(own)) != 0)
		{
			return fail(r, "the output holds a line that is not the program's: %.*s",
				(int)(nl != NULL ? nl - p : (long)strlen(p)), p);
		}
		if (nl == NULL)
		{
			break;
		}
		p = nl + 1;
	}
	return 0;
}

static int
want_status(struct run *r, int want)
{
	if (r->status != want)
	{
		return fail(r, "status %d, want %d", r->status, want);
	}
	return 0;
}

/* stop_it: the runner stops the leader, which is stopped when this returns */
static int
stop_it(struct run *r, struct chan *l)
{
	struct timeval t;
	int i;

	kill(l->pid, SIGSTOP);
	for (i = 0; i < 10000000 && look(l->pid, &t) != SSTOP; i++)
	{
	}
	if (look(l->pid, &t) != SSTOP)
	{
		return fail(r, "the leader did not stop");
	}
	return 0;
}

/* leader: the leader's hello, and the spawned event */
static struct chan *
leader(struct run *r)
{
	struct chan *c = hello(r);
	const char *s;

	if (c == NULL)
	{
		fail(r, "no hello from the command");
		return NULL;
	}
	if (r->held > 0)
	{
		if (stop_it(r, c))
		{
			return NULL;
		}
		let_go(r);
	}
	/* the grant names no group: the command says its own */
	if ((s = grant_dir != NULL ? c->hello : ev_wait(r, "spawned")) == NULL)
	{
		fail(r, "no spawned event");
		return NULL;
	}
	s = strstr(s, "pgid=");
	r->pgid = s != NULL ? (pid_t)atoi(s + 5) : 0;
	if (r->pgid != c->pid)
	{
		fail(r, "the command %d does not lead the group %d", (int)c->pid, (int)r->pgid);
		return NULL;
	}
	note(r, c->ppid);
	note_group(r);
	return c;
}

/* fork_fake: parent forks a fake; its hello */
static struct chan *
fork_fake(struct run *r, struct chan *parent, const char *role)
{
	char cmd[64];
	const char *a;
	struct chan *c;

	snprintf(cmd, sizeof(cmd), "fork %s", role);
	a = ask(parent, cmd);
	if (a == NULL || strncmp(a, "forked pid=", 11) != 0)
	{
		fail(r, "fork %s answered %s", role, a != NULL ? a : "nothing");
		return NULL;
	}
	c = hello(r);
	if (c == NULL)
	{
		fail(r, "no hello from the %s", role);
	}
	return c;
}

static int
expect_line(struct run *r, struct chan *c, const char *want, const char *who)
{
	const char *l = line(c);

	if (l == NULL || strcmp(l, want) != 0)
	{
		return fail(r, "%s said %s, want %s", who, l != NULL ? l : "nothing (it exited)", want);
	}
	return 0;
}

static int
expect_gone(struct run *r, struct chan *c, const char *who)
{
	const char *l = line(c);

	if (l != NULL)
	{
		return fail(r, "%s is still there: it said %s", who, l);
	}
	return 0;
}

static int
c_exit(struct run *r, const char *form, const char *code)
{
	const char *args[] = { "exit", code, NULL };
	struct chan *l;
	char want[32];

	if (start(r, form, NULL, NULL, args) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	if (!has(l, " dfl=111 mask=000 "))
	{
		return fail(r, "the command did not start with its signals at their defaults, unblocked: %s", l->hello);
	}
	finish(r);
	if (want_status(r, atoi(code)))
	{
		return 1;
	}
	snprintf(want, sizeof(want), "reaped status=%s", code);
	if (at(r, want) < 0 || at(r, "term-sent") >= 0)
	{
		return fail(r, "events: %s", r->log);
	}
	return 0;
}

static int
c_exit0(struct run *r)
{
	return c_exit(r, "exec", "0");
}

static int
c_exit3(struct run *r)
{
	return c_exit(r, "exec", "3");
}

/* the caller ignores SIGCHLD: the supervisor sets it to its default, so its own waitid reaps the leader */
static int
c_chld_ignored(struct run *r)
{
	return c_exit(r, "chldign", "3");
}

static int
c_deadline(struct run *r)
{
	const char *opts[] = { "--timeout", "100", NULL };
	struct chan *l, *c, *g;

	if (start(r, "exec", opts, NULL, NULL) || (l = leader(r)) == NULL || (c = fork_fake(r, l, "child")) == NULL ||
		(g = fork_fake(r, c, "grandchild")) == NULL)
	{
		return 1;
	}
	tick(r, 'D');
	if (ev_wait(r, "deadline") == NULL || ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no deadline and term-sent events: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_line(r, g, "sig=TERM", "the grandchild") ||
		expect_line(r, c, "sig=TERM", "the child") || expect_gone(r, l, "the leader") ||
		expect_gone(r, c, "the child") || expect_gone(r, g, "the grandchild"))
	{
		return 1;
	}
	if (ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	if (want_status(r, 124))
	{
		return 1;
	}
	/* a live member answers 0; a zombie launchd has not reaped yet answers EPERM, an empty group ESRCH */
	if (kill(-r->pgid, 0) == 0 || (errno != ESRCH && errno != EPERM))
	{
		return fail(r, "something of the group %d is left", (int)r->pgid);
	}
	return 0;
}

static int
c_term_ignored(struct run *r)
{
	const char *opts[] = { "--timeout", "100", NULL };
	struct chan *l, *c;
	const char *a;

	if (start(r, "exec", opts, NULL, NULL) || (l = leader(r)) == NULL || (c = fork_fake(r, l, "child")) == NULL)
	{
		return 1;
	}
	if ((a = ask(c, "ignore-term")) == NULL || strcmp(a, "ok") != 0)
	{
		return fail(r, "ignore-term answered %s", a != NULL ? a : "nothing");
	}
	tick(r, 'D');
	if (ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no term-sent event: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_gone(r, l, "the leader") ||
		expect_line(r, c, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	tick(r, 'G');
	if (ev_wait(r, "grace-end") == NULL || ev_wait(r, "kill-sent") == NULL)
	{
		return fail(r, "no grace-end and kill-sent events: %s", r->log);
	}
	if ((a = ask(c, "ping")) != NULL)
	{
		return fail(r, "a member that ignores TERM was alive after kill-sent (it said %s)", a);
	}
	if (ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, 124);
}

/* over_event: what the program says once it holds nothing of the command any more */
static const char *
over_event(void)
{
	return grant_dir != NULL ? "freed" : "reaped";
}

/*
 * group_ended: the program has said that the command is over, and nothing
 * of its group runs. A live member answers 0; a zombie launchd has not
 * reaped yet answers EPERM, an empty group ESRCH.
 */
static int
group_ended(struct run *r)
{
	if (!seen(r, over_event()))
	{
		return fail(r, "no %s event: %s", over_event(), r->log);
	}
	if (kill(-r->pgid, 0) == 0 || (errno != ESRCH && errno != EPERM))
	{
		return fail(r, "something of the group %d is left", (int)r->pgid);
	}
	return 0;
}

/*
 * c_signal's grant: the leader gets TERM, and the member TERM once the
 * leader has ended. Then nothing of the group runs, and the leader is a
 * zombie, since the grant reaps it only once the group is gone. The bytes G
 * and A end the grant's two waits, so a grant that a zombie holds says what
 * it takes to be left rather than wait for it. The status is the command's
 * own, which its TERM ended.
 */
static int
grant_signal(struct run *r, struct chan *l, struct chan *m, int sig, const char *name)
{
	int kl = -1, km = -1;
	const char *a;

	if (use_clock && ((kl = watch_exit(r, l->pid)) < 0 || (km = watch_exit(r, m->pid)) < 0))
	{
		return 1;
	}
	kill(l->ppid, sig);
	if ((a = line(l)) == NULL || strcmp(a, "sig=TERM") != 0)
	{
		return fail(r, "%s to the grant was not sent on (the leader said %s)", name, a != NULL ? a : "nothing");
	}
	if (expect_gone(r, l, "the leader") || expect_line(r, m, "sig=TERM", "the member") ||
		expect_gone(r, m, "the member"))
	{
		return 1;
	}
	if (use_clock)
	{
		if (wait_exit(r, kl, "the leader") || wait_exit(r, km, "the member"))
		{
			return 1;
		}
		tick(r, 'G');
		tick(r, 'A');
	}
	if ((a = ev_first(r, "freed", "group-left")) == NULL || strcmp(a, "freed") != 0)
	{
		return fail(r, "a group whose processes had all ended was taken to run (events: %s)", r->log);
	}
	if (group_ended(r))
	{
		return 1;
	}
	finish(r);
	return want_status(r, 128 + SIGTERM);
}

/*
 * One of the forwarded signals to the program, with a member beside the
 * leader. The supervisor sends the same signal to the group; for the grant
 * see grant_signal. PROF is the supervisor's TERM by another name (FIX550):
 * the events, the group and the status have TERM.
 */
static int
c_signal(struct run *r, int sig, const char *name)
{
	struct chan *l, *m;
	char want[64], sw[64];

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL || (m = fork_fake(r, l, "member")) == NULL)
	{
		return 1;
	}
	if (grant_dir != NULL)
	{
		return grant_signal(r, l, m, sig, name);
	}
	kill(l->ppid, sig);
	if (sig == SIGPROF)
	{
		sig = SIGTERM;
	}
	snprintf(want, sizeof(want), "term-sent name=%s", name);
	snprintf(sw, sizeof(sw), "signal name=%s", name);
	if (use_clock)
	{
		/* the supervisor may have ended before the probe: its events say what it did */
		probe_or_end(r);
		if (at(r, sw) < 0 || at(r, want) < 0)
		{
			return fail(r, "%s to the supervisor was not forwarded (events: %s)", name, r->log);
		}
	}
	else if (ev_wait(r, "term-sent") == NULL || at(r, want) < 0)
	{
		return fail(r, "%s to the supervisor was not forwarded (events: %s)", name, r->log);
	}
	snprintf(want, sizeof(want), "sig=%s", name);
	if (expect_line(r, l, want, "the leader") || expect_gone(r, l, "the leader") ||
		expect_line(r, m, want, "the member") || expect_gone(r, m, "the member") || group_ended(r))
	{
		return 1;
	}
	finish(r);
	return want_status(r, 128 + sig);
}

static int
c_signal_int(struct run *r)
{
	return c_signal(r, SIGINT, "INT");
}

static int
c_signal_term(struct run *r)
{
	return c_signal(r, SIGTERM, "TERM");
}

static int
c_signal_hup(struct run *r)
{
	return c_signal(r, SIGHUP, "HUP");
}

static int
c_signal_quit(struct run *r)
{
	return c_signal(r, SIGQUIT, "QUIT");
}

static int
c_signal_prof(struct run *r)
{
	return c_signal(r, SIGPROF, "TERM");
}

/*
 * a stop sent again, by either name, while the supervisor stops its command
 * (FIX550): it is named, and changes nothing. The group gets one signal, no
 * KILL before the grace has passed, and the status is the first stop's.
 */
static int
c_stop_again(struct run *r)
{
	struct chan *l;
	const char *a, *p;
	int n = 0;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	if ((a = ask(l, "ignore-term")) == NULL || strcmp(a, "ok") != 0)
	{
		return fail(r, "ignore-term answered %s", a != NULL ? a : "nothing");
	}
	kill(l->ppid, SIGPROF);
	if (ev_wait(r, "term-sent") == NULL || expect_line(r, l, "sig=TERM ignored", "the leader"))
	{
		return fail(r, "the first stop was not forwarded (events: %s)", r->log);
	}
	kill(l->ppid, SIGTERM);
	kill(l->ppid, SIGPROF);
	kill(l->ppid, SIGHUP);
	(void)probe(r);
	if (at(r, "signal name=HUP") < 0)
	{
		return fail(r, "a later stop was not seen (events: %s)", r->log);
	}
	if ((a = ask(l, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "a later stop changed the first one: the leader said %s (events: %s)", a != NULL ? a : "nothing", r->log);
	}
	tick(r, 'G');
	if (ev_wait(r, "kill-sent") == NULL || expect_gone(r, l, "the leader"))
	{
		return fail(r, "no KILL after the grace (events: %s)", r->log);
	}
	finish(r);
	for (p = r->log; (p = strstr(p, "term-sent")) != NULL; p++)
	{
		n++;
	}
	if (n != 1)
	{
		return fail(r, "a later stop changed the first one: %d signals to the group (events: %s)", n, r->log);
	}
	return want_status(r, 128 + SIGTERM);
}

/* clock_bytes: bytes for the test clock, on it before anything else is done; the supervisor has taken them on return */
static int
clock_bytes(struct run *r, const char *b)
{
	for (; *b != '\0'; b++)
	{
		tick(r, *b);
	}
	if (grant_dir == NULL && !probe(r))
	{
		return fail(r, "the test clock's bytes were not taken (events: %s)", r->log);
	}
	return 0;
}

/* unit_held: the timing unit of the case's grant is locked, so no second exclusive job could start */
static int
unit_held(void)
{
	char p[1100];
	int fd, held;

	snprintf(p, sizeof(p), "%s/u.timing.0", state);
	if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0)
	{
		return -1;
	}
	held = flock(fd, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
	close(fd);
	return held;
}

/* a leader and a member that ignores TERM */
static int
stubborn(struct run *r, struct chan **l, struct chan **m)
{
	const char *a;

	if (start(r, "exec", NULL, NULL, NULL) || (*l = leader(r)) == NULL || (*m = fork_fake(r, *l, "member")) == NULL)
	{
		return 1;
	}
	if ((a = ask(*m, "ignore-term")) == NULL || strcmp(a, "ok") != 0)
	{
		return fail(r, "ignore-term was not answered ok by the member");
	}
	return 0;
}

/*
 * TASK372: a refusal (EPERM) of the stop's TERM while a member still runs.
 * It is said, and it is no proof that the group is gone: the program goes on
 * to the KILL, and holds what it holds until the member has gone.
 */
static int
c_eperm_member(struct run *r)
{
	struct chan *l, *m;
	const char *a;

	if (stubborn(r, &l, &m) || clock_bytes(r, "E"))
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	if (expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	tick(r, 'G');
	if (!seen(r, over_event()))
	{
		return fail(r, "no %s event: %s", over_event(), r->log);
	}
	if ((a = ask(m, "ping")) != NULL)
	{
		return fail(r, "a refused signal was taken for the end of the group: a member still ran (it said %s)", a);
	}
	if (group_ended(r))
	{
		return 1;
	}
	finish(r);
	if (strstr(r->errtxt, ": Operation not permitted (members:") == NULL)
	{
		return fail(r, "a refused signal to a group that runs was not said: %s", r->errtxt);
	}
	return want_status(r, 5);
}

/*
 * said_left: once the grace and the wait after the KILL are over (the
 * clock's G and A), the program says that a process outlived the KILL.
 * The supervisor has then ended (126), and its caller keeps what it holds;
 * the grant goes on holding the timing unit itself. With looks, it is asked
 * for another look at the group, and left inside it.
 */
static int
said_left(struct run *r, struct chan *c, int looks)
{
	const char *a;

	tick(r, 'G');
	tick(r, 'A');
	if ((a = ev_first(r, "group-left", over_event())) == NULL)
	{
		return fail(r, "the program ended beside what outlived the KILL (events: %s)", r->log);
	}
	if (!is_ev(a, "group-left"))
	{
		return fail(r, "what outlived the KILL was not said (events: %s)", r->log);
	}
	if (looks)
	{
		/* it looks at the group again, so it has freed nothing: held inside that look, for the checks below */
		tick(r, 'H');
		if (ev_wait(r, "held") == NULL)
		{
			return fail(r, "the units were freed while a process that outlived the KILL ran (events: %s)", r->log);
		}
	}
	if (grant_dir != NULL && unit_held() != 1)
	{
		return fail(r, "the timing unit was free while a process that outlived the KILL ran");
	}
	if ((a = ask(c, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the process was not there after the KILL that it outlives (it said %s)", a != NULL ? a : "nothing");
	}
	return 0;
}

/* left_ends: the end of a case whose process outlived the KILL: want is the grant's status */
static int
left_ends(struct run *r, int want)
{
	if (grant_dir != NULL && (group_ended(r) || unit_held() != 0))
	{
		return fail(r, "the units were not free once the group was gone");
	}
	finish(r);
	if (strstr(r->errtxt, " ms after the KILL: ") == NULL || strstr(r->errtxt, "it may still run") == NULL)
	{
		return fail(r, "no line says that a process outlived the KILL: %s", r->errtxt);
	}
	return want_status(r, grant_dir != NULL ? want : 126);
}

/*
 * TASK372: a member that outlives the KILL (the clock's K withholds it). The
 * grant KILLs it again while it holds the unit: K lets KILLs through, A ends
 * the wait after the last one, so the next look (H) finds one more sent; the
 * member is gone, and the unit is free.
 */
static int
c_kill_member(struct run *r)
{
	struct chan *l, *m;
	const char *a;

	if (stubborn(r, &l, &m) || clock_bytes(r, "K"))
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	if (expect_line(r, m, "sig=TERM ignored", "the member") || said_left(r, m, grant_dir != NULL))
	{
		return 1;
	}
	if (grant_dir != NULL)
	{
		clock_bytes(r, "KAHL");
		if (ev_wait(r, "held") == NULL || (a = ask(m, "ping")) != NULL)
		{
			return fail(r, "a member that outlived the KILL was not KILLed again (events: %s)", r->log);
		}
		tick(r, 'L');
	}
	return left_ends(r, 5);
}

/*
 * The same with the command itself, after a stop: the grant's status is the
 * command's own once it ends, by itself here. The member then outlives the
 * KILL of the group too: of the grant's next three looks the last comes
 * after that was found, and it is not said a second time. But with unread
 * the process table cannot be read by then (the clock's U), which the first
 * line, said before any look at the group, does not know: a second one does.
 */
static int
kill_leader(struct run *r, int unread)
{
	struct chan *l, *m;
	const char *a;
	int i;

	if (stubborn(r, &l, &m))
	{
		return 1;
	}
	if ((a = ask(l, "ignore-term")) == NULL || strcmp(a, "ok") != 0)
	{
		return fail(r, "ignore-term was not answered ok by the leader");
	}
	if (clock_bytes(r, unread ? "KU" : "K"))
	{
		return 1;
	}
	kill(l->ppid, SIGTERM);
	if (expect_line(r, l, "sig=TERM ignored", "the leader") || said_left(r, l, 0))
	{
		return 1;
	}
	if (grant_dir != NULL)
	{
		send_line(l, "exit 7\n");
		if (expect_line(r, m, "sig=TERM ignored", "the member"))
		{
			return 1;
		}
		clock_bytes(r, "GAHHH");
		for (i = 0; i < 3; i++)
		{
			if (i > 0)
			{
				tick(r, 'L');
			}
			if (ev_wait(r, "held") == NULL)
			{
				return fail(r, "the units were freed while a member that outlived the KILL ran (events: %s)", r->log);
			}
		}
		for (i = 0, a = r->log; (a = strstr(a, "group-left")) != NULL; a++)
		{
			i++;
		}
		if (i != 1 + unread)
		{
			return fail(r, "%s (events: %s)", unread ? "that the process table cannot be read was not said" :
				"what outlived the KILL was said twice for one hold", r->log);
		}
		clock_bytes(r, unread ? "KUAL" : "KAL");
	}
	return left_ends(r, 7);
}

static int
c_kill_leader(struct run *r)
{
	return kill_leader(r, 0);
}

static int
c_leader_unread(struct run *r)
{
	if (kill_leader(r, 1))
	{
		return 1;
	}
	if (grant_dir != NULL && strstr(r->errtxt, " until a KILL of this grant (pid ") == NULL)
	{
		return fail(r, "no line says that only a KILL of the grant ends the hold: %s", r->errtxt);
	}
	return 0;
}

/*
 * alone: until every process of the group but pid has ended (is gone or a
 * zombie), at most ALONE_LOOKS looks at the group; 0 when one still runs
 * then. A listing that fails, or is empty, shows nothing.
 */
#define ALONE_LOOKS 200000
static int
alone(struct run *r, pid_t pid)
{
	pid_t g[64];
	struct timeval t;
	int i, j, k, n, st;

	for (i = 0; i < ALONE_LOOKS; i++)
	{
		n = proc_listpgrppids(r->pgid, g, (int)sizeof(g));
		for (j = k = 0; j < n; j++)
		{
			st = look(g[j], &t);
			k += g[j] != pid && st != 0 && st != SZOMB;
		}
		if (n > 0 && k == 0)
		{
			return 1;
		}
	}
	return 0;
}

/*
 * TASK372: a member that stops between the stop's signal and its CONT (the
 * clock's S), once every other process of the group has ended: an exit that
 * orphans the group makes the kernel continue a stopped member (POSIX, _exit)
 * in place of the CONT. That is the leader's exit, or in launchd's session the
 * grant's watcher's, whose parent is launchd. At the first look after the CONT
 * (H) the member goes on.
 */
static int
c_stopped_member(struct run *r)
{
	struct chan *l, *m;
	struct timeval t;
	int i;

	if (stubborn(r, &l, &m) || clock_bytes(r, "S"))
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	if (ev_wait(r, "held-stop") == NULL)
	{
		return fail(r, "no held-stop event: %s", r->log);
	}
	if (expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	if (!alone(r, m->pid))
	{
		return fail(r, "another process of the group had not ended before the member was stopped");
	}
	kill(m->pid, SIGSTOP);
	for (i = 0; i < 10000000 && look(m->pid, &t) != SSTOP; i++)
	{
	}
	if (look(m->pid, &t) != SSTOP)
	{
		return fail(r, "the member did not stop");
	}
	tick(r, 'L');
	tick(r, 'H');
	if (ev_wait(r, "held") == NULL)
	{
		return fail(r, "no held event: %s", r->log);
	}
	if (look(m->pid, &t) == SSTOP)
	{
		return fail(r, "a stopped member was not continued by the stop");
	}
	tick(r, 'L');
	tick(r, 'G');
	if (group_ended(r))
	{
		return 1;
	}
	finish(r);
	return want_status(r, 5);
}

/*
 * TASK372: a group that is not known to be gone. The clock's byte b makes
 * the listing of the group fail (N) or the read of each member (U), and K
 * withholds the KILL, so a member runs on. It is taken to run: the
 * supervisor ends with 126, and the grant holds the unit until the group
 * can be read again.
 */
static int
unknown(struct run *r, char b, const char *what)
{
	struct chan *l, *m;
	const char *a;
	char bytes[4] = { 'K', b, '\0', '\0' };

	/* the supervisor reads a member only after a refusal (E); its count goes by the exits it has seen */
	bytes[2] = b == 'U' ? 'E' : '\0';
	if (stubborn(r, &l, &m) || clock_bytes(r, bytes))
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	/* a supervisor that takes the group to be gone sends no stop */
	a = grant_dir != NULL ? "term-sent" : ev_first(r, "term-sent", over_event());
	if (a != NULL && is_ev(a, "term-sent"))
	{
		if (expect_line(r, m, "sig=TERM ignored", "the member"))
		{
			return 1;
		}
		tick(r, 'G');
		tick(r, 'A');
		a = ev_first(r, "group-left", over_event());
	}
	if (a == NULL || !is_ev(a, "group-left"))
	{
		return fail(r, "%s was taken to have ended (events: %s)", what, r->log);
	}
	if (grant_dir != NULL && unit_held() != 1)
	{
		return fail(r, "the timing unit was free while a member ran: %s", what);
	}
	if ((a = ask(m, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the member was not there after the KILL that was withheld");
	}
	bytes[2] = '\0';
	if (grant_dir != NULL)
	{
		/* the same bytes again: the KILL goes through, and the group can be read */
		clock_bytes(r, bytes);
		tick(r, 'A');
	}
	return left_ends(r, 5);
}

/* the line says that the process table cannot be read, and the grant's how the hold ends */
static int
c_unlisted(struct run *r)
{
	if (unknown(r, 'N', "a group that cannot be listed"))
	{
		return 1;
	}
	if (strstr(r->errtxt, "the process table cannot be read, so it may still run") == NULL ||
		(grant_dir != NULL && strstr(r->errtxt, " until a KILL of this grant (pid ") == NULL))
	{
		return fail(r, "the line does not say that the process table cannot be read: %s", r->errtxt);
	}
	return 0;
}

static int
c_unread(struct run *r)
{
	if (unknown(r, 'U', "a process that cannot be read"))
	{
		return 1;
	}
	if (strstr(r->errtxt, "cannot signal the group ") == NULL || strstr(r->errtxt, " unread") == NULL)
	{
		return fail(r, "a process that cannot be read was taken to have ended: the refusal was not said: %s", r->errtxt);
	}
	return 0;
}

/*
 * TASK372: a member forks between the listing of the group and its read,
 * and exits: nothing of the listing runs, and its child does. (The
 * supervisor's own count has this case as term-trap, with the leader
 * stopped by the deadline.)
 */
static int
c_fork_late(struct run *r)
{
	struct chan *l, *m, *c;
	const char *a;
	int km;

	if (stubborn(r, &l, &m) || (km = watch_exit(r, m->pid)) < 0)
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	if (grant_dir == NULL && ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no term-sent event: %s", r->log);
	}
	if (expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	tick(r, 'H');
	if (ev_wait(r, "held") == NULL)
	{
		return fail(r, "no held event: %s", r->log);
	}
	if ((c = fork_fake(r, m, "late")) == NULL)
	{
		return 1;
	}
	send_line(m, "exit 0\n");
	if (wait_exit(r, km, "the member"))
	{
		return 1;
	}
	tick(r, 'L');
	tick(r, 'G');
	if (!seen(r, over_event()))
	{
		return fail(r, "no %s event: %s", over_event(), r->log);
	}
	if ((a = ask(c, "ping")) != NULL)
	{
		return fail(r, "a process forked after the listing still ran (it said %s)", a);
	}
	if (group_ended(r))
	{
		return 1;
	}
	finish(r);
	return want_status(r, 5);
}

/*
 * TASK221 slice 3 round 7: a stop whose TERM ends every member before its
 * CONT is sent (a slow runner, or a stopped group: on macOS a TERM ends a
 * stopped process at once). The CONT then finds a group of zombies, which
 * macOS answers with EPERM; the supervisor says nothing of it. The clock's
 * S holds the stop between its TERM and its CONT until both have exited.
 */
static int
c_term_race(struct run *r)
{
	struct chan *l, *m;
	int kl, km;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL || (m = fork_fake(r, l, "member")) == NULL)
	{
		return 1;
	}
	tick(r, 'S');
	if (!probe(r) || (kl = watch_exit(r, l->pid)) < 0 || (km = watch_exit(r, m->pid)) < 0)
	{
		return fail(r, "the stop's hold was not set (events: %s)", r->log);
	}
	kill(l->ppid, SIGTERM);
	if (ev_wait(r, "held-stop") == NULL)
	{
		return fail(r, "no held-stop event: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_line(r, m, "sig=TERM", "the member") ||
		wait_exit(r, kl, "the leader") || wait_exit(r, km, "the member"))
	{
		return 1;
	}
	tick(r, 'L');
	if (ev_wait(r, "term-sent") == NULL || ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no term-sent, group-empty and reaped events: %s", r->log);
	}
	finish(r);
	if (want_status(r, 128 + SIGTERM) || stderr_only_own(r))
	{
		return 1;
	}
	if (r->errlen != 0)
	{
		return fail(r, "the supervisor said something of a group whose members had all exited: %s", r->errtxt);
	}
	return 0;
}

/*
 * TASK221 slice 3 round 8: the other side of term-race. A refusal of a
 * signal to a group that still runs is said. The clock's E makes the
 * stop's TERM sent as ever but taken as refused with EPERM; the leader and
 * its member ignore TERM, so both run when the refusal is read, and the
 * line must be on standard error before term-sent.
 */
static int
c_eperm_live(struct run *r)
{
	struct chan *l, *m;
	struct pollfd pf;
	const char *a, *b;
	char want[32], want2[32];
	ssize_t n;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL || (m = fork_fake(r, l, "member")) == NULL)
	{
		return 1;
	}
	if ((a = ask(l, "ignore-term")) == NULL || strcmp(a, "ok") != 0 ||
		(b = ask(m, "ignore-term")) == NULL || strcmp(b, "ok") != 0)
	{
		return fail(r, "ignore-term was not answered ok by the leader and the member");
	}
	tick(r, 'E');
	if (!probe(r))
	{
		return fail(r, "the refusal was not set (events: %s)", r->log);
	}
	kill(l->ppid, SIGTERM);
	if (ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no term-sent event: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM ignored", "the leader") || expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	if ((a = ask(l, "ping")) == NULL || (b = ask(m, "ping")) == NULL)
	{
		return fail(r, "the leader or the member was gone after term-sent");
	}
	/* written before term-sent, so in the pipe now: a read that cannot block */
	pf.fd = r->err;
	pf.events = POLLIN;
	pf.revents = 0;
	if (r->err >= 0 && poll(&pf, 1, 0) == 1 && (pf.revents & POLLIN) != 0 &&
		(n = rd(r->err, r->errtxt + r->errlen, sizeof(r->errtxt) - 1 - r->errlen)) > 0)
	{
		r->errlen += (size_t)n;
	}
	r->errtxt[r->errlen] = '\0';
	if (strstr(r->errtxt, ": cannot signal the group ") == NULL ||
		strstr(r->errtxt, "Operation not permitted") == NULL)
	{
		return fail(r, "a refused signal to a group that runs was not said: %s", r->errtxt);
	}
	/* round 10: the line names each member as read, the leader first among them or not */
	snprintf(want, sizeof(want), " %d stat=", (int)l->pid);
	snprintf(want2, sizeof(want2), " %d stat=", (int)m->pid);
	if (strstr(r->errtxt, "(members: ") == NULL || strstr(r->errtxt, want) == NULL ||
		strstr(r->errtxt, want2) == NULL || strstr(r->errtxt, " wexit=0 ") == NULL)
	{
		return fail(r, "the refusal's line does not name the running members: %s", r->errtxt);
	}
	tick(r, 'G');
	if (ev_wait(r, "grace-end") == NULL || ev_wait(r, "kill-sent") == NULL ||
		ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no grace-end, kill-sent, group-empty and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, 128 + SIGTERM);
}

/*
 * TASK221 slice 3 round 10: between the two, a refusal from a group whose
 * last running member exits within the re-check's bound is not said. The
 * clock's E makes the stop's TERM sent as ever but taken as refused with
 * EPERM, and R holds the re-check after its first read. The member ignores
 * TERM, so that read finds it running; the leader ends at the TERM. In the
 * hold the member exits, and the re-check's next read finds every member
 * a zombie or gone. The G sent first is kept for the grace.
 */
static int
c_eperm_exiting(struct run *r)
{
	struct chan *l, *m;
	const char *b;
	int kl, km;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL || (m = fork_fake(r, l, "member")) == NULL)
	{
		return 1;
	}
	if ((b = ask(m, "ignore-term")) == NULL || strcmp(b, "ok") != 0)
	{
		return fail(r, "ignore-term was not answered ok by the member");
	}
	tick(r, 'E');
	tick(r, 'R');
	tick(r, 'G');
	if (!probe(r) || (kl = watch_exit(r, l->pid)) < 0 || (km = watch_exit(r, m->pid)) < 0)
	{
		return fail(r, "the refusal and the re-check's hold were not set (events: %s)", r->log);
	}
	kill(l->ppid, SIGTERM);
	if (ev_wait(r, "held-recheck") == NULL)
	{
		finish(r);
		return fail(r, "no held-recheck event: the refusal was not read again (events: %s; stderr: %s)",
			r->log, r->errtxt);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_line(r, m, "sig=TERM ignored", "the member") ||
		wait_exit(r, kl, "the leader"))
	{
		return 1;
	}
	send_line(m, "exit 0\n");
	if (wait_exit(r, km, "the member"))
	{
		return 1;
	}
	tick(r, 'L');
	if (ev_wait(r, "term-sent") == NULL || ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no term-sent, group-empty and reaped events: %s", r->log);
	}
	finish(r);
	if (want_status(r, 128 + SIGTERM) || stderr_only_own(r))
	{
		return 1;
	}
	if (r->errlen != 0)
	{
		return fail(r, "a refused signal to a group whose members had exited within the bound was said: %s", r->errtxt);
	}
	return 0;
}

/*
 * a TERM pending at entry, before the supervisor watches for it: it is
 * forwarded. The leader may get it before its hello, so only the events
 * and the status are read.
 */
static int
c_pending_term(struct run *r)
{
	if (start(r, "pendterm", NULL, NULL, NULL))
	{
		return 1;
	}
	if (ev_wait(r, "spawned") == NULL)
	{
		return fail(r, "no spawned event");
	}
	/* the probe, or the end of the events when the forwarded TERM has already ended the run */
	(void)probe(r);
	if (at(r, "signal name=TERM") < 0 || at(r, "term-sent name=TERM") < 0)
	{
		return fail(r, "a TERM pending at entry was not forwarded (events: %s)", r->log);
	}
	finish(r);
	if (at(r, "group-empty") < 0 || at(r, "reaped status=143") < 0)
	{
		return fail(r, "events: %s", r->log);
	}
	return want_status(r, 128 + SIGTERM);
}

/* the merge gate's launch: SIGINT and SIGQUIT ignored at entry, the supervisor a background job of the caller */
static int
entry_ignored(struct run *r, int sig, const char *name)
{
	const char *opts[] = { "--timeout", "100", NULL };
	char want[64];
	struct chan *l;

	if (start(r, "intign", use_clock ? opts : NULL, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	if (!has(l, " dfl=111 mask=000 "))
	{
		return fail(r, "the command did not get INT at its default: %s", l->hello);
	}
	kill(l->ppid, sig);
	snprintf(want, sizeof(want), "ignored name=%s", name);
	if (ev_wait(r, "ignored") == NULL || at(r, want) < 0)
	{
		return fail(r, "%s ignored at entry was not seen as ignored: %s", name, r->log);
	}
	if (use_clock)
	{
		tick(r, 'D');
	}
	else
	{
		kill(l->ppid, SIGTERM);
	}
	if (ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "the supervisor did not stop the command: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_gone(r, l, "the leader"))
	{
		return 1;
	}
	if (ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, use_clock ? 124 : 128 + SIGTERM);
}

static int
c_int_ignored(struct run *r)
{
	return entry_ignored(r, SIGINT, "INT");
}

static int
c_quit_ignored(struct run *r)
{
	return entry_ignored(r, SIGQUIT, "QUIT");
}

/* the leader exits while a member lives: the member is stopped, and the leader reaped after group-empty */
static int
leader_first(struct run *r, const char *form)
{
	struct chan *l, *c;
	const char *a;
	long ge, rp;

	if (start(r, form, NULL, NULL, NULL) || (l = leader(r)) == NULL || (c = fork_fake(r, l, "child")) == NULL)
	{
		return 1;
	}
	send_line(l, "exit 5\n");
	if (ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no reaped line: the leader was reaped before its group was empty (events: %s)", r->log);
	}
	ge = at(r, "group-empty");
	rp = at(r, "reaped");
	if (ge < 0 || ge > rp)
	{
		return fail(r, "reaped came before group-empty: %s", r->log);
	}
	a = ask(c, "ping");
	if (a != NULL && strcmp(a, "alive") == 0)
	{
		return fail(r, "the leader was reaped while a member of its group was alive");
	}
	if (a == NULL || strcmp(a, "sig=TERM") != 0)
	{
		return fail(r, "the member said %s, want sig=TERM", a != NULL ? a : "nothing");
	}
	if (expect_gone(r, c, "the member"))
	{
		return 1;
	}
	finish(r);
	if (at(r, "exited status=5") < 0 || at(r, "term-sent name=TERM") < 0 || at(r, "reaped status=5") < 0)
	{
		return fail(r, "events: %s", r->log);
	}
	return want_status(r, 5);
}

static int
c_leader_first(struct run *r)
{
	return leader_first(r, "exec");
}

/* a member that moved into a session of its own is named and not signalled */
static int
c_escaped(struct run *r)
{
	struct chan *l, *c;
	const char *a;
	char want[64];
	long es;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL || (c = fork_fake(r, l, "child")) == NULL)
	{
		return 1;
	}
	if ((a = ask(c, "setsid")) == NULL || atoi(a + 4) != (int)c->pid)
	{
		return fail(r, "setsid answered %s", a != NULL ? a : "nothing");
	}
	if (!probe(r))
	{
		return fail(r, "no probe event: %s", r->log);
	}
	send_line(l, "exit 0\n");
	if (ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no reaped event: %s", r->log);
	}
	snprintf(want, sizeof(want), "escaped pid=%d", (int)c->pid);
	es = at(r, want);
	if (es < 0 || es > at(r, "group-empty"))
	{
		return fail(r, "the escaped member was not named before group-empty: %s", r->log);
	}
	if (at(r, "term-sent") >= 0)
	{
		return fail(r, "a stop was sent with no member left in the group: %s", r->log);
	}
	if ((a = ask(c, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the escaped member was signalled (it said %s)", a != NULL ? a : "nothing");
	}
	finish(r);
	return want_status(r, 0);
}

/*
 * more short-lived members than the watch table holds (the check also runs
 * every case against a build with 8 entries), then a member that the
 * leader's exit stops: the stop ends at that member's exit, at once, and
 * not at the grace
 */
static int
c_cap(struct run *r)
{
	struct chan *l, *b, *c;
	const char *a;
	int i, kq;

	if (start(r, "exec", NULL, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	for (i = 0; i < 12; i++)
	{
		/* the probe: the leader's fork has been handled, so the member is watched */
		if ((b = fork_fake(r, l, "brief")) == NULL || !probe(r))
		{
			return fail(r, "brief member %d: no hello or no probe (events: %s)", i, r->log);
		}
		send_line(b, "exit 0\n");
		if (expect_gone(r, b, "a brief member"))
		{
			return 1;
		}
		if ((a = ask(l, "wait")) == NULL || strncmp(a, "waited pid=", 11) != 0 || atoi(a + 11) != (int)b->pid)
		{
			return fail(r, "the leader's wait answered %s", a != NULL ? a : "nothing");
		}
	}
	if (!probe(r) || (c = fork_fake(r, l, "child")) == NULL || (kq = watch_exit(r, c->pid)) < 0 || !probe(r))
	{
		return fail(r, "no last member (events: %s)", r->log);
	}
	send_line(l, "exit 0\n");
	if (ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no term-sent event: %s", r->log);
	}
	if (expect_line(r, c, "sig=TERM", "the member") || expect_gone(r, c, "the member") ||
		wait_exit(r, kq, "the member"))
	{
		return 1;
	}
	/* its exit is posted: a supervisor that watches it has ended; the probe wakes nothing */
	if (probe(r) || at(r, "group-empty") < 0)
	{
		return fail(r, "the last member's exit woke nothing: the stop waits for the grace (events: %s)", r->log);
	}
	finish(r);
	if (at(r, "grace-end") >= 0 || at(r, "reaped status=0") < 0)
	{
		return fail(r, "events: %s", r->log);
	}
	return want_status(r, 0);
}

/*
 * a member whose TERM trap starts a background child and exits, between a
 * listing of the group and the count (the listing is held by the test
 * clock's H and L): the stop waits for that child, KILLs it after the
 * grace, and ends with nothing of the group left
 */
static int
c_term_trap(struct run *r)
{
	const char *opts[] = { "--timeout", "100", NULL };
	struct chan *l, *m, *c;
	const char *a;

	if (start(r, "exec", opts, NULL, NULL) || (l = leader(r)) == NULL || (m = fork_fake(r, l, "member")) == NULL)
	{
		return 1;
	}
	if ((a = ask(m, "ignore-term")) == NULL || strcmp(a, "ok") != 0)
	{
		return fail(r, "ignore-term answered %s", a != NULL ? a : "nothing");
	}
	tick(r, 'D');
	if (ev_wait(r, "term-sent") == NULL || ev_wait(r, "exited") == NULL)
	{
		return fail(r, "no term-sent and exited events: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_gone(r, l, "the leader") ||
		expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	/* the trap, while the supervisor holds a listing that has the member and not its child */
	tick(r, 'H');
	if (ev_wait(r, "held") == NULL)
	{
		return fail(r, "no held event: %s", r->log);
	}
	if ((c = fork_fake(r, m, "cleanup")) == NULL)
	{
		return 1;
	}
	send_line(m, "exit 0\n");
	if (expect_gone(r, m, "the member"))
	{
		return 1;
	}
	tick(r, 'L');
	if (!probe(r) || at(r, "group-empty") >= 0)
	{
		return fail(r, "group-empty came while the trap's child ran (events: %s)", r->log);
	}
	if ((a = ask(c, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the trap's child said %s, want alive", a != NULL ? a : "nothing");
	}
	tick(r, 'G');
	if (ev_wait(r, "kill-sent") == NULL)
	{
		return fail(r, "no kill-sent event: %s", r->log);
	}
	if (expect_gone(r, c, "the trap's child"))
	{
		return 1;
	}
	if (ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	if (want_status(r, 124))
	{
		return 1;
	}
	if (kill(-r->pgid, 0) == 0 || (errno != ESRCH && errno != EPERM))
	{
		return fail(r, "something of the group %d is left", (int)r->pgid);
	}
	return 0;
}

/* the table (8) full of escaped members, a member never watched, whose TERM trap starts a child and exits while a listing is held */
static int
c_untracked(struct run *r)
{
	const char *opts[] = { "--timeout", "100", NULL };
	struct chan *l, *f, *m, *c;
	const char *a;
	int i;

	if (start(r, "exec", opts, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	for (i = 0; i < 7; i++)
	{
		if ((f = fork_fake(r, l, "filler")) == NULL || ask(f, "setsid") == NULL || !probe(r))
		{
			return fail(r, "filler %d", i);
		}
	}
	if ((m = fork_fake(r, l, "member")) == NULL || (a = ask(m, "ignore-term")) == NULL || strcmp(a, "ok") != 0 || !probe(r))
	{
		return fail(r, "no member");
	}
	tick(r, 'D');
	if (ev_wait(r, "term-sent") == NULL || ev_wait(r, "exited") == NULL)
	{
		return fail(r, "no term-sent and exited: %s", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_gone(r, l, "the leader") || expect_line(r, m, "sig=TERM ignored", "the member"))
	{
		return 1;
	}
	tick(r, 'H');
	if (ev_wait(r, "held") == NULL)
	{
		return fail(r, "no held event: %s", r->log);
	}
	if ((c = fork_fake(r, m, "cleanup")) == NULL)
	{
		return 1;
	}
	send_line(m, "exit 0\n");
	if (expect_gone(r, m, "the member"))
	{
		return 1;
	}
	tick(r, 'L');
	if (!probe(r) || at(r, "group-empty") >= 0)
	{
		return fail(r, "group-empty came while the child of an unwatched member ran (events: %s)", r->log);
	}
	tick(r, 'G');
	if (ev_wait(r, "kill-sent") == NULL || expect_gone(r, c, "the child"))
	{
		return fail(r, "no kill-sent: %s", r->log);
	}
	/*
	 * nothing wakes a supervisor for a member it never watched, so the
	 * after-kill clock is ticked, but only when the killed child is no
	 * longer a zombie the count would still see (spun on, not slept on)
	 */
	for (i = 0; i < 100000000 && kill(c->pid, 0) == 0; i++)
	{
	}
	if (kill(c->pid, 0) == 0)
	{
		return fail(r, "the child %d was never reaped", (int)c->pid);
	}
	tick(r, 'A');
	if (ev_wait(r, "group-empty") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, 124);
}

static int
c_closed_std(struct run *r)
{
	const char *args[] = { "exit", "7", NULL };
	struct chan *l;

	if (start(r, "closed", NULL, NULL, args) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	if (!has(l, " std=111"))
	{
		return fail(r, "the closed standard descriptors are not open on /dev/null: %s", l->hello);
	}
	finish(r);
	if (at(r, "reaped status=7") < 0)
	{
		return fail(r, "events: %s", r->log);
	}
	return want_status(r, 7);
}

/* a group that cannot be emptied: a sandbox refuses every signal */
static int
c_stuck(struct run *r)
{
	const char *opts[] = { "--timeout", "100", "--name", "stuck-case", NULL };
	struct chan *l;
	const char *a;

	if (start(r, "sandbox", opts, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	tick(r, 'D');
	if (ev_wait(r, "term-sent") == NULL)
	{
		return fail(r, "no term-sent event: %s", r->log);
	}
	if ((a = ask(l, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the sandbox let the TERM through (the leader said %s)", a != NULL ? a : "nothing");
	}
	tick(r, 'G');
	if (ev_wait(r, "kill-sent") == NULL)
	{
		return fail(r, "no kill-sent event: %s", r->log);
	}
	if ((a = ask(l, "ping")) == NULL || strcmp(a, "alive") != 0)
	{
		return fail(r, "the sandbox let the KILL through (the leader said %s)", a != NULL ? a : "nothing");
	}
	tick(r, 'A');
	if (ev_wait(r, "group-left") == NULL)
	{
		return fail(r, "no group-left event: %s", r->log);
	}
	finish(r);
	if (want_status(r, 126))
	{
		return 1;
	}
	if (strstr(r->errtxt, "supervise: stuck-case: ") == NULL)
	{
		return fail(r, "the supervisor did not say the group is left");
	}
	return 0;
}

static int
c_stderr(struct run *r)
{
	const char *opts[] = { "--name", "stderr-case", NULL };
	const char *nl;

	if (start(r, "exec", opts, "/nonexistent/supervise-case", NULL))
	{
		return 1;
	}
	finish(r);
	if (want_status(r, 125))
	{
		return 1;
	}
	nl = strchr(r->errtxt, '\n');
	if (strncmp(r->errtxt, "supervise: stderr-case: ", 24) != 0 || nl == NULL || nl[1] != '\0')
	{
		return fail(r, "want one line from the supervisor, got: %s", r->errtxt);
	}
	return 0;
}

/* a command name with a newline: the supervisor's one line escapes it, so no other line is forged */
static int
c_stderr_escape(struct run *r)
{
	const char *opts[] = { "--name", "escape-case", NULL };

	if (start(r, "exec", opts, "/nonexistent/x\nforged: line", NULL))
	{
		return 1;
	}
	finish(r);
	if (want_status(r, 125))
	{
		return 1;
	}
	if (strchr(r->errtxt, '\n') != r->errtxt + r->errlen - 1 || strstr(r->errtxt, "x\\012forged: line") == NULL)
	{
		return fail(r, "want one line with the newline escaped as \\012, got: %s", r->errtxt);
	}
	return 0;
}

/* a second --events is refused, so no descriptor named by the first can reach the command */
static int
c_events_twice(struct run *r)
{
	const char *opts[] = { "--name", "events-case", "--events", "3", NULL };

	if (start(r, "exec", opts, NULL, NULL))
	{
		return 1;
	}
	finish(r);
	if (want_status(r, 125))
	{
		return 1;
	}
	if (at(r, "spawned") >= 0 || strstr(r->errtxt, "supervise: events-case: --events is given twice") == NULL)
	{
		return fail(r, "want no spawned event and a usage line, got: %s", r->errtxt);
	}
	return 0;
}

/*
 * the caller is KILLed while the command runs (TASK221 slice 3): the
 * supervisor sees its parent's exit, says so and stops the group as on a
 * TERM, so nothing of the group outlives the shell that started it
 */
static int
c_parent_gone(struct run *r)
{
	struct chan *l;
	int st = 0;

	if (start(r, "bg", NULL, NULL, NULL) || (l = leader(r)) == NULL)
	{
		return 1;
	}
	if (l->ppid == r->shell)
	{
		return fail(r, "the command's parent is the caller shell, not the supervisor");
	}
	kill(r->shell, SIGKILL);
	/* once the shell is reaped its exit is posted: the probe comes after it is handled */
	while (waitpid(r->shell, &st, 0) < 0 && errno == EINTR)
	{
	}
	r->shell = 0;
	/* the supervisor may have ended before the probe: its events say what it did */
	probe_or_end(r);
	/* each of the two for its own reason (review round 1, security N4) */
	if (at(r, "parent-gone") < 0)
	{
		return fail(r, "the caller's death was not seen (events: %s)", r->log);
	}
	if (at(r, "term-sent") < 0)
	{
		return fail(r, "the caller's death sent the group no TERM (events: %s)", r->log);
	}
	if (expect_line(r, l, "sig=TERM", "the leader") || expect_gone(r, l, "the leader"))
	{
		return 1;
	}
	if (!seen(r, "group-empty") || !seen(r, "reaped"))
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	if (!WIFSIGNALED(st) || WTERMSIG(st) != SIGKILL)
	{
		return fail(r, "the caller shell was not ended by the KILL");
	}
	if (kill(-r->pgid, 0) == 0 || (errno != ESRCH && errno != EPERM))
	{
		return fail(r, "something of the group %d is left", (int)r->pgid);
	}
	return 0;
}

/*
 * no_run: the supervisor, whose caller is gone, ran nothing: no spawned
 * event before its events closed (end of file), and its line <said> on
 * standard error. The supervisor is no child of the runner then, so its
 * status cannot be read: the line stands for it, since it is said only
 * with the status 125. The command (a fake told to exit 0) ends by itself
 * if it was run.
 */
static int
no_run(struct run *r, const char *said)
{
	if (ev_wait(r, "spawned") != NULL)
	{
		return fail(r, "a supervisor whose caller is gone ran its command (events: %s)", r->log);
	}
	finish(r);
	if (strstr(r->errtxt, said) == NULL)
	{
		return fail(r, "no line \"%s\" (125): %s", said, r->errtxt);
	}
	return 0;
}

/*
 * the caller is gone before the supervisor starts (review round 1:
 * security I1, correctness I1, spec I5): the shell that started its
 * subshell has exited and been reaped, so the subshell, and the supervisor
 * it execs, is re-parented (getppid() is 1). It runs nothing (125)
 */
static int
c_orphan(struct run *r)
{
	const char *args[] = { "exit", "0", NULL }, *a;
	int st;

	if (start(r, "orphan", NULL, NULL, args))
	{
		return 1;
	}
	while (waitpid(r->shell, &st, 0) < 0 && errno == EINTR)
	{
	}
	r->shell = 0;
	if ((a = ev_wait(r, "orphan")) == NULL)
	{
		return fail(r, "the shell did not say its subshell's pid");
	}
	note(r, (pid_t)atoi(a + strlen("orphan pid=")));
	tick(r, '\n');
	return no_run(r, ": the caller is gone already\n");
}

/*
 * the caller goes between the supervisor's read of its pid and the watch
 * (review round 1, correctness N1): the test build holds there
 * (SUPERVISE_TEST_PARENT_HOLD, a byte on the clock), the case KILLs the
 * caller and reaps it, then lets the supervisor go on. The watch is
 * refused, or getppid() is no longer the caller: it runs nothing (125)
 */
static int
c_parent_race(struct run *r)
{
	const char *args[] = { "exit", "0", NULL };
	int st;

	if (start(r, "bghold", NULL, NULL, args))
	{
		return 1;
	}
	if (ev_wait(r, "parent-hold") == NULL)
	{
		return fail(r, "no parent-hold event: the test build did not hold before the watch (events: %s)", r->log);
	}
	kill(r->shell, SIGKILL);
	while (waitpid(r->shell, &st, 0) < 0 && errno == EINTR)
	{
	}
	r->shell = 0;
	tick(r, 'W');
	return no_run(r, " is gone, or cannot be watched\n");
}

/* the same two cases with the supervisor already ended when the probe is sent */
static int
c_parent_gone_late(struct run *r)
{
	int rc;

	hold_probe = 1;
	rc = c_parent_gone(r);
	hold_probe = 0;
	return rc;
}

static int
c_signal_term_late(struct run *r)
{
	int rc;

	hold_probe = 1;
	rc = c_signal(r, SIGTERM, "TERM");
	hold_probe = 0;
	return rc;
}

/*
 * the leader's hello queued and the hello socket closed with it unread
 * (FIX240 review round 1, correctness I1), as a finish() that gives up on a
 * take() leaves it, or a runner that dies mid-case: the far end in flight
 * goes with the hello, and the fake's own copy keeps its channel from end
 * of file, so the fake must see the live pipe closed with the hello socket
 * (hel_close) and exit with 75 rather than wait for its answer for ever.
 * The hello is waited for as hello() waits, beside the events, so a
 * supervisor that ends with no hello sent (a command that never says one)
 * fails the case rather than leave it asleep on the hello socket (FIX240
 * review round 2, security I1).
 */
static int
c_hello_unread(struct run *r)
{
	struct pollfd pf[2];
	char b;
	ssize_t n;

	if (start(r, "exec", NULL, NULL, NULL))
	{
		return 1;
	}
	for (;;)
	{
		pf[0].fd = r->hel;
		pf[0].events = POLLIN;
		pf[1].fd = r->ev_eof ? -1 : r->ev;
		pf[1].events = POLLIN;
		if (poll(pf, 2, -1) < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			return fail(r, "poll: %s", strerror(errno));
		}
		if (pf[0].revents & POLLIN)
		{
			break;
		}
		if ((pf[1].revents & (POLLIN | POLLHUP)) && !ev_fill(r))
		{
			pf[0].fd = r->hel;
			if (poll(pf, 1, 0) != 1 || !(pf[0].revents & POLLIN))
			{
				return fail(r, "no hello came before the events ended");
			}
			break;
		}
	}
	/*
	 * the hello socket is readable too once every copy of its far end has
	 * closed with no hello sent, so look at what is queued without taking
	 * it: a hello left there keeps its far end in flight
	 */
	while ((n = recv(r->hel, &b, 1, MSG_PEEK | MSG_DONTWAIT)) < 0 && errno == EINTR)
	{
	}
	if (n <= 0)
	{
		return fail(r, "no hello came");
	}
	hel_close(r);
	finish(r);
	if (at(r, "reaped status=75") < 0)
	{
		return fail(r, "the fake did not exit 75 once its hello was dropped unread (events: %s)", r->log);
	}
	return want_status(r, 75);
}

/*
 * stop_now: the runner stops the leader, and the probe comes once the
 * supervisor has handled what the stop posted (FIX239)
 */
static int
stop_now(struct run *r, struct chan *l)
{
	if (stop_it(r, l))
	{
		return 1;
	}
	probe_or_end(r);
	if (at(r, "exited") >= 0 && at(r, "term-sent") < 0)
	{
		return fail(r, "a leader that was only stopped was said to have ended (events: %s)", r->log);
	}
	return 0;
}

/* stop_leader: a run started with opts, its leader stopped (stop_now). The leader, or NULL. */
static struct chan *
stop_leader(struct run *r, const char **opts)
{
	struct chan *l;

	if (start(r, "exec", opts, NULL, NULL) || (l = leader(r)) == NULL || stop_now(r, l))
	{
		return NULL;
	}
	return l;
}

/*
 * --stopped (FIX239): a leader that is stopped when the time (the clock's
 * Z) ends, as it was when the time began, is said, and its group stopped
 * as on a TERM; nothing is done before the time ends
 */
static int
c_stopped_end(struct run *r)
{
	const char *opts[] = { "--stopped", "100", NULL };
	struct chan *l = stop_leader(r, opts);
	const char *s;
	char want[64];

	if (l == NULL)
	{
		return 1;
	}
	/* one batch more: what the batch of the stop left to do at the next one is done by now */
	probe_or_end(r);
	if (at(r, "stopped") >= 0 || at(r, "term-sent") >= 0)
	{
		return fail(r, "a stopped leader was ended before the --stopped time (events: %s)", r->log);
	}
	tick(r, 'Z');
	probe_or_end(r);
	snprintf(want, sizeof(want), "stopped pid=%d sig=%d", (int)l->pid, SIGSTOP);
	if (at(r, want) < 0)
	{
		return fail(r, "a leader that stayed stopped was not said: no \"%s\" (events: %s)", want, r->log);
	}
	if (at(r, "term-sent name=TERM") < 0)
	{
		return fail(r, "a leader that stayed stopped: its group was sent no TERM (events: %s)", r->log);
	}
	/* the TERM is taken at the CONT: the leader says so, or is gone without a word */
	s = line(l);
	if (s != NULL && strcmp(s, "sig=TERM") != 0)
	{
		return fail(r, "the stopped leader said %s, want sig=TERM or nothing", s);
	}
	if (expect_gone(r, l, "the leader"))
	{
		return 1;
	}
	/* the last probe may have read them: a supervisor that was quick has ended by then */
	if (!seen(r, "group-empty") || !seen(r, "reaped"))
	{
		return fail(r, "no group-empty and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, 128 + SIGTERM);
}

/* --stopped: a leader that was continued before the time ends runs on, to its own status */
static int
c_stopped_continued(struct run *r)
{
	const char *opts[] = { "--stopped", "100", NULL };
	struct chan *l = stop_leader(r, opts);
	const char *s;

	if (l == NULL)
	{
		return 1;
	}
	kill(l->pid, SIGCONT);
	tick(r, 'Z');
	probe_or_end(r);
	if (at(r, "stopped") >= 0 || at(r, "term-sent") >= 0)
	{
		return fail(r, "a leader continued within the --stopped time was stopped (events: %s)", r->log);
	}
	s = ask(l, "ping");
	if (s == NULL || strcmp(s, "alive") != 0)
	{
		return fail(r, "the continued leader does not answer");
	}
	send_line(l, "exit 5\n");
	finish(r);
	return want_status(r, 5);
}

/*
 * --stopped: the time begins anew at a later stop. A leader that was
 * continued before the first time ended, and is stopped again after it, is
 * left alone until the second time ends, and then said and ended.
 */
static int
c_stopped_again(struct run *r)
{
	const char *opts[] = { "--stopped", "100", NULL };
	struct chan *l = stop_leader(r, opts);
	char want[64];

	if (l == NULL)
	{
		return 1;
	}
	kill(l->pid, SIGCONT);
	tick(r, 'Z');
	probe_or_end(r);
	if (stop_now(r, l))
	{
		return 1;
	}
	/* one batch more, as in c_stopped_end */
	probe_or_end(r);
	if (at(r, "stopped") >= 0 || at(r, "term-sent") >= 0)
	{
		return fail(r, "a leader that stopped again was ended before its --stopped time (events: %s)", r->log);
	}
	tick(r, 'Z');
	probe_or_end(r);
	snprintf(want, sizeof(want), "stopped pid=%d sig=%d", (int)l->pid, SIGSTOP);
	if (at(r, want) < 0)
	{
		return fail(r, "a leader that stopped again after a CONT was not said: no \"%s\" (events: %s)", want, r->log);
	}
	if (!seen(r, "reaped"))
	{
		return fail(r, "no reaped event: %s", r->log);
	}
	finish(r);
	return want_status(r, 128 + SIGTERM);
}

/* without --stopped a stopped leader is waited for: only the deadline ends it (124) */
static int
c_stopped_off(struct run *r)
{
	const char *opts[] = { "--timeout", "100", NULL };
	struct chan *l = stop_leader(r, opts);

	if (l == NULL)
	{
		return 1;
	}
	tick(r, 'Z');
	probe_or_end(r);
	if (at(r, "stopped") >= 0 || at(r, "term-sent") >= 0)
	{
		return fail(r, "a stopped leader was ended without --stopped (events: %s)", r->log);
	}
	tick(r, 'D');
	if (ev_wait(r, "deadline") == NULL || ev_wait(r, "reaped") == NULL)
	{
		return fail(r, "no deadline and reaped events: %s", r->log);
	}
	finish(r);
	return want_status(r, 124);
}

#define FIRST 2
static const struct
{
	const char *name;
	int (*fn)(struct run *);
	int clock;
	int both; /* 1: a case of the grant too (--grant); FIRST: the supervisor's alone, with hold_first */
} cases[] = {
	{ "exit0", c_exit0, 0, 0 },
	{ "exit3", c_exit3, 0, 0 },
	{ "chld-ignored", c_chld_ignored, 0, 0 },
	{ "deadline", c_deadline, 1, 0 },
	{ "term-ignored", c_term_ignored, 1, 0 },
	{ "signal-int", c_signal_int, 0, 1 },
	{ "signal-term", c_signal_term, 0, 1 },
	{ "signal-hup", c_signal_hup, 0, 1 },
	{ "signal-quit", c_signal_quit, 0, 1 },
	{ "signal-prof", c_signal_prof, 0, 0 },
	{ "stop-again", c_stop_again, 1, 0 },
	{ "eperm-member", c_eperm_member, 1, 1 },
	{ "kill-member", c_kill_member, 1, 1 },
	{ "kill-leader", c_kill_leader, 1, 1 },
	{ "leader-unread", c_leader_unread, 1, 1 },
	{ "fork-late", c_fork_late, 1, 1 },
	{ "stopped-member", c_stopped_member, 1, 1 },
	{ "unlisted", c_unlisted, 1, 1 },
	{ "unread", c_unread, 1, 1 },
	{ "term-race", c_term_race, 1, 0 },
	{ "eperm-live", c_eperm_live, 1, 0 },
	{ "eperm-exiting", c_eperm_exiting, 1, 0 },
	{ "pending-term", c_pending_term, 1, 0 },
	{ "int-ignored", c_int_ignored, 0, 0 },
	{ "quit-ignored", c_quit_ignored, 0, 0 },
	{ "leader-first", c_leader_first, 0, 0 },
	{ "escaped", c_escaped, 1, 0 },
	{ "cap", c_cap, 1, 0 },
	{ "term-trap", c_term_trap, 1, 0 },
	{ "untracked", c_untracked, 1, 0 },
	{ "closed-std", c_closed_std, 0, 0 },
	{ "stuck", c_stuck, 1, 0 },
	{ "stderr", c_stderr, 0, 0 },
	{ "stderr-escape", c_stderr_escape, 0, 0 },
	{ "events-twice", c_events_twice, 0, 0 },
	{ "parent-gone", c_parent_gone, 1, 0 },
	{ "parent-gone-late", c_parent_gone_late, 1, 0 },
	{ "signal-term-late", c_signal_term_late, 1, 0 },
	{ "orphan", c_orphan, 0, 0 },
	{ "parent-race", c_parent_race, 1, 0 },
	{ "hello-unread", c_hello_unread, 0, 0 },
	{ "stopped-end", c_stopped_end, 1, 0 },
	{ "stopped-continued", c_stopped_continued, 1, 0 },
	{ "stopped-again", c_stopped_again, 1, 0 },
	{ "stopped-off", c_stopped_off, 1, 0 },
	{ "stopped-end-first", c_stopped_end, 1, FIRST },
	{ "stopped-continued-first", c_stopped_continued, 1, FIRST },
	{ "stopped-again-first", c_stopped_again, 1, FIRST },
	{ "stopped-off-first", c_stopped_off, 1, FIRST },
};

static struct run now;

/* on_alarm: a case that waits for what never comes (only calls of the kernel) */
static void
on_alarm(int sig)
{
	(void)sig;
	(void)!write(1, "FAIL ", 5);
	(void)!write(1, cur, strlen(cur));
	(void)!write(1, ": not done within its bound\n", 28);
	(void)end_run(&now);
	_exit(1);
}

int
main(int argc, char **argv)
{
	int i, j, failed = 0, ran = 0;

	signal(SIGPIPE, SIG_IGN);
	signal(SIGALRM, on_alarm);
	if (argc > 2 && strcmp(argv[1], "--pids") == 0)
	{
		if ((pids_fd = open(argv[2], O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600)) < 0)
		{
			fprintf(stderr, "supervise_test: cannot write %s\n", argv[2]);
			return 2;
		}
		argc -= 2;
		argv += 2;
	}
	if (argc > 2 && strcmp(argv[1], "--bound") == 0)
	{
		bound = atoi(argv[2]);
		argc -= 2;
		argv += 2;
	}
	if (argc == 3 && strcmp(argv[1], "--left") == 0)
	{
		return left_over(argv[2]);
	}
	if (argc > 1 && strcmp(argv[1], "--no-clock") == 0)
	{
		use_clock = 0;
		argc--;
		argv++;
	}
	if (argc > 2 && strcmp(argv[1], "--grant") == 0)
	{
		grant_dir = argv[2];
		argc -= 2;
		argv += 2;
	}
	if (argc < 4)
	{
		fprintf(stderr, "usage: supervise_test [--pids FILE] [--bound S] [--no-clock] [--grant DIR] <supervise> <fake> <shell> [case...]\n"
			"       supervise_test [--bound S] --left FILE\n");
		return 2;
	}
	sv_bin = argv[1];
	fake_bin = argv[2];
	shell = argv[3];
	for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++)
	{
		struct run *r = &now;
		int bad, stay = 0;

		if (argc > 4)
		{
			for (j = 4; j < argc && strcmp(argv[j], cases[i].name) != 0; j++)
			{
			}
			if (j == argc)
			{
				continue;
			}
		}
		if (grant_dir != NULL && cases[i].both != 1)
		{
			continue;
		}
		if (cases[i].clock && !use_clock)
		{
			printf("skip %s (%s): needs the test clock\n", cases[i].name, shell);
			continue;
		}
		cur = cases[i].name;
		hold_first = cases[i].both == FIRST;
		alarm((unsigned)bound);
		bad = cases[i].fn(r);
		if (bad)
		{
			/* the program may never end by itself: what the case started is ended first, in a bound of its own */
			alarm(0);
			stay = end_run(r);
			alarm((unsigned)bound);
		}
		if (stay == 0)
		{
			finish(r);
		}
		alarm(0);
		bad |= stderr_only_own(r);
		ran++;
		if (bad)
		{
			printf("FAIL %s (%s): %s\n", cur, shell, r->why[0] != '\0' ? r->why : "no reason given");
			failed++;
			if (stay != 0)
			{
				printf("FAIL %s (%s): %d of its processes did not end\n", cur, shell, stay);
				return 1;
			}
		}
		else
		{
			printf("ok %s (%s)\n", cur, shell);
		}
		fflush(stdout);
	}
	if (ran == 0)
	{
		printf("FAIL no case ran\n");
		return 1;
	}
	return failed != 0;
}
