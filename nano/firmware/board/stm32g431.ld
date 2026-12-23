/* STM32G431CB: 128 KB flash, 32 KB memory */
ENTRY(Reset_Handler)
MEMORY
{
  /* less two pages of 2 KB, which hold the state of the lid switches and the
   * settings (board.c) */
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 124K
  RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 32K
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
  .dma (NOLOAD) : { *(.dma*) . = ALIGN(4); } > RAM
  _sidata = LOADADDR(.data);
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /* printf needs a little heap for floating point */
  .heap_stack (NOLOAD) : { . = ALIGN(8); end = .; _end = .; . += 1K; _heap_end = .; . += 5K; } > RAM
}
