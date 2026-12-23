# Outside code, fetched at fixed versions: TinyUSB (MIT), ST's register names
# and start-up code (Apache 2.0), Arm's core headers (Apache 2.0).
include(FetchContent)
FetchContent_Declare(tinyusb GIT_REPOSITORY https://github.com/hathach/tinyusb
  GIT_TAG 0.18.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_Declare(cmsis_g4 GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis_device_g4
  GIT_TAG v1.2.5 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_Declare(cmsis_core GIT_REPOSITORY https://github.com/ARM-software/CMSIS_6
  GIT_TAG v6.1.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_MakeAvailable(tinyusb cmsis_g4 cmsis_core)

# ST's start-up code answers an unexpected interrupt with an endless loop. Go
# to crash() in board/faults.c instead, which switches the laser off.
file(READ ${cmsis_g4_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s startup)
string(REGEX REPLACE "b[ \t]+Infinite_Loop" "b crash" patched "${startup}")
if(patched STREQUAL startup)
  message(FATAL_ERROR "ST's start-up code has changed: check Default_Handler")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/startup.s "${patched}")

add_library(chip OBJECT
  ${CMAKE_BINARY_DIR}/startup.s
  ${cmsis_g4_SOURCE_DIR}/Source/Templates/system_stm32g4xx.c
  board/board.c board/faults.c ${LIGHT}/board/rtc.c ${LIGHT}/board/syscalls.c)
target_compile_definitions(chip PUBLIC STM32G474xx)
target_include_directories(chip PUBLIC board core ${LIGHT}/core)
target_compile_options(chip PRIVATE $<$<COMPILE_LANGUAGE:C>:-include ${CMAKE_SOURCE_DIR}/core/design.h>)
target_include_directories(chip SYSTEM PUBLIC
  ${cmsis_g4_SOURCE_DIR}/Include ${cmsis_core_SOURCE_DIR}/CMSIS/Core/Include)
set_source_files_properties(board/board.c board/faults.c board/main.c board/serial.c
  bench/interlock_test.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

function(program name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} chip m)
  target_link_options(${name} PRIVATE -T${LIGHT}/board/stm32g474.ld
    -Wl,--print-memory-usage -Wl,-Map=${name}.map)
  add_custom_command(TARGET ${name} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${name}> ${name}.bin)
endfunction()

program(micro board/main.c board/serial.c
  ${tinyusb_SOURCE_DIR}/src/tusb.c
  ${tinyusb_SOURCE_DIR}/src/common/tusb_fifo.c
  ${tinyusb_SOURCE_DIR}/src/device/usbd.c
  ${tinyusb_SOURCE_DIR}/src/device/usbd_control.c
  ${tinyusb_SOURCE_DIR}/src/class/cdc/cdc_device.c
  ${tinyusb_SOURCE_DIR}/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c)
target_link_libraries(micro core files)
target_compile_definitions(micro PRIVATE CFG_TUSB_MCU=OPT_MCU_STM32G4)
target_include_directories(micro SYSTEM PRIVATE ${tinyusb_SOURCE_DIR}/src)

program(interlock_test bench/interlock_test.c ${LIGHT}/core/cover_log.c)
target_compile_options(interlock_test PRIVATE -include ${CMAKE_SOURCE_DIR}/core/design.h)
