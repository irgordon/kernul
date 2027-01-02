/* Acceptance-image-only PMM workload. One boot CPU owns the debugger record. */
#include <kernul/arch.h>
#include <kernul/mm.h>
#include <kernul/process.h>
#include <kernul/address_space.h>
#include <kernul/errors.h>
#include "boot_console.h"
#include "page_table.h"
#include "kernel_image.h"
#include "kernel_hierarchy.h"
#include "kernel_paging.h"
#include <cpuid.h>

void __real_mm_phys_init(phys_addr_t, phys_addr_t, phys_addr_t, phys_addr_t);

enum probe_stage { START, ALLOCATE, WRITE_READ, REUSE, RELEASE, FINAL_REUSE, PASSED, FAILED, OBJECT_REUSE, DETACHED_LEAF, KERNEL_HIERARCHY, ACTIVATING, LIVE_LEAF };
static volatile struct {
    enum probe_stage stage;
    enum probe_stage failure_stage;
    unsigned calls;
    phys_addr_t frames[4];
    uptr views[4];
    uptr offset;
    u8 patterns[8];
    u64 counts[9];
    uptr payloads[3];
    u64 final_object_count;
    u32 max_phys_bits;
    u64 efer;
    phys_addr_t leaf_table;
    phys_addr_t leaf_data;
    u64 leaf_word;
    u64 cr3_before;
    u64 cr3_after;
    u64 final_leaf_count;
    phys_addr_t directory_frame;
    u64 directory_word;
    phys_addr_t pdpt_frame;
    u64 pdpt_word;
    u64 baseline_table_count;
    phys_addr_t pml4_frame;
    u64 pml4_word;
    u64 before_frame_release;
    phys_addr_t rx_frame;
    phys_addr_t ro_frame;
    u64 rx_word;
    u64 ro_word;
    phys_addr_t owned_start;
    phys_addr_t owned_end;
    phys_addr_t hierarchy_root;
    u64 hierarchy_baseline;
    u64 hierarchy_count;
    u64 hierarchy_free;
    u64 direct_pages;
    u64 image_pages;
    u64 self_pages;
    u64 hierarchy_recovered;
    unsigned activation_calls;
    u64 initial_root;
    u64 active_root;
    u64 active_cr0;
    u64 active_cr4;
    u64 active_efer;
    u64 pre_free;
    u64 active_free;
    u64 active_tables;
    u64 active_image_pages;
    u64 active_direct_pages;
    phys_addr_t reused_page;
    virt_addr_t live_address;
    phys_addr_t frame_a;
    phys_addr_t frame_b;
    u64 initial_pte;
    u64 touched_a;
    u64 touched_b;
    u64 final_pte;
    u64 live_recovered;
    u8 replaced_first;
    u8 replaced_last;
} probe;

static void require(bool ok)
{
    if (!ok) {
        probe.failure_stage = probe.stage;
        probe.stage = FAILED;
        arch_halt();
    }
}

static volatile u8 *allocate_view(unsigned index)
{
    phys_addr_t page = mm_phys_alloc();
    probe.frames[index] = page;
    require(page != 0);
    volatile u8 *view = arch_phys_page_view(page);
    probe.views[index] = (uptr)view;
    return view;
}

static void verify_object_reuse(u64 baseline)
{
    u8 *proc = mm_object_alloc(sizeof(struct process));
    u8 *space = mm_object_alloc(sizeof(struct address_space));
    probe.payloads[0] = (uptr)proc;
    probe.payloads[1] = (uptr)space;
    require(proc && space && proc != space);
    volatile u8 *process_byte = proc;
    volatile u8 *space_byte = space;
    *process_byte = 41;
    *space_byte = 42;
    require(*process_byte == 41 && *space_byte == 42);
    mm_object_free(proc);
    u8 *reused = mm_object_alloc(sizeof(struct process));
    probe.payloads[2] = (uptr)reused;
    require(reused == proc);
    process_byte = reused;
    *process_byte = 43;
    require(*process_byte == 43 && *space_byte == 42);
    mm_object_free(reused);
    mm_object_free(space);
    probe.final_object_count = mm_phys_free_count();
    require(probe.final_object_count == baseline);
}

static u64 current_cr3(void)
{
    u64 root;
    __asm__ volatile("mov %%cr3, %0" : "=r"(root) : : "memory");
    return root;
}

/* Only the acceptance image requires initialized writable bytes. */
static volatile u64 image_data_fixture = UINT64_C(0x49544d47);

extern const u8 __kernel_start[];
extern const u8 __kernel_text_start[];
extern const u8 __kernel_rodata_start[];
extern const u8 __kernel_writable_start[];
extern const u8 __kernel_end[];

static void verify_image_layout(phys_addr_t start, phys_addr_t end)
{
    const u64 count = mm_phys_free_count();
    const u64 root = current_cr3();
    const uptr edges[] = {
        (uptr)__kernel_start, (uptr)__kernel_text_start, (uptr)__kernel_rodata_start,
        (uptr)__kernel_writable_start, (uptr)__kernel_end,
    };
    const arch_leaf_permission_t modes[] = {
        ARCH_LEAF_SUPERVISOR_RW_XD, ARCH_LEAF_SUPERVISOR_RX,
        ARCH_LEAF_SUPERVISOR_RO_XD, ARCH_LEAF_SUPERVISOR_RW_XD,
    };
    const struct arch_kernel_image_layout *layout = arch_kernel_image_layout();
    phys_addr_t next = start;
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        const struct arch_kernel_image_region *region = &layout->regions[i];
        require(region->virt_start == edges[i] && region->phys_start == next);
        require(mm_is_page_aligned(edges[i] | next) && region->permission == modes[i]);
        require(edges[i + 1] > edges[i] && next < end);
        require(region->page_count == (edges[i + 1] - edges[i]) / MM_PAGE_SIZE);
        require(region->page_count <= (end - next) / MM_PAGE_SIZE);
        next += region->page_count * MM_PAGE_SIZE;
    }
    require(next == end && mm_is_page_aligned((uptr)__kernel_end));
    require((uptr)&image_data_fixture >= (uptr)__kernel_writable_start &&
            (uptr)&image_data_fixture <= (uptr)__kernel_end - sizeof(image_data_fixture));
    require(image_data_fixture == UINT64_C(0x49544d47));
    require(current_cr3() == root && mm_phys_free_count() == count);
}

static void verify_detached_tables(void)
{
    const u64 baseline = mm_phys_free_count();
    probe.baseline_table_count = baseline;
    probe.cr3_before = current_cr3();
    unsigned eax, ebx, ecx, edx;
    require(__get_cpuid_count(0x80000001u, 0, &eax, &ebx, &ecx, &edx));
    require(edx & (1u << 20));
    require(__get_cpuid_count(0x80000008u, 0, &eax, &ebx, &ecx, &edx));
    probe.max_phys_bits = eax & 0xffu;
    /* IA32_EFER.NXE is bit 11. */
    __asm__ volatile("rdmsr" : "=a"(eax), "=d"(edx) : "c"(0xc0000080u));
    probe.efer = ((u64)edx << 32) | eax;
    require(probe.max_phys_bits >= ARCH_SUPPORTED_PHYS_BITS && probe.max_phys_bits <= 52);
    require(probe.efer & (1u << 11));

    probe.pml4_frame = mm_phys_alloc();
    probe.pdpt_frame = mm_phys_alloc();
    probe.directory_frame = mm_phys_alloc();
    probe.leaf_table = mm_phys_alloc();
    probe.leaf_data = mm_phys_alloc();
    require(probe.leaf_table && probe.leaf_data && probe.leaf_table != probe.leaf_data);
    require(probe.directory_frame && probe.directory_frame != probe.leaf_table &&
            probe.directory_frame != probe.leaf_data);
    require(probe.pdpt_frame && probe.pdpt_frame != probe.directory_frame &&
            probe.pdpt_frame != probe.leaf_table && probe.pdpt_frame != probe.leaf_data);
    require(probe.pml4_frame && probe.pml4_frame != probe.pdpt_frame &&
            probe.pml4_frame != probe.directory_frame && probe.pml4_frame != probe.leaf_table &&
            probe.pml4_frame != probe.leaf_data);
    probe.rx_frame = mm_phys_alloc();
    probe.ro_frame = mm_phys_alloc();
    require(probe.rx_frame && probe.ro_frame && probe.rx_frame != probe.ro_frame);
    const phys_addr_t existing[] = {probe.pml4_frame, probe.pdpt_frame, probe.directory_frame,
                                    probe.leaf_table, probe.leaf_data};
    for (size_t i = 0; i < sizeof(existing) / sizeof(existing[0]); ++i)
        require(existing[i] != probe.rx_frame && existing[i] != probe.ro_frame);
    volatile u64 *rx_data = arch_phys_page_view(probe.rx_frame);
    volatile u64 *ro_data = arch_phys_page_view(probe.ro_frame);
    volatile u64 *pml4 = arch_phys_page_view(probe.pml4_frame);
    volatile u64 *pdpt = arch_phys_page_view(probe.pdpt_frame);
    volatile u64 *directory = arch_phys_page_view(probe.directory_frame);
    volatile u64 *table = arch_phys_page_view(probe.leaf_table);
    volatile u64 *data = arch_phys_page_view(probe.leaf_data);
    const u64 pattern = UINT64_C(0x123456789abcdef0);
    for (size_t i = 0; i < ARCH_PML4_ENTRY_COUNT; i++)
        pml4[i] = 0;
    for (size_t i = 0; i < ARCH_PDPT_ENTRY_COUNT; i++)
        pdpt[i] = 0;
    for (size_t i = 0; i < ARCH_PAGE_DIRECTORY_ENTRY_COUNT; i++)
        directory[i] = 0;
    for (size_t i = 0; i < ARCH_LEAF_ENTRY_COUNT; i++)
        table[i] = 0;
    /* These writes use the boot direct map. The new leaves remain detached. */
    *rx_data = 11;
    *ro_data = 22;
    *data = pattern;
    const size_t rx_slot = 0;
    const size_t ro_slot = 1;
    require(arch_page_table_install_leaf_with_permissions(
        probe.leaf_table, rx_slot, probe.rx_frame, ARCH_LEAF_SUPERVISOR_RX) == KERN_OK);
    require(arch_page_table_install_leaf_with_permissions(
        probe.leaf_table, ro_slot, probe.ro_frame, ARCH_LEAF_SUPERVISOR_RO_XD) == KERN_OK);
    size_t slot = ARCH_LEAF_ENTRY_COUNT - 1;
    require(arch_page_table_install_leaf_with_permissions(
        probe.leaf_table, slot, probe.leaf_data, ARCH_LEAF_SUPERVISOR_RW_XD) == KERN_OK);
    size_t parent_slot = ARCH_PAGE_DIRECTORY_ENTRY_COUNT - 1;
    require(arch_page_directory_install_table(probe.directory_frame, parent_slot,
                                              probe.leaf_table) == KERN_OK);
    size_t pdpt_slot = ARCH_PDPT_ENTRY_COUNT - 1;
    require(arch_pdpt_install_directory(probe.pdpt_frame, pdpt_slot,
                                        probe.directory_frame) == KERN_OK);
    size_t pml4_slot = ARCH_PML4_ENTRY_COUNT - 1;
    require(arch_pml4_install_pdpt(probe.pml4_frame, pml4_slot, probe.pdpt_frame) == KERN_OK);
    for (size_t i = 0; i < pml4_slot; i++)
        require(pml4[i] == 0);
    probe.pml4_word = pml4[pml4_slot];
    require(probe.pml4_word == (probe.pdpt_frame | UINT64_C(0x3)));
    for (size_t i = 0; i < pdpt_slot; i++)
        require(pdpt[i] == 0);
    probe.pdpt_word = pdpt[pdpt_slot];
    require(probe.pdpt_word == (probe.directory_frame | UINT64_C(0x3)));
    for (size_t i = 0; i < parent_slot; i++)
        require(directory[i] == 0);
    probe.directory_word = directory[parent_slot];
    require(probe.directory_word == (probe.leaf_table | UINT64_C(0x3)));
    probe.rx_word = table[rx_slot];
    probe.ro_word = table[ro_slot];
    require(probe.rx_word == (probe.rx_frame | UINT64_C(0x1)));
    require(probe.ro_word == (probe.ro_frame | UINT64_C(0x8000000000000001)));
    for (size_t i = ro_slot + 1; i < slot; i++)
        require(table[i] == 0);
    probe.leaf_word = table[slot];
    require(probe.leaf_word == (probe.leaf_data | UINT64_C(0x8000000000000003)));
    probe.cr3_after = current_cr3();
    require(*data == pattern && probe.cr3_before == probe.cr3_after);
    require(arch_pml4_clear_pdpt(probe.pml4_frame, pml4_slot, probe.pdpt_frame) == KERN_OK);
    for (size_t i = 0; i < ARCH_PML4_ENTRY_COUNT; i++)
        require(pml4[i] == 0);
    require(pdpt[pdpt_slot] == probe.pdpt_word && directory[parent_slot] == probe.directory_word &&
            table[slot] == probe.leaf_word);
    require(*data == pattern && current_cr3() == probe.cr3_before);
    require(arch_pdpt_clear_directory(probe.pdpt_frame, pdpt_slot, probe.directory_frame) == KERN_OK);
    for (size_t i = 0; i < ARCH_PDPT_ENTRY_COUNT; i++)
        require(pdpt[i] == 0);
    for (size_t i = 0; i < ARCH_PML4_ENTRY_COUNT; i++)
        require(pml4[i] == 0);
    require(directory[parent_slot] == probe.directory_word && table[slot] == probe.leaf_word);
    require(*data == pattern && current_cr3() == probe.cr3_before);
    require(arch_page_directory_clear_table(probe.directory_frame, parent_slot,
                                           probe.leaf_table) == KERN_OK);
    for (size_t i = 0; i < ARCH_PAGE_DIRECTORY_ENTRY_COUNT; i++)
        require(directory[i] == 0);
    for (size_t i = 0; i < ARCH_PDPT_ENTRY_COUNT; i++)
        require(pdpt[i] == 0);
    for (size_t i = 0; i < ARCH_PML4_ENTRY_COUNT; i++)
        require(pml4[i] == 0);
    require(table[slot] == probe.leaf_word && *data == pattern && current_cr3() == probe.cr3_before);
    require(arch_page_table_clear_leaf_with_permissions(
        probe.leaf_table, ro_slot, probe.ro_frame, ARCH_LEAF_SUPERVISOR_RX) == KERN_EINVAL);
    require(table[rx_slot] == probe.rx_word && table[ro_slot] == probe.ro_word &&
            table[slot] == probe.leaf_word);
    require(arch_page_table_clear_leaf_with_permissions(
        probe.leaf_table, rx_slot, probe.rx_frame, ARCH_LEAF_SUPERVISOR_RX) == KERN_OK);
    require(arch_page_table_clear_leaf_with_permissions(
        probe.leaf_table, ro_slot, probe.ro_frame, ARCH_LEAF_SUPERVISOR_RO_XD) == KERN_OK);
    require(arch_page_table_clear_leaf_with_permissions(
        probe.leaf_table, slot, probe.leaf_data, ARCH_LEAF_SUPERVISOR_RW_XD) == KERN_OK);
    for (size_t i = 0; i < ARCH_LEAF_ENTRY_COUNT; i++)
        require(table[i] == 0);
    for (size_t i = 0; i < ARCH_PAGE_DIRECTORY_ENTRY_COUNT; i++)
        require(directory[i] == 0);
    for (size_t i = 0; i < ARCH_PDPT_ENTRY_COUNT; i++)
        require(pdpt[i] == 0);
    for (size_t i = 0; i < ARCH_PML4_ENTRY_COUNT; i++)
        require(pml4[i] == 0);
    require(*data == pattern && current_cr3() == probe.cr3_before);
    require(*rx_data == 11 && *ro_data == 22);
    probe.before_frame_release = mm_phys_free_count();
    require(baseline >= 7 && probe.before_frame_release == baseline - 7);
    mm_phys_free(probe.pml4_frame);
    mm_phys_free(probe.pdpt_frame);
    mm_phys_free(probe.directory_frame);
    mm_phys_free(probe.leaf_table);
    mm_phys_free(probe.leaf_data);
    mm_phys_free(probe.rx_frame);
    mm_phys_free(probe.ro_frame);
    probe.final_leaf_count = mm_phys_free_count();
    require(probe.final_leaf_count == baseline);
}

/* Independent inspection of every reachable word, including empty slots. */
struct walk_counts {
    u64 tables;
    u64 image_pages;
    u64 direct_pages;
    u64 self_pages;
};

/* Only active translations may acquire A; only writable leaves may acquire D. */
#define WALK_ACCESSED UINT64_C(0x20)
#define WALK_DIRTY UINT64_C(0x40)

static void check_image_leaf(u64 address, u64 word, bool active)
{
    const struct arch_kernel_image_layout *image = arch_kernel_image_layout();
    const u64 flags[] = {
        UINT64_C(0x8000000000000003), 1, UINT64_C(0x8000000000000001),
        UINT64_C(0x8000000000000003)
    };
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        const struct arch_kernel_image_region *region = &image->regions[i];
        if (address < region->virt_start)
            continue;
        u64 delta = address - region->virt_start;
        if (delta / MM_PAGE_SIZE < region->page_count) {
            if (active && region->permission == ARCH_LEAF_SUPERVISOR_RW_XD)
                word &= ~WALK_DIRTY;
            require(word == ((region->phys_start + delta) | flags[i]));
            return;
        }
    }
    require(false);
}

static void walk_hierarchy(phys_addr_t frame, unsigned shift, u64 prefix,
                           struct walk_counts *counts, bool active)
{
    require(frame >= probe.owned_start && frame < probe.owned_end);
    const volatile u64 *entries = arch_phys_page_view(frame);
    counts->tables++;
    for (u64 slot = 0; slot < 512; ++slot) {
        u64 word = entries[slot];
        if (!word)
            continue;
        if (active)
            word &= ~WALK_ACCESSED;
        if (shift == 39)
            require(slot >= 256);
        u64 address = prefix | (slot << shift);
        if (shift > 12) {
            require((word & ~UINT64_C(0xfffffff000)) == 3);
            walk_hierarchy(word - 3, shift - 9, address, counts, active);
        } else if (address >= probe.offset + probe.owned_start &&
                   address < probe.offset + probe.owned_end) {
            u64 phys = address - probe.offset;
            if (active)
                word &= ~WALK_DIRTY;
            require(word == (phys | UINT64_C(0x8000000000000003)));
            counts->direct_pages++;
            if (phys == frame)
                counts->self_pages++;
        } else {
            check_image_leaf(address, word, active);
            counts->image_pages++;
        }
    }
}

static void verify_kernel_hierarchy(phys_addr_t start, phys_addr_t end,
                                    phys_addr_t image_start, phys_addr_t image_end)
{
    const struct arch_kernel_image_layout *image = arch_kernel_image_layout();
    struct arch_kernel_hierarchy tree = {0};
    struct walk_counts counts = {0};
    u64 root = current_cr3();
    probe.owned_start = start ? start : MM_PAGE_SIZE;
    probe.owned_end = end;
    probe.hierarchy_baseline = mm_phys_free_count();
    require((end - probe.owned_start) / MM_PAGE_SIZE == probe.hierarchy_baseline);
    require(arch_kernel_direct_map_offset() == probe.offset);

    /* Keep one caller-owned page live through construction and destruction. */
    phys_addr_t held = mm_phys_alloc();
    require(held != 0);
    volatile u64 *data = arch_phys_page_view(held);
    const u64 pattern = UINT64_C(0x572ac130b984de6f);
    *data = pattern;
    require(arch_kernel_hierarchy_build(image, probe.owned_start, end,
                                        probe.offset, &tree) == KERN_OK);
    probe.hierarchy_root = tree.root_frame;
    probe.hierarchy_count = tree.table_frame_count;
    probe.hierarchy_free = mm_phys_free_count();
    require(probe.hierarchy_free + tree.table_frame_count + 1 == probe.hierarchy_baseline);
    walk_hierarchy(tree.root_frame, 39, UINT64_C(0xffff000000000000), &counts, false);
    probe.direct_pages = counts.direct_pages;
    probe.image_pages = counts.image_pages;
    probe.self_pages = counts.self_pages;
    require(counts.tables == tree.table_frame_count);
    require(counts.direct_pages == probe.hierarchy_baseline);
    require(counts.image_pages == (image_end - image_start) / MM_PAGE_SIZE);
    require(current_cr3() == root && *data == pattern);
    arch_kernel_hierarchy_destroy(&tree);
    require(!tree.root_frame && !tree.table_frame_count);
    require(mm_phys_free_count() + 1 == probe.hierarchy_baseline);
    require(current_cr3() == root && *data == pattern);
    mm_phys_free(held);
    probe.hierarchy_recovered = mm_phys_free_count();
    require(probe.hierarchy_recovered == probe.hierarchy_baseline);
    verify_image_layout(image_start, image_end);
}

void __wrap_mm_phys_init(phys_addr_t start, phys_addr_t end,
                         phys_addr_t reserved_start, phys_addr_t reserved_end)
{
    probe.calls++;
    require(probe.calls == 1);
    __real_mm_phys_init(start, end, reserved_start, reserved_end);
    verify_image_layout(reserved_start, reserved_end);
    probe.stage = ALLOCATE;
    u64 initial = mm_phys_free_count();
    probe.counts[0] = initial;
    require(initial >= 2);
    volatile u8 *a = allocate_view(0);
    probe.offset = (uptr)a - probe.frames[0];
    probe.counts[1] = mm_phys_free_count();
    volatile u8 *b = allocate_view(1);
    probe.counts[2] = mm_phys_free_count();
    require(probe.frames[0] != probe.frames[1] && probe.counts[1] == initial - 1 &&
            probe.counts[2] == initial - 2);
    probe.stage = WRITE_READ;
    a[0] = 11;
    a[MM_PAGE_SIZE - 1] = 12;
    b[0] = 21;
    b[MM_PAGE_SIZE - 1] = 22;
    probe.patterns[0] = a[0];
    probe.patterns[1] = a[MM_PAGE_SIZE - 1];
    probe.patterns[2] = b[0];
    probe.patterns[3] = b[MM_PAGE_SIZE - 1];
    require(probe.patterns[0] == 11 && probe.patterns[1] == 12 &&
            probe.patterns[2] == 21 && probe.patterns[3] == 22);
    probe.stage = REUSE;
    mm_phys_free(probe.frames[0]);
    probe.counts[3] = mm_phys_free_count();
    a = allocate_view(2);
    probe.counts[4] = mm_phys_free_count();
    require(probe.frames[2] == probe.frames[0] && probe.counts[3] == initial - 1 &&
            probe.counts[4] == initial - 2);
    a[0] = 31;
    a[MM_PAGE_SIZE - 1] = 32;
    probe.patterns[4] = a[0];
    probe.patterns[5] = a[MM_PAGE_SIZE - 1];
    probe.patterns[6] = b[0];
    probe.patterns[7] = b[MM_PAGE_SIZE - 1];
    require(probe.patterns[4] == 31 && probe.patterns[5] == 32 &&
            probe.patterns[6] == 21 && probe.patterns[7] == 22);
    probe.stage = RELEASE;
    mm_phys_free(probe.frames[2]);
    probe.counts[5] = mm_phys_free_count();
    mm_phys_free(probe.frames[1]);
    probe.counts[6] = mm_phys_free_count();
    require(probe.counts[5] == initial - 1 && probe.counts[6] == initial);
    probe.stage = FINAL_REUSE;
    allocate_view(3);
    probe.counts[7] = mm_phys_free_count();
    require(probe.frames[3] == probe.frames[1] && probe.counts[7] == initial - 1);
    mm_phys_free(probe.frames[3]);
    probe.counts[8] = mm_phys_free_count();
    require(probe.counts[8] == initial);
    probe.stage = OBJECT_REUSE;
    verify_object_reuse(initial);
    probe.stage = DETACHED_LEAF;
    verify_detached_tables();
    probe.stage = KERNEL_HIERARCHY;
    verify_kernel_hierarchy(start, end, reserved_start, reserved_end);
    require(arch_boot_console_write("kernul: detached kernel hierarchy passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: kernel image layout passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached leaf permissions passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached leaf clear passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached directory clear passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached PDPT clear passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached PML4 clear passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached PML4 passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached PDPT passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached directory passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: detached leaf passed\r\n") == KERN_OK);
    require(arch_boot_console_write("kernul: PMM frame reuse passed\r\n") == KERN_OK);
    probe.stage = ACTIVATING;
}

kern_err_t __real_arch_kernel_paging_activate(phys_addr_t start, phys_addr_t end);

/* Read the live descriptor tables through their canonical image addresses. */
static void verify_descriptors(void)
{
    struct descriptor {
        u16 limit;
        uptr base;
    } KERN_PACKED gdtr, idtr;
    __asm__ volatile("sgdt %0" : "=m"(gdtr));
    __asm__ volatile("sidt %0" : "=m"(idtr));
    const volatile u8 *gdt = (const volatile u8 *)gdtr.base;
    const volatile u8 *idt = (const volatile u8 *)idtr.base;
    require(gdtr.limit >= 55 && gdt[45] == 0x9b && gdt[53] == 0x93);
    require(idtr.limit == MM_PAGE_SIZE - 1 && idt[5] == 0x8e && idt[255 * 16 + 5] == 0x8e);
}

static void verify_active_reuse(void)
{
    phys_addr_t page = mm_phys_alloc();
    require(page != 0);
    volatile u64 *view = arch_phys_page_view(page);
    *view = UINT64_C(0xaabbccdd);
    require(*view == UINT64_C(0xaabbccdd));
    mm_phys_free(page);
    probe.reused_page = mm_phys_alloc();
    require(probe.reused_page == page);
    view = arch_phys_page_view(probe.reused_page);
    *view = UINT64_C(0x11223344);
    require(*view == UINT64_C(0x11223344));
    mm_phys_free(probe.reused_page);
    require(mm_phys_free_count() == probe.active_free);
}

/* Independently inspect the active slot through the direct map. */
static const volatile u64 *temporary_pte(virt_addr_t address)
{
    phys_addr_t frame = current_cr3();
    for (unsigned shift = 39; shift > 12; shift -= 9) {
        const volatile u64 *level = arch_phys_page_view(frame);
        u64 word = level[(address >> shift) & 511];
        require((word & ~UINT64_C(0xfffffff020)) == 3);
        frame = word & UINT64_C(0xfffffff000);
        require(frame >= probe.owned_start && frame < probe.owned_end);
    }
    const volatile u64 *entries = arch_phys_page_view(frame);
    return &entries[(address >> 12) & 511];
}

static void verify_live_leaf(void)
{
    const u64 baseline = mm_phys_free_count();
    const struct arch_kernel_image_region *last =
        &arch_kernel_image_layout()->regions[ARCH_KERNEL_IMAGE_REGION_COUNT - 1];
    virt_addr_t address = last->virt_start + last->page_count * MM_PAGE_SIZE;
    require(address == (uptr)__kernel_end);
    probe.live_address = address;
    const volatile u64 *pte = temporary_pte(address);
    probe.initial_pte = *pte;
    require(probe.initial_pte == 0);

    phys_addr_t a = mm_phys_alloc();
    phys_addr_t b = mm_phys_alloc();
    require(a && b && a != b);
    probe.frame_a = a;
    probe.frame_b = b;
    volatile u8 *first = arch_phys_page_view(a);
    volatile u8 *second = arch_phys_page_view(b);
    volatile u8 *alias = (volatile u8 *)address;
    const size_t tail = MM_PAGE_SIZE - 1;
    first[0] = 11;
    first[tail] = 12;
    second[0] = 21;
    second[tail] = 22;

    require(arch_kernel_live_leaf_update(address, 0, a) == KERN_OK);
    require(alias[0] == 11 && alias[tail] == 12);
    alias[0] = 31;
    alias[tail] = 32;
    require(first[0] == 31 && first[tail] == 32 && second[0] == 21 && second[tail] == 22);
    probe.touched_a = *pte;
    require(probe.touched_a == (a | UINT64_C(0x8000000000000063)));
    require(arch_kernel_live_leaf_update(address, b, a) == KERN_EBUSY);
    require(*pte == probe.touched_a);

    /* First loads after replacement must see B even though A was just used. */
    require(arch_kernel_live_leaf_update(address, a, b) == KERN_OK);
    probe.replaced_first = alias[0];
    probe.replaced_last = alias[tail];
    require(probe.replaced_first == 21 && probe.replaced_last == 22);
    alias[0] = 41;
    alias[tail] = 42;
    require(second[0] == 41 && second[tail] == 42 && first[0] == 31 && first[tail] == 32);
    probe.touched_b = *pte;
    require(probe.touched_b == (b | UINT64_C(0x8000000000000063)));
    require(arch_kernel_live_leaf_update(address, b, 0) == KERN_OK);
    require(*pte == 0);
    require(arch_kernel_live_leaf_update(address, 0, a) == KERN_OK);
    require(alias[0] == 31 && alias[tail] == 32);
    require(arch_kernel_live_leaf_update(address, a, 0) == KERN_OK);
    probe.final_pte = *pte;
    require(probe.final_pte == 0 && mm_phys_free_count() + 2 == baseline);
    mm_phys_free(a);
    mm_phys_free(b);
    probe.live_recovered = mm_phys_free_count();
    require(probe.live_recovered == baseline && current_cr3() == probe.active_root);
    require(arch_kernel_active_hierarchy()->table_frame_count == probe.active_tables);
}

kern_err_t __wrap_arch_kernel_paging_activate(phys_addr_t start, phys_addr_t end)
{
    probe.activation_calls++;
    require(probe.activation_calls == 1 && probe.stage == ACTIVATING);
    require(start == probe.owned_start && end == probe.owned_end);
    probe.initial_root = current_cr3();
    probe.pre_free = mm_phys_free_count();
    volatile u64 stack_cookie = UINT64_C(0x4b45524e554c);
    kern_err_t status = __real_arch_kernel_paging_activate(start, end);
    if (status != KERN_OK)
        return status;

    require(stack_cookie == UINT64_C(0x4b45524e554c));
    const struct arch_kernel_hierarchy *tree = arch_kernel_active_hierarchy();
    probe.active_root = current_cr3();
    require(tree && probe.active_root == tree->root_frame && probe.active_root != probe.initial_root);
    __asm__ volatile("mov %%cr0, %0" : "=r"(probe.active_cr0));
    __asm__ volatile("mov %%cr4, %0" : "=r"(probe.active_cr4));
    u32 low, high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(0xc0000080u));
    probe.active_efer = ((u64)high << 32) | low;
    require((probe.active_cr0 & (1ULL << 16)) && (probe.active_efer & (1ULL << 11)));
    probe.active_free = mm_phys_free_count();
    require(probe.active_free + tree->table_frame_count == probe.pre_free);
    verify_descriptors();
    verify_active_reuse();

    struct walk_counts counts = {0};
    walk_hierarchy(tree->root_frame, 39, UINT64_C(0xffff000000000000), &counts, true);
    probe.active_tables = counts.tables;
    probe.active_image_pages = counts.image_pages;
    probe.active_direct_pages = counts.direct_pages;
    require(counts.tables == tree->table_frame_count && counts.image_pages == probe.image_pages);
    require(counts.direct_pages == probe.direct_pages && current_cr3() == probe.active_root);
    require(arch_boot_console_write("kernul: active hierarchy verified\r\n") == KERN_OK);
    probe.stage = LIVE_LEAF;
    verify_live_leaf();
    require(arch_boot_console_write("kernul: live leaf mapping passed\r\n") == KERN_OK);
    probe.stage = PASSED;
    return KERN_OK;
}
