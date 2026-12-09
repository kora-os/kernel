# SPDX-License-Identifier: GPL-3.0-or-later
#
# Rich results from the built-in commands (KoraCLI step 8a, commands.py and
# kora.py) on the unix port: kora.files() and dir over a directory made
# here, File objects (.name, .path, .size, .dir, str the path, so {files}
# gives paths), the listing and its summary; volumes and assign as Volume
# and Assign objects over a stand-in for _kora's lists, shown as the lines
# they printed before; pwd's str; an empty list shows nothing.

import os

import commands
import kora

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


DIR = "/tmp/koracli-commands-test"


def clear(path):
    for name in os.listdir(path):
        full = path + "/" + name
        if os.stat(full)[0] & 0o170000 == 0o040000:
            clear(full)
            os.rmdir(full)
        else:
            os.remove(full)


try:
    os.mkdir(DIR)
except OSError:
    clear(DIR)
for name, size in (("b.txt", 12), ("A.BAS", 3), ("empty", 0)):
    with open(DIR + "/" + name, "w") as f:
        f.write("x" * size)
os.mkdir(DIR + "/zdocs")
os.mkdir(DIR + "/Code")

commands.register()

# kora.files(): Files, the directories first, each group by name.
fs = kora.files(DIR)
check(isinstance(fs, kora.Files) and isinstance(fs, list), "a list: %r" % type(fs))
check([f.name for f in fs] == ["Code", "zdocs", "A.BAS", "b.txt", "empty"], "the order: %r" % fs)
a = fs[2]
check(a.path == DIR + "/A.BAS" and a.size == 3 and not a.dir, "a file: %r" % (a,))
check(fs[0].dir and fs[0].size == 0, "a directory: %r" % (fs[0],))
check(str(a) == a.path, "str is the path")
check(repr(a) == "<File %s/A.BAS, 3 bytes>" % DIR and repr(fs[1]) == "<File %s/zdocs, dir>" % DIR,
      "repr: %r %r" % (a, fs[1]))
print("== the listing")
print(fs)
print(kora.Files())

# Relative paths: joined as typed; a volume's name, or a path ending in /.
os.chdir(DIR)
check([f.path for f in kora.files()][:2] == ["Code", "zdocs"], "here: names alone")
check(kora._join("df0:", "x") == "df0:x" and kora._join("a/", "x") == "a/x" and
      kora._join("a", "x") == "a/x", "joined")

# dir: the same, shown by !dir; its mistakes.
print("== !dir")
kora._bang(False, [("dir",), ("zdocs",)])
kora._bang(False, [("dir",), ("nowhere",)])
kora._bang(False, [("dir",), ("a",), ("b",)])
check(kora.run("dir") is not None and len(kora.capture("dir")) == 5, "x = !dir keeps them")
check(kora._argv([((kora.files(),),)])[:2] == ["Code", "zdocs"], "{files}: their paths")

# volumes and assign: objects, shown as before; str names them.
kora.volumes = lambda: [("df0", "KORA", True, False), ("df1", None, False, True)]
kora.assigns = lambda: [("sys", "df0:", True), ("c", "sys:bin", False)]
print("== !volumes, !assign")
kora._bang(False, [("volumes",)])
kora._bang(False, [("assign",)])
vs = kora.run("volumes")
check(isinstance(vs[0], kora.Volume) and vs[0].label == "KORA" and vs[0].boot and
      vs[1].read_only, "volumes: %r" % vs)
check(str(vs[0]) == "df0:" and vs[1].label is None, "a volume's str")
asg = kora.run("assign")
check(isinstance(asg[1], kora.Assign) and asg[1].target == "sys:bin" and not asg[1].fixed and
      str(asg[1]) == "c:", "assigns: %r" % asg)
kora._bang(False, [("volumes",), ("x",)])

# pwd: the path, a str; !pwd shows it.
check(kora.run("pwd") == os.getcwd(), "pwd's str")
kora.volumes = lambda: []
kora._bang(False, [("volumes",)])  # nothing at all

os.chdir("/")
clear(DIR)
os.rmdir(DIR)
print("koracli commands: %s" % ("all passed" if not failures else "%d failed" % failures))
