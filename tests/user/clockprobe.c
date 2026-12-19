// SPDX-License-Identifier: GPL-3.0-or-later
// EL0 fixture for the CPU's speed (proc/cpu_speed.h) and turbo (syscall 80):
// times a fixed piece of work that stays in the caches and registers, so its
// time is the CPU clock's alone.
//
//   clockprobe              the work after two idle seconds, as the system
//                           chooses the speed and then with turbo
//   clockprobe work [N]     the work alone, N times (5), no idle time
//   clockprobe hold SECONDS hold turbo and sleep, for the debug console's
//                           `clock` to show
//   clockprobe crash        take turbo and end by a fault: it must come back
#include "libk/koraos.h"

#define IDLE_MS 2000
#define STEPS 20000000u

static unsigned long counter(void) {
    unsigned long v;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(v));
    return v;
}

static unsigned long counter_hz(void) {
    unsigned long v;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return v;
}

// The work, in microseconds: every step waits for the last one's product.
static unsigned long work(void) {
    unsigned long x = 1, start = counter();
    for (unsigned i = 0; i < STEPS; i++) {
        x = x * 6364136223846793005ul + 1442695040888963407ul;
    }
    __asm__ volatile("" : : "r"(x));  // the product is wanted: the loop stays
    return (counter() - start) * 1000000 / counter_hz();
}

static void print_ms(const char *what, unsigned long us) {
    printf("clockprobe: %s: %lu.%lu ms\n", what, us / 1000, us / 100 % 10);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "";
    int number = argc > 2 ? atoi(argv[2]) : 0;
    if (!strcmp(mode, "work")) {
        for (int i = 0; i < (number > 0 ? number : 5); i++) {
            print_ms("work", work());
        }
        return 0;
    }
    if (!strcmp(mode, "hold")) {
        if (turbo(1) != 0) {
            printf("clockprobe: FAIL turbo\n");
            return 1;
        }
        printf("clockprobe: holding turbo\n");
        msleep((number > 0 ? number : 5) * 1000);
        printf("clockprobe: ending with it\n");
        return 0;
    }
    if (!strcmp(mode, "crash")) {
        turbo(1);
        printf("clockprobe: crashing with turbo\n");
        fflush(stdout);
        __asm__ volatile("udf #0");
        return 1;
    }
    msleep(IDLE_MS);
    print_ms("after 2 idle seconds", work());
    print_ms("again", work());
    if (turbo(1) != 0 || turbo(1) != 0) {
        printf("clockprobe: FAIL turbo\n");
        return 1;
    }
    msleep(IDLE_MS);
    print_ms("after 2 idle seconds with turbo", work());
    if (turbo(0) != 0 || turbo(0) != 0) {
        printf("clockprobe: FAIL turbo given back\n");
        return 1;
    }
    printf("clockprobe: done\n");
    return 0;
}
