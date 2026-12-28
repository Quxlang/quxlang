# Inline arrays and queues

```quxlang
VAR batch std::inline_dynarr#(@T I32, @capacity 4);
batch.push_back(3);
batch.push_back(7);
VAR jobs std::priority_queue#I32;
LOOP ITEM(item) IN(batch) DO {
  jobs.push(item);
}
VAR greatest := jobs.pop();
```

The inline array stores both numbers in the object. The queue orders them by the default three-way comparison, so `greatest` is 7.

All four containers own their elements. The default constructor creates an empty container. `size()` returns the number of live elements as `SZ`, `empty()` tests for zero size and `clear()` destroys the elements. Element destructors must complete without throwing.

## `std::inline_dynarr#(@T T, @capacity N)`

The `SZ` constant `N` determines the initial capacity. `is_inline()` reports which form of storage is active. A union holds either the local slots or a [dynamic array](dynarr.md). The local slots contain live elements only in the first `size()` positions. The first request for capacity above `N` moves the elements into an allocation. The container retains that allocation on `clear()` and on shrinkage.

| Operation | Contract |
| --- | --- |
| `capacity()`, `reserve(count)` | The reported capacity is the number of elements that fit without growth. A reservation ensures space for at least `count` elements and preserves the size. |
| `push_back(value)`, `emplace_back(...)` | Appending at the current capacity grows the storage geometrically. Emplacement forwards constructor arguments and returns a mutable reference to the new element. |
| `pop_back()`, `resize(count)` | Popping requires a nonempty array. Growth by resizing default-constructs elements. Shrinkage destroys a suffix. |
| `insert(@index i, @value value)` | The position may range from zero through the current size. The insertion appends the staged value and exchanges it with predecessors to reach `i`. |
| `erase(@index i)` | The index must name an element. The successors shift left by exchanges. |
| `front()`, `back()`, `array[i]` | Access requires a live element and preserves the access qualification of the array. |
| `array[&i]`, `BEGIN()`, `END()` | The pointers cover the contiguous range and its end. An empty array produces null pointers. |

The first allocation and subsequent growth follow the [dynamic array reservation policy](dynarr.md#reserve). A sequence of single-element increases through `reserve`, `resize` or appending takes amortized constant time per increase. Indexing and end access take constant time. Insertion and erasure require work proportional to the affected suffix, plus any relocation. Relocation invalidates all references and pointers. Exchange and shifting change the values at affected positions.

Copy construction creates independent elements. A move transfers heap storage in constant time or moves the inline elements individually. A successful move leaves the source empty. A failed relocation destroys the constructed destination prefix. The source elements retain their lifetimes and can have moved-from values. A throwing exchange can leave the sequence partially reordered.

## `std::ring_buffer#T`

```quxlang
VAR pending std::ring_buffer#I32 :(@capacity 2);
pending.push_back(10);
pending.push_back(20);
pending.pop_front();
VAR accepted := pending.try_push_back(30);
```

The ring stores a bounded sequence in one allocation. The logical order in this example is 20, 30. The default capacity is zero. `capacity()` reports the bound and `full()` compares the current size to that bound. A zero-capacity buffer is both empty and full.

The constructor sets the requested bound. `reserve(count)` grows the capacity geometrically to at least `count` when the current bound is insufficient. A reallocation relocates live elements in logical order, takes linear time and invalidates references. A move transfers the allocation. No end operation reallocates the buffer. `try_push_front(value)` and `try_push_back(value)` return false on a full buffer. A full buffer leaves an argument of type `T` unconsumed. A conversion to `T` can occur before the call.

## `std::deque#T`

The deque stores elements in separately allocated blocks. A ring of block owners grows geometrically. Reference stability across insertion at either end follows from keeping elements at their original block addresses. `std::deque#(@T T, @block_size N)` specifies a positive number of elements per block. The default on native targets fits at most 512 bytes of elements per block, with at least one slot.

Growth at either end takes amortized constant time. Reallocating the ring moves block owners and leaves the elements in place. Removing the last element in a block releases the block. A failed element construction releases any block allocated for that element and preserves the sequence. Copies own independent blocks. A move transfers the block owners.

### Operations at both ends

The ring and deque share these operations.

| Operation | Contract |
| --- | --- |
| `push_front(value)`, `push_back(value)` | The container copies or moves one element. The ring requires an available slot. |
| `emplace_front(...)`, `emplace_back(...)` | The container constructs an element from the supplied arguments and returns a mutable reference. The ring requires an available slot. |
| `pop_front()`, `pop_back()` | The operation destroys one element of a nonempty sequence. |
| `front()`, `back()`, `sequence[i]` | The result refers to the selected live element. Index zero denotes the front. |
| `BEGIN()`, `END()` | Random-access iterators traverse logical positions. A change to the front invalidates logical positions. |

Indexing and removal take constant time. A failed insertion publishes no new position. In an operation that relocates existing elements, a throwing move can leave source values in moved-from states. Destruction invalidates references to the destroyed elements. A move or exchange invalidates iterators to the affected owners.

## `std::priority_queue#T`

The default queue selects the greatest value by `std::compare_three_way`. The form `std::priority_queue#(@T T, @compare C)` uses a comparison object of type `C`. The comparison accepts `@left` and `@right` and returns `ORDER`. It must define a consistent ordering. Equivalent elements have unspecified removal order.

| Operation | Contract |
| --- | --- |
| `(@compare order)` | The queue stores the supplied comparison. |
| `(@values array, @compare order)` | The constructor takes a `std::dynarr#T` by value and builds a heap in linear time. The comparison defaults to `C()`. |
| `reserve(count)` | The queue reserves space for at least the requested number of elements. |
| `top()` | The result refers to the greatest element of a nonempty queue. The reference is read-only and requires an unmodified queue. |
| `push(value)` | The queue takes one element by value and restores the heap. |
| `pop()` | The queue removes the greatest element and returns it by move. The queue must be nonempty. |

The queue calls the [heap algorithms](algorithms-ordering.md). Reading the top takes constant time. Pushing and popping use logarithmically many comparisons and exchanges. Growing the array also moves the existing elements. An allocation failure before any move preserves the queue. A failed relocation or heap operation triggers a rebuild. If the rebuild also fails, the queue clears its elements and propagates the original exception. A throwing move of the result from `pop()` removes the selected element.

Range, capacity and nonempty preconditions use `ASSERT`. A violation with checking disabled gives undefined behavior.
