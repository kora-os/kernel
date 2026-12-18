// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the page allocator (src/mm/frame_alloc.c) over host memory
// standing in for a board's RAM: ranges with gaps, low and high memory, runs
// across bitmap words, accounting, and a long random run against a model.
#include "arch/percpu.h"
#include "lib/panic.h"
#include "mm/frame_alloc.h"
#include "test.h"

void *aligned_alloc(size_t alignment, size_t size);
void *memset(void *dest, int c, size_t n);

void abort(void);

// The real spinlock code, on one simulated core.
static struct cpu test_cpu;

struct cpu *this_cpu(void) {
    test_cpu.caches_on = true;
    return &test_cpu;
}

uint64_t irq_save(void) {
    return 0;
}

void irq_restore(uint64_t flags) {
    (void)flags;
}

void panic(const char *fmt, ...) {
    printf("panic: %s\n", fmt);
    abort();
}

#define PAGE 4096u
#define PAGES 1024u

static uint8_t *ram;

static void *page(size_t n) {
    return ram + n * PAGE;
}

static size_t number(const void *p) {
    return (size_t)((const uint8_t *)p - ram) / PAGE;
}

static struct ram_range pages(size_t start, size_t end) {
    return (struct ram_range){(uintptr_t)page(start), (end - start) * PAGE};
}

static bool zeroed(const void *p, size_t count) {
    const uint8_t *b = p;
    for (size_t i = 0; i < count * PAGE; i++) {
        if (b[i] != 0) {
            return false;
        }
    }
    return true;
}

// Low memory 0 to 299 and 310 to 511, a gap, then high memory 600 to 1023.
static void board(void) {
    if (ram == NULL) {
        ram = aligned_alloc(PAGE, PAGES * PAGE);
    }
    memset(ram, 0xa5, PAGES * PAGE);
    struct ram_range r[] = {pages(0, 300), pages(310, 512), pages(600, PAGES)};
    frame_alloc_init(r, 3, (uintptr_t)page(512));
}

static void ranges(void) {
    board();
    CHECK(frame_alloc_total_count() == 300 + 202 + 424, "total %zu", frame_alloc_total_count());
    CHECK(frame_alloc_free_count() == frame_alloc_total_count(), "all free at first");
    CHECK(frame_alloc_largest_run() == 424, "largest run %zu", frame_alloc_largest_run());

    // Parts of pages at a range's ends are not pages.
    struct ram_range odd[] = {{(uintptr_t)page(0) + 1, 3 * PAGE}, {(uintptr_t)page(8), PAGE - 1}};
    frame_alloc_init(odd, 2, ~(uint64_t)0);
    CHECK(frame_alloc_total_count() == 2, "whole pages only: %zu", frame_alloc_total_count());
    CHECK(frame_alloc() == page(1) && frame_alloc() == page(2) && frame_alloc() == NULL, "those two");

    frame_alloc_init(odd, 0, 0);
    CHECK(frame_alloc_total_count() == 0 && frame_alloc() == NULL && frame_alloc_largest_run() == 0,
          "no RAM at all");
}

static void low_and_high(void) {
    board();
    CHECK(frame_alloc() == page(0), "the kernel's pages are low");
    CHECK(frame_alloc_run(1, FRAME_HIGH) == page(600), "a program's are high");
    CHECK(frame_alloc_pages(300) == NULL, "no low run of 300 (page 0 is taken)");
    CHECK(frame_alloc_pages(202) == page(1), "low, first fit");
    CHECK(frame_alloc_pages(202) == page(310), "over the gap, never across it");
    CHECK(frame_alloc_pages(98) == NULL, "low memory never spills into high");
    CHECK(frame_alloc_run(423, FRAME_HIGH) == page(601), "the rest of the high memory");
    CHECK(frame_alloc_run(97, FRAME_HIGH) == page(203), "high memory full: low will do");
    CHECK(frame_alloc_free_count() == 0 && frame_alloc_run(1, FRAME_HIGH) == NULL, "all taken");

    CHECK(frame_is_low(page(0), 512 * PAGE), "low up to its end");
    CHECK(!frame_is_low(page(511), PAGE + 1) && !frame_is_low(page(600), 1), "not past it");
    CHECK(frame_is_low(ram - 64, 64), "the kernel image is low");

    // One range through the boundary, as virt's RAM: a run may cross it when
    // neither side holds it.
    struct ram_range all[] = {pages(0, PAGES)};
    frame_alloc_init(all, 1, (uintptr_t)page(512));
    CHECK(frame_alloc_run(512, FRAME_HIGH) == page(512), "the high half");
    frame_free_pages(page(512), 512);
    CHECK(frame_alloc_run(700, FRAME_HIGH) == page(0), "longer than either half");
    CHECK(frame_alloc_pages(1) == NULL && frame_alloc_run(1, FRAME_HIGH) == page(700), "what is left");
}

static void zeroing(void) {
    board();
    void *p = frame_alloc_pages(3);
    CHECK(zeroed(p, 3) && ram[3 * PAGE] == 0xa5, "zeroed, and nothing past it");
    memset(p, 0x5a, 3 * PAGE);
    frame_free_pages(p, 3);
    CHECK(frame_alloc_run(3, FRAME_RAW) == p && ((uint8_t *)p)[0] == 0x5a, "raw: left alone");
    frame_free_pages(p, 3);
    p = frame_alloc_pages(3);
    CHECK(zeroed(p, 3), "reused and zeroed");
}

static void bad_frees(void) {
    board();
    void *p = frame_alloc_pages(200);
    size_t before = frame_alloc_free_count();
    frame_free_pages(NULL, 1);
    frame_free_pages(p, 0);
    frame_free_pages(ram - PAGE, 1);
    frame_free_pages((uint8_t *)p + 8, 1);
    frame_free_pages(page(PAGES), 1);
    frame_free_pages(page(PAGES - 1), 2);
    frame_free_pages(page(1), ~(size_t)0);
    frame_free_pages(page(305), 1);   // in a gap
    frame_free_pages(page(299), 12);  // across one
    CHECK(frame_alloc_free_count() == before, "bad frees ignored");
    frame_free_pages(p, 200);
    frame_free_pages(p, 200);
    CHECK(frame_alloc_free_count() == frame_alloc_total_count(), "freed once, counted once");
    CHECK(frame_alloc_pages(0) == NULL && frame_alloc_pages(~(size_t)0) == NULL, "silly counts");
}

// Random runs against a byte per page.
static void model(void) {
    static uint8_t owner[PAGES];
    static struct {
        size_t start, count;
    } runs[64];
    board();
    memset(owner, 0, sizeof(owner));
    uint32_t seed = 1;
    size_t used = 0;
    for (unsigned step = 0; step < 20000; step++) {
        seed = seed * 1103515245u + 12345u;
        unsigned r = (seed >> 8) % 64;
        if (runs[r].count != 0) {
            frame_free_pages(page(runs[r].start), runs[r].count);
            memset(owner + runs[r].start, 0, runs[r].count);
            used -= runs[r].count;
            runs[r].count = 0;
        } else {
            size_t count = 1 + (seed >> 16) % ((seed & 0x80) ? 150 : 5);
            bool high = (seed & 0x4000) != 0;
            uint8_t *p = frame_alloc_run(count, FRAME_RAW | (high ? FRAME_HIGH : 0));
            if (p != NULL) {
                size_t start = number(p);
                bool good = start + count <= PAGES && (high || start + count <= 512);
                for (size_t i = start; good && i < start + count; i++) {
                    good = owner[i] == 0 && !(i >= 300 && i < 310) && !(i >= 512 && i < 600);
                    owner[i] = 1;
                }
                if (!good) {
                    CHECK(false, "step %u: %zu pages at %zu", step, count, start);
                    return;
                }
                runs[r].start = start;
                runs[r].count = count;
                used += count;
            }
        }
        if (frame_alloc_free_count() != frame_alloc_total_count() - used) {
            CHECK(false, "step %u: %zu free, %zu used", step, frame_alloc_free_count(), used);
            return;
        }
    }
    CHECK(used > 0, "the model ran");
}

TEST_MAIN(ranges, low_and_high, zeroing, bad_frees, model)
