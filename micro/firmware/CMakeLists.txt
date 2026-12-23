# Two builds from one file:
#   tests on a computer:  cmake -B build/host && cmake --build build/host
#   the board:            cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../firmware/board/arm-gcc.cmake
cmake_minimum_required(VERSION 3.20)
project(openopc_micro_firmware C ASM)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# FatFs (the BSD-like license of its author ChaN) writes files on the memory card.
include(FetchContent)
FetchContent_Declare(fatfs GIT_REPOSITORY https://github.com/STMicroelectronics/stm32-mw-fatfs
  GIT_TAG r0.16_stm32cube_20261120 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_MakeAvailable(fatfs)
# Counting and the memory card are shared with OpenOPC Light. design.h replaces
# Light's numbers.
set(LIGHT ${CMAKE_SOURCE_DIR}/../../firmware)
add_library(files OBJECT ${fatfs_SOURCE_DIR}/source/ff.c)
target_include_directories(files PUBLIC ${LIGHT}/core SYSTEM PUBLIC ${fatfs_SOURCE_DIR}/source)

set(SHARED ${LIGHT}/core/detector.c ${LIGHT}/core/capture.c ${LIGHT}/core/sizing.c
  ${LIGHT}/core/report.c ${LIGHT}/core/sensors.c ${LIGHT}/core/cover_log.c
  ${LIGHT}/core/card.c ${LIGHT}/core/sdcard.c ${LIGHT}/core/clock.c)
file(GLOB CORE CONFIGURE_DEPENDS core/*.c)
add_library(core OBJECT ${CORE} ${SHARED})
target_link_libraries(core PUBLIC files)
target_include_directories(core PUBLIC core ${LIGHT}/core)
target_compile_options(core PUBLIC -include ${CMAKE_SOURCE_DIR}/core/design.h
  PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion)

if(CMAKE_CROSSCOMPILING)
  include(board/board.cmake)
else()
  enable_testing()
  find_library(M m)
  add_library(sim OBJECT tests/sim_board.c ${LIGHT}/tests/sim_card.c)
  target_include_directories(sim PUBLIC tests ${LIGHT}/tests)
  target_link_libraries(sim PUBLIC core)
  target_compile_options(sim PRIVATE -Wall -Wextra)

  # Each part is its own test, so ctest -j can run them side by side.
  function(parts name)
    add_executable(${name} tests/${name}.c)
    target_compile_options(${name} PRIVATE -Wall -Wextra)
    target_link_libraries(${name} core sim files m)
    foreach(p ${ARGN})
      add_test(NAME ${name}.${p} COMMAND ${name} ${p})
    endforeach()
  endfunction()
  parts(test_laser starting switches stuck_switch new_board lines loop current jumper limits diodes warmth
        misled stray temperature focus_and_test random1 random2 random3 random4)
  parts(test_instrument measuring opened_early room_air air warm_sizes climate card card_trouble busy_stop clock autostart two_ports
        lines memory)
endif()
