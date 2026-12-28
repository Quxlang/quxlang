# Module `compress`

Module `compress` · source files `gzip.qxs`, `zlib.qxs`, `deflate.qxs`, `inflate.qxs` and `crc32.qxs`

The `compress` module reads and writes raw DEFLATE, gzip and zlib streams.
Each codec reads a [byte range](../io/byte-streams.md#byte-storage) and appends to an
[`io::byte_writer`](../io/byte-streams.md#iobyte_writer). The input must occupy storage independent of the writer.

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
Adler-32 checksum of the input in big-endian order. The
[PNG encoder](../png/index.md) uses this format for filtered scanlines.

## `compress::zlib_encoder`

```quxlang
::zlib_encoder STRUCT
.write FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer, @final BOOL) MUT
```

The first call emits the zlib header. Each call adds one DEFLATE block
and updates the running Adler-32 checksum. The encoder retains pending
bits between calls and starts a new match table for each block. The
caller can release each input after the call and use separate output
writers if their bytes are concatenated in order. A call with `@final TRUE`
finishes the block, writes the checksum and resets the encoder. An empty
final input is valid.

## DEFLATE encoding

```quxlang
::write_deflate FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer)
```

`write_deflate` appends a raw stream without a wrapper or checksum.
Each of the three single-call encoders uses one
[fixed Huffman DEFLATE block](https://www.rfc-editor.org/rfc/rfc1951#section-3.2.6).
The encoder uses an 8 KiB table to locate one candidate match for each
four-byte sequence. It verifies matches within the 32 KiB window before
emitting a length and distance. The encoder reserves space for the
longest literal encoding and trims the output to the encoded length.
Encoding takes linear time in the input size and constant working
storage in addition to the output. Growth of the writer can also copy
the existing output.

## Decoding

```quxlang
::read_deflate FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer,
  @max_bytes SZ DEFAULT((0 AS SZ) #!!))
::read_gzip FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer,
  @max_bytes SZ DEFAULT((0 AS SZ) #!!))
::read_zlib FUNCTION(@input io::buffer_const_ref, @output MUT& io::byte_writer,
  @max_bytes SZ DEFAULT((0 AS SZ) #!!))
```

All three decoders accept stored blocks and fixed or dynamic Huffman
blocks. `read_deflate` consumes one complete raw stream. `read_gzip`
consumes one or more complete members, verifies the checksum and size of
each member and concatenates their decoded bytes. `read_zlib` checks the
declared window and Adler-32 checksum and rejects preset dictionaries.

The limit applies to the bytes appended by the call, including all gzip
members. Exceeding it raises `compress::output_limit_exceeded`. Malformed,
truncated or unsupported input raises `compress::invalid_stream`. A failed
decode restores the original output length and contents.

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
