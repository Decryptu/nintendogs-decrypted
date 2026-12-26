add_library(nintendogs_app STATIC
    platform_app.c
)

target_include_directories(nintendogs_app PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(nintendogs_app PUBLIC nintendogs_config)

if(WIN32)
    target_link_libraries(nintendogs_app PUBLIC opengl32 winmm)
elseif(APPLE)
    find_library(OPENGL_FRAMEWORK OpenGL)
    if(OPENGL_FRAMEWORK)
        target_link_libraries(nintendogs_app PUBLIC ${OPENGL_FRAMEWORK})
    endif()
elseif(UNIX)
    find_package(X11 QUIET)
    find_package(OpenGL QUIET COMPONENTS OpenGL GLX)
    if(X11_FOUND AND OpenGL_FOUND)
        target_compile_definitions(nintendogs_app PRIVATE NINTENDOGS_HAVE_X11=1)
        target_include_directories(nintendogs_app PRIVATE ${X11_INCLUDE_DIR})
        if(TARGET OpenGL::GLX)
            target_link_libraries(nintendogs_app PUBLIC ${X11_LIBRARIES} OpenGL::GL OpenGL::GLX)
        else()
            target_link_libraries(nintendogs_app PUBLIC ${X11_LIBRARIES} OpenGL::GL)
        endif()
    endif()
endif()

add_executable(nintendogs_native
    main_pc.c
)

target_link_libraries(nintendogs_native PRIVATE
    nintendogs_app
    nintendogs_fs
    nintendogs_nitro
    nintendogs_game
)
