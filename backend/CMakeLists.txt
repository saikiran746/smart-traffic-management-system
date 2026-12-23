cmake_minimum_required(VERSION 3.20)
project(stms_backend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(STMS_BUILD_TESTS "Build the Catch2 test executable" ON)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# SQLite3 (system library). On Windows/MSYS2 point SQLITE3_ROOT at the UCRT64
# prefix, e.g. -DSQLITE3_ROOT=C:/msys64/ucrt64, or pass -DSQLITE3_LIBRARY.
# ---------------------------------------------------------------------------
set(_sqlite_hints "")
set(_sqlite_lib_hints "")
if(DEFINED SQLITE3_ROOT)
    list(APPEND _sqlite_hints "${SQLITE3_ROOT}/include")
    list(APPEND _sqlite_lib_hints "${SQLITE3_ROOT}/lib")
endif()
if(DEFINED ENV{MSYSTEM_PREFIX})
    file(TO_CMAKE_PATH "$ENV{MSYSTEM_PREFIX}" _msystem_prefix)
    list(APPEND _sqlite_hints "${_msystem_prefix}/include")
    list(APPEND _sqlite_lib_hints "${_msystem_prefix}/lib")
endif()
list(APPEND _sqlite_hints "C:/msys64/ucrt64/include" "C:/msys64/mingw64/include")
list(APPEND _sqlite_lib_hints "C:/msys64/ucrt64/lib" "C:/msys64/mingw64/lib")

find_path(SQLITE3_INCLUDE_DIR sqlite3.h HINTS ${_sqlite_hints})
find_library(SQLITE3_LIBRARY NAMES sqlite3 sqlite3-static HINTS ${_sqlite_lib_hints})
if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY)
    message(FATAL_ERROR
        "SQLite3 was not found. Install sqlite3 development files (MSYS2: pacman -S "
        "mingw-w64-ucrt-x86_64-sqlite3) or pass -DSQLITE3_ROOT=<prefix>.")
endif()
message(STATUS "STMS: SQLite3 headers ${SQLITE3_INCLUDE_DIR}, library ${SQLITE3_LIBRARY}")

# ---------------------------------------------------------------------------
# Curated source files embedded into the binary (Code Explorer + ADS Lab).
# Nothing outside the allow-list in cmake/EmbedSources.cmake is embedded, and
# the server never reads source files from disk at request time.
# ---------------------------------------------------------------------------
set(EMBEDDED_SOURCES_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_sources.cpp")
set(EMBED_SOURCE_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSources.cmake"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/hash_table.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/window.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/linked_list.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/linked_list_algorithms.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/stack.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/queue.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/binary_tree.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/avl_tree.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/stms/ads/heap.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/simulation/engine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/strategies/strategies.cpp"
)
add_custom_command(
    OUTPUT "${EMBEDDED_SOURCES_CPP}"
    COMMAND "${CMAKE_COMMAND}"
            "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DOUT=${EMBEDDED_SOURCES_CPP}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSources.cmake"
    DEPENDS ${EMBED_SOURCE_INPUTS}
    COMMENT "Embedding curated C++ sources for the Code Explorer"
    VERBATIM)
add_custom_target(stms_embedded_sources DEPENDS "${EMBEDDED_SOURCES_CPP}")

# ---------------------------------------------------------------------------
# Core library: simulation engine, strategies, ADS headers, persistence and
# application services. The HTTP layer lives in stms_server only so tests can
# exercise services directly.
# ---------------------------------------------------------------------------
add_library(stms_core STATIC
    src/domain/json.cpp
    src/persistence/database.cpp
    src/persistence/repositories.cpp
    src/simulation/engine.cpp
    src/simulation/network.cpp
    src/strategies/strategies.cpp
    src/services/ad_catalog.cpp
    src/services/ad_handlers_m1_m2.cpp
    src/services/ad_handlers_m3.cpp
    src/services/ad_handlers_m4_m5.cpp
    src/services/ad_handlers_m6_m8.cpp
    src/services/ad_handlers_m9_m10.cpp
    src/services/ad_service.cpp
    src/services/simulation_service.cpp
    src/services/source_service.cpp
    "${EMBEDDED_SOURCES_CPP}"
)
add_dependencies(stms_core stms_embedded_sources)

target_include_directories(stms_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${SQLITE3_INCLUDE_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_link_libraries(stms_core PUBLIC ${SQLITE3_LIBRARY} Threads::Threads)
if(WIN32)
    target_link_libraries(stms_core PUBLIC ws2_32)
endif()
target_compile_definitions(stms_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(stms_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(stms_core PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# HTTP server executable
# ---------------------------------------------------------------------------
add_executable(stms_server
    src/main.cpp
    src/api/server.cpp
)
target_include_directories(stms_server PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(stms_server PRIVATE stms_core)
target_compile_definitions(stms_server PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(stms_server PRIVATE /W4 /permissive-)
else()
    target_compile_options(stms_server PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(STMS_BUILD_TESTS)
    enable_testing()
    add_executable(stms_tests
        tests/test_main.cpp
        tests/test_ads.cpp
        tests/test_engine.cpp
        tests/test_persistence.cpp
        tests/test_ads_lab.cpp
        tests/test_api.cpp
        src/api/server.cpp
    )
    target_include_directories(stms_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_link_libraries(stms_tests PRIVATE stms_core)
    target_compile_definitions(stms_tests PRIVATE
        NOMINMAX WIN32_LEAN_AND_MEAN
        STMS_TEST_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}"
        STMS_TEST_SCHEMA_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../database/schema.sql"
        STMS_TEST_SEED_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../database/seed.sql")
    if(NOT MSVC)
        target_compile_options(stms_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME stms_tests COMMAND stms_tests)
endif()
