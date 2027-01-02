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

#define TEMP (IMAGE + 4 * MM_PAGE_SIZE)
#define FRAME_A (END - 2 * MM_PAGE_SIZE)
#define FRAME_B (END - MM_PAGE_SIZE)
#define RW_XD UINT64_C(0x8000000000000003)

/* Sequential fixture injects hardware changes immediately before real CAS. */
static u64 *leaf;
static u64 expected_at_flush;
static unsigned invalidations, cas_calls, issued;
static enum { STABLE, GAIN_AD, LOSE_A, CHANGE_FRAME } interference;

void paging_before_leaf_cas(u64 *entry)
{
    assert(entry == leaf && cas_calls < 3);
    cas_calls++;
    if (interference == GAIN_AD && cas_calls <= 2)
        __atomic_fetch_or(entry, cas_calls == 1 ? 0x20 : 0x40, __ATOMIC_RELAXED);
    if (interference == LOSE_A)
        __atomic_fetch_and(entry, ~UINT64_C(0x20), __ATOMIC_RELAXED);
    if (interference == CHANGE_FRAME)
        __atomic_store_n(entry, FRAME_B | RW_XD, __ATOMIC_RELAXED);
}

void paging_invalidate_page(virt_addr_t address)
{
    assert(address == TEMP && cr3 == START && cas_calls > 0);
    assert(*leaf == expected_at_flush && used == issued && !frees);
    invalidations++;
}

static void check_update(virt_addr_t address, phys_addr_t old, phys_addr_t next,
                         kern_err_t status)
{
    u8 snapshot[sizeof(frames)];
    __builtin_memcpy(snapshot, frames, sizeof(frames));
    unsigned before = invalidations;
    cas_calls = 0;
    expected_at_flush = next ? next | RW_XD : 0;
    assert(arch_kernel_live_leaf_update(address, old, next) == status);
    assert(used == issued && !frees && root_writes == 1);
    assert(invalidations == before + (status == KERN_OK));
    if (status == KERN_OK) {
        assert(*leaf == expected_at_flush);
        size_t delta = (uptr)leaf - (uptr)frames;
        __builtin_memcpy(snapshot + delta, &expected_at_flush, sizeof(u64));
    }
    assert(__builtin_memcmp(frames, snapshot, sizeof(frames)) == 0);
}

static void verify_live_updates(void)
{
    /* Reserve two distinct caller frames beyond the seven table frames. */
    assert(START + used * MM_PAGE_SIZE <= FRAME_A);
    issued = used;
    u64 *path[3];
    phys_addr_t frame = cr3;
    for (unsigned i = 0; i < 3; ++i) {
        u64 *entries = arch_phys_page_view(frame);
        path[i] = &entries[(TEMP >> (39 - 9 * i)) & 511];
        *path[i] |= 0x20;
        frame = *path[i] & UINT64_C(0xfffffff000);
    }
    u64 *table = arch_phys_page_view(frame);
    leaf = &table[(TEMP >> 12) & 511];
    assert(*leaf == 0);
    unsigned before = views;
    flags = 1U << 9;
    check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
    flags = 0;
    cr3 += MM_PAGE_SIZE;
    check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
    cr3 = START;
    cr4 |= 1U << 7;
    check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
    cr4 = PAE;
    check_update(TEMP + 1, 0, FRAME_A, KERN_EINVAL);
    check_update(TEMP + MM_PAGE_SIZE, 0, FRAME_A, KERN_EINVAL);
    check_update(UINT64_C(0x0000800000000000), 0, FRAME_A, KERN_EINVAL);
    check_update(IMAGE, 0, FRAME_A, KERN_EINVAL);
    check_update(arch_kernel_direct_map_offset() + START, 0, FRAME_A, KERN_EINVAL);
    check_update(TEMP, 0, 0, KERN_EINVAL);
    check_update(TEMP, FRAME_A, FRAME_A, KERN_EINVAL);
    const phys_addr_t bad[] = {START - MM_PAGE_SIZE, END, FRAME_A + 1, 1ULL << 40};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        check_update(TEMP, bad[i], 0, KERN_EINVAL);
        check_update(TEMP, 0, bad[i], KERN_EINVAL);
    }
    assert(views == before);
    for (unsigned i = 0; i < 3; ++i) {
        u64 saved = *path[i];
        *path[i] = 0;
        check_update(TEMP, 0, FRAME_A, KERN_ENOENT);
        *path[i] = saved | 0x80;
        check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
        *path[i] = saved | 4;
        check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
        *path[i] = END | 3;
        check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
        *path[i] = saved;
    }
    check_update(TEMP, FRAME_A, 0, KERN_ENOENT);
    const u64 defects[] = {1, 2, 4, 8, 16, 128, 256, 512, 1ULL << 63};
    for (size_t i = 0; i < sizeof(defects) / sizeof(defects[0]); ++i) {
        *leaf = (FRAME_A | RW_XD) ^ defects[i];
        check_update(TEMP, FRAME_A, 0, KERN_EINVAL);
    }
    *leaf = 2;
    check_update(TEMP, 0, FRAME_A, KERN_EINVAL);
    *leaf = 0;
    for (unsigned ad = 0; ad <= 0x60; ad += 0x20) {
        check_update(TEMP, 0, FRAME_A, KERN_OK);
        check_update(TEMP, 0, FRAME_B, KERN_EBUSY);
        check_update(TEMP, FRAME_B, 0, KERN_EBUSY);
        *leaf |= ad;
        check_update(TEMP, FRAME_A, FRAME_B, KERN_OK);
        *leaf |= ad;
        check_update(TEMP, FRAME_B, 0, KERN_OK);
    }

    check_update(TEMP, 0, FRAME_A, KERN_OK);
    interference = GAIN_AD;
    check_update(TEMP, FRAME_A, FRAME_B, KERN_OK);
    assert(cas_calls == 3);
    check_update(TEMP, FRAME_B, 0, KERN_OK);
    assert(cas_calls == 3);
    unsigned prior = invalidations;
    *leaf = FRAME_A | RW_XD | 0x20;
    interference = LOSE_A;
    cas_calls = 0;
    assert(arch_kernel_live_leaf_update(TEMP, FRAME_A, 0) == KERN_EBUSY);
    assert(*leaf == (FRAME_A | RW_XD) && cas_calls == 1 && invalidations == prior);
    interference = CHANGE_FRAME;
    cas_calls = 0;
    assert(arch_kernel_live_leaf_update(TEMP, FRAME_A, 0) == KERN_EBUSY);
    assert(*leaf == (FRAME_B | RW_XD) && cas_calls == 1 && invalidations == prior);
    interference = STABLE;
    check_update(TEMP, FRAME_B, 0, KERN_OK);
}

int main(int argc, char **argv)
{
    (void)argv;
    assert(arch_kernel_live_leaf_update(TEMP, 0, FRAME_A) == KERN_EINVAL);
    assert(!invalidations && !views);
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
    verify_live_updates();
    return 0;
}
