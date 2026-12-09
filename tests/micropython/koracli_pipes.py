# SPDX-License-Identifier: GPL-3.0-or-later
#
# Pipelines (KoraCLI steps 8b1 and 8b2) on the unix port: | in a command line
# (user/koracli/bang.py: stages, where < and > may go, the mistakes, the
# Python a ! line becomes, OS mode's stages); running them (kora._pipeline
# in user/python/kora.py) over a stand-in for the programs: a program's
# output to a wrapper, objects from wrapper to wrapper, < file into a
# filter, > and >> from a wrapper, x = !a | b, programs next to each other
# run together (one _kora.execute), a wrapper's result as their text, &
# with the programs at the end in the background, what is refused (a pipe
# into a wrapper that does not read one, & ending with a wrapper), a
# program that does not start named;
# the filters (user/koracli/commands.py: grep, head, tail, sort, wc) over
# text and over objects.

import os

import bang
import commands
import kora

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


def raises(fn, text):
    try:
        fn()
    except bang.CommandError as e:
        check(str(e) == text, "the error %r, not %r" % (str(e), text))
        return
    check(False, "no error, expected %r" % text)


# Parsing.
c = bang.parse("ls docs | grep txt | sort -r")
check(c["words"] == [["ls"], ["docs"]], "the first command: %r" % c["words"])
check(c["pipe"] == [[["grep"], ["txt"]], [["sort"], ["-r"]]], "the stages: %r" % c["pipe"])
check(bang.parse("ls")["pipe"] == [], "no pipe")
c = bang.parse("grep a<in.txt|head 2>out.txt &")
check(c["words"] == [["grep"], ["a"]] and c["pipe"] == [[["head"], ["2"]]], "no spaces needed")
check(c["stdin"] == ["in.txt"] and c["stdout"] == ["out.txt"] and c["background"], "< > &")
check(bang.parse("echo 'a|b' a\\|b")["words"] == [["echo"], ["a|b"], ["a|b"]], "| quoted")
raises(lambda: bang.parse("| grep x"), "| needs a command before it")
raises(lambda: bang.parse("ls || grep x"), "| needs a command before it")
raises(lambda: bang.parse("ls |"), "| needs a command after it")
raises(lambda: bang.parse("ls > f | grep x"), "> goes in the last command, after the last |")
raises(lambda: bang.parse("ls | grep x < f"), "< goes in the first command, before the first |")
raises(lambda: bang.parse("ls | < f"), "< goes in the first command, before the first |")
raises(lambda: bang.parse("ls | grep x >"), "> needs a file")
code = bang.translate("x = !ls | grep {word}")
check(code == "x = kora._bang(True, [('ls',)], pipe=[[('grep',), ((word,),)]])", code)
check(bang.translate("!ls|wc") == "kora._bang(False, [('ls',)], pipe=[[('wc',)]])", "!ls|wc")
check(bang.os_line("dir | sort size")["pipe"] == [[["sort"], ["size"]]], "OS mode's line")

# Running them, over a stand-in for _kora.execute's programs, run in turn:
# ls gives three names, cat copies its input, rev turns its lines round,
# fails fails, nosuch is not there.
ran = []


def programs(argvs, text, capture, background, core, stdin, stdout, append, report=False):
    ran.append(([a[0] for a in argvs], text, capture, background, core, stdin, stdout))
    data, err, code = text or "", "", 0
    for k, argv in enumerate(argvs):
        if argv[0] == "nosuch":
            raise OSError(2, k)
        if argv[0] == "ls":
            data = "notes.txt\nREADME.TXT\nbin/\n"
        elif argv[0] == "rev":
            data = "".join("".join(line[i] for i in range(len(line) - 1, -1, -1)) + "\n"
                           for line in data.split("\n")[:-1])
        elif argv[0] == "fails":
            data, err, code = "", "fails: broken\n", 3
    if background:
        return 42
    if capture:
        return (code, data, err)
    print(data + err, end="")
    if report:
        print("[7] exited with %d" % code)
    return code


kora._programs = programs
commands.register()


def bang_line(text, capturing=False):
    c = bang.parse(text)
    words = [[tuple(p) if isinstance(p, tuple) else p for p in w] for w in c["words"]]
    return kora._bang(capturing, words, stdin=c["stdin"], stdout=c["stdout"],
                      append=c["append"], background=c["background"], core=c["core"],
                      pipe=c["pipe"])


print("== ls | grep txt")
bang_line("ls | grep txt")
check(ran[-1] == (["ls"], None, True, False, None, None, None), "ls captured: %r" % (ran[-1],))
print("== ls @2 | sort -r")
bang_line("ls | sort -r @2")
check(ran[-1][4] == 2, "the core: %r" % (ran[-1],))
print("== ls | grep -v txt | wc")
bang_line("ls | grep -v txt | wc")
x = bang_line("ls | head 1", True)
check(isinstance(x, kora.Listing) and list(x) == ["notes.txt"], "kept: %r" % x)
check(kora.status == 0, "the status")
print("== fails | wc")
bang_line("fails | wc")
check(kora.status == 3, "the program's status")

# Objects from wrapper to wrapper: Files stay Files.
DIR = "/tmp/koracli-pipes-test"
try:
    os.mkdir(DIR)
except OSError:
    for name in os.listdir(DIR):
        os.remove(DIR + "/" + name)
for name, size in (("b.txt", 12), ("A.BAS", 3), ("c.txt", 7)):
    with open(DIR + "/" + name, "w") as f:
        f.write("x" * size)
os.chdir(DIR)
print("== dir | grep txt")
bang_line("dir | grep txt")
print("== dir | sort -r size | head 2")
bang_line("dir | sort -r size | head 2")
fs = bang_line("dir | grep .TXT | sort size", True)
check(isinstance(fs, kora.Files) and [f.name for f in fs] == ["c.txt", "b.txt"], "Files: %r" % fs)
print("== dir | tail 1 | wc")
bang_line("dir | tail 1 | wc")
w = bang_line("dir | wc", True)
check((w.lines, w.words) == (3, 3), "wc's fields")
print("== dir | sort nosuch, dir | sort dir")
bang_line("dir | sort nosuch")
bang_line("dir | sort -r dir | head 1")

# < into a filter, > and >> from a wrapper.
with open("notes", "w") as f:
    f.write("apple pie\nBanana split\ncherry\n")
print("== grep an < notes, wc < notes")
bang_line("grep an < notes")
bang_line("wc < notes")
bang_line("sort -r < notes > sorted")
bang_line("dir | grep notes >> sorted")
with open("sorted") as f:
    print(f.read(), end="")
print("== mistakes")
bang_line("grep x < missing")
bang_line("dir < notes")
bang_line("ls | cd x")
bang_line("ls | nosuch")
bang_line("nosuch | grep x")
bang_line("ls | rev | nosuch | cat @1")
bang_line("ls | grep x &")
bang_line("grep x")
bang_line("ls | head x")
bang_line("ls | grep")
before = len(ran)
bang_line("ls | rev | cd x")
check(len(ran) == before, "nothing run when a stage is refused")

# Programs next to each other run together; a wrapper's result is their
# text, as it is shown; the last program's status.
print("== ls | rev | cat")
bang_line("ls | rev | cat")
check(ran[-1][:3] == (["ls", "rev", "cat"], None, False), "one run: %r" % (ran[-1],))
print("== dir | grep txt | rev > reversed")
bang_line("dir | grep txt | rev > reversed")
check(ran[-1][0] == ["rev"] and ran[-1][1].startswith("b.txt") and ran[-1][1].endswith("\n") and
      ran[-1][6] == "reversed", "the text, and > to the last: %r" % (ran[-1],))
bang_line("pwd | cat", True)  # kept: the path is the host's
check(ran[-1][1] == os.getcwd(), "a str as it is: %r" % (ran[-1][1],))
bang_line("ls | grep nothing | cat")
check(ran[-1][1] == "", "nothing to read")
print("== ls | fails | rev | wc")
bang_line("ls | fails | rev | wc")
check(kora.status == 3 and ran[-1][2], "captured before wc")
bang_line("cat < notes | rev")
check(ran[-1][5] == "notes" and ran[-1][1] is None, "< to the first program")
r = bang_line("ls | rev | head 1 | rev", True)
check(r == "notes.txt\n" and ran[-1][2], "kept: %r" % r)

# & : the programs at the end in the background, what is before them first.
print("== dir | rev | cat &")
job = bang_line("dir | rev | cat &", True)
check(isinstance(job, kora.Job) and job.pid == 42 and ran[-1][3], "a Job: %r" % job)
check(job.command == "dir | rev | cat", "its command: %r" % job.command)
check(ran[-1][1].startswith("A.BAS"), "dir's text")
bang_line("ls | rev | grep x &")
kora._jobs.clear()

# A wrapper of one's own: pipe=True, called with input=.
seen = []


@kora.cmd.register(pipe=True)
def upper(*args, input=None):
    seen.append(type(input).__name__)
    return str(input).upper()


print("== ls | upper, upper < notes")
bang_line("ls | upper")
bang_line("upper < notes")
check(seen == ["Captured", "str"], "what came: %r" % seen)
check(kora.cmd.reads_pipe("upper") and not kora.cmd.reads_pipe("dir"), "reads_pipe")
kora.cmd.register(upper)
check(not kora.cmd.reads_pipe("upper"), "registered again without pipe=True")
kora.cmd.unregister("upper")

# A filter from code, and a single wrapper as before.
check(list(kora.cmd.head("1", input="a\nb\n")) == ["a"], "head from code")
check(str(kora.cmd.wc(input="two words\n")) == "1 line, 2 words, 10 characters", "wc's text")
bang_line("pwd > here")
with open("here") as f:
    check(f.read() == os.getcwd() + "\n", "pwd > here")

for name in os.listdir(DIR):
    os.remove(DIR + "/" + name)
os.chdir("/")
os.rmdir(DIR)
print("koracli pipes: %s" % ("all passed" if not failures else "%d failed" % failures))
