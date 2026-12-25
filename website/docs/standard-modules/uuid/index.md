# Module `uuid`

The module represents [RFC 9562](https://www.rfc-editor.org/rfc/rfc9562.html) UUIDs as 16 bytes in big-endian order. It imports `std`, `io`, `crypto` and `time`.

```quxlang
IMPORT uuid;

VAR key := uuid::parse("017f22e2-79b0-7cc3-98c4-dc0c0c07398f");
TEST_ASSERT(key.unix_milliseconds() == 1645557742000);
VAR random_key := uuid::v4();
VAR time_key := uuid::v7();
```

## Representation and conversions

A default-constructed `uuid::uuid` holds the nil UUID. The `bytes` member has type `[16]BYTE`. Equality compares all bytes. Ordering is lexicographic in unsigned byte order. `SERIALIZE` and `DESERIALIZE` transfer exactly 16 bytes, starting with the most significant byte. The representation works with `std::default_hasher`.

`uuid::parse(text)` accepts a `std::string_view` containing 32 hexadecimal digits in groups of 8, 4, 4, 4 and 12 digits separated by hyphens. Either letter case is valid. A syntax error throws `uuid::error::invalid_text`. All versions and variants are representable. `to_string()` returns an owning lower-case `std::string` in this format. `write(@output writer)` sends the same 36 bytes directly to a byte writer.

`is_nil()` tests whether all bytes are zero. `version()` returns the version nibble as `U8`. `variant()` returns one of `uuid::variant::ncs`, `rfc`, `microsoft` and `reserved` according to the prefix of byte eight. `unix_milliseconds()` returns the 48-bit timestamp of a version 7 RFC UUID as `U64`. Other layouts raise `uuid::error::invalid_version`.

## Generation

`uuid::v4(@random_bytes bytes)` accepts `[16]BYTE`. It sets the version and variant and preserves the other 122 bits. `uuid::v7(@unix_milliseconds t, @random_bytes bytes)` accepts a `U64` Unix millisecond count and `[10]BYTE`. It places the timestamp first and preserves 74 random bits. A timestamp outside 0 through 281474976710655 raises `uuid::error::timestamp_out_of_range`.

The zero-argument forms `uuid::v4()` and `uuid::v7()` use [`crypto::secure_random`](../crypto/index.md) where `crypto::secure_random_supported` is true. The latter reads the [system clock](../time/index.md) and rejects a time before the Unix epoch. Clock and entropy failures propagate. UUIDs from the same millisecond have random order. A backward clock adjustment can produce values that sort before earlier results.
