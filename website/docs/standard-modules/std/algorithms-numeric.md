# Numeric algorithms

Module `std` provides left-to-right numeric algorithms in iterator and range forms. The [algorithm argument conventions](algorithms.md#argument-passing-conventions) apply. All five algorithms use `AUTOASYNC`.

## Prefix and difference operations

The iterator forms accept `@first`, `@last` and `@output`. The range forms replace `@first` and `@last` with an lvalue `@range`. Each result contains the final input and output iterators in `.in` and `.out`. Empty ranges perform no writes.

| Algorithm | Operation |
| --- | --- |
| `partial_sum` | The first output equals the first input. Each subsequent output adds the next input to the preceding sum. |
| `adjacent_difference` | The first output equals the first input. Each subsequent output subtracts the preceding input from the current input. |
| `inclusive_scan` | The algorithm updates the accumulator and then writes its value for each element. |
| `exclusive_scan` | The algorithm writes the previous accumulator value for each element and retains the updated accumulator for the next element. |

Each scan takes `@initial` and `@operation`. The type of `initial` determines the accumulator type. The operation receives `@accumulator` and `@value` and returns the next accumulator. The exclusive scan computes the next value before overwriting the input position. All four algorithms permit the output to start at the input position. A write must preserve every unread element.

```quxlang
VAR data [3]I32;
data[0] := 2;
data[1] := 3;
data[2] := 4;
std::partial_sum(@range data, @output data[&0]);
TEST_ASSERT(data[2] == 9);
std::adjacent_difference(@range data, @output data[&0]);
TEST_ASSERT(data[2] == 4);
```

## `inner_product`

The iterator form takes `@first1`, `@last1`, `@first2`, `@last2` and `@initial`. The range form takes `@range1`, `@range2` and `@initial`. The algorithm adds the product of each corresponding pair to the accumulator, stopping at the end of the shorter sequence. It returns the accumulator in the type of `initial`. Either empty sequence gives `initial`.

Each algorithm uses constant auxiliary space and a linear number of operations in the number of processed elements. An exception propagates after the preceding output writes.
