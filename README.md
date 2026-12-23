# NativeRecomp360

Experimental C++20 research prototype for inspecting Xbox 360 disc/container structures and exploring PowerPC-to-ARM64 recompilation.

## Current prototype

- CMake-based C++20 project with automated Ubuntu builds and tests.
- PowerPC decoder and interpreter for a limited integer subset: `addi`, `addis`, `mulli`, `extsh`, `rlwimi`, `rlwinm`, `ori`, `oris`, `xori`, `xoris`, `lwz`, `stw`, `add`, `subf`, `mullw`, `neg`, `or`, `xor`, `and`, `nor`, and unconditional `b`.
- Experimental AArch64 assembly-text emitter for selected arithmetic and logical instructions. It emits readable assembly text; it does not yet produce executable machine-code buffers.
- Bounded XEX2 fixed-header and optional-header-table reader.
- Read-only XDVDFS volume and recursive directory inspection, plus bounded reads of individual stored files.
- Synthetic unit tests for decoding, interpretation, ARM64 text emission, XEX header parsing, and XDVDFS structures.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
./build/nr360 inspect-xex title.xex
./build/nr360 inspect-xdvdfs game-image.iso
```

## Limitations

This is **not a working Xbox 360 emulator or game recompilation tool**.

### XEX loading
The XEX reader validates the container's fixed header and optional-header table only. It does not parse a complete executable image, decrypt or decompress protected content, resolve imports, apply relocations, or create a runnable process image.

### PowerPC and ARM64
The instruction set is a small subset and is not sufficient to run commercial games. Floating point, VMX128, condition-register behavior, exceptions, full 64-bit semantics, many branches, and numerous common instructions remain unsupported. The ARM64 backend emits assembly text for selected instructions; it does not assemble, allocate, or execute native code. Guest-memory access and branch relocation are not implemented in the ARM64 backend.

### Xbox 360 runtime
There is no Xbox kernel/API compatibility implementation, GPU/audio/input runtime, or complete guest-memory and thread model. A future API layer must implement and test individual documented interfaces; unknown imports must fail explicitly rather than pretending to be supported.

### iOS
There is no iOS application target, IPA packaging, code signing, or on-device runtime. GitHub Actions currently builds and tests the portable C++ prototype only.

Only use game files and development materials you are legally entitled to use. This project does not attempt to bypass disc security or commercial protections.
