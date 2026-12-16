# Equality

## Decisions

- In C++, `operator==` compares only operands of the same family, and it compares the range and the value. Two values with the same bits and different ranges are not equal.
- A static and a dynamic type of the same family compare equal when the ranges and values are equal: `Array<T, R>` with `Vector<T>` (which includes the Bit and Logic containers), `Unsigned<R>` with `DynUnsigned`, `Signed<R>` with `DynSigned`, `Ufixed<R>` with `DynUfixed`, `Sfixed<R>` with `DynSfixed`. Code cannot convert a dynamic value to a static type without knowing the range first, so this compare is necessary.
- There is no equality between families (for example `Unsigned` with `Signed`, `Unsigned` with `BitVector`, `Logic` with `Bit`). Convert explicitly, with a by-value constructor or `as()`.
- Static types with different static ranges do not compare. The fixed-point operators reject them with `static_assert`.
- In Python, `BitArray` compares only with `BitArray`, with the C++ semantics (range and value). Other values go through the constructor first: `BitArray("0101")`, `BitArray([0, 1, 0, 1])`.
- `Logic`, `Bit`, `LogicArray`, and `Range` keep the cocotb semantics in Python, because they are cocotb types. `LogicArray` compares values only and also compares with `int`, `str`, `list`, and `tuple`.
- `Unsigned.__eq__` and `Signed.__eq__` return `NotImplemented` for other types, so a compare with an unrelated type gives `False`, not `TypeError`.

Status: the static/dynamic C++ operators (branch `static-dynamic-equality`) and the strict Python `BitArray.__eq__` are not on `dev` yet.

## Reasons

- Strict first: it is easy to allow more compares later and hard to take one back.
- C++ hashed containers do not depend on cross-type `operator==`. A container uses only its `Hash` and `KeyEqual` parameters, which by default call `T == T`. So a cross-type operator is a semantic question, not a container question. A loosened same-type `==` needs a matching `std::hash<T>`.
- Eigen takes the same position: `==` works across storage forms of one scalar type (fixed size, dynamic size, `Map`, `Block`), and a different scalar type is a compile error that asks for `.cast<T>()`.

## Rejected for now

- Equality of the representation (range and bits) across all HDL families. It is a valid equivalence relation, but it makes `Unsigned(15) == Signed(-1)` at the same width true, it requires `Logic == Bit`, and heterogeneous hashed lookup would need hashes that agree across types.
- Comparing a Python `BitArray` with `int`, `str`, `list`, or `tuple`.

## Possible next step: the VHDL family model

VHDL defines `=` only between operands of one type, but a type there includes all its constraints. Predefined array `=` ignores the index ranges and compares elements by position. `numeric_std` and `fixed_pkg` replace `=` for `unsigned`, `signed`, `ufixed`, and `sfixed` with a numeric compare across widths, and add compares with `natural`, `integer`, and `real`. There is no `ufixed = sfixed` and no `unsigned = signed`.

For coconext, that means value equality inside each family: arrays compare elements and ignore the range; the numeric types compare numerically across widths. There would still be no equality between families. The cost: `std::hash` must match the new `==` (no range in the hash; a numeric hash that does not depend on the width), `<=>` must agree with `==`, and the static types need operators across different ranges.

## Open questions

- `BitVector == std::string_view` and similar compares as an optimization. Rule if added: `a == x` must give the same result as `a == T(x)`, so it is only an optimization. Exclude integral arguments: a literal `0` converts to `std::string_view` through `char const*` in C++20.
