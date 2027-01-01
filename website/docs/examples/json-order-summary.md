# JSON order summary

The program parses a JSON order document, sums the item quantities and line totals, handles a
missing optional key, and serializes a compact summary object. The program demonstrates
[`json::document`](../standard-modules/json/index.md#jsondocument),
[`json::writer`](../standard-modules/json/index.md#jsonwriter),
[`io::byte_writer`](../standard-modules/io/byte-streams.md#iobyte_writer), and typed
[exception handling](../overview/exceptions.md).

```quxlang
--8<-- "example-programs/programs/json_order_summary/main.qxs"
```

The program prints the following output.

```text
--8<-- "example-programs/programs/json_order_summary/expected-output.txt"
```

## Explanation

`json::document` parses the input byte range into an indexed tree rooted at index zero.
`member(@object 0, @name "items")` locates the array entry. Each child subtree starts at `entry`,
and `document.after(entry)` advances past the current object in constant time until the loop
reaches `document.after(items)`.

Inside the loop, `document.string(...)` returns an
[`io::buffer_const_ref`](../standard-modules/io/buffer-ref.md) backed by the document, and
`document.integer(...)` converts each decimal token to `I64` using checked arithmetic. Checked
operators `+?` and `*?` accumulate `total_units` and `subtotal` without silent overflow.

Looking up the absent `"coupon"` member throws `json::error::missing_key`. The
[`CATCH` clause](../reference/exceptions.md#typed-matching) inspects that value and reports the
absence without terminating the program.

`json::writer` writes compact UTF-8 JSON into `encoded`, an `io::byte_writer`. Each
`member#("...")` call validates and escapes the key at compile time before appending the key and
value. `finish()` verifies that one complete value was written, and
[`std::string_view`](../standard-modules/std/views.md) exposes the resulting bytes for printing.
