/* x86_64 boot paging state and compile-time register boundary. */
#ifndef X86_64_KERNEL_PAGING_H
#define X86_64_KERNEL_PAGING_H

#include "kernel_hierarchy.h"

/* Exclusive boot CPU, IRQs off. Borrow permanent read-only ownership metadata
 * after activation, or NULL before it. No allocation, sleep or locks.
 */
const struct arch_kernel_hierarchy *arch_kernel_active_hierarchy(void);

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
#endif

#endif
