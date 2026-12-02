// SPDX-License-Identifier: GPL-3.0-or-later
//
// The `_canvas` module (user/micropython/modcanvas.c) and the palette code
// under it (user/libscreen/palette.c) in the unix port, which compiles its
// variant's C files: what a Python test draws on the host is drawn as on
// KoraOS, with no screen to show it on.
#include "../../modcanvas.c"
#include "../../../libscreen/palette.c"
