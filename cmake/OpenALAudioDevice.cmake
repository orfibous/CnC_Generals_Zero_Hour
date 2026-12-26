# OpenAL Soft + FFmpeg audio device backend for Linux native port.

if(OpenAL_FOUND AND FFMPEG_FOUND)
    add_library(${prefix}_openal_audio STATIC
        "${code_dir}/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioDecoder.cpp"
        "${code_dir}/GameEngineDevice/Source/OpenALAudioDevice/OpenALAudioManager.cpp"
    )
    target_include_directories(${prefix}_openal_audio PUBLIC
        "${code_dir}/GameEngineDevice/Include"
    )
    target_link_libraries(${prefix}_openal_audio
        PUBLIC
            ${prefix}_gameengine_common
        PRIVATE
            OpenAL::OpenAL
            PkgConfig::FFMPEG
    )
    target_compile_options(${prefix}_openal_audio PRIVATE
        -ffunction-sections
        -fdata-sections
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-sign-compare
        -Wno-reorder
        -Wno-ignored-qualifiers
    )

    if(BUILD_TESTING)
        add_executable(${prefix}_test_openal_audio tests/test_openal_audio.cpp)
        target_link_libraries(${prefix}_test_openal_audio PRIVATE
            ${prefix}_openal_audio
            ${prefix}_gameengine_common
        )
        target_link_options(${prefix}_test_openal_audio PRIVATE -Wl,--gc-sections)
        add_test(NAME ${prefix}_test_openal_audio COMMAND ${prefix}_test_openal_audio)
        set_tests_properties(${prefix}_test_openal_audio PROPERTIES TIMEOUT 30)
    endif()
else()
    message(STATUS "Skipping ${prefix}_openal_audio (OpenAL_FOUND=${OpenAL_FOUND}, FFMPEG_FOUND=${FFMPEG_FOUND})")
endif()
