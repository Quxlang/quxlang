# Module `random`

The `random` module supplies deterministic pseudorandom sequences for simulations, randomized algorithms and reproducible tests. Each engine owns its state and requires an explicit seed. Security-sensitive code requires [`crypto::secure_random`](../crypto/index.md).

```quxlang
IMPORT random;

VAR engine random::xoshiro256 :(@seed 42);
VAR die := random::uniform_integer#I32(@engine engine, @minimum 1, @maximum 6);
VAR normal random::normal_distribution :(@mean 5.0, @standard_deviation 2.0);
VAR value := normal.next(@engine engine);
```

## Engines

`random::splitmix64(@seed value)` stores one `U64` and implements [SplitMix64](https://prng.di.unimi.it/splitmix.c). `random::xoshiro256(@seed value)` implements [xoshiro256** 1.0](https://prng.di.unimi.it/xoshiro256starstar.c). Its four words are the first four successive outputs of SplitMix64 with the specified seed. The entire `U64` seed range is valid. The `next()` member advances the engine and returns one `U64`. Copying the engine duplicates its position. The `jump()` member of `xoshiro256` advances the state by 2¹²⁸ steps.

Each algorithm takes `@engine` by mutable reference. A user-defined engine supplies `next()` with a uniform `U64` result. Shared access to a mutable engine requires external synchronization. `fill_bytes(@engine engine, @output span)` writes words into a `std::span#BYTE`, starting at the low byte and discarding any unused high bytes of the final word.

## Distributions

| Operation | Distribution and preconditions |
| --- | --- |
| `below(@engine e, @limit n)` | The result is a uniform `U64` from zero through `n - 1`. The limit must be positive. |
| `uniform_integer#T(@engine e, @minimum a, @maximum b)` | The endpoints are inclusive and require `a <= b`. The integral type `T` can have up to 64 bits. |
| `unit_real(@engine e)` | The result is an `F64` multiple of 2⁻⁵³ in the interval [0, 1). |
| `uniform_real(@engine e, @minimum a, @maximum b)` | The result is an `F64` in [a, b). The finite bounds must satisfy `a < b`. |
| `bernoulli(@engine e, @probability p)` | The result tests whether a unit variate is less than `p`. The probability must lie in [0, 1]. |
| `exponential(@engine e, @rate r)` | The rate must be finite and positive. The default rate is one. |
| `normal_distribution(@mean m, @standard_deviation s)` | Both parameters must be finite and the standard deviation must be positive. The defaults are zero and one respectively. |

The integer distributions use [multiplication and rejection](https://arxiv.org/abs/1805.10941) to avoid modulo bias. The real distributions use finite-precision arithmetic. `normal_distribution.next(@engine e)` uses the polar method and caches the second variate of each pair. The `reset()` member discards that variate. Replaying a calculation requires the state of the distribution as well as the engine.

## Range algorithms

`shuffle(@engine e, @range r)` permutes a mutable random-access range in place by exchanging each final position with a uniformly selected remaining position. `sample(@engine e, @range r, @count n, @output it)` selects up to `n` elements without replacement from a range whose end supports subtraction from its beginning. It preserves input order and returns the output iterator after the last write. If the input contains fewer than `n` elements, the algorithm copies every element. Output must have space for the selected values and preserve unread input.

Both operations use constant auxiliary space, an expected linear number of draws and `AUTOASYNC` execution. A throwing exchange or write can leave a partially permuted range or a prefix of the output.

## Reproducible sampling

The selected records retain their input order. The engine seed makes the selection reproducible.

```quxlang
--8<-- "example-programs/reference-programs/sample_positions/main.qxs"
```

```text
--8<-- "example-programs/reference-programs/sample_positions/expected-output.txt"
```
