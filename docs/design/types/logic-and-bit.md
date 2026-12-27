# Logic and Bit

## Decisions

- `Logic` (nine values: `0 1 X Z U W L H -`) and `Bit` (`0 1`) are safe enums: a class around a nested `enum class value_type`, with `using enum value_type`.
- The enumerators (`Bit::_1`, `Logic::X`) exist so that code can map the values to 0-based integers for table lookup and `switch`. They are not user constants. User constants are the literals and constructors: `'1'_b`, `'X'_l`, `Bit(1)`. The only API that returns the enum is `value()`; a function that returns a scalar returns `Bit` or `Logic`, never `value_type`.
- `Bit` to `Logic` is explicit. `Logic` op `Bit` operators exist and return `Logic`. `Logic == Bit` is deleted.
- `resolve(ResolveMethod)` maps a `Logic` to an `std::optional<Bit>`. The methods are `ERROR`, `WEAK`, `ZEROS`, `ONES`, and `RANDOM`. `WEAK` (the default) maps `0`/`L` to `0` and `1`/`H` to `1`, and gives no result for the other values. `LogicVector::resolve` returns `std::optional<BitVector>`.
- The Python `resolve()` uses the C++ `resolve()`: it returns a `Bit` or a `BitArray`, and a value that does not resolve raises `ValueError`. See [../python-bindings.md](../python-bindings.md).

## Rejected

- Class-typed constants (`Bit::_1` as a `Bit`) or enumerator overloads of the operators. The literals and constructors already give the constants; one way to say a thing.
