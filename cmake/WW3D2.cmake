# Linux runtime WW3D2 & wwshade libraries.
# Original DSP projects (ww3d2.dsp, wwshade.dsp) remain the source-list reference.

set(wwvegas_dir "${code_dir}/Libraries/Source/WWVegas")
set(ww3d2_dir "${wwvegas_dir}/WW3D2")
set(wwshade_dir "${wwvegas_dir}/wwshade")

if(NOT TARGET PkgConfig::FREETYPE)
    message(FATAL_ERROR "FreeType 2 (PkgConfig::FREETYPE) is required for WW3D2 font rasterization.")
endif()
if(NOT TARGET PkgConfig::FONTCONFIG)
    message(FATAL_ERROR "Fontconfig (PkgConfig::FONTCONFIG) is required for WW3D2 font discovery.")
endif()

# ------------------------------------------------------------------------------
# WW3D2 (103 Base Generals / 109 Zero Hour runtime DSP sources)
# ------------------------------------------------------------------------------
add_library(${prefix}_ww3d2 STATIC
    "${ww3d2_dir}/aabtree.cpp"
    "${ww3d2_dir}/aabtreebuilder.cpp"
    "${ww3d2_dir}/agg_def.cpp"
    "${ww3d2_dir}/animobj.cpp"
    "${ww3d2_dir}/assetmgr.cpp"
    "${ww3d2_dir}/bitmaphandler.cpp"
    "${ww3d2_dir}/bmp2d.cpp"
    "${ww3d2_dir}/boxrobj.cpp"
    "${ww3d2_dir}/bwrender.cpp"
    "${ww3d2_dir}/camera.cpp"
    "${ww3d2_dir}/collect.cpp"
    "${ww3d2_dir}/coltest.cpp"
    "${ww3d2_dir}/composite.cpp"
    "${ww3d2_dir}/dazzle.cpp"
    "${ww3d2_dir}/ddsfile.cpp"
    "${ww3d2_dir}/decalmsh.cpp"
    "${ww3d2_dir}/decalsys.cpp"
    "${ww3d2_dir}/distlod.cpp"
    "${ww3d2_dir}/dx8caps.cpp"
    "${ww3d2_dir}/dx8fvf.cpp"
    "${ww3d2_dir}/dx8indexbuffer.cpp"
    "${ww3d2_dir}/dx8polygonrenderer.cpp"
    "${ww3d2_dir}/dx8renderer.cpp"
    "${ww3d2_dir}/dx8texman.cpp"
    "${ww3d2_dir}/dx8vertexbuffer.cpp"
    "${ww3d2_dir}/dx8webbrowser.cpp"
    "${ww3d2_dir}/dx8wrapper.cpp"
    "${ww3d2_dir}/dynamesh.cpp"
    "${ww3d2_dir}/font3d.cpp"
    "${ww3d2_dir}/formconv.cpp"
    "${ww3d2_dir}/FramGrab.cpp"
    "${ww3d2_dir}/hanim.cpp"
    "${ww3d2_dir}/hanimmgr.cpp"
    "${ww3d2_dir}/hcanim.cpp"
    "${ww3d2_dir}/hlod.cpp"
    "${ww3d2_dir}/hmdldef.cpp"
    "${ww3d2_dir}/hmorphanim.cpp"
    "${ww3d2_dir}/hrawanim.cpp"
    "${ww3d2_dir}/htree.cpp"
    "${ww3d2_dir}/htreemgr.cpp"
    "${ww3d2_dir}/intersec.cpp"
    "${ww3d2_dir}/layer.cpp"
    "${ww3d2_dir}/light.cpp"
    "${ww3d2_dir}/lightenvironment.cpp"
    "${ww3d2_dir}/line3d.cpp"
    "${ww3d2_dir}/mapper.cpp"
    "${ww3d2_dir}/matinfo.cpp"
    "${ww3d2_dir}/matpass.cpp"
    "${ww3d2_dir}/matrixmapper.cpp"
    "${ww3d2_dir}/mesh.cpp"
    "${ww3d2_dir}/meshbuild.cpp"
    "${ww3d2_dir}/meshdam.cpp"
    "${ww3d2_dir}/meshgeometry.cpp"
    "${ww3d2_dir}/meshmatdesc.cpp"
    "${ww3d2_dir}/meshmdl.cpp"
    "${ww3d2_dir}/meshmdlio.cpp"
    "${ww3d2_dir}/metalmap.cpp"
    "${ww3d2_dir}/missingtexture.cpp"
    "${ww3d2_dir}/motchan.cpp"
    "${ww3d2_dir}/nullrobj.cpp"
    "${ww3d2_dir}/part_buf.cpp"
    "${ww3d2_dir}/part_emt.cpp"
    "${ww3d2_dir}/part_ldr.cpp"
    "${ww3d2_dir}/pivot.cpp"
    "${ww3d2_dir}/pointgr.cpp"
    "${ww3d2_dir}/polyinfo.cpp"
    "${ww3d2_dir}/predlod.cpp"
    "${ww3d2_dir}/prim_anim.cpp"
    "${ww3d2_dir}/projector.cpp"
    "${ww3d2_dir}/proto.cpp"
    "${ww3d2_dir}/render2d.cpp"
    "${ww3d2_dir}/render2dsentence.cpp"
    "${ww3d2_dir}/renderobjectrecycler.cpp"
    "${ww3d2_dir}/rendobj.cpp"
    "${ww3d2_dir}/rinfo.cpp"
    "${ww3d2_dir}/ringobj.cpp"
    "${ww3d2_dir}/scene.cpp"
    "${ww3d2_dir}/segline.cpp"
    "${ww3d2_dir}/seglinerenderer.cpp"
    "${ww3d2_dir}/shader.cpp"
    "${ww3d2_dir}/shattersystem.cpp"
    "${ww3d2_dir}/snappts.cpp"
    "${ww3d2_dir}/sortingrenderer.cpp"
    "${ww3d2_dir}/soundrobj.cpp"
    "${ww3d2_dir}/sphereobj.cpp"
    "${ww3d2_dir}/statistics.cpp"
    "${ww3d2_dir}/streak.cpp"
    "${ww3d2_dir}/streakRender.cpp"
    "${ww3d2_dir}/stripoptimizer.cpp"
    "${ww3d2_dir}/surfaceclass.cpp"
    "${ww3d2_dir}/texfcach.cpp"
    "${ww3d2_dir}/texproject.cpp"
    "${ww3d2_dir}/texture.cpp"
    "${ww3d2_dir}/textureloader.cpp"
    "${ww3d2_dir}/texturethumbnail.cpp"
    "${ww3d2_dir}/txt.cpp"
    "${ww3d2_dir}/vertmaterial.cpp"
    "${ww3d2_dir}/visrasterizer.cpp"
    "${ww3d2_dir}/w3d_dep.cpp"
    "${ww3d2_dir}/w3d_util.cpp"
    "${ww3d2_dir}/w3dexclusionlist.cpp"
    "${ww3d2_dir}/ww3d.cpp"
    "${ww3d2_dir}/ww3dformat.cpp"
)

# Zero Hour extends the Base renderer with six additional translation units.
foreach(source animatedsoundmgr.cpp assetstatus.cpp dx8rendererdebugger.cpp
               linegrp.cpp static_sort_list.cpp texturefilter.cpp)
    if(EXISTS "${ww3d2_dir}/${source}")
        target_sources(${prefix}_ww3d2 PRIVATE "${ww3d2_dir}/${source}")
    endif()
endforeach()

target_include_directories(${prefix}_ww3d2 PUBLIC
    "${ww3d2_dir}"
    "${wwshade_dir}"
    "${wwvegas_dir}"
    "${code_dir}/GameEngine/Include"
)

target_link_libraries(${prefix}_ww3d2
    PUBLIC
        cnc_render_backend
        ${prefix}_wwlib
        ${prefix}_wwdebug
        ${prefix}_wwmath
        ${prefix}_wwsaveload
        ${prefix}_wwutil
    PRIVATE
        PkgConfig::FREETYPE
        PkgConfig::FONTCONFIG
)

target_compile_options(${prefix}_ww3d2 PRIVATE
    -Wno-write-strings
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-reorder
    -Wno-switch
)

# ------------------------------------------------------------------------------
# wwshade (23 runtime .cpp sources from wwshade.dsp + generated *_code.h)
# ------------------------------------------------------------------------------
if(EXISTS "${wwshade_dir}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    set(wwshade_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/${prefix}_wwshade_generated")
    set(wwshade_shader_files
        shd6bumpdiff.vsh
        shd6bumpspec.vsh
        shd7bumpdiffpass0.vsh
        shd7bumpdiffpass1.vsh
        shd7bumpspecpass0.vsh
        shd7bumpspecpass1.vsh
        shd8bumpdiff.vsh
        shd8bumpdiff.psh
        shd8ssbumpdiff.vsh
        shd8ssbumpdiff.psh
        shd8bumpspec.vsh
        shd8bumpspec.psh
        shd8ssbumpspec.vsh
        shd8ssbumpspec.psh
    )

    set(wwshade_generated_headers)
    foreach(shd_file IN LISTS wwshade_shader_files)
        set(shd_in "${wwshade_dir}/${shd_file}")
        set(shd_out "${wwshade_gen_dir}/${shd_file}_code.h")
        add_custom_command(
            OUTPUT "${shd_out}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/shdpp.py" "${shd_in}" "${shd_out}"
            DEPENDS "${shd_in}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/shdpp.py"
            COMMENT "Preprocessing WWShade shader ${shd_file}"
            VERBATIM
        )
        list(APPEND wwshade_generated_headers "${shd_out}")
    endforeach()

    add_library(${prefix}_wwshade STATIC
        "${wwshade_dir}/shd6bumpdiff.cpp"
        "${wwshade_dir}/shd6bumpspec.cpp"
        "${wwshade_dir}/shd7bumpdiff.cpp"
        "${wwshade_dir}/shd7bumpspec.cpp"
        "${wwshade_dir}/shd8bumpdiff.cpp"
        "${wwshade_dir}/shd8bumpspec.cpp"
        "${wwshade_dir}/shdbumpdiff.cpp"
        "${wwshade_dir}/shdbumpspec.cpp"
        "${wwshade_dir}/shdcubemap.cpp"
        "${wwshade_dir}/shddef.cpp"
        "${wwshade_dir}/shddeffactory.cpp"
        "${wwshade_dir}/shddefmanager.cpp"
        "${wwshade_dir}/shdforcelinks.cpp"
        "${wwshade_dir}/shdglossmask.cpp"
        "${wwshade_dir}/shdhwshader.cpp"
        "${wwshade_dir}/shdinterface.cpp"
        "${wwshade_dir}/shdlegacyw3d.cpp"
        "${wwshade_dir}/shdlib.cpp"
        "${wwshade_dir}/shdloader.cpp"
        "${wwshade_dir}/shdmesh.cpp"
        "${wwshade_dir}/shdrenderer.cpp"
        "${wwshade_dir}/shdsubmesh.cpp"
        "${wwshade_dir}/shdsimple.cpp"
        ${wwshade_generated_headers}
    )

    target_include_directories(${prefix}_wwshade
        PUBLIC
            "${wwshade_dir}"
            "${ww3d2_dir}"
            "${wwvegas_dir}"
            "${code_dir}/GameEngine/Include"
        PRIVATE
            "${wwshade_gen_dir}"
    )

    target_link_libraries(${prefix}_wwshade
        PUBLIC
            ${prefix}_ww3d2
            cnc_render_backend
            ${prefix}_wwlib
            ${prefix}_wwdebug
            ${prefix}_wwmath
            ${prefix}_wwsaveload
            ${prefix}_wwutil
    )

    target_compile_options(${prefix}_wwshade PRIVATE
        -Wno-write-strings
        -Wno-unused-variable
        -Wno-unused-but-set-variable
        -Wno-sign-compare
        -Wno-reorder
        -Wno-switch
    )

endif() # wwshade is exclusive to Zero Hour.

if(BUILD_TESTING)
    add_executable(${prefix}_test_ww3d2
        tests/test_ww3d2.cpp
        tests/wwvegas_test_hooks.cpp
    )
    target_link_libraries(${prefix}_test_ww3d2 PRIVATE
        ${prefix}_ww3d2
        cnc_render_backend
        ${prefix}_wwmath
        ${prefix}_wwsaveload
        ${prefix}_wwutil
        ${prefix}_wwlib
        ${prefix}_wwdebug
        cnc_platform
    )
    if(prefix STREQUAL "gen")
        target_compile_definitions(${prefix}_test_ww3d2 PRIVATE CNC_BASE_GENERALS=1)
    endif()
    if(TARGET ${prefix}_wwshade)
        target_link_libraries(${prefix}_test_ww3d2 PRIVATE ${prefix}_wwshade)
        target_compile_definitions(${prefix}_test_ww3d2 PRIVATE CNC_HAVE_WWSHADE=1)
    endif()
    add_test(NAME ${prefix}_test_ww3d2 COMMAND ${prefix}_test_ww3d2)
    set_tests_properties(${prefix}_test_ww3d2 PROPERTIES TIMEOUT 30)
endif()
