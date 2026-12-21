/* Detached leaf construction with deterministic physical identities. */
#include "page_table.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <assert.h>

#define TABLE_FRAME MM_PAGE_SIZE
#define DATA_FRAME (2 * MM_PAGE_SIZE)
#define WIDTH_LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)

/* Owned by this sequential hosted fixture. Every view access is counted. */
static _Alignas(MM_PAGE_SIZE) u64 table[ARCH_LEAF_ENTRY_COUNT];
static u8 data[MM_PAGE_SIZE];
static unsigned view_calls;

void *arch_phys_page_view(phys_addr_t frame)
{
    ++view_calls;
    if (frame == DATA_FRAME)
        return data;
    assert(frame == TABLE_FRAME);
    return table;
}

static void verify_install(size_t slot, phys_addr_t frame)
{
    u64 expected[ARCH_LEAF_ENTRY_COUNT];
    u8 original[MM_PAGE_SIZE];
    unsigned before = view_calls;
    __builtin_memcpy(original, data, sizeof(data));
    __builtin_memcpy(expected, table, sizeof(table));
    expected[slot] = frame | UINT64_C(0x8000000000000003);
    assert(arch_page_table_install_leaf(TABLE_FRAME, slot, frame) == KERN_OK);
    assert(view_calls == before + 1);
    assert(__builtin_memcmp(table, expected, sizeof(table)) == 0);
    assert(__builtin_memcmp(data, original, sizeof(data)) == 0);
}

static void verify_rejection(phys_addr_t table_frame, size_t slot,
                             phys_addr_t data_frame, unsigned expected_views)
{
    u64 before[ARCH_LEAF_ENTRY_COUNT];
    __builtin_memcpy(before, table, sizeof(table));
    unsigned calls = view_calls;
    assert(arch_page_table_install_leaf(table_frame, slot, data_frame) == KERN_EINVAL);
    assert(view_calls == calls + expected_views);
    assert(__builtin_memcmp(table, before, sizeof(table)) == 0);
}

int main(void)
{
    __builtin_memset(data, 0xa5, sizeof(data));
    verify_install(0, DATA_FRAME);
    verify_install(ARCH_LEAF_ENTRY_COUNT - 1, DATA_FRAME);
    verify_install(1, WIDTH_LIMIT - MM_PAGE_SIZE);
    verify_rejection(TABLE_FRAME, ARCH_LEAF_ENTRY_COUNT, DATA_FRAME, 0);
    const phys_addr_t invalid[] = {0, TABLE_FRAME + 1, WIDTH_LIMIT};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        verify_rejection(invalid[i], 2, DATA_FRAME, 0);
        verify_rejection(TABLE_FRAME, 2, invalid[i], 0);
    }
    verify_rejection(TABLE_FRAME, 2, TABLE_FRAME, 0);
    verify_rejection(TABLE_FRAME, 0, DATA_FRAME, 1);
    table[2] = 2;
    verify_rejection(TABLE_FRAME, 2, DATA_FRAME, 1);
    return 0;
}
