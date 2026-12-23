"""scripts/lib/bounded.py -- the bounded-run primitive for the Python scripts (FIX186; TASK225: a wrapper).

The one place in the Python under scripts/ that bounds a command. It runs the command under the
process supervisor, scripts/lib/supervise.c (built on first use by supervise.sh beside this file,
decision 0016): the supervisor starts it as the leader of a process group of its own, owns its reap,
and on the deadline, a TERM, INT, HUP or QUIT it is sent, or the exit of this process sends TERM (or
that signal) and CONT to the group, KILL after the grace to what is left, and exits as timeout(1) does.
tests/check-bounded-run.sh refuses a KILL and a subprocess call with a timeout= anywhere else in
scripts/, and its disposition probe (pyprobe) runs this file. Standard library only; Python 3.9 (the
macOS python3).

  spawn(cmd, grace=GRACE, timeout=None, **popen_kw) -> Popen
                                    the supervisor on the command, as a Popen; its exit_fd attribute is
                                    the read end of the supervisor's event pipe, at its end of file once
                                    the supervisor has exited (select on it, with the command's output)
  stop(p)                           TERM to the supervisor, which stops the group, and the wait for it
  run(cmd, timeout=None, grace=GRACE, **popen_kw) -> Result
                                    subprocess.run's shape: spawn, the output read until the supervisor
                                    exits and then for at most AFTER_KILL seconds more, and on any
                                    exception (a Ctrl-C, a SIGTERM or SIGHUP) stop()
  result(p) -> Result               the same answer for a caller that reads a spawn() itself: it has read
                                    p.exit_fd to its end into p.events, and waited for p

Result.how is "exit" (the command exited by itself), "signal" (a signal ended it; Result.signal is
its number) or "timeout" (the supervisor stopped it when its time ran out; the output is what it
wrote). A command that may still run is no Result: run() and result() raise Untold, a SystemExit, so
that a caller which does not know it ends there, with the command and its process group named, and
starts no next run beside it. A stop because of the caller's own signal is no Result either: the
exception goes on once the supervisor has stopped the group.

The supervisor's status is told from the command's by its events, with the rule of bench_bounded_ours
and bench_bounded_lost (scripts/bench/core/common.sh); one table in tests/check-bounded-run.sh holds
both sides to it (FIX440). A supervisor that a signal n ended has the status 128+n, as in a shell. In
this order:
  125 with no "spawned" event   the command did not start: OSError, FileNotFoundError when the program
                                is not found, as Popen raises it
  124 with a "deadline" event   "timeout"
  no "reaped" event, and a "spawned" one or a status of 126 or 127
                                "untold": the supervisor could not empty the group, at the deadline too,
                                or it was KILLed or died after the start and nothing watches the command
  any other status              the command's own: 128+n is the signal n (an exit of 128+n by itself is
                                told apart from that by nothing), and its own 124, 125 or 126 an exit
Popen gives 0 for a status that it could not read, as in a process that ignores SIGCHLD. So for a 0 the
status is first told from the events: 125 with no "spawned" event, 124 with "deadline" and "reaped",
else the one of "reaped".
So a supervisor KILLed before its "spawned" event reads as a command that signal ended: nothing was
started, but for the moment between the start and that event, which neither side can see.

What it does not reach: a process that moved itself into another group or session (setsid); the
supervisor names it (escaped) and never signals it. A pipe such a process holds open ends the read
AFTER_KILL seconds after the supervisor's exit."""

import errno
import locale
import os
import select
import shlex
import shutil
import signal
import subprocess
import time

GRACE = 10       # seconds between TERM and KILL, as BENCH_STOP_GRACE's default
AFTER_KILL = 2   # seconds for the group to go after the KILL, and for the output after the supervisor's exit
TIMEOUT_STATUS = 124  # the supervisor's status when the deadline stopped the command
HERE = os.path.dirname(os.path.abspath(__file__))
_SV = []


def supervisor():
    """The supervisor's path: sv_path of supervise.sh beside this file, which builds it on first use."""
    if not _SV:
        # no bound of its own: the first-use build (cc, in sv_path) waits as long as it does for the
        # shell callers of sv_path
        r = subprocess.run(["/bin/sh", "-c", '. "$1/supervise.sh" && SV_SRC_DIR=$1 && sv_path', "sh", HERE],
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, universal_newlines=True)
        path = r.stdout.strip()
        if r.returncode != 0 or not path.startswith("/"):
            raise OSError("cannot find the process supervisor (scripts/lib/supervise.sh, status %d)" % r.returncode)
        _SV.append(path)
    return _SV[0]


def _secs(t):
    """Seconds as the supervisor reads them: N or N.fff."""
    if t is None or t < 0:
        raise ValueError("a time is a number of seconds, 0 or more: %r" % (t,))
    return ("%.3f" % t).rstrip("0").rstrip(".")


def spawn(cmd, grace=GRACE, timeout=None, **kw):
    """Popen of the supervisor on cmd (Popen keywords as Popen takes them), with --grace <grace>, and
    --timeout <timeout> when given. The command starts in a process group of its own; the supervisor
    stays in this process's. p.exit_fd reads the supervisor's events, and its end of file says the
    supervisor has exited; stop() closes it. Who reads it adds what it reads to p.events, for result()."""
    kw.pop("start_new_session", None)
    pass_fds = tuple(kw.pop("pass_fds", ()))
    a = [supervisor(), "--grace", _secs(grace), "--after-kill", _secs(AFTER_KILL)]
    if timeout is not None:
        a += ["--timeout", _secs(timeout)]
    r, w = os.pipe()
    try:
        p = subprocess.Popen(a + ["--events", str(w), "--"] + list(cmd), pass_fds=pass_fds + (w,), **kw)
    except BaseException:
        os.close(r)
        raise
    finally:
        os.close(w)
    p.exit_fd = r
    p.events, p.cmd, p.kw = bytearray(), list(cmd), kw
    return p


def stop(p):
    """TERM to the supervisor while it runs (it stops the command's group: TERM and CONT, KILL after
    the grace), and the wait for its exit, which it bounds itself."""
    try:
        p.send_signal(signal.SIGTERM)
        p.wait()
    finally:
        _close_exit(p)


def _close_exit(p):
    fd = getattr(p, "exit_fd", -1)
    if fd >= 0:
        p.exit_fd = -1
        os.close(fd)


class Result:
    """What run() gives: returncode, stdout, stderr, how ("exit", "signal", "timeout", or "untold" in an
    Untold), signal, and pgid, the command's process group as the supervisor named it, or None."""

    def __init__(self, returncode, stdout, stderr, how, pgid=None):
        self.returncode, self.stdout, self.stderr, self.how = returncode, stdout, stderr, how
        self.signal = -returncode if how == "signal" else None
        self.pgid = pgid


class Untold(SystemExit):
    """The command's end is not known: it may still run, with nothing to stop it. A SystemExit, which no
    handler of a failed run takes (except Exception, OSError, RuntimeError): uncaught, it ends the
    program with status 1 and its message on standard error. result is the Result, its output not decoded."""

    def __init__(self, result, cmd):
        super().__init__("stopped here: a command may still run, %s: %s (its process supervisor ended with status %d)" % (
            "process group %d" % result.pgid if result.pgid else "its process group not named",
            shlex.join(os.fsdecode(a) for a in cmd), result.returncode))
        self.result = result


def _raise_exit(signum, frame):
    raise SystemExit(128 + signum)


def _collect(p):
    """The output of p's pipes (bytes, or None for one that is not a pipe), read until the supervisor
    exits (p.exit_fd at its end) and then for at most AFTER_KILL seconds, until each pipe's end; the
    supervisor's events go to p.events."""
    pipes = {f.fileno(): bytearray() for f in (p.stdout, p.stderr) if f is not None}
    fds = list(pipes) + [p.exit_fd]
    end = None
    while fds:
        left = None if end is None else end - time.monotonic()
        if left is not None and left <= 0:
            break
        for fd in select.select(fds, [], [], left)[0]:
            data = os.read(fd, 65536)
            if fd in pipes:
                pipes[fd].extend(data)
            else:
                p.events.extend(data)
            if not data:
                fds.remove(fd)
                if fd == p.exit_fd:
                    end = time.monotonic() + AFTER_KILL
    return tuple(bytes(pipes[f.fileno()]) if f is not None else None for f in (p.stdout, p.stderr))


def _said(events, name):
    """The supervisor's events hold a line <name>."""
    return any(w[:1] == [name] for w in events)


def _group(events):
    """The pgid= of the supervisor's last "spawned" event, or None when it names none that can be a
    command's group (bench_bounded_untold's rule: digits, no leading zero, not 1)."""
    g = ""
    for w in events:
        if w[:1] == ["spawned"]:
            g = ([x[5:] for x in w[1:] if x.startswith("pgid=")] or [g])[-1]
    return int(g) if g.isdigit() and g[0] != "0" and g != "1" else None


def _not_started(cmd, kw):
    """The supervisor's 125 before a spawn: the OSError Popen raises for a command that cannot start,
    FileNotFoundError when the program is not found as posix_spawnp looks for it (the reason the
    supervisor gives is on the command's standard error)."""
    prog = os.fsdecode(cmd[0])
    if os.sep in prog:
        found = os.path.exists(os.path.join(os.fsdecode(kw.get("cwd") or "."), prog))
    else:
        env = kw.get("env")
        found = shutil.which(prog, os.F_OK, (os.environ if env is None else env).get("PATH", os.defpath)) is not None
    if not found:
        raise FileNotFoundError(errno.ENOENT, os.strerror(errno.ENOENT), prog)
    raise OSError("the process supervisor could not run %s (status 125)" % prog)


def _lost_status(events):
    """The supervisor's status by its events alone; 0 when they do not tell it."""
    if not _said(events, "spawned"):
        return 125
    st = [int(x[7:]) for w in events if w[:1] == ["reaped"] for x in w if x[:7] == "status=" and x[7:].isdigit()]
    if st and _said(events, "deadline"):
        return TIMEOUT_STATUS
    return st[-1] if st else 0


def _outcome(rc, events, cmd, kw):
    """(returncode, how) of the supervisor's status rc (Popen's) and its events: the module's rule."""
    if rc == 0:  # or a status that Popen could not read
        rc = _lost_status(events)
    st = 128 - rc if rc < 0 else rc
    if st == 125 and not _said(events, "spawned"):
        _not_started(cmd, kw)
    if st == TIMEOUT_STATUS and _said(events, "deadline"):
        return rc, "timeout"
    if not _said(events, "reaped") and (_said(events, "spawned") or st in (126, 127)):
        return rc, "untold"
    if st > 128 and st - 128 < signal.NSIG:
        return 128 - st, "signal"
    return rc, "exit"


def result(p, stdout=None, stderr=None):
    """The Result of a spawn() that has ended, its events in p.events; Untold when the command may still run."""
    events = [line.split() for line in p.events.decode("ascii", "replace").splitlines()]
    rc, how = _outcome(p.returncode, events, p.cmd, p.kw)
    r = Result(rc, stdout, stderr, how, _group(events))
    if how == "untold":
        raise Untold(r, p.cmd)
    return r


def run(cmd, timeout=None, grace=GRACE, **kw):
    """The command (Popen keywords as subprocess.run takes them, capture_output, text, encoding and
    errors included) under the supervisor, its output read, as a Result. On any exception meanwhile, a
    KeyboardInterrupt and a SystemExit included, the supervisor is stopped (stop) and the exception
    goes on. While it runs, a SIGTERM or SIGHUP whose handler is the default raises
    SystemExit(128 + the signal), so the caller's own signal stops the group too; a handler the caller
    set is left as it is. A command that may still run raises Untold."""
    if kw.pop("capture_output", False):
        kw["stdout"] = kw["stderr"] = subprocess.PIPE
    text, newlines = kw.pop("text", None), kw.pop("universal_newlines", None)
    encoding, errors = kw.pop("encoding", None), kw.pop("errors", None)
    text = bool(text or newlines or encoding or errors)
    old = {}
    for s in (signal.SIGTERM, signal.SIGHUP):
        try:
            if signal.getsignal(s) == signal.SIG_DFL:
                old[s] = signal.signal(s, _raise_exit)
        except ValueError:  # not the main thread: the caller's signals are its own
            pass
    p = None
    try:
        p = spawn(cmd, grace, timeout, **kw)
        out = _collect(p)
        p.wait()
        _close_exit(p)
    except BaseException:
        if p is not None:
            stop(p)
        raise
    finally:
        for f in (p.stdout, p.stderr) if p is not None else ():
            if f is not None:
                f.close()
        for s, h in old.items():
            signal.signal(s, h)
    r = result(p, *out)  # before the decoding, whose failure must not hide an untold command
    if text:
        enc = encoding or locale.getpreferredencoding(False)
        r.stdout, r.stderr = (None if o is None else o.decode(enc, errors or "strict").replace("\r\n", "\n").replace("\r", "\n")
                              for o in out)
    return r
