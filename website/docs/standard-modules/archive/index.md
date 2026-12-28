# Module `archive`

The `archive` module reads and writes ar, tar, gzip-compressed tar, CPIO,
ZIP, Debian packages and binary RPM packages. Readers take a
[byte range](../io/byte-streams.md) and return owning values. Writers
append to an `io::byte_writer`. The input and output occupy independent
storage. The caller selects the archive format.

```quxlang
--8<-- "example-programs/reference-programs/archive_round_trip/main.qxs"
```

The program prints the size of the decoded file.

```text
--8<-- "example-programs/reference-programs/archive_round_trip/expected-output.txt"
```

## Entries and limits

```quxlang
::entry_kind ENUM [regular_file DEFAULT, directory, symbolic_link, hard_link];
::entries ALIAS std::dynarr#entry;
```

Each `archive::entry` owns its `path` (`std::string`) and `data`
(`io::byte_writer`). For a link, `data` contains the target path. A
directory has empty data. Names and link targets must be nonempty and
contain no zero bytes. `kind` identifies the entry type. The `U32` fields
`permissions`, `user_id`, `group_id` and `modified` hold the low twelve
POSIX mode bits, numeric owner and group identifiers, and whole seconds
since the Unix epoch. The default permissions are 420 in decimal.
Each format determines which fields it can represent.

`archive::read_limits(@max_bytes size, @max_entries count)` limits the
sum of entry data sizes, including link targets, and the number of entries.
Each bound defaults to the maximum `SZ`. A reader accepts `@limits` by
value. The optional `@max_tar_bytes` and `@max_cpio_bytes` limits bound
the complete decoded inner archives, including headers and padding. They
also default to the maximum `SZ`. These bounds describe decoded content.
Paths, metadata and allocation capacity can require additional memory.

The reader returns data in memory. Applications that extract files must
validate paths and link targets against the destination directory.

## Archive readers and writers

The following readers take `@input io::buffer_const_ref` and
`@limits read_limits DEFAULT(read_limits())` and return `entries`.
Writers take `@files CONST& entries` and `@output MUT& io::byte_writer`.
The table lists additional arguments.

| Reader and writer | Supported representation and options |
| --- | --- |
| `read_ar`, `write_ar` | Regular files. The reader accepts common, BSD and GNU names and skips GNU name and symbol tables. |
| `read_tar`, `write_tar` | The writer emits ustar headers with GNU extensions for long names and large numbers. |
| `read_tar_gzip`, `write_tar_gzip` | The reader accepts `@max_tar_bytes SZ`. The outer stream uses [gzip](../compress/index.md). |
| `read_cpio`, `write_cpio` | The writer accepts `@format cpio_format`. The choices are `newc` (default), `crc` and `odc`. |
| `read_zip`, `write_zip` | The reader returns entries in central directory order. The writer accepts `@method zip_method` and `@zip64 BOOL`. The methods are `stored`, `deflate` and `automatic` (default). Automatic mode stores a file unchanged when compression would not reduce its size. The `zip64` argument defaults to `FALSE`. |

## Debian packages

```quxlang
::write_deb FUNCTION(@control io::buffer_const_ref, @files CONST& entries,
  @output MUT& io::byte_writer, @control_files CONST& entries DEFAULT(entries()),
  @gzip BOOL DEFAULT(TRUE))
::read_deb FUNCTION(@input io::buffer_const_ref, @limits read_limits DEFAULT(read_limits()),
  @max_tar_bytes SZ DEFAULT((0 AS SZ) #!!)): deb_package
```

The control paragraph includes its final newline. `control_files` supplies
auxiliary entries. The writer stores the control and data archives as gzip
streams by default. `@gzip FALSE` selects uncompressed tar.

The reader checks the `debian-binary` version and traverses the outer ar
members as views. It skips extension members whose names begin with an
underscore before each required archive. The `deb_package` result contains
`control` and `files`, both of type `entries`. The control entries include
the control file. Both archives share the entry, data and tar byte limits.

## RPM packages

```quxlang
::write_rpm FUNCTION(@metadata CONST& rpm_metadata, @files CONST& entries,
  @output MUT& io::byte_writer, @gzip BOOL DEFAULT(TRUE))
::read_rpm FUNCTION(@input io::buffer_const_ref, @limits read_limits DEFAULT(read_limits()),
  @max_cpio_bytes SZ DEFAULT((0 AS SZ) #!!)): rpm_package
```

The writer emits an unsigned binary RPM v4 package with a `newc` payload.
The payload is gzip-compressed by default. `@gzip FALSE` stores the CPIO
archive directly. `rpm_metadata` accepts `@name`, `@version`, `@summary`
and `@license` strings. Optional arguments include `@release` (default
`"1"`), `@architecture` (default `"noarch"`), `@description` (an empty
value selects the summary) and `@build_time U32` (default zero).
The `rpm_package` result contains `metadata` and `files`. Digest checks
do not authenticate the package publisher.

## Errors

| Exception | Condition |
| --- | --- |
| `archive::invalid_archive` | An archive is malformed or a value cannot be represented in its field. |
| `archive::unsupported_archive` | The format implementation does not support the requested encoding or entry type. |
| `archive::archive_limit_exceeded` | A reader exceeds a configured limit. This includes inner archives that exceed the bound during gzip decompression. |
