# Common runtime sources from GameEngine.dsp; retain the legacy project unchanged.
set(gameengine_common_sources
    "${code_dir}/GameEngine/Source/Common/Thing/DrawModule.cpp"
    "${code_dir}/GameEngine/Source/Common/Thing/Module.cpp"
    "${code_dir}/GameEngine/Source/Common/Thing/ModuleFactory.cpp"
    "${code_dir}/GameEngine/Source/Common/Thing/Thing.cpp"
    "${code_dir}/GameEngine/Source/Common/Thing/ThingFactory.cpp"
    "${code_dir}/GameEngine/Source/Common/Thing/ThingTemplate.cpp"
    "${code_dir}/GameEngine/Source/Common/System/SaveGame/GameState.cpp"
    "${code_dir}/GameEngine/Source/Common/System/SaveGame/GameStateMap.cpp"
    "${code_dir}/GameEngine/Source/Common/System/ArchiveFile.cpp"
    "${code_dir}/GameEngine/Source/Common/System/ArchiveFileSystem.cpp"
    "${code_dir}/GameEngine/Source/Common/System/AsciiString.cpp"
    "${code_dir}/GameEngine/Source/Common/System/BuildAssistant.cpp"
    "${code_dir}/GameEngine/Source/Common/System/CDManager.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Compression.cpp"
    "${code_dir}/GameEngine/Source/Common/System/CopyProtection.cpp"
    "${code_dir}/GameEngine/Source/Common/System/CriticalSection.cpp"
    "${code_dir}/GameEngine/Source/Common/System/DataChunk.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Debug.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Directory.cpp"
    "${code_dir}/GameEngine/Source/Common/System/DisabledTypes.cpp"
    "${code_dir}/GameEngine/Source/Common/System/encrypt.cpp"
    "${code_dir}/GameEngine/Source/Common/System/File.cpp"
    "${code_dir}/GameEngine/Source/Common/System/FileSystem.cpp"
    "${code_dir}/GameEngine/Source/Common/System/FunctionLexicon.cpp"
    "${code_dir}/GameEngine/Source/Common/System/GameCommon.cpp"
    "${code_dir}/GameEngine/Source/Common/System/GameMemory.cpp"
    "${code_dir}/GameEngine/Source/Common/System/GameType.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Geometry.cpp"
    "${code_dir}/GameEngine/Source/Common/System/KindOf.cpp"
    "${code_dir}/GameEngine/Source/Common/System/List.cpp"
    "${code_dir}/GameEngine/Source/Common/System/LocalFile.cpp"
    "${code_dir}/GameEngine/Source/Common/System/LocalFileSystem.cpp"
    "${code_dir}/GameEngine/Source/Common/System/MemoryInit.cpp"
    "${code_dir}/GameEngine/Source/Common/System/ObjectStatusTypes.cpp"
    "${code_dir}/GameEngine/Source/Common/System/QuickTrig.cpp"
    "${code_dir}/GameEngine/Source/Common/System/QuotedPrintable.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Radar.cpp"
    "${code_dir}/GameEngine/Source/Common/System/RAMFile.cpp"
    "${code_dir}/GameEngine/Source/Common/System/registry.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Snapshot.cpp"
    "${code_dir}/GameEngine/Source/Common/System/StackDump.cpp"
    "${code_dir}/GameEngine/Source/Common/System/StreamingArchiveFile.cpp"
    "${code_dir}/GameEngine/Source/Common/System/String.cpp"
    "${code_dir}/GameEngine/Source/Common/System/SubsystemInterface.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Trig.cpp"
    "${code_dir}/GameEngine/Source/Common/System/UnicodeString.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Upgrade.cpp"
    "${code_dir}/GameEngine/Source/Common/System/Xfer.cpp"
    "${code_dir}/GameEngine/Source/Common/System/XferCRC.cpp"
    "${code_dir}/GameEngine/Source/Common/System/XferLoad.cpp"
    "${code_dir}/GameEngine/Source/Common/System/XferSave.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INI.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIAiData.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIAnimation.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIAudioEventInfo.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INICommandButton.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INICommandSet.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIControlBarScheme.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INICrate.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIDamageFX.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIDrawGroupInfo.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIGameData.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIMapCache.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIMapData.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIMappedImage.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIMiscAudio.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIModel.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIMultiplayer.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIObject.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIParticleSys.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INISpecialPower.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INITerrain.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INITerrainBridge.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INITerrainRoad.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIUpgrade.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIVideo.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIWater.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIWeapon.cpp"
    "${code_dir}/GameEngine/Source/Common/INI/INIWebpageURL.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/AudioEventRTS.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/AudioRequest.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/DynamicAudioEventInfo.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/GameAudio.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/GameMusic.cpp"
    "${code_dir}/GameEngine/Source/Common/Audio/GameSounds.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/AcademyStats.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/ActionManager.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Energy.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Handicap.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/MissionStats.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Money.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Player.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/PlayerList.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/PlayerTemplate.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/ProductionPrerequisite.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/ResourceGatheringManager.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Science.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/ScoreKeeper.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/SpecialPower.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/Team.cpp"
    "${code_dir}/GameEngine/Source/Common/RTS/TunnelTracker.cpp"
    "${code_dir}/GameEngine/Source/Common/Bezier/BezFwdIterator.cpp"
    "${code_dir}/GameEngine/Source/Common/Bezier/BezierSegment.cpp"
    "${code_dir}/GameEngine/Source/Common/BitFlags.cpp"
    "${code_dir}/GameEngine/Source/Common/CommandLine.cpp"
    "${code_dir}/GameEngine/Source/Common/crc.cpp"
    "${code_dir}/GameEngine/Source/Common/CRCDebug.cpp"
    "${code_dir}/GameEngine/Source/Common/DamageFX.cpp"
    "${code_dir}/GameEngine/Source/Common/Dict.cpp"
    "${code_dir}/GameEngine/Source/Common/DiscreteCircle.cpp"
    "${code_dir}/GameEngine/Source/Common/GameEngine.cpp"
    "${code_dir}/GameEngine/Source/Common/GameLOD.cpp"
    "${code_dir}/GameEngine/Source/Common/GameMain.cpp"
    "${code_dir}/GameEngine/Source/Common/GlobalData.cpp"
    "${code_dir}/GameEngine/Source/Common/Language.cpp"
    "${code_dir}/GameEngine/Source/Common/MessageStream.cpp"
    "${code_dir}/GameEngine/Source/Common/MiniLog.cpp"
    "${code_dir}/GameEngine/Source/Common/MultiplayerSettings.cpp"
    "${code_dir}/GameEngine/Source/Common/NameKeyGenerator.cpp"
    "${code_dir}/GameEngine/Source/Common/PartitionSolver.cpp"
    "${code_dir}/GameEngine/Source/Common/PerfTimer.cpp"
    "${code_dir}/GameEngine/Source/Common/RandomValue.cpp"
    "${code_dir}/GameEngine/Source/Common/Recorder.cpp"
    "${code_dir}/GameEngine/Source/Common/SkirmishBattleHonors.cpp"
    "${code_dir}/GameEngine/Source/Common/StateMachine.cpp"
    "${code_dir}/GameEngine/Source/Common/StatsCollector.cpp"
    "${code_dir}/GameEngine/Source/Common/TerrainTypes.cpp"
    "${code_dir}/GameEngine/Source/Common/UserPreferences.cpp"
    "${code_dir}/GameEngine/Source/Common/version.cpp"
)
# Base Generals has neither the Zero Hour dynamic-audio extension nor its
# AcademyStats/ObjectStatusTypes sources. Keep the remaining .dsp list intact.
if(prefix STREQUAL "gen")
    list(FILTER gameengine_common_sources EXCLUDE REGEX "/(AcademyStats|DynamicAudioEventInfo|ObjectStatusTypes)\\.cpp$")
endif()
add_library(${prefix}_gameengine_common STATIC ${gameengine_common_sources})

target_include_directories(${prefix}_gameengine_common PUBLIC
    "${code_dir}/GameEngine/Include"
    "${code_dir}/GameEngine/Include/Precompiled"
    "${code_dir}/Libraries/Include"
    "${code_dir}/Libraries/Source/Compression"
    "${code_dir}/Libraries/Source/WWVegas"
    "${code_dir}/Libraries/Source/WWVegas/WW3D2"
    "${code_dir}/GameEngineDevice/Include")
target_link_libraries(${prefix}_gameengine_common PUBLIC
    ${prefix}_compression ${prefix}_wwlib ${prefix}_wwdebug ${prefix}_wwmath
    ${prefix}_wwsaveload ${prefix}_wwutil cnc_platform)
target_precompile_headers(${prefix}_gameengine_common PRIVATE
    "${code_dir}/GameEngine/Include/Precompiled/PreRTS.h")

# Legacy INI field tables intentionally store offsets into inherited data classes.
target_compile_options(${prefix}_gameengine_common PRIVATE -ffunction-sections -fdata-sections -Wno-invalid-offsetof)

if(BUILD_TESTING)
    add_executable(${prefix}_test_common tests/test_common.cpp)
    target_link_libraries(${prefix}_test_common PRIVATE ${prefix}_gameengine_common)
    if(prefix STREQUAL "gen")
        target_compile_definitions(${prefix}_test_common PRIVATE CNC_TEST_GENERALS=1)
    endif()
    # Clang 21 -O2 -g emits _vtable$ relocations in .debug_addr for GC'd functions;
    # strip debug sections on partial-engine --gc-sections unit tests so GNU ld.bfd links cleanly.
    target_link_options(${prefix}_test_common PRIVATE
        -Wl,--gc-sections
        $<$<AND:$<CXX_COMPILER_ID:Clang>,$<NOT:$<CONFIG:Debug>>>:-Wl,--strip-debug>)
    add_test(NAME ${prefix}_test_common COMMAND ${prefix}_test_common)
    set_tests_properties(${prefix}_test_common PROPERTIES TIMEOUT 30)
endif()

if(prefix STREQUAL "zh" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineLogic.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineLogic.cmake")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineNetwork.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineNetwork.cmake")
endif()
if(prefix STREQUAL "zh" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineClient.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GameEngineClient.cmake")
endif()

if(TARGET ${prefix}_gameengine_logic AND TARGET ${prefix}_gameengine_client AND TARGET ${prefix}_gameengine_network)
    add_library(${prefix}_gameengine INTERFACE)
    target_link_libraries(${prefix}_gameengine INTERFACE
        "$<LINK_GROUP:RESCAN,${prefix}_gameengine_client,${prefix}_gameengine_logic,${prefix}_gameengine_network,${prefix}_gameengine_common,${prefix}_compression,${prefix}_compression_eac,${prefix}_wwutil,${prefix}_wwsaveload,${prefix}_wwmath,${prefix}_wwlib,${prefix}_wwdebug,cnc_platform>"
    )
endif()
