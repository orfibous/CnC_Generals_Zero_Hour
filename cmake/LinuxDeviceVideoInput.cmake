# Linux native FFmpeg VideoPlayer, SDL2/SDL3 Keyboard & Mouse, and LinuxMain runtime.

set(_linux_video_input_sources
    "${code_dir}/GameEngineDevice/Source/VideoDevice/FFmpeg/FFmpegVideoPlayer.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/GameClient/SDLKeyboard.cpp"
    "${code_dir}/GameEngineDevice/Source/LinuxDevice/GameClient/SDLMouse.cpp"
    "${code_dir}/Main/LinuxMain.cpp"
)

add_library(${prefix}_linux_video_input STATIC ${_linux_video_input_sources})

target_include_directories(${prefix}_linux_video_input PUBLIC
    "${code_dir}/GameEngineDevice/Include"
    "${code_dir}/Main"
)

target_compile_definitions(${prefix}_linux_video_input PRIVATE
    CNC_LINUX_MAIN_NO_ENTRY=1
)

target_link_libraries(${prefix}_linux_video_input
    PUBLIC
        ${prefix}_gameengine_client
        ${prefix}_gameengine_common
    PRIVATE
        PkgConfig::FFMPEG
)

if(TARGET SDL3::SDL3)
    target_link_libraries(${prefix}_linux_video_input PRIVATE SDL3::SDL3)
    target_compile_definitions(${prefix}_linux_video_input PUBLIC CNC_HAVE_SDL3=1)
elseif(TARGET SDL2::SDL2)
    target_link_libraries(${prefix}_linux_video_input PRIVATE SDL2::SDL2)
    target_compile_definitions(${prefix}_linux_video_input PUBLIC CNC_HAVE_SDL2=1)
endif()

target_compile_options(${prefix}_linux_video_input PRIVATE
    -ffunction-sections
    -fdata-sections
)

if(BUILD_TESTING)
    add_executable(${prefix}_test_video_input tests/test_video_input.cpp)
    target_link_libraries(${prefix}_test_video_input PRIVATE
        ${prefix}_linux_video_input
        "$<LINK_GROUP:RESCAN,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common>"
        PkgConfig::FFMPEG
    )
    target_link_options(${prefix}_test_video_input PRIVATE -Wl,--gc-sections)
    add_test(NAME ${prefix}_test_video_input COMMAND ${prefix}_test_video_input)
    set_tests_properties(${prefix}_test_video_input PROPERTIES TIMEOUT 30)
endif()
