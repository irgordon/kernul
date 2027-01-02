/* Boot CPU root activation and exclusive single-page live updates. */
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
static phys_addr_t active_start;
static phys_addr_t active_end;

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
    active_start = owned_start;
    active_end = owned_end;
    active = tree;
    (void)arch_boot_console_write("kernul: kernel paging active\r\n");
    return KERN_OK;
}

#define LIVE_FLAGS UINT64_C(0x8000000000000003)
#define ACCESSED UINT64_C(0x20)
#define DIRTY UINT64_C(0x40)
#define LEAF_AD (ACCESSED | DIRTY)
#define FRAME_BITS (((UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS) - 1) & MM_PAGE_MASK)
#define SLOT_MASK UINT64_C(0x1ff)

#ifndef KERNUL_TEST_PAGING
static void paging_invalidate_page(virt_addr_t address)
{
    __asm__ volatile("invlpg (%0)" : : "r"(address) : "memory");
}
#endif

static bool owned_page(phys_addr_t frame)
{
    return frame >= active_start && frame < active_end && mm_is_page_aligned(frame);
}

static bool temporary_slot(virt_addr_t address)
{
    const struct arch_kernel_image_region *last =
        &arch_kernel_image_layout()->regions[ARCH_KERNEL_IMAGE_REGION_COUNT - 1];
    virt_addr_t offset = arch_kernel_direct_map_offset();

    /* Activation validated image and direct-map endpoints. */
    return address >= UINT64_C(0xffff800000000000) && mm_is_page_aligned(address) &&
           address <= UINT64_MAX - MM_PAGE_SIZE &&
           address == last->virt_start + last->page_count * MM_PAGE_SIZE &&
           (address < offset + active_start || address >= offset + active_end);
}

static kern_err_t find_live_leaf(virt_addr_t address, u64 **out)
{
    phys_addr_t frame = active.root_frame;
    for (unsigned shift = 39; shift > MM_PAGE_SHIFT; shift -= 9) {
        const u64 *entries = arch_phys_page_view(frame);
        u64 word = __atomic_load_n(&entries[(address >> shift) & SLOT_MASK], __ATOMIC_RELAXED);
        if (!word)
            return KERN_ENOENT;
        phys_addr_t child = word & FRAME_BITS;
        if ((word & ~(FRAME_BITS | ACCESSED)) != 3 || !owned_page(child) || child == frame)
            return KERN_EINVAL;
        frame = child;
    }
    u64 *entries = arch_phys_page_view(frame);
    *out = &entries[(address >> MM_PAGE_SHIFT) & SLOT_MASK];
    return KERN_OK;
}

static kern_err_t match_live_leaf(u64 word, phys_addr_t expected)
{
    if (!word)
        return expected ? KERN_ENOENT : KERN_OK;
    if ((word & ~(FRAME_BITS | LEAF_AD)) != LIVE_FLAGS || !owned_page(word & FRAME_BITS))
        return KERN_EINVAL;
    if ((word & FRAME_BITS) != expected)
        return KERN_EBUSY;
    return KERN_OK;
}

kern_err_t arch_kernel_live_leaf_update(virt_addr_t address, phys_addr_t expected_frame,
                                        phys_addr_t replacement_frame)
{
    if (!active.root_frame || (paging_read_flags() & FLAGS_IF))
        return KERN_EINVAL;
    u64 cr4 = paging_read_cr4();
    if (!(cr4 & CR4_PAE) || (cr4 & (CR4_PGE | CR4_PCIDE | CR4_LA57)) ||
        (paging_read_cr0() & (CR0_PG | CR0_WP)) != (CR0_PG | CR0_WP) ||
        !(paging_read_efer() & EFER_NXE) || paging_read_cr3() != active.root_frame)
        return KERN_EINVAL;
    if (!temporary_slot(address) || expected_frame == replacement_frame ||
        (expected_frame && !owned_page(expected_frame)) ||
        (replacement_frame && !owned_page(replacement_frame)))
        return KERN_EINVAL;

    u64 *entry;
    kern_err_t status = find_live_leaf(address, &entry);
    if (status != KERN_OK)
        return status;
    u64 observed = __atomic_load_n(entry, __ATOMIC_RELAXED);
    status = match_live_leaf(observed, expected_frame);
    if (status != KERN_OK)
        return status;

    /* Under exclusive software ownership only hardware can set A or D.
     * Each failed strong CAS must gain at least one of those two bits.
     */
    u64 replacement = replacement_frame ? replacement_frame | LIVE_FLAGS : 0;
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        u64 prior = observed;
#ifdef KERNUL_TEST_PAGING
        paging_before_leaf_cas(entry);
#endif
        if (__atomic_compare_exchange_n(entry, &observed, replacement, false,
                                        __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
            /* The locked update precedes local invalidation and caller reuse. */
            paging_invalidate_page(address);
            return KERN_OK;
        }
        if (!expected_frame || (observed & ~LEAF_AD) != (prior & ~LEAF_AD) ||
            (observed & prior) != prior)
            return KERN_EBUSY;
    }
    return KERN_EBUSY;
}
