# GameNetwork runtime library for Zero Hour and Base Generals.
# Both legacy .dsp files list the same 30 LAN/Core + browser sources below.
# The 19 GameSpy SDK sources are replaced by one offline stub when disabled.
# Included from cmake/GameEngine.cmake with ${prefix} and ${code_dir} set.

option(CNC_ENABLE_GAMESPY "Enable legacy GameSpy online SDK integration" OFF)

set(gamenetwork_dir "${code_dir}/GameEngine/Source/GameNetwork")

set(gamenetwork_sources
    "${gamenetwork_dir}/Connection.cpp"
    "${gamenetwork_dir}/ConnectionManager.cpp"
    "${gamenetwork_dir}/DisconnectManager.cpp"
    "${gamenetwork_dir}/DownloadManager.cpp"
    "${gamenetwork_dir}/FileTransfer.cpp"
    "${gamenetwork_dir}/FirewallHelper.cpp"
    "${gamenetwork_dir}/FrameData.cpp"
    "${gamenetwork_dir}/FrameDataManager.cpp"
    "${gamenetwork_dir}/FrameMetrics.cpp"
    "${gamenetwork_dir}/GameInfo.cpp"
    "${gamenetwork_dir}/GameMessageParser.cpp"
    "${gamenetwork_dir}/GUIUtil.cpp"
    "${gamenetwork_dir}/IPEnumeration.cpp"
    "${gamenetwork_dir}/LANAPI.cpp"
    "${gamenetwork_dir}/LANAPICallbacks.cpp"
    "${gamenetwork_dir}/LANAPIhandlers.cpp"
    "${gamenetwork_dir}/LANGameInfo.cpp"
    "${gamenetwork_dir}/NAT.cpp"
    "${gamenetwork_dir}/NetCommandList.cpp"
    "${gamenetwork_dir}/NetCommandMsg.cpp"
    "${gamenetwork_dir}/NetCommandRef.cpp"
    "${gamenetwork_dir}/NetCommandWrapperList.cpp"
    "${gamenetwork_dir}/NetMessageStream.cpp"
    "${gamenetwork_dir}/NetPacket.cpp"
    "${gamenetwork_dir}/Network.cpp"
    "${gamenetwork_dir}/NetworkUtil.cpp"
    "${gamenetwork_dir}/Transport.cpp"
    "${gamenetwork_dir}/udp.cpp"
    "${gamenetwork_dir}/User.cpp"
    "${gamenetwork_dir}/WOLBrowser/WebBrowser.cpp"
)

if(CNC_ENABLE_GAMESPY)
    list(APPEND gamenetwork_sources
        "${gamenetwork_dir}/GameSpy.cpp"
        "${gamenetwork_dir}/GameSpyChat.cpp"
        "${gamenetwork_dir}/GameSpyGP.cpp"
        "${gamenetwork_dir}/GameSpyGameInfo.cpp"
        "${gamenetwork_dir}/GameSpyOverlay.cpp"
        "${gamenetwork_dir}/GameSpyPersistentStorage.cpp"
        "${gamenetwork_dir}/GameSpy/Chat.cpp"
        "${gamenetwork_dir}/GameSpy/GSConfig.cpp"
        "${gamenetwork_dir}/GameSpy/LadderDefs.cpp"
        "${gamenetwork_dir}/GameSpy/LobbyUtils.cpp"
        "${gamenetwork_dir}/GameSpy/MainMenuUtils.cpp"
        "${gamenetwork_dir}/GameSpy/PeerDefs.cpp"
        "${gamenetwork_dir}/GameSpy/StagingRoomGameInfo.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/BuddyThread.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/GameResultsThread.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/PeerThread.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/PersistentStorageThread.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/PingThread.cpp"
        "${gamenetwork_dir}/GameSpy/Thread/ThreadUtils.cpp"
    )
else()
    list(APPEND gamenetwork_sources
        "${gamenetwork_dir}/GameSpyLinuxStubs.cpp"
    )
endif()

add_library(${prefix}_gameengine_network STATIC ${gamenetwork_sources})
target_link_libraries(${prefix}_gameengine_network PUBLIC ${prefix}_gameengine_common)
target_precompile_headers(${prefix}_gameengine_network PRIVATE
    "${code_dir}/GameEngine/Include/Precompiled/PreRTS.h")
target_compile_options(${prefix}_gameengine_network PRIVATE
    -ffunction-sections -fdata-sections -Wno-invalid-offsetof)

if(CNC_ENABLE_GAMESPY)
    target_compile_definitions(${prefix}_gameengine_network PUBLIC CNC_ENABLE_GAMESPY=1)
endif()

if(BUILD_TESTING)
    add_executable(${prefix}_test_network tests/test_network.cpp)
    target_link_libraries(${prefix}_test_network PRIVATE
        ${prefix}_gameengine_network ${prefix}_gameengine_common)
    target_link_options(${prefix}_test_network PRIVATE
        -Wl,--gc-sections
        $<$<AND:$<CXX_COMPILER_ID:Clang>,$<NOT:$<CONFIG:Debug>>>:-Wl,--strip-debug>)
    add_test(NAME ${prefix}_test_network COMMAND ${prefix}_test_network)
    set_tests_properties(${prefix}_test_network PROPERTIES TIMEOUT 30)
endif()
