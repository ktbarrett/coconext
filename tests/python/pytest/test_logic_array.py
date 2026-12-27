"""Tests for the nanobind LogicArray bindings."""

from __future__ import annotations

from coconext.types import LogicArray


def test_logic_array_str_equality_ignores_case() -> None:
    assert LogicArray("01XZUWLH-") == "01xzuwlh-"
    assert LogicArray("01XZUWLH-") == "01XZUWLH-"
    # "é" is two bytes in UTF-8.
    assert LogicArray("XX") != "é"
