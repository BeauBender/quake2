/*
 * tests/supervise/fake.c -- the command tests/supervise/supervise_test.c
 * runs under scripts/lib/supervise.c (TASK218).
 *
 *   fake [exit N]
 *
 * Each fake process, the leader and each one it forks, makes a private
 * channel (a socket pair) and sends its far end to the runner over the
 * datagram socket FAKE_HELLO_FD, with one line:
 *
 *   hello role=R pid=P ppid=Q pgid=G sid=S dfl=IHT mask=IHT std=012
 *
 * dfl and mask give, for INT, HUP and TERM, 1 when the signal was at its
 * default disposition and when it was blocked at entry; std gives 1 for
 * each standard descriptor that is open. Only this process holds its end
 * of the channel (close-on-exec, closed in each child), so the runner
 * reads end of file there once it has exited, and the process exits when
 * the runner closes its end. The runner answers each hello with one byte on
 * the channel once it holds the far end, and the fake keeps its own copy of
 * the far end until that byte comes (FIX240), or exits with 75 when the
 * runner closes the hello socket first: the runner closes the write end of
 * the live pipe, whose read end is FAKE_LIVE_FD, with it. "exit N" as arguments exits
 * at once after the hello is answered. Commands on the channel, one per
 * line, each answered by a line:
 *
 *   exit N        exits with status N (no answer)
 *   fork ROLE     forks a fake with that role; answers "forked pid=C"
 *   setsid        moves into a session of its own; answers "sid=S"
 *   ignore-term   TERM is reported and then ignored; answers "ok"
 *   ping          answers "alive"
 *   stop          stops itself with SIGSTOP; answers "continued" if it
 *                 runs on (FIX239)
 *   wait          reaps one child; answers "waited pid=C"
 *   wait-stop     waits until a child stops (WUNTRACED, the child left
 *                 unreaped); answers "child-stopped pid=C" (FIX275)
 *
 * INT, TERM and HUP each write "sig=NAME" on the channel ("sig=TERM
 * ignored" after ignore-term) and then end the process with that signal;
 * the handlers are set before the hello is sent, so a signal sent once the
 * hello is read is always reported. Built with -DFAKE_HOLD, each fake
 * holds just after its hello is answered until the runner writes to its
 * channel again or closes it (tests/check-supervise.sh runs every case so).
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int chan = -1;
static int hello_fd = -1;
static int live_fd = -1;
static volatile sig_atomic_t ignore_term;

static void
put(const char *s, size_t n)
{
	while (n > 0)
	{
		ssize_t w = write(chan, s, n);

		if (w < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			_exit(70);
		}
		s += w;
		n -= (size_t)w;
	}
}

static void
on_signal(int sig)
{
	if (sig == SIGTERM && ignore_term)
	{
		put("sig=TERM ignored\n", 17);
		return;
	}
	if (sig == SIGINT)
	{
		put("sig=INT\n", 8);
	}
	else if (sig == SIGHUP)
	{
		put("sig=HUP\n", 8);
	}
	else
	{
		put("sig=TERM\n", 9);
	}
	signal(sig, SIG_DFL);
	raise(sig);
}

static int
dfl(int sig)
{
	struct sigaction sa;

	return sigaction(sig, NULL, &sa) == 0 && sa.sa_handler == SIG_DFL;
}

/* arm: the channel is fd, and INT, HUP and TERM are reported on it */
static void
arm(int fd)
{
	struct sigaction sa;

	chan = fd;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
}

/*
 * tell: sends the hello and the far end sp[1] of the channel, and closes its
 * own copy of sp[1] only once the runner has answered the hello with its one
 * byte on the channel (FIX240), and exits with 75 when the runner closes the
 * hello socket (and the live pipe) before it answers. A far end held by nothing but the hello in
 * flight is one that macOS's collector of descriptors in flight (unp_gc)
 * takes as unreachable: a collection that lists it then, however late it
 * runs, flushes and shuts its receive buffer, so the lines this fake writes
 * later are dropped and the runner reads end of file. A -DFAKE_HOLD build
 * then holds, until the runner writes on the channel sp[0] again or closes
 * it, the step that follows the hello: a signal that comes in the hold
 * finds the fake as it is just after its hello, however fast the host runs.
 */
static void
tell(struct msghdr *mh, const int *sp)
{
	struct pollfd pf[2];
	char a;
	ssize_t n;

	while (sendmsg(hello_fd, mh, 0) < 0)
	{
		if (errno != EINTR)
		{
			_exit(72);
		}
	}
	/*
	 * the answer, or the hello socket closed (review round 1, I1): a hello
	 * in flight then went with the socket, its copy of the far end too, and
	 * this fake's own copy keeps its channel from end of file, so waiting
	 * on the channel alone would wait for ever. The runner closes the live
	 * pipe's write end with the hello socket and never writes on it, so its
	 * read end is readable only once the runner has closed the hello socket
	 * or exited. (A poll asleep on the datagram hello socket itself is not
	 * woken when its peer closes: the error is set without a wakeup.)
	 */
	pf[0].fd = sp[0];
	pf[0].events = POLLIN;
	pf[1].fd = live_fd;
	pf[1].events = POLLIN;
	for (;;)
	{
		if (poll(pf, 2, -1) < 0)
		{
			if (errno == EINTR)
			{
				continue;
			}
			_exit(74);
		}
		if (pf[0].revents & (POLLIN | POLLHUP | POLLERR))
		{
			break;
		}
		if (pf[1].revents & POLLNVAL)
		{
			/* a live pipe that is not open: fail rather than spin */
			_exit(74);
		}
		if (pf[1].revents & (POLLIN | POLLHUP | POLLERR))
		{
			/*
			 * the runner writes its answer before it closes the live
			 * pipe, so an answer sent at all is on the channel by now;
			 * a poll that looked at the channel just before it came
			 * looks again
			 */
			if (poll(pf, 1, 0) == 1)
			{
				break;
			}
			_exit(75);
		}
	}
	while ((n = read(sp[0], &a, 1)) < 0 && errno == EINTR)
	{
	}
	if (n != 1)
	{
		_exit(74);
	}
	close(sp[1]);
#ifdef FAKE_HOLD
	{
		char c;

		while (recv(sp[0], &c, 1, MSG_PEEK) < 0 && errno == EINTR)
		{
		}
	}
#endif
}

static void
hello(const char *role)
{
	char text[256], cbuf[CMSG_SPACE(sizeof(int))];
	struct msghdr mh;
	struct iovec iov;
	struct cmsghdr *cm;
	sigset_t mask;
	int sp[2], n;

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) < 0 || fcntl(sp[0], F_SETFD, FD_CLOEXEC) < 0)
	{
		_exit(71);
	}
	sigprocmask(SIG_SETMASK, NULL, &mask);
	n = snprintf(text, sizeof(text), "hello role=%s pid=%d ppid=%d pgid=%d sid=%d dfl=%d%d%d mask=%d%d%d std=%d%d%d",
		role, (int)getpid(), (int)getppid(), (int)getpgrp(), (int)getsid(0),
		dfl(SIGINT), dfl(SIGHUP), dfl(SIGTERM),
		sigismember(&mask, SIGINT), sigismember(&mask, SIGHUP), sigismember(&mask, SIGTERM),
		fcntl(0, F_GETFD) >= 0, fcntl(1, F_GETFD) >= 0, fcntl(2, F_GETFD) >= 0);
	memset(&mh, 0, sizeof(mh));
	memset(cbuf, 0, sizeof(cbuf));
	iov.iov_base = text;
	iov.iov_len = (size_t)n;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &sp[1], sizeof(int));
	/*
	 * the handlers and the channel before the hello (FIX225): a runner
	 * that has the hello may signal at once, and a signal in between would
	 * end the fake at its default, or at put's _exit with no channel, with
	 * nothing said
	 */
	arm(sp[0]);
	tell(&mh, sp);
}

/* one command line from the channel; end of file ends the process */
static void
command(char *line, size_t size)
{
	size_t n = 0;

	for (;;)
	{
		char c;
		ssize_t r = read(chan, &c, 1);

		if (r < 0 && errno == EINTR)
		{
			continue;
		}
		if (r <= 0)
		{
			_exit(0);
		}
		if (c == '\n')
		{
			break;
		}
		if (n + 1 < size)
		{
			line[n++] = c;
		}
	}
	line[n] = '\0';
}

int
main(int argc, char **argv)
{
	char line[128], out[64];
	const char *env = getenv("FAKE_HELLO_FD");

	if (env == NULL)
	{
		return 73;
	}
	hello_fd = atoi(env);
	env = getenv("FAKE_LIVE_FD");
	live_fd = env != NULL ? atoi(env) : -1;
	hello("leader");
	if (argc == 3 && strcmp(argv[1], "exit") == 0)
	{
		_exit(atoi(argv[2]));
	}
	for (;;)
	{
		command(line, sizeof(line));
		if (strncmp(line, "exit ", 5) == 0)
		{
			_exit(atoi(line + 5));
		}
		else if (strncmp(line, "fork ", 5) == 0)
		{
			pid_t c = fork();

			if (c == 0)
			{
				close(chan);
				chan = -1;
				hello(line + 5);
				continue;
			}
			snprintf(out, sizeof(out), "forked pid=%d\n", (int)c);
			put(out, strlen(out));
		}
		else if (strcmp(line, "setsid") == 0)
		{
			snprintf(out, sizeof(out), "sid=%d\n", (int)setsid());
			put(out, strlen(out));
		}
		else if (strcmp(line, "ignore-term") == 0)
		{
			ignore_term = 1;
			put("ok\n", 3);
		}
		else if (strcmp(line, "ping") == 0)
		{
			put("alive\n", 6);
		}
		else if (strcmp(line, "stop") == 0)
		{
			kill(getpid(), SIGSTOP);
			put("continued\n", 10);
		}
		else if (strcmp(line, "wait-stop") == 0)
		{
			pid_t w;
			int st = 0;

			while ((w = waitpid(-1, &st, WUNTRACED)) < 0 && errno == EINTR)
			{
			}
			snprintf(out, sizeof(out), "child-stopped pid=%d%s\n", (int)w, w > 0 && WIFSTOPPED(st) ? "" : " not-stopped");
			put(out, strlen(out));
		}
		else if (strcmp(line, "wait") == 0)
		{
			pid_t w;

			while ((w = waitpid(-1, NULL, 0)) < 0 && errno == EINTR)
			{
			}
			snprintf(out, sizeof(out), "waited pid=%d\n", (int)w);
			put(out, strlen(out));
		}
		else
		{
			put("unknown\n", 8);
		}
	}
}
