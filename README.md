# NativeRecomp360

Experimental, portable starting point for Xbox 360 (PowerPC) recompilation research targeting ARM64.

## Implemented prototype

- C++20 project built with CMake.
- Decoder for a small subset of PowerPC instructions: `addi`, `addis`, `ori`, `lwz`, `stw`, `add`, `subf`, `or`, `xor`, `and`, and unconditional `b`.
- Small interpreter for that same subset, with 32 general-purpose registers, a program counter, link register, and big-endian guest memory access.
- Experimental AArch64 assembly-text emitter for a limited integer subset. It emits readable assembler text, not executable ARM64 machine-code bytes.
- Bounded XEX2 fixed-header and optional-header-table reader.
- Unit tests and macOS GitHub Actions build.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
```

## Important limitations

This is **not a complete Xbox 360 recompilation tool or emulator**.

### PowerPC and ARM64
The decoder and interpreter support only a small integer subset. The ARM64 backend currently emits assembly text for selected arithmetic and logical instructions; it does not assemble or allocate executable machine code. Memory operations and branch relocation are deliberately rejected by the backend until their semantics and address mapping are implemented and tested. VMX128, floating point, exceptions, full condition-register behavior, and many other PowerPC features are absent.

### XEX
The XEX2 reader validates the magic, fixed header fields, and bounds of the optional-header table. It does not decrypt or decompress executable content, parse all security/certificate structures, resolve imports, perform relocations, or load a runnable image. A valid header parse does not mean that a game can be loaded.

### Runtime and iOS
There is no Xbox 360 kernel/API compatibility layer, GPU/audio/storage implementation, complete guest-memory model, or iOS application target. The GitHub Actions workflow compiles and tests the C++ prototype on a macOS runner; it does not create an IPA. Apple signing and distribution configuration are also absent.

Only use game files and development materials you are legally entitled to use.
