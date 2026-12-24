# Two builds from one file:
#   tests on a computer:  cmake -B build/host && cmake --build build/host
#   the board:            cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=board/arm-m55.cmake
cmake_minimum_required(VERSION 3.20)
project(trio_counter C ASM)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
# Shared with OpenOPC Light: reports, the memory card's text file, the clock and the mass
get_filename_component(LIGHT ${CMAKE_SOURCE_DIR}/../../../firmware ABSOLUTE)

# FatFs (the BSD-like license of its author ChaN) writes files on the memory card.
include(FetchContent)
FetchContent_Declare(fatfs GIT_REPOSITORY https://github.com/STMicroelectronics/stm32-mw-fatfs
  GIT_TAG r0.16_stm32cube_20261120 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_MakeAvailable(fatfs)
add_library(files OBJECT ${fatfs_SOURCE_DIR}/source/ff.c)
target_include_directories(files PUBLIC ${LIGHT}/core SYSTEM PUBLIC ${fatfs_SOURCE_DIR}/source)
target_compile_definitions(files PUBLIC FILE_DATES=1) # the board has a clock

add_library(core OBJECT core/counter.c core/download.c core/draw.c core/font.c core/front.c core/gate.c core/pages.c core/radio.c core/raw.c core/results.c core/spheres.c core/steps.c
  ../common/link.c ../scatter.c ../tables.c
  ${LIGHT}/core/card.c ${LIGHT}/core/clock.c ${LIGHT}/core/mass.c ${LIGHT}/core/report.c)
target_include_directories(core PUBLIC core .. ../common ${LIGHT}/core)
target_compile_definitions(core PUBLIC REPORT_MAX=3600)
target_link_libraries(core PUBLIC files)
target_compile_options(core PRIVATE -Wall -Wextra -fno-math-errno)

if(CMAKE_CROSSCOMPILING)
  include(board/board.cmake)
else()
  enable_testing()
  target_compile_definitions(files PUBLIC FF_USE_MKFS=1)
  add_executable(test_counter tests/test_counter.c tests/sim.c)
  target_compile_options(test_counter PRIVATE -Wall -Wextra)
  target_include_directories(test_counter PRIVATE ${LIGHT}/tests)
  target_link_libraries(test_counter core files m)
  foreach(p gate density air dense trig files link no_card screen buttons wireless download aiming balls)
    add_test(NAME test_counter.${p} COMMAND test_counter ${p})
  endforeach()
endif()
