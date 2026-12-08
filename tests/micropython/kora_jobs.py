# SPDX-License-Identifier: GPL-3.0-or-later
#
# Background jobs (project_doc/koracli-plan.md, step 7a) on the unix port:
# kora.run(..., background=True), capture(background=True) and `!cmd &`
# give Jobs, over a stand-in for _kora's execute, reap, wait and kill (a
# table of programs, ended by the test). kora.jobs(), kora.reap() and what
# the shell reports at the prompt; job.wait() and job.kill(), whose jobs are
# not reported; OS mode's jobs. _kora.wait itself is tested on KoraOS by the
# smoke step `koracli jobs`.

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
    if it never ends), kill ends one with -1."""

    def __init__(self):
        self.next = 10
        self.running = {}  # pid -> argv
        self.ended = {}  # pid -> status, not reaped yet
        self.started = []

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
        if pid in self.running:
            raise KeyboardInterrupt  # it would wait for ever: Ctrl+C
        return self.ended.pop(pid, None)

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
kora.run("jobs")
kora.run("jobs", "x")
for job in kora.jobs():
    k.end(job.pid, 0)
print("== the prompt's report")
shell.report_jobs()
shell.report_jobs()

# help on a job: its type's entry.
import helptext

print("== help(job)")
helptext.Helper({"d": d})(d)

print("kora jobs: %s" % ("all passed" if not failures else "%d failed" % failures))
