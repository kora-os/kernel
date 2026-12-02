# The palette surface (KoraCLI step 5c): framebuf draws 8-bit indexes on a
# _canvas.Surface, which shows them through its palette (VGA's to start
# with), sets colours and flood fills. The unix port has no screen, so the
# indexes are rendered into a bytearray here, as they are into a screen's
# pixels on KoraOS.
import framebuf
import _canvas

s = _canvas.Surface(16, 12)
print(s, s.width, s.height, len(s.buffer), max(s.buffer))
print(hasattr(s, "open"), hasattr(s, "show"))

# VGA's palette, then colours of one's own.
print([s.palette(i) for i in (0, 1, 6, 14, 15, 17, 32, 40, 255)])
s.palette(200, 1, 2, 3)
s.palette(1, 255, 0, 128)
print(s.palette(200), s.palette(1))
s.vga()
print(s.palette(200), s.palette(1))

def error(f, *args):
    try:
        f(*args)
        print("no error")
    except Exception as e:
        print(type(e).__name__, e)

error(_canvas.Surface, 4, 4)
error(_canvas.Surface, 4097, 100)
error(_canvas.Surface, 100, 2161)
error(s.palette, 256)
error(s.palette, -1)
error(s.palette, 1, 256, 0, 0)
error(s.palette, 1, 2)
error(s.flood, 0, 0, 300)
error(s.render, bytearray(10), 64)

# framebuf on the indexes: a box, filled inside and out.
fb = framebuf.FrameBuffer(s.buffer, s.width, s.height, framebuf.GS8)
fb.rect(2, 2, 8, 6, 4)
print(s.flood(5, 4, 2))
print(s.flood(5, 4, 2))
print(s.flood(0, 0, 1))
print(s.flood(-1, 0, 3), s.flood(16, 0, 3), s.flood(0, 1 << 40, 3))
print(bytes(s.buffer[2 * 16:3 * 16]))
print(bytes(s.buffer[4 * 16:5 * 16]))

# With a border, GW-BASIC's PAINT: a line of the fill's colour stops it.
fb.fill(0)
fb.rect(2, 2, 8, 6, 4)
fb.vline(6, 3, 4, 2)
fb.pixel(4, 4, 9)
print(s.flood(3, 3, 2, 4))
print(s.flood(8, 3, 2, 4))
print(s.flood(2, 2, 2, 4), s.flood(6, 4, 2, 4))
print(s.flood(0, 0, 2, None))
print(bytes(s.buffer[4 * 16:5 * 16]))

# Rendered through the palette, 32 bits a pixel, 0x00RRGGBB.
def pixel(pixels, pitch, x, y):
    i = y * pitch + x * 4
    return int.from_bytes(pixels[i:i + 4], "little")

fb.fill(0)
fb.text("A", 0, 0, 15)
fb.pixel(15, 11, 40)
s.palette(40, 0x12, 0x34, 0x56)
pitch = 16 * 4 + 8
pixels = bytearray(pitch * 12)
s.render(pixels, pitch)
for y in range(8):
    print("".join("#" if pixel(pixels, pitch, x, y) == 0xFFFFFF else "." for x in range(8)))
print(hex(pixel(pixels, pitch, 15, 11)), hex(pixel(pixels, pitch, 0, 11)))
print(bytes(pixels[16 * 4:pitch]))

# A rectangle only, clipped to the surface.
pixels = bytearray(pitch * 12)
s.render(pixels, pitch, -5, -5, 9, 7)
print([hex(pixel(pixels, pitch, x, y)) for x, y in ((3, 0), (4, 0), (2, 1), (2, 2))])
s.render(pixels, pitch, 14, 10, 50, 50)
print(hex(pixel(pixels, pitch, 15, 11)), hex(pixel(pixels, pitch, 13, 11)))
s.render(pixels, pitch, 16, 0, 1, 1)
s.render(pixels, pitch, 0, 0, 0, 5)
pixels = bytearray(pitch * 12)
s.render(pixels, pitch, -(1 << 62), 0, (1 << 63) - 1, 12)
s.render(pixels, pitch, 15, 11, (1 << 63) - 1, (1 << 63) - 1)
print(hex(pixel(pixels, pitch, 15, 11)), hex(pixel(pixels, pitch, 3, 0)))
error(s.render, pixels, pitch, 1, 2)
error(s.render, pixels, 16 * 4 - 4)
error(s.render, pixels, 16 * 4 + 2)
error(s.render, bytearray(pitch * 11), pitch)

# A new size: new indexes, all 0; the old buffer is the old picture.
old = s.buffer
s.resize(20, 10)
print(s, len(s.buffer), max(s.buffer), len(old), old is s.buffer)
error(s.resize, 7, 10)
print(s)
s.close()
print("done")
