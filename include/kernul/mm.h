#ifndef KERNUL_MM_H
#define KERNUL_MM_H

/*
 * include/kernul/mm.h
 *
 * Kernel-internal physical memory manager interface.
 *
 * Physical frames and single-frame object storage.
 *
 * Concurrency model:
 *   The boot CPU owns the PMM. All calls require exclusive access, outside
 *   IRQ context. The current implementation takes no locks.
 *
 * Lifetime model:
 *   mm_phys_alloc() transfers ownership of one page to the caller.
 *   The caller owns the page until mm_phys_free() is called.
 *   Access through a relinquished view is undefined.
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
 * Return the most recently freed page first, otherwise the next ascending
 * tail page. Constant time. Contents are unspecified. Exhaustion preserves state.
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
 * be currently owned by the caller. Invalid or duplicate release halts before
 * mutation. The membership scan costs O(returned frames). The PMM owns the
 * released storage immediately and uses its first word for linkage.
 *
 * CONTEXT: exclusive access outside IRQ context
 * SLEEP:   no    ALLOC: no
 */
void mm_phys_free(phys_addr_t addr);

/*
 * mm_phys_free_count() -> snapshot of available page count
 *
 * Constant-time count of returned frames plus untouched tail pages.
 *
 * CONTEXT: exclusive access outside IRQ context
 * SLEEP:   no    ALLOC: no
 */
u64 mm_phys_free_count(void);

#define MM_OBJECT_MAX_SIZE (MM_PAGE_SIZE - 16u)

/*
 * mm_object_alloc() consumes one frame and transfers only the requested payload
 * to the caller. Its address is aligned for max_align_t. Contents are unspecified.
 * Zero size, oversize, or exhaustion returns NULL without consuming a frame.
 * Exclusive access outside IRQ context. No locks or sleep. Constant time.
 *
 * mm_object_free() accepts NULL or the exact live allocation pointer once.
 * It relinquishes the payload and returns its frame to the PMM. No allocation,
 * locks or sleep. Cost is O(returned frames). Access after release is undefined.
 * Header integrity failures halt; arbitrary pointers are outside the contract.
 * Both calls provide storage only. Process and address-space constructors, IDs
 * and refcounts belong to their owners. Their any-context final put cannot
 * directly call this exclusive, non-IRQ release path.
 */
void *mm_object_alloc(size_t size);
void mm_object_free(void *object);

#endif /* KERNUL_MM_H */
