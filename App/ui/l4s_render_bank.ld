/* Resident-callable render bank; every bank reuses the same VMA. */
ENTRY(l4s_render_entry)
MEMORY { BANK (rwx) : ORIGIN = 0x20000280, LENGTH = 0x1000 }
SECTIONS {
    .bank : {
        KEEP(*(.text.entry))
        *(.text .text.* .rodata .rodata.* .data .data.*)
        . = ALIGN(4);
    } > BANK
    .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > BANK
    /* Transient data must be fully initialized on every invocation. */
    .scratch (NOLOAD) : { *(.scratch) } > BANK
    ASSERT(SIZEOF(.bss) == 0, "render bank must not have persistent BSS")
    ASSERT(SIZEOF(.bank) <= 0x1000, "render bank exceeds 4 KiB")
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) *(.note.*) }
}
