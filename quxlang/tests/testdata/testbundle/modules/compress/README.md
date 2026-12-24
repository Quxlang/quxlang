# Compression

The `compress` module encodes and decodes complete byte ranges in memory. The
module uses `io::buffer_const_ref` for input and appends to an independent
`io::byte_writer`. The writer owns the result. A call that grows the writer
can invalidate views of its storage.

| Encoding | Encoder | Decoder |
| --- | --- | --- |
| [Raw DEFLATE](https://www.rfc-editor.org/rfc/rfc1951) | `write_deflate` | `read_deflate` |
| [zlib](https://www.rfc-editor.org/rfc/rfc1950) | `write_zlib` | `read_zlib` |
| [gzip](https://www.rfc-editor.org/rfc/rfc1952) | `write_gzip` | `read_gzip` |

```quxlang
LANGUAGE QUXLANG EN 0.0;

IMPORT compress;
IMPORT io;

::main FUNCTION(): I32
{
  VAR encoded io::byte_writer;
  compress::write_gzip(@input "first", @output encoded);
  compress::write_gzip(@input "second", @output encoded);

  VAR decoded io::byte_writer;
  compress::read_gzip(@input encoded.bytes(), @output decoded, @max_bytes 11);
  IF (decoded.bytes().content_equals("firstsecond")) {
    RETURN 0;
  }
  RETURN 1;
}
```

Each encoder accepts `@input io::buffer_const_ref` and
`@output MUT& io::byte_writer`. It emits one fixed Huffman block, including
for empty input. The gzip encoder emits one member with a zero timestamp.
The zlib encoder specifies a 32 KiB window and no preset dictionary.

Each decoder accepts the same arguments and an optional `@max_bytes SZ`.
The default is the maximum value of `SZ`. The limit counts newly appended
bytes, including all members of a gzip stream. Existing output never forms
part of the decoding history. A failure restores the original output length
and contents.

The decoder accepts stored, fixed Huffman and dynamic Huffman blocks, including
overlapping matches. The raw and zlib decoders require exactly one stream.
The zlib decoder checks the advertised window and Adler-32 trailer. Preset
dictionaries are unsupported. The gzip decoder accepts one or more consecutive
members. It skips extra data, original names and comments, checks the optional
header CRC, and verifies each member's CRC-32 and size. All decoders reject
trailing data. Raw DEFLATE has no checksum.

Malformed, truncated and unsupported streams raise `compress::invalid_stream`.
An expansion beyond the specified output limit raises
`compress::output_limit_exceeded`. An application that processes untrusted
input can set the limit before decompression without trusting a size field
in the input.

`compress::crc32(bytes)` returns the reflected CRC-32 of an
`io::buffer_const_ref` as a `U32`. The checksum of an empty range is zero.
