# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's configuration (user/koracli/config.py, step 6a) on the unix
# port: the default keys giving the bars KoraCLI always had, keys moved,
# taken away and given text or a function, a mode's keys hidden, bad
# settings reported and put back, the settings saved and read back, the
# startup file run in a namespace.

import os

import config

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


DIR = "/tmp/koracli-config-test"
try:
    os.mkdir(DIR)
except OSError:
    pass

print("== the default keys")
check(config.bar("PY", "Classic") ==
      "F1 Help  F2 OS  F3 PY  F4 BAS  F5 Run  F6 Save  F7 Load  F8 List", "Python mode's bar")
check(config.bar("BAS", "Classic") ==
      "F1 Help  F2 OS  F3 PY  F4 BBC  F5 Run  F6 Save  F7 Load  F8 List", "Classic BASIC's bar")
check(config.bar("BAS", "BBC") ==
      "F1 Help  F2 OS  F3 PY  F4 Classic  F5 Run  F6 Save  F7 Load  F8 List", "BBC BASIC's bar")
check(config.bar("OS", "Classic") == "F1 Help  F2 Back  F3 PY  F4 BAS", "OS mode's bar")
check(config.key("F5", "PY") is config.RUN and config.key("F5", "OS") is None,
      "Run works in the languages, not in OS mode")
check(config.key("F9", "PY") is None and config.key("F13", "PY") is None, "no F9, no F13")
print(config.dialect, config.mode, config.editor, config.ready, config.font, config.display)

print("== keys changed")


def clock():
    return "noon"


config.keys["F5"] = None
config.keys["F12"] = config.RUN
config.keys["F9"] = ("Dir", "!ls\n")
config.keys["F10"] = ("Time", clock)
check(config.check() == [], "good keys are no problem")
print(config.bar("PY", "Classic"))
print(config.bar("OS", "Classic"))
check(config.key("F9", "OS") == ("Dir", "!ls\n"), "a key's text works in every mode")
check(config.key("F12", "BAS") is config.RUN, "Run moved to F12")
check(repr(config.RUN) == "config.RUN", "an action's repr is its name in config")

print("== bad settings")
config.dialect = "Atari"
config.mode = "basic"
config.editor = "screen"
config.ready = 1
config.font = 8
config.display = ""
config.compile_basic = 1
config.keys["F2"] = "OS"
config.keys["F3"] = ("Py", 3)
config.keys["F13"] = config.HELP
for problem in config.check():
    print(problem)
check(config.dialect == "Classic" and config.mode == "PY" and config.editor == "line" and
      config.ready == "READY." and config.font is None and config.display is None and
      config.compile_basic is True, "bad settings back to their defaults")
check(config.keys["F2"] is config.OS and config.keys["F3"] is config.PY and
      "F13" not in config.keys, "bad keys back to their defaults")
config.keys = "nothing"
print(config.check())
check(config.bar("PY", "Classic") ==
      "F1 Help  F2 OS  F3 PY  F4 BAS  F5 Run  F6 Save  F7 Load  F8 List", "keys not a dict")
config.keys = {"F1": config.HELP}
check(config.check() == [] and config.bar("PY", "Classic") == "F1 Help",
      "a dict of fewer keys: the others none")

print("== saving and reading back")
config.reset()
check(config.saved() == ("# KoraCLI's settings, written by config.save() (docs/koracli.md).\n"
                         "# KoraCLI reads this file, then s:startup.py, at every start.\n", []),
      "the defaults: nothing to save")
config.dialect = "BBC"
config.mode = "BAS"
config.editor = "full"
config.ready = "Ok"
config.font = "spleen-8x16"
config.display = "640x480"
config.keys["F5"] = None
config.keys["F12"] = config.RUN
config.keys["F9"] = ("Dir", "!ls\n")
config.keys["F10"] = ("Time", clock)
text, skipped = config.saved()
print(text, end="")
print("skipped:", skipped)
before = config.snapshot()
path = DIR + "/config.py"
config.save(path)  # says F10 is not saved
config.reset()
check(config.snapshot() != before, "reset")
check(config.load(path), "the settings file read")
config.keys["F10"] = ("Time", clock)  # as the startup file would
check(config.snapshot() == before, "the settings read back as they were saved")
check(not config.load(DIR + "/none.py"), "no settings file: nothing")
try:
    config.save(DIR + "/no/such/dir/config.py")
    check(False, "saving where there is no room")
except OSError as e:
    print(e)

print("== the startup file")
config.reset()
with open(DIR + "/startup.py", "w") as f:
    f.write("config.mode = 'OS'\n"
            "def twice(x):\n"
            "    return 2 * x\n"
            "greeting = 'hi'\n")
ns = {"config": config}
check(config.startup(ns, DIR + "/startup.py"), "the startup file run")
check(ns["twice"](21) == 42 and ns["greeting"] == "hi", "its names in the namespace")
check(config.mode == "OS", "its settings")
check(not config.startup(ns, DIR + "/none.py"), "no startup file: nothing")
with open(DIR + "/startup.py", "w") as f:
    f.write("x = 1\n1 / 0\n")
try:
    config.startup(ns, DIR + "/startup.py")
    check(False, "the startup file's exception")
except ZeroDivisionError:
    check(ns["x"] == 1, "the startup file ran up to its exception")

for name in os.listdir(DIR):
    os.remove(DIR + "/" + name)
os.rmdir(DIR)

print("koracli config: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
