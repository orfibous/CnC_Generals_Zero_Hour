# Linux runtime W3DDevice library (runtime .cpp sources from GameEngineDevice.dsp
# + W3DLinuxGameEngine) and the full Linux native RTS executable (${prefix}_rts).

set(ged_dir "${code_dir}/GameEngineDevice")

# The two games have different runtime source lists; retain their .dsp manifests.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ged_dir}/GameEngineDevice.dsp")
file(STRINGS "${ged_dir}/GameEngineDevice.dsp" _w3d_project_sources
    REGEX "^SOURCE=.*W3DDevice.*[.]cpp$")
set(_w3d_sources)
foreach(_source IN LISTS _w3d_project_sources)
    string(REPLACE "SOURCE=." "${ged_dir}" _source "${_source}")
    string(REPLACE "\\" "/" _source "${_source}")
    list(APPEND _w3d_sources "${_source}")
endforeach()
list(LENGTH _w3d_sources _w3d_source_count)
message(STATUS "${prefix}_w3ddevice: ${_w3d_source_count} project sources + Linux engine bridge")
add_library(${prefix}_w3ddevice STATIC ${_w3d_sources}
    "${ged_dir}/Source/LinuxDevice/Common/W3DLinuxGameEngine.cpp")

set(_w3d_optional_shade)
if(TARGET ${prefix}_wwshade)
    list(APPEND _w3d_optional_shade ${prefix}_wwshade)
endif()

target_include_directories(${prefix}_w3ddevice PUBLIC
    "${ged_dir}/Include"
    "${code_dir}/Main"
    "${code_dir}/GameEngine/Include"
    "${code_dir}/GameEngine/Include/Precompiled"
    "${code_dir}/Libraries/Include"
    "${code_dir}/Libraries/Source/WWVegas"
    "${code_dir}/Libraries/Source/WWVegas/WW3D2"
    "${code_dir}/Libraries/Source/WWVegas/WWLib"
    "${code_dir}/Libraries/Source/WWVegas/WWDebug"
    "${code_dir}/Libraries/Source/WWVegas/WWMath"
    "${code_dir}/Libraries/Source/WWVegas/WWSaveLoad"
)

if(TARGET ${prefix}_wwshade)
    target_include_directories(${prefix}_w3ddevice PUBLIC
        "${code_dir}/Libraries/Source/WWVegas/wwshade")
endif()

target_link_libraries(${prefix}_w3ddevice PUBLIC
    ${prefix}_ww3d2
    ${_w3d_optional_shade}
    ${prefix}_linux_device
    cnc_render_backend
)

target_compile_options(${prefix}_w3ddevice PRIVATE
    -ffunction-sections
    -fdata-sections
    -Wno-invalid-offsetof
    -Wno-write-strings
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-reorder
    -Wno-switch
)

# Static runtime libraries are mutually dependent; optional wwshade belongs to ZH.
set(_rts_runtime_libraries
    ${prefix}_w3ddevice ${prefix}_linux_device ${prefix}_linux_fs
    ${prefix}_openal_audio ${prefix}_linux_video_input
    ${prefix}_gameengine_client ${prefix}_gameengine_logic
    ${prefix}_gameengine_network ${prefix}_gameengine_common
    ${prefix}_ww3d2 ${_w3d_optional_shade} ${prefix}_wwutil
    ${prefix}_wwsaveload ${prefix}_wwmath ${prefix}_wwlib ${prefix}_wwdebug
    ${prefix}_compression ${prefix}_compression_eac cnc_render_backend cnc_platform)
list(JOIN _rts_runtime_libraries "," _rts_runtime_group)

# ------------------------------------------------------------------------------
# Complete Linux native RTS executable (${prefix}_rts)
# ------------------------------------------------------------------------------
add_executable(${prefix}_rts
    "${code_dir}/Main/LinuxMain.cpp"
)

target_compile_definitions(${prefix}_rts PRIVATE
    CNC_LINUX_MAIN_ENTRY_ONLY=1
)

target_include_directories(${prefix}_rts PRIVATE
    "${code_dir}/Main"
    "${ged_dir}/Include"
    "${code_dir}/GameEngine/Include"
    "${code_dir}/GameEngine/Include/Precompiled"
    "${code_dir}/Libraries/Include"
)

target_link_libraries(${prefix}_rts PRIVATE
    "$<LINK_GROUP:RESCAN,${_rts_runtime_group}>"
    ZLIB::ZLIB
    OpenAL::OpenAL
    PkgConfig::FFMPEG
    PkgConfig::FREETYPE
    PkgConfig::FONTCONFIG
    PkgConfig::EPOXY
    Threads::Threads
    ${CMAKE_DL_LIBS}
)

if(TARGET OpenGL::GL)
    target_link_libraries(${prefix}_rts PRIVATE OpenGL::GL)
endif()
if(TARGET SDL3::SDL3)
    target_link_libraries(${prefix}_rts PRIVATE SDL3::SDL3)
elseif(TARGET SDL2::SDL2)
    target_link_libraries(${prefix}_rts PRIVATE SDL2::SDL2)
endif()

# ------------------------------------------------------------------------------
# Phase 5 Exit Gate CTests (${prefix}_test_w3ddevice & ${prefix}_test_rts_binary)
# ------------------------------------------------------------------------------
if(BUILD_TESTING)
    add_executable(${prefix}_test_w3ddevice
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_w3ddevice.cpp"
    )
    target_compile_definitions(${prefix}_test_w3ddevice PRIVATE
        CNC_TEST_BASE_GENERALS=$<STREQUAL:${prefix},gen>)
    target_link_libraries(${prefix}_test_w3ddevice PRIVATE
        "$<LINK_GROUP:RESCAN,${_rts_runtime_group}>"
        ZLIB::ZLIB
        OpenAL::OpenAL
        PkgConfig::FFMPEG
        PkgConfig::FREETYPE
        PkgConfig::FONTCONFIG
        PkgConfig::EPOXY
        Threads::Threads
        ${CMAKE_DL_LIBS}
    )
    if(TARGET OpenGL::GL)
        target_link_libraries(${prefix}_test_w3ddevice PRIVATE OpenGL::GL)
    endif()
    if(TARGET SDL3::SDL3)
        target_link_libraries(${prefix}_test_w3ddevice PRIVATE SDL3::SDL3)
    elseif(TARGET SDL2::SDL2)
        target_link_libraries(${prefix}_test_w3ddevice PRIVATE SDL2::SDL2)
    endif()
    add_test(NAME ${prefix}_test_w3ddevice COMMAND ${prefix}_test_w3ddevice)
    set_tests_properties(${prefix}_test_w3ddevice PROPERTIES TIMEOUT 30)

    add_test(NAME ${prefix}_test_rts_binary
        COMMAND $<TARGET_FILE:${prefix}_rts> --version
    )
    set_tests_properties(${prefix}_test_rts_binary PROPERTIES TIMEOUT 30)

    # Phase 7 Exit Gate CTest (4K / Widescreen & Modern Graphics Settings)
    add_executable(${prefix}_test_phase7_4k_modern
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_phase7_4k_modern.cpp"
    )
    target_link_libraries(${prefix}_test_phase7_4k_modern PRIVATE
        "$<LINK_GROUP:RESCAN,${_rts_runtime_group}>"
        ZLIB::ZLIB
        OpenAL::OpenAL
        PkgConfig::FFMPEG
        PkgConfig::FREETYPE
        PkgConfig::FONTCONFIG
        PkgConfig::EPOXY
        Threads::Threads
        ${CMAKE_DL_LIBS}
    )
    if(TARGET OpenGL::GL)
        target_link_libraries(${prefix}_test_phase7_4k_modern PRIVATE OpenGL::GL)
    endif()
    if(TARGET SDL3::SDL3)
        target_link_libraries(${prefix}_test_phase7_4k_modern PRIVATE SDL3::SDL3)
    elseif(TARGET SDL2::SDL2)
        target_link_libraries(${prefix}_test_phase7_4k_modern PRIVATE SDL2::SDL2)
    endif()
    add_test(NAME ${prefix}_test_phase7_4k_modern COMMAND ${prefix}_test_phase7_4k_modern)
    set_tests_properties(${prefix}_test_phase7_4k_modern PROPERTIES TIMEOUT 30)
endif()
