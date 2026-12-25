# `std::semaphore`

Module `std` · source file `synchronization.qxs`

`std::semaphore` is a process-local counting semaphore. The object holds a
count of permits. `acquire` waits for a complete group of permits, `try_acquire` tests whether a complete group is available, and
`release` adds one or more permits. The type is composed of a
[`std::ordering_mutex`](mutexes.md#stdordering_mutex), a
[`std::condition_variable`](condition-variable.md), and two `SZ` counts for permits and waiting group requests. The properties shared with the other primitives of the source file are
described in [Synchronization primitives](synchronization.md).

## Declaration

```quxlang
::semaphore STRUCT ROOTED
```

`ROOTED` removes copy and move construction, so a semaphore remains at its
construction address. The permit count has no upper bound other than the range
of `SZ`.

## Member summary

| Member | Description |
| --- | --- |
| [`CONSTRUCTOR`](#constructor) | Creates a semaphore with an initial number of permits. |
| [`acquire`](#acquire) | Waits for all requested permits and consumes them. |
| [`try_acquire`](#try_acquire) | Consumes a complete group of available permits. |
| [`release`](#release) | Adds permits and wakes blocked acquirers. |

## Member functions

### `CONSTRUCTOR`

```quxlang
.CONSTRUCTOR FUNCTION(@initial_count SZ DEFAULT(0))
```

Creates a semaphore that contains `initial_count` permits.

**Parameters**

- `initial_count` — the initial number of permits. The default is zero.

**Checked failures**: The constructors of the `ordering_mutex` and
`condition_variable` members run first and have the failures specified for
those types.

### `acquire`

```quxlang
.acquire FUNCTION(@count SZ DEFAULT(1))
```

The function waits until at least `count` permits are available, then consumes the complete group under the mutex. A blocked request reserves no permits. The wait predicate is rechecked after each wake. The count must be positive. Waiters have no guaranteed acquisition order.

### `try_acquire`

```quxlang
.try_acquire FUNCTION(@count SZ DEFAULT(1)): BOOL
```

The function locks the internal mutex, consumes `count` permits if they are available and returns `TRUE` on success. If fewer permits are available, it returns `FALSE` and leaves the count unchanged. It can block while another thread holds the internal mutex. The count must be positive.

### `release`

```quxlang
.release FUNCTION(@count SZ DEFAULT(1))
```

The function adds `count` permits while holding the internal mutex. A single permit wakes one waiter when every waiting request needs one permit. Otherwise all waiters recheck availability.

**Parameters**

- `count` — the number of permits to add. The default is one.

**Checked failures**

- `ASSERT(count != 0, "Semaphore release count must be nonzero.")`
- `ASSERT(.count <= ((0 AS SZ) #!!) - count, "Semaphore count overflow.")`,
  which fails when the sum of the current permit count and `count` exceeds the
  maximum value of `SZ`.

The assertions are evaluated only when the `ASSERT_ENABLED` policy is enabled
(see [Failure Statements](../../reference/diagnostics-and-failure.md)). When the
policy is disabled, both conditions are preconditions.

## Target restrictions

The type declares no target-conditional code of its own. Its member functions
are implemented on the targets on which both `std::ordering_mutex` and
`std::condition_variable` are implemented: `OS_IS_LINUX && ENVIRONMENT_IS_STATIC`,
`ENVIRONMENT_IS_GLIBC`, `OS_IS_BSD`, `OS_IS_WINDOWS`, and `OS_IS_MACOS`, subject to the
architecture restrictions of the native `ordering_mutex` bindings. On every
other target, including JVM targets, construction reaches
[`UNIMPLEMENTED`](../../reference/diagnostics-and-failure.md#unimplemented)
in the constructors of the members. The complete table is in
[Synchronization primitives](synchronization.md#target-restrictions).

## Example

A worker thread blocks in `acquire` until the main thread releases a permit.
The main thread writes the published value before the release and joins the
worker before it prints the result. The program then releases two permits and
consumes them with `try_acquire`.

```quxlang
--8<-- "example-programs/reference-programs/semaphore_permits/main.qxs"
```

Output:

```text
--8<-- "example-programs/reference-programs/semaphore_permits/expected-output.txt"
```

## See also

- [Synchronization primitives](synchronization.md)
- [`std::thin_mutex`, `std::ordering_mutex`, and `std::unfair_mutex`](mutexes.md)
- [`std::condition_variable`](condition-variable.md)
- [`std::thread`](thread.md)
