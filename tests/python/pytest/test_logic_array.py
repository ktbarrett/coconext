"""Tests for the nanobind LogicArray bindings."""

from __future__ import annotations

import pytest

from coconext.types import LogicArray


def test_logic_array_str_equality_ignores_case() -> None:
    assert LogicArray("01XZUWLH-") == "01xzuwlh-"
    assert LogicArray("01XZUWLH-") == "01XZUWLH-"
    # "é" is two bytes in UTF-8.
    assert LogicArray("XX") != "é"


@pytest.mark.parametrize("width", [1, 8, 9, 64, 130])
def test_logic_array_str_equality_wide(width: int) -> None:
    bits = "".join("1" if (i * 7) % 3 == 0 else "0" for i in range(width))
    flipped = bits[:-1] + ("0" if bits[-1] == "1" else "1")
    assert LogicArray(bits) == bits
    assert LogicArray(bits) != flipped
    assert LogicArray(bits) != bits[:-1] + "2"
    with_x = "X" + bits[1:]
    assert LogicArray(with_x) == with_x.lower()
    assert LogicArray(with_x) != "2" + bits[1:]
    assert LogicArray(with_x) != bits


@pytest.mark.parametrize("width", [1, 8, 63, 64, 65])
def test_logic_array_int_equality_at_native_limits(width: int) -> None:
    ones = LogicArray("1" * width)
    assert ones == (1 << width) - 1
    assert ones == -1
    assert ones != (1 << width)
    assert ones != -2
    top = LogicArray("1" + "0" * (width - 1))
    assert top == 1 << (width - 1)
    assert top == -(1 << (width - 1))
    assert top != -(1 << (width - 1)) - 1
    with pytest.raises(ValueError):
        LogicArray.from_unsigned(-1, width)
