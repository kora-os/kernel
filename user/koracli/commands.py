# SPDX-License-Identifier: GPL-3.0-or-later
#
# The built-in commands of KoraOS's shell, now KoraCLI's (KoraCLI step 1d):
# wrappers in kora.cmd, so they work in OS mode (cd), with ! in Python mode
# (!cd) and from code (kora.run("cd")). cd has to be one: it changes the
# interpreter's own directory. Their output and messages are the old
# shell's. dir, volumes, assign, jobs and pwd give objects (step 8a: kora.py's
# Listing, File, Volume, Assign and Job; pwd a str), which show as the lines
# they printed before: x = !volumes keeps them.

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


def register():
    for fn in (help, exit, cd, pwd, dir, volumes, assign, jobs, fg, kill, sync):
        kora.cmd.register(fn)
