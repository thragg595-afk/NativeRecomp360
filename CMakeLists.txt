cmake_minimum_required(VERSION 3.20)
project(NativeRecomp360 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(recomp_core
    src/ppc_decoder.cpp
    src/cpu.cpp
    src/guest_memory.cpp
    src/jit_memory.cpp
    src/jit_memory_helpers.cpp
    src/arm64_emitter.cpp
    src/arm64_encoder.cpp
    src/ppc_to_arm64.cpp
    src/dynamic_recompiler.cpp
    src/ppc_machine.cpp
    src/xex.cpp
    src/xdvdfs.cpp
)
target_include_directories(recomp_core PUBLIC include)
target_compile_options(recomp_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(nr360 tools/nr360.cpp)
target_link_libraries(nr360 PRIVATE recomp_core)

add_executable(nr360-recompile tools/nr360_recompile.cpp)
target_link_libraries(nr360-recompile PRIVATE recomp_core)

add_executable(nr360-run tools/nr360_run.cpp)
target_link_libraries(nr360-run PRIVATE recomp_core)

enable_testing()

add_executable(ppc_decoder_tests tests/ppc_decoder_tests.cpp)
target_link_libraries(ppc_decoder_tests PRIVATE recomp_core)
target_compile_options(ppc_decoder_tests PRIVATE -UNDEBUG)
add_test(NAME ppc_decoder_tests COMMAND ppc_decoder_tests)

add_executable(cpu_tests tests/cpu_tests.cpp)
target_link_libraries(cpu_tests PRIVATE recomp_core)
target_compile_options(cpu_tests PRIVATE -UNDEBUG)
add_test(NAME cpu_tests COMMAND cpu_tests)

add_executable(arm64_encoder_tests tests/arm64_encoder_tests.cpp)
target_link_libraries(arm64_encoder_tests PRIVATE recomp_core)
target_compile_options(arm64_encoder_tests PRIVATE -UNDEBUG)
add_test(NAME arm64_encoder_tests COMMAND arm64_encoder_tests)

add_executable(ppc_to_arm64_tests tests/ppc_to_arm64_tests.cpp)
target_link_libraries(ppc_to_arm64_tests PRIVATE recomp_core)
target_compile_options(ppc_to_arm64_tests PRIVATE -UNDEBUG)
add_test(NAME ppc_to_arm64_tests COMMAND ppc_to_arm64_tests)

add_executable(dynamic_recompiler_tests tests/dynamic_recompiler_tests.cpp)
target_link_libraries(dynamic_recompiler_tests PRIVATE recomp_core)
target_compile_options(dynamic_recompiler_tests PRIVATE -UNDEBUG)
add_test(NAME dynamic_recompiler_tests COMMAND dynamic_recompiler_tests)

add_executable(ppc_machine_tests tests/ppc_machine_tests.cpp)
target_link_libraries(ppc_machine_tests PRIVATE recomp_core)
target_compile_options(ppc_machine_tests PRIVATE -UNDEBUG)
add_test(NAME ppc_machine_tests COMMAND ppc_machine_tests)

add_executable(backend_tests tests/backend_tests.cpp)
target_link_libraries(backend_tests PRIVATE recomp_core)
target_compile_options(backend_tests PRIVATE -UNDEBUG)
add_test(NAME backend_tests COMMAND backend_tests)

add_executable(xdvdfs_tests tests/xdvdfs_tests.cpp)
target_link_libraries(xdvdfs_tests PRIVATE recomp_core)
target_compile_options(xdvdfs_tests PRIVATE -UNDEBUG)
add_test(NAME xdvdfs_tests COMMAND xdvdfs_tests)

add_executable(guest_memory_tests tests/guest_memory_tests.cpp)
target_link_libraries(guest_memory_tests PRIVATE recomp_core)
target_compile_options(guest_memory_tests PRIVATE -UNDEBUG)
add_test(NAME guest_memory_tests COMMAND guest_memory_tests)

add_executable(jit_memory_tests tests/jit_memory_tests.cpp)
target_link_libraries(jit_memory_tests PRIVATE recomp_core)
target_compile_options(jit_memory_tests PRIVATE -UNDEBUG)
add_test(NAME jit_memory_tests COMMAND jit_memory_tests)

add_executable(xex_tests tests/xex_tests.cpp)
target_link_libraries(xex_tests PRIVATE recomp_core)
target_compile_options(xex_tests PRIVATE -UNDEBUG)
add_test(NAME xex_tests COMMAND xex_tests)

add_executable(xex_loader_tests tests/xex_loader_tests.cpp)
target_link_libraries(xex_loader_tests PRIVATE recomp_core)
target_compile_options(xex_loader_tests PRIVATE -UNDEBUG)
add_test(NAME xex_loader_tests COMMAND xex_loader_tests)

add_executable(jit_memory_helpers_tests tests/jit_memory_helpers_tests.cpp)
target_link_libraries(jit_memory_helpers_tests PRIVATE recomp_core)
target_compile_options(jit_memory_helpers_tests PRIVATE -UNDEBUG)
add_test(NAME jit_memory_helpers_tests COMMAND jit_memory_helpers_tests)

add_executable(xex_import_tests tests/xex_import_tests.cpp)
target_link_libraries(xex_import_tests PRIVATE recomp_core)
target_compile_options(xex_import_tests PRIVATE -UNDEBUG)
add_test(NAME xex_import_tests COMMAND xex_import_tests)
