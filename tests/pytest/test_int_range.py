from __future__ import annotations

import operator

import pytest

from coconext.types import BitArray, Range, Signed, Unsigned


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
@pytest.mark.parametrize("bounds", [Range(12, "downto", 5), Range(3, "downto", -4)])
def test_range_construction_and_indexing(integer_type, bounds):
    number = integer_type(10, bounds)
    assert number.range == bounds
    assert (number.left, number.direction, number.right) == (
        bounds.left,
        bounds.direction,
        bounds.right,
    )
    assert len(number) == 8
    assert int(number) == 10
    assert "".join(str(int(number[index])) for index in bounds) == "00001010"
    assert "".join(map(str, number)) == "00001010"
    assert "".join(map(str, reversed(number))) == "01010000"
    number[number.left] = 1
    number[number.right] = 1
    assert "".join(map(str, number)) == "10001011"
    with pytest.raises(IndexError):
        _ = number[100]
    with pytest.raises(IndexError):
        number[100] = 1
    assert integer_type(10, 8).range == Range(7, "downto", 0)
    assert integer_type(value=10, range=bounds).range == bounds


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
@pytest.mark.parametrize("bounds", [Range(70, "downto", -59), Range(129, "downto", 0)])
def test_wide_range(integer_type, bounds):
    value = (1 << 128) + 10
    if integer_type is Signed:
        value = -value
    number = integer_type(value, bounds)
    assert number.range == bounds
    assert int(number) == value
    expected = f"{value & ((1 << 130) - 1):0130b}"
    assert "".join(map(str, number)) == expected
    assert [number[index] for index in bounds] == [bool(int(bit)) for bit in expected]
    limit = 1 << (129 if integer_type is Signed else 130)
    with pytest.raises(OverflowError):
        integer_type(limit, bounds)
    with pytest.raises(OverflowError):
        integer_type(-limit - 1, bounds)


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
def test_operations_keep_ranges(integer_type):
    bounds = Range(3, "downto", -4)
    number = integer_type(10, bounds)
    rhs = integer_type(3, Range(12, "downto", 5))
    for result in (
        number << 1,
        number >> 1,
        number << 100,
        number >> 100,
    ):
        assert result.range == bounds
    assert (number + rhs).range == Range(8, "downto", 0)
    assert (number * rhs).range == Range(15, "downto", 0)
    assert (number % rhs).range == rhs.range
    for operation in (
        operator.iadd,
        operator.isub,
        operator.imul,
        operator.ifloordiv,
        operator.imod,
    ):
        assert operation(integer_type(10, bounds), 1).range == bounds
        assert operation(integer_type(10, bounds), integer_type(1, 8)).range == bounds
    for operation in (operator.ilshift, operator.irshift):
        assert operation(integer_type(10, bounds), 1).range == bounds
    assert int(number) == 10


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
def test_bitwise_operations_return_bit_array(integer_type):
    number = integer_type(10, Range(3, "downto", -4))
    rhs = integer_type(3, Range(12, "downto", 5))
    for result, expected in (
        (number | rhs, "00001011"),
        (number & rhs, "00000010"),
        (number ^ rhs, "00001001"),
        (~number, "11110101"),
    ):
        assert type(result) is BitArray
        assert result.range == Range(7, "downto", 0)
        assert result == BitArray(expected)


def test_signed_modulo_keeps_divisor_range_and_inplace_keeps_dividend_range():
    number = Signed(-10, Range(3, "downto", -4))
    divisor = Signed(3, Range(12, "downto", 5))
    assert (number % divisor).range == divisor.range
    number %= divisor
    assert int(number) == 2
    assert number.range == Range(3, "downto", -4)


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
def test_to_range_rejects_integer_construction(integer_type):
    with pytest.raises(ValueError):
        integer_type(10, Range(-4, "to", 3))
    with pytest.raises(ValueError):
        integer_type(1 << 100, Range(0, "to", 129))


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
@pytest.mark.parametrize("value", [10, 1 << 100])
def test_construction_errors_do_not_depend_on_value_size(integer_type, value):
    with pytest.raises(ValueError):
        integer_type(value, Range(0, "to", 3))
    with pytest.raises(ValueError):
        integer_type(value, 0)
    with pytest.raises(ValueError):
        integer_type(value, Range(0, "downto", 1))
    with pytest.raises(OverflowError):
        integer_type(value, 3)
    with pytest.raises(OverflowError):
        integer_type(-value, 3)
    with pytest.raises(OverflowError):
        integer_type(value, Range(2, "downto", 0))


@pytest.mark.parametrize("width", [8, 150])
def test_unsigned_width_construction_rejects_negative_values(width):
    with pytest.raises(OverflowError):
        Unsigned(-1, width)
    with pytest.raises(OverflowError):
        Unsigned(-(1 << (width - 1)), width)


class _Index:
    def __init__(self, value: int) -> None:
        self.value = value

    def __index__(self) -> int:
        return self.value


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
def test_construction_argument_types(integer_type):
    assert integer_type(value=3, range=4).range == Range(3, "downto", 0)
    number = integer_type(_Index(3), _Index(4))
    assert int(number) == 3
    assert number.range == Range(3, "downto", 0)
    with pytest.raises(TypeError):
        integer_type(3.0, 4)
    with pytest.raises(TypeError):
        integer_type(3, 4.0)
    with pytest.raises(ValueError):
        integer_type(3, -1)


@pytest.mark.parametrize("integer_type", [Unsigned, Signed])
def test_not_hashable(integer_type):
    with pytest.raises(TypeError):
        hash(integer_type(3, 4))
