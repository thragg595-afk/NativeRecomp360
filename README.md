# NativeRecomp360

Experimental, portable starting point for Xbox 360 (PowerPC) recompilation research targeting ARM64.

## Implemented prototype

- C++20 project built with CMake.
- Decoder for a small subset of PowerPC instructions: `addi`, `addis`, `ori`, `lwz`, `stw`, `add`, `subf`, `or`, `xor`, `and`, and unconditional `b`.
- Small interpreter for that same subset, with 32 general-purpose registers, a program counter, link register, and big-endian guest memory access.
- Experimental AArch64 assembly-text emitter for selected integer operations. Generated snippets use x19 as a pointer to 32 consecutive 32-bit guest GPR slots and w9-w11 as scratch registers. This is still text output, not executable ARM64 machine code.
- Bounded XEX2 fixed-header and optional-header-table reader.
- Read-only XDVDFS volume-descriptor and root-directory reader for raw XISO and documented XGD partition offsets.
- Unit tests and Ubuntu GitHub Actions build (C++ only; no iOS SDK or IPA packaging).

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
./build/nr360 inspect-xdvdfs game-image.iso
```

## Important limitations

This is **not a complete Xbox 360 recompilation tool or emulator**.

### PowerPC and ARM64
The decoder and interpreter support only a small integer subset. The ARM64 backend emits assembly text for selected arithmetic and logical instructions, using a memory-backed guest-register convention. It does not assemble or allocate executable machine code. Guest-memory operations, branch relocation, full 64-bit PowerPC register semantics, VMX128, floating point, exceptions, and full condition-register behavior are not implemented. The current backend must not be treated as a complete or game-compatible recompilation engine.

### XEX and ISO
The XEX2 reader validates the magic, selected fixed-header fields, and bounds of the optional-header table. It does not decrypt or decompress executable content, parse all security/certificate structures, resolve imports, perform relocations, or load a runnable image. The XDVDFS reader checks the volume descriptor, partition bounds, and root-directory entry tree for a small set of documented raw XISO/XGD partition offsets. It lists only root entries; it does not recursively browse directories, extract files, handle every possible disc layout, or bypass disc security. A valid XEX header or XDVDFS parse does not mean that a game can be loaded.

### Runtime and iOS
There is no Xbox 360 kernel/API compatibility layer, GPU/audio/storage implementation, complete guest-memory model, or iOS application target. The GitHub Actions workflow compiles and tests the C++ prototype on a macOS runner; it does not create an IPA. Apple signing and distribution configuration are also absent.

Only use game files and development materials you are legally entitled to use.
