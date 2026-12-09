# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for background jobs from Python
# (project_doc/koracli-plan.md, step 7a), run by the smoke test as
# `micropython sys:tests/jobprobe.py`:
#
#   jobprobe.py         kora.run(..., background=True) gives a Job: listed by
#                       kora.jobs(); job.wait() sleeps until a job ends (this
#                       script again, as `jobprobe.py sleep`, exit 5); then
#                       "jobprobe: waiting" and a wait on a job that never ends
#                       (conprobe hang), which the smoke test's Ctrl+C stops
#                       with KeyboardInterrupt, the job still running;
#                       job.kill() ends it, and neither is left for reap().
#                       With kora.serve_jobs (step 7b) the jobs' output comes
#                       here: the sleeper's in .output and new_output(), and
#                       a flood's past what _kora holds (the wait goes on).
#                       What _kora holds for a job survives collections: a
#                       job's text, held while Python allocates and calls
#                       gc.collect(), comes out byte for byte.
#                       Prints "jobprobe: ok".
#   jobprobe.py sleep   prints a line, sleeps a second, prints a word with no
#                       newline after it, then exits with 5.
#   jobprobe.py flood   prints 100000 bytes, then exits.
#   jobprobe.py held    prints HELD_LINES numbered lines in bursts, then exits.
#   jobprobe.py tick    prints "jobprobe: tick N" for N from 1 to 5, 0.4 s
#                       apart: KoraCLI shows them above the prompt.
#   jobprobe.py ask     asks "jobprobe: name? " and reads a line (step 7c: in
#                       the background the read waits for fg), prints
#                       "jobprobe: hello NAME" and exits with 3.
#
# A failed check prints "jobprobe: FAILED ..." and the script exits with 1.
import gc
import sys

import _kora
import kora
import time

HELD_LINES = 64


def check(ok, what):
    if not ok:
        print("jobprobe: FAILED", what)
        sys.exit(1)


def held_line(n):
    return "jobprobe: held %02d %s\n" % (n, chr(ord("a") + n % 26) * (40 + n % 23))


def churn(fill):
    """Allocations enough for collections, the last ones kept: they take the
    blocks a collection freed, and fill them with `fill`."""
    junk = [bytes([fill]) * (48 + n % 300) for n in range(300)]
    gc.collect()
    return junk


if sys.argv[1:] == ["sleep"]:
    print("jobprobe: asleep")
    time.sleep(1)
    print("jobprobe: awake", end="")
    sys.exit(5)
if sys.argv[1:] == ["flood"]:
    line = "x" * 99 + "\n"
    for _ in range(1000):
        print(line, end="")
    sys.exit(0)
if sys.argv[1:] == ["held"]:
    for n in range(HELD_LINES):
        print(held_line(n), end="")
        if n % 8 == 7:
            time.sleep(0.02)
    sys.exit(0)
if sys.argv[1:] == ["ask"]:
    name = input("jobprobe: name? ")
    print("jobprobe: hello", name)
    sys.exit(3)
if sys.argv[1:] == ["tick"]:
    for n in range(1, 6):
        time.sleep(0.4)
        print("jobprobe: tick", n)
    sys.exit(0)

kora.serve_jobs(True)

hang = kora.run("conprobe", "hang", background=True)
check(isinstance(hang, kora.Job) and hang.running and hang.status is None,
      "a running job: %r" % (hang,))
check(hang.command == "conprobe hang", "its command: %r" % hang.command)

sleeper = kora.run("micropython", "sys:tests/jobprobe.py", "sleep", background=True)
check(kora.jobs() == [hang, sleeper], "jobs(): %r" % kora.jobs())
start = time.ticks_ms()
code = sleeper.wait()
took = time.ticks_diff(time.ticks_ms(), start)
check(code == 5 and sleeper.status == 5 and not sleeper.running,
      "waited for: %r, %r, %r" % (code, sleeper, sleeper.output))
check(took >= 500, "the wait slept until its end (%d ms)" % took)
check(kora.jobs() == [hang], "the other still running: %r" % kora.jobs())
check(sleeper.output == "jobprobe: asleep\njobprobe: awake", "its output: %r" % sleeper.output)
check(kora.new_output() == "jobprobe: asleep\njobprobe: awake\n", "shown: its last line ended")

flood = kora.run("micropython", "sys:tests/jobprobe.py", "flood", background=True)
check(flood.wait() == 0, "a flood waited for: %r" % (flood,))
check(len(flood.output) == kora.OUTPUT_KEPT and flood.output.endswith("x\n"),
      "its last %d characters kept: %d" % (kora.OUTPUT_KEPT, len(flood.output)))
check(len(kora.new_output()) == 100000, "all of it to show")

# The job's text is held in _kora (no kora.Job takes it) while we allocate
# and collect, before and after its end; then taken and compared.
held = _kora.execute(["micropython", "sys:tests/jobprobe.py", "held"], background=True)
keep = None
for tries in range(300):
    keep = churn(0x23 + tries % 64)
    time.sleep(0.02)  # served meanwhile
    if any(pid == held for pid, _ in _kora.reap()):
        break
else:
    check(False, "the held job never ended")
for fill in (0x41, 0x5A, 0x7E):
    keep = churn(fill)
taken = "".join(text for pid, text in _kora.job_output() if pid == held)
keep = None
expected = "".join(held_line(n) for n in range(HELD_LINES))
if taken != expected:
    at = 0
    while at < min(len(taken), len(expected)) and taken[at] == expected[at]:
        at += 1
    check(False, "held text after collections: %d bytes, %d expected, apart at %d: %r"
          % (len(taken), len(expected), at, taken[at:at + 24]))

print("jobprobe: waiting")
try:
    hang.wait()
    check(False, "a job that never ends was waited for")
except KeyboardInterrupt:
    pass
check(hang.running, "running after Ctrl+C stopped the wait")
check(hang.kill() and not hang.running and hang.status is not None, "killed: %r" % (hang,))
check(not hang.kill(), "killed again: False")
check(kora.jobs() == [] and kora.reap() == [], "nothing left to report")
print("jobprobe: ok")
