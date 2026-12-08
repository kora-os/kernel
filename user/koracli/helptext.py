# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's help (project_doc/koracli-spec.md §13), from one source:
# help.txt next to this module (sys:koracli/help.txt), and before it the
# user's s:help.txt if there is one. Python's help(plot) and plot?, BASIC's
# HELP PLOT, OS mode's help plot and F1 on the word at the cursor all show
# the same entry, which says how each language writes it.
#
# help.txt holds entries: a line "@ word word ..." (the words the entry is
# found by, in any case) and the text shown, to the next entry. Nothing here
# calls the kernel: the unix port tests it (tests/micropython/koracli_help.py).

import sys

MODULE = type(sys)
USER_FILE = "s:help.txt"
OVERVIEW = "koracli"
TOPICS = "topics"


def _own_file():
    try:
        here = __file__
    except NameError:
        here = None
    if here and "/" in here:
        return here.rsplit("/", 1)[0] + "/help.txt"
    return "sys:koracli/help.txt"


FILES = [USER_FILE, _own_file()]


def key(word):
    """A word as entries are found by: its case, the spaces around it, a
    ? or () after it and line numbers before it left out."""
    w = word.strip()
    while w.endswith("?") and len(w) > 1:
        w = w[:-1]
    if w.endswith("()"):
        w = w[:-2]
    i = 0
    while i < len(w) - 1 and w[i].isdigit():
        i += 1
    if i and not w[i].isdigit():
        w = w[i:].lstrip()  # 10PRINT, as F1 may find it
    return w.strip().upper()


def entries(files=None):
    """Each entry as (words, lines), the user's file's first."""
    for path in FILES if files is None else files:
        try:
            f = open(path)
        except OSError:
            continue
        with f:
            words = None
            lines = []
            for line in f:
                line = line.rstrip("\r\n")
                if line.startswith("@"):
                    if words is not None:
                        yield words, lines
                    words = line[1:].split()
                    lines = []
                elif words is not None:
                    lines.append(line)
            if words is not None:
                yield words, lines


def find(word, files=None):
    """The text of the entry found by `word` (or, for a.b, by b), or None."""
    k = key(word)
    if not k:
        return None
    tries = [k]
    if "." in k[1:]:
        tries.append(k.rsplit(".", 1)[1])
    for k in tries:
        for words, lines in entries(files):
            if k in [w.upper() for w in words]:
                while lines and not lines[-1].strip():
                    lines.pop()
                return "\n".join(lines)
    return None


def topics(files=None, width=76):
    """The words help knows, each entry's first, in lines of `width`."""
    names = []
    for words, lines in entries(files):
        if words and words[0] not in names and words[0] not in (OVERVIEW, TOPICS):
            names.append(words[0])
    names.sort()
    out = []
    line = ""
    for name in names:
        if line and len(line) + 1 + len(name) > width:
            out.append(line)
            line = ""
        line = name if not line else line + " " + name
    if line:
        out.append(line)
    return "\n".join(out)


def text(word=None, files=None):
    """What help on `word` shows: the overview with no word, the topics'
    list after their entry for "topics"."""
    if word is None or not key(word):
        word = OVERVIEW
    found = find(word, files)
    if found is None:
        if key(word) == OVERVIEW.upper():
            return "No help: %s is not there." % " or ".join(FILES[1:])
        return "No help on %s. HELP TOPICS lists the words help knows." % word.strip()
    if key(word) == TOPICS.upper():
        found += "\n\n" + topics(files)
    return found


def show(word=None, write=None):
    """Help on `word` written out (through `write`, print otherwise)."""
    s = text(word) + "\n"
    if write is None:
        print(s, end="")
    else:
        write(s)


def query(line):
    """The word of a Python line asking for help, `plot?` (or `?plot`), or
    None."""
    s = line.strip()
    if s.endswith("?"):
        w = s[:-1].rstrip()
    elif s.startswith("?"):
        w = s[1:].lstrip()
    else:
        return None
    if not w or not (w[0].isalpha() or w[0] == "_"):
        return None
    for c in w:
        if not (c.isalpha() or c.isdigit() or c in "_."):
            return None
    return w


def word_at(text, i):
    """The word at position `i` of `text`, or the one just before it; ""
    when there is none."""

    def part(c):
        return c.isalpha() or c.isdigit() or c in "_$."

    j = min(max(i, 0), len(text))
    if (j >= len(text) or not part(text[j])) and j > 0 and part(text[j - 1]):
        j -= 1
    if j >= len(text) or not part(text[j]):
        return ""
    start = j
    while start > 0 and part(text[start - 1]):
        start -= 1
    end = j
    while end < len(text) and part(text[end]):
        end += 1
    return text[start:end].strip(".")


def names_of(obj, ns):
    """The names `obj` goes by in the namespace `ns`: bound there, or in a
    module there (kora.row as kora.row and row)."""
    names = []
    name = getattr(obj, "__name__", None)
    for k, v in ns.items():
        if v is obj and k not in names:
            names.append(k)
    for k, v in ns.items():
        if type(v) is MODULE and v is not obj:
            for attr in dir(v):
                if not attr.startswith("_") and getattr(v, attr, None) is obj:
                    names.append(k + "." + attr)
    if isinstance(name, str) and name not in names:
        names.append(name)
    return names


class Helper:
    """help at KoraCLI's prompt: help() the overview, help(plot) or
    help("PSET") an entry; an object without one, its type's (help(job))."""

    def __init__(self, ns):
        self.ns = ns

    def __repr__(self):
        return "Type help() for help, or help(name) for help on a name."

    def __call__(self, obj=None):
        if obj is None or isinstance(obj, str):
            show(obj)
            return
        names = names_of(obj, self.ns)
        kind = getattr(type(obj), "__name__", None)
        for name in names + ([kind] if isinstance(kind, str) else []):
            if find(name) is not None:
                show(name)
                return
        print("No help on %s. HELP TOPICS lists the words help knows." %
              (names[0] if names else repr(obj)))
