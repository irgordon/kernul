/* x86_64 boot paging state and compile-time register boundary. */
#ifndef X86_64_KERNEL_PAGING_H
#define X86_64_KERNEL_PAGING_H

#include "kernel_hierarchy.h"

/* Exclusive boot CPU, IRQs off. Borrow permanent read-only ownership metadata
 * after activation, or NULL before it. No allocation, sleep or locks.
 */
const struct arch_kernel_hierarchy *arch_kernel_active_hierarchy(void);

/*
 * Update the first page after the kernel image in the active four-level root.
 * Only an existing path outside the permanent direct map is eligible. Zero
 * means absent. Install, replace or remove a supervisor RW+XD alias. The
 * exclusive boot CPU must keep IRQs off and serialize all access to the slot.
 * Caller supplies live, owned ordinary data frames, excluding paging storage,
 * and retains ownership. Range checks cannot establish allocation or role.
 *
 * KERN_OK follows one aligned atomic PTE update and local INVLPG(address).
 * Only then may the caller reclaim the old frame after resolving other
 * references. Old A/D history is discarded. No allocation, release, locks,
 * sleep, CR3 write or remote invalidation. At most three CAS attempts.
 * KERN_EINVAL: invalid input, CPU state or entry format. KERN_ENOENT: absent
 * path or expected leaf. KERN_EBUSY: occupied slot, wrong frame or conflicting
 * change. Failure makes no software entry change and issues no invalidation.
 */
kern_err_t arch_kernel_live_leaf_update(virt_addr_t address, phys_addr_t expected_frame,
                                        phys_addr_t replacement_frame);

#ifdef KERNUL_TEST_PAGING
/* Hosted target supplies register observations without privileged instructions. */
u64 paging_read_flags(void);
u64 paging_read_cr0(void);
u64 paging_read_cr3(void);
u64 paging_read_cr4(void);
void paging_write_cr0(u64 value);
void paging_write_cr3(u64 value);
void paging_cpuid(u32 leaf, u32 *eax, u32 *edx);
u64 paging_read_efer(void);
void paging_before_leaf_cas(u64 *entry);
void paging_invalidate_page(virt_addr_t address);
#endif

#endif
