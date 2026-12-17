# Module `compress`

Module `compress` · source files `gzip.qxs`, `zlib.qxs`, `deflate.qxs` and `crc32.qxs`

The `compress` module encodes a borrowed [byte range](../io/buffer-ref.md)
as a gzip member or a zlib stream. Both encoders append to an
[`io::byte_writer`](../io/byte-streams.md#iobyte_writer) and preserve the
existing output. The input must occupy storage independent of the writer.

## `compress::write_gzip`

```quxlang
::write_gzip FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer)
```

The function appends one [gzip member](https://www.rfc-editor.org/rfc/rfc1952).
The trailer contains the CRC-32 of the input and its byte count modulo
2³², both in little-endian order. An empty input produces a complete member.

## `compress::write_zlib`

```quxlang
::write_zlib FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer)
```

The function appends one [zlib stream](https://www.rfc-editor.org/rfc/rfc1950)
with a 32 KiB window and no preset dictionary. The stream ends with the
Adler-32 checksum of the input in network byte order. The
[PNG encoder](../png/index.md) uses this format for filtered scanlines.

## DEFLATE encoding

Each call encodes the input as one
[fixed Huffman DEFLATE block](https://www.rfc-editor.org/rfc/rfc1951#section-3.2.6).
The encoder uses an 8 KiB table to locate one candidate match for each
four-byte sequence. It verifies matches within the 32 KiB window before
emitting a length and distance. The encoder reserves space for the
longest literal encoding and trims the output to the encoded length.
Encoding takes linear time in the input size and constant working
storage in addition to the output. Growth of the writer can also copy
the existing output.

## `compress::crc32`

```quxlang
::crc32 FUNCTION(@ARG:input io::buffer_const_ref): U32
```

The function computes the reflected CRC-32 used by gzip and PNG.
The checksum of an empty range is zero. The checksum of the ASCII text
`123456789` is 3421780262. Eight precomputed tables advance the checksum
by eight input bytes per iteration. The function takes linear time and
constant working storage.

## Example

The program prints a checksum and reuses the same writer to measure
the size of each encoding.

```quxlang
--8<-- "example-programs/reference-programs/compress_streams/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/compress_streams/expected-output.txt"
```
