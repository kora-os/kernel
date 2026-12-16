#include "mm/frame_alloc.h"
#include "arch/spinlock.h"
#include "mm.h"

// The most RAM the bitmap covers, from the first range's start: a Pi 3 has
// 1 GB, the rest what the MMU maps. One bit a page: 32 KB a gigabyte.
#if defined(RPI_VERSION) && RPI_VERSION == 3 && !defined(KORAOS_VIRT)
#define MAX_BYTES ((uint64_t)1 << 30)
#else
#define MAX_BYTES RAM_MAP_END
#endif
#define MAX_FRAMES (MAX_BYTES / PAGE_SIZE)
#define BITS_PER_WORD 64
#define BITMAP_WORDS (MAX_FRAMES / BITS_PER_WORD)
#define ALL_USED (~(uint64_t)0)

// One bit per page from pool_base: 1 = allocated, or no RAM of the pool's
// (the gaps between its ranges); 0 = free.
// frame_lock (IRQ-safe) covers the bitmap and the free count.
static struct spinlock frame_lock = SPINLOCK_INIT("frames");

static uint64_t bitmap[BITMAP_WORDS];
static uintptr_t pool_base;
static size_t pool_frames;  // the bitmap's pages, gaps included
static size_t low_frames;   // how many of them, from the first, are low memory
static size_t total_frames; // pages of RAM
static size_t free_frames;

// The pool's ranges, as page numbers from pool_base, [start, end).
static struct {
    size_t start, end;
} spans[RAM_RANGES_MAX];
static unsigned span_count;

// The bits of word `w` that stand for pages in [start, end).
static uint64_t word_mask(size_t w, size_t start, size_t end) {
    size_t first = w * BITS_PER_WORD;
    uint64_t mask = ALL_USED;
    if (start > first) {
        mask &= ALL_USED << (start - first);
    }
    if (end < first + BITS_PER_WORD) {
        mask &= ~(ALL_USED << (end - first));
    }
    return mask;
}

static void mark_used(size_t start, size_t end) {
    for (size_t w = start / BITS_PER_WORD; w * BITS_PER_WORD < end; w++) {
        bitmap[w] |= word_mask(w, start, end);
    }
}

// Mark [start, end) free; returns how many of the pages were used.
static size_t mark_free(size_t start, size_t end) {
    size_t freed = 0;
    for (size_t w = start / BITS_PER_WORD; w * BITS_PER_WORD < end; w++) {
        uint64_t used = bitmap[w] & word_mask(w, start, end);
        bitmap[w] &= ~used;
        if (used == ALL_USED) {
            freed += BITS_PER_WORD;
        } else {
            for (; used != 0; used &= used - 1) {
                freed++;
            }
        }
    }
    return freed;
}

// The first page in [from, end) that is used (or free, for `used` false), or
// `end`: a word at a time, since the RAM may be a million pages.
static size_t next_page(size_t from, size_t end, bool used) {
    while (from < end) {
        size_t w = from / BITS_PER_WORD;
        uint64_t word = (used ? bitmap[w] : ~bitmap[w]) & word_mask(w, from, end);
        if (word != 0) {
            return w * BITS_PER_WORD + (size_t)__builtin_ctzll(word);
        }
        from = (w + 1) * BITS_PER_WORD;
    }
    return end;
}

// First fit: the start of the first run of `count` free pages in [from, end),
// or `end` if there is none.
static size_t find_run(size_t from, size_t end, size_t count) {
    size_t start = next_page(from, end, false);
    while (start < end && count <= end - start) {
        size_t stop = next_page(start, start + count, true);
        if (stop == start + count) {
            return start;
        }
        start = next_page(stop, end, false);
    }
    return end;
}

void frame_zero_pages(void *pages, size_t count) {
    size_t bytes = count * PAGE_SIZE;
#ifdef __aarch64__
    // DC ZVA zeroes a block without reading it first, which a large run needs:
    // 64 bytes on these cores, always a fraction of a page.
    uint64_t dczid;
    __asm__ volatile("mrs %0, dczid_el0" : "=r"(dczid));
    size_t block = (size_t)4 << (dczid & 15);
    if ((dczid & 16) == 0 && block <= PAGE_SIZE) {
        for (uintptr_t p = (uintptr_t)pages, end = p + bytes; p < end; p += block) {
            __asm__ volatile("dc zva, %0" ::"r"(p) : "memory");
        }
        return;
    }
#endif
    volatile uint64_t *p = (volatile uint64_t *)pages;
    for (size_t i = 0; i < bytes / sizeof(uint64_t); i++) {
        p[i] = 0;
    }
}

void frame_alloc_init(const struct ram_range *ranges, unsigned count, uint64_t dma_end) {
    pool_base = 0;
    pool_frames = low_frames = total_frames = free_frames = 0;
    span_count = 0;
    for (size_t i = 0; i < BITMAP_WORDS; i++) {
        bitmap[i] = ALL_USED;
    }
    for (unsigned i = 0; i < count && span_count < RAM_RANGES_MAX; i++) {
        // Whole pages only.
        uint64_t base = (ranges[i].base + PAGE_SIZE - 1) & ~(uint64_t)(PAGE_SIZE - 1);
        uint64_t end = (ranges[i].base + ranges[i].size) & ~(uint64_t)(PAGE_SIZE - 1);
        if (span_count == 0) {
            pool_base = base;
        }
        if (end > pool_base + MAX_BYTES) {
            end = pool_base + MAX_BYTES;
        }
        if (base >= end) {
            continue;
        }
        size_t first = (base - pool_base) / PAGE_SIZE;
        size_t last = (end - pool_base) / PAGE_SIZE;
        spans[span_count].start = first;
        spans[span_count].end = last;
        span_count++;
        total_frames += mark_free(first, last);
        pool_frames = last;
    }
    free_frames = total_frames;
    if (dma_end > pool_base) {
        uint64_t low = (dma_end - pool_base) / PAGE_SIZE;
        low_frames = low < pool_frames ? low : pool_frames;
    }
}

void *frame_alloc_run(size_t count, unsigned flags) {
    if (count == 0 || count > total_frames) {
        return NULL;
    }

    // The kernel heap allocates from interrupt handlers too (the USB stack's
    // completion routines), hence the IRQ-safe lock. Zeroing happens after
    // dropping it: the run is already ours.
    uint64_t irq = spin_lock_irqsave(&frame_lock);
    size_t end = low_frames;
    size_t start = end;
    if (flags & FRAME_HIGH) {
        end = pool_frames;
        start = find_run(low_frames, end, count);
    }
    if (start == end) {
        start = find_run(0, end, count);
    }
    void *page = NULL;
    if (start != end) {
        mark_used(start, start + count);
        free_frames -= count;
        page = (void *)(pool_base + start * PAGE_SIZE);
    }
    spin_unlock_irqrestore(&frame_lock, irq);

    if (page != NULL && !(flags & FRAME_RAW)) {
        frame_zero_pages(page, count);
    }
    return page;
}

void *frame_alloc_pages(size_t count) {
    return frame_alloc_run(count, 0);
}

void *frame_alloc(void) {
    return frame_alloc_pages(1);
}

void frame_free_pages(void *pages, size_t count) {
    uintptr_t addr = (uintptr_t)pages;
    if (pages == NULL || count == 0 || addr < pool_base || (addr - pool_base) % PAGE_SIZE != 0) {
        return;  // Not a page from this pool.
    }
    size_t start = (addr - pool_base) / PAGE_SIZE;
    if (start >= pool_frames || count > pool_frames - start) {
        return;
    }
    // Not over a gap between the ranges: those pages are not RAM to hand out.
    for (size_t at = start; at < start + count;) {
        unsigned i = 0;
        while (i < span_count && !(at >= spans[i].start && at < spans[i].end)) {
            i++;
        }
        if (i == span_count) {
            return;
        }
        at = spans[i].end;
    }

    uint64_t irq = spin_lock_irqsave(&frame_lock);
    free_frames += mark_free(start, start + count);
    spin_unlock_irqrestore(&frame_lock, irq);
}

void frame_free(void *page) {
    frame_free_pages(page, 1);
}

bool frame_is_low(const void *ptr, size_t size) {
    // The kernel image, before the pool, is low too.
    uintptr_t low_end = pool_base + low_frames * PAGE_SIZE;
    return (uintptr_t)ptr <= low_end && size <= low_end - (uintptr_t)ptr;
}

size_t frame_alloc_free_count(void) {
    return free_frames;
}

size_t frame_alloc_total_count(void) {
    return total_frames;
}

size_t frame_alloc_largest_run(void) {
    size_t largest = 0;
    uint64_t irq = spin_lock_irqsave(&frame_lock);
    for (size_t at = next_page(0, pool_frames, false); at < pool_frames;) {
        size_t stop = next_page(at, pool_frames, true);
        if (stop - at > largest) {
            largest = stop - at;
        }
        at = next_page(stop, pool_frames, false);
    }
    spin_unlock_irqrestore(&frame_lock, irq);
    return largest;
}
