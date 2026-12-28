cmake_minimum_required(VERSION 3.20)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(NintendogsDecrypted
    VERSION 0.3.1
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Archipelago integration: OFF = vanilla native port; ON = Archipelago build.
# Build vanilla: cmake -S . -B build
# Build AP:      cmake -S . -B build-ap -DNINTENDOGS_AP=ON
option(NINTENDOGS_AP "Build with Archipelago multiworld integration" OFF)
option(NINTENDOGS_RELEASE_BUILD "Release flavour without dev window title markers" OFF)
option(NINTENDOGS_BUILD_TESTS "Build host unit tests" ON)

# Target build flags
add_library(nintendogs_config INTERFACE)
target_include_directories(nintendogs_config INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_definitions(nintendogs_config INTERFACE
    NINTENDOGS_VERSION="${PROJECT_VERSION}"
)

if(NINTENDOGS_AP)
    target_compile_definitions(nintendogs_config INTERFACE NINTENDOGS_AP=1)
endif()

if(NINTENDOGS_RELEASE_BUILD)
    target_compile_definitions(nintendogs_config INTERFACE NINTENDOGS_RELEASE_BUILD=1)
endif()

add_subdirectory(platform)
add_subdirectory(game)

if(NINTENDOGS_AP)
    add_subdirectory(ap)
endif()

if(NINTENDOGS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
