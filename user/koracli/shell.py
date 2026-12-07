# SPDX-License-Identifier: GPL-3.0-or-later
#
# KoraCLI's shell loop: the bars, the editor on key events, the mode keys
# (F3 Python, F4 BASIC, F2 OS mode and back; F4 in BASIC mode switches
# dialect), and the blocks run. Python runs in a namespace of its own,
# which BASIC's interpreters (classic.py and bbc.py, each loaded when first
# used) share their variables with; all have ESC as a break
# (KeyboardInterrupt).
# The console stays in key-event mode, and input() reads the keys as bytes.
# The canvas (sys:python/canvas.py) comes to front when a command draws on
# it and stays there after it, until a key brings KoraCLI back. Ctrl+C, at
# the prompt or in a command, also quiets the sound (sys:python/synth.py),
# as Escape did on the BBC Micro.
# The configuration (config.py) is read at start, from s:config.py and the
# startup file s:startup.py; it gives the mode and the dialect KoraCLI starts
# in, the editor's style, the function keys, Classic BASIC's prompt, the font
# and the screen's size, and is looked at again after each command. In the
# full-screen style (config.editor = "full"), Enter on a line elsewhere on
# the screen stores a program line where it stands, or enters the line again
# at the prompt.

import sys

import canvas
import kora
import synth

import bang
import commands
import config
import dispatch
import editor
import keys

# Classic BASIC's prompt is READY., printed after each command: the line
# typed has none. BBC BASIC's is >, before the line.
PROMPTS = {"PY": (">>> ", "... "), "BAS": ("", ""), "BBC": (">", ">"), "OS": ("$ ", "$ ")}
DIALECTS = {"Classic": "classic", "BBC": "bbc"}  # the dialect's module
MACHINE_NAMES = ("peek", "peek16", "peek32", "peek64", "poke", "poke16", "poke32", "poke64",
                 "call", "pin", "IN", "OUT", "UP", "DOWN")
CANVAS_NAMES = ("mode", "cls", "colour", "color", "plot", "point", "line", "rect", "circle",
                "ellipse", "fill", "text", "set_palette", "palette", "show", "autoshow", "mouse")
SOUND_NAMES = ("sound", "rest", "quiet")

HELP = """KoraCLI: Python at the prompt.
  Enter runs a line; a block (def, for, if...) runs at the second blank line,
  or at once with Ctrl+Enter. PgUp and PgDn bring back earlier blocks.
  ESC or Ctrl+C stops running code; Ctrl+C stops a program.
  Ctrl+D on an empty prompt ends KoraCLI.
  !cmd args runs a program, name = !cmd args keeps its output (a str with
  .status, .lines, .stderr); {expr} puts a Python value in; < > >> redirect;
  & runs it in the background, @N on core N. kora.run() and kora.capture()
  do the same in code.
  F3 switches to Python (PY), F4 to BASIC (BAS); F2 to OS commands (OS)
  and back to the language you were in. In BASIC mode, F4 switches between
  Classic BASIC and BBC BASIC (BBC) while no program is in memory; LOAD of
  a file saved in the other dialect asks to switch. In BBC BASIC, *cmd runs
  an OS command (*CAT lists files, *DIR changes directory).
  A line starting with a number is a BASIC program line, in every mode but
  OS; RUN runs the program, LIST lists it, NEW clears it, ESC stops it and
  CONT goes on. % runs a line of the other language: %RUN in Python mode,
  %print(x) in BASIC mode. Python and BASIC share variables: msg$ is
  Python's msg, and SYS "name", args calls a Python function.
  SAVE "name" and LOAD "name" keep programs in name.BAS; RENUM renumbers,
  AUTO types the line numbers (Enter on a number alone or Ctrl+C ends it).
  F5 runs the program, F8 lists it; F6 and F7 type SAVE " and LOAD ".
  peek(a) and poke(a, v) read and write memory (peek16 to peek64 and
  poke16 to poke64 too), call(a, ...) runs machine code; kora.machine is
  the board and its memory map. Classic BASIC has PEEK(a), POKE a, v,
  WAIT a, mask, USR(a, ...) and SYS a, ...; BBC BASIC ?a, !a, |a, $a,
  DIM P% n, CALL a and USR a (type a space before a line starting with !).
  pin(n) reads a GPIO pin, pin(n, 1) drives it, pin(n, OUT) and
  pin(n, IN, UP) set it up; in BASIC, PIN(n), PIN n = 1, PIN n OUT and
  PIN n IN UP.
  Graphics: mode() opens a 320x200 canvas (mode(w, h) another size),
  colour(c), plot(x, y), line(x1, y1, x2, y2), rect(x, y, w, h),
  circle(x, y, r), ellipse(x, y, rx, ry) (fill=True fills them), fill(x, y)
  floods, text(s, x, y), point(x, y) reads, cls() clears, set_palette(i,
  r, g, b) and palette(i) change and read the 256 colours (VGA's at first).
  Classic BASIC has GW-BASIC's SCREEN 13, PSET (x, y), LINE (x1, y1)-
  (x2, y2), CIRCLE (x, y), r, PAINT (x, y), DRAW "...", COLOR, PALETTE and
  POINT(x, y). BBC BASIC has BASIC V's MODE 1, GCOL c, MOVE x, y,
  DRAW x, y, PLOT k, x, y, CIRCLE x, y, r, RECTANGLE, ELLIPSE, FILL,
  ORIGIN, CLG, COLOUR, VDU and POINT(x, y), in units from the bottom left
  (1280 across). The canvas stays in front after a command until a key;
  Meta+M switches.
  Sound: sound(440) plays a note (sound(hz, seconds, volume=0..15,
  voice=0..3, wave="noise") the rest), rest(seconds) waits on a voice,
  quiet() or Ctrl+C silences every voice; notes play on while you type.
  Classic BASIC has SOUND hz, ticks (18.2 a second) and BEEP; BBC BASIC
  SOUND channel, -15..0, pitch (53 middle C), twentieths, and ADVAL(-6).
  config.editor = "full" is the full-screen editor, as on a C64: Up and
  Down go anywhere on the screen, a line there can be changed, and Enter on
  it enters it again (a program line is stored where it stands).
  Settings: config.mode and config.dialect (where KoraCLI starts),
  config.keys["F9"] = ("Dir", "!ls\n") (F1 to F12), config.ready, config.font,
  config.display; config.save() keeps them in s:config.py. s:startup.py
  runs at every start, in this namespace."""


def write(s):
    print(s, end="")


def shown(state):
    """The mode as the bar shows it: BBC for BASIC mode in BBC BASIC."""
    mode = state["mode"]
    return "BBC" if mode == "BAS" and state["dialect"] == "BBC" else mode


def bars(state):
    kora.bar(kora.TOP, " KoraCLI")
    keys_ = config.bar(state["mode"], state["dialect"])
    kora.bar(kora.BOTTOM, " %s | %s" % (shown(state), keys_))


def prompts(ed, state, start=True, text=""):
    mode = state["mode"]
    prompt, more = PROMPTS[shown(state)]
    # Only Python has blocks: in BASIC and OS mode every line runs at Enter.
    routed = dispatch.routed if mode == "PY" else (lambda line: True)
    if start:
        ed.start(prompt, more, routed, text)
    else:
        ed.set_prompts(prompt, more, routed)


def run_python(text, ns):
    # The console stays in EVENTS mode: input() gets the keys as bytes (the
    # HAL's), and keys typed ahead wait for the editor.
    kora.esc_break(True)
    try:
        exec(dispatch.compile_block(text), ns)
    except KeyboardInterrupt:
        print("KeyboardInterrupt")
        quiet_sound()
    except SystemExit:
        raise
    except BaseException as e:
        sys.print_exception(e)
    finally:
        kora.esc_break(False)


def run_os(text):
    """An OS mode line: a command, without {expr}, its end reported as the
    shell before reported it; a volume or assign name alone changes there."""
    try:
        c = bang.os_line(text)
    except bang.CommandError as e:
        print("koracli: %s" % e)
        return
    words = [tuple(w) for w in c["words"]]
    if len(words) == 1 and len(words[0][0]) > 1 and words[0][0].endswith(":") and \
            c["stdin"] is None and c["stdout"] is None and not c["background"] and \
            c["core"] is None:
        kora.run("cd", words[0][0])
        return
    kora._bang(False, words, stdin=tuple(c["stdin"]) if c["stdin"] else None,
               stdout=tuple(c["stdout"]) if c["stdout"] else None, append=c["append"],
               background=c["background"], core=c["core"], report=True)


def basic(state, dialect=None):
    """The dialect's interpreter (the one in use by default), made when it
    is first used."""
    dialect = dialect or state["dialect"]
    b = state["basics"].get(dialect)
    if b is None:
        module = __import__(DIALECTS[dialect])

        def readline():
            try:
                return input()
            except EOFError:
                return ""

        def getkey():
            k = kora.key(False)
            return "" if k is None else module.key_char(k[0], k[1])

        def command(name, args):
            """SYS's OS commands and wrappers; False if there is none."""
            try:
                kora.run(name, *args)
            except OSError:
                return False
            return True

        # BASIC's variables are Python's too: the namespace Python runs in.
        b = module.Interpreter(write, readline, getkey, state["width"], state["ns"], command)
        b.oscli = oscli  # BBC BASIC's star commands and OSCLI
        state["basics"][dialect] = b
    return b


def oscli(line):
    """A star command: an OS mode line, ESC the program's meanwhile."""
    kora.esc_break(False)
    try:
        run_os(line)
    finally:
        kora.esc_break(True)


def load_other(state, e):
    """LOAD or CHAIN of a file in the other dialect: switch, if the answer
    is yes, clearing the program in memory, and load it there (spec §6.3)."""
    other = "BBC BASIC" if e.dialect == "BBC" else "Classic BASIC"
    try:
        answer = input("Switch to %s? (y/N) " % other)
    except EOFError:
        answer = ""
    if answer.strip().lower() not in ("y", "yes"):
        return
    current(state).execute("NEW")
    state["dialect"] = e.dialect
    bars(state)
    b = basic(state)
    b.load_typed(e.name)
    if e.run and b.program.lines:
        run_basic("RUN", state)  # CHAIN: with ESC as its break


def current(state):
    """The interpreter in use, if BASIC has been used."""
    return state["basics"].get(state["dialect"])


def run_basic(text, state):
    import basic as runtime  # loaded with the dialect already

    b = basic(state)
    kora.esc_break(True)
    try:
        b.execute(text)
    except runtime.OtherDialect as e:
        kora.esc_break(False)
        load_other(state, e)
    except KeyboardInterrupt:
        b.out.newline_if_needed()
        b.report_break(None, "BREAK")
        quiet_sound()
    except Exception as e:  # a mistake in the interpreter, not the program
        sys.print_exception(e)
    finally:
        kora.esc_break(False)


def stop_auto(state):
    b = current(state)
    if b is not None:
        b.auto = None


def ready(state):
    """After a command in BASIC mode: Classic BASIC says READY.; BBC BASIC's
    prompt starts a line of its own."""
    if state["dialect"] == "BBC":
        b = current(state)
        if b is not None:
            b.out.newline_if_needed()
    else:
        print(config.ready)


def switch_dialect(ed, state):
    """F4 in BASIC mode: the other dialect, while no program is in memory."""
    b = current(state)
    other = "Classic" if state["dialect"] == "BBC" else "BBC"
    ed.cancel(mark=False)
    if b is not None and b.program.lines:
        print("koracli: a program is in memory: NEW or SAVE it first, to switch to %s BASIC"
              % other)
        return
    state["dialect"] = other
    bars(state)
    print("%s BASIC" % other)
    if other == "Classic":
        print(config.ready)


def run(text, mode, ns, state):
    kind, rest = dispatch.classify(text, mode)
    if kind != dispatch.PROGRAM_LINE:
        stop_auto(state)  # AUTO numbers program lines: another line ends it
    if kind == dispatch.PROGRAM_LINE:
        basic(state).enter(rest)
    elif mode == "OS":
        if text.strip():
            kora.esc_break(False)
            run_os(text)
    elif kind == dispatch.BASIC:
        if rest.strip():
            run_basic(rest, state)
        if mode == "BAS" and text.strip():
            ready(state)
    elif text.strip():
        # Python (a ! line too), its ! lines made calls of kora's (bang.py).
        code = text if kind == dispatch.OS_COMMAND or mode == "PY" else rest
        try:
            code = bang.translate(code)
        except bang.CommandError as e:
            print("koracli: %s" % e)
            return
        run_python(code, ns)
        if mode == "BAS":
            ready(state)


def report_jobs():
    """Background jobs that ended, as the shell before reported them."""
    for pid, code in kora.reap():
        print("[%d] done, exit %d" % (pid, code))


def read_action(ed, state):
    """One round at the prompt: the jobs that ended, a prompt, keys until
    there is something to do (the mode keys switch mode on the way)."""
    report_jobs()
    b = current(state)
    auto = b.auto_text() if b is not None and state["mode"] != "OS" else None
    text, state["typed"] = state.get("typed", ""), ""
    prompts(ed, state, text=text or auto or "")
    while True:
        action = ed.feed(*kora.key())
        if action is None:
            continue
        if action[0] == "screen":
            action = screen_line(ed, state, action[1])
            if action is None:
                continue
        if action[0] != "key":
            return action
        # A function key: what the configuration has on it (config.keys).
        what = config.key(action[1], state["mode"])
        if what is None:
            continue
        if isinstance(what, tuple):
            if isinstance(what[1], str):
                action = type_key_text(ed, what[1])
                if action is not None:
                    return action
                continue
            # A function: called as a command is run, the line typed kept.
            state["typed"] = ed.text()
            ed.cancel(mark=False)
            return ("call", what[1])
        name = what.name
        if name in ("RUN", "SAVE", "LOAD", "LIST"):
            # The program's keys type their command at the cursor (with % in
            # Python mode), as GW-BASIC's do; Run and List press Enter too.
            text = "%" if state["mode"] == "PY" and ed.at_start() else ""
            if name == "RUN":
                ed.type_text(text + "RUN")
                return ed.submit()
            if name == "LIST":
                ed.type_text(text + "LIST")
                return ed.submit()
            if name == "SAVE":
                file = b.file if b is not None else None
                ed.type_text(text + ('SAVE "%s"' % file if file else 'SAVE "'))
            else:
                ed.type_text(text + 'LOAD "')
            continue
        if name == "BAS" and state["mode"] == "BAS":
            switch_dialect(ed, state)
            return ("help",)  # a new prompt, in the dialect now in use
        if name != "HELP":
            mode, state["language"] = dispatch.switch(state["mode"], state["language"], name)
            if mode == state["mode"]:
                continue  # F3 in Python mode
            state["mode"] = mode
            bars(state)
            if mode == "BAS" and state["dialect"] == "Classic" and not ed.text():
                # On an empty line, BASIC says it is ready, as a C64 does.
                ed.redraw()  # the cursor at the prompt (it may be elsewhere)
                write("\r\x1b[K%s\n" % config.ready)
                prompts(ed, state)
            else:
                prompts(ed, state, start=False)
            continue
        ed.cancel(mark=False)
        print(HELP)
        return ("help",)


def screen_line(ed, state, text):
    """Enter on a line elsewhere on the screen (the full-screen editor): a
    program line is stored where it stands and the cursor goes on to the
    next row, as on a C64 (None); anything else is entered again at the
    prompt (the editor's "run")."""
    number = text.lstrip()  # BBC BASIC's LIST puts spaces before the numbers
    if state["mode"] != "OS" and number[:1].isdigit() and "\n" not in text:
        stop_auto(state)
        try:
            basic(state).enter(number)
        except Exception as e:
            sys.print_exception(e)
        ed.next_row()
        return None
    return ed.reenter(text)


def type_key_text(ed, text):
    """A function key's text typed at the cursor, each newline in it an
    Enter: what the editor does then, or None to go on."""
    parts = text.split("\n")
    for i, part in enumerate(parts):
        if part:
            ed.type_text(part)
        if i < len(parts) - 1:
            action = ed.feed("\r", keys.ENTER, 0)
            if action is not None:
                return action  # the rest of the text is dropped
    return None


def call_key(fn):
    """A function on a function key, run as a command at the prompt is:
    ESC stops it, its value (unless None) and its exceptions are shown."""
    kora.esc_break(True)
    try:
        value = fn()
        if value is not None:
            print(repr(value))
    except KeyboardInterrupt:
        print("KeyboardInterrupt")
        quiet_sound()
    except SystemExit:
        raise
    except BaseException as e:
        sys.print_exception(e)
    finally:
        kora.esc_break(False)


def drop_line(ed):
    """Ctrl+C at the prompt: the line is dropped (^C), even if another Ctrl+C
    comes meanwhile, and the sound quieted."""
    while True:
        try:
            ed.cancel()
            break
        except KeyboardInterrupt:
            pass
    quiet_sound()


def quiet_sound():
    """Every voice silenced (Ctrl+C), even if another Ctrl+C comes."""
    for _ in range(3):
        try:
            synth.quiet()
            return
        except KeyboardInterrupt:
            pass
        except Exception as e:
            sys.print_exception(e)
            return


def follow_width(ed, state):
    """The console's width again, after a command: `display WxH` or a
    font may have changed it. The editor and BASIC wrap at it; the
    full-screen editor goes down to its last row."""
    size = kora.size()
    if not size:
        return
    ed.rows = max(size[1], 2)
    if size[0] == state["width"]:
        return
    width = size[0]
    state["width"] = width
    ed.width = max(width, 8)
    for b in state["basics"].values():
        b.out.width = max(width, 8)


def start_files(ns):
    """s:config.py, then the startup file s:startup.py: an exception, ESC
    or exit() stops only the file; the settings' problems are reported."""
    for path, run_file in ((config.S_CONFIG, config.load),
                           (config.S_STARTUP, lambda: config.startup(ns))):
        kora.esc_break(True)
        try:
            run_file()
        except KeyboardInterrupt:
            print("koracli: %s stopped" % path)
        except SystemExit:
            print("koracli: %s ended" % path)
        except BaseException as e:
            print("koracli: %s failed:" % path)
            sys.print_exception(e)
        finally:
            kora.esc_break(False)


def follow_config(ed, state):
    """The configuration as it is now: bad settings reported (and back to
    their default), a new font or screen size put to use, the bars drawn
    again if the keys changed; then the console's width followed."""
    for problem in config.check():
        print("koracli: %s" % problem)
    for name in ("font", "display"):
        value = getattr(config, name)
        if value != state[name]:
            state[name] = value
            if value is not None:
                kora.run(name, value)  # the font and display tools
    ed.full = config.editor == "full"
    snapshot = config.snapshot()
    if snapshot != state["config"]:
        state["config"] = snapshot
        bars(state)
    follow_width(ed, state)


def main():
    size = kora.size()
    width = size[0] if size else 80
    ns = {"__name__": "__main__", "kora": kora}
    # Memory, machine code (step 4b) and GPIO (4e) at the prompt without `kora.`.
    for name in MACHINE_NAMES:
        if hasattr(kora, name):
            ns[name] = getattr(kora, name)
    # Graphics (step 5d), and the canvas module for the rest.
    ns["canvas"] = canvas
    for name in CANVAS_NAMES:
        ns[name] = getattr(canvas, name)
    # Sound (step 5h), and the synth module for the rest.
    ns["synth"] = synth
    for name in SOUND_NAMES:
        ns[name] = getattr(synth, name)
    ns["config"] = config  # the settings (step 6a)
    ed = editor.Editor(write, width, screen=kora, rows=size[1] if size else 25)
    commands.register()
    try:
        version = " " + ".".join(str(n) for n in sys.implementation.version[:3])
    except AttributeError:
        version = ""
    print("KoraCLI on MicroPython%s. F1 for help." % version)
    kora.mode(kora.EVENTS)
    start_files(ns)
    for problem in config.check():
        print("koracli: %s" % problem)
    # The mode and the dialect KoraCLI starts in; F2 from OS mode goes to
    # Python.
    language = config.mode if config.mode != "OS" else "PY"
    state = {"mode": config.mode, "language": language, "dialect": config.dialect,
             "basics": {}, "width": width, "ns": ns, "font": None, "display": None,
             "config": None}
    try:
        follow_config(ed, state)  # the font, the screen's size and the bars
    except Exception as e:
        sys.print_exception(e)
        bars(state)
    if state["mode"] == "BAS" and state["dialect"] == "Classic":
        print(config.ready)
    try:
        while True:
            # A Ctrl+C may come at any moment, also while the editor works on
            # a key or a first Ctrl+C is being handled: anywhere in a round
            # it drops the line and starts a new one.
            try:
                action = read_action(ed, state)
            except KeyboardInterrupt:
                drop_line(ed)
                stop_auto(state)
                continue
            if action[0] == "eof":
                print("bye")
                return
            if action[0] in ("run", "call"):
                try:
                    canvas.running()
                    if action[0] == "run":
                        run(action[1], state["mode"], ns, state)
                    else:
                        call_key(action[1])  # a function on a function key
                except KeyboardInterrupt:  # a break that came late
                    try:
                        print("KeyboardInterrupt")
                    except KeyboardInterrupt:
                        pass
                    quiet_sound()
                except Exception as e:  # the canvas's screen, say
                    sys.print_exception(e)
                try:
                    follow_config(ed, state)
                except KeyboardInterrupt:
                    pass
                except Exception as e:
                    sys.print_exception(e)
                try:
                    canvas.at_prompt()  # a key on the canvas brings KoraCLI back
                except KeyboardInterrupt:
                    pass
                except Exception as e:
                    sys.print_exception(e)
    finally:
        kora.mode(kora.COOKED)
        kora.bar(kora.TOP, None)
        kora.bar(kora.BOTTOM, None)
