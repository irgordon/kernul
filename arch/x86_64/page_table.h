/* x86_64-private construction of detached paging structures. */
#ifndef X86_64_PAGE_TABLE_H
#define X86_64_PAGE_TABLE_H

#include <kernul/types.h>

#define ARCH_LEAF_ENTRY_COUNT 512u
#define ARCH_PAGE_DIRECTORY_ENTRY_COUNT 512u
#define ARCH_PDPT_ENTRY_COUNT 512u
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

/*
 * Install table_frame | 0x3 in the caller-selected directory slot. The
 * non-leaf PDE is present, writable and supervisor-only. All other flags
 * are clear: PS=0 selects a child table and XD=0 is legal even without NXE.
 * Effective permissions depend on all levels if the hierarchy becomes live.
 *
 * Context: exclusive caller outside IRQ context. Caller owns both ordinary
 * RAM frames and guarantees their roles and detachment; these are unchecked.
 * Both were zeroed after allocation and have never been reachable from a
 * hardware root since initialization. Only this operation edits the directory;
 * only arch_page_table_install_leaf edits the child during construction.
 * Only the directory requires a writable direct-map view. No child access.
 *
 * KERN_EINVAL preserves both frames for a slot outside [0, 512), a zero,
 * unaligned or out-of-width frame, alias, or nonzero destination.
 * KERN_OK changes only the selected PDE. Both addresses must fit in 40 bits.
 * A child may be shared: retain it until every parent reference is cleared
 * and retain each data frame while referenced by a leaf. No reference count,
 * ownership transfer, allocation, release, lock or sleep. Detachment since
 * initialization permits omission of TLB invalidation; inactivity alone does not.
 */
kern_err_t arch_page_directory_install_table(phys_addr_t directory_frame,
                                             size_t slot, phys_addr_t table_frame);

/*
 * Install directory_frame | 0x3 in one caller-selected PDPT slot. The entry
 * is present, writable, supervisor-only; PS=0 selects the directory, XD=0
 * permits execution subject to lower levels. All other flag bits are clear.
 *
 * Caller guarantees ordinary RAM, frame roles and ownership, MAXPHYADDR >= 40,
 * exclusive non-IRQ access, and detachment of the whole subtree: no hardware
 * root has reached these tables since initialization. During construction
 * each starts zeroed and only its level-specific install operation edits it.
 * Only the PDPT needs a writable direct-map view for this call.
 *
 * KERN_EINVAL preserves all frames for a bad slot, zero, unaligned or
 * out-of-width frame, self-link or nonzero destination. KERN_OK writes one
 * PDPTE. A directory may be shared: retain it until every parent link is
 * cleared, and likewise retain each referenced table and data frame.
 * No reference count, ownership transfer, allocation, release, locks or sleep.
 * No TLB invalidation is needed because these structures were never reachable.
 */
kern_err_t arch_pdpt_install_directory(phys_addr_t pdpt_frame, size_t slot,
                                       phys_addr_t directory_frame);

#endif
