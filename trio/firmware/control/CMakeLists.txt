# Two builds from one file:
#   tests on a computer:  cmake -B build/host && cmake --build build/host
#   the board:            cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../../firmware/board/arm-gcc.cmake
cmake_minimum_required(VERSION 3.20)
project(trio_control C ASM)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
# Shared with OpenOPC Light: reports, the clock and the arithmetic of the air sensors
get_filename_component(LIGHT ${CMAKE_SOURCE_DIR}/../../../firmware ABSOLUTE)

add_library(core OBJECT core/air.c core/battery.c core/bias.c core/cooling.c core/permit.c core/control.c core/lasers.c core/settings.c
  ../common/link.c ${LIGHT}/core/clock.c ${LIGHT}/core/outside.c ${LIGHT}/core/wires.c ${LIGHT}/core/report.c ${LIGHT}/core/sensors.c)
target_include_directories(core PUBLIC core ../common ${LIGHT}/core)
target_compile_options(core PRIVATE -Wall -Wextra)

if(CMAKE_CROSSCOMPILING)
  include(board/board.cmake)
else()
  enable_testing()
  add_compile_options(-Wall -Wextra)
  include_directories(core ../common ${LIGHT}/core ${LIGHT}/tests)
  add_executable(test_control tests/test_control.c tests/sim_lasers.c tests/sim_power.c ${LIGHT}/tests/sim_wire.c)
  target_compile_definitions(test_control PRIVATE SIM_WIRE_ONLY)
  target_link_libraries(test_control core m)
  add_executable(test_lasers tests/test_lasers.c tests/sim_lasers.c core/lasers.c ${LIGHT}/core/sensors.c)
  target_link_libraries(test_lasers m)
  function(parts name)
    foreach(p ${ARGN})
      add_test(NAME ${name}.${p} COMMAND ${name} ${p})
    endforeach()
  endfunction()
  target_sources(core PRIVATE core/keep.c)
  parts(test_control parts first_start whole_day cover_open faults supply fan battery button remembered autostart guide random)
  parts(test_lasers starting cover faults hold no_trap_signal red_threshold stray_light focus_and_test supply
        random1 random2 random3)
endif()
