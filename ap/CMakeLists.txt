add_library(nintendogs_ap STATIC
    ap_client.cpp
    ap_bridge.cpp
)

target_include_directories(nintendogs_ap PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(nintendogs_ap PUBLIC
    nintendogs_config
    nintendogs_game
)

if(WIN32)
    target_link_libraries(nintendogs_ap PRIVATE winhttp)
elseif(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(nintendogs_ap PUBLIC Threads::Threads)
endif()

if(TARGET nintendogs_native)
    target_link_libraries(nintendogs_native PRIVATE nintendogs_ap)
endif()
