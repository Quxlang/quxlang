# Archives and binary packages

The `archive` module reads and writes archives in memory. It uses the
[compression module](../compress/README.md) for DEFLATE, gzip and CRC-32.
The target's module map includes `archive`, `compress`, `crypto`, `io`,
`time`, `std`, `RUNTIME`, `system` and `posix`. The [test bundle](../../qxcbuild.yml)
contains a complete target configuration.

## Creating and reading a ZIP file

```quxlang
LANGUAGE QUXLANG EN 0.0;

IMPORT archive;
IMPORT io;
IMPORT std;

::main FUNCTION(): I32
{
  VAR files archive::entries;
  files.push_back(archive::entry(@path "docs", @kind archive::entry_kind::directory, @permissions 493));
  files.push_back(archive::entry(@path "docs/message.txt", @data "Hello, archive!\n"));

  VAR encoded io::byte_writer;
  archive::write_zip(@files files, @output encoded);
  io::write_file(@path "example.zip", @buffer_ref encoded.bytes());

  VAR input := io::read_file(@path "example.zip");
  VAR limits archive::read_limits :(@max_entries 10, @max_bytes 4096);
  VAR decoded := archive::read_zip(@input io::buffer_const_ref(@buffer input), @limits limits);
  LOOP VALUE(index SZ) FROM(0) UNTIL(decoded.size()) DO {
    std::printfln#("{} ({} bytes)")(% [decoded[index].path, decoded[index].data.size()]);
  }
  RETURN 0;
}
```

The program prints the following entries in central directory order.

```text
docs (0 bytes)
docs/message.txt (16 bytes)
```

## Entries and storage

`archive::entries` is an alias for `std::dynarr#archive::entry`. Each entry
owns its `path` string and `data` byte writer. The constructor copies the
bytes of its `@data` argument. The `data.bytes()` method returns a view of
the stored bytes. The result of a read remains valid after the input is
destroyed.

| Constructor argument | Type | Contract |
| --- | --- | --- |
| `@path` | `std::string` | The path is nonempty and contains no NUL byte. |
| `@kind` | `archive::entry_kind` | The default is `regular_file`. Other kinds are `directory`, `symbolic_link` and `hard_link`. |
| `@data` | `io::buffer_const_ref` | The default is empty. A directory has no data. A link contains its nonempty target path without a terminating NUL. |
| `@permissions` | `U32` | The low twelve POSIX mode bits exclude the file type. The default is 420 (0644 in octal). A typical directory or executable uses 493 (0755 in octal). |
| `@user_id`, `@group_id` | `U32` | Both numeric identifiers default to zero. |
| `@modified` | `U32` | The timestamp counts whole seconds since the Unix epoch. The default is zero. |

The writers take `@files CONST& archive::entries` and
`@output MUT& io::byte_writer`. Each call appends a self-contained archive.
All input storage must remain independent of the destination. A writer
restores the original output on failure. The writers use the supplied metadata
and entry order, except that RPM sorts paths. They never read the host clock
or inspect the host filesystem.

The readers take `@input io::buffer_const_ref` and optional
`@limits archive::read_limits`. The result is an `archive::entries` value
for ordinary archives and a package object for Debian and RPM files.

## Formats

| Format | Writer | Reader |
| --- | --- | --- |
| tar | `write_tar` | `read_tar` |
| gzip-compressed tar | `write_tar_gzip` | `read_tar_gzip` |
| CPIO | `write_cpio` | `read_cpio` |
| ZIP and ZIP64 | `write_zip` | `read_zip` |
| ar | `write_ar` | `read_ar` |
| Debian binary package | `write_deb` | `read_deb` |
| RPM v4 binary package | `write_rpm` | `read_rpm` |

### Tar

The writer uses ustar headers, splits paths at a directory separator where
possible and uses GNU long name and long link records when necessary. Large
numeric fields use GNU base-256 encoding. The reader accepts regular files,
contiguous files, directories, symbolic links and hard links. It checks
header checksums and requires two terminating zero blocks. It accepts GNU
long names and links and the [PAX](https://man7.org/linux/man-pages/man1/pax.1p.html)
keys `path`, `linkpath`, `size`, `uid`, `gid` and `mtime`. A global header
supplies defaults for subsequent entries. An entry header overrides those
defaults for one file. The reader discards fractional seconds. Sparse files
and negative timestamps are unsupported. A tar header checksum
does not cover file contents. The gzip wrapper checks the complete tar stream.

### CPIO

The optional `@format` selects `archive::cpio_format::newc` (the default),
`crc` or `odc`. The reader recognizes the three ASCII formats and requires
a `TRAILER!!!` record. That name is reserved. The crc format uses the
32-bit sum of the file bytes. The writer assigns inode numbers in input
order. A hard link names an earlier regular file. The target determines the
shared inode metadata. The newc and crc writers store the contents on the
last record of each group. The reader associates the contents with the
first path and represents subsequent paths as hard links to that path.

### ZIP

The optional `@method` selects `archive::zip_method::automatic` (the
default), `stored` or `deflate`. Automatic selection stores the original
bytes when compression would produce a result of equal or greater size.
The writer automatically uses ZIP64 for large counts, offsets or sizes.
`@zip64 TRUE` forces ZIP64 even for small archives. The writer emits UTF-8
names, Unix mode bits, owner identifiers and extended modification times.
Directory names gain a trailing slash on output. The reader removes that
slash. For an archive without an extended timestamp, the reader interprets
the DOS timestamp as UTC. An invalid DOS timestamp yields zero.

The reader checks local names, methods, flags, sizes, CRC-32 values and
record boundaries against the central directory. It accepts data descriptors
with or without a signature. Encryption, split archives, hard links and
compression methods other than stored and DEFLATE are unsupported.

### ar

The writer accepts regular files. It emits common names with a terminating
slash or BSD extended names. The reader also resolves GNU name table
references and skips the GNU symbol and name tables. The writer preserves
odd-sized members with a separate newline padding byte.

## Binary packages

The following program produces two unsigned binary packages from the same
file. Package paths are relative to the installation root and may start with
`./`. Absolute paths and parent components are invalid.

```quxlang
LANGUAGE QUXLANG EN 0.0;

IMPORT archive;
IMPORT io;

::main FUNCTION(): I32
{
  VAR files archive::entries;
  files.push_back(archive::entry(@path "usr/share/qux-example/message.txt", @data "Example\n"));

  VAR output io::byte_writer;
  VAR control io::buffer_const_ref := "Package: qux-example\nVersion: 1.0-1\nArchitecture: all\nMaintainer: Example <example@example.org>\nDescription: Example package\n";
  archive::write_deb(@control control, @files files, @output output);
  io::write_file(@path "qux-example.deb", @buffer_ref output.bytes());

  output.clear();
  VAR metadata archive::rpm_metadata :(@name "qux-example", @version "1.0",
    @summary "Example package", @license "MIT");
  archive::write_rpm(@metadata metadata, @files files, @output output);
  io::write_file(@path "qux-example.rpm", @buffer_ref output.bytes());
  RETURN 0;
}
```

### Debian

`write_deb` takes a complete, newline-terminated control paragraph as
`@control io::buffer_const_ref`. The caller supplies the Debian fields and
their values. The optional `@control_files` accepts auxiliary entries such
as `conffiles` and maintainer scripts. It cannot contain another control file.
The writer emits the [Debian 2.0 ar container](https://manpages.debian.org/bookworm/dpkg-dev/deb.5.en.html)
with `debian-binary`, `control.tar.gz` and `data.tar.gz` in that order.
`@gzip FALSE` selects uncompressed tar members. `read_deb` accepts both
encodings and returns an `archive::deb_package` with `control` and `files`
entry arrays. The control array includes the control file itself.

### RPM

`write_rpm` accepts `@metadata CONST& archive::rpm_metadata`. The constructor
requires `@name`, `@version`, `@summary` and `@license`. The optional
`@release`, `@architecture`, `@description` and `@build_time` default to
`"1"`, `"noarch"`, the summary and zero, respectively.

The [RPM v4 writer](https://rpm.org/docs/latest/manual/format_v4.html)
emits an unsigned Linux binary package with sorted paths, a gzip-compressed
newc payload, SHA-256 digests for regular files, the header and both payload
encodings, and legacy header and package checksums. The optional argument
`@gzip FALSE` selects an uncompressed newc payload. The writer accepts
root-owned regular files, directories and symbolic links. It rejects
duplicate paths and fields that require a size above the 32-bit format
limits. It provides the package's own name and version and declares the
required RPM features. It does not generate application dependencies,
scriptlets or signatures.

`read_rpm` returns an `archive::rpm_package` with `metadata` and `files`.
It reads the CPIO paths, including the usual `./` prefix. It checks the
stored header and payload digests when present. It accepts gzip and
uncompressed CPIO payloads. Neither package reader supports xz or Zstandard.

## Limits and errors

`archive::read_limits(@max_entries count, @max_bytes size)` bounds the
number of entries and the sum of their decoded data sizes, including
link targets. The Debian reader shares these limits across control and data
entries. Paths, headers and intermediate buffers occupy additional storage.
The gzip tar and Debian readers accept `@max_tar_bytes` for the complete
expanded tar data, including padding. The RPM reader accepts
`@max_cpio_bytes` for the complete expanded CPIO payload. Each limit defaults
to the maximum value of `SZ`. Applications that accept untrusted archives
should bound the input size, the expanded container size and the decoded
entry sizes independently.

Malformed archives and unrepresentable fields raise `archive::invalid_archive`.
Unsupported features can raise `archive::unsupported_archive`. An entry or
data limit violation raises `archive::archive_limit_exceeded`. Gzip wrapper
errors propagate as `compress::invalid_stream` or
`compress::output_limit_exceeded`.

The readers return data in memory. They do not authenticate signatures,
run scripts or create filesystem entries. Archive paths and link targets
remain untrusted. Filesystem extraction requires a separate policy for
absolute paths, parent components, links and duplicate names.
