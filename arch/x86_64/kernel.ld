/*
 * Limine higher-half x86_64 ELF layout. The loader allocates physical backing
 * and maps these virtual segments; physical placement is not inferred here.
 */

OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

KERNEL_LOAD_BASE = 0xffffffff80000000;
KERNEL_PAGE_SIZE = 0x1000;
PHDRS
{
    /* ELF permission bits: read = 4, write = 2, execute = 1. */
    requests PT_LOAD FLAGS(6);      /* bootloader writes response fields */
    text PT_LOAD FLAGS(5);          /* read, execute */
    rodata PT_LOAD FLAGS(4);        /* read */
    data PT_LOAD FLAGS(6);          /* read, write */
    stack PT_GNU_STACK FLAGS(6);    /* non-executable stack */
}

SECTIONS
{
    . = KERNEL_LOAD_BASE;
    __kernel_start = .;

    .limine_requests ALIGN(8) :
    {
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :requests

    . = ALIGN(KERNEL_PAGE_SIZE);
    __kernel_text_start = .;
    .text :
    {
        KEEP(*(.text.entry))
        *(.text .text.*)
    } :text

    . = ALIGN(KERNEL_PAGE_SIZE);
    __kernel_rodata_start = .;
    .rodata :
    {
        *(.rodata .rodata.*)
    } :rodata

    . = ALIGN(KERNEL_PAGE_SIZE);
    __kernel_writable_start = .;
    .data :
    {
        *(.data .data.*)
    } :data

    .bss ALIGN(KERNEL_PAGE_SIZE) (NOLOAD) :
    {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    __kernel_end = ALIGN(KERNEL_PAGE_SIZE);

    ASSERT(__kernel_start % KERNEL_PAGE_SIZE == 0 &&
           __kernel_text_start % KERNEL_PAGE_SIZE == 0 &&
           __kernel_rodata_start % KERNEL_PAGE_SIZE == 0 &&
           __kernel_writable_start % KERNEL_PAGE_SIZE == 0 &&
           __kernel_end % KERNEL_PAGE_SIZE == 0, "unaligned kernel image boundary")
    ASSERT(__kernel_start < __kernel_text_start &&
           __kernel_text_start < __kernel_rodata_start &&
           __kernel_rodata_start < __kernel_writable_start &&
           __kernel_writable_start < __kernel_end, "empty or unordered kernel region")
    ASSERT(ADDR(.limine_requests) == __kernel_start && ADDR(.text) == __kernel_text_start &&
           ADDR(.rodata) == __kernel_rodata_start && ADDR(.data) == __kernel_writable_start &&
           ADDR(.bss) == ALIGN(__kernel_writable_start + SIZEOF(.data), KERNEL_PAGE_SIZE),
           "kernel region marker differs from section placement")

    /DISCARD/ :
    {
        *(.comment)
        *(.note .note.*)
        *(.eh_frame .eh_frame.*)
    }

    /* Leave non-allocatable debugger metadata to the linker. */
    .unexpected_rela : { INPUT_SECTION_FLAGS(SHF_ALLOC) *(.rela .rela.*) }
    ASSERT(SIZEOF(.unexpected_rela) == 0, "unexpected runtime relocation")
    .unexpected : { INPUT_SECTION_FLAGS(SHF_ALLOC) *(*) }
    ASSERT(SIZEOF(.unexpected) == 0, "unclassified allocatable kernel section")
}
