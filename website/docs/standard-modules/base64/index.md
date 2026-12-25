# Module `base64`

The `base64` module implements the standard and URL-safe alphabets of [RFC 4648](https://www.rfc-editor.org/rfc/rfc4648.html). The module depends on `std` and `io`.

```quxlang
IMPORT base64;
IMPORT io;

VAR text := base64::encode(@ARG "hello", @alphabet base64::alphabet::url_safe, @padding FALSE);
VAR bytes := base64::decode(@ARG text, @alphabet base64::alphabet::url_safe, @padding FALSE);
TEST_ASSERT(io::buffer_const_ref(@buffer bytes).content_equals("hello"));
```

## Complete input

`encode(input)` returns a `std::string`. `decode(input)` returns an `io::buffer`. Both functions accept an [`io::buffer_const_ref`](../io/buffer-ref.md), including a string literal, string or string view. The overloads `encode(@input input, @output output)` and `decode(@input input, @output output)` append bytes to a mutable writer with a `write_byte` member. The input storage must be independent of the output.

Each overload takes two optional arguments. `@alphabet` selects `base64::alphabet::standard` by default or `base64::alphabet::url_safe`. The latter uses `-` and `_` in place of `+` and `/`. `@padding` defaults to `TRUE`. In that mode the encoder adds `=` characters to complete a group of four and the decoder requires exactly that padding. With `@padding FALSE` the encoder omits padding and the decoder rejects every `=`. Encoded output has no line breaks.

## Incremental processing

`base64::encoder` and `base64::decoder` accept the same two options at construction. An operation consists of any number of `update(@input chunk, @output writer)` calls followed by `finish(@output writer)` on the encoder or `finish()` on the decoder. Chunks can be empty and may split a group at any byte. The encoder emits the last incomplete group at completion. The decoder validates the final length and pad bits at completion. A successful finish resets the state for another operation with the same options.

The decoder throws `base64::invalid_encoding` for an invalid alphabet character, whitespace, malformed padding, a final group of one digit or nonzero unused bits. A writer exception propagates to the caller. An error can leave a prefix in the destination. The caller discards the interrupted state. The owning overloads expose results only after successful completion. Incremental operations require constant storage in addition to input and output and take linear time.
