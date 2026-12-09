# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for pipes between programs (KoraCLI step 8b2,
# _kora.execute with a list of programs, user/micropython/modkora.c), run
# by the smoke test as `micropython sys:tests/pipeprobe.py`:
#
#   pipeprobe.py         echo | cat, captured; text fed to cat; three
#                        programs; 100000 bytes of text through cat | cat,
#                        unchanged; a file as the first one's stdin; a
#                        reader that ends without reading (echo), which
#                        ends the writer flooding it (its writes fail, and
#                        a break); a program that does not start (its
#                        index in the OSError), the others ended; a
#                        pipeline in the background, waited for, its
#                        first program not left for reap(); one that never
#                        ends, killed with its first program. Prints
#                        "pipeprobe: ok".
#   pipeprobe.py flood   writes lines until a write fails or a break.
#
# A failed check prints "pipeprobe: FAILED ..." and the script exits with 1.
import sys
import time

import _kora


def check(ok, what):
    if not ok:
        print("pipeprobe: FAILED", what)
        sys.exit(1)


if sys.argv[1:] == ["flood"]:
    try:
        while True:
            print("pipeprobe: flood " + "x" * 60)
    except (KeyboardInterrupt, OSError):
        pass
    sys.exit(0)

r = _kora.execute([["echo", "one", "two"], ["cat"]], capture=True)
check(r == (0, "one two\n", ""), "echo | cat: %r" % (r,))

r = _kora.execute(["cat"], text="fed\nto cat\n", capture=True)
check(r == (0, "fed\nto cat\n", ""), "text to cat: %r" % (r,))
r = _kora.execute(["cat"], text="", capture=True)
check(r == (0, "", ""), "no text: %r" % (r,))

alone = _kora.execute(["ls", "/bin"], capture=True)
r = _kora.execute([["ls", "/bin"], ["cat"], ["cat"]], capture=True)
check(r == alone and "hello" in r[1], "ls | cat | cat: %r" % (r,))

big = "".join("line %05d %s\n" % (i, "y" * 40) for i in range(2000))
check(len(big) > 100000, "the big text")
t = time.ticks_ms()
r = _kora.execute([["cat"], ["cat"]], text=big, capture=True)
check(r[0] == 0 and r[1] == big, "big text through cat | cat: %d bytes back" % len(r[1]))
print("pipeprobe: %d bytes in %d ms" % (len(big), time.ticks_diff(time.ticks_ms(), t)))

with open("sys:tests/pipeprobe.py") as f:
    mine = f.read()
r = _kora.execute([["cat"], ["cat"]], stdin="sys:tests/pipeprobe.py", capture=True)
check(r == (0, mine, ""), "< file | cat: %d bytes" % len(r[1]))

r = _kora.execute([["micropython", "sys:tests/pipeprobe.py", "flood"], ["echo", "done"]],
                  capture=True)
check(r[:2] == (1, "done\n"), "the reader's end ends the writer: %r" % (r,))  # echo: argc - 1

try:
    _kora.execute([["echo", "x"], ["cat"], ["nosuch"]], capture=True)
    check(False, "nosuch started")
except OSError as e:
    check(e.args == (2, 2), "the one that did not start: %r" % (e.args,))
check(_kora.reap() == [], "the ones started before it, reaped")

pid = _kora.execute([["echo", "pipeprobe: in the background"], ["cat"]], background=True)
check(_kora.wait(pid) == (True, 0), "the background pipeline waited for")
time.sleep(0.2)
check(_kora.reap() == [], "its first program not left for reap()")

pid = _kora.execute([["micropython", "sys:tests/pipeprobe.py", "flood"], ["conprobe", "hang"]],
                    background=True)
time.sleep(1)
check(_kora.kill(pid), "kill the pipeline")
check(_kora.wait(pid)[0], "its end")
time.sleep(0.5)
check(_kora.reap() == [], "its first program killed with it, reaped")

print("pipeprobe: ok")
