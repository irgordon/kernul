/* Build a private tree under the bootloader's mappings. Only nonleaf links
 * convey table ownership. Direct-map leaves may name those same frames.
 */
#include "kernel_hierarchy.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>

#define HIGH_HALF UINT64_C(0xffff800000000000)
#define IMAGE_BASE_MIN UINT64_C(0xffffffff80000000)
#define PHYS_LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)
#define FRAME_MASK ((PHYS_LIMIT - 1) & MM_PAGE_MASK)
#define SLOT_MASK UINT64_C(0x1ff)
#define INDEX_BITS 9u

enum level_shift { PT = 12, PD = 21, PDPT = 30, PML4 = 39 };

static bool valid_geometry(const struct arch_kernel_image_layout *image,
                           phys_addr_t start, phys_addr_t end, virt_addr_t offset)
{
    if (!image || !start || start >= end || end > PHYS_LIMIT ||
        offset < HIGH_HALF || end > UINT64_MAX - offset ||
        !mm_is_page_aligned(start | end | offset))
        return false;

    const struct arch_kernel_image_region *first = image->regions;
    virt_addr_t virt = first->virt_start;
    phys_addr_t phys = first->phys_start;
    if (virt < IMAGE_BASE_MIN || !phys || phys >= PHYS_LIMIT || !mm_is_page_aligned(virt | phys))
        return false;

    const arch_leaf_permission_t modes[] = {
        ARCH_LEAF_SUPERVISOR_RW_XD, ARCH_LEAF_SUPERVISOR_RX,
        ARCH_LEAF_SUPERVISOR_RO_XD, ARCH_LEAF_SUPERVISOR_RW_XD,
    };
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        const struct arch_kernel_image_region *region = &image->regions[i];
        if (region->virt_start != virt || region->phys_start != phys ||
            region->permission != modes[i] || !region->page_count ||
            region->page_count > (PHYS_LIMIT - phys) / MM_PAGE_SIZE ||
            region->page_count > (UINT64_MAX - virt) / MM_PAGE_SIZE)
            return false;
        phys += region->page_count * MM_PAGE_SIZE;
        virt += region->page_count * MM_PAGE_SIZE;
    }
    if (start < phys && first->phys_start < end)
        return false;
    return offset + end <= first->virt_start || offset + start >= virt;
}

static phys_addr_t allocate_table(void)
{
    phys_addr_t frame = mm_phys_alloc();
    if (frame) {
        u64 *entries = arch_phys_page_view(frame);
        for (size_t i = 0; i < ARCH_LEAF_ENTRY_COUNT; ++i)
            entries[i] = 0;
    }
    return frame;
}

static kern_err_t link_child(unsigned shift, phys_addr_t parent, size_t slot, phys_addr_t child)
{
    if (shift == PML4)
        return arch_pml4_install_pdpt(parent, slot, child);
    if (shift == PDPT)
        return arch_pdpt_install_directory(parent, slot, child);
    return arch_page_directory_install_table(parent, slot, child);
}

static kern_err_t map_page(struct arch_kernel_hierarchy *tree, virt_addr_t virt,
                           phys_addr_t phys, arch_leaf_permission_t mode)
{
    phys_addr_t parent = tree->root_frame;
    for (unsigned shift = PML4; shift > PT; shift -= INDEX_BITS) {
        size_t slot = (virt >> shift) & SLOT_MASK;
        const u64 *entries = arch_phys_page_view(parent);
        phys_addr_t child = entries[slot] & FRAME_MASK;
        if (!child) {
            child = allocate_table();
            if (!child)
                return KERN_ENOMEM;
            kern_err_t status = link_child(shift, parent, slot, child);
            if (status != KERN_OK) {
                mm_phys_free(child);
                return status;
            }
            tree->table_frame_count++;
        }
        parent = child;
    }

    size_t slot = (virt >> PT) & SLOT_MASK;
    /* Image frames are disjoint from the PMM. Only the direct map can
     * reach its own terminal table, including at a shifted slot.
     */
    if (parent == phys && mode == ARCH_LEAF_SUPERVISOR_RW_XD)
        return arch_direct_map_install_self(parent, slot);
    return arch_page_table_install_leaf_with_permissions(parent, slot, phys, mode);
}

static kern_err_t populate(struct arch_kernel_hierarchy *tree,
                           const struct arch_kernel_image_layout *image,
                           phys_addr_t start, phys_addr_t end, virt_addr_t offset)
{
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        const struct arch_kernel_image_region *region = &image->regions[i];
        for (u64 page = 0; page < region->page_count; ++page) {
            u64 delta = page * MM_PAGE_SIZE;
            kern_err_t status = map_page(tree, region->virt_start + delta,
                                         region->phys_start + delta, region->permission);
            if (status != KERN_OK)
                return status;
        }
    }
    for (phys_addr_t frame = start; frame < end; frame += MM_PAGE_SIZE) {
        kern_err_t status = map_page(tree, offset + frame, frame, ARCH_LEAF_SUPERVISOR_RW_XD);
        if (status != KERN_OK)
            return status;
    }
    return KERN_OK;
}

kern_err_t arch_kernel_hierarchy_build(const struct arch_kernel_image_layout *image,
                                       phys_addr_t owned_start, phys_addr_t owned_end,
                                       virt_addr_t direct_map_offset,
                                       struct arch_kernel_hierarchy *out)
{
    if (!out || out->root_frame || out->table_frame_count ||
        !valid_geometry(image, owned_start, owned_end, direct_map_offset))
        return KERN_EINVAL;

    struct arch_kernel_hierarchy tree = { .root_frame = allocate_table(), .table_frame_count = 1 };
    if (!tree.root_frame)
        return KERN_ENOMEM;
    kern_err_t status = populate(&tree, image, owned_start, owned_end, direct_map_offset);
    if (status != KERN_OK) {
        arch_kernel_hierarchy_destroy(&tree);
        return status;
    }
    *out = tree;
    return KERN_OK;
}

static kern_err_t clear_leaf(phys_addr_t table, size_t slot, u64 word)
{
    phys_addr_t frame = word & FRAME_MASK;
    if (frame == table)
        return arch_direct_map_clear_self(table, slot);

    arch_leaf_permission_t mode;
    switch (word & ~FRAME_MASK) {
    case UINT64_C(1):
        mode = ARCH_LEAF_SUPERVISOR_RX;
        break;
    case UINT64_C(0x8000000000000001):
        mode = ARCH_LEAF_SUPERVISOR_RO_XD;
        break;
    case UINT64_C(0x8000000000000003):
        mode = ARCH_LEAF_SUPERVISOR_RW_XD;
        break;
    default:
        return KERN_EINVAL;
    }
    return arch_page_table_clear_leaf_with_permissions(table, slot, frame, mode);
}

static kern_err_t unlink_child(unsigned shift, phys_addr_t parent, size_t slot, phys_addr_t child)
{
    if (shift == PML4)
        return arch_pml4_clear_pdpt(parent, slot, child);
    if (shift == PDPT)
        return arch_pdpt_clear_directory(parent, slot, child);
    return arch_page_directory_clear_table(parent, slot, child);
}

enum teardown_pass { CLEAR_LEAVES, RELEASE_TABLES };

/* At most four stack frames. No table is shared. The first pass removes
 * every direct-map alias before the second pass returns any frame.
 */
static u64 teardown(phys_addr_t parent, unsigned shift, enum teardown_pass pass)
{
    const u64 *entries = arch_phys_page_view(parent);
    u64 released = 0;
    for (size_t slot = 0; slot < ARCH_LEAF_ENTRY_COUNT; ++slot) {
        u64 word = entries[slot];
        if (!word)
            continue;
        if (shift == PT) {
            if (pass != CLEAR_LEAVES || clear_leaf(parent, slot, word) != KERN_OK)
                arch_halt();
            continue;
        }

        phys_addr_t child = word & FRAME_MASK;
        if (!child || word != (child | UINT64_C(3)))
            arch_halt();
        released += teardown(child, shift - INDEX_BITS, pass);
        if (pass == RELEASE_TABLES) {
            if (unlink_child(shift, parent, slot, child) != KERN_OK)
                arch_halt();
            mm_phys_free(child);
            released++;
        }
    }
    return released;
}

/* Set once by the exclusive boot CPU with interrupts off. Root identity
 * survives descriptor copies. No detached teardown may touch this tree.
 */
static phys_addr_t pinned_root;

void arch_kernel_hierarchy_pin_active(const struct arch_kernel_hierarchy *tree)
{
    if (pinned_root || !tree || !tree->table_frame_count || !tree->root_frame ||
        tree->root_frame >= PHYS_LIMIT || !mm_is_page_aligned(tree->root_frame))
        arch_halt();
    pinned_root = tree->root_frame;
}

void arch_kernel_hierarchy_destroy(struct arch_kernel_hierarchy *tree)
{
    if (!tree || (!tree->root_frame && tree->table_frame_count))
        arch_halt();
    if (!tree->root_frame)
        return;

    if (tree->root_frame == pinned_root)
        arch_halt();
    teardown(tree->root_frame, PML4, CLEAR_LEAVES);
    u64 released = teardown(tree->root_frame, PML4, RELEASE_TABLES);
    if (released + 1 != tree->table_frame_count)
        arch_halt();
    mm_phys_free(tree->root_frame);
    tree->root_frame = 0;
    tree->table_frame_count = 0;
}
