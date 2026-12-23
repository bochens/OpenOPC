/* STM32G474CE (512 KB) or CC (256 KB). The CB part has its second bank
 * elsewhere, so the last two pages would need another place. */
ENTRY(Reset_Handler)
MEMORY
{
  /* 128 KB less two pages of 2 KB, which hold the state of the cover
   * switches and the settings (board.c) */
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 124K
  /* 96 KB, followed by the 32 KB of "CCM" memory, which also answers here */
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS
{
  .isr_vector : { . = ALIGN(4); KEEP(*(.isr_vector)) . = ALIGN(4); } > FLASH
  .text : {
    *(.text*) *(.glue_7) *(.glue_7t) *(.eh_frame)
    KEEP(*(.init)) KEEP(*(.fini))
    *(.rodata*)
    . = ALIGN(4); _etext = .;
  } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) . = ALIGN(4); } > FLASH
  .init_array : {
    PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .);
    PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .);
    PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .);
    . = ALIGN(4);
  } > FLASH
  _sidata = LOADADDR(.data);
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /* printf needs a little heap for floating point */
  .heap_stack (NOLOAD) : { . = ALIGN(8); end = .; _end = .; . += 2K; _heap_end = .; . += 6K; } > RAM
}
