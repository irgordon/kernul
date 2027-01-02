/* x86_64 bootstrap-only ownership of a detached four-level tree. */
#ifndef X86_64_KERNEL_HIERARCHY_H
#define X86_64_KERNEL_HIERARCHY_H

#include "kernel_image.h"

/* Exclusive boot CPU, IRQs disabled, no locks. Build publishes both fields
 * together on success. The caller owns the tree until destroy resets both.
 * Treat the descriptor as unique and its tree as immutable between calls.
 */
struct arch_kernel_hierarchy {
    phys_addr_t root_frame;
    u64 table_frame_count;
};

/* Boot CPU after validated handoff. Immutable scalar, no failure, allocation,
 * locks, sleep or ownership transfer.
 */
virt_addr_t arch_kernel_direct_map_offset(void);

/*
 * Caller supplies a borrowed image layout, the complete effective PMM span
 * [owned_start, owned_end), the boot direct-map offset and empty output.
 * Requires four-level geometry, MAXPHYADDR >= 40, NXE and working bootstrap
 * page views. Exclusive boot CPU, IRQs disabled, no locks or sleep.
 * KERN_OK transfers only newly allocated PMM table frames to out. All image
 * and direct-map backing retains its existing ownership. Invalid geometry or
 * nonempty output returns KERN_EINVAL before allocation. KERN_ENOMEM unwinds
 * a partial tree. Failure preserves out. No root activation or invalidation.
 */
kern_err_t arch_kernel_hierarchy_build(const struct arch_kernel_image_layout *image,
                                       phys_addr_t owned_start, phys_addr_t owned_end,
                                       virt_addr_t direct_map_offset,
                                       struct arch_kernel_hierarchy *out);

/*
 * Consume a unique intact tree that has never been hardware-reachable.
 * Exclusive boot CPU, IRQs disabled, bootstrap views still available.
 * No allocation, sleep, locks or invalidation. Clears leaves before returning
 * only table frames to the PMM. Empty descriptor is a no-op. Broken ownership
 * or entry invariants halt; no recoverable failure.
 */
void arch_kernel_hierarchy_destroy(struct arch_kernel_hierarchy *hierarchy);

#endif
