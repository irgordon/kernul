#ifndef KERNUL_MM_H
#define KERNUL_MM_H

/*
 * include/kernul/mm.h
 *
 * Kernel-internal physical memory manager interface.
 *
 * Phase 2 scope: PMM only.
 *   - Physical page allocation and release.
 *   - Page size constants.
 *
 * Out of scope until later phases:
 *   - Heap / object allocation (no complex allocation — Phase 2 constraint)
 *   - Virtual mapping and paging policy (no paging policy — Phase 2 constraint)
 *   - DMA mapping
 *
 * Concurrency model:
 *   The boot CPU owns the PMM. All calls require exclusive access, outside
 *   IRQ context. The current implementation takes no locks.
 *
 * Lifetime model:
 *   mm_phys_alloc() transfers ownership of one page to the caller.
 *   The caller owns the page until mm_phys_free() is called.
 *   Double-free is undefined behavior.
 */

#include <kernul/types.h>

/* -------------------------------------------------------------------------
 * Page constants
 * ---------------------------------------------------------------------- */

#define MM_PAGE_SHIFT       12
#define MM_PAGE_SIZE        (1UL << MM_PAGE_SHIFT)
#define MM_PAGE_MASK        (~(MM_PAGE_SIZE - 1UL))

#define mm_page_align_down(a)  ((a) & MM_PAGE_MASK)
#define mm_page_align_up(a)    (((a) + MM_PAGE_SIZE - 1UL) & MM_PAGE_MASK)
#define mm_is_page_aligned(a)  (((a) & (MM_PAGE_SIZE - 1UL)) == 0)

/* -------------------------------------------------------------------------
 * Physical memory manager
 * ---------------------------------------------------------------------- */

/*
 * mm_phys_init(mem_start, mem_end, reserved_start, reserved_end)
 *
 * Transfers management of eligible pages in [mem_start, mem_end) to the PMM.
 * Round the selected bounds inward to complete pages and exclude page zero.
 * (0, 0) omits the reservation. A disjoint reservation leaves the bounds
 * intact. On overlap, keep only complete pages following reserved_end.
 * The prefix, reserved pages and all other intervals remain unmanaged.
 *
 * Called once during early boot from init/main.c after boot_info is
 * validated. Reinitialization resets all PMM state and requires exclusive
 * ownership with no live allocations, as in an isolated hosted test.
 *
 * CONTEXT: single bootstrap caller, outside IRQ context, no concurrent use
 * SLEEP: no    ALLOC: no    LOCKS: none required or acquired
 * PRECONDITIONS: mem_start < mem_end and every supplied reservation has
 * reserved_start < reserved_end. A violation halts through arch_halt()
 * before either bound changes. A valid nonempty interval with zero eligible
 * pages returns normally with zero available pages.
 */
void mm_phys_init(phys_addr_t mem_start,     phys_addr_t mem_end,
                  phys_addr_t reserved_start, phys_addr_t reserved_end);

/*
 * mm_phys_alloc() -> physical address of one page, or 0 on exhaustion
 *
 * The returned page is not zeroed. Alignment is MM_PAGE_SIZE.
 *
 * CONTEXT: exclusive access outside IRQ context
 * SLEEP:   no    ALLOC: yes (one physical page)
 * FAILURE: returns 0
 * OWNERSHIP: caller owns until mm_phys_free()
 */
phys_addr_t mm_phys_alloc(void);

/*
 * mm_phys_free(addr)
 *
 * Return a page to the allocator. addr must be page-aligned and must
 * have been returned by mm_phys_alloc(). Double-free is undefined behavior.
 *
 * CONTEXT: exclusive access outside IRQ context
 * SLEEP:   no    ALLOC: no
 */
void mm_phys_free(phys_addr_t addr);

/*
 * mm_phys_free_count() -> snapshot of available page count
 *
 * Use for diagnostics and tests only.
 *
 * CONTEXT: exclusive access outside IRQ context
 * SLEEP:   no    ALLOC: no
 */
u64 mm_phys_free_count(void);

#endif /* KERNUL_MM_H */
