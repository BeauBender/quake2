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
its number), "timeout" (the supervisor stopped it when its time ran out; the output is what it
wrote) or "untold" (the supervisor stopped it for no deadline and could not empty its group, its
status 126: the command may still run). A stop because of the caller's own signal is no Result: the
exception goes on once the supervisor has stopped the group. The supervisor's status is told from
the command's by its events, as bench_bounded_ours (scripts/bench/core/common.sh) tells them: 124
is the deadline's only with a "deadline" event, 125 is the supervisor's only with no "spawned" event
(the command did not start: OSError, FileNotFoundError when the program is not found, as Popen
raises it), and 126 is the supervisor's only with no "reaped" event. Any other status is the
command's own, read from "reaped status=": the command's own 124 or 126 is an exit, and its status
128+n the signal n (an exit of 128+n by itself is told apart from that by nothing).

What it does not reach: a process that moved itself into another group or session (setsid); the
supervisor names it (escaped) and never signals it. A pipe such a process holds open ends the read
AFTER_KILL seconds after the supervisor's exit."""

import errno
import locale
import os
import select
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
    """What run() gives: returncode, stdout, stderr, how ("exit", "signal", "timeout" or "untold"), signal."""

    def __init__(self, returncode, stdout, stderr, how):
        self.returncode, self.stdout, self.stderr, self.how = returncode, stdout, stderr, how
        self.signal = -returncode if how == "signal" else None


def _raise_exit(signum, frame):
    raise SystemExit(128 + signum)


def _collect(p):
    """The output of p's pipes (bytes, or None for one that is not a pipe), read until the supervisor
    exits (p.exit_fd at its end) and then for at most AFTER_KILL seconds, until each pipe's end, and
    the supervisor's events, a list of the words of each line."""
    pipes = {f.fileno(): bytearray() for f in (p.stdout, p.stderr) if f is not None}
    events = bytearray()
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
                events.extend(data)
            if not data:
                fds.remove(fd)
                if fd == p.exit_fd:
                    end = time.monotonic() + AFTER_KILL
    out = tuple(bytes(pipes[f.fileno()]) if f is not None else None for f in (p.stdout, p.stderr))
    return out, [line.split() for line in events.decode("ascii", "replace").splitlines()]


def _said(events, name):
    """The supervisor's events hold a line <name>."""
    return any(w[:1] == [name] for w in events)


def _status(events, name):
    """The status= of the supervisor's last <name> event, or None."""
    st = None
    for w in events:
        if w[:1] == [name]:
            for x in w[1:]:
                if x.startswith("status=") and x[7:].isdigit():
                    st = int(x[7:])
    return st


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


def _outcome(rc, events, cmd, kw):
    """(returncode, how) of the supervisor's status rc and its events (see the module's text)."""
    if rc == 125 and not _said(events, "spawned"):
        _not_started(cmd, kw)
    if rc == TIMEOUT_STATUS and _said(events, "deadline"):
        return rc, "timeout"
    if rc == 126 and not _said(events, "reaped"):
        return rc, "timeout" if _said(events, "deadline") else "untold"
    st = _status(events, "reaped")
    if st is not None:
        rc = st
    if rc > 128 and rc - 128 < signal.NSIG:
        return 128 - rc, "signal"
    return rc, "exit"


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
        out, events = _collect(p)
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
    rc, how = _outcome(p.returncode, events, cmd, kw)
    return Result(rc, out[0], out[1], how)
