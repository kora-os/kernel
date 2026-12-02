// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host tests of the EDID decoder (user/libscreen/edid.c) and the display
// tool (user/display.c) on the fake kernel. The EDIDs are built here, as a
// monitor's would be: a 1920x1200 computer monitor (EDID 1.3, established,
// standard and detailed timings, its name) and an HDMI television (a
// CTA-861 extension with video codes, HDMI's vendor block, audio and a
// detailed timing of its own); then broken ones.

#include "test.h"

#include <stdio.h>
#include <string.h>

#include "fake_syscall.h"

#define main display_main
#include "../display.c"
#undef main

static unsigned char bytes[512];
static size_t length;

static void checksum(unsigned char *block) {
    unsigned sum = 0;
    for (int i = 0; i < 127; i++) {
        sum += block[i];
    }
    block[127] = (unsigned char)(256 - (sum & 0xFF)) & 0xFF;
}

// A detailed timing: the pixel clock in kHz, the active and blanking pixels.
static void timing(unsigned char *d, unsigned khz, unsigned width, unsigned hblank,
                   unsigned height, unsigned vblank, int interlaced) {
    memset(d, 0, 18);
    unsigned clock = khz / 10;
    d[0] = clock & 0xFF;
    d[1] = clock >> 8;
    d[2] = width & 0xFF;
    d[3] = hblank & 0xFF;
    d[4] = (unsigned char)(((width >> 8) << 4) | (hblank >> 8));
    d[5] = height & 0xFF;
    d[6] = vblank & 0xFF;
    d[7] = (unsigned char)(((height >> 8) << 4) | (vblank >> 8));
    d[17] = interlaced ? 0x80 | 0x18 : 0x18;
}

// A display descriptor with text (the name: tag 0xFC).
static void text(unsigned char *d, unsigned char tag, const char *s) {
    memset(d, 0, 18);
    d[3] = tag;
    size_t n = strlen(s);
    memset(d + 5, ' ', 13);
    memcpy(d + 5, s, n);
    if (n < 13) {
        d[5 + n] = 0x0A;
    }
}

// The base block: header, maker ("DEL" or "SAM"), version 1.`revision`.
static void base(unsigned char *b, const char *vendor, unsigned revision, unsigned extensions) {
    memset(b, 0, 128);
    static const unsigned char header[8] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
    memcpy(b, header, 8);
    unsigned id = ((vendor[0] - '@') << 10) | ((vendor[1] - '@') << 5) | (vendor[2] - '@');
    b[8] = id >> 8;
    b[9] = id & 0xFF;
    b[10] = 0x34;
    b[11] = 0x12;  // product 0x1234
    b[18] = 1;
    b[19] = (unsigned char)revision;
    for (int at = 38; at < 54; at++) {
        b[at] = 0x01;  // standard timings unused
    }
    for (int at = 54; at < 126; at += 18) {
        text(b + at, 0x10, "");  // dummy descriptors
        b[at + 5] = 0;
    }
    b[126] = (unsigned char)extensions;
}

// A 1920x1200 monitor, EDID 1.3, no extension.
static void monitor(void) {
    unsigned char *b = bytes;
    base(b, "DEL", 3, 0);
    b[21] = 52;
    b[22] = 32;
    b[35] = 0x80 | 0x20 | 0x01;  // 720x400@70, 640x480@60, 800x600@60
    b[36] = 0x08;  // 1024x768@60
    unsigned char std[] = {209, 0x00,   // 1920x1200 (16:10) @60: the preferred mode again
                           179, 0x00,   // 1680x1050 @60
                           129, 0x80,   // 1280x1024 (5:4) @60
                           169, 0x40,   // 1600x1200 (4:3) @60
                           209, 0xC0,   // 1920x1080 (16:9) @60
                           129, 0x8F};  // 1280x1024 @75
    memcpy(b + 38, std, sizeof std);
    timing(b + 54, 154000, 1920, 160, 1200, 35, 0);
    text(b + 72, 0xFC, "DELL U2412M");
    text(b + 90, 0xFF, "SERIAL");
    checksum(b);
    length = 128;
}

// An HDMI television: 1080p preferred, a CTA-861 extension.
static void television(void) {
    unsigned char *b = bytes;
    base(b, "SAM", 3, 1);
    timing(b + 54, 148500, 1920, 280, 1080, 45, 0);
    text(b + 72, 0xFC, "TV");
    checksum(b);
    unsigned char *e = bytes + 128;
    memset(e, 0, 128);
    e[0] = 0x02;
    e[1] = 3;
    e[3] = 0x40;  // basic audio
    unsigned at = 4;
    // Video: 16 (1080p60, native), 4 (720p60), 31 (1080p50), 5 (1080i60),
    // 97 (2160p60), 3 (480p), 1 (640x480), 200 (unknown).
    unsigned char video[] = {0x40 | 8, 16 | 0x80, 4, 31, 5, 97, 3, 1, 200};
    memcpy(e + at, video, sizeof video);
    at += sizeof video;
    unsigned char hdmi[] = {0x60 | 5, 0x03, 0x0C, 0x00, 0x10, 0x00};
    memcpy(e + at, hdmi, sizeof hdmi);
    at += sizeof hdmi;
    e[2] = (unsigned char)at;
    timing(e + at, 74250, 1280, 370, 720, 30, 0);       // 720p60, again
    timing(e + at + 18, 74250, 1920, 280, 540, 22, 1);  // 1080i60, as a timing
    checksum(e);
    length = 256;
}

static int mode_is(const struct edid_info *in, int i, unsigned w, unsigned h, unsigned hz,
                   int interlaced, unsigned flags) {
    if (i >= in->mode_count) {
        return 0;
    }
    const struct edid_mode *m = &in->modes[i];
    return m->width == w && m->height == h && m->refresh == hz && m->interlaced == interlaced &&
           m->flags == flags;
}

static void decode_monitor(void) {
    struct edid_info in;
    monitor();
    CHECK(edid_decode(bytes, length, &in) == 0, "a monitor decodes");
    CHECK(strcmp(in.vendor, "DEL") == 0 && in.product == 0x1234, "maker %s", in.vendor);
    CHECK(strcmp(in.name, "DELL U2412M") == 0, "name '%s'", in.name);
    CHECK(in.version == 1 && in.revision == 3 && in.blocks == 1, "EDID 1.3, one block");
    CHECK(in.width_cm == 52 && in.height_cm == 32, "size");
    CHECK(!in.hdmi && !in.audio, "no HDMI, no audio");
    CHECK(in.mode_count == 10, "modes: %d", in.mode_count);
    CHECK(mode_is(&in, 0, 1920, 1200, 60, 0, EDID_MODE_PREFERRED), "1920x1200 first, preferred");
    CHECK(mode_is(&in, 1, 1920, 1080, 60, 0, 0), "1920x1080 (16:9): more pixels than 1600x1200");
    CHECK(mode_is(&in, 2, 1600, 1200, 60, 0, 0), "1600x1200 (4:3)");
    CHECK(mode_is(&in, 3, 1680, 1050, 60, 0, 0), "1680x1050 (16:10)");
    CHECK(mode_is(&in, 4, 1280, 1024, 75, 0, 0), "1280x1024 75 Hz before 60");
    CHECK(mode_is(&in, 5, 1280, 1024, 60, 0, 0), "1280x1024 (5:4) 60 Hz");
    CHECK(mode_is(&in, 6, 1024, 768, 60, 0, 0), "1024x768, established");
    CHECK(mode_is(&in, 7, 800, 600, 60, 0, 0), "800x600");
    CHECK(mode_is(&in, 8, 640, 480, 60, 0, 0), "640x480");
    CHECK(mode_is(&in, 9, 720, 400, 70, 0, 0), "720x400");
    const struct edid_mode *p = edid_preferred(&in);
    CHECK(p != NULL && p->width == 1920 && p->height == 1200, "the preferred mode");
}

static void decode_television(void) {
    struct edid_info in;
    television();
    CHECK(edid_decode(bytes, length, &in) == 0, "a television decodes");
    CHECK(strcmp(in.vendor, "SAM") == 0 && strcmp(in.name, "TV") == 0, "maker and name");
    CHECK(in.hdmi && in.audio && in.blocks == 2, "HDMI, audio, two blocks");
    CHECK(in.mode_count == 7, "modes: %d", in.mode_count);
    CHECK(mode_is(&in, 0, 3840, 2160, 60, 0, 0), "2160p60");
    CHECK(mode_is(&in, 1, 1920, 1080, 60, 0, EDID_MODE_PREFERRED | EDID_MODE_NATIVE),
          "1080p60, preferred and native");
    CHECK(mode_is(&in, 2, 1920, 1080, 50, 0, 0), "1080p50");
    CHECK(mode_is(&in, 3, 1920, 1080, 60, 1, 0), "1080i60: the code and the timing are one");
    CHECK(mode_is(&in, 4, 1280, 720, 60, 0, 0), "720p60: the code and the timing are one");
    CHECK(mode_is(&in, 5, 720, 480, 60, 0, 0), "480p");
    CHECK(mode_is(&in, 6, 640, 480, 60, 0, 0), "640x480");
}

static void broken(void) {
    struct edid_info in;
    television();
    bytes[128 + 20] ^= 1;  // the extension's checksum fails: left out
    CHECK(edid_decode(bytes, length, &in) == 0 && in.blocks == 1 && !in.hdmi && !in.audio &&
              in.mode_count == 1,
          "a bad extension is skipped: %d blocks, %d modes", in.blocks, in.mode_count);
    television();
    CHECK(edid_decode(bytes, 128, &in) == 0 && in.blocks == 1, "the base block alone");
    bytes[126] = 0;
    checksum(bytes);
    CHECK(edid_decode(bytes, 256, &in) == 0 && in.blocks == 1,
          "bytes past the announced extensions are ignored");
    monitor();
    bytes[30] ^= 1;
    CHECK(edid_decode(bytes, length, &in) == -1, "a bad base checksum");
    monitor();
    bytes[0] = 1;
    CHECK(edid_decode(bytes, length, &in) == -1, "not EDID");
    monitor();
    CHECK(edid_decode(bytes, 127, &in) == -1, "too short");
    CHECK(edid_decode(NULL, 128, &in) == -1, "no bytes");
    // EDID 1.2: a standard timing's first aspect ratio is 1:1, not 16:10.
    base(bytes, "OLD", 2, 0);
    bytes[38] = 129;  // 1280 wide
    bytes[39] = 0x00;
    checksum(bytes);
    CHECK(edid_decode(bytes, 128, &in) == 0 && mode_is(&in, 0, 1280, 1280, 60, 0, 0),
          "EDID 1.2's 1:1");
    CHECK(edid_preferred(&in) == NULL && in.name[0] == '\0', "no preferred mode, no name");
}

// The fake kernel: the framebuffer's size and the EDID.
static int have_edid;

static long kernel(long number, long a0, long a1, long a2, long a3) {
    (void)a2;
    (void)a3;
    switch (number) {
    case SYS_FB_INFO: {
        struct fb_info *fb = (struct fb_info *)a0;
        memset(fb, 0, sizeof *fb);
        fb->width = 1920;
        fb->height = 1200;
        fb->bpp = 32;
        fb->pitch = 1920 * 4;
        return 0;
    }
    case SYS_DISPLAY_EDID: {
        if (!have_edid) {
            return 0;
        }
        size_t n = (size_t)a1 < length ? (size_t)a1 : length;
        memcpy((void *)a0, bytes, n);
        return (long)length;
    }
    }
    return -1;
}

static int run(char *arg) {
    char *argv[] = {"display", arg, NULL};
    fake_reset_console();
    fake_set_handler(kernel);
    int status = display_main(arg != NULL ? 2 : 1, argv);
    fflush(stdout);
    fflush(stderr);
    return status;
}

static int printed(const char *out, const char *err) {
    const char *got = fake_output(1, NULL), *got_err = fake_output(2, NULL);
    if (strcmp(got, out) != 0 || strcmp(got_err, err) != 0) {
        test_printf("stdout:\n%s\nstderr:\n%s\n", got, got_err);
        return 0;
    }
    return 1;
}

static void tool(void) {
    monitor();
    have_edid = 1;
    CHECK(run(NULL) == 0, "display");
    CHECK(printed("display: 1920x1200, 32 bits a pixel\n"
                  "monitor: DEL DELL U2412M, EDID 1.3, 52x32 cm\n"
                  "modes:\n"
                  "  1920x1200 60 Hz (preferred)\n"
                  "  1920x1080 60 Hz\n"
                  "  1600x1200 60 Hz\n"
                  "  1680x1050 60 Hz\n"
                  "  1280x1024 75 Hz\n"
                  "  1280x1024 60 Hz\n"
                  "  1024x768 60 Hz\n"
                  "  800x600 60 Hz\n"
                  "  640x480 60 Hz\n"
                  "  720x400 70 Hz\n",
                  ""),
          "the monitor shown");
    television();
    CHECK(run(NULL) == 0, "display, a television");
    CHECK(printed("display: 1920x1200, 32 bits a pixel\n"
                  "monitor: SAM TV, EDID 1.3, HDMI with audio\n"
                  "modes:\n"
                  "  3840x2160 60 Hz\n"
                  "  1920x1080 60 Hz (preferred)\n"
                  "  1920x1080 50 Hz\n"
                  "  1920x1080i 60 Hz\n"
                  "  1280x720 60 Hz\n"
                  "  720x480 60 Hz\n"
                  "  640x480 60 Hz\n",
                  ""),
          "the television shown");
    have_edid = 0;
    CHECK(run(NULL) == 0, "display without EDID");
    CHECK(printed("display: 1920x1200, 32 bits a pixel\n"
                  "monitor: no EDID (QEMU, virt, or no monitor at boot)\n",
                  ""),
          "no EDID");
    CHECK(run("edid") == 1, "display edid without EDID");
    CHECK(printed("", "display: no EDID (QEMU, virt, or no monitor at boot)\n"), "said so");
    have_edid = 1;
    monitor();
    bytes[30] ^= 1;
    CHECK(run(NULL) == 1, "an EDID that does not decode");
    CHECK(printed("display: 1920x1200, 32 bits a pixel\n",
                  "display: the monitor's EDID (128 bytes) does not decode: see display edid\n"),
          "said so");
    CHECK(run("edid") == 0, "display edid");
    const char *out = fake_output(1, NULL);
    CHECK(strncmp(out, "00 ff ff ff ff ff ff 00 10 ac 34 12 00 00 00 00\n", 48) == 0 &&
              strlen(out) == 8 * 48,
          "eight lines of hex: %s", out);
    static const char usage[] = "usage: display [edid | WIDTHxHEIGHT | full]\n";
    CHECK(run("modes") == 1 && printed("", usage), "a wrong argument");
    CHECK(run("0x200") == 1 && printed("", usage) && run("320x") == 1 && printed("", usage) &&
              run("x200") == 1 && printed("", usage) && run("320x200x") == 1 &&
              printed("", usage),
          "sizes that are not one");
    CHECK(run("320x200") == 1 &&
              printed("", "display: this console has no screen to size (run it on KoraCLI's or "
                          "newcon's)\n"),
          "the kernel console has no screen to size");
    CHECK(run("full") == 1 &&
              printed("", "display: this console has no screen to size (run it on KoraCLI's or "
                          "newcon's)\n"),
          "nor to make full");
}

TEST_MAIN(decode_monitor, decode_television, broken, tool)
