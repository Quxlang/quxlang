# Module `unicode`

The module uses the [Unicode 18.0.0 Character Database](https://www.unicode.org/versions/Unicode18.0.0/). `unicode::version` is the string constant `"18.0.0"`. The module imports `std` and `io`. The compiler reads immutable generated tables from the source bundle. Property lookup requires no runtime table construction or locale initialization.

```quxlang
IMPORT unicode;

VAR text := unicode::normalize("é");
TEST_ASSERT(text == "é");
TEST_ASSERT(unicode::case_fold("Straße") == "strasse");
VAR clusters unicode::grapheme_reader :(@input "á👩‍🔬");
TEST_ASSERT(clusters.next().value() == "á");
TEST_ASSERT(clusters.next().value() == "👩‍🔬");
```

## Encoding and iteration

UTF-8 inputs use [`io::buffer_const_ref`](../io/buffer-ref.md). UTF-16 inputs use [`std::const_span#U16`](../std/views.md) and contain native code units. A conversion preserves embedded zeros and byte order marks as data. It adds no terminator. A malformed encoding or an invalid scalar raises [`io::invalid_unicode`](../io/byte-streams.md#unicode-scalars) except for the Boolean validation functions.

| Operation | Contract |
| --- | --- |
| `is_scalar(point)` | The result is true for values from zero through U+10FFFF outside the surrogate range. |
| `is_valid_utf8(input)` | The result indicates whether the entire input consists of complete shortest-form UTF-8 sequences for scalar values. |
| `decode_utf8(input)`, `encode_utf8(scalars)` | The former returns a `std::dynarr#U32` of scalars. The latter encodes a range of scalars as a `std::string`. |
| `to_utf16(input)`, `from_utf16(units)` | These functions convert between UTF-8 and UTF-16. The results are `std::dynarr#U16` and `std::string` respectively. |
| `read_utf16(@input units, @position index)` | The function consumes one scalar and advances the mutable `SZ` index by one or two units on success. A missing scalar or incomplete or invalid pair leaves the index unchanged. |
| `write_utf16(@scalar point, @output units)` | The function appends one or two code units to a mutable `std::dynarr#U16`. |

`scalar_reader(@input bytes)` yields a `std::optional#U32` from each `next()` call. `grapheme_reader(@input view)` accepts a `std::string_view` and yields a `std::optional#std::string_view` for each default extended grapheme cluster under [UAX #29](https://www.unicode.org/reports/tr29/tr29-49.html). The reader recognizes combining sequences, Hangul, regional indicator pairs, Indic conjuncts and emoji joiner sequences. Neither reader allocates storage. An empty optional indicates exhaustion. `offset()` returns the next byte offset. The input storage must outlive the reader and all returned views.

## Character properties

`category(point)` returns a `unicode::general_category`. The alternatives correspond to the 30 General_Category values, using lower-case names such as `uppercase_letter`, `nonspacing_mark`, `decimal_number`, `other_symbol`, `surrogate` and `unassigned`. `combining_class(point)` returns the canonical combining class as `U8`. `east_asian_width(point)` returns a `unicode::width` of `neutral`, `narrow`, `halfwidth`, `ambiguous`, `wide` or `fullwidth`. `decimal_value(point)` returns an optional `U8` digit in the range zero through nine for decimal digits.

All of these operations and the following predicates accept a `U32` code point through U+10FFFF, including surrogate code points. A larger value raises `io::invalid_unicode`. Each lookup uses a bounded number of table accesses.

| Predicate group | Functions |
| --- | --- |
| General category | `is_letter`, `is_mark`, `is_number`, `is_decimal_digit`, `is_punctuation`, `is_symbol`, `is_separator`, `is_control` |
| Derived and binary properties | `is_alphabetic`, `is_uppercase`, `is_lowercase`, `is_white_space`, `is_default_ignorable_code_point` |
| Identifiers | `is_xid_start`, `is_xid_continue` |
| Emoji | `is_emoji`, `is_emoji_presentation` |

## Case mapping

`to_lower(scalar)`, `to_upper(scalar)` and `simple_case_fold(scalar)` apply simple one-to-one mappings. Each accepts and returns a `U32` scalar. The functions `lowercase(input)`, `uppercase(input)` and `case_fold(input)` return UTF-8 strings with the full language-independent mappings. They can expand one scalar into several. Lowercasing applies the contextual final-sigma rule. Case folding uses the default common and full mappings. Locale-specific tailoring requires separate application logic. Case folding can change normalization form.

## Normalization

`normalize(input)` returns a UTF-8 string. `normalize(@input bytes, @output writer)` writes UTF-8 through `write_byte` to an independent destination. `is_normalized(input)` compares the normalized bytes to the input without storing a second string. Each form accepts an optional `@form unicode::normalization_form`. The default is `nfc`.

| Form | Mapping |
| --- | --- |
| `nfc` | Canonical decomposition, canonical ordering and canonical composition |
| `nfd` | Canonical decomposition and canonical ordering |
| `nfkc` | Compatibility decomposition, canonical ordering and canonical composition |
| `nfkd` | Compatibility decomposition and canonical ordering |

The functions implement [UAX #15](https://www.unicode.org/reports/tr15/tr15-58.html), including composition exclusions and algorithmic Hangul handling. Normalization retains one combining sequence, with 16 entries stored inline. Long disordered sequences use stable counting sort. Space in addition to input and output is proportional to the longest pending sequence. A writer exception or an encoding error can leave a prefix in the destination.
