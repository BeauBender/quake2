#!/usr/bin/env python3
"""scripts/md5-starts.py -- real starts of the game beside a copy of the re-release (TASK422).

  md5-starts.py starts --take-screen ENGINE OUT    which starts copy its models, and what they leave
  md5-starts.py times  --take-screen ENGINE OUT    whether a later start takes longer beside it than without

Each opens a window of the game again and again, for five minutes at the most, and holds the bench
lock for the display: nobody may use the Mac meanwhile. --take-screen says that they know.

ENGINE is the directory of a built game, release/ after make. OUT is an absolute path, new and
outside every git work tree, where the game would copy nothing. Each player gets a home directory of
their own in it, so nothing of yours is read or written, and it keeps the log of each start and the
pictures, 300 MB in all. It is yours to delete.
PINS_BASEDIR names the directory that holds baseq2/ and rerelease/, the game data.

starts: a table of the starts, each with what it has to leave: the files below models/ in the write
directory, and r_md5 and cl_md5_given as the game saved them. A level is loaded and a picture taken,
but in the first one, which nobody touches: its demo is the first level that a player sees.
times: one player who has the models. A: the game folder has the re-release, so the start looks for
its files. B: it has not, so the start is that of a player without it. Two starts to warm up, then 20
pairs, the first of a pair changing. Each start ends by itself. The table is for reading: no limit is
checked.

Exit status: 0 each start was as it has to be; 1 one was not; 2 a usage error; else bench.sh's.
Python 3.9 (the macOS python3), standard library only."""

import os
import re
import statistics
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts", "lib"))
import bounded  # noqa: E402  (scripts/lib: the bounded-run primitive, FIX186)
import outpath  # noqa: E402  (scripts/lib: check_out_path, TASK289)

WRITE = "Library/Application Support/Portmanbeau/baseq2"
FILES = 614  # of the re-release's pak, below models/
CFG = ('alias w1 "wait;wait;wait;wait;wait;wait;wait;wait;wait;wait"\n'
       'alias w2 "w1;w1;w1;w1;w1;w1;w1;w1;w1;w1"\n'
       "map base1;w2;screenshot;w1;quit\n")
VIEW = ["+exec", "t422.cfg"]


def die(text, status=1):
    print("md5-starts: " + text, file=sys.stderr)
    sys.exit(status)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def start(engine, out, home, data, seconds, args):
    """One start of the player at home: its text, whether it ended by itself, and the milliseconds."""
    env = {"PATH": os.environ["PATH"], "HOME": home, "CFFIXED_USER_HOME": home, "SDL_AUDIO_DRIVER": "dummy"}
    cmd = [os.path.join(engine, "quake2"), "-datadir", data, "+set", "vid_fullscreen", "0", "+set", "r_mode", "4",
           "+set", "s_initsound", "0"] + args
    began = time.monotonic()
    done = bounded.run(cmd, timeout=seconds, env=env, cwd=out, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, universal_newlines=True, errors="replace")
    return done.stdout, done.how == "exit" and done.returncode == 0, (time.monotonic() - began) * 1000


def left(home):
    """What a start left: the files below models/, and the two settings in config.cfg."""
    models = os.path.join(home, WRITE, "models")
    files = sum(len(names) for _, _, names in os.walk(models))
    try:
        with open(os.path.join(home, WRITE, "config.cfg"), errors="replace") as f:
            saved = dict(re.findall(r'^set (r_md5|cl_md5_given) "(.*)"$', f.read(), re.M))
    except OSError:
        saved = {}
    return files, saved.get("r_md5"), saved.get("cl_md5_given")


def starts(engine, data, plain, out):
    bad = []

    def player(name):
        write(os.path.join(out, name, WRITE, "t422.cfg"), CFG)
        return os.path.join(out, name)

    def look(name, home, folder, want, says, args=VIEW, seconds=60):
        text, ended, _ = start(engine, out, home, folder, seconds, args)
        write(os.path.join(out, name + ".log"), text)
        lines = [line for line in text.splitlines() if "detailed models of the re-release" in line]
        got = left(home)
        good = got == want and len(lines) == len(says) and all(s in x for s, x in zip(says, lines)) and (ended or args != VIEW)
        print("%-7s %-26s %3d files, r_md5 %s, cl_md5_given %s, %d models loaded as MD5" % (
            ("ok" if good else "NOT OK", name) + got + (text.count("MD5 loaded"),)))
        for line in lines:
            print("          " + line.replace(data, "<data>").replace(out, "<out>"))
        if not good:
            bad.append(name)
            print("          it has to be: %d files, r_md5 %s, cl_md5_given %s, and %s" % (want + (says or "no line",)))
        shots = os.path.join(home, WRITE, "scrnshot")
        for shot in sorted(os.listdir(shots)) if os.path.isdir(shots) else []:
            subprocess.run(["sips", "-s", "format", "png", os.path.join(shots, shot), "--out",
                            os.path.join(out, name + ".png")], stdout=subprocess.DEVNULL)

    copied, all_of_them = ["Copied "], (FILES, "1", "1")
    one = player("one")
    look("first, untouched", one, data, all_of_them, copied, [], 12)
    look("later", one, data, all_of_them, [])
    look("switched off", one, data, (FILES, "0", "1"), [], ["+set", "r_md5", "0"] + VIEW)
    look("later again", one, data, (FILES, "0", "1"), [])
    off = player("off")
    look("off from the first", off, data, (0, "0", "1"), [], ["+set", "r_md5", "0"] + VIEW)
    look("the start after it", off, data, (0, "0", "1"), [])
    old = player("old")
    write(os.path.join(old, WRITE, "config.cfg"), 'set r_md5 "0"\n')
    look("saved by 1.0.0, no folder", old, plain, (0, "0", "0"), [])
    look("the folder is there now", old, data, all_of_them, copied)
    way = player("way")
    write(os.path.join(way, WRITE, "models", "monsters"), "")
    text, _, _ = start(engine, out, way, data, 60, VIEW)
    write(os.path.join(out, "something in the way.log"), text)
    files = left(way)[0]
    good = "left out: models/monsters is not a directory" in text and 1 < files < FILES
    print("%-7s %-26s %3d files" % ("ok" if good else "NOT OK", "something in the way", files))
    if not good:
        bad.append("something in the way")
    # 44 MB of models, and a disk of 30
    image, disk = os.path.join(out, "small.dmg"), os.path.join(out, "disk")
    os.mkdir(disk)
    subprocess.run(["hdiutil", "create", "-quiet", "-size", "30m", "-fs", "HFS+", "-volname", "T422", image], check=True)
    subprocess.run(["hdiutil", "attach", "-quiet", image, "-nobrowse", "-mountpoint", disk], check=True)
    try:
        player("disk")
        look("a full disk", disk, data, (0, "1", "1"), ["No space left on device"])
        room = os.path.join(out, "room")
        subprocess.run(["ditto", os.path.join(disk, "Library"), os.path.join(room, "Library")], check=True)
    finally:
        subprocess.run(["hdiutil", "detach", "-quiet", disk, "-force"])
    look("the same with room", room, data, all_of_them, copied)
    print("%d starts were not as they have to be%s" % (len(bad), ": " + ", ".join(bad) if bad else ""))
    return 1 if bad else 0


def times(engine, data, plain, out):
    home = os.path.join(out, "home")
    os.makedirs(home)

    def one(folder, says=False):
        text, ended, took = start(engine, out, home, folder, 60, ["+quit"])
        if not ended or ("detailed models of the re-release" in text) != says:
            die("a start did not end by itself, or did not say what it has to:\n" + text[-1500:])
        return took

    one(data, says=True)
    one(data)
    one(plain)
    with_it, without = [], []
    for i in range(20):
        for took, folder in ((with_it, data), (without, plain))[:: 1 if i % 2 else -1]:
            took.append(one(folder))
    rows = (("A, with the re-release", with_it), ("B, without", without),
            ("A - B, pair by pair", [a - b for a, b in zip(with_it, without)]))
    for name, v in rows:
        print("%-24s median %8.1f ms, from %8.1f to %8.1f, standard deviation %6.1f" % (
            name, statistics.median(v), min(v), max(v), statistics.stdev(v)))
    print("load average: %.1f %.1f %.1f" % os.getloadavg())
    return 0


def main(argv):
    if len(argv) != 5 or argv[1] not in ("starts", "times") or argv[2] != "--take-screen":
        print("\n".join(__doc__.splitlines()[2:4]), file=sys.stderr)
        sys.exit(2)
    engine = os.path.abspath(argv[3])
    try:
        out = outpath.check_out_path(argv[4])
    except outpath.Refuse as e:
        die(str(e), 2)
    data = os.path.abspath(os.environ.get("PINS_BASEDIR") or "/nonexistent")
    if not os.path.isfile(os.path.join(engine, "quake2")):
        die("there is no quake2 in %s: make client game ref_metal" % engine, 2)
    if not os.path.isfile(os.path.join(data, "rerelease", "baseq2", "pak0.pak")) or not os.path.isdir(os.path.join(data, "baseq2")):
        die("PINS_BASEDIR must name the directory that holds baseq2/ and rerelease/", 2)
    if os.path.lexists(out):
        die("%s is there already" % out, 2)
    if not os.environ.get("MD5_STARTS_LOCKED"):
        lock = os.path.join(ROOT, "scripts", "bench", "bench.sh")
        kind = ["--quiet", "--needs", "display", "timing"] if argv[1] == "times" else ["--needs", "display", "pictures"]
        os.environ["MD5_STARTS_LOCKED"] = "1"
        os.execv(lock, [lock, "lock", "run"] + kind + ["--", sys.executable, "-I", os.path.abspath(__file__)] + argv[1:])
    os.makedirs(os.path.join(out, "plain"))
    plain = os.path.join(out, "plain")
    os.symlink(os.path.join(data, "baseq2"), os.path.join(plain, "baseq2"))
    return (starts if argv[1] == "starts" else times)(engine, data, plain, out)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
