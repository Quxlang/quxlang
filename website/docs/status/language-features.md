# Language Features

The tables summarize the implementation of each feature in the
[Language Reference](../reference/index.md). The [status](index.md#status-vocabulary)
applies to the LLVM backend and to constant evaluation where the feature
permits it. [Backends](backends.md#feature-availability-by-backend) compares
native support with the experimental Cortado backend.

## Status by reference page

### Language syntax

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Lexical Structure](../reference/lexical-structure.md) | Implemented | None |
| [Source Files and Imports](../reference/source-files-and-imports.md) | Implemented | None |
| [Namespaces](../reference/namespaces.md) | Implemented | None |
| [Declaration Documentation](../reference/declaration-documentation.md) | Implemented | None |
| [Privacy](../reference/privacy.md) | Implemented | A base declaration cannot carry declaration privacy. |
| [Target Availability](../reference/availability-and-targets.md) | Partially implemented | FreeBSD and OpenBSD set `OS_IS_BSD` and `ENVIRONMENT_IS_BSD_LIBC`. SPARC V9 and z/Arch set `ARCH_IS_BIG_ENDIAN`. The compiler does not implement `TARGET("name")` or the kernel predicates. |

### Declarations, values, and types

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Variables](../reference/variables.md) | Implemented | The declaration tags `CONSTEXPR_READABLE` and `CONSTEXPR_READWRITE` are reserved syntax. |
| [Thread-Local Variables](../reference/thread-local-variables.md) | Implemented | Cortado rejects registration of `PER_THREAD` destructors. |
| [`STATIC` Constants](../reference/static-compile-time-constants.md) | Implemented | The compiler rejects an initializer argument list on a `STATIC` constant of a compile-time constant category. |
| [Primitive Types and Literals](../reference/primitive-types-and-literals.md) | Implemented | The LLVM backend represents the floating-point formats `F16E5`, `F16E8`, `F32E8`, `F64E11`, and `F128E15`. Other formats exist only in constant evaluation. |
| [Arrays](../reference/arrays.md) | Implemented | None |
| [Composites](../reference/composites.md) | Implemented | Layout-dependent operations require a target with byte layout. |
| [References](../reference/references.md) | Implemented | None |
| [Pointers](../reference/pointers.md) | Implemented | GC pointers (`~>T`) are usable only on a managed-runtime target, which is the experimental Cortado backend. |
| [Optional and Owning Values](../reference/optional-and-owning-values.md) | Implemented | None |
| [Type Queries and Deduction](../reference/type-queries-and-deduction.md) | Implemented | `TYPE_IS_POLYMORPHIC` does not resolve `THISTYPE`. `ALIGNOF` and `CELLSIZEOF` are unavailable on layoutless targets. Cortado does not implement `DYNAMIC_TYPE_OF`. |
| [Conversions](../reference/conversions.md) | Implemented | The tests of failing `AS CHECKED` conversions are annotated as known broken for Cortado. |

### Functions and generic programming

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Functions](../reference/functions-and-parameters.md) | Implemented | Functions default to `SYNC`. An `ASYNC` call requires a controller. An `AUTOASYNC` specialization executes as a coroutine when a controller is bound. A [`SYNC` block](../reference/functions-and-parameters.md#synchronous-blocks) selects synchronous calls and cleanup. |
| [C++-style Coroutines](../reference/cpp-style-coroutines.md) | Implemented | The tests exercise promise construction, suspension, symmetric transfer and destruction through typed and type-erased handles. |
| [Thread-pool Coroutines](../reference/thread-pool-coroutines.md) | Implemented | The pool uses [`std::thread`](standard-modules.md#module-std) on every configured target. Thread-pool and I/O controllers support [`GO … USING(group)`](../reference/thread-pool-coroutines.md#task-groups) with `std::task_group`. |
| [`RETURN` Statements](../reference/return-statements.md) | Implemented | None |
| [Call Arguments](../reference/call-arguments.md) | Implemented | [`OMITTABLE`](../reference/functions-and-parameters.md#omittable-parameters) permits omission of named or trailing positional arguments. `HAVE_ARGUMENT` tests the local parameter name at compile time. |
| [Default Arguments](../reference/default-arguments.md) | Implemented | A default supplies a value and makes `HAVE_ARGUMENT` true. The compiler rejects defaults on static-value parameters and parameters marked `OMITTABLE`. |
| [Overload Resolution](../reference/overload-resolution.md) | Implemented | None |
| [Procedure Pointers and Function Values](../reference/procedure-pointers-and-function-values.md) | Partially implemented | Conversion of a bound member to a runtime procedure pointer is not implemented. |
| [Templates](../reference/templates-and-value-parameters.md) | Implemented | None |
| [Variadic Packs](../reference/variadic-packs.md) | Implemented | Keyword capture uses [`@KWARGS ...`](../reference/functions-and-parameters.md#keyword-argument-capture). The parser rejects `@...`. |
| [Packs](../reference/packs.md) | Implemented | None |
| [Lambdas](../reference/lambdas.md) | Implemented | A [trailing block](../reference/lambdas.md#trailing-callbacks) supplies a parameterless `@CALLBACK` lambda with implicit reference captures. |
| [Interfaces and Implementations](../reference/interfaces-and-implementations.md) | Partially implemented | Synchronous dispatch is implemented. The compiler rejects [asynchronous interface dispatch](#restrictions-diagnosed-by-the-compiler). |
| [Generics](../reference/generics.md) | Partially implemented | The compiler accepts an asynchronous slot with a concrete controller type and rejects asynchronous generic dispatch. |

Coroutine controllers can intercept [ordinary function calls](../reference/functions-and-parameters.md#calls-in-coroutines).
The compiler selects `CO_FUNCTUM_CALL` before overload resolution. In its
absence, `CO_FUNCTION_CALL` can intercept the selected overload. Awaiting
a `SUSPEND_NEVER#T` result delivers its payload without suspension.

### Expressions and statements

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Operator Precedence](../reference/operator-precedence.md) | Implemented | None |
| [Assignment Operators](../reference/assignment-operators.md) | Implemented | [Indexed assignment](../reference/assignment-operators.md#indexed-assignment) selects a matching `OPERATOR[]:=`, including a virtual setter. Otherwise it assigns to the result of `OPERATOR[]`. |
| [Increment and Decrement](../reference/increment-and-decrement.md) | Implemented | None |
| [Swap Operator](../reference/swap-operator.md) | Implemented | None |
| [Move Semantics](../reference/move-semantics.md) | Implemented | None |
| [Arithmetic Operators](../reference/arithmetic-operators.md) | Implemented | The language defines no `%?` or `%!` operator. Cortado: failure of the checked operators is incomplete. |
| [Comparison Operators](../reference/comparison-operators.md) | Implemented | None |
| [Floating-Point Ordering](../reference/floating-point-ordering.md) | Implemented | None |
| [Logical Operators](../reference/logical-operators.md) | Implemented | None |
| [Bitwise Operators](../reference/bitwise-operators.md) | Implemented | None |
| [User-Defined Operators](../reference/user-defined-operators.md) | Implemented | None |
| [Conditional Statements](../reference/conditional-statements.md) | Implemented | The compiler validates `HINT_CODE_ALIGN` after an `IF` condition or as a statement. LLVM emits no alignment request for either form. |
| [`LOOP` Statements](../reference/loop-statements.md) | Implemented | [`LOOP HINT_CODE_ALIGN(bytes)`](../reference/functions-and-parameters.md#function-entry-alignment) requests alignment when LLVM identifies the loop. |
| [Labels and `GOTO`](../reference/labels-and-goto.md) | Implemented | None |
| [Exception Handling](../reference/exceptions.md) | Implemented | The Reference records native unwinding on [all configured targets](targets.md#target-matrix). Propagation is limited to frames of the generated executable. Cortado does not implement exception handling. |
| [Failure Statements](../reference/diagnostics-and-failure.md) | Implemented | None |
| [Compilation Policies](../reference/compilation-policies.md) | Implemented | Each output can override the [build type defaults](../reference/qxcbuild-file.md#build-types-and-policies) for assertions, invariants, bounds, overflow and `UNIMPLEMENTED`. |

### Structures, lifetime, and alternatives

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Structures](../reference/structs-and-members.md) | Implemented | None |
| [Public Field Reflection](../reference/public-field-reflection.md) | Implemented | A selector that is evaluated separately, such as a `STATIC_WHILE` condition, cannot resolve `DECLTYPE` of a surrounding runtime local. |
| [Inheritance](../reference/inheritance.md) | Partially implemented | An anonymous `.BASE` requires exactly one active direct base and cannot be virtual. Asynchronous virtual dispatch, covariant returns, dynamic reference casts and complete-object dynamic casts are unavailable. Cortado does not implement inheritance. |
| [Constructors and Destructors](../reference/constructors-and-destructors.md) | Implemented | Constructors and destructors can use `AUTOASYNC`. A synchronous scope cannot destroy an object that requires asynchronous cleanup. |
| [Object Storage and Lifetime](../reference/typed-storage-and-lifetime.md) | Implemented | `ALIGNED_STORAGE` is unavailable on layoutless targets. |
| [Compile-Time Allocation](../reference/constexpr-allocation.md) | Implemented | None |
| [`NEW` and `DELETE`](../reference/new-and-delete.md) | Implemented | Cortado: polymorphic allocation, virtual destruction, and allocation-info recovery are not implemented. |
| [Enums](../reference/enums.md) | Implemented | None |
| [Flagsets](../reference/flagsets.md) | Implemented | None |
| [Unions](../reference/unions.md) | Implemented | None |
| [Variants](../reference/variants.md) | Implemented | None |
| [`VISIT`](../reference/visit.md) | Implemented | None |
| [`MATCH`](../reference/match.md) | Implemented | None |

### Evaluation, interoperation, and execution

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Compile-Time Evaluation](../reference/compile-time-evaluation.md) | Implemented | None |
| [Runtime Selection](../reference/runtime-selection.md) | Implemented | None |
| [Serialization](../reference/serialization.md) | Implemented | Generated `SERIALIZE` and `DESERIALIZE` overloads support synchronous and controller-driven execution. |
| [Stringlike Types](../reference/stringlike-types.md) | Implemented | None |
| [Variable-Length Integer Serialization](../reference/integer-serialization.md) | Implemented | None |
| [External Types](../reference/external-types.md) | Target-restricted | An `EXTERN_TYPE` declaration is accepted on every target. Values are reachable only through GC pointers, which require the experimental Cortado backend. |
| [External Memory](../reference/external-memory.md) | Implemented | `IBC_GETADDR`, `IBC_PUN`, `IBC_LOAD`, and `IBC_WRITE` fail during constant evaluation and are unavailable on the JVM. |
| [External Procedures](../reference/external-procedures.md) | Target-restricted | ELF dynamic imports require x64. Linux resolves `glibc` and [FreeBSD and OpenBSD](targets.md#freebsd-and-openbsd) resolve `libc` and `pthread`. Mach-O uses install names. PE rejects `OPTIONAL` imports. JVM call conventions require Cortado. |
| [Assembly Procedures](../reference/assembly-procedures.md) | Partially implemented | `ASM_INLINE_FUNCTION` is not implemented. `EXTERNAL("C", …)` and `EXTERNAL("LINKER", …)` operands are not implemented end to end for ARM-family assembly. Assembly procedures cannot run during constant evaluation. |
| [Atomics](../reference/atomics.md) | Implemented | Atomic storage must fit the native atomic width of the target CPU. Cortado does not implement read-modify-write operations. |
| [Tests](../reference/tests.md) | Implemented | [`SKIP_TEST_IF`](../reference/tests.md#conditional-skips) checks an execution prerequisite independently in each test mode. [Known Issues](known-issues.md#test-annotations) describes the known-broken and known-failing tags. |

### Toolchain and output

| Feature | Status | Restrictions and notes |
| --- | --- | --- |
| [Toolchain](../reference/toolchain.md) | Implemented | None |
| [`qxcbuild.yml`](../reference/qxcbuild-file.md) | Implemented | The output kinds `shared_library`, `static_library`, and `image` and the binary format `wasm` are reserved syntax. See [Targets](targets.md#output-kinds). |
| [Build Options](../reference/build-options.md) | Implemented | None |
| [CPU Capabilities and Steppings](../reference/cpu-capabilities-and-steppings.md) | Implemented | The [runtime detectors](standard-modules.md#module-runtime) cover x64, x86 vendor attributes and ARM64 capabilities on Linux and macOS. |
| [Program Startup and Runtime Hooks](../reference/program-startup-and-runtime-hooks.md) | Implemented | The runtime supplies `PROGRAM_START` for all ten Linux CPUs, FreeBSD x64, OpenBSD x64, Windows on x64 and ARM64, and macOS ARM64. |
| [Runtime Module Contracts](../reference/runtime-module-contracts.md) | Implemented | None |
| [Backends and Layout](../reference/backends-and-layout.md) | Implemented | See [Backends](backends.md). |
| [`qxc` Command Line](../reference/compiler-output.md) | Implemented | `build` and `check` accept `--workers` and `--max-concurrent-compiler-graphs`. Only `build` emits artifacts, including [source debug information](backends.md#source-debugging) for selected build types. |

## Reserved syntax

The parser or configuration loader recognizes the following spellings.
The corresponding operations or outputs are unavailable.

| Form | Accepted by | Stated by |
| --- | --- | --- |
| `CONSTEXPR_READABLE` and `CONSTEXPR_READWRITE` between `VAR` and the type | Declaration parser | [Variables](../reference/variables.md#reserved-declaration-tags) |
| Output kinds `shared_library`, `static_library`, and `image` | Configuration loader | [`qxcbuild.yml`](../reference/qxcbuild-file.md#outputs) |
| Binary format `wasm` | Configuration loader | [Targets](targets.md#accepted-configuration-values). The `BINARY_WASM` predicate reflects the configuration, but LLVM has no target triple for this format. |
| `KERNEL_LINUX`, `KERNEL_NT`, `KERNEL_BSD` and `KERNEL_XNU` | Keyword table | [Target Availability](../reference/availability-and-targets.md#unsupported-expressions) |

The [environment values](targets.md#accepted-configuration-values) `musl`,
`bionic`, `ucrt`, `cygwin` and `freestanding` set their corresponding
`ENVIRONMENT_IS_*` predicates. The test bundle configures no target that
uses any of these environments.

## Forms that are parsed and not implemented

| Form | Behavior | Stated by |
| --- | --- | --- |
| `ASM_INLINE_FUNCTION` with register-bound `CALLABLE` and `CLOBBER` clauses | Rejected with `ASM_INLINE_FUNCTION backend support is not implemented` | [Assembly Procedures](../reference/assembly-procedures.md#implementation-status) |
| `EXTERNAL("C", "symbol")` and `EXTERNAL("LINKER", "symbol")` operands in ARM-family assembly | Not implemented end to end | [Assembly Procedures](../reference/assembly-procedures.md#implementation-status) |
| `TARGET("name")` expression | Generation fails after parsing. | [Target Availability](../reference/availability-and-targets.md#unsupported-expressions) |
| Conversion of a bound member to a runtime procedure pointer | Rejected with `Bound method procedure pointers are not yet supported` | [Procedure Pointers and Function Values](../reference/procedure-pointers-and-function-values.md) |
| Covariant return types of virtual functions | Virtual signatures require exact parameter and return types | [Inheritance](../reference/inheritance.md#virtual-functions) |
| Dynamic reference casts and a complete-object dynamic cast | Dynamic casts apply only to pointers. | [Inheritance](../reference/inheritance.md#dynamic-casts) |
| Translation of C++ or SEH exceptions and unwinding through external shared libraries | Not implemented | [Exception Handling](../reference/exceptions.md#constant-evaluation-and-native-support) |

## Restrictions diagnosed by the compiler

The table lists representative diagnostics for unsupported forms.

| Form | Diagnostic | Related page |
| --- | --- | --- |
| A virtual `ASYNC` member declaration without a concrete controller | `A virtual ASYNC function requires a concrete controller type` | [Execution modes](../reference/functions-and-parameters.md#execution-modes) |
| An asynchronous interface or generic slot without a concrete controller | `An ASYNC interface or generic function requires a concrete controller type` | [Execution modes](../reference/functions-and-parameters.md#execution-modes) |
| Dynamic dispatch through an asynchronous virtual, interface or generic slot | `Async virtual dispatch requires an erased coroutine frame`, `Async interface dispatch requires an erased coroutine frame` or `Async generic dispatch requires an erased coroutine frame` | [Execution modes](../reference/functions-and-parameters.md#execution-modes) |
| A default for a static-value parameter | `Defaulted static-value parameters are not supported` | [Default Arguments](../reference/default-arguments.md), [Templates](../reference/templates-and-value-parameters.md) |
| An initializer argument list on a `STATIC` declaration of type `STRING_CONSTANT` or `NUMERIC_CONSTANT`, on a serialoid `STATIC` declaration, or on an antestatal `STATIC` declaration | `… initializer argument lists are not implemented` | [`STATIC` Constants](../reference/static-compile-time-constants.md) |
| Atomic load, store, exchange, compare-exchange, or read-modify-write on storage wider than the native atomic width | `Non-native atomic … lowering is not implemented for storage width …` | [Atomics](../reference/atomics.md) |
| An optional import in a Windows PE output | `Optional Windows imports are not supported by static PE import tables` | [External Procedures](../reference/external-procedures.md) |
| ELF dynamic imports outside `glibc` and `bsd_libc` | `ELF dynamic imports require a supported hosted target environment` | [External Procedures](../reference/external-procedures.md) |
| ELF dynamic imports on a CPU other than x64 | `ELF dynamic imports require an x86-64 target` | [Targets](targets.md#linux-x64-and-x86) |
| An ELF library name other than `glibc` for Linux or `libc` and `pthread` for BSD | `ELF dynamic library is not supported for this target environment` | [External Procedures](../reference/external-procedures.md#freebsd-and-openbsd-library-identities) |
| A versioned import on OpenBSD | `OpenBSD does not support ELF symbol versions` | [External Procedures](../reference/external-procedures.md#freebsd-and-openbsd-library-identities) |

## Target-restricted forms

| Form | Available on | Stated by |
| --- | --- | --- |
| `ASM_PROCEDURE` with the tag `X64`, `X86`, `ARM64`, `ARM32`, `RISCV32`, `RISCV64`, `Z_ARCH`, `POWERPC64LE`, `SPARC64` or `LOONGARCH64` | Native runtime code on the matching CPU | [Assembly Procedures](../reference/assembly-procedures.md#syntax) |
| Inheritance, `DYNAMIC_TYPE_OF`, unchecked static downcasts, and dynamic casts | LLVM targets and constant evaluation | [Inheritance](../reference/inheritance.md), [Type Queries and Deduction](../reference/type-queries-and-deduction.md#dynamic-type-identity) |
| Exception handling at run time | LLVM targets | [Exception Handling](../reference/exceptions.md#constant-evaluation-and-native-support) |
| `SIZEOF` for types other than the eight fixed-width integers, `ALIGNOF`, `CELLSIZEOF`, and `ALIGNED_STORAGE` | Targets with byte layout | [Backends and Layout](../reference/backends-and-layout.md) |
| `IBC_GETADDR`, `IBC_PUN`, `IBC_LOAD`, and `IBC_WRITE` | LLVM targets at run time | [External Memory](../reference/external-memory.md#runtime-address-operations) |
| Atomic read-modify-write members | LLVM targets, within the native atomic width | [Atomics](../reference/atomics.md#integer-read-modify-write-operations) |
| Runtime-sized array allocation and generator construction | LLVM targets and constant evaluation | [`NEW` and `DELETE`](../reference/new-and-delete.md#runtime-sized-arrays) |
| `HAVE_<CAPABILITY>` queries with a detected result | The runtime module must define a detector for the selected CPU. A query for another CPU family is `FALSE`. | [CPU Capabilities and Steppings](../reference/cpu-capabilities-and-steppings.md) |
| JVM call conventions (`JVM_STATIC` through `JVM_PUTSTATIC`) and GC pointers | The experimental Cortado backend | [External Procedures](../reference/external-procedures.md#jvm-call-conventions), [External Types](../reference/external-types.md) |

## Implemented features without a reference page

The following features have implementations without a corresponding
Reference page.

| Feature | Evidence |
| --- | --- |
| `BENCHMARK` declarations with `BENCHMARK_LOOP` and `ONESHOT` bodies, and the output kinds `benchmark_suite` and `benchmark_executable` | The `benchmarks` and `benchmark_files` modules in `quxlang/benchmarks/suite` define three outputs for `macos-arm64` and two for `linux-x64`. |
| Coroutine frame operations `INITIALIZE`, `RESUME` and `TRY_CANCEL` | `main_test_coroutine_cancellation.qxs` exercises cooperative and instant cancellation. `main_test_coroutine_async_cleanup.qxs` covers suspension during cleanup and the synchronous cleanup requirement for instant cancellation. |
| Test annotations `KNOWN_BROKEN`, `KNOWN_BROKEN_IF`, `KNOWN_FAILING` and `KNOWN_FAILING_IF` | [Known Issues](known-issues.md#test-annotations) describes the four tags and their effect on compilation and execution. |
| Unit-test suite options `--list-tests`, `--test-filter=PATTERN`, `--include-failing-tests` and `--help` | `UNIT_TEST_MAIN` in the runtime module |
| The `--debug-timing` option of `qxc build` and `qxc check` | Usage text of the compiler |

## Semantics that the Reference marks as subject to change

The [Inheritance reference](../reference/inheritance.md) identifies four
rules that may change in a future release.

| Behavior | Stated by |
| --- | --- |
| Bypass of virtual dispatch through a qualified member call | [Inheritance](../reference/inheritance.md#inherited-member-lookup) |
| Construction order of virtual bases, direct bases, fields, and the constructor body | [Inheritance](../reference/inheritance.md#constructors-and-base-delegates) |
| A dynamic cast of a null pointer, which currently yields null | [Inheritance](../reference/inheritance.md#dynamic-casts) |
| The restriction of an anonymous `.BASE` to a single nonvirtual base | [Inheritance](../reference/inheritance.md#direct-base-declarations) |
