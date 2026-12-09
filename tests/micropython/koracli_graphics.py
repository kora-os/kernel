# Classic BASIC's graphics (KoraCLI step 5e, user/koracli/classicgfx.py):
# GW-BASIC's SCREEN, PSET, PRESET, LINE, CIRCLE, PAINT, POINT, COLOR,
# PALETTE and DRAW on the unix port, where the canvas has no screen: what
# they draw is looked at through the canvas's indexes, in pictures of a
# corner of it, and through POINT. On KoraOS the same statements draw on
# the canvas's screen: the smoke test's `koracli basic graphics`.
import canvas
import classic


class Host:
    def write(self, s):
        print(s, end="")


host = Host()
b = classic.Interpreter(host.write, None, None, 40)


def direct(line):
    print("> " + line)
    b.execute(line)


def picture(x0, y0, w, h):
    s = canvas._surface
    for y in range(y0, y0 + h):
        row = s.buffer[y * s.width + x0:y * s.width + x0 + w]
        print("".join("." if c == 0 else "%x" % (c % 16) for c in row))


# --- SCREEN ---------------------------------------------------------------------------
print("== SCREEN")
direct("PRINT POINT(0, 0)")  # no canvas yet: -1, and none opened
print(canvas.size())
for n in (1, 2, 7, 8, 9, 10, 11, 12, 13):
    b.execute("SCREEN %d" % n)
    print(n, canvas.size(), canvas.colour())
direct("SCREEN 1: PRINT POINT(0), POINT(1)")  # the last point: the centre
print([canvas.palette(i) for i in range(4)])  # CGA's: black, cyan, magenta, white
direct("SCREEN 2")
print([canvas.palette(i) for i in range(2)], canvas.palette(2))
direct("SCREEN 13, 1, 0, 0")  # colour burst kept, page 0
print(canvas.size(), canvas.palette(1))  # VGA's blue again
direct("SCREEN 3")
direct("SCREEN 13, 0, 1")  # pages but 0: refused
direct("SCREEN -1")
direct("SCREEN")
direct('SCREEN "A"')
direct("SCREEN 0")
print(canvas.size())
direct("PSET (5, 5)")  # drawing without SCREEN opens a 320x200 canvas, as Python's does
print(canvas.size(), canvas.point(5, 5))

# --- Points ---------------------------------------------------------------------------
print("== PSET, PRESET, POINT")
direct("SCREEN 13")
direct("PSET (1, 1): PSET (2, 1), 4: PSET STEP(1, 1), 2")
direct("PRINT POINT(1, 1); POINT(2, 1); POINT(3, 2); POINT(0); POINT(1); POINT(2); POINT(3)")
direct("PRESET (1, 1): PRESET (3, 2), 9: PRINT POINT(1, 1); POINT(3, 2)")
direct("PSET (2.5, 1.4), 5: PRINT POINT(3, 1)")  # rounded, as GW-BASIC's
direct("PRINT POINT(-1, 0); POINT(320, 0); POINT(0, 200)")  # off the canvas
direct("PSET (-5, 400)")  # off the canvas: nothing, and no error
direct("PRINT POINT(0); POINT(1)")
direct("PRINT POINT(4)")
direct("PSET (1, 1), 256")
direct("PSET (1, 1), -1")
direct("PSET (40000, 1)")
direct('PSET (1, "A")')
direct("PSET 1, 1")

# --- LINE -----------------------------------------------------------------------------
print("== LINE")
direct("SCREEN 13: LINE (0, 0)-(5, 3), 4")
direct("LINE -(9, 0), 2")  # from the last point
direct("LINE STEP(1, 1)-STEP(0, 3), 1")  # each STEP from the point before it
picture(0, 0, 12, 7)
direct("SCREEN 13: LINE (1, 1)-(6, 4), 3, B: LINE (8, 4)-(11, 1), 5, BF")
direct("LINE (0, 6)-(15, 6), 6, , &HF0F0")  # a style: 16 bits from the top
direct("LINE (0, 7)-(15, 7), 7, , -3856")  # the same, as GW-BASIC's integers
picture(0, 0, 16, 8)
direct("SCREEN 13: LINE (0, 0)-(5, 3), 2, B, &HAAAA")  # a styled box, the pattern going round
picture(0, 0, 7, 5)
direct("PRINT POINT(0); POINT(1)")  # the end of the line
direct("LINE")
direct("LINE (1, 1)")
direct("LINE (1, 1)-(2, 2), 3, X")
direct("LINE (1, 1)-(2, 2), , BF")
direct("LINE (1, 1)-(2, 2), , , &H10000")

# --- CIRCLE ---------------------------------------------------------------------------
print("== CIRCLE")
direct("SCREEN 13: CIRCLE (5, 5), 4")
picture(0, 0, 11, 11)
direct("PRINT POINT(0); POINT(1)")  # the centre
direct("SCREEN 13: CIRCLE (8, 4), 8, 3, , , .5")  # an aspect under 1: flatter
picture(0, 0, 17, 9)
direct("SCREEN 13: CIRCLE (4, 8), 8, 3, , , 2")  # over 1: taller
picture(0, 0, 9, 17)
direct("SCREEN 13: CIRCLE (6, 6), 5, 2, 0, 3.1416")  # the top half
picture(0, 0, 13, 9)
direct("SCREEN 13: CIRCLE (6, 6), 5, 2, -1.5708, -3.14159")  # a quarter and its radii
picture(0, 0, 13, 9)
direct("SCREEN 13: CIRCLE (6, 6), 5, 2, 4.7124")  # from the bottom round to the right
picture(0, 0, 13, 13)
direct("CIRCLE (6, 6), 5, 2, 7")
direct("CIRCLE (6, 6), 5, 2, , , 0")
direct("CIRCLE (6, 6)")
direct("CIRCLE STEP(1, 1), 2: PRINT POINT(0); POINT(1)")

# --- PAINT ----------------------------------------------------------------------------
print("== PAINT")
direct("SCREEN 13: CIRCLE (5, 5), 4, 2: PAINT (5, 5), 2")  # up to its own colour
picture(0, 0, 11, 11)
direct("SCREEN 13: CIRCLE (5, 5), 4, 2: PSET (5, 5), 4: PAINT (5, 3), 3, 2")  # up to a border
picture(0, 0, 11, 11)
direct("PRINT POINT(0); POINT(1)")
direct("COLOR 9: PAINT (0, 0)")  # COLOR's colour, up to it: the rest outside
direct("PRINT POINT(0, 0); POINT(319, 199); POINT(5, 5)")
direct('PAINT (1, 1), "A"')  # GW-BASIC's tiles: not here
direct("PAINT (1, 1), 3, 300")

# --- COLOR, CLS, PALETTE --------------------------------------------------------------
print("== COLOR, CLS, PALETTE")
# No canvas (SCREEN 0): COLOR and PALETTE are the text's, CGA's 16; the text
# in a colour PALETTE changes takes the new one. They open no canvas.
direct("SCREEN 0: COLOR 14, 1")
direct("COLOR 20")  # blinking red: steady here
direct("PALETTE 4, 63: PALETTE 1, 10, 20, 30: PALETTE 2, 1")  # the text's 4 and 1 again
direct("PALETTE")  # CGA's again
direct("COLOR 32")
direct("COLOR , 16")
direct("PALETTE 16, 1")
print(canvas.size())
direct("SCREEN 13: COLOR 4: PSET (0, 0): COLOR , 1: PRESET (1, 0): PRINT POINT(0, 0); POINT(1, 0)")
print(canvas.colour(), canvas._paper)
direct("COLOR 2, 3: CLS 1: PRINT POINT(5, 5); POINT(0); POINT(1)")  # the background, centred
direct("COLOR")  # nothing
print(canvas.colour(), canvas._paper)
direct("COLOR 256")
direct("COLOR , -1")
direct("PSET (0, 0), 4: CLS 2: PRINT POINT(0, 0)")  # the text only: the canvas kept
direct("CLS: PRINT POINT(0, 0)")  # both
direct("CLS 3")
direct("PALETTE 4, 10, 20, 30: PALETTE 5, 63: PALETTE 6, 20: PALETTE 7, 9")
print(canvas.palette(4), canvas.palette(5), canvas.palette(6), canvas.palette(7))
direct("PALETTE 5, -1")  # GW-BASIC's "leave it"
print(canvas.palette(5))
direct("PALETTE")  # VGA's again
print(canvas.palette(4), canvas.palette(5))
direct("PALETTE 4, 64")
direct("PALETTE 4, 1, 2, 256")
direct("PALETTE 256, 1, 2, 3")
direct("PALETTE 4, 1, 2")
direct("SCREEN 0: CLS 1")  # CLS 1 without a canvas opens one, cleared
print(canvas.size())
direct("SCREEN 0: CLS")  # CLS without one: the text only
print(canvas.size())

# --- DRAW -----------------------------------------------------------------------------
print("== DRAW")
direct('SCREEN 13: DRAW "BM1,1 R4 D4 L4 U4": PRINT POINT(0); POINT(1)')
direct('DRAW "BM8,1 F3 BM8,1 E0 BM15,1 G3 BM15,7 H2"')
picture(0, 0, 17, 8)
direct('SCREEN 13: DRAW "BM2,2 NR4 ND4 NF3 C4 BM10,2 M+3,+2 M14,6 C2 M-2,0"')
picture(0, 0, 16, 8)
direct('SCREEN 13: DRAW "BM2,6 S8 R2 S4 A1 R3 A2 R2 A3 R2 A0"')  # S8: 2 pixels a unit; A turns
picture(0, 0, 8, 8)
direct('SCREEN 13: DRAW "BM2,2 TA45 R4 TA-45 R4 TA0"')  # TA: any angle
picture(0, 0, 9, 6)
direct('SCREEN 13: DRAW "C2 BM1,1 R6 D4 L6 U4 BM3,3 P4,2"')  # P: paint, up to a border
picture(0, 0, 8, 6)
direct('SCREEN 13: N = 3: S$ = "R=N; D=N;": DRAW "BM0,0 XS$; XS$;": PRINT POINT(0); POINT(1)')
direct('DRAW "bm 0,0; r 2 ;d2"')  # small letters, spaces and semicolons
direct('DRAW "BM0,0 U"')  # a direction alone: 1
direct('PRINT POINT(0); POINT(1)')
direct('DRAW ""')
direct('DRAW "Q"')
direct('DRAW "B"')
direct('DRAW "A4"')
direct('DRAW "TA400"')
direct('DRAW "S0"')
direct('DRAW "C256"')
direct('DRAW "M1"')
direct('DRAW "P4"')
direct('DRAW "R=S$;"')
direct('DRAW "XN;"')
direct('DRAW "X1A;"')
direct('L$ = "XL$;": DRAW L$')  # X inside X, without end
direct("DRAW 1")

# --- Programs, names, Python ----------------------------------------------------------
print("== programs")
for line in ("10 SCREEN 13", "20 FOR I = 0 TO 7", "30 LINE (I, 0)-(I, I), I",
             "40 NEXT", "50 PRINT POINT(7, 7); POINT(0); POINT(1)"):
    b.enter(line)
direct("RUN")
picture(0, 0, 8, 8)
direct("LIST 30")
direct("DRAWN = 1: COLORS = 2: POINTS = 3: PRINT DRAWN; COLORS; POINTS")  # names may start with them
direct("LINE = 1")
b.enter("10pset(1,1),2:circle(5,5),3:line-(9,9),4,bf:drawq$")  # crunched, small letters
direct("LIST 10")
canvas.plot(0, 0, 9)  # Python's drawing: the same canvas
direct("PRINT POINT(0, 0)")
direct("SCREEN 0")
print(canvas.size())
