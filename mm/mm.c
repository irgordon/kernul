/* Bootstrap frame ownership, ascending allocation and in-frame reclaim links. */

#include <kernul/mm.h>
#include <kernul/arch.h>
#include <stdalign.h>

/*
 * PMM-owned, exclusively accessed in one context, without a lock or IRQ
 * observers. Init sets both bounds. Only a successful allocation advances
 * phys_bump. Concurrent use requires a future synchronization contract.
 */
/* Init resets all fields. Free and reuse update the LIFO head and its length. */
static phys_addr_t phys_owned_start;
static phys_addr_t phys_free_head;
static u64 phys_returned_count;
static phys_addr_t phys_bump;
static phys_addr_t phys_end;

void mm_phys_init(phys_addr_t mem_start,     phys_addr_t mem_end,
                  phys_addr_t reserved_start, phys_addr_t reserved_end)
{
    bool has_reservation = reserved_start != 0 || reserved_end != 0;
    if (mem_start >= mem_end || (has_reservation && reserved_start >= reserved_end))
        arch_halt();

    /* Bound each upward rounding by a representable aligned endpoint. */
    phys_addr_t end = mm_page_align_down(mem_end);
    phys_addr_t start = end;
    if (mem_start < end)
        start = mm_page_align_up(mem_start);
    if (start == 0 && end != 0)
        start = MM_PAGE_SIZE;

    if (reserved_start < end && start < reserved_end)
        start = reserved_end >= end ? end : mm_page_align_up(reserved_end);

    phys_owned_start = start;
    phys_free_head = 0;
    phys_returned_count = 0;
    phys_bump = start;
    phys_end = end;
}

static void validate_issued_frame(phys_addr_t page)
{
    if (!page || !mm_is_page_aligned(page) || page < phys_owned_start || page >= phys_bump)
        arch_halt();
}

static phys_addr_t next_free_frame(phys_addr_t page)
{
    phys_addr_t next;

    validate_issued_frame(page);
    __builtin_memcpy(&next, arch_phys_page_view(page), sizeof(next));
    return next;
}

phys_addr_t mm_phys_alloc(void)
{
    if (phys_returned_count) {
        phys_addr_t page = phys_free_head;
        phys_addr_t next = next_free_frame(page);
        if ((next == 0) != (phys_returned_count == 1))
            arch_halt();
        if (next)
            validate_issued_frame(next);
        phys_free_head = next;
        phys_returned_count--;
        return page;
    }
    if (phys_end - phys_bump < MM_PAGE_SIZE)
        return 0;

    phys_addr_t page  = phys_bump;
    phys_bump        += MM_PAGE_SIZE;
    return page;
}

void mm_phys_free(phys_addr_t addr)
{
    validate_issued_frame(addr);
    phys_addr_t node = phys_free_head;
    for (u64 i = 0; i < phys_returned_count; i++) {
        if (node == addr)
            arch_halt();
        node = next_free_frame(node);
    }
    if (node != 0)
        arch_halt();

    __builtin_memcpy(arch_phys_page_view(addr), &phys_free_head, sizeof(phys_free_head));
    phys_free_head = addr;
    phys_returned_count++;
}

u64 mm_phys_free_count(void)
{
    return phys_returned_count + (phys_end - phys_bump) / MM_PAGE_SIZE;
}

/* The PMM overwrites the first word on release. Keep the live tag in the second. */
struct object_header {
    phys_addr_t frame;
    u64 magic;
};

#define OBJECT_PAYLOAD_OFFSET 16u
#define OBJECT_MAGIC UINT64_C(0x4b45524e4f424a31)

KERN_STATIC_ASSERT(sizeof(struct object_header) == OBJECT_PAYLOAD_OFFSET, "object header size");
KERN_STATIC_ASSERT(OBJECT_PAYLOAD_OFFSET + MM_OBJECT_MAX_SIZE == MM_PAGE_SIZE, "object capacity");
KERN_STATIC_ASSERT(alignof(max_align_t) <= OBJECT_PAYLOAD_OFFSET, "object alignment");
KERN_STATIC_ASSERT(OBJECT_PAYLOAD_OFFSET % alignof(max_align_t) == 0, "aligned payload");

void *mm_object_alloc(size_t size)
{
    if (size == 0 || size > MM_OBJECT_MAX_SIZE)
        return NULL;

    phys_addr_t frame = mm_phys_alloc();
    if (frame == 0)
        return NULL;

    u8 *base = arch_phys_page_view(frame);
    struct object_header header = { .frame = frame, .magic = OBJECT_MAGIC };
    __builtin_memcpy(base, &header, sizeof(header));
    return base + OBJECT_PAYLOAD_OFFSET;
}

void mm_object_free(void *object)
{
    if (object == NULL)
        return;

    u8 *base = (u8 *)object - OBJECT_PAYLOAD_OFFSET;
    struct object_header header;
    __builtin_memcpy(&header, base, sizeof(header));
    if (header.magic != OBJECT_MAGIC || header.frame == 0 || !mm_is_page_aligned(header.frame))
        arch_halt();
    if ((u8 *)arch_phys_page_view(header.frame) + OBJECT_PAYLOAD_OFFSET != object)
        arch_halt();

    header.magic = 0;
    __builtin_memcpy(base, &header, sizeof(header));
    mm_phys_free(header.frame);
}
