# Numeric semantics

The integer and fixed-point types follow VHDL `numeric_std` and `fixed_pkg`, not SystemVerilog.

## Decisions

- Arithmetic grows the result width, so no bits are lost. For `Unsigned`:
  - `a + b` and `a - b`: `max(A, B) + 1` bits.
  - `a * b`: `A + B` bits.
  - `a / b`: the dividend width plus one bit.
  - `Signed` and the fixed-point types follow the same idea, as in `fixed_pkg`.
- There is no wrap on assignment. To store a wider value in a narrower type, call `resize()` with an `overflow_mode` (`wrap`, `saturate`) and a `round_mode` (`truncate`, `round`, `round_to_even`, `round_to_zero`, `round_to_pos`). The defaults follow VHDL: the integer types wrap and truncate (as `numeric_std` `RESIZE`), and the fixed-point types saturate and round to even (as `fixed_pkg`). Compound assignments (`+=`, ...) keep the width of the left operand.
- `Unsigned` with `Signed` arithmetic gives `Signed`. The result has the minimum width that holds every result. For `u` an `Unsigned<A>` and `s` a `Signed<B>`:
  - `u + s`, `s + u`, `u - s`, `s - u`: `max(A + 1, B) + 1` bits.
  - `u * s`, `s * u`: `A + B` bits.
  - `u / s`: `A + 1` bits. `s / u`: `B` bits.
  - `u % s`: `B` bits. `s % u`: `A + 1` bits.
- `Ufixed` with `Sfixed` arithmetic gives `Sfixed`. The unsigned operand gets one more integer bit (unary `+`), and then the `Sfixed` rule applies.
- The binary arithmetic operators take no native integers; the compound assignments (`+=`, ...) and the shift amounts do.
- The dynamic compound assignments compute in place at the width of the left operand. `+=` and `-=` do not allocate, and `*=`, `/=`, and `%=` do not allocate up to 64 bits. A binary operator makes the grown value first, so `(a + b).resize(64)` allocates for 64-bit operands; the compound form is the one to use where that matters.
- Division or modulo by zero throws `std::domain_error`.
- Storage is sized by the width in the type. It never grows at run time.

Reason for mixed signs: each unsigned value fits in a signed type with one more bit, so the operation loses nothing. The explicit conversion gives a result that is as wide or wider, so an error would only add text to user code.

## TO ranges

A TO range is legal (RTL allows it), but it has no numeric value. Numeric operations on a TO value fail: arithmetic, ordering, shifts, `resize()`, native conversion, decimal format, and construction from a numeric value. Static types fail with `static_assert` in the body, not with a `requires` clause, so the error has a message. Dynamic types throw `std::invalid_argument`.

These stay legal on a TO value: bitwise operators, `==`, hashing, binary format, bit access, `as()`, and `operator bool` ("any bit set"). `operator bool` must not throw, because hashed collections use it.

## Null ranges

A zero-width value (a VHDL null range) has no value, not even 0.

- Allowed: `+`, `-`, `*`, bitwise operators, `==` (true), popcount and the bit counts (0), iteration (empty), string formats (`""`).
- Compile errors (`static_assert(W > 0)`): construction from a native integer, shifts, division, ordering, native conversion, bit access.

Reason: `numeric_std` gives questionable results here (`TO_INTEGER` of a null vector is 0). coconext rejects the operation instead.

## Rejected

- SystemVerilog-style wrap to the context width on assignment. It loses bits silently at each assignment.
- Unbounded integers that grow as needed. Storage of intermediate values would be unpredictable; with the width in the type, the storage of each value is known.
- `Unsigned` with `Signed` as a compile error.
- `Unsigned` with `Signed` multiply and divide by the rule of the explicit conversion (`Signed<A + 1>(u) op s`). The result has one more bit than any value needs. For example, `Unsigned<32> * Signed<32>` would have 65 bits and leave the 64-bit storage.
- A wider inline buffer in `DynInt` (two words, or one 128-bit scalar), so that the results of 64-bit operands do not allocate. Two words beside the 64-bit scalar is a third storage form with its own code paths. One 128-bit scalar raises the alignment and the size of each value, and MSVC has no 128-bit integer.
- Lazy binary operators, so that `(a + b).resize(n)` computes at `n` bits. `auto x = a + b` would then be an expression that holds references to its operands.
- Native integer operands in binary arithmetic (`DynSfixed + int`). A native integer has no range, so the range of the result would come from the width of the C++ integer type, which the caller cannot see or choose.
