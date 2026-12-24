/* The memory map of Ibex's simple_system. */
ENTRY(_start)
MEMORY { ram : ORIGIN = 0x100000, LENGTH = 0x100000 }
tohost = 0x20008;
fromhost = 0x20010;
SECTIONS
{
  .vectors : { KEEP(*(.vectors)) } > ram
  .text : { *(.text .text.*) } > ram
  .rodata : ALIGN(8) { *(.srodata .srodata.* .rodata .rodata.*) } > ram
  .data : ALIGN(8) {
    *(.data .data.* .tdata .tdata.*)
    __global_pointer$ = . + 0x800;
    *(.sdata .sdata.*)
    . = ALIGN(8);
  } > ram
  .bss : ALIGN(8) {
    _bss_start = .;
    *(.sbss .sbss.* .bss .bss.* .tbss .tbss.* COMMON)
    . = ALIGN(8);
    _bss_end = .;
  } > ram
  _stack_top = ORIGIN(ram) + LENGTH(ram);
}
