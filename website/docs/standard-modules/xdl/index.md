# Module `xdl`

!!! warning "Experimental API"
    The XDL API is experimental, and is likely to change before Quxlang 1.0,
    in particular, as related to thread initialization.
    
XDL is the eXternal Driver Loader for Quxlang. 
The external driver loader combines [`dynamic::library`](../dynamic/index.md)
with symbols needed to load various external "driver" libraries.

For example, XDL can be used to load Vulkan "drivers" which are compiled against
GNU glibc, despite the Quxlang runtime not linking against glibc. XDL provides
glibc ABI compatible interfaces to external drivers that allows interop.

Currently, the loader is available
on Linux ARM64 and x86-64 when `ENVIRONMENT_IS_STATIC` is true.
This is an implementation limitation, XDL support for loading drivers on
all other platforms is planned. 

XDL implements the supported imports in Quxlang and uses the static
runtime and Linux system calls. A driver can declare `libc.so.6` or
`libm.so.6` in its dependency table and call the supplied entry points
without mapping either file. The executable needs no system ELF interpreter.

## Motivation

Quxlang programs are designed to compile hermetically without any C or C++ client side libraries.
Furthermore, system libraries (e.g. Win32, glibc) are often inefficient, which sometimes merits
reimplementation of system library features. (For example, Win32 malloc/free memory allocation
is very slow, and GNU glibc/libstdc++ has notoriously bad exception unwinding performance).

Using the glibc directly would force Quxlang to use inefficient system APIs and
dynamic linking when faster static linking would be possible,
on the other hand, many external drivers are compiled against the glibc ABI,
and expect binary compatibility with it.

XDL bridges the gap by providing glibc compatible ABIs to external drivers without linking in
glibc itself.

## Example

This example reserves static TLS, registers a directory for dependencies
and calls an exported C function. The loader owns the mappings until
`run` returns.

```quxlang
IMPORT dynamic;
IMPORT io;
IMPORT std;
IMPORT xdl;

::storage VAR PER_THREAD [131072]BYTE ALIGN(64);

::thread_bytes FUNCTION(): io::buffer_ref
{
  RETURN io::buffer_ref(@data storage[&0], @size storage.SIZE());
}

::entry ALIAS CONST->PROCEDURE CCALL NOEXCEPT(: I32);

::run FUNCTION(@path CONST& std::string, @directory CONST& std::string): I32
{
  VAR loader xdl::loader :(@thread_storage thread_bytes<-);
  loader.add_search_directory(@path directory);
  VAR object CONST& dynamic::library := loader.load(@path path);
  VAR start := object.procedure#(@signature entry)(@name "start");
  RETURN start();
}
```

## `xdl::loader`

```quxlang
::thread_storage ALIAS CONST->PROCEDURE(: io::buffer_ref);

::extensions STRUCT
{
  .supports VAR CONST->PROCEDURE(@library io::buffer_const_ref: BOOL);
  .resolve VAR CONST->PROCEDURE(@request CONST& dynamic::import_symbol: ADDRESS);
}

::loader INCLUDE_IF(dynamic::supports_loading) STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@thread_storage:storage thread_storage DEFAULT(NULL),
  @extensions:additional extensions DEFAULT(extensions()))
.add_search_directory FUNCTION(@path std::string) MUT
.load FUNCTION(@path CONST& std::string) MUT: CONST& dynamic::library
.load FUNCTION(@image CONST& dynamic::elf_image,
  @source CONST& std::string DEFAULT(std::string())) MUT: CONST& dynamic::library
```

A thread can own one active loader. The owner performs all loads and
destroys the loader. The path overload reads a file and releases its
source bytes after loading. The image overload references its input for the
duration of the call. The optional source path identifies the object
during address queries and supplies a fallback name if the file lacks
`DT_SONAME`. Both overloads return a reference valid until loader
destruction.

### Dependencies and symbols

The loader examines each `DT_NEEDED` name in declaration order. An
existing mapping, a name supplied by XDL or the application's `supports`
callback can satisfy a dependency. XDL supplies `libc.so.6`, `libm.so.6`,
`libpthread.so.0`, `libdl.so.2`, `librt.so.1` and the target ELF
interpreter name.

The search list starts empty. An application can load dependencies
explicitly or add trusted directories in search order. The loader searches
only those directories for unresolved basenames and recursively loads each
dependency before its parent. The first matching file must have the
requested name if it declares a SONAME. Empty directory names, invalid
basenames, cycles, duplicate names and missing dependencies raise
`dynamic::load_error`. Dependencies initialized before a failure belong
to the loader until destruction. File and allocation errors propagate.

Relocation searches the registered objects by library, name, version and
kind, followed by the glibc provider. The optional `resolve` callback
receives unresolved strong requests. A null result fails the load. A
weak reference to a function or ordinary object may resolve to null.
Thread-local references require storage.

Driver calls to `dlopen` can obtain handles to registered objects, supplied
ABI libraries and the program. A file handle searches its own exports,
then its dependency graph in breadth-first order, then the ABI when a
dependency uses it. The program handle searches all registered objects
and the ABI. The loader owns each handle through teardown. Libraries
requested by name at run time must be registered before the call.

### Threads and cleanup

The storage callback returns a reserved writable range at a fixed offset
in every participating thread's TLS. Libraries share the reservation
in load order with alignment padding between images. Exhaustion raises
`dynamic::load_error`. The loader initializes the owner and each worker
created through its pthread interface. The owner and those workers can
enter the libraries. Changes to the registry require exclusive access.

A worker runs C++ thread-local destructors in reverse registration order
before the pthread key destructors. The application joins its joinable
workers before teardown. The loader runs registered cleanup callbacks,
collects detached workers and releases mappings in reverse load order.

## ABI coverage

The symbol tables in `xdl.qxs`, `versions.qxs` and `math.qxs` specify
the supported names and versions. The implementation targets selected
LP64 driver interfaces.

| Facility | Supported behavior |
| --- | --- |
| Storage | Aligned allocation, resizing, zeroed allocation, memory operations and per-thread `errno`. The same allocator must release each allocation. |
| Virtual memory | Mapping, permission changes, memory advice and unmapping. The `POSIX_MADV_DONTNEED` hint preserves page contents. |
| Threads | Creation with default attributes, joining, detaching, thread-specific keys and destructors, affinity, scheduling and the calling thread's name. |
| Synchronization | Private normal, recursive and error-checking mutexes, condition variables, real-time and monotonic deadlines, once initialization, read-write locks and barriers. |
| Process | Auxiliary vectors, environment lookup, UTC time, configuration queries and signal masks. Mask operations reserve signals 32 and 33. |
| Files | Descriptors, positional I/O, directory traversal, file status, file locks and unbuffered streams with selected glibc layout fields. |
| C library | C locale character tables, byte and wide strings, integer parsing, integer and string formatting, record sorting, selected regular expressions and paired `_setjmp` and `longjmp` calls. |
| Math | Selected binary32 and binary64 functions, including exponent separation, integral rounding, extrema, logarithms and powers. |
| Loading | Versioned exports, static TLS, dependency lookup, object address queries and program header iteration. |

The ABI subset excludes general locale support, floating-point variadic
formatting, arbitrary access to glibc internals and cross-library exception
unwinding. The math functions target the numerical requirements of the
supported driver paths. They provide no guarantee of correctly rounded
transcendental results.

## Off-screen Vulkan example

The test bundle's `offscreen` executable negotiates the Vulkan ICD interface
and resolves `vk_icdGetInstanceProcAddr` directly from a driver. The 3D
scene uses a shadow map, a reflection pass and a multisampled color pass.
The smaller example uses rectangular attachment clears. Both copy the
result to host-visible memory for [PNG encoding](../png/index.md).

Some driver dependencies import functions used only by unrelated features.
The executable supplies diagnostic entries for a fixed set of these imports.
Calling one terminates the example with status 125 and the function name.
The diagnostic policy belongs to the executable. XDL requires an explicit
provider for every unresolved strong import.
