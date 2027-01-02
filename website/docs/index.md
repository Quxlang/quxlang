# Quxlang

Quxlang is a systems programming language focused on providing fast
cross-platform deterministic and reproducible builds.

Quxlang is currently in beta. The [Overview](overview/index.md) introduces
the language through examples. The [Language Reference](reference/index.md)
specifies its syntax and semantics.

!!! warning "NO WARRANTY"
    These docs are provided without warranty of any kind, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose and noninfringement. In no event shall the authors or copyright holders be liable for any claim, damages or other liability, whether in an action of contract, tort or otherwise, arising from, out of or in connection with the software or the use or other dealings in the software.

## Documentation sections

| Section | Contents |
| --- | --- |
| [Downloads](downloads/index.md) | Prebuilt compilers, standard modules, and source code by version |
| [Overview](overview/index.md) | An example-oriented introduction to each language feature, beginning with [Getting Started](overview/getting-started.md) and a [first program](overview/first-program.md) |
| [Language Reference](reference/index.md) | The complete rules for syntax, semantics, failure conditions, and target restrictions |
| [Standard Modules Reference](standard-modules/index.md) | The public declarations of the standard modules that accompany the compiler |
| [Example Programs](examples/index.md) | Complete programs with their output, each built and run by the documentation verification script |
| [Implementation Status](status/index.md) | Supported targets and backends, feature status, and known issues |
| [Philosophy](philosophy/index.md) | The design goals behind determinism, value semantics, safety boundaries, and control flow |
| [Evolution from C++](evolution/index.md) | The principal differences between Quxlang and C++ |

## Development Status

The project expects few breaking changes to the core language during beta.
The [standard module interfaces](standard-modules/index.md) are experimental.
Each [release](downloads/index.md) pairs the compiler with its standard modules.

The Quxlang test bundle defines the following native LLVM targets.
The `cpu` column gives the corresponding value in
[`qxcbuild.yml`](reference/qxcbuild-file.md#target-identity).

| Architecture | `cpu` | Platforms |
| --- | --- | --- |
| x86 | `x86` | Linux |
| x64 | `x64` | Linux, Windows, FreeBSD, OpenBSD |
| ARM32 | `ARM32` | Linux |
| ARM64 | `ARM64` | Linux, Windows, macOS |
| RISC-V 32-bit | `RISCV32` | Linux |
| RISC-V 64-bit | `RISCV64` | Linux |
| z/Arch | `z_arch` | Linux |
| PowerPC 64-bit (LE) | `POWERPC64LE` | Linux |
| SPARC V9 | `SPARC64` | Linux |
| LoongArch 64-bit | `LOONGARCH64` | Linux |

The [target matrix](status/targets.md#target-matrix) records the available
configurations and their validation status. Support for GNU Hurd and other
open-source operating systems is planned.

A target with `cpu: jvm` uses the experimental
[Cortado backend](status/backends.md#cortado-backend) to generate an
executable JAR file for the Java Virtual Machine (JVM).
The command `java -jar <jarfile>` runs the program. Cortado emulates pointer
arithmetic and total pointer ordering in JVM bytecode, which adds substantial
runtime overhead. The backend performs no optimization passes or escape analysis.

CLI/CIR support is planned for the future, but there is no current code for this. It 
is expected to perform much better than JVM due to CIR having pointers in the intermediate
representation, which makes translation relatively trivial.

[Implementation Status](status/index.md) contains the complete target, backend,
and feature tables.

## Other Links

- [Code Repository (GitHub)](https://github.com/quxlang/quxlang)
- [Quxlang Blog](https://quxlang.blog/)
- [Discord](https://discord.gg/Z9qRXXxRtY)

## Website Content

!!! warning "AI Usage"
    This documentation contains a mixture of human written and AI generated content and may contain errors. Please report any issues on [GitHub](https://github.com/Quxlang/quxlang/issues/new).

## Pronunciation & Notes

Quxlang is pronounced like "k-whuh-ks-lang" /ˈkwʌks.læŋɡ/.  Quxlang is a proper noun, similar to Erlang, the language is never called "Qux".

## Current documentation boundary

The Language Reference covers source forms that the current parser accepts and that
the compiler implements. [Implementation Status](status/index.md) lists
target-specific gaps, including the features that are unavailable on the JVM
backend. Forward-looking work is not documented as a current feature.
Low-level VMIR instruction specifications are maintained in repository
engineering documents and are outside the source-language reference.
