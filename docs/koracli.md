# KoraCLI user reference

KoraCLI is the shell KoraOS starts in: a fullscreen prompt where you can type
Python, a line of BASIC or an OS command, and see what happens.

> **Status: KoraCLI is the shell (phase 1 done), and Classic BASIC runs,
> sharing its variables with Python, with SAVE, LOAD, RENUM and AUTO
> (phase 2).** KoraOS starts in it, with Python, BASIC and OS modes, OS
> commands from Python, and its own editor (`koracli` starts another one).
> This reference is written ahead of the implementation and grows
> with it: each section says whether what it describes works today or which
> step brings it. The
> design behind it is `project_doc/koracli-spec.md`, and the steps are in
> `project_doc/koracli-plan.md`. Every change to KoraCLI updates this page in
> the same pull request.

KoraCLI has three modes and two BASIC dialects, and they do not all follow the
same rules. Where a mode behaves differently from the others, this page says
so in a **Differences** note.

## The screen

*Works (steps 1b, 1d and 2a),* on a screen of KoraCLI's own, the one KoraOS
starts in: the top bar says `KoraCLI`, the bottom bar the mode (`PY`, `BAS`
or `OS`) and the function keys that do something there (F1 Help, F2 OS or
Back, F3 PY, F4 BAS, F5 to F8 for the program, and any you set up: see
[Startup and configuration](#startup-and-configuration)). Meta+M
switches between it and other programs' screens.

```
┌──────────────────────────────────────────────────────────────┐
│ KoraCLI                                                      │  top bar
├──────────────────────────────────────────────────────────────┤
│ >>> msg = "hello world"                                      │
│ >>> 10 PRINT msg$                                            │  text
│ >>> %RUN                                                     │
│ hello world                                                  │
│ >>> _                                                        │
├──────────────────────────────────────────────────────────────┤
│ PY | F1 Help  F2 OS  F3 PY  F4 BAS  F5 Run  F6 Save  F7 Load │  bottom bar
└──────────────────────────────────────────────────────────────┘
```

- The **top bar** shows the title.
- The **bottom bar** shows the current mode on the left (`PY`, `BAS` or
  `BBC` for BASIC mode in each dialect, `OS`) and the function keys that
  mean something in that mode.
- Nothing a program prints can overwrite the bars, not even a clear screen.
- Shift+PgUp and Shift+PgDn scroll back through the last 1000 lines.

KoraCLI runs on a screen of its own. Meta+M (Command+M on a Mac keyboard,
Win+M on a PC keyboard) switches between screens; when a program that opened
its own screen ends, you are back in KoraCLI.

## Modes

*Works: Python and OS modes (phase 1), BASIC mode in the Classic dialect
(phase 2) and in the BBC dialect (from step 3b).*

F3 switches to Python mode and F4 to BASIC mode. F3 does nothing in Python
mode; F4 in BASIC mode switches dialect (see [BASIC](#basic)). F2 goes to OS mode, and from there back to the language mode you
came from: you choose a language and keep it, and visit OS mode.

| Mode | Indicator | Prompt | An unprefixed line is |
|---|---|---|---|
| Python | `PY` | `>>>`, and `...` inside a block | Python |
| BASIC, Classic dialect | `BAS` | `READY.` after each command, no prefix on the input line | Classic BASIC |
| BASIC, BBC dialect | `BBC` | `>` | BBC BASIC |
| OS | `OS` | `$` | an OS command |

**Differences:** Classic BASIC's prompt is a status line, printed when a
command finishes, as on a C64; you type on the line below it. The other modes
put their prompt in front of the line you type.

### Prefixes in Python and BASIC modes

In Python mode and BASIC mode, the first character of the line you type at
the prompt decides where it goes:

| The line starts with | It goes to | Example |
|---|---|---|
| A digit | The BASIC program, as a program line (stored, not run) | `10 PRINT "HELLO"` |
| `!` | An OS command | `!dir` |
| `%` | The other language, for this line only | `%RUN` in Python mode, `%print(x)` in BASIC mode |
| Anything else | The current mode's language | `print("hi")`, `PRINT "HI"` |

Things to know:

- **A line that starts with a number is always a BASIC program line,** even
  in Python mode. It is stored without being checked; mistakes show when the
  program runs. A Python expression that starts with a number goes in
  parentheses: `(10 in s)`.
- **A number on its own deletes that program line:** `10`.
- **The prefixes count only on the line typed at the prompt.** Lines typed
  at `...` inside a Python block are Python, so a line such as `1, 2]` that
  closes a list is not a program line, and `%` means nothing there.
- **The exception is `!`:** inside a block it still works where a statement
  starts:
  ```
  >>> for f in files:
  ...     !cat {f}
  ```
- **OS mode has no prefixes at all.** Every line is an OS command; to type
  Python or BASIC, switch mode (F2 back, F3, F4).

## Python mode

*Works (steps 1b and 1c),* with the editing below.

KoraCLI's Python is MicroPython. Your code runs in a namespace of its own,
with `kora` there already; the expressions you type have their value
printed, as at Python's own prompt. ESC stops running code with
`KeyboardInterrupt`, and so does Ctrl+C; `input()` works as usual.

The same MicroPython also runs on its own: type `micropython` in the shell
for MicroPython's own REPL, on the shell's console, or `micropython
script.py args` to run a script (steps 0a and 0b). What it has, in KoraCLI
too:

- MicroPython v1.29.0's core language, with integers of any size, floats
  (double precision; `repr` gives the shortest form that reads back almost
  always, not always) and Unicode strings. Tracebacks give line numbers.
- MicroPython's line editor: Left, Right, Home, End, Backspace, Delete, Up
  and Down for the history, Tab to complete a name, and an indented block
  continued after `...` (auto-indent).
- Ctrl+D on an empty line ends it. Ctrl+E is paste mode, Ctrl+A and Ctrl+B
  the raw REPL and back (for tools).
- **Ctrl+C** raises `KeyboardInterrupt` in running code, `time.sleep` and
  `input()` included; at the prompt it drops the line. Code stuck where
  Python cannot see the break (a long calculation inside one call, such as
  `2 ** 100000000`) ends at a second Ctrl+C, as any program does.
- **Files:** `open(path, mode)` with `r`, `w`, `a`, `x`, `b` and `+`; read,
  readline, readlines, write, seek, tell, iteration by line, `with`. Paths
  are KoraOS's: relative, or with a volume or an assign (`sys:python/x.py`,
  `df0:notes.txt`).
- **Modules:** `import` finds `.py` files in `sys.path`: the script's
  directory (the current one at the REPL), then `sys:python`. Built in:
  `sys` (`argv`, `path`, `exit`), `math`, `gc`, `time` (`sleep`,
  `sleep_ms`, `sleep_us`, `ticks_ms`, `ticks_us`, `ticks_diff`, `ticks_add`;
  no wall clock yet), `os` and `kora`.
- **`os`:** `listdir`, `stat` (the type and the size; times are 0), `mkdir`,
  `rmdir`, `remove`, `rename`, `getcwd`, `chdir` and `sync`. A failure is
  `OSError` with the most likely error number: KoraOS does not say why a
  call failed yet.
- **`kora`:** `uptime()` (seconds since boot), `volumes()` (a `(device,
  label, boot, read_only)` tuple each) and `assigns()` (a `(name, target)`
  tuple each). Running commands comes with OS mode; memory and machine code
  (`peek`, `poke`, `call`, `kora.machine`) and GPIO (`pin`) are under
  Machine access.
- The heap grows as a program needs it and shrinks again. A script's exit
  code is 0, 1 for an exception, 130 for an uncaught `KeyboardInterrupt`, or
  what `sys.exit()` gave.

- An indented block continues on the next line with the `...` prompt.
- One blank line inside a block stays part of it, so a function can contain
  blank lines.
- Two blank lines in a row end the block and run it. Ctrl+Enter runs it at
  once.
- PgUp and PgDn go back and forward through history a whole block at a time.
- ESC interrupts running Python code with `KeyboardInterrupt`.

**Differences from desktop Python:** the prompt accepts the prefixes above,
which are not Python. They work only at the prompt: `.py` files are plain
Python, and in them you call `kora.run` and `kora.capture` instead of `!`.

## OS commands

*Works (steps 1c and 1d),* in Python mode and in code, as below; the old
shell's built-ins (`cd`, `kill`, ...) are wrappers, so `!cd docs` works
too. Wrappers defined in the startup file are there at every start
([Startup and configuration](#startup-and-configuration)). Background jobs
are job objects (step 7a), their output comes above the line you are
typing (7b), and `fg` brings one to the front (7c).

### Running and capturing

| You type | What happens |
|---|---|
| `!cmd args` | The command runs, its output appears on the screen, and KoraCLI waits for it to end. Nothing more is printed; the exit status is in `kora.status`. |
| `out = !cmd args` | The output is captured into `out` instead. |

A captured result is a string with extras: `out.status` (the exit code),
`out.lines` (the output split into lines) and `out.stderr` (the error
output). Commands that have a Python wrapper may return richer objects:
`files = !dir` gives file objects, so `files[0].name` works (below).

#### Objects from the built-in commands

*Works (step 8a).* `dir`, `volumes`, `assign`, `jobs` and `pwd` give
Python objects. `!dir` (or `dir` in OS mode) shows them as a listing, and
`x = !dir` keeps them:

```
>>> !dir docs
notes/                    (dir)
a-long-file-name.txt         42
1 file, 42 bytes, 1 directory
>>> files = !dir docs
>>> files[1].name, files[1].size
('a-long-file-name.txt', 42)
>>> !cat {files[1:]}
```

| Command | Gives |
|---|---|
| `dir [path]` | A list of `File`s: `.name`, `.path`, `.size` (0 for a directory) and `.dir`, the directories first, each group by name. In code, `kora.files(path)` |
| `volumes` | A list of `Volume`s: `.device` (`"df0"`), `.label`, `.boot`, `.read_only` |
| `assign` | A list of `Assign`s: `.name`, `.target`, `.fixed` |
| `jobs` | A list of the jobs still running (see Job objects) |
| `pwd` | The current directory, a str |

A list shows as the lines the command printed before, so OS mode looks
the same. An object's `str` is what names it as an argument (a `File`'s
path, a `Volume`'s `df0:`), so `{files}` gives their paths. `ls` stays
the program it was, its plain list of names. KoraOS keeps no dates for
files, so neither do `File`s.

A program that needs the whole display opens a screen of its own and you come
back to KoraCLI when it ends.

### Finding the command

1. A **wrapper** in `kora.cmd` (`!dir` runs `kora.cmd.dir`). A Python
   variable called `dir` never hides it.
2. A **program in `c:`**.
3. An **explicit path** (`!/bin/randombin`) runs that program directly,
   skipping wrappers.

### Arguments

- Bare words are strings; quote an argument that contains spaces.
- `{expr}` puts a Python value in the command line:
  - a list or tuple gives one argument per element: `!cat {files}`;
  - any other value gives one argument, never split, even if it contains
    spaces;
  - inside a word the value joins it: `file{n}.txt` is one argument;
  - `{{` and `}}` are literal braces.
- `< in.txt`, `> out.txt` and `>> out.txt` redirect input and output to
  files.

**Differences:** `{expr}` works in Python and BASIC modes only, not in OS
mode.

### Pipes

*Works (steps 8b1 and 8b2).* `a | b` gives what `a` gives to `b`, in OS
mode and after `!`:

```
$ ls | grep txt
notes.txt
README.TXT
$ dir | sort -r size | head 3
>>> big = !dir | sort -r size | head 3
>>> big[0].name
```

- From a **wrapper** to a wrapper, the object itself passes: `dir | grep
  txt` gives `File`s, shown as `dir` shows them.
- From a **program**, its output passes as text (`ls | sort`). Its error
  output still goes to the screen, and `kora.status` is its status.
- **Into a program**, a wrapper's result passes as text, the lines it
  shows (`dir | cat`), and a program's output as it comes: programs next
  to each other run together, each one's output the next one's input
  (`ls | cat | cat`). A program waits while the next has not read what it
  wrote. When the writer ends, the reader's input ends; when the reader
  ends first, the writer's writes fail and it gets a break, as Ctrl+C
  gives it. KoraCLI waits for them all; `kora.status` is the last one's,
  and Ctrl+C breaks them all.
- A pipeline's programs run on KoraCLI's core, unless `@N` puts them all
  on core N. KoraCLI passes on every write, and the kernel wakes a
  program on another core only at that core's next tick (up to 10 ms),
  so a pipeline spread over the cores would wait that long for each
  line.
- `< file` gives the file's text to the first command, a program or a
  wrapper that reads a pipe (`grep apple < notes.txt`); `> file` and `>>
  file` write what the last one gives, as it would be shown.
- `&` runs the programs at the end of a pipeline in the background, as
  one job (`ls | cat &`): what comes before them runs first, in front.
  The job's number is the last program's; killing it ends the others.
  A pipeline that ends with a wrapper cannot run in the background.

The filters are built in, and work on text lines and on objects alike;
they give what they kept as it came (`File`s stay a listing of files):

| Filter | Keeps |
|---|---|
| `grep [-v] text` | the items whose line contains `text`, in any case (`-v`: the others). A `File`'s line is its name; plain text, no patterns |
| `head [n]`, `tail [n]` | the first or last `n` items (10) |
| `sort [-r] [field]` | all of them, sorted by their line, or by a field (`dir \| sort size`); `-r` the other way |
| `wc` | how many lines, words and characters (`.lines`, `.words`, `.chars`) |

A wrapper of your own reads a pipe when it is registered with `pipe=True`
(see [Wrappers](#wrappers-new-commands-in-python)).

### Background jobs and cores

These words at the very end of the line change how the program runs:

| Suffix | Meaning | Example |
|---|---|---|
| `&` | Run in the background; the prompt comes back at once | `!render scene.k &` |
| `@N` | Run on CPU core N | `!render scene.k @2` |

They can be combined in either order (`@2 &`). Only a word of its own counts,
so `bob@example.com` is an ordinary argument. A program stays on the core it
started on. `kill` ends a background job, `jobs` lists the ones still
running, and `fg` brings one to the front.

KoraCLI prints the job's number (its pid) when it starts (`[12] started`),
and `[12] done, exit 0` at the next prompt after it ends.

#### A job's output

*Works (step 7b).* A background job's output (stdout and stderr) goes to
KoraCLI, not straight to the screen:

- **At the prompt** each line it writes is printed above the line you are
  typing, which is drawn again under it, with the cursor where it was. A
  line shows once it is whole (its newline written); the last one, without
  a newline, when the job ends.
- **While a command runs** (Python code, a BASIC program, a program in
  front) the lines wait, and come at the next prompt, before the `done`
  lines.
- **In the full-screen editor**, while the cursor is out on the screen, they
  wait for it to come back into the block.
- A job's writes are answered once KoraCLI has shown them, as a console
  answers once it has drawn. KoraCLI keeps up to 64 KB that it has not shown
  yet; past that the job waits, as on a console that is not keeping up.
- `job.output` keeps what it wrote, the last 64 KB.

A program started from a script run with `micropython` (not KoraCLI)
writes to the screen directly, unless the script calls
`kora.serve_jobs()`.

#### A job's input and `fg`

*Works (step 7c).* A background job's input comes from KoraCLI too, not
straight from the keyboard. When it reads, it waits, and KoraCLI says so
once, above the prompt: `[12] waiting for input  ask.py`. `job.fg()` (or
`fg` in OS mode) brings the job to the front until it ends:

- what it wrote and KoraCLI has not shown yet comes first, its last line
  too even without a newline (a question it asks, say);
- what it writes then goes straight to the screen (not into `job.output`),
  and the keys you type are its input, a whole line at a time unless it
  asks for raw keys;
- Ctrl+C is its break (which ends it unless it handles breaks), as for a
  program run in front;
- when it ends, the prompt comes back with its exit status, which is not
  reported again at the next prompt; it is also in `kora.status`.

The other jobs' output waits meanwhile, as while any command runs. A job in
front stays there until it ends: there is no key that sends it back to the
background. While in the background, a job's requests to change the console
(its mode, ESC as a break) wait for `fg` with its reads; others (a font, a
bar, the screen's size) are refused.

#### Job objects

*Works (step 7a).* `job = !cmd &` keeps the job, a `kora.Job`, and so does
`kora.run(..., background=True)` in code:

| | |
|---|---|
| `job.pid`, `job.command` | Its number and its command line |
| `job.running` | `True` until it ends |
| `job.status` | Its exit status once it has ended, `None` until then |
| `job.wait()` | Waits for its end and gives its status; Ctrl+C stops waiting, and the job goes on |
| `job.kill()` | Ends it: `True`, or `False` if it had ended already |
| `job.output` | What it wrote, stdout and stderr in order (the last 64 KB; step 7b) |
| `job.waiting` | `True` while it waits to read its input (step 7c) |
| `job.fg()` | Brings it to the front until it ends, and gives its status (step 7c) |
| `kora.jobs()` | The jobs still running, the first started first |

Shown at the prompt, a job reads `[12] running  render scene.k` (`[12]
waiting for input  ...` while it waits to read), then `[12]
done, exit 0  render scene.k`. A job you waited for, brought to the front or killed is not reported
at the prompt again: you have its status. `!cmd &` alone keeps nothing and
gives nothing back (`[12] started` says it went).

**Differences:** in BASIC mode `!cmd &` runs it in the background too;
BASIC has no job objects, but `%j = !cmd &` keeps one in Python, and `!jobs`
`!fg 12` and `!kill 12` work. In OS mode `jobs` lists the jobs, `fg [pid]`
brings one to the front (with no pid, the last started that waits for
input, else the last started; then `[12] exited with 0`) and `kill <pid>`
ends one.

**Today:** Ctrl+C while a program runs in front is passed on to it, which
ends it unless it handles breaks; ESC is the program's own key. Keys typed
while a program runs, and not read by it, reach the prompt afterwards.

### In Python code

`!` exists only at the prompt. In `.py` files, and in your own wrappers:

| At the prompt | In code |
|---|---|
| `!cmd a b` | `kora.run("cmd", "a", "b")`, which returns the exit status |
| `out = !cmd a b` | `out = kora.capture("cmd", "a", "b")` |
| `!cmd &` and `!cmd @2` | `background=True` (which gives a job), `core=2` |
| `< in.txt`, `> out.txt`, `>> out.txt` | `stdin="in.txt"`, `stdout="out.txt"`, `append=True` |
| `!ls \| grep txt` | `kora.cmd.grep("txt", input=kora.capture("ls"))` |

### Wrappers: new commands in Python

A wrapper is a Python function registered as a command:

```python
@kora.cmd.register
def randombin(*args):
    return parse(kora.capture("/bin/randombin", *args))
```

Calling the program by its full path keeps the wrapper from calling itself.
At the prompt, `!randombin` shows what the wrapper returns (unless that is
`None`); `x = !randombin` keeps it. `kora.cmd.names()` lists the wrappers,
and `kora.cmd.unregister("name")` takes one away.

A wrapper that reads a pipe is registered with `pipe=True`. After a `|`,
or with `< file`, it is called with `input=`, what came before it: a
wrapper's object, or a program's output or a file's text as a str.

```python
@kora.cmd.register(pipe=True)
def upper(*args, input=None):
    return str(input).upper()
```
Wrappers kept in your folder are loaded by the startup file at every start.
They are KoraCLI's only extension mechanism: there is no separate shell
scripting language.

## OS mode

*Works (step 1d).* F2 switches to it from Python or BASIC mode, with the `$` prompt, and every line
runs as a command, read as `!` reads one but without `{expr}`; a backslash
takes the next character as it is (`my\ file.txt`), as quotes do. As the
shell before KoraCLI did, each command's end is reported (`[12] exited with
0`), a background job's start and end too (`[13] started`, `[13] done,
exit 0`), and Ctrl+C at the prompt drops the line (`^C`). KoraCLI starts in
Python mode: F2 once for OS mode, F2 again to go back.

A plain command shell with the `$` prompt: every line is an OS command, found
and run as with `!` above, with the same `&`, `@N` and redirection.

- `cd`, `pwd`, `dir`, `volumes`, `sync`, `assign`, `jobs`, `fg`, `kill`, `help` and
  `exit` are built in. `help` lists the commands; `help word` is help on a word, as in
  the other modes (see [Help](#help)).
- A volume or assign name on its own (`dh0:`) changes directory.
- Pipes and the filters `grep`, `head`, `tail`, `sort` and `wc`, as with
  `!` (see [Pipes](#pipes)).

**Differences:** no prefixes, no line numbers and no `{expr}`. OS mode is not
for scripting: use Python mode for that.

## BASIC

*Works: Classic BASIC (phase 2) and BBC BASIC (phase 3).*

BASIC mode uses one of two dialects at a time, Classic BASIC when KoraCLI
starts. F4 pressed in BASIC mode switches dialect while no program is in
memory, saying `BBC BASIC` or `Classic BASIC`; with a program in memory, it
stays and says to `NEW` or `SAVE` first. `LOAD` (or BBC BASIC's `CHAIN`)
of a file saved in the other dialect asks `Switch to BBC BASIC? (y/N)` (or
Classic BASIC): yes clears the program in memory, switches, and loads the
file (and runs it, for `CHAIN`); anything else leaves things as they were.

| | Classic BASIC | BBC BASIC |
|---|---|---|
| Modelled on | Commodore 64, with GW-BASIC's and MSX's additions | BBC BASIC V (Acorn Archimedes) |
| Prompt | `READY.`, after each command | `>`, before the input line |
| Keywords | Any case | Capitals only, so a word in small letters is always a name; abbreviations such as `P.` (PRINT) are stored in full |
| Case of names | Not case-sensitive | Case-sensitive |
| Variable names | The whole name counts | The whole name counts |
| A variable not yet set | 0 or `""` | `No such variable`, except `A%` to `Z%` (always there, kept by `RUN` and `CLEAR`) |
| Hex numbers | `&HFF` | `&FF` |
| Calling Python | `SYS "name", args` | `SYS "name", args`, or `PROCname` / `FNname` when the program does not define them |
| Errors | `?SYNTAX ERROR IN 10` | `Mistake at line 10`, with BBC BASIC V's `ERR` numbers |
| Numbers printed | A sign or a space before, a space after | Right-aligned in fields of ten, until a `;` |
| OS commands | `!` | `!`, or `*` as a star command (`*CAT`, `*DIR`), and `OSCLI` for one built as a string |
| Numbers | 9 digits | Reals are doubles (a BBC's have 5 bytes), so the last digits may differ; `%` integers are 32 bits |

**Differences from the originals:** both dialects follow their models'
syntax and keywords but are not exact copies. What a BBC BASIC manual says
applies, though old programs are not promised to run unchanged. On a C64 only the first two
characters of a variable name count (`SCORE` and `SC` are the same
variable); in KoraCLI the whole name counts.

### Commands

| Command | What it does | Status |
|---|---|---|
| `RUN [line]` | Clears BASIC's variables and runs the program (from `line`) | Works |
| `LIST [range]` | Lists the program: `LIST 10-50`, `LIST -50`, `LIST 10-`, `LIST 10` | Works |
| `NEW` | Clears the program and BASIC's variables | Works |
| `CONT` | Continues after ESC or `STOP`, unless the program was changed | Works |
| `CLR` | Clears the variables, keeping the program | Works |
| `SAVE "name"`, `LOAD "name"` | Saves and loads `.BAS` files (see [Files](#files)) | Works |
| `RENUM [start[,step]]` | Renumbers the program, 10 and 10 by default | Works |
| `AUTO [start[,step]]` | Numbers lines for you as you type, 10 and 10 by default | Works |
| `HELP [word]` | Help on a keyword or a Python name; alone, the overview (see [Help](#help)) | Works |

Any other statement typed without a line number runs at once:
`PRINT 2+2`. A `GOTO` typed that way runs the program from that line,
keeping its variables.

ESC stops a running program with `BREAK IN 20`; `CONT` carries on from
there. Ctrl+C does the same.

In Python mode, `%` runs a line of BASIC (`%RUN`, `%LIST`), without the
`READY.`; in BASIC mode, `%` runs a line of Python (`%print(x)`), and `!`
an OS command, as in Python mode.

### Lines compiled to Python

*Works in Classic BASIC (steps 8d1 and 8d2) and in BBC BASIC (steps 8e1
and 8e2).*

The first time a line runs, BASIC turns it into Python and keeps the
result until the line changes, so a program runs faster from its first
run on, and a loop much faster. Nothing else changes: the same output,
errors, `CONT`, ESC and variables shared with Python.

- **What is written as Python in Classic BASIC:** expressions, assignments, array
  elements, the built-in functions (all but `FRE`, `POS`, `PEEK`, `PIN`,
  `POINT` and `USR`), `IF`, `GOTO`, `GOSUB`, `RETURN`, `ON GOTO`,
  `ON GOSUB`, `FOR`, `NEXT`, `WHILE`, `WEND`, `PRINT`, `END` and `STOP`. A
  loop inside one line (`FOR`, `WHILE`, or a `GOTO` back to its own line)
  goes round without leaving it. Every other statement (`INPUT`, `READ`,
  `DEF FN` and its `FN` calls, graphics, sound...) runs as before from the
  compiled line.
- **What is written as Python in BBC BASIC:** expressions (integers stay
  32-bit integers, wrapping as before, and reals stay reals), array
  elements, the built-in functions (all but `GET`, `GET$`, `EVAL`,
  `INKEY`, `INKEY$`, `PIN`, `ADVAL`, `USR` and `POINT`), `=`, `+=` and
  `-=`, `IF` on one line and over several, `GOTO`, `GOSUB`, `RETURN`,
  `ON GOTO`, `ON GOSUB`, `FOR`, `NEXT`, `REPEAT`, `UNTIL`, `WHILE`,
  `ENDWHILE`, `CASE`, `PRINT`, `PROC` and `FN` calls, `LOCAL`, `END` and
  `STOP`. `FOR`, `REPEAT` and `WHILE` loops inside one line go round
  without leaving it, and procedures' and functions' bodies run compiled
  too. Every other statement (`DIM`, `INPUT`, `READ`, indirection,
  graphics, sound...) runs as before from the compiled line.
- **Variables:** BASIC keeps the values (and arrays) it reads while no
  Python runs, and writes every assignment to Python's namespace at once,
  as before. It reads Python's values again at each line typed, after a
  `SYS`, a BBC `PROC` or `FN` that calls Python, or a star command (a
  wrapper is Python), and a variable a procedure made `LOCAL` when it
  ends.
- **Switching it off:** `config.compile_basic = False` (from BASIC,
  `%config.compile_basic = False`) runs lines as before, to compare.

How much faster depends on the program. On the host, the time each loop
takes compiled, against the time it takes as before:

| Loop | Classic BASIC | BBC BASIC |
|---|---|---|
| `FOR` in one line, adding | a quarter | a quarter |
| `FOR` over several lines | a half | a half |
| `GOTO` back to its own line | a quarter | a quarter |
| `REPEAT` in one line | | a fifth |
| `WHILE` in one line | a third | a third |
| over an array | a half | a half |
| `SQR` and `STR$` in a loop | | a half |
| `IF` over several lines, `CASE` | | two thirds |
| `PRINT` | | four fifths |
| a `PROC` call | | five sixths |

String functions gain least: their time goes in making the strings, and
a procedure call in setting up and ending the call.

**A difference from before:** `EXP` of a number too big is `?OVERFLOW
ERROR` (it stopped KoraCLI's BASIC with a Python error).

### Classic BASIC

Statements:

| | |
|---|---|
| Output and input | `PRINT` (or `?`) with `;`, `,` (zones of 10 columns), `TAB(n)` and `SPC(n)`; `INPUT ["prompt";] a, b$`; `GET a$` (a key, or `""` when none is waiting); `CLS` |
| Variables | `LET` (optional), `DIM a(10, 5)`, `SWAP a, b`, `CLR`; `DEF FNname(x) = expression` |
| Flow | `GOTO`, `GOSUB` and `RETURN`, `ON n GOTO` / `ON n GOSUB`, `IF ... THEN ... ELSE ...` (THEN or ELSE may be a line number), `FOR ... TO ... STEP` and `NEXT [i, j]`, `WHILE` and `WEND`, `END`, `STOP` |
| Data | `DATA`, `READ`, `RESTORE [line]` |
| Python | `SYS "name", args` (see Calling Python from BASIC) |
| Memory and GPIO | `POKE a, v`, `WAIT a, mask[, xor]`, `SYS a[, args]`, `PIN n = v`, `PIN n OUT`, `PIN n IN [UP \| DOWN]` (see Machine access) |
| Graphics | `SCREEN`, `PSET`, `PRESET`, `LINE`, `CIRCLE`, `PAINT`, `DRAW`, `COLOR`, `PALETTE`, `CLS [n]` (see Graphics in Classic BASIC) |
| Others | `REM` or `'`, `RANDOMIZE [n]` |

Functions: `ABS`, `ATN`, `COS`, `EXP`, `INT`, `LOG`, `RND`, `SGN`, `SIN`,
`SQR`, `TAN`; `ASC`, `CHR$`, `HEX$`, `INSTR([start,] s$, t$)`, `LEFT$`,
`LEN`, `MID$`, `RIGHT$`, `SPACE$`, `STR$`, `STRING$(n, c)`, `VAL`; `FRE`,
`POS`, `INKEY$`; `PEEK(a)`, `USR(a[, args])` and `PIN(n)`; `POINT(x, y)`
and `POINT(n)`; and the clock
`TI` (sixtieths of a second) and `TI$` (`"HHMMSS"`, which can be set).

Operators, from the tightest: `^`; unary `-`; `*` and `/`; `\` (integer
division); `MOD`; `+` and `-` (`+` joins strings); `=`, `<>`, `<`, `>`,
`<=`, `>=`; `NOT`; `AND`; `OR` and `XOR`. A comparison is -1 when true and
0 when false, and `AND`, `OR` and `NOT` work on the bits of whole numbers.

Variables: `name` holds a number, `name%` a whole number, `name$` a string,
and they are different variables (`A`, `A%`, `A$`); a variable not yet set
is 0 or `""`. An array used without `DIM` has indices 0 to 10.

Keywords need no spaces where only a keyword can stand: `FORI=1TO10:PRINTI`
works. Elsewhere a word is a name, so a name may contain or start with a
keyword (`TOTAL`, `FORMAT`, `NOTE`), except that a name cannot start with
`FN` (a function call), nor with `REM` or `DATA` at a statement's start.

Numbers print as a C64 prints them: a space or a minus sign before, a space
after, up to 9 digits, no 0 before the point (`.5`), and E notation below
.01 and from 1E9 (`1E-03`, `1.23456789E+09`). A program's mistakes show
when the line runs: `?SYNTAX ERROR IN 10`.

**Differences from the C64:**
- The whole name counts, and keywords inside names are left alone (above).
- From GW-BASIC and MSX: `ELSE`, `WHILE`/`WEND`, `'` remarks, `INKEY$`,
  `&H` hex numbers, `HEX$`, `INSTR`, `SPACE$`, `STRING$`, `SWAP`, `MOD`,
  `\`, `XOR`, `CLS` and `RANDOMIZE`; GW-BASIC's graphics (see Graphics
  in Classic BASIC).
- Numbers are 64-bit floating point (16 digits inside, 9 printed), and
  whole numbers (`%`, `AND`, `OR`, `NOT`) 32 bits, not 16. Strings have no
  length limit, and `CHR$` takes any Unicode character.
- `GET` gives the C64's codes for Return (13), Delete (20), Home (19) and
  the cursor keys (17 down, 145 up, 29 right, 157 left); other keys give
  their character.
- `SYS "name"` calls Python, and `SYS` with an address runs machine code;
  `PEEK`, `POKE`, `WAIT` and `USR` reach the machine's memory, and `PIN`
  its GPIO pins (see Machine access for how they differ from the C64's). Not there: the C64's screen
  codes in strings (colours, cursor moves), and `ST`.

### BBC BASIC

*Works (steps 3b to 3e): the statements, the constructs over several lines,
procedures and functions, error handling, star commands and files below.*

BBC-inspired, modelled on BBC BASIC V: what a BBC BASIC manual says
applies, though old programs are not promised to run unchanged.

Statements:

| | |
|---|---|
| Output and input | `PRINT` with `;`, `,` (fields of `@%`'s width, 10), `'` (a new line), `~` (the next number in hex), `TAB(x)`, `TAB(x, y)` and `SPC(n)`; `INPUT ["prompt"[,]] a, b$`, `INPUT LINE a$`; `CLS` |
| Variables | `LET` (optional), `+=` and `-=`, `DIM a(10, 5)`, `DIM P% n` (bytes), `SWAP a, b`, `CLEAR`, `TIME = n` |
| Flow | `GOTO` and `GOSUB` (to a line number or an expression), `RETURN`, `ON n GOTO` / `ON n GOSUB` with `ELSE`, `IF ... [THEN] ... ELSE ...` on one line (THEN or ELSE may be a line number), `FOR ... TO ... STEP` and `NEXT [i, j]`, `END`, `STOP` |
| Over several lines | `IF ... THEN` ending its line, then `ELSE` and `ENDIF`; `CASE ... OF` ending its line, then `WHEN a, b:`, `OTHERWISE` and `ENDCASE`; `REPEAT` ... `UNTIL`; `WHILE` ... `ENDWHILE` |
| Procedures and functions | `DEF PROCname(a, b$)` ... `ENDPROC`, called as `PROCname(1, "x")`; `DEF FNname(x)` ... `= value`, or `DEF FNname(x) = expression` on one line; `LOCAL a, b$`; `RETURN` before a parameter (`DEF PROCswap(RETURN a, RETURN b)`) |
| Errors | `ON ERROR statements`, `ON ERROR LOCAL statements`, `ON ERROR OFF`; `LOCAL ERROR`, `RESTORE ERROR`; `ERROR number, "message"`; `REPORT` |
| Data | `DATA` (to the line's end), `READ`, `RESTORE [line]` |
| OS commands | `*command` as a line's first statement (`*CAT`), `OSCLI "command"` for one built as a string |
| Memory and Python | `?a`, `!a`, `\|a` and `$a` read and assigned, `CALL a`, `PIN n = v`, `PIN n OUT`, `PIN n IN [UP \| DOWN]`, `SYS "name", args` (see Machine access and Calling Python from BASIC) |
| Graphics | `MODE`, `GCOL`, `COLOUR`, `CLG`, `ORIGIN`, `PLOT`, `MOVE`, `DRAW`, `POINT`, `FILL`, `LINE`, `CIRCLE`, `ELLIPSE`, `RECTANGLE`, `VDU` (see Graphics in BBC BASIC) |
| Others | `REM` |

Commands: `SAVE "name"`, `LOAD "name"` and `CHAIN "name"` (load, then
run; see [Files](#files)), `RENUMBER [start[,step]]` and `AUTO
[start[,step]]` (as Classic BASIC's RENUM and AUTO), `LISTO n` (1, the
default, a space after the line number; 2 the constructs' insides
indented; 3 both), `RUN`, `LIST` (`LIST 20`, `LIST 20,50`, `LIST 20,`, `LIST ,50`),
`NEW`, and `CONT`, which BBC BASIC does not have.

Functions: `ABS`, `ACS`, `ASN`, `ATN`, `COS`, `DEG`, `EXP`, `INT`, `LN`,
`LOG` (base 10), `RAD`, `SGN`, `SIN`, `SQR`, `TAN`, `PI`, `RND`, `RND(n)`;
`ASC`, `CHR$`, `INSTR(s$, t$[, start])`, `LEFT$(s$[, n])`, `LEN`,
`MID$(s$, start[, n])`, `RIGHT$(s$[, n])`, `STR$`, `STR$~`,
`STRING$(n, s$)`, `VAL`, `EVAL`; `TRUE`, `FALSE`; `GET`, `GET$` (they wait
for a key), `INKEY(t)` and `INKEY$(t)` (wait up to `t` hundredths of a
second; -1 or `""` when none came), `POS`, `COUNT`, `TIME` (hundredths of a
second), `ERR`, `ERL`, `REPORT$`, `USR`, `PIN`, `POINT(x, y)`. A function of one argument
needs no brackets: `SIN X`, `LEN A$`.

Operators, from the tightest: unary `-`, `+`, `NOT`, the indirection
operators (`?`, `!`, `|`, `$`; `P%?1` and `P%!4` after a variable) and the functions;
`^`; `*`, `/`, `DIV`, `MOD`; `+` and `-` (`+` joins strings); `=`, `<>`,
`<`, `>`, `<=`, `>=`, `<<`, `>>`, `>>>`; `AND`; `OR`, `EOR`. So `NOT A = B`
is `(NOT A) = B` and `-2^2` is 4, as on a BBC. A comparison is -1 when
true and 0 when false.

Numbers: `&FF` is hex and `%1010` binary. Whole numbers that fit in 32 bits
are integers (`%` variables, `7 DIV 2`, `1 + 2`); `+` and `-` on integers
wrap at 32 bits, `*` gives a real when the result does not fit, and `/` and
`^` always give reals. Reals print in `@%`'s format, nine digits by
default, with an exponent from 1E9 and below 0.1 (`1.23456789E9`, `5E-2`).

The constructs over several lines nest, and are matched when they run:
an `IF ... THEN` whose condition is false goes on after its `ELSE` or
`ENDIF`, a `CASE` after the first `WHEN` with an equal value (or
`OTHERWISE`, or `ENDCASE`), and a `WHILE` whose condition is false after
its `ENDWHILE`, which is why `WHILE` may run its body no times and
`REPEAT` always runs it once. They may be on one line too
(`REPEAT X%+=1: UNTIL X%>4`), and a statement may follow `REPEAT`,
`WHEN`, `OTHERWISE` or `ELSE` without a colon (`REPEAT UNTIL GET`). A
construct left open is `Missing ENDIF`, `Missing ENDCASE` or `Missing
ENDWHILE`.

```
10 FOR N%=1 TO 3
20   CASE N% OF
30   WHEN 1: PRINT "one"
40   WHEN 2
50     IF TRUE THEN
60       PRINT "two"
70     ENDIF
80   OTHERWISE PRINT "more"
90   ENDCASE
100 NEXT
```

A procedure or function is found by its `DEF`, the first statement of a
line, wherever it is; reached as the program runs, a `DEF` line is skipped,
so the definitions usually follow an `END`. Parameters and `LOCAL`
variables are the call's own: what they held before comes back when it
ends, in BASIC and in Python's namespace, and a `RETURN` parameter's value
goes back into the variable passed. Loops left open inside a call end with
it. Functions may call themselves (`DEF FNfact(n)`, `IF n <= 1 THEN = 1`,
`= n * FNfact(n - 1)`). A `PROC` or `FN` the program does not define calls
Python's function of that name (see [Calling Python from
BASIC](#calling-python-from-basic)).

```
10 PRINT FNfact(10)
20 PROCgreet("Ada")
30 END
40 DEF FNfact(n)
50 IF n <= 1 THEN = 1
60 = n * FNfact(n - 1)
70 DEF PROCgreet(n$)
80   LOCAL t$: t$ = "Hello, " + n$
90   PRINT t$
100 ENDPROC
```

`ON ERROR` sets the rest of its line as the handler: when an error comes,
`ERR`, `ERL` and `REPORT$` tell which, where and what, and the handler runs,
forgetting the loops, subroutines and calls that were running. `ON ERROR
LOCAL` keeps them, and inside a procedure `LOCAL ERROR` first keeps the
handler in use, to come back when the procedure ends. ESC is an error too
(`ERR` 17), so a handler can catch it; ESC pressed again within a second
stops the program anyway. A handler lasts while its program runs.

Keywords are capitals only: `print` is a variable. Where only a keyword can
stand they need no spaces (`FORI=1TO10:PRINTI`), as in Classic BASIC.
Abbreviations are written in full when the line is stored: `P."HI":G.10`
lists as `PRINT"HI":GOTO10`. Errors are BBC BASIC V's (`No such variable at
line 20`), with its numbers; ESC stops a program with `Escape at line 20`,
`STOP` with `STOP at line 20`, and `CONT` goes on.

**Differences from BBC BASIC V:**
- Reals are 64-bit doubles, not 5-byte floats, so the last digits may
  differ; strings have no length limit; `CHR$` takes any Unicode character.
- Keywords inside names are left alone where a name can stand (a BBC reads
  `PRINTER` as `PRINT ER` everywhere).
- `GET` gives a BBC's codes for Return (13), Delete (127) and the cursor
  keys (136 left, 137 right, 138 down, 139 up). `INKEY` with a negative
  number (a key scan) gives -1. `EVAL` takes numeric expressions only.
- `CONT` is KoraCLI's; it cannot go back into a `PROC` or `FN` that a
  break or `STOP` left. A name starting with `PROC` or `FN` is a call.
  Parameters are variables, not arrays. A `PROC` or `FN` the program does
  not define is Python's, not a mistake.
- Star commands are KoraOS's commands, run as OS mode runs them: `*CAT` (or
  `*.`) is `ls`, `*DIR` `cd`, `*TYPE` `cat`, `*DELETE` `rm`, `*RENAME`
  `mv`, `*COPY` `cp` and `*CDIR` `mkdir`; any other runs as typed (`*echo
  hi`). As on a BBC, `*` must start the line; mid-line, use `OSCLI`.
- Files are text, as Classic BASIC's (`.BAS`, a header line). `LOAD` in a
  program ends it with the new one in memory; `CHAIN` runs it, keeping
  only `A%` to `Z%`. A file's mistakes are `Bad program`, a missing file
  `File not found` (`ERR` 214).
- `LISTO` has KoraCLI's two options; BASIC V's others (splitting at
  colons and the like) are not there.
- Not there yet: `ENVELOPE` and the inline assembler.

### Files

*Works (step 2c), in Classic BASIC.*

```
READY.
SAVE "HELLO"
SAVING HELLO
READY.
LOAD "HELLO"
SEARCHING FOR HELLO
LOADING
READY.
```

- **Programs are plain text,** as `LIST` shows them, in the current
  directory or wherever the name says (`SAVE "df0:GAME"`). `.BAS` is added
  when the name has no extension. The name is any string expression
  (`SAVE N$`), and a C64's `,8` or `,8,1` after it is accepted and ignored.
- **The file's first line records the dialect:** `0 REM
  !KoraBasic:Classic`, written by `SAVE` (`0 REM !KoraBasic:BBC` in BBC
  BASIC). The header belongs to the file only: `LOAD` takes it away, so
  `LIST` never shows it and a program's own line 0 stays its own. A file
  without a header loads in the dialect in use; one saved in the other
  dialect asks to switch (see [BASIC](#basic)), and one naming a dialect
  KoraCLI does not have is `?UNKNOWN DIALECT ERROR`.
- **`LOAD` replaces the program and clears BASIC's variables,** as `NEW`
  does. In a program it chains, as on a C64: the new program runs from its
  start with the variables kept.
- **A file written by hand** may have blank lines and keywords in any case.
  A line without a number, or one past 63999, is `?FILE DATA ERROR`, and
  the program in memory stays as it was.
- **Errors:** `?FILE NOT FOUND ERROR`, `?MISSING FILE NAME ERROR`, and
  `?WRITE ERROR` when the file cannot be written (an SD card or USB drive
  is read-only in a normal build; the ramdisk and a writable VirtIO disk
  are not). `SAVE` syncs the volume, so a failure shows there.
- `SAVING` and `SEARCHING FOR` show when the command is typed, not in a
  program.

### RENUM and AUTO

*Works (step 2c).*

- **`RENUM [start[,step]]`** numbers the lines from `start`, `step` apart,
  and changes the line numbers that `GOTO`, `GOSUB`, `ON`, `THEN`, `ELSE`,
  `RESTORE` and `RUN` name (also `GOTO30` written without a space). Line 0
  never moves. A `GOTO` to a line that is not there stays as it is, with a
  warning: `?UNDEF'D STATEMENT 99 IN 30`. Line numbers past 63999 are
  `?ILLEGAL QUANTITY ERROR`, and nothing changes.
- **`AUTO [start[,step]]`** types each line's number for you: the prompt
  shows `10 `, and after each program line, the next. Where a line is
  there already it is shown, to change or keep. Enter on the number alone,
  Ctrl+C, or a line that is not a program line ends `AUTO`; typing another
  number goes on from there.

**Differences:** a C64 has neither; they are GW-BASIC's. GW-BASIC marks a
line already there with `*` and ends `AUTO` only with Ctrl+C; KoraCLI
shows the line, since its editor can change it.

## Variables shared by Python and BASIC

*Works (step 2b), in Classic BASIC;* BBC BASIC comes in phase 3.

Python and BASIC see the same variables: the ones in KoraCLI's Python
namespace, where your code at `>>>` runs. BASIC's type suffix is dropped in
Python:

| BASIC | Python | Example |
|---|---|---|
| `name$` | `str` | `msg$` is `msg` |
| `name%` | `int` | `n%` is `n` |
| `name` | `float` | `x` is `x` |
| `name(...)`, from `DIM` | `list` | `DIM a(10)` is `a` |

```
>>> msg = "hello world"
>>> 10 PRINT msg$
>>> %RUN
hello world
```

The rules, and where they surprise:

- **Numbers convert.** A plain BASIC variable reading a Python `int` gets a
  float. `n%` reading a Python float drops the fraction, as `A%=1.5` does in
  BASIC.
- **Other types do not.** A string where a number is expected, or the other
  way round, is a "Type mismatch". So is any other Python value, except a
  list read as an array.
- **True and false:** Python's `True` reads as BASIC's `TRUE`, which is -1,
  and `False` as 0.
- **`A`, `A%`, `A$` and `A()` stay separate in BASIC,** as on the C64, so
  `A=5: A$="X": PRINT A` prints 5. Python has only one `A`: the value
  written last by either language (here `"X"`). When Python changes `A`,
  BASIC reads the new value next time.
- **Case:** names keep their case in Python. In Classic BASIC, where case
  does not matter, a variable keeps the spelling it was first written with
  (`Msg$`, later `MSG$`, is Python `Msg`). For a name Python already has,
  Classic BASIC tries Python's exact spelling first, then any spelling, and
  reads and writes that one: with Python's `Total`, BASIC's `TOTAL = 9`
  changes `Total`. Two spellings in Python that match (`abc` and `ABC` for
  `Abc`) are `?AMBIGUOUS NAME ERROR`. A name is looked for again with each
  command you type, so a name Python defines meanwhile is found. In BBC
  BASIC names are case-sensitive and match exactly.
- **Arrays are Python lists,** nested for more than one dimension
  (`DIM M(1, 2)` is `[[0.0, 0.0, 0.0], [0.0, 0.0, 0.0]]`), and shared as they
  are: a change on either side is seen by the other. A Python list can be
  read as an array without `DIM`, and an index past its end is
  `?BAD SUBSCRIPT ERROR`.
- **`RUN`, `NEW` and `CLR` take away the variables BASIC made,** unless
  Python has changed them since. Python's own variables stay, with what
  BASIC last wrote in them.
- **A function's parameters are its own:** in `DEF FNTWICE(X) = X * 2`, `X`
  is the argument, whatever Python's `X` holds.
- BASIC's system variables (Classic's `TI` and `TI$`, BBC's `@%`, `TIME`)
  are not shared.

### Calling Python from BASIC

`SYS "name", args` calls the Python function `name` with the arguments
(numbers as floats, or BBC BASIC's integers as ints; strings as strings);
its result is dropped. Without
such a function, `name` is an OS command or a wrapper (`kora.cmd`), run with
the arguments as text, numbers as BASIC prints them: `SYS "echo", 5`. A name
that is neither is `?UNDEF'D FUNCTION ERROR`; a Python exception in the
function prints its type and message, then `?PYTHON ERROR IN 20`. `SYS` with
a number (`SYS 49152`) runs machine code (see Machine access).

In BBC BASIC, a `PROC` or `FN` the program does not define calls the
Python function of that name, with the arguments' values: `PROCled_on(17)`
calls `led_on(17)`, and `FNhalf(9)` is `half(9)`'s value. A function's value
for an `FN` must be a number (`True` is -1) or a string, else it is `Type
mismatch`; a Python exception is the error, with its type and message
(`ZeroDivisionError: divide by zero at line 20`). A name that is neither
the program's nor Python's is `No such FN/PROC`.

```
>>> def beep(n):
...     print("beep" * int(n))
...
...
>>> %SYS "beep", 3
beepbeepbeep
```

## Machine access

*Works in Python and both BASICs (steps 4a to 4e); GPIO waits for its test on a Pi.*

KoraOS has no memory protection, on purpose: as on a home computer, a
program may read and write any memory and the hardware's registers, and run
machine code it wrote. Phase 4 brings that to both languages:

| | Python | Classic BASIC | BBC BASIC | Step |
|---|---|---|---|---|
| Read memory | `peek(a)`, `peek16`, `peek32`, `peek64` | `PEEK(a)` | `?a`, `!a`, `$a`, `\|a` | 4b to 4d |
| Write memory | `poke(a, v)` and the same sizes | `POKE a, v` | `?a = v` and the rest | 4b to 4d |
| Run machine code | `call(a, ...)` | `SYS a, ...`, `USR(a, ...)` | `CALL a`, `USR a`, with `A%` to `H%` | 4b to 4d |
| Wait for a bit | a loop of `peek` | `WAIT a, mask[, xor]` | a loop of `?a` | 4c |
| Reserve bytes | a `bytearray` and `kora.address(buf)` | a Python `bytearray` | `DIM P% 100` | 4b to 4d |
| GPIO pins | `pin(17, OUT)`, `pin(17, 1)`, `pin(4)`, `pin(4, IN, UP)` | `PIN 17 OUT`, `PIN 17 = 1`, `PIN(4)`, `PIN 4 IN UP` | the same | 4e |

What is decided:

- **A mistake is an error, not a crash.** An address with nothing there, a
  write to code, or machine code that goes wrong gives an error (in BASIC,
  a BASIC error), and the program in memory is kept. Addresses outside the
  RAM and the hardware's registers are refused before they are tried.
  *Works (4a):* a fault ends only the program that made it, never the
  machine, and a program can catch its faults, which the steps after build
  on (`fault_handler`, `docs/syscalls.md`).
- **The memory map** comes from the kernel (`machine_info`): the board, its
  RAM and where the hardware's registers are. *Works (4a and 4b):*
  `kora.machine` in Python.
- **Machine code** runs with its arguments in the first eight registers (x0
  to x7) and gives back x0; BBC BASIC passes A% to H% there, as ARM BBC
  BASIC V passes them in R0 to R7. *Works (4a), in C:* the kernel lets a
  program sync the caches for code it wrote (libk's `code_sync`).
- **Differences:** BBC BASIC's `|a` is an 8-byte double, as its reals are
  (BBC BASIC V's were 5 bytes); `$a` strings end with a carriage return, as
  on a BBC. The pins are the header's, 0 to 27; pins the system uses (14
  and 15, the serial line) are refused as in use, though `POKE` still
  reaches them. BBC BASIC's inline assembler is not planned for phase 4.

### In Python

*Works (step 4b).* At KoraCLI's prompt `peek`, `poke` and `call` are there
already; in a script they are `kora.peek` and so on.

| Function | What it does |
|---|---|
| `peek(a)`, `peek16(a)`, `peek32(a)`, `peek64(a)` | The byte at `a`, or the 16, 32 or 64-bit number there (little-endian), unsigned |
| `poke(a, v)`, `poke16`, `poke32`, `poke64` | Writes `v`, which must fit: from -128 to 255 for a byte (`poke(a, -1)` writes `0xff`) |
| `call(code, ...)` | Runs machine code with up to eight arguments in x0 to x7, and gives back x0 as a signed number |
| `kora.address(buf)` | Where a `bytearray`'s (or any buffer's) bytes are |
| `kora.machine` | The board and its memory map |

```
>>> kora.machine
Raspberry Pi 3 Model B (revision a02082), 1024 MB of RAM
  00000000-003fffff  code
  00400000-3effffff  RAM
  3f000000-4003ffff  devices
>>> buf = bytearray(8)
>>> poke32(kora.address(buf), 0x52800540)      # mov w0, #42
>>> poke32(kora.address(buf) + 4, 0xd65f03c0)  # ret
>>> call(buf)
42
>>> peek(0x200000000)
ValueError: 0x200000000 is not RAM or a device
>>> call(bytearray(4))
Fault: undefined instruction, pc 0x41a2c010
```

- **Addresses:** `peek` reads RAM, the devices and the code; `poke` writes
  RAM and the devices, and refuses the code, which is read-only. Anything
  else is a `ValueError` before it is tried.
- **A fault is `kora.Fault`,** worded as the kernel's report: "alignment
  fault reading 0x3f000001" (a device read unaligned), or for machine code
  where it was ("data abort reading 0x200000000, pc 0x..."). Your program,
  and KoraCLI, go on. What machine code wrote before it faulted stays
  written: there is no memory protection to undo it.
- **Machine code** runs from RAM (or the code), never from a device. `code`
  is an address or a buffer; an argument is a number (up to 64 bits, signed
  or not) or a buffer, which passes its address. `kora.machine.region(a)`
  gives the `(base, size, kind)` holding `a`; `.board`, `.revision` (a Pi's
  revision code, 0 on virt), `.ram`, `.peripherals` (the Pi's peripheral
  base) and `.regions` are the rest.
- **The caches** are synced for you: a `poke` to RAM at once, and the whole
  buffer when `call` is given one. Code you write into a buffer some other
  way (`buf[0:4] = ...`) runs reliably on a Pi if you call the buffer, not
  its address.
- **Differences:** a buffer's bytes stay where they are while it lives and
  keeps its size. Machine code that never returns stops only at a second
  Ctrl+C, as a long calculation inside one call does (Python mode, above),
  and that ends the Python it runs in.

### In Classic BASIC

*Works (step 4c).*

| | What it does |
|---|---|
| `PEEK(a)` | The byte at `a` |
| `POKE a, v` | Writes the byte `v`, 0 to 255 |
| `WAIT a, mask[, xor]` | Waits until the byte at `a`, XOR `xor`, has a bit of `mask` set: `WAIT a, 1` for bit 0 to be set, `WAIT a, 1, 1` for it to be clear. ESC stops it |
| `USR(a[, args])` | Runs the machine code at `a`, with up to eight arguments in x0 to x7, and gives back x0 (signed) |
| `SYS a[, args]` | The same, x0 dropped |

Classic BASIC has no way to reserve bytes of its own: a Python `bytearray`
gives some, and its address is a variable BASIC shares (`%` runs a line of
Python):

```
%buf = bytearray(8); A = kora.address(buf)
READY.
10 FOR I = 0 TO 7: READ B: POKE A + I, B: NEXT
20 PRINT USR(A)
30 DATA 64,5,128,82,192,3,95,214
RUN
 42
READY.
FOR I = 0 TO 3: POKE A + I, 0: NEXT: SYS A
Fault: undefined instruction, pc 0x41a2c010
?FAULT ERROR
READY.
PRINT PEEK(-1)
?ILLEGAL QUANTITY ERROR
READY.
```

- **Addresses** are Python's rules (above): `PEEK` reads RAM, the devices
  and the code, `POKE` writes RAM and the devices, and machine code runs
  from RAM or the code. Any other address, a negative one, or a value
  `POKE` cannot store is `?ILLEGAL QUANTITY ERROR`, before anything is
  tried. Addresses can be written in hex: `PEEK(&H3F200034)`.
- **A fault** prints the kernel's words for it, then `?FAULT ERROR IN 20`;
  the program stays in memory, though `CONT` cannot go on.
- **Arguments** are numbers, whole numbers toward zero, up to 64 bits,
  signed or not; more than eight is `?SYNTAX ERROR`, and a string is
  `?TYPE MISMATCH ERROR`. Numbers are doubles, so an address or a result
  past 2^53 loses its last bits.
- **Differences from the C64:** addresses are the machine's, not the C64's
  (there is no screen memory at 1024 or VIC-II at 53248). `USR` takes the
  address and the arguments itself, as `SYS` does, instead of the C64's
  vector at 785 and one value; `SYS` passes the arguments in x0 to x7
  instead of the C64's A, X and Y at 780 to 782. `POKE` writes one byte:
  the Pi's device registers want 32-bit accesses, so for them use Python's
  `poke32` (`%poke32(a, v)`), or GPIO's `PIN`.

### In BBC BASIC

*Works (step 4d).*

| | What it does |
|---|---|
| `?a` | The byte at `a` |
| `!a` | The 32-bit integer at `a` (little-endian) |
| `\|a` | The 8-byte real (a double) at `a` |
| `$a` | The string at `a`, to a carriage return (13), 255 characters at most |
| `b?n`, `b!n` | The byte or the integer at `b + n`, `b` a variable: `P%!4` |
| `?a = v` and the rest | Writes there: `?` the low byte of `v`, `!` 32 bits, `\|` a double, `$` the string's bytes then a CR |
| `DIM P% n` | Reserves `n + 1` bytes and sets `P%` to their address |
| `USR a` | Runs the machine code at `a` with `A%` to `H%` in x0 to x7, and gives back x0 as an integer |
| `CALL a` | The same, x0 dropped |

```
>DIM P% 7
>P%!0 = &52800540: P%!4 = &D65F03C0
>A% = 0: PRINT USR P%
        42
>$P% = "KoraOS": PRINT $P%; " "; P%?6
KoraOS 13
> !P% = 0: CALL P%
Fault: undefined instruction, pc 0x41a2c010
>PRINT ?&F0000000
Bad address
```

- **Addresses** are Python's rules (above). An address the map refuses is
  `Bad address`. The map is the board's: `&F0000000` is outside it on a
  Pi 3, in QEMU and on a 2 GB Pi 4, while `?-1` reads a Pi 4 device. A
  fault is an error worded as the kernel's report, which `ON ERROR`
  catches like any other (`REPORT$` holds it, `ERR` is 0, as for a Python
  exception).
- **Addresses are 32-bit integers taken as unsigned,** as on an ARM BBC:
  `&80000000` is an integer below 0, and still the address 2^31. KoraOS
  maps 4 GB, so every address fits.
- **`DIM P% n`'s bytes** are a Python `bytearray` the interpreter keeps
  until `CLEAR` or `RUN`, which give them back (`P%` keeps its value, as on
  a BBC, but the bytes are no longer yours). They start word-aligned, so
  machine code can go there.
- **Registers:** `A%` to `H%` go into x0 to x7 zero-extended, as writing w0
  to w7 does, so machine code takes them as 32 bits (`add w0, w0, w1`).
  `USR` gives back x0's low 32 bits, as BBC BASIC's integers are.
- **A typed line starting with `!`** is an OS command in KoraCLI, so type
  a space first (` !P% = 0`) or write `P%!0 = 0`; in a program line, `!`
  works as it is.
- **Differences from BBC BASIC V:** `|a` is a double (BASIC V's were 5
  bytes); `CALL` takes no parameter list; `SYS` takes a name (a Python
  function or an OS command), not RISC OS's SWI numbers, and has no `TO`;
  `$a = s$` writes one byte per character, so characters past 255 are
  `Too big`. There is no inline assembler.

### GPIO

*Works (step 4e) in QEMU; waiting for its test on a Pi 3 and a Pi 4.* The
Pi's header pins, by their GPIO numbers (BCM numbering, not the header's
pin positions): an LED on GPIO 17 (header pin 11) blinks with

```
>>> pin(17, OUT)
>>> pin(17, 1)        # on
>>> pin(17, 0)        # off
>>> pin(4, IN, UP)    # a button from GPIO 4 to ground
>>> pin(4)            # 1, or 0 while it is pressed
```

| | Python | Classic BASIC and BBC BASIC |
|---|---|---|
| Read a pin's level | `pin(n)`: 0 or 1 | `PIN(n)` (BBC BASIC also `PIN n`) |
| Drive it | `pin(n, 1)`, `pin(n, 0)` | `PIN n = v`: any value but 0 is high (`TRUE` too) |
| Make it an output | `pin(n, OUT)` | `PIN n OUT` |
| Make it an input | `pin(n, IN)`, `pin(n, IN, UP)`, `pin(n, IN, DOWN)` | `PIN n IN`, `PIN n IN UP`, `PIN n IN DOWN` |

- **Pins** are 0 to 27. 14 and 15 are the serial line's (the kernel's
  debug console) and are refused, though `POKE` and `poke32` still reach
  their registers. A pin refused is `ValueError` in Python, `?ILLEGAL
  QUANTITY ERROR` in Classic BASIC and `Bad pin` in BBC BASIC.
- **An input's pull resistor** is set each time: `IN` alone means none.
  The Pi 3 and the Pi 4 set pulls differently; `pin` does either.
- **A level set before `OUT`** is there from the first moment: `pin(17, 1)`
  then `pin(17, OUT)` never shows a low.
- **Without GPIO** (QEMU virt) `pin` raises `kora.NoGPIO` (an `OSError`):
  `?NO GPIO ERROR` in Classic BASIC, `No GPIO` in BBC BASIC.
- **In Python** `pin`, `IN`, `OUT`, `UP` and `DOWN` are at KoraCLI's prompt;
  in a script they are `kora.pin` and so on. The `gpio` module (`sys:python`)
  has the register offsets, for reading the registers yourself.
- **In BASIC** `PIN` is a keyword, so it is no longer a variable's name
  (`PINK` still is in Classic BASIC). `OUT`, `IN`, `UP` and `DOWN` are only
  words after `PIN`.
- **Not there:** the alternative functions (ALT0 to ALT5), edge detection
  and events, and PWM.

## Keys

| Key | Where | What it does |
|---|---|---|
| F1 | All modes | Help on the word at the cursor, or the overview, in the help panel; again, its next page |
| F2 | Python and BASIC modes | OS mode |
| F2 | OS mode | Back to the language mode you came from |
| F3 | All modes | Python mode |
| F4 | Python and OS modes | BASIC mode |
| F4 | BASIC mode | The other dialect, while no program is in memory |
| F5, F6, F7, F8 | Python and BASIC modes | `RUN`, `SAVE`, `LOAD`, `LIST` |
| F9 to F12 | | Nothing, until you give them something |
| ESC | While Python or BASIC runs | Interrupts it (`CONT` resumes BASIC) |
| ESC | At the prompt | Closes the help panel; otherwise nothing yet |
| Ctrl+C | While a program runs | Stops the program in front. A program may catch it; a second Ctrl+C stops it anyway |
| PgUp, PgDn | At the prompt | History, a block at a time |
| Shift+PgUp, Shift+PgDn | Anywhere | Scroll back through the screen |
| Ctrl+Enter | While typing a block | Runs the whole block |
| Meta+M | Anywhere | Next screen (handled by the screen manager, never by KoraCLI) |

**Differences:** ESC stops Python and BASIC code but not programs, because
full-screen programs such as editors and games need ESC for themselves; stop
those with Ctrl+C.

F5 to F8 type their command at the cursor, as GW-BASIC's keys do, with `%`
in front in Python mode on an empty line: F5 `RUN` and F8 `LIST` press Enter
too, F6 types `SAVE "` with the name last saved or loaded (Enter saves it
again), and F7 types `LOAD "` for the name. In OS mode they do nothing.

These are the function keys' defaults: any of F1 to F12 can be given
another of these, some text to type or a function to call, or nothing
(`config.keys`, [Startup and configuration](#startup-and-configuration)).

**Today:** all of the keys above work. Every console sends F1
to F12 as xterm does, and a program can read each key as an event and ask
for ESC as a break (step 1a).

## Editing

*Works: the line editor (step 1b), the screen read back (step 6b) and the
full-screen editor (step 6c). Which style is the default is to be decided
once both have been tried; until then it is the line editor.*

The line editor: Left and Right, Home and End (Ctrl+A, Ctrl+E),
Backspace and Delete, Ctrl+K and Ctrl+U, Tab (spaces to the next multiple
of four) across the lines of a block; Up and Down move between them and,
past the first or last, through the history, as PgUp and PgDn do a block at
a time. A compound statement (`def`, `for`, `if`, ...) or an open bracket or
triple-quoted string goes on at `...`, indented for you; in a block, one
blank line is kept and the second ends it. Ctrl+D on an empty prompt ends
KoraCLI. The editor is `sys:koracli/editor.py`.

Two editor styles, chosen in the configuration:

- **Line editor** (`config.editor = "line"`, the default for now): you
  edit the line or block at the prompt; the text above it is output only.
- **Full-screen editor** (`config.editor = "full"`), as on a C64: move the
  cursor anywhere and press Enter on any line on the screen to enter it
  again. Changing a listed BASIC line and pressing Enter replaces it.
  Inside a Python block being edited, Enter adds a line to the block.

### The full-screen editor

At the prompt it edits the line or block as the line editor does, except
that Up and Down move to the row above or below, past the block's first or
last line, onto the rest of the screen. The history is on PgUp and PgDn,
in both styles.

Elsewhere on the screen:

| Key | What it does |
|---|---|
| Up, Down, Left, Right | Move anywhere; Down back onto the prompt's rows returns to the block |
| Home, End (Ctrl+A, Ctrl+E) | The start or the end of the line |
| Typing, Backspace, Delete (Ctrl+D), Ctrl+K, Ctrl+U, Tab | Change the line where it stands |
| Enter | Enter the line: see below. On a blank row, just go down a row |
| PgUp, PgDn | The history, at the prompt |
| F1 to F12 | As at the prompt; text a key types goes to the prompt |

A **line** is what was written as one: text that went on past a row's end
is one line over several rows, as on a C64. A line that grows past its last
row pushes the rows below it down (the screen scrolls up if its last row is
taken); one that shrinks leaves its rows left over blank.

**Enter** takes the line, without the mode's prompt at its start (`>>> `,
`... `, BBC BASIC's `>`, `$ `):

- a **program line** (a number first, in every mode but OS; the spaces BBC
  BASIC's `LIST` puts before it are left out) is stored where it stands,
  with nothing printed, and the cursor goes to the start of the next row,
  so the next listed line can be changed in turn;
- anything else is **entered again at the prompt**: it takes the place of
  what was typed there and runs, its output below it as usual. In Python,
  a line of a block (`>>> def f():` and the `... ` lines after it) enters
  the whole block, as the screen shows it now.

```
>>> %LIST
10 PRINT "A"            <- Up, End, change "A" to "B", Enter: line 10 is
20 GOTO 10                 replaced, the cursor goes on to line 20
>>>
```

**Differences from the C64:** typing inserts (a C64 overwrites, with INST
to insert); Home is the line's start, not the screen's corner; a direct
command entered on the screen runs at the prompt below, not where it stands,
so its output never writes over the screen; text past the screen's last row
does not scroll it, the screen being a terminal with a scrollback
(Shift+PgUp). The same in every mode and dialect, except what Enter leaves
out (each mode's prompt) and that OS mode has no program lines.

The editor is written in Python and you can change it. If it ever fails,
KoraCLI falls back to a plain line editor, so there is always a prompt.
*Works (step 1b):* KoraCLI's Python side is in `sys:koracli` (`main.py`,
`shell.py`, `editor.py`, `dispatch.py`, `keys.py`); if it raises an
exception, MicroPython's own REPL takes over (Ctrl+D ends it).

### Reading the screen back

*Works (step 6b).* What the screen shows can be read back as text, whoever
wrote it: KoraCLI, your code, or a program run from it. The full-screen
editor (6c) builds on this, since the line you press Enter on may be one a
program printed.

| In Python | What it gives |
|---|---|
| `kora.row(n)` | The text of row `n` (0 at the top of the text, below the top bar), the blanks at its end left out; `kora.row()` is the cursor's row |
| `kora.cursor()` | Where the cursor is: `(column, row)`, from 0 |
| `kora.screen_line(n)` | The line row `n` is part of (the cursor's with no `n`): `(first row, last row, text)` |

Text printed past the end of a row goes on in the next one, and the screen
remembers that those rows are one line, as a C64 does: `screen_line` joins
them, with any blanks at the end of a full row kept. A line ended by a
new line, even one exactly as wide as the screen, is a line of its own.
Erasing the end of a row, or writing its last column again without going
past it, makes it a line of its own again; a new font or screen size does
too.

```python
>>> print("x" * (kora.size()[0] + 3))   # one row and three characters more
>>> kora.screen_line(kora.cursor()[1] - 2)   # above this command's row
(20, 21, 'xxxx...xxx')
```

Rows are what the screen shows now, not the scrollback (Shift+PgUp), and
`None` comes back without a console of KoraCLI's (in a program run with its
output to a file, say). BASIC has no word for it yet.

**Differences:** none: it is the console's, the same in every mode.

## Graphics and sound

*Works (phase 5): the display's size (step 5a), screens of their own
size (5b), the palette surface (5c), the canvas from Python (5d), Classic
BASIC's graphics (5e) and BBC BASIC's (5f); of sound, the device (5g),
`sound()` in Python (5h), `SOUND` in both BASICs (5i) and HDMI (5j).*

### The display

*Works (steps 5a and 5b).*

On a Pi the display starts at the monitor's own resolution, its pixels
drawn one for one, so a 1920x1080 monitor gives KoraCLI 240 columns and
135 rows in the built-in 8x8 font (`font` picks a larger one). The
`display` command, in OS mode or with `!`, shows the size, the monitor and
the modes it takes:

```
$ display
display: 1920x1080, 32 bits a pixel
screen: 1920x1080, this console's, 240x133 characters
monitor: SAM TV, EDID 1.3, HDMI with audio
modes:
  3840x2160 60 Hz
  1920x1080 60 Hz (preferred)
  1280x720 60 Hz
  ...
```

To start at another size, set it in `config.txt` on the card's boot
partition: `framebuffer_width=1024` and `framebuffer_height=768` give
1024x768, scaled by the Pi to the monitor (the developer guide's "The
display's size" has the details). QEMU always shows 1024x768, with no
monitor to describe.

Each screen has a size of its own, as an Amiga's screens had their own
modes, and the display never changes mode: the screen manager scales the
screen in front to it, its aspect kept and centred between black bands.
When a screen fits two or more times, it is scaled by a whole factor, so
every pixel is a square block (320x200 on a 1920x1080 display is five
times over, 1600x1000). `display WxH` gives KoraCLI's screen a size, from
8x8 to 4096x2160; its text stays, and lines that no longer fit go to the
scrollback. `display full` makes it as large as the display again.

```
$ display 1280x720
screen: 1280x720, this console's, 160x88 characters
$ display full
screen: 1920x1080, this console's, 240x133 characters
```

A larger font and a smaller screen both give larger characters: a 960x540
screen with the built-in font shows 8x8 characters as 16x16 pixels, sharp,
where a 16x16 font draws finer ones. The editor and BASIC follow the new
width at the next prompt. `display WxH` works on any console on a screen
(`newcon`'s too); it fails on the kernel's own. Programs give their screens
a size with `screen_open_size` and `screen_resize` (libscreen), and the
mouse's position comes in the screen's own pixels.

### The palette surface

*Works (step 5c), in Python, a step below the canvas (next section), which
draws on it.*

The canvas is a picture of colour indexes, one byte a pixel, shown through
a palette of 256 colours, as a PC's VGA in mode 13h. The palette starts as
VGA's (the 16 EGA colours, 16 greys, 216 hues and shades), and any colour
can be redefined; what is drawn in it changes colour when the palette is
shown again. MicroPython's `framebuf` draws the indexes (points, lines,
rectangles, ellipses, polygons, 8x8 text, scrolling, blits), and the
`_canvas` module shows them, sets the palette and flood fills, which
`framebuf` cannot:

```python
import framebuf, _canvas
s = _canvas.Surface(320, 200)        # all colour 0, black
fb = framebuf.FrameBuffer(s.buffer, s.width, s.height, framebuf.GS8)
fb.fill(1)                           # VGA's blue
fb.rect(20, 20, 120, 80, 15)         # a white box
s.flood(80, 60, 4)                   # filled red: (21, 21, 118, 78) changed
s.palette(14, 255, 128, 0)           # colour 14 orange instead of yellow
fb.text("KORA", 20, 150, 14)
s.open("canvas")                     # a screen of its own, in front
s.show()
```

`s.flood(x, y, colour)` fills the area of the start's colour, as BBC
BASIC's `FILL` does; `s.flood(x, y, colour, border)` fills everything up to
the border's colour, as GW-BASIC's `PAINT` does (what is already the fill's
colour stops it too). Each returns the rectangle it changed, or `None`.
`s.combine(mask, x, y, w, h, op, value)` plots a shape drawn in a mask (a
`bytearray` of the surface's size, set where the shape is): in a
rectangle, each pixel set in the mask is set to `value` (op 0) or ORed,
ANDed or EORed with it (1 to 3), and the mask is cleared there. BBC
BASIC's `GCOL` actions plot that way, each pixel once.
`s.show(x, y, w, h)` shows a rectangle only, and `s.resize(w, h)` gives the
surface and its screen a new size (new indexes: a new `framebuf` for
them). A surface's size is from 8x8 to 4096x2160, as a screen's.

The screen is in front from `open()`. A surface's own screen keeps its
keys: Meta+M goes back to KoraCLI, and Ctrl+C there stops the program. The
canvas below sends them to KoraCLI instead.

### The canvas

*Works (step 5d), in Python; Classic BASIC's words for it work (step 5e,
Graphics in Classic BASIC), and BBC BASIC's (step 5f, Graphics in BBC
BASIC).*

The canvas is a screen of its own for graphics, 320x200 by default, scaled
by the screen manager to the display. It keeps its picture between
commands. These functions are in KoraCLI's Python namespace (and in the
`canvas` module, for a script):

| Function | What it does |
|---|---|
| `mode()`, `mode(w, h)` | A new canvas, 320x200 or `w` by `h` (8x8 to 4096x2160): cleared, VGA's palette, colour 15 |
| `cls()` | Clears it to the background colour |
| `colour(c)`, `colour(background=b)` | The drawing colour (15, white, at first) and the background (0); `colour()` gives the drawing colour; `color` too |
| `plot(x, y)` | A point |
| `point(x, y)` | A point's colour, -1 off the canvas |
| `line(x1, y1, x2, y2)` | A line |
| `rect(x, y, w, h)` | A rectangle; `fill=True` fills it |
| `circle(x, y, r)`, `ellipse(x, y, rx, ry)` | Round ones; `fill=True` fills them |
| `fill(x, y)`, `fill(x, y, border=b)` | Flood fills the area of the start's colour (BBC BASIC's `FILL`), or up to colour `b` (GW-BASIC's `PAINT`) |
| `text(s, x, y)` | Text in the 8x8 font, (x, y) its top left |
| `set_palette(i, r, g, b)`, `set_palette()` | Colour `i` redefined, everywhere it is drawn; VGA's palette back |
| `palette(i)` | Colour `i`, (r, g, b) |
| `show()`, `autoshow(False)` | Shows what was drawn now; stops it showing by itself |
| `mouse()` | The mouse on the canvas, (x, y, buttons), or None |
| `canvas.size()`, `canvas.close()` | Its size, or None; closes it |

(0, 0) is the top left. Each function takes a colour last, for that call
only (`plot(10, 10, 4)`), from 0 to 255. Drawing before `mode()` opens a
320x200 canvas.

```python
mode()
colour(4)
circle(160, 100, 40, fill=True)   # a red disc
line(0, 199, 319, 199, 14)        # a yellow line along the bottom
text("KORA", 8, 8)
set_palette(4, 255, 128, 0)       # the disc turns orange
```

**What shows.** What is drawn shows by itself, at most 50 times a second,
while the program runs, sleeps or waits for a key. A program that draws a
whole frame at a time calls `autoshow(False)` and then `show()` after each
frame.

**The front.** A command that draws brings the canvas to front, and it
stays there after the command, showing the picture. The next key brings
KoraCLI back and is typed at the prompt, so `circle(...)` typed at the
prompt shows its circle until you type again. Meta+M switches between them
at any time.

**Keys.** Keys typed while the canvas is in front go to KoraCLI. ESC and
Ctrl+C stop a command, `input()` and BASIC's `GET` and `INKEY$` read them,
and the canvas stays in front meanwhile (what you type for `input()` shows
on KoraCLI's screen, behind it). A script run from KoraCLI (`!micropython
file.py`) that uses the `canvas` module sends its canvas's keys to
KoraCLI's console too, as if typed there; its canvas closes when the
script ends, and KoraCLI comes back then.

### Graphics in Classic BASIC

*Works (step 5e).*

Classic BASIC draws on the canvas with GW-BASIC's words. It is the same
canvas as Python's, so a picture drawn in one language can be finished in
the other, and it comes to front and goes back as it does for Python.

| Statement | What it does |
|---|---|
| `SCREEN n` | A canvas of mode `n`'s size, cleared: 1, 7 and 13 are 320x200; 2 and 8 640x200; 9 and 10 640x350; 11 and 12 640x480. `SCREEN 0` closes it (text only) |
| `PSET (x, y)[, c]` | A point, in the drawing colour or `c` |
| `PRESET (x, y)[, c]` | A point, in the background colour or `c` |
| `LINE (x1, y1)-(x2, y2)[, c]` | A line; `LINE -(x2, y2)` starts at the last point |
| `LINE (x1, y1)-(x2, y2), [c], B` | A box; `BF` a filled box |
| `LINE (x1, y1)-(x2, y2), [c], [B], style` | A dotted line or box: 16 bits, a point for each 1 (`&HF0F0`) |
| `CIRCLE (x, y), r[, c]` | A circle |
| `CIRCLE (x, y), r, [c], [start], [end], [aspect]` | An arc, counter-clockwise from `start` to `end` in radians (0 to the right; negative ones also draw the radius), and an ellipse: an aspect under 1 makes it flatter, over 1 taller |
| `PAINT (x, y)[, c[, border]]` | Fills from (x, y) out to the border colour (`c` itself by default) |
| `COLOR [f][, b]` | The drawing colour (15 at first) and the background (0, which `CLS` and `PRESET` use). With no canvas, the text's colours (below) |
| `PALETTE i, r, g, b` | Colour `i` redefined (0 to 255 each); `PALETTE i, c` with EGA's 64 colours (0 to 63, -1 leaves it); `PALETTE` alone puts VGA's back. With no canvas, the text's colour `i` (0 to 15) |
| `DRAW "..."` | GW-BASIC's drawing language (below) |
| `CLS`, `CLS 1`, `CLS 2` | `CLS` clears the text and, while there is a canvas, the canvas; `CLS 1` the canvas only, `CLS 2` the text only |

`POINT(x, y)` is a point's colour (-1 off the canvas, or with none), and
`POINT(0)` and `POINT(1)` the last point's x and y (`POINT(2)` and
`POINT(3)` too). A point may be written `STEP(dx, dy)`, from the last
point: the end of the last `LINE`, a circle's centre, the last `PSET`,
`PAINT` or `DRAW`, and the canvas's centre after `SCREEN` and `CLS`.

`DRAW`'s letters, each followed by a number (or `=name;`, a variable's
value): `U`, `D`, `L`, `R` and the diagonals `E`, `F`, `G`, `H` draw that
many points up, down, left, right, up-right, down-right, down-left and
up-left (1 without a number); `M x,y` draws to (x, y), and `M +x,-y` by
that much; `B` before one moves without drawing, `N` draws and comes back;
`A n` turns the directions by n times 90 degrees and `TA n` by n degrees,
counter-clockwise; `S n` scales them by n/4; `C n` is the colour; `P c,b`
paints; `Xname;` draws the string in `name$`'s variable. Spaces and `;`
between them are ignored.

```basic
10 SCREEN 13
20 CIRCLE (160, 100), 60, 4: PAINT (160, 100), 4
30 LINE (40, 170)-(280, 190), 14, BF
40 DRAW "C15 BM150,40 R20 D20 L20 U20"
50 PRINT POINT(160, 100)
```

**Differences from GW-BASIC:**
- Every mode has the canvas's 256 colours and square pixels, so 640x200
  looks squashed. `SCREEN 1` and `SCREEN 2` start with CGA's colours in
  their first four and two (and the drawing colour 3 and 1).
- `SCREEN`'s pages must be 0. Not there: `WINDOW`, `VIEW`, `PMAP`, `GET`
  and `PUT` of pictures, and `PAINT`'s tiles.
- Drawing before `SCREEN` opens a 320x200 canvas, as Python's functions do,
  instead of an error. `COLOR` and `PALETTE` open none: with no canvas
  (`SCREEN 0`) they are the text's, as in GW-BASIC's `SCREEN 0`. `COLOR f,
  b` gives the text CGA's colour `f` (0 to 31: 16 and up blink in GW-BASIC,
  and are steady here) on `b` (0 to 15), and `PALETTE i, c` redefines the
  text's colour `i`: the text in it takes the new one from then on, the
  text already printed keeps its own. `SCREEN` puts the text's colours
  back; with a canvas, `COLOR` and `PALETTE` are the canvas's.
- `PRINT` and `INPUT` stay on KoraCLI's screen, behind the canvas.
- Coordinates are whole numbers from -32768 to 32767, as GW-BASIC's
  integers; beyond is `?ILLEGAL QUANTITY ERROR`, as are colours outside 0
  to 255 (GW-BASIC's Illegal function call).
- The new keywords are no longer names: `LINE = 1` is an error (`LINES`
  works).

### Graphics in BBC BASIC

*Works (step 5f).*

BBC BASIC draws on the same canvas with BASIC V's words, as BBC BASIC
does them: each statement is a VDU sequence (`MOVE x, y` is `VDU 25, 4,
x; y;`), and the driver keeps the graphics cursor and the two points
before it, which triangles, circles, arcs and ellipses are drawn from.

Coordinates are graphics units, from the bottom left: 1280 across the
canvas whatever its size, and as many up as keep them square, 1024 in
most modes (960 in the 640x480 ones). `ORIGIN` moves (0, 0).

| Statement | What it does |
|---|---|
| `MODE n` | A canvas of mode `n`'s size and colours (below), cleared, and the text cleared. 3, 6 and 7 are text modes: the canvas closed |
| `GCOL [a,] c` | The colour to draw in, or from 128 the background (`GCOL 129`); `a` is how it is plotted: 0 set (the default), 1 OR, 2 AND, 3 EOR, 4 invert, 5 nothing, 6 AND NOT, 7 OR NOT |
| `COLOUR c` | The text's colour (from 128 its background), as the canvas shows colour `c` |
| `COLOUR l, p` | Colour `l` shows as the BBC's colour `p` (0 to 15): the canvas's, or with no canvas the text's |
| `COLOUR l, r, g, b` | Colour `l` redefined (0 to 255 each), the same way |
| `CLG` | The canvas cleared to the background colour (`CLS` clears the text) |
| `ORIGIN x, y` | Where (0, 0) is |
| `MOVE x, y`, `MOVE BY dx, dy` | The graphics cursor moved |
| `DRAW x, y`, `DRAW BY dx, dy` | A line from the cursor |
| `POINT x, y`, `POINT BY dx, dy` | A point |
| `LINE x1, y1, x2, y2` | A line |
| `CIRCLE [FILL] x, y, r` | A circle, or a disc |
| `ELLIPSE [FILL] x, y, a, b[, angle]` | An ellipse: `a` along the angle (radians, anticlockwise from the right), `b` across it |
| `RECTANGLE [FILL] x, y, w[, h]` | From (x, y) to (x + w, y + h); `h` is `w` by default |
| `RECTANGLE x, y, w, h TO x2, y2` | That rectangle copied, its bottom left at (x2, y2); `RECTANGLE FILL ... TO` moves it, its place cleared to the background |
| `FILL x, y`, `FILL BY dx, dy` | Fills the area of the background's colour around the point |
| `PLOT k, x, y` | BBC BASIC's plot codes (below); `PLOT x, y` is `PLOT 69`, a point |
| `VDU a, b; c \|` | VDU codes (below): a byte after a comma (or last), two (low, high) after a semicolon, nine zeros for `\|` |

`POINT(x, y)` is a point's colour (-1 off the canvas, or with none).

Modes: 0 and 18 are 640x512 with 2 colours; 8 and 19 640x512 with 4; 12
and 20 with 16; 15 and 21 with 256. 1 and 5 are 320x256 with 4 colours,
4 with 2, 2 and 9 with 16, 10 and 13 with 256. 11 and 14 are 640x500 with
4 and 16 colours, and 25 to 28 640x480 with 2, 4, 16 and 256.

`PLOT k`'s code: `k AND 3` is the colour (0 a move, 1 the foreground, 2
the inverse, 3 the background) and `k AND 4` absolute (4) or relative to
the cursor (0). The rest is the shape:

| `k AND &F8` | Shape |
|---|---|
| 0 | A line from the point before; 8 without its last point, 32 without its first, 40 without both |
| 16 | Dotted (every other point); 24, 48 and 56 without the last, first or both |
| 64 | A point |
| 72 | A row: left and right over the background |
| 80 | A triangle, with the two points before |
| 88 | A row: right, up to the background |
| 96 | A rectangle, the point before its other corner |
| 104 | A row: left and right, up to the foreground |
| 112 | A parallelogram, with the two points before |
| 120 | A row: right, over the foreground |
| 128 | Flood fills the background's area (`FILL`) |
| 136 | Flood fills up to the foreground's colour |
| 144, 152 | A circle around the point before, through this one; 152 filled |
| 160, 168, 176 | An arc, a segment, a sector: around the point two back, from the point before (the radius) anticlockwise to this point's direction |
| 184 | 185 and 189 move the rectangle between the two points before, 186, 187, 190 and 191 copy it, its bottom left at this point |
| 192, 200 | An ellipse around the point two back, through the point before (level with the centre), this point its top; 200 filled |

VDU codes: 4 and 5 (text at the text cursor, or at the graphics cursor),
7 (a beep), 8 to 11 and 13 (the cursor back, forward, down, up, to the
line's start), 12 (`CLS`, or `CLG` with VDU 5), 16 (`CLG`), 17
(`COLOUR c`), 18 (`GCOL a, c`), 19 (`COLOUR l, p`, and with p 16 `COLOUR l,
r, g, b`), 20 (the colours as the mode starts them), 22 (`MODE`), `23, 1,
n` (the text cursor off with 0, on otherwise), 25 (`PLOT`), 29
(`ORIGIN`), 30 (home), 31 (`TAB(x, y)`), 127 (delete) and the characters
from 32. 0 to 3, 6, 14, 15, 21, 24 (the graphics window), 26 to 28 do
nothing.

With `VDU 5`, what BASIC prints is drawn on the canvas, each character in
the 8x8 font with its top left at the graphics cursor, in the foreground
colour and action; it lasts until `VDU 4`, `MODE` or the command's end.

```basic
10 MODE 1
20 GCOL 1: CIRCLE FILL 640, 512, 200
30 GCOL 3, 3: CIRCLE FILL 640, 512, 100
40 GCOL 2: RECTANGLE FILL 0, 0, 1279, 40
50 GCOL 3: VDU 5: MOVE 560, 900: PRINT "KORA": VDU 4
60 PRINT POINT(640, 512)
```

**Differences from BBC BASIC:**
- Every canvas has 256 colour indexes and square pixels. A mode's 2, 4 or
  16 colours are its first ones, the BBC's (black, red, yellow and white
  in four); colour numbers wrap at them. 8 to 15 do not flash: they show
  as 0 to 7. The 256-colour modes have VGA's palette, as Python's canvas,
  and `GCOL` reaches colours 0 to 127 there (no `TINT`).
- Modes whose pixels were not square have the finer of their two
  resolutions: `MODE 0` is 640x512, `MODE 2` 320x256.
- Drawing before `MODE` opens `MODE 12`'s canvas (640x512, 16 colours).
  On a canvas Python or Classic BASIC opened, BBC BASIC draws as it is,
  1280 units across, with 256 colours.
- `COLOUR c` gives the text the colour as the palette has it then;
  redefining it later does not change the text already printed, but the
  text printed from then on takes the new colour. With no canvas (`MODE
  7`, say) `COLOUR l, p` redefines the text's own 16 colours, the BBC's,
  and opens no canvas; `MODE` and `VDU 20` put them back.
- `VDU` sends codes; `PRINT CHR$(17)` prints a character, it is not
  `COLOUR`.
- `PLOT 136` fills in its colour whatever the action. Not there: `TINT`,
  `GCOL`'s patterns, the graphics and text windows (`VDU 24` and 28), `VDU
  23`'s characters, sprites and the font plots (208 and up, which only
  move the cursor).
- Coordinates wrap at 16 bits, as `VDU 25` sends them.
- The new keywords are no longer names: `BY = 1` and `LINE = 1` are
  errors (`MODEL` works).

### Sound

*Works: the sound device (step 5g), the synthesizer with `sound()` in
Python (5h), `SOUND` in both BASICs (5i) and HDMI (5j).*

Sound in both languages: a software synthesizer, heard on the audio jack
and on HDMI. The synthesizer is the kernel's (`docs/syscalls.md`): four
voices, each playing the notes queued on it one after the other, mixed
together at 16-bit stereo, 48000 Hz.

**Where it plays:** the Pi's 3.5 mm audio jack, and the display's
speakers when it takes sound over HDMI (a television, or a monitor with
speakers; on a Pi 4 the HDMI0 port, next to the power input). Both play
the same sound, HDMI a little later. `synth.info()` lists the outputs
(`["audio jack", "HDMI"]`), and so does `!tone info`. A display that
gets no sound may be driven as DVI: `hdmi_drive=2` in `config.txt`
gives it HDMI with sound (`docs/developer-guide.md`). QEMU has no sound:
everything here is silent there, without errors.

**Python** has these at the prompt, and the rest in the `synth` module
(`sys:python/synth.py`, `import synth` in a program):

```
sound(pitch[, length][, volume=15][, voice=0][, wave="square"][, flush=False][, sync=0])
rest(length[, voice=0])
quiet([voice])
```

- `sound()` queues a note and returns at once: the program carries on
  while it plays. `pitch` is in hertz (0 to 24000), `length` in seconds
  (a quarter of a second unless given; `None` plays until the voice is
  quieted), `volume` 0 to 15 (2 dB a step; 0 is a rest), `voice` 0 to 3.
- `wave` is `"square"` or `"noise"`: white noise, the BBC Micro's, a new
  random value `pitch` times a second (a few thousand hertz hisses, a few
  hundred rumbles).
- A voice holds 16 notes waiting; a 17th waits for room, which a program
  can use to keep in time with its music. `synth.notes(v)` is the notes
  on voice `v`, the one playing among them.
- `flush=True` empties the voice's queue and plays the note at once.
- `sync=n` (1 to 3) makes the note wait at the front of its voice until
  `n` other voices wait with a note of the same `sync`; then they start
  together, a chord in step: `sound(262, 1, voice=1, sync=2);
  sound(330, 1, voice=2, sync=2); sound(392, 1, voice=3, sync=2)`.
- `rest(length)` is silence on a voice, after its notes; `quiet()`
  silences every voice and empties their queues (`quiet(v)` one).
- `synth.info()` is the device (its rate, voices, notes and outputs), or
  `None` without one.
- Notes play on after the command or program that queued them; Ctrl+C,
  at the prompt or during a command, quiets every voice (as Escape did on
  the BBC Micro).

```
>>> for hz in (262, 294, 330, 349, 392, 440, 494, 523):
...     sound(hz, 0.2)
...
>>> sound(110, None, 6, voice=1)       # a drone until quiet()
>>> sound(3000, 0.05, wave="noise", voice=3)
```

**Classic BASIC** has GW-BASIC's `SOUND` and `BEEP`, on voice 0:

```
SOUND 440, 18.2           440 Hz for 18.2 ticks of the PC's clock: a second
SOUND 32767, 9.1          silence for half a second
SOUND 440, 0              the sound stopped
BEEP                      800 Hz for a quarter of a second
```

- The frequency is 37 to 32767 Hz (32767 is silence; above 24000 Hz the
  synthesizer's top, inaudible anyway), the duration 0 to 65535 ticks,
  18.2 a second; anything else is `ILLEGAL QUANTITY`.
- The program carries on while a sound plays; the next `SOUND` waits
  until the one before is the last left, so notes follow without a gap,
  as in GW-BASIC's foreground music.
- Not there: `PLAY` and its music language (not in phase 5), and
  GW-BASIC's background music (`MB`).

**BBC BASIC** has the BBC Micro's `SOUND channel, amplitude, pitch,
duration`:

```
SOUND 1, -15, 53, 20      middle C, loud, for a second (20 twentieths)
SOUND 2, -7, 89, 10       the A above (440 Hz), quieter, half a second
SOUND 0, -15, 6, 10       white noise, low, half a second
SOUND &201, -15, 53, 20 : SOUND &202, -15, 69, 20 : SOUND &203, -15, 81, 20
                          a C major chord, the three in step
```

- **Channels** 1 to 3 are tones and 0 is noise, on the synthesizer's four
  voices. The channel's other hex digits are the BBC's: `&10` flushes the
  channel (the note plays at once), `&100` to `&300` start it with that
  many other channels waiting with the same digit (a chord), `&1000`
  holds (silence for the duration: with no envelopes there is nothing to
  hold).
- **Amplitude** -15 (loud) to 0 (a rest), 2 dB a step as on the BBC;
  1 to 16, an envelope's number, plays loud, since there is no
  `ENVELOPE` (not in phase 5).
- **Pitch** 0 to 255 in quarter semitones: 53 is middle C, 89 the A above
  (440 Hz), 48 an octave. On channel 0 it is the noise's kind: 0 to 2 a
  periodic buzz (high, middle, low), 4 to 6 white noise, 3 and 7 the same
  at a rate set by channel 1's pitch.
- **Duration** in twentieths of a second, 255 until the channel is
  flushed.
- The values are the BBC's bytes: nothing is refused, out of range wraps
  (`SOUND 5, ...` is channel 1).
- A channel queues 16 notes (the BBC queued 4), then `SOUND` waits for
  room. `ADVAL(-5)` to `ADVAL(-8)` are the free places in channels 0 to
  3's queues; the BBC's other `ADVAL` numbers (the keyboard buffer, the
  analogue port) are 0.
- `SOUND OFF` quiets every channel and drops later `SOUND`s until `SOUND
  ON`, as in BASIC V.

**The OS tool `tone`** writes samples to the device itself
(`sound_write`), mixed with the voices: `tone` in OS mode (F2), `!tone`
in Python or BASIC mode:

```
tone              440 Hz for half a second
tone 880 250      880 Hz for a quarter of a second
tone info         the device's rate, queue, voices and outputs
```

QEMU and virt have no sound device: `tone` says so, and `sound()` is
silent (its arguments still checked), so a program with sound runs
there without it. The same in every mode and dialect.

## Startup and configuration

*Works (step 6a);* the scrollback's size is not a setting yet.

At every start KoraCLI reads two files from `s:`, if they are there:

- `s:config.py`, the settings `config.save()` wrote;
- `s:startup.py`, the **startup file**, like `AUTOEXEC.BAT`: any Python,
  run in KoraCLI's namespace, so the wrappers, functions and variables it
  defines are there at the prompt. It can change the settings too.

`s:` is `sys:s`, assigned by init at boot (as the Amiga's `S:` holds its
scripts); `assign s ...` puts it elsewhere, a writable volume say, for the
next start. KoraOS ships neither file, only a `README.TXT` there, so
installing KoraOS again leaves yours alone. An exception, ESC or `exit()`
in either file stops that file only, with a message, and KoraCLI starts.

The settings are `config`, at the prompt and in both files:

| Setting | Default | What it is |
|---|---|---|
| `config.mode` | `"PY"` | The mode KoraCLI starts in: `"PY"`, `"BAS"` or `"OS"` |
| `config.dialect` | `"Classic"` | The BASIC KoraCLI starts with: `"Classic"` or `"BBC"` |
| `config.editor` | `"line"` | The editor's style: `"line"` or `"full"` (the full-screen editor) |
| `config.ready` | `"READY."` | Classic BASIC's prompt (GW-BASIC's is `"Ok"`) |
| `config.font` | `None` | A font, as `font` takes it (`"spleen-8x16"`, a path) |
| `config.display` | `None` | The screen's size, as `display` takes it (`"640x480"`, `"full"`) |
| `config.compile_basic` | `True` | BASIC's lines compiled to Python ([Lines compiled to Python](#lines-compiled-to-python)); `False` runs them as before |
| `config.keys` | F1 to F8 as in [Keys](#keys) | What each of F1 to F12 does |

A function key is given one of these:

- one of KoraCLI's own keys: `config.HELP`, `config.OS`, `config.PY`,
  `config.BAS`, `config.RUN`, `config.SAVE`, `config.LOAD`, `config.LIST`;
- a label for the bar and text to type at the cursor, each `\n` in it an
  Enter: `("Dir", "!ls\n")`;
- a label and a function, called as a command is (its value shown unless
  it is `None`, ESC stops it), the line you were typing kept:
  `("Time", clock)`;
- `None`: the key does nothing, and the bar leaves it out.

```python
config.mode = "BAS"                     # start in BASIC mode,
config.dialect = "BBC"                  # in BBC BASIC
config.keys["F9"] = ("Dir", "!ls\n")    # F9 lists the directory
config.keys["F12"] = config.RUN         # Run on F12,
config.keys["F5"] = None                # not on F5
config.font = "spleen-8x16"

@kora.cmd.register                      # a wrapper, there at every start
def hi(*args):
    return "hello " + " ".join(args)
```

`mode` and `dialect` are where KoraCLI starts; the other settings take
effect after the command that changes them, at the prompt too. A bad value
is reported (`koracli: config.mode: not 'PY', 'BAS' or 'OS', so 'PY'`) and
its default used. `config.save()` writes the settings that are not at their
default to `s:config.py` and syncs the volumes (as `sync` does), so they
are on the disk at once; a key that calls a function is left out (a
function has no text: set it in the startup file). The SD card is read-only
in a normal build, so there `config.save()` raises `OSError`: edit the files
on your computer, or assign `s:` to a writable volume. `config.reset()` puts
every setting back to its default.

**Differences:** none between the modes: the settings are Python, set in
Python mode or from BASIC with `%` (`%config.ready = "Ok"`). Programs that
are not KoraCLI do not read them.

## Help

*Works (steps 6d and 8c).*

| Where | How |
|---|---|
| Python | `help(plot)`, `help("PSET")`, `plot?` (or `?plot`); `help()` the overview |
| BASIC | `HELP PLOT`, `HELP LEFT$`; `HELP` alone the overview (in Python mode, `%HELP PLOT`) |
| OS mode | `help plot`; `help` alone lists the commands |
| Any mode | F1 on a word: help on it in the help panel, or the overview |

Help on a BASIC keyword and on the Python function behind it is the same
entry, which says how each language writes it. `HELP PSET`, `HELP PLOT`
and `help(plot)` all show:

```
Python   plot(x, y[, c])
Classic  PSET (x, y)[, c]   PRESET (x, y)[, c]   PSET STEP(dx, dy)
BBC      PLOT k, x, y   PLOT x, y (a point)   POINT x, y

A point, in the drawing colour or c; PRESET in the background colour.
...
```

### The help panel

F1 shows the entry for the word at the cursor (or before it), or with no
word the overview, in a panel over the right-hand side of the screen, as
tall as the text, beside the line you are typing, which stays as it is:

```
10 PSET (100, 50), 4_          │ Help: pset                    │
                               │ Python   plot(x, y[, c])      │
                               │ Classic  PSET (x, y)[, c] ... │
                               │ ...                           │
                               │ F1 more  Esc close  1/2       │
```

- **Paging:** an entry taller than the screen comes in pages; F1 again on
  the same word shows the next, and after the last closes the panel. F1 on
  another word shows that one.
- **Closing:** Esc at the prompt, or F1 past the last page.
- **Commands:** the panel stays open while you type and run commands, and
  follows a font or `display WxH`. Text written under it is kept and shows
  again when it closes.
- **Width:** half the screen, between 24 and 48 columns. On a screen too
  narrow for that and 8 columns beside it, F1 prints the entry instead, and
  what you typed comes back after it.

**Differences:** none between the modes. The panel is the console's
(`CON_PANEL`, `kora.panel(cols, text)` from Python, `console_panel` in
libk): a program may show one of its own the same way.

- **Words:** every keyword of both BASICs (statements, functions and
  operators), and every Python name KoraCLI gives at its prompt (`plot`,
  `peek`, `sound`, `pin`, `config`, `kora.run`, `kora.row`...), found in
  any case. `HELP TOPICS` lists them; the topics `graphics`, `sound`,
  `machine`, `editor` and `settings` say where to start.
- **`help(obj)`** finds the entry by the name the object has at the prompt
  (`help(plot)`, `help(kora.row)`, `help(canvas.circle)`); `help("word")`
  takes the word itself, a BASIC keyword too.
- **The source** is one text file, `sys:koracli/help.txt`: an entry is a
  line `@ word word ...` (the words it is found by) and its text, to the
  next entry. Entries of your own go in `s:help.txt`, read first: the same
  form, for your words or to replace one of KoraCLI's.

**Differences:** Python's own `help()` lists a module's names; KoraCLI's
shows its entry, and for a name without one says so. Each mode shows the
same entry, with all three languages: the mode only decides how you ask.
