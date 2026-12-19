# Targets

A Quxlang target combines a platform, a CPU, a binary format, an environment,
and a backend. The [`qxcbuild.yml` reference](../reference/qxcbuild-file.md)
specifies the configuration keys. This page records which combinations the
compiler accepts, which combinations the test bundle builds, and which
combinations have recorded execution results.

The terms Checked, Built, and Executed are defined in the
[status vocabulary](index.md#status-vocabulary).

## Target matrix

The test bundle (`quxlang/tests/testdata/testbundle/qxcbuild.yml`) configures
fifteen targets. Every configured target uses the LLVM backend. Each target is
Built, and each target configures at least one `unit_test_suite` output.

| Bundle target | Platform | CPU | Binary format | Environment | Checked by CTest | Unit-test suite | Recorded execution |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `linux-x64` | `linux` | `x64` | ELF | `static` (default) | Yes | Yes | Unit-test suite on the Linux x64 host |
| `linux-x64-glibc` | `linux` | `x64` | ELF | `glibc` | Yes | Yes | Unit-test suite on the Linux x64 host |
| `linux-x86` | `linux` | `x86` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-arm64` | `linux` | `ARM64` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-arm32` | `linux` | `ARM32` | ELF | `static` (default) | No | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-riscv32` | `linux` | `RISCV32` | ELF | `static` (default) | No | Yes | Quick and Release unit-test suites under Linux 7.3.9 in QEMU |
| `linux-riscv64` | `linux` | `RISCV64` | ELF | `static` (default) | No | Yes | Quick and Release unit-test suites under Linux 7.3.9 in QEMU |
| `linux-z-arch` | `linux` | `z_arch` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU |
| `linux-powerpc64le` | `linux` | `POWERPC64LE` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 4 KiB and 64 KiB pages |
| `linux-sparc64` | `linux` | `SPARC64` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 8 KiB pages |
| `linux-loongarch64` | `linux` | `LOONGARCH64` | ELF | `static` (default) | Yes | Yes | Unit-test suite under Linux 7.3.9 in QEMU with 16 KiB pages |
| `freebsd-x64` | `freebsd` | `x64` | ELF | `bsd_libc` (default) | Yes | Yes | Unit-test suite under FreeBSD 15.2 in QEMU |
| `openbsd-x64` | `openbsd` | `x64` | ELF | `bsd_libc` (default) | Yes | Yes | Unit-test suite under OpenBSD 8.0 in QEMU |
| `windows-x64` | `windows` | `x64` | PE | `msvc` (default) | Yes | Yes | None; execution is unverified |
| `macos-arm64` | `macos` | `ARM64` | Mach-O | `libsystem` (default) | Yes | Yes | Exception-handling validation stated by the Reference; the [documentation example programs](../examples/index.md) are built and run on this target |

The columns have the following meaning.

- **Checked by CTest.** The compiler build registers one CTest case named
  `qxc_check_test.<target>` for each of twelve targets. Each case runs
  `qxc check` on the test bundle, which evaluates every frontend stage and the
  enabled static tests of the target. The cases perform no code generation.
  `linux-arm32`, `linux-riscv32`, and `linux-riscv64` have no such case.
- **Unit-test suite.** The target has an output of type `unit_test_suite`. The
  suite is an executable that runs the `UNIT_TEST` and `DUAL_TEST`
  declarations of the selected modules.
- **Recorded execution.** The column states the evidence in the repository
  that a generated executable for the target has run.

No automated test in the repository executes a generated executable. The
project rules require a contributor to run the unit-test suite of the host
platform and to confirm that the complete bundle compiles for every target
before a change is complete. The
[Exception Handling reference](../reference/exceptions.md#constant-evaluation-and-native-support)
lists the targets with validated native unwinding. Both Linux x64 suites ran
natively. The other recorded Linux and BSD unit-test runs used QEMU system
emulation. Each guest ran
the generated test executable with its own kernel and loopback network
interface. The x86, ARM32 and RISC-V 32-bit executables ran under the
compatibility modes of the corresponding 64-bit kernels.

## Configured outputs

| Bundle target | Executables | Unit-test suites | Benchmark outputs |
| --- | --- | --- | --- |
| `linux-x64` | `helloworld` (`Release`), `offscreen` (`quick`) | `tests` (`quick`) | `benchmarks` suite, `benchmark-copy` executable (`Release`) |
| `linux-x64-glibc` | None | `tests` (`quick`) | None |
| `linux-x86` | `thread-smoke` | `tests` (`quick`) | None |
| `linux-arm64` | `helloworld` (`quick`), `helloworld.dbg` (`Debug`), `offscreen` (`quick`) | `tests` (`quick`) | None |
| `linux-arm32` | `helloworld` (`quick`) | `tests` (`quick`) | None |
| `linux-riscv32` | `helloworld` (`Quick`), `helloworld.dbg` (`Debug`), `helloworld.release` (`Release`), `stepping-demo` (`Release`) | `tests` (`Quick`), `tests.release` (`Release`) | None |
| `linux-riscv64` | `helloworld` (`Quick`), `helloworld.dbg` (`Debug`), `helloworld.release` (`Release`), `stepping-demo` (`Release`) | `tests` (`Quick`), `tests.release` (`Release`) | None |
| `linux-z-arch` | None | `tests` (`Development`, the default build type) | None |
| `linux-powerpc64le` | `argv-case` (`quick`) | `tests` (`quick`) | None |
| `linux-sparc64` | `argv-case` (`quick`) | `tests` (`quick`) | None |
| `linux-loongarch64` | `argv-case` (`quick`) | `tests` (`quick`) | None |
| `freebsd-x64` | `argv-case` (`quick`) | `tests` (`quick`) | None |
| `openbsd-x64` | `argv-case` (`quick`) | `tests` (`quick`) | None |
| `windows-x64` | `stepping-demo.exe` (`Release`) | `tests.exe` (`Development`) | None |
| `macos-arm64` | `stepping-demo`, `integer-blur` (`Release`) | `tests` (`Development`) | `benchmarks` suite, `benchmark-numeric` and `benchmark-copy` executables (`Release`) |

The RISC-V unit-test suites select the modules `RUNTIME`, `std`, `syscall`,
`posix`, `io`, `compress`, `png`, `dynamic`, `xdl`, `net`, `crypto`, `tls`, `quic`,
`http`, `protobuf`, `grpc`, `json`, `xml` and `tests`.

The separate `helloworld.dbg` executable on ARM64 and both RISC-V targets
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
| `cpu` | `x64`, `x86`, `ARM32`, `ARM64`, `RISCV32`, `RISCV64`, `z_arch`, `POWERPC64LE`, `SPARC64`, `LOONGARCH64`, `jvm` | All native values on `linux`, `x64` on `windows`, `freebsd` and `openbsd`, and `ARM64` on `macos` | Other platform and CPU pairs are not built by the test bundle. |
| `binary` | `elf`, `macho`, `pe`, `wasm` | `elf`, `macho`, `pe`, each as the platform default | `wasm` is reserved: the LLVM backend has no target triple or unwind format for the value. |
| `environment` | `glibc`, `musl`, `bionic`, `msvc`, `ucrt`, `cygwin`, `static`, `libsystem`, `bsd_libc`, `freestanding` | `static` and `glibc` on `linux`, `msvc` on `windows`, `libsystem` on `macos` and `bsd_libc` on both BSD platforms | `musl`, `bionic`, `ucrt`, `cygwin`, and `freestanding` are accepted and set the corresponding `ENVIRONMENT_IS_*` predicate. The test bundle and the standard modules contain no support for them. |
| `backend` | `llvm`, `experimental_cortado` | `llvm` | `experimental_cortado` is [Experimental](backends.md#cortado-backend). |

The LLVM backend links ELF executables for Linux, FreeBSD and OpenBSD,
Mach-O executables for macOS, and PE executables for Windows. Every other
platform and binary-format pair is rejected with the diagnostic
`LLVM output kind is not supported`.

## Notes for each target family

### Linux x64 and x86

The `static` environment produces statically linked executables that issue
system calls directly. The `glibc` environment produces dynamically linked
executables. The ELF linker contains a dynamic-loader path for x64, x86, and
ARM64 and resolves the Linux library name `glibc`. The test bundle builds the
`glibc` environment for x64 only, and the `posix` module declares its glibc
mutex interface for x64 only.

The x86 suite checks 64-bit rotation cycles and atomic read-modify-write
operations on signed and unsigned 64-bit operands.

### Linux ARM64

The `linux-arm64` target is Built with the `quick` and `Debug` build types.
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

The `RISCV32` and `RISCV64` CPUs use the RV32GC and RV64GC instruction sets.
The compiler fixes the extensions `I`, `M`, `A`, `F`, `D`, `C`, `ZICSR`, and
`ZIFENCEI` to enabled in every stepping, selects the ILP32D and LP64D calling
conventions, and disables linker relaxation. A stepping that disables a
required extension is rejected.

Both targets passed the Quick and Release unit-test suites under Linux
in QEMU. Hardware execution remains unverified. CTest does not check
either target.

### Linux z/Architecture

The `z_arch` CPU uses the LLVM architecture name `s390x`. The test bundle
builds a unit-test suite with the `Development` build type and every
configured module. The suite covers the extension of narrow integer
arguments to full registers on direct and indirect `CCALL` calls.

### Linux PowerPC64, SPARC V9 and LoongArch64

These static targets issue Linux system calls directly. The PowerPC64
target uses little-endian ELFv2 and the POWER8 instruction set. Direct calls
share the table of contents register. The big-endian SPARC V9 target uses
a stack bias of 2047 bytes. The LoongArch64 target uses the LP64D ABI with
linker relaxation disabled.

The kernel tests exercise local-exec thread-local storage, native unwinding,
socket readiness, UDP segmentation and io_uring. The SPARC64 UDP segmentation
test ran under a guest kernel. QEMU user-mode emulation on a little-endian
host can pass the segment size to the host kernel in guest byte order.

### FreeBSD and OpenBSD

The x64 targets link against the native runtime libraries. The compiler builds
the dynamic symbol tables and program headers without a host sysroot.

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

### Windows x64

The Windows target uses the PE binary format and the `msvc` environment. The
PE linker accepts x86, x64, and ARM64 machine types. The runtime module in the
test bundle supplies the `PROGRAM_START` and `CHECK_STACK` assembly procedures
for x64 only, so x64 is the only Windows CPU with a complete startup path.

The `windows-x64` target is the only bundle target that configures explicit
CPU steppings: x86-64 feature levels 1 through 4 and one AMD-specific
stepping tuned for Zen 1.

Windows executables are produced by cross-compilation. The Reference states
that Windows execution remains unverified. The PE linker rejects optional
imports (`Optional Windows imports are not supported by static PE import
tables`).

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

## Planned platforms and CPUs

The home page states the following intentions. The repository contains no
implementation of any item in this table.

| Item | Kind | Status |
| --- | --- | --- |
| GNU Hurd and other open-source operating systems | Platform | Planned |
| WebAssembly | Binary format | Reserved syntax. The `binary: wasm` value and the `BINARY_WASM` predicate exist; the LLVM backend rejects the format. |

## Output kinds

| Output `type` | Status | Notes |
| --- | --- | --- |
| `executable` | Implemented | Linked for Linux ELF, macOS Mach-O, and Windows PE. |
| `unit_test_suite` | Implemented | Built for every target in the test bundle. |
| `benchmark_suite` | Implemented | Built by the test bundle for `linux-x64` and `macos-arm64`. |
| `benchmark_executable` | Implemented | Built by the test bundle for `linux-x64` and `macos-arm64`. |
| `shared_library` | Reserved syntax | The configuration loader accepts the value. The LLVM backend rejects the output with `LLVM output kind is not supported`. |
| `static_library` | Reserved syntax | Same behavior as `shared_library`. |
| `image` | Reserved syntax | Same behavior as `shared_library`. |

The `qxcbuild.yml` reference specifies the `executable` and `unit_test_suite`
kinds. The benchmark kinds are accepted by the loader and used by the test
bundle. The Reference does not specify them.

## Unwind formats

The compiler selects the DWARF `.eh_frame` unwind format for every ELF,
Mach-O, and PE target. `UNWIND_FORMAT_IS_DWARF_EH_FRAME` is therefore `TRUE` on
every such target, and the predicates `UNWIND_FORMAT_IS_NONE`,
`UNWIND_FORMAT_IS_ARM_EHABI`, `UNWIND_FORMAT_IS_WINDOWS_SEH`,
`UNWIND_FORMAT_IS_SJLJ`, and `UNWIND_FORMAT_IS_WASM` are `FALSE`. No unwind
format is defined for the `wasm` binary format or for a JVM target; evaluation
of an unwind-format predicate on such a target is a compiler error.

## Compiler host platforms

The compiler is developed with Clang and libc++. The project README describes
GCC, libstdc++, and MSVC as toolchains that work intermittently. The project
rules state that building the compiler on Ubuntu is unreliable and recommend
an Arch-based container image. The README lists LLVM 22 as a dependency.

The host platform does not affect generated output. A `qxc` executable on any
host cross-compiles every configured target.
