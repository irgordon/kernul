/*
 * arch/stub/arch.c
 *
 * Generic stub architecture implementation of the common
 * boundary surfaces. §2.9
 *
 * This stub is for build verification and hosted unit testing only.
 * It is not a real architecture port. Do not copy it as one.
 *
 * A real port provides arch/<target>/arch.c with:
 *   - arch_halt(): disables IRQs and executes the architecture halt instruction
 *   - arch_early_init(): sets up GDT/IDT (x86), exception vectors (AArch64), etc.
 */

#include <kernul/arch.h>
#include <kernul/compiler.h>

#include <kernul/mm.h>
#include <kernul/errors.h>

/* Hosted callers provide page-aligned storage for every accessed frame. */
void *arch_phys_page_view(phys_addr_t page)
{
    if (!page || !mm_is_page_aligned(page))
        arch_halt();
    return (void *)page;
}

#ifndef KERNUL_TEST_PMM_HALT
KERN_NORETURN void arch_halt(void)
{
    /*
     * Stub: no processor halt instruction available in a hosted environment.
     * Infinite loop satisfies the noreturn contract.
     *
     * A real implementation disables interrupts and executes:
     *   x86-64:  cli; hlt (in a loop in case of spurious NMI)
     *   AArch64: msr daifset, #0xf; wfi (in a loop)
     *   RISC-V:  csrci mstatus, 0x8; wfi (in a loop)
     */
    for (;;) {
        /* intentional spin */
    }
}

#endif

void arch_early_init(void)
{
    /*
     * Stub: no real hardware to initialize.
     *
     * A real implementation performs the minimum work to make the CPU
     * usable by C code:
     *   x86-64:  load GDT, set up IDT stubs, configure APIC base
     *   AArch64: set VBAR_EL1, configure TCR_EL1, enable MMU
     *   RISC-V:  set up mtvec/stvec, configure PMP if needed
     */
}

/* The hosted stub has no hardware paging root to install. */
kern_err_t arch_kernel_paging_activate(phys_addr_t start, phys_addr_t end)
{
    (void)start;
    (void)end;
    return KERN_ENOSYS;
}
