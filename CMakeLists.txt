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

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PlatformLinux)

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
    endif()

    # Future porting stages (uncomment and implement incrementally):
    # 1. Platform abstraction layer (types, timing, filesystem, threading, sockets)
    # 2. WWDebug / WWLib / WWMath / WWSaveLoad / WWUtil
    # 3. Compression (wire EAC + system ZLIB + LZH replacement)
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
