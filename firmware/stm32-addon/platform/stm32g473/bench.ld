/* Standalone G473 image. A release build places its identity after the vector table. */
ENTRY(Reset_Handler)
MEMORY {
  FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 128K
  RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 16K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
  .isr_vector : { KEEP(*(.isr_vector)) } >FLASH
  .hexcan_identity (DEFINED(hexcan_release_image) ? ORIGIN(FLASH) + 0x200 : .) : {
    KEEP(*(.hexcan_identity))
  } >FLASH
  ASSERT(!DEFINED(hexcan_release_image) || (SIZEOF(.isr_vector) <= 0x200 && SIZEOF(.hexcan_identity) == 32),
         "invalid release descriptor or vector table size")
  .text : { *(.text*) *(.rodata*) KEEP(*(.init)) KEEP(*(.fini)) } >FLASH
  .ARM.exidx : { *(.ARM.exidx*) } >FLASH
  .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } >FLASH
  .init_array : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } >FLASH
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } >RAM AT>FLASH
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } >RAM
  .noinit (NOLOAD) : { . = ALIGN(4); KEEP(*(.noinit.watchdog)) . = ALIGN(4); end = .; } >RAM
  ASSERT(end + 4096 <= _estack, "Need at least 4 KiB for stack")
}
