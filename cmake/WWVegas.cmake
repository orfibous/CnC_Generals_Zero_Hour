# Linux runtime WWVegas libraries. Original DSP projects remain the source-list reference.
set(wwvegas_dir "${code_dir}/Libraries/Source/WWVegas")
set(wwlib_dir "${wwvegas_dir}/WWLib")
set(wwdebug_dir "${wwvegas_dir}/WWDebug")
add_library(${prefix}_wwdebug STATIC
    "${wwdebug_dir}/wwdebug.cpp" "${wwdebug_dir}/wwmemlog.cpp" "${wwdebug_dir}/wwprofile.cpp")
# Excluded DSP sources: ddraw, dsurface, Except, keyboard, LaunchWeb, msgloop,
# WWCOMUtil, rcfile, mono, _mono, jshell, wwfont, convert, _convert, blit,
# xsurface, pcx, tgatodxt. These legacy files remain intact.
add_library(${prefix}_wwlib STATIC
    "${wwlib_dir}/b64pipe.cpp"
    "${wwlib_dir}/b64straw.cpp"
    "${wwlib_dir}/base64.cpp"
    "${wwlib_dir}/blowfish.cpp"
    "${wwlib_dir}/buff.cpp"
    "${wwlib_dir}/bufffile.cpp"
    "${wwlib_dir}/chunkio.cpp"
    "${wwlib_dir}/cpudetect.cpp"
    "${wwlib_dir}/crc.cpp"
    "${wwlib_dir}/cstraw.cpp"
    "${wwlib_dir}/data.cpp"
    "${wwlib_dir}/ffactory.cpp"
    "${wwlib_dir}/gcd_lcm.cpp"
    "${wwlib_dir}/hash.cpp"
    "${wwlib_dir}/hsv.cpp"
    "${wwlib_dir}/ini.cpp"
    "${wwlib_dir}/int.cpp"
    "${wwlib_dir}/lcw.cpp"
    "${wwlib_dir}/load.cpp"
    "${wwlib_dir}/mpmath.cpp"
    "${wwlib_dir}/mpu.cpp"
    "${wwlib_dir}/multilist.cpp"
    "${wwlib_dir}/mutex.cpp"
    "${wwlib_dir}/nstrdup.cpp"
    "${wwlib_dir}/palette.cpp"
    "${wwlib_dir}/pipe.cpp"
    "${wwlib_dir}/pk.cpp"
    "${wwlib_dir}/ramfile.cpp"
    "${wwlib_dir}/random.cpp"
    "${wwlib_dir}/rawfile.cpp"
    "${wwlib_dir}/rc4.cpp"
    "${wwlib_dir}/readline.cpp"
    "${wwlib_dir}/realcrc.cpp"
    "${wwlib_dir}/refcount.cpp"
    "${wwlib_dir}/registry.cpp"
    "${wwlib_dir}/rgb.cpp"
    "${wwlib_dir}/rle.cpp"
    "${wwlib_dir}/rndstrng.cpp"
    "${wwlib_dir}/sampler.cpp"
    "${wwlib_dir}/sha.cpp"
    "${wwlib_dir}/slnode.cpp"
    "${wwlib_dir}/srandom.cpp"
    "${wwlib_dir}/stimer.cpp"
    "${wwlib_dir}/straw.cpp"
    "${wwlib_dir}/strtok_r.cpp"
    "${wwlib_dir}/systimer.cpp"
    "${wwlib_dir}/tagblock.cpp"
    "${wwlib_dir}/TARGA.CPP"
    "${wwlib_dir}/textfile.cpp"
    "${wwlib_dir}/thread.cpp"
    "${wwlib_dir}/trim.cpp"
    "${wwlib_dir}/vector.cpp"
    "${wwlib_dir}/widestring.cpp"
    "${wwlib_dir}/win.cpp"
    "${wwlib_dir}/wwfile.cpp"
    "${wwlib_dir}/wwstring.cpp"
    "${wwlib_dir}/xpipe.cpp"
    "${wwlib_dir}/xstraw.cpp"
)
# These runtime sources were added after the Base Generals WWLib release.
if(EXISTS "${wwlib_dir}/FastAllocator.cpp")
    target_sources(${prefix}_wwlib PRIVATE
        "${wwlib_dir}/argv.cpp" "${wwlib_dir}/FastAllocator.cpp"
        "${wwlib_dir}/mixfile.cpp" "${wwlib_dir}/verchk.cpp")
endif()
foreach(target ${prefix}_wwdebug ${prefix}_wwlib)
    target_include_directories(${target} PUBLIC
        "${wwlib_dir}" "${wwdebug_dir}" "${code_dir}/GameEngine/Include")
    target_link_libraries(${target} PUBLIC cnc_platform)
endforeach()
target_compile_definitions(${prefix}_wwdebug PUBLIC $<$<CONFIG:Debug>:WWDEBUG>)
target_link_libraries(${prefix}_wwlib PUBLIC ${prefix}_wwdebug)
# The optional profiler and memory log call WWLib file/allocator functions.
target_link_libraries(${prefix}_wwdebug PRIVATE ${prefix}_wwlib)
if(BUILD_TESTING)
    add_executable(${prefix}_test_wwlib
        tests/test_wwlib.cpp tests/wwvegas_test_hooks.cpp)
    if(EXISTS "${wwlib_dir}/FastAllocator.cpp")
        target_compile_definitions(${prefix}_test_wwlib PRIVATE CNC_HAVE_WWLIB_EXTENSIONS=1)
    endif()
    # Resolve every runtime object, including optional profiler/codec paths.
    target_link_libraries(${prefix}_test_wwlib PRIVATE
        "-Wl,--whole-archive" ${prefix}_wwlib ${prefix}_wwdebug "-Wl,--no-whole-archive" cnc_platform)
    add_test(NAME ${prefix}_test_wwlib COMMAND ${prefix}_test_wwlib)
    set_tests_properties(${prefix}_test_wwlib PROPERTIES TIMEOUT 30)
endif()

# Wave 2: complete DSP runtime source sets.
add_library(${prefix}_wwmath STATIC
    "${wwvegas_dir}/WWMath/aabox.cpp"
    "${wwvegas_dir}/WWMath/aabtreecull.cpp"
    "${wwvegas_dir}/WWMath/cardinalspline.cpp"
    "${wwvegas_dir}/WWMath/catmullromspline.cpp"
    "${wwvegas_dir}/WWMath/colmath.cpp"
    "${wwvegas_dir}/WWMath/colmathaabox.cpp"
    "${wwvegas_dir}/WWMath/colmathaabtri.cpp"
    "${wwvegas_dir}/WWMath/colmathfrustum.cpp"
    "${wwvegas_dir}/WWMath/colmathline.cpp"
    "${wwvegas_dir}/WWMath/colmathobbobb.cpp"
    "${wwvegas_dir}/WWMath/colmathobbox.cpp"
    "${wwvegas_dir}/WWMath/colmathobbtri.cpp"
    "${wwvegas_dir}/WWMath/colmathplane.cpp"
    "${wwvegas_dir}/WWMath/colmathsphere.cpp"
    "${wwvegas_dir}/WWMath/cullsys.cpp"
    "${wwvegas_dir}/WWMath/curve.cpp"
    "${wwvegas_dir}/WWMath/euler.cpp"
    "${wwvegas_dir}/WWMath/frustum.cpp"
    "${wwvegas_dir}/WWMath/gridcull.cpp"
    "${wwvegas_dir}/WWMath/hermitespline.cpp"
    "${wwvegas_dir}/WWMath/lineseg.cpp"
    "${wwvegas_dir}/WWMath/lookuptable.cpp"
    "${wwvegas_dir}/WWMath/matrix3.cpp"
    "${wwvegas_dir}/WWMath/matrix3d.cpp"
    "${wwvegas_dir}/WWMath/matrix4.cpp"
    "${wwvegas_dir}/WWMath/obbox.cpp"
    "${wwvegas_dir}/WWMath/ode.cpp"
    "${wwvegas_dir}/WWMath/pot.cpp"
    "${wwvegas_dir}/WWMath/quat.cpp"
    "${wwvegas_dir}/WWMath/tcbspline.cpp"
    "${wwvegas_dir}/WWMath/tri.cpp"
    "${wwvegas_dir}/WWMath/v3_rnd.cpp"
    "${wwvegas_dir}/WWMath/vehiclecurve.cpp"
    "${wwvegas_dir}/WWMath/vp.cpp"
    "${wwvegas_dir}/WWMath/wwmath.cpp"
)
target_include_directories(${prefix}_wwmath PUBLIC "${wwvegas_dir}/WWMath")
target_link_libraries(${prefix}_wwmath PUBLIC ${prefix}_wwlib)
add_library(${prefix}_wwsaveload STATIC
    "${wwvegas_dir}/WWSaveLoad/definition.cpp"
    "${wwvegas_dir}/WWSaveLoad/definitionfactory.cpp"
    "${wwvegas_dir}/WWSaveLoad/definitionfactorymgr.cpp"
    "${wwvegas_dir}/WWSaveLoad/definitionmgr.cpp"
    "${wwvegas_dir}/WWSaveLoad/parameter.cpp"
    "${wwvegas_dir}/WWSaveLoad/persistfactory.cpp"
    "${wwvegas_dir}/WWSaveLoad/pointerremap.cpp"
    "${wwvegas_dir}/WWSaveLoad/saveload.cpp"
    "${wwvegas_dir}/WWSaveLoad/saveloadstatus.cpp"
    "${wwvegas_dir}/WWSaveLoad/saveloadsubsystem.cpp"
    "${wwvegas_dir}/WWSaveLoad/twiddler.cpp"
    "${wwvegas_dir}/WWSaveLoad/wwsaveload.cpp"
)
target_include_directories(${prefix}_wwsaveload PUBLIC "${wwvegas_dir}/WWSaveLoad")
target_link_libraries(${prefix}_wwsaveload PUBLIC ${prefix}_wwlib)
add_library(${prefix}_wwutil STATIC
    "${wwvegas_dir}/Wwutil/mathutil.cpp"
    "${wwvegas_dir}/Wwutil/miscutil.cpp"
)
target_include_directories(${prefix}_wwutil PUBLIC "${wwvegas_dir}/Wwutil")
target_link_libraries(${prefix}_wwutil PUBLIC ${prefix}_wwlib)
# Prevent compiler-dependent fused operations in simulation-facing math.
target_compile_options(${prefix}_wwmath PUBLIC -ffp-contract=off)
target_link_libraries(${prefix}_wwmath PUBLIC ${prefix}_wwsaveload)
target_link_libraries(${prefix}_wwsaveload PUBLIC ${prefix}_wwmath)
target_link_libraries(${prefix}_wwutil PUBLIC ${prefix}_wwmath)
if(BUILD_TESTING)
    foreach(module wwmath wwsaveload)
        add_executable(${prefix}_test_${module}
            tests/test_${module}.cpp tests/wwvegas_test_hooks.cpp)
        if(prefix STREQUAL "gen")
            target_compile_definitions(${prefix}_test_${module} PRIVATE CNC_BASE_GENERALS=1)
        endif()
        # Whole-archive verifies that every DSP translation unit links.
        target_link_libraries(${prefix}_test_${module} PRIVATE
            "-Wl,--whole-archive" ${prefix}_wwmath ${prefix}_wwsaveload ${prefix}_wwutil
            "-Wl,--no-whole-archive" ${prefix}_wwlib cnc_platform)
        add_test(NAME ${prefix}_test_${module} COMMAND ${prefix}_test_${module})
        set_tests_properties(${prefix}_test_${module} PROPERTIES TIMEOUT 30)
    endforeach()
endif()
