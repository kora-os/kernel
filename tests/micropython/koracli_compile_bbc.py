# SPDX-License-Identifier: GPL-3.0-or-later
#
# BBC BASIC's lines compiled to Python (KoraCLI step 8e1, user/koracli/bbc.py's
# Translator over basic.LineTranslator, procedure bodies run as line
# functions) on the unix port: every program here runs as closures and as
# Python, and both must print the same. Covers the expressions and their
# kinds (integers in 32 bits wrapping, * of two integers too big becoming a
# real, reals kept finite, / and ^ always reals, DIV, MOD, shifts, the
# logical operators, comparisons of numbers and strings, string joins, an
# FN's value in each), =, += and -= to integer, real and string variables,
# IF on one line (THEN and ELSE, nested, a line number, without THEN), IF
# over several lines (still the closures'), GOTO and GOSUB to a line or a
# computed one, RETURN, FOR and NEXT (STEP down, NEXT I%,J%, NEXT alone
# after the line's FOR or another's, over several lines, real steps), REPEAT
# and UNTIL (in a line and over lines, nested, loops left open inside),
# END, STOP and CONT, the mistakes and their lines; procedures and
# functions (their bodies, LOCAL and parameters back as they were, a
# recursive FN, a Python function as an FN, ON ERROR); then what is
# Python's: the line functions made, Python's variables read, newer ones
# after a Python FN, BASIC's written to the namespace at once.

import bbc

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
    b = bbc.Interpreter(host.write, None, lambda: "", 40, ns if ns is not None else {})
    b.set_python(to_python)
    return b, host


def same(title, lines, typed=("RUN",), ns=None):
    """The program run as closures and as Python: the output, the same."""
    outs = []
    for to_python in (False, True):
        b, host = make(to_python, None if ns is None else dict(ns))
        for line in lines:
            b.enter(line)
        for text in typed:
            b.execute(text)
        outs.append("".join(host.text))
    print("== " + title)
    print(outs[1], end="")
    check(outs[0] == outs[1], "%s: as Python %r, as closures %r" % (title, outs[1], outs[0]))


same("integers", [
    "10 A%=7:B%=-3:PRINT A%+B%;A%-B%;A%*B%;A% DIV B%;A% MOD B%;-A%;A%/B%",
    "20 C%=2147483647:C%+=1:PRINT C%;-C%",
    "30 D=65536*65536:PRINT D",
    "40 E%=2147483647+1:PRINT E%;2147483647*2",
    "50 PRINT 1<<4;-16>>2;-16>>>28;1<<32;7 AND 3;5 OR 2;6 EOR 3;NOT 0",
    "60 F%=3.9:G%=-3.9:PRINT F%;G%",
], ("RUN", "D%=65536*65536", "H%=1E10"))
same("reals", [
    "10 X=1.5:Y=2:PRINT X+Y;X-Y;X*Y;X/Y;Y^10;2^0.5;-X",
    "30 PRINT 10/4;7/7",
], ("RUN", "Z=1E300:PRINT Z*1E10", "PRINT 1E308+1E308"))
same("strings and comparisons", [
    '10 A$="HELLO":B$=A$+", WORLD":PRINT B$;LEN(B$)',
    '20 A$+="!":PRINT A$;A$="HELLO!";"A"<"B";"B"<="A";1=1.0;2<>2',
    '30 PRINT 1<2;2<1;3>=3;TRUE;FALSE;PI>3',
    '40 C$=1',
])
same("mistakes in expressions", ["10 PRINT 1"],
     ('PRINT "A"+1', 'PRINT 1/0', 'PRINT 5 DIV 0', 'X=1:X-="A"', 'A$-="B"', 'PRINT -"A"',
      'PRINT (-1)^0.5', "PRINT Q", "PRINT Q%", "Q+=1", "PRINT 1E300*1E300"))
same("assignments", [
    "10 A=1:A+=2:A-=0.5:PRINT A",
    "20 B%=10:B%+=5:B%-=20:PRINT B%",
    "30 C%=5:C%+=0.9:PRINT C%",
    "40 D=0:D+=2147483647:D+=1:PRINT D",
    "50 Long_name%=3:long_name%=4:PRINT Long_name%;long_name%",
])
same("IF on one line", [
    "10 FOR I%=1 TO 4",
    '20 IF I%=1 THEN PRINT "ONE";:IF I%<2 THEN PRINT "!"',
    '30 IF I%=2 PRINT "TWO" ELSE IF I%=3 THEN PRINT "THREE" ELSE PRINT "MORE"',
    "40 IF I%=4 THEN 60",
    '50 NEXT:PRINT "NOT HERE":END',
    '60 PRINT "JUMPED";I%:IF 0 THEN PRINT "NO":PRINT "NOR THIS"',
    "70 X=5:IF X THEN X+=1:PRINT X ELSE PRINT \"ZERO\"",
    '80 IF "A"<"B" THEN PRINT "LESS"',
])
same("IF over several lines", [
    "10 FOR I%=1 TO 3",
    "20 IF I%=2 THEN",
    '30   PRINT "TWO"',
    "40 ELSE",
    '50   PRINT "NOT TWO";I%',
    "60 ENDIF",
    "70 NEXT",
])
same("GOTO, GOSUB and RETURN", [
    '10 GOSUB 100:PRINT "BACK";:GOSUB 100:PRINT "AGAIN"',
    "20 N%=0",
    "30 N%+=1:IF N%<5 THEN 30",
    "40 PRINT N%:T%=60:GOTO T%",
    '50 PRINT "NOT HERE"',
    "60 GOSUB 50+150:END",
    '100 PRINT "SUB";:RETURN',
    '200 GOSUB 100:PRINT "NESTED":RETURN',
])
same("FOR and NEXT", [
    "10 FOR I%=1 TO 3:PRINT I%;:NEXT:PRINT",
    "20 FOR I%=10 TO 1 STEP -3:PRINT I%;:NEXT I%:PRINT",
    "30 FOR I%=1 TO 2:FOR J%=1 TO 2:PRINT I%*10+J%;:NEXT J%,I%:PRINT",
    "40 S=0:FOR I=1 TO 3",
    "50 S+=I",
    "60 NEXT I",
    "70 PRINT S;I",
    "80 FOR X=0 TO 1 STEP 0.25:PRINT X;:NEXT:PRINT",
    "90 FOR K%=1 TO 3:FOR L%=1 TO 2",
    "100 NEXT:PRINT K%;:NEXT:PRINT",
    '110 FOR I%=5 TO 1:PRINT "ONCE";I%:NEXT',
    "120 FOR I%=2147483646 TO 2147483647:PRINT I%;:NEXT",
])
same("NEXT's mistakes", ["10 FOR I%=1 TO 2:NEXT:NEXT"], ("RUN", "FOR A$=1 TO 2", "FOR 1=1 TO 2",
                                                          "FOR Z=1 2"))
same("REPEAT and UNTIL", [
    "10 I%=0:REPEAT:PRINT I%;:I%+=1:UNTIL I%=3:PRINT",
    "20 J%=0",
    "30 REPEAT",
    "40 K%=0:REPEAT K%+=1:UNTIL K%=2",
    "50 J%+=1:PRINT J%;",
    "60 UNTIL J%=3:PRINT",
    "70 REPEAT:FOR I%=1 TO 5:IF I%=2 THEN UNTIL TRUE ELSE NEXT",
    '80 PRINT "LEFT";I%',
])
same("REPEAT's mistakes", ["10 UNTIL TRUE"], ("RUN", 'REPEAT:UNTIL "A"'))
same("END, STOP and CONT", [
    "10 A%=1:STOP:A%+=1:PRINT A%",
    '20 PRINT "END":END:PRINT "NOT"',
], ("RUN", "PRINT A%", "CONT", "CONT"))
same("procedures and functions", [
    "10 X=1:PROCshow(5):PRINT X",
    "20 PRINT FNfact(10);FNsq(3)+1;FNtwice(\"AB\")",
    "30 Y%=7:PROClocal:PRINT Y%",
    "40 PRINT FNpy(2)*3",
    "50 END",
    "100 DEF PROCshow(X):LOCAL I%",
    "110 FOR I%=1 TO X:PRINT I%;:NEXT:PRINT",
    "120 ENDPROC",
    "200 DEF FNfact(N%):IF N%<=1 THEN =1 ELSE =N%*FNfact(N%-1)",
    "210 DEF FNsq(A)=A*A",
    "220 DEF FNtwice(S$)=S$+S$",
    "300 DEF PROClocal:LOCAL Y%:Y%=99:Y%+=1:PRINT Y%:ENDPROC",
], ns={"py": lambda x: x + 0.5})
same("ON ERROR", [
    "10 ON ERROR PRINT \"CAUGHT \";REPORT$;\" AT \";ERL:END",
    "20 A%=1:B%=A% DIV 0:PRINT \"NOT\"",
])

# What is Python's.
ns = {"Total": 5.0, "name": "Ada"}
b, host = make(True, ns)
b.enter('10 Total+=1:PRINT Total;" ";name$:PRINT FNbump:PRINT Total')
b.enter("20 New%=3")


def bump():
    ns["Total"] = 100.0
    return 0


ns["bump"] = bump
b.execute("RUN")
print("".join(host.text), end="")
check(b.code[10][3] is not None, "a program line is a function")
check("".join(host.text) == "         6 Ada\n         0\n       100\n",
      "Python's values, and a newer one after a Python FN")
check(ns["Total"] == 100.0 and ns["New"] == 3, "BASIC's written to Python's: %r" % ns)
b.set_python(False)
b.execute("RUN")
check(b.code[10][3] is None, "set_python: the lines as closures")

print("koracli compile bbc: %s" % ("all passed" if not failures else "%d failed" % failures))
