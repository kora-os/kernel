# BBC BASIC's graphics (KoraCLI step 5f, user/koracli/bbcgfx.py): BASIC
# V's MODE, GCOL, COLOUR, CLG, ORIGIN, PLOT, MOVE, DRAW, POINT, FILL, LINE,
# CIRCLE, ELLIPSE, RECTANGLE and VDU on the unix port, where the canvas has
# no screen: what they draw is looked at through the canvas's indexes, in
# pictures of its top left corner, and through POINT. Terminal codes are
# printed with ESC as ^[. On KoraOS the same statements draw on the
# canvas's screen: the smoke test's `koracli bbc graphics`.
import canvas
import bbc


class Host:
    def write(self, s):
        print(s.replace("\x1b", "^["), end="")


host = Host()
b = bbc.Interpreter(host.write, None, None, 40)


def direct(line):
    print("> " + line)
    b.execute(line)
    print()


def picture(w, h, x0=0, y0=0):
    s = canvas._surface
    for y in range(y0, y0 + h):
        row = s.buffer[y * s.width + x0:y * s.width + x0 + w]
        print("".join("." if c == 0 else "%x" % (c % 16) for c in row))


# In MODE 1 (320x256, 4 units a pixel) the top left pixel is x 0 to 3, y
# 1020 to 1023; pixel (i, j) from the top left is 4i, 1023 - 4j.

# --- MODE -----------------------------------------------------------------------------
print("== MODE")
direct("PRINT POINT(0, 0)")  # no canvas: -1, and none opened
print(canvas.size())
for n in (0, 1, 2, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15, 18, 19, 20, 21, 25, 26, 27, 28):
    b.execute("MODE %d" % n)
    print(n, canvas.size(), canvas.colour(), canvas._paper)
direct("MODE 1")
print([canvas.palette(i) for i in range(4)], canvas.palette(4))  # 4 is VGA's red
direct("MODE 2")
print([canvas.palette(i) for i in range(16)])  # 8 to 15 are 0 to 7, steady
direct("MODE 13")
print(canvas.palette(1))  # VGA's blue
for n in (3, 6, 7):
    direct("MODE 9: MODE %d" % n)  # text: the canvas closed
    print(canvas.size())
direct("MODE 16")
direct("MODE -1")
direct("MODE")
direct('MODE "1"')
b.enter("10 MO.4: GC.1: MOV.0, 0: DR.8, 8")  # abbreviations, stored in full
direct("LIST 10")
direct("LINE 0, 0, 4, 4")  # drawing without MODE: MODE 12's canvas
print(canvas.size(), canvas.colour())
b.execute("MODE 7")
direct("ORIGIN 640, 512: VDU 5: MOVE -640, 511: PRINT \"A\"")  # the origin and VDU 5 kept
print(canvas.size())
picture(8, 8)

# --- PLOT: points and lines -----------------------------------------------------------
print("== PLOT, MOVE, DRAW, POINT")
direct("MODE 1: PLOT 69, 0, 1023: PLOT 69, 8, 1019: PLOT 4, 16, 1023: PLOT 1, 16, -8")
picture(9, 3)
direct("PRINT POINT(0, 1023); POINT(3, 1020); POINT(4, 1023); POINT(16, 1015); POINT(-1, 0); POINT(0, 1024)")
direct("MODE 1: MOVE 0, 1023: DRAW 20, 1003: DRAW BY 20, 0: POINT 0, 1003: POINT BY 4, 0")
picture(12, 7)
direct("MODE 1: MOVE 0, 1023: PLOT 21, 44, 1023")  # 16: dotted
direct("MOVE 0, 1019: PLOT 13, 44, 1019")  # 8: the last point left out
direct("MOVE 0, 1015: PLOT 37, 44, 1015")  # 32: the first left out
direct("MOVE 0, 1011: PLOT 45, 44, 1011")  # 40: both
direct("MOVE 0, 1007: PLOT 61, 44, 1007")  # 56: dotted, both left out
picture(13, 5)
direct("MODE 1: PLOT 4, 0, 1023: PLOT 7, 8, 1023: GCOL 0, 130: PLOT 7, 16, 1023")  # 3: the background
picture(6, 1)
direct("PLOT 6, 0, 1023: PRINT POINT(0, 1023); POINT(8, 1023)")  # 2: inverted, 3 - c
direct("PLOT 4, 0, 1023: PLOT 2, 8, 0: PRINT POINT(0, 1023); POINT(8, 1023)")  # inverted again
direct("PLOT 300, 0, 0: PLOT 232, 0, 0: PLOT 208, 0, 0")  # wraps at 256; sprites, fonts: a move
direct("PLOT 0, 0")  # PLOT x, y: a point
direct("PLOT 1")
direct('PLOT 4, "A", 1')

# --- LINE, ORIGIN, coordinates --------------------------------------------------------
print("== LINE, ORIGIN")
direct("MODE 1: LINE 0, 1023, 20, 1023: LINE 0, 1019, 0, 1007")
picture(6, 5)
direct("MODE 1: ORIGIN 0, 1023: LINE 0, 0, 8, -8: PRINT POINT(0, 0); POINT(0, -4)")
picture(3, 3)
direct("MODE 1: MOVE 65536, 1023 + 65536: DRAW 8, 1023")  # 16 bits: 65536 is 0
picture(3, 1)
direct("MOVE 32767, 0: PRINT POINT(-65536, 1023 - 65536)")
direct("MOVE 0, 0: DRAW 1E10, 0")  # too big for BBC BASIC's integers
direct("ORIGIN 1")

# --- GCOL -----------------------------------------------------------------------------
print("== GCOL")
direct("MODE 1: GCOL 1: PLOT 69, 0, 1023: GCOL 0, 2: PLOT 69, 4, 1023: GCOL 7: PLOT 69, 8, 1023")
picture(3, 1)  # 7 is 3 in four colours
print(canvas.colour(), canvas._paper)
direct("GCOL 130: CLG: PRINT POINT(0, 0)")  # from 128: the background
print(canvas.colour(), canvas._paper)
direct("MODE 9: GCOL 0, 6: RECTANGLE FILL 0, 1023, 12, -8")
for a in (1, 2, 3, 4, 5, 6, 7):  # OR, AND, EOR, invert, nothing, AND NOT, OR NOT
    b.execute("GCOL %d, 3: POINT 0, 1023: GCOL 0, 6" % a)
    print(a, b.graphics().point(0, 1023))
    b.execute("POINT 0, 1023")
direct("MODE 9: GCOL 3, 5: CIRCLE FILL 8, 1015, 8: CIRCLE FILL 8, 1015, 8")  # EOR twice: nothing
picture(6, 6)
direct("GCOL 3, 5: CIRCLE 12, 1011, 8")  # each pixel once, though drawn as quarters
picture(6, 6)
direct("MODE 13: GCOL 127: GCOL 200: POINT 0, 1023: PRINT POINT(0, 1023)")  # 256 colours: to 127
print(canvas._paper)  # 200 is the background 72
direct("GCOL 0")
direct("GCOL 0, 1, 2")

# --- COLOUR, VDU 19, VDU 20 -----------------------------------------------------------
print("== COLOUR")
b.execute("MODE 7")
direct("COLOUR 1: COLOUR 130: COLOUR 15")  # no canvas: the BBC's colours, 8 to 15 steady
# No canvas: VDU 19 is the text's palette, and opens none; the text in the
# colour changed takes the new one, foreground and background.
direct("COLOUR 1, 4: COLOUR 1")  # 1 is blue
direct("COLOUR 2: COLOUR 2, 0, 255, 128")  # the text in 2 (and on 2): the new one at once
direct("COLOUR 129: COLOUR 18, 6")  # 18 is 2: the foreground only
direct("VDU 19, 2, 24, 0, 0, 0")  # the border: nothing
print(canvas.size())
direct("VDU 20: COLOUR 1: COLOUR 2")  # the BBC's again
direct("COLOUR 1, 5: MODE 7: COLOUR 1")  # MODE too
print(canvas.size())
direct("MODE 1: COLOUR 2: COLOUR 129")  # the mode's: yellow, red
direct("COLOUR 1, 4: COLOUR 2, 10, 20, 30: COLOUR 6, 1, 2, 3")  # the BBC's blue; any; 6 is 2
print([canvas.palette(i) for i in range(4)])
direct("COLOUR 2")  # the text in that colour
direct("VDU 19, 3, 24, 0, 0, 0, 19, 3, 17, 0, 0, 0")  # the border, flashing: nothing
print(canvas.palette(3))
direct("GCOL 3, 1: VDU 20")  # the colours as the mode starts them
print([canvas.palette(i) for i in range(4)], canvas.colour(), canvas._paper)
direct("MODE 13: COLOUR 1, 1, 2, 3: VDU 20")
print(canvas.palette(1))
direct("COLOUR 1, 2, 3")
direct("COLOUR")

# --- Fills ----------------------------------------------------------------------------
print("== fills")
direct("MODE 1: MOVE 0, 1023: MOVE 40, 1023: PLOT 85, 0, 987")  # 80: a triangle
picture(12, 10)
direct("MODE 1: MOVE 0, 1023: PLOT 97, 16, -12")  # 96: a rectangle, relative
picture(6, 5)
direct("MODE 1: MOVE 0, 1023: MOVE 16, 1023: PLOT 117, 24, 1011")  # 112: a parallelogram
picture(8, 5)
direct("MODE 1: RECTANGLE 0, 1023, 16, -12: RECTANGLE FILL 24, 1023, 8")  # h is w
picture(10, 5)
direct("MODE 1: GCOL 1: LINE 0, 1023, 0, 1003: LINE 36, 1023, 36, 1003: GCOL 2")
direct("PLOT 77, 16, 1023: PLOT 77, 0, 1023")  # 72: over the background, both ways
direct("PLOT 93, 0, 1019")  # 88: right, up to the background (the line's 1 only)
direct("PLOT 109, 16, 1015")  # 104: both ways, up to the foreground (past the lines)
direct("GCOL 3, 1: PLOT 125, 0, 1011")  # 120: right, over the foreground (1, EORed)
picture(11, 4)
direct("MODE 1: GCOL 1: RECTANGLE 0, 1023, 20, -16: GCOL 2: FILL 8, 1015: FILL 40, 1015")
picture(8, 6)  # 128: the background's area, inside; outside, all the rest
direct("PRINT POINT(1000, 0)")
direct("FILL 8, 1015")  # not the background: nothing
direct("MODE 1: GCOL 1: RECTANGLE 0, 1023, 20, -16: GCOL 3: PLOT 69, 8, 1015: GCOL 1")
direct("GCOL 130: PLOT 143, 4, 1019")  # 136: up to the foreground, in the background
picture(8, 6)
direct("MODE 1: GCOL 3, 3: FILL 0, 0: PRINT POINT(0, 0)")  # with an action: 0 EOR 3

# --- Circles, ellipses, arcs ----------------------------------------------------------
print("== CIRCLE, ELLIPSE, arcs")
direct("MODE 1: CIRCLE 20, 1003, 16")
picture(11, 11)
direct("PRINT POINT(36, 1003)")  # the cursor is on it
direct("MOVE 0, 0: PLOT 5, 0, 0: PRINT POINT(36, 1003)")
direct("MODE 1: CIRCLE FILL 20, 1003, 16")
picture(11, 11)
direct("MODE 1: MOVE 20, 1003: PLOT 145, 0, 16")  # PLOT 145: through a point, any way
picture(11, 11)
direct("MODE 1: ELLIPSE 32, 1011, 32, 8")
picture(17, 7)
direct("MODE 1: ELLIPSE FILL 32, 1011, 32, 8")
picture(17, 7)
direct("MODE 1: ELLIPSE 16, 1003, 16, 4, PI / 2")  # upright
picture(7, 11)
direct("MODE 1: ELLIPSE 24, 999, 24, 8, PI / 4")  # slanted
picture(13, 13)
direct("MODE 1: ELLIPSE FILL 24, 999, 24, 8, PI / 4")
picture(13, 13)
direct("MODE 1: MOVE 24, 999: MOVE 48, 999: PLOT 205, 40, 1015")  # PLOT 205: sheared
picture(13, 13)
direct("MODE 1: ELLIPSE 24, 999, 24, 0: ELLIPSE 24, 999, 0, 16: ELLIPSE 24, 1019, 0, 0")
picture(13, 13)
direct("MODE 1: MOVE 24, 999: MOVE 44, 999: PLOT 165, 24, 1019")  # 160: an arc, a quarter
picture(13, 13)
direct("MODE 1: MOVE 24, 999: MOVE 24, 1019: PLOT 165, 44, 999")  # anticlockwise: three quarters
picture(13, 13)
direct("MODE 1: MOVE 24, 999: MOVE 44, 999: PLOT 173, 24, 1019")  # 168: a segment
picture(13, 13)
direct("MODE 1: MOVE 24, 999: MOVE 44, 999: PLOT 181, 24, 1019")  # 176: a sector
picture(13, 13)
direct("MODE 1: GCOL 3, 3: MOVE 24, 999: MOVE 24, 1019: PLOT 181, 44, 999")  # more than half, EOR
picture(13, 13)
direct("CIRCLE 1, 2")

# --- Blocks ---------------------------------------------------------------------------
print("== RECTANGLE TO")
direct("MODE 1: GCOL 1: LINE 0, 1023, 12, 1011: GCOL 2: POINT 12, 1023")
direct("RECTANGLE 0, 1023, 12, -12 TO 20, 1011")  # copied, its bottom left there
picture(10, 5)
direct("RECTANGLE FILL 0, 1023, 12, -12 TO 4, 1003")  # moved: overlapping, the rest cleared
picture(10, 6)
direct("MODE 1: MOVE 0, 1023: MOVE 4, 1023: PLOT 190, 8, 1023: PLOT 190, -4, 1023")  # off the edge
direct("RECTANGLE 0, 0, 1279, 1023 TO 0, 0")
direct("RECTANGLE 1, 2, 3 TO 4")

# --- VDU ------------------------------------------------------------------------------
print("== VDU")
direct("MODE 1: VDU 25, 4, 0; 1023; 25, 5, 8; 1023;")  # PLOT as VDU, words after ;
picture(4, 1)
direct("VDU 25, 4: VDU 0; 1015;: VDU 25, 69, 0; 1015;")  # a sequence over two VDUs
picture(1, 3)
direct("VDU 18, 0, 2, 16: PRINT POINT(0, 0)")  # GCOL, CLG
direct("VDU 29, 0; 1023; 25, 69, 0; 0;: PRINT POINT(0, 0)")  # ORIGIN
direct("VDU 22, 9")  # MODE
print(canvas.size())
direct("VDU 17, 1, 17, 130, 20")  # COLOUR, COLOUR, the colours back
direct('VDU 65, 66, 8, 67, 13, 10, 9, 11, 127, 30, 31, 3, 2, 7')  # text and cursor moves
direct("VDU 23, 1, 0; 0; 0; 0;: VDU 23, 1, 1|")  # the cursor off, on (| is nine zeros)
direct("VDU 0, 1, 66, 2, 3, 6, 14, 15, 21, 26, 27, 24, 1;2;3;4; 28, 1, 2, 3, 4")  # nothing
direct("VDU 12")  # CLS
direct("VDU 300, 65")  # bytes: 300 is 44, a comma
direct("VDU")
direct("VDU 1 2")

# --- VDU 5 ----------------------------------------------------------------------------
print("== VDU 5")
direct('MODE 1: VDU 5: MOVE 0, 1023: PRINT "AB";: VDU 4: PRINT "C"')
picture(17, 8)
direct('MODE 1: VDU 5: MOVE 8, 1023: PRINT "A": PRINT "B"')  # newline: the left edge, a line down
picture(9, 16)
direct('MODE 1: GCOL 3, 1: VDU 5: MOVE 0, 1023: VDU 65, 8, 65, 10, 66, 11, 127, 9, 66, 30, 67')
picture(24, 16)  # A EORed twice; B a line down; erased, then a B above it; C at the top left
direct('VDU 5, 12')  # CLG, with VDU 5
print(canvas.point(1, 1), canvas.point(17, 3))
direct('VDU 5: PRINT "X"')
direct('PRINT "back at the text"')  # VDU 5 ends with the command
direct('VDU 5: PRINT 1 / 0')  # and before an error's message
direct('PRINT "text"')

# --- Programs, names, Python ----------------------------------------------------------
print("== programs")
for line in ("10 MODE 1", "20 FOR I% = 0 TO 7", "30 GCOL I%", "40 MOVE I% * 4, 1023",
             "50 DRAW BY 0, -28", "60 NEXT", "70 PRINT POINT(28, 1023)", "80 VDU 5"):
    b.enter(line)
direct("RUN")
picture(8, 8)
direct("LIST 40,50")
direct("MODEL = 1: CIRCLES = 2: DRAWN = 3: PRINT MODEL; CIRCLES; DRAWN")  # names may start with them
direct("BY = 1")
direct("LINE = 1")
b.execute("NEW")
b.enter("10MODE1:GCOL2:MOVE0,0:DRAWBY8,8:CIRCLEFILL40,40,8:RECTANGLEFILL0,0,4TO8,8")
direct("LIST")
direct("RUN")  # crunched, as typed on a BBC
picture(12, 12, 0, 244)
canvas.plot(0, 0, 3)  # Python's drawing: the same canvas
direct("PRINT POINT(0, 1023)")
canvas.mode(160, 100)  # Python's own canvas: 1280 across, 800 up, 256 colours
direct("GCOL 200: PLOT 69, 1279, 799: PRINT POINT(1279, 799); POINT(1279, 800)")
print(canvas.point(159, 0))
direct("MODE 7")
print(canvas.size())
