# Module `protobuf`

The `protobuf` module reads and writes Protocol Buffers wire values through
[`io::byte_reader` and `io::byte_writer`](../io/byte-streams.md). The
application interprets field numbers according to its message schema.
[`grpc::unary`](../grpc/index.md) supplies a complete message to a service
handler.

## Reading a message

This function reads a singular `int32` field with field number 1. An absent
field has value zero. The last occurrence with the expected wire type wins.

```quxlang
IMPORT io;
IMPORT protobuf;

::read_quantity FUNCTION(@input io::buffer_const_ref): I32
{
  VAR reader io::byte_reader :(@input input);
  VAR key protobuf::field_key;
  VAR quantity I32;
  LOOP WHILE (key.read(reader)) DO {
    IF (key.number == 1 && key.encoding == protobuf::wire_type::varint) {
      quantity := protobuf::read_int32(reader);
    } ELSE {
      key.skip(reader);
    }
  }
  RETURN quantity;
}
```

`field_key.read` returns `FALSE` at the end of the input. A successful call
consumes only the key. The caller must consume the corresponding value before
reading another key. The key exposes `number U32` and `encoding wire_type`.
Field numbers range from 1 through 536870911.

| `wire_type` | Value | Action of `field_key.skip` |
| --- | --- | --- |
| `varint` | 0 | The reader consumes one unsigned base-128 integer. |
| `fixed64` | 1 | The reader advances eight bytes. |
| `length_delimited` | 2 | The reader consumes the byte count and the specified bytes. |
| `start_group` | 3 | The reader consumes the group through its matching end tag. |
| `end_group` | 4 | The field closes a group with the same number. |
| `fixed32` | 5 | The reader advances four bytes. |

The skip operation tracks nested groups in an explicit stack. It rejects an
unmatched end tag, a mismatched field number, or a missing end tag.

## Integer operations

```quxlang
::read_varint FUNCTION(@ARG:input MUT& io::byte_reader): U64
::write_varint FUNCTION(@value U64, @output MUT& io::byte_writer)
::read_int32 FUNCTION(@ARG:input MUT& io::byte_reader): I32
::write_int32 FUNCTION(@field U32, @value I32, @output MUT& io::byte_writer)
```

`read_varint` accepts up to ten bytes. Only the low bit of the tenth byte
can carry data. `write_varint` emits the shortest encoding of the value.
Neither operation includes a field key.

`read_int32` interprets the low 32 bits of a varint as a signed integer.
`write_int32` writes the field key and its value, including an explicit zero
when the caller supplies zero. Negative values use a sign-extended ten-byte
varint. A schema that omits default values can skip the write for zero.

Invalid keys, truncated values, overflowing varints, lengths beyond the input,
and invalid groups throw `protobuf::invalid_encoding`. The reader can have
advanced before an error. The caller must discard the malformed message.
