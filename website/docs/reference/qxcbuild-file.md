# The `qxcbuild.yml` File

Every source bundle must contain `qxcbuild.yml` at its root. The document requires two top-level
mappings: `targets` for compilation settings and `outputs` for artifact paths:

```yaml
targets:
  linux-x64:
    platform: linux
    cpu: x64
    environment: glibc
    backend: llvm
    build_type: Release
    modules:
      RUNTIME:
        source: runtime
      std:
        source: std
      app:
        source: app
        options:
          tracing_enabled: false
outputs:
  linux-x64/app:
    target: linux-x64
    type: executable
    main_module: app
```

The filename is exact. The loader does not search for alternate `.yaml` names
or a manifest in a parent directory. The root value and each target, module,
output, backend-options, and stepping value use the mapping or sequence shape
specified below. Unknown fields are rejected rather than ignored. Field names and enumerated string values are case-sensitive, except that
`build_type` ignores ASCII case and underscores.

## Top-level sections

Only `targets` and `outputs` are accepted at the root. Each target key names a
compilation configuration. Each output key is a globally unique, exact path
relative to `<qxc-output>/output`, and its required `target` field selects a
configured target. Neither a separate output name nor a `path` field is used.

An empty `outputs: {}` mapping is valid. A target with no outputs still runs
its enabled static tests and emits no implicit binary. The former root-level
target format and target-nested `outputs` are rejected.

## Target identity

Target names are single portable filename components because diagnostic artifacts
are written beneath `build/<target-name>`. Names contain only ASCII letters,
digits, underscores, hyphens, and periods, with a maximum length of 255 bytes.
Empty names, `.` and `..`, names ending in a period, and reserved Windows device
names are rejected. Target names must be unique under ASCII case folding.
Validation applies to every configured target before target selection.

The current target-level keys are:

| Key | Accepted current values or shape | Default or requirement |
| --- | --- | --- |
| `platform` | `linux`, `windows`, `macos`, `freebsd`, `openbsd`, or `jvm` | Required for a native target |
| `cpu` | `x64`, `x86`, `ARM32`, `ARM64`, `RISCV32`, `RISCV64`, `z_arch`, `POWERPC64LE`, `SPARC64`, `LOONGARCH64`, or `jvm` | Required for a native target |
| `binary` | `elf`, `macho`, `pe`, or `wasm` on a native target | Derived from `platform` |
| `environment` | `glibc`, `musl`, `bionic`, `msvc`, `ucrt`, `cygwin`, `static`, `libsystem`, `bsd_libc`, or `freestanding` | Derived from `platform` |
| `macho_config` | Mach-O metadata mapping with `minimum_os_version` | Minimum OS version `11.0.0`; valid only for Mach-O targets |
| `backend` | `llvm` or `experimental_cortado` | `llvm` for native; `experimental_cortado` for JVM |
| [`backend_llvm_options`](#llvm-options) | Low-level LLVM override for `build_type` | Inherits the Quxlang build type |
| `backend_cortado_options` | Cortado defaults for the target | `mode: standard` |
| `unimplemented_compiles` | Boolean permission to generate `UNIMPLEMENTED` | `true` |
| [`build_type`](#build-types-and-policies) | Named build type | `Development` |
| `run_static_tests` | Boolean control for source static-test execution | `true` |
| `steppings` | Ordered native CPU stepping sequence | Compiler-selected when omitted |
| `modules` | Logical-to-source module map | Needed for every logical module used by an output |

A native target requires `platform` and `cpu`. Linux defaults to ELF with
`static`, Windows to PE with `msvc`, macOS to Mach-O with `libsystem`, and
FreeBSD and OpenBSD to ELF with `bsd_libc`. The `binary` and `environment` keys
can override these defaults subject to the target restrictions below.

The following target declarations use the default binary format and environment.

```yaml
targets:
  freebsd-x64:
    platform: freebsd
    cpu: x64
  openbsd-x64:
    platform: openbsd
    cpu: x64
  linux-powerpc64le:
    platform: linux
    cpu: POWERPC64LE
  linux-sparc64:
    platform: linux
    cpu: SPARC64
  linux-loongarch64:
    platform: linux
    cpu: LOONGARCH64
```

The FreeBSD and OpenBSD platforms require `cpu: x64`, `binary: elf`, and
`environment: bsd_libc`. Other platforms reject `bsd_libc`. Each BSD executable
requires `MODULE(RUNTIME)::PROGRAM_START`. The ELF linker resolves the logical
library names `libc` and `pthread` to target-specific shared libraries. The
[target matrix](../status/targets.md#freebsd-and-openbsd) identifies the
runtime loader and library versions.

The CPUs `POWERPC64LE`, `SPARC64` and `LOONGARCH64` require `platform: linux`,
`binary: elf` and `environment: static`. Each CPU uses ELF64, 64-bit pointers,
16-byte stack alignment and DWARF exception frames. Each CPU name also
selects the corresponding GNU assembly dialect in `ASM_PROCEDURE`.

| CPU | Instruction set and calling convention | Byte order |
| --- | --- | --- |
| `POWERPC64LE` | PowerPC 64-bit (LE) with the POWER8 instruction set and ELFv2 ABI | Little-endian |
| `SPARC64` | SPARC V9 with a biased stack pointer and register windows | Big-endian |
| `LOONGARCH64` | LoongArch 64-bit with the LP64D floating-point ABI | Little-endian |

A JVM target may select `jvm` through `platform` or `cpu` and defaults to the
Cortado backend. It cannot configure `binary`, `environment`, or native CPU
steppings. Mixing the JVM platform with a native CPU, or a native platform with
the JVM CPU, is rejected.

LLVM options are invalid on a Cortado target, and Cortado options are invalid
on an LLVM target. The LLVM backend cannot target the JVM; Cortado currently
requires the JVM.

Schema acceptance does not make every platform/CPU/binary cross-product
linkable. The compiler produces ELF executables and unit-test suites on
Linux, FreeBSD and OpenBSD. It also supports Mach-O on macOS, PE on Windows
and the Cortado backend on the JVM. Other accepted
format values must still have a matching backend and linker path.

These fields supply the source predicates documented on
[Availability and targets](availability-and-targets.md).

### Mach-O deployment metadata

`macho_config.minimum_os_version` sets the `minos` field of `LC_BUILD_VERSION`
for the target's linked Mach-O executables. The version accepts one to three
unsigned decimal components: `major`, `major.minor`, or `major.minor.patch`.
Missing minor and patch components are zero. The major component ranges from
0 to 65535; the minor and patch components range from 0 to 255. Omission retains
`11.0.0`.

```yaml
targets:
  macos-arm64:
    platform: macos
    cpu: ARM64
    macho_config:
      minimum_os_version: "14.4"
```

The mapping is rejected on non-Mach-O targets. Unknown fields and malformed or
out-of-range versions are rejected. The setting controls output deployment
metadata; it does not validate the availability of imported symbols or change
the SDK version field.

Linux targets with `cpu: ARM32` use the ARMv7-A instruction set with NEON and
VFP, little-endian ELF32, and the GNU EABI core-register calling convention for
floating-point arguments. Static executables provide process startup, system
calls, thread-local storage, native threads, and DWARF `.eh_frame` exception
unwinding. ARM32 assembly procedures execute in ARM state.

On Linux, RISC-V 32-bit (`cpu: RISCV32`) uses RV32GC, little-endian ELF32
and the ILP32D calling convention. RISC-V 64-bit (`cpu: RISCV64`) uses
RV64GC, little-endian ELF64 and the LP64D calling convention. Both targets
require `I`, `M`, `A`, `F`, `D`, `C`, `ZICSR`, and `ZIFENCEI`.
The stack alignment is 16 bytes. Static
executables provide process startup, system calls, thread-local storage,
native threads, and DWARF `.eh_frame` exception unwinding. Assembly procedures
select `RISCV32` or `RISCV64`. Dotted instruction mnemonics use GNU assembly
syntax. Code generation and assembly disable linker relaxation.

```yaml
targets:
  linux-riscv64:
    platform: linux
    cpu: RISCV64
    backend: llvm
```

## Module mappings

The key under `modules` is the logical name visible to source imports. `source`
names a directory under the bundle's `modules/` tree. Different targets may map
one logical name to different source modules. When `source` is omitted, it
defaults to the logical module name.

Each module mapping accepts only `source` and `options`:

```yaml
modules:
  app:
    source: app_2_0
    options:
      tracing_enabled: true
      retry_count: 4
```

The source directory must exist in the bundle and contain a `sources/`
directory. Option names are resolved against `OPTION` declarations in the
logical module, and their scalar values must match the declared option kinds.

`RUNTIME` is the target's runtime module. Source outside it refers to that
logical module with `RUNTIME_MODULE` where a direct absolute reference is
required.

An `options` map supplies the logical module's declared
[build options](build-options.md).

## Outputs

The two currently artifact-producing output forms are:

- `executable`, which selects `main_module` and normally its `::main`
  functanoid; and
- `unit_test_suite`, which selects `test_modules` whose `UNIT_TEST` declarations
  are collected.

An executable can name `main_functanoid` explicitly when it needs an entry
other than `::main#()`. `main_module` is valid only for an executable;
`test_modules` is valid only for a unit-test suite; and a unit-test suite cannot
set `main_functanoid`.

Every output mapping requires `target` and `type` and accepts only `main_module`,
`test_modules`, `main_functanoid`, [`backend_llvm_options`](#llvm-options),
`backend_cortado_options`, `build_type`, and `policies` in addition to those fields. For an executable,
`main_module` defaults to `main` and `main_functanoid` defaults to `::main#()`.
For a unit-test suite, `test_modules: all` selects every logical module configured
by the output's target. An omitted `test_modules` field has the same meaning.
An explicit list must be nonempty, contain no duplicates, and name configured
logical modules. A list entry named `all` refers to the logical module with that
name. Other scalar values, null values, and mappings are rejected.

The configuration schema also recognizes `shared_library`, `static_library`,
and `image` output kinds. Current LLVM and Cortado artifact generation does not
emit those kinds, so they are reserved rather than usable output forms.

Output keys must be nonempty, normalized relative file paths using `/` between
components. Absolute paths, `.` or `..` components, repeated separators,
trailing separators, nonportable filename characters, Windows device names,
and components longer than 255 bytes are rejected. Components cannot end in a
space or period. Paths cannot duplicate another output after ASCII case folding
or use another output's file path as a directory.

The key is literal: use `windows/app.exe` or `java/app.jar` when those extensions
are wanted. The compiler creates parent directories and never appends a suffix.
Outputs can share a directory with distinct filenames, or use the same filename
in different directories. All configuration entries, including output paths
and target references, are validated before target filtering.

## Build types and policies

The target's `build_type` defaults to `Development`. Each output inherits
the target's build type unless the output specifies its own `build_type`.
Build type names ignore ASCII case and underscores. In this configuration,
the executable inherits `Debug` from the `linux-x64` target.

```yaml
targets:
  linux-x64:
    platform: linux
    cpu: x64
    build_type: Debug
    modules:
      RUNTIME:
        source: runtime
      app:
        source: app
outputs:
  linux-x64/app-debug:
    target: linux-x64
    type: executable
    main_module: app
```

For native outputs, the effective [LLVM build type](#llvm-options) selects
the optimization level, [source debug information](compiler-output.md#source-debugging)
and default compilation policies. The **Checks** column covers assertions,
invariant checks, bounds checks and overflow checks.

| Build type | LLVM optimization | DWARF 5 debug information | Checks | `UNIMPLEMENTED` panics |
| --- | --- | --- | --- | --- |
| `Development` (default) | `O1` | Yes | Enabled | Enabled |
| `Debug` | None | Yes | Enabled | Enabled |
| `DebugOpt` | `O1` | Yes | Enabled | Enabled |
| `DebugCompact` | `Oz` | Yes | Enabled | Enabled |
| `DebugCompactOpt` | `Os` | Yes | Enabled | Enabled |
| `Quick` | `O1` | No | Disabled | Enabled |
| `Compact` | `Oz` | No | Disabled | Enabled |
| `CompactOpt` | `Os` | No | Disabled | Enabled |
| `Release` | `O3` with full LTO | No | Disabled | Disabled |
| `ReleaseDbgSym` | `O3` with full LTO | Yes | Disabled | Disabled |

`Debug` and `Quick` emit independent procedure objects. `Development`,
`Release` and `ReleaseDbgSym` optimize each procedure before optimizing the
linked component. All LLVM build types apply the same
[aliasing rules](external-memory.md#aliasing-and-lifetime).

An output's `policies` mapping can override each default independently.
[Compilation Policies](compilation-policies.md#output-configuration) lists
the Boolean keys and their effects.

## Backend modes

The source bundle specifies the backend options. The [command line](compiler-output.md)
provides no optimization flag to override them.

### LLVM options

!!! warning "LLVM build options do not enable frontend optimizations"
    The target's `build_type` defaults to `Development`. Setting
    `backend_llvm_options.build_type` does not change the frontend build type.
    Setting `build_type: Release` directly on the target enables release
    optimizations in both the frontend and LLVM.

The optional `backend_llvm_options` mapping is valid on an LLVM target and
on any output that selects that target. Its only field, `build_type`, accepts
the [build type names](#build-types-and-policies) listed above. An empty
mapping supplies no override.

QXC rejects the shorter key `llvm_options`, non-mapping values, unknown
fields and LLVM options on Cortado targets or their outputs.

QXC selects the effective LLVM build type in order of decreasing precedence.

1. The output's `backend_llvm_options.build_type`.
2. The target's `backend_llvm_options.build_type`.
3. The output's `build_type`.
4. The target's `build_type`, which defaults to `Development`.

If the output's explicit `build_type` differs from the target's explicit
`backend_llvm_options.build_type`, QXC rejects the output unless it also
specifies `backend_llvm_options.build_type`.

The frontend build type controls the default
[CPU steppings](cpu-capabilities-and-steppings.md#stepping-configuration).
For example, a default x64 target uses one stepping even when LLVM alone
uses `Release`. A target with `build_type: Release` uses all four default
x64 steppings. An explicit `steppings` sequence overrides these defaults.

### Cortado options

The `backend_cortado_options` mapping accepts `mode: standard` and
`mode: address_sanitizer`. Cortado output settings replace the target settings
for that output. QXC rejects Cortado options on LLVM targets and their outputs.

!!! warning "JVM Backend"
    Binaries produced by the JVM backend have no optimizations (even if optimizations are enabled) and 
    extremely poor performance. Future work may improve this, but the JVM backend code is at usually 
    around 100x slower than native code, which tends to be competitive with or beat `gcc -O2`.
