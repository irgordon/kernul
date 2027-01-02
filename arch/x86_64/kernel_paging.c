/* One-way boot CPU transition to the kernel-owned four-level hierarchy. */
#include "kernel_paging.h"
#include "boot_console.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>

#define FLAGS_IF (1ULL << 9)
#define CR0_WP (1ULL << 16)
#define CR0_PG (1ULL << 31)
#define CR4_PAE (1ULL << 5)
#define CR4_PGE (1ULL << 7)
#define CR4_LA57 (1ULL << 12)
#define CR4_PCIDE (1ULL << 17)
#define EFER_NXE (1ULL << 11)
#define CPUID_NX (1U << 20)
#define EXTENDED_MAX 0x80000000U
#define EXTENDED_FEATURES 0x80000001U
#define ADDRESS_WIDTH 0x80000008U

#ifndef KERNUL_TEST_PAGING
#include <cpuid.h>

static void paging_cpuid(u32 leaf, u32 *eax, u32 *edx)
{
    u32 ebx, ecx;
    __cpuid_count(leaf, 0, *eax, ebx, ecx, *edx);
}

static u64 paging_read_efer(void)
{
    u32 low, high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(0xc0000080u));
    return ((u64)high << 32) | low;
}

static u64 paging_read_flags(void)
{
    u64 flags;
    __asm__ volatile("pushfq; popq %0" : "=r"(flags) : : "memory");
    return flags;
}

static u64 paging_read_cr0(void)
{
    u64 value;
    __asm__ volatile("mov %%cr0, %0" : "=r"(value) : : "memory");
    return value;
}

static u64 paging_read_cr3(void)
{
    u64 value;
    __asm__ volatile("mov %%cr3, %0" : "=r"(value) : : "memory");
    return value;
}

static u64 paging_read_cr4(void)
{
    u64 value;
    __asm__ volatile("mov %%cr4, %0" : "=r"(value) : : "memory");
    return value;
}

static void paging_write_cr0(u64 value)
{
    __asm__ volatile("mov %0, %%cr0" : : "r"(value) : "memory");
}

static void paging_write_cr3(u64 value)
{
    /* Publish all table stores before the serializing switch. PCID and
     * global translations are disabled, and the root has no low flags.
     */
    __asm__ volatile("mov %0, %%cr3" : : "r"(value) : "memory");
}
#endif

/* Only the boot CPU writes once after CR3 readback, with IRQs off. No locks. */
static struct arch_kernel_hierarchy active;

const struct arch_kernel_hierarchy *arch_kernel_active_hierarchy(void)
{
    return active.root_frame ? &active : NULL;
}

static bool supported_cpu(u64 cr0)
{
    u32 eax, edx;
    u64 cr4 = paging_read_cr4();
    if (!(cr0 & CR0_PG) || !(cr4 & CR4_PAE) ||
        (cr4 & (CR4_LA57 | CR4_PCIDE | CR4_PGE)))
        return false;

    paging_cpuid(EXTENDED_MAX, &eax, &edx);
    if (eax < ADDRESS_WIDTH)
        return false;
    paging_cpuid(EXTENDED_FEATURES, &eax, &edx);
    if (!(edx & CPUID_NX))
        return false;
    paging_cpuid(ADDRESS_WIDTH, &eax, &edx);
    u32 bits = eax & 0xffU;
    if (bits < ARCH_SUPPORTED_PHYS_BITS || bits > 52U)
        return false;
    return (paging_read_efer() & EFER_NXE) != 0;
}

kern_err_t arch_kernel_paging_activate(phys_addr_t owned_start, phys_addr_t owned_end)
{
    if (active.root_frame)
        return KERN_EBUSY;
    /* The serial backend also requires exclusive access with IRQs off. */
    if (paging_read_flags() & FLAGS_IF)
        return KERN_EINVAL;
    u64 cr0 = paging_read_cr0();
    if (!supported_cpu(cr0)) {
        (void)arch_boot_console_write("kernul: fatal: unsupported paging CPU state\r\n");
        return KERN_EINVAL;
    }

    struct arch_kernel_hierarchy tree = {0};
    kern_err_t status = arch_kernel_hierarchy_build(arch_kernel_image_layout(),
        owned_start, owned_end, arch_kernel_direct_map_offset(), &tree);
    if (status != KERN_OK) {
        (void)arch_boot_console_write("kernul: fatal: kernel hierarchy build failed\r\n");
        return status;
    }

    if (!(cr0 & CR0_WP))
        paging_write_cr0(cr0 | CR0_WP);
    if (!(paging_read_cr0() & CR0_WP)) {
        arch_kernel_hierarchy_destroy(&tree);
        (void)arch_boot_console_write("kernul: fatal: write protection unavailable\r\n");
        return KERN_EIO;
    }

    /* The builder guarantees an aligned root in the validated PMM interval.
     * Beyond this write the tables may be live, so rollback is forbidden.
     */
    paging_write_cr3(tree.root_frame);
    if (paging_read_cr3() != tree.root_frame) {
        (void)arch_boot_console_write("kernul: fatal: paging root readback failed\r\n");
        arch_halt();
    }
    arch_kernel_hierarchy_pin_active(&tree);
    active = tree;
    (void)arch_boot_console_write("kernul: kernel paging active\r\n");
    return KERN_OK;
}
