cmake_minimum_required(VERSION 3.20)

project(Lattice VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lattice
    src/collection/collection.cpp
    src/distance/cosine_similarity.cpp
    src/search/flat_search.cpp
)

target_include_directories(lattice
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(lattice PUBLIC cxx_std_17)

enable_testing()

add_executable(lattice_basic_test
    tests/basic_test.cpp
)

target_link_libraries(lattice_basic_test PRIVATE lattice)

add_test(NAME lattice_basic_test COMMAND lattice_basic_test)
