# Backends

A backend translates the compiler's intermediate representation into an
output artifact. The [`backend` key](../reference/qxcbuild-file.md#target-identity)
selects the backend for a target.

| Backend | `backend` value | Output | Status |
| --- | --- | --- | --- |
| LLVM | `llvm` | Native executables for Linux, FreeBSD and OpenBSD (ELF), macOS (Mach-O), and Windows (PE) | Implemented. Every target in the test bundle uses this backend. |
| Cortado | `experimental_cortado` | Executable JAR files for the Java Virtual Machine | Experimental. The test bundle configures no target for this backend. |
| CLI/CIL | None | None | Planned. The repository contains no code for this backend. |

A native target uses the LLVM backend by default. A target with
`platform: jvm` or `cpu: jvm` uses the Cortado backend by default. The
configuration loader rejects the LLVM backend on a JVM target and the Cortado
backend on a native target.

## LLVM backend

The LLVM backend generates native machine code. QXC supplies its own ELF,
Mach-O and PE linkers.
[Targets](targets.md) lists the supported platform and CPU combinations.

The Quxlang unwinder uses [DWARF frame descriptions](targets.md#unwind-formats)
in every native build. The linker sorts the descriptions by instruction
address. The runtime uses binary search or, on x64 with SSE4.2 and ARM64
with Advanced SIMD, an [eight-way index](../reference/exceptions.md#native-frame-lookup).
The unwinder does not depend on libunwind or libgcc.

### Build types

!!! warning "Frontend optimizations"
    The target build type defaults to `Development`. Setting
    [`backend_llvm_options.build_type`](../reference/qxcbuild-file.md#backend-modes)
    does not enable frontend optimizations. For example, an LLVM override
    alone leaves a default x64 target with one [CPU stepping](../reference/cpu-capabilities-and-steppings.md#stepping-configuration).
    Setting `build_type: Release` on the target selects all four default x64 steppings.

The effective LLVM `build_type` selects the optimization level, source debug
information and [policy defaults](../reference/compilation-policies.md#output-configuration).
Build type names ignore ASCII case and underscores. The **Checks** column
covers assertions, invariants, bounds and overflow. An output can override
each policy independently.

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
linked component. All build types use the same
[aliasing rules](../reference/external-memory.md#aliasing-and-lifetime).

The test bundle uses the default `Development` build type for every target.
The [program bundle](targets.md#configured-outputs) also exercises `Debug`,
`Quick`, and `Release`. The benchmark bundle uses `Release`.

### Source debugging

The native linkers preserve [DWARF 5 debug information](../reference/compiler-output.md#source-debugging)
in ELF, Mach-O and PE executables for the build types indicated above.
The compiler records bundle-relative source paths, function signatures,
parameters, local and global variables, lexical scopes and field offsets.
Optimization can leave a variable without a recoverable value at a given
instruction.

The compiler test `linked_debug_executable_describes_source_variables_and_scopes`
inspects the linked DWARF records in a Linux x64 `Debug` executable.
The [`--debug-compile-output` option](../reference/compiler-output.md#debug-compiler-artifacts)
writes intermediate compiler artifacts separately.

### Restrictions of the LLVM backend

| Area | Restriction | Reference |
| --- | --- | --- |
| Floating-point formats | The backend represents `F16E5`, `F16E8`, `F32E8`, `F64E11`, and `F128E15`. Other formats exist only in constant evaluation. | [Primitive Types and Literals](../reference/primitive-types-and-literals.md) |
| Atomic storage width | Atomic operations require the storage width to fit the largest atomic width that the target CPU supports. Wider atomic storage is not implemented. | [Atomics](../reference/atomics.md) |
| Hardware square root | The backend substitutes a hardware instruction for binary32 with x86 SSE, binary64 with x86 SSE2, and binary32 or binary64 on ARM64, PowerPC 64-bit (LE), SPARC V9, LoongArch 64-bit, RISC-V 32-bit and RISC-V 64-bit with the corresponding floating-point instructions. Other configurations call the runtime-module implementation. | [Runtime Module Contracts](../reference/runtime-module-contracts.md) |
| Calling conventions of external procedures | The backend accepts `DEFAULT`, `CCALL`, and `STDCALL`. | [External Procedures](../reference/external-procedures.md) |
| Dynamic imports | The ELF linker requires x64 with `glibc` or `bsd_libc`. OpenBSD rejects symbol versions. The PE linker rejects optional imports. | [Targets](targets.md#notes-for-each-target-family) |
| Asynchronous dispatch | The compiler rejects dynamic dispatch through asynchronous virtual, interface and generic slots. | [Execution modes](../reference/functions-and-parameters.md#execution-modes) |
| Foreign exceptions | Propagation covers frames of the generated executable. Translation of C++ or SEH exceptions and unwinding through external shared libraries are not implemented. | [Exception Handling](../reference/exceptions.md) |
| Inline assembly functions | `ASM_INLINE_FUNCTION` is parsed and rejected (`ASM_INLINE_FUNCTION backend support is not implemented`). | [Assembly Procedures](../reference/assembly-procedures.md) |

## Cortado backend

The Cortado backend translates the intermediate representation into JVM
bytecode and writes one JAR file with a `Main-Class` manifest entry. The
resulting file runs with `java -jar <file>`.

The loader accepts `experimental_cortado` and rejects `cortado`. The compiler
tests cover backend selection, option validation, contradictory JVM and
native settings, and layout queries on a layoutless target.

The test bundle maps neither `jvm_interop` nor `jvm_failure` to a target.
Its [JVM test annotations](known-issues.md#tests-annotated-for-the-cortado-backend)
identify disabled declarations. The configured suites provide no JVM
execution coverage, including for coroutines.

### Options

`backend_cortado_options` accepts one key, `mode`, with the values `standard`
(the default) and `address_sanitizer`. The build type sets compilation
policy defaults. Cortado applies no build-type-specific optimization.

### Performance

Cortado emulates pointer arithmetic and total pointer ordering in JVM
bytecode. The [home page](../index.md#development-status) describes the
cost of this representation. The [benchmark bundle](targets.md#configured-outputs)
contains only native targets.

## Layoutless targets

A layoutless target has no source-visible byte layout for types whose
representation the managed runtime controls. The JVM is the only layoutless
CPU. `ARCH_IS_LAYOUTLESS` is `TRUE` exactly when `ARCH_IS_JVM` is `TRUE`.
The [Backends and Layout](../reference/backends-and-layout.md) reference
specifies the layout queries.

## Feature availability by backend

The table summarizes documented differences between the backends.

| Feature | LLVM | Cortado | Reference |
| --- | --- | --- | --- |
| Inheritance: base construction, hierarchy conversions, virtual dispatch, RTTI casts, polymorphic destruction | Implemented | Not implemented; rejected during lowering | [Inheritance](../reference/inheritance.md) |
| `DYNAMIC_TYPE_OF` | Implemented | Not implemented | [Type Queries and Deduction](../reference/type-queries-and-deduction.md#dynamic-type-identity) |
| Polymorphic allocation, virtual destruction, and allocation-info recovery in `NEW` and `DELETE` | Implemented | Not implemented | [`NEW` and `DELETE`](../reference/new-and-delete.md) |
| Runtime-sized array allocation and generator construction | Implemented | Not listed as supported; the Reference names only the LLVM backend and constant evaluation | [`NEW` and `DELETE`](../reference/new-and-delete.md#runtime-sized-arrays) |
| Exception handling (`THROW`, `TRY`, `CATCH`, cleanup during unwinding) | Implemented | Not implemented | [Exception Handling](../reference/exceptions.md#constant-evaluation-and-native-support) |
| Checked arithmetic operators (`+?`, `-?`, `*?`, `/?` and mutating forms) | Implemented | Incomplete | [Arithmetic Operators](../reference/arithmetic-operators.md) |
| Atomic read-modify-write members | Implemented within the native atomic width | Not implemented | [Atomics](../reference/atomics.md#integer-read-modify-write-operations) |
| `PER_THREAD` variables with destructors | Implemented | Not implemented; destructor registration is rejected | [Thread-Local Variables](../reference/thread-local-variables.md) |
| `ASM_PROCEDURE` | Implemented | Lowering error when a program calls the procedure | [Assembly Procedures](../reference/assembly-procedures.md#execution-and-target-support) |
| `IBC_GETADDR`, `IBC_PUN`, `IBC_LOAD`, `IBC_WRITE` | Implemented | Unavailable | [External Memory](../reference/external-memory.md#runtime-address-operations) |
| `SIZEOF` | Every type with a known size | `I8`, `U8`, `I16`, `U16`, `I32`, `U32`, `I64`, and `U64` only | [Backends and Layout](../reference/backends-and-layout.md) |
| `ALIGNOF`, `CELLSIZEOF` | Implemented | Unavailable | [Type Queries and Deduction](../reference/type-queries-and-deduction.md#layout-and-integer-properties) |
| `ALIGNED_STORAGE` | Implemented | Unavailable when a reached declaration uses the type | [Backends and Layout](../reference/backends-and-layout.md) |
| GC pointers (`~>T`) and `EXTERN_TYPE` | Not used by any native declaration in the test bundle | Implemented for pointers to `EXTERN_TYPE` declarations | [External Types](../reference/external-types.md), [Pointers](../reference/pointers.md) |
| `EXTERN_PROCEDURE` calling conventions | `CCALL`, `STDCALL` | `JVM_STATIC`, `JVM_VIRTUAL`, `JVM_INTERFACE`, `JVM_CONSTRUCTOR`, `JVM_GETFIELD`, `JVM_PUTFIELD`, `JVM_GETSTATIC`, `JVM_PUTSTATIC` | [External Procedures](../reference/external-procedures.md#jvm-call-conventions) |
| CPU steppings and `HAVE_*` capability queries | Implemented | Steppings are rejected in the target configuration | [CPU Capabilities and Steppings](../reference/cpu-capabilities-and-steppings.md) |
| `HINT_CODE_ALIGN` | The backend applies function entry alignment and requests loop alignment. | The backend ignores placement hints. | [Function entry alignment](../reference/functions-and-parameters.md#function-entry-alignment) |
| `binary` and `environment` target keys | Accepted | Rejected in the target configuration | [`qxcbuild.yml`](../reference/qxcbuild-file.md#target-identity) |
| Optimization by build type | Implemented | Not implemented | [`qxcbuild.yml`](../reference/qxcbuild-file.md#backend-modes) |
| Integer, enum, and flagset widths | Arbitrary widths accepted by the language | Widths beyond the index limit of `java.math.BigInteger` are rejected | [Primitive Types and Literals](../reference/primitive-types-and-literals.md) |

Constant evaluation does not use a backend. The Reference states that
inheritance and exception handling are available during constant evaluation.
A `KNOWN_BROKEN_IF(ARCH_IS_JVM)` annotation on a `DUAL_TEST` nevertheless
disables both the static and the runtime execution of that test on a JVM
target.

## Standard-module differences on the Cortado backend

The standard modules contain JVM-specific declarations for command-line
arguments, standard output, files, and strings.
[Standard Modules](standard-modules.md) lists the facilities that have a
JVM-specific implementation and the facilities that are unavailable on a JVM
target.
