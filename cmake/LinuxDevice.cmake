# Unified Phase 4 LinuxDevice target (LinuxGameEngine + FS + Audio + Video + Input + Main runtime)
add_library(${prefix}_linux_device STATIC
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxGameEngine.cpp"
)
target_include_directories(${prefix}_linux_device PUBLIC
    "${code_dir}/GameEngineDevice/Include"
    "${code_dir}/Main"
    "${code_dir}"
)
target_link_libraries(${prefix}_linux_device PUBLIC
    "$<LINK_GROUP:RESCAN,${prefix}_linux_fs,${prefix}_openal_audio,${prefix}_linux_video_input,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common,${prefix}_compression,${prefix}_compression_eac,${prefix}_wwutil,${prefix}_wwsaveload,${prefix}_wwmath,${prefix}_wwlib,${prefix}_wwdebug,cnc_platform>"
)
target_precompile_headers(${prefix}_linux_device REUSE_FROM ${prefix}_gameengine_common)
target_compile_options(${prefix}_linux_device PRIVATE
    -ffunction-sections -fdata-sections -Wno-invalid-offsetof
)

if(BUILD_TESTING)
    add_executable(${prefix}_test_phase4_integration tests/test_phase4_integration.cpp)
    target_link_libraries(${prefix}_test_phase4_integration PRIVATE ${prefix}_linux_device)
    target_link_options(${prefix}_test_phase4_integration PRIVATE -Wl,--gc-sections)
    add_test(NAME ${prefix}_test_phase4_integration COMMAND ${prefix}_test_phase4_integration)
    set_tests_properties(${prefix}_test_phase4_integration PROPERTIES TIMEOUT 30)
endif()
