/* The same layout as tools/miniasm.py, so that both give identical programs. */
ENTRY(_start)
SECTIONS
{
  .text 0x10000 : { *(.text .text.*) }
  .rodata ALIGN(8) : { *(.rodata .rodata.*) }
  .data ALIGN(8) : { *(.data .data.* .sdata .sdata.*) }
  .bss ALIGN(8) : { *(.bss .bss.* .sbss .sbss.* COMMON) }
}
