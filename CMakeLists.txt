cmake_minimum_required(VERSION 3.21)
project(Signal21 CXX)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redistributable needed
set(SDK "${CMAKE_SOURCE_DIR}/SDK")

# Signal21.asi: the plugin
add_library(Signal21 SHARED src/patrol.cpp)
set_target_properties(Signal21 PROPERTIES SUFFIX ".asi")
target_include_directories(Signal21 PRIVATE "${SDK}/inc")
target_link_libraries(Signal21 PRIVATE "${SDK}/lib/ViceHook.lib")
target_compile_definitions(Signal21 PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(Signal21 PRIVATE /W4 /WX /utf-8 /EHsc)

# patroltest: the same source run against a stand-in game (test/sim.cpp), no GTA needed
add_executable(patroltest test/sim.cpp)
target_include_directories(patroltest PRIVATE "${SDK}/inc" src)
target_compile_definitions(patroltest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN VICEHOOK_BUILDING
  "NATIVES_H=\"${SDK}/inc/natives.h\"")
target_compile_options(patroltest PRIVATE /W4 /wd4310 /utf-8 /EHsc /Zi)
target_link_options(patroltest PRIVATE /DEBUG)

# LooksTest.asi: shows the suspects' outfits, to describe them in data.h. Only built when asked for by name.
add_library(LooksTest SHARED EXCLUDE_FROM_ALL tools/looks/looks.cpp)
set_target_properties(LooksTest PROPERTIES SUFFIX ".asi")
target_include_directories(LooksTest PRIVATE "${SDK}/inc" src)
target_link_libraries(LooksTest PRIVATE "${SDK}/lib/ViceHook.lib")
target_compile_definitions(LooksTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(LooksTest PRIVATE /W3 /utf-8 /EHsc)

# CuffTest.asi: finds how officer and suspect stand in the handcuffing. Only built when asked for by name.
add_library(CuffTest SHARED EXCLUDE_FROM_ALL tools/cuff/cuff.cpp)
set_target_properties(CuffTest PROPERTIES SUFFIX ".asi")
target_include_directories(CuffTest PRIVATE "${SDK}/inc" src)
target_link_libraries(CuffTest PRIVATE "${SDK}/lib/ViceHook.lib")
target_compile_definitions(CuffTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS CUFF_FILE="${CMAKE_SOURCE_DIR}/build/cuff.txt")
target_compile_options(CuffTest PRIVATE /W3 /utf-8 /EHsc)

# GateTest.asi: finds the gates at the stations and what opens them. Only built when asked for by name.
add_library(GateTest SHARED EXCLUDE_FROM_ALL tools/gate/gate.cpp)
set_target_properties(GateTest PROPERTIES SUFFIX ".asi")
target_include_directories(GateTest PRIVATE "${SDK}/inc" src)
target_link_libraries(GateTest PRIVATE "${SDK}/lib/ViceHook.lib")
target_compile_definitions(GateTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS GATE_FILE="${CMAKE_SOURCE_DIR}/build/gate.txt")
target_compile_options(GateTest PRIVATE /W3 /utf-8 /EHsc)
