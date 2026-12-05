cmake_minimum_required(VERSION 3.20)

project(Lattice VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(LATTICE_IS_TOP_LEVEL ON)
else()
    set(LATTICE_IS_TOP_LEVEL OFF)
endif()

if(LATTICE_IS_TOP_LEVEL AND NOT EMSCRIPTEN)
    set(LATTICE_BUILD_TESTS_DEFAULT ON)
else()
    set(LATTICE_BUILD_TESTS_DEFAULT OFF)
endif()

if(LATTICE_IS_TOP_LEVEL AND NOT EMSCRIPTEN)
    set(LATTICE_BUILD_BENCH_DEFAULT ON)
else()
    set(LATTICE_BUILD_BENCH_DEFAULT OFF)
endif()

option(LATTICE_BUILD_TESTS "Build the Catch2 test suite" ${LATTICE_BUILD_TESTS_DEFAULT})
option(LATTICE_BUILD_BENCH "Build micro-benchmarks" ${LATTICE_BUILD_BENCH_DEFAULT})
option(LATTICE_WARNINGS "Enable -Wall -Wextra -Wpedantic on Lattice targets" ON)
option(LATTICE_WERROR "Treat warnings as errors (CI)" OFF)
option(LATTICE_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

# Applies warning flags to a target we build ourselves (not to Catch2).
function(lattice_configure_target target)
    if(LATTICE_WARNINGS)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(LATTICE_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Sanitizers apply globally so Catch2 is instrumented too.
if(LATTICE_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_library(lattice
    src/collection/collection.cpp
    src/distance/cosine_similarity.cpp
    src/distance/dot_product.cpp
    src/distance/euclidean_distance.cpp
    src/lattice/lattice.cpp
    src/search/flat_search.cpp
    src/search/hnsw_search.cpp
    src/storage/binary_storage.cpp
    src/storage/memory_storage.cpp
)

target_include_directories(lattice
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(lattice PUBLIC cxx_std_17)
lattice_configure_target(lattice)

# WebAssembly target using Emscripten Embind
if(EMSCRIPTEN)
    add_executable(lattice_wasm
        src/wasm/bindings.cpp
    )

    target_link_libraries(lattice_wasm PRIVATE lattice)

    target_compile_options(lattice_wasm PRIVATE -O3 -flto)
    target_link_options(lattice_wasm PRIVATE
        -O3
        -flto
        --bind
        -s WASM=1
        -s ALLOW_MEMORY_GROWTH=1
        -s MODULARIZE=1
        -s EXPORT_NAME="createLatticeModule"
        -s ENVIRONMENT="web,webview,worker,node"
    )

    set_target_properties(lattice_wasm PROPERTIES
        OUTPUT_NAME "lattice"
        SUFFIX ".js"
    )
endif()

if(LATTICE_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.9.1
        GIT_SHALLOW ON
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)

    add_executable(lattice_tests
        tests/basic_test.cpp
        tests/distance_test.cpp
        tests/filter_test.cpp
        tests/flat_search_test.cpp
        tests/flat_vs_hnsw_test.cpp
        tests/hnsw_test.cpp
        tests/lattice_db_test.cpp
        tests/persistence_test.cpp
        tests/storage_test.cpp
    )
    target_link_libraries(lattice_tests PRIVATE lattice Catch2::Catch2WithMain)
    lattice_configure_target(lattice_tests)
    catch_discover_tests(lattice_tests)
endif()

if(LATTICE_BUILD_BENCH AND NOT EMSCRIPTEN)
    add_executable(flat_micro bench/flat_micro.cpp)
    target_link_libraries(flat_micro PRIVATE lattice)
    target_compile_definitions(flat_micro PRIVATE LATTICE_BENCH_BUILD_TYPE="${CMAKE_BUILD_TYPE}")
    lattice_configure_target(flat_micro)

    add_executable(lattice_bench bench/lattice_bench.cpp)
    target_link_libraries(lattice_bench PRIVATE lattice)
    target_compile_definitions(lattice_bench PRIVATE
        LATTICE_BENCH_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
        LATTICE_BENCH_CXX_FLAGS="${CMAKE_CXX_FLAGS_RELEASE}")
    lattice_configure_target(lattice_bench)
endif()
