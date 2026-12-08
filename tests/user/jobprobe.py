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
#                       Prints "jobprobe: ok".
#   jobprobe.py sleep   sleeps a second, then exits with 5.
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
    time.sleep(1)
    sys.exit(5)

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
      "waited for: %r, %r" % (code, sleeper))
check(took >= 500, "the wait slept until its end (%d ms)" % took)
check(kora.jobs() == [hang], "the other still running: %r" % kora.jobs())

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
