"""Tests for the nanobind logic bindings."""

from __future__ import annotations

import pytest

from coconext.types import Bit, Logic


def test_bit_str_conversions() -> None:
    assert str(Bit(0)) == "0"
    assert str(Bit(1)) == "1"


def test_bit_repr() -> None:
    assert eval(repr(Bit("0"))) == Bit("0")
    assert eval(repr(Bit("1"))) == Bit("1")


def test_logic_and_bit_are_not_hashable() -> None:
    with pytest.raises(TypeError):
        hash(Logic("1"))
    with pytest.raises(TypeError):
        hash(Bit("1"))


def test_logic_resolve_returns_bit() -> None:
    assert Logic("L").resolve("weak") == Bit("0")
    assert type(Logic("H").resolve("weak")) is Bit
    assert Logic("X").resolve("zeros") == Bit("0")
    assert type(Logic("X").resolve("random")) is Bit
    for value in "UXZW-":
        with pytest.raises(ValueError):
            Logic(value).resolve("weak")
    with pytest.raises(ValueError):
        Logic("X").resolve("error")
    with pytest.raises(ValueError):
        Logic("1").resolve("bogus")
