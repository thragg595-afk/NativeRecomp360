# NativeRecomp360

Experimental C++20 research prototype for inspecting Xbox 360 disc/container structures and exploring PowerPC-to-ARM64 recompilation.

## Current prototype

- CMake-based C++20 project with automated Ubuntu builds and tests.
- A limited 32-bit PowerPC decoder and interpreter, including selected integer arithmetic/logical instructions (including carry handling and partial XER overflow-enable semantics in the interpreter), byte/halfword/word memory operations, immediate compares, and unconditional/conditional branches, and indirect conditional branches through LR/CTR (`bclr`/`bcctr`).
- A bounded guest-memory abstraction with big-endian reads/writes and a configured maximum guest-memory capacity of 512 MiB. This is a software address-space limit, not a promise that a host device can allocate that amount.
- An experimental AArch64 assembly-text emitter for selected instructions, including selected memory operations, compare operations, and branch-block labels/relocations.
- An experimental dynamic AArch64 block cache that compiles supported PowerPC blocks on demand, allocates/seals native code memory, and invokes translated blocks using an AAPCS64 wrapper. It is gated to AArch64 hosts and depends on platform JIT permissions.
- An integrated PowerPC decoder → AArch64 machine-code translator for a limited integer subset (`addi`, `addis`, `mulli`, `add`, `addc`, `adde`, `subf`, `subfc`, `subfe`, `mullw`, `neg`, `or`, `xor`, `and`, `nor`, `eqv`, `nand`, `andc`, `orc`, `extsh`, `extsb`, `cntlzw`, `rlwinm`, `rlwimi`, `rlwnm`, `slw`, `srw`, `ori`/`oris`, `xori`/`xoris`, and internal unconditional branches with LR updates for linking forms). Arithmetic destinations follow the PPC RT field and use RA/RB as sources; logical and unary X-form instructions follow their distinct PPC RS/RA operand fields. Internal branches are relocated after translation, including 32-bit guest-address wraparound at `0xffffffff`; blocks containing duplicate wrapped instruction addresses are rejected. Unsupported instructions and external branch targets fail explicitly.
- A POSIX executable-memory allocation/sealing abstraction. This is infrastructure only; it is not a PowerPC JIT compiler.
- Bounded XEX2 fixed-header and optional-header-table inspection, including structural parsing of import-library names, versions, IDs, and raw thunk values.
- A bounded XEX2 image loader for files explicitly marked unencrypted and uncompressed: validates the embedded PE32 PowerPC/Xbox headers, section ranges, image base, and entry point, then returns an RVA-laid-out guest image.
- Read-only XDVDFS volume/directory inspection and bounded reads of individual stored files.
- Synthetic unit tests for decoding, interpretation, ARM64 text emission, guest memory, executable-memory lifecycle, XEX header parsing, and XDVDFS structures.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/nr360 38600001 60641234
./build/nr360-recompile 1000 block.bin 38600001 38630002 4bfffff8
./build/nr360-run homebrew-raw.bin 4096 4096 100000
./build/nr360 inspect-xex title.xex
./build/nr360 load-xex homebrew-uncompressed.xex
./build/nr360 inspect-xdvdfs game-image.iso
./build/nr360 extract-xdvdfs game-image.iso extracted-game
```

## Limitations

This is **not a working Xbox 360 emulator or commercial-game launcher**. It now includes a bounded interpreter runner for raw, big-endian PowerPC instruction images, intended for synthetic tests and unprotected homebrew experiments.

### PowerPC and ARM64

The implemented PowerPC instruction set is only a small subset and cannot run commercial games. Floating point, VMX128, broad condition-register semantics, exceptions, full 64-bit semantics, many branches, and numerous common instructions remain unsupported. The interpreter models `bclr` and `bcctr`; the AArch64 machine-code backend does not yet lower indirect branches and rejects them explicitly.

The assembly-text emitter remains available for a broader experimental subset, including selected memory, rotate, compare, carry, and conditional-branch operations. The AArch64 machine-code backend uses x19 for guest GPRs and x20 for `CpuState`. It lowers the modeled CR operations (`cmpwi`, `cmplwi`, `cmpw`, `cmplw`, `andi.`, `andis.`, `mfcr`, and masked `mtcrf`), selected LR/CTR transfers, linked unconditional branches, and direct `bc` branches whose targets are within the compiled block. It also updates XER[CA] for `addic`, `addic.`, `subfic`, `addze`, `addme`, `addc`, `adde`, `subfc`, and `subfe`; The interpreter models OE/OV/SO updates for selected arithmetic operations (`addo`, `addco`, `addeo`, `subfco`, `subfeo`, `addzeo`, `addmeo`, `subfo`, `mullwo`, and `nego`). The machine-code backend currently lowers OE for `addo`, `addco`, `subfco`, `addzeo`, `addmeo`, `subfo`, and `nego`; OE forms of `adde`, `subfe`, and `mullw` remain rejected explicitly. This is partial arithmetic-status support, not complete XER semantics. Indirect conditional branches through LR/CTR are still rejected by the machine-code backend. The translator emits raw AArch64 bytes and resolves only supported in-block branch targets. The dynamic recompiler invokes cached blocks on AArch64 hosts, but this path has not been validated against real Xbox 360 binaries. Guest-memory mapping in the generated-code ABI and a complete Xbox ABI/runtime are not implemented.

### Memory and JIT

GuestMemory is a bounded software memory model; its configured capacity is not equivalent to physical RAM available on an iPhone. The dynamic recompiler caches translated blocks and calls them on AArch64 hosts. Its executable-memory allocator now separates the Apple iOS callback-based JIT write path from the macOS per-thread write-protection path, and requests executable permission on MAP_JIT mappings. Its current translator subset is still narrow; the generated-code ABI currently exposes guest GPR storage only and has no guest-memory mapping, conditional branch lowering, CR/XER handling, block exits, invalidation from guest writes, or Xbox runtime integration. The executable-memory component uses platform memory APIs; iOS may deny executable generated memory unless the app has an appropriate JIT entitlement/runtime environment. This repository still has no signed iOS app or IPA.

### XEX and disc loading

The XEX2 reader validates the fixed header, optional-header table, and import-library metadata. `load_xex2_uncompressed_image` additionally loads only images whose file-format metadata explicitly declares encryption type NONE and compression type NONE. It validates the embedded PE32 PowerPC/Xbox headers and section bounds, and returns the image bytes laid out by RVA with a guest base and entry point. It does not decrypt encrypted images, decode BASIC/LZX compression, patch IATs, resolve thunk values to Xbox kernel/XAM exports, apply runtime relocations, or create a runnable Xbox process. Retail XEX files are commonly encrypted and/or compressed, so this restricted loader does not imply general game compatibility.

The XDVDFS reader inspects supported volume/directory structures, reads individual stored files, and can extract raw stored file bytes to a new host directory with path-traversal and duplicate-name checks. It is not a complete Xbox 360 disc loader. Extraction does not decrypt or decompress protected content.

### Xbox 360 runtime

There is a restricted XEX2-to-guest-image loader for unencrypted/uncompressed PE32 PowerPC images, but no general retail XEX loader, Xbox kernel/API compatibility implementation, GPU/audio/input runtime, scheduler, thread model, or complete process environment. `nr360-run` accepts only a raw big-endian PowerPC code image with explicit guest base, entry address, and instruction budget; it does not accept a normal XEX or disc image. A future API layer must implement and test individual documented interfaces; unknown imports must fail explicitly rather than pretending to be supported.

### iOS and IPA

There is no iOS application target, IPA packaging, code signing, or tested on-device runtime. The C++ runtime can be integrated into an AArch64 iOS app only where the app's signing and iOS policy permit JIT memory execution. GitHub Actions currently builds and tests the portable C++ prototype on Ubuntu. Creating an installable iOS app will require an iOS application layer, an Apple build/signing environment, and a substantially more complete runtime.

Only use game files and development materials you are legally entitled to use. This project does not attempt to bypass disc security or commercial protections.


### Additional PowerPC translation coverage

The partial decoder/interpreter/ARM64 emitter also supports `mflr`, `mtlr`, `mfctr`, `mtctr`, indexed `lbzx`/`lhzx`/`lhax`/`lwzx` and `stbx`/`sthx`/`stwx`, plus signed displacement load `lha` and carry-aware `addic`, `addic.`, `subfic`, `addze`, `addme`, `addc`, `adde`, `subfc`, and `subfe` in the ARM64 backend. This is not complete PowerPC or Xbox 360 compatibility; unsupported instructions remain explicitly unsupported.
