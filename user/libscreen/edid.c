/* EDID decoding. See edid.h; the layouts are VESA's E-EDID (1.3 and 1.4)
 * and CTA-861's extension block. */
#include "libscreen/edid.h"

#include <string.h>

#define BLOCK 128

static const unsigned char header[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

static int checksum_ok(const unsigned char *block) {
    unsigned sum = 0;
    for (int i = 0; i < BLOCK; i++) {
        sum += block[i];
    }
    return (sum & 0xFF) == 0;
}

/* Add a mode, or merge its flags into the same one already there. */
static void add_mode(struct edid_info *info, unsigned width, unsigned height, unsigned refresh,
                     int interlaced, unsigned flags) {
    if (width == 0 || height == 0 || refresh == 0) {
        return;
    }
    for (int i = 0; i < info->mode_count; i++) {
        struct edid_mode *m = &info->modes[i];
        if (m->width == width && m->height == height && m->refresh == refresh &&
            m->interlaced == (interlaced != 0)) {
            m->flags |= (unsigned char)flags;
            return;
        }
    }
    if (info->mode_count < EDID_MODES_MAX) {
        info->modes[info->mode_count++] = (struct edid_mode){
            (unsigned short)width, (unsigned short)height, (unsigned short)refresh,
            (unsigned char)(interlaced != 0), (unsigned char)flags};
    }
}

/* The established timings (bytes 35 to 37): one bit each, the most
 * significant of byte 35 first. */
static const struct {
    unsigned short width, height, refresh;
    unsigned char interlaced;
} established[17] = {
    {720, 400, 70, 0},   {720, 400, 88, 0},   {640, 480, 60, 0},   {640, 480, 67, 0},
    {640, 480, 72, 0},   {640, 480, 75, 0},   {800, 600, 56, 0},   {800, 600, 60, 0},
    {800, 600, 72, 0},   {800, 600, 75, 0},   {832, 624, 75, 0},   {1024, 768, 87, 1},
    {1024, 768, 60, 0},  {1024, 768, 70, 0},  {1024, 768, 75, 0},  {1280, 1024, 75, 0},
    {1152, 870, 75, 0},
};

/* A standard timing: two bytes, the width in 8-pixel steps from 256, the
 * aspect ratio and the refresh from 60 Hz. */
static void standard_timing(struct edid_info *info, unsigned char b0, unsigned char b1) {
    if ((b0 == 0x01 && b1 == 0x01) || b0 == 0x00) {
        return;  // unused
    }
    unsigned width = (b0 + 31u) * 8u;
    unsigned height;
    switch (b1 >> 6) {
    case 0:  // 16:10 from EDID 1.3 on, 1:1 before
        height = info->version > 1 || info->revision >= 3 ? width * 10 / 16 : width;
        break;
    case 1: height = width * 3 / 4; break;
    case 2: height = width * 4 / 5; break;
    default: height = width * 9 / 16; break;
    }
    add_mode(info, width, height, (b1 & 0x3Fu) + 60u, 0, 0);
}

/* A detailed timing descriptor (18 bytes): 0 if it is not one (a display
 * descriptor starts with a pixel clock of 0). */
static int detailed_timing(struct edid_info *info, const unsigned char *d, unsigned flags) {
    unsigned long clock = (unsigned long)(d[0] | (d[1] << 8)) * 10000ul;  // Hz
    if (clock == 0) {
        return 0;
    }
    unsigned width = d[2] | ((d[4] >> 4) << 8);
    unsigned hblank = d[3] | ((d[4] & 0x0F) << 8);
    unsigned height = d[5] | ((d[7] >> 4) << 8);
    unsigned vblank = d[6] | ((d[7] & 0x0F) << 8);
    int interlaced = (d[17] & 0x80) != 0;
    unsigned long total = (unsigned long)(width + hblank) * (height + vblank);
    if (total == 0) {
        return 1;
    }
    unsigned refresh = (unsigned)((clock + total / 2) / total);
    add_mode(info, width, interlaced ? height * 2 : height, refresh, interlaced, flags);
    return 1;
}

/* A display descriptor's text (the name): up to 13 bytes, ended by a line
 * feed and padded with spaces. */
static void descriptor_text(char out[14], const unsigned char *d) {
    int n = 0;
    for (int i = 5; i < 18 && d[i] != 0x0A; i++) {
        out[n++] = d[i] >= 0x20 && d[i] < 0x7F ? (char)d[i] : '?';
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = '\0';
}

static void base_block(struct edid_info *info, const unsigned char *b) {
    unsigned id = (b[8] << 8) | b[9];
    info->vendor[0] = (char)('@' + ((id >> 10) & 0x1F));
    info->vendor[1] = (char)('@' + ((id >> 5) & 0x1F));
    info->vendor[2] = (char)('@' + (id & 0x1F));
    info->vendor[3] = '\0';
    info->product = (unsigned short)(b[10] | (b[11] << 8));
    info->version = b[18];
    info->revision = b[19];
    info->width_cm = b[21];
    info->height_cm = b[22];

    // The first detailed timing is the preferred mode (EDID 1.3 says so with
    // a flag, 1.4 always).
    int first = 1;
    for (int at = 54; at < 126; at += 18) {
        const unsigned char *d = b + at;
        if (detailed_timing(info, d, first ? EDID_MODE_PREFERRED : 0)) {
            first = 0;
            continue;
        }
        if (d[3] == 0xFC) {
            descriptor_text(info->name, d);
        } else if (d[3] == 0xFA) {  // six more standard timings
            for (int i = 5; i + 1 < 17; i += 2) {
                standard_timing(info, d[i], d[i + 1]);
            }
        }
    }
    unsigned bits = (b[35] << 16) | (b[36] << 8) | b[37];
    for (int i = 0; i < 17; i++) {
        if (bits & (1u << (23 - i))) {
            add_mode(info, established[i].width, established[i].height, established[i].refresh,
                     established[i].interlaced, 0);
        }
    }
    for (int at = 38; at < 54; at += 2) {
        standard_timing(info, b[at], b[at + 1]);
    }
}

/* CTA-861's video codes (VICs) 1 to 107: the frame, the refresh and
 * whether it is interlaced; 0 for codes not listed. Pixel-repeated modes
 * are given with the pixels a program sees. */
static const struct {
    unsigned short width, height;
    unsigned char refresh, interlaced;
} vics[108] = {
    [1] = {640, 480, 60, 0},     [2] = {720, 480, 60, 0},     [3] = {720, 480, 60, 0},
    [4] = {1280, 720, 60, 0},    [5] = {1920, 1080, 60, 1},   [6] = {720, 480, 60, 1},
    [7] = {720, 480, 60, 1},     [8] = {720, 240, 60, 0},     [9] = {720, 240, 60, 0},
    [10] = {2880, 480, 60, 1},   [11] = {2880, 480, 60, 1},   [12] = {2880, 240, 60, 0},
    [13] = {2880, 240, 60, 0},   [14] = {1440, 480, 60, 0},   [15] = {1440, 480, 60, 0},
    [16] = {1920, 1080, 60, 0},  [17] = {720, 576, 50, 0},    [18] = {720, 576, 50, 0},
    [19] = {1280, 720, 50, 0},   [20] = {1920, 1080, 50, 1},  [21] = {720, 576, 50, 1},
    [22] = {720, 576, 50, 1},    [23] = {720, 288, 50, 0},    [24] = {720, 288, 50, 0},
    [25] = {2880, 576, 50, 1},   [26] = {2880, 576, 50, 1},   [27] = {2880, 288, 50, 0},
    [28] = {2880, 288, 50, 0},   [29] = {1440, 576, 50, 0},   [30] = {1440, 576, 50, 0},
    [31] = {1920, 1080, 50, 0},  [32] = {1920, 1080, 24, 0},  [33] = {1920, 1080, 25, 0},
    [34] = {1920, 1080, 30, 0},  [35] = {2880, 480, 60, 0},   [36] = {2880, 480, 60, 0},
    [37] = {2880, 576, 50, 0},   [38] = {2880, 576, 50, 0},   [39] = {1920, 1080, 50, 1},
    [40] = {1920, 1080, 100, 1}, [41] = {1280, 720, 100, 0},  [42] = {720, 576, 100, 0},
    [43] = {720, 576, 100, 0},   [44] = {720, 576, 100, 1},   [45] = {720, 576, 100, 1},
    [46] = {1920, 1080, 120, 1}, [47] = {1280, 720, 120, 0},  [48] = {720, 480, 120, 0},
    [49] = {720, 480, 120, 0},   [50] = {720, 480, 120, 1},   [51] = {720, 480, 120, 1},
    [52] = {720, 576, 200, 0},   [53] = {720, 576, 200, 0},   [54] = {720, 576, 200, 1},
    [55] = {720, 576, 200, 1},   [56] = {720, 480, 240, 0},   [57] = {720, 480, 240, 0},
    [58] = {720, 480, 240, 1},   [59] = {720, 480, 240, 1},   [60] = {1280, 720, 24, 0},
    [61] = {1280, 720, 25, 0},   [62] = {1280, 720, 30, 0},   [63] = {1920, 1080, 120, 0},
    [64] = {1920, 1080, 100, 0}, [65] = {1280, 720, 24, 0},   [66] = {1280, 720, 25, 0},
    [67] = {1280, 720, 30, 0},   [68] = {1280, 720, 50, 0},   [69] = {1280, 720, 60, 0},
    [70] = {1280, 720, 100, 0},  [71] = {1280, 720, 120, 0},  [72] = {1920, 1080, 24, 0},
    [73] = {1920, 1080, 25, 0},  [74] = {1920, 1080, 30, 0},  [75] = {1920, 1080, 50, 0},
    [76] = {1920, 1080, 60, 0},  [77] = {1920, 1080, 100, 0}, [78] = {1920, 1080, 120, 0},
    [79] = {1680, 720, 24, 0},   [80] = {1680, 720, 25, 0},   [81] = {1680, 720, 30, 0},
    [82] = {1680, 720, 50, 0},   [83] = {1680, 720, 60, 0},   [84] = {1680, 720, 100, 0},
    [85] = {1680, 720, 120, 0},  [86] = {2560, 1080, 24, 0},  [87] = {2560, 1080, 25, 0},
    [88] = {2560, 1080, 30, 0},  [89] = {2560, 1080, 50, 0},  [90] = {2560, 1080, 60, 0},
    [91] = {2560, 1080, 100, 0}, [92] = {2560, 1080, 120, 0}, [93] = {3840, 2160, 24, 0},
    [94] = {3840, 2160, 25, 0},  [95] = {3840, 2160, 30, 0},  [96] = {3840, 2160, 50, 0},
    [97] = {3840, 2160, 60, 0},  [98] = {4096, 2160, 24, 0},  [99] = {4096, 2160, 25, 0},
    [100] = {4096, 2160, 30, 0}, [101] = {4096, 2160, 50, 0}, [102] = {4096, 2160, 60, 0},
    [103] = {3840, 2160, 24, 0}, [104] = {3840, 2160, 25, 0}, [105] = {3840, 2160, 30, 0},
    [106] = {3840, 2160, 50, 0}, [107] = {3840, 2160, 60, 0},
};

static void cta_block(struct edid_info *info, const unsigned char *b) {
    unsigned dtd_start = b[2];  // where the detailed timings start; 0: none, nor data blocks
    if (b[1] >= 2 && (b[3] & 0x40)) {
        info->audio = 1;  // basic audio
    }
    if (dtd_start >= 4 && dtd_start <= BLOCK) {
        unsigned at = 4;
        while (at < dtd_start) {
            unsigned tag = b[at] >> 5, length = b[at] & 0x1F;
            if (at + 1 + length > dtd_start) {
                break;
            }
            const unsigned char *data = b + at + 1;
            if (tag == 1 && length > 0) {
                info->audio = 1;  // an audio data block
            } else if (tag == 2) {  // video: one code (VIC) a byte
                for (unsigned i = 0; i < length; i++) {
                    unsigned vic = data[i], native = 0;
                    if (vic >= 129 && vic <= 192) {  // codes 1 to 64, marked native
                        vic &= 0x7F;
                        native = EDID_MODE_NATIVE;
                    }
                    if (vic < sizeof(vics) / sizeof(vics[0]) && vics[vic].width != 0) {
                        add_mode(info, vics[vic].width, vics[vic].height, vics[vic].refresh,
                                 vics[vic].interlaced, native);
                    }
                }
            } else if (tag == 3 && length >= 3 && data[0] == 0x03 && data[1] == 0x0C &&
                       data[2] == 0x00) {
                info->hdmi = 1;  // HDMI's IEEE OUI, 00-0C-03
            }
            at += 1 + length;
        }
    }
    if (dtd_start >= 4) {
        for (unsigned at = dtd_start; at + 18 <= BLOCK - 1; at += 18) {
            if (!detailed_timing(info, b + at, 0)) {
                break;
            }
        }
    }
}

/* Largest first; then the fastest; progressive before interlaced. */
static int before(const struct edid_mode *a, const struct edid_mode *b) {
    unsigned long area_a = (unsigned long)a->width * a->height;
    unsigned long area_b = (unsigned long)b->width * b->height;
    if (area_a != area_b) {
        return area_a > area_b;
    }
    if (a->width != b->width) {
        return a->width > b->width;
    }
    if (a->interlaced != b->interlaced) {
        return !a->interlaced;
    }
    return a->refresh > b->refresh;
}

int edid_decode(const unsigned char *edid, size_t length, struct edid_info *out) {
    memset(out, 0, sizeof(*out));
    if (edid == NULL || length < BLOCK || memcmp(edid, header, sizeof(header)) != 0 ||
        !checksum_ok(edid)) {
        return -1;
    }
    base_block(out, edid);
    out->blocks = 1;
    size_t blocks = length / BLOCK;
    if (blocks > 1u + edid[126]) {
        blocks = 1u + edid[126];
    }
    for (size_t i = 1; i < blocks; i++) {
        const unsigned char *b = edid + i * BLOCK;
        if (!checksum_ok(b)) {
            continue;
        }
        if (b[0] == 0x02) {
            cta_block(out, b);
        }
        out->blocks++;
    }
    // Insertion sort: a few dozen modes.
    for (int i = 1; i < out->mode_count; i++) {
        struct edid_mode m = out->modes[i];
        int j = i;
        while (j > 0 && before(&m, &out->modes[j - 1])) {
            out->modes[j] = out->modes[j - 1];
            j--;
        }
        out->modes[j] = m;
    }
    return 0;
}

const struct edid_mode *edid_preferred(const struct edid_info *info) {
    for (int i = 0; i < info->mode_count; i++) {
        if (info->modes[i].flags & EDID_MODE_PREFERRED) {
            return &info->modes[i];
        }
    }
    return NULL;
}
