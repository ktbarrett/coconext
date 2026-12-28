# Numeric semantics

The integer and fixed-point types follow VHDL `numeric_std` and `fixed_pkg`, not SystemVerilog.

## Decisions

- Arithmetic grows the result width, so no bits are lost. For `Unsigned`:
  - `a + b` and `a - b`: `max(A, B) + 1` bits.
  - `a * b`: `A + B` bits.
  - `a / b`: the dividend width plus one bit.
  - `Signed` and the fixed-point types follow the same idea, as in `fixed_pkg`.
- There is no wrap on assignment. To store a wider value in a narrower type, call `resize()` with an `overflow_mode` (`wrap`, `saturate`) and a `round_mode` (`truncate`, `round`, `round_to_even`, `round_to_zero`, `round_to_pos`). The defaults follow VHDL: the integer types wrap and truncate (as `numeric_std` `RESIZE`), and the fixed-point types saturate and round to even (as `fixed_pkg`). Compound assignments (`+=`, ...) keep the width of the left operand.
- Mixed kinds do not compile: `Signed + Unsigned` is an error. Convert one operand first. The binary arithmetic operators take no native integers; the compound assignments (`+=`, ...) and the shift amounts do.
- Division or modulo by zero throws `std::domain_error`.
- Storage is sized by the width in the type. It never grows at run time.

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
- Native integer operands in binary arithmetic (`DynSfixed + int`). A native integer has no range, so the range of the result would come from the width of the C++ integer type, which the caller cannot see or choose.
