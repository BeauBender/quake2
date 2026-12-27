"""tests/lib/exitflag.py -- the exit flag of the harness's scripts (FIX459).

macOS's /bin/sh and /bin/bash (3.2) can end a script that stops on an unset
variable with status 0: under "set -eu" when it has an EXIT trap, under
"set -u" alone in arithmetic, trap or not. So a script says itself that it
came to its end, and its EXIT trap turns a 0 without that into a 1:

    _ok=0
    trap '_rc=$?; <clean-up>; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
    ...
    _ok=1        the last command, or the one right before "exit 0"

  exitflag.py rule <root>   reads every shell script of the harness and
                            prints each departure from that form; status 1
  exitflag.py run <root>    runs, for each EXIT trap, a scratch copy of the
                            script's head with an unset variable after the
                            trap, on both shells; status 1 when one ends 0.
                            It runs in a sandbox that lets it change nothing
                            outside the scratch directory, and a handler with
                            an unguarded variable before a path is not run

Neither sees a stop above the trap, where a script with "set -u" alone can
still end 0: in a new script the flag and the trap stand right after "set".

Used by tests/check-wallclock-selftests.sh. What the rule does not see, and
why the form is this one: the FIX459 runbook.
"""
import concurrent.futures
import os
import re
import signal
import subprocess
import sys
import tempfile

DIRS = ("tests", "scripts", ".github", ".githooks", ".claude/hooks", ".claude/skills")
SHELLS = ("/bin/sh", "/bin/bash")
FORM = ("_ok=0; trap '_rc=$?; <clean-up>; [ \"$_ok\" = 1 ] || [ \"$_rc\" != 0 ] || exit 1' EXIT; "
        "and _ok=1 as the last command or right before exit 0")
# a file the rule leaves alone, and why; "run" still runs its traps
OTHER = {
    "scripts/test.sh": "its flag is gate_passed, which gate_exit also writes into the gate's record",
}
# a file with a trap that is meant to end 0
MEANT = {
    ".claude/hooks/stop-invariants.sh": "sets neither -e nor -u; its trap gives the status it chose, and says why",
}
# one trap (its whole line) that needs no flag
LINES = {
    ("tests/check-bench.sh", "trap 'kill -s TERM \"$_s\"; echo cleaned' EXIT"):
        "a planted trap that a signal runs; the status of its shell is not read",
}
# a trap (its whole line) that is planted in a subshell to try the check's own
# clean-up, with the flag set before it: its ways out are not judged
PLANTED = {
    ("tests/check-bench.sh", "trap cleanup EXIT"): "the clean-up itself is to fail there, or to end by a signal",
}
# a file whose head is not run, only the form: why
NO_HEAD = {
    "scripts/test.sh": "it takes the host's lock and writes the gate's record",
    "tests/check-include-edges.sh": "it reads the whole tree before its trap, 3 s a run",
}
TESTS_FLAG = re.compile(r'\[ "\$(_ok|\{_ok:-\})" = 1 \]')
SETS_TRAP = re.compile(r"(?<![\w$./-])trap[ \t]+(?!-[ \t])(?=[^\n;&|)]*[ \t](EXIT|0)\b)")
WORD = re.compile(r"[A-Za-z_][\w-]*")
HERE = re.compile(r"<<(-?)[ \t]*([\"'\\]?)([\w.!]+)[\"']?")
BEFORE_CMD = re.compile(r"(^|\W)(then|do|else|elif|if|while|until|in)$")


def lex(text):
    """The commands of a script: the text without comments, here-documents
    and what stands in quotes and expansions. Returns the characters, for
    each its line, for each the number of the ( ), $( ) or ` ` it stands in (0:
    none; an inner one has a higher number), and whether every quote and
    bracket was closed."""
    out, line, sub = [], [], []
    st = []         # open: " ${ $(( ( ` case, and ( in arithmetic
    subs, made = [0], 0
    here = []
    i, n, ln = 0, len(text), 1

    def put(s):
        for ch in s:
            out.append(ch)
            line.append(ln)
            sub.append(subs[-1])

    def enter(ch):
        nonlocal made
        made += 1
        st.append(ch)
        subs.append(made)

    def leave():
        st.pop()
        subs.pop()

    while i < n:
        c = text[i]
        top = st[-1] if st else ""
        if c == "\n":
            put("\n")
            i += 1
            ln += 1
            for strip, word in here:
                while i < n:
                    j = text.find("\n", i)
                    j = n if j < 0 else j
                    body, i = text[i:j], min(j + 1, n)
                    ln += 1
                    if (body.lstrip("\t") if strip else body) == word:
                        break
            here = []
        elif c == "\\":
            if text[i + 1:i + 2] == "\n":
                ln += 1
            else:
                put("x")
            i += 2
        elif text.startswith("$((", i):
            st.append("A")
            i += 3
        elif text.startswith("$(", i):
            put("$")
            enter("(")
            i += 2
        elif text.startswith("${", i):
            put("$")
            st.append("{")
            i += 2
        elif top == "A" and text.startswith("))", i):
            st.pop()
            i += 2
        elif top in ("A", "P"):
            if c == "(":
                st.append("P")
            elif c == ")":
                st.pop()
            i += 1
        elif c == "`":
            if top == "`":
                leave()
            else:
                enter("`")
            i += 1
        elif c == '"':
            if top == '"':
                st.pop()
            else:
                st.append('"')
            put("'")
            i += 1
        elif top == '"':
            i += 1
        elif top == "{":
            if c == "}":
                st.pop()
            elif c == "'" and '"' not in st:
                i = text.index("'", i + 1)
            i += 1
        elif c == "'":
            j = text.index("'", i + 1)
            put("''")
            ln += text.count("\n", i, j)
            i = j + 1
        elif c == "#" and (i == 0 or text[i - 1] in " \t\n;(&|"):
            i = text.find("\n", i)
            i = n if i < 0 else i
        elif text.startswith("<<<", i):
            put("<")
            i += 3
        elif text.startswith("<<", i) and HERE.match(text, i):
            m = HERE.match(text, i)
            here.append((m[1] == "-", m[3]))
            put("<")
            i = m.end()
        elif (c.isalpha() or c == "_") and (i == 0 or not re.match(r"[\w$./=-]", text[i - 1])):
            w = WORD.match(text, i)[0]
            was = "".join(out[-40:]).rstrip(" \t")
            cmd = not was or was[-1] in "\n;&|({!)" or BEFORE_CMD.search(was)
            if w == "case" and cmd and text[i + 4:i + 5] in " \t":
                st.append("C")
            elif w == "esac" and cmd and top == "C":
                st.pop()
            put(w)
            i += len(w)
        elif c == "(":
            enter("(")
            put("(")
            i += 1
        elif c == ")":
            if top == "(":
                leave()
            put(")")
            i += 1
        else:
            put(c)
            i += 1
    return "".join(out), line, sub, not st


def scripts(root):
    """The shell scripts of the harness under <root>, in order."""
    found = []
    for d in DIRS:
        for at, _, names in os.walk(os.path.join(root, d)):
            for name in names:
                path = os.path.join(at, name)
                if not os.path.isfile(path):
                    continue
                with open(path, "rb") as f:
                    head = f.readline(80)
                if name.endswith(".sh") or re.match(rb"#!.*[/ ](ba|da|z)?sh\b", head):
                    found.append(os.path.relpath(path, root))
    return sorted(found)


def read(root, name):
    with open(os.path.join(root, name), encoding="utf-8", errors="surrogateescape") as f:
        return f.read()


def function(text, name):
    m = re.search(r"(?ms)^%s\(\)[ \t]*(\{[^\n]*\}$|\n?\{.*?\n\})" % re.escape(name), text)
    return m[0] if m else ""


def handler(raw):
    """The words of an EXIT trap on the line <raw>: the quoted text, or the
    name of a function."""
    m = re.search(r"trap[ \t]+(?:'([^']*)'|\"((?:[^\"\\]|\\.)*)\"|(\w+))[ \t]+[^#]*\b(?:EXIT|0)\b", raw)
    if not m:
        return None, None
    return (m[1] if m[1] is not None else m[2]), m[3]


def flagged(text, raw):
    """Whether the EXIT trap on the line <raw> reads the flag, itself or in
    a function that it runs."""
    words, name = handler(raw)
    if words is not None and TESTS_FLAG.search(words):
        return True
    names = [name] if name else re.findall(r"\w+", words or "")
    return any(TESTS_FLAG.search(function(text, f)) for f in names)


def traps(name, text, code, line):
    """The lines, from 0, that set an EXIT trap to be judged."""
    src = text.split("\n")
    seen = sorted({line[m.start()] - 1 for m in SETS_TRAP.finditer(code)})
    return [k for k in seen if (name, src[k].strip()) not in LINES]


def ways_out(code, sub, a, b, words):
    """Where one of <words> can end code[a:b] with status 0: without a
    status or with 0, not after || and without _ok=1 right before it."""
    for m in re.finditer(r"(?<![\w$./-])(%s)(?:[ \t]+0\b|(?=[ \t]*(?:[\n;&|}]|$|(\)))))" % words, code[a:b + 1]):
        at, was = a + m.start(), code[a:a + m.start()].rstrip(" \t\n;")
        if m[2] and sub[a + m.start(2)] == sub[at]:
            continue    # a pattern of a case
        if not was.endswith("_ok=1") and not was.endswith("||"):
            yield at, m[1]


def subshells(name, text, code, line, sub):
    """The ways out of each subshell that sets an EXIT trap, itself or by
    calling a function that does and leaves the flag to its caller."""
    src = text.split("\n")
    sets = "|".join(sorted({m[1] for m in re.finditer(r"(?m)^(\w+)\(\)[ \t]*\n?\{", code)
                            for f in [function(text, m[1])]
                            if re.search(r"(?m)(^|[;{])[ \t]*trap [^#\n]* EXIT\b", f) and not re.search(r"\b_ok=1\b", f)}))
    at = [m.start() for m in SETS_TRAP.finditer(code) if (name, src[line[m.start()] - 1].strip()) not in {**LINES, **PLANTED}]
    if sets:
        at += [m.start() for m in re.finditer(r"(?m)(?:^|(?<=[;(&]))[ \t]*(?:%s)(?=[ \t]*([\n;&)]|$))" % sets, code)]
    for a in sorted(at):
        while code[a] in " \t":
            a += 1
        if not sub[a]:
            continue
        b = next((i for i in range(a, len(code)) if sub[i] < sub[a]), len(code))
        inner = [m.span() for m in re.finditer(r"(?ms)^([ \t]*)\w+\(\)[ \t]*\n?[ \t]*\{(?:[^\n]*\}$|.*?^\1\})", code[a:b])]
        for w, word in ways_out(code, sub, a, b, "exit|return"):
            if sub[w] == sub[a] and not (word == "return" and any(p <= w - a < q for p, q in inner)):
                yield line[w], "%s without _ok=1 right before it, in a subshell with an EXIT trap: the trap makes it 1" % word
        end = code[a:b].rstrip(" \t\n;")
        if not end.endswith("_ok=1") and not re.search(r"(^|[\s;])(exit|return)\b[^\n;]*$", end):
            yield line[a + len(end) - 1], "a subshell with an EXIT trap whose last command is not _ok=1: the trap makes a good end 1"


# a variable, unless it is ${v:?}, or a $( ), right before a path or a pattern
BARE = re.compile(r"""(?<![\w/.}-])(?:\$(?:\w+|[@*]|\{\w+\b(?!:\?)(?:(?!:\?)[^}\n])*\}|\((?!\()[^()\n]*\))["']?)+(?=[/*?\[])""")


def unsafe(text, raw):
    """What stands unguarded before a path in the EXIT trap on the line
    <raw>, or in a function that it comes to: were it empty, the handler
    would act on a path from the root, or on any name."""
    words, name = handler(raw)
    todo, seen = [words or name or ""], set()
    while todo:
        part = "\n".join(s for s in todo.pop().split("\n") if not re.match(r"[ \t]*#", s))
        m = BARE.search(part)
        if m:
            v = re.match(r"\$\{?([A-Za-z_]\w*)", m[0])
            return "%s right before a path or a pattern in the EXIT trap: empty, it would name / : write %s" % (
                m[0].rstrip("\"'"), "${%s:?}" % v[1] if v else "it to a variable v, and ${v:?}")
        new = set(re.findall(r"(?<![\w$./{-])[A-Za-z_]\w*(?![\w=])", part)) - seen
        seen |= new
        todo += [re.sub(r"\$[0-9@*]", "", f) for f in (function(text, w) for w in sorted(new)) if f]
    return None


# how a list ends whose failure set -e does not act on: in a && b (also with
# a pipe), in ! x, in [[ ]] and in (( )); with an || after it, it does
HIDES = re.compile(r"&&(?:(?!\|\|)[^\n;])*$"
                   r"|(?:^|[\n;{)]|\b(?:then|do|else))[ \t]*![ \t](?:(?!\|\|)[^\n;])*$"
                   r"|(?<![\w(])\[\[[ \t][^\n;]*\]\]$"
                   r"|(?<![\w$(])\(\([^\n;]*\)\)$"
                   r"|&&[ \t]*\{[^\n}]*\}$")
CLOSED = re.compile(r"[ \t;](?:fi|done|esac|\})$")
INNER = re.compile(r";;|[ \t;](?:else|elif|esac|fi|done|\})(?=[ \t;]|$)")


def hides(part):
    """Whether the last command of <part> hides its failure; of a block on
    one line, the last command of each arm."""
    last = part[part.rfind("\n") + 1:]
    if re.match(r"[ \t]*\w+\(\)", last):
        return False    # it defines a function
    if HIDES.search(last):
        return True
    return bool(CLOSED.search(last)) and any(HIDES.search(s.rstrip(" \t;")) for s in INNER.split(last))


BLOCK = re.compile(r"(?:^|\n)([ \t]*)(?:esac|fi|done|\})$")


def lost(code, line, sub, e):
    """Each _ok=1 that hides the status of the command before it: set -e
    does not act on the left side of a &&, nor on a list that ends there, nor
    on a !, and in bash 3.2 not on [[ ]] and (( ))."""
    for m in re.finditer(r"(?<![\w$])_ok=1\b", code):
        was = code[:m.start()].rstrip(" \t\n;")
        if was.endswith("&&"):
            if e and BLOCK.search(was[:-2].rstrip()):
                yield line[m.start()], "a whole block stands before && _ok=1: set -e does not act in it"
            continue
        if re.match(r"[ \t\n;]*exit[ \t]+\S", code[m.end():]):
            continue    # the status is given
        if not e and not sub[m.start()] and not code[m.end():].strip(" \t\n;"):
            yield line[m.start()], "_ok=1 as a command of its own without set -e: write <last command> && _ok=1"
        # a list that goes on in the next line is one line here
        all_ = re.sub(r"(&&|\|)[ \t\n]+", r"\1 ", was)
        at = [all_]
        block = BLOCK.search(all_)
        if block:
            top = [k.start() for k in re.finditer(
                r"(?m)^%s(?:(?:case|if|for|while|until)\b|(?!\w+\(\))(?:[^\s}][^\n]*)?\{$)" % block[1], all_)]
            part = all_[top[-1]:] if top else ""
            if all_.endswith("}"):
                part = "" if re.search(r"(?m)^%s\w+\(\)" % block[1], part) else part
                if re.match(r"[^\n]*&&[ \t]*\{\n", part):
                    part = "x && x\n}"
            at = [part[:k.start()].rstrip() for k in re.finditer(r";;|(?m:^[ \t]*(?:else|elif|esac|fi|done)\b|^[ \t]*\}$)", part)]
        for a in at:
            if hides(a):
                yield line[len(was) - 1], "_ok=1 after a list with &&, a !, a [[ ]] or a (( )) whose failure set -e does not see: it ends with 0"
                break


def judge(name, text):
    bad = []
    src = text.split("\n")
    try:
        code, line, sub, whole = lex(text)
    except ValueError:
        whole = False
    if not whole:
        return [(1, "cannot be read: a quote or a bracket has no end")]
    sets = [m[1] for m in re.finditer(r"(?m)^set (-\w+)", code)]
    own = [m.start() for m in SETS_TRAP.finditer(code) if not sub[m.start()]]
    if not own and text.startswith("#!") and any("u" in s for s in sets) and not any("e" in s for s in sets):
        bad.append((src.index(next(s for s in src if re.match(r"set -\w*u", s))) + 1,
                    "set -u without -e and no EXIT trap: an unset variable in arithmetic ends it with 0"))
    todo = traps(name, text, code, line)
    for k in todo:
        if not flagged(text, src[k]):
            bad.append((k + 1, "an EXIT trap that does not read the flag: stopped on an unset variable, the script ends with 0"))
        why = unsafe(text, src[k])
        if why:
            bad.append((k + 1, why))
    bad += subshells(name, text, code, line, sub)
    if not own:
        return bad
    for at in own:
        was = code[:at].rstrip(" \t\n;")
        if line[at] - 1 in todo and not re.search(r"(^|[\s;{])_ok=0$", was):
            bad.append((line[at], "no _ok=0 right before the EXIT trap: the caller's environment could set the flag"))
    # a function above the trap runs below it
    inside = [m.span() for m in re.finditer(r"(?ms)^\w+\(\)[ \t]*\n?[{(](?![^\n]*[})]$).*?^[})]", code)]
    for m in re.finditer(r"(?<![\w$])_ok=1\b", code):
        if m.start() > own[0] and not sub[m.start()] and not re.match(r"[ \t\n;]*(exit\b|\}|$)", code[m.end():]):
            bad.append((line[m.start()], "_ok=1 set too early: a command after it can still stop the script"))
    for at, _ in ways_out(code, sub, 0, len(code), "exit"):
        if (at > own[0] or any(a < at < b for a, b in inside)) and not sub[at]:
            bad.append((line[at], "exit 0 without _ok=1 right before it: the EXIT trap makes it 1"))
    bad += lost(code, line, sub, any("e" in s for s in sets))
    end = code.rstrip(" \t\n;")
    if not end.endswith("_ok=1") and not re.search(r"(^|[\s;])exit\b[^\n;]*$", end):
        bad.append((line[len(end) - 1], "the last command is not _ok=1: the EXIT trap makes a good end 1"))
    return bad


def rule(root):
    names = scripts(root)
    if not names:
        print("exitflag: refused: no script to read")
        return 1
    st = 0
    for name in names:
        if name in OTHER or name in MEANT:
            continue
        for ln, why in judge(name, read(root, name)):
            print("exitflag: refused: %s:%d: %s" % (name, ln, why))
            st = 1
    if st:
        print("exitflag: the safe form: " + FORM)
    else:
        print("exitflag: ok (%d scripts)" % len(names))
    return st


GONE = "fix459_no_such_variable"
LIMIT = int(os.environ.get("EXITFLAG_LIMIT", "30"))     # seconds for one head
STOP = ": $((%s + 1))\necho went on\n" % GONE
GOOD = "_ok=1 gate_passed=1\nexit 0\n"


def assembled(text, k):
    """The form alone, for a trap inside a function or a mode, or in a head
    that does not come to its trap here: the set lines, a stand-in for each
    function, the real one that reads the flag, and the trap."""
    src = text.split("\n")
    words, name = handler(src[k])
    part = [s for s in src[:k] if re.match(r"set -\w+$", s)]
    if re.match(r"set -\w+$", src[0]) is None and not part:
        part = ["set -eu"]
    real = [f for f in ([name] if name else re.findall(r"\w+", words or ""))
            if re.search(r'"\$(_ok|\{_ok:-\}|gate_passed)"', function(text, f))]
    for f in sorted(set(re.findall(r"(?m)^[ \t]*(\w+)\(\)", text)) - set(real)):
        part.append("%s() { :; }" % f)
    body = "\n".join([function(text, f) for f in real] + [words or ""])
    # each names a path in the scratch directory, where there is nothing
    for v in sorted(set(re.findall(r"\$\{?([A-Za-z_]\w*)", body)) - {"_ok", "gate_passed"}):
        part.append('%s="$EXITFLAG_NONE"' % v)
    part.append("gate_passed=")
    part += [function(text, f) for f in real]
    call = re.match(r"(\w+)\(\) \{.*trap ", src[k])
    if call:
        return "\n".join(part + [src[k], call[1]]) + "\n"
    return "\n".join(part + ["_ok=0", src[k].strip()]) + "\n"


def run(root):
    root = os.path.realpath(root)
    names = scripts(root)
    with tempfile.TemporaryDirectory(prefix="exitflag.") as tmp:
        tmp = os.path.realpath(tmp)
        tree, env = os.path.join(tmp, "tree"), dict(os.environ)
        for v in list(env):
            if v.startswith(("GIT_", "BENCH_", "CHECK_", "GATE_", "PINS_", "IOS_")):
                del env[v]
        os.mkdir(os.path.join(tmp, "t"))
        env.update(TMPDIR=os.path.join(tmp, "t"), HOME=tmp, LC_ALL="C", EXITFLAG_NONE=os.path.join(tmp, "none"),
                   GIT_CEILING_DIRECTORIES=tmp)
        os.mkdir(tree)
        # whatever a head or a handler says, it changes no file but in <tmp>
        # (ps is set-uid, so no sandbox can hold it; it writes no file)
        box = ["/usr/bin/sandbox-exec", "-D", "TMP=" + tmp, "-p",
               '(version 1)(allow default)(deny file-write*)(allow file-write* (subpath (param "TMP"))'
               ' (literal "/dev/null") (literal "/dev/tty") (literal "/dev/dtracehelper")'
               ' (subpath "/dev/fd"))'
               '(allow process-exec (literal "/bin/ps") (with no-sandbox))']
        # the tree is links, but for the directories that hold the copies
        for d in os.listdir(root):
            if d not in ("tests", "scripts", ".github", ".githooks", ".claude", ".git", "build", "release", "debug"):
                os.symlink(os.path.join(root, d), os.path.join(tree, d))
        for d in DIRS:
            for at, _, files in os.walk(os.path.join(root, d)):
                to = os.path.join(tree, os.path.relpath(at, root))
                os.makedirs(to, exist_ok=True)
                for f in files:
                    os.symlink(os.path.join(at, f), os.path.join(to, f))

        def ends(path, text, shell):
            with open(path, "x", encoding="utf-8", errors="surrogateescape") as f:
                f.write(text)
            # a file and no pipe: what a head leaves running cannot hold it
            with tempfile.TemporaryFile(dir=tmp) as said:
                p = subprocess.Popen(box + [shell, path], stdin=subprocess.DEVNULL, stdout=said,
                                     stderr=subprocess.STDOUT, env=env, cwd=tmp, start_new_session=True)
                try:
                    p.wait(LIMIT)
                except subprocess.TimeoutExpired:
                    os.killpg(p.pid, signal.SIGKILL)    # not yet waited for: the group is its own
                    p.wait()
                    raise
                finally:
                    os.remove(path)
                said.seek(0)
                return p.returncode, said.read().decode("utf-8", "replace")

        def one(job):
            name, k, nth = job
            text = read(root, name)
            src = text.split("\n")
            why = unsafe(text, src[k])
            if why:
                return name, k, "not run", why
            path = os.path.join(tree, name) + ".flag%d" % nth
            head = "\n".join(src[:k + 1]) + "\n"
            how = "head"
            if src[k][:1] in " \t" or "() {" in src[k] or name in NO_HEAD:
                how = "form"
            for how, text in ((how, head), ("form", None))[how == "form":]:
                text = text or assembled("\n".join(src), k)
                try:
                    good = ends(path, text + GOOD, SHELLS[0])
                    got = [ends(path, text + STOP, s) for s in SHELLS]
                except subprocess.TimeoutExpired:
                    return name, k, how, "it did not come to its end in %d s" % LIMIT
                if good[0] == 0 and all(GONE + ": unbound variable" in o for _, o in got):
                    break
            else:
                return name, k, how, "its trap was not reached: %s" % (good[1] + got[0][1])[-300:]
            for s, (rc, o) in zip(SHELLS, got):
                if rc == 0 or "went on" in o:
                    return name, k, how, "%s ends with status %d on an unset variable after its trap" % (s, rc)
            return name, k, how, None

        jobs = []
        for name in names:
            if name in MEANT:
                continue
            text = read(root, name)
            code, line, _, _ = lex(text)
            jobs += [(name, k, n) for n, k in enumerate(traps(name, text, code, line))]
        with concurrent.futures.ThreadPoolExecutor(max(2, min(8, (os.cpu_count() or 2) // 2))) as pool:
            res = list(pool.map(one, jobs))
    bad = [r for r in res if r[3]]
    for name, k, how, why in bad:
        print("exitflag: refused: %s:%d: (%s) %s" % (name, k + 1, how, why))
    if bad or not res:
        return 1
    print("exitflag: ok: %d traps of %d scripts end with a failure on an unset variable, on %s; %d by their script's own head"
          % (len(res), len({r[0] for r in res}), " and ".join(SHELLS), sum(r[2] == "head" for r in res)))
    if os.environ.get("EXITFLAG_VERBOSE"):
        print("\n".join("  %s:%d %s" % (r[0], r[1] + 1, r[2]) for r in res if r[2] == "form"))
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("rule", "run"):
        sys.exit("usage: exitflag.py rule|run <root>")
    sys.exit((rule if sys.argv[1] == "rule" else run)(sys.argv[2]))
