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
#                       Prints "jobprobe: ok".
#   jobprobe.py sleep   prints a line, sleeps a second, prints a word with no
#                       newline after it, then exits with 5.
#   jobprobe.py flood   prints 100000 bytes, then exits.
#   jobprobe.py tick    prints "jobprobe: tick N" for N from 1 to 5, 0.4 s
#                       apart: KoraCLI shows them above the prompt.
#   jobprobe.py ask     asks "jobprobe: name? " and reads a line (step 7c: in
#                       the background the read waits for fg), prints
#                       "jobprobe: hello NAME" and exits with 3.
#
# A failed check prints "jobprobe: FAILED ..." and the script exits with 1.
import sys

import kora
import time


def check(ok, what):
    if not ok:
        print("jobprobe: FAILED", what)
        sys.exit(1)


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
