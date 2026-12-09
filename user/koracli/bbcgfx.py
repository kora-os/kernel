# SPDX-License-Identifier: GPL-3.0-or-later
#
# BBC BASIC's graphics (KoraCLI step 5f, docs/koracli.md): BASIC V's, over
# the canvas (sys:python/canvas.py), which Python and Classic BASIC draw on
# too. bbc.py parses the statements; each is what BBC BASIC makes of it, a
# VDU sequence, and this module is the VDU driver they go through. It is
# loaded when a program first draws or sends VDU codes.
#
#   MODE n                  VDU 22: a canvas of mode n's size, cleared
#   GCOL [a,] c             VDU 18: the colour (c from 128, the background)
#                           and how it is plotted (a: 0 set, 1 OR, 2 AND,
#                           3 EOR, 4 invert, 5 nothing, 6 AND NOT, 7 OR NOT)
#   COLOUR c                VDU 17: the text's colour, as the canvas shows it
#   COLOUR l, p             VDU 19: colour l is the BBC's colour p (0 to 15)
#   COLOUR l, r, g, b       VDU 19, l, 16, r, g, b
#                           With no canvas (text, as in MODE 7) VDU 19 is the
#                           text's: 16 colours of its own, which COLOUR c
#                           takes (the text in colour l takes the new one
#                           from then on); it opens no canvas.
#   CLG                     VDU 16: the canvas cleared to the background
#   ORIGIN x, y             VDU 29
#   PLOT k, x, y            VDU 25; MOVE, DRAW, POINT, FILL, LINE, CIRCLE,
#                           ELLIPSE and RECTANGLE are PLOTs
#   VDU 5, VDU 4            text at the graphics cursor, or at the text's
#
# Coordinates are graphics units, 1280 across the canvas whatever its size,
# as many up as keep them square (1024 on a 5:4 canvas), from the bottom
# left (moved by ORIGIN). They wrap at 16 bits, as VDU 25 sends them, which
# also keeps framebuf's loops short. The driver keeps the last three points
# visited, which triangles, circles, arcs and ellipses are drawn from.
#
# Every canvas has 256 colour indexes. A mode's 2, 4 or 16 colours are the
# first ones, BBC BASIC's (colour numbers wrap at them); its 256 are VGA's,
# as Python's canvas has. Pixels are square, so a mode whose pixels were
# not has the finer of its two resolutions (MODE 0 is 640x512).

import math

import framebuf

import canvas
from basic import BasicError
from classicgfx import quadrant

BAD_MODE = "Bad MODE"
NO_SCREEN = "No screen"

UNITS = 1280  # across, whatever the canvas's width

# Mode: (width, height, colours). 3, 6 and 7 are text: the canvas closed.
MODES = {
    0: (640, 512, 2), 1: (320, 256, 4), 2: (320, 256, 16), 4: (320, 256, 2),
    5: (320, 256, 4), 8: (640, 512, 4), 9: (320, 256, 16), 10: (320, 256, 256),
    11: (640, 500, 4), 12: (640, 512, 16), 13: (320, 256, 256), 14: (640, 500, 16),
    15: (640, 512, 256), 18: (640, 512, 2), 19: (640, 512, 4), 20: (640, 512, 16),
    21: (640, 512, 256), 25: (640, 480, 2), 26: (640, 480, 4), 27: (640, 480, 16),
    28: (640, 480, 256),
}
TEXT_MODES = (3, 6, 7)
DEFAULT_MODE = 12  # drawing with no canvas opens it

# The BBC's colours, 0 to 7; 8 to 15 flashed between two of them, and show
# here as the first, steady.
BBC = ((0, 0, 0), (255, 0, 0), (0, 255, 0), (255, 255, 0),
       (0, 0, 255), (255, 0, 255), (0, 255, 255), (255, 255, 255)) * 2
# A mode's colours, as its palette starts; 256 is VGA's.
PALETTES = {
    2: (BBC[0], BBC[7]),
    4: (BBC[0], BBC[1], BBC[3], BBC[7]),
    16: BBC,
}
INK = {2: 1, 4: 3, 16: 7, 256: 15}  # the colour a mode draws in at first

# VDU codes that take bytes after them, and how many.
VDU_BYTES = {1: 1, 17: 1, 18: 2, 19: 5, 22: 1, 23: 9, 24: 8, 25: 5, 28: 4, 29: 4, 31: 2}

# _canvas's combine operations.
SET, OR, AND, EOR = 0, 1, 2, 3

TWO_PI = 2 * math.pi


def word(v):
    """A coordinate as VDU 25 sends it: 16 bits, signed."""
    v = int(v) & 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


class Graphics:
    """BBC BASIC's VDU driver for the canvas: the graphics cursor and the
    points before it, the origin, GCOL's actions, VDU 5, and the bytes of a
    VDU sequence not complete yet. `out` is BASIC's output (basic.Output,
    which keeps the column), `raw` sends terminal codes past it."""

    def __init__(self, out, raw, cv=canvas):
        self.cv = cv
        self.out = out
        self.raw = raw
        self.size = None  # the canvas's size as this driver last drew on it
        self.colours = 256
        self.mask = None  # a shape plotted with an action: drawn here first
        self.mask_fb = None
        self.queue = []  # a VDU sequence's bytes so far
        self.text_colours()
        self.reset()

    def text_colours(self):
        """The text's colours as they start: the terminal's own, and the
        text's palette with no canvas, the BBC's."""
        self.text_now = [None, None]  # COLOUR's last foreground and background
        self.text_palette = list(BBC)

    def reset(self):
        self.origin = (0, 0)
        self.points = [(0, 0), (0, 0), (0, 0)]  # two back, one back, the cursor
        self.actions = [0, 0]  # GCOL's, for the foreground and the background
        self.vdu5 = False

    # The canvas.

    def sync(self):
        """The canvas opened as DEFAULT_MODE's when there is none (the
        origin, the points and VDU 5 kept), or taken as it is, with 256
        colours, when Python or Classic BASIC changed it."""
        size = self.cv.size()
        if size is None:
            self.open_mode(DEFAULT_MODE)
        elif size != self.size:
            self.size = size
            self.colours = 256
            self.mask = self.mask_fb = None

    def ready(self):
        """The canvas's framebuf to draw on, the canvas brought to front."""
        self.sync()
        try:
            return self.cv._ready()
        except OSError:
            raise BasicError(NO_SCREEN)

    def open_mode(self, n):
        w, h, colours = MODES[n]
        try:
            self.cv.mode(w, h)
        except OSError:
            raise BasicError(NO_SCREEN)
        except MemoryError:
            raise BasicError("No room")
        for i, rgb in enumerate(PALETTES.get(colours, ())):
            self.cv._surface.palette(i, *rgb)
        self.size = (w, h)
        self.colours = colours
        self.mask = self.mask_fb = None
        self.cv.colour(INK[colours], background=0)
        self.actions = [0, 0]

    def scale(self):
        return UNITS / self.size[0]

    def pixel(self, p):
        """A point in graphics units (the origin added) as the pixel it is
        in, (0, 0) the top left."""
        s = self.scale()
        return int(p[0] // s), self.size[1] - 1 - int(p[1] // s)

    def logical(self, c):
        """A colour number as the mode's colour: it wraps at their number."""
        colours = self.colours if self.cv.size() == self.size else 256
        return int(c) % colours

    def pen(self, how):
        """PLOT's colour (k AND 3: 1 the foreground, 2 the inverse, 3 the
        background) as (op, value), or None to plot nothing."""
        top = self.colours - 1
        if how == 2:
            return EOR, top
        c = self.cv.colour() if how == 1 else self.cv._paper
        a = self.actions[0 if how == 1 else 1] & 7
        if a == 5:
            return None
        if a == 4:
            return EOR, top
        if a == 6:
            return AND, ~c & top
        if a == 7:
            return OR, ~c & top
        return a, c

    def paint(self, pen, draw, box=None):
        """A shape plotted: draw(fb, c) draws it, in the canvas's framebuf
        itself when the colour is set, else in the mask, combined into the
        canvas inside `box` (x, y, w, h in pixels, all of it by default)."""
        if pen is None:
            return
        fb = self.cv._fb
        w, h = self.size
        x, y, bw, bh = box if box is not None else (0, 0, w, h)
        x0, y0 = max(x, 0), max(y, 0)
        x1, y1 = min(x + bw, w), min(y + bh, h)
        op, value = pen
        if op == SET:
            draw(fb, value)
        else:
            if self.mask is None:
                self.mask = bytearray(w * h)
                self.mask_fb = framebuf.FrameBuffer(self.mask, w, h, framebuf.GS8)
            draw(self.mask_fb, 1)
            if x0 < x1 and y0 < y1:
                self.cv._surface.combine(self.mask, x0, y0, x1 - x0, y1 - y0, op, value & 255)
            else:
                self.mask_fb.fill(0)  # drawn off the canvas: nothing to keep
        if x0 < x1 and y0 < y1:
            self.cv._damage(x0, y0, x1 - x0, y1 - y0)

    # VDU: the bytes sent, one at a time.

    def vdu(self, data):
        for b in data:
            b &= 255
            q = self.queue
            if q:
                q.append(b)
                if len(q) > VDU_BYTES[q[0]]:
                    self.queue = []
                    self.code(q[0], q[1:])
            elif b in VDU_BYTES:
                q.append(b)
            else:
                self.code(b, ())

    def code(self, c, a):
        if c >= 32 and c != 127 or c in (8, 9, 10, 11, 13, 30, 127):
            self.char(c)
        elif c == 4:
            self.vdu5 = False
        elif c == 5:
            self.vdu5 = True
        elif c == 7:
            self.raw("\x07")
        elif c == 12:
            if self.vdu5:
                self.clg()
            else:
                self.cls()
        elif c == 16:
            self.clg()
        elif c == 17:
            self.text_colour(a[0])
        elif c == 18:
            self.gcol(a[0], a[1])
        elif c == 19:
            self.palette(a[0], a[1], a[2], a[3], a[4])
        elif c == 20:
            self.default_colours()
        elif c == 22:
            self.mode(a[0])
        elif c == 23:
            if a[0] == 1:  # the text cursor off (0) or on
                self.raw("\x1b[?25h" if a[1] else "\x1b[?25l")
        elif c == 25:
            self.plot(a[0], a[1] | a[2] << 8, a[3] | a[4] << 8)
        elif c == 29:
            self.set_origin(a[0] | a[1] << 8, a[2] | a[3] << 8)
        elif c == 31:
            self.raw("\x1b[%d;%dH" % (a[1] + 1, a[0] + 1))
        # 0 to 3, 6, 14, 15, 21, 26 and 27 do nothing here; 1, 24 and 28
        # (the printer, the windows) take their bytes and do nothing.

    def char(self, c):
        """A character or a cursor move: at the text cursor, or with VDU 5
        at the graphics cursor."""
        out = self.out
        if self.vdu5:
            if c == 10:  # down a line, staying in its column
                self.ready()
                x, y = self.points[2]
                self.points[2] = (x, word(y - 8 * self.scale()))
            else:
                self.text(chr(c))
        elif c == 8:
            self.raw("\b")
            out.col = max(out.col - 1, 0)
        elif c == 9:
            self.raw("\x1b[C")
        elif c == 10:
            self.raw("\x1bD")  # down, scrolling at the bottom
        elif c == 11:
            self.raw("\x1bM")
        elif c == 13:
            self.raw("\r")
            out.col = 0
        elif c == 30:
            self.raw("\x1b[H")
            out.col = 0
        elif c == 127:
            self.raw("\b \b")
            out.col = max(out.col - 1, 0)
        else:
            out.write(chr(c))

    def text(self, s):
        """VDU 5's text: each character drawn in the 8x8 font, its top left
        at the graphics cursor, in the foreground colour and action; BASIC's
        newline is CR and LF, from the canvas's left edge down a line."""
        self.ready()
        cell = 8 * self.scale()
        x, y = self.points[2]
        for ch in s:
            if ch == "\n":
                x, y = 0, y - cell
            elif ch == "\r":
                x = 0
            elif ch == "\b":
                x -= cell
            elif ch == "\t":
                x += cell
            elif ch == "\x0b":
                y += cell
            elif ch == "\x1e":
                x, y = 0, self.size[1] * self.scale() - 1
            elif ch == "\x7f":
                x -= cell
                px, py = self.pixel((x, y))
                self.paint(self.pen(3), lambda f, c: f.fill_rect(px, py, 8, 8, c), (px, py, 8, 8))
            elif ch >= " ":
                px, py = self.pixel((x, y))
                self.paint(self.pen(1), lambda f, c: f.text(ch, px, py, c), (px, py, 8, 8))
                x += cell
        self.points[2] = (word(x), word(y))

    # The statements, as VDU codes do them.

    def cls(self):
        self.raw("\x1b[2J\x1b[H")
        self.out.col = 0

    def mode(self, n):
        n = int(n)
        self.reset()
        if n in TEXT_MODES:
            self.cv.close()
            self.size = None
            self.colours = 256
        elif n in MODES:
            self.open_mode(n)
        else:
            raise BasicError(BAD_MODE)
        self.raw("\x1b[39;49m")
        self.text_colours()
        self.cls()

    def gcol(self, a, c):
        self.ready()
        c = int(c)
        if c & 128:
            self.cv.colour(background=self.logical(c & 127))
            self.actions[1] = int(a)
        else:
            self.cv.colour(self.logical(c))
            self.actions[0] = int(a)

    def clg(self):
        self.ready()
        self.paint(self.pen(3), lambda f, c: f.fill(c))

    def set_origin(self, x, y):
        self.origin = (word(x), word(y))

    def default_colours(self):
        """VDU 20: the text's colours, and the canvas's colours, actions
        and palette as its mode starts them."""
        self.raw("\x1b[39;49m")
        self.text_colours()
        if self.cv.size() is None:
            return
        self.ready()
        if self.colours < 256:
            for i, rgb in enumerate(PALETTES[self.colours]):
                self.cv.set_palette(i, *rgb)
        else:
            self.cv.set_palette()
        self.cv.colour(INK[self.colours], background=0)
        self.actions = [0, 0]

    def palette(self, l, p, r, g, b):
        """VDU 19: colour l is the BBC's colour p, or with p 16, (r, g, b),
        the canvas's, or with none the text's. p 24 (the border) and the
        flashing ones' halves (17, 18) do nothing."""
        if p == 16:
            rgb = (r & 255, g & 255, b & 255)
        elif p < 16:
            rgb = BBC[p]
        else:
            return
        if self.cv.size() is None:
            self.text_palette[l & 15] = rgb
        else:
            self.ready()
            self.cv.set_palette(self.logical(l), *rgb)
        for i, c in enumerate(self.text_now):  # the text in colour l: the new one
            if c is not None and self.same(c, l):
                self.show_text_colour(i, c)

    def same(self, a, b):
        """Whether colour numbers a and b are one colour, the canvas's or
        with none the text's."""
        if self.cv.size() is None:
            return a & 15 == b & 15
        return self.logical(a) == self.logical(b)

    def text_colour(self, c):
        """VDU 17: the text's colour (from 128 its background), as the
        canvas shows that colour, or the text's palette with no canvas."""
        i = 1 if c & 128 else 0
        self.text_now[i] = c & 127
        self.show_text_colour(i, c & 127)

    def show_text_colour(self, i, c):
        s = self.cv._surface
        rgb = self.text_palette[c & 15] if s is None else s.palette(self.logical(c))
        self.raw("\x1b[%d;2;%d;%d;%dm" % ((48 if i else 38,) + tuple(rgb)))

    def point(self, x, y):
        """POINT(x, y): the colour there, -1 off the canvas or with none."""
        if self.cv.size() is None:
            return -1
        self.sync()
        fb = self.cv._fb
        px, py = self.pixel((word(x + self.origin[0]), word(y + self.origin[1])))
        c = fb.pixel(px, py)
        return -1 if c is None else c

    # PLOT.

    def plot(self, k, x, y):
        k &= 255
        self.ready()
        x, y = word(x), word(y)
        p = self.points
        if k & 4:
            new = (word(x + self.origin[0]), word(y + self.origin[1]))
        else:
            new = (word(p[2][0] + x), word(p[2][1] + y))
        p[0], p[1], p[2] = p[1], p[2], new
        group, how = k & 0xF8, k & 3
        if group == 0xB8:
            if how == 1:
                self.block(True)
            elif how > 1:
                self.block(False)
            return
        if how == 0 or group >= 0xD0:
            return  # a move; fonts and sprites draw nothing here
        pen = self.pen(how)
        if group < 0x40:
            self.line(pen, group)
        elif group == 0x40:
            px, py = self.pixel(new)
            self.paint(pen, lambda f, c: f.pixel(px, py, c), (px, py, 1, 1))
        elif group in (0x48, 0x58, 0x68, 0x78):
            self.line_fill(pen, group)
        elif group == 0x50:
            self.convex(pen, [self.pixel(q) for q in p])
        elif group == 0x60:
            self.rectangle(pen, p[1], p[2])
        elif group == 0x70:
            fourth = (p[0][0] - p[1][0] + p[2][0], p[0][1] - p[1][1] + p[2][1])
            self.convex(pen, [self.pixel(q) for q in (p[0], p[1], p[2], fourth)])
        elif group in (0x80, 0x88):
            self.flood(pen, group == 0x88)
        elif group in (0x90, 0x98):
            self.circle(pen, group == 0x98)
        elif group in (0xA0, 0xA8, 0xB0):
            self.arc(pen, group)
        elif group in (0xC0, 0xC8):
            self.ellipse(pen, group == 0xC8)

    def line(self, pen, group):
        """Groups 0 to 56: from the point before to the cursor, solid or
        dotted (every other pixel), without its first or last point."""
        x0, y0 = self.pixel(self.points[1])
        x1, y1 = self.pixel(self.points[2])
        first = group in (0x20, 0x28, 0x30, 0x38)
        last = group in (0x08, 0x18, 0x28, 0x38)
        dotted = group in (0x10, 0x18, 0x30, 0x38)
        box = (min(x0, x1), min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1)
        if not (first or last or dotted):
            self.paint(pen, lambda f, c: f.line(x0, y0, x1, y1, c), box)
            return

        def draw(f, c):
            dx, dy = abs(x1 - x0), -abs(y1 - y0)
            sx, sy = (1 if x1 > x0 else -1), (1 if y1 > y0 else -1)
            err = dx + dy
            x, y, n = x0, y0, 0
            while True:
                end = x == x1 and y == y1
                if not (first and n == 0 or last and end or dotted and n & 1):
                    f.pixel(x, y, c)
                if end:
                    return
                n += 1
                e2 = 2 * err
                if e2 >= dy:
                    err += dy
                    x += sx
                if e2 <= dx:
                    err += dx
                    y += sy
        self.paint(pen, draw, box)

    def line_fill(self, pen, group):
        """Groups 72 to 120: along the cursor's row, left and right (72,
        104) or right only (88, 120), over the background (72), up to it
        (88), up to the foreground (104) or over it (120)."""
        fb = self.cv._fb
        w = self.size[0]
        x, y = self.pixel(self.points[2])
        if not (0 <= x < w and 0 <= y < self.size[1]):
            return
        target = self.cv._paper if group in (0x48, 0x58) else self.cv.colour()
        over = group in (0x48, 0x78)  # fills what is the target, else what is not

        def fills(i):
            return (fb.pixel(i, y) == target) == over

        if not fills(x):
            return
        left = right = x
        while right + 1 < w and fills(right + 1):
            right += 1
        if group in (0x48, 0x68):
            while left > 0 and fills(left - 1):
                left -= 1
        self.paint(pen, lambda f, c: f.hline(left, y, right - left + 1, c),
                   (left, y, right - left + 1, 1))

    def rectangle(self, pen, a, b):
        x0, y0 = self.pixel(a)
        x1, y1 = self.pixel(b)
        x0, x1 = min(x0, x1), max(x0, x1)
        y0, y1 = min(y0, y1), max(y0, y1)
        box = (x0, y0, x1 - x0 + 1, y1 - y0 + 1)
        self.paint(pen, lambda f, c: f.fill_rect(*box, c), box)

    def outline(self, pen, a, b):
        """RECTANGLE's edges, each pixel plotted once."""
        x0, y0 = self.pixel(a)
        x1, y1 = self.pixel(b)
        x0, x1 = min(x0, x1), max(x0, x1)
        y0, y1 = min(y0, y1), max(y0, y1)
        box = (x0, y0, x1 - x0 + 1, y1 - y0 + 1)
        self.paint(pen, lambda f, c: f.rect(*box, c), box)

    def convex(self, pen, pts):
        shape = self.convex_shape(pts)
        if shape is not None:
            self.paint(pen, *shape)

    def convex_shape(self, pts):
        """A convex polygon filled, each row from its leftmost edge to its
        rightmost, the edges included: (draw, box) for paint, or None when
        it is off the canvas."""
        h = self.size[1]
        ys = [q[1] for q in pts]
        top, bottom = max(min(ys), 0), min(max(ys), h - 1)
        if top > bottom:
            return None
        lo = [None] * (bottom - top + 1)
        hi = [None] * (bottom - top + 1)

        def mark(row, x):
            i = row - top
            if lo[i] is None or x < lo[i]:
                lo[i] = x
            if hi[i] is None or x > hi[i]:
                hi[i] = x

        n = len(pts)
        for j in range(n):
            (ax, ay), (bx, by) = pts[j], pts[(j + 1) % n]
            if top <= ay <= bottom:
                mark(ay, ax)
            if ay == by:
                if top <= ay <= bottom:
                    mark(ay, bx)
                continue
            r0, r1 = max(min(ay, by), top), min(max(ay, by), bottom)
            for row in range(r0, r1 + 1):
                mark(row, round(ax + (row - ay) * (bx - ax) / (by - ay)))
        xs = [q[0] for q in pts]
        box = (min(xs), top, max(xs) - min(xs) + 1, bottom - top + 1)

        def draw(f, c):
            for i in range(len(lo)):
                if lo[i] is not None:
                    f.hline(lo[i], top + i, hi[i] - lo[i] + 1, c)
        return draw, box

    def flood(self, pen, to_foreground):
        """FILL: 128 fills the background's area around the cursor (with
        the action: the area is all one colour), 136 everything up to the
        foreground's colour (in the colour itself)."""
        if pen is None:
            return
        x, y = self.pixel(self.points[2])
        s = self.cv._surface
        if to_foreground:
            changed = s.flood(x, y, pen[1] & 255, self.cv.colour())
        else:
            bg = self.cv._paper
            if self.cv._fb.pixel(x, y) != bg:
                return
            op, v = pen
            new = (v, bg | v, bg & v, bg ^ v)[op] & 255
            changed = s.flood(x, y, new)
        if changed is not None:
            self.cv._damage(*changed)

    def radius(self, centre, at):
        """The distance from centre to at, in pixels."""
        return round(math.sqrt((at[0] - centre[0]) ** 2 + (at[1] - centre[1]) ** 2) / self.scale())

    def circle(self, pen, fill):
        """144, 152: around the point before, through the cursor."""
        cx, cy = self.pixel(self.points[1])
        r = self.radius(self.points[1], self.points[2])
        self.paint(pen, lambda f, c: f.ellipse(cx, cy, r, r, c, fill),
                   (cx - r, cy - r, 2 * r + 1, 2 * r + 1))

    def arc(self, pen, group):
        """160 an arc, 168 a segment, 176 a sector: around the point two
        back, from the point before (the radius) anticlockwise to the
        cursor's direction."""
        p0, p1, p2 = self.points
        cx, cy = self.pixel(p0)
        r = self.radius(p0, p1)
        start = math.atan2(p1[1] - p0[1], p1[0] - p0[0]) % TWO_PI
        span = (math.atan2(p2[1] - p0[1], p2[0] - p0[0]) - start) % TWO_PI
        if span == 0:
            span = TWO_PI
        box = (cx - r, cy - r, 2 * r + 1, 2 * r + 1)
        if group == 0xA0:
            points = []
            for qx, qy in quadrant(r, r):
                for dx, dy in ((qx, qy), (-qx, qy), (-qx, -qy), (qx, -qy)):
                    a = math.atan2(dy, dx) % TWO_PI
                    if (a - start) % TWO_PI <= span:
                        points.append((cx + dx, cy - dy))

            def draw(f, c):
                for x, y in points:
                    f.pixel(x, y, c)
            self.paint(pen, draw, box)
            return
        n = max(4, int(r * span / 2) + 1)
        rim = [(round(cx + r * math.cos(start + span * i / n)),
                round(cy - r * math.sin(start + span * i / n))) for i in range(n + 1)]
        if group == 0xA8:
            self.convex(pen, rim)
        elif span <= math.pi:
            self.convex(pen, [(cx, cy)] + rim)
        else:
            # More than a half: two halves, each convex, plotted as one
            # shape (so that EOR plots their common edge once).
            m = n // 2
            halves = [self.convex_shape([(cx, cy)] + rim[:m + 1]),
                      self.convex_shape([(cx, cy)] + rim[m:])]

            def draw(f, c):
                for half in halves:
                    if half is not None:
                        half[0](f, c)
            self.paint(pen, draw, box)

    def ellipse(self, pen, fill):
        """192, 200: around the point two back; the point before is on it,
        level with the centre, and the cursor is its top (or bottom), so it
        may be slanted."""
        p0, p1, p2 = self.points
        s = self.scale()
        a = abs(p1[0] - p0[0]) / s
        tx, ty = (p2[0] - p0[0]) / s, (p2[1] - p0[1]) / s
        cx, cy = self.pixel(p0)
        b = abs(ty)
        if round(a) == 0 or round(b) == 0:  # flat: a line
            ex, ey = (round(a), 0) if round(b) == 0 else (round(tx), -round(ty))
            box = (cx - abs(ex), cy - abs(ey), 2 * abs(ex) + 1, 2 * abs(ey) + 1)
            self.paint(pen, lambda f, c: f.line(cx - ex, cy - ey, cx + ex, cy + ey, c), box)
            return
        shear = tx / ty
        # Row by row (framebuf's ellipse leaves gaps in thin ones, and is
        # upright only): x = a cos t + shear b sin t, y = b sin t, in pixels with y up:
        # A x^2 + B x y + C y^2 = 1, then y down (B's sign turns).
        qa = 1 / (a * a)
        qb = 2 * shear / (a * a)  # -(-2 shear / a^2): y down
        qc = shear * shear / (a * a) + 1 / (b * b)
        rows = int(math.sqrt(4 * qa / (4 * qa * qc - qb * qb)))
        spans = []
        for y in range(-rows, rows + 1):
            disc = qb * qb * y * y - 4 * qa * (qc * y * y - 1)
            if disc < 0:
                continue
            root = math.sqrt(disc)
            spans.append((y, round((-qb * y - root) / (2 * qa)), round((-qb * y + root) / (2 * qa))))
        xs = [sp[1] for sp in spans] + [sp[2] for sp in spans]
        box = (cx + min(xs), cy - rows, max(xs) - min(xs) + 1, 2 * rows + 1)

        def draw(f, c):
            last = len(spans) - 1
            for i, (y, left, right) in enumerate(spans):
                if fill or i == 0 or i == last:
                    f.hline(cx + left, cy + y, right - left + 1, c)
                    continue
                # The edges, each run reaching its neighbours' so that the
                # outline has no gaps.
                nl = min(spans[i - 1][1], spans[i + 1][1])
                nr = max(spans[i - 1][2], spans[i + 1][2])
                l_end = max(left, nl - 1)
                r_start = min(right, nr + 1)
                if r_start <= l_end:
                    f.hline(cx + left, cy + y, right - left + 1, c)
                else:
                    f.hline(cx + left, cy + y, l_end - left + 1, c)
                    f.hline(cx + r_start, cy + y, right - r_start + 1, c)
        self.paint(pen, draw, box)

    def block(self, move):
        """185 to 191: the rectangle between the two points before the
        cursor copied (or moved, its place cleared to the background) with
        its bottom left at the cursor."""
        p0, p1, p2 = self.points
        w, h = self.size
        ax, ay = self.pixel(p0)
        bx, by = self.pixel(p1)
        # The part of it on the canvas, and where that goes.
        x0, x1 = max(min(ax, bx), 0), min(max(ax, bx), w - 1)
        y0, y1 = max(min(ay, by), 0), min(max(ay, by), h - 1)
        if x0 > x1 or y0 > y1:
            return
        dx, dbottom = self.pixel(p2)
        tx = dx + x0 - min(ax, bx)
        ty = dbottom - (max(ay, by) - min(ay, by)) + y0 - min(ay, by)
        bw, bh = x1 - x0 + 1, y1 - y0 + 1
        buf = self.cv._surface.buffer
        part = bytearray()
        for y in range(y0, y1 + 1):
            part.extend(buf[y * w + x0:y * w + x1 + 1])
        fb = self.cv._fb
        if move:
            fb.fill_rect(x0, y0, bw, bh, self.cv._paper)
            self.cv._damage(x0, y0, bw, bh)
        fb.blit(framebuf.FrameBuffer(part, bw, bh, framebuf.GS8), tx, ty)
        self.cv._damage(tx, ty, bw, bh)

    # The statements BASIC V has besides PLOT, as it makes them PLOTs.

    def rect(self, x, y, w, h, fill):
        """RECTANGLE [FILL]: from (x, y) to (x + w, y + h)."""
        self.plot(4, x, y)
        if fill:
            self.plot(97, w, h)  # 96 + 1: relative, the foreground
        else:
            corner = self.points[2]
            self.plot(0, w, h)
            self.outline(self.pen(1), corner, self.points[2])

    def copy(self, x, y, w, h, tx, ty, move):
        self.plot(4, x, y)
        self.plot(0, w, h)
        self.plot(189 if move else 190, tx, ty)

    def circle_at(self, x, y, r, fill):
        self.plot(4, x, y)
        self.plot(153 if fill else 145, r, 0)

    def ellipse_at(self, x, y, a, b, angle, fill):
        """ELLIPSE: semi-axes a (along `angle`, anticlockwise in radians)
        and b, as the point level with the centre and the top."""
        self.plot(4, x, y)
        code = 205 if fill else 197
        c, s = math.cos(angle), math.sin(angle)
        a, b = abs(a), abs(b)
        if a == 0 or b == 0:
            # A line: along the axis that is not 0.
            ex, ey = (a * c, a * s) if b == 0 else (-b * s, b * c)
            self.plot(4, x - ex, y - ey)
            self.plot(5, x + ex, y + ey)
            return
        qa = c * c / (a * a) + s * s / (b * b)
        qb = 2 * c * s * (1 / (a * a) - 1 / (b * b))
        top = math.sqrt(a * a * s * s + b * b * c * c)
        self.plot(0, round(1 / math.sqrt(qa)), 0)
        self.plot(code, x + round(-qb * top / (2 * qa)), y + round(top))
