cmake_minimum_required(VERSION 3.18)
project(BulkySID LANGUAGES CXX)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/instruments.cpp
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-instruments.py
            ${CMAKE_CURRENT_BINARY_DIR}/instruments.cpp
    DEPENDS scripts/make-instruments.py
    VERBATIM)

add_library(resid STATIC
    external/resid/envelope.cc external/resid/extfilt.cc external/resid/filter.cc
    external/resid/pot.cc external/resid/sid.cc external/resid/voice.cc external/resid/wave.cc
    external/resid/wave6581_PST.cc external/resid/wave6581_PS_.cc external/resid/wave6581_P_T.cc
    external/resid/wave6581__ST.cc external/resid/wave8580_PST.cc external/resid/wave8580_PS_.cc
    external/resid/wave8580_P_T.cc external/resid/wave8580__ST.cc)
target_include_directories(resid SYSTEM PUBLIC external/resid)
target_compile_features(resid PUBLIC cxx_std_17)

add_library(bulkysid
    src/asid.cpp src/midi.cpp src/panel.cpp src/patch.cpp src/resid_backend.cpp src/storage.cpp src/synth.cpp
    src/sysex.cpp src/workstation.cpp ${CMAKE_CURRENT_BINARY_DIR}/instruments.cpp)
target_include_directories(bulkysid PUBLIC src)
target_link_libraries(bulkysid PUBLIC resid)
if(MSVC)
    target_compile_options(bulkysid PRIVATE /W4)
else()
    target_compile_options(bulkysid PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(bulkysid-checks tests/test.cpp)
    target_include_directories(bulkysid-checks PRIVATE platform/pi)
    target_link_libraries(bulkysid-checks PRIVATE bulkysid)
    add_test(NAME bulkysid-checks COMMAND bulkysid-checks)
endif()
