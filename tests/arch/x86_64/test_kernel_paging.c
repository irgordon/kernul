/* Real activation, hierarchy and entry operations with hosted CPU and RAM. */
#include "kernel_paging.h"
#include "boot_console.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>

#define START UINT64_C(0x100000)
#define END (START + sizeof(frames))
#define WP (1ULL << 16)
#define PG (1ULL << 31)
#define PAE (1ULL << 5)
#define NX (1U << 20)
#define NXE (1ULL << 11)
#define IMAGE UINT64_C(0xffffffff80000000)

/* A sequential test owns the register file and synthetic stack of frames. */
static _Alignas(MM_PAGE_SIZE) u8 frames[16][MM_PAGE_SIZE];
static unsigned used, attempts, views, frees, capacity;
static unsigned queries, msr_reads, wp_writes, root_writes;
static u64 flags, cr0, cr3, cr4, efer;
static u32 max_leaf, features, width;
static bool ignore_wp, ignore_root;
static jmp_buf *halt_target;

static const struct arch_kernel_image_layout image = { .regions = {
    {IMAGE, 0x200000, 1, ARCH_LEAF_SUPERVISOR_RW_XD},
    {IMAGE + 0x1000, 0x201000, 1, ARCH_LEAF_SUPERVISOR_RX},
    {IMAGE + 0x2000, 0x202000, 1, ARCH_LEAF_SUPERVISOR_RO_XD},
    {IMAGE + 0x3000, 0x203000, 1, ARCH_LEAF_SUPERVISOR_RW_XD},
} };

const struct arch_kernel_image_layout *arch_kernel_image_layout(void) { return &image; }
virt_addr_t arch_kernel_direct_map_offset(void) { return UINT64_C(0xffff800000000000); }
u64 paging_read_flags(void) { return flags; }
u64 paging_read_cr0(void) { return cr0; }
u64 paging_read_cr3(void) { return cr3; }
u64 paging_read_cr4(void) { return cr4; }

void paging_cpuid(u32 leaf, u32 *eax, u32 *edx)
{
    const u32 order[] = {0x80000000u, 0x80000001u, 0x80000008u};
    assert(queries < 3 && leaf == order[queries]);
    *eax = queries == 0 ? max_leaf : width;
    *edx = queries == 1 ? features : 0;
    queries++;
}

u64 paging_read_efer(void)
{
    assert(queries == 3 && (features & NX));
    msr_reads++;
    return efer;
}

void paging_write_cr0(u64 value)
{
    assert(value == (cr0 | WP) && !root_writes);
    wp_writes++;
    if (!ignore_wp)
        cr0 = value;
}

void paging_write_cr3(u64 value)
{
    assert(value == START && (cr0 & WP) && !root_writes);
    assert(!arch_kernel_active_hierarchy());
    root_writes++;
    if (!ignore_root)
        cr3 = value;
}

kern_err_t arch_boot_console_write(const char *message)
{
    assert(message && *message);
    return KERN_OK;
}

KERN_NORETURN void arch_halt(void)
{
    if (!halt_target)
        abort();
    longjmp(*halt_target, 1);
}

phys_addr_t mm_phys_alloc(void)
{
    assert(msr_reads == 1 && !root_writes);
    attempts++;
    if (used == capacity)
        return 0;
    return START + used++ * MM_PAGE_SIZE;
}

void *arch_phys_page_view(phys_addr_t page)
{
    assert(page >= START && page < END && mm_is_page_aligned(page));
    views++;
    return frames[(page - START) / MM_PAGE_SIZE];
}

void mm_phys_free(phys_addr_t page)
{
    assert(!root_writes && used && page >= START && page < END);
    frees++;
    used--;
}

static void reset_fixture(void)
{
    assert(!used && !arch_kernel_active_hierarchy());
    attempts = views = frees = queries = msr_reads = wp_writes = root_writes = 0;
    capacity = 16;
    flags = 0;
    cr0 = PG | 1;
    cr3 = 0x300000;
    cr4 = PAE;
    max_leaf = 0x80000008u;
    features = NX;
    width = 40;
    efer = NXE;
    ignore_wp = false;
}

static void reject_cpu(void)
{
    assert(arch_kernel_paging_activate(START, END) == KERN_EINVAL);
    assert(!attempts && !views && !frees && !wp_writes && !root_writes);
    assert(!arch_kernel_active_hierarchy());
}

static void verify_cpu_gate(void)
{
    reset_fixture();
    flags = 1U << 9;
    reject_cpu();
    reset_fixture();
    cr0 = 1;
    reject_cpu();
    const u64 invalid[] = {0, PAE | (1U << 7), PAE | (1U << 12), PAE | (1U << 17)};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        reset_fixture();
        cr4 = invalid[i];
        reject_cpu();
    }
    reset_fixture();
    max_leaf--;
    reject_cpu();
    assert(queries == 1 && !msr_reads);
    reset_fixture();
    features = 0;
    reject_cpu();
    assert(queries == 2 && !msr_reads);
    reset_fixture();
    width = 39;
    reject_cpu();
    reset_fixture();
    width = 53;
    reject_cpu();
    reset_fixture();
    efer = 0;
    reject_cpu();
    assert(msr_reads == 1);
}

static void verify_pinned(void)
{
    const struct arch_kernel_hierarchy *active = arch_kernel_active_hierarchy();
    assert(active && active->root_frame == cr3 && active->table_frame_count == used);
    struct arch_kernel_hierarchy copy = *active;
    unsigned before = views;
    jmp_buf target;
    halt_target = &target;
    if (setjmp(target) == 0) {
        arch_kernel_hierarchy_destroy(&copy);
        abort();
    }
    halt_target = NULL;
    assert(views == before && !frees && used == active->table_frame_count);
}

int main(int argc, char **argv)
{
    (void)argv;
    verify_cpu_gate();
    reset_fixture();
    capacity = 3;
    assert(arch_kernel_paging_activate(START, END) == KERN_ENOMEM);
    assert(!used && frees == 3 && !wp_writes && !root_writes);
    reset_fixture();
    ignore_wp = true;
    assert(arch_kernel_paging_activate(START, END) == KERN_EIO);
    assert(!used && frees == attempts && wp_writes == 1 && !root_writes);

    /* Each process ends at a one-way transition or a terminal readback error. */
    reset_fixture();
    if (argc == 2) {
        ignore_root = true;
        jmp_buf target;
        halt_target = &target;
        if (setjmp(target) == 0) {
            (void)arch_kernel_paging_activate(START, END);
            abort();
        }
        assert(root_writes == 1 && used && !frees && !arch_kernel_active_hierarchy());
        return 0;
    }
    assert(arch_kernel_paging_activate(START, END) == KERN_OK);
    assert(root_writes == 1 && wp_writes == 1 && cr3 == START);
    assert(arch_kernel_paging_activate(START, END) == KERN_EBUSY);
    assert(root_writes == 1 && attempts == used);
    verify_pinned();
    return 0;
}
