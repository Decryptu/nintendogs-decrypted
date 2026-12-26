add_library(nintendogs_audio STATIC
    ds_audio.c
    sseq_player.c
)

target_include_directories(nintendogs_audio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(nintendogs_audio PUBLIC
    nintendogs_config
)

if(UNIX AND NOT APPLE)
    target_link_libraries(nintendogs_audio PUBLIC m)
endif()

if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(nintendogs_audio PUBLIC Threads::Threads)
endif()
