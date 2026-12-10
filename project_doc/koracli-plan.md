# KoraCLI plan

Status: **phases 0 and 1 done**: KoraCLI is the shell KoraOS starts in, with Python and OS modes; phase 2 (Classic BASIC) is next. Phases 0 and 1 are broken into PRs
below; the later phases are listed and get their PRs when they come up. The
plan was agreed in a discussion on 2026-11-24.

- What KoraCLI is: `koracli-spec.md` (revised in place as points settle).
- What users see: `docs/koracli.md`, the user reference, written ahead of the
  code.
- Feature status for the website: the `koracli` category of `features.yaml`.

Code references were read from the working tree on 2026-11-24 (`main` at
`9d5a27e`). Check them before relying on them.

## Today

What KoraCLI builds on:

- **The console on a screen** (`user/libscreen/console.c`): serves its
  programs' packets, with cooked and raw modes (`CON_MODE`), fonts
  (`CON_FONT`, both in `user/libc/includes/_libc/console.h`), scrollback on
  Shift+PgUp and Shift+PgDn, and the mouse wheel.
- **The shell's two-process pattern** (`console_run`): the shell opens a
  console and runs itself as that console's program. KoraCLI does the same
  with MicroPython as the program.
- **Keys to bytes** (`user/libconsole/keys.c`), built into the kernel too.
  It has no F-keys yet, and ignores Alt and Meta.
- **Line editing** (`user/libconsole/edit.c`): one line, used by the
  console's cooked mode. KoraCLI's editor is new code in Python; `edit.c`
  stays for cooked mode.
- **What the shell does today** (`user/shell.c`), which KoraCLI must keep:
  programs from `c:`, quoting, `&`, `@N`, `<`, `>`, `>>`, and the built-ins
  `cd`, `pwd`, `volumes`, `sync`, `assign`, `kill`, `help` and `exit`.
- **init** runs `screens shell` and starts it again when it ends.
- **The libc** is a complete ISO C library. What MicroPython needs on top of
  it is `libc-plan.md`'s "Before MicroPython", steps 19 to 21:

| # | Theme | Status (2026-11-24) |
|---|---|---|
| 19 | `<assert.h>`, `<inttypes.h>` | merged (#116) |
| 20 | Stack size declared at link time; `thread_new` takes a size | merged (#119) |
| 21 | A break a program can catch: opt-in, a second break ends it anyway | done (#120) |

Step 0a needs 19 and 20; step 0b needs 21.

## Decisions (2026-11-24)

- **Two processes.** A console task in C owns KoraCLI's screen: the text
  grid, the scrollback, the bars and the console port its programs write to.
  The MicroPython interpreter is an ordinary console program on that port,
  and holds the namespace, the dispatcher, BASIC and the editor. The screen
  stays responsive while Python runs, and the interpreter could run in any
  console (`newcon`, a later GUI's window).
  *Rejected:* one process with the console in a second thread, which needs a
  lock on the grid from day one and ties the interpreter to its screen.
- **The bars are console chrome**, drawn outside the text grid and set with a
  packet, so programs' output cannot overwrite them.
- **The editor is written in Python**, next to the dispatcher, so it can be
  read and changed. If it fails, the interpreter falls back to MicroPython's
  own line editor (C, `shared/readline`). Parts can move to C if they are too
  slow; a key every 100 ms or more leaves a wide margin.
- **Keys reach the editor as events**: a key-event mode of the console, next
  to cooked and raw, delivers each key's code, modifiers and character. ESC,
  the F-keys and Alt are unambiguous, with no escape sequences to parse.
  While code runs, the interpreter switches the console's "ESC means break"
  setting on.
- **Graphics start on a canvas screen of their own**, drawn by a native C
  module behind a Python interface. A program asks for a graphics surface,
  not a screen, so the later graphics layer over the console (composited,
  possibly on the GPU) changes no program.
- **MicroPython is vendored as a pinned subset** in `third_party/micropython`,
  as Circle and Spleen are (`PROVENANCE.md`, upstream files unchanged, local
  patches listed). The subset is `py/`, `shared/readline`, `shared/runtime`,
  the parts of `extmod/` used, and the unix port (minimal variant) for host
  tests. Pin the newest release when 0a starts and recheck steps 19 to 21
  against it (they were checked against v1.24.1).
  *Rejected:* a git submodule (the whole repository and its nested
  submodules, and a fork anyway for patches); fetching at build time.
- **The port lives in our tree**, `user/micropython/` (GPL-3.0-or-later):
  `mpconfigport.h`, the HAL, `main.c`, the `kora` module and the shims for
  `<unistd.h>` and `<alloca.h>`. It is built from CMake with the CMake files
  MicroPython ships for its rp2 and esp32 ports. MicroPython is MIT, which is
  compatible; CREDITS gets an entry.
- **Python code is tested on the host** with the unix port built from the
  same pinned tree, not with CPython, so MicroPython's differences show.
- **Documentation goes with the code**: every KoraCLI PR updates
  `docs/koracli.md` (each section's status, and the differences between modes
  and dialects), `features.yaml` and this plan.

## Phases

From the spec's §17, with the PRs of phases 0 and 1:

| Phase | Scope | PRs |
|---|---|---|
| 0 | MicroPython on KoraOS | 0a, 0b |
| 1 | The console's new parts; KoraCLI with Python mode | 1a, 1b |
| 1b | OS commands and OS mode; the shell replaced | 1c, 1d |
| 2 | Classic BASIC | 2a, 2b, 2c |
| 3 | BBC BASIC | 3a to 3e (done) |
| 4 | Machine access: PEEK/POKE, indirection, `SYS`, GPIO | 4a to 4e (done) |
| 5 | The display's resolution; graphics and sound on a canvas screen | 5a to 5j (done) |
| 6 | Startup file and configuration, full-screen editor, help | 6a to 6d (done) |
| 7 | Job objects, `jobs`, `fg`, background output above the prompt | 7a to 7c (done) |
| 8 | Rich wrapper objects, pipes in OS mode, F1 help panel, BASIC transpiler | 8a to 8e |

## Steps (one PR each)

- [x] **0a. MicroPython runs.** (#121) Vendor the subset with `PROVENANCE.md` and a
  CREDITS entry. Minimal port in `user/micropython`; the build generates the
  qstr headers (Python 3 is already a build dependency). A `micropython`
  program in `c:` with a REPL on its console, raw mode, using MicroPython's
  own line editor. Its main thread's stack is declared at link time (step
  20). CI builds the unix port.
  Tests: a smoke step types `print(1+1)` into `micropython` and reads `2`; a
  host test runs a trivial script on the unix port.
  *Built:* v1.29.0, the newest release (steps 19 to 21 hold for it: its
  core still includes `<unistd.h>` for `ssize_t` only, now in seven files).
  The core builds with CMake from `py/py.cmake`'s sources, and the headers
  are generated by `cmake/micropython.cmake` following `py/mkrules.cmake`,
  with the version from the tag. The host interpreter is the unix port with
  KoraOS's language (`user/micropython/unix/koraos`), and the shell sets its
  console back to cooked before each prompt, since a program killed in raw
  mode (Ctrl+C on `micropython`, until 0b) leaves it raw.
- [x] **0b. The port's essentials.** (#122) The GC heap (taken from `malloc` at
  start, size *proposed* 4 MB), the stack limit from the declared size,
  `KeyboardInterrupt` from a break (step 21), `os` over volumes and assigns
  (`listdir`, `stat`, `mkdir`, `remove`, `rename`, `getcwd`, `chdir`), files
  through the libc's stdio, `time` (`ticks_ms`, `sleep`), `sys.path` on the
  userfs, and a `kora` module with what needs no new design yet (uptime,
  volumes, assigns). Running a `.py` file: `micropython script.py`.
  Tests: smoke steps run a script from the userfs that lists a directory and
  writes a file (writable runs only), and Ctrl+C interrupts a loop with
  `KeyboardInterrupt`.
  *Built:* the heap **grows** (the user's choice, 2026-11-24): it starts at
  256 KB and MicroPython adds areas as allocations need them, doubling the
  total, each at most half the free memory, and frees areas left empty
  (`MICROPY_GC_SPLIT_HEAP_AUTO`). The break is polled by the VM at most
  every 10 ms (the counter is read in user mode, the signal syscall only
  then), and console reads go as the port's own packets so that waiting for
  a key and for the break is one `sig_wait`: Ctrl+C at the prompt is a new
  line, and no break is left pending there. `os` and files are the port's
  own over libk and the libc (no VFS); `time` is extmod's. `sys.path` is the
  script's directory, then `sys:python` (*proposed*). Also: line numbers in
  tracebacks, exit codes as CPython's (130 for Ctrl+C), and the smoke test's
  Python probes shipped in `sys:tests`.
- [x] **1a. The console's new parts.** (#123) In `user/libconsole` and
  `user/libscreen`, with libk wrappers:
  - F1 to F12 in `keys.c`, as xterm sends them, for every console;
  - the key-event mode (a new `CON_MODE` value), with Shift+PgUp and
    Shift+PgDn still kept by the console;
  - a `CON_BAR` packet: a top and a bottom bar drawn outside the grid, which
    loses a row for each;
  - the "ESC means break" setting: ESC sends a break to the program that set
    it instead of a key.

  `keys.c` is built into the kernel too; the user chose to have it merged
  on green CI all the same (2026-11-24).
  Tests: host tests for the F-key sequences (next to `tests/host/edit_test.c`)
  and the bars' layout; a small probe program in a `newcon` console prints
  the events it gets, driven by `q.key`.
  *Built:* F-keys are xterm's sequences whatever the modifiers (the event
  mode tells them apart). An event is a `struct con_key_event` (character,
  key, modifiers; key presses only, a modifier alone is none), and a read
  gets whole events; `console_events()` reads stdin's handler directly, not
  through stdio. Ctrl+C stays the console's break in event mode. A bar is a
  one-row terminal of its own in reverse video, cut at the width, kept by
  the console and drawn again when the font changes. ESC as a break goes to
  the program that asked, which must have allocated `SIG_BREAK`; it lapses
  when that program ends. `keyprobe` is the probe.
- [x] **1b. KoraCLI with Python mode.** (#124) A `koracli` program: the console task
  in C runs the interpreter as its program (`console_run`). The Python side
  lives on the userfs (location *proposed*: `sys:koracli/`): the editor
  (blocks, one blank line kept, two end the block, Ctrl+Enter, PgUp and PgDn
  block history, the C fallback), the bars (mode indicator, F-key labels),
  F2 switching between Python and OS modes (BASIC mode comes in phase 2),
  ESC as `KeyboardInterrupt` while code runs, and the dispatcher's routing at
  `>>>`: a digit stores a program line (kept, listed by nothing yet), `%`
  says BASIC is not there yet, `!` comes in 1c.
  Tests: host tests on the unix port feed key events to the editor and lines
  to the dispatcher; a smoke step starts `koracli` from the shell, types a
  two-line block and reads its output.
  *Built:* `koracli` (user/koracli.c) opens a screen and runs `micropython
  sys:koracli/main.py` on its console with `console_run`. The Python side
  is `user/koracli/*.py`, shipped to `sys:koracli` (the user's choice,
  2026-11-24): `shell.py` (the loop, bars, F1, F2, running), `editor.py`
  (pure: key events in, xterm sequences out through a `write` function,
  so it runs on the unix port), `dispatch.py`, `keys.py`. The `kora`
  module gains `key()`, `mode()`, `bar()`, `esc_break()`, `size()` and
  `repl()` (the C fallback). The console stays in key-event mode while
  code runs, so keys typed ahead stay events; the HAL turns events into
  terminal bytes (`keys.c`) for `input()`. Continuation is decided in
  Python: a compound statement goes on until two blank lines in a row, an
  open bracket or triple-quoted string until it closes; a prefixed first
  line runs at Enter. Blocks compile in `single` mode (values printed),
  falling back to `exec` for several statements.
- [x] **1c. OS commands from Python.** (#125) `kora.run` and `kora.capture` (the
  interpreter serves the child's stdout and stderr on a port of its own,
  waiting on it and on the child's end together); the captured `str`
  subclass (`.status`, `.lines`, `.stderr`); `kora.status`; resolution
  (wrapper, then `c:`, then an explicit path); `kora.cmd.register`; the
  prompt's `!` and `name = !cmd`, at `>>>` and at a statement's start inside
  blocks; arguments (quoting, `{expr}` with lists expanded, `{{ }}`);
  redirection; `&` and `@N` (keyword arguments `background`, `core`,
  `stdin`, `stdout`, `append`); Ctrl+C passed on to the foreground program.
  Tests: host tests for the argument parser and the `!` translation; smoke
  steps capture `echo` into a variable, redirect to a file and back, and run
  a job in the background.
  *Built:* the C module is `_kora` now; `kora` is `sys:python/kora.py`,
  which takes it all and adds `run`, `capture`, `status` and `cmd` in
  Python (a C module's names are fixed). `_kora.execute` spawns with
  redirection or capture ports, waits on the child's end and the break
  together (a break passed on with `sig_send`, `kill` when its main thread
  is gone), turns ESC as a break off and the console cooked for the
  child, and serves its stdout and stderr when capturing; `_kora.reap`
  collects background jobs, reported at the next prompt. `!` lines are
  translated by `sys:koracli/bang.py` into `kora._bang(...)` calls with
  each `{expr}` compiled in place (so locals work); `kora._argv` expands
  lists. OS mode lines already run as commands (no `{expr}`); its
  built-ins are 1d. Type-ahead: the console keeps queued events across
  modes and turns what was typed in cooked mode into events when the mode
  is `CON_EVENTS` again; the HAL keeps events it had read; the console
  queues 512 events; the editor writes a character typed at the line's
  end without redrawing. `fn.__name__` is on (`MICROPY_PY_FUNCTION_ATTRS`).
  Not yet: job objects (`job = !cmd &` gives the pid; phase 7).
- [x] **1d. OS mode, and KoraCLI replaces the shell.** (#126) The `$` prompt with
  every line an OS command; the old shell's built-ins as wrappers (`cd`,
  `pwd`, `volumes`, `sync`, `assign`, `kill`, `help`, `exit`); a volume or
  assign name alone changes directory. init runs `screens koracli`;
  `user/shell.c` goes, and the smoke test, `tests/README.md` and the docs
  move to KoraCLI. Background output goes straight to the screen, as before.
  Tests: the smoke steps that drove the shell now drive OS mode, unchanged
  where possible, so parity shows in the diff.
  *Built:* the built-ins are `sys:koracli/commands.py` (the name
  `builtins` is MicroPython's own module, which always wins), with the old
  shell's messages; `_kora` gains `kill` and `assign`, `kora.assigns()`
  the fixed flag. OS mode reports as the shell did: `execute(report=True)`
  prints `[pid] exited with N` or `[pid] started` (only C knows the pid),
  ended jobs `[pid] done, exit N`, Ctrl+C at the prompt `^C`; programs
  that cannot run `koracli: no such program: x` and the `@N` and argument
  count messages. A backslash escapes the next character, as in the shell.
  KoraCLI starts in Python mode; the smoke test presses F2 after each start
  (`koracli_os_mode`), and its steps are otherwise the shell's, with
  `koracli:` messages, the bars' two rows and `micropython` as the task
  that waits for input. Merged on green CI (the user's choice, 2026-11-25).

Phase 2, Classic BASIC. Decided 2026-11-26:

- **Our own interpreter**, not PyBasic's (the user's choice). PyBasic is
  GPL-3.0-or-later, so its code could be used, but it is a simplified
  dialect of its own: every name in capitals, arrays under names of their
  own, its own errors, tokens parsed again each time a line runs. Fitting it
  to the C64 and to §7's variables would rewrite most of it. It was studied,
  and no code is taken from it.
- **The C64's look, with GW-BASIC's additions** (the user's choice): BASIC
  V2's statements, `READY.`, its messages (`?SYNTAX ERROR IN 10`, `BREAK IN
  20`), numbers to 9 digits with a sign space, `?` for PRINT, GET and
  TI/TI$; plus ELSE, WHILE/WEND, `'` remarks, INKEY$, `&H`, STRING$,
  SPACE$, HEX$, INSTR, SWAP, MOD, `\` (integer division), XOR, CLS and RANDOMIZE.
- **Keywords need no spaces where only a keyword can stand:** at a
  statement's start unless the word is assigned to (`FORI=1TO10`,
  `PRINTI`), and after a value (`1TO10`). Elsewhere a word is a name, so
  names may contain or start with keywords (`TOTAL`, `FORMAT`); names
  starting with FN are function calls, and REM and DATA at a statement's
  start begin a remark or data. (A C64 finds keywords anywhere, so `SCORE`
  there holds `OR`; that would break the whole names §6.2 promises.)
- **Integers are 32 bits** (`%` variables, AND, OR, NOT), not the C64's 16,
  and CHR$ takes any Unicode code point: a modern machine's extensions.
- **A line is parsed when it first runs**, into Python closures, and kept
  until it changes: a C64 reports a line's mistakes when it runs it too, and
  the program runs at closure speed rather than the tokens'. That is a step
  towards the transpiler of phase 8.
- **BASIC loads when first used** (a program line, `%`, BASIC mode), so
  KoraCLI starts no slower.

- [x] **2a. Classic BASIC runs.** (#127) `sys:koracli/classic.py` over `basic.py`
  (what the dialects will share: the program store, errors, the output's
  column, random numbers). BASIC mode in F2's cycle (Python, BASIC, OS; 2b2 gives each mode a key) with
  `READY.` after each command, `%` between the languages, `!` in both.
  RUN, LIST, NEW, CONT, CLR; the statements and functions above; errors in
  the C64's words, by line; ESC and Ctrl+C as `BREAK IN n`, CONT going on
  unless the program changed. `_kora.key(False)` for GET and INKEY$, which
  do not wait. BASIC's variables are its own until 2b.
  Tests: type-in listings on the unix port (`koracli_basic.py`, its output
  what a C64 prints); a smoke step in BASIC mode.
- [x] **2b. Shared variables.** (#128) Python and BASIC see one namespace, with
  spec §7's rules: names keep the case first written, type suffixes map to
  Python types, numbers convert, collisions stay separate inside BASIC,
  Python's changes are seen at BASIC's next read; RUN and NEW clear only
  what BASIC defined. `SYS "name", args` calls Python.
  *Built:* every BASIC write also goes into KoraCLI's namespace, and BASIC
  remembers the object it put there; a read takes Python's value when the
  namespace holds another object (Python wrote since). Where §7 left it
  open: BASIC writes to the Python name it would read (with Python's
  `Total`, `TOTAL = 9` changes `Total`), names found by reading are looked
  for again with each command, and RUN, NEW and CLR remove only the names
  BASIC made (Python's own keep BASIC's last value). Arrays are the lists
  themselves, nested for more dimensions. FN's parameters shadow Python's
  names while the body runs. SYS calls a Python function, else an OS
  command or wrapper (`kora.run`); a Python exception there is `?PYTHON
  ERROR`, after its type and message, and an ambiguous name `?AMBIGUOUS
  NAME ERROR`. PRINT shows the items before an error, as a C64 does.
  Tests: `koracli_shared.py` on the unix port, rule by rule; the smoke
  step runs the spec's `msg$` example and reads BASIC's `N` from Python.
- [ ] **2b2. Mode keys.** F3 Python, F4 BASIC, F2 to OS mode and back to
  the language it came from (the user's proposal, 2026-11-26; spec §3.4),
  instead of F2 cycling through the three modes: a language is chosen and
  kept, OS mode visited. LIST moves to F8. `dispatch.switch` decides,
  tested on the unix port (`koracli_editor.py`); the smoke test goes
  F4, F2 (OS), F2 (back to BASIC), F3.
- [ ] **2c. Files and line tools.** `SAVE` and `LOAD` (`.BAS`, line 0's
  dialect header), `RENUM` (line 0 stays), `AUTO`, and the function keys
  in the bar (F5 Run, F6 Save, F7 Load, F8 List).
  *Built:* the header is the file's line 0 only: `LOAD` takes it away, so
  `LIST` never shows it, a program's own line 0 stays its own, and `SAVE`
  changes nothing in memory (`CONT` still works after it). A file without
  one is Classic; another dialect is `?UNKNOWN DIALECT ERROR` until phase
  3. `.BAS` is added to a name without an extension; `,8` is accepted.
  `LOAD` clears BASIC's variables when typed, and chains in a program (the
  new program runs, the variables kept), as on a C64; `SAVE` syncs the
  volume. A hand-written file's mistakes are `?FILE DATA ERROR`, the
  program kept. `RENUM` changes the numbers after GOTO, GOSUB (ON's lists),
  THEN, ELSE, RESTORE and RUN, warns about lines not there, and moves no
  line 0. `AUTO` is the interpreter's state; the shell starts each prompt
  with its number (and the line there, to change or keep); the number alone,
  Ctrl+C or any other line ends it. F5 to F8 type their command at the
  cursor as GW-BASIC's do (`%` first in Python mode), F5 and F8 with Enter;
  F6 offers the name last saved or loaded.
  Tests: `koracli_files.py` on the unix port; the smoke step presses F8,
  renumbers, and saves, clears and loads where a volume is writable.

Phase 3, BBC BASIC. Decided 2026-11-26 (spec §6.2, §6.3):

- **BBC-inspired, modelled on BBC BASIC V:** what a BBC BASIC manual says
  applies; old programs are not promised to run unchanged.
- **Keywords are capitals only**, so a word in small letters is always a
  name; a word in capitals is a keyword only where nothing but a keyword can
  stand, Classic BASIC's rule. **Abbreviations** (`P.`, `GOS.`) are taken
  when typed and stored in full.
- **Switching dialect:** F4 in BASIC mode switches with no program in
  memory, and otherwise says to `NEW` or `SAVE` first; `LOAD` of a file in
  the other dialect asks, and on yes clears, switches and loads.
- **Star commands are OS commands,** as `!`; `OSCLI` for one built as a
  string; `*CAT` and `*DIR` mapped to KoraOS's.
- **Reals are doubles,** `%` integers 32 bits, wrapping. **`ERR` numbers
  are BBC BASIC V's.**
- Merged on green CI (the user's choice, 2026-11-26).

- [x] **3a. The runtime the dialects share.** (#131) No change in behaviour:
  `basic.Runtime` takes from `classic.py` what any BASIC with line numbers
  needs, and Classic BASIC's interpreter becomes a dialect over it.
  *Built:* the run of the compiled lines, GOTO, the FOR, GOSUB and WHILE
  stack, DATA, CONT, the variables shared with Python (with the closures a
  compiled line reads and writes them through, `Runtime.scalar`), SYS, and
  RUN, LIST, NEW, SAVE, LOAD, RENUM, AUTO. A dialect gives it the compiler
  of a line, its DATA items, its error and break messages, RENUM's
  references, what SAVE and LOAD say, and its name for the file header.
  Errors are raised by their Classic names and each dialect words them.
  Input, DEF FN, the clock and RND stay Classic's.
  Tests: the Classic suites unchanged; `koracli_runtime.py` runs a toy
  dialect over the runtime, so what a dialect must give is pinned down.
- [x] **3b. BBC BASIC runs, a line at a time.** (#132) `sys:koracli/bbc.py`, the
  `>` prompt, `BBC` in the bar, F4 switching with no program in memory.
  LET, PRINT (fields of ten, `'`, `~`, `@%`), INPUT, single-line IF THEN
  ELSE, GOTO, GOSUB, RETURN, FOR, NEXT, DIM, READ, DATA, RESTORE, END,
  STOP, REM; the usual functions with TRUE, FALSE, PI, TIME, GET, GET$ and
  INKEY; `&` hex, DIV, MOD, EOR, `<<`, `>>`; BBC's error messages; names
  shared with Python one to one.
  *Built:* `bbc.py` over `basic.Runtime`, which gained three hooks: the
  value of a variable never written (`No such variable` here, A% to Z%
  excepted), an array used before DIM (`Array`), and how a program
  stopped (`STOP at line 20` or `Escape at line 20`). Integers are Python
  ints and reals floats, so 32-bit `+` and `-` wrap, `*` becomes a real
  when it overflows, and integers print whole. Numbers print in `@%`'s G,
  E or F format. Unary functions take their operand without brackets, at
  the tightest precedence with `NOT` and unary minus, as BBC BASIC V's
  table has it. Where it was open: a `,` at a field's start adds no
  spaces (`PRINT 1,2` fills two fields), GOTO and GOSUB take expressions,
  INPUT reads numbers as VAL does, `INKEY` with a negative number gives
  -1, EVAL is numeric, and CONT stays (KoraCLI's). The bar shows `BBC`,
  with `F4 Classic` (and `F4 BBC` in Classic BASIC); F6 and F7 wait for
  3e. KoraCLI starts in Classic BASIC.
  Tests: type-in listings on the unix port (`koracli_bbc.py`, with what
  BBC BASIC V prints); the smoke step switches to BBC BASIC, lists an
  abbreviated line, runs it, and switches back after NEW.
- [x] **3c. Constructs over several lines.** (#133) Multi-line IF THEN, ELSE,
  ENDIF; CASE OF, WHEN, OTHERWISE, ENDCASE; REPEAT, UNTIL; WHILE,
  ENDWHILE: matched over the program when it runs (lines are stored
  unchecked, spec §4).
  *Built:* the statement that opens a construct looks ahead through the
  compiled lines' keywords (skipping nested constructs of its kind) for
  where it goes on or ends, and remembers it until the program changes,
  as WHILE already did; a mistake in a line looked through is reported
  at that line. REPEAT frames join FOR, GOSUB and WHILE on the stack.
  As in BASIC V, `IF ... THEN` must end its line to open a block and
  `CASE ... OF` must end its line, while a statement may follow REPEAT,
  WHEN, OTHERWISE and ELSE without a colon. The errors take BASIC V's
  wording: `Not in a FOR loop` (was `No FOR`), `Not in a subroutine`,
  `Not in a REPEAT loop`, `Not in a WHILE loop`, `Missing ENDIF`,
  `Missing ENDCASE`, `Missing OF`.
  Tests: listings with nested constructs of each kind, each one's
  mistakes, on the unix port (`koracli_bbc.py`); the smoke step runs a
  multi-line IF.
- [x] **3d. Procedures, functions and errors.** (#134) DEF PROC, ENDPROC, DEF FN,
  `=`, parameters, LOCAL, BASIC V's RETURN parameters, recursion; a PROC or
  FN the program does not define calls Python's function of that name
  (spec §9.1). ON ERROR, LOCAL ERROR, ERR, ERL, REPORT.
  *Built:* a call runs its body in a loop of its own (Python recursion),
  so an FN returns its value into the expression; END or STOP inside a
  call leave through `basic.Halted`, and errors as exceptions, each call
  restoring its parameters and LOCALs (in BASIC and in Python's
  namespace) and the stack's height. The runtime's run gained a `trap`
  hook for ON ERROR, which also catches ESC (`ERR` 17); a second ESC
  within a second is never caught, so a program stays stoppable. An FN's
  value is a number or a string, a third kind ("*") checked where it is
  used. Also: `ON ERROR LOCAL`, `RESTORE ERROR`, `ERROR n, "text"`,
  `REPORT` and `REPORT$` from BASIC V; one-line FNs; a handler lasts while
  its program runs; CONT does not go back into a call; recursion too deep
  is `No room`. Python's functions stand in for PROCs and FNs the program
  does not define, their exceptions the error's message.
  Tests: listings with parameters, LOCAL, RETURN parameters, recursion,
  string FNs, END in a PROC; each call mistake; Python's functions; ON
  ERROR, ERR, ERL, REPORT, ERROR, ON ERROR LOCAL with LOCAL ERROR, ESC
  caught once (`koracli_bbc.py`); the smoke step runs an FN and a PROC
  that is Python's.
- [x] **3e. Star commands, files and switching on LOAD.** (#135) `*` commands and
  OSCLI; SAVE, LOAD and CHAIN with the BBC header; RENUMBER, AUTO, LISTO;
  F5 to F8 in BBC BASIC; LOAD of a file in the other dialect asking first.
  *Built:* a `*` that starts a line takes the rest as an OS command, run
  by the host's `oscli` (KoraCLI's OS mode), with `*CAT`, `*.`, `*DIR`,
  `*TYPE`, `*DELETE`, `*RENAME`, `*COPY` and `*CDIR` mapped to KoraOS's
  commands; normalize leaves star lines alone. The runtime's LOAD is split
  into `read_file` and `replace`; a header naming the other dialect raises
  `basic.OtherDialect` (with the name and whether it was CHAIN), which
  leaves the interpreter: KoraCLI asks, and on yes clears the program,
  switches, and loads (`load_typed`), running it for CHAIN. In BBC BASIC,
  LOAD in a program ends it, CHAIN runs the new one with A% to Z% kept.
  RENUMBER follows literal line numbers after GOTO, GOSUB, ON's lists,
  THEN, ELSE and RESTORE, leaving a computed GOTO alone, and warns `Failed
  at n`. LISTO 1 (the default) is the space after the number, 2 indents
  the constructs. File errors in BBC's words (`File not found`, `Bad
  program`). The port gains `input()` (MICROPY_PY_BUILTINS_INPUT, on
  MicroPython's line editor), which LOAD's question needs: KoraCLI's
  `readline` for INPUT had called it since 2a, but the port's feature
  level left it out, so INPUT failed on KoraOS (the unix port's tests
  have it). PHASE 3 DONE.
  Tests: star commands with a stand-in host, SAVE, LOAD, CHAIN, a Classic
  file, RENUMBER, AUTO and LISTO (`koracli_bbc.py`); Classic's LOAD of a
  BBC file (`koracli_files.py`); the smoke step runs a star command and
  RENUMBER and, where a volume is writable, saves in BBC BASIC and loads
  from Classic BASIC, switching.

MODE, PLOT and CLG in BBC BASIC come with phase 5.

Phase 4, machine access, split on 2026-11-28. Decisions: a fault in
PEEK, POKE or machine code is caught and becomes an error, the program in
memory kept; peek and poke always refuse addresses outside RAM and the
devices (no override), the fault handler covering the rest; BBC's `|` is an
8-byte double, our reals; BBC's `$addr` strings end with CR; GPIO is the
header's pins 0 to 27, the system's (14 and 15, the serial line) refused
as in use, while POKE still reaches anything; BBC's inline assembler is not
in this phase. 4a touches the kernel and 4e needs a Pi: both stop for a
test on hardware; 4b to 4d merge on green CI.

- [x] **4a. Kernel: faults, caches and the memory map.** (#136) A fault in a
  program (an unmapped address, a write to code, UDF, BRK, a jump to
  nothing) ends that program with `EXIT_FAULT` (-11), reported on the
  serial line, instead of stopping the machine. `fault_handler` (syscall
  70) arms a thread to catch its next fault: the handler runs with the
  kind, the address, the pc and the syndrome, in place of the faulting
  instruction. `SCTLR_EL1.UCI` and `UCT` let a program sync the caches for
  machine code it wrote (libk's `code_sync`). `machine_info` (syscall 71):
  the board, its revision, its RAM and the mapped ranges (RAM, code,
  devices). Built: the kinds from the syndrome in `src/proc/fault.c` and
  the maps in `src/sys/machine.c`, both pure.
  Tests: host tests for both (`fault_test.c`, `machine_test.c`);
  `faultprobe` (smoke) catches each kind of fault, runs machine code it
  wrote (rewritten, with arguments), checks the map against its stack and
  heap, and has children end by uncaught faults (plain, disarmed, in the
  handler, in a second thread), the machine going on.
- [x] **4b. Python: `peek`, `poke`, `call`.** (#137) In `_kora` (C) and `kora`:
  `peek`/`poke` and their 16, 32 and 64-bit forms, refusing addresses
  outside RAM and the devices; `call(addr, *args)` (x0 to x7, x0 back,
  caches synced); `kora.address(buf)`; `kora.machine` (the board and the
  map). A fault inside them is a Python exception, the interpreter going
  on. In KoraCLI's namespace.
  Built: peek also reads the code, which poke refuses (read-only), and call
  runs RAM or code, not a device; a fault raises `kora.Fault`, worded as
  the kernel's report. A poke to RAM is synced for running at once, and
  `call(buf)` syncs the buffer it runs, so code poked in or built in a
  bytearray runs; a buffer argument passes its address. call's x0 comes back
  signed. `kora.machine` is a `Machine` (`.board`, `.revision`, `.ram`,
  `.peripherals`, `.regions`, `.region(addr)`), printed as the map.
  Tests: `kora_machine.py` (unix port); `memprobe.py` (smoke) and a peek
  and a fault at KoraCLI's prompt.
- [x] **4c. Classic BASIC.** (#138) `PEEK`, `POKE`, `SYS addr[, args]` (machine
  code), `USR(addr[, args])` (x0 back), `WAIT addr, mask[, xor]`.
  Built: in the runtime both dialects share (`basic.Runtime.machine`, over
  `_kora`): an address or a value refused is ILLEGAL QUANTITY, and a fault
  prints the kernel's words (`Fault: ...`), then `?FAULT ERROR IN 20`, the
  program kept. POKE writes a byte, 0 to 255; arguments are whole numbers
  up to 64 bits, signed or not, eight at most. WAIT polls (ESC stops it).
  Bytes for machine code come from a Python `bytearray`, its address a
  shared variable.
  Tests: `koracli_memory.py` (unix port, a stand-in for `_kora`); the smoke
  step pokes machine code in from DATA, runs it with USR and sees a fault
  and a refused address as BASIC errors.
- [x] **4d. BBC BASIC.** (#139) The indirection operators `?`, `!`, `$` and `|`,
  unary and binary (`?P%`, `P%!4`), read and assigned; `DIM P% n` reserves
  bytes; `CALL addr` and `USR(addr)` with A% to H% in x0 to x7 (as ARM BBC
  BASIC V passes them in R0 to R7); `SYS "name", args` (a Python function
  or an OS command).
  Built: `?` a byte, `!` 32 bits, `|` a double (`struct`), `$` a string to
  CR (255 characters at most, a byte each); the binary forms after a
  variable. Addresses are 32-bit integers taken as unsigned, as on an ARM
  BBC. `DIM P% n` is a bytearray the interpreter keeps until CLEAR or RUN.
  A% to H% go in zero-extended, and USR gives x0's low 32 bits. A refused
  address is `Bad address`; a fault is an error worded as the kernel's
  report (`Fault: ...`, ERR 0), which ON ERROR catches: the runtime's
  errors carry a fault's words (`detail`), which Classic BASIC prints
  before `?FAULT ERROR`. CALL takes no parameter list; SYS takes a name. A
  typed line starting with `!` stays an OS command (a space first).
  Tests: `koracli_memory.py` (unix port, BBC part); the smoke step writes
  machine code with `!` into DIM's bytes, runs it with USR, reads a string
  back and sees a fault and a refused address.
- [x] **4e. GPIO.** (#140) One layer in Python over `peek32`/`poke32`, the Pi 3's
  and Pi 4's pull registers apart: `pin(17, OUT)`, `pin(17, 1)`,
  `pin(4)`, `pin(4, IN, UP)`; in both BASICs `PIN 17 OUT`, `PIN 17 = 1`,
  `PIN(4)`. "No GPIO" on virt. QEMU raspi3b reads an output back; an LED
  on a Pi is the hardware test.
  Built: `user/python/gpio.py` (`Pins` over a memory and a `kora.Machine`;
  the Pi 4 told by its peripheral base, 0xFE000000), `kora.pin` and
  `kora.NoGPIO` (an `OSError`); the runtime's `pin` for both BASICs
  (`BAD_PIN`: ILLEGAL QUANTITY, `Bad pin`; NO GPIO, `No GPIO`). `IN`
  without a pull means none; a level set before `OUT` holds from the
  start; BASIC drives high on any value but 0. `PIN` is a keyword, its
  pin read below the comparisons (`PIN 17 = 1`). Not there: alternative
  functions, edge events, PWM. PHASE 4 DONE (tested on a Pi 3 and a Pi 4).
  Tests: `koracli_gpio.py` (unix port: the registers written on a Pi 3
  and a Pi 4, refused pins, no GPIO, both BASICs); `gpioprobe.py` (smoke,
  on raspi3b and raspi4b an output read back, the pins beside it kept,
  pulls, refused pins; NoGPIO on virt) and `PIN` at KoraCLI's prompt in
  both BASICs; on a Pi, an LED and a button.

Phase 5, the display, graphics and sound, split on 2026-11-30 (spec
§10). Decisions:

- **The display first.** It boots at the monitor's resolution, or at what
  `config.txt` asks for, set by hand on the card. Each screen then has a
  size of its own, Amiga style, scaled by the screen manager to the
  display (aspect kept, centred, black bands; whole factors for small
  canvases). The display itself never changes mode while running, so no
  screen is told to resize.
- **The canvas** is a screen of its mode's size, 8-bit palette indexes in
  MicroPython's `framebuf`. Its palette starts as VGA's 256 colours (mode
  13h) and is redefined with `set_palette(i, r, g, b)`. Pixels are square,
  and the canvas stays open between runs.
- **Classic BASIC's graphics are GW-BASIC's** (`PSET`, `LINE`, `CIRCLE`,
  `PAINT`, `DRAW` strings) with `PALETTE i, r, g, b`; BBC BASIC's are
  BASIC V's, its colours redefined with `COLOUR l, r, g, b` and `VDU 19`.
- **Sound is samples from the start:** a software synthesizer mixes its
  voices and feeds the outputs, the jack first, HDMI later, the same mix to
  both.
- **Merging:** 5a and the sound steps (5g to 5j) stop for a test on a Pi;
  5b to 5f merge on green CI.

- [x] **5a. The display's size and the monitor's EDID.** (#141) The kernel
  asks the firmware for the display's size before allocating the
  framebuffer, which follows `config.txt` (`framebuffer_width` and
  `framebuffer_height`, `hdmi_group` and `hdmi_mode`) or the monitor's
  mode, instead of a fixed 1024x768. It reads the EDID at boot, and
  `display_edid` (syscall 72) gives it to programs; `user/libscreen/edid.c`
  decodes it (the base block's timings and name; CTA-861's video codes,
  HDMI and audio), and the `display` tool shows the size, the monitor and
  its modes. QEMU stays at 1024x768 with no EDID. The frame pool, which
  holds every program's memory, grows from 16 MB to 128 MB (at most half
  of virt's RAM), since a 1920x1080 screen alone is 8 MB.
  Tests: `display_test.c` (host: the size chosen, the EDID's length and
  copy), `edid_test.c` (user tests: a monitor's and a television's EDID
  built in the test, broken ones, the tool's output); the smoke test's
  boot lines and `display`. On a Pi: the native size, then
  `framebuffer_width` and `framebuffer_height` in `config.txt`, and
  `display` with a monitor and a television.
- [x] **5b. Screens of their own size.** (#142) `screen_open_size` opens
  a screen of a size of its own (8x8 to 4096x2160) and `screen_resize`
  changes it (`SCREEN_RESIZE`: new pixels, the old ones freed after the
  manager's reply). The manager scales the front screen to the display:
  by the largest whole factor when it fits twice or more, else to fill the
  display's width or height, its aspect kept, centred between black bands
  (nearest neighbour); mouse positions come in the screen's pixels, the
  nearest edge over a band. A console's screen is resized with `CON_SIZE`
  (libk `console_size`), which also answers the grid's columns and rows;
  `display WxH` and `display full` send it, and `kora.size()` asks it, so
  KoraCLI's editor and BASIC follow the width after each command.
  Tests: `screens_test.c` (scaled screens: whole and fractional factors,
  larger than the display, bands, damage, resizing, the mouse),
  `console_test.c` (`CON_SIZE`: asked, changed, refused, the text kept),
  `stdio_handles_test.c` (the packet), `edid_test.c` (the tool's new
  arguments); the smoke test's `display 512x384`, `320x200` and `640x480`
  in screendumps, a refused size and `display full`.
- [x] **5c. The palette surface.** (#143) `framebuf` in both ports (its
  8x8 font vendored from the pinned tarball); the `_canvas` module
  (`user/micropython/modcanvas.c`): `Surface(w, h)`, 8-bit indexes in a
  bytearray that `framebuf` draws (GS8), a palette that starts as VGA's
  (`palette(i, r, g, b)`, `vga()`), `flood(x, y, c[, border])` (BBC
  BASIC's FILL, or GW-BASIC's PAINT with a border), `render` into any
  32-bit pixels and, on KoraOS, `open`, `show` and `close` on a screen of
  the surface's size, and `resize`. The pixel loops are C with no system
  calls (`user/libscreen/palette.c`), built into the unix port too.
  Tests: `palette_test.c` (user tests: VGA's colours, rendering, flood
  fills with and without a border, a display-sized comb),
  `canvas_surface.py` (the unix port), `canvasprobe.py` (smoke: a
  screendump of a 320x200 surface scaled 3 times, resized and closed).
- [x] **5d. The canvas from Python.** (#144) `mode()`, `cls()`,
  `colour()`, `plot()`, `line()`, `circle()`, `fill()`, `text()`,
  `point()`, `set_palette()`; keys and ESC through the canvas while it is
  in front; screendumps in the smoke test.
  Built: `user/python/canvas.py` (`sys:python`), in KoraCLI's namespace,
  with `rect()`, `ellipse()`, `palette()`, `show()`, `autoshow()` and
  `mouse()` besides; a colour last in each call is for that call only.
  What is drawn shows by itself at most 50 times a second (`_canvas`'s
  `damage` and `flush`, and `canvas_poll` from the HAL while Python runs,
  sleeps or waits). The keys typed on the canvas go to KoraCLI's console
  (`SCREEN_KEYS` in the screen manager, `screen_keys`; the console's
  screen id in `CON_SIZE`'s answer, `kora.console_screen()`), the mouse
  staying the canvas's. A command that draws brings the canvas to front;
  it stays there after the command until a key, which brings KoraCLI back
  and is typed at the prompt (`SCREEN_KEYS_FRONT`; spec §10.1 revised).
  Tests: `screens_test.c` (keys to another screen, a key bringing it to
  front, closing either), `console_test.c` and `stdio_handles_test.c`
  (the screen's id), `canvas_draw.py` (unix port: each function, what it
  marks to show, colours refused); the smoke test's `koracli canvas`
  (drawn at the prompt in a screendump, in front until a key, `input()`,
  ESC and Ctrl+C through the canvas).
- [x] **5e. Classic BASIC's graphics:** `SCREEN`, `PSET`/`PRESET`, `LINE`,
  `CIRCLE`, `PAINT`, `POINT`, `COLOR`, `DRAW "..."`, `PALETTE`. (#145)
  Built: `user/koracli/classicgfx.py`, loaded when a program first draws,
  over the canvas (`canvas.py`, the one Python draws on), keeping what
  GW-BASIC keeps besides: the last point (`STEP`, `POINT(n)`) and `DRAW`'s
  angle, scale and colour. `SCREEN` 1, 2, 7 to 13 open the canvas at their
  sizes (CGA's colours first in 1 and 2), 0 closes it; every mode has 256
  colours and square pixels. `LINE` with `B`, `BF` and a style, `CIRCLE`'s
  arcs (on the points of framebuf's ellipse) and aspect, `PAINT` up to a
  border, `PALETTE i, r, g, b` and EGA's `PALETTE i, c`, all of `DRAW`
  (`=name;` and `Xname;` too), `CLS 1` and `CLS 2`. Coordinates are
  GW-BASIC's integers, which also keeps framebuf's line loops short.
  Tests: `koracli_graphics.py` (unix port: each statement in pictures of
  the canvas's corner, its errors, a program, the keywords); the smoke
  test's `koracli basic graphics` (a picture drawn at the prompt in a
  screendump, `SCREEN 0` bringing KoraCLI back).
- [x] **5f. BBC BASIC's graphics:** `MODE`, `GCOL`, `CLG`, `MOVE`, `DRAW`,
  `PLOT`, `POINT`, `CIRCLE`, `ELLIPSE`, `RECTANGLE`, `FILL`, `LINE`,
  `ORIGIN`, `COLOUR l, r, g, b`, `VDU 19` and `VDU 5`, in 1280x1024
  graphics units from the bottom left. (#146)
  Built: `user/koracli/bbcgfx.py`, BBC BASIC's VDU driver over the canvas,
  loaded when first used: each statement is the VDU sequence BBC BASIC
  makes of it, the driver keeping the graphics cursor and the two points
  before it, the origin, GCOL's actions and VDU 5. Units are 1280 across
  any canvas, square, wrapping at 16 bits. The modes of BASIC V up to 28
  (but 16, 17 and 22 to 24) as sizes with square pixels and the finer
  resolution (`MODE 0` is 640x512), their 2, 4 or 16 colours the BBC's
  first, 256 VGA's; 3, 6 and 7 close the canvas. All of PLOT's shapes up
  to 200 (lines dotted or without end points, row fills, triangles,
  parallelograms, floods, circles, arcs, segments, sectors, block copies
  and moves, sheared ellipses drawn row by row); GCOL's eight actions
  through a mask and `_canvas`'s `combine` (`palette_combine` in C), so
  EOR plots each pixel once; `COLOUR c` as the canvas shows the colour
  (24-bit escapes); VDU's text and cursor codes and `VDU 23, 1`; `VDU 5`
  until `VDU 4`, `MODE` or the command's end.
  Tests: `palette_test.c` (`palette_combine`), `koracli_bbc_graphics.py`
  (unix port: each statement and PLOT code in pictures of the canvas's
  corner, the actions, VDU, VDU 5, errors, a program, the keywords); the
  smoke test's `koracli bbc graphics` (a picture drawn at the prompt in a
  screendump, `POINT`, `MODE 7` closing it).
- [x] **5g. A sound device.** Circle's PWM sound on the audio jack, with its
  DMA (more of Circle vendored: ask first); a syscall writes samples. (#147)
  Built: Circle's `pwmsoundbasedevice`, `soundbasedevice`,
  `dmasoundbuffers`, `gpioclock` and `gpiopin` vendored (the clock's
  divider in integers, the float format left out); `src/circle/sound.cpp`
  starts the jack at boot on a Pi (not under QEMU, whose DMA would loop on
  the circular control blocks) and plays silence until written;
  `src/drivers/sound.c` and syscalls 73 (`sound_info`) and 74
  (`sound_write`): 16-bit stereo frames at 48000 Hz into a 100 ms queue,
  the writer waiting while it is full and stopped by a break; the `tone`
  tool (a square wave, `tone info`).
  Tests: `tone_test.c` (user tests: the waves frame by frame, a break, no
  device, usage, `tone info`); the smoke test's `sound` step (no device
  under QEMU); on a Pi 3 and a Pi 4, `tone` on headphones.
- [x] **5h. The synthesizer and `sound()` in Python:** a few voices mixed in
  C, square waves and noise, a queue so that a sound does not wait. (#148)
  Built: the kernel's synthesizer (`src/drivers/synth.c`): four voices,
  each with a queue of 16 notes (a square wave or the BBC Micro's white
  noise, a volume 0 to 15 in 2 dB steps, a length or for ever, a flush),
  mixed with the frames `sound_write` queues (now a queue of the kernel's)
  in the jack's DMA interrupt, one buffer ahead of what plays; syscalls
  75 (`sound_play`, waiting while the voice is full, stopped by a break)
  and 76 (`sound_voice`). Notes outlive their program. `_kora`'s
  `sound_info`, `sound_play` and `sound_voice`; `user/python/synth.py`
  (`sound()`, `rest()`, `quiet()` in KoraCLI's namespace, `notes()` and
  `info()`), silent without a device; Ctrl+C in KoraCLI quiets every
  voice.
  Tests: `synth_test.c` (host: notes checked, square waves and noise frame
  by frame, lengths, rests, full queues, flushes, notes for ever, voices
  added, volumes), `tone_test.c` (`tone info`'s voices),
  `synth_sound.py` (unix port: the notes queued over a stand-in, refused
  arguments, no device), `soundprobe.py` (smoke: no device under QEMU;
  on a Pi a scale with a beat, a full queue, quiet); on a Pi 3 and a Pi
  4, `sound()` on headphones.
- [x] **5i. `SOUND` in both BASICs:** BBC BASIC's four channels, Classic
  BASIC's `SOUND` and `BEEP`. (#149)
  Built: BBC BASIC's `SOUND C, A, P, D` as the BBC Micro's (channel 0 the
  noise and its eight kinds, quarter-semitone pitches with 53 middle C,
  twentieths of a second and 255 for ever; the flush, sync and hold
  digits; values taken as bytes, never refused; an envelope's number
  loud), `SOUND ON` and `OFF`, and `ADVAL(-5)` to `ADVAL(-8)`, the room
  in a channel's queue; Classic BASIC's GW-BASIC `SOUND hz, ticks` (the
  next waiting until the one before is the last left, 32767 a rest, 0
  stopping it) and `BEEP`; both over `basic.Runtime.synth`. The kernel's
  notes gain a sync (the reserved word): a note waits at the front of its
  voice until that many others wait with the same sync, then all start
  on the same frame (looked at every millisecond of the mix); Python's
  `sound(..., sync=n)`.
  Tests: `synth_test.c` (host: chords in step, a voice waiting for
  another to finish, too few voices, a waiting note flushed),
  `synth_sound.py` (sync passed on and refused), `koracli_sound.py` (unix
  port: both BASICs' statements as notes over a stand-in, errors, the
  keywords, Classic's wait, programs), `soundprobe.py` (a chord in step
  on a Pi) and the smoke test's SOUND in both BASICs at KoraCLI's prompt;
  on a Pi 3 and a Pi 4, BASIC music on headphones.
- [x] **5j. HDMI sound,** fed the same mix as the jack. (#150)
  Built: Circle's HDMI sound device vendored with its DMA channel (and the
  Pi 4's DMA4 engines), its Linux-derived fraction helper (GPL-2.0-only)
  replaced by KoraOS's own; started at boot after the jack when the
  display takes sound (HDMI mode with audio packets; HDMI0 on a Pi 4).
  The sound device keeps up to two outputs: the first registered and
  still active leads, its interrupt mixing; the others follow, fed the
  frames mixed for it. A follower's queue is held near 2048 frames on
  average (`src/drivers/sound_follow.c`): a frame repeated or dropped,
  spread through a write, at most 4 in 1024, when the averaged level is
  more than 256 frames off; silence when it ran dry, a write skipped when
  far over. `sound_info`'s `outputs` gains `SOUND_OUTPUT_HDMI`; `tone
  info` and `synth.info()` name it.
  Tests: `sound_follow_test.c` (host: the slips, the plan's cases, ten
  minutes of the jack's fills and HDMI's chunks at clocks up to 0.3 %
  apart, never dry or full), `tone_test.c` (the outputs named),
  `synth_sound.py` (HDMI in `info()`); the hardware kernels built and
  checked integer-only. On a Pi 3 and a Pi 4: sound on a television or
  a monitor with speakers, with the jack, and the boot line.

Not in phase 5: `ENVELOPE`, `PLAY`, sound on virt (virtio-sound),
changing the monitor's mode while running, the graphics layer over the
console (§10.2).

Phase 6, editing and help, split on 2026-12-06. The configuration comes
first, since the editor's style and the function keys need a place to be
set.

- [x] **6a. The startup file and the configuration.** (#152)
  Built: `config` (`sys:koracli/config.py`, in KoraCLI's namespace): the
  mode and the dialect KoraCLI starts in, the editor's style (`"line"`
  only, until 6c), Classic BASIC's prompt (`config.ready`), the font and
  the screen's size (applied through the `font` and `display` tools), and
  the function keys F1 to F12 (`config.keys`: one of KoraCLI's own keys,
  `config.RUN` and so on, a label with text to type or a function to call,
  or `None`; the bar lists what each mode has). Bad values reported and
  their defaults used; looked at again after each command. KoraCLI reads
  `s:config.py` (what `config.save()` wrote: the settings not at their
  default, keys calling functions left out) and then the startup file
  `s:startup.py`, run in its namespace; an exception, ESC or `exit()`
  stops only the file. init assigns `s:` to `sys:s`, which ships with a
  `README.TXT` only, so a new install leaves the user's files alone. The
  mode keys go by action (`dispatch.switch`), not by F-key.
  Not in 6a: the scrollback's size as a setting (the console fixes it when
  it starts).
  Tests: `koracli_config.py` (unix port: the default bars, keys moved,
  taken away, with text and a function, hidden in OS mode, bad settings,
  saving and reading back, the startup file), `koracli_editor.py` (F9 to
  F12, the mode keys by action); the smoke step `koracli config` (`s:`,
  F9 with text, F10 with a function, a bad setting, `config.ready`; on the
  ramdisk the settings saved and a startup file, read at the restart of
  the last step).
- [x] **6b. A screen row read back.** (#153) A console packet giving a
  row of the grid as text, which the full-screen editor needs: text on the
  screen may come from a program KoraCLI never saw.
  Built: the terminal marks a row whose text went on past its end into
  the next (`TERM_ATTR_WRAPPED` on its last cell, not drawn): set when a
  glyph wraps, gone when the cell is erased or written again, or the width
  changes; `term_row_wrapped` and `term_row_text` (the live grid, UTF-8,
  the end's blanks left out unless the row wrapped). `CON_ROW` (8) with a
  `struct con_row`: a row's text (-1: the cursor's), whether it wrapped,
  the cursor's position; libc `__con_row`, libk `console_row`. Python:
  `_kora.row(n)`, and in `kora` `row(n)`, `cursor()` and `screen_line(n)`
  (the rows of a wrapped line joined: first, last, text).
  Not in 6b: a word for it in BASIC; the bars and the scrollback (only the
  live grid is read); colours and attributes.
  Tests: `term_test.c` (host: the text, UTF-8 cut whole, the mark set,
  scrolled, cleared, kept or not by a resize, the view), `console_test.c`
  (`CON_ROW`: the cursor's row, a wrapped row, a short buffer, refusals),
  `stdio_handles_test.c` (`__con_row` after what was written),
  `kora_screen.py` (unix port: `screen_line` over a stand-in grid); the
  smoke step `koracli screen` (a printed line wider than the grid read
  back as one, an OS command's output read back).
- [x] **6c. The full-screen editor,** as on a C64. (#154)
  Built: `config.editor = "full"` in `editor.py`, over `kora.screen_line`
  and `kora.cursor`: Up and Down past the block's lines go onto the rest of
  the screen, where the arrows move anywhere and typing, Backspace, Delete,
  Ctrl+K, Ctrl+U and Tab change the line in place (the rows a line wrapped
  across are one line; one that grows pushes the rows below down, scrolling
  the screen up if its last row is taken). Enter there gives the line,
  without the mode's prompt, to the shell (`screen_line` in `shell.py`): a
  program line is stored where it stands and the cursor goes to the next
  row; anything else is entered again at the prompt (in Python a `>>>`
  block with its `...` lines whole). PgUp and PgDn stay the history; a
  function key's text goes to the prompt.
  Not in 6c: the default style (the line editor until both have been
  tried); an overwrite mode, as a C64 types; a direct command run where it
  stands.
  Tests: `koracli_fullscreen.py` (unix port, over a stand-in terminal acting
  on the editor's xterm sequences as `term.c` does: moving out of and back
  into the block, a line changed and entered again, a wrapped line grown,
  pushed down and scrolled, shrunk, a line filling its row, a program line
  kept in place, a Python block taken whole, BBC BASIC's prompt, PgUp, a
  function key, Ctrl+C), `koracli_config.py` (`"full"` saved); the smoke
  step `koracli full-screen editor` (a line above changed and entered again,
  read back in place; a listed program line changed in place and run).
- [x] **6d. Help from one source.** (#155)
  Built: `sys:koracli/help.txt`, entries of `@ word word ...` and their
  text, each saying how Python, Classic BASIC and BBC BASIC write it;
  `helptext.py` finds them (any case, `a.b` by `b`, the user's
  `s:help.txt` first) for `help(obj)` (`helptext.Helper` in KoraCLI's
  namespace: the names the object has there), `plot?` and `?plot` in
  Python, `HELP [word]` in both dialects (`basic.Runtime.do_help`, the
  shell's `helptext.show` as its `help`), `help [word]` in OS mode, and F1
  on the word at the cursor (`Editor.word()`, in the block or on the
  screen; the line typed comes back). The overview and OS mode's help
  moved there from `shell.py` and `commands.py`; `HELP TOPICS` lists the
  words.
  Not in 6d: the side panel (phase 8); examples to run from an entry.
  Tests: `koracli_help.py` (unix port: every keyword of both dialects and
  every Python name at the prompt has an entry; the lookups, the overview,
  the topics, a user's file first, `?`, the word at a position, `help(obj)`
  by its names, `HELP` in both dialects, the editor's word); the smoke step
  `koracli help` (`help(plot)`, `circle?`, `%HELP GCOL`, F1 on a word with
  the line typed back, `help pin` in OS mode).

Phase 7, jobs, split on 2026-12-07. All three steps are user space
(KoraCLI and `_kora`), with no kernel change.

- [x] **7a. Job objects.** (#157)
  Built: `kora.Job` (`user/python/kora.py`): `kora.run(...,
  background=True)`, `kora.capture(..., background=True)` and `job = !cmd &`
  give one, with `.pid`, `.command`, `.running`, `.status`, `wait()` and
  `kill()`; a job table, filled by `_kora.reap()`, behind `kora.jobs()` (the
  jobs still running) and `kora.reap()` (the ended ones, each once: the
  prompt's `[12] done, exit 0`), which leaves out a job waited for or
  killed. `_kora.wait(pid)` sleeps on an end watch (`sig_on_end`), a break
  meanwhile `KeyboardInterrupt`. OS mode's `jobs`; `help(job)` finds an
  object's entry by its type.
  Not in 7a: background output above the prompt and `job.output` (7b);
  `fg` (7c); job numbers of their own (jobs go by pid).
  Tests: `kora_jobs.py` (unix port, over a stand-in `_kora`: Jobs from
  `run`, `capture` and `!cmd &`, `jobs()`, `reap()` once, `wait()` and
  Ctrl+C, `kill()`, a pid without a Job, the prompt's report, OS mode's
  `jobs`, `help(job)`), `koracli_help.py` (the new words); the smoke step
  `koracli jobs` (`sys:tests/jobprobe.py`: a wait woken by a job's end and
  one stopped by Ctrl+C, a kill; at the prompt `j = !conprobe hang &`, OS
  mode's `jobs`, `j.kill()` not reported).
- [x] **7b. Background output above the prompt.** (#158)
  Built: with `kora.serve_jobs(True)` (the shell turns it on) a job started
  in the background gets a port of `_kora`'s as its stdout and stderr (a
  slot each, 16, one signal for all); `_kora` holds what comes (64 KB in
  all, past that the writes wait) and answers a write once it has been
  shown (`jobs_shown()`), at the next wait, or from the VM hook after
  50 ms. It is served in the VM hook, sleeps, the waits for keys and input
  (`hal.c`), a program run in front and `wait()` (which returns to Python
  when what is held is full, so a job writing on and on still ends).
  `kora.key(True, True)` returns None when jobs wrote. In `kora.py`
  `job.output` (the last 64 KB) and `kora.new_output()` (whole lines, a
  job's last at its end); the shell prints them above the line being typed
  (`Editor.aside()`: the block erased, the lines, the block drawn again),
  at a new prompt before the `done` lines, and in the full-screen editor
  once the cursor is back in the block.
  Not in 7b: `fg` and the stdin proxy (7c); console requests other than
  writes from a background job (refused, as when captured).
  Tests: `kora_jobs.py` (unix port: `.output`, whole lines, a last line at
  the end, the 64 KB kept, a wait whose output fills what `_kora` holds,
  lines not shown trimmed, the prompt's order, `show_output` aside and
  held while out on the screen, the writes answered once shown),
  `koracli_fullscreen.py` (`aside` over the stand-in terminal: the cursor
  kept, a block of two lines, scrolling, nothing while out on the screen);
  `jobprobe.py` (a sleeper's output and last line, a flood of 100 KB past
  what is held) and the smoke step `koracli jobs` (ticks above a line
  being typed, which then runs whole; `j.output`). `forbidprobe hold`
  reports on the serial line now: a background job's line is drawn by
  KoraCLI after its write is answered, and KoraCLI drawing meanwhile would
  wait for the lock the forbidden task keeps. The smoke test's line starts
  (`LINE`) allow the prompt's redraw.
- [x] **7c. `fg`.** (#159)
  Built: a job started with `serve_jobs` on has its stdin on its `_kora`
  port too. In the background a read, and a mode or ESC-as-break request,
  waits in its slot, unanswered; `_kora.waiting()` lists those jobs, and
  `kora.py` notes each once with its output (`[12] waiting for input
  cmd`; `job.waiting`, and the job's `repr`). `_kora.fg(pid)` serves the
  job's port itself until it ends: writes printed at once, reads answered
  from KoraCLI's own stdin without waiting (`kora_input_take` in `hal.c`,
  over the read KoraCLI keeps with its console), modes, ESC as a break,
  fonts, bars, sizes and rows done on KoraCLI's console as for a program
  in front; the console cooked for it and put back after, Ctrl+C passed
  on as a break, the other jobs' output held. `job.fg()` prints what was
  not shown yet (the job's unended line too) first, and gives its status
  (`kora.status`, not reported at the prompt); OS mode's `fg [pid]` (the
  last waiting, else the last started) reports `[12] exited with N`.
  Not in 7c: sending a job in front back to the background (no Ctrl+Z);
  its output in front is not in `job.output`.
  Tests: `kora_jobs.py` (unix port: `waiting`, the note once, `repr`,
  `fg()` printing what waited first, its status not reported, OS mode's
  `fg` choosing, by pid, its mistakes); the smoke step `koracli jobs`
  (`jobprobe.py ask` in the background: the note, `j.fg()` with its
  question and the line typed; OS mode's `fg` on `conprobe hang` ended by
  Ctrl+C).

Phase 7 is done.

Phase 8, performance and extras, split on 2026-12-09. Calls without
parentheses (spec §5.5) are left out: not convinced they are needed.
Before it, a fix found while testing 7c (#160): `input()` in a
`micropython` program on a cooked console echoed the line twice, the
console's echo and then MicroPython's line editor's; the console is raw
while the editor reads (`kora_readline` in `hal.c`), as for the REPL.
Tested by the smoke step `koracli jobs` (the answer to `jobprobe.py ask`
shown once).

- [x] **8a. Rich objects from wrappers.** (#163)
  Built: in `kora.py`, `Listing` (a list shown as its items' lines, each
  item's `listed()` or `repr`), `File` (`.name`, `.path`, `.size`, `.dir`;
  its str the path), `Files` (the listing with a summary line), `files(path)`
  (the directories first, each group by name, from `os.listdir` and
  `os.stat`), `Volume` and `Assign` (str `df0:` and `c:`). KoraCLI's new
  `dir [path]` gives Files; `volumes`, `assign` and `jobs` give Listings and
  `pwd` the path, each shown as the lines it printed before, so OS mode is
  unchanged; `!cmd` shows a wrapper's empty list as nothing. `ls` stays the
  program (the spec's example is `dir`).
  Tests: `koracli_commands.py` (unix port: `files()` over a directory made
  there, the order, `File`s, the listing and its summary, relative paths,
  `!dir` and its mistakes, `{files}` giving paths, volumes and assign over a
  stand-in, `pwd`, an empty list); `kora_jobs.py` (`!jobs` shown, `jobs`
  a list); `koracli_help.py` (the new words); the smoke step `shell
  navigation` (`dir` in OS mode, `files = !dir` in Python).
- [x] **8b. Pipes in OS mode.** `ls | grep txt`; Python objects passed
  between wrappers rather than text where both ends are wrappers (spec
  §5.4), text between programs. Designed 2026-12-09 (spec §5.4), split:
  - [x] **8b1. Pipelines in Python.** (#164)
    Built: `|` in `bang.py` (a command line's `pipe`, the stages after
    the first; `<` only in the first, `>` only in the last); `kora._bang`
    gives a pipeline, or a lone wrapper, to `kora._pipeline`, which checks
    every stage before running any, keeps a program's output (a
    `Captured`, its error output shown), passes a wrapper's object on,
    feeds `< file`'s text to a wrapper that reads it, and shows, keeps or
    writes (`>`, `>>`, synced) the last result. `kora.cmd.register(...,
    pipe=True)` and `reads_pipe`; `kora._listed` gives a str itself and a
    `File` its name. The filters in `commands.py`: `grep [-v]`, `head`,
    `tail`, `sort [-r] [field]`, `wc` (a `Count`), giving a list of the
    kind that came. Refused, nothing run: a pipe into a program or into a
    wrapper that does not read one, `&` on a pipeline.
    Tests: `koracli_pipes.py` (unix port: parsing and its mistakes, the
    Python a `!` line becomes, OS mode's line; pipelines over a stand-in
    for programs: output to filters, the core, the status, Files through
    filters, `<` into a filter, `>` and `>>`, the refusals, a wrapper of
    one's own, filters from code); `koracli_help.py` (the new words); the
    smoke step `ls /bin lists the programs` (`ls /bin | grep hel`, `dir /bin |
    sort -r size | head 1`).
  - [x] **8b2. Programs in a pipeline.** (#165)
    Built: pipes in `modkora.c`, one port each, setting `jobs_bit` and
    served by `jobs_serve` (so wherever the jobs are): a write held until
    the reader has taken it all, a read until there is something; the
    writer's end the reader's end of file; once the reader has ended a
    write fails and its writer gets a break (SIGPIPE's part); `CON_MODE`
    and `CON_ESC_BREAK` answered 0 (`cat` asks for the cooked mode), the
    rest refused. A pipe can be fed text (`execute(text=)`), copied with
    `malloc` (the GC roots only the stack). `execute` takes a list of
    programs: each but the last is a member, spawned with
    `SPAWN_SIGNAL(jobs_bit)` and reaped by the pipes (`pipes_reap`;
    `reap()` leaves members out); the last is reaped as before, and
    `pipe_ended` tells its pipe. In front it waits for all of them, Ctrl+C
    breaking each; in the background the last is the job, the others'
    stderr and the first's stdin the job's port, and `kill` ends the
    others too (`pipes_kill`). A program that does not start is
    `OSError(ENOENT, index)`, the ones before it ended. Without `@N` the
    programs run on our core (`own_core`, from `task_info`): the kernel
    wakes a task on another core only at its next tick (no IPIs), which
    cost 100000 bytes through `cat | cat` over 90 s on raspi3b's four
    cores, each line waiting for ticks. `kora._pipeline`
    groups programs next to each other into one `execute` (`_runs`), a
    wrapper's result their text as shown (`_as_text`), `&` the programs
    at the end (one `Job`, its command the whole line).
    Tests: `pipeprobe.py` (QEMU: echo | cat, text, three programs, 100000
    bytes through cat | cat, a file, a reader that ends first, one that
    does not start, the background waited for and killed, members not
    left for `reap()`); `koracli_pipes.py` (unix port, over a stand-in for
    `_kora.execute`: runs, text, `<` and `>`, `&`, the program that did
    not start named); the smoke step `koracli pipes` (the probe, `dir
    /bin | grep hel | cat`, `echo piped along | cat &`).
- [x] **8c. The F1 help panel.** F1 on a word opens a side panel with its
  `help.txt` entry and examples, instead of printing it (spec §13). The
  console's panel (`CON_PANEL`, libscreen's `console.c`: a terminal of its
  own over the grid's last columns, the grid drawn clipped beside it and
  its cells kept; libc's `__con_panel`, libk's `console_panel`, `_kora`'s
  `panel`), laid out by `user/koracli/helppanel.py` (width, wrap, pages,
  F1 paging and closing, Esc). Tested by `user/tests/console_test.c`,
  `stdio_handles_test.c`, `tests/micropython/koracli_panel.py` and the
  smoke step `koracli help`.
- [x] **8d. Classic BASIC transpiled.** A program compiled to Python the
  first time it runs, cached until it changes (spec §6.1). Split in two:
  - [x] **8d1. The frame.** Each line one Python function, compiled with
    `exec` when it first runs and kept with the line, entered at any
    statement (`classic.py`'s `Translator`, `basic.Runtime`'s run of line
    functions); expressions, assignments, `IF`, `GOTO`, `GOSUB`,
    `RETURN`, `FOR`, `NEXT`, `END` and `STOP` written as Python, a loop
    inside a line kept inside it, the other statements calling their
    closures. Variables read through `Runtime.fast`, cleared when Python
    may have run. `config.compile_basic`. KoraOS's MicroPython keeps its
    frames on a pystack (`mpconfigport.h` says why). Tested by
    `tests/micropython/koracli_compile.py` (every program both ways), every
    Classic BASIC test (now on compiled lines) and the smoke step `koracli
    basic compiled`.
  - [x] **8d2. The rest that matters for speed.** Arrays, built-in
    functions, `PRINT`, `WHILE`/`WEND`, `ON GOTO`/`GOSUB` as Python: the
    built-ins and array elements as functions on values that the closures
    call too (`_left`, `_get1` and the rest), so both work alike; arrays
    read through `Runtime.fast` (`array_fast`, dropped by `DIM`); a
    `WHILE` loop in one line kept inside it; `PRINT` as one write.
    `do_while` takes the condition's value. `EXP` too big is OVERFLOW (it
    was a Python error). Tested by `koracli_compile.py` and the smoke step
    `koracli basic compiled` (now with an array and `WHILE`).
- [x] **8e. BBC BASIC transpiled.** The same for the second dialect. Split
  in two, as 8d:
  - [x] **8e1. The frame and the core.** What both dialects' Translators
    share moved to `basic.py` (`LineTranslator`, `Code`: the line as a
    function, variables read and written, jumps, NEXT; a NEXT alone after
    its line's FOR written out for that loop); `bbc.py`'s `Translator`
    writes expressions with their kinds known closer than the closures'
    (integers wrapping in 32 bits, reals kept finite, inline with `:=`;
    value helpers where unknown), `=`, `+=`, `-=`, IF on one line,
    GOTO, GOSUB, RETURN, FOR, NEXT, REPEAT, UNTIL, END and STOP;
    procedure bodies run line functions (`body_steps`); `fast` dropped
    for a LOCAL's variable when its call ends, and after a Python FN or
    PROC and a star command. `do_until` takes the condition's value.
    Tested by `tests/micropython/koracli_compile_bbc.py` (every program
    both ways), every BBC BASIC test (now on compiled lines) and the
    smoke step `koracli basic compiled`.
  - [x] **8e2. The rest.** Arrays' elements (read and written, `+=` and
    `-=` too), the built-in functions, PRINT, WHILE/ENDWHILE, CASE, IF
    over several lines with its ELSE, ON GOTO and ON GOSUB, PROC and FN
    calls and LOCAL as Python. The closures and the Python share the
    helpers that work out values (the built-ins as functions of values,
    `_get1`/`_set1` for elements, `_Printer` for PRINT), and `call` takes
    its arguments' values; `basic.LineTranslator` gained WHILE and WEND
    (Classic BASIC's now too) and a line's globals made once. Tested by
    `koracli_compile_bbc.py`'s new programs (each both ways), every BBC
    BASIC test and the smoke step `koracli basic compiled` (now with a
    WHILE over an array).

Phase 8 is done.

## Working rules

- One PR per step, with its tests. Each PR updates `docs/koracli.md`,
  `features.yaml` (run `tests/check-features.py`) and this plan's status.
- Before pushing, the checks of `libc-plan.md`'s pre-push list apply
  (host tests, libc tests, userfs tests, a virt smoke run), plus the unix
  port's tests once 0a adds them.

## Open decisions

(Settled 2026-11-24: steps merge on green CI unless they need testing on a
Pi, kernel-built code included.)

- **Where things live on the userfs:** the library directory on
  `sys.path` (`sys:python` for now), the user's folder for wrappers and the
  startup file. (KoraCLI's own modules are in `sys:koracli`, decided
  2026-11-24.)
- **Freezing** KoraCLI's modules into the binary later (faster start), at the
  cost of editing them on the machine.
- **Which graphics layer is on top**, for the later layer (spec §10.2).
