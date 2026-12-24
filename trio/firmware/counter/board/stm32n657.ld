/* The STM32N657 has no program memory of its own. Its boot ROM copies the
 * program from the flash chip U33 to 0x34180000: 1 KB of header, then this. It
 * takes 511 KB at most. */
ENTRY(Reset_Handler)
MEMORY
{
  PROGRAM (rx)  : ORIGIN = 0x34180400, LENGTH = 511K
  RAM     (xrw) : ORIGIN = 0x34000000, LENGTH = 1024K
  FAST    (xrw) : ORIGIN = 0x30000000, LENGTH = 128K /* next to the core. Only for the stack */
}
_estack = ORIGIN(FAST) + LENGTH(FAST);
_sstack = ORIGIN(FAST);
SECTIONS
{
  .isr_vector : { . = ALIGN(4); KEEP(*(.isr_vector)) . = ALIGN(4); } > PROGRAM
  .text : {
    *(.text*) *(.glue_7) *(.glue_7t) *(.eh_frame)
    KEEP(*(.init)) KEEP(*(.fini))
    *(.rodata*)
    . = ALIGN(4); _etext = .;
  } > PROGRAM
  .gnu.sgstubs : { . = ALIGN(32); *(.gnu.sgstubs*) . = ALIGN(4); } > PROGRAM /* the linker wants a place for it */
  .ARM.exidx : { *(.ARM.exidx*) . = ALIGN(4); } > PROGRAM
  .init_array : {
    PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .);
    PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .);
    PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .);
    . = ALIGN(4);
  } > PROGRAM
  _sidata = LOADADDR(.data);
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > PROGRAM
  .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /* printf needs a little heap for floating point */
  .heap (NOLOAD) : { . = ALIGN(8); end = .; _end = .; . += 8K; _heap_end = .; } > RAM
}
