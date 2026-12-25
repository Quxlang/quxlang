# Mapped files, locks and disjoint buffers

The `io` module supplies these facilities on Linux, macOS, FreeBSD, OpenBSD and Windows. A [`file_ref`](file-ref.md) provides the underlying file identity. The path can change while that file is open.

## `io::mapped_region`

```quxlang
IMPORT io;

VAR input := io::open_read(@path "records.bin");
VAR records io::mapped_region :(@file input.reference(), @offset 12);
VAR contents := records.bytes();
```

A move-only `mapped_region` owns a mapped byte range. Default construction creates an empty region. The file constructor accepts a non-owning `@file` reference, an optional `@offset U64` in bytes, an optional `@size std::optional#SZ` and an optional `@access io::mapping_access`. The range begins at offset zero by default. Omitted size selects the remainder of the file. The file must be a regular file. The complete range must lie within the file and fit in the target address space after native alignment. The constructor accepts offsets at arbitrary byte boundaries and handles page or allocation granularity internally. An empty range requires no native mapping.

| Access | Contract |
| --- | --- |
| `read_only` | The default maps the file for reading. |
| `read_write` | Shared writable pages require a file opened for reading and writing. |
| `copy_on_write` | Private writes modify the process view and leave the underlying file unchanged. |

Construction with `@size bytes` alone creates a private writable region initialized to zero. The constructor accepts a zero size. A failed native allocation raises `io::mapping_error::allocation_failed` on POSIX targets or `io::filesystem_failure` with the native code on Windows.

`size()` returns the exposed byte count. `bytes()` returns a `buffer_const_ref`. `writable()` returns a `buffer_ref` or raises `mapping_error::read_only`. The file may close after construction. The mapped range must stay within the file throughout every access. Truncation or a backing storage error can cause a native fault. Moving the region transfers ownership and empties the source. Destruction releases the mapping and invalidates its views.

`flush()` requests writeback of the shared view and reports native failures. For durability, the file owner can follow it with `file_ref.synchronize()` to include file metadata and device caches. Private and read-only views raise `mapping_error::not_shared`. Invalid file ranges raise `mapping_error::invalid_range`. File operations and native mapping errors raise `filesystem_failure`.

The native interfaces are [`mmap`](https://pubs.opengroup.org/onlinepubs/9799919799/functions/mmap.html), [`MapViewOfFile`](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-mapviewoffile) and [`FlushViewOfFile`](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-flushviewoffile).

## `io::file_lock`

```quxlang
VAR target := io::open_read_write(@path "cache.bin");
VAR guard io::file_lock :(@file target.reference());
target.truncate();
target.write_bytes(@buffer_ref "ready");
guard.unlock();
```

The `file_lock` constructor waits for a whole-file lock. An optional `@mode` selects `lock_mode::shared` or the default `lock_mode::exclusive`. Shared holders can coexist. An exclusive holder requires the absence of other holders. The function `try_file_lock(@file reference, @mode mode)` returns a `std::optional#io::file_lock` without waiting for a conflicting holder. An empty result indicates contention. Other native failures raise `filesystem_failure`.

The file must stay open until release. The caller coordinates all locks on a single open file description, including duplicate handles. Moving a lock transfers its ownership. `owns_lock()` reports ownership. `unlock()` releases ownership and reports native errors. Destruction attempts release without throwing.

POSIX targets use advisory [`flock`](https://man.openbsd.org/flock.2) locks. Windows uses [`LockFileEx`](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-lockfileex) over the complete range, including future file growth. Native filesystems can impose additional restrictions. Mapped access requires its own coordination.

## `io::range_lock`

```quxlang
VAR region io::range_lock :(@file target.reference(), @offset 4096, @size 512);
VAR next := io::try_range_lock(@file target.reference(), @offset 4608, @size 512);
```

The range guard accepts the same file and mode as `file_lock`. It protects exactly `@size U64` bytes starting at `@offset U64`. The size must lie between one and the largest signed 64-bit value. The final byte offset must fit in a signed 64-bit value. A range can extend past EOF. Invalid bounds raise `invalid_transfer_size` before the native request.

`try_range_lock` returns an optional guard and leaves the result empty on contention. Disjoint ranges permit independent exclusive locks. A shared range excludes overlapping exclusive requests from other owners. The ownership queries, explicit release and destruction follow the whole-file guard contract.

Linux and macOS use open file description locks. Duplicated descriptors share ownership. FreeBSD and OpenBSD use process-owned [record locks](https://man.openbsd.org/fcntl.2). Closing any descriptor for the same file in that process can release its record locks. A caller must avoid overlapping range requests from a single owner because the kernel can merge or replace the locked intervals. Windows uses the file handle and the exact requested range. Applications coordinating access must use the same locking mechanism across participants. The interaction between whole-file and range locks varies by system and filesystem.

## `io::read_scattered` and `io::write_gathered`

```quxlang
::read_scattered FUNCTION(@file io::file_ref, @buffers std::const_span#io::buffer_ref): U64
::write_gathered FUNCTION(@file io::file_ref, @buffers std::const_span#io::buffer_const_ref): U64
```

Each operation processes nonempty buffers in order at the current file position. The result counts transferred bytes. The descriptor list retains its original addresses and sizes. Read destinations must be disjoint. Reading stops at the end of the last buffer or at EOF, leaving the unused suffix unchanged. Writing completes all source bytes or throws. A failed operation can have transferred a prefix.

POSIX implementations use [`readv` and `writev`](https://www.man7.org/linux/man-pages/man2/readv.2.html) in batches of at most 16 ranges. Windows uses ordinary file transfers because [`ReadFileScatter`](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-readfilescatter) and [`WriteFileGather`](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-writefilegather) require unbuffered handles and page-sized segments. A complete operation can require several native calls. Applications sharing a file position synchronize access across the entire operation.
