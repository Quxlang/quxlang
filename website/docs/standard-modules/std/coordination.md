# Latches, barriers and reader-writer mutexes

The three `ROOTED` types in `coordination.qxs` coordinate native threads within a process. Their addresses must stay valid until all operations, including wakeups, have returned. The [synchronization target restrictions](synchronization.md#target-restrictions) apply.

## `std::latch`

The constructor takes a nonnegative `@count I32`. The latch opens permanently when its count reaches zero. A zero initial count creates an open latch.

| Operation | Effect |
| --- | --- |
| `count_down(@count n)` | The operation subtracts `n` and wakes all waiters if the result is zero. |
| `try_wait()` | The result is `TRUE` if the caller observes zero. |
| `wait()` | The caller waits for zero. |
| `arrive_and_wait(@count n)` | The caller decrements the count and waits for zero. |

Each decrement defaults to one and must lie between one and the outstanding count. Successful waits observe writes sequenced before the contributing decrements. The latch uses one atomic counter and the runtime's address-based wait operations.

## `std::barrier`

The constructor takes a positive `@count SZ`. Each phase starts with the expected number of arrivals. The last arrival completes the phase, starts the next phase and wakes all waiting participants.

```quxlang
VAR group std::barrier :(@count 2);
VAR phase := group.arrive();
group.arrive_and_drop();
group.wait(@phase phase);
group.arrive_and_wait();
```

`arrive(@count n)` records `n` arrivals and returns the current `U64` phase identifier. The default is one. The count must be positive and fit within the outstanding arrivals. `wait(@phase phase)` accepts an identifier from this barrier and waits for completion of that phase. A completed phase permits immediate return. An identifier expires when the phase counter wraps to its value.

`arrive_and_wait()` combines one arrival and a wait. `arrive_and_drop()` contributes one arrival to the current phase and reduces the expected count by one for each subsequent phase. After the expected count reaches zero, the barrier accepts no further arrivals. The barrier protects phase transitions with a mutex and a condition variable.

## `std::reader_writer_mutex`

The default constructor creates an unlocked mutex. `lock()` acquires exclusive ownership and `lock_shared()` acquires shared ownership. Multiple readers can hold shared ownership concurrently. An exclusive owner excludes all other owners. A waiting writer prevents new readers from acquiring the mutex.

`try_lock()` and `try_lock_shared()` attempt acquisition without waiting. They return `TRUE` on success and can fail when the internal mutex is busy. `unlock()` releases exclusive ownership and `unlock_shared()` releases one shared acquisition. Every acquisition requires a thread that does not already own the mutex. Only the acquiring thread may release its ownership.
