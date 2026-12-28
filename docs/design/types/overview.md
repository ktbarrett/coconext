# Types overview

The HDL value types are in `cpp/coconext/include/coconext/types/`, namespace `coconext::types`.

## Static and dynamic types

Each type family has a static type, with the `Range` as a template parameter, and a dynamic type, with the `Range` in the value. HDL widths are fixed for one elaboration, but the simulator interface gives them only at run time, and code cannot go from a dynamic value to a static type without knowing the range first. Python uses only the dynamic types.

| Family | Static | Dynamic |
|---|---|---|
| Generic array | `Array<T, ...>` | `Vector<T>` |
| Logic array | `LogicArray<...>` | `LogicVector` (`Vector<Logic>`) |
| Bit array | `BitArray<...>` | `BitVector` (`Vector<Bit>`) |
| Unsigned integer | `Unsigned<...>` | `DynUnsigned` |
| Signed integer | `Signed<...>` | `DynSigned` |
| Unsigned fixed point | `Ufixed<...>` | `DynUfixed` |
| Signed fixed point | `Sfixed<...>` | `DynSfixed` |

The names follow the standard library pair `array`/`vector`. The numeric dynamic types use the `Dyn` prefix.

Slices: `ArraySlice<ArrayT>` has a run-time range (`arr[Range{...}]`), and `StaticArraySlice<ArrayT, R>` has a compile-time range (`arr.slice<R>()`). The name without a prefix is the run-time form, as with `Vector` and `Array`.

A static type has `static constexpr Range static_range` (the `StaticRangedSequence` concept uses it) and a `range()` member, so generic code can call `obj.range()` on both kinds.

## Ranges

`Range` has `left`, `direction` (`Direction::TO` or `Direction::DOWNTO`), and `right`, with `Range::value_type` = `int64_t`. A range that cannot go from left to right in its direction is a null range: its length is 0, and it keeps its bounds.

The short template forms differ by family:

- `LogicArray<8>` and `BitArray<8>` are `7 downto 0`, as HDL bit vectors are.
- The integer and fixed-point types take a length or bounds with `DOWNTO` as the default.
- `Array<T, 8>` is `0 to 7`.

## Storage

- Logic containers and the generic `Array`/`Vector` store one element per entry (`detail::ArrayImpl`, `detail::VectorImpl`).
- Bit-packed types (bit arrays, integers, fixed point) store a two's-complement word integer. Static types use `detail::Int<W, Signed>` (aliases `UInt<W>`, `SInt<W>`): a native integer for narrow widths, a `std::array` of words above that. Dynamic types use `detail::DynInt<Signed>` (aliases `DynUInt`, `DynSInt`): up to 64 bits inline, a heap word array above.
- `detail::storage(x)` gives access to the storage of a packed type. The `HasStorage` concept tests for it.

## Header layout

- There is one public header per concrete type directly in `coconext/types/` (`bit_array.hpp`, `unsigned.hpp`, `dyn_sfixed.hpp`, ...). The implementation is in `types/detail/`.
- Each public header gives the complete API of its type. Public headers re-export with `// IWYU pragma: begin_exports`.
- Dynamic headers include the static headers, never the reverse. An operation that involves two layers goes in the header of the higher layer.
- A missing include must give an error that names the include. `detail/logic.hpp` has stub specializations of `Array<Bit|Logic, R>` and `Vector<Bit|Logic>` with a `static_assert` that names the header. The real specializations are more specialized and win when their header is included.
- `tests/cpp/includes/` has one test per public header that includes only that header.

Reason: partial includes used to compile to wrong behavior (a generic `Array<Bit>` with one byte per bit, the wrong formatter). Correctness comes first, then parse cost.
