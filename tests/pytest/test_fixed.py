"""Tests for the nanobind fixed-point types and Python numeric semantics."""

from __future__ import annotations

import copy
import math
import operator
from collections.abc import Callable

import pytest

from coconext.types import (
    Bit,
    BitArray,
    OverflowMode,
    Range,
    RoundMode,
    Sfixed,
    Signed,
    Ufixed,
    Unsigned,
)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_construction_and_properties(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -4)
    value = fixed(value=2.75, range=r)
    assert value.range == r
    assert (value.left, value.direction, value.right) == (3, "downto", -4)
    assert len(value) == 8
    assert float(value) == 2.75
    assert bool(value)
    assert not fixed(range=r)
    assert fixed(value) == value
    assert float(fixed(2, r)) == 2
    assert fixed.__module__ == "coconext.types"


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_no_construction_from_other_numeric_types(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -4)
    for value in [Signed(2, 8), Unsigned(2, 8), Sfixed(2, r), Ufixed(2, r)]:
        with pytest.raises(TypeError):
            fixed(value, r)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
@pytest.mark.parametrize("width", [64, 130, 16000])
def test_arbitrary_precision_integers(fixed: type[Sfixed | Ufixed], width: int) -> None:
    # Also exceeds Python's default decimal-string conversion limit.
    integer = (1 << (width - 2)) + 17
    r = Range(width, "downto", -4)
    value = fixed(integer, r)
    assert int(value) == integer
    assert int(value + fixed(3, r)) == integer + 3
    value += integer
    assert int(value) == 2 * integer
    if fixed is Sfixed:
        assert int(fixed(-integer, r)) == -integer


@pytest.mark.parametrize("value", [-2.75, -0.0625, 0.5, 2.75])
def test_int_rejects_a_fraction(value: float) -> None:
    with pytest.raises(ValueError):
        int(Sfixed(value, Range(3, "downto", -4)))


@pytest.mark.parametrize(
    "rounding,expected",
    [(RoundMode.TRUNCATE, -3), (RoundMode.ROUND_TO_ZERO, -2), (RoundMode.ROUND, -3)],
)
def test_int_after_resize(rounding: RoundMode, expected: int) -> None:
    value = Sfixed(-2.75, Range(3, "downto", -4))
    assert int(value.resize(Range(3, "downto", 0), rounding=rounding)) == expected


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_coarse_and_fractional_ranges(fixed: type[Sfixed | Ufixed]) -> None:
    assert int(fixed(12, Range(5, "downto", 2))) == 12
    assert float(fixed(0.125, Range(-1, "downto", -4))) == 0.125
    with pytest.raises(ValueError):
        fixed(3, Range(5, "downto", 2))
    with pytest.raises(ValueError):
        fixed(100, Range(3, "downto", -4))
    with pytest.raises(ValueError):
        fixed(0, Range(-4, "to", 3))
    with pytest.raises(ValueError):
        fixed(0, Range(0, "downto", 1))
    with pytest.raises(TypeError):
        fixed("1.5", Range(3, "downto", -4))


def test_negative_unsigned() -> None:
    r = Range(3, "downto", -4)
    for value in [-1, -1.0]:
        with pytest.raises(ValueError):
            Ufixed(value, r)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_rounding_and_overflow(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -1)
    assert float(fixed(1.25, r)) == 1
    assert float(fixed(1.25, r, rounding=RoundMode.ROUND)) == 1.5
    assert float(fixed(1.25, r, rounding=RoundMode.ROUND_TO_POS)) == 1.5
    assert float(fixed(1.75, r, rounding=RoundMode.ROUND_TO_ZERO)) == 1.5
    assert float(fixed(1.75, r, rounding=RoundMode.TRUNCATE)) == 1.5
    source = fixed(1.25, Range(3, "downto", -4))
    assert float(source.resize(r)) == 1
    assert float(source.resize(r, rounding=RoundMode.ROUND)) == 1.5
    maximum = 7.5 if fixed is Sfixed else 15.5
    assert float(fixed(100.0, r)) == maximum
    assert float(fixed(math.inf, r)) == maximum
    assert float(fixed(16.0, r, overflow=OverflowMode.WRAP)) == 0
    assert float(fixed(16, Range(5, "downto", -1)).resize(r)) == maximum
    wrapped = fixed(16, Range(5, "downto", -1)).resize(r, overflow=OverflowMode.WRAP)
    assert float(wrapped) == 0
    with pytest.raises(ValueError):
        fixed(math.nan, r)
    with pytest.raises(ValueError):
        fixed(math.inf, r, overflow=OverflowMode.WRAP)


def test_signed_rounding() -> None:
    r = Range(3, "downto", -1)
    assert float(Sfixed(-1.25, r, rounding=RoundMode.TRUNCATE)) == -1.5
    assert float(Sfixed(-1.25, r, rounding=RoundMode.ROUND_TO_ZERO)) == -1
    assert float(Sfixed(-1.25, r, rounding=RoundMode.ROUND_TO_POS)) == -1
    assert float(Sfixed(-math.inf, r)) == -8


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_bit_access_and_copies(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -4)
    original_bits = BitArray("01010101", r)
    value = fixed(value=original_bits)
    original_bits[-4] = 0
    assert str(BitArray(value)) == "01010101"
    assert float(value) == 5.3125
    assert list(value) == [Bit(c) for c in "01010101"]
    assert list(reversed(value)) == [Bit(c) for c in "10101010"]
    assert value[-4] == Bit(1)
    value[-4] = 0
    assert str(BitArray(value)) == "01010100"
    with pytest.raises(IndexError):
        _ = value[4]
    with pytest.raises(IndexError):
        value[-5] = 0
    with pytest.raises(ValueError):
        value[0] = 2
    for clone in [copy.copy(value), copy.deepcopy(value), fixed(value)]:
        clone[3] = 1
        assert value[3] == Bit(0)
    bits = BitArray(value)
    bits[3] = 1
    assert value[3] == Bit(0)
    assert BitArray(value).range == Range(7, "downto", 0)
    assert str(~value) == "10101011"
    assert str(value & value) == "01010100"
    assert str(value | value) == "01010100"
    assert str(value ^ value) == "00000000"
    assert value.and_reduce() == Bit(0)
    assert value.or_reduce() == Bit(1)
    assert value.xor_reduce() == Bit(1)
    reversed_value = value.reverse()
    assert isinstance(reversed_value, fixed)
    assert reversed_value.range == Range(-4, "to", 3)
    assert str(BitArray(reversed_value)) == "01010100"


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_null_and_ascending_ranges(fixed: type[Sfixed | Ufixed]) -> None:
    empty = fixed(Range(0, "downto", 1))
    assert len(empty) == 0
    assert list(empty) == []
    assert len(BitArray(empty)) == 0
    for conversion in [int, float]:
        with pytest.raises(ValueError):
            conversion(empty)
    ascending = fixed(BitArray("0101", Range(-2, "to", 1)))
    assert str(BitArray(ascending)) == "0101"
    assert ascending.range == Range(-2, "to", 1)
    with pytest.raises(ValueError):
        float(ascending)


@pytest.mark.parametrize("lhs_type", [Sfixed, Ufixed])
@pytest.mark.parametrize("rhs_type", [Sfixed, Ufixed])
def test_arithmetic_and_result_ranges(
    lhs_type: type[Sfixed | Ufixed], rhs_type: type[Sfixed | Ufixed]
) -> None:
    a = lhs_type(1.5, Range(3, "downto", -4))
    b = rhs_type(0.5, Range(2, "downto", -2))
    assert float(a + b) == 2
    assert (a + b).range.right == -4
    assert float(a - b) == 1
    assert isinstance(a - b, Sfixed)
    assert float(a * b) == 0.75
    assert (a * b).range.right == -6
    assert float(a / b) == 3
    assert float(-a) == -1.5
    assert isinstance(+a, Sfixed)
    assert float(abs(a)) == 1.5


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
@pytest.mark.parametrize("integer_type", [Signed, Unsigned])
def test_integer_type_arithmetic(
    fixed: type[Sfixed | Ufixed], integer_type: type[Signed | Unsigned]
) -> None:
    a = fixed(1.5, Range(3, "downto", -4))
    b = integer_type(3, 8)
    assert float(a + b) == 4.5
    assert float(a - b) == -1.5
    assert float(a * b) == 4.5
    assert float(a / b) == 0.5


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_python_int_arithmetic(fixed: type[Sfixed | Ufixed]) -> None:
    a = fixed(1.5, Range(3, "downto", -4))
    assert float(a + 3) == float(3 + a) == 4.5
    assert float(a - 3) == -1.5
    assert float(3 - a) == 1.5
    assert float(a * 3) == float(3 * a) == 4.5
    assert float(a / 3) == 0.5
    assert float(3 / a) == 2
    assert float(a + (1 << 100)) == 1.5 + (1 << 100)
    assert isinstance(a + 3, Sfixed)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_equality_needs_same_type_and_range(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -4)
    value = fixed(1.5, r)
    assert value == fixed(1.5, r)
    assert value != fixed(1.75, r)
    assert value != fixed(1.5, Range(5, "downto", -7))
    other = Ufixed if fixed is Sfixed else Sfixed
    assert value != other(1.5, r)
    assert value != 1.5
    assert value != object()
    with pytest.raises(TypeError):
        hash(value)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_ordering_needs_same_type_and_range(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(3, "downto", -4)
    value = fixed(1.5, r)
    assert fixed(1, r) < value < fixed(2, r)
    assert value <= fixed(1.5, r) and value >= fixed(1.5, r)
    assert value > fixed(1, r)
    with pytest.raises(ValueError):
        _ = value < fixed(2, Range(5, "downto", -4))
    for other in [2, 2.0, object()]:
        with pytest.raises(TypeError):
            _ = value < other


@pytest.mark.parametrize("lhs", [-5.5, -0.25, 0.0, 0.25, 5.5])
@pytest.mark.parametrize("rhs", [-3.0, -0.5, 0.5, 3.0])
def test_python_division_and_modulo(lhs: float, rhs: float) -> None:
    a = Sfixed(lhs, Range(4, "downto", -4))
    b = Sfixed(rhs, Range(3, "downto", -2))
    q, r = divmod(a, b)
    assert float(q) == lhs // rhs
    assert float(r) == lhs % rhs
    assert a // b == q
    assert a % b == r
    assert float(q) * rhs + float(r) == lhs
    assert float(a.rem(b)) == math.fmod(lhs, rhs)
    assert a.mod(b) == r


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_coarse_and_tiny_division(fixed: type[Sfixed | Ufixed]) -> None:
    a = fixed(12, Range(5, "downto", 2))
    b = fixed(8, Range(5, "downto", 2))
    assert float(a // b) == 1
    assert float(a % b) == 4
    tiny = fixed(BitArray("1", Range(-20, "downto", -20)))
    if fixed is Sfixed:
        tiny = -tiny
    assert float(tiny // fixed(1, Range(2, "downto", 0))) == 0
    assert float(Sfixed(-1, Range(2, "downto", 0)) // tiny) == -(1 << 20)


@pytest.mark.parametrize(
    "operation", [operator.truediv, operator.floordiv, operator.mod, divmod]
)
def test_division_by_zero(operation: Callable[[object, object], object]) -> None:
    for fixed in [Sfixed, Ufixed]:
        value = fixed(1, Range(3, "downto", -4))
        with pytest.raises(ZeroDivisionError):
            operation(value, fixed(0, value.range))
        with pytest.raises(ZeroDivisionError):
            operation(value, Signed(0, 8))
        with pytest.raises(ZeroDivisionError):
            operation(value, 0)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_inplace_operations_preserve_identity_and_range(
    fixed: type[Sfixed | Ufixed],
) -> None:
    r = Range(3, "downto", -4)
    value = fixed(2, r)
    alias = value
    for operation, operand, expected in [
        (operator.iadd, 1, 3),
        (operator.isub, fixed(1, r), 2),
        (operator.imul, 2, 4),
        (operator.itruediv, 2, 2),
        (operator.ilshift, 1, 4),
        (operator.irshift, 1, 2),
        (operator.ifloordiv, fixed(1.5, r), 1),
        (operator.imod, fixed(0.75, r), 0.25),
    ]:
        value = operation(value, operand)
        assert value is alias
        assert value.range == r
        assert float(value) == expected
    with pytest.raises(ValueError):
        _ = value << -1
    assert float(value >> 1000) == 0
    assert float(Sfixed(-1, r) >> 1000) == -0.0625


def test_signed_inplace_modulo() -> None:
    r = Range(3, "downto", -2)
    value = Sfixed(-5.5, r)
    alias = value
    value %= Sfixed(3, r)
    assert value is alias
    assert float(value) == 0.5


def test_unsigned_inplace_rejects_a_negative_result() -> None:
    r = Range(3, "downto", -2)
    value = Ufixed(5.5, r)
    with pytest.raises(IndexError):
        value %= Sfixed(-3, r)
    with pytest.raises(IndexError):
        value += Sfixed(-6, r)


@pytest.mark.parametrize("fixed", [Sfixed, Ufixed])
def test_named_division_controls(fixed: type[Sfixed | Ufixed]) -> None:
    r = Range(2, "downto", 0)
    a, b = fixed(2, r), fixed(3, r)
    rounded = a.divide(b)
    truncated = a.divide(b, rounding=RoundMode.ROUND_TO_ZERO, guard_bits=0)
    assert float(truncated) <= 2 / 3
    assert abs(float(rounded) - 2 / 3) <= 2.0 ** (rounded.right - 1)
    assert a.divrem(b)[0] == rounded
    assert float(a.divrem(b)[1]) == 2
    assert a.remainder(b) == a.rem(b)
    assert a.modulo(b) == a.mod(b)
    assert float(a.divmod(b)[1]) == 2
    assert float(b.reciprocal()) > 0
