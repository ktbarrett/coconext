# Python bindings

The `_pycoconext` extension binds the dynamic C++ types. The code is in `python/_pycoconext/types/bind_*.cpp`; shared helpers are in `python/_pycoconext/types/common.hpp`. `coconext.types` re-exports the classes.

## Decisions

- Types that exist in cocotb (`Logic`, `Bit`, `Range`, `LogicArray`) mirror the cocotb API exactly: the same methods, properties, signatures, and semantics. Do not add a method or overload only because C++ has one; suggest it instead. The binding hides changes in the C++ API from Python.
- `LogicArray` and `BitArray` are separate bindings with different APIs. Much of the `LogicArray` API is cocotb legacy.
- `BitArray` has no cocotb equivalent. It gets only members that have a C++ `BitVector` equivalent, plus a small set of Python conveniences that were approved one by one: `left`/`right`/`direction`, `count()`, `index()` with start and stop, `_` separators in string literals, construction from a Python `int`, an `int` as the range length, and `__format__` specs. It does not get `to_unsigned()`, `__int__`, `__bool__`, or a `range` setter.
- `BitArray` slicing uses the C++ subsequence rule (a slice that is not a subsequence raises `ValueError`; null slices are allowed). `LogicArray` slicing uses the cocotb rules.
- `index(value, start, stop)` on both arrays uses cocotb semantics: start and stop are indexes of the array, stop is included, and a bound outside the range raises `IndexError`.
- `Logic`, `Bit`, `LogicArray`, and `BitArray` set `__hash__ = None`. cocotb's `Logic`, `Bit`, and `LogicArray` are not hashable, and the arrays are mutable. `Range` is hashable.
- Equality: see [types/equality.md](types/equality.md).
- `Range` follows Python's `range`: 64-bit bounds, negative indexes, slices with step 1 or -1, and `in` and `count()` that accept any object.

## Implementation constraints

- The module uses the stable ABI and supports Python 3.9, so `PyLong_AsNativeBytes` is not available. Python `int` values above 64 bits convert through hexadecimal strings.
- `LogicArray.__format__` formats a Python `int` with Python's `format()`, to reproduce the padding rules of cocotb exactly.
- `LogicArray` iterators own their elements, because the `range` setter replaces the element storage.
- `make dev_build` regenerates `python/_pycoconext.pyi` with nanobind's stubgen. CI fails if the committed stub differs. The mypy override for module `_pycoconext` in `pyproject.toml` disables `override`, `misc`, and `assignment`, for declarations that stubgen writes (for example `__hash__: None = None`).

## Open questions

- `Unsigned` and `Signed` are hashable but mutable (`__setitem__`). They also compare with `int`, which the same-type equality rule does not allow.
