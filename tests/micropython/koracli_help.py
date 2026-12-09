# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's help (user/koracli/helptext.py and help.txt, step 6d) on the
# unix port: every BASIC keyword and every Python name KoraCLI gives has an
# entry; the lookups (any case, a.b, a line number before), the overview and
# the topics; help(obj), plot?, BASIC's HELP in both dialects and the word
# F1 takes from the editor.

import bbc
import classic
import editor
import helptext
import kora
import shell

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


# Every word: both dialects' statements and functions, the operators, and
# the Python names at KoraCLI's prompt.
words = list(classic.STATEMENTS) + list(classic.FUNCTIONS) + list(classic.OPERATORS)
words += ["INKEY$", "TI", "TI$", "TAB", "SPC", "THEN", "TO", "STEP", "FN"]
words += list(bbc.STATEMENTS) + list(bbc.UNARY) + list(bbc.BRACKETED) + list(bbc.VALUES)
words += list(bbc.OPERATORS) + ["PROC", "FN", "ENDPROC", "OF", "BY"]
words += list(shell.MACHINE_NAMES) + list(shell.CANVAS_NAMES) + list(shell.SOUND_NAMES)
words += ["config", "kora", "help", "canvas", "synth", "kora.run", "kora.capture", "kora.row",
          "kora.panel", "kora.cursor", "kora.screen_line", "kora.machine", "kora.address", "config.save",
          "jobs", "kora.jobs", "job.wait", "job.kill", "job.fg", "dir", "kora.files",
          "volumes", "assign", "pwd", "grep", "head", "tail", "sort", "wc", "|"]
missing = [w for w in words if w not in ("BY", "OF") and helptext.find(w) is None]
check(not missing, "words without an entry: %s" % " ".join(missing))

# Lookups.
check(helptext.find("pset") == helptext.find("PSET") == helptext.find("plot"),
      "any case, and PSET is plot's entry")
check(helptext.find("plot?") == helptext.find(" plot() ") == helptext.find("canvas.plot"),
      "? and () left out; canvas.plot found by plot")
check(helptext.find("10PRINT") == helptext.find("PRINT"), "a line number before the word")
check(helptext.find("LEFT$") is not None and "MID$" in helptext.find("left$"), "LEFT$")
check(helptext.find("nothing_here") is None, "no entry")
check(helptext.text().startswith("KoraCLI: Python at the prompt."), "the overview")
check(helptext.text("") == helptext.text(), "an empty word: the overview")
check(helptext.text("nothing_here") ==
      "No help on nothing_here. HELP TOPICS lists the words help knows.", "no help")
topics = helptext.text("topics")
check("plot" in topics.split() and "koracli" not in topics.split(), "the topics: %s" % topics)
check(helptext.find("os").startswith("KoraCLI OS mode"), "OS mode's help")

# A user's own entries come first (s:help.txt).
path = "/tmp/koracli-help-test.txt"
with open(path, "w") as f:
    f.write("# mine\n@ plot mine\nMy plot.\n\n@ blink\nBlinks.\n")
files = [path, helptext.FILES[1]]
check(helptext.find("plot", files) == "My plot.", "the user's entry first")
check(helptext.find("blink", files) == "Blinks.", "the user's own word")
check(helptext.find("circle", files) == helptext.find("circle"), "and the rest from help.txt")
check(helptext.find("plot", ["/no/such/file", helptext.FILES[1]]) == helptext.find("plot"),
      "a missing file skipped")

# plot? and ?plot.
check(helptext.query("plot?") == "plot" and helptext.query(" ?circle ") == "circle",
      "plot? and ?circle")
check(helptext.query("kora.row?") == "kora.row", "a dotted name")
check(helptext.query("x = 1?") is None and helptext.query("?") is None and
      helptext.query("print('?')") is None, "not help")

# The word at a position, as F1 takes it.
check(helptext.word_at("print(circle(1))", 8) == "circle", "inside a word")
check(helptext.word_at("x = sound", 9) == "sound", "just after one")
check(helptext.word_at("A$ = LEFT$(B$, 2)", 6) == "LEFT$", "a $ word")
check(helptext.word_at("kora.row(3)", 6) == "kora.row", "a dotted word")
check(helptext.word_at("a  b", 2) == "" and helptext.word_at("(  )", 2) == "", "between")

# help() at the prompt: by the name an object has there.
import canvas

out = []
ns = {"plot": canvas.plot, "canvas": canvas, "kora": kora}
h = helptext.Helper(ns)
check(repr(h).startswith("Type help()"), "help alone says how")
check(helptext.names_of(canvas.plot, ns)[:2] == ["plot", "canvas.plot"], "plot's names: %r" %
      (helptext.names_of(canvas.plot, ns),))
check("kora.row" in helptext.names_of(kora.row, ns), "kora.row's names")
print("== help(plot)")
h(canvas.plot)
print("== help(kora.cursor)")
h(kora.cursor)
print("== help('rest') and help(2.5)")
h("rest")
h(2.5)

# BASIC's HELP, in both dialects.
written = []
b = classic.Interpreter(written.append, None, None, 40)
b.help = helptext.show
b.execute("HELP PSET")
check("".join(written) == helptext.text("plot") + "\n", "Classic's HELP PSET")
written.clear()
b.execute("help left$")
check("".join(written) == helptext.text("LEFT$") + "\n", "any case, a $ word")
written.clear()
b.execute("HELP")
check("".join(written).startswith("KoraCLI: Python"), "HELP alone: the overview")
written.clear()
b.execute('HELP "SOUND": PRINT 1')
check("".join(written) == helptext.text("sound") + "\n 1 \n", "a string, then the next "
      "statement: %r" % "".join(written)[-20:])
written.clear()
r = bbc.Interpreter(written.append, None, None, 40)
r.help = helptext.show
r.execute("HELP GCOL")
check("".join(written) == helptext.text("colour") + "\n", "BBC's HELP GCOL")
written.clear()
r.execute("PRINT 1;: HELP MOVE")
check("".join(written) == "         1\n" + helptext.text("move") + "\n", "after a line left open, on a "
      "line of its own: %r" % "".join(written)[:20])
written.clear()
r.help = None
r.execute("HELP")
check("".join(written) == "No help here.\n", "without the shell's help")

# F1's word, from the editor's block.
ed = editor.Editor(lambda s: None, 40)
ed.start(">>> ", "... ")
for c in "x = circle(1)":
    ed.feed(c, 0x04, 0)
for _ in range(5):
    ed.feed("", 0x50, 0)  # Left
check(ed.word() == "circle", "the block's word: %r" % ed.word())

print("koracli help: %s" % ("all passed" if not failures else "%d failed" % failures))
