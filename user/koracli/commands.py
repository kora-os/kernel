# SPDX-License-Identifier: GPL-3.0-or-later
#
# The built-in commands of KoraOS's shell, now KoraCLI's (KoraCLI step 1d):
# wrappers in kora.cmd, so they work in OS mode (cd), with ! in Python mode
# (!cd) and from code (kora.run("cd")). cd has to be one: it changes the
# interpreter's own directory. Their output and messages are the old
# shell's. dir, volumes, assign, jobs and pwd give objects (step 8a: kora.py's
# Listing, File, Volume, Assign and Job; pwd a str), which show as the lines
# they printed before: x = !volumes keeps them.
#
# grep, head, tail, sort and wc are filters (step 8b): they read a pipe
# (dir | grep txt, ls | sort, grep x < notes.txt) and give what they kept
# as what came: a list of the same kind (Files stay Files), or text's
# lines as a Listing. An item's line (kora._listed) is what grep and sort
# look at: a File's name, a Volume's listed line, the text's line.

import os

import helptext
import kora

# OS mode's help is help.txt's "os" entry (helptext.py), help WORD a word's.


def help(*args):
    helptext.show(args[0] if args else "os")


def exit(*args):
    print("bye")
    raise SystemExit


def cd(*args):
    if not args:
        print(os.getcwd())
    elif len(args) == 1:
        try:
            os.chdir(args[0])
        except OSError:
            print("cd: cannot change directory to %s" % args[0])
    else:
        print("usage: cd [path]")


def pwd(*args):
    if args:
        print("usage: pwd")
        return None
    return os.getcwd()


def dir(*args):
    if len(args) > 1:
        print("usage: dir [path]")
        return None
    path = args[0] if args else "."
    try:
        return kora.files(path)
    except OSError:
        print("dir: cannot open %s" % path)
        return None


def volumes(*args):
    if args:
        print("usage: volumes")
        return None
    return kora.Listing(kora.Volume(*v) for v in kora.volumes())


def assign(*args):
    if len(args) > 2:
        print("usage: assign [name [target]]")
    elif args:
        try:
            kora.assign(*args)
        except OSError:
            print("assign: cannot update %s" % args[0])
    else:
        return kora.Listing(kora.Assign(*a) for a in kora.assigns())
    return None


def kill(*args):
    if len(args) != 1 or not args[0].isdigit() or int(args[0]) <= 0:
        print("usage: kill <pid>")
    elif not kora.kill(int(args[0])):
        print("kill: no such program: %s" % args[0])


def jobs(*args):
    if args:
        print("usage: jobs")
        return None
    return kora.Listing(kora.jobs())


def fg(*args):
    """The job `pid` in front until it ends (step 7c); with none, the last
    started that waits for input, else the last started."""
    if len(args) > 1 or args and (not args[0].isdigit() or int(args[0]) <= 0):
        print("usage: fg [pid]")
        return
    running = kora.jobs()
    if args:
        running = [job for job in running if job.pid == int(args[0])]
    else:
        running = [job for job in running if job.waiting] or running
    if not running:
        print("fg: no such job: %s" % args[0] if args else "fg: no jobs")
        return
    job = running[-1]
    code = job.fg()
    print("[%d] exited with %s" % (job.pid, code))


def sync(*args):
    if args:
        print("usage: sync")
        return
    try:
        os.sync()
    except OSError:
        print("sync: failed")


def _items(input):
    """What came through the pipe, as a list: text's lines, a list's items,
    a single object alone, nothing for None."""
    if input is None:
        return []
    if isinstance(input, str):
        lines = input.split("\n")
        if lines and lines[-1] == "":
            lines.pop()
        return lines
    if isinstance(input, (list, tuple)):
        return list(input)
    return [input]


def _unfed(name):
    print("%s: nothing to read: use it after a |, or with < file" % name)


def _like(input, items):
    """`items` as what came: a Listing of the same kind (Files stay Files),
    else a Listing."""
    if isinstance(input, kora.Listing):
        return type(input)(items)
    return kora.Listing(items)


def grep(*args, input=None):
    if input is None:
        return _unfed("grep")
    args = list(args)
    invert = bool(args) and args[0] == "-v"
    if invert:
        args.pop(0)
    if len(args) != 1:
        print("usage: grep [-v] text")
        return None
    text = args[0].lower()
    return _like(input, [x for x in _items(input)
                         if (text in kora._listed(x).lower()) != invert])


def _how_many(name, args):
    if len(args) > 1 or (args and not args[0].isdigit()):
        print("usage: %s [n]" % name)
        return None
    return int(args[0]) if args else 10


def head(*args, input=None):
    if input is None:
        return _unfed("head")
    n = _how_many("head", args)
    return None if n is None else _like(input, _items(input)[:n])


def tail(*args, input=None):
    if input is None:
        return _unfed("tail")
    n = _how_many("tail", args)
    return None if n is None else _like(input, _items(input)[-n:] if n else [])


def _key(value):
    if isinstance(value, str):
        return (False, value.lower())
    return (value is None, value)


def sort(*args, input=None):
    if input is None:
        return _unfed("sort")
    args = list(args)
    reverse = "-r" in args
    if reverse:
        args.remove("-r")
    if len(args) > 1:
        print("usage: sort [-r] [field]")
        return None
    items = _items(input)
    try:
        if args:
            keyed = [(_key(getattr(x, args[0])), x) for x in items]
        else:
            keyed = [(_key(kora._listed(x)), x) for x in items]
    except AttributeError:
        print("sort: no field %s" % args[0])
        return None
    try:
        keyed.sort(key=lambda kx: kx[0], reverse=reverse)
    except TypeError:
        print("sort: cannot compare %s" % (args[0] if args else "these"))
        return None
    return _like(input, [x for _, x in keyed])


class Count:
    """What wc gives: .lines, .words and .chars."""

    def __init__(self, lines, words, chars):
        self.lines = lines
        self.words = words
        self.chars = chars

    def __repr__(self):
        return "%d line%s, %d word%s, %d character%s" % (
            self.lines, "" if self.lines == 1 else "s", self.words,
            "" if self.words == 1 else "s", self.chars, "" if self.chars == 1 else "s")


def wc(*args, input=None):
    if input is None:
        return _unfed("wc")
    if args:
        print("usage: wc")
        return None
    lines = [kora._listed(x) for x in _items(input)]
    chars = len(input) if isinstance(input, str) else sum(len(t) + 1 for t in lines)
    return Count(len(lines), sum(len(t.split()) for t in lines), chars)


def register():
    for fn in (help, exit, cd, pwd, dir, volumes, assign, jobs, fg, kill, sync):
        kora.cmd.register(fn)
    for fn in (grep, head, tail, sort, wc):
        kora.cmd.register(fn, pipe=True)
