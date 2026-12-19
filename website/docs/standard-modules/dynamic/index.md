# Module `dynamic`

Module `dynamic` · source files `dynamic.qxs`, `elf.qxs`, `symbols.qxs`,
`versions.qxs`, `library.qxs` and `linux.qxs`

The module inspects little-endian ELF64 shared objects and links native
libraries against a caller-supplied symbol provider.
`dynamic::supports_loading` is true on static Linux ARM64 and x86-64 targets.
Inspection is available on every target with sufficient address width for
the input file.

!!! warning "Trusted libraries"
    Loading executes native code, including indirect function resolvers.
    The caller must trust the library, its dependencies and the supplied
    procedure signatures. Mapping checks provide no isolation from this code.

## File inspection

```quxlang
::read_file FUNCTION(@path CONST& std::string): io::buffer
::read_file FUNCTION(@input CONST& io::file): io::buffer
::filename FUNCTION(@ARG:path io::buffer_const_ref): io::buffer_const_ref

::elf_image STRUCT NO_IMPLICIT_DEFAULT_CONSTRUCTOR
.CONSTRUCTOR FUNCTION(@bytes io::buffer_const_ref)
.name FUNCTION() CONST: io::buffer_const_ref
.thread_size FUNCTION() CONST: SZ
.dependency_count FUNCTION() CONST: SZ
.dependency FUNCTION(@ARG:index SZ) CONST: io::buffer_const_ref
```

The path overload of `read_file` reads an entire file into owned storage.
The open-file overload reads from the current position through the end of
the file and leaves ownership with the caller. `filename` references the
portion of the path following the last slash. The image references
its bytes through inspection and library construction. The input must
remain valid and immutable throughout those operations.

The constructor reads the program headers and the
[ELF dynamic table](https://gabi.xinuos.com/elf/08-dynamic.html).
Section headers are optional. The symbol count comes from the System V
or GNU hash table. The image reads GNU symbol versions when present.

| Member | Result |
| --- | --- |
| `name()` | The `DT_SONAME` byte range or an empty range. |
| `thread_size()` | The in-memory size of `PT_TLS` in bytes, including the zero-filled suffix. |
| `dependency_count()` | The number of `DT_NEEDED` entries. |
| `dependency(index)` | The library name view at the zero-based index in declaration order. An invalid index throws `dynamic::load_error`. |

## Symbol provider

```quxlang
::symbol_kind ENUM [unspecified DEFAULT, function, object, thread_local];

::import_symbol STRUCT
{
  .library VAR io::buffer_const_ref;
  .version VAR io::buffer_const_ref;
  .name VAR io::buffer_const_ref;
  .weak VAR BOOL;
  .kind VAR symbol_kind;
}
```

The provider implements the following two member functions.

```quxlang
.supports FUNCTION(@library io::buffer_const_ref) CONST: BOOL
.resolve FUNCTION(@request CONST& dynamic::import_symbol) CONST: ADDRESS
```

`supports` accepts or rejects a required library name. `resolve` returns
the address of an import or null for an unresolved reference. Null is
valid for a weak import of a function or ordinary object.
A thread-local import, including a weak one, requires its address in
the loading thread and a fixed thread-relative offset in every worker.
The provider references the request and all names for the duration of the
call. An unversioned request carries empty library and version ranges.

## `dynamic::library`

```quxlang
::library INCLUDE_IF(supports_loading) STRUCT ROOTED NO_IMPLICIT_DEFAULT_CONSTRUCTOR
.CONSTRUCTOR FUNCTION(@image CONST& elf_image, @provider MUT& AUTO(provider_type),
  @thread_storage io::buffer_ref DEFAULT(io::buffer_ref(@data NULL, @size 0)),
  @source CONST& std::string DEFAULT(std::string()))
.initialize FUNCTION() MUT
.thread_storage_size FUNCTION() CONST: SZ
.initialize_thread FUNCTION(@storage io::buffer_ref) CONST
.name_bytes FUNCTION() CONST: io::buffer_const_ref
.source_path FUNCTION() CONST: io::buffer_const_ref
.load_bias FUNCTION() CONST: ADDRESS
.program_headers FUNCTION() CONST: io::buffer_const_ref
.contains_address FUNCTION(@ARG:address ADDRESS) CONST: BOOL
.resolve FUNCTION(@name io::buffer_const_ref, @version io::buffer_const_ref DEFAULT(io::buffer_const_ref()),
  @kind symbol_kind DEFAULT(symbol_kind::unspecified)) CONST: ADDRESS
.procedure TEMPLATE(@signature TYPE AUTO) FUNCTION(@name io::buffer_const_ref) CONST: signature
```

The constructor maps the load segments, zeroes their memory suffixes,
binds imports, applies [relocations](https://gabi.xinuos.com/elf/06-reloc.html)
and sets the segment permissions. The input file can be released after
construction. All dependencies must outlive the library. The caller
registers the object with the provider before calling `initialize()`,
which runs `DT_INIT` and the initialization array once with the process
argument count, argument vector and environment vector. Destruction runs
the finalization array in reverse order and then `DT_FINI` for an
initialized object. Destruction releases the mapped pages.

The loader supports ELF64 RELA relative, absolute, global-data, jump-slot
and static-storage TLS relocations, packed RELR and GNU RELRO. AMD64 also
supports GNU indirect functions and indirect relative relocations. It
rejects incompatible machine types, executable stacks, text relocations,
writable executable segments and load segments sharing a protection page.
The loader resolves procedure slots eagerly.

A library with TLS requires a per-thread storage reservation. The
constructor initializes the loading thread. `thread_storage_size()`
includes alignment padding. Each worker calls `initialize_thread` once
with the same thread-relative storage location before entering the library.

The provider can bind `__tls_get_addr` to the following C entry point.

```quxlang
::thread_address INCLUDE_IF(supports_loading) FUNCTION(%index ADDRESS) NOEXCEPT: ADDRESS
```

The index points to a pair of native words written by this loader's TLS
relocations. The first word holds a thread-relative base offset. The
second word selects a byte relative to that base. The entry point returns
the address of the selected byte in the current thread.

The loader copies the optional source path and the original ELF64
program header table. The following operations describe the mapped object.

| Member | Result |
| --- | --- |
| `name_bytes()` | The `DT_SONAME` value or the final component of the source path if the name is absent. |
| `source_path()` | The supplied source path or the object name for an anonymous image. A file path has a trailing zero outside the returned range. |
| `load_bias()` | The base address added to an ELF virtual address to locate it in the process. |
| `program_headers()` | A view of the ELF64 program header table in file order. |
| `contains_address(address)` | Whether a loadable segment contains the address. Gaps between segments are excluded. |

`resolve` locates a name
in the sorted export table with logarithmically many comparisons, then
checks the matching definitions. It returns null if none match. An empty version
selects the default definition. An unspecified kind accepts every symbol
kind. Thread-local lookup returns the calling thread's instance.
`procedure` requires a default function definition and returns its address
with the supplied procedure pointer type. The caller is responsible for
matching the native ABI. All referenced names, addresses and procedures
expire when the library is destroyed. Workers and calls must finish first.

## Failures

`dynamic::load_error` contains a `reason` of type `STRING_CONSTANT` and an
owned `name` of type `std::string`. The name identifies the offending
symbol or dependency when available. Format, mapping, binding and required
procedure lookup failures throw this type. File, allocation and checked
arithmetic failures propagate to the caller.

[Module `xdl`](../xdl/index.md) provides a dependency registry, per-thread
storage initialization and a glibc symbol provider.
