# SPDX-License-Identifier: GPL-3.0-or-later
#
# Background jobs (project_doc/koracli-plan.md, step 7a) on the unix port:
# kora.run(..., background=True), capture(background=True) and `!cmd &`
# give Jobs, over a stand-in for _kora's execute, reap, wait and kill (a
# table of programs, ended by the test). kora.jobs(), kora.reap() and what
# the shell reports at the prompt; job.wait() and job.kill(), whose jobs are
# not reported; OS mode's jobs. Their output (step 7b): .output, whole lines
# for the shell (a last line at the end), the shell's report at a prompt and
# its lines above the line being typed. Their input (step 7c): a job that
# reads waits, noted once; fg() and OS mode's fg. _kora.wait, _kora.fg and
# the ports are tested on KoraOS by the smoke step `koracli jobs`.

import kora

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Kora:
    """_kora's programs: execute starts one (pid from 10), end() ends it,
    reap gives the ended ones not yet reaped, wait one's end (a KeyboardInterrupt
    if it never ends), kill ends one with -1; write() is a job writing, held
    until job_output() takes it; reading holds the pids waiting for input,
    and fg(pid) ends one with fg_code, printing what it does."""

    def __init__(self):
        self.next = 10
        self.running = {}  # pid -> argv
        self.ended = {}  # pid -> status, not reaped yet
        self.started = []
        self.serving = False
        self.held = []  # (pid, text)
        self.full = []  # texts wait() returns early with
        self.shown = 0  # jobs_shown() calls
        self.reading = []  # pids whose stdin waits
        self.fg_code = 0

    def waiting(self):
        return [pid for pid in self.reading if pid in self.running]

    def fg(self, pid):
        if pid not in self.running:
            return True, self.ended.pop(pid, None)
        print("<%d in front>" % pid)
        if pid in self.reading:
            self.reading.remove(pid)
        del self.running[pid]
        return True, self.fg_code

    def serve_jobs(self, on):
        self.serving = on

    def write(self, pid, text):
        self.held.append((pid, text))

    def job_output(self):
        got, self.held = self.held, []
        return got

    def jobs_shown(self):
        self.shown += 1

    def execute(self, argv, stdin=None, stdout=None, append=False, core=-1,
                background=False, capture=False, report=False):
        self.started.append((list(argv), background, core, stdin, stdout, append, report))
        if argv[0] == "nosuch":
            raise OSError(2)
        pid = self.next
        self.next += 1
        if not background:
            return (0, "out\n", "") if capture else 0
        self.running[pid] = argv
        if report:
            print("[%d] started" % pid)
        return pid

    def end(self, pid, code):
        del self.running[pid]
        self.ended[pid] = code

    def reap(self):
        got = sorted(self.ended.items())
        self.ended = {}
        return got

    def wait(self, pid):
        if self.full:  # the output held is full: once, with it written
            self.write(pid, self.full.pop(0))
            return False, None
        if pid in self.running:
            raise KeyboardInterrupt  # it would wait for ever: Ctrl+C
        return True, self.ended.pop(pid, None)

    def kill(self, pid):
        if pid not in self.running:
            return False
        self.end(pid, -1)
        return True


k = Kora()
kora._kora = k

# run(background=True): a Job, running; jobs() lists it.
j = kora.run("render", "scene.k", "my file", background=True, core=2)
check(isinstance(j, kora.Job) and j.pid == 10, "run gives a Job: %r" % (j,))
check(j.command == 'render scene.k "my file"', "its command: %r" % j.command)
check(k.started[-1][1:3] == (True, 2), "started in the background on core 2")
check(j.running and j.status is None, "running, no status yet")
check(repr(j) == '[10] running  render scene.k "my file"', "repr: %r" % (j,))
check(kora.jobs() == [j], "jobs(): %r" % kora.jobs())
check(kora.reap() == [], "nothing ended yet")

# It ends: status, no longer in jobs(), reaped once.
k.end(10, 3)
check(not j.running and j.status == 3, "ended with 3")
check(repr(j) == '[10] done, exit 3  render scene.k "my file"', "repr: %r" % (j,))
check(kora.jobs() == [], "not in jobs()")
check(kora.reap() == [j] and kora.reap() == [], "reaped once")
check(j.status == 3, "the status stays")

# capture(background=True) too; the first started is listed first.
a = kora.capture("sleep", 5, background=True)
b = kora.run("sleep", 9, background=True)
check(isinstance(a, kora.Job) and a.command == "sleep 5", "capture gives a Job: %r" % (a,))
check(kora.jobs() == [a, b], "in the order started")

# wait(): its status; Ctrl+C stops the wait, the job goes on.
try:
    b.wait()
    check(False, "a job that never ends: the wait goes on")
except KeyboardInterrupt:
    pass
check(b.running, "still running after Ctrl+C")
k.end(b.pid, 0)
check(b.wait() == 0 and b.status == 0 and not b.running, "waited for: 0")
check(b.wait() == 0, "again: the same")

# kill(): True, its status the kill's; False once it has ended.
check(a.kill() is True and a.status == -1 and not a.running, "killed: %r" % (a,))
check(a.kill() is False, "killed again: False")
check(kora.reap() == [], "waited for or killed: not reported")

# One ending by itself when killed: kill() False, reaped by its wait.
c = kora.run("hello", background=True)
k.end(c.pid, 0)
check(c.kill() is False and c.status == 0, "ended before the kill")
check(kora.reap() == [], "not reported")

# A program _kora started without a Job: one made for its end.
k.running[99] = ["x"]
k.end(99, 7)
got = kora.reap()
check(len(got) == 1 and got[0].pid == 99 and got[0].status == 7 and got[0].command == "",
      "a pid without a Job: %r" % got)
check(repr(got[0]) == "[99] done, exit 7", "repr without a command: %r" % got[0])

# A wrapper is not a job; a program in front gives its status.
kora.cmd.register(lambda *a: "wrapped", "wrapped")
check(kora.run("wrapped", background=True) == "wrapped", "a wrapper runs in front")
check(kora.run("ls") == 0 and kora.status == 0, "in front: the status")

# !cmd & and job = !cmd &, as bang.py translates them.
print("== !sleep 1 &")
check(kora._bang(False, [("sleep",), ("1",)], background=True) is None, "!cmd & gives nothing")
d = kora._bang(True, [("sleep",), ("2",)], background=True)
check(isinstance(d, kora.Job) and d.command == "sleep 2", "job = !cmd &: %r" % (d,))
print("== !nosuch &")
kora._bang(False, [("nosuch",)], background=True)

# The shell's report at the prompt, and OS mode's jobs.
import commands
import shell

print("== jobs")
commands.register()
kora._bang(False, [("jobs",)])  # !jobs: shown
check(kora.run("jobs") == kora.jobs() and len(kora.run("jobs")) == 2, "a list of the Jobs")
kora.run("jobs", "x")
for job in kora.jobs():
    k.end(job.pid, 0)
print("== the prompt's report")
shell.report_jobs()
shell.report_jobs()

# Their output (step 7b): .output keeps it; whole lines wait for the shell,
# a job's last line too once it ends.
kora.serve_jobs(True)
check(k.serving, "serve_jobs")
e = kora.run("chatty", background=True)
f = kora.run("other", background=True)
k.write(e.pid, "one\ntw")
k.write(f.pid, "f1\n")
check(kora.new_output() == "one\nf1\n" and e.output == "one\ntw", "whole lines: %r" % e.output)
check(kora.new_output() == "", "taken")
k.write(e.pid, "o\nthree")
check(kora.new_output() == "two\n", "a line ended later")
k.write(e.pid, "!")
k.end(e.pid, 0)
check(kora.jobs() == [f] and kora.new_output() == "three!\n" and e.output == "one\ntwo\nthree!",
      "its end: the last line: %r" % e.output)
k.write(f.pid, "bye")
k.end(f.pid, 2)
check(f.wait() == 2 and kora.new_output() == "bye\n" and f.output == "f1\nbye", "waited for")
old = kora.OUTPUT_KEPT
kora.OUTPUT_KEPT = 8
g = kora.run("long", background=True)
k.write(g.pid, "0123456789\n")
check(kora.new_output() == "0123456789\n" and g.output == "3456789\n", "the last 8 kept")
# A wait on a job whose output fills what _kora holds: taken, and the wait
# goes on; what is not shown for long, its last whole lines kept.
old_unshown = kora.UNSHOWN_KEPT
kora.UNSHOWN_KEPT = 10
k.full = ["0123\n", "4567\n", "89\n"]
k.end(g.pid, 0)
check(g.wait() == 0 and g.output == "4567\n89\n", "the wait went on: %r" % g.output)
check(kora.new_output() == "[...]\n4567\n89\n", "unshown, trimmed")
kora.OUTPUT_KEPT = old
kora.UNSHOWN_KEPT = old_unshown
k.write(77, "stray\n")
check(kora.new_output() == "stray\n", "from a pid without a Job")
k.running[77] = ["stray"]
k.end(77, 0)
kora.reap()

# The shell: at a prompt the output first, then the ends; while keys are
# awaited, above the line being typed (aside), held while the editor cannot.
class Ed:
    def __init__(self):
        self.on_screen = False
        self.shown = []

    def aside(self, text):
        if self.on_screen:
            return False
        self.shown.append(text)
        return True


print("== the prompt: output, then the ends")
k.shown = 0
h = kora.run("late", background=True)
k.write(h.pid, "last words")
k.end(h.pid, 0)
shell.report_jobs()
ed = Ed()
i = kora.run("typing", background=True)
k.write(i.pid, "a\nb")
shell.show_output(ed)
check(ed.shown == ["a\n"] and not shell.held, "aside: %r" % ed.shown)
check(k.shown == 2, "the writes answered once shown, at the prompt and aside: %d" % k.shown)
ed.on_screen = True
k.write(i.pid, "\nc\n")
shell.show_output(ed)
check(ed.shown == ["a\n"] and shell.held == ["b\nc\n"], "held: %r" % shell.held)
ed.on_screen = False
shell.show_output(ed)
check(ed.shown == ["a\n", "b\nc\n"] and not shell.held, "shown back in the block")
shell.show_output(ed)
check(len(ed.shown) == 2, "nothing new, nothing shown")
i.kill()

# Its input (step 7c): a job that reads waits, said once with the output;
# fg() prints what waited, this job's unended line too, then it runs in
# front; its status, not reported at the prompt.
print("== input")
m = kora.run("ask", "name", background=True)
n = kora.run("quiet", background=True)
k.write(m.pid, "before\nName? ")
k.reading.append(m.pid)
check(m.waiting and not n.waiting, "waiting: %r %r" % (m.waiting, n.waiting))
check(repr(m) == "[%d] waiting for input  ask name" % m.pid, "repr: %r" % (m,))
check(kora.new_output() == "before\n[%d] waiting for input  ask name\n" % m.pid, "noted")
check(kora.new_output() == "", "noted once")
k.write(n.pid, "n1\n")
k.shown = 0
k.fg_code = 4
print("== fg()")
check(m.fg() == 4 and kora.status == 4 and m.status == 4 and not m.running, "fg: its status")
check(k.shown == 1, "what waited shown before")
check(m.output == "before\nName? ", "its output: %r" % m.output)
check(kora.new_output() == "" and m not in kora.reap(), "not reported")
check(m.fg() == 4, "again: the same")
# OS mode's fg: the last waiting, else the last started; a pid; mistakes.
print("== fg")
o = kora.run("other", background=True)
k.reading.append(n.pid)
kora.new_output()
k.fg_code = 0
kora.run("fg")
check(not n.running and o.running, "the one waiting")
kora.run("fg")
check(not o.running, "else the last started")
kora.run("fg")
p = kora.run("p", background=True)
kora.run("fg", "999")
kora.run("fg", "x")
kora.run("fg", str(p.pid))
check(not p.running, "by pid")

# help on a job: its type's entry.
import helptext

print("== help(job)")
helptext.Helper({"d": d})(d)

print("kora jobs: %s" % ("all passed" if not failures else "%d failed" % failures))
