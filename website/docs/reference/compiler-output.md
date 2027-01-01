# The `qxc` Command Line

The compiler provides two commands. The `build` command takes an input bundle
and an output directory:

```console
qxc build ./bundle ./out
```

The compiler reads `./bundle/qxcbuild.yml`, loads its configured targets, and
writes each output to `./out/output/<output-key>`. The output mapping key is
its exact relative path; the compiler adds no filename extension.

To compile selected targets, supply their names separated by commas:

```console
qxc build ./bundle ./out linux-x64,macos-arm64
```

Without a target list, all configured targets are compiled. Unknown target
names are errors. Configuration validation covers the entire manifest before
selection. Targets without outputs still run their enabled static tests.

## Worker count

Both commands accept `--workers N` and `--workers=N` after the directory
arguments. The value must be a positive decimal integer. It sets the number
of QueryGraph worker threads shared by all selected targets. The worker count
does not enter the source bundle hash or change artifact contents.

By default, `qxc` uses the available logical processors. On hosts with more
than 64 available logical processors and a known physical core count, the
default is the larger of 64 and the available physical core count, up to the
number of available logical processors. An explicit worker count overrides
this selection.

```console
qxc check ./bundle --workers 64 macos-arm64
qxc build ./bundle ./out --workers=24 linux-x64
```

## Concurrent target compilation

Both commands accept `--max-concurrent-compiler-graphs N` and
`--max-concurrent-compiler-graphs=N` after the directory arguments. The value
must be a positive decimal integer. The default is 1.

```console
qxc check ./bundle --max-concurrent-compiler-graphs 2 linux-x64,macos-arm64
qxc build ./bundle ./out --max-concurrent-compiler-graphs=2
```

Each selected target has its own compiler graph and query cache. The graphs
share the worker scheduler. The limit controls how many graphs can be active
at once. It does not change the worker count or divide a single target into
separate graphs. Increasing the limit can improve throughput when independent
targets are available and increases peak memory consumption. A completed
target can release its graph while an earlier target is still running.
Debug artifact generation retains the graph for additional queries. The
driver reports results and writes artifacts in target order. The limit does not
enter the source bundle hash or change artifact contents.

## Checking without building

```console
qxc check ./bundle
qxc check ./bundle linux-x64,macos-arm64
```

The `check` command takes an input bundle and no output directory. The command
evaluates every frontend stage of each configured output: parsing, semantic
analysis, template instantiation, type layout, lowering to the compiler's
intermediate representation, and enabled static tests. The command performs no
optimization, machine code generation, or linking, and writes no files.

A bundle that passes `check` is accepted by every frontend stage of `build`.
Failures that originate in machine code generation, assembly encoding of
`ASM_PROCEDURE` bodies, or linking are reported only by `build`.

The exit status is zero when every selected target passes and nonzero
otherwise. Target selection follows the same rules as `build`.

## Source debugging

The LLVM backend embeds DWARF 5 information in executables when the effective
[`build_type`](qxcbuild-file.md#build-types-and-policies) is `Development`,
`Debug`, `DebugOpt`, `DebugCompact`, `DebugCompactOpt`, or `ReleaseDbgSym`.
The compiler records source paths relative to the bundle directory. A debugger
can resolve these paths from that directory or through a source path mapping.

The debug information describes function signatures, parameters, local
variables, lexical scopes, and global variables. Record fields use the byte
offsets of the target layout. The `Debug` build type disables optimization.
In optimized builds, a variable can have different locations over the course
of a function or lack a recoverable value at a particular instruction.

For a function named `calculate` in `inspect.qxs`, the LLDB command
`breakpoint set -b calculate` selects the function by its source name.
The command `breakpoint set -f inspect.qxs -l 19` selects a source line.
Each compiled definition also records its full linker symbol, including the
CPU stepping suffix when the compiler emits one.

## Debug compiler artifacts

```console
qxc build ./bundle ./out --debug-compile-output
```

`--debug-compile-output` writes compiler-stage artifacts below
`./out/build/<target>` for diagnosis and can be combined with target selection.
The option is accepted only by `build`.
Output-specific intermediates retain the output key's directory structure
beneath that target's build directory. Shared routine artifacts remain grouped
by target.

When a generated filename including its extension exceeds 200 bytes, QXC stores
the artifact in a `hashed.dir` subdirectory. The filename consists of the
lowercase hexadecimal BLAKE2b-512 digest of the complete stem followed by the
artifact extension. The length of the generated path then stays independent of
the nesting of the symbol's template arguments.

## Reproducibility boundary

Artifact-affecting choices belong to `qxcbuild.yml`: module versions, target
architecture, hosted environment, CPU steppings, module options, outputs, and
backend mode. The compiler does not search for installed source libraries or
accept ambient optimization flags that silently redefine the configured
artifact.

Source-level failures use the declarations and statements documented under
[Tests](tests.md) and
[Diagnostics and explicit failure](diagnostics-and-failure.md).
