# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's editor (project_doc/koracli-spec.md §11): it edits a block of
# lines at the prompt from key events and says when it is to run. It draws
# through `write` (xterm sequences) and knows the terminal by its width; in
# the full-screen style also by its rows and what it shows (`screen`: kora's
# screen_line() and cursor()), so it runs on the host too (tests/micropython).
#
# Two styles (config.editor): "line", where the text above the prompt is
# output only, and "full", as on a C64, where Up and Down leave the block
# for any row of the screen:
#
#   on the screen  the arrows move anywhere; typing, Backspace, Delete,
#                  Ctrl+K, Ctrl+U and Tab change the line there in place
#                  (the rows text wrapped across are one line; one that
#                  grows pushes the rows below it down); Home and End go to
#                  its start and its end
#   Enter there    a blank line: the cursor goes down; otherwise
#                  ("screen", text) for the shell, which stores a program
#                  line where it stands (next_row()) or enters the line
#                  again at the prompt (reenter()). The prompt is left out,
#                  and in Python a block's lines (>>> and ...) are taken
#                  together
#
# In the block:
#
#   Enter          a line that is complete runs; a block that a compound
#                  statement starts goes on with "... ", keeping one blank
#                  line, and runs at the second blank line in a row
#   Ctrl+Enter     runs the block as it is
#   Left, Right, Home, End (Ctrl+A, Ctrl+E), Backspace, Delete, Ctrl+K,
#   Ctrl+U         editing, across the lines of a block
#   Up, Down       the block's lines; past its first or last, the history
#                  (in the full-screen style, the rows above and below)
#   PgUp, PgDn     the history, a whole block at a time
#   Tab            spaces to the next multiple of four
#   Ctrl+D         on an empty block, the end; otherwise Delete
#
# feed() returns None, or what the shell is to do: ("run", text),
# ("eof",), ("key", name) for F1 to F12, ("screen", text) in the
# full-screen style.

import keys

FUNCTION_KEYS = {keys.F1: "F1", keys.F2: "F2", keys.F3: "F3", keys.F4: "F4", keys.F5: "F5",
                 keys.F6: "F6", keys.F7: "F7", keys.F8: "F8", keys.F9: "F9", keys.F10: "F10",
                 keys.F11: "F11", keys.F12: "F12"}
INDENT = 4
HISTORY_SIZE = 100

COMPOUND = ("if", "while", "for", "try", "with", "def", "class", "async")


def is_compound(line):
    """Whether a line starts a compound statement (as MicroPython's REPL
    decides): a block follows it."""
    s = line.lstrip()
    if s.startswith("@"):
        return True
    for word in COMPOUND:
        if s.startswith(word) and (len(s) == len(word) or not (s[len(word)].isalpha() or
                                   s[len(word)].isdigit() or s[len(word)] == "_")):
            return True
    return False


def open_brackets(text):
    """Whether `text` leaves a bracket or a triple-quoted string open, so
    more lines must come."""
    depth = 0
    quote = None
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if text.startswith(quote, i):
                i += len(quote)
                quote = None
                continue
            if c == "\n" and len(quote) == 1:
                quote = None  # an unclosed short string ends at the line
        elif c == "#":
            while i < n and text[i] != "\n":
                i += 1
            continue
        elif c in "'\"":
            quote = text[i:i + 3] if text[i:i + 3] in ("'''", '"""') else c
            i += len(quote)
            continue
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        i += 1
    return depth > 0 or (quote is not None and len(quote) == 3)


def code_part(line):
    """The line without a trailing comment (not looking into strings)."""
    i = line.find("#")
    return line if i < 0 else line[:i]


class History:
    """Blocks run, oldest first."""

    def __init__(self):
        self.blocks = []

    def add(self, text):
        if text.strip() and (not self.blocks or self.blocks[-1] != text):
            self.blocks.append(text)
            if len(self.blocks) > HISTORY_SIZE:
                self.blocks.pop(0)


def strip_prompt(text, prompt):
    """`text` without `prompt` at its start (its blanks at the end too, as
    a row reads back), or None if it does not start with it."""
    if not prompt:
        return None
    if text.startswith(prompt):
        return text[len(prompt):]
    if text == prompt.rstrip():
        return ""
    return None


class Editor:
    def __init__(self, write, width, history=None, screen=None, rows=25):
        self.write = write
        self.width = max(width, 8)
        self.rows = max(rows, 2)
        self.screen = screen  # screen_line(n) and cursor(), for the full style
        self.full = False     # the full-screen style
        self.on_screen = False  # the cursor out of the block, at (srow, scol)
        self.top = 0          # then the block's first row on the screen
        self.srow = 0
        self.scol = 0
        self.glued = False    # the cursor after the end of a line that fills its
                              # rows (shown on its last cell)
        self.entered = 0      # the last row of the line Enter took on the screen
        self.history = history if history is not None else History()
        self.prompt = ">>> "
        self.more = "... "
        self.routed = None
        self.lines = [""]
        self.row = 0
        self.col = 0
        self.shown_row = 0  # the cursor's screen row, from the block's first
        self.browse = None
        self.draft = None

    # --- the block on the screen ---

    def start(self, prompt, more, routed=None, text=""):
        """A new block at a new prompt, with `text` typed already (AUTO's
        line number, or the block a function key's function interrupted).
        `routed(line)` says whether a first line goes elsewhere whole (a
        prefix): it runs at Enter."""
        self.prompt = prompt
        self.more = more
        self.routed = routed
        self.lines = text.split("\n")
        self.row = len(self.lines) - 1
        self.col = len(self.lines[-1])
        self.shown_row = 0
        self.on_screen = False
        self.browse = None
        self.draft = None
        if len(self.lines) == 1 and len(prompt) + len(text) < self.width:
            self.write(prompt + text)
        else:
            self.redraw()

    def set_prompts(self, prompt, more, routed=None):
        """New prompts for the block being typed (a mode change), redrawn."""
        self.prompt = prompt
        self.more = more
        self.routed = routed
        self.redraw()

    def text(self):
        return "\n".join(self.lines)

    def at_start(self):
        """Whether the cursor is at the block's very start."""
        return self.row == 0 and self.col == 0

    def type_text(self, s):
        """`s` typed at the cursor (a function key's text)."""
        self._insert(s)
        self.redraw()

    def submit(self):
        """The block runs, as at Ctrl+Enter."""
        return self._finish()

    def _prefix(self, i):
        return self.prompt if i == 0 else self.more

    def _rows(self, n):
        return 1 if n == 0 else (n - 1) // self.width + 1

    def _place(self, i, col):
        """Screen row (from the block's first) and column of position `col`
        of line `i`."""
        row = 0
        for j in range(i):
            row += self._rows(len(self._prefix(j)) + len(self.lines[j]))
        offset = len(self._prefix(i)) + col
        return row + offset // self.width, offset % self.width

    def redraw(self):
        self._back()
        out = []
        if self.shown_row > 0:
            out.append("\x1b[%dA" % self.shown_row)
        out.append("\r\x1b[J")
        out.append("\n".join(self._prefix(i) + line for i, line in enumerate(self.lines)))
        # The cursor is at the end of the last line now: where is that?
        last = len(self.lines) - 1
        end_row = 0
        for j in range(last):
            end_row += self._rows(len(self._prefix(j)) + len(self.lines[j]))
        end_len = len(self._prefix(last)) + len(self.lines[last])
        end_row += self._rows(end_len) - 1
        row, col = self._place(self.row, self.col)
        if row < end_row:
            out.append("\x1b[%dA" % (end_row - row))
        elif row > end_row:
            # Below the text's end (a line exactly the width): newlines, which
            # scroll at the screen's bottom where CSI B would not.
            out.append("\n" * (row - end_row))
        out.append("\r")
        if col:
            out.append("\x1b[%dC" % col)
        self.shown_row = row
        self.write("".join(out))

    def aside(self, text):
        """`text` (whole lines) printed where the block is, and the block
        drawn again under it: a background job's output (step 7b). False,
        printing nothing, while the cursor is out on the screen (the full
        style), where rows moving up under it would be in the way."""
        if self.on_screen:
            return False
        up = "\x1b[%dA" % self.shown_row if self.shown_row > 0 else ""
        self.write(up + "\r\x1b[J" + text)
        self.shown_row = 0
        self.redraw()
        return True

    def _end_row(self):
        """The block's last screen row, from its first."""
        last = len(self.lines) - 1
        row = 0
        for j in range(last):
            row += self._rows(len(self._prefix(j)) + len(self.lines[j]))
        row += self._rows(len(self._prefix(last)) + len(self.lines[last])) - 1
        return max(row, self._place(self.row, self.col)[0])

    def _unplace(self, rel, c):
        """The line and the position in it of screen row `rel` (from the
        block's first) and column `c`: in the prompt, the line's start; past
        its end, its end."""
        row = 0
        for i, line in enumerate(self.lines):
            n = self._rows(len(self._prefix(i)) + len(line))
            if rel < row + n or i == len(self.lines) - 1:
                offset = (rel - row) * self.width + c - len(self._prefix(i))
                return i, max(0, min(offset, len(line)))
            row += n

    def _to_end(self):
        """The cursor after the last line, for what comes after the block."""
        self.row = len(self.lines) - 1
        self.col = len(self.lines[self.row])
        self.redraw()

    # --- editing ---

    def _insert(self, s):
        line = self.lines[self.row]
        self.lines[self.row] = line[:self.col] + s + line[self.col:]
        self.col += len(s)

    def _backspace(self):
        if self.col > 0:
            line = self.lines[self.row]
            self.lines[self.row] = line[:self.col - 1] + line[self.col:]
            self.col -= 1
        elif self.row > 0:
            self.col = len(self.lines[self.row - 1])
            self.lines[self.row - 1] += self.lines.pop(self.row)
            self.row -= 1

    def _delete(self):
        line = self.lines[self.row]
        if self.col < len(line):
            self.lines[self.row] = line[:self.col] + line[self.col + 1:]
        elif self.row < len(self.lines) - 1:
            self.lines[self.row] += self.lines.pop(self.row + 1)

    def _left(self):
        if self.col > 0:
            self.col -= 1
        elif self.row > 0:
            self.row -= 1
            self.col = len(self.lines[self.row])

    def _right(self):
        if self.col < len(self.lines[self.row]):
            self.col += 1
        elif self.row < len(self.lines) - 1:
            self.row += 1
            self.col = 0

    def _vertical(self, step):
        to = self.row + step
        if 0 <= to < len(self.lines):
            self.row = to
            self.col = min(self.col, len(self.lines[to]))
        else:
            self._history(step)

    def _history(self, step):
        blocks = self.history.blocks
        if self.browse is None:
            if step > 0 or not blocks:
                return
            self.draft = self.text()
            self.browse = len(blocks)
        to = self.browse + step
        if to < 0:
            return
        self.browse = to
        if to >= len(blocks):
            text = self.draft
            self.browse = None
        else:
            text = blocks[to]
        self.lines = text.split("\n")
        self.row = len(self.lines) - 1
        self.col = len(self.lines[self.row])

    def _indent_after(self, i):
        """The indentation a new line after line `i` starts with."""
        j = i
        while j > 0 and not self.lines[j].strip():
            j -= 1
        line = self.lines[j]
        indent = len(line) - len(line.lstrip(" "))
        if code_part(line).rstrip().endswith(":"):
            indent += INDENT
        return indent

    def _finish(self):
        """The block ends: its text without trailing blank lines, which the
        history keeps."""
        self._to_end()
        self.write("\n")
        lines = list(self.lines)
        while len(lines) > 1 and not lines[-1].strip():
            lines.pop()
        text = "\n".join(lines)
        self.history.add(text)
        return ("run", text)

    def _enter(self):
        first = self.lines[0]
        if len(self.lines) == 1 and self.routed is not None and self.routed(first):
            return self._finish()
        if is_compound(first):
            last = self.lines[-1]
            if len(self.lines) >= 3 and not last.strip() and not self.lines[-2].strip():
                return self._finish()
        elif not open_brackets(self.text()):
            return self._finish()
        # One more line, at the end of the block.
        indent = self._indent_after(len(self.lines) - 1)
        self.lines.append(" " * indent)
        self.row = len(self.lines) - 1
        self.col = indent
        self.redraw()
        return None

    def feed(self, ch, key, mods):
        """One key press: what to do, or None to go on."""
        ctrl = mods & keys.CTRL
        if self.on_screen:
            return self._feed_screen(ch, key, mods)
        if self.full and key in (keys.UP, keys.DOWN) and self._full_ready():
            r, c = self._place(self.row, self.col)
            self._goto(self._top() + r + (1 if key == keys.DOWN else -1), c)
            return None
        if key in (keys.ENTER, keys.KP_ENTER):
            if ctrl:
                return self._finish()
            return self._enter()
        if key in FUNCTION_KEYS:
            return ("key", FUNCTION_KEYS[key])
        if ctrl and ch:
            c = ch.lower()
            if c == "d":
                if not self.text().strip():
                    self.write("\n")
                    return ("eof",)
                self._delete()
            elif c == "a":
                self.col = 0
            elif c == "e":
                self.col = len(self.lines[self.row])
            elif c == "k":
                self.lines[self.row] = self.lines[self.row][:self.col]
            elif c == "u":
                self.lines[self.row] = self.lines[self.row][self.col:]
                self.col = 0
            else:
                return None
        elif key == keys.BACKSPACE:
            self._backspace()
        elif key == keys.DELETE:
            self._delete()
        elif key == keys.LEFT:
            self._left()
        elif key == keys.RIGHT:
            self._right()
        elif key == keys.HOME:
            self.col = 0
        elif key == keys.END:
            self.col = len(self.lines[self.row])
        elif key == keys.UP:
            self._vertical(-1)
        elif key == keys.DOWN:
            self._vertical(1)
        elif key == keys.PAGE_UP:
            self._history(-1)
        elif key == keys.PAGE_DOWN:
            self._history(1)
        elif key == keys.TAB:
            self._insert(" " * (INDENT - self.col % INDENT))
        elif ch and ch >= " " and not mods & (keys.ALT | keys.META):
            at_end = self.row == len(self.lines) - 1 and self.col == len(self.lines[self.row])
            self._insert(ch)
            if at_end and (len(self._prefix(self.row)) + self.col) % self.width != 0:
                # Typed at the end, not reaching the last column: the
                # character is all that changes on the screen.
                self.write(ch)
                return None
        else:
            return None  # ESC and the keys that type nothing
        self.redraw()
        return None

    # --- the full-screen style: the rest of the screen ---

    def _full_ready(self):
        """Whether the screen can be read: the full style needs it."""
        return self.screen is not None and self.screen.cursor() is not None

    def _cup(self, r, c):
        self.write("\x1b[%d;%dH" % (r + 1, c + 1))

    def _top(self):
        """The block's first row on the screen."""
        if self.on_screen:
            return self.top
        return self.screen.cursor()[1] - self.shown_row

    def _back(self):
        """From the screen to the block (whose redraw places the cursor)."""
        if self.on_screen:
            self._cup(self.top, 0)
            self.shown_row = 0
            self.on_screen = False
            self.glued = False

    def _goto(self, r, c):
        """The cursor to row `r`, column `c` of the screen: into the block,
        if the row is one of its rows."""
        r = max(0, min(r, self.rows - 1))
        c = max(0, min(c, self.width - 1))
        top = self._top()
        self.glued = False
        if top <= r <= top + self._end_row():
            self.row, self.col = self._unplace(r - top, c)
            self.redraw()  # from the screen, back first
            return
        if not self.on_screen:
            self.top = top
            self.on_screen = True
        self.srow, self.scol = r, c
        self._cup(r, c)

    def _line(self, r):
        return self.screen.screen_line(r)

    def _blank(self, r):
        return self._line(r) == (r, r, "")

    def _in_block(self, r):
        return self.top <= r <= self.top + self._end_row()

    def _scroll(self):
        """The whole screen up a row (the top one into the scrollback)."""
        self._cup(self.rows - 1, 0)
        self.write("\n")
        self.top -= 1
        self.srow -= 1

    def _grow(self, first, last):
        """One more row for the line on rows `first` to `last`, below it:
        a blank row, or one made by pushing the rows below down (the screen
        scrolled up first if its last row is not blank, or is the
        block's). The line's rows then."""
        below = last + 1
        if below < self.rows and self._blank(below) and not self._in_block(below):
            return first, below
        bottom = self.rows - 1
        if below > bottom or not self._blank(bottom) or self._in_block(bottom):
            self._scroll()
            first -= 1
            last -= 1
            below -= 1
            if below == bottom:
                return first, below
        self._cup(below, 0)
        self.write("\x1b[L")  # from `below` down a row; the blank last falls off
        if self.top >= below:
            self.top += 1
        return first, below

    def _screen_edit(self, change):
        """The line at the cursor changed by `change(text, offset)`, which
        gives the new text and offset, written again in place."""
        w = self.width
        if self.glued:
            first, last, text = self._line(self.srow)
            offset = len(text)
        else:
            first, last, text = self._line(self.srow)
            offset = (self.srow - first) * w + self.scol
            if offset > len(text):
                text += " " * (offset - len(text))
        new, offset = change(text, offset)
        need = self._rows(len(new))
        while last - first + 1 < need:
            first, last = self._grow(first, last)
        out = ["\x1b[%d;1H" % (first + 1), new]
        if not new or len(new) % w:
            out.append("\x1b[K")  # not at a row's end: that would erase its last
        for r in range(first + need, last + 1):
            out.append("\x1b[%d;1H\x1b[2K" % (r + 1))
        self.write("".join(out))
        r, c = first + offset // w, offset % w
        self.glued = c == 0 and offset > 0 and offset == len(new)
        if self.glued:  # after a line that fills its rows: on its last cell
            r, c = r - 1, w - 1
        self.srow, self.scol = r, c
        self._cup(r, c)

    def _screen_enter(self):
        """Enter on the screen: the line there, its prompt left out; in
        Python, the whole block it is part of."""
        first, last, text = self._line(self.srow)
        self.entered = last
        blocks = self.more and self.more != self.prompt
        head = None
        if blocks and strip_prompt(text, self.more) is not None:
            r = first - 1
            while r >= 0:
                f, l, t = self._line(r)
                if strip_prompt(t, self.prompt) is not None:
                    head = (f, l, t)
                    break
                if strip_prompt(t, self.more) is None:
                    break
                r = f - 1
        elif blocks and strip_prompt(text, self.prompt) is not None:
            head = (first, last, text)
        if head is not None:
            lines = [strip_prompt(head[2], self.prompt)]
            r = head[1] + 1
            while r < self.rows and not self._in_block(r):
                f, l, t = self._line(r)
                body = strip_prompt(t, self.more)
                if body is None:
                    break
                lines.append(body)
                self.entered = l
                r = l + 1
            while len(lines) > 1 and not lines[-1].strip():
                lines.pop()
            text = "\n".join(lines)
        else:
            for prompt in (self.prompt, self.more):
                body = strip_prompt(text, prompt)
                if body is not None:
                    text = body
                    break
        if not text.strip():
            self.next_row()
            return None
        return ("screen", text)

    def next_row(self):
        """After a line Enter took on the screen and the shell kept there
        (a program line): the cursor to the next row's start, as on a C64."""
        r = self.entered + 1
        if r >= self.rows:
            self._scroll()
            r = self.rows - 1
        self._goto(r, 0)

    def reenter(self, text):
        """A line Enter took on the screen, entered again at the prompt:
        it takes the place of the block there and runs."""
        self._back()
        self.lines = text.split("\n")
        self.browse = None
        return self._finish()

    def _feed_screen(self, ch, key, mods):
        ctrl = mods & keys.CTRL
        w = self.width
        r, c = self.srow, self.scol
        if key in (keys.ENTER, keys.KP_ENTER):
            return self._screen_enter()
        if key in FUNCTION_KEYS:
            return ("key", FUNCTION_KEYS[key])
        if key in (keys.PAGE_UP, keys.PAGE_DOWN):
            self._back()
            self._history(-1 if key == keys.PAGE_UP else 1)
            self.redraw()
            return None
        c_key = ch.lower() if ctrl and ch else ""
        if key == keys.UP:
            if r > 0:
                self._goto(r - 1, c)
        elif key == keys.DOWN:
            if r < self.rows - 1:
                self._goto(r + 1, c)
        elif key == keys.LEFT:
            if c > 0:
                self._goto(r, c - 1)
            elif r > 0:
                self._goto(r - 1, w - 1)
        elif key == keys.RIGHT:
            if c < w - 1:
                self._goto(r, c + 1)
            elif r < self.rows - 1:
                self._goto(r + 1, 0)
        elif key == keys.HOME or c_key == "a":
            self._goto(self._line(r)[0], 0)
        elif key == keys.END or c_key == "e":
            first, last, text = self._line(r)
            n = len(text)
            if n and n % w == 0:  # after a line that fills its rows
                self._goto(first + n // w - 1, w - 1)
                self.glued = True
            else:
                self._goto(first + n // w, n % w)
        elif key == keys.BACKSPACE:
            self._screen_edit(lambda t, o: (t[:o - 1] + t[o:], o - 1) if o > 0 else (t, o))
        elif key == keys.DELETE or c_key == "d":
            self._screen_edit(lambda t, o: (t[:o] + t[o + 1:], o))
        elif c_key == "k":
            self._screen_edit(lambda t, o: (t[:o], o))
        elif c_key == "u":
            self._screen_edit(lambda t, o: (t[o:], 0))
        elif key == keys.TAB:
            self._screen_edit(lambda t, o: (t[:o] + " " * (INDENT - o % INDENT) + t[o:],
                                            o + INDENT - o % INDENT))
        elif ch and ch >= " " and not ctrl and not mods & (keys.ALT | keys.META):
            self._screen_edit(lambda t, o: (t[:o] + ch + t[o:], o + 1))
        return None

    def word(self):
        """The word at the cursor, or just before it (F1's help), in the
        block or, in the full-screen style, on the screen: "" if none."""
        import helptext

        if self.on_screen:
            first, last, text = self._line(self.srow)
            i = len(text) if self.glued else (self.srow - first) * self.width + self.scol
        else:
            text = self.lines[self.row]
            i = self.col
        return helptext.word_at(text, i)

    def cancel(self, mark=True):
        """The block is dropped, a new prompt comes: at Ctrl+C with ^C after
        it (mark), as a terminal shows it."""
        self._to_end()
        self.write("^C\n" if mark else "\n")
