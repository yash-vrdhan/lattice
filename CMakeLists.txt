cmake_minimum_required(VERSION 3.20)

project(Lattice VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lattice
    src/collection/collection.cpp
    src/distance/cosine_similarity.cpp
    src/distance/dot_product.cpp
    src/distance/euclidian_distance.cpp
    src/lattice/lattice.cpp
    src/search/flat_search.cpp
    src/storage/binary_storage.cpp
    src/storage/memory_storage.cpp
)

target_include_directories(lattice
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(lattice PUBLIC cxx_std_17)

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

enable_testing()

add_executable(lattice_basic_test tests/basic_test.cpp)
target_link_libraries(lattice_basic_test PRIVATE lattice)
add_test(NAME lattice_basic_test COMMAND lattice_basic_test)

add_executable(lattice_storage_test tests/storage_test.cpp)
target_link_libraries(lattice_storage_test PRIVATE lattice)
add_test(NAME lattice_storage_test COMMAND lattice_storage_test)

add_executable(lattice_distance_test tests/distance_test.cpp)
target_link_libraries(lattice_distance_test PRIVATE lattice)
add_test(NAME lattice_distance_test COMMAND lattice_distance_test)

add_executable(lattice_filter_test tests/filter_test.cpp)
target_link_libraries(lattice_filter_test PRIVATE lattice)
add_test(NAME lattice_filter_test COMMAND lattice_filter_test)

add_executable(lattice_db_test tests/lattice_db_test.cpp)
target_link_libraries(lattice_db_test PRIVATE lattice)
add_test(NAME lattice_db_test COMMAND lattice_db_test)
