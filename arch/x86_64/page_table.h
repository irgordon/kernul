/* x86_64-private construction of detached 4 KiB leaf tables. */
#ifndef X86_64_PAGE_TABLE_H
#define X86_64_PAGE_TABLE_H

#include <kernul/types.h>

#define ARCH_LEAF_ENTRY_COUNT 512u
#define ARCH_SUPPORTED_PHYS_BITS 40u

/*
 * Install a present, writable, supervisor-only, execute-disabled ordinary RAM
 * entry. Caller owns both frames and has exclusive access outside IRQ context.
 * The table has a writable direct-map view, was zeroed after allocation, has
 * since been edited only by this operation, and has never been reachable
 * from a hardware paging root since initialization. Keep data_frame live
 * while referenced. Caller guarantees RAM, ownership, detachment, MAXPHYADDR
 * >= 40 and IA32_EFER.NXE. This operation does not verify those guarantees.
 *
 * KERN_EINVAL leaves the table intact: invalid slot, zero, unaligned or
 * out-of-width frame, alias, or nonzero destination. KERN_OK writes one entry.
 * No allocation, release, locks, sleep, ownership transfer or TLB invalidation.
 * Widening the physical address limit requires CPU feature capture and review.
 */
kern_err_t arch_page_table_install_leaf(phys_addr_t table_frame, size_t slot,
                                       phys_addr_t data_frame);

#endif
