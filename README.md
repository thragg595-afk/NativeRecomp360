# NativeRecomp360

Experimental C++20 research prototype for inspecting Xbox 360 disc/container structures and exploring PowerPC-to-ARM64 recompilation.

## Current prototype

- CMake-based C++20 project with automated Ubuntu builds and tests.
- A limited 32-bit PowerPC decoder and interpreter, including selected integer arithmetic/logical instructions (including `subfic`, `addic`/`addic.`, and `addze` carry handling), byte/halfword/word memory operations, immediate compares, and unconditional/conditional branches.
- A bounded guest-memory abstraction with big-endian reads/writes and a configured maximum guest-memory capacity of 512 MiB. This is a software address-space limit, not a promise that a host device can allocate that amount.
- An experimental AArch64 assembly-text emitter for selected instructions, including selected memory operations, compare operations, and branch-block labels/relocations.
- A POSIX executable-memory allocation/sealing abstraction. This is infrastructure only; it is not a PowerPC JIT compiler.
- Bounded XEX2 fixed-header and optional-header-table inspection.
- Read-only XDVDFS volume/directory inspection and bounded reads of individual stored files.
- Synthetic unit tests for decoding, interpretation, ARM64 text emission, guest memory, executable-memory lifecycle, XEX header parsing, and XDVDFS structures.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
./build/nr360 inspect-xex title.xex
./build/nr360 inspect-xdvdfs game-image.iso
./build/nr360 extract-xdvdfs game-image.iso extracted-game
```

## Limitations

This is **not a working Xbox 360 emulator or game recompilation tool**.

### PowerPC and ARM64

The implemented PowerPC instruction set is only a small subset and cannot run commercial games. Floating point, VMX128, broad condition-register semantics, exceptions, full 64-bit semantics, many branches, and numerous common instructions remain unsupported.

The ARM64 backend emits assembly text. It does not yet assemble and link complete guest programs, produce executable machine-code buffers, or execute translated game code. The backend's ABI/register conventions and generated code still require systematic validation against an AArch64 assembler and execution tests on an ARM64 target. Branches to external guest addresses require matching symbols at link time.

### Memory and JIT

GuestMemory is a bounded software memory model; its configured capacity is not equivalent to physical RAM available on an iPhone. The executable-memory component only manages writable/executable memory permissions. It does not translate PowerPC instructions into native code or provide a complete JIT.

### XEX and disc loading

The XEX reader validates the fixed header and optional-header table only. It does not construct a complete executable image, decrypt or decompress protected content, resolve imports, apply relocations, or create a runnable process image.

The XDVDFS reader inspects supported volume/directory structures, reads individual stored files, and can extract raw stored file bytes to a new host directory with path-traversal and duplicate-name checks. It is not a complete Xbox 360 disc loader. Extraction does not decrypt or decompress protected content.

### Xbox 360 runtime

There is no Xbox kernel/API compatibility implementation, GPU/audio/input runtime, scheduler, thread model, or complete process environment. A future API layer must implement and test individual documented interfaces; unknown imports must fail explicitly rather than pretending to be supported.

### iOS and IPA

There is no iOS application target, IPA packaging, code signing, or on-device runtime. GitHub Actions currently builds and tests the portable C++ prototype on Ubuntu. Creating an installable iOS app will require an iOS application layer, an Apple build/signing environment, and a substantially more complete runtime.

Only use game files and development materials you are legally entitled to use. This project does not attempt to bypass disc security or commercial protections.


### Additional PowerPC translation coverage

The partial decoder/interpreter/ARM64 emitter also supports `mflr`, `mtlr`, `mfctr`, `mtctr`, indexed `lbzx`/`lhzx`/`lhax`/`lwzx` and `stbx`/`sthx`/`stwx`, plus signed displacement load `lha` and carry-aware `addze`/`addme`. This is not complete PowerPC or Xbox 360 compatibility; unsupported instructions remain explicitly unsupported.
