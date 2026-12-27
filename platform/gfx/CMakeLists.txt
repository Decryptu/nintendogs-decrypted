add_library(nintendogs_gfx STATIC
    ds_2d.c
    ds_3d.c
    nsbmd.c
    nsbca.c
    upscaler.c
    compositor.c
    hud_overlay.c
)

target_include_directories(nintendogs_gfx PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(nintendogs_gfx PUBLIC
    nintendogs_config
    nintendogs_app
)

if(WIN32)
    target_link_libraries(nintendogs_gfx PRIVATE opengl32)
elseif(APPLE)
    target_link_libraries(nintendogs_gfx PRIVATE "-framework OpenGL")
else()
    find_package(OpenGL QUIET)
    if(OPENGL_FOUND)
        target_link_libraries(nintendogs_gfx PRIVATE OpenGL::GL)
    endif()
    target_link_libraries(nintendogs_gfx PUBLIC m)
endif()
