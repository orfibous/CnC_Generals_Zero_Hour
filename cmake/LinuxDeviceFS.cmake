# Linux native filesystem, EA BIG archive, CDManager stub, and OSDisplay backend.
add_library(${prefix}_linux_fs STATIC
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxLocalFile.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxLocalFileSystem.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxBIGFile.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxBIGFileSystem.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxCDManager.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/Common/LinuxOSDisplay.cpp"
)

target_include_directories(${prefix}_linux_fs PUBLIC
    "${code_dir}/GameEngineDevice/Include"
)

target_link_libraries(${prefix}_linux_fs PUBLIC
    ${prefix}_gameengine_common
)

target_compile_options(${prefix}_linux_fs PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-sign-compare
    -ffunction-sections
    -fdata-sections
)

if(BUILD_TESTING)
    add_executable(${prefix}_test_linux_fs tests/test_linux_fs.cpp)
    target_link_libraries(${prefix}_test_linux_fs PRIVATE
        ${prefix}_linux_fs
        ${prefix}_gameengine_common
    )
    target_link_options(${prefix}_test_linux_fs PRIVATE
        -Wl,--gc-sections
        $<$<AND:$<CXX_COMPILER_ID:Clang>,$<NOT:$<CONFIG:Debug>>>:-Wl,--strip-debug>)
    target_compile_options(${prefix}_test_linux_fs PRIVATE
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-sign-compare
    )
    add_test(NAME ${prefix}_test_linux_fs COMMAND ${prefix}_test_linux_fs)
    set_tests_properties(${prefix}_test_linux_fs PROPERTIES TIMEOUT 30)
endif()
