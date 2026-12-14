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


def test_logic_resolve_weak_compat() -> None:
    assert Logic("L").resolve("weak") == Logic("0")
    assert Logic("H").resolve("weak") == Logic("1")
    assert Logic("W").resolve("weak") == Logic("X")
    assert Logic("Z").resolve("weak") == Logic("Z")
    with pytest.raises(ValueError):
        Logic("X").resolve("error")
    with pytest.raises(ValueError):
        Logic("1").resolve("bogus")
