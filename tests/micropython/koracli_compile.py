# SPDX-License-Identifier: GPL-3.0-or-later
#
# Classic BASIC's lines compiled to Python (KoraCLI step 8d1,
# user/koracli/classic.py's Translator, basic.Runtime's run of line
# functions) on the unix port: every program here runs as closures and as
# Python, and both must print the same. Covers the expressions (operators,
# precedence, strings, numbers kept as they are, % and its overflow), LET,
# IF/THEN/ELSE (nested, with a line number, skipping the rest), GOTO, GOSUB
# and RETURN, FOR and NEXT (STEP down, NEXT I,J, NEXT alone, a loop in one
# line and over several, inside IF, round the loop in one line, a GOTO to
# its own line), END, STOP and CONT in the middle of a line, a break (ESC)
# in the middle of a line and CONT, the errors and their lines, the
# statements still closures (PRINT, DIM, arrays, functions, DEF FN, READ,
# SWAP, ON); then what is Python's: the line functions made (a typed line
# too), Python's variables read, newer ones after SYS, BASIC's written to
# the namespace at once, a line edited compiled again, set_python switching.

import basic
import classic

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Host:
    def __init__(self):
        self.text = []

    def write(self, s):
        self.text.append(s)


def make(to_python, ns=None):
    host = Host()
    b = classic.Interpreter(host.write, None, lambda: "", 40, ns if ns is not None else {})
    b.set_python(to_python)
    return b, host


def both(lines, typed=("RUN",), ns=None, setup=None):
    """The program run as closures and as Python: the output, the same."""
    outs = []
    for to_python in (False, True):
        b, host = make(to_python, None if ns is None else dict(ns))
        if setup is not None:
            setup(b)
        for line in lines:
            b.enter(line)
        for text in typed:
            b.execute(text)
        outs.append("".join(host.text))
    return outs


def same(title, lines, typed=("RUN",), ns=None, setup=None):
    old, new = both(lines, typed, ns, setup)
    print("== " + title)
    print(new, end="")
    check(old == new, "%s: as Python %r, as closures %r" % (title, new, old))


same("operators", [
    "10 PRINT 1+2*3;(1+2)*3;-2^2;2^-1;2^3^2;7 MOD 3;-7 MOD 3;7\\2;-7\\2",
    "20 PRINT 5 AND 3;5 OR 3;5 XOR 3;NOT 0;NOT -1;1<2;2<1;1=1;1<>1;2>=2;1<=0",
    '30 PRINT "A"<"B";"B"="B";"AB"+"C";-(3);+4;1/4;10/3',
    "40 A=1:B=2:C=A<B AND B<3:PRINT C;A=B;A<>B;NOT A<B",
    "50 PRINT 1E10*1E10;.1+.2;123456789*10;1E-5",
])
same("integer variables", [
    "10 A%=7.9:B%=-7.9:C%=A%/2:PRINT A%;B%;C%",
    "20 D%=2147483647:PRINT D%",
    "30 D%=D%+1",
    "40 PRINT \"not here\"",
])
same("strings", [
    '10 A$="HELLO":B$=A$+", "+"WORLD":PRINT B$',
    '20 IF A$="HELLO" THEN PRINT "YES" ELSE PRINT "NO"',
    '30 A$="":PRINT A$;"|"',
])
same("IF, THEN and ELSE", [
    "10 FOR I=1 TO 4",
    "20 IF I=1 THEN PRINT \"ONE\";:IF I<2 THEN PRINT \"!\"",
    "30 IF I=2 THEN PRINT \"TWO\" ELSE IF I=3 THEN PRINT \"THREE\" ELSE PRINT \"MORE\"",
    "40 IF I=4 THEN 60",
    "50 NEXT:PRINT \"NOT HERE\":END",
    "60 PRINT \"JUMPED\";I:IF 0 THEN PRINT \"NO\":PRINT \"NOR THIS\"",
    "70 IF 1 GOTO 90",
    "80 PRINT \"SKIPPED\"",
    "90 X=5:IF X THEN X=X+1:PRINT X ELSE PRINT \"ZERO\"",
])
same("GOTO, GOSUB and RETURN", [
    "10 GOSUB 100:PRINT \"BACK\";:GOSUB 100:PRINT \"AGAIN\"",
    "20 N=0",
    "30 N=N+1:IF N<5 THEN 30",
    "40 PRINT N:GOTO 60",
    "50 PRINT \"NOT HERE\"",
    "60 GOSUB 200:END",
    "100 PRINT \"SUB\";:RETURN",
    "200 GOSUB 100:PRINT \"NESTED\":RETURN",
])
same("FOR and NEXT", [
    "10 FOR I=1 TO 3:PRINT I;:NEXT:PRINT",
    "20 FOR I=10 TO 1 STEP -3:PRINT I;:NEXT I:PRINT",
    "30 FOR I=1 TO 2:FOR J=1 TO 2:PRINT I*10+J;:NEXT J,I:PRINT",
    "40 FOR I=1 TO 3",
    "50 S=S+I",
    "60 NEXT I",
    "70 PRINT S;I",
    "80 FOR K%=1 TO 3:PRINT K%;:NEXT:PRINT K%",
    "90 FOR I=5 TO 1:PRINT \"ONCE\";I:NEXT",
    "100 IF 1 THEN FOR I=1 TO 2:PRINT \"IN\";I;:NEXT:PRINT",
    "110 FOR I=1 TO 3:FOR J=1 TO 3:IF J=2 THEN NEXT I",
    "120 PRINT \"I\";I;\"J\";J",
    "130 FOR I=1 TO 0.5 STEP .25:PRINT I;:NEXT:PRINT",
])
same("NEXT without FOR", ["10 FOR I=1 TO 2:NEXT:NEXT"])
same("END, STOP and CONT", [
    "10 A=1:STOP:A=A+1:PRINT A",
    "20 PRINT \"END\":END:PRINT \"NOT\"",
], ("RUN", "PRINT A", "CONT", "CONT"))
same("errors and their lines", [
    "10 A=1",
    "20 B=A/0",
], ("RUN", "PRINT 1/0", "A$=1", "GOTO 99", "X=2^1E9", "PRINT A"))
same("statements still closures", [
    "10 DIM A(3):FOR I=0 TO 3:A(I)=I*I:NEXT:PRINT A(2)+A(3)",
    '20 DEF FNF(X)=X*2+1:PRINT FNF(3);LEN("ABC");LEFT$("HELLO",2);ABS(-3)',
    "30 READ X,Y$:PRINT X;Y$",
    "40 P=1:Q=2:SWAP P,Q:PRINT P;Q",
    "50 ON 2 GOSUB 100,110:PRINT \"BACK\"",
    '60 DATA 42,"HI"',
    "70 END",
    "100 PRINT \"ONE\":RETURN",
    "110 PRINT \"TWO\":RETURN",
])


def breaker(b):
    """SYS "brk": a break (ESC) the first time, nothing after."""
    calls = []

    def brk():
        calls.append(1)
        if len(calls) == 1:
            raise KeyboardInterrupt
    b.ns["brk"] = brk


same("a break in the middle of a line, and CONT", [
    '10 X=1:SYS "brk":X=X+1:PRINT X',
], ("RUN", "CONT"), setup=breaker)

# What is Python's.
b, host = make(True)
b.enter("10 X=X+1:PRINT X")
b.execute("RUN")
check(b.code[10][3] is not None, "a program line is a function")
b.execute("Y=2")
check(b.direct[2] is not None, "a line typed is one too")
b.set_python(False)
check(b.code == {}, "set_python: the lines compiled again")
b.execute("RUN")
check(b.code[10][3] is None, "as closures")
b.set_python(True)

ns = {"Total": 5.0, "name": "Ada"}
b, host = make(True, ns)
b.enter('10 TOTAL=TOTAL+1:PRINT TOTAL;NAME$:SYS "bump":PRINT TOTAL')
b.enter("20 NEW1=3")


def bump():
    ns["Total"] = 100.0


ns["bump"] = bump
b.execute("RUN")
print("".join(host.text), end="")
check("".join(host.text) == " 6 Ada\n 100 \n", "Python's values, and a newer one after SYS")
check(ns["Total"] == 100.0 and ns["NEW1"] == 3.0, "BASIC's written to Python's: %r" % ns)
host.text = []
b.enter('10 PRINT "EDITED"')
b.execute("RUN")
check("".join(host.text) == "EDITED\n", "an edited line compiled again")

print("koracli compile: %s" % ("all passed" if not failures else "%d failed" % failures))
