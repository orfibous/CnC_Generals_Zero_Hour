# OpenGL 3.3 Core Render Backend & Direct3D 8 / D3DX8 compatibility layer

if(NOT TARGET PkgConfig::EPOXY)
    message(FATAL_ERROR "libepoxy (PkgConfig::EPOXY) is required for cnc_render_backend. Install libepoxy-dev.")
endif()

add_library(cnc_render_backend STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Source/GL3RenderBackend.cpp"
)

target_include_directories(cnc_render_backend
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Include"
        "${CMAKE_CURRENT_SOURCE_DIR}/Platform/Include/D3D8Compat"
)

target_link_libraries(cnc_render_backend
    PUBLIC
        cnc_platform
    PRIVATE
        PkgConfig::EPOXY
)

if(TARGET OpenGL::GL)
    target_link_libraries(cnc_render_backend PRIVATE OpenGL::GL)
endif()

target_compile_options(cnc_render_backend PRIVATE -Wall -Wextra)

if(BUILD_TESTING)
    add_executable(cnc_test_gl3_backend
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gl3_backend.cpp"
    )
    target_link_libraries(cnc_test_gl3_backend PRIVATE cnc_render_backend)
    target_compile_options(cnc_test_gl3_backend PRIVATE -Wall -Wextra)
    add_test(NAME cnc_test_gl3_backend COMMAND cnc_test_gl3_backend)
endif()
