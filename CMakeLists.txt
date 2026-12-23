cmake_minimum_required(VERSION 3.20)
project(NativeRecomp360 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(recomp_core
    src/ppc_decoder.cpp
    src/cpu.cpp
    src/arm64_emitter.cpp
    src/xex.cpp
    src/xdvdfs.cpp
)
target_include_directories(recomp_core PUBLIC include)
target_compile_options(recomp_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(nr360 tools/nr360.cpp)
target_link_libraries(nr360 PRIVATE recomp_core)

enable_testing()
add_executable(recomp_tests
    tests/ppc_decoder_tests.cpp
    tests/cpu_tests.cpp
    tests/backend_tests.cpp
    tests/xdvdfs_tests.cpp
)
target_link_libraries(recomp_tests PRIVATE recomp_core)
add_test(NAME recomp_tests COMMAND recomp_tests)
