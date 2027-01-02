# Implementation Status

The development test bundle defines **16 native targets** across Linux,
FreeBSD, OpenBSD, macOS and Windows. All use LLVM and define a unit-test suite.
CTest registers frontend checks for 13 of them. Windows ARM64 requires a
source build newer than [Quxlang Beta 2026-12-31](../downloads/beta-2026-12-31.md)
(`54c2399d`). The experimental Cortado backend
generates JVM bytecode and has no target in the test bundle.

The [Language Reference](../reference/index.md) specifies the syntax and
semantics of the core language. The [Standard Modules Reference](../standard-modules/index.md)
documents the experimental interfaces of the standard modules.

## Pages in this section

| Page | Contents |
| --- | --- |
| [Targets](targets.md) | The target matrix lists configured outputs, CTest coverage and recorded executions for each platform and CPU. |
| [Backends](backends.md) | The backend tables compare LLVM and Cortado and describe native optimization, debug information and layout requirements. |
| [Language Features](language-features.md) | The feature tables identify implemented forms, target restrictions, reserved syntax and compiler diagnostics. |
| [Standard Modules](standard-modules.md) | The module tables cover 27 public modules and the `posix`, `system` and `RUNTIME` support modules. |
| [Known Issues](known-issues.md) | The test inventory identifies known failures, conditional skips and limitations in the compiler and runtime. |

## Status vocabulary

| Status | Definition |
| --- | --- |
| Implemented | The compiler or module provides the documented behavior. For language constructs, the test bundle exercises the feature on at least one configured target. |
| Partially implemented | The compiler or module provides the principal behavior and rejects one or more related forms. |
| Target-restricted | The feature is implemented only for specific platforms, CPUs, environments, or backends. The entry names the supported set. |
| Experimental | The interface can change between releases or the implementation has limited validation. The backend or module entry describes its scope. |
| Reserved syntax | The compiler recognizes the spelling but does not implement the corresponding operation or output. |
| Not implemented | The compiler rejects the form, or no code path for the form exists. |
| Planned | Project documentation states the intention to add the item. The repository contains no implementation. |

The [target matrix](targets.md#target-matrix) distinguishes test configuration
from recorded execution results.

| Term | Definition |
| --- | --- |
| CTest check | CMake registers a `qxc check` invocation for the target. The command runs the frontend and enabled static tests without generating machine code or linking. |
| Suite output | The bundle defines a `unit_test_suite` output for `qxc build` to compile and link. |
| Recorded execution | The repository documents a run of the specified program or tests on hardware or under emulation. A record can cover a subset of the tests or an earlier revision. |

## Determination of status

The following repository sources establish the scope of each entry.

1. **Compiler source.** The configuration loader
   (`quxlang/sources/loaders/source_loader.cpp`) defines the accepted target
   and output values. Diagnostics in `quxlang/sources` and `quxlang/include`
   identify forms that the compiler rejects.
2. **Test bundle.** The bundle at `quxlang/tests/testdata/testbundle` contains
   the standard modules and the language tests. Its `qxcbuild.yml` file defines
   one unit-test suite per target. The [program and benchmark bundles](targets.md#configured-outputs)
   define additional outputs. `quxlang/CMakeLists.txt` registers the
   per-target CTest checks.
3. **Test annotations.** `KNOWN_BROKEN`, `KNOWN_BROKEN_IF`, `KNOWN_FAILING`, and
   `KNOWN_FAILING_IF` identify known compilation or execution problems.
   `INCLUDE_IF` controls discovery. `SKIP_TEST_IF` tests an execution
   prerequisite before a test runs.
   [Known Issues](known-issues.md) defines the annotations and lists the
   annotated tests.
4. **Standard-module source.** `STATIC_IF` selections, `INCLUDE_IF`
   conditions, `COMPILATION_ERROR` statements, and `UNIMPLEMENTED` statements
   in the module sources determine platform availability of each facility.
5. **Documentation.** The Reference and project reports record native and
   emulated runs. The home page identifies planned platforms and backends.

## Test declarations and execution

The test bundle uses three kinds of test declaration. A `STATIC_TEST` runs in
the constant evaluator during compilation. A `UNIT_TEST` runs in a generated
`unit_test_suite` executable. A `DUAL_TEST` runs in both modes. The
[Tests](../reference/tests.md) reference specifies the declarations.

Both `qxc check` and `qxc build` run static tests by default in a constant
evaluator that models the selected target. The target setting
[`run_static_tests: false`](../reference/qxcbuild-file.md#target-identity)
disables this step. The generated suite runs the runtime tests when the
executable starts. A [conditional skip](known-issues.md#conditional-skips)
can depend on the kernel of the system running the suite.
