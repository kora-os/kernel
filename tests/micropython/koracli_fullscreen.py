# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's full-screen editor (user/koracli/editor.py, step 6c) on the unix
# port, over a stand-in terminal: the xterm sequences the editor writes
# acted on as the console's terminal does (user/libconsole/term.c: a glyph
# past the last column wraps and marks the row, IL, EL, ED, CUP), its rows
# read back through kora.screen_line as KoraCLI reads the console's; and a
# background job's lines printed aside, above the block (step 7b).

import dispatch
import editor
import keys
import kora

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Term:
    def __init__(self, cols, rows):
        self.cols = cols
        self.rows = rows
        self.grid = [[" "] * cols for _ in range(rows)]
        self.wrapped = [False] * rows
        self.r = 0
        self.c = 0
        self.pending = False
        self.gone = []  # rows scrolled off the top

    # --- what the console's terminal does ---

    def write(self, s):
        i = 0
        while i < len(s):
            ch = s[i]
            if ch == "\x1b" and s[i + 1:i + 2] == "[":
                j = i + 2
                while not s[j].isalpha():
                    j += 1
                self.csi(s[i + 2:j], s[j])
                i = j + 1
                continue
            if ch == "\r":
                self.c = 0
                self.pending = False
            elif ch == "\n":  # the console's newline starts the next row
                self.c = 0
                self.pending = False
                self.down()
            else:
                self.put(ch)
            i += 1

    def down(self):
        if self.r == self.rows - 1:
            self.gone.append(self.text(0))
            self.grid.pop(0)
            self.grid.append([" "] * self.cols)
            self.wrapped.pop(0)
            self.wrapped.append(False)
        else:
            self.r += 1

    def put(self, ch):
        if self.pending:
            self.wrapped[self.r] = True
            self.c = 0
            self.pending = False
            self.down()
        self.grid[self.r][self.c] = ch
        if self.c == self.cols - 1:
            self.wrapped[self.r] = False  # its last cell written again
            self.pending = True
        else:
            self.c += 1

    def blank(self, r, start, end):
        for c in range(start, end):
            self.grid[r][c] = " "
        if end == self.cols:
            self.wrapped[r] = False

    def csi(self, params, cmd):
        args = [int(p) if p else 0 for p in params.split(";")] if params else []
        n = args[0] if args and args[0] else 1
        self.pending = False
        if cmd == "A":
            self.r = max(0, self.r - n)
        elif cmd == "B":
            self.r = min(self.rows - 1, self.r + n)
        elif cmd == "C":
            self.c = min(self.cols - 1, self.c + n)
        elif cmd == "D":
            self.c = max(0, self.c - n)
        elif cmd == "H":
            self.r = min(self.rows, max(1, args[0] if args else 1)) - 1
            self.c = min(self.cols, max(1, args[1] if len(args) > 1 else 1)) - 1
        elif cmd == "J":
            self.blank(self.r, self.c, self.cols)
            for r in range(self.r + 1, self.rows):
                self.blank(r, 0, self.cols)
        elif cmd == "K":
            if args and args[0] == 2:
                self.blank(self.r, 0, self.cols)
            else:
                self.blank(self.r, self.c, self.cols)
        elif cmd == "L":
            for _ in range(n):
                self.grid.insert(self.r, [" "] * self.cols)
                self.grid.pop()
                self.wrapped.insert(self.r, False)
                self.wrapped.pop()
            self.c = 0
        else:
            raise ValueError("CSI %r %s" % (params, cmd))

    # --- what KoraCLI reads back (CON_ROW) ---

    def text(self, r):
        t = "".join(self.grid[r])
        return t if self.wrapped[r] else t.rstrip()

    def read(self, n):
        if n == -1:
            n = self.r
        if not 0 <= n < self.rows:
            return None
        return self.text(n), self.wrapped[n], self.c, self.r

    def screen_line(self, n=None):
        return kora.screen_line(n, self.read)

    def cursor(self):
        return self.c, self.r

    def show(self):
        return [self.text(r) for r in range(self.rows)]


def press(ed, key, mods=0, ch=""):
    return ed.feed(ch, key, mods)


def type_text(ed, text):
    action = None
    for c in text:
        action = press(ed, keys.ENTER) if c == "\n" else press(ed, 0x04, 0, c)
    return action


def new(before, cols=20, rows=8, prompt=">>> ", more="... "):
    """A screen showing `before`, a full-screen editor at a prompt below."""
    term = Term(cols, rows)
    term.write(before)
    ed = editor.Editor(term.write, cols, screen=term, rows=rows)
    ed.full = True
    ed.start(prompt, more, dispatch.routed if prompt == ">>> " else (lambda line: True))
    return ed, term


# Up leaves the block for the rows above; a line there changed in place and
# entered again at the prompt, which it takes the place of.
ed, term = new(">>> x = 1\n>>> print(x + 1)\n2\n")
check(term.show()[3] == ">>>" and term.cursor() == (4, 3), "the prompt below the output")
press(ed, keys.UP)
check(ed.on_screen and term.cursor() == (4, 2), "Up: the row above, the same column")
press(ed, keys.UP)
press(ed, keys.END)
check(term.cursor() == (16, 1), "End: the line's end")
press(ed, keys.BACKSPACE)
press(ed, keys.BACKSPACE)
type_text(ed, "10)")
check(term.show()[1] == ">>> print(x + 10)", "changed in place: %r" % term.show()[1])
action = press(ed, keys.ENTER)
check(action == ("screen", "print(x + 10)"), "Enter takes the line, its prompt left out: %r"
      % (action,))
action = ed.reenter(action[1])
check(action == ("run", "print(x + 10)"), "and enters it again")
check(term.show()[3] == ">>> print(x + 10)" and term.cursor() == (0, 4) and not ed.on_screen,
      "at the prompt: %r" % term.show())
check(ed.history.blocks[-1] == "print(x + 10)", "in the history")

# Down from the screen back into the block, where typing goes on.
ed, term = new("hello\n")
type_text(ed, "abc")
press(ed, keys.UP)
check(ed.on_screen and term.cursor() == (7, 0), "Up from the block: %r" % (term.cursor(),))
press(ed, keys.DOWN)
check(not ed.on_screen and ed.col == 3 and term.cursor() == (7, 1),
      "Down: the block again, past the line's end at its end: %r" % (term.cursor(),))
type_text(ed, "d")
check(term.show()[1] == ">>> abcd", "typing at the prompt again")
press(ed, keys.UP)
press(ed, keys.LEFT)
press(ed, keys.DOWN)
check(ed.col == 3 and term.cursor() == (7, 1), "the column kept, into the line")
press(ed, keys.UP)
press(ed, keys.HOME)
check(term.cursor() == (0, 0), "Home: the screen line's start")
for _ in range(3):
    press(ed, keys.LEFT)
check(term.cursor() == (0, 0), "Left stops at the top's start")

# Editing a line that wraps across rows: one line; growing it pushes the
# rows below down, shrinking it blanks its rows left over.
ed, term = new("0123456789012345678\nnext\n", cols=20, rows=8)
check(term.show()[:3] == ["0123456789012345678", "next", ">>>"], "the start")
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.END)
type_text(ed, "9AB")
check(term.show()[:4] == ["01234567890123456789", "AB", "next", ">>>"] and term.wrapped[0],
      "grown into a row of its own, the rest pushed down: %r" % term.show())
check(ed.top == 3 and term.cursor() == (2, 1), "the block's row followed: %d" % ed.top)
check(term.screen_line(1) == (0, 1, "01234567890123456789AB"), "one line on two rows")
press(ed, keys.DOWN)
press(ed, keys.DOWN)
check(not ed.on_screen and term.cursor() == (4, 3), "Down twice: the block, moved down")
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.END)
press(ed, keys.BACKSPACE)
press(ed, keys.BACKSPACE)
press(ed, keys.BACKSPACE)
check(term.show()[:4] == ["0123456789012345678", "", "next", ">>>"] and not term.wrapped[0],
      "shrunk: its second row blank, not marked: %r" % term.show())

# A line that just fills its row: typing at its end goes on in it.
ed, term = new("01234567890123456789\n", cols=20, rows=8)
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.END)
check(term.cursor() == (19, 0) and ed.glued, "End: on the row's last column, after it")
type_text(ed, "X")
check(term.screen_line(0) == (0, 1, "01234567890123456789X"), "X added to its end: %r"
      % (term.screen_line(0),))

# Growing with the screen full: it scrolls up, the block stays on it.
ed, term = new("a\nb\nc\nd\ne\n" + "0123456789012345678\n" + "g\n", cols=20, rows=8)
check(term.show()[7] == ">>>", "the prompt on the last row")
for _ in range(2):
    press(ed, keys.UP)
press(ed, keys.END)
type_text(ed, "9Z")
check(term.gone == ["a"] and term.show()[4:8] == ["01234567890123456789", "Z", "g", ">>>"],
      "scrolled, and pushed down: %r" % term.show())
check(ed.top == 7, "the block still on the last row")
press(ed, keys.DOWN)
press(ed, keys.DOWN)
type_text(ed, "1")
check(term.show()[7] == ">>> 1" and not ed.on_screen, "and typed at")

# Enter on a blank row goes down; Enter on a program line gives it to the
# shell, which keeps it there: the cursor on the next row's start.
ed, term = new("10 PRINT 41\n\n20 PRINT 2\n", prompt="", more="")
press(ed, keys.UP)
press(ed, keys.UP)
check(press(ed, keys.ENTER) is None and term.cursor() == (0, 2), "a blank row: down")
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.END)
press(ed, keys.BACKSPACE)
type_text(ed, "2")
action = press(ed, keys.ENTER)
check(action == ("screen", "10 PRINT 42"), "Classic BASIC's line, no prompt: %r" % (action,))
ed.next_row()
check(ed.on_screen and term.cursor() == (0, 1), "the next row")
press(ed, keys.DOWN)
press(ed, keys.DOWN)
check(not ed.on_screen and term.cursor() == (0, 3), "and the prompt below")

# A Python block on the screen is entered whole, from any of its lines.
ed, term = new(">>> def f():\n...     return 1\n...\n>>> f()\n1\n", cols=30)
for _ in range(4):
    press(ed, keys.UP)
press(ed, keys.END)
press(ed, keys.BACKSPACE)
type_text(ed, "2")
action = press(ed, keys.ENTER)
check(action == ("screen", "def f():\n    return 2"), "the block: %r" % (action,))
action = ed.reenter(action[1])
check(term.show()[5:7] == [">>> def f():", "...     return 2"], "entered again at the prompt: %r"
      % term.show())
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.UP)
press(ed, keys.UP)
check(press(ed, keys.ENTER) == ("screen", "f()"), "a line of its own")

# BBC BASIC's prompt, a listed line's spaces kept (the shell takes them off).
ed, term = new(">LIST\n   10 PRINT\n", prompt=">", more=">")
press(ed, keys.UP)
press(ed, keys.UP)
check(press(ed, keys.ENTER) == ("screen", "LIST"), "> left out")
press(ed, keys.DOWN)
check(press(ed, keys.ENTER) == ("screen", "   10 PRINT"), "a listed line")

# PgUp from the screen: the history, in the block.
ed, term = new("out\n")
ed.history.add("x = 7")
press(ed, keys.UP)
press(ed, keys.PAGE_UP)
check(not ed.on_screen and ed.text() == "x = 7" and term.show()[1] == ">>> x = 7",
      "PgUp: the history at the prompt")

# A function key's text, Ctrl+C: the block, wherever the cursor was.
ed, term = new("out\n")
type_text(ed, "ab")
press(ed, keys.UP)
check(press(ed, keys.F5) == ("key", "F5"), "F5 for the shell")
ed.type_text("c")
check(not ed.on_screen and term.show()[1] == ">>> abc", "its text at the prompt: %r" %
      term.show())
press(ed, keys.UP)
ed.cancel()
check(term.show()[1] == ">>> abc^C" and term.cursor() == (0, 2), "Ctrl+C at the prompt")

# Ctrl+K, Ctrl+U and Tab on the screen.
ed, term = new("abcdef\n")
press(ed, keys.UP)
press(ed, keys.HOME)
for _ in range(3):
    press(ed, keys.RIGHT)
press(ed, 0x0E, keys.CTRL, "k")
check(term.show()[0] == "abc", "Ctrl+K")
press(ed, keys.LEFT)
press(ed, 0x18, keys.CTRL, "u")
check(term.show()[0] == "c" and term.cursor() == (0, 0), "Ctrl+U")
press(ed, keys.TAB)
check(term.show()[0] == "    c" and term.cursor() == (4, 0), "Tab")
press(ed, keys.RIGHT)
press(ed, keys.RIGHT)
press(ed, keys.RIGHT)
type_text(ed, "!")
check(term.show()[0] == "    c  !", "typed past the text's end: blanks between")

# The line style is as before: Up is the history.
ed, term = new("out\n")
ed.full = False
ed.history.add("y = 1")
press(ed, keys.UP)
check(not ed.on_screen and ed.text() == "y = 1", "the line style: Up is the history")

# A background job's lines aside (step 7b): printed where the block was, the
# block drawn again under them with the cursor where it was; a block of two
# lines, the cursor on the first; the screen scrolling under them; nothing
# while the cursor is out on the screen.
ed, term = new("out\n")
type_text(ed, "abc")
press(ed, keys.LEFT)
check(ed.aside("job: 1\njob: 2\n"), "aside in the block")
check(term.show()[:4] == ["out", "job: 1", "job: 2", ">>> abc"] and term.cursor() == (6, 3),
      "the lines above the block, the cursor kept: %r %r" % (term.show(), term.cursor()))
type_text(ed, "x")
check(ed.text() == "abxc" and term.show()[3] == ">>> abxc", "typing goes on")
ed, term = new("", cols=20, rows=4)
type_text(ed, "if 1:\npass")
press(ed, keys.UP)
ed.aside("job\n")
check(term.show() == ["job", ">>> if 1:", "...     pass", ""] and term.cursor() == (9, 1),
      "a block of two lines, the cursor on its first: %r %r" % (term.show(), term.cursor()))
ed.aside("a\nb\nc\n")
check(term.show() == ["b", "c", ">>> if 1:", "...     pass"] and term.gone[-2:] == ["job", "a"]
      and term.cursor() == (9, 2), "scrolled: %r %r" % (term.show(), term.cursor()))
ed, term = new("out\n")
ed.full = True
press(ed, keys.UP)
check(not ed.aside("job\n") and term.show()[:2] == ["out", ">>>"], "not out on the screen")
press(ed, keys.DOWN)
check(ed.aside("job\n") and term.show()[:3] == ["out", "job", ">>>"], "back in the block")

print("koracli fullscreen: %s" % ("all passed" if not failures else "%d failed" % failures))
