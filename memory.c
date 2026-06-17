/* ============================================================
 * memory.c — Simulated Paging System
 *
 * Each customer has a virtual address space of MAX_PAGES pages.
 * Physical memory has PHYSICAL_FRAMES frames.
 *
 * Two replacement algorithms are implemented and compared:
 *
 *   FIFO (First-In, First-Out)
 *     The frame that was loaded earliest is evicted.
 *     Uses a circular pointer (fifo_ptr) through the frame array.
 *
 *   LRU (Least Recently Used)
 *     The frame holding the page with the smallest lru_counter
 *     (i.e., least recently accessed) is evicted.
 *     Each access increments lru_clock and stamps the frame.
 *
 * Page faults and hits are counted; hit ratio is reported.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/banking.h"

/* ── memory_init ─────────────────────────────────────────── */
void memory_init(PageTable *pt, int num_frames) {
    pt->num_frames  = (num_frames > PHYSICAL_FRAMES)
                      ? PHYSICAL_FRAMES : num_frames;
    pt->page_faults = 0;
    pt->page_hits   = 0;
    pt->lru_clock   = 0;
    pt->fifo_ptr    = 0;

    for (int i = 0; i < PHYSICAL_FRAMES; i++) {
        pt->frames[i]      = -1; /* -1 = empty */
        pt->lru_counter[i] = 0;
    }
}

/* ── frame_find ──────────────────────────────────────────── */
/* Returns frame index holding `page`, or -1 if not present. */
static int frame_find(PageTable *pt, int page) {
    for (int i = 0; i < pt->num_frames; i++)
        if (pt->frames[i] == page) return i;
    return -1;
}

/* ── frame_find_empty ────────────────────────────────────── */
/* Returns first empty frame index, or -1 if all frames full. */
static int frame_find_empty(PageTable *pt) {
    for (int i = 0; i < pt->num_frames; i++)
        if (pt->frames[i] == -1) return i;
    return -1;
}

/* ── memory_access_fifo ──────────────────────────────────── */
/*
 * Access page `page` using FIFO replacement.
 * Returns 0 on hit, 1 on fault.
 */
int memory_access_fifo(PageTable *pt, int page) {
    int idx = frame_find(pt, page);

    if (idx != -1) {
        /* ── HIT ── */
        pt->page_hits++;
        log_event("MEM FIFO HIT  | page=%d frame=%d", page, idx);
        return 0;
    }

    /* ── FAULT ── */
    pt->page_faults++;

    int target = frame_find_empty(pt);
    if (target == -1) {
        /* No empty frame — evict FIFO victim */
        target = pt->fifo_ptr;
        log_event("MEM FIFO EVICT| page=%d evicted from frame=%d",
                  pt->frames[target], target);
    }

    pt->frames[target] = page;
    pt->fifo_ptr = (target + 1) % pt->num_frames;

    log_event("MEM FIFO FAULT| page=%d loaded into frame=%d", page, target);
    return 1;
}

/* ── memory_access_lru ───────────────────────────────────── */
/*
 * Access page `page` using LRU replacement.
 * Returns 0 on hit, 1 on fault.
 */
int memory_access_lru(PageTable *pt, int page) {
    pt->lru_clock++;                    /* advance global time */
    int idx = frame_find(pt, page);

    if (idx != -1) {
        /* ── HIT ── update recency stamp */
        pt->lru_counter[idx] = pt->lru_clock;
        pt->page_hits++;
        log_event("MEM LRU  HIT  | page=%d frame=%d stamp=%d",
                  page, idx, pt->lru_clock);
        return 0;
    }

    /* ── FAULT ── */
    pt->page_faults++;

    int target = frame_find_empty(pt);
    if (target == -1) {
        /* Find LRU victim (lowest counter) */
        target = 0;
        for (int i = 1; i < pt->num_frames; i++)
            if (pt->lru_counter[i] < pt->lru_counter[target])
                target = i;

        log_event("MEM LRU  EVICT| page=%d evicted from frame=%d (stamp=%d)",
                  pt->frames[target], target, pt->lru_counter[target]);
    }

    pt->frames[target]      = page;
    pt->lru_counter[target] = pt->lru_clock;

    log_event("MEM LRU  FAULT| page=%d loaded into frame=%d stamp=%d",
              page, target, pt->lru_clock);
    return 1;
}

/* ── memory_print_stats ──────────────────────────────────── */
void memory_print_stats(PageTable *pt, const char *algo_name) {
    long total   = pt->page_faults + pt->page_hits;
    double ratio = (total > 0)
                   ? (double)pt->page_hits / (double)total * 100.0
                   : 0.0;

    printf("  ┌──────────────────────────────────────┐\n");
    printf("  │  Memory Stats — %-21s│\n", algo_name);
    printf("  ├──────────────────────────────────────┤\n");
    printf("  │  Page Faults  : %-20ld │\n", pt->page_faults);
    printf("  │  Page Hits    : %-20ld │\n", pt->page_hits);
    printf("  │  Total Accesses: %-19ld │\n", total);
    printf("  │  Hit Ratio    : %-19.1f%% │\n", ratio);
    printf("  └──────────────────────────────────────┘\n");

    log_event("MEM STATS [%s] faults=%ld hits=%ld ratio=%.1f%%",
              algo_name, pt->page_faults, pt->page_hits, ratio);
}
