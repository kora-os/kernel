/* EDID, what a monitor says about itself: its maker and name, its size, and
 * the modes it takes, the preferred one first among equals. KoraOS's kernel
 * reads the bytes from the Pi's firmware at boot (display_edid in
 * <libk/koraos.h>); this decodes them, with no system calls of its own.
 *
 *   unsigned char bytes[512];
 *   long n = display_edid(bytes, sizeof bytes);
 *   struct edid_info info;
 *   if (n > 0 && edid_decode(bytes, n, &info) == 0) { ... info.modes ... }
 *
 * What is read: the base block (EDID 1.x: the established and standard
 * timings, the detailed ones, the monitor's name) and CTA-861 extensions
 * (the HDMI modes by their video codes, their detailed timings, HDMI, and
 * audio). A block whose checksum is wrong is left out; a base block that is
 * not EDID's is an error. Other extensions are skipped.
 */
#ifndef LIBSCREEN_EDID_H
#define LIBSCREEN_EDID_H

#include <stddef.h>

#define EDID_MODES_MAX 64

/* edid_mode.flags */
#define EDID_MODE_PREFERRED 1  /* the monitor's preferred mode: the first detailed timing */
#define EDID_MODE_NATIVE 2     /* an HDMI mode the monitor marks native */

struct edid_mode {
    unsigned short width, height;  /* an interlaced mode's whole frame */
    unsigned short refresh;        /* Hz, rounded; an interlaced mode's field rate */
    unsigned char interlaced;
    unsigned char flags;           /* EDID_MODE_ */
};

struct edid_info {
    char vendor[4];                /* the maker's three letters ("DEL"), PNP ID */
    unsigned short product;        /* the maker's product code */
    unsigned char version, revision;  /* EDID 1.3: 1 and 3 */
    char name[14];                 /* the monitor's name, "" if it gives none */
    unsigned short width_cm, height_cm;  /* its picture, 0 if it does not say */
    unsigned char hdmi;            /* a CTA-861 extension says HDMI */
    unsigned char audio;           /* it takes audio (CTA-861's basic audio) */
    unsigned char blocks;          /* blocks decoded, the base one included */
    int mode_count;
    struct edid_mode modes[EDID_MODES_MAX];  /* largest first, then the fastest */
};

/* Decode `length` bytes of EDID into *out: 0, or -1 if the base block is
 * missing, is not EDID or fails its checksum. */
int edid_decode(const unsigned char *edid, size_t length, struct edid_info *out);

/* The preferred mode, or NULL. */
const struct edid_mode *edid_preferred(const struct edid_info *info);

#endif
