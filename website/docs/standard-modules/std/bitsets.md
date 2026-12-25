# Bitsets

`std::bitset#N` stores `N` bits in an array of 64-bit words within the object. `std::dynamic_bitset` stores words in a [dynamic array](dynarr.md). The two types share the same bit operations. Index zero denotes the low bit of the first word.

```quxlang
VAR active std::bitset#(130);
active.set(2);
active.set(65);
VAR next := active.find_next(2);
TEST_ASSERT(next.value() == 65);

VAR mask std::dynamic_bitset :(@size 10, @value TRUE);
mask.resize(@ARG 70, @value FALSE);
TEST_ASSERT(mask.count() == 10);
```

## Size and storage

The default constructor clears every bit of the fixed sequence and constructs an empty dynamic sequence. The dynamic constructor accepts `@size SZ` and an optional `@value BOOL`, which defaults to `FALSE`. Copying either type produces independent storage.

`size()` returns the number of bits as `SZ`. `empty()` tests whether that number is zero. The dynamic sequence also provides `resize(@ARG length, @value value)`, `push_back(value)` and `pop_back()`. Shrinking discards removed bits. Growing initializes each new bit to `value`, which defaults to `FALSE` for `resize`. Removal requires a nonempty sequence.

## Operations

| Operation | Result or effect |
| --- | --- |
| `test(i)`, `bits[i]` | The result is the Boolean value of bit `i`. Indexed assignment replaces that bit. |
| `set(i)`, `reset(i)`, `flip(i)` | The operation sets, clears or complements bit `i`. |
| `set()`, `reset()`, `flip()` | The operation applies to every bit. |
| `count()` | The result is the number of set bits as `SZ`. |
| `any()`, `none()`, `all()` | The predicates test whether at least one, zero or every bit is set. On an empty sequence, `none()` and `all()` return `TRUE`. |
| `find_first()`, `find_next(i)` | The result is the first set index, or the first set index strictly after `i`, as `std::optional#SZ`. An empty optional indicates exhaustion. |
| `==` | Equality requires equal lengths and equal bits at each index. |
| `#&&`, `#\|\|`, `#^^`, `#!!` | The operators compute intersection, union, symmetric difference and complement. The binary operators also support compound assignment. |

Indexed operations require an index below `size()`. Binary bitwise operations require equal lengths. Single-bit access takes constant time. Operations on the entire sequence visit at most a linear number of words. The unused bits of the final word have no effect on results.
