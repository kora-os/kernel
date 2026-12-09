# SPDX-License-Identifier: GPL-3.0-or-later
#
# The `kora` module: KoraOS from Python. Its C part is `_kora`
# (user/micropython/modkora.c: the system, the console, running programs);
# this adds what is better written in Python (KoraCLI step 1c):
#
#   run(cmd, *args, ...)      run a program, its output on the console: its
#                             exit status (also in kora.status)
#   capture(cmd, *args, ...)  run it, its output kept: a str with .status,
#                             .lines and .stderr
#   status                    the last exit status
#   cmd                       wrappers: @kora.cmd.register makes a Python
#                             function the command of its name
#   machine                   the board and its memory map (a Machine)
#   pin(n, ...)               GPIO (the gpio module): pin(n) reads a pin,
#                             pin(n, 1) drives it, pin(n, OUT) and
#                             pin(n, IN, UP) set it up
#
#   row(n), cursor()          the console's text read back: row n's text
#                             (the cursor's row if None), the cursor's
#                             (column, row)
#   screen_line(n)            the line row n is part of, its rows joined
#                             where text wrapped: (first, last, text)
#
# From _kora, memory and machine code (step 4b): peek(a), peek16, peek32 and
# peek64; poke(a, v) and the same sizes; call(code, *args); address(buf);
# and Fault, the exception a fault in them raises.
#
# Both take background=True (start it and return a Job: its end is
# reported at the prompt later), core=N (the core it runs on), stdin="file",
# stdout="file" and append=True. `cmd` is found as a wrapper first, then as
# a program in c:; a path (with / or :) is always the program.
#
#   files(path)               a directory's entries as File objects (.name,
#                             .path, .size, .dir), a Files listing: what
#                             KoraCLI's dir command gives (step 8a)
#   Listing                   a list a command gives (dir, volumes, assign,
#                             jobs), shown as its lines; Volume and Assign
#                             are what volumes and assign list
#
#   Job                       a program in the background (step 7a): .pid,
#                             .command, .running, .status, wait(), kill(),
#                             and in KoraCLI .output (step 7b), .waiting
#                             and fg() (step 7c)
#   jobs()                    the jobs still running
#   reap()                    the jobs that ended since, each given once
#   serve_jobs(on)            background jobs' output to us instead of the
#                             console (KoraCLI turns it on): .output keeps
#                             it, and new_output() gives it to show
#                             (output_shown() once printed)

try:
    from _kora import *
    import _kora
except ImportError:  # on the host (tests/micropython): no system to run on
    _kora = None

status = 0


class Machine:
    """kora.machine: the board (.board, .revision: a Pi's revision code, 0
    on virt), its RAM in bytes (.ram), the Pi's peripheral base
    (.peripherals) and the memory map (.regions, a (base, size, kind) tuple
    each, kind "ram", "code" or "device"). Printed, the map."""

    def __init__(self, info):
        self.board, self.revision, self.ram, self.peripherals, regions = info
        self.regions = [tuple(r) for r in regions]

    def region(self, addr):
        """The (base, size, kind) holding `addr`, or None."""
        for r in self.regions:
            if r[0] <= addr < r[0] + r[1]:
                return r
        return None

    def __repr__(self):
        head = self.board
        if self.revision:
            head += " (revision %x)" % self.revision
        lines = ["%s, %d MB of RAM" % (head, self.ram >> 20)]
        names = {"ram": "RAM", "code": "code", "device": "devices"}
        for base, size, kind in self.regions:
            lines.append("  %08x-%08x  %s" % (base, base + size - 1, names.get(kind, kind)))
        return "\n".join(lines)


machine = Machine(_kora.machine()) if _kora is not None else None

# GPIO (step 4e, the gpio module): pin(n), pin(n, 1), pin(n, OUT),
# pin(n, IN, UP); NoGPIO on a board without it.
import os

from gpio import IN, OUT, UP, DOWN, NoGPIO, Pins

pins = Pins(_kora, machine)
pin = pins.pin


# The console's text read back (step 6b, _kora.row over CON_ROW): what its
# screen shows now, whoever wrote it.

def _read_row(n):
    return _kora.row(n) if _kora is not None else None


def row(n=None):
    """The text of row n of the console's grid (0 at the top; the cursor's
    row if None), as its screen shows it now, the blanks at its end left
    out; None for no such row, or without a console."""
    got = _read_row(-1 if n is None else n)
    return None if got is None else got[0]


def cursor():
    """The cursor's (column, row) on the console, 0 at the top left; None
    without a console."""
    got = _read_row(-1)
    return None if got is None else (got[2], got[3])


def screen_line(n=None, read=_read_row):
    """The line row n (the cursor's if None) is part of: text written past
    a row's end goes on in the next row, and those rows are one line, as on
    a C64. (first row, last row, text), or None. `read(n)` reads a row as
    _kora.row does: (text, wrapped, cursor column, cursor row)."""
    got = read(-1 if n is None else n)
    if got is None:
        return None
    first = got[3] if n is None else n
    while first > 0:
        above = read(first - 1)
        if above is None or not above[1]:
            break
        first -= 1
    parts = []
    last = first
    while True:
        got = read(last)
        if got is None:
            last -= 1
            break
        parts.append(got[0])
        if not got[1]:
            break
        last += 1
    return first, last, "".join(parts)


class Captured(str):
    """What capture() returns: the output, a str, with the exit status
    (.status), its lines (.lines) and the error output (.stderr)."""


def _captured(text, code, stderr):
    result = Captured(text)
    result.status = code
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    result.lines = lines
    result.stderr = stderr
    return result


# Rich results (step 8a): what the built-in commands give, objects in a
# list that shows as the lines the command printed before. Each object's
# str is what it names as an argument (a File its path, a Volume "df0:"),
# so !cat {files} works; each object's listed() is its line.

class Listing(list):
    """A list a command gives: shown (printed, or at the prompt) as its
    items' lines, one each."""

    def __str__(self):
        return "\n".join(_listed(item) for item in self)

    __repr__ = __str__


def _listed(item):
    """An item's line: a str itself, else its listed(), else its repr."""
    if isinstance(item, str):
        return item
    f = getattr(item, "listed", None)
    return f() if f is not None else repr(item)


class File:
    """A directory's entry, as files() and dir give it: .name, .path (the
    directory's path joined), .size in bytes (0 for a directory) and .dir.
    Its str is its path."""

    def __init__(self, name, path, size, is_dir):
        self.name = name
        self.path = path
        self.size = size
        self.dir = is_dir

    def __str__(self):
        return self.path

    def listed(self):
        return self.name + "/" if self.dir else self.name

    def __repr__(self):
        return "<File %s, %s>" % (self.path, "dir" if self.dir else "%d bytes" % self.size)


class Files(Listing):
    """files() and dir's listing: a line each (the directories first, each
    group by name), then how many files, their bytes and directories."""

    def __str__(self):
        names = [f.name + "/" if f.dir else f.name for f in self]
        width = max([len(n) for n in names] + [0])
        lines = [n + " " * (width - len(n)) + " %10s" % ("(dir)" if f.dir else f.size)
                 for n, f in zip(names, self)]
        dirs = sum(1 for f in self if f.dir)
        n, size = len(self) - dirs, sum(f.size for f in self if not f.dir)
        lines.append("%d file%s, %d byte%s, %d director%s" % (
            n, "" if n == 1 else "s", size, "" if size == 1 else "s",
            dirs, "y" if dirs == 1 else "ies"))
        return "\n".join(lines)

    __repr__ = __str__


def _join(path, name):
    if path in ("", "."):
        return name
    return path + name if path[-1] in "/:" else path + "/" + name


def files(path="."):
    """The entries of directory `path` as Files: the directories first, then
    the files, each group by name. OSError if there is no such directory."""
    found = []
    for name in os.listdir(path):
        full = _join(path, name)
        st = os.stat(full)
        is_dir = st[0] & 0o170000 == 0o040000
        found.append(File(name, full, 0 if is_dir else st[6], is_dir))
    found.sort(key=lambda f: (not f.dir, f.name.lower()))
    return Files(found)


class Volume:
    """A volume, as volumes lists it: .device ("df0"), .label (None if it has
    none), .boot and .read_only. Its str is "df0:"."""

    def __init__(self, device, label, boot, read_only):
        self.device = device
        self.label = label
        self.boot = boot
        self.read_only = read_only

    def __str__(self):
        return self.device + ":"

    def listed(self):
        return "%s: %s%s%s" % (self.device, self.label or "(unlabelled)",
                               " [boot]" if self.boot else "",
                               " [read-only]" if self.read_only else "")

    __repr__ = listed


class Assign:
    """An assign, as assign lists it: .name ("c"), .target and .fixed. Its
    str is "c:"."""

    def __init__(self, name, target, fixed):
        self.name = name
        self.target = target
        self.fixed = fixed

    def __str__(self):
        return self.name + ":"

    def listed(self):
        return "%s: = %s%s" % (self.name, self.target, " [fixed]" if self.fixed else "")

    __repr__ = listed


class Commands:
    """kora.cmd: the wrappers, by name (kora.cmd.dir, kora.cmd["dir"])."""

    def __init__(self):
        self._table = {}
        self._pipe = set()

    def register(self, fn=None, name=None, pipe=False):
        """@kora.cmd.register, or kora.cmd.register(fn, "name"): the function
        is the command `name` (its own name by default) from now on. With
        pipe=True (@kora.cmd.register(pipe=True)) it reads a pipe: after a |,
        or with < file, it is called with input= the result before it (a
        wrapper's object, or a program's output, a str), else without."""
        if fn is None:
            return lambda f: self.register(f, name, pipe)
        name = name or fn.__name__
        self._table[name] = fn
        if pipe:
            self._pipe.add(name)
        else:
            self._pipe.discard(name)
        setattr(self, name, fn)
        return fn

    def unregister(self, name):
        del self._table[name]
        self._pipe.discard(name)
        delattr(self, name)

    def reads_pipe(self, name):
        """Whether the wrapper `name` reads a pipe (registered with pipe=True)."""
        return name in self._pipe

    def find(self, name):
        """The wrapper for `name`, or None (always None for a path)."""
        if "/" in name or ":" in name:
            return None
        return self._table.get(name)

    def __getitem__(self, name):
        return self._table[name]

    def names(self):
        return sorted(self._table)


cmd = Commands()


def _execute(name, args, capture, background, core, stdin, stdout, append, report=False):
    return _kora.execute([name] + [str(a) for a in args], stdin=stdin, stdout=stdout,
                         append=append, core=-1 if core is None else core,
                         background=background, capture=capture, report=report)


# Background jobs (step 7a). A program started with background=True is a
# Job, kept in _jobs until its end has been given out: by reap(), which the
# shell reports at the prompt, or to whoever waited for it or killed it.
#
# With serve_jobs(True) (step 7b) their stdout and stderr come to _kora,
# which holds them for _take_output(): each job keeps its own (.output, the
# last OUTPUT_KEPT characters), and its whole lines wait in _unshown until
# new_output() takes them (KoraCLI prints them above the prompt).
#
# Their stdin comes to _kora too (step 7c): a job that reads waits until
# fg() brings it to the front, and new_output() says so once
# ("[12] waiting for input  cmd").

OUTPUT_KEPT = 65536  # of a job's .output
UNSHOWN_KEPT = 262144  # of the lines not shown yet

_jobs = []
_unshown = []


def serve_jobs(on=True):
    """Background jobs started from now on write to us (on) instead of the
    console: KoraCLI's shell turns it on."""
    if _kora is not None:
        _kora.serve_jobs(on)


def _take_output():
    """What the jobs wrote, from _kora, into their Jobs and _unshown."""
    if _kora is None:
        return
    for pid, text in _kora.job_output():
        job = _find(pid)
        if job is None:
            job = Job(pid, "")
        job._add(text)
    for pid in _kora.waiting():
        job = _find(pid)
        if job is not None and not job._noted:
            job._noted = True
            _unshown.append("[%d] waiting for input%s\n" % (pid, job._words()))
    if sum(len(t) for t in _unshown) > UNSHOWN_KEPT:
        # Not shown for long (a wait on a job writing on and on): the last
        # whole lines kept.
        text = "".join(_unshown)[-UNSHOWN_KEPT:]
        _unshown[:] = ["[...]\n", text[text.find("\n") + 1:]]


def output_shown():
    """What new_output() gave has been printed: the jobs whose writes it came
    in go on (they wait, as on a console, until it is shown)."""
    if _kora is not None:
        _kora.jobs_shown()


def new_output():
    """The background jobs' output not shown yet, whole lines (a job's last
    line once it has ended), as one str: "" for none. Print it, then call
    output_shown()."""
    _take_output()
    text = "".join(_unshown)
    _unshown.clear()
    return text


def _command(name, args):
    words = [str(w) for w in (name,) + tuple(args)]
    return " ".join('"%s"' % w if " " in w or not w else w for w in words)


def _collect():
    """The background programs that ended, from _kora.reap(), marked so in
    their Jobs (one started otherwise, by _kora itself, gets a Job here),
    with what they wrote."""
    if _kora is None:
        return
    ended = _kora.reap()
    _take_output()  # what they wrote last: reap() served it
    for pid, code in ended:
        job = _find(pid)
        if job is None:
            job = Job(pid, "")
        job._end(code)


def _find(pid):
    for job in _jobs:
        if job.pid == pid:
            return job
    return None


class Job:
    """A program running in the background, as kora.run(..., background=True)
    and `job = !cmd &` give it: .pid, .command (its words), .running, .status
    (its exit status once it has ended, None until then), wait() for its end
    and kill() to end it. Its end is reported at the prompt ("[12] done, exit
    0") unless it was waited for or killed. In KoraCLI .output is what it
    wrote (stdout and stderr, the last OUTPUT_KEPT characters)."""

    def __init__(self, pid, command):
        self.pid = pid
        self.command = command
        self.output = ""
        self._line = ""  # its last line, not ended yet
        self._status = None
        self._ended = False
        self._noted = False  # said that it waits for input
        _jobs.append(self)

    def _words(self):
        return "  " + self.command if self.command else ""

    def _add(self, text):
        self.output = (self.output + text)[-OUTPUT_KEPT:]
        lines = self._line + text
        cut = lines.rfind("\n") + 1
        if cut:
            _unshown.append(lines[:cut])
        self._line = lines[cut:]

    def _end(self, code):
        self._status = code
        self._ended = True
        if self._line:
            _unshown.append(self._line + "\n")
            self._line = ""

    def _forget(self):
        if self in _jobs:
            _jobs.remove(self)

    @property
    def running(self):
        if not self._ended:
            _collect()
        return not self._ended

    @property
    def status(self):
        if not self._ended:
            _collect()
        return self._status

    def wait(self):
        """Waits for the job to end (Ctrl+C stops waiting, the job goes on):
        its exit status."""
        while not self._ended:
            ended, code = _kora.wait(self.pid)
            _take_output()  # what it wrote: wait() served it
            if not ended:
                continue  # the output held was full: taken, so on
            if code is None:
                _collect()  # reaped meanwhile
                if not self._ended:
                    self._end(None)  # not ours to reap: nothing more to know
            else:
                self._end(code)
        self._forget()
        return self._status

    @property
    def waiting(self):
        """True while it waits to read its stdin: fg() lets it."""
        return self.running and _kora is not None and self.pid in _kora.waiting()

    def fg(self):
        """Brings the job to the front until it ends: what it writes shown at
        once, the keys typed its input, Ctrl+C its break. What the jobs wrote
        before is printed first, this one's last line too (a prompt, say).
        Its exit status, also in kora.status."""
        global status
        _take_output()
        text = "".join(_unshown) + self._line
        _unshown.clear()
        self._line = ""
        print(text, end="")
        output_shown()
        while not self._ended:
            ended, code = _kora.fg(self.pid)
            _take_output()
            if code is None:
                _collect()
                if not self._ended:
                    self._end(None)
            else:
                self._end(code)
        self._forget()
        status = self._status
        return self._status

    def kill(self):
        """Ends the job: True, or False when it had ended already. Its exit
        status is then in .status."""
        if self._ended:
            self._forget()
            return False
        killed = _kora.kill(self.pid)
        self.wait()  # killed, or ending by itself: reaped now either way
        return killed

    def __repr__(self):
        if self.running:
            state = "waiting for input" if self.waiting else "running"
        elif self._status is None:
            state = "ended"
        else:
            state = "done, exit %d" % self._status
        return "[%d] %s%s" % (self.pid, state, self._words())


def jobs():
    """The background jobs still running, the first started first."""
    _collect()
    return [job for job in _jobs if not job._ended]


def reap():
    """The background jobs that ended since it was last called, each once:
    the shell reports them at the prompt."""
    _collect()
    ended = [job for job in _jobs if job._ended]
    for job in ended:
        job._forget()
    return ended


def run(name, *args, background=False, core=None, stdin=None, stdout=None, append=False,
        report=False):
    """Run `name`: a wrapper's result, or the program's exit status (a Job
    with background=True). With report=True a program's end is reported as
    KoraOS's shells do: "[pid] exited with N", or "[pid] started"."""
    global status
    wrapper = cmd.find(name)
    if wrapper is not None:
        return wrapper(*args)
    code = _execute(name, args, False, background, core, stdin, stdout, append, report)
    if background:
        return Job(code, _command(name, args))
    status = code
    return code


def capture(name, *args, background=False, core=None, stdin=None, stdout=None, append=False):
    """Run `name` with its output kept: a wrapper's result, or a Captured
    (a Job with background=True, the output then shown)."""
    global status
    wrapper = cmd.find(name)
    if wrapper is not None:
        return wrapper(*args)
    if background:
        pid = _execute(name, args, False, True, core, stdin, stdout, append)
        return Job(pid, _command(name, args))
    code, out, err = _execute(name, args, True, False, core, stdin, None, False)
    status = code
    return _captured(out, code, err)


# Pipelines (step 8b): a | b | c. A wrapper's result goes on as it is (a
# list of Files, say), a program's output as text (a Captured); a wrapper
# after a | reads it (registered with pipe=True), and so does the first
# one with < file. Programs next to each other run together, joined by
# _kora's pipes (step 8b2), a wrapper's result before them their stdin as
# text (as it would be shown). The last result is shown, kept (x = !a | b)
# or written with > file; with & the programs at the end run in the
# background, what comes before them first.


def _runs(stages):
    """The stages as runs: ("wrapper", argv), or ("programs", [argv, ...])
    for programs next to each other."""
    runs = []
    for argv in stages:
        if cmd.find(argv[0]) is not None:
            runs.append(("wrapper", argv))
        elif runs and runs[-1][0] == "programs":
            runs[-1][1].append(argv)
        else:
            runs.append(("programs", [argv]))
    return runs


def _programs(argvs, text, capture, background, core, stdin, stdout, append, report=False):
    return _kora.execute([[str(a) for a in argv] for argv in argvs], text=text, stdin=stdin,
                         stdout=stdout, append=append, core=-1 if core is None else core,
                         background=background, capture=capture, report=report)


def _as_text(value):
    """What a wrapper's result gives a program to read: as it is shown."""
    if value is None or isinstance(value, str):
        return value or ""
    text = str(value)
    return text + "\n" if text else ""


def _pipeline(stages, capturing, stdin, stdout, append, core, background=False,
              report=False):
    """Run the stages; the last result kept (capturing), written to stdout,
    or shown. Each stage is checked before any runs."""
    global status
    for i, argv in enumerate(stages):
        name = argv[0]
        if cmd.find(name) is not None and (i > 0 or stdin is not None) and \
                not cmd.reads_pipe(name):
            print("koracli: %s does not read %s" % (name, "a pipe" if i else "a file"))
            return None
    if background and cmd.find(stages[-1][0]) is not None:
        print("koracli: a pipeline in the background ends with a program")
        return None
    runs = _runs(stages)
    value = None
    for r, (kind, what) in enumerate(runs):
        last = r == len(runs) - 1
        if kind == "wrapper":
            name, args = what[0], what[1:]
            if r == 0 and stdin is not None:
                try:
                    with open(stdin) as f:
                        text = f.read()
                except OSError:
                    print("koracli: cannot open %s" % stdin)
                    return None
                value = cmd.find(name)(*args, input=text)
            elif r > 0:
                value = cmd.find(name)(*args, input=value)
            else:
                value = cmd.find(name)(*args)
            continue
        text = _as_text(value) if r > 0 else None
        into = stdin if r == 0 else None
        try:
            if last and background:
                pid = _programs(what, text, False, True, core, into, stdout, append, report)
                job = Job(pid, " | ".join(_command(a[0], a[1:]) for a in stages))
                return job if capturing else None
            if last and not capturing:
                status = _programs(what, text, False, False, core, into, stdout, append, report)
                return None
            code, out, err = _programs(what, text, True, False, core, into, None, False)
        except OSError as e:
            k = e.args[1] if len(e.args) > 1 else 0
            if core is not None:
                print("koracli: cannot run %s on cpu %d (no such program, or no such core)"
                      % (what[k][0], core))
            else:
                print("koracli: no such program: %s" % what[k][0])
            return None
        status = code
        if err:
            print(err, end="" if err.endswith("\n") else "\n")
        value = _captured(out, code, err)
    if capturing:
        return value
    text = "" if value is None else str(value)
    if stdout is None:
        if text:
            print(text)  # an empty list shows nothing
        return None
    try:
        with open(stdout, "a" if append else "w") as f:
            if text:
                f.write(text + "\n")
        sync = getattr(os, "sync", None)
        if sync is not None:
            sync()
    except OSError:
        print("koracli: cannot write %s" % stdout)
    return None


# What KoraCLI's `!` lines become (sys:koracli/bang.py): the command's words
# as pieces, literal text and (value,) for {expr}, put together here.

def _word(pieces):
    """One word: its pieces joined, a value as str(value)."""
    parts = []
    for p in pieces:
        if isinstance(p, tuple):
            if isinstance(p[0], (list, tuple)):
                raise TypeError("a list in {} can only stand alone as an argument")
            parts.append(str(p[0]))
        else:
            parts.append(p)
    return "".join(parts)


def _argv(words):
    """The arguments of `words`: a lone {list} gives one argument per item."""
    argv = []
    for pieces in words:
        if len(pieces) == 1 and isinstance(pieces[0], tuple) and \
                isinstance(pieces[0][0], (list, tuple)):
            argv.extend(str(v) for v in pieces[0][0])
        else:
            argv.append(_word(pieces))
    return argv


def _bang(capturing, words, stdin=None, stdout=None, append=False, background=False,
          core=None, report=False, pipe=None):
    """A command line typed with ! (or in OS mode, with report=True): the
    output captured or not; a background job's start reported; a program
    that cannot run said so, as KoraOS's shells say it."""
    argv = _argv(words)
    if not argv:
        raise ValueError("no command")
    stages = [argv] + [_argv(w) for w in (pipe or ())]
    for a in stages:
        if not a:
            raise ValueError("no command")
        if len(a) > 16:
            print("koracli: too many arguments")
            return None
    stdin = _word(stdin) if stdin is not None else None
    stdout = _word(stdout) if stdout is not None else None
    if len(stages) > 1 or (cmd.find(argv[0]) is not None and not background):
        return _pipeline(stages, capturing, stdin, stdout, append, core, background,
                         report or background)
    try:
        if capturing:
            return capture(argv[0], *argv[1:], background=background, core=core,
                           stdin=stdin, stdout=stdout, append=append)
        result = run(argv[0], *argv[1:], background=background, core=core, stdin=stdin,
                     stdout=stdout, append=append, report=report or background)
    except OSError:
        if core is not None:
            print("koracli: cannot run %s on cpu %d (no such program, or no such core)"
                  % (argv[0], core))
        else:
            print("koracli: no such program: %s" % argv[0])
        return None
    if cmd.find(argv[0]) is not None and result is not None:
        text = str(result)  # a wrapper's result is shown; a program's status is not
        if text:
            print(text)  # an empty list shows nothing
    return None
