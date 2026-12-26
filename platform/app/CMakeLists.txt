add_library(nintendogs_app STATIC
    platform_app.c
)

target_include_directories(nintendogs_app PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(nintendogs_app PUBLIC nintendogs_config)

if(WIN32)
    target_link_libraries(nintendogs_app PUBLIC opengl32 winmm)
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
