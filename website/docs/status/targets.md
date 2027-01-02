# Targets

A Quxlang target combines a platform, a CPU, a binary format, an environment
and a backend. The [`qxcbuild.yml` reference](../reference/qxcbuild-file.md)
specifies the configuration keys. The [status vocabulary](index.md#status-vocabulary)
defines the coverage terms in the matrix.

## Target matrix

The test bundle (`quxlang/tests/testdata/testbundle/qxcbuild.yml`) defines a
`unit_test_suite` output at `<target>/test_suite` for each of the 16 targets
below. All use LLVM and the default [`Development` build type](../reference/qxcbuild-file.md#build-types-and-policies).

| Bundle target | Platform | CPU | Binary format | Environment | CTest check | Recorded execution |
| --- | --- | --- | --- | --- | --- | --- |
| `linux-x64` | `linux` | `x64` | ELF | `static` (default) | Yes | Unit-test suite on the Linux x64 host |
| `linux-x64-glibc` | `linux` | `x64` | ELF | `glibc` | Yes | Unit-test suite on the Linux x64 host |
| `linux-x86` | `linux` | `x86` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-arm64` | `linux` | `ARM64` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-arm32` | `linux` | `ARM32` | ELF | `static` (default) | No | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-riscv32` | `linux` | `RISCV32` | ELF | `static` (default) | No | Quick and Release unit-test suites under Linux 7.3.9 in QEMU |
| `linux-riscv64` | `linux` | `RISCV64` | ELF | `static` (default) | No | Quick and Release unit-test suites under Linux 7.3.9 in QEMU |
| `linux-z-arch` | `linux` | `z_arch` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-powerpc64le` | `linux` | `POWERPC64LE` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 4 KiB and 64 KiB pages |
| `linux-sparc64` | `linux` | `SPARC64` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 8 KiB pages |
| `linux-loongarch64` | `linux` | `LOONGARCH64` | ELF | `static` (default) | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 16 KiB pages |
| `freebsd-x64` | `freebsd` | `x64` | ELF | `bsd_libc` (default) | Yes | Unit-test suite under FreeBSD 15.2 in QEMU |
| `openbsd-x64` | `openbsd` | `x64` | ELF | `bsd_libc` (default) | Yes | Unit-test suite under OpenBSD 8.0 in QEMU |
| `windows-x64` | `windows` | `x64` | PE | `msvc` (default) | Yes | Native exception handling |
| `windows-arm64` | `windows` | `ARM64` | PE | `msvc` (default) | Yes | No native execution recorded |
| `macos-arm64` | `macos` | `ARM64` | Mach-O | `libsystem` (default) | Yes | Native unit tests and [documentation examples](../examples/index.md) |

CMake registers a `qxc_check_test.<target>` case for 13 targets. These cases
run the frontend and enabled static tests. The command below checks all 16
targets, including `linux-arm32`, `linux-riscv32` and `linux-riscv64`.

```sh
qxc check quxlang/tests/testdata/testbundle
```

The **Recorded execution** column summarizes runs documented in the
repository. The [Exception Handling reference](../reference/exceptions.md#constant-evaluation-and-native-support)
records native unwinding on 15 targets. The Windows x64 entry covers that
feature. The macOS test audit in `doc/testing-audit.md` also records native
unit tests. The [example verification script](../examples/index.md#verification-of-all-examples)
builds and runs examples on macOS ARM64, Linux x64 and Linux ARM64.

Both Linux x64 suites ran natively. The other recorded Linux and BSD
unit-test runs used QEMU system emulation. Each guest ran the generated test
executable with its own kernel and loopback network interface. The x86, ARM32
and RISC-V 32-bit executables ran in the compatibility modes of the
corresponding 64-bit kernels. On Linux, [conditional skips](known-issues.md#conditional-skips)
can limit io_uring coverage.

## Configured outputs

The command `qxc build quxlang/tests/testdata/testbundle tmp/tests macos-arm64`
writes the suite to `tmp/tests/output/macos-arm64/test_suite`. The same naming
rule applies to every target, including both Windows targets.

The `linux-riscv32` and `linux-riscv64` suites explicitly select the
[30 standard and supporting modules](standard-modules.md#modules) and
`tests`. The other suites select all mapped modules, including the
`foolib` and `barlib` fixtures. The selection controls which `UNIT_TEST` and
`DUAL_TEST` declarations the generated suite collects.

The program bundle at `quxlang/tests/testdata/programs` contains the standalone
executables and two RISC-V `tests.release` suites. Each Release suite selects
21 modules through its own `test_modules` list. The benchmark bundle at
`quxlang/benchmarks/suite` contains the Release benchmark outputs. The
`quxlang/run_bundle.sh` script assembles each bundle with the shared modules
and invokes the compiler selected by `QXC`, which defaults to `qxc` on the
search path.

```sh
quxlang/run_bundle.sh build quxlang/tests/testdata/programs tmp/programs linux-arm64
quxlang/run_bundle.sh build quxlang/benchmarks/suite tmp/benchmarks macos-arm64
```

| Targets | Program outputs | Benchmark outputs |
| --- | --- | --- |
| `linux-x64` | `helloworld`, `offscreen` | `benchmarks`, `benchmark-copy` |
| `linux-x86` | `thread-smoke` | None |
| `linux-arm64` | `helloworld`, `helloworld.dbg`, `offscreen` | None |
| `linux-arm32` | `helloworld` | None |
| `linux-riscv32`, `linux-riscv64` | `helloworld`, `helloworld.dbg`, `helloworld.release`, `stepping-demo`, `tests.release` | None |
| `linux-powerpc64le`, `linux-sparc64`, `linux-loongarch64`, `freebsd-x64`, `openbsd-x64` | `argv-case` | None |
| `windows-x64`, `windows-arm64` | `stepping-demo.exe` | None |
| `macos-arm64` | `stepping-demo` | `benchmarks`, `benchmark-numeric`, `benchmark-copy` |

The `helloworld.dbg` executable on ARM64 and both RISC-V targets
exercises a failing assertion. The fixture compares the zero-initialized
thread-local variable `bif` with 5. The Debug build reports the assertion
failure and exits with status 1.

## Accepted configuration values

The configuration loader accepts more values than the test bundle exercises.
Acceptance by the loader does not establish that a combination generates a
working executable.

| Key | Accepted values | Values exercised by the test bundle | Status of the remaining values |
| --- | --- | --- | --- |
| `platform` | `linux`, `windows`, `macos`, `freebsd`, `openbsd`, `jvm` | `linux`, `windows`, `macos`, `freebsd`, `openbsd` | `jvm` selects the [experimental Cortado backend](backends.md#cortado-backend). |
| `cpu` | `x64`, `x86`, `ARM32`, `ARM64`, `RISCV32`, `RISCV64`, `z_arch`, `POWERPC64LE`, `SPARC64`, `LOONGARCH64`, `jvm` | All native values on `linux`, `x64` and `ARM64` on `windows`, `x64` on `freebsd` and `openbsd`, and `ARM64` on `macos` | Other platform and CPU pairs are not built by the test bundle. |
| `binary` | `elf`, `macho`, `pe`, `wasm` | `elf`, `macho`, `pe`, each as the platform default | The LLVM backend has no target triple or unwind format for `wasm`. |
| `environment` | `glibc`, `musl`, `bionic`, `msvc`, `ucrt`, `cygwin`, `static`, `libsystem`, `bsd_libc`, `freestanding` | `static` and `glibc` on `linux`, `msvc` on `windows`, `libsystem` on `macos` and `bsd_libc` on both BSD platforms | `musl`, `bionic`, `ucrt`, `cygwin`, and `freestanding` are accepted and set the corresponding `ENVIRONMENT_IS_*` predicate. The test bundle and the standard modules contain no support for them. |
| `backend` | `llvm`, `experimental_cortado` | `llvm` | `experimental_cortado` is [Experimental](backends.md#cortado-backend). |

The loader requires x64, ELF and `bsd_libc` for FreeBSD and OpenBSD.
Only those platforms accept `bsd_libc`. The `POWERPC64LE`, `SPARC64` and
`LOONGARCH64` CPUs require Linux, ELF and the `static` environment.
The JVM target rejects `binary`, `environment` and `steppings`.

The LLVM backend links ELF executables for Linux, FreeBSD and OpenBSD,
Mach-O executables for macOS, and PE executables for Windows.

## Notes for each target family

### Linux x64 and x86

The `static` environment produces statically linked executables that issue
system calls directly. In the `glibc` environment the ELF linker resolves the
library name `glibc` to `libc.so.6`. ELF dynamic imports require x64. The
test bundle configures `glibc` on x64, where the `posix` module supplies
the native mutex interface.

The x86 suite checks 64-bit rotation cycles and atomic read-modify-write
operations on signed and unsigned 64-bit operands.

### Linux ARM64

The runtime reads `AT_HWCAP` to detect Advanced SIMD and the combined AES
and polynomial multiplication capability. The `offscreen` program uses
[`xdl`](../standard-modules/xdl/index.md) to load a graphics driver on
static Linux ARM64 and x64.

The optional `quxlang_static_gtests` CTest executable, which registers each
static test of the `tests` module as an individual test case, evaluates the
tests for the `linux-arm64` target. The executable is registered only when
the CMake option `QUXLANG_DISCOVER_STATIC_TESTS` is enabled, and the option is
disabled by default.

### Linux ARM32

The compiler uses the LLVM triple `armv7-unknown-linux-gnueabi-elf` and
reads the thread pointer from the `TPIDRURO` register. The
[`qxcbuild.yml` reference](../reference/qxcbuild-file.md#target-identity)
specifies the instruction set as ARMv7-A with NEON and VFP, little-endian
ELF32, and the GNU EABI core-register convention for floating-point
arguments. Assembly procedures for the `ARM32` tag execute in ARM state.

The ARM32 unit-test suite ran under an ARM64 Linux kernel in QEMU.
CTest does not check the target.

### Linux RISC-V

The RISC-V 32-bit target uses the RV32GC instruction set and the ILP32D
calling convention. The RISC-V 64-bit target uses RV64GC and LP64D.
The compiler enables `I`, `M`, `A`, `F`, `D`, `C`, `ZICSR`, and `ZIFENCEI`
in every stepping and disables linker relaxation. The compiler rejects a
stepping that disables a required extension.

Both targets passed the Quick and Release unit-test suites under Linux
in QEMU. The repository records no RISC-V hardware run.

### Linux z/Arch {: #linux-zarchitecture }

The `z_arch` CPU uses the LLVM architecture name `s390x`. The test bundle
builds a unit-test suite with the `Development` build type and every
configured module. The suite covers the extension of narrow integer
arguments to full registers on direct and indirect `CCALL` calls.

### Linux PowerPC 64-bit (LE), SPARC V9 and LoongArch 64-bit {: #linux-powerpc64-sparc-v9-and-loongarch64 }

These static targets issue Linux system calls directly. The PowerPC 64-bit (LE)
target uses ELFv2 and the POWER8 instruction set. Direct calls
share the table of contents register. The big-endian SPARC V9 target uses
a stack bias of 2047 bytes. The LoongArch 64-bit target uses the LP64D ABI with
linker relaxation disabled.

The kernel tests exercise local-exec thread-local storage, native unwinding,
socket readiness, UDP segmentation and io_uring. The SPARC64 UDP segmentation
test ran under a guest kernel. QEMU user-mode emulation on a little-endian
host can pass the segment size to the host kernel in guest byte order.

### FreeBSD and OpenBSD

The x64 targets link against the native runtime libraries. The compiler builds
the dynamic symbol tables and program headers without a host sysroot.
The logical [import names](../reference/external-procedures.md#freebsd-and-openbsd-library-identities)
`libc` and `pthread` select the C and thread libraries in the table.
FreeBSD accepts versioned and unversioned imports. OpenBSD requires
unversioned imports.

| Target | ELF interpreter | C library | Thread library |
| --- | --- | --- | --- |
| `freebsd-x64` | `/libexec/ld-elf.so.1` | `libc.so.7` | `libthr.so.3` |
| `openbsd-x64` | `/usr/libexec/ld.so` | `libc.so.104.0` | `libpthread.so.28.1` |

The FreeBSD startup procedure requires `__libc_start1`. The OpenBSD target
selects the library versions supplied by OpenBSD 8.0. The runtime uses
POSIX threads, native address waits, kqueue socket readiness and worker
threads for positioned file transfers. The common event API accounts for
the distinct native event record layouts.

The BSD allocator reads the soft data limit (`RLIMIT_DATA`) at initialization.
The smaller of physical memory and the finite data limit determines the cache
budget. The allocator unmaps unused alignment pages around slab and medium
extents. Purged pages can still count against the data limit while they remain
mapped. By default, retained and purged extents each have a separate quota of
one eighth of the budget.

The `allocator_plate_burst_exchange` stress test exchanges 65,536 blocks of
8 KiB across four threads. On BSD, eight rounds limit the simultaneous payload
to 64 MiB. The full suite passed in the OpenBSD 8.0 single-user shell with
its original 128 MiB data limit, 2 MiB stack limit and 64 open file descriptors.

### Windows x64 and ARM64

The Windows targets use the PE binary format and the `msvc` environment.
The runtime supplies `PROGRAM_START` and `CHECK_STACK` for x64 and ARM64.
The ARM64 target uses one baseline stepping by default. The runtime queries
`IsProcessorFeaturePresent` for Advanced SIMD and ARMv8 cryptographic instructions.

The following command builds the ARM64 example at
`tmp/programs/output/windows-arm64/stepping-demo.exe`.

```sh
quxlang/run_bundle.sh build quxlang/tests/testdata/programs tmp/programs windows-arm64
```

The PE linker requires all static imports and rejects `OPTIONAL` imports.
The runtime uses the Quxlang unwinder for native exceptions. It does not
translate Windows structured exceptions.

### macOS ARM64

The macOS target uses the Mach-O binary format and the `libsystem`
environment. The Mach-O linker accepts 64-bit targets only and contains
relocation support for ARM64 and x64. The runtime module supplies
`PROGRAM_START` for ARM64 only, so ARM64 is the only macOS CPU with a complete
startup path.

The default minimum operating-system version in the generated
`LC_BUILD_VERSION` load command is 11.0.0. The test bundle sets
`macho_config.minimum_os_version` to `14.4`. The runtime module documents that
address-based waiting with 8-byte values requires macOS 14.4 or later.

## JVM targets

A target with `platform: jvm` or `cpu: jvm` selects the Cortado backend, which
generates an executable JAR file. The test bundle configures no JVM target.
[Backends](backends.md#cortado-backend) describes the status of the backend.

## Planned platforms and reserved formats

The [home page](../index.md#development-status) lists planned platforms.
The configuration loader also recognizes the WebAssembly binary format.

| Item | Kind | Status |
| --- | --- | --- |
| GNU Hurd and other open-source operating systems | Platform | Planned |
| WebAssembly | Binary format | The loader accepts `binary: wasm` and the compiler implements `BINARY_WASM`. Native code generation rejects the format. |

## Output kinds

| Output `type` | Status | Notes |
| --- | --- | --- |
| `executable` | Implemented | The native linkers support Linux, FreeBSD and OpenBSD ELF, macOS Mach-O and Windows PE. Cortado produces an executable JAR. |
| `unit_test_suite` | Implemented | Every test bundle target defines a suite. |
| `benchmark_suite` | Implemented | The benchmark bundle selects modules with `benchmark_modules` on `linux-x64` and `macos-arm64`. |
| `benchmark_executable` | Implemented | Each output selects one declaration with `benchmark` on `linux-x64` or `macos-arm64`. |
| `shared_library` | Reserved syntax | The configuration loader accepts the value. The LLVM backend rejects the output with `LLVM output kind is not supported`. |
| `static_library` | Reserved syntax | Same behavior as `shared_library`. |
| `image` | Reserved syntax | Same behavior as `shared_library`. |

The `qxcbuild.yml` reference specifies the `executable` and `unit_test_suite`
kinds. The benchmark kinds are accepted by the loader and used by the
benchmark bundle. The Reference does not specify them.

## Unwind formats

The compiler selects the DWARF `.eh_frame` unwind format for every ELF,
Mach-O and PE target, including builds without [source debug information](../reference/compiler-output.md#source-debugging).
`UNWIND_FORMAT_IS_DWARF_EH_FRAME` is therefore `TRUE` on
every such target, and the predicates `UNWIND_FORMAT_IS_NONE`,
`UNWIND_FORMAT_IS_ARM_EHABI`, `UNWIND_FORMAT_IS_WINDOWS_SEH`,
`UNWIND_FORMAT_IS_SJLJ`, and `UNWIND_FORMAT_IS_WASM` are `FALSE`. No unwind
format is defined for the `wasm` binary format or for a JVM target. Evaluation
of an unwind-format predicate on such a target is a compiler error.

## Compiler host platforms

The compiler is developed with Clang and libc++. The project README describes
GCC, libstdc++, and MSVC as toolchains that work intermittently. The project
rules state that building the compiler on Ubuntu is unreliable and recommend
an Arch-based container image. The README lists LLVM 22 as a dependency.

The host platform does not affect generated output. A `qxc` executable on any
host cross-compiles every configured target.
