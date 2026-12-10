# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's configuration (project_doc/koracli-spec.md §14): the settings
# below, which `config` at the prompt is, read at every start from
# s:config.py (the settings config.save() wrote) and then s:startup.py (the
# startup file, any Python, run in KoraCLI's namespace: wrappers, functions,
# variables, and settings too). `s:` is sys:s, assigned by init.
#
#     config.dialect = "BBC"           # BASIC's dialect: "Classic" or "BBC"
#     config.mode = "BAS"              # the mode KoraCLI starts in: "PY", "BAS", "OS"
#     config.editor = "full"           # the editor's style: "line" or "full"
#     config.ready = "Ok"              # Classic BASIC's prompt
#     config.font = "spleen-8x16"      # as the font tool takes it
#     config.display = "640x480"       # as the display tool takes it
#     config.compile_basic = False     # BASIC's lines as closures, not Python
#     config.keys["F9"] = ("Dir", "!ls\n")    # a label and the text typed
#     config.keys["F10"] = ("Time", clock)    # a function called
#     config.keys["F5"] = None                # no key
#     config.keys["F12"] = config.RUN         # what F5 did
#
# dialect and mode are where KoraCLI starts; the rest takes effect after
# the command that changes it too. Bad values are reported and their
# defaults used. Nothing here calls the kernel but config.save()'s sync:
# the shell (shell.py) applies what this module holds, and the unix port
# tests it (tests/micropython/koracli_config.py).

import os

S_CONFIG = "s:config.py"
S_STARTUP = "s:startup.py"

DIALECTS = ("Classic", "BBC")
MODES = ("PY", "BAS", "OS")
EDITORS = ("line", "full")  # the line editor, or the full-screen one (step 6c)
KEY_NAMES = tuple("F%d" % n for n in range(1, 13))


class Action:
    """One of KoraCLI's own keys, which can be put on any F-key."""

    def __init__(self, name, label, modes):
        self.name = name
        self._label = label
        self.modes = modes  # the modes it works (and shows) in

    def label(self, mode, dialect):
        if self.name == "OS" and mode == "OS":
            return "Back"
        if self.name == "BAS" and mode == "BAS":
            return "Classic" if dialect == "BBC" else "BBC"
        return self._label

    def __repr__(self):
        return "config." + self.name


ALL = MODES
LANGUAGES = ("PY", "BAS")

HELP = Action("HELP", "Help", ALL)
OS = Action("OS", "OS", ALL)          # OS mode, and back to the language
PY = Action("PY", "PY", ALL)          # Python mode
BAS = Action("BAS", "BAS", ALL)       # BASIC mode; in it, the other dialect
RUN = Action("RUN", "Run", LANGUAGES)
SAVE = Action("SAVE", "Save", LANGUAGES)
LOAD = Action("LOAD", "Load", LANGUAGES)
LIST = Action("LIST", "List", LANGUAGES)
ACTIONS = (HELP, OS, PY, BAS, RUN, SAVE, LOAD, LIST)

DEFAULT_KEYS = {"F1": HELP, "F2": OS, "F3": PY, "F4": BAS, "F5": RUN, "F6": SAVE,
                "F7": LOAD, "F8": LIST}
DEFAULTS = {"dialect": "Classic", "mode": "PY", "editor": "line", "ready": "READY.",
            "font": None, "display": None, "compile_basic": True}
SETTINGS = ("dialect", "mode", "editor", "ready", "font", "display", "compile_basic")

dialect = mode = editor = ready = font = display = compile_basic = None
keys = {}


def reset():
    """Every setting back to its default."""
    g = globals()
    for name in SETTINGS:
        g[name] = DEFAULTS[name]
    keys.clear()
    for name in KEY_NAMES:
        keys[name] = DEFAULT_KEYS.get(name)


reset()


def _either(values):
    """'a', 'b' or 'c'."""
    names = [repr(v) for v in values]
    return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " or " + names[-1]


def _key_problem(value):
    if value is None or isinstance(value, Action):
        return None
    if not isinstance(value, tuple) or len(value) != 2 or not isinstance(value[0], str):
        return "not None, a config action or (label, text or function)"
    if not isinstance(value[1], str) and not callable(value[1]):
        return "its second item is neither text nor a function"
    return None


def check():
    """The settings' problems, as messages; each bad one goes back to its
    default."""
    g = globals()
    problems = []

    def bad(name, why):
        problems.append("config.%s: %s, so %r" % (name, why, DEFAULTS[name]))
        g[name] = DEFAULTS[name]

    if dialect not in DIALECTS:
        bad("dialect", "not " + _either(DIALECTS))
    if mode not in MODES:
        bad("mode", "not " + _either(MODES))
    if editor not in EDITORS:
        bad("editor", "not " + _either(EDITORS))
    if not isinstance(ready, str):
        bad("ready", "not a str")
    if compile_basic is not True and compile_basic is not False:
        bad("compile_basic", "not True or False")
    for name in ("font", "display"):
        value = g[name]
        if value is not None and (not isinstance(value, str) or not value.strip()):
            bad(name, "not None or a str")
    if not isinstance(keys, dict):
        problems.append("config.keys: not a dict, so the default keys")
        g["keys"] = dict((name, DEFAULT_KEYS.get(name)) for name in KEY_NAMES)
        return problems
    for name in KEY_NAMES:
        why = _key_problem(keys.get(name))
        if why:
            problems.append("config.keys[%r]: %s, so %r" % (name, why, DEFAULT_KEYS.get(name)))
            keys[name] = DEFAULT_KEYS.get(name)
        elif name not in keys:
            keys[name] = None
    for name in sorted(str(k) for k in keys if k not in KEY_NAMES):
        problems.append("config.keys[%r]: no such key (F1 to F12)" % (name,))
    for name in [k for k in keys if k not in KEY_NAMES]:
        del keys[name]
    return problems


def key(name, mode_):
    """What F-key `name` does in `mode_`: an Action, (label, text or
    function), or None when it does nothing there."""
    value = keys.get(name)
    if isinstance(value, Action) and mode_ not in value.modes:
        return None
    return value


def bar(mode_, dialect_):
    """The F-keys as the bottom bar lists them in `mode_`: the ones that do
    something there."""
    shown = []
    for name in KEY_NAMES:
        value = key(name, mode_)
        if value is None:
            continue
        label = value.label(mode_, dialect_) if isinstance(value, Action) else value[0]
        shown.append("%s %s" % (name, label))
    return "  ".join(shown)


def snapshot():
    """The settings as they are, to see later whether a command changed
    them."""
    return (tuple(globals()[name] for name in SETTINGS),
            tuple(keys.get(name) for name in KEY_NAMES))


def saved():
    """s:config.py's text for the settings as they are: the ones not at
    their default. (Keys that call a function are left out: a function
    has no text; set those in the startup file.) Also returns the keys
    left out."""
    lines = ["# KoraCLI's settings, written by config.save() (docs/koracli.md).",
             "# KoraCLI reads this file, then s:startup.py, at every start."]
    g = globals()
    for name in SETTINGS:
        if g[name] != DEFAULTS[name]:
            lines.append("config.%s = %r" % (name, g[name]))
    skipped = []
    for name in KEY_NAMES:
        value = keys.get(name)
        if value is DEFAULT_KEYS.get(name):
            continue
        if isinstance(value, tuple) and not isinstance(value[1], str):
            skipped.append(name)
            continue
        lines.append("config.keys[%r] = %r" % (name, value))
    return "\n".join(lines) + "\n", skipped


def save(path=S_CONFIG):
    """Write the settings to `path` (s:config.py), read at every start, and
    sync the volumes, so they are on the disk before anything else happens.
    The volume has to be writable: an SD card is not, in a normal build."""
    text, skipped = saved()
    try:
        with open(path, "w") as f:
            f.write(text)
    except OSError:
        raise OSError("config.save: cannot write %s (a read-only volume?)" % path)
    sync = getattr(os, "sync", None)  # KoraOS's: the unix port may have none
    if sync is not None:
        try:
            sync()
        except OSError:
            raise OSError("config.save: %s written, but the volume did not sync" % path)
    for name in skipped:
        print("config.save: %s calls a function, which is not saved: set it in %s"
              % (name, S_STARTUP))


def _source(path):
    """A file's text, or None if there is none."""
    try:
        with open(path) as f:
            return f.read()
    except OSError:
        return None


def load(path=S_CONFIG):
    """Run the settings file, if there is one: `config` is all it sees.
    Whether there was one; its exceptions go to the caller."""
    import sys

    text = _source(path)
    if text is None:
        return False
    exec(compile(text, path, "exec"), {"config": sys.modules[__name__]})
    return True


def startup(ns, path=S_STARTUP):
    """Run the startup file, if there is one, in KoraCLI's namespace `ns`.
    Whether there was one; its exceptions go to the caller."""
    text = _source(path)
    if text is None:
        return False
    exec(compile(text, path, "exec"), ns)
    return True
