cmake_minimum_required(VERSION 3.16)
project(OpenModManTsc VERSION 0.1.0 LANGUAGES C CXX)

option(OMTSC_BUILD_TESTS "Build the OpenModManTsc tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(omtsc_thirdparty STATIC
    3rdparty/pugixml/pugixml.cpp
    3rdparty/xxhash/xxhash.c
)
target_include_directories(omtsc_thirdparty PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty
)
set_target_properties(omtsc_thirdparty PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(OMTSC_PUGI_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/include/tsc/PugiNarrowConfig.h")
if(MSVC)
    set(OMTSC_PUGI_FORCE_INCLUDE "/FI${OMTSC_PUGI_CONFIG}")
else()
    set(OMTSC_PUGI_FORCE_INCLUDE -include ${OMTSC_PUGI_CONFIG})
endif()
target_compile_options(omtsc_thirdparty PRIVATE ${OMTSC_PUGI_FORCE_INCLUDE})

add_library(omtsc_core STATIC
    src/tsc/Util.cpp
    src/tsc/Model.cpp
    src/tsc/UnicodeCaseFold.cpp
    src/tsc/Hashing.cpp
    src/tsc/Snapshot.cpp
    src/tsc/Store.cpp
    src/tsc/Manifest.cpp
    src/tsc/Journal.cpp
    src/tsc/Manager.cpp
)
target_include_directories(omtsc_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(omtsc_core PUBLIC omtsc_thirdparty)
target_compile_options(omtsc_core PRIVATE ${OMTSC_PUGI_FORCE_INCLUDE})
if(MSVC)
    target_compile_options(omtsc_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(omtsc_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(openmodman-tsc app/tsc_main.cpp)
target_link_libraries(openmodman-tsc PRIVATE omtsc_core)
if(MINGW)
    target_compile_options(openmodman-tsc PRIVATE -municode)
    target_link_options(openmodman-tsc PRIVATE -municode)
endif()

include(CTest)
if(BUILD_TESTING AND OMTSC_BUILD_TESTS)
    add_executable(omtsc_tests tests/tsc_tests.cpp)
    target_link_libraries(omtsc_tests PRIVATE omtsc_core)
    add_test(NAME omtsc_tests COMMAND omtsc_tests)
    add_test(NAME omtsc_cli_help COMMAND openmodman-tsc help)
endif()
