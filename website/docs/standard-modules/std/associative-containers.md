# Flat containers and hash sets

```quxlang
VAR labels std::flat_map#[I32:std::string];
labels.insert(@key 8, @value "eight");
labels[2] := "two";
VAR first := labels.BEGIN();
VAR smallest := first->.key();
```

The flat map stores the two entries contiguously in ascending key order. The first key is 2. The flat set stores one key per element in the same order. The hash set uses the [hash-radix table](hadix-map.md) for equality lookup.

## Key lookup

The flat containers, [ordered map](map.md), [ordered set](set.md), [hash-radix map](hadix-map.md) and hash set accept a single [bare argument](../../reference/call-arguments.md#the-single-bare-arg-form) in `contains(key)`, `find(key)` and `erase(key)`. The maps also provide `at(key)`. The flat containers provide `lower_bound(key)`. A map insertion takes both `@key` and `@value`.

## Flat storage

`std::flat_set#T` and `std::flat_map#[K:V]` each contain one dynamic array. The map stores key and value together. All public references to stored keys are constant. The key's three-way comparison must define a total ordering. `ORDER::EQUAL` identifies duplicate keys.

The default constructor creates an empty container. `size()` and `capacity()` return element counts of type `SZ`. `empty()` tests for zero elements. `reserve(n)` requests capacity for at least `n` elements. `clear()` destroys all elements and retains the allocation.

| Operation | Contract |
| --- | --- |
| `contains(key)` | The result indicates whether the key exists. |
| `find(key)` | The result identifies the matching element or equals `END()`. |
| `lower_bound(key)` | The result identifies the first key greater than or equal to the argument or equals `END()`. |
| `erase(key)` | The function removes one matching element and returns true on removal. |
| `BEGIN()`, `END()` | The iterators cover the sorted half-open sequence. |

Search uses logarithmically many comparisons. Insertion and erasure move the affected suffix in linear time. A capacity increase invalidates all iterators and references. Without growth, a shift invalidates positions at and after the modification. A comparison failure during lookup leaves the sequence intact. A failed allocation before relocation preserves all entries. A failure while relocating keys can clear the container to preserve the ordering invariant.

### `std::flat_set#T`

`insert(value)` returns true on insertion. A duplicate leaves the stored element and an exact-type argument unchanged. Iterators expose `CONST& T`.

### `std::flat_map#[K:V]`

`insert(@key key, @value value)` returns true on insertion and leaves an existing entry intact. `insert_or_assign(@key key, @value value)` assigns an existing value and returns false in that case. The overloads for exact-type arguments defer moving the key until insertion. The overloads accepting conversions take parameters by value.

`at(key)` returns a reference to the mapped value, with the access qualification of the map. A missing key raises `std::container_error::missing_key`. A mutable subscript default-constructs a missing mapped value and returns a mutable reference.

The iterator's item reference provides `key()` and `value()`. `items()` refers to the map. An `INDEX` and `VALUE` loop binds the key and mapped value separately. The mapped value is mutable only for a mutable map.

## `std::unordered_set#T`

```quxlang
VAR seen std::unordered_set#std::string;
VAR first := seen.insert("entry");
VAR repeated := seen.insert("entry");
```

The first insertion succeeds and the second returns false. The default type uses [`std::default_hasher`](default-hasher.md). `std::unordered_set#(@T T, @hasher_type H)` selects a hash policy. The constructor accepts `@hasher` or default-constructs the policy. Equal keys must produce equal hashes.

`size()`, `empty()`, `bucket_count()` and `clear()` expose the corresponding hash table operations. `contains(key)` tests membership, `find(key)` returns the matching iterator or `END()`, and `erase(key)` reports whether it removed a key. `BEGIN()` and `END()` delimit forward traversal of constant keys. The traversal order depends on the table. An insertion can change that order and invalidate iterators. References to surviving records stay valid across bucket growth. Erasure invalidates references to the erased record. Hash collisions use the key's comparison to distinguish entries.

`erase(@ARG key, @shrink FALSE)` suppresses the optional bucket join. The [hash-radix map erasure contract](hadix-map.md#erase) specifies the effect of a failed join or comparison.

The hash set has the lookup, growth and ownership costs of a hash-radix map with an empty mapped type.
