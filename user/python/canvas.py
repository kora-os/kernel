# SPDX-License-Identifier: GPL-3.0-or-later
#
# The canvas (KoraCLI step 5d, spec §10): graphics from Python, which both
# BASICs' words wrap (steps 5e and 5f). A picture of colour indexes on a
# screen of its own, shown through a palette of 256 colours, VGA's to start
# with, and scaled by the screen manager to the display. KoraCLI puts these
# in its namespace:
#
#   mode([width, height])         a new canvas, 320x200 by default: cleared,
#                                 VGA's palette, in front
#   cls()                         cleared to the background colour
#   colour([c][, background=b])   the drawing colour (15, white, at first)
#                                 and the background (0); colour() is it
#   plot(x, y[, c])               a point
#   point(x, y)                   a point's colour, -1 off the canvas
#   line(x1, y1, x2, y2[, c])
#   rect(x, y, w, h[, c][, fill=True])
#   circle(x, y, r[, c][, fill=True])
#   ellipse(x, y, rx, ry[, c][, fill=True])
#   fill(x, y[, c][, border=b])   a flood fill: the area of the start's
#                                 colour (BBC BASIC's FILL), or up to the
#                                 border's colour (GW-BASIC's PAINT)
#   text(s, x, y[, c])            in the 8x8 font, (x, y) its top left
#   set_palette(i, r, g, b)       colour i redefined, everywhere it is drawn;
#                                 set_palette() puts VGA's back
#   palette(i)                    colour i, (r, g, b)
#   show()                        what was drawn, shown now
#   autoshow([on])                whether it shows by itself (on at first)
#   size()                        (width, height), or None before mode()
#   mouse()                       the mouse on the canvas, (x, y, buttons),
#                                 or None before it has moved there
#   close()                       the canvas closed
#
# (0, 0) is the top left. Drawing before mode() opens a 320x200 canvas.
# What is drawn shows by itself, at most 50 times a second (_canvas does it,
# also while Python runs or waits); with autoshow(False) it shows at show(),
# a whole frame at a time.
#
# Keys typed on the canvas go to the console it was opened from (KoraCLI's),
# so ESC, Ctrl+C, input() and BASIC's GET and INKEY$ work while it is in
# front. KoraCLI calls running() before each command and at_prompt() after:
# the canvas comes to front when a command first draws on it, and stays
# there after the command until a key brings KoraCLI back (that key is
# typed at the prompt). Meta+M switches too.

import framebuf
import _canvas

try:
    import _kora
except ImportError:  # on the host (tests/micropython): no console
    _kora = None

WIDTH = 320
HEIGHT = 200

_surface = None
_fb = None
_ink = 15
_paper = 0
_console = None    # the console's screen, which the keys go to
_fronted = False   # brought to front since running()
_prompt = False    # at KoraCLI's prompt: a key brings KoraCLI back


def _colour(c, what="colour"):
    c = int(c)
    if not 0 <= c <= 255:
        raise ValueError("%s %d: not from 0 to 255" % (what, c))
    return c


def _screen():
    """Whether the canvas has a screen (not on the host)."""
    return hasattr(_surface, "open")


def _keys():
    if _console is not None:
        try:
            _surface.keys(_console, _prompt)
        except OSError:
            pass  # the console's screen is gone


def _open():
    global _console, _fronted
    if not _screen():
        return
    if _console is None and _kora is not None:
        _console = _kora.console_screen()
    try:
        _surface.front()
    except OSError:  # no screen yet
        _surface.open("canvas")
    _keys()
    _fronted = True


def _ready():
    """The canvas to draw on: opened at 320x200 if there is none, brought to
    front when a command first draws."""
    global _fronted
    if _surface is None:
        mode()
    elif not _fronted and _screen():
        try:
            _surface.front()
        except OSError:
            pass  # closed, or no screen manager: draw out of sight
        _fronted = True
    return _fb


def _damage(x, y, w, h):
    _surface.damage(x, y, w, h)


def mode(width=WIDTH, height=HEIGHT):
    global _surface, _fb, _ink, _paper
    width, height = int(width), int(height)
    if _surface is None:
        _surface = _canvas.Surface(width, height)
    elif (_surface.width, _surface.height) != (width, height):
        _surface.resize(width, height)  # new indexes, all 0
    _fb = framebuf.FrameBuffer(_surface.buffer, width, height, framebuf.GS8)
    _fb.fill(0)
    _surface.vga()
    _ink, _paper = 15, 0
    _damage(0, 0, width, height)
    _open()
    _surface.flush()


def cls():
    fb = _ready()
    fb.fill(_paper)
    _damage(0, 0, _surface.width, _surface.height)


def colour(c=None, background=None):
    global _ink, _paper
    if c is None and background is None:
        return _ink
    if c is not None:
        _ink = _colour(c)
    if background is not None:
        _paper = _colour(background, "background")
    return None


color = colour


def _c(c):
    return _ink if c is None else _colour(c)


def plot(x, y, c=None):
    x, y = int(x), int(y)
    _ready().pixel(x, y, _c(c))
    _damage(x, y, 1, 1)


def point(x, y):
    if _surface is None:
        return -1
    c = _fb.pixel(int(x), int(y))
    return -1 if c is None else c


def line(x1, y1, x2, y2, c=None):
    x1, y1, x2, y2 = int(x1), int(y1), int(x2), int(y2)
    _ready().line(x1, y1, x2, y2, _c(c))
    _damage(min(x1, x2), min(y1, y2), abs(x2 - x1) + 1, abs(y2 - y1) + 1)


def rect(x, y, w, h, c=None, fill=False):
    x, y, w, h = int(x), int(y), int(w), int(h)
    _ready().rect(x, y, w, h, _c(c), fill)
    _damage(x, y, w, h)


def ellipse(x, y, rx, ry, c=None, fill=False):
    x, y, rx, ry = int(x), int(y), abs(int(rx)), abs(int(ry))
    _ready().ellipse(x, y, rx, ry, _c(c), fill)
    _damage(x - rx, y - ry, 2 * rx + 1, 2 * ry + 1)


def circle(x, y, r, c=None, fill=False):
    ellipse(x, y, r, r, c, fill)


def fill(x, y, c=None, border=None):
    _ready()
    changed = _surface.flood(int(x), int(y), _c(c),
                             None if border is None else _colour(border, "border"))
    if changed is not None:
        _damage(*changed)


def text(s, x, y, c=None):
    s, x, y = str(s), int(x), int(y)
    _ready().text(s, x, y, _c(c))
    _damage(x, y, 8 * len(s), 8)


def set_palette(i=None, r=None, g=None, b=None):
    _ready()
    if i is None:
        _surface.vga()
    elif r is None or g is None or b is None:
        raise TypeError("set_palette(i, r, g, b), or set_palette() for VGA's")
    else:
        _surface.palette(_colour(i), r, g, b)
    _damage(0, 0, _surface.width, _surface.height)  # it shows everywhere


def palette(i):
    _ready()
    return _surface.palette(_colour(i))


def show():
    if _surface is not None:
        _surface.flush()


def autoshow(on=None):
    _ready()
    if on is None:
        return _surface.autoshow()
    _surface.autoshow(on)
    if on:
        _surface.flush()
    return None


def size():
    return None if _surface is None else (_surface.width, _surface.height)


def mouse():
    if _surface is None or not _screen():
        return None
    try:
        return _surface.mouse()
    except OSError:
        return None


def close():
    global _surface, _fb, _fronted
    if _surface is not None:
        _surface.close()
    _surface = _fb = None
    _fronted = False


# KoraCLI's side (shell.py).

def running():
    """A command starts: it brings the canvas to front when it draws, and
    the keys stay the command's."""
    global _fronted, _prompt
    _fronted = False
    was, _prompt = _prompt, False
    if was and _surface is not None:
        _keys()


def at_prompt():
    """The command ended: what it drew shows, and a key on the canvas brings
    KoraCLI back."""
    global _prompt
    _prompt = True
    if _surface is not None:
        _surface.flush()
        _keys()
