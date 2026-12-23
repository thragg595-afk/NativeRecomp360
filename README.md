# NativeRecomp360

Experimental, portable starting point for an Xbox 360 (PowerPC) to ARM64 recompilation research project.

## Current implementation

- C++20 project and command-line decoder.
- Initial decoding support for PowerPC `addi`, `addis`, `ori`, and unconditional branch instructions.
- Unit tests and a macOS GitHub Actions build.

## Build locally

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
```

## Important limitations

This is **not an Xbox 360 emulator or a complete recompilation tool**. It does not load/decrypt XEX files, translate complete programs, implement the Xbox 360 kernel or GPU, or generate executable ARM64 code. Unsupported PowerPC instructions are reported rather than guessed.

The current GitHub Actions workflow compiles and tests the portable C++ prototype on a macOS runner. It does **not** create an iOS app or IPA. An iOS app target, runtime integration, and Apple signing configuration are still required. Use only game files and development materials you are legally entitled to use.
