# Conversion

## Decisions

- No implicit conversions between coconext types, not even from a subtype to a supertype. `Bit` to `Logic` is explicit. Construction from parts stays implicit: `Bit(value_type)`, a bit reference to `Bit`, `std::initializer_list`, string literals.
- Construction between numeric types is by value. The constructors of `Unsigned`, `Signed`, `Ufixed`, `Sfixed`, and their dynamic forms accept any source that has a numeric value: native integers, native floating-point types, and the other numeric types, static or dynamic. Each destination has one constrained template constructor, not one for each source.
- Construction that loses data throws. For example, a `Ufixed<4, -8>` value goes into a `Signed<8>` only if all bits below 0 are zero.
- There is no constructor from the same fixed-point kind (no `Sfixed(Sfixed)`). Change the range with `resize()`, as VHDL does. Between `Sfixed` and `DynSfixed`: reinterpret with `as()`, then `resize()`. Constructors across signedness (`Ufixed` from `Sfixed`) are by value and stay.
- `as()` reinterprets the same bits as another type. It checks the width only, and it can cross the static/dynamic boundary. An lvalue is copied and an rvalue is moved.
- The string constructors of the bit and logic containers, and the `_b` and `_l` literals, ignore `_` at any position. The length check and the default range count only the other characters. The literals are `consteval`, so an invalid literal is a compile error.
- Bit containers accept any range of `Bit`, which includes the integer and fixed-point types. A source with a range does not give its range to the result: give a `Range` to keep one. A packed source is copied by words.
- The numeric types have no constructor from a binary string or from a range of `Bit`. Neither has a numeric value, so this is a reinterpretation: make a bit container, then call `as()`, for example `BitVector("0010_1111").as<DynUnsigned>()` or `BitArray<8>(bits).as<Unsigned<8>>()`.
- A fixed-point value converts to a native integer only if no fraction bit is set; otherwise it throws. Resize to zero fraction bits with a round mode first.

## Reasons

- An implicit conversion that can throw is not acceptable. With no implicit conversions, every conversion is visible at the call site.
- By-value construction and `as()` are the two ways to convert: one keeps the value, the other keeps the bits. A third spelling for either is rejected (see [../principles.md](../principles.md)).

## Rejected

- Free `to_logic`/`to_bit`/`to_int` functions as the conversion vocabulary. Conversion is by constructors, explicit conversion operators, and `as()`. Only the string functions (`to_string`, ...) are free functions.
- An `error` mode for `overflow_mode`/`round_mode` as the default. The defaults are the VHDL ones.
- A range check in `as()` between two fixed-point types.
- A dynamic constructor that takes the range of its source: it is a second spelling of `as()`.
- A constructor of a numeric type from a binary string or from a range of `Bit`. The caller makes a bit container and calls `as()`.
- An implicit `Bit` to `Logic` conversion, as an exception because it is total, lossless, and O(1). An element of a bit container is a `BitReference` proxy that converts to `Bit`, and C++ applies only one user-defined conversion, so `Logic l = bit` compiles but `Logic l = bits[i]` does not. A `Logic` conversion on the proxy makes each overload set on `Bit` and `Logic` ambiguous for a proxy argument (for example `bits[i] & bits[j]`).

## Open questions

- Fixed-point destinations reject integer sources with a TO range.
- Floating-point sources for the integer types may be removed.
