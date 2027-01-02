# Compilation Policies

A compilation policy selects behavior when code is lowered for an output.
Different outputs can select different policies for the same source.

## Source syntax

```quxlang
POLICY CHECK_BOUNDS
{
  TEST_ASSERT(index < count);
}
ELSE
{
  use_unchecked_index(@index index);
}
```

`POLICY` accepts `ASSERT_ENABLED`, `INVARIANT_CHECKED`, `CHECK_BOUNDS`,
`CHECK_OVERFLOW`, or `UNIMPLEMENTED_PANICS`, followed by a block and an optional `ELSE` block.
Both alternatives undergo source semantic analysis; lowering selects one.
`STATIC_IF` discards the unselected source branch before semantic generation.

| Policy | Enabled behavior |
| --- | --- |
| `ASSERT_ENABLED` | Evaluate `ASSERT` and diagnose a false condition. Disabled assertions omit condition evaluation. |
| `INVARIANT_CHECKED` | Diagnose a false `INVARIANT` condition through the assertion failure path. When disabled, each `INVARIANT` condition is an optimization assumption. |
| `CHECK_BOUNDS` | Check array indexing and array element-address bounds. Disabling checks leaves the validity requirement in force. |
| `CHECK_OVERFLOW` | Check assumed-in-range arithmetic (`+!`, `-!`, `*!`, `/!` and corresponding shifts/rotations); violations panic. |
| `UNIMPLEMENTED_PANICS` | A permitted `UNIMPLEMENTED` panics when reached. When disabled, a lowering-reachable statement fails compilation. |

Explicit checked arithmetic such as `+?` throws `ARITHMETIC_OVERFLOW`
independently of policy. `TEST_ASSERT` and `TEST_EXPECT` also remain active
independently of assertion policy. See [Arithmetic Operators](arithmetic-operators.md)
and [Failure Statements](diagnostics-and-failure.md).

## Output configuration

Boolean overrides appear under an output's `policies` mapping in
`qxcbuild.yml`:

```yaml
targets:
  native:
    platform: linux
    cpu: x64
    build_type: Release
    modules:
      RUNTIME: {source: runtime}
      tests: {source: tests}
outputs:
  app/tests:
    target: native
    type: unit_test_suite
    test_modules: [tests]
    policies:
      policy_assert_enabled: true
      policy_invariant_checked: true
      policy_check_bounds: true
      policy_check_overflow: true
      policy_unimplemented_panics: false
```

The test suite inherits the `Release` build type from the `native` target.
Unknown or repeated policy names are rejected.

| Effective build type | Assertions, invariant checks, bounds, overflow checks | Unimplemented panics |
| --- | --- | --- |
| `Development`, `Debug`, `DebugOpt`, `DebugCompact`, `DebugCompactOpt` | Enabled | Enabled |
| `Quick`, `Compact`, `CompactOpt` | Disabled | Enabled |
| `Release`, `ReleaseDbgSym` | Disabled | Disabled |

Build type names ignore ASCII case and underscores. The default target build
type is `Development`. For native outputs, the
[effective LLVM build type](qxcbuild-file.md#llvm-options) determines policy
defaults. Explicit policy entries override these
defaults. Constant evaluation enables all five policies independently of output
overrides.

For `Development`, `Release`, and `ReleaseDbgSym` outputs, the LLVM backend
lowers each procedure into an independent LLVM module and applies the ThinLTO
pre-link pipeline. The compiler links the procedure modules with their
component's support data and optimizes the linked component. It generates
one native object per component and CPU stepping. Memory intrinsics retain
their optimization semantics until component optimization.

| Build type | Procedure optimization | Component optimization |
| --- | --- | --- |
| `Development` | ThinLTO pre-link at `O1` | Default per-module pipeline at `O1` |
| `Release`, `ReleaseDbgSym` | ThinLTO pre-link at `O3` | Full LTO at `O3` |

`unimplemented_compiles` is a separate target-level Boolean, defaulting to
`true`. Setting it to `false` rejects `UNIMPLEMENTED` during code generation,
before output policy selection. See [Build Configuration](qxcbuild-file.md).
