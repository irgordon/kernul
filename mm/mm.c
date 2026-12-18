/*
 * mm/mm.c
 *
 * Physical memory manager stub. Phase 2.
 * Public interface: include/kernul/mm.h
 *
 * Phase 2 scope: physical page allocation only.
 * Heap, virtual mapping, and DMA are out of scope.
 *
 * Implementation: bump allocator.
 * STUB: no free-list reclaim. mm_phys_free() is a no-op.
 * Replace with a real free-list before reclaim is required.
 */

#include <kernul/mm.h>
#include <kernul/arch.h>

/*
 * PMM-owned, exclusively accessed in one context, without a lock or IRQ
 * observers. Init sets both bounds. Only a successful allocation advances
 * phys_bump. Concurrent use requires a future synchronization contract.
 */
static phys_addr_t phys_bump;
static phys_addr_t phys_end;

void mm_phys_init(phys_addr_t mem_start,     phys_addr_t mem_end,
                  phys_addr_t reserved_start, phys_addr_t reserved_end)
{
    bool has_reservation = reserved_start != 0 || reserved_end != 0;
    if (mem_start >= mem_end || (has_reservation && reserved_start >= reserved_end))
        arch_halt();

    /* Bound each upward rounding by a representable aligned endpoint. */
    phys_addr_t end = mm_page_align_down(mem_end);
    phys_addr_t start = end;
    if (mem_start < end)
        start = mm_page_align_up(mem_start);
    if (start == 0 && end != 0)
        start = MM_PAGE_SIZE;

    if (reserved_start < end && start < reserved_end)
        start = reserved_end >= end ? end : mm_page_align_up(reserved_end);

    phys_bump = start;
    phys_end = end;
}

phys_addr_t mm_phys_alloc(void)
{
    /* STUB: bump. Not SMP-safe. No reclaim. */
    if (phys_end - phys_bump < MM_PAGE_SIZE)
        return 0;

    phys_addr_t page  = phys_bump;
    phys_bump        += MM_PAGE_SIZE;
    return page;
}

void mm_phys_free(phys_addr_t addr)
{
    /*
     * STUB: bump allocator cannot reclaim. No-op.
     * Replace with free-list return before reclaim is needed.
     */
    (void)addr;
}

u64 mm_phys_free_count(void)
{
    if (phys_bump >= phys_end)
        return 0;
    return (phys_end - phys_bump) / MM_PAGE_SIZE;
}
