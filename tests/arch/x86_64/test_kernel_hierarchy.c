/* Real detached builder and page operations with an ordinal-failing frame pool. */
#include "kernel_hierarchy.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <assert.h>
#include <stdlib.h>

#define BASE UINT64_C(0xffffffff80000000)
#define DIRECT UINT64_C(0xffff800000000000)
#define START UINT64_C(0x1780000)
#define LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)
#define PAGE MM_PAGE_SIZE
#define POOL 100u
#define ADDRESS UINT64_C(0xfffffff000)
#define RW_XD UINT64_C(0x8000000000000003)

/* Sequential fixture owns all backing. No locks or concurrent callers. */
static _Alignas(PAGE) u64 frames[POOL][512];
static bool live[POOL];
static unsigned attempts, outstanding, fail_at;
static phys_addr_t pool_start;

KERN_NORETURN void arch_halt(void)
{
    abort();
}

phys_addr_t mm_phys_alloc(void)
{
    if (++attempts == fail_at)
        return 0;
    for (unsigned i = 0; i < POOL; ++i) {
        if (!live[i]) {
            live[i] = true;
            outstanding++;
            __builtin_memset(frames[i], 0xa5, PAGE);
            return pool_start + i * PAGE;
        }
    }
    abort();
}

void *arch_phys_page_view(phys_addr_t frame)
{
    assert(frame >= pool_start && mm_is_page_aligned(frame));
    size_t index = (frame - pool_start) / PAGE;
    assert(index < POOL && live[index]);
    return frames[index];
}

void mm_phys_free(phys_addr_t frame)
{
    u64 *entries = arch_phys_page_view(frame);
    for (size_t i = 0; i < 512; ++i)
        assert(entries[i] == 0);
    /* No remaining parent or direct-map link may name a released frame. */
    for (unsigned i = 0; i < POOL; ++i) {
        if (live[i]) {
            for (size_t j = 0; j < 512; ++j)
                assert((frames[i][j] & ADDRESS) != frame);
        }
    }
    live[(frame - pool_start) / PAGE] = false;
    outstanding--;
}

static struct arch_kernel_image_layout fixture(unsigned text_pages, unsigned writable_pages)
{
    struct arch_kernel_image_layout image;
    const unsigned sizes[] = {1, text_pages, 1, writable_pages};
    const arch_leaf_permission_t modes[] = {
        ARCH_LEAF_SUPERVISOR_RW_XD, ARCH_LEAF_SUPERVISOR_RX,
        ARCH_LEAF_SUPERVISOR_RO_XD, ARCH_LEAF_SUPERVISOR_RW_XD
    };
    u64 delta = 0;
    for (size_t i = 0; i < 4; ++i) {
        image.regions[i] = (struct arch_kernel_image_region){
            BASE + delta, UINT64_C(0xc000000) + delta, sizes[i], modes[i]
        };
        delta += sizes[i] * PAGE;
    }
    return image;
}

/* Walk by virtual address independently of the builder's table allocation. */
static u64 lookup(phys_addr_t root, u64 address)
{
    for (unsigned shift = 39; shift >= 12; shift -= 9) {
        const u64 *entries = arch_phys_page_view(root);
        u64 word = entries[(address >> shift) & 511];
        if (!word || shift == 12)
            return word;
        assert((word & ~ADDRESS) == 3);
        root = word & ADDRESS;
    }
    abort();
}

static void exercise(struct arch_kernel_image_layout image, phys_addr_t start,
                     phys_addr_t end, virt_addr_t offset, unsigned expected)
{
    struct arch_kernel_hierarchy tree = {0};
    pool_start = start;
    const u64 flags[] = {RW_XD, 1, UINT64_C(0x8000000000000001), RW_XD};
    for (unsigned ordinal = 1; ordinal <= expected; ++ordinal) {
        attempts = 0;
        fail_at = ordinal;
        assert(arch_kernel_hierarchy_build(&image, start, end, offset, &tree) == KERN_ENOMEM);
        assert(attempts == ordinal && !outstanding && !tree.root_frame && !tree.table_frame_count);
    }
    fail_at = 0;
    for (unsigned round = 0; round < 2; ++round) {
        attempts = 0;
        assert(arch_kernel_hierarchy_build(&image, start, end, offset, &tree) == KERN_OK);
        assert(tree.table_frame_count == expected && outstanding == expected);
        for (size_t i = 0; i < 4; ++i) {
            const struct arch_kernel_image_region *r = &image.regions[i];
            for (u64 j = 0; j < r->page_count; ++j) {
                u64 phys = r->phys_start + j * PAGE;
                assert(lookup(tree.root_frame, r->virt_start + j * PAGE) == (phys | flags[i]));
                assert(!lookup(tree.root_frame, offset + phys));
            }
        }
        for (phys_addr_t page = start; page < end; page += PAGE)
            assert(lookup(tree.root_frame, offset + page) == (page | RW_XD));
        assert(!lookup(tree.root_frame, offset));
        assert(!lookup(tree.root_frame, offset + start - PAGE));
        assert(!lookup(tree.root_frame, offset + end));
        arch_kernel_hierarchy_destroy(&tree);
        assert(!outstanding && !tree.root_frame && !tree.table_frame_count);
        arch_kernel_hierarchy_destroy(&tree);
    }
}

static void reject(const struct arch_kernel_image_layout *image, u64 start, u64 end, u64 offset)
{
    struct arch_kernel_hierarchy tree = {0};
    attempts = 0;
    assert(arch_kernel_hierarchy_build(image, start, end, offset, &tree) == KERN_EINVAL);
    assert(!attempts && !tree.root_frame && !tree.table_frame_count);
}

static void verify_self_leaf(void)
{
    pool_start = START;
    phys_addr_t frame = mm_phys_alloc();
    u64 *entries = arch_phys_page_view(frame);
    __builtin_memset(entries, 0, PAGE);
    size_t slot = ((DIRECT + PAGE + frame) >> 12) & 511;
    assert(arch_direct_map_install_self(0, slot) == KERN_EINVAL);
    assert(arch_direct_map_install_self(frame + 1, slot) == KERN_EINVAL);
    assert(arch_direct_map_clear_self(LIMIT, slot) == KERN_EINVAL);
    assert(arch_direct_map_install_self(frame, ARCH_LEAF_ENTRY_COUNT) == KERN_EINVAL);
    assert(arch_direct_map_clear_self(frame, slot) == KERN_EINVAL);
    assert(arch_direct_map_install_self(frame, slot) == KERN_OK);
    assert(entries[slot] == (frame | RW_XD));
    assert(arch_direct_map_install_self(frame, slot) == KERN_EINVAL);
    assert(arch_page_table_clear_leaf(frame, slot, frame) == KERN_EINVAL);
    assert(arch_direct_map_clear_self(frame, slot) == KERN_OK);
    entries[slot] = frame | 3;
    assert(arch_direct_map_clear_self(frame, slot) == KERN_EINVAL);
    assert(entries[slot] == (frame | 3));
    entries[slot] = 0;
    mm_phys_free(frame);
}

int main(void)
{
    verify_self_leaf();
    struct arch_kernel_image_layout image = fixture(3, 7);
    const u64 end = START + 33866 * PAGE;
    attempts = 0;
    assert(arch_kernel_hierarchy_build(&image, START, end, DIRECT, NULL) == KERN_EINVAL);
    assert(attempts == 0);
    reject(NULL, START, end, DIRECT);
    reject(&image, START, START, DIRECT);
    reject(&image, 0, end, DIRECT);
    reject(&image, START + 1, end, DIRECT);
    reject(&image, START, end - 1, DIRECT);
    reject(&image, end, START, DIRECT);
    reject(&image, START, LIMIT + PAGE, DIRECT);
    reject(&image, START, end, DIRECT - PAGE);
    reject(&image, START, end, DIRECT + 1);
    reject(&image, START, end, UINT64_MAX - end + 1);
    reject(&image, START, end, BASE - START);
    reject(&image, START, image.regions[0].phys_start + PAGE, DIRECT);
    struct arch_kernel_image_layout bad = image;
    bad.regions[0].phys_start = LIMIT;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[0].virt_start = UINT64_MAX - PAGE + 1;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[1].permission = ARCH_LEAF_SUPERVISOR_RW_XD;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[2].page_count = 0;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[3].page_count = UINT64_MAX;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[2].phys_start += PAGE;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[0].virt_start = DIRECT;
    reject(&bad, START, end, DIRECT);
    bad = image;
    bad.regions[1].virt_start++;
    reject(&bad, START, end, DIRECT);
    struct arch_kernel_hierarchy occupied = {PAGE, 1};
    assert(arch_kernel_hierarchy_build(&image, START, end, DIRECT, &occupied) == KERN_EINVAL);
    assert(!attempts && occupied.root_frame == PAGE && occupied.table_frame_count == 1);

    exercise(image, START, end, DIRECT, 73);
    exercise(fixture(2, 6), START, START + 41964 * PAGE, DIRECT, 89);
    /* Shift the self leaf by one slot. Cross 2 MiB, 1 GiB and 512 GiB edges. */
    exercise(image, START, START + 256 * PAGE, DIRECT + PAGE, 8);
    exercise(image, START, START + 256 * PAGE, DIRECT + (1ULL << 30) - START - 128 * PAGE, 9);
    exercise(image, START, START + 256 * PAGE, DIRECT + (1ULL << 39) - START - 128 * PAGE, 10);
    return 0;
}
