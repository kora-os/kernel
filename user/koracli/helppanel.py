# SPDX-License-Identifier: GPL-3.0-or-later
#
# The F1 help panel (KoraCLI step 8c, project_doc/koracli-spec.md §13): F1 on
# a word shows its help.txt entry (helptext.py) in a panel over the
# console's right-hand columns, beside the line being typed, which stays as
# it is; with no word, the overview. F1 again on the same word shows the
# next page, and past the last one closes the panel; F1 on another word
# shows that one; Esc closes it. It stays open while commands run.
#
# The console draws it (CON_PANEL, libscreen's console.c): kora.panel(cols,
# text) shows text in a panel `cols` wide, as tall as the grid, and
# kora.panel(0, None) takes it away; the grid's text under it shows again.
# This module lays the entry out: a title row, the text wrapped to the
# panel's width with a border on its left, pages as tall as the grid, a
# row of keys at the bottom. Pure Python over those two functions, tested
# on the unix port (tests/micropython/koracli_panel.py).

import helptext

WIDTH = 48  # the panel's columns, at most
NARROWEST = 24  # and at least: narrower, F1 prints the help instead
GRID_LEFT = 8  # the grid's columns the console keeps beside the panel
BORDER = "│ "
TITLE = "\x1b[7m"
PLAIN = "\x1b[0m"


def width_for(cols):
    """The panel's width on a grid `cols` wide, or 0 when it does not fit."""
    w = min(WIDTH, max(NARROWEST, cols // 2))
    return w if cols - w >= GRID_LEFT else 0


def wrap(text, width):
    """`text`'s lines cut at word boundaries to `width`, a line's
    continuation indented a little past its own indent."""
    out = []
    for line in text.split("\n"):
        line = line.rstrip()
        indent = len(line) - len(line.lstrip())
        pad = " " * min(indent + 2, width // 2)
        while len(line) > width:
            cut = line.rfind(" ", 0, width + 1)
            if cut <= 0 or not line[:cut].strip():
                cut = width  # no space to cut at: cut the word
            out.append(line[:cut].rstrip())
            line = pad + line[cut:].lstrip()
        out.append(line)
    return out


def _bar(text, width):
    text = text[:width]
    return TITLE + text + " " * (width - len(text)) + PLAIN


def pages(word, width, rows):
    """The entry for `word` as the panel's pages: each a list of `rows`
    rows (title, text, keys)."""
    title = " Help: " + (word if word != helptext.OVERVIEW else "KoraCLI")
    body = wrap(helptext.text(None if word == helptext.OVERVIEW else word), width - len(BORDER))
    while body and not body[-1]:
        body.pop()
    room = max(rows - 2, 1)
    chunks = [body[i:i + room] for i in range(0, len(body), room)] or [[]]
    out = []
    for n, chunk in enumerate(chunks):
        keys = " F1 more  Esc close" if n + 1 < len(chunks) else " F1 Esc close"
        if len(chunks) > 1:
            keys += "  %d/%d" % (n + 1, len(chunks))
        lines = [_bar(title, width)]
        lines += [BORDER + line for line in chunk]
        lines += [BORDER.rstrip()] * (room - len(chunk))
        lines.append(_bar(keys, width))
        out.append(lines[:rows])
    return out


class Panel:
    """The panel, over `show` (kora.panel) and `size` (kora.size): .word
    is the entry shown, None when it is closed."""

    def __init__(self, show, size):
        self._show = show
        self._size = size
        self.word = None
        self.page = 0
        self._pages = []
        self._shape = None

    def f1(self, word):
        """F1 on `word` (None: the overview): True if the panel shows it, or
        has closed; False if there is no panel (help is printed instead)."""
        word = word or helptext.OVERVIEW
        if self.word is not None and helptext.key(word) == helptext.key(self.word):
            if self.page + 1 < len(self._pages):
                self.page += 1
                return self._draw()
            self.close()
            return True
        self.word = word
        self.page = 0
        self._shape = None
        return self._draw()

    def close(self):
        if self.word is not None:
            self.word = None
            if self._show is not None:
                self._show(0, None)

    def refresh(self):
        """After a command: drawn again if the grid's size changed (a font,
        or `display WxH`)."""
        if self.word is not None:
            size = self._size()
            if size and tuple(size[:2]) != self._shape:
                self._draw()

    def _draw(self):
        size = self._size() if self._show is not None else None
        width = width_for(size[0]) if size else 0
        if not width:
            self.word = None
            return False
        shape = tuple(size[:2])
        if shape != self._shape:
            self._pages = pages(self.word, width, size[1])
            self._shape = shape
            self.page = min(self.page, len(self._pages) - 1)
        if not self._show(width, "\n".join(self._pages[self.page])):
            self.word = None
            return False
        return True
