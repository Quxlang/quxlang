# Module `json`

Module `json` · source files `document.qxs`, `syntax.qxs` and `writer.qxs`

The module parses UTF-8 JSON documents and writes compact JSON into an
[`io::byte_writer`](../io/byte-streams.md). It represents numbers by their
original decimal spelling.

## `json::document`

```quxlang
::kind ENUM [null_value DEFAULT, boolean, number, string, array, object];
::error ENUM [syntax, wrong_type, missing_key, invalid_sequence];
::document STRUCT
.CONSTRUCTOR FUNCTION(@input io::buffer_const_ref)
```

Construction consumes one complete value with optional surrounding JSON
whitespace. It rejects trailing data, invalid escapes, unpaired UTF-16 surrogate
escapes and malformed numbers. Parsing and serialization traverse the document
iteratively. Each operation uses a dynamically sized stack of indices with
one entry per open object or array. Native call stack use is independent of nesting depth.
The document owns all decoded strings, names, numbers and structural indices.
Construction takes linear time and storage in the input size.

### Member functions

| Member | Result |
| --- | --- |
| `type(index)` | The `json::kind` of a value. |
| `after(index)` | The `SZ` index following the entire subtree. |
| `size(index)` | The number of elements or members as `SZ`. |
| `member(@object index, @name name)` | The index of the value of the first matching decoded member name. |
| `text(index)` | An `io::buffer_const_ref` containing decoded UTF-8 for strings or the original ASCII token for numbers. |
| `string(index)` | The decoded bytes of a string. |
| `string_view(index)` | A `json::string_view` containing the decoded string and its escape information. |
| `boolean(index)` | A `BOOL` value. |
| `integer(index)`, `unsigned_integer(index)` | An integer token converted to `I64` or `U64` with checked arithmetic. |
| `reorder_arrays(@order callable)` | Applies a permutation to the immediate children of every array. |
| `serialize(@output writer, @index index)` | Appends the selected subtree to a `json::writer`. The default index is zero. |

The root occupies index zero. Array elements occupy successive subtrees after
their parent. An object's member name occupies one string entry immediately
before its value. `after` skips all descendants in constant time. Indexed access
takes constant time. Member lookup scans names in source order. Numeric conversion
scans the token and serialization visits each selected entry.

Returned byte ranges reference the document. Moving, replacing or destroying the
document can invalidate them. Missing indices and missing names throw
`json::error::missing_key`. A category mismatch throws `wrong_type`.
Malformed input throws `syntax` or `io::invalid_unicode`.

`reorder_arrays` visits each array before its descendants, including
empty arrays. The callback receives `@positions MUT& std::dynarr#SZ`
with the ordinals from zero up to the array length in ascending order.
The ordinal at each output position selects the corresponding input
subtree. The callback may use `std::reverse`, `std::rotate` or another
permutation. It must preserve the length and include every ordinal once.
The callback's array is temporary.

An invalid permutation throws `json::error::invalid_sequence`. The
document commits the new traversal order only after all callbacks
succeed. The operation preserves member order, string storage and
number spellings. Existing entry indices can identify different values
after success. The traversal uses linear time and additional storage
in the number of entries, plus the cost of the callbacks.

## `json::writer`

```quxlang
::writer STRUCT ROOTED
.CONSTRUCTOR FUNCTION(@output MUT& io::byte_writer)
```

The destination must outlive the writer. `begin_array()` and
`begin_object()` start containers. `end()` closes the innermost container.
`key(name)` introduces one value inside an object. The template form
`constant_key#("sum")()` takes a `STRING_CONSTANT` and validates and escapes
the name at compile time. Both forms require a subsequent value.
`member#("sum")(value)` writes the name and value together. It accepts
a Boolean, a signed or unsigned 64-bit integer, a UTF-8 byte range or
a `json::string_view`. The methods `string(value)`,
`boolean(value)`, `null_value()`, `integer(value)` and `unsigned_integer(value)`
write individual values. `number(text)` accepts a complete JSON number token,
including its optional fraction and exponent. `finish()` checks that one
complete value was written.

`fields(record)` appends the public fields of a struct to an open object in
declaration order. The writer must be ready for a member name. A struct with
no public fields adds no members. The compiler derives each key from the field
name and escapes it during constant evaluation.

Each field can hold a `json::string_view`, `BOOL`, `I64`, `U64`, a nested
struct with public fields or a `std::dynarr` of supported values. Nested
structs produce objects and dynamic arrays preserve element order.
Unsupported field types cause a compilation error. The writer computes a
exact encoded length of each field, including integer digits and signs,
and reserves one contiguous output range.
For example, a computed member can follow the fields of a stored record.

```quxlang
output.begin_object();
output.fields(item);
output.member#("total")(item.price *? item.quantity);
output.end();
```

The `text()` method of `json::string_view` returns the decoded UTF-8 range.
The source document must outlive the view. The writer can copy a validated
string that contained no escapes without scanning it again. A string with
decoded escapes goes through the ordinary quoting routine.

Names and strings accept UTF-8 byte ranges. `json::write_string(@value text,
@output bytes)` writes a standalone quoted string with JSON escapes.
The destination is an `io::byte_writer`. Constant member names use the
same escaping routine during constant evaluation.
Invalid sequences of operations throw `json::error::invalid_sequence`.
The destination can contain a partial value after a failure. Every container
uses one bit of state. The first 64 levels fit in the writer itself.

## Example

The program traverses an array by index, writes a new object and parses the result.

```quxlang
--8<-- "example-programs/reference-programs/json_document/main.qxs"
```

### Output

```text
--8<-- "example-programs/reference-programs/json_document/expected-output.txt"
```
