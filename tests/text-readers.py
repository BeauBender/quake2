"""Prints what in a file may read a text of the documentation without naming
it: a folder (doc, docs/runbook, a word of its own or after a "/"), a file of
one that is not there, a glob that matches x.md, and a command known here that
walks, copies or lists a tree or reads a repository, unless each operand starts
with a plain name or a glob that no text matches. For part (g) of
tests/check-allowed-drift.sh, whose header says what this does not see.

Usage: python3 -I text-readers.py <list of tracked files> <list of files> <accepted>
<accepted> is tests/text-readers.txt, whose header has its form. One line for
each hit it does not have, "<file>|<what>" (the words of the command, or the
path), and for each entry whose count is another; so nothing when all is well.
"""
import collections
import fnmatch
import re
import sys

NAME = r"[A-Za-z0-9_./*?\[\]!-]"
# not after a character of a name, "$" or "${", nor as an option; ":-" is a default value
FOLDER = re.compile(r"(?<![A-Za-z0-9_$.])(?<!\$\{)(?<![^:]-)(?<!^-)docs?(?:/" + NAME + r"*|(?![A-Za-z0-9_.=(-]))")
GLOB = re.compile(r"(?<![A-Za-z0-9_/.])" + NAME + r"*\*" + NAME + r"*\.md\b")
# a command of the shell; a function that runs git is known by git's own words
CMD = re.compile(r"(?<![\w./$-])(?:(?:/usr)?/bin/)?(?:git|[ef]?grep|rg|find|cp|tar|rsync|ditto|pax|cpio|zip|ls|for|cat|sed|awk|xargs)(?=\s)")
WRAP = re.compile(r"(?<![\w./$-])(?!git\b)[A-Za-z_]\w*(?=\s+(?:ls-files|ls-tree|read-tree|checkout-index|archive)\b)")
CALL = re.compile(r"\b(?:os\.(?:walk|listdir|scandir)|copytree|i?r?glob|iterdir|f?opendir|scandir|nftw|fts_open|Dir\.(?:glob|children|entries))"
                  r"\(([^)]+)\)|(?:\bos\.(?:listdir|scandir)|\.iterdir)\(\)")
GIT = "grep ls-files archive ls-tree clone worktree checkout-index read-tree diff log show cat-file".split()


def close(s, i):
    """The index after the $( ) or ${ } whose bracket is s[i]."""
    n, q = 0, ""
    while i < len(s):
        c = s[i]
        if c == "\\":
            i += 1
        elif q:
            q = "" if c == q else q
        elif c in "\"'" and n:
            q = c
        elif c in "({":
            n += 1
        elif c in ")}":
            n -= 1
            if n == 0:
                return i + 1
        i += 1
    return i


def words(s, i):
    """The words of the simple command at s[i:], each with its shape: "$" for a
    substitution, no quotes, and "_" for a quoted glob character."""
    out, w, k, q = [], "", "", ""
    while i < len(s):
        c, n = s[i], 1
        sub = re.match(r"\$(?:([({])|\w+|[@*#?])", s[i:])
        if c == "\\" and q != "'":
            n = 2
            k += "_"
        elif sub:
            n = close(s, i + 1) - i if sub.group(1) else sub.end()
            k += "$"
        elif c in "\"'" and q in ("", c):
            q = "" if q else c
        elif q:
            k += "_" if c in "*?[" else c
        elif c in "|;&)`" or c == "#" and not w:
            break
        elif c in "<> \t":
            if w and not (c in "<>" and w.isdigit()):
                out.append((w, k))
            w = k = ""
            # a redirection and its target are no operand
            i += re.match(r"[<>&]+\s*(?:\"[^\"]*\"|[^\s|;&)])*|\s+", s[i:]).end()
            continue
        else:
            k += c
        w += s[i:i + n]
        i += n
    return out + [(w, k)] if w else out


def wide(k):
    """False when the shape's first component that is no variable, "." or ".."
    is a plain name, or a glob that matches no text and no folder of one."""
    k = re.sub(r"^(?:/+(?=[^/])|(?:\.{1,2}/+)*(?:\$/+)*(?:\.{1,2}/+)*)", "", k)
    first, rest = (k + "/").split("/", 1)
    if re.search(r"[*?\[]", first) and "$" not in first:
        return any(fnmatch.fnmatchcase(t, first) for t in (dirs if rest else names | dirs))
    return first in ("", ".", "..") or "$" in first


def reads(cmd, ws):
    """True when the command may read or list a text."""
    a = [w for w, _ in ws]
    opt = " ".join(w for w in a if w.startswith("-"))
    ops = [k for w, k in ws if not w.startswith("-")]
    globs = any(re.search(r"[*?]", k) and wide(k) for k in ops[cmd.endswith("grep"):])
    if cmd in ("grep", "egrep", "fgrep", "rg"):
        walk = cmd == "rg" or re.search(r"(?:^| )-[A-Za-z]*[rR]|--(?:dereference-)?recursive|--directories", opt)
        return globs or bool(walk) and (len(ops) < 2 or any(wide(k) for k in ops[1:]))
    if cmd == "find":
        t = []
        for w, k in ws:
            if w[0] in "!(\\" or w[0] == "-" and w not in ("-L", "-P", "-H", "-x", "-X", "-E", "-s"):
                break
            t += [k] if w[0] != "-" else []
        # each side of an "-o" has a -name, and no such name is a text's
        a = [re.sub(r"[\"'\\]", "", w) for w in a]
        named = not {"!", "-not", "-prune"} & set(a)
        for side in re.split(r" -or? ", " ".join(a)):
            pats = re.findall(r"-i?name (\S+)", side)
            named = named and pats and not any("$" in p or fnmatch.filter(names, p) for p in pats)
        return not named and (not t or any(wide(k) for k in t))
    if cmd in ("cp", "ls"):
        ops = ops[:-1] if cmd == "cp" else ops
        walk = re.search(r"(?:^| )-[A-Za-z]*[rRa]" if cmd == "cp" else r"(?:^| )-[A-Za-z]*R", opt)
        return globs or bool(walk) and (not ops or any(wide(k) for k in ops))
    if cmd == "tar":
        return re.match(r"-?[A-Za-z]*[cr]|--(?:create|append)", a[0] if a else "") is not None
    if cmd in ("rsync", "ditto", "pax", "cpio", "zip"):
        return True
    if cmd == "for":
        return globs and a[1:2] == ["in"]
    if cmd in ("cat", "sed", "awk", "xargs"):
        return globs
    while a and a[0].startswith("-"):
        n = 2 if a[0] in ("-C", "-c") else 1
        a, ws = a[n:], ws[n:]
    if not a or a[0].rstrip("\"'") not in GIT or a[0] == "cat-file" and a[1:2] in (["-e"], ["-t"]) or \
            a[0] == "log" and not re.search(r"(?:^| )(?:-p|-u|--patch|--cc|--name\S*|--stat)(?: |$)", opt):
        return False
    if "--" in a:
        spec = [k for _, k in ws[a.index("--") + 1:]]
    else:
        spec = [k.split(":", 1)[1] for _, k in ws if ":" in k] if a[0] in ("show", "cat-file") else []
    # ":(top)x" is x, and what is left out (":!x") is no place that is searched
    spec = [re.sub(r"^:(?:\([^)]*\)|/)", "", k) for k in spec if not re.match(r":(?:[!^]|\([^)]*exclude)", k)]
    return not spec or any(wide(k) for k in spec)


def hits():
    for f in open(sys.argv[2]).read().split("\n")[:-1]:
        c, py = f.endswith((".c", ".h", ".m")), f.endswith(".py")
        lines = [l for l in open(f, errors="replace").read().split("\n")
                 if not l.lstrip().startswith(("#", "//", "/*")) and not (c and l.lstrip().startswith("*"))]
        for l in re.sub(r"\\\n\s*", " ", "\n".join(lines)).split("\n"):
            for m in list(FOLDER.finditer(l) if "doc" in l else ()) + list(GLOB.finditer(l) if ".md" in l else ()):
                h = m.group(0).rstrip(".)")
                # a word of a program is a path only in quotes; a name with another extension is no text; part (b)
                # of the check has the names of texts
                if (c or py) and "/" not in l[max(m.start() - 1, 0):m.end()] and l[max(m.start() - 1, 0)] not in "\"'" or \
                        re.search(r"\.(?!md$)[A-Za-z]+$", h) or h in tracked:
                    continue
                yield f, h
            for m in CALL.finditer(l):
                if not re.search(r"[\"'][^\"']*[A-Za-z]", m.group(1) or ""):
                    yield f, m.group(0)
            if c:
                continue
            # ["git", "ls-files"] as the command it runs, also in the Python of a shell script
            m = re.search(r"\[[\"']([\w/]+)[\"'],(.*)", l) if "[" in l else None
            p = m.group(1) + " " + re.sub(r"[\"',\[\]()]+", " ", m.group(2)) if m else ""
            for l in (p,) if py and p else (l, p):
                for m in list(CMD.finditer(l)) + list(WRAP.finditer(l) if re.search("ls-|read-|index|arch", l) else ()):
                    ws = words(l, m.end())
                    if reads(m.group(0).split("/")[-1], ws):
                        yield f, " ".join([m.group(0)] + [w for w, _ in ws])


tracked = set(open(sys.argv[1]).read().split("\n"))
texts = {t for t in tracked if re.match(r"docs?/.*\.md$|README\.md$", t)}
names = {t.split("/")[-1] for t in texts}
dirs = {d for t in texts for d in t.split("/")[:-1]}
want, got = {}, collections.Counter()
for e in open(sys.argv[3]).read().split("\n"):
    if e and e[0] != "#":
        f, n, rest = e.split("|", 2)
        what, why = rest.rsplit("|", 1)
        if (f, what) in want or not why.strip():
            print("%s|%s: is in the list twice, or with no reason" % (f, what))
        want[f, what] = int(n)
for f, h in hits():
    # the entry with these words, else the longest that ends in "..." and has the words' start
    es = [w for g, w in want if g == f and (w == h or w.endswith("...") and h.startswith(w[:-3]))]
    got[f, h if h in es or not es else max(es, key=len)] += 1
for f, w in sorted(set(want) | set(got)):
    if (f, w) not in want:
        print("%s|%s: is not in the list" % (f, w))
    elif got[f, w] != want[f, w]:
        print("%s|%s: is there %d times, the list says %d" % (f, w, got[f, w], want[f, w]))
