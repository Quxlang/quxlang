# URI resolution and query decoding

The program resolves a relative URI reference against a base URI, inspects its parsed components,
decodes percent-encoded path and form query parameters, and encodes a form value. The program
demonstrates [`uri::resolve`](../standard-modules/uri/index.md#resolution),
[`uri::parse`](../standard-modules/uri/index.md#components), and
[percent encoding and query iteration](../standard-modules/uri/index.md#percent-encoding-and-queries).

```quxlang
--8<-- "example-programs/programs/uri_query_resolution/main.qxs"
```

The program prints the following output.

```text
--8<-- "example-programs/programs/uri_query_resolution/expected-output.txt"
```

## Explanation

`uri::resolve` applies RFC 3986 relative resolution and dot-segment removal, turning `../api/...`
against `/v1/guides/intro` into `/v1/api/items%20list`. `uri::parse` splits the resolved string
into non-owning views without allocating storage; `authority`, `query`, and `fragment` are
[`std::optional`](../standard-modules/std/optional.md) values.

`uri::percent_decode(parsed.path)` decodes `%20` to a space while preserving the path structure.
`uri::query_reader` iterates the `&`-separated pairs in `parsed.query.value()`. Decoding each
field value after splitting, with `@form TRUE`, turns `+` into a space (`status open`) while
decoding `%2B` to a literal plus sign (`c++`).

Finally, `uri::percent_encode` with `uri::component::form` encodes spaces as `+` and reserved
bytes such as `&` as uppercase hexadecimal escapes (`%26`).
