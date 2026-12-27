cmake_minimum_required(VERSION 3.16)
project(OpenModManTsc VERSION 0.1.0 LANGUAGES C CXX)

option(OM_BUILD_TESTS "Build the Open Mod Manager fixture tests" ON)
option(OM_BUILD_WXGUI "Build the initial wxWidgets GUI porting target" OFF)
option(OM_ENABLE_ZLIB "Enable deflate archives through zlib" ON)
option(OM_ENABLE_LZMA "Enable LZMA/XZ archives through liblzma" ON)
option(OM_ENABLE_ZSTD "Enable Zstandard archives through libzstd" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(OM_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/OmUtil
    ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty
)

add_library(omm_thirdparty STATIC
    3rdparty/pugixml/pugixml.cpp
    3rdparty/xxhash/xxhash.c
    plugins/md5/md5.c
)
target_include_directories(omm_thirdparty PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins
)

set(OM_MINIZIP_SOURCES
    3rdparty/minizip-ng/mz_crypt.c
    3rdparty/minizip-ng/mz_os.c
    3rdparty/minizip-ng/mz_strm.c
    3rdparty/minizip-ng/mz_strm_buf.c
    3rdparty/minizip-ng/mz_strm_mem.c
    3rdparty/minizip-ng/mz_strm_split.c
    3rdparty/minizip-ng/mz_zip.c
    3rdparty/minizip-ng/mz_zip_rw.c
)
if(WIN32)
    list(APPEND OM_MINIZIP_SOURCES
        3rdparty/minizip-ng/mz_os_win32.c
        3rdparty/minizip-ng/mz_strm_os_win32.c
    )
else()
    list(APPEND OM_MINIZIP_SOURCES
        3rdparty/minizip-ng/mz_os_posix.c
        3rdparty/minizip-ng/mz_strm_os_posix.c
    )
endif()

add_library(omm_minizip STATIC ${OM_MINIZIP_SOURCES})
target_include_directories(omm_minizip PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty)
target_compile_definitions(omm_minizip PUBLIC MZ_ZIP_NO_CRYPTO MZ_ZIP_NO_ENCRYPTION)
set_target_properties(omm_minizip PROPERTIES C_EXTENSIONS ON)

if(OM_ENABLE_ZLIB)
    find_package(ZLIB REQUIRED)
    target_sources(omm_minizip PRIVATE 3rdparty/minizip-ng/mz_strm_zlib.c)
    target_compile_definitions(omm_minizip PUBLIC HAVE_ZLIB ZLIB_COMPAT)
    target_link_libraries(omm_minizip PUBLIC ZLIB::ZLIB)
endif()
if(OM_ENABLE_LZMA)
    find_package(LibLZMA REQUIRED)
    target_sources(omm_minizip PRIVATE 3rdparty/minizip-ng/mz_strm_lzma.c)
    target_compile_definitions(omm_minizip PUBLIC HAVE_LZMA)
    target_link_libraries(omm_minizip PUBLIC LibLZMA::LibLZMA)
endif()
if(OM_ENABLE_ZSTD)
    find_path(OM_ZSTD_INCLUDE_DIR zstd.h)
    find_library(OM_ZSTD_LIBRARY zstd)
    if(NOT OM_ZSTD_INCLUDE_DIR OR NOT OM_ZSTD_LIBRARY)
        message(FATAL_ERROR "OM_ENABLE_ZSTD requires the zstd development headers and library")
    endif()
    target_sources(omm_minizip PRIVATE 3rdparty/minizip-ng/mz_strm_zstd.c)
    target_compile_definitions(omm_minizip PUBLIC HAVE_ZSTD)
    target_include_directories(omm_minizip PUBLIC ${OM_ZSTD_INCLUDE_DIR})
    target_link_libraries(omm_minizip PUBLIC ${OM_ZSTD_LIBRARY})
endif()

add_library(omm_core STATIC
    src/OmVersion.cpp
    src/OmXmlConf.cpp
    src/OmArchive.cpp
    src/OmUtil/OmUtilErr.cpp
    src/OmUtil/OmUtilHsh.cpp
    src/OmUtil/OmUtilPkg.cpp
    src/OmUtil/OmUtilPort.cpp
    src/OmUtil/OmUtilUnicode.cpp
)
target_include_directories(omm_core PUBLIC ${OM_INCLUDE_DIRS})
target_link_libraries(omm_core PUBLIC omm_thirdparty omm_minizip)

if(WIN32)
    target_sources(omm_core PRIVATE
        src/OmUtil/OmUtilStr.cpp
        src/OmUtil/OmUtilFs.cpp
    )
    target_link_libraries(omm_core PUBLIC advapi32 shell32 shlwapi)
else()
    target_sources(omm_core PRIVATE
        src/OmUtil/OmUtilStrPosix.cpp
        src/OmUtil/OmUtilFsPosix.cpp
    )
endif()

if(MSVC)
    target_compile_options(omm_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(omm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(OM_BUILD_WXGUI)
    find_package(wxWidgets REQUIRED COMPONENTS core base)
    include(${wxWidgets_USE_FILE})
    add_executable(openmodman-wx app/wx_main.cpp)
    target_link_libraries(openmodman-wx PRIVATE omm_core ${wxWidgets_LIBRARIES})
endif()

include(CTest)
if(BUILD_TESTING AND OM_BUILD_TESTS)
    add_executable(omm_port_tests tests/omm_port_tests.cpp)
    target_link_libraries(omm_port_tests PRIVATE omm_core)
    add_test(NAME omm_port_tests COMMAND omm_port_tests)
endif()
