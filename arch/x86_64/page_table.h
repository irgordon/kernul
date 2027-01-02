/* x86_64-private construction of detached paging structures. */
#ifndef X86_64_PAGE_TABLE_H
#define X86_64_PAGE_TABLE_H

#include <kernul/types.h>

#define ARCH_LEAF_ENTRY_COUNT 512u
#define ARCH_PAGE_DIRECTORY_ENTRY_COUNT 512u
#define ARCH_PDPT_ENTRY_COUNT 512u
#define ARCH_PML4_ENTRY_COUNT 512u
#define ARCH_SUPPORTED_PHYS_BITS 40u

/* Closed supervisor modes. No writable-executable encoding is available. */
typedef enum {
    ARCH_LEAF_SUPERVISOR_RX,
    ARCH_LEAF_SUPERVISOR_RO_XD,
    ARCH_LEAF_SUPERVISOR_RW_XD,
} arch_leaf_permission_t;

/*
 * Install into an empty detached slot or clear an exact frame and permission
 * match. Both operations use the leaf caller, lifetime and cost rules below.
 * Only the table is accessed. KERN_OK changes one word. KERN_EINVAL preserves
 * both frames for invalid inputs or a destination mismatch, including any
 * extra Accessed, Dirty or User bit. Unknown modes fail before view acquisition.
 * Clear releases no frame. Account for all aliases before reclaiming storage.
 * These encodings alone do not enforce permissions across physical aliases.
 */
kern_err_t arch_page_table_install_leaf_with_permissions(
    phys_addr_t table_frame, size_t slot, phys_addr_t data_frame,
    arch_leaf_permission_t permission);
kern_err_t arch_page_table_clear_leaf_with_permissions(
    phys_addr_t table_frame, size_t slot, phys_addr_t data_frame,
    arch_leaf_permission_t permission);

/*
 * Install a present, writable, supervisor-only, execute-disabled ordinary RAM
 * entry. Caller owns both frames and has exclusive access outside IRQ context.
 * The table has a writable direct-map view, was zeroed after allocation, has
 * since been edited only by the detached leaf operations, and has never been reachable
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
 * only the detached leaf operations edit the child during construction.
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

/*
 * Install pdpt_frame | 0x3 in a caller-selected empty PML4 slot. Present and
 * RW are set, U/S and XD clear, and reserved bit 7 is zero. The slot alone
 * assigns no virtual address. Activation requires a separate contract.
 *
 * The caller owns the ordinary RAM frames and guarantees correct roles,
 * exclusive non-IRQ access, and detachment: all four paging structures were
 * zeroed after allocation and have never been reachable from a hardware root
 * since initialization. During construction each level is edited only through
 * its own install operation. Only the PML4 requires a writable direct-map
 * view for this call. Descendants are never inspected.
 *
 * KERN_OK changes only the selected word. KERN_EINVAL preserves all frames
 * for an invalid slot, zero, unaligned or out-of-width frame, alias, or
 * nonzero destination. Keep shared PDPTs live until all incoming references
 * are cleared; this lifetime rule applies down the chain. No allocation,
 * release, locking, sleep, reference acquisition or ownership transfer.
 * Detachment since initialization makes TLB invalidation unnecessary here.
 */
kern_err_t arch_pml4_install_pdpt(phys_addr_t pml4_frame, size_t slot,
                                  phys_addr_t pdpt_frame);

/*
 * Clear exactly one incoming reference in a detached PML4. Caller guarantees
 * the same frame roles, ownership, writable parent view and exclusive non-IRQ
 * context as for install. Both frames must have remained unreachable from a
 * hardware root since initialization, so this operation needs no invalidation.
 *
 * KERN_OK changes only a slot containing exactly pdpt_frame | 0x3 to zero.
 * A bad slot, invalid raw frame, alias or mismatched word returns KERN_EINVAL
 * with all frames unchanged. Only the PML4 is accessed. No locks, sleep,
 * allocation, release or ownership transfer. The caller must account for
 * every other reference in this or another PML4 before releasing the PDPT.
 */
kern_err_t arch_pml4_clear_pdpt(phys_addr_t pml4_frame, size_t slot,
                                phys_addr_t pdpt_frame);

/*
 * Clear one exact directory reference from a detached PDPT. The caller
 * guarantees the install operation's ownership, roles, writable parent view,
 * and exclusive non-IRQ context. Detachment since initialization permits
 * this change without TLB invalidation.
 *
 * KERN_OK changes only directory_frame | 0x3 in the selected slot to zero.
 * Invalid slot, raw frames, alias or mismatched word returns KERN_EINVAL
 * without mutation. Only the PDPT is accessed. No locks, sleep, allocation,
 * release or ownership transfer. Before releasing the directory the caller
 * must account for every other incoming reference in this or another PDPT.
 */
kern_err_t arch_pdpt_clear_directory(phys_addr_t pdpt_frame, size_t slot,
                                     phys_addr_t directory_frame);

/*
 * Clear one exact leaf-table reference in a detached directory. The caller
 * guarantees the install operation's ordinary RAM ownership, frame roles,
 * writable directory view and exclusive non-IRQ context. Neither frame has
 * been reachable from a hardware root since initialization; no invalidation
 * is needed. Only the directory is accessed.
 *
 * KERN_OK replaces exactly table_frame | 0x3 in the selected slot with zero.
 * Invalid slot, invalid raw frames, alias or mismatch returns KERN_EINVAL
 * without mutation. No allocation, release, locks, sleep or ownership transfer.
 * The caller accounts for every remaining reference in this or another
 * directory before releasing the leaf table.
 */
kern_err_t arch_page_directory_clear_table(phys_addr_t directory_frame, size_t slot,
                                           phys_addr_t table_frame);

/*
 * Clear one detached supervisor RW+XD leaf. Caller guarantees the install operation's RAM
 * ownership, frame roles, writable table view and exclusive non-IRQ context.
 * The table has never been reachable from a hardware root since initialization,
 * so this operation requires no TLB invalidation.
 *
 * KERN_OK changes only the selected PTE from data_frame | 0x8000000000000003
 * to zero. XD must match and Accessed and Dirty must be clear. Invalid slot,
 * invalid raw frames, alias or any word mismatch returns KERN_EINVAL without
 * mutation. Only the table is accessed. No allocation, release, locking,
 * sleep or ownership transfer. The caller must account for all remaining
 * references in this or other tables before releasing the data frame.
 */
kern_err_t arch_page_table_clear_leaf(phys_addr_t table_frame, size_t slot,
                                      phys_addr_t data_frame);

/*
 * Terminal RW+XD alias of the leaf table's own storage. Only the detached
 * direct-map builder may use these calls. It derives slot from offset + frame.
 * Caller owns the writable ordinary RAM table, exclusively outside IRQ context.
 * KERN_OK installs into zero or clears the exact self word. Invalid frame,
 * slot or word returns KERN_EINVAL unchanged. No allocation, release, locks,
 * sleep, ownership transfer or invalidation.
 */
kern_err_t arch_direct_map_install_self(phys_addr_t table_frame, size_t slot);
kern_err_t arch_direct_map_clear_self(phys_addr_t table_frame, size_t slot);

#endif
