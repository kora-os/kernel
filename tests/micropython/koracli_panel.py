# SPDX-License-Identifier: GPL-3.0-or-later
#
# The F1 help panel (KoraCLI step 8c, user/koracli/helppanel.py) on the unix
# port, over stand-ins for kora.panel and kora.size: the panel's width for
# a grid; help.txt's lines wrapped to it (words kept whole, continuations
# indented, a word longer than the line cut); an entry as pages as tall as
# the grid, with a title, a border and the keys; F1 opening the overview or
# an entry, F1 again paging and then closing, another word replacing it,
# close(); a console without a panel, or a grid too narrow, telling F1 to
# print instead; refresh() after the grid's size changed.

import helppanel
import helptext

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


shown = []
grid = [128, 94]


def show(cols, text):
    shown.append((cols, text))
    return True


def size():
    return tuple(grid)


# The width.
check(helppanel.width_for(128) == 48 and helppanel.width_for(80) == 40, "48 at most, half")
check(helppanel.width_for(40) == 24 and helppanel.width_for(32) == 24, "24 at least")
check(helppanel.width_for(31) == 0, "a grid too narrow keeps 8 columns")

# Wrapping.
w = helppanel.wrap("one two three four five six", 10)
check(w == ["one two", "  three", "  four", "  five six"], "words kept whole: %r" % w)
w = helppanel.wrap("    indented line goes on", 14)
check(w == ["    indented", "      line", "      goes on"], "an indent kept: %r" % w)
check(helppanel.wrap("abcdefghijklmno", 6) == ["abcdef", "  ghij", "  klmn", "  o"],
      "a long word cut: %r" % helppanel.wrap("abcdefghijklmno", 6))
check(helppanel.wrap("a\n\nb ", 5) == ["a", "", "b"], "lines and blank lines kept")
for line in helppanel.wrap(helptext.text("pipe"), 46):
    check(len(line) <= 46, "every line fits: %r" % line)

# Pages.
ps = helppanel.pages("pipe", 48, 10)
check(len(ps) > 1 and all(len(p) == 10 for p in ps), "pages as tall as the grid: %d" % len(ps))
check(ps[0][0].startswith("\x1b[7m Help: pipe") and ps[0][0].endswith("\x1b[0m"), "the title")
check(ps[0][1].startswith("│ "), "the border: %r" % ps[0][1])
check(" F1 more  Esc close  1/" in ps[0][-1] and " F1 Esc close  " in ps[-1][-1], "the keys")
check(len(ps[0][0]) == 48 + 8, "the title across the panel")
one = helppanel.pages("koracli", 48, 200)
check(len(one) == 1 and "1/" not in one[0][-1] and one[0][-2] == "│", "one page, filled")
check(helppanel.pages("koracli", 48, 200)[0][0].startswith("\x1b[7m Help: KoraCLI"), "overview")

# F1.
p = helppanel.Panel(show, size)
check(p.f1(None) and p.word == "koracli" and shown[-1][0] == 48, "F1: the overview")
check("KoraCLI" in shown[-1][1], "its text")
check(p.f1("pipe") and p.word == "pipe" and p.page == 0, "F1 on another word")
check(shown[-1][1].count("\n") == 93, "as tall as the grid")
grid[1] = 12
p.refresh()
check(shown[-1][1].count("\n") == 11 and len(shown) == 3, "refresh: the grid's new size")
pages = len(helppanel.pages("pipe", 48, 12))
for n in range(1, pages):
    check(p.f1("PIPE") and p.page == n, "F1 again: page %d" % n)
check(p.f1("pipe") and p.word is None and shown[-1] == (0, None), "past the last: closed")
n = len(shown)
p.close()
check(len(shown) == n, "closing a closed panel does nothing")
p.f1("grep")
p.close()
check(p.word is None and shown[-1] == (0, None), "close()")

# No panel: F1 prints instead.
grid[0] = 30
check(not p.f1("pipe") and p.word is None, "a grid too narrow")
grid[0] = 128
check(not helppanel.Panel(None, size).f1("pipe"), "no kora.panel")
check(not helppanel.Panel(lambda c, t: False, size).f1("pipe"), "a console without a panel")
check(not helppanel.Panel(show, lambda: None).f1("pipe"), "no console size")

print("koracli panel: %s" % ("all passed" if not failures else "%d failed" % failures))
