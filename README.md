# NativeRecomp360

Experimental, portable starting point for Xbox 360 (PowerPC) recompilation research targeting ARM64.

## Implemented prototype

- C++20 project built with CMake.
- Decoder for a small subset of PowerPC instructions: `addi`, `addis`, `ori`, `lwz`, `stw`, `add`, `subf`, `or`, `xor`, `and`, and unconditional `b`.
- Small interpreter for that same subset, with 32 general-purpose registers, a program counter, link register, and big-endian guest memory access.
- Bounds/alignment checks for word loads and stores.
- Unit tests and macOS GitHub Actions build.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
```

## Current limitations

This is **not a complete Xbox 360 recompilation tool or emulator**. It does not parse or load XEX executables, translate whole programs into ARM64 machine code, implement the Xbox 360 kernel/APIs, or emulate the GPU, audio, storage, and other hardware. Most PowerPC instructions are still unsupported. The interpreter is a research prototype and cannot run commercial Xbox 360 games.

The GitHub Actions workflow compiles and tests the C++ prototype on a macOS runner. It does **not** create an iOS app or IPA. An iOS app target, runtime integration, and Apple signing configuration are still required. Use only game files and development materials you are legally entitled to use.
