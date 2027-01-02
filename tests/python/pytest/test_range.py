"""Tests for the nanobind range bindings."""

from __future__ import annotations

import pytest

from coconext.types import Range


def test_range() -> None:
    r = Range(1, "to", 5)
    assert r.index(3, 1) == 2

    r = Range(1, "to", 5)
    with pytest.raises(ValueError):
        r.index(10, 0)

    r = Range(1, "to", 5)
    assert r.index(4, 1, 5) == 3


def test_from_range_to_branch() -> None:
    r = Range.from_range(range(1, 6))
    assert r == Range(1, "to", 5)


def test_slice_with_step_not_supported() -> None:
    r = Range(1, "to", 10)

    with pytest.raises(ValueError, match="step must be 1 or -1"):
        r[1:5:2]


def test_index_single_argument_not_found() -> None:
    r = Range(1, "to", 5)

    with pytest.raises(ValueError, match="Value not found in range"):
        r.index(100)


def test_index_two_argument_start_equals_len() -> None:
    r = Range(1, "to", 5)

    with pytest.raises(ValueError, match="Value not found in range"):
        r.index(3, 5)


def test_index_two_argument_not_in_sliced_range() -> None:
    r = Range(1, "to", 5)

    with pytest.raises(ValueError, match="Value not found in range"):
        r.index(1, 1)


def test_index_three_argument_not_in_sliced_range() -> None:
    r = Range(1, "to", 5)

    with pytest.raises(ValueError, match="Value not found in range"):
        r.index(5, 0, 4)


@pytest.mark.parametrize("r", [Range(1, "to", 5), Range(5, "downto", 1)])
def test_index_negative_and_out_of_bounds(r: Range) -> None:
    assert r.index(r.right, -1) == 4
    assert r.index(3, -3, -1) == 2
    assert r.index(3, None, -1) == 2
    assert r.index(r.left, -(2**100), 2**100) == 0

    with pytest.raises(ValueError):
        r.index(3, -1)
    with pytest.raises(ValueError):
        r.index(r.right, None, -1)
    with pytest.raises(ValueError):
        r.index(3, 2**100)
    with pytest.raises(ValueError):
        r.index(3, None, -(2**100))


def test_range_hash_equality() -> None:
    # null range
    a = {
        Range(1, "to", 0): 1,
        Range(10, "downto", 20): 2,
    }
    assert len(a) == 1

    # single element range
    b = {
        Range(1, "to", 1): 1,
        Range(1, "downto", 1): 2,
    }
    assert len(b) == 1


def test_range_inequality() -> None:
    # left, direction, right, length
    # same, same, diff
    assert Range(1, "to", 5) != Range(1, "to", 4)
    # same, diff, same
    assert Range(1, "to", 5) != Range(1, "downto", 5)
    # diff, same, same
    assert Range(1, "to", 5) != Range(2, "to", 5)
    # same, diff, diff
    assert Range(1, "to", 5) != Range(1, "downto", 4)
    # diff, same, diff
    assert Range(1, "to", 5) != Range(2, "to", 4)
    # diff, diff, same
    assert Range(1, "to", 5) != Range(2, "downto", 5)
    # diff, diff, diff, different length
    assert Range(1, "to", 5) != Range(2, "downto", 4)
    # diff, diff, diff, same length
    assert Range(1, "to", 5) != Range(5, "downto", 1)


def test_range_wide_bounds() -> None:
    r = Range(2**40, "to", 2**40 + 1)
    assert len(r) == 2
    assert list(r) == [2**40, 2**40 + 1]
    assert 2**40 in r
    assert Range.from_range(range(2**40, 2**40 - 2, -1)) == Range(
        2**40, "downto", 2**40 - 1
    )


class _Index:
    def __init__(self, value: int) -> None:
        self.value = value

    def __index__(self) -> int:
        return self.value


def test_range_contains_and_count_any_object() -> None:
    r = Range(0, "to", 3)
    assert "a" not in r
    assert 2**100 not in r
    assert 1.0 not in r
    assert True in r
    assert _Index(2) in r
    assert _Index(4) not in r
    assert r.count("a") == 0
    assert r.count(2) == 1
    assert r.count(4) == 0
    assert r.count(_Index(1)) == 1


def test_range_negative_index() -> None:
    r = Range(0, "to", 3)
    assert r[-1] == 3
    assert r[-4] == 0
    with pytest.raises(IndexError):
        r[-5]
    with pytest.raises(IndexError):
        r[4]


def test_range_slicing_matches_range() -> None:
    r = Range(0, "to", 3)
    assert r[0:0] == Range(0, "to", -1)
    assert len(r[0:0]) == 0
    assert r[1:3] == Range(1, "to", 2)
    assert r[::-1] == Range(3, "downto", 0)
    with pytest.raises(ValueError):
        r[::2]


def _as_range(r: Range) -> range:
    step = 1 if r.direction == "to" else -1
    return range(r.left, r.right + step, step)


@pytest.mark.parametrize(
    "r", [Range(0, "to", 3), Range(7, "downto", 3), Range(-2, "to", -3)]
)
def test_range_iteration_matches_range(r: Range) -> None:
    assert list(r) == list(_as_range(r))
    assert list(reversed(r)) == list(reversed(_as_range(r)))


@pytest.mark.parametrize("r", [Range(0, "to", 5), Range(9, "downto", 4)])
@pytest.mark.parametrize("step", [None, 1, -1])
@pytest.mark.parametrize("stop", [None, -8, -2, 0, 3, 8])
@pytest.mark.parametrize("start", [None, -8, -2, 0, 3, 8])
def test_range_slicing_matches_range_exhaustive(
    r: Range, start: int | None, stop: int | None, step: int | None
) -> None:
    expected = Range.from_range(_as_range(r)[start:stop:step])
    actual = r[start:stop:step]
    assert actual == expected
    assert (actual.left, actual.direction, actual.right) == (
        expected.left,
        expected.direction,
        expected.right,
    )
