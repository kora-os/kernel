# SPDX-License-Identifier: GPL-3.0-or-later
#
# The console's text read back (user/python/kora.py, KoraCLI step 6b):
# kora.screen_line joins the rows text wrapped across, over a stand-in for
# _kora.row; on the host there is no console, so row() and cursor() are None.
import kora

print(kora.row(), kora.row(0), kora.cursor(), kora.screen_line())

# A 10-column grid: (text, wrapped) per row, the cursor at column 3, row 5.
GRID = [
    ("READY.", False),
    ("10 PRINT \"", True),   # a line of three rows
    ("ABCDEFGHIJ", True),
    ("KL\"", False),
    ("", False),
    ("RUN", False),
]
CURSOR = (3, 5)
reads = []


def read(n):
    reads.append(n)
    if n == -1:
        n = CURSOR[1]
    if not 0 <= n < len(GRID):
        return None
    return GRID[n][0], GRID[n][1], CURSOR[0], CURSOR[1]


print(kora.screen_line(read=read))
for n in range(len(GRID)):
    print(n, kora.screen_line(n, read))
print(kora.screen_line(9, read))

# Wrapped down to the last row (a screen that has not scrolled yet).
GRID[5] = ("RUN       ", True)
print(kora.screen_line(5, read))
GRID[0] = ("0123456789", True)
print(kora.screen_line(1, read))
print("kora screen: all passed")
