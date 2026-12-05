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

# WebAssembly: plain C API (src/wasm/lattice_wasm.cpp), no embind.
# Build with `emcmake cmake ...` (see scripts/build_wasm.sh).
option(LATTICE_WASM_SIMD "Compile the WebAssembly build with -msimd128" OFF)
if(EMSCRIPTEN)
    set(LATTICE_WASM_EXPORTS
        _malloc _free
        _lattice_create _lattice_destroy _lattice_add _lattice_add_batch
        _lattice_search _lattice_size _lattice_dim _lattice_serialize
        _lattice_deserialize _lattice_free _lattice_last_error)
    list(JOIN LATTICE_WASM_EXPORTS "," LATTICE_WASM_EXPORTS_STR)

    add_executable(lattice_wasm src/wasm/lattice_wasm.cpp)
    target_link_libraries(lattice_wasm PRIVATE lattice)
    lattice_configure_target(lattice_wasm)

    if(LATTICE_WASM_SIMD)
        target_compile_options(lattice PUBLIC -msimd128)
        target_link_options(lattice_wasm PRIVATE -msimd128)
    endif()
    # The core throws std::invalid_argument & co.; the C API catches them, so
    # Emscripten's default (exceptions disabled) must be turned off.
    target_compile_options(lattice PUBLIC -fexceptions)
    target_compile_options(lattice PRIVATE -O3)
    target_compile_options(lattice_wasm PRIVATE -O3)
    target_link_options(lattice_wasm PRIVATE
        -O3
        -fexceptions
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createLatticeModule
        -sALLOW_MEMORY_GROWTH=1
        -sENVIRONMENT=web,worker,node
        "-sEXPORTED_FUNCTIONS=${LATTICE_WASM_EXPORTS_STR}"
        "-sEXPORTED_RUNTIME_METHODS=HEAPF32,HEAPU8,HEAP32,UTF8ToString,stringToUTF8,lengthBytesUTF8"
    )
    set_target_properties(lattice_wasm PROPERTIES OUTPUT_NAME "lattice" SUFFIX ".js")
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

    add_executable(wasm_parity bench/wasm_parity.cpp)
    target_link_libraries(wasm_parity PRIVATE lattice)
    lattice_configure_target(wasm_parity)
endif()
