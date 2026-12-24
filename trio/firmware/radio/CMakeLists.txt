# The radio chip of Trio, an ESP32-C3-WROOM-02U. Built with ESP-IDF 6.1:
#   idf.py set-target esp32c3 && idf.py build && idf.py merge-bin
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(radio)
