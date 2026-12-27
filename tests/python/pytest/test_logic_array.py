"""Tests for the nanobind LogicArray bindings."""

from __future__ import annotations

import pytest

from coconext.types import LogicArray, Range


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


@pytest.mark.parametrize("width", [1, 5, 13, 64, 65, 130])
@pytest.mark.parametrize("spec", ["b", "_b", "#_b", "o", "#_o", "x", "#X", "_X", "_d"])
def test_format_matches_int_format(width: int, spec: str) -> None:
    value = int("10" * width, 2) >> width
    alternate = spec.startswith("#")
    kind = spec[-1]
    digits = {
        "b": width,
        "o": (width + 2) // 3,
        "x": (width + 3) // 4,
        "X": (width + 3) // 4,
        "d": len(str((1 << width) - 1)),
    }[kind]
    group = 3 if kind == "d" else 4
    length = digits
    if "_" in spec:
        length += (digits - 1) // group
    if alternate:
        length += 2
    expected = format(value, f"{'#' if alternate else ''}0{length}{spec.lstrip('#')}")
    assert format(LogicArray.from_unsigned(value, width), spec) == expected


def test_format_rejects_comma_without_d() -> None:
    with pytest.raises(ValueError, match="Cannot specify ',' with 'x'"):
        format(LogicArray("0101"), ",x")


@pytest.mark.parametrize("width", [1, 64, 130])
def test_logic_array_equality_wide(width: int) -> None:
    text = "".join("01XZUWLH-"[i % 9] for i in range(width))
    last = "0" if text[-1] != "0" else "1"
    assert LogicArray(text) == LogicArray(text, Range(0, "to", width - 1))
    assert LogicArray(text) != LogicArray(text[:-1] + last)
    assert LogicArray(text) != LogicArray(text + "0")
