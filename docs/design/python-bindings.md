# Python bindings

The `_pycoconext` extension binds the dynamic C++ types. The code is in `python/_pycoconext/types/bind_*.cpp`; shared helpers are in `python/_pycoconext/types/common.hpp`. `coconext.types` re-exports the classes.

## Decisions

- Types that exist in cocotb (`Logic`, `Bit`, `Range`, `LogicArray`) mirror the cocotb API exactly: the same methods, properties, signatures, and semantics. Do not add a method or overload only because C++ has one; suggest it instead. The binding hides changes in the C++ API from Python. The exceptions are slicing and `resolve()`, below.
- `LogicArray` and `BitArray` are separate bindings with different APIs. Much of the `LogicArray` API is cocotb legacy.
- `BitArray` has no cocotb equivalent. It gets only members that have a C++ `BitVector` equivalent, plus a small set of Python conveniences that were approved one by one: `left`/`right`/`direction`, `count()`, `index()` with start and stop, construction from a Python `int`, an `int` as the range length, and `__format__` specs. It does not get `to_unsigned()`, `__int__`, `__bool__`, or a `range` setter.
- `LogicArray` and `BitArray` slicing use the C++ subsequence rule: a null slice is allowed, and a slice that is not a subsequence of the range raises `IndexError`. cocotb rejects a null slice.
- `Logic.resolve()` returns a `Bit`, and `LogicArray.resolve()` returns a `BitArray`, from the C++ `resolve()`. A value that does not resolve raises `ValueError`. This is the behavior of cocotb's `strict_resolve` preview, with a `BitArray` where cocotb returns a `LogicArray` of only `0` and `1`. cocotb's non-strict resolver, which keeps the values that do not resolve, is not supported.
- `index(value, start, stop)` on both arrays uses cocotb semantics: start and stop are indexes of the array, stop is included, and a bound outside the range raises `IndexError`.
- `LogicArray` `count()` and `in` convert the value to a `Logic` first, as cocotb does. A value that does not convert is not in the array. `BitArray` `count()` and `in` accept only a `Bit`.
- `Logic`, `Bit`, `LogicArray`, `BitArray`, `Unsigned`, and `Signed` set `__hash__ = None`. cocotb's `Logic`, `Bit`, and `LogicArray` are not hashable, and the arrays and the integers are mutable (`__setitem__`). `Range` is hashable.
- Equality: see [types/equality.md](types/equality.md).
- `Range` follows Python's `range`: 64-bit bounds, negative indexes, slices with step 1 or -1, and `in` and `count()` that accept any object.

## Implementation constraints

- The module uses the stable ABI and supports Python 3.9, so `PyLong_AsNativeBytes` is not available. In the array, `Unsigned`, and `Signed` bindings, a Python `int` that does not fit in 64 bits converts through `bytes` (`python/_pycoconext/types/python_integer.hpp`).
- `__format__` on both arrays makes the digits from the C++ storage, and adds the padding, the alternate form, and the digit grouping itself. The output must be the same as Python's `format()` of the `int` with cocotb's width rules; `tests/python/pytest/test_logic_array.py` compares the two.
- The `LogicArray.range` setter calls `LogicVector::set_range`, which changes the range in place and keeps the element storage, so element iterators stay valid. Do not replace the vector to change its range.
- `make dev_build` regenerates `python/_pycoconext.pyi` with nanobind's stubgen. CI fails if the committed stub differs. The mypy override for module `_pycoconext` in `pyproject.toml` disables `override`, `misc`, and `assignment`, for declarations that stubgen writes (for example `__hash__: None = None`).

## Open questions

- The Python text forms of `Unsigned` and `Signed`: `str()`, `repr()`, and `__format__`. They have none now, so Python uses the object defaults. To decide: decimal or a bit string for `str()`, zero padding of `d` to the width, and two's complement or a sign and magnitude for `b`, `o`, and `x` of a negative `Signed`.
