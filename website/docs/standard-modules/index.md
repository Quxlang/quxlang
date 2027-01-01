# Standard Modules Reference

The Standard Modules Reference documents the public declarations of the modules that accompany
the compiler. The reference describes their interfaces, preconditions, failure conditions,
complexity and target restrictions.

!!! warning "Version compatibility"
    Standard module interfaces are experimental. A release can change or remove declarations.
    The [Downloads page](../downloads/index.md) lists the compiler and matching standard
    modules for each release.

The repository contains the module sources in the compiler test bundle at
`quxlang/tests/testdata/testbundle/modules`.

## Modules

| Module | Contents |
| --- | --- |
| [`std`](std/index.md) | Containers, strings, ownership types, formatting, numerics, algorithms, threads, synchronization, futures, and coroutine support |
| [`time`](time/index.md) | Calendars, clocks, time zones, timestamp and duration text, and monotonic deadlines |
| [`io`](io/index.md) | Standard streams, terminal dimensions, files, mappings, locks, buffers, completion queues and the asynchronous runtime |
| [`process`](process/index.md) | Arguments, read-only environment access, process information, subprocesses, pipes and pipelines |
| [`base64`](base64/index.md) | Standard and URL-safe Base64 encoding and decoding |
| [`random`](random/index.md) | Seeded generators, distributions, shuffling and sampling |
| [`uuid`](uuid/index.md) | UUID parsing, formatting, binary storage and v4 and v7 generation |
| [`uri`](uri/index.md) | URI references, resolution, query fields and percent encoding |
| [`cli`](cli/index.md) | Typed command-line parsing, subcommands and help text |
| [`csv`](csv/index.md) | Delimited records with quoted fields and streaming readers and writers |
| [`unicode`](unicode/index.md) | UTF conversion, properties, normalization, case mapping and grapheme clusters |
| [`toml`](toml/index.md) | Typed TOML tables, document parsing and serialization |
| [`terminal`](terminal/index.md) | Terminal modes, key decoding, cursor movement and text styles |
| [`compress`](compress/index.md) | DEFLATE, gzip and zlib encoding and decoding, CRC-32 checksums |
| [`archive`](archive/index.md) | ar, tar, gzip-compressed tar, CPIO, ZIP, DEB and RPM readers and writers |
| [`png`](png/index.md) | Encoding of RGB and RGBA pixel buffers to PNG files and byte streams |
| [`dynamic`](dynamic/index.md) | ELF64 inspection, native mapping, relocation and versioned symbol resolution |
| [`xdl`](xdl/index.md) | External driver loading with a subset of the glibc ABI on static Linux targets |
| [`net`](net/index.md) | IP addresses, endpoints, and TCP and UDP sockets with synchronous, future, and coroutine operations |
| [`crypto`](crypto/index.md) | Random bytes, SHA-256, HMAC, HKDF, authenticated encryption, X25519 and RSA-PSS signing |
| [`tls`](tls/index.md) | TLS 1.3 server credentials, handshakes, traffic keys and TCP streams |
| [`quic`](quic/index.md) | QUIC v1 packets, recovery, flow control, streams and UDP server dispatch |
| [`http`](http/index.md) | HTTP/1.1, HTTP/2 and HTTP/3 requests, responses, WebSocket sessions and coroutine servers |
| [`protobuf`](protobuf/index.md) | Protocol Buffers wire keys, varints, signed int32 fields and unknown fields |
| [`grpc`](grpc/index.md) | Unary Protocol Buffers calls and status trailers over HTTP/2 |
| [`json`](json/index.md) | JSON document traversal, number tokens and incremental serialization |
| [`xml`](xml/index.md) | XML events, attributes, character data and incremental serialization |

The modules `RUNTIME`, `system`, and `posix` supply the runtime contracts and operating-system
bindings on which the documented modules depend. Their declarations are implementation
interfaces and have no reference pages. [Runtime Module
Contracts](../reference/runtime-module-contracts.md) specifies the declarations that the compiler
requires from `RUNTIME`.

## Use of a standard module

A compiler installation contains no implicit library. A source bundle includes the module sources
under its `modules/` directory, and each target maps the logical module names in `qxcbuild.yml`.
A source file then imports the module by its logical name.

```yaml
modules:
  RUNTIME: {source: runtime}
  system: {source: system}
  posix: {source: posix}
  std: {source: std}
  time: {source: time}
  io: {source: io}
  process: {source: process}
  base64: {source: base64}
  random: {source: random}
  uuid: {source: uuid}
  uri: {source: uri}
  cli: {source: cli}
  csv: {source: csv}
  unicode: {source: unicode}
  toml: {source: toml}
  terminal: {source: terminal}
  compress: {source: compress}
  archive: {source: archive}
  png: {source: png}
  dynamic: {source: dynamic}
  xdl: {source: xdl}
  net: {source: net}
  crypto: {source: crypto}
  tls: {source: tls}
  quic: {source: quic}
  http: {source: http}
  protobuf: {source: protobuf}
  grpc: {source: grpc}
  json: {source: json}
  xml: {source: xml}
```

```quxlang
IMPORT std;
IMPORT io;
```

[Example Programs](../examples/index.md#example-bundle) gives the complete procedure for a new
bundle.

## Page conventions

Each page states the source file of its declarations and presents the following sections where
they apply.

| Section | Contents |
| --- | --- |
| Declaration | The declaration as written in the module source, with template parameters and type modifiers |
| Member summary | A table of every public member |
| Member functions | Each overload set with its exact signatures and numbered descriptions |
| Nonmember functions | Factory functions, operators, and other related declarations |
| Example | One complete program with its output. The page includes the program from `website/example-programs/reference-programs`, and the [verification script](../examples/index.md#verification-of-all-examples) builds and runs it. |
| See also | Related standard-module, language reference, and example pages |

Within a function description, labelled paragraphs state the contract.

| Label | Meaning |
| --- | --- |
| **Preconditions** | Requirements that the function does not check. A violation is undefined behavior. |
| **Checked failures** | Requirements enforced by `ASSERT`, `INVARIANT`, or a bounds check. The active [compilation policies](../reference/compilation-policies.md) determine whether the check executes. |
| **Exceptions** | The types and values that the function throws. |
| **Complexity** | The asymptotic cost, derived from the implementation. |
| **Iterator and reference validity** | The iterators, pointers, and references that the function invalidates. |
| **Target restrictions** | Platforms, CPUs, environments, or backends on which the declaration is unavailable or behaves differently. |

[Implementation Status: Standard Modules](../status/standard-modules.md) summarizes platform
availability across all modules.
