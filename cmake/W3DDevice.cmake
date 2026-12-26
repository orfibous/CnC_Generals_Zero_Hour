# Linux runtime W3DDevice library (91 runtime .cpp sources from GameEngineDevice.dsp
# + W3DLinuxGameEngine) and the full Linux native RTS executable (${prefix}_rts).

set(ged_dir "${code_dir}/GameEngineDevice")
set(w3d_src "${ged_dir}/Source/W3DDevice")

add_library(${prefix}_w3ddevice STATIC
    # GameLogic (3)
    "${w3d_src}/GameLogic/W3DGameLogic.cpp"
    "${w3d_src}/GameLogic/W3DGhostObject.cpp"
    "${w3d_src}/GameLogic/W3DTerrainLogic.cpp"

    # Common (5)
    "${w3d_src}/Common/Thing/W3DModuleFactory.cpp"
    "${w3d_src}/Common/Thing/W3DThingFactory.cpp"
    "${w3d_src}/Common/System/W3DFunctionLexicon.cpp"
    "${w3d_src}/Common/System/W3DRadar.cpp"
    "${w3d_src}/Common/W3DConvert.cpp"

    # GameClient / Drawable / Draw (19)
    "${w3d_src}/GameClient/Drawable/Draw/W3DDebrisDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DDefaultDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DDependencyModelDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DLaserDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DModelDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DOverlordAircraftDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DOverlordTankDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DOverlordTruckDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DPoliceCarDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DProjectileStreamDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DPropDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DRopeDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DScienceModelDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DSupplyDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DTankDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DTankTruckDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DTracerDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DTreeDraw.cpp"
    "${w3d_src}/GameClient/Drawable/Draw/W3DTruckDraw.cpp"

    # GameClient / GUI (17)
    "${w3d_src}/GameClient/GUI/Gadget/W3DCheckBox.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DComboBox.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DHorizontalSlider.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DListBox.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DProgressBar.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DPushButton.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DRadioButton.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DStaticText.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DTabControl.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DTextEntry.cpp"
    "${w3d_src}/GameClient/GUI/Gadget/W3DVerticalSlider.cpp"
    "${w3d_src}/GameClient/GUI/GUICallbacks/W3DMainMenu.cpp"
    "${w3d_src}/GameClient/GUI/GUICallbacks/W3DControlBar.cpp"
    "${w3d_src}/GameClient/GUI/GUICallbacks/W3DMOTD.cpp"
    "${w3d_src}/GameClient/GUI/W3DGameFont.cpp"
    "${w3d_src}/GameClient/GUI/W3DGameWindow.cpp"
    "${w3d_src}/GameClient/GUI/W3DGameWindowManager.cpp"

    # GameClient / Water (2)
    "${w3d_src}/GameClient/Water/W3DWater.cpp"
    "${w3d_src}/GameClient/Water/W3DWaterTracks.cpp"

    # GameClient / Shadow (4)
    "${w3d_src}/GameClient/Shadow/W3DBufferManager.cpp"
    "${w3d_src}/GameClient/Shadow/W3DProjectedShadow.cpp"
    "${w3d_src}/GameClient/Shadow/W3DShadow.cpp"
    "${w3d_src}/GameClient/Shadow/W3DVolumetricShadow.cpp"

    # GameClient / Core & Terrain (41)
    "${w3d_src}/GameClient/BaseHeightMap.cpp"
    "${w3d_src}/GameClient/camerashakesystem.cpp"
    "${w3d_src}/GameClient/FlatHeightMap.cpp"
    "${w3d_src}/GameClient/HeightMap.cpp"
    "${w3d_src}/GameClient/TerrainTex.cpp"
    "${w3d_src}/GameClient/TileData.cpp"
    "${w3d_src}/GameClient/W3DAssetManager.cpp"
    "${w3d_src}/GameClient/W3DAssetManagerExposed.cpp"
    "${w3d_src}/GameClient/W3DBibBuffer.cpp"
    "${w3d_src}/GameClient/W3DBridgeBuffer.cpp"
    "${w3d_src}/GameClient/W3DCustomEdging.cpp"
    "${w3d_src}/GameClient/W3DDebugDisplay.cpp"
    "${w3d_src}/GameClient/W3DDebugIcons.cpp"
    "${w3d_src}/GameClient/W3DDisplay.cpp"
    "${w3d_src}/GameClient/W3DDisplayString.cpp"
    "${w3d_src}/GameClient/W3DDisplayStringManager.cpp"
    "${w3d_src}/GameClient/W3DDynamicLight.cpp"
    "${w3d_src}/GameClient/W3DFileSystem.cpp"
    "${w3d_src}/GameClient/W3DGameClient.cpp"
    "${w3d_src}/GameClient/W3DGranny.cpp"
    "${w3d_src}/GameClient/W3DInGameUI.cpp"
    "${w3d_src}/GameClient/W3DMouse.cpp"
    "${w3d_src}/GameClient/W3DParticleSys.cpp"
    "${w3d_src}/GameClient/W3DPoly.cpp"
    "${w3d_src}/GameClient/W3DPropBuffer.cpp"
    "${w3d_src}/GameClient/W3DRoadBuffer.cpp"
    "${w3d_src}/GameClient/W3DScene.cpp"
    "${w3d_src}/GameClient/W3DShaderManager.cpp"
    "${w3d_src}/GameClient/W3DShroud.cpp"
    "${w3d_src}/GameClient/W3DSmudge.cpp"
    "${w3d_src}/GameClient/W3DSnow.cpp"
    "${w3d_src}/GameClient/W3DStatusCircle.cpp"
    "${w3d_src}/GameClient/W3DTerrainBackground.cpp"
    "${w3d_src}/GameClient/W3DTerrainTracks.cpp"
    "${w3d_src}/GameClient/W3DTerrainVisual.cpp"
    "${w3d_src}/GameClient/W3DTreeBuffer.cpp"
    "${w3d_src}/GameClient/W3DVideoBuffer.cpp"
    "${w3d_src}/GameClient/W3DView.cpp"
    "${w3d_src}/GameClient/W3dWaypointBuffer.cpp"
    "${w3d_src}/GameClient/W3DWebBrowser.cpp"
    "${w3d_src}/GameClient/WorldHeightMap.cpp"

    # Linux W3D GameEngine bridge
    "${ged_dir}/Source/LinuxDevice/Common/W3DLinuxGameEngine.cpp"
)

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
    "${code_dir}/Libraries/Source/WWVegas/wwshade"
)

target_link_libraries(${prefix}_w3ddevice PUBLIC
    ${prefix}_ww3d2
    ${prefix}_wwshade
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
    "$<LINK_GROUP:RESCAN,${prefix}_w3ddevice,${prefix}_linux_device,${prefix}_linux_fs,${prefix}_openal_audio,${prefix}_linux_video_input,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common,${prefix}_ww3d2,${prefix}_wwshade,${prefix}_wwutil,${prefix}_wwsaveload,${prefix}_wwmath,${prefix}_wwlib,${prefix}_wwdebug,${prefix}_compression,${prefix}_compression_eac,cnc_render_backend,cnc_platform>"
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
    target_link_libraries(${prefix}_test_w3ddevice PRIVATE
        "$<LINK_GROUP:RESCAN,${prefix}_w3ddevice,${prefix}_linux_device,${prefix}_linux_fs,${prefix}_openal_audio,${prefix}_linux_video_input,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common,${prefix}_ww3d2,${prefix}_wwshade,${prefix}_wwutil,${prefix}_wwsaveload,${prefix}_wwmath,${prefix}_wwlib,${prefix}_wwdebug,${prefix}_compression,${prefix}_compression_eac,cnc_render_backend,cnc_platform>"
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
        "$<LINK_GROUP:RESCAN,${prefix}_w3ddevice,${prefix}_linux_device,${prefix}_linux_fs,${prefix}_openal_audio,${prefix}_linux_video_input,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common,${prefix}_ww3d2,${prefix}_wwshade,${prefix}_wwutil,${prefix}_wwsaveload,${prefix}_wwmath,${prefix}_wwlib,${prefix}_wwdebug,${prefix}_compression,${prefix}_compression_eac,cnc_render_backend,cnc_platform>"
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
