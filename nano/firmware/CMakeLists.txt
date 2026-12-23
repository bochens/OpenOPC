# Two builds from one file:
#   tests on a computer:  cmake -B build/host && cmake --build build/host
#   the board:            cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../firmware/board/arm-gcc.cmake
cmake_minimum_required(VERSION 3.20)
project(openopc_nano_firmware C ASM)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Counting is shared with OpenOPC Light. design.h replaces Light's numbers.
set(LIGHT ${CMAKE_SOURCE_DIR}/../../firmware)
set(SHARED ${LIGHT}/core/detector.c ${LIGHT}/core/capture.c ${LIGHT}/core/sizing.c
  ${LIGHT}/core/offset.c ${LIGHT}/core/report.c ${LIGHT}/core/cover_log.c
  ${LIGHT}/core/mass.c)
file(GLOB CORE CONFIGURE_DEPENDS core/*.c)
add_library(core OBJECT ${CORE} ${SHARED})
target_include_directories(core PUBLIC core ${LIGHT}/core)
target_compile_options(core PUBLIC -include ${CMAKE_SOURCE_DIR}/core/design.h
  PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion)

if(CMAKE_CROSSCOMPILING)
  include(board/board.cmake)
else()
  enable_testing()
  find_library(M m)
  add_library(sim OBJECT tests/sim_board.c ${LIGHT}/tests/signal.c)
  target_include_directories(sim PUBLIC tests ${LIGHT}/tests)
  target_link_libraries(sim PUBLIC core)
  add_compile_options(-Wall -Wextra)

  # Each part is its own test, so ctest -j can run them side by side.
  function(parts name)
    add_executable(${name} tests/${name}.c)
    target_link_libraries(${name} core sim m)
    foreach(p ${ARGN})
      add_test(NAME ${name}.${p} COMMAND ${name} ${p})
    endforeach()
  endfunction()
  parts(test_laser starting lid loop_is_free stuck_switch new_board lines current limits warmth
        misled stray focus_and_test random1 random2 random3 random4)
  parts(test_instrument measuring opened_early room_air air warm_sizes two_ports lines memory mass)
endif()
