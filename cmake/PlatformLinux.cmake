# Platform configuration and Linux native dependency discovery for C&C Generals / Zero Hour

if(NOT UNIX OR APPLE)
    message(WARNING "This CMake configuration is primarily tailored for Linux native porting.")
endif()

find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
find_package(PkgConfig QUIET)

# Optional / staged Linux replacement libraries for legacy Win32/proprietary SDKs
find_package(OpenGL QUIET)
find_package(Vulkan QUIET)
find_package(OpenAL QUIET)
find_package(SDL3 QUIET)
if(NOT SDL3_FOUND)
    find_package(SDL2 QUIET)
endif()

if(PkgConfig_FOUND)
    pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET libavcodec libavformat libavutil libswresample)
    pkg_check_modules(FREETYPE QUIET IMPORTED_TARGET freetype2)
    pkg_check_modules(FONTCONFIG QUIET IMPORTED_TARGET fontconfig)
    pkg_check_modules(EPOXY QUIET IMPORTED_TARGET epoxy)
endif()

# Common interface target for Linux porting flags
add_library(cnc_linux_common INTERFACE)

target_compile_features(cnc_linux_common INTERFACE cxx_std_17)

target_compile_definitions(cnc_linux_common INTERFACE
    $<$<CONFIG:Debug>:_DEBUG>
    $<$<NOT:$<CONFIG:Debug>>:NDEBUG>
    CNC_PLATFORM_LINUX=1
)

# Legacy codebase compatibility flags (tighten progressively per ported module)
target_compile_options(cnc_linux_common INTERFACE
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-unknown-pragmas>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-multichar>
    $<$<COMPILE_LANGUAGE:C>:-Wno-unknown-pragmas>
)

target_link_libraries(cnc_linux_common INTERFACE Threads::Threads)

# Helper to print a concise dependency & porting status summary during configure
function(cnc_print_config_summary)
    message(STATUS "")
    message(STATUS "=== C&C Generals / Zero Hour (Linux Native Port) ===")
    message(STATUS "  Compiler          : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
    message(STATUS "  Architecture      : ${CMAKE_SYSTEM_PROCESSOR} (${CMAKE_SIZEOF_VOID_P} byte pointers)")
    message(STATUS "  Build type        : ${CMAKE_BUILD_TYPE}")
    message(STATUS "  Zero Hour (MD)    : ${CNC_BUILD_ZERO_HOUR}")
    message(STATUS "  Generals (Base)   : ${CNC_BUILD_GENERALS}")
    message(STATUS "  Tools             : ${CNC_BUILD_TOOLS}")
    message(STATUS "--- Linux Native Dependencies ---")
    message(STATUS "  ZLIB (replaces bundled ZLib)    : FOUND (${ZLIB_VERSION_STRING})")
    if(SDL3_FOUND)
        message(STATUS "  SDL (window/input replacement)  : FOUND (SDL3)")
    elseif(SDL2_FOUND)
        message(STATUS "  SDL (window/input replacement)  : FOUND (SDL2)")
    else()
        message(STATUS "  SDL (window/input replacement)  : NOT FOUND (install libsdl2-dev or libsdl3-dev)")
    endif()
    message(STATUS "  OpenGL (DX8 renderer candidate) : ${OpenGL_FOUND}")
    message(STATUS "  Vulkan (DX8 renderer candidate) : ${Vulkan_FOUND}")
    message(STATUS "  OpenAL (Miles audio candidate)  : ${OpenAL_FOUND}")
    message(STATUS "  FFmpeg (Bink video candidate)   : ${FFMPEG_FOUND}")
    message(STATUS "====================================================")
    message(STATUS "")
endfunction()
