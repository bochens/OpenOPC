# Outside code, fetched at fixed versions: TinyUSB (MIT), ST's drivers (BSD
# 3-Clause), register names and start-up code (Apache 2.0), Arm's core headers
# (Apache 2.0).
FetchContent_Declare(tinyusb GIT_REPOSITORY https://github.com/hathach/tinyusb
  GIT_TAG 0.21.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_Declare(cmsis_n6 GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-n6
  GIT_TAG v1.4.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_Declare(hal_n6 GIT_REPOSITORY https://github.com/STMicroelectronics/stm32n6xx-hal-driver
  GIT_TAG v1.4.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_Declare(cmsis_core GIT_REPOSITORY https://github.com/ARM-software/CMSIS_6
  GIT_TAG v6.1.0 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_MakeAvailable(tinyusb cmsis_n6 hal_n6 cmsis_core)

# ST's start-up code answers an unexpected interrupt with an endless loop. Go
# to crash() in board/faults.c instead, which starts the processor again.
file(READ ${cmsis_n6_SOURCE_DIR}/Source/Templates/gcc/startup_stm32n657xx_fsbl.s startup)
string(REGEX REPLACE "b[ \t]+Infinite_Loop" "b crash" patched "${startup}")
if(patched STREQUAL startup)
  message(FATAL_ERROR "ST's start-up code has changed: check Default_Handler")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/startup.s "${patched}")

# ST's driver asks a card 65 535 times whether it is ready, half a minute if the
# card never is. The SD standard gives a card 1 second.
file(READ ${hal_n6_SOURCE_DIR}/Src/stm32n6xx_hal_sd.c sd)
string(REPLACE "SDMMC_MAX_VOLT_TRIAL" "3000U" patched "${sd}")
if(patched STREQUAL sd)
  message(FATAL_ERROR "ST's card driver has changed: check SD_PowerON")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/hal_sd.c "${patched}")

set(HAL ${hal_n6_SOURCE_DIR}/Src/stm32n6xx)
add_library(chip OBJECT
  ${CMAKE_BINARY_DIR}/startup.s
  ${cmsis_n6_SOURCE_DIR}/Source/Templates/system_stm32n6xx_fsbl.c
  ${HAL}_hal.c ${HAL}_hal_cortex.c ${HAL}_hal_pwr.c ${HAL}_hal_pwr_ex.c ${HAL}_hal_rcc.c
  ${HAL}_hal_rcc_ex.c ${HAL}_hal_rif.c ${CMAKE_BINARY_DIR}/hal_sd.c ${HAL}_hal_sd_ex.c ${HAL}_ll_sdmmc.c
  ${LIGHT}/board/syscalls.c)
target_compile_definitions(chip PUBLIC STM32N657xx USE_HAL_DRIVER)
target_include_directories(chip PUBLIC board)
target_include_directories(chip SYSTEM PUBLIC ${hal_n6_SOURCE_DIR}/Inc
  ${cmsis_n6_SOURCE_DIR}/Include ${cmsis_core_SOURCE_DIR}/CMSIS/Core/Include)

set(OURS board/main.c board/board.c board/clocks.c board/converters.c board/faults.c board/lines.c
  board/sdcard.c board/program.c board/usb.c)
set_source_files_properties(${OURS} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
add_executable(counter ${OURS}
  ${tinyusb_SOURCE_DIR}/src/tusb.c
  ${tinyusb_SOURCE_DIR}/src/common/tusb_fifo.c
  ${tinyusb_SOURCE_DIR}/src/device/usbd.c
  ${tinyusb_SOURCE_DIR}/src/class/cdc/cdc_device.c
  ${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dwc2_common.c
  ${tinyusb_SOURCE_DIR}/src/portable/synopsys/dwc2/dcd_dwc2.c)
target_link_libraries(counter core files chip m)
target_compile_definitions(counter PRIVATE CFG_TUSB_MCU=OPT_MCU_STM32N6)
target_include_directories(counter SYSTEM PRIVATE ${tinyusb_SOURCE_DIR}/src)
target_link_options(counter PRIVATE -T${CMAKE_SOURCE_DIR}/board/stm32n657.ld
  -Wl,--print-memory-usage -Wl,-Map=counter.map)
add_custom_command(TARGET counter POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:counter> counter.bin)
