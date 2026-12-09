# SPDX-License-Identifier: GPL-3.0-or-later
#
# Classic BASIC's graphics (KoraCLI step 5e, docs/koracli.md): GW-BASIC's,
# over the canvas (sys:python/canvas.py), which Python draws on too.
# classic.py parses the statements and calls these; this module is loaded
# when a program first draws.
#
#   SCREEN n                  a canvas of mode n's size (0 closes it)
#   PSET, PRESET              a point, in the colour or the background
#   LINE [(x1, y1)]-(x2, y2) [, [c] [, B | BF] [, style]]
#   CIRCLE (x, y), r [, [c] [, [start] [, [end] [, aspect]]]]
#   PAINT (x, y) [, [c] [, border]]
#   POINT(x, y), POINT(n)     a point's colour; the last point (n 0 to 3)
#   COLOR [f] [, b]           the drawing colour and the background
#   PALETTE [i, c | i, r, g, b]
#
# With no canvas (SCREEN 0, text) COLOR and PALETTE are the text's, as in
# GW-BASIC's SCREEN 0: COLOR f, b its colours (f 0 to 31, 16 up blinking
# there and steady here; b 0 to 15) from CGA's 16, which PALETTE redefines
# (the text in colour i takes the new one from then on). They open no
# canvas.
#   DRAW "..."                GW-BASIC's drawing language
#
# A point may be STEP(dx, dy), from the last point referenced: the end of
# the last LINE, a CIRCLE's centre, the last PSET, PAINT or DRAW, the
# canvas's centre after SCREEN and CLS.
#
# Every mode has the canvas's 256 colours (VGA's palette) and square
# pixels; SCREEN 1 and 2 start with CGA's colours in their first four and
# two. Coordinates are GW-BASIC's integers, -32768 to 32767 (framebuf's
# loops go the whole length of a line, so a far one would not end).

import math

import canvas
from basic import BasicError, QUANTITY, TYPE

# The text's colours with no canvas: CGA's 16, as SCREEN 0's start.
TEXT = ((0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0), (170, 0, 170),
        (170, 85, 0), (170, 170, 170), (85, 85, 85), (85, 85, 255), (85, 255, 85),
        (85, 255, 255), (255, 85, 85), (255, 85, 255), (255, 255, 85), (255, 255, 255))

# Mode: (width, height). 0 is text: the canvas closed.
MODES = {
    1: (320, 200), 2: (640, 200), 7: (320, 200), 8: (640, 200), 9: (640, 350),
    10: (640, 350), 11: (640, 480), 12: (640, 480), 13: (320, 200),
}
# CGA's colours in the modes that had them: (index, r, g, b), and the
# drawing colour each starts with.
CGA = {
    1: ((1, 0x55, 0xFF, 0xFF), (2, 0xFF, 0x55, 0xFF), (3, 0xFF, 0xFF, 0xFF)),
    2: ((1, 0xFF, 0xFF, 0xFF),),
}
INK = {1: 3, 2: 1}

# DRAW's directions: U, D, L, R and the diagonals E, F, G, H.
DIRECTIONS = {
    "U": (0, -1), "D": (0, 1), "L": (-1, 0), "R": (1, 0),
    "E": (1, -1), "F": (1, 1), "G": (-1, 1), "H": (-1, -1),
}
DRAW_DEPTH = 16  # X inside X: GW-BASIC ran out of stack


def whole(v):
    """A coordinate or a count, GW-BASIC's way: rounded, -32768 to 32767."""
    if v != v:
        raise BasicError(QUANTITY)
    n = math.floor(v + 0.5)
    if not -32768 <= n <= 32767:
        raise BasicError(QUANTITY)
    return int(n)


def colour(v):
    c = whole(v)
    if not 0 <= c <= 255:
        raise BasicError(QUANTITY)
    return c


def ega(c):
    """GW-BASIC's PALETTE colour, EGA's 0 to 63 (rgbRGB: the capitals are
    two thirds, the others one third), as (r, g, b)."""
    def level(hi, lo):
        return 0xAA * (c >> hi & 1) + 0x55 * (c >> lo & 1)
    return level(2, 5), level(1, 4), level(0, 3)


class Graphics:
    """The state GW-BASIC keeps besides the canvas: the last point
    referenced and DRAW's angle, scale and colour."""

    def __init__(self, cv=canvas, write=None):
        self.cv = cv
        self.write = write  # terminal codes to the console, for the text's colours
        self.text_colours()
        self.reset()

    def text_colours(self):
        """The text's colours as they start: the terminal's own, CGA's 16."""
        self.text_now = [None, None]  # COLOR's foreground and background
        self.text_palette = list(TEXT)

    def show_text(self, i):
        if self.write is not None:
            rgb = self.text_palette[self.text_now[i]]
            self.write("\x1b[%d;2;%d;%d;%dm" % ((48 if i else 38,) + tuple(rgb)))

    def reset(self):
        self.last = None  # the last point referenced; None, the centre
        self.angle = 0  # DRAW's TA (A n is n * 90)
        self.scale = 4  # DRAW's S: 4 is a pixel per unit
        self.ink = None  # DRAW's C; None, COLOR's colour

    def do(self, f, *args, **kw):
        """A canvas function: what it refuses is ILLEGAL QUANTITY."""
        try:
            return f(*args, **kw)
        except ValueError:
            raise BasicError(QUANTITY)
        except OSError:
            raise BasicError("NO SCREEN")

    def here(self):
        if self.last is not None:
            return self.last
        size = self.cv.size() or (canvas.WIDTH, canvas.HEIGHT)
        return (size[0] // 2, size[1] // 2)

    def at(self, step, x, y):
        """A point typed: (x, y), or STEP's from the last point."""
        x, y = whole(x), whole(y)
        if step:
            hx, hy = self.here()
            x, y = whole(hx + x), whole(hy + y)
        return x, y

    def foreground(self):
        return self.cv.colour()

    def background(self):
        return self.cv._paper

    # The statements.

    def screen(self, n, extra):
        n = whole(n)
        for i, v in enumerate(extra):  # colour burst (kept), then pages: 0 only
            if v is not None and i > 0 and whole(v) != 0:
                raise BasicError(QUANTITY)
        if n == 0:
            self.cv.close()
        elif n in MODES:
            self.do(self.cv.mode, *MODES[n])
            for i, r, g, b in CGA.get(n, ()):
                self.cv.set_palette(i, r, g, b)
            self.cv.colour(INK.get(n, 15), background=0)
        else:
            raise BasicError(QUANTITY)
        if self.text_now != [None, None] or self.text_palette != list(TEXT):
            if self.write is not None:
                self.write("\x1b[39;49m")  # the text's colours as they start
            self.text_colours()
        self.reset()

    def open(self):
        return self.cv.size() is not None

    def cls(self):
        self.do(self.cv.cls)
        self.last = None

    def pset(self, step, x, y, c, reset):
        p = self.at(step, x, y)
        if c is not None:
            c = colour(c)
        elif reset:
            c = self.background()
        self.do(self.cv.plot, p[0], p[1], c)
        self.last = p

    def line(self, start, end, c, box, style):
        a = self.here() if start is None else self.at(*start)
        b = self.at(*end)
        c = self.foreground() if c is None else colour(c)
        if style is not None:  # 16 bits: &HF0F0 as typed, or GW-BASIC's -3856
            if style != style or not -65536 < style < 65536:
                raise BasicError(QUANTITY)
            style = int(style) & 0xFFFF
        if box is None:
            if style is None:
                self.do(self.cv.line, a[0], a[1], b[0], b[1], c)
            else:
                self.styled(a, b, c, style)
        else:
            x0, x1 = min(a[0], b[0]), max(a[0], b[0])
            y0, y1 = min(a[1], b[1]), max(a[1], b[1])
            if box == "BF" or style is None:
                self.do(self.cv.rect, x0, y0, x1 - x0 + 1, y1 - y0 + 1, c, box == "BF")
            else:  # a styled box: its sides, the pattern going on round it
                bits = style
                for p, q in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)),
                             ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
                    bits = self.styled(p, q, c, bits)
        self.last = b

    def styled(self, a, b, c, bits):
        """A line of a style: 16 bits from the top, a point drawn for each
        1, over again; the bits as they are at the end."""
        x, y = a
        dx, dy = abs(b[0] - x), -abs(b[1] - y)
        sx = 1 if b[0] > x else -1
        sy = 1 if b[1] > y else -1
        err = dx + dy
        plot = self.cv.plot
        while True:
            if bits & 0x8000:
                plot(x, y, c)
            bits = (bits << 1 | bits >> 15) & 0xFFFF
            if x == b[0] and y == b[1]:
                return bits
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x += sx
            if e2 <= dx:
                err += dx
                y += sy

    def circle(self, step, x, y, r, c, start, end, aspect):
        p = self.at(step, x, y)
        r = abs(whole(r))
        c = self.foreground() if c is None else colour(c)
        rx = ry = r
        if aspect is not None:
            if aspect != aspect or aspect <= 0:
                raise BasicError(QUANTITY)
            if aspect < 1:
                ry = whole(r * aspect)
            else:
                rx = whole(r / aspect)
        if start is None and end is None:
            self.do(self.cv.ellipse, p[0], p[1], rx, ry, c)
        else:
            self.arc(p, rx, ry, c, start, end)
        self.last = p

    def arc(self, p, rx, ry, c, start, end):
        """An arc, counter-clockwise from `start` to `end` (radians, 0 to
        the right); a negative one also has its radius drawn."""
        a0 = 0.0 if start is None else start
        a1 = 2 * math.pi if end is None else end
        for a in (a0, a1):
            if a != a or abs(a) > 2 * math.pi + 1e-6:
                raise BasicError(QUANTITY)
        spoke0, spoke1 = a0 < 0, a1 < 0
        a0, a1 = abs(a0), abs(a1)
        if a1 < a0:
            a1 += 2 * math.pi

        def on(a):  # within 65535 of 0: framebuf's lines stay short
            return (int(math.floor(p[0] + rx * math.cos(a) + 0.5)),
                    int(math.floor(p[1] - ry * math.sin(a) + 0.5)))

        def inside(a):
            return a0 <= a <= a1 or a0 <= a + 2 * math.pi <= a1
        plot = self.cv.plot
        cx, cy = p
        for x, y in quadrant(rx, ry):  # the points a whole ellipse has
            for sx, sy in ((x, y), (-x, y), (-x, -y), (x, -y)):
                a = math.atan2(sy * rx, sx * ry)  # the angle the point is drawn at
                if inside(a if a >= 0 else a + 2 * math.pi):
                    plot(cx + sx, cy - sy, c)
        line = self.cv.line
        if spoke0:
            e = on(a0)
            line(p[0], p[1], e[0], e[1], c)
        if spoke1:
            e = on(a1)
            line(p[0], p[1], e[0], e[1], c)

    def paint(self, step, x, y, c, border):
        p = self.at(step, x, y)
        c = self.foreground() if c is None else colour(c)
        border = c if border is None else colour(border)
        self.do(self.cv.fill, p[0], p[1], c, border=border)
        self.last = p

    def point(self, x, y):
        if not self.open():
            return -1.0
        return float(self.cv.point(whole(x), whole(y)))

    def point_n(self, n):
        """POINT(n): the last point, 0 and 2 its x, 1 and 3 its y (the
        physical and the logical, one and the same without WINDOW)."""
        n = whole(n)
        if not 0 <= n <= 3:
            raise BasicError(QUANTITY)
        return float(whole(self.here()[n & 1]))

    def color(self, f, b):
        if not self.open():
            self.text_color(f, b)
            return
        f = None if f is None else colour(f)
        b = None if b is None else colour(b)
        self.cv.colour(f, background=b)

    def text_color(self, f, b):
        """COLOR with no canvas: the text's colours."""
        f = None if f is None else whole(f)
        b = None if b is None else whole(b)
        if f is not None and not 0 <= f <= 31 or b is not None and not 0 <= b <= 15:
            raise BasicError(QUANTITY)
        for i, c in enumerate((f, b)):
            if c is not None:
                self.text_now[i] = c & 15
                self.show_text(i)

    def palette(self, i, rgb):
        text = not self.open()
        if i is None:
            if text:
                self.text_palette = list(TEXT)
                for k in range(2):
                    if self.text_now[k] is not None:
                        self.show_text(k)
            else:
                self.do(self.cv.set_palette)
            return
        i = whole(i) if text else colour(i)
        if text and not 0 <= i <= 15:
            raise BasicError(QUANTITY)
        if len(rgb) == 1:
            c = whole(rgb[0])
            if c == -1:  # GW-BASIC's "leave it"
                return
            if not 0 <= c <= 63:
                raise BasicError(QUANTITY)
            rgb = ega(c)
        else:
            rgb = [colour(v) for v in rgb]
        if not text:
            self.do(self.cv.set_palette, i, *rgb)
            return
        self.text_palette[i] = tuple(rgb)
        for k in range(2):  # the text in colour i: the new one
            if self.text_now[k] == i:
                self.show_text(k)

    # DRAW.

    def draw(self, s, variable, depth=0):
        """GW-BASIC's drawing language: `variable(name)` is a variable's
        value, for =name; and Xname;."""
        if depth > DRAW_DEPTH:
            raise BasicError(QUANTITY)
        d = _Draw(s, variable)
        x, y = self.here()
        while True:
            cmd = d.command()
            if cmd is None:
                break
            blank = keep = False
            while cmd in ("B", "N"):
                if cmd == "B":
                    blank = True
                else:
                    keep = True
                cmd = d.command()
                if cmd is None:
                    raise BasicError(QUANTITY)
            if cmd in DIRECTIONS:
                n = d.number(1)
                ux, uy = DIRECTIONS[cmd]
                nx, ny = self.turned(ux * n, uy * n)
                x, y = self.move(x, y, x + nx, y + ny, blank, keep)
            elif cmd == "M":
                relative, mx = d.signed()
                d.expect(",")
                _, my = d.signed()
                if relative:
                    nx, ny = self.turned(mx, my)
                    nx, ny = x + nx, y + ny
                else:
                    nx, ny = mx, my
                x, y = self.move(x, y, nx, ny, blank, keep)
            elif cmd == "A":
                n = whole(d.number())
                if not 0 <= n <= 3:
                    raise BasicError(QUANTITY)
                self.angle = 90 * n
            elif cmd == "T":
                if d.command() != "A":
                    raise BasicError(QUANTITY)
                n = whole(d.signed()[1])
                if not -360 <= n <= 360:
                    raise BasicError(QUANTITY)
                self.angle = n
            elif cmd == "C":
                self.ink = colour(d.number())
            elif cmd == "S":
                n = whole(d.number())
                if not 1 <= n <= 255:
                    raise BasicError(QUANTITY)
                self.scale = n
            elif cmd == "P":
                c = colour(d.number())
                d.expect(",")
                border = colour(d.number())
                self.last = (whole(x), whole(y))
                self.do(self.cv.fill, whole(x), whole(y), c, border=border)
            elif cmd == "X":
                sub = variable(d.name())
                if type(sub) is not str:
                    raise BasicError(TYPE)
                self.last = (x, y)
                self.draw(sub, variable, depth + 1)
                x, y = self.here()
            else:
                raise BasicError(QUANTITY)
        self.last = (x, y)

    def turned(self, dx, dy):
        """A move scaled by S and turned by TA (counter-clockwise, y down)."""
        k = self.scale / 4
        dx, dy = dx * k, dy * k
        a = self.angle % 360
        if a == 0:
            return dx, dy
        if a == 90:
            return dy, -dx
        if a == 180:
            return -dx, -dy
        if a == 270:
            return -dy, dx
        t = math.radians(a)
        cs, sn = math.cos(t), math.sin(t)
        return dx * cs + dy * sn, dy * cs - dx * sn

    def move(self, x, y, nx, ny, blank, keep):
        if not blank:
            c = self.foreground() if self.ink is None else self.ink
            self.do(self.cv.line, whole(x), whole(y), whole(nx), whole(ny), c)
        if keep:
            return x, y
        return nx, ny


def quadrant(rx, ry):
    """The points of an ellipse's top right quarter, (x, y) up from the
    centre: framebuf's ellipse() (the midpoint algorithm), so that an arc
    falls on the circle drawn whole."""
    if rx == 0 and ry == 0:
        return [(0, 0)]
    out = []
    two_a, two_b = 2 * rx * rx, 2 * ry * ry
    x, y = rx, 0
    xchange, ychange = ry * ry * (1 - 2 * rx), rx * rx
    err, stop_x, stop_y = 0, two_b * rx, 0
    while stop_x >= stop_y:
        out.append((x, y))
        y += 1
        stop_y += two_a
        err += ychange
        ychange += two_a
        if 2 * err + xchange > 0:
            x -= 1
            stop_x -= two_b
            err += xchange
            xchange += two_b
    x, y = 0, ry
    xchange, ychange = ry * ry, rx * rx * (1 - 2 * ry)
    err, stop_x, stop_y = 0, 0, two_a * ry
    while stop_x <= stop_y:
        out.append((x, y))
        x += 1
        stop_x += two_b
        err += xchange
        xchange += two_b
        if 2 * err + ychange > 0:
            y -= 1
            stop_y -= two_a
            err += ychange
            ychange += two_a
    return out


class _Draw:
    """A DRAW string, read a command at a time."""

    def __init__(self, s, variable):
        self.s = s
        self.i = 0
        self.variable = variable

    def skip(self):
        s = self.s
        while self.i < len(s) and s[self.i] in " ;":
            self.i += 1

    def command(self):
        self.skip()
        if self.i >= len(self.s):
            return None
        c = self.s[self.i].upper()
        self.i += 1
        return c

    def expect(self, c):
        while self.i < len(self.s) and self.s[self.i] == " ":
            self.i += 1
        if self.i >= len(self.s) or self.s[self.i] != c:
            raise BasicError(QUANTITY)
        self.i += 1

    def name(self):
        """A variable's name, to the ; after it (or the end)."""
        s = self.s
        while self.i < len(s) and s[self.i] == " ":
            self.i += 1
        j = self.i
        while j < len(s) and s[j] != ";":
            j += 1
        name = s[self.i:j].strip().upper()
        self.i = j + 1
        if not name or not ("A" <= name[0] <= "Z") or \
                not all("A" <= ch <= "Z" or "0" <= ch <= "9" for ch in name.rstrip("$%")) or \
                "$" in name[:-1] or "%" in name[:-1]:
            raise BasicError(QUANTITY)
        return name

    def number(self, default=None):
        """A number, or =name; for a variable's; `default` if there is none."""
        s = self.s
        while self.i < len(s) and s[self.i] == " ":
            self.i += 1
        if self.i < len(s) and s[self.i] == "=":
            self.i += 1
            v = self.variable(self.name())
            if type(v) is str:
                raise BasicError(TYPE)
            return float(v)
        j = self.i
        while j < len(s) and ("0" <= s[j] <= "9" or s[j] == "."):
            j += 1
        if j == self.i:
            if default is None:
                raise BasicError(QUANTITY)
            return default
        try:
            v = float(s[self.i:j])
        except ValueError:
            raise BasicError(QUANTITY)
        self.i = j
        return v

    def signed(self):
        """M's and TA's number: (whether it had a sign, its value)."""
        s = self.s
        while self.i < len(s) and s[self.i] == " ":
            self.i += 1
        sign = None
        if self.i < len(s) and s[self.i] in "+-":
            sign = s[self.i]
            self.i += 1
        v = self.number()
        return sign is not None, -v if sign == "-" else v
