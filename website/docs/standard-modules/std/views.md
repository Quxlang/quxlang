# String views and spans

A view stores a pointer and an element count. Copying a view copies these two values. The source owns the storage. Each operation requires the referenced elements to be alive at their original addresses. Destruction, reallocation or replacement of the source storage invalidates a view. A string mutation can invalidate all views of that string.

```quxlang
VAR line std::string := " name = value ";
VAR fields := line.view().split("=");
LOOP ITEM(field) IN(fields) DO {
  VAR token := field.trim();
  io::println(token);
}
```

The loop prints `name` and `value` on separate lines. Each token refers to bytes in `line`. Splitting, iterating, trimming, searching and taking substrings allocate no storage.

## `std::string_view`

The default constructor produces an empty view. A string literal and a `const` reference to [`std::string`](string.md) convert to a view. The constructor `(@data CONST=>>BYTE, @size SZ)` accepts exactly `size` live bytes. Zero bytes are ordinary data. The range requires no terminator. The member `string.view()` gives a view of all bytes.

| Expression | Result and conditions |
| --- | --- |
| `view.data()`, `view.BEGIN()` | The functions return the starting `CONST=>>BYTE` pointer. An empty view may have a null pointer. |
| `view.END()` | The function returns the pointer one position past the last byte, equal to `BEGIN()` for an empty view. |
| `view.size()`, `view.empty()` | The size has type `SZ`. The predicate reports whether the size is zero. |
| `view[i]` | The expression reads one `BYTE` at `i < view.size()`. |
| `view.substring(@offset i, @size n)` | The result includes `n` bytes starting at `i`. Both endpoints must lie in the closed interval from zero through `size()`. Omitting `@size` selects the entire suffix. |
| `view.find(pattern)` | The function returns a `std::optional#SZ` containing the first matching byte index or an empty optional. `find(@ARG pattern, @offset i)` starts at `i`. An empty pattern matches every position through the end. |
| `view.starts_with(prefix)`, `view.ends_with(suffix)`, `view.contains(pattern)` | Each function compares complete byte sequences and returns `BOOL`. |
| `view.trim()` | The result excludes leading and trailing ASCII space and bytes 9 through 13. |
| `view.split(separator)` | A nonempty separator creates a `std::split_view` range. Matches proceed from left to right without overlap. Leading, trailing and adjacent matches preserve empty fields. Empty input produces one empty field. |

A `std::split_view` stores views of the input and separator. Both sequences must outlive iteration. `BEGIN()` locates the first field. Each increment locates the next field. Dereferencing an iterator returns a `std::string_view` by value. Copies of an iterator advance independently. `fields.to_dynarr()` collects all fields in an owning `std::dynarr#std::string_view`. The field bytes continue to refer to the source.

Equality compares every byte. Ordering compares unsigned byte values lexicographically. A proper prefix sorts first. Prefix and suffix comparisons take time proportional to the shorter length. A search scans for a single byte directly. Longer patterns use the [Two-Way algorithm](https://igm.univ-mlv.fr/~mac/Articles-PDF/CP-1991-jacm.pdf) with linear worst-case time in the combined length of the text and pattern and constant auxiliary space. Iterating the complete split range also takes linear time. Trimming scans the two edges of the view. All other accessors take constant time.

The constructor `std::string(@view view)` copies the complete range. `string.append(view)` appends all its bytes, including when they refer to part of the destination. [Formatting](format.md) accepts a view directly.

## `std::span#T` and `std::const_span#T`

```quxlang
VAR values std::dynarr#I32;
values.push_back(8);
values.push_back(9);
VAR writable std::span#I32 :(@array values);
VAR readable std::const_span#I32 := writable;
writable[1] := 10;
```

A span permits mutation through its element references. A `const_span` permits only reads. A span converts to a `const_span` over the same elements. The default constructor produces an empty range. `(@array values)` refers to all elements of a built-in array or the live prefix of a [dynamic array](dynarr.md) or [inline dynamic array](sequence-containers.md). A custom contiguous array must provide an array pointer through `values[&0]` and a live element count through `values.size()` or `values.SIZE()`. The constructor `(@data pointer, @size count)` accepts a `MUT=>>T` or `CONST=>>T` pointer according to the view type.

`size()`, `empty()`, `data()`, `BEGIN()` and `END()` have the same semantics as the string view operations with units of `T`. `span[i]` returns a reference to a live element. `span[&i]` returns a pointer and permits `i == size()`. The pointer at the end cannot be dereferenced. `subspan(@offset i, @size n)` selects a subrange with the same access qualification. Omitting `@size` selects the entire suffix. Both endpoints must lie within the original range or at its end. All operations take constant time.

The index, range and nonempty separator requirements use `ASSERT`. Violating a precondition with assertions disabled gives undefined behavior.
