cmake_minimum_required(VERSION 3.22)

project(CnC_Generals_Zero_Hour
    VERSION 0.1.0
    DESCRIPTION "Command & Conquer: Generals & Zero Hour - Linux Native Port"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Project options
option(CNC_BUILD_ZERO_HOUR "Enable Zero Hour (GeneralsMD) targets" ON)
option(CNC_BUILD_GENERALS "Enable base Generals (Generals) targets" OFF)
option(CNC_BUILD_TOOLS "Enable auxiliary tools under Code/Tools" OFF)
option(CNC_BUILD_PORTABLE_MODULES "Build already-portable core modules (e.g. EAC compression)" ON)

option(CNC_BUILD_GAMEENGINE "Build headless GameEngine modules" ON)

option(CNC_BUILD_WWVEGAS "Build WWVegas runtime libraries" ON)
option(CNC_BUILD_WW3D2 "Build WW3D2 renderer libraries" ON)

if(CNC_BUILD_WW3D2 AND NOT CNC_BUILD_WWVEGAS)
    message(FATAL_ERROR "CNC_BUILD_WW3D2 requires CNC_BUILD_WWVEGAS.")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PlatformLinux)
include(CTest)

target_include_directories(cnc_linux_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Include")
add_library(cnc_platform STATIC Platform/Source/PlatformCompat.cpp)
target_include_directories(cnc_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Include")
target_link_libraries(cnc_platform PUBLIC cnc_linux_common)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RenderBackend.cmake")
    include(RenderBackend)
endif()

if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cnc_check_includes
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_includes.py" --check)
    endif()
endif()

# ------------------------------------------------------------------------------
# Helper to define portable modules for either GeneralsMD or Generals
# ------------------------------------------------------------------------------
function(cnc_add_game_tree prefix root_dir)
    set(code_dir "${CMAKE_CURRENT_SOURCE_DIR}/${root_dir}/Code")

    if(CNC_BUILD_PORTABLE_MODULES)
        # EA Canada compression codecs (RefPack, Huffman, BTree)
        set(eac_dir "${code_dir}/Libraries/Source/Compression/EAC")
        add_library(${prefix}_compression_eac STATIC
            "${eac_dir}/btreeabout.cpp"
            "${eac_dir}/btreedecode.cpp"
            "${eac_dir}/btreeencode.cpp"
            "${eac_dir}/huffabout.cpp"
            "${eac_dir}/huffdecode.cpp"
            "${eac_dir}/huffencode.cpp"
            "${eac_dir}/refabout.cpp"
            "${eac_dir}/refdecode.cpp"
            "${eac_dir}/refencode.cpp"
        )
        target_include_directories(${prefix}_compression_eac PUBLIC "${eac_dir}")
        target_link_libraries(${prefix}_compression_eac PUBLIC cnc_linux_common)
        # Legacy C-style string literal / pointer casts inside EAC codecs
        target_compile_options(${prefix}_compression_eac PRIVATE
            -Wno-write-strings
            -Wno-unused-variable
            -Wno-unused-but-set-variable
            -Wno-sign-compare
        )
        add_library(${prefix}_compression STATIC
            "${code_dir}/Libraries/Source/Compression/CompressionManager.cpp")
        target_include_directories(${prefix}_compression PUBLIC
            "${code_dir}/Libraries/Include"
            "${code_dir}/Libraries/Source/Compression")
        target_compile_definitions(${prefix}_compression PRIVATE CNC_USE_SYSTEM_ZLIB=1)
        target_link_libraries(${prefix}_compression
            PUBLIC ${prefix}_compression_eac cnc_platform
            PRIVATE ZLIB::ZLIB)

        if(BUILD_TESTING)
            add_executable(${prefix}_test_basetype tests/test_basetype.cpp)
            target_include_directories(${prefix}_test_basetype PRIVATE "${code_dir}/Libraries/Include")
            target_link_libraries(${prefix}_test_basetype PRIVATE cnc_platform)
            add_test(NAME ${prefix}_test_basetype COMMAND ${prefix}_test_basetype)

            add_executable(${prefix}_test_compression tests/test_compression.cpp)
            target_link_libraries(${prefix}_test_compression PRIVATE ${prefix}_compression)
            add_test(NAME ${prefix}_test_compression COMMAND ${prefix}_test_compression)
        endif()
    endif()

    if(CNC_BUILD_WWVEGAS)
        include(WWVegas)
    endif()

    if(CNC_BUILD_GAMEENGINE)
        include(GameEngine)
    endif()

    if(CNC_BUILD_GAMEENGINE AND prefix STREQUAL "zh")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LinuxDeviceFS.cmake")
            include(LinuxDeviceFS)
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/OpenALAudioDevice.cmake")
            include(OpenALAudioDevice)
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LinuxDeviceVideoInput.cmake")
            include(LinuxDeviceVideoInput)
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LinuxDevice.cmake")
            include(LinuxDevice)
        endif()
    endif()

    if(CNC_BUILD_WW3D2)
        include(WW3D2)
    endif()

    if(CNC_BUILD_GAMEENGINE AND CNC_BUILD_WW3D2 AND prefix STREQUAL "zh")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/W3DDevice.cmake")
            include(W3DDevice)
        endif()
    endif()

    # Future porting stages (uncomment and implement incrementally):
    # 1. Platform abstraction layer (types, timing, filesystem, threading, sockets)
    # 2. WWDebug / WWLib / WWMath / WWSaveLoad / WWUtil
    # 3. Optional LZH replacement for legacy NOX streams
    # 4. WW3D2 renderer backend (DX8 -> OpenGL/Vulkan/bgfx/SDL_gpu)
    # 5. GameEngine (Common, GameLogic, GameClient, GameNetwork)
    # 6. GameEngineDevice (SDL2/SDL3 window+input, OpenAL audio, FFmpeg video, POSIX FS)
    # 7. Main executable (POSIX main entry point replacing WinMain.cpp)
endfunction()

if(CNC_BUILD_ZERO_HOUR)
    cnc_add_game_tree(zh "GeneralsMD")
endif()

if(CNC_BUILD_GENERALS)
    cnc_add_game_tree(gen "Generals")
endif()

cnc_print_config_summary()
