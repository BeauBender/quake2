"""scripts/lib/outpath.py -- the one output-path refusal of the report tools (TASK289).

Imported, with scripts/lib on sys.path, by scripts/metalfx-report/mfx.py, scripts/upscale-report/report.py
and scripts/pins/rtvar.py. Standard library only (python3 -I), plus the bounded-run primitive beside it.

  git_env()         the environment for a git run: no GIT_* variable, no user or system config
  check_out_path()  the physical output path, or Refuse: a relative path, a symbolic link on the way and
                    a place inside a git work tree are refused
  sh_group()        a command in a process group of its own, stopped whole on any way out

Moved unchanged from scripts/metalfx-report/mfx.py. LOCK_HELD is set by the caller that runs under its own
hold of the host lock (mfx.py lock_self); it changes the grace sh_group gives a stopped command.
"""
import os
import re
import stat
import subprocess

import bounded  # the bounded-run primitive (FIX186), beside this file in scripts/lib


class Refuse(Exception):
    """A guard refused; the message says what it bounds."""


def git_env():
    """The environment for a git run: no GIT_* variable, no user or system config."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env["GIT_CONFIG_GLOBAL"] = os.devnull
    env["GIT_CONFIG_SYSTEM"] = os.devnull
    env["GIT_CONFIG_NOSYSTEM"] = "1"
    return env


def _git_says_inside(path):
    """True when git reports path inside a work tree. Run with no git environment
    and no user or system config, so the caller's GIT_DIR and the like cannot
    change the answer. A git that cannot run is an error, never 'outside'."""
    env = git_env()
    try:
        p = subprocess.run(["git", "-C", path, "rev-parse", "--is-inside-work-tree"], env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    except OSError as e:
        raise Refuse("git cannot run (%s): the output path cannot be checked" % e)
    out = p.stdout.strip()
    if p.returncode == 0:
        return out == "true"
    if "not a git repository" in p.stderr:
        return False
    raise Refuse("git failed (%s): the output path cannot be checked" % p.stderr.strip()[:200])


def check_out_path(path, file=False):
    """The physical output path, or Refuse. Refused: a relative path, a symbolic link at any
    component (so the path is already physical), a component that exists and is not a directory,
    a place inside a git work tree (a .git entry at it or any ancestor, or git saying so), and
    a directory that cannot be written."""
    if not path or "\0" in path or not os.path.isabs(path):
        raise Refuse("the output path must be absolute: %r" % path)
    parts = [p for p in path.split("/") if p not in ("", ".")]
    if ".." in parts:
        raise Refuse("the output path must not contain '..'")
    cur = "/"
    deepest = "/"  # the deepest component that exists
    for i, part in enumerate(parts):
        cur = os.path.join(cur, part)
        try:
            st = os.lstat(cur)
        except FileNotFoundError:
            break
        except OSError as e:
            raise Refuse("cannot inspect %s: %s" % (cur, e))
        if stat.S_ISLNK(st.st_mode):
            raise Refuse("%s is a symbolic link: the output path must be physical, with no link on the way" % cur)
        if file and i == len(parts) - 1 and stat.S_ISREG(st.st_mode):
            break  # an earlier report of the same name, to be replaced
        if not stat.S_ISDIR(st.st_mode):
            raise Refuse("%s exists and is not a directory" % cur)
        deepest = cur
    # a git work tree: a .git at any level from the deepest existing directory up
    d = deepest
    while True:
        if os.path.lexists(os.path.join(d, ".git")):
            raise Refuse("%s is inside a git work tree (it holds .git): the report holds frames of the owner's game data and stays out of every repository" % path)
        up = os.path.dirname(d)
        if up == d:
            break
        d = up
    if _git_says_inside(deepest):
        raise Refuse("%s is inside a git work tree: the report stays out of every repository" % path)
    if not os.access(deepest, os.W_OK | os.X_OK):
        raise Refuse("%s is not writable" % deepest)
    return "/" + "/".join(parts)


LOCK_HELD = False  # set by lock_self when this process runs under its own hold of the host lock


def lock_stop_wait(env=None):
    """The seconds sh_group gives a stopped command between TERM and KILL, from BENCH_STOP_GRACE as the
    host lock reads it (whole seconds, no leading zero, at most 9 digits, default 10; one that is not counts as the default: bench.sh
    refuses it and runs nothing). Under this run's own hold (LOCK_HELD) pins.sh passes straight through
    and is the command itself, and this run is the command of the lock shell, which stops it with TERM
    and KILLs it after the lock's grace (scripts/bench/core/lock.sh, bench_lock_grace: twice
    BENCH_STOP_GRACE, and at least BENCH_STOP_GRACE + 5): the wait is BENCH_STOP_GRACE, the grace of a
    stopper nested in the lock, so that this run's KILL of pins.sh lands first and nothing outlives the
    lock. Otherwise pins.sh may be the lock shell of a hold of its own: the wait is that lock's grace,
    plus 5 s for the lock shell to reap its command and free the lock."""
    g = (os.environ if env is None else env).get("BENCH_STOP_GRACE", "")
    g = int(g) if re.match(r"(0|[1-9][0-9]{0,8})\Z", g) else 10
    if LOCK_HELD:
        return g
    return max(2 * g, g + 5) + 5


def sh_group(cmd, cwd=None, env=None, timeout=None):
    """Like sh(), with the command in a process group of its own (bounded.run), which is stopped
    (bounded.stop) on any way out: a SIGTERM/SIGHUP (SystemExit from the handler), Ctrl-C or the
    timeout, which then raises subprocess.TimeoutExpired once the group is stopped. TERM to the group
    first, KILL to what is left only after lock_stop_wait; the process supervisor carries the stop out
    by itself, so a second SIGINT, SIGTERM or SIGHUP meanwhile can end this process's wait for it but
    not cut the stop short. Under this run's own hold of the host lock, scripts/pins.sh passes
    straight through and is the command itself. Without it, pins.sh runs itself under the lock
    (scripts/bench/bench.sh lock run), so the command's pid is the lock shell, and the run under it,
    the engine included, is in a process group of the lock's own, which only the lock shell's TERM trap
    stops before it frees the lock: a KILL first would end the lock shell alone and leave that run
    going, the lock held. So a command that starts the engine (scripts/pins.sh) leaves nothing
    running."""
    r = bounded.run(cmd, timeout=timeout, grace=lock_stop_wait(env), cwd=cwd, env=env, stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT, universal_newlines=True)
    if r.how == "timeout":
        raise subprocess.TimeoutExpired(cmd, timeout, output=r.stdout)
    return r.returncode, r.stdout
