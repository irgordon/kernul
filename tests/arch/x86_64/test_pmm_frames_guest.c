/* Acceptance-image-only PMM workload. One boot CPU owns the debugger record. */
#include <kernul/arch.h>
#include <kernul/mm.h>
#include <kernul/process.h>
#include <kernul/address_space.h>
#include <kernul/errors.h>
#include "boot_console.h"

void __real_mm_phys_init(phys_addr_t, phys_addr_t, phys_addr_t, phys_addr_t);

enum probe_stage { START, ALLOCATE, WRITE_READ, REUSE, RELEASE, FINAL_REUSE, PASSED, FAILED, OBJECT_REUSE };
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

void __wrap_mm_phys_init(phys_addr_t start, phys_addr_t end,
                         phys_addr_t reserved_start, phys_addr_t reserved_end)
{
    probe.calls++;
    require(probe.calls == 1);
    __real_mm_phys_init(start, end, reserved_start, reserved_end);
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
    require(arch_boot_console_write("kernul: PMM frame reuse passed\r\n") == KERN_OK);
    probe.stage = PASSED;
}
