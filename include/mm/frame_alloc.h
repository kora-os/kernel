#pragma once

#include "common.h"
#include "mm/ram.h"

#ifdef __cplusplus
extern "C" {
#endif

// Physical 4 KB page allocator over all the board's free RAM (mm/ram.h):
// everything the kernel and the programs allocate while running comes from
// this one pool. Backed by a bitmap, so pages can be freed and reused. With the
// flat identity map, returned pointers are usable as-is by both the kernel and
// EL0. Safe to call from interrupt handlers.
//
// Not every device reaches all the RAM, so the pool has a low part, below the
// `dma_end` given at boot, as an Amiga had chip memory. The kernel, its heap
// (Circle's too) and DMA buffers take pages there only; programs ask for
// FRAME_HIGH and get the RAM above it first. A board with 1 GB has only the
// low part, which all share.

// Give the allocator its ranges: free RAM, lowest first, not overlapping.
void frame_alloc_init(const struct ram_range *ranges, unsigned count, uint64_t dma_end);

// Allocate one zeroed 4 KB page in low memory. Returns NULL if there is none.
void *frame_alloc(void);

// Allocate `count` contiguous zeroed 4 KB pages in low memory. Returns a pointer
// to the first page, or NULL if no run of that length is free. `count == 0`
// returns NULL.
void *frame_alloc_pages(size_t count);

// The same with FRAME_* flags.
#define FRAME_HIGH 1u  // anywhere, above the low memory if it fits there
#define FRAME_RAW 2u   // not zeroed: the caller overwrites all of it
void *frame_alloc_run(size_t count, unsigned flags);

// Zero `count` whole pages.
void frame_zero_pages(void *pages, size_t count);

// Free a single page previously returned by frame_alloc().
void frame_free(void *page);

// Free `count` contiguous pages previously returned by frame_alloc_pages() or
// frame_alloc_run() (pass the same pointer and count). Freeing something not
// from the pool, or a mismatched range, is ignored.
void frame_free_pages(void *pages, size_t count);

// Whether [ptr, ptr + size) is in low memory, where any device can reach it.
bool frame_is_low(const void *ptr, size_t size);

// Pool accounting for diagnostics: free pages now, pages in the pool, and the
// pages of the longest free run, the most one allocation can have.
size_t frame_alloc_free_count(void);
size_t frame_alloc_total_count(void);
size_t frame_alloc_largest_run(void);

#ifdef __cplusplus
}
#endif
