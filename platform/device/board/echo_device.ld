ENTRY(device_reset)

MEMORY
{
    DATA_RAM (rw) : ORIGIN = 0x03004000, LENGTH = 0x48000
    /* Still below the stock Module 0 capacity (0x29C14) and HIGH_RAM. */
    CODE_RAM (rx) : ORIGIN = 0x03050000, LENGTH = 0x29C14
    HIGH_RAM (rw) : ORIGIN = 0x0307A000, LENGTH = 0x25000
}

SECTIONS
{
    .code :
    {
        KEEP(*(.code_vectors))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > CODE_RAM

    .data :
    {
        KEEP(*(.entry_vector))
        *(.data .data.*)
        . = ALIGN(4);
    } > DATA_RAM AT > CODE_RAM

    .bss (NOLOAD) :
    {
        device_bss_start = .;
        *(EXCLUDE_FILE(*cover_cache.c.obj *updater.c.obj) .bss EXCLUDE_FILE(*cover_cache.c.obj *updater.c.obj) .bss.*)
        *updater.c.obj(.bss .bss.target_chunk .bss.header*)
        . = ALIGN(4);
        device_bss_end = .;
    } > DATA_RAM

    .noinit (NOLOAD) :
    {
        *(.noinit .noinit.*)
        . = ALIGN(4);
        device_noinit_end = .;
    } > DATA_RAM

    .high_ram (NOLOAD) :
    {
        *(.high_ram .high_ram.*)
        /* Only read after cover_cache_open, which app_start calls again after a rescan. */
        *cover_cache.c.obj(.bss .bss.*)
        /* A scratch buffer that is filled before each use, never during a rescan. */
        *updater.c.obj(.bss.source_chunk)
        . = ALIGN(4);
    } > HIGH_RAM

    .comment 0 : { *(.comment) }
    .ARM.attributes 0 : { *(.ARM.attributes) }

    /DISCARD/ :
    {
        *(.ARM.exidx*)
        *(.ARM.extab*)
    }
}

ASSERT(ADDR(.code) == 0x03050000, "the code vector table must be at 0x03050000")
ASSERT(ADDR(.data) == 0x03004000, "the entry vector must be at 0x03004000")
ASSERT(SIZEOF(.data) == 8, "only the entry vector may be in .data: make initialised globals const")
ASSERT(device_noinit_end <= 0x0304A200, ".data, .bss and .noinit must end below 0x0304A200, the highest end proven on a Neo")
