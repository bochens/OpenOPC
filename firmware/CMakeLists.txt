# Two builds from one file:
#   tests on a computer:  cmake -B build/host && cmake --build build/host
#   the board:            cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=board/arm-gcc.cmake
cmake_minimum_required(VERSION 3.20)
project(openopc_firmware C ASM)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# FatFs (the BSD-like license of its author ChaN) writes files on the memory card.
include(FetchContent)
FetchContent_Declare(fatfs GIT_REPOSITORY https://github.com/STMicroelectronics/stm32-mw-fatfs
  GIT_TAG r0.16_stm32cube_20261120 GIT_SHALLOW ON SOURCE_SUBDIR none)
FetchContent_MakeAvailable(fatfs)
add_library(files OBJECT ${fatfs_SOURCE_DIR}/source/ff.c)
target_include_directories(files PUBLIC core SYSTEM PUBLIC ${fatfs_SOURCE_DIR}/source)
target_compile_definitions(files PUBLIC FILE_DATES=1) # the board has a clock

file(GLOB CORE CONFIGURE_DEPENDS core/*.c)
add_library(core OBJECT ${CORE})
target_include_directories(core PUBLIC core)
target_link_libraries(core PUBLIC files)
target_compile_options(core PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion)

if(CMAKE_CROSSCOMPILING)
  include(board/board.cmake)
else()
  enable_testing()
  find_library(M m)
  add_library(sim OBJECT tests/signal.c tests/sim_board.c tests/sim_card.c tests/sim_wire.c)
  target_include_directories(sim PUBLIC tests)
  target_link_libraries(sim PUBLIC core)
  add_compile_options(-Wall -Wextra)

  add_executable(test_units tests/test_units.c core/config.c core/laser.c core/sensors.c
    core/sizing.c core/response_table.c core/pump.c core/offset.c core/report.c core/clock.c
    core/outside.c core/wires.c tests/sim_wire.c)
  target_include_directories(test_units PRIVATE core tests)
  target_compile_options(test_units PRIVATE -fsanitize=address,undefined)
  target_link_options(test_units PRIVATE -fsanitize=address,undefined)
  target_link_libraries(test_units m)
  add_test(NAME units COMMAND test_units)

  # Each part is its own test, so ctest -j can run them side by side.
  function(parts name)
    add_executable(${name} tests/${name}.c)
    target_link_libraries(${name} core sim files m)
    foreach(p ${ARGN})
      add_test(NAME ${name}.${p} COMMAND ${name} ${p})
    endforeach()
  endfunction()
  parts(test_detector sizes wrong_table small quiet swings still crowded speeds spikes jumps relearn raw)
  parts(test_laser starting cover stuck_switch remembered current limits jumper temperature
        resistor stray trap_monitor trap_steps hold hold_misled random1 random2 random3 random4)
  parts(test_instrument measuring opened_early noisy zero faults outside lights lines slow_usb card card_trouble busy_stop clock autostart)

  add_executable(simulate tests/simulate.c)
  target_link_libraries(simulate core sim files m)
endif()
