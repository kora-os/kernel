# SPDX-License-Identifier: GPL-3.0-or-later
#
# BBC BASIC's lines compiled to Python (KoraCLI steps 8e1 and 8e2, user/koracli/bbc.py's
# Translator over basic.LineTranslator, procedure bodies run as line
# functions) on the unix port: every program here runs as closures and as
# Python, and both must print the same. Covers the expressions and their
# kinds (integers in 32 bits wrapping, * of two integers too big becoming a
# real, reals kept finite, / and ^ always reals, DIV, MOD, shifts, the
# logical operators, comparisons of numbers and strings, string joins, an
# FN's value in each), =, += and -= to integer, real and string variables,
# IF on one line (THEN and ELSE, nested, a line number, without THEN), IF
# over several lines, GOTO and GOSUB to a line or a
# computed one, RETURN, FOR and NEXT (STEP down, NEXT I%,J%, NEXT alone
# after the line's FOR or another's, over several lines, real steps), REPEAT
# and UNTIL (in a line and over lines, nested, loops left open inside),
# END, STOP and CONT, the mistakes and their lines; procedures and
# functions (their bodies, LOCAL and parameters back as they were, a
# recursive FN, a Python function as an FN, ON ERROR); then what is
# Python's: the line functions made, Python's variables read, newer ones
# after a Python FN, BASIC's written to the namespace at once. Step 8e2
# adds the built-in functions (and their mistakes), arrays' elements read
# and written (+= and -= too, made without a DIM, out of range), PRINT's
# fields, @%, ~, TAB, SPC and an FN's value of either kind, WHILE and
# ENDWHILE (nested, over lines, never entered), CASE (numbers, strings, no
# match, the wrong kind), IF over several lines (nested, ELSE, a missing
# ENDIF), ON GOTO and ON GOSUB (ELSE, computed lines, out of range) and the
# calls (parameters, RETURN parameters, LOCAL, recursion, wrong arguments).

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

# Step 8e2: the built-ins, arrays, PRINT, WHILE, CASE, ON, IF over several
# lines, the calls and LOCAL.
same("built-in functions", [
    "10 PRINT ABS(-3);ABS(-2147483648);ABS(-2.5);INT(2.7);INT(-2.5);INT(1E10);SGN(-4);SGN(0)",
    "20 PRINT SQR(16);LN(1);LOG(1000);EXP(0);ACS(1);ASN(0);SIN(0);COS(0);TAN(0);ATN(0)",
    "30 PRINT DEG(PI);RAD(180);ASC(\"A\");ASC(\"\");LEN(\"ABC\");VAL(\"12.5X\");CHR$(65)",
    "40 A$=\"HELLO\":PRINT LEFT$(A$,2);\" \";LEFT$(A$);\" \";RIGHT$(A$,3);\" \";RIGHT$(A$)",
    "50 PRINT MID$(A$,2,3);\" \";MID$(A$,3);\" \";INSTR(A$,\"L\");INSTR(A$,\"L\",4);"
    "INSTR(A$,\"Z\");\" \";STRING$(3,\"AB\")",
    "60 PRINT STR$(12.5);STR$~255;\" \";SIN RAD 90;ABS -2+1;LEN A$*2",
    "70 X%=TIME:PRINT X%>=0;POS;COUNT;VPOS;RND(1)<1;RND(-5);ERR",
], ("RUN", "PRINT SQR(-1)", "PRINT LN(0)", "PRINT EXP(1000)", "PRINT ACS(2)",
    "PRINT LEN(5)", "PRINT CHR$(\"A\")", "PRINT LEFT$(\"A\")+1", "PRINT MID$(\"A\")"))
same("arrays", [
    "10 DIM A(5),B%(2,3),C$(2):A(1)=1.5:B%(1,2)=7.9:C$(2)=\"X\"",
    "20 FOR I%=0 TO 5:A(I%)+=I%:NEXT:B%(1,2)-=1:C$(2)+=\"Y\"",
    "30 PRINT A(1);A(5);B%(1,2);B%(0,0);C$(2);A(1)+B%(1,2)",
    "40 FOR I%=1 TO 3:A(I%)=A(I%-1)*2+I%:NEXT:PRINT A(3);A(2.7)",
    "50 D(3)=4:PRINT D(3);D(10)",
    "60 P%=4:PRINT A(P%-1)",
], ("RUN", "PRINT A(6)", "PRINT A(-1)", "PRINT B%(1)", "A(9)=1", "C$(1)=2", "PRINT A(\"X\")",
    "B%(1,2)+=2147483647", "PRINT B%(1,2)"))
same("PRINT", [
    "10 PRINT 1,2;3;\"A\",\"B\";~255;'4",
    "20 PRINT \"X\";:PRINT \"Y\",:PRINT \"Z\"",
    "30 PRINT TAB(5);\"T\";SPC(3);\"S\";TAB(2);\"N\"",
    "40 @%=&20209:PRINT PI;1/3:@%=10:PRINT 1E10;-0.5;2^31",
    "50 PRINT ~-1;~16;\"/\";~10.7",
    "60 PRINT",
    "70 PRINT FNs;FNn;\" \";FNs+\"!\"",
    "80 END",
    "90 DEF FNs=\"STR\"",
    "100 DEF FNn=42",
], ("RUN", "PRINT 1;\"A\";1/0", "PRINT TAB(3,1);\"Q\""))
same("WHILE and ENDWHILE", [
    "10 I%=0:WHILE I%<5:I%+=1:ENDWHILE:PRINT I%",
    "20 J=0:WHILE J<3",
    "30 K%=0:WHILE K%<2:K%+=1:PRINT J;K%;:ENDWHILE",
    "40 J+=1",
    "50 ENDWHILE:PRINT",
    "60 WHILE FALSE:PRINT \"NO\":ENDWHILE:PRINT \"YES\"",
    "70 WHILE 0",
    "80 PRINT \"NO\"",
    "90 ENDWHILE:PRINT \"DONE\"",
], ("RUN", "ENDWHILE", "WHILE 1:PRINT \"X\""))
same("CASE", [
    "10 FOR I%=1 TO 5",
    "20 CASE I% OF",
    "30 WHEN 1:PRINT \"ONE\";",
    "40 WHEN 2,3:PRINT \"TWO OR THREE\";",
    "50 OTHERWISE:PRINT \"OTHER\";",
    "60 ENDCASE:PRINT I%",
    "70 NEXT",
    "80 A$=\"B\":CASE A$ OF",
    "90 WHEN \"A\":PRINT \"A\"",
    "100 WHEN \"B\":PRINT \"B\"",
    "110 ENDCASE",
    "120 CASE 9 OF",
    "130 WHEN 1:PRINT \"NO\"",
    "140 ENDCASE:PRINT \"NONE\"",
    "150 CASE 1 OF",
    "160 WHEN \"A\":PRINT \"NO\"",
    "170 ENDCASE",
], ("RUN", "CASE 1 OF", "CASE 1 OF 2"))
same("IF over several lines", [
    "10 FOR I%=1 TO 3",
    "20 IF I%=2 THEN",
    "30 PRINT \"TWO\"",
    "40 ELSE",
    "50 PRINT \"NOT TWO\";I%",
    "60 IF I%=3 THEN",
    "70 PRINT \"THREE\"",
    "80 ENDIF",
    "90 ENDIF",
    "100 NEXT",
    "110 IF FALSE THEN",
    "120 PRINT \"NO\"",
    "130 ENDIF:PRINT \"END\"",
    "140 IF TRUE THEN",
    "150 PRINT \"MISSING\"",
], ("RUN",))
same("ON", [
    "10 FOR I%=1 TO 4",
    "20 ON I% GOTO 30,40,50 ELSE PRINT \"ELSE\";I%:GOTO 70",
    "30 PRINT \"A\":GOTO 70",
    "40 PRINT \"B\":GOTO 70",
    "50 PRINT \"C\"",
    "70 NEXT",
    "80 FOR I%=1 TO 2:ON I% GOSUB 200,210:NEXT",
    "90 ON 3 GOSUB 200,210 ELSE PRINT \"OUT\"",
    "100 L%=40:ON 1 GOTO L%+10",
    "200 PRINT \"S1\":RETURN",
    "210 PRINT \"S2\":RETURN",
], ("RUN", "ON 5 GOTO 30", "ON 0 GOTO 30", "ON \"A\" GOTO 30", "ON 1 PRINT"))
same("calls and LOCAL", [
    "10 X=5:Y$=\"OUT\":PROCshow(1,\"ONE\"):PRINT X;Y$",
    "20 A%=1:PROCinc(A%):PRINT A%:PROCback(A%):PRINT A%",
    "30 PRINT FNsum(3,4);FNfact(6);FNjoin(\"A\",\"B\")",
    "40 DIM V(3):V(2)=9:PRINT FNtwice(V(2))",
    "50 END",
    "100 DEF PROCshow(N,S$):LOCAL X,Y$:X=N*10:Y$=S$:PRINT X;Y$",
    "110 ENDPROC",
    "120 DEF PROCinc(B%):B%+=1:ENDPROC",
    "130 DEF PROCback(RETURN C%):C%+=10:ENDPROC",
    "140 DEF FNsum(P,Q)=P+Q",
    "150 DEF FNfact(N%):IF N%<2 THEN =1",
    "160 =N%*FNfact(N%-1)",
    "170 DEF FNjoin(A$,B$)",
    "180 LOCAL C$:C$=A$+B$",
    "190 =C$+C$",
    "200 DEF FNtwice(Z)=Z*2",
], ("RUN", "PROCshow(1)", "PROCshow(\"A\",\"B\")", "PRINT FNsum(1,\"A\")", "PROCnone",
    "LOCAL Z", "=1"))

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
