cmake_minimum_required(VERSION 3.16)
project(OpenModManTsc VERSION 0.1.0 LANGUAGES C CXX)

option(OM_BUILD_TESTS "Build the Open Mod Manager fixture tests" ON)
option(OM_BUILD_WXGUI "Build the initial wxWidgets GUI porting target" OFF)
option(OM_ENABLE_ZLIB "Enable deflate archives through zlib" ON)
option(OM_ENABLE_LZMA "Enable LZMA/XZ archives through liblzma" ON)
option(OM_ENABLE_ZSTD "Enable Zstandard archives through libzstd" ON)
option(OM_ENABLE_IMAGE "Enable image/thumbnail support (jpeg, png, gif codecs)" ON)
option(OM_ENABLE_NET "Enable networking through libcurl (repository queries and downloads)" OFF)

# Tell vcpkg to install the curl feature when networking is enabled.
# Must be set before project() so the toolchain sees it during manifest install.
if(OM_ENABLE_NET)
    set(VCPKG_MANIFEST_FEATURES "networking")
endif()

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
    src/OmModPack.cpp
    src/OmModPset.cpp
    src/OmModChan.cpp
    src/OmModHub.cpp
    src/OmModMan.cpp
    src/OmConnect.cpp
    src/OmUtil/OmUtilErr.cpp
    src/OmUtil/OmUtilHsh.cpp
    src/OmUtil/OmUtilPkg.cpp
    src/OmUtil/OmUtilPort.cpp
    src/OmUtil/OmUtilUnicode.cpp
    src/OmUtil/OmUtilB64.cpp
    src/OmUtil/OmUtilZip.cpp
)
target_include_directories(omm_core PUBLIC ${OM_INCLUDE_DIRS})
target_link_libraries(omm_core PUBLIC omm_thirdparty omm_minizip)

if(OM_ENABLE_IMAGE)
    target_sources(omm_core PRIVATE
        src/OmImage.cpp
        src/OmUtil/OmUtilImg.cpp
        src/OmNetRepo.cpp
        src/OmNetPack.cpp
        3rdparty/png/png.c
        3rdparty/png/pngerror.c
        3rdparty/png/pngget.c
        3rdparty/png/pngmem.c
        3rdparty/png/pngpread.c
        3rdparty/png/pngread.c
        3rdparty/png/pngrio.c
        3rdparty/png/pngrtran.c
        3rdparty/png/pngrutil.c
        3rdparty/png/pngset.c
        3rdparty/png/pngtrans.c
        3rdparty/png/pngwio.c
        3rdparty/png/pngwrite.c
        3rdparty/png/pngwtran.c
        3rdparty/png/pngwutil.c
        3rdparty/gif/dgif_lib.c
        3rdparty/gif/egif_lib.c
        3rdparty/gif/gif_err.c
        3rdparty/gif/gif_font.c
        3rdparty/gif/gif_hash.c
        3rdparty/gif/gifalloc.c
        3rdparty/gif/openbsd-reallocarray.c
        3rdparty/jpeg/jaricom.c
        3rdparty/jpeg/jcapimin.c
        3rdparty/jpeg/jcapistd.c
        3rdparty/jpeg/jcarith.c
        3rdparty/jpeg/jccoefct.c
        3rdparty/jpeg/jccolor.c
        3rdparty/jpeg/jcdctmgr.c
        3rdparty/jpeg/jchuff.c
        3rdparty/jpeg/jcinit.c
        3rdparty/jpeg/jcmainct.c
        3rdparty/jpeg/jcmarker.c
        3rdparty/jpeg/jcmaster.c
        3rdparty/jpeg/jcomapi.c
        3rdparty/jpeg/jcparam.c
        3rdparty/jpeg/jcprepct.c
        3rdparty/jpeg/jcsample.c
        3rdparty/jpeg/jctrans.c
        3rdparty/jpeg/jdapimin.c
        3rdparty/jpeg/jdapistd.c
        3rdparty/jpeg/jdarith.c
        3rdparty/jpeg/jdatadst.c
        3rdparty/jpeg/jdatasrc.c
        3rdparty/jpeg/jdcoefct.c
        3rdparty/jpeg/jdcolor.c
        3rdparty/jpeg/jddctmgr.c
        3rdparty/jpeg/jdhuff.c
        3rdparty/jpeg/jdinput.c
        3rdparty/jpeg/jdmainct.c
        3rdparty/jpeg/jdmarker.c
        3rdparty/jpeg/jdmaster.c
        3rdparty/jpeg/jdmerge.c
        3rdparty/jpeg/jdpostct.c
        3rdparty/jpeg/jdsample.c
        3rdparty/jpeg/jdtrans.c
        3rdparty/jpeg/jerror.c
        3rdparty/jpeg/jfdctflt.c
        3rdparty/jpeg/jfdctfst.c
        3rdparty/jpeg/jfdctint.c
        3rdparty/jpeg/jidctflt.c
        3rdparty/jpeg/jidctfst.c
        3rdparty/jpeg/jidctint.c
        3rdparty/jpeg/jmemmgr.c
        3rdparty/jpeg/jmemnobs.c
        3rdparty/jpeg/jquant1.c
        3rdparty/jpeg/jquant2.c
        3rdparty/jpeg/jutils.c
        3rdparty/jpeg/transupp.c
    )
else()
    target_compile_definitions(omm_core PUBLIC OM_IMAGE_STUB)
endif()

if(OM_ENABLE_NET)
    find_package(CURL REQUIRED)
    target_compile_definitions(omm_core PUBLIC OM_ENABLE_NET)
    target_link_libraries(omm_core PUBLIC CURL::libcurl)
endif()

if(WIN32)
    target_sources(omm_core PRIVATE
        src/OmDirNotify.cpp
        src/OmUtil/OmUtilStr.cpp
        src/OmUtil/OmUtilFs.cpp
    )
    target_link_libraries(omm_core PUBLIC advapi32 shell32 shlwapi)
else()
    target_sources(omm_core PRIVATE
        src/OmDirNotifyPosix.cpp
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
