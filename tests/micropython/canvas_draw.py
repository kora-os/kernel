# The canvas from Python (KoraCLI step 5d, sys:python/canvas.py): mode(),
# the drawing functions, colours and the palette, and what each marks as
# drawn (shown by itself on KoraOS). The unix port has no screen, so the
# canvas is looked at through its indexes, and what is due to be shown
# through _surface.flush().
import canvas


def picture():
    s = canvas._surface
    for y in range(s.height):
        row = s.buffer[y * s.width:(y + 1) * s.width]
        print("".join("." if c == 0 else "%x" % (c % 16) for c in row))


def drawn():
    """What is due to be shown, and nothing after."""
    return canvas._surface.flush()


def error(f, *args, **kw):
    try:
        f(*args, **kw)
        print("no error")
    except Exception as e:
        print(type(e).__name__, e)


# Before mode(): no canvas; drawing opens one at 320x200.
print(canvas.size(), canvas.point(0, 0), canvas.mouse())
canvas.plot(5, 5)
print(canvas.size(), canvas.point(5, 5), canvas.colour())

# mode(w, h): cleared, VGA's palette, all of it to show.
canvas.set_palette(1, 9, 9, 9)
canvas.mode(16, 10)
print(canvas.size(), canvas.point(5, 5), canvas.palette(1), drawn(), drawn())
canvas.mode(16, 10)
print(drawn())

# Points, in the drawing colour or their own; floats are whole numbers.
canvas.plot(0, 0)
canvas.plot(15.7, 9, 4)
print(canvas.point(0, 0), canvas.point(15, 9), canvas.point(16, 0), canvas.point(-1, 3))
print(drawn())
canvas.plot(40, 40)
print(drawn())

# Lines, rectangles, circles and ellipses, each marking what it covers.
canvas.colour(2)
canvas.line(1, 8, 6, 3)
print(drawn())
canvas.rect(8, 1, 6, 4, 3)
print(drawn())
canvas.rect(9, 2, 4, 2, 5, fill=True)
print(drawn())
picture()
canvas.cls()
canvas.circle(7, 5, 3, 6)
print(drawn())
canvas.ellipse(7, 5, 6, 2, 9, True)
print(drawn())
picture()

# Flood fills: the start's colour (FILL), or up to a border (PAINT).
canvas.mode(16, 10)
canvas.rect(2, 2, 8, 6, 15)
canvas.fill(4, 4, 4)
print(drawn())
canvas.fill(0, 0, 1, border=15)
print(drawn())
canvas.fill(4, 4, 4)
print(drawn())
picture()

# Text in the 8x8 font.
canvas.mode(24, 10)
canvas.text("Hi", 1, 1, 14)
print(drawn())
picture()

# The background colour, and cls().
canvas.colour(7, background=1)
print(canvas.colour())
canvas.cls()
print(drawn(), canvas.point(3, 3))
canvas.colour(background=0)
canvas.cls()

# The palette: a colour redefined shows everywhere it is drawn.
drawn()
canvas.set_palette(4, 1, 2, 3)
print(canvas.palette(4), drawn())
canvas.set_palette()
print(canvas.palette(4), drawn())

# Showing: autoshow(False) keeps what is drawn for show().
print(canvas.autoshow())
canvas.autoshow(False)
canvas.plot(3, 3)
print(canvas.autoshow(), canvas._surface.autoshow())
canvas.show()
print(drawn())
canvas.autoshow(True)

# Refused colours and arguments.
error(canvas.plot, 0, 0, 256)
error(canvas.colour, -1)
error(canvas.colour, 1, background=300)
error(canvas.fill, 0, 0, 1, border=256)
error(canvas.set_palette, 1, 2)
error(canvas.set_palette, 1, 2, 3, 256)
error(canvas.mode, 4, 4)
print(canvas.size())

# KoraCLI's side: running() and at_prompt() need no screen.
canvas.running()
canvas.plot(1, 1)
canvas.at_prompt()
print(drawn(), canvas._prompt)
canvas.running()
print(canvas._prompt)

canvas.close()
print(canvas.size(), canvas.point(0, 0))
