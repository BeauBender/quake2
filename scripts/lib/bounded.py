"""scripts/lib/bounded.py -- the bounded-run primitive for the Python scripts (FIX186; TASK225: a wrapper).

The one place in the Python under scripts/ that bounds a command. It runs the command under the
process supervisor, scripts/lib/supervise.c (built on first use by supervise.sh beside this file,
decision 0016): the supervisor starts it as the leader of a process group of its own, owns its reap,
and on the deadline, a TERM, INT or HUP it is sent, or the exit of this process sends TERM and CONT to
the group, KILL after the grace to what is left, and exits as timeout(1) does.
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

Result.how is "exit" (the command exited by itself), "signal" (a signal ended it; Result.signal is
its number) or "timeout" (the supervisor stopped it when its time ran out; the output is what it
wrote). A stop because of the caller's own signal is no Result: the exception goes on once the
supervisor has stopped the group. The supervisor's status 128+n is taken as the signal n, as
timeout(1)'s is; a command that exits 124 or above 128 by itself is told apart from neither.

What it does not reach: a process that moved itself into another group or session (setsid); the
supervisor names it (escaped) and never signals it. A pipe such a process holds open ends the read
AFTER_KILL seconds after the supervisor's exit."""

import locale
import os
import select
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
    supervisor has exited; stop() closes it."""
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
    """What run() gives: returncode, stdout, stderr, how ("exit", "signal" or "timeout"), signal."""

    def __init__(self, returncode, stdout, stderr, how):
        self.returncode, self.stdout, self.stderr, self.how = returncode, stdout, stderr, how
        self.signal = -returncode if how == "signal" else None


def _raise_exit(signum, frame):
    raise SystemExit(128 + signum)


def _collect(p):
    """The output of p's pipes (bytes, or None for one that is not a pipe), read until the supervisor
    exits (p.exit_fd at its end) and then for at most AFTER_KILL seconds, until each pipe's end."""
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
            if not data:
                fds.remove(fd)
                if fd == p.exit_fd:
                    end = time.monotonic() + AFTER_KILL
    return tuple(bytes(pipes[f.fileno()]) if f is not None else None for f in (p.stdout, p.stderr))


def run(cmd, timeout=None, grace=GRACE, **kw):
    """The command (Popen keywords as subprocess.run takes them, capture_output, text, encoding and
    errors included) under the supervisor, its output read, as a Result. On any exception meanwhile, a
    KeyboardInterrupt and a SystemExit included, the supervisor is stopped (stop) and the exception
    goes on. While it runs, a SIGTERM or SIGHUP whose handler is the default raises
    SystemExit(128 + the signal), so the caller's own signal stops the group too; a handler the caller
    set is left as it is."""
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
    if text:
        enc = encoding or locale.getpreferredencoding(False)
        out = tuple(None if o is None else o.decode(enc, errors or "strict").replace("\r\n", "\n").replace("\r", "\n")
                    for o in out)
    rc = p.returncode
    if rc == TIMEOUT_STATUS:
        return Result(rc, out[0], out[1], "timeout")
    if rc > 128 and rc - 128 < signal.NSIG:
        return Result(128 - rc, out[0], out[1], "signal")
    return Result(rc, out[0], out[1], "exit")
