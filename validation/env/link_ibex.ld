/* The official tests in Ibex's memory map, to compare cycles. One segment: link with -N. */
ENTRY(_start)
MEMORY { ram : ORIGIN = 0x100000, LENGTH = 0x100000 }
tohost = 0x20008;
SECTIONS
{
  .text.init : { LONG(0) . = 0x80; *(.text.init) } > ram
  .text : { *(.text) } > ram
  .data : ALIGN(64) { *(.data) *(.data.string) *(.bss) } > ram
}
