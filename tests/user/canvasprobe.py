# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for the palette surface (project_doc/koracli-plan.md,
# step 5c), run by the smoke test as `micropython sys:tests/canvasprobe.py`:
#
#   drawn      a 320x200 surface drawn with framebuf: VGA blue all over, a
#              white box flood filled red, a block of colour 40 redefined
#              as 0x1280FE, yellow text
#   shown      on a screen of its own, which the manager scales 3 times on
#              a 1024x768 display (the smoke test takes a screendump); then
#              it waits for a break (Meta+M to KoraCLI, Ctrl+C)
#   resized    to 160x100, shown again; closed, after which show() fails
#
# Each case prints "canvasprobe: CASE ..."; at the end "canvasprobe: all
# passed". A failed check prints "canvasprobe: FAILED ..." and the script
# exits with 1.
import sys
import time

import framebuf
import _canvas


def check(ok, what):
    if not ok:
        print("canvasprobe: FAILED", what)
        sys.exit(1)


def raises(exc, fn, *args):
    try:
        fn(*args)
    except exc as e:
        return str(e)
    check(False, "%r%r raised no %s" % (fn, args, exc.__name__))


s = _canvas.Surface(320, 200)
check(raises(OSError, s.show).find("open()") >= 0, "show() with no screen")
fb = framebuf.FrameBuffer(s.buffer, s.width, s.height, framebuf.GS8)
fb.fill(1)
fb.rect(20, 20, 120, 80, 15)
filled = s.flood(80, 60, 4)
check(filled == (21, 21, 118, 78), "the box's inside: %r" % (filled,))
fb.fill_rect(180, 20, 120, 80, 40)
s.palette(40, 0x12, 0x80, 0xFE)
fb.text("KORA", 20, 150, 14)
print("canvasprobe: drawn 320x200")

s.open("canvasprobe")
check(raises(OSError, s.open).find("already") >= 0, "a second open()")
s.show()
print("canvasprobe: shown on a screen of its own, waiting for a break")
try:
    for _ in range(600):
        time.sleep(0.05)
    check(False, "no break came in 30 seconds")
except KeyboardInterrupt:
    pass

s.resize(160, 100)
check(s.width == 160 and len(s.buffer) == 160 * 100 and max(s.buffer) == 0, "the new indexes")
fb = framebuf.FrameBuffer(s.buffer, s.width, s.height, framebuf.GS8)
fb.fill(2)
s.show(10, 10, 20, 20)
s.show()
s.close()
check(raises(OSError, s.show).find("open()") >= 0, "show() after close()")
s.close()
print("canvasprobe: resized to 160x100, shown, closed")
print("canvasprobe: all passed")
